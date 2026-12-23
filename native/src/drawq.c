// SPDX-License-Identifier: GPL-2.0-or-later
// See drawq.h. The sleeps follow one rule on both sides: say that you sleep, then look once more; the other side
// publishes its position, then looks whether you sleep (all four sequentially consistent). One of the two always sees
// the other, and the mutex covers the step from looking to sleeping.
#define _GNU_SOURCE
#include "drawq.h"
#include <stdlib.h>
#include <immintrin.h>
#include <string.h>

#define DQ_STEP 4096  // positions are published every so many bytes: per message the cache lines would only bounce
#define DQ_SPINS 400  // looks before going to sleep: some microseconds, less than a sleep and a wake cost

static u64 dq_look(_Atomic u64* p, u64 until) {  // p's value, waiting a moment for it to reach `until`
    u64 v = 0;
    for (int i = 0; i < DQ_SPINS; i++) {
        if ((v = atomic_load_explicit(p, memory_order_acquire)) >= until) break;
        _mm_pause();
    }
    return v;
}

static void dq_ran(DrawQ* q, u64 at) {
    atomic_store(&q->done, at);
    if (atomic_load(&q->want) > at) return;
    pthread_mutex_lock(&q->m);
    pthread_cond_signal(&q->room);
    pthread_mutex_unlock(&q->m);
}

static void* dq_main(void* arg) {
    DrawQ* q = arg;
    pthread_setname_np(pthread_self(), "d1 GPU draws");
    u64 at = 0, told = 0;
    for (;;) {
        u64 head = atomic_load_explicit(&q->head, memory_order_acquire);
        if (head == at) {
            if (told != at) dq_ran(q, told = at);
            struct timespec a, b;
            clock_gettime(CLOCK_MONOTONIC, &a);
            if ((head = dq_look(&q->head, at + 1)) == at) {
                pthread_mutex_lock(&q->m);
                atomic_store(&q->idle, 1);
                while ((head = atomic_load(&q->head)) == at) pthread_cond_wait(&q->more, &q->m);
                atomic_store(&q->idle, 0);
                pthread_mutex_unlock(&q->m);
            }
            clock_gettime(CLOCK_MONOTONIC, &b);
            q->idle_ns += (u64)((b.tv_sec - a.tv_sec) * 1000000000ll + (b.tv_nsec - a.tv_nsec));
        }
        while (at != head) {
            DqMsg* m = (DqMsg*)(q->buf + (at & (q->size - 1)));
            u32 kind = m->kind, bytes = m->bytes;
            if (kind >= DQ_USER) q->run(kind, m + 1);
            at += bytes;
            if (kind == DQ_STOP) { dq_ran(q, at); return NULL; }
            if (at - told >= DQ_STEP) dq_ran(q, told = at);
        }
    }
}

int dq_start(DrawQ* q, u64 size, void (*run)(u32, void*)) {
    memset(q, 0, sizeof *q);
    q->size = size;
    q->run = run;
    atomic_store(&q->want, ~0ull);
    pthread_mutex_init(&q->m, NULL);
    pthread_cond_init(&q->more, NULL);
    pthread_cond_init(&q->room, NULL);
    if (!(q->buf = malloc(size))) return -1;
    if (pthread_create(&q->thread, NULL, dq_main, q)) { free(q->buf); q->buf = NULL; return -1; }
    return 0;
}

void dq_send(DrawQ* q) {
    if (q->sent == q->put) return;
    q->sent = q->put;
    atomic_store(&q->head, q->put);
    if (!atomic_load(&q->idle)) return;
    pthread_mutex_lock(&q->m);
    pthread_cond_signal(&q->more);
    pthread_mutex_unlock(&q->m);
}

static void dq_wait(DrawQ* q, u64 until) {
    dq_send(q);
    if ((q->seen = dq_look(&q->done, until)) >= until) return;
    pthread_mutex_lock(&q->m);
    atomic_store(&q->want, until);
    while ((q->seen = atomic_load(&q->done)) < until) pthread_cond_wait(&q->room, &q->m);
    atomic_store(&q->want, ~0ull);
    pthread_mutex_unlock(&q->m);
}

void* dq_put(DrawQ* q, u32 kind, u32 bytes) {
    if (q->put - q->sent >= DQ_STEP) dq_send(q);
    u64 n = (sizeof(DqMsg) + bytes + 15) & ~15ull, left = q->size - (q->put & (q->size - 1));
    u64 need = n <= left ? n : left + n;  // a message is in one piece: the end of the buffer is skipped when it is too small
    if (q->put + need - q->seen > q->size) {
        q->seen = atomic_load_explicit(&q->done, memory_order_acquire);
        if (q->put + need - q->seen > q->size) {
            // full: once waiting, wait for half of it, not for one message
            u64 until = q->put + need - q->size, half = q->put - q->size / 2;
            q->waits++;
            dq_wait(q, until > half ? until : half);
        }
    }
    if (n > left) {
        *(DqMsg*)(q->buf + (q->put & (q->size - 1))) = (DqMsg){DQ_SKIP, (u32)left, 0};
        q->put += left;
    }
    DqMsg* m = (DqMsg*)(q->buf + (q->put & (q->size - 1)));
    *m = (DqMsg){kind, (u32)n, 0};
    q->put += n;
    return m + 1;
}

void dq_drain(DrawQ* q) { dq_wait(q, q->put); }

void dq_stop(DrawQ* q) {
    if (!q->buf) return;
    dq_put(q, DQ_STOP, 0);
    dq_send(q);
    pthread_join(q->thread, NULL);
    free(q->buf);
    q->buf = NULL;
}
