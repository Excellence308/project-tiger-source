// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic image and export instructions: which are translated, which are named as gaps and which are named
// as left out. No device, window or game data. --dump DIR writes the SPIR-V for a validator.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/gcn_translate.h"
#include "../src/spirv.h"

enum { ATOMIC_ADD = 17, LOAD = 0, STORE = 8, RESINFO = 14, SAMPLE = 32, SAMPLE_CL = 33, SAMPLE_D_CL = 35, SAMPLE_B_CL = 38,
       C = 40, C_CL = 41, C_D = 42, C_L = 44, C_B = 45, C_LZ = 47, CL_O = 49, C_LZ_O = 63, G4_CL = 65,
       G4_L = 68, G4_LZ = 71, G4_C = 72, G4_C_LZ = 79, G4_C_LZ_O = 95, CD = 104 };

static int g_type = 9;
static int desc(void* ctx, const GcnRef* r, int dwords, uint32_t out[8]) {
    memset(out, 0, 32);
    out[3] = (uint32_t)g_type << 28;
    return 0;
}

static const char* g_dump;

static void run(GcnShaderOut* out, const char* name, int stage, int type, const uint32_t* body, int n, int no_min_lod) {
    uint32_t code[32];
    memcpy(code, body, n * 4);
    code[n++] = 0xBF810000u;  // s_endpgm
    g_type = type;
    GcnShaderIn in = {.stage = stage, .code = code, .code_dwords = (size_t)n, .desc = desc, .no_min_lod = no_min_lod};
    assert(!gcn_translate(&in, out));
    if (g_dump && !out->unsupported) {
        char p[512];
        snprintf(p, sizeof p, "%s/%s.%s.spv", g_dump, name, stage == GCN_STAGE_PS ? "frag" : "vert");
        FILE* f = fopen(p, "wb");
        assert(f);
        fwrite(out->spirv, 4, out->spirv_words, f);
        fclose(f);
    }
}
// T# in s[0:7] (user data), S# in s[8:11]; address registers from v4, result from v0
static void mimg(uint32_t w[2], int op, unsigned flags) {
    w[0] = 0xF0000000u | (uint32_t)op << 18 | 1u << 8 | flags;
    w[1] = 4 | 2u << 21;
}
static int has_op(const GcnShaderOut* o, unsigned op) {
    for (size_t i = 5; i < o->spirv_words && o->spirv[i] >> 16; i += o->spirv[i] >> 16)
        if ((o->spirv[i] & 0xffff) == op) return 1;
    return 0;
}

static void image_f(const char* name, int stage, int op, int type, const char* gap, unsigned spv, unsigned flags) {
    uint32_t w[2];
    mimg(w, op, flags);
    GcnShaderOut o;
    run(&o, name, stage, type, w, 2, 0);
    if (gap ? !strstr(o.unsupported_list, gap) : o.unsupported || !has_op(&o, spv)) {
        printf("%s: gaps '%s'\n", name, o.unsupported_list);
        exit(1);
    }
    gcn_translate_free(&o);
}

#define image(n, s, o, t, g, v) image_f(n, s, o, t, g, v, 0)

int main(int argc, char** argv) {
    if (argc > 2 && !strcmp(argv[1], "--dump")) g_dump = argv[2];
    const int PS = GCN_STAGE_PS, VS = GCN_STAGE_VS;
    image("sample", PS, SAMPLE, 9, NULL, SpvOpImageSampleImplicitLod);
    image("cl", PS, SAMPLE_CL, 9, NULL, SpvOpImageSampleImplicitLod);
    image("b_cl", PS, SAMPLE_B_CL, 9, NULL, SpvOpImageSampleImplicitLod);
    image("d_cl", PS, SAMPLE_D_CL, 9, NULL, SpvOpImageSampleExplicitLod);
    image("cl_o", PS, CL_O, 9, NULL, SpvOpImageSampleImplicitLod);
    image("vs_cl", VS, SAMPLE_CL, 9, NULL, SpvOpImageSampleExplicitLod);
    image("cd", PS, CD, 9, NULL, SpvOpImageSampleExplicitLod);
    static const int cmp[] = {C, C_CL, C_D, C_L, C_B, C_LZ, C_LZ_O};
    for (unsigned i = 0; i < sizeof cmp / sizeof *cmp; i++)
        for (int type = 9; type <= 13; type += 2) {  // 2D, cube, 2D array
            char n[32];
            snprintf(n, sizeof n, "c%d_%d", cmp[i], type);
            image(n, PS, cmp[i], type, NULL, SpvOpImageGather);
        }
    image("c_vs", VS, C_LZ, 9, NULL, SpvOpImageGather);
    image("c_3d", PS, C_LZ, 10, "image_sample_c_lz", 0);
    image("g4_lz", PS, G4_LZ, 9, NULL, SpvOpImageGather);
    image("g4_c", PS, G4_C, 9, NULL, SpvOpImageGather);
    image("g4_c_lz", PS, G4_C_LZ, 11, NULL, SpvOpImageGather);
    image("g4_c_lz_o", PS, G4_C_LZ_O, 13, NULL, SpvOpImageGather);
    image("g4_cl", PS, G4_CL, 9, "image_gather4_cl", 0);
    image("g4_l", PS, G4_L, 9, "image_gather4_l", 0);
    image("g4_3d", PS, G4_LZ, 10, "image_gather4_lz", 0);
    image_f("atomic_read", PS, ATOMIC_ADD, 9, "image_atomic_add", 0, 1u << 13);
    image("load", PS, LOAD, 9, NULL, SpvOpImageFetch);
    image("load_cube", PS, LOAD, 11, NULL, SpvOpImageFetch);
    image("resinfo", PS, RESINFO, 9, NULL, SpvOpImageQuerySizeLod);

    GcnShaderOut o;
    uint32_t w[4];
    mimg(w, SAMPLE_CL, 0);
    run(&o, "no_min_lod", PS, 9, w, 2, 1);
    assert(strstr(o.unsupported_list, "image_sample_cl"));
    gcn_translate_free(&o);

    mimg(w, SAMPLE, 1u << 12);  // UNORM: coordinates in texels
    run(&o, "unorm", PS, 9, w, 2, 0);
    assert(!o.unsupported && has_op(&o, SpvOpImageQuerySizeLod) && has_op(&o, SpvOpFDiv));
    gcn_translate_free(&o);

    mimg(w, LOAD, 0);  // a cube loaded from is its faces as an array, beside the cube it also samples
    mimg(w + 2, SAMPLE, 0);
    run(&o, "cube_both", PS, 11, w, 4, 0);
    assert(!o.unsupported && o.nimages == 2 && o.images[0].type == 13 && o.images[1].type == 11);
    gcn_translate_free(&o);

    static const struct { int op; unsigned flags; const char* name; } wr[] = {
        {STORE, 0, "image_store"}, {STORE, 1u << 13, "image_store"}, {ATOMIC_ADD, 0, "image_atomic_add"}};
    for (unsigned i = 0; i < sizeof wr / sizeof *wr; i++) {  // nothing comes back: named, the draw runs
        mimg(w, wr[i].op, wr[i].flags);
        run(&o, "write", PS, 9, w, 2, 0);
        assert(!o.unsupported && !strcmp(o.dropped_list, wr[i].name));
        gcn_translate_free(&o);
    }
    static const struct { int cube_op, type, strict; } st[] = {{C_LZ, 9, 1}, {SAMPLE, 11, 0}, {LOAD, 11, 1}, {LOAD, 13, 0}};
    for (unsigned i = 0; i < sizeof st / sizeof *st; i++) {
        mimg(w, st[i].cube_op, 0);
        run(&o, "strict", PS, st[i].type, w, 2, 0);
        assert(o.nimages == 1 && o.images[0].strict == st[i].strict);
        gcn_translate_free(&o);
    }
    mimg(w, C_L, 0);
    run(&o, "c_l_mip", PS, 9, w, 2, 0);
    assert(!o.unsupported && !strcmp(o.dropped_list, "image_sample_c_l(bilinear:base-mip)"));
    gcn_translate_free(&o);
    // v_interp_mov_f32 v0, attr0.x: only P0 of a flat input is right
    static const struct { int vsrc, flat; const char* left_out; } mv[] = {
        {2, 1, ""}, {2, 0, "v_interp_mov(P0:not-flat)"}, {0, 1, "v_interp_mov(P10/P20)"}, {1, 0, "v_interp_mov(P10/P20)"}};
    for (unsigned i = 0; i < sizeof mv / sizeof *mv; i++) {
        uint32_t code[2] = {0xC8000000u | 2u << 16 | (uint32_t)mv[i].vsrc, 0xBF810000u};
        GcnShaderIn in = {.stage = PS, .code = code, .code_dwords = 2, .desc = desc};
        in.ps_input_cntl[0] = mv[i].flat ? 1u << 10 : 0;
        assert(!gcn_translate(&in, &o) && !o.unsupported && !strcmp(o.dropped_list, mv[i].left_out));
        gcn_translate_free(&o);
    }

    static const struct { int tgt; const char* left_out; } ex[] = {
        {12, ""}, {13, ""}, {14, ""}, {15, ""}, {8, "exp(mrtz:vertex)"}, {0, "exp(mrt:vertex)"}};
    for (unsigned i = 0; i < sizeof ex / sizeof *ex; i++) {
        w[0] = 0xF8000000u | (uint32_t)ex[i].tgt << 4 | 15;
        w[1] = 0;
        run(&o, "exp", VS, 9, w, 2, 0);
        assert(!o.unsupported && !strcmp(o.dropped_list, ex[i].left_out));
        gcn_translate_free(&o);
    }
    w[0] = 0xF8000000u | 8 << 4 | 7;  // depth, stencil and sample mask
    w[1] = 0;
    run(&o, "mrtz", PS, 9, w, 2, 0);
    assert(!o.unsupported && o.writes_depth && !strcmp(o.dropped_list, "exp(mrtz:stencil/mask)"));
    gcn_translate_free(&o);

    char list[24] = "";
    assert(gcn_list_add(list, sizeof list, "image_sample_c_lz") && gcn_list_add(list, sizeof list, "a"));
    assert(!gcn_list_add(list, sizeof list, "a") && !gcn_list_add(list, sizeof list, "image_sample_c_lz"));
    assert(!gcn_list_add(list, sizeof list, "too_long") && !strcmp(list, "image_sample_c_lz a"));
    puts("image and export census OK");
    return 0;
}
