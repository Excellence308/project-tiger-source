// SPDX-License-Identifier: GPL-2.0-or-later
#define _GNU_SOURCE
void d1_kernel_wait_stats(void);
void d1_gpu_frame_stats(void);
#include <sys/stat.h>
#include <dirent.h>
#include <stdio.h>
#include <unistd.h>
// d1native: the renderer's front end. For now: the GPU register file is tracked by hle_gpu.c,
// and at every draw the shaders are translated (GCN -> SPIR-V) and cached, so a play session
// shows whether every shader the game uses translates, not only those in a capture. It also
// logs what the next steps need: display buffer tiling and the texture formats in use.
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "d1.h"
#include "d1cascade.h"
#include "gcn.h"
#include "render_int.h"
#include "vk_int.h"

#define CACHE (1 << 18)
static ShaderEnt* g_cache[CACHE];
#define FAST_SETS 512
static struct { ShaderEnt* way[2]; } g_fast[3][FAST_SETS];
static u64 g_variants, g_stale, g_cache_full, g_distinct[3], g_shared;
#define CONTENT (1 << 17)
static struct { u64 h; ShaderEnt* e; } g_content[CONTENT];
static u32 g_ncontent;
static int g_ncache;
static _Atomic u64 g_ms_x1000;  // translation time, microseconds
static u64 g_counts[3][3];
static char g_gaps[1024];
static u64 g_unflat_shaders, g_flat_shaders;
static _Atomic u64 g_crop_variants[2];
static u64 g_ps_kill, g_ps_earlyz;
static u64 g_cfg_structured, g_cfg_switch, g_cfg_loops, g_mul_legacy_total;
static u64 g_draws, g_drawable;
static _Atomic u64 g_frame_draws, g_frame_drawable, g_last_draws, g_last_drawable;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_summary_lock = PTHREAD_MUTEX_INITIALIZER;
static __thread int g_render_batch_depth;
static inline void render_lock(void) { if (__builtin_expect(!g_render_batch_depth, 0)) pthread_mutex_lock(&g_lock); }
static inline void render_unlock(void) { if (__builtin_expect(!g_render_batch_depth, 0)) pthread_mutex_unlock(&g_lock); }
static _Atomic u64 g_code_epoch = 1;
static _Atomic int g_summary_due;
// 65536-bit page bloom filter of 16 KiB guest pages that have held translated shaders.
// Lets DMA/CP writes to non-shader memory skip bumping g_code_epoch mid-frame.
static _Atomic u64 g_shader_page_bloom[1024];
int d1_render_enabled_flag = -1;

extern u64 d1_mem_maps_gen(void);
extern void d1_log_flush(void);

static inline int enabled(void) {
    int e = d1_render_enabled_flag;
    if (__builtin_expect(e < 0, 0)) {
        e = d1_vk_enabled() && !getenv("D1_NO_XLATE");
#ifdef __linux__
        if (e) gcn_translation_cache_start();
#endif
        d1_render_enabled_flag = e;
    }
    return e;
}

// Batch-scoped locking for the d1 GPU thread. Strict lock hierarchy everywhere:
//   cq_lock -> g_present_gate -> D.m -> render.c:g_lock -> vk.lock -> mem_lock
// d1_render_summary() (on d1:status/exit) acquires g_summary_lock -> g_lock and NEVER D.m.
static pthread_mutex_t g_present_gate = PTHREAD_MUTEX_INITIALIZER;
// Weak defaults so standalone render.c tests link without draw.c; draw.c provides strong symbols.
__attribute__((weak)) DrawQ* d1_split;
__attribute__((weak)) void d1_split_drain(int why) { (void)why; }

static _Thread_local int g_render_batch_drew;
static void batch_lock(void) {
    // A ready presenter holds the gate until it has D.m. Honor it on *every*
    // batch entry, including after an IRQ pause or between command buffers.
    // Otherwise a recorder can win D.m back and block on DMA before the next draw.
    if (__builtin_expect(d1_draw_has_waiters(), 0)) {
        pthread_mutex_lock(&g_present_gate);
        pthread_mutex_unlock(&g_present_gate);
    }
    d1_draw_batch_begin();
    g_render_batch_drew = 1;
    pthread_mutex_lock(&g_lock);
}
void d1_render_batch_begin(void) {
    // When split drawing is active, the reader thread must not hold D.m or g_lock
    // across command buffers: dq_put / d1_split_drain / compute dispatches / CP writes
    // must run with no locks held so they can never invert D.m -> g_lock or block the recorder.
    if (!enabled() || d1_split) return;
    if (++g_render_batch_depth == 1) batch_lock();
}
void d1_render_batch_end(void) {
    if (!g_render_batch_depth) return;
    if (--g_render_batch_depth == 0) {
        pthread_mutex_unlock(&g_lock);
        if (g_render_batch_drew) {
            g_render_batch_drew = 0;
            d1_draw_batch_end();
        }
    }
}
int d1_render_batch_pause(void) {
    if (g_render_batch_depth != 1) return 0;
    g_render_batch_depth = 0;
    pthread_mutex_unlock(&g_lock);
    if (g_render_batch_drew) {
        g_render_batch_drew = 0;
        d1_draw_batch_end();
    }
    return 1;
}
void d1_render_batch_resume(void) {
    batch_lock();
    g_render_batch_depth = 1;
}

// Publish the draw waiter only after taking the gate. When a batch sees that
// waiter, dropping both batch locks and passing through the gate lets the
// presenter acquire D.m first. A scheduler yield can race right back into D.m.
// The gate is released before requesting vk.lock, even on resize/error paths.
void d1_render_present_lock(void) {
    pthread_mutex_lock(&g_present_gate);
    d1_draw_lock();
    pthread_mutex_unlock(&g_present_gate);
}
void d1_render_batch_yield(void) {
    if (d1_render_batch_pause()) d1_render_batch_resume();
}

static inline u32 shader_page_bit(u64 pg) {
    return (u32)((pg * 0x9E3779B97F4A7C15ull) >> 48);
}
static void note_shader_pages(u64 addr, u32 dwords) {
    if (!addr || !dwords) return;
    u64 p0 = addr >> D1_GPU_PAGE_SHIFT;
    u64 p1 = (addr + (u64)dwords * 4ull - 1ull) >> D1_GPU_PAGE_SHIFT;
    for (u64 p = p0; p <= p1; p++) {
        u32 b = shader_page_bit(p);
        atomic_fetch_or_explicit(&g_shader_page_bloom[b >> 6], 1ull << (b & 63), memory_order_release);
    }
}

void d1_render_bump_code_epoch(void) {
    atomic_fetch_add_explicit(&g_code_epoch, 1, memory_order_release);
}
void d1_render_bump_code_epoch_range(u64 addr, u64 len) {
    if (!len) return;
    u64 p0 = addr >> D1_GPU_PAGE_SHIFT;
    u64 p1 = (addr + len - 1ull) >> D1_GPU_PAGE_SHIFT;
    if (p1 < p0 || p1 - p0 >= 64) {
        d1_render_bump_code_epoch();
        return;
    }
    for (u64 p = p0; p <= p1; p++) {
        u32 b = shader_page_bit(p);
        if ((atomic_load_explicit(&g_shader_page_bloom[b >> 6], memory_order_acquire) >> (b & 63)) & 1ull) {
            d1_render_bump_code_epoch();
            return;
        }
    }
}
static inline u64 current_code_epoch(void) {
    return atomic_load_explicit(&g_code_epoch, memory_order_acquire) + d1_mem_maps_gen();
}

static int always_crop_uv(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("D1_ALWAYS_CROP_UV");
        on = (e && *e && strcmp(e, "0") != 0) ? 1 : 0;
        if (on) d1_log("[render] D1_ALWAYS_CROP_UV=1: translating all shaders with crop_uv=1");
    }
    return on;
}

#define SHADER_MAX_DWORDS (1u << 16)
static u32 code_length(u64 addr, int fetch) {
    // decode up to s_endpgm (or s_setpc for a fetch shader)
    const u32* p = (const u32*)addr;
    u64 i = 0;
    for (; i < SHADER_MAX_DWORDS; ) {
        if (!d1_mem_valid_fast(addr + i * 4, 16)) return 0;
        GcnInst in;
        if (gcn_decode(p + i, 4, &in)) return 0;
        i += in.dwords;
        if (!fetch && in.enc == GCN_SOPP && in.op == 1) return (u32)i;
        if (fetch && in.enc == GCN_SOP1 && in.op == 32) return (u32)i;
    }
    return 0;
}

// A descriptor's current value, following a GcnRef from the stage's user data.
// Cold fallback for pending DMA reads or deep (>2-level) indirection chains.
__attribute__((noinline, cold))
int d1_desc_value_slow(void* ctx, const GcnRef* r, int dwords, u32 out[8]) {
    const u32* user = ((const DescCtx*)ctx)->user;
    if (!r->nlevels) {
        for (int i = 0; i < dwords; i++) out[i] = user[r->user + i];
        return 0;
    }
    u64 p = (u64)user[r->user] | ((u64)(user[r->user + 1] & 0xffu) << 32);
    for (int l = 0; l < r->nlevels; l++) {
        u64 a = p + r->offs[l];
        if (l == r->nlevels - 1) {
            u64 len = (u64)dwords * 4ull;
            if (!d1_mem_valid_fast(a, len)) return -1;
            if (__builtin_expect(!d1_draw_ndma, 1)) memcpy(out, (const void*)(uintptr_t)a, len);
            else d1_render_dma_read(a, out, len);
            return 0;
        }
        if (!d1_mem_valid_fast(a, 8)) return -1;
        u64 pv;
        if (__builtin_expect(!d1_draw_ndma, 1)) memcpy(&pv, (const void*)(uintptr_t)a, 8);
        else d1_render_dma_read(a, &pv, 8);
        p = pv & 0xffffffffffull;
    }
    return -1;
}

#undef d1_desc_value
int d1_desc_value(void* ctx, const GcnRef* r, int dwords, u32 out[8]) {
    return d1_desc_value_fast(ctx, r, dwords, out);
}
#define desc_value d1_desc_value

static inline int mem_valid_pg(u64 addr, u64 len, u64* last_pg_base) {
    if (__builtin_expect(addr < D1_GPU_VA_LIMIT && len <= D1_GPU_PAGE && (addr - *last_pg_base) <= (D1_GPU_PAGE - len), 1))
        return 1;
    if (__builtin_expect((addr - 1ull) < D1_GPU_VA_LIMIT - 1ull &&
                         (len - 1ull) < D1_GPU_PAGE &&
                         ((addr ^ (addr + len - 1ull)) < D1_GPU_PAGE), 1)) {
        u64 p0 = addr >> D1_GPU_PAGE_SHIFT;
        u64 w = __atomic_load_n(&d1_valid_bitmap[p0 >> 6], __ATOMIC_RELAXED);
        if (__builtin_expect((w >> (p0 & 63)) & 1, 1)) {
            if (p0) *last_pg_base = p0 << D1_GPU_PAGE_SHIFT;
            return 1;
        }
    }
    return d1_mem_valid(addr, len);
}

static inline int desc_value_pg(const u32* user, const GcnRef* r, int dwords, u32 out[8],
                                u64* last_pg_base, u64 dma_lo, u64 dma_hi,
                                int* last_u2, u32* last_o0, u64* last_p2) {
    int nl = r->nlevels;
    if (__builtin_expect(nl == 1, 1)) {
        u64 p = (u64)user[r->user] | ((u64)(user[r->user + 1] & 0xffu) << 32);
        u64 a = p + r->offs[0];
        u64 len = (u64)(u32)dwords * 4ull;
        if (__builtin_expect(!mem_valid_pg(a, len, last_pg_base), 0)) return -1;
        if (__builtin_expect(a < dma_hi && a + len > dma_lo, 0)) {
            DescCtx dc = {user};
            return d1_desc_value_slow(&dc, r, dwords, out);
        }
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
        u64 p1;
        if (r->user == *last_u2 && r->offs[0] == *last_o0) {
            p1 = *last_p2;
        } else {
            u64 p = (u64)user[r->user] | ((u64)(user[r->user + 1] & 0xffu) << 32);
            u64 a0 = p + r->offs[0];
            if (__builtin_expect(!mem_valid_pg(a0, 8, last_pg_base), 0)) return -1;
            if (__builtin_expect(a0 < dma_hi && a0 + 8ull > dma_lo, 0)) {
                DescCtx dc = {user};
                return d1_desc_value_slow(&dc, r, dwords, out);
            }
            u64 pv;
            memcpy(&pv, (const void*)(uintptr_t)a0, 8);
            p1 = pv & 0xffffffffffull;
            *last_u2 = r->user;
            *last_o0 = r->offs[0];
            *last_p2 = p1;
        }
        u64 a1 = p1 + r->offs[1];
        u64 len = (u64)(u32)dwords * 4ull;
        if (__builtin_expect(!mem_valid_pg(a1, len, last_pg_base), 0)) return -1;
        if (__builtin_expect(a1 < dma_hi && a1 + len > dma_lo, 0)) {
            DescCtx dc = {user};
            return d1_desc_value_slow(&dc, r, dwords, out);
        }
        if (dwords == 8) memcpy(out, (const void*)(uintptr_t)a1, 32);
        else if (dwords == 4) memcpy(out, (const void*)(uintptr_t)a1, 16);
        else if (__builtin_expect(dwords > 0, 1)) memcpy(out, (const void*)(uintptr_t)a1, len);
        return 0;
    }
    DescCtx dc = {user};
    return d1_desc_value_slow(&dc, r, dwords, out);
}

static ShaderEnt** shader_slot(u64 addr, u64 fetch, int stage, u64 key, u64 link) {
    u64 h = (addr * 0x9E3779B97F4A7C15ull) ^ (fetch * 0xC2B2AE3D27D4EB4Full) ^ (u64)stage ^ (key * 0xD6E8FEB86659FD93ull) ^ (link * 0x94D049BB133111EBull);
    // PGM addresses are 256-byte aligned. With a common link and no fetch,
    // the low bits alone give just CACHE / 256 starting slots. Fold in the
    // high product bits before probing, including for speculative PS lookups.
    h ^= h >> 32;
    for (u32 i = 0; i < CACHE; i++) {
        ShaderEnt** slot = &g_cache[(h + i) & (CACHE - 1)];
        if (!*slot) return slot;
        ShaderEnt* e = *slot;
        if (!e->dead && e->addr == addr && e->fetch == fetch && e->stage == stage && e->key == key && e->link == link) return slot;
    }
    return NULL;
}

static ShaderEnt* lookup(u64 addr, u64 fetch, int stage, u64 key, u64 link) {
    ShaderEnt** slot = shader_slot(addr, fetch, stage, key, link);
    if (!slot) return NULL;
    if (*slot) return *slot;
    if (g_ncache >= CACHE * 3 / 4) { g_cache_full++; return NULL; }
    *slot = calloc(1, sizeof **slot);
    return *slot;
}

// The image types a shader is translated for come from the descriptors bound when it is first
// seen (GCN reads the dimension and numeric type from the T# at run time). Allocate 5 bits per
// image: 3 bits for (type - 8) and 2 bits for sampled numeric class (0 float, 1 UINT, 2 SINT),
// packing slots 0..11 directly in bits 0..59 and folding slots 12..15 cleanly into 64 bits.
// Writes directly into out_t[i] so draw.c can reuse the already-fetched T# descriptors.
static inline u64 mix_image_slot(u64 sig, int i, u32 type, u32 is_int) {
    u64 code5 = (u64)(((type - 8u) & 7u) | ((is_int & 3u) << 3));
    if (__builtin_expect(i < 12, 1))
        return sig | (code5 << (5 * i));
    sig ^= (code5 + 0x9E3779B97F4A7C15ull + (u64)i) * 0xBF58476D1CE4E5B9ull;
    sig ^= sig >> 31;
    return sig == ~0ull ? ~1ull : sig;
}
static inline u64 image_sig(const GcnResource* im, int n, const u32* user, u32 out_t[STAGE_MAX_RES][8], u64* last_pg_base) {
    u64 sig = 0;
    int lim = n < STAGE_MAX_RES ? n : STAGE_MAX_RES;
    u64 dma_lo = d1_draw_dma_lo, dma_hi = d1_draw_dma_hi;
    int last_u2 = -1;
    u32 last_o0 = 0;
    u64 last_p2 = 0;
    for (int i = 0; i < lim; i++) {
        u32* d = out_t[i];
        u32 type = 9, is_int = 0;
        if (__builtin_expect(!desc_value_pg(user, &im[i].ref, 8, d, last_pg_base, dma_lo, dma_hi,
                                            &last_u2, &last_o0, &last_p2), 1)) {
            type = d[3] >> 28;
            u32 nfmt = (d[1] >> 26) & 0xFu;
            is_int = nfmt == 4u ? 1u : nfmt == 5u ? 2u : 0u;
            if (__builtin_expect(type < 8u, 0)) type = 9u;
        } else {
            memset(d, 0, 32);
        }
        sig = mix_image_slot(sig, i, type, is_int);
    }
    return sig;
}
static inline u64 vbuf_sig(const GcnVbufFmt* vb, int n, const u32* user, u64* last_pg_base) {
    u64 h = 0xcbf29ce484222325ull;
    u64 dma_lo = d1_draw_dma_lo, dma_hi = d1_draw_dma_hi;
    int last_u2 = -1;
    u32 last_o0 = 0;
    u64 last_p2 = 0;
    for (int i = 0; i < n; i++) {
        u32 d[8];
        int rc = desc_value_pg(user, &vb[i].ref, 4, d, last_pg_base, dma_lo, dma_hi,
                               &last_u2, &last_o0, &last_p2);
        u32 fmt = gcn_vbuf_format(rc ? NULL : d);
        h = (h ^ (u64)fmt) * 0x100000001b3ull;
    }
    return h;
}
static inline u64 combine_sig(u64 isig, u64 vsig, int has_vbuf) {
    if (!has_vbuf) return isig == ~0ull ? ~1ull : isig;
    u64 h = isig ^ ((vsig * 0x9E3779B97F4A7C15ull) ^ (vsig >> 27));
    h ^= h >> 33;
    h *= 0xff51afd7ed558ccdull;
    h ^= h >> 33;
    return h == ~0ull ? ~1ull : h;
}
static u64 res_img_sig(const ShaderEnt* e) {
    u64 sig = 0;
    for (int i = 0; i < e->nimages && i < STAGE_MAX_RES; i++)
        sig = mix_image_slot(sig, i, e->images[i].type, (u32)e->images[i].is_int);
    return sig;
}
static u64 res_vbuf_sig(const ShaderEnt* e) {
    u64 h = 0xcbf29ce484222325ull;
    for (int i = 0; i < e->nvbuf_fmts; i++)
        h = (h ^ (u64)e->vbuf_fmts[i].fmt) * 0x100000001b3ull;
    return h;
}
static u64 res_sig(const ShaderEnt* e) {
    return combine_sig(res_img_sig(e), res_vbuf_sig(e), e->nvbuf_fmts > 0);
}

static void code_samples(u64 addr, u32 n, u32* out, int k) {
    const u32* c = (const u32*)addr;
    for (int i = 0; i < k; i++) out[i] = n ? c[(u64)i * (n - 1) / (k - 1)] : 0;
}
static int code_same(const ShaderEnt* e) {
    u32 n = e->dwords;
    if (!n) return 1;
    if (__builtin_expect(!d1_mem_valid_inline(e->addr, (u64)n * 4ull), 0)) return 0;
    const u32* c = (const u32*)(uintptr_t)e->addr;
    u32 nm1 = n - 1u;
    for (u32 i = 0; i < 16; i++) {
        if (__builtin_expect(c[(i * nm1) / 15u] != e->chk[i], 0)) return 0;
    }
    u32 fn = e->fdwords;
    if (e->fetch && fn) {
        if (__builtin_expect(!d1_mem_valid_inline(e->fetch, (u64)fn * 4ull), 0)) return 0;
        const u32* fc = (const u32*)(uintptr_t)e->fetch;
        u32 fnm1 = fn - 1u;
        for (u32 i = 0; i < 4; i++) {
            if (__builtin_expect(fc[(i * fnm1) / 3u] != e->fchk[i], 0)) return 0;
        }
    }
    return 1;
}
static inline int is_dual_src_bf(u32 f) { return f >= 15u && f <= 18u; }
static inline int ps_dual_src(const u32* ctx) {
    if (!ctx) return 0;
    u32 b = ctx[0x1E0];  // CB_BLEND0_CONTROL
    if (!(b & (1u << 30))) return 0;
    if (is_dual_src_bf(b & 0x1fu) || is_dual_src_bf((b >> 8) & 0x1fu)) return 1;
    if (b & (1u << 29))
        return is_dual_src_bf((b >> 16) & 0x1fu) || is_dual_src_bf((b >> 24) & 0x1fu);
    return 0;
}

static inline u64 vs_link(const u32* ctx) {
    return ctx ? (u64)(ctx[0x207] & 0x00E500FFu) : 0ull;
}

static inline u64 cs_link(u32 nx, u32 ny, u32 nz, u32 rsrc2) {
    u64 h = ((u64)(nx & 0xffffu)) | ((u64)(ny & 0xffffu) << 16) | ((u64)(nz & 0xffffu) << 32);
    h ^= (u64)rsrc2 * 0x9E3779B97F4A7C15ull;
    return h | 1ull;
}

// A pixel shader's translation depends on how the vertex shader's outputs feed it
// (SPI_PS_INPUT_CNTL 0x191..0x1B0), SPI_PS_INPUT_ENA/ADDR, SPI_SHADER_COL_FORMAT,
// and whether CB_BLEND0_CONTROL uses dual-source blending (SRC1_COLOR / SRC1_ALPHA).
// The 32-dword SPI_PS_INPUT_CNTL hash is cached against d1_ps_link_gen (bumped by hle_gpu.c only
// when 0x191..0x1B0 actually change), while the other registers are mixed in on every lookup.
static inline u64 ps_link(const u32* ctx) {
    const u32* ps_cntl = &ctx[0x191];
    static u64 last_gen = ~0ull, last_cntl_hash;
    static const u32* last_ptr;
    u64 gen = d1_ps_link_gen;
    u64 ch = last_cntl_hash;
    if (__builtin_expect(gen != last_gen || ps_cntl != last_ptr, 0)) {
        ch = 0xcbf29ce484222325ull;
        for (int i = 0; i < 32; i += 2) {
            u64 w;
            memcpy(&w, ps_cntl + i, 8);
            ch = (ch ^ w) * 0x100000001b3ull;
        }
        last_gen = gen;
        last_ptr = ps_cntl;
        last_cntl_hash = ch;
    }
    u64 h = ch ^ ((u64)ctx[0x1B3] * 0x9E3779B97F4A7C15ull) ^ ((u64)ctx[0x1B4] * 0xC2B2AE3D27D4EB4Full)
               ^ ((u64)ctx[0x1C5] * 0x94D049BB133111EBull)
               ^ ((u64)ps_dual_src(ctx) * 0xBF58476D1CE4E5B9ull);
    return h | 1ull;
}

static void ps_setup(GcnShaderIn* in, const u32* ctx) {
    if (in->stage != GCN_STAGE_PS) return;
    // Destiny 1 directional shadow cascade specialization is opt-in via cascade_override.
    static int cascade = -1;
    if (cascade < 0) {
        if (getenv("D1_NO_CASCADE_OVERRIDE")) {
            cascade = 0;
        } else {
            D1CascadeOptions opt = d1_cascade_options(getenv("D1_SHADOW_SCALE"), getenv("D1_SHADOW_FILTER"));
            cascade = opt.fit ? GCN_CASCADE_FIT : 0;
            if (opt.fit && opt.scale == 2) cascade |= GCN_CASCADE_PCF;
        }
    }
    int use_cascade = d1_draw_crop_uv() && d1_draw_flatten() && cascade;
    in->cascade_override = use_cascade ? 1 : 0;
    in->cascade = use_cascade ? cascade : 0;
    in->dual_src = ps_dual_src(ctx);
    in->ps_input_ena = ctx[0x1B3];
    in->ps_input_addr = ctx[0x1B4];
    in->ps_col_format = ctx[0x1C5];
    memcpy(in->ps_input_cntl, &ctx[0x191], sizeof in->ps_input_cntl);
}

static u64 sh_addr(const u32* sh, u32 pgm) { return (u64)sh[pgm] << 8 | (u64)(sh[pgm + 1] & 0xff) << 40; }

// One producer (g_lock), one process-lifetime worker, no queue. Only the worker's
// private input, owned code copy and output cross the mutex. Never pass DescCtx,
// guest pointers, cache entries or Vulkan state to the worker.
typedef struct {
    GcnShaderIn in;
    GcnShaderOut out;
    GcnTranslation* pending;
    u32 user[16];
    int rc, unexpected_desc, defer_images;
    u64 work_us;
} PsJob;
static pthread_mutex_t g_ps_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_ps_cond = PTHREAD_COND_INITIALIZER;
static PsJob* g_ps_job;
// After a format mismatch, resume indirect shaders on the renderer until
// two successive indirect translations fit the default. Avoid repeatedly
// compiling twice on runs of array, cube, volume or integer image shaders.
static int g_ps_recover;
static struct { u64 pairs, full, resumed, retries, validated, mismatches, wait_us, work_us; } g_async;

static u64 shader_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (u64)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

// Never chase pointers on the worker. For indirect images use the translator's
// default and validate each emitted resource on the renderer before publication.
// Any other unexpected query still forces a synchronous retry.
static int snapshot_desc(void* ctx, const GcnRef* ref, int n, u32 out[8]) {
    PsJob* job = ctx;
    if (ref->nlevels && n == 8) return -1;
    if (ref->nlevels || n < 1 || n > 8 || ref->user < 0 || ref->user > 16 - n) {
        job->unexpected_desc = 1;
        return -1;
    }
    memcpy(out, job->user + ref->user, (size_t)n * sizeof(u32));
    return 0;
}

// gcn.c lazily formats VOPC names in shared slots, also used by VOP3. Prime
// them before the first translation (including an independent texture census).
static pthread_once_t g_names_once = PTHREAD_ONCE_INIT;
static void prime_shader_names(void) {
    for (unsigned op = 0; op < 256; op++) (void)gcn_op_name(GCN_VOPC, op);
}

#ifdef __linux__
static void* ps_worker(void* arg) {
    (void)arg;
    pthread_mutex_lock(&g_ps_mutex);
    for (;;) {
        while (!g_ps_job) pthread_cond_wait(&g_ps_cond, &g_ps_mutex);
        PsJob* j = g_ps_job;
        pthread_mutex_unlock(&g_ps_mutex);
        u64 start = shader_us();
        j->pending = gcn_translate_begin(&j->in, &j->out);
        j->rc = j->pending ? 0 : -1;
        if (j->pending && !gcn_translate_may_query_indirect(j->pending, j->defer_images)) {
            j->rc = gcn_translate_finish(j->pending);
            j->pending = NULL;
        }
        j->work_us = shader_us() - start;
        pthread_mutex_lock(&g_ps_mutex);
        g_ps_job = NULL;
        pthread_cond_signal(&g_ps_cond);
    }
    return NULL;
}
#endif

static int ps_worker_enabled(void) {
    static int on = -1;
    if (on >= 0) return on;
    on = 0;
#ifdef __linux__
    if (getenv("D1_SYNC_SHADERS") || sysconf(_SC_NPROCESSORS_ONLN) < 2) return 0;
    pthread_t th;
    int err = pthread_create(&th, NULL, ps_worker, NULL);
    if (err) {
        d1_log("[render] PS worker unavailable (%d), compiling synchronously", err);
        return 0;
    }
    pthread_setname_np(th, "d1 shader");
    pthread_detach(th);
    on = 1;
#endif
    return on;
}

static void ps_submit(PsJob* j, const GcnShaderIn* in, const u32* user) {
    memcpy(j->user, user, sizeof j->user);
    j->in = *in;
    j->in.desc = snapshot_desc;
    j->in.desc_ctx = j;
    j->unexpected_desc = 0;
    j->defer_images = g_ps_recover != 0;
    pthread_mutex_lock(&g_ps_mutex);
    g_ps_job = j;
    pthread_cond_signal(&g_ps_cond);
    pthread_mutex_unlock(&g_ps_mutex);
    g_async.pairs++;
}

static void ps_join(void) {
    u64 start = shader_us();
    pthread_mutex_lock(&g_ps_mutex);
    while (g_ps_job) pthread_cond_wait(&g_ps_cond, &g_ps_mutex);
    pthread_mutex_unlock(&g_ps_mutex);
    g_async.wait_us += shader_us() - start;
}

typedef struct {
    GcnShaderIn in;
    DescCtx dc;
    u64 hash;
    ShaderEnt* shared;
} ShaderCompile;

// Snapshot a paired PS before hashing so the content key and worker input
// always refer to the same bytes. No cache publication until publish_shader.
static void prepare_shader(ShaderCompile* cpl, ShaderEnt* e, u64 addr, u64 fetch, int stage, const u32* sh,
                           const u32* user, const u32* ctx, u64 key, u64 link, u32* snapshot) {
    cpl->shared = NULL;
    e->link = link;
    e->addr = addr;
    e->fetch = fetch;
    e->stage = stage;
    e->key = key;
    u32 n = code_length(addr, 0), fn = fetch ? code_length(fetch, 1) : 0;
    // The game streams shaders in and out, so the same code turns up at many addresses: reuse
    // its translation (and with it the shader module and the pipelines built from it).
    const u32* code = (const u32*)addr;
    if (snapshot && n) {
        memcpy(snapshot, code, n * sizeof(u32));
        code = snapshot;
    }
    u64 ch = 0;
    if (n) {
        ch = 0xcbf29ce484222325ull ^ ((u64)stage << 56) ^ (key * 0x9E3779B97F4A7C15ull) ^ (link * 0xC2B2AE3D27D4EB4Full);
        for (u32 i = 0; i < n; i++) ch = (ch ^ code[i]) * 0x100000001b3ull;
        ch ^= (u64)n << 40;
        if (fn) {
            const u32* f = (const u32*)fetch;
            for (u32 i = 0; i < fn; i++) ch = (ch ^ f[i]) * 0x100000001b3ull;
            ch ^= (u64)fn << 20;
        }
        for (u32 i = (u32)(ch >> 47) & (CONTENT - 1);; i = (i + 1) & (CONTENT - 1)) {
            if (!g_content[i].e) break;
            ShaderEnt* c0 = g_content[i].e;
            if (g_content[i].h == ch && c0->stage == stage && c0->key == key && c0->link == link && c0->dwords == n &&
                c0->fdwords == fn && c0->status != ST_FAIL) {
                cpl->shared = c0;
                break;
            }
        }
    }
    cpl->hash = ch;
    if (cpl->shared) {
        cpl->in = (GcnShaderIn){.code = code, .code_dwords = n, .fetch_dwords = fn};
        return;
    }
    cpl->dc.user = user;
    int img_base = stage == GCN_STAGE_PS ? BIND_PS_IMG : BIND_VS_IMG;
    int smp_base = stage == GCN_STAGE_PS ? BIND_PS_SMP : BIND_VS_SMP;
    GcnShaderIn in = {.stage = stage, .code = code, .code_dwords = n,
                      .fetch = fn ? (const u32*)fetch : NULL, .fetch_dwords = fn,
                      .vs_out_cntl = (stage == GCN_STAGE_VS && ctx) ? ctx[0x207] : 0,
                      .desc = desc_value, .desc_ctx = &cpl->dc,
                      .image_binding_base = img_base,
                      .sampler_binding_base = smp_base,
                      .flatten = d1_draw_flatten(),
                      .direct_flat = d1_draw_direct_flat(),
                      .direct_vsharp = d1_draw_direct_vsharp(),
                      .promote_1d_to_2d = d1_draw_promote_1d(),
                      .crop_uv = stage != GCN_STAGE_CS && d1_draw_crop_uv() && always_crop_uv()};
    if (stage == GCN_STAGE_CS && sh) {
        u32 nx = sh[0x207] & 0xffffu, ny = sh[0x208] & 0xffffu, nz = sh[0x209] & 0xffffu;
        in.cs_local_size[0] = nx ? nx : 1u;
        in.cs_local_size[1] = ny ? ny : 1u;
        in.cs_local_size[2] = nz ? nz : 1u;
        in.cs_pgm_rsrc2 = sh[0x213];
    }
    if (ctx) ps_setup(&in, ctx);
    cpl->in = in;
}

static void publish_shader(const ShaderCompile* cpl, ShaderEnt* e, GcnShaderOut* out, int rc, u64 epoch) {
    u64 addr = e->addr, fetch = e->fetch, ch = cpl->hash;
    u32 n = cpl->in.code_dwords, fn = cpl->in.fetch_dwords;
    int stage = e->stage;
    int sidx = stage == GCN_STAGE_PS ? 1 : stage == GCN_STAGE_CS ? 2 : 0;
    u64 key = e->key;
    g_ncache++;
    if (key != ~0ull) g_variants++;
    {   // distinct shader addresses, to tell how many translations are only other pairings
        static u64 seen[1 << 17];
        u64 k = addr ^ ((u64)sidx << 62);
        for (u32 i = (u32)((k * 0x9E3779B97F4A7C15ull) >> 47);; i = (i + 1) & ((1 << 17) - 1)) {
            if (seen[i] == k) break;
            if (!seen[i]) { seen[i] = k; g_distinct[sidx]++; break; }
        }
    }
    if (cpl->shared) {
        ShaderEnt* src = cpl->shared;
        *e = *src;
        e->addr = addr;
        e->fetch = fetch;
        e->dead = 0;
        e->last_var = NULL;
        e->checked_epoch = epoch;
        e->compiled_draw = 0;
        e->canon = src->canon ? src->canon : src;
        e->module = NULL;       // only the recording thread touches module/crop on canon
        e->crop_module = NULL;
        e->crop_spirv = NULL;
        e->crop_spirv_words = 0;
        e->crop_tried = 0;
        code_samples(addr, n, e->chk, 16);
        if (fn) code_samples(fetch, fn, e->fchk, 4);
        note_shader_pages(addr, n);
        if (fn) note_shader_pages(fetch, fn);
        g_shared++;
        return;
    }
    const char* sn = stage == GCN_STAGE_PS ? "PS" : stage == GCN_STAGE_CS ? "CS" : "VS";
    if (!n) {
        e->status = ST_FAIL;
        d1_log("[render] %s 0x%010lx: could not find the end of the shader", sn, addr);
    } else if (rc) {
        e->status = ST_FAIL;
        d1_log("[render] %s 0x%010lx: translation failed: %s", sn, addr, out->error);
    } else {
        e->status = out->unsupported ? ST_GAPS : ST_OK;
        if (out->nimages > STAGE_MAX_RES || out->nsamplers > STAGE_MAX_RES) {
            e->status = ST_GAPS;
            d1_log("[render] %s 0x%010lx: uses %d textures (max %d)", sn, addr, out->nimages, STAGE_MAX_RES);
        }
        e->spirv = out->spirv;
        e->spirv_words = out->spirv_words;
        e->base_has_crop_uv = (u8)(cpl->in.crop_uv != 0);
        out->spirv = NULL;
        memcpy(e->images, out->images, sizeof e->images);
        memcpy(e->samplers, out->samplers, sizeof e->samplers);
        e->nimages = out->nimages;
        e->nsamplers = out->nsamplers;
        e->outputs = out->outputs;
        e->writes_depth = out->writes_depth;
        if (out->nvbuf_fmts) {
            e->vbuf_fmts = malloc((size_t)out->nvbuf_fmts * sizeof *e->vbuf_fmts);
            if (e->vbuf_fmts) {
                memcpy(e->vbuf_fmts, out->vbuf_fmts, (size_t)out->nvbuf_fmts * sizeof *e->vbuf_fmts);
                e->nvbuf_fmts = out->nvbuf_fmts;
            } else {
                e->status = ST_FAIL;
            }
        }
        if (out->nflat) {
            e->flat = malloc(out->nflat * sizeof *e->flat);
            if (e->flat) { memcpy(e->flat, out->flat, out->nflat * sizeof *e->flat); e->nflat = out->nflat; }
            else e->status = ST_FAIL;
        }
        e->flat_dwords = out->flat_dwords;
        memcpy(e->vsh, out->flat_vsharp, sizeof e->vsh);
        e->nvsh = out->nflat_vsharp;
        e->raw_user_mask = out->raw_user_mask;
        e->user_vsharp_mask = out->user_vsharp_mask;
        e->nblocks = out->nblocks;
        e->n_mul_legacy = out->n_mul_legacy;
        e->n_exec_sel = out->n_exec_sel;
        e->n_mimg = out->n_mimg;
        e->cascade = out->cascade;
        e->emits_kill = out->emits_kill;
        e->is_structured = out->is_structured;
        e->has_loops = out->has_loops;
        e->unflat = out->unflat_loads;
        if (stage == GCN_STAGE_CS) {
            memcpy(e->cs_local_size, cpl->in.cs_local_size, sizeof e->cs_local_size);
        }
        g_unflat_shaders += out->unflat_loads > 0;
        g_flat_shaders += out->nflat > 0;
        if (stage == GCN_STAGE_PS) {
            if (out->emits_kill) g_ps_kill++;
            else g_ps_earlyz++;
        }
        if (out->is_structured) g_cfg_structured++;
        else g_cfg_switch++;
        if (out->has_loops) g_cfg_loops++;
        g_mul_legacy_total += out->n_mul_legacy;
        if (out->unsupported) {
            static int shown;
            if (shown++ < 32) d1_log("[render] %s 0x%010lx: not yet translated: %s", sn, addr, out->unsupported_list);
            char* tok = strtok(out->unsupported_list, " ");
            while (tok) {
                if (!strstr(g_gaps, tok) && strlen(g_gaps) + strlen(tok) + 2 < sizeof g_gaps) {
                    strcat(g_gaps, " ");
                    strcat(g_gaps, tok);
                }
                tok = strtok(NULL, " ");
            }
        }
        gcn_translate_free(out);
    }
    e->dwords = n;
    code_samples(addr, n, e->chk, 16);
    e->fdwords = fn;
    if (fn) code_samples(fetch, fn, e->fchk, 4);
    note_shader_pages(addr, n);
    if (fn) note_shader_pages(fetch, fn);
    e->img_sig = res_img_sig(e);
    e->sig = res_sig(e);
    e->compiled_draw = g_draws;
    e->checked_epoch = epoch;
    if (ch && e->status != ST_FAIL && g_ncontent < CONTENT * 3 / 4)
        for (u32 i = (u32)(ch >> 47) & (CONTENT - 1);; i = (i + 1) & (CONTENT - 1))
            if (!g_content[i].e) { g_content[i].e = e; g_content[i].h = ch; g_ncontent++; break; }
    g_counts[sidx][e->status]++;
}

// Look ahead only from a real VS base miss. Existing PS addresses (including
// stale entries), image variants and cache pressure stay on the normal path.
// g_lock keeps this empty slot stable until the pair is joined.
static ShaderEnt** prepare_pair(ShaderCompile* p, const u32* sh, const u32* ctx, ShaderEnt** candidate) {
    u64 addr = sh_addr(sh, 0x08);
    // Leave room for both base entries and their potential image variants.
    if (!addr || g_ncache + 4 > CACHE * 3 / 4) return NULL;
    u64 link = ps_link(ctx);
    ShaderEnt** slot = shader_slot(addr, 0, GCN_STAGE_PS, ~0ull, link);
    if (!slot || *slot || !ps_worker_enabled()) return NULL;
    ShaderEnt* e = calloc(1, sizeof *e);
    if (!e) return NULL;
    static u32 snapshot[SHADER_MAX_DWORDS];
    prepare_shader(p, e, addr, 0, GCN_STAGE_PS, sh, &sh[0x0C], ctx, ~0ull, link, snapshot);
    if (!p->in.code_dwords) { free(e); return NULL; }
    *candidate = e;
    return slot;
}

// On a mismatch the retry must see the same values, without a second DMA
// read. Only the renderer touches this short-lived list.
typedef struct {
    const GcnShaderIn* in;
    int count;
    struct { GcnRef ref; u32 d[8]; int rc; } image[GCN_MAX_RES];
} PsReplay;

static int replay_desc(void* ctx, const GcnRef* ref, int n, u32 out[8]) {
    PsReplay* replay = ctx;
    if (ref->nlevels && n == 8) {
        for (int i = 0; i < replay->count; i++) {
            if (memcmp(ref, &replay->image[i].ref, sizeof *ref)) continue;
            if (!replay->image[i].rc) memcpy(out, replay->image[i].d, 32);
            return replay->image[i].rc;
        }
    }
    return replay->in->desc(replay->in->desc_ctx, ref, n, out);
}

// Translation queries each distinct T# once, in output order. Never use
// image_sig here: it truncates the resource list and folds UINT and SINT.
static int ps_images_match(PsReplay* replay, const GcnShaderOut* out) {
    const GcnShaderIn* in = replay->in;
    for (int i = 0; i < out->nimages; i++) {
        const GcnResource* r = &out->images[i];
        if (!r->ref.nlevels) continue;
        typeof(replay->image[0])* v = &replay->image[replay->count++];
        v->ref = r->ref;
        v->rc = in->desc(in->desc_ctx, &v->ref, 8, v->d);
        GcnImageFormat f = gcn_image_format(v->rc ? NULL : v->d);
        if (f.type != r->type || f.is_int != (u32)r->is_int) {
            g_async.mismatches++;
            g_ps_recover = 2;
            return 0;
        }
    }
    g_async.validated += replay->count != 0;
    return 1;
}

static void ps_check_recovery(const GcnShaderOut* out) {
    GcnImageFormat f = gcn_image_format(NULL);
    int indirect = 0;
    for (int i = 0; i < out->nimages; i++) {
        const GcnResource* r = &out->images[i];
        if (!r->ref.nlevels) continue;
        if (f.type != r->type || f.is_int != (u32)r->is_int) {
            g_ps_recover = 2;
            return;
        }
        indirect = 1;
    }
    g_ps_recover -= indirect;
}

static void finish_pair(ShaderCompile* ps, ShaderEnt* pe, ShaderEnt** slot, PsJob* job, u64 epoch) {
    if (!ps->shared) {
        ps_join();
        g_async.work_us += job->work_us;
    }
    size_t bytes = ps->in.code_dwords * sizeof(u32);
    if (epoch != current_code_epoch() || !d1_mem_valid_fast(pe->addr, bytes) ||
        memcmp((const void*)pe->addr, ps->in.code, bytes)) {
        // The following PS lookup retries from live code with the slot still empty.
        if (!ps->shared) {
            gcn_translate_discard(job->pending);
            gcn_translate_free(&job->out);
            g_async.retries++;
        }
        free(pe);
        return;
    }
    int rc = 0;
    if (!ps->shared) {
        PsReplay replay;
        replay.in = &ps->in;
        replay.count = 0;
        if (job->rc || job->unexpected_desc || memcmp(job->user, ps->dc.user, sizeof job->user) ||
            (!job->pending && !ps_images_match(&replay, &job->out))) {
            gcn_translate_discard(job->pending);
            gcn_translate_free(&job->out);
            g_async.retries++;
            GcnShaderIn retry = ps->in;
            retry.desc = replay_desc;
            retry.desc_ctx = &replay;
            rc = gcn_translate(&retry, &job->out);
        } else if (job->pending) {
            job->in = ps->in;  // attach the real descriptor resolver only after join
            rc = gcn_translate_finish(job->pending);
            g_async.resumed++;
            if (!rc && g_ps_recover) ps_check_recovery(&job->out);
        } else {
            g_async.full++;
        }
    }
    publish_shader(ps, pe, &job->out, rc, epoch);
    *slot = pe;
}

// The regular PS lookup still checks image signature and link before this draw.
// Count elapsed wall time once for a pair, including any wait for its worker.
__attribute__((noinline, cold))
static ShaderEnt* translate_compile(ShaderEnt* e, u64 addr, u64 fetch, int stage, const u32* sh,
                                    const u32* ctx, u64 key, u64 link, u64 epoch) {
    pthread_once(&g_names_once, prime_shader_names);
    u64 start = shader_us();
    ShaderCompile c, ps;
    const u32* user = stage == GCN_STAGE_CS ? &sh[0x240] : &sh[stage == GCN_STAGE_PS ? 0x0C : 0x4C];
    prepare_shader(&c, e, addr, fetch, stage, sh, user, ctx, key, link, NULL);
    ShaderEnt *pe = NULL, **slot = NULL;
    PsJob job;
    if (stage == GCN_STAGE_VS && key == ~0ull && c.in.code_dwords && !c.shared)
        slot = prepare_pair(&ps, sh, ctx, &pe);
    if (slot && !ps.shared) ps_submit(&job, &ps.in, ps.dc.user);

    GcnShaderOut out;
    int rc = c.in.code_dwords && !c.shared ? gcn_translate(&c.in, &out) : -1;
    publish_shader(&c, e, &out, rc, epoch);
    if (slot) finish_pair(&ps, pe, slot, &job, epoch);
    if (!c.shared) atomic_fetch_add_explicit(&g_ms_x1000, shader_us() - start, memory_order_relaxed);
    return e;
}

__attribute__((noinline))
static ShaderEnt* translate_one(u64 addr, u64 fetch, int stage, const u32* sh,
                                const u32* ctx, u64 key, u64 link, u64 epoch) {
    ShaderEnt* e = lookup(addr, fetch, stage, key, link);
    if (!e) return NULL;
    if (__builtin_expect(e->addr != 0, 1)) {
        if (__builtin_expect(e->checked_epoch == epoch, 1)) return e;
        if (__builtin_expect(code_same(e), 1)) { e->checked_epoch = epoch; return e; }
        // a different shader now sits at this address: retire this translation, make a new one
        e->dead = 1;
        g_stale++;
        e = lookup(addr, fetch, stage, key, link);
        if (!e) return NULL;
        if (e->addr) { e->checked_epoch = epoch; return e; }
    }
    return translate_compile(e, addr, fetch, stage, sh, ctx, key, link, epoch);
}

static inline u32 fast_slot_idx(u64 addr, u64 fetch, u64 link) {
    return (u32)((((addr >> 8) ^ (fetch >> 4) ^ link) * 0x9E3779B97F4A7C15ull) >> 55);
}

static inline ShaderEnt* translate(u64 addr, u64 fetch, int stage, const u32* sh,
                                   const u32* ctx, u64 link, DescCache* dcache, u64 epoch, u64* last_pg_base) {
    const u32* user = stage == GCN_STAGE_CS ? &sh[0x240] : &sh[stage == GCN_STAGE_PS ? 0x0C : 0x4C];
    int sidx = stage == GCN_STAGE_PS ? 1 : stage == GCN_STAGE_CS ? 2 : 0;
    typeof(g_fast[0][0])* set = &g_fast[sidx][fast_slot_idx(addr, fetch, link)];
    ShaderEnt* e = set->way[0];
    int hit = 0;
    if (__builtin_expect(e && e->addr == addr && e->fetch == fetch && e->link == link && !e->dead, 1)) {
        hit = 1;
    } else {
        ShaderEnt* e1 = set->way[1];
        if (e1 && e1->addr == addr && e1->fetch == fetch && e1->link == link && !e1->dead) {
            set->way[1] = e;
            set->way[0] = e1;
            e = e1;
            hit = 1;
        }
    }
    if (__builtin_expect(hit, 1)) {
        if (__builtin_expect(e->checked_epoch != epoch, 0)) {
            if (__builtin_expect(code_same(e), 1)) {
                e->checked_epoch = epoch;
            } else {
                e->dead = 1;
                g_stale++;
                set->way[0] = NULL;
                e = translate_one(addr, fetch, stage, sh, ctx, ~0ull, link, epoch);
                if (e && !e->dead) set->way[0] = e;
            }
        }
    } else {
        e = translate_one(addr, fetch, stage, sh, ctx, ~0ull, link, epoch);
        if (e && !e->dead) {
            set->way[1] = set->way[0];
            set->way[0] = e;
        }
    }
    if (__builtin_expect(!e || e->status == ST_FAIL || (!e->nimages && !e->nvbuf_fmts), 0)) return e;
    u64 isig = 0;
    if (e->nimages) {
        u32 tmp_t[STAGE_MAX_RES][8];
        isig = image_sig(e->images, e->nimages, user, (dcache && sidx < 2) ? dcache->img[sidx] : tmp_t, last_pg_base);
    }
    u64 sig;
    if (__builtin_expect(!e->nvbuf_fmts, 1)) {
        sig = combine_sig(isig, 0, 0);
    } else if (e->compiled_draw == g_draws && (!e->nimages || isig == e->img_sig)) {
        sig = e->sig;
    } else {
        u64 vsig = vbuf_sig(e->vbuf_fmts, e->nvbuf_fmts, user, last_pg_base);
        sig = combine_sig(isig, vsig, 1);
    }
    if (__builtin_expect(sig == e->sig, 1)) {
        if (e->nimages && dcache && sidx < 2) dcache->valid[sidx] = 1;
        return e;
    }
    ShaderEnt* v = e->last_var;
    if (__builtin_expect(v && !v->dead && v->key == sig && v->link == link && v->checked_epoch == epoch, 1)) {
        if (e->nimages && dcache && sidx < 2 && v->img_sig == isig) dcache->valid[sidx] = 1;
        return v;
    }
    v = translate_one(addr, fetch, stage, sh, ctx, sig, link, epoch);
    if (v && !v->dead) {
        e->last_var = v;
        if (e->nimages && dcache && sidx < 2 && v->img_sig == isig) dcache->valid[sidx] = 1;
    }
    return v ? v : e;
}

// Lazily re-translate a shader with crop_uv=1 on the first draw that actually crops a
// render-target sample for this stage. Stores crop_spirv on the canonical entry so every
// content-shared address reuses the same specialized SPIR-V and VkShaderModule.
// Reads GCN code from `e->addr`/`e->fetch` (live for the active draw even if `e->canon`'s
// original guest address was since unmapped or overwritten).
// Called exclusively on the draw-recording thread under D.m; must not take g_lock so
// split-mode reader drains cannot deadlock against the recorder.
int d1_render_ensure_crop_spirv(ShaderEnt* e, const u32* user, const u32* ctx) {
    if (!e) return -1;
    ShaderEnt* c = e->canon ? e->canon : e;
    if (c->base_has_crop_uv || c->crop_spirv) return 0;
    if (c->crop_tried) return -1;
    c->crop_tried = 1;
    const char* sn = e->stage == GCN_STAGE_PS ? "PS" : "VS";
    if (!e->dwords || !d1_mem_valid_fast(e->addr, e->dwords * 4ull) ||
        (e->fetch && e->fdwords && !d1_mem_valid_fast(e->fetch, e->fdwords * 4ull)) ||
        !code_same(e)) {
        static int warned_mem;
        if (warned_mem++ < 8)
            d1_log("[render] %s 0x%010lx: cannot lazily specialize crop_uv=1 (shader memory unavailable)", sn, e->addr);
        return -1;
    }
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    DescCtx dc = {user};
    GcnShaderIn in = {
        .stage = e->stage,
        .code = (const u32*)e->addr,
        .code_dwords = e->dwords,
        .fetch = e->fdwords ? (const u32*)e->fetch : NULL,
        .fetch_dwords = e->fdwords,
        .vs_out_cntl = (e->stage == GCN_STAGE_VS && ctx) ? ctx[0x207] : 0,
        .desc = user ? desc_value : NULL,
        .desc_ctx = user ? &dc : NULL,
        .image_binding_base = e->stage == GCN_STAGE_PS ? BIND_PS_IMG : BIND_VS_IMG,
        .sampler_binding_base = e->stage == GCN_STAGE_PS ? BIND_PS_SMP : BIND_VS_SMP,
        .flatten = d1_draw_flatten(),
        .direct_flat = d1_draw_direct_flat(),
        .direct_vsharp = d1_draw_direct_vsharp(),
        .promote_1d_to_2d = d1_draw_promote_1d(),
        .crop_uv = 1,
    };
    ps_setup(&in, ctx);
    GcnShaderOut out;
    memset(&out, 0, sizeof out);
    int rc = gcn_translate(&in, &out);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    atomic_fetch_add_explicit(&g_ms_x1000,
                              (u64)((t1.tv_sec - t0.tv_sec) * 1000000 + (t1.tv_nsec - t0.tv_nsec) / 1000),
                              memory_order_relaxed);
    if (rc || out.unsupported || !out.spirv || !out.spirv_words) {
        static int warned_fail;
        if (warned_fail++ < 8)
            d1_log("[render] %s 0x%010lx: lazy crop_uv=1 translation failed: %s",
                   sn, e->addr, rc ? out.error : out.unsupported_list);
        gcn_translate_free(&out);
        return -1;
    }
    if (out.nimages != c->nimages || out.nsamplers != c->nsamplers ||
        out.nflat != c->nflat || out.flat_dwords != c->flat_dwords ||
        out.outputs != c->outputs || out.writes_depth != c->writes_depth ||
        out.cascade != c->cascade || out.raw_user_mask != c->raw_user_mask || out.user_vsharp_mask != c->user_vsharp_mask) {
        static int warned_mismatch;
        if (warned_mismatch++ < 8)
            d1_log("[render] %s 0x%010lx: lazy crop_uv=1 interface mismatch (img %d/%d smp %d/%d flat %d/%d)",
                   sn, e->addr, out.nimages, c->nimages, out.nsamplers, c->nsamplers, out.nflat, c->nflat);
        gcn_translate_free(&out);
        return -1;
    }
    c->crop_spirv = out.spirv;
    c->crop_spirv_words = out.spirv_words;
    out.spirv = NULL;
    atomic_fetch_add_explicit(&g_crop_variants[e->stage == GCN_STAGE_PS], 1, memory_order_relaxed);
    gcn_translate_free(&out);
    return 0;
}

// texture formats in use: (type, data format, number format, tile mode) -> count
static struct { u32 key; u64 n; } g_tex[256];
static int g_ntex;
static void note_texture(const u32 t[8]) {
    u32 type = t[3] >> 28, dfmt = (t[1] >> 20) & 0x3f, nfmt = (t[1] >> 26) & 0xf, tile = (t[3] >> 20) & 0x1f;
    if (type < 8) return;
    u32 key = type << 24 | dfmt << 16 | nfmt << 8 | tile;
    for (int i = 0; i < g_ntex; i++)
        if (g_tex[i].key == key) { g_tex[i].n++; return; }
    if (g_ntex < 256) g_tex[g_ntex++] = (typeof(g_tex[0])){key, 1};
}

// Called by the command processor at each draw, with the current register file.
void d1_render_draw(const u32* ctx, const u32* sh, const u32* uc, const void* drawinfo) {
    if (__builtin_expect(!enabled(), 0)) return;
    if (__builtin_expect(d1_draw_has_waiters(), 0)) d1_render_batch_yield();
    DescCache dcache;
    dcache.valid[0] = 0;
    dcache.valid[1] = 0;
    render_lock();
    g_draws++;
    atomic_fetch_add_explicit(&g_frame_draws, 1, memory_order_relaxed);
    u64 epoch = current_code_epoch();
    u64 desc_pg = D1_GPU_VA_LIMIT;
    u64 vs = sh_addr(sh, 0x48), ps = sh_addr(sh, 0x08);
    const u32* vs_user = &sh[0x4C];
    u32 vs_nuser = (sh[0x48 + 3] >> 1) & 0x1f;
    u64 fetch = 0;
    if (vs_nuser >= 2) fetch = vs_user[0] | (u64)(vs_user[1] & 0xff) << 32;
    if (fetch) {
        static u64 last_fetch_addr, last_fetch_epoch;
        if (fetch != last_fetch_addr || epoch != last_fetch_epoch) {
            if (__builtin_expect(d1_mem_valid_inline(fetch, 16), 1)) {
                last_fetch_addr = fetch;
                last_fetch_epoch = epoch;
            } else {
                fetch = 0;
            }
        }
    }
    ShaderEnt *ve = NULL, *pe = NULL;
    int ok = 1;
    if (__builtin_expect(vs != 0, 1)) {
        ve = translate(vs, fetch, GCN_STAGE_VS, sh, ctx, vs_link(ctx), &dcache, epoch, &desc_pg);
        ok &= ve && ve->status == ST_OK;
    } else {
        ok = 0;
    }
    if (__builtin_expect(ps != 0, 1)) {
        u64 plink = ps_link(ctx);
        pe = translate(ps, 0, GCN_STAGE_PS, sh, ctx, plink, &dcache, epoch, &desc_pg);
        ok &= pe && pe->status == ST_OK;
    }
    if (__builtin_expect(ok, 1)) {
        g_drawable++;
        atomic_fetch_add_explicit(&g_frame_drawable, 1, memory_order_relaxed);
    }
    // Display buffer tiling: the first draw into a display buffer tells us (checked while g_lock is already held)
    static int logged_display;
    if (__builtin_expect(!logged_display, 0)) {
        u64 rt0 = (u64)ctx[0x318] << 8;
        int di = d1_video_display_index(rt0);
        if (di >= 0 && (ctx[0x08E] & 0xf)) {
            logged_display = 1;
            u32 info = ctx[0x31C], attrib = ctx[0x31D];
            d1_log("[render] display buffer %d is drawn as: CB format %u, number type %u, tile mode index %u "
                   "(CB_COLOR0_INFO 0x%08x ATTRIB 0x%08x PITCH 0x%08x)",
                   di, (info >> 2) & 0x1f, (info >> 8) & 7, attrib & 0x1f, info, attrib, ctx[0x319]);
        }
    }
    render_unlock();
    if (__builtin_expect(ok && drawinfo != NULL, 1)) d1_draw_execute(ctx, sh, uc, ve, pe, drawinfo, &dcache);
}

// Texture descriptors a pixel shader uses, from its translation's resource list. Kept separate
// so the census costs nothing unless asked for (D1_TEX_CENSUS=1).
void d1_render_tex_census(const u32* sh) {
    static int on = -1;
    if (on < 0) on = getenv("D1_TEX_CENSUS") != NULL;
    if (!on) return;
    u64 ps = sh_addr(sh, 0x08);
    if (!ps) return;
    u32 n = code_length(ps, 0);
    if (!n) return;
    DescCtx dc = {&sh[0x0C]};
    GcnShaderIn in = {.stage = GCN_STAGE_PS, .code = (const u32*)ps, .code_dwords = n, .desc = desc_value, .desc_ctx = &dc};
    GcnShaderOut out;
    pthread_once(&g_names_once, prime_shader_names);
    if (gcn_translate(&in, &out)) return;
    render_lock();
    for (int i = 0; i < out.nimages; i++) {
        u32 t[8];
        if (!desc_value(&dc, &out.images[i].ref, 8, t)) note_texture(t);
    }
    render_unlock();
    gcn_translate_free(&out);
}

void d1_render_flush(void) {
    if (enabled()) d1_draw_flush();
}
void d1_render_flush_why(int why) {
    if (enabled()) d1_draw_flush_why(why);
}
int d1_render_has_pending(void) { return enabled() ? d1_draw_has_pending() : 0; }
u64 d1_render_flush_async(void) { return enabled() ? d1_draw_flush_async() : 0; }
void d1_render_wait_done(u64 v) { if (enabled()) d1_draw_wait_done(v); }
void d1_render_gpu_write(u64 addr, u64 len) {
    if (enabled()) { d1_draw_note_gpu_write(addr, len); d1_render_bump_code_epoch_range(addr, len); }
}
int d1_render_dma(u64 dst, u64 src, u64 n, int fill, u32 val) {
    if (!enabled()) return 0;
    int r = d1_draw_dma(dst, src, n, fill, val);
    if (r) d1_render_bump_code_epoch_range(dst, n);
    return r;
}
void d1_render_dma_read(u64 a, void* out, u64 len) {
    if (enabled()) d1_draw_dma_read(a, out, len);
    else memcpy(out, (const void*)(uintptr_t)a, len);
}
int d1_render_dma_overlap(u64 a, u64 len) { return enabled() ? d1_draw_dma_overlap(a, len) : 0; }
int d1_render_cp_write(u64 addr, const void* src, u64 len) {
    if (!enabled()) return 0;
    int r = d1_draw_cp_write(addr, src, len, 0);
    if (r) d1_render_bump_code_epoch_range(addr, len);
    return r;
}
int d1_render_ce_dump(u64 addr, const void* src, u64 len) {
    return enabled() ? d1_draw_ce_dump(addr, src, len) : 0;
}
int d1_render_label_write(u64 addr, const void* src, u64 len) {
    return enabled() ? d1_draw_cp_write(addr, src, len, 1) : 0;
}

// Compute dispatches: not executed yet. Counted, with each distinct compute shader logged once,
// so we know how much of the frame depends on them.
static struct { u64 addr; u32 nx, ny, nz; u64 uses; } g_cs[512];
static int g_ncs;
static u64 g_dispatches, g_dispatch_groups;
// Compute shaders aren't run yet. To support them, save each one the first time it's seen
// (its code, and the state and descriptor tables of its first dispatches) under
// <user dir>/compute, so they can be studied. These stay on this machine.
static void save_compute_shader(u64 pgm) {
    if (!g_userdir || !g_userdir[0]) return;
    char dir[1100], path[1200];
    snprintf(dir, sizeof dir, "%s/compute", g_userdir);
    mkdir(dir, 0755);
    u32 len = 0;
    for (u32 k = 0; k < (1u << 16); k++) {
        if (!d1_mem_valid(pgm + k * 4ull, 4)) break;
        if (((const u32*)pgm)[k] == 0xBF810000u) { len = (k + 1) * 4 + 0x100; break; }
    }
    if (!len || !d1_mem_valid(pgm, len)) return;
    snprintf(path, sizeof path, "%s/CS_%010lx.bin", dir, pgm);
    FILE* f = fopen(path, "wb");
    if (!f) return;
    fwrite((const void*)pgm, 1, len, f);
    fclose(f);
    d1_log("[compute] saved compute shader 0x%010lx (%u bytes) to %s", pgm, len, path);
}

static void save_dispatch(const u32* sh, u64 pgm, u32 gx, u32 gy, u32 gz, int indirect) {
    if (!g_userdir || !g_userdir[0]) return;
    static int saved;
    if (saved >= 12) return;
    saved++;
    char path[1200];
    snprintf(path, sizeof path, "%s/compute/dispatches.txt", g_userdir);
    FILE* f = fopen(path, "a");
    if (!f) return;
    fprintf(f, "dispatch %s %ux%ux%u groups, shader 0x%010lx, threads %ux%ux%u, rsrc1 %08x rsrc2 %08x\n  user data:",
            indirect ? "indirect" : "direct", gx, gy, gz, pgm, sh[0x207] & 0xffff, sh[0x208] & 0xffff, sh[0x209] & 0xffff,
            sh[0x212], sh[0x213]);
    for (int k = 0; k < 16; k++) fprintf(f, " %08x", sh[0x240 + k]);
    fprintf(f, "\n");
    // 64-bit pointers in the user data: show what they point at (descriptor tables, constants)
    for (int k = 0; k + 1 < 16; k++) {
        u64 p = (u64)sh[0x240 + k] | (u64)sh[0x241 + k] << 32;
        if (p < 0x100000000ull || p >= (1ull << 40) || !d1_mem_valid(p, 256)) continue;
        fprintf(f, "  user[%d..%d] -> 0x%010lx:", k, k + 1, p);
        for (int j = 0; j < 64; j++) fprintf(f, "%s%08x", j % 8 ? " " : "\n    ", ((const u32*)p)[j]);
        fprintf(f, "\n");
    }
    fclose(f);
}

// The SDK's rectangle copy between two images (load from one T#, store into another), which the
// menus use for the cursor and icons. Recognised by a hash of its 28 instruction words.
int d1_draw_copy_rect(const u32 src[8], const u32 dst[8], u32 sx, u32 sy, u32 dx, u32 dy, u32 w, u32 h);
static int is_copy_kernel(u64 pgm) {
    if (!d1_mem_valid(pgm, 28 * 4)) return 0;
    const u32* c = (const u32*)pgm;
    u64 h = 0xcbf29ce484222325ull;
    for (int i = 0; i < 28; i++) { h ^= c[i]; h *= 0x100000001b3ull; }
    return h == 0x67e19c9662cd42ddull;
}
static int run_copy_kernel(const u32* sh) {
    const u32* u = &sh[0x240];
    u64 dp = (u64)u[2] | (u64)(u[3] & 0xffff) << 32;
    u64 cb = (u64)u[12] | (u64)(u[13] & 0xffff) << 32;
    if (!d1_mem_valid(dp, 32) || !d1_mem_valid(cb, 24)) return -1;
    const u32* k = (const u32*)cb;  // dst x, dst y, src x, src y, width, height
    return d1_draw_copy_rect(&u[4], (const u32*)dp, k[2], k[3], k[0], k[1], k[4], k[5]);
}

// Weak fallback so standalone tests without draw.c still link cleanly.
#ifndef D1_DRAW_DISPATCH_COMPUTE_DEFINED
__attribute__((weak))
int d1_draw_dispatch_compute(const D1ComputeDispatch* disp) {
    (void)disp;
    return -1;
}
#endif

void d1_render_dispatch(const u32* sh, u32 gx, u32 gy, u32 gz, int indirect) {
    if (!enabled()) return;
    if (d1_split) d1_split_drain(DRAIN_WRITE);
    u64 pgm = ((u64)sh[0x20C] | (u64)(sh[0x20D] & 0xff) << 32) << 8;
    u32 nx = sh[0x207] & 0xffffu, ny = sh[0x208] & 0xffffu, nz = sh[0x209] & 0xffffu;
    u32 rsrc1 = sh[0x212], rsrc2 = sh[0x213];
    ShaderEnt* ce = NULL;
    render_lock();
    g_dispatches++;
    if (!indirect) g_dispatch_groups += (u64)gx * gy * gz;
    u64 epoch = current_code_epoch();
    u64 desc_pg = D1_GPU_VA_LIMIT;
    if (pgm) {
        u64 clink = cs_link(nx ? nx : 1u, ny ? ny : 1u, nz ? nz : 1u, rsrc2);
        ce = translate(pgm, 0, GCN_STAGE_CS, sh, NULL, clink, NULL, epoch, &desc_pg);
    }
    int i;
    for (i = 0; i < g_ncs; i++) if (g_cs[i].addr == pgm) break;
    if (i == g_ncs && g_ncs < 512) {
        g_cs[g_ncs++] = (typeof(g_cs[0])){pgm, nx, ny, nz, 0};
        save_compute_shader(pgm);
        if (g_ncs <= 64)
            d1_log("[compute] new compute shader 0x%010lx, %ux%ux%u threads per group (translated: %s)",
                   pgm, nx, ny, nz,
                   !ce ? "failed" : ce->status == ST_OK ? "ok" : ce->status == ST_GAPS ? "gaps" : "fail");
    }
    if (i < 512 && i < g_ncs) g_cs[i].uses++;
    save_dispatch(sh, pgm, gx, gy, gz, indirect);
    render_unlock();
    if (ce && ce->status == ST_OK) {
        GcnResource cs_imgs[STAGE_MAX_RES], cs_stor[STAGE_MAX_RES];
        int ncs_img = 0, ncs_stor = 0;
        for (int k = 0; k < ce->nimages && k < STAGE_MAX_RES; k++) {
            if (ce->images[k].is_storage) {
                if (ncs_stor < STAGE_MAX_RES) cs_stor[ncs_stor++] = ce->images[k];
            } else {
                if (ncs_img < STAGE_MAX_RES) cs_imgs[ncs_img++] = ce->images[k];
            }
        }
        D1ComputeDispatch disp = {
            .spirv = ce->spirv,
            .spirv_words = ce->spirv_words,
            .shader_key = ce->addr ^ ce->link ^ ce->sig,
            .sh = sh,
            .user = &sh[0x240],
            .gx = gx,
            .gy = gy,
            .gz = gz,
            .indirect = indirect,
            .images = cs_imgs,
            .nimages = ncs_img,
            .storage = cs_stor,
            .nstorage = ncs_stor,
            .samplers = ce->samplers,
            .nsamplers = ce->nsamplers,
            .writes_guest_mem = 1,
        };
        (void)rsrc1;
        if (!d1_draw_dispatch_compute(&disp)) return;
    }
    if (!indirect && is_copy_kernel(pgm)) {
        static int logged;
        int rc = run_copy_kernel(sh);
        if (!logged++) d1_log("[compute] 0x%010lx is the SDK image copy: fallback GPU copy%s", pgm, rc ? " (first one could not be done)" : "");
    }
}
void d1_draw_stats(int exiting);

u64 d1_render_frame(FrameWork* work) {
    if (!enabled()) return 0;
    d1_render_bump_code_epoch();
    u64 submitted = d1_draw_frame(work);
    // Called on the recorder thread in split mode; keep completely lock-free wrt g_lock.
    static u64 last_us;
    u64 cur_us = atomic_load_explicit(&g_ms_x1000, memory_order_relaxed);
    work->translate_us = cur_us - last_us;
    last_us = cur_us;
    u64 fd = atomic_exchange_explicit(&g_frame_draws, 0, memory_order_relaxed);
    u64 fdr = atomic_exchange_explicit(&g_frame_drawable, 0, memory_order_relaxed);
    work->draws = fd;
    atomic_store_explicit(&g_last_draws, fd, memory_order_relaxed);
    atomic_store_explicit(&g_last_drawable, fdr, memory_order_relaxed);
    static time_t last;
    time_t now = time(NULL);
    if (now - last >= 10) {
        last = now;
        atomic_store_explicit(&g_summary_due, 1, memory_order_release);
    }
    return submitted;
}

void d1_render_poll_summary(void) {
    if (!enabled()) return;
    if (atomic_exchange_explicit(&g_summary_due, 0, memory_order_acq_rel)) d1_render_summary(0);
}


// Per-thread CPU use since the last call, from /proc/self/task: shows which thread limits the frame rate.
static void thread_cpu_stats(void) {
    enum { MAXT = 512 };
    static struct { int tid; unsigned long ticks; } prev[MAXT];
    static int nprev;
    static struct timespec tlast;
    struct timespec tn; clock_gettime(CLOCK_MONOTONIC, &tn);
    double secs = tlast.tv_sec ? (tn.tv_sec - tlast.tv_sec) + (tn.tv_nsec - tlast.tv_nsec) / 1e9 : 0;
    tlast = tn;
    struct { int tid; unsigned long ticks; char name[20]; double pct; } cur[MAXT];
    int n = 0;
#ifdef _WIN32
    long hz = 10000000;  // 100 ns units
    n = d1w_thread_times(MAXT, &cur[0].tid, sizeof cur[0], &cur[0].ticks, cur[0].name);
    for (int i = 0; i < n; i++) {
        unsigned long before = 0; int found = 0;
        for (int j = 0; j < nprev; j++) if (prev[j].tid == cur[i].tid) { before = prev[j].ticks; found = 1; break; }
        cur[i].pct = secs > 0 && found ? 100.0 * (double)(cur[i].ticks - before) / hz / secs : 0;
    }
#else
    long hz = sysconf(_SC_CLK_TCK);
    DIR* d = opendir("/proc/self/task");
    if (!d) return;
    struct dirent* e;
    while ((e = readdir(d)) && n < MAXT) {
        if (e->d_name[0] == '.') continue;
        char path[64], buf[512];
        snprintf(path, sizeof path, "/proc/self/task/%s/stat", e->d_name);
        FILE* f = fopen(path, "r");
        if (!f) continue;
        size_t len = fread(buf, 1, sizeof buf - 1, f);
        fclose(f);
        buf[len] = 0;
        char* lp = strchr(buf, '('), *rp = strrchr(buf, ')');
        if (!lp || !rp) continue;
        int nl = (int)(rp - lp - 1); if (nl > 19) nl = 19; if (nl < 0) nl = 0;
        memcpy(cur[n].name, lp + 1, nl); cur[n].name[nl] = 0;
        unsigned long ut = 0, st = 0;
        // after ")": state ppid pgrp session tty tpgid flags minflt cminflt majflt cmajflt utime stime
        if (sscanf(rp + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu", &ut, &st) != 2) continue;
        cur[n].tid = atoi(e->d_name);
        cur[n].ticks = ut + st;
        unsigned long before = 0; int found = 0;
        for (int i = 0; i < nprev; i++) if (prev[i].tid == cur[n].tid) { before = prev[i].ticks; found = 1; break; }
        cur[n].pct = secs > 0 && found ? 100.0 * (double)(cur[n].ticks - before) / hz / secs : 0;
        n++;
    }
    closedir(d);
#endif
    for (int i = 0; i < n; i++) { prev[i].tid = cur[i].tid; prev[i].ticks = cur[i].ticks; }
    nprev = n;
    if (secs <= 0) return;
    // merge threads with the same name (job workers, GuestThreads), then list the busiest
    double total = 0;
    for (int i = 0; i < n; i++) total += cur[i].pct;
    char out[600]; int o = 0;
    for (int shown = 0; shown < 10; shown++) {
        int best = -1; double bp = 0.5;
        for (int i = 0; i < n; i++) if (cur[i].pct > bp) { bp = cur[i].pct; best = i; }
        if (best < 0) break;
        o += snprintf(out + o, sizeof out - o, "%s%s %.0f%%", shown ? ", " : "", cur[best].name, cur[best].pct);
        cur[best].pct = 0;
        if (o > 520) break;
    }
    d1_log("[cpu] all threads %.0f%% of one core; busiest (100%% = one full core): %s", total, o ? out : "-");
}

void d1_render_summary(int exiting) {
    if (!enabled()) return;
    pthread_mutex_lock(&g_summary_lock);
    pthread_mutex_lock(&g_lock);
    d1_log("[render] shaders translated: VS %lu ok / %lu with gaps / %lu failed, PS %lu / %lu / %lu "
           "(%.1f ms total); last frame %lu draws, %lu with both shaders translated",
           g_counts[0][0], g_counts[0][1], g_counts[0][2], g_counts[1][0], g_counts[1][1], g_counts[1][2],
           atomic_load_explicit(&g_ms_x1000, memory_order_relaxed) / 1000.0,
           atomic_load_explicit(&g_last_draws, memory_order_relaxed),
           atomic_load_explicit(&g_last_drawable, memory_order_relaxed));
    d1_log("[render] shader pairs: %lu submitted, %lu PS finished on worker, %lu resumed for descriptors, "
           "%lu sync retries (%.3f ms worker, %.3f ms join wait), %lu indirect PS validated, %lu format mismatches",
           g_async.pairs, g_async.full, g_async.resumed, g_async.retries,
           g_async.work_us / 1000.0, g_async.wait_us / 1000.0, g_async.validated, g_async.mismatches);
    d1_log("[render] shader cache: %d entries for %lu vertex and %lu pixel shader addresses (%lu texture-type variants); %lu reused the translation of the same code seen at another address; %lu replaced because a different shader was loaded at the same address, %lu not made (cache full)",
           g_ncache, g_distinct[0], g_distinct[1], g_variants, g_shared, g_stale, g_cache_full);
    if (d1_draw_flatten())
        d1_log("[render] flattened descriptor loads: %lu shaders use them, %lu still read some tables from game memory", g_flat_shaders, g_unflat_shaders);
    d1_log("[render] crop_uv specialization: %s (%lu VS, %lu PS lazy crop variants compiled); PS Early-Z: %lu without OpKill, %lu with OpKill; CFG: %lu structured (%lu loops), %lu OpSwitch fallback, %lu mul_legacy emitted",
           !d1_draw_crop_uv() ? "off" : always_crop_uv() ? "always (D1_ALWAYS_CROP_UV=1)" : "lazy on-demand",
           atomic_load_explicit(&g_crop_variants[0], memory_order_relaxed),
           atomic_load_explicit(&g_crop_variants[1], memory_order_relaxed), g_ps_earlyz, g_ps_kill,
           g_cfg_structured, g_cfg_loops, g_cfg_switch, g_mul_legacy_total);
    if (g_gaps[0]) d1_log("[render] instructions not yet translated:%s", g_gaps);
    if (g_dispatches)
        d1_log("[compute] %lu dispatches so far (%lu thread groups in direct ones) from %d compute shaders "
               "(CS translated: %lu ok / %lu with gaps / %lu failed)",
               g_dispatches, g_dispatch_groups, g_ncs, g_counts[2][0], g_counts[2][1], g_counts[2][2]);
    pthread_mutex_unlock(&g_lock);
#ifdef __linux__
    GcnCacheStats cs;
    if (gcn_translation_cache_summary(&cs))
        d1_log("[render] translation analysis cache: %u hits (%u from disk), %u misses, %u KiB learned, %u rejected files",
               cs.hits, cs.disk_hits, cs.misses, cs.learned_bytes / 1024, cs.rejected);
#endif
    d1_draw_stats(exiting);
    d1_kernel_wait_stats();
    d1_gpu_frame_stats();
    thread_cpu_stats();
    { void d1_vk_stats(void); d1_vk_stats(); }
    pthread_mutex_lock(&g_lock);
    if (g_ntex) {
        static const char* types[16] = {[8] = "1D", [9] = "2D", [10] = "3D", [11] = "cube", [12] = "1Darr", [13] = "2Darr"};
        d1_log("[render] texture kinds seen (type, data format, number format, tile mode: uses):");
        for (int i = 0; i < g_ntex; i++) {
            u32 k = g_tex[i].key;
            d1_log("[render]   %-5s fmt %2u num %2u tile %2u: %lu", types[k >> 24 & 15] ? types[k >> 24 & 15] : "?",
                   k >> 16 & 0xff, k >> 8 & 0xff, k & 0xff, g_tex[i].n);
        }
    }
    pthread_mutex_unlock(&g_lock);
    d1_log_flush();
    pthread_mutex_unlock(&g_summary_lock);
}
