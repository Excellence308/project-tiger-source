// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: renderer front end <-> draw execution
#pragma once
#include <string.h>
#include "d1.h"
#include "drawq.h"
#include "gcn_translate.h"

enum { ST_OK, ST_GAPS, ST_FAIL };
typedef struct ShaderEnt {
    // Cache line 0 (64 bytes): every field touched on a shader cache hit and draw prologue
    u64 addr, fetch;
    u64 key;            // ~0: the first translation; else the texture-type signature of a variant
    u64 sig;            // texture types (and int/float) this translation was made for
    u64 link;           // PS: hash of its input and export setup
    u64 checked_epoch;  // last code-validity epoch this entry passed code_same()
    int stage, status;
    int dead;
    int nimages;
    // Hot draw-time metadata
    int nsamplers;
    u32 dwords;
    u32 outputs;
    int writes_depth;
    struct ShaderEnt* canon;     // the same code translated before at another address: its module is shared
    struct ShaderEnt* last_var;  // most recently used texture-type variant of this base entry
    void* module;                // VkShaderModule, made on first draw
    void* crop_module;           // VkShaderModule for crop_spirv, made on first cropped draw
    u8 base_has_crop_uv;         // 1 if spirv/module was already translated with crop_uv=1 (D1_ALWAYS_CROP_UV=1)
    u8 crop_tried;               // 1 once lazy crop_uv=1 translation has been attempted on canonical entry
    uint16_t raw_user_mask;      // bit k (0..15): emitted SPIR-V may read initial push.user[k]
    uint16_t user_vsharp_mask;   // bit k (0..12): user[k..k+3] is directly used as a buffer descriptor (V#)
    // Shader compiler telemetry (populated in translate_compile(), read by D1_GPU_PROF=1)
    uint16_t nblocks;
    uint16_t n_mul_legacy;
    uint16_t n_exec_sel;
    uint16_t n_mimg;
    uint8_t cascade;
    uint8_t emits_kill;
    uint8_t is_structured;
    uint8_t has_loops;
    // flattened scalar loads (GcnFlat): filled per draw by the renderer
    GcnFlat* flat;
    int nflat, nvsh, unflat;
    u32 flat_dwords;
    // SPIR-V binaries (only needed on VkShaderModule creation)
    uint32_t* spirv;
    size_t spirv_words;
    uint32_t* crop_spirv;
    size_t crop_spirv_words;
    // Resource descriptors and V# flat offsets
    GcnResource images[GCN_MAX_RES], samplers[GCN_MAX_RES];
    uint16_t vsh[GCN_MAX_FLAT_VSHARP];
    // Runtime V# format/swizzle specialization records (allocated only when nvbuf_fmts > 0)
    GcnVbufFmt* vbuf_fmts;
    int nvbuf_fmts;
    u64 img_sig;
    u64 compiled_draw;
    u32 cs_local_size[3];
    // samples of the code it was made from: the game loads shaders into memory it reuses, so a
    // later shader at the same address must not get this translation
    u32 chk[16], fchk[4];
    u32 fdwords;
} ShaderEnt;
int d1_draw_flatten(void);        // shaders are translated with flattened loads
int d1_draw_direct_flat(void);    // flattened loads use direct 64-bit Vulkan device addresses
int d1_draw_direct_vsharp(void);  // V# descriptors carry direct 47-bit Vulkan device addresses (bit 47 flag)
int d1_draw_promote_1d(void);     // 1D/1D_ARRAY images promoted to 2D/2D_ARRAY
int d1_draw_crop_uv(void);        // dynamically uniform 2D UV crop for partial target reads

// binding layout of the one descriptor set every draw uses
#define BIND_VS_IMG 0
#define BIND_PS_IMG 16
#define BIND_VS_SMP 32
#define BIND_PS_SMP 48
#define BIND_COUNT 64
#define STAGE_MAX_RES 16

// binding layout for compute dispatches (set 0)
#define BIND_CS_IMG 0
#define BIND_CS_STORAGE 16
#define BIND_CS_SMP 32
#define BIND_CS_SSBO 48
#define BIND_CS_COUNT 64
#define GCN_CS_PUSH_SIZE 152

typedef struct {
    const uint32_t* spirv;       // translated SPIR-V compute module words
    size_t spirv_words;
    u64 shader_key;              // cache key (e.g. guest CS address ^ variant signature)
    const u32* sh;               // SH register file (user SGPRs at sh[0x240..0x24F])
    const u32* user;             // optional explicit user[16] override (defaults to &sh[0x240])
    u32 gx, gy, gz;              // direct workgroup counts (when !indirect)
    int indirect;                // 1 = vkCmdDispatchIndirect using indirect_addr
    u64 indirect_addr;           // guest address of VkDispatchIndirectCommand {x, y, z}
    const GcnResource* images;   // sampled images (T# descriptors)
    int nimages;
    const GcnResource* storage;  // storage images (T# descriptors, read/write targets)
    int nstorage;
    const GcnResource* samplers; // samplers (S# descriptors)
    int nsamplers;
    const u64* ssbo_addr;        // optional storage buffer guest addresses
    const u64* ssbo_size;        // optional storage buffer byte sizes
    int nssbo;
    u64 flat_bda;                // optional flattened scalar loads BDA (0 if unused)
    int writes_guest_mem;        // 1 if compute shader writes guest memory via BDA/SSBO
} D1ComputeDispatch;

typedef struct {
    u32 op;            // PM4 draw opcode
    u32 count;         // vertex or index count
    u64 index_addr;    // indexed draws
    u32 index_size;    // 2 or 4
    u32 instances;
} DrawInfo;

typedef struct {
    u32 gx, gy, gz;    // workgroup counts (direct dispatch)
    u32 nx, ny, nz;    // COMPUTE_NUM_THREAD_X/Y/Z
    u32 rsrc1, rsrc2;  // COMPUTE_PGM_RSRC1/2
    int indirect;      // 1 if indirect dispatch
} ComputeInfo;

// The export formats that change a translation: the packed 16-bit ones other than half floats
// (the rest export the same either way), so most pixel shaders keep one translation.
static inline u32 d1_colf_key(u32 colf) {
    u32 k = 0;
    for (int i = 0; i < 8; i++) {
        u32 f = (colf >> (4 * i)) & 15;
        if (f >= 5 && f <= 8) k |= f << (4 * i);
    }
    return k;
}
// What chooses a stage's translation, besides the code itself and the texture types.
typedef struct { u64 addr, fetch; u32 ps_ena, ps_addr, colf, zero, cntl[32]; } StageKey;
static inline StageKey d1_stage_key(u64 addr, u64 fetch, u32 ps_ena, u32 ps_addr, const u32* ps_cntl, u32 colf) {
    StageKey k = {addr, fetch, ps_ena, ps_addr, d1_colf_key(colf), 0, {0}};
    for (int i = 0; ps_cntl && i < 32; i++) k.cntl[i] = ps_cntl[i];
    return k;
}
static inline int same_stage_key(const StageKey* k, u64 addr, u64 fetch, u32 ena, u32 input, const u32* cntl, u32 colf) {
    static const u32 zero[32];
    return k->addr == addr && k->fetch == fetch && k->ps_ena == ena && k->ps_addr == input &&
           k->colf == d1_colf_key(colf) && !memcmp(k->cntl, cntl ? cntl : zero, sizeof k->cntl);
}

// The split (off with D1_DRAW_SPLIT=0): the "d1 GPU" thread reads the command streams and hands what it finds to a second
// thread, which records it (draw.c, "The split"; hle_gpu.c, recorder_run). NULL: one thread does both.
extern DrawQ* d1_split;
enum { DM_DRAW = DQ_USER, DM_CTX, DM_SYNC, DM_FENCE, DM_DMA, DM_FLUSH, DM_REGION, DM_WORK, DM_FLIP, DM_RECORDED, DM_CORE };
// why the reader had to wait until the recorder had done everything so far
enum { DRAIN_WRITE, DRAIN_COPY, DRAIN_DMA, DRAIN_ROOM, DRAIN_STATS, DRAIN_SWITCH, DRAIN_N };
extern u64 d1_split_drains[DRAIN_N];
void d1_split_drain(int why);
void d1_split_signal(void);  // the game is about to learn that memory it submitted is free
int d1_split_dma(u64 dst, u64 src, u64 n);
int d1_draw_split(DrawQ* q);
void d1_draw_run(const u32* ctx, const void* msg);
void d1_draw_region(u32 r);
void d1_draw_split_region_after_flush(void);
void d1_draw_note_sync(void);
void d1_draw_dma_seq_begin(void);
void d1_draw_dma_seq_end(void);

// Pending GPU DMA count and aggregate [lo, hi) address envelope (hi == 0 when ndma == 0).
extern int d1_draw_ndma;
extern u64 d1_draw_dma_lo, d1_draw_dma_hi;
// Cached renderer enabled flag (-1 uninit, 0 disabled, 1 enabled)
extern int d1_render_enabled_flag;

typedef struct { const u32* user; } DescCtx;
int d1_desc_value(void* ctx, const GcnRef* r, int dwords, u32 out[8]);
int d1_desc_value_slow(void* ctx, const GcnRef* r, int dwords, u32 out[8]);

static inline int d1_mem_valid_inline(u64 addr, u64 len) {
    if (__builtin_expect((addr - 1ull) < D1_GPU_VA_LIMIT - 1ull &&
                         (len - 1ull) < D1_GPU_PAGE &&
                         ((addr ^ (addr + len - 1ull)) < D1_GPU_PAGE), 1)) {
        u64 p0 = addr >> D1_GPU_PAGE_SHIFT;
        u64 w = __atomic_load_n(&d1_valid_bitmap[p0 >> 6], __ATOMIC_RELAXED);
        if (__builtin_expect((w >> (p0 & 63)) & 1, 1)) return 1;
    }
    return d1_mem_valid(addr, len);
}

static inline int d1_desc_value_fast(void* ctx, const GcnRef* r, int dwords, u32 out[8]) {
    if (__builtin_expect(r->user < 0, 0)) {
        if (r->user != -1 || dwords != 4) return -1;
        memcpy(out, r->sampler, sizeof r->sampler);
        return 0;
    }
    const u32* user = ((const DescCtx*)ctx)->user;
    int nl = r->nlevels;
    if (__builtin_expect(nl == 1, 1)) {
        u64 p = (u64)user[r->user] | ((u64)(user[r->user + 1] & 0xffu) << 32);
        u64 a = p + r->offs[0];
        u64 len = (u64)(u32)dwords * 4ull;
        if (__builtin_expect(!d1_mem_valid_inline(a, len), 0)) return -1;
        if (__builtin_expect(a < d1_draw_dma_hi && a + len > d1_draw_dma_lo, 0))
            return d1_desc_value_slow(ctx, r, dwords, out);
        if (dwords == 8) memcpy(out, (const void*)(uintptr_t)a, 32);
        else if (dwords == 4) memcpy(out, (const void*)(uintptr_t)a, 16);
        else if (__builtin_expect(dwords > 0, 1)) memcpy(out, (const void*)(uintptr_t)a, len);
        return 0;
    }
    if (nl == 0) {
        const u32* src = user + r->user;
        if (dwords == 8) memcpy(out, src, 32);
        else if (dwords == 4) memcpy(out, src, 16);
        else if (__builtin_expect(dwords > 0, 1)) memcpy(out, src, (size_t)(u32)dwords * 4u);
        return 0;
    }
    if (__builtin_expect(nl == 2, 1)) {
        u64 p = (u64)user[r->user] | ((u64)(user[r->user + 1] & 0xffu) << 32);
        u64 a0 = p + r->offs[0];
        if (__builtin_expect(!d1_mem_valid_inline(a0, 8), 0)) return -1;
        if (__builtin_expect(a0 < d1_draw_dma_hi && a0 + 8ull > d1_draw_dma_lo, 0))
            return d1_desc_value_slow(ctx, r, dwords, out);
        u64 pv;
        memcpy(&pv, (const void*)(uintptr_t)a0, 8);
        u64 a1 = (pv & 0xffffffffffull) + r->offs[1];
        u64 len = (u64)(u32)dwords * 4ull;
        if (__builtin_expect(!d1_mem_valid_inline(a1, len), 0)) return -1;
        if (__builtin_expect(a1 < d1_draw_dma_hi && a1 + len > d1_draw_dma_lo, 0))
            return d1_desc_value_slow(ctx, r, dwords, out);
        if (dwords == 8) memcpy(out, (const void*)(uintptr_t)a1, 32);
        else if (dwords == 4) memcpy(out, (const void*)(uintptr_t)a1, 16);
        else if (__builtin_expect(dwords > 0, 1)) memcpy(out, (const void*)(uintptr_t)a1, len);
        return 0;
    }
    return d1_desc_value_slow(ctx, r, dwords, out);
}

#define d1_desc_value(ctx, r, dwords, out) d1_desc_value_fast((ctx), (r), (dwords), (out))

// Pre-fetched T# descriptors from render.c's image_sig(), reused in draw.c without re-chasing pointers.
typedef struct {
    u32 img[2][STAGE_MAX_RES][8];
    u8 valid[2];
} DescCache;

// PS input linkage dirty generation (bumped by hle_gpu.c when SPI_PS_INPUT_CNTL 0x191..0x1B0 change)
extern u64 d1_ps_link_gen;

// render.c helpers
int d1_render_has_pending(void);
void d1_render_bump_code_epoch(void);
void d1_render_bump_code_epoch_range(u64 addr, u64 len);
void d1_render_poll_summary(void);
int d1_render_ensure_crop_spirv(ShaderEnt* e, const u32* user, const u32* ctx);

// Batch-scoped locking for d1 GPU thread (strict lock order: D.m -> render.c:g_lock -> vk.lock)
void d1_draw_batch_begin(void);
void d1_draw_batch_end(void);
int d1_draw_has_waiters(void);
void d1_render_batch_begin(void);
void d1_render_batch_end(void);
int d1_render_batch_pause(void);
void d1_render_batch_resume(void);
void d1_render_batch_yield(void);

// draw.c
void d1_draw_execute(const u32* ctx, const u32* sh, const u32* uc, ShaderEnt* vs, ShaderEnt* ps, const DrawInfo* di,
                     const DescCache* dcache);
int d1_draw_dispatch_compute(const D1ComputeDispatch* disp);
void d1_draw_flush(void);
int d1_draw_has_pending(void);
u64 d1_draw_frame(FrameWork* work);
int d1_draw_ce_dump(u64 addr, const void* src, u64 len);
void d1_draw_note_stream(u64 addr, u64 bytes);
int d1_draw_cp_write(u64 addr, const void* src, u64 len, int label);
int d1_draw_dma(u64 dst, u64 src, u64 n, int fill, u32 val);
void d1_draw_dma_read(u64 a, void* out, u64 len);
int d1_draw_dma_overlap(u64 a, u64 len);
void d1_draw_flush_why(int why);
u64 d1_draw_flush_async(void);
void d1_draw_wait_done(u64 v);
void d1_draw_note_gpu_write(u64 addr, u64 len);  // the command stream is about to write guest memory
void d1_draw_note_cpu_write(u64 addr, u64 len);  // host file read / write touched guest memory
void d1_draw_note_unmap(u64 addr, u64 len);      // host unmap / non-writable mprotect removed guest write access
void d1_draw_capture_save(const char* dir);
