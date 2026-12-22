// SPDX-License-Identifier: GPL-2.0-or-later
// cc -std=c11 tools/frame_stats_test.c -o frame_stats_test
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../src/frame_stats.h"

static int descending(const void* x, const void* y) {
    uint64_t a = *(const uint64_t*)x, b = *(const uint64_t*)y;
    return (a < b) - (a > b);
}

int main(void) {
    FrameWindow w = {0};
    for (int i = 0; i < 998; i++) assert(!frame_window_add(&w, 9900000));
    assert(!frame_window_add(&w, 30000000));
    assert(frame_window_add(&w, 100000000));
    assert(w.n == 1000 && w.over16 == 2 && w.over33 == 1);
    assert(frame_low(&w, 1) == 10.0);
    assert(frame_low(&w, 10) == 1e10 / (130000000 + 8 * 9900000));

    w = (FrameWindow){0};
    uint64_t all[FRAME_WINDOW_LIMIT];
    for (unsigned i = 0; i < FRAME_WINDOW_LIMIT; i++) {
        all[i] = 1 + (i * 7919u) % 900000;
        assert(frame_window_add(&w, all[i]) == (i + 1 == FRAME_WINDOW_LIMIT));
    }
    qsort(all, FRAME_WINDOW_LIMIT, sizeof *all, descending);
    for (unsigned i = 0; i < FRAME_WINDOW_LIMIT / 100; i++) assert(w.slow[i] == all[i]);
    w = (FrameWindow){0};
    assert(frame_window_add(&w, 12000000000ull));
    assert(w.n == 1 && w.slow[0] == w.elapsed && w.over33 == 1);
    puts("frame_stats_test: PASS");
}
