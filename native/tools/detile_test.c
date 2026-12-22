// SPDX-License-Identifier: GPL-2.0-or-later
// cc -O2 -pthread tools/detile_test.c -o detile_test && ./detile_test [--bench]
#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <time.h>
#include "../src/d1detile.h"

static D1DetilePool pool = D1_DETILE_POOL_INIT;
static uint8_t morton[64];
static uint64_t snapshot_helped;

static void fill(uint8_t* p, size_t n) {
    uint32_t v = 11;
    for (size_t i = 0; i < n; i++) {
        v = v * 1664525u + 1013904223u;
        p[i] = v >> 24;
    }
}

static uint64_t check(uint32_t tile, uint32_t bpe, uint32_t w, uint32_t h, uint32_t pitch, int serial) {
    uint32_t pe = (pitch + 7) & ~7u, he = (h + 7) & ~7u;
    GcnMacroTile mt;
    assert(gcn_tile14_params(bpe, &mt));
    if (tile == 14) gcn_tile14_slice_align(pitch, h, bpe, 1, &mt, &pe, &he);
    size_t n = (size_t)w * h * bpe, bytes = (size_t)pe * he * bpe;
    size_t guarded = (n + 128 + 63) & ~(size_t)63;
    uint8_t *src = malloc(bytes), *dst = aligned_alloc(64, guarded), *ref = malloc(guarded);
    assert(src && dst && ref);
    fill(src, bytes);
    uint64_t helped = 0;
    for (uint32_t slice = 0; slice < 6; slice++) {
        size_t prefix = slice & 1 ? 16 : 64;
        memset(dst, 0xa5, guarded);
        memset(ref, 0xa5, guarded);
        src[slice % bytes] ^= 0xff;
        for (uint32_t y = 0; y < h; y++)
            for (uint32_t x = 0; x < w; x++) {
                uint64_t off = tile == 14 ? gcn_tile14_addr_in_slice(x, y, slice, pe, bpe, &mt, morton)
                    : (((y / 8) * (pe / 8) + x / 8) * 64 + morton[(y % 8) * 8 + x % 8]) * bpe;
                assert(off + bpe <= bytes);
                memcpy(ref + prefix + (y * w + x) * bpe, src + off, bpe);
            }
        D1TileSlice s = {dst + prefix, src, morton, w, pe, bpe, tile, slice, 0};
        uint64_t worker_bytes = d1_detile_slice(&pool, &s, h);
        assert(worker_bytes <= n && (!serial || !worker_bytes));
        helped += worker_bytes;
        assert(!memcmp(dst, ref, guarded));
        if (!serial) {
            memset(dst, 0xa5, guarded);
            s.snapshot = 1;
            size_t capacity = pool.capacity;
            uint64_t copied = d1_detile_slice(&pool, &s, h);
            snapshot_helped += copied;
            assert(copied <= n && pool.capacity == capacity && !pool.job.src);
            assert(!memcmp(dst, ref, guarded));
        }
        if (h > 9 && slice == 0) {
            memset(dst, 0xa5, guarded);
            d1_detile_rows(&s, 3, h - 2);
            memset(ref + prefix, 0xa5, 3 * w * bpe);
            memset(ref + prefix + (h - 2) * w * bpe, 0xa5, 2 * w * bpe);
            assert(!memcmp(dst, ref, guarded));
        }
    }
    free(src);
    free(dst);
    free(ref);
    return helped;
}

static uint64_t now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static int cmp(const void* a, const void* b) {
    uint64_t x = *(const uint64_t*)a, y = *(const uint64_t*)b;
    return (x > y) - (x < y);
}

// Rotate through 32 MiB in each direction. Alternate order between samples.
static void bench(uint32_t tile, uint32_t bpe, uint32_t w, uint32_t h, int snapshot) {
    enum { N = 200, SIZE = 32 << 20 };
    size_t n = (size_t)w * h * bpe;
    uint8_t *src = aligned_alloc(64, SIZE), *dst = aligned_alloc(64, SIZE);
    assert(src && dst);
    fill(src, SIZE);
    memset(dst, 0, SIZE);
    uint64_t times[2][N], helped = 0;
    for (int i = 0; i < N; i++) {
        for (int j = 0; j < 2; j++) {
            int parallel = (i + j) & 1;
            size_t off = (2 * i + j) % (SIZE / n) * n;
            D1TileSlice s = {dst + off, src + off, morton, w, w, bpe, tile, i % 6, snapshot};
            uint64_t t = now();
            if (parallel) helped += d1_detile_slice(&pool, &s, h);
            else d1_detile_rows(&s, 0, h);
            times[parallel][i] = now() - t;
        }
    }
    for (int k = 0; k < 2; k++) qsort(times[k], N, sizeof(uint64_t), cmp);
    printf("tile %u %ux%u x%u (%zu KiB)  serial / pool us  p50 %.1f / %.1f  p99 %.1f / %.1f  helpers %.0f%%\n",
           tile, w, h, bpe, n >> 10, times[0][N/2] / 1e3, times[1][N/2] / 1e3,
           times[0][N*99/100-1] / 1e3, times[1][N*99/100-1] / 1e3, 100.0 * helped / (N * n));
    free(src);
    free(dst);
}

// One staging ring's worth of aligned slices. Alternate thin modes and
// mix large mip levels with many small uploads. Exclude first-touch costs.
static void bench_burst(int snapshot) {
    enum { N = 40, SIZE = 192 << 20 };
    uint8_t *src = aligned_alloc(64, SIZE), *dst = aligned_alloc(64, SIZE);
    assert(src && dst);
    fill(src, SIZE);
    memset(dst, 0, SIZE);
    uint64_t times[N];
    for (int pass = -2; pass < N; pass++) {
        size_t off = 0;
        uint64_t t = now();
        for (uint32_t i = 0; i < 16; i++) {
            uint32_t tile = 13 + (i & 1);
            for (uint32_t bpe = 4; bpe <= 16; bpe *= 2)
                for (uint32_t w = 512; w >= 128; w /= 2) {
                    D1TileSlice s = {dst + off, src + off, morton, w, w, bpe, tile, i % 6, snapshot};
                    d1_detile_slice(&pool, &s, w);
                    off += (size_t)w * w * bpe;
                }
            // Complete each 12 MiB group with one 2 MiB and thirteen 64 KiB slices.
            for (int j = 0; j < 14; j++) {
                uint32_t w = j ? 128 : 512, bpe = j ? 4 : 8;
                D1TileSlice s = {dst + off, src + off, morton, w, w, bpe, tile, i % 6, snapshot};
                d1_detile_slice(&pool, &s, w);
                off += (size_t)w * w * bpe;
            }
        }
        assert(off == SIZE);
        if (pass >= 0) times[pass] = now() - t;
    }
    qsort(times, N, sizeof(uint64_t), cmp);
    uint64_t sum = 0;
    for (size_t i = 0; i < SIZE; i++) sum = sum * 31 + dst[i];
    printf("mixed 192 MiB CPU detile ms  p50 %.2f  p95 %.2f  checksum %016llx\n",
           (times[N/2-1] + times[N/2]) / 2e6, times[N*95/100-1] / 1e6, (unsigned long long)sum);
    free(src);
    free(dst);
}

int main(int argc, char** argv) {
    for (int i = 0; i < 64; i++) {
        int x = i % 8, y = i / 8;
        morton[i] = (x & 1) | (y & 1) << 1 | (x & 2) << 1 | (y & 2) << 2 | (x & 4) << 2 | (y & 4) << 3;
    }
    check(13, 8, 5, 3, 8, 1);
    check(13, 4, 256, 256, 256, 1);
    check(14, 16, 512, 64, 512, 1);
    check(13, 4, 512, 512, 1024, 1);
    // Straddle a pipe group, including a one-element tail and a complete
    // streaming row with a partial group. Padded source pitch spans several
    // macro-tiles. Compare against the independent per-element addresses.
    for (uint32_t bpe = 1; bpe <= 16; bpe *= 2) {
        check(14, bpe, 65, 137, 513, 1);
        check(14, bpe, 144, 136, 513, 1);
    }
    assert(!pool.started);
    uint64_t helped = 0;
    for (uint32_t tile = 13; tile <= 14; tile++)
        for (uint32_t bpe = 1; bpe <= 16; bpe *= 2) {
            helped += check(tile, bpe, 256, 256, 256, 0);
            helped += check(tile, bpe, 1019, bpe == 1 ? 777 : 391, 1024, 0);
        }
    assert(pool.started && (!pool.workers || (helped && snapshot_helped)));
    printf("PASS thin tiles, partial rows, pitch, bank rotation, reuse, guards (%d workers)\n", pool.workers);
    if (argc == 2 && !strcmp(argv[1], "--bench")) {
        for (int snapshot = 0; snapshot < 2; snapshot++) {
            puts(snapshot ? "existing DMA snapshot" : "guest source");
            for (uint32_t tile = 13; tile <= 14; tile++) {
                bench(tile, 4, 128, tile == 13 ? 32 : 64, snapshot);
                bench(tile, 4, 256, 256, snapshot);
                bench(tile, 8, 256, 256, snapshot);
                bench(tile, 16, 256, 256, snapshot);
                bench(tile, 16, 512, 512, snapshot);
                bench(tile, 4, 1024, 1024, snapshot);
            }
            bench_burst(snapshot);
        }
    }
}
