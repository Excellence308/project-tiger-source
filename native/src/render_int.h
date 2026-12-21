// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: renderer front end <-> draw execution
#pragma once
#include "d1.h"
#include "gcn_translate.h"

enum { ST_OK, ST_GAPS, ST_FAIL };
typedef struct ShaderEnt {
    u64 addr, fetch;
    u64 key;  // ~0: the first translation; else the texture-type signature of a variant
    u64 sig;  // texture types (and int/float) this translation was made for
    int stage, status;
    u32 dwords;
    // translation (kept for drawing)
    uint32_t* spirv;
    size_t spirv_words;
    GcnResource images[GCN_MAX_RES], samplers[GCN_MAX_RES];
    int nimages, nsamplers;
    u32 outputs;
    int writes_depth;
    // flattened scalar loads (GcnFlat): filled per draw by the renderer
    GcnFlat* flat;
    int nflat, nvsh, unflat;
    u32 flat_dwords;
    uint16_t vsh[GCN_MAX_FLAT_VSHARP];
    uint16_t raw_user_mask;     // bit k (0..15): emitted SPIR-V may read initial push.user[k]
    uint16_t user_vsharp_mask;  // bit k (0..12): user[k..k+3] is directly used as a buffer descriptor (V#)
    // samples of the code it was made from: the game loads shaders into memory it reuses, so a
    // later shader at the same address must not get this translation
    u32 chk[16], fchk[4];
    u32 fdwords;
    int dead;
    u64 link;  // PS: hash of its input setup
    u64 checked_epoch;  // last code-validity epoch this entry passed code_same()
    struct ShaderEnt* canon;  // the same code translated before at another address: its module is shared
    void* module;  // VkShaderModule, made on first draw
    // lazy crop_uv=1 specialization (compiled on demand only for shaders that actually crop a target)
    uint32_t* crop_spirv;
    size_t crop_spirv_words;
    void* crop_module;    // VkShaderModule for crop_spirv, made on first cropped draw
    u8 base_has_crop_uv;  // 1 if spirv/module was already translated with crop_uv=1 (D1_ALWAYS_CROP_UV=1)
    u8 crop_tried;        // 1 once lazy crop_uv=1 translation has been attempted on canonical entry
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

typedef struct {
    u32 op;            // PM4 draw opcode
    u32 count;         // vertex or index count
    u64 index_addr;    // indexed draws
    u32 index_size;    // 2 or 4
    u32 instances;
} DrawInfo;

typedef struct { const u32* user; } DescCtx;
int d1_desc_value(void* ctx, const GcnRef* r, int dwords, u32 out[8]);

// Pre-fetched T# descriptors from render.c's image_sig(), reused in draw.c without re-chasing pointers.
typedef struct {
    u32 img[2][STAGE_MAX_RES][8];
    u8 valid[2];
} DescCache;

// PS input linkage dirty generation (bumped by hle_gpu.c when SPI_PS_INPUT_CNTL / ENA / ADDR change)
extern u64 d1_ps_link_gen;

// render.c helpers
int d1_render_has_pending(void);
void d1_render_bump_code_epoch(void);
void d1_render_poll_summary(void);
int d1_render_ensure_crop_spirv(ShaderEnt* e, const u32* user, u32 ps_ena, u32 ps_addr, const u32* ps_cntl);

// Batch-scoped locking for d1 GPU thread (strict lock order: D.m -> render.c:g_lock -> vk.lock)
void d1_draw_batch_begin(void);
void d1_draw_batch_end(void);
int d1_draw_has_waiters(void);
void d1_render_batch_begin(void);
void d1_render_batch_end(void);
int d1_render_batch_pause(void);
void d1_render_batch_resume(void);
void d1_render_batch_yield(void);

// Pending GPU DMA count (0 in the common case, lets hot readers skip cross-TU calls)
extern int d1_draw_ndma;

// draw.c
void d1_draw_execute(const u32* ctx, const u32* sh, const u32* uc, ShaderEnt* vs, ShaderEnt* ps, const DrawInfo* di,
                     const DescCache* dcache);
void d1_draw_flush(void);
int d1_draw_has_pending(void);
void d1_draw_frame(void);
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
void d1_draw_note_cpu_write(u64 addr, u64 len);  // host unmap / file read wrote guest memory
void d1_draw_capture_save(const char* dir);
