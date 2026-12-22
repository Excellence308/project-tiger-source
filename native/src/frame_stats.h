// SPDX-License-Identifier: GPL-2.0-or-later
// Successful Vulkan present intervals. Keep just the longest 1% of a full window.
#pragma once
#include <stdint.h>
#include <stdlib.h>

#include "input_timing.h"
#define D1_PRESENT_TIMING 1

// Carried by value in the flip queue. Recording can run ahead of presentation.
typedef struct {
    uint64_t command_ns, translate_us, upload_ns, upload_bytes;
    uint64_t invalidations, promotions, draws;
    uint64_t pipeline_wait_ns, spill_bytes, deferred;
    uint64_t thread_cpu_ns;
    InputTiming input;
} FrameWork;

typedef struct {
    FrameWork work;
    uint64_t fence, acquire, lock, submit, present;
    uint64_t draw_lock_ns;
} PresentSample;

#define FRAME_WINDOW_LIMIT 10000
typedef struct {
    uint64_t pipeline_wait_ns, translate_us, upload_ns;
    uint64_t thread_cpu_ns, draws, upload_bytes;
    unsigned waited;
} FrameCosts;

typedef struct {
    uint64_t elapsed, slow[FRAME_WINDOW_LIMIT / 100];
    FrameCosts costs[FRAME_WINDOW_LIMIT / 100];
    uint64_t thread_cpu_ns, draws, upload_bytes;
    unsigned n, over16, over33;
    PresentSample worst;
} FrameWindow;

static inline int frame_window_add(FrameWindow* w, uint64_t ns, const PresentSample* sample) {
    const FrameWork* f = &sample->work;
    w->thread_cpu_ns += f->thread_cpu_ns;
    w->draws += f->draws;
    w->upload_bytes += f->upload_bytes;
    if (!w->n || ns > w->slow[0]) w->worst = *sample;
    unsigned cap = FRAME_WINDOW_LIMIT / 100;
    unsigned i = w->n < cap ? w->n : cap - 1;
    if (w->n < cap || ns > w->slow[i]) {
        while (i && w->slow[i - 1] < ns) {
            w->slow[i] = w->slow[i - 1];
            w->costs[i] = w->costs[i - 1];
            i--;
        }
        w->slow[i] = ns;
        w->costs[i] = (FrameCosts){f->pipeline_wait_ns, f->translate_us, f->upload_ns,
                                    f->thread_cpu_ns, f->draws, f->upload_bytes, f->pipeline_wait_ns != 0};
    }
    w->n++;
    w->elapsed += ns;
    w->over16 += ns > 1000000000ull / 60;
    w->over33 += ns > 1000000000ull / 30;
    return w->elapsed >= 10000000000ull || w->n == FRAME_WINDOW_LIMIT;
}

static inline FrameCosts frame_costs(const FrameWindow* w, unsigned k) {
    FrameCosts total = {0};
    for (unsigned i = 0; i < k; i++) {
        total.pipeline_wait_ns += w->costs[i].pipeline_wait_ns;
        total.translate_us += w->costs[i].translate_us;
        total.upload_ns += w->costs[i].upload_ns;
        total.thread_cpu_ns += w->costs[i].thread_cpu_ns;
        total.draws += w->costs[i].draws;
        total.upload_bytes += w->costs[i].upload_bytes;
        total.waited += w->costs[i].waited;
    }
    return total;
}

// Match the HUD convention, reciprocal of the mean of the longest k intervals.
static inline double frame_low(const FrameWindow* w, unsigned k) {
    uint64_t total = 0;
    for (unsigned i = 0; i < k; i++) total += w->slow[i];
    return total ? 1e9 * k / total : 0;
}

// Present thread only. One newest contributing motion per served view, counted
// once even when a later extract sees the same pending or in-flight counts.
// The first successful present precedes the first interval in a pacing window.
typedef struct {
    uint64_t last_motion_ns;
    unsigned n;
    uint64_t to_view[FRAME_WINDOW_LIMIT + 1];
    uint64_t from_view[FRAME_WINDOW_LIMIT + 1];
    uint64_t total[FRAME_WINDOW_LIMIT + 1];
} InputWindow;

static inline void input_window_add(InputWindow* w, InputTiming t, uint64_t presented) {
    if (t.motion_ns <= w->last_motion_ns || t.view_ns < t.motion_ns || presented < t.view_ns ||
        w->n >= FRAME_WINDOW_LIMIT + 1) return;
    w->last_motion_ns = t.motion_ns;
    unsigned i = w->n++;
    w->to_view[i] = t.view_ns - t.motion_ns;
    w->from_view[i] = presented - t.view_ns;
    w->total[i] = presented - t.motion_ns;
}

static inline int input_compare_ns(const void* x, const void* y) {
    uint64_t a = *(const uint64_t*)x, b = *(const uint64_t*)y;
    return (a > b) - (a < b);
}

typedef struct { double median_ms, p95_ms; } InputPercentiles;

// Only sort at the ten-second report, outside the draw and Vulkan locks.
static inline InputPercentiles input_percentiles(uint64_t* ns, unsigned n) {
    if (!n) return (InputPercentiles){0};
    qsort(ns, n, sizeof *ns, input_compare_ns);
    return (InputPercentiles){(ns[(n - 1) / 2] * 0.5 + ns[n / 2] * 0.5) / 1e6,
                              ns[(95 * n - 1) / 100] / 1e6};
}
