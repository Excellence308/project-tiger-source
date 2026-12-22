// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise inline S# discovery, descriptor reads, identity, branch safety and UV crop reuse.
#include "../src/render_int.h"
#include "../src/spirv.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

_Atomic u64 d1_valid_bitmap[D1_GPU_PAGES / 64];
u64 d1_draw_dma_lo, d1_draw_dma_hi;
int d1_mem_valid(u64 addr, u64 len) { return 0; }
int d1_desc_value_slow(void* ctx, const GcnRef* r, int n, u32 out[8]) { return -1; }

static unsigned count_op(const GcnShaderOut* out, unsigned op) {
    unsigned n = 0;
    for (size_t i = 5; i < out->spirv_words; i += out->spirv[i] >> 16) {
        assert(out->spirv[i] >> 16);
        n += (out->spirv[i] & 65535) == op;
    }
    return n;
}

static void crop_taps(void) {
    // Two four-tap filters. The second uses explicit gradients. Vary both
    // the source image and the control-flow path between the filters.
    u32 code[20] = {0};
    for (int i = 0; i < 8; ++i) {
        int j = 2 * i + (i >= 4);
        code[j] = i < 4 ? 0xf0800f00 : 0xf0880f00;
        code[j + 1] = (2u << 21) | ((8 + i * 4) << 8);
    }
    code[17] = 0xf800180f;
    code[18] = 0x241c140c;
    code[19] = 0xbf810000;
    const u32 nop = 0xbf800000;
    const struct {
        u32 between;
        unsigned crop, groups, images, start;
    } cases[] = {
        {nop, 0, 0, 1, 0},         // ordinary shader, unchanged
        {nop, 1, 1, 1, 0},         // eight taps, one guarded pair of loads
        {0xbf860008, 1, 2, 1, 0},  // s_cbranch_vccz to the export, two blocks
        {0xc0c00d00, 1, 2, 2, 0},  // s_load_dwordx8 replaces s[0:7] with another image
        {nop, 1, 1, 1, 15},        // single tap, unchanged
    };
    unsetenv("D1_NO_SPV_OPT");
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        code[8] = cases[i].between;
        unsigned start = cases[i].start;
        GcnShaderIn in = {.stage = GCN_STAGE_PS, .code = code + start,
                          .code_dwords = 20 - start, .crop_uv = cases[i].crop};
        GcnShaderOut ref, out;
        setenv("D1_NO_CROP_REUSE", "1", 1);
        assert(!gcn_translate(&in, &ref) && !ref.unsupported);
        unsetenv("D1_NO_CROP_REUSE");
        assert(!gcn_translate(&in, &out) && !out.unsupported);
        unsigned samples = start ? 1 : 8;
        unsigned saved = in.crop_uv ? samples - cases[i].groups : 0;
        assert(out.n_mimg == samples && (unsigned)out.nimages == cases[i].images);
        assert(count_op(&out, SpvOpConvertUToPtr) + 2 * saved == count_op(&ref, SpvOpConvertUToPtr));
        assert(count_op(&out, SpvOpLoad) + 2 * saved == count_op(&ref, SpvOpLoad));
        assert(count_op(&out, SpvOpImageSampleImplicitLod) == (start ? 0 : 4));
        assert(count_op(&out, SpvOpImageSampleExplicitLod) == (start ? 1 : 4));
        assert(count_op(&out, SpvOpFMul) == count_op(&ref, SpvOpFMul));
        assert(count_op(&out, SpvOpBranchConditional) + saved == count_op(&ref, SpvOpBranchConditional));
        if (!saved)
            assert(out.spirv_words == ref.spirv_words && !memcmp(out.spirv, ref.spirv, out.spirv_words * 4));
        gcn_translate_free(&out);
        gcn_translate_free(&ref);
    }
}

int main(void) {
    crop_taps();
    u32 code[] = {
        0xbf800000,                       // s_nop
        0xbe8803ff, 0x00000001,           // s_mov_b32 s8, literal
        0xbe890381, 0xbe8a03c1,           // s9 = 1, s10 = -1
        0xb00bfffe,                       // s_movk_i32 s11, -2
        0xf0800f00, 2u << 21,             // image_sample using s[8:11]
        0xf0800f00, 2u << 21,
        0xbe880382,                       // change just the first word
        0xf0800f00, 2u << 21,
        0xf800180f, 0, 0xbf810000,
    };
    GcnShaderIn in = {.stage = GCN_STAGE_PS, .code = code, .code_dwords = sizeof code / sizeof *code};
    GcnShaderOut out;
    assert(!gcn_translate(&in, &out) && !out.unsupported && out.nsamplers == 2);
    DescCtx dc = {0};
    u32 words[8];
    for (int i = 0; i < 2; ++i) {
        GcnRef* ref = &out.samplers[i].ref;
        assert(ref->user == -1 && !d1_desc_value(&dc, ref, 4, words));
        assert(words[0] == (u32)i + 1 && words[1] == 1 && words[2] == ~0u && words[3] == ~1u);
        assert(d1_desc_value(&dc, ref, 8, words) < 0);
    }
    gcn_translate_free(&out);
    code[0] = 0xbf860002;                 // s_cbranch_vccz over the first write
    assert(!gcn_translate(&in, &out) && out.unsupported && strstr(out.unsupported_list, "untraced S#"));
    gcn_translate_free(&out);
    puts("inline samplers and repeated crop taps OK");
}
