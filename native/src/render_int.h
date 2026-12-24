// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: renderer front end <-> draw execution
#pragma once
#include "d1.h"
#include "drawq.h"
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
    int writes_depth, kills;
    // flattened scalar loads (GcnFlat): filled per draw by the renderer
    GcnFlat* flat;
    int nflat, nvsh, unflat;
    u32 flat_dwords;
    uint16_t vsh[GCN_MAX_FLAT_VSHARP];
    // runtime V# format/swizzle specialization records (allocated only when nvbuf_fmts > 0)
    GcnVbufFmt* vbuf_fmts;
    int nvbuf_fmts;
    u64 img_sig;
    u32 cs_local_size[3];
    // samples of the code it was made from: the game loads shaders into memory it reuses, so a
    // later shader at the same address must not get this translation
    u32 chk[16], fchk[4];
    u32 fdwords;
    int dead;
    u32 used;  // the frame it was last drawn in
    u64 link;  // PS: hash of its input setup
    struct ShaderEnt* canon;  // the same code translated before at another address: its module is shared
    void* module;  // VkShaderModule, made on first draw (on canon, when there is one). Last: only the recording thread touches it
} ShaderEnt;
int d1_draw_flatten(void);  // shaders are translated with flattened loads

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
#define GCN_CS_PUSH_SIZE GCN_PUSH_SIZE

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

// A draw's image descriptors ([0] VS, [1] PS), read once: the translations were chosen by these words
// and the binding uses the same ones.
typedef struct { u32 t[2][STAGE_MAX_RES][8]; } DrawImages;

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
// What chooses a stage's translation, besides the code itself and the texture types. An input added to
// ps_link or lookup() in render.c belongs here and in same_stage_key() (render.c), which compares each field.
typedef struct { u64 addr, fetch; u32 ps_ena, ps_addr, colf, zero, cntl[32]; } StageKey;
static inline StageKey d1_stage_key(u64 addr, u64 fetch, u32 ps_ena, u32 ps_addr, const u32* ps_cntl, u32 colf) {
    StageKey k = {addr, fetch, ps_ena, ps_addr, d1_colf_key(colf), 0, {0}};
    for (int i = 0; ps_cntl && i < 32; i++) k.cntl[i] = ps_cntl[i];
    return k;
}

typedef struct { const u32* user; } DescCtx;
int d1_desc_value(void* ctx, const GcnRef* r, int dwords, u32 out[8]);

// The split (off with D1_DRAW_SPLIT=0): the "d1 GPU" thread reads the command streams and hands what it finds to a second
// thread, which records it (draw.c, "The split"; hle_gpu.c, recorder_run). NULL: one thread does both.
extern DrawQ* d1_split;
enum { DM_DRAW = DQ_USER, DM_CTX, DM_SYNC, DM_DROP, DM_FENCE, DM_DMA, DM_FLUSH, DM_REGION, DM_WORK, DM_FLIP, DM_RECORDED, DM_CORE };
// why the reader had to wait until the recorder had done everything so far
enum { DRAIN_WRITE, DRAIN_COPY, DRAIN_DMA, DRAIN_ROOM, DRAIN_STATS, DRAIN_SWITCH, DRAIN_N };
extern u64 d1_split_drains[DRAIN_N];
void d1_split_drain(int why);
void d1_split_signal(void);  // the game is about to learn that memory it submitted is free
int d1_split_dma(u64 dst, u64 src, u64 n);
int d1_draw_split(DrawQ* q);
void d1_draw_run(const u32* ctx, const void* msg);
void d1_draw_region(u32 r);

// draw.c
void d1_draw_execute(const u32* ctx, const u32* sh, const u32* uc, ShaderEnt* vs, ShaderEnt* ps, const DrawInfo* di, const DrawImages* img);
int d1_draw_dispatch_compute(const D1ComputeDispatch* disp);
int d1_draw_ce_dump(u64 addr, const void* src, u64 len);
void d1_draw_note_stream(u64 addr, u64 bytes);
int d1_draw_cp_write(u64 addr, const void* src, u64 len, int label);
int d1_draw_dma(u64 dst, u64 src, u64 n, int fill, u32 val);
void d1_draw_dma_read(u64 a, void* out, u64 len);
int d1_draw_dma_overlap(u64 a, u64 len);
void d1_draw_flush_why(int why);
void d1_draw_note_sync(void);  // the game's command stream flushes or waits here
u64 d1_draw_flush_async(void);
void d1_draw_wait_done(u64 v);
void d1_draw_capture_save(const char* dir);
void d1_draw_flush(void);
