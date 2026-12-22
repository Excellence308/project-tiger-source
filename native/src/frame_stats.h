// SPDX-License-Identifier: GPL-2.0-or-later
// Successful Vulkan present intervals. Keep just the longest 1% of a full window.
#pragma once
#include <stdint.h>

// Carried by value in the flip queue. Recording can run ahead of presentation.
typedef struct {
    uint64_t command_ns, translate_us, upload_ns, upload_bytes;
    uint64_t invalidations, promotions, draws;
    uint64_t pipeline_wait_ns, spill_bytes, deferred;
    uint64_t thread_cpu_ns;
} FrameWork;

typedef struct {
    FrameWork work;
    uint64_t fence, acquire, lock, submit, present;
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
