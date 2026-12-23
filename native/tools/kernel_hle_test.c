// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic unit tests for native/src/hle_kernel.c:
//   1. Coalescing direct-memory allocator (alloc, release, coalesce, reuse, partial release)
//   2. Shared memfd_create physical page aliasing across two virtual mappings
//   3. scePthreadOnce futex blocking under concurrency
//   4. Safe deferred cleanup on sceKernelDeleteSema / sceKernelDeleteEventFlag with active waiter
//   5. Generic sceKernelUsleep hook registration (d1_kernel_set_usleep_hook)
//   6. Real Linux thread priority mapping & CPU affinity intersection
#define _GNU_SOURCE
#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../src/hle_kernel.c"

int g_verbose;
Module g_modules[MAX_MODULES];
int g_num_modules;
void d1_log(const char* fmt, ...) { (void)fmt; }
int d1_vk_device_early(void) { return 0; }
int d1vk_dmem_back(u64 va, u64 len, int prot) { (void)va; (void)len; (void)prot; return 0; }
void d1_draw_note_cpu_write(u64 addr, u64 len) { (void)addr; (void)len; }
void d1_draw_note_unmap(u64 addr, u64 len) { (void)addr; (void)len; }
Module* d1_module_by_addr(u64 addr) { (void)addr; return NULL; }

static void test_dmem_alloc_release_coalesce_reuse(void) {
    const u64 MB = 1ull << 20;
    s64 a = -1, b = -1, c = -1, d = -1;
    assert(sceKernelAllocateDirectMemory(0, DMEM_SIZE, MB, 0x4000, 0, &a) == 0);
    assert(sceKernelAllocateDirectMemory(0, DMEM_SIZE, MB, 0x4000, 1, &b) == 0);
    assert(sceKernelAllocateDirectMemory(0, DMEM_SIZE, MB, 0x4000, 2, &c) == 0);
    assert(a == 0 && b == (s64)MB && c == (s64)(2 * MB));
    assert(d1_dmem_extent() == 3 * MB);

    int ty = -1;
    s64 rs = -1, re = -1;
    assert(sceKernelGetDirectMemoryType(b + 0x1000, &ty, &rs, &re) == 0);
    assert(ty == 1 && rs == b && re == b + (s64)MB);

    // Release middle block B, verify it's freed and reused on next 1 MiB allocation.
    assert(sceKernelReleaseDirectMemory(b, MB) == 0);
    assert(d1_dmem_extent() == 2 * MB);
    assert(sceKernelGetDirectMemoryType(b, &ty, &rs, &re) == KERR(BSD_ENOENT));
    assert(ndmem_free == 2);

    assert(sceKernelAllocateDirectMemory(0, DMEM_SIZE, MB, 0x4000, 3, &d) == 0);
    assert(d == b);
    assert(d1_dmem_extent() == 3 * MB);
    assert(ndmem_free == 1);

    // Release in out-of-order sequence: A, then C, then D (bridges A and C+tail).
    assert(sceKernelReleaseDirectMemory(a, MB) == 0);
    assert(sceKernelReleaseDirectMemory(c, MB) == 0);
    assert(ndmem_free == 2);
    assert(sceKernelReleaseDirectMemory(d, MB) == 0);
    assert(ndmem_free == 1);
    assert(dmem_free[0].start == 0 && dmem_free[0].end == DMEM_SIZE);
    assert(d1_dmem_extent() == 0);

    // Partial release splits both free list and dallocs cleanly.
    s64 big = -1;
    assert(sceKernelAllocateDirectMemory(0, DMEM_SIZE, 4 * MB, 2 * MB, 5, &big) == 0);
    assert(big == 0);
    assert(sceKernelReleaseDirectMemory((s64)MB, 2 * MB) == 0);
    assert(d1_dmem_extent() == 2 * MB);
    assert(sceKernelGetDirectMemoryType(0, &ty, &rs, &re) == 0 && ty == 5 && rs == 0 && re == (s64)MB);
    assert(sceKernelGetDirectMemoryType((s64)(3 * MB), &ty, &rs, &re) == 0 && ty == 5 && rs == (s64)(3 * MB) && re == (s64)(4 * MB));
    assert(sceKernelGetDirectMemoryType((s64)MB, &ty, &rs, &re) == KERR(BSD_ENOENT));

    s64 mid = -1;
    assert(sceKernelAllocateDirectMemory(0, DMEM_SIZE, 2 * MB, MB, 6, &mid) == 0);
    assert(mid == (s64)MB);
    assert(sceKernelReleaseDirectMemory(0, 4 * MB) == 0);
    assert(ndmem_free == 1 && dmem_free[0].start == 0 && dmem_free[0].end == DMEM_SIZE);
    assert(d1_dmem_extent() == 0);
}

static void test_dmem_memfd_aliasing(void) {
    const u64 sz = 256ull << 10; // 256 KiB
    s64 phys = -1;
    assert(sceKernelAllocateDirectMemory(0, DMEM_SIZE, sz, 0x4000, 0, &phys) == 0);

    void* va1 = NULL;
    void* va2 = NULL;
    assert(sceKernelMapDirectMemory(&va1, sz, 3 /* RW */, 0, phys, 0x4000) == 0);
    assert(sceKernelMapDirectMemory(&va2, sz, 3 /* RW */, 0, phys, 0x4000) == 0);
    assert(va1 != NULL && va2 != NULL && va1 != va2);
    assert(dmem_fd >= 0);
    assert(d1_mem_valid((u64)va1, sz) == 1);
    assert(d1_mem_valid((u64)va2, sz) == 1);

    volatile u64* p1 = (volatile u64*)va1;
    volatile u64* p2 = (volatile u64*)va2;
    p1[0] = 0xDEADBEEFCAFEBABEull;
    p1[4096] = 0x0123456789ABCDEFull;
    assert(p2[0] == 0xDEADBEEFCAFEBABEull);
    assert(p2[4096] == 0x0123456789ABCDEFull);

    p2[17] = 0x1122334455667788ull;
    assert(p1[17] == 0x1122334455667788ull);

    assert(sceKernelMunmap(va1, sz) == 0);
    assert(sceKernelMunmap(va2, sz) == 0);
    assert(d1_mem_valid((u64)va1, sz) == 0);
    assert(d1_mem_valid((u64)va2, sz) == 0);

    // Releasing punches a hole in memfd so re-mapping the physical range reads zero.
    assert(sceKernelReleaseDirectMemory(phys, sz) == 0);
    s64 phys2 = -1;
    assert(sceKernelAllocateDirectMemory(0, DMEM_SIZE, sz, 0x4000, 0, &phys2) == 0);
    assert(phys2 == phys);
    void* va3 = NULL;
    assert(sceKernelMapDirectMemory(&va3, sz, 3, 0, phys2, 0x4000) == 0);
    assert(((volatile u64*)va3)[0] == 0);
    assert(((volatile u64*)va3)[17] == 0);
    assert(sceKernelMunmap(va3, sz) == 0);
    assert(sceKernelReleaseDirectMemory(phys2, sz) == 0);
}

// ---- scePthreadOnce futex concurrency test ----
static int g_test_once = 0;
static atomic_int g_once_calls = 0;
static atomic_int g_once_done = 0;
static pthread_barrier_t g_once_barrier;

static void PS4_SYSV_ABI slow_once_init(void) {
    atomic_fetch_add(&g_once_calls, 1);
    us_sleep(30000); // 30 ms so contenders enter futex wait (state 3)
    atomic_store_explicit(&g_once_done, 1, memory_order_release);
}

static void* once_worker(void* arg) {
    (void)arg;
    pthread_barrier_wait(&g_once_barrier);
    assert(scePthreadOnce(&g_test_once, slow_once_init) == 0);
    assert(atomic_load_explicit(&g_once_done, memory_order_acquire) == 1);
    return NULL;
}

static void test_pthread_once_futex(void) {
    enum { N = 8 };
    pthread_t th[N];
    assert(pthread_barrier_init(&g_once_barrier, NULL, N) == 0);
    for (int i = 0; i < N; i++) assert(pthread_create(&th[i], NULL, once_worker, NULL) == 0);
    for (int i = 0; i < N; i++) assert(pthread_join(th[i], NULL) == 0);
    pthread_barrier_destroy(&g_once_barrier);
    assert(atomic_load(&g_once_calls) == 1);
    assert(g_test_once == 1);
    // Fast path after completion must not invoke slow_once_init again.
    assert(scePthreadOnce(&g_test_once, slow_once_init) == 0);
    assert(atomic_load(&g_once_calls) == 1);
}

// ---- Deferred resource cleanup on sema / event flag deletion while waiter is blocked ----
static void* sema_waiter(void* arg) {
    GSema* s = arg;
    s32 r = sceKernelWaitSema(s, 1, NULL);
    return (void*)(intptr_t)r;
}

static void* ef_waiter(void* arg) {
    GEventFlag* e = arg;
    u64 res = 0;
    s32 r = sceKernelWaitEventFlag(e, 1, 0, &res, NULL);
    return (void*)(intptr_t)r;
}

static void test_deferred_sync_delete(void) {
    GSema* s = NULL;
    assert(sceKernelCreateSema(&s, "del_test", 0, 0, 10, NULL) == 0);
    pthread_t t;
    assert(pthread_create(&t, NULL, sema_waiter, s) == 0);
    for (int i = 0; i < 1000; i++) {
        pthread_mutex_lock(&s->m);
        int w = s->waiters;
        pthread_mutex_unlock(&s->m);
        if (w == 1) break;
        us_sleep(500);
    }
    assert(sceKernelDeleteSema(s) == 0);
    void* ret = NULL;
    assert(pthread_join(t, &ret) == 0);
    assert((s32)(intptr_t)ret == KERR(BSD_ECANCELED));

    GEventFlag* e = NULL;
    assert(sceKernelCreateEventFlag(&e, "ef_del_test", 0, 0, NULL) == 0);
    assert(pthread_create(&t, NULL, ef_waiter, e) == 0);
    for (int i = 0; i < 1000; i++) {
        pthread_mutex_lock(&e->m);
        int w = e->waiters;
        pthread_mutex_unlock(&e->m);
        if (w == 1) break;
        us_sleep(500);
    }
    assert(sceKernelDeleteEventFlag(e) == 0);
    ret = NULL;
    assert(pthread_join(t, &ret) == 0);
    assert((s32)(intptr_t)ret == KERR(BSD_ECANCELED));
}

// ---- Generic sceKernelUsleep hook ----
static atomic_uint g_hook_last_us;
static atomic_int g_hook_calls;
static int test_usleep_cb(u64 caller, u32 us) {
    (void)caller;
    atomic_store(&g_hook_last_us, us);
    atomic_fetch_add(&g_hook_calls, 1);
    return 1; // handled, skip actual sleep
}

static void test_usleep_hook(void) {
    d1_kernel_set_usleep_hook(test_usleep_cb);
    assert(sceKernelUsleep(987654) == 0);
    assert(atomic_load(&g_hook_calls) == 1);
    assert(atomic_load(&g_hook_last_us) == 987654);
    d1_kernel_set_usleep_hook(NULL);
    assert(sceKernelUsleep(1) == 0);
    assert(atomic_load(&g_hook_calls) == 1);
}

// ---- Orbis priority mapping & CPU affinity ----
static void test_thread_sched(void) {
#ifndef _WIN32
    assert(orbis_prio_to_nice(100) == 0);
    assert(orbis_prio_to_nice(256) == 0);
    assert(orbis_prio_to_nice(767) == 19);
    assert(orbis_prio_to_nice(900) == 19);
    assert(orbis_prio_to_nice(512) > 0 && orbis_prio_to_nice(512) < 19);

    GThread self = {0};
    self.h = pthread_self();
    self.tid = (int)gettid();
    self.prio = 700;
    self.policy = 1;
    self.affinity = 0x7f;

    assert(scePthreadSetaffinity(&self, 1ull << 0) == 0);
    cpu_set_t got;
    CPU_ZERO(&got);
    assert(pthread_getaffinity_np(pthread_self(), sizeof got, &got) == 0);
    assert(CPU_COUNT(&got) == 1);
    assert(CPU_ISSET(g_host_cpus[0], &got));

    // Restore full allowed host CPU set.
    assert(scePthreadSetaffinity(&self, 0x7f) == 0);
    CPU_ZERO(&got);
    assert(pthread_getaffinity_np(pthread_self(), sizeof got, &got) == 0);
    assert(CPU_COUNT(&got) == g_num_host_cpus);
#endif
}

int main(void) {
    alarm(15);
    test_dmem_alloc_release_coalesce_reuse();
    test_dmem_memfd_aliasing();
    test_pthread_once_futex();
    test_deferred_sync_delete();
    test_usleep_hook();
    test_thread_sched();
    puts("kernel_hle_test: PASS");
    return 0;
}
