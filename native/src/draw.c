// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: draw execution. Every draw the game issues is replayed with Vulkan, using the
// shaders the translator made and the GPU register state the command stream set.
//
//  - Render targets and depth buffers become Vulkan images, found by guest address (the
//    display buffers among them). They stay in our images: a texture whose address is a target
//    samples that image directly. Other textures are not uploaded yet (flat grey for now).
//  - Draws are recorded into a command buffer and run when the game would see their results:
//    at end-of-pipe / release-mem events, at the end of each submission, and before the command
//    stream overwrites memory an earlier draw in the batch may still read (descriptor rings).
//  - Rect lists (full-screen passes) are expanded by a small generated geometry shader;
//    quad lists are turned into triangle lists.
#define _GNU_SOURCE
#include <errno.h>
#include <sys/mman.h>
#include <unistd.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <sys/stat.h>
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
#include <cpuid.h>
#include <wmmintrin.h>
#define D1_HAS_X86_AESNI 1
#endif
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#endif

#include "render_int.h"
#include "recpool.h"
#include "d1precomp.h"
#include "d1scene.h"
#include "spirv.h"
#include "vk_int.h"
#include "target_pick.h"
#include "tex_stage.h"
#include "upscale_pass.h"
#include "gcn_tile.h"
#include <stdatomic.h>

#define MAX_TARGETS 512
#define MAX_SAMPLERS 512
#define MAX_WRITES 4096
#define UPLOAD_SIZE (128u << 20)
#define NSLOT D1VK_SLOTS  // batches that may be on the GPU at once: a mission frame is about 15
#define MAX_SETS 8192  // descriptor sets per batch
#define SLOT_UPLOAD (UPLOAD_SIZE / NSLOT)
// Shadow copies of descriptor tables the constant engine dumps: one copy per dump, so each draw
// reads the table as it was when the draw was recorded, without breaking render passes to order
// writes. They live at a GPU address the game doesn't use (just under the 32 GiB page-table limit).
#define SHADOW_VA 0x7F8000000ull
#define SHADOW_SIZE (128u << 20)
#define SLOT_SHADOW (SHADOW_SIZE / NSLOT)

typedef struct {
    u64 addr;
    u32 w, h;          // size of the image (the part the game actually draws to)
    u32 kw, kh;        // size from the target's pitch, part of how it's identified
    VkFormat fmt;
    int depth;
    int storage;       // D1_COMPUTE: a dispatch writes it: the image was made again with storage usage
    VkImage img;
    VkDeviceMemory mem;
    VkImageView view;  // attachment / sampled view (depth targets: the depth aspect)
    VkImageView aview, sview;  // depth+stencil targets: both aspects (attachment), stencil only (uint reads)
    u64 saddr;         // depth targets: the stencil buffer's address (DB_STENCIL_*_BASE)
    u32 swap;          // colour targets: CB_COLOR_INFO.COMP_SWAP (see swap_sel)
    int fresh;         // needs its first layout transition
    u64 stamp;         // last use; the newest shape at an address is the one textures see
    u64 gen;           // bumped by every draw into it
    u64 wstamp;        // when it was last drawn into (global order)
    u64 sampled;       // the last draw that read it, + 1 (D.draws; see pass_reads)
    // a copy of the top-left corner, for textures that describe a smaller image than the target
    VkImage sub_img;
    VkDeviceMemory sub_mem;
    VkImageView sub_view;
    u32 sub_w, sub_h;
    u64 sub_gen;
    int sub_fresh;
    // a copy of the whole target, for a draw that samples a colour target it also writes: an
    // in-place filter. Reading an attachment while it is rendered is undefined without the
    // feedback loop layout
    VkImage self_img;
    VkDeviceMemory self_mem;
    VkImageView self_view;
    u32 self_w, self_h;
    u64 self_gen;
    int self_fresh;
    // layered targets (the game renders a 3D colour-grading table one slice per draw)
    u32 layers;
    VkImageView lview[64];  // attachment view of each layer
    VkImage vol_img;        // the same layers as a 3D image, for 3D texture reads
    VkDeviceMemory vol_mem;
    VkImageView vol_view;
    u64 vol_gen;
    u32 vol_depth;
    int vol_fresh;
    // the first row as a 1D image, for shaders that read the target as a 1D texture (the game
    // reads GPU-computed shadow-cascade data this way)
    VkImage row_img;
    VkDeviceMemory row_mem;
    VkImageView row_view;
    VkFormat row_fmt;
    u64 row_gen;
    u32 row_w;
    int row_fresh, row_arr;
    // depth targets: a copy of the stencil as R8_UINT, for shaders that read it as a texture
    // (often while the same buffer is attached, which Vulkan leaves undefined)
    VkImage s8_img;
    VkDeviceMemory s8_mem;
    VkImageView s8_view;
    u32 s8_w, s8_h;
    u64 s8_gen, s8_sync;
    int s8_fresh;
    // views with a texture's channel selects (a T# can read R8 as (0,0,0,R), depth as (D,D,D,D))
    VkImageView swz_view[4], swz_base[4];
    u32 swz_key[4], swz_next;
    VkPipeline split_pipe;  // last first pipeline to encounter a late mid-pass texture split
    unsigned split_after;   // prefix to queue on its next use, never a dependency prediction
} Target;

typedef struct {
    void *vs, *gs, *ps;
    VkFormat color[8];
    VkFormat depth;
    u32 blend[8], target_mask, color_control;
    u32 topo_class;
} PipeKey;
_Static_assert(sizeof(PipeKey) % 8 == 0, "PipeKey is hashed as 64-bit words");

typedef struct { VkImage img; VkDeviceMemory mem; VkImageView view; VkPipeline pipe; } Garbage;
#define PAR_PASSES 64  // passes of a batch whose draws are recorded by the workers (see "Recording long passes")
#ifdef __APPLE__
u64 d1m_hitch_now(void);
u64 d1m_gpu_ns(u64 ticks, double period);
void d1m_hitch_gpu(char kind, u64 id, u64 rec, u64 q0, u64 q1, u64 g0, u64 g1, u64 draws);
#endif
typedef struct {
    VkCommandPool pool;
    VkCommandBuffer cb;
    VkCommandBuffer piece[2 * PAR_PASSES];  // submitted after cb, in this order: a pass the workers recorded, what follows it, ...
    int npiece;
    struct { VkCommandPool pool; VkCommandBuffer* cb; u32 n, used; } rec[RP_THREADS + 1];  // each worker's own, and the drawing thread's
    VkCommandBuffer tex_cb;  // prelude CB: pre-batch texture uploads submitted right before cb
    int tex_cb_open;
    VkFence fence;
    VkDescriptorPool dpool;
    int pending;           // submitted, not yet known to be finished
    TexStageSlot tstage;   // texture staging ring watermark + spill pages owned by this batch
    VkQueryPool qp;        // GPU timestamps at the batch's start and end
    int timed;
    u64 t_rec, t_q0, t_q1;  // CPU times for the late-frame recorder (mac/hitch.c): recording began, submit began and returned
    Garbage garbage[1024];  // released once this batch has finished
    int ngarbage;
    // for a report if the GPU gets stuck on this batch
    u64 tl, first_draw, ndraw, big_n;
    u64 recent[8][2];  // VS, PS of the last draws
    u64 big_vs, big_ps;
} Slot;

static struct {
    int ok;
    VkDevice dev;
    pthread_mutex_t m;
    Slot slot[NSLOT];
    u64 batch_t0;  // when the batch being recorded was begun
    int cur;
    VkCommandPool pool;  // current slot's
    VkCommandBuffer cb;
    VkFence fence;
    int recording, rendering;
    int fb;  // D1_FEEDBACK_LOOP
    int eds3_ok, gpl_ok;
#ifdef VK_EXT_extended_dynamic_state3
    D1VkEds3Fns eds3;
#endif
    VkDescriptorSetLayout cs_dsl;  // D1_COMPUTE: made at the first dispatch
    VkPipelineLayout cs_pl;
    VkDescriptorSet cs_set;
    VkDescriptorSetLayout dsl;
    VkPipelineLayout pl;
    VkDescriptorPool dpool;
    // the current pass
    Target* pass_color[8];
    u32 pass_slice[8];
    Target* pass_depth;
    VkExtent2D pass_extent;
    // targets
    Target tg[MAX_TARGETS];
    u64 stamp_ctr, wctr, alias_copies;
    VkBuffer alias_buf;
    VkDeviceMemory alias_mem;
    VkDeviceSize alias_size;
    int ntg;
    Garbage garbage[1024];  // released by the current batch's targets
    int ngarbage;
    // pipelines
    struct PipeEnt { PipeKey key; VkPipeline p; u32 h; int used; struct PipeJob* job; struct PipeJob* lto_job; } *pt;  // open-addressed hash table
    u64 pipe_async, pipe_cached, pipe_skips, pipe_sync;
    _Atomic u64 gpl_fast_links, gpl_fast_link_ns, gpl_lto_queued, gpl_lto_upgrades, gpl_lto_hits;
    _Atomic u64 gpl_pre_libs, gpl_fs_libs, gpl_fo_libs, gpl_fallbacks;
    _Atomic u64 gpl_precomp_vs, gpl_precomp_ps;
    u32 pcap;
    int npipes, pipes_saved;
    VkPipelineCache pcache;
    char pcache_path[512];
    struct { u32 mask; VkShaderModule m; } gs[64];
    int ngs;
    // placeholders for textures not uploaded yet: 1D, 2D, 3D, cube, 1D array, 2D array
    VkImage ph_img[3];
    VkDeviceMemory ph_mem[3];
    VkImageView ph_view[6];
    // samplers
    struct { u64 key; VkSampler s; } smp[2 * MAX_SAMPLERS];  // past MAX_SAMPLERS: stand-ins, by the key asked for
    float max_aniso, max_lod_bias;  // device limits; max_aniso 1: no anisotropic filtering
    int nsmp;
    // upload ring (converted index buffers)
    VkBuffer up_buf;
    VkDeviceMemory up_mem;
    u8* up_map;
    u32 up_off, up_end;
    // shadow copies (this group doesn't change once made: the thread that reads the command stream uses it too)
    _Alignas(128) VkBuffer sh_buf;
    VkDeviceMemory sh_mem;
    u8* sh_map;            // the CPU's copy when sh_gpu is set
    u64 sh_dev;            // its device address
    u8* sh_gpu;            // the GPU's own memory: each batch's part is copied there before it is submitted
    int sh_ok;
    u64 vsharp_direct;
    _Alignas(128) u32 sh_from, sh_to;  // the part of it the batch being recorded still has to copy there
    u64 stencil_copies, writebacks, wb_early;
    // guest memory the command stream wrote during this batch
    struct { u64 a, b; } wr[MAX_WRITES];
    int nwr;
    int deferring;  // command-stream writes now go through the GPU queue, in order with the draws
    u64 deferred, labels;
    u64 why[8];     // batches run, by reason
    // timing since the last report (ns)
    double ts_period;   // ns per GPU timestamp tick
    u64 gpu_ns, wait_ns, rec_ns, t_last, bb_ns, tu_ns, fl_ns;
    u64 tu_frame, tu_worst, tu_worst_bytes;  // texture uploads: this frame, and the frame with most of them
    u64 tu_img, tu_worst_img;                // ... of it making the images
    u64 res_ns, emit_ns;  // D1_FRAME_TIMELINE: parts of rec_ns
    VkSemaphore tl;      // timeline semaphore: value n = the n-th batch submitted has finished
    u64 tl_val, tl_waits;  // last value signalled by a submit
    // DMA_DATA copies and fills the GPU runs in a batch (in order); tl: the batch's timeline value
#define MAX_DMA 8192
#define MAX_LAB 256
    struct { u64 a, b, src, tl; u32 val; int fill; } dma[MAX_DMA];
    u64 dma_bd[1024], dma_ba[1024];  // 64 KiB pages pending copies write (bd) or touch at all (ba)
    int dma_big;                     // copies too large for the page bits: scan the list
    int ndma;
    u64 dma_lo, dma_hi;  // bounds of all pending DMA destinations and sources (quick rejects)
    u64 dma_gpu, dma_cpu, dma_waits, dma_staged, dma_why[6];
    u64 cp_staged;
    u64 w_slot, w_dma, w_tex, w_draw, fl_ns_wait;
    u64 n_bar_img, n_bar_mem;  // pipeline barriers recorded (image layout / memory)
    u64 swz_views;             // target views made with a texture's channel selects
    int tex_short;             // a texture this draw reads found no staging room in the batch
    u64 tex_short_flushes;     // batches ended early so a draw's textures could be uploaded
    int bar_tail;                       // the last command recorded is a full memory barrier
    int pass_pend;                      // a pass ended without its full barrier: the next reader outside a pass adds it
    u64 bar_sync, sync_skips;  // g_sync at the last full barrier; barriers left out
    struct { const Target* t; u64 sync; } pend[32];  // targets of the passes pass_pend is about, and g_sync when their writes began
    int npend;
    struct { VkBuffer buf; u64 off, a; u32 len; u8 v[8]; } lab[MAX_LAB];  // fence labels waiting for the open pass to end
    int nlab;
    u64 labels_waited;
    u64 pass_sync;                      // g_sync when the open pass began
    int merge_passes;                   // D1_NO_PASS_MERGE=1: passes as before (no delayed start, pre-batch upload, clear folding or depth detach)
    const Target* dep_clamp;            // this draw's detached depth surface: still limits the render area
    int pass_same_targets;              // current draw targets match the open pass
    Target* pass_restart_out;           // output target whose pass just broke for a late texture split
    u64 pass_merges, pass_prefixes, pass_prefix_draws, pass_merge_pixels;
    u64 tex_pre_uploads, tex_pre_reuploads;
    u64 dep_detached, dep_preserved;
    u64 dma_bar_saved, ds_new, ds_reuse, ds_cached, ds_full, tex_row_copies, depth_bounds_draws, depth_clamp_draws, partial_clears, depth_grown;
    VkDescriptorSet last_set; u64 last_set_batch; int last_nw; u32 last_bind[64]; VkDescriptorImageInfo last_ii[64];
    int async_irq;
    int tsok;
    // stats
    u64 draws, skipped, flushes, region_copies, restart_rewrites;
    u64 cs_copies;
    char skip_reason[256];
    // textures read from game memory (see "textures" below)
    TexStagePool ts;
    int tex_on, bc_ok;
    VkFormat dfmt;  // depth targets: D32_SFLOAT_S8_UINT when the GPU has it
    int has_stencil;
    VkImage ph_uimg; VkDeviceMemory ph_umem; VkImageView ph_uview;  // 1x1 zero, unsigned int: placeholder for integer textures
    u64 now;  // time of the current draw
    u64 tex_dyn, tex_dyn_at, vram_room;  // limit from the GPU's free memory, when it was measured
    int mem_budget_ok;
    u64 tex_stale, tex_shared;
    u64 img_made[7];  // images created, per place: IMG_*
    u64 spare_max;    // bytes of target copies kept for reuse (see Spare)
    u64 tex_uploads, tex_reuploads, tex_deferred, tex_evicted, tex_bytes, tex_budget, tex_upload_bytes;
    char tex_unsupported[256];
} D = {.m = PTHREAD_MUTEX_INITIALIZER};

// What draws read from memory the game may write again soon is copied while the command stream is read (snap_vsharp,
// redirect_user_dumps, flat_fill). This is that side's own state, on its own cache lines: with the split on, another
// thread than the one recording does it.
static struct {
    u32 off, end;  // where in the shadow buffer the next copy goes, and the end of the part in use
    u64 batch;     // the draws with the same number here may share a copy
    struct { u64 base, nb, batch, gen; u32 bytes; } snapc[4096];  // buffers copied (gen: the table dump copied from)
    u64 redirected, cb_snaps, n_snap, n_snapcopy, snap_bytes, dump_snaps, dump_copies, snap_reuse, snap_fail, ce_fail, ce_flat,
        flat_fills, flat_dwords_total, flat_bad, flat_reuse, didx_hits, didx_walks;
} __attribute__((aligned(128))) P;

static void skip(const char* why) {
    D.skipped++;
    if (!strstr(D.skip_reason, why) && strlen(D.skip_reason) + strlen(why) + 3 < sizeof D.skip_reason) {
        if (D.skip_reason[0]) strcat(D.skip_reason, ", ");
        strcat(D.skip_reason, why);
    }
}

#define CK(x)                                                         \
    do {                                                              \
        VkResult r_ = (x);                                            \
        static unsigned n_;                                            \
        if (r_) { if (n_++ < 8) d1_log("[draw] %s failed: %d%s", #x, r_, n_ == 8 ? " (not said again)" : ""); return -1; } \
    } while (0)

// ------------------------------------------------------------------------------------------
// formats
static VkFormat cb_format(u32 fmt, u32 num) {
#define PICK(un, sn, ui, si, sr, fl) \
    return num == 0 ? un : num == 1 ? sn : num == 4 ? ui : num == 5 ? si : num == 6 ? sr : num == 7 ? fl : un
    switch (fmt) {
    case 1: PICK(VK_FORMAT_R8_UNORM, VK_FORMAT_R8_SNORM, VK_FORMAT_R8_UINT, VK_FORMAT_R8_SINT, VK_FORMAT_R8_SRGB, VK_FORMAT_R8_UNORM);
    case 2: PICK(VK_FORMAT_R16_UNORM, VK_FORMAT_R16_SNORM, VK_FORMAT_R16_UINT, VK_FORMAT_R16_SINT, VK_FORMAT_R16_UNORM, VK_FORMAT_R16_SFLOAT);
    case 3: PICK(VK_FORMAT_R8G8_UNORM, VK_FORMAT_R8G8_SNORM, VK_FORMAT_R8G8_UINT, VK_FORMAT_R8G8_SINT, VK_FORMAT_R8G8_SRGB, VK_FORMAT_R8G8_UNORM);
    case 4: PICK(VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32_UINT, VK_FORMAT_R32_SINT, VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32_SFLOAT);
    case 5: PICK(VK_FORMAT_R16G16_UNORM, VK_FORMAT_R16G16_SNORM, VK_FORMAT_R16G16_UINT, VK_FORMAT_R16G16_SINT, VK_FORMAT_R16G16_UNORM, VK_FORMAT_R16G16_SFLOAT);
    case 6: case 7: return VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    case 8: case 9: return num == 4 ? VK_FORMAT_A2B10G10R10_UINT_PACK32 : VK_FORMAT_A2B10G10R10_UNORM_PACK32;
    case 10: PICK(VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_SNORM, VK_FORMAT_R8G8B8A8_UINT, VK_FORMAT_R8G8B8A8_SINT, VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_R8G8B8A8_UNORM);
    case 11: PICK(VK_FORMAT_R32G32_SFLOAT, VK_FORMAT_R32G32_SFLOAT, VK_FORMAT_R32G32_UINT, VK_FORMAT_R32G32_SINT, VK_FORMAT_R32G32_SFLOAT, VK_FORMAT_R32G32_SFLOAT);
    case 12: PICK(VK_FORMAT_R16G16B16A16_UNORM, VK_FORMAT_R16G16B16A16_SNORM, VK_FORMAT_R16G16B16A16_UINT, VK_FORMAT_R16G16B16A16_SINT, VK_FORMAT_R16G16B16A16_UNORM, VK_FORMAT_R16G16B16A16_SFLOAT);
    case 13: case 14: PICK(VK_FORMAT_R32G32B32A32_SFLOAT, VK_FORMAT_R32G32B32A32_SFLOAT, VK_FORMAT_R32G32B32A32_UINT, VK_FORMAT_R32G32B32A32_SINT, VK_FORMAT_R32G32B32A32_SFLOAT, VK_FORMAT_R32G32B32A32_SFLOAT);
    case 16: return VK_FORMAT_R5G6B5_UNORM_PACK16;
    case 17: return VK_FORMAT_A1R5G5B5_UNORM_PACK16;
    case 19: return VK_FORMAT_R4G4B4A4_UNORM_PACK16;
    default: return VK_FORMAT_UNDEFINED;
    }
#undef PICK
}

// ------------------------------------------------------------------------------------------
// command buffer and batches
static void image_barrier_cb(VkCommandBuffer cb, VkImage img, int depth) {
    VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL, 0, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT,
                              VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, img,
                              {depth ? (VK_IMAGE_ASPECT_DEPTH_BIT | (D.has_stencil ? VK_IMAGE_ASPECT_STENCIL_BIT : 0)) : VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS}};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &b);
    D.n_bar_img++;
}
static void image_barrier(VkImage img, int depth) {
    image_barrier_cb(D.cb, img, depth);
    D.bar_tail = 0;  // covers this image only, not buffer memory
}
// Counts the flushes and waits in the game's command stream. The console's GPU shows a draw nothing an earlier draw
// wrote until the game asks for that, so between two of them passes need no full barrier (which idles the GPU).
// D1_GAME_SYNC=0: a full barrier after every pass.
static u64 g_sync = 1;
void d1_draw_note_sync(void) { g_sync++; }
static int game_sync(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("D1_GAME_SYNC"); on = !e || strcmp(e, "0"); }
    return on;
}
// A flush in the command stream then costs a full barrier only when a draw samples a target whose writes it covers,
// not a restart of whatever pass is open. D1_LAZY_BARRIER=0: restart the pass at the flush.
static int lazy_barrier(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("D1_LAZY_BARRIER"); on = !e || strcmp(e, "0"); }
    return on;
}
// Why passes were ended (the function that did it), for [gpupass].
static struct { const char* by; u64 n; } g_ends[24];
static void count_end(const char* by) {
    for (int i = 0; i < 24; i++) {
        if (g_ends[i].by && g_ends[i].by != by) continue;
        g_ends[i].by = by;
        g_ends[i].n++;
        return;
    }
}
// Copies between two ranges of memory recorded since the last full barrier (copy_run).
static struct { u64 a, b; int write; } g_run_of[64];
static int g_nrun;
#ifdef __APPLE__
static void cp_barrier_done(void);
static void cp_collect(int slot);
#endif
// D1_VERTEX_OVERLAP (Apple's default; 0 turns it off): a barrier that only makes targets ready for a pixel shader lets the
// next pass's vertices run while the pass before still shades (on a tile-based GPU, most of a pass's cost). Those targets
// stay in g_vlate until a full barrier: a vertex shader that samples one asks for it. Vertices and constants come from game memory,
// which passes don't write; whatever does (copies, labels) leaves g_vmem set until its full barrier.
static const Target* g_vlate[64];
static int g_nvlate, g_vmem = 1, g_light, g_light_pass, g_tex_vs, g_overlap_turn = 1;
static u64 g_nlight;
static int vertex_overlap(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("D1_VERTEX_OVERLAP");
#ifdef __APPLE__
        on = !e || strcmp(e, "0");
#else
        on = e && !strcmp(e, "1");
#endif
    }
    return on && g_overlap_turn;
}
static void memory_barrier(void) {
    int light = g_light && !g_vmem && !g_nrun && vertex_overlap() && g_nvlate + D.npend + 9 <= 64;
    if (light) {
        for (int i = 0; i < D.npend; i++) g_vlate[g_nvlate++] = D.pend[i].t;
        if (g_light_pass) {  // the pass that just ended
            for (int i = 0; i < 8; i++) if (D.pass_color[i]) g_vlate[g_nvlate++] = D.pass_color[i];
            if (D.pass_depth) g_vlate[g_nvlate++] = D.pass_depth;
        }
        g_nlight++;
    } else { g_nvlate = 0; g_vmem = 0; }
    g_nrun = 0;
#ifdef __APPLE__
    cp_barrier_done();
#endif
    D.pass_pend = 0;
    D.npend = 0;
    D.bar_sync = g_sync;
    VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
    vkCmdPipelineBarrier(D.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                         light ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT |
                                 VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT
                               : VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
    D.n_bar_mem++;
    D.bar_tail = 1;
}

static int same_images(const VkDescriptorImageInfo* a, const VkDescriptorImageInfo* b, int n) {
    for (int i = 0; i < n; i++)
        if (a[i].sampler != b[i].sampler || a[i].imageView != b[i].imageView || a[i].imageLayout != b[i].imageLayout) return 0;
    return 1;
}
// Descriptor sets already written this batch, found by what they hold, so draws that go back and forth between
// materials share them (the idea is Excellence308's). One entry per hash bucket: a newer set takes the place.
// Views and samplers are not destroyed while a batch that names them is being recorded, so a handle means one object.
// D1_DESC_CACHE=0: only the draw before's set is reused.
#define DS_CACHE 2048
typedef struct { VkDescriptorSet set; u64 batch, hash; int n; u32 bind[BIND_COUNT]; VkDescriptorImageInfo ii[BIND_COUNT]; } DsEnt;
static u64 ds_hash(const u32* bind, const VkDescriptorImageInfo* ii, int n) {
    u64 h = 0xcbf29ce484222325ull ^ (u64)n;
    for (int i = 0; i < n; i++) {
        h = (h ^ (u64)ii[i].imageView ^ ((u64)bind[i] << 56)) * 0x100000001b3ull;
        h = (h ^ (u64)ii[i].sampler) * 0x100000001b3ull;
    }
    return h ^ (h >> 29);
}
// The entry hash h falls in; NULL when the cache is off.
static DsEnt* ds_entry(u64 h) {
    static DsEnt* t;
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("D1_DESC_CACHE");
        on = (!e || strcmp(e, "0")) && (t = calloc(DS_CACHE, sizeof *t));
    }
    return on ? &t[h & (DS_CACHE - 1)] : NULL;
}

// The thread recording a draw (it holds D.m), 0 none: not a __thread flag, which is a function call
// per access with MinGW. Only that thread's own id can compare equal.
static u64 g_holder;
static u64 thread_id(void) {
#ifdef _WIN32
    u32 tid;
    __asm__("movl %%gs:0x48, %0" : "=r"(tid));  // the TEB's thread id
    return tid;
#else
    return (u64)pthread_self();
#endif
}
static int holding(void) { return __atomic_load_n(&g_holder, __ATOMIC_RELAXED) == thread_id(); }
// The GPU thread reads the clock several times a draw (timing stats, texture ages): the TSC
// (constant rate on every CPU d1native runs on) is a few times cheaper than clock_gettime.
static u64 now_ns(void) {
    static double ns_per_tick = -1;
    if (ns_per_tick < 0) { u64 f = d1_tsc_freq(); ns_per_tick = f ? 1e9 / (double)f : 0; }
    if (ns_per_tick > 0) return (u64)((double)__builtin_ia32_rdtsc() * ns_per_tick);
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u64)t.tv_sec * 1000000000ull + t.tv_nsec;
}

// The [time] line's split of a draw, read only with D1_FRAME_TIMELINE=1 (0 otherwise: nothing is timed).
u64 d1_prof_xlat_ns, d1_prof_ce_ns;
u64 d1_prof_now(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("D1_FRAME_TIMELINE"); on = e && *e == '1'; }
    return on ? now_ns() : 0;
}

static void hang_report(Slot* sl, const char* who) {
    char b[600]; int o = 0;
    u64 n = sl->ndraw < 8 ? sl->ndraw : 8;
    for (u64 i = 0; i < n && o < 520; i++) {
        u64* r = sl->recent[(sl->ndraw - n + i) % 8];
        o += snprintf(b + o, sizeof b - o, " VS 0x%lx/PS 0x%lx", r[0], r[1]);
    }
    d1_log("[draw] GPU still busy after 2 s (%s): batch %lu, draws %lu-%lu; biggest draw %lu vertices (VS 0x%lx PS 0x%lx); last draws:%s",
           who, sl->tl, sl->first_draw, sl->first_draw + sl->ndraw, sl->big_n, sl->big_vs, sl->big_ps, o ? b : " -");
}

// D1_GPU_PASSES: where the GPU's time goes, logged with the other stats ([gpupass]). 1 = per render pass (its
// targets), 2 = the same with each pass's pipeline statistics (what it is bound by), 3 = per draw, summed by pixel
// shader. A mark is a bottom-of-pipe timestamp; the time up to the next
// mark belongs to its key. Overlapping work goes to whatever finishes last.
#ifdef __APPLE__
#define GP_MARKS 4096  // what a Metal counter heap takes
#else
#define GP_MARKS 16384
#endif
#define GP_KEYS 512
#define GP_PASSQ 4096  // pipeline statistics: passes per batch
#define GP_STATS 4     // input vertices, vertex shader runs, clipping output primitives, fragment shader runs (bit order)
typedef struct { u64 id[4]; u32 w, h; VkFormat fmt, dfmt; int ncol; u64 ns, n, draws, idx, st[GP_STATS]; } GpKey;
static struct {
    int mode, nkey;  // mode: of the batch being recorded
    int want, every, off;  // D1_GPU_PASSES, D1_GPU_PASSES_EVERY; off: by D1_OFF_FILE or D1_AB
    u64 batches;
    u64 timed;
    VkQueryPool qp[NSLOT];
    u32 n[NSLOT];
    u16* key[NSLOT];
    GpKey k[GP_KEYS];  // [0]: outside passes, or no room for another key
    u64 ts[GP_MARKS], lost;
    VkQueryPool sqp[NSLOT];  // mode 2
    u32 sn[NSLOT];
    u16* skey[NSLOT];
    int sopen;
} g_gp;
static int gp_key(const GpKey* q) {
    for (int i = 1; i < g_gp.nkey; i++)
        if (!memcmp(g_gp.k[i].id, q->id, sizeof q->id) && g_gp.k[i].w == q->w && g_gp.k[i].h == q->h) return i;
    if (g_gp.nkey >= GP_KEYS) return 0;
    g_gp.k[g_gp.nkey] = *q;
    return g_gp.nkey++;
}
static void gp_mark(int key) {
    if (!g_gp.mode) return;
    u32 n = g_gp.n[D.cur];
    if (n >= GP_MARKS) { g_gp.lost++; return; }
    vkCmdWriteTimestamp(D.cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, g_gp.qp[D.cur], n);
    g_gp.key[D.cur][n] = (u16)key;
    g_gp.n[D.cur] = n + 1;
}
static void gp_stats_begin(int key) {
    if (g_gp.mode != 2 || g_gp.sn[D.cur] >= GP_PASSQ) return;
    vkCmdBeginQuery(D.cb, g_gp.sqp[D.cur], g_gp.sn[D.cur], 0);
    g_gp.skey[D.cur][g_gp.sn[D.cur]] = (u16)key;
    g_gp.sopen = 1;
}
static void gp_stats_end(void) {
    if (!g_gp.sopen) return;
    vkCmdEndQuery(D.cb, g_gp.sqp[D.cur], g_gp.sn[D.cur]++);
    g_gp.sopen = 0;
}
static void gp_collect(int slot) {
    for (u32 i = 0; g_gp.want == 2 && i < g_gp.sn[slot]; i++) {
        u64 v[GP_STATS];
        if (vkGetQueryPoolResults(D.dev, g_gp.sqp[slot], i, 1, sizeof v, v, sizeof v, VK_QUERY_RESULT_64_BIT)) continue;
        for (int j = 0; j < GP_STATS; j++) g_gp.k[g_gp.skey[slot][i]].st[j] += v[j];
    }
    u32 n = g_gp.n[slot];
    if (n < 2) return;
    if (vkGetQueryPoolResults(D.dev, g_gp.qp[slot], 0, n, n * 8ull, g_gp.ts, 8, VK_QUERY_RESULT_64_BIT)) return;
    for (u32 i = 0; i + 1 < n; i++) {
        GpKey* k = &g_gp.k[g_gp.key[slot][i]];
        double ns = g_gp.ts[i] && g_gp.ts[i + 1] > g_gp.ts[i] ? (g_gp.ts[i + 1] - g_gp.ts[i]) * D.ts_period : 0;
        if (ns < 1e9) k->ns += (u64)ns;  // more: a mark the driver never wrote
        k->n++;
    }
}
// Copies between passes, by what they are for: the mark before one is its own, the next one is "outside" again.
static const char* const g_gp_names[] = {"-", "the game's DMA", "inline write", "same memory, another format", "layers added", "target grown",
                                         "corner of a target", "the game's copy_rect", "target as 3D", "target row as 1D", "texture upload", "stencil for reading", "target back to memory", "upscaling",
                                         "full-screen draws as compute"};
static u64 g_between[16];  // times the first thing after a pass was this: each is a stop between two passes
static int g_was_pass;
static void gp_copy(int what) {
    if (g_was_pass) { g_between[what & 15]++; g_was_pass = 0; }
    if (!g_gp.mode) return;
    GpKey q = {.id = {(u64)what, 0, ~0ull}};
    int k = gp_key(&q);
    g_gp.k[k].draws++;
    gp_mark(k);
}
static const char* vk_fmt_name(VkFormat f);
static void gp_report(double secs) {
    if (!g_gp.want || secs <= 0) return;
    if (g_gp.every > 1) {
        if (g_gp.timed) {
            double scale = (double)g_gp.batches / g_gp.timed;
            d1_log("[gpupass] %lu of %lu batches timed, scaled up:", g_gp.timed, g_gp.batches);
            secs /= scale;  // every figure below is divided by it
        }
        int none = !g_gp.timed;
        g_gp.timed = g_gp.batches = 0;
        if (none) return;
    }
    u64 all = 0;
    for (int i = 0; i < g_gp.nkey; i++) all += g_gp.k[i].ns;
    d1_log("[gpupass] %.1f ms of GPU work a second, by %s (%d kinds, %lu marks lost):", all / 1e6 / secs,
           g_gp.want > 2 ? "pixel shader" : "render pass", g_gp.nkey - 1, g_gp.lost);
    for (int r = 0; r < 25; r++) {
        GpKey* b = NULL;
        for (int i = 0; i < g_gp.nkey; i++) if (g_gp.k[i].ns && (!b || g_gp.k[i].ns > b->ns)) b = &g_gp.k[i];
        if (!b) break;
        if (b == g_gp.k) d1_log("[gpupass] %5.1f%% %7.2f ms/s outside passes: copies, clears, uploads", b->ns * 100.0 / all, b->ns / 1e6 / secs);
        else if (b->id[2] == ~0ull)
            d1_log("[gpupass] %5.1f%% %7.2f ms/s %6.1f/s copy: %s", b->ns * 100.0 / all, b->ns / 1e6 / secs, b->draws / secs, g_gp_names[b->id[0]]);
        else
            d1_log("[gpupass] %5.1f%% %7.2f ms/s %6.1f/s, %.0f draws/s: %s%lx %ux%u, %d colour %s, depth %s 0x%lx", b->ns * 100.0 / all, b->ns / 1e6 / secs,
                   b->n / secs, b->draws / secs, g_gp.want > 2 ? "PS 0x" : "0x", b->id[0], b->w, b->h, b->ncol, vk_fmt_name(b->fmt),
                   b->dfmt ? vk_fmt_name(b->dfmt) : "-", b->id[1]);
        if (b != g_gp.k && b->id[2] != ~0ull && g_gp.want == 2)
            d1_log("[gpupass]        M/s: %.2f indices drawn, %.2f input vertices, %.2f vertex shader runs, %.2f primitives after clipping, %.1f fragment shader runs",
                   b->idx / 1e6 / secs, b->st[0] / 1e6 / secs, b->st[1] / 1e6 / secs, b->st[2] / 1e6 / secs, b->st[3] / 1e6 / secs);
        b->ns = 0;
    }
    for (int i = 0; i < g_gp.nkey; i++) {
        GpKey* k = &g_gp.k[i];
        k->ns = k->n = k->draws = k->idx = 0;
        memset(k->st, 0, sizeof k->st);
    }
    g_gp.lost = 0;
    for (int i = 0; i < 24 && g_ends[i].by; i++) {
        if (g_ends[i].n) d1_log("[gpupass] %7.1f/s passes ended: %s", g_ends[i].n / secs, g_ends[i].by);
        g_ends[i].n = 0;
    }
}
static int g_gp_pass;  // the key of the open pass
static int g_turn, g_copy_turn = 1, g_meas_turn = 1;  // D1_AB, D1_OFF_FILE
static const char* ab_what(void);
// D1_GPU_PASSES_EVERY=N: only one batch in N is timed, the others carry no mark at all, and the log's figures are
// scaled up to all of them. A batch is picked by a multiplicative hash of its number: a fixed step could always meet
// the same part of the frame.
static void gp_pick(void) {
    g_gp.batches++;
    g_gp.mode = !g_gp.off && (g_gp.every < 2 || (u32)((g_gp.batches * 0x9E3779B97F4A7C15ull) >> 40) % (u32)g_gp.every == 0) ? g_gp.want : 0;
    g_gp.timed += g_gp.mode != 0;
}

// A batch's slot is reused only once the GPU has finished the batch that last used it.
static void slot_retire(Slot* sl) {
    if (!sl->pending) return;
    u64 t0 = now_ns();
    u64 ws0 = d1_ws_now();
    VkResult r = vkWaitForFences(D.dev, 1, &sl->fence, 1, 2000000000ull);
    d1_ws_add("batch slot fence", (u64)__builtin_return_address(0), ws0);
    if (r == VK_TIMEOUT) { hang_report(sl, "slot reuse"); r = vkWaitForFences(D.dev, 1, &sl->fence, 1, 8000000000ull); }
    { u64 dt = now_ns() - t0; D.wait_ns += dt; D.w_slot += dt; if (holding()) D.w_draw += dt; }
    if (!r && sl->timed) {
        u64 ts[2];
        if (vkGetQueryPoolResults(D.dev, sl->qp, 0, 2, sizeof ts, ts, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS && ts[1] > ts[0])
            D.gpu_ns += (u64)((ts[1] - ts[0]) * D.ts_period);
        d1_ftl_gpu_time(sl->tl, (u64)((ts[1] - ts[0]) * D.ts_period));
#ifdef __APPLE__
        d1m_hitch_gpu('G', sl->tl, sl->t_rec, sl->t_q0, sl->t_q1, d1m_gpu_ns(ts[0], D.ts_period), d1m_gpu_ns(ts[1], D.ts_period), sl->ndraw);
#endif
        gp_collect((int)(sl - D.slot));
    }
    if (r) {
        hang_report(sl, "given up");
        d1_gpu_gone("waiting for a batch of draws to finish", r);
    }
    vkResetFences(D.dev, 1, &sl->fence);
    vkResetCommandPool(D.dev, sl->pool, 0);
    sl->npiece = 0;
    for (int i = 0; i <= RP_THREADS; i++)
        if (sl->rec[i].used) { vkResetCommandPool(D.dev, sl->rec[i].pool, 0); sl->rec[i].used = 0; }
    vkResetDescriptorPool(D.dev, sl->dpool, 0);
#ifdef __APPLE__
    cp_collect((int)(sl - D.slot));
#endif
    for (int i = 0; i < sl->ngarbage; i++) {
        if (sl->garbage[i].pipe) {
            if (vkDestroyPipeline) vkDestroyPipeline(D.dev, sl->garbage[i].pipe, NULL);
            continue;
        }
        vkDestroyImageView(D.dev, sl->garbage[i].view, NULL);
        vkDestroyImage(D.dev, sl->garbage[i].img, NULL);
        vkFreeMemory(D.dev, sl->garbage[i].mem, NULL);
    }
    sl->ngarbage = 0;
    sl->tex_cb_open = 0;
    tex_stage_retire(&D.ts, &sl->tstage, D.now ? D.now : now_ns());
    sl->pending = 0;
}
static void stage_reclaim_completed(void* ctx, u64 now) {
    (void)ctx;
    if (!D.tl) return;
    u64 done = 0;
    if (vkGetSemaphoreCounterValue(D.dev, D.tl, &done) != VK_SUCCESS) return;
    for (int i = 0; i < NSLOT; i++) {
        Slot* sl = &D.slot[i];
        if (sl->pending && sl->tl && sl->tl <= done) tex_stage_retire(&D.ts, &sl->tstage, now);
    }
}
// Waits for the oldest unfinished batch that holds staging memory; 0 when there is none.
static int stage_wait_oldest(void* ctx) {
    (void)ctx;
    for (int i = 0; i < NSLOT; i++) {
        Slot* sl = &D.slot[(D.cur + i) % NSLOT];
        if (sl->pending && (sl->tstage.ts_end > D.ts.ts_read || sl->tstage.spill)) { slot_retire(sl); return 1; }
    }
    return 0;
}
static int any_pending(void) {
    for (int i = 0; i < NSLOT; i++) if (D.slot[i].pending) return 1;
    return 0;
}
static void wait_idle_locked(void) {
    for (int i = 0; i < NSLOT; i++) slot_retire(&D.slot[(D.cur + i) % NSLOT]);
    if (!D.recording) {
        D.ts.ts_read = D.ts.ts_write;
        D.ndma = 0; D.dma_lo = ~0ull; D.dma_hi = 0; memset(D.dma_bd, 0, sizeof D.dma_bd); memset(D.dma_ba, 0, sizeof D.dma_ba); D.dma_big = 0;
    }
}

// What a command buffer has bound and set, so a draw binds and sets only what differs from the draw before (bindings
// outlast render passes). One for each command buffer being recorded. D1_BIND_CACHE=0: every draw binds.
typedef struct {
    VkViewport vp;
    VkRect2D sc;
    u32 cull, front, topo, restart, dte, dwe, dcop, dbt, sten;
    float dlo, dhi, bias[3], blend_const[4];
    u32 sop[2][4], cmask[2], wmask[2], ref[2];
    u32 eds3_tmask;
    u32 eds3_blend[8];
    u8 eds3_ncolor;
} DynState;
typedef struct {
    VkCommandBuffer cb;
    struct { VkPipeline pipe; VkDescriptorSet set; VkBuffer ib; u64 ioff; VkIndexType itype; } bound;
    DynState dyn;
    int dyn_ok;  // dyn is what cb has
#ifdef VK_EXT_extended_dynamic_state3
    struct {
        u8 wmask_valid, en_valid, eq_valid;
        u8 en_bits;
        u32 tmask;
        u32 eq[8];
    } eds3;
#endif
    u64 dyn_sets, dyn_skips, binds_skipped;  // counted since the start
} Rec;
static Rec g_rec;  // D.cb's
static void rec_reset(Rec* r, VkCommandBuffer cb) {
    r->cb = cb;
    r->dyn_ok = 0;
    memset(&r->bound, 0, sizeof r->bound);
}
static int bind_cache(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("D1_BIND_CACHE"); on = !e || strcmp(e, "0"); }
    return on;
}
DrawQ* d1_split;
static _Atomic u64 g_signals;  // goes up before anything the game may take as "that memory is free": a batch (labels), ...
void d1_split_signal(void) { atomic_fetch_add(&g_signals, 1); }  // ... an interrupt, a flip, a label written by the CPU
__attribute__((unused)) static int g_early_off;  // for A/B while the game runs
static void par_batch(void);
static void ab_turn(void);
static void begin_batch(void) {
    if (D.recording) return;
    u64 tb0 = now_ns();
    D.batch_t0 = tb0;
    Slot* sl = &D.slot[D.cur];
    slot_retire(sl);
    D.cb = sl->cb; D.pool = sl->pool; D.fence = sl->fence; D.dpool = sl->dpool;
    D.bar_tail = 0;
    D.last_set = VK_NULL_HANDLE;
    sl->first_draw = D.draws; sl->ndraw = 0; sl->big_n = 0;
    D.up_off = (u32)D.cur * SLOT_UPLOAD;
    D.up_end = D.up_off + SLOT_UPLOAD;
    if (!d1_split) {
        P.off = D.sh_from = (u32)D.cur * SLOT_SHADOW;
        P.end = P.off + SLOT_SHADOW;
        P.batch = D.flushes + 1;
    }
    pthread_mutex_lock(d1vk_lock());
    d1vk_sync_memory();
    pthread_mutex_unlock(d1vk_lock());
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    vkBeginCommandBuffer(D.cb, &bi);
    rec_reset(&g_rec, D.cb);
    par_batch();
    D.recording = 1;
    D.rendering = 0;
    sl->tex_cb_open = 0;
    D.pass_same_targets = 0;
    D.pass_restart_out = NULL;
    memset(D.pass_color, 0, sizeof D.pass_color);
    D.pass_depth = NULL;
    sl->timed = D.tsok;
#ifdef __APPLE__
    sl->t_rec = d1m_hitch_now();
#endif
    if (D.tsok) {
        vkCmdResetQueryPool(D.cb, sl->qp, 0, 2);
        vkCmdWriteTimestamp(D.cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, sl->qp, 0);
        g_gp.n[D.cur] = g_gp.sn[D.cur] = 0;
        ab_turn();
        if (g_gp.want && !ab_what()) gp_pick();
        else if (g_gp.want && g_gp.every > 1) { g_gp.off = !g_meas_turn; gp_pick(); }
        if (g_gp.mode) { vkCmdResetQueryPool(D.cb, g_gp.qp[D.cur], 0, GP_MARKS); g_gp.n[D.cur] = 0; gp_mark(0); }
        if (g_gp.mode == 2) { vkCmdResetQueryPool(D.cb, g_gp.sqp[D.cur], 0, GP_PASSQ); g_gp.sn[D.cur] = 0; }
    }
    memory_barrier();  // after everything earlier on the queue, including batches still running
    D.bb_ns += now_ns() - tb0;
}


// ------------------------------------------------------------------------------------------
// Frame captures also save what each render pass left in its targets (scaled down, as PPM
// images plus value ranges), so a capture shows where in the frame the picture goes wrong.
__attribute__((weak)) int d1_capture_active(void);
__attribute__((weak)) int d1_mem_valid(u64 addr, u64 len);

static void flush_locked(void);
#define MAX_DUMPS 600
#define DUMP_W 640
typedef struct {
    VkBuffer buf;
    VkDeviceMemory mem;
    void* map;
    u32 w, h, srcw, srch, draw, seq;
    int rt, depth, srgb, stencil;  // stencil: the depth copy is followed by the 8-bit stencil
    VkFormat fmt;
    u64 addr;
} Dump;
static Dump g_dump[MAX_DUMPS];
static int g_ndump, g_dump_seq, g_cap_on;
static u64 g_cap_base, g_last_drawn;  // draws numbered as in the capture's draws.txt
static VkImage g_dtmp;
static VkDeviceMemory g_dtmp_mem;
static int g_dtmp_fresh;

static int blittable(VkFormat f) {
    switch (f) {
    case VK_FORMAT_R8_UNORM: case VK_FORMAT_R8G8_UNORM: case VK_FORMAT_R8G8B8A8_UNORM: case VK_FORMAT_R8G8B8A8_SRGB:
    case VK_FORMAT_R16_SFLOAT: case VK_FORMAT_R16G16_SFLOAT: case VK_FORMAT_R16G16B16A16_SFLOAT: case VK_FORMAT_R16_UNORM:
    case VK_FORMAT_R16G16_UNORM: case VK_FORMAT_R16G16B16A16_UNORM: case VK_FORMAT_R32_SFLOAT: case VK_FORMAT_R32G32_SFLOAT:
    case VK_FORMAT_R32G32B32A32_SFLOAT: case VK_FORMAT_A2B10G10R10_UNORM_PACK32: case VK_FORMAT_B10G11R11_UFLOAT_PACK32:
    case VK_FORMAT_R5G6B5_UNORM_PACK16: return 1;
    default: return 0;
    }
}

static int dump_buffer(Dump* d, VkDeviceSize size) {
    VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE};
    if (vkCreateBuffer(D.dev, &bi, NULL, &d->buf)) return -1;
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(D.dev, d->buf, &mr);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size,
                               d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
    if (vkAllocateMemory(D.dev, &ai, NULL, &d->mem)) { vkDestroyBuffer(D.dev, d->buf, NULL); return -1; }
    vkBindBufferMemory(D.dev, d->buf, d->mem, 0);
    if (vkMapMemory(D.dev, d->mem, 0, VK_WHOLE_SIZE, 0, &d->map)) return -1;
    return 0;
}

// Not with the split on: the reader begins a capture while the last frame's draws are still being recorded, and turns
// the split off before the first draw that belongs to it.
static int capturing(void) { return !d1_split && d1_capture_active && d1_capture_active(); }
// call right after the pass's rendering has ended
static void dump_pass_targets(void) {
    if (!capturing() || g_ndump >= MAX_DUMPS) return;
    D.bar_tail = 0;  // the snapshot copies come after end_rendering's barrier
    g_dump_seq++;
    if (!g_dtmp) {
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D, VK_FORMAT_R16G16B16A16_SFLOAT, {DUMP_W, DUMP_W, 1}, 1, 1,
                                VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_SHARING_MODE_EXCLUSIVE};
        if (vkCreateImage(D.dev, &ii, NULL, &g_dtmp)) { g_dtmp = VK_NULL_HANDLE; return; }
        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(D.dev, g_dtmp, &mr);
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
        vkAllocateMemory(D.dev, &ai, NULL, &g_dtmp_mem);
        vkBindImageMemory(D.dev, g_dtmp, g_dtmp_mem, 0);
        g_dtmp_fresh = 1;
    }
    if (g_dtmp_fresh) { image_barrier(g_dtmp, 0); g_dtmp_fresh = 0; }
    Target* list[9];
    int n = 0;
    for (int i = 0; i < 8; i++) list[n++] = D.pass_color[i];
    list[n++] = D.pass_depth;
    for (int i = 0; i < n && g_ndump < MAX_DUMPS; i++) {
        Target* t = list[i];
        if (!t || t->fresh) continue;
        Dump* d = &g_dump[g_ndump];
        memset(d, 0, sizeof *d);
        d->addr = t->addr; d->srcw = t->w; d->srch = t->h; d->fmt = t->fmt; d->depth = t->depth;
        d->rt = i == 8 ? -1 : i; d->draw = (u32)g_last_drawn; d->seq = (u32)g_dump_seq;
        d->srgb = t->fmt == VK_FORMAT_R8G8B8A8_SRGB;
        if (t->depth) {  // depth can't be blitted to colour: copy it whole, scale on the CPU
            d->w = t->w; d->h = t->h;
            d->stencil = t->aview != VK_NULL_HANDLE;
            if (dump_buffer(d, (VkDeviceSize)t->w * t->h * (d->stencil ? 5 : 4))) continue;
            VkBufferImageCopy c = {0, 0, 0, {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1}, {0, 0, 0}, {t->w, t->h, 1}};
            vkCmdCopyImageToBuffer(D.cb, t->img, VK_IMAGE_LAYOUT_GENERAL, d->buf, 1, &c);
            if (d->stencil) {  // the stencil after it, one byte per pixel
                VkBufferImageCopy sc = {(VkDeviceSize)t->w * t->h * 4, 0, 0, {VK_IMAGE_ASPECT_STENCIL_BIT, 0, 0, 1}, {0, 0, 0}, {t->w, t->h, 1}};
                vkCmdCopyImageToBuffer(D.cb, t->img, VK_IMAGE_LAYOUT_GENERAL, d->buf, 1, &sc);
            }
        } else {
            if (!blittable(t->fmt)) continue;
            u32 w = t->w, h = t->h;
            if (w > DUMP_W) { h = (u32)((u64)h * DUMP_W / w); w = DUMP_W; }
            if (h > DUMP_W) { w = (u32)((u64)w * DUMP_W / h); h = DUMP_W; }
            if (!w) w = 1;
            if (!h) h = 1;
            d->w = w; d->h = h;
            if (dump_buffer(d, (VkDeviceSize)w * h * 8)) continue;
            VkImageBlit b = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{0, 0, 0}, {(s32)t->w, (s32)t->h, 1}},
                             {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{0, 0, 0}, {(s32)w, (s32)h, 1}}};
            vkCmdBlitImage(D.cb, t->img, VK_IMAGE_LAYOUT_GENERAL, g_dtmp, VK_IMAGE_LAYOUT_GENERAL, 1, &b, VK_FILTER_NEAREST);
            memory_barrier();
            VkBufferImageCopy c = {0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {w, h, 1}};
            vkCmdCopyImageToBuffer(D.cb, g_dtmp, VK_IMAGE_LAYOUT_GENERAL, d->buf, 1, &c);
        }
        memory_barrier();
        g_ndump++;
    }
}

static float half_to_float(u16 h) {
    u32 s = (u32)(h >> 15) << 31, e = (h >> 10) & 0x1f, m = h & 0x3ff, u;
    if (!e) { if (!m) u = s; else { e = 127 - 15 + 1; while (!(m & 0x400)) { m <<= 1; e--; } m &= 0x3ff; u = s | e << 23 | m << 13; } }
    else if (e == 31) u = s | 0x7f800000 | m << 13;
    else u = s | (e + 127 - 15) << 23 | m << 13;
    float f; memcpy(&f, &u, 4); return f;
}

static const char* vk_fmt_name(VkFormat f) {
    switch (f) {
    case VK_FORMAT_R8_UNORM: return "R8"; case VK_FORMAT_R8G8_UNORM: return "RG8"; case VK_FORMAT_R8G8B8A8_UNORM: return "RGBA8";
    case VK_FORMAT_R8G8B8A8_SRGB: return "RGBA8_SRGB"; case VK_FORMAT_R16_SFLOAT: return "R16F"; case VK_FORMAT_R16G16_SFLOAT: return "RG16F";
    case VK_FORMAT_R16G16B16A16_SFLOAT: return "RGBA16F"; case VK_FORMAT_R16_UNORM: return "R16"; case VK_FORMAT_R16G16_UNORM: return "RG16";
    case VK_FORMAT_R32_SFLOAT: return "R32F"; case VK_FORMAT_R32G32_SFLOAT: return "RG32F"; case VK_FORMAT_R32G32B32A32_SFLOAT: return "RGBA32F";
    case VK_FORMAT_A2B10G10R10_UNORM_PACK32: return "RGB10A2"; case VK_FORMAT_B10G11R11_UFLOAT_PACK32: return "R11G11B10F";
    case VK_FORMAT_D32_SFLOAT: case VK_FORMAT_D32_SFLOAT_S8_UINT: return "D32"; default: return "other";
    }
}

// Called by the capture when the frame is complete: waits for the GPU and writes the images.
static void write_snapshots(const char* dir, Dump* dumps, int ndump) {
    char path[1400];
    snprintf(path, sizeof path, "%s/targets", dir);
    mkdir(path, 0755);
    snprintf(path, sizeof path, "%s/targets/index.txt", dir);
    FILE* idx = fopen(path, "w");
    if (idx) fprintf(idx, "# one line per render-target snapshot, taken when a render pass ended\n"
                          "# file  last-draw-of-pass  slot  address  format  size  min(r,g,b,a)  max(r,g,b,a)  mean(r,g,b,a)\n");
    for (int i = 0; i < ndump; i++) {
        Dump* d = &dumps[i];
        u32 ow = d->w, oh = d->h, step = 1;
        if (d->depth) { while (ow / step > DUMP_W) step++; ow = d->w / step; oh = d->h / step; }
        float mn[4] = {1e30f, 1e30f, 1e30f, 1e30f}, mx[4] = {-1e30f, -1e30f, -1e30f, -1e30f};
        double sum[4] = {0};
        float* px = malloc((size_t)ow * oh * 4 * sizeof(float));
        if (!px) continue;
        for (u32 y = 0; y < oh; y++)
            for (u32 x = 0; x < ow; x++) {
                float v[4];
                if (d->depth) {
                    float z = ((const float*)d->map)[(size_t)(y * step) * d->w + x * step];
                    v[0] = v[1] = v[2] = z; v[3] = 1;
                } else {
                    const u16* h = (const u16*)d->map + ((size_t)y * d->w + x) * 4;
                    for (int c = 0; c < 4; c++) v[c] = half_to_float(h[c]);
                }
                for (int c = 0; c < 4; c++) {
                    if (v[c] != v[c]) v[c] = 0;  // NaN
                    if (v[c] < mn[c]) mn[c] = v[c];
                    if (v[c] > mx[c]) mx[c] = v[c];
                    sum[c] += v[c];
                }
                memcpy(&px[((size_t)y * ow + x) * 4], v, sizeof v);
            }
        double np = (double)ow * oh;
        char name[160];
        snprintf(name, sizeof name, "%03d_d%u_%s_%010lx_%s_%ux%u.ppm", i, d->draw, d->rt < 0 ? "depth" : (char[]){'r', 't', (char)('0' + d->rt), 0},
                 d->addr, vk_fmt_name(d->fmt), d->srcw, d->srch);
        snprintf(path, sizeof path, "%s/targets/%s", dir, name);
        FILE* f = fopen(path, "wb");
        if (f) {
            // show the range that's there: values above 1 (HDR) are scaled down, depth is stretched
            float top = 1;
            for (int c = 0; c < 3; c++) if (mx[c] > top) top = mx[c];
            float lo = d->depth ? mn[0] : 0, span = d->depth ? (mx[0] - mn[0] > 1e-9f ? mx[0] - mn[0] : 1) : top;
            fprintf(f, "P6\n%u %u\n255\n", ow, oh);
            for (size_t p = 0; p < (size_t)ow * oh; p++) {
                u8 rgb[3];
                for (int c = 0; c < 3; c++) {
                    float v = (px[p * 4 + c] - lo) / span;
                    if (v < 0) v = 0;
                    if (v > 1) v = 1;
                    if (d->srgb) v = powf(v, 1 / 2.2f);
                    rgb[c] = (u8)(v * 255 + 0.5f);
                }
                fwrite(rgb, 1, 3, f);
            }
            fclose(f);
        }
        if (d->depth && d->stencil) {  // the stencil next to it: raw 8-bit values, full size
            char sp[1500];
            snprintf(sp, sizeof sp, "%s/targets/%.*s.stencil.pgm", dir, (int)(strlen(name) - 4), name);
            FILE* fs = fopen(sp, "wb");
            if (fs) {
                fprintf(fs, "P5\n%u %u\n255\n", d->w, d->h);
                fwrite((const u8*)d->map + (size_t)d->w * d->h * 4, 1, (size_t)d->w * d->h, fs);
                fclose(fs);
            }
        }
        if (!d->depth) {  // alpha as a grey image next to it (the .ppm has none)
            char ap[1500];
            snprintf(ap, sizeof ap, "%s/targets/%.*s.alpha.pgm", dir, (int)(strlen(name) - 4), name);
            FILE* fa = fopen(ap, "wb");
            if (fa) {
                fprintf(fa, "P5\n%u %u\n255\n", ow, oh);
                for (size_t p = 0; p < (size_t)ow * oh; p++) {
                    float v = px[p * 4 + 3];
                    if (v < 0) v = 0;
                    if (v > 1) v = 1;
                    u8 b = (u8)(v * 255 + 0.5f);
                    fwrite(&b, 1, 1, fa);
                }
                fclose(fa);
            }
        }
        if (idx)
            fprintf(idx, "%s  %u  %s  0x%010lx  %s  %ux%u  (%g,%g,%g,%g)  (%g,%g,%g,%g)  (%g,%g,%g,%g)\n", name, d->draw,
                    d->rt < 0 ? "depth" : "color", d->addr, vk_fmt_name(d->fmt), d->srcw, d->srch, mn[0], mn[1], mn[2], mn[3],
                    mx[0], mx[1], mx[2], mx[3], sum[0] / np, sum[1] / np, sum[2] / np, sum[3] / np);
        free(px);
        vkUnmapMemory(D.dev, d->mem);
        vkDestroyBuffer(D.dev, d->buf, NULL);
        vkFreeMemory(D.dev, d->mem, NULL);
    }
    if (idx) fclose(idx);
    d1_log("[capture] %d render-target snapshots saved in %s/targets", ndump, dir);
}

// A fence label says the work before it is done, and only the CPU reads it. So one that arrives inside a pass is
// written when the pass ends by itself (a batch always ends it), a little later than on the console, instead of
// ending the pass and idling the GPU for it. D1_LABEL_DEFER=0: end the pass for each label.
static int label_defer(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("D1_LABEL_DEFER"); on = !e || strcmp(e, "0"); }
    return on && lazy_barrier() && game_sync();
}
// Apple's GPUs draw in tiles: a write between two passes stops drawing, starts a compute encoder and starts drawing
// again, and the game sends about 250 labels a frame. There the labels wait for the batch's end instead: the CPU can't
// see one before that anyway (the batch is submitted whole). A copy or write that touches a waiting label's memory
// sends them all first (labels_before). D1_LABEL_BATCH=0/1 turns it off or on.
static int g_lab_turn = 1;
static int label_batch(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("D1_LABEL_BATCH");
#ifdef __APPLE__
        on = !e || strcmp(e, "0");
#else
        on = e && !strcmp(e, "1");
#endif
        if (on) d1_log("[draw] fence labels are written at the end of each batch");
    }
    return on && g_lab_turn && label_defer();
}
// D1_AB=labels, compute or copies: that one on and off in turns, one stats period each, to compare them in one run (with
// D1_GPU_PASSES set, a third turn, on, times the passes).
static int g_turn_gp;
#ifdef __APPLE__
static int g_cp_turn;
#endif
static const char* ab_what(void) {
    static const char* e;
    static int got;
    if (!got) { got = 1; e = getenv("D1_AB"); if (e && !*e) e = NULL; }
    return e;
}
#ifdef __APPLE__
static int g_cp_turn, g_keep_turn = 1, g_far_turn;
// D1_OFF_FILE: a file read once a second. The names in it (labels copies compute keep shadows measure overlap) are off while they are there.
static void live_off(void) {
    static const char* f;
    static u64 next;
    static char was[128];
    if (!f && !(f = getenv("D1_OFF_FILE"))) f = "";
    if (!*f || now_ns() < next) return;
    next = now_ns() + 1000000000ull;
    char b[128] = {0};
    FILE* o = fopen(f, "r");
    if (o) { b[fread(b, 1, sizeof b - 1, o)] = 0; fclose(o); }
    if (!strcmp(b, was)) return;
    strcpy(was, b);
    g_lab_turn = !strstr(b, "labels"); g_copy_turn = !strstr(b, "copies"); g_cp_turn = !strstr(b, "compute");
    g_keep_turn = !strstr(b, "keep"); g_far_turn = !strstr(b, "shadows"); g_gp.off = !!strstr(b, "measure"); g_overlap_turn = !strstr(b, "overlap");
    extern int d1m_awake_off;
    extern int d1_even_starts_off;
    d1_even_starts_off = !!strstr(b, "starts");
    g_early_off = !!strstr(b, "early");
    d1m_awake_off = !!strstr(b, "awake");
    extern int d1m_awake_all;
    d1m_awake_all = !!strstr(b, "steady");
    extern int d1m_hitch_off;
    d1m_hitch_off = !!strstr(b, "hitch");
    extern int d1_rect_turn, d1_before_turn;
    d1_before_turn = !strstr(b, "before");
    d1_rect_turn = !strstr(b, "rects");
    d1_log("[draw] turned off now: %s", *b ? b : "nothing");
}
#endif
// Between two batches: the turn the stats chose.
static void ab_turn(void) {
#ifdef __APPLE__
    live_off();
#endif
    const char* w = ab_what();
    if (!w) return;
    if (!g_turn_gp) g_turn_gp = g_gp.want && g_gp.every < 2 ? g_gp.want : -1;
    int on = g_turn != 1;
    if (strstr(w, "labels")) g_lab_turn = on;
    if (strstr(w, "copies")) g_copy_turn = on;
    if (strstr(w, "measure")) g_meas_turn = on;
#ifdef __APPLE__
    if (strstr(w, "compute")) g_cp_turn = on;
#endif
    g_gp.mode = g_turn == 2 ? g_turn_gp : 0;
}
// Copies that don't touch each other's memory go one after the other with no barrier between; whatever comes next adds
// it, as after a pass that ended without its own. D1_COPY_RUN=0/1 turns it off or on.
static int copy_run(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("D1_COPY_RUN");
#ifdef __APPLE__
        on = !e || strcmp(e, "0");
#else
        on = e && !strcmp(e, "1");
#endif
    }
    return on && g_copy_turn;
}
static int run_clash(u64 a, u64 n, int write) {
    for (int i = 0; i < g_nrun; i++)
        if ((write || g_run_of[i].write) && a < g_run_of[i].b && g_run_of[i].a < a + n) return 1;
    return 0;
}
// Outside a render pass. The first barrier only orders: what came before has finished when the labels are written.
static void labels_emit(void) {
    if (!D.nlab) return;
    g_vmem = 1;
    VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT};
    vkCmdPipelineBarrier(D.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 0, NULL);
    int from = 0;  // the first write since the last barrier between writes
    for (int i = 0; i < D.nlab; i++) {
        for (int j = from; j < i; j++)
            if (D.lab[i].a < D.lab[j].a + D.lab[j].len && D.lab[j].a < D.lab[i].a + D.lab[i].len) {  // in the game's order
                vkCmdPipelineBarrier(D.cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
                from = i;
                break;
            }
        vkCmdUpdateBuffer(D.cb, D.lab[i].buf, D.lab[i].off, D.lab[i].len, D.lab[i].v);
    }
    vkCmdPipelineBarrier(D.cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
    D.nlab = 0;
    D.bar_tail = 0;
}
// Linear targets to copy back into game memory. They wait here until something could read them there (the batch's end, a
// label, a DMA copy), so a target drawn to in several passes is copied once. Images dropped meanwhile live until the batch is done.
static struct { VkImage img; VkBuffer buf; VkBufferImageCopy c; u64 a, b; } g_wb[8];
static int g_nwb, g_wb_hit;

// D.rendering still guards every operation that must end the pass. Delay
// only the Vulkan begin and a learned prefix of draws, so a late non-attachment
// texture barrier, copy or upload can run before rendering instead of splitting
// a load/store pair in two.
enum { DRAW_QUEUE_STEP = 256 };
static unsigned queued_draws;
static void drain_draws(void);
static void close_pass(void);
static struct {
    int pending;
    unsigned limit;
    VkRenderingInfo info;
    VkRenderingAttachmentInfo color[8], depth, stencil;
    u64 first_draw;    // D.slot[D.cur].ndraw when this pass began
    u64 start_draw;    // D.draws of the first draw in this pass (guards same-pass texture re-uploads)
    u64 merged_ndraw;  // last D.slot[D.cur].ndraw counted in D.pass_merges
    VkPipeline pipe;
    Target* output;
    int held;          // open, but not in D.cb yet: its draws are queued, for the workers if it gets long
    VkFormat cfmt[8], dfmt;
} pass_start;

// See "Recording long passes on several threads".
enum { PAR_STEP = 128 };  // draws in a run: well above what waking a thread costs
static struct {
    RecPool pool;
    int n;         // workers; 0: off
    int ab, on;    // D1_DRAW_RECORD_AB; this batch may use them
    VkCommandBuffer* cb;  // the batch's secondaries, in order
    u32 ncb, cap, first;  // first: of the open pass
    int npass;
    struct { VkRenderingInfo info; VkRenderingAttachmentInfo color[8], depth, stencil; u32 first, n; } pass[PAR_PASSES];
    _Atomic u64 dyn_sets, dyn_skips, binds_skipped;  // the workers'
    u64 passes, runs, draws, join_ns;
} g_par;
// Whether a pass opened now is held for the workers.
static int par_pass(void) { return g_par.on && !g_cap_on && g_par.npass < PAR_PASSES; }
static void copy_rendering(VkRenderingInfo* to, VkRenderingAttachmentInfo* color, VkRenderingAttachmentInfo* depth, VkRenderingAttachmentInfo* stencil,
                           const VkRenderingInfo* ri) {
    *to = *ri;
    if (ri->colorAttachmentCount) memcpy(color, ri->pColorAttachments, ri->colorAttachmentCount * sizeof *color);
    to->pColorAttachments = color;
    if (ri->pDepthAttachment) { *depth = *ri->pDepthAttachment; to->pDepthAttachment = depth; }
    if (ri->pStencilAttachment) { *stencil = *ri->pStencilAttachment; to->pStencilAttachment = stencil; }
}

static void begin_pending_pass(void) {
    if (!pass_start.pending) return;
    pass_start.pending = 0;
    vkCmdBeginRendering(D.cb, &pass_start.info);
    D.bar_tail = 0;
}

static inline void issue_pass_commands(void) {
    if (pass_start.held) return;
    if (__builtin_expect(pass_start.pending, 0) && par_pass()) {  // from here on nothing goes before the pass, as if it were begun
        pass_start.pending = 0;
        pass_start.held = 1;
        D.pass_prefix_draws += queued_draws;
        D.bar_tail = 0;
        return;
    }
    if (__builtin_expect(queued_draws != 0, 0)) drain_draws();
    else if (__builtin_expect(pass_start.pending, 0)) begin_pending_pass();
}

static int target_in_pass(const Target* tg) {
    if (!tg) return 0;
    if (D.pass_depth == tg) return 1;
    for (int i = 0; i < 8; i++) if (D.pass_color[i] == tg) return 1;
    return 0;
}

// Try to hoist a non-attachment barrier, target copy or texture upload before
// the delayed vkCmdBeginRendering instead of splitting the open render pass.
// Returns 1 if the pass stayed open (D.cb is still outside rendering and the
// caller may emit pre-pass commands now), 0 if the caller must end_rendering().
static int try_hoist_before_pass(const Target* tg, u64 tex_use_draw) {
    if (!D.rendering || !D.pass_same_targets) return 0;
    if (tg && target_in_pass(tg)) return 0;
    if (tex_use_draw && tex_use_draw >= pass_start.start_draw) return 0;
    Target* out = pass_start.output;
    if (!out || g_nwb || g_cap_on || g_gp.mode) return 0;
    u64 prefix = D.slot[D.cur].ndraw - pass_start.first_draw;
    if (pass_start.pipe && prefix && prefix < DRAW_QUEUE_STEP) {
        out->split_pipe = pass_start.pipe;
        out->split_after = (unsigned)prefix;
    }
    if (!pass_start.pending) {
        if (pass_start.pipe && prefix && prefix < DRAW_QUEUE_STEP) D.pass_restart_out = out;
        return 0;
    }
    if (pass_start.merged_ndraw != D.slot[D.cur].ndraw) {
        pass_start.merged_ndraw = D.slot[D.cur].ndraw;
        D.pass_merges++;
        D.pass_merge_pixels += (u64)D.pass_extent.width * D.pass_extent.height;
    }
    return 1;
}

// The open pass is still only queued here: what goes into D.cb now runs before it (D1_BEFORE_PASS=0, or the word "before"
// in D1_OFF_FILE: never).
int d1_before_turn = 1;
enum { PASS_WAIT = 32 };  // draws a pass waits for: the small ones, which most are, wait until they end
static int pass_wait_on(void) {
#ifdef __APPLE__
    static int on = -1;
    if (on < 0) { const char* e = getenv("D1_BEFORE_PASS"); on = !e || strcmp(e, "0"); }
    return on && d1_before_turn;
#else
    return 0;
#endif
}
static int pass_waits(void) {
#ifdef __APPLE__
    return pass_wait_on() && (pass_start.pending || pass_start.held) && pass_start.output && !g_nwb && !g_cap_on && !g_gp.mode;
#else
    return 0;
#endif
}
static __attribute__((unused)) int pass_reads(const Target* t) { return t->sampled > pass_start.start_draw; }
static __attribute__((unused)) int pass_draws_to(u64 addr) {
    if (D.pass_depth && (D.pass_depth->addr == addr || D.pass_depth->saddr == addr)) return 1;
    for (int i = 0; i < 8; i++) if (D.pass_color[i] && D.pass_color[i]->addr == addr) return 1;
    return 0;
}

// Something is about to read or write [a, a + n) in this batch: labels still waiting there go first.
static void labels_before(u64 a, u64 n) {
    for (int i = 0; i < D.nlab; i++)
        if (a < D.lab[i].a + D.lab[i].len && D.lab[i].a < a + n) { labels_emit(); memory_barrier(); return; }
}
static void end_rendering_from(const char* by) {
    if (!D.rendering) { if (D.pass_pend) memory_barrier(); return; }
    g_light_pass = g_light;
    count_end(by);
    close_pass();
    D.rendering = 0;
    pass_start.output = NULL;
    gp_stats_end();
    if (!label_batch()) labels_emit();
    memory_barrier();
    g_light_pass = 0;
    gp_mark(0);
    dump_pass_targets();
}
#define end_rendering() end_rendering_from(__func__)
static void pend_add(const Target* t) {
    if (!t) return;
    for (int i = 0; i < D.npend; i++) if (D.pend[i].t == t) return;  // keeps the oldest writes' sync
    D.pend[D.npend].t = t;
    D.pend[D.npend++].sync = D.pass_sync;
}
// A draw is about to sample target t: does it need the full barrier that was left out?
static void sample_sync_(const Target* t);
static void sample_sync(const Target* t) {
    if (g_tex_vs)
        for (int i = 0; i < g_nvlate; i++)
            if (g_vlate[i] == t) {
                end_rendering();
                if (g_nvlate) memory_barrier();
                return;
            }
    g_light = !g_tex_vs;
    sample_sync_(t);
    g_light = 0;
}
static void sample_sync_(const Target* t) {
    if (!lazy_barrier()) return;
    int bound = target_in_pass(t);
    // the open pass's own target, flushed since the pass began. A draw to other targets leaves that pass still open
    // here, so it gets the full barrier whatever label_defer says
    if (D.rendering && bound && D.pass_sync != g_sync && (label_defer() || !D.pass_same_targets)) { end_rendering(); return; }
    if (!D.pass_pend) return;
    for (int i = 0; i < D.npend; i++)
        if (D.pend[i].t == t) {
            if (D.pend[i].sync != g_sync) {
                if (try_hoist_before_pass(t, 0)) memory_barrier();
                // drawn to before the open pass, which waits: ordered there, and the pass goes on
                else if (D.rendering && !bound && pass_waits()) memory_barrier();
                else end_rendering();
            }
            return;
        }
    if (bound && D.bar_sync != g_sync) end_rendering();
}
// On the Mac, with D1_VERTEX_OVERLAP off, the next pass's vertices wait too; elsewhere they never did.
static VkPipelineStageFlags exit_stages(VkPipelineStageFlags st) {
#ifdef __APPLE__
    if (!vertex_overlap()) st |= VK_PIPELINE_STAGE_VERTEX_SHADER_BIT;
#endif
    return st;
}
// The same when only another pass follows: without a game flush since the last full barrier, order the attachments only.
static void end_pass(void) {
    if (!D.rendering || !game_sync() || (!lazy_barrier() && D.bar_sync != g_sync) || D.npend + 9 > 32 || g_cap_on) {
        g_light = 1;  // another pass follows
        end_rendering();
        g_light = 0;
        return;
    }
    count_end("another target, attachments ordered only");
    for (int i = 0; i < 8; i++) pend_add(D.pass_color[i]);
    pend_add(D.pass_depth);
    close_pass();
    D.rendering = 0;
    pass_start.output = NULL;
    gp_stats_end();
    VkPipelineStageFlags st = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    VkAccessFlags wr = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, wr, wr | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT};
    // The shader stages: a target this pass samples may be the next one's to draw to.
    vkCmdPipelineBarrier(D.cb, st | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         exit_stages(st), 0, 1, &mb, 0, NULL, 0, NULL);
    if (!label_batch()) labels_emit();
    gp_mark(0);
    D.bar_tail = 0;
    D.pass_pend = 1;
    D.sync_skips++;
}

// Depth surfaces and their HTILE. The game fills those with a draw too (a raw copy of another one), and only the GPU
// reads them, from the image: such a target is not copied back. Memory changes hands, so only while a draw used it as
// depth in the last half second.
static struct { u64 a, t; } g_dsurf[32];
static int depth_surface(u64 a) {
    for (int i = 0; i < 32; i++) if (g_dsurf[i].a == a) return now_ns() - g_dsurf[i].t < 500000000ull;
    return 0;
}
static void note_depth_surface(u32 reg) {
    int k = 0;
    for (int i = 0; i < 32; i++) {
        if (g_dsurf[i].a == (u64)reg << 8) { k = i; break; }
        if (g_dsurf[i].t < g_dsurf[k].t) k = i;  // the longest unused makes room
    }
    g_dsurf[k].a = (u64)reg << 8;
    g_dsurf[k].t = D.now;  // this draw's time: no clock read of its own
}
static void writeback_flush(void) {
    if (!g_nwb) return;
    for (int i = 0; i < g_nwb; i++) d1_geo_drop(g_wb[i].a, g_wb[i].b - g_wb[i].a);
    end_rendering();
    memory_barrier();
    gp_copy(12);
    for (int i = 0; i < g_nwb; i++) vkCmdCopyImageToBuffer(D.cb, g_wb[i].img, VK_IMAGE_LAYOUT_GENERAL, g_wb[i].buf, 1, &g_wb[i].c);
    gp_mark(0);
    memory_barrier();
    D.writebacks += g_nwb;
    g_nwb = 0;
    g_wb_hit = 0;
}
// Does this draw read [a, a + n) while a copy into it is waiting? Then it is written before the draw.
static void wb_read(u64 a, u64 n) {
    for (int i = 0; i < g_nwb; i++) g_wb_hit |= a < g_wb[i].b && g_wb[i].a < a + n;
}
// the memory a buffer descriptor names; 0: not one (a pair of pointers has no data format)
static int vsharp_range(const u32* v, u64* a, u64* n) {
    if ((v[3] >> 30) || !(v[3] & 7) || !(v[3] >> 15 & 15)) return 0;
    if (v[1] & 0x8000u) return 0;  // holds a device address (encode_direct)
    u32 stride = (v[1] >> 16) & 0x3fff;
    *a = v[0] | (u64)(v[1] & 0xffff) << 32;
    *n = (u64)v[2] * (stride ? stride : 1);
    return 1;
}
static void wb_read_vsharp(const u32* v) {
    u64 a, n;
    if (vsharp_range(v, &a, &n)) wb_read(a, n);
}
// a draw's descriptor: its memory is a candidate for the geometry cache (not command streams,
// which the game rewrites all the time)
static u64 in_stream(u64 a);
static void geo_vsharp(const u32* v) {
    u64 a, n;
    if (vsharp_range(v, &a, &n) && (!in_stream(a) || d1vk_mirrored(a))) d1vk_geo_use(a, n);
}

// Submit the batch being recorded. With wait, also wait until the GPU has finished all work
// (needed before the CPU reads or writes memory the GPU may still use, or signals the game).
static void flush_locked_mode_(int wait);
static void flush_locked_mode(int wait) {
    u64 t0 = now_ns();
    flush_locked_mode_(wait);
    D.fl_ns += now_ns() - t0;  // includes waiting for the GPU when asked to
}
static void par_finish(void);
static void probes_collect(void);
static void flush_locked_mode_(int wait) {
    probes_collect();
    if (D.recording) {
        writeback_flush();
        end_rendering();
        if (D.nlab) { labels_emit(); memory_barrier(); }  // those that waited for the batch's end
        memset(D.pass_color, 0, sizeof D.pass_color);
        D.pass_depth = NULL;
        Slot* sl = &D.slot[D.cur];
        gp_mark(0);
        if (d1vk_geo_record(D.cb, D.tl_val + 1)) D.bar_tail = 0;
        if (sl->timed) vkCmdWriteTimestamp(D.cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, sl->qp, 1);
        vkEndCommandBuffer(D.cb);
        par_finish();
        if (!d1_split) D.sh_to = P.off;
        if (D.sh_gpu) memcpy(D.sh_gpu + D.sh_from, D.sh_map + D.sh_from, D.sh_to - D.sh_from);
        D.sh_from = D.sh_to;
        memcpy(sl->garbage, D.garbage, D.ngarbage * sizeof D.garbage[0]);
        sl->ngarbage = D.ngarbage;
        D.ngarbage = 0;
        sl->tstage.ts_end = D.ts.ts_write;
        u64 tv = D.tl_val + 1;
        VkCommandBuffer pre = NULL;
        if (D.tl) {
            u64 done = 0;
            vkGetSemaphoreCounterValue(D.dev, D.tl, &done);
            d1vk_geo_submit(done, tv);
            pre = d1vk_mirror_record(D.cur);
        }
        VkCommandBuffer tex_cb = VK_NULL_HANDLE;
        if (sl->tex_cb_open) {
            VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_TRANSFER_WRITE_BIT,
                                  VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
            vkCmdPipelineBarrier(sl->tex_cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                                 0, 1, &mb, 0, NULL, 0, NULL);
            D.n_bar_mem++;
            vkEndCommandBuffer(sl->tex_cb);
            sl->tex_cb_open = 0;
            tex_cb = sl->tex_cb;
        }
        VkTimelineSemaphoreSubmitInfo tsi = {VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO, NULL, 0, NULL, 1, &tv};
        VkCommandBuffer cbs[3 + 2 * PAR_PASSES];
        u32 ncb = 0;
        if (pre) cbs[ncb++] = pre;
        if (tex_cb) cbs[ncb++] = tex_cb;
        cbs[ncb++] = sl->cb;
        for (int i = 0; i < sl->npiece; i++) cbs[ncb++] = sl->piece[i];
        VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, D.tl ? &tsi : NULL, 0, NULL, NULL, ncb, cbs, D.tl ? 1 : 0, D.tl ? &D.tl : NULL};
        pthread_mutex_lock(d1vk_lock());
        d1_split_signal();
#ifdef __APPLE__
        sl->t_q0 = d1m_hitch_now();
#endif
        VkResult r = vkQueueSubmit(d1vk_queue(), 1, &si, sl->fence);
#ifdef __APPLE__
        sl->t_q1 = d1m_hitch_now();
#endif
        if (!r && D.tl) D.tl_val = tv;
        sl->tl = tv;
        d1_ftl_qsubmit(tv);
        pthread_mutex_unlock(d1vk_lock());
        if (r) {
            d1_log("[draw] submit of batch %lu failed: draws %lu-%lu", tv, sl->first_draw, sl->first_draw + sl->ndraw);
            d1_gpu_gone("submitting a batch of draws", r);
        }
        sl->pending = 1;
        D.recording = 0;
        D.flushes++;
        D.cur = (D.cur + 1) % NSLOT;
    }
    D.nwr = 0;
    D.deferring = 0;
    if (wait) wait_idle_locked();
    if (D.ts.spill_free && D.now) tex_stage_reap(&D.ts, D.now, STAGE_SPILL_IDLE_NS);
}
static void flush_locked(void) { flush_locked_mode(1); }

// why: 1 interrupt, 2 end of submission (no wait: the GPU runs it while the game goes on),
// 3 DMA copy, 7 (split) no room for copies (no wait either), 0 other
void d1_draw_flush_why(int why) {
    if (!D.ok) return;
    pthread_mutex_lock(&D.m);
    if (D.recording) D.why[why & 7]++;
    flush_locked_mode(why != 2 && why != 7);
    pthread_mutex_unlock(&D.m);
}

// For an end-of-pipe interrupt: submit what is recorded without waiting for the GPU, and return
// a value to pass to d1_draw_wait_done (0 if it can't be done this way: the caller then flushes
// and waits as before). The GPU thread goes on recording the next work while the GPU runs this.
void d1_draw_flush(void) { d1_draw_flush_why(0); }
u64 d1_draw_flush_async(void) {
    if (!D.ok || !D.async_irq) return 0;
    pthread_mutex_lock(&D.m);
    if (D.recording) D.why[1]++;
    flush_locked_mode(0);
    u64 v = D.tl_val;
    pthread_mutex_unlock(&D.m);
    return v ? v : 1;  // 1 when nothing was ever submitted: d1_draw_wait_done treats it as done
}
// Wait (on any thread) until the batches submitted up to value v have finished on the GPU.
void d1_draw_wait_done(u64 v) {
    if (!D.tl || v <= 1) { if (v > 1) d1_draw_flush(); return; }
    VkSemaphoreWaitInfo wi = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO, NULL, 0, 1, &D.tl, &v};
    u64 ws0 = d1_ws_now();
    VkResult r = vkWaitSemaphores(D.dev, &wi, 2000000000ull);
    d1_ws_add("GPU frame done (vkWaitSemaphores)", (u64)__builtin_return_address(0), ws0);
    if (r == VK_TIMEOUT) {
        Slot* hit = NULL;  // the oldest unfinished batch (read without the lock: a report only)
        u64 done = 0;
        vkGetSemaphoreCounterValue(D.dev, D.tl, &done);
        for (int i = 0; i < NSLOT; i++)
            if (D.slot[i].pending && D.slot[i].tl > done && (!hit || D.slot[i].tl < hit->tl)) hit = &D.slot[i];
        if (hit) hang_report(hit, "end-of-frame interrupt");
        else d1_log("[draw] GPU still busy after 2 s (end-of-frame interrupt), batch %lu", v);
        r = vkWaitSemaphores(D.dev, &wi, 8000000000ull);
    }
    D.tl_waits++;
    if (r && r != VK_TIMEOUT) d1_gpu_gone("waiting for a frame to finish", r);
    if (r) d1_log("[draw] waiting for the GPU to finish a frame failed (%d)", r);
}

// The split's reading side, defined below with the rest of it.
static int pend_hit(u64 a, u64 len);
static int pend_note(u64 a, u64 b);
static void split_epoch(void);
static void table_read(u64 a, void* out, u64 len);
static void msg_buf(const u32* v, u64 flags);
#define BUF_GEO (1ull << 63)  // flags in DrawBuf.n: a candidate for the geometry cache
#define BUF_WB (1ull << 62)   // found through a table: a target waiting to be copied back may have to land there first

static void tex_note_write(u64 a, u64 len);
static int dma_overlap(u64 a, u64 len);
static int dma_bits_maybe(const u64* bits, u64 a, u64 len);
static void dma_read_locked(u64 a, void* out, u64 len);
static int dma_dst_overlap(u64 a, u64 len) {
    if (!D.ndma || a >= D.dma_hi || a + len <= D.dma_lo || !dma_bits_maybe(D.dma_bd, a, len)) return 0;
    for (int i = 0; i < D.ndma; i++)
        if (a < D.dma[i].b && D.dma[i].a < a + len) return 1;
    return 0;
}
static int g_nstreams;
static int snap_vsharp(u32* v, int proven);
// A descriptor table dumped by the constant engine. Flattened shaders took their copy of the
// tables when their draws were recorded, so the dump just goes to game memory (the caller writes
// it), as on the real GPU; where it went is remembered, so that a buffer a later draw reads there,
// or a user-data pointer into it, is copied at that draw. Returns 0 when the caller should put the
// write in order with the draws instead (d1_draw_cp_write).
static void dump_note(u64 a, u64 len);
static int g_ndumps;
static u64 g_unflat_draws;
static inline u32 gran_bit(u64 g) { return (u32)((g * 0x9E3779B97F4A7C15ull) >> 48); }  // Bloom bit of a 256-byte granule
static u64 in_dump(u64 a, u64* end);
int d1_draw_ce_dump(u64 addr, const void* src, u64 len) {
    (void)src;
    if (!d1_split) d1_geo_drop(addr, len);  // the caller writes it, within a submission already looked at (split: DM_DROP)
    if ((!d1_split && !D.ok) || !D.sh_ok || !len || !d1vk_extra_ok()) return 0;
    P.ce_flat++;
    dump_note(addr, len);
    return 1;
}

// Command streams seen recently. Games put small constant buffers (a clear colour, a copy's
// rectangle) inside the command buffer itself; the CPU reuses that memory as soon as the
// submission is done, often before our batch has run on the GPU. Buffers there are copied when
// the draw is recorded.
// A buffer allocated in one command buffer is often read by draws many command buffers later
// (a frame's camera constants, from its first one, by draws to its end): a frame has 60 or more,
// so the list keeps several frames' worth. A new stream drops older entries it overlaps (the game
// reused that memory), so entries don't overlap and a page is covered by at most a few of them.
#define NSTREAMS 1024
static struct { u64 a, b; } g_streams[NSTREAMS];  // a == b: free slot
#define SPC_N 3
static struct { u64 pg; u32 gen; s8 n; s16 idx[SPC_N]; } g_spc[4096];  // n: -1 more than SPC_N (walk)
static u32 g_spc_gen = 1;
static int g_stream_next;
static u64 g_slo = ~0ull, g_shi;  // bounds of all streams: most addresses fail this at once
static void streams_bounds(void);
static void sbloom_add(u64 a, u64 b);
static inline u32 spc_slot(u64 pg) { return (u32)((pg * 0x9E3779B97F4A7C15ull) >> 52); }
static void spc_inval(u64 a, u64 b) {  // forget the remembered pages of [a, b)
    if (b - a > (64ull << 20)) { g_spc_gen++; return; }
    for (u64 pg = a >> 12; pg <= (b - 1) >> 12; pg++) {
        typeof(g_spc[0])* c = &g_spc[spc_slot(pg)];
        if (c->pg == pg) c->gen = 0;
    }
}
static void stream_drop(int i) {
    if (g_streams[i].a == g_streams[i].b) return;
    spc_inval(g_streams[i].a, g_streams[i].b);
    g_streams[i].a = g_streams[i].b = 0;
}
void d1_draw_note_stream(u64 addr, u64 bytes) {
    if (!bytes) return;
    if (d1_split) split_epoch();
    u64 end = addr + bytes;
    int same = -1;
    for (int i = 0; i < g_nstreams; i++) {
        if (g_streams[i].a == g_streams[i].b || g_streams[i].b <= addr || g_streams[i].a >= end) continue;
        if (g_streams[i].a == addr && same < 0) { same = i; continue; }
        if (g_streams[i].a <= addr && g_streams[i].b >= end) continue;  // inside it (an indirect buffer in its parent's memory): keep both
        stream_drop(i);  // older contents of this memory
    }
    if (same >= 0) {
        if (g_streams[same].b < end) {
            spc_inval(g_streams[same].b, end);
            sbloom_add(g_streams[same].b, end);
            g_streams[same].b = end;
            if (g_shi < end) g_shi = end;
        }
        return;
    }
    stream_drop(g_stream_next);
    g_streams[g_stream_next].a = addr;
    g_streams[g_stream_next].b = end;
    spc_inval(addr, end);
    g_stream_next = (g_stream_next + 1) % NSTREAMS;
    if (g_nstreams < NSTREAMS) g_nstreams++;
    if (!g_stream_next) streams_bounds();  // once round the ring: clear what dropped streams left
    else {
        sbloom_add(addr, end);
        if (addr < g_slo) g_slo = addr;
        if (end > g_shi) g_shi = end;
    }
}
static int g_shit;                 // the stream that matched last
static u64 g_sbloom[1024];  // 64K bits over the 4 KiB pages streams cover
static inline u32 s_bit(u64 pg) { return (u32)((pg * 0x9E3779B97F4A7C15ull) >> 48); }
static void sbloom_add(u64 a, u64 b) {
    if (b - a > (64ull << 20)) b = a + (64ull << 20);
    for (u64 pg = a >> 12; pg <= (b - 1) >> 12; pg++) { u32 x = s_bit(pg); g_sbloom[x >> 6] |= 1ull << (x & 63); }
}
// Which streams touch a 4 KiB page, remembered per page until they change (a walk over the
// whole list for every lookup was a large part of the time spent recording draws).
static u64 in_stream(u64 a) {  // bytes from a to the end of the stream holding it, or 0
    if (a < g_slo || a >= g_shi) return 0;
    { u32 x = s_bit(a >> 12); if (!((g_sbloom[x >> 6] >> (x & 63)) & 1)) return 0; }
    if (a >= g_streams[g_shit].a && a < g_streams[g_shit].b) return g_streams[g_shit].b - a;
    u64 pg = a >> 12;
    typeof(g_spc[0])* c = &g_spc[spc_slot(pg)];
    if (c->gen != g_spc_gen || c->pg != pg) {
        u64 pa = pg << 12, pb = pa + 4096;
        int n = 0;
        for (int i = 0; i < g_nstreams; i++) {
            if (g_streams[i].b <= pa || g_streams[i].a >= pb) continue;  // (free slots fail this)
            if (n == SPC_N) { n = -1; break; }
            c->idx[n++] = (s16)i;
        }
        c->pg = pg; c->gen = g_spc_gen; c->n = (s8)n;
    }
    if (c->n >= 0) {
        for (int k = 0; k < c->n; k++) {
            int i = c->idx[k];
            if (a >= g_streams[i].a && a < g_streams[i].b) { g_shit = i; return g_streams[i].b - a; }
        }
        return 0;
    }
    for (int i = 0; i < g_nstreams; i++)
        if (a >= g_streams[i].a && a < g_streams[i].b) { g_shit = i; return g_streams[i].b - a; }
    return 0;
}
static void streams_bounds(void) {
    g_spc_gen++;
    g_slo = ~0ull; g_shi = 0;
    memset(g_sbloom, 0, sizeof g_sbloom);
    for (int i = 0; i < g_nstreams; i++) {
        if (g_streams[i].a == g_streams[i].b) continue;
        sbloom_add(g_streams[i].a, g_streams[i].b);
        if (g_streams[i].a < g_slo) g_slo = g_streams[i].a;
        if (g_streams[i].b > g_shi) g_shi = g_streams[i].b;
    }
}
// A switch that is on only when set to 1: unset, 0 and anything else are off.
static int env_on(const char* name) {
    const char* e = getenv(name);
    return e && !strcmp(e, "1");
}
// D1_DIRECT_VSHARP=1: shaders read buffers in the game's memory by device address, without the page table.
int d1_draw_direct_vsharp(void) {
    static int on = -1;
    // (not with the split check: it compares blocks as the reader left them)
    if (on < 0) on = env_on("D1_DIRECT_VSHARP") && !env_on("D1_DRAW_SPLIT_CHECK");
    return on;
}
// D1_DYNAMIC_VBUF_FMT=1: shaders decode the V#'s format for buffer_load_format_* at run time. Off by default: every
// vertex attribute then runs the whole decoder, and what that costs on slower GPUs is not measured yet.
int d1_draw_dynamic_vbuf_fmt(void) {
    static int on = -1;
    if (on < 0) {
        on = env_on("D1_DYNAMIC_VBUF_FMT");
        if (on) d1_log("[draw] D1_DYNAMIC_VBUF_FMT=1: one translation for every V# format");
    }
    return on;
}
// Put the device address of the V#'s memory in place of its guest address, marked by address bit 47 (never set in a
// guest address; GcnShaderIn.direct_vsharp). The shader reads nothing past the V#'s declared size and 16 bytes. 0: left as it
// was, and the shader goes through the page table. Only on the thread that records the draw: the address is of the
// maps as they are then.
static int encode_direct(u32* v) {
    if ((v[3] >> 30) || !(v[3] & 7) || v[2] > 0x1000000 || (v[1] & 0x8000u)) return 0;
    u64 base = v[0] | (u64)(v[1] & 0xffff) << 32;
    u32 stride = (v[1] >> 16) & 0x3fff;
    u64 bytes = (u64)v[2] * (stride ? stride : 1), dev;
    if (!base || (base & 3) || !bytes) return 0;
    bytes = (bytes + 16 + 3) & ~3ull;  // the last record may be fetched past its stride (mem_loads_vsharp); whole dwords
    if (bytes >> 32) return 0;
    if (d1_vk_guest_dev(base, bytes, &dev) || (dev & 3) || dev + bytes >= 1ull << 47) return 0;
    v[0] = (u32)dev;
    v[1] = (v[1] & 0xffff0000u) | (u32)(dev >> 32) | 0x8000u;
    D.vsharp_direct++;
    return 1;
}
// A buffer descriptor (V#) at v whose memory is inside a command stream: copy that memory into
// the shadow ring now and point the descriptor at the copy. proven: a shader is known to use v
// as a V#, so memory that isn't copied may be read directly (encode_direct). Needs D.m held.
static int snap_vsharp(u32* v, int proven) {
    // a buffer descriptor: type bits 0, a destination swizzle, a sane record count (pointer
    // pairs in user data can otherwise look like one)
    if ((v[3] >> 30) || !(v[3] & 7) || v[2] > 0x1000000) return 0;
    if (v[1] & 0x8000u) return 0;  // already a device address
    u64 base = v[0] | (u64)(v[1] & 0xffff) << 32;
    if (!base || (base & 3)) return 0;
    P.n_snap++;
    u64 room = in_stream(base), gen = 0;
    if (!room && g_ndumps) {
        u64 end = 0;
        gen = in_dump(base, &end);
        if (gen) room = end - base;  // at least what the dump wrote; more if the memory after it is valid
    }
    // (split: the recorder does this, direct_record; this thread is ahead of it, and of any remap)
    if (!room) return proven && !d1_split && d1_draw_direct_vsharp() && encode_direct(v);
    if (d1_split ? d1_draw_dma_overlap(base, 16) : D.ndma && dma_dst_overlap(base, 16)) return 0;  // a DMA copy into it is still to run
    u32 stride = (v[1] >> 16) & 0x3fff;
    u64 bytes = (u64)v[2] * (stride ? stride : 1);
    if (!bytes) return 0;
    if (bytes > 65536) bytes = 65536;
    if (bytes > room && !(gen && d1_mem_valid(base, bytes))) bytes = room;
    // Stream memory doesn't change within a batch (the game reuses it only after a fence that
    // needs the batch to have run), so one copy per buffer per batch is enough.
    u32 h = (u32)((base * 0x9E3779B97F4A7C15ull) >> 52);
    u64 nb;
    if (P.snapc[h].base == base && P.snapc[h].batch == P.batch && P.snapc[h].gen == gen && bytes <= P.snapc[h].bytes) {
        nb = P.snapc[h].nb;
        P.snap_reuse++;
    } else {
        u32 need = (u32)((bytes + 63) & ~63ull);
        if ((u64)P.off + need > P.end) { P.snap_fail++; return 0; }  // stream memory: the command processor just read it
        if (gen && !d1_mem_valid(base, bytes)) return 0;  // the game gave the table's memory back since the dump
        memcpy(D.sh_map + P.off, (const void*)(uintptr_t)base, bytes);
        P.n_snapcopy++; P.snap_bytes += bytes;
        nb = SHADOW_VA + P.off;
        P.off += need;
        P.snapc[h].base = base; P.snapc[h].nb = nb; P.snapc[h].bytes = (u32)bytes; P.snapc[h].batch = P.batch; P.snapc[h].gen = gen;
    }
    if (gen) P.dump_snaps++;
    v[0] = (u32)nb;
    v[1] = (v[1] & 0xffff0000u) | (u32)((nb >> 32) & 0xffff);
    P.cb_snaps++;
    return 1;
}
// Memory the constant engine dumped tables (and constants) into. The game reuses it for later
// draws, often within one batch, so a buffer a draw reads there is copied when the draw is
// recorded (snap_vsharp), the way command-stream buffers are. Only this thread uses these.
#define NDUMPS 2048
static struct { u64 a, b, gen, nb, batch; } g_dumps[NDUMPS];  // nb: our copy of it (in batch), made when first pointed at
static int g_dump_head, g_ndumps;
static u64 g_dump_gen, g_dump_ins, g_dlo = ~0ull, g_dhi;
static u64 g_dbloom[1024];  // 64K bits over 256-byte granules
// An index over the dumps by 256-byte granule: each bucket keeps the newest few dumps touching
// its granule, so a lookup no longer walks the whole ring (thousands of entries, for every
// pointer that passed the Bloom filter). A bucket that lost entries (taken over by another
// granule, or more dumps than it holds) sends the lookup back to the full walk.
#define DIDX_BITS 15
#define DIDX_N 8
static struct { u64 g; u32 k[DIDX_N], gen[DIDX_N]; u8 n, over, evicted; } g_didx[1 << DIDX_BITS];
static inline u32 didx_bucket(u64 g) { return (u32)((g * 0x9E3779B97F4A7C15ull) >> (64 - DIDX_BITS)); }
static void didx_add(int k) {
    for (u64 g = g_dumps[k].a >> 8; g <= (g_dumps[k].b - 1) >> 8; g++) {
        typeof(g_didx[0])* e = &g_didx[didx_bucket(g)];
        if (e->g != g) {
            if (e->n) e->evicted = 1;
            e->g = g; e->n = 0;
            e->over = e->evicted;  // the granule may have had entries here before it was taken over
        }
        if (e->n == DIDX_N) e->over = 1;
        // shift all of them (whatever is past e->n is never read): a memmove of a variable length is two calls
        memmove(&e->k[1], &e->k[0], (DIDX_N - 1) * sizeof e->k[0]);
        memmove(&e->gen[1], &e->gen[0], (DIDX_N - 1) * sizeof e->gen[0]);
        e->k[0] = (u32)k; e->gen[0] = (u32)g_dumps[k].gen;
        if (e->n < DIDX_N) e->n++;
    }
}
// The same index without anything to clear or to search in full: a node for each granule a dump touches, in a ring of nodes,
// and each bucket's nodes as a chain, the newest first. A chain ends at the first dump that has left g_dumps: all behind it
// are older. D1_DUMP_CHAINS=0: the index above, to compare.
#define DNODES (1u << 14)  // about four times what NDUMPS dumps of a few hundred bytes take
#define DCHAIN_BITS 13
static struct { u64 gen, next; u32 g; } g_dnode[DNODES];  // next: the number of the node before it in the chain, 0: none
static u64 g_dchain[1 << DCHAIN_BITS], g_dnodes;          // nodes are numbered from 1
static u64 g_dnode_lost;                                  // the newest dump whose node another one took while it was still in g_dumps
static int g_dump_chains = -1;
static int dump_chains(void) {
    if (g_dump_chains < 0) { const char* e = getenv("D1_DUMP_CHAINS"); g_dump_chains = !e || strcmp(e, "0"); }
    return g_dump_chains;
}
// Dump number gen (from 1) is in g_dumps[(gen - 1) % NDUMPS] until NDUMPS more have been noted.
static inline int dump_kept(u64 gen) { return gen && gen + NDUMPS > g_dump_gen; }
static inline u64* dchain(u64 g) { return &g_dchain[(g * 0x9E3779B97F4A7C15ull) >> (64 - DCHAIN_BITS)]; }
static void dchain_add(int k) {
    for (u64 g = g_dumps[k].a >> 8; g <= (g_dumps[k].b - 1) >> 8; g++) {
        u64 n = ++g_dnodes, *first = dchain(g);
        typeof(g_dnode[0])* e = &g_dnode[n & (DNODES - 1)];
        if (dump_kept(e->gen)) g_dnode_lost = e->gen;
        *e = (typeof(g_dnode[0])){g_dumps[k].gen, *first, (u32)g};
        *first = n;
    }
}
static int dump_walk(u64 a) {
    P.didx_walks++;
    for (int j = 1; j <= g_ndumps; j++) {
        int k = (g_dump_head - j + NDUMPS) % NDUMPS;
        if (a >= g_dumps[k].a && a < g_dumps[k].b) return k;
    }
    return -1;
}
static int dchain_find(u64 a) {
    for (u64 n = *dchain(a >> 8); n;) {
        if (n + DNODES <= g_dnodes) return dump_kept(g_dnode_lost) ? dump_walk(a) : -1;  // another node has its place now
        const typeof(g_dnode[0])* e = &g_dnode[n & (DNODES - 1)];
        if (!dump_kept(e->gen)) return -1;
        int k = (int)((e->gen - 1) % NDUMPS);
        if (e->g == (u32)(a >> 8) && a >= g_dumps[k].a && a < g_dumps[k].b) { P.didx_hits++; return k; }
        n = e->next;
    }
    return -1;
}
static void dump_note(u64 a, u64 len) {
    if (!len) return;
    int k = g_dump_head;
    g_dumps[k] = (typeof(g_dumps[0])){a, a + len, ++g_dump_gen, 0, 0};
    g_dump_head = (g_dump_head + 1) % NDUMPS;
    if (g_ndumps < NDUMPS) g_ndumps++;
    if (a < g_dlo) g_dlo = a;
    if (a + len > g_dhi) g_dhi = a + len;
    if (dump_chains()) { dchain_add(k); return; }
    if (++g_dump_ins >= 4 * NDUMPS) {  // drop the bits (and index entries) of entries since overwritten
        g_dump_ins = 0;
        memset(g_dbloom, 0, sizeof g_dbloom);
        memset(g_didx, 0, sizeof g_didx);
        for (int j = g_ndumps; j >= 1; j--) {  // oldest first, so each bucket ends newest first
            int i = (g_dump_head - j + NDUMPS) % NDUMPS;
            for (u64 g = g_dumps[i].a >> 8; g <= (g_dumps[i].b - 1) >> 8; g++) { u32 x = gran_bit(g); g_dbloom[x >> 6] |= 1ull << (x & 63); }
            didx_add(i);
        }
    } else {
        for (u64 g = a >> 8; g <= (a + len - 1) >> 8; g++) { u32 x = gran_bit(g); g_dbloom[x >> 6] |= 1ull << (x & 63); }
        didx_add(k);
    }
}
// the newest dump holding a, or -1
static int dump_find(u64 a) {
    if (a < g_dlo || a >= g_dhi) return -1;
    if (dump_chains()) return dchain_find(a);
    { u32 x = gran_bit(a >> 8); if (!((g_dbloom[x >> 6] >> (x & 63)) & 1)) return -1; }
    u64 g = a >> 8;
    typeof(g_didx[0])* e = &g_didx[didx_bucket(g)];
    int walk;
    if (e->g == g) {
        for (int i = 0; i < e->n; i++) {
            u32 k = e->k[i];
            if ((u32)g_dumps[k].gen == e->gen[i] && a >= g_dumps[k].a && a < g_dumps[k].b) { P.didx_hits++; return (int)k; }
        }
        walk = e->over;
    } else walk = e->evicted;
    return walk ? dump_walk(a) : -1;
}
// the newest dump holding a: its generation (0 if none) and end
static u64 in_dump(u64 a, u64* end) {
    int k = dump_find(a);
    if (k < 0) return 0;
    *end = g_dumps[k].b;
    return g_dumps[k].gen;
}
// proven: ShaderEnt.user_vsharp_mask
static void snap_user_vsharps(u32* u, u16 proven) {
    if (!D.sh_ok || (!g_nstreams && !g_ndumps && !(proven && d1_draw_direct_vsharp()))) return;
    for (int i = 0; i + 3 < 16; i++)
        if (snap_vsharp(&u[i], proven >> i & 1)) i += 3;
}

// User data with 64-bit pointers into a dumped table: point them at the draw's own copy.
// User data with 64-bit pointers into memory a table dump went to: shaders read it at GPU time
// (some build buffer descriptors from such a pointer), by when later dumps may have overwritten
// it. The first draw that points at a dump copies it (as it is now, which is what the dump wrote)
// and later draws pointing at the same dump use that copy.
static int dump_index(u64 a) { return dump_find(a); }
static void redirect_user_dumps(u32* u) {
    if (!g_ndumps) return;
    for (int i = 0; i + 1 < 16; i++) {
        u64 v = u[i] | (u64)u[i + 1] << 32;
        if (!v || (v >> 40)) continue;
        int k = dump_index(v);
        if (k < 0) continue;
        if (g_dumps[k].batch != P.batch || !g_dumps[k].nb) {
            u64 len = g_dumps[k].b - g_dumps[k].a;
            u32 need = (u32)((len + 63) & ~63ull);
            if ((u64)P.off + need > P.end) { P.ce_fail++; continue; }
            table_read(g_dumps[k].a, D.sh_map + P.off, len);
            g_dumps[k].nb = SHADOW_VA + P.off;
            g_dumps[k].batch = P.batch;
            P.off += need;
            P.dump_copies++;
        }
        u64 nv = g_dumps[k].nb + (v - g_dumps[k].a);
        u[i] = (u32)nv; u[i + 1] = (u32)(nv >> 32);
        P.redirected++;
        i++;
    }
}
// A write by the command processor (CE dumps, WRITE_DATA). On real hardware it lands between the
// draws around it. Draws recorded here read guest memory only when the batch runs, so a write
// that would change data an earlier draw in the batch still has to read is put into the batch
// itself (vkCmdUpdateBuffer) instead of stopping to run the batch first. Once one write goes that
// way, every later one in the batch does too, so they stay in order. Returns 1 if the write was
// taken; 0 if the caller should write the memory now.
static void dma_note(const typeof(D.dma[0])* e);
static void dma_prune(void);
int d1_draw_cp_write(u64 addr, const void* src, u64 len, int label) {
    if (d1_split && !label) d1_split_drain(DRAIN_WRITE);  // (labels come through the queue)
    d1_geo_drop(addr, len);
    if (!D.ok || !len) return 0;
    int taken = 0;
    pthread_mutex_lock(&D.m);
    // While a submitted batch may still be running, a CPU write could change memory under it:
    // the write goes into a new batch, ordered after it.
    if (!D.recording && (any_pending() || dma_overlap(addr, len))) { begin_batch(); D.deferring = 1; }
    if (D.recording) {
        // A label (fence value) must not land before the draws ahead of it have run. The barrier
        // that goes with it matters too: the game nearly always follows a label with a GPU-side
        // wait on it (WAIT_REG_MEM, ignored here) and a cache flush, so later draws can read what
        // earlier ones wrote. (Writing labels with VK_AMD_buffer_marker instead, without the
        // barrier, brought back single wrong frames.)
        int clash = label || D.deferring || D.nwr >= MAX_WRITES || dma_overlap(addr, len);
        for (int i = 0; i < D.nwr && !clash; i++)
            if (addr < D.wr[i].b && addr + len > D.wr[i].a) clash = 1;
        VkBuffer buf; u64 off;
        // a label inside a pass waits for its end; linear targets waiting to be copied back must land before it
        // (at the batch's end both are true: nothing to wait for)
        if (label && (label_batch() || (D.rendering && !g_nwb)) && D.nlab < MAX_LAB && len <= 8 && !(addr & 3) && !(len & 3) && label_defer() && !dma_overlap(addr, len) &&
            d1_vk_guest_buffer(addr, len, &buf, &off) == 0) {
            int k = D.nlab - 1;  // the same label again: only its last value counts, if nothing written since overlaps it
            while (k >= 0 && !(D.lab[k].a < addr + len && addr < D.lab[k].a + D.lab[k].len)) k--;
            if (k < 0 || D.lab[k].a != addr || D.lab[k].len != len) k = D.nlab;
            D.lab[k].buf = buf; D.lab[k].off = off; D.lab[k].a = addr; D.lab[k].len = (u32)len;
            memcpy(D.lab[k].v, src, len);
            D.nlab += k == D.nlab;
            D.deferring = 1;
            D.labels++;
            D.labels_waited++;
            taken = 1;
        } else if (clash && !(addr & 3) && !(len & 3) && len <= 65536 && d1_vk_guest_buffer(addr, len, &buf, &off) == 0) {
            writeback_flush();
            end_rendering();
            if (label) labels_emit();
            else labels_before(addr, len);
            if (!label && (D.ndma & 511) == 511) dma_prune();
            if (!label && D.ndma < MAX_DMA && (u64)D.up_off + len <= D.up_end) {
                // Through the upload ring, and noted like a DMA copy: the command processor's own
                // reads (flattened descriptor loads) then see the value from here on, as the GPU will.
                memcpy(D.up_map + D.up_off, src, len);
                VkBufferCopy c = {D.up_off, off, len};
                gp_copy(2);
                vkCmdCopyBuffer(D.cb, D.up_buf, buf, 1, &c);
                gp_mark(0);
                D.dma[D.ndma] = (typeof(D.dma[0])){addr, addr + len, (u64)(uintptr_t)(D.up_map + D.up_off), D.tl_val + 1, 0, 0};
                dma_note(&D.dma[D.ndma++]);
                D.up_off = (u32)((D.up_off + len + 255) & ~255ull);
                D.cp_staged++;
            } else { gp_copy(2); vkCmdUpdateBuffer(D.cb, buf, off, len, src); gp_mark(0); }
            memory_barrier();
            D.deferring = 1;
            if (label) D.labels++; else D.deferred++;
            taken = 1;
        } else if (clash) {
            D.why[6]++;
            flush_locked();  // can't put it in the batch: run the batch first
        }
    }
    if (!taken && D.nwr < MAX_WRITES) { D.wr[D.nwr].a = addr; D.wr[D.nwr].b = addr + len; D.nwr++; }
    pthread_mutex_unlock(&D.m);
    if (d1_split && !label && taken) pend_note(addr, addr + len);
    return taken;
}

// ------------------------------------------------------------------------------------------
// DMA_DATA. A copy or fill used to submit everything recorded, wait for the GPU, and then copy on
// the CPU: a full stop once or twice a frame. Now it goes into the batch as a GPU copy, in order
// with the draws around it. The command processor itself still reads some guest memory on the
// CPU while recording (descriptors, a few index lists, constant-RAM loads): those reads see what
// the memory will hold once the copies ahead of them have run (dma_read).

static inline u32 dma_bit(u64 pg) { return (u32)((pg * 0x9E3779B97F4A7C15ull) >> 48); }
static void dma_bits_set(u64* bits, u64 a, u64 b) {
    if (b - a > (16ull << 20)) { D.dma_big++; return; }
    for (u64 pg = a >> 16; pg <= (b - 1) >> 16; pg++) { u32 x = dma_bit(pg); bits[x >> 6] |= 1ull << (x & 63); }
}
// 0: no pending copy can touch [a, a+len) (in bits); 1: maybe
static int dma_bits_maybe(const u64* bits, u64 a, u64 len) {
    if (D.dma_big || len > (1u << 20)) return 1;
    for (u64 pg = a >> 16; pg <= (a + len - 1) >> 16; pg++) { u32 x = dma_bit(pg); if ((bits[x >> 6] >> (x & 63)) & 1) return 1; }
    return 0;
}
static void dma_bounds_add(u64 a, u64 b) {
    if (a < D.dma_lo) D.dma_lo = a;
    if (b > D.dma_hi) D.dma_hi = b;
}
static void dma_note(const typeof(D.dma[0])* e) {
    dma_bounds_add(e->a, e->b);
    dma_bits_set(D.dma_bd, e->a, e->b);
    dma_bits_set(D.dma_ba, e->a, e->b);
    // the source of a copy not yet submitted (a staged source is a host pointer: not tracked)
    if (!e->fill && e->src >> 48 == 0 && !(e->src >= (u64)(uintptr_t)D.up_map && e->src < (u64)(uintptr_t)D.up_map + UPLOAD_SIZE)) {
        dma_bounds_add(e->src, e->src + (e->b - e->a));
        dma_bits_set(D.dma_ba, e->src, e->src + (e->b - e->a));
    }
}
static void dma_prune(void) {
    if (!D.ndma || !D.tl) return;
    u64 done = 0;
    vkGetSemaphoreCounterValue(D.dev, D.tl, &done);
    int n = 0;
    D.dma_lo = ~0ull; D.dma_hi = 0;
    memset(D.dma_bd, 0, sizeof D.dma_bd); memset(D.dma_ba, 0, sizeof D.dma_ba); D.dma_big = 0;
    for (int i = 0; i < D.ndma; i++)
        if (D.dma[i].tl > done) {
            D.dma[n++] = D.dma[i];
            dma_note(&D.dma[i]);
        }
    D.ndma = n;
}
static int dma_overlap(u64 a, u64 len) {
    if (!D.ndma || a >= D.dma_hi || a + len <= D.dma_lo || !dma_bits_maybe(D.dma_ba, a, len)) return 0;
    for (int i = 0; i < D.ndma; i++) {
        if (a < D.dma[i].b && D.dma[i].a < a + len) return 1;
        // the source of a copy that hasn't been submitted: the GPU reads it later
        if (!D.dma[i].fill && D.dma[i].tl > D.tl_val && a < D.dma[i].src + (D.dma[i].b - D.dma[i].a) && D.dma[i].src < a + len) return 1;
    }
    return 0;
}

// These reads come after waits, or go to an address noted earlier: the game may have freed the memory by now. Zeros then.
// A staged copy's source is in our own upload ring, not the game's memory.
static void guest_copy(void* out, u64 a, u64 len) {
    u64 up = (u64)(uintptr_t)D.up_map;
    if ((a >= up && a + len <= up + UPLOAD_SIZE) || d1_mem_valid(a, len)) memcpy(out, (const void*)(uintptr_t)a, len);
    else memset(out, 0, len);
}
// Copy guest memory [a, a+len) as it will be once the DMAs recorded so far (the first lim) have run.
static void dma_read_upto(u64 a, void* out, u64 len, int lim) {
    guest_copy(out, a, len);
    // copies in the batch being recorded, in order (their sources aren't written by the GPU
    // before them: d1_draw_dma checks that)
    if (lim > D.ndma) lim = D.ndma;
    for (int i = 0; i < lim; i++) {
        if (D.dma[i].tl <= D.tl_val) continue;
        u64 lo = a > D.dma[i].a ? a : D.dma[i].a, hi = a + len < D.dma[i].b ? a + len : D.dma[i].b;
        if (lo >= hi) continue;
        u8* o = (u8*)out + (lo - a);
        if (D.dma[i].fill) {
            for (u64 x = lo; x < hi; x++) *o++ = (u8)(D.dma[i].val >> (8 * ((x - D.dma[i].a) & 3)));
        } else {
            dma_read_upto(D.dma[i].src + (lo - D.dma[i].a), o, hi - lo, i);  // the source as it was when copy i ran
        }
    }
}
static void dma_read_locked(u64 a, void* out, u64 len) {
    if (!dma_dst_overlap(a, len)) { guest_copy(out, a, len); return; }
    // Copies into [a, a+len) in submitted batches still to finish: wait for the newest of those
    // batches, then memory holds their results. A copy in the batch being recorded that writes
    // here is worked out on the CPU from its source, which a submitted copy may still be writing:
    // then wait for every submitted batch, as before.
    u64 need = 0;
    int chained = 0;
    for (int i = 0; i < D.ndma; i++) {
        if (!(a < D.dma[i].b && D.dma[i].a < a + len)) continue;
        if (D.dma[i].tl > D.tl_val) { chained = 1; continue; }
        if (D.dma[i].tl > need) need = D.dma[i].tl;
    }
    if (chained)
        for (int i = 0; i < D.ndma; i++)
            if (D.dma[i].tl <= D.tl_val && D.dma[i].tl > need) need = D.dma[i].tl;
    if (need) {
        u64 done = 0;
        vkGetSemaphoreCounterValue(D.dev, D.tl, &done);
        if (done < need) {
            VkSemaphoreWaitInfo wi = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO, NULL, 0, 1, &D.tl, &need};
            u64 t0 = now_ns();
            vkWaitSemaphores(D.dev, &wi, 10000000000ull);
            { u64 dt = now_ns() - t0; D.wait_ns += dt; D.w_dma += dt; if (holding()) D.w_draw += dt; }
            D.dma_waits++;
        }
        dma_prune();
    }
    dma_read_upto(a, out, len, 1 << 30);
}
void d1_draw_dma_read(u64 a, void* out, u64 len) {
    if (d1_split) {
        if (!pend_hit(a, len)) { guest_copy(out, a, len); return; }
        d1_split_drain(DRAIN_DMA);
    }
    if (!D.ndma || a >= D.dma_hi || a + len <= D.dma_lo || !dma_bits_maybe(D.dma_bd, a, len)) { guest_copy(out, a, len); return; }
    if (holding()) { dma_read_locked(a, out, len); return; }  // from inside a draw
    pthread_mutex_lock(&D.m);
    dma_read_locked(a, out, len);
    pthread_mutex_unlock(&D.m);
}
int d1_draw_dma_overlap(u64 a, u64 len) {
    if (d1_split) {
        if (!pend_hit(a, len)) return 0;
        d1_split_drain(DRAIN_DMA);
    }
    if (!D.ndma || a >= D.dma_hi || a + len <= D.dma_lo || !dma_bits_maybe(D.dma_bd, a, len)) return 0;  // only this thread adds copies
    pthread_mutex_lock(&D.m);
    dma_prune();
    int r = dma_dst_overlap(a, len);
    pthread_mutex_unlock(&D.m);
    return r;
}

static struct { u64 n, count; int fill; } g_dma_kinds[64];  // for the log: the sizes copied
static void dma_kind(u64 n, int fill) {
    for (int i = 0; i < 64; i++) {
        if (g_dma_kinds[i].count && (g_dma_kinds[i].n != n || g_dma_kinds[i].fill != fill)) continue;
        g_dma_kinds[i].n = n; g_dma_kinds[i].fill = fill; g_dma_kinds[i].count++;
        return;
    }
}
// Returns 1 when the copy (fill: src unused, every dword = val) went into the batch.
int d1_draw_dma(u64 dst, u64 src, u64 n, int fill, u32 val) {
    d1_geo_drop(dst, n);  // whether the copy goes into the batch or the caller does it
    if (!D.ok || !D.tl) return 0;
    // reasons a copy still runs the old way (stop, wait, CPU copy), counted for the log
    if (!n || n > (256u << 20)) { D.dma_why[0]++; return 0; }
    if (fill && ((dst | n) & 3)) { D.dma_why[1]++; return 0; }
    if (!fill && dst < src + n && src < dst + n) { D.dma_why[2]++; return 0; }  // memmove semantics
    VkBuffer db, sb = VK_NULL_HANDLE; u64 doff, soff = 0;
    if (d1_vk_guest_buffer(dst, n, &db, &doff)) { D.dma_why[3]++; return 0; }
    int staged = !fill && d1_vk_guest_buffer(src, n, &sb, &soff) != 0;  // source in CPU-only memory
    pthread_mutex_lock(&D.m);
    if ((D.ndma & 511) == 511 || D.ndma == MAX_DMA) dma_prune();
    if (D.ndma == MAX_DMA) { D.dma_why[4]++; pthread_mutex_unlock(&D.m); return 0; }
    // the CPU view (dma_read) of a copy's source must be right: not written by the GPU in this
    // batch (draw writes, deferred command-processor writes). An earlier DMA copy into the source
    // is fine: dma_read_locked applies it.
    if (!fill && !staged)
        for (int i = 0; i < D.nwr; i++)
            if (src < D.wr[i].b && D.wr[i].a < src + n) { D.dma_why[5]++; pthread_mutex_unlock(&D.m); return 0; }
    if (!D.recording) begin_batch();
    if (!D.recording) { pthread_mutex_unlock(&D.m); return 0; }
    u64 csrc = src;  // where the CPU view of the copy reads its source
    if (staged) {
        // the source is plain CPU memory the GPU can't read: take it now into the upload ring
        if (dma_dst_overlap(src, n) || (u64)D.up_off + n > D.up_end) { D.dma_why[4]++; pthread_mutex_unlock(&D.m); return 0; }
        memcpy(D.up_map + D.up_off, (const void*)(uintptr_t)src, n);
        sb = D.up_buf; soff = D.up_off;
        csrc = (u64)(uintptr_t)(D.up_map + D.up_off);
        D.up_off = (u32)((D.up_off + n + 255) & ~255ull);
        D.dma_staged++;
    }
    writeback_flush();
    int run = copy_run(), joined = run && g_nrun && g_nrun < 62 && !D.rendering && !run_clash(dst, n, 1) && (fill || staged || !run_clash(src, n, 0));
    if (!joined) end_rendering();
    labels_before(dst, n);
    if (!fill && !staged) labels_before(src, n);
    // A run of copies with nothing in between needs one barrier between each, not two: the one
    // after the previous copy already orders this one.
    if (!D.bar_tail && !(joined && g_nrun)) memory_barrier();
    else D.dma_bar_saved++;
    if (fill) { gp_copy(1); vkCmdFillBuffer(D.cb, db, doff, n, val); gp_mark(0); }
    else {
        VkBufferCopy c = {soff, doff, n};
        gp_copy(1);
        vkCmdCopyBuffer(D.cb, sb, db, 1, &c);
        gp_mark(0);
    }
    if (run) {
        g_vmem = 1;
        g_run_of[g_nrun].a = dst; g_run_of[g_nrun].b = dst + n; g_run_of[g_nrun++].write = 1;
        if (!fill && !staged) { g_run_of[g_nrun].a = src; g_run_of[g_nrun].b = src + n; g_run_of[g_nrun++].write = 0; }
        D.pass_pend = 1;
        D.bar_tail = 0;
    } else memory_barrier();
    D.dma[D.ndma] = (typeof(D.dma[0])){dst, dst + n, csrc, D.tl_val + 1, val, fill};
    dma_note(&D.dma[D.ndma++]);
    // later command-processor writes to either range go into the batch after this copy
    // (dma_overlap in their clash checks)
    tex_note_write(dst, n);
    D.dma_gpu++;
    dma_kind(n, fill);
    pthread_mutex_unlock(&D.m);
    return 1;
}

// ------------------------------------------------------------------------------------------
// The split (D1_DRAW_SPLIT=0 turns it off; hle_gpu.c has the queue). The thread that reads the command stream (the reader) also
// makes every read of memory the game or the constant engine may change soon, where it always was made: descriptors,
// tables, flattened loads, copies of stream buffers. What it found goes to a second thread (the recorder), which does
// everything else in the same order: targets, passes, textures, pipelines, commands, submits, labels, interrupts and
// flips. The game learns that memory is free only from those last three, so what the recorder reads later (texels,
// index lists) is still there. D and all that hangs off it is the recorder's; P, the streams, the dumps and what is
// below here is the reader's. A case that needs both drains the queue first and runs the code there is without a split.
u64 d1_split_drains[DRAIN_N];

// Memory that DMA copies sent to the recorder will still write (the recorder's own list is D.dma).
static struct {
    u64 lo, hi, bits[1024];
    int n;
    struct { u64 a, b; } r[MAX_DMA];
} g_pend;
static void pend_clear(void) { g_pend.n = 0; g_pend.lo = ~0ull; g_pend.hi = 0; memset(g_pend.bits, 0, sizeof g_pend.bits); }
static int pend_note(u64 a, u64 b) {  // 0: the list is full even with the finished ones gone
    if (g_pend.n == MAX_DMA) { d1_split_drain(DRAIN_DMA); if (g_pend.n == MAX_DMA) return 0; }
    if (a < g_pend.lo) g_pend.lo = a;
    if (b > g_pend.hi) g_pend.hi = b;
    if (b - a > (16ull << 20)) memset(g_pend.bits, 0xff, sizeof g_pend.bits);
    else for (u64 pg = a >> 16; pg <= (b - 1) >> 16; pg++) { u32 x = dma_bit(pg); g_pend.bits[x >> 6] |= 1ull << (x & 63); }
    g_pend.r[g_pend.n].a = a; g_pend.r[g_pend.n++].b = b;
    return 1;
}
static int pend_hit(u64 a, u64 len) {
    if (!len || a >= g_pend.hi || a + len <= g_pend.lo) return 0;
    int maybe = len > (1u << 20);
    for (u64 pg = a >> 16; !maybe && pg <= (a + len - 1) >> 16; pg++) { u32 x = dma_bit(pg); maybe = (g_pend.bits[x >> 6] >> (x & 63)) & 1; }
    for (int i = 0; maybe && i < g_pend.n; i++)
        if (a < g_pend.r[i].b && g_pend.r[i].a < a + len) return 1;
    return 0;
}
static void new_copies(void);
void d1_split_drain(int why) {
    d1_split_drains[why]++;
    dq_drain(d1_split);
    // now the recorder's list is complete: take it over, less the copies that have finished
    pthread_mutex_lock(&D.m);
    dma_prune();
    pend_clear();
    for (int i = 0; i < D.ndma; i++) pend_note(D.dma[i].a, D.dma[i].b);
    pthread_mutex_unlock(&D.m);
    new_copies();  // what is run here next may change memory that copies were made of
}
// A DMA copy the reader comes to. 1: it can go to the recorder; 0: everything before it is recorded, run it here.
int d1_split_dma(u64 dst, u64 src, u64 n) {
    // out of memory the constant engine dumps to: a dump the reader makes next would be copied in place of this one.
    // Into such memory or a stream: the reader copies from there for the next draws.
    int here = (src < g_dhi && g_dlo < src + n) || (dst < g_dhi && g_dlo < dst + n) || in_stream(dst);
    if (here) d1_split_drain(DRAIN_DMA);
    return (!n || pend_note(dst, dst + n)) && !here;
}
static void table_read(u64 a, void* out, u64 len) {
    if (d1_split) d1_draw_dma_read(a, out, len);
    else dma_read_locked(a, out, len);
}

// Copies go to one part of the shadow buffer (region) after another. The recorder says which batch was the last to use
// one, and it is filled again only when the GPU is through with that.
static struct {
    int at;
    u64 epoch, signals;
    _Atomic u64 free_at[NSLOT];  // timeline value; ~0: still in use
} g_region;
// Copies made so far are not used for the draws that follow.
static void new_copies(void) { P.batch = 1ull << 63 | ++g_region.epoch; }  // never one of D.flushes'
static void region_open(int r) {
    atomic_store(&g_region.free_at[r], ~0ull);
    g_region.at = r;
    P.off = (u32)r * SLOT_SHADOW;
    P.end = P.off + SLOT_SHADOW;
    new_copies();
}
static void region_next(void) {
    *(u32*)dq_put(d1_split, DM_FLUSH, 4) = 7;  // so the region isn't tied to a batch nobody has submitted
    *(u32*)dq_put(d1_split, DM_REGION, 4) = (u32)g_region.at;
    int r = (g_region.at + 1) % NSLOT;
    if (atomic_load(&g_region.free_at[r]) == ~0ull) d1_split_drain(DRAIN_ROOM);
    u64 tl = atomic_load(&g_region.free_at[r]), done = 0;
    vkGetSemaphoreCounterValue(D.dev, D.tl, &done);
    if (done < tl) {
        VkSemaphoreWaitInfo wi = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO, NULL, 0, 1, &D.tl, &tl};
        dq_send(d1_split);
        vkWaitSemaphores(D.dev, &wi, 10000000000ull);
    }
    region_open(r);
}
void d1_draw_region(u32 r) {  // the recorder: no draw after this reads region r
    atomic_store(&g_region.free_at[r], D.tl_val);
    D.sh_from = D.sh_to = (r + 1) % NSLOT * SLOT_SHADOW;
}
u64 d1_draw_epoch(void) { return d1_split ? P.batch : 0; }
// By the time a command buffer's memory comes back with new contents the game has been told it was free, so the
// count has moved, and copies of the old contents are no longer used.
static void split_epoch(void) {
    u64 n = atomic_load(&g_signals);
    if (n == g_region.signals) return;
    g_region.signals = n;
    new_copies();
}
// Turns the split on (q) or off (NULL). 0: not possible (yet).
int d1_draw_split(DrawQ* q) {
    if (q && (!D.ok || !D.tl || !D.sh_ok)) return 0;
    if (d1_split) d1_split_drain(DRAIN_SWITCH);
    pthread_mutex_lock(&D.m);
    flush_locked_mode(1);  // the GPU has finished with every part of the shadow buffer
    if (q) {
        for (int i = 0; i < NSLOT; i++) atomic_store(&g_region.free_at[i], 0);
        region_open(0);
        D.sh_from = D.sh_to = 0;
        pend_clear();
    }
    d1_split = q;
    pthread_mutex_unlock(&D.m);
    return 1;
}

// A draw on its way to the recorder.
typedef struct { u64 a, n; } DrawBuf;  // memory it reads through a buffer descriptor; n: with BUF_ flags
typedef struct {
    ShaderEnt *vs, *ps;
    DrawInfo di;
    u64 flat[2];                  // VS, PS: the block of flattened loads (0: none)
    u32 raw[2][16], user[2][16];  // user data as set, and as the shaders get it (pointing at the copies)
    u32 prim, stream_index;       // stream_index: the index list is in a command stream
    u32 sh_to;                    // copies made so far, up to this draw's
    u32 buf_at, nbuf;             // DrawBufs, at data + buf_at
    u32 ndirect;                  // DrawDirects, after them
    _Alignas(16) u32 data[];      // per stage: 8 words for each image, then 4 for each sampler
} DrawMsg;
static DrawBuf g_buf[2 * GCN_MAX_FLAT_VSHARP + 8];
static u32 g_nbuf;
typedef struct { u32 at, v[4]; } DrawDirect;  // a V# of a flat block (at: its place in the shadow buffer)
static DrawDirect g_direct[2 * GCN_MAX_FLAT_VSHARP];
static u32 g_ndirect;

// ------------------------------------------------------------------------------------------
// render targets
// The targets by address: every sampled texture asks. A list per bucket, the lowest place in D.tg first; numbers are place + 1, 0 ends it.
static u16 g_tg_head[1024], g_tg_next[MAX_TARGETS + 1];
static inline u16* tg_bucket(u64 addr) { return &g_tg_head[(u32)(addr >> 8) * 0x9E3779B1u >> 22]; }
static void tg_link(int i) {
    u16* p = tg_bucket(D.tg[i].addr);
    while (*p && *p <= i) p = &g_tg_next[*p];
    g_tg_next[i + 1] = *p;
    *p = (u16)(i + 1);
}
static void tg_unlink(int i) {
    for (u16* p = tg_bucket(D.tg[i].addr); *p; p = &g_tg_next[*p])
        if (*p == i + 1) { *p = g_tg_next[i + 1]; return; }
}
// the first target at or after i with this address, or -1
static int tg_at(u64 addr, int i) {
    for (int j = *tg_bucket(addr); j; j = g_tg_next[j])
        if (j > i && D.tg[j - 1].addr == addr) return j - 1;
    return -1;
}
static Target* find_target(u64 addr) {
    Target* best = NULL;
    for (int i = tg_at(addr, 0); i >= 0; i = tg_at(addr, i + 1))
        if (!best || D.tg[i].stamp > best->stamp) best = &D.tg[i];
    return best;
}
static void retire_image(VkImage img, VkDeviceMemory mem, VkImageView view) {
    if (!img && !view) return;
    if (D.ngarbage < 1024) {
        D.garbage[D.ngarbage++] = (Garbage){.img = img, .mem = mem, .view = view};
    }
}

// Where images are created, for the count in the stats: one made every frame costs time on every GPU.
enum { IMG_TARGET, IMG_SUB, IMG_ROW, IMG_VOL, IMG_S8, IMG_TEX, IMG_SELF };
static VkResult image_memory(VkImage img, VkDeviceMemory* mem, VkDeviceSize* size);
static int make_image(Target* t) {
    VkImageUsageFlags use = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                            (t->depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    if (!t->layers) t->layers = 1;
    if (t->storage) use |= VK_IMAGE_USAGE_STORAGE_BIT;  // not on every target: it can cost a card its compression
#ifdef VK_EXT_attachment_feedback_loop_layout
    if (D.fb) use |= VK_IMAGE_USAGE_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT;
#endif
    VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D, t->fmt, {t->w, t->h, 1}, 1, t->layers,
                            VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL, use, VK_SHARING_MODE_EXCLUSIVE};
    CK(vkCreateImage(D.dev, &ii, NULL, &t->img));
    D.img_made[IMG_TARGET]++;
    VkResult alloc = image_memory(t->img, &t->mem, NULL);
    if (alloc) { vkDestroyImage(D.dev, t->img, NULL); t->img = VK_NULL_HANDLE; }  // tried again at every draw
    CK(alloc);
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, t->img, VK_IMAGE_VIEW_TYPE_2D, t->fmt, {0},
                                {t->depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    CK(vkCreateImageView(D.dev, &vi, NULL, &t->view));
    if (t->depth && t->fmt == VK_FORMAT_D32_SFLOAT_S8_UINT) {
        vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
        CK(vkCreateImageView(D.dev, &vi, NULL, &t->aview));
        vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT;
        CK(vkCreateImageView(D.dev, &vi, NULL, &t->sview));
        vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    }
    if (t->layers > 1)
        for (u32 l = 0; l < t->layers; l++) {
            vi.subresourceRange.baseArrayLayer = l;
            CK(vkCreateImageView(D.dev, &vi, NULL, &t->lview[l]));
        }
    t->fresh = 1;
    return 0;
}
static void retire_view(VkImageView v) {
    if (v && D.ngarbage < 1024) {
        D.garbage[D.ngarbage++] = (Garbage){.view = v};
    }
}
static void retire_pipe(VkPipeline p) {
    if (p && D.ngarbage < 1024) {
        D.garbage[D.ngarbage++] = (Garbage){.pipe = p};
    }
}
static void retire_swz(Target* t) {
    for (int i = 0; i < 4; i++) { retire_view(t->swz_view[i]); t->swz_view[i] = t->swz_base[i] = VK_NULL_HANDLE; }
}

// A target read as two sizes in turn (the Director's planet maps) needs two copies, and making one for each read costs
// time on every GPU: the copy not in use (corner, row or volume) waits here. Its owner's gen says whether its contents
// are still current. Least recently used out past the byte or entry limit, or when nothing asked for it for a while.
typedef struct {
    Target* tg;  // NULL: free
    int kind, arr, fresh;
    u32 w, h, d;
    VkFormat fmt;
    VkImage img;
    VkDeviceMemory mem;
    VkImageView view;
    u64 gen, bytes, used;
    u64 batch;  // the batch being recorded when it was parked: the last one that can have used it
} Spare;
#define NSPARE 128
#define SPARE_IDLE_NS 2000000000ull
static Spare g_spare[NSPARE];
static u64 g_spare_bytes, g_spare_checked;

static void spare_drop(Spare* s, int now) {  // now: the GPU is known to be done with it
    for (int i = 0; i < 4; i++)  // channel-select views of it go first
        if (s->tg->swz_view[i] && s->tg->swz_base[i] == s->view) {
            if (now) vkDestroyImageView(D.dev, s->tg->swz_view[i], NULL);
            else retire_view(s->tg->swz_view[i]);
            s->tg->swz_view[i] = s->tg->swz_base[i] = VK_NULL_HANDLE;
        }
    if (now) {
        vkDestroyImageView(D.dev, s->view, NULL);
        vkDestroyImage(D.dev, s->img, NULL);
        vkFreeMemory(D.dev, s->mem, NULL);
    } else retire_image(s->img, s->mem, s->view);  // earlier batches may still be reading it
    g_spare_bytes -= s->bytes;
    s->tg = NULL;
}
// Parks the copy in a target's fields (c: its owner and shape) and clears all three, so nothing else can retire it.
static void spare_put(Spare c, VkImage* img, VkDeviceMemory* mem, VkImageView* view) {
    c.img = *img; c.mem = *mem; c.view = *view;
    *img = VK_NULL_HANDLE; *mem = VK_NULL_HANDLE; *view = VK_NULL_HANDLE;
    if (!c.img) return;
    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(D.dev, c.img, &mr);
    while (mr.size <= D.spare_max) {
        Spare *slot = NULL, *old = NULL;
        for (int i = 0; i < NSPARE; i++)
            if (!g_spare[i].tg) slot = &g_spare[i];
            else if (!old || g_spare[i].used < old->used) old = &g_spare[i];
        if (slot && g_spare_bytes + mr.size <= D.spare_max) {
            *slot = c;
            slot->bytes = mr.size;
            slot->used = D.now;
            slot->batch = D.flushes + 1;
            g_spare_bytes += mr.size;
            return;
        }
        spare_drop(old, 0);
    }
    c.bytes = 0;  // larger than the whole limit
    spare_drop(&c, 0);
}
// fills in the image of a waiting copy with the same owner and shape
static int spare_take(Spare* c) {
    for (int i = 0; i < NSPARE; i++) {
        Spare* s = &g_spare[i];
        if (s->tg != c->tg || s->kind != c->kind || s->arr != c->arr || s->w != c->w || s->h != c->h || s->d != c->d || s->fmt != c->fmt) continue;
        *c = *s;
        g_spare_bytes -= s->bytes;
        s->tg = NULL;
        return 1;
    }
    return 0;
}
static void spare_forget(const Target* tg) {
    for (int i = 0; i < NSPARE; i++)
        if (g_spare[i].tg == tg) spare_drop(&g_spare[i], 0);
}
static void spare_expire(void) {
    if (D.now - g_spare_checked < SPARE_IDLE_NS / 2) return;
    g_spare_checked = D.now;
    for (int i = 0; i < NSPARE; i++)
        if (g_spare[i].tg && D.now - g_spare[i].used > SPARE_IDLE_NS) spare_drop(&g_spare[i], 0);
}
// Out of GPU memory: free the waiting copies the GPU is done with. Slots are used in turn, so a batch NSLOT behind the
// last submitted one has finished.
static int spare_reclaim(void) {
    int n = 0;
    for (int i = 0; i < NSPARE; i++)
        if (g_spare[i].tg && g_spare[i].batch + NSLOT <= D.flushes) { spare_drop(&g_spare[i], 1); n++; }
    return n;
}
// Device-local memory for an image, bound to it; *mem is null when that fails.
static VkResult image_memory(VkImage img, VkDeviceMemory* mem, VkDeviceSize* size) {
    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(D.dev, img, &mr);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
    VkResult r = vkAllocateMemory(D.dev, &ai, NULL, mem);
    if (r && spare_reclaim()) r = vkAllocateMemory(D.dev, &ai, NULL, mem);
    if (!r && (r = vkBindImageMemory(D.dev, img, *mem, 0))) vkFreeMemory(D.dev, *mem, NULL);
    if (r) *mem = VK_NULL_HANDLE;
    else if (size) *size = mr.size;
    return r;
}
// An image with its memory and one view: all three, or none.
static int image_make(int site, const VkImageCreateInfo* ii, VkImageViewCreateInfo vi, VkImage* img, VkDeviceMemory* mem, VkImageView* view) {
    *mem = VK_NULL_HANDLE; *view = VK_NULL_HANDLE;
    if (vkCreateImage(D.dev, ii, NULL, img)) { *img = VK_NULL_HANDLE; return -1; }
    D.img_made[site]++;
    if (!image_memory(*img, mem, NULL)) {
        vi.image = *img;
        if (!vkCreateImageView(D.dev, &vi, NULL, view)) return 0;
        *view = VK_NULL_HANDLE;
        vkFreeMemory(D.dev, *mem, NULL);
        *mem = VK_NULL_HANDLE;
    }
    vkDestroyImage(D.dev, *img, NULL);
    *img = VK_NULL_HANDLE;
    return -1;
}

// The game reuses the same memory for differently shaped targets within a frame (transient
// buffers). Each shape keeps its own image, so they aren't reallocated every frame.
static void begin_batch(void);
static void flush_locked(void);
static u32 fmt_bytes(VkFormat f) {
    switch (f) {
    case VK_FORMAT_R8_UNORM: case VK_FORMAT_R8_SNORM: case VK_FORMAT_R8_UINT: case VK_FORMAT_R8_SINT: case VK_FORMAT_R8_SRGB: return 1;
    case VK_FORMAT_R16_UNORM: case VK_FORMAT_R16_SFLOAT: case VK_FORMAT_R16_UINT: case VK_FORMAT_R16_SINT: case VK_FORMAT_R8G8_UNORM:
    case VK_FORMAT_R8G8_SRGB: case VK_FORMAT_R5G6B5_UNORM_PACK16: return 2;
    case VK_FORMAT_R32_SFLOAT: case VK_FORMAT_R32_UINT: case VK_FORMAT_R8G8B8A8_UNORM: case VK_FORMAT_R8G8B8A8_SRGB: case VK_FORMAT_R8G8B8A8_UINT:
    case VK_FORMAT_R16G16_SFLOAT: case VK_FORMAT_R16G16_UNORM: case VK_FORMAT_A2B10G10R10_UNORM_PACK32: case VK_FORMAT_B10G11R11_UFLOAT_PACK32:
    case VK_FORMAT_D32_SFLOAT: case VK_FORMAT_D32_SFLOAT_S8_UINT: return 4;
    case VK_FORMAT_R16G16B16A16_SFLOAT: case VK_FORMAT_R16G16B16A16_UNORM: case VK_FORMAT_R32G32_SFLOAT: return 8;
    case VK_FORMAT_R32G32B32A32_SFLOAT: return 16;
    default: return 0;
    }
}

// The same memory drawn as one target and then used as another of the same pixel size (a 32-bit
// float colour target later used as the depth buffer): carry the contents over. The two can be
// sized differently (the water's 2048x1152 linear-depth target is then bound as a 1920x1080
// depth buffer and read back through it): the part both cover is copied.
static void carry_alias(Target* from, Target* to) {
    u32 bpp = fmt_bytes(from->fmt);
    if (!bpp || bpp != fmt_bytes(to->fmt) || from->layers != to->layers || from->fresh) return;
    // differently sized colour targets sharing memory are the game reusing it: nothing to carry
    if (from->depth == to->depth && (from->w != to->w || from->h != to->h)) return;
    u32 mw = from->w < to->w ? from->w : to->w, mh = from->h < to->h ? from->h : to->h;
    end_rendering();
    if (to->fresh) { image_barrier(to->img, to->depth); to->fresh = 0; }
    VkImageAspectFlags fa = from->depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    VkImageAspectFlags ta = to->depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    if (from->depth == to->depth || (d1vk_depth_copy() && (from->depth ? to : from)->fmt == VK_FORMAT_R32_SFLOAT)) {
        VkImageCopy rg = {{fa, 0, 0, 1}, {0, 0, 0}, {ta, 0, 0, 1}, {0, 0, 0}, {mw, mh, 1}};
        gp_copy(3);
        vkCmdCopyImage(D.cb, from->img, VK_IMAGE_LAYOUT_GENERAL, to->img, VK_IMAGE_LAYOUT_GENERAL, 1, &rg);
        gp_mark(0);
    } else {  // colour <-> depth goes through a buffer
        VkDeviceSize need = (VkDeviceSize)mw * mh * bpp;
        if (need > D.alias_size) {
            if (D.alias_buf) { flush_locked(); vkDestroyBuffer(D.dev, D.alias_buf, NULL); vkFreeMemory(D.dev, D.alias_mem, NULL); D.alias_buf = VK_NULL_HANDLE; D.alias_size = 0; begin_batch(); }
            VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, need, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE};
            if (vkCreateBuffer(D.dev, &bi, NULL, &D.alias_buf)) { D.alias_buf = VK_NULL_HANDLE; return; }
            VkMemoryRequirements mr;
            vkGetBufferMemoryRequirements(D.dev, D.alias_buf, &mr);
            VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
            if (vkAllocateMemory(D.dev, &ai, NULL, &D.alias_mem)) { vkDestroyBuffer(D.dev, D.alias_buf, NULL); D.alias_buf = VK_NULL_HANDLE; return; }
            vkBindBufferMemory(D.dev, D.alias_buf, D.alias_mem, 0);
            D.alias_size = need;
        }
        VkBufferImageCopy c1 = {0, 0, 0, {fa, 0, 0, 1}, {0, 0, 0}, {mw, mh, 1}};
        gp_copy(3);
        vkCmdCopyImageToBuffer(D.cb, from->img, VK_IMAGE_LAYOUT_GENERAL, D.alias_buf, 1, &c1);
        gp_mark(0);
        memory_barrier();
        VkBufferImageCopy c2 = {0, 0, 0, {ta, 0, 0, 1}, {0, 0, 0}, {mw, mh, 1}};
        gp_copy(3);
        vkCmdCopyBufferToImage(D.cb, D.alias_buf, to->img, VK_IMAGE_LAYOUT_GENERAL, 1, &c2);
        gp_mark(0);
    }
    memory_barrier();
    to->wstamp = from->wstamp;
    to->gen++;
    D.alias_copies++;
}

// make_image failed: back to the old images. The channel-select views stay as they are now: running out of memory on
// the way can have destroyed some (spare_reclaim).
static void keep_old(Target* t, Target* old) {
    memcpy(old->swz_view, t->swz_view, sizeof t->swz_view);
    memcpy(old->swz_base, t->swz_base, sizeof t->swz_base);
    *t = *old;
}
// A target first drawn as one layer and later as slice N of a layered target: give it enough
// layers (32 or 64) and keep what layer 0 already holds.
static void promote_layers(Target* t, u32 need) {
    u32 nl = need <= 32 ? 32 : 64;
    Target old = *t;
    t->img = VK_NULL_HANDLE; t->view = VK_NULL_HANDLE; t->aview = t->sview = VK_NULL_HANDLE;
    memset(t->lview, 0, sizeof t->lview);
    t->layers = nl;
    t->vol_img = VK_NULL_HANDLE; t->vol_view = VK_NULL_HANDLE; t->vol_mem = VK_NULL_HANDLE;
    if (make_image(t)) { keep_old(t, &old); return; }
    if (!old.fresh) {
        end_rendering();
        image_barrier(t->img, t->depth);
        t->fresh = 0;
        VkImageAspectFlags a = t->depth ? (VK_IMAGE_ASPECT_DEPTH_BIT | (t->aview ? VK_IMAGE_ASPECT_STENCIL_BIT : 0)) : VK_IMAGE_ASPECT_COLOR_BIT;
        VkImageCopy rg = {{a, 0, 0, old.layers}, {0, 0, 0}, {a, 0, 0, old.layers}, {0, 0, 0}, {t->w, t->h, 1}};
        gp_copy(4);
        vkCmdCopyImage(D.cb, old.img, VK_IMAGE_LAYOUT_GENERAL, t->img, VK_IMAGE_LAYOUT_GENERAL, 1, &rg);
        gp_mark(0);
        memory_barrier();
    }
    retire_image(old.img, old.mem, old.view);
    retire_view(old.aview);
    retire_view(old.sview);
    retire_image(old.vol_img, old.vol_mem, old.vol_view);
    for (u32 l = 0; l < old.layers && l < 64; l++) retire_view(old.lview[l]);
    retire_swz(t);
    t->gen++;
}

// The image is sized to what the game draws (the screen scissor, e.g. 1920x1080) rather than
// the padded pitch (1920x1088, 2048x1152), so textures that read it back match it exactly.
// If a later draw covers more, the image grows and keeps its contents.
static void grow_extent(Target* t, u32 ew, u32 eh) {
    Target old = *t;
    t->w = ew > t->w ? ew : t->w;
    t->h = eh > t->h ? eh : t->h;
    t->img = VK_NULL_HANDLE; t->view = VK_NULL_HANDLE; t->aview = t->sview = VK_NULL_HANDLE;
    memset(t->lview, 0, sizeof t->lview);
    if (make_image(t)) { keep_old(t, &old); return; }
    if (!old.fresh) {
        end_rendering();
        image_barrier(t->img, t->depth);
        t->fresh = 0;
        VkImageAspectFlags a = t->depth ? (VK_IMAGE_ASPECT_DEPTH_BIT | (t->aview ? VK_IMAGE_ASPECT_STENCIL_BIT : 0)) : VK_IMAGE_ASPECT_COLOR_BIT;
        VkImageCopy rg = {{a, 0, 0, t->layers}, {0, 0, 0}, {a, 0, 0, t->layers}, {0, 0, 0}, {old.w, old.h, 1}};
        gp_copy(5);
        vkCmdCopyImage(D.cb, old.img, VK_IMAGE_LAYOUT_GENERAL, t->img, VK_IMAGE_LAYOUT_GENERAL, 1, &rg);
        gp_mark(0);
        memory_barrier();
    }
    retire_image(old.img, old.mem, old.view);
    retire_view(old.aview);
    retire_view(old.sview);
    for (u32 l = 0; l < old.layers && l < 64; l++) retire_view(old.lview[l]);
    retire_swz(t);
    retire_image(t->vol_img, t->vol_mem, t->vol_view);
    t->vol_img = VK_NULL_HANDLE; t->vol_mem = VK_NULL_HANDLE; t->vol_view = VK_NULL_HANDLE;
    t->sub_gen = ~0ull;
    t->vol_gen = ~0ull;
    t->gen++;
}

static Target* get_target(u64 addr, u32 w, u32 h, VkFormat fmt, int depth, u32 layers, u32 ew, u32 eh) {
    if (!ew || ew > w) ew = w;
    if (!eh || eh > h) eh = h;
    if (layers < 1) layers = 1;
    if (layers > 64) layers = 64;
    if (!w || !h || w > 16384 || h > 16384 || fmt == VK_FORMAT_UNDEFINED) return NULL;
    // A scene a few lines smaller than the display (anti-aliasing at full size): images of exactly its size, or every texture of it is a copy
    u32 sw, sh;
    int full_aa = d1_scene_frame(&sw, &sh) && sh * 20 >= (u32)d1_render_height() * 19;
    Target* newest = find_target(addr);
    for (int i = tg_at(addr, 0); i >= 0; i = tg_at(addr, i + 1)) {
        Target* t = &D.tg[i];
        if (t->kw == w && t->kh == h && t->fmt == fmt && t->depth == depth && !(full_aa && target_other_scene(t->w, t->h, ew, eh))) {
            if (t->layers < layers) promote_layers(t, layers);
            if (ew > t->w || eh > t->h) grow_extent(t, ew, eh);
            if (newest && newest != t && newest->wstamp > t->wstamp) carry_alias(newest, t);
            t->stamp = ++D.stamp_ctr;
            return t;
        }
    }
    Target* t;
    if (D.ntg < MAX_TARGETS) t = &D.tg[D.ntg++];
    else {  // full: replace the least recently used
        t = &D.tg[0];
        for (int i = 1; i < D.ntg; i++)
            if (D.tg[i].stamp < t->stamp) t = &D.tg[i];
        retire_image(t->img, t->mem, t->view);
        retire_view(t->aview);
        retire_view(t->sview);
        retire_image(t->sub_img, t->sub_mem, t->sub_view);
        retire_image(t->self_img, t->self_mem, t->self_view);
        retire_image(t->vol_img, t->vol_mem, t->vol_view);
        retire_image(t->row_img, t->row_mem, t->row_view);
        t->row_img = VK_NULL_HANDLE;
        retire_image(t->s8_img, t->s8_mem, t->s8_view);
        for (u32 l = 0; l < t->layers && l < 64; l++) retire_view(t->lview[l]);
        spare_forget(t);
        retire_swz(t);
        tg_unlink((int)(t - D.tg));
    }
    memset(t, 0, sizeof *t);
    {   // the first targets made, with the sizes they come from (for resolution problems)
        static int logged;
        if (logged < 80 && (w >= 512 || h >= 512)) {
            logged++;
            d1_log("[target] new %s 0x%010lx: pitch size %ux%u, screen scissor %ux%u -> image %ux%u, format %d", depth ? "depth" : "colour", addr, w, h,
                   ew, eh, ew < w ? ew : w, eh < h ? eh : h, (int)fmt);
        }
    }
    t->addr = addr;
    tg_link((int)(t - D.tg));
    t->kw = w;
    t->kh = h;
    t->w = ew;
    t->h = eh;
    t->fmt = fmt;
    t->depth = depth;
    t->layers = layers;
    t->stamp = ++D.stamp_ctr;
    if (make_image(t)) { tg_unlink((int)(t - D.tg)); t->addr = 0; return NULL; }
    if (newest && newest->wstamp) carry_alias(newest, t);
    return t;
}

// A draw that samples one of its own colour attachments (the game's in-place filters) reads a copy of
// the target made before the draw: reading an attachment while it is rendered is undefined without the
// feedback loop layout, and with it the driver does the job (D1_SELF_READ_COPY=0: never). Set per draw.
static Target* g_selfcol[8];
static int g_self_on, g_self_draw, g_self_said;
static int self_is_col(const Target* tg) {
    for (int i = 0; i < 8; i++) if (g_selfcol[i] == tg) return 1;
    return 0;
}
static int self_read_copy(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("D1_SELF_READ_COPY"); on = !(e && !strcmp(e, "0")); }
    return on && !D.fb;
}
static VkImageView self_copy(Target* tg) {
    if (!tg->self_img || tg->self_w != tg->w || tg->self_h != tg->h) {
        spare_put((Spare){.tg = tg, .kind = IMG_SELF, .w = tg->self_w, .h = tg->self_h, .d = 1, .fmt = tg->fmt, .fresh = tg->self_fresh,
                          .gen = tg->self_gen}, &tg->self_img, &tg->self_mem, &tg->self_view);
        Spare c = {.tg = tg, .kind = IMG_SELF, .w = tg->w, .h = tg->h, .d = 1, .fmt = tg->fmt};
        if (spare_take(&c)) {
            tg->self_img = c.img; tg->self_mem = c.mem; tg->self_view = c.view;
            tg->self_fresh = c.fresh; tg->self_gen = c.gen;
        } else {
            VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D, tg->fmt, {tg->w, tg->h, 1}, 1, 1,
                                    VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE};
            VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, VK_NULL_HANDLE, VK_IMAGE_VIEW_TYPE_2D, tg->fmt, {0},
                                        {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
            if (image_make(IMG_SELF, &ii, vi, &tg->self_img, &tg->self_mem, &tg->self_view)) return tg->view;
            tg->self_fresh = 1;
            tg->self_gen = ~0ull;
        }
        tg->self_w = tg->w;
        tg->self_h = tg->h;
    }
    if (tg->self_gen != tg->gen) {
        if (!try_hoist_before_pass(tg, 0)) end_rendering();  // copies can't happen inside a render pass; the draw starts a new one
        else if (D.pass_pend) memory_barrier();
        if (tg->fresh) { image_barrier(tg->img, tg->depth); tg->fresh = 0; }
        if (tg->self_fresh) { image_barrier(tg->self_img, 0); tg->self_fresh = 0; }
        VkImageCopy rg = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {tg->w, tg->h, 1}};
        gp_copy(6);
        vkCmdCopyImage(D.cb, tg->img, VK_IMAGE_LAYOUT_GENERAL, tg->self_img, VK_IMAGE_LAYOUT_GENERAL, 1, &rg);
        gp_mark(0);
        memory_barrier();
        tg->self_gen = tg->gen;
        if (!g_self_said) { g_self_said = 1; d1_log("[self-read] a draw samples the colour target it writes (0x%010lx): the shader reads a copy", tg->addr); }
    }
    return tg->self_view;
}

// A texture that describes only part of a target (a 160x90 image in a 256x128 target, a
// 1920x1080 image in a 1920x1088 one) samples a copy of that corner, so its coordinates match.
static int res_raised(void);
static VkImageView target_region_view(Target* tg, u32 tw, u32 th) {
    if (tw >= tg->w && th >= tg->h) return g_self_on ? self_copy(tg) : tg->view;
    int whole = target_raised_whole(tg->w, tg->h, tw, th, res_raised());
    if (tg->w >= 1024 && tg->h >= 512) {
        static int logged;
        if (logged < 30) {
            logged++;
            d1_log("[target] texture reads %ux%u of the %ux%u target 0x%010lx (format %d)%s", tw, th, tg->w, tg->h, tg->addr, (int)tg->fmt,
                   whole ? ": whole target used (raised resolution)" : "");
        }
        // With a raised render resolution, a texture the game still describes at about its old
        // size (2048x1152 for a 2560x1440 target) means the whole target
        if (whole) return g_self_on ? self_copy(tg) : tg->view;
    }
    if (tw > tg->w) tw = tg->w;
    if (th > tg->h) th = tg->h;
    if (!tg->sub_img || tg->sub_w != tw || tg->sub_h != th) {
        spare_put((Spare){.tg = tg, .kind = IMG_SUB, .w = tg->sub_w, .h = tg->sub_h, .d = 1, .fmt = tg->fmt, .fresh = tg->sub_fresh,
                          .gen = tg->sub_gen}, &tg->sub_img, &tg->sub_mem, &tg->sub_view);
        Spare c = {.tg = tg, .kind = IMG_SUB, .w = tw, .h = th, .d = 1, .fmt = tg->fmt};
        if (spare_take(&c)) {
            tg->sub_img = c.img; tg->sub_mem = c.mem; tg->sub_view = c.view;
            tg->sub_fresh = c.fresh; tg->sub_gen = c.gen;
        } else {
            VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D, tg->fmt, {tw, th, 1}, 1, 1,
                                    VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_SHARING_MODE_EXCLUSIVE};
            VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, VK_NULL_HANDLE, VK_IMAGE_VIEW_TYPE_2D, tg->fmt, {0},
                                        {tg->depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
            if (image_make(IMG_SUB, &ii, vi, &tg->sub_img, &tg->sub_mem, &tg->sub_view)) return tg->view;
            tg->sub_fresh = 1;
            tg->sub_gen = ~0ull;
        }
        tg->sub_w = tw;
        tg->sub_h = th;
    }
    if (tg->sub_gen != tg->gen) {
        if (!try_hoist_before_pass(tg, 0)) end_rendering();  // copies can't happen inside a render pass; the draw starts a new one
        else if (D.pass_pend) memory_barrier();
        if (tg->fresh) { image_barrier(tg->img, tg->depth); tg->fresh = 0; }
        if (tg->sub_fresh) { image_barrier(tg->sub_img, tg->depth); tg->sub_fresh = 0; }
        VkImageAspectFlags asp = tg->depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
        VkImageCopy rg = {{asp, 0, 0, 1}, {0, 0, 0}, {asp, 0, 0, 1}, {0, 0, 0}, {tw, th, 1}};
        gp_copy(6);
        vkCmdCopyImage(D.cb, tg->img, VK_IMAGE_LAYOUT_GENERAL, tg->sub_img, VK_IMAGE_LAYOUT_GENERAL, 1, &rg);
        gp_mark(0);
        memory_barrier();
        tg->sub_gen = tg->gen;
        D.region_copies++;
    }
    return tg->sub_view;
}

static VkFormat tex_format(u32 dfmt, u32 nfmt, u32* bpe, u32* blk);

// The target a 2D texture reads. The game uses the same memory for a full-size and a half-size target within a frame,
// so the newest one can have another size and row length than the texture: then it is the one with the texture's own.
// (Taking the newest showed the upper left quarter of a full-size picture, enlarged, in the near blur.)
static Target* sampled_target(u64 base, const u32 t[8]) {
    Target* newest = find_target(base);
    u32 pitch = ((t[4] >> 13) & 0x3fff) + 1, w = (t[2] & 0x3fff) + 1, h = ((t[2] >> 14) & 0x3fff) + 1;
    if (!newest || target_newest_fits(newest->kw, newest->w, newest->h, pitch, w, h, res_raised())) return newest;
    Target* own = NULL;
    for (int i = tg_at(base, 0); i >= 0; i = tg_at(base, i + 1)) {
        Target* c = &D.tg[i];
        if (target_own(c->kw, c->w, c->h, pitch, w, h) && !c->fresh && (!own || c->stamp > own->stamp)) own = c;
    }
    if (!own) return newest;
    static int said;
    if (said < 10) {
        said++;
        d1_log("[target] texture %ux%u at 0x%010lx reads the target of its own size, not the newer %ux%u one", w, h, base, newest->w, newest->h);
    }
    return own;
}

// The SDK's image-copy compute shader (image_load from one texture, image_store into another):
// done as a GPU copy from the source render target into a target at the destination's address,
// which later draws sample like any other target. Returns 0 when the copy was recorded.
int d1_draw_copy_rect(const u32 src[8], const u32 dst[8], u32 sx, u32 sy, u32 dx, u32 dy, u32 w, u32 h) {
    if (d1_split) d1_split_drain(DRAIN_COPY);
    if (!D.ok || !w || !h) return -1;
    pthread_mutex_lock(&D.m);
    int rc = -1;
    begin_batch();
    // the GPU uses 40-bit addresses: the T#'s top base-address bits can carry flags (0x40.. seen)
    u64 sa = (((u64)src[0] | (u64)(src[1] & 0xff) << 32) << 8) & ((1ull << 40) - 1);
    u64 da = (((u64)dst[0] | (u64)(dst[1] & 0xff) << 32) << 8) & ((1ull << 40) - 1);
    Target* st = sampled_target(sa, src);
    u32 bpe, blk;
    VkFormat df = tex_format((dst[1] >> 20) & 0x3f, (dst[1] >> 26) & 0xf, &bpe, &blk);
    u32 dw = (dst[2] & 0x3fff) + 1, dh = ((dst[2] >> 14) & 0x3fff) + 1;
    static int shown;
    if (shown < 6) {
        shown++;
        d1_log("[compute] copy %ux%u from 0x%010lx (%u,%u)%s to 0x%010lx %ux%u (%u,%u), format %d",
               w, h, sa, sx, sy, st ? (st->depth ? " [depth target]" : "") : " [no render target there]", da, dw, dh, dx, dy, (int)df);
    }
    if (st && !st->depth && df && blk == 1 && fmt_bytes(st->fmt) == bpe && sx + w <= st->w && sy + h <= st->h && dx + w <= dw && dy + h <= dh) {
        Target* dt = get_target(da, dw, dh, df, 0, 1, dw, dh);
        if (dt && dt != st) {
            end_rendering();
            if (st->fresh) { image_barrier(st->img, 0); st->fresh = 0; }
            if (dt->fresh) { image_barrier(dt->img, 0); dt->fresh = 0; }
            memory_barrier();
            VkImageCopy rg = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {(int32_t)sx, (int32_t)sy, 0},
                              {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {(int32_t)dx, (int32_t)dy, 0}, {w, h, 1}};
            gp_copy(7);
            vkCmdCopyImage(D.cb, st->img, VK_IMAGE_LAYOUT_GENERAL, dt->img, VK_IMAGE_LAYOUT_GENERAL, 1, &rg);
            gp_mark(0);
            memory_barrier();
            dt->swap = dt->fmt == st->fmt ? st->swap : 0;  // the copy keeps the source's channel order
            D.wctr++;
            dt->gen++;
            dt->wstamp = D.wctr;
            D.cs_copies++;
            rc = 0;
        }
    }
    pthread_mutex_unlock(&D.m);
    return rc;
}

void d1_draw_lock(void) { pthread_mutex_lock(&D.m); }
void d1_draw_unlock(void) { pthread_mutex_unlock(&D.m); }

static void pipe_bg_note_frame_draws(u64 cur_d);
// call with the draw lock held
int d1_draw_display_image(u64 addr, VkImage* img, VkImageView* view, u32* w, u32* h) {
    if (!D.ok) return -1;
    pipe_bg_note_frame_draws(D.draws);
    static u64 bytes;
    if (D.tu_frame > D.tu_worst) { D.tu_worst = D.tu_frame; D.tu_worst_bytes = D.tex_upload_bytes - bytes; D.tu_worst_img = D.tu_img; }
    D.tu_frame = D.tu_img = 0;
    bytes = D.tex_upload_bytes;
    if (D.ts.spill_free) tex_stage_reap(&D.ts, now_ns(), STAGE_SPILL_IDLE_NS);
    Target* t = find_target(addr);
    if (t && !t->depth && !t->fresh) { *img = t->img; *view = t->layers > 1 ? VK_NULL_HANDLE : t->view; *w = t->w; *h = t->h; return 0; }
    return -1;
}

// ------------------------------------------------------------------------------------------
// rect lists: a geometry shader that turns each triangle (v0, v1, v2) into the rectangle
// v0, v1, v2, v1 + v2 - v0, for the position and every parameter the vertex shader exports
static uint32_t* rect_gs(u32 mask, size_t* nwords) {
    Spv m;
    spv_init(&m);
    SpvId t_void = spv_void(&m), t_f32 = spv_float(&m, 32), t_v4 = spv_vec(&m, t_f32, 4), t_u32 = spv_uint(&m, 32);
    (void)t_u32;
    SpvId t_arr3 = spv_array(&m, t_v4, 3);
    SpvId blk_in = spv_id(&m), blk_out = spv_id(&m);
    SPV_OP(&m.globals, SpvOpTypeStruct, blk_in, t_v4);
    SPV_OP(&m.globals, SpvOpTypeStruct, blk_out, t_v4);
    SPV_OP(&m.decos, SpvOpDecorate, blk_in, SpvDecorationBlock);
    SPV_OP(&m.decos, SpvOpDecorate, blk_out, SpvDecorationBlock);
    SPV_OP(&m.decos, SpvOpMemberDecorate, blk_in, 0, SpvDecorationBuiltIn, SpvBuiltInPosition);
    SPV_OP(&m.decos, SpvOpMemberDecorate, blk_out, 0, SpvDecorationBuiltIn, SpvBuiltInPosition);
    SpvId t_blk_in3 = spv_array(&m, blk_in, 3);
    uint32_t iface[80];
    int ni = 0;
    SpvId v_in = spv_id(&m), v_out = spv_id(&m);
    SPV_OP(&m.globals, SpvOpVariable, spv_ptr(&m, SpvStorageInput, t_blk_in3), v_in, SpvStorageInput);
    SPV_OP(&m.globals, SpvOpVariable, spv_ptr(&m, SpvStorageOutput, blk_out), v_out, SpvStorageOutput);
    iface[ni++] = v_in;
    iface[ni++] = v_out;
    SpvId a_in[32] = {0}, a_out[32] = {0};
    for (int l = 0; l < 32; l++) {
        if (!(mask & (1u << l))) continue;
        a_in[l] = spv_id(&m);
        a_out[l] = spv_id(&m);
        SPV_OP(&m.globals, SpvOpVariable, spv_ptr(&m, SpvStorageInput, t_arr3), a_in[l], SpvStorageInput);
        SPV_OP(&m.globals, SpvOpVariable, spv_ptr(&m, SpvStorageOutput, t_v4), a_out[l], SpvStorageOutput);
        SPV_OP(&m.decos, SpvOpDecorate, a_in[l], SpvDecorationLocation, l);
        SPV_OP(&m.decos, SpvOpDecorate, a_out[l], SpvDecorationLocation, l);
        iface[ni++] = a_in[l];
        iface[ni++] = a_out[l];
    }
    SpvId fn = spv_id(&m), lbl = spv_id(&m);
    SpvWords* f = &m.funcs;
    SPV_OP(f, SpvOpFunction, t_void, fn, 0, spv_func_type0(&m, t_void));
    SPV_OP(f, SpvOpLabel, lbl);
    SpvId c0 = spv_const_i32(&m, 0), ci[3] = {spv_const_i32(&m, 0), spv_const_i32(&m, 1), spv_const_i32(&m, 2)};
    SpvId pin = spv_ptr(&m, SpvStorageInput, t_v4), pout = spv_ptr(&m, SpvStorageOutput, t_v4);
    // load the three vertices of each value: index 32 = position
    SpvId raw[33][3];
    for (int l = 0; l <= 32; l++) {
        if (l < 32 && !a_in[l]) continue;
        for (int k = 0; k < 3; k++) {
            SpvId p = spv_id(&m), v = spv_id(&m);
            if (l == 32) SPV_OP(f, SpvOpAccessChain, pin, p, v_in, ci[k], c0);
            else SPV_OP(f, SpvOpAccessChain, pin, p, a_in[l], ci[k]);
            SPV_OP(f, SpvOpLoad, t_v4, v, p);
            raw[l][k] = v;
        }
    }
    // The right-angle corner is the vertex opposite the longest edge (screen x/y). The output
    // strip is corner, next, previous, then the fourth corner (next + previous - corner): the
    // original winding is kept, so culling treats both halves like the game's rectangle.
    SpvId t_bool = spv_bool(&m), t_v2 = spv_vec(&m, t_f32, 2), t_bv4 = spv_vec(&m, t_bool, 4);
    SpvId xy[3], len[3];  // len[k] = squared length of the edge opposite vertex k
    for (int k = 0; k < 3; k++) {
        xy[k] = spv_id(&m);
        SPV_OP(f, SpvOpVectorShuffle, t_v2, xy[k], raw[32][k], raw[32][k], 0, 1);
    }
    for (int k = 0; k < 3; k++) {
        SpvId d = spv_id(&m), q = spv_id(&m);
        SPV_OP(f, SpvOpFSub, t_v2, d, xy[(k + 1) % 3], xy[(k + 2) % 3]);
        SPV_OP(f, 148 /*OpDot*/, t_f32, q, d, d);
        len[k] = q;
    }
    SpvId g01 = spv_id(&m), g02 = spv_id(&m), g12 = spv_id(&m), is0 = spv_id(&m), n0 = spv_id(&m), is1 = spv_id(&m);
    SPV_OP(f, SpvOpFOrdGreaterThanEqual, t_bool, g01, len[0], len[1]);
    SPV_OP(f, SpvOpFOrdGreaterThanEqual, t_bool, g02, len[0], len[2]);
    SPV_OP(f, SpvOpLogicalAnd, t_bool, is0, g01, g02);
    SPV_OP(f, SpvOpFOrdGreaterThanEqual, t_bool, g12, len[1], len[2]);
    SPV_OP(f, SpvOpLogicalNot, t_bool, n0, is0);
    SPV_OP(f, SpvOpLogicalAnd, t_bool, is1, n0, g12);
    SpvId b0 = spv_id(&m), b1 = spv_id(&m);
    SPV_OP(f, SpvOpCompositeConstruct, t_bv4, b0, is0, is0, is0, is0);
    SPV_OP(f, SpvOpCompositeConstruct, t_bv4, b1, is1, is1, is1, is1);
    SpvId val[33][4];
    for (int l = 0; l <= 32; l++) {
        if (l < 32 && !a_in[l]) continue;
        // slot j of the strip takes vertex (corner + j) % 3 for j < 3
        for (int j = 0; j < 3; j++) {
            SpvId t12 = spv_id(&m), r = spv_id(&m);
            SPV_OP(f, SpvOpSelect, t_v4, t12, b1, raw[l][(1 + j) % 3], raw[l][(2 + j) % 3]);
            SPV_OP(f, SpvOpSelect, t_v4, r, b0, raw[l][j % 3], t12);
            val[l][j] = r;
        }
        SpvId sum = spv_id(&m), d = spv_id(&m);
        SPV_OP(f, SpvOpFAdd, t_v4, sum, val[l][1], val[l][2]);
        SPV_OP(f, SpvOpFSub, t_v4, d, sum, val[l][0]);
        val[l][3] = d;
    }
    for (int k = 0; k < 4; k++) {
        SpvId p = spv_id(&m);
        SPV_OP(f, SpvOpAccessChain, pout, p, v_out, c0);
        SPV_OP(f, SpvOpStore, p, val[32][k]);
        for (int l = 0; l < 32; l++)
            if (a_out[l]) SPV_OP(f, SpvOpStore, a_out[l], val[l][k]);
        spv_emit0(f, 218);  // OpEmitVertex
    }
    spv_emit0(f, 219);  // OpEndPrimitive
    spv_emit0(f, SpvOpReturn);
    spv_emit0(f, SpvOpFunctionEnd);
    SPV_OP(&m.caps, SpvOpCapability, SpvCapabilityShader);
    SPV_OP(&m.caps, SpvOpCapability, 2 /*Geometry*/);
    SPV_OP(&m.memmodel, SpvOpMemoryModel, 0, 1);
    uint32_t pre[2] = {3 /*Geometry*/, fn};
    spv_string_op(&m.entries, SpvOpEntryPoint, pre, 2, "main", iface, ni);
    SPV_OP(&m.modes, SpvOpExecutionMode, fn, 0 /*Invocations*/, 1);
    SPV_OP(&m.modes, SpvOpExecutionMode, fn, 22 /*InputTriangles*/);
    SPV_OP(&m.modes, SpvOpExecutionMode, fn, 29 /*OutputTriangleStrip*/);
    SPV_OP(&m.modes, SpvOpExecutionMode, fn, 26 /*OutputVertices*/, 4);
    uint32_t* words = spv_finish(&m, nwords);
    spv_free(&m);
    return words;
}

static VkShaderModule make_module(const uint32_t* code, size_t words) {
    VkShaderModuleCreateInfo ci = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, NULL, 0, words * 4, code};
    VkShaderModule mod = VK_NULL_HANDLE;
    if (vkCreateShaderModule(D.dev, &ci, NULL, &mod)) return VK_NULL_HANDLE;
    return mod;
}

static u64 hash_bytes(const void* data, size_t n) {
    u64 h = 1469598103934665603ull;
    const u8* p = (const u8*)data;
    // Eight bytes at a time: a new shader is tens of KB, on the thread that records the frame. Only picks a bucket.
    for (u64 v; n >= 8; p += 8, n -= 8) { memcpy(&v, p, 8); h = (h ^ v) * 1099511628211ull; h ^= h >> 32; }
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ull; }
    return h ^ (h >> 33);
}

// Deduplicate SPIR-V words to a single VkShaderModule handle across load-time precomp
// and draw-time shader translations so GPL stage-library keys match on first draw.
// Borrowed entries rely on ShaderEnt owning immutable words for the renderer lifetime;
// owned entries (take_ownership=1) retain their heap buffer on insert and free duplicates.
typedef struct DrawModule {
    const u32* code;
    size_t words;
    VkShaderModule module;
    u8 precomp_queued;  // bit 0: VS precomp queued, bit 1: PS precomp queued (g_mod_m)
    struct DrawModule* next;
} DrawModule;
static pthread_mutex_t g_mod_m = PTHREAD_MUTEX_INITIALIZER;
static VkShaderModule draw_module_ex(const u32* code, size_t words, int take_ownership,
                                     u8 precomp_bit, int* was_queued) {
    static DrawModule* buckets[16384];
    if (was_queued) *was_queued = 0;
    if (!code || !words) {
        if (take_ownership) free((void*)code);
        return VK_NULL_HANDLE;
    }
    size_t bytes = words * sizeof *code;
    u64 idx = hash_bytes(code, bytes) % (sizeof buckets / sizeof *buckets);
    pthread_mutex_lock(&g_mod_m);
    DrawModule** head = &buckets[idx];
    for (DrawModule* e = *head; e; e = e->next)
        if (e->words == words && !memcmp(e->code, code, bytes)) {
            if (was_queued) *was_queued = (e->precomp_queued & precomp_bit) != 0;
            if (precomp_bit) e->precomp_queued |= precomp_bit;
            VkShaderModule m = e->module;
            pthread_mutex_unlock(&g_mod_m);
            if (take_ownership) free((void*)code);
            return m;
        }
    VkShaderModule module = make_module(code, words);
    if (!module) {
        pthread_mutex_unlock(&g_mod_m);
        if (take_ownership) free((void*)code);
        return VK_NULL_HANDLE;
    }
    DrawModule* e = malloc(sizeof *e);
    if (e) {
        *e = (DrawModule){code, words, module, precomp_bit, *head};
        *head = e;
    } else if (take_ownership) {
        free((void*)code);
    }
    pthread_mutex_unlock(&g_mod_m);
    return module;
}
static VkShaderModule draw_module(const u32* code, size_t words) {
    return draw_module_ex(code, words, 0, 0, NULL);
}
__attribute__((unused)) static VkShaderModule draw_module_owned(u32* code, size_t words) {
    return draw_module_ex(code, words, 1, 0, NULL);
}

static VkShaderModule get_rect_gs(u32 mask) {
    for (int i = 0; i < D.ngs; i++)
        if (D.gs[i].mask == mask) return D.gs[i].m;
    if (D.ngs >= 64) return VK_NULL_HANDLE;
    size_t n;
    uint32_t* w = rect_gs(mask, &n);
    VkShaderModule mod = make_module(w, n);
    free(w);
    D.gs[D.ngs].mask = mask;
    D.gs[D.ngs].m = mod;
    D.ngs++;
    return mod;
}

#ifdef __APPLE__
#include "../mac/rect_vertex.h"
// Rect lists drawn as six vertices each, without the geometry shader Metal has not (D1_RECT_VERTEX=0, or the word "rects"
// in D1_OFF_FILE: with it). VK_NULL_HANDLE: this shader has no such version.
int d1_rect_turn = 1;
static u64 g_rects, g_rects_gs, g_fans, g_strips[2];  // strips without a restart index: drawn as they are, rewritten
static VkShaderModule rect_vertex_module(const ShaderEnt* e) {
    static int on = -1;
    if (on < 0) { const char* v = getenv("D1_RECT_VERTEX"); on = !v || strcmp(v, "0"); }
    if (!on || !d1_rect_turn) return VK_NULL_HANDLE;
    static struct RectVs { VkShaderModule from, to; } t[1024];  // by the module it is made from; those are never destroyed
    static int n;
    u32 i = (u32)((uintptr_t)e->module >> 4) * 2654435761u >> 22;
    while (t[i].from && t[i].from != (VkShaderModule)e->module) i = (i + 1) & 1023;
    if (t[i].from) return t[i].to;
    if (n >= 900) return VK_NULL_HANDLE;
    n++;
    size_t words = 0;
    u32* w = d1_rect_vertex(e->spirv, e->spirv_words, &words);
    t[i].from = (VkShaderModule)e->module;
    const char* dir = getenv("D1_RECT_DUMP");
    if (w && dir) {
        char path[600];
        snprintf(path, sizeof path, "%s/rect_%03d.spv", dir, n);
        FILE* o = fopen(path, "wb");
        if (o) { fwrite(w, 4, words, o); fclose(o); }
    }
    t[i].to = w ? draw_module_owned(w, words) : VK_NULL_HANDLE;
    if (!t[i].to) d1_log("[rect] vertex shader 0x%010lx: no version without a geometry shader", (unsigned long)e->addr);
    return t[i].to;
}
#endif

// ------------------------------------------------------------------------------------------
// pipelines
static const VkBlendFactor BLEND[21] = {
    VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_SRC_COLOR, VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR,
    VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_FACTOR_DST_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA,
    VK_BLEND_FACTOR_DST_COLOR, VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR, VK_BLEND_FACTOR_SRC_ALPHA_SATURATE, VK_BLEND_FACTOR_ONE,
    VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_CONSTANT_COLOR, VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR, VK_BLEND_FACTOR_SRC1_COLOR,
    VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR, VK_BLEND_FACTOR_SRC1_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA,
    VK_BLEND_FACTOR_CONSTANT_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA,
};
static const VkBlendOp BLEND_OP[5] = {VK_BLEND_OP_ADD, VK_BLEND_OP_SUBTRACT, VK_BLEND_OP_MIN, VK_BLEND_OP_MAX, VK_BLEND_OP_REVERSE_SUBTRACT};
#define PIPE_DUAL_SRC (1u << 31)  // in PipeKey.color_control: the pixel shader was translated with a second colour
#define PIPE_FB_COLOR (1u << 30)  // D1_FEEDBACK_LOOP: a draw samples a colour target it writes
#define PIPE_FB_DEPTH (1u << 29)  // or the depth/stencil buffer it writes
#define PIPE_DEPTH_CLAMP (1u << 28)  // see depth_clamp_bit()
// Without one, the SRC1 factors (15..18) read the first colour.
static VkBlendFactor bf(u32 v, int dual) {
    if (v >= 21) return VK_BLEND_FACTOR_ONE;
    return BLEND[!dual && v >= 15 && v <= 18 ? v - 13 : v];
}

static u32 key_hash(const PipeKey* k) {
    u64 h = 1469598103934665603ull;
    const u64* w = (const u64*)k;
    for (size_t i = 0; i < sizeof *k / 8; i++) { h ^= w[i]; h *= 1099511628211ull; h ^= h >> 29; }
    return (u32)(h ^ (h >> 32));
}
static struct PipeEnt* pipe_slot(const PipeKey* k, u32 h) {
    u32 m = D.pcap - 1;
    for (u32 i = h & m;; i = (i + 1) & m) {
        struct PipeEnt* e = &D.pt[i];
        if (!e->used || (e->h == h && !memcmp(&e->key, k, sizeof *k))) return e;
    }
}
static int pipe_grow(void) {
    u32 ncap = D.pcap ? D.pcap * 2 : 8192;
    struct PipeEnt* n = calloc(ncap, sizeof *n);
    if (!n) return 0;
    struct PipeEnt* old = D.pt;
    u32 ocap = D.pcap;
    D.pt = n; D.pcap = ncap;
    for (u32 i = 0; i < ocap; i++)
        if (old[i].used) *pipe_slot(&old[i].key, old[i].h) = old[i];
    free(old);
    return 1;
}

// PA_CL_CLIP_CNTL.ZCLIP_NEAR_DISABLE and ZCLIP_FAR_DISABLE: what lies before the near plane or behind the far one is
// drawn at that plane's depth, not cut off. The game sets both for its shadow maps (raster states 6 and 7 of build
// 56578), so that a caster between the sun and a cascade's near plane still throws its shadow. Never only one of them.
static u32 depth_clamp_bit(const u32* ctx) { return (ctx[0x204] >> 26 & 3) == 3 ? PIPE_DEPTH_CLAMP : 0; }

static u32 blend_state_word(u32 b, int dual) {
    if (!(b & (1u << 30))) return 0;
    u32 v = b & 0x40001fffu;
    if (b & (1u << 29)) v |= b & 0x3fff0000u;
    if (dual) v |= PIPE_DUAL_SRC;
    return v;
}

static void fill_blend_att(VkPipelineColorBlendAttachmentState* a, u32 b, u32 wmask, int dual) {
    memset(a, 0, sizeof *a);
    a->colorWriteMask = wmask & 0xfu;
    if (b & (1u << 30)) {
        a->blendEnable = 1;
        a->srcColorBlendFactor = bf(b & 0x1f, dual);
        a->colorBlendOp = BLEND_OP[((b >> 5) & 7) < 5 ? (b >> 5) & 7 : 0];
        a->dstColorBlendFactor = bf((b >> 8) & 0x1f, dual);
        if (b & (1u << 29)) {
            a->srcAlphaBlendFactor = bf((b >> 16) & 0x1f, dual);
            a->alphaBlendOp = BLEND_OP[((b >> 21) & 7) < 5 ? (b >> 21) & 7 : 0];
            a->dstAlphaBlendFactor = bf((b >> 24) & 0x1f, dual);
        } else {
            a->srcAlphaBlendFactor = a->srcColorBlendFactor;
            a->alphaBlendOp = a->colorBlendOp;
            a->dstAlphaBlendFactor = a->dstColorBlendFactor;
        }
        if (a->colorBlendOp == VK_BLEND_OP_MIN || a->colorBlendOp == VK_BLEND_OP_MAX)
            a->srcColorBlendFactor = a->dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        if (a->alphaBlendOp == VK_BLEND_OP_MIN || a->alphaBlendOp == VK_BLEND_OP_MAX)
            a->srcAlphaBlendFactor = a->dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    }
}

#ifdef VK_EXT_extended_dynamic_state3
static void fill_blend_eq(VkColorBlendEquationEXT* eq, u32 b) {
    if (b & (1u << 30)) {
        VkPipelineColorBlendAttachmentState a;
        fill_blend_att(&a, b, 0xfu, !!(b & PIPE_DUAL_SRC));
        eq->srcColorBlendFactor = a.srcColorBlendFactor;
        eq->dstColorBlendFactor = a.dstColorBlendFactor;
        eq->colorBlendOp = a.colorBlendOp;
        eq->srcAlphaBlendFactor = a.srcAlphaBlendFactor;
        eq->dstAlphaBlendFactor = a.dstAlphaBlendFactor;
        eq->alphaBlendOp = a.alphaBlendOp;
    } else {
        eq->srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
        eq->dstColorBlendFactor = VK_BLEND_FACTOR_ZERO;
        eq->colorBlendOp = VK_BLEND_OP_ADD;
        eq->srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        eq->dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        eq->alphaBlendOp = VK_BLEND_OP_ADD;
    }
}
#endif

static VkResult create_pipeline(const PipeKey* k, VkPipelineCreateFlags flags, VkPipeline* out) {
    VkPipelineShaderStageCreateInfo st[3];
    int ns = 0;
    st[ns++] = (VkPipelineShaderStageCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0, VK_SHADER_STAGE_VERTEX_BIT, k->vs, "main"};
    if (k->gs) st[ns++] = (VkPipelineShaderStageCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0, VK_SHADER_STAGE_GEOMETRY_BIT, k->gs, "main"};
    if (k->ps) st[ns++] = (VkPipelineShaderStageCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0, VK_SHADER_STAGE_FRAGMENT_BIT, k->ps, "main"};
    static const VkPrimitiveTopology classes[3] = {VK_PRIMITIVE_TOPOLOGY_POINT_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_LIST, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkPipelineVertexInputStateCreateInfo vis = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ias = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, NULL, 0, classes[k->topo_class]};
    VkPipelineViewportStateCreateInfo vps = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, NULL, 0, 1, NULL, 1, NULL};
    VkPipelineRasterizationStateCreateInfo rs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
                                                 .polygonMode = VK_POLYGON_MODE_FILL, .lineWidth = 1,
                                                 .depthClampEnable = !!(k->color_control & PIPE_DEPTH_CLAMP),
                                                 .depthBiasEnable = VK_TRUE};  // values are dynamic, 0 when the game has it off
    VkPipelineMultisampleStateCreateInfo ms = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
    VkPipelineDepthStencilStateCreateInfo ds = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendAttachmentState cba[8];
    u32 ncolor = 0;
    for (int i = 0; i < 8; i++)
        if (k->color[i]) ncolor = i + 1;
    u32 cc_mode = (k->color_control >> 4) & 7;
    int dual = !!(k->color_control & PIPE_DUAL_SRC);
    for (u32 i = 0; i < ncolor; i++) {
        if (D.eds3_ok) memset(&cba[i], 0, sizeof cba[i]);
        else fill_blend_att(&cba[i], k->blend[i], cc_mode == 0 ? 0u : (k->target_mask >> (i * 4)), dual);
    }
    VkPipelineColorBlendStateCreateInfo cbs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
                                               .attachmentCount = ncolor, .pAttachments = ncolor ? cba : NULL};
    VkDynamicState dyn[21] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_CULL_MODE, VK_DYNAMIC_STATE_FRONT_FACE,
                              VK_DYNAMIC_STATE_PRIMITIVE_TOPOLOGY, VK_DYNAMIC_STATE_PRIMITIVE_RESTART_ENABLE, VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE,
                              VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE, VK_DYNAMIC_STATE_DEPTH_COMPARE_OP, VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE,
                              VK_DYNAMIC_STATE_STENCIL_OP, VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK, VK_DYNAMIC_STATE_STENCIL_WRITE_MASK,
                              VK_DYNAMIC_STATE_STENCIL_REFERENCE, VK_DYNAMIC_STATE_DEPTH_BIAS, VK_DYNAMIC_STATE_BLEND_CONSTANTS};
    u32 ndyn = 16;
    if (d1vk_depth_bounds()) {
        dyn[ndyn++] = VK_DYNAMIC_STATE_DEPTH_BOUNDS_TEST_ENABLE;
        dyn[ndyn++] = VK_DYNAMIC_STATE_DEPTH_BOUNDS;
    }
#ifdef VK_EXT_extended_dynamic_state3
    if (D.eds3_ok) {
        dyn[ndyn++] = VK_DYNAMIC_STATE_COLOR_BLEND_ENABLE_EXT;
        dyn[ndyn++] = VK_DYNAMIC_STATE_COLOR_BLEND_EQUATION_EXT;
        dyn[ndyn++] = VK_DYNAMIC_STATE_COLOR_WRITE_MASK_EXT;
    }
#endif
    VkPipelineDynamicStateCreateInfo dys = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, NULL, 0, ndyn, dyn};
    VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, NULL, 0, ncolor, k->color, k->depth,
                                        k->depth == VK_FORMAT_D32_SFLOAT_S8_UINT ? k->depth : VK_FORMAT_UNDEFINED};
#ifdef VK_EXT_attachment_feedback_loop_layout
    // the layout stays GENERAL, which a feedback loop may use: no transition, no barrier, no pass end
    if (k->color_control & PIPE_FB_COLOR) flags |= VK_PIPELINE_CREATE_COLOR_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT;
    if (k->color_control & PIPE_FB_DEPTH) flags |= VK_PIPELINE_CREATE_DEPTH_STENCIL_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT;
#endif
    VkGraphicsPipelineCreateInfo gp = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .pNext = &ri, .stageCount = (u32)ns,
                                       .pStages = st, .pVertexInputState = &vis, .pInputAssemblyState = &ias, .pViewportState = &vps,
                                       .pRasterizationState = &rs, .pMultisampleState = &ms, .pDepthStencilState = &ds,
                                       .pColorBlendState = &cbs, .pDynamicState = &dys, .layout = D.pl, .flags = flags};
    *out = VK_NULL_HANDLE;
    VkResult r = vkCreateGraphicsPipelines(D.dev, D.pcache, 1, &gp, NULL, out);
    if (r && r != VK_PIPELINE_COMPILE_REQUIRED) {
        static int warned;
        if (__atomic_fetch_add(&warned, 1, __ATOMIC_RELAXED) < 8) d1_log("[draw] pipeline creation failed: %d", r);
    }
    if (r) *out = VK_NULL_HANDLE;
    return r;
}

// Pipelines the driver hasn't compiled before are built on worker threads: the draws that need
// one are skipped until it is ready (a frame or a few), instead of the whole game stopping while
// the driver compiles. Ones already in the pipeline cache are made at once. When GPL is active,
// stage libraries (vertex input, pre-rasterization, fragment shader, fragment output) are cached
// independently and fast-linked on demand, with optional background LTO upgrades.
// D1_SYNC_PIPELINES=1: build every pipeline right away (the old way).
// D1_PIPE_WAIT=1: the draw waits for the worker instead of being skipped (a hitch, no missing draws).
struct PipeJob {
    PipeKey key;
    VkPipeline p;
    VkPipeline libs[4];  // GPL: {vi, pre, fs, fo} for fast-link -> LTO upgrade
    _Atomic int done;
    u8 gpl_mode;         // 0 = monolithic, 1 = GPL stage build + fast-link, 2 = GPL async LTO upgrade, 3 = GPL stage precomp
    u8 lto_done;         // 1 if gpl_mode == 1 already returned a cached LTO pipeline
    struct PipeJob* next;
};
static u64 g_frame_prev_draws;
static _Atomic u64 g_frame_draws;
static _Atomic u64 g_last_urgent_ns;
static pthread_mutex_t g_pj_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_pj_c = PTHREAD_COND_INITIALIZER;
static pthread_cond_t g_bg_c = PTHREAD_COND_INITIALIZER;
static struct PipeJob *g_pj_head, *g_pj_tail;
static struct PipeJob *g_precomp_head, *g_precomp_tail;
static struct PipeJob *g_precomp_lo_head, *g_precomp_lo_tail;
static struct PipeJob *g_lto_head, *g_lto_tail;
static pthread_cond_t g_pj_done = PTHREAD_COND_INITIALIZER;
static int g_pj_queued, g_urgent_workers, g_bg_workers_max, g_bg_active, g_urgent_active;
static int g_precomp_on;  // D1_LOAD_PRECOMP; without it the workers are as many, and as eager, as before it
static void pipe_bg_note_frame_draws(u64 cur_d) {
    u64 fd = cur_d >= g_frame_prev_draws ? cur_d - g_frame_prev_draws : 0;
    g_frame_prev_draws = cur_d;
    u64 prev_fd = atomic_exchange_explicit(&g_frame_draws, fd, memory_order_relaxed);
    if (prev_fd >= 500 && fd < 500) {
        pthread_mutex_lock(&g_pj_m);
        if (g_precomp_head || g_precomp_lo_head || g_lto_head) pthread_cond_broadcast(&g_bg_c);
        pthread_mutex_unlock(&g_pj_m);
    }
}

#if defined(VK_EXT_graphics_pipeline_library) && defined(VK_KHR_pipeline_library)
enum { GPL_BUCKETS = 4096 };
typedef struct GplPreEnt {
    VkShaderModule vs, gs;
    int clamp;  // PIPE_DEPTH_CLAMP
    int building;
    VkPipeline lib;
    struct GplPreEnt* next;
} GplPreEnt;
typedef struct GplFsEnt {
    VkShaderModule ps;
    u8 ds_fb_bit;
    int building;
    VkPipeline lib;
    struct GplFsEnt* next;
} GplFsEnt;
typedef struct {
    VkFormat color[8];
    VkFormat depth;
    u32 blend[8];
    u32 target_mask;
    u32 color_control;
} GplFoKey;
typedef struct GplFoEnt {
    GplFoKey key;
    int building;
    VkPipeline lib;
    struct GplFoEnt* next;
} GplFoEnt;
// Cached stage libraries are kept alive for the device lifetime because Vulkan requires every
// source library referenced by a linked pipeline to outlive that linked pipeline.
static struct {
    pthread_mutex_t m;
    pthread_cond_t c;
    VkPipeline vi[3];
    GplPreEnt* pre[GPL_BUCKETS];
    GplFsEnt* fs[GPL_BUCKETS];
    GplFoEnt* fo[GPL_BUCKETS];
} g_gpl = {.m = PTHREAD_MUTEX_INITIALIZER, .c = PTHREAD_COND_INITIALIZER};

static u64 gpl_hash(const void* data, size_t n) { return hash_bytes(data, n); }

static VkPipeline gpl_create_vi(u32 topo_class) {
    static const VkPrimitiveTopology classes[3] = {
        VK_PRIMITIVE_TOPOLOGY_POINT_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_LIST, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkPipelineVertexInputStateCreateInfo vis = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ias = {
        VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, NULL, 0, classes[topo_class < 3 ? topo_class : 2]};
    VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_PRIMITIVE_TOPOLOGY, VK_DYNAMIC_STATE_PRIMITIVE_RESTART_ENABLE};
    VkPipelineDynamicStateCreateInfo dys = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, NULL, 0, 2, dyn};
    VkGraphicsPipelineLibraryCreateInfoEXT lci = {
        VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_LIBRARY_CREATE_INFO_EXT, NULL,
        VK_GRAPHICS_PIPELINE_LIBRARY_VERTEX_INPUT_INTERFACE_BIT_EXT};
    VkGraphicsPipelineCreateInfo gp = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .pNext = &lci,
        .flags = VK_PIPELINE_CREATE_LIBRARY_BIT_KHR | VK_PIPELINE_CREATE_RETAIN_LINK_TIME_OPTIMIZATION_INFO_BIT_EXT,
        .pVertexInputState = &vis,
        .pInputAssemblyState = &ias,
        .pDynamicState = &dys,
    };
    VkPipeline lib = VK_NULL_HANDLE;
    VkResult r = vkCreateGraphicsPipelines(D.dev, D.pcache, 1, &gp, NULL, &lib);
    return r == VK_SUCCESS ? lib : VK_NULL_HANDLE;
}

static VkPipeline gpl_create_pre(VkShaderModule vs, VkShaderModule gs, int clamp, VkPipelineCreateFlags extra) {
    VkPipelineShaderStageCreateInfo st[2];
    u32 ns = 0;
    st[ns++] = (VkPipelineShaderStageCreateInfo){
        VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main"};
    if (gs)
        st[ns++] = (VkPipelineShaderStageCreateInfo){
            VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0, VK_SHADER_STAGE_GEOMETRY_BIT, gs, "main"};
    VkPipelineViewportStateCreateInfo vps = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, NULL, 0, 1, NULL, 1, NULL};
    VkPipelineRasterizationStateCreateInfo rs = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .lineWidth = 1,
        .depthClampEnable = clamp ? VK_TRUE : VK_FALSE,
        .depthBiasEnable = VK_TRUE};
    VkDynamicState dyn[5] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_CULL_MODE,
                             VK_DYNAMIC_STATE_FRONT_FACE, VK_DYNAMIC_STATE_DEPTH_BIAS};
    VkPipelineDynamicStateCreateInfo dys = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, NULL, 0, 5, dyn};
    VkGraphicsPipelineLibraryCreateInfoEXT lci = {
        VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_LIBRARY_CREATE_INFO_EXT, NULL,
        VK_GRAPHICS_PIPELINE_LIBRARY_PRE_RASTERIZATION_SHADERS_BIT_EXT};
    VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, &lci};
    VkGraphicsPipelineCreateInfo gp = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .pNext = &ri,
        .flags = VK_PIPELINE_CREATE_LIBRARY_BIT_KHR | VK_PIPELINE_CREATE_RETAIN_LINK_TIME_OPTIMIZATION_INFO_BIT_EXT | extra,
        .stageCount = ns,
        .pStages = st,
        .pViewportState = &vps,
        .pRasterizationState = &rs,
        .pDynamicState = &dys,
        .layout = D.pl,
    };
    VkPipeline lib = VK_NULL_HANDLE;
    VkResult r = vkCreateGraphicsPipelines(D.dev, D.pcache, 1, &gp, NULL, &lib);
    return r == VK_SUCCESS ? lib : VK_NULL_HANDLE;
}

static VkPipeline gpl_create_fs(VkShaderModule ps, u8 ds_fb_bit, VkPipelineCreateFlags extra) {
    VkPipelineShaderStageCreateInfo st = {
        VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0, VK_SHADER_STAGE_FRAGMENT_BIT, ps, "main"};
    VkPipelineMultisampleStateCreateInfo ms = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
    VkPipelineDepthStencilStateCreateInfo ds = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkDynamicState dyn[10] = {VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE, VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE,
                              VK_DYNAMIC_STATE_DEPTH_COMPARE_OP, VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE,
                              VK_DYNAMIC_STATE_STENCIL_OP, VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK,
                              VK_DYNAMIC_STATE_STENCIL_WRITE_MASK, VK_DYNAMIC_STATE_STENCIL_REFERENCE,
                              VK_DYNAMIC_STATE_DEPTH_BOUNDS_TEST_ENABLE, VK_DYNAMIC_STATE_DEPTH_BOUNDS};
    u32 ndyn = d1vk_depth_bounds() ? 10 : 8;
    VkPipelineDynamicStateCreateInfo dys = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, NULL, 0, ndyn, dyn};
    VkGraphicsPipelineLibraryCreateInfoEXT lci = {
        VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_LIBRARY_CREATE_INFO_EXT, NULL,
        VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_SHADER_BIT_EXT};
    VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, &lci};
    VkPipelineCreateFlags flags =
        VK_PIPELINE_CREATE_LIBRARY_BIT_KHR | VK_PIPELINE_CREATE_RETAIN_LINK_TIME_OPTIMIZATION_INFO_BIT_EXT | extra;
#ifdef VK_EXT_attachment_feedback_loop_layout
    if (D.fb && ds_fb_bit) flags |= VK_PIPELINE_CREATE_DEPTH_STENCIL_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT;
#else
    (void)ds_fb_bit;
#endif
    VkGraphicsPipelineCreateInfo gp = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .pNext = &ri,
        .flags = flags,
        .stageCount = ps ? 1u : 0u,
        .pStages = ps ? &st : NULL,
        .pMultisampleState = &ms,
        .pDepthStencilState = &ds,
        .pDynamicState = &dys,
        .layout = D.pl,
    };
    VkPipeline lib = VK_NULL_HANDLE;
    VkResult r = vkCreateGraphicsPipelines(D.dev, D.pcache, 1, &gp, NULL, &lib);
    return r == VK_SUCCESS ? lib : VK_NULL_HANDLE;
}

static VkPipeline gpl_create_fo(const GplFoKey* fk) {
    VkPipelineMultisampleStateCreateInfo ms = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
    VkPipelineColorBlendAttachmentState cba[8];
    u32 ncolor = 0;
    for (int i = 0; i < 8; i++)
        if (fk->color[i]) ncolor = i + 1;
    u32 cc_mode = (fk->color_control >> 4) & 7;
    int dual = !!(fk->color_control & PIPE_DUAL_SRC);
    for (u32 i = 0; i < ncolor; i++) {
        if (D.eds3_ok) memset(&cba[i], 0, sizeof cba[i]);
        else fill_blend_att(&cba[i], fk->blend[i], cc_mode == 0 ? 0u : (fk->target_mask >> (i * 4)), dual);
    }
    VkPipelineColorBlendStateCreateInfo cbs = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = ncolor,
        .pAttachments = ncolor ? cba : NULL};
    VkDynamicState dyn[4] = {VK_DYNAMIC_STATE_BLEND_CONSTANTS};
    u32 ndyn = 1;
#ifdef VK_EXT_extended_dynamic_state3
    if (D.eds3_ok) {
        dyn[ndyn++] = VK_DYNAMIC_STATE_COLOR_BLEND_ENABLE_EXT;
        dyn[ndyn++] = VK_DYNAMIC_STATE_COLOR_BLEND_EQUATION_EXT;
        dyn[ndyn++] = VK_DYNAMIC_STATE_COLOR_WRITE_MASK_EXT;
    }
#endif
    VkPipelineDynamicStateCreateInfo dys = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, NULL, 0, ndyn, dyn};
    VkGraphicsPipelineLibraryCreateInfoEXT lci = {
        VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_LIBRARY_CREATE_INFO_EXT, NULL,
        VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_OUTPUT_INTERFACE_BIT_EXT};
    VkPipelineRenderingCreateInfo ri = {
        VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, &lci, 0, ncolor, fk->color, fk->depth,
        fk->depth == VK_FORMAT_D32_SFLOAT_S8_UINT ? fk->depth : VK_FORMAT_UNDEFINED};
    VkPipelineCreateFlags flags =
        VK_PIPELINE_CREATE_LIBRARY_BIT_KHR | VK_PIPELINE_CREATE_RETAIN_LINK_TIME_OPTIMIZATION_INFO_BIT_EXT;
#ifdef VK_EXT_attachment_feedback_loop_layout
    if (D.fb) {
        if (fk->color_control & PIPE_FB_COLOR) flags |= VK_PIPELINE_CREATE_COLOR_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT;
        if (fk->color_control & PIPE_FB_DEPTH) flags |= VK_PIPELINE_CREATE_DEPTH_STENCIL_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT;
    }
#endif
    VkGraphicsPipelineCreateInfo gp = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .pNext = &ri,
        .flags = flags,
        .pMultisampleState = &ms,
        .pColorBlendState = &cbs,
        .pDynamicState = &dys,
    };
    VkPipeline lib = VK_NULL_HANDLE;
    VkResult r = vkCreateGraphicsPipelines(D.dev, D.pcache, 1, &gp, NULL, &lib);
    return r == VK_SUCCESS ? lib : VK_NULL_HANDLE;
}

static VkPipeline gpl_get_vi(u32 topo_class) {
    u32 tc = topo_class < 3 ? topo_class : 2;
    pthread_mutex_lock(&g_gpl.m);
    VkPipeline lib = g_gpl.vi[tc];
    if (!lib) {
        pthread_mutex_unlock(&g_gpl.m);
        VkPipeline built = gpl_create_vi(tc);
        pthread_mutex_lock(&g_gpl.m);
        if (!g_gpl.vi[tc]) g_gpl.vi[tc] = built;
        else if (built && vkDestroyPipeline) vkDestroyPipeline(D.dev, built, NULL);
        lib = g_gpl.vi[tc];
    }
    pthread_mutex_unlock(&g_gpl.m);
    return lib;
}

// mode: 0 = build or wait, 1 = cache-probe only (no compile/wait), 2 = build or return NULL if another worker is building
static VkPipeline gpl_get_pre(VkShaderModule vs, VkShaderModule gs, int clamp, int mode) {
    u64 kvals[3] = {(uintptr_t)vs, (uintptr_t)gs, (u64)clamp};
    u32 b = (u32)(gpl_hash(kvals, sizeof kvals) & (GPL_BUCKETS - 1));
    pthread_mutex_lock(&g_gpl.m);
    for (;;) {
        GplPreEnt* e = g_gpl.pre[b];
        while (e && (e->vs != vs || e->gs != gs || e->clamp != clamp)) e = e->next;
        if (e) {
            if (!e->building) {
                VkPipeline lib = e->lib;
                pthread_mutex_unlock(&g_gpl.m);
                return lib;
            }
            if (mode != 0) {
                pthread_mutex_unlock(&g_gpl.m);
                return VK_NULL_HANDLE;
            }
            pthread_cond_wait(&g_gpl.c, &g_gpl.m);
            continue;
        }
        if (mode == 1) {
            pthread_mutex_unlock(&g_gpl.m);
            if (!d1vk_cache_control()) return VK_NULL_HANDLE;
            VkPipeline built = gpl_create_pre(vs, gs, clamp, VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT);
            if (!built) return VK_NULL_HANDLE;
            pthread_mutex_lock(&g_gpl.m);
            GplPreEnt* cur = g_gpl.pre[b];
            while (cur && (cur->vs != vs || cur->gs != gs || cur->clamp != clamp)) cur = cur->next;
            if (cur) {
                VkPipeline lib = !cur->building ? cur->lib : VK_NULL_HANDLE;
                pthread_mutex_unlock(&g_gpl.m);
                if (vkDestroyPipeline) vkDestroyPipeline(D.dev, built, NULL);
                return lib;
            }
            cur = calloc(1, sizeof *cur);
            if (!cur) {
                pthread_mutex_unlock(&g_gpl.m);
                if (vkDestroyPipeline) vkDestroyPipeline(D.dev, built, NULL);
                return VK_NULL_HANDLE;
            }
            *cur = (GplPreEnt){.vs = vs, .gs = gs, .clamp = clamp, .lib = built, .next = g_gpl.pre[b]};
            g_gpl.pre[b] = cur;
            atomic_fetch_add_explicit(&D.gpl_pre_libs, 1, memory_order_relaxed);
            pthread_mutex_unlock(&g_gpl.m);
            return built;
        }
        e = calloc(1, sizeof *e);
        if (!e) {
            pthread_mutex_unlock(&g_gpl.m);
            return VK_NULL_HANDLE;
        }
        *e = (GplPreEnt){.vs = vs, .gs = gs, .clamp = clamp, .building = 1, .next = g_gpl.pre[b]};
        g_gpl.pre[b] = e;
        pthread_mutex_unlock(&g_gpl.m);
        VkPipeline built = gpl_create_pre(vs, gs, clamp, 0);
        pthread_mutex_lock(&g_gpl.m);
        if (built) {
            e->lib = built;
            e->building = 0;
            atomic_fetch_add_explicit(&D.gpl_pre_libs, 1, memory_order_relaxed);
        } else {
            GplPreEnt** pp = &g_gpl.pre[b];
            while (*pp && *pp != e) pp = &(*pp)->next;
            if (*pp == e) *pp = e->next;
            free(e);
        }
        pthread_cond_broadcast(&g_gpl.c);
        pthread_mutex_unlock(&g_gpl.m);
        return built;
    }
}

static VkPipeline gpl_get_fs(VkShaderModule ps, u8 ds_fb_bit, int probe_only) {
    u64 kvals[2] = {(uintptr_t)ps, ds_fb_bit};
    u32 b = (u32)(gpl_hash(kvals, sizeof kvals) & (GPL_BUCKETS - 1));
    pthread_mutex_lock(&g_gpl.m);
    for (;;) {
        GplFsEnt* e = g_gpl.fs[b];
        while (e && (e->ps != ps || e->ds_fb_bit != ds_fb_bit)) e = e->next;
        if (e) {
            if (!e->building) {
                VkPipeline lib = e->lib;
                pthread_mutex_unlock(&g_gpl.m);
                return lib;
            }
            if (probe_only) {
                pthread_mutex_unlock(&g_gpl.m);
                return VK_NULL_HANDLE;
            }
            pthread_cond_wait(&g_gpl.c, &g_gpl.m);
            continue;
        }
        if (probe_only) {
            pthread_mutex_unlock(&g_gpl.m);
            if (!d1vk_cache_control()) return VK_NULL_HANDLE;
            VkPipeline built = gpl_create_fs(ps, ds_fb_bit, VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT);
            if (!built) return VK_NULL_HANDLE;
            pthread_mutex_lock(&g_gpl.m);
            GplFsEnt* cur = g_gpl.fs[b];
            while (cur && (cur->ps != ps || cur->ds_fb_bit != ds_fb_bit)) cur = cur->next;
            if (cur) {
                VkPipeline lib = !cur->building ? cur->lib : VK_NULL_HANDLE;
                pthread_mutex_unlock(&g_gpl.m);
                if (vkDestroyPipeline) vkDestroyPipeline(D.dev, built, NULL);
                return lib;
            }
            cur = calloc(1, sizeof *cur);
            if (!cur) {
                pthread_mutex_unlock(&g_gpl.m);
                if (vkDestroyPipeline) vkDestroyPipeline(D.dev, built, NULL);
                return VK_NULL_HANDLE;
            }
            *cur = (GplFsEnt){.ps = ps, .ds_fb_bit = ds_fb_bit, .lib = built, .next = g_gpl.fs[b]};
            g_gpl.fs[b] = cur;
            atomic_fetch_add_explicit(&D.gpl_fs_libs, 1, memory_order_relaxed);
            pthread_mutex_unlock(&g_gpl.m);
            return built;
        }
        e = calloc(1, sizeof *e);
        if (!e) {
            pthread_mutex_unlock(&g_gpl.m);
            return VK_NULL_HANDLE;
        }
        *e = (GplFsEnt){.ps = ps, .ds_fb_bit = ds_fb_bit, .building = 1, .next = g_gpl.fs[b]};
        g_gpl.fs[b] = e;
        pthread_mutex_unlock(&g_gpl.m);
        VkPipeline built = gpl_create_fs(ps, ds_fb_bit, 0);
        pthread_mutex_lock(&g_gpl.m);
        if (built) {
            e->lib = built;
            e->building = 0;
            atomic_fetch_add_explicit(&D.gpl_fs_libs, 1, memory_order_relaxed);
        } else {
            GplFsEnt** pp = &g_gpl.fs[b];
            while (*pp && *pp != e) pp = &(*pp)->next;
            if (*pp == e) *pp = e->next;
            free(e);
        }
        pthread_cond_broadcast(&g_gpl.c);
        pthread_mutex_unlock(&g_gpl.m);
        return built;
    }
}

static VkPipeline gpl_get_fo(const PipeKey* k) {
    GplFoKey fk;
    memset(&fk, 0, sizeof fk);
    memcpy(fk.color, k->color, sizeof fk.color);
    fk.depth = k->depth;
    if (D.eds3_ok) {
        fk.color_control = k->color_control & (PIPE_FB_COLOR | PIPE_FB_DEPTH);
    } else {
        memcpy(fk.blend, k->blend, sizeof fk.blend);
        fk.target_mask = k->target_mask;
        fk.color_control = k->color_control & ~PIPE_DEPTH_CLAMP;
    }
    u32 b = (u32)(gpl_hash(&fk, sizeof fk) & (GPL_BUCKETS - 1));
    pthread_mutex_lock(&g_gpl.m);
    for (;;) {
        GplFoEnt* e = g_gpl.fo[b];
        while (e && memcmp(&e->key, &fk, sizeof fk)) e = e->next;
        if (e) {
            if (!e->building) {
                VkPipeline lib = e->lib;
                pthread_mutex_unlock(&g_gpl.m);
                return lib;
            }
            pthread_cond_wait(&g_gpl.c, &g_gpl.m);
            continue;
        }
        e = calloc(1, sizeof *e);
        if (!e) {
            pthread_mutex_unlock(&g_gpl.m);
            return VK_NULL_HANDLE;
        }
        *e = (GplFoEnt){.key = fk, .building = 1, .next = g_gpl.fo[b]};
        g_gpl.fo[b] = e;
        pthread_mutex_unlock(&g_gpl.m);
        VkPipeline built = gpl_create_fo(&fk);
        pthread_mutex_lock(&g_gpl.m);
        if (built) {
            e->lib = built;
            e->building = 0;
            atomic_fetch_add_explicit(&D.gpl_fo_libs, 1, memory_order_relaxed);
        } else {
            GplFoEnt** pp = &g_gpl.fo[b];
            while (*pp && *pp != e) pp = &(*pp)->next;
            if (*pp == e) *pp = e->next;
            free(e);
        }
        pthread_cond_broadcast(&g_gpl.c);
        pthread_mutex_unlock(&g_gpl.m);
        return built;
    }
}

static int gpl_try_get_cached_libs(const PipeKey* k, VkPipeline libs[4]) {
    u8 ds_fb_bit = (u8)(D.fb && (k->color_control & PIPE_FB_DEPTH));
    int clamp = !!(k->color_control & PIPE_DEPTH_CLAMP);
    VkPipeline pre = gpl_get_pre((VkShaderModule)k->vs, (VkShaderModule)k->gs, clamp, 1);
    if (!pre) return 0;
    VkPipeline fs = gpl_get_fs((VkShaderModule)k->ps, ds_fb_bit, 1);
    if (!fs) return 0;
    VkPipeline vi = gpl_get_vi(k->topo_class);
    VkPipeline fo = gpl_get_fo(k);
    if (!vi || !fo) return 0;
    libs[0] = vi;
    libs[1] = pre;
    libs[2] = fs;
    libs[3] = fo;
    return 1;
}

static int gpl_ensure_libs(const PipeKey* k, VkPipeline libs[4]) {
    u8 ds_fb_bit = (u8)(D.fb && (k->color_control & PIPE_FB_DEPTH));
    VkPipeline vi = gpl_get_vi(k->topo_class);
    VkPipeline fo = gpl_get_fo(k);
    int clamp = !!(k->color_control & PIPE_DEPTH_CLAMP);
    // If another worker is already compiling pre_lib(vs), build fs_lib(ps) in parallel first.
    VkPipeline pre = gpl_get_pre((VkShaderModule)k->vs, (VkShaderModule)k->gs, clamp, 2);
    VkPipeline fs = gpl_get_fs((VkShaderModule)k->ps, ds_fb_bit, 0);
    if (!pre) pre = gpl_get_pre((VkShaderModule)k->vs, (VkShaderModule)k->gs, clamp, 0);
    if (!vi || !pre || !fs || !fo) return 0;
    libs[0] = vi;
    libs[1] = pre;
    libs[2] = fs;
    libs[3] = fo;
    return 1;
}

static VkResult gpl_link_pipeline(const VkPipeline libs[4], u32 color_control, VkPipelineCreateFlags flags, VkPipeline* out) {
    VkPipelineLibraryCreateInfoKHR lci = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LIBRARY_CREATE_INFO_KHR,
        .libraryCount = 4,
        .pLibraries = libs,
    };
#ifdef VK_EXT_attachment_feedback_loop_layout
    if (color_control & PIPE_FB_COLOR) flags |= VK_PIPELINE_CREATE_COLOR_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT;
    if (color_control & PIPE_FB_DEPTH) flags |= VK_PIPELINE_CREATE_DEPTH_STENCIL_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT;
#else
    (void)color_control;
#endif
    VkGraphicsPipelineCreateInfo gp = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .pNext = &lci,
        .flags = flags,
        .layout = D.pl,
    };
    *out = VK_NULL_HANDLE;
    VkResult r = vkCreateGraphicsPipelines(D.dev, D.pcache, 1, &gp, NULL, out);
    if (r && r != VK_PIPELINE_COMPILE_REQUIRED) {
        static int warned;
        if (__atomic_fetch_add(&warned, 1, __ATOMIC_RELAXED) < 8)
            d1_log("[draw] GPL pipeline link failed (flags=0x%x): %d", (unsigned)flags, r);
        *out = VK_NULL_HANDLE;
    }
    return r;
}
#endif

static int pipe_bg_limit_locked(int is_lto) {
    if (!g_precomp_on) return 1;
    if (g_pj_head || g_urgent_active > 0) return 0;
    u64 fdraws = atomic_load_explicit(&g_frame_draws, memory_order_relaxed);
    // Loading/Orbit (< 500 draws/f): run all nice +10 background workers at full speed
    // so they never starve nice +5 d1 precomp translators or nice 0 urgent workers.
    // Active in-world gameplay (>= 500 draws/f): allow up to 3 nice +10 workers for
    // newly streamed bubble precomp while capping optional LTO upgrades to 1 worker.
    if (fdraws < 500) return g_bg_workers_max;
    if (!is_lto) return g_bg_workers_max < 3 ? g_bg_workers_max : 3;
    return 1;
}
static void pipe_finish_urgent(struct PipeJob* j, VkPipeline p) {
    j->p = p;
    pthread_mutex_lock(&g_pj_m);
    atomic_store_explicit(&j->done, 1, memory_order_release);
    pthread_cond_broadcast(&g_pj_done);
    if (g_urgent_active > 0) g_urgent_active--;
    atomic_store_explicit(&g_last_urgent_ns, now_ns(), memory_order_relaxed);
    if (!g_urgent_active && !g_pj_head &&
        (g_precomp_head || g_precomp_lo_head || g_lto_head))
        pthread_cond_broadcast(&g_bg_c);
    pthread_mutex_unlock(&g_pj_m);
}
static _Atomic u64 g_pw_n[2], g_pw_ns[2];  // the workers' pipelines: [0] compiled, [1] found in the saved cache
static void* pipe_worker(void* arg) {
    int wid = (int)(intptr_t)arg;
    int is_bg_worker = (wid >= g_urgent_workers);
    pthread_setname_np(pthread_self(), is_bg_worker ? "d1 pipe bg" : "d1 pipelines");
#ifdef __linux__
    if (is_bg_worker && g_precomp_on) setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
#endif
    for (;;) {
        pthread_mutex_lock(&g_pj_m);
        struct PipeJob* j = NULL;
        int is_bg = 0;
        for (;;) {
            if (g_pj_head) {
                j = g_pj_head;
                g_pj_head = j->next;
                if (!g_pj_head) g_pj_tail = NULL;
                g_pj_queued--;
                g_urgent_active++;
                break;
            }
            u64 wait_ns = 0;
            if (is_bg_worker) {
                u64 fdraws = atomic_load_explicit(&g_frame_draws, memory_order_relaxed);
                if ((g_precomp_head || g_precomp_lo_head) &&
                    g_bg_active < pipe_bg_limit_locked(0)) {
                    u64 now = now_ns();
                    u64 last_urg = atomic_load_explicit(&g_last_urgent_ns, memory_order_relaxed);
                    u64 quiet = (fdraws >= 500) ? 100000000ull : 0ull; // 100 ms quiet tail after active-gameplay miss
                    if (!quiet || !last_urg || now < last_urg || (now - last_urg) >= quiet) {
                        if (g_precomp_head) {
                            j = g_precomp_head;
                            g_precomp_head = j->next;
                            if (!g_precomp_head) g_precomp_tail = NULL;
                        } else {
                            j = g_precomp_lo_head;
                            g_precomp_lo_head = j->next;
                            if (!g_precomp_lo_head) g_precomp_lo_tail = NULL;
                        }
                        g_bg_active++;
                        is_bg = 1;
                        break;
                    }
                    wait_ns = quiet - (now - last_urg);
                }
                if (!g_precomp_head && !g_precomp_lo_head && g_lto_head &&
                    g_bg_active < pipe_bg_limit_locked(1)) {
                    u64 now = now_ns();
                    u64 last_urg = atomic_load_explicit(&g_last_urgent_ns, memory_order_relaxed);
                    u64 quiet = g_precomp_on ? 500000000ull : 0ull; // 500 ms quiet window after any live-draw miss
                    if (!last_urg || now < last_urg || (now - last_urg) >= quiet) {
                        j = g_lto_head;
                        g_lto_head = j->next;
                        if (!g_lto_head) g_lto_tail = NULL;
                        g_bg_active++;
                        is_bg = 1;
                        break;
                    }
                    wait_ns = quiet - (now - last_urg);
                }
            }
            if (!is_bg_worker) {
                pthread_cond_wait(&g_pj_c, &g_pj_m);
            } else if (wait_ns > 0) {
                struct timespec ts;
                clock_gettime(CLOCK_REALTIME, &ts);
                u64 nsec = (u64)ts.tv_nsec + wait_ns;
                ts.tv_sec += (time_t)(nsec / 1000000000ull);
                ts.tv_nsec = (long)(nsec % 1000000000ull);
                pthread_cond_timedwait(&g_bg_c, &g_pj_m, &ts);
            } else {
                pthread_cond_wait(&g_bg_c, &g_pj_m);
            }
        }
        pthread_mutex_unlock(&g_pj_m);
        VkPipeline p = VK_NULL_HANDLE;
        (void)is_bg;
#if defined(VK_EXT_graphics_pipeline_library) && defined(VK_KHR_pipeline_library)
        if (j->gpl_mode == 3) {
            if (j->key.vs) {
                if (gpl_get_pre((VkShaderModule)j->key.vs, VK_NULL_HANDLE, 0, 0))
                    atomic_fetch_add_explicit(&D.gpl_precomp_vs, 1, memory_order_relaxed);
            } else if (j->key.ps) {
                if (gpl_get_fs((VkShaderModule)j->key.ps, 0, 0))
                    atomic_fetch_add_explicit(&D.gpl_precomp_ps, 1, memory_order_relaxed);
            }
            free(j);
            if (is_bg) {
                pthread_mutex_lock(&g_pj_m);
                g_bg_active--;
                if (g_precomp_head || g_precomp_lo_head || g_lto_head) pthread_cond_signal(&g_bg_c);
                pthread_mutex_unlock(&g_pj_m);
            }
            continue;
        }
        if (j->gpl_mode == 2) {
            gpl_link_pipeline(j->libs, j->key.color_control,
                              VK_PIPELINE_CREATE_LINK_TIME_OPTIMIZATION_BIT_EXT, &p);
            j->p = p;
            atomic_store_explicit(&j->done, 1, memory_order_release);
            if (is_bg) {
                pthread_mutex_lock(&g_pj_m);
                g_bg_active--;
                if (g_precomp_head || g_precomp_lo_head || g_lto_head) pthread_cond_signal(&g_bg_c);
                pthread_mutex_unlock(&g_pj_m);
            }
            continue;
        }
        if (j->gpl_mode == 1) {
            if (gpl_ensure_libs(&j->key, j->libs)) {
                VkResult r = VK_PIPELINE_COMPILE_REQUIRED;
                if (d1vk_cache_control())
                    r = gpl_link_pipeline(j->libs, j->key.color_control,
                                          VK_PIPELINE_CREATE_LINK_TIME_OPTIMIZATION_BIT_EXT |
                                              VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT,
                                          &p);
                if (r == VK_SUCCESS && p) {
                    j->lto_done = 1;
                    atomic_fetch_add_explicit(&D.gpl_lto_hits, 1, memory_order_relaxed);
                } else {
                    u64 fl0 = now_ns();
                    r = gpl_link_pipeline(j->libs, j->key.color_control, 0, &p);
                    if (r == VK_SUCCESS && p) {
                        atomic_fetch_add_explicit(&D.gpl_fast_links, 1, memory_order_relaxed);
                        atomic_fetch_add_explicit(&D.gpl_fast_link_ns, now_ns() - fl0, memory_order_relaxed);
                    }
                }
            }
            if (!p) {
                atomic_fetch_add_explicit(&D.gpl_fallbacks, 1, memory_order_relaxed);
                j->lto_done = 1;
                create_pipeline(&j->key, 0, &p);
            }
            pipe_finish_urgent(j, p);
            continue;
        }
#endif
        u64 t0 = now_ns();
        int saved = d1vk_cache_control() && create_pipeline(&j->key, VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT, &p) == VK_SUCCESS && p;
        if (!saved) create_pipeline(&j->key, 0, &p);
        atomic_fetch_add_explicit(&g_pw_n[saved], 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&g_pw_ns[saved], now_ns() - t0, memory_order_relaxed);
        pipe_finish_urgent(j, p);
    }
    return NULL;
}
static pthread_once_t g_pipe_async_once = PTHREAD_ONCE_INIT;
static int g_pipe_async_on;
static void pipe_async_init(void) {
    if (getenv("D1_SYNC_PIPELINES") != NULL) {
        d1_log("[draw] D1_SYNC_PIPELINES: pipelines are built when first needed, on the GPU thread (old way)");
        g_pipe_async_on = 0;
        return;
    }
    long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
    int urg = (ncpu >= 4) ? 2 : 1;
    int bg = (int)ncpu - 2;
    if (bg < 1) bg = 1;
    if (bg > 6) bg = 6;
    g_precomp_on = d1_precomp_wanted();
    if (!g_precomp_on) {
        int all = ncpu >= 8 ? 4 : ncpu == 7 ? 3 : 2;
        urg = all >= 4 ? 2 : 1;
        bg = all - urg;
    }
    int n = urg + bg;
    g_urgent_workers = urg;
    g_bg_workers_max = bg;
    int started = 0;
    for (int i = 0; i < n; i++) {
        pthread_t th;
        if (pthread_create(&th, NULL, pipe_worker, (void*)(intptr_t)i) == 0) {
            pthread_detach(th);
            started++;
        }
    }
    g_pipe_async_on = started > 0;
    d1_log("[draw] new pipelines are built on %d worker threads (%d urgent-only, %d background)%s",
           started, g_urgent_workers, g_bg_workers_max,
           d1vk_cache_control() ? "; cached ones at once" : " (this driver can't tell cached ones apart: all go to the workers)");
}
static int pipe_async(void) {
    pthread_once(&g_pipe_async_once, pipe_async_init);
    return g_pipe_async_on;
}

int d1_draw_gpl_ready(void) {
#if defined(VK_EXT_graphics_pipeline_library) && defined(VK_KHR_pipeline_library)
    return __atomic_load_n(&D.ok, __ATOMIC_ACQUIRE) && D.gpl_ok;
#else
    return 0;
#endif
}

static void draw_precomp_spirv_impl(int stage, u32* spirv, size_t words, int low_prio) {
#if defined(VK_EXT_graphics_pipeline_library) && defined(VK_KHR_pipeline_library)
    if (!__atomic_load_n(&D.ok, __ATOMIC_ACQUIRE) || !D.gpl_ok || !spirv || !words ||
        (stage != GCN_STAGE_VS && stage != GCN_STAGE_PS)) {
        free(spirv);
        return;
    }
    int async = pipe_async();
    u8 pbit = async ? (u8)(stage == GCN_STAGE_VS ? 1u : 2u) : 0u;
    int already_queued = 0;
    VkShaderModule mod = draw_module_ex(spirv, words, 1, pbit, &already_queued);
    if (!mod || !async || already_queued) return;
    if (stage == GCN_STAGE_VS) {
        u64 kvals[2] = {(uintptr_t)mod, 0};
        u32 b = (u32)(gpl_hash(kvals, sizeof kvals) & (GPL_BUCKETS - 1));
        pthread_mutex_lock(&g_gpl.m);
        GplPreEnt* e = g_gpl.pre[b];
        while (e && (e->vs != mod || e->gs != VK_NULL_HANDLE)) e = e->next;
        int exists = (e != NULL);
        pthread_mutex_unlock(&g_gpl.m);
        if (exists) return;
    } else {
        u64 kvals[2] = {(uintptr_t)mod, 0};
        u32 b = (u32)(gpl_hash(kvals, sizeof kvals) & (GPL_BUCKETS - 1));
        pthread_mutex_lock(&g_gpl.m);
        GplFsEnt* e = g_gpl.fs[b];
        while (e && (e->ps != mod || e->ds_fb_bit != 0)) e = e->next;
        int exists = (e != NULL);
        pthread_mutex_unlock(&g_gpl.m);
        if (exists) return;
    }
    struct PipeJob* j = calloc(1, sizeof *j);
    if (!j) return;
    j->gpl_mode = 3;
    if (stage == GCN_STAGE_VS) j->key.vs = mod;
    else j->key.ps = mod;
    pthread_mutex_lock(&g_pj_m);
    // 2-tier LIFO: primary (first-seen) unique shader bytecodes compile before
    // secondary linkage/static-texture permutations, newest-loaded zone first.
    if (low_prio) {
        j->next = g_precomp_lo_head;
        g_precomp_lo_head = j;
        if (!g_precomp_lo_tail) g_precomp_lo_tail = j;
    } else {
        j->next = g_precomp_head;
        g_precomp_head = j;
        if (!g_precomp_tail) g_precomp_tail = j;
    }
    pthread_cond_signal(&g_bg_c);
    pthread_mutex_unlock(&g_pj_m);
#else
    (void)stage;
    (void)words;
    (void)low_prio;
    free(spirv);
#endif
}

void d1_draw_precomp_spirv(int stage, u32* spirv, size_t words) {
    draw_precomp_spirv_impl(stage, spirv, words, 0);
}

void d1_draw_precomp_spirv_lo(int stage, u32* spirv, size_t words) {
    draw_precomp_spirv_impl(stage, spirv, words, 1);
}
static int g_pipe_pending;  // set by get_pipeline when the pipeline is still being built
// 1 once the job is finished; 0 at once when draws are not to wait for it
static int pipe_wait(const struct PipeJob* j) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("D1_PIPE_WAIT"); on = e && *e == '1'; }
    if (!on) return 0;
    pthread_mutex_lock(&g_pj_m);
    while (!atomic_load_explicit(&j->done, memory_order_acquire)) pthread_cond_wait(&g_pj_done, &g_pj_m);
    pthread_mutex_unlock(&g_pj_m);
    return 1;
}
static PipeKey g_pipe_last_k;
static VkPipeline g_pipe_last_p;
static void gpl_queue_lto(struct PipeEnt* slot, const PipeKey* k, const VkPipeline libs[4]) {
#if defined(VK_EXT_graphics_pipeline_library) && defined(VK_KHR_pipeline_library)
    if (!slot || slot->lto_job || !D.gpl_ok) return;
    struct PipeJob* lj = calloc(1, sizeof *lj);
    if (!lj) return;
    lj->key = *k;
    memcpy(lj->libs, libs, sizeof lj->libs);
    lj->gpl_mode = 2;
    pthread_mutex_lock(&g_pj_m);
    if (g_lto_tail) g_lto_tail->next = lj;
    else g_lto_head = lj;
    g_lto_tail = lj;
    pthread_cond_signal(&g_bg_c);
    pthread_mutex_unlock(&g_pj_m);
    slot->lto_job = lj;
    atomic_fetch_add_explicit(&D.gpl_lto_queued, 1, memory_order_relaxed);
#else
    (void)slot; (void)k; (void)libs;
#endif
}
static void pipe_try_lto_upgrade(struct PipeEnt* slot) {
    struct PipeJob* lj = slot->lto_job;
    if (__builtin_expect(!lj, 1)) return;
    if (!atomic_load_explicit(&lj->done, memory_order_acquire)) return;
    VkPipeline lto_p = lj->p;
    slot->lto_job = NULL;
    free(lj);
    if (lto_p) {
        if (slot->p) {
            if (g_pipe_last_p == slot->p) g_pipe_last_p = VK_NULL_HANDLE;
            retire_pipe(slot->p);
        }
        slot->p = lto_p;
        atomic_fetch_add_explicit(&D.gpl_lto_upgrades, 1, memory_order_relaxed);
    }
}
static VkPipeline get_pipeline(const PipeKey* k) {
    g_pipe_pending = 0;
    if (g_pipe_last_p && !memcmp(&g_pipe_last_k, k, sizeof *k)) return g_pipe_last_p;
    if ((u32)(D.npipes + 1) * 2 > D.pcap && !pipe_grow()) return VK_NULL_HANDLE;
    u32 h = key_hash(k);
    struct PipeEnt* slot = pipe_slot(k, h);
    if (slot->used) {
        if (slot->job) {
            if (!atomic_load_explicit(&slot->job->done, memory_order_acquire) && !pipe_wait(slot->job)) {
                g_pipe_pending = 1;
                return VK_NULL_HANDLE;
            }
            struct PipeJob* j = slot->job;
            slot->p = j->p;
            int need_lto = (j->gpl_mode == 1 && !j->lto_done && slot->p != VK_NULL_HANDLE);
            VkPipeline libs[4] = {0};
            if (need_lto) memcpy(libs, j->libs, sizeof libs);
            free(j);
            slot->job = NULL;
            if (need_lto) gpl_queue_lto(slot, k, libs);
        }
        pipe_try_lto_upgrade(slot);
        if (!slot->lto_job) { g_pipe_last_k = *k; g_pipe_last_p = slot->p; }
        return slot->p;
    }
    slot->key = *k; slot->h = h; slot->used = 1; slot->p = VK_NULL_HANDLE; slot->job = NULL; slot->lto_job = NULL;
    D.npipes++;
#if defined(VK_EXT_graphics_pipeline_library) && defined(VK_KHR_pipeline_library)
    if (D.gpl_ok && !g_cap_on) {
        VkPipeline libs[4];
        if (gpl_try_get_cached_libs(k, libs)) {
            if (d1vk_cache_control() &&
                gpl_link_pipeline(libs, k->color_control,
                                  VK_PIPELINE_CREATE_LINK_TIME_OPTIMIZATION_BIT_EXT |
                                      VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT,
                                  &slot->p) == VK_SUCCESS && slot->p) {
                atomic_fetch_add_explicit(&D.gpl_lto_hits, 1, memory_order_relaxed);
                D.pipe_cached++;
                g_pipe_last_k = *k; g_pipe_last_p = slot->p;
                return slot->p;
            }
            u64 fl0 = now_ns();
            if (gpl_link_pipeline(libs, k->color_control, 0, &slot->p) == VK_SUCCESS && slot->p) {
                atomic_fetch_add_explicit(&D.gpl_fast_links, 1, memory_order_relaxed);
                atomic_fetch_add_explicit(&D.gpl_fast_link_ns, now_ns() - fl0, memory_order_relaxed);
                if (pipe_async()) gpl_queue_lto(slot, k, libs);
                else { g_pipe_last_k = *k; g_pipe_last_p = slot->p; }
                return slot->p;
            }
            atomic_fetch_add_explicit(&D.gpl_fallbacks, 1, memory_order_relaxed);
        }
    }
#endif
    if (pipe_async()) {
        // On the Mac a pipeline found in the cache still goes through Metal's compiler, and asking waits for the cache's lock:
        // both belong to the workers, not to the thread that records the frame (D1_PIPE_PROBE=1 asks here, as elsewhere).
        static int probe = -1;
        if (probe < 0) {
            const char* e = getenv("D1_PIPE_PROBE");
#ifdef __APPLE__
            probe = e && *e == '1';
#else
            probe = !(e && *e == '0');
#endif
        }
        if (probe && d1vk_cache_control() && !(D.gpl_ok && !g_cap_on) &&
            create_pipeline(k, VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT, &slot->p) == VK_SUCCESS) {
            D.pipe_cached++;
            g_pipe_last_k = *k; g_pipe_last_p = slot->p;
            return slot->p;
        }
        struct PipeJob* j = calloc(1, sizeof *j);
        if (j) {
            j->key = *k;
            j->gpl_mode = (u8)(D.gpl_ok && !g_cap_on);
            pthread_mutex_lock(&g_pj_m);
            if (g_pj_tail) g_pj_tail->next = j; else g_pj_head = j;
            g_pj_tail = j;
            g_pj_queued++;
            atomic_store_explicit(&g_last_urgent_ns, now_ns(), memory_order_relaxed);
            pthread_cond_signal(&g_pj_c);
            pthread_cond_signal(&g_bg_c);
            pthread_mutex_unlock(&g_pj_m);
            slot->job = j;
            D.pipe_async++;
            if (pipe_wait(j)) return get_pipeline(k);  // takes the finished job
            g_pipe_pending = 1;
            return VK_NULL_HANDLE;
        }
    }
#if defined(VK_EXT_graphics_pipeline_library) && defined(VK_KHR_pipeline_library)
    if (D.gpl_ok && !g_cap_on) {
        VkPipeline libs[4];
        if (gpl_ensure_libs(k, libs)) {
            VkResult r = VK_PIPELINE_COMPILE_REQUIRED;
            if (d1vk_cache_control())
                r = gpl_link_pipeline(libs, k->color_control,
                                      VK_PIPELINE_CREATE_LINK_TIME_OPTIMIZATION_BIT_EXT |
                                          VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT,
                                      &slot->p);
            if (r == VK_SUCCESS && slot->p) {
                atomic_fetch_add_explicit(&D.gpl_lto_hits, 1, memory_order_relaxed);
            } else {
                u64 fl0 = now_ns();
                r = gpl_link_pipeline(libs, k->color_control, 0, &slot->p);
                if (r == VK_SUCCESS && slot->p) {
                    atomic_fetch_add_explicit(&D.gpl_fast_links, 1, memory_order_relaxed);
                    atomic_fetch_add_explicit(&D.gpl_fast_link_ns, now_ns() - fl0, memory_order_relaxed);
                }
            }
        }
        if (!slot->p) {
            atomic_fetch_add_explicit(&D.gpl_fallbacks, 1, memory_order_relaxed);
            create_pipeline(k, 0, &slot->p);
        }
    } else
#endif
    create_pipeline(k, 0, &slot->p);
    D.pipe_sync++;
    g_pipe_last_k = *k; g_pipe_last_p = slot->p;
    return slot->p;
}

// ------------------------------------------------------------------------------------------
// samplers and textures
static VkSampler get_sampler(const u32 s[4]) {
    static const VkSamplerAddressMode AM[8] = {VK_SAMPLER_ADDRESS_MODE_REPEAT, VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT,
                                               VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE,
                                               VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                               VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER};
    static const VkBorderColor BC[4] = {VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK, VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK,
                                        VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE,
                                        VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK};  // 3: a colour from a table, not read
    GcnSampler g = gcn_sampler(s);
    for (int i = 0; i < D.nsmp; i++)
        if (D.smp[i].key == g.key) return D.smp[i].s;
    if (D.nsmp >= MAX_SAMPLERS) {  // full: one with the same wrap modes, filters and border colour, whatever its LOD
        VkSampler like = D.smp[0].s;  // none: the default, which has no border
        for (int i = 0; i < MAX_SAMPLERS; i++)
            if (!((D.smp[i].key ^ g.key) & GCN_SAMPLER_SHAPE)) { like = D.smp[i].s; break; }
        if (D.nsmp < 2 * MAX_SAMPLERS) {  // the next draw with this key finds it above
            D.smp[D.nsmp].key = g.key;
            D.smp[D.nsmp++].s = like;
        }
        return like;
    }
    float aniso = g.aniso < D.max_aniso ? g.aniso : D.max_aniso;
    float bias = g.lod_bias > D.max_lod_bias ? D.max_lod_bias : g.lod_bias < -D.max_lod_bias ? -D.max_lod_bias : g.lod_bias;
    VkSamplerCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
                              .magFilter = g.mag_linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST,
                              .minFilter = g.min_linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST,
                              .mipmapMode = g.mip_linear ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST,
                              .addressModeU = AM[g.wrap[0]], .addressModeV = AM[g.wrap[1]], .addressModeW = AM[g.wrap[2]],
                              .mipLodBias = bias, .anisotropyEnable = aniso > 1, .maxAnisotropy = aniso,
                              .minLod = g.min_lod, .maxLod = g.max_lod, .borderColor = BC[g.border]};
    VkSampler smp = VK_NULL_HANDLE;
    vkCreateSampler(D.dev, &ci, NULL, &smp);
    D.smp[D.nsmp].key = g.key;
    D.smp[D.nsmp].s = smp;
    D.nsmp++;
    return smp;
}

// the view to bind for a texture: a render target at that address, else a placeholder
// A layered target read as a 3D texture: copy its layers into a 3D image when they changed.
static VkImageView target_volume_view(Target* tg, u32 depth) {
    if (depth > tg->layers) depth = tg->layers;
    if (tg->vol_img && tg->vol_depth != depth) {
        spare_put((Spare){.tg = tg, .kind = IMG_VOL, .w = tg->w, .h = tg->h, .d = tg->vol_depth, .fmt = tg->fmt, .fresh = tg->vol_fresh,
                          .gen = tg->vol_gen}, &tg->vol_img, &tg->vol_mem, &tg->vol_view);
        Spare c = {.tg = tg, .kind = IMG_VOL, .w = tg->w, .h = tg->h, .d = depth, .fmt = tg->fmt};
        if (spare_take(&c)) {
            tg->vol_img = c.img; tg->vol_mem = c.mem; tg->vol_view = c.view;
            tg->vol_fresh = c.fresh; tg->vol_gen = c.gen; tg->vol_depth = depth;
        }
    }
    if (!tg->vol_img) {
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_3D, tg->fmt, {tg->w, tg->h, depth}, 1, 1,
                                VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE};
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, VK_NULL_HANDLE, VK_IMAGE_VIEW_TYPE_3D, tg->fmt, {0},
                                    {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        if (image_make(IMG_VOL, &ii, vi, &tg->vol_img, &tg->vol_mem, &tg->vol_view)) return VK_NULL_HANDLE;
        tg->vol_fresh = 1;
        tg->vol_gen = ~0ull;
        tg->vol_depth = depth;
    }
    if (tg->vol_gen != tg->gen) {
        if (!try_hoist_before_pass(tg, 0)) end_rendering();
        else if (D.pass_pend) memory_barrier();
        if (tg->fresh) { image_barrier(tg->img, 0); tg->fresh = 0; }
        if (tg->vol_fresh) { image_barrier(tg->vol_img, 0); tg->vol_fresh = 0; }
        // 2D array layers -> 3D depth slices (allowed since Vulkan 1.1)
        VkImageCopy rg = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, depth}, {0, 0, 0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0},
                          {tg->w, tg->h, depth}};
        gp_copy(8);
        vkCmdCopyImage(D.cb, tg->img, VK_IMAGE_LAYOUT_GENERAL, tg->vol_img, VK_IMAGE_LAYOUT_GENERAL, 1, &rg);
        gp_mark(0);
        memory_barrier();
        tg->vol_gen = tg->gen;
    }
    return tg->vol_view;
}

// A target read as a 1D texture (or 1D array): its first row, copied into a 1D image when the
// target changed. Element x of a 1D view over a tiled target's memory is its pixel (x, 0).
static VkImageView target_row_view(Target* tg, const u32 t[8], int arr) {
    u32 bpe = 0, blk = 0;
    VkFormat f = tex_format((t[1] >> 20) & 0x3f, (t[1] >> 26) & 0xf, &bpe, &blk);
    if (!f || blk > 1 || tg->depth || bpe != fmt_bytes(tg->fmt)) return VK_NULL_HANDLE;
    u32 w = (t[2] & 0x3fff) + 1;
    if (w > tg->w) w = tg->w;
    if (tg->row_img && (tg->row_w != w || tg->row_fmt != f || tg->row_arr != arr)) {
        spare_put((Spare){.tg = tg, .kind = IMG_ROW, .arr = tg->row_arr, .w = tg->row_w, .h = 1, .d = 1, .fmt = tg->row_fmt, .fresh = tg->row_fresh,
                          .gen = tg->row_gen}, &tg->row_img, &tg->row_mem, &tg->row_view);
        Spare c = {.tg = tg, .kind = IMG_ROW, .arr = arr, .w = w, .h = 1, .d = 1, .fmt = f};
        if (spare_take(&c)) {
            tg->row_img = c.img; tg->row_mem = c.mem; tg->row_view = c.view;
            tg->row_fresh = c.fresh; tg->row_gen = c.gen; tg->row_w = w; tg->row_fmt = f; tg->row_arr = arr;
        }
    }
    if (!tg->row_img) {
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_1D, f, {w, 1, 1}, 1, 1,
                                VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE};
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, VK_NULL_HANDLE, arr ? VK_IMAGE_VIEW_TYPE_1D_ARRAY : VK_IMAGE_VIEW_TYPE_1D, f, {0},
                                    {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        if (image_make(IMG_ROW, &ii, vi, &tg->row_img, &tg->row_mem, &tg->row_view)) return VK_NULL_HANDLE;
        tg->row_fresh = 1;
        tg->row_gen = ~0ull;
        tg->row_w = w; tg->row_fmt = f; tg->row_arr = arr;
    }
    if (tg->row_gen != tg->gen) {
        if (!try_hoist_before_pass(tg, 0)) end_rendering();
        else if (D.pass_pend) memory_barrier();
        if (tg->fresh) { image_barrier(tg->img, 0); tg->fresh = 0; }
        if (tg->row_fresh) { image_barrier(tg->row_img, 0); tg->row_fresh = 0; }
        VkImageCopy rg = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {w, 1, 1}};
        gp_copy(9);
        vkCmdCopyImage(D.cb, tg->img, VK_IMAGE_LAYOUT_GENERAL, tg->row_img, VK_IMAGE_LAYOUT_GENERAL, 1, &rg);
        gp_mark(0);
        memory_barrier();
        tg->row_gen = tg->gen;
        D.tex_row_copies++;
    }
    return tg->row_view;
}

// Captures also record every texture the frame samples (its descriptor) and save a sample of
// their memory, to build texture upload (untiling, block-compressed formats) against real data.
#define MAX_CAP_TEX 4096
static struct { u32 t[8]; u32 uses, type; } g_ctex[MAX_CAP_TEX];
static int g_nctex;
static void note_texture(u32 type, const u32 t[8]) {
    u64 base = ((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8;
    for (int i = 0; i < g_nctex; i++)
        if (((u64)g_ctex[i].t[0] | (u64)(g_ctex[i].t[1] & 0xff) << 32) << 8 == base && g_ctex[i].t[2] == t[2]) { g_ctex[i].uses++; return; }
    if (g_nctex >= MAX_CAP_TEX) return;
    memcpy(g_ctex[g_nctex].t, t, 32);
    g_ctex[g_nctex].uses = 1;
    g_ctex[g_nctex].type = type;
    g_nctex++;
}
static u32 tex_elem_bytes(u32 dfmt, int* block) {
    *block = dfmt >= 35 && dfmt <= 41;
    switch (dfmt) {
    case 1: return 1; case 2: case 3: case 16: case 17: case 18: case 19: return 2;
    case 4: case 5: case 6: case 7: case 8: case 9: case 10: return 4;
    case 11: case 12: return 8; case 13: return 12; case 14: return 16;
    case 35: case 38: return 8; case 36: case 37: case 39: case 40: case 41: return 16;
    default: return 0;
    }
}
typedef struct { u32 t[8]; u32 uses; int rt; void* data; u64 len; } TexSave;
typedef struct { char dir[1100]; Dump* dumps; int ndump; TexSave* tex; int ntex; } SaveJob;

// under the draw lock: pick the textures to save and copy their memory (fast; writing is later)
static void collect_textures(SaveJob* job) {
    job->tex = calloc(g_nctex ? g_nctex : 1, sizeof *job->tex);
    if (!job->tex) { g_nctex = 0; return; }
    int per_combo[64][32] = {{0}};
    u64 total = 0;
    int all = getenv("D1_CAPTURE_ALL_TEX") && atoi(getenv("D1_CAPTURE_ALL_TEX"));  // every sampled texture, up to 1 GB
    for (int i = 0; i < g_nctex; i++) {
        TexSave* ts = &job->tex[job->ntex++];
        const u32* t = g_ctex[i].t;
        memcpy(ts->t, t, 32);
        ts->uses = g_ctex[i].uses;
        u64 base = ((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8;
        ts->rt = find_target(base) != NULL;
        u32 w = (t[2] & 0x3fff) + 1, h = ((t[2] >> 14) & 0x3fff) + 1, dfmt = (t[1] >> 20) & 0x3f;
        u32 tile = (t[3] >> 20) & 0x1f, type = t[3] >> 28, d = (t[4] & 0x1fff) + 1, pitch = ((t[4] >> 13) & 0x3fff) + 1;
        int block;
        u32 eb = tex_elem_bytes(dfmt, &block);
        u64 bytes = eb ? (block ? (u64)((pitch + 3) / 4) * ((h + 3) / 4) * eb : (u64)pitch * h * eb) : 0;
        if (type == 10 || type == 11 || type == 13) bytes *= (type == 11 ? 6 : d);
        u64 want = bytes * 2 + 65536;  // room for tile padding and the smaller levels
        if (want > (8u << 20)) want = 8u << 20;
        int small = dfmt == 10 && w <= 256 && h <= 256;  // icons: all of them
        if (bytes && (all || small || (w >= 64 && h >= 64) || (tile != 13 && w * h >= 256)) && !ts->rt && (all || small || per_combo[dfmt & 63][tile & 31] < 4) &&
            total + want < (all ? (1024ull << 20) : (150ull << 20)) &&
            d1_mem_valid && d1_mem_valid(base, want) && (ts->data = malloc(want))) {
            memcpy(ts->data, (const void*)base, want);
            ts->len = want;
            if (!small) per_combo[dfmt & 63][tile & 31]++;
            total += want;
        }
    }
    g_nctex = 0;
}

// on the writer thread
static void write_textures(SaveJob* job) {
    char path[1400];
    snprintf(path, sizeof path, "%s/textures", job->dir);
    mkdir(path, 0755);
    snprintf(path, sizeof path, "%s/textures/index.txt", job->dir);
    FILE* idx = fopen(path, "w");
    if (!idx) return;
    setvbuf(idx, NULL, _IOLBF, 0);
    fprintf(idx, "# every texture descriptor sampled in the frame. dfmt/nfmt = data/number format, tile = tiling index,\n"
                 "# type 9=2D 10=3D 11=cube 13=2D array; levels base..last; file = memory saved from its address (or -)\n"
                 "# address  WxHxD  pitch  dfmt nfmt tile type levels  uses  T#  file\n");
    int nsaved = 0;
    u64 total = 0;
    for (int i = 0; i < job->ntex; i++) {
        TexSave* ts = &job->tex[i];
        const u32* t = ts->t;
        u64 base = ((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8;
        u32 w = (t[2] & 0x3fff) + 1, h = ((t[2] >> 14) & 0x3fff) + 1, dfmt = (t[1] >> 20) & 0x3f, nfmt = (t[1] >> 26) & 0xf;
        u32 tile = (t[3] >> 20) & 0x1f, type = t[3] >> 28, base_l = (t[3] >> 12) & 0xf, last_l = (t[3] >> 16) & 0xf;
        u32 d = (t[4] & 0x1fff) + 1, pitch = ((t[4] >> 13) & 0x3fff) + 1;
        char fname[96] = "-";
        if (ts->data) {
            snprintf(fname, sizeof fname, "%03d_%010lx_f%u_n%u_t%u_%ux%u.bin", nsaved, base, dfmt, nfmt, tile, w, h);
            snprintf(path, sizeof path, "%s/textures/%s", job->dir, fname);
            FILE* f = fopen(path, "wb");
            if (f) { fwrite(ts->data, 1, ts->len, f); fclose(f); nsaved++; total += ts->len; }
            else strcpy(fname, "-");
            free(ts->data);
        }
        fprintf(idx, "0x%010lx  %ux%ux%u  %u  %u %u %u %u  %u..%u  %u  %08x %08x %08x %08x %08x %08x %08x %08x  %s%s\n", base, w, h, d, pitch,
                dfmt, nfmt, tile, type, base_l, last_l, ts->uses, t[0], t[1], t[2], t[3], t[4], t[5], t[6], t[7], fname,
                ts->rt ? "  (render target)" : "");
    }
    fclose(idx);
    d1_log("[capture] %d sampled textures listed, %d saved (%lu MB) in %s/textures", job->ntex, nsaved, total >> 20, job->dir);
}

static void* save_thread(void* arg) {
    SaveJob* job = arg;
    write_textures(job);  // first: they're what matters most if the game is closed early
    write_snapshots(job->dir, job->dumps, job->ndump);
    free(job->dumps);
    free(job->tex);
    free(job);
    return NULL;
}

// Called by the capture when the frame is complete. The game must not stall here (its watchdog
// ends the game after a few seconds), so this only waits for the GPU and copies what's needed;
// a background thread writes the files.
void d1_draw_capture_save(const char* dir) {
    if (!D.ok) return;
    pthread_mutex_lock(&D.m);
    flush_locked();
    SaveJob* job = calloc(1, sizeof *job);
    if (job) {
        snprintf(job->dir, sizeof job->dir, "%s", dir);
        job->dumps = malloc((g_ndump ? g_ndump : 1) * sizeof *job->dumps);
        if (job->dumps) { memcpy(job->dumps, g_dump, g_ndump * sizeof *g_dump); job->ndump = g_ndump; }
        collect_textures(job);
    }
    g_ndump = 0;
    g_dump_seq = 0;
    g_cap_on = 0;
    g_nctex = 0;
    pthread_mutex_unlock(&D.m);
    if (!job) return;
    pthread_t th;
    if (pthread_create(&th, NULL, save_thread, job)) save_thread(job);
    else pthread_detach(th);
}

// ------------------------------------------------------------------------------------------
// textures: read from game memory, untiled on the CPU, uploaded once and kept while the
// memory behind them stays the same.
//
// Layout (checked against textures from frame captures): tiling index 13 stores elements
// (pixels, or 4x4 blocks for BC formats) in 8x8 tiles, Morton order inside a tile, tiles in
// rows. Mipmapped textures are padded to powers of two, each level to whole tiles; levels
// follow each other, and a level holds all array slices (slice count padded to a power of two,
// so a cube's 6 faces take 8 slots). Index 8 is plain rows (linear).
#define TEX_HASH 16384
#define MAX_TEX 8192
typedef struct Tex {
    u32 key[7];  // T# words 0-5 and the resource type
    VkImage img;
    VkDeviceMemory mem;
    VkImageView view;
    u64 addr, size, sum, checked, used, bytes;
    u64 wr_tl;  // GPU batch (timeline value) that last wrote this memory
    u64 changed, film;  // when the CPU last changed it, and when it last did so twice in a row (a film's pictures)
    u64 use_batch, up_batch, use_draw;  // last batch sampled/uploaded and draw counter when sampled
    int next, live;
    struct Tex* peer;  // the next one showing the same image, in a ring; NULL: the image is its own. One of them has its `bytes`
    u8 dirty;  // written since its last upload: upload it whatever the checksum says
    u8 icon;   // a pad button's picture (d1prompts.c), plus 1
} Tex;
static Tex g_tex[MAX_TEX];
static int g_tex_head[TEX_HASH], g_tex_free = -1, g_ntex, g_tex_inited;
static u8 g_morton[64];
// g_tex[i]'s memory [g_ta[i], g_te[i]) again, packed: every write to game memory looks through all textures
static u64 g_ta[MAX_TEX], g_te[MAX_TEX];
static u64 g_tc[MAX_TEX];  // tex_content() of what its image was made from, 0: not known

static void tex_init(void) {
    if (g_tex_inited) return;
    g_tex_inited = 1;
    for (int i = 0; i < TEX_HASH; i++) g_tex_head[i] = -1;
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
            g_morton[y * 8 + x] = (u8)((x & 1) | (y & 1) << 1 | (x & 2) << 1 | (y & 2) << 2 | (x & 4) << 2 | (y & 4) << 3);
}
static u32 tex_key_hash(const u32* k) {
    u64 h = 0x9E3779B97F4A7C15ull;
    for (int i = 0; i < 7; i++) h = (h ^ k[i]) * 0xff51afd7ed558ccdull;
    return (u32)(h >> 40) & (TEX_HASH - 1);
}
static u32 pow2up(u32 v) { u32 p = 1; while (p < v) p <<= 1; return p; }

// format of a texture: Vulkan format, bytes per element, block size (1, or 4 for BC)
static VkFormat tex_format(u32 dfmt, u32 nfmt, u32* bpe, u32* blk) {
    *blk = 1;
    int srgb = nfmt == 9, sn = nfmt == 1 || nfmt == 6;
    VkFormat f = VK_FORMAT_UNDEFINED;
    switch (dfmt) {
    case 35: f = srgb ? VK_FORMAT_BC1_RGBA_SRGB_BLOCK : VK_FORMAT_BC1_RGBA_UNORM_BLOCK; *bpe = 8; break;
    case 36: f = srgb ? VK_FORMAT_BC2_SRGB_BLOCK : VK_FORMAT_BC2_UNORM_BLOCK; *bpe = 16; break;
    case 37: f = srgb ? VK_FORMAT_BC3_SRGB_BLOCK : VK_FORMAT_BC3_UNORM_BLOCK; *bpe = 16; break;
    case 38: f = sn ? VK_FORMAT_BC4_SNORM_BLOCK : VK_FORMAT_BC4_UNORM_BLOCK; *bpe = 8; break;
    case 39: f = sn ? VK_FORMAT_BC5_SNORM_BLOCK : VK_FORMAT_BC5_UNORM_BLOCK; *bpe = 16; break;
    case 40: f = sn ? VK_FORMAT_BC6H_SFLOAT_BLOCK : VK_FORMAT_BC6H_UFLOAT_BLOCK; *bpe = 16; break;
    case 41: f = srgb ? VK_FORMAT_BC7_SRGB_BLOCK : VK_FORMAT_BC7_UNORM_BLOCK; *bpe = 16; break;
    default: break;
    }
    if (f) { if (!D.bc_ok) return VK_FORMAT_UNDEFINED; *blk = 4; return f; }
    if (dfmt == 13 || dfmt == 6 || dfmt == 8 || dfmt == 0 || dfmt > 19) return VK_FORMAT_UNDEFINED;
    u32 num = nfmt == 9 ? 6 : nfmt == 6 ? 1 : nfmt == 2 ? 4 : nfmt == 3 ? 5 : nfmt;
    if (num > 7) return VK_FORMAT_UNDEFINED;
    f = cb_format(dfmt, num);
    if (!f) return f;
    *bpe = fmt_bytes(f);
    return *bpe ? f : VK_FORMAT_UNDEFINED;
}

typedef struct {
    VkFormat fmt;
    u32 w, h, levels, slices, slots, bpe, blk, tile, cube, one_d;
    u32 vol, depth, dep[16];  // 3D textures: depth, and per level
    u64 off[16], lsize[16];  // per level: offset, bytes per slice slot (3D thick: per group of 4)
    u32 pe[16];              // per level: pitch in elements
    GcnLevel lv[16];         // per level: tiled layout (1D / 2D tiled modes)
    u64 total;
} TexLayout;

static int tex_layout(const u32 t[8], u32 type, TexLayout* L) {
    memset(L, 0, sizeof *L);
    u32 dfmt = (t[1] >> 20) & 0x3f, nfmt = (t[1] >> 26) & 0xf;
    L->fmt = tex_format(dfmt, nfmt, &L->bpe, &L->blk);
    if (!L->fmt) return -1;
    L->tile = (t[3] >> 20) & 0x1f;
    L->vol = type == 10;
    if (L->vol ? L->tile != 13 && L->tile != 19 : L->tile != 8 && !gcn_tile_supported(L->tile)) return -2;
    L->w = (t[2] & 0x3fff) + 1;
    L->h = ((t[2] >> 14) & 0x3fff) + 1;
    L->one_d = type == 8 || type == 12;
    if (L->one_d) L->h = 1;
    L->levels = ((t[3] >> 16) & 0xf) + 1;
    u32 pitch = ((t[4] >> 13) & 0x3fff) + 1;
    L->cube = type == 11;
    L->slices = type == 11 ? 6 : (type == 13 || type == 12) ? ((t[5] >> 13) & 0x1fff) + 1 : 1;
    if (type == 13 && t[3] >> 28 == 11) L->slices = 6;  // a cube read by image_load: its faces as an array
    if (type == 11 && L->slices < 6) L->slices = 6;
    if (t[3] >> 28 == 11 && (t[4] & 0x1fff)) {  // DEPTH + 1 cubes (as shadPS4 counts them)
        static int said;
        if (!said++) d1_log("[tex] cube array of %u cubes: only the first cube's faces are read", (t[4] & 0x1fff) + 1);
    }
    if (L->slices > 2048) return -3;
    if (L->one_d && L->blk > 1) return -1;
    if (L->vol) {
        // 3D: slices of a thin layout one after another, or (tile 19, 1D thick) 8x8x4 micro tiles
        L->depth = (t[4] & 0x1fff) + 1;
        if (L->tile == 8 || L->depth > 2048 || L->blk > 1) return -2;
        int mip3 = L->levels > 1;
        u32 bw = mip3 ? pow2up(pitch > L->w ? pitch : L->w) : (pitch > L->w ? pitch : L->w);
        u32 bh = mip3 ? pow2up(L->h) : L->h, bd = mip3 ? pow2up(L->depth) : L->depth;
        u64 off3 = 0;
        for (u32 l = 0; l < L->levels; l++) {
            u32 ew = bw >> l ? bw >> l : 1, eh = bh >> l ? bh >> l : 1, ed = bd >> l ? bd >> l : 1;
            ew = (ew + 7) & ~7u; eh = (eh + 7) & ~7u;
            if (L->tile == 19) ed = (ed + 3) & ~3u;
            L->pe[l] = ew;
            L->lsize[l] = (u64)ew * eh * L->bpe;  // one slice
            L->dep[l] = (L->depth >> l) ? L->depth >> l : 1;
            L->off[l] = off3;
            off3 += L->lsize[l] * ed;
        }
        L->slices = L->slots = 1;
        L->total = off3;
        return 0;
    }
    int mip = L->levels > 1;
    L->slots = mip && L->slices > 1 ? pow2up(L->slices) : L->slices;
    u32 bw = mip ? pow2up(pitch > L->w ? pitch : L->w) : (pitch > L->w ? pitch : L->w);
    u32 bh = mip ? pow2up(L->h) : L->h;
    u64 off = 0;
    for (u32 l = 0; l < L->levels; l++) {
        u32 lw = bw >> l, lh = bh >> l;
        if (!lw) lw = 1;
        if (!lh) lh = 1;
        u32 ew = (lw + L->blk - 1) / L->blk, eh = (lh + L->blk - 1) / L->blk;
        if (L->tile != 8) {
            if (gcn_tile_level(L->tile, L->bpe, ew, eh, l, &L->lv[l])) return -2;
            L->pe[l] = L->lv[l].pitch;
            L->lsize[l] = L->lv[l].bytes;
        } else {
            // one plain level and slice: the rows as the T#'s pitch has them
            L->pe[l] = mip || L->slices > 1 ? gcn_linear_pitch(ew, eh, L->bpe) : ew;
            L->lsize[l] = (u64)L->pe[l] * eh * L->bpe;
        }
        L->off[l] = off;
        off += L->lsize[l] * L->slots;
    }
    L->total = off;
    return 0;
}

// untile one slice of one level into tightly packed rows (w x h elements)
static void tex_untile(u8* dst, const u8* src, u32 w, u32 h, u32 pe, u32 bpe, u32 tile) {
    if (tile == 8) {
        for (u32 y = 0; y < h; y++) memcpy(dst + (u64)y * w * bpe, src + (u64)y * pe * bpe, (u64)w * bpe);
        return;
    }
    u32 tx = pe / 8;
    for (u32 y = 0; y < h; y++) {
        const u8* row = src + (u64)(y >> 3) * tx * 64 * bpe;
        const u8* mrow = g_morton + (y & 7) * 8;
        u8* d = dst + (u64)y * w * bpe;
        for (u32 x = 0; x < w; x++) {
            const u8* s = row + ((u64)(x >> 3) * 64 + mrow[x & 7]) * bpe;
            switch (bpe) {
            case 4: memcpy(d, s, 4); break;
            case 8: memcpy(d, s, 8); break;
            case 16: memcpy(d, s, 16); break;
            default: memcpy(d, s, bpe); break;
            }
            d += bpe;
        }
    }
}

// 1D thick (tile index 19): 8x8x4 micro tiles; within one, the element order depends on its size
static void tex_untile_thick(u8* dst, const u8* src, u32 w, u32 h, u32 d, u32 pe, u32 bpe) {
    u32 he = (h + 7) & ~7u, tx = pe / 8, ty = he / 8;
    for (u32 z = 0; z < d; z++)
        for (u32 y = 0; y < h; y++) {
            u8* o = dst + ((u64)z * h + y) * w * bpe;
            for (u32 x = 0; x < w; x++) {
                u32 x0 = x & 1, x1 = (x >> 1) & 1, x2 = (x >> 2) & 1, y0 = y & 1, y1 = (y >> 1) & 1, y2 = (y >> 2) & 1, z0 = z & 1, z1 = (z >> 1) & 1;
                u32 i;
                if (bpe <= 2) i = x0 | y0 << 1 | x1 << 2 | y1 << 3 | z0 << 4 | z1 << 5;
                else if (bpe == 4) i = x0 | y0 << 1 | x1 << 2 | z0 << 3 | y1 << 4 | z1 << 5;
                else i = x0 | y0 << 1 | z0 << 2 | x1 << 3 | y1 << 4 | z1 << 5;
                i |= x2 << 6 | y2 << 7;
                u64 tile = ((u64)(z >> 2) * ty + (y >> 3)) * tx + (x >> 3);
                memcpy(o, src + (tile * 256 + i) * bpe, bpe);
                o += bpe;
            }
        }
}

// cheap check of whether the memory changed: some words spread over it, both ends included
static u64 tex_sum(const u8* p, u64 n, int words) {
    u64 h = n * 0x9E3779B97F4A7C15ull, v;
    if (n < 8) return h;
    if (n <= (512u << 10)) {  // small ones (UI, font atlases that gain glyphs as text appears): all of it
        const u64* q = (const u64*)p;
        u64 a[4] = {h, h + 1, h + 2, h + 3}, b = ~h, i = 0;
        for (; i + 4 <= n / 8; i += 4)  // four at a time: a multiplication waits for the one before it in its own row only
            for (int k = 0; k < 4; k++) { a[k] = (a[k] ^ q[i + k]) * 0xff51afd7ed558ccdull; b += q[i + k]; }
        for (; i < n / 8; i++) { a[0] = (a[0] ^ q[i]) * 0xff51afd7ed558ccdull; b += q[i]; }
        for (int k = 1; k < 4; k++) a[0] = (a[0] ^ a[k] ^ a[k] >> 32) * 0xff51afd7ed558ccdull;
        return a[0] ^ a[0] >> 32 ^ (b * 0x9E3779B97F4A7C15ull);  // >> 32: else the top bit of a word cancels out
    }
    for (int i = 0; i < words; i++) {
        u64 o = (n - 8) * (u64)i / (words - 1);
        memcpy(&v, p + o, 8);
        h = (h ^ v) * 0xff51afd7ed558ccdull;
        h ^= h >> 29;
    }
    return h;
}

static u64 tex_content_scalar(const u8* p, u64 n) {
    const u64 m = 0xff51afd7ed558ccdull;
    u64 a[4] = {n, n + 1, n + 2, n + 3}, h = n, q[4];
    for (u64 o = 0; o < n; o += 32) {
        memcpy(q, p + o, 32);
        for (int k = 0; k < 4; k++) { a[k] = (a[k] ^ q[k]) * m; a[k] ^= a[k] >> 32; }
    }
    for (int k = 0; k < 4; k++) { h = (h ^ a[k]) * m; h ^= h >> 32; }
    return h ? h : 1;
}

#ifdef D1_HAS_X86_AESNI
static int tex_aesni_available(void) {
    static int avail = -1;
    int v = __atomic_load_n(&avail, __ATOMIC_RELAXED);
    if (v >= 0) return v;
    unsigned eax = 0, ebx = 0, ecx = 0, edx = 0;
    v = __get_cpuid(1, &eax, &ebx, &ecx, &edx) && (ecx & bit_AES) ? 1 : 0;
    __atomic_store_n(&avail, v, __ATOMIC_RELAXED);
    return v;
}

__attribute__((target("aes")))
static u64 tex_content_aesni(const u8* p, u64 n) {
    __m128i s0 = _mm_set_epi64x((long long)(n ^ 0x9e3779b97f4a7c15ull), (long long)n);
    __m128i s1 = _mm_set_epi64x((long long)(n ^ 0xbf58476d1ce4e5b9ull), (long long)(n + 1));
    __m128i s2 = _mm_set_epi64x((long long)(n ^ 0x94d049bb133111ebull), (long long)(n + 2));
    __m128i s3 = _mm_set_epi64x((long long)(n ^ 0xff51afd7ed558ccdull), (long long)(n + 3));
    u64 o = 0;
    for (; o + 64 <= n; o += 64) {
        s0 = _mm_aesenc_si128(s0, _mm_loadu_si128((const __m128i*)(p + o)));
        s1 = _mm_aesenc_si128(s1, _mm_loadu_si128((const __m128i*)(p + o + 16)));
        s2 = _mm_aesenc_si128(s2, _mm_loadu_si128((const __m128i*)(p + o + 32)));
        s3 = _mm_aesenc_si128(s3, _mm_loadu_si128((const __m128i*)(p + o + 48)));
    }
    if (o < n) {  // n is a multiple of 32, so at most 32 bytes remain
        s0 = _mm_aesenc_si128(s0, _mm_loadu_si128((const __m128i*)(p + o)));
        s1 = _mm_aesenc_si128(s1, _mm_loadu_si128((const __m128i*)(p + o + 16)));
    }
    s0 = _mm_aesenc_si128(s0, s2);
    s1 = _mm_aesenc_si128(s1, s3);
    s1 = _mm_aesenc_si128(s1, _mm_setzero_si128());
    s0 = _mm_aesenc_si128(s0, s1);
    s0 = _mm_aesenc_si128(s0, _mm_shuffle_epi32(s0, 0x4e));
    s0 = _mm_aesenc_si128(s0, _mm_setzero_si128());
    u64 lo = (u64)_mm_cvtsi128_si64(s0);
    u64 hi = (u64)_mm_cvtsi128_si64(_mm_srli_si128(s0, 8));
    u64 h = lo ^ hi;
    return h ? h : 1;
}
#endif

// All of a texture's bytes, for sharing its image: a mistake would stay on the screen, so nothing is sampled and every
// step mixes the high bits down (tex_sum leaves a word's top bit where it is). 0: too odd a size.
static u64 tex_content(const u8* p, u64 n) {
    if (!n || n % 32) return 0;
#ifdef D1_HAS_X86_AESNI
    if (tex_aesni_available()) return tex_content_aesni(p, n);
#endif
    return tex_content_scalar(p, n);
}
// The game keeps moving what it has streamed in to other addresses, even while nobody moves. The same bytes read the same
// way are the same picture: x shows the image that is there already. 0: there is none.
static int tex_share(Tex* x, u64 content) {
    if (!content) return 0;
    for (int i = 0; i < g_ntex; i++) {
        Tex* o = &g_tex[i];
        if (g_tc[i] != content || o == x || !o->live || !o->img || o->size != x->size || ((o->key[1] ^ x->key[1]) & ~0xffu) ||
            memcmp(&o->key[2], &x->key[2], sizeof x->key - 2 * sizeof x->key[0])) continue;  // all but the address
        x->img = o->img; x->mem = o->mem; x->view = o->view; x->icon = o->icon;
        x->bytes = o->bytes;
        o->bytes = 0;
        x->peer = o->peer ? o->peer : o;
        o->peer = x;
        return 1;
    }
    return 0;
}

static void tex_free(Tex* x) {
    Tex* p = x->peer;
    if (p) {  // the others keep the image, and have to know when it was last used
        Tex* q = p;
        while (q->peer != x) q = q->peer;
        q->peer = q == p ? NULL : p;
        p->bytes += x->bytes;
        if (p->use_batch < x->use_batch) p->use_batch = x->use_batch;
        if (p->up_batch < x->up_batch) p->up_batch = x->up_batch;
        if (p->use_draw < x->use_draw) p->use_draw = x->use_draw;
        x->img = VK_NULL_HANDLE; x->mem = VK_NULL_HANDLE; x->view = VK_NULL_HANDLE;
        x->peer = NULL;
        x->bytes = 0;
        return;
    }
    retire_image(x->img, x->mem, x->view);
    x->img = VK_NULL_HANDLE; x->mem = VK_NULL_HANDLE; x->view = VK_NULL_HANDLE;
    D.tex_bytes -= x->bytes;
    x->bytes = 0;
}
static void tex_remove(int i) {
    Tex* x = &g_tex[i];
    tex_free(x);
    int* pp = &g_tex_head[tex_key_hash(x->key)];
    while (*pp != i) pp = &g_tex[*pp].next;
    *pp = x->next;
    x->live = 0;
    g_ta[i] = g_te[i] = g_tc[i] = 0;
    x->next = g_tex_free;
    g_tex_free = i;
}
// Every allocation must stay in GPU memory for each batch (buffer device addresses make the
// driver keep all of them resident), so going past the GPU's free memory makes each submission
// move memory around: the whole game freezes for seconds. The limit follows the free memory the
// driver reports (VK_EXT_memory_budget), keeping a margin for render targets and other programs.
static u64 vram_room(void) {
    if (D.mem_budget_ok <= 0) return ~0ull;
    VkPhysicalDeviceMemoryBudgetPropertiesEXT bp = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT};
    VkPhysicalDeviceMemoryProperties2 mp2 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2, &bp};
    vkGetPhysicalDeviceMemoryProperties2(d1vk_physical(), &mp2);
    u64 best = 0, room = ~0ull;
    for (u32 i = 0; i < mp2.memoryProperties.memoryHeapCount; i++)
        if ((mp2.memoryProperties.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) && mp2.memoryProperties.memoryHeaps[i].size > best) {
            best = mp2.memoryProperties.memoryHeaps[i].size;
            room = bp.heapBudget[i] > bp.heapUsage[i] ? bp.heapBudget[i] - bp.heapUsage[i] : 0;
        }
    return room;
}
static u64 tex_limit(void) {
    if (D.mem_budget_ok > 0 && D.now - D.tex_dyn_at > 500000000ull) {
        D.tex_dyn_at = D.now;
        u64 room = vram_room(), margin = 768ull << 20;
        D.vram_room = room;
        D.tex_dyn = D.tex_bytes + (room > margin ? room - margin : 0);
        if (room <= margin) D.tex_dyn = D.tex_bytes > (margin - room) ? D.tex_bytes - (margin - room) : 0;
    }
    u64 lim = D.tex_budget;
    if (D.mem_budget_ok > 0 && D.tex_dyn && D.tex_dyn < lim) lim = D.tex_dyn;
    return lim;
}

// Each leaf of the eviction tree holds the oldest allocated texture in a small group.
// After a removal only that group needs another scan. Nothing to maintain on a draw.
enum { TEX_EVICT_GROUP = 32 };
static int tex_group_oldest(int group) {
    int first = group * TEX_EVICT_GROUP, end = first + TEX_EVICT_GROUP, best = -1;
    if (end > g_ntex) end = g_ntex;
    u64 used = 0;
    for (int i = first; i < end; i++) {
        const Tex* x = &g_tex[i];
        if (x->live && x->bytes && (best < 0 || x->used < used)) {
            best = i;
            used = x->used;
        }
    }
    return best;
}
static int tex_older(int a, int b) {
    if (a < 0) return b;
    if (b < 0) return a;
    if (g_tex[a].used == g_tex[b].used) return a < b ? a : b;  // first slot wins a tie
    return g_tex[a].used < g_tex[b].used ? a : b;
}
// make room: drop the textures used longest ago (never ones used during the last second)
static void tex_evict(u64 need) {
    u64 lim = tex_limit();
    if (D.tex_bytes + need <= lim || !g_ntex) return;
    // Leaves start at groups. Each parent keeps the older of its children up to the root at 1.
    static int tree[2 * ((MAX_TEX + TEX_EVICT_GROUP - 1) / TEX_EVICT_GROUP)];
    int groups = (g_ntex + TEX_EVICT_GROUP - 1) / TEX_EVICT_GROUP;
    for (int i = 0; i < groups; i++) tree[groups + i] = tex_group_oldest(i);
    for (int i = groups - 1; i > 0; i--) tree[i] = tex_older(tree[2 * i], tree[2 * i + 1]);
    for (;;) {
        int best = tree[1];
        if (best < 0 || D.now - g_tex[best].used < 1000000000ull) return;
        tex_remove(best);
        D.tex_evicted++;
        if (D.tex_bytes + need <= lim) return;
        int group = best / TEX_EVICT_GROUP;
        tree[groups + group] = tex_group_oldest(group);
        for (int i = (groups + group) / 2; i > 0; i /= 2) tree[i] = tex_older(tree[2 * i], tree[2 * i + 1]);
    }
}
// A new texture over memory that older ones described: the game reused that memory (streaming),
// so the old images are stale. Dropped unless still in use.
static void tex_drop_overlapping(const Tex* x) {
    for (int i = 0; i < g_ntex; i++) {
        if (g_ta[i] >= x->addr + x->size || x->addr >= g_te[i]) continue;
        Tex* o = &g_tex[i];
        if (o == x || !o->live || !o->img) continue;
        if (D.now - o->used > 1000000000ull) {
            tex_remove(i);
            D.tex_stale++;
        }
    }
}

static void note_unsupported_why(u32 dfmt, u32 nfmt, u32 tile, u32 type, const char* why) {
    char b[40];
    snprintf(b, sizeof b, "%u/%u/t%u/%u%s", dfmt, nfmt, tile, type, why);
    if (!strstr(D.tex_unsupported, b) && strlen(D.tex_unsupported) + strlen(b) + 2 < sizeof D.tex_unsupported) {
        if (D.tex_unsupported[0]) strcat(D.tex_unsupported, " ");
        strcat(D.tex_unsupported, b);
    }
}
static void note_unsupported(u32 dfmt, u32 nfmt, u32 tile, u32 type) { note_unsupported_why(dfmt, nfmt, tile, type, ""); }

static VkComponentSwizzle tex_sel(u32 s) {
    switch (s & 7) {
    case 0: return VK_COMPONENT_SWIZZLE_ZERO;
    case 1: return VK_COMPONENT_SWIZZLE_ONE;
    case 4: return VK_COMPONENT_SWIZZLE_R;
    case 5: return VK_COMPONENT_SWIZZLE_G;
    case 6: return VK_COMPONENT_SWIZZLE_B;
    case 7: return VK_COMPONENT_SWIZZLE_A;
    default: return VK_COMPONENT_SWIZZLE_IDENTITY;
    }
}

// Brand-new images and first-in-batch re-uploads (with no in-flight GPU write
// to their guest memory) can record into the slot's prelude command buffer
// submitted immediately before D.cb, avoiding a mid-pass render-pass break.
static inline int tex_can_pre_batch_upload(const Tex* x, int is_new, u64 cur_batch,
                                           int recording, VkCommandBuffer tex_cb) {
    return D.merge_passes && recording && tex_cb != VK_NULL_HANDLE &&
           !g_cap_on && !g_gp.mode &&
           (is_new || (x->use_batch != cur_batch && x->up_batch != cur_batch && !x->wr_tl));
}

// upload (or re-upload) into x; returns 0 when x->view is ready to use
static int tex_upload_(Tex* x, const u32 t[8], u32 type, const TexLayout* L, const u8* src);
static int tex_upload(Tex* x, const u32 t[8], u32 type, const TexLayout* L, const u8* src) {
    u64 t0 = now_ns();
    int r = tex_upload_(x, t, type, L, src);
    u64 dt = now_ns() - t0;
    D.tu_ns += dt;
    D.tu_frame += dt;
    return r;
}
static int tex_upload_(Tex* x, const u32 t[8], u32 type, const TexLayout* L, const u8* src) {
    // staging space in this batch: spill into pooled pages when the ring is full before deferring
    u64 need = 0;
    for (u32 l = 0; l < L->levels; l++) {
        u32 lw = L->w >> l ? L->w >> l : 1, lh = L->h >> l ? L->h >> l : 1;
        u64 bytes = (u64)((lw + L->blk - 1) / L->blk) * ((lh + L->blk - 1) / L->blk) * L->bpe * (L->vol ? L->dep[l] : L->slices);
        need += (bytes + 15) & ~15ull;
    }
    if (!need || need > D.ts.ring_bytes / 2) return -1;
    u64 start_off = 0;
    TexStage* stage = tex_stage_take(&D.ts, &D.slot[D.cur].tstage, need, D.now, stage_reclaim_completed, stage_wait_oldest, NULL, &start_off);
    if (!stage) { D.tex_deferred++; D.tex_short = 1; return -2; }
    if (x->peer) tex_free(x);  // the others go on showing the old picture
    int is_new = !x->img;
    if (is_new) {
        u64 t0 = now_ns();
        tex_evict(need);
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, L->cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0,
                                L->vol ? VK_IMAGE_TYPE_3D : L->one_d ? VK_IMAGE_TYPE_1D : VK_IMAGE_TYPE_2D,
                                L->fmt, {L->w, L->h, L->vol ? L->depth : 1}, L->levels, L->slices, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE};
        if (vkCreateImage(D.dev, &ii, NULL, &x->img)) { x->img = VK_NULL_HANDLE; return -1; }
        D.img_made[IMG_TEX]++;
        VkDeviceSize size = 0;
        if (image_memory(x->img, &x->mem, &size)) { vkDestroyImage(D.dev, x->img, NULL); x->img = VK_NULL_HANDLE; return -1; }
        u32 base = (t[3] >> 12) & 0xf;
        if (base >= L->levels) base = 0;
        u32 ba = (type == 13 || type == 12) ? t[5] & 0x1fff : 0;
        if (ba >= L->slices) ba = 0;
        VkImageViewType vt = type == 10 ? VK_IMAGE_VIEW_TYPE_3D : type == 11 ? VK_IMAGE_VIEW_TYPE_CUBE : type == 13 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY
                           : type == 8 ? VK_IMAGE_VIEW_TYPE_1D : type == 12 ? VK_IMAGE_VIEW_TYPE_1D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, x->img, vt, L->fmt,
                                    {tex_sel(t[3]), tex_sel(t[3] >> 3), tex_sel(t[3] >> 6), tex_sel(t[3] >> 9)},
                                    {VK_IMAGE_ASPECT_COLOR_BIT, base, L->levels - base, type == 11 ? 0 : ba, type == 11 ? 6 : L->slices - ba}};
        if (vkCreateImageView(D.dev, &vi, NULL, &x->view)) { x->view = VK_NULL_HANDLE; tex_free(x); return -1; }
        x->bytes = size;
        D.tex_bytes += size;
        x->live = 1;
        D.tu_img += now_ns() - t0;
    }
    VkBufferImageCopy rg[16];
    u64 o = start_off;
    // a picture that may be a pad button's is untiled here first and looked at: the staging memory is slow to read
    static u8 small[128 * 128 * 4];
    int look = type == 9 && L->bpe == 4 && L->blk == 1 && L->w == L->h && L->w >= 30 && L->w <= 128 && ((t[1] >> 20) & 0x3f) == 10;
    x->icon = 0;
    for (u32 l = 0; l < L->levels; l++) {
        u32 lw = L->w >> l ? L->w >> l : 1, lh = L->h >> l ? L->h >> l : 1;
        u32 ew = (lw + L->blk - 1) / L->blk, eh = (lh + L->blk - 1) / L->blk;
        o = (o + 15) & ~15ull;
        if (L->vol) {
            rg[l] = (VkBufferImageCopy){o, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, l, 0, 1}, {0, 0, 0}, {lw, lh, L->dep[l]}};
            if (L->tile == 19) tex_untile_thick(stage->map + o, src + L->off[l], ew, eh, L->dep[l], L->pe[l], L->bpe);
            else
                for (u32 z = 0; z < L->dep[l]; z++)
                    tex_untile(stage->map + o + (u64)z * ew * eh * L->bpe, src + L->off[l] + L->lsize[l] * z, ew, eh, L->pe[l], L->bpe, L->tile);
            o += (u64)ew * eh * L->bpe * L->dep[l];
            continue;
        }
        rg[l] = (VkBufferImageCopy){o, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, l, 0, L->slices}, {0, 0, 0}, {lw, lh, 1}};
        for (u32 s = 0; s < L->slices; s++) {
            u8* dst = look && !l && !s ? small : stage->map + o;
            if (L->tile == 8) tex_untile(dst, src + L->off[l] + L->lsize[l] * s, ew, eh, L->pe[l], L->bpe, L->tile);
            else {
                static u32* scr; static u32 scr_n;
                if (scr_n < 4 * ew) { free(scr); scr = malloc(16ull * ew); scr_n = scr ? 4 * ew : 0; }
                if (!scr) return -2;
                // a macro tiled level is addressed from its first slice (the slice rotates the banks)
                int macro = !L->lv[l].micro;
                const u8* b = src + L->off[l] + (macro ? 0 : L->lsize[l] * s);
                u64 blen = macro ? L->lsize[l] * L->slots : L->lsize[l];
                gcn_untile(dst, b, blen, ew, eh, &L->lv[l], L->tile, L->bpe, macro ? s : 0, 0, scr);
            }
            if (dst == small) {
                x->icon = (u8)(d1_prompts_classify(small, (int)ew) + 1);
                memcpy(stage->map + o, small, (size_t)ew * eh * 4);
            }
            o += (u64)ew * eh * L->bpe;
        }
    }
    u64 used = (o - start_off + 15) & ~15ull;
    tex_stage_commit(&D.ts, stage, start_off, used);
    D.tex_upload_bytes += o - start_off;
    Slot* sl = &D.slot[D.cur];
    u64 cur_batch = D.flushes + 1;
    if (tex_can_pre_batch_upload(x, is_new, cur_batch, D.recording, sl->tex_cb)) {
        if (!sl->tex_cb_open) {
            VkCommandBufferBeginInfo pbi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL,
                                            VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
            vkBeginCommandBuffer(sl->tex_cb, &pbi);
            sl->tex_cb_open = 1;
        }
        image_barrier_cb(sl->tex_cb, x->img, 0);
        vkCmdCopyBufferToImage(sl->tex_cb, stage->buf, x->img, VK_IMAGE_LAYOUT_GENERAL, L->levels, rg);
        x->up_batch = cur_batch;
        D.tex_pre_uploads++;
        if (!is_new) D.tex_pre_reuploads++;
        return 0;
    }
    if (!try_hoist_before_pass(NULL, x->use_draw)) end_rendering();  // copies can't happen inside a render pass; the draw starts a new one
    image_barrier(x->img, 0);
    gp_copy(10);
    vkCmdCopyBufferToImage(D.cb, stage->buf, x->img, VK_IMAGE_LAYOUT_GENERAL, L->levels, rg);
    gp_mark(0);
    memory_barrier();
    x->up_batch = cur_batch;
    return 0;
}

#define TEX_CHECK_NS 250000000ull  // how often a texture's memory is looked at again
// Films are decoded by the CPU into the same few textures over and over: one changed at two looks in a row is looked at
// in every frame, and more closely (little moves in a dark shot), until it has stayed the same for two seconds.
#define TEX_FILM_NS 2000000000ull
static int tex_film(const Tex* x) { return x->film && D.now - x->film < TEX_FILM_NS; }
static u64 tex_look(const Tex* x, const u8* p, u64 n) { return tex_sum(p, n, x->film ? 4096 : 32); }
// The view of a ready texture. A pad button's picture shows the key or mouse button instead while
// those are in use; chosen at each draw, so it follows whichever was used last.
static VkImageView tex_shown(Tex* x) {
    x->use_batch = D.flushes + 1;
    x->use_draw = D.draws;
    if (!x->icon) return x->view;
    int pic = d1_prompts_button(x->icon - 1);
    static Tex shown[256];
    if (pic <= 0 || pic >= 256) return x->view;
    Tex* k = &shown[pic];
    if (k->view) { k->use_batch = D.flushes + 1; k->use_draw = D.draws; return k->view; }
    static u8 px[128 * 128 * 4];
    const u32 N = (u32)d1_prompts_button_size(pic);
    u32 t[8] = {0, (10u << 20) | (x->key[1] & (0xfu << 26)), (N - 1) | (N - 1) << 14, 0xfac | 8u << 20 | 9u << 28, (N - 1) << 13};
    TexLayout L;
    if (tex_layout(t, 9, &L)) return x->view;
    d1_prompts_button_draw(pic, px, (int)N);
    if (tex_upload(k, t, 9, &L, px)) return x->view;
    k->use_batch = D.flushes + 1;
    k->use_draw = D.draws;
    return k->view;
}

static VkImageView texture_upload_view(const u32 t[8], u32 type) {
    if (!D.tex_on || !d1_mem_valid) return VK_NULL_HANDLE;
    if (type != 8 && type != 9 && type != 10 && type != 11 && type != 12 && type != 13) return VK_NULL_HANDLE;
    tex_init();
    u32 key[7] = {t[0], t[1], t[2], t[3], t[4], t[5], type};
    u32 hb = tex_key_hash(key);
    Tex* x = NULL;
    for (int i = g_tex_head[hb]; i >= 0; i = g_tex[i].next)
        if (!memcmp(g_tex[i].key, key, sizeof key)) { x = &g_tex[i]; break; }
    // fast path: known texture, looked at recently
    if (x) {
        if (!x->size) return VK_NULL_HANDLE;  // known unusable
        x->used = D.now;
        if (x->img && D.now - x->checked < (tex_film(x) ? 4000000ull : TEX_CHECK_NS)) return tex_shown(x);
    }
    TexLayout L;
    int lr = tex_layout(t, type, &L);
    u64 addr = ((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8;
    if (!x) {
        int i;
        if (g_tex_free >= 0) { i = g_tex_free; g_tex_free = g_tex[i].next; }
        else if (g_ntex < MAX_TEX) i = g_ntex++;
        else return VK_NULL_HANDLE;
        x = &g_tex[i];
        memset(x, 0, sizeof *x);
        memcpy(x->key, key, sizeof key);
        x->addr = addr;
        x->live = 1;
        x->used = D.now;
        x->next = g_tex_head[hb];
        g_tex_head[hb] = i;
        if (lr || !L.total || !d1_mem_valid(addr, L.total)) {
            // why: (f)ormat, (l)ayout, too many (s)lices, (z)ero size, (m)emory not mapped
            note_unsupported_why((t[1] >> 20) & 0x3f, (t[1] >> 26) & 0xf, (t[3] >> 20) & 0x1f, type,
                                 lr == -1 ? "f" : lr == -2 ? "l" : lr ? "s" : !L.total ? "z" : "m");
            return VK_NULL_HANDLE;  // size stays 0: not tried again
        }
        x->size = L.total;
        g_ta[i] = addr;
        g_te[i] = addr + L.total;
    }
    if (lr) return VK_NULL_HANDLE;
    const u8* src = (const u8*)(uintptr_t)addr;
    if (x->wr_tl && D.tl && x->wr_tl <= D.tl_val) {  // a submitted batch writes this memory: let it finish first
        u64 done = 0;
        if (vkGetSemaphoreCounterValue(D.dev, D.tl, &done) == VK_SUCCESS && done < x->wr_tl) {
            u64 t0 = now_ns();
            VkSemaphoreWaitInfo wi = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO, NULL, 0, 1, &D.tl, &x->wr_tl};
            vkWaitSemaphores(D.dev, &wi, 5000000000ull);
            { u64 dt = now_ns() - t0; D.wait_ns += dt; D.w_tex += dt; if (holding()) D.w_draw += dt; }
        }
        x->wr_tl = 0;
    }
    if (!d1_mem_valid(addr, L.total)) {  // the game has freed it since: the last picture (or none), no read
        x->checked = D.now;
        x->dirty = 1;  // read it again once memory is back at this address
        return x->img ? tex_shown(x) : VK_NULL_HANDLE;
    }
    if (D.ndma && dma_dst_overlap(addr, L.total)) {  // a DMA copy into it is still to run: see its result
        static u8* tmp; static u64 tmp_len;
        if (tmp_len < L.total) { free(tmp); tmp = malloc(L.total); tmp_len = tmp ? L.total : 0; }
        if (tmp) { dma_read_locked(addr, tmp, L.total); src = tmp; x->checked = 0; }
    }
    int had = x->img != VK_NULL_HANDLE;
    // a new texture is only hashed once it gets uploaded (one that waits for staging space
    // is asked for again by every draw until then)
    u64 sum = had ? tex_look(x, src, L.total) : 0;
    x->checked = D.now;
    if (had && sum == x->sum && !x->dirty) return tex_shown(x);
    u64 t0 = now_ns(), content = x->film ? 0 : tex_content(src, L.total);
    int same = !had && tex_share(x, content);
    t0 = now_ns() - t0;  // part of what new textures cost
    D.tu_ns += t0;
    D.tu_frame += t0;
    if (same) {
        g_tc[x - g_tex] = content;
        x->sum = tex_look(x, src, L.total);
        x->dirty = 0;
        D.tex_shared++;
        tex_drop_overlapping(x);
        return tex_shown(x);
    }
    int ur = tex_upload(x, t, type, &L, src);
    if (!ur && !had) sum = tex_look(x, src, L.total);
    if (ur == -1 && !had) { x->size = 0; note_unsupported((t[1] >> 20) & 0x3f, (t[1] >> 26) & 0xf, 99, type); }
    if (ur) {
        g_tc[x - g_tex] = 0;
        if (ur == -2) {
            x->checked = 0;
            x->dirty = 1;
        }
        return had ? tex_shown(x) : VK_NULL_HANDLE;
    }
    if (had && !x->dirty) {
        if (D.now - x->changed < 3 * TEX_CHECK_NS) {
            int first = !x->film;
            x->film = D.now;
            if (first) sum = 0;  // the closer look from here on: uploaded once more
        }
        x->changed = D.now;
    }
    x->sum = sum;
    g_tc[x - g_tex] = content;
    x->dirty = 0;
    if (had) D.tex_reuploads++;
    else { D.tex_uploads++; tex_drop_overlapping(x); }
    return tex_shown(x);
}

// game memory changed through the GPU: textures there are checked again on next use
// A written texture is uploaded again at its next use without asking its checksum first: the
// checksum of a large texture samples only part of it, and data streamed into memory the game
// reuses could match there and leave the old picture in place.
static void tex_note_write(u64 a, u64 len) {
    if (len < 4096) return;
    for (int i = 0; i < g_ntex; i++)
        if (g_ta[i] < a + len && a < g_te[i] && g_tex[i].live && g_tex[i].img) {
            g_tex[i].checked = 0; g_tex[i].wr_tl = D.tl_val + 1; g_tex[i].dirty = 1;
        }
}
// Game memory written by the CPU in a way we see (file reads): such textures are looked at again
// at their next use instead of up to a quarter second later. Any thread may note; the GPU thread
// takes the notes at each draw.
#define CPUW_N 256
typedef struct { u64 a, len; } CpuWrite;
static CpuWrite g_cpuw[CPUW_N];
static _Atomic int g_cpuw_n;  // notes waiting; more than CPUW_N: some were lost
static pthread_mutex_t g_cpuw_m = PTHREAD_MUTEX_INITIALIZER;
void d1_draw_note_cpu_write(u64 a, u64 len) {
    if (len < 4096 || !D.tex_on) return;
    pthread_mutex_lock(&g_cpuw_m);
    int n = atomic_load(&g_cpuw_n);
    if (n < CPUW_N) g_cpuw[n] = (CpuWrite){a, len};
    if (n <= CPUW_N) atomic_store(&g_cpuw_n, n + 1);
    pthread_mutex_unlock(&g_cpuw_m);
}
static void cpuw_drain(void) {
    if (!atomic_load(&g_cpuw_n)) return;  // the usual case: no lock
    static CpuWrite w[CPUW_N];  // the draw lock is held
    pthread_mutex_lock(&g_cpuw_m);
    int n = atomic_exchange(&g_cpuw_n, 0);
    if (n <= CPUW_N) memcpy(w, g_cpuw, (size_t)n * sizeof *w);
    pthread_mutex_unlock(&g_cpuw_m);
    if (n > CPUW_N) {  // notes were lost: look at every texture again
        for (int i = 0; i < g_ntex; i++) g_tex[i].checked = 0;
        return;
    }
    for (int k = 0; k < n; k++)
        for (int i = 0; i < g_ntex; i++)
            if (g_ta[i] < w[k].a + w[k].len && w[k].a < g_te[i] && g_tex[i].live && g_tex[i].img) {
                g_tex[i].checked = 0; g_tex[i].dirty = 1;
            }
}

static VkBuffer g_s8_buf;
static VkDeviceMemory g_s8_mem;
static VkDeviceSize g_s8_size;
static VkImageView stencil_copy_view(Target* tg) {
    VkDeviceSize need = (VkDeviceSize)tg->w * tg->h;
    if (tg->s8_img && (tg->s8_w != tg->w || tg->s8_h != tg->h)) {
        retire_image(tg->s8_img, tg->s8_mem, tg->s8_view);
        tg->s8_img = VK_NULL_HANDLE; tg->s8_view = VK_NULL_HANDLE; tg->s8_mem = VK_NULL_HANDLE;
    }
    if (!tg->s8_img) {
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D, VK_FORMAT_R8_UINT, {tg->w, tg->h, 1}, 1, 1,
                                VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE};
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, VK_NULL_HANDLE, VK_IMAGE_VIEW_TYPE_2D, VK_FORMAT_R8_UINT, {0},
                                    {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        if (image_make(IMG_S8, &ii, vi, &tg->s8_img, &tg->s8_mem, &tg->s8_view)) return VK_NULL_HANDLE;
        tg->s8_w = tg->w; tg->s8_h = tg->h; tg->s8_fresh = 1; tg->s8_gen = ~0ull;
    }
    // Stencil written since the copy, but not flushed by the game: the shader can't be after the new bits.
    if (tg->s8_gen != tg->gen && (tg->s8_gen == ~0ull || tg->s8_sync != g_sync || !game_sync())) {
        if (need > (16u << 20)) return VK_NULL_HANDLE;
        if (!g_s8_buf) {  // one staging buffer, big enough for any depth target we make
            need = 16u << 20;
            VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, need, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE};
            g_s8_buf = VK_NULL_HANDLE; g_s8_size = 0;
            if (vkCreateBuffer(D.dev, &bi, NULL, &g_s8_buf)) { g_s8_buf = VK_NULL_HANDLE; return VK_NULL_HANDLE; }
            VkMemoryRequirements mr;
            vkGetBufferMemoryRequirements(D.dev, g_s8_buf, &mr);
            VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
            if (vkAllocateMemory(D.dev, &ai, NULL, &g_s8_mem)) { vkDestroyBuffer(D.dev, g_s8_buf, NULL); g_s8_buf = VK_NULL_HANDLE; return VK_NULL_HANDLE; }
            vkBindBufferMemory(D.dev, g_s8_buf, g_s8_mem, 0);
            g_s8_size = need;
        }
        if (!try_hoist_before_pass(tg, 0)) end_rendering();  // copies can't happen inside a render pass; the draw starts a new one
        if (tg->fresh) { image_barrier(tg->img, 1); tg->fresh = 0; }
        if (tg->s8_fresh) { image_barrier(tg->s8_img, 0); tg->s8_fresh = 0; }
        memory_barrier();
        VkBufferImageCopy c = {0, 0, 0, {VK_IMAGE_ASPECT_STENCIL_BIT, 0, 0, 1}, {0, 0, 0}, {tg->w, tg->h, 1}};
        gp_copy(11);
        vkCmdCopyImageToBuffer(D.cb, tg->img, VK_IMAGE_LAYOUT_GENERAL, g_s8_buf, 1, &c);
        gp_mark(0);
        memory_barrier();
        c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        gp_copy(11);
        vkCmdCopyBufferToImage(D.cb, g_s8_buf, tg->s8_img, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
        gp_mark(0);
        memory_barrier();
        tg->s8_gen = tg->gen;
        tg->s8_sync = g_sync;
        D.stencil_copies++;
    }
    return tg->s8_view;
}

// A T#'s channel selects name channels as they lie in memory, and a colour target's COMP_SWAP says
// which of the shader's channels went where (the display buffers are BGRA). Our images keep the
// shader's order, so the two are combined: a BGRA target read back as Z,Y,X,W is plain R,G,B,A.
// Only four-channel targets need it (`swap` stays 0 for the others): the one-channel target the
// game swaps, the light beams' coverage mask, takes the shader's alpha, and its shader writes the
// same value to all four channels.
static u32 swap_sel(u32 d3, u32 swap) {
    static const u8 chan[4][4] = {{0, 1, 2, 3}, {2, 1, 0, 3}, {3, 2, 1, 0}, {3, 0, 1, 2}};  // memory -> shader channel
    if (!swap) return d3;
    u32 r = d3 & ~0xfffu;
    for (int i = 0; i < 12; i += 3) {
        u32 s = (d3 >> i) & 7;
        r |= (s >= 4 ? 4u + chan[swap & 3][s - 4] : s) << i;
    }
    return r;
}

// A target read through a T# whose channel selects aren't the plain (R,G,B,A): a view of the same
// image with them. The game counts on these (it reads an R8 coverage mask as (0,0,0,R) and tests
// alpha; read as (R,0,0,1) the test flips and the low-resolution light beams lose whole tiles).
static VkImageView target_swizzled(Target* tg, VkImageView base, u32 d3) {
    d3 = swap_sel(d3, tg->depth ? 0 : tg->swap);
    u32 key = d3 & 0xfff;
    if (key == 0xfac || !base) return base;  // X Y Z W
    VkImage img = base == tg->view ? tg->img : base == tg->sub_view ? tg->sub_img : base == tg->self_view ? tg->self_img : VK_NULL_HANDLE;
    if (!img) return base;
    for (int i = 0; i < 4; i++)
        if (tg->swz_view[i] && tg->swz_base[i] == base && tg->swz_key[i] == key) return tg->swz_view[i];
    int i = (int)(tg->swz_next++ & 3);
    retire_view(tg->swz_view[i]);
    tg->swz_view[i] = tg->swz_base[i] = VK_NULL_HANDLE;
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, img, VK_IMAGE_VIEW_TYPE_2D, tg->fmt,
                                {tex_sel(d3), tex_sel(d3 >> 3), tex_sel(d3 >> 6), tex_sel(d3 >> 9)},
                                {tg->depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    if (vkCreateImageView(D.dev, &vi, NULL, &tg->swz_view[i])) { tg->swz_view[i] = VK_NULL_HANDLE; return base; }
    tg->swz_base[i] = base;
    tg->swz_key[i] = key;
    D.swz_views++;
    return tg->swz_view[i];
}

// Cube and 2D array views come from guest memory only, which the renderer has not written where it drew a target.
// 1: skip the draw (its shader compares, or loads a cube: draws that were skipped before those were translated).
static int view_on_drawn(const GcnResource* r, const u32 t[8]) {
    if (r->type != 11 && r->type != 13) return 0;
    Target* tg = find_target(((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8);
    if (!tg || tg->fresh) return 0;
    static int said;
    if (!said++) d1_log("[target] cube/array view on a drawn target 0x%010lx: its drawn contents are not served", tg->addr);
    return r->strict;
}

// ---- upscaling: a scene smaller than the display (d1upscale.c says where it happens in a frame) ----
static struct {
    D1UpMark aa;        // the last mark before the anti-aliasing; what 0: used up
    u64 from;           // reading this surface gets the large picture instead: the draw that scales it
    u64 to, small;      // the display's surface until something was drawn into it, and what is to be scaled
    u32 w, h;           // the size of that
    int used;           // a draw has read the large picture
    D1UpResult big;
    VkImageView view;   // with a texture's channel selects
    VkImage view_of;
    u32 view_key;
} g_up;
static int g_up_aa_done;  // its draw came, or was replaced
static int g_up_bias;     // mip levels to go down for the scene's textures, in 1/256: a temporal upscaler finds detail that one small picture can't show
static Target* up_target(u32 at, int depth, u32 w, u32 h) {  // the newest that holds at least that much
    Target* best = NULL;
    for (int i = at ? tg_at((u64)at << 8, 0) : -1; i >= 0; i = tg_at((u64)at << 8, i + 1))
        if (D.tg[i].depth == depth && !D.tg[i].fresh && D.tg[i].w >= w && D.tg[i].h >= h && (!best || D.tg[i].stamp > best->stamp)) best = &D.tg[i];
    return best;
}
static VkImageView up_view(u32 d3, u32 swap) {
    u32 key = swap_sel(d3, swap) & 0xfff;
    if (key == 0xfac) return g_up.big.view;
    if (g_up.view && g_up.view_of == g_up.big.img && g_up.view_key == key) return g_up.view;
    retire_view(g_up.view);
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, g_up.big.img, VK_IMAGE_VIEW_TYPE_2D, VK_FORMAT_R16G16B16A16_SFLOAT,
                                {tex_sel(key), tex_sel(key >> 3), tex_sel(key >> 6), tex_sel(key >> 9)}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    if (vkCreateImageView(D.dev, &vi, NULL, &g_up.view)) { g_up.view = VK_NULL_HANDLE; return g_up.big.view; }
    g_up.view_of = g_up.big.img;
    g_up.view_key = key;
    return g_up.view;
}
// The anti-aliasing's draw (its first target is where the mark said): a temporal upscaler gets the picture as it was before. 1: copied, and not drawn
static int up_instead_of_aa(Target* to) {
    const u32 w = g_up.aa.size >> 16, h = g_up.aa.size & 0xFFFF;
    Target* from = up_target(g_up.aa.color, 0, w, h);
    if (!from || from == to || to->w < w || to->h < h) return 0;
    end_rendering();
    if (to->fresh) { image_barrier(to->img, 0); to->fresh = 0; }
    memory_barrier();
    VkImageSubresourceLayers l = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    if (from->fmt == to->fmt) {
        VkImageCopy c = {l, {0, 0, 0}, l, {0, 0, 0}, {w, h, 1}};
        vkCmdCopyImage(D.cb, from->img, VK_IMAGE_LAYOUT_GENERAL, to->img, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    } else {
        VkImageBlit c = {l, {{0, 0, 0}, {(s32)w, (s32)h, 1}}, l, {{0, 0, 0}, {(s32)w, (s32)h, 1}}};
        vkCmdBlitImage(D.cb, from->img, VK_IMAGE_LAYOUT_GENERAL, to->img, VK_IMAGE_LAYOUT_GENERAL, 1, &c, VK_FILTER_NEAREST);
    }
    memory_barrier();
    to->gen++;
    to->wstamp = ++D.wctr;
    return 1;
}
// The first draw into the display's surface was not the game's scaling (its shader is still being built, or isn't there: the console never needed it): done here
static void up_to_display(Target* to) {
    const u32 w = g_up.w, h = g_up.h;
    Target* from = up_target((u32)(g_up.small >> 8), 0, 1, 1);
    if (!w || !h || (!g_up.from && !from)) return;
    static int said;
    if (!said++) d1_log("[up] the game's own scaling pass didn't draw: done here, without its film grain");
    end_rendering();
    D.pass_same_targets = 0;
    if (to->fresh) { image_barrier(to->img, 0); to->fresh = 0; }
    memory_barrier();
    VkImageSubresourceLayers l = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    s32 W = d1_render_width(), H = d1_render_height();
    VkImageBlit c = {l, {{0, 0, 0}, {g_up.from ? W : (s32)w, g_up.from ? H : (s32)h, 1}}, l, {{0, 0, 0}, {W, H, 1}}};
    if ((s32)to->w >= W && (s32)to->h >= H)
        vkCmdBlitImage(D.cb, g_up.from ? g_up.big.img : from->img, VK_IMAGE_LAYOUT_GENERAL, to->img, VK_IMAGE_LAYOUT_GENERAL, 1, &c, g_up.from ? VK_FILTER_NEAREST : VK_FILTER_LINEAR);
    memory_barrier();
    to->gen++;
    to->wstamp = ++D.wctr;
}
static int up_bias(u32 w) {  // D1_UPSCALE_MIP: another number than AMD's, 0 for none
    static float asked = 1;
    if (asked == 1) { const char* e = getenv("D1_UPSCALE_MIP"); asked = e && *e ? fminf((float)atof(e), 0) : 2; }
    return (int)(256 * (asked <= 0 ? asked : d1_up_mip_bias(w, (u32)d1_render_width())));
}
void d1_draw_upscale(const D1UpMark* m) {
    if (!D.ok) return;
    const u32 w = m->size >> 16, h = m->size & 0xFFFF;
    int kind = d1_upscale_kind();
    pthread_mutex_lock(&D.m);
    __atomic_store_n(&g_holder, thread_id(), __ATOMIC_RELAXED);
    g_up.from = g_up.to = 0;
    g_up.used = 0;
    if (m->what == D1_UP_AA) {
        if (g_up.aa.what) d1_up_picture_missed();  // the last frame had no scaling
        g_up.aa = *m;
        g_up_aa_done = 0;
        goto out;
    }
    const char* why = NULL;
    static const char* said;
    D1UpMark aa = g_up.aa;
    g_up.aa.what = 0;
    g_up_bias = 0;
    if ((m->what != D1_UP_SCALE && m->what != D1_UP_PLAIN) || !w || !h) goto out;
    // (with nothing drawn where the anti-aliasing should have put it, the scene is still where it was before)
    u32 at = aa.what && aa.to == m->color && !g_up_aa_done ? aa.color : m->color;
    g_up.to = (u64)m->to << 8;
    g_up.small = (u64)at << 8;
    g_up.w = w;
    g_up.h = h;
    if (m->what == D1_UP_PLAIN) { d1_up_picture_missed(); goto out; }
    if (kind == D1_UP_OFF) goto out;
    begin_batch();
    if (!D.recording) goto out;
    Target *color = up_target(at, 0, w, h), *depth = aa.what && aa.to == m->color ? up_target(aa.depth, 1, w, h) : NULL;
    if (!color) why = "the finished scene isn't among what was drawn";
    else {
        D1UpTarget c = {color->img, color->view, color->fmt, color->w, color->h}, z = {0};
        if (depth) z = (D1UpTarget){depth->img, depth->view, depth->fmt, depth->w, depth->h, depth->sview, D.ph_uview};
        else if (d1_up_temporal(kind)) why = "the scene's depth isn't among what was drawn: FSR 1 for this frame";
        end_rendering();
        memory_barrier();
        gp_copy(13);
        if (d1_up_picture(D.cb, kind, &c, depth ? &z : NULL, w, h, (u32)d1_render_width(), (u32)d1_render_height(), aa.cam, &g_up.big)) g_up.from = (u64)m->color << 8;
        if (d1_up_temporal(kind) && depth) g_up_bias = up_bias(w);
        gp_mark(0);
        D.bar_tail = 0;
        memory_barrier();
        rec_reset(&g_rec, D.cb);  // it bound things of its own
    }
    if (why && why != said) d1_log("[up] %s", why);
    if (why) said = why;
out:
    __atomic_store_n(&g_holder, 0, __ATOMIC_RELAXED);
    pthread_mutex_unlock(&D.m);
}

static VkImageView texture_view(const GcnResource* r, const u32 t[8]) {
    if (g_cap_on) note_texture(r->type, t);
    u32 type = r->type;
    int ph = type == 8 ? 0 : type == 10 ? 2 : type == 11 ? 3 : type == 12 ? 4 : type == 13 ? 5 : 1;
    if (ph == 1) {
        u64 base = ((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8;
        Target* tg = sampled_target(base, t);
        if (tg) tg->sampled = D.draws + 1;
        if (g_up.from && base == g_up.from && (!tg || !tg->depth)) { g_up.used = 1; return up_view(t[3], tg ? tg->swap : 0); }
        if (tg && !tg->fresh) sample_sync(tg);
        if (tg && !tg->fresh) {
            g_self_on = g_self_draw && self_read_copy() && !tg->depth && tg->layers <= 1 && self_is_col(tg);
            VkImageView v = target_swizzled(tg, target_region_view(tg, (t[2] & 0x3fff) + 1, ((t[2] >> 14) & 0x3fff) + 1), t[3]);
            g_self_on = 0;
            return v;
        }
    }
    if (ph == 0 || ph == 4) {  // 1D (array) over a render target's memory
        u64 base = ((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8;
        Target* tg = find_target(base);
        if (tg) tg->sampled = D.draws + 1;
        if (tg && !tg->fresh) {
            VkImageView v = target_row_view(tg, t, ph == 4);
            if (v) return v;
        }
    }
    if (ph == 2) {
        u64 base = ((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8;
        Target* tg = find_target(base);
        if (tg) tg->sampled = D.draws + 1;
        if (tg && !tg->fresh && !tg->depth && tg->layers > 1) {
            VkImageView v = target_volume_view(tg, (t[4] & 0x1fff) + 1);
            if (v) return v;
        }
    }
    if (ph == 1 && ((t[3] >> 20) & 0x1f) == 0 && ((t[1] >> 20) & 0x3f) == 1) {
        // an 8-bit view of a depth surface: the stencil buffer, read as unsigned integers
        u64 base = (((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8) & ((1ull << 40) - 1);
        // several depth targets (one per size) can share the address: the newest is the live one
        Target* best = NULL;
        for (int i = 0; i < D.ntg; i++)
            if (D.tg[i].depth && D.tg[i].saddr == base && D.tg[i].sview && !D.tg[i].fresh && r->is_int && (!best || D.tg[i].stamp > best->stamp))
                best = &D.tg[i];
        if (best) {
            best->sampled = D.draws + 1;
            sample_sync(best);
            VkImageView v = stencil_copy_view(best);
            return v ? v : best->sview;
        }
    }
    VkImageView v = texture_upload_view(t, type);
    if (!v && r->is_int && ph == 1 && D.ph_uview) return D.ph_uview;
    return v ? v : D.ph_view[ph];
}

// ------------------------------------------------------------------------------------------
static float f32(u32 v) { float f; memcpy(&f, &v, 4); return f; }

// pass: same targets keep the current rendering scope
static int res_raised(void) {
    static int on = -1;
    if (on < 0) on = (d1_render_height() > 1080 || d1_render_width() > 1920) && !getenv("D1_NO_DEPTH_GROW");
    return on;
}
static VkRect2D depth_clear_rect(const u32* ctx, VkExtent2D extent) {
    // only inside the scissors (screen, window, generic), as the clearing draw would
    s32 x0 = 0, y0 = 0, x1 = (s32)extent.width, y1 = (s32)extent.height;
    const u32 sc[3][2] = {{ctx[0x00C], ctx[0x00D]}, {ctx[0x081], ctx[0x082]}, {ctx[0x090], ctx[0x091]}};
    for (int q = 0; q < 3; q++) {
        s32 a0 = sc[q][0] & 0x7fff, b0 = (sc[q][0] >> 16) & 0x7fff, a1 = sc[q][1] & 0x7fff, b1 = (sc[q][1] >> 16) & 0x7fff;
        if (q == 1 && !(sc[q][0] >> 31)) continue;  // window scissor without WINDOW_OFFSET_DISABLE: skip (offset unknown here)
        if (!a1 && !b1) continue;  // unset
        if (a0 > x0) x0 = a0;
        if (b0 > y0) y0 = b0;
        if (a1 < x1) x1 = a1;
        if (b1 < y1) y1 = b1;
    }
    if (x1 <= x0 || y1 <= y0) { x0 = y0 = 0; x1 = y1 = 0; }
    return (VkRect2D){{x0, y0}, {(u32)(x1 - x0), (u32)(y1 - y0)}};
}

static int full_clear_rect(VkRect2D rect, VkExtent2D extent) {
    return !rect.offset.x && !rect.offset.y && rect.extent.width == extent.width && rect.extent.height == extent.height;
}

// Fold a full clear into the first use of each cleared aspect. Leave the
// other aspect intact, including stencil when a masked clear needs a draw.
static void depth_load_clear(VkRenderingAttachmentInfo* da, VkRenderingAttachmentInfo* sa, VkClearAttachment* cl) {
    if (cl->aspectMask & VK_IMAGE_ASPECT_DEPTH_BIT) {
        da->loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        da->clearValue = cl->clearValue;
    }
    if (cl->aspectMask & VK_IMAGE_ASPECT_STENCIL_BIT) {
        sa->loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        sa->clearValue = cl->clearValue;
    }
    cl->aspectMask = 0;
}

// Only the first few draws of passes which actually split need copying.
// A stale hint expires on use. Even a perfect match cannot authorize a
// barrier or copy: that always comes from the incoming draw's live bindings.
static void plan_pass_start(Target* output, VkPipeline pipe, int load_clear) {
    pass_start.output = NULL;
    pass_start.pending = 0;
    pass_start.limit = 0;
    pass_start.merged_ndraw = ~0ull;
    if (!D.merge_passes || g_cap_on || g_gp.mode || !output) return;
    pass_start.output = output;
    pass_start.pipe = pipe;
    pass_start.first_draw = D.slot[D.cur].ndraw;
    pass_start.start_draw = D.draws;
    if (pipe && pipe == output->split_pipe) {
        pass_start.limit = output->split_after;
        output->split_pipe = VK_NULL_HANDLE;
        D.pass_prefixes++;
    }
    if (pass_wait_on() && pass_start.limit < PASS_WAIT) pass_start.limit = PASS_WAIT;
    pass_start.pending = load_clear || pass_start.limit;
}

static inline void prepare_pass_draw(void) {
    if (__builtin_expect(pass_start.pending, 0) &&
        (queued_draws >= pass_start.limit || g_cap_on || g_gp.mode))
        issue_pass_commands();
}

// Can a draw to these targets go into the open pass?
static int pass_matches(Target* const* col, const u32* slice, const Target* dep) {
    if (!D.rendering || memcmp(D.pass_color, col, sizeof D.pass_color) || memcmp(D.pass_slice, slice, sizeof D.pass_slice) || D.pass_depth != dep ||
        (!lazy_barrier() && D.pass_pend && D.bar_sync != g_sync)) return 0;  // the game flushed: what earlier passes drew must be visible now
    if (dep) return 1;
    u32 w = 16384, h = 16384;  // without depth the render area depends on dep_clamp
    for (int i = 0; i < 8; i++) if (col[i]) { if (col[i]->w < w) w = col[i]->w; if (col[i]->h < h) h = col[i]->h; }
    if (D.dep_clamp) { if (D.dep_clamp->w < w) w = D.dep_clamp->w; if (D.dep_clamp->h < h) h = D.dep_clamp->h; }
    return w == D.pass_extent.width && h == D.pass_extent.height;
}

static void ensure_pass(Target* const* col, const u32* slice, Target* dep, VkClearAttachment* load_clear, VkPipeline pipe) {
    if (pass_matches(col, slice, dep)) return;
    end_pass();
    Target* size = dep ? dep : (Target*)D.dep_clamp;  // the depth surface whose size cuts the pass
    if (size && res_raised()) {
        // With a raised render resolution, a depth buffer the game still sizes for 1080p would cut
        // every pass it is in down to its size: make our image of it as large as the colour
        u32 cw = 0, ch = 0;
        for (int i = 0; i < 8; i++) if (col[i]) { if (col[i]->w > cw) cw = col[i]->w; if (col[i]->h > ch) ch = col[i]->h; }
        if ((cw > size->w || ch > size->h) && cw >= 1024) {
            grow_extent(size, cw > size->w ? cw : size->w, ch > size->h ? ch : size->h);
            D.depth_grown++;
        }
    }
    for (int i = 0; i < 8; i++)
        if (col[i] && col[i]->fresh) { image_barrier(col[i]->img, 0); col[i]->fresh = 0; }
    if (dep && dep->fresh) { image_barrier(dep->img, 1); dep->fresh = 0; }
    VkRenderingAttachmentInfo ca[8];
    u32 nca = 0, rw = 16384, rh = 16384;
    for (int i = 0; i < 8; i++) {
        memset(&ca[i], 0, sizeof ca[i]);
        ca[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        if (!col[i]) continue;
        ca[i].imageView = col[i]->layers > 1 ? col[i]->lview[slice[i]] : col[i]->view;
        ca[i].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        ca[i].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        ca[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        nca = i + 1;
        if (col[i]->w < rw) rw = col[i]->w;
        if (col[i]->h < rh) rh = col[i]->h;
    }
    VkRenderingAttachmentInfo da = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    VkRenderingAttachmentInfo sa = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    if (dep) {
        VkImageView dv = dep->aview ? dep->aview : dep->view;
        da.imageView = dv;
        da.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        da.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        if (dep->aview) {
            sa.imageView = dv;
            sa.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
            sa.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
            sa.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        }
        if (load_clear) depth_load_clear(&da, &sa, load_clear);
    }
    if (size) {
        if (size->w < rw) rw = size->w;
        if (size->h < rh) rh = size->h;
    }
    {   // a pass whose attachments differ in size draws only where all of them overlap
        static int logged;
        u32 cw = 0, ch = 0;
        for (int i = 0; i < 8; i++) if (col[i]) { if (col[i]->w > cw) cw = col[i]->w; if (col[i]->h > ch) ch = col[i]->h; }
        if (logged < 20 && (cw > rw || ch > rh) && rw >= 256) {
            logged++;
            d1_log("[target] pass cut to %ux%u: colour up to %ux%u, depth %s %ux%u", rw, rh, cw, ch, dep ? "" : "(none)", dep ? dep->w : 0, dep ? dep->h : 0);
        }
    }
    Target* out = nca ? col[nca - 1] : dep;
    int texture_restart = out && out == D.pass_restart_out;
    D.pass_restart_out = NULL;
    // A restart can have the same first pipeline. Leave its hint for the
    // next occurrence of the original pass, not the tail we just split off.
    plan_pass_start(out, texture_restart ? VK_NULL_HANDLE : pipe, load_clear != NULL);
    VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, NULL, 0, {{0, 0}, {rw, rh}}, 1, 0, nca, ca, dep ? &da : NULL, dep && dep->aview ? &sa : NULL};
    if (g_gp.mode) {
        GpKey q = {.w = rw, .h = rh, .ncol = (int)nca, .dfmt = dep ? dep->fmt : 0};
        for (u32 i = nca; i-- > 0;) if (col[i]) { q.id[0] = col[i]->addr; q.fmt = col[i]->fmt; }
        q.id[1] = dep ? dep->addr : 0; q.id[2] = nca;
        g_gp_pass = gp_key(&q);
        gp_mark(g_gp_pass);
        gp_stats_begin(g_gp_pass);
    }
    pass_start.held = !pass_start.pending && par_pass();
    if (pass_start.pending || pass_start.held) copy_rendering(&pass_start.info, pass_start.color, &pass_start.depth, &pass_start.stencil, &ri);
    else vkCmdBeginRendering(D.cb, &ri);
    for (int i = 0; i < 8; i++) pass_start.cfmt[i] = col[i] ? col[i]->fmt : VK_FORMAT_UNDEFINED;
    pass_start.dfmt = dep ? dep->fmt : VK_FORMAT_UNDEFINED;
    g_par.first = g_par.ncb;
    D.rendering = 1;
    D.bar_tail = 0;
    memcpy(D.pass_color, col, sizeof D.pass_color);
    memcpy(D.pass_slice, slice, sizeof D.pass_slice);
    D.pass_depth = dep;
    D.pass_sync = g_sync;
    D.pass_extent = (VkExtent2D){rw, rh};
}

// GCN stencil ops: KEEP ZERO ONES REPLACE_TEST REPLACE_OP ADD_CLAMP SUB_CLAMP INVERT ADD_WRAP SUB_WRAP
// AND OR XOR NAND NOR XNOR. Vulkan has one reference value, used both for the test and for REPLACE;
// GCN can replace with a separate op value, which is used when the draw replaces with it.
static VkStencilOp stencil_op(u32 op, u32 refmask) {
    (void)refmask;
    switch (op) {
    case 1: return VK_STENCIL_OP_ZERO;
    case 2: case 3: case 4: return VK_STENCIL_OP_REPLACE;
    case 5: return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
    case 6: return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
    case 7: return VK_STENCIL_OP_INVERT;
    case 8: return VK_STENCIL_OP_INCREMENT_AND_WRAP;
    case 9: return VK_STENCIL_OP_DECREMENT_AND_WRAP;
    default: return VK_STENCIL_OP_KEEP;
    }
}
static u32 stencil_ref(u32 ops, u32 refmask) {
    for (int i = 0; i < 3; i++) {
        u32 op = (ops >> (4 * i)) & 15;
        if (op == 4) return refmask >> 24;  // REPLACE_OP: the op value
        if (op == 2) return 0xff;           // ONES
    }
    return refmask & 0xff;  // the test value
}

// Shaders' table loads read a per-draw copy (GcnFlat) whenever the shadow buffer is there.
int d1_draw_flatten(void) { return D.sh_ok; }
// The per-draw block of a stage's flattened loads (GcnFlat): read now, as the command processor
// sees memory at this point. Returns its guest address (0 if the shader has none).
// The last block made for a shader in this batch: when the next draw's loads read the same
// values, it reuses that block (and the buffer copies already made for it).
static struct { const ShaderEnt* e; u64 batch, ga, dgen, mgen; u32* raw; u32 cap; } g_fc[4096];  // mgen: the maps its device addresses are of
static u32 g_flat_tmp[4096];
static void dyn_apply(Rec* r, const DynState* n) {
    DynState* o = &r->dyn;
    int all = !r->dyn_ok;
    u64 before = r->dyn_sets;
#define CH(f) (all || memcmp(&o->f, &n->f, sizeof n->f))
    if (CH(vp)) { vkCmdSetViewport(r->cb, 0, 1, &n->vp); r->dyn_sets++; }
    if (CH(sc)) { vkCmdSetScissor(r->cb, 0, 1, &n->sc); r->dyn_sets++; }
    if (CH(cull)) { vkCmdSetCullMode(r->cb, n->cull); r->dyn_sets++; }
    if (CH(front)) { vkCmdSetFrontFace(r->cb, (VkFrontFace)n->front); r->dyn_sets++; }
    if (CH(topo)) { vkCmdSetPrimitiveTopology(r->cb, (VkPrimitiveTopology)n->topo); r->dyn_sets++; }
    if (CH(restart)) { vkCmdSetPrimitiveRestartEnable(r->cb, n->restart); r->dyn_sets++; }
    if (CH(dte)) { vkCmdSetDepthTestEnable(r->cb, n->dte); r->dyn_sets++; }
    if (CH(dwe)) { vkCmdSetDepthWriteEnable(r->cb, n->dwe); r->dyn_sets++; }
    if (CH(dcop)) { vkCmdSetDepthCompareOp(r->cb, (VkCompareOp)n->dcop); r->dyn_sets++; }
    if (d1vk_depth_bounds()) {
        if (CH(dbt)) { vkCmdSetDepthBoundsTestEnable(r->cb, n->dbt); r->dyn_sets++; }
        if (n->dbt && (all || o->dlo != n->dlo || o->dhi != n->dhi || !o->dbt)) { vkCmdSetDepthBounds(r->cb, n->dlo, n->dhi); r->dyn_sets++; }
    }
    if (CH(bias)) { vkCmdSetDepthBias(r->cb, n->bias[0], n->bias[1], n->bias[2]); r->dyn_sets++; }
    if (CH(blend_const)) { vkCmdSetBlendConstants(r->cb, n->blend_const); r->dyn_sets++; }
    if (CH(sten)) { vkCmdSetStencilTestEnable(r->cb, n->sten); r->dyn_sets++; }
    for (int f = 0; f < 2; f++) {
        VkStencilFaceFlags face = f ? VK_STENCIL_FACE_BACK_BIT : VK_STENCIL_FACE_FRONT_BIT;
        if (CH(sop[f])) { vkCmdSetStencilOp(r->cb, face, n->sop[f][0], n->sop[f][1], n->sop[f][2], (VkCompareOp)n->sop[f][3]); r->dyn_sets++; }
        if (CH(cmask[f])) { vkCmdSetStencilCompareMask(r->cb, face, n->cmask[f]); r->dyn_sets++; }
        if (CH(wmask[f])) { vkCmdSetStencilWriteMask(r->cb, face, n->wmask[f]); r->dyn_sets++; }
        if (CH(ref[f])) { vkCmdSetStencilReference(r->cb, face, n->ref[f]); r->dyn_sets++; }
    }
#undef CH
#ifdef VK_EXT_extended_dynamic_state3
    if (D.eds3_ok) {
        if (all) memset(&r->eds3, 0, sizeof r->eds3);
        u32 nc = n->eds3_ncolor;
        if (nc > 0) {
            u8 need = (u8)((1u << nc) - 1u);
            u32 cmask = (nc == 8) ? ~0u : ((1u << (nc * 4)) - 1u);
            if ((r->eds3.wmask_valid & need) != need || ((r->eds3.tmask ^ n->eds3_tmask) & cmask) != 0) {
                VkColorComponentFlags masks[8];
                for (u32 i = 0; i < nc; i++)
                    masks[i] = (VkColorComponentFlags)((n->eds3_tmask >> (i * 4)) & 0xfu);
                D.eds3.color_write_mask(r->cb, 0, nc, masks);
                r->eds3.tmask = (r->eds3.tmask & ~cmask) | (n->eds3_tmask & cmask);
                r->eds3.wmask_valid |= need;
                r->dyn_sets++;
            }
            u8 en_bits = 0;
            for (u32 i = 0; i < nc; i++)
                if (n->eds3_blend[i] & (1u << 30)) en_bits |= (u8)(1u << i);
            if ((r->eds3.en_valid & need) != need || ((r->eds3.en_bits ^ en_bits) & need) != 0) {
                VkBool32 enables[8];
                for (u32 i = 0; i < nc; i++)
                    enables[i] = (en_bits & (1u << i)) ? VK_TRUE : VK_FALSE;
                D.eds3.color_blend_enable(r->cb, 0, nc, enables);
                r->eds3.en_bits = (u8)((r->eds3.en_bits & ~need) | (en_bits & need));
                r->eds3.en_valid |= need;
                r->dyn_sets++;
            }
            int eq_diff = (r->eds3.eq_valid & need) != need;
            if (!eq_diff) {
                for (u32 i = 0; i < nc; i++) {
                    if ((en_bits & (1u << i)) && r->eds3.eq[i] != n->eds3_blend[i]) {
                        eq_diff = 1;
                        break;
                    }
                }
            }
            if (eq_diff) {
                VkColorBlendEquationEXT eqs[8];
                for (u32 i = 0; i < nc; i++) {
                    fill_blend_eq(&eqs[i], n->eds3_blend[i]);
                    r->eds3.eq[i] = n->eds3_blend[i];
                }
                D.eds3.color_blend_equation(r->cb, 0, nc, eqs);
                r->eds3.eq_valid |= need;
                r->dyn_sets++;
            }
        }
    }
#endif
    // depth bounds keep their old values while the test is off: remember the ones last set
    float dlo = o->dlo, dhi = o->dhi;
    *o = *n;
    if (!n->dbt && !all) { o->dlo = dlo; o->dhi = dhi; }
    r->dyn_ok = 1;
    if (r->dyn_sets == before) r->dyn_skips++;
}

typedef struct {
    VkPipeline pipe;
    VkDescriptorSet set;
    u32 push_size;
    u8 push[GCN_PUSH_SIZE];
    DynState state;
    int indexed;
    VkBuffer ibuf;
    u64 ioff;
    VkIndexType itype;
    u32 count, inst;
    int clear;  // not a draw: cl over cr
    VkClearAttachment cl;
    VkClearRect cr;
    u32 probe;  // 1 + the query that counts its samples, 0: none
} QueuedDraw;

// Light probes. Before the game draws the flare of the sun or a lamp it draws a small disc at the light, asks for the number of
// samples drawn before and after it, and some frames later grades the flare by the difference. Unanswered, there is no flare.
// The counts are one u64 for each of the 8 render backends, 16 bytes apart, bit 63 = valid; "before" at a block, "after" at +8.
// Here the first backend carries the whole count (method: Project Golden Age's occlusion queries).
enum { PROBES = 256 };
#define PROBE_VALID (1ull << 63)
static struct {
    VkQueryPool pool;
    int tried;
    u32 next;                 // the query to use next
    u64 at[PROBES];           // where its count goes, 0: free, 1: nowhere any more
    u64 block;                // the open probe
    u32 used;                 // 1 + its query, once something was drawn
    u64 asked, counted, seen, dropped;
} g_probe;
static void probes_collect(void) {
    if (!g_probe.pool) return;
    for (u32 q = 0; q < PROBES; q++) {
        u64 n, a = g_probe.at[q];
        if (!a) continue;
        if (vkGetQueryPoolResults(D.dev, g_probe.pool, q, 1, 8, &n, 8, VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) continue;
        g_probe.at[q] = 0;
        vkResetQueryPool(D.dev, g_probe.pool, q, 1);
        // The game clears the block once more after it has sent the commands, so the whole answer is written here. Not if the
        // memory was given to something else meanwhile: then it holds more than cleared counts.
        volatile u64* v = (volatile u64*)(a & ~15ull);
        int ours = a != 1 && d1_mem_valid(a & ~15ull, 128);
        for (int i = 0; ours && i < 16; i++) ours = !v[i] || v[i] == PROBE_VALID;
        if (!ours) { g_probe.dropped++; continue; }
        for (int i = 15; i >= 0; i--) v[i] = PROBE_VALID | (i == 1 ? n : 0);
        g_probe.counted++;
        g_probe.seen += n != 0;
    }
}
void d1_draw_probe(u64 addr) {
    pthread_mutex_lock(&D.m);
    if (!g_probe.tried && D.ok) {
        g_probe.tried = 1;
        const char* e = getenv("D1_LIGHT_PROBES");
        VkQueryPoolCreateInfo qi = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, NULL, 0, VK_QUERY_TYPE_OCCLUSION, PROBES};
        if ((e && !strcmp(e, "0")) || !d1vk_sample_counts() || vkCreateQueryPool(D.dev, &qi, NULL, &g_probe.pool)) g_probe.pool = VK_NULL_HANDLE;
        else vkResetQueryPool(D.dev, g_probe.pool, 0, PROBES);
        d1_log("[draw] light probes: %s", g_probe.pool ? "counted" : "off (no flares)");
    }
    u64 block = addr & ~15ull;
    if (!g_probe.pool || !d1_mem_valid(block, 128)) goto out;
    volatile u64* v = (volatile u64*)block;
    if (!(addr & 8)) {
        for (u32 q = 0; q < PROBES; q++) if (g_probe.at[q] == block + 8) g_probe.at[q] = 1;  // asked again before the answer: not wanted
        if (g_probe.block && g_probe.used) g_probe.at[g_probe.used - 1] = 1;  // the one before was never closed
        for (int i = 0; i < 16; i += 2) v[i] = PROBE_VALID;
        g_probe.block = block;
        g_probe.used = 0;
        g_probe.asked++;
        probes_collect();
    } else {
        int open = g_probe.block == block;
        for (int i = 3; i < 16; i += 2) v[i] = PROBE_VALID;
        v[1] = open && g_probe.used ? 0 : PROBE_VALID;
        if (open && g_probe.used) g_probe.at[g_probe.used - 1] = block + 8;
        g_probe.block = 0;
    }
out:
    pthread_mutex_unlock(&D.m);
}
// The query for the draw being recorded, 0 for most.
static u32 probe_take(void) {
    if (!g_probe.block || g_probe.used) return 0;
    u32 q = g_probe.next;
    if (g_probe.at[q]) return 0;  // the GPU is 256 probes behind: this one counts as hidden
    g_probe.next = (q + 1) % PROBES;
    return g_probe.used = q + 1;
}
typedef struct DrawRun {
    QueuedDraw q[DRAW_QUEUE_STEP];
    unsigned n;
    // for a worker:
    Slot* sl;
    u32 at;  // its command buffer's place in g_par.cb
    VkFormat color[8], depth, stencil;
    u32 ncolor;
    _Atomic int busy;  // handed over and not recorded yet
} DrawRun;
static DrawRun g_runs[2 * RP_THREADS + 2];
static DrawRun* g_run = g_runs;  // the one being filled
_Static_assert(sizeof g_runs[0].q <= 512 * 1024, "deferred draw storage exceeds 512 KiB");

static inline void record_draw(Rec* r, VkPipeline pipe, VkDescriptorSet set, const void* push, u32 push_size,
                               const DynState* state, int indexed, VkBuffer ibuf, u64 ioff,
                               VkIndexType itype, u32 count, u32 inst) {
    if (pipe != r->bound.pipe || !bind_cache()) { vkCmdBindPipeline(r->cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe); r->bound.pipe = pipe; }
    else r->binds_skipped++;
    if (set != r->bound.set || !bind_cache()) {
        vkCmdBindDescriptorSets(r->cb, VK_PIPELINE_BIND_POINT_GRAPHICS, D.pl, 0, 1, &set, 0, NULL);
        r->bound.set = set;
    } else r->binds_skipped++;
    vkCmdPushConstants(r->cb, D.pl, VK_SHADER_STAGE_ALL_GRAPHICS, 0, push_size, push);
    dyn_apply(r, state);
    if (indexed) {
        // bound from its start and reached by the first index, so meshes in one buffer need no bind each
        u32 isize = itype == VK_INDEX_TYPE_UINT32 ? 4 : 2, first = 0;
        if (bind_cache() && !(ioff % isize) && ioff / isize <= 0xffffffffu - count) { first = (u32)(ioff / isize); ioff = 0; }
        if (ibuf != r->bound.ib || ioff != r->bound.ioff || itype != r->bound.itype || !bind_cache()) {
            vkCmdBindIndexBuffer(r->cb, ibuf, ioff, itype);
            r->bound.ib = ibuf; r->bound.ioff = ioff; r->bound.itype = itype;
        } else r->binds_skipped++;
        vkCmdDrawIndexed(r->cb, count, inst, first, 0, 0);
    } else {
        vkCmdDraw(r->cb, count, inst, 0, 0);
    }
}

static void record_run(Rec* r, const DrawRun* run) {
    for (unsigned i = 0; i < run->n; i++) {
        const QueuedDraw* q = &run->q[i];
        if (q->clear) vkCmdClearAttachments(r->cb, 1, &q->cl, 1, &q->cr);
        else {
            if (q->probe) vkCmdBeginQuery(r->cb, g_probe.pool, q->probe - 1, VK_QUERY_CONTROL_PRECISE_BIT);
            record_draw(r, q->pipe, q->set, q->push, q->push_size, &q->state,
                        q->indexed, q->ibuf, q->ioff, q->itype, q->count, q->inst);
            if (q->probe) vkCmdEndQuery(r->cb, g_probe.pool, q->probe - 1);
        }
    }
}
static void drain_draws(void) {
    if (pass_start.pending) D.pass_prefix_draws += queued_draws;
    begin_pending_pass();
    g_run->n = queued_draws;
    record_run(&g_rec, g_run);
    queued_draws = 0;
}

// ------------------------------------------------------------------------------------------
// Recording long passes on several threads (D1_DRAW_RECORD_THREADS). The drawing thread does everything whose order
// matters as before: targets, barriers, uploads, descriptor sets, reads of game memory. What is left of a draw is a
// QueuedDraw, all values. In a pass that gets long, runs of these go to workers, each into a secondary command buffer.
//   - A pass is opened "held": nothing of it is in D.cb yet. If it ends short, it is recorded into D.cb there and then.
//   - Else D.cb ends before the pass, and the batch goes on in further command buffers (Slot.piece): one with the pass
//     (only the secondaries, put in when the batch is submitted: they must be finished by then), one for what follows.
// The GPU gets the same commands in the same order in the same submission. A batch is submitted only after rp_join, so
// what draws use lives as long as without the workers.
static void par_run(int worker, void* job) {
    DrawRun* run = job;
    typeof(run->sl->rec[0])* own = &run->sl->rec[worker];
    if (own->used == own->n) {
        u32 n = own->n ? own->n * 2 : 8;
        VkCommandBuffer* cb = realloc(own->cb, n * sizeof *cb);
        VkCommandBufferAllocateInfo ai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, own->pool, VK_COMMAND_BUFFER_LEVEL_SECONDARY, n - own->n};
        VkResult r = cb ? vkAllocateCommandBuffers(D.dev, &ai, cb + own->n) : VK_ERROR_OUT_OF_HOST_MEMORY;
        if (r) d1_gpu_gone("making command buffers for the recording threads", r);
        own->cb = cb;
        own->n = n;
    }
    Rec rec = {0};
    rec_reset(&rec, own->cb[own->used++]);
    VkCommandBufferInheritanceRenderingInfo ri = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_RENDERING_INFO, NULL, 0, 0, run->ncolor, run->color,
                                                  run->depth, run->stencil, VK_SAMPLE_COUNT_1_BIT};
    VkCommandBufferInheritanceInfo ii = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO, .pNext = &ri};
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL,
                                   VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT | VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT, &ii};
    vkBeginCommandBuffer(rec.cb, &bi);
    record_run(&rec, run);
    VkResult r = vkEndCommandBuffer(rec.cb);
    if (r) d1_gpu_gone("recording draws", r);
    g_par.cb[run->at] = rec.cb;
    atomic_fetch_add_explicit(&g_par.dyn_sets, rec.dyn_sets, memory_order_relaxed);
    atomic_fetch_add_explicit(&g_par.dyn_skips, rec.dyn_skips, memory_order_relaxed);
    atomic_fetch_add_explicit(&g_par.binds_skipped, rec.binds_skipped, memory_order_relaxed);
    atomic_store_explicit(&run->busy, 0, memory_order_release);
}
// The queued draws of the held pass go to a worker.
static void par_send(void) {
    if (!queued_draws) return;
    if (g_par.ncb == g_par.cap) {
        rp_join(&g_par.pool);  // workers write into it
        g_par.cap = g_par.cap ? g_par.cap * 2 : 256;
        g_par.cb = realloc(g_par.cb, g_par.cap * sizeof *g_par.cb);
        if (!g_par.cb) d1_gpu_gone("making room for command buffers", VK_ERROR_OUT_OF_HOST_MEMORY);
    }
    DrawRun* run = g_run;
    run->n = queued_draws;
    run->sl = &D.slot[D.cur];
    run->at = g_par.ncb++;
    run->ncolor = pass_start.info.colorAttachmentCount;
    memcpy(run->color, pass_start.cfmt, sizeof run->color);
    run->depth = pass_start.dfmt;
    run->stencil = pass_start.info.pStencilAttachment ? pass_start.dfmt : VK_FORMAT_UNDEFINED;
    g_par.runs++;
    g_par.draws += queued_draws;
    queued_draws = 0;
    atomic_store_explicit(&run->busy, 1, memory_order_relaxed);
    rp_put(&g_par.pool, run);
    // There are more runs than workers: when none is free, one is waiting (or just taken) and this thread records it.
    for (int i = 0;; i = (i + 1) % (int)(sizeof g_runs / sizeof g_runs[0])) {
        if (!atomic_load_explicit(&g_runs[i].busy, memory_order_acquire)) { g_run = &g_runs[i]; return; }
        if (i == sizeof g_runs / sizeof g_runs[0] - 1) rp_help(&g_par.pool);
    }
}
static VkCommandBuffer piece_begin(void) {
    Slot* sl = &D.slot[D.cur];
    VkCommandBuffer* cb = &sl->piece[sl->npiece++];
    if (!*cb) {
        VkCommandBufferAllocateInfo ai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, sl->pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
        VkResult r = vkAllocateCommandBuffers(D.dev, &ai, cb);
        if (r) d1_gpu_gone("making a command buffer", r);
    }
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    vkBeginCommandBuffer(*cb, &bi);
    return *cb;
}
// Ends the open pass, held or not. D.cb may be another one afterwards.
static void close_pass(void) {
    g_was_pass = 1;
    issue_pass_commands();
    if (pass_start.held && g_par.ncb != g_par.first) {
        par_send();
        typeof(g_par.pass[0])* p = &g_par.pass[g_par.npass++];
        copy_rendering(&p->info, p->color, &p->depth, &p->stencil, &pass_start.info);
        p->info.flags |= VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT;
        p->first = g_par.first;
        p->n = g_par.ncb - g_par.first;
        g_par.passes++;
        vkEndCommandBuffer(D.cb);
        piece_begin();  // the pass: par_finish fills it
        rec_reset(&g_rec, D.cb = piece_begin());
    } else {
        if (pass_start.held) { vkCmdBeginRendering(D.cb, &pass_start.info); drain_draws(); }
        vkCmdEndRendering(D.cb);
    }
    pass_start.held = 0;
}
// Before the batch is submitted: all runs recorded, and the passes made of them.
static void par_finish(void) {
    if (!g_par.npass) return;
    u64 t0 = now_ns();
    rp_join(&g_par.pool);
    g_par.join_ns += now_ns() - t0;
    for (int i = 0; i < g_par.npass; i++) {
        typeof(g_par.pass[0])* p = &g_par.pass[i];
        VkCommandBuffer cb = D.slot[D.cur].piece[2 * i];
        vkCmdBeginRendering(cb, &p->info);
        vkCmdExecuteCommands(cb, p->n, g_par.cb + p->first);
        vkCmdEndRendering(cb);
        vkEndCommandBuffer(cb);
    }
    g_par.npass = 0;
    g_par.ncb = 0;
}
// None with up to 4 logical processors, 1 up to 8, otherwise 2. With one a GTX 1050 Ti at 29 fps saved 6 to 15 % of the drawing
// thread's time; a tester's Ryzen 5 9600X had that thread 92 % busy at 50 fps and the card at 65 %.
static void par_init(void) {
    const char *e = getenv("D1_DRAW_RECORD_THREADS"), *ab = getenv("D1_DRAW_RECORD_AB");
    long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
    int want = e ? atoi(e) : ncpu <= 4 ? 0 : ncpu <= 8 ? 1 : 2;
    if (want < 0) want = 0;
    if (want > RP_THREADS) want = RP_THREADS;
    if (!vkCmdExecuteCommands) want = 0;
    for (int i = 0; want && i < NSLOT; i++)
        for (int w = 0; w <= RP_THREADS; w++) {
            VkCommandPoolCreateInfo ci = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL, 0, d1vk_queue_family()};
            if (vkCreateCommandPool(D.dev, &ci, NULL, &D.slot[i].rec[w].pool)) want = 0;
        }
    g_par.n = want ? rp_start(&g_par.pool, want, par_run) : 0;
    g_par.ab = g_par.n && ab && *ab == '1';
    if (g_par.n) d1_log("[record] long passes are recorded on %d more thread%s%s", g_par.n, g_par.n > 1 ? "s" : "", g_par.ab ? ", on and off every 20 s" : "");
    else d1_log("[record] the drawing thread records everything itself");
}
extern u64 d1_flip_count(void);
// At a batch's start: whether it uses the workers.
static void par_batch(void) {
    static int off;
    static u64 t0, cpu0, d0, f0, tid;
    g_par.on = g_par.n && !off && !g_cap_on && !g_gp.mode;
    if (!g_par.ab || (t0 && now_ns() - t0 < 20000000000ull)) return;
    struct timespec c;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &c);
    u64 t = now_ns(), cpu = (u64)c.tv_sec * 1000000000ull + (u64)c.tv_nsec, f = d1_flip_count(), n = D.draws - d0;
    if (t0 && n && tid == thread_id()) {
        d1_log("[record] last %.1f s %s: %.1f fps, %.0f draws/s, the drawing thread's CPU time %.0f ns a draw, %.0f%% of a core", (t - t0) / 1e9,
               off ? "off" : "on", (f - f0) * 1e9 / (t - t0), n * 1e9 / (t - t0), (double)(cpu - cpu0) / n, (cpu - cpu0) * 100.0 / (t - t0));
        off = !off;
        g_par.on = !off && !g_cap_on && !g_gp.mode;
    }
    t0 = t; cpu0 = cpu; d0 = D.draws; f0 = f; tid = thread_id();
}

static void queue_check(void) {
    if (pass_start.held && queued_draws >= PAR_STEP) par_send();
    else if (queued_draws >= DRAW_QUEUE_STEP) drain_draws();
}
static void queue_draw(VkPipeline pipe, VkDescriptorSet set, const void* push, u32 push_size,
                       const DynState* state, int indexed, VkBuffer ibuf, u64 ioff,
                       VkIndexType itype, u32 count, u32 inst) {
    QueuedDraw* q = &g_run->q[queued_draws++];
    q->clear = 0;
    q->probe = probe_take();
    q->pipe = pipe;
    q->set = set;
    q->push_size = push_size;
    memcpy(q->push, push, push_size);
    q->state = *state;
    q->indexed = indexed;
    q->ibuf = ibuf;
    q->ioff = ioff;
    q->itype = itype;
    q->count = count;
    q->inst = inst;
    queue_check();
}
static void queue_clear(const VkClearAttachment* cl, const VkClearRect* cr) {
    QueuedDraw* q = &g_run->q[queued_draws++];
    q->clear = 1;
    q->cl = *cl;
    q->cr = *cr;
    queue_check();
}

// Whether table_read would only copy [a, a+len) from game memory: it is mapped, and no DMA copy into it is still to run.
static int table_plain(u64 a, u64 len) {
    return d1_mem_valid(a, len) && !(d1_split ? pend_hit(a, len) : dma_dst_overlap(a, len));
}
static inline void copy_dwords(u32* to, u64 from, u32 n) {
    const void* p = (const void*)(uintptr_t)from;
    switch (n) {  // what scalar loads read: a fixed size needs no call
    case 1: memcpy(to, p, 4); break;
    case 2: memcpy(to, p, 8); break;
    case 4: memcpy(to, p, 16); break;
    case 8: memcpy(to, p, 32); break;
    default: memcpy(to, p, n * 4ull);
    }
}
static void flat_read(const GcnFlat* f, u64 p, int ok, u32* out) {
    u64 a = p + f->ref.offs[f->ref.nlevels - 1];
    if (ok && d1_mem_valid(a, f->dwords * 4ull)) table_read(a, out, f->dwords * 4ull);
    else memset(out, 0, f->dwords * 4u);  // the GPU would have read the zero page
}
// D1_FLAT_GROUPS=0: each load by itself, to compare.
static int g_flat_groups = -1;
static int flat_groups(void) {
    if (g_flat_groups < 0) { const char* e = getenv("D1_FLAT_GROUPS"); g_flat_groups = !e || strcmp(e, "0"); }
    return g_flat_groups;
}
// The loads of e into blk, a group at a time: its pointers are followed once and its memory is checked once. Where that
// does not say yes for the whole group, each load goes its own way as without groups.
static void flat_read_groups(const ShaderEnt* e, const u32* user, u32* blk) {
    for (int i = 0; i < e->ngroups; i++) {
        const FlatGroup* g = &e->groups[i];
        const GcnFlat *f = &e->flat[g->first], *end = f + g->n;
        int last = f->ref.nlevels - 1, ok = 1;
        u64 p = user[f->ref.user] | (u64)(user[f->ref.user + 1] & 0xff) << 32;
        for (int l = 0; l < last; l++) {
            u64 a = p + f->ref.offs[l], pv = 0;
            if (!(ok = d1_mem_valid(a, 8))) break;
            table_read(a, &pv, 8);
            p = pv & 0xffffffffffull;
        }
        if (ok && table_plain(p + g->lo, g->hi - g->lo))
            for (; f < end; f++) copy_dwords(blk + f->at, p + f->ref.offs[last], f->dwords);
        else
            for (; f < end; f++) flat_read(f, p, ok, blk + f->at);
    }
}
static u64 flat_fill(const ShaderEnt* e, const u32* user) {
    if (!e || !e->nflat || !D.sh_ok) return 0;
    u32 need = (e->flat_dwords * 4 + 63) & ~63u;
    if (e->flat_dwords > 4096) return 0;
    u32* blk = g_flat_tmp;  // the values are read here first
    int grouped = e->ngroups && flat_groups();
    if (grouped) flat_read_groups(e, user, blk);
    // Entries often reach different parts of the same table through the same pointers: the
    // pointers followed are remembered for the rest of this block (same memory, same moment).
    struct { const GcnFlat* f; u64 p; int ok; } chase[8];
    int nchase = 0;
    for (int i = 0; !grouped && i < e->nflat; i++) {
        const GcnFlat* f = &e->flat[i];
        u64 p = user[f->ref.user] | (u64)(user[f->ref.user + 1] & 0xff) << 32;
        int ok = 1;
        if (f->ref.nlevels > 1) {
            int k;
            for (k = 0; k < nchase; k++) {
                const GcnFlat* g = chase[k].f;
                if (g->ref.user != f->ref.user || g->ref.nlevels != f->ref.nlevels) continue;
                int l;
                for (l = 0; l + 1 < f->ref.nlevels && g->ref.offs[l] == f->ref.offs[l]; l++) {}
                if (l + 1 >= f->ref.nlevels) break;
            }
            if (k < nchase) { p = chase[k].p; ok = chase[k].ok; }
            else {
                for (int l = 0; l + 1 < f->ref.nlevels && ok; l++) {
                    u64 a = p + f->ref.offs[l], pv = 0;
                    if (!(ok = d1_mem_valid(a, 8))) break;
                    table_read(a, &pv, 8);
                    p = pv & 0xffffffffffull;
                }
                if (nchase < 8) chase[nchase++] = (typeof(chase[0])){f, p, ok};
            }
        }
        flat_read(f, p, ok, blk + f->at);
    }
    u32 h = (u32)(((uintptr_t)e * 0x9E3779B97F4A7C15ull) >> 52);
    if (d1_split) for (int i = 0; i < e->nvsh; i++) msg_buf(blk + e->vsh[i], BUF_WB);
    else {
        if (g_nwb) for (int i = 0; i < e->nvsh; i++) wb_read_vsharp(blk + e->vsh[i]);
        for (int i = 0; i < e->nvsh; i++) geo_vsharp(blk + e->vsh[i]);
    }
    int direct = d1_draw_direct_vsharp(), queued = direct && d1_split;
    u64 mgen = direct ? d1_gpu_pages_gen() : 0;
    // queued: the recorder writes into the block, and needs the V#s as they are in it: a new one for every draw
    if (!queued && g_fc[h].e == e && g_fc[h].batch == P.batch && g_fc[h].raw && (!g_fc[h].dgen || g_fc[h].dgen == g_dump_gen) && g_fc[h].mgen == mgen &&
        !memcmp(g_fc[h].raw, blk, e->flat_dwords * 4u)) {
        P.flat_reuse++;
        return g_fc[h].ga;
    }
    if ((u64)P.off + need > P.end) { P.flat_bad++; return 0; }
    if (g_fc[h].cap < e->flat_dwords) {
        free(g_fc[h].raw);
        g_fc[h].raw = malloc(e->flat_dwords * 4u);
        g_fc[h].cap = g_fc[h].raw ? e->flat_dwords : 0;
    }
    if (g_fc[h].raw) {
        memcpy(g_fc[h].raw, blk, e->flat_dwords * 4u);
        g_fc[h].e = e; g_fc[h].batch = P.batch;
    } else g_fc[h].e = NULL;
    // The block's place in the shadow buffer is taken first; buffer descriptors in it that point
    // into command-stream memory are then pointed at copies of that memory (and those into
    // table-dump memory, which the game reuses: then this block is only reused while no later
    // dump happened). All of that works on the block here, in ordinary cached memory: the shadow
    // buffer is write-combined, so reading descriptors back out of it cost a quarter of the time
    // spent recording draws (most of it in the first loads of each descriptor).
    u32 at = P.off;
    u64 ga = SHADOW_VA + at;
    P.off += need;
    g_fc[h].ga = ga;
    g_fc[h].dgen = 0;
    g_fc[h].mgen = mgen;
    if (g_nstreams || g_ndumps || d1_draw_direct_vsharp()) {
        u64 before = P.dump_snaps;
        for (int i = 0; i < e->nvsh; i++) snap_vsharp(blk + e->vsh[i], 1);
        if (P.dump_snaps != before) g_fc[h].dgen = g_dump_gen;
    }
    memcpy(D.sh_map + at, blk, e->flat_dwords * 4u);
    for (int i = 0; queued && i < e->nvsh; i++) {
        DrawDirect* q = &g_direct[g_ndirect++];
        q->at = at + e->vsh[i] * 4u;
        memcpy(q->v, blk + e->vsh[i], 16);
    }
    P.flat_fills++;
    P.flat_dwords_total += e->flat_dwords;
    return ga;
}

// The recorder's half of D1_DIRECT_VSHARP with a split: addresses taken now, from the current maps. A V# left
// alone (copied, unmapped, or remapped and not yet imported) is read through the page table.
static void direct_record(u32* user, u16 proven) {
    for (int i = 0; i + 3 < 16; i++)
        if (proven >> i & 1) { encode_direct(&user[i]); i += 3; }
}
static void direct_blocks(const DrawDirect* q, u32 n) {
    u32 v[4];
    for (u32 i = 0; i < n; i++) {
        memcpy(v, q[i].v, 16);
        if (encode_direct(v)) memcpy(D.sh_map + q[i].at, v, 8);
    }
}
static void msg_buf(const u32* v, u64 flags) {
    u64 a, n;
    if (!vsharp_range(v, &a, &n)) return;
    if (!in_stream(a) || d1vk_mirrored(a)) flags |= BUF_GEO;
    if (flags) g_buf[g_nbuf++] = (DrawBuf){a, n | flags};
}
static int stage_images(const ShaderEnt* e) { return !e ? 0 : e->nimages < STAGE_MAX_RES ? e->nimages : STAGE_MAX_RES; }
static int stage_samplers(const ShaderEnt* e) { return !e ? 0 : e->nsamplers < STAGE_MAX_RES ? e->nsamplers : STAGE_MAX_RES; }
// The reader's half of a draw: what draw_execute_inner reads for itself without a split, in the same order. Returns
// the message's size; draw_fill then writes it.
static u32 g_smp[2][STAGE_MAX_RES][8];
static u32 draw_prepare(DrawMsg* h, const u32* sh, const u32* uc, ShaderEnt* vs, ShaderEnt* ps, const DrawInfo* di) {
    ShaderEnt* stages[2] = {vs, ps};
    h->vs = vs; h->ps = ps; h->di = *di;
    h->prim = uc[0x242];
    memcpy(h->raw[0], &sh[0x4C], 64); memcpy(h->raw[1], &sh[0x0C], 64);
    memcpy(h->user, h->raw, sizeof h->user);
    h->buf_at = 0;
    for (int s = 0; s < 2; s++) {
        DescCtx dc = {h->raw[s]};
        for (int i = 0; i < stage_samplers(stages[s]); i++) {
            memset(g_smp[s][i], 0, sizeof g_smp[s][i]);
            d1_desc_value(&dc, &stages[s]->samplers[i].ref, 4, g_smp[s][i]);
        }
        h->buf_at += (u32)(stage_images(stages[s]) * 8 + stage_samplers(stages[s]) * 4);
    }
    h->stream_index = di->index_addr && in_stream(di->index_addr);
    g_nbuf = g_ndirect = 0;
    for (int i = 0; i < 16; i += 4) { msg_buf(&h->user[0][i], 0); msg_buf(&h->user[1][i], 0); }
    snap_user_vsharps(h->user[0], vs ? vs->user_vsharp_mask : 0);
    snap_user_vsharps(h->user[1], ps ? ps->user_vsharp_mask : 0);
    redirect_user_dumps(h->user[0]); redirect_user_dumps(h->user[1]);
    h->flat[0] = flat_fill(vs, h->raw[0]);
    h->flat[1] = flat_fill(ps, h->raw[1]);
    h->nbuf = g_nbuf;
    h->ndirect = g_ndirect;
    h->sh_to = P.off;
    return (u32)(sizeof *h + h->buf_at * 4 + g_nbuf * sizeof(DrawBuf) + g_ndirect * sizeof(DrawDirect));
}
static void draw_fill(DrawMsg* m, const DrawMsg* h, const DrawImages* img) {
    *m = *h;
    u32* w = m->data;
    const ShaderEnt* stages[2] = {h->vs, h->ps};
    for (int s = 0; s < 2; s++) {
        int ni = stage_images(stages[s]), ns = stage_samplers(stages[s]);
        memcpy(w, img->t[s], (size_t)ni * 32);
        w += ni * 8;
        for (int i = 0; i < ns; i++, w += 4) memcpy(w, g_smp[s][i], 16);
    }
    memcpy(w, g_buf, h->nbuf * sizeof(DrawBuf));
    memcpy(w + h->nbuf * (sizeof(DrawBuf) / 4), g_direct, h->ndirect * sizeof(DrawDirect));
}
// D1_DRAW_SPLIT_CHECK=1: after each draw wait for the recorder, then read everything again, at the moment the draw
// would have read it without a split, and compare that with what the recorder got, byte for byte. Slow.
static struct { _Alignas(16) u8 msg[DQ_MAX]; const u32* ctx; } g_got;
static int split_check(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("D1_DRAW_SPLIT_CHECK"); on = e && *e == '1'; }
    return on;
}
// The same words, or descriptors of different copies of the same bytes (two buffers of a draw can share a place in snapc).
static int same_words(const u32* a, const u32* b, u32 n) {
    for (u32 i = 0; i < n; i++) {
        if (a[i] == b[i]) continue;
        if (i + 2 >= n || a[i + 1] != b[i + 1] || a[i + 2] != b[i + 2]) return 0;
        u64 hi = (u64)(a[i + 1] & 0xffff) << 32, pa = (a[i] | hi) - SHADOW_VA, pb = (b[i] | hi) - SHADOW_VA;
        u32 stride = a[i + 1] >> 16 & 0x3fff;
        u64 len = (u64)a[i + 2] * (stride ? stride : 1);
        if (len > SHADOW_SIZE || pa > SHADOW_SIZE - len || pb > SHADOW_SIZE - len || memcmp(D.sh_map + pa, D.sh_map + pb, len)) return 0;
    }
    return 1;
}
static void draw_compare(const u32* ctx, const u32* sh, const u32* uc, ShaderEnt* vs, ShaderEnt* ps, const DrawInfo* di, u32 size) {
    static _Alignas(16) u8 again[DQ_MAX];
    static u64 draws, bad[5];
    dq_drain(d1_split);
    DrawMsg h = {0};
    DrawImages img;
    ShaderEnt* stages[2] = {vs, ps};
    for (int s = 0; s < 2; s++)
        for (int i = 0; i < stage_images(stages[s]); i++) {
            memset(img.t[s][i], 0, 32);
            d1_desc_value(&(DescCtx){&sh[s ? 0x0C : 0x4C]}, &stages[s]->images[i].ref, 8, img.t[s][i]);
        }
    u32 n = draw_prepare(&h, sh, uc, vs, ps, di);
    DrawMsg* a = (DrawMsg*)again;
    const DrawMsg* b = (DrawMsg*)g_got.msg;
    draw_fill(a, &h, &img);
    int regs = memcmp(ctx, g_got.ctx, 0x400 * 4) != 0, user = !same_words(a->user[0], b->user[0], 32), flat = 0;
    for (int s = 0; s < 2; s++)
        flat |= a->flat[s] != b->flat[s] && (!a->flat[s] || !b->flat[s] ||
                !same_words((u32*)(D.sh_map + (a->flat[s] - SHADOW_VA)), (u32*)(D.sh_map + (b->flat[s] - SHADOW_VA)), stages[s]->flat_dwords));
    memcpy(a->user, b->user, sizeof a->user); memcpy(a->flat, b->flat, sizeof a->flat);
    a->sh_to = b->sh_to;
    int rest = n != size || memcmp(a, b, size);
    draws++;
    bad[1] += regs; bad[2] += user; bad[3] += flat; bad[4] += rest;
    int first = (regs | user | flat | rest) && !bad[0]++;
    if (draws % 100000 == 0 || first)
        d1_log("[split] compared %lu draws: %lu differ (registers %lu, user data %lu, flattened loads %lu, descriptors and the rest %lu)",
               draws, bad[0], bad[1], bad[2], bad[3], bad[4]);
}
static void draw_send(const u32* ctx, const u32* sh, const u32* uc, ShaderEnt* vs, ShaderEnt* ps, const DrawInfo* di, const DrawImages* img) {
    if ((u64)P.off + (vs->flat_dwords + (ps ? ps->flat_dwords : 0)) * 4ull + (4u << 20) > P.end) region_next();
    DrawMsg h = {0};
    u32 n = draw_prepare(&h, sh, uc, vs, ps, di);
    draw_fill(dq_put(d1_split, DM_DRAW, n), &h, img);
    if (split_check()) draw_compare(ctx, sh, uc, vs, ps, di, n);
}

static int keep_unused_depth(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("D1_KEEP_UNUSED_DEPTH");
        on = e && *e && strcmp(e, "0");
        if (on) d1_log("[draw] D1_KEEP_UNUSED_DEPTH=1: keeping unused depth/stencil attachments bound");
    }
    return on;
}

// On GCN, DB_DEPTH_CONTROL bit 0 = STENCIL_ENABLE, bit 1 = Z_ENABLE (bit 2 Z_WRITE_ENABLE has no
// effect when Z_ENABLE == 0), bit 3 = DEPTH_BOUNDS_ENABLE; DB_RENDER_CONTROL bits 0..1 = depth /
// stencil clear. When none are set and colour targets exist, the depth attachment is untouched.
static inline int gcn_dep_needed(u32 dctl, u32 db_rc) {
    return ((dctl & 0xBu) != 0) || ((db_rc & 3u) != 0);
}

static int detach_unused_depth(int dep_needed, int any_color) {
    return D.merge_passes && !dep_needed && any_color && !keep_unused_depth();
}

// D1_FEEDBACK_LOOP: PIPE_FB_* for a sampled image at `base` that this draw also writes. A depth buffer that is
// only read (no depth or stencil write) is no loop.
static u32 feedback_bits(const u32* ctx, Target* const* col, const Target* dep, const u32 t[8]) {
    u64 base = (((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8) & ((1ull << 40) - 1);
    u32 bits = 0, dctl = ctx[0x200];
    for (int i = 0; i < 8; i++)
        if (col[i] && col[i]->addr == base && ((ctx[0x08E] >> (i * 4)) & 0xf)) bits |= PIPE_FB_COLOR;
    int writes_depth = (dctl & 6) == 6 || ((dctl & 1) && (ctx[0x10C] & 0xff0000));
    if (dep && writes_depth && (dep->addr == base || (dep->saddr && dep->saddr == base))) bits |= PIPE_FB_DEPTH;
    return bits;
}

// Records a draw. m: it came through the queue; else the registers sh and uc and the images img are read here.
static int up_reads(const ShaderEnt* vs, const ShaderEnt* ps, const DrawMsg* m, const DrawImages* img, u64 at) {  // does the pixel shader sample it?
    const u32* in = m ? m->data + (vs ? stage_images(vs) * 8 + stage_samplers(vs) * 4 : 0) : NULL;
    for (int i = 0; i < stage_images(ps); i++) {
        const u32* t = in ? in + i * 8 : img->t[1][i];
        if (((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8 == at) return 1;
    }
    return 0;
}
#ifdef __APPLE__
static const char* cs_storage_usage(Target* tg);
#include "../mac/compute_pass.h"
#include "../mac/far_shadow.h"
static u64 g_kept;
static int keep_color(void) {  // D1_KEEP_COLOR=0: off
    static int on = -1;
    if (on < 0) { const char* e = getenv("D1_KEEP_COLOR"); on = !e || strcmp(e, "0"); }
    return on && g_keep_turn && !g_cap_on;
}
#endif
#ifdef __APPLE__
// A batch leaves when the game asks for an interrupt or room runs out. When recording one takes long, the GPU has nothing
// to do meanwhile and the frame is late by both. So where this draw starts another pass and the GPU has finished all it was
// given, what is recorded goes now, as for want of room (d1_draw_flush_why 7), between two draws.
// D1_EARLY_SUBMIT: microseconds a batch must have been recorded for (2000; 0: off).
static u64 g_early_n;
static void early_submit(const u32* ctx) {
    static s64 after = -1;
    static u32 color, depth;
    if (after < 0) { const char* e = getenv("D1_EARLY_SUBMIT"); after = e && *e ? atoll(e) * 1000 : 2000000; }
    int other = color != ctx[0x318] || depth != ctx[0x012];  // CB_COLOR0_BASE, DB_Z_WRITE_BASE
    color = ctx[0x318]; depth = ctx[0x012];
    if (!after || g_early_off || !D.tl || !D.recording || g_cap_on || (D.rendering && !other)) return;
    if (D.now < D.batch_t0 + (u64)after || !D.slot[D.cur].ndraw) return;
    u64 done = 0;
    if (vkGetSemaphoreCounterValue(D.dev, D.tl, &done) != VK_SUCCESS || done < D.tl_val) return;
    g_early_n++;
    D.pass_same_targets = 0;
    flush_locked_mode(0);
}
#endif
static void draw_execute_inner(const u32* ctx, const u32* sh, const u32* uc, ShaderEnt* vs, ShaderEnt* ps, const DrawInfo* di, const DrawImages* img, const DrawMsg* m) {
    if (!D.ok) return;
    pthread_mutex_lock(&D.m);
    __atomic_store_n(&g_holder, thread_id(), __ATOMIC_RELAXED);
    D.tex_short = 0;
    u64 t_res = 0, t_emit = 0;
    cpuw_drain();
    D.draws++;
    D.now = now_ns();
    spare_expire();
#ifdef __APPLE__
    if (m) early_submit(ctx);
#endif
    begin_batch();
    if (!m && D.recording && (u64)P.off + ((vs ? vs->flat_dwords : 0) + (ps ? ps->flat_dwords : 0)) * 4ull + (4u << 20) > P.end) {
        // this batch's copy space is nearly used up: run it and go on in a fresh one
        D.why[7]++;
        flush_locked_mode(0);
        begin_batch();
    }
    if (!g_cap_on && capturing()) { g_cap_on = 1; g_cap_base = D.draws - 1; }

    // GCN control states we don't reproduce: skip those draws
    u32 cc_mode = (ctx[0x202] >> 4) & 7;  // CB_COLOR_CONTROL.MODE: 0 off, 1 normal, others = decompress passes
    if (cc_mode > 1) { skip("CB special mode"); goto out; }

    // targets
    Target* col[8] = {0};
    u32 slice[8] = {0};
    u32 scr_w = ctx[0x00D] & 0x7fff, scr_h = (ctx[0x00D] >> 16) & 0x7fff;  // PA_SC_SCREEN_SCISSOR_BR
    VkFormat cfmt[8] = {0};
    u32 tmask = ctx[0x08E];
    for (int i = 0; i < 8; i++) {
        if (!((tmask >> (i * 4)) & 0xf) || cc_mode == 0) continue;
        const u32* c = &ctx[0x318 + i * 0xf];
        u32 info = c[4], fmt = (info >> 2) & 0x1f, num = (info >> 8) & 7;
        u64 base = (u64)c[0] << 8;
        if (!fmt || !base) continue;
        u32 w = ((c[1] & 0x7ff) + 1) * 8, slice_sz = ((c[2] & 0x3fffff) + 1) * 64, h = slice_sz / w;
        VkFormat vf = cb_format(fmt, num);
        slice[i] = c[3] & 0x7ff;  // CB_COLOR_VIEW.SLICE_START: the game draws a 3D table one slice at a time
        if (slice[i] > 63) slice[i] = 0;
        col[i] = get_target(base, w, h, vf, 0, slice[i] + 1, scr_w, scr_h);
        if (col[i] && slice[i] >= col[i]->layers) slice[i] = 0;
        if (col[i]) cfmt[i] = vf;
        if (col[i]) col[i]->swap = fmt == 8 || fmt == 9 || fmt == 10 || fmt == 12 || fmt == 14 ? (info >> 11) & 3 : 0;
    }
    int any_color = 0;
    for (int i = 0; i < 8; i++) any_color |= col[i] != NULL;
    if (g_up.aa.what && !g_up.from && col[0] && col[0]->addr == (u64)g_up.aa.to << 8 && !g_up_aa_done) {
        g_up_aa_done = 1;
        if (d1_up_temporal(d1_upscale_kind()) && up_instead_of_aa(col[0])) goto out;
    }
    if (g_up.from) for (int i = 0; i < 8; i++) if (col[i] && col[i]->addr == g_up.from) g_up.from = 0;  // its memory is something else's now
    Target* dep = NULL;
    u32 zinfo = ctx[0x010], dctl = ctx[0x200];
    int dep_needed = gcn_dep_needed(dctl, ctx[0x000]);
    D.dep_clamp = NULL;
    if ((zinfo & 3) && ctx[0x012]) {
        note_depth_surface(ctx[0x012]);
        if (zinfo >> 29 & 1) note_depth_surface(ctx[0x005]);  // TILE_SURFACE_ENABLE: DB_HTILE_DATA_BASE
        u32 dsz = ctx[0x016];
        u32 w = ((dsz & 0x7ff) + 1) * 8, h = (((dsz >> 11) & 0x7ff) + 1) * 8;
        int detach = detach_unused_depth(dep_needed, any_color);
        if (detach && D.rendering && D.pass_depth &&
                   D.pass_depth->addr == ((u64)ctx[0x012] << 8) &&
                   D.pass_depth->kw == w && D.pass_depth->kh == h &&
                   !memcmp(D.pass_color, col, sizeof col) &&
                   !memcmp(D.pass_slice, slice, sizeof slice)) {
            // Avoid breaking an already-open pass whose colour targets and depth match.
            dep = D.pass_depth;
            D.dep_preserved++;
        } else {
            dep = get_target((u64)ctx[0x012] << 8, w, h, D.dfmt ? D.dfmt : VK_FORMAT_D32_SFLOAT, 1, 1, scr_w, scr_h);
            if (dep && ctx[0x015]) dep->saddr = (u64)ctx[0x015] << 8;  // DB_STENCIL_WRITE_BASE
            if (detach && dep) { D.dep_clamp = dep; dep = NULL; D.dep_detached++; }
        }
    }
    if (!any_color && !dep) { skip("no render target"); goto out; }
    // Depth only, and a pixel shader that neither discards nor writes depth: nothing it does is kept (the translated
    // shaders never write memory). Without it the pass is the rasteriser's alone.
    static int keep_ps = -1;
    if (keep_ps < 0) { const char* e = getenv("D1_DROP_IDLE_PS"); keep_ps = e && !strcmp(e, "0"); }
    if (!keep_ps && !any_color && ps && ps->status == ST_OK && !ps->kills && !ps->writes_depth) ps = NULL;

    int kept = 0;
#ifdef __APPLE__
    // For every light the game marks the pixels it reaches in the stencil, then lights them. The mark writes no colour:
    // the light's targets stay bound for it, unwritten, instead of each half having a pass of its own.
    if (!any_color && keep_color() && D.rendering && D.pass_depth == dep && !(ctx[0x000] & 1) && (dctl & 6) != 6 && !stage_images(vs) && !stage_images(ps)) {
        int same = 1;
        for (int i = 0; i < 8; i++)
            if (D.pass_color[i]) { kept = 1; same &= D.pass_color[i]->w == dep->w && D.pass_color[i]->h == dep->h; }
        if ((kept &= same)) {
            memcpy(col, D.pass_color, sizeof col);
            memcpy(slice, D.pass_slice, sizeof slice);
            for (int i = 0; i < 8; i++) if (col[i]) cfmt[i] = col[i]->fmt;
            tmask = 0;
            g_kept++;
        }
    }
#endif
    if (!D.merge_passes) ensure_pass(col, slice, dep, NULL, VK_NULL_HANDLE);  // D1_NO_PASS_MERGE: opened before the bindings

    // depth / stencil clear through DB_RENDER_CONTROL: clear instead of drawing.
    // Normal draws defer ensure_pass() until AFTER texture/descriptor binding so uploads and
    // region/stencil copies do not open and immediately tear down an empty render pass.
    // A stencil clear honours DB_STENCILREFMASK's write mask: with a partial mask (the character
    // screen clears only bit 4, keeping the "lit" bit 5) it becomes a draw that replaces the
    // masked bits, since vkCmdClearAttachments can't mask.
    int sclear = 0;
    if (dep && (ctx[0x000] & 2) && dep->aview && ((ctx[0x10C] >> 16) & 0xff) != 0xff && !any_color) sclear = 1;
    if (dep && (ctx[0x000] & 3)) {
        VkImageAspectFlags asp = ((ctx[0x000] & 1) ? VK_IMAGE_ASPECT_DEPTH_BIT : 0) | ((ctx[0x000] & 2) && dep->aview && !sclear ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
        if (sclear && !((ctx[0x10C] >> 16) & 0xff)) sclear = 0;  // nothing to write
        VkClearAttachment cl = {asp, 0, {.depthStencil = {f32(ctx[0x00B]), ctx[0x00A] & 0xff}}};
        // With no colour attachments the render area is the depth extent.
        // Reusing an open pass leaves cl untouched for vkCmdClearAttachments.
        VkExtent2D extent = {dep->w, dep->h};
        int full = D.merge_passes && !any_color && asp && full_clear_rect(depth_clear_rect(ctx, extent), extent);
        ensure_pass(col, slice, dep, full ? &cl : NULL, VK_NULL_HANDLE);
        if (asp) {
            if (cl.aspectMask) {
                VkClearRect cr = {depth_clear_rect(ctx, D.pass_extent), 0, 1};
                if (!full_clear_rect(cr.rect, D.pass_extent)) D.partial_clears++;
                if (cr.rect.extent.width && cr.rect.extent.height) {
                    issue_pass_commands();
                    if (pass_start.held) queue_clear(&cl, &cr);
                    else vkCmdClearAttachments(D.cb, 1, &cl, 1, &cr);
                }
            }
            dep->gen++;
            dep->wstamp = ++D.wctr;
        }
        if (!sclear) goto out;
    }

    // pipeline
    t_res = d1_prof_now();
    u32 prim = m ? m->prim : uc[0x242];
    int fan = 0;    // a fan drawn as triangles
    int rect6 = 0;  // a rect list drawn as triangles, six vertices a rectangle
    u32 topo_class = prim == 1 ? 0 : (prim == 2 || prim == 3) ? 1 : 2;
    VkPrimitiveTopology topo;
    switch (prim) {
    case 1: topo = VK_PRIMITIVE_TOPOLOGY_POINT_LIST; break;
    case 2: topo = VK_PRIMITIVE_TOPOLOGY_LINE_LIST; break;
    case 3: topo = VK_PRIMITIVE_TOPOLOGY_LINE_STRIP; break;
    case 4: case 17: case 19: topo = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST; break;
    case 5:
        topo = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN;
#ifdef __APPLE__
        if (d1_rect_turn) { fan = 1; topo = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST; }  // Metal has no fans either
#endif
        break;
    case 6: topo = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP; break;
    default: skip("primitive type"); goto out;
    }
    // a translation shared with the same code at another address uses that one's module
    ShaderEnt* vm = vs->canon ? vs->canon : vs;
    ShaderEnt* pm = ps && ps->canon ? ps->canon : ps;
    if (!vm->module) vm->module = draw_module(vm->spirv, vm->spirv_words);
    if (pm && !pm->module) pm->module = draw_module(pm->spirv, pm->spirv_words);
    if (!vm->module || (pm && !pm->module)) { skip("shader module"); goto out; }
    PipeKey k;
    memset(&k, 0, sizeof k);
    k.vs = vm->module;
    k.ps = pm ? pm->module : NULL;
    if (prim == 17) {
#ifdef __APPLE__
        VkShaderModule rv = di->index_addr ? VK_NULL_HANDLE : rect_vertex_module(vm);
        if (rv) { k.vs = rv; rect6 = 1; g_rects++; }
        else g_rects_gs++;
#endif
        if (!rect6) k.gs = get_rect_gs(vs->outputs);
        if (!rect6 && !k.gs) { skip("rect list"); goto out; }
    }
    memcpy(k.color, cfmt, sizeof cfmt);
    k.depth = dep ? dep->fmt : VK_FORMAT_UNDEFINED;
    int dual = pm && d1vk_dual_src_blend() && gcn_blend_second(ctx, ps->outputs);  // as render.c translated it
    u32 dyn_blend[8] = {0};
    u32 dyn_tmask = 0;
    u8 dyn_ncolor = 0;
    for (int i = 0; i < 8; i++) {
        if (!col[i]) continue;
        dyn_ncolor = (u8)(i + 1);
        dyn_tmask |= (cc_mode == 0 ? 0u : (tmask & (0xfu << (i * 4))));
        dyn_blend[i] = blend_state_word(ctx[0x1E0 + i], dual);
    }
    if (!D.eds3_ok) {
        // only what create_pipeline() reads: what the game left behind for a target that doesn't blend or isn't there
        // made another pipeline, and the draw was left out until it was built
        memcpy(k.blend, dyn_blend, sizeof k.blend);
        k.target_mask = dyn_tmask;
        k.color_control = ctx[0x202] & 0x70;
        if (dual) k.color_control |= PIPE_DUAL_SRC;
    }
    if (d1vk_depth_clamp() && depth_clamp_bit(ctx)) {
        k.color_control |= PIPE_DEPTH_CLAMP;
        D.depth_clamp_draws++;
    }
    k.topo_class = topo_class;
    if (D.fb) {  // before the pipeline is asked for, so that none is built that no draw uses
        const u32* in = m ? m->data : NULL;
        ShaderEnt* stages[2] = {vs, ps};
        for (int s = 0; s < 2; s++) {
            int ni = stage_images(stages[s]);
            for (int i = 0; i < ni; i++) k.color_control |= feedback_bits(ctx, col, dep, in ? in + i * 8 : img->t[s][i]);
            if (in) in += ni * 8 + stage_samplers(stages[s]) * 4;
        }
    }
    VkPipeline pipe = get_pipeline(&k);
    if (!pipe && g_pipe_pending) { D.pipe_skips++; D.skipped--; skip("pipeline still being built"); goto out; }
    if (!pipe) { skip("pipeline"); goto out; }

    // descriptors: the images and samplers first, then a set for them. A draw that binds the same
    // ones as the draw before (common: many draws per material) reuses that draw's set.
    D.pass_same_targets = pass_matches(col, slice, dep);
    VkDescriptorSet set = VK_NULL_HANDLE;
    VkDescriptorImageInfo ii[BIND_COUNT];
    u32 bind[BIND_COUNT];
    VkDescriptorType dtype[BIND_COUNT];
    int nw = 0;
    g_self_draw = 1;  // a draw that samples one of col[] reads a copy of it (see self_copy)
    memcpy(g_selfcol, col, sizeof g_selfcol);
    ShaderEnt* stages[2] = {vs, ps};
    const u32* users[2] = {m ? m->raw[0] : &sh[0x4C], m ? m->raw[1] : &sh[0x0C]};
    const u32* in = m ? m->data : NULL;
    for (int s = 0; s < 2; s++) {
        ShaderEnt* e = stages[s];
        if (!e) continue;
        DescCtx dc = {users[s]};
        g_tex_vs = s == 0;
        int sharper = g_up_bias && s == 1 && dep && col[0] && col[0]->h == (u32)d1_scene_height();  // the scene's materials
        for (int i = 0; i < e->nimages && i < STAGE_MAX_RES && nw < BIND_COUNT; i++) {
            const u32* t = m ? in : img->t[s][i];  // as read when the translation was chosen
            if (m) in += 8;
            if (view_on_drawn(&e->images[i], t)) { skip("cube/array view on a drawn target"); goto out; }
            ii[nw] = (VkDescriptorImageInfo){VK_NULL_HANDLE, texture_view(&e->images[i], t), VK_IMAGE_LAYOUT_GENERAL};
            bind[nw] = (u32)e->images[i].binding;
            dtype[nw] = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            nw++;
        }
        for (int i = 0; i < e->nsamplers && nw < BIND_COUNT; i++) {
            u32 sv[8] = {0};
            if (m) { memcpy(sv, in, 16); in += 4; }
            else d1_desc_value(&dc, &e->samplers[i].ref, 4, sv);
            if (sharper && (sv[2] >> 26 & 3)) {  // with a mip filter: signed 6.8 in its lowest 14 bits (gcn_sampler)
                s32 b = (s32)((sv[2] & 0x3fff) ^ 0x2000) - 0x2000 + g_up_bias;
                sv[2] = (sv[2] & ~0x3fffu) | ((u32)(b < -0x2000 ? -0x2000 : b) & 0x3fff);
            }
            ii[nw] = (VkDescriptorImageInfo){get_sampler(sv), VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
            bind[nw] = (u32)e->samplers[i].binding;
            dtype[nw] = VK_DESCRIPTOR_TYPE_SAMPLER;
            nw++;
        }
    }
    if (!D.recording) { skip("batch ended while binding textures"); goto out; }
    if (g_up.to && col[0] && col[0]->addr == g_up.to) {
        if (g_up.from ? !g_up.used : !up_reads(vs, ps, m, img, g_up.small)) up_to_display(col[0]);
        g_up.to = 0;
    }
    // A texture this draw reads had new data but no staging room was left in this batch: drawing
    // now would show it with its old contents (another texture's, when the game reuses the
    // memory), or the grey stand-in if it is new, for a frame. Submit this batch (without
    // waiting for the GPU) and redo the draw in the next one, which starts with room. Once only:
    // a draw whose textures don't fit an empty batch keeps what it has.
    if (D.tex_short) {
        static int retried;
        D.tex_short = 0;
        if (!retried) {
            D.tex_short_flushes++;
            D.pass_same_targets = 0;
            flush_locked_mode(0);
            __atomic_store_n(&g_holder, 0, __ATOMIC_RELAXED); pthread_mutex_unlock(&D.m);
            retried = 1;
            draw_execute_inner(ctx, sh, uc, vs, ps, di, img, m);
            retried = 0;
            return;
        }
    }
    u64 dh = 0;
    DsEnt* de = NULL;
    if (D.last_set && D.last_set_batch == D.flushes && D.last_nw == nw && !memcmp(D.last_bind, bind, nw * sizeof bind[0]) &&
        same_images(D.last_ii, ii, nw)) {
        set = D.last_set;
        D.ds_reuse++;
    } else {
        dh = ds_hash(bind, ii, nw);
        de = ds_entry(dh);
        if (de && de->set && de->batch == D.flushes && de->hash == dh && de->n == nw && !memcmp(de->bind, bind, nw * sizeof bind[0]) &&
            same_images(de->ii, ii, nw)) {
            set = de->set;
            D.ds_cached++;
        } else {
            VkDescriptorSetAllocateInfo dai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, NULL, D.dpool, 1, &D.dsl};
            if (vkAllocateDescriptorSets(D.dev, &dai, &set)) {
                // this batch's sets are used up: submit it (without waiting for the GPU) and redo the
                // draw in the next one
                D.ds_full++;
                D.pass_same_targets = 0;
                flush_locked_mode(0);
                __atomic_store_n(&g_holder, 0, __ATOMIC_RELAXED); pthread_mutex_unlock(&D.m);
                draw_execute_inner(ctx, sh, uc, vs, ps, di, img, m);
                return;
            }
            D.ds_new++;
            VkWriteDescriptorSet wr[BIND_COUNT];
            for (int i = 0; i < nw; i++)
                wr[i] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, set, bind[i], 0, 1, dtype[i], &ii[i], NULL, NULL};
            if (nw) vkUpdateDescriptorSets(D.dev, (u32)nw, wr, 0, NULL);
            if (de) {
                de->set = set; de->batch = D.flushes; de->hash = dh; de->n = nw;
                memcpy(de->bind, bind, nw * sizeof bind[0]);
                memcpy(de->ii, ii, nw * sizeof ii[0]);
            }
        }
        D.last_set = set; D.last_set_batch = D.flushes; D.last_nw = nw;
        memcpy(D.last_bind, bind, nw * sizeof bind[0]);
        memcpy(D.last_ii, ii, nw * sizeof ii[0]);
    }

    // index data
    VkBuffer ibuf = VK_NULL_HANDLE;
    u64 ioff = 0;
    VkIndexType itype = di->index_size == 4 ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16;
    u32 count = rect6 ? di->count / 3 * 6 : di->count;
    int indexed = di->index_addr != 0;
    static void* ind_tmp; static u64 ind_tmp_len;
    u64 ind_cpu = di->index_addr;  // where the CPU reads indices (quads, restart rewrites)
    if (indexed && D.ndma && dma_dst_overlap(di->index_addr, (u64)di->count * di->index_size) && (prim == 19 || (prim == 3 || prim == 5 || prim == 6))) {
        // indices read here on the CPU, and a DMA copy into them is still to run: see its result
        u64 nb = (u64)di->count * di->index_size;
        if (ind_tmp_len < nb) { free(ind_tmp); ind_tmp = malloc(nb); ind_tmp_len = ind_tmp ? nb : 0; }
        if (ind_tmp && nb) {
            dma_read_locked(di->index_addr, ind_tmp, nb);
            ind_cpu = (u64)(uintptr_t)ind_tmp;
        }
    }
    if (prim == 19) {  // quads -> triangles, through the upload ring
        u32 quads = count / 4, n = quads * 6;
        if ((u64)D.up_off + n * 4ull > D.up_end) { skip("quad list too large"); goto out; }
        u32* dst = (u32*)(D.up_map + D.up_off);
        for (u32 q = 0; q < quads; q++) {
            u32 v[4];
            for (int j = 0; j < 4; j++) {
                u32 idx = q * 4 + j;
                if (!indexed) v[j] = idx;
                else if (di->index_size == 4) v[j] = ((const u32*)ind_cpu)[idx];
                else v[j] = ((const u16*)ind_cpu)[idx];
            }
            u32 tri[6] = {v[0], v[1], v[2], v[0], v[2], v[3]};
            memcpy(dst + q * 6, tri, sizeof tri);
        }
        ibuf = D.up_buf;
        ioff = D.up_off;
        D.up_off = (D.up_off + n * 4 + 255) & ~255u;
        itype = VK_INDEX_TYPE_UINT32;
        count = n;
        indexed = 1;
#ifdef __APPLE__
    } else if (fan) {  // a fan -> triangles, with the same first vertex each (flat values come from it)
        u32 max = count * 3, n = 0, first = 0, prev = 0, have = 0;
        if ((u64)D.up_off + max * 4ull > D.up_end) { skip("fan too large"); goto out; }
        u32* dst = (u32*)(D.up_map + D.up_off);
        int marks = indexed && (ctx[0x2A5] & 1);
        u32 mark = di->index_size == 4 ? ctx[0x103] : ctx[0x103] & 0xffff;
        for (u32 i = 0; i < count; i++) {
            u32 v = !indexed ? i : di->index_size == 4 ? ((const u32*)ind_cpu)[i] : ((const u16*)ind_cpu)[i];
            if (marks && v == mark) { have = 0; continue; }
            if (have >= 2) { dst[n] = prev; dst[n + 1] = v; dst[n + 2] = first; n += 3; }
            else if (!have) first = v;
            prev = v;
            have++;
        }
        if (!n) goto out;
        ibuf = D.up_buf;
        ioff = D.up_off;
        D.up_off = (D.up_off + n * 4 + 255) & ~255u;
        itype = VK_INDEX_TYPE_UINT32;
        count = n;
        indexed = 1;
        g_fans++;
#endif
    } else if (indexed) {
        u64 ilen = (u64)count * di->index_size;
        if (!d1vk_mirror_index(di->index_addr, ilen, &ibuf, &ioff)) {
            if (d1_vk_guest_buffer(di->index_addr, ilen, &ibuf, &ioff)) {
                // no one buffer holds it (it runs across two mappings): a copy in the upload ring
                if ((u64)D.up_off + ilen > D.up_end) { skip("index buffer not GPU-visible"); goto out; }
                dma_read_locked(di->index_addr, D.up_map + D.up_off, ilen);
                ibuf = D.up_buf;
                ioff = D.up_off;
                D.up_off = (D.up_off + (u32)ilen + 255) & ~255u;
            } else if (!d1vk_geo_index_again(di->index_addr, ilen, &ibuf, &ioff) && !(m ? m->stream_index : in_stream(di->index_addr)))
                d1vk_geo_index(di->index_addr, ilen, &ibuf, &ioff);  // the GPU memory copy, when there is one
        }
    }
    // Strips (and fans) restart at a marker index when VGT_MULTI_PRIM_IB_RESET_EN is set; the game
    // uses 0xFFFF. Vulkan's marker is always all ones, so any other marker is rewritten.
    int restart = indexed && prim != 19 && !fan && (prim == 3 || prim == 5 || prim == 6) && (ctx[0x2A5] & 1);
#ifdef __APPLE__
    // Metal's strips always restart at 0xFFFF, so the driver rewrites the indices of one that doesn't, with a compute pass
    // in the middle of the render pass. Without that index in it there is nothing to rewrite.
    if (indexed && !restart && d1_rect_turn && di->index_size == 2 && prim == 6) {
        const u16* src = (const u16*)ind_cpu;
        u32 found = 0;
        for (u32 j = 0; j < count; j++) found |= src[j] == 0xffff;
        restart = !found;
        g_strips[!!found]++;
    } else
#endif
    if (restart) {
        u32 mark = ctx[0x103], ones = di->index_size == 4 ? 0xffffffffu : 0xffffu;
        if ((mark & ones) != ones) {
            u64 bytes = (u64)count * di->index_size;
            if ((u64)D.up_off + bytes > D.up_end) { skip("restart index rewrite too large"); goto out; }
            u8* dst = D.up_map + D.up_off;
            if (di->index_size == 4) {
                const u32* src = (const u32*)ind_cpu;
                for (u32 j = 0; j < count; j++) ((u32*)dst)[j] = src[j] == mark ? ones : src[j];
            } else {
                const u16* src = (const u16*)ind_cpu;
                for (u32 j = 0; j < count; j++) ((u16*)dst)[j] = src[j] == (u16)mark ? 0xffff : src[j];
            }
            ibuf = D.up_buf;
            ioff = D.up_off;
            D.up_off = (D.up_off + (u32)bytes + 255) & ~255u;
            D.restart_rewrites++;
        }
    }

    const DrawBuf* bufs = m ? (const DrawBuf*)(m->data + m->buf_at) : NULL;
    if (g_nwb) {
        for (int i = 0; i + 3 < 16; i++) { wb_read_vsharp(&users[0][i]); wb_read_vsharp(&users[1][i]); }
        for (u32 i = 0; m && i < m->nbuf; i++) if (bufs[i].n & BUF_WB) wb_read(bufs[i].a, bufs[i].n & ~(BUF_GEO | BUF_WB));
        if (indexed) wb_read(di->index_addr, (u64)count * di->index_size);
        if (g_wb_hit) { D.wb_early++; writeback_flush(); }
    }
    u8 push[GCN_PUSH_SIZE];
    u64 table = d1vk_mem_table();
    memcpy(push, &table, 8);
    {
        u32 uv[16], up[16];
        u64 fv, fp;
        if (m) {
            for (u32 i = 0; i < m->nbuf; i++) if (bufs[i].n & BUF_GEO) d1vk_geo_use(bufs[i].a, bufs[i].n & ~(BUF_GEO | BUF_WB));
            memcpy(uv, m->user[0], 64); memcpy(up, m->user[1], 64);
            fv = m->flat[0]; fp = m->flat[1];
            if (d1_draw_direct_vsharp()) {
                direct_record(uv, vs ? vs->user_vsharp_mask : 0);
                direct_record(up, ps ? ps->user_vsharp_mask : 0);
                direct_blocks((const DrawDirect*)(bufs + m->nbuf), m->ndirect);
            }
        } else {
            memcpy(uv, users[0], 64); memcpy(up, users[1], 64);
            for (int i = 0; i < 16; i += 4) { geo_vsharp(&uv[i]); geo_vsharp(&up[i]); }
            snap_user_vsharps(uv, vs ? vs->user_vsharp_mask : 0);
            snap_user_vsharps(up, ps ? ps->user_vsharp_mask : 0);
            if (D.sh_ok) { redirect_user_dumps(uv); redirect_user_dumps(up); }
            fv = flat_fill(vs, users[0]); fp = flat_fill(ps, users[1]);
        }
        memcpy(push + GCN_PUSH_VS_USER, uv, 64);
        memcpy(push + GCN_PUSH_PS_USER, up, 64);
        if (g_wb_hit) { D.wb_early++; writeback_flush(); }  // through a descriptor table: known only now
        if ((vs && vs->unflat) || (ps && ps->unflat)) g_unflat_draws++;
        fv = fv ? D.sh_dev + (fv - SHADOW_VA) : d1vk_zero_page();  // no block: zeros
        fp = fp ? D.sh_dev + (fp - SHADOW_VA) : d1vk_zero_page();
        memcpy(push + GCN_PUSH_VS_FLAT, &fv, 8);
        memcpy(push + GCN_PUSH_PS_FLAT, &fp, 8);
    }
    if ((t_emit = d1_prof_now())) D.res_ns += t_emit - t_res;
    D.pass_same_targets = 0;
#ifdef __APPLE__
    CpShape* cp = NULL;
    if (ps && !dep && any_color && count <= 6 && di->instances <= 1 && !sclear && !pass_matches(col, slice, dep)) {
        const u32 *tex[2 * STAGE_MAX_RES], *in = m ? m->data : NULL;
        int ntex = 0, nvs = 0;
        for (int s = 0; s < 2; s++) {
            int ni = stage_images(stages[s]);
            for (int i = 0; i < ni; i++) tex[ntex++] = in ? in + i * 8 : img->t[s][i];
            if (!s) nvs = ntex;
            if (in) in += ni * 8 + stage_samplers(stages[s]) * 4;
        }
        cp = cp_shape(ctx, prim, count, col, vs, ps, dyn_blend, tmask, tex, nvs, ntex);
        if (cp && !cp_check_due(cp)) {
            if (cp->passed >= CP_TRUST && cp_run(cp, col, slice, bind, dtype, ii, nw, push, tex, ntex)) goto drawn;
            cp = NULL;
        }
    }
#endif
    ensure_pass(col, slice, dep, NULL, pipe);
    prepare_pass_draw();

    u32 vte = ctx[0x206];
    float xs = vte & 1 ? f32(ctx[0x10F]) : 1, xo = vte & 2 ? f32(ctx[0x110]) : 0;
    float ys = vte & 4 ? f32(ctx[0x111]) : 1, yo = vte & 8 ? f32(ctx[0x112]) : 0;
    float zs = vte & 16 ? f32(ctx[0x113]) : 1, zo = vte & 32 ? f32(ctx[0x114]) : 0;
    float zmin = zo, zmax = zo + zs;
    if (zmin < 0) zmin = 0;
    if (zmin > 1) zmin = 1;
    if (zmax < 0) zmax = 0;
    if (zmax > 1) zmax = 1;
    VkViewport vp = {xo - xs, yo - ys, 2 * xs, 2 * ys, zmin, zmax};
    if (res_raised() && D.pass_extent.width >= 2000) {  // a full-screen pass drawn into only part of its target
        static int logged;
        float vw = 2 * xs < 0 ? -2 * xs : 2 * xs, vh = 2 * ys < 0 ? -2 * ys : 2 * ys;
        if (logged < 20 && vw >= D.pass_extent.width * 0.6f && vw < D.pass_extent.width * 0.95f) {
            logged++;
            d1_log("[target] draw %lu: viewport %.0fx%.0f in a %ux%u pass (PS 0x%lx)", D.draws, vw, vh, D.pass_extent.width, D.pass_extent.height,
                   ps ? ps->addr : 0);
        }
    }
    if (vp.width == 0 || vp.height == 0) { skip("empty viewport"); goto out; }
    u32 tl = ctx[0x090], br = ctx[0x091];
    s32 sx0 = tl & 0x7fff, sy0 = (tl >> 16) & 0x7fff, sx1 = br & 0x7fff, sy1 = (br >> 16) & 0x7fff;
    if (sx1 > (s32)D.pass_extent.width || !sx1) sx1 = (s32)D.pass_extent.width;
    if (sy1 > (s32)D.pass_extent.height || !sy1) sy1 = (s32)D.pass_extent.height;
    if (sx0 >= sx1 || sy0 >= sy1) { skip("empty scissor"); goto out; }
    u32 inst = di->instances ? di->instances : 1;
    if ((u64)count * inst > (64ull << 20)) {  // garbage counts would keep the GPU busy until the driver resets it
        static int warned;
        if (warned++ < 8) d1_log("[draw] skipped a draw of %u vertices x %u instances (looks like bad state)", count, inst);
        skip("huge draw");
        goto out;
    }
    DynState n;
    memset(&n, 0, sizeof n);
    {
        // The fixed-function state, worked out in full and then set only where it differs from
        // what this command buffer last had (most draws repeat the draw before; each set costs a
        // driver call and marks the driver's state dirty).
        n.vp = vp;
        n.sc = (VkRect2D){{sx0, sy0}, {(u32)(sx1 - sx0), (u32)(sy1 - sy0)}};
        u32 su = ctx[0x205];
        // a stencil clear done as a draw clears everything, whatever the culling state left behind
        // (Venus: the clear before the lighting composite comes right after front-culled light volumes)
        n.cull = sclear ? VK_CULL_MODE_NONE : (su & 1 ? VK_CULL_MODE_FRONT_BIT : 0) | (su & 2 ? VK_CULL_MODE_BACK_BIT : 0);
        n.front = su & 4 ? VK_FRONT_FACE_CLOCKWISE : VK_FRONT_FACE_COUNTER_CLOCKWISE;
        n.topo = topo;
        n.restart = restart;
        if (sclear) dctl = 0x771;  // stencil on, depth off, ALWAYS (ops and ref set below)
        n.dte = dep && (dctl & 2);
        n.dwe = dep && (dctl & 2) && (dctl & 4);
        n.dcop = (dctl >> 4) & 7;
        if (d1vk_depth_bounds()) {
            // DB_DEPTH_CONTROL.DEPTH_BOUNDS_ENABLE: pixels whose stored depth is outside
            // DB_DEPTH_BOUNDS_MIN/MAX are dropped (the game limits each light's screen rectangle to the
            // depth range the light can reach this way)
            n.dbt = dep && (dctl & 8);
            if (n.dbt) {
                float lo = f32(ctx[0x008]), hi = f32(ctx[0x009]);
                if (!(lo >= 0)) lo = 0;
                if (!(hi <= 1)) hi = 1;
                if (lo > 1) lo = 1;
                if (hi < lo) hi = lo;
                n.dlo = lo; n.dhi = hi;
                D.depth_bounds_draws++;
            }
        }
        {
            // polygon offset (shadow maps): PA_SU_SC_MODE_CNTL enables, PA_SU_POLY_OFFSET_* values.
            // The hardware scale is in 1/16 units; for a float depth buffer the offset is in the same
            // units as Vulkan's constant factor (2^(exponent - 23)), as in radeonsi.
            float c = 0, sl = 0, cl = 0;
            if (dep && (su & 0x1800)) {
                int front = (su & 0x800) != 0;
                sl = f32(ctx[front ? 0x2E0 : 0x2E2]) / 16.0f;
                c = f32(ctx[front ? 0x2E1 : 0x2E3]);
                if (d1vk_bias_clamp()) cl = f32(ctx[0x2DF]);
                if (c != c) c = 0;
                if (sl != sl) sl = 0;
                if (cl != cl) cl = 0;
            }
            n.bias[0] = c; n.bias[1] = cl; n.bias[2] = sl;
        }
        for (int i = 0; i < 4; i++) n.blend_const[i] = f32(ctx[0x105 + i]);  // CB_BLEND_RED..ALPHA
        {
            // DB_DEPTH_CONTROL stencil bits, DB_STENCIL_CONTROL ops, DB_STENCILREFMASK(_BF) ref / masks
            n.sten = dep && dep->aview && (dctl & 1);
            u32 sc = ctx[0x10B], rm = ctx[0x10C], rmb = (dctl & 0x80) ? ctx[0x10D] : ctx[0x10C];
            u32 fb = (dctl & 0x80) ? (dctl >> 20) & 7 : (dctl >> 8) & 7;
            u32 scb = (dctl & 0x80) ? sc >> 12 : sc;
            n.sop[0][0] = stencil_op(sc & 15, rm); n.sop[0][1] = stencil_op((sc >> 4) & 15, rm);
            n.sop[0][2] = stencil_op((sc >> 8) & 15, rm); n.sop[0][3] = (dctl >> 8) & 7;
            n.sop[1][0] = stencil_op(scb & 15, rmb); n.sop[1][1] = stencil_op((scb >> 4) & 15, rmb);
            n.sop[1][2] = stencil_op((scb >> 8) & 15, rmb); n.sop[1][3] = fb;
            n.cmask[0] = (rm >> 8) & 0xff; n.cmask[1] = (rmb >> 8) & 0xff;
            n.wmask[0] = (rm >> 16) & 0xff; n.wmask[1] = (rmb >> 16) & 0xff;
            n.ref[0] = stencil_ref(sc & 0xfff, rm); n.ref[1] = stencil_ref(scb & 0xfff, rmb);
            if (sclear) {
                for (int f = 0; f < 2; f++) {
                    n.sop[f][0] = n.sop[f][1] = n.sop[f][2] = VK_STENCIL_OP_REPLACE;
                    n.sop[f][3] = VK_COMPARE_OP_ALWAYS;
                    n.wmask[f] = (ctx[0x10C] >> 16) & 0xff;
                    n.ref[f] = ctx[0x00A] & 0xff;
                }
            }
        }
        n.eds3_ncolor = dyn_ncolor;
        n.eds3_tmask = dyn_tmask;
        if (dyn_ncolor) memcpy(n.eds3_blend, dyn_blend, sizeof dyn_blend);
    }
    {
        Slot* sl = &D.slot[D.cur];
        u64* r = sl->recent[sl->ndraw % 8];
        r[0] = vs ? vs->addr : 0; r[1] = ps ? ps->addr : 0;
        sl->ndraw++;
        if ((u64)count * inst > sl->big_n) { sl->big_n = (u64)count * inst; sl->big_vs = r[0]; sl->big_ps = r[1]; }
    }
    if (g_gp.mode > 2) {
        GpKey q = g_gp.k[g_gp_pass];
        q.id[3] = q.id[1]; q.id[1] = q.dfmt ? q.id[1] : 0; q.id[2] = q.id[0]; q.id[0] = ps ? ps->addr : 0;
        q.ns = q.n = q.draws = q.idx = 0;
        int k = gp_key(&q);
        g_gp.k[k].draws++;
        g_gp.k[k].idx += (u64)count * inst;
        gp_mark(k);
    } else if (g_gp.mode) { g_gp.k[g_gp_pass].draws++; g_gp.k[g_gp_pass].idx += (u64)count * inst; }
    if (pass_start.held || __builtin_expect(pass_start.pending || queued_draws || g_probe.block, 0))
        queue_draw(pipe, set, push, GCN_PUSH_SIZE, &n, indexed, ibuf, ioff, itype, count, inst);
    else
        record_draw(&g_rec, pipe, set, push, GCN_PUSH_SIZE, &n, indexed, ibuf, ioff, itype, count, inst);
    g_last_drawn = D.draws - 1 - g_cap_base;
    if (g_cap_on) {
        // D1_CAPTURE_DRAWS=first-last: snapshot the targets after each of these draws too
        static int parsed; static u64 c_lo = 1, c_hi = 0;
        if (!parsed) {
            parsed = 1;
            const char* e = getenv("D1_CAPTURE_DRAWS");
            unsigned long long a, b;
            if (e && sscanf(e, "%llu-%llu", &a, &b) == 2) { c_lo = a; c_hi = b; }
            else if (e && sscanf(e, "%llu", &a) == 1) { c_lo = c_hi = a; }
        }
        if (g_last_drawn >= c_lo && g_last_drawn <= c_hi) end_rendering();
    }
#ifdef __APPLE__
    if (cp) cp_check(cp, col, slice, bind, dtype, ii, nw, push);
drawn:
#endif
    D.wctr++;
    if (kept) memset(col, 0, sizeof col);
    for (int i = 0; i < 8; i++)
        if (col[i]) { col[i]->gen++; col[i]->wstamp = D.wctr; }
    // linear (tile 8) colour targets are what the game reads back on the CPU: copy them into
    // game memory too, which otherwise keeps whatever was there before
    {
        static int wb = -1;
        if (wb < 0) wb = getenv("D1_NO_WRITEBACK") == NULL;
        for (int i = 0; i < 8 && wb; i++) {
            if (!col[i] || (ctx[0x31D + i * 15] & 0x1f) != 8 || col[i]->layers > 1 || depth_surface(col[i]->addr)) continue;
            u32 bpp = fmt_bytes(col[i]->fmt), pitch = ((ctx[0x319 + i * 15] & 0x7ff) + 1) * 8;
            if (!bpp || pitch < col[i]->w) continue;
            u64 len = (u64)pitch * (col[i]->h - 1) * bpp + (u64)col[i]->w * bpp;
            VkBuffer gb;
            u64 go;
            if (d1_vk_guest_buffer(col[i]->addr, len, &gb, &go)) {
                static int said;
                if (d1vk_mirrored(col[i]->addr) && !said++) d1_log("[target] linear target 0x%010lx is not copied back: its map is kept on the GPU", col[i]->addr);
                continue;
            }
            VkBufferImageCopy c = {go, pitch, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {col[i]->w, col[i]->h, 1}};
            int k = 0;
            while (k < g_nwb && (g_wb[k].img != col[i]->img || g_wb[k].buf != gb || memcmp(&g_wb[k].c, &c, sizeof c))) k++;
            if (k < g_nwb) { tex_note_write(col[i]->addr, len); continue; }
            u64 a = col[i]->addr, b = a + len;
            static u64 seen[16];
            static int nseen;
            int q = 0;
            while (q < nseen && seen[q] != a) q++;
            if (q == nseen && nseen < 16) {
                seen[nseen++] = a;
                d1_log("[target] linear target 0x%010lx %ux%u is copied back to game memory (%lu KB, PS 0x%lx)", a, col[i]->w, col[i]->h, len >> 10, ps ? ps->addr : 0);
            }
            for (k = 0; k < g_nwb && (g_wb[k].a >= b || a >= g_wb[k].b); k++) {}
            if (g_nwb == 8 || k < g_nwb) writeback_flush();  // full, or the same memory from another image: keep the order
            g_wb[g_nwb].img = col[i]->img; g_wb[g_nwb].buf = gb; g_wb[g_nwb].a = a; g_wb[g_nwb].b = b; g_wb[g_nwb++].c = c;
            tex_note_write(col[i]->addr, len);
            if (D.nwr < MAX_WRITES) { D.wr[D.nwr].a = col[i]->addr; D.wr[D.nwr].b = col[i]->addr + len; D.nwr++; }
        }
    }
    if (dep && ((dctl & 4) || ((dctl & 1) && dep->aview && (ctx[0x10C] >> 16 & 0xff)))) { dep->gen++; dep->wstamp = D.wctr; }  // depth or stencil written
out:
    D.pass_same_targets = 0;
    if (t_emit) D.emit_ns += d1_prof_now() - t_emit;
    else if (t_res) D.res_ns += d1_prof_now() - t_res;
    __atomic_store_n(&g_holder, 0, __ATOMIC_RELAXED); pthread_mutex_unlock(&D.m);
}

// ------------------------------------------------------------------------------------------
static int make_placeholders(void) {
    // 2D (6 layers, cube compatible), 3D, 1D (1 layer); 1x1 mid grey
    VkImageType types[3] = {VK_IMAGE_TYPE_2D, VK_IMAGE_TYPE_3D, VK_IMAGE_TYPE_1D};
    for (int i = 0; i < 3; i++) {
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, i == 0 ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0, types[i],
                                VK_FORMAT_R8G8B8A8_UNORM, {1, 1, 1}, 1, i == 0 ? 6 : 1, VK_SAMPLE_COUNT_1_BIT,
                                VK_IMAGE_TILING_OPTIMAL, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE};
        CK(vkCreateImage(D.dev, &ii, NULL, &D.ph_img[i]));
        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(D.dev, D.ph_img[i], &mr);
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
        CK(vkAllocateMemory(D.dev, &ai, NULL, &D.ph_mem[i]));
        CK(vkBindImageMemory(D.dev, D.ph_img[i], D.ph_mem[i], 0));
    }
    struct { int img; VkImageViewType t; u32 layers; } v[6] = {
        {2, VK_IMAGE_VIEW_TYPE_1D, 1}, {0, VK_IMAGE_VIEW_TYPE_2D, 1}, {1, VK_IMAGE_VIEW_TYPE_3D, 1},
        {0, VK_IMAGE_VIEW_TYPE_CUBE, 6}, {2, VK_IMAGE_VIEW_TYPE_1D_ARRAY, 1}, {0, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 1}};
    for (int i = 0; i < 6; i++) {
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, D.ph_img[v[i].img], v[i].t, VK_FORMAT_R8G8B8A8_UNORM,
                                    {0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, v[i].layers}};
        CK(vkCreateImageView(D.dev, &vi, NULL, &D.ph_view[i]));
    }
    {  // integer stand-in: 1x1 zero, R8G8B8A8_UINT
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D, VK_FORMAT_R8G8B8A8_UINT, {1, 1, 1}, 1, 1,
                                VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                                VK_SHARING_MODE_EXCLUSIVE};
        CK(vkCreateImage(D.dev, &ii, NULL, &D.ph_uimg));
        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(D.dev, D.ph_uimg, &mr);
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
        CK(vkAllocateMemory(D.dev, &ai, NULL, &D.ph_umem));
        CK(vkBindImageMemory(D.dev, D.ph_uimg, D.ph_umem, 0));
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, D.ph_uimg, VK_IMAGE_VIEW_TYPE_2D, VK_FORMAT_R8G8B8A8_UINT,
                                    {0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        CK(vkCreateImageView(D.dev, &vi, NULL, &D.ph_uview));
    }
    // fill them, and leave them in GENERAL layout
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    vkBeginCommandBuffer(D.cb, &bi);
    for (int i = 0; i < 3; i++) {
        VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                                  VK_IMAGE_LAYOUT_GENERAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, D.ph_img[i],
                                  {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS}};
        vkCmdPipelineBarrier(D.cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &b);
        VkClearColorValue grey = {{0.5f, 0.5f, 0.5f, 1.0f}};
        VkImageSubresourceRange rr = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS};
        vkCmdClearColorImage(D.cb, D.ph_img[i], VK_IMAGE_LAYOUT_GENERAL, &grey, 1, &rr);
    }
    {
        VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                                  VK_IMAGE_LAYOUT_GENERAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, D.ph_uimg,
                                  {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        vkCmdPipelineBarrier(D.cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &b);
        VkClearColorValue z = {.uint32 = {0, 0, 0, 0}};
        VkImageSubresourceRange rr = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(D.cb, D.ph_uimg, VK_IMAGE_LAYOUT_GENERAL, &z, 1, &rr);
    }
    vkEndCommandBuffer(D.cb);
    VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, NULL, 0, NULL, NULL, 1, &D.cb, 0, NULL};
    pthread_mutex_lock(d1vk_lock());
    VkResult r = vkQueueSubmit(d1vk_queue(), 1, &si, D.fence);
    pthread_mutex_unlock(d1vk_lock());
    CK(r);
    vkWaitForFences(D.dev, 1, &D.fence, 1, UINT64_MAX);
    vkResetFences(D.dev, 1, &D.fence);
    vkResetCommandPool(D.dev, D.pool, 0);
    return 0;
}

// Compiled pipelines are kept between runs in ~/.cache/d1native, on Windows in %LOCALAPPDATA%/d1native, which has no
// HOME unless a shell sets it (built on this machine, never shared).
static void pcache_open(void) {
#ifdef _WIN32
    const char* local = getenv("LOCALAPPDATA");
    if (!local || !*local) { d1_log("[draw] pipeline cache: none (no LOCALAPPDATA)"); return; }
    snprintf(D.pcache_path, sizeof D.pcache_path, "%s/d1native", local);
#else
    const char* x = getenv("XDG_CACHE_HOME");
    const char* home = getenv("HOME");
    if (x && *x) snprintf(D.pcache_path, sizeof D.pcache_path, "%s/d1native", x);
    else if (home) snprintf(D.pcache_path, sizeof D.pcache_path, "%s/.cache/d1native", home);
    else { d1_log("[draw] pipeline cache: none (no HOME)"); return; }
#endif
    // The folders above it too: a home without .cache lost every shader at the end of each run, without a word.
    for (char* p = D.pcache_path + 1; (p = strchr(p, '/')); p++) { *p = 0; mkdir(D.pcache_path, 0755); *p = '/'; }
    if (mkdir(D.pcache_path, 0755) && errno != EEXIST) d1_log("[draw] pipeline cache: can't make %s (%s): shaders are built again at every start", D.pcache_path, strerror(errno));
    strncat(D.pcache_path, "/pipelines.bin", sizeof D.pcache_path - strlen(D.pcache_path) - 1);
    void* data = NULL;
    size_t len = 0;
    FILE* f = fopen(D.pcache_path, "rb");
    if (f) {
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (n > 0 && (data = malloc((size_t)n)) && fread(data, 1, (size_t)n, f) == (size_t)n) len = (size_t)n;
        fclose(f);
    }
    VkPipelineCacheCreateInfo ci = {VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO, NULL, 0, len, data};
    if (vkCreatePipelineCache(D.dev, &ci, NULL, &D.pcache)) {  // stale or from another driver: start empty
        ci.initialDataSize = 0; ci.pInitialData = NULL;
        if (vkCreatePipelineCache(D.dev, &ci, NULL, &D.pcache)) D.pcache = VK_NULL_HANDLE;
    }
    if (D.pcache) d1_log("[draw] pipeline cache: %s (%zu KB loaded)", D.pcache_path, len / 1024);
    free(data);
}
static int pcache_busy;
static void* pcache_write(void* npipes) {
    size_t n = 0;
    void* buf = NULL;
    if (!vkGetPipelineCacheData(D.dev, D.pcache, &n, NULL) && n) buf = malloc(n);
    if (buf && !vkGetPipelineCacheData(D.dev, D.pcache, &n, buf)) {
        char tmp[540];
        snprintf(tmp, sizeof tmp, "%s.tmp", D.pcache_path);
        FILE* f = fopen(tmp, "wb");
        int ok = 0;
        if (f) {
            ok = fwrite(buf, 1, n, f) == n;
            ok &= fclose(f) == 0;
            ok = ok && !rename(tmp, D.pcache_path);
            if (ok) __atomic_store_n(&D.pipes_saved, (int)(intptr_t)npipes, __ATOMIC_RELAXED);
        }
        static int said;
        if (!ok && !said) said = 1, d1_log("[draw] pipeline cache: can't write %s (%s)", tmp, strerror(errno));
    }
    free(buf);
    __atomic_store_n(&pcache_busy, 0, __ATOMIC_RELEASE);
    return NULL;
}
// On a thread of its own: the file grows to tens of MB, and the caller records the frame.
// The driver keeps the cache locked while it writes it out, so whoever builds a pipeline waits: in play once a minute, else
// (loading, orbit) at each call.
static void pcache_save(void) {
    int ver = D.npipes + (int)atomic_load_explicit(&D.gpl_lto_upgrades, memory_order_relaxed);
    if (!D.pcache || ver == __atomic_load_n(&D.pipes_saved, __ATOMIC_RELAXED)) return;
#ifdef __APPLE__
    static u64 last;
    if (atomic_load_explicit(&g_frame_draws, memory_order_relaxed) >= 500 && last && now_ns() - last < 60000000000ull) return;
    last = now_ns();
#endif
    if (__atomic_exchange_n(&pcache_busy, 1, __ATOMIC_ACQUIRE)) return;
    pthread_t t;
    if (pthread_create(&t, NULL, pcache_write, (void*)(intptr_t)ver)) __atomic_store_n(&pcache_busy, 0, __ATOMIC_RELEASE);
    else pthread_detach(t);
}

// At the end of the run, on the caller's thread: what the last minute built.
void d1_draw_save_pipelines(void) {
    int ver = D.npipes + (int)atomic_load_explicit(&D.gpl_lto_upgrades, memory_order_relaxed);
    if (!D.pcache || ver == __atomic_load_n(&D.pipes_saved, __ATOMIC_RELAXED)) return;
    for (int i = 0; i < 200 && __atomic_exchange_n(&pcache_busy, 1, __ATOMIC_ACQUIRE); i++) {
        if (i == 199) return;
        usleep(10000);
    }
    pcache_write((void*)(intptr_t)ver);
}

int d1_draw_init(void) {
    D.dev = d1vk_device();
    D.fb = d1vk_feedback_loop();
    D.eds3_ok = d1vk_eds3();
#ifdef VK_EXT_extended_dynamic_state3
    if (D.eds3_ok) d1vk_eds3_fns(&D.eds3);
#endif
    D.gpl_ok = d1vk_gpl();
    D.merge_passes = !env_on("D1_NO_PASS_MERGE");
    for (int i = 0; i < NSLOT; i++) {
        Slot* sl = &D.slot[i];
        VkCommandPoolCreateInfo cpi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL, 0, d1vk_queue_family()};
        CK(vkCreateCommandPool(D.dev, &cpi, NULL, &sl->pool));
        VkCommandBuffer cbs[2];
        VkCommandBufferAllocateInfo cai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, sl->pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 2};
        CK(vkAllocateCommandBuffers(D.dev, &cai, cbs));
        sl->cb = cbs[0];
        sl->tex_cb = cbs[1];
        VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        CK(vkCreateFence(D.dev, &fi, NULL, &sl->fence));
    }
    D.cb = D.slot[0].cb; D.pool = D.slot[0].pool; D.fence = D.slot[0].fence;
    if (d1vk_has_timeline() && !getenv("D1_SYNC_IRQ")) {
        VkSemaphoreTypeCreateInfo ti = {VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO, NULL, VK_SEMAPHORE_TYPE_TIMELINE, 0};
        VkSemaphoreCreateInfo sci = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &ti};
        if (vkCreateSemaphore(D.dev, &sci, NULL, &D.tl) == VK_SUCCESS) D.async_irq = 1;
    }
    par_init();
    d1_log("[draw] end-of-frame interrupts: %s", D.async_irq ? "signalled when the GPU finishes, while the next frame is recorded" :
           getenv("D1_SYNC_IRQ") ? "the GPU thread waits for the GPU (D1_SYNC_IRQ)" : "the GPU thread waits for the GPU (no timeline semaphores)");
    {
        VkPhysicalDeviceProperties pp;
        vkGetPhysicalDeviceProperties(d1vk_physical(), &pp);
        D.ts_period = pp.limits.timestampPeriod;
        D.tsok = pp.limits.timestampComputeAndGraphics && D.ts_period > 0;
        for (int i = 0; i < NSLOT && D.tsok; i++) {
            VkQueryPoolCreateInfo qi = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, NULL, 0, VK_QUERY_TYPE_TIMESTAMP, 2};
            if (vkCreateQueryPool(D.dev, &qi, NULL, &D.slot[i].qp)) D.tsok = 0;
        }
        const char* gp = getenv("D1_GPU_PASSES");
        g_gp.mode = gp && D.tsok ? atoi(gp) : 0;
        g_gp.nkey = 1;
        const char* ev = getenv("D1_GPU_PASSES_EVERY");
        g_gp.every = ev ? atoi(ev) : 1;
        for (int i = 0; i < NSLOT && g_gp.mode; i++) {
            VkQueryPoolCreateInfo qi = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, NULL, 0, VK_QUERY_TYPE_TIMESTAMP, GP_MARKS};
            g_gp.key[i] = malloc(GP_MARKS * sizeof *g_gp.key[i]);
            if (!g_gp.key[i] || vkCreateQueryPool(D.dev, &qi, NULL, &g_gp.qp[i])) { g_gp.mode = 0; d1_log("[gpupass] the driver has no room for %d timestamps: off", GP_MARKS); }
        }
        VkPhysicalDeviceFeatures2 ft = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        vkGetPhysicalDeviceFeatures2(d1vk_physical(), &ft);
        D.max_aniso = ft.features.samplerAnisotropy ? pp.limits.maxSamplerAnisotropy : 1;
        D.max_lod_bias = pp.limits.maxSamplerLodBias;
        if (g_gp.mode == 2 && !ft.features.pipelineStatisticsQuery) { g_gp.mode = 1; d1_log("[gpupass] no pipeline statistics on this device"); }
        for (int i = 0; i < NSLOT && g_gp.mode == 2; i++) {
            VkQueryPoolCreateInfo qi = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, NULL, 0, VK_QUERY_TYPE_PIPELINE_STATISTICS, GP_PASSQ,
                VK_QUERY_PIPELINE_STATISTIC_INPUT_ASSEMBLY_VERTICES_BIT | VK_QUERY_PIPELINE_STATISTIC_VERTEX_SHADER_INVOCATIONS_BIT |
                VK_QUERY_PIPELINE_STATISTIC_CLIPPING_PRIMITIVES_BIT | VK_QUERY_PIPELINE_STATISTIC_FRAGMENT_SHADER_INVOCATIONS_BIT};
            g_gp.skey[i] = malloc(GP_PASSQ * sizeof *g_gp.skey[i]);
            if (!g_gp.skey[i] || vkCreateQueryPool(D.dev, &qi, NULL, &g_gp.sqp[i])) g_gp.mode = 1;
        }
        g_gp.want = g_gp.mode;
        D.t_last = now_ns();
    }
    // one descriptor set layout: images at 0..31, samplers at 32..63 (vertex and pixel ranges)
    VkDescriptorSetLayoutBinding b[BIND_COUNT];
    for (int i = 0; i < BIND_COUNT; i++)
        b[i] = (VkDescriptorSetLayoutBinding){(u32)i, i < 32 ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLER, 1,
                                              VK_SHADER_STAGE_ALL_GRAPHICS, NULL};
    VkDescriptorSetLayoutCreateInfo dl = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, NULL, 0, BIND_COUNT, b};
    CK(vkCreateDescriptorSetLayout(D.dev, &dl, NULL, &D.dsl));
    VkPushConstantRange pcr = {VK_SHADER_STAGE_ALL_GRAPHICS, 0, GCN_PUSH_SIZE};
    VkPipelineLayoutCreateInfo pli = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, NULL, 0, 1, &D.dsl, 1, &pcr};
    CK(vkCreatePipelineLayout(D.dev, &pli, NULL, &D.pl));
    if (!getenv("D1_NO_PIPELINE_CACHE")) pcache_open();
    VkDescriptorPoolSize ps[2] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, MAX_SETS * 32}, {VK_DESCRIPTOR_TYPE_SAMPLER, MAX_SETS * 32}};
    VkDescriptorPoolCreateInfo dpi = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, NULL, 0, MAX_SETS, 2, ps};
    for (int i = 0; i < NSLOT; i++) CK(vkCreateDescriptorPool(D.dev, &dpi, NULL, &D.slot[i].dpool));
    D.dpool = D.slot[0].dpool;
    // upload ring
    VkBufferCreateInfo ubi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, UPLOAD_SIZE, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_SHARING_MODE_EXCLUSIVE};
    CK(vkCreateBuffer(D.dev, &ubi, NULL, &D.up_buf));
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(D.dev, D.up_buf, &mr);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size,
                               d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
    CK(vkAllocateMemory(D.dev, &ai, NULL, &D.up_mem));
    CK(vkBindBufferMemory(D.dev, D.up_buf, D.up_mem, 0));
    CK(vkMapMemory(D.dev, D.up_mem, 0, UPLOAD_SIZE, 0, (void**)&D.up_map));
    if (make_placeholders()) return -1;
    // texture staging
    {
        u64 ring = TEX_STAGE_RING;
#ifdef _WIN32
        // Windows shares at most half of the RAM with the GPU, and the game's own memory needs most of that
        if (d1w_ram() < 12ull << 30) ring = TEX_STAGE_RING_SMALL;
#endif
        D.tex_on = tex_stage_init(&D.ts, D.dev, ring, TEX_STAGE / NSLOT, TEX_STAGE_SPILL) ||
                   (ring > TEX_STAGE_RING_SMALL && tex_stage_init(&D.ts, D.dev, TEX_STAGE_RING_SMALL, TEX_STAGE / NSLOT, TEX_STAGE_SPILL));
        VkFormatProperties fp;
        vkGetPhysicalDeviceFormatProperties(d1vk_physical(), VK_FORMAT_BC1_RGBA_UNORM_BLOCK, &fp);
        D.bc_ok = (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) != 0;
        {
            VkFormatProperties dp;
            vkGetPhysicalDeviceFormatProperties(d1vk_physical(), VK_FORMAT_D32_SFLOAT_S8_UINT, &dp);
            u32 need = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
            D.has_stencil = (dp.optimalTilingFeatures & need) == need && !getenv("D1_NO_STENCIL");
            D.dfmt = D.has_stencil ? VK_FORMAT_D32_SFLOAT_S8_UINT : VK_FORMAT_D32_SFLOAT;
            d1_log("[draw] depth buffers: %s", D.has_stencil ? "32-bit depth + 8-bit stencil" : "32-bit depth only (no stencil on this GPU)");
        }
        // budget: most of the GPU's own memory (the game's textures all fit in its ~3.5 GB, but each
        // shape/view of the same memory is a separate image); too small a budget makes loading
        // screens evict and re-upload the same textures over and over
        {
            u32 ne = 0;
            vkEnumerateDeviceExtensionProperties(d1vk_physical(), NULL, &ne, NULL);
            VkExtensionProperties* ep = calloc(ne ? ne : 1, sizeof *ep);
            vkEnumerateDeviceExtensionProperties(d1vk_physical(), NULL, &ne, ep);
            D.mem_budget_ok = -1;
            for (u32 i = 0; i < ne; i++)
                if (!strcmp(ep[i].extensionName, VK_EXT_MEMORY_BUDGET_EXTENSION_NAME)) D.mem_budget_ok = 1;
            free(ep);
        }
        const char* bud = getenv("D1_TEX_BUDGET_MB");
        VkPhysicalDeviceMemoryProperties mp;
        vkGetPhysicalDeviceMemoryProperties(d1vk_physical(), &mp);
        u64 vram = 0;
        for (u32 i = 0; i < mp.memoryHeapCount; i++)
            if ((mp.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) && mp.memoryHeaps[i].size > vram) vram = mp.memoryHeaps[i].size;
        vram -= vram > d1vk_mirror_size() ? d1vk_mirror_size() : 0;
        u64 auto_b = vram > (2ull << 30) ? (vram - (1536ull << 20)) * 3 / 4 : (1ull << 30);
        if (auto_b < (1ull << 30)) auto_b = 1ull << 30;
        if (auto_b > (6ull << 30)) auto_b = 6ull << 30;
        D.tex_budget = bud ? (u64)atoi(bud) << 20 : auto_b;
        D.spare_max = vram / 16 < (256ull << 20) ? vram / 16 : 256ull << 20;
        d1_log("[draw] textures: up to %lu MB of GPU memory (%lu MB on this GPU, %s)", D.tex_budget >> 20, vram >> 20,
               D.mem_budget_ok > 0 ? "less when the GPU runs short" : "the driver doesn't report free memory");
        if (!D.tex_on) d1_log("[draw] no staging memory for textures: they show as grey");
        else if (!D.bc_ok) d1_log("[draw] this GPU can't sample BC-compressed images: most textures show as grey");
    }
    // shadow copies: host-visible, addressable by shaders through the page table
    {
        VkBufferCreateInfo sbi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, SHADOW_SIZE,
                                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VK_SHARING_MODE_EXCLUSIVE};
        VkMemoryRequirements smr;
        VkMemoryAllocateFlagsInfo saf = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, NULL, VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, 0};
        if (vkCreateBuffer(D.dev, &sbi, NULL, &D.sh_buf) == VK_SUCCESS) {
            vkGetBufferMemoryRequirements(D.dev, D.sh_buf, &smr);
            VkMemoryAllocateInfo sai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &saf, smr.size,
                                        d1vk_find_mem(smr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
            u32 host = sai.memoryTypeIndex, win = d1vk_find_window(smr.memoryTypeBits);
            u8* cpu = win != ~0u ? malloc(SHADOW_SIZE) : NULL;
            if (cpu) sai.memoryTypeIndex = win;
            VkResult ar = vkAllocateMemory(D.dev, &sai, NULL, &D.sh_mem);
            if (ar && cpu) { free(cpu); cpu = NULL; sai.memoryTypeIndex = host; ar = vkAllocateMemory(D.dev, &sai, NULL, &D.sh_mem); }
            if (ar == VK_SUCCESS && vkBindBufferMemory(D.dev, D.sh_buf, D.sh_mem, 0) == VK_SUCCESS &&
                vkMapMemory(D.dev, D.sh_mem, 0, SHADOW_SIZE, 0, (void**)&D.sh_map) == VK_SUCCESS) {
                VkBufferDeviceAddressInfo da = {VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, NULL, D.sh_buf};
                D.sh_dev = vkGetBufferDeviceAddress(D.dev, &da);
                d1vk_set_extra_map(SHADOW_VA, SHADOW_SIZE, D.sh_dev);
                if (cpu) { D.sh_gpu = D.sh_map; D.sh_map = cpu; }
                d1_log("[draw] per-draw data in %s memory", cpu ? "the GPU's" : "system");
                D.sh_ok = d1vk_extra_ok();
            }
        }
        if (!D.sh_ok) d1_log("[draw] descriptor-table shadow copies are unavailable; falling back to ordered writes");
    }
    u32 sdefault[4] = {0x92, 0, 0x500000, 0};  // clamp, linear
    get_sampler(sdefault);
    d1vk_geo_init(D.tl != VK_NULL_HANDLE);
    __atomic_store_n(&D.ok, 1, __ATOMIC_RELEASE);
    d1_log("[draw] draw execution ready (textures %s, eds3 %s, gpl %s)",
           D.tex_on ? "read from game memory" : "off: grey stand-ins",
           D.eds3_ok ? "on" : "off",
           D.gpl_ok ? "on" : "off");
    return 0;
}

void d1_draw_stats(void) {
    if (!D.ok && !D.draws) return;
    d1_log("[draw] %lu draws, %lu skipped (%s), %d targets, %d pipelines, %lu GPU batches, %lu writes and %lu fence labels kept in order on the GPU; "
           "images made: %lu target, %lu corner copy, %lu row, %lu volume, %lu stencil, %lu texture; %lu MB of target copies kept for reuse",
           D.draws, D.skipped, D.skip_reason[0] ? D.skip_reason : "-", D.ntg, D.npipes, D.flushes, D.deferred, D.labels,
           D.img_made[IMG_TARGET], D.img_made[IMG_SUB], D.img_made[IMG_ROW], D.img_made[IMG_VOL], D.img_made[IMG_S8], D.img_made[IMG_TEX], g_spare_bytes >> 20);
    d1_log("[draw] descriptor tables: %lu pointers redirected to copies, %lu constant buffers copied out of command streams; %lu texture-region copies, %lu reinterpreted targets, %lu compute image copies, %lu stencil copies, %lu targets copied back to game memory (%lu times early: a draw read one); %lu full barriers left out", P.redirected, P.cb_snaps, D.region_copies, D.alias_copies, D.cs_copies, D.stencil_copies, D.writebacks, D.wb_early, D.sync_skips);
    d1_log("[draw] batches run because of: interrupt %lu, end of submission %lu, DMA copy %lu, other %lu, write clash %lu, unqueueable write %lu; "
           "pipeline barriers: %lu memory, %lu image; %lu target views with a texture's channel selects",
           D.why[1], D.why[2], D.why[3], D.why[0], D.why[5], D.why[6], D.n_bar_mem, D.n_bar_img, D.swz_views);
    d1_log("[draw] DMA copies: %lu run on the GPU in order (%lu of them from CPU memory), %lu times a read had to wait for one; "
           "still the old way: %lu empty/huge, %lu odd fill, %lu self-overlap, %lu not GPU memory, %lu too many/no room, %lu source drawn to",
           D.dma_gpu, D.dma_staged, D.dma_waits, D.dma_why[0], D.dma_why[1], D.dma_why[2], D.dma_why[3], D.dma_why[4], D.dma_why[5]);
    d1_log("[draw] command-processor writes put in order through the upload ring: %lu", D.cp_staged);
    d1_log("[draw] pipelines: %lu built on worker threads, %lu taken from the driver's cache at once, %lu built on the GPU thread; %lu draws skipped while theirs was being built",
           D.pipe_async, D.pipe_cached, D.pipe_sync, D.pipe_skips);
#ifdef __APPLE__
    d1_log("[draw] batches sent early to a GPU with nothing to do: %lu", g_early_n);
#endif
    u64 pn[2], pt[2];
    for (int i = 0; i < 2; i++) pn[i] = atomic_load(&g_pw_n[i]), pt[i] = atomic_load(&g_pw_ns[i]);
    if (pn[0] + pn[1])
        d1_log("[draw] on the workers: %lu compiled (%.1f ms each), %lu found in the saved cache (%.1f ms each)",
               pn[0], pn[0] ? pt[0] / 1e6 / pn[0] : 0.0, pn[1], pn[1] ? pt[1] / 1e6 / pn[1] : 0.0);
    if (D.gpl_ok || atomic_load_explicit(&D.gpl_fast_links, memory_order_relaxed) ||
        atomic_load_explicit(&D.gpl_lto_hits, memory_order_relaxed)) {
        u64 fl = atomic_load_explicit(&D.gpl_fast_links, memory_order_relaxed);
        u64 fl_ns = atomic_load_explicit(&D.gpl_fast_link_ns, memory_order_relaxed);
        d1_log("[draw] GPL: %lu fast-links (%.2f ms total, %.3f ms avg), %lu LTO cache hits, %lu/%lu LTO upgrades done/queued; libs (pre=%lu fs=%lu fo=%lu); precomp (vs=%lu ps=%lu); %lu fallbacks",
               (unsigned long)fl, fl_ns / 1e6, fl ? (fl_ns / 1e6) / (double)fl : 0.0,
               (unsigned long)atomic_load_explicit(&D.gpl_lto_hits, memory_order_relaxed),
               (unsigned long)atomic_load_explicit(&D.gpl_lto_upgrades, memory_order_relaxed),
               (unsigned long)atomic_load_explicit(&D.gpl_lto_queued, memory_order_relaxed),
               (unsigned long)atomic_load_explicit(&D.gpl_pre_libs, memory_order_relaxed),
               (unsigned long)atomic_load_explicit(&D.gpl_fs_libs, memory_order_relaxed),
               (unsigned long)atomic_load_explicit(&D.gpl_fo_libs, memory_order_relaxed),
               (unsigned long)atomic_load_explicit(&D.gpl_precomp_vs, memory_order_relaxed),
               (unsigned long)atomic_load_explicit(&D.gpl_precomp_ps, memory_order_relaxed),
               (unsigned long)atomic_load_explicit(&D.gpl_fallbacks, memory_order_relaxed));
    }
    d1_log("[draw] texture bindings: %lu new descriptor sets, %lu reused from the draw before, %lu found by content, %lu batches ended early (sets used up), %lu (texture staging full); %lu barriers saved between DMA copies; %lu target rows copied for 1D reads; %lu draws with the depth bounds test; %lu shadow map draws not cut off at the near and far plane; %lu depth/stencil clears limited to a scissor rectangle; %lu depth buffers grown to their colour targets",
           D.ds_new, D.ds_reuse, D.ds_cached, D.ds_full, D.tex_short_flushes, D.dma_bar_saved, D.tex_row_copies, D.depth_bounds_draws, D.depth_clamp_draws, D.partial_clears, D.depth_grown);
    d1_log("[draw] fixed-function state: %lu driver calls, %lu draws needed none; table-dump lookups: %lu found by index, %lu needed the full search",
           (unsigned long)(g_rec.dyn_sets + atomic_load(&g_par.dyn_sets)), (unsigned long)(g_rec.dyn_skips + atomic_load(&g_par.dyn_skips)), (unsigned long)P.didx_hits, (unsigned long)P.didx_walks);
    d1_log("[draw] fence labels written at their pass's end: %lu", D.labels_waited);
    d1_log("[draw] pipeline, descriptor set and index buffer binds left out: %lu", g_rec.binds_skipped + atomic_load(&g_par.binds_skipped));
    if (g_par.n)
        d1_log("[record] %lu passes recorded on %d more threads: %lu draws in %lu runs (%lu of them by the drawing thread after all); it waited %.1f ms for them",
               g_par.passes, g_par.n, g_par.draws, g_par.runs, g_par.pool.helped, g_par.join_ns / 1e6);
    d1_log("[draw] pass reuse: %lu splits avoided (%lu render-area pixels), %lu prefixes queued (%lu draws), %lu pre-batch texture uploads (%lu re-uploads); unused depth: %lu detached, %lu kept in open pass",
           D.pass_merges, D.pass_merge_pixels, D.pass_prefixes, D.pass_prefix_draws, D.tex_pre_uploads, D.tex_pre_reuploads, D.dep_detached, D.dep_preserved);
    d1_log("[draw] stream buffers reused %lu times, %lu not copied (no room); %lu table copies without room",
           P.snap_reuse, P.snap_fail, P.ce_fail);
    if (d1_draw_flatten())
        d1_log("[draw] flattened loads: %lu per-draw blocks (%lu KB), %lu reused from the draw before, %lu without room; %lu table dumps went straight to game memory; %lu batches ended early for room",
               P.flat_fills, P.flat_dwords_total / 256, P.flat_reuse, P.flat_bad, P.ce_flat, D.why[7]);
    if (d1_draw_flatten())
        if (D.vsharp_direct) d1_log("[draw] D1_DIRECT_VSHARP: %lu buffer descriptors given a device address", D.vsharp_direct);
    if (d1_draw_flatten())
        d1_log("[draw] flattened draws: %lu with loads left reading tables from memory; %lu buffers read from table-dump memory copied at draws, %lu dumps copied for user-data pointers",
               g_unflat_draws, P.dump_snaps, P.dump_copies);
    if (D.tex_on)
        d1_log("[tex] %d texture slots, %d samplers, %lu MB on the GPU (GPU memory free: %ld MB); %lu uploads, %lu moved by the game and not uploaded again, %lu re-uploads (memory changed), %lu put off to a later batch, %lu evicted, %lu stale dropped; %lu MB untiled (%lu MB spilled, %lu MB spill pool, %lu spill allocs / %lu reuses); not handled (dfmt/nfmt/tile/type, then why: f format, l tiling, s slices, z size, m memory): %s",
               g_ntex, D.nsmp, D.tex_bytes >> 20, D.mem_budget_ok > 0 ? (long)(vram_room() >> 20) : -1L, D.tex_uploads, D.tex_shared, D.tex_reuploads, D.tex_deferred, D.tex_evicted, D.tex_stale, D.tex_upload_bytes >> 20,
               D.ts.spill_bytes >> 20, (D.ts.spill_capacity + D.ts.spill_pool_bytes) >> 20, D.ts.spill_allocs, D.ts.spill_reuses,
               D.tex_unsupported[0] ? D.tex_unsupported : "-");
    u64 t = now_ns(), span = t - D.t_last;
    if (span > 0) {
        double pct = 100.0 / (double)span;
        char split[160] = "";
        if (d1_ftl_now())
            snprintf(split, sizeof split, "; per draw: shader lookup %.1f%%, pipeline+textures+indices %.1f%%, state+draw %.1f%%; constant engine %.1f%%",
                     d1_prof_xlat_ns * pct, D.res_ns * pct, D.emit_ns * pct, d1_prof_ce_ns * pct);
        if (D.tsok)
            d1_log("[time] of the last %.1f s: GPU busy %.0f%%, game's GPU thread waiting on the GPU %.0f%%, recording draws %.0f%% "
                   "(of which starting batches %.0f%%, texture uploads %.0f%%), submitting %.0f%%%s",
                   span / 1e9, D.gpu_ns * pct, D.wait_ns * pct, D.rec_ns * pct, D.bb_ns * pct, D.tu_ns * pct, D.fl_ns * pct, split);
        if (D.tsok)
            d1_log("[time] waits: for a free batch slot %.0f%%, for a DMA copy %.0f%%, for a texture's memory %.0f%% (%.0f%% inside draws); "
                   "buffer checks %lu, %lu copied (%lu KB)",
                   D.w_slot * pct, D.w_dma * pct, D.w_tex * pct, D.w_draw * pct, P.n_snap, P.n_snapcopy, P.snap_bytes >> 10);
        else
            d1_log("[time] of the last %.1f s: waiting on the GPU %.0f%%, recording draws %.0f%% (no GPU timestamps)%s",
                   span / 1e9, D.wait_ns * pct, D.rec_ns * pct, split);
    }
    if (!g_gp.want || g_gp.every > 1) {  // what ended the passes, all of them
        char b[600]; int o = 0; u64 all = 0;
        for (int i = 0; i < 24 && g_ends[i].by; i++) {
            all += g_ends[i].n;
            if (g_ends[i].n && o < 500) o += snprintf(b + o, sizeof b - o, "%s%lu %s", o ? ", " : "", g_ends[i].n, g_ends[i].by);
            g_ends[i].n = 0;
        }
        if (all) d1_log("[pass] %lu passes; ended by: %s", all, b);
    }
    {
        char b[600]; int o = 0;
        for (int q = 0; q < 10; q++) {
            int m = -1;
            for (int i = 0; i < 64; i++) if (g_dma_kinds[i].count && (m < 0 || g_dma_kinds[i].count > g_dma_kinds[m].count)) m = i;
            if (m < 0) break;
            o += snprintf(b + o, sizeof b - o, "%s%lu of %lu bytes%s", o ? ", " : "", g_dma_kinds[m].count, g_dma_kinds[m].n, g_dma_kinds[m].fill ? " (fill)" : "");
            g_dma_kinds[m].count = 0;
        }
        memset(g_dma_kinds, 0, sizeof g_dma_kinds);
        if (o) d1_log("[pass] DMA copies: %s", b);
    }
#ifdef __APPLE__
    cp_report();
    far_shadow_report();
    {
        char b[400] = "";
        int o = 0;
        for (int i = 1; i < 15; i++)
            if (g_between[i] && o < 350) { o += snprintf(b + o, sizeof b - o, "%s%lu %s", o ? ", " : "", g_between[i], g_gp_names[i]); g_between[i] = 0; }
        if (o) d1_log("[pass] between two passes: %s", b);
    }
#ifdef __APPLE__
    if (g_rects | g_rects_gs | g_fans | g_strips[0] | g_strips[1])
        d1_log("[pass] rect lists: %lu drawn as triangles, %lu through a geometry shader; %lu fans; strips that never restart: %lu as they are, %lu rewritten",
               g_rects, g_rects_gs, g_fans, g_strips[0], g_strips[1]);
    g_rects = g_rects_gs = g_fans = g_strips[0] = g_strips[1] = 0;
#endif
    if (g_nlight) d1_log("[pass] %lu barriers let the next pass's vertices start early", g_nlight);
    g_nlight = 0;
    if (g_kept) d1_log("[pass] %lu draws without colour kept the pass open", g_kept);
    g_kept = 0;
#endif
    if (ab_what()) {
        d1_log("[ab] %s: %s%s; GPU busy %.1f ms/s", ab_what(), g_turn != 1 ? "on" : "off", g_turn == 2 ? ", passes timed (slower)" : "", D.gpu_ns / 1e6 / (span / 1e9));
        g_turn = (g_turn + 1) % (g_turn_gp > 0 ? 3 : 2);
    }
    if (g_probe.asked) d1_log("[draw] light probes: %lu asked, %lu counted, %lu of them saw the light, %lu too late", g_probe.asked, g_probe.counted, g_probe.seen, g_probe.dropped);
    g_probe.asked = g_probe.counted = g_probe.seen = g_probe.dropped = 0;
    gp_report(span / 1e9);
    d1vk_geo_stats(span / 1e9);
    if (D.tu_worst) d1_log("[time] the frame with most new textures spent %.1f ms on %.1f MB (%.1f ms of it making the images)", D.tu_worst / 1e6, D.tu_worst_bytes / 1048576.0, D.tu_worst_img / 1e6);
    D.gpu_ns = D.wait_ns = D.rec_ns = D.bb_ns = D.tu_ns = D.fl_ns = D.tu_worst = 0;
    D.res_ns = D.emit_ns = d1_prof_xlat_ns = d1_prof_ce_ns = 0;
    D.w_slot = D.w_dma = D.w_tex = D.w_draw = P.n_snap = P.n_snapcopy = P.snap_bytes = 0;
    D.t_last = t;
    pcache_save();
}

void d1_draw_execute(const u32* ctx, const u32* sh, const u32* uc, ShaderEnt* vs, ShaderEnt* ps, const DrawInfo* di, const DrawImages* img) {
#ifdef __APPLE__
    if (far_shadow_skip(ctx, sh, vs, ps, di)) return;
#endif
    if (d1_split) { draw_send(ctx, sh, uc, vs, ps, di, img); return; }
    u64 t0 = now_ns();
    draw_execute_inner(ctx, sh, uc, vs, ps, di, img, NULL);
    D.rec_ns += now_ns() - t0;  // includes waits for a free batch slot (those are also in wait_ns)
}
void d1_draw_run(const u32* ctx, const void* msg) {  // the recorder: a draw that came through the queue
    const DrawMsg* m = msg;
    u64 t0 = now_ns();
    D.sh_to = m->sh_to;
    draw_execute_inner(ctx, NULL, NULL, m->vs, m->ps, &m->di, NULL, m);
    D.rec_ns += now_ns() - t0;
    if (split_check()) { memcpy(g_got.msg, m, sizeof *m + m->buf_at * 4 + m->nbuf * sizeof(DrawBuf)); g_got.ctx = ctx; }
}

// ------------------------------------------------------------------------------------------
// D1_COMPUTE=1: translated compute dispatches. Each one is run and waited for, after what came before it: the
// descriptors it reads are those of the dispatch, and what it stored through buffers is in game memory afterwards.
// image_store writes the render target only (cs_storage_target).
// shortcut: a GPU stall per dispatch; record it into the batch instead once it is known to be right in game.
void d1_draw_compute_sync(void) {
    if (d1_split) d1_split_drain(DRAIN_COPY);  // the recorder is idle, and copies made of memory are made again
    d1_draw_flush();
    // the list of copies still to run is empty now: a descriptor read under D.m must not come to drain the queue
    if (d1_split) d1_split_drain(DRAIN_COPY);
}
static int cs_state(void) {
    if (D.cs_set) return 0;
    VkDescriptorSetLayoutBinding b[BIND_CS_COUNT];
    for (int i = 0; i < BIND_CS_COUNT; i++)
        b[i] = (VkDescriptorSetLayoutBinding){(u32)i, i < 16 ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE : i < BIND_CS_SMP ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLER,
                                              1, VK_SHADER_STAGE_COMPUTE_BIT, NULL};
    VkDescriptorSetLayoutCreateInfo dl = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, NULL, 0, BIND_CS_COUNT, b};
    CK(vkCreateDescriptorSetLayout(D.dev, &dl, NULL, &D.cs_dsl));
    VkPushConstantRange pcr = {VK_SHADER_STAGE_COMPUTE_BIT, 0, GCN_PUSH_SIZE};
    VkPipelineLayoutCreateInfo pli = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, NULL, 0, 1, &D.cs_dsl, 1, &pcr};
    CK(vkCreatePipelineLayout(D.dev, &pli, NULL, &D.cs_pl));
    VkDescriptorPoolSize ps[3] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 16}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 16}, {VK_DESCRIPTOR_TYPE_SAMPLER, 16}};
    VkDescriptorPoolCreateInfo dpi = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, NULL, 0, 1, 3, ps};
    VkDescriptorPool pool;
    CK(vkCreateDescriptorPool(D.dev, &dpi, NULL, &pool));
    VkDescriptorSetAllocateInfo dai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, NULL, pool, 1, &D.cs_dsl};
    CK(vkAllocateDescriptorSets(D.dev, &dai, &D.cs_set));  // one set: no dispatch is in flight when the next is made
    return 0;
}
static VkPipeline cs_pipeline(ShaderEnt* e) {
    ShaderEnt* c = e->canon ? e->canon : e;
    if (!c->module) {
        VkShaderModule mod = make_module(c->spirv, c->spirv_words);
        if (!mod) return VK_NULL_HANDLE;
        VkComputePipelineCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
            .stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0, VK_SHADER_STAGE_COMPUTE_BIT, mod, "main", NULL},
            .layout = D.cs_pl};
        VkPipeline pipe = VK_NULL_HANDLE;
        if (vkCreateComputePipelines(D.dev, D.pcache, 1, &ci, NULL, &pipe)) pipe = VK_NULL_HANDLE;
        vkDestroyShaderModule(D.dev, mod, NULL);
        c->module = (void*)pipe;
    }
    return (VkPipeline)c->module;
}
// The render target an image_store goes to: a 2D image's first level and layer, its channels in their own order.
// Nothing is made or changed here but by cs_storage_usage(). A store never reaches game memory, so only a target a
// draw has already made is written: its memory is behind already, and nothing reads it there. Linear ones are
// refused, because draws copy those back for the CPU. A new image is refused: a partial write would lose its texels.
static const char* cs_storage_target(const u32 t[8], Target** out) {
    static const u8 channels[16] = {0, 1, 1, 2, 1, 2, 3, 3, 4, 4, 4, 2, 4, 3, 4, 0};
    u32 dfmt = (t[1] >> 20) & 0x3f, tile = (t[3] >> 20) & 0x1f, bpe = 0, blk = 0;
    if (t[3] >> 28 != 9 || (t[3] >> 12 & 0xf) || (t[5] & 0x1fff)) return "a storage image that is not a 2D first level and layer";
    if (tile == 8 || tile == 31) return "a linear storage image: the game can read it from memory";
    for (u32 i = 0; dfmt < 16 && i < channels[dfmt]; i++)
        if ((t[3] >> (3 * i) & 7) != 4 + i) return "a storage image with swapped channels";
    VkFormat f = dfmt < 16 ? tex_format(dfmt, (t[1] >> 26) & 0xf, &bpe, &blk) : VK_FORMAT_UNDEFINED;
    VkFormatProperties fp = {0};
    if (f && blk == 1) vkGetPhysicalDeviceFormatProperties(d1vk_physical(), f, &fp);
    if (!d1vk_storage_write() || !(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT)) return "a storage image format this GPU can't write";
    u64 base = (((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8) & ((1ull << 40) - 1);
    u32 w = (t[2] & 0x3fff) + 1, h = ((t[2] >> 14) & 0x3fff) + 1;
    Target* tg = find_target(base);
    if (!tg || tg->fresh) return "a storage image no draw has written";
    if (tg->depth || tg->swap || tg->layers != 1 || tg->fmt != f || tg->w < w || tg->h < h) return "a storage image over another kind of target";
    for (int i = tg_at(base, 0); i >= 0; i = tg_at(base, i + 1))
        if (D.tg[i].wstamp > tg->wstamp) return "a storage image over memory last drawn as something else";
    *out = tg;
    return NULL;
}
// Makes the image again with storage usage, contents kept, the first time it is written.
static const char* cs_storage_usage(Target* tg) {
    if (tg->storage) return NULL;
    VkImage old = tg->img;
    tg->storage = 1;
    grow_extent(tg, tg->w, tg->h);
    if (tg->img != old) return NULL;
    tg->storage = 0;
    return "no storage image";
}
const char* d1_draw_dispatch_compute(ShaderEnt* e, const u32* user, u32 gx, u32 gy, u32 gz) {
    if (!D.ok) return "no GPU";
    const char* why = NULL;
    DescCtx dc = {user};
    u64 wa[GCN_MAX_STORES], wn[GCN_MAX_STORES];
    int nw = 0;
    pthread_mutex_lock(&D.m);
    __atomic_store_n(&g_holder, thread_id(), __ATOMIC_RELAXED);  // descriptor reads know D.m is ours
    flush_locked();
    u64 table = d1vk_mem_table();  // reads the game's maps again
    for (int i = 0; i < e->nstores; i++) {  // the memory it can write: every store is kept inside its V#'s records
        u32 v[8];
        if (d1_desc_value(&dc, &e->stores[i], 4, v)) { why = "a written buffer's V# can't be read"; goto out; }
        u32 stride = (v[1] >> 16) & 0x3fff;
        u64 a = v[0] | (u64)(v[1] & 0xffff) << 32, n = (u64)v[2] * (stride ? stride : 1);
        if ((v[3] >> 30) || (v[1] >> 31) || (v[3] >> 23 & 1)) { why = "a written buffer that is swizzled or indexed by thread"; goto out; }
        if (!n) continue;
        if (n > (256u << 20)) { why = "a written buffer over 256 MiB"; goto out; }
        if (d1vk_mirrored(a) || d1vk_mirrored(a + n - 1)) { why = "it writes memory the GPU only has a copy of"; goto out; }
        wa[nw] = a; wn[nw++] = n;
    }
    if (cs_state()) { why = "no compute state"; goto out; }
    VkPipeline pipe = cs_pipeline(e);
    if (!pipe) { why = "no pipeline"; goto out; }
    begin_batch();
    if (!D.recording) { why = "no batch"; goto out; }
    Target* sto[STAGE_MAX_RES] = {0};
    u32 t[STAGE_MAX_RES][8];
    int ni = stage_images(e), ns = stage_samplers(e);
    for (int i = 0; i < ni; i++) {  // every refusal that can be known comes before anything is made
        memset(t[i], 0, sizeof t[i]);
        d1_desc_value(&dc, &e->images[i].ref, 8, t[i]);
        if (e->images[i].is_storage) {
            if ((why = cs_storage_target(t[i], &sto[i]))) goto out;
        } else if (view_on_drawn(&e->images[i], t[i])) {
            why = "a cube/array view on a drawn target";
            goto out;
        }
    }
    for (int i = 0; i < ni; i++)
        for (int j = 0; j < ni && sto[i]; j++)
            if (!sto[j] && ((((u64)t[j][0] | (u64)(t[j][1] & 0xff) << 32) << 8) & ((1ull << 40) - 1)) == sto[i]->addr) {
                why = "it samples the image it writes";
                goto out;
            }
    VkDescriptorImageInfo ii[STAGE_MAX_RES * 2];
    VkWriteDescriptorSet wr[STAGE_MAX_RES * 2];
    D.tex_short = 0;
    g_self_draw = 0;  // compute shaders that sample what they write are skipped above
    for (int i = 0; i < ni + ns; i++) {
        u32 binding;
        VkDescriptorType type;
        if (i >= ni) {
            u32 sv[8] = {0};
            d1_desc_value(&dc, &e->samplers[i - ni].ref, 4, sv);
            ii[i] = (VkDescriptorImageInfo){get_sampler(sv), VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
            binding = (u32)e->samplers[i - ni].binding;
            type = VK_DESCRIPTOR_TYPE_SAMPLER;
        } else {
            VkImageView view = sto[i] ? VK_NULL_HANDLE : texture_view(&e->images[i], t[i]);  // storage: below
            type = sto[i] ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            ii[i] = (VkDescriptorImageInfo){VK_NULL_HANDLE, view, VK_IMAGE_LAYOUT_GENERAL};
            binding = (u32)e->images[i].binding;
        }
        wr[i] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, D.cs_set, binding, 0, 1, type, &ii[i], NULL, NULL};
    }
    if (D.tex_short || !D.recording) { D.tex_short = 0; why = "no room for its textures"; goto out; }
    for (int i = 0; i < ni; i++) {
        if (!sto[i]) continue;
        if ((why = cs_storage_usage(sto[i]))) goto out;
        ii[i].imageView = sto[i]->view;
    }
    if (ni + ns) vkUpdateDescriptorSets(D.dev, (u32)(ni + ns), wr, 0, NULL);
    end_rendering();
    u8 push[GCN_PUSH_SIZE] = {0};
    u64 zero = d1vk_zero_page();
    memcpy(push, &table, 8);
    memcpy(push + GCN_PUSH_VS_USER, user, 64);
    memcpy(push + GCN_PUSH_VS_FLAT, &zero, 8);
    memcpy(push + GCN_PUSH_PS_FLAT, &zero, 8);  // compute: the page unmapped stores would reach (gcn_translate.c mem_store)
    // Before the dispatch, as writeback_flush() does: a resident page's table entry points at the GPU's copy, and a
    // store that landed there would be lost with it. Textures copied from that memory are stale too.
    for (int i = 0; i < nw; i++) {
        d1_geo_drop(wa[i], wn[i]);
        tex_note_write(wa[i], wn[i]);
    }
    memory_barrier();
    vkCmdBindPipeline(D.cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vkCmdBindDescriptorSets(D.cb, VK_PIPELINE_BIND_POINT_COMPUTE, D.cs_pl, 0, 1, &D.cs_set, 0, NULL);
    vkCmdPushConstants(D.cb, D.cs_pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, GCN_PUSH_SIZE, push);
    vkCmdDispatch(D.cb, gx, gy, gz);
    VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(D.cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
    memory_barrier();
    for (int i = 0; i < ni; i++)
        if (sto[i]) { sto[i]->gen++; sto[i]->wstamp = ++D.wctr; }
    flush_locked();
out:
    __atomic_store_n(&g_holder, 0, __ATOMIC_RELAXED);
    pthread_mutex_unlock(&D.m);
    return why;
}
