// SPDX-License-Identifier: GPL-2.0-or-later
// gcn_features_test: what vertex shaders make of pos1..pos3 (PA_CL_VS_OUT_CNTL), and which compute shaders are
// translated whole (the others are never run). Hand-assembled GCN, no game code. xlate_vktest runs the stores.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <unistd.h>
#endif
#include "../src/gcn_translate.h"
#include "../src/spirv.h"

static uint32_t vbuf[4];  // the V# every buffer reference reads
static int desc(void* ctx, const GcnRef* r, int dwords, uint32_t out[8]) {
    (void)ctx; (void)r;
    memset(out, 0, 32);
    if (dwords == 4) memcpy(out, vbuf, sizeof vbuf);
    else out[1] = 10u << 20, out[3] = 9u << 28;  // a 2D 8_8_8_8 unorm image
    return 0;
}

// the length of the array decorated as `builtin` (1: not an array, 0: no such output)
static uint32_t output_len(const GcnShaderOut* o, uint32_t builtin) {
    const uint32_t* w = o->spirv;
    uint32_t var = 0, ptr = 0, type = 0, len = 0;
    for (size_t i = 5; i < o->spirv_words; i += w[i] >> 16)
        if ((w[i] & 0xffff) == 71 && w[i + 2] == 11 && w[i + 3] == builtin) var = w[i + 1];
    if (!var) return 0;
    for (size_t i = 5; i < o->spirv_words; i += w[i] >> 16)
        if ((w[i] & 0xffff) == 59 && w[i + 2] == var) ptr = w[i + 1];
    for (size_t i = 5; i < o->spirv_words; i += w[i] >> 16)
        if ((w[i] & 0xffff) == 32 && w[i + 1] == ptr) type = w[i + 3];
    for (size_t i = 5; i < o->spirv_words; i += w[i] >> 16)
        if ((w[i] & 0xffff) == 28 && w[i + 1] == type) len = w[i + 3];
    if (!len) return 1;
    for (size_t i = 5; i < o->spirv_words; i += w[i] >> 16)
        if ((w[i] & 0xffff) == 43 && w[i + 2] == len) return w[i + 3];
    return 0;
}

static void vs(uint32_t cntl, uint32_t features, uint32_t clip, uint32_t cull, uint32_t psize, int left_out) {
    // exp pos0; exp pos1; exp pos2; s_endpgm
    static const uint32_t code[] = {0xF80000CFu, 0x03020100u, 0xF80000DFu, 0x03020100u, 0xF80008EFu, 0x03020100u, 0xBF810000u};
    GcnShaderIn in = {.stage = GCN_STAGE_VS, .code = code, .code_dwords = 7, .vs_out_cntl = cntl, .vs_features = features};
    GcnShaderOut out;
    assert(!gcn_translate(&in, &out) && !out.unsupported);
    assert(output_len(&out, 3) == clip && output_len(&out, 4) == cull && output_len(&out, 1) == psize);
    assert(!!out.dropped_list[0] == left_out);
    gcn_translate_free(&out);
}

// 1: the whole shader is translated, so it may be run
static int cs(const uint32_t* code, size_t n) {
    GcnShaderIn in = {.stage = GCN_STAGE_CS, .code = code, .code_dwords = n, .cs_size = {64, 1, 1}, .cs_rsrc2 = 8 << 1, .desc = desc};
    GcnShaderOut out;
    assert(!gcn_translate(&in, &out));
    int whole = !out.unsupported && !out.dropped_list[0];
    gcn_translate_free(&out);
    return whole;
}

static void check_flatten(void) {
    // s_cbranch_scc1 over s_mov_b64 s[0:1], s[2:3], then s_load_dword s4, s[0:1], 0.
    // The straight path can flatten the load. With the branch the pointer is ambiguous.
    const uint32_t code[] = {0xbf850001, 0xbe800402, 0xc0020100, 0xbf810000};
    GcnShaderOut out;
    GcnShaderIn in = {.stage = GCN_STAGE_VS, .code = code + 1, .code_dwords = 3, .flatten = 1};
    assert(!gcn_translate(&in, &out) && !out.unsupported && out.spirv_words);
    assert(out.nflat == 1 && out.flat[0].ref.user == 2 && !out.unflat_loads);
    gcn_translate_free(&out);
    in.code = code;
    in.code_dwords = 4;
    assert(!gcn_translate(&in, &out) && !out.unsupported && out.spirv_words);
    assert(!out.nflat && out.unflat_loads == 1);
    gcn_translate_free(&out);

    // s_swappc inlines the fetch instructions. Spill both pointer words into v255
    // at opposite ends of the lane range, then restore them into s[0:1].
    const uint32_t main_code[] = {0xbe802108, 0xc0020100, 0xbf810000};
    const uint32_t fetch[] = {
        2u << 25 | 255u << 17 | 128u << 9 | 2u,
        2u << 25 | 255u << 17 | 191u << 9 | 3u,
        1u << 25 | 128u << 9 | 511u,
        1u << 25 | 1u << 17 | 191u << 9 | 511u,
        0xbe802000,
    };
    in.code = main_code;
    in.code_dwords = 3;
    in.fetch = fetch;
    in.fetch_dwords = sizeof fetch / sizeof *fetch;
    assert(!gcn_translate(&in, &out) && !out.unsupported && out.spirv_words);
    assert(out.nflat == 1 && out.flat[0].ref.user == 2);
    gcn_translate_free(&out);
}

static int fail_desc(void* ctx, const GcnRef* r, int dwords, uint32_t out[8]) {
    (void)ctx; (void)r; (void)dwords;
    memset(out, 0, 32);
    return -1;
}

static unsigned count_image_dim(const uint32_t* w, size_t n, uint32_t dim) {
    unsigned cnt = 0;
    for (size_t i = 5; i < n; i += w[i] >> 16)
        if ((w[i] & 0xffffu) == SpvOpTypeImage && (w[i] >> 16) >= 4 && w[i + 3] == dim) cnt++;
    return cnt;
}

static unsigned count_op_name(const uint32_t* w, size_t n, const char* name) {
    unsigned cnt = 0;
    size_t len = strlen(name);
    for (size_t i = 5; i < n; i += w[i] >> 16) {
        uint32_t wc = w[i] >> 16;
        if ((w[i] & 0xffffu) == SpvOpName && wc >= 3) {
            const char* s = (const char*)&w[i + 2];
            size_t maxb = (size_t)(wc - 2) * 4;
            if (len < maxb && !strcmp(s, name)) cnt++;
        }
    }
    return cnt;
}

static void verify_spirv_header(const uint32_t* w, size_t n) {
    assert(w && n > 5 && w[0] == 0x07230203u);
    size_t i = 5;
    while (i < n) {
        uint32_t wc = w[i] >> 16;
        assert(wc >= 1 && i + wc <= n);
        i += wc;
    }
    assert(i == n);
}

static int g_has_spirv_val = -1;
static void validate_spirv(const uint32_t* w, size_t n, const char* tag) {
    verify_spirv_header(w, n);
#ifndef _WIN32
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
#else
    (void)tag;
#endif
}

// Dynamic V# format decoding (dynamic_vbuf_fmt=1): V#-format-invariant VS SPIR-V via 1 shared helper.
static void check_dynamic_vbuf_fmt(void) {
    // VS with all 4 buffer_load_format_{x,xy,xyz,xyzw} ops (mixing idxen=1 and offen=1).
    uint32_t code[] = {
        0xc0820100u,                                                                            // s_load_dwordx4 s[4:7], s[0:1], 0
        (0x38u << 26) | (0u << 18) | (1u << 13), (128u << 24) | (1u << 16) | (4u << 8) | 0u,    // buffer_load_format_x    v4, v0, s[4:7], 0 idxen
        (0x38u << 26) | (1u << 18) | (1u << 13), (128u << 24) | (1u << 16) | (5u << 8) | 0u,    // buffer_load_format_xy   v[5:6], v0, s[4:7], 0 idxen
        (0x38u << 26) | (2u << 18) | (1u << 12), (128u << 24) | (1u << 16) | (8u << 8) | 0u,    // buffer_load_format_xyz  v[8:10], v0, s[4:7], 0 offen
        (0x38u << 26) | (3u << 18) | (1u << 13), (128u << 24) | (1u << 16) | (12u << 8) | 0u,   // buffer_load_format_xyzw v[12:15], v0, s[4:7], 0 idxen
        0xf80018cfu, 0x0f0e0d0cu,                                                               // exp pos0, v12, v13, v14, v15 done
        0xbf810000u,                                                                            // s_endpgm
    };
    const uint32_t fmts[] = {
        (10u << 15) | (0u << 12) | 6u | (5u << 3) | (4u << 6) | (1u << 9),  // 8_8_8_8 UNORM BGRA1
        (12u << 15) | (7u << 12) | 4u | (5u << 3) | (6u << 6) | (7u << 9),  // 16_16_16_16 FLOAT
        (8u << 15)  | (1u << 12) | 4u | (5u << 3) | (6u << 6) | (7u << 9),  // 10_10_10_2 SNORM
        (14u << 15) | (7u << 12) | 4u | (5u << 3) | (6u << 6) | (7u << 9),  // 32_32_32_32 FLOAT
    };

    for (int dv = 0; dv <= 1; dv++) {
        GcnShaderIn in_null = {
            .stage = GCN_STAGE_VS, .code = code, .code_dwords = sizeof code / 4,
            .flatten = 1, .direct_vsharp = dv, .dynamic_vbuf_fmt = 1,
        };
        GcnShaderOut ref;
        assert(!gcn_translate(&in_null, &ref) && !ref.unsupported);
        validate_spirv(ref.spirv, ref.spirv_words, dv ? "dyn_vbuf_direct" : "dyn_vbuf_tbl");
        assert(ref.nvbuf_fmts == 0);
        // Exactly ONE shared vbuf_load_fmt helper OpFunction is emitted regardless of 4 call sites.
        assert(count_op_name(ref.spirv, ref.spirv_words, "vbuf_load_fmt") == 1);

        // Must be byte-identical to desc != NULL across all V# word 3 formats.
        for (size_t fi = 0; fi < sizeof fmts / sizeof *fmts; fi++) {
            memset(vbuf, 0, sizeof vbuf);
            vbuf[3] = fmts[fi];
            GcnShaderIn in_desc = in_null;
            in_desc.desc = desc;
            GcnShaderOut cur;
            assert(!gcn_translate(&in_desc, &cur) && !cur.unsupported);
            assert(cur.nvbuf_fmts == 0);
            assert(cur.spirv_words == ref.spirv_words);
            assert(!memcmp(cur.spirv, ref.spirv, ref.spirv_words * 4));
            gcn_translate_free(&cur);
        }
        gcn_translate_free(&ref);
    }

    // Also verify dynamic_vbuf_fmt=1 validates on CS (includes CS bounds mask inside vbuf_load_fmt).
    {
        uint32_t cs_fmt[] = {
            (0x38u << 26) | (3u << 18) | (1u << 13), (128u << 24) | (0u << 16) | (4u << 8) | 0u,  // buffer_load_format_xyzw v[4:7], v0, s[0:3], 0 idxen
            0xbf810000u,
        };
        GcnShaderIn cin = {
            .stage = GCN_STAGE_CS, .code = cs_fmt, .code_dwords = sizeof cs_fmt / 4,
            .cs_size = {64, 1, 1}, .cs_rsrc2 = 8u << 1, .dynamic_vbuf_fmt = 1,
        };
        GcnShaderOut cout;
        assert(!gcn_translate(&cin, &cout) && !cout.unsupported);
        validate_spirv(cout.spirv, cout.spirv_words, "dyn_vbuf_cs");
        assert(cout.nvbuf_fmts == 0);
        assert(count_op_name(cout.spirv, cout.spirv_words, "vbuf_load_fmt") == 1);
        gcn_translate_free(&cout);
    }
}

// Static Cube / 2DArray T# dimension inference when desc == NULL (or desc() fails).
static void check_static_dim_inference(void) {
    const uint32_t cubeid_v2_w0  = (0x34u << 26) | (324u << 17) | 2u;                         // v_cubeid_f32 v2, v0, v1, v3
    const uint32_t cubeid_v2_w1  = (256u + 0u) | ((256u + 1u) << 9) | ((256u + 3u) << 18);
    const uint32_t mov_v6_v2     = (0x3Fu << 25) | (6u << 17) | (1u << 9) | (256u + 2u);      // v_mov_b32 v6, v2
    const uint32_t mov_v2_0      = (0x3Fu << 25) | (2u << 17) | (1u << 9) | 128u;             // v_mov_b32 v2, 0
    const uint32_t img_smp_w0    = (0x3Cu << 26) | (32u << 18) | (1u << 14) | (0xfu << 8);    // image_sample dmask:0xf da
    const uint32_t img_smp_2d_w0 = (0x3Cu << 26) | (32u << 18) | (0xfu << 8);                 // image_sample dmask:0xf

    // Four T#s loaded from table s[0:1] (offsets 0, 32, 64, 128), sampler in s[12:15]:
    //   T#0: v_cubeid_f32 v2 -> image_sample da=1 vaddr=v0 -> DimCube (type 11)
    //   T#1: v_mov_b32 v6, v2 -> image_sample da=1 vaddr=v4 -> DimCube (type 11, preserved across v_mov_b32)
    //   T#2: v_mov_b32 v2, 0 -> image_sample da=1 vaddr=v0 -> Dim2DArray (type 13, cleared cube, da=1 -> 2DArray)
    //   T#3: image_sample da=0 vaddr=v0 -> Dim2D (type 9)
    uint32_t ps_cube[] = {
        0xc0c20100u,                                              // s_load_dwordx8 s[4:11], s[0:1], 0x00 (T#0)
        0xc0860118u,                                              // s_load_dwordx4 s[12:15], s[0:1], 0x60 (S#0)
        cubeid_v2_w0, cubeid_v2_w1,                               // v_cubeid_f32 v2, v0, v1, v3
        mov_v6_v2,                                                // v_mov_b32 v6, v2
        img_smp_w0, (3u << 21) | (1u << 16) | (8u << 8) | 0u,     // image_sample da=1 v[8:11], v[0:2], s[4:11], s[12:15]
        0xc0c20108u,                                              // s_load_dwordx8 s[4:11], s[0:1], 0x20 (T#1)
        img_smp_w0, (3u << 21) | (1u << 16) | (12u << 8) | 4u,    // image_sample da=1 v[12:15], v[4:6], s[4:11], s[12:15]
        mov_v2_0,                                                 // v_mov_b32 v2, 0
        0xc0c20110u,                                              // s_load_dwordx8 s[4:11], s[0:1], 0x40 (T#2)
        img_smp_w0, (3u << 21) | (1u << 16) | (16u << 8) | 0u,    // image_sample da=1 v[16:19], v[0:2], s[4:11], s[12:15]
        0xc0c20120u,                                              // s_load_dwordx8 s[4:11], s[0:1], 0x80 (T#3)
        img_smp_2d_w0, (3u << 21) | (1u << 16) | (16u << 8) | 0u, // image_sample da=0 v[16:19], v[0:1], s[4:11], s[12:15]
        0xf800180fu, 0x13121110u,                                 // exp mrt0, v16..v19 done
        0xbf810000u,                                              // s_endpgm
    };
    for (int mode = 0; mode < 2; mode++) {
        GcnShaderIn in = {
            .stage = GCN_STAGE_PS, .code = ps_cube, .code_dwords = sizeof ps_cube / 4,
            .ps_input_ena = 0x302, .desc = mode ? fail_desc : NULL,
        };
        GcnShaderOut out;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        validate_spirv(out.spirv, out.spirv_words, mode ? "cube_infer_fail_desc" : "cube_infer_null_desc");
        assert(out.nimages == 4);
        assert(out.images[0].type == 11);  // direct v_cubeid_f32 -> DimCube
        assert(out.images[1].type == 11);  // preserved across v_mov_b32 -> DimCube
        assert(out.images[2].type == 13);  // cleared by v_mov_b32 v2, 0 + da=1 -> Dim2DArray
        assert(out.images[3].type == 9);   // da=0 -> Dim2D
        assert(count_image_dim(out.spirv, out.spirv_words, 3 /*DimCube*/) == 1);
        assert(count_image_dim(out.spirv, out.spirv_words, 1 /*Dim2D*/) == 2);
        gcn_translate_free(&out);
    }

    // Live desc() returning 2D (type 9) MUST take precedence over static inference.
    {
        GcnShaderIn in = {
            .stage = GCN_STAGE_PS, .code = ps_cube, .code_dwords = sizeof ps_cube / 4,
            .ps_input_ena = 0x302, .desc = desc,
        };
        GcnShaderOut out;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        validate_spirv(out.spirv, out.spirv_words, "cube_infer_live_desc_override");
        assert(out.nimages == 4);
        assert(out.images[0].type == 9 && out.images[1].type == 9 &&
               out.images[2].type == 9 && out.images[3].type == 9);
        assert(count_image_dim(out.spirv, out.spirv_words, 3 /*DimCube*/) == 0);
        gcn_translate_free(&out);
    }

    // image_sample_b (bias in v0, coords in v1..v3 -> face ID in v3) infers DimCube when desc == NULL.
    {
        uint32_t ps_bias[] = {
            0xc0c20100u,                                              // s_load_dwordx8 s[4:11], s[0:1], 0x00
            0xc0860118u,                                              // s_load_dwordx4 s[12:15], s[0:1], 0x60
            (0x34u << 26) | (324u << 17) | 3u, cubeid_v2_w1,          // v_cubeid_f32 v3, v0, v1, v3
            (0x3Cu << 26) | (37u << 18) | (1u << 14) | (0xfu << 8),   // image_sample_b dmask:0xf da
            (3u << 21) | (1u << 16) | (8u << 8) | 0u,
            0xf800180fu, 0x0b0a0908u,
            0xbf810000u,
        };
        GcnShaderIn in = {.stage = GCN_STAGE_PS, .code = ps_bias, .code_dwords = sizeof ps_bias / 4, .ps_input_ena = 0x302};
        GcnShaderOut out;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        validate_spirv(out.spirv, out.spirv_words, "cube_infer_sample_b");
        assert(out.nimages == 1 && out.images[0].type == 11);
        gcn_translate_free(&out);
    }

    // CFG merge clears vgpr_cube: MIMG with da=1 infers Dim2DArray (13), da=0 infers Dim2D (9),
    // and image_load follows da without cube promotion.
    {
        uint32_t ps_cfg_da[] = {
            0xc0c20100u,                                              // s_load_dwordx8 s[4:11], s[0:1], 0x00
            0xc0860118u,                                              // s_load_dwordx4 s[12:15], s[0:1], 0x60
            cubeid_v2_w0, cubeid_v2_w1,                               // v_cubeid_f32 v2, ...
            0xbf850001u,                                              // s_cbranch_scc1 +1
            0x7e000000u,                                              // v_nop
            img_smp_w0, (3u << 21) | (1u << 16) | (8u << 8) | 0u,     // image_sample da=1 after merge -> Dim2DArray (13)
            0xf800180fu, 0x0b0a0908u,
            0xbf810000u,
        };
        GcnShaderIn in = {.stage = GCN_STAGE_PS, .code = ps_cfg_da, .code_dwords = sizeof ps_cfg_da / 4, .ps_input_ena = 0x302};
        GcnShaderOut out;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        validate_spirv(out.spirv, out.spirv_words, "cube_infer_cfg_da_2darray");
        assert(out.nimages == 1 && out.images[0].type == 13);
        gcn_translate_free(&out);
    }
    {
        uint32_t ps_cfg_2d[] = {
            0xc0c20100u,                                              // s_load_dwordx8 s[4:11], s[0:1], 0x00
            0xc0860118u,                                              // s_load_dwordx4 s[12:15], s[0:1], 0x60
            cubeid_v2_w0, cubeid_v2_w1,                               // v_cubeid_f32 v2, ...
            0xbf850001u,                                              // s_cbranch_scc1 +1
            0x7e000000u,                                              // v_nop
            img_smp_2d_w0, (3u << 21) | (1u << 16) | (8u << 8) | 0u,  // image_sample da=0 after merge -> Dim2D (9)
            0xf800180fu, 0x0b0a0908u,
            0xbf810000u,
        };
        GcnShaderIn in = {.stage = GCN_STAGE_PS, .code = ps_cfg_2d, .code_dwords = sizeof ps_cfg_2d / 4, .ps_input_ena = 0x302};
        GcnShaderOut out;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        validate_spirv(out.spirv, out.spirv_words, "cube_infer_cfg_clear_2d");
        assert(out.nimages == 1 && out.images[0].type == 9);
        gcn_translate_free(&out);
    }
    {
        uint32_t ps_load[] = {
            0xc0c20100u,                                              // s_load_dwordx8 s[4:11], s[0:1], 0x00
            cubeid_v2_w0, cubeid_v2_w1,                               // v_cubeid_f32 v2, ...
            (0x3Cu << 26) | (0u << 18) | (0xfu << 8),                 // image_load da=0 dmask:0xf
            (1u << 16) | (8u << 8) | 0u,
            0xf800180fu, 0x0b0a0908u,
            0xbf810000u,
        };
        GcnShaderIn in = {.stage = GCN_STAGE_PS, .code = ps_load, .code_dwords = sizeof ps_load / 4, .ps_input_ena = 0x302};
        GcnShaderOut out;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        validate_spirv(out.spirv, out.spirv_words, "cube_infer_load_no_cube");
        assert(out.nimages == 1 && out.images[0].type == 9);
        gcn_translate_free(&out);
    }
    {
        uint32_t ps_load_da[] = {
            0xc0c20100u,                                              // s_load_dwordx8 s[4:11], s[0:1], 0x00
            (0x3Cu << 26) | (0u << 18) | (1u << 14) | (0xfu << 8),    // image_load da=1 dmask:0xf -> Dim2DArray (13)
            (1u << 16) | (8u << 8) | 0u,
            0xf800180fu, 0x0b0a0908u,
            0xbf810000u,
        };
        GcnShaderIn in = {.stage = GCN_STAGE_PS, .code = ps_load_da, .code_dwords = sizeof ps_load_da / 4, .ps_input_ena = 0x302};
        GcnShaderOut out;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        validate_spirv(out.spirv, out.spirv_words, "da_infer_load_2darray");
        assert(out.nimages == 1 && out.images[0].type == 13);
        gcn_translate_free(&out);
    }
}

static uint32_t spv_count_op(const GcnShaderOut* o, uint32_t op) {
    const uint32_t* w = o->spirv;
    uint32_t n = 0;
    for (size_t i = 5; i < o->spirv_words; i += w[i] >> 16)
        if ((w[i] & 0xffffu) == op) n++;
    return n;
}

static uint32_t spv_find_vec_u32(const GcnShaderOut* o, uint32_t count) {
    const uint32_t* w = o->spirv;
    uint32_t u32 = 0;
    for (size_t i = 5; i < o->spirv_words; i += w[i] >> 16)
        if ((w[i] & 0xffffu) == SpvOpTypeInt && w[i + 2] == 32 && w[i + 3] == 0) { u32 = w[i + 1]; break; }
    if (!u32) return 0;
    for (size_t i = 5; i < o->spirv_words; i += w[i] >> 16)
        if ((w[i] & 0xffffu) == SpvOpTypeVector && w[i + 2] == u32 && w[i + 3] == count) return w[i + 1];
    return 0;
}

static uint32_t spv_count_typed_op(const GcnShaderOut* o, uint32_t op, uint32_t type) {
    if (!type) return 0;
    const uint32_t* w = o->spirv;
    uint32_t n = 0;
    for (size_t i = 5; i < o->spirv_words; i += w[i] >> 16)
        if ((w[i] & 0xffffu) == op && w[i + 1] == type) n++;
    return n;
}

static void dump_spv(const char* dir, const char* name, const GcnShaderOut* o) {
    if (!dir) return;
    char path[512];
    snprintf(path, sizeof path, "%s/%s.spv", dir, name);
    FILE* f = fopen(path, "wb");
    assert(f != NULL);
    assert(fwrite(o->spirv, 4, o->spirv_words, f) == o->spirv_words);
    assert(fclose(f) == 0);
}

static void check_direct_vsharp_case(const char* dump_dir, const char* name, const uint32_t* code, size_t ncode,
                                     int direct, uint32_t want_fns, uint32_t want_calls, uint32_t want_v4_ld,
                                     uint32_t want_v2_ld, uint32_t want_v4_phi, uint32_t want_v2_phi) {
    GcnShaderIn in = {.stage = GCN_STAGE_VS, .code = code, .code_dwords = ncode, .desc = desc, .direct_vsharp = direct};
    GcnShaderOut out;
    assert(!gcn_translate(&in, &out) && !out.unsupported && out.spirv_words);
    dump_spv(dump_dir, name, &out);
    uint32_t v4u = spv_find_vec_u32(&out, 4);
    uint32_t v2u = spv_find_vec_u32(&out, 2);
    assert(spv_count_op(&out, SpvOpFunction) == want_fns);
    assert(spv_count_op(&out, SpvOpFunctionCall) == want_calls);
    assert(spv_count_typed_op(&out, SpvOpLoad, v4u) == want_v4_ld);
    assert(spv_count_typed_op(&out, SpvOpLoad, v2u) == want_v2_ld);
    assert(spv_count_typed_op(&out, SpvOpPhi, v4u) == want_v4_phi);
    assert(spv_count_typed_op(&out, SpvOpPhi, v2u) == want_v2_phi);
    gcn_translate_free(&out);
}

static void check_direct_vsharp_coalesce(const char* dump_dir) {
    // SMRD: 0xC0000000 | (op << 22) | (sdst << 15) | ((sbase/2) << 9) | (imm << 8) | off
    const uint32_t smrd_x1[] = {0xC0000000u | 8u << 22 | 8u << 15 | 1u << 8 | 0u, 0xBF810000u};
    const uint32_t smrd_x2[] = {0xC0000000u | 9u << 22 | 8u << 15 | 1u << 8 | 1u, 0xBF810000u};
    const uint32_t smrd_x4[] = {0xC0000000u | 10u << 22 | 8u << 15 | 1u << 8 | 0u, 0xBF810000u};
    const uint32_t smrd_x8_dyn[] = {0xC0000000u | 11u << 22 | 8u << 15 | 4u, 0xBF810000u};  // dynamic offset s4
    const uint32_t smrd_x16[] = {0xC0000000u | 12u << 22 | 16u << 15 | 1u << 8 | 0u, 0xBF810000u};
    // Literal dword offset 0x3fffffff -> byte offset 0xfffffffc, where need = const_off + 12 overflows u32.
    const uint32_t smrd_x4_ovf[] = {0xC0000000u | 10u << 22 | 8u << 15 | 255u, 0x3fffffffu, 0xBF810000u};
    // MUBUF: buffer_load_dwordx3 (op 15) and buffer_load_format_xyzw (op 3), idxen, srsrc=s[0:3], soff=0 (128)
    const uint32_t mubuf_x3[] = {0xE0000000u | 15u << 18 | 1u << 13, 128u << 24, 0xBF810000u};
    const uint32_t mubuf_fmt_xyzw[] = {0xE0000000u | 3u << 18 | 1u << 13, 128u << 24, 0xBF810000u};
    // Multiple loads in one shader must share the single leaf mem_load_u32 helper.
    const uint32_t multi[] = {
        0xC0000000u | 10u << 22 | 8u << 15 | 1u << 8 | 0u,        // s_buffer_load_dwordx4
        0xE0000000u | 13u << 18 | 1u << 13, 128u << 24,           // buffer_load_dwordx2
        0xBF810000u,
    };

    const uint32_t xyzw = 4u | 5u << 3 | 6u << 6 | 7u << 9;
    vbuf[3] = xyzw | 7u << 12 | 14u << 15;  // 32_32_32_32 float

    check_direct_vsharp_case(dump_dir, "smrd_x1_direct", smrd_x1, 2, 1, 2, 1, 0, 0, 0, 0);
    check_direct_vsharp_case(dump_dir, "smrd_x2_direct", smrd_x2, 2, 1, 2, 2, 0, 1, 0, 2);
    check_direct_vsharp_case(dump_dir, "smrd_x4_direct", smrd_x4, 2, 1, 2, 4, 1, 0, 2, 0);
    check_direct_vsharp_case(dump_dir, "smrd_x8_dyn_direct", smrd_x8_dyn, 2, 1, 2, 8, 2, 0, 4, 0);
    check_direct_vsharp_case(dump_dir, "smrd_x16_direct", smrd_x16, 2, 1, 2, 16, 4, 0, 8, 0);
    check_direct_vsharp_case(dump_dir, "smrd_x4_ovf_direct", smrd_x4_ovf, 3, 1, 2, 4, 1, 0, 2, 0);
    check_direct_vsharp_case(dump_dir, "mubuf_x3_direct", mubuf_x3, 3, 1, 2, 3, 0, 1, 0, 2);
    check_direct_vsharp_case(dump_dir, "mubuf_fmt_xyzw_direct", mubuf_fmt_xyzw, 3, 1, 2, 4, 1, 0, 2, 0);
    check_direct_vsharp_case(dump_dir, "multi_direct", multi, 4, 1, 2, 6, 1, 1, 2, 2);
    check_direct_vsharp_case(dump_dir, "smrd_x4_nodirect", smrd_x4, 2, 0, 1, 0, 0, 0, 0, 0);
}

static void check_static_mimg_inference(void) {
    // 1. Static Cube (type 11) via v_cubeid_f32 and Dim2DArray (type 13) via da=1,
    //    with live desc() (returning 2D type 9) taking precedence.
    {
        const uint32_t ps_cube[] = {
            0xc0c20100u,                                              // s_load_dwordx8 s[4:11], s[0:1], 0x00
            0xc0860118u,                                              // s_load_dwordx4 s[12:15], s[0:1], 0x60
            0xd2880006u, 0x04020200u,                                 // v_cubeid_f32 v6, v0, v1, v2
            (0x3Cu << 26) | (32u << 18) | (1u << 14) | (0xfu << 8),   // image_sample da=1 v[8:11], v[4:6]
            (3u << 21) | (1u << 16) | (8u << 8) | 4u,
            0xf800180fu, 0x0b0a0908u,
            0xbf810000u,
        };
        GcnShaderIn in = {.stage = GCN_STAGE_PS, .code = ps_cube, .code_dwords = sizeof ps_cube / 4, .ps_input_ena = 0x302};
        GcnShaderOut out;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        assert(out.nimages == 1 && out.images[0].type == 11);
        gcn_translate_free(&out);

        in.desc = desc;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        assert(out.nimages == 1 && out.images[0].type == 9);
        gcn_translate_free(&out);
    }
    {
        const uint32_t ps_2darr[] = {
            0xc0c20100u,
            0xc0860118u,
            (0x3Cu << 26) | (32u << 18) | (1u << 14) | (0xfu << 8),   // image_sample da=1 (no v_cubeid)
            (3u << 21) | (1u << 16) | (8u << 8) | 4u,
            0xf800180fu, 0x0b0a0908u,
            0xbf810000u,
        };
        GcnShaderIn in = {.stage = GCN_STAGE_PS, .code = ps_2darr, .code_dwords = sizeof ps_2darr / 4, .ps_input_ena = 0x302};
        GcnShaderOut out;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        assert(out.nimages == 1 && out.images[0].type == 13);
        gcn_translate_free(&out);
    }

    // 2. VS image_load unwritten v1 -> Dim1D (8), live desc overrides to 2D (9).
    {
        const uint32_t vs_1d[] = {
            0xc0c20100u,
            (0x3Cu << 26) | (0u << 18) | (0xfu << 8),
            (1u << 16) | (8u << 8) | 0u,
            0xf80008cfu, 0x0b0a0908u,
            0xbf810000u,
        };
        GcnShaderIn in = {.stage = GCN_STAGE_VS, .code = vs_1d, .code_dwords = sizeof vs_1d / 4};
        GcnShaderOut out;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        assert(out.nimages == 1 && out.images[0].type == 8 && out.images[0].is_int == 0);
        gcn_translate_free(&out);

        // A draw whose texture cannot be read keeps the plain 2D form: this guess is for load time only.
        in.live = 1;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        assert(out.nimages == 1 && out.images[0].type == 9);
        gcn_translate_free(&out);

        in.desc = desc;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        assert(out.nimages == 1 && out.images[0].type == 9);
        gcn_translate_free(&out);
    }

    // 3. VS image_load_mip with zeroed triple (v4=0, v5=0, v6=0) -> Dim1D (8).
    {
        const uint32_t vs_1d_zero3[] = {
            0xc0c20100u,
            (0x3Fu << 25) | (4u << 17) | (1u << 9) | 128u,
            (0x3Fu << 25) | (5u << 17) | (1u << 9) | 128u,
            (0x3Fu << 25) | (6u << 17) | (1u << 9) | 128u,
            (0x3Cu << 26) | (1u << 18) | (0xfu << 8),
            (1u << 16) | (4u << 8) | 4u,
            0xf80008cfu, 0x07060504u,
            0xbf810000u,
        };
        GcnShaderIn in = {.stage = GCN_STAGE_VS, .code = vs_1d_zero3, .code_dwords = sizeof vs_1d_zero3 / 4};
        GcnShaderOut out;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        assert(out.nimages == 1 && out.images[0].type == 8 && out.images[0].is_int == 0);
        gcn_translate_free(&out);
    }

    // 4. PS image_load UINT / SINT / float-abs consumer classification.
    {
        const uint32_t ps_uint[] = {
            0xc0c20100u,
            (0x3Fu << 25) | (4u << 17) | (1u << 9) | 129u,
            (0x3Fu << 25) | (5u << 17) | (1u << 9) | 130u,
            (0x3Cu << 26) | (0u << 18) | (0x1u << 8),
            (1u << 16) | (8u << 8) | 4u,
            (27u << 25) | (8u << 17) | (8u << 9) | 255u, 0x000000ffu,
            (0x3Fu << 25) | (8u << 17) | (6u << 9) | (256u + 8u),
            0xf800180fu, 0x08080808u,
            0xbf810000u,
        };
        GcnShaderIn in = {.stage = GCN_STAGE_PS, .code = ps_uint, .code_dwords = sizeof ps_uint / 4, .ps_input_ena = 0x302};
        GcnShaderOut out;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        assert(out.nimages == 1 && out.images[0].type == 9 && out.images[0].is_int == 1);
        gcn_translate_free(&out);

        const uint32_t ps_sint[] = {
            0xc0c20100u,
            (0x3Fu << 25) | (4u << 17) | (1u << 9) | 129u,
            (0x3Fu << 25) | (5u << 17) | (1u << 9) | 130u,
            (0x3Cu << 26) | (0u << 18) | (0x1u << 8),
            (1u << 16) | (8u << 8) | 4u,
            (0x3Fu << 25) | (8u << 17) | (5u << 9) | (256u + 8u),
            0xf800180fu, 0x08080808u,
            0xbf810000u,
        };
        in.code = ps_sint; in.code_dwords = sizeof ps_sint / 4;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        assert(out.nimages == 1 && out.images[0].type == 9 && out.images[0].is_int == 2);
        gcn_translate_free(&out);

        const uint32_t ps_fabs[] = {
            0xc0c20100u,
            (0x3Fu << 25) | (4u << 17) | (1u << 9) | 129u,
            (0x3Fu << 25) | (5u << 17) | (1u << 9) | 130u,
            (0x3Cu << 26) | (0u << 18) | (0x1u << 8),
            (1u << 16) | (8u << 8) | 4u,
            (27u << 25) | (8u << 17) | (8u << 9) | 255u, 0x7fffffffu,
            0xf800180fu, 0x08080808u,
            0xbf810000u,
        };
        in.code = ps_fabs; in.code_dwords = sizeof ps_fabs / 4;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        assert(out.nimages == 1 && out.images[0].type == 9 && out.images[0].is_int == 0);
        gcn_translate_free(&out);
    }

    // 5. Multi-tap PS Dim2D image_load_mip reusing overlapping VGPRs must stay Dim2D (9).
    {
        const uint32_t ps_2d_reuse[] = {
            0xc0c20100u,
            (0x3Fu << 25) | (4u << 17) | (1u << 9) | 129u,
            (0x3Fu << 25) | (5u << 17) | (1u << 9) | 130u,
            (0x3Fu << 25) | (6u << 17) | (1u << 9) | 128u,
            (0x3Cu << 26) | (1u << 18) | (0x1u << 8),
            (1u << 16) | (10u << 8) | 4u,
            (0x3Fu << 25) | (5u << 17) | (1u << 9) | 131u,
            (0x3Fu << 25) | (6u << 17) | (1u << 9) | 132u,
            (0x3Fu << 25) | (7u << 17) | (1u << 9) | 128u,
            (0x3Cu << 26) | (1u << 18) | (0x1u << 8),
            (1u << 16) | (11u << 8) | 5u,
            0xf800180fu, 0x0b0b0a0au,
            0xbf810000u,
        };
        GcnShaderIn in = {.stage = GCN_STAGE_PS, .code = ps_2d_reuse, .code_dwords = sizeof ps_2d_reuse / 4, .ps_input_ena = 0x302};
        GcnShaderOut out;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        assert(out.nimages == 1 && out.images[0].type == 9);
        gcn_translate_free(&out);
    }

    // 6. PS Dim3D CFG-wide dead z (v_mov_b32 in branch, predecessor-block def) + live negative controls.
    {
        const uint32_t ps_3d_cfg[] = {
            0xc0c20100u,
            0xc0860118u,
            (0x3Fu << 25) | (16u << 17) | (1u << 9) | 240u,
            (0x3Fu << 25) | (8u << 17) | (1u << 9) | 128u,
            0xbf850007u,
            (0x3Fu << 25) | (4u << 17) | (1u << 9) | 240u,
            (0x3Fu << 25) | (5u << 17) | (1u << 9) | 240u,
            (0x3Fu << 25) | (6u << 17) | (1u << 9) | (256u + 16u),
            (0x3Cu << 26) | (39u << 18) | (0xfu << 8),
            (3u << 21) | (1u << 16) | (8u << 8) | 4u,
            0xbf820001u,
            0x7e000000u,
            0xf800180fu, 0x08080808u,
            0xbf810000u,
        };
        GcnShaderIn in = {.stage = GCN_STAGE_PS, .code = ps_3d_cfg, .code_dwords = sizeof ps_3d_cfg / 4, .ps_input_ena = 0x302};
        GcnShaderOut out;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        assert(out.nimages == 1 && out.images[0].type == 10);
        gcn_translate_free(&out);

        uint32_t ps_2d_cfg_live[sizeof ps_3d_cfg / 4];
        memcpy(ps_2d_cfg_live, ps_3d_cfg, sizeof ps_3d_cfg);
        ps_2d_cfg_live[(sizeof ps_3d_cfg / 4) - 2] = 0x06080808u;
        in.code = ps_2d_cfg_live;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        assert(out.nimages == 1 && out.images[0].type == 9);
        gcn_translate_free(&out);

        const uint32_t ps_3d_pred[] = {
            0xc0c20100u,
            0xc0860118u,
            (0x3Fu << 25) | (6u << 17) | (1u << 9) | 240u,
            (0x3Fu << 25) | (8u << 17) | (1u << 9) | 128u,
            0xbf850006u,
            (0x3Fu << 25) | (4u << 17) | (1u << 9) | 240u,
            (0x3Fu << 25) | (5u << 17) | (1u << 9) | 240u,
            (0x3Cu << 26) | (39u << 18) | (0xfu << 8),
            (3u << 21) | (1u << 16) | (8u << 8) | 4u,
            0xbf820001u,
            0x7e000000u,
            0xf800180fu, 0x08080808u,
            0xbf810000u,
        };
        in.code = ps_3d_pred; in.code_dwords = sizeof ps_3d_pred / 4;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        assert(out.nimages == 1 && out.images[0].type == 10);
        gcn_translate_free(&out);

        const uint32_t ps_2d_interp_p2[] = {
            0xc0c20100u,
            0xc0860118u,
            (0x3Fu << 25) | (4u << 17) | (1u << 9) | 240u,
            (0x3Fu << 25) | (5u << 17) | (1u << 9) | 240u,
            (0x32u << 26) | (6u << 18) | (0u << 16) | (0u << 10) | (0u << 8) | 0u,
            (0x3Cu << 26) | (32u << 18) | (0xfu << 8),
            (3u << 21) | (1u << 16) | (8u << 8) | 4u,
            (0x32u << 26) | (6u << 18) | (1u << 16) | (0u << 10) | (0u << 8) | 1u,
            0xf800180fu, 0x060a0908u,
            0xbf810000u,
        };
        in.code = ps_2d_interp_p2; in.code_dwords = sizeof ps_2d_interp_p2 / 4;
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        assert(out.nimages == 1 && out.images[0].type == 9);
        gcn_translate_free(&out);
    }
}

int main(int argc, char** argv) {
    const char* dump_dir = (argc > 2 && !strcmp(argv[1], "--dump")) ? argv[2] : NULL;
    check_flatten();
    check_direct_vsharp_coalesce(dump_dir);
    check_dynamic_vbuf_fmt();
    check_static_dim_inference();
    check_static_mimg_inference();
    enum { ALL = GCN_VS_CLIP | GCN_VS_CULL | GCN_VS_PSIZE, VEC0 = 1 << 22, VEC1 = 1 << 23, MISC = 1 << 21 };
    vs(0, ALL, 0, 0, 0, 1);                        // nothing enabled: pos1 and pos2 are not clip distances
    vs(VEC0 | 0x0b, ALL, 3, 0, 0, 1);              // three of the first four clip; pos2 is nothing
    vs(VEC0 | 0x03 << 8, ALL, 0, 2, 0, 1);         // cull only
    vs(VEC0 | VEC1 | 0x31 | 0x07 << 8, ALL, 3, 2, 0, 0);  // mixed: clip 0, 4, 5 and cull 1, 2 (0 only clips)
    vs(VEC0 | 0x0f, 0, 0, 0, 0, 1);                // a device without the features: as before
    vs(MISC | 1 << 16 | VEC0 | 1, ALL, 1, 0, 1, 0);  // point size, then the distances in pos2
    vs(MISC | 1 << 18, ALL, 0, 0, 0, 1);           // layer: left out

    // buffer_store_format_xyzw v0, v0, s[0:3], idxen; s_endpgm
    const uint32_t store[] = {0xE0000000u | 7u << 18 | 1u << 13, 0x80u << 24, 0xBF810000u};
    const uint32_t xyzw = 4u | 5u << 3 | 6u << 6 | 7u << 9;
    vbuf[3] = xyzw | 0u << 12 | 10u << 15;  // 8_8_8_8 unorm
    assert(cs(store, 3));
    vbuf[3] = xyzw | 7u << 12 | 12u << 15;  // 16_16_16_16 float
    assert(cs(store, 3));
    vbuf[3] = xyzw | 7u << 12 | 6u << 15;   // 10_11_11 float: not converted, so not run
    assert(!cs(store, 3));
    vbuf[3] = xyzw | 0u << 12 | 1u << 15;   // one byte: not whole words
    assert(!cs(store, 3));
    // image_store v[0:3], v[0:1], s[0:7]; s_endpgm
    const uint32_t image[] = {0xF0000000u | 8u << 18 | 15u << 8, 0, 0xBF810000u};
    assert(cs(image, 3));
    // v_mbcnt_lo_u32_b32 v0, -1, v0; v_readfirstlane_b32 s0, v0; s_barrier
    const uint32_t mbcnt[] = {35u << 25 | 193u, 0xBF810000u};
    const uint32_t lane[] = {0x7E000000u | 2u << 9 | 256u, 0xBF810000u};
    const uint32_t barrier[] = {0xBF8A0000u, 0xBF810000u};
    assert(!cs(mbcnt, 2) && !cs(lane, 2) && cs(barrier, 2));
    puts("gcn_features_test: PASS");
    return 0;
}
