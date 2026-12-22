// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic tests for V# format/swizzle cache keying, T# UINT/SINT image_sig,
// GroupNonUniform wave ops, VS pos1..pos3 exports, PS dual-source blending,
// cascade_override gating, and GCN_STAGE_CS compute translation + dispatch caching.
// No Vulkan device or game inputs required.
#define D1_DRAW_DISPATCH_COMPUTE_DEFINED
#include "../src/render.c"
#include "../src/spirv.h"
#include <assert.h>
#include <stdarg.h>
#include <sys/wait.h>

static u32 ctx[1024], sh[1024], table[32];
static u32 vs_code[2][64] __attribute__((aligned(256)));
static u32 ps_code[4][64] __attribute__((aligned(256)));
static u32 cs_code[2][64] __attribute__((aligned(256)));
static ShaderEnt *last_vs, *last_ps;
static D1ComputeDispatch last_disp;
static GcnResource last_cs_imgs[STAGE_MAX_RES], last_cs_stor[STAGE_MAX_RES];
static const uint32_t* last_cs_spirv;
static size_t last_cs_words;
static int draw_count, compute_count;
_Atomic u64 d1_valid_bitmap[D1_GPU_PAGES / 64];
u64 d1_ps_link_gen, d1_draw_dma_lo, d1_draw_dma_hi;
int d1_draw_ndma;
const char* g_userdir = "";

void d1_log(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}
int d1_vk_enabled(void) { return 1; }
int d1_draw_has_waiters(void) { return 0; }
void d1_draw_batch_begin(void) {}
void d1_draw_batch_end(void) {}
int d1_draw_flatten(void) { return 1; }
int d1_draw_direct_flat(void) { return 0; }
int d1_draw_direct_vsharp(void) { return 0; }
int d1_draw_promote_1d(void) { return 0; }
int d1_draw_crop_uv(void) { return 0; }
int d1_video_display_index(u64 a) { (void)a; return -1; }
int d1_draw_copy_rect(const u32 src[8], const u32 dst[8], u32 sx, u32 sy, u32 dx, u32 dy, u32 w, u32 h) {
    (void)src; (void)dst; (void)sx; (void)sy; (void)dx; (void)dy; (void)w; (void)h;
    return -1;
}
int d1_mem_valid(u64 a, u64 n) {
    return (a >= (u64)vs_code && a + n <= (u64)vs_code + sizeof vs_code) ||
           (a >= (u64)ps_code && a + n <= (u64)ps_code + sizeof ps_code) ||
           (a >= (u64)cs_code && a + n <= (u64)cs_code + sizeof cs_code) ||
           (a >= (u64)table && a + n <= (u64)table + sizeof table);
}
u64 d1_mem_maps_gen(void) { return 0; }
void d1_draw_dma_read(u64 a, void* dst, u64 len) { memcpy(dst, (void*)(uintptr_t)a, len); }
void d1_draw_execute(const u32* c, const u32* s, const u32* uc, ShaderEnt* v, ShaderEnt* p,
                     const DrawInfo* di, const DescCache* dc) {
    (void)c; (void)s; (void)uc; (void)di; (void)dc;
    assert(v && v->status == ST_OK && v->spirv);
    if (p) assert(p->status == ST_OK && p->spirv);
    last_vs = v;
    last_ps = p;
    draw_count++;
}
int d1_draw_dispatch_compute(const D1ComputeDispatch* disp) {
    assert(disp && disp->spirv && disp->spirv_words);
    last_disp = *disp;
    if (disp->nimages > 0 && disp->images) {
        int n = disp->nimages < STAGE_MAX_RES ? disp->nimages : STAGE_MAX_RES;
        memcpy(last_cs_imgs, disp->images, (size_t)n * sizeof last_cs_imgs[0]);
        last_disp.images = last_cs_imgs;
    }
    if (disp->nstorage > 0 && disp->storage) {
        int n = disp->nstorage < STAGE_MAX_RES ? disp->nstorage : STAGE_MAX_RES;
        memcpy(last_cs_stor, disp->storage, (size_t)n * sizeof last_cs_stor[0]);
        last_disp.storage = last_cs_stor;
    }
    last_cs_spirv = disp->spirv;
    last_cs_words = disp->spirv_words;
    compute_count++;
    return 0;
}

// SPIR-V inspection helpers
static void verify_spirv_header(const uint32_t* w, size_t n) {
    assert(w && n > 5);
    assert(w[0] == 0x07230203u);  // SPIR-V magic
    assert(w[1] == 0x00010500u);  // SPIR-V 1.5
    assert(w[3] > 1);             // bound
    size_t i = 5;
    while (i < n) {
        uint32_t wc = w[i] >> 16;
        assert(wc >= 1 && i + wc <= n);
        i += wc;
    }
    assert(i == n);
}

static unsigned count_op(const uint32_t* w, size_t n, uint32_t op) {
    unsigned cnt = 0;
    for (size_t i = 5; i < n; i += w[i] >> 16)
        if ((w[i] & 0xffffu) == op) cnt++;
    return cnt;
}

static int has_cap(const uint32_t* w, size_t n, uint32_t cap) {
    for (size_t i = 5; i < n; i += w[i] >> 16)
        if ((w[i] & 0xffffu) == SpvOpCapability && (w[i] >> 16) >= 2 && w[i + 1] == cap) return 1;
    return 0;
}

static int has_deco1(const uint32_t* w, size_t n, uint32_t deco, uint32_t arg) {
    for (size_t i = 5; i < n; i += w[i] >> 16)
        if ((w[i] & 0xffffu) == SpvOpDecorate && (w[i] >> 16) >= 4 && w[i + 2] == deco && w[i + 3] == arg) return 1;
    return 0;
}

static int has_var_decos(const uint32_t* w, size_t n, uint32_t d0, uint32_t a0, uint32_t d1, uint32_t a1) {
    for (size_t i = 5; i < n; i += w[i] >> 16) {
        if ((w[i] & 0xffffu) == SpvOpDecorate && (w[i] >> 16) >= 4 && w[i + 2] == d0 && w[i + 3] == a0) {
            uint32_t id = w[i + 1];
            for (size_t j = 5; j < n; j += w[j] >> 16) {
                if ((w[j] & 0xffffu) == SpvOpDecorate && (w[j] >> 16) >= 4 &&
                    w[j + 1] == id && w[j + 2] == d1 && w[j + 3] == a1)
                    return 1;
            }
        }
    }
    return 0;
}

static int has_entry_model(const uint32_t* w, size_t n, uint32_t model) {
    for (size_t i = 5; i < n; i += w[i] >> 16)
        if ((w[i] & 0xffffu) == SpvOpEntryPoint && (w[i] >> 16) >= 3 && w[i + 1] == model) return 1;
    return 0;
}

static int has_local_size(const uint32_t* w, size_t n, uint32_t lx, uint32_t ly, uint32_t lz) {
    for (size_t i = 5; i < n; i += w[i] >> 16) {
        if ((w[i] & 0xffffu) == SpvOpExecutionMode && (w[i] >> 16) >= 6 &&
            w[i + 2] == SpvExecutionModeLocalSize &&
            w[i + 3] == lx && w[i + 4] == ly && w[i + 5] == lz)
            return 1;
    }
    return 0;
}

static int has_ballot_bitcount_excl(const uint32_t* w, size_t n) {
    for (size_t i = 5; i < n; i += w[i] >> 16) {
        if ((w[i] & 0xffffu) == SpvOpGroupNonUniformBallotBitCount && (w[i] >> 16) >= 6 &&
            w[i + 4] == SpvGroupOperationExclusiveScan)
            return 1;
    }
    return 0;
}

static int has_storage_var(const uint32_t* w, size_t n, uint32_t sc) {
    for (size_t i = 5; i < n; i += w[i] >> 16)
        if ((w[i] & 0xffffu) == SpvOpVariable && (w[i] >> 16) >= 4 && w[i + 3] == sc) return 1;
    return 0;
}

// Run spirv-val --target-env vulkan1.2 if available on PATH.
static int g_has_spirv_val = -1;
static void validate_spirv(const uint32_t* w, size_t n, const char* tag) {
    verify_spirv_header(w, n);
    if (g_has_spirv_val < 0)
        g_has_spirv_val = system("command -v spirv-val >/dev/null 2>&1") == 0;
    if (!g_has_spirv_val) return;
    const char* tmp = getenv("TMPDIR");
    char path[256];
    int pn = snprintf(path, sizeof path, "%s/d1_gcn_test_XXXXXX", tmp && *tmp == '/' ? tmp : P_tmpdir);
    assert(pn > 0 && pn < (int)sizeof path);
    int fd = mkstemp(path);
    assert(fd >= 0);
    size_t bytes = n * 4;
    ssize_t wr = write(fd, w, bytes);
    close(fd);
    assert(wr == (ssize_t)bytes);
    char cmd[320];
    snprintf(cmd, sizeof cmd, "spirv-val --target-env vulkan1.2 '%s'", path);
    int rc = system(cmd);
    unlink(path);
    if (rc != 0) {
        fprintf(stderr, "FAIL: spirv-val rejected %s\n", tag);
        assert(rc == 0);
    }
}

// 1. V# format/swizzle cache key invalidation + T# UINT vs SINT image_sig
static void test_vsharp_and_tsharp_cache_keys(void) {
    // Simple VS that loads a formatted vertex attribute from V# pointed to by s[0:1]
    u32 k = 0;
    vs_code[0][k++] = 0xc0820100u;              // s_load_dwordx4 s[4:7], s[0:1], 0
    vs_code[0][k++] = 0xe00c2000u;              // buffer_load_format_xyzw v[0:3], v0, s[4:7], 0 idxen
    vs_code[0][k++] = 0x80010000u;
    vs_code[0][k++] = 0xf80018cfu;              // exp pos0, v0, v1, v2, v3 done
    vs_code[0][k++] = 0x03020100u;
    vs_code[0][k++] = 0xbf810000u;              // s_endpgm

    // PS that loads from T# pointed to by s[0:1]
    k = 0;
    ps_code[0][k++] = 0xc0c20100u;              // s_load_dwordx8 s[4:11], s[0:1], 0
    ps_code[0][k++] = 0xf0000f00u;              // image_load v[0:3], v0, s[4:11] dmask:0xf
    ps_code[0][k++] = 1u << 16;
    ps_code[0][k++] = 0xf800180fu;              // exp mrt0, v0, v1, v2, v3 done
    ps_code[0][k++] = 0x03020100u;
    ps_code[0][k++] = 0xbf810000u;              // s_endpgm

    sh[0x48] = (u64)vs_code[0] >> 8;
    sh[0x08] = (u64)ps_code[0] >> 8;
    sh[0x4C] = (u64)&table[0];                  // VS user[0:1] -> V# at table[0..3]
    sh[0x4D] = 0;
    sh[0x0C] = (u64)&table[8];                  // PS user[0:1] -> T# at table[8..15]
    sh[0x0D] = 0;

    // Draw 1: V# = RGBA8_UNORM (dfmt=10, nfmt=0, dsel=RGBA={4,5,6,7}), T# = 2D UINT (nfmt=4)
    memset(table, 0, sizeof table);
    table[3] = (10u << 15) | (0u << 12) | 4u | (5u << 3) | (6u << 6) | (7u << 9);
    table[8 + 1] = 4u << 26;                    // UINT
    table[8 + 3] = 9u << 28;                    // 2D
    DrawInfo di = {0};
    d1_render_draw(ctx, sh, NULL, &di);
    ShaderEnt* vs_rgba8 = last_vs;
    ShaderEnt* ps_uint = last_ps;
    assert(vs_rgba8->nvbuf_fmts == 1);
    assert(vs_rgba8->vbuf_fmts[0].fmt == (table[3] & 0x7FFFFu));
    assert(ps_uint->nimages == 1 && ps_uint->images[0].is_int == 1);
    validate_spirv(vs_rgba8->spirv, vs_rgba8->spirv_words, "vs_rgba8");
    validate_spirv(ps_uint->spirv, ps_uint->spirv_words, "ps_uint");

    // Draw 2: Same VS + V# = R16G16B16A16_SNORM with BGRA swizzle (dfmt=12, nfmt=1, dsel={6,5,4,7}),
    //         Same PS + T# = 2D SINT (nfmt=5)
    table[3] = (12u << 15) | (1u << 12) | 6u | (5u << 3) | (4u << 6) | (7u << 9);
    table[8 + 1] = 5u << 26;                    // SINT
    d1_render_draw(ctx, sh, NULL, &di);
    ShaderEnt* vs_snorm16 = last_vs;
    ShaderEnt* ps_sint = last_ps;
    assert(vs_snorm16 != vs_rgba8);
    assert(vs_snorm16->sig != vs_rgba8->sig);
    assert(vs_snorm16->vbuf_fmts[0].fmt == (table[3] & 0x7FFFFu));
    assert(vs_snorm16->spirv_words != vs_rgba8->spirv_words ||
           memcmp(vs_snorm16->spirv, vs_rgba8->spirv, vs_snorm16->spirv_words * 4) != 0);
    assert(ps_sint != ps_uint);
    assert(ps_sint->sig != ps_uint->sig);
    assert(ps_sint->images[0].is_int == 2);
    assert(ps_sint->spirv_words != ps_uint->spirv_words ||
           memcmp(ps_sint->spirv, ps_uint->spirv, ps_sint->spirv_words * 4) != 0);
    validate_spirv(vs_snorm16->spirv, vs_snorm16->spirv_words, "vs_snorm16");
    validate_spirv(ps_sint->spirv, ps_sint->spirv_words, "ps_sint");

    // Draw 3: Same PS + T# = 2D FLOAT (nfmt=0), and verify swizzle-only V# change also splits cache
    table[3] = (10u << 15) | (0u << 12) | 6u | (5u << 3) | (4u << 6) | (7u << 9);  // BGRA8_UNORM
    table[8 + 1] = 0u << 26;                    // FLOAT
    d1_render_draw(ctx, sh, NULL, &di);
    ShaderEnt* vs_bgra8 = last_vs;
    ShaderEnt* ps_flt = last_ps;
    assert(vs_bgra8 != vs_rgba8 && vs_bgra8 != vs_snorm16);
    assert(ps_flt != ps_uint && ps_flt != ps_sint && ps_flt->images[0].is_int == 0);
    validate_spirv(vs_bgra8->spirv, vs_bgra8->spirv_words, "vs_bgra8");
    validate_spirv(ps_flt->spirv, ps_flt->spirv_words, "ps_flt");

    // Draw 4: Switch back to Draw 1 descriptors -> cache hits!
    table[3] = (10u << 15) | (0u << 12) | 4u | (5u << 3) | (6u << 6) | (7u << 9);
    table[8 + 1] = 4u << 26;
    d1_render_draw(ctx, sh, NULL, &di);
    assert(last_vs == vs_rgba8 && last_ps == ps_uint);
}

// 2. GroupNonUniform wave ops, dual-source blending Index=1, and VS exp pos1..pos3
static void test_wave_ops_and_exports(void) {
    // 2a. Wave ops PS: v_cmp -> s_wqm_b64 (dynamic predicate), v_mbcnt_lo/hi,
    //     v_readfirstlane_b32, v_readlane_b32 (divergent), AND constant-lane spill slot.
    u32 wave_ps[] = {
        0x7c080100u,                                        // v_cmp_gt_f32 vcc, s0, v0
        (0x17Du << 23) | (4u << 16) | (10u << 8) | 106u,    // s_wqm_b64 s[4:5], vcc
        (35u << 25) | (2u << 17) | (0u << 9) | 193u,        // v_mbcnt_lo_u32_b32 v2, -1, v0
        (36u << 25) | (3u << 17) | (2u << 9) | 193u,        // v_mbcnt_hi_u32_b32 v3, -1, v2
        (0x3Fu << 25) | (6u << 17) | (2u << 9) | 259u,      // v_readfirstlane_b32 s6, v3
        (1u << 25) | (7u << 17) | (6u << 9) | 258u,         // v_readlane_b32 s7, v2, s6
        // Constant-lane spill slot: v_writelane v10, s0, 0; v_readlane s8, v10, 0
        (2u << 25) | (10u << 17) | (128u << 9) | 0u,        // v_writelane_b32 v10, s0, 0
        (1u << 25) | (8u << 17) | (128u << 9) | 266u,       // v_readlane_b32 s8, v10, 0
        0x7e000207u,                                        // v_mov_b32 v0, s7
        0x7e020208u,                                        // v_mov_b32 v1, s8
        0xf800180fu, 0x03020100u,                           // exp mrt0, v0, v1, v2, v3 done
        0xbf810000u,                                        // s_endpgm
    };
    GcnShaderIn in = {.stage = GCN_STAGE_PS, .code = wave_ps, .code_dwords = sizeof wave_ps / 4};
    GcnShaderOut out;
    assert(!gcn_translate(&in, &out) && !out.unsupported);
    validate_spirv(out.spirv, out.spirv_words, "wave_ps");
    assert(has_cap(out.spirv, out.spirv_words, SpvCapabilityGroupNonUniform));
    assert(has_cap(out.spirv, out.spirv_words, SpvCapabilityGroupNonUniformBallot));
    assert(has_cap(out.spirv, out.spirv_words, SpvCapabilityGroupNonUniformShuffle));
    assert(has_cap(out.spirv, out.spirv_words, SpvCapabilityGroupNonUniformQuad));
    assert(has_ballot_bitcount_excl(out.spirv, out.spirv_words));
    assert(count_op(out.spirv, out.spirv_words, SpvOpGroupNonUniformBallotBitCount) == 2);
    assert(count_op(out.spirv, out.spirv_words, SpvOpGroupNonUniformBroadcastFirst) == 1);
    // Only the divergent v_readlane_b32 emits OpGroupNonUniformShuffle; the spill slot uses its fast path!
    assert(count_op(out.spirv, out.spirv_words, SpvOpGroupNonUniformShuffle) == 1);
    assert(count_op(out.spirv, out.spirv_words, SpvOpGroupNonUniformQuadSwap) >= 2);

    // Changing v_mbcnt src0 must change generated SPIR-V (proves src0 is not ignored).
    u32 wave_ps2[sizeof wave_ps / 4];
    memcpy(wave_ps2, wave_ps, sizeof wave_ps);
    wave_ps2[2] = (35u << 25) | (2u << 17) | (0u << 9) | 129u;  // src0 = 1 instead of -1
    GcnShaderIn in2 = {.stage = GCN_STAGE_PS, .code = wave_ps2, .code_dwords = sizeof wave_ps2 / 4};
    GcnShaderOut out2;
    assert(!gcn_translate(&in2, &out2) && !out2.unsupported);
    validate_spirv(out2.spirv, out2.spirv_words, "wave_ps2");
    assert(out.spirv_words != out2.spirv_words || memcmp(out.spirv, out2.spirv, out.spirv_words * 4) != 0);
    gcn_translate_free(&out);
    gcn_translate_free(&out2);

    // 2b. Spill-only v_readlane_b32 must NOT emit OpGroupNonUniformShuffle.
    u32 spill_ps[] = {
        (2u << 25) | (10u << 17) | (128u << 9) | 0u,        // v_writelane_b32 v10, s0, 0
        (1u << 25) | (8u << 17) | (128u << 9) | 266u,       // v_readlane_b32 s8, v10, 0
        0x7e000208u,                                        // v_mov_b32 v0, s8
        0xf800180fu, 0x00000000u,                           // exp mrt0 done
        0xbf810000u,
    };
    GcnShaderIn sp_in = {.stage = GCN_STAGE_PS, .code = spill_ps, .code_dwords = sizeof spill_ps / 4};
    GcnShaderOut sp_out;
    assert(!gcn_translate(&sp_in, &sp_out) && !sp_out.unsupported);
    validate_spirv(sp_out.spirv, sp_out.spirv_words, "spill_ps");
    assert(count_op(sp_out.spirv, sp_out.spirv_words, SpvOpGroupNonUniformShuffle) == 0);
    gcn_translate_free(&sp_out);

    // 2c. Dual-source blending PS: MRT0 -> Location 0 Index 0, MRT1 -> Location 0 Index 1.
    u32 dual_ps[] = {
        0x7e0002f2u,                                        // v_mov_b32 v0, 1.0
        0x7e0802f0u,                                        // v_mov_b32 v4, 0.5
        0xf800000fu, 0x00000000u,                           // exp mrt0, v0..v0
        0xf800181fu, 0x04040404u,                           // exp mrt1, v4..v4 done
        0xbf810000u,
    };
    GcnShaderIn ds_in = {.stage = GCN_STAGE_PS, .code = dual_ps, .code_dwords = sizeof dual_ps / 4, .dual_src = 1};
    GcnShaderOut ds_out;
    assert(!gcn_translate(&ds_in, &ds_out) && !ds_out.unsupported);
    validate_spirv(ds_out.spirv, ds_out.spirv_words, "dual_src_ps");
    assert(has_var_decos(ds_out.spirv, ds_out.spirv_words, SpvDecorationLocation, 0, SpvDecorationIndex, 0));
    assert(has_var_decos(ds_out.spirv, ds_out.spirv_words, SpvDecorationLocation, 0, SpvDecorationIndex, 1));
    gcn_translate_free(&ds_out);

    // Also verify render.c keys dual-source PS variants via CB_BLEND0_CONTROL (ctx[0x1E0]).
    memcpy(ps_code[1], dual_ps, sizeof dual_ps);
    sh[0x08] = (u64)ps_code[1] >> 8;
    sh[0x48] = (u64)vs_code[0] >> 8;
    ctx[0x1E0] = 0;
    DrawInfo di = {0};
    d1_render_draw(ctx, sh, NULL, &di);
    ShaderEnt* ps_nodual = last_ps;
    assert(!has_deco1(ps_nodual->spirv, ps_nodual->spirv_words, SpvDecorationIndex, 1));
    ctx[0x1E0] = (1u << 30) | 15u | (16u << 8);  // ENABLE | SRC1_COLOR | INV_SRC1_COLOR
    d1_render_draw(ctx, sh, NULL, &di);
    ShaderEnt* ps_dual = last_ps;
    assert(ps_dual != ps_nodual);
    assert(has_var_decos(ps_dual->spirv, ps_dual->spirv_words, SpvDecorationLocation, 0, SpvDecorationIndex, 1));
    ctx[0x1E0] = 0;

    // 2d. VS exp pos1 -> ClipDistance (default vs_out_cntl=0), and explicit PA_CL_VS_OUT_CNTL
    //     with MISC_VEC (PointSize + Layer) on pos1 and ClipDistance[0..3] on pos2.
    u32 clip_vs[] = {
        0x7e0002f2u,                                        // v_mov_b32 v0, 1.0
        0x7e0202f0u,                                        // v_mov_b32 v1, 0.5
        0x7e040282u,                                        // v_mov_b32 v2, 2 (layer index)
        0x7e0602f2u,                                        // v_mov_b32 v3, 1.0
        (0x3Eu << 26) | (12u << 4) | 0xfu, 0x03020100u,     // exp pos0, v0..v3
        (0x3Eu << 26) | (13u << 4) | 0xfu, 0x03020100u,     // exp pos1, v0..v3
        (0x3Eu << 26) | (1u << 11) | (14u << 4) | 0xfu, 0x03020100u,  // exp pos2, v0..v3 done
        0xbf810000u,
    };
    GcnShaderIn vs_in = {.stage = GCN_STAGE_VS, .code = clip_vs, .code_dwords = sizeof clip_vs / 4};
    GcnShaderOut vs_out;
    assert(!gcn_translate(&vs_in, &vs_out) && !vs_out.unsupported);
    validate_spirv(vs_out.spirv, vs_out.spirv_words, "clip_vs_default");
    assert(has_cap(vs_out.spirv, vs_out.spirv_words, SpvCapabilityClipDistance));
    assert(has_deco1(vs_out.spirv, vs_out.spirv_words, SpvDecorationBuiltIn, SpvBuiltInClipDistance));
    gcn_translate_free(&vs_out);

    // Explicit PA_CL_VS_OUT_CNTL: MISC_VEC (PointSize | Layer) -> pos1, ClipDistance[0..3] -> pos2
    vs_in.vs_out_cntl = (1u << 21) | (1u << 16) | (1u << 18) | (1u << 22) | 0x0Fu;
    assert(!gcn_translate(&vs_in, &vs_out) && !vs_out.unsupported);
    validate_spirv(vs_out.spirv, vs_out.spirv_words, "clip_vs_misc_layer");
    assert(has_cap(vs_out.spirv, vs_out.spirv_words, SpvCapabilityClipDistance));
    assert(has_cap(vs_out.spirv, vs_out.spirv_words, SpvCapabilityShaderLayer));
    assert(has_deco1(vs_out.spirv, vs_out.spirv_words, SpvDecorationBuiltIn, SpvBuiltInPointSize));
    assert(has_deco1(vs_out.spirv, vs_out.spirv_words, SpvDecorationBuiltIn, SpvBuiltInLayer));
    assert(has_deco1(vs_out.spirv, vs_out.spirv_words, SpvDecorationBuiltIn, SpvBuiltInClipDistance));
    gcn_translate_free(&vs_out);
}

// 3. Destiny shadow cascade bytecode matching must be strictly gated on cascade_override.
static void test_cascade_override_gate(void) {
    // Minimal synthetic shader matching cascade_scan's GCN_CASCADE_FIT signature
    u32 fit_ps[] = {
        0xc2880178u,                                        // s_buffer_load_dwordx4 s[16:19], s[0:3], 0x1e0
        0xc288017cu,                                        // s_buffer_load_dwordx4 s[16:19], s[0:3], 0x1f0
        0xc2880180u,                                        // s_buffer_load_dwordx4 s[16:19], s[0:3], 0x200
        0xc2880184u,                                        // s_buffer_load_dwordx4 s[16:19], s[0:3], 0x210
        0xf0000f00u, 2u << 16,                              // 4x image_load from s[8:15] (images == 4)
        0xf0000f00u, 2u << 16,
        0xf0000f00u, 2u << 16,
        0xf0000f00u, 2u << 16,
        (0x3Fu << 25) | (0u << 17) | (39u << 9) | 256u,     // v_log_f32 v0, v0
        (0x3Fu << 25) | (1u << 17) | (39u << 9) | 257u,     // v_log_f32 v1, v1
        (0x3Fu << 25) | (0u << 17) | (36u << 9) | 256u,     // v_floor_f32 v0, v0
        (0x3Fu << 25) | (1u << 17) | (36u << 9) | 257u,     // v_floor_f32 v1, v1
        (0x3Fu << 25) | (0u << 17) | (37u << 9) | 256u,     // v_exp_f32 v0, v0
        (0x3Fu << 25) | (1u << 17) | (37u << 9) | 257u,     // v_exp_f32 v1, v1
        0xf800180fu, 0x03020100u,                           // exp mrt0 done
        0xbf810000u,                                        // s_endpgm
    };
    GcnShaderIn in = {.stage = GCN_STAGE_PS, .code = fit_ps, .code_dwords = sizeof fit_ps / 4,
                      .cascade = GCN_CASCADE_FIT, .cascade_override = 0};
    GcnShaderOut out;
    assert(!gcn_translate(&in, &out) && !out.unsupported);
    assert(out.cascade == GCN_CASCADE_NONE);
    validate_spirv(out.spirv, out.spirv_words, "cascade_off");
    gcn_translate_free(&out);

    in.cascade_override = 1;
    assert(!gcn_translate(&in, &out) && !out.unsupported);
    assert(out.cascade == GCN_CASCADE_FIT);
    validate_spirv(out.spirv, out.spirv_words, "cascade_on");
    gcn_translate_free(&out);
}

// 4. GCN_STAGE_CS compute shader translation (WorkgroupId, LocalInvocationId,
//    image_load, image_store, buffer_store_dword, s_barrier, LDS ds_write/ds_read) + render.c dispatch cache
static void test_compute_shader_and_dispatch(void) {
    u32 k = 0;
    // User SGPRs: s[0:1] = T# table pointer, s[4:7] = output V# descriptor (8 user SGPRs total).
    // COMPUTE_PGM_RSRC2: USER_SGPR=8, TGID_X_EN=1 (s8), TGID_Y_EN=1 (s9), TIDIG_COMP_CNT=1 (v0=x, v1=y).
    cs_code[0][k++] = 0xc0c60100u;                          // s_load_dwordx8 s[12:19], s[0:1], 0x00 (src T#)
    cs_code[0][k++] = 0xc0ca0108u;                          // s_load_dwordx8 s[20:27], s[0:1], 0x20 (dst T#)
    // Compute global x = s8*8 + v0, y = s9*8 + v1 (stored in v0, v1)
    cs_code[0][k++] = (26u << 25) | (2u << 17) | (0u << 9) | (128u + 2u);  // v_lshlrev_b32 v2, 2, v0 (LDS byte addr)
    cs_code[0][k++] = (37u << 25) | (0u << 17) | (0u << 9) | 8u;           // v_add_i32 v0, vcc, s8, v0
    cs_code[0][k++] = (37u << 25) | (1u << 17) | (1u << 9) | 9u;           // v_add_i32 v1, vcc, s9, v1
    // image_load v[4:7], v[0:1], s[12:19] dmask:0xf
    cs_code[0][k++] = (0x3Cu << 26) | (0u << 18) | (0xfu << 8);
    cs_code[0][k++] = (3u << 16) | (4u << 8) | 0u;
    // LDS write, workgroup barrier, LDS read (+ ds_write2 / ds_read2)
    cs_code[0][k++] = (0x36u << 26) | (13u << 18) | 0u;                    // ds_write_b32 v2, v4
    cs_code[0][k++] = (4u << 8) | 2u;
    cs_code[0][k++] = (0x36u << 26) | (14u << 18) | (2u << 8) | 1u;        // ds_write2_b32 v2, v4, v5 off0=1 off1=2
    cs_code[0][k++] = (5u << 16) | (4u << 8) | 2u;
    cs_code[0][k++] = 0xbf8a0000u;                                         // s_barrier
    cs_code[0][k++] = (0x36u << 26) | (54u << 18) | 0u;                    // ds_read_b32 v4, v2
    cs_code[0][k++] = (4u << 24) | 2u;
    cs_code[0][k++] = (0x36u << 26) | (55u << 18) | (2u << 8) | 1u;        // ds_read2_b32 v[5:6], v2 off0=1 off1=2
    cs_code[0][k++] = (5u << 24) | 2u;
    // image_store v[4:7], v[0:1], s[20:27] dmask:0xf
    cs_code[0][k++] = (0x3Cu << 26) | (8u << 18) | (0xfu << 8);
    cs_code[0][k++] = (5u << 16) | (4u << 8) | 0u;
    // buffer_store_dword v4, v2, s[4:7], 0 offen
    cs_code[0][k++] = (0x38u << 26) | (28u << 18) | (1u << 12);
    cs_code[0][k++] = (128u << 24) | (1u << 16) | (4u << 8) | 2u;
    cs_code[0][k++] = 0xbf810000u;                                         // s_endpgm

    u32 rsrc2 = (8u << 1) | (1u << 7) | (1u << 8) | (1u << 11) | (4u << 15);
    GcnShaderIn in = {
        .stage = GCN_STAGE_CS,
        .code = cs_code[0],
        .code_dwords = k,
        .cs_local_size = {8, 8, 1},
        .cs_pgm_rsrc2 = rsrc2,
        .flatten = 1,
    };
    GcnShaderOut out;
    assert(!gcn_translate(&in, &out) && !out.unsupported);
    validate_spirv(out.spirv, out.spirv_words, "compute_cs");
    assert(has_entry_model(out.spirv, out.spirv_words, SpvExecutionModelGLCompute));
    assert(has_local_size(out.spirv, out.spirv_words, 8, 8, 1));
    assert(has_deco1(out.spirv, out.spirv_words, SpvDecorationBuiltIn, SpvBuiltInWorkgroupId));
    assert(has_deco1(out.spirv, out.spirv_words, SpvDecorationBuiltIn, SpvBuiltInLocalInvocationId));
    assert(has_cap(out.spirv, out.spirv_words, SpvCapabilityStorageImageWriteWithoutFormat));
    assert(count_op(out.spirv, out.spirv_words, SpvOpImageFetch) == 1);
    assert(count_op(out.spirv, out.spirv_words, SpvOpImageWrite) == 1);
    assert(count_op(out.spirv, out.spirv_words, SpvOpControlBarrier) == 1);
    assert(has_storage_var(out.spirv, out.spirv_words, SpvStorageWorkgroup));
    assert(out.nimages == 2);
    assert(out.images[0].is_storage == 0 && out.images[0].load_only == 1);
    assert(out.images[1].is_storage == 1 && out.images[1].load_only == 0);
    gcn_translate_free(&out);

    // Verify render.c d1_render_dispatch translates, caches by (pgm, local_size, image_sig),
    // and invokes d1_draw_dispatch_compute().
    memset(table, 0, sizeof table);
    table[3] = 9u << 28;         // src T#: 2D float
    table[8 + 3] = 9u << 28;     // dst T#: 2D float
    sh[0x20C] = (u64)cs_code[0] >> 8;
    sh[0x20D] = 0;
    sh[0x207] = 8;
    sh[0x208] = 8;
    sh[0x209] = 1;
    sh[0x213] = rsrc2;
    sh[0x240] = (u64)&table[0];
    sh[0x241] = 0;

    d1_render_dispatch(sh, 16, 16, 1, 0);
    assert(compute_count == 1 && last_cs_spirv != NULL);
    const uint32_t* cs_8x8_flt = last_cs_spirv;
    assert(last_disp.gx == 16 && last_disp.gy == 16 && last_disp.nimages == 1 && last_disp.nstorage == 1);
    assert(last_disp.images[0].binding == BIND_CS_IMG && last_disp.storage[0].binding == BIND_CS_STORAGE);
    validate_spirv(last_cs_spirv, last_cs_words, "cs_dispatch_8x8_flt");

    // Second identical dispatch hits the cache!
    d1_render_dispatch(sh, 32, 16, 1, 0);
    assert(compute_count == 2 && last_cs_spirv == cs_8x8_flt);

    // Changing local size (8x8x1 -> 16x4x1) creates a distinct cached compute shader!
    sh[0x207] = 16;
    sh[0x208] = 4;
    d1_render_dispatch(sh, 8, 32, 1, 0);
    assert(compute_count == 3 && last_cs_spirv != cs_8x8_flt);
    const uint32_t* cs_16x4_flt = last_cs_spirv;
    assert(has_local_size(last_cs_spirv, last_cs_words, 16, 4, 1));
    validate_spirv(last_cs_spirv, last_cs_words, "cs_dispatch_16x4_flt");

    // Changing dst T# from float to UINT creates a distinct image_sig variant!
    table[8 + 1] = 4u << 26;
    d1_render_dispatch(sh, 8, 32, 1, 0);
    assert(compute_count == 4 && last_cs_spirv != cs_16x4_flt);
    assert(last_disp.storage[0].is_int == 1);
    validate_spirv(last_cs_spirv, last_cs_words, "cs_dispatch_16x4_uint");

    // Compute shader with dynamic EXEC mask (bounds check via v_cmpx_lt_u32) guarding
    // ds_write_b32, image_store, and buffer_store_dword.
    u32 dyn_cs[] = {
        0xc0c60100u,                                        // s_load_dwordx8 s[12:19], s[0:1], 0x00
        0xc0ca0108u,                                        // s_load_dwordx8 s[20:27], s[0:1], 0x20
        (0x3Eu << 25) | ((0x80u + (10u << 3) + 1u) << 17) | (0u << 9) | 8u,  // v_cmpx_lt_u32 vcc, s8, v0
        (0x36u << 26) | (13u << 18) | 0u, (4u << 8) | 0u,   // ds_write_b32 v0, v4 (masked)
        0xbf8a0000u,                                        // s_barrier
        (0x3Cu << 26) | (8u << 18) | (0xfu << 8), (5u << 16) | (4u << 8) | 0u,  // image_store (masked)
        (0x38u << 26) | (28u << 18) | (1u << 12), (128u << 24) | (1u << 16) | (4u << 8) | 0u,  // buffer_store_dword (masked)
        0xbf810000u,                                        // s_endpgm
    };
    GcnShaderIn din = {
        .stage = GCN_STAGE_CS,
        .code = dyn_cs,
        .code_dwords = sizeof dyn_cs / 4,
        .cs_local_size = {8, 8, 1},
        .cs_pgm_rsrc2 = rsrc2,
    };
    GcnShaderOut dout;
    assert(!gcn_translate(&din, &dout) && !dout.unsupported);
    validate_spirv(dout.spirv, dout.spirv_words, "compute_cs_dyn_exec");
    assert(count_op(dout.spirv, dout.spirv_words, SpvOpImageWrite) == 1);
    assert(count_op(dout.spirv, dout.spirv_words, SpvOpControlBarrier) == 1);
    gcn_translate_free(&dout);
}

int main(void) {
    d1_render_enabled_flag = 1;
    assert((u64)vs_code < (1ull << 40) && (u64)ps_code < (1ull << 40) &&
           (u64)cs_code < (1ull << 40) && (u64)table < (1ull << 32));
    test_vsharp_and_tsharp_cache_keys();
    test_wave_ops_and_exports();
    test_cascade_override_gate();
    test_compute_shader_and_dispatch();
    printf("PASS: V#/T# cache keying, GroupNonUniform wave ops, dual-src/pos1..3 exports, "
           "cascade_override gate, and GCN_STAGE_CS compute (%s)\n",
           g_has_spirv_val ? "spirv-val verified" : "structural check");
    return 0;
}
