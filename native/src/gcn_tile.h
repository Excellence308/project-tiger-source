// SPDX-License-Identifier: GPL-2.0-or-later
// PS4 Liverpool (AMD GCN Sea Islands) GB_TILE_MODE14 (Thin2DThin / ARRAY_2D_TILED_THIN1)
// surface layout and CPU untiling.
//
// Hardware constants for base PS4 (8 pipes, PipeConfig::P8_32x32_16x16, 256-byte pipe
// interleave, thin 8x8 micro-tile order, 1x sample count):
//   bpe=1  (8 bpp):   mtm=0 (1x4, 16 banks, aspect 4) -> macro tile 256x128, 256 B/pipe/bank
//   bpe=2  (16 bpp):  mtm=1 (1x2, 16 banks, aspect 2) -> macro tile 128x128, 256 B/pipe/bank
//   bpe=4  (32 bpp):  mtm=2 (1x1, 16 banks, aspect 2) -> macro tile 128x64,  256 B/pipe/bank
//   bpe=8  (64 bpp):  mtm=3 (1x1, 16 banks, aspect 2) -> macro tile 128x64,  512 B/pipe/bank
//   bpe=16 (128 bpp): mtm=4 (1x1,  8 banks, aspect 1) -> macro tile  64x64, 1024 B/pipe/bank
#pragma once
#include <stdint.h>
#include <string.h>

typedef struct {
    uint32_t bank_h;
    uint32_t bank_h_shift;
    uint32_t num_banks;
    uint32_t bank_bits;
    uint32_t macro_w;
    uint32_t macro_h;
    uint32_t macro_w_shift;
    uint32_t macro_h_shift;
    uint32_t mt_bytes;  // macro_tile_bytes = micro_tile_bytes * (macro_w/8) * (macro_h/8) / (8 * num_banks)
} GcnMacroTile;

static inline int gcn_tile14_params(uint32_t bpe, GcnMacroTile* mt) {
    switch (bpe) {
    case 1:
        *mt = (GcnMacroTile){4, 2, 16, 4, 256, 128, 8, 7, 256};
        return 1;
    case 2:
        *mt = (GcnMacroTile){2, 1, 16, 4, 128, 128, 7, 7, 256};
        return 1;
    case 4:
        *mt = (GcnMacroTile){1, 0, 16, 4, 128, 64, 7, 6, 256};
        return 1;
    case 8:
        *mt = (GcnMacroTile){1, 0, 16, 4, 128, 64, 7, 6, 512};
        return 1;
    case 16:
        *mt = (GcnMacroTile){1, 0, 8, 3, 64, 64, 6, 6, 1024};
        return 1;
    default:
        return 0;
    }
}

// Level 0 is always 2D macro-tiled; mip levels >= 1 stay macro-tiled while their element
// dimensions remain at least one full macro-tile, then fall back to 1D micro-tiling (mode 13).
static inline int gcn_tile14_is_macro_mip(uint32_t mip, uint32_t ew, uint32_t eh, const GcnMacroTile* mt) {
    return mip == 0 || (ew >= mt->macro_w && eh >= mt->macro_h);
}

static inline void gcn_tile14_slice_align(uint32_t ew, uint32_t eh, uint32_t bpe, int is_macro,
                                          const GcnMacroTile* mt, uint32_t* pe_out, uint32_t* he_out) {
    if (is_macro) {
        *pe_out = (ew + mt->macro_w - 1u) & ~(mt->macro_w - 1u);
        *he_out = (eh + mt->macro_h - 1u) & ~(mt->macro_h - 1u);
        return;
    }
    uint32_t pe = (ew + 7u) & ~7u;
    uint32_t he = (eh + 7u) & ~7u;
    while ((((uint64_t)pe * he * bpe) & 255u) != 0) pe += 8u;
    *pe_out = pe;
    *he_out = he;
}

// Pipe index for Liverpool PipeConfig::P8_32x32_16x16 (ARRAY_2D_TILED_THIN1: pipe_swizzle = 0).
static inline uint32_t gcn_tile14_pipe(uint32_t tx, uint32_t ty) {
    uint32_t p0 = (tx ^ ty ^ (tx >> 1)) & 1u;
    uint32_t p1 = ((tx >> 1) ^ (ty >> 1)) & 1u;
    uint32_t p2 = ((tx >> 2) ^ (ty >> 2)) & 1u;
    return p0 | (p1 << 1) | (p2 << 2);
}

// Bank index for ARRAY_2D_TILED_THIN1 (bank_width = 1, 8 pipes, slice bank rotation).
static inline uint32_t gcn_tile14_bank(uint32_t tx, uint32_t ty, uint32_t slice, const GcnMacroTile* mt) {
    uint32_t btx = tx >> 3;
    uint32_t bty = ty >> mt->bank_h_shift;
    uint32_t bank;
    if (mt->num_banks == 16u) {
        uint32_t b0 = (btx ^ (bty >> 3)) & 1u;
        uint32_t b1 = ((btx >> 1) ^ (bty >> 2) ^ (bty >> 3)) & 1u;
        uint32_t b2 = ((btx >> 2) ^ (bty >> 1)) & 1u;
        uint32_t b3 = ((btx >> 3) ^ bty) & 1u;
        bank = (b0 | (b1 << 1) | (b2 << 2) | (b3 << 3)) ^ (7u * slice);
        return bank & 15u;
    }
    uint32_t b0 = (btx ^ (bty >> 2)) & 1u;
    uint32_t b1 = ((btx >> 1) ^ (bty >> 1) ^ (bty >> 2)) & 1u;
    uint32_t b2 = ((btx >> 2) ^ bty) & 1u;
    bank = (b0 | (b1 << 1) | (b2 << 2)) ^ (3u * slice);
    return bank & 7u;
}

// Byte offset of element (x, y) inside a single slice of a mode-14 macro-tiled surface.
static inline uint64_t gcn_tile14_addr_in_slice(uint32_t x, uint32_t y, uint32_t slice, uint32_t pe,
                                                uint32_t bpe, const GcnMacroTile* mt, const uint8_t morton[64]) {
    uint32_t tx = x >> 3;
    uint32_t ty = y >> 3;
    uint32_t mt_per_row = pe >> mt->macro_w_shift;
    uint32_t mtx = x >> mt->macro_w_shift;
    uint32_t mty = y >> mt->macro_h_shift;
    uint64_t mt_off = ((uint64_t)mty * mt_per_row + mtx) * mt->mt_bytes;
    uint32_t tile_off = (ty & (mt->bank_h - 1u)) * (64u * bpe);
    uint32_t elem_off = (uint32_t)morton[(y & 7u) * 8u + (x & 7u)] * bpe;
    uint64_t total_off = mt_off + tile_off + elem_off;
    uint32_t pipe = gcn_tile14_pipe(tx, ty);
    uint32_t bank = gcn_tile14_bank(tx, ty, slice, mt);
    return (total_off & 255u) | ((uint64_t)pipe << 8) | ((uint64_t)bank << 11) |
           ((total_off >> 8) << (11u + mt->bank_bits));
}

// Untile one slice of a mode-14 (2D_THIN1) surface into tightly packed linear rows (w x h elements).
// src points to the start of `slice` (i.e. level_base + slice * slice_bytes); `slice` is still
// needed because 2D_THIN1 rotates the memory bank across array/cube/volume slices.
static inline void gcn_untile_2d_thin(uint8_t* dst, const uint8_t* src, uint32_t w, uint32_t h,
                                      uint32_t pe, uint32_t bpe, uint32_t slice, const uint8_t morton[64]) {
    GcnMacroTile mt;
    if (!gcn_tile14_params(bpe, &mt)) return;
    uint32_t mt_per_row = pe >> mt.macro_w_shift;
    uint32_t shift = 11u + mt.bank_bits;
    uint32_t mt_chunks = mt.mt_bytes >> 8;  // 1 (bpe<=4), 2 (bpe=8), 4 (bpe=16)

    for (uint32_t y = 0; y < h; y++) {
        uint32_t ty = y >> 3;
        uint32_t mty = y >> mt.macro_h_shift;
        uint64_t mty_row = (uint64_t)mty * mt_per_row;
        uint32_t tile_off = (ty & (mt.bank_h - 1u)) * (64u * bpe);
        const uint8_t* mrow = morton + (y & 7u) * 8u;
        uint8_t* d = dst + (uint64_t)y * w * bpe;

        for (uint32_t x = 0; x < w; x += 8u) {
            uint32_t n = w - x;
            if (n > 8u) n = 8u;
            uint32_t tx = x >> 3;
            uint32_t mtx = x >> mt.macro_w_shift;
            uint64_t mt_chunk_off = (mty_row + mtx) * mt_chunks;
            uint32_t pipe = gcn_tile14_pipe(tx, ty);
            uint32_t bank = gcn_tile14_bank(tx, ty, slice, &mt);
            uint64_t tile_base = (mt_chunk_off << shift) | ((uint64_t)bank << 11) |
                                 ((uint64_t)pipe << 8) | tile_off;

            switch (bpe) {
            case 1:
                for (uint32_t k = 0; k < n; k++) d[k] = src[tile_base + mrow[k]];
                d += n;
                break;
            case 2:
                for (uint32_t k = 0; k < n; k++) {
                    memcpy(d, src + tile_base + ((uint64_t)mrow[k] << 1), 2);
                    d += 2;
                }
                break;
            case 4:
                for (uint32_t k = 0; k < n; k++) {
                    memcpy(d, src + tile_base + ((uint64_t)mrow[k] << 2), 4);
                    d += 4;
                }
                break;
            case 8: {
                // For bpe=8, bit 5 of Morton index (= y2) is constant across a scanline of a micro-tile.
                uint64_t row_base = tile_base + ((uint64_t)(mrow[0] >> 5) << shift);
                for (uint32_t k = 0; k < n; k++) {
                    memcpy(d, src + row_base + ((uint64_t)(mrow[k] & 31u) << 3), 8);
                    d += 8;
                }
                break;
            }
            case 16:
                for (uint32_t k = 0; k < n; k++) {
                    uint32_t eo = (uint32_t)mrow[k] << 4;
                    memcpy(d, src + tile_base + (eo & 255u) + ((uint64_t)(eo >> 8) << shift), 16);
                    d += 16;
                }
                break;
            }
        }
    }
}
