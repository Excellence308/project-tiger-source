// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic VOP2 and compressed MRT1 export. No device, window or game data.
#include <assert.h>
#include "../src/gcn_translate.h"
#include "../src/spirv.h"

static void check(unsigned opcode, unsigned format, unsigned pack, unsigned unpack) {
    const uint32_t code[] = {(opcode << 25) | 256, 0xf8000c1f, 0, 0xbf810000};
    GcnShaderIn in = {.stage = GCN_STAGE_PS, .code = code, .code_dwords = 4, .ps_col_format = 4 | (format << 4)};
    GcnShaderOut out = {0};
    assert(gcn_translate(&in, &out) == 0 && !out.unsupported);
    unsigned packs = 0, unpacks = 0;
    for (size_t i = 5; i < out.spirv_words; i += out.spirv[i] >> 16) {
        assert(out.spirv[i] >> 16);
        if ((out.spirv[i] & 65535) != SpvOpExtInst) continue;
        packs += out.spirv[i + 4] == pack;
        unpacks += out.spirv[i + 4] == unpack;
    }
    // v_cvt_pkrtz_f16_f32 (opcode 47) also unpacks once to enforce round-toward-zero.
    assert(packs == 1 && unpacks == (opcode == 47 ? 3u : 2u));
    gcn_translate_free(&out);
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    check(45, 6, GLSLPackSnorm2x16, GLSLUnpackSnorm2x16);
    check(46, 5, GLSLPackUnorm2x16, GLSLUnpackUnorm2x16);
    check(47, 4, GLSLPackHalf2x16, GLSLUnpackHalf2x16);
    return 0;
}
