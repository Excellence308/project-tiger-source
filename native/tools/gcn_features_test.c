// SPDX-License-Identifier: GPL-2.0-or-later
// gcn_features_test: what vertex shaders make of pos1..pos3 (PA_CL_VS_OUT_CNTL), and which compute shaders are
// translated whole (the others are never run). Hand-assembled GCN, no game code. xlate_vktest runs the stores.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/gcn_translate.h"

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

int main(void) {
    check_flatten();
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
