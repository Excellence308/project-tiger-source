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
#ifndef _WIN32
#include <sys/resource.h>
#endif
#include <unistd.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <sys/stat.h>

#include "d1detile.h"
#include "d1cascade.h"
#include "d1writewatch.h"
#include "render_int.h"
#include "spirv.h"
#include "vk_int.h"

extern int d1vk_pipe_exec_props(void);
extern int d1vk_pipe_fs_stats(VkPipeline pipe, u32* regs, u32* bin_bytes, u32* stack_bytes, u32* lmem_bytes);
extern u64 d1_mem_maps_gen(void);

// Weak hooks to hle_gpu.c / drawq.c / d1prompts.c (so standalone draw.c tests link without them)
__attribute__((weak)) u64 d1_ftl_now(void) { return 0; }
__attribute__((weak)) void d1_ftl_qsubmit(u64 tl) { (void)tl; }
__attribute__((weak)) void d1_ftl_gpu_time(u64 tv, u64 ns) { (void)tv; (void)ns; }
__attribute__((weak)) void dq_drain(DrawQ* q) { (void)q; }
__attribute__((weak)) void* dq_put(DrawQ* q, u32 kind, u32 size) { (void)q; (void)kind; (void)size; return NULL; }
__attribute__((weak)) void dq_send(DrawQ* q) { (void)q; }
__attribute__((weak)) int d1_prompts_classify(const u8* rgba, int side) { (void)rgba; (void)side; return 0; }
__attribute__((weak)) int d1_prompts_button(int button) { (void)button; return 0; }
__attribute__((weak)) void d1_prompts_button_draw(int pic, u8* rgba, int side) { (void)pic; (void)rgba; (void)side; }

#define MAX_TARGETS 512
#define TG_HASH_CAP 2048  // open-addressed address table (>= 4 * MAX_TARGETS)
#define MAX_SAMPLERS 512
#define MAX_WRITES 4096
#define NSLOT 12  // batches that may be on the GPU at once
#define UPLOAD_SIZE (48u << 20)
#define MAX_SETS 8192  // descriptor sets per batch
#define SLOT_UPLOAD (UPLOAD_SIZE / NSLOT)
// Shadow copies of descriptor tables and flattened loads: live at a GPU address the game
// doesn't use, ending right at the 32 GiB page-table limit (0x800000000).
#define SHADOW_VA 0x7F4000000ull
#define SHADOW_SIZE (192u << 20)
#define SLOT_SHADOW (SHADOW_SIZE / NSLOT)
#define REC_SHADOW_TAIL (256u << 10)  // reserved per-slot recorder tail (crop_params / cascade) when d1_split is active
// DEVICE_LOCAL VRAM cache slab for static vertex and index buffers (mapped into the GPU page
// table well below SHADOW_VA, leaving 1.56 GiB span headroom, dynamically capped by free VRAM).
#define VRAM_CACHE_VA 0x790000000ull
#define VRAM_CACHE_MAX_SIZE (1536ull << 20)
_Static_assert(VRAM_CACHE_VA + VRAM_CACHE_MAX_SIZE <= SHADOW_VA, "VRAM cache overlaps shadow ring");
#define VRAM_ALIGN 256ull
#define VRAM_CHUNK_SHIFT 16
#define VRAM_CHUNK_SIZE (1ull << VRAM_CHUNK_SHIFT)
#define VRAM_CHUNK_MASK (VRAM_CHUNK_SIZE - 1)
#define MAX_DMA_BURST 64
#define MAX_ACTIVE 512
// Staging ring for texture uploads, shared dynamically across all in-flight batches
#define TEX_STAGE (192u << 20)
#define TEX_STAGE_MAX_ONE (TEX_STAGE / 2)

// Per-image Vulkan 1.3 synchronization2 layout & hazard state.
typedef struct {
    VkImageLayout layout;
    VkPipelineStageFlags2 wr_stage;
    VkAccessFlags2 wr_access;
    VkPipelineStageFlags2 rd_stage;
} ImgState;

typedef enum {
    IMG_COLOR_ATT = 0,   // COLOR_ATTACHMENT_OPTIMAL (write + load/blend read)
    IMG_COLOR_GENERAL,   // GENERAL (simultaneously attached and sampled in same draw)
    IMG_DEPTH_ATT,       // DEPTH_STENCIL_ATTACHMENT_OPTIMAL (depth/stencil write + test)
    IMG_DEPTH_RO,        // DEPTH_STENCIL_READ_ONLY_OPTIMAL (both aspects read-only)
    IMG_DEPTH_SAMPLE_FS, // same layout, only sampled outside the attachment set
    IMG_DEPTH_RO_S_ATT,  // DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL
    IMG_DEPTH_ATT_S_RO,  // DEPTH_ATTACHMENT_STENCIL_READ_ONLY_OPTIMAL
    IMG_DEPTH_GENERAL,   // GENERAL (written aspect simultaneously sampled)
    IMG_SAMPLE_GFX,      // SHADER_READ_ONLY_OPTIMAL (VS/PS sampled read)
    IMG_SAMPLE_FS,       // color target first consumed by a pixel shader
    IMG_SAMPLE_CS,       // SHADER_READ_ONLY_OPTIMAL (compute sampled read, e.g. FSR)
    IMG_STORAGE_CS,      // GENERAL (compute storage image read/write)
    IMG_COPY_SRC,        // TRANSFER_SRC_OPTIMAL (vkCmdCopy* src only)
    IMG_COPY_DST,        // TRANSFER_DST_OPTIMAL (vkCmdCopy* dst only)
    IMG_XFER_SRC,        // TRANSFER_SRC_OPTIMAL (copy/blit src)
    IMG_XFER_DST,        // TRANSFER_DST_OPTIMAL (copy/blit/clear dst)
} ImgUse;

typedef struct {
    u32 regs;
    u32 bin;
    u32 stack;
    u32 lmem;
    u8 valid;
} PipeStats;

typedef struct {
    u16 nblocks;
    u16 n_mul_legacy;
    u16 n_exec_sel;
    u16 n_mimg;
    u8 emits_kill;
    u8 is_structured;
    u8 has_loops;
    u8 crop_uv;
    u8 valid;
} ProfShaderStats;

#define MAX_PENDING_LABELS 512
typedef struct {
    VkBuffer buf;
    u64 off;
    u64 addr;
    u32 len;
    u8 data[8];
} PendingLabel;

#define GPU_PROF_MAX_PASSES 256
#define GPU_PROF_BUCKETS 1024
typedef struct {
    u64 ps_addr;
    u32 col0_w, col0_h;
    VkFormat col0_fmt;
    u32 dep_w, dep_h;
    u32 draws;
    u8 has_dep;
    u8 n_col;
    PipeStats stats;
    ProfShaderStats sh_stats;
} GpuProfPass;

typedef struct {
    VkImageMemoryBarrier2 img[32];
    u32 nimg;
    VkBufferMemoryBarrier2 buf[4];
    u32 nbuf;
    VkMemoryBarrier2 mem;
    int has_mem;
} BarList;

// Sub-allocated device-local memory handle for VK_IMAGE_TILING_OPTIMAL images (textures and
// render targets). Never shared with linear buffers so bufferImageGranularity is always honored.
typedef struct {
    VkDeviceMemory mem;
    VkDeviceSize off;
    VkDeviceSize size;
    int chunk;  // >= 0: index in g_vm_chunks[]; -1: dedicated vkAllocateMemory
} ImgMem;

// Union of writes since a cached image was populated. A gap in the
// generation sequence (image growth, alias import, etc.) forces a full copy.
typedef struct {
    u64 through;
    VkRect2D rect;
} CopyDamage;

typedef struct {
    u64 addr;
    u32 w, h;          // size of the image (the part the game actually draws to)
    u32 guest_w, guest_h;  // canonical guest dimensions before resolution/shadow scaling
    float scale_x, scale_y;  // explicit scale ratio (w / guest_w, h / guest_h; 1.0 when unscaled)
    u64 byte_size;     // approximate guest memory footprint in bytes (for interval lookup)
    u32 swap;          // CB_COLOR_INFO.COMP_SWAP for four-channel colour targets
    u32 kw, kh;        // size from the target's pitch, part of how it's identified
    VkFormat fmt;
    int depth;
    int addr_next;     // intrusive chain for targets sharing the same guest addr (-1 = end)
    VkImage img;
    ImgMem mem;
    VkImageView view;  // attachment / sampled view (depth targets: the depth aspect)
    VkImageView aview, sview;  // depth+stencil targets: both aspects (attachment), stencil only (uint reads)
    u64 saddr;         // depth targets: the stencil buffer's address (DB_STENCIL_*_BASE)
    int fresh;         // never drawn/copied into yet
    ImgState state;
    u64 rec_batch;     // batch number (D.flushes + 1) that last recorded work on this target
    u8 wb_dirty;       // linear (tile 8) color target with pending coalesced writeback
    u32 wb_pitch;
    u32 wb_draws;
    u64 wb_vs, wb_ps;
    u64 stamp;         // last use; the newest shape at an address is the one textures see
    u64 gen;           // bumped by every draw into it
    u64 wstamp;        // when it was last drawn into (global order)
    // a copy of the top-left corner, for textures that describe a smaller image than the target
    VkImage sub_img;
    ImgMem sub_mem;
    VkImageView sub_view;
    u32 sub_w, sub_h;
    u64 sub_gen;
    CopyDamage sub_damage;
    int sub_fresh;
    ImgState sub_state;
    // layered targets (the game renders a 3D colour-grading table one slice per draw)
    u32 layers;
    u64 color_layers;  // unsynchronized single-layer attachment uses, valid only for pure colour output
    VkPipeline split_pipe;  // last first pipeline to encounter a late texture barrier
    unsigned split_after;   // prefix to queue on its next use, never a dependency prediction
    VkImageView lview[64];  // attachment view of each layer
    VkImage vol_img;        // the same layers as a 3D image, for 3D texture reads
    ImgMem vol_mem;
    VkImageView vol_view;
    u64 vol_gen;
    u32 vol_depth;
    int vol_fresh;
    ImgState vol_state;
    // the first row as a 1D image, for shaders that read the target as a 1D texture (the game
    // reads GPU-computed shadow-cascade data this way)
    VkImage row_img;
    ImgMem row_mem;
    VkImageView row_view;
    VkFormat row_fmt;
    u64 row_gen;
    u32 row_w;
    int row_fresh, row_arr;
    ImgState row_state;
    // depth targets: a copy of the stencil as R8_UINT, for shaders that read it as a texture
    // while the same buffer is attached with stencil writes enabled
    VkImage s8_img;
    ImgMem s8_mem;
    VkImageView s8_view;
    u32 s8_w, s8_h;
    u64 s8_gen;
    CopyDamage s8_damage;
    int s8_fresh;
    ImgState s8_state;
    // cached views with non-identity T# component swizzles (e.g. 000R tile masks, RRRR depth)
    // or 2D-array views over a 2D target (for promoted 1D_ARRAY reads)
    struct { VkImage img; u32 sw; u8 arr; VkImageView v; } swv[8];
    int nswv;
} Target;

typedef struct {
    u64 addr;    // 0 = empty, ~0ull = tombstone
    int head;    // first Target index in D.tg[] at this addr (-1 = none)
    int newest;  // Target index with highest stamp at this addr (-1 = none)
} TgAddrEnt;

typedef struct {
    VkFormat color[8];
    VkFormat depth;
    u32 blend[8], target_mask;
    u16 topo_class, depth_clamp;
} PipeState;

typedef struct {
    void *vs, *gs, *ps;
    PipeState state;
} PipeKey;
// Ignore the alignment padding after the last state field.
enum { PIPE_KEY_BYTES = offsetof(PipeKey, state) + sizeof(PipeState) };
_Static_assert(PIPE_KEY_BYTES == 100, "update the pipeline key hash");

#define PIPE_MRU_N 4
#define SMP_MRU_N 4
#define TEX_MEMO_SIZE 512
#define DRAW_DS_MAX_RES 32

typedef struct {
    VkImageView view;
    VkImage img;
    ImgState* state;
    VkImageAspectFlags aspect;
    Target* tg;         // non-NULL when binding tg->img directly (color, depth, or native sview)
    u8 is_depth;
    u8 is_stencil;
    u8 sample_use;      // ImgUse, retained in the descriptor fast path
} TexBind;

struct Tex;

typedef struct {
    u64 tg_gen;
    u32 cc_mode, tmask, scr_w, scr_h;
    u32 zinfo, zbase, sbase, dsz;
    int dep_needed;
    u32 cb[8][6];
    Target* col[8];
    u32 slice[8];
    VkFormat cfmt[8];
    Target* dep;
    int any_color;
    u8 col_mask;
    u8 wb_col_mask;
    int valid;
} LastTargets;

typedef struct {
    u32 raw[4];
    int is_cmp;
    VkSampler s;
} SmpMruEnt;

typedef struct {
    u32 t[8];
    u32 type;
    u8 is_int;
    u64 batch;
    u64 tex_gen;
    u64 tg_gen;
    struct Tex* tx;
} TexViewMemoEnt;

typedef struct {
    int valid;
    u64 batch;
    u64 pass_id;
    ShaderEnt *vs, *ps;
    u64 tg_gen, tex_gen, dma_gen;
    u64 min_tx_expire, max_tx_chk;
    u64 used_touched;
    int depth_written, stencil_written;
    Target* col[8];
    Target* dep;
    VkDescriptorSet set;
    int ntb, nsmp;
    TexBind tb[DRAW_DS_MAX_RES];
    u32 raw_t[DRAW_DS_MAX_RES][8];
    u32 raw_s[DRAW_DS_MAX_RES][4];
    Target* src_tg[DRAW_DS_MAX_RES];
    u64 src_wstamp[DRAW_DS_MAX_RES];
    u64 src_gen[DRAW_DS_MAX_RES];
    struct Tex* src_tx[DRAW_DS_MAX_RES];
    u8 src_tg_idx[DRAW_DS_MAX_RES];
    u8 n_src_tg;
    u8 col_sampled_mask;
    int dep_sampled_d, dep_sampled_s;
    VkImageLayout dep_layout;
    u32 crop_mask;
    float crop_params[32][8];
    int has_wb_watch;
    int nwb_watch;
} LastDrawDs;

typedef struct TexStage {
    VkBuffer buf;
    VkDeviceMemory mem;
    u8* map;
    u64 capacity, used;
    u64 idle_ns;
    struct TexStage* next;
} TexStage;

typedef struct { VkImage img; ImgMem mem; VkImageView view; } Garbage;
typedef struct {
    VkCommandPool pool;
    VkCommandBuffer cb;
    VkCommandBuffer pre_cb;  // prelude CB: copies batch's shadow slice into DEVICE_LOCAL mirror
    VkCommandBuffer tex_cb;  // prelude CB: brand-new (!had) texture uploads before D.cb
    int tex_cb_open;
    VkFence fence;
    VkDescriptorPool dpool;
    int ds_used;           // descriptor sets allocated from dpool in this batch
    VkDescriptorPool cs_dpool;
    int cs_ds_used;        // compute descriptor sets allocated from cs_dpool in this batch
    int pending;           // submitted, not yet known to be finished
    VkQueryPool qp;        // GPU timestamps at the batch's start and end
    int timed;
    VkQueryPool prof_qp;   // opt-in full or directional depth timestamps
    GpuProfPass* prof_pass;
    int nprof;
    u64 ts_end;            // texture staging ring watermark to reclaim on retire
    TexStage* spill;       // overflow pages owned by this submission
    Garbage* garbage;      // released once this batch has finished
    int ngarbage, gcap;
    // for a report if the GPU gets stuck on this batch
    u64 tl, first_draw, ndraw, big_n;
    u64 recent[8][2];  // VS, PS of the last draws
    u64 big_vs, big_ps;
} Slot;

static struct {
    int ok;
    VkDevice dev;
    VkPhysicalDevice pd;
    VkPhysicalDeviceMemoryProperties mprops;
    pthread_mutex_t m;
    pthread_mutex_t present_gate;
    _Atomic int m_waiters;
    Slot slot[NSLOT];
    int cur;
    VkCommandPool pool;  // current slot's
    VkCommandBuffer cb;
    VkFence fence;
    int recording, rendering;
    // Optional first draw batch handoff. D.m protects the per-flip state.
    u64 first_budget_ns, first_due_ns, first_pages;
    u32 batch_draws;
    int first_open;
    _Atomic u64 first_sent, first_busy, first_draws;
    VkDescriptorSetLayout dsl;
    VkPipelineLayout pl;
    VkDescriptorSetLayout cs_dsl;
    VkPipelineLayout cs_pl;
    int cs_ready;
    // per-batch bound pipeline / descriptor set / index buffer cache
    VkPipeline last_pipe;
    VkDescriptorSet last_bound_set;
    VkBuffer last_ibuf;
    u64 last_ioff;
    VkIndexType last_itype;
    // the current pass
    Target* pass_color[8];
    u32 pass_slice[8];
    ImgUse pass_col_use[8];
    u8 pass_col_general_mask;
    u8 pass_col_dirty_mask;    // color attachments written in current open pass
    u8 pass_col_sampled_mask;  // color attachments sampled via T# in current open pass
    u8 pass_dep_dirty;         // bit 0: depth written, bit 1: stencil written in current pass
    u8 pass_dep_sampled;       // bit 0: depth sampled, bit 1: stencil sampled in current pass
    Target* pass_depth;
    ImgUse pass_dep_use;
    VkExtent2D pass_extent;
    u64 pass_id;
    // cached immutable device properties (populated once in d1_draw_init)
    u64 table_dev;
    int depth_bounds_ok, bias_clamp_ok, depth_clamp_ok, sep_ds_layout_ok, layout_opt_ok, pipe_exec_props;
    int feedback_loop_ok, dual_src_blend_ok, write_watch_on;
    u64 ww_seen_seq, ww_tex_seen_seq;
    VkImageLayout sample_layout, dep_ro_layout;
    // coalesced linear (tile 8) RT writebacks flushed once at end_rendering()
    Target* wb_list[16];
    int nwb;
    u64 writeback_bytes, writebacks_coalesced;
    u64 wb_skipped_gpu_tex, wb_skipped_bytes;
    u64 wb_vram_count, wb_vram_bytes;
    int prof_idx;  // active pass index in slot->prof_pass[], or -1 when off/outside pass
    // targets + O(1) address hash table + compact depth target index
    Target tg[MAX_TARGETS];
    u64 tg_lo, tg_hi;
    D1Cascade sun;
    TgAddrEnt tg_ht[TG_HASH_CAP];
    int tg_tombstones;
    int depth_tg[64];
    int ndepth_tg;
    u64 stamp_ctr, wctr, alias_copies;
    int direct_ds_copy, full_target_copies;
    u64 copy_skipped, copy_reduced, copy_bytes_saved, alias_skipped;
    u64 direct_depth, direct_stencil, direct_ds_bytes, staged_ds;
    VkBuffer alias_buf;
    VkDeviceMemory alias_mem;
    VkDeviceSize alias_size;
    int ntg;
    Garbage* garbage;  // released by the current batch's targets/textures
    int ngarbage, gcap;
    // pipelines
    struct PipeEnt { PipeKey key; VkPipeline p; u32 h; int used; struct PipeJob* job; PipeStats stats; } *pt;  // open-addressed hash table
    u64 pipe_async, pipe_cached, pipe_waits, pipe_wait_ns, pipe_sync;
    _Atomic u64 modules_created, modules_reused, upload_pipe_wait_ns;
    _Atomic u64 pipe_builds_by_pass[3], pipe_wait_by_pass[3];
    _Atomic u64 pipe_probe_ns, pipe_sync_ns;
    _Atomic u64 target_failures, unbound_draws, disabled_draws;
    _Atomic u64 unbound_color_format, unbound_color_base, unbound_depth_format, unbound_depth_base;
    _Atomic u64 pipe_early;
    _Atomic u64 replay_waits, replay_wait_ns;
    u32 pcap;
    int npipes;
    atomic_uint pcache_pending;
    atomic_uint pcache_created, pcache_feedback, pcache_hits, pcache_required;
    VkPipelineCache pcache;
    char pcache_path[512];
    size_t pcache_bytes;
    int pcache_readonly;
    struct { u32 mask; VkShaderModule m; u32* code; size_t words; } gs[64];
    int ngs;
    // placeholders for textures not uploaded yet: 1D, 2D, 3D, cube, 1D array, 2D array
    VkImage ph_img[3];
    VkDeviceMemory ph_mem[3];
    VkImageView ph_view[6];
    ImgState ph_state[3];
    // samplers
    struct { u32 key[4]; VkSampler s; } smp[MAX_SAMPLERS];
    int nsmp;
    int aniso_ok;
    float max_aniso, max_lod_bias;
    u32 max_push;
    int crop_uv_on;
    // cached immutable runtime feature flags (populated once in d1_draw_init)
    int flat_on, direct_flat_on, direct_vsharp_on;
    int flat_dump_m, flat_chk, user_mask_on, vsh_cache_on, ce_fast_track;
    // upload ring (converted index buffers & staged CP/DMA writes)
    VkBuffer up_buf;
    VkDeviceMemory up_mem;
    u8* up_map;
    u32 up_off, up_end;
    // shadow copies & flattened descriptor blocks (HOST_CACHED staging + DEVICE_LOCAL mirror)
    VkBuffer sh_buf;
    VkDeviceMemory sh_mem;
    VkBuffer sh_vram_buf;
    VkDeviceMemory sh_vram_mem;
    VkDeviceAddress sh_dev;  // GPU device address of D.sh_vram_buf (or D.sh_buf fallback)
    u8* sh_map;
    int sh_ok, sh_vram_ok;
    u32 sh_base, sh_off, sh_end;
    u32 sh_from, sh_to;  // reader shadow slice not yet mirrored to sh_vram_buf when d1_split is active
    u32 sh_res_hi, sh_vram_inv_hi;  // highest resolved reader shadow offset / invalidation watermark in current region
    u64 sh_vram_copies, sh_vram_bytes;
    struct { u64 a, len, s; int slot; } act[MAX_ACTIVE];  // guest range -> its shadow copy; a ring, newest last
    int nact, act_head, act_ins;
    u64 act_bloom[1024];  // 64K bits over 256-byte granules any live entry covers
    u64 shadowed, redirected, cb_snaps, stencil_copies, writebacks;
    // guest memory the command stream wrote during this batch
    struct { u64 a, b; } wr[MAX_WRITES];
    int nwr;
    // deferred & coalesced GPU fence labels (flushed at batch submit or on address overlap)
    PendingLabel plab[MAX_PENDING_LABELS];
    int nplab;
    u64 plab_lo, plab_hi;
    int label_wr_pending;
    u64 labels_deferred, labels_coalesced, label_flushes;
    int deferring;  // command-stream writes now go through the GPU queue, in order with the draws
    u64 deferred, labels;
    u64 why[8];     // batches run, by reason
    // timing since the last report (ns)
    double ts_period;   // ns per GPU timestamp tick
    _Atomic u64 gpu_ns;
    u64 wait_ns, rec_ns, t_last, bb_ns, fl_ns;
    VkSemaphore tl;      // timeline semaphore: value n = the n-th batch submitted has finished
    u64 tl_val, retired_tl;  // last submitted value, highest retired slot tl
    _Atomic u64 tl_waits;
    // targeted GPU buffer hazard tracking across batches (replaces ALL_COMMANDS barriers)
    VkPipelineStageFlags2 buf_wr_stage, buf_rd_stage;
    VkAccessFlags2 buf_wr_access;
    struct { u64 a, b, sa, sb; } dma_burst[MAX_DMA_BURST];
    int ndma_burst;
    // DMA_DATA copies and fills the GPU runs in a batch (in order); tl: the batch's timeline value
#define MAX_DMA 8192
    struct { u64 a, b, src, tl, seq; u32 val; u8 fill, staged; } dma[MAX_DMA];
    u64 dma_bd[1024], dma_ba[1024];  // 64 KiB pages pending copies write (bd) or touch at all (ba)
    int dma_big;                     // copies too large for the page bits: scan the list
    int ndma;
    u64 dma_gen, dma_seq, pend_done_pub;
    u64 dma_lo, dma_hi;  // bounds of all pending DMA destinations and sources (quick rejects)
    u64 dma_gpu, dma_cpu, dma_cpu_fast, dma_waits, dma_staged, dma_fill_bytes, dma_copy_bytes, dma_why[6];
    u64 cp_staged;
    u64 w_slot, w_dma, w_tex, w_draw, n_snap, n_snapcopy, snap_bytes, fl_ns_wait;
    u64 dma_bar_saved, ds_new, ds_reuse, ds_full, tex_row_copies, ce_snaps, dump_snaps, dump_copies, dump_user_skipped, depth_bounds_draws, partial_clears, depth_grown;
    u64 stencil_native, bar_cmds, bar_imgs, layer_bar_saved;
    u64 fragment_barriers, sample_widened;
    u64 depth_fragment_barriers, depth_widened, stencil_keep_reads;
    int fragment_targets, fragment_depth, readonly_stencil;
    u64 pb_targets, pb_use, pb_feedback, pb_tb_bar, pb_buf_wr, pb_closed;
    int merge_passes;
    u64 pass_merges, pass_prefixes, pass_prefix_draws, pass_merge_pixels;
    u64 dep_detached, dep_preserved, depth_no_ps;
    u64 snap_reuse, snap_fail, ce_same, ce_fail, ce_flat, flat_fills, flat_dwords_total, flat_bad, vsharp_direct, vsh_cache_hits;
    _Atomic u64 flat_fills_split, flat_dwords_split, flat_reuse_split;
    // Two snapshots per cache line. A shadow offset fits in 32 bits.
    _Alignas(64) struct { u64 base, batch, gen; u32 off, bytes; } snapc[2048][2];
    struct { u64 a, s, batch, hash; u32 len; } cec[4096];    // last snap-free table copy per address
    int async_irq;
    int tsok;
    // stats
    u64 draws, skipped, flushes, region_copies, region_cropped, row_direct, restart_rewrites;
    u64 crop_draws, crop_mods, crop_fallbacks;
    u64 cs_copies, cs_dispatches;
    u64 vk_allocs, vk_suballocs;
    char skip_reason[256];
    // textures read from game memory (see "textures" below)
    TexStage stage;
    TexStage* spill_free;
    u64 spill_capacity, spill_pool_bytes, spill_bytes;
    u64 ts_write, ts_read;  // monotonic byte cursors into the TEX_STAGE circular ring
    int tex_on, bc_ok, bc3d_ok;
    VkFormat dfmt;  // depth targets: D32_SFLOAT_S8_UINT when the GPU has it
    int has_stencil;
    VkImage ph_uimg; VkDeviceMemory ph_umem; VkImageView ph_uview;  // 1x1 zero, unsigned int: placeholder for integer textures
    ImgState ph_ustate;
    u64 now;  // time of the current draw
    _Atomic u64 frame_id;      // incremented once per frame in d1_draw_frame()
    _Atomic int tex_rechecks;  // periodic tex_sum re-checks done this frame
    u64 tex_dyn, tex_dyn_at, vram_room;  // limit from the GPU's free memory, when it was measured
    int mem_budget_ok;
    u64 tex_stale;
    u64 tex_uploads, tex_reuploads, tex_deferred, tex_evicted, tex_bytes, tex_budget, tex_upload_bytes;
    u64 tex_reup_dma, tex_reup_ww, tex_reup_stream, tex_reup_periodic, tex_reup_gpu;
    u64 tex_reup_skipped_hash, tex_swizzle_hits, tex_pre_uploads;
    _Atomic u64 tu_ns, tex_worker_bytes, tex_snapshot_bytes, tex_snapshot_helped;
    char tex_unsupported[256];
    // static VB/IB DEVICE_LOCAL VRAM cache (Region A: 64 KiB chunks, Region B: exact spans)
    VkBuffer vram_slab;
    VkDeviceMemory vram_mem;
    VkDeviceAddress vram_dev;
    u64 vram_slab_size;
    u32 vram_chunk_cap;
    int vram_ok;
    u64 vram_chunk_entries, vram_chunk_bytes;
    u64 vram_entries, vram_bytes;
    u64 vram_vb_hits, vram_vb_misses, vram_ib_hits, vram_ib_misses;
    u64 vram_promotions, vram_prom_deferred, vram_evictions, vram_invalidations;
    _Atomic u64 vram_inv_cpu, vram_inv_gpu, vram_inv_overflow, vram_inv_verify;
    _Atomic u64 vram_cpu_writes, vram_cpu_ranges, vram_cpu_merged, vram_cpu_overflows;
    _Atomic u64 vram_large_ranges, vram_large_chunks;
    _Atomic int vram_rechecks;
    // per-draw CPU fast caches (toggleable via D1_NO_DRAW_CACHE=1)
    u64 tg_gen, tex_gen;
    LastTargets last_tg;
    struct PipeEnt* pipe_mru[PIPE_MRU_N];
    SmpMruEnt smp_mru[SMP_MRU_N];
    TexViewMemoEnt tex_memo[TEX_MEMO_SIZE];
    LastDrawDs last_ds;
    u64 tg_cache_hits, tg_cache_misses;
    u64 pipe_mru_hits, smp_mru_hits, tex_memo_hits, ds_fast_hits;
} D = {.m = PTHREAD_MUTEX_INITIALIZER, .present_gate = PTHREAD_MUTEX_INITIALIZER, .plab_lo = ~0ull, .dma_lo = ~0ull, .tg_lo = ~0ull, .prof_idx = -1};

enum { PCACHE_HIT = 1, PCACHE_COMPILE = 2 };
static void pcache_note(VkPipelineCreateFlags flags) {
    unsigned bit = flags & VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT ? PCACHE_HIT : PCACHE_COMPILE;
    atomic_fetch_or_explicit(&D.pcache_pending, bit, memory_order_release);
}

static int draw_cache_on(void) {
    static int on = -1;
    if (on < 0) {
        on = getenv("D1_NO_DRAW_CACHE") == NULL;
        if (!on) d1_log("[draw] D1_NO_DRAW_CACHE: per-draw target/pipeline/texture/descriptor caches disabled");
    }
    return on;
}

static void draw_caches_reset(void) {
    D.last_tg.valid = 0;
    D.last_ds.valid = 0;
    memset(D.pipe_mru, 0, sizeof D.pipe_mru);
    memset(D.smp_mru, 0, sizeof D.smp_mru);
    memset(D.tex_memo, 0, sizeof D.tex_memo);
}

// ------------------------------------------------------------------------------------------
// Host-cached memory selection & device-local optimal-image sub-allocator.
// NVIDIA enforces maxMemoryAllocationCount = 4096; sub-allocating device-local optimal images
// into 64 MiB chunks keeps total vkAllocateMemory count < 100 even with 8,192 live textures.
static u32 find_host_cached_mem(u32 bits) {
    const VkMemoryPropertyFlags cached = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                         VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                                         VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
    for (u32 i = 0; i < D.mprops.memoryTypeCount; i++) {
        if (!(bits & (1u << i))) continue;
        VkMemoryPropertyFlags f = D.mprops.memoryTypes[i].propertyFlags;
        if ((f & cached) == cached && !(f & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) return i;
    }
    for (u32 i = 0; i < D.mprops.memoryTypeCount; i++) {
        if (!(bits & (1u << i))) continue;
        if ((D.mprops.memoryTypes[i].propertyFlags & cached) == cached) return i;
    }
    return d1vk_find_mem(bits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
}

#define VM_CHUNK_SIZE (64u << 20)
#define VM_MAX_SUBALLOC (VM_CHUNK_SIZE / 2)
#define VM_MAX_CHUNKS 256

typedef struct VmSpan {
    VkDeviceSize off;
    VkDeviceSize size;
    struct VmSpan* next;
} VmSpan;

typedef struct {
    VkDeviceMemory mem;
    u32 mem_type;
    VkDeviceSize total;
    VkDeviceSize used;
    u32 allocs;
    VmSpan* free_list;  // address-ordered, coalesced free spans
} VmChunk;

static VmChunk g_vm_chunks[VM_MAX_CHUNKS];

// Caller holds D.m. Allocates device-local memory for a VK_IMAGE_TILING_OPTIMAL image.
static int img_mem_alloc(const VkMemoryRequirements* mr, ImgMem* out) {
    memset(out, 0, sizeof *out);
    u32 mtype = d1vk_find_mem(mr->memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (mtype == ~0u || !mr->size) return -1;
    VkDeviceSize align = mr->alignment ? mr->alignment : 1;
    VkDeviceSize size = mr->size;

    // Large images (> 32 MiB) use a dedicated Vulkan allocation to avoid chunk fragmentation.
    if (size > VM_MAX_SUBALLOC) {
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, size, mtype};
        if (vkAllocateMemory(D.dev, &ai, NULL, &out->mem) != VK_SUCCESS) return -1;
        out->off = 0;
        out->size = size;
        out->chunk = -1;
        D.vk_allocs++;
        return 0;
    }

    // Best-fit search across existing chunks of the same memory type.
    int best_c = -1;
    VmSpan *best_prev = NULL, *best_sp = NULL;
    VkDeviceSize best_off = 0, best_waste = ~0ull;
    for (int ci = 0; ci < VM_MAX_CHUNKS; ci++) {
        VmChunk* c = &g_vm_chunks[ci];
        if (!c->mem || c->mem_type != mtype || c->total - c->used < size) continue;
        VmSpan* prev = NULL;
        for (VmSpan* sp = c->free_list; sp; prev = sp, sp = sp->next) {
            VkDeviceSize aligned = (sp->off + align - 1) & ~(align - 1);
            VkDeviceSize pad = aligned - sp->off;
            if (pad + size <= sp->size) {
                VkDeviceSize waste = sp->size - size;
                if (waste < best_waste) {
                    best_c = ci; best_prev = prev; best_sp = sp; best_off = aligned; best_waste = waste;
                    if (waste == 0) goto carve;
                }
            }
        }
    }

    if (best_c < 0) {
        // Allocate a new 64 MiB chunk in the first free slot.
        int slot = -1;
        for (int ci = 0; ci < VM_MAX_CHUNKS; ci++)
            if (!g_vm_chunks[ci].mem) { slot = ci; break; }
        if (slot >= 0) {
            VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, VM_CHUNK_SIZE, mtype};
            VkDeviceMemory mem = VK_NULL_HANDLE;
            if (vkAllocateMemory(D.dev, &ai, NULL, &mem) == VK_SUCCESS) {
                VmSpan* sp = malloc(sizeof *sp);
                if (!sp) {
                    vkFreeMemory(D.dev, mem, NULL);
                    return -1;
                }
                sp->off = 0; sp->size = VM_CHUNK_SIZE; sp->next = NULL;
                g_vm_chunks[slot] = (VmChunk){mem, mtype, VM_CHUNK_SIZE, 0, 0, sp};
                D.vk_allocs++;
                best_c = slot; best_prev = NULL; best_sp = sp; best_off = 0;
                goto carve;
            }
        }
        // Fallback to dedicated allocation if VRAM cannot fit a 64 MiB chunk or chunk table is full.
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, size, mtype};
        if (vkAllocateMemory(D.dev, &ai, NULL, &out->mem) != VK_SUCCESS) return -1;
        out->off = 0; out->size = size; out->chunk = -1;
        D.vk_allocs++;
        return 0;
    }

carve: {
        VmChunk* c = &g_vm_chunks[best_c];
        VkDeviceSize sp_end = best_sp->off + best_sp->size;
        VkDeviceSize alloc_end = best_off + size;
        VkDeviceSize pad = best_off - best_sp->off;
        VkDeviceSize tail = sp_end - alloc_end;
        if (pad > 0 && tail > 0) {
            VmSpan* tail_sp = malloc(sizeof *tail_sp);
            if (!tail_sp) return -1;
            tail_sp->off = alloc_end;
            tail_sp->size = tail;
            tail_sp->next = best_sp->next;
            best_sp->size = pad;
            best_sp->next = tail_sp;
        } else if (pad > 0) {
            best_sp->size = pad;
        } else if (tail > 0) {
            best_sp->off = alloc_end;
            best_sp->size = tail;
        } else {
            if (best_prev) best_prev->next = best_sp->next;
            else c->free_list = best_sp->next;
            free(best_sp);
        }
        c->used += size;
        c->allocs++;
        out->mem = c->mem;
        out->off = best_off;
        out->size = size;
        out->chunk = best_c;
        D.vk_suballocs++;
        return 0;
    }
}

// Caller holds D.m. Returns sub-allocated memory to its chunk and coalesces adjacent spans.
static void img_mem_free(ImgMem* m) {
    if (!m->mem) return;
    if (m->chunk < 0) {
        vkFreeMemory(D.dev, m->mem, NULL);
        if (D.vk_allocs) D.vk_allocs--;
        memset(m, 0, sizeof *m);
        return;
    }
    VmChunk* c = &g_vm_chunks[m->chunk];
    VkDeviceSize off = m->off, size = m->size;
    VmSpan* prev = NULL;
    VmSpan* cur = c->free_list;
    while (cur && cur->off < off) { prev = cur; cur = cur->next; }

    int merge_prev = prev && (prev->off + prev->size == off);
    int merge_next = cur && (off + size == cur->off);
    if (merge_prev && merge_next) {
        prev->size += size + cur->size;
        prev->next = cur->next;
        free(cur);
    } else if (merge_prev) {
        prev->size += size;
    } else if (merge_next) {
        cur->off = off;
        cur->size += size;
    } else {
        VmSpan* sp = malloc(sizeof *sp);
        if (sp) {
            sp->off = off; sp->size = size; sp->next = cur;
            if (prev) prev->next = sp;
            else c->free_list = sp;
        }
    }
    if (c->used >= size) c->used -= size;
    if (c->allocs) c->allocs--;
    if (D.vk_suballocs) D.vk_suballocs--;

    // Keep at most one empty spare chunk per memory type; release extras back to Vulkan so
    // VK_EXT_memory_budget immediately reflects reclaimed VRAM after evictions.
    if (c->allocs == 0) {
        int other_empty = 0;
        for (int ci = 0; ci < VM_MAX_CHUNKS; ci++) {
            if (ci != m->chunk && g_vm_chunks[ci].mem && g_vm_chunks[ci].mem_type == c->mem_type && g_vm_chunks[ci].allocs == 0) {
                other_empty = 1;
                break;
            }
        }
        if (other_empty) {
            while (c->free_list) { VmSpan* nx = c->free_list->next; free(c->free_list); c->free_list = nx; }
            vkFreeMemory(D.dev, c->mem, NULL);
            c->mem = VK_NULL_HANDLE;
            c->total = c->used = 0;
            if (D.vk_allocs) D.vk_allocs--;
        }
    }
    memset(m, 0, sizeof *m);
}

static void skip(const char* why) {
    D.skipped++;
    if (!strstr(D.skip_reason, why) && strlen(D.skip_reason) + strlen(why) + 3 < sizeof D.skip_reason) {
        if (D.skip_reason[0]) strcat(D.skip_reason, ", ");
        strcat(D.skip_reason, why);
    }
}

#define CK(x)                                                                                                      \
    do {                                                                                                           \
        VkResult r_ = (x);                                                                                         \
        static unsigned n_;                                                                                        \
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
// Vulkan 1.3 synchronization2 image layout & barrier state machine
static int layout_opt(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("D1_NO_LAYOUT_OPT");
        on = !(e && *e && strcmp(e, "0"));
        if (!on) d1_log("[draw] D1_NO_LAYOUT_OPT: images stay in GENERAL layout (A/B mode)");
    }
    return on;
}

static inline VkImageAspectFlags dep_aspect(const Target* t) {
    return VK_IMAGE_ASPECT_DEPTH_BIT | (t->aview ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
}
static inline VkImageAspectFlags tg_aspect(const Target* t) {
    return t->depth ? dep_aspect(t) : VK_IMAGE_ASPECT_COLOR_BIT;
}

static void img_use_props(ImgUse use, VkImageLayout* layout, VkPipelineStageFlags2* dst_stage,
                          VkAccessFlags2* dst_access, VkPipelineStageFlags2* wr_stage,
                          VkAccessFlags2* wr_access, VkPipelineStageFlags2* rd_stage, int* is_write) {
    int opt = layout_opt();
    *wr_stage = 0; *wr_access = 0; *rd_stage = 0; *is_write = 0;
    switch (use) {
    case IMG_COLOR_ATT:
        *layout = opt ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
        *dst_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        *dst_access = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        *wr_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        *wr_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        *is_write = 1;
        break;
    case IMG_COLOR_GENERAL:
#ifdef VK_EXT_attachment_feedback_loop_layout
        *layout = (opt && D.feedback_loop_ok) ? VK_IMAGE_LAYOUT_ATTACHMENT_FEEDBACK_LOOP_OPTIMAL_EXT : VK_IMAGE_LAYOUT_GENERAL;
#else
        *layout = VK_IMAGE_LAYOUT_GENERAL;
#endif
        *dst_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
                     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        *dst_access = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT |
                      VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        *wr_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        *wr_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        *rd_stage = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        *is_write = 1;
        break;
    case IMG_DEPTH_ATT:
        *layout = opt ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
        *dst_stage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        *dst_access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        *wr_stage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        *wr_access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        *is_write = 1;
        break;
    case IMG_DEPTH_RO:
        *layout = opt ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
        *dst_stage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT |
                     VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        *dst_access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        *rd_stage = *dst_stage;
        *is_write = 0;
        break;
    case IMG_DEPTH_RO_S_ATT:
        *layout = (opt && d1vk_sep_ds_layout()) ? VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL
                                                : VK_IMAGE_LAYOUT_GENERAL;
        *dst_stage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT |
                     VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        *dst_access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                      VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        *wr_stage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        *wr_access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        *rd_stage = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        *is_write = 1;
        break;
    case IMG_DEPTH_ATT_S_RO:
        *layout = (opt && d1vk_sep_ds_layout()) ? VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_STENCIL_READ_ONLY_OPTIMAL
                                                : VK_IMAGE_LAYOUT_GENERAL;
        *dst_stage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT |
                     VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        *dst_access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                      VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        *wr_stage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        *wr_access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        *rd_stage = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        *is_write = 1;
        break;
    case IMG_DEPTH_GENERAL:
#ifdef VK_EXT_attachment_feedback_loop_layout
        *layout = (opt && D.feedback_loop_ok) ? VK_IMAGE_LAYOUT_ATTACHMENT_FEEDBACK_LOOP_OPTIMAL_EXT : VK_IMAGE_LAYOUT_GENERAL;
#else
        *layout = VK_IMAGE_LAYOUT_GENERAL;
#endif
        *dst_stage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT |
                     VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        *dst_access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                      VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        *wr_stage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        *wr_access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        *rd_stage = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        *is_write = 1;
        break;
    case IMG_DEPTH_SAMPLE_FS:
    case IMG_SAMPLE_FS:
    case IMG_SAMPLE_GFX:
        *layout = opt ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
        if (opt && use == IMG_DEPTH_SAMPLE_FS) *layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        *dst_stage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        if (use == IMG_SAMPLE_GFX) *dst_stage |= VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
        *dst_access = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        *rd_stage = *dst_stage;
        *is_write = 0;
        break;
    case IMG_SAMPLE_CS:
        *layout = opt ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
        *dst_stage = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        *dst_access = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        *rd_stage = *dst_stage;
        *is_write = 0;
        break;
    case IMG_STORAGE_CS:
        *layout = VK_IMAGE_LAYOUT_GENERAL;
        *dst_stage = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        *dst_access = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        *wr_stage = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        *wr_access = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        *rd_stage = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        *is_write = 1;
        break;
    case IMG_COPY_SRC:
        *layout = opt ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
        *dst_stage = VK_PIPELINE_STAGE_2_COPY_BIT;
        *dst_access = VK_ACCESS_2_TRANSFER_READ_BIT;
        *rd_stage = *dst_stage;
        *is_write = 0;
        break;
    case IMG_COPY_DST:
        *layout = opt ? VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
        *dst_stage = VK_PIPELINE_STAGE_2_COPY_BIT;
        *dst_access = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        *wr_stage = VK_PIPELINE_STAGE_2_COPY_BIT;
        *wr_access = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        *is_write = 1;
        break;
    case IMG_XFER_SRC:
        *layout = opt ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
        *dst_stage = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
        *dst_access = VK_ACCESS_2_TRANSFER_READ_BIT;
        *rd_stage = *dst_stage;
        *is_write = 0;
        break;
    case IMG_XFER_DST:
    default:
        *layout = opt ? VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
        *dst_stage = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
        *dst_access = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        *wr_stage = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
        *wr_access = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        *is_write = 1;
        break;
    }
}

static VkImageLayout img_use_layout(ImgUse use) {
    VkImageLayout l; VkPipelineStageFlags2 ds, ws, rs; VkAccessFlags2 da, wa; int w;
    img_use_props(use, &l, &ds, &da, &ws, &wa, &rs, &w);
    return l;
}

static inline int img_needs_barrier_ro(const ImgState* st, VkImageLayout expect_layout, VkPipelineStageFlags2 stages) {
    return st->layout != expect_layout || st->wr_stage != 0 || (stages & ~st->rd_stage) != 0;
}

static void bar_add_mem(BarList* bl, VkPipelineStageFlags2 ss, VkAccessFlags2 sa,
                        VkPipelineStageFlags2 ds, VkAccessFlags2 da) {
    if (!bl->has_mem) {
        memset(&bl->mem, 0, sizeof bl->mem);
        bl->mem.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        bl->has_mem = 1;
    }
    bl->mem.srcStageMask |= ss;
    bl->mem.srcAccessMask |= sa;
    bl->mem.dstStageMask |= ds;
    bl->mem.dstAccessMask |= da;
}

static void bar_flush_cb(VkCommandBuffer cb, BarList* bl) {
    if (!bl->nimg && !bl->nbuf && !bl->has_mem) return;
    VkDependencyInfo dep = {
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .memoryBarrierCount = bl->has_mem ? 1u : 0u,
        .pMemoryBarriers = bl->has_mem ? &bl->mem : NULL,
        .bufferMemoryBarrierCount = bl->nbuf,
        .pBufferMemoryBarriers = bl->nbuf ? bl->buf : NULL,
        .imageMemoryBarrierCount = bl->nimg,
        .pImageMemoryBarriers = bl->nimg ? bl->img : NULL,
    };
    vkCmdPipelineBarrier2(cb, &dep);
    D.bar_cmds++;
    D.bar_imgs += bl->nimg;
    bl->nimg = 0;
    bl->nbuf = 0;
    bl->has_mem = 0;
    memset(&bl->mem, 0, sizeof bl->mem);
}

static void bar_add_buf(BarList* bl, VkBuffer buf, VkDeviceSize off, VkDeviceSize size,
                        VkPipelineStageFlags2 ss, VkAccessFlags2 sa,
                        VkPipelineStageFlags2 ds, VkAccessFlags2 da) {
    if (bl->nbuf >= 4) bar_flush_cb(D.cb, bl);
    bl->buf[bl->nbuf++] = (VkBufferMemoryBarrier2){
        .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2,
        .srcStageMask = ss,
        .srcAccessMask = sa,
        .dstStageMask = ds,
        .dstAccessMask = da,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .buffer = buf,
        .offset = off,
        .size = size,
    };
}

static void bar_flush(BarList* bl) {
    if (!bl->nimg && !bl->nbuf && !bl->has_mem) return;
    bar_flush_cb(D.cb, bl);
    D.ndma_burst = 0;
}

static void img_use_cb(VkCommandBuffer cb, BarList* bl, VkImage img, ImgState* st,
                       VkImageAspectFlags aspect, ImgUse use) {
    VkImageLayout nl;
    VkPipelineStageFlags2 dst_stage, nwr_stage, nrd_stage;
    VkAccessFlags2 dst_access, nwr_access;
    int is_write;
    img_use_props(use, &nl, &dst_stage, &dst_access, &nwr_stage, &nwr_access, &nrd_stage, &is_write);
    int layout_change = (st->layout != nl);
    // Reads can share the previous dependency only within its visibility scope.
    if (!is_write && !img_needs_barrier_ro(st, nl, nrd_stage)) return;
    // Same-layout write with no prior write or read: ZERO barrier!
    if (!layout_change && is_write && !st->wr_stage && !st->rd_stage) {
        st->wr_stage = nwr_stage;
        st->wr_access = nwr_access;
        st->rd_stage = nrd_stage;
        return;
    }
    if (bl->nimg >= 32) bar_flush_cb(cb, bl);
    int widen = !is_write && !layout_change && !st->wr_stage;
    if (widen && dst_access == VK_ACCESS_2_SHADER_SAMPLED_READ_BIT) {
        // Chain from the previous barrier's destination. Its writes (including
        // the layout transition) are already available. Make them visible to
        // the additional reader, e.g. a later vertex fetch or compute present.
        dst_stage &= ~st->rd_stage;
        D.sample_widened++;
    }
    if (use == IMG_SAMPLE_FS && layout_change) D.fragment_barriers++;
    if (use == IMG_DEPTH_SAMPLE_FS && layout_change) D.depth_fragment_barriers++;
    if (widen && use == IMG_DEPTH_RO) D.depth_widened++;
    // An unissued pass can gain a VS reader after a fragment-only draw.
    // No commands separate entries in one dependency, so extend the
    // original destination instead of chaining two barriers in the list.
    if (widen && st->rd_stage) {
        for (u32 i = 0; i < bl->nimg; i++) {
            VkImageMemoryBarrier2* b = &bl->img[i];
            if (b->image != img || b->newLayout != nl || b->subresourceRange.aspectMask != aspect) continue;
            b->dstStageMask |= dst_stage;
            b->dstAccessMask |= dst_access;
            st->rd_stage |= nrd_stage;
            return;
        }
    }
    bl->img[bl->nimg++] = (VkImageMemoryBarrier2){
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .srcStageMask = st->wr_stage | st->rd_stage,
        .srcAccessMask = st->wr_access,
        .dstStageMask = dst_stage,
        .dstAccessMask = dst_access,
        .oldLayout = st->layout,
        .newLayout = nl,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = img,
        .subresourceRange = {aspect, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS},
    };
    st->layout = nl;
    st->wr_stage = nwr_stage;
    st->wr_access = nwr_access;
    st->rd_stage = widen ? (st->rd_stage | nrd_stage) : nrd_stage;
}

static void img_use(BarList* bl, VkImage img, ImgState* st, VkImageAspectFlags aspect, ImgUse use) {
    img_use_cb(D.cb, bl, img, st, aspect, use);
}

static void vram_cache_invalidate(u64 a, u64 len);
static void vram_drain_pending_promotions(void);
static int vram_maybe_overlap(u64 a, u64 len);
static u32 fmt_bytes(VkFormat f);
static void tex_note_write(u64 a, u64 len);
static inline void vsh_static_epoch_bump(void);
static inline void vsh_frame_epoch_bump(void);
static inline void vsh_batch_epoch_bump(void);
static inline void vsh_dyn_epoch_bump(void);
static int vram_touch_vsh_idx(u16 idx, int is_span);

static __thread int g_holding;      // this thread is recording a draw (holds D.m)
static __thread int g_batch_depth;  // batch-scoped D.m nesting depth on d1 GPU thread
int d1_draw_ndma;                   // mirror of D.ndma (or g_pend.n when d1_split) for lock-free fast-path checks
u64 d1_draw_dma_lo = ~0ull, d1_draw_dma_hi = 0;  // mirror of active DMA [lo, hi) envelope for inline guards
static _Alignas(64) _Atomic u64 g_pend_done_seq;
static inline void draw_lock(void) {
    if (g_batch_depth) return;
    if (__builtin_expect(__atomic_load_n(&D.m_waiters, __ATOMIC_RELAXED) != 0, 0)) {
        pthread_mutex_lock(&D.present_gate);
        pthread_mutex_unlock(&D.present_gate);
    }
    pthread_mutex_lock(&D.m);
}
static inline void draw_unlock(void) { if (!g_batch_depth) pthread_mutex_unlock(&D.m); }
void d1_draw_batch_begin(void) { if (++g_batch_depth == 1) pthread_mutex_lock(&D.m); }
void d1_draw_batch_end(void) { if (--g_batch_depth == 0) pthread_mutex_unlock(&D.m); }
int d1_draw_has_waiters(void) { return __atomic_load_n(&D.m_waiters, __ATOMIC_RELAXED) != 0; }
// The GPU thread reads the clock several times a draw (timing stats, texture ages): the TSC
// (constant rate on every CPU d1native runs on) is a few times cheaper than clock_gettime.
static u64 now_ns(void) {
    static int init;
    static u64 scale32;
    static double ns_per_tick;
    if (__builtin_expect(!init, 0)) {
        u64 f = d1_tsc_freq();
        if (f > 1000000000ull) scale32 = (u64)(((unsigned __int128)1000000000ull << 32) / f);
        else ns_per_tick = f ? 1e9 / (double)f : 0;
        init = 1;
    }
    if (__builtin_expect(scale32 != 0, 1))
        return (u64)(((unsigned __int128)__builtin_ia32_rdtsc() * scale32) >> 32);
    if (ns_per_tick > 0) return (u64)((double)__builtin_ia32_rdtsc() * ns_per_tick);
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u64)t.tv_sec * 1000000000ull + t.tv_nsec;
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

// Timing and shadow modes both preserve normal pipeline creation and batching.
static int g_gpu_prof = -1;
enum { PROF_QUERY_BLOCK = 16 }; // passes per reset, not a limit on the batch
_Static_assert(GPU_PROF_MAX_PASSES % PROF_QUERY_BLOCK == 0, "whole query blocks");
enum { PROF_SAMPLE_STRIDE = 16 };
// One query pair per group across batch and frame boundaries. Vary the
// position so a repeating pass sequence cannot lock onto a fixed offset.
static int gpu_prof_sample(void) {
    static u32 index, position, state = 1;  // command thread, under the draw lock
    if (!index) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        position = state % PROF_SAMPLE_STRIDE;
    }
    int take = index == position;
    index = (index + 1) % PROF_SAMPLE_STRIDE;
    return take;
}
typedef struct {
    u64 ps_addr;
    u32 w, h;
    VkFormat fmt;
    u64 total_ns;
    u64 passes;
    u64 draws;
    PipeStats stats;
    ProfShaderStats sh_stats;
} GpuProfBucket;
static pthread_mutex_t g_prof_m = PTHREAD_MUTEX_INITIALIZER;
// Keep the active table dense for reporting. A half-full index bounds the
// probe even when every bucket is occupied. Only the profiler touches it.
enum { PROF_INDEX_SIZE = 2 * GPU_PROF_BUCKETS };
_Static_assert(!(PROF_INDEX_SIZE & (PROF_INDEX_SIZE - 1)) && GPU_PROF_BUCKETS <= UINT16_MAX,
               "power of two index with one-based entries");
static u16 g_prof_index[PROF_INDEX_SIZE];
static GpuProfBucket g_prof_tables[2][GPU_PROF_BUCKETS];
static GpuProfBucket* g_prof_tab = g_prof_tables[0];
enum { PROF_EMPTY, PROF_DEPTH, PROF_SINGLE_COLOR, PROF_MULTI_COLOR, PROF_CLASSES };
typedef struct {
    u64 ns[PROF_CLASSES], count[PROF_CLASSES];
} ProfClasses;
static ProfClasses g_prof_classes;
static int g_prof_nbuckets;
static u64 g_prof_other_ns, g_prof_other_passes, g_prof_other_draws;
static _Atomic u64 g_prof_full, g_prof_unread, g_prof_reversed;
static u64 g_prof_last_frame;

static const char* prof_fmt_name(VkFormat f) {
    switch (f) {
    case VK_FORMAT_R8_UNORM: return "R8";
    case VK_FORMAT_R8_SRGB: return "R8_SRGB";
    case VK_FORMAT_R16_SFLOAT: return "R16F";
    case VK_FORMAT_R8G8_UNORM: return "RG8";
    case VK_FORMAT_R16G16_UNORM: return "RG16";
    case VK_FORMAT_R16G16_SFLOAT: return "RG16F";
    case VK_FORMAT_R32_SFLOAT: return "R32F";
    case VK_FORMAT_R32G32_SFLOAT: return "RG32F";
    case VK_FORMAT_B10G11R11_UFLOAT_PACK32: return "R11G11B10F";
    case VK_FORMAT_A2B10G10R10_UNORM_PACK32: return "RGB10A2";
    case VK_FORMAT_R8G8B8A8_UNORM: return "RGBA8";
    case VK_FORMAT_R8G8B8A8_SRGB: return "RGBA8_SRGB";
    case VK_FORMAT_R16G16B16A16_UNORM: return "RGBA16";
    case VK_FORMAT_R16G16B16A16_SFLOAT: return "RGBA16F";
    case VK_FORMAT_R32G32B32A32_SFLOAT: return "RGBA32F";
    case VK_FORMAT_D32_SFLOAT: return "D32F";
    case VK_FORMAT_D32_SFLOAT_S8_UINT: return "D32S8";
    default: return "?";
    }
}

static int gpu_prof_opt(void) {
    if (__builtin_expect(g_gpu_prof < 0, 0)) {
        g_gpu_prof = d1vk_profile_mode();
        if (g_gpu_prof == GPU_PROF_ALL)
            d1_log("[draw] D1_GPU_PROF=1: per-pass Vulkan timestamp profiler enabled (takes precedence over D1_SHADOW_PROF)");
        else if (g_gpu_prof == GPU_PROF_TIMING)
            d1_log("[draw] D1_GPU_PROF=timing: per-pass completion timestamps with normal pipeline creation");
        else if (g_gpu_prof == GPU_PROF_SAMPLE)
            d1_log("[draw] D1_GPU_PROF=sample: completion timestamps for one in %d passes", PROF_SAMPLE_STRIDE);
        else if (g_gpu_prof == GPU_PROF_SHADOW)
            d1_log("[draw] D1_SHADOW_PROF=1: directional depth Vulkan timestamps enabled");
    }
    return g_gpu_prof;
}

static inline unsigned gpu_prof_hash(u64 shader, u32 w, u32 h, VkFormat fmt) {
    u64 key = shader ^ ((u64)w << 32 | h) ^ (u64)fmt * 0x9e3779b97f4a7c15ull;
    return (unsigned)(((key ^ (key >> 29)) * 0xbf58476d1ce4e5b9ull) >> 32) & (PROF_INDEX_SIZE - 1);
}

static void gpu_prof_accum(u64 ps_addr, u32 w, u32 h, VkFormat fmt, u64 ns, u32 draws,
                           const PipeStats* st, const ProfShaderStats* sh) {
    unsigned slot = gpu_prof_hash(ps_addr, w, h, fmt);
    while (g_prof_index[slot]) {
        GpuProfBucket* b = &g_prof_tab[g_prof_index[slot] - 1];
        if (b->ps_addr == ps_addr && b->w == w && b->h == h && b->fmt == fmt) {
            b->total_ns += ns;
            b->passes++;
            b->draws += draws;
            if (!b->stats.valid && st && st->valid) b->stats = *st;
            if (!b->sh_stats.valid && sh && sh->valid) b->sh_stats = *sh;
            return;
        }
        slot = (slot + 1) & (PROF_INDEX_SIZE - 1);
    }
    if (g_prof_nbuckets < GPU_PROF_BUCKETS) {
        g_prof_tab[g_prof_nbuckets++] = (GpuProfBucket){
            ps_addr, w, h, fmt, ns, 1, draws,
            st ? *st : (PipeStats){0}, sh ? *sh : (ProfShaderStats){0}};
        g_prof_index[slot] = (u16)g_prof_nbuckets;
    } else {
        g_prof_other_ns += ns;
        g_prof_other_passes++;
        g_prof_other_draws += draws;
    }
}

// The caller holds g_prof_m. Reports are serialized by g_summary_lock, so
// the previous table can be sorted after releasing the command thread.
static GpuProfBucket* gpu_prof_swap(void) {
    GpuProfBucket* retired = g_prof_tab;
    g_prof_tab = retired == g_prof_tables[0] ? g_prof_tables[1] : g_prof_tables[0];
    g_prof_nbuckets = 0;
    memset(g_prof_index, 0, sizeof g_prof_index);
    return retired;
}

static __attribute__((noinline)) void gpu_prof_retire(Slot* sl) {
    int n = sl->nprof;
    if (n <= 0 || !sl->prof_qp || !sl->prof_pass) return;
    if (n > GPU_PROF_MAX_PASSES) n = GPU_PROF_MAX_PASSES;
    u32 nq = (u32)n * 2u;
    u64 ts[GPU_PROF_MAX_PASSES * 2];
    if (vkGetQueryPoolResults(D.dev, sl->prof_qp, 0, nq, (size_t)nq * sizeof(u64), ts, sizeof(u64),
                              VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) {
        atomic_fetch_add_explicit(&g_prof_unread, n, memory_order_relaxed);
        return;
    }
    pthread_mutex_lock(&g_prof_m);
    for (int i = 0; i < n; i++) {
        u64 t0 = ts[i * 2], t1 = ts[i * 2 + 1];
        if (t1 < t0) {
            atomic_fetch_add_explicit(&g_prof_reversed, 1, memory_order_relaxed);
            continue;
        }
        u64 ns = (u64)((double)(t1 - t0) * D.ts_period);
        const GpuProfPass* pp = &sl->prof_pass[i];
        // Count individual passes before combining by first shader, even
        // when a new key would overflow the per-shader table.
        unsigned group = !pp->draws ? PROF_EMPTY : !pp->n_col ? PROF_DEPTH :
                         pp->draws == 1 ? PROF_SINGLE_COLOR : PROF_MULTI_COLOR;
        g_prof_classes.ns[group] += ns;
        g_prof_classes.count[group]++;
        u32 w = pp->col0_w ? pp->col0_w : pp->dep_w;
        u32 h = pp->col0_h ? pp->col0_h : pp->dep_h;
        VkFormat fmt = pp->col0_w ? pp->col0_fmt
                                  : (pp->has_dep ? (D.dfmt ? D.dfmt : VK_FORMAT_D32_SFLOAT) : VK_FORMAT_UNDEFINED);
        gpu_prof_accum(pp->ps_addr, w, h, fmt, ns, pp->draws, &pp->stats, &pp->sh_stats);
    }
    pthread_mutex_unlock(&g_prof_m);
}

static int stage_create(TexStage* stage, u64 bytes) {
    VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, bytes,
                             VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_SHARING_MODE_EXCLUSIVE};
    VkBuffer buf;
    if (vkCreateBuffer(D.dev, &bi, NULL, &buf)) return 0;
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(D.dev, buf, &mr);
    u32 type = d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, type};
    VkDeviceMemory mem;
    if (type == ~0u || vkAllocateMemory(D.dev, &ai, NULL, &mem)) {
        vkDestroyBuffer(D.dev, buf, NULL);
        return 0;
    }
    void* map;
    if (vkBindBufferMemory(D.dev, buf, mem, 0) || vkMapMemory(D.dev, mem, 0, bytes, 0, &map)) {
        vkDestroyBuffer(D.dev, buf, NULL);
        vkFreeMemory(D.dev, mem, NULL);
        return 0;
    }
    *stage = (TexStage){.buf = buf, .mem = mem, .map = map, .capacity = bytes};
    return 1;
}

#define STAGE_SPILL_IDLE_NS 5000000000ull

static void stage_destroy_page(TexStage* page) {
    vkUnmapMemory(D.dev, page->mem);
    vkDestroyBuffer(D.dev, page->buf, NULL);
    vkFreeMemory(D.dev, page->mem, NULL);
    free(page);
}

static void stage_reap_spill(u64 now, u64 max_idle_ns) {
    TexStage** pp = &D.spill_free;
    while (*pp) {
        TexStage* page = *pp;
        if (!max_idle_ns || now < page->idle_ns || now - page->idle_ns >= max_idle_ns) {
            *pp = page->next;
            D.spill_pool_bytes -= page->capacity;
            stage_destroy_page(page);
        } else {
            pp = &page->next;
        }
    }
}

// Only a signalled fence or this queue's completed timeline can release bytes.
static void stage_retire(Slot* sl) {
    if (sl->ts_end > D.ts_read) D.ts_read = sl->ts_end;
    sl->ts_end = 0;
    while (sl->spill) {
        TexStage* page = sl->spill;
        sl->spill = page->next;
        D.spill_capacity -= page->capacity;
        page->used = 0;
        page->idle_ns = D.now;
        page->next = D.spill_free;
        D.spill_free = page;
        D.spill_pool_bytes += page->capacity;
    }
}

// Caller holds D.m and has observed this slot's fence signalled.
static void slot_recycle(Slot* sl) {
    if (sl->timed) {
        u64 ts[2];
        if (vkGetQueryPoolResults(D.dev, sl->qp, 0, 2, sizeof ts, ts, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS && ts[1] > ts[0])
            atomic_fetch_add_explicit(&D.gpu_ns, (u64)((ts[1] - ts[0]) * D.ts_period), memory_order_relaxed);
    }
    if (__builtin_expect(sl->nprof > 0, 0)) gpu_prof_retire(sl);
    sl->nprof = 0;
    vkResetFences(D.dev, 1, &sl->fence);
    vkResetCommandPool(D.dev, sl->pool, 0);
    if (sl->ds_used > 0) {
        vkResetDescriptorPool(D.dev, sl->dpool, 0);
        sl->ds_used = 0;
    }
    if (sl->cs_ds_used > 0 && sl->cs_dpool) {
        vkResetDescriptorPool(D.dev, sl->cs_dpool, 0);
        sl->cs_ds_used = 0;
    }
    stage_retire(sl);
    if (sl->tl > D.retired_tl) D.retired_tl = sl->tl;
    for (int i = 0; i < sl->ngarbage; i++) {
        if (sl->garbage[i].view) vkDestroyImageView(D.dev, sl->garbage[i].view, NULL);
        if (sl->garbage[i].img) vkDestroyImage(D.dev, sl->garbage[i].img, NULL);
        if (sl->garbage[i].mem.mem) img_mem_free(&sl->garbage[i].mem);
    }
    sl->ngarbage = 0;
    sl->tex_cb_open = 0;
    sl->pending = 0;
}
static void slot_retire(Slot* sl) {
    if (!sl->pending) return;
    u64 t0 = now_ns();
    u64 ws0 = d1_ws_now();
    VkResult r = vkWaitForFences(D.dev, 1, &sl->fence, 1, 2000000000ull);
    d1_ws_add("batch slot fence", (u64)__builtin_return_address(0), ws0);
    if (r == VK_TIMEOUT) { hang_report(sl, "slot reuse"); r = vkWaitForFences(D.dev, 1, &sl->fence, 1, 8000000000ull); }
    { u64 dt = now_ns() - t0; D.wait_ns += dt; D.w_slot += dt; if (g_holding) D.w_draw += dt; }
    if (r) { d1_log("[draw] the GPU did not finish a batch (%d); rendering stops", r); sl->nprof = 0; D.ok = 0; D.ce_fast_track = 0; draw_caches_reset(); return; }
    slot_recycle(sl);
}
static int any_pending(void) {
    for (int i = 0; i < NSLOT; i++) if (D.slot[i].pending) return 1;
    return 0;
}
static void wait_idle_locked(void) {
    for (int i = 0; i < NSLOT; i++) slot_retire(&D.slot[(D.cur + i) % NSLOT]);
    if (!D.recording) {
        D.ts_read = D.ts_write;
        D.ndma = 0;
        D.dma_lo = ~0ull; D.dma_hi = 0;
        if (!d1_split) { d1_draw_ndma = 0; d1_draw_dma_lo = ~0ull; d1_draw_dma_hi = 0; }
        if (D.dma_seq > D.pend_done_pub) {
            D.pend_done_pub = D.dma_seq;
            atomic_store_explicit(&g_pend_done_seq, D.dma_seq, memory_order_release);
        }
        memset(D.dma_bd, 0, sizeof D.dma_bd); memset(D.dma_ba, 0, sizeof D.dma_ba); D.dma_big = 0;
        D.buf_wr_stage = 0; D.buf_wr_access = 0; D.buf_rd_stage = 0;
        D.nplab = 0;
        D.plab_lo = ~0ull;
        D.plab_hi = 0;
        D.label_wr_pending = 0;
        D.ndma_burst = 0;
        D.prof_idx = -1;
    }
}

static void dma_prune(void);
static void wb_watch_activate_pending(void);
static u64 g_vsh_last_fid, g_vsh_last_mgen;
static int g_dyn_ok;  // the dynamic-state cache below is valid for the command buffer
static void begin_batch_ex(int continuation) {
    if (D.recording) return;
    u64 tb0 = now_ns();
    D.now = tb0;
    {
        u64 cur_fid = atomic_load_explicit(&D.frame_id, memory_order_relaxed);
        if (cur_fid != g_vsh_last_fid) {
            g_vsh_last_fid = cur_fid;
            vsh_frame_epoch_bump();
        }
        u64 cur_mgen = d1_mem_maps_gen();
        if (__builtin_expect(cur_mgen != g_vsh_last_mgen, 0)) {
            g_vsh_last_mgen = cur_mgen;
            vsh_static_epoch_bump();
        }
        vsh_batch_epoch_bump();
    }
    Slot* sl = &D.slot[D.cur];
    if (continuation && sl->pending) slot_recycle(sl); // fence polled under this same draw lock
    else slot_retire(sl);
    if (!D.ok) return;
    if (D.ndma) dma_prune();
    wb_watch_activate_pending();
    D.cb = sl->cb; D.pool = sl->pool; D.fence = sl->fence;
    sl->tex_cb_open = 0;
    D.nplab = 0;
    D.plab_lo = ~0ull;
    D.plab_hi = 0;
    D.label_wr_pending = 0;
    D.ndma_burst = 0;
    D.prof_idx = -1;
    sl->nprof = 0;
    D.last_pipe = VK_NULL_HANDLE;
    D.last_bound_set = VK_NULL_HANDLE;
    D.last_ibuf = VK_NULL_HANDLE;
    D.last_ioff = 0;
    D.last_itype = VK_INDEX_TYPE_UINT16;
    sl->first_draw = D.draws; sl->ndraw = 0; sl->big_n = 0;
    D.up_off = (u32)D.cur * SLOT_UPLOAD;
    D.up_end = D.up_off + SLOT_UPLOAD;
    if (d1_split) {
        D.sh_base = (u32)(D.cur + 1) * SLOT_SHADOW - REC_SHADOW_TAIL;
        D.sh_off = D.sh_base;
        D.sh_end = (u32)(D.cur + 1) * SLOT_SHADOW;
    } else {
        D.sh_base = (u32)D.cur * SLOT_SHADOW;
        D.sh_off = D.sh_base;
        D.sh_end = D.sh_base + SLOT_SHADOW;
    }
    for (int i = 0; i < MAX_ACTIVE; i++)  // copies in this slot's space are about to be overwritten
        if (D.act[i].len && D.act[i].slot == D.cur) D.act[i].slot = -1;  // dead: found, but not used
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    vkBeginCommandBuffer(D.cb, &bi);
    // An early split continues the same logical batch, including its already
    // ordered page table upload. Never start a new import or idle the device
    // for it. Only split if the mapping generation still matches.
    if (!continuation) {
        if (D.first_open) {
            d1_gpu_pages(&D.first_pages);
            D.first_due_ns = tb0 + D.first_budget_ns;
        }
        pthread_mutex_lock(d1vk_lock());
        d1vk_sync_memory_cb(D.cb);
        pthread_mutex_unlock(d1vk_lock());
    }
    g_dyn_ok = 0;
    __atomic_store_n(&D.recording, 1, __ATOMIC_RELEASE);
    D.rendering = 0;
    D.pass_col_general_mask = 0;
    D.pass_col_dirty_mask = 0;
    D.pass_col_sampled_mask = 0;
    D.pass_dep_dirty = 0;
    D.pass_dep_sampled = 0;
    memset(D.pass_color, 0, sizeof D.pass_color);
    D.pass_depth = NULL;
    sl->timed = D.tsok;
    if (D.tsok) {
        vkCmdResetQueryPool(D.cb, sl->qp, 0, 2);
        vkCmdWriteTimestamp(D.cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, sl->qp, 0);
    }
    if (__builtin_expect(g_gpu_prof == GPU_PROF_ALL && sl->prof_qp, 0))
        vkCmdResetQueryPool(D.cb, sl->prof_qp, 0, GPU_PROF_MAX_PASSES * 2);
    vram_drain_pending_promotions();
    D.bb_ns += now_ns() - tb0;
}
static void begin_batch(void) { begin_batch_ex(0); }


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
static ImgState g_dtmp_state;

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
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, find_host_cached_mem(mr.memoryTypeBits)};
    if (vkAllocateMemory(D.dev, &ai, NULL, &d->mem)) { vkDestroyBuffer(D.dev, d->buf, NULL); return -1; }
    vkBindBufferMemory(D.dev, d->buf, d->mem, 0);
    if (vkMapMemory(D.dev, d->mem, 0, VK_WHOLE_SIZE, 0, &d->map)) return -1;
    return 0;
}

// call right after the pass's rendering has ended
static void dump_pass_targets(void) {
    if (!d1_capture_active || !d1_capture_active() || g_ndump >= MAX_DUMPS) return;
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
        g_dtmp_state = (ImgState){0};
    }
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
            BarList bl = {0};
            img_use(&bl, t->img, &t->state, dep_aspect(t), IMG_XFER_SRC);
            bar_flush(&bl);
            t->rec_batch = D.flushes + 1;
            VkBufferImageCopy c = {0, 0, 0, {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1}, {0, 0, 0}, {t->w, t->h, 1}};
            vkCmdCopyImageToBuffer(D.cb, t->img, t->state.layout, d->buf, 1, &c);
            if (d->stencil) {  // the stencil after it, one byte per pixel
                VkBufferImageCopy sc = {(VkDeviceSize)t->w * t->h * 4, 0, 0, {VK_IMAGE_ASPECT_STENCIL_BIT, 0, 0, 1}, {0, 0, 0}, {t->w, t->h, 1}};
                vkCmdCopyImageToBuffer(D.cb, t->img, t->state.layout, d->buf, 1, &sc);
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
            BarList bl = {0};
            img_use(&bl, t->img, &t->state, VK_IMAGE_ASPECT_COLOR_BIT, IMG_XFER_SRC);
            img_use(&bl, g_dtmp, &g_dtmp_state, VK_IMAGE_ASPECT_COLOR_BIT, IMG_XFER_DST);
            bar_flush(&bl);
            t->rec_batch = D.flushes + 1;
            VkImageBlit b = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{0, 0, 0}, {(s32)t->w, (s32)t->h, 1}},
                             {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{0, 0, 0}, {(s32)w, (s32)h, 1}}};
            vkCmdBlitImage(D.cb, t->img, t->state.layout, g_dtmp, g_dtmp_state.layout, 1, &b, VK_FILTER_NEAREST);
            BarList bl2 = {0};
            img_use(&bl2, g_dtmp, &g_dtmp_state, VK_IMAGE_ASPECT_COLOR_BIT, IMG_XFER_SRC);
            bar_flush(&bl2);
            VkBufferImageCopy c = {0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {w, h, 1}};
            vkCmdCopyImageToBuffer(D.cb, g_dtmp, g_dtmp_state.layout, d->buf, 1, &c);
        }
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

// Consumer & producer tracker for linear (tile == 8) RT writeback targets.
#define WB_WATCH_MAX 8
typedef struct {
    u64 addr, end;
    u32 w, h, pitch;
    VkFormat fmt;
    u64 vs_addr, ps_addr;
    u32 draws_in_pass;
    u64 wb_count;
    u64 v_reads;          // total V# + flat reads (kept for flat_cache_test.c)
    u64 v_reads_direct;   // confirmed allow_vram==1 direct-BDA V# reads
    u64 v_reads_other;    // flat_gather CPU reads or non-direct V# reads (disqualifies vram_only)
    u64 t_reads;
    u64 dma_reads;
    u64 tex_ram_reads;
    VkBuffer vram_buf;
    VkDeviceMemory vram_mem;
    u64 vram_dev, vram_size;
    u8 vram_only;         // 1 when writebacks target DEVICE_LOCAL vram_buf instead of host RAM
    u8 vram_dirty;        // 1 when latest contents live only in vram_buf (not yet copied to host RAM)
    u8 vram_demoted;      // 1 if a host/DMA/non-direct consumer required host RAM
    u8 skip_logged;
} WbWatch;
static WbWatch g_wb_watch[WB_WATCH_MAX];
static int g_nwb_watch;
static u32 g_wb_mode_gen;
static u64 g_wb_lo = ~0ull, g_wb_hi;
static inline u8 wb_watch_state_key(void) {
    return (u8)(((g_wb_mode_gen & 15u) << 4) | ((u32)g_nwb_watch & 15u));
}

static int vram_writeback_opt(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("D1_VRAM_WRITEBACK");
        on = !(e && *e && !strcmp(e, "0"));
        if (!on) d1_log("[draw] D1_VRAM_WRITEBACK=0: routing linear V# writebacks to host RAM");
    }
    return on;
}

static void (*g_wb_sync_fn)(void);
static void wb_watch_sync_host_for_read(void);

static int wb_watch_ensure_vram(WbWatch* w, u64 len) {
    if (w->vram_buf && w->vram_size >= len && w->vram_dev) {
        if (d1_split && D.sh_res_hi > D.sh_from) return -1;
        w->vram_only = 1;
        g_wb_mode_gen++;
        vsh_static_epoch_bump();
        vsh_frame_epoch_bump();
        return 0;
    }
    if (!D.dev || !len) return -1;
    VkBufferCreateInfo bi = {
        VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, len,
        VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VK_SHARING_MODE_EXCLUSIVE,
    };
    VkBuffer buf = VK_NULL_HANDLE;
    if (vkCreateBuffer(D.dev, &bi, NULL, &buf) != VK_SUCCESS) return -1;
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(D.dev, buf, &mr);
    u32 mt = d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VkMemoryAllocateFlagsInfo af = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, NULL,
                                    VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, 0};
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &af, mr.size, mt};
    VkDeviceMemory mem = VK_NULL_HANDLE;
    if (mt == ~0u || vkAllocateMemory(D.dev, &ai, NULL, &mem) != VK_SUCCESS ||
        vkBindBufferMemory(D.dev, buf, mem, 0) != VK_SUCCESS) {
        vkDestroyBuffer(D.dev, buf, NULL);
        if (mem) vkFreeMemory(D.dev, mem, NULL);
        return -1;
    }
    VkBufferDeviceAddressInfo da = {VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, NULL, buf};
    u64 dev = vkGetBufferDeviceAddress(D.dev, &da);
    if (!dev || (dev & 3) || dev + len <= dev || dev + len >= (1ull << 47)) {
        vkDestroyBuffer(D.dev, buf, NULL);
        vkFreeMemory(D.dev, mem, NULL);
        return -1;
    }
    w->vram_buf = buf;
    w->vram_mem = mem;
    w->vram_dev = dev;
    w->vram_size = len;
    if (d1_split && D.sh_res_hi > D.sh_from) {
        // Defer activation until the next batch boundary (begin_batch_ex) so no already-resolved
        // reader-side flat block in the current batch reads stale host RAM.
        d1_log("[draw] allocated DEVICE_LOCAL VRAM mirror for linear writeback 0x%lx %ux%u (%lu KB; activating next batch)",
               w->addr, w->w, w->h, len >> 10);
        return -1;
    }
    w->vram_only = 1;
    g_wb_mode_gen++;
    vsh_static_epoch_bump();
    vsh_frame_epoch_bump();
    d1_log("[draw] routing linear writeback 0x%lx %ux%u (%lu KB) to DEVICE_LOCAL VRAM (D1_VRAM_WRITEBACK=0 to disable)",
           w->addr, w->w, w->h, len >> 10);
    return 0;
}

static void end_rendering(void);
static void wb_watch_demote_one(int idx) {
    WbWatch* w = &g_wb_watch[idx];
    __atomic_store_n(&w->vram_demoted, 1, __ATOMIC_RELEASE);
    if (!w->vram_only) return;
    w->vram_only = 0;
    g_wb_mode_gen++;
    vsh_static_epoch_bump();
    vsh_frame_epoch_bump();
    if (D.sh_res_hi > D.sh_vram_inv_hi) D.sh_vram_inv_hi = D.sh_res_hi;
    if (w->vram_dirty && w->vram_buf && w->vram_size && D.recording && g_holding) {
        VkBuffer gb = VK_NULL_HANDLE;
        u64 go = 0;
        if (d1_vk_guest_buffer(w->addr, w->vram_size, &gb, &go) == 0) {
            end_rendering();
            BarList bl = {0};
            bar_add_mem(&bl, VK_PIPELINE_STAGE_2_COPY_BIT | D.buf_wr_stage,
                        VK_ACCESS_2_TRANSFER_WRITE_BIT | D.buf_wr_access,
                        VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT);
            bar_flush(&bl);
            VkBufferCopy cp = {0, go, w->vram_size};
            vkCmdCopyBuffer(D.cb, w->vram_buf, gb, 1, &cp);
            tex_note_write(w->addr, w->vram_size);
            vram_cache_invalidate(w->addr, w->vram_size);
            if (D.nwr < MAX_WRITES) { D.wr[D.nwr].a = w->addr; D.wr[D.nwr].b = w->addr + w->vram_size; D.nwr++; }
            D.buf_wr_stage |= VK_PIPELINE_STAGE_2_COPY_BIT;
            D.buf_wr_access |= VK_ACCESS_2_TRANSFER_WRITE_BIT;
            w->vram_dirty = 0;
        }
    }
    d1_log("[draw] demoted linear writeback 0x%lx %ux%u back to host RAM", w->addr, w->w, w->h);
}

static void wb_watch_activate_pending(void) {
    int nw = __atomic_load_n(&g_nwb_watch, __ATOMIC_ACQUIRE);
    for (int wi = 0; wi < nw; wi++) {
        WbWatch* w = &g_wb_watch[wi];
        if (w->vram_buf && !w->vram_only && !__atomic_load_n(&w->vram_demoted, __ATOMIC_ACQUIRE)) {
            w->vram_only = 1;
            g_wb_mode_gen++;
            vsh_static_epoch_bump();
            vsh_frame_epoch_bump();
        }
    }
}

static void wb_watch_drain_demotions(void) {
    int n = __atomic_load_n(&g_nwb_watch, __ATOMIC_ACQUIRE);
    for (int i = 0; i < n; i++) {
        if (g_wb_watch[i].vram_only && __atomic_load_n(&g_wb_watch[i].vram_demoted, __ATOMIC_ACQUIRE))
            wb_watch_demote_one(i);
    }
}

static void wb_watch_sync_host_for_read(void) {
    int locked = g_holding || g_batch_depth;
    if (!locked) { draw_lock(); g_holding = 1; }
    begin_batch();
    wb_watch_drain_demotions();
    flush_locked();
    if (!locked) { g_holding = 0; draw_unlock(); }
}

static void wb_watch_hit(u64 base, u64 bytes, int kind) {
    int n = __atomic_load_n(&g_nwb_watch, __ATOMIC_ACQUIRE);
    u64 end = bytes ? base + bytes : base + 1;
    if (end < base) end = ~0ull;
    for (int i = 0; i < n; i++) {
        if (base < g_wb_watch[i].end && end > g_wb_watch[i].addr) {
            if (kind == 0) {
                __atomic_fetch_add(&g_wb_watch[i].v_reads, 1, __ATOMIC_RELAXED);
                __atomic_fetch_add(&g_wb_watch[i].v_reads_direct, 1, __ATOMIC_RELAXED);
            } else if (kind == 4) {
                __atomic_fetch_add(&g_wb_watch[i].v_reads, 1, __ATOMIC_RELAXED);
                __atomic_fetch_add(&g_wb_watch[i].v_reads_other, 1, __ATOMIC_RELAXED);
                __atomic_store_n(&g_wb_watch[i].vram_demoted, 1, __ATOMIC_RELEASE);
            } else if (kind == 1) {
                __atomic_fetch_add(&g_wb_watch[i].t_reads, 1, __ATOMIC_RELAXED);
            } else if (kind == 2) {
                __atomic_fetch_add(&g_wb_watch[i].dma_reads, 1, __ATOMIC_RELAXED);
                __atomic_store_n(&g_wb_watch[i].vram_demoted, 1, __ATOMIC_RELEASE);
            } else {
                __atomic_fetch_add(&g_wb_watch[i].tex_ram_reads, 1, __ATOMIC_RELAXED);
                __atomic_store_n(&g_wb_watch[i].vram_demoted, 1, __ATOMIC_RELEASE);
            }
        }
    }
}
static inline void wb_watch_check(u64 base, u64 bytes, int kind) {
    if (__builtin_expect(g_nwb_watch && base < g_wb_hi && base + bytes > g_wb_lo, 0))
        wb_watch_hit(base, bytes, kind);
}
static inline void wb_watch_check_vsharp(u64 base, u64 bytes) {
    wb_watch_check(base, bytes, 0);
}
static inline int wb_watch_needs_t_probe(u64 base, u64 bytes) {
    int n = __atomic_load_n(&g_nwb_watch, __ATOMIC_ACQUIRE);
    u64 end = bytes ? base + bytes : base + 1;
    if (end < base) end = ~0ull;
    for (int i = 0; i < n; i++) {
        if (base < g_wb_watch[i].end && end > g_wb_watch[i].addr &&
            __atomic_load_n(&g_wb_watch[i].t_reads, __ATOMIC_RELAXED) < 4)
            return 1;
    }
    return 0;
}

static int all_writeback_opt(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("D1_ALL_WRITEBACK");
        on = e && *e && strcmp(e, "0");
        if (on) d1_log("[draw] D1_ALL_WRITEBACK=1: forcing all linear RT writebacks");
    }
    return on;
}

static int sync_labels_opt(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("D1_SYNC_LABELS");
        on = e && *e && strcmp(e, "0");
        if (on) d1_log("[draw] D1_SYNC_LABELS=1: fence labels end the render pass and flush immediately");
    }
    return on;
}

static inline int plab_overlap(u64 a, u64 len) {
    if (__builtin_expect(!D.nplab || !len, 1)) return 0;
    u64 end = a + len;
    if (end < a) end = ~0ull;
    if (__builtin_expect(a >= D.plab_hi || end <= D.plab_lo, 1)) return 0;
    for (int i = 0; i < D.nplab; i++)
        if (a < D.plab[i].addr + D.plab[i].len && D.plab[i].addr < end) return 1;
    return 0;
}

// Drain deferred GPU fence labels with ONE synchronization2 barrier followed by back-to-back
// vkCmdUpdateBuffer calls (all entries in D.plab[] are pairwise disjoint). Must be called only
// when !D.rendering. Does NOT set D.buf_wr_stage so subsequent draws do not pay a COPY -> SHADER
// barrier; D.label_wr_pending orders any later transfer/CP/writeback command against these writes.
static void flush_pending_labels(void) {
    if (!D.nplab) return;
    BarList bl = {0};
    VkPipelineStageFlags2 src_stage = VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT |
                                      VK_PIPELINE_STAGE_2_COPY_BIT |
                                      D.buf_wr_stage | D.buf_rd_stage;
    VkAccessFlags2 src_access = VK_ACCESS_2_TRANSFER_WRITE_BIT | D.buf_wr_access;
    bar_add_mem(&bl, src_stage, src_access,
                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    bar_flush(&bl);
    for (int i = 0; i < D.nplab; i++) {
        const PendingLabel* p = &D.plab[i];
        vkCmdUpdateBuffer(D.cb, p->buf, p->off, p->len, p->data);
    }
    D.nplab = 0;
    D.plab_lo = ~0ull;
    D.plab_hi = 0;
    D.label_flushes++;
    D.label_wr_pending = 1;
    D.ndma_burst = 0;
}

// Flush coalesced linear (tile 8) color RT writebacks once per render pass.
static void flush_writebacks(void) {
    if (!D.nwb) return;
    int cap = d1_capture_active && d1_capture_active();
    int force_all = all_writeback_opt();
    struct { Target* t; VkBuffer gb; u64 go, len, vs_addr, ps_addr; u32 pitch, draws_in_pass; int watch_idx, is_vram; } jobs[16];
    int nj = 0;
    for (int i = 0; i < D.nwb; i++) {
        Target* t = D.wb_list[i];
        u32 pitch = t->wb_pitch, draws_in_pass = t->wb_draws;
        u64 vs_addr = t->wb_vs, ps_addr = t->wb_ps;
        t->wb_dirty = 0;
        t->wb_draws = 0;
        u32 bpp = fmt_bytes(t->fmt);
        if (!bpp || pitch < t->w || !t->h) continue;
        u64 len = (u64)pitch * (t->h - 1) * bpp + (u64)t->w * bpp;
        int found = -1;
        for (int k = 0; k < g_nwb_watch; k++) {
            if (g_wb_watch[k].addr == t->addr && g_wb_watch[k].w == t->w && g_wb_watch[k].h == t->h &&
                g_wb_watch[k].fmt == t->fmt && g_wb_watch[k].pitch == pitch) {
                found = k;
                break;
            }
        }
        int use_vram = 0;
        if (found >= 0 && !force_all && !cap) {
            WbWatch* w = &g_wb_watch[found];
            u64 tr = __atomic_load_n(&w->t_reads, __ATOMIC_RELAXED);
            u64 vr = __atomic_load_n(&w->v_reads, __ATOMIC_RELAXED);
            u64 vd = __atomic_load_n(&w->v_reads_direct, __ATOMIC_RELAXED);
            u64 vo = __atomic_load_n(&w->v_reads_other, __ATOMIC_RELAXED);
            u64 dr = __atomic_load_n(&w->dma_reads, __ATOMIC_RELAXED);
            u64 rr = __atomic_load_n(&w->tex_ram_reads, __ATOMIC_RELAXED);
            if (tr >= 4 && vr == 0 && dr == 0 && rr == 0) {
                if (!w->skip_logged) {
                    w->skip_logged = 1;
                    d1_log("[draw] skipping GPU-T#-only linear writeback for 0x%lx %ux%u (%lu KB; D1_ALL_WRITEBACK=1 to force)",
                           t->addr, t->w, t->h, len >> 10);
                }
                D.wb_skipped_gpu_tex++;
                D.wb_skipped_bytes += len;
                continue;
            }
            if (D.direct_vsharp_on && vram_writeback_opt() && !__atomic_load_n(&w->vram_demoted, __ATOMIC_ACQUIRE) &&
                vd >= 4 && vo == 0 && dr == 0 && rr == 0) {
                if (w->vram_only || wb_watch_ensure_vram(w, len) == 0) use_vram = 1;
            } else if (w->vram_only && __atomic_load_n(&w->vram_demoted, __ATOMIC_ACQUIRE)) {
                wb_watch_demote_one(found);
            }
        }
        VkBuffer gb; u64 go;
        if (use_vram) {
            gb = g_wb_watch[found].vram_buf;
            go = 0;
        } else {
            if (d1_vk_guest_buffer(t->addr, len, &gb, &go)) continue;
        }
        jobs[nj++] = (typeof(jobs[0])){t, gb, go, len, vs_addr, ps_addr, pitch, draws_in_pass, found, use_vram};
    }
    D.nwb = 0;
    if (!nj) return;
    if (D.nplab) {
        for (int i = 0; i < nj; i++) {
            if (!jobs[i].is_vram && plab_overlap(jobs[i].t->addr, jobs[i].len)) {
                flush_pending_labels();
                break;
            }
        }
    }
    BarList bl = {0};
    if (D.buf_wr_stage || D.buf_rd_stage || D.label_wr_pending) {
        VkPipelineStageFlags2 ss = D.buf_wr_stage | D.buf_rd_stage |
                                   (D.label_wr_pending ? VK_PIPELINE_STAGE_2_COPY_BIT : 0);
        VkAccessFlags2 sa = D.buf_wr_access |
                            (D.label_wr_pending ? VK_ACCESS_2_TRANSFER_WRITE_BIT : 0);
        bar_add_mem(&bl, ss, sa,
                    VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        D.buf_wr_stage = 0; D.buf_wr_access = 0; D.buf_rd_stage = 0;
        D.label_wr_pending = 0;
    }
    for (int i = 0; i < nj; i++) {
        img_use(&bl, jobs[i].t->img, &jobs[i].t->state, VK_IMAGE_ASPECT_COLOR_BIT, IMG_COPY_SRC);
        jobs[i].t->rec_batch = D.flushes + 1;
    }
    bar_flush(&bl);
    for (int i = 0; i < nj; i++) {
        Target* t = jobs[i].t;
        int found = jobs[i].watch_idx;
        if (found >= 0) {
            g_wb_watch[found].wb_count++;
        } else if (g_nwb_watch < WB_WATCH_MAX) {
            int idx = g_nwb_watch;
            u64 end = t->addr + jobs[i].len;
            g_wb_watch[idx] = (WbWatch){
                .addr = t->addr, .end = end,
                .w = t->w, .h = t->h, .pitch = jobs[i].pitch, .fmt = t->fmt,
                .vs_addr = jobs[i].vs_addr, .ps_addr = jobs[i].ps_addr,
                .draws_in_pass = jobs[i].draws_in_pass,
                .wb_count = 1,
            };
            if (t->addr < g_wb_lo) __atomic_store_n(&g_wb_lo, t->addr, __ATOMIC_RELAXED);
            if (end > g_wb_hi) __atomic_store_n(&g_wb_hi, end, __ATOMIC_RELAXED);
            __atomic_store_n(&g_nwb_watch, idx + 1, __ATOMIC_RELEASE);
            vsh_static_epoch_bump();
            vsh_frame_epoch_bump();
            d1_log("[draw] linear writeback target: 0x%lx %ux%u pitch %u fmt %u (%lu KB) VS 0x%lx PS 0x%lx (%u draws)",
                   t->addr, t->w, t->h, jobs[i].pitch, (u32)t->fmt, jobs[i].len >> 10,
                   jobs[i].vs_addr, jobs[i].ps_addr, jobs[i].draws_in_pass);
        }
        VkBufferImageCopy c = {jobs[i].go, jobs[i].pitch, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {t->w, t->h, 1}};
        vkCmdCopyImageToBuffer(D.cb, t->img, t->state.layout, jobs[i].gb, 1, &c);
        if (jobs[i].is_vram) {
            g_wb_watch[found].vram_dirty = 1;
            D.wb_vram_count++;
            D.wb_vram_bytes += jobs[i].len;
        } else {
            if (found >= 0) g_wb_watch[found].vram_dirty = 0;
            tex_note_write(t->addr, jobs[i].len);
            vram_cache_invalidate(t->addr, jobs[i].len);
            if (D.nwr < MAX_WRITES) { D.wr[D.nwr].a = t->addr; D.wr[D.nwr].b = t->addr + jobs[i].len; D.nwr++; }
            D.writebacks++;
            D.writeback_bytes += jobs[i].len;
        }
    }
    D.buf_wr_stage |= VK_PIPELINE_STAGE_2_COPY_BIT;
    D.buf_wr_access |= VK_ACCESS_2_TRANSFER_WRITE_BIT;
}

static unsigned queued_draws;
static void drain_draws(void);

// D.rendering still guards every operation that must end the pass. Delay
// only the Vulkan begin and the queued draws, so a late texture transition
// can run before rendering instead of splitting a load/store pair in two.
enum { DRAW_QUEUE_STEP = 256, DRAW_QUEUE_CAP = 8 * DRAW_QUEUE_STEP };
static struct {
    int pending;
    unsigned limit;
    VkRenderingInfo info;
    VkRenderingAttachmentInfo color[8], depth, stencil;
    BarList barriers;
    u64 first_draw;
    VkPipeline pipe;
    Target* output;
} pass_start;

static void begin_pending_pass(void) {
    if (!pass_start.pending) return;
    pass_start.pending = 0;
    bar_flush(&pass_start.barriers);
    if (__builtin_expect(D.prof_idx >= 0, 0))
        vkCmdWriteTimestamp(D.cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                            D.slot[D.cur].prof_qp, (u32)D.prof_idx * 2);
    vkCmdBeginRendering(D.cb, &pass_start.info);
}

static inline void issue_pass_commands(void) {
    if (__builtin_expect(queued_draws != 0, 0)) drain_draws();
    else if (__builtin_expect(pass_start.pending, 0)) begin_pending_pass();
}

static void end_rendering(void) {
    if (!D.rendering) return;
    issue_pass_commands();
    vkCmdEndRendering(D.cb);
    if (__builtin_expect(D.prof_idx >= 0, 0)) {
        Slot* sl = &D.slot[D.cur];
        vkCmdWriteTimestamp(D.cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, sl->prof_qp, (u32)(D.prof_idx * 2 + 1));
        D.prof_idx = -1;
    }
    D.rendering = 0;
    D.pass_id++;
    D.pass_col_general_mask = 0;
    D.pass_col_dirty_mask = 0;
    D.pass_col_sampled_mask = 0;
    D.pass_dep_dirty = 0;
    D.pass_dep_sampled = 0;
    flush_writebacks();
    dump_pass_targets();
}

// Submit the batch being recorded. With wait, also wait until the GPU has finished all work
// (needed before the CPU reads or writes memory the GPU may still use, or signals the game).
static void flush_locked_mode_ex(int wait, int vk_locked);
static void flush_locked_mode(int wait) {
    u64 t0 = now_ns();
    flush_locked_mode_ex(wait, 0);
    D.fl_ns += now_ns() - t0;  // includes waiting for the GPU when asked to
}
static void flush_locked_mode_ex(int wait, int vk_locked) {
    if (D.recording) {
        end_rendering();
        flush_pending_labels();
        memset(D.pass_color, 0, sizeof D.pass_color);
        D.pass_depth = NULL;
        D.ndma_burst = 0;
        Slot* sl = &D.slot[D.cur];
        if (sl->timed) vkCmdWriteTimestamp(D.cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, sl->qp, 1);
        vkEndCommandBuffer(D.cb);
        if (D.ngarbage > 0) {
            if (sl->gcap < D.ngarbage) {
                Garbage* ng = realloc(sl->garbage, (size_t)D.ngarbage * sizeof *ng);
                if (ng) { sl->garbage = ng; sl->gcap = D.ngarbage; }
            }
            int mv = D.ngarbage <= sl->gcap ? D.ngarbage : sl->gcap;
            if (mv > 0) memcpy(sl->garbage, D.garbage, (size_t)mv * sizeof D.garbage[0]);
            sl->ngarbage = mv;
            D.ngarbage = 0;
        }
        sl->ts_end = D.ts_write;
        VkCommandBuffer cbs[3];
        u32 ncb = 0;
        u32 sh_used = D.sh_off > D.sh_base ? D.sh_off - D.sh_base : 0;
        u32 sh_split_used = (d1_split && D.sh_to > D.sh_from) ? D.sh_to - D.sh_from : 0;
        if (D.sh_vram_ok && (sh_used > 0 || sh_split_used > 0)) {
            VkCommandBufferBeginInfo pbi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL,
                                            VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
            vkBeginCommandBuffer(sl->pre_cb, &pbi);
            VkBufferCopy cps[2];
            VkBufferMemoryBarrier2 bbs[2];
            u32 ncp = 0;
            if (sh_split_used > 0) {
                cps[ncp] = (VkBufferCopy){D.sh_from, D.sh_from, sh_split_used};
                bbs[ncp] = (VkBufferMemoryBarrier2){
                    .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2,
                    .srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT,
                    .srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                    .dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                                    VK_PIPELINE_STAGE_2_INDEX_INPUT_BIT,
                    .dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT,
                    .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                    .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                    .buffer = D.sh_vram_buf,
                    .offset = D.sh_from,
                    .size = sh_split_used,
                };
                ncp++;
                D.sh_from = D.sh_to;
            }
            if (sh_used > 0) {
                cps[ncp] = (VkBufferCopy){D.sh_base, D.sh_base, sh_used};
                bbs[ncp] = (VkBufferMemoryBarrier2){
                    .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2,
                    .srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT,
                    .srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                    .dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                    .dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT,
                    .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                    .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                    .buffer = D.sh_vram_buf,
                    .offset = D.sh_base,
                    .size = sh_used,
                };
                ncp++;
            }
            vkCmdCopyBuffer(sl->pre_cb, D.sh_buf, D.sh_vram_buf, ncp, cps);
            VkDependencyInfo dep = {
                .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
                .bufferMemoryBarrierCount = ncp,
                .pBufferMemoryBarriers = bbs,
            };
            vkCmdPipelineBarrier2(sl->pre_cb, &dep);
            vkEndCommandBuffer(sl->pre_cb);
            cbs[ncb++] = sl->pre_cb;
            D.sh_vram_copies++;
            D.sh_vram_bytes += (u64)sh_used + sh_split_used;
        }
        if (sl->tex_cb_open) {
            vkEndCommandBuffer(sl->tex_cb);
            sl->tex_cb_open = 0;
            cbs[ncb++] = sl->tex_cb;
        }
        cbs[ncb++] = D.cb;
        u64 tv = D.tl_val + 1;
        VkTimelineSemaphoreSubmitInfo tsi = {VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO, NULL, 0, NULL, 1, &tv};
        VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, D.tl ? &tsi : NULL, 0, NULL, NULL, ncb, cbs, D.tl ? 1 : 0, D.tl ? &D.tl : NULL};
        if (!vk_locked) pthread_mutex_lock(d1vk_lock());
        d1_split_signal();
        VkResult r = vkQueueSubmit(d1vk_queue(), 1, &si, sl->fence);
        if (!r && D.tl) D.tl_val = tv;
        sl->tl = tv;
        if (!vk_locked) pthread_mutex_unlock(d1vk_lock());
        if (!r) d1_ftl_qsubmit(tv);
        if (r) { d1_log("[draw] submit failed: %d (rendering stops)", r); D.ok = 0; D.ce_fast_track = 0; draw_caches_reset(); }
        else sl->pending = 1;
        if (sl->ndraw) D.first_open = 0;
        D.first_due_ns = 0;
        __atomic_store_n(&D.recording, 0, __ATOMIC_RELEASE);
        D.flushes++;
        D.cur = (D.cur + 1) % NSLOT;
    }
    D.tg_gen++;
    D.nwr = 0;
    D.deferring = 0;
    if (wait) wait_idle_locked();
}
static void flush_locked(void) { flush_locked_mode(1); }

int d1_draw_has_pending(void) { return __atomic_load_n(&D.recording, __ATOMIC_ACQUIRE); }
u64 d1_draw_frame(FrameWork* work) {
    // Snapshot cumulative counts at the flip, independently of the status thread.
    static u64 bytes, uploads, invalidations, promotions, waits, spilled, deferred;
    draw_lock();
    // Both flip paths submit before this snapshot. The video thread can wait
    // on this exact submission without holding either the draw or video lock.
    // Without a timeline, retire the submitted slots here before publication.
    u64 submitted = D.tl ? D.tl_val : 0;
    if (D.ok && !D.tl) wait_idle_locked();
    if (D.spill_free) stage_reap_spill(D.now, STAGE_SPILL_IDLE_NS);
    D.first_open = D.first_budget_ns && D.tl && !D.recording && d1_render_cap() > 0;
    work->pipeline_wait_ns = D.pipe_wait_ns - waits;
    work->spill_bytes = D.spill_bytes - spilled;
    work->deferred = D.tex_deferred - deferred;
    waits = D.pipe_wait_ns;
    spilled = D.spill_bytes;
    deferred = D.tex_deferred;
    work->upload_bytes = D.tex_upload_bytes - bytes;
    work->upload_ns = D.tu_ns - uploads;
    work->invalidations = D.vram_invalidations - invalidations;
    work->promotions = D.vram_promotions - promotions;
    bytes = D.tex_upload_bytes;
    uploads = D.tu_ns;
    invalidations = D.vram_invalidations;
    promotions = D.vram_promotions;
    draw_unlock();
    atomic_fetch_add_explicit(&D.frame_id, 1, memory_order_relaxed);
    atomic_store_explicit(&D.tex_rechecks, 0, memory_order_relaxed);
    atomic_store_explicit(&D.vram_rechecks, 0, memory_order_relaxed);
    return submitted;
}

// why: 1 interrupt, 2 end of submission (no wait: the GPU runs it while the game goes on),
// 3 DMA copy, 0 other
void d1_draw_flush_why(int why) {
    if (!D.ok) return;
    draw_lock();
    if (D.recording) D.why[why & 7]++;
    flush_locked_mode(why != 2 && why != 7);
    draw_unlock();
}
void d1_draw_flush(void) { d1_draw_flush_why(0); }

// For an end-of-pipe interrupt: submit what is recorded without waiting for the GPU, and return
// a value to pass to d1_draw_wait_done (0 if it can't be done this way: the caller then flushes
// and waits as before). The GPU thread goes on recording the next work while the GPU runs this.
u64 d1_draw_flush_async(void) {
    if (!D.ok || !D.async_irq) return 0;
    draw_lock();
    if (D.recording) D.why[1]++;
    flush_locked_mode(0);
    u64 v = D.tl_val;
    draw_unlock();
    return v;  // zero takes the synchronous fallback, one is a real submission
}
// Wait (on any thread) until the batches submitted up to value v have finished on the GPU.
void d1_draw_wait_done(u64 v) {
    if (!v) return;
    if (!D.tl) { d1_draw_flush(); return; }
    VkSemaphoreWaitInfo wi = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO, NULL, 0, 1, &D.tl, &v};
    u64 ws0 = d1_ws_now();
    VkResult r = vkWaitSemaphores(D.dev, &wi, 2000000000ull);
    d1_ws_add("GPU frame done (vkWaitSemaphores)", (u64)__builtin_return_address(0), ws0);
    if (r == VK_TIMEOUT) {
        // The queue and IRQ threads may both wait while slots are recycled.
        // Snapshot diagnostic fields only while holding the recording lock.
        draw_lock();
        Slot* hit = NULL;
        u64 done = 0;
        vkGetSemaphoreCounterValue(D.dev, D.tl, &done);
        for (int i = 0; i < NSLOT; i++)
            if (D.slot[i].pending && D.slot[i].tl > done && (!hit || D.slot[i].tl < hit->tl)) hit = &D.slot[i];
        if (hit) hang_report(hit, "frame completion");
        else d1_log("[draw] GPU still busy after 2 s (frame completion), batch %lu", v);
        draw_unlock();
        r = vkWaitSemaphores(D.dev, &wi, 8000000000ull);
    }
    atomic_fetch_add_explicit(&D.tl_waits, 1, memory_order_relaxed);
    if (r) {
        d1_log("[draw] timeline wait failed (%d), falling back to submitted fences", r);
        draw_lock();
        for (int i = 0; i < NSLOT; ++i)
            if (D.slot[i].pending && D.slot[i].tl <= v) slot_retire(&D.slot[i]);
        draw_unlock();
    }
}

// The split (off with D1_DRAW_SPLIT=0): d1 GPU reads streams/tables and hands DrawMsgs via DrawQ
// to d1 GPU draws, which records Vulkan commands in the same order.
DrawQ* d1_split;
u64 d1_split_drains[DRAIN_N];
u64 d1_prof_xlat_ns, d1_prof_ce_ns;
u64 d1_prof_now(void) {
    return d1_ftl_now();
}
static _Atomic u64 g_signals;
void d1_split_signal(void) { atomic_fetch_add(&g_signals, 1); }
void d1_draw_note_sync(void) {}

// Reader-side shadow allocator & state (owned exclusively by d1 GPU when d1_split != NULL).
static struct {
    u32 off, end;
    u64 batch;
    struct { u64 base, batch, gen; u32 off, bytes; } snapc[2048][2];
} __attribute__((aligned(128))) P;

// Pending DMA destinations on the reader side while d1_split is active.
static struct {
    struct { u64 a, b, seq; } r[MAX_DMA];
    int n, big;
    u64 lo, hi;
    u64 next_seq, last_done;
    u64 bits[1024];
} __attribute__((aligned(64))) g_pend;
static inline u32 pend_bit(u64 pg) { return (u32)((pg * 0x9E3779B97F4A7C15ull) >> 48); }
static void pend_sync_mirror(void) {
    if (!d1_split) return;
    d1_draw_ndma = g_pend.n;
    d1_draw_dma_lo = g_pend.lo;
    d1_draw_dma_hi = g_pend.hi;
}
static void pend_clear(void) {
    g_pend.n = 0; g_pend.big = 0; g_pend.lo = ~0ull; g_pend.hi = 0;
    memset(g_pend.bits, 0, sizeof g_pend.bits);
    pend_sync_mirror();
}
static void pend_add_entry(u64 a, u64 b, u64 seq) {
    g_pend.r[g_pend.n++] = (typeof(g_pend.r[0])){a, b, seq};
    if (a < g_pend.lo) g_pend.lo = a;
    if (b > g_pend.hi) g_pend.hi = b;
    if (b - a > (16ull << 20)) g_pend.big = 1;
    else for (u64 pg = a >> 16; pg <= (b - 1) >> 16; pg++) {
        u32 x = pend_bit(pg);
        g_pend.bits[x >> 6] |= 1ull << (x & 63);
    }
    pend_sync_mirror();
}
static void pend_prune(void) {
    if (!g_pend.n) return;
    u64 done = atomic_load_explicit(&g_pend_done_seq, memory_order_acquire);
    if (done <= g_pend.last_done) return;
    g_pend.last_done = done;
    if (g_pend.r[0].seq > done) return;
    int n = 0;
    g_pend.lo = ~0ull; g_pend.hi = 0; g_pend.big = 0;
    memset(g_pend.bits, 0, sizeof g_pend.bits);
    for (int i = 0; i < g_pend.n; i++) {
        if (g_pend.r[i].seq <= done) continue;
        u64 a = g_pend.r[i].a, b = g_pend.r[i].b, seq = g_pend.r[i].seq;
        g_pend.r[n++] = (typeof(g_pend.r[0])){a, b, seq};
        if (a < g_pend.lo) g_pend.lo = a;
        if (b > g_pend.hi) g_pend.hi = b;
        if (b - a > (16ull << 20)) g_pend.big = 1;
        else for (u64 pg = a >> 16; pg <= (b - 1) >> 16; pg++) {
            u32 x = pend_bit(pg);
            g_pend.bits[x >> 6] |= 1ull << (x & 63);
        }
    }
    g_pend.n = n;
    pend_sync_mirror();
}
static int pend_note(u64 a, u64 b, u64 seq) {
    if (g_pend.n >= 64) pend_prune();
    if (g_pend.n >= MAX_DMA) {
        d1_split_drain(DRAIN_DMA);
        if (g_pend.n >= MAX_DMA) return 0;
    }
    pend_add_entry(a, b, seq);
    return 1;
}
static int pend_hit(u64 a, u64 len) {
    if (__builtin_expect(!g_pend.n || !len || a >= g_pend.hi || a + len <= g_pend.lo, 1)) return 0;
    int maybe = g_pend.big || len > (1u << 20);
    for (u64 pg = a >> 16; !maybe && pg <= (a + len - 1) >> 16; pg++) {
        u32 x = pend_bit(pg);
        maybe = (int)((g_pend.bits[x >> 6] >> (x & 63)) & 1);
    }
    if (!maybe) return 0;
    u64 done = atomic_load_explicit(&g_pend_done_seq, memory_order_acquire);
    for (int i = 0; i < g_pend.n; i++)
        if (g_pend.r[i].seq > done && a < g_pend.r[i].b && g_pend.r[i].a < a + len) return 1;
    return 0;
}
static inline void pend_publish_done(void) {
    u64 pub = D.ndma ? (D.dma[0].seq > 0 && D.dma[0].seq != ~0ull ? D.dma[0].seq - 1 : 0) : D.dma_seq;
    if (pub > D.pend_done_pub) {
        D.pend_done_pub = pub;
        atomic_store_explicit(&g_pend_done_seq, pub, memory_order_release);
    }
}
void d1_draw_dma_seq_begin(void) { D.dma_seq++; }
void d1_draw_dma_seq_end(void) { if (!D.ndma) pend_publish_done(); }

static struct {
    int at;
    u64 epoch, signals;
    _Atomic u64 free_at[NSLOT];  // timeline value; ~0: still in use
} g_region;
static void new_copies(void) { P.batch = (1ull << 63) | ++g_region.epoch; }
static void region_open(int r) {
    atomic_store(&g_region.free_at[r], ~0ull);
    g_region.at = r;
    P.off = (u32)r * SLOT_SHADOW;
    P.end = P.off + SLOT_SHADOW - REC_SHADOW_TAIL;
    new_copies();
}
static void split_epoch(void) {
    u64 n = atomic_load(&g_signals);
    if (n == g_region.signals) return;
    g_region.signals = n;
    new_copies();
    if (g_pend.n) pend_prune();
}

static void tex_note_host_range(u64 a, u64 end);
static inline u64 vram_write_end(u64 addr, u64 len);
static int dma_overlap(u64 a, u64 len);
static int dma_bits_maybe(const u64* bits, u64 a, u64 len);
static void dma_read_locked(u64 a, void* out, u64 len);
static __attribute__((noinline)) int dma_dst_overlap_slow(u64 a, u64 len) {
    if (!dma_bits_maybe(D.dma_bd, a, len)) return 0;
    for (int i = 0; i < D.ndma; i++)
        if (a < D.dma[i].b && D.dma[i].a < a + len) return 1;
    return 0;
}
static inline int dma_dst_overlap(u64 a, u64 len) {
    if (__builtin_expect(!D.ndma || a >= D.dma_hi || a + len <= D.dma_lo, 1)) return 0;
    return dma_dst_overlap_slow(a, len);
}
void d1_draw_note_gpu_write(u64 addr, u64 len) {
    if (d1_split) d1_split_drain(DRAIN_WRITE);
    if (!D.ok || !len) return;
    draw_lock();
    if (D.recording) {
        int clash = D.nwr >= MAX_WRITES || dma_overlap(addr, len) || plab_overlap(addr, len);
        for (int i = 0; i < D.nwr && !clash; i++)
            if (addr < D.wr[i].b && addr + len > D.wr[i].a) clash = 1;
        if (clash) { D.why[5]++; flush_locked(); }  // an earlier draw may still read the old contents
    }
    if (D.nwr < MAX_WRITES) { D.wr[D.nwr].a = addr; D.wr[D.nwr].b = addr + len; D.nwr++; }
    tex_note_write(addr, len);
    vram_cache_invalidate(addr, len);
    vsh_frame_epoch_bump();
    draw_unlock();
}

static int g_nstreams;
static int snap_vsharp(u32* v);
static inline u32 act_bit(u64 g) { return (u32)((g * 0x9E3779B97F4A7C15ull) >> 48); }
static void act_bloom_set(u64 a, u64 len) {
    for (u64 g = a >> 8; g <= (a + len - 1) >> 8; g++) { u32 b = act_bit(g); D.act_bloom[b >> 6] |= 1ull << (b & 63); }
}
static inline int act_maybe(u64 v) { u32 b = act_bit(v >> 8); return (D.act_bloom[b >> 6] >> (b & 63)) & 1; }
// A descriptor table dumped by the constant engine. Keeps a private copy for the draws that
// follow; the caller still writes guest memory (CPU-side readers see the latest table). Returns
// 0 if no copy could be made (the caller falls back to d1_draw_cp_write).
static int flat_check(void);
// With flattening, what a constant-engine table dump still does here (D1_FLAT_DUMP):
//   unset/"track": remembers where it went; a buffer a draw reads there is copied at the draw
//   "copy": a private copy of the whole table that user-data pointers are redirected to (old way)
//   "copy-noredirect": the copies, without redirecting user data to them (a diagnostic)
//   "0": nothing (the dump just goes to game memory)
static int flat_dump_mode(void) {
    static int m = -1;
    if (m < 0) {
        const char* e = getenv("D1_FLAT_DUMP");
        m = !e || !*e || !strcmp(e, "track") ? 1 : *e == '0' ? 0 : !strcmp(e, "copy-noredirect") ? 3 : 2;
    }
    return m;
}
static void dump_note(u64 a, u64 len);
static int g_ndumps;
static u64 in_dump(u64 a, u64* end);
static u64 g_unflat_draws, g_flat_draws;
static inline u64 hash_bytes(const void* p, u64 len) {
    const u8* b = (const u8*)p;
    u64 h = 0xcbf29ce484222325ull ^ (len * 0x9E3779B97F4A7C15ull);
    u64 i = 0;
    for (; i + 8 <= len; i += 8) {
        u64 w;
        memcpy(&w, b + i, 8);
        h = (h ^ w) * 0x100000001b3ull;
    }
    for (; i < len; i++) h = (h ^ b[i]) * 0x100000001b3ull;
    return h ^ (h >> 33);
}
static u8 g_ce_tmp[0xC000];  // cached RAM scratch for snap_vsharp() before streaming to D.sh_map
static u64 g_vram_prom_gen = 1;
static u64 g_ce_safe_pg = ~0ull, g_ce_safe_vgen;
static inline void vram_poll_cpu_invalidations(void);
int d1_draw_ce_dump(u64 addr, const void* src, u64 len) {
    if (__builtin_expect(D.ce_fast_track && len != 0 && d1vk_extra_ok(), 1)) {
        D.ce_flat++;
        dump_note(addr, len);
        u64 pg = addr >> 16;
        if (__builtin_expect(pg != g_ce_safe_pg || ((addr ^ (addr + len - 1ull)) >= 65536ull) ||
                             g_ce_safe_vgen != g_vram_prom_gen, 0)) {
            if (__builtin_expect(vram_maybe_overlap(addr, len), 0)) {
                if (d1_split) {
                    d1_draw_note_cpu_write(addr, len);
                } else {
                    draw_lock();
                    vram_cache_invalidate(addr, len);
                    draw_unlock();
                }
            } else if ((addr ^ (addr + len - 1ull)) < 65536ull &&
                       !vram_maybe_overlap(pg << 16, 65536ull)) {
                g_ce_safe_pg = pg;
                g_ce_safe_vgen = g_vram_prom_gen;
            }
        }
        return 1;
    }
    if (__builtin_expect(!D.ok || !D.sh_ok || !len || !d1vk_extra_ok(), 0)) return 0;
    int fdm = flat_dump_mode();
    if (__builtin_expect(fdm < 2 && d1_draw_flatten() && !flat_check(), 1)) {
        D.ce_flat++;
        if (fdm == 1) dump_note(addr, len);
        if (__builtin_expect(vram_maybe_overlap(addr, len), 0)) {
            if (d1_split) {
                d1_draw_note_cpu_write(addr, len);
            } else {
                draw_lock();
                vram_cache_invalidate(addr, len);
                draw_unlock();
            }
        }
        return 1;
    }
    if (d1_split) d1_split_drain(DRAIN_WRITE);
    draw_lock();
    if (!D.recording) begin_batch();
    if (D.vram_ok) vram_poll_cpu_invalidations();
    u32 need = (u32)((len + 63) & ~63ull);
    if (!D.ok) { draw_unlock(); return 0; }
    // The same table dumped again unchanged in this batch (common: per-draw dumps of shared
    // tables): point at the copy made last time instead of copying and scanning it again.
    u32 ch = (u32)((addr * 0x9E3779B97F4A7C15ull) >> 52);
    u64 shash = hash_bytes(src, len);
    u64 s;
    if (D.cec[ch].a == addr && D.cec[ch].len == len && D.cec[ch].batch == D.flushes + 1 &&
        D.cec[ch].hash == shash && !memcmp(D.sh_map + (D.cec[ch].s - SHADOW_VA), src, len)) {
        s = D.cec[ch].s;
        D.ce_same++;
    } else {
        if ((u64)D.sh_off + need > D.sh_end) { D.ce_fail++; draw_unlock(); return 0; }
        s = SHADOW_VA + D.sh_off;
        u32 off = D.sh_off;
        D.sh_off += need;
        // Buffer descriptors in the table that point into a command stream get their own copies.
        // Run snap_vsharp() in L1-cached scratch RAM before streaming sequentially to D.sh_map.
        int snaps = 0;
        if (g_nstreams && !(len & 3) && len <= sizeof g_ce_tmp) {
            memcpy(g_ce_tmp, src, len);
            for (u64 o = 0; o + 16 <= len; o += 16) snaps += snap_vsharp((u32*)(g_ce_tmp + o));
            memcpy(D.sh_map + off, g_ce_tmp, len);
        } else {
            memcpy(D.sh_map + off, src, len);
            if (g_nstreams && !(len & 3))
                for (u64 o = 0; o + 16 <= len; o += 16) snaps += snap_vsharp((u32*)(D.sh_map + off + o));
        }
        if (!snaps) { D.cec[ch].a = addr; D.cec[ch].len = (u32)len; D.cec[ch].s = s; D.cec[ch].batch = D.flushes + 1; D.cec[ch].hash = shash; }
        else D.cec[ch].a = 0;
    }
    // newest copy wins at lookup (the ring is searched newest first), so older overlapping
    // entries need no removing here
    D.act[D.act_head] = (typeof(D.act[0])){addr, len, s, D.cur};
    D.act_head = (D.act_head + 1) % MAX_ACTIVE;
    if (D.nact < MAX_ACTIVE) D.nact++;
    if (++D.act_ins >= 4 * MAX_ACTIVE) {  // drop the bits of entries since overwritten
        D.act_ins = 0;
        memset(D.act_bloom, 0, sizeof D.act_bloom);
        for (int i = 0; i < MAX_ACTIVE; i++)
            if (D.act[i].len && D.act[i].slot >= 0) act_bloom_set(D.act[i].a, D.act[i].len);
    } else act_bloom_set(addr, len);
    D.shadowed++;
    vram_cache_invalidate(addr, len);
    draw_unlock();
    return 1;
}

// Command streams seen recently. Games put small constant buffers (a clear colour, a copy's
// rectangle) inside the command buffer itself; the CPU reuses that memory as soon as the
// submission is done, often before our batch has run on the GPU. Buffers there are copied when
// the draw is recorded.
#define NSTREAMS 1024
static struct { u64 a, b; } g_streams[NSTREAMS];
static int g_stream_next, g_shit;  // g_shit: the stream that matched last
static u64 g_slo = ~0ull, g_shi;  // bounds of all streams: most addresses fail this at once
static u64 g_stream_gen;          // bumped only when stream coverage grows (checked via sbloom)
static u32 g_sbloom_evicts;
static void streams_bounds(void);
static void sbloom_add(u64 a, u64 b);
void d1_draw_note_stream(u64 addr, u64 bytes) {
    if (!bytes) return;
    u64 end = addr + bytes;
    if (end < addr) return;
    if (__builtin_expect(vram_maybe_overlap(addr, bytes), 0)) {
        draw_lock();
        vram_cache_invalidate(addr, bytes);
        draw_unlock();
    }
    if (__builtin_expect(g_nstreams > 0 && addr >= g_streams[g_shit].a && end <= g_streams[g_shit].b, 1))
        return;
    for (int i = 0; i < g_nstreams; i++) {
        u64 oa = g_streams[i].a, ob = g_streams[i].b;
        if (addr >= oa && end <= ob) { g_shit = i; return; }  // already covered: zero work
        if (addr <= ob && end >= oa) {                        // overlapping or contiguous: coalesce in place
            if (addr < oa) {
                sbloom_add(addr, oa);
                g_streams[i].a = addr;
                if (addr < g_slo) g_slo = addr;
            }
            if (end > ob) {
                sbloom_add(ob, end);
                g_streams[i].b = end;
                if (end > g_shi) g_shi = end;
            }
            // Absorb any other entry now overlapping or adjacent to g_streams[i].
            for (int j = 0; j < g_nstreams; j++) {
                if (j == i) continue;
                if (g_streams[j].a <= g_streams[i].b && g_streams[j].b >= g_streams[i].a) {
                    if (g_streams[j].a < g_streams[i].a) g_streams[i].a = g_streams[j].a;
                    if (g_streams[j].b > g_streams[i].b) g_streams[i].b = g_streams[j].b;
                    g_streams[j] = g_streams[--g_nstreams];
                    if (i == g_nstreams) i = j;
                    if (g_shit >= g_nstreams) g_shit = 0;
                    if (g_stream_next >= g_nstreams && g_nstreams > 0) g_stream_next %= g_nstreams;
                    j--;
                }
            }
            g_shit = i;
            if (__builtin_expect((++g_stream_gen & 0x7fffu) == 0, 0)) {
                draw_lock();
                vsh_dyn_epoch_bump();
                draw_unlock();
            }
            return;
        }
    }
    if (g_nstreams < NSTREAMS) {
        g_streams[g_nstreams].a = addr;
        g_streams[g_nstreams].b = end;
        g_shit = g_nstreams++;
        sbloom_add(addr, end);
        if (addr < g_slo) g_slo = addr;
        if (end > g_shi) g_shi = end;
    } else {
        g_streams[g_stream_next].a = addr;
        g_streams[g_stream_next].b = end;
        g_shit = g_stream_next;
        g_stream_next = (g_stream_next + 1) % NSTREAMS;
        if (++g_sbloom_evicts >= NSTREAMS) {
            g_sbloom_evicts = 0;
            streams_bounds();
        } else {
            sbloom_add(addr, end);
            if (addr < g_slo) g_slo = addr;
            if (end > g_shi) g_shi = end;
        }
    }
    if (__builtin_expect((++g_stream_gen & 0x7fffu) == 0, 0)) {
        draw_lock();
        vsh_dyn_epoch_bump();
        draw_unlock();
    }
}
static u64 g_sbloom[1024];  // 64K bits over the 4 KiB pages streams cover
static inline u32 s_bit(u64 pg) { return (u32)((pg * 0x9E3779B97F4A7C15ull) >> 48); }
static inline int sbloom_maybe(u64 a) {
    u32 x = s_bit(a >> 12);
    return (int)((g_sbloom[x >> 6] >> (x & 63)) & 1);
}
static void sbloom_add(u64 a, u64 b) {
    // A large coalesced stream still needs coverage beyond the first 64 MiB.
    if (b - a > (64ull << 20)) { memset(g_sbloom, 0xff, sizeof g_sbloom); return; }
    for (u64 pg = a >> 12; pg <= (b - 1) >> 12; pg++) {
        u32 x = s_bit(pg);
        u64 bit = 1ull << (x & 63);
        if (!(g_sbloom[x >> 6] & bit)) g_sbloom[x >> 6] |= bit;
    }
}
static inline u64 in_stream(u64 a) {  // bytes from a to the end of the stream holding it, or 0
    if (a < g_slo || a >= g_shi) return 0;
    if (__builtin_expect(a >= g_streams[g_shit].a && a < g_streams[g_shit].b, 1))
        return g_streams[g_shit].b - a;
    if (!sbloom_maybe(a)) return 0;
    for (int i = 0; i < g_nstreams; i++)
        if (a >= g_streams[i].a && a < g_streams[i].b) { g_shit = i; return g_streams[i].b - a; }
    return 0;
}
static void streams_bounds(void) {
    g_slo = ~0ull; g_shi = 0;
    memset(g_sbloom, 0, sizeof g_sbloom);
    for (int i = 0; i < g_nstreams; i++) {
        sbloom_add(g_streams[i].a, g_streams[i].b);
        if (g_streams[i].a < g_slo) g_slo = g_streams[i].a;
        if (g_streams[i].b > g_shi) g_shi = g_streams[i].b;
    }
}
// Memory the constant engine dumped tables (and constants) into. The game reuses it for later
// draws, often within one batch, so a buffer a draw reads there is copied when the draw is
// recorded (snap_vsharp), the way command-stream buffers are. Only this thread uses these.
#define NDUMPS 2048
_Static_assert((NDUMPS & (NDUMPS - 1)) == 0, "NDUMPS must be power of 2");
static struct { u64 a, b, gen, nb, batch; } g_dumps[NDUMPS];  // nb: our copy of it (in batch), made when first pointed at
static struct { u64 a, b; } g_dumps_ab[NDUMPS];               // compact [a, b) copy for cache-friendly sparse scans (4/line)
static int g_dump_head, g_ndumps;
static u64 g_dump_gen, g_didx_synced, g_dlo = ~0ull, g_dhi;
static u64 g_dbloom[1024];       // 64K bits over 256-byte granules (synced lazily with g_didx)
static u64 g_dump_pbloom[2048];  // 128K bits (2-hash) over 4 KiB pages (always up to date on dump_note)
static u32 g_dump_pbloom_bits;
static int g_dump_pbloom_full;

// Inline L1-resident O(1) 512-byte granule chain index updated in dump_note() (12.5 KiB total).
#define DGRAN_BITS 12
#define DGRAN_CAP (1u << DGRAN_BITS)
#define DGRAN_SHIFT 9
#define DMULTI_CAP 64
static u16 g_dgran_head[DGRAN_CAP];      // 1-based ring index (k + 1), 0 = empty
static u16 g_dgran_prev[NDUMPS];         // 1-based previous ring index in bucket, 0 = end
static u16 g_dmulti[DMULTI_CAP];         // ring of live dumps spanning > 1 512-byte granule
static u32 g_dmulti_head;
static u64 g_dmulti_oldest_evicted_gen;

static inline u32 dgran_hash(u64 g) { return (u32)((g * 0x9E3779B97F4A7C15ull) >> (64 - DGRAN_BITS)); }
static inline u32 dump_pbit1(u64 pg) { return (u32)((pg * 0x9E3779B97F4A7C15ull) >> 47); }
static inline u32 dump_pbit2(u64 pg) { return (u32)((pg * 0xBF58476D1CE4E5B9ull) >> 47); }

static inline void dump_pbloom_set_page(u64 pg) {
    u32 x1 = dump_pbit1(pg), x2 = dump_pbit2(pg);
    u64 b1 = 1ull << (x1 & 63), b2 = 1ull << (x2 & 63);
    u64* w1 = &g_dump_pbloom[x1 >> 6];
    u64* w2 = &g_dump_pbloom[x2 >> 6];
    if (__builtin_expect((*w1 & b1) == 0, 0)) { *w1 |= b1; g_dump_pbloom_bits++; }
    if (__builtin_expect((*w2 & b2) == 0, 0)) { *w2 |= b2; g_dump_pbloom_bits++; }
}

static inline void dump_pbloom_add(u64 a, u64 b) {
    if (__builtin_expect(((a ^ (b - 1ull)) < 4096ull), 1)) {
        dump_pbloom_set_page(a >> 12);
        return;
    }
    if (__builtin_expect(b - a <= (16ull << 20), 1)) {
        for (u64 pg = a >> 12; pg <= (b - 1) >> 12; pg++)
            dump_pbloom_set_page(pg);
    } else {
        g_dump_pbloom_full = 1;
    }
}

static void dump_pbloom_rebuild(void) {
    memset(g_dump_pbloom, 0, sizeof g_dump_pbloom);
    g_dump_pbloom_full = 0;
    g_dump_pbloom_bits = 0;
    for (int j = g_ndumps; j >= 1; j--) {
        int i = (g_dump_head - j + NDUMPS) & (NDUMPS - 1);
        dump_pbloom_add(g_dumps[i].a, g_dumps[i].b);
    }
}

static inline int dump_pbloom_maybe(u64 a) {
    if (__builtin_expect(g_dump_pbloom_full, 0)) return 1;
    u64 pg = a >> 12;
    u32 x1 = dump_pbit1(pg), x2 = dump_pbit2(pg);
    return (int)(((g_dump_pbloom[x1 >> 6] >> (x1 & 63)) &
                  (g_dump_pbloom[x2 >> 6] >> (x2 & 63))) & 1);
}
// Lazy, epoch-tagged open-addressed hash index keyed by 256-byte granule (g = a >> 8).
// dump_note() only appends to g_dumps[] in O(1); didx_sync() builds/updates g_didx[] on demand
// when dump_find() is actually called. Bumping g_didx_epoch clears the 2 MiB table in O(1).
#define DIDX_BITS 15
#define DIDX_CAP (1u << DIDX_BITS)
#define DIDX_N 6
typedef struct {
    u64 g;            // 256-byte granule (a >> 8)
    u32 gen[DIDX_N];
    u32 epoch;        // matches g_didx_epoch when occupied; != g_didx_epoch means empty
    u16 k[DIDX_N];
    u8 lo[DIDX_N];    // inclusive start byte offset within granule [0..255]
    u8 hi[DIDX_N];    // inclusive end byte offset within granule [0..255]
    u8 n;
    u8 over;          // 1 only if > DIDX_N non-subsumed live dumps coexist in this granule
} DidxBucket;
_Static_assert(sizeof(DidxBucket) == 64, "DidxBucket fits in one cache line");
static DidxBucket g_didx[DIDX_CAP];
static u32 g_didx_epoch = 1;
static u32 g_didx_used;
static int g_didx_overflow;
static u64 g_didx_inserts;
static _Atomic u64 g_didx_hits, g_didx_walks, g_didx_recent;

// The draw lock serializes writers. The summary reader does not take it.
static inline void draw_count(_Atomic u64* counter, u64 delta) {
    u64 old = atomic_load_explicit(counter, memory_order_relaxed);
    atomic_store_explicit(counter, old + delta, memory_order_relaxed);
}

static inline u32 didx_bucket(u64 g) { return (u32)((g * 0x9E3779B97F4A7C15ull) >> (64 - DIDX_BITS)); }

static void didx_add(int k) {
    u64 a = g_dumps[k].a, b = g_dumps[k].b;
    u64 g0 = a >> 8, g1 = (b - 1) >> 8;
    u32 gen = (u32)g_dumps[k].gen;
    if (__builtin_expect(g_didx_overflow, 0)) {
        for (u64 g = g0; g <= g1; g++) {
            u32 x = act_bit(g);
            g_dbloom[x >> 6] |= 1ull << (x & 63);
        }
        return;
    }
    for (u64 g = g0; g <= g1; g++) {
        u32 x = act_bit(g);
        g_dbloom[x >> 6] |= 1ull << (x & 63);
        u8 nlo = (g == g0) ? (u8)(a & 255) : 0;
        u8 nhi = (g == g1) ? (u8)((b - 1) & 255) : 255;
        u32 idx = didx_bucket(g);
        DidxBucket* e = NULL;
        for (u32 step = 0; step < DIDX_CAP; step++) {
            DidxBucket* c = &g_didx[(idx + step) & (DIDX_CAP - 1)];
            if (c->epoch != g_didx_epoch) {
                if (g_didx_used >= (DIDX_CAP * 7) / 8) {
                    g_didx_overflow = 1;
                    for (u64 gr = g + 1; gr <= g1; gr++) {
                        u32 xr = act_bit(gr);
                        g_dbloom[xr >> 6] |= 1ull << (xr & 63);
                    }
                    return;
                }
                c->epoch = g_didx_epoch;
                c->g = g;
                c->n = 0;
                c->over = 0;
                g_didx_used++;
                e = c;
                break;
            }
            if (c->g == g) { e = c; break; }
        }
        if (!e) { g_didx_overflow = 1; return; }
        // Fast path: full-granule write completely shadows every older entry in this granule.
        if (nlo == 0 && nhi == 255) {
            e->k[0] = (u16)k;
            e->gen[0] = gen;
            e->lo[0] = 0;
            e->hi[0] = 255;
            e->n = 1;
            e->over = 0;
            continue;
        }
        // Fast path: single existing entry shadowed or expired (common repeated sub-granule dumps).
        if (e->n == 1 && ((nlo <= e->lo[0] && nhi >= e->hi[0]) || (u32)g_dumps[e->k[0]].gen != e->gen[0])) {
            e->k[0] = (u16)k;
            e->gen[0] = gen;
            e->lo[0] = nlo;
            e->hi[0] = nhi;
            continue;
        }
        // Compact out expired entries and older entries completely shadowed by [nlo, nhi].
        // Since g_dumps is a strict FIFO ring, older entries always expire before k does.
        u8 keep = 0;
        for (u8 i = 0; i < e->n; i++) {
            u16 ok = e->k[i];
            if ((u32)g_dumps[ok].gen != e->gen[i]) continue;
            if (nlo <= e->lo[i] && nhi >= e->hi[i]) continue;
            if (keep != i) {
                e->k[keep] = ok;
                e->gen[keep] = e->gen[i];
                e->lo[keep] = e->lo[i];
                e->hi[keep] = e->hi[i];
            }
            keep++;
        }
        if (keep == DIDX_N) {
            e->over = 1;
            keep = DIDX_N - 1;
        }
        for (int i = keep; i > 0; i--) {
            e->k[i] = e->k[i - 1];
            e->gen[i] = e->gen[i - 1];
            e->lo[i] = e->lo[i - 1];
            e->hi[i] = e->hi[i - 1];
        }
        e->k[0] = (u16)k;
        e->gen[0] = gen;
        e->lo[0] = nlo;
        e->hi[0] = nhi;
        e->n = keep + 1;
    }
}

static void dump_rebuild_index(void) {
    if (++g_didx_epoch == 0) {
        memset(g_didx, 0, sizeof g_didx);
        g_didx_epoch = 1;
    }
    g_didx_used = 0;
    g_didx_overflow = 0;
    g_dlo = ~0ull;
    g_dhi = 0;
    memset(g_dbloom, 0, sizeof g_dbloom);
    memset(g_dump_pbloom, 0, sizeof g_dump_pbloom);
    g_dump_pbloom_full = 0;
    g_dump_pbloom_bits = 0;
    for (int j = g_ndumps; j >= 1; j--) {  // oldest first, so each bucket ends newest first
        int i = (g_dump_head - j + NDUMPS) & (NDUMPS - 1);
        u64 a = g_dumps[i].a, b = g_dumps[i].b;
        if (a < g_dlo) g_dlo = a;
        if (b > g_dhi) g_dhi = b;
        dump_pbloom_add(a, b);
        didx_add(i);
    }
    g_didx_synced = g_dump_gen;
    g_didx_inserts = (u64)g_ndumps;
}

__attribute__((unused)) static void didx_sync(void) {
    u64 pending = g_dump_gen - g_didx_synced;
    if (!pending) return;
    if (pending >= NDUMPS || g_didx_overflow ||
        g_didx_used >= (DIDX_CAP * 3) / 4 || g_didx_inserts + pending >= 4 * NDUMPS) {
        dump_rebuild_index();
        return;
    }
    for (u64 j = pending; j >= 1; j--) {
        int i = (int)((u64)(g_dump_head + NDUMPS) - j) & (NDUMPS - 1);
        didx_add(i);
        if (__builtin_expect(g_didx_overflow, 0)) {
            dump_rebuild_index();
            return;
        }
    }
    g_didx_inserts += pending;
    g_didx_synced = g_dump_gen;
}

static void dump_note(u64 a, u64 len) {
    if (!len) return;
    int k = g_dump_head;
    u64 b = a + len;
    g_dumps[k] = (typeof(g_dumps[0])){a, b, ++g_dump_gen, 0, 0};
    g_dumps_ab[k].a = a;
    g_dumps_ab[k].b = b;
    if (__builtin_expect((a >> DGRAN_SHIFT) == ((b - 1ull) >> DGRAN_SHIFT), 1)) {
        u32 h = dgran_hash(a >> DGRAN_SHIFT);
        g_dgran_prev[k] = g_dgran_head[h];
        g_dgran_head[h] = (u16)(k + 1);
    } else {
        g_dgran_prev[k] = 0;
        u32 mi = g_dmulti_head++ & (DMULTI_CAP - 1);
        u16 old = g_dmulti[mi];
        if (old) {
            u64 ogen = g_dumps[old - 1].gen;
            if (ogen > g_dmulti_oldest_evicted_gen) g_dmulti_oldest_evicted_gen = ogen;
        }
        g_dmulti[mi] = (u16)(k + 1);
    }
    g_dump_head = (k + 1) & (NDUMPS - 1);
    if (g_ndumps < NDUMPS) g_ndumps++;
    if (a < g_dlo) g_dlo = a;
    if (b > g_dhi) g_dhi = b;
    dump_pbloom_add(a, b);
    if (__builtin_expect((g_dump_pbloom_full || g_dump_pbloom_bits >= 4 * NDUMPS) && !(g_dump_gen % NDUMPS), 0)) dump_pbloom_rebuild();
    if (__builtin_expect((g_dump_gen & 0x7fffu) == 0, 0)) {
        draw_lock();
        vsh_dyn_epoch_bump();
        draw_unlock();
    }
    D.ce_snaps++;
}
static int dump_find_linear(u64 a) {
    draw_count(&g_didx_walks, 1);
    int head = g_dump_head, n = g_ndumps;
    int n1 = head < n ? head : n;
    int stop1 = head - n1;
    u64 lo = ~0ull, hi = 0;
    for (int k = head - 1; k >= stop1; k--) {
        u64 da = g_dumps_ab[k].a, db = g_dumps_ab[k].b;
        if (a >= da && a < db) return k;
        if (da < lo) lo = da;
        if (db > hi) hi = db;
    }
    int rem = n - n1;
    if (rem > 0) {
        int stop2 = NDUMPS - rem;
        for (int k = NDUMPS - 1; k >= stop2; k--) {
            u64 da = g_dumps_ab[k].a, db = g_dumps_ab[k].b;
            if (a >= da && a < db) return k;
            if (da < lo) lo = da;
            if (db > hi) hi = db;
        }
    }
    if (n > 0) { g_dlo = lo; g_dhi = hi; }
    return -1;
}
// the newest dump holding a, or -1
static inline int dump_find(u64 a) {
    if (!g_ndumps || a < g_dlo || a >= g_dhi) return -1;
    u64 pending = g_dump_gen - g_didx_synced;
    if (__builtin_expect(pending != 0, 0)) {
        // Draws can consume a table immediately after its dump. Probe up to
        // eight pending ranges (128 bytes) before consulting the granule chain.
        for (int j = 1; j <= 8 && (u64)j <= pending; j++) {
            int k = (g_dump_head + NDUMPS - j) & (NDUMPS - 1);
            if (a >= g_dumps_ab[k].a && a < g_dumps_ab[k].b) {
                draw_count(&g_didx_recent, 1);
                return k;
            }
        }
    }
    if (!dump_pbloom_maybe(a)) return -1;
    u64 min_gen = g_dump_gen > (u64)g_ndumps ? g_dump_gen - (u64)g_ndumps : 0;
    if (__builtin_expect(g_dmulti_oldest_evicted_gen <= min_gen, 1)) {
        int best_k = -1;
        u64 best_gen = min_gen;
        u32 h = dgran_hash(a >> DGRAN_SHIFT);
        u16 cur = g_dgran_head[h];
        u64 prev_gen = g_dump_gen + 1;
        int steps = 0;
        while (cur && steps < 32) {
            int k = cur - 1;
            u64 gen = g_dumps[k].gen;
            if (gen <= min_gen || gen >= prev_gen) break;
            u64 da = g_dumps_ab[k].a, db = g_dumps_ab[k].b;
            if ((da >> DGRAN_SHIFT) != ((db - 1ull) >> DGRAN_SHIFT) ||
                dgran_hash(da >> DGRAN_SHIFT) != h) break;
            if (a >= da && a < db) {
                best_k = k;
                best_gen = gen;
                break;
            }
            prev_gen = gen;
            cur = g_dgran_prev[k];
            steps++;
        }
        if (__builtin_expect(steps < 32, 1)) {
            u32 nm = g_dmulti_head < DMULTI_CAP ? g_dmulti_head : DMULTI_CAP;
            for (u32 i = 0; i < nm; i++) {
                u16 entry = g_dmulti[i];
                if (!entry) continue;
                int k = entry - 1;
                u64 gen = g_dumps[k].gen;
                if (gen <= best_gen) continue;
                if (a >= g_dumps_ab[k].a && a < g_dumps_ab[k].b) {
                    best_k = k;
                    best_gen = gen;
                }
            }
            if (best_k >= 0) draw_count(&g_didx_hits, 1);
            return best_k;
        }
    }
    return dump_find_linear(a);
}
// the newest dump holding a: its generation (0 if none) and end
static u64 in_dump(u64 a, u64* end) {
    int k = dump_find(a);
    if (k < 0) return 0;
    *end = g_dumps[k].b;
    return g_dumps[k].gen;
}

static u64 tex_sum(const u8* p, u64 n);
static u64 dma_done_tl(void);
static int vram_vb_lookup(u64 base, u64 bytes, u64* out_va, u16* out_idx, int* out_is_span);
static u64 g_vram_gen = 1;

// Bit 47 of the 48-bit V# base address (w1 bit 15 = 0x8000u) is never set on PS4 guest VAs
// (< 42 bits), SHADOW_VA, or VRAM_CACHE_VA, so it flags a pre-resolved 47-bit Vulkan BDA.
static inline int encode_direct_vsharp_nostat(u32* v, u32 w1, u64 dev, u64 bytes) {
    if (!dev || (dev & 3) || !bytes || dev + bytes <= dev || dev + bytes >= (1ull << 47))
        return 0;
    v[0] = (u32)dev;
    v[1] = (w1 & 0xffff0000u) | (u32)((dev >> 32) & 0x7fffu) | 0x8000u;
    return 1;
}
static inline int encode_direct_vsharp(u32* v, u32 w1, u64 dev, u64 bytes) {
    if (!encode_direct_vsharp_nostat(v, w1, dev, bytes)) return 0;
    D.vsharp_direct++;
    return 1;
}

// 3-epoch 2-way set-associative memo cache (2048 sets x 2 ways = 4096 entries, 64B/set) for
// V# descriptors:
//   - Static VRAM hits (VSH_F_VRAM / VSH_F_VRAM_SPAN): keyed by g_vsh_static_epoch, surviving
//     across batch boundaries, stream growth, and CE dumps (every write/stream/dump/DMA
//     overlapping a promoted VRAM chunk/span drops it and bumps g_vsh_static_epoch). `dgen`
//     tracks the last batch epoch that refreshed last_tl/last_used on g_vram_cht/g_vram_ht so
//     hits 2..N in a batch touch only this single 64B cache line.
//   - Non-VRAM static hits/misses: keyed by g_vsh_frame_epoch (advances VRAM candidates every
//     frame and picks up new promotions immediately), checking dgen/aux against g_dump_pbloom
//     and g_sbloom only when dumps/streams actually grew.
//   - Reused stream/dump snaps (VSH_F_STREAM / VSH_F_DUMP): keyed by g_vsh_batch_epoch with
//     2-hit admission (admitted on D.snapc[] hit so one-shot per-draw stream CBs never evict
//     static VRAM entries).
#define VSH_CACHE_SETS 2048
_Static_assert((VSH_CACHE_SETS & (VSH_CACHE_SETS - 1)) == 0, "VSH_CACHE_SETS must be power of 2");
#define VSH_F_RET       0x04u
#define VSH_F_VRAM      0x08u  // Region A chunk (aux = g_vram_cht index)
#define VSH_F_VRAM_SPAN 0x10u  // Region B span (aux = g_vram_ht index)
#define VSH_F_DIRECT    0x20u
#define VSH_F_STREAM    0x40u
#define VSH_F_DUMP      0x80u
typedef struct {
    u32 w0, w1, w2, w3;
    u32 out_w0, out_w1;
    u16 epoch;
    u16 dgen;  // VSH_F_VRAM*: last touched batch epoch; else: (u16)g_dump_gen
    u16 aux;   // VSH_F_VRAM*: g_vram_cht/g_vram_ht idx; otherwise: (u16)g_stream_gen
    u8 flags;  // bits 0-1: allow_vram, bits 2..7: VSH_F_*
    u8 lru;    // stored in way[0].lru (0 or 1)
} VshCacheWay;
_Static_assert(offsetof(VshCacheWay, out_w0) == 4 * sizeof(u32), "V# key is the first four words");
_Static_assert(sizeof(VshCacheWay) == 32, "VshCacheWay is 32 bytes");
typedef struct {
    VshCacheWay way[2];
} VshCacheSet;
_Static_assert(sizeof(VshCacheSet) == 64, "VshCacheSet fits in one cache line");
static _Alignas(64) VshCacheSet g_vsh_cache[VSH_CACHE_SETS];
static u16 g_vsh_static_epoch = 1;
static u16 g_vsh_frame_epoch = 1;
static u16 g_vsh_batch_epoch = 1;

static void vsh_cache_clear_all(void) {
    memset(g_vsh_cache, 0, sizeof g_vsh_cache);
    g_vsh_static_epoch = 1;
    g_vsh_frame_epoch = 1;
    g_vsh_batch_epoch = 1;
}

static inline void vsh_frame_epoch_bump(void) {
    if (__builtin_expect(++g_vsh_frame_epoch == 0, 0)) vsh_cache_clear_all();
}

static inline void vsh_static_epoch_bump(void) {
    if (__builtin_expect(++g_vsh_static_epoch == 0 || ++g_vsh_frame_epoch == 0, 0))
        vsh_cache_clear_all();
}

static inline void vsh_batch_epoch_bump(void) {
    if (__builtin_expect(++g_vsh_batch_epoch == 0, 0)) vsh_cache_clear_all();
}

static inline void vsh_dyn_epoch_bump(void) {
    if (__builtin_expect(++g_vsh_batch_epoch == 0 || ++g_vsh_frame_epoch == 0, 0))
        vsh_cache_clear_all();
}

static inline int use_vsh_cache(void) {
    static int v = -1;
    if (__builtin_expect(v < 0, 0)) {
        const char* e = getenv("D1_NO_VSH_CACHE");
        v = !(e && *e && strcmp(e, "0"));
    }
    return v;
}

static inline u32 vsh_cache_set(u32 w0, u32 w1, u32 w2, u32 w3, int allow_vram) {
    u64 h = ((u64)w0 | ((u64)w1 << 32)) ^ ((u64)w2 * 0x9E3779B97F4A7C15ull) ^
            ((u64)w3 << 13) ^ (u64)(u32)allow_vram;
    return (u32)((h * 0x9E3779B97F4A7C15ull) >> 53);
}

static inline int vsh_way_live(const VshCacheWay* w, u16 st_ep, u16 fr_ep, u16 ba_ep) {
    u8 fl = w->flags;
    u16 want = (fl & (VSH_F_STREAM | VSH_F_DUMP)) ? ba_ep
             : (fl & (VSH_F_VRAM | VSH_F_VRAM_SPAN)) ? st_ep : fr_ep;
    return w->epoch == want;
}

static inline void vsh_cache_store(VshCacheSet* set, u32 w0, u32 w1, u32 w2, u32 w3,
                                   u32 out_w0, u32 out_w1, u8 flags, u16 epoch, u16 dgen, u16 aux) {
    u16 st_ep = g_vsh_static_epoch, fr_ep = g_vsh_frame_epoch, ba_ep = g_vsh_batch_epoch;
    int slot;
    if (!vsh_way_live(&set->way[0], st_ep, fr_ep, ba_ep)) slot = 0;
    else if (!vsh_way_live(&set->way[1], st_ep, fr_ep, ba_ep)) slot = 1;
    else if (set->way[0].w0 == w0 && set->way[0].w1 == w1 && set->way[0].w2 == w2 &&
             set->way[0].w3 == w3 && (set->way[0].flags & 3u) == (flags & 3u)) slot = 0;
    else if (set->way[1].w0 == w0 && set->way[1].w1 == w1 && set->way[1].w2 == w2 &&
             set->way[1].w3 == w3 && (set->way[1].flags & 3u) == (flags & 3u)) slot = 1;
    else if (flags & (VSH_F_STREAM | VSH_F_DUMP)) {
        int v0 = (set->way[0].flags & (VSH_F_VRAM | VSH_F_VRAM_SPAN)) != 0;
        int v1 = (set->way[1].flags & (VSH_F_VRAM | VSH_F_VRAM_SPAN)) != 0;
        slot = (v0 != v1) ? (v0 ? 1 : 0) : (set->way[0].lru & 1u);
    } else slot = set->way[0].lru & 1u;
    VshCacheWay* dst = &set->way[slot];
    dst->w0 = w0;
    dst->w1 = w1;
    dst->w2 = w2;
    dst->w3 = w3;
    dst->out_w0 = out_w0;
    dst->out_w1 = out_w1;
    dst->epoch = epoch;
    dst->dgen = dgen;
    dst->aux = aux;
    dst->flags = flags;
    set->way[0].lru = (u8)(slot ^ 1);
}

// A buffer descriptor (V#) at v whose memory is inside a command stream or CE dump: copy that
// memory into the shadow ring now and point the descriptor at the copy. For static read-only
// buffers outside streams/dumps (when allow_vram != 0), redirect into the DEVICE_LOCAL VRAM slab
// once promoted, or encode a direct 47-bit Vulkan BDA (bit 47 flag) when contiguous in vk.imp[]
// so shaders bypass the page-table walk. Safety: gcn_translate.c only translates read-only V# ops
// (s_buffer_load, buffer_load_*, tbuffer_load_*); buffer_store_* / atomic ops are rejected as
// unsupported before flat_mark_vsharp() and no PhysicalStorageBuffer stores are emitted.
// allow_vram == 1: proven V# from flat_mark_vsharp() or user_vsharp_mask; allow_vram == 2:
// heuristic user-data scan (requires nonzero DATA_FORMAT bits 18:15 to avoid misclassifying
// 64-bit pointer pairs, and does not rewrite arbitrary vk.imp[] pointers).
// Needs D.m held.
static int snap_vsharp_valid(u32* v, int allow_vram) {
    u32 w0 = v[0], w1 = v[1], w2 = v[2], w3 = v[3];
    u64 base = w0 | (u64)(w1 & 0xffff) << 32;
    if (base >= VRAM_CACHE_VA && base < SHADOW_VA + SHADOW_SIZE) return 0;
    D.n_snap++;
    // The active command stream already has a batch-local snapshot index.
    // Skip the unrelated static descriptor lookup for this common case.
    u64 room = !d1_split && g_nstreams && base >= g_streams[g_shit].a && base < g_streams[g_shit].b
             ? g_streams[g_shit].b - base : 0;
    int use_cache = D.vsh_cache_on && !room;
    VshCacheSet* cset = NULL;
    u16 cur_st_ep = g_vsh_static_epoch;
    u16 cur_fr_ep = g_vsh_frame_epoch;
    u16 cur_ba_ep = g_vsh_batch_epoch;
    if (__builtin_expect(use_cache, 1)) {
        cset = &g_vsh_cache[vsh_cache_set(w0, w1, w2, w3, allow_vram)];
        for (int w = 0; w < 2; w++) {
            VshCacheWay* ce = &cset->way[w];
            if (memcmp(ce, v, 4 * sizeof *v)) continue;
            u8 fl = ce->flags;
            if ((fl & 3u) != (u8)allow_vram) continue;
            if (__builtin_expect((fl & (VSH_F_VRAM | VSH_F_VRAM_SPAN)) != 0, 1)) {
                if (__builtin_expect(ce->epoch != cur_st_ep, 0)) break;
                if (__builtin_expect(ce->dgen != cur_ba_ep, 0)) {
                    if (!vram_touch_vsh_idx(ce->aux, (fl & VSH_F_VRAM_SPAN) != 0)) break;
                    ce->dgen = cur_ba_ep;
                }
                cset->way[0].lru = (u8)(w ^ 1);
                D.vsh_cache_hits++;
                v[0] = ce->out_w0;
                v[1] = ce->out_w1;
                D.vram_vb_hits++;
                if (fl & VSH_F_DIRECT) D.vsharp_direct++;
                return 1;
            }
            if (fl & (VSH_F_STREAM | VSH_F_DUMP)) {
                if (ce->epoch != cur_ba_ep || ce->aux != (u16)g_stream_gen) break;
                if ((fl & VSH_F_DUMP) && ce->dgen != (u16)g_dump_gen) break;
                if (__builtin_expect(D.ndma != 0 && dma_dst_overlap(base, 16), 0)) break;
                cset->way[0].lru = (u8)(w ^ 1);
                D.vsh_cache_hits++;
                v[0] = ce->out_w0;
                v[1] = ce->out_w1;
                if (fl & VSH_F_DIRECT) D.vsharp_direct++;
                D.snap_reuse++;
                D.cb_snaps++;
                if (fl & VSH_F_DUMP) D.dump_snaps++;
                return 1;
            }
            // Non-VRAM static entry (direct guest BDA or verified static miss)
            if (ce->epoch != cur_fr_ep) break;
            int ok = 1;
            if (!d1_split && ce->dgen != (u16)g_dump_gen && g_ndumps) {
                if (base >= g_dlo && base < g_dhi && dump_pbloom_maybe(base)) ok = 0;
                else ce->dgen = (u16)g_dump_gen;
            }
            if (!d1_split && ok && ce->aux != (u16)g_stream_gen && g_nstreams) {
                if (base >= g_slo && base < g_shi && sbloom_maybe(base)) ok = 0;
                else ce->aux = (u16)g_stream_gen;
            }
            if (ok && __builtin_expect(D.ndma != 0, 0)) {
                u32 stride = (w1 >> 16) & 0x3fff;
                u64 chk_len = (u64)w2 * (stride ? stride : 1);
                if (dma_dst_overlap(base, chk_len)) ok = 0;
            }
            if (__builtin_expect(ok, 1)) {
                cset->way[0].lru = (u8)(w ^ 1);
                D.vsh_cache_hits++;
                if (fl & VSH_F_RET) {
                    v[0] = ce->out_w0;
                    v[1] = ce->out_w1;
                    if (fl & VSH_F_DIRECT) D.vsharp_direct++;
                    return 1;
                }
                return 0;
            }
            break;
        }
    }
    u32 stride = (w1 >> 16) & 0x3fff;
    u64 raw_bytes = (u64)w2 * (stride ? stride : 1);
    u64 end = base + raw_bytes;
    if (end < base) end = ~0ull;
    wb_watch_check(base, raw_bytes, allow_vram == 1 ? 0 : 4);
    if (!room && !d1_split) room = in_stream(base);
    u64 gen = 0;
    if (!room) {
        if (!d1_split && g_ndumps && base >= g_dlo && base < g_dhi && dump_pbloom_maybe(base)) {
            u64 dend = 0;
            gen = in_dump(base, &dend);
            if (gen) room = dend - base;  // at least what the dump wrote; more if the memory after it is valid
        }
        if (!room) {
            int direct = allow_vram && D.direct_vsharp_on;
            int ret = 0, is_vram = 0, is_vram_span = 0, is_direct = 0, is_wb_vram = 0;
            u16 vram_idx = 0;
            if (allow_vram == 1 && direct && g_nwb_watch && base < g_wb_hi && end > g_wb_lo) {
                for (int wi = 0; wi < g_nwb_watch; wi++) {
                    WbWatch* w = &g_wb_watch[wi];
                    if (w->vram_only && !__atomic_load_n(&w->vram_demoted, __ATOMIC_ACQUIRE) &&
                        w->vram_dev && base >= w->addr && end <= w->end) {
                        if (encode_direct_vsharp(v, w1, w->vram_dev + (base - w->addr), raw_bytes)) {
                            is_direct = 1;
                            is_wb_vram = 1;
                            ret = 1;
                            break;
                        }
                    }
                }
            }
            if (!ret && allow_vram && (allow_vram == 1 || (w3 & 0x78000u))) {
                if (D.vram_ok && raw_bytes >= 64 && raw_bytes <= (16u << 20)) {
                    u64 vva = 0;
                    if (vram_vb_lookup(base, raw_bytes, &vva, &vram_idx, &is_vram_span)) {
                        is_vram = 1;
                        if (direct && D.vram_dev &&
                            encode_direct_vsharp(v, w1, D.vram_dev + (vva - VRAM_CACHE_VA), raw_bytes)) {
                            is_direct = 1;
                        } else {
                            v[0] = (u32)vva;
                            v[1] = (w1 & 0xffff0000u) | (u32)((vva >> 32) & 0xffff);
                        }
                        ret = 1;
                    }
                }
                if (!ret && direct && allow_vram == 1 && base >= 0x10000 && raw_bytes > 0) {
                    u64 chk = raw_bytes < 16 ? 16 : ((raw_bytes + 3ull) & ~3ull);
                    u64 gdev = 0;
                    if (d1_vk_guest_dev(base, chk, &gdev) == 0 &&
                        encode_direct_vsharp(v, w1, gdev, raw_bytes)) {
                        is_direct = 1;
                        ret = 1;
                    }
                }
            }
            if (__builtin_expect(use_cache, 1) &&
                !(D.ndma && dma_dst_overlap(base, end - base)) &&
                (is_wb_vram || !(g_nwb_watch && base < g_wb_hi && end > g_wb_lo))) {
                u8 fl = (u8)allow_vram | (ret ? VSH_F_RET : 0) |
                        (is_vram ? (is_vram_span ? VSH_F_VRAM_SPAN : VSH_F_VRAM) : 0) |
                        (is_direct ? VSH_F_DIRECT : 0);
                if (is_vram) {
                    vsh_cache_store(cset, w0, w1, w2, w3, v[0], v[1], fl,
                                    g_vsh_static_epoch, g_vsh_batch_epoch, vram_idx);
                } else {
                    vsh_cache_store(cset, w0, w1, w2, w3, ret ? v[0] : 0, ret ? v[1] : 0, fl,
                                    g_vsh_frame_epoch, (u16)g_dump_gen, (u16)g_stream_gen);
                }
            }
            return ret;
        }
    }
    if (__builtin_expect(D.ndma != 0 && dma_dst_overlap(base, 16), 0)) return 0;  // a DMA copy into it is still to run
    u64 bytes = raw_bytes;
    if (bytes > 65536) bytes = 65536;
    // Stream/dump memory doesn't change within a batch for the same generation, so one copy per
    // buffer per batch is enough; check snapc before calling d1_mem_valid on oversized reads.
    u32 h = (u32)(((base >> 2) * 0x9E3779B97F4A7C15ull) >> 53);
    typeof(D.snapc[0][0])* set = D.snapc[h];
    u64 batch = D.flushes + 1;
    int way = set[0].base == base ? 0 : set[1].base == base ? 1 :
              set[0].batch != batch ? 0 : set[1].batch != batch ? 1 :
              set[0].off > set[1].off;  // replace the older allocation
    typeof(set) entry = &set[way];
    u64 nb, copied_bytes;
    int snapc_hit = 0;
    if (entry->base == base && entry->batch == batch && entry->gen == gen && bytes <= entry->bytes) {
        nb = SHADOW_VA + entry->off;
        copied_bytes = entry->bytes;
        D.snap_reuse++;
        snapc_hit = 1;
    } else {
        if (bytes > room && !(gen && d1_mem_valid_fast(base, bytes))) bytes = room;
        u32 need = (u32)((bytes + 63) & ~63ull);
        if ((u64)D.sh_off + need > D.sh_end) { D.snap_fail++; return 0; }
        memcpy(D.sh_map + D.sh_off, (const void*)(uintptr_t)base, bytes);
        D.n_snapcopy++; D.snap_bytes += bytes;
        nb = SHADOW_VA + D.sh_off;
        copied_bytes = bytes;
        *entry = (typeof(*entry)){base, batch, gen, D.sh_off, (u32)bytes};
        D.sh_off += need;
    }
    if (gen) D.dump_snaps++;
    D.cb_snaps++;
    int is_direct = 0;
    if (allow_vram && D.direct_vsharp_on && D.sh_dev && raw_bytes <= copied_bytes &&
        encode_direct_vsharp(v, w1, D.sh_dev + (nb - SHADOW_VA), raw_bytes)) {
        is_direct = 1;
    } else {
        v[0] = (u32)nb;
        v[1] = (w1 & 0xffff0000u) | (u32)((nb >> 32) & 0xffff);
    }
    // Only other streams and dumps need a memoized range lookup. Admit
    // them on the second use to keep one-shot buffers out of the V# cache.
    if (__builtin_expect(use_cache && snapc_hit, 0) &&
        !(g_nwb_watch && base < g_wb_hi && end > g_wb_lo)) {
        u8 fl = (u8)allow_vram | VSH_F_RET | (is_direct ? VSH_F_DIRECT : 0) |
                (gen ? VSH_F_DUMP : VSH_F_STREAM);
        vsh_cache_store(cset, w0, w1, w2, w3, v[0], v[1], fl, g_vsh_batch_epoch, (u16)g_dump_gen, (u16)g_stream_gen);
    }
    return 1;
}

// Reject pointer pairs and already rewritten descriptors before entering the
// snapshot path. The user SGPR scan ignores empty buffers even for statistics.
static inline int snap_vsharp_ex(u32* v, int allow_vram) {
    u32 w3 = v[3], w2 = v[2];
    if ((w3 >> 30) || !(w3 & (allow_vram == 1 ? 0xfffu : 7u)) || w2 > 0x1000000) return 0;
    u32 w0 = v[0], w1 = v[1];
    if ((w1 & 0x8000u) || (w0 & 3u) || (!w0 && !(w1 & 0xffffu))) return 0;
    if (!w2) { D.n_snap++; return 0; }
    return snap_vsharp_valid(v, allow_vram);
}
static int snap_vsharp(u32* v) { return snap_vsharp_ex(v, 0); }

static int use_user_mask(void) {
    static int v = -1;
    if (v < 0) {
        const char* e = getenv("D1_NO_USER_MASK");
        v = !(e && *e && strcmp(e, "0"));
    }
    return v;
}

static void snap_user_vsharps(u32* u, u16 mask, u16 vsharp_mask) {
    int direct = D.direct_vsharp_on;
    if (!mask && !vsharp_mask) return;
    if (!D.vram_ok && !direct && (d1_split || (!g_nstreams && !g_ndumps))) return;
    if (!D.sh_ok && !D.vram_ok && !direct) return;
    if (!mask) {
        u32 vm = vsharp_mask & 0x1fffu;
        while (vm) {
            int i = __builtin_ctz(vm);
            vm &= vm - 1u;
            if (u[i + 2] && snap_vsharp_ex(&u[i], 1))
                vm &= ~(0xFu << i);
        }
        return;
    }
    u32 active = ((u32)vsharp_mask | (u32)mask | ((u32)mask >> 1) | ((u32)mask >> 2) | ((u32)mask >> 3)) & 0x1fffu;
    while (active) {
        int i = __builtin_ctz(active);
        active &= active - 1u;
        int proven = (vsharp_mask & (1u << i)) != 0;
        if (u[i + 2] && snap_vsharp_ex(&u[i], proven ? 1 : 2))
            active &= ~(0xFu << i);
    }
}

// User data with 64-bit pointers into memory a table dump went to: shaders read it at GPU time
// (some build buffer descriptors from such a pointer), by when later dumps may have overwritten
// it. The first draw that points at a dump copies it (as it is now, which is what the dump wrote)
// and later draws pointing at the same dump use that copy.
static void redirect_user_dumps(u32* u, u16 mask) {
    if (!g_ndumps) return;
    if (!mask) { D.dump_user_skipped += 15; return; }
    u32 active = ((u32)mask | ((u32)mask >> 1)) & 0x7fffu;
    D.dump_user_skipped += (u64)(15 - __builtin_popcount(active));
    u64 dlo = g_dlo, dhi = g_dhi;
    u32 dlo_hi = (u32)(dlo >> 32), dhi_span = (u32)(dhi >> 32) - dlo_hi;
    while (active) {
        int i = __builtin_ctz(active);
        active &= active - 1u;
        u32 hi = u[i + 1];
        if (__builtin_expect((u32)(hi - dlo_hi) > dhi_span, 1)) continue;
        u64 v = (u64)u[i] | ((u64)hi << 32);
        if (v < dlo || v >= dhi || !dump_pbloom_maybe(v)) continue;
        int k = dump_find(v);
        if (k < 0) continue;
        if (g_dumps[k].batch != D.flushes + 1 || !g_dumps[k].nb) {
            u64 len = g_dumps[k].b - g_dumps[k].a;
            u32 need = (u32)((len + 63) & ~63ull);
            if ((u64)D.sh_off + need > D.sh_end) { D.ce_fail++; continue; }
            if (__builtin_expect(!D.ndma, 1))
                memcpy(D.sh_map + D.sh_off, (const void*)(uintptr_t)g_dumps[k].a, len);
            else
                dma_read_locked(g_dumps[k].a, D.sh_map + D.sh_off, len);
            g_dumps[k].nb = SHADOW_VA + D.sh_off;
            g_dumps[k].batch = D.flushes + 1;
            D.sh_off += need;
            D.dump_copies++;
        }
        u64 nv = g_dumps[k].nb + (v - g_dumps[k].a);
        u[i] = (u32)nv; u[i + 1] = (u32)(nv >> 32);
        D.redirected++;
        active &= ~(1u << (i + 1));
    }
}
static void redirect_user(u32* u, u16 mask) {
    if (!mask) return;
    for (int i = 0; i + 1 < 16; i++) {
        if (!(mask & (3u << i))) continue;
        u64 v = u[i] | (u64)u[i + 1] << 32;
        if (!v || (v >> 40) || !act_maybe(v)) continue;
        for (int j = 1; j <= D.nact; j++) {
            int k = (D.act_head - j + MAX_ACTIVE) % MAX_ACTIVE;
            if (v >= D.act[k].a && v < D.act[k].a + D.act[k].len) {
                if (D.act[k].slot < 0) break;  // its copy is gone: the guest memory has the latest table
                u64 nv = D.act[k].s + (v - D.act[k].a);
                u[i] = (u32)nv; u[i + 1] = (u32)(nv >> 32);
                D.redirected++;
                i++;
                break;
            }
        }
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
static void wb_watch_activate_pending(void);
int d1_draw_cp_write(u64 addr, const void* src, u64 len, int label) {
    if (d1_split && !label) d1_split_drain(DRAIN_WRITE);
    if (!D.ok || !len) return 0;
    int taken = 0;
    int cp_in_dma = 0;
    u64 cp_seq = ~0ull;
    draw_lock();
    // While a submitted batch may still be running, a CPU write could change memory under it:
    // the write goes into a new batch, ordered after it.
    if (!D.recording && (any_pending() || dma_overlap(addr, len))) { begin_batch(); D.deferring = 1; }
    if (D.recording) {
        // A label (fence value) must not land before the draws ahead of it have run.
        int clash = label || D.deferring || D.nwr >= MAX_WRITES || dma_overlap(addr, len);
        for (int i = 0; i < D.nwr && !clash; i++)
            if (addr < D.wr[i].b && addr + len > D.wr[i].a) clash = 1;
        VkBuffer buf; u64 off;
        if (clash && !(addr & 3) && !(len & 3) && len <= 65536 && d1_vk_guest_buffer(addr, len, &buf, &off) == 0) {
            if (label && !sync_labels_opt() && len <= 8) {
                int coalesced = 0;
                for (int i = 0; i < D.nplab; i++) {
                    PendingLabel* p = &D.plab[i];
                    if (p->buf == buf && p->off == off && p->len == (u32)len) {
                        memcpy(p->data, src, len);
                        D.labels++;
                        D.labels_coalesced++;
                        D.deferring = 1;
                        coalesced = 1;
                        break;
                    }
                    if ((p->buf == buf && off < p->off + p->len && p->off < off + len) ||
                        (addr < p->addr + p->len && p->addr < addr + len)) {
                        end_rendering();
                        flush_pending_labels();
                        break;
                    }
                }
                if (!coalesced) {
                    if (D.nplab >= MAX_PENDING_LABELS) {
                        end_rendering();
                        flush_pending_labels();
                    }
                    PendingLabel* p = &D.plab[D.nplab++];
                    p->buf = buf;
                    p->off = off;
                    p->addr = addr;
                    p->len = (u32)len;
                    memcpy(p->data, src, len);
                    if (addr < D.plab_lo) D.plab_lo = addr;
                    if (addr + len > D.plab_hi) D.plab_hi = addr + len;
                    D.deferring = 1;
                    D.labels++;
                    D.labels_deferred++;
                }
                taken = 1;
            } else {
                end_rendering();
                if (label || plab_overlap(addr, len))
                    flush_pending_labels();
                if (!label && (D.ndma & 511) == 511) dma_prune();
                if (D.buf_wr_stage || D.buf_rd_stage || D.label_wr_pending) {
                    BarList bl = {0};
                    VkPipelineStageFlags2 ss = D.buf_wr_stage | D.buf_rd_stage |
                                               (D.label_wr_pending ? VK_PIPELINE_STAGE_2_COPY_BIT : 0);
                    VkAccessFlags2 sa = D.buf_wr_access |
                                        (D.label_wr_pending ? VK_ACCESS_2_TRANSFER_WRITE_BIT : 0);
                    bar_add_mem(&bl, ss, sa,
                                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
                    bar_flush(&bl);
                    D.buf_wr_stage = 0; D.buf_wr_access = 0; D.buf_rd_stage = 0;
                    D.label_wr_pending = 0;
                } else {
                    D.ndma_burst = 0;
                }
                u64 aligned = (len + 255ull) & ~255ull;
                if (!label && D.ndma < MAX_DMA && (u64)D.up_off + aligned <= D.up_end) {
                    // Through the HOST_CACHED upload ring, and noted like a staged DMA copy: the
                    // command processor's own reads (flattened descriptor loads) see it with zero GPU wait.
                    memcpy(D.up_map + D.up_off, src, len);
                    VkBufferCopy c = {D.up_off, off, len};
                    vkCmdCopyBuffer(D.cb, D.up_buf, buf, 1, &c);
                    cp_seq = d1_split ? ++D.dma_seq : 0;
                    D.dma[D.ndma] = (typeof(D.dma[0])){addr, addr + len, (u64)(uintptr_t)(D.up_map + D.up_off), D.tl_val + 1, cp_seq, 0, 0, 1};
                    dma_note(&D.dma[D.ndma++]);
                    D.dma_gen++;
                    if (!d1_split) d1_draw_ndma = D.ndma;
                    D.up_off += (u32)aligned;
                    D.cp_staged++;
                    cp_in_dma = 1;
                } else vkCmdUpdateBuffer(D.cb, buf, off, len, src);
                D.buf_wr_stage |= VK_PIPELINE_STAGE_2_COPY_BIT;
                D.buf_wr_access |= VK_ACCESS_2_TRANSFER_WRITE_BIT;
                D.deferring = 1;
                if (label) D.labels++; else D.deferred++;
                taken = 1;
            }
        } else if (clash) {
            D.why[6]++;
            flush_locked();  // can't put it in the batch: run the batch first
        }
    }
    if (!taken && D.nwr < MAX_WRITES) { D.wr[D.nwr].a = addr; D.wr[D.nwr].b = addr + len; D.nwr++; }
    if (!label) {
        if (taken) tex_note_write(addr, len);
        else tex_note_host_range(addr, vram_write_end(addr, len));
        vram_cache_invalidate(addr, len);
    }
    draw_unlock();
    if (d1_split && !label && taken) {
        if (cp_in_dma) g_pend.next_seq = cp_seq;
        pend_note(addr, addr + len, cp_in_dma ? cp_seq : ~0ull);
    }
    return taken;
}

// ------------------------------------------------------------------------------------------
// DMA_DATA. A copy or fill used to submit everything recorded, wait for the GPU, and then copy on
// the CPU: a full stop once or twice a frame. Now it goes into the batch as a GPU copy, in order
// with the draws around it. Small copies are snapshotted into HOST_CACHED D.up_map (staged = 1)
// so dma_read_locked() never waits on the GPU for fills, staged copies, current-batch entries, or
// unrelated submitted batches. D1_SYNC_DMA=1: old way.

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
    if (a < D.dma_lo) { D.dma_lo = a; if (!d1_split) d1_draw_dma_lo = a; }
    if (b > D.dma_hi) { D.dma_hi = b; if (!d1_split) d1_draw_dma_hi = b; }
}
static void dma_note(const typeof(D.dma[0])* e) {
    dma_bounds_add(e->a, e->b);
    dma_bits_set(D.dma_bd, e->a, e->b);
    dma_bits_set(D.dma_ba, e->a, e->b);
    // Unstaged copy sources live in guest memory and must be protected while in flight.
    if (!e->fill && !e->staged) {
        dma_bounds_add(e->src, e->src + (e->b - e->a));
        dma_bits_set(D.dma_ba, e->src, e->src + (e->b - e->a));
    }
}
static u64 dma_done_tl(void) {
    u64 done = D.retired_tl;
    if (D.tl) {
        u64 sv = 0;
        if (vkGetSemaphoreCounterValue(D.dev, D.tl, &sv) == VK_SUCCESS && sv > done) done = sv;
    }
    return done;
}
static void dma_prune_with(u64 done) {
    if (!D.ndma) return;
    int n = 0;
    D.dma_lo = ~0ull; D.dma_hi = 0;
    memset(D.dma_bd, 0, sizeof D.dma_bd); memset(D.dma_ba, 0, sizeof D.dma_ba); D.dma_big = 0;
    for (int i = 0; i < D.ndma; i++)
        if (D.dma[i].tl > done) {
            D.dma[n++] = D.dma[i];
            dma_note(&D.dma[i]);
        }
    D.ndma = n;
    if (!d1_split) {
        d1_draw_ndma = n;
        d1_draw_dma_lo = D.dma_lo;
        d1_draw_dma_hi = D.dma_hi;
    }
    pend_publish_done();
}
static void dma_prune(void) {
    if (!D.ndma || !D.tl) return;
    dma_prune_with(dma_done_tl());
}
static int dma_overlap(u64 a, u64 len) {
    if (!D.ndma || a >= D.dma_hi || a + len <= D.dma_lo || !dma_bits_maybe(D.dma_ba, a, len)) return 0;
    u64 done = dma_done_tl();
    for (int i = D.ndma - 1; i >= 0; i--) {
        if (D.dma[i].tl <= done) break;  // monotonic tl: all older entries finished
        if (a < D.dma[i].b && D.dma[i].a < a + len) return 1;
        // Protect in-flight unstaged copy sources until their batch completes on the GPU.
        if (!D.dma[i].fill && !D.dma[i].staged && a < D.dma[i].src + (D.dma[i].b - D.dma[i].a) && D.dma[i].src < a + len) return 1;
    }
    return 0;
}

// Compute the exact minimum submitted timeline value (> done) that must complete before
// dma_read_upto(a, out, len, lim, done) can read [a, a+len) cleanly. Returns 0 when zero GPU
// wait is needed (covered by fills, staged host snapshots, current-batch entries, or disjoint).
static u64 dma_need_tl(u64 a, u64 len, int lim, u64 done, int depth) {
    if (!len || !lim) return 0;
    if (depth > 16) return D.tl_val;
    struct { u64 lo, hi; } rem[32];
    int nrem = 1;
    rem[0].lo = a; rem[0].hi = a + len;
    u64 need = 0;
    if (lim > D.ndma) lim = D.ndma;
    for (int i = lim - 1; i >= 0 && nrem > 0; i--) {
        if (D.dma[i].tl <= done) break;  // monotonic tl: all earlier entries are already in guest RAM
        u64 da = D.dma[i].a, db = D.dma[i].b;
        if (db <= a || da >= a + len) continue;
        for (int r = 0; r < nrem; r++) {
            u64 rlo = rem[r].lo, rhi = rem[r].hi;
            u64 ilo = rlo > da ? rlo : da;
            u64 ihi = rhi < db ? rhi : db;
            if (ilo >= ihi) continue;
            // Remove [ilo, ihi) from uncovered list when possible.
            if (ilo == rlo && ihi == rhi) {
                rem[r] = rem[--nrem];
                r--;
            } else if (ilo == rlo) {
                rem[r].lo = ihi;
            } else if (ihi == rhi) {
                rem[r].hi = ilo;
            } else if (nrem < 32) {
                rem[r].hi = ilo;
                rem[nrem].lo = ihi;
                rem[nrem].hi = rhi;
                nrem++;
            }
            if (D.dma[i].fill || D.dma[i].staged) {
                // Self-contained fill or HOST_CACHED snapshot: zero GPU wait.
            } else if (D.dma[i].tl > D.tl_val) {
                // Current unsubmitted batch unstaged copy: check its source recursively.
                u64 sub = dma_need_tl(D.dma[i].src + (ilo - da), ihi - ilo, i, done, depth + 1);
                if (sub > need) need = sub;
            } else {
                // Submitted, unfinished, non-fill, non-staged entry overlapping uncovered bytes.
                if (D.dma[i].tl > need) need = D.dma[i].tl;
            }
        }
    }
    return need;
}

// These reads come after waits, or go to an address noted earlier: the game may have freed the memory by now. Zeros then.
// A staged copy's source is in our own upload ring, not the game's memory.
static void guest_copy(void* out, u64 a, u64 len) {
    u64 up = (u64)(uintptr_t)D.up_map;
    if ((up && a >= up && a + len <= up + UPLOAD_SIZE) || !d1_mem_valid || d1_mem_valid(a, len))
        memcpy(out, (const void*)(uintptr_t)a, len);
    else
        memset(out, 0, len);
}

// Copy guest memory [a, a+len) as it will be once the DMAs recorded so far (the first lim) have run.
// Entries with tl <= done are already in guest memory; entries with tl > done are applied in order.
static void dma_read_upto(u64 a, void* out, u64 len, int lim, u64 done) {
    guest_copy(out, a, len);
    if (lim > D.ndma) lim = D.ndma;
    for (int i = 0; i < lim; i++) {
        if (D.dma[i].tl <= done) continue;
        // Submitted unstaged entries with tl > done only survive here if completely shadowed by a
        // later fill/staged entry (otherwise dma_need_tl waited for them); skip dead work.
        if (!D.dma[i].fill && !D.dma[i].staged && D.dma[i].tl <= D.tl_val) continue;
        u64 lo = a > D.dma[i].a ? a : D.dma[i].a, hi = a + len < D.dma[i].b ? a + len : D.dma[i].b;
        if (lo >= hi) continue;
        u8* o = (u8*)out + (lo - a);
        if (D.dma[i].fill) {
            for (u64 x = lo; x < hi; x++) *o++ = (u8)(D.dma[i].val >> (8 * ((x - D.dma[i].a) & 3)));
        } else if (D.dma[i].staged) {
            memcpy(o, (const void*)(uintptr_t)(D.dma[i].src + (lo - D.dma[i].a)), hi - lo);
        } else {
            dma_read_upto(D.dma[i].src + (lo - D.dma[i].a), o, hi - lo, i, done);  // the source as it was when copy i ran
        }
    }
}
static void dma_read_locked(u64 a, void* out, u64 len) {
    if (!len) return;
    if (!dma_dst_overlap(a, len)) { guest_copy(out, a, len); return; }
    u64 done = dma_done_tl();
    if (D.ndma > 64 && D.dma[64].tl <= done) dma_prune_with(done);
    u64 need = dma_need_tl(a, len, D.ndma, done, 0);
    if (need > done && D.tl) {
        VkSemaphoreWaitInfo wi = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO, NULL, 0, 1, &D.tl, &need};
        u64 t0 = now_ns();
        vkWaitSemaphores(D.dev, &wi, 10000000000ull);
        { u64 dt = now_ns() - t0; D.wait_ns += dt; D.w_dma += dt; if (g_holding) D.w_draw += dt; }
        D.dma_waits++;
        done = dma_done_tl();
        if (done < need) done = need;
        dma_prune_with(done);
    }
    dma_read_upto(a, out, len, D.ndma, done);
}
void d1_split_drain(int why) {
    d1_split_drains[why]++;
    dq_drain(d1_split);
    pthread_mutex_lock(&D.m);
    dma_prune();
    pend_clear();
    for (int i = 0; i < D.ndma; i++) pend_add_entry(D.dma[i].a, D.dma[i].b, D.dma[i].seq);
    g_pend.last_done = atomic_load_explicit(&g_pend_done_seq, memory_order_acquire);
    pthread_mutex_unlock(&D.m);
    new_copies();
}
int d1_split_dma(u64 dst, u64 src, u64 n) {
    int here = (src && src < g_dhi && g_dlo < src + n) || (dst < g_dhi && g_dlo < dst + n) || in_stream(dst);
    if (here) {
        d1_split_drain(DRAIN_DMA);
        return 0;
    }
    u64 seq = g_pend.next_seq + 1;
    if (n && !pend_note(dst, dst + n, seq)) return 0;  // pend_note already drained if full
    g_pend.next_seq = seq;
    return 1;
}
static void region_next(void) {
    *(u32*)dq_put(d1_split, DM_FLUSH, 4) = 7;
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
void d1_draw_split_region_after_flush(void) {
    if (!d1_split) return;
    u32 rem = P.end > P.off ? P.end - P.off : 0;
    if (rem >= (6u << 20)) return;
    int r = (g_region.at + 1) % NSLOT;
    u64 tl = atomic_load(&g_region.free_at[r]);
    if (tl == ~0ull) return;
    u64 done = 0;
    vkGetSemaphoreCounterValue(D.dev, D.tl, &done);
    if (done < tl && rem >= (2u << 20)) return;
    // The caller already emitted DM_FLUSH immediately before us: emit only DM_REGION.
    *(u32*)dq_put(d1_split, DM_REGION, 4) = (u32)g_region.at;
    if (done < tl) {
        VkSemaphoreWaitInfo wi = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO, NULL, 0, 1, &D.tl, &tl};
        dq_send(d1_split);
        vkWaitSemaphores(D.dev, &wi, 10000000000ull);
    }
    region_open(r);
}
void d1_draw_region(u32 r) {
    atomic_store(&g_region.free_at[r], D.tl_val);
    u32 base = (u32)((r + 1) % NSLOT) * SLOT_SHADOW;
    D.sh_from = D.sh_to = D.sh_res_hi = D.sh_vram_inv_hi = base;
}
int d1_draw_split(DrawQ* q) {
    if (q && (!D.ok || !D.tl || !D.sh_ok)) return 0;
    if (d1_split) d1_split_drain(DRAIN_SWITCH);
    draw_lock();
    flush_locked_mode(1);
    d1_split = q;
    if (q) {
        for (int i = 0; i < NSLOT; i++) atomic_store(&g_region.free_at[i], 0);
        region_open(0);
        D.sh_from = D.sh_to = D.sh_res_hi = D.sh_vram_inv_hi = 0;
        D.dma_seq = 0;
        D.pend_done_pub = 0;
        atomic_store_explicit(&g_pend_done_seq, 0, memory_order_release);
        g_pend.next_seq = 0;
        g_pend.last_done = 0;
        pend_clear();
    } else {
        d1_draw_ndma = D.ndma;
        d1_draw_dma_lo = D.dma_lo;
        d1_draw_dma_hi = D.dma_hi;
    }
    draw_unlock();
    return 1;
}

static int pend_hit(u64 a, u64 len);
int d1_draw_dma_pending(void) { return d1_split ? g_pend.n : D.ndma; }
void d1_draw_dma_read(u64 a, void* out, u64 len) {
    if (d1_split && !g_holding) {
        if (!pend_hit(a, len)) { guest_copy(out, a, len); return; }
        d1_split_drain(DRAIN_DMA);
    }
    if (len) {
        wb_watch_check(a, len, 2);
        if (__builtin_expect(g_nwb_watch && a < g_wb_hi && a + len > g_wb_lo, 0)) {
            int need_sync = 0, nw = __atomic_load_n(&g_nwb_watch, __ATOMIC_ACQUIRE);
            for (int i = 0; i < nw; i++)
                if (a < g_wb_watch[i].end && a + len > g_wb_watch[i].addr && g_wb_watch[i].vram_only)
                    need_sync = 1;
            if (need_sync && g_wb_sync_fn) g_wb_sync_fn();
        }
    }
    if (!D.ndma || a >= D.dma_hi || a + len <= D.dma_lo || !dma_bits_maybe(D.dma_bd, a, len)) { guest_copy(out, a, len); return; }
    if (g_holding || g_batch_depth) { dma_read_locked(a, out, len); return; }  // from inside a draw or batch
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
    draw_lock();
    dma_prune();
    int r = dma_dst_overlap(a, len);
    draw_unlock();
    return r;
}

// Returns 1 when the copy (fill: src unused, every dword = val) was handled (either via idle CPU
// fast-path or queued into the GPU batch).
int d1_draw_dma(u64 dst, u64 src, u64 n, int fill, u32 val) {
    static int off = -1;
    if (off < 0) {
        off = getenv("D1_SYNC_DMA") && atoi(getenv("D1_SYNC_DMA"));
        if (off) d1_log("[draw] D1_SYNC_DMA: DMA copies stop the GPU and run on the CPU (old way)");
    }
    if (!fill && n) wb_watch_check(src, n, 2);
    if (off || !D.ok || !D.tl) return 0;
    // reasons a copy still runs the old way (stop, wait, CPU copy), counted for the log
    if (!n || n > (256u << 20)) { D.dma_why[0]++; return 0; }
    if (fill && ((dst | n) & 3)) { D.dma_why[1]++; return 0; }
    if (!fill && dst < src + n && src < dst + n) { D.dma_why[2]++; return 0; }  // memmove semantics
    VkBuffer db, sb = VK_NULL_HANDLE; u64 doff, soff = 0;
    if (d1_vk_guest_buffer(dst, n, &db, &doff)) { D.dma_why[3]++; return 0; }
    int cpu_only_src = !fill && d1_vk_guest_buffer(src, n, &sb, &soff) != 0;  // source in CPU-only memory
    draw_lock();
    if (!fill && n && __builtin_expect(g_nwb_watch && src < g_wb_hi && src + n > g_wb_lo, 0)) {
        g_holding = 1;
        wb_watch_drain_demotions();
        g_holding = 0;
    }
    if ((D.ndma & 511) == 511 || D.ndma == MAX_DMA) dma_prune();
    // Idle CPU fast-path: GPU is completely idle and no pending DMAs exist -> execute directly
    // on CPU with zero command-buffer / PCIe overhead.
    if (!D.recording && !any_pending() && !D.ndma) {
        if (fill) {
            u8 b0 = (u8)val;
            if ((u32)b0 * 0x01010101u == val) memset((void*)(uintptr_t)dst, b0, n);
            else {
                u32* p = (u32*)(uintptr_t)dst;
                for (u64 k = 0; k < n / 4; k++) p[k] = val;
            }
            D.dma_fill_bytes += n;
        } else {
            memcpy((void*)(uintptr_t)dst, (const void*)(uintptr_t)src, n);
            D.dma_copy_bytes += n;
        }
        tex_note_host_range(dst, vram_write_end(dst, n));
        vram_cache_invalidate(dst, n);
        D.dma_cpu_fast++;
        draw_unlock();
        return 1;
    }
    if (D.ndma == MAX_DMA) { D.dma_why[4]++; draw_unlock(); return 0; }
    // the CPU view (dma_read) of a copy's source must be right: not written by the GPU in this
    // batch (draw writes, deferred command-processor writes). An earlier DMA copy into the source
    // is fine: dma_read_locked applies it.
    if (!fill && !cpu_only_src)
        for (int i = 0; i < D.nwr; i++)
            if (src < D.wr[i].b && D.wr[i].a < src + n) { D.dma_why[5]++; draw_unlock(); return 0; }
    if (!D.recording) begin_batch();
    if (!D.recording) { draw_unlock(); return 0; }
    u64 csrc = src;  // where the CPU view of the copy reads its source
    u64 aligned = (n + 255ull) & ~255ull;
    int staged = 0;
    if (cpu_only_src) {
        // the source is plain CPU memory the GPU can't read: take it now into the upload ring
        if (dma_dst_overlap(src, n) || (u64)D.up_off + aligned > D.up_end) { D.dma_why[4]++; draw_unlock(); return 0; }
        memcpy(D.up_map + D.up_off, (const void*)(uintptr_t)src, n);
        sb = D.up_buf; soff = D.up_off;
        csrc = (u64)(uintptr_t)(D.up_map + D.up_off);
        D.up_off += (u32)aligned;
        D.dma_staged++;
        staged = 1;
    } else if (!fill && n <= 16384 && !plab_overlap(src, n) && (u64)D.up_off + aligned <= D.up_end) {
        // Snapshot small guest-to-guest copies into HOST_CACHED D.up_map so subsequent
        // dma_read_locked() hits never stall on the GPU.
        if (dma_dst_overlap(src, n)) dma_read_locked(src, D.up_map + D.up_off, n);
        else memcpy(D.up_map + D.up_off, (const void*)(uintptr_t)src, n);
        sb = D.up_buf; soff = D.up_off;
        csrc = (u64)(uintptr_t)(D.up_map + D.up_off);
        D.up_off += (u32)aligned;
        D.dma_staged++;
        staged = 1;
    }
    end_rendering();
    if (D.nplab && (plab_overlap(dst, n) || (!fill && plab_overlap(src, n))))
        flush_pending_labels();
    // Disjoint DMA burst coalescing: emit a targeted transfer barrier before the first DMA in a
    // burst (synchronizing prior draws/writes), and between DMAs inside a burst ONLY when the
    // new src/dst overlaps an earlier un-barriered DMA in the current burst.
    u64 sa = (!fill && !staged) ? src : 0;
    u64 sb_end = (!fill && !staged) ? src + n : 0;
    if (D.ndma_burst == 0) {
        if (D.buf_wr_stage || D.buf_rd_stage || D.label_wr_pending) {
            BarList bl = {0};
            VkPipelineStageFlags2 ss = D.buf_wr_stage | D.buf_rd_stage |
                                       (D.label_wr_pending ? VK_PIPELINE_STAGE_2_COPY_BIT : 0);
            VkAccessFlags2 sa_acc = D.buf_wr_access |
                                    (D.label_wr_pending ? VK_ACCESS_2_TRANSFER_WRITE_BIT : 0);
            bar_add_mem(&bl, ss, sa_acc,
                        VK_PIPELINE_STAGE_2_COPY_BIT | VK_PIPELINE_STAGE_2_CLEAR_BIT,
                        VK_ACCESS_2_TRANSFER_READ_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT);
            bar_flush(&bl);
            D.buf_wr_stage = 0; D.buf_wr_access = 0; D.buf_rd_stage = 0;
            D.label_wr_pending = 0;
        }
    } else {
        int overlap = D.ndma_burst >= MAX_DMA_BURST;
        for (int i = 0; i < D.ndma_burst && !overlap; i++) {
            // WAW (new dst vs old dst), WAR (new dst vs old src), RAW (new src vs old dst)
            if (dst < D.dma_burst[i].b && D.dma_burst[i].a < dst + n) overlap = 1;
            else if (D.dma_burst[i].sa < D.dma_burst[i].sb && dst < D.dma_burst[i].sb && D.dma_burst[i].sa < dst + n) overlap = 1;
            else if (sa < sb_end && sa < D.dma_burst[i].b && D.dma_burst[i].a < sb_end) overlap = 1;
        }
        if (overlap) {
            BarList bl = {0};
            bar_add_mem(&bl, VK_PIPELINE_STAGE_2_COPY_BIT | VK_PIPELINE_STAGE_2_CLEAR_BIT,
                        VK_ACCESS_2_TRANSFER_WRITE_BIT,
                        VK_PIPELINE_STAGE_2_COPY_BIT | VK_PIPELINE_STAGE_2_CLEAR_BIT,
                        VK_ACCESS_2_TRANSFER_READ_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT);
            bar_flush(&bl);
            D.buf_wr_stage = 0; D.buf_wr_access = 0; D.buf_rd_stage = 0;
        } else {
            D.dma_bar_saved++;
        }
    }
    if (fill) {
        vkCmdFillBuffer(D.cb, db, doff, n, val);
        D.buf_wr_stage |= VK_PIPELINE_STAGE_2_CLEAR_BIT;
        D.buf_wr_access |= VK_ACCESS_2_TRANSFER_WRITE_BIT;
        D.dma_fill_bytes += n;
    } else {
        VkBufferCopy c = {soff, doff, n};
        vkCmdCopyBuffer(D.cb, sb, db, 1, &c);
        D.buf_wr_stage |= VK_PIPELINE_STAGE_2_COPY_BIT;
        D.buf_wr_access |= VK_ACCESS_2_TRANSFER_WRITE_BIT;
        if (!staged) D.buf_rd_stage |= VK_PIPELINE_STAGE_2_COPY_BIT;
        D.dma_copy_bytes += n;
    }
    if (D.ndma_burst < MAX_DMA_BURST)
        D.dma_burst[D.ndma_burst++] = (typeof(D.dma_burst[0])){dst, dst + n, sa, sb_end};
    D.dma[D.ndma] = (typeof(D.dma[0])){dst, dst + n, csrc, D.tl_val + 1, D.dma_seq, val, (u8)fill, (u8)staged};
    dma_note(&D.dma[D.ndma++]);
    D.dma_gen++;
    if (!d1_split) d1_draw_ndma = D.ndma;
    // later command-processor writes to either range go into the batch after this copy
    // (dma_overlap in their clash checks)
    // dma_read_locked reconstructs even an unsubmitted DMA. Invalidate the
    // image without making the CPU wait for that copy or losing an older writer.
    tex_note_host_range(dst, vram_write_end(dst, n));
    vram_cache_invalidate(dst, n);
    D.dma_gpu++;
    draw_unlock();
    return 1;
}

// ------------------------------------------------------------------------------------------
// Hybrid Static Vertex / Index Buffer DEVICE_LOCAL VRAM Cache
// Mapped at VRAM_CACHE_VA via d1vk_set_extra_map2() and partitioned into two regions inside
// D.vram_slab:
//   Region A (25%, up to 256 MiB): fixed-size aligned 64 KiB chunks with O(1) free-slot stack
//     (zero fragmentation, zero malloc/free, catches all sub-mesh IBs down to 2 bytes and all
//     VBs >= 64 B that fit inside one 64 KiB chunk in a single O(1) hash probe).
//   Region B (remainder): exact-span tier for buffers > 64 KiB, straddling a 64 KiB boundary,
//     or static buffers isolated inside a cooled-down Region A chunk (64 B..16 MiB).
// Invalidated on GPU writes (DMA, CP writes, writebacks, CE dumps), host unmap/read/pread
// via leaf-locked queue, and staggered 500 ms content-hash checks.
#define VRAM_HT_BITS 14
#define VRAM_HT_CAP (1u << VRAM_HT_BITS)
#define VRAM_HT_MASK (VRAM_HT_CAP - 1)
#define VRAM_PROM_CAP (VRAM_HT_CAP / 2)
#define VRAM_CAND_BITS 11
#define VRAM_CAND_SETS (1u << VRAM_CAND_BITS)
#define VRAM_CAND_MASK (VRAM_CAND_SETS - 1)
#define VRAM_CAND_CAP (VRAM_CAND_SETS * 2)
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
#define VRAM_HASH_BYTES_PER_FRAME (4ull << 20)
#define VRAM_RECHECK_PER_FRAME 16
#define VRAM_RETIRE_CAP VRAM_PROM_CAP
#define VRAM_INV_CAP 512

_Static_assert(VRAM_CHUNK_HT_CAP <= 65536u, "chunk HT index fits in u16");
_Static_assert(VRAM_CHUNK_MAX_SLOTS <= 65536u, "chunk slot index fits in u16");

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
    u16 slot;       // Region A fixed slot index [0 .. D.vram_chunk_cap - 1]
    u16 active_pos; // index into g_vram_cactive[] for O(1) swap-remove
    u8 watched;     // 1 if guarded by Linux mprotect+SIGSEGV write-watch
    u8 strikes;     // repeated invalidation count for exponential cooldown backoff
    u8 pad[2];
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
    u64 base;         // 0 = empty, ~0ull = tombstone
    u64 bytes;
    u64 slab_off;
    u64 slab_size;
    u64 hash;
    u64 last_used;
    u64 checked;
    u64 last_tl;
    u8 watched;       // 1 if guarded by Linux mprotect+SIGSEGV write-watch
    u8 strikes;       // repeated invalidation count for exponential cooldown backoff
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
static VramCand g_vram_cand[VRAM_CAND_SETS][2];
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
static u64 g_vram_frame_hash_bytes;
static VramSpan* g_vram_free;
static struct { u64 off, size, tl; } g_vram_retire[VRAM_RETIRE_CAP];
static u32 g_vram_nretire;
static u64 g_vram_lo = ~0ull, g_vram_hi;
static u64 g_vram_bloom[1024];  // 64K bits over 64 KiB pages of PROMOTED Region B spans only

static int vram_verify_chunk(VramChunk* e);
static int vram_verify_entry(VramBuf* e);
// Keep staggered CPU-write checks on cache hits. A global periodic flush would
// bunch these checks onto one frame and could starve entries beyond the budget.
static int vram_touch_vsh_idx(u16 idx, int is_span) {
    if (!d1vk_extra2_ok()) return 0;
    u64 tl = D.tl_val + 1;
    if (!is_span) {
        if (!vram_verify_chunk(&g_vram_cht[idx])) return 0;
        g_vram_cht[idx].last_tl = tl;
        g_vram_cht[idx].last_used = D.now;
    } else {
        if (!vram_verify_entry(&g_vram_ht[idx])) return 0;
        g_vram_ht[idx].last_tl = tl;
        g_vram_ht[idx].last_used = D.now;
    }
    return 1;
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

static inline int vram_cbloom_maybe(u64 a, u64 len) {
    if (!g_vram_ncactive || a >= g_vram_chi || a + len <= g_vram_clo) return 0;
    if (len > (4u << 20)) return 1;
    u64 p0 = a >> VRAM_CHUNK_SHIFT, p1 = (a + len - 1) >> VRAM_CHUNK_SHIFT;
    for (u64 pg = p0; pg <= p1; pg++) {
        u32 bit = dma_bit(pg);
        if ((g_vram_cbloom[bit >> 6] >> (bit & 63)) & 1) return 1;
    }
    return 0;
}

static inline int vram_bloom_maybe(u64 a, u64 len);
static inline int vram_maybe_overlap(u64 a, u64 len) {
    if (!len || !__atomic_load_n(&D.vram_ok, __ATOMIC_RELAXED)) return 0;
    u64 end = a + len;
    if (end < a) return 1;
    if (vram_cbloom_maybe(a, len)) return 1;
    if (vram_bloom_maybe(a, len)) return 1;
    return 0;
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

// Leaf-locked CPU write queue (called from hle_kernel.c, which may hold mem_lock;
// NEVER acquires D.m or vk.lock here to prevent AB-BA deadlocks).
typedef struct { u64 a, b; } VramWrite;
static pthread_mutex_t g_vram_inv_m = PTHREAD_MUTEX_INITIALIZER;
static VramWrite g_vram_inv[VRAM_INV_CAP];
static u32 g_vram_ninv;
static int g_vram_inv_all;
static _Atomic u64 g_vram_inv_seq;
static u64 g_vram_inv_seen;

// Sorted, disjoint half-open intervals. Sequential reads normally just extend
// the tail. Merge before testing capacity, and never bridge an unwritten gap.
static void vram_queue_write(u64 a, u64 b) {
    if (g_vram_inv_all) return;
    u32 n = g_vram_ninv;
    if (n && a >= g_vram_inv[n - 1].a && a <= g_vram_inv[n - 1].b) {
        if (b > g_vram_inv[n - 1].b) g_vram_inv[n - 1].b = b;
        return;
    }
    u32 first = 0, hi = n;
    while (first < hi) {
        u32 mid = (first + hi) >> 1;
        if (g_vram_inv[mid].b < a) first = mid + 1;
        else hi = mid;
    }
    u32 next = first;
    while (next < n && g_vram_inv[next].a <= b) {
        if (g_vram_inv[next].a < a) a = g_vram_inv[next].a;
        if (g_vram_inv[next].b > b) b = g_vram_inv[next].b;
        next++;
    }
    if (next == first && n == VRAM_INV_CAP) {
        g_vram_inv_all = 1;
        return;
    }
    if (next < n && next != first + 1)
        memmove(&g_vram_inv[first + 1], &g_vram_inv[next], (n - next) * sizeof(VramWrite));
    g_vram_inv[first] = (VramWrite){a, b};
    g_vram_ninv = n - (next - first) + 1;
}

void d1_draw_note_cpu_write(u64 addr, u64 len) {
    if (!len) return;
    u64 end = vram_write_end(addr, len);
    if (addr == end) return;
    ww_disarm_range(addr, end);
    if (!__atomic_load_n(&D.vram_ok, __ATOMIC_RELAXED) &&
        !__atomic_load_n(&D.tex_on, __ATOMIC_RELAXED)) return;
    pthread_mutex_lock(&g_vram_inv_m);
    vram_queue_write(addr, end);
    // Writers are serialized, including when the range was already covered.
    u64 seq = atomic_load_explicit(&g_vram_inv_seq, memory_order_relaxed);
    atomic_store_explicit(&g_vram_inv_seq, seq + 1, memory_order_release);
    pthread_mutex_unlock(&g_vram_inv_m);
}

void d1_draw_note_unmap(u64 addr, u64 len) {
    if (!len) return;
    u64 end = vram_write_end(addr, len);
    if (addr == end) return;
    ww_forget_range(addr, end);
    if (!__atomic_load_n(&D.vram_ok, __ATOMIC_RELAXED) &&
        !__atomic_load_n(&D.tex_on, __ATOMIC_RELAXED)) return;
    pthread_mutex_lock(&g_vram_inv_m);
    vram_queue_write(addr, end);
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
        // Once an unchanged suffix has the same incoming maximum, all
        // subsequent maxima are still correct.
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
    // If retirement queue is somehow still full, leave span un-reclaimed rather than risking WAR.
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
    // The sorted index already enumerates all live spans. Reuse its order
    // and prefix maxima instead of re-inserting every span into that array.
    static VramBuf tmp[VRAM_PROM_CAP];
    for (u32 i = 0; i < g_vram_nprom; i++)
        tmp[i] = g_vram_ht[g_vram_prom[i].ht_idx];
    memset(g_vram_ht, 0, sizeof g_vram_ht);
    g_vram_tombs = 0;
    g_vram_lo = ~0ull; g_vram_hi = 0;
    memset(g_vram_bloom, 0, sizeof g_vram_bloom);
    g_vram_gen++;
    vsh_static_epoch_bump();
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

static void vram_span_note_cooldown(u64 base, u64 bytes, u64 fid, u8 prev_strikes) {
    if (!base || base == ~0ull || !bytes) return;
    u32 set = vram_cand_set(base, bytes);
    VramCand* ways = g_vram_cand[set];
    VramCand* c = NULL;
    if (ways[0].base == base && ways[0].bytes == bytes) c = &ways[0];
    else if (ways[1].base == base && ways[1].bytes == bytes) c = &ways[1];
    else c = (!ways[0].base || ways[0].last_frame <= ways[1].last_frame) ? &ways[0] : &ways[1];
    u8 strikes = prev_strikes;
    if (c->base == base && c->bytes == bytes && c->strikes > strikes) strikes = c->strikes;
    if (strikes < 7) strikes++;
    u64 cool = (u64)VRAM_SPAN_COOLDOWN << (strikes - 1);
    vram_cwarm_remove(c);
    *c = (VramCand){base, bytes, 0, fid, fid + cool, 0, 0, 0, strikes, {0}};
}

static inline void vram_cool_span_cand(VramCand* c, u64 fid) {
    vram_cwarm_remove(c);
    c->seen_frames = 0;
    c->hashed = 0;
    c->last_frame = fid;
    if (c->strikes < 7) c->strikes++;
    c->cool_until = fid + ((u64)VRAM_SPAN_COOLDOWN << (c->strikes - 1));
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

static void vram_pend_invalidate_range(u64 a, u64 end, u64 fid) {
    if (!g_vram_npend) return;
    for (u32 i = g_vram_npend; i > 0; i--) {
        VramPendProm p = g_vram_pend[i - 1];
        u64 p_base = p.is_chunk ? (p.base << VRAM_CHUNK_SHIFT) : p.base;
        u64 p_end = p_base + p.bytes;
        if (p_base < end && p_end > a) {
            g_vram_pend[i - 1] = g_vram_pend[--g_vram_npend];
            if (!p.is_chunk) {
                // Ensure the span candidate is cooled even if evicted from g_vram_cwarm.
                u32 set = vram_cand_set(p.base, p.bytes);
                VramCand* ways = g_vram_cand[set];
                VramCand* c = (ways[0].base == p.base && ways[0].bytes == p.bytes) ? &ways[0]
                            : ((ways[1].base == p.base && ways[1].bytes == p.bytes) ? &ways[1] : NULL);
                if (!c || fid >= c->cool_until)
                    vram_span_note_cooldown(p.base, p.bytes, fid, p.strikes);
            }
        }
    }
}

// Caller removes the corresponding sorted index entry, singly or in bulk.
static void vram_retire_entry(VramBuf* e, int is_invalidation, u64 done) {
    u64 base = e->base;
    u64 bytes = e->bytes;
    u8 strikes = e->strikes;
    if (e->watched) {
        ww_unwatch(base, bytes);
        e->watched = 0;
    }
    if (e->slab_size) {
        if (d1_split) {
            g_vram_dropped_spans[g_vram_dropped_head++ & 255u] =
                (typeof(g_vram_dropped_spans[0])){e->slab_off, bytes, base};
            if (D.sh_res_hi > D.sh_vram_inv_hi) D.sh_vram_inv_hi = D.sh_res_hi;
            d1_split_signal();
        }
        vram_slab_retire(e->slab_off, e->slab_size, e->last_tl, done);
        if (D.vram_entries) D.vram_entries--;
        if (D.vram_bytes >= e->slab_size) D.vram_bytes -= e->slab_size;
        g_vram_gen++;
        vsh_static_epoch_bump();
        if (is_invalidation) {
            D.vram_invalidations++;
            u64 fid = atomic_load_explicit(&D.frame_id, memory_order_relaxed);
            vram_span_note_cooldown(base, bytes, fid, strikes);
        } else {
            D.vram_evictions++;
        }
    }
    e->base = ~0ull;
    e->slab_size = 0;
    if (g_vram_used) g_vram_used--;
    g_vram_tombs++;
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

static void vram_chunk_retire(u16 slot, u64 tl) {
    u64 done = dma_done_tl();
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
    else c = (!ways[0].key || ways[0].last_frame <= ways[1].last_frame) ? &ways[0] : &ways[1];
    u8 strikes = prev_strikes;
    if (c->key == key && c->strikes > strikes) strikes = c->strikes;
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
    vsh_static_epoch_bump();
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
    u32 idx = vram_chunk_hash(key);
    u32 tomb = ~0u;
    for (u32 step = 0; step < VRAM_CHUNK_HT_CAP; step++) {
        u32 hslot = (idx + step) & VRAM_CHUNK_HT_MASK;
        VramChunk* e = &g_vram_cht[hslot];
        if (!e->key) {
            if (tomb != ~0u) { hslot = tomb; e = &g_vram_cht[hslot]; g_vram_ctombs--; }
            *e = (VramChunk){key, hash, D.now, D.now, D.tl_val + 1, slot, (u16)g_vram_ncactive, 0, 0, {0}};
            g_vram_cactive[g_vram_ncactive++] = (u16)hslot;
            g_vram_cused++;
            u64 cid = key - 1;
            vram_cbloom_add(cid);
            u64 cb = cid << VRAM_CHUNK_SHIFT;
            if (slot < VRAM_CHUNK_MAX_SLOTS) g_vram_slot_guest[slot] = cb;
            if (cb < g_vram_clo) g_vram_clo = cb;
            if (cb + VRAM_CHUNK_SIZE > g_vram_chi) g_vram_chi = cb + VRAM_CHUNK_SIZE;
            g_vram_prom_gen++;
            vsh_frame_epoch_bump();
            return e;
        }
        if (e->key == ~0ull && tomb == ~0u) tomb = hslot;
    }
    if (tomb != ~0u) {
        VramChunk* e = &g_vram_cht[tomb];
        g_vram_ctombs--;
        *e = (VramChunk){key, hash, D.now, D.now, D.tl_val + 1, slot, (u16)g_vram_ncactive, 0, 0, {0}};
        g_vram_cactive[g_vram_ncactive++] = (u16)tomb;
        g_vram_cused++;
        u64 cid = key - 1;
        vram_cbloom_add(cid);
        u64 cb = cid << VRAM_CHUNK_SHIFT;
        if (slot < VRAM_CHUNK_MAX_SLOTS) g_vram_slot_guest[slot] = cb;
        if (cb < g_vram_clo) g_vram_clo = cb;
        if (cb + VRAM_CHUNK_SIZE > g_vram_chi) g_vram_chi = cb + VRAM_CHUNK_SIZE;
        g_vram_prom_gen++;
        vsh_frame_epoch_bump();
        return e;
    }
    return NULL;
}

static void vram_chunk_drop(VramChunk* e, int is_invalidation) {
    u64 key = e->key;
    u16 pos = e->active_pos;
    if (e->watched) {
        ww_unwatch((key - 1) << VRAM_CHUNK_SHIFT, VRAM_CHUNK_SIZE);
        e->watched = 0;
    }
    vram_chunk_retire(e->slot, e->last_tl);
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
    g_vram_gen++;
    vsh_static_epoch_bump();
    if (d1_split) {
        if (D.sh_res_hi > D.sh_vram_inv_hi) D.sh_vram_inv_hi = D.sh_res_hi;
        d1_split_signal();
    }
    if (is_invalidation) {
        D.vram_invalidations++;
        u64 fid = atomic_load_explicit(&D.frame_id, memory_order_relaxed);
        vram_chunk_note_cooldown(key, fid, e->strikes);
    } else {
        D.vram_evictions++;
    }
    e->key = ~0ull;
    if (g_vram_cused) g_vram_cused--;
    g_vram_ctombs++;
}

static void vram_cache_invalidate_all(void) {
    vram_pend_clear();
    if (g_vram_ncactive) {
        while (g_vram_ncactive > 0)
            vram_chunk_drop(&g_vram_cht[g_vram_cactive[g_vram_ncactive - 1]], 1);
        vram_chunk_ht_rehash();
    }
    memset(g_vram_ccand, 0, sizeof g_vram_ccand);
    if (g_vram_nprom) {
        u64 done = dma_done_tl();
        while (g_vram_nprom > 0)
            vram_retire_entry(&g_vram_ht[g_vram_prom[--g_vram_nprom].ht_idx], 1, done);
        vram_ht_rehash();
    }
    memset(g_vram_cand, 0, sizeof g_vram_cand);
    vram_cwarm_clear();
}

static inline void vram_cool_candidate(VramChunkCand* c, u64 fid) {
    c->seen_frames = c->hashed = 0;
    c->last_frame = fid;
    if (c->strikes < 7) c->strikes++;
    c->cool_until = fid + ((u64)VRAM_CHUNK_COOLDOWN << (c->strikes - 1));
}

static void vram_invalidate_range(u64 a, u64 end, int cpu) {
    u64 len = end - a;
    u64 first = (a >> VRAM_CHUNK_SHIFT) + 1;
    u64 last = ((end - 1) >> VRAM_CHUNK_SHIFT) + 1;
    int check_ht = g_vram_ncactive && a < g_vram_chi && end > g_vram_clo;
    // A merged CPU range may represent many small writes. Keep the original
    // candidate probe limit on the direct GPU path.
    int check_cand = cpu || len <= (4ull << 20);
    u64 fid = atomic_load_explicit(&D.frame_id, memory_order_relaxed);
    u32 before = g_vram_ncactive;
    // Region A: bound large writes by cache size. Walk backwards because
    // dropping an entry moves the last (already inspected) slot into its place.
    if (len > VRAM_LARGE_RANGE_BYTES) {
        draw_count(&D.vram_large_ranges, 1);
        if (check_ht) {
            for (u32 i = g_vram_ncactive; i > 0; i--) {
                VramChunk* c = &g_vram_cht[g_vram_cactive[i - 1]];
                if (first <= c->key && c->key <= last) vram_chunk_drop(c, 1);
            }
        }
        draw_count(&D.vram_large_chunks, before - g_vram_ncactive);
        for (u32 i = 0; i < VRAM_CHUNK_CAND_SETS; i++) {
            for (int j = 0; j < 2; j++) {
                VramChunkCand* c = &g_vram_ccand[i][j];
                if (first <= c->key && c->key <= last) vram_cool_candidate(c, fid);
            }
        }
    } else if (check_ht || check_cand) {
        for (u64 key = first; key <= last; key++) {
            VramChunk* c = check_ht ? vram_chunk_ht_find(key) : NULL;
            if (c) {
                vram_chunk_drop(c, 1);
                continue;
            }
            if (!check_cand) continue;
            VramChunkCand* ways = g_vram_ccand[vram_chunk_cand_set(key)];
            if (ways[0].key == key) vram_cool_candidate(&ways[0], fid);
            else if (ways[1].key == key) vram_cool_candidate(&ways[1], fid);
        }
    }
    if (before != g_vram_ncactive && g_vram_ctombs >= VRAM_CHUNK_HT_CAP / 4) vram_chunk_ht_rehash();
    // Drop any queued deferred promotions overlapping [a, end).
    if (g_vram_npend) vram_pend_invalidate_range(a, end, fid);
    // Cool any warming Region B candidates overlapping [a, end).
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
    // Region B: bloom-guarded sorted interval scan over promoted exact spans.
    if (!vram_bloom_maybe(a, len)) return;
    // The first prefix crossing a belongs to the first span ending after a.
    // Compact overlaps once, keeping survivors in order. A timeline snapshot
    // is conservative for the entire range, even if more work retires meanwhile.
    u32 lo = 0, hi = g_vram_nprom;
    while (lo < hi) {
        u32 mid = (lo + hi) >> 1;
        if (g_vram_prom[mid].prefix_max_end <= a) lo = mid + 1;
        else hi = mid;
    }
    if (lo == g_vram_nprom || g_vram_prom[lo].base >= end) return;
    u64 done = dma_done_tl();
    u32 out = lo, i = lo;
    u64 mx = lo ? g_vram_prom[lo - 1].prefix_max_end : 0;
    for (; i < g_vram_nprom && g_vram_prom[i].base < end; i++) {
        VramProm p = g_vram_prom[i];
        if (p.end > a) {
            vram_retire_entry(&g_vram_ht[p.ht_idx], 1, done);
        } else {
            if (p.end > mx) mx = p.end;
            p.prefix_max_end = mx;
            g_vram_prom[out++] = p;
        }
    }
    memmove(&g_vram_prom[out], &g_vram_prom[i], (g_vram_nprom - i) * sizeof g_vram_prom[0]);
    g_vram_nprom -= i - out;
    vram_prom_recompute_prefix(out);
    if (g_vram_tombs >= VRAM_HT_CAP / 4) vram_ht_rehash();
}

static void vram_cache_invalidate(u64 a, u64 len) {
    if (!D.vram_ok || !len) return;
    u64 end = vram_write_end(a, len);
    if (a == end) return;
    u64 before = D.vram_invalidations;
    vram_invalidate_range(a, end, 0);
    if (before != D.vram_invalidations) draw_count(&D.vram_inv_gpu, D.vram_invalidations - before);
}

static void vram_drain_cpu_invalidations(void) {
    VramWrite local[VRAM_INV_CAP];
    pthread_mutex_lock(&g_vram_inv_m);
    u64 seq = atomic_load_explicit(&g_vram_inv_seq, memory_order_acquire);
    u64 writes = seq - g_vram_inv_seen;
    g_vram_inv_seen = seq;
    int all = g_vram_inv_all;
    u32 n = g_vram_ninv;
    if (!all && n) memcpy(local, g_vram_inv, n * sizeof(VramWrite));
    g_vram_inv_all = 0;
    g_vram_ninv = 0;
    pthread_mutex_unlock(&g_vram_inv_m);

    u64 before = D.vram_invalidations;
    draw_count(&D.vram_cpu_writes, writes);
    if (all) {
        draw_count(&D.vram_cpu_overflows, 1);
        if (D.vram_ok) vram_cache_invalidate_all();
        if (D.tex_on) tex_note_host_range(0, UINT64_MAX);
        draw_count(&D.vram_inv_overflow, D.vram_invalidations - before);
    } else {
        draw_count(&D.vram_cpu_ranges, n);
        draw_count(&D.vram_cpu_merged, writes - n);
        for (u32 i = 0; i < n; i++) {
            if (D.vram_ok) vram_invalidate_range(local[i].a, local[i].b, 1);
            if (D.tex_on) tex_note_host_range(local[i].a, local[i].b);
        }
        draw_count(&D.vram_inv_cpu, D.vram_invalidations - before);
    }
}

static void vram_poll_write_watch(void) {
    if (D.vram_ok) {
        for (u32 i = g_vram_ncactive; i > 0; i--) {
            VramChunk* c = &g_vram_cht[g_vram_cactive[i - 1]];
            if (c->watched && ww_range_dirty((c->key - 1) << VRAM_CHUNK_SHIFT, VRAM_CHUNK_SIZE)) {
                vram_chunk_drop(c, 1);
                draw_count(&D.vram_inv_verify, 1);
            }
        }
        for (u32 i = g_vram_nprom; i > 0; i--) {
            VramBuf* b = &g_vram_ht[g_vram_prom[i - 1].ht_idx];
            if (b->watched && ww_range_dirty(b->base, b->bytes)) {
                vram_drop_entry(b, 1);
                draw_count(&D.vram_inv_verify, 1);
            }
        }
    }
    if (D.tex_on && ww_has_new_tex_faults(&D.ww_tex_seen_seq)) {
        D.tex_gen++;
        D.last_ds.valid = 0;
    }
}

static inline void vram_poll_cpu_invalidations(void) {
    if (__builtin_expect(atomic_load_explicit(&g_vram_inv_seq, memory_order_acquire) != g_vram_inv_seen, 0))
        vram_drain_cpu_invalidations();
    if (__builtin_expect(ww_has_new_faults(&D.ww_seen_seq), 0))
        vram_poll_write_watch();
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
    u32 idx = vram_hash(base, bytes);
    u32 tomb_slot = ~0u;
    for (u32 step = 0; step < VRAM_HT_CAP; step++) {
        u32 slot = (idx + step) & VRAM_HT_MASK;
        VramBuf* e = &g_vram_ht[slot];
        if (!e->base) {
            if (tomb_slot != ~0u) { slot = tomb_slot; e = &g_vram_ht[slot]; g_vram_tombs--; }
            *e = (VramBuf){base, bytes, slab_off, slab_size, hash, D.now, D.now, D.tl_val + 1, 0, 0};
            g_vram_used++;
            vram_bloom_add(base, base + bytes);
            vram_prom_insert(base, base + bytes, slab_off, slot);
            g_vram_prom_gen++;
            vsh_frame_epoch_bump();
            return e;
        }
        if (e->base == ~0ull && tomb_slot == ~0u) tomb_slot = slot;
    }
    if (tomb_slot != ~0u) {
        VramBuf* e = &g_vram_ht[tomb_slot];
        g_vram_tombs--;
        *e = (VramBuf){base, bytes, slab_off, slab_size, hash, D.now, D.now, D.tl_val + 1, 0, 0};
        g_vram_used++;
        vram_bloom_add(base, base + bytes);
        vram_prom_insert(base, base + bytes, slab_off, tomb_slot);
        g_vram_prom_gen++;
        vsh_frame_epoch_bump();
        return e;
    }
    return NULL;
}

static int vram_range_has_dump(u64 base, u64 end) {
    if (!g_ndumps || base >= g_dhi || end <= g_dlo) return 0;
    // Reject only if every touched page is absent. The page filter is updated
    // eagerly, even when the granule index lags. Limit probes to one per
    // cache line of ranges, then scan exactly on any possible hit.
    u64 first = base >> 12, last = (end - 1) >> 12;
    if (!g_dump_pbloom_full && last - first < (u64)g_ndumps / 4) {
        u64 pg = first;
        while (pg <= last && !dump_pbloom_maybe(pg << 12)) pg++;
        if (pg > last) return 0;
    }
    int head = g_dump_head, n = g_ndumps;
    int n1 = head < n ? head : n;
    int stop1 = head - n1;
    for (int k = head - 1; k >= stop1; k--)
        if (base < g_dumps_ab[k].b && g_dumps_ab[k].a < end) return 1;
    int rem = n - n1;
    if (rem > 0) {
        int stop2 = NDUMPS - rem;
        for (int k = NDUMPS - 1; k >= stop2; k--)
            if (base < g_dumps_ab[k].b && g_dumps_ab[k].a < end) return 1;
    }
    return 0;
}

static int vram_eligible(u64 base, u64 bytes, VkBuffer* sb, u64* soff) {
    if (!D.vram_ok || !d1vk_extra2_ok()) return 0;
    if (bytes < VRAM_SPAN_MIN_BYTES || bytes > (16u << 20)) return 0;
    if (base < 0x10000) return 0;
    u64 end = base + bytes;
    if (end < base) return 0;
    if (base < VRAM_CACHE_VA + D.vram_slab_size && VRAM_CACHE_VA < end) return 0;
    if (base < SHADOW_VA + SHADOW_SIZE && SHADOW_VA < end) return 0;
    if (g_nstreams && base < g_shi && end > g_slo) {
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
    if (chunk_base < VRAM_CACHE_VA + D.vram_slab_size && VRAM_CACHE_VA < end) return 0;
    if (chunk_base < SHADOW_VA + SHADOW_SIZE && SHADOW_VA < end) return 0;
    if (g_nstreams && chunk_base < g_shi && end > g_slo) {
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
    if (e->watched) {
        if (__builtin_expect(!ww_range_dirty(chunk_base, VRAM_CHUNK_SIZE), 1)) return 1;
        vram_chunk_drop(e, 1);
        draw_count(&D.vram_inv_verify, 1);
        return 0;
    }
    u64 jitter = ((u64)(uintptr_t)e * 0x9E3779B97F4A7C15ull) >> 36;  // 0..~268 ms stagger
    if (D.now - e->checked < 500000000ull + jitter) return 1;
    if (atomic_load_explicit(&D.vram_rechecks, memory_order_relaxed) >= VRAM_RECHECK_PER_FRAME) return 1;
    atomic_fetch_add_explicit(&D.vram_rechecks, 1, memory_order_relaxed);
    if (!d1_mem_valid || !d1_mem_valid(chunk_base, VRAM_CHUNK_SIZE) ||
        vram_buf_hash((const u8*)(uintptr_t)chunk_base, VRAM_CHUNK_SIZE) != e->hash) {
        vram_chunk_drop(e, 1);
        draw_count(&D.vram_inv_verify, 1);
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
        // LRU evict a promoted chunk whose last_tl <= done (never thrash chunks used < 1 s ago).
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
    if (D.write_watch_on && ww_arm(chunk_base, VRAM_CHUNK_SIZE) == 0) {
        e->watched = 1;
        // Close any TOCTOU window between candidate hash and mprotect(PROT_READ).
        if (ww_range_dirty(chunk_base, VRAM_CHUNK_SIZE) ||
            vram_buf_hash((const u8*)(uintptr_t)chunk_base, VRAM_CHUNK_SIZE) != h) {
            vram_chunk_drop(e, 1);
            draw_count(&D.vram_inv_verify, 1);
            return NULL;
        }
    }
    if (!drain_pre_bar || !*drain_pre_bar) {
        if (D.buf_wr_stage) {
            BarList bl = {0};
            bar_add_mem(&bl, D.buf_wr_stage, D.buf_wr_access,
                        VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
            bar_flush(&bl);
            D.buf_wr_stage = 0; D.buf_wr_access = 0;
        } else {
            D.ndma_burst = 0;
        }
        if (drain_pre_bar) *drain_pre_bar = 1;
    }
    u64 dst_off = (u64)slot << VRAM_CHUNK_SHIFT;
    VkBufferCopy cp = {soff, dst_off, VRAM_CHUNK_SIZE};
    vkCmdCopyBuffer(D.cb, sb, D.vram_slab, 1, &cp);
    if (!drain_pre_bar) {
        D.buf_wr_stage |= VK_PIPELINE_STAGE_2_COPY_BIT;
        D.buf_wr_access |= VK_ACCESS_2_TRANSFER_WRITE_BIT;
    }
    D.vram_chunk_entries++;
    D.vram_chunk_bytes += VRAM_CHUNK_SIZE;
    D.vram_promotions++;
    g_vram_frame_promoted += VRAM_CHUNK_SIZE;
    if (c && c->key == key) c->key = 0;  // Clear candidate slot now that chunk lives in Region A.
    return e;
}

// Region A: O(1) lookup or 3-frame candidate promotion for an aligned 64 KiB chunk.
// Sets *cooled_out = 1 when the chunk is in invalidation/ineligibility cooldown so callers
// can isolate static sub-buffers via Region B instead of missing VRAM forever.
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
        g_vram_frame_hash_bytes = 0;
    }
    u32 set = vram_chunk_cand_set(key);
    VramChunkCand* ways = g_vram_ccand[set];
    VramChunkCand* c = NULL;
    if (ways[0].key == key) c = &ways[0];
    else if (ways[1].key == key) c = &ways[1];
    if (!c) {
        // Frame 1: record candidate with zero hashing and zero vram_chunk_eligible() (~5 ns).
        c = (!ways[0].key || ways[0].last_frame <= ways[1].last_frame) ? &ways[0] : &ways[1];
        *c = (VramChunkCand){key, 0, fid, 0, 1, 0, 0, {0}};
        return NULL;
    }
    if (fid < c->cool_until) {
        if (cooled_out) *cooled_out = 1;
        return NULL;
    }
    if (c->last_frame == fid) return NULL;
    c->last_frame = fid;
    if (g_vram_frame_hash_ops >= VRAM_HASH_OPS_PER_FRAME ||
        g_vram_frame_hash_bytes >= VRAM_HASH_BYTES_PER_FRAME)
        return NULL;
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
    g_vram_frame_hash_ops++;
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
    // Never call end_rendering() mid-pass to promote a VB/IB chunk; defer to the next pass boundary.
    if (D.rendering || !D.recording) {
        vram_pend_enqueue(chunk_id, VRAM_CHUNK_SIZE, h, 1, c->strikes);
        return NULL;
    }
    return vram_chunk_promote_now(chunk_id, h, c, c->strikes, fid, 0, NULL);
}

static int vram_verify_entry(VramBuf* e) {
    if (e->watched) {
        if (__builtin_expect(!ww_range_dirty(e->base, e->bytes), 1)) return 1;
        vram_drop_entry(e, 1);
        draw_count(&D.vram_inv_verify, 1);
        return 0;
    }
    u64 jitter = ((u64)(uintptr_t)e * 0x9E3779B97F4A7C15ull) >> 36;  // 0..~268 ms stagger
    if (D.now - e->checked < 500000000ull + jitter) return 1;
    if (atomic_load_explicit(&D.vram_rechecks, memory_order_relaxed) >= VRAM_RECHECK_PER_FRAME) return 1;
    atomic_fetch_add_explicit(&D.vram_rechecks, 1, memory_order_relaxed);
    if (!d1_mem_valid || !d1_mem_valid(e->base, e->bytes) ||
        vram_buf_hash((const u8*)(uintptr_t)e->base, e->bytes) != e->hash) {
        vram_drop_entry(e, 1);
        draw_count(&D.vram_inv_verify, 1);
        return 0;
    }
    e->checked = D.now;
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
    if (g_vram_nprom >= VRAM_PROM_CAP) return NULL;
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
    // Promote into Region B of DEVICE_LOCAL VRAM slab.
    u64 done = dma_done_tl();
    vram_slab_reclaim(done);
    u64 off = 0, sz = 0;
    while (vram_slab_alloc(bytes, &off, &sz) != 0) {
        // Evict LRU promoted entry whose last_tl <= done (never evict entries used < 1 s ago).
        int victim = -1;
        for (u32 i = 0; i < g_vram_nprom; i++) {
            VramBuf* e = &g_vram_ht[g_vram_prom[i].ht_idx];
            if (e->last_tl <= done && D.now - e->last_used >= 1000000000ull &&
                (victim < 0 || e->last_used < g_vram_ht[g_vram_prom[victim].ht_idx].last_used))
                victim = (int)i;
        }
        if (victim < 0) return NULL;
        vram_drop_entry(&g_vram_ht[g_vram_prom[victim].ht_idx], 0);
        vram_slab_reclaim(done);
    }
    VramBuf* e = vram_ht_insert_promoted(base, bytes, off, sz, h);
    if (!e) {
        vram_slab_free_now(off, sz);
        return NULL;
    }
    e->strikes = strikes;
    if (D.write_watch_on && ww_arm(base, bytes) == 0) {
        e->watched = 1;
        if (ww_range_dirty(base, bytes) ||
            vram_buf_hash((const u8*)(uintptr_t)base, bytes) != h) {
            vram_drop_entry(e, 1);
            draw_count(&D.vram_inv_verify, 1);
            return NULL;
        }
    }
    if (!drain_pre_bar || !*drain_pre_bar) {
        if (D.buf_wr_stage) {
            BarList bl = {0};
            bar_add_mem(&bl, D.buf_wr_stage, D.buf_wr_access,
                        VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
            bar_flush(&bl);
            D.buf_wr_stage = 0; D.buf_wr_access = 0;
        } else {
            D.ndma_burst = 0;
        }
        if (drain_pre_bar) *drain_pre_bar = 1;
    }
    VkBufferCopy cp = {soff, off, bytes};
    vkCmdCopyBuffer(D.cb, sb, D.vram_slab, 1, &cp);
    if (!drain_pre_bar) {
        D.buf_wr_stage |= VK_PIPELINE_STAGE_2_COPY_BIT;
        D.buf_wr_access |= VK_ACCESS_2_TRANSFER_WRITE_BIT;
    }
    D.vram_entries++;
    D.vram_bytes += sz;
    D.vram_promotions++;
    g_vram_frame_promoted += bytes;
    if (c && c->base == base && c->bytes == bytes) {
        vram_cwarm_remove(c);
        c->base = 0;  // Clear candidate slot now that it lives in Tier 1.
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
            u64 key = p->base + 1;
            VramChunkCand* ways = g_vram_ccand[vram_chunk_cand_set(key)];
            VramChunkCand* c = (ways[0].key == key) ? &ways[0] : (ways[1].key == key ? &ways[1] : NULL);
            if (c && fid < c->cool_until) continue;
            if (vram_chunk_promote_now(p->base, p->hash, c, p->strikes, fid, 1, &pre_bar))
                did_copy = 1;
        } else {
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
        D.buf_wr_stage |= VK_PIPELINE_STAGE_2_COPY_BIT;
        D.buf_wr_access |= VK_ACCESS_2_TRANSFER_WRITE_BIT;
    }
}

// Track unpromoted candidates in the O(1) 2-way filter and promote static ones after 3 frames.
static VramBuf* vram_cand_touch_or_promote(u64 base, u64 bytes) {
    if (bytes < VRAM_SPAN_MIN_BYTES || bytes > (16u << 20) || base < 0x10000) return NULL;
    u64 fid = atomic_load_explicit(&D.frame_id, memory_order_relaxed);
    if (fid != g_vram_budget_fid) {
        g_vram_budget_fid = fid;
        g_vram_frame_promoted = 0;
        g_vram_frame_hash_ops = 0;
        g_vram_frame_hash_bytes = 0;
    }
    u32 set = vram_cand_set(base, bytes);
    VramCand* ways = g_vram_cand[set];
    u32 way = 0;
    VramCand* c = NULL;
    if (ways[0].base == base && ways[0].bytes == bytes) { c = &ways[0]; way = 0; }
    else if (ways[1].base == base && ways[1].bytes == bytes) { c = &ways[1]; way = 1; }
    if (!c) {
        // First time seen: record without hashing or calling vram_eligible() (~5 ns).
        way = (!ways[0].base || ways[0].last_frame <= ways[1].last_frame) ? 0u : 1u;
        c = &ways[way];
        vram_cwarm_remove(c);
        *c = (VramCand){base, bytes, 0, fid, 0, 1, 0, 0, 0, {0}};
        vram_cwarm_add(c, set, way);
        return NULL;
    }
    if (fid < c->cool_until) return NULL;
    if (c->last_frame == fid) return NULL;
    c->last_frame = fid;
    if (g_vram_frame_hash_ops >= VRAM_HASH_OPS_PER_FRAME ||
        g_vram_frame_hash_bytes >= VRAM_HASH_BYTES_PER_FRAME)
        return NULL;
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
    if (g_vram_nprom >= VRAM_PROM_CAP) return NULL;
    // Never call end_rendering() mid-pass to promote a VB/IB span; defer to the next pass boundary.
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

static int vram_vb_lookup(u64 base, u64 bytes, u64* out_va, u16* out_idx, int* out_is_span) {
    if (!D.vram_ok || !d1vk_extra2_ok() || !bytes) return 0;
    vram_poll_cpu_invalidations();
    // Region A: single O(1) probe for any buffer fitting inside one 64 KiB chunk (down to 64 B).
    if (vram_fits_chunk(base, bytes)) {
        int chunk_cooled = 0;
        VramChunk* c = vram_chunk_lookup_or_promote(base >> VRAM_CHUNK_SHIFT, &chunk_cooled);
        if (c) {
            *out_va = VRAM_CACHE_VA + ((u64)c->slot << VRAM_CHUNK_SHIFT) + (base & VRAM_CHUNK_MASK);
            *out_idx = (u16)(c - g_vram_cht);
            *out_is_span = 0;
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
                    *out_idx = (u16)(e - g_vram_ht);
                    *out_is_span = 1;
                    D.vram_vb_hits++;
                    return 1;
                }
            }
            D.vram_vb_misses++;
            return 0;
        }
    }
    // Region B: exact-span tier for buffers > 64 KiB, straddling a 64 KiB chunk boundary,
    // or static buffers isolated inside a cooled-down Region A chunk.
    if (bytes >= VRAM_SPAN_MIN_BYTES && bytes <= (16u << 20)) {
        VramBuf* e = vram_lookup_or_promote(base, bytes);
        if (e) {
            *out_va = VRAM_CACHE_VA + e->slab_off;
            *out_idx = (u16)(e - g_vram_ht);
            *out_is_span = 1;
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

static int vram_ib_lookup(u64 index_addr, u64 bytes, VkBuffer* out_buf, u64* out_off) {
    if (!D.vram_ok || !d1vk_extra2_ok() || !bytes) return 0;
    vram_poll_cpu_invalidations();
    u64 end = index_addr + bytes;
    if (end < index_addr) return 0;
    // Region A: single O(1) probe for any IB fitting inside one 64 KiB chunk (down to 2 bytes).
    int allow_span_promote = 1;
    if (vram_fits_chunk(index_addr, bytes)) {
        int chunk_cooled = 0;
        VramChunk* c = vram_chunk_lookup_or_promote(index_addr >> VRAM_CHUNK_SHIFT, &chunk_cooled);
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
    // Region B: > 64 KiB, straddling a 64 KiB chunk boundary, or isolated inside a cooled chunk.
    // 1) Fast 4-slot MRU cache of recently hit promoted IB ranges.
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
    // 2) Exact promoted hash hit.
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
    // 3) O(log N) sub-range containment in sorted promoted intervals (bloom-guarded).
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
                if (!vram_verify_entry(pe)) break;  // entry dropped, g_vram_prom shifted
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
    // 4) Not yet promoted: track/promote >= VRAM_SPAN_MIN_BYTES IBs via O(1) candidate filter.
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

// ------------------------------------------------------------------------------------------
// render targets (O(1) open-addressed address index + per-address shape chain)
static inline u32 tg_hash(u64 addr) { return (u32)(((addr >> 8) * 0x9E3779B97F4A7C15ull) >> (64 - 11)) & (TG_HASH_CAP - 1); }

static TgAddrEnt* tg_ht_find(u64 addr) {
    if (!addr) return NULL;
    u32 idx = tg_hash(addr);
    for (u32 step = 0; step < TG_HASH_CAP; step++) {
        TgAddrEnt* e = &D.tg_ht[(idx + step) & (TG_HASH_CAP - 1)];
        if (e->addr == addr) return e;
        if (e->addr == 0) return NULL;
    }
    return NULL;
}

static void tg_ht_rebuild(void);
static TgAddrEnt* tg_ht_get_or_insert(u64 addr) {
    if (D.tg_tombstones >= TG_HASH_CAP / 4) tg_ht_rebuild();
    u32 idx = tg_hash(addr);
    TgAddrEnt* first_tomb = NULL;
    for (u32 step = 0; step < TG_HASH_CAP; step++) {
        TgAddrEnt* e = &D.tg_ht[(idx + step) & (TG_HASH_CAP - 1)];
        if (e->addr == addr) return e;
        if (e->addr == ~0ull) { if (!first_tomb) first_tomb = e; continue; }
        if (e->addr == 0) {
            if (first_tomb) { e = first_tomb; D.tg_tombstones--; }
            e->addr = addr; e->head = -1; e->newest = -1;
            return e;
        }
    }
    if (first_tomb) { D.tg_tombstones--; first_tomb->addr = addr; first_tomb->head = -1; first_tomb->newest = -1; return first_tomb; }
    return NULL;
}

static void tg_ht_rebuild(void) {
    memset(D.tg_ht, 0, sizeof D.tg_ht);
    D.tg_tombstones = 0;
    for (int i = 0; i < D.ntg; i++) {
        D.tg[i].addr_next = -1;
        if (!D.tg[i].addr) continue;
        TgAddrEnt* e = tg_ht_get_or_insert(D.tg[i].addr);
        if (!e) continue;
        D.tg[i].addr_next = e->head;
        e->head = i;
        if (e->newest < 0 || D.tg[i].stamp > D.tg[e->newest].stamp) e->newest = i;
    }
}

static void tg_ht_unlink(int idx) {
    u64 addr = D.tg[idx].addr;
    if (!addr) return;
    TgAddrEnt* e = tg_ht_find(addr);
    if (!e) return;
    int* pp = &e->head;
    while (*pp >= 0) {
        if (*pp == idx) { *pp = D.tg[idx].addr_next; break; }
        pp = &D.tg[*pp].addr_next;
    }
    D.tg[idx].addr_next = -1;
    if (e->head < 0) {
        e->addr = ~0ull;
        e->newest = -1;
        D.tg_tombstones++;
    } else if (e->newest == idx) {
        int best = e->head;
        for (int cur = D.tg[best].addr_next; cur >= 0; cur = D.tg[cur].addr_next)
            if (D.tg[cur].stamp > D.tg[best].stamp) best = cur;
        e->newest = best;
    }
    D.tg_gen++;
}

static void depth_tg_add(int idx) {
    for (int i = 0; i < D.ndepth_tg; i++) if (D.depth_tg[i] == idx) return;
    if (D.ndepth_tg < 64) D.depth_tg[D.ndepth_tg++] = idx;
}
static void depth_tg_remove(int idx) {
    for (int i = 0; i < D.ndepth_tg; i++)
        if (D.depth_tg[i] == idx) { D.depth_tg[i] = D.depth_tg[--D.ndepth_tg]; return; }
}

static Target* find_target(u64 addr) {
    TgAddrEnt* e = tg_ht_find(addr);
    return (e && e->newest >= 0) ? &D.tg[e->newest] : NULL;
}

static u32 fmt_bytes(VkFormat f);

static void target_update_footprint(Target* t) {
    u32 bpp = fmt_bytes(t->fmt);
    if (!bpp) bpp = 4;
    u32 layers = t->layers ? t->layers : 1;
    t->byte_size = (u64)t->kw * (u64)t->kh * (u64)bpp * (u64)layers;
    if (t->addr && t->byte_size) {
        if (t->addr < D.tg_lo) D.tg_lo = t->addr;
        u64 end = t->addr + t->byte_size;
        if (end > t->addr && end > D.tg_hi) D.tg_hi = end;
    }
}

static void target_set_canonical(Target* t, u32 gw, u32 gh) {
    t->guest_w = gw ? gw : t->w;
    t->guest_h = gh ? gh : t->h;
    t->scale_x = t->guest_w ? (float)t->w / (float)t->guest_w : 1.0f;
    t->scale_y = t->guest_h ? (float)t->h / (float)t->guest_h : 1.0f;
}

// Interval/range target lookup: checks exact base address first in O(1), then falls back to
// scanning live target footprints when an interior mip/slice offset falls inside a target.
static Target* find_target_range(u64 addr, u64* out_off) {
    if (!addr) return NULL;
    Target* exact = find_target(addr);
    if (exact) {
        if (out_off) *out_off = 0;
        return exact;
    }
    if (addr < D.tg_lo || addr >= D.tg_hi) return NULL;
    Target* best = NULL;
    for (int i = 0; i < D.ntg; i++) {
        Target* t = &D.tg[i];
        if (!t->addr || t->fresh || !t->byte_size) continue;
        if (addr > t->addr && addr - t->addr < t->byte_size) {
            if (!best || t->stamp > best->stamp) best = t;
        }
    }
    if (best && out_off) *out_off = addr - best->addr;
    return best;
}

__attribute__((weak)) int d1_render_height(void);
static int res_raised_dims(u32* rw, u32* rh) {
    static int parsed;
    static u32 cw, ch;
    if (!parsed) {
        parsed = 1;
        if (!getenv("D1_NO_DEPTH_GROW")) {
            int rh_cfg = d1_render_height ? d1_render_height() : 1080;
            if (rh_cfg > 1080) {
                ch = (u32)rh_cfg;
                cw = ch * 16u / 9u;
            } else {
                const char* e = getenv("D1_RESOLUTION");
                if (e && *e && strcasecmp(e, "1080p") && strcmp(e, "1920x1080")) {
                    unsigned w = 0, h = 0;
                    if (!strcasecmp(e, "1440p")) { cw = 2560; ch = 1440; }
                    else if (!strcasecmp(e, "4k") || !strcasecmp(e, "2160p")) { cw = 3840; ch = 2160; }
                    else if (sscanf(e, "%ux%u", &w, &h) == 2 && w > 1920 && h > 1080) { cw = w; ch = h; }
                }
            }
        }
    }
    if (rw) *rw = cw;
    if (rh) *rh = ch;
    return cw != 0 && ch != 0;
}

static void garbage_push(VkImage img, ImgMem mem, VkImageView view) {
    if (!img && !view && !mem.mem) return;
    if (D.ngarbage >= D.gcap) {
        int ncap = D.gcap ? D.gcap * 2 : 256;
        Garbage* ng = realloc(D.garbage, (size_t)ncap * sizeof *ng);
        if (!ng) return;
        D.garbage = ng;
        D.gcap = ncap;
    }
    D.garbage[D.ngarbage++] = (Garbage){img, mem, view};
}

static void retire_image(VkImage* img, ImgMem* mem, VkImageView* view) {
    garbage_push(*img, *mem, *view);
    *img = VK_NULL_HANDLE;
    memset(mem, 0, sizeof *mem);
    *view = VK_NULL_HANDLE;
}

static int make_image(Target* t) {
    VkImageUsageFlags use = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                            (t->depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
#ifdef VK_EXT_attachment_feedback_loop_layout
    if (D.feedback_loop_ok) use |= VK_IMAGE_USAGE_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT;
#endif
    if (!t->depth && D.pd && vkGetPhysicalDeviceFormatProperties) {
        VkFormatProperties fp;
        vkGetPhysicalDeviceFormatProperties(D.pd, t->fmt, &fp);
        if (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT)
            use |= VK_IMAGE_USAGE_STORAGE_BIT;
    }
    if (!t->layers) t->layers = 1;
    VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D, t->fmt, {t->w, t->h, 1}, 1, t->layers,
                            VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL, use, VK_SHARING_MODE_EXCLUSIVE};
    CK(vkCreateImage(D.dev, &ii, NULL, &t->img));
    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(D.dev, t->img, &mr);
    if (img_mem_alloc(&mr, &t->mem)) { vkDestroyImage(D.dev, t->img, NULL); t->img = VK_NULL_HANDLE; return -1; }
    if (vkBindImageMemory(D.dev, t->img, t->mem.mem, t->mem.off)) {
        vkDestroyImage(D.dev, t->img, NULL); t->img = VK_NULL_HANDLE;
        img_mem_free(&t->mem);
        return -1;
    }
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, t->img, VK_IMAGE_VIEW_TYPE_2D, t->fmt, {0},
                                {t->depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    if (vkCreateImageView(D.dev, &vi, NULL, &t->view)) goto fail;
    if (t->depth && t->fmt == VK_FORMAT_D32_SFLOAT_S8_UINT) {
        vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
        if (vkCreateImageView(D.dev, &vi, NULL, &t->aview)) goto fail;
        vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT;
        if (vkCreateImageView(D.dev, &vi, NULL, &t->sview)) goto fail;
        vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    }
    if (t->layers > 1)
        for (u32 l = 0; l < t->layers; l++) {
            vi.subresourceRange.baseArrayLayer = l;
            if (vkCreateImageView(D.dev, &vi, NULL, &t->lview[l])) goto fail;
        }
    t->fresh = 1;
    t->state = (ImgState){0};
    D.tg_gen++;
    return 0;
fail:
    for (u32 l = 0; l < t->layers && l < 64; l++) { if (t->lview[l]) { vkDestroyImageView(D.dev, t->lview[l], NULL); t->lview[l] = VK_NULL_HANDLE; } }
    if (t->sview) { vkDestroyImageView(D.dev, t->sview, NULL); t->sview = VK_NULL_HANDLE; }
    if (t->aview) { vkDestroyImageView(D.dev, t->aview, NULL); t->aview = VK_NULL_HANDLE; }
    if (t->view) { vkDestroyImageView(D.dev, t->view, NULL); t->view = VK_NULL_HANDLE; }
    if (t->img) { vkDestroyImage(D.dev, t->img, NULL); t->img = VK_NULL_HANDLE; }
    img_mem_free(&t->mem);
    return -1;
}
static void retire_view(VkImageView v) {
    if (v) garbage_push(VK_NULL_HANDLE, (ImgMem){0}, v);
}

// The game reuses the same memory for differently shaped targets within a frame (transient
// buffers). Each shape keeps its own image, so they aren't reallocated every frame.
static void end_rendering(void);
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

// Vulkan's "Compatible Formats for Depth-Stencil to/from Color Copies" table
// permits a bitwise copy for these individual aspects with maintenance8.
// Equal bytes per texel alone is insufficient (e.g. D32 -> RGBA8).
static int direct_ds_pair(VkFormat ds, VkImageAspectFlags plane, VkFormat color) {
    if (!D.direct_ds_copy) return 0;
    if (plane == VK_IMAGE_ASPECT_STENCIL_BIT)
        return ds == VK_FORMAT_D32_SFLOAT_S8_UINT && color == VK_FORMAT_R8_UINT;
    return plane == VK_IMAGE_ASPECT_DEPTH_BIT &&
           (ds == VK_FORMAT_D32_SFLOAT || ds == VK_FORMAT_D32_SFLOAT_S8_UINT) &&
           (color == VK_FORMAT_R32_SFLOAT || color == VK_FORMAT_R32_UINT);
}

typedef struct {
    VkImage img;
    ImgState* state;
    VkImageAspectFlags aspects, plane;  // transition the whole image, transfer one aspect
} CopyPlane;

static CopyPlane target_plane(Target* t, VkImageAspectFlags plane) {
    return (CopyPlane){t->img, &t->state, tg_aspect(t), plane};
}

// The staged and direct paths have the same dependencies on the two images.
// Only the shared scratch buffer needs the additional reuse and RAW barriers.
static void copy_plane(CopyPlane src, CopyPlane dst, VkRect2D rect, VkDeviceSize bytes, VkBuffer scratch) {
    BarList bl = {0};
    img_use(&bl, src.img, src.state, src.aspects, IMG_COPY_SRC);
    img_use(&bl, dst.img, dst.state, dst.aspects, IMG_COPY_DST);
    if (scratch)
        bar_add_buf(&bl, scratch, 0, bytes, VK_PIPELINE_STAGE_2_COPY_BIT, 0,
                    VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    bar_flush(&bl);
    VkOffset3D off = {rect.offset.x, rect.offset.y, 0};
    VkImageCopy rg = {{src.plane, 0, 0, 1}, off, {dst.plane, 0, 0, 1}, off, {rect.extent.width, rect.extent.height, 1}};
    if (!scratch) {
        vkCmdCopyImage(D.cb, src.img, src.state->layout, dst.img, dst.state->layout, 1, &rg);
        if (src.plane != dst.plane) {
            if ((src.plane | dst.plane) & VK_IMAGE_ASPECT_DEPTH_BIT) D.direct_depth++;
            else D.direct_stencil++;
            D.direct_ds_bytes += bytes;
        }
        return;
    }
    VkBufferImageCopy c = {0, 0, 0, rg.srcSubresource, off, rg.extent};
    vkCmdCopyImageToBuffer(D.cb, src.img, src.state->layout, scratch, 1, &c);
    bar_add_buf(&bl, scratch, 0, bytes, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    bar_flush(&bl);
    c.imageSubresource = rg.dstSubresource;
    vkCmdCopyBufferToImage(D.cb, scratch, dst.img, dst.state->layout, 1, &c);
    D.staged_ds++;
}

static VkRect2D depth_clear_rect(const u32* ctx, VkExtent2D extent, int scaled_depth);
static int full_clear_rect(VkRect2D rect, VkExtent2D extent);

// Only a depth-only pass has the exact target extent before ensure_pass.
// Alias transfers into it write depth alone, never the preserved stencil.
static int alias_overwritten(const u32* clear_ctx, const Target* to) {
    if (!clear_ctx || !to->depth || !(clear_ctx[0] & 1) || D.sun.scaled || D.full_target_copies) return 0;
    VkExtent2D extent = {to->w, to->h};
    return full_clear_rect(depth_clear_rect(clear_ctx, extent, 0), extent);
}

// The same memory drawn as one target and then used as another of the same pixel size
// (a 32-bit float colour target later used as the depth buffer): carry the contents over.
// Targets with matching pitch (kw, kh) share the same tiled layout even when their screen
// scissors (w, h) differ (e.g. a 2048x1152 R32F depth copy later bound as a 1920x1080 D32 target).
// A depth surface and its R32 view can have differently padded heights.
// Without a common row pitch the same rectangle need not cover the same bytes.
static int alias_extent_compatible(const Target* from, const Target* to) {
    if ((from->w == to->w && from->h == to->h) || (from->kw == to->kw && from->kh == to->kh)) return 1;
    if (from->addr != to->addr || from->kw != to->kw || from->layers != 1 || to->layers != 1 ||
        from->depth == to->depth) return 0;
    VkFormat ds = from->depth ? from->fmt : to->fmt;
    VkFormat color = from->depth ? to->fmt : from->fmt;
    return (ds == VK_FORMAT_D32_SFLOAT || ds == VK_FORMAT_D32_SFLOAT_S8_UINT) && color == VK_FORMAT_R32_SFLOAT;
}

static void carry_alias(Target* from, Target* to, const u32* clear_ctx) {
    u32 bpp = fmt_bytes(from->fmt);
    if (!bpp || bpp != fmt_bytes(to->fmt) || from->layers != to->layers || from->fresh) return;
    if (!alias_extent_compatible(from, to)) return;
    u32 cw = from->w < to->w ? from->w : to->w;
    u32 ch = from->h < to->h ? from->h : to->h;
    if (!cw || !ch) return;
    end_rendering();
    VkImageAspectFlags fa = from->depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    VkImageAspectFlags ta = to->depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    VkDeviceSize need = (VkDeviceSize)cw * ch * bpp;
    if (alias_overwritten(clear_ctx, to)) {
        D.alias_skipped++;
        D.copy_bytes_saved += need;
        return;
    }
    VkBuffer scratch = VK_NULL_HANDLE;
    if (from->depth != to->depth &&
        !direct_ds_pair(from->depth ? from->fmt : to->fmt, VK_IMAGE_ASPECT_DEPTH_BIT, from->depth ? to->fmt : from->fmt)) {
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
        scratch = D.alias_buf;
    }
    copy_plane(target_plane(from, fa), target_plane(to, ta), (VkRect2D){{0}, {cw, ch}}, need, scratch);
    to->fresh = 0;
    from->rec_batch = D.flushes + 1;
    to->rec_batch = D.flushes + 1;
    to->wstamp = from->wstamp;
    to->gen++;
    D.alias_copies++;
    D.tg_gen++;
}

static void retire_swv(Target* t) {
    for (int i = 0; i < t->nswv; i++) retire_view(t->swv[i].v);
    t->nswv = 0;
}

// A target first drawn as one layer and later as slice N of a layered target: give it enough
// layers (32 or 64) and keep what layer 0 already holds.
static void promote_layers(Target* t, u32 need) {
    u32 nl = need <= 32 ? 32 : 64;
    Target old = *t;
    t->img = VK_NULL_HANDLE; memset(&t->mem, 0, sizeof t->mem); t->view = VK_NULL_HANDLE; t->aview = t->sview = VK_NULL_HANDLE;
    memset(t->lview, 0, sizeof t->lview);
    t->layers = nl;
    t->vol_img = VK_NULL_HANDLE; t->vol_view = VK_NULL_HANDLE; memset(&t->vol_mem, 0, sizeof t->vol_mem);
    t->vol_state = (ImgState){0};
    if (make_image(t)) { *t = old; return; }
    if (!old.fresh) {
        end_rendering();
        VkImageAspectFlags a = tg_aspect(t);
        BarList bl = {0};
        img_use(&bl, old.img, &old.state, a, IMG_COPY_SRC);
        img_use(&bl, t->img, &t->state, a, IMG_COPY_DST);
        bar_flush(&bl);
        VkImageCopy rg = {{a, 0, 0, old.layers}, {0, 0, 0}, {a, 0, 0, old.layers}, {0, 0, 0}, {t->w, t->h, 1}};
        vkCmdCopyImage(D.cb, old.img, old.state.layout, t->img, t->state.layout, 1, &rg);
        t->fresh = 0;
        t->rec_batch = D.flushes + 1;
    }
    retire_image(&old.img, &old.mem, &old.view);
    retire_view(old.aview);
    retire_view(old.sview);
    retire_image(&old.vol_img, &old.vol_mem, &old.vol_view);
    for (u32 l = 0; l < old.layers && l < 64; l++) retire_view(old.lview[l]);
    retire_swv(t);
    target_update_footprint(t);
    t->gen++;
    D.tg_gen++;
}

// The image is sized to what the game draws (the screen scissor, e.g. 1920x1080) rather than
// the padded pitch (1920x1088, 2048x1152), so textures that read it back match it exactly.
// If a later draw covers more, the image grows and keeps its contents.
// When preserve_guest=1 (raised-resolution depth growth), canonical guest_w/guest_h are
// preserved and scale_x/scale_y record the exact scaling factor.
static void grow_extent_ex(Target* t, u32 ew, u32 eh, int preserve_guest) {
    Target old = *t;
    t->w = ew > t->w ? ew : t->w;
    t->h = eh > t->h ? eh : t->h;
    t->img = VK_NULL_HANDLE; memset(&t->mem, 0, sizeof t->mem); t->view = VK_NULL_HANDLE; t->aview = t->sview = VK_NULL_HANDLE;
    memset(t->lview, 0, sizeof t->lview);
    if (make_image(t)) { *t = old; return; }
    if (!old.fresh) {
        end_rendering();
        VkImageAspectFlags a = tg_aspect(t);
        BarList bl = {0};
        img_use(&bl, old.img, &old.state, a, IMG_COPY_SRC);
        img_use(&bl, t->img, &t->state, a, IMG_COPY_DST);
        bar_flush(&bl);
        VkImageCopy rg = {{a, 0, 0, t->layers}, {0, 0, 0}, {a, 0, 0, t->layers}, {0, 0, 0}, {old.w, old.h, 1}};
        vkCmdCopyImage(D.cb, old.img, old.state.layout, t->img, t->state.layout, 1, &rg);
        t->fresh = 0;
        t->rec_batch = D.flushes + 1;
    }
    retire_image(&old.img, &old.mem, &old.view);
    retire_view(old.aview);
    retire_view(old.sview);
    for (u32 l = 0; l < old.layers && l < 64; l++) retire_view(old.lview[l]);
    retire_swv(t);
    if (preserve_guest && old.guest_w && old.guest_h)
        target_set_canonical(t, old.guest_w, old.guest_h);
    else
        target_set_canonical(t, t->w, t->h);
    t->sub_gen = ~0ull;
    t->vol_gen = ~0ull;
    t->gen++;
    D.tg_gen++;
}
static void grow_extent(Target* t, u32 ew, u32 eh) { grow_extent_ex(t, ew, eh, 0); }

static Target* get_target(u64 addr, u32 w, u32 h, VkFormat fmt, int depth, u32 layers, u32 ew, u32 eh,
                          const u32* clear_ctx) {
    if (!ew || ew > w) ew = w;
    if (!eh || eh > h) eh = h;
    if (layers < 1) layers = 1;
    if (layers > 64) layers = 64;
    if (!addr || !w || !h || w > 16384 || h > 16384 || fmt == VK_FORMAT_UNDEFINED) return NULL;
    TgAddrEnt* ent = tg_ht_find(addr);
    Target* newest = (ent && ent->newest >= 0) ? &D.tg[ent->newest] : NULL;
    for (int idx = ent ? ent->head : -1; idx >= 0; idx = D.tg[idx].addr_next) {
        Target* t = &D.tg[idx];
        if (t->kw == w && t->kh == h && t->fmt == fmt && t->depth == depth) {
            if (t->layers < layers) promote_layers(t, layers);
            if (ew > t->w || eh > t->h) grow_extent(t, ew, eh);
            if (newest && newest != t && newest->wstamp > t->wstamp) carry_alias(newest, t, clear_ctx);
            t->stamp = ++D.stamp_ctr;
            if (ent->newest != idx) {
                ent->newest = idx;
                D.tg_gen++;
            }
            return t;
        }
    }
    int slot_idx;
    Target* t;
    int growing = D.ntg < MAX_TARGETS;
    if (growing) {
        slot_idx = D.ntg++;
        t = &D.tg[slot_idx];
    } else {  // full: replace the least recently used
        slot_idx = 0;
        for (int i = 1; i < D.ntg; i++)
            if (D.tg[i].stamp < D.tg[slot_idx].stamp) slot_idx = i;
        t = &D.tg[slot_idx];
        tg_ht_unlink(slot_idx);
        if (t->depth) depth_tg_remove(slot_idx);
        retire_image(&t->img, &t->mem, &t->view);
        retire_view(t->aview);
        retire_view(t->sview);
        retire_image(&t->sub_img, &t->sub_mem, &t->sub_view);
        retire_image(&t->vol_img, &t->vol_mem, &t->vol_view);
        retire_image(&t->row_img, &t->row_mem, &t->row_view);
        retire_image(&t->s8_img, &t->s8_mem, &t->s8_view);
        for (u32 l = 0; l < t->layers && l < 64; l++) retire_view(t->lview[l]);
        retire_swv(t);
    }
    memset(t, 0, sizeof *t);
    t->addr_next = -1;
    {   // the first targets made, with the sizes they come from (for resolution problems)
        static int logged;
        if (logged < 80 && (w >= 512 || h >= 512)) {
            logged++;
            d1_log("[target] new %s 0x%010lx: pitch size %ux%u, screen scissor %ux%u -> image %ux%u, format %d", depth ? "depth" : "colour", addr, w, h,
                   ew, eh, ew < w ? ew : w, eh < h ? eh : h, (int)fmt);
        }
    }
    t->addr = addr;
    t->kw = w;
    t->kh = h;
    t->w = ew;
    t->h = eh;
    t->fmt = fmt;
    t->depth = depth;
    t->layers = layers;
    t->stamp = ++D.stamp_ctr;
    {
        u32 rw = 0, rh = 0;
        if (res_raised_dims(&rw, &rh) && rw > 1920 && rh > 1080 &&
            ((ew == rw && eh == rh) || (ew * 2 == rw && eh * 2 == rh))) {
            u32 gw = (u32)((u64)ew * 1920ull / rw);
            u32 gh = (u32)((u64)eh * 1080ull / rh);
            target_set_canonical(t, gw, gh);
        } else {
            target_set_canonical(t, ew, eh);
        }
    }
    if (make_image(t)) {
        // No hash or depth-list entry has been published. Reuse the free
        // slot on retry instead of evicting another live target.
        memset(t, 0, sizeof *t);
        if (growing) D.ntg--;
        return NULL;
    }
    target_update_footprint(t);
    TgAddrEnt* nent = tg_ht_get_or_insert(addr);
    if (nent) {
        t->addr_next = nent->head;
        nent->head = slot_idx;
        nent->newest = slot_idx;
    }
    if (depth) depth_tg_add(slot_idx);
    if (newest && newest->wstamp) carry_alias(newest, t, clear_ctx);
    D.tg_gen++;
    return t;
}

// A texture that describes only part of a target (a 160x90 image in a 256x128 target, a
// 1920x1080 image in a 1920x1088 one) samples a copy of that corner, so its coordinates match.
// Non-identity T# component swizzles (such as 000R tile masks or RRRR depth reads) get cached
// views over the same image so shaders see the exact channels the T# specifies.
static int res_raised(void);
static VkComponentSwizzle tex_sel(u32 s);
// Images hold shader-order channels. Compose the CB memory order with the T# selects
// before looking up the view. Constant zero and one selectors must survive unchanged.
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

static void target_set_swap(Target* tg, u32 swap) {
    if (tg->swap == swap) return;
    tg->swap = swap;
    D.tg_gen++;  // invalidate cached target bindings and descriptor sets
}

static VkImageView target_swizzle_view(Target* tg, VkImage img, VkImageView def_view, u32 sw, int arr) {
    sw = swap_sel(sw, tg->depth ? 0 : tg->swap) & 0xfff;
    if (sw == 0xfac && !arr) return def_view;  // R, G, B, A identity, 2D view
    for (int i = 0; i < tg->nswv; i++)
        if (tg->swv[i].img == img && tg->swv[i].sw == sw && tg->swv[i].arr == (u8)(arr != 0)) return tg->swv[i].v;
    if (tg->nswv >= 8) return arr ? VK_NULL_HANDLE : def_view;
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, img,
                                arr ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D, tg->fmt,
                                {tex_sel(sw), tex_sel(sw >> 3), tex_sel(sw >> 6), tex_sel(sw >> 9)},
                                {tg->depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    VkImageView v = VK_NULL_HANDLE;
    if (vkCreateImageView(D.dev, &vi, NULL, &v)) return arr ? VK_NULL_HANDLE : def_view;
    tg->swv[tg->nswv].img = img;
    tg->swv[tg->nswv].sw = sw;
    tg->swv[tg->nswv].arr = (u8)(arr != 0);
    tg->swv[tg->nswv].v = v;
    tg->nswv++;
    return v;
}
// Start from the final Vulkan scissor or clear rectangle. All attachments
// LOAD/STORE the remaining pixels. Track each cached aspect independently.
static void damage_add(CopyDamage* d, u64 gen, VkRect2D r) {
    if (d->through != gen) return;
    d->through++;
    if (!r.extent.width || !r.extent.height) return;
    VkRect2D a = d->rect;
    if (!a.extent.width) { d->rect = r; return; }
    s32 x = a.offset.x < r.offset.x ? a.offset.x : r.offset.x;
    s32 y = a.offset.y < r.offset.y ? a.offset.y : r.offset.y;
    u32 ax = a.offset.x + a.extent.width, ay = a.offset.y + a.extent.height;
    u32 rx = r.offset.x + r.extent.width, ry = r.offset.y + r.extent.height;
    d->rect = (VkRect2D){{x, y}, {(ax > rx ? ax : rx) - x, (ay > ry ? ay : ry) - y}};
}

static void target_written(Target* t, VkImageAspectFlags aspects, VkRect2D rect, u64 stamp) {
    if (t->sub_img)
        damage_add(&t->sub_damage, t->gen, (aspects & (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_COLOR_BIT)) ? rect : (VkRect2D){0});
    if (t->s8_img)
        damage_add(&t->s8_damage, t->gen, (aspects & VK_IMAGE_ASPECT_STENCIL_BIT) ? rect : (VkRect2D){0});
    t->gen++;
    t->wstamp = stamp;
}

// A copy covers the top-left w by h pixels. Never narrow the synchronization
// range, only the transfer itself. An empty intersection reuses the old view.
static VkRect2D copy_damage(const CopyDamage* d, u64 gen, int fresh, u32 w, u32 h, u32 bpp) {
    if (D.full_target_copies || fresh || d->through != gen) return (VkRect2D){{0}, {w, h}};
    VkRect2D r = d->rect;
    u32 x = r.offset.x, y = r.offset.y;
    if (x >= w || y >= h) r = (VkRect2D){0};
    else {
        if (r.extent.width > w - x) r.extent.width = w - x;
        if (r.extent.height > h - y) r.extent.height = h - y;
    }
    u64 pixels = (u64)r.extent.width * r.extent.height;
    if (pixels < (u64)w * h) {
        if (pixels) D.copy_reduced++;
        else D.copy_skipped++;
        D.copy_bytes_saved += ((u64)w * h - pixels) * bpp;
    }
    return r;
}

static inline int whole_target_sample(const Target* tg, u32 tw, u32 th);
static VkImageView target_region_view(Target* tg, u32 tw, u32 th, u32 sw, int* is_sub) {
    *is_sub = 0;
    if (whole_target_sample(tg, tw, th)) {
        if ((tw < tg->w || th < tg->h) && tg->w >= 1024 && tg->h >= 512) {
            static int logged;
            if (logged < 30) {
                logged++;
                d1_log("[target] texture reads %ux%u of %ux%u target 0x%010lx (guest %ux%u, scale %.2fx%.2f, format %d): whole target used",
                       tw, th, tg->w, tg->h, tg->addr, tg->guest_w, tg->guest_h, tg->scale_x, tg->scale_y, (int)tg->fmt);
            }
        }
        return target_swizzle_view(tg, tg->img, tg->view, sw, 0);
    }
    if (tg->w >= 1024 && tg->h >= 512) {
        static int logged;
        if (logged < 30) {
            logged++;
            d1_log("[target] texture reads %ux%u of the %ux%u target 0x%010lx (guest %ux%u, format %d)",
                   tw, th, tg->w, tg->h, tg->addr, tg->guest_w, tg->guest_h, (int)tg->fmt);
        }
    }
    if (tw > tg->w) tw = tg->w;
    if (th > tg->h) th = tg->h;
    if (!tg->sub_img || tg->sub_w != tw || tg->sub_h != th) {
        if (tg->sub_img) retire_swv(tg);
        retire_image(&tg->sub_img, &tg->sub_mem, &tg->sub_view);
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D, tg->fmt, {tw, th, 1}, 1, 1,
                                VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_SHARING_MODE_EXCLUSIVE};
        if (vkCreateImage(D.dev, &ii, NULL, &tg->sub_img)) { tg->sub_img = VK_NULL_HANDLE; return target_swizzle_view(tg, tg->img, tg->view, sw, 0); }
        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(D.dev, tg->sub_img, &mr);
        if (img_mem_alloc(&mr, &tg->sub_mem)) { vkDestroyImage(D.dev, tg->sub_img, NULL); tg->sub_img = VK_NULL_HANDLE; return target_swizzle_view(tg, tg->img, tg->view, sw, 0); }
        if (vkBindImageMemory(D.dev, tg->sub_img, tg->sub_mem.mem, tg->sub_mem.off)) {
            vkDestroyImage(D.dev, tg->sub_img, NULL); tg->sub_img = VK_NULL_HANDLE; img_mem_free(&tg->sub_mem); return target_swizzle_view(tg, tg->img, tg->view, sw, 0);
        }
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, tg->sub_img, VK_IMAGE_VIEW_TYPE_2D, tg->fmt, {0},
                                    {tg->depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        vkCreateImageView(D.dev, &vi, NULL, &tg->sub_view);
        tg->sub_w = tw;
        tg->sub_h = th;
        tg->sub_fresh = 1;
        tg->sub_state = (ImgState){0};
        tg->sub_gen = ~0ull;
    }
    if (tg->sub_gen != tg->gen) {
        u32 bpp = fmt_bytes(tg->fmt);
        VkRect2D r = copy_damage(&tg->sub_damage, tg->gen, tg->sub_fresh, tw, th, bpp);
        end_rendering();  // preserve pass-end writebacks even when the copy is empty
        if (r.extent.width) {
            VkImageAspectFlags asp = tg->depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
            CopyPlane dst = {tg->sub_img, &tg->sub_state, tg_aspect(tg), asp};
            copy_plane(target_plane(tg, asp), dst, r, (VkDeviceSize)r.extent.width * r.extent.height * bpp, VK_NULL_HANDLE);
            tg->fresh = 0; tg->sub_fresh = 0;
            tg->rec_batch = D.flushes + 1;
            D.region_copies++;
        }
        tg->sub_damage = (CopyDamage){.through = tg->gen};
        tg->sub_gen = tg->gen;
    }
    *is_sub = 1;
    return target_swizzle_view(tg, tg->sub_img, tg->sub_view, sw, 0);
}

static VkFormat tex_format(u32 dfmt, u32 nfmt, u32* bpe, u32* blk);
// The SDK's image-copy compute shader (image_load from one texture, image_store into another):
// done as a GPU copy from the source render target into a target at the destination's address,
// which later draws sample like any other target. Returns 0 when the copy was recorded.
int d1_draw_copy_rect(const u32 src[8], const u32 dst[8], u32 sx, u32 sy, u32 dx, u32 dy, u32 w, u32 h) {
    if (d1_split) d1_split_drain(DRAIN_COPY);
    if (!D.ok || !w || !h) return -1;
    draw_lock();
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
        Target* dt = get_target(da, dw, dh, df, 0, 1, dw, dh, NULL);
        if (dt && dt != st) {
            end_rendering();
            BarList bl = {0};
            img_use(&bl, st->img, &st->state, VK_IMAGE_ASPECT_COLOR_BIT, IMG_COPY_SRC);
            img_use(&bl, dt->img, &dt->state, VK_IMAGE_ASPECT_COLOR_BIT, IMG_COPY_DST);
            bar_flush(&bl);
            if (st->fresh || dt->fresh) D.tg_gen++;
            st->fresh = 0; dt->fresh = 0;
            st->rec_batch = D.flushes + 1; dt->rec_batch = D.flushes + 1;
            VkImageCopy rg = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {(int32_t)sx, (int32_t)sy, 0},
                              {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {(int32_t)dx, (int32_t)dy, 0}, {w, h, 1}};
            vkCmdCopyImage(D.cb, st->img, st->state.layout, dt->img, dt->state.layout, 1, &rg);
            D.wctr++;
            dt->gen++;
            dt->wstamp = D.wctr;
            target_set_swap(dt, dt->fmt == st->fmt ? st->swap : 0);
            D.cs_copies++;
            rc = 0;
        }
    }
    draw_unlock();
    return rc;
}

void d1_draw_lock(void) {
    pthread_mutex_lock(&D.present_gate);
    __atomic_add_fetch(&D.m_waiters, 1, __ATOMIC_RELAXED);
    pthread_mutex_lock(&D.m);
    __atomic_sub_fetch(&D.m_waiters, 1, __ATOMIC_RELAXED);
    pthread_mutex_unlock(&D.present_gate);
}
void d1_draw_unlock(void) { pthread_mutex_unlock(&D.m); }

// call with the draw lock held
int d1_draw_display_image(u64 addr, VkImage* img, VkImageView* view, u32* w, u32* h) {
    if (!D.ok) return -1;
    Target* t = find_target(addr);
    if (t && !t->depth && !t->fresh) { *img = t->img; *view = t->layers > 1 ? VK_NULL_HANDLE : t->view; *w = t->w; *h = t->h; return 0; }
    return -1;
}

// Called with BOTH D.m and vk.lock held from d1_vk_present(). Flushes pending D.cb if it
// touched this target (keeping queue submission order strictly ahead of the present CB), then
// records the synchronization2 layout transition into `cb` and updates `t->state`.
VkImageLayout d1_draw_transition_display(VkCommandBuffer cb, u64 addr, int for_compute) {
    Target* t = find_target(addr);
    if (!t || t->depth || t->fresh) return VK_IMAGE_LAYOUT_GENERAL;
    if (D.recording && t->rec_batch == D.flushes + 1)
        flush_locked_mode_ex(0, 1);
    BarList bl = {0};
    img_use_cb(cb, &bl, t->img, &t->state, VK_IMAGE_ASPECT_COLOR_BIT,
               for_compute ? IMG_SAMPLE_CS : IMG_XFER_SRC);
    bar_flush_cb(cb, &bl);
    return t->state.layout;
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

// The translation cache keys include guest linkage and descriptor metadata.
// Distinct entries can produce identical SPIR-V. Give them the same Vulkan
// handle before pipeline lookup, including while the first build is pending.
// Only the draw thread uses this table. ShaderEnt owns the immutable words
// for the renderer lifetime. Replay owns and destroys separate temporary modules.
typedef struct DrawModule {
    const u32* code;
    size_t words;
    VkShaderModule module;
    struct DrawModule* next;
} DrawModule;
static VkShaderModule draw_module(const u32* code, size_t words) {
    static DrawModule* buckets[16384];
    if (!code || !words) return VK_NULL_HANDLE;
    size_t bytes = words * sizeof *code;
    DrawModule** head = &buckets[hash_bytes(code, bytes) % (sizeof buckets / sizeof *buckets)];
    for (DrawModule* e = *head; e; e = e->next)
        if (e->words == words && !memcmp(e->code, code, bytes)) {
            draw_count(&D.modules_reused, 1);
            return e->module;
        }
    VkShaderModule module = make_module(code, words);
    if (!module) return VK_NULL_HANDLE;
    draw_count(&D.modules_created, 1);
    DrawModule* e = malloc(sizeof *e);
    if (e) {
        *e = (DrawModule){code, words, module, *head};
        *head = e;
    }
    return module;
}

static VkShaderModule get_rect_gs(u32 mask) {
    for (int i = 0; i < D.ngs; i++)
        if (D.gs[i].mask == mask) return D.gs[i].m;
    if (D.ngs >= 64) return VK_NULL_HANDLE;
    size_t n;
    uint32_t* w = rect_gs(mask, &n);
    VkShaderModule mod = make_module(w, n);
    D.gs[D.ngs].code = w;
    D.gs[D.ngs].words = n;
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
static VkBlendFactor bf(u32 v) {
    if (v >= 21) return VK_BLEND_FACTOR_ONE;
    if (v >= 15 && v <= 18 && D.dev && !D.dual_src_blend_ok) return BLEND[v - 13];
    return BLEND[v];
}

static u32 key_hash(const PipeKey* k) {
    // Independent lanes keep the handle and state hash off one long
    // multiply chain. Full key comparison still resolves collisions.
    u64 words[12];
    memcpy(words, k, sizeof words);
    u64 a = words[0], b = words[1], c = words[2];
    for (int i = 3; i < 12; i += 3) {
        a = a * 0x9e3779b97f4a7c15ull + words[i];
        b = b * 0xbf58476d1ce4e5b9ull + words[i + 1];
        c = c * 0x94d049bb133111ebull + words[i + 2];
    }
    u64 h = a ^ (b >> 17 | b << 47) ^ (c >> 31 | c << 33) ^
            ((u32)k->state.topo_class | (u32)k->state.depth_clamp << 16);
    return (u32)(((h ^ (h >> 32)) * 0x9e3779b97f4a7c15ull) >> 32);
}
static struct PipeEnt* pipe_slot(const PipeKey* k, u32 h) {
    u32 m = D.pcap - 1;
    for (u32 i = h & m;; i = (i + 1) & m) {
        struct PipeEnt* e = &D.pt[i];
        if (!e->used || (e->h == h && !memcmp(&e->key, k, PIPE_KEY_BYTES))) return e;
    }
}
static int pipe_grow(void) {
    u32 ncap = D.pcap ? D.pcap * 2 : 8192;
    struct PipeEnt* n = calloc(ncap, sizeof *n);
    if (!n) return 0;
    struct PipeEnt* old = D.pt;
    u32 ocap = D.pcap;
    // All cached pointers belong to the old allocation.
    memset(D.pipe_mru, 0, sizeof D.pipe_mru);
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
    VkPipelineInputAssemblyStateCreateInfo ias = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, NULL, 0, classes[k->state.topo_class]};
    VkPipelineViewportStateCreateInfo vps = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, NULL, 0, 1, NULL, 1, NULL};
    VkPipelineRasterizationStateCreateInfo rs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
                                                 .depthClampEnable = (k->state.depth_clamp & 1u) ? VK_TRUE : VK_FALSE,
                                                 .polygonMode = VK_POLYGON_MODE_FILL, .lineWidth = 1,
                                                 .depthBiasEnable = VK_TRUE};  // values are dynamic, 0 when the game has it off
    VkPipelineMultisampleStateCreateInfo ms = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
    VkPipelineDepthStencilStateCreateInfo ds = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendAttachmentState cba[8];
    u32 ncolor = 0;
    for (int i = 0; i < 8; i++)
        if (k->state.color[i]) ncolor = i + 1;
    for (u32 i = 0; i < ncolor; i++) {
        u32 b = k->state.blend[i];
        VkPipelineColorBlendAttachmentState* a = &cba[i];
        memset(a, 0, sizeof *a);
        a->colorWriteMask = (k->state.target_mask >> (i * 4)) & 0xf;
        if (b & (1u << 30)) {
            a->blendEnable = 1;
            a->srcColorBlendFactor = bf(b & 0x1f);
            a->colorBlendOp = BLEND_OP[((b >> 5) & 7) < 5 ? (b >> 5) & 7 : 0];
            a->dstColorBlendFactor = bf((b >> 8) & 0x1f);
            if (b & (1u << 29)) {
                a->srcAlphaBlendFactor = bf((b >> 16) & 0x1f);
                a->alphaBlendOp = BLEND_OP[((b >> 21) & 7) < 5 ? (b >> 21) & 7 : 0];
                a->dstAlphaBlendFactor = bf((b >> 24) & 0x1f);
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
    VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, NULL, 0, ncolor, k->state.color, k->state.depth,
                                        k->state.depth == VK_FORMAT_D32_SFLOAT_S8_UINT ? k->state.depth : VK_FORMAT_UNDEFINED};
    // A successful no-compile probe can also come from a driver-internal
    // cache. Ask Vulkan 1.3 specifically about the application cache.
    VkPipelineCreationFeedback feedback = {0};
    VkPipelineCreationFeedbackCreateInfo report = {.sType = VK_STRUCTURE_TYPE_PIPELINE_CREATION_FEEDBACK_CREATE_INFO,
                                                   .pPipelineCreationFeedback = &feedback};
    if (D.pcache) ri.pNext = &report;
    if (__builtin_expect(g_gpu_prof == GPU_PROF_ALL && D.pipe_exec_props, 0))
        flags |= VK_PIPELINE_CREATE_CAPTURE_STATISTICS_BIT_KHR;
#ifdef VK_EXT_attachment_feedback_loop_layout
    if (D.feedback_loop_ok) {
        if (k->state.depth_clamp & 2u) flags |= VK_PIPELINE_CREATE_COLOR_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT;
        if (k->state.depth_clamp & 4u) flags |= VK_PIPELINE_CREATE_DEPTH_STENCIL_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT;
    }
#endif
    VkGraphicsPipelineCreateInfo gp = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .pNext = &ri, .stageCount = (u32)ns,
                                       .pStages = st, .pVertexInputState = &vis, .pInputAssemblyState = &ias, .pViewportState = &vps,
                                       .pRasterizationState = &rs, .pMultisampleState = &ms, .pDepthStencilState = &ds,
                                       .pColorBlendState = &cbs, .pDynamicState = &dys, .layout = D.pl, .flags = flags};
    *out = VK_NULL_HANDLE;
    VkResult r = vkCreateGraphicsPipelines(D.dev, D.pcache, 1, &gp, NULL, out);
    if (D.pcache) {
        if (r == VK_SUCCESS) {
            pcache_note(flags);
            D.pcache_created++;
            if (feedback.flags & VK_PIPELINE_CREATION_FEEDBACK_VALID_BIT) {
                D.pcache_feedback++;
                if (feedback.flags & VK_PIPELINE_CREATION_FEEDBACK_APPLICATION_PIPELINE_CACHE_HIT_BIT)
                    D.pcache_hits++;
            }
        } else if (r == VK_PIPELINE_COMPILE_REQUIRED) D.pcache_required++;
    }
    if (r && r != VK_PIPELINE_COMPILE_REQUIRED) {
        static int warned;
        if (__atomic_fetch_add(&warned, 1, __ATOMIC_RELAXED) < 8) d1_log("[draw] pipeline creation failed: %d", r);
    }
    if (r) *out = VK_NULL_HANDLE;
    return r;
}

// Only bits consumed by create_pipeline belong in the key. Disabled blending
// and shared colour/alpha factors otherwise retain stale register values.
static u32 pipeline_blend(u32 b) {
    if (!(b & (1u << 30))) return 0;
    return b & ((b & (1u << 29)) ? 0x7fff1fffu : 0x40001fffu);
}

// Start a cold compile before index and constant preparation. The first use
// joins the job just before binding, preserving draw order and attachments.
struct PipeJob {
    PipeKey key;
    VkPipeline p;
    u64 probe_ns;  // synchronous cache probe before this worker ran
    u64 build_ns;  // worker driver call only, published together with p
    _Atomic int done;  // also polled without the job mutex at draw queue checkpoints
    int prewarm;
    struct PipeJob* next;
};
static pthread_mutex_t g_pj_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_pj_c = PTHREAD_COND_INITIALIZER;
static struct PipeJob *g_pj_head, *g_pj_tail;
static pthread_cond_t g_pj_done = PTHREAD_COND_INITIALIZER;
static void pipe_publish(struct PipeJob* j, VkPipeline p) {
    pthread_mutex_lock(&g_pj_m);
    j->p = p;
    atomic_store_explicit(&j->done, 1, memory_order_relaxed);
    pthread_cond_broadcast(&g_pj_done);
    pthread_mutex_unlock(&g_pj_m);
}
static VkPipeline pipe_join(struct PipeJob* j, u64* build_ns) {
    pthread_mutex_lock(&g_pj_m);
    if (!j->done) {
        u64 start = now_ns();
        do pthread_cond_wait(&g_pj_done, &g_pj_m); while (!j->done);
        u64 elapsed = now_ns() - start;
        D.pipe_wait_ns += elapsed;
        D.pipe_waits++;
        if (j->prewarm) {
            D.replay_wait_ns += elapsed;
            D.replay_waits++;
        }
    }
    pthread_mutex_unlock(&g_pj_m);
    VkPipeline p = j->p;
    if (build_ns) *build_ns = j->build_ns;
    if (!j->prewarm) free(j);
    return p;
}
static struct PipeJob* prewarm_hint_pop_locked(void);
static void prewarm_hint_run(struct PipeJob* j);
static void* pipe_worker(void* arg) {
    (void)arg;
    for (;;) {
        pthread_mutex_lock(&g_pj_m);
        struct PipeJob* j = NULL;
        int is_hint = 0;
        for (;;) {
            if (g_pj_head) {
                j = g_pj_head;
                g_pj_head = j->next;
                if (!g_pj_head) g_pj_tail = NULL;
                break;
            }
            if ((j = prewarm_hint_pop_locked()) != NULL) {
                is_hint = 1;
                break;
            }
            pthread_cond_wait(&g_pj_c, &g_pj_m);
        }
        pthread_mutex_unlock(&g_pj_m);
        if (is_hint) {
            prewarm_hint_run(j);
            continue;
        }
        VkPipeline p;
        // A long build can be completely hidden by another job in the same
        // pass. Measure it independently of queue delay and draw-thread waits.
        struct timespec start, end;
        clock_gettime(CLOCK_MONOTONIC, &start);
        create_pipeline(&j->key, 0, &p);
        clock_gettime(CLOCK_MONOTONIC, &end);
        j->build_ns = (end.tv_sec - start.tv_sec) * 1000000000ll + end.tv_nsec - start.tv_nsec;
        pipe_publish(j, p);
    }
    return NULL;
}
static int pipe_async(void) {
    static int on = -1;
    if (on >= 0) return on;
    on = getenv("D1_SYNC_PIPELINES") == NULL;
    if (!on) { d1_log("[draw] D1_SYNC_PIPELINES: pipelines are built when first needed, on the GPU thread (old way)"); return on; }
    long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
    int n = (int)(ncpu / 2);
    if (n < 2) n = 2;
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
#include "d1prewarm.h"

static PipeStats g_last_pipe_stats;
static void pipe_stats_fetch(struct PipeEnt* slot) {
    if (!slot || !slot->p || slot->stats.valid || !D.pipe_exec_props) return;
    u32 regs = 0, bin = 0, st = 0, lm = 0;
    if (d1vk_pipe_fs_stats(slot->p, &regs, &bin, &st, &lm))
        slot->stats = (PipeStats){regs, bin, st, lm, 1};
}
static VkPipeline pipe_finish(struct PipeEnt* slot, u64* build_ns) {
    if (slot->job) {
        slot->p = pipe_join(slot->job, build_ns);
        slot->job = NULL;
    }
    if (__builtin_expect(g_gpu_prof == GPU_PROF_ALL, 0)) {
        pipe_stats_fetch(slot);
        g_last_pipe_stats = slot->stats;
    }
    if (slot->p && draw_cache_on()) {
        for (int i = PIPE_MRU_N - 1; i; i--) D.pipe_mru[i] = D.pipe_mru[i - 1];
        D.pipe_mru[0] = slot;
    }
    return slot->p;
}
static VkPipeline pipe_ready(struct PipeEnt* slot) {
    return pipe_finish(slot, NULL);
}
static int pipe_pass(const PipeState* s) {
    return !s->depth ? 0 : s->target_mask ? 1 : 2;
}
// A no-compile probe still makes a blocking driver call. Charge it once,
// separately from worker joins, and retain expensive hits and synchronous
// fallbacks for replay just like visible waits on asynchronous builds.
static u64 pipe_demand_create(struct PipeEnt* slot, int probe) {
    u64 start = now_ns();
    create_pipeline(&slot->key, probe ? VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT : 0, &slot->p);
    u64 ns = now_ns() - start;
    draw_count(probe ? &D.pipe_probe_ns : &D.pipe_sync_ns, ns);
    if (!probe) D.pipe_sync++;
    return ns;
}
static VkPipeline pipe_demand_finish(struct PipeEnt* slot, const ShaderEnt* vm, const ShaderEnt* pm, u64 ns) {
    if (slot->p) prewarm_learn(&slot->key, vm, pm, ns, 0);
    return pipe_ready(slot);
}
static VkPipeline pipe_resolve(struct PipeEnt* slot, const ShaderEnt* vm, const ShaderEnt* pm) {
    // A pass break during draw preparation or another draw using the same
    // key may have joined this job already.
    if (!slot->job) return slot->p;
    u64 before = D.pipe_wait_ns;
    int replay = slot->job->prewarm;
    u64 probe_ns = slot->job->probe_ns;
    u64 build_ns = 0;
    VkPipeline p = pipe_finish(slot, &build_ns);
    if (D.pipe_wait_ns != before)
        draw_count(&D.pipe_wait_by_pass[pipe_pass(&slot->key.state)], D.pipe_wait_ns - before);
    if (replay && !p) {
        // A failed speculative create must never poison the real key.
        u64 sync_ns = pipe_demand_create(slot, 0);
        return pipe_demand_finish(slot, vm, pm, D.pipe_wait_ns - before + sync_ns);
    }
    // A slow join on an in-flight replay also needs earlier scheduling on
    // the next launch. Ready pipelines contribute zero and stay untouched.
    if (p) prewarm_learn(&slot->key, vm, pm, probe_ns + D.pipe_wait_ns - before, build_ns);
    return p;
}
// Only the renderer modifies the table. Slot pointers expire at the next
// lookup that grows it, so deferred draws retain keys instead.
static VkPipeline get_pipeline(const PipeKey* k, const ShaderEnt* vm, const ShaderEnt* pm, struct PipeEnt** pending) {
    *pending = NULL;
    for (int i = 0; i < PIPE_MRU_N; i++) {
        struct PipeEnt* e = D.pipe_mru[i];
        if (!e) break;
        if (e->key.ps == k->ps && e->key.vs == k->vs && !memcmp(&e->key, k, PIPE_KEY_BYTES)) {
            if (__builtin_expect(g_gpu_prof == GPU_PROF_ALL, 0)) g_last_pipe_stats = e->stats;
            for (int j = i; j; j--) D.pipe_mru[j] = D.pipe_mru[j - 1];
            D.pipe_mru[0] = e;
            D.pipe_mru_hits++;
            return e->p;
        }
    }
    if ((u32)(D.npipes + 1) * 2 > D.pcap && !pipe_grow()) return VK_NULL_HANDLE;
    u32 h = key_hash(k);
    struct PipeEnt* slot = pipe_slot(k, h);
    if (slot->used) {
        if (!slot->job) return pipe_ready(slot);
        *pending = slot;
        return VK_NULL_HANDLE;
    }
    slot->key = *k; slot->h = h; slot->used = 1; slot->p = VK_NULL_HANDLE; slot->job = NULL;
    slot->stats = (PipeStats){0};
    __atomic_fetch_add(&D.npipes, 1, __ATOMIC_RELEASE);
    if (prewarm_claim(slot, vm, pm)) {
        if (slot->p) return pipe_ready(slot);
        *pending = slot;
        return VK_NULL_HANDLE;
    }
    u64 probe_ns = 0;
    if (pipe_async()) {
        if (d1vk_cache_control()) {
            probe_ns = pipe_demand_create(slot, 1);
            if (slot->p) {
                D.pipe_cached++;
                return pipe_demand_finish(slot, vm, pm, probe_ns);
            }
        }
        struct PipeJob* j = calloc(1, sizeof *j);
        if (j) {
            j->key = *k;
            j->probe_ns = probe_ns;
            pthread_mutex_lock(&g_pj_m);
            if (g_pj_tail) g_pj_tail->next = j; else g_pj_head = j;
            g_pj_tail = j;
            pthread_cond_signal(&g_pj_c);
            pthread_mutex_unlock(&g_pj_m);
            slot->job = j;
            D.pipe_async++;
            draw_count(&D.pipe_builds_by_pass[pipe_pass(&k->state)], 1);
            *pending = slot;
            return VK_NULL_HANDLE;
        }
    }
    return pipe_demand_finish(slot, vm, pm, probe_ns + pipe_demand_create(slot, 0));
}

// ------------------------------------------------------------------------------------------
int d1_draw_promote_1d(void) {
    static int env = -1;
    if (env < 0) {
        env = getenv("D1_NO_PROMOTE_1D") == NULL;
        if (!env) d1_log("[draw] D1_NO_PROMOTE_1D: 1D textures stay 1D (old way)");
    }
    return env;
}
int d1_draw_crop_uv(void) { return D.crop_uv_on; }

// samplers and textures
static void smp_mru_insert(const u32 s[4], int cmp, VkSampler smp) {
    if (!smp || !draw_cache_on()) return;
    for (int i = SMP_MRU_N - 1; i > 0; i--) D.smp_mru[i] = D.smp_mru[i - 1];
    memcpy(D.smp_mru[0].raw, s, 4 * sizeof(u32));
    D.smp_mru[0].is_cmp = cmp;
    D.smp_mru[0].s = smp;
}

static VkSampler get_sampler(const u32 s[4], int is_cmp) {
    int cmp = is_cmp != 0;
    if (draw_cache_on()) {
        for (int i = 0; i < SMP_MRU_N; i++) {
            VkSampler hit = D.smp_mru[i].s;
            if (hit && D.smp_mru[i].is_cmp == cmp &&
                D.smp_mru[i].raw[0] == s[0] && D.smp_mru[i].raw[1] == s[1] &&
                D.smp_mru[i].raw[2] == s[2] && D.smp_mru[i].raw[3] == s[3]) {
                if (i > 0) {
                    SmpMruEnt e = D.smp_mru[i];
                    for (int j = i; j > 0; j--) D.smp_mru[j] = D.smp_mru[j - 1];
                    D.smp_mru[0] = e;
                }
                D.smp_mru_hits++;
                return hit;
            }
        }
    }
    static const VkSamplerAddressMode AM[8] = {VK_SAMPLER_ADDRESS_MODE_REPEAT, VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT,
                                               VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE,
                                               VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                               VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER};
    static const VkBorderColor BC[4] = {VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK, VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK,
                                        VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE, VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK};
    u32 cmp_op = (s[0] >> 12) & 7u;  // SQ_IMG_SAMP_WORD0::DEPTH_COMPARE_FUNC (exact VkCompareOp 0..7)
    u32 key[4] = {(s[0] & 0xfffu) | (cmp ? (0x8000u | (cmp_op << 12)) : 0u),
                  s[1] & 0xffffffu, s[2] & 0x0cf03fffu, s[3] & 0xc0000000u};
    for (int i = 0; i < D.nsmp; i++)
        if (!memcmp(D.smp[i].key, key, sizeof key)) {
            smp_mru_insert(s, cmp, D.smp[i].s);
            return D.smp[i].s;
        }
    if (D.nsmp >= MAX_SAMPLERS) return D.smp[0].s;
    u32 mag = (s[2] >> 20) & 3, min = (s[2] >> 22) & 3, mip = (s[2] >> 26) & 3;
    u32 aniso_bits = (s[0] >> 9) & 7;
    float max_aniso = (float)(1u << (aniso_bits > 4 ? 4 : aniso_bits));
    int use_aniso = D.aniso_ok && (mag >= 2 || min >= 2) && max_aniso > 1.0f;
    if (use_aniso && max_aniso > D.max_aniso) max_aniso = D.max_aniso;
    s32 bias_raw = (s32)(s[2] & 0x3fff);
    if (bias_raw & 0x2000) bias_raw |= ~0x3fff;
    float lod_bias = (float)bias_raw / 256.0f;
    if (D.max_lod_bias > 0.0f) {
        if (lod_bias > D.max_lod_bias) lod_bias = D.max_lod_bias;
        if (lod_bias < -D.max_lod_bias) lod_bias = -D.max_lod_bias;
    } else {
        lod_bias = 0.0f;
    }
    float min_lod = (float)(s[1] & 0xfff) / 256.0f;
    float max_lod = (float)((s[1] >> 12) & 0xfff) / 256.0f;
    if (mip == 0) {  // SQ_TEX_MIP_FILTER_NONE
        min_lod = 0.0f;
        max_lod = 0.25f;
    } else if (max_lod < min_lod) {
        max_lod = min_lod;
    }
    VkSamplerCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
                              .magFilter = mag & 1 ? VK_FILTER_LINEAR : VK_FILTER_NEAREST,
                              .minFilter = min & 1 ? VK_FILTER_LINEAR : VK_FILTER_NEAREST,
                              .mipmapMode = mip == 2 ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST,
                              .addressModeU = AM[s[0] & 7], .addressModeV = AM[(s[0] >> 3) & 7], .addressModeW = AM[(s[0] >> 6) & 7],
                              .mipLodBias = lod_bias,
                              .anisotropyEnable = use_aniso ? VK_TRUE : VK_FALSE,
                              .maxAnisotropy = use_aniso ? max_aniso : 1.0f,
                              .compareEnable = cmp ? VK_TRUE : VK_FALSE,
                              .compareOp = (VkCompareOp)cmp_op,
                              .minLod = min_lod, .maxLod = max_lod,
                              .borderColor = BC[(s[3] >> 30) & 3]};
    VkSampler smp = VK_NULL_HANDLE;
    vkCreateSampler(D.dev, &ci, NULL, &smp);
    memcpy(D.smp[D.nsmp].key, key, sizeof key);
    D.smp[D.nsmp].s = smp;
    D.nsmp++;
    smp_mru_insert(s, cmp, smp);
    return smp;
}

// the view to bind for a texture: a render target at that address, else a placeholder
// A layered target read as a 3D texture: copy its layers into a 3D image when they changed.
static VkImageView target_volume_view(Target* tg, u32 depth) {
    if (depth > tg->layers) depth = tg->layers;
    if (tg->vol_img && tg->vol_depth != depth) retire_image(&tg->vol_img, &tg->vol_mem, &tg->vol_view);
    if (!tg->vol_img) {
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_3D, tg->fmt, {tg->w, tg->h, depth}, 1, 1,
                                VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE};
        if (vkCreateImage(D.dev, &ii, NULL, &tg->vol_img)) { tg->vol_img = VK_NULL_HANDLE; return VK_NULL_HANDLE; }
        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(D.dev, tg->vol_img, &mr);
        if (img_mem_alloc(&mr, &tg->vol_mem)) { vkDestroyImage(D.dev, tg->vol_img, NULL); tg->vol_img = VK_NULL_HANDLE; return VK_NULL_HANDLE; }
        if (vkBindImageMemory(D.dev, tg->vol_img, tg->vol_mem.mem, tg->vol_mem.off)) {
            vkDestroyImage(D.dev, tg->vol_img, NULL); tg->vol_img = VK_NULL_HANDLE; img_mem_free(&tg->vol_mem); return VK_NULL_HANDLE;
        }
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, tg->vol_img, VK_IMAGE_VIEW_TYPE_3D, tg->fmt, {0},
                                    {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        vkCreateImageView(D.dev, &vi, NULL, &tg->vol_view);
        tg->vol_fresh = 1;
        tg->vol_state = (ImgState){0};
        tg->vol_gen = ~0ull;
        tg->vol_depth = depth;
    }
    if (tg->vol_gen != tg->gen) {
        end_rendering();
        BarList bl = {0};
        img_use(&bl, tg->img, &tg->state, VK_IMAGE_ASPECT_COLOR_BIT, IMG_COPY_SRC);
        img_use(&bl, tg->vol_img, &tg->vol_state, VK_IMAGE_ASPECT_COLOR_BIT, IMG_COPY_DST);
        bar_flush(&bl);
        tg->fresh = 0; tg->vol_fresh = 0;
        tg->rec_batch = D.flushes + 1;
        // 2D array layers -> 3D depth slices (allowed since Vulkan 1.1)
        VkImageCopy rg = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, depth}, {0, 0, 0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0},
                          {tg->w, tg->h, depth}};
        vkCmdCopyImage(D.cb, tg->img, tg->state.layout, tg->vol_img, tg->vol_state.layout, 1, &rg);
        // ensure_pass() coalesces the IMG_XFER_DST -> IMG_SAMPLE_GFX transition.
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
    if (tg->row_img && (tg->row_w != w || tg->row_fmt != f || tg->row_arr != arr))
        retire_image(&tg->row_img, &tg->row_mem, &tg->row_view);
    if (!tg->row_img) {
        int p2d = d1_draw_promote_1d();
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0,
                                p2d ? VK_IMAGE_TYPE_2D : VK_IMAGE_TYPE_1D, f, {w, 1, 1}, 1, 1,
                                VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE};
        if (vkCreateImage(D.dev, &ii, NULL, &tg->row_img)) { tg->row_img = VK_NULL_HANDLE; return VK_NULL_HANDLE; }
        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(D.dev, tg->row_img, &mr);
        if (img_mem_alloc(&mr, &tg->row_mem)) { vkDestroyImage(D.dev, tg->row_img, NULL); tg->row_img = VK_NULL_HANDLE; return VK_NULL_HANDLE; }
        if (vkBindImageMemory(D.dev, tg->row_img, tg->row_mem.mem, tg->row_mem.off)) {
            vkDestroyImage(D.dev, tg->row_img, NULL); tg->row_img = VK_NULL_HANDLE; img_mem_free(&tg->row_mem); return VK_NULL_HANDLE;
        }
        VkImageViewType rvt = p2d ? (arr ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D)
                                  : (arr ? VK_IMAGE_VIEW_TYPE_1D_ARRAY : VK_IMAGE_VIEW_TYPE_1D);
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, tg->row_img, rvt, f, {0},
                                    {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        if (vkCreateImageView(D.dev, &vi, NULL, &tg->row_view)) {
            vkDestroyImage(D.dev, tg->row_img, NULL); img_mem_free(&tg->row_mem); tg->row_img = VK_NULL_HANDLE; return VK_NULL_HANDLE;
        }
        tg->row_fresh = 1;
        tg->row_state = (ImgState){0};
        tg->row_gen = ~0ull;
        tg->row_w = w; tg->row_fmt = f; tg->row_arr = arr;
    }
    if (tg->row_gen != tg->gen) {
        end_rendering();
        BarList bl = {0};
        img_use(&bl, tg->img, &tg->state, VK_IMAGE_ASPECT_COLOR_BIT, IMG_COPY_SRC);
        img_use(&bl, tg->row_img, &tg->row_state, VK_IMAGE_ASPECT_COLOR_BIT, IMG_COPY_DST);
        bar_flush(&bl);
        tg->fresh = 0; tg->row_fresh = 0;
        tg->rec_batch = D.flushes + 1;
        VkImageCopy rg = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {w, 1, 1}};
        vkCmdCopyImage(D.cb, tg->img, tg->state.layout, tg->row_img, tg->row_state.layout, 1, &rg);
        // ensure_pass() coalesces the IMG_XFER_DST -> IMG_SAMPLE_GFX transition.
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
    draw_lock();
    g_holding = 1;
    int nw_wb = __atomic_load_n(&g_nwb_watch, __ATOMIC_ACQUIRE);
    for (int i = 0; i < nw_wb; i++) {
        if (g_wb_watch[i].vram_dirty && g_wb_watch[i].vram_only) {
            begin_batch();
            wb_watch_demote_one(i);
        }
    }
    flush_locked();
    g_holding = 0;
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
    draw_unlock();
    if (!job) return;
    pthread_t th;
    if (pthread_create(&th, NULL, save_thread, job)) save_thread(job);
    else pthread_detach(th);
}

// ------------------------------------------------------------------------------------------
// textures: read from game memory, untiled on the CPU, uploaded once and kept while the
// memory behind them stays the same.
//
// Layout (checked against textures from frame captures and PS4 Liverpool GCN rules): tiling
// index 13 stores elements (pixels, or 4x4 blocks for BC formats) in 8x8 tiles, Morton order
// inside a tile, tiles in rows. Index 14 (2D_THIN1) adds Liverpool 8-pipe / 8-or-16-bank macro
// tiling with per-slice bank rotation and 1D micro-tile fallback on small mip levels (see
// gcn_tile.h). Mipmapped textures are padded to powers of two, each level to whole tiles;
// levels follow each other, and a level holds all array slices (slice count padded to a power
// of two, so a cube's 6 faces take 8 slots). Index 8 is plain rows (linear).
#define TEX_HASH 16384
#define MAX_TEX 8192
typedef struct Tex {
    u32 key[7];  // storage and view fields of T# (excluding swizzle bits 0..11 of t[3]) plus resolved resource type
    VkImage img;
    ImgMem mem;
    VkImageView view;
    u32 def_swizzle;
    struct { u32 swizzle; VkImageView view; } sw_views[4];
    u8 n_sw_views;
    VkFormat vk_fmt;
    VkImageViewType view_type;
    u16 view_levels, view_layers;
    ImgState state;
    u64 addr, size;             // full T# layout [addr, addr + L.total)
    u64 view_addr, view_size;   // exact subresource span read by tex_upload_ (used for g_tex_span, ww_arm_tex, dma_dst_overlap)
    u64 sum, sum_hi, checked, used, bytes;
    u64 checked_frame, stream_until;  // adaptive per-frame re-check for CPU-streamed textures (e.g. CRI video YUV)
    u64 defer_batch, defer_ts_read;   // batch/ring state when staging overflow deferred this texture
    u64 wr_tl;  // last non-DMA GPU writer (submission number without a timeline)
    int next, live;
    int dirty;       // known write: sampled hash (>512 KiB) cannot prove that this image is current
    u8 watched;      // 1 if guarded by Linux mprotect+SIGSEGV write-watch
    u8 false_faults; // consecutive WW faults with identical 128-bit full hash (stop re-arming at >= 2)
    u8 dirty_src;    // 0=none, 1=gpu_wr, 2=host/dma, 3=ww_fault
    u8 icon;         // a pad button's picture (d1prompts.c), plus 1
} Tex;
static Tex g_tex[MAX_TEX];
static struct { u64 a, b; } g_tex_span[MAX_TEX];
static u64 g_tex_lo = ~0ull, g_tex_hi;
// Each 1 MiB band indexes candidate texture slots. Bands alias modulo the table
// size, so always check exact spans. One contiguous span per slot makes removal
// unambiguous even for images covering a full turn of the table.
#define TEX_BANDS 1024
#define TEX_BAND_SHIFT 20
static u64 g_tex_bands[TEX_BANDS][(MAX_TEX + 63) / 64];
static int g_tex_head[TEX_HASH], g_tex_free = -1, g_ntex, g_tex_inited;
static u8 g_morton[64];

static void tex_span_index(int idx, u64 a, u64 b, int add) {
    if (b <= a) return;
    u64 bit = 1ull << (idx & 63);
    u64 first = a >> TEX_BAND_SHIFT, last = (b - 1) >> TEX_BAND_SHIFT;
    for (u64 band = first; band <= last && band < first + TEX_BANDS; band++) {
        u64* word = &g_tex_bands[band % TEX_BANDS][idx >> 6];
        if (add) *word |= bit;
        else *word &= ~bit;
    }
}

static void tex_span_note(int idx, u64 a, u64 size) {
    u64 b = a + size;
    g_tex_span[idx].a = a;
    g_tex_span[idx].b = b;
    if (a < g_tex_lo) g_tex_lo = a;
    if (b > g_tex_hi) g_tex_hi = b;
    tex_span_index(idx, a, b, 1);
}

static void tex_init(void) {
    if (g_tex_inited) return;
    g_tex_inited = 1;
    for (int i = 0; i < TEX_HASH; i++) g_tex_head[i] = -1;
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
            g_morton[y * 8 + x] = (u8)((x & 1) | (y & 1) << 1 | (x & 2) << 1 | (y & 2) << 2 | (x & 4) << 2 | (y & 4) << 3);
}
// Match exactly the fields read by tex_layout, tex_upload_ and the source
// address calculation. Filtering hints and min LOD can vary between draws
// without changing the uploaded pixels. The binding cache still sees the
// complete descriptor, including all shader and sampler inputs.
static inline void tex_image_key(u32 key[7], const u32 t[8], u32 type) {
    key[0] = t[0];
    key[1] = t[1] & (0xffu | (0x3ffu << 20));  // high address, data and number formats
    key[2] = t[2] & ((type == 8 || type == 12) ? 0x3fffu : 0xfffffffu);
    key[3] = t[3] & 0x3fff000u;                // mip range, tiling and padding (swizzle bits 0..11 live in Tex.sw_views)
    key[4] = t[4] & ((0x3fffu << 13) | (type == 10 ? 0x1fffu : 0));
    key[5] = (type == 12 || type == 13) ? t[5] & 0x3ffffffu : 0;
    key[6] = type;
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
    u32 first_level, first_slice;  // guest indices of view mip/layer zero
    u32 vol, depth, dep[16];  // 3D textures: depth, and per level
    u64 off[16], lsize[16];  // per level: offset, bytes per slice slot (3D thick: per group of 4)
    u32 pe[16];              // per level: pitch in elements
    u32 he[16];              // padded element height for display/depth tiling
    u8 ltile[16];            // per level: effective tile mode (mode 14 small mips fall back to 13)
    u64 total;
} TexLayout;

static int tex_layout(const u32 t[8], u32 type, TexLayout* L) {
    memset(L, 0, sizeof *L);
    u32 dfmt = (t[1] >> 20) & 0x3f, nfmt = (t[1] >> 26) & 0xf;
    L->fmt = tex_format(dfmt, nfmt, &L->bpe, &L->blk);
    if (!L->fmt) return -1;
    L->tile = (t[3] >> 20) & 0x1f;
    L->vol = type == 10;
    int extra = !L->vol && (L->tile <= 5 || L->tile == 9 || L->tile == 10);
    if (!extra && L->tile != 13 && L->tile != 14 && L->tile != 8 && !(L->vol && L->tile == 19)) return -2;
    GcnMacroTile mt = {0};
    if (L->tile == 14 && !gcn_tile14_params(L->bpe, &mt)) return -2;
    L->w = (t[2] & 0x3fff) + 1;
    L->h = ((t[2] >> 14) & 0x3fff) + 1;
    L->one_d = type == 8 || type == 12;
    if (L->one_d) L->h = 1;
    L->levels = ((t[3] >> 16) & 0xf) + 1;
    u32 pitch = ((t[4] >> 13) & 0x3fff) + 1;
    L->cube = type == 11;
    L->slices = type == 11 ? 6 : (type == 13 || type == 12) ? ((t[5] >> 13) & 0x1fff) + 1 : 1;
    if (type == 11 && L->slices < 6) L->slices = 6;
    if (L->slices > 2048) return -3;
    L->first_level = (t[3] >> 12) & 0xf;
    if (L->first_level >= L->levels) L->first_level = 0;
    L->first_slice = (type == 13 || type == 12) ? t[5] & 0x1fff : 0;
    if (L->first_slice >= L->slices) L->first_slice = 0;
    if (L->tile == 8 && (L->levels > 1 || L->slices > 1)) return -2;
    if (L->one_d && L->blk > 1) return -1;
    int pow2 = ((t[3] >> 25) & 1) != 0;
    if (L->vol) {
        // 3D: slices of a thin layout one after another (mode 13 or 14), or (tile 19, 1D thick) 8x8x4 micro tiles
        L->depth = (t[4] & 0x1fff) + 1;
        if (L->tile == 8 || L->depth > 2048) return -2;
        if (L->blk > 1 && (L->tile == 19 || !D.bc3d_ok)) return -2;
        if (L->tile == 19 && L->levels > 1) return -2;
        u32 base_w = pitch > L->w ? pitch : L->w;
        int mip3 = L->levels > 1;
        u32 bw = mip3 ? pow2up(base_w) : base_w;
        u32 bh = mip3 ? pow2up(L->h) : L->h, bd = mip3 ? pow2up(L->depth) : L->depth;
        u64 off3 = 0;
        for (u32 l = 0; l < L->levels; l++) {
            u32 ew, eh, ed;
            if (L->tile == 14) {
                u32 lw = (base_w >> l) ? (base_w >> l) : 1;
                u32 lh = (L->h >> l) ? (L->h >> l) : 1;
                ed = (L->depth >> l) ? (L->depth >> l) : 1;
                ew = (lw + L->blk - 1) / L->blk;
                eh = (lh + L->blk - 1) / L->blk;
                if (pow2 || mip3) { ew = pow2up(ew); eh = pow2up(eh); ed = pow2up(ed); }
                int macro = gcn_tile14_is_macro_mip(l, ew, eh, &mt);
                gcn_tile14_slice_align(ew, eh, L->bpe, macro, &mt, &ew, &eh);
                L->ltile[l] = macro ? 14 : 13;
            } else {
                u32 lw = bw >> l ? bw >> l : 1;
                u32 lh = bh >> l ? bh >> l : 1;
                ed = bd >> l ? bd >> l : 1;
                ew = (lw + L->blk - 1) / L->blk;
                eh = (lh + L->blk - 1) / L->blk;
                ew = (ew + 7) & ~7u; eh = (eh + 7) & ~7u;
                if (L->tile == 19) ed = (ed + 3) & ~3u;
                L->ltile[l] = (u8)L->tile;
            }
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
    int p2 = mip || ((extra || L->tile == 14) && pow2);
    L->slots = p2 && L->slices > 1 ? pow2up(L->slices) : L->slices;
    u32 base_w = pitch > L->w ? pitch : L->w;
    u32 bw = mip ? pow2up(base_w) : base_w;
    u32 bh = mip ? pow2up(L->h) : L->h;
    u64 off = 0;
    for (u32 l = 0; l < L->levels; l++) {
        u32 ew, eh;
        if (L->tile == 14 || extra) {
            u32 lw = base_w >> l, lh = L->h >> l;
            if (!lw) lw = 1;
            if (!lh) lh = 1;
            ew = (lw + L->blk - 1) / L->blk;
            eh = (lh + L->blk - 1) / L->blk;
            if (p2) { ew = pow2up(ew); eh = pow2up(eh); }
            if (extra) {
                GcnLevel lv;
                if (gcn_tile_level(L->tile, L->bpe, ew, eh, l, &lv)) return -2;
                ew = lv.pitch;
                L->he[l] = eh = lv.height;
                L->ltile[l] = lv.micro ? (L->tile <= 5 ? 5 : 9) : L->tile;
            } else {
                int macro = gcn_tile14_is_macro_mip(l, ew, eh, &mt);
                gcn_tile14_slice_align(ew, eh, L->bpe, macro, &mt, &ew, &eh);
                L->ltile[l] = macro ? 14 : 13;
            }
        } else {
            u32 lw = bw >> l, lh = bh >> l;
            if (!lw) lw = 1;
            if (!lh) lh = 1;
            ew = (lw + L->blk - 1) / L->blk;
            eh = (lh + L->blk - 1) / L->blk;
            if (L->tile == 13) { ew = (ew + 7) & ~7u; eh = (eh + 7) & ~7u; }
            L->ltile[l] = (u8)L->tile;
        }
        L->pe[l] = ew;
        L->lsize[l] = (u64)ew * eh * L->bpe;
        L->off[l] = off;
        off += L->lsize[l] * L->slots;
    }
    L->total = off;
    return 0;
}

// untile one slice of one level into tightly packed rows (w x h elements)
static void tex_untile(u8* dst, const u8* src, u32 w, u32 h, u32 pe, u32 bpe, u32 tile, u32 slice, int snapshot) {
    if (tile == 8) {
        if (w == pe) {
            memcpy(dst, src, (u64)w * h * bpe);
            return;
        }
        for (u32 y = 0; y < h; y++) memcpy(dst + (u64)y * w * bpe, src + (u64)y * pe * bpe, (u64)w * bpe);
        return;
    }
    D1TileSlice level = {dst, src, g_morton, w, pe, bpe, tile, slice, snapshot};
#ifdef __linux__
    static D1DetilePool pool = D1_DETILE_POOL_INIT;
    u64 helped = d1_detile_slice(&pool, &level, h);
    if (helped) draw_count(&D.tex_worker_bytes, helped);
    if (snapshot) {
        draw_count(&D.tex_snapshot_bytes, (u64)w * h * bpe);
        if (helped) draw_count(&D.tex_snapshot_helped, helped);
    }
#else
    d1_detile_rows(&level, 0, h);
#endif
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

// cheap check of whether the memory changed: full 4-way unrolled 128-bit hash up to 512 KiB
// (breaks serial imul dependency on Kaby Lake for ~4x throughput), or 32 strided words above.
static u64 tex_sum128(const u8* p, u64 n, u64* hi_out) {
    u64 h = n * 0x9E3779B97F4A7C15ull, v;
    if (n <= (512u << 10)) {  // small ones (UI, font atlases that gain glyphs as text appears): all of it
        u64 h0 = h, h1 = ~h, h2 = h ^ 0xbf58476d1ce4e5b9ull, h3 = h * 0xc4ceb9fe1a85ec53ull;
        u64 n8 = n >> 3, i = 0;
        for (; i + 4 <= n8; i += 4) {
            u64 w0, w1, w2, w3;
            const u8* q = p + (i << 3);
            memcpy(&w0, q, 8);
            memcpy(&w1, q + 8, 8);
            memcpy(&w2, q + 16, 8);
            memcpy(&w3, q + 24, 8);
            h0 = (h0 ^ w0) * 0xff51afd7ed558ccdull;
            h1 = (h1 ^ w1) * 0xc4ceb9fe1a85ec53ull;
            h2 = (h2 ^ w2) * 0x9E3779B97F4A7C15ull;
            h3 = (h3 ^ w3) * 0xbf58476d1ce4e5b9ull;
        }
        u64 a = (h0 ^ (h1 >> 29) ^ (h1 << 35)) * 0xff51afd7ed558ccdull;
        u64 b = (h2 ^ (h3 >> 31) ^ (h3 << 33)) * 0xc4ceb9fe1a85ec53ull;
        for (; i < n8; i++) {
            memcpy(&v, p + (i << 3), 8);
            a = (a ^ v) * 0xff51afd7ed558ccdull;
            b = (b ^ v) * 0xc4ceb9fe1a85ec53ull;
        }
        if (n & 7u) {
            u64 tail = 0;
            memcpy(&tail, p + (n8 << 3), n & 7u);
            a = (a ^ tail) * 0xff51afd7ed558ccdull;
            b = (b ^ tail) * 0xc4ceb9fe1a85ec53ull;
        }
        u64 hi = b * 0x9E3779B97F4A7C15ull;
        if (hi_out) *hi_out = hi ^ (hi >> 31);
        return a ^ hi;
    }
    if (hi_out) *hi_out = 0;
    for (int i = 0; i < 32; i++) {
        u64 o = (n - 8) * (u64)i / 31;
        memcpy(&v, p + o, 8);
        h = (h ^ v) * 0xff51afd7ed558ccdull;
        h ^= h >> 29;
    }
    return h;
}
__attribute__((unused)) static u64 tex_sum(const u8* p, u64 n) { return tex_sum128(p, n, NULL); }

static inline void tex_view_span(u64 addr, const TexLayout* L, u64* va, u64* vs) {
    u64 first = L->off[L->first_level];
    u64 len = L->total > first ? L->total - first : 0;
    if (!L->vol && L->levels - L->first_level == 1 && L->first_slice > 0) {
        u64 s0 = L->lsize[L->first_level] * L->first_slice;
        u64 slen = L->lsize[L->first_level] * (L->slices - L->first_slice);
        if (s0 + slen <= len) { first += s0; len = slen; }
    }
    *va = addr + first;
    *vs = len ? len : L->total;
}

static void tex_free(Tex* x) {
    if (x->watched) {
        u64 wa = x->view_size ? x->view_addr : x->addr;
        u64 ws = x->view_size ? x->view_size : x->size;
        ww_unwatch_tex(wa, ws);
        x->watched = 0;
    }
    if (x >= g_tex && x < g_tex + MAX_TEX) {
        int idx = (int)(x - g_tex);
        tex_span_index(idx, g_tex_span[idx].a, g_tex_span[idx].b, 0);
        g_tex_span[idx].b = 0;
    }
    for (u8 i = 0; i < x->n_sw_views; i++) {
        VkImage null_img = VK_NULL_HANDLE;
        ImgMem null_mem = {0};
        retire_image(&null_img, &null_mem, &x->sw_views[i].view);
    }
    x->n_sw_views = 0;
    retire_image(&x->img, &x->mem, &x->view);
    D.tex_bytes -= x->bytes;
    x->bytes = 0;
    D.tex_gen++;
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
    D.tex_gen++;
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
static inline int tex_overlap_hit(int i, const Tex* fresh, int gpu) {
    Tex* o = &g_tex[i];
    if (!fresh) {
        o->checked = 0;
        o->dirty = 1;
        o->dirty_src = gpu ? 1 : 2;
        if (gpu) o->wr_tl = (D.tl ? D.tl_val : D.flushes) + 1;
        return 1;
    }
    if (o != fresh) {
        int same_base = o->addr == fresh->addr && o->key[0] == fresh->key[0] &&
                        o->key[1] == fresh->key[1] && o->key[2] == fresh->key[2] &&
                        (o->key[3] & 0x3f00000u) == (fresh->key[3] & 0x3f00000u);
        u64 grace = same_base ? 15000000000ull
                  : (D.tex_budget > 0 && D.tex_bytes < D.tex_budget / 2 ? 5000000000ull : 1000000000ull);
        if (D.now - o->used > grace) {
            tex_remove(i);
            D.tex_stale++;
        }
    }
    return 0;
}

// Union candidates in slot order. Removal only clears the current bit, so
// streaming can retire matching images while walking the index under the draw lock.
static inline void tex_overlaps(u64 a, u64 end, const Tex* fresh, int gpu) {
    if (end <= a || a >= g_tex_hi || end <= g_tex_lo) return;
    u64 first = a >> TEX_BAND_SHIFT, last = (end - 1) >> TEX_BAND_SHIFT;
    int dirtied = 0;
    if (last - first >= 16) {
        // Wide ranges are cheaper to scan once than to combine many masks.
        for (int i = 0; i < g_ntex; i++)
            if (a < g_tex_span[i].b && g_tex_span[i].a < end)
                dirtied |= tex_overlap_hit(i, fresh, gpu);
    } else {
        for (int base = 0; base < g_ntex; base += 64) {
            u64 mask = g_tex_bands[first % TEX_BANDS][base >> 6];
            for (u64 band = first + 1; band <= last; band++)
                mask |= g_tex_bands[band % TEX_BANDS][base >> 6];
            while (mask) {
                int i = base + __builtin_ctzll(mask);
                mask &= mask - 1;
                if (a < g_tex_span[i].b && g_tex_span[i].a < end)
                    dirtied |= tex_overlap_hit(i, fresh, gpu);
            }
        }
    }
    if (dirtied) D.tex_gen++;
}

// New images can reuse streamed memory. Keep views that are still in use.
static void tex_drop_overlapping(const Tex* x) {
    u64 va = x->view_size ? x->view_addr : x->addr;
    u64 vs = x->view_size ? x->view_size : x->size;
    tex_overlaps(va, va + vs, x, 0);
}

static void note_unsupported(u32 dfmt, u32 nfmt, u32 tile, u32 type) {
    char b[32];
    snprintf(b, sizeof b, "%u/%u/t%u/%u", dfmt, nfmt, tile, type);
    if (!strstr(D.tex_unsupported, b) && strlen(D.tex_unsupported) + strlen(b) + 2 < sizeof D.tex_unsupported) {
        if (D.tex_unsupported[0]) strcat(D.tex_unsupported, " ");
        strcat(D.tex_unsupported, b);
    }
}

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

// Reclaim completed copies on pressure instead of waiting for slot reuse.
// A burst larger than the free ring can continue in the current batch. Bound
// overflow across all slots to one ring and only charge bytes after a copy.
static TexStage* stage_space(u64 need, u64* offset) {
    u64 pos = D.ts_write % TEX_STAGE;
    u64 pad = pos + need > TEX_STAGE ? TEX_STAGE - pos : 0;
    if (D.ts_write - D.ts_read + pad + need > TEX_STAGE && D.tl) {
        u64 done = dma_done_tl();
        for (int i = 0; i < NSLOT; i++) {
            Slot* sl = &D.slot[i];
            if (sl->pending && sl->tl && sl->tl <= done) stage_retire(sl);
        }
    }
    if (D.ts_write - D.ts_read + pad + need <= TEX_STAGE) {
        *offset = pad ? 0 : pos;
        return &D.stage;
    }
    Slot* sl = &D.slot[D.cur];
    TexStage* page = sl->spill;
    while (page && page->capacity - page->used < need) page = page->next;
    if (!page) {
        // Reuse an idle pooled spill page (best fit) before asking Vulkan for new memory.
        TexStage **best_pp = NULL, **pp = &D.spill_free;
        for (; *pp; pp = &(*pp)->next) {
            if ((*pp)->capacity >= need && (!best_pp || (*pp)->capacity < (*best_pp)->capacity))
                best_pp = pp;
        }
        if (best_pp) {
            page = *best_pp;
            *best_pp = page->next;
            D.spill_pool_bytes -= page->capacity;
            page->used = 0;
            page->next = sl->spill;
            sl->spill = page;
            D.spill_capacity += page->capacity;
        }
    }
    if (!page) {
        u64 room = TEX_STAGE - D.spill_capacity;
        if (room < need) return NULL;
        u64 bytes = need > TEX_STAGE / NSLOT ? need : TEX_STAGE / NSLOT;
        if (bytes > room) bytes = room;
        // Evict idle pooled pages if needed so total spill memory stays bounded by TEX_STAGE.
        while (D.spill_free && D.spill_capacity + D.spill_pool_bytes + bytes > TEX_STAGE) {
            TexStage* old = D.spill_free;
            D.spill_free = old->next;
            D.spill_pool_bytes -= old->capacity;
            stage_destroy_page(old);
        }
        page = malloc(sizeof *page);
        if (!page || !stage_create(page, bytes)) {
            free(page);
            return NULL;
        }
        D.spill_capacity += page->capacity;
        page->next = sl->spill;
        sl->spill = page;
    }
    *offset = page->used;
    return page;
}
// Each sampled texture owns just one view, keyed by its image descriptor.
// Retain guest mip offsets, layer indices and tile rotation for detiling,
// but allocate and transfer only subresources reachable through that view.
static u32 mip_dim(u32 size, u32 level) {
    return (size >> level) ? size >> level : 1;
}
static u64 tex_regions(const TexLayout* L, VkBufferImageCopy rg[16]) {
    u64 need = 0;
    for (u32 l = L->first_level; l < L->levels; l++) {
        u32 i = l - L->first_level;
        u32 w = mip_dim(L->w, l), h = mip_dim(L->h, l);
        u32 depth = L->vol ? L->dep[l] : 1, layers = L->slices - L->first_slice;
        rg[i] = (VkBufferImageCopy){need, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, i, 0, layers},
                                    {0, 0, 0}, {w, h, depth}};
        u64 bytes = (u64)((w + L->blk - 1) / L->blk) * ((h + L->blk - 1) / L->blk) * L->bpe * depth * layers;
        need += (bytes + 15) & ~15ull;
    }
    return need;
}
// Align the first tiled mip for full cache-line stores only if the current
// reservation can grow in place. Never force a wrap, spill or retry for it.
static u64 stage_prefix(const TexStage* stage, u64 offset, u64 need, const TexLayout* L) {
    u64 pad = (-offset) & 63;
    if (!pad || (L->tile != 13 && L->tile != 14) || offset + pad + need > stage->capacity) return 0;
    // A wrapped reservation starts at zero, so a nonzero pad cannot wrap.
    if (stage == &D.stage && D.ts_write - D.ts_read + pad + need > TEX_STAGE) return 0;
    u32 ew = (mip_dim(L->w, L->first_level) + L->blk - 1) / L->blk;
    u32 eh = (mip_dim(L->h, L->first_level) + L->blk - 1) / L->blk;
    return gcn_thin_streamable(stage->map + offset + pad, ew, eh, L->bpe) ? pad : 0;
}
static void stage_commit(TexStage* stage, u64 offset, u64 used) {
    if (stage == &D.stage) {
        u64 pos = D.ts_write % TEX_STAGE;
        D.ts_write += (offset < pos ? TEX_STAGE - pos : 0) + used;
    } else {
        stage->used += used;
        D.spill_bytes += used;
    }
}

// Closing a pass can join deferred draws. Charge that wait to pipelines
// only, even if the upload failed. Both counters belong to the draw thread.
static void account_upload(u64 elapsed, u64 waited) {
    draw_count(&D.upload_pipe_wait_ns, waited);
    draw_count(&D.tu_ns, elapsed > waited ? elapsed - waited : 0);
}

// upload (or re-upload) into x; returns 0 when x->view is ready to use
static int tex_upload_(Tex* x, const u32 t[8], u32 type, const TexLayout* L, const u8* src, int snapshot);
static int tex_upload(Tex* x, const u32 t[8], u32 type, const TexLayout* L, const u8* src, int snapshot) {
    u64 t0 = now_ns(), before = D.pipe_wait_ns;
    int r = tex_upload_(x, t, type, L, src, snapshot);
    account_upload(now_ns() - t0, D.pipe_wait_ns - before);
    return r;
}
static VkImageView tex_view_for_swizzle(Tex* x, u32 swizzle) {
    swizzle &= 0xfffu;
    if (__builtin_expect(swizzle == x->def_swizzle || !x->img || !x->vk_fmt, 1))
        return x->view;
    for (u8 i = 0; i < x->n_sw_views; i++) {
        if (x->sw_views[i].swizzle == swizzle) {
            D.tex_swizzle_hits++;
            return x->sw_views[i].view;
        }
    }
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, x->img, x->view_type, x->vk_fmt,
                                {tex_sel(swizzle), tex_sel(swizzle >> 3), tex_sel(swizzle >> 6), tex_sel(swizzle >> 9)},
                                {VK_IMAGE_ASPECT_COLOR_BIT, 0, x->view_levels, 0, x->view_layers}};
    VkImageView v = VK_NULL_HANDLE;
    if (vkCreateImageView(D.dev, &vi, NULL, &v) != VK_SUCCESS || !v) return x->view;
    if (x->n_sw_views < 4) {
        x->sw_views[x->n_sw_views].swizzle = swizzle;
        x->sw_views[x->n_sw_views].view = v;
        x->n_sw_views++;
    } else {
        VkImage null_img = VK_NULL_HANDLE;
        ImgMem null_mem = {0};
        retire_image(&null_img, &null_mem, &x->sw_views[0].view);
        x->sw_views[0].swizzle = swizzle;
        x->sw_views[0].view = v;
    }
    D.tex_swizzle_hits++;
    return v;
}

static int tex_upload_(Tex* x, const u32 t[8], u32 type, const TexLayout* L, const u8* src, int snapshot) {
    VkBufferImageCopy rg[16];
    u32 levels = L->levels - L->first_level, layers = L->slices - L->first_slice;
    u64 need = tex_regions(L, rg);
    if (need > TEX_STAGE_MAX_ONE) return -1;
    u64 start_off;
    TexStage* stage = stage_space(need, &start_off);
    if (!stage) { D.tex_deferred++; return -2; }
    int is_new = !x->img;
    if (is_new) {
        tex_evict(need);
        int p2d = d1_draw_promote_1d();
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, L->cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0,
                                L->vol ? VK_IMAGE_TYPE_3D : (L->one_d && !p2d) ? VK_IMAGE_TYPE_1D : VK_IMAGE_TYPE_2D,
                                L->fmt, rg[0].imageExtent, levels, layers, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE};
        if (vkCreateImage(D.dev, &ii, NULL, &x->img)) { x->img = VK_NULL_HANDLE; return -1; }
        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(D.dev, x->img, &mr);
        if (img_mem_alloc(&mr, &x->mem)) { vkDestroyImage(D.dev, x->img, NULL); x->img = VK_NULL_HANDLE; return -1; }
        if (vkBindImageMemory(D.dev, x->img, x->mem.mem, x->mem.off)) {
            vkDestroyImage(D.dev, x->img, NULL); x->img = VK_NULL_HANDLE; img_mem_free(&x->mem); return -1;
        }
        VkImageViewType vt = type == 10 ? VK_IMAGE_VIEW_TYPE_3D : type == 11 ? VK_IMAGE_VIEW_TYPE_CUBE : type == 13 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY
                           : type == 8 ? (p2d ? VK_IMAGE_VIEW_TYPE_2D : VK_IMAGE_VIEW_TYPE_1D)
                           : type == 12 ? (p2d ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_1D_ARRAY)
                           : VK_IMAGE_VIEW_TYPE_2D;
        u32 def_sw = t[3] & 0xfffu;
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, x->img, vt, L->fmt,
                                    {tex_sel(def_sw), tex_sel(def_sw >> 3), tex_sel(def_sw >> 6), tex_sel(def_sw >> 9)},
                                    {VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, layers}};
        if (vkCreateImageView(D.dev, &vi, NULL, &x->view)) { x->view = VK_NULL_HANDLE; tex_free(x); return -1; }
        x->def_swizzle = def_sw;
        x->vk_fmt = L->fmt;
        x->view_type = vt;
        x->view_levels = (u16)levels;
        x->view_layers = (u16)layers;
        x->n_sw_views = 0;
        x->bytes = mr.size;
        D.tex_bytes += mr.size;
        x->live = 1;
        x->state = (ImgState){0};
        if (x >= g_tex && x < g_tex + MAX_TEX) {
            u64 va = x->view_size ? x->view_addr : x->addr;
            u64 vs = x->view_size ? x->view_size : x->size;
            tex_span_note((int)(x - g_tex), va, vs);
        }
    }
    // Fill private staging space while pending pipelines are compiling.
    // Brand-new images upload into sl->tex_cb (submitted right before D.cb) so
    // they never break an active render pass or drain deferred pipeline draws.
    u64 prefix = stage_prefix(stage, start_off, need, L);
    for (u32 i = 0; i < levels; i++) {
        u32 l = L->first_level + i;
        u32 ew = (rg[i].imageExtent.width + L->blk - 1) / L->blk;
        u32 eh = (rg[i].imageExtent.height + L->blk - 1) / L->blk;
        rg[i].bufferOffset += start_off + prefix;
        u64 o = rg[i].bufferOffset;
        if (L->vol) {
            if (L->tile == 19) tex_untile_thick(stage->map + o, src + L->off[l], ew, eh, L->dep[l], L->pe[l], L->bpe);
            else
                for (u32 z = 0; z < L->dep[l]; z++)
                    tex_untile(stage->map + o + (u64)z * ew * eh * L->bpe, src + L->off[l] + L->lsize[l] * z, ew, eh, L->pe[l], L->bpe, L->ltile[l], z, snapshot);
            continue;
        }
        for (u32 s = L->first_slice; s < L->slices; s++) {
            const u8* base = src + L->off[l];
            static u8 small[64 * 64 * 4];
            int want_icon = i == 0 && s == L->first_slice && L->levels == 1 && !L->vol && L->bpe == 4 &&
                            ((t[1] >> 20) & 0x3f) == 10 && ew == eh && ew >= 24 && ew <= 64;
            u8* dst = want_icon ? small : stage->map + o;
            if (L->he[l]) {
                // Serialized by the draw lock. T# width is a 14-bit field plus one.
                static u32 scratch[4 * (1u << 14)];
                int micro = L->ltile[l] == 5 || L->ltile[l] == 9;
                GcnLevel lv = {L->pe[l], L->he[l], L->lsize[l], micro};
                if (micro) base += lv.bytes * s;
                gcn_untile(dst, base, lv.bytes * (micro ? 1 : L->slots),
                           ew, eh, &lv, L->tile, L->bpe, s, 0, scratch);
            } else {
                tex_untile(dst, base + L->lsize[l] * s, ew, eh, L->pe[l], L->bpe, L->ltile[l], s, snapshot);
            }
            if (want_icon) {
                x->icon = (u8)(d1_prompts_classify(small, (int)ew) + 1);
                memcpy(stage->map + o, small, (size_t)ew * eh * 4);
            }
            o += (u64)ew * eh * L->bpe;
        }
    }
    D.tex_upload_bytes += need;
    stage_commit(stage, start_off, prefix + need);
    Slot* sl = &D.slot[D.cur];
    if (is_new && D.recording && sl->tex_cb != VK_NULL_HANDLE) {
        if (!sl->tex_cb_open) {
            VkCommandBufferBeginInfo pbi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL,
                                            VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
            vkBeginCommandBuffer(sl->tex_cb, &pbi);
            sl->tex_cb_open = 1;
        }
        BarList bl = {0};
        img_use_cb(sl->tex_cb, &bl, x->img, &x->state, VK_IMAGE_ASPECT_COLOR_BIT, IMG_COPY_DST);
        bar_flush_cb(sl->tex_cb, &bl);
        vkCmdCopyBufferToImage(sl->tex_cb, stage->buf, x->img, x->state.layout, levels, rg);
        img_use_cb(sl->tex_cb, &bl, x->img, &x->state, VK_IMAGE_ASPECT_COLOR_BIT, IMG_SAMPLE_GFX);
        bar_flush_cb(sl->tex_cb, &bl);
        D.tex_pre_uploads++;
        return 0;
    }
    end_rendering();
    BarList bl = {0};
    img_use(&bl, x->img, &x->state, VK_IMAGE_ASPECT_COLOR_BIT, IMG_COPY_DST);
    bar_flush(&bl);
    vkCmdCopyBufferToImage(D.cb, stage->buf, x->img, x->state.layout, levels, rg);
    // Leave x->img in IMG_XFER_DST so ensure_pass() coalesces all uploaded textures'
    // IMG_XFER_DST -> IMG_SAMPLE_GFX transitions into one pre-pass barrier.
    return 0;
}

#define TEX_CHECK_NS 250000000ull        // base re-check interval for static textures (staggered up to ~518 ms)
#define TEX_STREAM_HOLD_NS 2000000000ull // keep per-frame re-check active for 2 s after a CPU-side mutation
#define TEX_LINEAR_PROBE_NS 33000000ull  // fast initial probe for linear CPU-written textures (video/UI)
#define TEX_RECHECK_PER_FRAME 16         // cap periodic static re-hashes per frame
// The ready texture for a draw: a classified PS4 button icon swaps to the active KBM picture when KBM prompts are active.
static Tex* tex_shown_tex(Tex* x) {
    if (!x->icon) return x;
    int pic = d1_prompts_button(x->icon - 1);
    static Tex shown[256];
    if (pic <= 0 || pic >= 256) return x;
    Tex* k = &shown[pic];
    if (k->view) return k;
    enum { N = 84 };  // twice the game's 42
    static u8 px[N * N * 4];
    u32 t[8] = {0, (10u << 20) | (x->key[1] & (0xfu << 26)), (N - 1) | (N - 1) << 14, 0xfac | 8u << 20 | 9u << 28, (N - 1) << 13};
    TexLayout L;
    if (tex_layout(t, 9, &L)) return x;
    d1_prompts_button_draw(pic, px, N);
    return tex_upload(k, t, 9, &L, px, 1) ? x : k;
}

static Tex* texture_upload_tex(const u32 t[8], u32 type) {
    if (!D.tex_on || !d1_mem_valid) return NULL;
    if (type != 8 && type != 9 && type != 10 && type != 11 && type != 12 && type != 13) return NULL;
    if (type == 10) {
        static int no3d = -1;
        if (no3d < 0) { no3d = getenv("D1_NO_TEX3D") != NULL; if (no3d) d1_log("[tex] 3D textures stay grey stand-ins (D1_NO_TEX3D)"); }
        if (no3d) return NULL;
    }
    tex_init();
    u64 cur_frame = atomic_load_explicit(&D.frame_id, memory_order_relaxed) + 1;
    u32 key[7];
    tex_image_key(key, t, type);
    u32 hb = tex_key_hash(key);
    Tex* x = NULL;
    for (int i = g_tex_head[hb]; i >= 0; i = g_tex[i].next)
        if (!memcmp(g_tex[i].key, key, sizeof key)) { x = &g_tex[i]; break; }
    // fast path: known texture, looked at recently (or guarded by page-level write-watch:
    // O(1) atomic dirty check with zero sampled-hash blind spots; textures observed mutating
    // on the CPU stay on a once-per-frame streaming check while active)
    int was_cpu_recheck = 0, was_ww_fault = 0, was_streaming = 0;
    if (x) {
        if (!x->size) return NULL;  // known unusable
        x->used = D.now;
        if (x->defer_batch && x->defer_batch == D.flushes + 1 && x->defer_ts_read == D.ts_read)
            return x->img ? x : NULL;
        if (x->img && x->checked) {
            if (x->watched) {
                u64 wa = x->view_size ? x->view_addr : x->addr;
                u64 ws = x->view_size ? x->view_size : x->size;
                if (!x->dirty && __builtin_expect(!ww_range_dirty(wa, ws), 1))
                    return x;
                ww_unwatch_tex(wa, ws);
                x->watched = 0;
                x->dirty = 1;
                x->dirty_src = 3;
                x->checked = 0;
                was_cpu_recheck = 1;
                was_ww_fault = 1;
            } else {
                if (x->checked_frame == cur_frame) return x;
                int streaming = D.now < x->stream_until;
                int linear_probe = !x->stream_until && ((t[3] >> 20) & 0x1f) == 8;
                if (!streaming) {
                    u64 interval = linear_probe
                        ? TEX_LINEAR_PROBE_NS
                        : TEX_CHECK_NS + (((u64)(uintptr_t)x * 0x9E3779B97F4A7C15ull) >> 36);
                    if (D.now - x->checked < interval) return x;
                    // Periodic check: cap per frame so re-hashing never hitches (dirty/streaming always run)
                    if (atomic_load_explicit(&D.tex_rechecks, memory_order_relaxed) >= TEX_RECHECK_PER_FRAME) return x;
                    atomic_fetch_add_explicit(&D.tex_rechecks, 1, memory_order_relaxed);
                } else {
                    was_streaming = 1;
                }
                was_cpu_recheck = 1;
            }
        }
    }
    TexLayout L;
    int lr = tex_layout(t, type, &L);
    u64 addr = ((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8;
    if (!x) {
        int i;
        if (g_tex_free >= 0) { i = g_tex_free; g_tex_free = g_tex[i].next; }
        else if (g_ntex < MAX_TEX) i = g_ntex++;
        else return NULL;
        x = &g_tex[i];
        memset(x, 0, sizeof *x);
        memcpy(x->key, key, sizeof key);
        x->addr = addr;
        x->live = 1;
        x->used = D.now;
        x->next = g_tex_head[hb];
        g_tex_head[hb] = i;
        if (lr || !L.total || !d1_mem_valid(addr, L.total)) {
            note_unsupported((t[1] >> 20) & 0x3f, (t[1] >> 26) & 0xf, (t[3] >> 20) & 0x1f, type);
            return NULL;  // size stays 0: not tried again
        }
        x->size = L.total;
        tex_view_span(addr, &L, &x->view_addr, &x->view_size);
    }
    // CPU invalidations include unmaps, and periodic rechecks can hit freed memory (#1638).
    if (lr) return NULL;
    if (!x->view_size) tex_view_span(addr, &L, &x->view_addr, &x->view_size);
    if (!d1_mem_valid(addr, L.total)) {
        x->checked = D.now;
        x->dirty = 1;
        return x->img ? x : NULL;
    }
    const u8* src = (const u8*)(uintptr_t)addr;
    if (x->wr_tl) {
        // A writeback or deferred CP write has no CPU snapshot. Submit the
        // recording batch through the same bounded retry as staging pressure.
        if (x->wr_tl > (D.tl ? D.tl_val : D.flushes)) {
            D.tex_deferred++;
            return x->img ? x : NULL;
        }
        u64 t0 = now_ns();
        VkResult waited = VK_SUCCESS;
        if (D.tl) {
            if (dma_done_tl() < x->wr_tl) {
                VkSemaphoreWaitInfo wi = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO, NULL, 0, 1, &D.tl, &x->wr_tl};
                waited = vkWaitSemaphores(D.dev, &wi, 5000000000ull);
            }
        } else if (D.flushes - x->wr_tl < NSLOT) {
            // A reused slot has already retired its old fence.
            Slot* sl = &D.slot[(x->wr_tl - 1) % NSLOT];
            if (sl->pending) waited = vkWaitForFences(D.dev, 1, &sl->fence, VK_TRUE, 5000000000ull);
        }
        u64 dt = now_ns() - t0;
        D.wait_ns += dt; D.w_tex += dt; if (g_holding) D.w_draw += dt;
        if (waited != VK_SUCCESS) return x->img ? x : NULL;
        x->wr_tl = 0;
    }
    int snapshot = 0;
    if (D.ndma && dma_dst_overlap(x->view_addr, x->view_size)) {  // a DMA copy into visible bytes is still to run
        static u8* tmp; static u64 tmp_len;
        if (tmp_len < L.total) { free(tmp); tmp = malloc(L.total); tmp_len = tmp ? L.total : 0; }
        if (!tmp) { x->checked = 0; return x->img ? x : NULL; }
        dma_read_locked(addr, tmp, L.total);
        src = tmp;
        snapshot = 1;
    }
    int had = x->img != VK_NULL_HANDLE;
    // a new texture is only hashed once it gets uploaded (one that waits for staging space
    // is asked for again by every draw until then)
    // Include padding and all slice slots within visible mips, but avoid
    // probing unrelated high-resolution mips during streaming checks.
    u64 first = x->view_addr - addr;
    u64 vlen = x->view_size;
    int full_hash = vlen <= (512u << 10);
    u64 sum_hi = 0;
    u64 sum = had ? tex_sum128(src + first, vlen, &sum_hi) : 0;
    x->checked = D.now;
    x->checked_frame = cur_frame;
    if (had && sum == x->sum && (!x->dirty || (full_hash && sum_hi == x->sum_hi))) {
        if (x->dirty) {
            x->dirty = 0;
            x->dirty_src = 0;
            D.tex_reup_skipped_hash++;
            if (was_ww_fault) {
                if (x->false_faults < 255) x->false_faults++;
            } else if (!snapshot && D.write_watch_on && !x->watched && x->false_faults < 2 && D.now >= x->stream_until) {
                if (ww_arm_tex(x->view_addr, x->view_size) == 0) x->watched = 1;
            }
        }
        if (!x->stream_until) x->stream_until = 1;  // linear initial probe found static texture
        return x;
    }
    u8 cause = x->dirty_src;
    x->false_faults = 0;
    int armed_now = 0;
    if (!snapshot && D.write_watch_on && !x->watched && !was_cpu_recheck && x->false_faults < 2 && D.now >= x->stream_until) {
        if (ww_arm_tex(x->view_addr, x->view_size) == 0) armed_now = 1;
    }
    int ur = tex_upload(x, t, type, &L, src, snapshot);
    if (!ur && !had) sum = tex_sum128(src + first, vlen, &sum_hi);
    if (ur == -1 && !had) { x->size = 0; note_unsupported((t[1] >> 20) & 0x3f, (t[1] >> 26) & 0xf, 99, type); }
    if (ur) {
        if (armed_now) ww_unwatch_tex(x->view_addr, x->view_size);
        x->checked = 0;
        x->dirty = 1;  // keep retryable even in the same frame and on hash collisions
        if (ur == -2) {
            x->defer_batch = D.flushes + 1;
            x->defer_ts_read = D.ts_read;
        }
        return had ? x : NULL;
    }
    x->defer_batch = 0;
    if (armed_now) x->watched = 1;
    // Ending a render pass inside tex_upload can itself queue a writeback.
    x->dirty = !x->checked;
    if (!x->dirty) x->dirty_src = 0;
    x->sum = sum;
    x->sum_hi = sum_hi;
    D.tex_gen++;
    if (had) {
        D.tex_reuploads++;
        if (was_ww_fault) D.tex_reup_ww++;
        else if (was_streaming) D.tex_reup_stream++;
        else if (was_cpu_recheck) D.tex_reup_periodic++;
        else if (cause == 1) D.tex_reup_gpu++;
        else D.tex_reup_dma++;
        if (was_cpu_recheck) x->stream_until = D.now + TEX_STREAM_HOLD_NS;
    } else { D.tex_uploads++; tex_drop_overlapping(x); }
    return x;
}

// game memory changed through the GPU: textures there are checked again on next use
static void tex_note_write(u64 a, u64 len) {
    if (len) tex_overlaps(a, vram_write_end(a, len), NULL, 1);
}

static void tex_note_host_range(u64 a, u64 end) {
    tex_overlaps(a, end, NULL, 0);
}

static VkBuffer g_s8_buf;
static VkDeviceMemory g_s8_mem;
static VkImageView stencil_copy_view(Target* tg) {
    VkDeviceSize need = (VkDeviceSize)tg->w * tg->h;
    if (tg->s8_img && (tg->s8_w != tg->w || tg->s8_h != tg->h))
        retire_image(&tg->s8_img, &tg->s8_mem, &tg->s8_view);
    if (!tg->s8_img) {
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D, VK_FORMAT_R8_UINT, {tg->w, tg->h, 1}, 1, 1,
                                VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE};
        if (vkCreateImage(D.dev, &ii, NULL, &tg->s8_img)) { tg->s8_img = VK_NULL_HANDLE; return VK_NULL_HANDLE; }
        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(D.dev, tg->s8_img, &mr);
        if (img_mem_alloc(&mr, &tg->s8_mem)) { vkDestroyImage(D.dev, tg->s8_img, NULL); tg->s8_img = VK_NULL_HANDLE; return VK_NULL_HANDLE; }
        if (vkBindImageMemory(D.dev, tg->s8_img, tg->s8_mem.mem, tg->s8_mem.off)) {
            vkDestroyImage(D.dev, tg->s8_img, NULL); tg->s8_img = VK_NULL_HANDLE; img_mem_free(&tg->s8_mem); return VK_NULL_HANDLE;
        }
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, tg->s8_img, VK_IMAGE_VIEW_TYPE_2D, VK_FORMAT_R8_UINT, {0},
                                    {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        vkCreateImageView(D.dev, &vi, NULL, &tg->s8_view);
        tg->s8_w = tg->w; tg->s8_h = tg->h; tg->s8_fresh = 1; tg->s8_state = (ImgState){0}; tg->s8_gen = ~0ull;
    }
    if (tg->s8_gen != tg->gen) {
        if (need > (16u << 20)) return VK_NULL_HANDLE;
        VkRect2D r = copy_damage(&tg->s8_damage, tg->gen, tg->s8_fresh, tg->w, tg->h, 1);
        if (!r.extent.width) {
            end_rendering();  // preserve pass-end writebacks
            tg->s8_damage = (CopyDamage){.through = tg->gen};
            tg->s8_gen = tg->gen;
            return tg->s8_view;
        }
        need = (VkDeviceSize)r.extent.width * r.extent.height;
        int direct = direct_ds_pair(tg->fmt, VK_IMAGE_ASPECT_STENCIL_BIT, VK_FORMAT_R8_UINT);
        if (!direct && !g_s8_buf) {  // one staging buffer, big enough for any depth target we make
            VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, 16u << 20, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE};
            if (vkCreateBuffer(D.dev, &bi, NULL, &g_s8_buf)) { g_s8_buf = VK_NULL_HANDLE; return VK_NULL_HANDLE; }
            VkMemoryRequirements mr;
            vkGetBufferMemoryRequirements(D.dev, g_s8_buf, &mr);
            VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
            if (vkAllocateMemory(D.dev, &ai, NULL, &g_s8_mem)) { vkDestroyBuffer(D.dev, g_s8_buf, NULL); g_s8_buf = VK_NULL_HANDLE; return VK_NULL_HANDLE; }
            vkBindBufferMemory(D.dev, g_s8_buf, g_s8_mem, 0);
        }
        end_rendering();  // copies can't happen inside a render pass; the draw starts a new one
        CopyPlane dst = {tg->s8_img, &tg->s8_state, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_ASPECT_COLOR_BIT};
        copy_plane(target_plane(tg, VK_IMAGE_ASPECT_STENCIL_BIT), dst, r, need,
                   direct ? VK_NULL_HANDLE : g_s8_buf);
        tg->fresh = 0; tg->rec_batch = D.flushes + 1;
        tg->s8_fresh = 0;
        static int ones = -1;
        if (ones < 0) { ones = getenv("D1_STENCIL_ONES") != NULL; if (ones) d1_log("[draw] D1_STENCIL_ONES: shaders that read the stencil see every bit set (test only)"); }
        if (ones) {  // test switch: every stencil bit set, to tell a wrong stencil from a wrong light
            BarList bl3 = {0};
            img_use(&bl3, tg->s8_img, &tg->s8_state, VK_IMAGE_ASPECT_COLOR_BIT, IMG_XFER_DST);
            bar_flush(&bl3);
            VkClearColorValue cv = {.uint32 = {255, 255, 255, 255}};
            VkImageSubresourceRange rg = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdClearColorImage(D.cb, tg->s8_img, tg->s8_state.layout, &cv, 1, &rg);
        }
        // ensure_pass() coalesces the IMG_XFER_DST -> IMG_SAMPLE_GFX transition.
        tg->s8_gen = tg->gen;
        tg->s8_damage = (CopyDamage){.through = tg->gen};
        D.stencil_copies++;
    }
    return tg->s8_view;
}

typedef struct {
    int allow_crop;
    int linear;
    u32 slot;
    u32* mask;
    float (*params)[8];
} CropCtx;

typedef struct {
    Target* src_tg;
    Tex* src_tx;
    int wb_watched;
} TexViewMeta;

static inline int wb_watch_overlaps(u64 base, u64 bytes) {
    if (__builtin_expect(!__atomic_load_n(&g_nwb_watch, __ATOMIC_RELAXED), 1)) return 0;
    u64 end = bytes ? base + bytes : base + 1;
    if (end < base) end = ~0ull;
    return base < g_wb_hi && end > g_wb_lo;
}

static inline u32 tex_memo_hash(const u32 t[8], u32 type, u8 is_int) {
    u64 w0, w1, w2, w3;
    memcpy(&w0, t, 8);
    memcpy(&w1, t + 2, 8);
    memcpy(&w2, t + 4, 8);
    memcpy(&w3, t + 6, 8);
    u64 h0 = (0x9E3779B97F4A7C15ull ^ w0 ^ ((u64)type << 1) ^ (u64)is_int) * 0xff51afd7ed558ccdull;
    u64 h1 = (0xc4ceb9fe1a85ec53ull ^ w1) * 0x9E3779B97F4A7C15ull;
    h0 = (h0 ^ w2) * 0xff51afd7ed558ccdull;
    h1 = (h1 ^ w3) * 0xc4ceb9fe1a85ec53ull;
    u64 h = (h0 ^ (h1 >> 27)) * 0xff51afd7ed558ccdull;
    return (u32)(h >> 48) & (TEX_MEMO_SIZE - 1);
}

// Keep early pipeline selection and actual view binding in agreement about
// full-size samples using explicit canonical guest dimensions and scale factors.
static inline int whole_target_sample(const Target* tg, u32 tw, u32 th) {
    if (tw >= tg->w && th >= tg->h) return 1;
    if (tg->guest_w && tg->guest_h && (tg->scale_x > 1.001f || tg->scale_y > 1.001f)) {
        if (tw >= tg->guest_w && th >= tg->guest_h) return 1;
        u32 sw = (u32)((float)tw * tg->scale_x + 0.5f);
        u32 sh = (u32)((float)th * tg->scale_y + 0.5f);
        if (sw >= tg->w && sh >= tg->h) return 1;
    }
    return 0;
}

static TexBind texture_view(const GcnResource* r, const u32 t[8], Target* dep, int stencil_written, const CropCtx* crop,
                            TexViewMeta* meta) {
    if (meta) memset(meta, 0, sizeof *meta);
    int p2d = d1_draw_promote_1d();
    const int ph_to_img[6] = {p2d ? 0 : 2, 0, 1, 0, p2d ? 0 : 2, 0};
    if (g_cap_on) note_texture(r->type, t);
    u32 type = r->type;
    u8 is_int = (u8)(r->is_int != 0);
    int memo_on = draw_cache_on();
    u32 mh = 0;
    if (memo_on) {
        u64 memo_batch = D.flushes + 1;
        u64 cur_frame = atomic_load_explicit(&D.frame_id, memory_order_relaxed) + 1;
        mh = tex_memo_hash(t, type, is_int);
        TexViewMemoEnt* me = &D.tex_memo[mh];
        Tex* tx = me->tx;
        if (tx && me->batch == memo_batch && me->tex_gen == D.tex_gen && me->tg_gen == D.tg_gen &&
            me->type == type && me->is_int == is_int && !memcmp(me->t, t, 8 * sizeof(u32)) &&
            tx->live && tx->img && tx->checked &&
            (tx->checked_frame == cur_frame || (D.now >= tx->stream_until && D.now >= tx->checked && (D.now - tx->checked) < 500000000ull)) &&
            !wb_watch_overlaps(tx->addr, tx->size)) {
            tx->used = D.now;
            D.tex_memo_hits++;
            if (meta) meta->src_tx = tx;
            VkImageView tv = tex_view_for_swizzle(tx, t[3] & 0xfffu);
            return (TexBind){tv, tx->img, &tx->state, VK_IMAGE_ASPECT_COLOR_BIT, NULL, 0, 0};
        }
    }
    u64 tbytes_watch = (u64)((t[2] & 0x3fff) + 1) * (((t[2] >> 14) & 0x3fff) + 1) * 4ull;
    if (tbytes_watch < 256) tbytes_watch = 256;
    int ph = type == 8 ? 0 : type == 10 ? 2 : type == 11 ? 3 : type == 12 ? 4 : type == 13 ? 5 : 1;
    if (ph == 1) {
        u64 base = ((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8;
        u64 tg_off = 0;
        Target* tg = find_target_range(base, &tg_off);
        if (tg && !tg->fresh && tg_off > 0) {
            // Interior offset inside a layered render target: resolve exact slice when aligned.
            u32 bpp = fmt_bytes(tg->fmt);
            u64 slice_bytes = (tg->layers > 1 && bpp) ? (u64)tg->kw * (u64)tg->kh * (u64)bpp : 0;
            u32 layer = (slice_bytes && (tg_off % slice_bytes) == 0) ? (u32)(tg_off / slice_bytes) : ~0u;
            if (layer < tg->layers && layer < 64 && tg->lview[layer]) {
                if (wb_watch_overlaps(base, tbytes_watch)) {
                    wb_watch_hit(base, tbytes_watch, 1);
                    if (meta && wb_watch_needs_t_probe(base, tbytes_watch)) meta->wb_watched = 1;
                }
                if (meta) meta->src_tg = tg;
                return (TexBind){tg->lview[layer], tg->img, &tg->state, tg_aspect(tg), tg, (u8)(tg->depth != 0), 0};
            }
            tg = NULL;
        }
        if (tg && !tg->fresh) {
            if (wb_watch_overlaps(base, tbytes_watch)) {
                wb_watch_hit(base, tbytes_watch, 1);
                if (meta && wb_watch_needs_t_probe(base, tbytes_watch)) meta->wb_watched = 1;
            }
            if (meta) meta->src_tg = tg;
            u32 tw = (t[2] & 0x3fff) + 1, th = ((t[2] >> 14) & 0x3fff) + 1, sw = t[3] & 0xfff;
            if (r->load_only || whole_target_sample(tg, tw, th)) {
                VkImageView v = target_swizzle_view(tg, tg->img, tg->view, sw, 0);
                return (TexBind){v, tg->img, &tg->state, tg_aspect(tg), tg, (u8)(tg->depth != 0), 0};
            }
            if (D.crop_uv_on && crop && crop->allow_crop && crop->slot < 32) {
                u32 cw = tw > tg->w ? tg->w : tw, ch = th > tg->h ? tg->h : th;
                float sx = (float)cw / (float)tg->w, sy = (float)ch / (float)tg->h;
                float min_u, min_v, max_u, max_v;
                if (crop->linear) {
                    min_u = 0.5f / (float)tg->w;
                    min_v = 0.5f / (float)tg->h;
                    max_u = (cw > 1 ? (float)cw - 0.5f : 0.5f) / (float)tg->w;
                    max_v = (ch > 1 ? (float)ch - 0.5f : 0.5f) / (float)tg->h;
                } else {
                    min_u = 0.0f;
                    min_v = 0.0f;
                    max_u = ((float)cw - 1e-3f) / (float)tg->w;
                    max_v = ((float)ch - 1e-3f) / (float)tg->h;
                }
                float* p = crop->params[crop->slot];
                p[0] = sx; p[1] = sy; p[2] = min_u; p[3] = min_v;
                p[4] = max_u; p[5] = max_v; p[6] = 0.0f; p[7] = 0.0f;
                *crop->mask |= 1u << crop->slot;
                D.region_cropped++;
                VkImageView v = target_swizzle_view(tg, tg->img, tg->view, sw, 0);
                return (TexBind){v, tg->img, &tg->state, tg_aspect(tg), tg, (u8)(tg->depth != 0), 0};
            }
            int is_sub = 0;
            VkImageView v = target_region_view(tg, tw, th, sw, &is_sub);
            if (is_sub)
                return (TexBind){v, tg->sub_img, &tg->sub_state, tg_aspect(tg), NULL, 0, 0};
            return (TexBind){v, tg->img, &tg->state, tg_aspect(tg), tg, (u8)(tg->depth != 0), 0};
        }
    }
    if (ph == 0 || ph == 4) {  // 1D (array) over a render target's memory
        u64 base = ((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8;
        Target* tg = find_target(base);
        if (tg && !tg->fresh) {
            if (p2d && !tg->depth) {
                u32 bpe = 0, blk = 0;
                VkFormat f = tex_format((t[1] >> 20) & 0x3f, (t[1] >> 26) & 0xf, &bpe, &blk);
                u32 w = (t[2] & 0x3fff) + 1, sw = t[3] & 0xfff;
                int need_crop = !r->load_only && w < tg->w;
                if (f == tg->fmt && (!need_crop || (D.crop_uv_on && crop && crop->allow_crop && crop->slot < 32))) {
                    VkImageView v = target_swizzle_view(tg, tg->img, tg->view, sw, ph == 4);
                    if (v) {
                        if (need_crop) {
                            float sx = (float)w / (float)tg->w;
                            float min_u = crop->linear ? 0.5f / (float)tg->w : 0.0f;
                            float max_u = crop->linear ? (w > 1 ? (float)w - 0.5f : 0.5f) / (float)tg->w : ((float)w - 1e-3f) / (float)tg->w;
                            float mid_v = 0.5f / (float)tg->h;
                            float* p = crop->params[crop->slot];
                            p[0] = sx; p[1] = 1.0f; p[2] = min_u; p[3] = mid_v;
                            p[4] = max_u; p[5] = mid_v; p[6] = 0.0f; p[7] = 0.0f;
                            *crop->mask |= 1u << crop->slot;
                        }
                        D.row_direct++;
                        if (wb_watch_overlaps(base, tbytes_watch)) {
                            wb_watch_hit(base, tbytes_watch, 1);
                            if (meta && wb_watch_needs_t_probe(base, tbytes_watch)) meta->wb_watched = 1;
                        }
                        if (meta) meta->src_tg = tg;
                        return (TexBind){v, tg->img, &tg->state, tg_aspect(tg), tg, 0, 0};
                    }
                }
            }
            VkImageView v = target_row_view(tg, t, ph == 4);
            if (v) {
                if (wb_watch_overlaps(base, tbytes_watch)) {
                    wb_watch_hit(base, tbytes_watch, 1);
                    if (meta && wb_watch_needs_t_probe(base, tbytes_watch)) meta->wb_watched = 1;
                }
                if (meta) meta->src_tg = tg;
                return (TexBind){v, tg->row_img, &tg->row_state, VK_IMAGE_ASPECT_COLOR_BIT, NULL, 0, 0};
            }
        }
    }
    if (ph == 2) {
        u64 base = ((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8;
        Target* tg = find_target(base);
        if (tg && !tg->fresh && !tg->depth && tg->layers > 1) {
            VkImageView v = target_volume_view(tg, (t[4] & 0x1fff) + 1);
            if (v) {
                if (wb_watch_overlaps(base, tbytes_watch)) {
                    wb_watch_hit(base, tbytes_watch, 1);
                    if (meta && wb_watch_needs_t_probe(base, tbytes_watch)) meta->wb_watched = 1;
                }
                if (meta) meta->src_tg = tg;
                return (TexBind){v, tg->vol_img, &tg->vol_state, VK_IMAGE_ASPECT_COLOR_BIT, NULL, 0, 0};
            }
        }
    }
    if (ph == 1 && ((t[3] >> 20) & 0x1f) == 0 && ((t[1] >> 20) & 0x3f) == 1) {
        // an 8-bit view of a depth surface: the stencil buffer, read as unsigned integers
        u64 base = (((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8) & ((1ull << 40) - 1);
        // several depth targets (one per size) can share the address: the newest is the live one
        Target* best = NULL;
        for (int i = 0; i < D.ndepth_tg; i++) {
            Target* dt = &D.tg[D.depth_tg[i]];
            if (dt->saddr == base && dt->sview && !dt->fresh && r->is_int && (!best || dt->stamp > best->stamp))
                best = dt;
        }
        if (best) {
            if (meta) meta->src_tg = best;
            static int stencil_ones = -1;
            if (stencil_ones < 0) stencil_ones = getenv("D1_STENCIL_ONES") != NULL;
            // Native sview binding whenever stencil is not simultaneously attached-and-written.
            if (!stencil_ones && (best != dep || !stencil_written)) {
                D.stencil_native++;
                return (TexBind){best->sview, best->img, &best->state, dep_aspect(best), best, 0, 1};
            }
            VkImageView v = stencil_copy_view(best);
            if (v) return (TexBind){v, best->s8_img, &best->s8_state, VK_IMAGE_ASPECT_COLOR_BIT, NULL, 0, 0};
            D.stencil_native++;
            return (TexBind){best->sview, best->img, &best->state, dep_aspect(best), best, 0, 1};
        }
    }
    {
        u64 tbase = ((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8;
        if (wb_watch_overlaps(tbase, tbytes_watch)) {
            int nw = __atomic_load_n(&g_nwb_watch, __ATOMIC_ACQUIRE);
            int did_demote = 0;
            u64 tend = tbase + tbytes_watch;
            if (tend < tbase) tend = ~0ull;
            for (int wi = 0; wi < nw; wi++) {
                if (tbase < g_wb_watch[wi].end && tend > g_wb_watch[wi].addr && g_wb_watch[wi].vram_only) {
                    wb_watch_demote_one(wi);
                    did_demote = 1;
                }
            }
            if (did_demote) flush_locked();
        }
    }
    Tex* tx = texture_upload_tex(t, type);
    if (tx) {
        int watched = wb_watch_overlaps(tx->addr, tx->size);
        if (watched) {
            wb_watch_hit(tx->addr, tx->size, 3);
            if (meta) meta->wb_watched = 1;
        }
        if (meta) meta->src_tx = tx;
        if (memo_on && !watched && !tx->icon && tx->live && tx->img && tx->view && tx->checked) {
            TexViewMemoEnt* me = &D.tex_memo[mh];
            memcpy(me->t, t, 8 * sizeof(u32));
            me->type = type;
            me->is_int = is_int;
            me->batch = D.flushes + 1;
            me->tex_gen = D.tex_gen;
            me->tg_gen = D.tg_gen;
            me->tx = tx;
        }
        Tex* shown = tex_shown_tex(tx);
        VkImageView tv = shown == tx ? tex_view_for_swizzle(tx, t[3] & 0xfffu) : shown->view;
        return (TexBind){tv, shown->img, &shown->state, VK_IMAGE_ASPECT_COLOR_BIT, NULL, 0, 0};
    }
    if (r->is_int && ph == 1 && D.ph_uview)
        return (TexBind){D.ph_uview, D.ph_uimg, &D.ph_ustate, VK_IMAGE_ASPECT_COLOR_BIT, NULL, 0, 0};
    int pi = ph_to_img[ph];
    return (TexBind){D.ph_view[ph], D.ph_img[pi], &D.ph_state[pi], VK_IMAGE_ASPECT_COLOR_BIT, NULL, 0, 0};
}

// ------------------------------------------------------------------------------------------
static float f32(u32 v) { float f; memcpy(&f, &v, 4); return f; }

// pass: same targets keep the current rendering scope
static int res_raised(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("D1_RESOLUTION");
        int env_raised = e && *e && strcasecmp(e, "1080p") && strcmp(e, "1920x1080");
        int cfg_raised = d1_render_height && d1_render_height() > 1080;
        on = (env_raised || cfg_raised) && !getenv("D1_NO_DEPTH_GROW");
    }
    return on;
}
static int target_in_col(const Target* tg, Target* const* col) {
    if (!tg) return 0;
    for (int i = 0; i < 8; i++) if (col[i] == tg) return 1;
    return 0;
}

static int feedback_barrier(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("D1_FEEDBACK_BARRIER");
        on = !(e && *e && !strcmp(e, "0"));
        if (!on) d1_log("[draw] D1_FEEDBACK_BARRIER=0: allowing unbarriered feedback draws");
    }
    return on;
}

static void gpu_prof_begin(Target* const* col, u32 nca, const Target* dep) {
    if (g_gpu_prof == GPU_PROF_SAMPLE && !gpu_prof_sample()) return;
    if (g_gpu_prof == GPU_PROF_SHADOW &&
        (nca || !dep || !D.sun.addr || dep->addr != D.sun.addr || dep->w != dep->h ||
         dep->w != D.sun.size * (D.sun.scaled ? 2u : 1u))) return;
    Slot* sl = &D.slot[D.cur];
    if (!sl->prof_qp || !sl->prof_pass) return;
    if (sl->nprof >= GPU_PROF_MAX_PASSES) {
        atomic_fetch_add_explicit(&g_prof_full, 1, memory_order_relaxed);
        return;
    }
    int pi = sl->nprof++;
    GpuProfPass* pp = &sl->prof_pass[pi];
    memset(pp, 0, sizeof *pp);
    for (u32 i = 0; i < nca; i++) {
        if (col[i]) {
            if (!pp->col0_w) {
                pp->col0_w = col[i]->w;
                pp->col0_h = col[i]->h;
                pp->col0_fmt = col[i]->fmt;
            }
            pp->n_col++;
        }
    }
    if (dep) {
        pp->dep_w = dep->w;
        pp->dep_h = dep->h;
        pp->has_dep = 1;
    }
    // A TOP start can include the tail of earlier work in every short pass.
    // Keep it only for comparisons with earlier full profiler runs.
    VkPipelineStageFlagBits start = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    if (g_gpu_prof != GPU_PROF_ALL) {
        // Reset only the next unused query pairs, preserving earlier writes.
        if (pi % PROF_QUERY_BLOCK == 0)
            vkCmdResetQueryPool(D.cb, sl->prof_qp, (u32)pi * 2, PROF_QUERY_BLOCK * 2);
        start = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
    }
    // Reserve the slot now for per-draw accounting. A delayed pass writes
    // its start timestamp after the last pre-rendering barrier.
    if (!pass_start.pending) vkCmdWriteTimestamp(D.cb, start, sl->prof_qp, (u32)(pi * 2));
    D.prof_idx = pi;
}

static VkRect2D depth_clear_rect(const u32* ctx, VkExtent2D extent, int scaled_depth) {
    // only inside the scissors (screen, window, generic), as the clearing draw would
    s32 x0 = 0, y0 = 0, x1 = (s32)extent.width, y1 = (s32)extent.height;
    const u32 sc[3][2] = {{ctx[0x00C], ctx[0x00D]}, {ctx[0x081], ctx[0x082]}, {ctx[0x090], ctx[0x091]}};
    for (int q = 0; q < 3; q++) {
        s32 a0 = sc[q][0] & 0x7fff, b0 = (sc[q][0] >> 16) & 0x7fff, a1 = sc[q][1] & 0x7fff, b1 = (sc[q][1] >> 16) & 0x7fff;
        if (q == 1 && !(sc[q][0] >> 31)) continue;  // window scissor without WINDOW_OFFSET_DISABLE: skip (offset unknown here)
        if (!a1 && !b1) continue;  // unset
        if (scaled_depth) { a0 *= 2; b0 *= 2; a1 *= 2; b1 *= 2; }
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

// Each lview spans exactly one array layer. The first colour barrier covers
// the entire image, including all following disjoint loads, blends and stores.
// Keep the pending colour writer for the eventual whole-image read or reuse.
// Only this function records IMG_COLOR_ATT for a target. Other uses replace
// the writer or add readers (including feedback in GENERAL), ending the run.
static void color_attachment_use(BarList* bl, Target* const* col, const u32* slice, const ImgUse* use, int i) {
    Target* t = col[i];
    if (t->layers > 1 && use[i] == IMG_COLOR_ATT) {
        u64 layers = 1ull << slice[i];
        // The pass loop processes each target once, even across multiple output slots.
        for (int j = i + 1; j < 8; j++) {
            if (col[j] != t) continue;
            if (use[j] != IMG_COLOR_ATT) { layers = ~0ull; break; }
            layers |= 1ull << slice[j];
        }
        if (t->state.wr_stage == VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT &&
            !t->state.rd_stage && t->color_layers && !(t->color_layers & layers)) {
            t->color_layers |= layers;
            D.layer_bar_saved++;
            return;
        }
        t->color_layers = layers;
    }
    img_use(bl, t->img, &t->state, VK_IMAGE_ASPECT_COLOR_BIT, use[i]);
}

static inline ImgUse sampled_use(const Target* t, int pixel_shader) {
    // Attached depth/stencil goes through compute_pass_use instead. A later
    // attachment load or VS read widens via IMG_DEPTH_RO before rendering.
    if (t && t->depth) return pixel_shader && D.fragment_depth ? IMG_DEPTH_SAMPLE_FS : IMG_DEPTH_RO;
    return t && pixel_shader && D.fragment_targets ? IMG_SAMPLE_FS : IMG_SAMPLE_GFX;
}

// Only the first few draws of passes which actually split need copying.
// A stale hint expires on use. Even a perfect match cannot authorize a
// transition: that always comes from the incoming draw's live bindings.
static void plan_pass_start(Target* output, VkPipeline pipe, int load_clear, int feedback) {
    pass_start.output = NULL;
    if (!D.merge_passes || feedback || g_cap_on || g_gpu_prof == GPU_PROF_ALL || !output) return;
    pass_start.output = output;
    pass_start.pipe = pipe;
    pass_start.first_draw = D.slot[D.cur].ndraw;
    pass_start.limit = 0;
    if (pipe && pipe == output->split_pipe) {
        pass_start.limit = output->split_after;
        output->split_pipe = VK_NULL_HANDLE;
        D.pass_prefixes++;
    }
    pass_start.pending = load_clear || pass_start.limit;
}

static void pass_samples(BarList* bl, Target* const* col, Target* dep, const TexBind* tb, int ntb) {
    for (int k = 0; k < ntb; k++) {
        if (tb[k].tg && (tb[k].tg == dep || target_in_col(tb[k].tg, col))) continue;
        img_use(bl, tb[k].img, tb[k].state, tb[k].aspect, tb[k].sample_use);
        if (tb[k].tg) tb[k].tg->rec_batch = D.flushes + 1;
    }
}

// The caller has matched every attachment, slice and usage, with no
// intervening buffer dependency. Keep all writeback and capture boundaries.
static int merge_pass_samples(Target* const* col, Target* dep, const TexBind* tb, int ntb) {
    Target* out = pass_start.output;
    if (!out || D.nwb || g_cap_on) return 0;
    u64 prefix = D.slot[D.cur].ndraw - pass_start.first_draw;
    if (pass_start.pipe && prefix && prefix < DRAW_QUEUE_STEP) {
        out->split_pipe = pass_start.pipe;
        out->split_after = (unsigned)prefix;
    }
    if (!pass_start.pending) return 0;
    pass_samples(&pass_start.barriers, col, dep, tb, ntb);
    D.pass_merges++;
    D.pass_merge_pixels += (u64)D.pass_extent.width * D.pass_extent.height;
    return 1;
}

static void save_pass_start(const VkRenderingInfo* ri, const BarList* bl) {
    pass_start.info = *ri;
    if (ri->colorAttachmentCount)
        memcpy(pass_start.color, ri->pColorAttachments, ri->colorAttachmentCount * sizeof pass_start.color[0]);
    pass_start.info.pColorAttachments = pass_start.color;
    if (ri->pDepthAttachment) {
        pass_start.depth = *ri->pDepthAttachment;
        pass_start.info.pDepthAttachment = &pass_start.depth;
    }
    if (ri->pStencilAttachment) {
        pass_start.stencil = *ri->pStencilAttachment;
        pass_start.info.pStencilAttachment = &pass_start.stencil;
    }
    pass_start.barriers = *bl;
}

static inline void prepare_pass_draw(int pipeline_pending) {
    // A prefix contains only resolved pipelines. Drain it before handing
    // the same queue to the pipeline compiler's lookahead.
    if (__builtin_expect(pass_start.pending, 0) &&
        (queued_draws >= pass_start.limit || pipeline_pending || g_cap_on))
        issue_pass_commands();
}

static void ensure_pass_ex(Target* const* col, const u32* slice, const ImgUse* col_use,
                           Target* dep, ImgUse dep_use, const TexBind* tb, int ntb, int tb_same_pass_ok,
                           VkClearAttachment* load_clear, VkPipeline pipe,
                           u8 col_sampled_mask, u8 col_write_mask,
                           int dep_sampled_d, int dep_sampled_s, int depth_written, int stencil_written) {
    int targets_diff = memcmp(D.pass_color, col, sizeof D.pass_color) ||
                       memcmp(D.pass_slice, slice, sizeof D.pass_slice) ||
                       D.pass_depth != dep;
    int use_diff = memcmp(D.pass_col_use, col_use, sizeof D.pass_col_use) ||
                   (dep && D.pass_dep_use != dep_use);
    int texture_restart = 0;
    int has_feedback = 0;
    if (__builtin_expect(feedback_barrier() && D.rendering && !targets_diff && !use_diff, 0)) {
        // Exact per-attachment RAW (sampled after written in this pass) and
        // WAR (written after sampled in this pass) hazard detection.
        if ((col_sampled_mask & D.pass_col_dirty_mask) || (col_write_mask & D.pass_col_sampled_mask))
            has_feedback = 1;
        if (dep) {
            u8 ds_rd = (u8)((dep_sampled_d ? 1u : 0u) | (dep_sampled_s ? 2u : 0u));
            u8 ds_wr = (u8)((depth_written ? 1u : 0u) | (stencil_written ? 2u : 0u));
            if ((ds_rd & D.pass_dep_dirty) || (ds_wr & D.pass_dep_sampled))
                has_feedback = 1;
        }
    }
    if (__builtin_expect(D.rendering && !D.buf_wr_stage && !targets_diff && !use_diff && !has_feedback, 1)) {
        if (tb_same_pass_ok) return;
        VkImageLayout samp_l = D.sample_layout;
        VkImageLayout dro_l = D.dep_ro_layout;
        const VkPipelineStageFlags2 gfx_rd =
            VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        int any_tb_bar = 0;
        for (int k = 0; k < ntb; k++) {
            Target* btg = tb[k].tg;
            if (btg && (btg == dep || target_in_col(btg, col))) continue;
            ImgState* st = tb[k].state;
            VkImageLayout want_l = (btg && btg->depth) ? dro_l : samp_l;
            ImgUse use = tb[k].sample_use;
            VkPipelineStageFlags2 reads = (use == IMG_SAMPLE_FS || use == IMG_DEPTH_SAMPLE_FS)
                                               ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT : gfx_rd;
            if (__builtin_expect(img_needs_barrier_ro(st, want_l, reads), 0)) {
                any_tb_bar = 1;
                break;
            }
        }
        if (__builtin_expect(!any_tb_bar, 1)) return;
        if (merge_pass_samples(col, dep, tb, ntb)) return;
        texture_restart = 1;
        D.pb_tb_bar++;
    } else {
        if (!D.rendering) D.pb_closed++;
        else if (targets_diff) D.pb_targets++;
        else if (use_diff) D.pb_use++;
        else if (has_feedback) D.pb_feedback++;
        else if (D.buf_wr_stage) D.pb_buf_wr++;
    }
    end_rendering();
    vram_drain_pending_promotions();
    if (dep && res_raised()) {
        // With a raised render resolution, a depth buffer the game still sizes for 1080p would cut
        // every pass it is in down to its size: make our image of it as large as the colour
        u32 cw = 0, ch = 0;
        for (int i = 0; i < 8; i++) if (col[i]) { if (col[i]->w > cw) cw = col[i]->w; if (col[i]->h > ch) ch = col[i]->h; }
        if ((cw > dep->w || ch > dep->h) && cw >= 1024) {
            grow_extent_ex(dep, cw > dep->w ? cw : dep->w, ch > dep->h ? ch : dep->h, 1);
            D.depth_grown++;
        }
    }
    BarList bl = {0};
    if (D.buf_wr_stage) {
        bar_add_mem(&bl, D.buf_wr_stage, D.buf_wr_access,
                    VK_PIPELINE_STAGE_2_INDEX_INPUT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
                        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                    VK_ACCESS_2_INDEX_READ_BIT | VK_ACCESS_2_SHADER_READ_BIT);
        D.buf_wr_stage = 0; D.buf_wr_access = 0;
    }
    pass_samples(&bl, col, dep, tb, ntb);
    for (int i = 0; i < 8; i++) {
        if (!col[i]) continue;
        int dup = 0;
        for (int j = 0; j < i; j++) if (col[j] == col[i]) { dup = 1; break; }
        if (dup) continue;
        color_attachment_use(&bl, col, slice, col_use, i);
        if (col[i]->fresh) { col[i]->fresh = 0; D.tg_gen++; }
        col[i]->rec_batch = D.flushes + 1;
    }
    if (dep) {
        img_use(&bl, dep->img, &dep->state, dep_aspect(dep), dep_use);
        if (dep->fresh) { dep->fresh = 0; D.tg_gen++; }
        dep->rec_batch = D.flushes + 1;
    }
    VkRenderingAttachmentInfo ca[8];
    u32 nca = 0, rw = 16384, rh = 16384;
    for (int i = 0; i < 8; i++) {
        memset(&ca[i], 0, sizeof ca[i]);
        ca[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        if (!col[i]) continue;
        ca[i].imageView = col[i]->layers > 1 ? col[i]->lview[slice[i]] : col[i]->view;
        ca[i].imageLayout = col[i]->state.layout;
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
        VkImageLayout dl = dep->state.layout;
        int d_ro = (dep_use == IMG_DEPTH_RO || dep_use == IMG_DEPTH_RO_S_ATT);
        int s_ro = (dep_use == IMG_DEPTH_RO || dep_use == IMG_DEPTH_ATT_S_RO);
        da.imageView = dv;
        da.imageLayout = dl;
        da.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        da.storeOp = d_ro ? VK_ATTACHMENT_STORE_OP_NONE : VK_ATTACHMENT_STORE_OP_STORE;
        if (dep->aview) {
            sa.imageView = dv;
            sa.imageLayout = dl;
            sa.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
            sa.storeOp = s_ro ? VK_ATTACHMENT_STORE_OP_NONE : VK_ATTACHMENT_STORE_OP_STORE;
        }
        if (load_clear) depth_load_clear(&da, &sa, load_clear);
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
    u8 gmask = 0;
    for (int i = 0; i < 8; i++)
        if (col[i] && col_use[i] == IMG_COLOR_GENERAL) gmask |= (u8)(1u << i);
    // A restart can have the same first pipeline. Leave its hint for the
    // next occurrence of the original pass, not the tail we just split off.
    plan_pass_start(nca ? col[nca - 1] : dep, texture_restart ? VK_NULL_HANDLE : pipe,
                    load_clear != NULL, gmask || dep_use == IMG_DEPTH_GENERAL);
    if (!pass_start.pending) bar_flush(&bl);
    D.prof_idx = -1;
    if (__builtin_expect(g_gpu_prof > 0, 0)) gpu_prof_begin(col, nca, dep);
    VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, NULL, 0, {{0, 0}, {rw, rh}}, 1, 0,
                          nca, ca, dep ? &da : NULL, dep && dep->aview ? &sa : NULL};
    if (pass_start.pending) save_pass_start(&ri, &bl);
    else vkCmdBeginRendering(D.cb, &ri);
    D.rendering = 1;
    D.pass_id++;
    D.ndma_burst = 0;
    memcpy(D.pass_color, col, sizeof D.pass_color);
    memcpy(D.pass_slice, slice, sizeof D.pass_slice);
    memcpy(D.pass_col_use, col_use, sizeof D.pass_col_use);
    D.pass_col_general_mask = gmask;
    D.pass_col_dirty_mask = 0;
    D.pass_col_sampled_mask = 0;
    D.pass_depth = dep;
    D.pass_dep_use = dep_use;
    D.pass_dep_dirty = 0;
    D.pass_dep_sampled = 0;
    D.pass_extent = (VkExtent2D){rw, rh};
}

static void ensure_pass(Target* const* col, const u32* slice, const ImgUse* col_use,
                        Target* dep, ImgUse dep_use, const TexBind* tb, int ntb, int tb_same_pass_ok,
                        VkClearAttachment* load_clear, VkPipeline pipe) {
    u8 cs = 0, cw = 0;
    for (int i = 0; i < 8; i++) {
        if (!col[i]) continue;
        cw |= (u8)(1u << i);
        if (col_use[i] == IMG_COLOR_GENERAL) cs |= (u8)(1u << i);
    }
    int dsd = dep && dep_use == IMG_DEPTH_GENERAL;
    int dss = dsd;
    int dw = dep && (dep_use == IMG_DEPTH_ATT || dep_use == IMG_DEPTH_ATT_S_RO || dep_use == IMG_DEPTH_GENERAL);
    int sw = dep && (dep_use == IMG_DEPTH_ATT || dep_use == IMG_DEPTH_RO_S_ATT || dep_use == IMG_DEPTH_GENERAL);
    ensure_pass_ex(col, slice, col_use, dep, dep_use, tb, ntb, tb_same_pass_ok, load_clear, pipe,
                   cs, cw, dsd, dss, dw, sw);
}

static void compute_pass_use(Target* const col[8], u8 col_sampled_mask, Target* dep,
                             int dep_sampled_d, int dep_sampled_s, int depth_written, int stencil_written,
                             ImgUse want_col_use[8], ImgUse* want_dep_use_out) {
    if (__builtin_expect((col_sampled_mask | D.pass_col_general_mask) == 0, 1)) {
        memset(want_col_use, 0, 8 * sizeof want_col_use[0]);  // IMG_COLOR_ATT == 0
    } else {
        for (int i = 0; i < 8; i++) {
            if (col_sampled_mask & (1u << i)) want_col_use[i] = IMG_COLOR_GENERAL;
            else if (col[i] && D.rendering && D.pass_color[i] == col[i] && D.pass_col_use[i] == IMG_COLOR_GENERAL &&
                     !(D.pass_col_sampled_mask & (1u << i)))
                want_col_use[i] = IMG_COLOR_GENERAL;
            else want_col_use[i] = IMG_COLOR_ATT;
        }
    }
    ImgUse want_dep_use = IMG_DEPTH_ATT;
    if (dep) {
        if (dep_sampled_d || dep_sampled_s) {
            if ((dep_sampled_d && depth_written) || (dep_sampled_s && stencil_written))
                want_dep_use = IMG_DEPTH_GENERAL;
            else if (D.rendering && D.pass_depth == dep && D.pass_dep_use == IMG_DEPTH_GENERAL)
                want_dep_use = IMG_DEPTH_GENERAL;
            else if (!depth_written && !stencil_written) {
                if (D.rendering && D.pass_depth == dep && D.pass_dep_use == IMG_DEPTH_RO_S_ATT && !dep_sampled_s)
                    want_dep_use = IMG_DEPTH_RO_S_ATT;
                else if (D.rendering && D.pass_depth == dep && D.pass_dep_use == IMG_DEPTH_ATT_S_RO && !dep_sampled_d)
                    want_dep_use = IMG_DEPTH_ATT_S_RO;
                else
                    want_dep_use = IMG_DEPTH_RO;
            } else if (!depth_written && stencil_written)
                want_dep_use = IMG_DEPTH_RO_S_ATT;
            else
                want_dep_use = IMG_DEPTH_ATT_S_RO;
        } else if (D.rendering && D.pass_depth == dep) {
            // Stay in the active pass's compatible read-only or GENERAL depth layout instead of
            // ping-ponging back to DEPTH_STENCIL_ATTACHMENT_OPTIMAL on non-sampling draws.
            // If this pass already sampled depth/stencil and the next draw writes that aspect,
            // a WAR pass break is required anyway, so leave IMG_DEPTH_GENERAL cleanly.
            if (D.pass_dep_use == IMG_DEPTH_RO && !depth_written && !stencil_written)
                want_dep_use = IMG_DEPTH_RO;
            else if (D.pass_dep_use == IMG_DEPTH_RO_S_ATT && !depth_written)
                want_dep_use = IMG_DEPTH_RO_S_ATT;
            else if (D.pass_dep_use == IMG_DEPTH_ATT_S_RO && !stencil_written)
                want_dep_use = IMG_DEPTH_ATT_S_RO;
            else if (D.pass_dep_use == IMG_DEPTH_GENERAL &&
                     !((depth_written && (D.pass_dep_sampled & 1u)) || (stencil_written && (D.pass_dep_sampled & 2u))))
                want_dep_use = IMG_DEPTH_GENERAL;
        } else if (D.layout_opt_ok) {
            if (!depth_written && !stencil_written &&
                dep->state.layout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL) {
                want_dep_use = IMG_DEPTH_RO;
            } else if (!depth_written && D.sep_ds_layout_ok &&
                       (dep->state.layout == VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL ||
                        (stencil_written && dep->state.layout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL))) {
                want_dep_use = IMG_DEPTH_RO_S_ATT;
            } else if (!stencil_written && D.sep_ds_layout_ok &&
                       dep->state.layout == VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_STENCIL_READ_ONLY_OPTIMAL) {
                want_dep_use = IMG_DEPTH_ATT_S_RO;
            }
        }
    }
    *want_dep_use_out = want_dep_use;
}

// GCN stencil ops:
//   0=KEEP, 1=ZERO, 2=ONES, 3=REPLACE_TEST, 4=REPLACE_OP,
//   5=ADD_CLAMP, 6=SUB_CLAMP, 7=INVERT, 8=ADD_WRAP, 9=SUB_WRAP,
//   10=AND, 11=OR, 12=XOR, 13=NAND, 14=NOR, 15=XNOR (bitwise logic ops).
// Core Vulkan has no bitwise logic stencil ops (10..15), so they are guarded to KEEP.
// Vulkan shares one reference register between stencil test (TEST_VAL) and REPLACE; when
// REPLACE_OP writes 0, VK_STENCIL_OP_ZERO preserves TEST_VAL exactly without needing OP_VAL.
static VkStencilOp stencil_op(u32 op, u32 refmask) {
    switch (op & 15u) {
    case 1: return VK_STENCIL_OP_ZERO;
    case 2: return VK_STENCIL_OP_REPLACE;
    case 3: return VK_STENCIL_OP_REPLACE;
    case 4: return (refmask >> 24) == 0 ? VK_STENCIL_OP_ZERO : VK_STENCIL_OP_REPLACE;
    case 5: return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
    case 6: return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
    case 7: return VK_STENCIL_OP_INVERT;
    case 8: return VK_STENCIL_OP_INCREMENT_AND_WRAP;
    case 9: return VK_STENCIL_OP_DECREMENT_AND_WRAP;
    case 10: case 11: case 12: case 13: case 14: case 15: {
        // GCN logic stencil ops have no Vulkan equivalent; keep stencil intact rather than corrupting.
        static int warned_logic;
        if (!warned_logic++) d1_log("[draw] unsupported GCN logic stencil op %u (guarded to KEEP)", op & 15u);
        return VK_STENCIL_OP_KEEP;
    }
    default: return VK_STENCIL_OP_KEEP;
    }
}

// Compute the Vulkan stencil reference for one face without corrupting TEST_VAL:
// - If write mask is 0, no stencil op writes anything, so always use TEST_VAL.
// - Only inspect reachable ops (fail if cmp != ALWAYS, zpass if cmp != NEVER, zfail if cmp != NEVER && depth_test).
// - Only substitute OP_VAL (for non-zero REPLACE_OP) or 0xff (for ONES) when the stencil
//   comparison does not depend on TEST_VAL (NEVER=0 or ALWAYS=7), so real comparisons
//   (LESS/EQUAL/LEQUAL/GREATER/NOTEQUAL/GEQUAL) never have TEST_VAL overwritten by OP_VAL.
static u32 stencil_ref(u32 ops, u32 refmask, u32 cmp, int depth_test) {
    u32 test_val = refmask & 0xffu;
    u32 wmask = (refmask >> 16) & 0xffu;
    if (!wmask) return test_val;
    cmp &= 7u;
    if (cmp != VK_COMPARE_OP_NEVER && cmp != VK_COMPARE_OP_ALWAYS) return test_val;
    u32 op_fail = ops & 15u;
    u32 op_zpass = (ops >> 4) & 15u;
    u32 op_zfail = (ops >> 8) & 15u;
    u32 op_val = refmask >> 24;
    if (cmp == VK_COMPARE_OP_NEVER) {
        if (op_fail == 4 && op_val != 0) return op_val;
        if (op_fail == 2) return 0xffu;
        return test_val;
    }
    // cmp == VK_COMPARE_OP_ALWAYS: fail is unreachable; zpass (and zfail if depth_test) are reachable.
    if (op_zpass == 4 && op_val != 0) return op_val;
    if (op_zpass == 2) return 0xffu;
    if (depth_test) {
        if (op_zfail == 4 && op_val != 0) return op_val;
        if (op_zfail == 2) return 0xffu;
    }
    return test_val;
}

// D1_FLAT_CHECK=1 (diagnostic): keep making the old per-dump table copies as well, and log where a
// draw's flattened values differ from what the old way would have given the shader.
static int flat_check(void) {
    static int on = -1;
    if (on < 0) on = getenv("D1_FLAT_CHECK") != NULL;
    return on;
}
// a guest address as the old way's shaders saw it: our shadow copies, else game memory
static int old_read(u64 a, void* out, u64 len) {
    if (a >= SHADOW_VA && a + len <= SHADOW_VA + SHADOW_SIZE) { memcpy(out, D.sh_map + (a - SHADOW_VA), len); return 1; }
    if (!d1_mem_valid(a, len)) return 0;
    memcpy(out, (const void*)(uintptr_t)a, len);
    return 1;
}
static void flat_compare(const ShaderEnt* e, const u32* blk, const u32* olduser, const char* sn) {
    static int logged;
    if (logged >= 60) return;
    for (int i = 0; i < e->nflat && logged < 60; i++) {
        const GcnFlat* f = &e->flat[i];
        u64 p = olduser[f->ref.user] | (u64)(olduser[f->ref.user + 1] & 0xff) << 32;
        if (f->ref.user + 1 < 16 && (olduser[f->ref.user + 1] >> 8)) p = olduser[f->ref.user] | (u64)olduser[f->ref.user + 1] << 32;
        int ok = 1;
        for (int l = 0; l + 1 < f->ref.nlevels && ok; l++) {
            u64 pv = 0;
            ok = old_read(p + f->ref.offs[l], &pv, 8);
            p = pv & 0xffffffffffull;
        }
        u32 old[64];
        u32 n = f->dwords < 64 ? f->dwords : 64;
        if (!ok || !old_read(p + f->ref.offs[f->ref.nlevels - 1], old, n * 4ull)) continue;
        for (u32 k = 0; k < n; k++) {
            if (old[k] == blk[f->at + k]) continue;
            // a snapped buffer descriptor points at a different copy in each way: compare the data
            if ((k & 3) == 0 && k + 3 < n) {
                u64 ob = old[k] | (u64)(old[k + 1] & 0xffff) << 32, fb = blk[f->at + k] | (u64)(blk[f->at + k + 1] & 0xffff) << 32;
                u32 od[4], fd[4];
                if (ob >= SHADOW_VA && fb >= SHADOW_VA && old_read(ob, od, 16) && old_read(fb, fd, 16) && !memcmp(od, fd, 16) &&
                    old[k + 2] == blk[f->at + k + 2] && old[k + 3] == blk[f->at + k + 3]) { k += 3; continue; }
            }
            logged++;
            d1_log("[flatcheck] %s 0x%010lx (%s) entry %d (user s%d, %d levels, last offset 0x%x, %u dwords) dword %u: flattened %08x, old way %08x"
                   " (old-way user data %08x %08x)",
                   sn, e->addr, e->canon ? "shared" : "own", i, f->ref.user, f->ref.nlevels, f->ref.offs[f->ref.nlevels - 1], f->dwords, k,
                   blk[f->at + k], old[k], olduser[f->ref.user], olduser[f->ref.user + 1]);
            break;
        }
    }
}
int d1_draw_flatten(void) {
    static int env = -1;
    if (env < 0) {
        env = getenv("D1_NO_FLATTEN") == NULL;
        if (!env) d1_log("[draw] D1_NO_FLATTEN: shaders read descriptor tables from game memory (old way)");
    }
    return env && D.sh_ok;
}
int d1_draw_direct_flat(void) {
    static int env = -1;
    if (env < 0) {
        env = getenv("D1_NO_DIRECT_FLAT") == NULL;
        if (!env) d1_log("[draw] D1_NO_DIRECT_FLAT: flattened loads walk the page table (old way)");
    }
    return env && d1_draw_flatten() && D.sh_dev != 0;
}
int d1_draw_direct_vsharp(void) {
    static int env = -1;
    if (env < 0) {
        env = getenv("D1_NO_DIRECT_VSHARP") == NULL;
        if (!env) d1_log("[draw] D1_NO_DIRECT_VSHARP: V# buffer loads walk the page table (old way)");
    }
    return env && !flat_check();
}
// The per-draw block of a stage's flattened loads (GcnFlat): read now, as the command processor
// sees memory at this point. Returns its guest address (0 if the shader has none).
// Keep the probe (two short tags and replacement order) separate from the
// full keys and dependencies. On a miss only the selected way is touched.
// The tag is only a filter: shader and raw contents must still match exactly.
#define FC_BUCKETS 2048
#define FC_WAYS 2
typedef struct {
    const ShaderEnt* e;
    u64 ga, dgen, vgen, dma_gen, sgen;
    u32 raw;
    u16 ndma;
    u8 dumped, nwb;
} FcEnt;
// One CPU mirror for the recording batch. Every published key consumes
// at least as many bytes in this batch's shadow slot. Never read the
// GPU mapping (which may be uncached) to compare keys, even without V#s.
static _Alignas(64) u32 g_fc_raw[SLOT_SHADOW / sizeof(u32)];
static u32 g_fc_dwords;
static u64 g_fc_batch;
_Static_assert(MAX_DMA <= UINT16_MAX && WB_WATCH_MAX <= UINT8_MAX, "flat dependency counts fit");
// Assign slots sequentially on first use. Each bucket keeps its slots until
// the batch ends, including a failed fill. Slot zero means unallocated.
_Static_assert(FC_BUCKETS * FC_WAYS <= UINT16_MAX, "flat slots fit");
static _Alignas(64) FcEnt g_fc[FC_BUCKETS * FC_WAYS + 1];
static u32 g_fc_count;
typedef struct { u16 tag, slot; } FcWay;
static FcWay g_fc_index[FC_BUCKETS][FC_WAYS];
static u32 g_flat_tmp[4096];
static u64 g_flat_reuse;

// Every set is immutable until its batch retires. Keep the complete index for
// the recording batch so alternating materials never evict each other. Only
// the Vulkan sets themselves outlive recording, in their fence-owned pool.
typedef struct {
    union { VkImageView view; VkSampler sampler; };
    VkImageLayout layout;
    u16 binding, type;
} DsBinding;
_Static_assert(sizeof(DsBinding) == 16, "descriptor keys must have no padding");
typedef struct {
    u64 hash;
    VkDescriptorSet set;
    u32 first;
    u16 nw, next;
} DsCacheEnt;
#define DS_BUCKETS 4096
_Static_assert(MAX_SETS <= UINT16_MAX, "descriptor chains use one-based indices");
static struct {
    u16 head[DS_BUCKETS];
    DsCacheEnt entries[MAX_SETS];
    // Append just the bindings used, without touching unused per-set capacity.
    DsBinding keys[MAX_SETS * BIND_COUNT];
    u32 used;
} g_ds;

static inline u64 hash_desc_set(int nw, const DsBinding* key) {
    // Independent accumulators for handles and binding metadata.
    u64 h = 0xcbf29ce484222325ull ^ (u64)nw, meta = 0;
    for (int i = 0; i < nw; i++) {
        u64 words[2];
        memcpy(words, &key[i], sizeof words);
        meta = (meta ^ words[1]) * 0x100000001b3ull;
        h = (h ^ words[0]) * 0x100000001b3ull;
    }
    h ^= meta;
    // Mix aligned Vulkan handles into the bucket bits, even for one binding.
    h = (h ^ (h >> 33)) * 0xff51afd7ed558ccdull;
    return h ^ (h >> 33);
}

static VkDescriptorSet descriptor_set(int nw, const DsBinding* key) {
    Slot* sl = &D.slot[D.cur];
    if (!sl->ds_used) {
        memset(g_ds.head, 0, sizeof g_ds.head);
        g_ds.used = 0;
    }
    u64 h = hash_desc_set(nw, key);
    u16* head = &g_ds.head[h & (DS_BUCKETS - 1)];
    size_t bytes = (size_t)nw * sizeof *key;
    for (u16 i = *head; i; ) {
        const DsCacheEnt* e = &g_ds.entries[i - 1];
        if (e->hash == h && e->nw == nw && !memcmp(g_ds.keys + e->first, key, bytes)) {
            D.ds_reuse++;
            return e->set;
        }
        i = e->next;
    }
    if (sl->ds_used >= MAX_SETS) return VK_NULL_HANDLE;
    VkDescriptorSet set;
    VkDescriptorSetAllocateInfo dai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, NULL, sl->dpool, 1, &D.dsl};
    if (vkAllocateDescriptorSets(D.dev, &dai, &set)) return VK_NULL_HANDLE;
    VkDescriptorImageInfo ii[BIND_COUNT];
    VkWriteDescriptorSet wr[BIND_COUNT];
    for (int i = 0; i < nw; i++) {
        const DsBinding* b = &key[i];
        ii[i] = b->type == VK_DESCRIPTOR_TYPE_SAMPLER
              ? (VkDescriptorImageInfo){.sampler = b->sampler}
              : (VkDescriptorImageInfo){.imageView = b->view, .imageLayout = b->layout};
        wr[i] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, set, b->binding,
                                      0, 1, b->type, &ii[i], NULL, NULL};
    }
    if (nw) vkUpdateDescriptorSets(D.dev, (u32)nw, wr, 0, NULL);
    DsCacheEnt* e = &g_ds.entries[sl->ds_used];
    *e = (DsCacheEnt){h, set, g_ds.used, (u16)nw, *head};
    memcpy(g_ds.keys + g_ds.used, key, bytes);
    g_ds.used += nw;
    *head = (u16)++sl->ds_used;
    D.ds_new++;
    return set;
}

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
// A nonzero write mask alone cannot change stencil when all ops KEEP.
// Use final dynamic state, including masked clears implemented as draws.
static VkImageAspectFlags draw_ds_aspects(const DynState* n) {
    VkImageAspectFlags changed = n->dwe ? VK_IMAGE_ASPECT_DEPTH_BIT : 0;
    if (n->sten) {
        for (int f = 0; f < 2; f++)
            if (n->wmask[f] && (n->sop[f][0] != VK_STENCIL_OP_KEEP || n->sop[f][1] != VK_STENCIL_OP_KEEP ||
                                n->sop[f][2] != VK_STENCIL_OP_KEEP)) changed |= VK_IMAGE_ASPECT_STENCIL_BIT;
    }
    return changed;
}

static void dyn_apply(const DynState* n) {
    DynState* o = &g_dyn;
    int all = !g_dyn_ok;
    u64 before = g_dyn_sets;
    if (all || memcmp(&o->vp, &n->vp, sizeof n->vp)) { vkCmdSetViewport(D.cb, 0, 1, &n->vp); o->vp = n->vp; g_dyn_sets++; }
    if (all || memcmp(&o->sc, &n->sc, sizeof n->sc)) { vkCmdSetScissor(D.cb, 0, 1, &n->sc); o->sc = n->sc; g_dyn_sets++; }
    if (all || o->cull != n->cull) { vkCmdSetCullMode(D.cb, n->cull); o->cull = n->cull; g_dyn_sets++; }
    if (all || o->front != n->front) { vkCmdSetFrontFace(D.cb, (VkFrontFace)n->front); o->front = n->front; g_dyn_sets++; }
    if (all || o->topo != n->topo) { vkCmdSetPrimitiveTopology(D.cb, (VkPrimitiveTopology)n->topo); o->topo = n->topo; g_dyn_sets++; }
    if (all || o->restart != n->restart) { vkCmdSetPrimitiveRestartEnable(D.cb, n->restart); o->restart = n->restart; g_dyn_sets++; }
    if (all || o->dte != n->dte) { vkCmdSetDepthTestEnable(D.cb, n->dte); o->dte = n->dte; g_dyn_sets++; }
    if (all || o->dwe != n->dwe) { vkCmdSetDepthWriteEnable(D.cb, n->dwe); o->dwe = n->dwe; g_dyn_sets++; }
    if (all || (n->dte && o->dcop != n->dcop)) { vkCmdSetDepthCompareOp(D.cb, (VkCompareOp)n->dcop); o->dcop = n->dcop; g_dyn_sets++; }
    if (D.depth_bounds_ok) {
        if (all || o->dbt != n->dbt) { vkCmdSetDepthBoundsTestEnable(D.cb, n->dbt); o->dbt = n->dbt; g_dyn_sets++; }
        if (n->dbt && (all || o->dlo != n->dlo || o->dhi != n->dhi)) {
            vkCmdSetDepthBounds(D.cb, n->dlo, n->dhi);
            o->dlo = n->dlo; o->dhi = n->dhi;
            g_dyn_sets++;
        }
    }
    if (all || o->bias[0] != n->bias[0] || o->bias[1] != n->bias[1] || o->bias[2] != n->bias[2]) {
        vkCmdSetDepthBias(D.cb, n->bias[0], n->bias[1], n->bias[2]);
        o->bias[0] = n->bias[0]; o->bias[1] = n->bias[1]; o->bias[2] = n->bias[2];
        g_dyn_sets++;
    }
    if (all || memcmp(o->blend_const, n->blend_const, sizeof n->blend_const)) {
        vkCmdSetBlendConstants(D.cb, n->blend_const);
        memcpy(o->blend_const, n->blend_const, sizeof n->blend_const);
        g_dyn_sets++;
    }
    if (all || o->sten != n->sten) { vkCmdSetStencilTestEnable(D.cb, n->sten); o->sten = n->sten; g_dyn_sets++; }
    // Skip redundant stencil state updates while stencil test is disabled (still initialized on
    // the first draw of each batch so all dynamic states are defined in the command buffer).
    if (all || n->sten) {
        for (int f = 0; f < 2; f++) {
            VkStencilFaceFlags face = f ? VK_STENCIL_FACE_BACK_BIT : VK_STENCIL_FACE_FRONT_BIT;
            if (all || memcmp(o->sop[f], n->sop[f], sizeof n->sop[f])) {
                vkCmdSetStencilOp(D.cb, face, n->sop[f][0], n->sop[f][1], n->sop[f][2], (VkCompareOp)n->sop[f][3]);
                memcpy(o->sop[f], n->sop[f], sizeof n->sop[f]);
                g_dyn_sets++;
            }
            if (all || o->cmask[f] != n->cmask[f]) { vkCmdSetStencilCompareMask(D.cb, face, n->cmask[f]); o->cmask[f] = n->cmask[f]; g_dyn_sets++; }
            if (all || o->wmask[f] != n->wmask[f]) { vkCmdSetStencilWriteMask(D.cb, face, n->wmask[f]); o->wmask[f] = n->wmask[f]; g_dyn_sets++; }
            if (all || o->ref[f] != n->ref[f]) { vkCmdSetStencilReference(D.cb, face, n->ref[f]); o->ref[f] = n->ref[f]; g_dyn_sets++; }
        }
    }
    g_dyn_ok = 1;
    if (g_dyn_sets == before) g_dyn_skips++;
}

static inline void record_draw(VkPipeline pipe, VkDescriptorSet set, const void* push, u32 push_size,
                               const DynState* state, int indexed, VkBuffer ibuf, u64 ioff,
                               VkIndexType itype, u32 count, u32 inst) {
    if (pipe != D.last_pipe) {
        vkCmdBindPipeline(D.cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
        D.last_pipe = pipe;
    }
    if (set != D.last_bound_set) {
        vkCmdBindDescriptorSets(D.cb, VK_PIPELINE_BIND_POINT_GRAPHICS, D.pl, 0, 1, &set, 0, NULL);
        D.last_bound_set = set;
    }
    vkCmdPushConstants(D.cb, D.pl, VK_SHADER_STAGE_ALL_GRAPHICS, 0, push_size, push);
    dyn_apply(state);
    if (indexed) {
        if (ibuf != D.last_ibuf || ioff != D.last_ioff || itype != D.last_itype) {
            vkCmdBindIndexBuffer(D.cb, ibuf, ioff, itype);
            D.last_ibuf = ibuf; D.last_ioff = ioff; D.last_itype = itype;
        }
        vkCmdDrawIndexed(D.cb, count, inst, 0, 0, 0);
    } else {
        vkCmdDraw(D.cb, count, inst, 0, 0);
    }
}

// Once a pipeline misses, continue preparing draws in the same rendering
// instance so independent compiles can overlap. Snapshot only the final
// Vulkan arguments. Descriptors and buffers belong to this batch, and no
// guest pointers, transient register arrays or table slots survive a draw.
// Always replay in issue order, including intervening cache hits.
typedef struct {
    VkPipeline pipe;
    PipeKey key;
    const ShaderEnt *vm, *pm;
    VkDescriptorSet set;
    u32 push_size;
    u32 push[GCN_PUSH_CROP_SIZE / 4];
    DynState state;
    int indexed;
    VkBuffer ibuf;
    u64 ioff;
    VkIndexType itype;
    u32 count, inst;
} QueuedDraw;
static QueuedDraw draw_queue[DRAW_QUEUE_CAP];
_Static_assert(sizeof draw_queue <= 1024 * 1024, "deferred draw storage exceeds 1 MiB");
static u64 deferred_draws, deferred_groups, deferred_multi;
static unsigned queue_checked;
static u64 queue_extended_at;
static _Atomic u64 extended_groups, extended_draws, extended_jobs, extended_ns, extended_full;

// A fixed-size drain can block just before a second independent miss in
// the same pass. Continue only while a job is unfinished, checking again
// once per chunk. A ready prefix stays ready until the renderer drains it.
// The flag is advisory only: pipe_join still publishes results under g_pj_m.
static int queue_in_flight(void) {
    for (; queue_checked < queued_draws; queue_checked++) {
        const QueuedDraw* q = &draw_queue[queue_checked];
        if (q->pipe) continue;
        struct PipeJob* j = pipe_slot(&q->key, key_hash(&q->key))->job;
        if (j && !atomic_load_explicit(&j->done, memory_order_relaxed)) return 1;
    }
    return 0;
}

static void drain_draws(void) {
    int prefix = pass_start.pending;
    begin_pending_pass();
    unsigned jobs = 0;
    if (queue_extended_at) {
        draw_count(&extended_groups, 1);
        draw_count(&extended_draws, queued_draws - DRAW_QUEUE_STEP);
        draw_count(&extended_ns, now_ns() - queue_extended_at);
        if (queued_draws == DRAW_QUEUE_CAP) draw_count(&extended_full, 1);
        queue_extended_at = 0;
    }
    for (unsigned i = 0; i < queued_draws; i++) {
        QueuedDraw* q = &draw_queue[i];
        VkPipeline pipe = q->pipe;
        if (!pipe) {
            struct PipeEnt* slot = pipe_slot(&q->key, key_hash(&q->key));
            jobs += slot->job != NULL;
            if (i >= DRAW_QUEUE_STEP && slot->job) draw_count(&extended_jobs, 1);
            pipe = pipe_resolve(slot, q->vm, q->pm);
            if (!pipe) { skip("pipeline"); continue; }
        }
        record_draw(pipe, q->set, q->push, q->push_size, &q->state,
                    q->indexed, q->ibuf, q->ioff, q->itype, q->count, q->inst);
    }
    if (prefix) D.pass_prefix_draws += queued_draws;
    else {
        deferred_draws += queued_draws;
        deferred_groups++;
        deferred_multi += jobs > 1;
    }
    queue_checked = queued_draws = 0;
}

__attribute__((noinline))
static void queue_draw(VkPipeline pipe, const struct PipeEnt* pending, const ShaderEnt* vm, const ShaderEnt* pm,
                       VkDescriptorSet set, const void* push, u32 push_size, const DynState* state,
                       int indexed, VkBuffer ibuf, u64 ioff, VkIndexType itype, u32 count, u32 inst) {
    QueuedDraw* q = &draw_queue[queued_draws++];
    q->pipe = pipe;
    if (pending) {
        q->key = pending->key;
        q->vm = vm;
        q->pm = pm;
    }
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
    if (!(queued_draws % DRAW_QUEUE_STEP)) {
        if (queued_draws == DRAW_QUEUE_CAP || !queue_in_flight()) drain_draws();
        else if (queued_draws == DRAW_QUEUE_STEP) queue_extended_at = now_ns();
    }
}

static inline int flat_mem_valid_cached(u64 addr, u64 len, u64* last_pg_base) {
    // Fast path: [addr, addr+len) lies inside the previously validated 16 KiB page.
    // last_pg_base is initialized to D1_GPU_VA_LIMIT (always >= D1_GPU_PAGE, never valid), and only
    // set for non-zero valid pages (p0 >= 1), so unsigned wrap rejects any addr < last_pg_base.
    if (__builtin_expect(addr < D1_GPU_VA_LIMIT && len <= D1_GPU_PAGE && (addr - *last_pg_base) <= (D1_GPU_PAGE - len), 1))
        return 1;
    u64 end = addr + len;
    u64 last = len ? end - 1 : addr;
    if (__builtin_expect(addr != 0 && end >= addr && last < D1_GPU_VA_LIMIT, 1)) {
        u64 p0 = addr >> D1_GPU_PAGE_SHIFT;
        if (__builtin_expect(p0 == (last >> D1_GPU_PAGE_SHIFT), 1)) {
            u64 w = __atomic_load_n(&d1_valid_bitmap[p0 >> 6], __ATOMIC_RELAXED);
            if (__builtin_expect((w >> (p0 & 63)) & 1, 1)) {
                if (p0) *last_pg_base = p0 << D1_GPU_PAGE_SHIFT;
                return 1;
            }
        }
    }
    return d1_mem_valid(addr, len);
}

static inline u64 hash_dwords(const u32* p, u32 dwords) {
    const u64 mul = 0x100000001b3ull;
    u64 h0 = 0xcbf29ce484222325ull ^ ((u64)dwords * 0x9E3779B97F4A7C15ull);
    u64 h1 = 0x9E3779B97F4A7C15ull ^ ((u64)dwords * mul);
    u64 h2 = 0xbf58476d1ce4e5b9ull ^ ((u64)dwords * mul);
    u64 h3 = 0x94d049bb133111ebull ^ ((u64)dwords * mul);
    u32 i = 0;
    for (; i + 8 <= dwords; i += 8) {
        u64 w0, w1, w2, w3;
        memcpy(&w0, p + i, 8);
        memcpy(&w1, p + i + 2, 8);
        memcpy(&w2, p + i + 4, 8);
        memcpy(&w3, p + i + 6, 8);
        h0 = (h0 ^ w0) * mul;
        h1 = (h1 ^ w1) * mul;
        h2 = (h2 ^ w2) * mul;
        h3 = (h3 ^ w3) * mul;
    }
    u64 h = ((h0 ^ (h1 >> 17)) ^ ((h2 << 13) ^ (h3 >> 29))) * mul;
    for (; i + 2 <= dwords; i += 2) {
        u64 w;
        memcpy(&w, p + i, 8);
        h = (h ^ w) * mul;
    }
    if (i < dwords) h = (h ^ (u64)p[i]) * mul;
    return h ^ (h >> 33);
}

// Translated loads are immutable and shared by shader variants. Only cache
// layout metadata. Resolve user SGPRs, mapping validity and guest bytes anew.
typedef struct {
    const GcnFlat* loads;
    int count, user;
    u32 lo, span;
    int packed, depth;
} FlatPlan;
static FlatPlan g_flat_plan[512];

static __attribute__((noinline)) void flat_plan_build(FlatPlan* p, const ShaderEnt* e) {
    const GcnFlat* f = e->flat;
    *p = (FlatPlan){.loads = f, .count = e->nflat, .user = -1};
    int depth = f->ref.nlevels - 1;
    u32 first = f->ref.offs[depth], lo = first;
    u64 hi = 0;
    int packed = 1;
    for (int i = 0; i < e->nflat; i++) {
        const GcnRef* r = &f[i].ref;
        if (r->nlevels != f->ref.nlevels || r->user != f->ref.user) return;
        for (int l = 0; l < depth; l++)
            if (r->offs[l] != f->ref.offs[l]) return;
        u64 a = r->offs[depth], b = a + 4ull * f[i].dwords;
        if (a < lo) lo = a;
        if (b > hi) hi = b;
        if (a != first + 4ull * f[i].at) packed = 0;
    }
    if (hi - lo > D1_GPU_PAGE) return;
    p->user = f->ref.user;
    p->lo = lo;
    p->span = hi - lo;
    p->packed = packed && hi - lo == e->flat_dwords * 4ull;
    p->depth = depth;
}

static __attribute__((noinline)) void flat_gather(const ShaderEnt* e, const u32* user, u32* blk) {
    u64 dma_lo = D.ndma ? D.dma_lo : ~0ull;
    u64 dma_hi = D.ndma ? D.dma_hi : 0;
    int has_wb = g_nwb_watch != 0;
    u64 wb_lo = has_wb ? g_wb_lo : 0;
    u64 wb_hi = has_wb ? g_wb_hi : 0;
    // Cache the last resolved 1-level / multi-level pointer and last validated 16 KiB page base
    int last_u1 = -1;
    u64 last_p1 = 0;
    int last_user = -1, last_nl = 0;
    u32 last_o0 = 0, last_o1 = 0;
    u64 last_p = 0, last_pg_base = D1_GPU_VA_LIMIT;
    int last_ok = 0;
    for (int i = 0; i < e->nflat; i++) {
        const GcnFlat* f = &e->flat[i];
        u32* out = blk + f->at;
        u64 a;
        int ok = 1;
        if (__builtin_expect(f->ref.nlevels == 1, 1)) {
            int ru = f->ref.user;
            u64 p;
            if (__builtin_expect(ru == last_u1, 1)) {
                p = last_p1;
            } else {
                p = (u64)user[ru] | ((u64)(user[ru + 1] & 0xffu) << 32);
                last_u1 = ru;
                last_p1 = p;
            }
            a = p + f->ref.offs[0];
        } else {
            int nl = f->ref.nlevels;
            u64 p;
            if (f->ref.user == last_user && nl == last_nl && f->ref.offs[0] == last_o0 &&
                (nl < 3 || f->ref.offs[1] == last_o1)) {
                p = last_p;
                ok = last_ok;
            } else {
                p = (u64)user[f->ref.user] | ((u64)(user[f->ref.user + 1] & 0xffu) << 32);
                for (int l = 0; l + 1 < nl && ok; l++) {
                    u64 pa = p + f->ref.offs[l], pv = 0;
                    if (!(ok = flat_mem_valid_cached(pa, 8, &last_pg_base))) break;
                    if (__builtin_expect(pa < dma_hi && pa + 8ull > dma_lo, 0)) dma_read_locked(pa, &pv, 8);
                    else memcpy(&pv, (const void*)(uintptr_t)pa, 8);
                    p = pv & 0xffffffffffull;
                }
                last_user = f->ref.user; last_nl = nl;
                last_o0 = f->ref.offs[0]; last_o1 = nl >= 3 ? f->ref.offs[1] : 0;
                last_p = p; last_ok = ok;
            }
            a = p + f->ref.offs[nl - 1];
        }
        u64 flen = (u64)f->dwords * 4ull;
        if (__builtin_expect(ok && flat_mem_valid_cached(a, flen, &last_pg_base), 1)) {
            if (__builtin_expect(has_wb && a < wb_hi && a + flen > wb_lo, 0))
                wb_watch_hit(a, flen, 4);
            if (__builtin_expect(a < dma_hi && a + flen > dma_lo, 0)) {
                dma_read_locked(a, out, flen);
            } else {
                const void* src = (const void*)(uintptr_t)a;
                switch (f->dwords) {
                case 1: memcpy(out, src, 4); break;
                case 2: memcpy(out, src, 8); break;
                case 4: memcpy(out, src, 16); break;
                case 8: memcpy(out, src, 32); break;
                case 16: memcpy(out, src, 64); break;
                default: memcpy(out, src, flen); break;
                }
            }
        } else {
            memset(out, 0, flen);  // the GPU would have read the zero page
        }
    }
}

static inline int flat_read_table(const ShaderEnt* e, const u32* user, u32* blk) {
    FlatPlan* p = &g_flat_plan[((uintptr_t)e->flat * 0x9E3779B97F4A7C15ull) >> 55];
    if (__builtin_expect(p->loads != e->flat || p->count != e->nflat, 0)) flat_plan_build(p, e);
    if (p->user < 0) return 0;
    u64 base = user[p->user] | ((u64)(user[p->user + 1] & 0xffu) << 32);
    // All loads in this plan share the same pointer chain. Chase it once
    // on every call, falling back to the DMA-aware gather on any overlap.
    for (int l = 0; l < p->depth; l++) {
        u64 a = base + e->flat->ref.offs[l];
        if ((D.ndma && a < D.dma_hi && a + 8 > D.dma_lo) || !d1_mem_valid_inline(a, 8)) return 0;
        memcpy(&base, (const void*)(uintptr_t)a, 8);
        base &= 0xffffffffffull;
    }
    u64 a = base + p->lo, b = a + p->span;
    if ((D.ndma && a < D.dma_hi && b > D.dma_lo) ||
        (g_nwb_watch && a < g_wb_hi && b > g_wb_lo)) return 0;
    // A partially mapped span must still zero only the invalid loads.
    if (!d1_mem_valid_inline(a, p->span)) return 0;
    if (p->packed) {
        memcpy(blk, (const void*)(uintptr_t)a, p->span);
        return 1;
    }
    for (int i = 0; i < e->nflat; i++) {
        const GcnFlat* f = e->flat + i;
        const void* src = (const void*)(uintptr_t)(base + f->ref.offs[p->depth]);
        if (f->dwords == 4) memcpy(blk + f->at, src, 16);
        else memcpy(blk + f->at, src, f->dwords * 4u);
    }
    return 1;
}

// A previously static V# can become a dump target between two draws with
// identical descriptor words. Recheck only when a new dump could cover it.
static inline int flat_new_dump(const ShaderEnt* e, const u32* blk) {
    for (int i = 0; i < e->nvsh; i++) {
        const u32* v = blk + e->vsh[i];
        u64 base = v[0] | ((u64)(v[1] & 0xffffu) << 32);
        if (base >= g_dlo && base < g_dhi && dump_pbloom_maybe(base)) return 1;
    }
    return 0;
}

static u64 flat_fill(const ShaderEnt* e, const u32* user) {
    if (!e || !e->nflat || !D.sh_ok) return 0;
    u32 dwords = e->flat_dwords;
    if (dwords > 4096) return 0;
    u32 bytes = dwords * 4u;
    u32 need = (bytes + 63u) & ~63u;
    u64 batch = D.flushes + 1;
    if (g_fc_batch != batch) {
        g_fc_batch = batch;
        g_fc_dwords = g_fc_count = 0;
        memset(g_fc_index, 0, sizeof g_fc_index);
    }
    int do_vsh = e->nvsh && (g_nstreams || g_ndumps || D.vram_ok || g_nwb_watch || D.direct_vsharp_on);
    // A full slot can still hit an existing entry. Gather in scratch if
    // the next key would not fit, then check available space on a miss.
    int room = g_fc_dwords + dwords <= SLOT_SHADOW / sizeof(u32);
    u32* raw = g_fc_raw + g_fc_dwords;
    u32* blk = do_vsh || !room ? g_flat_tmp : raw;
    if (!flat_read_table(e, user, blk)) flat_gather(e, user, blk);
    u64 rh = hash_dwords(blk, dwords);
    u32 bi = (u32)((((uintptr_t)e ^ rh) * 0x9E3779B97F4A7C15ull) >> 53) & (FC_BUCKETS - 1);
    FcWay* idx = g_fc_index[bi];
    u16 tag = (u16)rh | 1u;  // zero marks an empty way
    u8 cur_wb = wb_watch_state_key();
    for (int w = 0; w < FC_WAYS; w++) {
        if (idx[w].tag != tag) continue;
        const FcEnt* ent = &g_fc[idx[w].slot];
        if (ent->e != e) continue;
        if (e->nvsh && (ent->dma_gen != D.dma_gen || ent->ndma != D.ndma ||
                        ent->sgen != g_stream_gen || ent->nwb != cur_wb ||
                        (ent->vgen && ent->vgen != g_vram_gen) ||
                        (ent->dgen != g_dump_gen && (ent->dumped || flat_new_dump(e, blk))))) continue;
        const void* ref = g_fc_raw + ent->raw;
        if (!memcmp(ref, blk, bytes)) {
            if (w) {
                FcWay tmp = idx[0];
                idx[0] = idx[1];
                idx[1] = tmp;
            }
            g_flat_reuse++;
            return ent->ga;
        }
    }

    if (!room || (u64)D.sh_off + need > D.sh_end) { D.flat_bad++; return 0; }
    u16 slot = idx[1].slot ? idx[1].slot : ++g_fc_count;
    FcEnt* ent = &g_fc[slot];
    idx[1] = (FcWay){0, slot};  // reserve the LRU slot, publish only after the final copy
    ent->e = e;
    ent->raw = g_fc_dwords;
    if (e->nvsh) {
        ent->sgen = g_stream_gen;
        ent->nwb = cur_wb;
        ent->dgen = g_dump_gen;
        ent->dma_gen = D.dma_gen;
        ent->ndma = D.ndma;
        ent->vgen = 0;
        ent->dumped = 0;
    }
    if (do_vsh) {
        memcpy(raw, blk, bytes);
        u64 before_d = D.dump_snaps;
        u64 before_v = D.vram_vb_hits, vgen = g_vram_gen;
        for (int i = 0; i < e->nvsh; i++) snap_vsharp_ex(blk + e->vsh[i], 1);
        ent->dumped = D.dump_snaps != before_d;
        if (D.vram_vb_hits != before_v) ent->vgen = vgen;
    }

    // Reserve shadow space AFTER snap_vsharp (which may allocate shadow copies for V# targets).
    if ((u64)D.sh_off + need > D.sh_end) { D.flat_bad++; return 0; }
    u64 ga = SHADOW_VA + D.sh_off;
    memcpy(D.sh_map + D.sh_off, blk, bytes);
    D.sh_off += need;
    g_fc_dwords += dwords;
    ent->ga = ga;
    idx[1] = idx[0];
    idx[0] = (FcWay){tag, slot};
    D.flat_fills++;
    D.flat_dwords_total += dwords;
    return ga;
}

// The fit shader produces a single RGBA32F transform. Its flattened V# and
// the resolve shader's user V# refer to different, immutable guest buffers.
// Replace only this draw's descriptor, never the guest data or cached blocks.
static int cascade_read(const u32* v, void* data, u32 bytes) {
    u64 addr = v[0] | ((u64)(v[1] & 0xffff) << 32);
    if ((v[3] >> 30) || ((v[1] >> 16) & 0x3fff) != 16 || v[2] != bytes / 16 ||
        !d1_mem_valid_inline(addr, bytes)) return 0;
    d1_draw_dma_read(addr, data, bytes);
    return 1;
}

static u64 cascade_copy(const void* data, u32 bytes) {
    u32 need = (bytes + 63u) & ~63u;
    if ((u64)D.sh_off + need > D.sh_end) return 0;
    u64 addr = SHADOW_VA + D.sh_off;
    memcpy(D.sh_map + D.sh_off, data, bytes);
    D.sh_off += need;
    return addr;
}

static int cascade_bind(u32* dst, const u32* src, const void* data, u32 bytes) {
    u64 addr = cascade_copy(data, bytes);
    if (!addr) return 0;
    memcpy(dst, src, 16);
    dst[0] = (u32)addr;
    dst[1] = (src[1] & 0xffff0000u) | (u32)(addr >> 32);
    return 1;
}

static void cascade_fit(const ShaderEnt* ps, const u32* user, u64* flat, float* quality) {
    if (!*flat || ps->nflat != 1 || ps->flat_dwords != 4 || ps->nvsh != 1 ||
        ps->vsh[0] || ps->nimages != 1 || ps->nsamplers != 1) return;
    DescCtx dc = {user};
    u32 v[8], local[4];
    D1CascadeFit fit;
    if (d1_desc_value(&dc, &ps->flat[0].ref, 4, v) || !cascade_read(v, &fit, sizeof fit)) return;
    u32 size = d1_cascade_size(&fit, D.sun.limit);
    if (!size) return;
    // Learn the whole chain at native size before changing any raster state.
    D.sun.pending = size;
    if (!D.sun.verified_addr || D.sun.size != size) return;
    if (D.sun.scale == 1 && ps->cascade != GCN_CASCADE_FIT) return;
    if (D.sun.scale == 2 || !fit.snap[0]) {
        d1_cascade_snap(&fit, size * D.sun.scale);
        if (!cascade_bind(local, v, &fit, sizeof fit)) { D.sun.pending = 0; return; }
        u64 copy = cascade_copy(local, sizeof local);
        if (!copy) { D.sun.pending = 0; return; }
        *flat = copy;
    }
    // Four log2 intervals per octave retain at least 84% of the fitted
    // linear resolution. Keep origin quantization at whole texels.
    if (ps->cascade == GCN_CASCADE_FIT) *quality = 4.0f;
}

static void cascade_resolve(const ShaderEnt* ps, const u32* user, u32* push, const TexBind* tb, int ntb, float* quality) {
    if (ps->nimages != 2 || ps->nsamplers || ntb < 2 ||
        !ps->images[0].load_only || !ps->images[1].load_only) return;
    // Bindings are ordered VS then PS. The first PS load reconstructs position
    // from scene depth, the second image supplies the nine shadow taps.
    Target* map = tb[ntb - 1].tg;
    if (!map || !map->depth || map->addr != D.sun.addr || map->w != map->h) return;
    D.sun.addr = 0;
    D.sun.scaled = 0;
    if (D.sun.scale == 1 && map->w != D.sun.size) return;
    for (u32 m = ps->user_vsharp_mask & 0x1fffu; m; m &= m - 1) {
        int i = __builtin_ctz(m);
        D1CascadeFilter filter;
        if (!cascade_read(user + i, &filter, sizeof filter) ||
            !d1_cascade_filter(&filter, D.sun.size, map->w)) continue;
        if (map->w != D.sun.size) {
            if (!cascade_bind(push + i, user + i, &filter, sizeof filter)) break;
            if (ps->cascade == GCN_CASCADE_PCF) {
                *quality = d1_cascade_footprint(&filter);
                if (*quality > 0 && !D.sun.wide++) d1_log("[shadow] adaptive 5x5 PCF enabled for coarse cascades");
            }
            if (!D.sun.resolves++)
                d1_log("[shadow] directional depth %u -> %u, snapped fit and matching PCF grid", D.sun.size, map->w);
        } else if (D.sun.scale == 1 && !D.sun.resolves++)
            d1_log("[shadow] directional depth %u, native PCF grid", map->w);
        D.sun.verified_addr = map->addr;
        return;
    }
    if (map->w != D.sun.size) {
        D.sun.limit = 0;
        d1_log("[shadow] unable to update PCF grid, reverting to native resolution");
    }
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
// stencil clear. When none are set and color targets exist, the depth attachment is untouched.
static inline int gcn_dep_needed(u32 dctl, u32 db_rc) {
    return ((dctl & 0xBu) != 0) || ((db_rc & 3u) != 0);
}

// Only called when no target resolved and allocation did not fail. Count
// each reason once per draw even when several MRT slots are unbound.
static void note_unbound_targets(const u32* ctx, u32 mask, int depth) {
    if (!mask && !depth) {
        draw_count(&D.disabled_draws, 1);
        return;
    }
    draw_count(&D.unbound_draws, 1);
    int format = 0, base = 0;
    for (u32 i = 0; mask; mask >>= 4, i++) {
        if (!(mask & 15)) continue;
        const u32* c = &ctx[0x318 + i * 0xf];
        if (!((c[4] >> 2) & 0x1f)) format = 1;
        else if (!c[0]) base = 1;
    }
    if (format) draw_count(&D.unbound_color_format, 1);
    if (base) draw_count(&D.unbound_color_base, 1);
    if (depth) {
        if (!(ctx[0x010] & 3)) draw_count(&D.unbound_depth_format, 1);
        else if (!ctx[0x012]) draw_count(&D.unbound_depth_base, 1);
    }
}

// A translated PS currently has read-only resources and only colour, depth
// and discard outputs (gcn_translate.c do_exp and the final OpKill). Preserve
// cutouts and depth exports. If the translator gains storage writes, sample
// masks or stencil exports, those must keep the fragment stage as well.
static int depth_only_without_ps(const ShaderEnt* ps, u32 color_attachments) {
    return ps && !color_attachments && ps->stage == GCN_STAGE_PS && ps->status == ST_OK &&
           !ps->writes_depth && !ps->emits_kill;
}

// DB_STENCIL_CONTROL encodes fail/pass/depth-fail in three nibbles per
// face. Only literal KEEP on every active face qualifies. A masked clear
// replaces these ops later. Preserve feedback and linear writeback boundaries.
static inline int stencil_keep_only(const Target* dep, u32 dctl, u32 ops, int sclear, int depth_written) {
    return D.readonly_stencil && !sclear && !depth_written && !(ops & ((dctl & 0x80) ? 0xffffffu : 0xfffu)) &&
           !g_cap_on && !D.nwb && !(D.rendering && D.pass_depth == dep && D.pass_dep_use == IMG_DEPTH_GENERAL);
}

static inline VkShaderModule base_module(ShaderEnt* shader, ShaderEnt* canonical) {
    if (!canonical->module) canonical->module = draw_module(canonical->spirv, canonical->spirv_words);
    shader->module = canonical->module;
    return canonical->module;
}

// Per-slot UV-crop eligibility (bit i = slot i has clamped addressing) and per-slot linear
// filtering mask from a stage's raw S# descriptors. One wrapping sampler no longer disables
// UV cropping for unrelated clamped texture slots in the same shader stage.
static u16 stage_crop_slot_mask(const u32 (*smp)[4], int nsmp, int nimg, u16* out_linear_mask) {
    u16 smp_clamp = 0, smp_linear = 0;
    int lim = nsmp < STAGE_MAX_RES ? nsmp : STAGE_MAX_RES;
    int all_clamp = 1, any_linear = 0;
    for (int i = 0; i < lim; i++) {
        u32 amu = smp[i][0] & 7u, amv = (smp[i][0] >> 3) & 7u;
        if (amu >= 2 && amv >= 2) smp_clamp |= (u16)(1u << i);
        else all_clamp = 0;
        u32 mag = (smp[i][2] >> 20) & 3u, min = (smp[i][2] >> 22) & 3u;
        if ((mag & 1u) || (min & 1u)) {
            smp_linear |= (u16)(1u << i);
            any_linear = 1;
        }
    }
    int ilim = nimg < STAGE_MAX_RES ? nimg : STAGE_MAX_RES;
    u16 img_mask = ilim >= 16 ? 0xFFFFu : (u16)((1u << ilim) - 1u);
    if (out_linear_mask) {
        if (lim == 0) *out_linear_mask = 0;
        else if (lim == 1) *out_linear_mask = any_linear ? img_mask : 0;
        else {
            u16 lm = smp_linear & img_mask;
            if (any_linear && ilim > lim) lm |= (u16)(img_mask & ~((1u << lim) - 1u));
            *out_linear_mask = lm;
        }
    }
    if (lim == 0 || all_clamp) return img_mask;
    if (lim == 1) return 0;
    return smp_clamp & img_mask;
}

// Only a sample of a render target can select a crop specialization. Check
// the already decoded descriptors without touching guest memory or changing
// texture state. Leave ambiguous draws on the normal post-binding path.
static int pipe_base_known(ShaderEnt* const stages[2], const u16 clamp_mask[2], const u32* const* images, int count) {
    if (!D.crop_uv_on) return 1;
    int index = 0;
    for (int s = 0; s < 2; s++) {
        const ShaderEnt* e = stages[s];
        if (!e) continue;
        const ShaderEnt* canonical = e->canon ? e->canon : e;
        if (e->nimages > count - index) return 0;
        if (clamp_mask[s] && !canonical->base_has_crop_uv) {
            for (int i = 0; i < e->nimages && i < 16; i++) {
                if (!((clamp_mask[s] >> i) & 1u)) continue;
                if (e->images[i].load_only) continue;
                const u32* t = images[index + i];
                u64 base = ((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8;
                const Target* tg = find_target(base);
                if (!tg) continue;
                if (e->images[i].type != 9 ||
                    !whole_target_sample(tg, (t[2] & 0x3fff) + 1, ((t[2] >> 14) & 0x3fff) + 1)) return 0;
            }
        }
        index += e->nimages;
    }
    return 1;
}

static VkPipeline pipe_prepare_base(PipeKey* k, ShaderEnt* const stages[2], ShaderEnt* vm, ShaderEnt* pm,
                                    const u16 clamp_mask[2], const u32* const* images, int count, struct PipeEnt** pending) {
    if (g_cap_on || g_gpu_prof == GPU_PROF_ALL ||
        !pipe_base_known(stages, clamp_mask, images, count) || !pipe_async()) return VK_NULL_HANDLE;
    VkShaderModule vs_mod = base_module(stages[0], vm);
    VkShaderModule ps_mod = pm ? base_module(stages[1], pm) : VK_NULL_HANDLE;
    // Module creation failure leaves the key untouched for normal resolution.
    if (!vs_mod || (pm && !ps_mod)) return VK_NULL_HANDLE;
    k->vs = vs_mod;
    k->ps = ps_mod;
    u64 before = D.pipe_async;
    VkPipeline p = get_pipeline(k, vm, pm, pending);
    if (D.pipe_async != before) D.pipe_early++;
    return p;
}

// Only a pass change that the ordinary draw-count split could use. The clock
// is already sampled for texture ages. Never scan ahead in the command stream.
static inline int batch_boundary(u32 limit, Target* const col[8], const u32 slice[8], Target* dep) {
    if (!limit || !D.recording) return 0;
    u64 draws = D.slot[D.cur].ndraw;
    if (draws < limit && (!D.first_due_ns || D.now < D.first_due_ns || !draws)) return 0;
    return !D.rendering || D.pass_depth != dep ||
           memcmp(D.pass_color, col, sizeof D.pass_color) ||
           memcmp(D.pass_slice, slice, sizeof D.pass_slice);
}

// One non-blocking attempt per flip. Stay on the normal path when previous
// work is still in flight, guest writes could be exposed early, or a pass
// end would have to join pipeline jobs. The next slot stays protected by
// D.m from the zero-timeout fence poll through reuse, even across wrap.
static void try_first_batch(void) {
    D.first_due_ns = 0;
    D.first_open = 0;
    if (!D.tl || g_cap_on || g_gpu_prof || !d1_render_cap()) return;
    u64 pages, done;
    d1_gpu_pages(&pages);
    Slot* next = &D.slot[(D.cur + 1) % NSLOT];
    if (pages != D.first_pages || queued_draws || D.nwb || D.nwr || D.deferring ||
        (D.ndma && D.dma[D.ndma - 1].tl > D.tl_val) || D.ngarbage ||
        D.nplab || D.label_wr_pending || d1_draw_has_waiters() ||
        vkGetSemaphoreCounterValue(D.dev, D.tl, &done) != VK_SUCCESS || done < D.tl_val ||
        next->ngarbage || next->spill || next->nprof ||
        (next->pending && vkWaitForFences(D.dev, 1, &next->fence, VK_TRUE, 0) != VK_SUCCESS) ||
        pthread_mutex_trylock(d1vk_lock())) {
        draw_count(&D.first_busy, 1);
        return;
    }
    u64 draws = D.slot[D.cur].ndraw;
    u64 t0 = now_ns();
    flush_locked_mode_ex(0, 1);
    pthread_mutex_unlock(d1vk_lock());
    D.fl_ns += now_ns() - t0;
    if (!D.ok) return;
    draw_count(&D.first_sent, 1);
    draw_count(&D.first_draws, draws);
    begin_batch_ex(1);
}

typedef struct {
    ShaderEnt *vs, *ps;
    DrawInfo di;
    u64 flat[2];
    u32 raw[2][16], user[2][16];
    u32 prim, stream_index, sh_to;
    u16 nimg[2], nsmp[2];
    u8 flat_new;
    _Alignas(16) u32 data[];
} DrawMsg;

// Reader-side V# snapshot: snapshots volatile stream/dump buffers into P.off..P.end without
// touching recorder state. Static guest V#s (!room) are left as raw guest VAs so the recorder
// can resolve them through vsh_cache -> vram_vb_lookup (DEVICE_LOCAL VRAM) and wb_watch_check_vsharp.
static int snap_vsharp_reader(u32* v, int allow_direct) {
    u32 w3 = v[3], w2 = v[2];
    if ((w3 >> 30) || !(w3 & (allow_direct == 1 ? 0xfffu : 7u)) || w2 > 0x1000000) return 0;
    u32 w0 = v[0], w1 = v[1];
    if ((w1 & 0x8000u) || (w0 & 3u) || (!w0 && !(w1 & 0xffffu)) || !w2) return 0;
    u64 base = (u64)w0 | ((u64)(w1 & 0xffffu) << 32);
    if (base >= VRAM_CACHE_VA && base < SHADOW_VA + SHADOW_SIZE) return 0;
    u32 stride = (w1 >> 16) & 0x3fff;
    u64 raw_bytes = (u64)w2 * (stride ? stride : 1);
    u64 room = in_stream(base);
    u64 gen = 0;
    if (!room && g_ndumps && base >= g_dlo && base < g_dhi && dump_pbloom_maybe(base)) {
        u64 dend = 0;
        gen = in_dump(base, &dend);
        if (gen) room = dend - base;
    }
    if (!room) return 0;
    if (pend_hit(base, 16)) return 0;
    u64 bytes = raw_bytes > 65536 ? 65536 : raw_bytes;
    u32 h = (u32)(((base >> 2) * 0x9E3779B97F4A7C15ull) >> 53);
    typeof(P.snapc[0][0])* set = P.snapc[h];
    u64 batch = P.batch;
    int way = set[0].base == base ? 0 : set[1].base == base ? 1 :
              set[0].batch != batch ? 0 : set[1].batch != batch ? 1 :
              set[0].off > set[1].off;
    typeof(set) entry = &set[way];
    u64 nb, copied_bytes;
    if (entry->base == base && entry->batch == batch && entry->gen == gen && bytes <= entry->bytes) {
        nb = SHADOW_VA + entry->off;
        copied_bytes = entry->bytes;
    } else {
        if (bytes > room && !(gen && d1_mem_valid_fast(base, bytes))) bytes = room;
        u32 need = (u32)((bytes + 63) & ~63ull);
        if ((u64)P.off + need > P.end) return 0;
        guest_copy(D.sh_map + P.off, base, bytes);
        nb = SHADOW_VA + P.off;
        copied_bytes = bytes;
        *entry = (typeof(*entry)){base, batch, gen, P.off, (u32)bytes};
        P.off += need;
    }
    if (allow_direct && D.direct_vsharp_on && D.sh_dev && raw_bytes <= copied_bytes &&
        encode_direct_vsharp_nostat(v, w1, D.sh_dev + (nb - SHADOW_VA), raw_bytes))
        return 1;
    v[0] = (u32)nb;
    v[1] = (w1 & 0xffff0000u) | (u32)((nb >> 32) & 0xffff);
    return 1;
}

static void snap_user_vsharps_reader(u32* u, u16 mask, u16 vsharp_mask) {
    if (!mask && !vsharp_mask) return;
    if (!g_nstreams && !g_ndumps) return;
    if (!D.sh_ok) return;
    if (!mask) {
        u32 vm = vsharp_mask & 0x1fffu;
        while (vm) {
            int i = __builtin_ctz(vm);
            vm &= vm - 1u;
            if (u[i + 2] && snap_vsharp_reader(&u[i], 0))
                vm &= ~(0xFu << i);
        }
        return;
    }
    u32 active = ((u32)vsharp_mask | (u32)mask | ((u32)mask >> 1) | ((u32)mask >> 2) | ((u32)mask >> 3)) & 0x1fffu;
    while (active) {
        int i = __builtin_ctz(active);
        active &= active - 1u;
        if (u[i + 2] && snap_vsharp_reader(&u[i], 0))
            active &= ~(0xFu << i);
    }
}

static void redirect_user_dumps_reader(u32* u, u16 mask) {
    if (!g_ndumps || !mask) return;
    u32 active = ((u32)mask | ((u32)mask >> 1)) & 0x7fffu;
    u64 dlo = g_dlo, dhi = g_dhi;
    u32 dlo_hi = (u32)(dlo >> 32), dhi_span = (u32)(dhi >> 32) - dlo_hi;
    while (active) {
        int i = __builtin_ctz(active);
        active &= active - 1u;
        u32 hi = u[i + 1];
        if (__builtin_expect((u32)(hi - dlo_hi) > dhi_span, 1)) continue;
        u64 v = (u64)u[i] | ((u64)hi << 32);
        if (v < dlo || v >= dhi || !dump_pbloom_maybe(v)) continue;
        int k = dump_find(v);
        if (k < 0) continue;
        if (g_dumps[k].batch != P.batch || !g_dumps[k].nb) {
            u64 len = g_dumps[k].b - g_dumps[k].a;
            u32 need = (u32)((len + 63) & ~63ull);
            if ((u64)P.off + need > P.end) continue;
            d1_draw_dma_read(g_dumps[k].a, D.sh_map + P.off, len);
            g_dumps[k].nb = SHADOW_VA + P.off;
            g_dumps[k].batch = P.batch;
            P.off += need;
        }
        u64 nv = g_dumps[k].nb + (v - g_dumps[k].a);
        u[i] = (u32)nv; u[i + 1] = (u32)(nv >> 32);
        active &= ~(1u << (i + 1));
    }
}

static u64 flat_fill_reader(const ShaderEnt* e, const u32* user, int* is_new) {
    *is_new = 0;
    if (!e || !e->nflat || !D.sh_ok) return 0;
    u32 dwords = e->flat_dwords;
    if (dwords > 4096) return 0;
    u32 bytes = dwords * 4u;
    u32 need = (bytes + 63u) & ~63u;
    if (g_fc_batch != P.batch) {
        g_fc_batch = P.batch;
        g_fc_dwords = g_fc_count = 0;
        memset(g_fc_index, 0, sizeof g_fc_index);
    }
    int do_vsh = e->nvsh && (g_nstreams || g_ndumps);
    int room = g_fc_dwords + dwords <= SLOT_SHADOW / sizeof(u32);
    u32* raw = g_fc_raw + g_fc_dwords;
    u32* blk = do_vsh || !room ? g_flat_tmp : raw;
    if (!flat_read_table(e, user, blk)) flat_gather(e, user, blk);
    u64 rh = hash_dwords(blk, dwords);
    u32 bi = (u32)((((uintptr_t)e ^ rh) * 0x9E3779B97F4A7C15ull) >> 53) & (FC_BUCKETS - 1);
    FcWay* idx = g_fc_index[bi];
    u16 tag = (u16)rh | 1u;
    for (int w = 0; w < FC_WAYS; w++) {
        if (idx[w].tag != tag) continue;
        const FcEnt* ent = &g_fc[idx[w].slot];
        if (ent->e != e) continue;
        if (e->nvsh && (ent->sgen != g_stream_gen ||
                        (ent->dgen != g_dump_gen && (ent->dumped || flat_new_dump(e, blk))))) continue;
        const void* ref = g_fc_raw + ent->raw;
        if (!memcmp(ref, blk, bytes)) {
            if (w) { FcWay tmp = idx[0]; idx[0] = idx[1]; idx[1] = tmp; }
            draw_count(&D.flat_reuse_split, 1);
            return ent->ga;
        }
    }
    if (!room || (u64)P.off + need > P.end) return 0;
    u16 slot = idx[1].slot ? idx[1].slot : ++g_fc_count;
    FcEnt* ent = &g_fc[slot];
    idx[1] = (FcWay){0, slot};
    ent->e = e;
    ent->raw = g_fc_dwords;
    if (e->nvsh) {
        ent->sgen = g_stream_gen;
        ent->nwb = 0;
        ent->dgen = g_dump_gen;
        ent->dma_gen = 0;
        ent->ndma = 0;
        ent->vgen = 0;
        ent->dumped = 0;
    }
    if (do_vsh) {
        memcpy(raw, blk, bytes);
        int any_dumped = 0;
        for (int i = 0; i < e->nvsh; i++) {
            u32* v = blk + e->vsh[i];
            u64 b0 = (u64)v[0] | ((u64)(v[1] & 0xffffu) << 32);
            if (snap_vsharp_reader(v, 1) && g_ndumps && b0 >= g_dlo && b0 < g_dhi) any_dumped = 1;
        }
        ent->dumped = (u8)any_dumped;
    }
    if ((u64)P.off + need > P.end) return 0;
    u64 ga = SHADOW_VA + P.off;
    memcpy(D.sh_map + P.off, blk, bytes);
    P.off += need;
    g_fc_dwords += dwords;
    ent->ga = ga;
    idx[1] = idx[0];
    idx[0] = (FcWay){tag, slot};
    draw_count(&D.flat_fills_split, 1);
    draw_count(&D.flat_dwords_split, dwords);
    *is_new = 1;
    return ga;
}

static u64 split_vram_restore_guest(const u32* v) {
    u64 so = ~0ull;
    if (v[1] & 0x8000u) {
        u64 dev = (u64)v[0] | ((u64)(v[1] & 0x7fffu) << 32);
        if (D.vram_dev && dev >= D.vram_dev && dev < D.vram_dev + D.vram_slab_size)
            so = dev - D.vram_dev;
        else if (g_nwb_watch) {
            for (int wi = 0; wi < g_nwb_watch; wi++) {
                const WbWatch* w = &g_wb_watch[wi];
                if (w->vram_dev && w->vram_size && dev >= w->vram_dev && dev < w->vram_dev + w->vram_size)
                    return w->addr + (dev - w->vram_dev);
            }
        }
    } else {
        u64 va = (u64)v[0] | ((u64)(v[1] & 0xffffu) << 32);
        if (va >= VRAM_CACHE_VA && va < VRAM_CACHE_VA + D.vram_slab_size)
            so = va - VRAM_CACHE_VA;
    }
    if (so == ~0ull) return 0;
    u64 chunk_bytes = (u64)D.vram_chunk_cap * VRAM_CHUNK_SIZE;
    if (so < chunk_bytes) {
        u32 slot = (u32)(so >> VRAM_CHUNK_SHIFT);
        return (slot < VRAM_CHUNK_MAX_SLOTS && g_vram_slot_guest[slot])
            ? g_vram_slot_guest[slot] + (so & VRAM_CHUNK_MASK) : 0;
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

// Recorder-side static V# resolution for reader-built flat blocks: promotes/hits DEVICE_LOCAL
// VRAM VB cache (vsh_cache -> vram_vb_lookup) and runs wb_watch_check_vsharp before ensure_pass().
static u64 split_resolve_flat(const ShaderEnt* e, u64 ga, int is_new) {
    if (!ga || !e || !e->nvsh) return ga;
    u32 off = (u32)(ga - SHADOW_VA);
    u32 bytes = e->flat_dwords * 4u;
    u32 need = (bytes + 63u) & ~63u;
    if (is_new || off >= D.sh_res_hi) {
        if (D.vram_ok || g_nwb_watch || D.direct_vsharp_on) {
            if (__builtin_expect(off >= D.sh_from, 1)) {
                u32* sh_blk = (u32*)(D.sh_map + off);
                for (int i = 0; i < e->nvsh; i++) snap_vsharp_ex(sh_blk + e->vsh[i], 1);
            } else if ((u64)D.sh_off + need <= D.sh_end) {
                // Rare: block was already mirrored to sh_vram_buf after an earlier skipped draw.
                u32* dst = (u32*)(D.sh_map + D.sh_off);
                memcpy(dst, D.sh_map + off, bytes);
                for (int i = 0; i < e->nvsh; i++) snap_vsharp_ex(dst + e->vsh[i], 1);
                u64 new_ga = SHADOW_VA + D.sh_off;
                D.sh_off += need;
                return new_ga;
            }
        }
        if (off + need > D.sh_res_hi && off / SLOT_SHADOW == D.sh_from / SLOT_SHADOW)
            D.sh_res_hi = off + need;
        return ga;
    }
    if (__builtin_expect(off >= D.sh_vram_inv_hi, 1)) return ga;
    // Rare: a VRAM chunk/span was dropped after this flat block was resolved while draws
    // reusing it were already queued in DrawQ. Copy into recorder tail space and re-resolve.
    if ((u64)D.sh_off + need > D.sh_end) return ga;
    u32* dst = (u32*)(D.sh_map + D.sh_off);
    memcpy(dst, D.sh_map + off, bytes);
    for (int i = 0; i < e->nvsh; i++) {
        u32* v = dst + e->vsh[i];
        u64 guest = split_vram_restore_guest(v);
        if (guest) {
            v[0] = (u32)guest;
            v[1] = (v[1] & 0xffff0000u) | (u32)((guest >> 32) & 0xffffu);
            snap_vsharp_ex(v, 1);
        }
    }
    u64 new_ga = SHADOW_VA + D.sh_off;
    D.sh_off += need;
    return new_ga;
}

static void draw_send_pipe_hint(const u32* ctx, u32 prim, const ShaderEnt* vs, const ShaderEnt* ps) {
    if (!ctx || !vs || prim == 17) return;
    u32 cc_mode = (ctx[0x202] >> 4) & 7u;
    if (cc_mode > 1) return;
    u32 topo_class;
    switch (prim) {
    case 1: topo_class = 0; break;
    case 2: case 3: topo_class = 1; break;
    case 4: case 5: case 6: case 19: topo_class = 2; break;
    default: return;
    }
    u32 tmask = ctx[0x08E];
    u32 zinfo = ctx[0x010], dctl = ctx[0x200], zbase = ctx[0x012];
    int dep_needed = gcn_dep_needed(dctl, ctx[0x000]);
    int keep_dep = keep_unused_depth();
    PipeState st;
    memset(&st, 0, sizeof st);
    u8 col_mask = 0;
    if (cc_mode != 0 && tmask) {
        for (u32 tm = tmask, i = 0; tm; tm >>= 4, i++) {
            if (!(tm & 0xfu)) continue;
            const u32* c = &ctx[0x318 + i * 0xf];
            u32 info = c[4], fmt = (info >> 2) & 0x1f, num = (info >> 8) & 7;
            u64 base = (u64)c[0] << 8;
            if (!fmt || !base) continue;
            st.color[i] = cb_format(fmt, num);
            st.target_mask |= tmask & (0xfu << (4 * i));
            st.blend[i] = pipeline_blend(ctx[0x1E0 + i]);
            col_mask |= (u8)(1u << i);
        }
    }
    int has_dep = (zinfo & 3) && zbase && (dep_needed || !col_mask || keep_dep);
    if (!col_mask && !has_dep) return;
    if (has_dep) st.depth = D.dfmt ? D.dfmt : VK_FORMAT_D32_SFLOAT;
    if (has_dep && depth_only_without_ps(ps, col_mask)) ps = NULL;
    st.topo_class = (u16)topo_class;
    st.depth_clamp = (u16)(D.depth_clamp_ok && (ctx[0x204] & 0x0c000000u) != 0);
    const ShaderEnt* vm = vs->canon ? vs->canon : vs;
    const ShaderEnt* pm = ps && ps->canon ? ps->canon : ps;
    prewarm_hint(&st, vm, pm);
}

static void draw_send(const u32* ctx, const u32* sh, const u32* uc, ShaderEnt* vs, ShaderEnt* ps,
                      const DrawInfo* di, const DescCache* dcache) {
    split_epoch();
    u64 need_sh = ((u64)(vs ? vs->flat_dwords : 0) + (ps ? ps->flat_dwords : 0)) * 4ull + (512u << 10);
    if (di->index_addr && (in_stream(di->index_addr) || (g_ndumps && di->index_addr >= g_dlo && di->index_addr < g_dhi)))
        need_sh += (u64)di->count * di->index_size + 256;
    if ((u64)P.off + need_sh > P.end) region_next();

    DrawMsg h = {0};
    h.vs = vs;
    h.ps = ps;
    h.di = *di;
    h.prim = uc[0x242];
    draw_send_pipe_hint(ctx, h.prim, vs, ps);
    memcpy(h.raw[0], &sh[0x4C], 64);
    if (ps) memcpy(h.raw[1], &sh[0x0C], 64);
    memcpy(h.user, h.raw, sizeof h.user);

    int fdm = D.flat_dump_m, flat = D.flat_on, umask_on = D.user_mask_on;
    u16 vmask = (umask_on && vs) ? vs->raw_user_mask : 0xFFFFu;
    u16 pmask = (umask_on && ps) ? ps->raw_user_mask : 0xFFFFu;
    snap_user_vsharps_reader(h.user[0], vmask, vs ? vs->user_vsharp_mask : 0);
    if (ps) snap_user_vsharps_reader(h.user[1], pmask, ps->user_vsharp_mask);
    if (fdm == 1 && flat) {
        redirect_user_dumps_reader(h.user[0], vmask);
        if (ps) redirect_user_dumps_reader(h.user[1], pmask);
    }
    int vn = 0, pn = 0;
    h.flat[0] = flat_fill_reader(vs, h.raw[0], &vn);
    h.flat[1] = ps ? flat_fill_reader(ps, h.raw[1], &pn) : 0;
    h.flat_new = (u8)((vn ? 1u : 0u) | (pn ? 2u : 0u));

    if (di->index_addr && di->count) {
        u64 ib_bytes = (u64)di->count * di->index_size;
        int is_vol = in_stream(di->index_addr) != 0;
        if (!is_vol && g_ndumps && di->index_addr >= g_dlo && di->index_addr < g_dhi && dump_pbloom_maybe(di->index_addr)) {
            u64 dend = 0;
            is_vol = in_dump(di->index_addr, &dend) != 0;
        }
        if (is_vol) {
            u32 ineed = (u32)((ib_bytes + 63ull) & ~63ull);
            if ((u64)P.off + ineed <= P.end) {
                d1_draw_dma_read(di->index_addr, D.sh_map + P.off, ib_bytes);
                h.di.index_addr = SHADOW_VA + P.off;
                h.stream_index = 1;
                P.off += ineed;
            }
        }
    }

    ShaderEnt* stages[2] = {vs, ps};
    int nw = 0;
    for (int s = 0; s < 2; s++) {
        ShaderEnt* e = stages[s];
        if (!e) continue;
        int ni = e->nimages;
        if (nw + ni > BIND_COUNT) ni = BIND_COUNT - nw;
        if (ni < 0) ni = 0;
        h.nimg[s] = (u16)ni;
        nw += ni;
        int ns = e->nsamplers;
        if (nw + ns > BIND_COUNT) ns = BIND_COUNT - nw;
        if (ns < 0) ns = 0;
        h.nsmp[s] = (u16)ns;
        nw += ns;
    }
    h.sh_to = P.off;
    u32 data_words = ((u32)h.nimg[0] + h.nimg[1]) * 8u + ((u32)h.nsmp[0] + h.nsmp[1]) * 4u;
    u32 msg_size = (u32)sizeof(DrawMsg) + data_words * 4u;
    DrawMsg* m = dq_put(d1_split, DM_DRAW, msg_size);
    *m = h;
    u32* out = m->data;
    for (int s = 0; s < 2; s++) {
        ShaderEnt* e = stages[s];
        if (!e) continue;
        DescCtx dc = {h.raw[s]};
        int have_cached = dcache && dcache->valid[s];
        for (int i = 0; i < h.nimg[s]; i++, out += 8) {
            if (have_cached && i < STAGE_MAX_RES) memcpy(out, dcache->img[s][i], 32);
            else if (__builtin_expect(d1_desc_value_fast(&dc, &e->images[i].ref, 8, out) != 0, 0)) memset(out, 0, 32);
        }
    }
    for (int s = 0; s < 2; s++) {
        ShaderEnt* e = stages[s];
        if (!e) continue;
        DescCtx dc = {h.raw[s]};
        for (int i = 0; i < h.nsmp[s]; i++, out += 4) {
            u32 sv[8];
            if (__builtin_expect(d1_desc_value_fast(&dc, &e->samplers[i].ref, 4, sv) != 0, 0))
                memset(out, 0, 16);
            else
                memcpy(out, sv, 16);
        }
    }
}

static void draw_execute_inner(const u32* ctx, const u32* sh, const u32* uc, ShaderEnt* vs, ShaderEnt* ps,
                               const DrawInfo* di, const DescCache* dcache, u64 now, const DrawMsg* m) {
    if (!D.ok) return;
    draw_lock();
    g_holding = 1;
    D.draws++;
    D.now = now;
    if (m && m->sh_to > D.sh_to && (m->sh_to - 1) / SLOT_SHADOW == D.sh_from / SLOT_SHADOW)
        D.sh_to = m->sh_to;
    ShaderEnt* original_ps = ps;
    u32 fit_size = D.sun.pending;
    D.sun.pending = 0;
    int texture_retried = 0;
retry:
    vram_poll_cpu_invalidations();  // before texture memo and descriptor set reuse
    ps = original_ps;
    begin_batch();
    if (!D.ok) goto out;
    if (!m && D.recording && (u64)D.sh_off + ((vs ? vs->flat_dwords : 0) + (ps ? ps->flat_dwords : 0)) * 4ull + (2u << 20) > D.sh_end) {
        // this batch's copy space is nearly used up: run it and go on in a fresh one
        D.why[7]++;
        flush_locked_mode(0);
        begin_batch();
    }
    if (d1_capture_active && d1_capture_active() && !g_cap_on) { g_cap_on = 1; g_cap_base = D.draws - 1; }

    // GCN control states we don't reproduce: skip those draws
    u32 cc_mode = (ctx[0x202] >> 4) & 7;  // CB_COLOR_CONTROL.MODE: 0 off, 1 normal, others = decompress passes
    if (cc_mode > 1) { skip("CB special mode"); goto out; }

    // targets
    Target* col[8];
    u32 slice[8];
    u32 scr_w = ctx[0x00D] & 0x7fff, scr_h = (ctx[0x00D] >> 16) & 0x7fff;  // PA_SC_SCREEN_SCISSOR_BR
    VkFormat cfmt[8];
    u32 tmask = ctx[0x08E];
    Target* dep = NULL;
    u32 zinfo = ctx[0x010], dctl = ctx[0x200];
    u32 zbase = ctx[0x012], sbase = ctx[0x015], dsz = ctx[0x016];
    int dep_needed = gcn_dep_needed(dctl, ctx[0x000]);
    int keep_dep = keep_unused_depth();
    int any_color = 0;
    u8 col_mask = 0, wb_col_mask = 0;
    // A one-pixel fit must be followed immediately by its full depth clear.
    // Expire the prediction on a missed resolve or unrelated reuse of the address.
    if (__builtin_expect(fit_size || (D.sun.addr && (ctx[0x000] & 1)), 0)) {
        int full = (ctx[0x000] & 1) && !tmask && (zinfo & 3) == 3 &&
                   scr_w == fit_size && scr_h == fit_size;
        VkExtent2D grid = {fit_size, fit_size};
        if (full) full = full_clear_rect(depth_clear_rect(ctx, grid, 0), grid);
        d1_cascade_begin(&D.sun, fit_size, full ? (u64)zbase << 8 : 0,
                         ((dsz & 0x7ff) + 1) * 8, (((dsz >> 11) & 0x7ff) + 1) * 8);
        if (D.sun.scale == 2) D.last_tg.valid = 0;
    }
    int tg_cache_hit = 0, target_failed = 0;
    if (draw_cache_on() && D.last_tg.valid && D.last_tg.tg_gen == D.tg_gen &&
        D.last_tg.cc_mode == cc_mode && D.last_tg.tmask == tmask &&
        D.last_tg.scr_w == scr_w && D.last_tg.scr_h == scr_h &&
        D.last_tg.zinfo == zinfo && D.last_tg.zbase == zbase &&
        D.last_tg.sbase == sbase && D.last_tg.dsz == dsz &&
        D.last_tg.dep_needed == dep_needed) {
        tg_cache_hit = 1;
        if (cc_mode != 0 && tmask) {
            for (u32 tm = tmask, i = 0; tm; tm >>= 4, i++) {
                if (!(tm & 0xfu)) continue;
                if (memcmp(D.last_tg.cb[i], &ctx[0x318 + i * 0xf], 6 * sizeof(u32))) {
                    tg_cache_hit = 0;
                    break;
                }
            }
        }
    }
    if (tg_cache_hit) {
        memcpy(col, D.last_tg.col, sizeof col);
        memcpy(slice, D.last_tg.slice, sizeof slice);
        memcpy(cfmt, D.last_tg.cfmt, sizeof cfmt);
        dep = D.last_tg.dep;
        any_color = D.last_tg.any_color;
        col_mask = D.last_tg.col_mask;
        wb_col_mask = D.last_tg.wb_col_mask;
        D.tg_cache_hits++;
    } else {
        memset(col, 0, sizeof col);
        memset(slice, 0, sizeof slice);
        memset(cfmt, 0, sizeof cfmt);
        if (cc_mode != 0 && tmask) {
            for (u32 tm = tmask, i = 0; tm; tm >>= 4, i++) {
                if (!(tm & 0xfu)) continue;
                const u32* c = &ctx[0x318 + i * 0xf];
                u32 info = c[4], fmt = (info >> 2) & 0x1f, num = (info >> 8) & 7;
                u64 base = (u64)c[0] << 8;
                if (!fmt || !base) continue;
                u32 w = ((c[1] & 0x7ff) + 1) * 8, slice_sz = ((c[2] & 0x3fffff) + 1) * 64, h = slice_sz / w;
                VkFormat vf = cb_format(fmt, num);
                slice[i] = c[3] & 0x7ff;  // CB_COLOR_VIEW.SLICE_START: the game draws a 3D table one slice at a time
                if (slice[i] > 63) slice[i] = 0;
                col[i] = get_target(base, w, h, vf, 0, slice[i] + 1, scr_w, scr_h, NULL);
                if (!col[i]) target_failed = 1;
                if (col[i] && slice[i] >= col[i]->layers) slice[i] = 0;
                if (col[i]) {
                    int rgba = fmt == 8 || fmt == 9 || fmt == 10 || fmt == 12 || fmt == 14;
                    target_set_swap(col[i], rgba ? (info >> 11) & 3 : 0);
                    cfmt[i] = vf;
                    col_mask |= (u8)(1u << i);
                    if ((c[5] & 0x1fu) == 8 && col[i]->layers <= 1) wb_col_mask |= (u8)(1u << i);
                }
            }
        }
        any_color = col_mask != 0;
        if ((zinfo & 3) && zbase && (dep_needed || !any_color || keep_dep)) {
            u32 w = ((dsz & 0x7ff) + 1) * 8, h = (((dsz >> 11) & 0x7ff) + 1) * 8;
            VkFormat df = D.dfmt ? D.dfmt : VK_FORMAT_D32_SFLOAT;
            u64 za = (u64)zbase << 8;
            if (D.sun.scaled && za == D.sun.addr && !any_color && w == D.sun.size && h == w) {
                // Use a distinct cache key so the native image remains available on fallback.
                dep = get_target(za, w * 2, h * 2, df, 1, 1, w * 2, h * 2, NULL);
                if (dep) {
                    target_set_canonical(dep, w, h);
                } else {
                    D.sun.scaled = 0;
                    D.sun.limit = 0;
                    d1_log("[shadow] larger depth allocation failed, keeping native resolution");
                }
            }
            if (!dep) dep = get_target(za, w, h, df, 1, 1, scr_w, scr_h, any_color ? NULL : ctx);
            if (!dep) target_failed = 1;
            if (dep && sbase) {
                u64 sa = (u64)sbase << 8;  // DB_STENCIL_WRITE_BASE
                if (dep->saddr != sa) { dep->saddr = sa; D.tg_gen++; }
            }
        }
        D.tg_cache_misses++;
        if (draw_cache_on()) {
            // Avoid caching if two distinct Target shapes in the same draw alias the same address
            int has_alias = 0;
            for (u32 m = col_mask; m && !has_alias; m &= m - 1u) {
                int i = __builtin_ctz(m);
                if (dep && dep != col[i] && dep->addr == col[i]->addr) { has_alias = 1; break; }
                for (u32 m2 = m & (m - 1u); m2; m2 &= m2 - 1u) {
                    int j = __builtin_ctz(m2);
                    if (col[j] != col[i] && col[j]->addr == col[i]->addr) { has_alias = 1; break; }
                }
            }
            // Never memoize a failed allocation as a deliberately unbound
            // attachment. The same registers must retry on the next draw.
            if (!has_alias && !target_failed) {
                D.last_tg.tg_gen = D.tg_gen;
                D.last_tg.cc_mode = cc_mode;
                D.last_tg.tmask = tmask;
                D.last_tg.scr_w = scr_w;
                D.last_tg.scr_h = scr_h;
                D.last_tg.zinfo = zinfo;
                D.last_tg.zbase = zbase;
                D.last_tg.sbase = sbase;
                D.last_tg.dsz = dsz;
                D.last_tg.dep_needed = dep_needed;
                if (cc_mode != 0 && tmask) {
                    for (u32 tm = tmask, i = 0; tm; tm >>= 4, i++)
                        if (tm & 0xfu) memcpy(D.last_tg.cb[i], &ctx[0x318 + i * 0xf], 6 * sizeof(u32));
                }
                memcpy(D.last_tg.col, col, sizeof col);
                memcpy(D.last_tg.slice, slice, sizeof slice);
                memcpy(D.last_tg.cfmt, cfmt, sizeof cfmt);
                D.last_tg.dep = dep;
                D.last_tg.any_color = any_color;
                D.last_tg.col_mask = col_mask;
                D.last_tg.wb_col_mask = wb_col_mask;
                D.last_tg.valid = 1;
            } else {
                D.last_tg.valid = 0;
            }
        }
    }
    // When depth/stencil was detached (!dep_needed && any_color), avoid breaking an already-open
    // render pass that has matching color targets/slices and the same depth target attached.
    if (!dep && !dep_needed && any_color && !keep_dep && (zinfo & 3u) && zbase) {
        u32 dw_reg = ((dsz & 0x7ffu) + 1u) * 8u, dh_reg = (((dsz >> 11) & 0x7ffu) + 1u) * 8u;
        if (D.rendering && D.pass_depth &&
            D.pass_depth->addr == ((u64)zbase << 8) &&
            D.pass_depth->kw == dw_reg && D.pass_depth->kh == dh_reg &&
            memcmp(D.pass_color, col, sizeof col) == 0 &&
            memcmp(D.pass_slice, slice, sizeof slice) == 0) {
            dep = D.pass_depth;
            D.dep_preserved++;
        } else {
            D.dep_detached++;
        }
    }
    if (target_failed) draw_count(&D.target_failures, 1);
    if (!any_color && !dep) {
        if (!target_failed) note_unbound_targets(ctx, cc_mode ? tmask : 0, dep_needed);
        skip("no render target");
        goto out;
    }

    int scaled_depth = D.sun.scaled && dep && dep->addr == D.sun.addr &&
                       !any_color && dep->w == D.sun.size * 2;

    // Mid-frame async batch kickoff at a natural render-pass boundary so the GPU starts
    // executing earlier passes while d1 GPU continues recording the rest of the frame.
    if (__builtin_expect(batch_boundary(D.batch_draws, col, slice, dep), 0)) {
        if (D.slot[D.cur].ndraw >= D.batch_draws) {
            D.why[2]++;
            flush_locked_mode(0);
            if (!D.ok) goto out;
            begin_batch();
        } else {
            if (pass_start.pending && queued_draws) drain_draws();
            try_first_batch();
        }
        if (!D.ok) goto out;
    }

    // depth / stencil clear through DB_RENDER_CONTROL: clear instead of drawing.
    // Normal draws defer ensure_pass() until AFTER texture/descriptor binding so uploads and
    // region/stencil copies do not open and immediately tear down an empty render pass.
    int sclear = 0;
    if (dep && (ctx[0x000] & 2) && dep->aview && ((ctx[0x10C] >> 16) & 0xff) != 0xff && !any_color) sclear = 1;
    if (dep && (ctx[0x000] & 3)) {
        ImgUse clr_col_use[8] = {0};
        VkImageAspectFlags asp = ((ctx[0x000] & 1) ? VK_IMAGE_ASPECT_DEPTH_BIT : 0) | ((ctx[0x000] & 2) && dep->aview && !sclear ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
        if (sclear && !((ctx[0x10C] >> 16) & 0xff)) sclear = 0;  // nothing to write
        VkClearAttachment cl = {asp, 0, {.depthStencil = {f32(ctx[0x00B]), ctx[0x00A] & 0xff}}};
        // With no colour attachments the render area is the depth extent.
        // Reusing an open pass leaves cl untouched for vkCmdClearAttachments.
        VkExtent2D extent = {dep->w, dep->h};
        int full = !any_color && asp && full_clear_rect(depth_clear_rect(ctx, extent, scaled_depth), extent);
        ensure_pass(col, slice, clr_col_use, dep, IMG_DEPTH_ATT, NULL, 0, 0, full ? &cl : NULL, VK_NULL_HANDLE);
        if (asp) {
            VkClearRect cr = {{{0}, D.pass_extent}, 0, 1};
            if (cl.aspectMask) {
                cr.rect = depth_clear_rect(ctx, D.pass_extent, scaled_depth);
                if (!full_clear_rect(cr.rect, D.pass_extent)) D.partial_clears++;
                if (cr.rect.extent.width && cr.rect.extent.height) {
                    issue_pass_commands();
                    vkCmdClearAttachments(D.cb, 1, &cl, 1, &cr);
                }
            }
            target_written(dep, asp, cr.rect, ++D.wctr);
            if (asp & VK_IMAGE_ASPECT_DEPTH_BIT) D.pass_dep_dirty |= 1u;
            if (asp & VK_IMAGE_ASPECT_STENCIL_BIT) D.pass_dep_dirty |= 2u;
        }
        if (!sclear) goto out;
    }

    // Determine depth/stencil write intent before binding textures so stencil views know whether
    // native sview binding is legal without a copy.
    u32 eff_dctl = sclear ? 0x771u : dctl;
    int depth_written = dep && (eff_dctl & 2) && (eff_dctl & 4);
    u32 swm_f = (ctx[0x10C] >> 16) & 0xff;
    u32 swm_b = (eff_dctl & 0x80) ? ((ctx[0x10D] >> 16) & 0xff) : swm_f;
    int stencil_intent = dep && dep->aview && (sclear || ((eff_dctl & 1) && (swm_f || swm_b)));
    int stencil_written = stencil_intent && !stencil_keep_only(dep, eff_dctl, ctx[0x10B], sclear, depth_written);

    // primitive topology (validate early before descriptor/pipeline lookup)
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

    // Do this before descriptor resolution so an unused texture cannot force
    // an upload, a depth feedback copy or a render pass break.
    // The register mask can name disabled slots. Only resolved color
    // attachments can consume an export. Preserve the original draw when
    // a requested allocation failed.
    if (dep && !target_failed && !g_cap_on && depth_only_without_ps(ps, col_mask))
        ps = NULL;

    // All fixed state is known before resolving textures. The only remaining
    // pipeline choice is which translated shader modules consume crop UVs.
    ShaderEnt* vm = vs->canon ? vs->canon : vs;
    ShaderEnt* pm = ps && ps->canon ? ps->canon : ps;
    PipeKey k;
    memset(&k, 0, sizeof k);
    if (prim == 17) {
        k.gs = get_rect_gs(vs->outputs);
        if (!k.gs) { skip("rect list"); goto out; }
    }
    memcpy(k.state.color, cfmt, sizeof cfmt);
    k.state.depth = dep ? dep->fmt : VK_FORMAT_UNDEFINED;
    for (u32 m = col_mask; m; m &= m - 1u) {
        int i = __builtin_ctz(m);
        k.state.target_mask |= tmask & (0xfu << (4 * i));
        k.state.blend[i] = pipeline_blend(ctx[0x1E0 + i]);
    }
    k.state.topo_class = (u16)topo_class;
    // PA_CL_CLIP_CNTL bits 26..27 (ZCLIP_NEAR_DISABLE | ZCLIP_FAR_DISABLE): shadow cascades
    // disable Z clipping so casters behind the cascade near plane clamp to z=0 instead of clipping.
    k.state.depth_clamp = (u16)(D.depth_clamp_ok && (ctx[0x204] & 0x0c000000u) != 0);
    struct PipeEnt* pending_pipe = NULL;
    VkPipeline pipe = VK_NULL_HANDLE;

    VkDescriptorSet set = VK_NULL_HANDLE;
    DsBinding bindings[BIND_COUNT];
    TexBind tb[BIND_COUNT];
    const TexBind* tb_ptr = tb;
    int tb_idx[BIND_COUNT];  // maps descriptor write index i -> tb[] index (or -1 for sampler)
    int nw = 0, ntb = 0, any_tg_bound = 0;
    u8 col_sampled_mask = 0;
    int dep_sampled_d = 0, dep_sampled_s = 0;
    u32 crop_mask = 0;
    float crop_params[32][8];
    ImgUse want_col_use[8];
    ImgUse want_dep_use = IMG_DEPTH_ATT;
    VkImageLayout sample_layout = D.sample_layout;
    ShaderEnt* stages[2] = {vs, ps};
    const u32* users[2] = {m ? m->raw[0] : &sh[0x4C], m ? m->raw[1] : &sh[0x0C]};
    int stage_crop_ok[2] = {1, 1};
    int crop_retry = 0;
    int ds_fast_match = 0;
rebind_ds:
    set = VK_NULL_HANDLE;
    tb_ptr = tb;
    nw = 0;
    ntb = 0;
    any_tg_bound = 0;
    col_sampled_mask = 0;
    dep_sampled_d = 0;
    dep_sampled_s = 0;
    crop_mask = 0;
    want_dep_use = IMG_DEPTH_ATT;
    u64 ds_batch = D.flushes + 1;
    int cur_nwb = __atomic_load_n(&g_nwb_watch, __ATOMIC_RELAXED);
    int can_ds_fast = !crop_retry && draw_cache_on() && D.recording && !g_cap_on &&
                      D.last_ds.valid && D.last_ds.batch == ds_batch &&
                      D.last_ds.vs == vs && D.last_ds.ps == ps &&
                      D.last_ds.tg_gen == D.tg_gen && D.last_ds.tex_gen == D.tex_gen &&
                      D.last_ds.dma_gen == D.dma_gen &&
                      D.last_ds.depth_written == depth_written &&
                      D.last_ds.stencil_written == stencil_written &&
                      D.last_ds.dep == dep && !D.last_ds.has_wb_watch &&
                      D.last_ds.nwb_watch == cur_nwb &&
                      !memcmp(D.last_ds.col, col, sizeof col);
    if (can_ds_fast) {
        // tex_gen already invalidates live/img/checked==0 changes; only check target stamps & expiry.
        if (D.last_ds.min_tx_expire != ~0ull &&
            (D.now < D.last_ds.max_tx_chk || D.now >= D.last_ds.min_tx_expire)) {
            can_ds_fast = 0;
        } else {
            for (int ti = 0; ti < D.last_ds.n_src_tg; ti++) {
                int k = D.last_ds.src_tg_idx[ti];
                Target* stg = D.last_ds.src_tg[k];
                if (stg->wstamp != D.last_ds.src_wstamp[k] || stg->gen != D.last_ds.src_gen[k]) {
                    can_ds_fast = 0;
                    break;
                }
            }
        }
    }
    // Extract raw T# and S# descriptors once; compare inline against LastDrawDs when eligible.
    u32 cur_t[DRAW_DS_MAX_RES][8];
    const u32* cur_tp[DRAW_DS_MAX_RES];
    u32 cur_s[DRAW_DS_MAX_RES][4];
    int cur_nt = 0, cur_ns = 0;
    int stage_ns[2] = {0, 0};
    ds_fast_match = can_ds_fast;
    int fit_ds_cache = 1;
    {
        int nw_est = 0;
        const u32* m_img = m ? m->data : NULL;
        const u32* m_smp = m ? m->data + ((u32)m->nimg[0] + m->nimg[1]) * 8u : NULL;
        for (int s = 0; s < 2; s++) {
            ShaderEnt* e = stages[s];
            if (!e) continue;
            DescCtx dc = {users[s]};
            int have_cached = !m && dcache && dcache->valid[s];
            int lim_i = m ? m->nimg[s] : e->nimages;
            for (int i = 0; i < lim_i && nw_est < BIND_COUNT; i++, nw_est++) {
                if (cur_nt < DRAW_DS_MAX_RES) {
                    const u32* tp;
                    if (m) {
                        tp = m_img;
                        m_img += 8;
                    } else if (have_cached && i < STAGE_MAX_RES) {
                        tp = dcache->img[s][i];
                    } else {
                        if (__builtin_expect(d1_desc_value(&dc, &e->images[i].ref, 8, cur_t[cur_nt]) != 0, 0))
                            memset(cur_t[cur_nt], 0, 32);
                        tp = cur_t[cur_nt];
                    }
                    cur_tp[cur_nt] = tp;
                    if (ds_fast_match && (cur_nt >= D.last_ds.ntb || memcmp(tp, D.last_ds.raw_t[cur_nt], 32) != 0))
                        ds_fast_match = 0;
                    cur_nt++;
                } else {
                    if (m) m_img += 8;
                    fit_ds_cache = 0;
                    ds_fast_match = 0;
                }
            }
            int s0 = cur_ns;
            int lim_s = m ? m->nsmp[s] : e->nsamplers;
            for (int i = 0; i < lim_s && nw_est < BIND_COUNT; i++, nw_est++) {
                if (cur_ns < DRAW_DS_MAX_RES) {
                    if (m) {
                        memcpy(cur_s[cur_ns], m_smp, 16);
                        m_smp += 4;
                    } else {
                        u32 sv[8];
                        if (__builtin_expect(d1_desc_value(&dc, &e->samplers[i].ref, 4, sv) != 0, 0))
                            sv[0] = sv[1] = sv[2] = sv[3] = 0;
                        memcpy(cur_s[cur_ns], sv, 16);
                    }
                    if (ds_fast_match && (cur_ns >= D.last_ds.nsmp || memcmp(cur_s[cur_ns], D.last_ds.raw_s[cur_ns], 16) != 0))
                        ds_fast_match = 0;
                    cur_ns++;
                } else {
                    if (m) m_smp += 4;
                    fit_ds_cache = 0;
                    ds_fast_match = 0;
                }
            }
            stage_ns[s] = cur_ns - s0;
        }
        if (ds_fast_match && (cur_nt != D.last_ds.ntb || cur_ns != D.last_ds.nsmp))
            ds_fast_match = 0;
    }
    if (ds_fast_match) {
        col_sampled_mask = D.last_ds.col_sampled_mask;
        dep_sampled_d = D.last_ds.dep_sampled_d;
        dep_sampled_s = D.last_ds.dep_sampled_s;
        compute_pass_use(col, col_sampled_mask, dep, dep_sampled_d, dep_sampled_s,
                         depth_written, stencil_written, want_col_use, &want_dep_use);
        if ((dep_sampled_d || dep_sampled_s) && img_use_layout(want_dep_use) != D.last_ds.dep_layout) {
            ds_fast_match = 0;
        } else {
            set = D.last_ds.set;
            ntb = D.last_ds.ntb;
            tb_ptr = D.last_ds.tb;
            if (ntb && __builtin_expect(D.now - D.last_ds.used_touched >= 50000000ull, 0)) {
                for (int k = 0; k < ntb; k++)
                    if (D.last_ds.src_tx[k]) D.last_ds.src_tx[k]->used = D.now;
                D.last_ds.used_touched = D.now;
            }
            crop_mask = D.last_ds.crop_mask;
            if (__builtin_expect(crop_mask != 0, 0)) {
                u32 top_slot = 32u - (u32)__builtin_clz(crop_mask);
                memcpy(crop_params, D.last_ds.crop_params, top_slot * sizeof crop_params[0]);
            }
            D.ds_reuse++;
            D.ds_fast_hits++;
        }
    }
    if (!ds_fast_match) {
        col_sampled_mask = 0;
        dep_sampled_d = 0;
        dep_sampled_s = 0;
        crop_mask = 0;
        Target* cur_src_tg[DRAW_DS_MAX_RES] = {0};
        Tex* cur_src_tx[DRAW_DS_MAX_RES] = {0};
        int cur_has_wb_watch = 0;
        u64 deferred_before = D.tex_deferred;
        u16 crop_slot_mask[2] = {0, 0}, linear_slot_mask[2] = {0, 0};
        {
            int so = 0;
            for (int s = 0; s < 2; s++) {
                int nimg = stages[s] ? stages[s]->nimages : 0;
                crop_slot_mask[s] = stage_crop_slot_mask(&cur_s[so], stage_ns[s], nimg, &linear_slot_mask[s]);
                if (!stage_crop_ok[s]) crop_slot_mask[s] = 0;
                so += stage_ns[s];
            }
        }
        // A texture upload or feedback copy can drain the preceding group.
        // Start independent work before that barrier, and overlap the first
        // use of new modules with their texture uploads. No extra descriptor
        // scan on the steady-state path or for a retry.
        if (__builtin_expect((queued_draws && !pass_start.pending) || !vm->module || (pm && !pm->module), 0) && !crop_retry)
            pipe = pipe_prepare_base(&k, stages, vm, pm, crop_slot_mask, cur_tp, cur_nt, &pending_pipe);
        int t_cur = 0, s_cur = 0;
        for (int s = 0; s < 2; s++) {
            ShaderEnt* e = stages[s];
            if (!e) continue;
            DescCtx dc = {users[s]};
            u16 cmask = crop_slot_mask[s], lmask = linear_slot_mask[s];
            for (int i = 0; i < e->nimages && nw < BIND_COUNT; i++) {
                u32 t_fb[8];
                const u32* tp;
                if (t_cur < cur_nt) {
                    tp = cur_tp[t_cur++];
                } else {
                    memset(t_fb, 0, sizeof t_fb);
                    d1_desc_value(&dc, &e->images[i].ref, 8, t_fb);
                    tp = t_fb;
                }
                int slot_clamp = i < 16 && ((cmask >> i) & 1u);
                int slot_linear = i < 16 && ((lmask >> i) & 1u);
                CropCtx cc = {slot_clamp, slot_linear, (u32)(s * 16 + i), &crop_mask, crop_params};
                TexViewMeta meta;
                TexBind b = texture_view(&e->images[i], tp, dep, stencil_written, i < 16 ? &cc : NULL, &meta);
                // VS descriptors precede PS descriptors, including in the
                // cached list. A shared image gets the wide scope first.
                b.sample_use = sampled_use(b.tg, s == 1);
                if (b.tg) {
                    any_tg_bound = 1;
                    for (u32 m = col_mask; m; m &= m - 1u) {
                        int c = __builtin_ctz(m);
                        if (col[c] == b.tg) col_sampled_mask |= (u8)(1u << c);
                    }
                    if (dep == b.tg) {
                        if (b.is_depth) dep_sampled_d = 1;
                        if (b.is_stencil) dep_sampled_s = 1;
                    }
                }
                if (ntb < DRAW_DS_MAX_RES) {
                    cur_src_tg[ntb] = meta.src_tg;
                    cur_src_tx[ntb] = meta.src_tx;
                }
                cur_has_wb_watch |= meta.wb_watched;
                tb[ntb] = b;
                tb_idx[nw] = ntb;
                ntb++;
                bindings[nw] = (DsBinding){.view = b.view, .layout = sample_layout,
                                           .binding = e->images[i].binding, .type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE};
                nw++;
            }
            for (int i = 0; i < e->nsamplers && nw < BIND_COUNT; i++) {
                u32 sv_fb[8] = {0};
                const u32* sp;
                if (s_cur < cur_ns) {
                    sp = cur_s[s_cur++];
                } else {
                    d1_desc_value(&dc, &e->samplers[i].ref, 4, sv_fb);
                    sp = sv_fb;
                }
                tb_idx[nw] = -1;
                bindings[nw] = (DsBinding){.sampler = get_sampler(sp, e->samplers[i].is_cmp),
                                           .binding = e->samplers[i].binding, .type = VK_DESCRIPTOR_TYPE_SAMPLER};
                nw++;
            }
        }
        if (!D.recording) { skip("batch ended while binding textures"); goto out; }
        // Upload pressure or an unsubmitted GPU writer. Give the next slot one
        // chance. Descriptor-pool and crop retries share this budget.
        if (D.tex_deferred != deferred_before && !texture_retried) {
            texture_retried = 1;
            flush_locked_mode(0);
            goto retry;
        }

        compute_pass_use(col, col_sampled_mask, dep, dep_sampled_d, dep_sampled_s,
                         depth_written, stencil_written, want_col_use, &want_dep_use);
        if (any_tg_bound) {
            VkImageLayout dep_layout = img_use_layout(want_dep_use);
            VkImageLayout dep_ro_layout = D.dep_ro_layout;
            VkImageLayout col_fb_layout = img_use_layout(IMG_COLOR_GENERAL);
            for (int i = 0; i < nw; i++) {
                if (tb_idx[i] < 0) continue;
                const TexBind* b = &tb[tb_idx[i]];
                if (!b->tg) continue;
                if (b->tg == dep) bindings[i].layout = dep_layout;
                else if (target_in_col(b->tg, col)) bindings[i].layout = col_fb_layout;
                else if (b->tg->depth) bindings[i].layout = dep_ro_layout;
            }
        }
        set = descriptor_set(nw, bindings);
        if (!set) {
            // Submit without waiting for the GPU and retry in the next pool.
            D.ds_full++;
            flush_locked_mode(0);
            goto retry;
        }
        if (!crop_retry && draw_cache_on() && fit_ds_cache && !g_cap_on &&
            D.tex_deferred == deferred_before && D.flushes + 1 == ds_batch &&
            ntb == cur_nt && ntb <= DRAW_DS_MAX_RES && cur_ns <= DRAW_DS_MAX_RES) {
            D.last_ds.valid = 1;
            D.last_ds.batch = ds_batch;
            D.last_ds.pass_id = 0;
            D.last_ds.vs = vs;
            D.last_ds.ps = ps;
            D.last_ds.tg_gen = D.tg_gen;
            D.last_ds.tex_gen = D.tex_gen;
            D.last_ds.dma_gen = D.dma_gen;
            D.last_ds.used_touched = D.now;
            D.last_ds.depth_written = depth_written;
            D.last_ds.stencil_written = stencil_written;
            memcpy(D.last_ds.col, col, sizeof col);
            D.last_ds.dep = dep;
            D.last_ds.set = set;
            D.last_ds.ntb = ntb;
            D.last_ds.nsmp = cur_ns;
            u64 min_exp = ~0ull, max_chk = 0;
            u8 nstg = 0;
            if (ntb) {
                memcpy(D.last_ds.tb, tb, (size_t)ntb * sizeof tb[0]);
                for (int k = 0; k < ntb; k++) {
                    memcpy(D.last_ds.raw_t[k], cur_tp[k], 32);
                    D.last_ds.src_tg[k] = cur_src_tg[k];
                    D.last_ds.src_wstamp[k] = cur_src_tg[k] ? cur_src_tg[k]->wstamp : 0;
                    D.last_ds.src_gen[k] = cur_src_tg[k] ? cur_src_tg[k]->gen : 0;
                    if (cur_src_tg[k]) D.last_ds.src_tg_idx[nstg++] = (u8)k;
                    Tex* tx = cur_src_tx[k];
                    D.last_ds.src_tx[k] = tx;
                    if (tx) {
                        if (!tx->live || !tx->img || !tx->checked) {
                            min_exp = 0;
                        } else if (min_exp != 0) {
                            u64 exp = tx->checked + 500000000ull;
                            if (exp < min_exp) min_exp = exp;
                            if (tx->checked > max_chk) max_chk = tx->checked;
                        }
                    }
                }
            }
            D.last_ds.min_tx_expire = min_exp;
            D.last_ds.max_tx_chk = max_chk;
            D.last_ds.n_src_tg = nstg;
            if (cur_ns) memcpy(D.last_ds.raw_s, cur_s, (size_t)cur_ns * 16);
            D.last_ds.col_sampled_mask = col_sampled_mask;
            D.last_ds.dep_sampled_d = dep_sampled_d;
            D.last_ds.dep_sampled_s = dep_sampled_s;
            D.last_ds.dep_layout = img_use_layout(want_dep_use);
            D.last_ds.crop_mask = crop_mask;
            if (crop_mask) {
                u32 top_slot = 32u - (u32)__builtin_clz(crop_mask);
                memcpy(D.last_ds.crop_params, crop_params, top_slot * sizeof crop_params[0]);
            }
            D.last_ds.has_wb_watch = cur_has_wb_watch;
            D.last_ds.nwb_watch = __atomic_load_n(&g_nwb_watch, __ATOMIC_RELAXED);
        } else if (draw_cache_on()) {
            D.last_ds.valid = 0;
        }
    }

    // pipeline: a translation shared with the same code at another address uses that one's module.
    // Use the fast crop_uv=0 module whenever no bound texture in that stage needs UV cropping, and
    // lazily specialize a crop_uv=1 module only when crop_mask has a bit set for that stage.
    int need_vs_crop = (crop_mask & 0xFFFFu) != 0;
    int need_ps_crop = pm && ((crop_mask >> 16) != 0);
    int vs_has_crop = vm->base_has_crop_uv || need_vs_crop;
    int ps_has_crop = pm && (pm->base_has_crop_uv || need_ps_crop);
    VkShaderModule vs_mod = VK_NULL_HANDLE, ps_mod = VK_NULL_HANDLE;
    int crop_fallback = 0;
    if (need_vs_crop && !vm->base_has_crop_uv) {
        if (!vm->crop_module &&
            d1_render_ensure_crop_spirv(vs, users[0], NULL) == 0 && vm->crop_spirv) {
            vm->crop_module = draw_module(vm->crop_spirv, vm->crop_spirv_words);
            if (vm->crop_module) D.crop_mods++;
        }
        vs_mod = vm->crop_module;
        if (!vs_mod) { stage_crop_ok[0] = 0; crop_fallback = 1; }
    } else {
        vs_mod = base_module(vs, vm);
    }
    if (pm) {
        if (need_ps_crop && !pm->base_has_crop_uv) {
            if (!pm->crop_module &&
                d1_render_ensure_crop_spirv(ps, users[1], ctx) == 0 &&
                pm->crop_spirv) {
                pm->crop_module = draw_module(pm->crop_spirv, pm->crop_spirv_words);
                if (pm->crop_module) D.crop_mods++;
            }
            ps_mod = pm->crop_module;
            if (!ps_mod) { stage_crop_ok[1] = 0; crop_fallback = 1; }
        } else {
            ps_mod = base_module(ps, pm);
        }
    }
    if (crop_fallback) {
        if (!crop_retry) {
            D.last_ds.valid = 0;
            D.crop_fallbacks++;
            crop_retry = 1;
            goto rebind_ds;
        }
        skip("crop shader module");
        goto out;
    }
    if (!vs_mod || (pm && !ps_mod)) { skip("shader module"); goto out; }
    // A crop specialization or attachment feedback loop always wins, even if preparation
    // changed the target table or retried descriptor binding.
    u16 fb_bits = 0;
    if (D.feedback_loop_ok) {
        for (u32 m = col_mask; m; m &= m - 1u)
            if (want_col_use[__builtin_ctz(m)] == IMG_COLOR_GENERAL) { fb_bits |= 2u; break; }
        if (dep && want_dep_use == IMG_DEPTH_GENERAL) fb_bits |= 4u;
    }
    u16 want_dc = (u16)((k.state.depth_clamp & 1u) | fb_bits);
    if (k.vs != vs_mod || k.ps != ps_mod || k.state.depth_clamp != want_dc) {
        k.vs = vs_mod;
        k.ps = ps_mod;
        k.state.depth_clamp = want_dc;
        pipe = get_pipeline(&k, vm, pm, &pending_pipe);
    }
    if (!pipe && !pending_pipe) { skip("pipeline"); goto out; }

    // index data (check static DEVICE_LOCAL VRAM cache before falling back to guest memory)
    VkBuffer ibuf = VK_NULL_HANDLE;
    u64 ioff = 0;
    VkIndexType itype = di->index_size == 4 ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16;
    u32 count = di->count;
    int indexed = di->index_addr != 0;
    static void* ind_tmp; static u64 ind_tmp_len;
    u64 ind_cpu = (m && m->stream_index) ? (u64)(uintptr_t)(D.sh_map + (di->index_addr - SHADOW_VA)) : di->index_addr;  // where the CPU reads indices (quads, restart rewrites)
    if (indexed && !(m && m->stream_index) && D.ndma && dma_dst_overlap(di->index_addr, (u64)di->count * di->index_size) && (prim == 19 || (prim == 3 || prim == 5 || prim == 6))) {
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
        u64 ib_bytes = (u64)count * di->index_size;
        if (m && m->stream_index) {
            ibuf = D.sh_vram_ok ? D.sh_vram_buf : D.sh_buf;
            ioff = di->index_addr - SHADOW_VA;
        } else if (!vram_ib_lookup(di->index_addr, ib_bytes, &ibuf, &ioff)) {
            if (d1_vk_guest_buffer(di->index_addr, ib_bytes, &ibuf, &ioff)) { skip("index buffer not GPU-visible"); goto out; }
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

    // Assemble push constants & flattened loads BEFORE ensure_pass() so any static VB promotion
    // to D.vram_slab (vkCmdCopyBuffer) happens outside the render pass and is covered by the
    // single pre-pass BarList.
    int push_crop = D.crop_uv_on && (vs_has_crop || ps_has_crop || (pm && pm->cascade));
    union {
        u8 bytes[GCN_PUSH_CROP_SIZE];
        struct {
            u64 table;
            u32 uv[16];
            u32 up[16];
            u64 fv;
            u64 fp;
            u32 crop_mask;
            float cascade;
            u64 crop_bda;
        } s;
    } push;
    _Static_assert(sizeof(push.s) == GCN_PUSH_CROP_SIZE, "push struct matches GCN_PUSH_CROP_SIZE");
    push.s.cascade = 0;
    push.s.table = D.table_dev;
    {
        memcpy(push.s.uv, m ? m->user[0] : &sh[0x4C], 64);
        if (ps) memcpy(push.s.up, m ? m->user[1] : &sh[0x0C], 64);
        else memset(push.s.up, 0, 64);
        int fdm = D.flat_dump_m, flat = D.flat_on;
        int umask_on = D.user_mask_on;
        u16 vmask = (umask_on && vs) ? vs->raw_user_mask : 0xFFFFu;
        u16 pmask = (umask_on && ps) ? ps->raw_user_mask : 0xFFFFu;
        if (D.vram_ok) vram_poll_cpu_invalidations();
        if (D.sh_ok || D.vram_ok || D.direct_vsharp_on) {
            snap_user_vsharps(push.s.uv, vmask, vs ? vs->user_vsharp_mask : 0);
            if (ps) snap_user_vsharps(push.s.up, pmask, ps->user_vsharp_mask);
        }
        if (D.nact && fdm != 3) { redirect_user(push.s.uv, vmask); if (ps) redirect_user(push.s.up, pmask); }
        if (!m && fdm == 1 && flat) { redirect_user_dumps(push.s.uv, vmask); if (ps) redirect_user_dumps(push.s.up, pmask); }
        u64 fv = m ? split_resolve_flat(vs, m->flat[0], (m->flat_new & 1) != 0) : flat_fill(vs, &sh[0x4C]);
        u64 fp = m ? split_resolve_flat(ps, m->flat[1], (m->flat_new & 2) != 0) : (ps ? flat_fill(ps, &sh[0x0C]) : 0);
        if (flat) { g_flat_draws++; if ((vs && vs->unflat) || (ps && ps->unflat)) g_unflat_draws++; }
        if (__builtin_expect(D.flat_chk, 0)) {
            if (fv) flat_compare(vs, (const u32*)(D.sh_map + (fv - SHADOW_VA)), push.s.uv, "VS");
            if (fp) flat_compare(ps, (const u32*)(D.sh_map + (fp - SHADOW_VA)), push.s.up, "PS");
        }
        if (__builtin_expect(D.sun.limit && ps && scr_w == 1 && scr_h == 1 && col_mask == 1 &&
                             cfmt[0] == VK_FORMAT_R32G32B32A32_SFLOAT, 0))
            cascade_fit(ps, users[1], &fp, &push.s.cascade);
        if (__builtin_expect(D.sun.addr && ps && any_color, 0))
            cascade_resolve(ps, users[1], push.s.up, tb_ptr, ntb, &push.s.cascade);
        int direct_flat = D.direct_flat_on;
        if (direct_flat && ((vs && vs->nflat && !fv) || (ps && ps->nflat && !fp))) {
            skip("flat shadow block unavailable");
            goto out;
        }
        push.s.fv = fv ? (direct_flat ? D.sh_dev + (fv - SHADOW_VA) : fv) : 0;
        push.s.fp = fp ? (direct_flat ? D.sh_dev + (fp - SHADOW_VA) : fp) : 0;
        if (__builtin_expect(push_crop, 0)) {
            u64 crop_bda = 0;
            if (crop_mask) {
                u32 top_slot = 32u - (u32)__builtin_clz(crop_mask);
                u32 cbytes = top_slot * 32u;
                u32 cneed = (cbytes + 63u) & ~63u;
                if ((u64)D.sh_off + cneed <= D.sh_end) {
                    memcpy(D.sh_map + D.sh_off, crop_params, cbytes);
                    crop_bda = D.sh_dev + D.sh_off;
                    D.sh_off += cneed;
                } else {
                    crop_mask = 0;
                }
            }
            push.s.crop_mask = crop_mask;
            push.s.crop_bda = crop_bda;
            if (vs_has_crop || ps_has_crop) D.crop_draws++;
        }
    }

    int tb_same_pass_ok = ds_fast_match && D.rendering && !D.buf_wr_stage &&
                          D.last_ds.pass_id == D.pass_id;
    ensure_pass_ex(col, slice, want_col_use, dep, want_dep_use, tb_ptr, ntb, tb_same_pass_ok, NULL, pipe,
                   col_sampled_mask, col_mask, dep_sampled_d, dep_sampled_s, depth_written, stencil_written);
    D.pass_col_dirty_mask |= col_mask;
    D.pass_col_sampled_mask |= col_sampled_mask;
    if (dep) {
        if (depth_written) D.pass_dep_dirty |= 1u;
        if (stencil_written) D.pass_dep_dirty |= 2u;
        if (dep_sampled_d) D.pass_dep_sampled |= 1u;
        if (dep_sampled_s) D.pass_dep_sampled |= 2u;
    }
    prepare_pass_draw(pending_pipe != NULL);
    if (dep_sampled_s && stencil_intent && !stencil_written) D.stencil_keep_reads++;
    if (D.last_ds.valid && D.last_ds.set == set && D.last_ds.batch == ds_batch)
        D.last_ds.pass_id = D.pass_id;

    if (original_ps && !ps) D.depth_no_ps++;
    // Captures and full profiling need the current pipeline immediately.
    if (__builtin_expect(g_cap_on || g_gpu_prof == GPU_PROF_ALL, 0)) {
        if (queued_draws) drain_draws();
        if (pending_pipe) {
            pipe = pipe_resolve(pending_pipe, vm, pm);
            pending_pipe = NULL;
            if (!pipe) { skip("pipeline"); goto out; }
        }
    }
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
    if (scaled_depth) {
        vp.x *= 2; vp.y *= 2; vp.width *= 2; vp.height *= 2;
        sx0 *= 2; sy0 *= 2; sx1 *= 2; sy1 *= 2;
    }
    if (sx1 > (s32)D.pass_extent.width || !sx1) sx1 = (s32)D.pass_extent.width;
    if (sy1 > (s32)D.pass_extent.height || !sy1) sy1 = (s32)D.pass_extent.height;
    if (sx0 >= sx1 || sy0 >= sy1) { skip("empty scissor"); goto out; }
    DynState n;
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
        n.dbt = 0;
        n.dlo = 0;
        n.dhi = 0;
        if (D.depth_bounds_ok) {
            // DB_DEPTH_CONTROL.DEPTH_BOUNDS_ENABLE: pixels whose stored depth is outside
            // DB_DEPTH_BOUNDS_MIN/MAX are dropped (the game limits each light's screen rectangle to the
            // depth range the light can reach this way)
            n.dbt = dep && (dctl & 8);
            if (__builtin_expect(n.dbt, 0)) {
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
            if (__builtin_expect(dep && (su & 0x1800), 0)) {
                int front = (su & 0x800) != 0;
                sl = f32(ctx[front ? 0x2E0 : 0x2E2]) / 16.0f;
                c = f32(ctx[front ? 0x2E1 : 0x2E3]);
                if (D.bias_clamp_ok) cl = f32(ctx[0x2DF]);
                if (c != c) c = 0;
                if (sl != sl) sl = 0;
                if (cl != cl) cl = 0;
            }
            n.bias[0] = c; n.bias[1] = cl; n.bias[2] = sl;
        }
        n.blend_const[0] = f32(ctx[0x105]);  // CB_BLEND_RED
        n.blend_const[1] = f32(ctx[0x106]);  // CB_BLEND_GREEN
        n.blend_const[2] = f32(ctx[0x107]);  // CB_BLEND_BLUE
        n.blend_const[3] = f32(ctx[0x108]);  // CB_BLEND_ALPHA
        {
            // DB_DEPTH_CONTROL stencil bits, DB_STENCIL_CONTROL ops, DB_STENCILREFMASK(_BF) ref / masks
            n.sten = dep && dep->aview && (dctl & 1);
            if (n.sten || !g_dyn_ok) {
                u32 sc = ctx[0x10B], rm = ctx[0x10C], rmb = (dctl & 0x80) ? ctx[0x10D] : ctx[0x10C];
                u32 ff = (dctl >> 8) & 7;
                u32 fb = (dctl & 0x80) ? (dctl >> 20) & 7 : ff;
                u32 scb = (dctl & 0x80) ? sc >> 12 : sc;
                n.sop[0][0] = stencil_op(sc & 15, rm); n.sop[0][1] = stencil_op((sc >> 4) & 15, rm);
                n.sop[0][2] = stencil_op((sc >> 8) & 15, rm); n.sop[0][3] = ff;
                n.sop[1][0] = stencil_op(scb & 15, rmb); n.sop[1][1] = stencil_op((scb >> 4) & 15, rmb);
                n.sop[1][2] = stencil_op((scb >> 8) & 15, rmb); n.sop[1][3] = fb;
                n.cmask[0] = (rm >> 8) & 0xff; n.cmask[1] = (rmb >> 8) & 0xff;
                n.wmask[0] = (rm >> 16) & 0xff; n.wmask[1] = (rmb >> 16) & 0xff;
                n.ref[0] = stencil_ref(sc & 0xfff, rm, ff, n.dte);
                n.ref[1] = stencil_ref(scb & 0xfff, rmb, fb, n.dte);
                if (sclear) {
                    for (int f = 0; f < 2; f++) {
                        n.sop[f][0] = n.sop[f][1] = n.sop[f][2] = VK_STENCIL_OP_REPLACE;
                        n.sop[f][3] = VK_COMPARE_OP_ALWAYS;
                        n.wmask[f] = (ctx[0x10C] >> 16) & 0xff;
                        n.ref[f] = ctx[0x00A] & 0xff;
                    }
                }
            }
        }
    }

    u32 inst = di->instances ? di->instances : 1;
    if ((u64)count * inst > (64ull << 20)) {  // garbage counts would keep the GPU busy until the driver resets it
        static int warned;
        if (warned++ < 8) d1_log("[draw] skipped a draw of %u vertices x %u instances (looks like bad state)", count, inst);
        skip("huge draw");
        goto out;
    }
    u32 push_size = push_crop ? GCN_PUSH_CROP_SIZE : GCN_PUSH_SIZE;
    if (__builtin_expect(pending_pipe || queued_draws || pass_start.pending, 0)) {
        queue_draw(pipe, pending_pipe, vm, pm, set, push.bytes, push_size, &n,
                   indexed, ibuf, ioff, itype, count, inst);
    } else {
        record_draw(pipe, set, push.bytes, push_size, &n, indexed, ibuf, ioff, itype, count, inst);
    }
    {
        Slot* sl = &D.slot[D.cur];
        u64* r = sl->recent[sl->ndraw % 8];
        r[0] = vs ? vs->addr : 0; r[1] = ps ? ps->addr : 0;
        sl->ndraw++;
        if ((u64)count * inst > sl->big_n) { sl->big_n = (u64)count * inst; sl->big_vs = r[0]; sl->big_ps = r[1]; }
    }
    if (__builtin_expect(D.prof_idx >= 0, 0)) {
        GpuProfPass* pp = &D.slot[D.cur].prof_pass[D.prof_idx];
        pp->draws++;
        if ((g_gpu_prof == GPU_PROF_TIMING || g_gpu_prof == GPU_PROF_SAMPLE) && !pp->ps_addr && ps)
            pp->ps_addr = ps->addr;
        if (g_gpu_prof == GPU_PROF_ALL && !pp->ps_addr && ps) {
            pp->ps_addr = ps->addr;
            if (g_last_pipe_stats.valid) pp->stats = g_last_pipe_stats;
            pp->sh_stats = (ProfShaderStats){
                .nblocks = ps->nblocks,
                .n_mul_legacy = ps->n_mul_legacy,
                .n_exec_sel = ps->n_exec_sel,
                .n_mimg = ps->n_mimg,
                .emits_kill = ps->emits_kill,
                .is_structured = ps->is_structured,
                .has_loops = ps->has_loops,
                .crop_uv = (u8)(ps_has_crop != 0),
                .valid = 1,
            };
        } else if (g_gpu_prof == GPU_PROF_ALL && !pp->stats.valid && g_last_pipe_stats.valid && (!ps || ps->addr == pp->ps_addr)) {
            pp->stats = g_last_pipe_stats;
        }
    }
    D.buf_rd_stage |= VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                      (indexed ? VK_PIPELINE_STAGE_2_INDEX_INPUT_BIT : 0);
    g_last_drawn = D.draws - 1 - g_cap_base;
    if (__builtin_expect(g_cap_on, 0)) {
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
    for (u32 m = col_mask; m; m &= m - 1u) {
        int i = __builtin_ctz(m);
        target_written(col[i], VK_IMAGE_ASPECT_COLOR_BIT, n.sc, D.wctr);
    }
    // Linear (tile 8) color targets may be read back on the CPU: coalesce writebacks per render
    // pass (flushed once in end_rendering()) and skip display buffers unless capturing because
    // d1_vk_present() reads Target.img directly in VRAM.
    if (__builtin_expect(wb_col_mask != 0, 0)) {
        static int wb = -1;
        if (wb < 0) wb = getenv("D1_NO_WRITEBACK") == NULL;
        int cap = d1_capture_active && d1_capture_active();
        for (u32 m = wb ? wb_col_mask : 0u; m; m &= m - 1u) {
            int i = __builtin_ctz(m);
            if (!cap && d1_video_display_index(col[i]->addr) >= 0) continue;
            u32 bpp = fmt_bytes(col[i]->fmt), pitch = ((ctx[0x319 + i * 15] & 0x7ff) + 1) * 8;
            if (!bpp || pitch < col[i]->w) continue;
            if (col[i]->wb_dirty) {
                col[i]->wb_pitch = pitch;
                col[i]->wb_draws++;
                D.writebacks_coalesced++;
            } else {
                col[i]->wb_dirty = 1;
                col[i]->wb_pitch = pitch;
                col[i]->wb_draws = 1;
                col[i]->wb_vs = vs ? vs->addr : 0;
                col[i]->wb_ps = ps ? ps->addr : 0;
                if (D.nwb < 16) D.wb_list[D.nwb++] = col[i];
            }
        }
    }
    // Keep the original alias ownership and generation order even for KEEP.
    if (dep && (depth_written || stencil_intent))
        target_written(dep, draw_ds_aspects(&n), n.sc, D.wctr);
out:
    g_holding = 0; draw_unlock();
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
    int p2d = d1_draw_promote_1d();
    struct { int img; VkImageViewType t; u32 layers; } v[6] = {
        {p2d ? 0 : 2, p2d ? VK_IMAGE_VIEW_TYPE_2D : VK_IMAGE_VIEW_TYPE_1D, 1}, {0, VK_IMAGE_VIEW_TYPE_2D, 1}, {1, VK_IMAGE_VIEW_TYPE_3D, 1},
        {0, VK_IMAGE_VIEW_TYPE_CUBE, 6}, {p2d ? 0 : 2, p2d ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_1D_ARRAY, 1}, {0, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 1}};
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
    // Clear placeholders once and transition them permanently to SHADER_READ_ONLY_OPTIMAL
    // (or GENERAL under D1_NO_LAYOUT_OPT=1) so draws need zero barriers for placeholders.
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    vkBeginCommandBuffer(D.cb, &bi);
    g_dyn_ok = 0;
    BarList bl = {0};
    for (int i = 0; i < 3; i++) {
        D.ph_state[i] = (ImgState){0};
        img_use(&bl, D.ph_img[i], &D.ph_state[i], VK_IMAGE_ASPECT_COLOR_BIT, IMG_XFER_DST);
    }
    D.ph_ustate = (ImgState){0};
    img_use(&bl, D.ph_uimg, &D.ph_ustate, VK_IMAGE_ASPECT_COLOR_BIT, IMG_XFER_DST);
    bar_flush(&bl);
    VkClearColorValue grey = {{0.5f, 0.5f, 0.5f, 1.0f}};
    const char* fill = getenv("D1_TEX_FILL");  // experiment: "r,g,b,a" in 0..1 for the stand-in texture
    if (fill) sscanf(fill, "%f,%f,%f,%f", &grey.float32[0], &grey.float32[1], &grey.float32[2], &grey.float32[3]);
    VkImageSubresourceRange rr = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS};
    for (int i = 0; i < 3; i++)
        vkCmdClearColorImage(D.cb, D.ph_img[i], D.ph_state[i].layout, &grey, 1, &rr);
    VkClearColorValue z = {.uint32 = {0, 0, 0, 0}};
    VkImageSubresourceRange urr = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdClearColorImage(D.cb, D.ph_uimg, D.ph_ustate.layout, &z, 1, &urr);
    BarList bl2 = {0};
    for (int i = 0; i < 3; i++)
        img_use(&bl2, D.ph_img[i], &D.ph_state[i], VK_IMAGE_ASPECT_COLOR_BIT, IMG_SAMPLE_GFX);
    img_use(&bl2, D.ph_uimg, &D.ph_ustate, VK_IMAGE_ASPECT_COLOR_BIT, IMG_SAMPLE_GFX);
    bar_flush(&bl2);
    vkEndCommandBuffer(D.cb);
    VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, NULL, 0, NULL, NULL, 1, &D.cb, 0, NULL};
    pthread_mutex_lock(d1vk_lock());
    VkResult r = vkQueueSubmit(d1vk_queue(), 1, &si, D.fence);
    pthread_mutex_unlock(d1vk_lock());
    CK(r);
    vkWaitForFences(D.dev, 1, &D.fence, 1, UINT64_MAX);
    vkResetFences(D.dev, 1, &D.fence);
    vkResetCommandPool(D.dev, D.pool, 0);
    // Keep the permanent graphics visibility recorded by the second barrier.
    return 0;
}

// Keep the Vulkan payload byte-for-byte compatible with previous releases.
_Static_assert(sizeof(VkPipelineCacheHeaderVersionOne) == 32, "unexpected Vulkan cache header ABI");
static VkPipelineCacheHeaderVersionOne pcache_header;
static int pcache_valid(const void* data, size_t n) {
    return n >= sizeof pcache_header && !memcmp(data, &pcache_header, sizeof pcache_header);
}

#ifdef __linux__
#include <errno.h>
#include <sys/file.h>
#include <sys/xattr.h>
// A checksum on the inode travels with the atomic rename. Older files and
// filesystems without xattrs still get device and header checks.
static const char pcache_attr[] = "user.d1native.cache.v1";
static int pcache_owner = -1;

static FILE* pcache_reader(void) {
    int fd = open(D.pcache_path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return NULL;
    struct stat st;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_uid == geteuid() && !(st.st_mode & 022)) {
        FILE* f = fdopen(fd, "rb");
        if (f) return f;
    }
    close(fd);
    errno = EACCES;
    return NULL;
}

static int pcache_intact(FILE* f, const void* data, size_t n) {
    u64 meta[2];
    ssize_t size = fgetxattr(fileno(f), pcache_attr, meta, sizeof meta);
    if (size < 0) return errno == ENODATA || errno == ENOTSUP;
    return size == sizeof meta && meta[0] == n && meta[1] == hash_bytes(data, n);
}
#endif

static void pcache_open(void) {
    const char* x = getenv("XDG_CACHE_HOME");
    const char* home = getenv("HOME");
    char dir[sizeof D.pcache_path];
    int len;
    if (x && *x) len = snprintf(dir, sizeof dir, "%s/d1native", x);
    else if (home && *home) len = snprintf(dir, sizeof dir, "%s/.cache/d1native", home);
    else return;
    if (len < 0 || len + sizeof "/pipelines.bin" > sizeof D.pcache_path) return;
    snprintf(D.pcache_path, sizeof D.pcache_path, "%s/pipelines.bin", dir);
    mkdir(dir, 0700);
    VkPhysicalDeviceProperties pp;
    vkGetPhysicalDeviceProperties(d1vk_physical(), &pp);
    pcache_header = (VkPipelineCacheHeaderVersionOne){sizeof pcache_header, VK_PIPELINE_CACHE_HEADER_VERSION_ONE,
                                                       pp.vendorID, pp.deviceID};
    memcpy(pcache_header.pipelineCacheUUID, pp.pipelineCacheUUID, VK_UUID_SIZE);
#ifdef __linux__
    // Take a nonblocking lease before reading either file. A second instance
    // can replay both, but cannot later overwrite the first one's additions.
    pcache_owner = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    struct stat st;
    if (pcache_owner < 0 || fstat(pcache_owner, &st) || st.st_uid != geteuid() || (st.st_mode & 022)) {
        if (pcache_owner >= 0) close(pcache_owner);
        pcache_owner = -1;
        d1_log("[draw] pipeline cache directory unavailable or unsafe");
        return;
    }
    if (flock(pcache_owner, LOCK_EX | LOCK_NB)) {
        close(pcache_owner);
        pcache_owner = -1;
        D.pcache_readonly = 1;
        d1_log("[draw] pipeline cache directory busy or lock unavailable, read only");
    }
    FILE* f = pcache_reader();
    if (!f && errno != ENOENT) {
        D.pcache_readonly = 1;
        d1_log("[draw] pipeline cache unreadable, preserving existing file");
    }
#else
    FILE* f = fopen(D.pcache_path, "rb");
#endif
    void* data = NULL;
    size_t bytes = 0;
    if (f) {
        long n = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
        VkPipelineCacheHeaderVersionOne h;
        if (n < 0 || fseek(f, 0, SEEK_SET) ||
            (n >= (long)sizeof h && !fread(&h, sizeof h, 1, f))) {
            D.pcache_readonly = 1;
            d1_log("[draw] pipeline cache read failed, preserving existing file");
        } else if (n < (long)sizeof h || !pcache_valid(&h, sizeof h)) {
            d1_log("[draw] pipeline cache header incompatible or truncated (%ld bytes)", n);
        } else if (!(data = malloc(n)) || fread((u8*)data + sizeof h, 1, n - sizeof h, f) != n - sizeof h) {
            D.pcache_readonly = 1;
            d1_log("[draw] pipeline cache payload read failed, preserving existing file");
        } else {
            memcpy(data, &h, sizeof h);
            bytes = n;
#ifdef __linux__
            if (!pcache_intact(f, data, bytes)) {
                d1_log("[draw] pipeline cache size or checksum mismatch, starting empty");
                bytes = 0;
            }
#endif
        }
        fclose(f);
    }
    VkPipelineCacheCreateInfo ci = {VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO, NULL, 0, bytes, bytes ? data : NULL};
    VkResult r = vkCreatePipelineCache(D.dev, &ci, NULL, &D.pcache);
    if (r && bytes) {
        d1_log("[draw] pipeline cache import failed (%d), retrying empty", r);
        ci.initialDataSize = 0; ci.pInitialData = NULL;
        r = vkCreatePipelineCache(D.dev, &ci, NULL, &D.pcache);
    }
    free(data);
    if (r) {
        D.pcache = VK_NULL_HANDLE;
        d1_log("[draw] pipeline cache creation failed (%d)", r);
        return;
    }
    // Even a successful import can yield an empty cache. Its reported size
    // is diagnostic only. Pipeline feedback below measures actual reuse.
    size_t available = 0;
    if (vkGetPipelineCacheData(D.dev, D.pcache, &available, NULL)) available = 0;
    D.pcache_bytes = bytes;
    d1_log("[draw] pipeline cache: %s (%zu bytes supplied, %zu reported by driver)",
           D.pcache_path, ci.initialDataSize, available);
}

static int pcache_write(const void* data, size_t n) {
    char tmp[540];
#ifdef __linux__
    snprintf(tmp, sizeof tmp, "%s.XXXXXX", D.pcache_path);
    int fd = mkstemp(tmp);
    if (fd < 0) return 0;
    FILE* f = fdopen(fd, "wb");
    if (!f) { close(fd); unlink(tmp); return 0; }
#else
    snprintf(tmp, sizeof tmp, "%s.tmp", D.pcache_path);
    FILE* f = fopen(tmp, "wb");
    if (!f) return 0;
#endif
    int ok = fwrite(data, 1, n, f) == n;
#ifdef __linux__
    if (ok) {
        u64 meta[] = {n, hash_bytes(data, n)};
        if (fsetxattr(fd, pcache_attr, meta, sizeof meta, 0) && errno != ENOTSUP) ok = 0;
        if (ok) ok = !fflush(f) && !fdatasync(fd);
    }
#endif
    ok &= fclose(f) == 0;
#ifdef __linux__
    // Cache sizes are opaque. Preserve the last larger generation on a
    // shrink, without preventing the driver from storing a compacted cache.
    if (ok && n < D.pcache_bytes) {
        char previous[540], backup[560];
        snprintf(previous, sizeof previous, "%s.previous", D.pcache_path);
        snprintf(backup, sizeof backup, "%s.previous", tmp);
        ok = !link(D.pcache_path, backup);
        if (ok) {
            ok = !rename(backup, previous);
            // A retry can name the same inode twice, making rename a no-op.
            unlink(backup);
        }
    }
#endif
    if (ok && !rename(tmp, D.pcache_path)) {
#ifdef __linux__
        if (n < D.pcache_bytes)
            d1_log("[draw] pipeline cache shrank from %zu to %zu bytes, retained previous generation",
                   D.pcache_bytes, n);
#endif
        D.pcache_bytes = n;
        return 1;
    }
    remove(tmp);
    return 0;
}
// Serialize after actual compile opportunities, not every new in-memory key.
// A driver may still update its cache on fast hits. Save those changes at exit.
static pthread_mutex_t g_pcache_m = PTHREAD_MUTEX_INITIALIZER;
static void pcache_save(int exiting) {
    pthread_mutex_lock(&g_pcache_m);
    unsigned mask = exiting ? PCACHE_COMPILE | PCACHE_HIT : PCACHE_COMPILE;
    if (!D.pcache || D.pcache_readonly || !(atomic_load_explicit(&D.pcache_pending, memory_order_acquire) & mask)) {
        pthread_mutex_unlock(&g_pcache_m);
        return;
    }
    // Completions during serialization must remain pending for the next save.
    unsigned pending = atomic_exchange_explicit(&D.pcache_pending, 0, memory_order_acq_rel);
    size_t n = 0;
    int saved = 0;
    // The cache can grow between queries while a worker is compiling.
    // Retry VK_INCOMPLETE once, including on the final save before exit.
    VkResult r = VK_SUCCESS;
    for (int attempt = 0; attempt < 2; attempt++) {
        r = vkGetPipelineCacheData(D.dev, D.pcache, &n, NULL);
        if (r || n < sizeof pcache_header) break;
        void* buf = malloc(n);
        if (!buf) break;
        r = vkGetPipelineCacheData(D.dev, D.pcache, &n, buf);
        if (r == VK_SUCCESS && pcache_valid(buf, n)) saved = pcache_write(buf, n);
        free(buf);
        if (r != VK_INCOMPLETE) break;
    }
    if (!saved) {
        atomic_fetch_or_explicit(&D.pcache_pending, pending, memory_order_release);
        d1_log("[draw] pipeline cache save failed (Vulkan %d, %zu bytes), previous file retained", r, n);
    }
    pthread_mutex_unlock(&g_pcache_m);
}

static void configure_batching(void) {
    const char* e = getenv("D1_BATCH_DRAWS");
    int limit = e ? atoi(e) : 1800;
    D.batch_draws = limit > 0 ? (u32)limit : 0;
    D.first_budget_ns = 0;
#ifdef __linux__
    const char* first = getenv("D1_FIRST_BATCH_US");
    if (!D.batch_draws || !D.tl || g_gpu_prof || getenv("D1_GPU_SYNC") ||
        !first || *first < '1' || *first > '9') return;
    char* end;
    unsigned long us = strtoul(first, &end, 10);
    if (*end || us > UINT32_MAX) return;
    D.first_budget_ns = us * 1000ull;
    d1_log("[draw] experimental first batch after %lu us at a pass boundary when capped", us);
#endif
}

int d1_draw_init(void) {
    if (getenv("D1_NO_DRAW")) { d1_log("[draw] draws are not executed (D1_NO_DRAW)"); return 0; }
    D.dev = d1vk_device();
    D.pd = d1vk_physical();
    D.table_dev = d1vk_mem_table();
    D.depth_bounds_ok = d1vk_depth_bounds();
    D.bias_clamp_ok = d1vk_bias_clamp();
    D.depth_clamp_ok = d1vk_depth_clamp();
    D.sep_ds_layout_ok = d1vk_sep_ds_layout();
    D.direct_ds_copy = d1vk_direct_ds_copy();
    D.feedback_loop_ok = d1vk_feedback_loop();
    D.dual_src_blend_ok = d1vk_dual_src_blend();
    D.write_watch_on = ww_init();
    D.ww_seen_seq = ww_dirty_seq();
    D.ww_tex_seen_seq = ww_tex_dirty_seq();
    D.full_target_copies = getenv("D1_FULL_TARGET_COPIES") != NULL;
    D.layout_opt_ok = layout_opt();
    D.merge_passes = !getenv("D1_NO_PASS_MERGE");
    D.fragment_targets = D.layout_opt_ok && !getenv("D1_WIDE_SAMPLE_BARRIERS");
    D.fragment_depth = D.fragment_targets && !getenv("D1_WIDE_DEPTH_BARRIERS");
    D.readonly_stencil = D.layout_opt_ok && !getenv("D1_CONSERVATIVE_STENCIL") && !getenv("D1_STENCIL_ONES");
    D.sample_layout = img_use_layout(IMG_SAMPLE_GFX);
    D.dep_ro_layout = img_use_layout(IMG_DEPTH_RO);
    D.pipe_exec_props = d1vk_pipe_exec_props();
    vkGetPhysicalDeviceMemoryProperties(d1vk_physical(), &D.mprops);
    for (int i = 0; i < NSLOT; i++) {
        Slot* sl = &D.slot[i];
        VkCommandPoolCreateInfo cpi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL, 0, d1vk_queue_family()};
        CK(vkCreateCommandPool(D.dev, &cpi, NULL, &sl->pool));
        VkCommandBuffer cbs[3];
        VkCommandBufferAllocateInfo cai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, sl->pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 3};
        CK(vkAllocateCommandBuffers(D.dev, &cai, cbs));
        sl->cb = cbs[0];
        sl->pre_cb = cbs[1];
        sl->tex_cb = cbs[2];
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
        D.max_aniso = pp.limits.maxSamplerAnisotropy;
        D.max_lod_bias = pp.limits.maxSamplerLodBias;
        D.max_push = pp.limits.maxPushConstantsSize;
        D.sun.limit = pp.limits.maxImageDimension2D;
        for (int i = 0; i < 2; i++)
            if (D.sun.limit > pp.limits.maxViewportDimensions[i]) D.sun.limit = pp.limits.maxViewportDimensions[i];
        if (D.sun.limit > pp.limits.maxFramebufferWidth) D.sun.limit = pp.limits.maxFramebufferWidth;
        if (D.sun.limit > pp.limits.maxFramebufferHeight) D.sun.limit = pp.limits.maxFramebufferHeight;
        D.crop_uv_on = D.max_push >= GCN_PUSH_CROP_SIZE && !getenv("D1_NO_SHADOW") && !getenv("D1_NO_CROP_UV");
        VkPhysicalDeviceFeatures2 pf = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        vkGetPhysicalDeviceFeatures2(d1vk_physical(), &pf);
        D.aniso_ok = pf.features.samplerAnisotropy != 0 && D.max_aniso >= 1.0f;
        D.ts_period = pp.limits.timestampPeriod;
        D.tsok = pp.limits.timestampComputeAndGraphics && D.ts_period > 0;
        for (int i = 0; i < NSLOT && D.tsok; i++) {
            VkQueryPoolCreateInfo qi = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, NULL, 0, VK_QUERY_TYPE_TIMESTAMP, 2};
            if (vkCreateQueryPool(D.dev, &qi, NULL, &D.slot[i].qp)) D.tsok = 0;
        }
        if (gpu_prof_opt() && D.tsok) {
            int ok = 1;
            for (int i = 0; i < NSLOT && ok; i++) {
                VkQueryPoolCreateInfo pqi = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, NULL, 0,
                                             VK_QUERY_TYPE_TIMESTAMP, GPU_PROF_MAX_PASSES * 2};
                if (vkCreateQueryPool(D.dev, &pqi, NULL, &D.slot[i].prof_qp) != VK_SUCCESS) ok = 0;
                else {
                    D.slot[i].prof_pass = calloc(GPU_PROF_MAX_PASSES, sizeof(GpuProfPass));
                    if (!D.slot[i].prof_pass) ok = 0;
                }
            }
            if (!ok) {
                for (int i = 0; i < NSLOT; i++) {
                    D.slot[i].prof_qp = VK_NULL_HANDLE;
                    free(D.slot[i].prof_pass); D.slot[i].prof_pass = NULL;
                }
                g_gpu_prof = 0;
                d1_log("[draw] GPU profiler disabled: failed to allocate per-pass timestamp query pools");
            } else {
                g_prof_last_frame = 1;
            }
        } else if (g_gpu_prof > 0 && !D.tsok) {
            g_gpu_prof = 0;
            d1_log("[draw] GPU profiler disabled: GPU does not support timestamps");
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
    VkPushConstantRange pcr = {VK_SHADER_STAGE_ALL_GRAPHICS, 0, D.crop_uv_on ? GCN_PUSH_CROP_SIZE : GCN_PUSH_SIZE};
    VkPipelineLayoutCreateInfo pli = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, NULL, 0, 1, &D.dsl, 1, &pcr};
    CK(vkCreatePipelineLayout(D.dev, &pli, NULL, &D.pl));
    if (!getenv("D1_NO_PIPELINE_CACHE")) pcache_open();
    VkDescriptorPoolSize ps[2] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, MAX_SETS * 32}, {VK_DESCRIPTOR_TYPE_SAMPLER, MAX_SETS * 32}};
    VkDescriptorPoolCreateInfo dpi = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, NULL, 0, MAX_SETS, 2, ps};
    for (int i = 0; i < NSLOT; i++) CK(vkCreateDescriptorPool(D.dev, &dpi, NULL, &D.slot[i].dpool));
    // upload ring (CPU-cached host memory so dma_read_upto never stalls on WC reads)
    VkBufferCreateInfo ubi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, UPLOAD_SIZE, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_SHARING_MODE_EXCLUSIVE};
    CK(vkCreateBuffer(D.dev, &ubi, NULL, &D.up_buf));
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(D.dev, D.up_buf, &mr);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, find_host_cached_mem(mr.memoryTypeBits)};
    CK(vkAllocateMemory(D.dev, &ai, NULL, &D.up_mem));
    CK(vkBindBufferMemory(D.dev, D.up_buf, D.up_mem, 0));
    CK(vkMapMemory(D.dev, D.up_mem, 0, UPLOAD_SIZE, 0, (void**)&D.up_map));
    if (make_placeholders()) return -1;
    // texture staging
    if (!getenv("D1_NO_TEX")) {
        __atomic_store_n(&D.tex_on, stage_create(&D.stage, TEX_STAGE), __ATOMIC_RELAXED);
        VkFormatProperties fp;
        vkGetPhysicalDeviceFormatProperties(d1vk_physical(), VK_FORMAT_BC1_RGBA_UNORM_BLOCK, &fp);
        D.bc_ok = (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) != 0;
        {
            VkImageFormatProperties ifp3d;
            D.bc3d_ok = D.bc_ok && vkGetPhysicalDeviceImageFormatProperties &&
                        vkGetPhysicalDeviceImageFormatProperties(d1vk_physical(), VK_FORMAT_BC5_UNORM_BLOCK,
                            VK_IMAGE_TYPE_3D, VK_IMAGE_TILING_OPTIMAL,
                            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 0, &ifp3d) == VK_SUCCESS;
        }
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
        u64 auto_b = vram > (2ull << 30) ? (vram - (1536ull << 20)) * 3 / 4 : (1ull << 30);
        if (auto_b < (1ull << 30)) auto_b = 1ull << 30;
        if (auto_b > (6ull << 30)) auto_b = 6ull << 30;
        D.tex_budget = bud ? (u64)atoi(bud) << 20 : auto_b;
        d1_log("[draw] textures: up to %lu MB of GPU memory (%lu MB on this GPU, %s)", D.tex_budget >> 20, vram >> 20,
               D.mem_budget_ok > 0 ? "less when the GPU runs short" : "the driver doesn't report free memory");
        if (!D.tex_on) d1_log("[draw] no staging memory for textures: they show as grey");
        else if (!D.bc_ok) d1_log("[draw] this GPU can't sample BC-compressed images: most textures show as grey");
    }
    // shadow copies: CPU-cached host-visible staging mirrored into DEVICE_LOCAL VRAM per batch
    if (!getenv("D1_NO_SHADOW")) {
        VkBufferCreateInfo sbi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, SHADOW_SIZE,
                                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                      VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                  VK_SHARING_MODE_EXCLUSIVE};
        VkMemoryRequirements smr;
        VkMemoryAllocateFlagsInfo saf = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, NULL, VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, 0};
        if (vkCreateBuffer(D.dev, &sbi, NULL, &D.sh_buf) == VK_SUCCESS) {
            vkGetBufferMemoryRequirements(D.dev, D.sh_buf, &smr);
            VkMemoryAllocateInfo sai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &saf, smr.size, find_host_cached_mem(smr.memoryTypeBits)};
            if (vkAllocateMemory(D.dev, &sai, NULL, &D.sh_mem) == VK_SUCCESS && vkBindBufferMemory(D.dev, D.sh_buf, D.sh_mem, 0) == VK_SUCCESS &&
                vkMapMemory(D.dev, D.sh_mem, 0, SHADOW_SIZE, 0, (void**)&D.sh_map) == VK_SUCCESS) {
                const char* nsv = getenv("D1_NO_SHADOW_VRAM");
                int sh_vram_en = !(nsv && *nsv && strcmp(nsv, "0"));
                if (sh_vram_en) {
                    VkBufferCreateInfo vbi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, SHADOW_SIZE,
                                              VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                              VK_SHARING_MODE_EXCLUSIVE};
                    VkMemoryRequirements vmr;
                    if (vkCreateBuffer(D.dev, &vbi, NULL, &D.sh_vram_buf) == VK_SUCCESS) {
                        vkGetBufferMemoryRequirements(D.dev, D.sh_vram_buf, &vmr);
                        u32 vmt = d1vk_find_mem(vmr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
                        VkMemoryAllocateInfo vai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &saf, vmr.size, vmt};
                        if (vmt != ~0u && vkAllocateMemory(D.dev, &vai, NULL, &D.sh_vram_mem) == VK_SUCCESS &&
                            vkBindBufferMemory(D.dev, D.sh_vram_buf, D.sh_vram_mem, 0) == VK_SUCCESS) {
                            VkBufferDeviceAddressInfo vda = {VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, NULL, D.sh_vram_buf};
                            D.sh_dev = vkGetBufferDeviceAddress(D.dev, &vda);
                            D.sh_vram_ok = 1;
                        } else {
                            vkDestroyBuffer(D.dev, D.sh_vram_buf, NULL);
                            D.sh_vram_buf = VK_NULL_HANDLE;
                            if (D.sh_vram_mem) { vkFreeMemory(D.dev, D.sh_vram_mem, NULL); D.sh_vram_mem = VK_NULL_HANDLE; }
                        }
                    }
                } else {
                    d1_log("[draw] D1_NO_SHADOW_VRAM: shadow VRAM mirror disabled");
                }
                if (!D.sh_vram_ok) {
                    VkBufferDeviceAddressInfo da = {VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, NULL, D.sh_buf};
                    D.sh_dev = vkGetBufferDeviceAddress(D.dev, &da);
                }
                d1vk_set_extra_map(SHADOW_VA, SHADOW_SIZE, D.sh_dev);
                D.sh_ok = d1vk_extra_ok();
                if (!D.sh_ok) D.sh_vram_ok = 0;
            }
        }
        if (!D.sh_ok) {
            D.crop_uv_on = 0;
            d1_log("[draw] descriptor-table shadow copies are unavailable; falling back to ordered writes");
        }
    }
    // The pipeline layout, cache, depth format and crop mode are final.
    // Replay can overlap the remaining buffer allocation and setup.
    prewarm_start();
    pipe_async();
    atomic_store_explicit(&D.frame_id, 1, memory_order_relaxed);
    // Static VB/IB DEVICE_LOCAL VRAM cache slab (up to 1.5 GiB, capped by the driver budget;
    // at most 256 MiB in fixed chunks, the remainder in the exact-span allocator).
    {
        const char* nv = getenv("D1_NO_VRAM_CACHE");
        int vram_en = !(nv && *nv && strcmp(nv, "0"));
        if (!vram_en) {
            d1_log("[draw] D1_NO_VRAM_CACHE: static VB/IB VRAM cache disabled");
        } else {
            u64 vram_total = 0;
            for (u32 i = 0; i < D.mprops.memoryHeapCount; i++)
                if ((D.mprops.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) &&
                    D.mprops.memoryHeaps[i].size > vram_total)
                    vram_total = D.mprops.memoryHeaps[i].size;
            u64 slab_sz = VRAM_CACHE_MAX_SIZE;
            if (D.mem_budget_ok > 0) {
                u64 room = vram_room();
                // Keep at least three quarters of the available budget for textures,
                // targets and other clients. Without budget reporting retain the old tiers.
                if (room >= (3072ull << 20)) slab_sz = (room / 4) & ~((128ull << 20) - 1);
                else if (room >= (2048ull << 20)) slab_sz = 512ull << 20;
                else if (room >= (1024ull << 20)) slab_sz = 256ull << 20;
                else if (room >= (512ull << 20)) slab_sz = 128ull << 20;
                else slab_sz = 0;
            } else if (vram_total >= (8ull << 30)) {
                slab_sz = 768ull << 20;
            } else if (vram_total >= (6ull << 30)) {
                slab_sz = 512ull << 20;
            } else if (vram_total >= (4ull << 30)) {
                slab_sz = 256ull << 20;
            } else {
                slab_sz = 128ull << 20;
            }
            if (slab_sz > VRAM_CACHE_MAX_SIZE) slab_sz = VRAM_CACHE_MAX_SIZE;
            slab_sz &= ~VRAM_CHUNK_MASK;
            // Retry the previous tier if the driver cannot allocate a larger single buffer.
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
                                d1_log("[draw] static VB/IB VRAM cache: %lu MB DEVICE_LOCAL at 0x%lx (%u x %lu KiB chunks = %lu MB + %lu MB spans)",
                                       slab_sz >> 20, (u64)VRAM_CACHE_VA, chunk_cap, (u64)(VRAM_CHUNK_SIZE >> 10), chunk_bytes >> 20, span_bytes >> 20);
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
                if (D.vram_ok || slab_sz <= (768ull << 20)) break;
                slab_sz = 768ull << 20;
            }
        }
    }
    u32 sdefault[4] = {0x92, 0x00f00000, 0x0a500000, 0};  // clamp, linear, mip linear, maxLod 15
    draw_caches_reset();
    get_sampler(sdefault, 0);
    D.flat_on = d1_draw_flatten();
    D.direct_flat_on = d1_draw_direct_flat();
    D.direct_vsharp_on = d1_draw_direct_vsharp();
    D.flat_dump_m = flat_dump_mode();
    D.flat_chk = flat_check();
    D1CascadeOptions sun = d1_cascade_options(getenv("D1_SHADOW_SCALE"), getenv("D1_SHADOW_FILTER"));
    D.sun.scale = sun.scale;
    D.sun.limit /= sun.scale;
    if (!D.flat_on || !D.sh_ok || D.flat_chk ||
        (sun.scale == 1 && (!sun.fit || !D.crop_uv_on) && g_gpu_prof != GPU_PROF_SHADOW))
        D.sun.limit = 0;
    if (g_gpu_prof == GPU_PROF_SHADOW && !D.sun.limit)
        d1_log("[shadow-prof] directional fit detection unavailable");
    D.user_mask_on = use_user_mask() && !D.flat_chk;
    D.vsh_cache_on = use_vsh_cache();
    configure_batching();
    g_wb_sync_fn = wb_watch_sync_host_for_read;
    D.ok = 1;
    D.ce_fast_track = (D.sh_ok && d1vk_extra_ok() && D.flat_dump_m == 1 && D.flat_on && !D.flat_chk) ? 1 : 0;
    d1_log("[draw] draw execution ready (textures %s, sync2 layouts %s, feedback ext %s, write-watch %s, 1D->2D %s, UV crop %s, shadow VRAM %s, direct V# %s, depth detach %s)",
           D.tex_on ? "read from game memory" : "off: grey stand-ins",
           layout_opt() ? "optimal" : "GENERAL (D1_NO_LAYOUT_OPT)",
           D.feedback_loop_ok ? "on" : "fallback-GENERAL",
           D.write_watch_on ? "on" : "hash-fallback",
           d1_draw_promote_1d() ? "on" : "off",
           D.crop_uv_on ? "lazy" : "off",
           D.sh_vram_ok ? "on" : "off",
           d1_draw_direct_vsharp() ? "on" : "off",
           keep_unused_depth() ? "off (D1_KEEP_UNUSED_DEPTH)" : "on");
    return 0;
}

void d1_draw_stats(int exiting) {
    if (!D.ok && !D.draws) return;
    d1_log("[draw] %lu draws, %lu skipped (%s), %d targets, %d pipelines, %lu GPU batches, %lu writes and %lu fence labels kept in order on the GPU (%lu deferred, %lu coalesced, %lu flushes)",
           D.draws, D.skipped, D.skip_reason[0] ? D.skip_reason : "-", D.ntg, D.npipes, D.flushes, D.deferred, D.labels,
           D.labels_deferred, D.labels_coalesced, D.label_flushes);
    {
        int nw = __atomic_load_n(&g_nwb_watch, __ATOMIC_ACQUIRE);
        if (nw > 0) {
            char wb_buf[1024];
            int o = 0;
            for (int i = 0; i < nw && o < (int)sizeof(wb_buf) - 120; i++) {
                const WbWatch* w = &g_wb_watch[i];
                u64 vr = __atomic_load_n(&w->v_reads, __ATOMIC_RELAXED);
                u64 tr = __atomic_load_n(&w->t_reads, __ATOMIC_RELAXED);
                u64 dr = __atomic_load_n(&w->dma_reads, __ATOMIC_RELAXED);
                o += snprintf(wb_buf + o, sizeof(wb_buf) - (size_t)o, "%s[%d] 0x%lx %ux%u (%lu wb, V# %lu, T# %lu, DMA %lu)",
                              i ? " " : "", i, w->addr, w->w, w->h, w->wb_count, vr, tr, dr);
            }
            d1_log("[draw] linear writebacks: %s; skipped %lu GPU-T# (%lu KB), %lu VRAM-routed (%lu KB)",
                   wb_buf, D.wb_skipped_gpu_tex, D.wb_skipped_bytes >> 10, D.wb_vram_count, D.wb_vram_bytes >> 10);
        }
    }
    d1_log("[draw] descriptor tables: %lu private copies, %lu pointers redirected to them, %lu constant buffers copied out of command streams; %lu texture-region copies (%lu UV-cropped across %lu crop draws, %lu lazy crop modules, %lu fallbacks), %lu reinterpreted targets, %lu compute image copies, %lu compute dispatches, %lu stencil copies (%lu native sview), %lu targets copied back to game memory (%lu KB, %lu coalesced)",
           D.shadowed, D.redirected, D.cb_snaps, D.region_copies, D.region_cropped, D.crop_draws, D.crop_mods, D.crop_fallbacks, D.alias_copies, D.cs_copies, D.cs_dispatches, D.stencil_copies, D.stencil_native,
           D.writebacks, D.writeback_bytes >> 10, D.writebacks_coalesced);
    if (D.write_watch_on)
        d1_log("[draw] page write-watch: %lu faults handled, %lu pages armed",
               (unsigned long)ww_fault_count(), (unsigned long)ww_pages_armed());
    d1_log("[draw] target copies: %lu cached refreshes skipped, %lu narrowed, %lu alias imports skipped, %lu KiB payload avoided",
           D.copy_skipped, D.copy_reduced, D.alias_skipped, D.copy_bytes_saved >> 10);
    d1_log("[draw] depth/stencil transfers (maintenance8 %s): %lu direct depth, %lu direct stencil, %lu staged, %lu KiB staging reads+writes avoided",
           D.direct_ds_copy ? "on" : "off", D.direct_depth, D.direct_stencil, D.staged_ds, D.direct_ds_bytes >> 9);
    d1_log("[draw] sync2 barriers: %lu vkCmdPipelineBarrier2 calls (%lu image transitions); pass breaks: targets=%lu, use=%lu, feedback=%lu, tb_bar=%lu, buf_wr=%lu, closed=%lu; unused depth: %lu detached, %lu kept in open pass, %lu depth-only draws avoided pixel shading; %lu disjoint layer barriers saved",
           D.bar_cmds, D.bar_imgs, D.pb_targets, D.pb_use, D.pb_feedback, D.pb_tb_bar, D.pb_buf_wr, D.pb_closed,
           D.dep_detached, D.dep_preserved, D.depth_no_ps, D.layer_bar_saved);
    d1_log("[draw] target sampling: %lu fragment-only transitions, %lu sampled read scopes widened",
           D.fragment_barriers, D.sample_widened);
    d1_log("[draw] pass reuse: %lu texture splits avoided (%lu render-area pixels), %lu prefixes queued (%lu draws)",
           D.pass_merges, D.pass_merge_pixels, D.pass_prefixes, D.pass_prefix_draws);
    d1_log("[draw] depth sampling: %lu fragment-only transitions, %lu read scopes widened, %lu KEEP draws sampled native stencil",
           D.depth_fragment_barriers, D.depth_widened, D.stencil_keep_reads);
    d1_log("[draw] batches run because of: interrupt %lu, end of submission %lu, DMA copy %lu, other %lu, write clash %lu, unqueueable write %lu",
           D.why[1], D.why[2], D.why[3], D.why[0], D.why[5], D.why[6]);
    if (D.first_budget_ns)
        d1_log("[draw] first batch: %lu early submissions (%lu draws), %lu busy or unsafe boundaries skipped",
               atomic_load(&D.first_sent), atomic_load(&D.first_draws), atomic_load(&D.first_busy));
    d1_log("[draw] DMA copies: %lu GPU (%lu staged, %lu KB fill, %lu KB copy), %lu idle CPU fast-path, %lu read waits; "
           "still the old way: %lu empty/huge, %lu odd fill, %lu self-overlap, %lu not GPU memory, %lu too many/no room, %lu source drawn to",
           D.dma_gpu, D.dma_staged, D.dma_fill_bytes >> 10, D.dma_copy_bytes >> 10, D.dma_cpu_fast, D.dma_waits,
           D.dma_why[0], D.dma_why[1], D.dma_why[2], D.dma_why[3], D.dma_why[4], D.dma_why[5]);
    if (D.sh_vram_ok || D.sh_vram_copies)
        d1_log("[draw] shadow VRAM mirror: %lu copies (%lu KB)", D.sh_vram_copies, D.sh_vram_bytes >> 10);
    if (D.vram_ok || D.vram_promotions) {
        u64 vb_tot = D.vram_vb_hits + D.vram_vb_misses;
        u64 ib_tot = D.vram_ib_hits + D.vram_ib_misses;
        double vb_pct = vb_tot ? 100.0 * (double)D.vram_vb_hits / (double)vb_tot : 0.0;
        double ib_pct = ib_tot ? 100.0 * (double)D.vram_ib_hits / (double)ib_tot : 0.0;
        d1_log("[draw] VRAM VB/IB cache: chunks %lu/%u (%lu MB), spans %lu (%lu MB), "
               "VB hits/misses %lu/%lu (%.1f%%), IB hits/misses %lu/%lu (%.1f%%), %lu promotions (%lu deferred), %lu evictions, %lu invalidations",
               D.vram_chunk_entries, D.vram_chunk_cap, D.vram_chunk_bytes >> 20,
               D.vram_entries, D.vram_bytes >> 20,
               D.vram_vb_hits, D.vram_vb_misses, vb_pct,
               D.vram_ib_hits, D.vram_ib_misses, ib_pct,
               D.vram_promotions, D.vram_prom_deferred, D.vram_evictions, D.vram_invalidations);
        d1_log("[draw] VB/IB invalidations: CPU ranges %lu, queue overflow %lu, GPU writes %lu, verify %lu; "
               "CPU writes %lu, ranges drained %lu, merged %lu, overflow flushes %lu; >%lu MiB ranges %lu, chunks dropped %lu",
               D.vram_inv_cpu, D.vram_inv_overflow, D.vram_inv_gpu, D.vram_inv_verify,
               D.vram_cpu_writes, D.vram_cpu_ranges, D.vram_cpu_merged, D.vram_cpu_overflows,
               (u64)(VRAM_LARGE_RANGE_BYTES >> 20), D.vram_large_ranges, D.vram_large_chunks);
    }
    d1_log("[draw] command-processor writes put in order through the upload ring: %lu", D.cp_staged);
    prewarm_stats();
    d1_log("[draw] shader modules: %lu created, %lu identical translations reused, %.2f ms pipeline waits during uploads",
           D.modules_created, D.modules_reused, D.upload_pipe_wait_ns / 1e6);
    d1_log("[draw] pipeline workers and first-use waits: colour %lu (%.2f ms), colour+depth %lu (%.2f ms), depth %lu (%.2f ms)",
           D.pipe_builds_by_pass[0], D.pipe_wait_by_pass[0] / 1e6, D.pipe_builds_by_pass[1], D.pipe_wait_by_pass[1] / 1e6,
           D.pipe_builds_by_pass[2], D.pipe_wait_by_pass[2] / 1e6);
    if (D.target_failures || D.unbound_draws || D.disabled_draws)
        d1_log("[draw] target resolution: %lu draws with failed targets, %lu with no binding, %lu with outputs disabled",
               D.target_failures, D.unbound_draws, D.disabled_draws);
    if (D.unbound_draws)
        d1_log("[draw] unbound draws by reason (may overlap): colour format disabled %lu, colour address missing %lu, "
               "depth format disabled %lu, depth address missing %lu",
               D.unbound_color_format, D.unbound_color_base, D.unbound_depth_format, D.unbound_depth_base);
    if (D.pcache)
        d1_log("[draw] pipeline cache feedback: %u application hits, %u valid reports for %u creations, %u probes required compilation",
               D.pcache_hits, D.pcache_feedback, D.pcache_created, D.pcache_required);
    if (deferred_groups)
        d1_log("[draw] pipeline overlap: %lu draws across %lu groups, %lu with multiple jobs",
               deferred_draws, deferred_groups, deferred_multi);
    if (extended_groups)
        d1_log("[draw] pipeline lookahead: %lu groups extended, %lu extra draws, %lu additional jobs, "
               "%.2f ms before drain, %lu reached the draw limit",
               extended_groups, extended_draws, extended_jobs, extended_ns / 1e6, extended_full);
    if (D.pipe_early)
        d1_log("[draw] pipeline preparation: %lu worker builds started before texture binding", D.pipe_early);
    d1_log("[draw] blocking driver time: %.2f ms pipeline cache probes, %.2f ms synchronous builds",
           D.pipe_probe_ns / 1e6, D.pipe_sync_ns / 1e6);
    d1_log("[draw] pipelines: %lu built on worker threads, %lu taken from the driver's cache at once, %lu built on the GPU thread; %lu first-use waits (%.2f ms)",
           D.pipe_async, D.pipe_cached, D.pipe_sync, D.pipe_waits, D.pipe_wait_ns / 1e6);
    d1_log("[draw] texture bindings: %lu new descriptor sets, %lu reused within the batch, %lu batches ended early (sets used up); %lu barriers saved between DMA copies; %lu target rows copied for 1D reads (%lu direct); %lu draws with the depth bounds test; %lu depth/stencil clears limited to a scissor rectangle; %lu depth buffers grown to their colour targets",
           D.ds_new, D.ds_reuse, D.ds_full, D.dma_bar_saved, D.tex_row_copies, D.row_direct, D.depth_bounds_draws, D.partial_clears, D.depth_grown);
    d1_log("[draw] fixed-function state: %lu driver calls, %lu draws needed none; table-dump lookups: %lu found by index, %lu needed the full search, %lu found in recent dumps",
           (unsigned long)g_dyn_sets, (unsigned long)g_dyn_skips, (unsigned long)g_didx_hits, (unsigned long)g_didx_walks,
           (unsigned long)g_didx_recent);
    d1_log("[draw] stream buffers reused %lu times, %lu not copied (no room); tables same as last dump %lu, %lu not copied (no room)",
           D.snap_reuse, D.snap_fail, D.ce_same, D.ce_fail);
    if (d1_draw_flatten())
        d1_log("[draw] flattened loads: %lu per-draw blocks (%lu KB), %lu reused in batch, %lu without room; %lu V# cache hits; %lu table dumps went straight to game memory; %lu batches ended early for room",
               D.flat_fills + atomic_load_explicit(&D.flat_fills_split, memory_order_relaxed),
               (D.flat_dwords_total + atomic_load_explicit(&D.flat_dwords_split, memory_order_relaxed)) / 256,
               g_flat_reuse + atomic_load_explicit(&D.flat_reuse_split, memory_order_relaxed),
               D.flat_bad, D.vsh_cache_hits, D.ce_flat, D.why[7]);
    if (d1_draw_flatten())
        d1_log("[draw] flattened draws: %lu, %lu with loads left reading tables from memory; %lu direct-BDA V# descriptors; %lu table dumps tracked, %lu buffers read from that memory copied at draws, %lu dumps copied for user-data pointers (%lu dead user-data slots skipped); table dumps %s",
               g_flat_draws, g_unflat_draws, D.vsharp_direct, D.ce_snaps, D.dump_snaps, D.dump_copies, D.dump_user_skipped, flat_dump_mode() >= 2 ? "copied per dump (D1_FLAT_DUMP=copy)" : flat_dump_mode() == 1 ? "tracked: buffers read there are copied at each draw (default)" : "not looked at (D1_FLAT_DUMP=0)");
    if (D.tex_on) {
        d1_log("[tex] %d textures, %lu MB on the GPU (%lu Vulkan memory allocs for %lu sub-allocated images; GPU memory free: %ld MB); %lu uploads, %lu re-uploads (memory changed), %lu put off to a later batch, %lu evicted, %lu stale dropped; %lu MB untiled; not handled (dfmt/nfmt/tile/type): %s",
               g_ntex, D.tex_bytes >> 20, D.vk_allocs, D.vk_suballocs, D.mem_budget_ok > 0 ? (long)(vram_room() >> 20) : -1L, D.tex_uploads, D.tex_reuploads, D.tex_deferred, D.tex_evicted, D.tex_stale, D.tex_upload_bytes >> 20,
               D.tex_unsupported[0] ? D.tex_unsupported : "-");
        d1_log("[tex] details: reup causes (dma=%lu ww=%lu stream=%lu periodic=%lu gpu=%lu), hash-skipped=%lu, swizzle-view hits=%lu, pre-batch uploads=%lu",
               D.tex_reup_dma, D.tex_reup_ww, D.tex_reup_stream, D.tex_reup_periodic, D.tex_reup_gpu,
               D.tex_reup_skipped_hash, D.tex_swizzle_hits, D.tex_pre_uploads);
    }
    u64 worker_bytes = atomic_load_explicit(&D.tex_worker_bytes, memory_order_relaxed);
    u64 snapshot_bytes = atomic_load_explicit(&D.tex_snapshot_bytes, memory_order_relaxed);
    if (worker_bytes || snapshot_bytes)
        d1_log("[tex] detile workers wrote %lu MiB to staging, including %lu of %lu MiB from DMA snapshots",
               worker_bytes >> 20, atomic_load_explicit(&D.tex_snapshot_helped, memory_order_relaxed) >> 20,
               snapshot_bytes >> 20);
    u64 t = now_ns(), span = t - D.t_last;
    // Slot retirement can continue while the status thread prints the report.
    u64 gpu_ns = atomic_exchange_explicit(&D.gpu_ns, 0, memory_order_relaxed);
    if (span > 0) {
        double pct = 100.0 / (double)span;
        static u64 last_upload_ns;
        u64 upload_ns = D.tu_ns;
        if (D.tsok)
            d1_log("[time] of the last %.1f s: GPU busy %.0f%%, game's GPU thread waiting on the GPU %.0f%%, recording draws %.0f%% "
                   "(of which starting batches %.0f%%, texture uploads %.0f%%), submitting %.0f%%",
                   span / 1e9, gpu_ns * pct, D.wait_ns * pct, D.rec_ns * pct, D.bb_ns * pct, (upload_ns - last_upload_ns) * pct, D.fl_ns * pct);
        last_upload_ns = upload_ns;
        if (D.tsok)
            d1_log("[time] waits: for a free batch slot %.0f%%, for a DMA copy %.0f%%, for a texture's memory %.0f%% (%.0f%% inside draws); "
                   "buffer checks %lu, %lu copied (%lu KB)",
                   D.w_slot * pct, D.w_dma * pct, D.w_tex * pct, D.w_draw * pct, D.n_snap, D.n_snapcopy, D.snap_bytes >> 10);
        else
            d1_log("[time] of the last %.1f s: waiting on the GPU %.0f%%, recording draws %.0f%% (no GPU timestamps)",
                   span / 1e9, D.wait_ns * pct, D.rec_ns * pct);
    }
    if (__builtin_expect(g_gpu_prof > 0, 0)) {
        int n = 0;
        u64 other_ns = 0, other_passes = 0, other_draws = 0;
        u64 full = atomic_exchange_explicit(&g_prof_full, 0, memory_order_relaxed);
        u64 unread = atomic_exchange_explicit(&g_prof_unread, 0, memory_order_relaxed);
        u64 reversed = atomic_exchange_explicit(&g_prof_reversed, 0, memory_order_relaxed);
        u64 dropped_passes = full + unread + reversed;
        pthread_mutex_lock(&g_prof_m);
        n = g_prof_nbuckets;
        GpuProfBucket* local = gpu_prof_swap();
        ProfClasses classes = g_prof_classes;
        g_prof_classes = (ProfClasses){0};
        other_ns = g_prof_other_ns;
        other_passes = g_prof_other_passes;
        other_draws = g_prof_other_draws;
        g_prof_other_ns = g_prof_other_passes = g_prof_other_draws = 0;
        pthread_mutex_unlock(&g_prof_m);
        u64 cur_frame = atomic_load_explicit(&D.frame_id, memory_order_relaxed);
        u64 frames = cur_frame > g_prof_last_frame ? cur_frame - g_prof_last_frame : 1;
        g_prof_last_frame = cur_frame;
        u64 total_ns = other_ns, total_passes = other_passes, total_draws = other_draws;
        for (int i = 0; i < n; i++) {
            total_ns += local[i].total_ns;
            total_passes += local[i].passes;
            total_draws += local[i].draws;
        }
        if (g_gpu_prof == GPU_PROF_SHADOW) {
            for (int i = 0; i < n; i++) {
                const GpuProfBucket* b = &local[i];
                d1_log("[shadow-prof] %lu frames: directional depth %ux%u %.3f ms/f, %.2f passes/f, %.0f draws/f (%lu passes)",
                       frames, b->w, b->h, b->total_ns / (frames * 1e6),
                       (double)b->passes / frames, (double)b->draws / frames, b->passes);
            }
            if (other_passes || dropped_passes)
                d1_log("[shadow-prof] incomplete interval: %lu bucket overflow, %lu query capacity, "
                       "%lu readback failures, %lu reversed timestamps (pass counts)",
                       other_passes, full, unread, reversed);
        } else if (total_ns > 0 || n > 0 || gpu_ns > 0) {
            int top = n < 15 ? n : 15;
            for (int i = 0; i < top; i++) {
                int best = i;
                for (int j = i + 1; j < n; j++)
                    if (local[j].total_ns > local[best].total_ns) best = j;
                if (best != i) {
                    GpuProfBucket tmp = local[i];
                    local[i] = local[best];
                    local[best] = tmp;
                }
            }
            double gpu_ms = (double)gpu_ns / ((double)frames * 1e6);
            if (g_gpu_prof == GPU_PROF_SAMPLE) {
                d1_log("[gpu-sample] %lu frames, %.2f ms/f GPU busy, %lu samples (1 in %d passes), "
                       "%d buckets, %lu overflow, %lu dropped", frames, gpu_ms, total_passes,
                       PROF_SAMPLE_STRIDE, n, other_passes, dropped_passes);
            } else {
                double pass_ms = (double)total_ns / ((double)frames * 1e6);
                double nonpass_ms = gpu_ms - pass_ms;
                double pass_pct_gpu = gpu_ms > 0.0 ? 100.0 * pass_ms / gpu_ms : 0.0;
                d1_log("[gpu-prof] %lu frames: profiled passes %.2f ms/f (%.1f%% of %.2f ms/f total GPU busy), "
                       "non-pass/unaccounted %.2f ms/f (DMA/barriers/copies/writebacks) | "
                       "%.1f passes/f, %.0f draws/f (%d buckets, %lu overflow, %lu dropped):",
                       frames, pass_ms, pass_pct_gpu, gpu_ms, nonpass_ms,
                       (double)total_passes / (double)frames, (double)total_draws / (double)frames,
                       n, other_passes, dropped_passes);
            }
            if (g_gpu_prof == GPU_PROF_SAMPLE || g_gpu_prof == GPU_PROF_TIMING) {
                int sample = g_gpu_prof == GPU_PROF_SAMPLE;
                double k = (sample ? PROF_SAMPLE_STRIDE : 1) / (frames * 1e6);
                d1_log("[gpu-passes] %sms/f (observations) no draws %.3f (%lu), depth only %.3f (%lu), "
                       "one color draw %.3f (%lu), multiple color draws %.3f (%lu)",
                       sample ? "estimated " : "", classes.ns[PROF_EMPTY] * k, classes.count[PROF_EMPTY],
                       classes.ns[PROF_DEPTH] * k, classes.count[PROF_DEPTH],
                       classes.ns[PROF_SINGLE_COLOR] * k, classes.count[PROF_SINGLE_COLOR],
                       classes.ns[PROF_MULTI_COLOR] * k, classes.count[PROF_MULTI_COLOR]);
            }
            for (int i = 0; i < top; i++) {
                const GpuProfBucket* b = &local[i];
                double ms_f = (double)b->total_ns / ((double)frames * 1e6);
                if (g_gpu_prof == GPU_PROF_SAMPLE) {
                    d1_log("[gpu-sample] #%2d %ux%u %s PS 0x%010lx estimated %.3f ms/f "
                           "(%lu samples, %.1f draws per sampled pass)",
                           i + 1, b->w, b->h, prof_fmt_name(b->fmt), b->ps_addr,
                           ms_f * PROF_SAMPLE_STRIDE, b->passes, (double)b->draws / b->passes);
                    continue;
                }
                double pct_p = total_ns > 0 ? 100.0 * (double)b->total_ns / (double)total_ns : 0.0;
                double pct_g = gpu_ns > 0 ? 100.0 * (double)b->total_ns / (double)gpu_ns : 0.0;
                double pass_f = (double)b->passes / (double)frames;
                double draw_f = (double)b->draws / (double)frames;
                char pipe_buf[96] = "";
                char sh_buf[128] = "";
                if (b->stats.valid)
                    snprintf(pipe_buf, sizeof pipe_buf, " [regs=%u sass=%uB stack=%uB lmem=%uB]",
                             b->stats.regs, b->stats.bin, b->stats.stack, b->stats.lmem);
                if (b->sh_stats.valid)
                    snprintf(sh_buf, sizeof sh_buf, " (blk=%u loop=%u cfg=%s kill=%u crop=%u leg=%u sel=%u tex=%u)",
                             b->sh_stats.nblocks, b->sh_stats.has_loops,
                             b->sh_stats.is_structured ? "str" : "sw",
                             b->sh_stats.emits_kill, b->sh_stats.crop_uv,
                             b->sh_stats.n_mul_legacy, b->sh_stats.n_exec_sel, b->sh_stats.n_mimg);
                d1_log("[gpu-prof] #%2d %4ux%-4u fmt %3u (%-10s) PS 0x%010lx: %5.2f ms/f (%4.1f%% pass, %4.1f%% gpu, %5.1f passes/f, %6.0f draws/f)%s%s",
                       i + 1, b->w, b->h, (u32)b->fmt, prof_fmt_name(b->fmt), b->ps_addr,
                       ms_f, pct_p, pct_g, pass_f, draw_f, pipe_buf, sh_buf);
            }
        }
    }
    d1_log("[draw] cpu caches: targets %lu hits / %lu misses, pipe MRU %lu hits, tex memo %lu hits, desc fast-path %lu hits",
           D.tg_cache_hits, D.tg_cache_misses, D.pipe_mru_hits, D.tex_memo_hits, D.ds_fast_hits);
    D.wait_ns = D.rec_ns = D.bb_ns = D.fl_ns = 0;
    D.w_slot = D.w_dma = D.w_tex = D.w_draw = D.n_snap = D.n_snapcopy = D.snap_bytes = 0;
    D.t_last = t;
    prewarm_save();
    pcache_save(exiting);
}

void d1_draw_run(const u32* ctx, const void* msg) {
    const DrawMsg* m = msg;
    if (__builtin_expect((D.draws & 7u) == 0 || !D.now, 0)) {
        u64 t0 = now_ns();
        draw_execute_inner(ctx, NULL, NULL, m->vs, m->ps, &m->di, NULL, t0, m);
        D.rec_ns += (now_ns() - t0) * 8ull;
    } else {
        draw_execute_inner(ctx, NULL, NULL, m->vs, m->ps, &m->di, NULL, D.now, m);
    }
}

void d1_draw_execute(const u32* ctx, const u32* sh, const u32* uc, ShaderEnt* vs, ShaderEnt* ps,
                     const DrawInfo* di, const DescCache* dcache) {
    if (d1_split) { draw_send(ctx, sh, uc, vs, ps, di, dcache); return; }
    if (__builtin_expect((D.draws & 7u) == 0 || !D.now, 0)) {
        u64 t0 = now_ns();
        draw_execute_inner(ctx, sh, uc, vs, ps, di, dcache, t0, NULL);
        D.rec_ns += (now_ns() - t0) * 8ull;
    } else {
        draw_execute_inner(ctx, sh, uc, vs, ps, di, dcache, D.now, NULL);
    }
}

// ------------------------------------------------------------------------------------------
// Vulkan compute pipeline execution (d1_draw_dispatch_compute)
#define CS_PIPE_CAP 1024
#define MAX_CS_SETS 512

typedef struct {
    u64 key;
    u64 spirv_hash;
    size_t words;
    VkPipeline pipe;
    int used;
} CsPipeEnt;

static CsPipeEnt g_cs_pipes[CS_PIPE_CAP];

static int cs_ensure_state(void) {
    if (D.cs_ready > 0) return 0;
    if (D.cs_ready < 0) return -1;
    VkDescriptorSetLayoutBinding b[BIND_CS_COUNT];
    for (int i = 0; i < BIND_CS_COUNT; i++) {
        VkDescriptorType dt = i < BIND_CS_STORAGE ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE
                            : i < BIND_CS_SMP     ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
                            : i < BIND_CS_SSBO    ? VK_DESCRIPTOR_TYPE_SAMPLER
                                                  : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        b[i] = (VkDescriptorSetLayoutBinding){(u32)i, dt, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL};
    }
    VkDescriptorSetLayoutCreateInfo dl = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, NULL, 0, BIND_CS_COUNT, b};
    if (vkCreateDescriptorSetLayout(D.dev, &dl, NULL, &D.cs_dsl) != VK_SUCCESS) { D.cs_ready = -1; return -1; }
    VkPushConstantRange pcr = {VK_SHADER_STAGE_COMPUTE_BIT, 0, 160};
    VkPipelineLayoutCreateInfo pli = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, NULL, 0, 1, &D.cs_dsl, 1, &pcr};
    if (vkCreatePipelineLayout(D.dev, &pli, NULL, &D.cs_pl) != VK_SUCCESS) { D.cs_ready = -1; return -1; }
    VkDescriptorPoolSize ps[4] = {
        {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, MAX_CS_SETS * 16},
        {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, MAX_CS_SETS * 16},
        {VK_DESCRIPTOR_TYPE_SAMPLER, MAX_CS_SETS * 16},
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, MAX_CS_SETS * 16},
    };
    VkDescriptorPoolCreateInfo dpi = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, NULL, 0, MAX_CS_SETS, 4, ps};
    for (int i = 0; i < NSLOT; i++) {
        if (vkCreateDescriptorPool(D.dev, &dpi, NULL, &D.slot[i].cs_dpool) != VK_SUCCESS) {
            D.cs_ready = -1;
            return -1;
        }
    }
    D.cs_ready = 1;
    return 0;
}

static VkPipeline cs_get_pipeline(u64 key, const uint32_t* spirv, size_t words) {
    u64 sh = hash_bytes(spirv, words * sizeof(uint32_t));
    u32 idx = (u32)(((key ^ sh) * 0x9E3779B97F4A7C15ull) >> 54) & (CS_PIPE_CAP - 1u);
    for (u32 step = 0; step < CS_PIPE_CAP; step++) {
        CsPipeEnt* e = &g_cs_pipes[(idx + step) & (CS_PIPE_CAP - 1u)];
        if (e->used && e->key == key && e->spirv_hash == sh && e->words == words) return e->pipe;
        if (!e->used) {
            VkShaderModule mod = draw_module(spirv, words);
            if (!mod) return VK_NULL_HANDLE;
            VkComputePipelineCreateInfo cpi = {
                .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
                .stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0,
                          VK_SHADER_STAGE_COMPUTE_BIT, mod, "main", NULL},
                .layout = D.cs_pl,
            };
            VkPipeline pipe = VK_NULL_HANDLE;
            VkResult r = vkCreateComputePipelines(D.dev, D.pcache, 1, &cpi, NULL, &pipe);
            if (r != VK_SUCCESS || !pipe) return VK_NULL_HANDLE;
            if (D.pcache) pcache_note(0);
            *e = (CsPipeEnt){key, sh, words, pipe, 1};
            return pipe;
        }
    }
    return VK_NULL_HANDLE;
}

int d1_draw_dispatch_compute(const D1ComputeDispatch* disp) {
    if (!D.ok || !disp || !disp->spirv || !disp->spirv_words) return -1;
    if (!disp->indirect && (!disp->gx || !disp->gy || !disp->gz)) return 0;
    draw_lock();
    g_holding = 1;
    int rc = -1;
    if (cs_ensure_state() != 0) goto out;
    begin_batch();
    if (!D.ok) goto out;
    vram_poll_cpu_invalidations();
    VkPipeline pipe = cs_get_pipeline(disp->shader_key, disp->spirv, disp->spirv_words);
    if (!pipe) goto out;

    VkBuffer ind_buf = VK_NULL_HANDLE;
    u64 ind_off = 0;
    if (disp->indirect) {
        if (!disp->indirect_addr || d1_vk_guest_buffer(disp->indirect_addr, 12, &ind_buf, &ind_off) != 0)
            goto out;
    }

    end_rendering();
    Slot* sl = &D.slot[D.cur];
    if (sl->cs_ds_used >= MAX_CS_SETS) {
        flush_locked_mode(0);
        begin_batch();
        if (!D.ok) goto out;
        sl = &D.slot[D.cur];
    }
    VkDescriptorSet ds = VK_NULL_HANDLE;
    VkDescriptorSetAllocateInfo dai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, NULL, sl->cs_dpool, 1, &D.cs_dsl};
    if (vkAllocateDescriptorSets(D.dev, &dai, &ds) != VK_SUCCESS) goto out;
    sl->cs_ds_used++;

    const u32* cs_user = disp->user ? disp->user : (disp->sh ? &disp->sh[0x240] : NULL);
    DescCtx dc = {cs_user};
    BarList bl = {0};
    VkDescriptorImageInfo ii[BIND_CS_COUNT];
    VkDescriptorBufferInfo bi[16];
    VkWriteDescriptorSet wr[BIND_CS_COUNT];
    u32 nwr = 0, nbi = 0;
    Target* wr_targets[16];
    int nwr_targets = 0;

    int nimg = disp->nimages < 16 ? disp->nimages : 16;
    for (int i = 0; i < nimg && cs_user; i++) {
        u32 t[8] = {0};
        d1_desc_value(&dc, &disp->images[i].ref, 8, t);
        TexBind tb = texture_view(&disp->images[i], t, NULL, 0, NULL, NULL);
        img_use(&bl, tb.img, tb.state, tb.aspect, IMG_SAMPLE_CS);
        if (tb.tg) tb.tg->rec_batch = D.flushes + 1;
        ii[nwr] = (VkDescriptorImageInfo){VK_NULL_HANDLE, tb.view, tb.state->layout};
        wr[nwr] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, ds,
                                         (u32)(BIND_CS_IMG + i), 0, 1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                                         &ii[nwr], NULL, NULL};
        nwr++;
    }

    int nsto = disp->nstorage < 16 ? disp->nstorage : 16;
    for (int i = 0; i < nsto && cs_user; i++) {
        u32 t[8] = {0};
        if (d1_desc_value(&dc, &disp->storage[i].ref, 8, t) != 0) continue;
        u64 base = (((u64)t[0] | (u64)(t[1] & 0xff) << 32) << 8) & ((1ull << 40) - 1);
        u32 w = (t[2] & 0x3fff) + 1, h = ((t[2] >> 14) & 0x3fff) + 1;
        u32 bpe = 0, blk = 0;
        VkFormat f = tex_format((t[1] >> 20) & 0x3f, (t[1] >> 26) & 0xf, &bpe, &blk);
        Target* tg = find_target(base);
        if (!tg && f && blk == 1) tg = get_target(base, w, h, f, 0, 1, w, h, NULL);
        if (!tg || tg->depth) continue;
        img_use(&bl, tg->img, &tg->state, VK_IMAGE_ASPECT_COLOR_BIT, IMG_STORAGE_CS);
        if (tg->fresh) { tg->fresh = 0; D.tg_gen++; }
        tg->rec_batch = D.flushes + 1;
        wr_targets[nwr_targets++] = tg;
        ii[nwr] = (VkDescriptorImageInfo){VK_NULL_HANDLE, tg->view, tg->state.layout};
        wr[nwr] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, ds,
                                         (u32)(BIND_CS_STORAGE + i), 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
                                         &ii[nwr], NULL, NULL};
        nwr++;
    }

    int nsmp = disp->nsamplers < 16 ? disp->nsamplers : 16;
    for (int i = 0; i < nsmp && cs_user; i++) {
        u32 sv[8] = {0};
        d1_desc_value(&dc, &disp->samplers[i].ref, 4, sv);
        ii[nwr] = (VkDescriptorImageInfo){get_sampler(sv, disp->samplers[i].is_cmp), VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
        wr[nwr] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, ds,
                                         (u32)(BIND_CS_SMP + i), 0, 1, VK_DESCRIPTOR_TYPE_SAMPLER,
                                         &ii[nwr], NULL, NULL};
        nwr++;
    }

    int nssbo = disp->nssbo < 16 ? disp->nssbo : 16;
    for (int i = 0; i < nssbo && disp->ssbo_addr && disp->ssbo_size; i++) {
        VkBuffer sb = VK_NULL_HANDLE;
        u64 soff = 0;
        u64 saddr = disp->ssbo_addr[i], ssz = disp->ssbo_size[i];
        if (!ssz) continue;
        int wb_hit = 0;
        if (__builtin_expect(g_nwb_watch && saddr < g_wb_hi && saddr + ssz > g_wb_lo, 0)) {
            int nw_wb = __atomic_load_n(&g_nwb_watch, __ATOMIC_ACQUIRE);
            for (int wi = 0; wi < nw_wb; wi++) {
                WbWatch* w = &g_wb_watch[wi];
                if (saddr < w->end && saddr + ssz > w->addr && w->vram_only && w->vram_buf) {
                    if (!disp->writes_guest_mem && saddr >= w->addr && saddr + ssz <= w->addr + w->vram_size) {
                        sb = w->vram_buf;
                        soff = saddr - w->addr;
                        wb_hit = 1;
                    } else {
                        wb_watch_demote_one(wi);
                    }
                    break;
                }
            }
        }
        if (!wb_hit && d1_vk_guest_buffer(saddr, ssz, &sb, &soff) != 0)
            continue;
        bi[nbi] = (VkDescriptorBufferInfo){sb, soff, ssz};
        wr[nwr] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, ds,
                                         (u32)(BIND_CS_SSBO + i), 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                         NULL, &bi[nbi], NULL};
        nbi++;
        nwr++;
    }
    if (nwr) vkUpdateDescriptorSets(D.dev, nwr, wr, 0, NULL);

    // Synchronization2 compute read/write buffer hazard barriers
    int writes_buf = disp->writes_guest_mem || nssbo > 0;
    if (D.buf_wr_stage) {
        VkPipelineStageFlags2 dst_stage = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
                                          (disp->indirect ? VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT : 0);
        VkAccessFlags2 dst_access = VK_ACCESS_2_SHADER_STORAGE_READ_BIT |
                                    (writes_buf ? VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT : 0) |
                                    (disp->indirect ? VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT : 0);
        bar_add_mem(&bl, D.buf_wr_stage, D.buf_wr_access, dst_stage, dst_access);
        D.buf_wr_stage = 0;
        D.buf_wr_access = 0;
    }
    if (writes_buf && D.buf_rd_stage) {
        bar_add_mem(&bl, D.buf_rd_stage, 0,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
        D.buf_rd_stage = 0;
    }
    bar_flush(&bl);

    struct {
        u64 table;
        u32 user[32];
        u64 vs_flat;
        u64 ps_flat;
    } cs_push;
    _Static_assert(sizeof cs_push == GCN_CS_PUSH_SIZE, "compute push constant size mismatch");
    cs_push.table = D.table_dev;
    if (cs_user) memcpy(cs_push.user, cs_user, 64);
    else memset(cs_push.user, 0, 64);
    memset(&cs_push.user[16], 0, 64);
    cs_push.vs_flat = disp->flat_bda;
    cs_push.ps_flat = 0;

    vkCmdBindPipeline(D.cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vkCmdBindDescriptorSets(D.cb, VK_PIPELINE_BIND_POINT_COMPUTE, D.cs_pl, 0, 1, &ds, 0, NULL);
    vkCmdPushConstants(D.cb, D.cs_pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, GCN_CS_PUSH_SIZE, &cs_push);
    if (disp->indirect) vkCmdDispatchIndirect(D.cb, ind_buf, ind_off);
    else vkCmdDispatch(D.cb, disp->gx, disp->gy, disp->gz);

    D.buf_rd_stage |= VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
                      (disp->indirect ? VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT : 0);
    if (writes_buf) {
        D.buf_wr_stage |= VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        D.buf_wr_access |= VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        for (int i = 0; i < nssbo && disp->ssbo_addr && disp->ssbo_size; i++) {
            if (!disp->ssbo_size[i]) continue;
            vram_cache_invalidate(disp->ssbo_addr[i], disp->ssbo_size[i]);
            tex_note_write(disp->ssbo_addr[i], disp->ssbo_size[i]);
        }
    }
    if (nwr_targets) {
        D.wctr++;
        for (int i = 0; i < nwr_targets; i++)
            target_written(wr_targets[i], VK_IMAGE_ASPECT_COLOR_BIT, (VkRect2D){{0, 0}, {wr_targets[i]->w, wr_targets[i]->h}}, D.wctr);
    }
    D.cs_dispatches++;
    rc = 0;
out:
    g_holding = 0;
    draw_unlock();
    return rc;
}
