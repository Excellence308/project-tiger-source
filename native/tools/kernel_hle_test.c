// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic offline tests for HLE kernel thread cleanup and deferred sync destruction:
//   1. scePthreadOnce blocking under concurrency
//   2. Deferred resource cleanup on sceKernelDeleteSema / sem_destroy with active waiters
//   3. Deferred resource cleanup on sceKernelDeleteEventFlag with active waiters
//   4. Guest thread GThread cleanup (join, scePthreadExit, pre-detach, live-detach, late-detach)
//      and multi-pass SysV TLS key destructors running while cur_thread is still valid
#define _GNU_SOURCE
#ifdef NDEBUG
#error This standalone regression requires assertions; compile with -UNDEBUG.
#endif
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../src/hle_kernel.c"

int g_verbose;
Module g_modules[MAX_MODULES];
int g_num_modules;
void d1_log(const char* fmt, ...) { (void)fmt; }
Module* d1_module_by_addr(u64 addr) { (void)addr; return NULL; }
void d1_install_altstack(void) {}
Tcb* d1_tcb_create(void) {
    static _Thread_local Tcb fake_tcb;
    fake_tcb = (Tcb){.self = &fake_tcb};
    return &fake_tcb;
}
void d1_tcb_set(Tcb* tcb) { (void)tcb; }
Tcb* d1_tcb_get(void) { return NULL; }
u64 d1_call_guest(void* fn, u64 rdi, u64 rsi, u64 rdx) {
    (void)rsi; (void)rdx;
    typedef void* (*Entry)(void*);
    return (u64)(uintptr_t)((Entry)fn)((void*)(uintptr_t)rdi);
}

// ---- 1. scePthreadOnce blocking under concurrency ----
static int g_test_once;
static atomic_int g_once_calls;
static atomic_int g_once_done;
static pthread_barrier_t g_once_barrier;

static void PS4_SYSV_ABI slow_once_init(void) {
    atomic_fetch_add(&g_once_calls, 1);
    us_sleep(30000); // 30 ms so contenders enter wait state
    atomic_store_explicit(&g_once_done, 1, memory_order_release);
}

static void* once_worker(void* arg) {
    (void)arg;
    pthread_barrier_wait(&g_once_barrier);
    assert(scePthreadOnce(&g_test_once, slow_once_init) == 0);
    assert(atomic_load_explicit(&g_once_done, memory_order_acquire) == 1);
    return NULL;
}

static void test_pthread_once(void) {
    enum { N = 8 };
    pthread_t th[N];
    assert(pthread_barrier_init(&g_once_barrier, NULL, N) == 0);
    for (int i = 0; i < N; i++) assert(pthread_create(&th[i], NULL, once_worker, NULL) == 0);
    for (int i = 0; i < N; i++) assert(pthread_join(th[i], NULL) == 0);
    pthread_barrier_destroy(&g_once_barrier);
    assert(atomic_load(&g_once_calls) == 1);
    assert(g_test_once == 1);
    assert(scePthreadOnce(&g_test_once, slow_once_init) == 0);
    assert(atomic_load(&g_once_calls) == 1);
}

// ---- 2. Deferred semaphore cleanup while waited on ----
static void* sema_waiter(void* arg) {
    GSema* s = arg;
    s32 r = sceKernelWaitSema(s, 1, NULL);
    return (void*)(intptr_t)r;
}

static void* sema_timed_waiter(void* arg) {
    GSema* s = arg;
    u32 timeout = 5000000u; // 5 s; must be canceled immediately by delete
    s32 r = sceKernelWaitSema(s, 1, &timeout);
    return (void*)(intptr_t)r;
}

static void* posix_sem_waiter(void* arg) {
    GSema** sp = arg;
    int r = hle_sem_wait(sp);
    assert(r == -1 && *d1_guest_errno() == BSD_ECANCELED);
    return (void*)(intptr_t)r;
}

static void wait_sema_waiters(GSema* s, int want) {
    for (int i = 0; i < 2000; i++) {
        pthread_mutex_lock(&s->m);
        int w = s->waiters;
        pthread_mutex_unlock(&s->m);
        if (w == want) return;
        us_sleep(500);
    }
    assert(!"timed out waiting for semaphore waiters");
}

static void test_deferred_sema_delete(void) {
    // Zero waiters: delete frees immediately.
    GSema* s0 = NULL;
    assert(sceKernelCreateSema(&s0, "empty", 0, 0, 10, NULL) == 0);
    assert(sceKernelDeleteSema(s0) == 0);
    assert(sceKernelDeleteSema(NULL) == KERR(BSD_ESRCH));

    // Multiple untimed + timed waiters: all wake with BSD_ECANCELED; last waiter frees.
    GSema* s = NULL;
    assert(sceKernelCreateSema(&s, "multi_del", 0, 0, 10, NULL) == 0);
    pthread_t t[4];
    for (int i = 0; i < 3; i++) assert(pthread_create(&t[i], NULL, sema_waiter, s) == 0);
    assert(pthread_create(&t[3], NULL, sema_timed_waiter, s) == 0);
    wait_sema_waiters(s, 4);
    assert(sceKernelDeleteSema(s) == 0);
    for (int i = 0; i < 4; i++) {
        void* ret = NULL;
        assert(pthread_join(t[i], &ret) == 0);
        assert((s32)(intptr_t)ret == KERR(BSD_ECANCELED));
    }

    // POSIX sem_destroy while a waiter is blocked in sem_wait.
    GSema* ps = NULL;
    assert(hle_sem_init(&ps, 0, 0) == 0);
    pthread_t pt;
    assert(pthread_create(&pt, NULL, posix_sem_waiter, &ps) == 0);
    wait_sema_waiters(ps, 1);
    assert(hle_sem_destroy(&ps) == 0);
    assert(ps == NULL);
    void* pret = NULL;
    assert(pthread_join(pt, &pret) == 0);
    assert((int)(intptr_t)pret == -1);
}

// ---- 3. Deferred event-flag cleanup while waited on ----
static void* ef_waiter(void* arg) {
    GEventFlag* e = arg;
    u64 res = 0;
    s32 r = sceKernelWaitEventFlag(e, 1, 0, &res, NULL);
    return (void*)(intptr_t)r;
}

static void* ef_timed_waiter(void* arg) {
    GEventFlag* e = arg;
    u64 res = 0;
    u32 timeout = 5000000u;
    s32 r = sceKernelWaitEventFlag(e, 1, 0, &res, &timeout);
    return (void*)(intptr_t)r;
}

static void test_deferred_event_flag_delete(void) {
    GEventFlag* e0 = NULL;
    assert(sceKernelCreateEventFlag(&e0, "ef_empty", 0, 0, NULL) == 0);
    assert(sceKernelDeleteEventFlag(e0) == 0);
    assert(sceKernelDeleteEventFlag(NULL) == KERR(BSD_ESRCH));

    GEventFlag* e = NULL;
    assert(sceKernelCreateEventFlag(&e, "ef_multi_del", 0, 0, NULL) == 0);
    pthread_t t[3];
    assert(pthread_create(&t[0], NULL, ef_waiter, e) == 0);
    assert(pthread_create(&t[1], NULL, ef_waiter, e) == 0);
    assert(pthread_create(&t[2], NULL, ef_timed_waiter, e) == 0);
    for (int i = 0; i < 2000; i++) {
        pthread_mutex_lock(&e->m);
        int w = e->waiters;
        pthread_mutex_unlock(&e->m);
        if (w == 3) break;
        us_sleep(500);
    }
    assert(sceKernelDeleteEventFlag(e) == 0);
    for (int i = 0; i < 3; i++) {
        void* ret = NULL;
        assert(pthread_join(t[i], &ret) == 0);
        assert((s32)(intptr_t)ret == KERR(BSD_ECANCELED));
    }
}

// ---- 4. Guest thread cleanup and TLS key destructors ----
static u32 g_tls_key;
static atomic_int g_dtor_calls;
static atomic_int g_dtor_saw_self;
static atomic_int g_gate_release;
static atomic_int g_thread_entered;

static void PS4_SYSV_ABI test_tls_dtor(void* v) {
    if (scePthreadSelf() != NULL) atomic_fetch_add(&g_dtor_saw_self, 1);
    intptr_t step = (intptr_t)v;
    atomic_fetch_add(&g_dtor_calls, 1);
    // Re-arm once on step == 2 to verify multi-pass destructor iteration.
    if (step == 2) assert(scePthreadSetspecific(g_tls_key, (void*)(intptr_t)1) == 0);
}

static void* guest_return_worker(void* arg) {
    assert(scePthreadSetspecific(g_tls_key, arg) == 0);
    return (void*)(intptr_t)0x1234;
}

static void* guest_exit_worker(void* arg) {
    assert(scePthreadSetspecific(g_tls_key, arg) == 0);
    scePthreadExit((void*)(intptr_t)0x5678);
    return NULL;
}

static void* guest_gated_worker(void* arg) {
    assert(scePthreadSetspecific(g_tls_key, arg) == 0);
    atomic_store(&g_thread_entered, 1);
    while (!atomic_load(&g_gate_release)) us_sleep(500);
    return NULL;
}

static void wait_live_threads(int want) {
    for (int i = 0; i < 4000; i++) {
        if (atomic_load(&live_threads) == want) return;
        us_sleep(500);
    }
    assert(!"timed out waiting for guest thread cleanup");
}

static void test_guest_thread_cleanup(void) {
    assert(atomic_load(&live_threads) == 0);
    assert(scePthreadKeyCreate(&g_tls_key, test_tls_dtor) == 0);

    // Joinable thread returning normally (1-pass destructor).
    GThread* th = NULL;
    void* rv = NULL;
    assert(scePthreadCreate(&th, NULL, guest_return_worker, (void*)(intptr_t)1, "join_ret") == 0);
    assert(scePthreadJoin(th, &rv) == 0);
    assert((intptr_t)rv == 0x1234);
    assert(atomic_load(&live_threads) == 0);
    assert(atomic_load(&g_dtor_calls) == 1 && atomic_load(&g_dtor_saw_self) == 1);

    // Joinable thread exiting via scePthreadExit (2-pass destructor).
    assert(scePthreadCreate(&th, NULL, guest_exit_worker, (void*)(intptr_t)2, "join_exit") == 0);
    assert(scePthreadJoin(th, &rv) == 0);
    assert((intptr_t)rv == 0x5678);
    assert(atomic_load(&live_threads) == 0);
    assert(atomic_load(&g_dtor_calls) == 3 && atomic_load(&g_dtor_saw_self) == 3);

    // Pre-detached threads via attr: must run destructors and free GThread on exit.
    GAttr* attr = NULL;
    assert(scePthreadAttrInit(&attr) == 0);
    assert(scePthreadAttrSetdetachstate(&attr, 1) == 0);
    for (int i = 0; i < 8; i++)
        assert(scePthreadCreate(&th, &attr, guest_return_worker, (void*)(intptr_t)1, "pre_detach") == 0);
    assert(scePthreadAttrDestroy(&attr) == 0);
    wait_live_threads(0);
    assert(atomic_load(&g_dtor_calls) == 11 && atomic_load(&g_dtor_saw_self) == 11);

    // Joinable thread detached while running; second detach returns EINVAL.
    atomic_store(&g_thread_entered, 0);
    atomic_store(&g_gate_release, 0);
    assert(scePthreadCreate(&th, NULL, guest_gated_worker, (void*)(intptr_t)1, "live_detach") == 0);
    while (!atomic_load(&g_thread_entered)) us_sleep(500);
    assert(scePthreadDetach(th) == 0);
    assert(scePthreadDetach(th) == KERR(BSD_EINVAL));
    atomic_store(&g_gate_release, 1);
    wait_live_threads(0);
    assert(atomic_load(&g_dtor_calls) == 12 && atomic_load(&g_dtor_saw_self) == 12);

    // Joinable thread detached after it has already exited.
    atomic_store(&g_thread_entered, 0);
    atomic_store(&g_gate_release, 1);
    assert(scePthreadCreate(&th, NULL, guest_gated_worker, (void*)(intptr_t)1, "late_detach") == 0);
    for (int i = 0; i < 2000 && __atomic_load_n(&th->refs, __ATOMIC_ACQUIRE) != 1; i++) us_sleep(500);
    assert(__atomic_load_n(&th->refs, __ATOMIC_ACQUIRE) == 1);
    assert(atomic_load(&g_dtor_calls) == 13);
    assert(atomic_load(&live_threads) == 1);
    assert(scePthreadDetach(th) == 0);
    assert(atomic_load(&live_threads) == 0);

    assert(scePthreadKeyDelete(g_tls_key) == 0);
    assert(atomic_load(&g_tls_key_count) == 0);
}

int main(void) {
    alarm(15);
    test_pthread_once();
    test_deferred_sema_delete();
    test_deferred_event_flag_delete();
    test_guest_thread_cleanup();
    puts("kernel_hle_test: PASS");
    return 0;
}
