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
#include <sys/mman.h>
#include <unistd.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <emmintrin.h>
#include <sys/stat.h>

#include "render_int.h"
#include "spirv.h"
#include "vk_int.h"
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
#define REC_SHADOW (512u << 10)  // recorder-side tail per split shadow region (re-resolved flat blocks)
// Hybrid static vertex / index buffer DEVICE_LOCAL VRAM cache (Region A 64 KiB chunks + Region B exact spans),
// mapped below SHADOW_VA in the GPU page table via d1vk_set_extra_map2().
#define VRAM_CACHE_VA 0x790000000ull
#define VRAM_CACHE_MAX_SIZE (1024ull << 20)
_Static_assert(VRAM_CACHE_VA + VRAM_CACHE_MAX_SIZE <= SHADOW_VA, "VRAM cache overlaps shadow ring");
#define VRAM_CHUNK_SHIFT 16
#define VRAM_CHUNK_SIZE (1ull << VRAM_CHUNK_SHIFT)
#define VRAM_CHUNK_MASK (VRAM_CHUNK_SIZE - 1)
#define VRAM_ALIGN 256ull
// staging for texture uploads: parts a batch takes when it first uploads (few do)
#define TEX_STAGE (192u << 20)
#define NTSTAGE 4
#define SLOT_TSTAGE (TEX_STAGE / NTSTAGE)

typedef struct {
    u64 addr;
    u32 w, h;          // size of the image (the part the game actually draws to)
    u32 kw, kh;        // size from the target's pitch, part of how it's identified
    VkFormat fmt;
    int depth;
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
    // a copy of the top-left corner, for textures that describe a smaller image than the target
    VkImage sub_img;
    VkDeviceMemory sub_mem;
    VkImageView sub_view;
    u32 sub_w, sub_h;
    u64 sub_gen;
    int sub_fresh;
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
} Target;

typedef struct {
    void *vs, *gs, *ps;
    VkFormat color[8];
    VkFormat depth;
    u32 blend[8], target_mask, color_control;
    u32 topo_class;
} PipeKey;
_Static_assert(sizeof(PipeKey) % 8 == 0, "PipeKey is hashed as 64-bit words");

typedef struct { VkImage img; VkDeviceMemory mem; VkImageView view; } Garbage;
typedef struct {
    VkCommandPool pool;
    VkCommandBuffer cb;
    VkFence fence;
    VkDescriptorPool dpool;
    int pending;           // submitted, not yet known to be finished
    int stage;             // 1 + the texture staging part it uses, 0: none
    VkQueryPool qp;        // GPU timestamps at the batch's start and end
    int timed;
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
    int cur;
    VkCommandPool pool;  // current slot's
    VkCommandBuffer cb;
    VkFence fence;
    int recording, rendering;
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
    struct PipeEnt { PipeKey key; VkPipeline p; u32 h; int used; struct PipeJob* job; } *pt;  // open-addressed hash table
    u64 pipe_async, pipe_cached, pipe_skips, pipe_sync;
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
    _Alignas(128) u32 sh_from, sh_to;  // the part of it the batch being recorded still has to copy there
    u32 sh_res_hi, sh_vram_inv_hi;     // split mode: highest resolved flat-block offset & invalidation watermark
    u32 sh_rec_from, sh_rec_off, sh_rec_end;  // split mode: recorder-side tail slice in current shadow region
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
    u64 res_ns, emit_ns;  // D1_FRAME_TIMELINE: parts of rec_ns
    VkSemaphore tl;      // timeline semaphore: value n = the n-th batch submitted has finished
    u64 tl_val, tl_waits, retired_tl;  // last value signalled by a submit; highest batch known finished
    // DMA_DATA copies and fills the GPU runs in a batch (in order); tl: the batch's timeline value
#define MAX_DMA 8192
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
    struct { VkBuffer buf; u64 off, a; u32 len; u8 v[8]; } lab[64];  // fence labels waiting for the open pass to end
    int nlab;
    u64 labels_waited;
    u64 pass_sync;                      // g_sync when the open pass began
    u64 dma_bar_saved, ds_new, ds_reuse, ds_cached, ds_full, tex_row_copies, depth_bounds_draws, partial_clears, depth_grown;
    VkDescriptorSet last_set; u64 last_set_batch; int last_nw; u32 last_bind[64]; VkDescriptorImageInfo last_ii[64];
    int async_irq;
    int tsok;
    // stats
    u64 draws, skipped, flushes, region_copies, restart_rewrites;
    u64 cs_copies;
    char skip_reason[256];
    // textures read from game memory (see "textures" below)
    VkBuffer ts_buf;
    VkDeviceMemory ts_mem;
    u8* ts_map;
    u32 ts_off, ts_end, ts_next;
    int tex_on, bc_ok;
    VkFormat dfmt;  // depth targets: D32_SFLOAT_S8_UINT when the GPU has it
    int has_stencil;
    VkImage ph_uimg; VkDeviceMemory ph_umem; VkImageView ph_uview;  // 1x1 zero, unsigned int: placeholder for integer textures
    u64 now;  // time of the current draw
    u64 tex_dyn, tex_dyn_at, vram_room;  // limit from the GPU's free memory, when it was measured
    int mem_budget_ok;
    u64 tex_stale;
    u64 tex_uploads, tex_reuploads, tex_deferred, tex_evicted, tex_bytes, tex_budget, tex_upload_bytes;
    char tex_unsupported[256];
    // cross-platform static VB/IB DEVICE_LOCAL VRAM cache
    _Atomic u64 frame_id;
    VkBuffer vram_slab;
    VkDeviceMemory vram_mem;
    u64 vram_dev, vram_slab_size;
    u32 vram_chunk_cap;
    int vram_ok;
    int vram_wr_pend;  // 1 when a promotion copy to vram_slab still needs a transfer->shader/index barrier
    _Atomic int vram_rechecks;
    u64 vram_chunk_entries, vram_chunk_bytes;
    u64 vram_entries, vram_bytes;
    u64 vram_vb_hits, vram_vb_misses, vram_ib_hits, vram_ib_misses;
    u64 vram_promotions, vram_prom_deferred, vram_evictions, vram_invalidations;
    u64 vram_inv_cpu, vram_inv_overflow, vram_inv_gpu, vram_inv_verify;
    u64 vram_cpu_writes, vram_cpu_ranges, vram_cpu_merged, vram_cpu_overflows;
    u64 vram_large_ranges, vram_large_chunks;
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
static void image_barrier(VkImage img, int depth) {
    VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL, 0, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT,
                              VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, img,
                              {depth ? (VK_IMAGE_ASPECT_DEPTH_BIT | (D.has_stencil ? VK_IMAGE_ASPECT_STENCIL_BIT : 0)) : VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS}};
    vkCmdPipelineBarrier(D.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &b);
    D.n_bar_img++;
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
static void memory_barrier(void) {
    D.pass_pend = 0;
    D.npend = 0;
    D.bar_sync = g_sync;
    VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
    vkCmdPipelineBarrier(D.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
    D.n_bar_mem++;
    D.bar_tail = 1;
    D.vram_wr_pend = 0;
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
    if (on < 0) on = d1_ftl_now() != 0;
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
#define GP_MARKS 16384
#define GP_KEYS 512
#define GP_PASSQ 4096  // pipeline statistics: passes per batch
#define GP_STATS 4     // input vertices, vertex shader runs, clipping output primitives, fragment shader runs (bit order)
typedef struct { u64 id[4]; u32 w, h; VkFormat fmt, dfmt; int ncol; u64 ns, n, draws, idx, st[GP_STATS]; } GpKey;
static struct {
    int mode, nkey;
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
    for (u32 i = 0; g_gp.mode == 2 && i < g_gp.sn[slot]; i++) {
        u64 v[GP_STATS];
        if (vkGetQueryPoolResults(D.dev, g_gp.sqp[slot], i, 1, sizeof v, v, sizeof v, VK_QUERY_RESULT_64_BIT)) continue;
        for (int j = 0; j < GP_STATS; j++) g_gp.k[g_gp.skey[slot][i]].st[j] += v[j];
    }
    u32 n = g_gp.n[slot];
    if (!g_gp.mode || n < 2) return;
    if (vkGetQueryPoolResults(D.dev, g_gp.qp[slot], 0, n, n * 8ull, g_gp.ts, 8, VK_QUERY_RESULT_64_BIT)) return;
    for (u32 i = 0; i + 1 < n; i++) {
        GpKey* k = &g_gp.k[g_gp.key[slot][i]];
        if (g_gp.ts[i + 1] > g_gp.ts[i]) k->ns += (u64)((g_gp.ts[i + 1] - g_gp.ts[i]) * D.ts_period);
        k->n++;
    }
}
// Copies between passes, by what they are for: the mark before one is its own, the next one is "outside" again.
static const char* const g_gp_names[] = {"-", "the game's DMA", "inline write", "same memory, another format", "layers added", "target grown",
                                         "corner of a target", "the game's copy_rect", "target as 3D", "target row as 1D", "texture upload", "stencil for reading", "target back to memory"};
static void gp_copy(int what) {
    if (!g_gp.mode) return;
    GpKey q = {.id = {(u64)what, 0, ~0ull}};
    int k = gp_key(&q);
    g_gp.k[k].draws++;
    gp_mark(k);
}
static const char* vk_fmt_name(VkFormat f);
static void gp_report(double secs) {
    if (!g_gp.mode || secs <= 0) return;
    u64 all = 0;
    for (int i = 0; i < g_gp.nkey; i++) all += g_gp.k[i].ns;
    d1_log("[gpupass] %.1f ms of GPU work a second, by %s (%d kinds, %lu marks lost):", all / 1e6 / secs,
           g_gp.mode > 2 ? "pixel shader" : "render pass", g_gp.nkey - 1, g_gp.lost);
    for (int r = 0; r < 25; r++) {
        GpKey* b = NULL;
        for (int i = 0; i < g_gp.nkey; i++) if (g_gp.k[i].ns && (!b || g_gp.k[i].ns > b->ns)) b = &g_gp.k[i];
        if (!b) break;
        if (b == g_gp.k) d1_log("[gpupass] %5.1f%% %7.2f ms/s outside passes: copies, clears, uploads", b->ns * 100.0 / all, b->ns / 1e6 / secs);
        else if (b->id[2] == ~0ull)
            d1_log("[gpupass] %5.1f%% %7.2f ms/s %6.1f/s copy: %s", b->ns * 100.0 / all, b->ns / 1e6 / secs, b->draws / secs, g_gp_names[b->id[0]]);
        else
            d1_log("[gpupass] %5.1f%% %7.2f ms/s %6.1f/s, %.0f draws/s: %s%lx %ux%u, %d colour %s, depth %s 0x%lx", b->ns * 100.0 / all, b->ns / 1e6 / secs,
                   b->n / secs, b->draws / secs, g_gp.mode > 2 ? "PS 0x" : "0x", b->id[0], b->w, b->h, b->ncol, vk_fmt_name(b->fmt),
                   b->dfmt ? vk_fmt_name(b->dfmt) : "-", b->id[1]);
        if (b != g_gp.k && b->id[2] != ~0ull && g_gp.mode == 2)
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
        gp_collect((int)(sl - D.slot));
    }
    if (r) {
        hang_report(sl, "given up");
        d1_gpu_gone("waiting for a batch of draws to finish", r);
    }
    vkResetFences(D.dev, 1, &sl->fence);
    vkResetCommandPool(D.dev, sl->pool, 0);
    vkResetDescriptorPool(D.dev, sl->dpool, 0);
    for (int i = 0; i < sl->ngarbage; i++) {
        vkDestroyImageView(D.dev, sl->garbage[i].view, NULL);
        vkDestroyImage(D.dev, sl->garbage[i].img, NULL);
        vkFreeMemory(D.dev, sl->garbage[i].mem, NULL);
    }
    sl->ngarbage = 0;
    sl->stage = 0;
    sl->pending = 0;
    if (sl->tl > D.retired_tl) D.retired_tl = sl->tl;
}
// The batch being recorded takes the next part of the texture staging memory, once the batch
// that last used it has finished.
static void stage_take(void) {
    int part = (int)(D.ts_next++ % NTSTAGE);
    for (int i = 0; i < NSLOT; i++) if (D.slot[i].stage == part + 1) slot_retire(&D.slot[i]);
    D.slot[D.cur].stage = part + 1;
    D.ts_off = (u32)part * SLOT_TSTAGE;
    D.ts_end = D.ts_off + SLOT_TSTAGE;
}
static int any_pending(void) {
    for (int i = 0; i < NSLOT; i++) if (D.slot[i].pending) return 1;
    return 0;
}
static void wait_idle_locked(void) {
    for (int i = 0; i < NSLOT; i++) slot_retire(&D.slot[(D.cur + i) % NSLOT]);
    if (!D.recording) { D.ndma = 0; D.dma_lo = ~0ull; D.dma_hi = 0; memset(D.dma_bd, 0, sizeof D.dma_bd); memset(D.dma_ba, 0, sizeof D.dma_ba); D.dma_big = 0; }
}

static int g_dyn_ok;  // the dynamic-state cache below is valid for the command buffer
// What the command buffer has bound, so a draw binds only what differs from the draw before (bindings outlast render
// passes). D1_BIND_CACHE=0: every draw binds.
static struct { VkPipeline pipe; VkDescriptorSet set; VkBuffer ib; u64 ioff; VkIndexType itype; } g_bound;
static u64 g_binds_skipped;
static int bind_cache(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("D1_BIND_CACHE"); on = !e || strcmp(e, "0"); }
    return on;
}
DrawQ* d1_split;
static _Atomic u64 g_signals;  // goes up before anything the game may take as "that memory is free": a batch (labels), ...
void d1_split_signal(void) { atomic_fetch_add(&g_signals, 1); }  // ... an interrupt, a flip, a label written by the CPU
static void vram_drain_pending_promotions(void);
static void begin_batch(void) {
    if (D.recording) return;
    u64 tb0 = now_ns();
    Slot* sl = &D.slot[D.cur];
    slot_retire(sl);
    D.cb = sl->cb; D.pool = sl->pool; D.fence = sl->fence; D.dpool = sl->dpool;
    D.bar_tail = 0;
    D.vram_wr_pend = 0;
    D.last_set = VK_NULL_HANDLE;
    sl->first_draw = D.draws; sl->ndraw = 0; sl->big_n = 0;
    D.up_off = (u32)D.cur * SLOT_UPLOAD;
    D.up_end = D.up_off + SLOT_UPLOAD;
    if (!d1_split) {
        P.off = D.sh_from = (u32)D.cur * SLOT_SHADOW;
        P.end = P.off + SLOT_SHADOW;
        P.batch = D.flushes + 1;
    }
    D.ts_off = D.ts_end = 0;
    pthread_mutex_lock(d1vk_lock());
    d1vk_sync_memory();
    pthread_mutex_unlock(d1vk_lock());
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    vkBeginCommandBuffer(D.cb, &bi);
    g_dyn_ok = 0;
    memset(&g_bound, 0, sizeof g_bound);
    D.recording = 1;
    D.rendering = 0;
    memset(D.pass_color, 0, sizeof D.pass_color);
    D.pass_depth = NULL;
    sl->timed = D.tsok;
    if (D.tsok) {
        vkCmdResetQueryPool(D.cb, sl->qp, 0, 2);
        vkCmdWriteTimestamp(D.cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, sl->qp, 0);
        if (g_gp.mode) { vkCmdResetQueryPool(D.cb, g_gp.qp[D.cur], 0, GP_MARKS); g_gp.n[D.cur] = 0; gp_mark(0); }
        if (g_gp.mode == 2) { vkCmdResetQueryPool(D.cb, g_gp.sqp[D.cur], 0, GP_PASSQ); g_gp.sn[D.cur] = 0; }
    }
    memory_barrier();  // after everything earlier on the queue, including batches still running
    vram_drain_pending_promotions();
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
// Outside a render pass. The first barrier only orders: what came before has finished when the labels are written.
static void labels_emit(void) {
    if (!D.nlab) return;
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
static void end_rendering_from(const char* by) {
    if (!D.rendering) { if (D.pass_pend) memory_barrier(); return; }
    count_end(by);
    vkCmdEndRendering(D.cb);
    D.rendering = 0;
    gp_stats_end();
    labels_emit();
    memory_barrier();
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
static void sample_sync(const Target* t) {
    if (!lazy_barrier()) return;
    int bound = t == D.pass_depth;
    for (int i = 0; i < 8; i++) bound |= t == D.pass_color[i];
    // the open pass's own target, flushed since the pass began
    if (D.rendering && bound && label_defer() && D.pass_sync != g_sync) { end_rendering(); return; }
    if (!D.pass_pend) return;
    for (int i = 0; i < D.npend; i++)
        if (D.pend[i].t == t) {
            if (D.pend[i].sync != g_sync) end_rendering();
            return;
        }
    if (bound && D.bar_sync != g_sync) end_rendering();
}
// The same when only another pass follows: without a game flush since the last full barrier, order the attachments only.
static void end_pass(void) {
    if (!D.rendering || !game_sync() || (!lazy_barrier() && D.bar_sync != g_sync) || D.npend + 9 > 32 || g_cap_on) {
        end_rendering();
        return;
    }
    count_end("another target, attachments ordered only");
    for (int i = 0; i < 8; i++) pend_add(D.pass_color[i]);
    pend_add(D.pass_depth);
    vkCmdEndRendering(D.cb);
    D.rendering = 0;
    gp_stats_end();
    VkPipelineStageFlags st = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    VkAccessFlags wr = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, wr, wr | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT};
    // The shader stages: a target this pass samples may be the next one's to draw to.
    vkCmdPipelineBarrier(D.cb, st | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, st, 0, 1, &mb, 0, NULL, 0, NULL);
    labels_emit();
    gp_mark(0);
    D.bar_tail = 0;
    D.pass_pend = 1;
    D.sync_skips++;
}

// Linear targets to copy back into game memory. They wait here until something could read them there (the batch's end, a
// label, a DMA copy), so a target drawn to in several passes is copied once. Images dropped meanwhile live until the batch is done.
static struct { VkImage img; VkBuffer buf; VkBufferImageCopy c; u64 a, b; } g_wb[8];
static int g_nwb, g_wb_hit;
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
static void flush_locked_mode_(int wait) {
    if (D.recording) {
        writeback_flush();
        end_rendering();
        memset(D.pass_color, 0, sizeof D.pass_color);
        D.pass_depth = NULL;
        Slot* sl = &D.slot[D.cur];
        gp_mark(0);
        if (d1vk_geo_record(D.cb, D.tl_val + 1)) D.bar_tail = 0;
        if (sl->timed) vkCmdWriteTimestamp(D.cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, sl->qp, 1);
        vkEndCommandBuffer(D.cb);
        if (!d1_split) D.sh_to = P.off;
        if (D.sh_gpu) {
            memcpy(D.sh_gpu + D.sh_from, D.sh_map + D.sh_from, D.sh_to - D.sh_from);
            if (d1_split && D.sh_rec_off > D.sh_rec_from) {
                memcpy(D.sh_gpu + D.sh_rec_from, D.sh_map + D.sh_rec_from, D.sh_rec_off - D.sh_rec_from);
                D.sh_rec_from = D.sh_rec_off;
            }
        }
        D.sh_from = D.sh_to;
        D.vram_wr_pend = 0;
        memcpy(sl->garbage, D.garbage, D.ngarbage * sizeof D.garbage[0]);
        sl->ngarbage = D.ngarbage;
        D.ngarbage = 0;
        u64 tv = D.tl_val + 1;
        VkCommandBuffer pre = NULL;
        if (D.tl) {
            u64 done = 0;
            vkGetSemaphoreCounterValue(D.dev, D.tl, &done);
            d1vk_geo_submit(done, tv);
            pre = d1vk_mirror_record(D.cur);
        }
        VkTimelineSemaphoreSubmitInfo tsi = {VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO, NULL, 0, NULL, 1, &tv};
        VkCommandBuffer cbs[2] = {pre, D.cb};
        VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, D.tl ? &tsi : NULL, 0, NULL, NULL, pre ? 2 : 1, pre ? cbs : &D.cb, D.tl ? 1 : 0, D.tl ? &D.tl : NULL};
        pthread_mutex_lock(d1vk_lock());
        d1_split_signal();
        VkResult r = vkQueueSubmit(d1vk_queue(), 1, &si, sl->fence);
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
static int snap_vsharp(u32* v);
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
// A buffer descriptor (V#) at v whose memory is inside a command stream: copy that memory into
// the shadow ring now and point the descriptor at the copy. Needs D.m held.
static int snap_vsharp(u32* v) {
    // a buffer descriptor: type bits 0, a destination swizzle, a sane record count (pointer
    // pairs in user data can otherwise look like one)
    if ((v[3] >> 30) || !(v[3] & 7) || v[2] > 0x1000000) return 0;
    u64 base = v[0] | (u64)(v[1] & 0xffff) << 32;
    if (!base || (base & 3)) return 0;
    P.n_snap++;
    u64 room = in_stream(base), gen = 0;
    if (!room && g_ndumps) {
        u64 end = 0;
        gen = in_dump(base, &end);
        if (!gen) return 0;
        room = end - base;  // at least what the dump wrote; more if the memory after it is valid
    }
    if (!room) return 0;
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
static void dump_note(u64 a, u64 len) {
    if (!len) return;
    int k = g_dump_head;
    g_dumps[k] = (typeof(g_dumps[0])){a, a + len, ++g_dump_gen, 0, 0};
    g_dump_head = (g_dump_head + 1) % NDUMPS;
    if (g_ndumps < NDUMPS) g_ndumps++;
    if (a < g_dlo) g_dlo = a;
    if (a + len > g_dhi) g_dhi = a + len;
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
    if (!walk) return -1;
    P.didx_walks++;
    for (int j = 1; j <= g_ndumps; j++) {
        int k = (g_dump_head - j + NDUMPS) % NDUMPS;
        if (a >= g_dumps[k].a && a < g_dumps[k].b) return k;
    }
    return -1;
}
// the newest dump holding a: its generation (0 if none) and end
static u64 in_dump(u64 a, u64* end) {
    int k = dump_find(a);
    if (k < 0) return 0;
    *end = g_dumps[k].b;
    return g_dumps[k].gen;
}
static void snap_user_vsharps(u32* u) {
    if ((!g_nstreams && !g_ndumps) || !D.sh_ok) return;
    for (int i = 0; i + 3 < 16; i++)
        if (snap_vsharp(&u[i])) i += 3;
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
        if (label && D.rendering && !g_nwb && D.nlab < 64 && len <= 8 && !(addr & 3) && !(len & 3) && label_defer() && !dma_overlap(addr, len) &&
            d1_vk_guest_buffer(addr, len, &buf, &off) == 0) {
            D.lab[D.nlab].buf = buf; D.lab[D.nlab].off = off; D.lab[D.nlab].a = addr; D.lab[D.nlab].len = (u32)len;
            memcpy(D.lab[D.nlab++].v, src, len);
            D.deferring = 1;
            D.labels++;
            D.labels_waited++;
            taken = 1;
        } else if (clash && !(addr & 3) && !(len & 3) && len <= 65536 && d1_vk_guest_buffer(addr, len, &buf, &off) == 0) {
            writeback_flush();
            end_rendering();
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
    end_rendering();
    // A run of copies with nothing in between needs one barrier between each, not two: the one
    // after the previous copy already orders this one.
    if (!D.bar_tail) memory_barrier();
    else D.dma_bar_saved++;
    if (fill) { gp_copy(1); vkCmdFillBuffer(D.cb, db, doff, n, val); gp_mark(0); }
    else {
        VkBufferCopy c = {soff, doff, n};
        gp_copy(1);
        vkCmdCopyBuffer(D.cb, sb, db, 1, &c);
        gp_mark(0);
    }
    memory_barrier();
    D.dma[D.ndma] = (typeof(D.dma[0])){dst, dst + n, csrc, D.tl_val + 1, val, fill};
    dma_note(&D.dma[D.ndma++]);
    // later command-processor writes to either range go into the batch after this copy
    // (dma_overlap in their clash checks)
    tex_note_write(dst, n);
    D.dma_gpu++;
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
    P.end = P.off + SLOT_SHADOW - REC_SHADOW;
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
    u32 base = (u32)((r + 1) % NSLOT) * SLOT_SHADOW;
    D.sh_from = D.sh_to = D.sh_res_hi = D.sh_vram_inv_hi = base;
    D.sh_rec_from = D.sh_rec_off = base + SLOT_SHADOW - REC_SHADOW;
    D.sh_rec_end = base + SLOT_SHADOW;
}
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
        D.sh_from = D.sh_to = D.sh_res_hi = D.sh_vram_inv_hi = 0;
        D.sh_rec_from = D.sh_rec_off = SLOT_SHADOW - REC_SHADOW;
        D.sh_rec_end = SLOT_SHADOW;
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
    _Alignas(16) u32 data[];      // per stage: 8 words for each image, then 4 for each sampler
} DrawMsg;
static DrawBuf g_buf[2 * GCN_MAX_FLAT_VSHARP + 8];
static u32 g_nbuf;

// ------------------------------------------------------------------------------------------
// render targets
static u64 g_tg_bloom[64];  // 4096 bits; set for every address a target ever used
static inline u32 tg_bloom_bit(u64 addr) { return (u32)((addr >> 8) * 0x9E3779B1u >> 20) & 4095; }
static inline int tg_maybe(u64 addr) { u32 b = tg_bloom_bit(addr); return (g_tg_bloom[b >> 6] >> (b & 63)) & 1; }
// D.tg[i].addr >> 8 again, packed: every sampled texture looks through all targets, four at a time here
static u32 g_tg_key[MAX_TARGETS] __attribute__((aligned(16)));
_Static_assert(MAX_TARGETS % 4 == 0, "tg_at reads four keys");
// the first target at or after i with this address, or -1
static int tg_at(u64 addr, int i) {
    __m128i k = _mm_set1_epi32((int)(u32)(addr >> 8));
    for (; i < D.ntg; i = (i | 3) + 1) {
        __m128i four = _mm_load_si128((const __m128i*)&g_tg_key[i & ~3]);
        for (int m = _mm_movemask_ps(_mm_castsi128_ps(_mm_cmpeq_epi32(four, k))) & (15 << (i & 3)); m; m &= m - 1) {
            int j = (i & ~3) + __builtin_ctz(m);
            if (j < D.ntg && D.tg[j].addr == addr) return j;  // the key is only part of the address
        }
    }
    return -1;
}
static Target* find_target(u64 addr) {
    if (!tg_maybe(addr)) return NULL;
    Target* best = NULL;
    for (int i = tg_at(addr, 0); i >= 0; i = tg_at(addr, i + 1))
        if (!best || D.tg[i].stamp > best->stamp) best = &D.tg[i];
    return best;
}
static void retire_image(VkImage img, VkDeviceMemory mem, VkImageView view) {
    if (!img && !view) return;
    if (D.ngarbage < 1024) {
        D.garbage[D.ngarbage].img = img;
        D.garbage[D.ngarbage].mem = mem;
        D.garbage[D.ngarbage].view = view;
        D.ngarbage++;
    }
}

static int make_image(Target* t) {
    VkImageUsageFlags use = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                            (t->depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    if (!t->layers) t->layers = 1;
    VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D, t->fmt, {t->w, t->h, 1}, 1, t->layers,
                            VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL, use, VK_SHARING_MODE_EXCLUSIVE};
    CK(vkCreateImage(D.dev, &ii, NULL, &t->img));
    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(D.dev, t->img, &mr);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
    VkResult alloc = vkAllocateMemory(D.dev, &ai, NULL, &t->mem);
    if (alloc) { vkDestroyImage(D.dev, t->img, NULL); t->img = VK_NULL_HANDLE; }  // tried again at every draw
    CK(alloc);
    CK(vkBindImageMemory(D.dev, t->img, t->mem, 0));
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
        D.garbage[D.ngarbage].img = VK_NULL_HANDLE;
        D.garbage[D.ngarbage].mem = VK_NULL_HANDLE;
        D.garbage[D.ngarbage].view = v;
        D.ngarbage++;
    }
}
static void retire_swz(Target* t) {
    for (int i = 0; i < 4; i++) { retire_view(t->swz_view[i]); t->swz_view[i] = t->swz_base[i] = VK_NULL_HANDLE; }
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

// A target first drawn as one layer and later as slice N of a layered target: give it enough
// layers (32 or 64) and keep what layer 0 already holds.
static void promote_layers(Target* t, u32 need) {
    u32 nl = need <= 32 ? 32 : 64;
    Target old = *t;
    t->img = VK_NULL_HANDLE; t->view = VK_NULL_HANDLE; t->aview = t->sview = VK_NULL_HANDLE;
    memset(t->lview, 0, sizeof t->lview);
    t->layers = nl;
    t->vol_img = VK_NULL_HANDLE; t->vol_view = VK_NULL_HANDLE; t->vol_mem = VK_NULL_HANDLE;
    if (make_image(t)) { *t = old; return; }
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
    if (make_image(t)) { *t = old; return; }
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
    Target* newest = find_target(addr);
    for (int i = tg_at(addr, 0); i >= 0; i = tg_at(addr, i + 1)) {
        Target* t = &D.tg[i];
        if (t->kw == w && t->kh == h && t->fmt == fmt && t->depth == depth) {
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
        retire_image(t->vol_img, t->vol_mem, t->vol_view);
        retire_image(t->row_img, t->row_mem, t->row_view);
        t->row_img = VK_NULL_HANDLE;
        retire_image(t->s8_img, t->s8_mem, t->s8_view);
        for (u32 l = 0; l < t->layers && l < 64; l++) retire_view(t->lview[l]);
        retire_swz(t);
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
    g_tg_key[t - D.tg] = (u32)(addr >> 8);
    { u32 b = tg_bloom_bit(addr); g_tg_bloom[b >> 6] |= 1ull << (b & 63); }
    t->kw = w;
    t->kh = h;
    t->w = ew;
    t->h = eh;
    t->fmt = fmt;
    t->depth = depth;
    t->layers = layers;
    t->stamp = ++D.stamp_ctr;
    if (make_image(t)) { t->addr = 0; g_tg_key[t - D.tg] = 0; return NULL; }
    if (newest && newest->wstamp) carry_alias(newest, t);
    return t;
}

// A texture that describes only part of a target (a 160x90 image in a 256x128 target, a
// 1920x1080 image in a 1920x1088 one) samples a copy of that corner, so its coordinates match.
static int res_raised(void);
static VkImageView target_region_view(Target* tg, u32 tw, u32 th) {
    if (tw >= tg->w && th >= tg->h) return tg->view;
    int whole = res_raised() && tw * 10 >= tg->w * 7 && th * 10 >= tg->h * 7;
    if (tg->w >= 1024 && tg->h >= 512) {
        static int logged;
        if (logged < 30) {
            logged++;
            d1_log("[target] texture reads %ux%u of the %ux%u target 0x%010lx (format %d)%s", tw, th, tg->w, tg->h, tg->addr, (int)tg->fmt,
                   whole ? ": whole target used (raised resolution)" : "");
        }
        // With a raised render resolution, a texture the game still describes at about its old
        // size (2048x1152 for a 2560x1440 target) means the whole target
        if (whole) return tg->view;
    }
    if (tw > tg->w) tw = tg->w;
    if (th > tg->h) th = tg->h;
    if (!tg->sub_img || tg->sub_w != tw || tg->sub_h != th) {
        retire_swz(tg);  // some may be views of the old copy
        retire_image(tg->sub_img, tg->sub_mem, tg->sub_view);
        tg->sub_img = VK_NULL_HANDLE;
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D, tg->fmt, {tw, th, 1}, 1, 1,
                                VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_SHARING_MODE_EXCLUSIVE};
        if (vkCreateImage(D.dev, &ii, NULL, &tg->sub_img)) { tg->sub_img = VK_NULL_HANDLE; return tg->view; }
        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(D.dev, tg->sub_img, &mr);
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
        if (vkAllocateMemory(D.dev, &ai, NULL, &tg->sub_mem)) { vkDestroyImage(D.dev, tg->sub_img, NULL); tg->sub_img = VK_NULL_HANDLE; return tg->view; }
        vkBindImageMemory(D.dev, tg->sub_img, tg->sub_mem, 0);
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, tg->sub_img, VK_IMAGE_VIEW_TYPE_2D, tg->fmt, {0},
                                    {tg->depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        vkCreateImageView(D.dev, &vi, NULL, &tg->sub_view);
        tg->sub_w = tw;
        tg->sub_h = th;
        tg->sub_fresh = 1;
        tg->sub_gen = ~0ull;
    }
    if (tg->sub_gen != tg->gen) {
        end_rendering();  // copies can't happen inside a render pass; the draw starts a new one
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
    Target* st = find_target(sa);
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

// call with the draw lock held
int d1_draw_display_image(u64 addr, VkImage* img, VkImageView* view, u32* w, u32* h) {
    if (!D.ok) return -1;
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
                                                 .depthBiasEnable = VK_TRUE};  // values are dynamic, 0 when the game has it off
    VkPipelineMultisampleStateCreateInfo ms = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
    VkPipelineDepthStencilStateCreateInfo ds = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendAttachmentState cba[8];
    u32 ncolor = 0;
    for (int i = 0; i < 8; i++)
        if (k->color[i]) ncolor = i + 1;
    for (u32 i = 0; i < ncolor; i++) {
        u32 b = k->blend[i];
        VkPipelineColorBlendAttachmentState* a = &cba[i];
        memset(a, 0, sizeof *a);
        a->colorWriteMask = (k->target_mask >> (i * 4)) & 0xf;
        if (((k->color_control >> 4) & 7) == 0) a->colorWriteMask = 0;
        if (b & (1u << 30)) {
            int dual = !!(k->color_control & PIPE_DUAL_SRC);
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
    VkPipelineColorBlendStateCreateInfo cbs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
                                               .attachmentCount = ncolor, .pAttachments = cba};
    VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_CULL_MODE, VK_DYNAMIC_STATE_FRONT_FACE,
                            VK_DYNAMIC_STATE_PRIMITIVE_TOPOLOGY, VK_DYNAMIC_STATE_PRIMITIVE_RESTART_ENABLE, VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE,
                            VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE, VK_DYNAMIC_STATE_DEPTH_COMPARE_OP, VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE,
                            VK_DYNAMIC_STATE_STENCIL_OP, VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK, VK_DYNAMIC_STATE_STENCIL_WRITE_MASK,
                            VK_DYNAMIC_STATE_STENCIL_REFERENCE, VK_DYNAMIC_STATE_DEPTH_BIAS, VK_DYNAMIC_STATE_BLEND_CONSTANTS,
                            VK_DYNAMIC_STATE_DEPTH_BOUNDS_TEST_ENABLE, VK_DYNAMIC_STATE_DEPTH_BOUNDS};
    // the last two only where the depth bounds test is available
    VkPipelineDynamicStateCreateInfo dys = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, NULL, 0,
                                            sizeof dyn / sizeof *dyn - (d1vk_depth_bounds() ? 0 : 2), dyn};
    VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, NULL, 0, ncolor, k->color, k->depth,
                                        k->depth == VK_FORMAT_D32_SFLOAT_S8_UINT ? k->depth : VK_FORMAT_UNDEFINED};
    VkGraphicsPipelineCreateInfo gp = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .pNext = &ri, .stageCount = (u32)ns,
                                       .pStages = st, .pVertexInputState = &vis, .pInputAssemblyState = &ias, .pViewportState = &vps,
                                       .pRasterizationState = &rs, .pMultisampleState = &ms, .pDepthStencilState = &ds,
                                       .pColorBlendState = &cbs, .pDynamicState = &dys, .layout = D.pl, .flags = flags};
    *out = VK_NULL_HANDLE;
    VkResult r = vkCreateGraphicsPipelines(D.dev, D.pcache, 1, &gp, NULL, out);
    if (r && r != VK_PIPELINE_COMPILE_REQUIRED) {
        static int warned;
        if (warned++ < 8) d1_log("[draw] pipeline creation failed: %d", r);
    }
    if (r) *out = VK_NULL_HANDLE;
    return r;
}

// Pipelines the driver hasn't compiled before are built on worker threads: the draws that need
// one are skipped until it is ready (a frame or a few), instead of the whole game stopping while
// the driver compiles. Ones already in the pipeline cache are made at once.
// D1_SYNC_PIPELINES=1: build every pipeline right away (the old way).
// D1_PIPE_WAIT=1: the draw waits for the worker instead of being skipped (a hitch, no missing draws).
struct PipeJob { PipeKey key; VkPipeline p; int done; struct PipeJob* next; };
static pthread_mutex_t g_pj_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_pj_c = PTHREAD_COND_INITIALIZER;
static struct PipeJob *g_pj_head, *g_pj_tail;
static pthread_cond_t g_pj_done = PTHREAD_COND_INITIALIZER;
static int g_pj_queued;
static void* pipe_worker(void* arg) {
    (void)arg;
    for (;;) {
        pthread_mutex_lock(&g_pj_m);
        while (!g_pj_head) pthread_cond_wait(&g_pj_c, &g_pj_m);
        struct PipeJob* j = g_pj_head;
        g_pj_head = j->next;
        if (!g_pj_head) g_pj_tail = NULL;
        g_pj_queued--;
        pthread_mutex_unlock(&g_pj_m);
        VkPipeline p;
        create_pipeline(&j->key, 0, &p);
        j->p = p;
        pthread_mutex_lock(&g_pj_m);
        __atomic_store_n(&j->done, 1, __ATOMIC_RELEASE);
        pthread_cond_broadcast(&g_pj_done);
        pthread_mutex_unlock(&g_pj_m);
    }
    return NULL;
}
static int pipe_async(void) {
    static int on = -1;
    if (on >= 0) return on;
    on = getenv("D1_SYNC_PIPELINES") == NULL;
    if (!on) { d1_log("[draw] D1_SYNC_PIPELINES: pipelines are built when first needed, on the GPU thread (old way)"); return on; }
    long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
    int n = ncpu > 6 ? (int)(ncpu - 4) : 2;
    if (n > 4) n = 4;
    int started = 0;
    for (int i = 0; i < n; i++) {
        pthread_t th;
        if (pthread_create(&th, NULL, pipe_worker, NULL) == 0) {
            pthread_setname_np(th, "d1 pipelines");
            pthread_detach(th);
            started++;
        }
    }
    if (!started) on = 0;
    d1_log("[draw] new pipelines are built on %d worker threads%s", started,
           d1vk_cache_control() ? "; cached ones at once" : " (this driver can't tell cached ones apart: all go to the workers)");
    return on;
}
static int g_pipe_pending;  // set by get_pipeline when the pipeline is still being built
// 1 once the job is finished; 0 at once when draws are not to wait for it
static int pipe_wait(const struct PipeJob* j) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("D1_PIPE_WAIT"); on = e && *e == '1'; }
    if (!on) return 0;
    pthread_mutex_lock(&g_pj_m);
    while (!j->done) pthread_cond_wait(&g_pj_done, &g_pj_m);
    pthread_mutex_unlock(&g_pj_m);
    return 1;
}
static VkPipeline get_pipeline(const PipeKey* k) {
    static PipeKey last_k;
    static VkPipeline last_p;
    g_pipe_pending = 0;
    if (last_p && !memcmp(&last_k, k, sizeof *k)) return last_p;
    if ((u32)(D.npipes + 1) * 2 > D.pcap && !pipe_grow()) return VK_NULL_HANDLE;
    u32 h = key_hash(k);
    struct PipeEnt* slot = pipe_slot(k, h);
    if (slot->used) {
        if (slot->job) {
            if (!__atomic_load_n(&slot->job->done, __ATOMIC_ACQUIRE) && !pipe_wait(slot->job)) { g_pipe_pending = 1; return VK_NULL_HANDLE; }
            slot->p = slot->job->p;
            free(slot->job);
            slot->job = NULL;
        }
        last_k = *k; last_p = slot->p;
        return slot->p;
    }
    slot->key = *k; slot->h = h; slot->used = 1; slot->p = VK_NULL_HANDLE; slot->job = NULL;
    D.npipes++;
    if (pipe_async()) {
        if (d1vk_cache_control() && create_pipeline(k, VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT, &slot->p) == VK_SUCCESS) {
            D.pipe_cached++;
            return slot->p;
        }
        struct PipeJob* j = calloc(1, sizeof *j);
        if (j) {
            j->key = *k;
            pthread_mutex_lock(&g_pj_m);
            if (g_pj_tail) g_pj_tail->next = j; else g_pj_head = j;
            g_pj_tail = j;
            g_pj_queued++;
            pthread_cond_signal(&g_pj_c);
            pthread_mutex_unlock(&g_pj_m);
            slot->job = j;
            D.pipe_async++;
            if (pipe_wait(j)) return get_pipeline(k);  // takes the finished job
            g_pipe_pending = 1;
            return VK_NULL_HANDLE;
        }
    }
    create_pipeline(k, 0, &slot->p);
    D.pipe_sync++;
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
        retire_image(tg->vol_img, tg->vol_mem, tg->vol_view);
        tg->vol_img = VK_NULL_HANDLE;
    }
    if (!tg->vol_img) {
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_3D, tg->fmt, {tg->w, tg->h, depth}, 1, 1,
                                VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE};
        if (vkCreateImage(D.dev, &ii, NULL, &tg->vol_img)) { tg->vol_img = VK_NULL_HANDLE; return VK_NULL_HANDLE; }
        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(D.dev, tg->vol_img, &mr);
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
        if (vkAllocateMemory(D.dev, &ai, NULL, &tg->vol_mem)) { vkDestroyImage(D.dev, tg->vol_img, NULL); tg->vol_img = VK_NULL_HANDLE; return VK_NULL_HANDLE; }
        vkBindImageMemory(D.dev, tg->vol_img, tg->vol_mem, 0);
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, tg->vol_img, VK_IMAGE_VIEW_TYPE_3D, tg->fmt, {0},
                                    {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        vkCreateImageView(D.dev, &vi, NULL, &tg->vol_view);
        tg->vol_fresh = 1;
        tg->vol_gen = ~0ull;
        tg->vol_depth = depth;
    }
    if (tg->vol_gen != tg->gen) {
        end_rendering();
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
        retire_image(tg->row_img, tg->row_mem, tg->row_view);
        tg->row_img = VK_NULL_HANDLE;
    }
    if (!tg->row_img) {
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_1D, f, {w, 1, 1}, 1, 1,
                                VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE};
        if (vkCreateImage(D.dev, &ii, NULL, &tg->row_img)) { tg->row_img = VK_NULL_HANDLE; return VK_NULL_HANDLE; }
        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(D.dev, tg->row_img, &mr);
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
        if (vkAllocateMemory(D.dev, &ai, NULL, &tg->row_mem)) { vkDestroyImage(D.dev, tg->row_img, NULL); tg->row_img = VK_NULL_HANDLE; return VK_NULL_HANDLE; }
        vkBindImageMemory(D.dev, tg->row_img, tg->row_mem, 0);
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, tg->row_img, arr ? VK_IMAGE_VIEW_TYPE_1D_ARRAY : VK_IMAGE_VIEW_TYPE_1D, f, {0},
                                    {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        if (vkCreateImageView(D.dev, &vi, NULL, &tg->row_view)) {
            vkDestroyImage(D.dev, tg->row_img, NULL); vkFreeMemory(D.dev, tg->row_mem, NULL); tg->row_img = VK_NULL_HANDLE; return VK_NULL_HANDLE;
        }
        tg->row_fresh = 1;
        tg->row_gen = ~0ull;
        tg->row_w = w; tg->row_fmt = f; tg->row_arr = arr;
    }
    if (tg->row_gen != tg->gen) {
        end_rendering();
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
    int next, live;
    u8 dirty;  // written since its last upload: upload it whatever the checksum says
    u8 icon;   // a pad button's picture (d1prompts.c), plus 1
} Tex;
static Tex g_tex[MAX_TEX];
static int g_tex_head[TEX_HASH], g_tex_free = -1, g_ntex, g_tex_inited;
static u8 g_morton[64];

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

// cheap check of whether the memory changed: 32 words spread over it, both ends included
static u64 tex_sum(const u8* p, u64 n) {
    u64 h = n * 0x9E3779B97F4A7C15ull, v;
    if (n < 8) return h;
    if (n <= (512u << 10)) {  // small ones (UI, font atlases that gain glyphs as text appears): all of it
        const u64* q = (const u64*)p;
        u64 a = h, b = ~h;
        for (u64 i = 0; i < n / 8; i++) { a = (a ^ q[i]) * 0xff51afd7ed558ccdull; b += q[i]; }
        return a ^ (b * 0x9E3779B97F4A7C15ull);
    }
    for (int i = 0; i < 32; i++) {
        u64 o = (n - 8) * (u64)i / 31;
        memcpy(&v, p + o, 8);
        h = (h ^ v) * 0xff51afd7ed558ccdull;
        h ^= h >> 29;
    }
    return h;
}

static void tex_free(Tex* x) {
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
// make room: drop the textures used longest ago (never ones used during the last second)
static void tex_evict(u64 need) {
    u64 lim = tex_limit();
    while (D.tex_bytes + need > lim) {
        int best = -1;
        for (int i = 0; i < g_ntex; i++)
            if (g_tex[i].live && g_tex[i].bytes && (best < 0 || g_tex[i].used < g_tex[best].used)) best = i;
        if (best < 0 || D.now - g_tex[best].used < 1000000000ull) return;
        tex_remove(best);
        D.tex_evicted++;
    }
}
// A new texture over memory that older ones described: the game reused that memory (streaming),
// so the old images are stale. Dropped unless still in use.
static void tex_drop_overlapping(const Tex* x) {
    for (int i = 0; i < g_ntex; i++) {
        Tex* o = &g_tex[i];
        if (o == x || !o->live || !o->img) continue;
        if (o->addr < x->addr + x->size && x->addr < o->addr + o->size && D.now - o->used > 1000000000ull) {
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

// upload (or re-upload) into x; returns 0 when x->view is ready to use
static int tex_upload_(Tex* x, const u32 t[8], u32 type, const TexLayout* L, const u8* src);
static int tex_upload(Tex* x, const u32 t[8], u32 type, const TexLayout* L, const u8* src) {
    u64 t0 = now_ns();
    int r = tex_upload_(x, t, type, L, src);
    D.tu_ns += now_ns() - t0;
    return r;
}
static int tex_upload_(Tex* x, const u32 t[8], u32 type, const TexLayout* L, const u8* src) {
    // staging space in this batch: what doesn't fit waits for a later batch
    u64 need = 0;
    for (u32 l = 0; l < L->levels; l++) {
        u32 lw = L->w >> l ? L->w >> l : 1, lh = L->h >> l ? L->h >> l : 1;
        need += (u64)((lw + L->blk - 1) / L->blk) * ((lh + L->blk - 1) / L->blk) * L->bpe * (L->vol ? L->dep[l] : L->slices) + 16;
    }
    if (need > SLOT_TSTAGE) return -1;
    if (!D.ts_end) stage_take();
    if (D.ts_off + need > D.ts_end) { D.tex_deferred++; D.tex_short = 1; return -2; }
    if (!x->img) {
        tex_evict(need);
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, L->cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0,
                                L->vol ? VK_IMAGE_TYPE_3D : L->one_d ? VK_IMAGE_TYPE_1D : VK_IMAGE_TYPE_2D,
                                L->fmt, {L->w, L->h, L->vol ? L->depth : 1}, L->levels, L->slices, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE};
        if (vkCreateImage(D.dev, &ii, NULL, &x->img)) { x->img = VK_NULL_HANDLE; return -1; }
        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(D.dev, x->img, &mr);
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
        if (vkAllocateMemory(D.dev, &ai, NULL, &x->mem)) { vkDestroyImage(D.dev, x->img, NULL); x->img = VK_NULL_HANDLE; return -1; }
        vkBindImageMemory(D.dev, x->img, x->mem, 0);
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
        x->bytes = mr.size;
        D.tex_bytes += mr.size;
        x->live = 1;
    }
    end_rendering();  // copies can't happen inside a render pass; the draw starts a new one
    image_barrier(x->img, 0);
    VkBufferImageCopy rg[16];
    u64 o = D.ts_off;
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
            if (L->tile == 19) tex_untile_thick(D.ts_map + o, src + L->off[l], ew, eh, L->dep[l], L->pe[l], L->bpe);
            else
                for (u32 z = 0; z < L->dep[l]; z++)
                    tex_untile(D.ts_map + o + (u64)z * ew * eh * L->bpe, src + L->off[l] + L->lsize[l] * z, ew, eh, L->pe[l], L->bpe, L->tile);
            o += (u64)ew * eh * L->bpe * L->dep[l];
            continue;
        }
        rg[l] = (VkBufferImageCopy){o, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, l, 0, L->slices}, {0, 0, 0}, {lw, lh, 1}};
        for (u32 s = 0; s < L->slices; s++) {
            u8* dst = look && !l && !s ? small : D.ts_map + o;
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
                memcpy(D.ts_map + o, small, (size_t)ew * eh * 4);
            }
            o += (u64)ew * eh * L->bpe;
        }
    }
    D.tex_upload_bytes += o - D.ts_off;
    D.ts_off = (u32)o;
    gp_copy(10);
    vkCmdCopyBufferToImage(D.cb, D.ts_buf, x->img, VK_IMAGE_LAYOUT_GENERAL, L->levels, rg);
    gp_mark(0);
    memory_barrier();
    return 0;
}

#define TEX_CHECK_NS 250000000ull  // how often a texture's memory is looked at again
// The view of a ready texture. A pad button's picture shows the key or mouse button instead while
// those are in use; chosen at each draw, so it follows whichever was used last.
static VkImageView tex_shown(Tex* x) {
    if (!x->icon) return x->view;
    int pic = d1_prompts_button(x->icon - 1);
    static Tex shown[256];
    if (pic <= 0 || pic >= 256) return x->view;
    Tex* k = &shown[pic];
    if (k->view) return k->view;
    enum { N = 84 };  // twice the game's 42
    static u8 px[N * N * 4];
    u32 t[8] = {0, (10u << 20) | (x->key[1] & (0xfu << 26)), (N - 1) | (N - 1) << 14, 0xfac | 8u << 20 | 9u << 28, (N - 1) << 13};
    TexLayout L;
    if (tex_layout(t, 9, &L)) return x->view;
    d1_prompts_button_draw(pic, px, N);
    return tex_upload(k, t, 9, &L, px) ? x->view : k->view;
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
        if (x->img && D.now - x->checked < TEX_CHECK_NS) return tex_shown(x);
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
    u64 sum = had ? tex_sum(src, L.total) : 0;
    x->checked = D.now;
    if (had && sum == x->sum && !x->dirty) return tex_shown(x);
    int ur = tex_upload(x, t, type, &L, src);
    if (!ur && !had) sum = tex_sum(src, L.total);
    if (ur == -1 && !had) { x->size = 0; note_unsupported((t[1] >> 20) & 0x3f, (t[1] >> 26) & 0xf, 99, type); }
    if (ur) return had ? tex_shown(x) : VK_NULL_HANDLE;
    x->sum = sum;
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
        if (g_tex[i].live && g_tex[i].img && g_tex[i].addr < a + len && a < g_tex[i].addr + g_tex[i].size) {
            g_tex[i].checked = 0; g_tex[i].wr_tl = D.tl_val + 1; g_tex[i].dirty = 1;
        }
}
// ------------------------------------------------------------------------------------------
// Cross-platform Hybrid Static Vertex / Index Buffer DEVICE_LOCAL VRAM Cache
// Mapped at VRAM_CACHE_VA via d1vk_set_extra_map2() and partitioned into two regions inside
// D.vram_slab:
//   Region A (25%, up to 256 MiB): fixed-size aligned 64 KiB chunks with O(1) free-slot stack
//     (zero fragmentation, catches sub-mesh IBs down to 2 bytes and VBs >= 64 B fitting inside
//     one 64 KiB chunk in a single O(1) hash probe).
//   Region B (remainder): exact-span tier for buffers > 64 KiB, straddling a 64 KiB boundary,
//     or static buffers isolated inside a cooled-down Region A chunk (64 B..16 MiB).
// Cross-platform invalidation (no OS write-watch):
//   - Explicit GPU / CP / DMA / CE / writeback drops via d1_geo_drop() -> d1_draw_note_gpu_write().
//   - Explicit host file reads & map/unmap via d1_draw_note_cpu_write() / d1_geo_unmap() through a
//     leaf-locked sorted-interval coalescing queue (fail-closed flush on disjoint overflow).
//   - Staggered 500 ms (+ jitter) content-hash verification on hits (capped per frame) to catch
//     any untracked direct CPU writes.
#define VRAM_HT_BITS 15
#define VRAM_HT_CAP (1u << VRAM_HT_BITS)
#define VRAM_HT_MASK (VRAM_HT_CAP - 1)
#define VRAM_PROM_CAP (VRAM_HT_CAP / 2)
#define VRAM_CAND_BITS 13
#define VRAM_CAND_SETS (1u << VRAM_CAND_BITS)
#define VRAM_CAND_MASK (VRAM_CAND_SETS - 1)
#define VRAM_CAND_CAP (VRAM_CAND_SETS * 2)
#define VRAM_SCOOL_BITS 12
#define VRAM_SCOOL_SETS (1u << VRAM_SCOOL_BITS)
#define VRAM_SCOOL_MASK (VRAM_SCOOL_SETS - 1)
#define VRAM_SCOOL_WAYS 4
#define VRAM_SCOOL_DECAY_FRAMES 1800
#define VRAM_PCOOL_SHIFT 14
#define VRAM_PCOOL_BITS 13
#define VRAM_PCOOL_SETS (1u << VRAM_PCOOL_BITS)
#define VRAM_PCOOL_MASK (VRAM_PCOOL_SETS - 1)
#define VRAM_PCOOL_WAYS 4
#define VRAM_PCOOL_THRESHOLD 2
#define VRAM_PCOOL_DECAY_FRAMES 60
#define VRAM_PCOOL_MAX_PAGES 1024
#define VRAM_RCOOL_CAP 32
#define VRAM_EVICT_SAMPLE 256u
#define VRAM_CHUNK_MAX_SLOTS 4096
#define VRAM_CHUNK_HT_BITS 14
#define VRAM_CHUNK_HT_CAP (1u << VRAM_CHUNK_HT_BITS)
#define VRAM_CHUNK_HT_MASK (VRAM_CHUNK_HT_CAP - 1)
#define VRAM_CHUNK_CAND_BITS 12
#define VRAM_CHUNK_CAND_SETS (1u << VRAM_CHUNK_CAND_BITS)
#define VRAM_CHUNK_CAND_MASK (VRAM_CHUNK_CAND_SETS - 1)
#define VRAM_CHUNK_RETIRE_CAP 8192
#define VRAM_CHUNK_COOLDOWN 120
#define VRAM_SPAN_COOLDOWN 120
#define VRAM_SPAN_MIN_BYTES 64ull
#define VRAM_LARGE_RANGE_BYTES (256ull * VRAM_CHUNK_SIZE)
#define VRAM_PEND_PROM_CAP 64
#define VRAM_PROMOTE_PER_FRAME (32ull << 20)
#define VRAM_HASH_OPS_PER_FRAME 64
#define VRAM_CHUNK_HASH_OPS_PER_FRAME 32
#define VRAM_HASH_BYTES_PER_FRAME (4ull << 20)
#define VRAM_RECHECK_PER_FRAME 16
#define VRAM_RETIRE_CAP VRAM_PROM_CAP
#define VRAM_INV_CAP 512

_Static_assert(VRAM_HT_CAP <= 65536u, "span HT index fits in u16");
_Static_assert(VRAM_CHUNK_HT_CAP <= 65536u, "chunk HT index fits in u16");
_Static_assert(VRAM_CHUNK_MAX_SLOTS <= 65536u, "chunk slot index fits in u16");
_Static_assert(VRAM_CAND_SETS <= 65536u, "candidate set index fits in u16");
_Static_assert(VRAM_CAND_CAP <= 65535u, "candidate index fits in u16");

typedef struct VramSpan {
    u64 off;
    u64 size;
    struct VramSpan* next;
} VramSpan;

// Region A: promoted 64 KiB chunk entry (O(1) hash table keyed by (chunk_id + 1)).
typedef struct {
    u64 key;        // 0 = empty, ~0ull = tombstone, else (chunk_id + 1)
    u64 hash;       // vram_buf_hash over the 64 KiB chunk
    u64 last_used;  // D.now timestamp (for LRU eviction)
    u64 checked;    // D.now timestamp of last periodic verify
    u64 last_tl;    // highest batch timeline value referencing this chunk
    u32 prom_frame; // frame_id when promoted (for long-lived static strike decay)
    u16 slot;       // Region A fixed slot index [0 .. D.vram_chunk_cap - 1]
    u16 active_pos; // index into g_vram_cactive[] for O(1) swap-remove
    u8 strikes;     // repeated invalidation count for exponential cooldown backoff
    u8 pad[7];
} VramChunk;

// Region A candidate filter: O(1) 2-way set-associative.
typedef struct {
    u64 key;        // 0 = empty, else (chunk_id + 1)
    u64 hash;
    u64 last_frame;
    u64 cool_until;
    u16 seen_frames;
    u16 hashed;
    u8 strikes;     // repeated invalidation / mutation count (caps at 7 -> 120..7680 frames)
    u8 pad[3];
} VramChunkCand;

// Region B Tier 1: promoted-only exact-span entries (<= VRAM_PROM_CAP live entries, <50% load).
typedef struct {
    u64 base;       // 0 = empty, ~0ull = tombstone
    u64 bytes;
    u64 slab_off;
    u64 slab_size;
    u64 hash;
    u64 last_used;
    u64 checked;
    u64 last_tl;
    u32 prom_frame; // frame_id when promoted (for long-lived static strike decay)
    u8 strikes;     // repeated invalidation count for exponential cooldown backoff
    u8 pad[3];
} VramBuf;

// Region B sorted interval index over promoted exact spans (augmented with prefix_max_end
// for O(log N) IB sub-range containment and bounded invalidation scans).
typedef struct {
    u64 base;
    u64 end;
    u64 prefix_max_end;
    u64 slab_off;
    u32 ht_idx;
} VramProm;

// Region B Tier 2: O(1) 2-way set-associative candidate filter (never pollutes g_vram_ht or bloom).
typedef struct {
    u64 base;
    u64 bytes;
    u64 hash;
    u64 last_frame;
    u64 cool_until;
    u16 seen_frames;
    u16 warm_pos1;  // 0 = not warming, else (index + 1) in g_vram_cwarm[]
    u8 hashed;
    u8 strikes;     // repeated invalidation / mutation count (caps at 7 -> 120..7680 frames)
    u8 pad[2];
} VramCand;

typedef struct {
    u64 base;
    u64 end;
    u16 set;
    u16 way;
} VramCandWarm;

typedef struct {
    u64 base;       // chunk_id if is_chunk, else guest span base
    u64 bytes;      // VRAM_CHUNK_SIZE if is_chunk, else span bytes
    u64 hash;       // content hash observed when queued
    u8 is_chunk;    // 1 = Region A chunk, 0 = Region B span
    u8 strikes;     // strikes to preserve on the promoted entry
} VramPendProm;

typedef struct {
    u64 base, end, slab_off;
    u32 ht_idx;
    u64 gen;
} VramIbMru;

typedef struct {
    u64 off;
    u64 size;
} VramFreeSpan;

// Dedicated 4-way exact-span cooldown table (isolated from g_vram_cand eviction).
typedef struct {
    u64 base;
    u64 cool_until;
    u64 last_frame;
    u32 bytes;
    u8 strikes;
    u8 pad[3];
} VramSpanCool;

// Dedicated 4-way 16 KiB sub-page repeated-GPU-write tracker for dynamic pools/rings
// (packed to 16 B so all 4 ways share a single 64 B cache line; 32,768 pages = 512 MiB).
typedef struct {
    u64 page_key;   // 0 = empty, else (page_id + 1)
    u32 cool_until;
    u32 last_frame; // last frame a GPU write struck/touched this page
} VramPageCool;
_Static_assert(sizeof(VramPageCool) == 16, "VramPageCool must pack 4 ways per 64B cache line");

// Coarse range tracker for >= 16 MiB GPU writes.
typedef struct {
    u64 base;
    u64 end;
    u32 cool_until;
    u32 last_frame;
    u8 strikes;
    u8 pad[7];
} VramRangeCool;

static u64 g_vram_gen = 1;

// Region A state (fixed 64 KiB chunks)
static VramChunk g_vram_cht[VRAM_CHUNK_HT_CAP];
static u64 g_vram_slot_guest[VRAM_CHUNK_MAX_SLOTS];  // last guest base held by each chunk slot (for split-mode re-resolution)
static struct { u64 slab_off, bytes, base; } g_vram_dropped_spans[256];
static u32 g_vram_dropped_head;
static u32 g_vram_cused, g_vram_ctombs;
static u16 g_vram_cactive[VRAM_CHUNK_MAX_SLOTS];
static u32 g_vram_ncactive;
static u16 g_vram_cfree[VRAM_CHUNK_MAX_SLOTS];
static u32 g_vram_ncfree;
static struct { u16 slot; u64 tl; } g_vram_cretire[VRAM_CHUNK_RETIRE_CAP];
static u32 g_vram_ncretire;
static VramChunkCand g_vram_ccand[VRAM_CHUNK_CAND_SETS][2];
static u64 g_vram_clo = ~0ull, g_vram_chi;
static u64 g_vram_cbloom[1024];  // 64K bits over promoted Region A 64 KiB chunk IDs

// Region B state (exact spans > 64 KiB, straddling a 64 KiB boundary, or isolated from cooled chunks)
static VramBuf g_vram_ht[VRAM_HT_CAP];
static u32 g_vram_used, g_vram_tombs;
static VramProm g_vram_prom[VRAM_PROM_CAP];
static u32 g_vram_nprom;
static u32 g_vram_evict_cursor;
static VramCand g_vram_cand[VRAM_CAND_SETS][2];
static VramSpanCool g_vram_scool[VRAM_SCOOL_SETS][VRAM_SCOOL_WAYS];
static _Alignas(64) VramPageCool g_vram_pcool[VRAM_PCOOL_SETS][VRAM_PCOOL_WAYS];
static u8 g_vram_pcool_strikes[VRAM_PCOOL_SETS][VRAM_PCOOL_WAYS];
static u64 g_vram_pcool_bloom[1024];  // 64K bits over cooled 16 KiB pages
static u32 g_vram_pcool_active;
static u32 g_vram_pcool_bloom_stale;
static VramRangeCool g_vram_rcool[VRAM_RCOOL_CAP];
static u32 g_vram_nrcool;
static VramCandWarm g_vram_cwarm[VRAM_CAND_CAP];
static u32 g_vram_ncwarm;
static u64 g_vram_cwarm_lo = ~0ull, g_vram_cwarm_hi;
static u64 g_vram_cwarm_bloom[1024];  // 64K bits over 64 KiB pages of warming Region B candidates
static VramPendProm g_vram_pend[VRAM_PEND_PROM_CAP];
static u32 g_vram_npend;
static VramIbMru g_vram_ib_mru[4];
static u32 g_vram_ib_mru_next;
static u64 g_vram_budget_fid;
static u64 g_vram_frame_promoted;
static u32 g_vram_frame_hash_ops;
static u32 g_vram_chunk_hash_ops;
static u64 g_vram_frame_hash_bytes;
static VramSpan* g_vram_free;
static VramFreeSpan g_vram_bulk_free[VRAM_PROM_CAP];
static struct { u64 off, size, tl; } g_vram_retire[VRAM_RETIRE_CAP];
static u32 g_vram_nretire;
static u64 g_vram_lo = ~0ull, g_vram_hi;
static u64 g_vram_bloom[1024];  // 64K bits over 64 KiB pages of PROMOTED Region B spans only

void d1_draw_frame(void) {
    atomic_fetch_add_explicit(&D.frame_id, 1, memory_order_relaxed);
    atomic_store_explicit(&D.vram_rechecks, 0, memory_order_relaxed);
}

static u64 dma_done_tl(void) {
    u64 done = D.retired_tl;
    if (D.tl) {
        u64 sv = 0;
        if (vkGetSemaphoreCounterValue(D.dev, D.tl, &sv) == VK_SUCCESS && sv > done) done = sv;
    }
    return done;
}

static void tex_note_host_range(u64 a, u64 b) {
    if (!D.tex_on || a >= b) return;
    if (a == 0 && b == UINT64_MAX) {
        for (int i = 0; i < g_ntex; i++) g_tex[i].checked = 0;
        return;
    }
    for (int i = 0; i < g_ntex; i++)
        if (g_tex[i].live && g_tex[i].img && g_tex[i].addr < b && a < g_tex[i].addr + g_tex[i].size) {
            g_tex[i].checked = 0;
            g_tex[i].dirty = 1;
        }
}

static inline int vram_fits_chunk(u64 base, u64 bytes) {
    if (!bytes || base < VRAM_CHUNK_SIZE) return 0;
    u64 end = base + bytes;
    if (end < base) return 0;
    return (base >> VRAM_CHUNK_SHIFT) == ((end - 1) >> VRAM_CHUNK_SHIFT);
}

static inline void vram_cbloom_add(u64 chunk_id) {
    u32 bit = dma_bit(chunk_id);
    g_vram_cbloom[bit >> 6] |= 1ull << (bit & 63);
}

static inline u32 vram_chunk_hash(u64 key) {
    return (u32)((key * 0x9E3779B97F4A7C15ull) >> (64 - VRAM_CHUNK_HT_BITS)) & VRAM_CHUNK_HT_MASK;
}

static inline u32 vram_chunk_cand_set(u64 key) {
    return (u32)((key * 0x9E3779B97F4A7C15ull) >> (64 - VRAM_CHUNK_CAND_BITS)) & VRAM_CHUNK_CAND_MASK;
}

// Guest cache entries have representable exclusive ends. Clip before queueing or
// probing either bloom so an overflowing length cannot hide an overlapping span.
static inline u64 vram_write_end(u64 addr, u64 len) {
    return len > ~0ull - addr ? ~0ull : addr + len;
}

// Leaf-locked CPU & GPU invalidation queues (callable from any thread, including
// hle_kernel.c and vk.c d1_geo_drop/d1_geo_unmap; NEVER acquires D.m or vk.lock).
typedef struct { u64 a, b; } VramWrite;
static pthread_mutex_t g_vram_inv_m = PTHREAD_MUTEX_INITIALIZER;
static VramWrite g_vram_inv[VRAM_INV_CAP];
static u32 g_vram_ninv;
static int g_vram_inv_all;
static u64 g_vram_cpu_qwrites;
static VramWrite g_vram_ginv[VRAM_INV_CAP];
static u32 g_vram_nginv;
static int g_vram_ginv_all;
static _Atomic u64 g_vram_inv_seq;
static u64 g_vram_inv_seen;

// Sorted, disjoint half-open intervals. Sequential reads normally just extend
// the tail. Merge before testing capacity, and never bridge an unwritten gap.
static void vram_queue_interval(VramWrite* arr, u32* pn, int* pall, u64 a, u64 b) {
    if (*pall) return;
    u32 n = *pn;
    if (n && a >= arr[n - 1].a && a <= arr[n - 1].b) {
        if (b > arr[n - 1].b) arr[n - 1].b = b;
        return;
    }
    u32 first = 0, hi = n;
    while (first < hi) {
        u32 mid = (first + hi) >> 1;
        if (arr[mid].b < a) first = mid + 1;
        else hi = mid;
    }
    u32 next = first;
    while (next < n && arr[next].a <= b) {
        if (arr[next].a < a) a = arr[next].a;
        if (arr[next].b > b) b = arr[next].b;
        next++;
    }
    if (next == first && n == VRAM_INV_CAP) {
        *pall = 1;
        return;
    }
    if (next < n && next != first + 1)
        memmove(&arr[first + 1], &arr[next], (n - next) * sizeof(VramWrite));
    arr[first] = (VramWrite){a, b};
    *pn = n - (next - first) + 1;
}

void d1_draw_note_cpu_write(u64 addr, u64 len) {
    if (!len) return;
    u64 end = vram_write_end(addr, len);
    if (addr == end) return;
    if (!__atomic_load_n(&D.vram_ok, __ATOMIC_RELAXED) &&
        !__atomic_load_n(&D.tex_on, __ATOMIC_RELAXED)) return;
    pthread_mutex_lock(&g_vram_inv_m);
    vram_queue_interval(g_vram_inv, &g_vram_ninv, &g_vram_inv_all, addr, end);
    g_vram_cpu_qwrites++;
    u64 seq = atomic_load_explicit(&g_vram_inv_seq, memory_order_relaxed);
    atomic_store_explicit(&g_vram_inv_seq, seq + 1, memory_order_release);
    pthread_mutex_unlock(&g_vram_inv_m);
}

void d1_draw_note_gpu_write(u64 addr, u64 len) {
    if (!len || !__atomic_load_n(&D.vram_ok, __ATOMIC_RELAXED)) return;
    u64 end = vram_write_end(addr, len);
    if (addr == end) return;
    pthread_mutex_lock(&g_vram_inv_m);
    vram_queue_interval(g_vram_ginv, &g_vram_nginv, &g_vram_ginv_all, addr, end);
    u64 seq = atomic_load_explicit(&g_vram_inv_seq, memory_order_relaxed);
    atomic_store_explicit(&g_vram_inv_seq, seq + 1, memory_order_release);
    pthread_mutex_unlock(&g_vram_inv_m);
}

static inline u32 vram_hash(u64 base, u64 bytes) {
    u64 h = (base >> 2) * 0x9E3779B97F4A7C15ull ^ (bytes * 0xff51afd7ed558ccdull);
    return (u32)(h >> (64 - VRAM_HT_BITS)) & VRAM_HT_MASK;
}

static inline u32 vram_cand_set(u64 base, u64 bytes) {
    u64 h = (base >> 2) * 0x9E3779B97F4A7C15ull ^ (bytes * 0xff51afd7ed558ccdull);
    return (u32)(h >> (64 - VRAM_CAND_BITS)) & VRAM_CAND_MASK;
}

static inline u32 vram_scool_set(u64 base, u64 bytes) {
    u64 h = (base >> 2) * 0x9E3779B97F4A7C15ull ^ (bytes * 0xff51afd7ed558ccdull);
    return (u32)(h >> (64 - VRAM_SCOOL_BITS)) & VRAM_SCOOL_MASK;
}

static inline u32 vram_pcool_set(u64 page_key) {
    return (u32)((page_key * 0x9E3779B97F4A7C15ull) >> (64 - VRAM_PCOOL_BITS)) & VRAM_PCOOL_MASK;
}

// Fast content fingerprint for VB/IB mutation detection: full scan up to 16 KiB, and
// head(16) + tail(8) + 64 evenly-spaced 8-byte samples (704 bytes, <150 ns) for larger buffers.
static u64 vram_buf_hash(const u8* p, u64 n) {
    u64 h = n * 0x9E3779B97F4A7C15ull;
    if (n < 8) return h;
    if (n <= (16u << 10)) {
        u64 a = h, b = ~h, v;
        for (u64 i = 0; i < n / 8; i++) {
            memcpy(&v, p + i * 8, 8);
            a = (a ^ v) * 0xff51afd7ed558ccdull;
            b += v;
        }
        if (n & 7) {
            memcpy(&v, p + n - 8, 8);
            a = (a ^ v) * 0xff51afd7ed558ccdull;
            b += v;
        }
        return a ^ (b * 0x9E3779B97F4A7C15ull);
    }
    u64 v;
    for (int i = 0; i < 16; i++) {
        memcpy(&v, p + (u64)i * 8, 8);
        h = (h ^ v) * 0xff51afd7ed558ccdull;
        h ^= h >> 29;
    }
    for (int i = 0; i < 8; i++) {
        memcpy(&v, p + n - 64 + (u64)i * 8, 8);
        h = (h ^ v) * 0xff51afd7ed558ccdull;
        h ^= h >> 29;
    }
    for (int i = 0; i < 64; i++) {
        u64 o = (n - 8) * (u64)i / 63;
        memcpy(&v, p + o, 8);
        h = (h ^ v) * 0xff51afd7ed558ccdull;
        h ^= h >> 29;
    }
    return h;
}

static void vram_bloom_add(u64 a, u64 b) {
    if (a < g_vram_lo) g_vram_lo = a;
    if (b > g_vram_hi) g_vram_hi = b;
    for (u64 pg = a >> 16; pg <= (b - 1) >> 16; pg++) {
        u32 bit = dma_bit(pg);
        g_vram_bloom[bit >> 6] |= 1ull << (bit & 63);
    }
}

static inline int vram_bloom_maybe(u64 a, u64 len) {
    if (!g_vram_nprom || a >= g_vram_hi || a + len <= g_vram_lo) return 0;
    if (len > (1u << 20)) return 1;
    for (u64 pg = a >> 16; pg <= (a + len - 1) >> 16; pg++) {
        u32 bit = dma_bit(pg);
        if ((g_vram_bloom[bit >> 6] >> (bit & 63)) & 1) return 1;
    }
    return 0;
}

static void vram_prom_recompute_prefix(u32 start) {
    u64 mx = start > 0 ? g_vram_prom[start - 1].prefix_max_end : 0;
    for (u32 i = start; i < g_vram_nprom; i++) {
        if (g_vram_prom[i].end > mx) mx = g_vram_prom[i].end;
        if (g_vram_prom[i].prefix_max_end == mx) break;
        g_vram_prom[i].prefix_max_end = mx;
    }
}

static void vram_prom_insert(u64 base, u64 end, u64 slab_off, u32 ht_idx) {
    if (g_vram_nprom >= VRAM_PROM_CAP) return;
    u32 lo = 0, hi = g_vram_nprom;
    while (lo < hi) {
        u32 mid = (lo + hi) >> 1;
        if (g_vram_prom[mid].base < base) lo = mid + 1;
        else hi = mid;
    }
    if (lo < g_vram_nprom)
        memmove(&g_vram_prom[lo + 1], &g_vram_prom[lo], (size_t)(g_vram_nprom - lo) * sizeof g_vram_prom[0]);
    g_vram_prom[lo] = (VramProm){base, end, 0, slab_off, ht_idx};
    g_vram_nprom++;
    vram_prom_recompute_prefix(lo);
}

static void vram_prom_remove_idx(u32 ht_idx, u64 base) {
    u32 lo = 0, hi = g_vram_nprom;
    while (lo < hi) {
        u32 mid = (lo + hi) >> 1;
        if (g_vram_prom[mid].base < base) lo = mid + 1;
        else hi = mid;
    }
    for (u32 i = lo; i < g_vram_nprom && g_vram_prom[i].base == base; i++) {
        if (g_vram_prom[i].ht_idx == ht_idx) {
            if (i + 1 < g_vram_nprom)
                memmove(&g_vram_prom[i], &g_vram_prom[i + 1], (size_t)(g_vram_nprom - i - 1) * sizeof g_vram_prom[0]);
            g_vram_nprom--;
            vram_prom_recompute_prefix(i);
            return;
        }
    }
}

static void vram_slab_free_now(u64 off, u64 size) {
    if (!size) return;
    VramSpan* prev = NULL;
    VramSpan* cur = g_vram_free;
    while (cur && cur->off < off) { prev = cur; cur = cur->next; }
    int mp = prev && (prev->off + prev->size == off);
    int mn = cur && (off + size == cur->off);
    if (mp && mn) {
        prev->size += size + cur->size;
        prev->next = cur->next;
        free(cur);
    } else if (mp) {
        prev->size += size;
    } else if (mn) {
        cur->off = off;
        cur->size += size;
    } else {
        VramSpan* sp = malloc(sizeof *sp);
        if (sp) {
            sp->off = off; sp->size = size; sp->next = cur;
            if (prev) prev->next = sp;
            else g_vram_free = sp;
        }
    }
}

static int vram_free_span_cmp(const void* a, const void* b) {
    u64 oa = ((const VramFreeSpan*)a)->off;
    u64 ob = ((const VramFreeSpan*)b)->off;
    return oa < ob ? -1 : (oa > ob ? 1 : 0);
}

static void vram_slab_free_bulk(VramFreeSpan* spans, u32 n) {
    if (!n) return;
    if (n == 1) {
        vram_slab_free_now(spans[0].off, spans[0].size);
        return;
    }
    qsort(spans, n, sizeof spans[0], vram_free_span_cmp);
    u32 m = 0;
    for (u32 i = 0; i < n; i++) {
        if (!spans[i].size) continue;
        if (m && spans[m - 1].off + spans[m - 1].size == spans[i].off) {
            spans[m - 1].size += spans[i].size;
        } else {
            spans[m++] = spans[i];
        }
    }
    VramSpan* prev = NULL;
    VramSpan* cur = g_vram_free;
    for (u32 i = 0; i < m; i++) {
        u64 off = spans[i].off, size = spans[i].size;
        while (cur && cur->off < off) { prev = cur; cur = cur->next; }
        int mp = prev && (prev->off + prev->size == off);
        int mn = cur && (off + size == cur->off);
        if (mp && mn) {
            prev->size += size + cur->size;
            prev->next = cur->next;
            free(cur);
            cur = prev->next;
        } else if (mp) {
            prev->size += size;
        } else if (mn) {
            cur->off = off;
            cur->size += size;
        } else {
            VramSpan* sp = malloc(sizeof *sp);
            if (sp) {
                sp->off = off; sp->size = size; sp->next = cur;
                if (prev) prev->next = sp;
                else g_vram_free = sp;
                prev = sp;
            }
        }
    }
}

static void vram_slab_reclaim(u64 done) {
    u32 n = 0;
    for (u32 i = 0; i < g_vram_nretire; i++) {
        if (g_vram_retire[i].tl <= done) {
            vram_slab_free_now(g_vram_retire[i].off, g_vram_retire[i].size);
        } else {
            g_vram_retire[n++] = g_vram_retire[i];
        }
    }
    g_vram_nretire = n;
}

static void vram_slab_retire(u64 off, u64 size, u64 tl, u64 done) {
    if (!size) return;
    if (tl > done && g_vram_nretire >= VRAM_RETIRE_CAP) {
        done = dma_done_tl();
        vram_slab_reclaim(done);
    }
    if (tl <= done) { vram_slab_free_now(off, size); return; }
    if (g_vram_nretire < VRAM_RETIRE_CAP) {
        g_vram_retire[g_vram_nretire++] = (typeof(g_vram_retire[0])){off, size, tl};
    }
}

static int vram_slab_alloc(u64 bytes, u64* out_off, u64* out_size) {
    u64 size = (bytes + VRAM_ALIGN - 1) & ~(VRAM_ALIGN - 1);
    VramSpan *best_prev = NULL, *best = NULL;
    u64 best_waste = ~0ull;
    for (VramSpan *prev = NULL, *cur = g_vram_free; cur; prev = cur, cur = cur->next) {
        if (cur->size >= size) {
            u64 waste = cur->size - size;
            if (waste < best_waste) {
                best_prev = prev; best = cur; best_waste = waste;
                if (waste == 0) break;
            }
        }
    }
    if (!best) return -1;
    *out_off = best->off;
    *out_size = size;
    if (best->size == size) {
        if (best_prev) best_prev->next = best->next;
        else g_vram_free = best->next;
        free(best);
    } else {
        best->off += size;
        best->size -= size;
    }
    return 0;
}

static void vram_ht_rehash(void) {
    static VramBuf tmp[VRAM_PROM_CAP];
    for (u32 i = 0; i < g_vram_nprom; i++)
        tmp[i] = g_vram_ht[g_vram_prom[i].ht_idx];
    memset(g_vram_ht, 0, sizeof g_vram_ht);
    g_vram_tombs = 0;
    g_vram_lo = ~0ull; g_vram_hi = 0;
    memset(g_vram_bloom, 0, sizeof g_vram_bloom);
    g_vram_gen++;
    for (u32 i = 0; i < g_vram_nprom; i++) {
        u32 idx = vram_hash(tmp[i].base, tmp[i].bytes);
        for (u32 step = 0; step < VRAM_HT_CAP; step++) {
            u32 slot = (idx + step) & VRAM_HT_MASK;
            VramBuf* e = &g_vram_ht[slot];
            if (!e->base) {
                *e = tmp[i];
                vram_bloom_add(e->base, e->base + e->bytes);
                g_vram_prom[i].ht_idx = slot;
                break;
            }
        }
    }
}

static void vram_cwarm_bloom_add(u64 a, u64 b) {
    if (a < g_vram_cwarm_lo) g_vram_cwarm_lo = a;
    if (b > g_vram_cwarm_hi) g_vram_cwarm_hi = b;
    u64 p0 = a >> 16, p1 = (b - 1) >> 16;
    if (p1 - p0 > 256) {
        memset(g_vram_cwarm_bloom, 0xff, sizeof g_vram_cwarm_bloom);
        return;
    }
    for (u64 pg = p0; pg <= p1; pg++) {
        u32 bit = dma_bit(pg);
        g_vram_cwarm_bloom[bit >> 6] |= 1ull << (bit & 63);
    }
}

static inline int vram_cwarm_bloom_maybe(u64 a, u64 len) {
    if (!g_vram_ncwarm || a >= g_vram_cwarm_hi || a + len <= g_vram_cwarm_lo) return 0;
    if (len > (1u << 20)) return 1;
    for (u64 pg = a >> 16; pg <= (a + len - 1) >> 16; pg++) {
        u32 bit = dma_bit(pg);
        if ((g_vram_cwarm_bloom[bit >> 6] >> (bit & 63)) & 1) return 1;
    }
    return 0;
}

static void vram_cwarm_rebuild_bloom(void) {
    g_vram_cwarm_lo = ~0ull;
    g_vram_cwarm_hi = 0;
    memset(g_vram_cwarm_bloom, 0, sizeof g_vram_cwarm_bloom);
    for (u32 i = 0; i < g_vram_ncwarm; i++)
        vram_cwarm_bloom_add(g_vram_cwarm[i].base, g_vram_cwarm[i].end);
}

static void vram_cwarm_add(VramCand* c, u32 set, u32 way) {
    if (!c->base || !c->bytes) return;
    u64 end = c->base + c->bytes;
    if (end <= c->base) return;
    if (c->warm_pos1) {
        u32 pos = (u32)c->warm_pos1 - 1;
        g_vram_cwarm[pos] = (VramCandWarm){c->base, end, (u16)set, (u16)way};
        vram_cwarm_bloom_add(c->base, end);
        return;
    }
    if (g_vram_ncwarm >= VRAM_CAND_CAP) return;
    u32 pos = g_vram_ncwarm++;
    g_vram_cwarm[pos] = (VramCandWarm){c->base, end, (u16)set, (u16)way};
    c->warm_pos1 = (u16)(pos + 1);
    vram_cwarm_bloom_add(c->base, end);
}

static void vram_cwarm_remove(VramCand* c) {
    if (!c->warm_pos1) return;
    u32 pos = (u32)c->warm_pos1 - 1;
    c->warm_pos1 = 0;
    if (pos < g_vram_ncwarm) {
        u32 last = --g_vram_ncwarm;
        if (pos < last) {
            VramCandWarm mv = g_vram_cwarm[last];
            g_vram_cwarm[pos] = mv;
            g_vram_cand[mv.set][mv.way].warm_pos1 = (u16)(pos + 1);
        }
    }
    if (!g_vram_ncwarm) {
        g_vram_cwarm_lo = ~0ull;
        g_vram_cwarm_hi = 0;
        memset(g_vram_cwarm_bloom, 0, sizeof g_vram_cwarm_bloom);
    }
}

static void vram_cwarm_clear(void) {
    g_vram_ncwarm = 0;
    g_vram_cwarm_lo = ~0ull;
    g_vram_cwarm_hi = 0;
    memset(g_vram_cwarm_bloom, 0, sizeof g_vram_cwarm_bloom);
}

static void vram_cooldown_clear(void) {
    memset(g_vram_scool, 0, sizeof g_vram_scool);
    memset(g_vram_pcool, 0, sizeof g_vram_pcool);
    memset(g_vram_pcool_strikes, 0, sizeof g_vram_pcool_strikes);
    memset(g_vram_pcool_bloom, 0, sizeof g_vram_pcool_bloom);
    g_vram_pcool_active = 0;
    g_vram_pcool_bloom_stale = 0;
    memset(g_vram_rcool, 0, sizeof g_vram_rcool);
    g_vram_nrcool = 0;
}

static int vram_scool_check(u64 base, u64 bytes, u64 fid, u8* out_strikes) {
    if (!base || !bytes || bytes > UINT32_MAX) return 0;
    VramSpanCool* ways = g_vram_scool[vram_scool_set(base, bytes)];
    u32 b32 = (u32)bytes;
    for (u32 w = 0; w < VRAM_SCOOL_WAYS; w++) {
        if (ways[w].base == base && ways[w].bytes == b32) {
            if (fid < ways[w].cool_until) {
                ways[w].last_frame = fid;
                if (out_strikes && ways[w].strikes > *out_strikes) *out_strikes = ways[w].strikes;
                return 1;
            }
            if (fid > ways[w].cool_until && fid - ways[w].cool_until > VRAM_SCOOL_DECAY_FRAMES) {
                ways[w].strikes = 0;
            } else if (out_strikes && ways[w].strikes > *out_strikes) {
                *out_strikes = ways[w].strikes;
            }
            return 0;
        }
    }
    return 0;
}

static u8 vram_scool_note(u64 base, u64 bytes, u64 fid, u8 prev_strikes, u64* out_cool_until) {
    if (!base || base == ~0ull || !bytes || bytes > UINT32_MAX) {
        if (out_cool_until) *out_cool_until = fid + VRAM_SPAN_COOLDOWN;
        return prev_strikes < 7 ? (u8)(prev_strikes + 1) : 7;
    }
    VramSpanCool* ways = g_vram_scool[vram_scool_set(base, bytes)];
    u32 b32 = (u32)bytes;
    VramSpanCool* dst = NULL;
    VramSpanCool* expired_victim = NULL;
    VramSpanCool* active_victim = &ways[0];
    for (u32 w = 0; w < VRAM_SCOOL_WAYS; w++) {
        if (ways[w].base == base && ways[w].bytes == b32) { dst = &ways[w]; break; }
        if (!ways[w].base) { if (!dst) dst = &ways[w]; continue; }
        if (fid >= ways[w].cool_until) {
            if (!expired_victim || ways[w].last_frame < expired_victim->last_frame)
                expired_victim = &ways[w];
        } else if (ways[w].last_frame < active_victim->last_frame) {
            active_victim = &ways[w];
        }
    }
    if (!dst) dst = expired_victim ? expired_victim : active_victim;
    u8 strikes = prev_strikes;
    if (dst->base == base && dst->bytes == b32) {
        if (!(fid > dst->cool_until && fid - dst->cool_until > VRAM_SCOOL_DECAY_FRAMES) &&
            dst->strikes > strikes)
            strikes = dst->strikes;
    }
    if (strikes < 7) strikes++;
    u64 cool = (u64)VRAM_SPAN_COOLDOWN << (strikes - 1);
    *dst = (VramSpanCool){base, fid + cool, fid, b32, strikes, {0}};
    if (out_cool_until) *out_cool_until = fid + cool;
    return strikes;
}

static void vram_pcool_rebuild_bloom(u32 fid32) {
    memset(g_vram_pcool_bloom, 0, sizeof g_vram_pcool_bloom);
    u32 active = 0;
    for (u32 s = 0; s < VRAM_PCOOL_SETS; s++) {
        for (u32 w = 0; w < VRAM_PCOOL_WAYS; w++) {
            u64 k = g_vram_pcool[s][w].page_key;
            if (!k) continue;
            u32 cu = g_vram_pcool[s][w].cool_until;
            if (cu && fid32 < cu) {
                u32 bit = dma_bit(k - 1);
                g_vram_pcool_bloom[bit >> 6] |= 1ull << (bit & 63);
                active++;
            }
        }
    }
    g_vram_pcool_active = active;
    g_vram_pcool_bloom_stale = 0;
}

static void vram_rcool_note_gpu_write(u64 a, u64 end, u32 fid32) {
    int hit = -1, empty = -1, decayed = -1, expired = -1, one_strike = -1, active = 0;
    for (u32 i = 0; i < VRAM_RCOOL_CAP; i++) {
        VramRangeCool* r = &g_vram_rcool[i];
        if (!r->end) { if (empty < 0) empty = (int)i; continue; }
        if (r->base == a && r->end == end) { hit = (int)i; break; }
        u32 ref = r->cool_until > r->last_frame ? r->cool_until : r->last_frame;
        if (fid32 > ref && fid32 - ref > VRAM_PCOOL_DECAY_FRAMES) {
            if (decayed < 0 || r->last_frame < g_vram_rcool[decayed].last_frame) decayed = (int)i;
        } else if (r->cool_until != 0 && fid32 >= r->cool_until) {
            if (expired < 0 || r->last_frame < g_vram_rcool[expired].last_frame) expired = (int)i;
        } else if (r->cool_until == 0) {
            if (one_strike < 0 || r->last_frame < g_vram_rcool[one_strike].last_frame) one_strike = (int)i;
        } else if (r->last_frame < g_vram_rcool[active].last_frame) {
            active = (int)i;
        }
    }
    if (hit >= 0) {
        VramRangeCool* r = &g_vram_rcool[hit];
        if (r->last_frame == fid32) return;
        if (r->cool_until != 0 && fid32 < r->cool_until) {
            u32 shift = r->strikes > VRAM_PCOOL_THRESHOLD ? (u32)(r->strikes - VRAM_PCOOL_THRESHOLD) : 0u;
            if (shift > 2u) shift = 2u;
            u32 slide = fid32 + ((u32)VRAM_SPAN_COOLDOWN << shift);
            if (slide > r->cool_until) r->cool_until = slide;
        } else {
            u32 ref = r->cool_until > r->last_frame ? r->cool_until : r->last_frame;
            if (fid32 > ref && fid32 - ref > VRAM_PCOOL_DECAY_FRAMES) {
                r->strikes = 1;
                r->cool_until = 0;
            } else {
                if (r->strikes < VRAM_PCOOL_THRESHOLD + 6) r->strikes++;
                if (r->strikes >= VRAM_PCOOL_THRESHOLD)
                    r->cool_until = fid32 + ((u32)VRAM_SPAN_COOLDOWN << (r->strikes - VRAM_PCOOL_THRESHOLD));
            }
        }
        r->last_frame = fid32;
        return;
    }
    int v = empty >= 0 ? empty : decayed >= 0 ? decayed : expired >= 0 ? expired
          : one_strike >= 0 ? one_strike : active;
    g_vram_rcool[v] = (VramRangeCool){a, end, 0, fid32, 1, {0}};
    if ((u32)v + 1u > g_vram_nrcool) g_vram_nrcool = (u32)v + 1u;
}

static void vram_pcool_note_gpu_write(u64 a, u64 end, u64 fid) {
    if (a >= end) return;
    u32 fid32 = (u32)fid;
    u64 p0 = a >> VRAM_PCOOL_SHIFT;
    u64 p1 = (end - 1) >> VRAM_PCOOL_SHIFT;
    if (p1 - p0 >= VRAM_PCOOL_MAX_PAGES) {
        vram_rcool_note_gpu_write(a, end, fid32);
        return;
    }
    for (u64 pg = p0; pg <= p1; pg++) {
        u64 key = pg + 1;
        u32 set = vram_pcool_set(key);
        VramPageCool* ways = g_vram_pcool[set];
        u8* sways = g_vram_pcool_strikes[set];
        int hit = -1, empty = -1, decayed = -1, expired = -1, one_strike = -1, active = 0;
        for (u32 w = 0; w < VRAM_PCOOL_WAYS; w++) {
            u64 k = ways[w].page_key;
            if (k == key) { hit = (int)w; break; }
            if (!k) { if (empty < 0) empty = (int)w; continue; }
            u32 cu = ways[w].cool_until;
            u32 lf = ways[w].last_frame;
            u32 ref = cu > lf ? cu : lf;
            if (fid32 > ref && fid32 - ref > VRAM_PCOOL_DECAY_FRAMES) {
                if (decayed < 0 || lf < ways[decayed].last_frame) decayed = (int)w;
            } else if (cu != 0 && fid32 >= cu) {
                if (expired < 0 || lf < ways[expired].last_frame) expired = (int)w;
            } else if (cu == 0) {
                if (one_strike < 0 || lf < ways[one_strike].last_frame) one_strike = (int)w;
            } else if (lf < ways[active].last_frame) {
                active = (int)w;
            }
        }
        if (hit >= 0) {
            VramPageCool* dst = &ways[hit];
            if (dst->last_frame == fid32) continue;
            u32 old_cu = dst->cool_until;
            u8 st = sways[hit];
            if (old_cu != 0 && fid32 < old_cu) {
                u32 shift = st > VRAM_PCOOL_THRESHOLD ? (u32)(st - VRAM_PCOOL_THRESHOLD) : 0u;
                if (shift > 2u) shift = 2u;
                u32 slide = fid32 + ((u32)VRAM_SPAN_COOLDOWN << shift);
                if (slide > dst->cool_until) dst->cool_until = slide;
            } else {
                u32 ref = old_cu > dst->last_frame ? old_cu : dst->last_frame;
                if (fid32 > ref && fid32 - ref > VRAM_PCOOL_DECAY_FRAMES) {
                    sways[hit] = 1;
                    dst->cool_until = 0;
                    if (old_cu != 0 && ++g_vram_pcool_bloom_stale >= 4096u)
                        vram_pcool_rebuild_bloom(fid32);
                } else {
                    if (st < VRAM_PCOOL_THRESHOLD + 6) st++;
                    sways[hit] = st;
                    if (st >= VRAM_PCOOL_THRESHOLD) {
                        u32 cool = (u32)VRAM_SPAN_COOLDOWN << (st - VRAM_PCOOL_THRESHOLD);
                        dst->cool_until = fid32 + cool;
                        u32 bit = dma_bit(pg);
                        g_vram_pcool_bloom[bit >> 6] |= 1ull << (bit & 63);
                        g_vram_pcool_active++;
                    }
                }
            }
            dst->last_frame = fid32;
        } else {
            int v = empty >= 0 ? empty : decayed >= 0 ? decayed : expired >= 0 ? expired
                  : one_strike >= 0 ? one_strike : active;
            u32 old_cu = ways[v].cool_until;
            ways[v] = (VramPageCool){key, 0, fid32};
            sways[v] = 1;
            if (old_cu != 0 && ++g_vram_pcool_bloom_stale >= 4096u)
                vram_pcool_rebuild_bloom(fid32);
        }
    }
}

static int vram_pcool_is_cooled(u64 base, u64 bytes, u64 fid) {
    if ((!g_vram_pcool_active && !g_vram_nrcool) || !bytes) return 0;
    u32 fid32 = (u32)fid;
    if (__builtin_expect(g_vram_nrcool != 0, 0)) {
        u64 end = base + bytes;
        if (end < base) end = ~0ull;
        for (u32 i = 0; i < g_vram_nrcool; i++) {
            const VramRangeCool* r = &g_vram_rcool[i];
            if (r->cool_until && fid32 < r->cool_until && base < r->end && end > r->base)
                return 1;
        }
    }
    if (!g_vram_pcool_active) return 0;
    u64 p0 = base >> VRAM_PCOOL_SHIFT;
    u64 p1 = (base + bytes - 1) >> VRAM_PCOOL_SHIFT;
    u64 count = p1 - p0 + 1;
    u32 probes = count <= 32 ? (u32)count : 32u;
    for (u32 i = 0; i < probes; i++) {
        u64 pg = count <= 32 ? (p0 + i) : (p0 + (p1 - p0) * (u64)i / (probes - 1));
        u32 bit = dma_bit(pg);
        if (!((g_vram_pcool_bloom[bit >> 6] >> (bit & 63)) & 1)) continue;
        u64 key = pg + 1;
        VramPageCool* ways = g_vram_pcool[vram_pcool_set(key)];
        for (u32 w = 0; w < VRAM_PCOOL_WAYS; w++) {
            if (ways[w].page_key == key) {
                if (ways[w].cool_until && fid32 < ways[w].cool_until) return 1;
                break;
            }
        }
    }
    return 0;
}

static int vram_pcool_recently_written(u64 base, u64 bytes, u64 fid) {
    if (!bytes) return 0;
    u32 fid32 = (u32)fid;
    if (__builtin_expect(g_vram_nrcool != 0, 0)) {
        u64 end = base + bytes;
        if (end < base) end = ~0ull;
        for (u32 i = 0; i < g_vram_nrcool; i++) {
            const VramRangeCool* r = &g_vram_rcool[i];
            if (!r->end || base >= r->end || end <= r->base) continue;
            if (r->cool_until && fid32 < r->cool_until) return 1;
            u32 ref = r->cool_until > r->last_frame ? r->cool_until : r->last_frame;
            if (fid32 <= ref || fid32 - ref <= VRAM_PCOOL_DECAY_FRAMES) return 1;
        }
    }
    u64 p0 = base >> VRAM_PCOOL_SHIFT;
    u64 p1 = (base + bytes - 1) >> VRAM_PCOOL_SHIFT;
    for (u64 pg = p0; pg <= p1; pg++) {
        u64 key = pg + 1;
        const VramPageCool* ways = g_vram_pcool[vram_pcool_set(key)];
        for (u32 w = 0; w < VRAM_PCOOL_WAYS; w++) {
            if (ways[w].page_key != key) continue;
            u32 cu = ways[w].cool_until;
            u32 lf = ways[w].last_frame;
            if (cu && fid32 < cu) return 1;
            u32 ref = cu > lf ? cu : lf;
            if (fid32 <= ref || fid32 - ref <= VRAM_PCOOL_DECAY_FRAMES) return 1;
            break;
        }
    }
    return 0;
}

static inline int vram_chunk_is_whole_replace(u64 a, u64 end, int cpu, u64 chunk_base, u64 fid,
                                              u8 strikes, u32 prom_frame) {
    if (cpu || a > chunk_base || end <= chunk_base || (end - chunk_base) < VRAM_CHUNK_SIZE)
        return 0;
    if (strikes && (u32)fid >= prom_frame && (u32)fid - prom_frame <= VRAM_PCOOL_DECAY_FRAMES)
        return 0;
    return !vram_pcool_recently_written(chunk_base, VRAM_CHUNK_SIZE, fid);
}

static inline int vram_ccand_is_whole_replace(u64 a, u64 end, int cpu, u64 chunk_base,
                                              const VramChunkCand* cc, u64 fid) {
    if (cpu || a > chunk_base || end <= chunk_base || (end - chunk_base) < VRAM_CHUNK_SIZE)
        return 0;
    if (cc->cool_until && (fid < cc->cool_until ||
                           (fid - cc->cool_until <= VRAM_PCOOL_DECAY_FRAMES)))
        return 0;
    return !vram_pcool_recently_written(chunk_base, VRAM_CHUNK_SIZE, fid);
}

static void vram_span_note_cooldown(u64 base, u64 bytes, u64 fid, u8 prev_strikes) {
    if (!base || base == ~0ull || !bytes) return;
    u64 cool_until = 0;
    u8 strikes = vram_scool_note(base, bytes, fid, prev_strikes, &cool_until);
    u32 set = vram_cand_set(base, bytes);
    VramCand* ways = g_vram_cand[set];
    VramCand* c = NULL;
    if (ways[0].base == base && ways[0].bytes == bytes) c = &ways[0];
    else if (ways[1].base == base && ways[1].bytes == bytes) c = &ways[1];
    else {
        int c0 = ways[0].base && fid < ways[0].cool_until;
        int c1 = ways[1].base && fid < ways[1].cool_until;
        if (!ways[0].base) c = &ways[0];
        else if (!ways[1].base) c = &ways[1];
        else if (c0 != c1) c = c0 ? &ways[1] : &ways[0];
        else c = (ways[0].last_frame <= ways[1].last_frame) ? &ways[0] : &ways[1];
    }
    if (c->base == base && c->bytes == bytes && c->strikes >= strikes) {
        strikes = c->strikes < 7 ? (u8)(c->strikes + 1) : 7;
        u64 c2 = fid + ((u64)VRAM_SPAN_COOLDOWN << (strikes - 1));
        if (c2 > cool_until) cool_until = c2;
    }
    vram_cwarm_remove(c);
    *c = (VramCand){base, bytes, 0, fid, cool_until, 0, 0, 0, strikes, {0}};
}

static inline void vram_cool_span_cand(VramCand* c, u64 fid) {
    u64 cool_until = 0;
    u8 strikes = vram_scool_note(c->base, c->bytes, fid, c->strikes, &cool_until);
    vram_cwarm_remove(c);
    c->seen_frames = 0;
    c->hashed = 0;
    c->last_frame = fid;
    c->strikes = strikes;
    c->cool_until = cool_until;
}

static void vram_pend_enqueue(u64 base, u64 bytes, u64 hash, u8 is_chunk, u8 strikes) {
    for (u32 i = 0; i < g_vram_npend; i++) {
        if (g_vram_pend[i].is_chunk == is_chunk &&
            g_vram_pend[i].base == base &&
            g_vram_pend[i].bytes == bytes) {
            g_vram_pend[i].hash = hash;
            if (strikes > g_vram_pend[i].strikes) g_vram_pend[i].strikes = strikes;
            return;
        }
    }
    if (g_vram_npend < VRAM_PEND_PROM_CAP) {
        g_vram_pend[g_vram_npend++] = (VramPendProm){base, bytes, hash, is_chunk, strikes};
        D.vram_prom_deferred++;
    }
}

static void vram_pend_clear(void) { g_vram_npend = 0; }

static void vram_chunk_note_cooldown(u64 key, u64 fid, u8 prev_strikes);

static void vram_pend_invalidate_range(u64 a, u64 end, int cpu, u64 fid) {
    if (!g_vram_npend) return;
    for (u32 i = g_vram_npend; i > 0; i--) {
        VramPendProm p = g_vram_pend[i - 1];
        u64 p_base = p.is_chunk ? (p.base << VRAM_CHUNK_SHIFT) : p.base;
        u64 p_end = p_base + p.bytes;
        if (p_base < end && p_end > a) {
            g_vram_pend[i - 1] = g_vram_pend[--g_vram_npend];
            if (!p.is_chunk) {
                if (!vram_scool_check(p.base, p.bytes, fid, NULL))
                    vram_span_note_cooldown(p.base, p.bytes, fid, p.strikes);
            } else {
                u64 key = p.base + 1;
                VramChunkCand* ways = g_vram_ccand[vram_chunk_cand_set(key)];
                VramChunkCand* c = (ways[0].key == key) ? &ways[0] : (ways[1].key == key ? &ways[1] : NULL);
                if (!cpu && a <= p_base && end > p_base && (end - p_base) >= VRAM_CHUNK_SIZE &&
                    (!c || vram_ccand_is_whole_replace(a, end, cpu, p_base, c, fid)) &&
                    !vram_pcool_recently_written(p_base, VRAM_CHUNK_SIZE, fid)) {
                    if (c) c->key = 0;
                } else if (!c || fid >= c->cool_until) {
                    vram_chunk_note_cooldown(key, fid, p.strikes);
                }
            }
        }
    }
}

static void vram_retire_entry_ex(VramBuf* e, int is_invalidation, u64 done, u64 fid,
                                 int batch, VramFreeSpan* bulk_free, u32* nbulk, int note_cool) {
    u64 base = e->base;
    u64 bytes = e->bytes;
    u8 strikes = e->strikes;
    if (e->prom_frame && (u32)fid > e->prom_frame && (u32)fid - e->prom_frame > VRAM_SCOOL_DECAY_FRAMES)
        strikes = 0;
    if (e->slab_size) {
        if (d1_split) {
            g_vram_dropped_spans[g_vram_dropped_head++ & 255u] =
                (typeof(g_vram_dropped_spans[0])){e->slab_off, bytes, base};
            if (!batch) {
                if (D.sh_res_hi > D.sh_vram_inv_hi) D.sh_vram_inv_hi = D.sh_res_hi;
                d1_split_signal();
            }
        }
        if (bulk_free && e->last_tl <= done && *nbulk < VRAM_PROM_CAP) {
            bulk_free[(*nbulk)++] = (VramFreeSpan){e->slab_off, e->slab_size};
        } else {
            vram_slab_retire(e->slab_off, e->slab_size, e->last_tl, done);
        }
        if (D.vram_entries) D.vram_entries--;
        if (D.vram_bytes >= e->slab_size) D.vram_bytes -= e->slab_size;
        if (!batch) g_vram_gen++;
        if (is_invalidation) {
            D.vram_invalidations++;
            if (note_cool) vram_span_note_cooldown(base, bytes, fid, strikes);
        } else {
            D.vram_evictions++;
        }
    }
    e->base = ~0ull;
    e->slab_size = 0;
    if (g_vram_used) g_vram_used--;
    g_vram_tombs++;
}

static void vram_retire_entry(VramBuf* e, int is_invalidation, u64 done) {
    u64 fid = atomic_load_explicit(&D.frame_id, memory_order_relaxed);
    vram_retire_entry_ex(e, is_invalidation, done, fid, 0, NULL, NULL, 1);
}

static void vram_drop_entry(VramBuf* e, int is_invalidation) {
    vram_prom_remove_idx((u32)(e - g_vram_ht), e->base);
    vram_retire_entry(e, is_invalidation, dma_done_tl());
}

static void vram_chunk_reclaim(u64 done) {
    u32 n = 0;
    for (u32 i = 0; i < g_vram_ncretire; i++) {
        if (g_vram_cretire[i].tl <= done) {
            if (g_vram_ncfree < VRAM_CHUNK_MAX_SLOTS)
                g_vram_cfree[g_vram_ncfree++] = g_vram_cretire[i].slot;
        } else {
            g_vram_cretire[n++] = g_vram_cretire[i];
        }
    }
    g_vram_ncretire = n;
}

static void vram_chunk_retire_with_done(u16 slot, u64 tl, u64 done) {
    if (tl <= done) {
        if (g_vram_ncfree < VRAM_CHUNK_MAX_SLOTS) g_vram_cfree[g_vram_ncfree++] = slot;
        return;
    }
    if (g_vram_ncretire >= VRAM_CHUNK_RETIRE_CAP) vram_chunk_reclaim(done);
    if (g_vram_ncretire < VRAM_CHUNK_RETIRE_CAP)
        g_vram_cretire[g_vram_ncretire++] = (typeof(g_vram_cretire[0])){slot, tl};
}

static void vram_chunk_note_cooldown(u64 key, u64 fid, u8 prev_strikes) {
    u32 set = vram_chunk_cand_set(key);
    VramChunkCand* ways = g_vram_ccand[set];
    VramChunkCand* c = NULL;
    if (ways[0].key == key) c = &ways[0];
    else if (ways[1].key == key) c = &ways[1];
    else {
        int c0 = ways[0].key && fid < ways[0].cool_until;
        int c1 = ways[1].key && fid < ways[1].cool_until;
        if (!ways[0].key) c = &ways[0];
        else if (!ways[1].key) c = &ways[1];
        else if (c0 != c1) c = c0 ? &ways[1] : &ways[0];
        else c = (ways[0].last_frame <= ways[1].last_frame) ? &ways[0] : &ways[1];
    }
    u8 strikes = prev_strikes;
    if (c->key == key) {
        u64 ref = c->cool_until > c->last_frame ? c->cool_until : c->last_frame;
        if (fid > ref && fid - ref > VRAM_SCOOL_DECAY_FRAMES) strikes = 0;
        else if (c->strikes > strikes) strikes = c->strikes;
    }
    if (strikes < 7) strikes++;
    u64 cool = (u64)VRAM_CHUNK_COOLDOWN << (strikes - 1);
    *c = (VramChunkCand){key, 0, fid, fid + cool, 0, 0, strikes, {0}};
}

static void vram_chunk_ht_rehash(void) {
    static VramChunk tmp[VRAM_CHUNK_MAX_SLOTS];
    u32 n = g_vram_ncactive;
    for (u32 i = 0; i < n; i++)
        tmp[i] = g_vram_cht[g_vram_cactive[i]];
    memset(g_vram_cht, 0, sizeof g_vram_cht);
    g_vram_cused = 0;
    g_vram_ctombs = 0;
    g_vram_ncactive = 0;
    g_vram_clo = ~0ull;
    g_vram_chi = 0;
    memset(g_vram_cbloom, 0, sizeof g_vram_cbloom);
    g_vram_gen++;
    for (u32 i = 0; i < n; i++) {
        if (!tmp[i].key || tmp[i].key == ~0ull) continue;
        u32 idx = vram_chunk_hash(tmp[i].key);
        for (u32 step = 0; step < VRAM_CHUNK_HT_CAP; step++) {
            u32 hslot = (idx + step) & VRAM_CHUNK_HT_MASK;
            VramChunk* e = &g_vram_cht[hslot];
            if (!e->key) {
                *e = tmp[i];
                e->active_pos = (u16)g_vram_ncactive;
                g_vram_cactive[g_vram_ncactive++] = (u16)hslot;
                g_vram_cused++;
                u64 cid = e->key - 1;
                vram_cbloom_add(cid);
                u64 cb = cid << VRAM_CHUNK_SHIFT;
                if (cb < g_vram_clo) g_vram_clo = cb;
                if (cb + VRAM_CHUNK_SIZE > g_vram_chi) g_vram_chi = cb + VRAM_CHUNK_SIZE;
                break;
            }
        }
    }
}

static inline VramChunk* vram_chunk_ht_find(u64 key) {
    u32 idx = vram_chunk_hash(key);
    for (u32 step = 0; step < VRAM_CHUNK_HT_CAP; step++) {
        VramChunk* e = &g_vram_cht[(idx + step) & VRAM_CHUNK_HT_MASK];
        if (!e->key) return NULL;
        if (e->key == key) return e;
    }
    return NULL;
}

static VramChunk* vram_chunk_ht_insert(u64 key, u64 hash, u16 slot) {
    if (g_vram_ctombs >= VRAM_CHUNK_HT_CAP / 4) vram_chunk_ht_rehash();
    if (g_vram_cused >= VRAM_CHUNK_MAX_SLOTS || g_vram_ncactive >= VRAM_CHUNK_MAX_SLOTS) return NULL;
    u32 pf = (u32)atomic_load_explicit(&D.frame_id, memory_order_relaxed);
    u32 idx = vram_chunk_hash(key);
    u32 tomb = ~0u;
    for (u32 step = 0; step < VRAM_CHUNK_HT_CAP; step++) {
        u32 hslot = (idx + step) & VRAM_CHUNK_HT_MASK;
        VramChunk* e = &g_vram_cht[hslot];
        if (!e->key) {
            if (tomb != ~0u) { hslot = tomb; e = &g_vram_cht[hslot]; g_vram_ctombs--; }
            *e = (VramChunk){key, hash, D.now, D.now, D.tl_val + 1, pf, slot, (u16)g_vram_ncactive, 0, {0}};
            g_vram_cactive[g_vram_ncactive++] = (u16)hslot;
            g_vram_cused++;
            u64 cid = key - 1;
            vram_cbloom_add(cid);
            u64 cb = cid << VRAM_CHUNK_SHIFT;
            if (slot < VRAM_CHUNK_MAX_SLOTS) g_vram_slot_guest[slot] = cb;
            if (cb < g_vram_clo) g_vram_clo = cb;
            if (cb + VRAM_CHUNK_SIZE > g_vram_chi) g_vram_chi = cb + VRAM_CHUNK_SIZE;
            return e;
        }
        if (e->key == ~0ull && tomb == ~0u) tomb = hslot;
    }
    if (tomb != ~0u) {
        VramChunk* e = &g_vram_cht[tomb];
        g_vram_ctombs--;
        *e = (VramChunk){key, hash, D.now, D.now, D.tl_val + 1, pf, slot, (u16)g_vram_ncactive, 0, {0}};
        g_vram_cactive[g_vram_ncactive++] = (u16)tomb;
        g_vram_cused++;
        u64 cid = key - 1;
        vram_cbloom_add(cid);
        u64 cb = cid << VRAM_CHUNK_SHIFT;
        if (slot < VRAM_CHUNK_MAX_SLOTS) g_vram_slot_guest[slot] = cb;
        if (cb < g_vram_clo) g_vram_clo = cb;
        if (cb + VRAM_CHUNK_SIZE > g_vram_chi) g_vram_chi = cb + VRAM_CHUNK_SIZE;
        return e;
    }
    return NULL;
}

static void vram_chunk_drop_ex(VramChunk* e, int is_invalidation, u64 done, u64 fid,
                               int batch, int note_cool) {
    u64 key = e->key;
    u16 pos = e->active_pos;
    u8 strikes = e->strikes;
    if (e->prom_frame && (u32)fid > e->prom_frame && (u32)fid - e->prom_frame > VRAM_SCOOL_DECAY_FRAMES)
        strikes = 0;
    vram_chunk_retire_with_done(e->slot, e->last_tl, done);
    if (pos < g_vram_ncactive) {
        u32 last = --g_vram_ncactive;
        if (pos < last) {
            u16 moved_idx = g_vram_cactive[last];
            g_vram_cactive[pos] = moved_idx;
            g_vram_cht[moved_idx].active_pos = pos;
        }
    }
    if (D.vram_chunk_entries) D.vram_chunk_entries--;
    if (D.vram_chunk_bytes >= VRAM_CHUNK_SIZE) D.vram_chunk_bytes -= VRAM_CHUNK_SIZE;
    if (!batch) {
        g_vram_gen++;
        if (d1_split) {
            if (D.sh_res_hi > D.sh_vram_inv_hi) D.sh_vram_inv_hi = D.sh_res_hi;
            d1_split_signal();
        }
    }
    if (is_invalidation) {
        D.vram_invalidations++;
        if (note_cool) vram_chunk_note_cooldown(key, fid, strikes);
    } else {
        D.vram_evictions++;
    }
    e->key = ~0ull;
    if (g_vram_cused) g_vram_cused--;
    g_vram_ctombs++;
}

static void vram_chunk_drop(VramChunk* e, int is_invalidation) {
    u64 fid = atomic_load_explicit(&D.frame_id, memory_order_relaxed);
    vram_chunk_drop_ex(e, is_invalidation, dma_done_tl(), fid, 0, 1);
}

static void vram_cache_invalidate_all(void) {
    vram_pend_clear();
    u64 fid = atomic_load_explicit(&D.frame_id, memory_order_relaxed);
    int dropped = 0;
    u64 done = 0;
    if (g_vram_ncactive || g_vram_nprom) done = dma_done_tl();
    if (g_vram_ncactive) {
        dropped = 1;
        while (g_vram_ncactive > 0)
            vram_chunk_drop_ex(&g_vram_cht[g_vram_cactive[g_vram_ncactive - 1]], 1, done, fid, 1, 0);
        vram_chunk_ht_rehash();
    }
    memset(g_vram_ccand, 0, sizeof g_vram_ccand);
    if (g_vram_nprom) {
        dropped = 1;
        u32 nbulk = 0;
        while (g_vram_nprom > 0)
            vram_retire_entry_ex(&g_vram_ht[g_vram_prom[--g_vram_nprom].ht_idx], 1, done, fid, 1,
                                 g_vram_bulk_free, &nbulk, 0);
        if (nbulk) vram_slab_free_bulk(g_vram_bulk_free, nbulk);
        vram_ht_rehash();
    }
    if (dropped && d1_split) {
        if (D.sh_res_hi > D.sh_vram_inv_hi) D.sh_vram_inv_hi = D.sh_res_hi;
        d1_split_signal();
    }
    memset(g_vram_cand, 0, sizeof g_vram_cand);
    vram_cwarm_clear();
    vram_cooldown_clear();
}

static inline void vram_cool_candidate(VramChunkCand* c, u64 fid) {
    u64 ref = c->cool_until > c->last_frame ? c->cool_until : c->last_frame;
    if (c->strikes && fid > ref && fid - ref > VRAM_SCOOL_DECAY_FRAMES)
        c->strikes = 0;
    c->seen_frames = c->hashed = 0;
    c->last_frame = fid;
    if (c->strikes < 7) c->strikes++;
    c->cool_until = fid + ((u64)VRAM_CHUNK_COOLDOWN << (c->strikes - 1));
}

static u32 vram_invalidate_range_ex(u64 a, u64 end, int cpu, u32* out_chunks) {
    u64 len = end - a;
    u64 first = (a >> VRAM_CHUNK_SHIFT) + 1;
    u64 last = ((end - 1) >> VRAM_CHUNK_SHIFT) + 1;
    int check_ht = g_vram_ncactive && a < g_vram_chi && end > g_vram_clo;
    int check_cand = cpu || len <= (4ull << 20);
    u64 fid = atomic_load_explicit(&D.frame_id, memory_order_relaxed);
    u64 done = 0;
    int have_done = 0;
    u32 dropped_chunks = 0;
    u32 dropped_spans = 0;
    u32 nbulk_free = 0;
    u32 before = g_vram_ncactive;
    if (len > VRAM_LARGE_RANGE_BYTES) {
        D.vram_large_ranges++;
        if (check_ht) {
            for (u32 i = g_vram_ncactive; i > 0; i--) {
                VramChunk* c = &g_vram_cht[g_vram_cactive[i - 1]];
                if (first <= c->key && c->key <= last) {
                    if (!have_done) { done = dma_done_tl(); have_done = 1; }
                    u64 chunk_base = (c->key - 1) << VRAM_CHUNK_SHIFT;
                    int whole_rep = vram_chunk_is_whole_replace(a, end, cpu, chunk_base, fid,
                                                                c->strikes, c->prom_frame);
                    vram_chunk_drop_ex(c, 1, done, fid, 1, !whole_rep);
                    dropped_chunks++;
                }
            }
        }
        D.vram_large_chunks += before - g_vram_ncactive;
        for (u32 i = 0; i < VRAM_CHUNK_CAND_SETS; i++) {
            for (int j = 0; j < 2; j++) {
                VramChunkCand* c = &g_vram_ccand[i][j];
                if (first <= c->key && c->key <= last) {
                    if (c->last_frame == fid && fid < c->cool_until) continue;
                    u64 chunk_base = (c->key - 1) << VRAM_CHUNK_SHIFT;
                    if (vram_ccand_is_whole_replace(a, end, cpu, chunk_base, c, fid))
                        c->key = 0;
                    else
                        vram_cool_candidate(c, fid);
                }
            }
        }
    } else if (check_ht || check_cand) {
        for (u64 key = first; key <= last; key++) {
            u64 chunk_base = (key - 1) << VRAM_CHUNK_SHIFT;
            VramChunk* c = check_ht ? vram_chunk_ht_find(key) : NULL;
            if (c) {
                if (!have_done) { done = dma_done_tl(); have_done = 1; }
                int whole_rep = vram_chunk_is_whole_replace(a, end, cpu, chunk_base, fid,
                                                            c->strikes, c->prom_frame);
                vram_chunk_drop_ex(c, 1, done, fid, 1, !whole_rep);
                if (whole_rep) {
                    VramChunkCand* ways = g_vram_ccand[vram_chunk_cand_set(key)];
                    if (ways[0].key == key) ways[0].key = 0;
                    else if (ways[1].key == key) ways[1].key = 0;
                }
                dropped_chunks++;
                continue;
            }
            if (!check_cand) continue;
            VramChunkCand* ways = g_vram_ccand[vram_chunk_cand_set(key)];
            VramChunkCand* cc = (ways[0].key == key) ? &ways[0] : (ways[1].key == key ? &ways[1] : NULL);
            if (cc) {
                if (vram_ccand_is_whole_replace(a, end, cpu, chunk_base, cc, fid))
                    cc->key = 0;
                else
                    vram_cool_candidate(cc, fid);
            }
        }
    }
    if (before != g_vram_ncactive && g_vram_ctombs >= VRAM_CHUNK_HT_CAP / 4)
        vram_chunk_ht_rehash();
    if (g_vram_npend) vram_pend_invalidate_range(a, end, cpu, fid);
    if (vram_cwarm_bloom_maybe(a, len)) {
        u32 hits = 0;
        for (u32 i = g_vram_ncwarm; i > 0; i--) {
            VramCandWarm w = g_vram_cwarm[i - 1];
            if (w.base < end && w.end > a) {
                vram_cool_span_cand(&g_vram_cand[w.set][w.way], fid);
                hits++;
            }
        }
        if (!hits && g_vram_ncwarm) vram_cwarm_rebuild_bloom();
    }
    if (vram_bloom_maybe(a, len)) {
        u32 lo = 0, hi = g_vram_nprom;
        while (lo < hi) {
            u32 mid = (lo + hi) >> 1;
            if (g_vram_prom[mid].prefix_max_end <= a) lo = mid + 1;
            else hi = mid;
        }
        if (lo < g_vram_nprom && g_vram_prom[lo].base < end) {
            if (!have_done) { done = dma_done_tl(); have_done = 1; }
            u32 out = lo, i = lo;
            u64 mx = lo ? g_vram_prom[lo - 1].prefix_max_end : 0;
            for (; i < g_vram_nprom && g_vram_prom[i].base < end; i++) {
                VramProm p = g_vram_prom[i];
                if (p.end > a) {
                    vram_retire_entry_ex(&g_vram_ht[p.ht_idx], 1, done, fid, 1,
                                         g_vram_bulk_free, &nbulk_free, 1);
                    dropped_spans++;
                } else {
                    if (p.end > mx) mx = p.end;
                    p.prefix_max_end = mx;
                    g_vram_prom[out++] = p;
                }
            }
            memmove(&g_vram_prom[out], &g_vram_prom[i], (g_vram_nprom - i) * sizeof g_vram_prom[0]);
            g_vram_nprom -= i - out;
            vram_prom_recompute_prefix(out);
            if (nbulk_free) vram_slab_free_bulk(g_vram_bulk_free, nbulk_free);
            if (g_vram_tombs >= VRAM_HT_CAP / 4) vram_ht_rehash();
        }
    }
    if (!cpu)
        vram_pcool_note_gpu_write(a, end, fid);
    if (dropped_chunks || dropped_spans) {
        g_vram_gen++;
        if (d1_split) {
            if (D.sh_res_hi > D.sh_vram_inv_hi) D.sh_vram_inv_hi = D.sh_res_hi;
            d1_split_signal();
        }
    }
    if (out_chunks) *out_chunks = dropped_chunks;
    return dropped_chunks + dropped_spans;
}

static inline u32 vram_invalidate_range(u64 a, u64 end, int cpu) {
    return vram_invalidate_range_ex(a, end, cpu, NULL);
}

static void vram_cache_invalidate(u64 a, u64 len) {
    if (!D.vram_ok || !len) return;
    u64 end = vram_write_end(a, len);
    if (a == end) return;
    u32 drops = vram_invalidate_range_ex(a, end, 0, NULL);
    if (drops) D.vram_inv_gpu += drops;
}

static void vram_drain_cpu_invalidations(void) {
    VramWrite local_cpu[VRAM_INV_CAP];
    VramWrite local_gpu[VRAM_INV_CAP];
    pthread_mutex_lock(&g_vram_inv_m);
    u64 seq = atomic_load_explicit(&g_vram_inv_seq, memory_order_acquire);
    g_vram_inv_seen = seq;
    u64 cpu_writes = g_vram_cpu_qwrites;
    g_vram_cpu_qwrites = 0;
    int cpu_all = g_vram_inv_all;
    u32 cpu_n = g_vram_ninv;
    if (!cpu_all && cpu_n) memcpy(local_cpu, g_vram_inv, cpu_n * sizeof(VramWrite));
    g_vram_inv_all = 0;
    g_vram_ninv = 0;
    int gpu_all = g_vram_ginv_all;
    u32 gpu_n = g_vram_nginv;
    if (!gpu_all && gpu_n) memcpy(local_gpu, g_vram_ginv, gpu_n * sizeof(VramWrite));
    g_vram_ginv_all = 0;
    g_vram_nginv = 0;
    pthread_mutex_unlock(&g_vram_inv_m);

    if (gpu_all) {
        u64 before = D.vram_invalidations;
        if (D.vram_ok) vram_cache_invalidate_all();
        D.vram_inv_overflow += D.vram_invalidations - before;
    } else if (gpu_n) {
        for (u32 i = 0; i < gpu_n; i++)
            if (D.vram_ok) vram_cache_invalidate(local_gpu[i].a, local_gpu[i].b - local_gpu[i].a);
    }
    if (cpu_writes || cpu_all || cpu_n) {
        u64 before = D.vram_invalidations;
        D.vram_cpu_writes += cpu_writes;
        if (cpu_all) {
            D.vram_cpu_overflows++;
            if (D.vram_ok) vram_cache_invalidate_all();
            if (D.tex_on) tex_note_host_range(0, UINT64_MAX);
            D.vram_inv_overflow += D.vram_invalidations - before;
        } else {
            D.vram_cpu_ranges += cpu_n;
            if (cpu_writes >= cpu_n) D.vram_cpu_merged += cpu_writes - cpu_n;
            for (u32 i = 0; i < cpu_n; i++) {
                if (D.vram_ok) vram_invalidate_range(local_cpu[i].a, local_cpu[i].b, 1);
                if (D.tex_on) tex_note_host_range(local_cpu[i].a, local_cpu[i].b);
            }
            D.vram_inv_cpu += D.vram_invalidations - before;
        }
    }
}

static inline void vram_poll_cpu_invalidations(void) {
    if (__builtin_expect(atomic_load_explicit(&g_vram_inv_seq, memory_order_acquire) != g_vram_inv_seen, 0))
        vram_drain_cpu_invalidations();
}

static inline VramBuf* vram_ht_find(u64 base, u64 bytes) {
    u32 idx = vram_hash(base, bytes);
    for (u32 step = 0; step < VRAM_HT_CAP; step++) {
        VramBuf* e = &g_vram_ht[(idx + step) & VRAM_HT_MASK];
        if (!e->base) return NULL;
        if (e->base == base && e->bytes == bytes) return e;
    }
    return NULL;
}

static VramBuf* vram_ht_insert_promoted(u64 base, u64 bytes, u64 slab_off, u64 slab_size, u64 hash) {
    if (g_vram_tombs >= VRAM_HT_CAP / 4) vram_ht_rehash();
    if (g_vram_used >= VRAM_PROM_CAP) return NULL;
    u32 pf = (u32)atomic_load_explicit(&D.frame_id, memory_order_relaxed);
    u32 idx = vram_hash(base, bytes);
    u32 tomb_slot = ~0u;
    for (u32 step = 0; step < VRAM_HT_CAP; step++) {
        u32 slot = (idx + step) & VRAM_HT_MASK;
        VramBuf* e = &g_vram_ht[slot];
        if (!e->base) {
            if (tomb_slot != ~0u) { slot = tomb_slot; e = &g_vram_ht[slot]; g_vram_tombs--; }
            *e = (VramBuf){base, bytes, slab_off, slab_size, hash, D.now, D.now, D.tl_val + 1, pf, 0, {0}};
            g_vram_used++;
            vram_bloom_add(base, base + bytes);
            vram_prom_insert(base, base + bytes, slab_off, slot);
            return e;
        }
        if (e->base == ~0ull && tomb_slot == ~0u) tomb_slot = slot;
    }
    if (tomb_slot != ~0u) {
        VramBuf* e = &g_vram_ht[tomb_slot];
        g_vram_tombs--;
        *e = (VramBuf){base, bytes, slab_off, slab_size, hash, D.now, D.now, D.tl_val + 1, pf, 0, {0}};
        g_vram_used++;
        vram_bloom_add(base, base + bytes);
        vram_prom_insert(base, base + bytes, slab_off, tomb_slot);
        return e;
    }
    return NULL;
}

static int vram_range_has_dump(u64 base, u64 end) {
    if (d1_split || !g_ndumps || base >= g_dhi || end <= g_dlo) return 0;
    int head = g_dump_head, n = g_ndumps;
    int n1 = head < n ? head : n;
    int stop1 = head - n1;
    for (int k = head - 1; k >= stop1; k--)
        if (base < g_dumps[k].b && g_dumps[k].a < end) return 1;
    int rem = n - n1;
    if (rem > 0) {
        int stop2 = NDUMPS - rem;
        for (int k = NDUMPS - 1; k >= stop2; k--)
            if (base < g_dumps[k].b && g_dumps[k].a < end) return 1;
    }
    return 0;
}

static int vram_eligible(u64 base, u64 bytes, VkBuffer* sb, u64* soff) {
    if (!D.vram_ok || !d1vk_extra2_ok()) return 0;
    if (bytes < VRAM_SPAN_MIN_BYTES || bytes > (16u << 20)) return 0;
    if (base < 0x10000) return 0;
    u64 end = base + bytes;
    if (end < base) return 0;
    if (d1vk_mirrored(base)) return 0;
    if (base < VRAM_CACHE_VA + D.vram_slab_size && VRAM_CACHE_VA < end) return 0;
    if (base < SHADOW_VA + SHADOW_SIZE && SHADOW_VA < end) return 0;
    if (!d1_split && g_nstreams && base < g_shi && end > g_slo) {
        for (int i = 0; i < g_nstreams; i++)
            if (base < g_streams[i].b && g_streams[i].a < end) return 0;
    }
    if (vram_range_has_dump(base, end)) return 0;
    if (D.ndma && dma_dst_overlap(base, bytes)) return 0;
    for (int i = 0; i < D.nwr; i++)
        if (base < D.wr[i].b && D.wr[i].a < end) return 0;
    if (!d1_mem_valid || !d1_mem_valid(base, bytes)) return 0;
    if (d1_vk_guest_buffer(base, bytes, sb, soff) != 0) return 0;
    return 1;
}

static int vram_chunk_eligible(u64 chunk_base, VkBuffer* sb, u64* soff) {
    if (!D.vram_ok || !D.vram_chunk_cap || !d1vk_extra2_ok()) return 0;
    if (chunk_base < VRAM_CHUNK_SIZE) return 0;
    u64 end = chunk_base + VRAM_CHUNK_SIZE;
    if (end < chunk_base) return 0;
    if (d1vk_mirrored(chunk_base)) return 0;
    if (chunk_base < VRAM_CACHE_VA + D.vram_slab_size && VRAM_CACHE_VA < end) return 0;
    if (chunk_base < SHADOW_VA + SHADOW_SIZE && SHADOW_VA < end) return 0;
    if (!d1_split && g_nstreams && chunk_base < g_shi && end > g_slo) {
        for (int i = 0; i < g_nstreams; i++)
            if (chunk_base < g_streams[i].b && g_streams[i].a < end) return 0;
    }
    if (vram_range_has_dump(chunk_base, end)) return 0;
    if (D.ndma && dma_dst_overlap(chunk_base, VRAM_CHUNK_SIZE)) return 0;
    for (int i = 0; i < D.nwr; i++)
        if (chunk_base < D.wr[i].b && D.wr[i].a < end) return 0;
    if (!d1_mem_valid || !d1_mem_valid(chunk_base, VRAM_CHUNK_SIZE)) return 0;
    if (d1_vk_guest_buffer(chunk_base, VRAM_CHUNK_SIZE, sb, soff) != 0) return 0;
    return 1;
}

static int vram_verify_chunk(VramChunk* e) {
    u64 chunk_base = (e->key - 1) << VRAM_CHUNK_SHIFT;
    u64 jitter = ((u64)(uintptr_t)e * 0x9E3779B97F4A7C15ull) >> 36;  // 0..~268 ms stagger
    if (D.now - e->checked < 500000000ull + jitter) return 1;
    if (atomic_load_explicit(&D.vram_rechecks, memory_order_relaxed) >= VRAM_RECHECK_PER_FRAME) return 1;
    atomic_fetch_add_explicit(&D.vram_rechecks, 1, memory_order_relaxed);
    if (!d1_mem_valid || !d1_mem_valid(chunk_base, VRAM_CHUNK_SIZE) ||
        vram_buf_hash((const u8*)(uintptr_t)chunk_base, VRAM_CHUNK_SIZE) != e->hash) {
        vram_chunk_drop(e, 1);
        D.vram_inv_verify++;
        return 0;
    }
    e->checked = D.now;
    return 1;
}

// Promote a verified Region A chunk into D.vram_slab. Caller MUST be outside a render pass
// (!D.rendering && D.recording); never calls end_rendering().
static VramChunk* vram_chunk_promote_now(u64 chunk_id, u64 expected_hash, VramChunkCand* c,
                                         u8 strikes, u64 fid, int reverify, int* drain_pre_bar) {
    if (!D.vram_ok || !D.vram_chunk_cap || !d1vk_extra2_ok() || !D.recording || D.rendering || !chunk_id)
        return NULL;
    u64 key = chunk_id + 1;
    VramChunk* existing = vram_chunk_ht_find(key);
    if (existing) {
        if (c && c->key == key) c->key = 0;
        return existing;
    }
    if (g_vram_frame_promoted + VRAM_CHUNK_SIZE > VRAM_PROMOTE_PER_FRAME) return NULL;
    u64 chunk_base = chunk_id << VRAM_CHUNK_SHIFT;
    VkBuffer sb = VK_NULL_HANDLE; u64 soff = 0;
    if (!vram_chunk_eligible(chunk_base, &sb, &soff)) {
        if (c && c->key == key) {
            u8 s = c->strikes;
            u64 cool = s ? ((u64)VRAM_CHUNK_COOLDOWN << (s - 1)) : (u64)VRAM_CHUNK_COOLDOWN;
            c->cool_until = fid + cool;
            c->seen_frames = 0;
            c->hashed = 0;
        }
        return NULL;
    }
    u64 h = expected_hash;
    if (reverify) {
        u64 cur_h = vram_buf_hash((const u8*)(uintptr_t)chunk_base, VRAM_CHUNK_SIZE);
        if (cur_h != expected_hash) {
            if (c && c->key == key) {
                c->hash = cur_h;
                vram_cool_candidate(c, fid);
            } else {
                vram_chunk_note_cooldown(key, fid, strikes);
            }
            return NULL;
        }
    }
    u64 done = dma_done_tl();
    if (!g_vram_ncfree) vram_chunk_reclaim(done);
    if (!g_vram_ncfree) {
        int victim = -1;
        for (u32 i = 0; i < g_vram_ncactive; i++) {
            VramChunk* ve = &g_vram_cht[g_vram_cactive[i]];
            if (ve->last_tl <= done && D.now - ve->last_used >= 1000000000ull &&
                (victim < 0 || ve->last_used < g_vram_cht[g_vram_cactive[victim]].last_used))
                victim = (int)i;
        }
        if (victim < 0) return NULL;
        vram_chunk_drop(&g_vram_cht[g_vram_cactive[victim]], 0);
        if (!g_vram_ncfree) vram_chunk_reclaim(done);
        if (!g_vram_ncfree) return NULL;
    }
    u16 slot = g_vram_cfree[--g_vram_ncfree];
    VramChunk* e = vram_chunk_ht_insert(key, h, slot);
    if (!e) {
        g_vram_cfree[g_vram_ncfree++] = slot;
        return NULL;
    }
    e->strikes = strikes;
    e->prom_frame = (u32)fid;
    if (!drain_pre_bar || !*drain_pre_bar) {
        if (!D.bar_tail) {
            VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL,
                                  VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT};
            vkCmdPipelineBarrier(D.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                                 VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
            D.n_bar_mem++;
        }
        if (drain_pre_bar) *drain_pre_bar = 1;
    }
    u64 dst_off = (u64)slot << VRAM_CHUNK_SHIFT;
    VkBufferCopy cp = {soff, dst_off, VRAM_CHUNK_SIZE};
    vkCmdCopyBuffer(D.cb, sb, D.vram_slab, 1, &cp);
    if (!drain_pre_bar) {
        D.vram_wr_pend = 1;
        D.bar_tail = 0;
    }
    D.vram_chunk_entries++;
    D.vram_chunk_bytes += VRAM_CHUNK_SIZE;
    D.vram_promotions++;
    g_vram_frame_promoted += VRAM_CHUNK_SIZE;
    if (c && c->key == key) c->key = 0;
    return e;
}

static VramChunk* vram_chunk_lookup_or_promote(u64 chunk_id, int* cooled_out) {
    if (cooled_out) *cooled_out = 0;
    if (!D.vram_ok || !D.vram_chunk_cap || !d1vk_extra2_ok() || !chunk_id) return NULL;
    u64 key = chunk_id + 1;
    VramChunk* hit = vram_chunk_ht_find(key);
    if (hit) {
        if (!vram_verify_chunk(hit)) {
            if (cooled_out) *cooled_out = 1;
            return NULL;
        }
        hit->last_used = D.now;
        hit->last_tl = D.tl_val + 1;
        return hit;
    }
    u64 fid = atomic_load_explicit(&D.frame_id, memory_order_relaxed);
    if (fid != g_vram_budget_fid) {
        g_vram_budget_fid = fid;
        g_vram_frame_promoted = 0;
        g_vram_frame_hash_ops = 0;
        g_vram_chunk_hash_ops = 0;
        g_vram_frame_hash_bytes = 0;
    }
    if (vram_pcool_is_cooled(chunk_id << VRAM_CHUNK_SHIFT, VRAM_CHUNK_SIZE, fid)) {
        if (cooled_out) *cooled_out = 1;
        return NULL;
    }
    u32 set = vram_chunk_cand_set(key);
    VramChunkCand* ways = g_vram_ccand[set];
    VramChunkCand* c = NULL;
    if (ways[0].key == key) c = &ways[0];
    else if (ways[1].key == key) c = &ways[1];
    if (!c) {
        int c0 = ways[0].key && fid < ways[0].cool_until;
        int c1 = ways[1].key && fid < ways[1].cool_until;
        if (c0 && c1) return NULL;
        if (!ways[0].key) c = &ways[0];
        else if (!ways[1].key) c = &ways[1];
        else if (c0) c = &ways[1];
        else if (c1) c = &ways[0];
        else c = (ways[0].last_frame <= ways[1].last_frame) ? &ways[0] : &ways[1];
        *c = (VramChunkCand){key, 0, fid, 0, 1, 0, 0, {0}};
        return NULL;
    }
    if (fid < c->cool_until) {
        c->last_frame = fid;
        if (cooled_out) *cooled_out = 1;
        return NULL;
    }
    if (c->strikes && fid > c->cool_until && fid - c->cool_until > VRAM_SCOOL_DECAY_FRAMES)
        c->strikes = 0;
    if (c->last_frame == fid) return NULL;
    if (g_vram_chunk_hash_ops >= VRAM_CHUNK_HASH_OPS_PER_FRAME ||
        g_vram_frame_hash_bytes >= VRAM_HASH_BYTES_PER_FRAME)
        return NULL;
    c->last_frame = fid;
    u64 chunk_base = chunk_id << VRAM_CHUNK_SHIFT;
    VkBuffer sb = VK_NULL_HANDLE; u64 soff = 0;
    if (!vram_chunk_eligible(chunk_base, &sb, &soff)) {
        u8 s = c->strikes;
        u64 cool = s ? ((u64)VRAM_CHUNK_COOLDOWN << (s - 1)) : (u64)VRAM_CHUNK_COOLDOWN;
        c->cool_until = fid + cool;
        c->seen_frames = 0;
        c->hashed = 0;
        if (cooled_out) *cooled_out = 1;
        return NULL;
    }
    g_vram_chunk_hash_ops++;
    g_vram_frame_hash_bytes += 704;
    u64 h = vram_buf_hash((const u8*)(uintptr_t)chunk_base, VRAM_CHUNK_SIZE);
    if (!c->hashed) {
        c->hash = h;
        c->hashed = 1;
        c->seen_frames = 2;
        return NULL;
    }
    if (h != c->hash) {
        c->hash = h;
        vram_cool_candidate(c, fid);
        if (cooled_out) *cooled_out = 1;
        return NULL;
    }
    if (c->seen_frames < 3) c->seen_frames++;
    if (c->seen_frames < 3) return NULL;
    if (g_vram_frame_promoted + VRAM_CHUNK_SIZE > VRAM_PROMOTE_PER_FRAME) return NULL;
    if (D.rendering || !D.recording) {
        vram_pend_enqueue(chunk_id, VRAM_CHUNK_SIZE, h, 1, c->strikes);
        return NULL;
    }
    return vram_chunk_promote_now(chunk_id, h, c, c->strikes, fid, 0, NULL);
}

static int vram_verify_entry(VramBuf* e) {
    u64 jitter = ((u64)(uintptr_t)e * 0x9E3779B97F4A7C15ull) >> 36;  // 0..~268 ms stagger
    if (D.now - e->checked < 500000000ull + jitter) return 1;
    if (atomic_load_explicit(&D.vram_rechecks, memory_order_relaxed) >= VRAM_RECHECK_PER_FRAME) return 1;
    atomic_fetch_add_explicit(&D.vram_rechecks, 1, memory_order_relaxed);
    if (!d1_mem_valid || !d1_mem_valid(e->base, e->bytes) ||
        vram_buf_hash((const u8*)(uintptr_t)e->base, e->bytes) != e->hash) {
        vram_drop_entry(e, 1);
        D.vram_inv_verify++;
        return 0;
    }
    e->checked = D.now;
    return 1;
}

static int vram_span_evict_lru(u64 done, u64 min_bytes, int allow_young) {
    u32 n = g_vram_nprom;
    if (!n) return 0;
    u32 sample = n < VRAM_EVICT_SAMPLE ? n : VRAM_EVICT_SAMPLE;
    u32 stride = n > VRAM_EVICT_SAMPLE ? (n / VRAM_EVICT_SAMPLE) : 1u;
    u32 start = g_vram_evict_cursor % n;
    g_vram_evict_cursor = (start + 1u) % n;

    int best_old_fit = -1;
    u64 best_old_fit_ts = ~0ull;
    int best_old = -1;
    u64 best_old_ts = ~0ull;
    int best_mid = -1;
    u64 best_mid_ts = ~0ull;

    u32 idx = start;
    for (u32 k = 0; k < sample; k++) {
        VramBuf* e = &g_vram_ht[g_vram_prom[idx].ht_idx];
        if (e->last_tl <= done && D.now >= e->last_used) {
            u64 age = D.now - e->last_used;
            if (age >= 1000000000ull) {
                if (min_bytes && e->slab_size >= min_bytes && e->last_used < best_old_fit_ts) {
                    best_old_fit = (int)idx;
                    best_old_fit_ts = e->last_used;
                }
                if (e->last_used < best_old_ts) {
                    best_old = (int)idx;
                    best_old_ts = e->last_used;
                }
            } else if (allow_young && age >= 250000000ull && e->last_used < best_mid_ts) {
                best_mid = (int)idx;
                best_mid_ts = e->last_used;
            }
        }
        idx += stride;
        if (idx >= n) idx -= n;
    }

    int victim = -1;
    if (best_old_fit >= 0) victim = best_old_fit;
    else if (best_old >= 0) victim = best_old;

    if (victim < 0 && n > VRAM_EVICT_SAMPLE) {
        u32 fb_sample = n < (VRAM_EVICT_SAMPLE * 4u) ? n : (VRAM_EVICT_SAMPLE * 4u);
        u32 fb_stride = n > fb_sample ? (n / fb_sample) : 1u;
        idx = (start + (stride >> 1) + 1u) % n;
        for (u32 k = 0; k < fb_sample; k++) {
            VramBuf* e = &g_vram_ht[g_vram_prom[idx].ht_idx];
            if (e->last_tl <= done && D.now >= e->last_used) {
                u64 age = D.now - e->last_used;
                if (age >= 1000000000ull) {
                    if (min_bytes && e->slab_size >= min_bytes && e->last_used < best_old_fit_ts) {
                        best_old_fit = (int)idx;
                        best_old_fit_ts = e->last_used;
                    }
                    if (e->last_used < best_old_ts) {
                        best_old = (int)idx;
                        best_old_ts = e->last_used;
                    }
                } else if (allow_young && age >= 250000000ull && e->last_used < best_mid_ts) {
                    best_mid = (int)idx;
                    best_mid_ts = e->last_used;
                }
            }
            idx += fb_stride;
            if (idx >= n) idx -= n;
        }
        if (best_old_fit >= 0) victim = best_old_fit;
        else if (best_old >= 0) victim = best_old;
    }

    if (victim < 0 && allow_young && best_mid >= 0) victim = best_mid;
    if (victim < 0) return 0;

    u32 ht_idx = g_vram_prom[victim].ht_idx;
    VramBuf* ve = &g_vram_ht[ht_idx];
    if ((u32)victim + 1u < g_vram_nprom)
        memmove(&g_vram_prom[victim], &g_vram_prom[victim + 1],
                (size_t)(g_vram_nprom - (u32)victim - 1u) * sizeof g_vram_prom[0]);
    g_vram_nprom--;
    vram_prom_recompute_prefix((u32)victim);
    vram_retire_entry(ve, 0, done);
    return 1;
}

// Promote a verified Region B span into D.vram_slab. Caller MUST be outside a render pass
// (!D.rendering && D.recording); never calls end_rendering().
static VramBuf* vram_span_promote_now(u64 base, u64 bytes, u64 expected_hash, VramCand* c,
                                      u8 strikes, u64 fid, int reverify, int* drain_pre_bar) {
    if (!D.vram_ok || !d1vk_extra2_ok() || !D.recording || D.rendering) return NULL;
    VramBuf* existing = vram_ht_find(base, bytes);
    if (existing) {
        if (c && c->base == base && c->bytes == bytes) {
            vram_cwarm_remove(c);
            c->base = 0;
            c->bytes = 0;
        }
        return existing;
    }
    if (g_vram_frame_promoted + bytes > VRAM_PROMOTE_PER_FRAME) return NULL;
    VkBuffer sb = VK_NULL_HANDLE; u64 soff = 0;
    if (!vram_eligible(base, bytes, &sb, &soff)) {
        if (c && c->base == base && c->bytes == bytes) {
            vram_cwarm_remove(c);
            u8 s = c->strikes;
            u64 cool = s ? ((u64)VRAM_SPAN_COOLDOWN << (s - 1)) : (u64)VRAM_SPAN_COOLDOWN;
            c->cool_until = fid + cool;
            c->seen_frames = 0;
            c->hashed = 0;
        }
        return NULL;
    }
    u64 h = expected_hash;
    if (reverify) {
        u64 cur_h = vram_buf_hash((const u8*)(uintptr_t)base, bytes);
        if (cur_h != expected_hash) {
            if (c && c->base == base && c->bytes == bytes) {
                c->hash = cur_h;
                vram_cool_span_cand(c, fid);
            } else {
                vram_span_note_cooldown(base, bytes, fid, strikes);
            }
            return NULL;
        }
    }
    u64 done = dma_done_tl();
    vram_slab_reclaim(done);
    while (g_vram_used >= VRAM_PROM_CAP || g_vram_nprom >= VRAM_PROM_CAP) {
        if (!vram_span_evict_lru(done, 0, 1)) return NULL;
    }
    u64 off = 0, sz = 0;
    u64 need = (bytes + VRAM_ALIGN - 1) & ~(VRAM_ALIGN - 1);
    u32 evicts = 0;
    while (vram_slab_alloc(bytes, &off, &sz) != 0) {
        if (evicts++ >= 64 || !vram_span_evict_lru(done, need, 0)) return NULL;
        vram_slab_reclaim(done);
    }
    VramBuf* e = vram_ht_insert_promoted(base, bytes, off, sz, h);
    if (!e) {
        vram_slab_free_now(off, sz);
        return NULL;
    }
    e->strikes = strikes;
    e->prom_frame = (u32)fid;
    if (!drain_pre_bar || !*drain_pre_bar) {
        if (!D.bar_tail) {
            VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL,
                                  VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT};
            vkCmdPipelineBarrier(D.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                                 VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
            D.n_bar_mem++;
        }
        if (drain_pre_bar) *drain_pre_bar = 1;
    }
    VkBufferCopy cp = {soff, off, bytes};
    vkCmdCopyBuffer(D.cb, sb, D.vram_slab, 1, &cp);
    if (!drain_pre_bar) {
        D.vram_wr_pend = 1;
        D.bar_tail = 0;
    }
    D.vram_entries++;
    D.vram_bytes += sz;
    D.vram_promotions++;
    g_vram_frame_promoted += bytes;
    if (c && c->base == base && c->bytes == bytes) {
        vram_cwarm_remove(c);
        c->base = 0;
        c->bytes = 0;
    }
    return e;
}

static void vram_drain_pending_promotions(void) {
    if (!g_vram_npend || !D.vram_ok || !D.recording || D.rendering || !d1vk_extra2_ok())
        return;
    vram_poll_cpu_invalidations();
    if (!g_vram_npend) return;
    u64 fid = atomic_load_explicit(&D.frame_id, memory_order_relaxed);
    if (fid != g_vram_budget_fid) {
        g_vram_budget_fid = fid;
        g_vram_frame_promoted = 0;
        g_vram_frame_hash_ops = 0;
        g_vram_chunk_hash_ops = 0;
        g_vram_frame_hash_bytes = 0;
    }
    VramPendProm local[VRAM_PEND_PROM_CAP];
    u32 n = g_vram_npend;
    memcpy(local, g_vram_pend, n * sizeof local[0]);
    g_vram_npend = 0;

    int pre_bar = 0;
    int did_copy = 0;
    for (u32 i = 0; i < n; i++) {
        VramPendProm* p = &local[i];
        if (p->is_chunk) {
            if (vram_pcool_is_cooled(p->base << VRAM_CHUNK_SHIFT, VRAM_CHUNK_SIZE, fid))
                continue;
            u64 key = p->base + 1;
            VramChunkCand* ways = g_vram_ccand[vram_chunk_cand_set(key)];
            VramChunkCand* c = (ways[0].key == key) ? &ways[0] : (ways[1].key == key ? &ways[1] : NULL);
            if (c && fid < c->cool_until) continue;
            if (vram_chunk_promote_now(p->base, p->hash, c, p->strikes, fid, 1, &pre_bar))
                did_copy = 1;
        } else {
            if (vram_scool_check(p->base, p->bytes, fid, NULL) ||
                vram_pcool_is_cooled(p->base, p->bytes, fid))
                continue;
            u32 set = vram_cand_set(p->base, p->bytes);
            VramCand* ways = g_vram_cand[set];
            VramCand* c = (ways[0].base == p->base && ways[0].bytes == p->bytes) ? &ways[0]
                        : ((ways[1].base == p->base && ways[1].bytes == p->bytes) ? &ways[1] : NULL);
            if (c && fid < c->cool_until) continue;
            if (vram_span_promote_now(p->base, p->bytes, p->hash, c, p->strikes, fid, 1, &pre_bar))
                did_copy = 1;
        }
    }
    if (did_copy) {
        D.vram_wr_pend = 1;
        D.bar_tail = 0;
    }
}

static VramBuf* vram_cand_touch_or_promote(u64 base, u64 bytes) {
    if (bytes < VRAM_SPAN_MIN_BYTES || bytes > (16u << 20) || base < 0x10000) return NULL;
    u64 fid = atomic_load_explicit(&D.frame_id, memory_order_relaxed);
    if (fid != g_vram_budget_fid) {
        g_vram_budget_fid = fid;
        g_vram_frame_promoted = 0;
        g_vram_frame_hash_ops = 0;
        g_vram_chunk_hash_ops = 0;
        g_vram_frame_hash_bytes = 0;
    }
    u8 prior_strikes = 0;
    if (vram_scool_check(base, bytes, fid, &prior_strikes)) return NULL;
    if (vram_pcool_is_cooled(base, bytes, fid)) return NULL;
    u32 set = vram_cand_set(base, bytes);
    VramCand* ways = g_vram_cand[set];
    u32 way = 0;
    VramCand* c = NULL;
    if (ways[0].base == base && ways[0].bytes == bytes) { c = &ways[0]; way = 0; }
    else if (ways[1].base == base && ways[1].bytes == bytes) { c = &ways[1]; way = 1; }
    if (!c) {
        int c0 = ways[0].base && fid < ways[0].cool_until;
        int c1 = ways[1].base && fid < ways[1].cool_until;
        if (c0 && c1) return NULL;
        if (!ways[0].base) way = 0u;
        else if (!ways[1].base) way = 1u;
        else if (c0) way = 1u;
        else if (c1) way = 0u;
        else way = (ways[0].last_frame <= ways[1].last_frame) ? 0u : 1u;
        c = &ways[way];
        vram_cwarm_remove(c);
        *c = (VramCand){base, bytes, 0, fid, 0, 1, 0, 0, prior_strikes, {0}};
        vram_cwarm_add(c, set, way);
        return NULL;
    }
    if (fid < c->cool_until) {
        c->last_frame = fid;
        return NULL;
    }
    if (prior_strikes > c->strikes) c->strikes = prior_strikes;
    if (c->last_frame == fid) return NULL;
    if (g_vram_frame_hash_ops >= VRAM_HASH_OPS_PER_FRAME ||
        g_vram_frame_hash_bytes >= VRAM_HASH_BYTES_PER_FRAME)
        return NULL;
    c->last_frame = fid;
    VkBuffer sb = VK_NULL_HANDLE; u64 soff = 0;
    if (!vram_eligible(base, bytes, &sb, &soff)) {
        vram_cwarm_remove(c);
        u8 s = c->strikes;
        u64 cool = s ? ((u64)VRAM_SPAN_COOLDOWN << (s - 1)) : (u64)VRAM_SPAN_COOLDOWN;
        c->cool_until = fid + cool;
        c->seen_frames = 0;
        c->hashed = 0;
        return NULL;
    }
    g_vram_frame_hash_ops++;
    g_vram_frame_hash_bytes += bytes <= (16u << 10) ? bytes : 704;
    u64 h = vram_buf_hash((const u8*)(uintptr_t)base, bytes);
    if (!c->hashed) {
        c->hash = h;
        c->hashed = 1;
        c->seen_frames = 2;
        vram_cwarm_add(c, set, way);
        return NULL;
    }
    if (h != c->hash) {
        c->hash = h;
        vram_cool_span_cand(c, fid);
        return NULL;
    }
    if (c->seen_frames < 3) c->seen_frames++;
    if (c->seen_frames < 3) {
        vram_cwarm_add(c, set, way);
        return NULL;
    }
    if (g_vram_frame_promoted + bytes > VRAM_PROMOTE_PER_FRAME) return NULL;
    if (D.rendering || !D.recording) {
        vram_cwarm_add(c, set, way);
        vram_pend_enqueue(base, bytes, h, 0, c->strikes);
        return NULL;
    }
    return vram_span_promote_now(base, bytes, h, c, c->strikes, fid, 0, NULL);
}

static inline VramBuf* vram_lookup_or_promote(u64 base, u64 bytes) {
    if (!D.vram_ok || !d1vk_extra2_ok()) return NULL;
    vram_poll_cpu_invalidations();
    VramBuf* e = vram_ht_find(base, bytes);
    if (e) {
        if (!vram_verify_entry(e)) return NULL;
        e->last_used = D.now;
        e->last_tl = D.tl_val + 1;
        return e;
    }
    return vram_cand_touch_or_promote(base, bytes);
}

static int vram_vb_lookup(u64 base, u64 bytes, u64* out_va) {
    if (!D.vram_ok || !d1vk_extra2_ok() || !bytes) return 0;
    vram_poll_cpu_invalidations();
    if (vram_fits_chunk(base, bytes)) {
        int chunk_cooled = 0;
        VramChunk* c = vram_chunk_lookup_or_promote(base >> VRAM_CHUNK_SHIFT, &chunk_cooled);
        if (c) {
            *out_va = VRAM_CACHE_VA + ((u64)c->slot << VRAM_CHUNK_SHIFT) + (base & VRAM_CHUNK_MASK);
            D.vram_vb_hits++;
            return 1;
        }
        if (!chunk_cooled) {
            if (bytes >= VRAM_SPAN_MIN_BYTES && bytes <= (16u << 20) && vram_bloom_maybe(base, bytes)) {
                VramBuf* e = vram_ht_find(base, bytes);
                if (e && vram_verify_entry(e)) {
                    e->last_used = D.now;
                    e->last_tl = D.tl_val + 1;
                    *out_va = VRAM_CACHE_VA + e->slab_off;
                    D.vram_vb_hits++;
                    return 1;
                }
            }
            D.vram_vb_misses++;
            return 0;
        }
    }
    if (bytes >= VRAM_SPAN_MIN_BYTES && bytes <= (16u << 20)) {
        VramBuf* e = vram_lookup_or_promote(base, bytes);
        if (e) {
            *out_va = VRAM_CACHE_VA + e->slab_off;
            D.vram_vb_hits++;
            return 1;
        }
    }
    D.vram_vb_misses++;
    return 0;
}

static inline void vram_ib_mru_store(u64 base, u64 end, u64 slab_off, u32 ht_idx) {
    u32 slot = g_vram_ib_mru_next++ & 3u;
    g_vram_ib_mru[slot] = (VramIbMru){base, end, slab_off, ht_idx, g_vram_gen};
}

static struct { u64 gen, chunk_id; VramChunk* c; } g_vram_ib_chunk;

static int vram_ib_lookup(u64 index_addr, u64 bytes, VkBuffer* out_buf, u64* out_off) {
    if (!D.vram_ok || !d1vk_extra2_ok() || !bytes) return 0;
    vram_poll_cpu_invalidations();
    u64 end = index_addr + bytes;
    if (end < index_addr) return 0;
    int allow_span_promote = 1;
    if (vram_fits_chunk(index_addr, bytes)) {
        u64 cid = index_addr >> VRAM_CHUNK_SHIFT;
        int chunk_cooled = 0;
        VramChunk* c = NULL;
        if (g_vram_ib_chunk.gen == g_vram_gen && g_vram_ib_chunk.chunk_id == cid && g_vram_ib_chunk.c) {
            VramChunk* hc = g_vram_ib_chunk.c;
            if (vram_verify_chunk(hc)) {
                hc->last_used = D.now;
                hc->last_tl = D.tl_val + 1;
                c = hc;
            } else {
                g_vram_ib_chunk.c = NULL;
                chunk_cooled = 1;
            }
        } else {
            c = vram_chunk_lookup_or_promote(cid, &chunk_cooled);
            if (c) g_vram_ib_chunk = (typeof(g_vram_ib_chunk)){g_vram_gen, cid, c};
        }
        if (c) {
            *out_buf = D.vram_slab;
            *out_off = ((u64)c->slot << VRAM_CHUNK_SHIFT) + (index_addr & VRAM_CHUNK_MASK);
            D.vram_ib_hits++;
            return 1;
        }
        if (!chunk_cooled) {
            if (!vram_bloom_maybe(index_addr, bytes)) {
                D.vram_ib_misses++;
                return 0;
            }
            allow_span_promote = 0;
        }
    }
    u64 gen = g_vram_gen;
    for (int i = 0; i < 4; i++) {
        VramIbMru* m = &g_vram_ib_mru[i];
        if (m->gen == gen && index_addr >= m->base && end <= m->end) {
            VramBuf* e = &g_vram_ht[m->ht_idx];
            if (!vram_verify_entry(e)) break;
            e->last_used = D.now;
            e->last_tl = D.tl_val + 1;
            *out_buf = D.vram_slab;
            *out_off = m->slab_off + (index_addr - m->base);
            D.vram_ib_hits++;
            return 1;
        }
    }
    VramBuf* e = vram_ht_find(index_addr, bytes);
    if (e) {
        if (vram_verify_entry(e)) {
            e->last_used = D.now;
            e->last_tl = D.tl_val + 1;
            vram_ib_mru_store(e->base, e->base + e->bytes, e->slab_off, (u32)(e - g_vram_ht));
            *out_buf = D.vram_slab;
            *out_off = e->slab_off;
            D.vram_ib_hits++;
            return 1;
        }
    }
    if (g_vram_nprom && vram_bloom_maybe(index_addr, bytes)) {
        u32 lo = 0, hi = g_vram_nprom;
        while (lo < hi) {
            u32 mid = (lo + hi) >> 1;
            if (g_vram_prom[mid].base <= index_addr) lo = mid + 1;
            else hi = mid;
        }
        for (int i = (int)lo - 1; i >= 0; i--) {
            if (g_vram_prom[i].prefix_max_end < end) break;
            if (g_vram_prom[i].end >= end) {
                u32 ht_idx = g_vram_prom[i].ht_idx;
                VramBuf* pe = &g_vram_ht[ht_idx];
                if (!vram_verify_entry(pe)) break;
                pe->last_used = D.now;
                pe->last_tl = D.tl_val + 1;
                vram_ib_mru_store(pe->base, pe->base + pe->bytes, pe->slab_off, ht_idx);
                *out_buf = D.vram_slab;
                *out_off = pe->slab_off + (index_addr - pe->base);
                D.vram_ib_hits++;
                return 1;
            }
        }
    }
    if (allow_span_promote && bytes >= VRAM_SPAN_MIN_BYTES && bytes <= (16u << 20)) {
        e = vram_cand_touch_or_promote(index_addr, bytes);
        if (e) {
            vram_ib_mru_store(e->base, e->base + e->bytes, e->slab_off, (u32)(e - g_vram_ht));
            *out_buf = D.vram_slab;
            *out_off = e->slab_off;
            D.vram_ib_hits++;
            return 1;
        }
    }
    D.vram_ib_misses++;
    return 0;
}

static int vram_rewrite_vsharp(u32* v, int known_vsharp) {
    if (!D.vram_ok || !d1vk_extra2_ok()) return 0;
    if ((v[3] >> 30) || v[2] > 0x1000000) return 0;
    if (!known_vsharp && (!(v[3] & 7) || !((v[3] >> 15) & 15))) return 0;
    u64 base = (u64)v[0] | ((u64)(v[1] & 0xffffu) << 32);
    if (base < 0x10000 || (base & 3)) return 0;
    if (base >= VRAM_CACHE_VA && base < SHADOW_VA + SHADOW_SIZE) return 0;
    if (d1vk_mirrored(base)) return 0;
    u32 stride = (v[1] >> 16) & 0x3fff;
    u64 bytes = (u64)v[2] * (stride ? stride : 1);
    if (bytes < VRAM_SPAN_MIN_BYTES || bytes > (16u << 20)) return 0;
    u64 vva = 0;
    if (!vram_vb_lookup(base, bytes, &vva)) return 0;
    v[0] = (u32)vva;
    v[1] = (v[1] & 0xffff0000u) | (u32)((vva >> 32) & 0xffffu);
    return 1;
}

static void vram_rewrite_user_vsharps(u32* u) {
    if (!D.vram_ok) return;
    for (int i = 0; i + 3 < 16; i++)
        if (vram_rewrite_vsharp(&u[i], 0)) i += 3;
}

static u64 split_vram_restore_guest(const u32* v) {
    u64 va = (u64)v[0] | ((u64)(v[1] & 0xffffu) << 32);
    if (va < VRAM_CACHE_VA || va >= VRAM_CACHE_VA + D.vram_slab_size) return 0;
    u64 so = va - VRAM_CACHE_VA;
    u64 chunk_bytes = (u64)D.vram_chunk_cap * VRAM_CHUNK_SIZE;
    if (so < chunk_bytes) {
        u32 slot = (u32)(so >> VRAM_CHUNK_SHIFT);
        return (slot < VRAM_CHUNK_MAX_SLOTS && g_vram_slot_guest[slot])
            ? g_vram_slot_guest[slot] + (so & VRAM_CHUNK_MASK) : 0;
    }
    for (u32 i = 0; i < g_vram_nprom; i++) {
        const VramProm* p = &g_vram_prom[i];
        u64 len = p->end - p->base;
        if (so >= p->slab_off && so < p->slab_off + len)
            return p->base + (so - p->slab_off);
    }
    for (u32 k = 0; k < 256; k++) {
        u32 idx = (g_vram_dropped_head - 1u - k) & 255u;
        if (g_vram_dropped_spans[idx].bytes &&
            so >= g_vram_dropped_spans[idx].slab_off &&
            so < g_vram_dropped_spans[idx].slab_off + g_vram_dropped_spans[idx].bytes)
            return g_vram_dropped_spans[idx].base + (so - g_vram_dropped_spans[idx].slab_off);
    }
    return 0;
}

// Recorder-side static V# resolution for reader-built flat blocks in split mode.
static u64 split_resolve_flat(const ShaderEnt* e, u64 ga) {
    if (!D.vram_ok || !ga || !e || !e->nvsh) return ga;
    u32 off = (u32)(ga - SHADOW_VA);
    u32 bytes = e->flat_dwords * 4u;
    u32 need = (bytes + 63u) & ~63u;
    if (off >= D.sh_res_hi) {
        if (__builtin_expect(off >= D.sh_from, 1)) {
            u32* sh_blk = (u32*)(D.sh_map + off);
            for (int i = 0; i < e->nvsh; i++) vram_rewrite_vsharp(sh_blk + e->vsh[i], 1);
            if (off + need > D.sh_res_hi && off / SLOT_SHADOW == D.sh_from / SLOT_SHADOW)
                D.sh_res_hi = off + need;
            return ga;
        }
        if ((u64)D.sh_rec_off + need <= D.sh_rec_end) {
            u32* dst = (u32*)(D.sh_map + D.sh_rec_off);
            memcpy(dst, D.sh_map + off, bytes);
            for (int i = 0; i < e->nvsh; i++) vram_rewrite_vsharp(dst + e->vsh[i], 1);
            u64 new_ga = SHADOW_VA + D.sh_rec_off;
            D.sh_rec_off += need;
            return new_ga;
        }
        return ga;
    }
    // Reused flat block within the same batch with no intervening VRAM invalidation.
    if (__builtin_expect(off >= D.sh_from && off >= D.sh_vram_inv_hi, 1)) return ga;
    // Cross-batch reuse or post-invalidation reuse: copy into recorder tail space and re-resolve.
    if ((u64)D.sh_rec_off + need > D.sh_rec_end) return ga;
    u32* dst = (u32*)(D.sh_map + D.sh_rec_off);
    memcpy(dst, D.sh_map + off, bytes);
    for (int i = 0; i < e->nvsh; i++) {
        u32* v = dst + e->vsh[i];
        u64 guest = split_vram_restore_guest(v);
        if (guest) {
            v[0] = (u32)guest;
            v[1] = (v[1] & 0xffff0000u) | (u32)((guest >> 32) & 0xffffu);
        }
        vram_rewrite_vsharp(v, 1);
    }
    u64 new_ga = SHADOW_VA + D.sh_rec_off;
    D.sh_rec_off += need;
    return new_ga;
}

static void vram_cache_init(void) {
    const char* nv = getenv("D1_NO_VRAM_CACHE");
    if (nv && *nv && strcmp(nv, "0")) {
        d1_log("[draw] D1_NO_VRAM_CACHE: static VB/IB VRAM cache disabled");
        return;
    }
    const char* vc = getenv("D1_VRAM_CACHE");
    if (vc && !strcmp(vc, "0")) {
        d1_log("[draw] D1_VRAM_CACHE=0: static VB/IB VRAM cache disabled");
        return;
    }
    if (!vc && d1vk_geo_active()) {
        d1_log("[draw] static VB/IB VRAM cache: off (vk.c geometry cache is active; D1_VRAM_CACHE=<MB> to override)");
        return;
    }
    if (!D.tl) {
        d1_log("[draw] static VB/IB VRAM cache: off (no timeline semaphores)");
        return;
    }
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(d1vk_physical(), &mp);
    u64 vram_total = 0;
    for (u32 i = 0; i < mp.memoryHeapCount; i++)
        if ((mp.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) && mp.memoryHeaps[i].size > vram_total)
            vram_total = mp.memoryHeaps[i].size;
    u64 mir_sz = d1vk_mirror_size();
    u64 vram_avail = vram_total > mir_sz ? vram_total - mir_sz : 0;
    u64 slab_sz = 0;
    if (vc && *vc) {
        u64 mb = strtoull(vc, NULL, 10);
        slab_sz = mb << 20;
    } else if (D.mem_budget_ok > 0) {
        u64 room = vram_room();
        if (room > mir_sz) room -= mir_sz;
        else room = 0;
        if (room >= (3072ull << 20)) slab_sz = (room / 4) & ~((128ull << 20) - 1);
        else if (room >= (2048ull << 20)) slab_sz = 512ull << 20;
        else if (room >= (1024ull << 20)) slab_sz = 256ull << 20;
        else if (room >= (512ull << 20)) slab_sz = 128ull << 20;
        else slab_sz = 0;
    } else if (vram_avail >= (8ull << 30)) {
        slab_sz = 768ull << 20;
    } else if (vram_avail >= (6ull << 30)) {
        slab_sz = 512ull << 20;
    } else if (vram_avail >= (4ull << 30)) {
        slab_sz = 256ull << 20;
    } else if (vram_avail >= (2ull << 30)) {
        slab_sz = 128ull << 20;
    }
    if (slab_sz > VRAM_CACHE_MAX_SIZE) slab_sz = VRAM_CACHE_MAX_SIZE;
    slab_sz &= ~VRAM_CHUNK_MASK;
    while (slab_sz >= (16u << 20)) {
        VkBufferCreateInfo vbi = {
            VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, slab_sz,
            VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VK_SHARING_MODE_EXCLUSIVE};
        VkMemoryRequirements vmr;
        VkMemoryAllocateFlagsInfo vaf = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, NULL,
                                         VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, 0};
        if (vkCreateBuffer(D.dev, &vbi, NULL, &D.vram_slab) == VK_SUCCESS) {
            vkGetBufferMemoryRequirements(D.dev, D.vram_slab, &vmr);
            u32 vmt = d1vk_find_mem(vmr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            VkMemoryAllocateInfo vai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &vaf, vmr.size, vmt};
            if (vmt != ~0u && vkAllocateMemory(D.dev, &vai, NULL, &D.vram_mem) == VK_SUCCESS &&
                vkBindBufferMemory(D.dev, D.vram_slab, D.vram_mem, 0) == VK_SUCCESS) {
                VkBufferDeviceAddressInfo da = {VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, NULL, D.vram_slab};
                D.vram_dev = vkGetBufferDeviceAddress(D.dev, &da);
                D.vram_slab_size = slab_sz;
                d1vk_set_extra_map2(VRAM_CACHE_VA, slab_sz, D.vram_dev);
                if (d1vk_extra2_ok()) {
                    u64 chunk_bytes = (slab_sz / 4) & ~VRAM_CHUNK_MASK;
                    u32 chunk_cap = (u32)(chunk_bytes >> VRAM_CHUNK_SHIFT);
                    if (chunk_cap > VRAM_CHUNK_MAX_SLOTS) {
                        chunk_cap = VRAM_CHUNK_MAX_SLOTS;
                        chunk_bytes = (u64)chunk_cap << VRAM_CHUNK_SHIFT;
                    }
                    u64 span_off = chunk_bytes;
                    u64 span_bytes = slab_sz - chunk_bytes;
                    int span_ok = 1;
                    if (span_bytes >= VRAM_ALIGN) {
                        g_vram_free = malloc(sizeof *g_vram_free);
                        if (g_vram_free) *g_vram_free = (VramSpan){span_off, span_bytes, NULL};
                        else span_ok = 0;
                    }
                    if (span_ok) {
                        D.vram_chunk_cap = chunk_cap;
                        g_vram_ncfree = chunk_cap;
                        for (u32 i = 0; i < chunk_cap; i++)
                            g_vram_cfree[i] = (u16)(chunk_cap - 1 - i);
                        __atomic_store_n(&D.vram_ok, 1, __ATOMIC_RELEASE);
                        d1_log("[draw] static VB/IB VRAM cache: %llu MB DEVICE_LOCAL at 0x%llx (%u x %llu KiB chunks = %llu MB + %llu MB spans)",
                               (unsigned long long)(slab_sz >> 20), (unsigned long long)VRAM_CACHE_VA, chunk_cap,
                               (unsigned long long)(VRAM_CHUNK_SIZE >> 10), (unsigned long long)(chunk_bytes >> 20),
                               (unsigned long long)(span_bytes >> 20));
                    }
                }
            }
            if (!D.vram_ok) {
                if (D.vram_dev) {
                    d1vk_set_extra_map2(0, 0, 0);
                    D.vram_dev = D.vram_slab_size = 0;
                }
                vkDestroyBuffer(D.dev, D.vram_slab, NULL);
                D.vram_slab = VK_NULL_HANDLE;
                if (D.vram_mem) { vkFreeMemory(D.dev, D.vram_mem, NULL); D.vram_mem = VK_NULL_HANDLE; }
            }
        }
        if (D.vram_ok) break;
        slab_sz = (slab_sz / 2) & ~VRAM_CHUNK_MASK;
    }
    if (!D.vram_ok)
        d1_log("[draw] static VB/IB VRAM cache: off (unavailable on this GPU)");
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
        if (vkCreateImage(D.dev, &ii, NULL, &tg->s8_img)) { tg->s8_img = VK_NULL_HANDLE; return VK_NULL_HANDLE; }
        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(D.dev, tg->s8_img, &mr);
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
        if (vkAllocateMemory(D.dev, &ai, NULL, &tg->s8_mem)) { vkDestroyImage(D.dev, tg->s8_img, NULL); tg->s8_img = VK_NULL_HANDLE; return VK_NULL_HANDLE; }
        vkBindImageMemory(D.dev, tg->s8_img, tg->s8_mem, 0);
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, tg->s8_img, VK_IMAGE_VIEW_TYPE_2D, VK_FORMAT_R8_UINT, {0},
                                    {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        vkCreateImageView(D.dev, &vi, NULL, &tg->s8_view);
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
        end_rendering();  // copies can't happen inside a render pass; the draw starts a new one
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
    VkImage img = base == tg->view ? tg->img : base == tg->sub_view ? tg->sub_img : VK_NULL_HANDLE;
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

static VkImageView texture_view(const GcnResource* r, const u32 t[8]) {
    if (g_cap_on) note_texture(r->type, t);
    u32 type = r->type;
    int ph = type == 8 ? 0 : type == 10 ? 2 : type == 11 ? 3 : type == 12 ? 4 : type == 13 ? 5 : 1;
    if (ph == 1) {
        u64 base = ((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8;
        Target* tg = find_target(base);
        if (tg && !tg->fresh) sample_sync(tg);
        if (tg && !tg->fresh) return target_swizzled(tg, target_region_view(tg, (t[2] & 0x3fff) + 1, ((t[2] >> 14) & 0x3fff) + 1), t[3]);
    }
    if (ph == 0 || ph == 4) {  // 1D (array) over a render target's memory
        u64 base = ((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8;
        Target* tg = find_target(base);
        if (tg && !tg->fresh) {
            VkImageView v = target_row_view(tg, t, ph == 4);
            if (v) return v;
        }
    }
    if (ph == 2) {
        u64 base = ((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8;
        Target* tg = find_target(base);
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
    if (on < 0) on = d1_render_height() > 1080 && !getenv("D1_NO_DEPTH_GROW");
    return on;
}
static void ensure_pass(Target* const* col, const u32* slice, Target* dep) {
    if (D.rendering && !memcmp(D.pass_color, col, sizeof D.pass_color) && !memcmp(D.pass_slice, slice, sizeof D.pass_slice) && D.pass_depth == dep &&
        !(!lazy_barrier() && D.pass_pend && D.bar_sync != g_sync)) return;  // the game flushed: what earlier passes drew must be visible now
    end_pass();
    vram_drain_pending_promotions();
    if (D.vram_wr_pend) {
        VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL,
                              VK_ACCESS_TRANSFER_WRITE_BIT,
                              VK_ACCESS_INDEX_READ_BIT | VK_ACCESS_SHADER_READ_BIT};
        vkCmdPipelineBarrier(D.cb, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT |
                                 VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 1, &mb, 0, NULL, 0, NULL);
        D.n_bar_mem++;
        D.vram_wr_pend = 0;
        D.bar_tail = 0;
    }
    if (dep && res_raised()) {
        // With a raised render resolution, a depth buffer the game still sizes for 1080p would cut
        // every pass it is in down to its size: make our image of it as large as the colour
        u32 cw = 0, ch = 0;
        for (int i = 0; i < 8; i++) if (col[i]) { if (col[i]->w > cw) cw = col[i]->w; if (col[i]->h > ch) ch = col[i]->h; }
        if ((cw > dep->w || ch > dep->h) && cw >= 1024) {
            grow_extent(dep, cw > dep->w ? cw : dep->w, ch > dep->h ? ch : dep->h);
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
    if (dep) {
        da.imageView = dep->aview ? dep->aview : dep->view;
        da.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        da.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        if (dep->w < rw) rw = dep->w;
        if (dep->h < rh) rh = dep->h;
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
    VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, NULL, 0, {{0, 0}, {rw, rh}}, 1, 0, nca, ca, dep ? &da : NULL, dep && dep->aview ? &da : NULL};
    if (g_gp.mode) {
        GpKey q = {.w = rw, .h = rh, .ncol = (int)nca, .dfmt = dep ? dep->fmt : 0};
        for (u32 i = nca; i-- > 0;) if (col[i]) { q.id[0] = col[i]->addr; q.fmt = col[i]->fmt; }
        q.id[1] = dep ? dep->addr : 0; q.id[2] = nca;
        g_gp_pass = gp_key(&q);
        gp_mark(g_gp_pass);
        gp_stats_begin(g_gp_pass);
    }
    vkCmdBeginRendering(D.cb, &ri);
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
static struct { const ShaderEnt* e; u64 batch, ga, dgen, vgen; u32* raw; u32 cap; } g_fc[4096];
static u32 g_flat_tmp[4096];
// the dynamic state last set in the command buffer being recorded (GPU thread only)
typedef struct {
    VkViewport vp;
    VkRect2D sc;
    u32 cull, front, topo, restart, dte, dwe, dcop, dbt, sten;
    float dlo, dhi, bias[3], blend_const[4];
    u32 sop[2][4], cmask[2], wmask[2], ref[2];
} DynState;
static DynState g_dyn;
static int g_dyn_ok;
static u64 g_dyn_sets, g_dyn_skips;
static void dyn_apply(const DynState* n) {
    DynState* o = &g_dyn;
    int all = !g_dyn_ok;
    u64 before = g_dyn_sets;
#define CH(f) (all || memcmp(&o->f, &n->f, sizeof n->f))
    if (CH(vp)) { vkCmdSetViewport(D.cb, 0, 1, &n->vp); g_dyn_sets++; }
    if (CH(sc)) { vkCmdSetScissor(D.cb, 0, 1, &n->sc); g_dyn_sets++; }
    if (CH(cull)) { vkCmdSetCullMode(D.cb, n->cull); g_dyn_sets++; }
    if (CH(front)) { vkCmdSetFrontFace(D.cb, (VkFrontFace)n->front); g_dyn_sets++; }
    if (CH(topo)) { vkCmdSetPrimitiveTopology(D.cb, (VkPrimitiveTopology)n->topo); g_dyn_sets++; }
    if (CH(restart)) { vkCmdSetPrimitiveRestartEnable(D.cb, n->restart); g_dyn_sets++; }
    if (CH(dte)) { vkCmdSetDepthTestEnable(D.cb, n->dte); g_dyn_sets++; }
    if (CH(dwe)) { vkCmdSetDepthWriteEnable(D.cb, n->dwe); g_dyn_sets++; }
    if (CH(dcop)) { vkCmdSetDepthCompareOp(D.cb, (VkCompareOp)n->dcop); g_dyn_sets++; }
    if (d1vk_depth_bounds()) {
        if (CH(dbt)) { vkCmdSetDepthBoundsTestEnable(D.cb, n->dbt); g_dyn_sets++; }
        if (n->dbt && (all || o->dlo != n->dlo || o->dhi != n->dhi || !o->dbt)) { vkCmdSetDepthBounds(D.cb, n->dlo, n->dhi); g_dyn_sets++; }
    }
    if (CH(bias)) { vkCmdSetDepthBias(D.cb, n->bias[0], n->bias[1], n->bias[2]); g_dyn_sets++; }
    if (CH(blend_const)) { vkCmdSetBlendConstants(D.cb, n->blend_const); g_dyn_sets++; }
    if (CH(sten)) { vkCmdSetStencilTestEnable(D.cb, n->sten); g_dyn_sets++; }
    for (int f = 0; f < 2; f++) {
        VkStencilFaceFlags face = f ? VK_STENCIL_FACE_BACK_BIT : VK_STENCIL_FACE_FRONT_BIT;
        if (CH(sop[f])) { vkCmdSetStencilOp(D.cb, face, n->sop[f][0], n->sop[f][1], n->sop[f][2], (VkCompareOp)n->sop[f][3]); g_dyn_sets++; }
        if (CH(cmask[f])) { vkCmdSetStencilCompareMask(D.cb, face, n->cmask[f]); g_dyn_sets++; }
        if (CH(wmask[f])) { vkCmdSetStencilWriteMask(D.cb, face, n->wmask[f]); g_dyn_sets++; }
        if (CH(ref[f])) { vkCmdSetStencilReference(D.cb, face, n->ref[f]); g_dyn_sets++; }
    }
#undef CH
    // depth bounds keep their old values while the test is off: remember the ones last set
    float dlo = o->dlo, dhi = o->dhi;
    *o = *n;
    if (!n->dbt && !all) { o->dlo = dlo; o->dhi = dhi; }
    g_dyn_ok = 1;
    if (g_dyn_sets == before) g_dyn_skips++;
}

static u64 flat_fill(const ShaderEnt* e, const u32* user) {
    if (!e || !e->nflat || !D.sh_ok) return 0;
    u32 need = (e->flat_dwords * 4 + 63) & ~63u;
    if (e->flat_dwords > 4096) return 0;
    u32* blk = g_flat_tmp;  // the values are read here first
    // Entries often reach different parts of the same table through the same pointers: the
    // pointers followed are remembered for the rest of this block (same memory, same moment).
    struct { const GcnFlat* f; u64 p; int ok; } chase[8];
    int nchase = 0;
    for (int i = 0; i < e->nflat; i++) {
        const GcnFlat* f = &e->flat[i];
        u32* out = blk + f->at;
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
        u64 a = p + f->ref.offs[f->ref.nlevels - 1];
        if (ok && d1_mem_valid(a, f->dwords * 4ull)) table_read(a, out, f->dwords * 4ull);
        else memset(out, 0, f->dwords * 4u);  // the GPU would have read the zero page
    }
    u32 h = (u32)(((uintptr_t)e * 0x9E3779B97F4A7C15ull) >> 52);
    if (d1_split) for (int i = 0; i < e->nvsh; i++) msg_buf(blk + e->vsh[i], BUF_WB);
    else {
        if (g_nwb) for (int i = 0; i < e->nvsh; i++) wb_read_vsharp(blk + e->vsh[i]);
        for (int i = 0; i < e->nvsh; i++) geo_vsharp(blk + e->vsh[i]);
    }
    if (g_fc[h].e == e && g_fc[h].batch == P.batch && g_fc[h].raw && (!g_fc[h].dgen || g_fc[h].dgen == g_dump_gen) &&
        (!g_fc[h].vgen || g_fc[h].vgen == g_vram_gen) && !memcmp(g_fc[h].raw, blk, e->flat_dwords * 4u)) {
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
    g_fc[h].vgen = 0;
    if (g_nstreams || g_ndumps) {
        u64 before = P.dump_snaps;
        for (int i = 0; i < e->nvsh; i++) snap_vsharp(blk + e->vsh[i]);
        if (P.dump_snaps != before) g_fc[h].dgen = g_dump_gen;
    }
    if (!d1_split && D.vram_ok) {
        int any_vram = 0;
        for (int i = 0; i < e->nvsh; i++) any_vram |= vram_rewrite_vsharp(blk + e->vsh[i], 1);
        if (any_vram) g_fc[h].vgen = g_vram_gen;
    }
    memcpy(D.sh_map + at, blk, e->flat_dwords * 4u);
    P.flat_fills++;
    P.flat_dwords_total += e->flat_dwords;
    return ga;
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
    g_nbuf = 0;
    for (int i = 0; i < 16; i += 4) { msg_buf(&h->user[0][i], 0); msg_buf(&h->user[1][i], 0); }
    snap_user_vsharps(h->user[0]); snap_user_vsharps(h->user[1]);
    redirect_user_dumps(h->user[0]); redirect_user_dumps(h->user[1]);
    h->flat[0] = flat_fill(vs, h->raw[0]);
    h->flat[1] = flat_fill(ps, h->raw[1]);
    h->nbuf = g_nbuf;
    h->sh_to = P.off;
    return (u32)(sizeof *h + h->buf_at * 4 + g_nbuf * sizeof(DrawBuf));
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

// Records a draw. m: it came through the queue; else the registers sh and uc and the images img are read here.
static void draw_execute_inner(const u32* ctx, const u32* sh, const u32* uc, ShaderEnt* vs, ShaderEnt* ps, const DrawInfo* di, const DrawImages* img, const DrawMsg* m) {
    if (!D.ok) return;
    pthread_mutex_lock(&D.m);
    __atomic_store_n(&g_holder, thread_id(), __ATOMIC_RELAXED);
    D.tex_short = 0;
    u64 t_res = 0, t_emit = 0;
    vram_poll_cpu_invalidations();
    D.draws++;
    D.now = now_ns();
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
    Target* dep = NULL;
    u32 zinfo = ctx[0x010], dctl = ctx[0x200];
    if ((zinfo & 3) && ctx[0x012]) {
        u32 dsz = ctx[0x016];
        u32 w = ((dsz & 0x7ff) + 1) * 8, h = (((dsz >> 11) & 0x7ff) + 1) * 8;
        dep = get_target((u64)ctx[0x012] << 8, w, h, D.dfmt ? D.dfmt : VK_FORMAT_D32_SFLOAT, 1, 1, scr_w, scr_h);
        note_depth_surface(ctx[0x012]);
        if (zinfo >> 29 & 1) note_depth_surface(ctx[0x005]);  // TILE_SURFACE_ENABLE: DB_HTILE_DATA_BASE
        if (dep && ctx[0x015]) dep->saddr = (u64)ctx[0x015] << 8;  // DB_STENCIL_WRITE_BASE
    }
    int any_color = 0;
    for (int i = 0; i < 8; i++) any_color |= col[i] != NULL;
    if (!any_color && !dep) { skip("no render target"); goto out; }
    // Depth only, and a pixel shader that neither discards nor writes depth: nothing it does is kept (the translated
    // shaders never write memory). Without it the pass is the rasteriser's alone.
    static int keep_ps = -1;
    if (keep_ps < 0) { const char* e = getenv("D1_DROP_IDLE_PS"); keep_ps = e && !strcmp(e, "0"); }
    if (!keep_ps && !any_color && ps && ps->status == ST_OK && !ps->kills && !ps->writes_depth) ps = NULL;

    ensure_pass(col, slice, dep);

    // depth / stencil clear through DB_RENDER_CONTROL: clear instead of drawing
    // A stencil clear honours DB_STENCILREFMASK's write mask: with a partial mask (the character
    // screen clears only bit 4, keeping the "lit" bit 5) it becomes a draw that replaces the
    // masked bits, since vkCmdClearAttachments can't mask.
    int sclear = 0;
    if (dep && (ctx[0x000] & 2) && dep->aview && ((ctx[0x10C] >> 16) & 0xff) != 0xff && !any_color) sclear = 1;
    if (dep && (ctx[0x000] & 3)) {
        VkImageAspectFlags asp = ((ctx[0x000] & 1) ? VK_IMAGE_ASPECT_DEPTH_BIT : 0) | ((ctx[0x000] & 2) && dep->aview && !sclear ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
        if (sclear && !((ctx[0x10C] >> 16) & 0xff)) sclear = 0;  // nothing to write
        if (asp) {
            VkClearAttachment cl = {asp, 0, {.depthStencil = {f32(ctx[0x00B]), ctx[0x00A] & 0xff}}};
            // only inside the scissors (screen, window, generic), as the clearing draw would
            s32 x0 = 0, y0 = 0, x1 = (s32)D.pass_extent.width, y1 = (s32)D.pass_extent.height;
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
            if (x0 || y0 || x1 != (s32)D.pass_extent.width || y1 != (s32)D.pass_extent.height) D.partial_clears++;
            VkClearRect cr = {{{x0, y0}, {(u32)(x1 - x0), (u32)(y1 - y0)}}, 0, 1};
            if (cr.rect.extent.width && cr.rect.extent.height) vkCmdClearAttachments(D.cb, 1, &cl, 1, &cr);
            dep->gen++;
            dep->wstamp = ++D.wctr;
        }
        if (!sclear) goto out;
    }

    // pipeline
    t_res = d1_prof_now();
    u32 prim = m ? m->prim : uc[0x242];
    u32 topo_class = prim == 1 ? 0 : (prim == 2 || prim == 3) ? 1 : 2;
    VkPrimitiveTopology topo;
    switch (prim) {
    case 1: topo = VK_PRIMITIVE_TOPOLOGY_POINT_LIST; break;
    case 2: topo = VK_PRIMITIVE_TOPOLOGY_LINE_LIST; break;
    case 3: topo = VK_PRIMITIVE_TOPOLOGY_LINE_STRIP; break;
    case 4: case 17: case 19: topo = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST; break;
    case 5: topo = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN; break;
    case 6: topo = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP; break;
    default: skip("primitive type"); goto out;
    }
    // a translation shared with the same code at another address uses that one's module
    ShaderEnt* vm = vs->canon ? vs->canon : vs;
    ShaderEnt* pm = ps && ps->canon ? ps->canon : ps;
    if (!vm->module) vm->module = make_module(vm->spirv, vm->spirv_words);
    if (pm && !pm->module) pm->module = make_module(pm->spirv, pm->spirv_words);
    if (!vm->module || (pm && !pm->module)) { skip("shader module"); goto out; }
    PipeKey k;
    memset(&k, 0, sizeof k);
    k.vs = vm->module;
    k.ps = pm ? pm->module : NULL;
    if (prim == 17) {
        k.gs = get_rect_gs(vs->outputs);
        if (!k.gs) { skip("rect list"); goto out; }
    }
    memcpy(k.color, cfmt, sizeof cfmt);
    k.depth = dep ? dep->fmt : VK_FORMAT_UNDEFINED;
    for (int i = 0; i < 8; i++) k.blend[i] = col[i] ? ctx[0x1E0 + i] : 0;
    k.target_mask = tmask;
    k.color_control = ctx[0x202] & 0x70;
    if (pm && d1vk_dual_src_blend() && gcn_blend_second(ctx, ps->outputs)) k.color_control |= PIPE_DUAL_SRC;  // as render.c translated it
    k.topo_class = topo_class;
    VkPipeline pipe = get_pipeline(&k);
    if (!pipe && g_pipe_pending) { D.pipe_skips++; D.skipped--; skip("pipeline still being built"); goto out; }
    if (!pipe) { skip("pipeline"); goto out; }

    // descriptors: the images and samplers first, then a set for them. A draw that binds the same
    // ones as the draw before (common: many draws per material) reuses that draw's set.
    VkDescriptorSet set = VK_NULL_HANDLE;
    VkDescriptorImageInfo ii[BIND_COUNT];
    u32 bind[BIND_COUNT];
    VkDescriptorType dtype[BIND_COUNT];
    int nw = 0;
    ShaderEnt* stages[2] = {vs, ps};
    const u32* users[2] = {m ? m->raw[0] : &sh[0x4C], m ? m->raw[1] : &sh[0x0C]};
    const u32* in = m ? m->data : NULL;
    for (int s = 0; s < 2; s++) {
        ShaderEnt* e = stages[s];
        if (!e) continue;
        DescCtx dc = {users[s]};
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
            ii[nw] = (VkDescriptorImageInfo){get_sampler(sv), VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
            bind[nw] = (u32)e->samplers[i].binding;
            dtype[nw] = VK_DESCRIPTOR_TYPE_SAMPLER;
            nw++;
        }
    }
    if (!D.recording) { skip("batch ended while binding textures"); goto out; }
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
    u32 count = di->count;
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
            } else if (!(m ? m->stream_index : in_stream(di->index_addr))) {
                if (D.vram_ok && vram_ib_lookup(di->index_addr, ilen, &ibuf, &ioff)) {
                    // bound from DEVICE_LOCAL VRAM slab
                } else if (!d1vk_geo_index_again(di->index_addr, ilen, &ibuf, &ioff)) {
                    d1vk_geo_index(di->index_addr, ilen, &ibuf, &ioff);  // the GPU memory copy, when there is one
                }
            }
        }
    }
    // Strips (and fans) restart at a marker index when VGT_MULTI_PRIM_IB_RESET_EN is set; the game
    // uses 0xFFFF. Vulkan's marker is always all ones, so any other marker is rewritten.
    int restart = indexed && prim != 19 && (prim == 3 || prim == 5 || prim == 6) && (ctx[0x2A5] & 1);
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
    if ((t_emit = d1_prof_now())) D.res_ns += t_emit - t_res;
    ensure_pass(col, slice, dep);  // again: copying a texture region above may have ended it

    // fixed-function state
    if (pipe != g_bound.pipe || !bind_cache()) { vkCmdBindPipeline(D.cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe); g_bound.pipe = pipe; }
    else g_binds_skipped++;
    if (set != g_bound.set || !bind_cache()) {
        vkCmdBindDescriptorSets(D.cb, VK_PIPELINE_BIND_POINT_GRAPHICS, D.pl, 0, 1, &set, 0, NULL);
        g_bound.set = set;
    } else g_binds_skipped++;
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
            if (D.vram_ok && !split_check()) {
                vram_rewrite_user_vsharps(uv); vram_rewrite_user_vsharps(up);
                fv = split_resolve_flat(vs, fv);
                fp = split_resolve_flat(ps, fp);
            }
        } else {
            memcpy(uv, users[0], 64); memcpy(up, users[1], 64);
            for (int i = 0; i < 16; i += 4) { geo_vsharp(&uv[i]); geo_vsharp(&up[i]); }
            if (D.sh_ok) { snap_user_vsharps(uv); snap_user_vsharps(up); }
            if (D.sh_ok) { redirect_user_dumps(uv); redirect_user_dumps(up); }
            if (D.vram_ok) { vram_rewrite_user_vsharps(uv); vram_rewrite_user_vsharps(up); }
            fv = flat_fill(vs, users[0]); fp = flat_fill(ps, users[1]);
        }
        memcpy(push + GCN_PUSH_VS_USER, uv, 64);
        memcpy(push + GCN_PUSH_PS_USER, up, 64);
        if (g_wb_hit) { D.wb_early++; writeback_flush(); ensure_pass(col, slice, dep); }  // through a descriptor table: known only now
        if ((vs && vs->unflat) || (ps && ps->unflat)) g_unflat_draws++;
        fv = fv ? D.sh_dev + (fv - SHADOW_VA) : d1vk_zero_page();  // no block: zeros
        fp = fp ? D.sh_dev + (fp - SHADOW_VA) : d1vk_zero_page();
        memcpy(push + GCN_PUSH_VS_FLAT, &fv, 8);
        memcpy(push + GCN_PUSH_PS_FLAT, &fp, 8);
    }
    vkCmdPushConstants(D.cb, D.pl, VK_SHADER_STAGE_ALL_GRAPHICS, 0, GCN_PUSH_SIZE, push);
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
    {
        // The fixed-function state, worked out in full and then set only where it differs from
        // what this command buffer last had (most draws repeat the draw before; each set costs a
        // driver call and marks the driver's state dirty).
        DynState n;
        memset(&n, 0, sizeof n);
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
        dyn_apply(&n);
    }

    u32 inst = di->instances ? di->instances : 1;
    if ((u64)count * inst > (64ull << 20)) {  // garbage counts would keep the GPU busy until the driver resets it
        static int warned;
        if (warned++ < 8) d1_log("[draw] skipped a draw of %u vertices x %u instances (looks like bad state)", count, inst);
        skip("huge draw");
        goto out;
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
    if (indexed) {
        // bound from its start and reached by the first index, so meshes in one buffer need no bind each
        u32 isize = itype == VK_INDEX_TYPE_UINT32 ? 4 : 2, first = 0;
        if (bind_cache() && !(ioff % isize) && ioff / isize <= 0xffffffffu - count) { first = (u32)(ioff / isize); ioff = 0; }
        if (ibuf != g_bound.ib || ioff != g_bound.ioff || itype != g_bound.itype || !bind_cache()) {
            vkCmdBindIndexBuffer(D.cb, ibuf, ioff, itype);
            g_bound.ib = ibuf; g_bound.ioff = ioff; g_bound.itype = itype;
        } else g_binds_skipped++;
        vkCmdDrawIndexed(D.cb, count, inst, first, 0, 0);
    } else {
        vkCmdDraw(D.cb, count, inst, 0, 0);
    }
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
    D.wctr++;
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
            vram_cache_invalidate(col[i]->addr, len);
            if (D.nwr < MAX_WRITES) { D.wr[D.nwr].a = col[i]->addr; D.wr[D.nwr].b = col[i]->addr + len; D.nwr++; }
        }
    }
    if (dep && ((dctl & 4) || ((dctl & 1) && dep->aview && (ctx[0x10C] >> 16 & 0xff)))) { dep->gen++; dep->wstamp = D.wctr; }  // depth or stencil written
out:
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
    g_dyn_ok = 0;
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

// Compiled pipelines are kept between runs in ~/.cache/d1native (built on this machine, never shared).
static void pcache_open(void) {
    const char* x = getenv("XDG_CACHE_HOME");
    const char* home = getenv("HOME");
    if (x && *x) snprintf(D.pcache_path, sizeof D.pcache_path, "%s/d1native", x);
    else if (home) snprintf(D.pcache_path, sizeof D.pcache_path, "%s/.cache/d1native", home);
    else return;
    mkdir(D.pcache_path, 0755);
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
static void pcache_save(void) {
    if (!D.pcache || D.npipes == D.pipes_saved) return;
    size_t n = 0;
    if (vkGetPipelineCacheData(D.dev, D.pcache, &n, NULL) || !n) return;
    void* buf = malloc(n);
    if (!buf) return;
    if (!vkGetPipelineCacheData(D.dev, D.pcache, &n, buf)) {
        char tmp[540];
        snprintf(tmp, sizeof tmp, "%s.tmp", D.pcache_path);
        FILE* f = fopen(tmp, "wb");
        if (f) {
            int ok = fwrite(buf, 1, n, f) == n;
            ok &= fclose(f) == 0;
            if (ok && !rename(tmp, D.pcache_path)) D.pipes_saved = D.npipes;
        }
    }
    free(buf);
}

int d1_draw_init(void) {
    D.dev = d1vk_device();
    for (int i = 0; i < NSLOT; i++) {
        Slot* sl = &D.slot[i];
        VkCommandPoolCreateInfo cpi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL, 0, d1vk_queue_family()};
        CK(vkCreateCommandPool(D.dev, &cpi, NULL, &sl->pool));
        VkCommandBufferAllocateInfo cai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, sl->pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
        CK(vkAllocateCommandBuffers(D.dev, &cai, &sl->cb));
        VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        CK(vkCreateFence(D.dev, &fi, NULL, &sl->fence));
    }
    D.cb = D.slot[0].cb; D.pool = D.slot[0].pool; D.fence = D.slot[0].fence;
    if (d1vk_has_timeline() && !getenv("D1_SYNC_IRQ")) {
        VkSemaphoreTypeCreateInfo ti = {VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO, NULL, VK_SEMAPHORE_TYPE_TIMELINE, 0};
        VkSemaphoreCreateInfo sci = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &ti};
        if (vkCreateSemaphore(D.dev, &sci, NULL, &D.tl) == VK_SUCCESS) D.async_irq = 1;
    }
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
        for (int i = 0; i < NSLOT && g_gp.mode; i++) {
            VkQueryPoolCreateInfo qi = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, NULL, 0, VK_QUERY_TYPE_TIMESTAMP, GP_MARKS};
            g_gp.key[i] = malloc(GP_MARKS * sizeof *g_gp.key[i]);
            if (!g_gp.key[i] || vkCreateQueryPool(D.dev, &qi, NULL, &g_gp.qp[i])) g_gp.mode = 0;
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
        VkBufferCreateInfo tbi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, TEX_STAGE, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_SHARING_MODE_EXCLUSIVE};
        VkMemoryRequirements tmr;
        if (vkCreateBuffer(D.dev, &tbi, NULL, &D.ts_buf) == VK_SUCCESS) {
            vkGetBufferMemoryRequirements(D.dev, D.ts_buf, &tmr);
            VkMemoryAllocateInfo tai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, tmr.size,
                                        d1vk_find_mem(tmr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
            if (vkAllocateMemory(D.dev, &tai, NULL, &D.ts_mem) == VK_SUCCESS && vkBindBufferMemory(D.dev, D.ts_buf, D.ts_mem, 0) == VK_SUCCESS &&
                vkMapMemory(D.dev, D.ts_mem, 0, TEX_STAGE, 0, (void**)&D.ts_map) == VK_SUCCESS)
                D.tex_on = 1;
        }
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
    atomic_store_explicit(&D.frame_id, 1, memory_order_relaxed);
    d1vk_geo_init(D.tl != VK_NULL_HANDLE);
    vram_cache_init();
    D.ok = 1;
    d1_log("[draw] draw execution ready (textures %s)", D.tex_on ? "read from game memory" : "off: grey stand-ins");
    return 0;
}

void d1_draw_stats(void) {
    if (!D.ok && !D.draws) return;
    d1_log("[draw] %lu draws, %lu skipped (%s), %d targets, %d pipelines, %lu GPU batches, %lu writes and %lu fence labels kept in order on the GPU",
           D.draws, D.skipped, D.skip_reason[0] ? D.skip_reason : "-", D.ntg, D.npipes, D.flushes, D.deferred, D.labels);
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
    d1_log("[draw] texture bindings: %lu new descriptor sets, %lu reused from the draw before, %lu found by content, %lu batches ended early (sets used up), %lu (texture staging full); %lu barriers saved between DMA copies; %lu target rows copied for 1D reads; %lu draws with the depth bounds test; %lu depth/stencil clears limited to a scissor rectangle; %lu depth buffers grown to their colour targets",
           D.ds_new, D.ds_reuse, D.ds_cached, D.ds_full, D.tex_short_flushes, D.dma_bar_saved, D.tex_row_copies, D.depth_bounds_draws, D.partial_clears, D.depth_grown);
    d1_log("[draw] fixed-function state: %lu driver calls, %lu draws needed none; table-dump lookups: %lu found by index, %lu needed the full search",
           (unsigned long)g_dyn_sets, (unsigned long)g_dyn_skips, (unsigned long)P.didx_hits, (unsigned long)P.didx_walks);
    d1_log("[draw] fence labels written at their pass's end: %lu", D.labels_waited);
    d1_log("[draw] pipeline, descriptor set and index buffer binds left out: %lu", g_binds_skipped);
    d1_log("[draw] stream buffers reused %lu times, %lu not copied (no room); %lu table copies without room",
           P.snap_reuse, P.snap_fail, P.ce_fail);
    if (d1_draw_flatten())
        d1_log("[draw] flattened loads: %lu per-draw blocks (%lu KB), %lu reused from the draw before, %lu without room; %lu table dumps went straight to game memory; %lu batches ended early for room",
               P.flat_fills, P.flat_dwords_total / 256, P.flat_reuse, P.flat_bad, P.ce_flat, D.why[7]);
    if (d1_draw_flatten())
        d1_log("[draw] flattened draws: %lu with loads left reading tables from memory; %lu buffers read from table-dump memory copied at draws, %lu dumps copied for user-data pointers",
               g_unflat_draws, P.dump_snaps, P.dump_copies);
    if (D.tex_on)
        d1_log("[tex] %d textures, %lu MB on the GPU (GPU memory free: %ld MB); %lu uploads, %lu re-uploads (memory changed), %lu put off to a later batch, %lu evicted, %lu stale dropped; %lu MB untiled; not handled (dfmt/nfmt/tile/type, then why: f format, l tiling, s slices, z size, m memory): %s",
               g_ntex, D.tex_bytes >> 20, D.mem_budget_ok > 0 ? (long)(vram_room() >> 20) : -1L, D.tex_uploads, D.tex_reuploads, D.tex_deferred, D.tex_evicted, D.tex_stale, D.tex_upload_bytes >> 20,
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
    if (D.vram_ok || D.vram_promotions) {
        u64 vb_tot = D.vram_vb_hits + D.vram_vb_misses;
        u64 ib_tot = D.vram_ib_hits + D.vram_ib_misses;
        double vb_pct = vb_tot ? 100.0 * (double)D.vram_vb_hits / (double)vb_tot : 0.0;
        double ib_pct = ib_tot ? 100.0 * (double)D.vram_ib_hits / (double)ib_tot : 0.0;
        d1_log("[draw] VRAM VB/IB cache: chunks %llu/%u (%llu MB), spans %llu (%llu MB), "
               "VB hits/misses %llu/%llu (%.1f%%), IB hits/misses %llu/%llu (%.1f%%), %llu promotions (%llu deferred), %llu evictions, %llu invalidations",
               (unsigned long long)D.vram_chunk_entries, D.vram_chunk_cap, (unsigned long long)(D.vram_chunk_bytes >> 20),
               (unsigned long long)D.vram_entries, (unsigned long long)(D.vram_bytes >> 20),
               (unsigned long long)D.vram_vb_hits, (unsigned long long)D.vram_vb_misses, vb_pct,
               (unsigned long long)D.vram_ib_hits, (unsigned long long)D.vram_ib_misses, ib_pct,
               (unsigned long long)D.vram_promotions, (unsigned long long)D.vram_prom_deferred,
               (unsigned long long)D.vram_evictions, (unsigned long long)D.vram_invalidations);
        d1_log("[draw] VB/IB invalidations: CPU ranges %llu, queue overflow %llu, GPU writes %llu, verify %llu; "
               "CPU writes %llu, ranges drained %llu, merged %llu, overflow flushes %llu; >%llu MiB ranges %llu, chunks dropped %llu",
               (unsigned long long)D.vram_inv_cpu, (unsigned long long)D.vram_inv_overflow,
               (unsigned long long)D.vram_inv_gpu, (unsigned long long)D.vram_inv_verify,
               (unsigned long long)D.vram_cpu_writes, (unsigned long long)D.vram_cpu_ranges,
               (unsigned long long)D.vram_cpu_merged, (unsigned long long)D.vram_cpu_overflows,
               (unsigned long long)(VRAM_LARGE_RANGE_BYTES >> 20),
               (unsigned long long)D.vram_large_ranges, (unsigned long long)D.vram_large_chunks);
    }
    gp_report(span / 1e9);
    d1vk_geo_stats(span / 1e9);
    D.gpu_ns = D.wait_ns = D.rec_ns = D.bb_ns = D.tu_ns = D.fl_ns = 0;
    D.res_ns = D.emit_ns = d1_prof_xlat_ns = d1_prof_ce_ns = 0;
    D.w_slot = D.w_dma = D.w_tex = D.w_draw = P.n_snap = P.n_snapcopy = P.snap_bytes = 0;
    D.t_last = t;
    pcache_save();
}

void d1_draw_execute(const u32* ctx, const u32* sh, const u32* uc, ShaderEnt* vs, ShaderEnt* ps, const DrawInfo* di, const DrawImages* img) {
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
