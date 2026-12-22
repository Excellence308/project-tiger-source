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
#ifdef __SSE2__
#include <emmintrin.h>
#endif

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

// Only stream complete cache lines. Starting even 16 bytes into a line
// leaves partially filled write-combining buffers for eight separate rows.
static inline int gcn_thin_streamable(const uint8_t* dst, uint32_t w, uint32_t h, uint32_t bpe) {
#ifdef __SSE2__
    return (bpe == 4 || bpe == 8 || bpe == 16) && !((uintptr_t)dst & 63) &&
           !((w | h) & 7) && !(w * bpe & 63) && (uint64_t)w * h * bpe >= (64u << 10);
#else
    (void)dst; (void)w; (void)h; (void)bpe;
    return 0;
#endif
}

// The two adjacent pairs forming one row of a 4x4 Morton quadrant are
// four elements apart, even at 16 bytes/element (one quadrant per 256 B).
static inline void gcn_untile_four(uint8_t* dst, const uint8_t* src, uint32_t bpe, int stream) {
#ifdef __SSE2__
    if (stream) {
        __m128i* out = (__m128i*)dst;
        if (bpe == 4) {
            __m128i lo = _mm_loadl_epi64((const __m128i*)src);
            __m128i hi = _mm_loadl_epi64((const __m128i*)(src + 16));
            _mm_stream_si128(out, _mm_unpacklo_epi64(lo, hi));
        } else {
            for (uint32_t i = 0; i < 2 * bpe; i += 16) {
                _mm_stream_si128(out + i / 16, _mm_loadu_si128((const __m128i*)(src + i)));
                _mm_stream_si128(out + (2 * bpe + i) / 16, _mm_loadu_si128((const __m128i*)(src + 4 * bpe + i)));
            }
        }
        return;
    }
#else
    (void)stream;
#endif
    for (uint32_t pair = 0; pair < 2; pair++)
        memcpy(dst + pair * 2 * bpe, src + pair * 4 * bpe, 2 * bpe);
}

static inline void gcn_untile_8x8(uint8_t* dst, const uint8_t* src, uint32_t stride,
                                  uint32_t bpe, uint32_t right, uint32_t bottom, int stream) {
    // Fold the Morton offsets into constant displacements for each row.
#if defined(__GNUC__)
#pragma GCC unroll 8
#endif
    for (uint32_t y = 0; y < 8; y++) {
        const uint8_t* p = src + (y >= 4 ? bottom : 0) + ((y & 1) * 2 + (y & 2) * 4) * bpe;
        uint8_t* d = dst + y * stride;
        gcn_untile_four(d, p, bpe, stream);
        gcn_untile_four(d + 4 * bpe, p + right, bpe, stream);
    }
}

// Both thin modes use the same micro-tile. Mode 14 inserts pipe and
// bank bits above bit 7, so a quadrant starting at byte 256 or later is
// displaced by a whole interleave group. Mode 13 has no interleave.
static inline void gcn_untile_thin_rows(uint8_t* dst, const uint8_t* src, uint32_t w, uint32_t first,
                                        uint32_t end, uint32_t pe, uint32_t bpe, uint32_t slice,
                                        const uint8_t morton[64], const GcnMacroTile* mt) {
    uint32_t shift = mt ? 11u + mt->bank_bits : 8u;
    uint32_t right = bpe == 16 ? 1u << shift : 16 * bpe;
    uint32_t bottom = bpe >= 8 ? (bpe / 8) << shift : 32 * bpe;
    uint32_t stride = w * bpe;
    int stream = !(first & 7) && gcn_thin_streamable(dst, w, end - first, bpe);
    for (uint32_t y = first; y < end;) {
        uint32_t rows = 8 - (y & 7);
        if (rows > end - y) rows = end - y;
        uint64_t group = 0;
        for (uint32_t x = 0; x < w; x += 8) {
            const uint8_t* p;
            if (mt) {
                // Every macro width is a multiple of 64 elements. Eight
                // consecutive micro-tiles in that span share the bank (tx >> 3)
                // and interleave offset. Only the three pipe bits vary, by XOR.
                if (!(x & 63)) group = gcn_tile14_addr_in_slice(x, y & ~7u, slice, pe, bpe, mt, morton);
                p = src + (group ^ (gcn_tile14_pipe(x >> 3, 0) << 8));
            } else {
                p = src + ((uint64_t)(y & ~7u) * pe + x * 8) * bpe;
            }
            uint8_t* d = dst + (uint64_t)y * stride + x * bpe;
            if (stream) {
                switch (bpe) {
                case 4: gcn_untile_8x8(d, p, stride, 4, right, bottom, 1); continue;
                case 8: gcn_untile_8x8(d, p, stride, 8, right, bottom, 1); continue;
                case 16: gcn_untile_8x8(d, p, stride, 16, right, bottom, 1); continue;
                }
            }
            if (rows == 8 && w - x >= 8) {
                switch (bpe) {
                case 1: gcn_untile_8x8(d, p, stride, 1, right, bottom, 0); continue;
                case 2: gcn_untile_8x8(d, p, stride, 2, right, bottom, 0); continue;
                case 4: gcn_untile_8x8(d, p, stride, 4, right, bottom, 0); continue;
                case 8: gcn_untile_8x8(d, p, stride, 8, right, bottom, 0); continue;
                case 16: gcn_untile_8x8(d, p, stride, 16, right, bottom, 0); continue;
                }
            }
            // Clipped tile or partial strip. Never write a neighbour's rows.
            uint32_t cols = w - x < 8 ? w - x : 8;
            for (uint32_t j = 0; j < rows; j++) {
                const uint8_t* m = morton + ((y + j) & 7) * 8;
                for (uint32_t k = 0; k < cols; k++) {
                    uint32_t off = m[k] * bpe;
                    memcpy(d + j * stride + k * bpe, p + (off & 255u) + ((off >> 8) << shift), bpe);
                }
            }
        }
        y += rows;
    }
#ifdef __SSE2__
    // Publish non-temporal stores before a helper reports completion or
    // the renderer hands the mapped buffer to Vulkan.
    if (stream) _mm_sfence();
#endif
}

// src points to the start of the slice. Keep absolute row numbers and
// slice index for the pipe selection and array/cube/volume bank rotation.
static inline void gcn_untile_2d_thin_rows(uint8_t* dst, const uint8_t* src, uint32_t w, uint32_t first,
                                           uint32_t end, uint32_t pe, uint32_t bpe, uint32_t slice,
                                           const uint8_t morton[64]) {
    GcnMacroTile mt;
    if (gcn_tile14_params(bpe, &mt))
        gcn_untile_thin_rows(dst, src, w, first, end, pe, bpe, slice, morton, &mt);
}

static inline void gcn_untile_2d_thin(uint8_t* dst, const uint8_t* src, uint32_t w, uint32_t h,
                                      uint32_t pe, uint32_t bpe, uint32_t slice, const uint8_t morton[64]) {
    gcn_untile_2d_thin_rows(dst, src, w, 0, h, pe, bpe, slice, morton);
}

// Depth and display layouts, including split tiles.
typedef struct {
    uint32_t pitch, height;  // padded, in elements
    uint64_t bytes;          // one slice
    int micro;          // micro tiled (1D modes, and small levels of macro tiled surfaces)
} GcnLevel;

int gcn_tile_level(uint32_t tile, uint32_t bpe, uint32_t ew, uint32_t eh, uint32_t level, GcnLevel* out);
#ifdef GCN_TILE_REFERENCE
uint64_t gcn_tile_addr_macro(uint32_t tile, uint32_t bpe, uint32_t x, uint32_t y, uint32_t slice, uint32_t pitch, uint32_t height, uint32_t bank_swizzle);
uint64_t gcn_tile_addr_micro(uint32_t tile, uint32_t bpe, uint32_t x, uint32_t y, uint32_t pitch);
#endif
// scratch: 4 * w words
void gcn_untile(uint8_t* dst, const uint8_t* src, uint64_t src_len, uint32_t w, uint32_t h, const GcnLevel* lv, uint32_t tile, uint32_t bpe, uint32_t slice,
                uint32_t bank_swizzle, uint32_t* scratch);
