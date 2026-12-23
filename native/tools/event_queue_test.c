// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic graphics and video queues, and the check of mapped memory. No guest image or device needed.
#define _GNU_SOURCE
#include <pthread.h>
#include <semaphore.h>
#include <assert.h>

// Announce each reader while it still holds the queue mutex. The producer
// cannot enter the queue until the reader drops that lock in cond_wait.
static sem_t waiting;
static int reader_wait(pthread_cond_t* c, pthread_mutex_t* m) {
    assert(!sem_post(&waiting));
    return pthread_cond_wait(c, m);
}
#define pthread_cond_wait reader_wait
#include "../src/hle_kernel.c"
#undef pthread_cond_wait

void d1_log(const char* fmt, ...) {}
Module g_modules[MAX_MODULES];
int g_num_modules;
Module* d1_module_by_addr(u64 a) { return NULL; }
void d1_draw_note_cpu_write(u64 addr, u64 len) { (void)addr; (void)len; }
void d1_draw_note_unmap(u64 addr, u64 len) { (void)addr; (void)len; }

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

static void destroy_queue(GEqueue* q) {
    assert(q == all_queues);
    all_queues = q->next;
    assert(!pthread_cond_destroy(&q->c));
    assert(!pthread_mutex_destroy(&q->m));
    free(q);
}

// A range the game mapped in several pieces side by side is valid as a whole; one with a hole in it is not.
static void test_mem_valid(void) {
    const u64 m = 1u << 20, a = 0x10ull << 30;
    maps_add(a + m, m, 0, 3, 1, "second");  // in no order, as in the game
    maps_add(a, m, 0, 3, 1, "first");
    maps_add(a + 2 * m, m, 0, 0, 2, "reserved only");
    maps_add(a + 4 * m, m, 0, 3, 1, "after a hole");
    for (int again = 0; again < 2; again++) {  // the second time from the thread's cache
        assert(d1_mem_valid(a, m) && d1_mem_valid(a + m, m) && d1_mem_valid(a + 4 * m, m));
        assert(d1_mem_valid(a + m - 16, 32) && d1_mem_valid(a, 2 * m));
        assert(!d1_mem_valid(a + 2 * m - 16, 32) && !d1_mem_valid(a, 3 * m) && !d1_mem_valid(a, 5 * m));
        assert(!d1_mem_valid(a - 16, 32) && !d1_mem_valid(a + 5 * m - 16, 32) && !d1_mem_valid(0, 4));
    }
    maps_remove(a + m, a + 2 * m);
    assert(d1_mem_valid(a, m) && !d1_mem_valid(a + m - 16, 32));
}

int main(void) {
    test_mem_valid();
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
