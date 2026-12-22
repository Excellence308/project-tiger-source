// SPDX-License-Identifier: GPL-2.0-or-later
// Checks src/gcn_tile.c: every tile mode's address is a one-to-one map over the padded level, the
// fast untiler agrees with the plain address functions, and those agree with shadPS4's.
//   make build/gcn_tile_test && ./build/gcn_tile_test
#include "gcn_tile.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
// FNV-1a style fingerprints of every element's byte offset (512x384, slices 0-2, one per bytes per
// element 1 2 4 8 16), computed with shadPS4's own code: host_shaders/tiling.comp built for the CPU,
// set up by amdgpu/tiling.cpp. The checks below only compare gcn_tile.c with itself; a wrong
// formula or macro tile mode table shows up here.
static const struct { uint32_t tile, h[5]; } SHADPS4[] = {
    {0, {0xa595fdc5, 0x5a125dc5, 0xe52bddc5, 0x2b309dc5, 0x54911dc5}},
    {1, {0xa595fdc5, 0x9c847dc5, 0x46755dc5, 0x1fb01dc5, 0xfe8c9dc5}},
    {2, {0xa595fdc5, 0x9c847dc5, 0x166a1dc5, 0x4a5c5dc5, 0xac079dc5}},
    {3, {0xa595fdc5, 0x9c847dc5, 0x166a1dc5, 0xe6f91dc5, 0xaf949dc5}},
    {4, {0xa595fdc5, 0x9c847dc5, 0x166a1dc5, 0xe6f91dc5, 0x22549dc5}},
    {5, {0x70b71dc5, 0x2ed49dc5, 0x92689dc5, 0xc68a9dc5, 0xffe69dc5}},
    {9, {0x38ac5dc5, 0xd6af9dc5, 0x4dec9dc5, 0x4c4a9dc5, 0xffe69dc5}},
    {10, {0x61a2adc5, 0xe173bdc5, 0x82a61dc5, 0x160c1dc5, 0x22549dc5}},
};
static int check_known(void) {
    int bad = 0;
    for (size_t t = 0; t < sizeof SHADPS4 / sizeof *SHADPS4; t++) for (int b = 0; b < 5; b++) {
        uint32_t tile = SHADPS4[t].tile, bpe = 1u << b, h = 2166136261u;
        GcnLevel L;
        if (gcn_tile_level(tile, bpe, 512, 384, 0, &L)) return 1;
        for (uint32_t s = 0; s < 3; s++) for (uint32_t y = 0; y < L.height; y++) for (uint32_t x = 0; x < L.pitch; x++) {
            uint64_t a = L.micro ? s * L.bytes + gcn_tile_addr_micro(tile, bpe, x, y, L.pitch) : gcn_tile_addr_macro(tile, bpe, x, y, s, L.pitch, L.height, 0);
            h = (h ^ (uint32_t)a) * 16777619u;
        }
        if (h != SHADPS4[t].h[b]) { bad++; printf("tile %u bpe %u: addresses differ from shadPS4's\n", tile, bpe); }
    }
    return bad;
}
// an untile given less memory than the level needs must not read past it
static int check_short(void) {
    int bad = 0;
    uint32_t tiles[] = {5, 9, 0, 10};
    for (int t = 0; t < 4; t++) {
        GcnLevel L;
        if (gcn_tile_level(tiles[t], 4, 256, 256, 0, &L)) return 1;
        uint8_t *src = malloc(L.bytes), *dst = calloc(256 * 256, 4);
        uint32_t* scr = malloc(16 * 256 + 64);
        memset(src, 1, L.bytes / 2);
        memset(src + L.bytes / 2, 2, L.bytes - L.bytes / 2);
        gcn_untile(dst, src, L.bytes / 2, 256, 256, &L, tiles[t], 4, 0, 0, scr);
        for (int i = 0; i < 256 * 256 * 4; i++) if (dst[i] == 2) { bad++; printf("tile %u read past its memory\n", tiles[t]); break; }
        free(src); free(dst); free(scr);
    }
    return bad;
}
int main(void) {
    int known = check_known(), shrt = check_short();
    printf("known addresses: %d wrong; short memory: %d wrong\n", known, shrt);
    uint32_t tiles[] = {0,1,2,3,4,5,9,10}, bpes[] = {1,2,4,8,16};
    int bad = 0;
    for (size_t ti = 0; ti < sizeof tiles / sizeof *tiles; ti++) for (int bi = 0; bi < 5; bi++) {
        uint32_t tile = tiles[ti], bpe = bpes[bi];
        uint32_t sizes[][2] = {{256,256},{512,128},{300,200},{64,64},{40,24},{128,512}};
        for (int si = 0; si < 6; si++) for (uint32_t lvl = 0; lvl < 3; lvl++) {
            uint32_t w = sizes[si][0] >> lvl, h = sizes[si][1] >> lvl;
            GcnLevel L; if (gcn_tile_level(tile, bpe, w, h, lvl, &L)) { printf("lvl fail\n"); return 1; }
            for (uint32_t slice = 0; slice < 3; slice++) {
                // bijectivity of the address over the padded level
                uint64_t n = L.bytes / bpe; uint8_t* seen = calloc(n, 1);
                for (uint32_t y = 0; y < L.height; y++) for (uint32_t x = 0; x < L.pitch; x++) {
                    uint64_t a = L.micro ? gcn_tile_addr_micro(tile, bpe, x, y, L.pitch)
                                    : gcn_tile_addr_macro(tile, bpe, x, y, slice, L.pitch, L.height, slice) - (uint64_t)slice * L.bytes;
                    if (a % bpe || a / bpe >= n || seen[a / bpe]++) { if (bad++ < 10) printf("tile %u bpe %u %ux%u l%u s%u: (%u,%u) -> %llu bad\n", tile, bpe, w, h, lvl, slice, x, y, (unsigned long long)a); }
                }
                free(seen);
                // fast path vs reference
                uint64_t len = L.bytes * 3;
                uint8_t* src = malloc(len);
                for (uint64_t i = 0; i < len; i++) src[i] = (uint8_t)((i * 2654435761u) >> 24);
                uint8_t* dst = malloc((uint64_t)w * h * bpe); uint32_t* scr = malloc(16 * w + 64);
                const uint8_t* base = L.micro ? src + slice * L.bytes : src;
                gcn_untile(dst, base, L.micro ? L.bytes : len, w, h, &L, tile, bpe, slice, slice, scr);
                for (uint32_t y = 0; y < h; y++) for (uint32_t x = 0; x < w; x++) {
                    uint64_t a = L.micro ? slice * L.bytes + gcn_tile_addr_micro(tile, bpe, x, y, L.pitch) : gcn_tile_addr_macro(tile, bpe, x, y, slice, L.pitch, L.height, slice);
                    if (memcmp(dst + ((uint64_t)y * w + x) * bpe, src + a, bpe)) { if (bad++ < 20) printf("fast mismatch tile %u bpe %u (%u,%u) s%u\n", tile, bpe, x, y, slice); }
                }
                free(src); free(dst); free(scr);
            }
        }
    }
    printf("bad=%d\n", bad);
    return bad || known || shrt;
}
