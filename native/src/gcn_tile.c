// SPDX-License-Identifier: GPL-2.0-or-later
// GCN (PS4) texture tiling: micro (1D) and macro (2D) tiled layouts, read back to linear rows.
// Written from the documented GCN address formulas (pipe/bank swizzles, tile splits, macro tile
// modes); 1 sample, thin (non-3D) modes only. The 1D thick mode used by volumes is in draw.c.
// The macro tile mode table, tile splits and pipe/bank equations for the PS4's GPU are the ones in
// shadPS4 (GPL-2.0-or-later: video_core/amdgpu/tiling.cpp and host_shaders/tiling.comp);
// tools/gcn_tile_test.c holds fingerprints of the addresses that code computes.
#include "gcn_tile.h"
#include <string.h>

enum { MT_DISPLAY = 0, MT_DEPTH = 2 };

typedef struct {
    int macro, micro;                   // layout and micro tile order
    uint32_t bpe, split;                // bytes per element, tile split (bytes)
    GcnMacroTile mt;
    uint32_t micro_bytes;               // after the split
    uint32_t spt;                       // slices per tile (tile split)
    uint32_t ix[8], iy[8];              // pixel index bits within a micro tile, per x / y (0..7)
} Mode;

static uint32_t bitw(uint32_t v) { uint32_t n = 0; while (v) { n++; v >>= 1; } return n; }

// pixel number within an 8x8 micro tile, split into the x part and the y part (disjoint bits)
static void micro_order(Mode* M) {
    // bit positions of x0 x1 x2 y0 y1 y2 in the pixel number
    int px[3], py[3];
    if (M->micro == MT_DISPLAY) {
        switch (M->bpe) {
        case 1: px[0] = 0; px[1] = 1; px[2] = 2; py[1] = 3; py[0] = 4; py[2] = 5; break;
        case 2: px[0] = 0; px[1] = 1; px[2] = 2; py[0] = 3; py[1] = 4; py[2] = 5; break;
        case 4: px[0] = 0; px[1] = 1; py[0] = 2; px[2] = 3; py[1] = 4; py[2] = 5; break;
        case 8: px[0] = 0; py[0] = 1; px[1] = 2; px[2] = 3; py[1] = 4; py[2] = 5; break;
        default: px[0] = 0; py[0] = 1; px[1] = 2; py[1] = 3; px[2] = 4; py[2] = 5; break;
        }
    } else {
        px[0] = 0; py[0] = 1; px[1] = 2; py[1] = 3; px[2] = 4; py[2] = 5;
    }
    for (uint32_t v = 0; v < 8; v++) {
        M->ix[v] = M->iy[v] = 0;
        for (int b = 0; b < 3; b++) {
            if (v >> b & 1) { M->ix[v] |= 1u << px[b]; M->iy[v] |= 1u << py[b]; }
        }
    }
}

static int mode_of(uint32_t tile, uint32_t bpe, Mode* M) {
    memset(M, 0, sizeof *M);
    M->bpe = bpe;
    switch (tile) {
    case 0: case 1: case 2: case 3: case 4: M->macro = 1; M->micro = MT_DEPTH; break;
    case 5: M->micro = MT_DEPTH; break;
    case 9: M->micro = MT_DISPLAY; break;
    case 10: M->macro = 1; M->micro = MT_DISPLAY; break;
    default: return 0;
    }
    if (bpe != 1 && bpe != 2 && bpe != 4 && bpe != 8 && bpe != 16) return 0;
    M->micro_bytes = 64 * bpe;
    if (!M->macro) return 1;
    // tile split: depth modes have a fixed one, colour modes take 2 samples' worth (256 at least)
    static const uint32_t depth_split[5] = {64, 128, 256, 512, 1024};
    uint32_t split = M->micro == MT_DEPTH ? depth_split[tile] : (2 * M->micro_bytes > 256 ? 2 * M->micro_bytes : 256);
    if (split > 1024) split = 1024;
    M->split = split;
    uint32_t tile_bytes = split < M->micro_bytes ? split : M->micro_bytes;
    // The split selects the same Liverpool macro table as thin mode 14.
    if (!gcn_tile14_params(tile_bytes / 64, &M->mt)) return 0;
    M->spt = M->micro_bytes / tile_bytes;
    M->micro_bytes = tile_bytes;
    return 1;
}

// layout of one mip level (sizes in elements): padded pitch and height, bytes per slice,
// and whether this level of a macro tiled surface falls back to micro tiling
int gcn_tile_level(uint32_t tile, uint32_t bpe, uint32_t ew, uint32_t eh, uint32_t level, GcnLevel* out) {
    Mode M;
    if (!mode_of(tile, bpe, &M)) return -1;
    out->micro = !M.macro || !gcn_tile14_is_macro_mip(level, ew, eh, &M.mt);
    gcn_tile14_slice_align(ew, eh, bpe, !out->micro, &M.mt, &out->pitch, &out->height);
    out->bytes = (uint64_t)out->pitch * out->height * bpe;
    return 0;
}

#ifdef GCN_TILE_REFERENCE  // per-element address functions: the tests compare gcn_untile with them
// reference: byte offset of element (x, y) of slice `slice` of a macro tiled level
uint64_t gcn_tile_addr_macro(uint32_t tile, uint32_t bpe, uint32_t x, uint32_t y, uint32_t slice, uint32_t pitch, uint32_t height, uint32_t bank_swizzle) {
    Mode M;
    if (!mode_of(tile, bpe, &M) || !M.macro) return 0;
    micro_order(&M);
    uint32_t pix = M.ix[x & 7] | M.iy[y & 7];
    uint32_t elem = pix * bpe, tss = 0;
    if (M.spt > 1) { tss = elem / M.split; elem %= M.split; }
    uint32_t mpr = pitch / M.mt.macro_w;
    uint64_t macro_off = ((uint64_t)(y / M.mt.macro_h) * mpr + x / M.mt.macro_w) * M.mt.mt_bytes;
    uint64_t slice_bytes = (uint64_t)mpr * (height / M.mt.macro_h) * M.mt.mt_bytes;
    uint64_t slice_off = slice_bytes * (tss + (uint64_t)M.spt * slice);
    uint32_t tile_off = ((y / 8) % M.mt.bank_h) * M.micro_bytes;  // bank width 1: no column term
    uint64_t total = slice_off + macro_off + elem + tile_off;
    uint32_t tx = x / 8, ty = y / 8;
#define B(v, n) (((v) >> (n)) & 1)
    uint32_t pipe = (B(tx, 0) ^ B(ty, 0) ^ B(tx, 1)) | (B(tx, 1) ^ B(ty, 1)) << 1 | (B(tx, 2) ^ B(ty, 2)) << 2;
    uint32_t bx = x / 8 / 8, by = y / 8 / M.mt.bank_h, bank = 0;
    switch (M.mt.num_banks) {
    case 16: bank = (B(bx, 0) ^ B(by, 3)) | (B(bx, 1) ^ B(by, 2) ^ B(by, 3)) << 1 | (B(bx, 2) ^ B(by, 1)) << 2 | (B(bx, 3) ^ B(by, 0)) << 3; break;
    case 8: bank = (B(bx, 0) ^ B(by, 2)) | (B(bx, 1) ^ B(by, 1) ^ B(by, 2)) << 1 | (B(bx, 2) ^ B(by, 0)) << 2; break;
    case 4: bank = (B(bx, 0) ^ B(by, 1)) | (B(bx, 1) ^ B(by, 0)) << 1; break;
    case 2: bank = B(bx, 0) ^ B(by, 0); break;
    }
#undef B
    uint32_t slice_rot = (M.mt.num_banks / 2 - 1) * slice;
    uint32_t split_rot = (M.mt.num_banks / 2 + 1) * tss;
    bank ^= bank_swizzle + slice_rot;
    bank ^= split_rot;
    bank &= M.mt.num_banks - 1;
    return (total & 255) | (uint64_t)pipe << 8 | (uint64_t)bank << 11 | (total >> 8) << (11 + M.mt.bank_bits);
}

// reference: byte offset of element (x, y) in a micro tiled level
uint64_t gcn_tile_addr_micro(uint32_t tile, uint32_t bpe, uint32_t x, uint32_t y, uint32_t pitch) {
    Mode M;
    if (!mode_of(tile, bpe, &M)) return 0;
    micro_order(&M);
    return ((uint64_t)(y / 8) * (pitch / 8) + x / 8) * 64 * bpe + (uint64_t)(M.ix[x & 7] | M.iy[y & 7]) * bpe;
}
#endif

static inline void cp(uint8_t* d, const uint8_t* s, uint32_t bpe) {
    switch (bpe) {
    case 1: *d = *s; break;
    case 2: memcpy(d, s, 2); break;
    case 4: memcpy(d, s, 4); break;
    case 8: memcpy(d, s, 8); break;
    default: memcpy(d, s, 16); break;
    }
}

// Untile one slice of one level into packed rows of w elements. `src` points at the level's
// first slice for macro tiling (the slice index takes part in the bank rotation and offset) and
// at this slice for micro tiling.
void gcn_untile(uint8_t* dst, const uint8_t* src, uint64_t src_len, uint32_t w, uint32_t h, const GcnLevel* lv, uint32_t tile, uint32_t bpe, uint32_t slice,
                uint32_t bank_swizzle, uint32_t* scratch) {
    Mode M;
    if (!mode_of(tile, bpe, &M)) return;
    micro_order(&M);
    if (!M.macro || lv->micro) {
        uint32_t tpr = lv->pitch / 8;
        for (uint32_t y = 0; y < h; y++) {
            uint64_t row = (uint64_t)(y >> 3) * tpr * 64 * bpe;
            uint32_t iy = M.iy[y & 7];
            uint8_t* d = dst + (uint64_t)y * w * bpe;
            for (uint32_t x = 0; x < w; x++, d += bpe) {
                uint64_t o = row + ((uint64_t)(x >> 3) * 64 + (M.ix[x & 7] | iy)) * bpe;
                if (o + bpe <= src_len) cp(d, src + o, bpe);
            }
        }
        return;
    }
    // The address splits into an x part and a y part: offsets add, pipe and bank bits xor, and the
    // tile split slice (bits of the pixel number, disjoint between x and y) adds. Work out the
    // x parts once per level (scratch: 4 words per column).
    uint32_t mpr = lv->pitch / M.mt.macro_w;
    uint64_t slice_bytes = (uint64_t)mpr * (lv->height / M.mt.macro_h) * M.mt.mt_bytes;
    uint32_t* ax = scratch;            // offset part
    uint32_t* tx_ = scratch + w;       // tile split slice part
    uint32_t* px = scratch + 2 * w;    // pipe part
    uint32_t* bxp = scratch + 3 * w;   // bank part
    uint32_t shs = M.spt > 1 ? bitw(M.split) - 1 : 31;
    for (uint32_t x = 0; x < w; x++) {
        uint32_t e = M.ix[x & 7] * bpe;
        uint32_t ts = M.spt > 1 ? e >> shs : 0;
        if (M.spt > 1) e &= M.split - 1;
        ax[x] = (x / M.mt.macro_w) * M.mt.mt_bytes + e;
        tx_[x] = ts;
        px[x] = gcn_tile14_pipe(x / 8, 0);
        bxp[x] = gcn_tile14_bank(x / 8, 0, 0, &M.mt);
    }
    uint32_t slice_rot = (M.mt.num_banks / 2 - 1) * slice;
    uint32_t bshift = 11 + M.mt.bank_bits;
    for (uint32_t y = 0; y < h; y++) {
        uint32_t e = M.iy[y & 7] * bpe;
        uint32_t ts_y = M.spt > 1 ? e >> shs : 0;
        if (M.spt > 1) e &= M.split - 1;
        uint64_t ay = (uint64_t)(y / M.mt.macro_h) * mpr * M.mt.mt_bytes + e + ((y / 8) % M.mt.bank_h) * M.micro_bytes;
        uint32_t py = gcn_tile14_pipe(0, y / 8);
        uint32_t bank_y = gcn_tile14_bank(0, y / 8, 0, &M.mt);
        uint8_t* d = dst + (uint64_t)y * w * bpe;
        for (uint32_t x = 0; x < w; x++, d += bpe) {
            uint32_t tss = tx_[x] + ts_y;
            uint64_t total = slice_bytes * (tss + (uint64_t)M.spt * slice) + ay + ax[x];
            uint32_t bank = ((bxp[x] ^ bank_y) ^ (bank_swizzle + slice_rot)) ^ ((M.mt.num_banks / 2 + 1) * tss);
            bank &= M.mt.num_banks - 1;
            uint64_t o = (total & 255) | (uint64_t)(px[x] ^ py) << 8 | (uint64_t)bank << 11 | (total >> 8) << bshift;
            if (o + bpe <= src_len) cp(d, src + o, bpe);
        }
    }
}
