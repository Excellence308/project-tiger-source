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
    PresentSample sample = {.work.draws = 42};
    for (int i = 0; i < 998; i++) assert(!frame_window_add(&w, 9900000, &sample));
    sample.work.upload_bytes = 4096;
    sample.work.thread_cpu_ns = 9000000;
    sample.work.pipeline_wait_ns = 40000000;
    assert(!frame_window_add(&w, 100000000, &sample));
    sample.work.upload_bytes = 0;
    sample.work.thread_cpu_ns = 5000000;
    sample.work.draws = 30;
    sample.work.pipeline_wait_ns = 0;
    sample.work.translate_us = 80;
    assert(frame_window_add(&w, 30000000, &sample));
    assert(w.worst.work.upload_bytes == 4096 && w.worst.work.draws == 42);
    assert(w.n == 1000 && w.over16 == 2 && w.over33 == 1);
    assert(frame_low(&w, 1) == 10.0);
    assert(frame_low(&w, 10) == 1e10 / (130000000 + 8 * 9900000));
    FrameCosts c = frame_costs(&w, 10);
    assert(c.waited == 1 && c.pipeline_wait_ns == 40000000 && c.translate_us == 80);
    assert(w.draws == 999 * 42 + 30 && c.draws == 9 * 42 + 30);
    assert(w.thread_cpu_ns == 14000000 && c.thread_cpu_ns == 14000000);
    assert(w.upload_bytes == 4096 && c.upload_bytes == 4096);
    assert(frame_costs(&w, 1).thread_cpu_ns == 9000000);
    assert(frame_costs(&w, 1).translate_us == 0);

    w = (FrameWindow){0};
    uint64_t all[FRAME_WINDOW_LIMIT];
    for (unsigned i = 0; i < FRAME_WINDOW_LIMIT; i++) {
        all[i] = 1 + (i * 7919u) % 900000;
        sample.work.draws = i;
        sample.work.upload_ns = all[i] / 2;
        sample.work.thread_cpu_ns = all[i] / 3;
        sample.work.upload_bytes = all[i] * 2;
        assert(frame_window_add(&w, all[i], &sample) == (i + 1 == FRAME_WINDOW_LIMIT));
    }
    assert(all[w.worst.work.draws] == w.slow[0]);
    qsort(all, FRAME_WINDOW_LIMIT, sizeof *all, descending);
    for (unsigned i = 0; i < FRAME_WINDOW_LIMIT / 100; i++) {
        assert(w.slow[i] == all[i]);
        assert(w.costs[i].upload_ns == all[i] / 2);
        assert(w.costs[i].thread_cpu_ns == all[i] / 3);
        assert(w.costs[i].upload_bytes == all[i] * 2);
    }
    w = (FrameWindow){0};
    assert(frame_window_add(&w, 12000000000ull, &sample));
    assert(w.n == 1 && w.slow[0] == w.elapsed && w.over33 == 1);
    puts("frame_stats_test: PASS");
}
