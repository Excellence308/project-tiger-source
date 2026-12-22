// SPDX-License-Identifier: GPL-2.0-or-later
// Verify the two host queues and paired present statistics without a GPU.
#include "../src/hle_gpu.c"
#include <assert.h>

void d1_render_frame(FrameWork* work) { work->draws = 1; }

static void test_stats(void) {
    static InputWindow w;
    input_window_add(&w, (InputTiming){0}, 100);
    input_window_add(&w, (InputTiming){1, 0}, 100);
    input_window_add(&w, (InputTiming){2, 1}, 100);
    input_window_add(&w, (InputTiming){1, 10}, 9);
    assert(!w.n);
    for (unsigned i = 1; i <= 20; i++) {
        u64 t = i * 100000000ull;
        InputTiming sample = {t, t + i * 1000000};
        input_window_add(&w, sample, t + 21000000);
        input_window_add(&w, sample, t + 22000000);  // repeat view
    }
    assert(w.n == 20);
    InputPercentiles a = input_percentiles(w.to_view, w.n);
    InputPercentiles b = input_percentiles(w.from_view, w.n);
    InputPercentiles total = input_percentiles(w.total, w.n);
    assert(a.median_ms == 10.5 && b.median_ms == 10.5 && a.p95_ms == 19 && b.p95_ms == 19);
    assert(total.median_ms == 21 && total.p95_ms == 21);  // paired, not a sum of p95s
    w.n = 0;
    input_window_add(&w, (InputTiming){w.last_motion_ns, w.last_motion_ns + 1}, 3000000000);
    input_window_add(&w, (InputTiming){1, 2}, 3000000000);
    assert(!w.n);
    input_window_add(&w, (InputTiming){3000000000, 3001000000}, 5000000000);
    assert(w.n == 1 && input_percentiles(w.total, w.n).p95_ms == 2000);  // keep real stalls
}

int main(void) {
    Work first = {.input = {10, 30}}, second = {.input = {20, 40}};
    queue_flip(0, 0, first.input);
    queue_flip(1, 0, second.input);
    assert(vo.qt == 2 && vo.q[0].work.draws == 1);
    assert(vo.q[0].work.input.motion_ns == 10 && vo.q[0].work.input.view_ns == 30);
    assert(vo.q[1].work.input.motion_ns == 20 && vo.q[1].work.input.view_ns == 40);

    test_stats();
    puts("input_present_test: PASS");
}
