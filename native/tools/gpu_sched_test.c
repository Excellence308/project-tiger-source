// SPDX-License-Identifier: GPL-2.0-or-later
// Linux command queue and scheduling samples. No game, GPU or scheduler changes.
#define _GNU_SOURCE
#include <pthread.h>
static int count_signal(pthread_cond_t* cv);
#define pthread_cond_signal count_signal
#include "../src/hle_gpu.c"
#undef pthread_cond_signal
#include <assert.h>

u64 d1_render_frame(FrameWork* work) { return 0; }

// Observe real notifications under the queue lock. Only one consumer can
// sleep, and each completed command releases exactly one producer slot.
static unsigned ready_signals, space_signals, waits;
static int count_signal(pthread_cond_t* cv) {
    if (cv == &g_wc) {
        assert(g_wt - g_wh == 1);
        ready_signals++;
    }
    if (cv == &g_wspace) space_signals++;
    return pthread_cond_signal(cv);
}
u64 d1_ws_now(void) { return 1; }
void d1_ws_add(const char* what, u64 caller, u64 start) {
    assert(!strcmp(what, "gpu work queue full") && start == 1);
    waits++;
}

static pthread_cond_t idle_cv = PTHREAD_COND_INITIALIZER;
static int pending, idle, watch_idle;
int d1_render_has_pending(void) {
    if (watch_idle && !pending) {
        idle = 1;
        pthread_cond_signal(&idle_cv);
    }
    return pending;
}
void d1_render_flush_why(int why) {
    assert(why == 2 && pending);
    pending = 0;
}

static void* wake_idle(void* arg) {
    pthread_mutex_lock(&g_wm);
    while (!idle) pthread_cond_wait(&idle_cv, &g_wm);
    work_enqueue_locked(&(Work){.kind = W_FLIP, .arg = -1}, 0);
    pthread_mutex_unlock(&g_wm);
    return NULL;
}

enum { PRODUCERS = 4, ITEMS = (PRODUCERS + 1) * WQ };
static int published[ITEMS], published_count;
static void* produce(void* arg) {
    int base = *(int*)arg * WQ;
    for (int i = 0; i < WQ; i++) {
        Work w = {.kind = i % 4, .arg = base + i};
        w.flip.input.view_ns = i & 1;
        w.flip.gnm_ns = w.arg + 1;
        pthread_mutex_lock(&g_wm);
        work_enqueue_locked(&w, 0);
        published[published_count++] = base + i; // publication order across producers
        pthread_mutex_unlock(&g_wm);
    }
    return NULL;
}

static void test_commands(void) {
    alarm(30); // A lost notification must fail instead of hanging the test.
    work_queue_init();
    g_wh = g_wt = UINT32_MAX - WQ / 2;
    produce(&(int){0});
    assert(ready_signals == 1 && !space_signals && !waits);
    const Work* w = work_next(NULL);
    pthread_t threads[PRODUCERS];
    int ids[PRODUCERS];
    for (int i = 0; i < PRODUCERS; i++) {
        ids[i] = i + 1;
        assert(!pthread_create(&threads[i], NULL, produce, &ids[i]));
    }
    pthread_mutex_lock(&g_wm);
    while (g_wspace_waiters != PRODUCERS) {
        pthread_mutex_unlock(&g_wm);
        sched_yield();
        pthread_mutex_lock(&g_wm);
    }
    // The active command still occupies the head even at capacity.
    assert(g_wt - g_wh == WQ && published_count == WQ && w == &g_wq[g_wh % WQ]);
    pthread_mutex_unlock(&g_wm);
    for (int i = 0; i < ITEMS; i++) {
        if (i) w = work_next(w);
        int id = published[i];
        assert(w->arg == id && w->kind == id % 4);
        assert(w->flip.gnm_ns == (u64)id + 1 && !!w->flip.queued_ns == (id & 1));
        if (i == 1) assert(space_signals == 1);
    }
    for (int i = 0; i < PRODUCERS; i++) assert(!pthread_join(threads[i], NULL));
    assert(published_count == ITEMS && waits >= PRODUCERS && !g_wspace_waiters);

    // Retire the last command, flush a sparse batch on timeout, then wake
    // the ordinary idle wait. The producer must see the idle predicate
    // under g_wm before it can publish the next command.
    unsigned before = ready_signals;
    pending = watch_idle = 1;
    pthread_t th;
    assert(!pthread_create(&th, NULL, wake_idle, NULL));
    w = work_next(w);
    assert(!pthread_join(th, NULL));
    assert(!pending && idle && w->kind == W_FLIP && w->arg == -1);
    assert(ready_signals == before + 1);
    alarm(0);
}

static void schedstat(const char* line) {
    assert(!ftruncate(gpu_sched_fd, 0));
    assert(pwrite(gpu_sched_fd, line, strlen(line), 0) == (ssize_t)strlen(line));
}

// Exercise both samples and the real by-value video queue handoff.
static FrameWork sample(u64 tag, u64 start, u64 flip, const char* first, const char* last) {
    schedstat(first);
    gpu_begin_submit(tag, start);
    schedstat(last);
    queue_flip(0, 0, (FlipTiming){.gnm_ns = flip}, 0);
    assert(!tl_submit.gnm_ns && !tl_submit.first_delay_valid);
    pthread_mutex_lock(&vo.m);
    FrameWork w = dequeue_flip().work;
    pthread_mutex_unlock(&vo.m);
    return w;
}

static void unsplit(FrameWork w, unsigned valid, u64 total) {
    assert(w.runqueue_valid == valid && w.runqueue_ns == total);
    assert(!w.first_command_ns && !w.recording_runqueue_ns);
}

int main(void) {
    test_commands();
    FILE* f = tmpfile();
    assert(f);
    gpu_sched_fd = fileno(f);
    last_gpu_cpu = gpu_thread_cpu();
    assert(last_gpu_cpu);
    u64 t = gpu_clock();
    // New baseline, then default disabled even when both samples are readable.
    unsplit(sample(t, t, t, "1 0 1\n", "2 0 2\n"), 0, 0);
    unsplit(sample(t, t, t, "3 1 3\n", "4 4 4\n"), 1, 4);
    gpu_sched_split = 1;
    FrameWork w = sample(t, t + 1, t, "5 7 5\n", "6 5000000007 6\n");
    assert(frame_has_sched_split(&w) && w.first_command_ns == t + 1);
    assert(w.runqueue_valid && w.runqueue_ns == 5000000003ull);
    assert(w.recording_runqueue_ns == 5000000000ull);
    assert(w.runqueue_ns - w.recording_runqueue_ns == 3);
    // Zero delay is still a valid split.
    w = sample(t, t, t, "7 5000000007 7\n", "8 5000000007 8\n");
    assert(frame_has_sched_split(&w) && !w.recording_runqueue_ns && !w.runqueue_ns);

    // Failed midpoint, reset before/after it, and a partial endpoint.
    unsplit(sample(t, t, t, "9 12", "10 5000000009 10\n"), 1, 2);
    unsplit(sample(t, t, t, "11 1 11\n", "12 5000000010 12\n"), 1, 1);
    unsplit(sample(t, t, t, "13 5000000015 13\n", "14 5000000013 14\n"), 1, 3);
    unsplit(sample(t, t, t, "15 5000000016 15\n", "16 24"), 0, 0);
    unsplit(sample(t, t, t, "17 1 17\n", "18 2 18\n"), 0, 0);
    w = sample(t, t, t, "19 3 19\n", "20 5 20\n");
    assert(w.first_command_ns == t && w.runqueue_ns == 3 && w.recording_runqueue_ns == 2);

    // No tag, another submission's flip, and reversed host timestamps.
    unsplit(sample(0, t, 0, "21 6 21\n", "22 7 22\n"), 1, 2);
    unsplit(sample(t, t, t + 1, "23 8 23\n", "24 9 24\n"), 1, 2);
    unsplit(sample(t, t - 1, t, "25 10 25\n", "26 11 26\n"), 1, 2);
    assert(!fclose(f));
    puts("gpu command queue and scheduling split passed");
}
