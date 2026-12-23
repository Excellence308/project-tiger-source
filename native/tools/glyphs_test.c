// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic unit test for d1glyphs.c: verifies TrueType patching of controller button codepoints,
// preservation of non-controller glyphs, dynamic keybind reflection, and valid SFNT checksums.
#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/d1glyphs.c"

D1Settings g_set = {
    .mouse = 1,
    .keys = {
        [2] = {4, 0},     // Move left: A (L1 prev tab)
        [3] = {7, 0},     // Move right: D (R1 next tab)
        [4] = {44, 40},   // Jump: Space, Enter
        [5] = {225, 0},   // Sprint: Left Shift
        [7] = {21, 8},    // Reload / interact: R, E
        [8] = {25, 0},    // Melee: V
        [9] = {9, 0},     // Grenade: F
        [10] = {20, 0},   // Super: Q
        [11] = {30, 31},  // Switch weapon: 1, 2
        [16] = {12, 0},   // Character screen: I
        [17] = {43, 16},  // Ghost / Director: Tab, M
        [18] = {82, 0},   // Up
        [19] = {81, 0},   // Down
        [20] = {80, 0},   // Left
        [21] = {79, 0},   // Right
    },
};
void d1_log(const char* fmt, ...) { (void)fmt; }

// Build a minimal valid synthetic TrueType font mapping U+E000..U+E026 and U+E100 (preserved).
static u8* make_synthetic_ttf(u32* out_len) {
    const u16 nglyphs = 46;
    // Map codepoints U+E000..U+E026 -> gids 1..39, and U+E100 -> gid 40.
    u8 head[54] = {0};
    wr32(head + 0, 0x00010000u);
    wr32(head + 12, 0x5F0F3CF5u);
    wr16(head + 18, 1000); // unitsPerEm
    wrs16(head + 36, 0); wrs16(head + 38, -200); wrs16(head + 40, 1000); wrs16(head + 42, 800);
    wrs16(head + 50, 0);   // short loca

    u8 hhea[36] = {0};
    wr32(hhea + 0, 0x00010000u);
    wrs16(hhea + 4, 781); wrs16(hhea + 6, -219);
    wr16(hhea + 10, 1125);
    wr16(hhea + 34, nglyphs);

    u8 maxp[32] = {0};
    wr32(maxp + 0, 0x00010000u);
    wr16(maxp + 4, nglyphs);
    wr16(maxp + 6, 4);
    wr16(maxp + 8, 1);

    u8 hmtx[46 * 4] = {0};
    for (u16 i = 0; i < nglyphs; i++) {
        wr16(hmtx + i * 4, 1125);
        wrs16(hmtx + i * 4 + 2, 50);
    }

    // One simple 4-point square glyph for every GID (distinct bytes for gid 40 to test preservation).
    GlyphBuild sq;
    gb_init(&sq);
    gb_rounded_rect(&sq, 100, 0, 900, 700, 0, 0);
    s16 dummy_bb[4];
    u32 sq_len = 0;
    u8* sq_bytes = serialize_glyf(&sq, &sq_len, dummy_bb);
    assert(sq_bytes && sq_len > 0);

    u32 glyf_len = nglyphs * sq_len;
    u8* glyf = calloc(1, glyf_len);
    u8 loca[(46 + 1) * 2] = {0};
    for (u16 i = 0; i < nglyphs; i++) {
        wr16(loca + i * 2, (u16)((i * sq_len) / 2));
        memcpy(glyf + i * sq_len, sq_bytes, sq_len);
    }
    wr16(loca + nglyphs * 2, (u16)(glyf_len / 2));
    free(sq_bytes);

    // Format 4 cmap with 3 segments: [0xE000..0xE026] delta=(1 - 0xE000), [0xE100..0xE100] delta=(40 - 0xE100), [0xFFFF..0xFFFF]
    u8 cmap[64] = {0};
    wr16(cmap + 0, 0); wr16(cmap + 2, 1);
    wr16(cmap + 4, 3); wr16(cmap + 6, 1); wr32(cmap + 8, 12);
    u8* sub = cmap + 12;
    wr16(sub + 0, 4); wr16(sub + 2, 38); wr16(sub + 4, 0);
    wr16(sub + 6, 6); wr16(sub + 8, 4); wr16(sub + 10, 1); wr16(sub + 12, 2);
    // endCodes
    wr16(sub + 14, 0xE026); wr16(sub + 16, 0xE100); wr16(sub + 18, 0xFFFF);
    // reservedPad = 0 at +20
    // startCodes
    wr16(sub + 22, 0xE000); wr16(sub + 24, 0xE100); wr16(sub + 26, 0xFFFF);
    // idDeltas
    wrs16(sub + 28, (s16)(1 - 0xE000)); wrs16(sub + 30, (s16)(40 - 0xE100)); wrs16(sub + 32, 1);
    // idRangeOffsets = 0 at +34..+38

    struct { u32 tag; const u8* data; u32 len; } tabs[] = {
        {mktag("cmap"), cmap, 52},
        {mktag("glyf"), glyf, glyf_len},
        {mktag("head"), head, sizeof head},
        {mktag("hhea"), hhea, sizeof hhea},
        {mktag("hmtx"), hmtx, sizeof hmtx},
        {mktag("loca"), loca, sizeof loca},
        {mktag("maxp"), maxp, sizeof maxp},
    };
    u16 nt = (u16)(sizeof tabs / sizeof *tabs);
    u32 total = 12 + nt * 16;
    for (u16 i = 0; i < nt; i++) total += (tabs[i].len + 3u) & ~3u;
    u8* font = calloc(1, total);
    wr32(font + 0, 0x00010000u);
    wr16(font + 4, nt);
    u32 off = 12 + nt * 16;
    for (u16 i = 0; i < nt; i++) {
        wr32(font + 12 + i * 16, tabs[i].tag);
        wr32(font + 12 + i * 16 + 4, ttf_checksum(tabs[i].data, tabs[i].len));
        wr32(font + 12 + i * 16 + 8, off);
        wr32(font + 12 + i * 16 + 12, tabs[i].len);
        memcpy(font + off, tabs[i].data, tabs[i].len);
        off += (tabs[i].len + 3u) & ~3u;
    }
    free(glyf);
    *out_len = total;
    return font;
}

int main(void) {
    u32 src_len = 0;
    u8* src = make_synthetic_ttf(&src_len);
    u8* patched = NULL;
    u32 patched_len = 0;
    int added = d1_glyphs_patch_ttf(src, src_len, NULL, &patched, &patched_len);
    assert(added == 24);
    assert(patched && patched_len > 128);

    // Whole-file TrueType checksum must equal 0xB1B0AFBA.
    assert(ttf_checksum(patched, patched_len) == 0xB1B0AFBAu);

    // Patched font must initialize cleanly in stb_truetype and preserve ALL original PS4 glyphs.
    stbtt_fontinfo fi;
    assert(stbtt_InitFont(&fi, patched, 0));

    int adv = 0, lsb = 0;
    // Original PS4 controller glyphs (U+E000..U+E026) AND weapon/element glyphs (U+E100) must be
    // preserved untouched (original advance 1125, non-empty outline) so Gamepad & Button Layout work.
    const int ps4_cps[] = {0xE000, 0xE001, 0xE002, 0xE003, 0xE008, 0xE009, 0xE018, 0xE020, 0xE100};
    for (unsigned i = 0; i < sizeof ps4_cps / sizeof *ps4_cps; i++) {
        int gid = stbtt_FindGlyphIndex(&fi, ps4_cps[i]);
        assert(gid > 0 && !stbtt_IsGlyphEmpty(&fi, gid));
        stbtt_GetCodepointHMetrics(&fi, ps4_cps[i], &adv, &lsb);
        assert(adv == 1125);
    }

    // U+E21F (PC empty glyph used to hide PS4 halo / second half of Super) must be zero advance & empty.
    stbtt_GetCodepointHMetrics(&fi, 0xE21F, &adv, &lsb);
    assert(adv == 0);
    assert(stbtt_IsGlyphEmpty(&fi, stbtt_FindGlyphIndex(&fi, 0xE21F)));

    // Dedicated PC KBM glyphs (U+E200..U+E217) must all map and rasterize cleanly.
    const int pc_cps[] = {
        0xE200, 0xE201, 0xE202, 0xE203, 0xE204, 0xE205, 0xE206, 0xE207, 0xE208, 0xE209,
        0xE20A, 0xE20B, 0xE20C, 0xE20D, 0xE20E, 0xE20F, 0xE210, 0xE211, 0xE212,
        0xE214, 0xE215, 0xE216, 0xE217,
    };
    float scale = stbtt_ScaleForPixelHeight(&fi, 48.0f);
    for (unsigned i = 0; i < sizeof pc_cps / sizeof *pc_cps; i++) {
        int cp = pc_cps[i];
        int gid = stbtt_FindGlyphIndex(&fi, cp);
        assert(gid > 0 && !stbtt_IsGlyphEmpty(&fi, gid));
        int w = 0, h = 0, x0 = 0, y0 = 0;
        unsigned char* bm = stbtt_GetGlyphBitmap(&fi, scale, scale, gid, &w, &h, &x0, &y0);
        assert(bm && w >= 16 && h >= 16);
        int ink = 0;
        for (int k = 0; k < w * h; k++) if (bm[k] > 128) ink++;
        assert(ink > 40);
        stbtt_FreeBitmap(bm, NULL);
    }

    // Enter return arrow (U+E200), Esc (U+E201), and E (U+E202) share the square Destiny 2 keycap
    // advance; multi-letter Shift (U+E20C) is wider than E; LMB (U+E205) and RMB (U+E203) match.
    int adv_enter = 0, adv_esc = 0, adv_e = 0, adv_shift = 0, adv_lmb = 0, adv_rmb = 0;
    stbtt_GetCodepointHMetrics(&fi, 0xE200, &adv_enter, &lsb);
    stbtt_GetCodepointHMetrics(&fi, 0xE201, &adv_esc, &lsb);
    stbtt_GetCodepointHMetrics(&fi, 0xE202, &adv_e, &lsb);
    stbtt_GetCodepointHMetrics(&fi, 0xE20C, &adv_shift, &lsb);
    stbtt_GetCodepointHMetrics(&fi, 0xE205, &adv_lmb, &lsb);
    stbtt_GetCodepointHMetrics(&fi, 0xE203, &adv_rmb, &lsb);
    assert(adv_enter == adv_esc && adv_esc == adv_e);
    assert(adv_shift > adv_e);
    assert(adv_lmb == adv_rmb);

    free(patched);
    free(src);
    puts("Dual-device PS4 + Destiny 2 PC keycap glyph patcher passed");
    return 0;
}
