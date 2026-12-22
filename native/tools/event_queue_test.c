// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic graphics and video queues. No guest image or device needed.
#define _GNU_SOURCE
#include <pthread.h>
#include <semaphore.h>
#include <assert.h>

// Announce each reader while it still holds the queue mutex. The producer
// cannot enter the queue until the reader drops that lock in cond_wait.
static sem_t waiting;
static int cond_signals, cond_broadcasts;
static int reader_wait(pthread_cond_t* c, pthread_mutex_t* m) {
    assert(!sem_post(&waiting));
    return pthread_cond_wait(c, m);
}
static int count_signal(pthread_cond_t* c) {
    cond_signals++;
    return pthread_cond_signal(c);
}
static int count_broadcast(pthread_cond_t* c) {
    cond_broadcasts++;
    return pthread_cond_broadcast(c);
}
#define pthread_cond_wait reader_wait
#define pthread_cond_signal count_signal
#define pthread_cond_broadcast count_broadcast
#include "../src/hle_kernel.c"
#undef pthread_cond_wait
#undef pthread_cond_signal
#undef pthread_cond_broadcast

void d1_log(const char* fmt, ...) {}

static void test_poll(GEqueue* q) {
    u32 us = 0;
    int n = -1;
    KEvent ev;
    g_ws_on = 1;
    assert(sceKernelWaitEqueue(q, &ev, 1, &n, &us) == KERR(BSD_ETIMEDOUT));
    assert(!n && !us && !g_ws[0].n);  // no timed wait for a poll
    d1_eq_trigger(1, FILTER_GRAPHICS, 15, 0);
    assert(sceKernelWaitEqueue(q, &ev, 0, &n, NULL) == KERR(BSD_EINVAL));
    assert(!n && !sceKernelWaitEqueue(q, &ev, 1, &n, &us));
    assert(n == 1 && ev.data == 15 && !g_ws[0].n);
    us = 1000;
    assert(sceKernelWaitEqueue(q, &ev, 1, &n, &us) == KERR(BSD_ETIMEDOUT));
    assert(!n && !us && g_ws[0].n);  // a positive timeout still waits
    g_ws_on = 0;
}

static void* read_one(void* arg) {
    int n;
    KEvent ev;
    assert(!sceKernelWaitEqueue(arg, &ev, 1, &n, NULL));
    assert(n == 1 && ev.filter == FILTER_GRAPHICS);
    return (void*)(uintptr_t)ev.ident;
}

static void test_waiters(GEqueue* q) {
    assert(!d1_eq_add(q, 2, FILTER_GRAPHICS, NULL, 0));
    pthread_t a, b;
    assert(!sem_init(&waiting, 0, 0));
    assert(!pthread_create(&a, NULL, read_one, q));
    assert(!pthread_create(&b, NULL, read_one, q));
    assert(!sem_wait(&waiting) && !sem_wait(&waiting));
    d1_eq_trigger(1, FILTER_GRAPHICS, 0, 0);
    d1_eq_trigger(2, FILTER_GRAPHICS, 0, 0);
    void *x, *y;
    assert(!pthread_join(a, &x) && !pthread_join(b, &y));
    assert(((uintptr_t)x == 1 && (uintptr_t)y == 2) || ((uintptr_t)x == 2 && (uintptr_t)y == 1));
    assert(!sem_destroy(&waiting));
}

static void* wait_sema_one(void* arg) {
    assert(!sceKernelWaitSema(arg, 1, NULL));
    return NULL;
}

static void* wait_sema_two(void* arg) {
    assert(!sceKernelWaitSema(arg, 2, NULL));
    return NULL;
}

static void test_sema_multi_waiters(void) {
    GSema* s = NULL;
    assert(!sceKernelCreateSema(&s, "test", 0, 0, 4, NULL));
    assert(!sem_init(&waiting, 0, 0));

    // With only single-unit waiters, signalling 1 wakes one thread via signal.
    pthread_t t1, t2;
    assert(!pthread_create(&t1, NULL, wait_sema_one, s));
    assert(!sem_wait(&waiting));
    cond_signals = cond_broadcasts = 0;
    assert(!sceKernelSignalSema(s, 1));
    assert(!pthread_join(t1, NULL));
    assert(cond_signals == 1 && cond_broadcasts == 0 && s->multi_waiters == 0);

    // With a multi-unit waiter parked, signalling 1 must broadcast so a
    // single-unit waiter cannot be missed if the multi-waiter wakes first.
    assert(!pthread_create(&t2, NULL, wait_sema_two, s));
    assert(!pthread_create(&t1, NULL, wait_sema_one, s));
    assert(!sem_wait(&waiting) && !sem_wait(&waiting));
    cond_signals = cond_broadcasts = 0;
    assert(!sceKernelSignalSema(s, 1));
    assert(!pthread_join(t1, NULL));
    assert(cond_broadcasts == 1 && cond_signals == 0 && s->multi_waiters == 1);

    // Waking the parked multi-unit waiter clears multi_waiters back to 0.
    assert(!sceKernelSignalSema(s, 2));
    assert(!pthread_join(t2, NULL));
    assert(s->multi_waiters == 0 && s->count == 0);

    assert(!sem_destroy(&waiting));
    assert(!pthread_cond_destroy(&s->c));
    assert(!pthread_mutex_destroy(&s->m));
    free(s);
}

static void destroy_queue(GEqueue* q) {
    assert(q == all_queues);
    all_queues = q->next;
    assert(!pthread_cond_destroy(&q->c));
    assert(!pthread_mutex_destroy(&q->m));
    free(q);
}

int main(void) {
    GEqueue *graphics, *video;
    assert(!sceKernelCreateEqueue(&graphics, "graphics"));
    assert(!sceKernelCreateEqueue(&video, "video"));
    assert(!d1_eq_add(graphics, 1, FILTER_GRAPHICS, graphics, 0));
    assert(!d1_eq_add(video, 1, FILTER_VIDEO_OUT, video, 0));

    // Dispatch must not need the other queue's mutex, even for the same ID.
    alarm(10);
    pthread_mutex_lock(&video->m);
    d1_eq_trigger(1, FILTER_GRAPHICS, 9, 0);
    pthread_mutex_unlock(&video->m);
    pthread_mutex_lock(&graphics->m);
    d1_eq_trigger(1, FILTER_VIDEO_OUT, 0, 1);
    d1_eq_trigger(1, FILTER_VIDEO_OUT, 0, 1);
    pthread_mutex_unlock(&graphics->m);
    KEvent ev[2];
    assert(eq_collect(graphics, ev, 2) == 1 && ev[0].data == 9 && ev[0].udata == graphics);
    assert(eq_collect(video, ev, 2) == 1 && (ev[0].data >> 12) == 2 && ev[0].udata == video);
    test_poll(graphics);
    test_waiters(graphics);
    test_sema_multi_waiters();

    // Multiple filters, replacement and a filter-mask collision.
    assert(!d1_eq_add(video, 1, FILTER_GRAPHICS, NULL, 0));
    assert(!d1_eq_add(video, 1, FILTER_GRAPHICS, graphics, 0));
    assert(video->n == 2);
    d1_eq_trigger(1, FILTER_GRAPHICS + 32, 1, 0);
    assert(!eq_collect(graphics, ev, 2) && !eq_collect(video, ev, 2));
    for (unsigned i = 2; i < 64; ++i) assert(!d1_eq_add(video, i, FILTER_VIDEO_OUT, NULL, 0));
    assert(d1_eq_add(video, 64, FILTER_VIDEO_OUT, NULL, 0) == -1);
    d1_eq_trigger(1, FILTER_GRAPHICS, 7, 0);
    assert(eq_collect(graphics, ev, 2) == 1 && ev[0].data == 7);
    assert(eq_collect(video, ev, 2) == 1 && ev[0].data == 7 && ev[0].udata == graphics);
    destroy_queue(video);
    destroy_queue(graphics);
    puts("event_queue_test: PASS");
}
