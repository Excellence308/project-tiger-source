// SPDX-License-Identifier: GPL-2.0-or-later
// Link with draw.c to exercise the real batch locks and waiter count. No device needed.
#include "../src/render.c"
#include <assert.h>

static pthread_mutex_t queue = PTHREAD_MUTEX_INITIALIZER;
static pthread_barrier_t round_start;
static unsigned completed;

int d1_vk_enabled(void) { return 1; }
void gcn_translation_cache_start(void) {}

static void* present_once_per_round(void* arg) {
    for (unsigned i = 0; i < 500; ++i) {
        pthread_barrier_wait(&round_start);
        d1_render_present_lock();
        completed++;
        d1_draw_unlock();
    }
    return NULL;
}

static void test_handoff(void) {
    pthread_t thread;
    assert(!pthread_barrier_init(&round_start, NULL, 2));
    assert(!pthread_create(&thread, NULL, present_once_per_round, NULL));
    for (unsigned i = 0; i < 500; ++i) {
        d1_render_batch_resume();
        pthread_barrier_wait(&round_start);
        while (!d1_draw_has_waiters()) nanosleep(&(struct timespec){.tv_nsec = 10000}, NULL);
        switch (i % 3) {
        case 0:
            d1_render_batch_yield();
            break;
        case 1: // interrupt pause with no actual IRQ backpressure
            assert(d1_render_batch_pause());
            d1_render_batch_resume();
            break;
        case 2: // following command buffer starts with non-draw work
            d1_render_batch_end();
            d1_render_batch_begin();
            break;
        }
        // Protected by the draw mutex. One pause must suffice, regardless of scheduling.
        assert(g_render_batch_depth == 1 && completed == i + 1);
        d1_render_batch_end();
    }
    assert(!pthread_join(thread, NULL));
    pthread_barrier_destroy(&round_start);
}

enum { ROUNDS = 10000 };

static void* present(void* arg) {
    for (int i = 0; i < ROUNDS; ++i) {
        d1_render_present_lock();
        pthread_mutex_lock(&queue);
        completed++;
        if (i & 1) {  // submit failure: release queue before draw
            pthread_mutex_unlock(&queue);
            d1_draw_unlock();
        } else {  // success: queue stays locked until present returns
            d1_draw_unlock();
            pthread_mutex_unlock(&queue);
        }
    }
    return NULL;
}

static void* flush(void* arg) {
    for (int i = 0; i < ROUNDS; ++i) {
        d1_draw_batch_begin();
        pthread_mutex_lock(&queue);
        completed++;
        pthread_mutex_unlock(&queue);
        d1_draw_batch_end();
    }
    return NULL;
}

int main(void) {
    alarm(30);  // deadlock guard
    d1_render_batch_yield();  // outside a batch
    assert(!g_render_batch_depth);
    // Check that an early return only owes the draw unlock before starting
    // another thread that can legitimately take the gate during a yield.
    d1_render_present_lock();
    assert(!pthread_mutex_trylock(&g_present_gate));
    pthread_mutex_unlock(&g_present_gate);
    d1_draw_unlock();
    d1_render_enabled_flag = 1;
    d1_render_batch_begin();
    d1_render_batch_begin();
    assert(!d1_render_batch_pause() && g_render_batch_depth == 2);
    d1_render_batch_end();
    d1_render_batch_end();
    test_handoff();

    completed = 0;
    pthread_t a, b, c;
    assert(!pthread_create(&a, NULL, present, NULL));
    assert(!pthread_create(&b, NULL, present, NULL));
    assert(!pthread_create(&c, NULL, flush, NULL));
    for (int i = 0; i < ROUNDS; ++i) {
        d1_render_batch_resume();
        if (d1_draw_has_waiters()) d1_render_batch_yield();
        completed++;
        d1_render_batch_end();
    }
    assert(!pthread_join(a, NULL));
    assert(!pthread_join(b, NULL));
    assert(!pthread_join(c, NULL));
    assert(completed == 4 * ROUNDS && !d1_draw_has_waiters());
    puts("Frame pacing handoff OK");
}
