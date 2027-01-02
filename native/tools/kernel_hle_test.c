// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic offline tests for HLE kernel thread handles and deleted sync objects:
//   1. scePthreadOnce blocking under concurrency
//   2. sceKernelDeleteSema / sem_destroy: waiters get EACCES, later calls fail
//   3. sceKernelDeleteEventFlag: the same
//   4. Dead thread handles after join, scePthreadExit, pre-detach, live-detach, late-detach
//      and multi-pass SysV TLS key destructors running while cur_thread is still valid
//   5. The game's threads compute as on the PS4 (d1_guest_fp). With D1_EBOOT, the executable's own cloth solver too:
//      two points that all but touch stay where they are, and don't become NaN
//   6. A package file the game would refuse is kept by name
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
PS4_SYSV_ABI u64 d1_call_guest(void* fn, u64 rdi, u64 rsi, u64 rdx) {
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

// ---- 2. Semaphores deleted while waited on ----
static void* sema_waiter(void* arg) {
    GSema* s = arg;
    s32 r = sceKernelWaitSema(s, 1, NULL);
    return (void*)(intptr_t)r;
}

static void* sema_timed_waiter(void* arg) {
    GSema* s = arg;
    u32 timeout = 5000000u; // 5 s; delete must wake it at once
    s32 r = sceKernelWaitSema(s, 1, &timeout);
    return (void*)(intptr_t)r;
}

static void* posix_sem_waiter(void* arg) {
    GSema** sp = arg;
    int r = hle_sem_wait(sp);
    assert(r == -1 && *d1_guest_errno() == BSD_EACCES);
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

static void assert_sema_dead(GSema* s) {
    u32 us = 1000;
    assert(sceKernelWaitSema(s, 1, NULL) == KERR(BSD_ESRCH));
    assert(sceKernelWaitSema(s, 1, &us) == KERR(BSD_ESRCH));
    assert(sceKernelPollSema(s, 1) == KERR(BSD_ESRCH));
    assert(sceKernelSignalSema(s, 1) == KERR(BSD_ESRCH));
    assert(sceKernelDeleteSema(s) == KERR(BSD_ESRCH));
}

static void test_sema_delete(void) {
    // No waiters.
    GSema* s0 = NULL;
    assert(sceKernelCreateSema(&s0, "empty", 0, 0, 10, NULL) == 0);
    assert(sceKernelDeleteSema(s0) == 0);
    assert_sema_dead(s0);
    assert(sceKernelDeleteSema(NULL) == KERR(BSD_ESRCH));

    // Multiple untimed + timed waiters: all wake with EACCES.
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
        assert((s32)(intptr_t)ret == KERR(BSD_EACCES));
    }
    assert_sema_dead(s);

    // POSIX sem_destroy while a waiter is blocked in sem_wait.
    GSema* ps = NULL;
    assert(hle_sem_init(&ps, 0, 0) == 0);
    pthread_t pt;
    assert(pthread_create(&pt, NULL, posix_sem_waiter, &ps) == 0);
    wait_sema_waiters(ps, 1);
    assert(hle_sem_destroy(&ps) == 0);
    void* pret = NULL;
    assert(pthread_join(pt, &pret) == 0);
    assert((int)(intptr_t)pret == -1);
    struct timespec ts = {0, 0};
    int (PS4_SYSV_ABI *const calls[])(GSema**) = {hle_sem_post, hle_sem_wait, hle_sem_trywait, hle_sem_destroy};
    for (int i = 0; i < 4; i++) {
        *d1_guest_errno() = 0;
        assert(calls[i](&ps) == -1 && *d1_guest_errno() == BSD_EINVAL);
    }
    assert(hle_sem_timedwait(&ps, &ts) == -1 && *d1_guest_errno() == BSD_EINVAL);
}

// ---- 3. Event flags deleted while waited on ----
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

static void assert_ef_dead(GEventFlag* e) {
    u64 res = 0;
    assert(sceKernelWaitEventFlag(e, 1, 0, &res, NULL) == KERR(BSD_ESRCH));
    assert(sceKernelPollEventFlag(e, 1, 0, &res) == KERR(BSD_ESRCH));
    assert(sceKernelSetEventFlag(e, 1) == KERR(BSD_ESRCH));
    assert(sceKernelClearEventFlag(e, 0) == KERR(BSD_ESRCH));
    assert(sceKernelDeleteEventFlag(e) == KERR(BSD_ESRCH));
}

static void test_event_flag_delete(void) {
    GEventFlag* e0 = NULL;
    assert(sceKernelCreateEventFlag(&e0, "ef_empty", 0, 0, NULL) == 0);
    assert(sceKernelDeleteEventFlag(e0) == 0);
    assert_ef_dead(e0);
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
        assert((s32)(intptr_t)ret == KERR(BSD_EACCES));
    }
    assert_ef_dead(e);
}

// ---- 4. Guest thread handles and TLS key destructors ----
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

static void wait_exited(GThread* t) {
    for (int i = 0; i < 4000; i++) {
        pthread_mutex_lock(&threads_lock);
        int x = t->exited;
        pthread_mutex_unlock(&threads_lock);
        if (x) return;
        us_sleep(500);
    }
    assert(!"timed out waiting for a guest thread to end");
}

static void assert_thread_dead(GThread* t) {
    int v = 0;
    u64 mask = 0;
    s32 dead = KERR(BSD_ESRCH);
    assert(scePthreadJoin(t, NULL) == dead);
    assert(hle_pthread_join(t, NULL) == BSD_ESRCH);
    assert(scePthreadDetach(t) == dead);
    assert(scePthreadCancel(t) == dead);
    assert(scePthreadRename(t, "gone") == dead);
    assert(scePthreadSetprio(t, 1) == dead && scePthreadGetprio(t, &v) == dead);
    assert(scePthreadSetaffinity(t, 1) == dead && scePthreadGetaffinity(t, &mask) == dead);
    assert(scePthreadSetschedparam(t, 1, &v) == dead && scePthreadGetschedparam(t, &v, &v) == dead);
    assert(hle_pthread_setschedparam(t, 1, &v) == BSD_ESRCH);
}

static void test_guest_thread_handles(void) {
    assert(scePthreadKeyCreate(&g_tls_key, test_tls_dtor) == 0);

    // Joinable thread returning normally (1-pass destructor).
    GThread* th = NULL;
    void* rv = NULL;
    assert(scePthreadCreate(&th, NULL, guest_return_worker, (void*)(intptr_t)1, "join_ret") == 0);
    assert(scePthreadJoin(th, &rv) == 0);
    assert((intptr_t)rv == 0x1234);
    assert(atomic_load(&g_dtor_calls) == 1 && atomic_load(&g_dtor_saw_self) == 1);
    assert_thread_dead(th);

    // Joinable thread exiting via scePthreadExit (2-pass destructor).
    assert(scePthreadCreate(&th, NULL, guest_exit_worker, (void*)(intptr_t)2, "join_exit") == 0);
    assert(scePthreadJoin(th, &rv) == 0);
    assert((intptr_t)rv == 0x5678);
    assert(atomic_load(&g_dtor_calls) == 3 && atomic_load(&g_dtor_saw_self) == 3);
    assert_thread_dead(th);

    // Pre-detached threads via attr.
    GAttr* attr = NULL;
    GThread* pre[8];
    assert(scePthreadAttrInit(&attr) == 0);
    assert(scePthreadAttrSetdetachstate(&attr, 1) == 0);
    for (int i = 0; i < 8; i++)
        assert(scePthreadCreate(&pre[i], &attr, guest_return_worker, (void*)(intptr_t)1, "pre_detach") == 0);
    assert(scePthreadAttrDestroy(&attr) == 0);
    for (int i = 0; i < 8; i++) {
        wait_exited(pre[i]);
        assert_thread_dead(pre[i]);
    }
    assert(atomic_load(&g_dtor_calls) == 11 && atomic_load(&g_dtor_saw_self) == 11);

    // Joinable thread detached while running; join and a second detach return EINVAL.
    atomic_store(&g_thread_entered, 0);
    atomic_store(&g_gate_release, 0);
    assert(scePthreadCreate(&th, NULL, guest_gated_worker, (void*)(intptr_t)1, "live_detach") == 0);
    while (!atomic_load(&g_thread_entered)) us_sleep(500);
    assert(scePthreadDetach(th) == 0);
    assert(scePthreadDetach(th) == KERR(BSD_EINVAL));
    assert(scePthreadJoin(th, NULL) == KERR(BSD_EINVAL));
    assert(scePthreadRename(th, "running") == 0);
    atomic_store(&g_gate_release, 1);
    wait_exited(th);
    assert(atomic_load(&g_dtor_calls) == 12 && atomic_load(&g_dtor_saw_self) == 12);
    assert_thread_dead(th);

    // Joinable thread detached after it has ended: alive until then.
    assert(scePthreadCreate(&th, NULL, guest_gated_worker, (void*)(intptr_t)1, "late_detach") == 0);
    wait_exited(th);
    assert(atomic_load(&g_dtor_calls) == 13);
    assert(scePthreadRename(th, "ended") == 0 && scePthreadSetprio(th, 700) == 0);
    assert(scePthreadDetach(th) == 0);
    assert_thread_dead(th);

    assert(scePthreadKeyDelete(g_tls_key) == 0);
    assert(atomic_load(&g_tls_key_count) == 0);
}

// ---- 5. The floating point state the game's code runs with ----
// hclStandardLinkConstraintSet's loop over its links in build 56578: the length by reciprocal root, 0 where it is <= 0
enum { SOLVER = 0xCF4524, SOLVER_END = 0xCF45CA };
typedef PS4_SYSV_ABI void (*SolverFn)(const void* links, float (*pos)[4], const float (*mass)[4], int n);
static SolverFn g_solver;
static u32 g_worker_csr;
static u16 g_worker_x87;
static _Alignas(16) float g_points[2][4];

static void load_solver(const char* path) {
    static const u8 in[] = {0x53, 0x41, 0x56, 0x41, 0x57, 0x49, 0x89, 0xFE, 0x48, 0x89, 0xF3, 0x49, 0x89, 0xD7, 0x89, 0xC8};
    //                      push rbx; push r14; push r15; mov r14,rdi; mov rbx,rsi; mov r15,rdx; mov eax,ecx
    static const u8 out[] = {0x41, 0x5F, 0x41, 0x5E, 0x5B, 0xC3};
    u8* x = mmap(NULL, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(x != MAP_FAILED);
    FILE* f = fopen(path, "rb");
    assert(f);
    memcpy(x, in, sizeof in);
    assert(!fseek(f, 0x4000 + SOLVER, SEEK_SET) && fread(x + sizeof in, 1, SOLVER_END - SOLVER, f) == SOLVER_END - SOLVER);
    fclose(f);
    static const u8 first[] = {0x49, 0x8B, 0x4E, 0x20, 0x48, 0x83, 0xC1, 0x08};  // mov rcx,[r14+0x20]; add rcx,8
    assert(!memcmp(x + sizeof in, first, sizeof first));
    memcpy(x + sizeof in + SOLVER_END - SOLVER, out, sizeof out);
    g_solver = (SolverFn)(uintptr_t)x;
}
static void solve(void) {
    static const _Alignas(16) float mass[2][4] = {{0, 1}, {0, 1}};
    static const struct { u16 a, b; float rest, stiffness; } link = {0, 1, 0.05f, 0.5f};
    const void* links[5] = {[4] = &link};  // at +0x20
    memset(g_points, 0, sizeof g_points);
    g_points[1][0] = 1e-20f;  // its square is below a float's normal range
    if (g_solver) g_solver(links, g_points, mass, 1);
}
static void* fp_worker(void* arg) {
    g_worker_csr = _mm_getcsr();
    __asm__ volatile("fnstcw %0" : "=m"(g_worker_x87));
    volatile float tiny = 1e-39f, two = 2.0f, small = 2e-38f;
    assert(tiny == 0.0f && small / two / two == 0.0f);  // read as zero, and written as zero
    solve();
    return arg;
}
static void test_guest_fp(void) {
    const char* eboot = getenv("D1_EBOOT");
    if (eboot && *eboot) load_solver(eboot);
    else puts("kernel_hle_test: D1_EBOOT not set, the game's own solver isn't run");
    const u32 host = _mm_getcsr();
    GThread* th = NULL;
    assert(scePthreadCreate(&th, NULL, fp_worker, NULL, "fp") == 0 && scePthreadJoin(th, NULL) == 0);
    assert((g_worker_csr & ~0x3Fu) == 0x9FC0);  // but for the sticky flags of what it computed
    assert(g_worker_x87 == 0x037F);
    assert(_mm_getcsr() == host);  // the host's own threads keep theirs
    if (!g_solver) return;
    assert(g_points[0][0] == 0 && g_points[0][1] == 0 && g_points[1][0] == 1e-20f && g_points[1][1] == 0);
    solve();  // and here, with the host's
    assert(g_points[0][1] != g_points[0][1]);
}

// A package the game would refuse is kept by name, the first one; a good one and another file are not.
static void test_damaged_package(void) {
    _Alignas(8) u8 h[0x140] = {0x18, 0, 7, 0, 0x2C, 1, [0x20] = 3, [0xB4] = 1};
    FILE* f = tmpfile();
    assert(f && fwrite(h, sizeof h, 1, f) == 1 && !fflush(f));
    check_package("/app0/packages/good.pkg", fileno(f));
    assert(!*d1_bad_package());
    h[0xB6] = 1;  // more entries than a package can have
    rewind(f);
    assert(fwrite(h, sizeof h, 1, f) == 1 && !fflush(f));
    check_package("/app0/sku_config.txt", fileno(f));
    assert(!*d1_bad_package());
    check_package("/app0/packages/bad.pkg", fileno(f));
    check_package("/app0/packages/later.pkg", fileno(f));
    assert(!strcmp(d1_bad_package(), "bad.pkg"));
    fclose(f);
}

int main(void) {
#ifndef _WIN32
    alarm(15);
#endif
    test_pthread_once();
    test_sema_delete();
    test_event_flag_delete();
    test_guest_thread_handles();
    test_guest_fp();
    test_damaged_package();
    puts("kernel_hle_test: PASS");
    return 0;
}
