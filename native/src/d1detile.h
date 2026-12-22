// SPDX-License-Identifier: GPL-2.0-or-later
// Synchronous thin texture uploads. The renderer serializes callers under D.m.
#pragma once
#include "gcn_tile.h"

typedef struct {
    uint8_t* dst;
    const uint8_t *src, *morton;
    uint32_t w, pe, bpe, tile, slice;
    int snapshot;  // immutable renderer-owned storage through the synchronous join
} D1TileSlice;

static void d1_detile_rows(const D1TileSlice* s, uint32_t first, uint32_t end) {
    if (s->tile == 14) {
        gcn_untile_2d_thin_rows(s->dst, s->src, s->w, first, end, s->pe, s->bpe, s->slice, s->morton);
        return;
    }
    gcn_untile_thin_rows(s->dst, s->src, s->w, first, end, s->pe, s->bpe, s->slice, s->morton, NULL);
}

#ifdef __linux__
#include <pthread.h>
#include <stdlib.h>
#include <unistd.h>

// One live slice, no queue. Like the pipeline workers, these sleep between
// uploads and live for the process lifetime. Only the caller reads guest memory.
// Helpers read a completed DMA snapshot or a private copy of whole tile rows.
typedef struct {
    pthread_mutex_t lock;
    pthread_cond_t ready, done;
    D1TileSlice job;
    uint32_t next, end, chunk, active;
    int started, workers;
    uint8_t* scratch;
    size_t capacity;
} D1DetilePool;

#define D1_DETILE_POOL_INIT { .lock = PTHREAD_MUTEX_INITIALIZER, .ready = PTHREAD_COND_INITIALIZER, \
                              .done = PTHREAD_COND_INITIALIZER }

// Enter and return locked. Claim disjoint strips so a late wakeup doesn't
// stall the caller, which can finish any unclaimed work itself.
static uint32_t d1_detile_claim(D1DetilePool* p) {
    uint32_t rows = 0;
    while (p->next < p->end) {
        uint32_t first = p->next, end = first + p->chunk;
        if (end > p->end) end = p->end;
        p->next = end;
        pthread_mutex_unlock(&p->lock);
        d1_detile_rows(&p->job, first, end);
        rows += end - first;
        pthread_mutex_lock(&p->lock);
    }
    return rows;
}

static void* d1_detile_worker(void* arg) {
    D1DetilePool* p = arg;
    pthread_mutex_lock(&p->lock);
    for (;;) {
        while (p->next == p->end) pthread_cond_wait(&p->ready, &p->lock);
        p->active++;
        d1_detile_claim(p);
        if (!--p->active) pthread_cond_signal(&p->done);
    }
    return NULL;
}

static void d1_detile_start(D1DetilePool* p) {
    p->started = 1;
    long cpus = sysconf(_SC_NPROCESSORS_ONLN);
    int count = cpus >= 8 ? 2 : cpus >= 4 ? 1 : 0;
    const char* env = getenv("D1_TEX_WORKERS");
    if (env && env[0] >= '0' && env[0] <= '2' && !env[1]) count = env[0] - '0';
    for (int i = 0; i < count; i++) {
        pthread_t th;
        if (pthread_create(&th, NULL, d1_detile_worker, p)) break;
        pthread_setname_np(th, "d1 detile");
        pthread_detach(th);
        p->workers++;
    }
}

// Enter locked. The caller helps until all strips are claimed and joins
// before the source snapshot or the mapped staging region can be reused.
static uint64_t d1_detile_join(D1DetilePool* p, uint64_t row) {
    uint32_t helpers = p->end - d1_detile_claim(p);
    while (p->active) pthread_cond_wait(&p->done, &p->lock);
    p->job = (D1TileSlice){0};
    pthread_mutex_unlock(&p->lock);
    return helpers * row;
}

// Return bytes actually written by helpers. A zero result still means the
// entire slice is ready, including when allocation or thread creation failed.
static inline uint64_t d1_detile_slice(D1DetilePool* p, const D1TileSlice* s, uint32_t h) {
    uint64_t row = (uint64_t)s->w * s->bpe;
    if (row * h < (512u << 10)) goto serial;
    // A pending DMA upload already went through dma_read_locked. Share
    // that private buffer directly, even for streaming stores. There is
    // no scratch copy or macro-row alignment constraint in this case.
    uint32_t chunk = (((64u << 10) - 1) / row + 8) & ~7u;
    if (s->snapshot) {
        if (h <= chunk) goto serial;
        if (!p->started) d1_detile_start(p);
        if (!p->workers) goto serial;
        pthread_mutex_lock(&p->lock);
        p->job = *s;
        p->next = 0;
        p->end = h;
        p->chunk = chunk;
        pthread_cond_broadcast(&p->ready);
        return d1_detile_join(p, row);
    }
    if (s->pe > s->w + s->w / 4) goto serial;
    // A complete streaming store per tile row is bandwidth-bound. Copying
    // the source into worker scratch costs more than doing the pass directly.
    if (s->bpe >= 8 && gcn_thin_streamable(s->dst, s->w, h, s->bpe)) goto serial;
    uint32_t align = 8;
    if (s->tile == 14) {
        GcnMacroTile mt;
        if (!gcn_tile14_params(s->bpe, &mt)) goto serial;
        align = mt.macro_h;
    }
    if (h < 2 * align) goto serial;
    if (!p->started) d1_detile_start(p);
    if (!p->workers) goto serial;
    uint32_t prefix = (h * p->workers / (p->workers + 1)) & ~(align - 1);
    size_t bytes = (size_t)prefix * s->pe * s->bpe;
    if (bytes > (32u << 20)) goto serial;
    if (bytes > p->capacity) {
        uint8_t* buf = realloc(p->scratch, bytes);
        if (!buf) goto serial;
        p->scratch = buf;
        p->capacity = bytes;
    }
    // On large slices publish the first half early. The rest of the snapshot
    // is disjoint even for rotated banks since the split is a whole macro row.
    uint32_t split = bytes >= (512u << 10) ? (prefix / 2) & ~(align - 1) : prefix;
    if (!split) split = prefix;
    size_t initial = (size_t)split * s->pe * s->bpe;
    memcpy(p->scratch, s->src, initial);
    pthread_mutex_lock(&p->lock);
    p->job = *s;
    p->job.src = p->scratch;
    p->next = 0;
    p->end = split;
    // Aim for 64 KiB per claim, rounded up to whole micro-tile rows.
    p->chunk = chunk;
    pthread_cond_broadcast(&p->ready);
    pthread_mutex_unlock(&p->lock);
    if (split < prefix) {
        memcpy(p->scratch + initial, s->src + initial, bytes - initial);
        pthread_mutex_lock(&p->lock);
        p->end = prefix;
        pthread_cond_broadcast(&p->ready);
        pthread_mutex_unlock(&p->lock);
    }

    d1_detile_rows(s, prefix, h);
    pthread_mutex_lock(&p->lock);
    return d1_detile_join(p, row);
serial:
    d1_detile_rows(s, 0, h);
    return 0;
}
#endif
