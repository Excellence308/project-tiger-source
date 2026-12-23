// SPDX-License-Identifier: GPL-2.0-or-later
// cc -std=c11 tools/frame_stats_test.c -o frame_stats_test -lm
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../src/frame_stats.h"

static int descending(const void* x, const void* y) {
    uint64_t a = *(const uint64_t*)x, b = *(const uint64_t*)y;
    return (a < b) - (a > b);
}

static void test_hud(void) {
    assert(frame_hud_times(NULL, 0).mean == 0);
    float ms[HUD_FRAME_COUNT];
    for (unsigned i = 0; i < HUD_FRAME_COUNT; ++i) ms[i] = i + 1;
    for (unsigned n = 1; n <= HUD_FRAME_COUNT; ++n) {
        HudTimes t = frame_hud_times(ms, n);
        assert(t.mean == (n + 1) * 0.5f && t.min == 1 && t.max == n);
        assert(t.slow == (n < 200 ? n : n - 0.5f));
    }
    ms[0] = ms[1] = 300;
    assert(frame_hud_times(ms, HUD_FRAME_COUNT).slow == 300);
    ms[1] = 1;
    assert(frame_hud_times(ms, HUD_FRAME_COUNT).slow == (300 + HUD_FRAME_COUNT) * 0.5f);
}

static void test_sched_split(void) {
    FrameWindow w = {0};
    PresentSample s = {.work = {.flip.gnm_ns = 10, .first_command_ns = 12, .video_ns = 20,
                                .runqueue_valid = 1, .runqueue_ns = 7, .recording_runqueue_ns = 4}};
    assert(frame_has_sched_split(&s.work));
    frame_window_add(&w, 30, &s);
    s.work.first_command_ns = 9;
    assert(!frame_has_sched_split(&s.work));
    s.work.first_command_ns = 21;
    assert(!frame_has_sched_split(&s.work));
    s.work.first_command_ns = 12;
    s.work.recording_runqueue_ns = 8;
    frame_window_add(&w, 40, &s);  // invalid split must not displace valid costs onto the wrong frame
    assert(!frame_costs(&w, 1).split_valid);
    s.work.recording_runqueue_ns = 0;
    frame_window_add(&w, 20, &s);
    FrameCosts c = frame_costs(&w, 3);
    assert(c.runqueue_valid == 3 && c.split_valid == 2);
    assert(c.pre_command_runqueue_ns == 10 && c.recording_runqueue_ns == 4);
    s.work.runqueue_valid = 0;
    assert(!frame_has_sched_split(&s.work));
}

static void test_intervals(void) {
    FrameTimes last = {0};
    PresentSample s = {.work = {.flip = {{1, 2}, 4, 5}, .worker_ns = 6, .video_ns = 7},
                       .begin_ns = 8, .present = 1, .pace_ns = 3};
    assert(!frame_intervals(&last, &s, 12).gnm);
    static InputWindow input;
    input_window_add(&input, &s, 12);
    assert(input.stages.n == 1 && input.stages.sum[LAT_PACE] == 3);
    assert(input.stages.sum[LAT_PRESENT] == 1 && input.stages.worst_ns == 10);
    // Pacing before acquire: contiguous telescoping phases pass both stages and guest accounting,
    // while an unaccounted clock gap between fence and pace_ns (e.g., two separate clock reads) is rejected.
    PresentSample paced = {.work = {.flip = {.input = {.motion_ns = 2, .view_ns = 10},
                                             .gnm_ns = 100, .queued_ns = 110},
                                    .worker_ns = 120, .video_ns = 130},
                           .begin_ns = 140, .fence = 10, .pace_ns = 25, .acquire = 15,
                           .lock = 12, .draw_lock_ns = 5, .submit = 8, .present = 10};
    for (unsigned j = 0; j < GUEST_GNM; ++j) paced.work.flip.input.guest_ns[j] = 10 + (j + 1) * 5;
    input_window_add(&input, &paced, 220); // 10+25+15+12+8+10 == 80 == 220-140
    assert(input.stages.n == 2 && input.guest.n == 1 && input.stages.sum[LAT_PACE] == 28);
    paced.work.flip.input.motion_ns = 3;
    input_window_add(&input, &paced, 225); // 5 ns unaccounted gap between fence and pace_ns
    assert(input.n == 3 && input.stages.n == 2 && input.guest.n == 1);
    s.work.flip.gnm_ns = 20;
    s.work.video_ns = 26;
    s.begin_ns = 29;
    s.fence = 1;
    s.acquire = 2;
    FrameTimes gap = frame_intervals(&last, &s, 33);
    assert(gap.gnm == 16 && gap.video == 19 && gap.begin == 21 && gap.ready == 24);
    assert(!frame_intervals(&last, &s, 34).gnm);
    s.work.video_ns = 0;
    assert(!frame_intervals(&last, &s, 35).gnm);
    s.work.video_ns = 27;
    assert(!frame_intervals(&last, &s, 36).gnm);
    assert(!frame_intervals(&last, &s, 28).gnm && !last.gnm);
    s.acquire = UINT64_MAX;
    assert(!frame_intervals(&last, &s, 36).gnm && !last.gnm);
}

static void test_path(void) {
    FrameWindow w = {0};
    for (unsigned i = 0; i < 200; ++i) {
        FrameTimes gap = {.gnm = i < 2 ? 20 : 10, .video = i == 2 ? 30 : 15,
                          .ready = i == 199 ? 40 : 10};
        frame_path_add(&w, gap, i == 111 ? 32 : 16);
    }
    frame_path_add(&w, (FrameTimes){0}, 1000);
    assert(w.gnm.n == 200 && w.video.n == 200);
    assert(frame_tail_low(w.gnm_tail, 2) == 2e9 / 40);
    assert(frame_tail_low(w.video_tail, 2) == 2e9 / 45);
    assert(frame_tail_low(w.ready_tail, 2) == 2e9 / 50);
    assert(frame_tail_low(w.return_tail, 2) == 2e9 / 48);
}

static void test_pattern(void) {
    // Heavy command work on each advance. Pacing absorbs the entire difference.
    FrameWindow w = {0};
    PresentSample s = {0};
    for (unsigned i = 0; i < 600; ++i) {
        s.work.flip.input.extract_tick = 10 + i / 2;
        s.work.thread_cpu_ns = i % 2 ? 3000000 : 7000000;
        s.work.draws = i % 2 ? 100 : 200;
        s.work.upload_bytes = i % 2 ? 2048 : 4096;
        s.pace_ns = i % 2 ? 4000000 : 0;
        frame_window_add(&w, 16666667, &s);
    }
    const FrameTickWork *same = &w.ticks.work[0], *next = &w.ticks.work[1];
    assert(same->n == 300 && next->n == 299 && w.ticks.switches == 598 && w.ticks.adjacent == 598);
    assert(same->cpu_ns == same->n * 3000000ull && next->cpu_ns == next->n * 7000000ull);
    assert(same->draws == same->n * 100 && next->upload_bytes == next->n * 4096);
    assert(same->pace_ns == same->n * 4000000ull && !next->pace_ns);
    assert(frame_lag(&w.cpu).one < -0.99 && frame_lag(&w.cpu).two > 0.99);
    assert(frame_lag(&w.draw_count).one < -0.99 && frame_lag(&w.upload).two > 0.99);
    assert(frame_lag(&w.pace).one < -0.99 && frame_lag(&w.pace).two > 0.99);
    assert(!frame_lag(&w.returned).one && !frame_lag(&w.returned).two);

    // Deadlines alone alternate around the cap. Half the intervals are late
    // even with completely flat work and no usable simulation clock.
    w = (FrameWindow){0};
    s = (PresentSample){.work = {.thread_cpu_ns = 5000000, .draws = 100}};
    for (unsigned i = 0; i < 600; ++i) {
        s.pace_ns = i % 2 ? 1000000 : 0;
        frame_window_add(&w, i % 2 ? 17666667 : 15666667, &s);
    }
    assert(w.over16 == 300 && !same->n && !next->n);
    assert(!frame_lag(&w.cpu).one && !frame_lag(&w.draw_count).two);
    assert(frame_lag(&w.returned).one < -0.99 && frame_lag(&w.returned).two > 0.99);
    s.work.thread_cpu_ns = 0;
    frame_window_add(&w, 16000000, &s);
    assert(w.cpu.n == 600 && w.n == 601); // CPU unavailable, not a light frame

    // A single stall followed by a deadline catch-up can be strongly
    // anticorrelated at lag one without any repetition at lag two.
    w = (FrameWindow){0};
    s.pace_ns = 0;
    for (unsigned i = 0; i < 600; ++i) {
        s.work.flip.input.extract_tick = 1 + i / 2;
        s.work.thread_cpu_ns = i == 200 ? 15000000 : 5000000;
        frame_window_add(&w, i == 200 ? 26000000 : i == 201 ? 6000000 : 16000000, &s);
    }
    assert(!same->over20 && next->over20 == 1);
    assert(fabs(frame_lag(&w.cpu).one) < 0.01 && fabs(frame_lag(&w.cpu).two) < 0.01);
    assert(fabs(frame_lag(&w.returned).one + 0.5) < 1e-9 && fabs(frame_lag(&w.returned).two) < 1e-9);

    // Compare streaming autocorrelation with a direct two-pass calculation.
    uint32_t seed = 1, jitter[601];
    FrameJitter j = {0};
    for (unsigned i = 0; i < 601; ++i) {
        seed = 1664525u * seed + 1013904223u;
        jitter[i] = 16000000 + (seed >> 12);
        frame_series_add(&j, jitter[i]);
    }
    FrameLag r = frame_lag(&j);
    assert(fabs(r.one) < 0.15 && fabs(r.two) < 0.15);
    for (unsigned lag = 1; lag <= 2; ++lag) {
        double sum = 0;
        for (unsigned i = lag; i < j.n; ++i)
            sum += (jitter[i] - j.mean) * (jitter[i - lag] - j.mean);
        assert(fabs(sum / j.m2 - (lag == 1 ? r.one : r.two)) < 1e-10);
    }
}

static void test_tick_gaps(void) {
    FrameTicks t = {0};
    const uint32_t ticks[] = {3, 3, 0, 4, 5, 8, 8, 2, 3, 4, 4};
    for (unsigned i = 0; i < sizeof ticks / sizeof *ticks; ++i) {
        PresentSample s = {.work.flip.input.extract_tick = ticks[i]};
        frame_ticks_add(&t, &s, 16000000);
    }
    // Missing marker, skipped ticks and backwards clock all break adjacency.
    assert(t.work[0].n == 3 && t.work[1].n == 3);
    assert(t.adjacent == 2 && t.switches == 1);
}

int main(void) {
    test_pattern();
    test_tick_gaps();
    test_hud();
    test_intervals();
    test_sched_split();
    test_path();
    FrameWindow w = {0};
    PresentSample sample = {.work.draws = 42};
    for (int i = 0; i < 998; i++) assert(!frame_window_add(&w, 9900000, &sample));
    sample.work.upload_bytes = 4096;
    sample.work.thread_cpu_ns = 9000000;
    sample.work.runqueue_valid = 1;
    sample.work.runqueue_ns = 1000000;
    sample.work.pipeline_wait_ns = 40000000;
    assert(!frame_window_add(&w, 100000000, &sample));
    sample.work.upload_bytes = 0;
    sample.work.thread_cpu_ns = 5000000;
    sample.work.runqueue_valid = 0;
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
    assert(w.runqueue_valid == 1 && c.runqueue_valid == 1);
    assert(w.runqueue_ns == 1000000 && c.runqueue_ns == 1000000);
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
        sample.work.runqueue_valid = 1;
        sample.work.runqueue_ns = all[i] / 4;
        sample.work.upload_bytes = all[i] * 2;
        assert(frame_window_add(&w, all[i], &sample) == (i + 1 == FRAME_WINDOW_LIMIT));
    }
    assert(all[w.worst.work.draws] == w.slow[0]);
    qsort(all, FRAME_WINDOW_LIMIT, sizeof *all, descending);
    for (unsigned i = 0; i < FRAME_WINDOW_LIMIT / 100; i++) {
        assert(w.slow[i] == all[i]);
        assert(w.costs[i].upload_ns == all[i] / 2);
        assert(w.costs[i].thread_cpu_ns == all[i] / 3);
        assert(w.costs[i].runqueue_valid && w.costs[i].runqueue_ns == all[i] / 4);
        assert(w.costs[i].upload_bytes == all[i] * 2);
    }
    w = (FrameWindow){0};
    assert(frame_window_add(&w, 12000000000ull, &sample));
    assert(w.n == 1 && w.slow[0] == w.elapsed && w.over33 == 1);
    assert(frame_jitter_ms(&w.returned) == 0);
    w = (FrameWindow){0};
    sample = (PresentSample){.work = {.thread_cpu_ns = 2500, .upload_bytes = 1024,
                                      .invalidations = 3, .pipeline_wait_ns = 55}};
    const uint64_t ns[] = {16666666, 16666667, 18000000, 18000001, 20000000, 20000001, 25000000, 25000001};
    for (unsigned i = 0; i < sizeof ns / sizeof *ns; ++i)
        assert(!frame_window_add(&w, ns[i], &sample));
    assert(w.over16 == 7 && w.over18 == 5 && w.over20 == 3 && w.over25 == 1 && !w.over33);
    assert(w.late_cpu_ns == 7500 && w.late_upload_bytes == 3072);
    assert(w.late_invalidations == 9 && w.late_pipeline_ns == 165);
    assert(w.returned.n == 8 && !w.arrival.n && frame_jitter_ms(&w.arrival) == 0);
    frame_jitter_add(&w.arrival, 15000000);
    frame_jitter_add(&w.arrival, 17000000);
    assert(frame_jitter_ms(&w.arrival) == 1.0);
    frame_jitter_add(&w.arrival, 12000000000ull);
    assert(frame_jitter_ms(&w.arrival) > 5000);
    puts("frame_stats_test: PASS");
}
