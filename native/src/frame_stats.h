// SPDX-License-Identifier: GPL-2.0-or-later
// Successful Vulkan present intervals. Keep just the longest 1% of a full window.
#pragma once
#include <stdint.h>

#define FRAME_WINDOW_LIMIT 10000
typedef struct {
    uint64_t elapsed, slow[FRAME_WINDOW_LIMIT / 100];
    unsigned n, over16, over33;
} FrameWindow;

static inline int frame_window_add(FrameWindow* w, uint64_t ns) {
    unsigned cap = FRAME_WINDOW_LIMIT / 100;
    unsigned i = w->n < cap ? w->n : cap - 1;
    if (w->n < cap || ns > w->slow[i]) {
        while (i && w->slow[i - 1] < ns) {
            w->slow[i] = w->slow[i - 1];
            i--;
        }
        w->slow[i] = ns;
    }
    w->n++;
    w->elapsed += ns;
    w->over16 += ns > 1000000000ull / 60;
    w->over33 += ns > 1000000000ull / 30;
    return w->elapsed >= 10000000000ull || w->n == FRAME_WINDOW_LIMIT;
}

// Match the HUD convention, reciprocal of the mean of the longest k intervals.
static inline double frame_low(const FrameWindow* w, unsigned k) {
    uint64_t total = 0;
    for (unsigned i = 0; i < k; i++) total += w->slow[i];
    return total ? 1e9 * k / total : 0;
}
