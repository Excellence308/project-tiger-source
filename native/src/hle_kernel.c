// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: minimal libkernel / libScePosix implementation on top of Linux.
// Functions marked HLE(lib[, ps4name]) are bound to the game's imports by gen_hle.py.
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <setjmp.h>
#ifdef _WIN32
// The CRT's longjmp unwinds through the Windows function tables and fails (0xC00000FF) on the game's
// frames, which have none; the compiler's own pair just restores sp and fp.
#undef setjmp
#undef longjmp
#define setjmp(b) __builtin_setjmp((void**)(b))
#define longjmp(b, v) __builtin_longjmp((void**)(b), 1)
#endif
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#ifndef _WIN32
#include <sys/prctl.h>
#include <sys/resource.h>
#endif
#ifdef __linux__
#include <linux/falloc.h>
#include <linux/futex.h>
#include <linux/memfd.h>
#endif
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include <x86intrin.h>

#include "d1.h"
#include "render_int.h"

void d1_install_altstack(void);

// ==========================================================================================
// errno
static __thread int guest_errno;
int* d1_guest_errno(void) { return &guest_errno; }

int d1_errno_to_bsd(int e) {
    switch (e) {
    case 0: return 0;
    case EDEADLK: return BSD_EDEADLK;
    case EAGAIN: return BSD_EAGAIN;
    case ETIMEDOUT: return BSD_ETIMEDOUT;
    case ENOTEMPTY: return BSD_ENOTEMPTY;
    case ENOSYS: return BSD_ENOSYS;
    case ECANCELED: return BSD_ECANCELED;
    default: return e < 35 ? e : BSD_EINVAL; // 1..34 match between Linux and FreeBSD
    }
}
static s32 kerr_errno(int e) { return KERR(d1_errno_to_bsd(e)); }
static int posix_fail(int e) { guest_errno = d1_errno_to_bsd(e); return -1; }

HLE(libkernel, __error)
int* hle___error(void) { return &guest_errno; }

// ==========================================================================================
// misc process
HLE(libkernel, __stack_chk_guard)
u64 hle_stack_chk_guard = 0x1d1e5a5c0ffee000ull;

HLE(libkernel, __progname)
const char* hle_progname = "eboot.bin";

HLE(libkernel, __stack_chk_fail)
void hle_stack_chk_fail(void) {
    d1_log("[hle] __stack_chk_fail: the game detected stack corruption");
    d1_exit_summary(134);
}

void* g_heap_api;
HLE(libkernel)
void _sceKernelRtldSetApplicationHeapAPI(void* api) { TRACE(); g_heap_api = api; }

HLE(libkernel)
void* sceKernelGetProcParam(void) { TRACE(); return (void*)g_procparam; }

HLE(libkernel, _exit)
void hle__exit(int code) {
    d1_log("[hle] _exit(%d)", code);
    d1_exit_summary(code);
}

HLE(libkernel)
s32 sceKernelDebugRaiseException(u32 code, u32 arg) {
    d1_log("[hle] sceKernelDebugRaiseException(0x%x, 0x%x): the game raised a fatal error", code, arg);
    d1_exit_summary(134);
}
HLE(libkernel)
s32 sceKernelDebugRaiseExceptionOnReleaseMode(u32 code, u32 arg) {
    d1_log("[hle] sceKernelDebugRaiseExceptionOnReleaseMode(0x%x, 0x%x)", code, arg);
    d1_exit_summary(134);
}

HLE(libkernel, getpid)
int hle_getpid(void) { TRACE(); return getpid(); }
HLE(libkernel, getpagesize)
int hle_getpagesize(void) { return 16384; }
HLE(libkernel, sched_yield)
int hle_sched_yield(void) { sched_yield(); return 0; }
HLE(libkernel, signal)
void* hle_signal(int sig, void* fn) { TRACE(); (void)sig; (void)fn; return NULL; }
HLE(libkernel, sigprocmask)
int hle_sigprocmask(int how, const void* set, void* old) {
    TRACE(); (void)how; (void)set;
    if (old) memset(old, 0, 16);
    return 0;
}
HLE(libkernel, _sigprocmask)
int hle__sigprocmask(int how, const void* set, void* old) { return hle_sigprocmask(how, set, old); }
HLE(libkernel, sigfillset)
int hle_sigfillset(void* set) { memset(set, 0xff, 16); return 0; }
HLE(libkernel, sysctl)
int hle_sysctl(const int* mib, u32 len, void* old, size_t* oldlen, const void* nw, size_t nwlen) {
    (void)nw; (void)nwlen;
    // hw.pagesize, kern.usrstack, hw.ncpu and friends
    if (len >= 2 && mib[0] == 6 && mib[1] == 7 && old && oldlen && *oldlen >= 4) { // hw.pagesize
        *(int*)old = 16384; *oldlen = 4; return 0;
    }
    if (len >= 2 && mib[0] == 6 && mib[1] == 3 && old && oldlen && *oldlen >= 4) { // hw.ncpu
        *(int*)old = 7; *oldlen = 4; return 0;
    }
    d1_log("[hle] sysctl({%d,%d,%d,%d}, len %u) not handled", len > 0 ? mib[0] : -1,
           len > 1 ? mib[1] : -1, len > 2 ? mib[2] : -1, len > 3 ? mib[3] : -1, len);
    return posix_fail(ENOENT);
}
HLE(libkernel, getrusage)
int hle_getrusage(int who, void* ru) { (void)who; memset(ru, 0, 144); return 0; }

// ==========================================================================================
// module info
typedef struct { u64 address; u32 size; s32 prot; } SegInfo;
typedef struct {
    u64 st_size; char name[256]; s32 id; u32 tls_index; u64 tls_init_addr; u32 tls_init_size;
    u32 tls_size; u32 tls_offset; u32 tls_align; u64 init_proc_addr; u64 fini_proc_addr;
    u64 reserved1, reserved2; u64 eh_frame_hdr_addr; u64 eh_frame_addr; u32 eh_frame_hdr_size;
    u32 eh_frame_size; SegInfo segments[4]; u32 segment_count;
} ModuleInfoEx;
typedef struct { u64 st_size; char name[256]; SegInfo segments[4]; u32 num_segments; u8 fingerprint[20]; } ModuleInfo;

static void fill_info_ex(Module* m, ModuleInfoEx* info) {
    memset(info, 0, sizeof *info);
    info->st_size = sizeof *info;
    snprintf(info->name, sizeof info->name, "%s", m->name);
    info->id = m->id;
    info->tls_index = m->tls_modid;
    info->tls_init_addr = m->tls_vaddr ? m->base + m->tls_vaddr : 0;
    info->tls_init_size = m->tls_filesz;
    info->tls_size = m->tls_memsz;
    info->tls_offset = m->tls_offset;
    info->tls_align = m->tls_align;
    info->init_proc_addr = m->init_addr;
    info->fini_proc_addr = m->fini_addr;
    info->eh_frame_hdr_addr = m->eh_hdr;
    info->eh_frame_hdr_size = m->eh_hdr_size;
    for (int i = 0; i < m->nsegs; i++) {
        info->segments[i].address = m->segs[i].addr;
        info->segments[i].size = m->segs[i].size;
        info->segments[i].prot = m->segs[i].prot;
    }
    info->segment_count = m->nsegs;
}

HLE(libkernel)
s32 sceKernelGetModuleInfoFromAddr(u64 addr, s32 flags, ModuleInfoEx* info) {
    TRACE(); (void)flags;
    Module* m = d1_module_by_addr(addr);
    if (!m) return KERR(BSD_ESRCH);
    fill_info_ex(m, info);
    return 0;
}
HLE(libkernel)
s32 sceKernelGetModuleList(s32* list, u64 num, u64* actual) {
    TRACE();
    u64 n = 0;
    for (int i = 0; i < g_num_modules && n < num; i++) list[n++] = g_modules[i].id;
    *actual = n;
    return 0;
}
HLE(libkernel)
s32 sceKernelGetModuleInfo(s32 handle, ModuleInfo* info) {
    TRACE();
    if (handle < 0 || handle >= g_num_modules) return KERR(BSD_ESRCH);
    Module* m = &g_modules[handle];
    memset(info, 0, sizeof *info);
    info->st_size = sizeof *info;
    snprintf(info->name, sizeof info->name, "%s", m->name);
    for (int i = 0; i < m->nsegs; i++) {
        info->segments[i].address = m->segs[i].addr;
        info->segments[i].size = m->segs[i].size;
        info->segments[i].prot = m->segs[i].prot;
    }
    info->num_segments = m->nsegs;
    return 0;
}

// ==========================================================================================
// time
static int map_clock(int id) {
    switch (id) {
    case 0: case 9: case 10: case 13: return CLOCK_REALTIME;
    case 4: case 5: case 7: case 8: case 11: case 12: return CLOCK_MONOTONIC;
    case 14: return CLOCK_THREAD_CPUTIME_ID;
    case 1: case 2: case 15: return CLOCK_PROCESS_CPUTIME_ID;
    default: return -1;
    }
}
HLE(libkernel, clock_gettime)
int hle_clock_gettime(int id, struct timespec* ts) {
    int c = map_clock(id);
    if (c < 0) return posix_fail(EINVAL);
    clock_gettime(c, ts);
    return 0;
}
HLE(libScePosix, clock_gettime)
int hle_posix_clock_gettime(int id, struct timespec* ts) { return hle_clock_gettime(id, ts); }
HLE(libkernel)
s32 sceKernelClockGettime(int id, struct timespec* ts) {
    int c = map_clock(id);
    if (c < 0) return KERR(BSD_EINVAL);
    clock_gettime(c, ts);
    return 0;
}
HLE(libkernel, gettimeofday)
int hle_gettimeofday(struct timeval* tv, void* tz) { (void)tz; gettimeofday(tv, NULL); return 0; }
HLE(libScePosix, gettimeofday)
int hle_posix_gettimeofday(struct timeval* tv, void* tz) { return hle_gettimeofday(tv, tz); }
HLE(libkernel)
s32 sceKernelGettimeofday(struct timeval* tv) { gettimeofday(tv, NULL); return 0; }
HLE(libkernel)
s32 sceKernelGettimezone(void* tz) { if (tz) memset(tz, 0, 8); return 0; }

static struct timespec proc_start;
HLE(libkernel)
u64 sceKernelGetProcessTime(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u64)(t.tv_sec - proc_start.tv_sec) * 1000000ull + (t.tv_nsec - proc_start.tv_nsec) / 1000;
}
// D1_WAIT_STATS=1: time blocked in HLE waits, summed per call site (guest return address) and per thread name,
// logged with the other stats (d1_kernel_wait_stats).
typedef struct { u64 ra; const char* what; char thr[20]; u64 ns, n; } WsSite;
static WsSite g_ws[256], g_wst[48];
static pthread_mutex_t g_ws_m = PTHREAD_MUTEX_INITIALIZER;
static int g_ws_on = -1;
u64 d1_ws_now(void) {
    if (g_ws_on < 0) { const char* e = getenv("D1_WAIT_STATS"); g_ws_on = e && *e == '1'; }
    if (!g_ws_on) return 0;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u64)t.tv_sec * 1000000000ull + t.tv_nsec;
}
void d1_ws_add(const char* what, u64 ra, u64 t0) {
    if (!t0) return;
    u64 ns = d1_ws_now() - t0;
    const char* tn = d1_thread_name();
    pthread_mutex_lock(&g_ws_m);
    for (int i = 0; i < 256; i++)
        if (!g_ws[i].ra || (g_ws[i].ra == ra && !strncmp(g_ws[i].thr, tn, 19))) { g_ws[i].ra = ra; g_ws[i].what = what; snprintf(g_ws[i].thr, 20, "%s", tn); g_ws[i].ns += ns; g_ws[i].n++; break; }
    for (int i = 0; i < 48; i++)
        if (!g_wst[i].what || !strncmp(g_wst[i].thr, tn, 19)) { g_wst[i].what = "thread"; snprintf(g_wst[i].thr, 20, "%s", tn); g_wst[i].ns += ns; g_wst[i].n++; break; }
    pthread_mutex_unlock(&g_ws_m);
}
#define WS(what, expr) ({ u64 _t = d1_ws_now(); __typeof__(expr) _r = (expr); d1_ws_add(what, (u64)__builtin_return_address(0), _t); _r; })
static void ws_report(void) {
    if (g_ws_on <= 0) return;
    pthread_mutex_lock(&g_ws_m);
    WsSite* t = g_ws;
    for (int k = 0; k < 10; k++) {
        int b = -1;
        for (int i = 0; i < 256; i++) if (t[i].n && (b < 0 || t[i].ns > t[b].ns)) b = i;
        if (b < 0) break;
        Module* m = d1_module_by_addr(t[b].ra);
        d1_log("[waitsite] %s from %s+0x%lx (%s): %.1f ms total, %llu calls, %.3f ms avg", t[b].what, m ? m->name : "?",
               (unsigned long)(m ? t[b].ra - m->base : t[b].ra), t[b].thr, t[b].ns / 1e6, (unsigned long long)t[b].n, t[b].ns / 1e6 / t[b].n);
        t[b].n = 0; t[b].ns = 0;
    }
    for (int i = 0; i < 256; i++) t[i].n = t[i].ns = 0;
    for (int i = 0; i < 48; i++) if (g_wst[i].n) {
        d1_log("[waitthread] %s: %.1f ms blocked, %llu waits", g_wst[i].thr, g_wst[i].ns / 1e6, (unsigned long long)g_wst[i].n);
        g_wst[i].n = g_wst[i].ns = 0;
    }
    pthread_mutex_unlock(&g_ws_m);
}

HLE(libkernel)
u64 sceKernelReadTsc(void) { return __rdtsc(); }
HLE(libkernel)
u64 sceKernelGetTscFrequency(void) { TRACE(); return d1_tsc_freq(); }

static _Atomic(D1UsleepHook) g_usleep_hook;
static _Atomic int g_usleep_hook_set;

void d1_kernel_set_usleep_hook(D1UsleepHook fn) {
    atomic_store_explicit(&g_usleep_hook, fn, memory_order_release);
    atomic_store_explicit(&g_usleep_hook_set, 1, memory_order_release);
}

#ifdef __linux__
extern int d1_submit_sleep(u64 caller, u32 us) __attribute__((weak));
#endif

static void us_sleep(u32 us) { struct timespec ts = {us / 1000000, (long)(us % 1000000) * 1000}; nanosleep(&ts, NULL); }
HLE(libkernel)
s32 sceKernelUsleep(u32 us) {
    u64 start = d1_ws_now(), caller = (u64)__builtin_return_address(0);
    D1UsleepHook hook = atomic_load_explicit(&g_usleep_hook, memory_order_acquire);
#ifdef __linux__
    if (!hook && !atomic_load_explicit(&g_usleep_hook_set, memory_order_acquire))
        hook = d1_submit_sleep;
#endif
    if (!hook || !hook(caller, us))
        us_sleep(us);
    d1_ws_add("sceKernelUsleep", caller, start);
    return 0;
}
HLE(libScePosix, usleep)
int hle_posix_usleep(u32 us) { WS("usleep", (us_sleep(us), 0)); return 0; }
HLE(libkernel)
s32 sceKernelSleep(u32 s) { sleep(s); return 0; }
HLE(libkernel, nanosleep)
int hle_nanosleep(const struct timespec* rq, struct timespec* rm) {
    return WS("nanosleep", nanosleep(rq, rm)) ? posix_fail(errno) : 0;
}

static void abs_after_us(clockid_t c, u64 us, struct timespec* ts) {
    clock_gettime(c, ts);
    ts->tv_sec += us / 1000000;
    ts->tv_nsec += (us % 1000000) * 1000;
    if (ts->tv_nsec >= 1000000000) { ts->tv_sec++; ts->tv_nsec -= 1000000000; }
}

// ==========================================================================================
// threads
struct GThread {
    pthread_t h;
    void* (*entry)(void*);
    void* arg;
    Tcb* tcb;
    char name[32];
    void* ret;
    jmp_buf exit_jb;
    int prio;
    int policy;
    u64 affinity;
    int tid;
};
static __thread GThread* cur_thread;

typedef struct { u64 stacksize; int detach; int prio; int policy; int inherit; u64 affinity; } GAttr;

#ifndef _WIN32
// Snapshot the host process's initial allowed CPU set so Orbis 7-core masks (bits 0..6) map
// cleanly onto any host core count or cgroup/taskset restriction.
static cpu_set_t g_host_cpuset;
static int g_host_cpus[CPU_SETSIZE];
static int g_num_host_cpus;
static pthread_once_t g_host_cpu_once = PTHREAD_ONCE_INIT;

static void host_cpus_init(void) {
    CPU_ZERO(&g_host_cpuset);
    if (sched_getaffinity(0, sizeof g_host_cpuset, &g_host_cpuset) == 0) {
        for (int i = 0; i < CPU_SETSIZE; i++) {
            if (CPU_ISSET(i, &g_host_cpuset))
                g_host_cpus[g_num_host_cpus++] = i;
        }
    }
    if (g_num_host_cpus == 0) {
        long n = sysconf(_SC_NPROCESSORS_ONLN);
        if (n < 1) n = 1;
        if (n > CPU_SETSIZE) n = CPU_SETSIZE;
        for (int i = 0; i < (int)n; i++) {
            CPU_SET(i, &g_host_cpuset);
            g_host_cpus[g_num_host_cpus++] = i;
        }
    }
}

static int orbis_prio_to_nice(int prio) {
    if (prio < 256) prio = 256;
    if (prio > 767) prio = 767;
    return (prio - 256) * 19 / (767 - 256);
}

static void apply_thread_prio(GThread* t) {
    if (!t) return;
    int prio = __atomic_load_n(&t->prio, __ATOMIC_ACQUIRE);
    int policy = __atomic_load_n(&t->policy, __ATOMIC_ACQUIRE);
    int tid = __atomic_load_n(&t->tid, __ATOMIC_ACQUIRE);
    if (tid <= 0) return;
    // Try realtime scheduling only when explicitly requested and permitted; otherwise fall back
    // to unprivileged nice values 0..19 (lower Orbis prio = higher priority).
    if (policy == 3 /* SCHED_RR */) {
        int lo = sched_get_priority_min(SCHED_RR), hi = sched_get_priority_max(SCHED_RR);
        if (lo >= 0 && hi >= lo) {
            int p = prio < 256 ? 256 : prio > 767 ? 767 : prio;
            struct sched_param sp = {.sched_priority = hi - (p - 256) * (hi - lo) / (767 - 256)};
            if (pthread_setschedparam(t->h, SCHED_RR, &sp) == 0) return;
        }
    }
    (void)setpriority(PRIO_PROCESS, (id_t)tid, orbis_prio_to_nice(prio));
}

static void apply_thread_affinity(GThread* t) {
    if (!t) return;
    pthread_once(&g_host_cpu_once, host_cpus_init);
    if (g_num_host_cpus <= 0) return;
    u64 mask = __atomic_load_n(&t->affinity, __ATOMIC_ACQUIRE) & 0x7full;
    cpu_set_t cs;
    if (mask == 0 || mask == 0x7full) {
        cs = g_host_cpuset;
    } else {
        CPU_ZERO(&cs);
        for (int b = 0; b < 7; b++) {
            if (mask & (1ull << b))
                CPU_SET(g_host_cpus[b % g_num_host_cpus], &cs);
        }
        if (CPU_COUNT(&cs) == 0) cs = g_host_cpuset;
    }
    (void)pthread_setaffinity_np(t->h, sizeof cs, &cs);
}
#else
static void apply_thread_prio(GThread* t) { (void)t; }
static void apply_thread_affinity(GThread* t) { (void)t; }
#endif

GThread* d1_thread_adopt_main(const char* name) {
    GThread* t = calloc(1, sizeof *t);
    t->h = pthread_self();
    t->prio = 700;
    t->policy = 1;
    t->affinity = 0x7f;
    t->tid = (int)gettid();
    snprintf(t->name, sizeof t->name, "%s", name);
    Tcb* tcb = d1_tcb_get();
    t->tcb = tcb;
    tcb->thread = t;
    cur_thread = t;
    pthread_setname_np(pthread_self(), "Game:Main");
#ifndef _WIN32
    pthread_once(&g_host_cpu_once, host_cpus_init);
    prctl(PR_SET_TIMERSLACK, 1, 0, 0, 0);
#endif
    clock_gettime(CLOCK_MONOTONIC, &proc_start);
    return t;
}

static void* thread_trampoline(void* p) {
    GThread* t = p;
    cur_thread = t;
    __atomic_store_n(&t->tid, (int)gettid(), __ATOMIC_RELEASE);
    d1_install_altstack();
    t->tcb = d1_tcb_create();
    t->tcb->thread = t;
    d1_tcb_set(t->tcb);
    char nm[16];
    snprintf(nm, sizeof nm, "%s", t->name);
    pthread_setname_np(pthread_self(), nm);
#ifndef _WIN32
    prctl(PR_SET_TIMERSLACK, 1, 0, 0, 0);
#endif
    apply_thread_affinity(t);
    apply_thread_prio(t);
    if (!setjmp(t->exit_jb)) t->ret = (void*)d1_call_guest((void*)t->entry, (u64)t->arg, 0, 0);
    return t->ret;
}

static atomic_int thread_count;
const char* d1_thread_name(void) { return cur_thread ? cur_thread->name : "(host thread)"; }
int d1_thread_count(void) { return atomic_load(&thread_count); }

static int create_thread(GThread** out, GAttr** attrp, void* entry, void* arg, const char* name) {
    GAttr* a = attrp ? *attrp : NULL;
    GThread* t = calloc(1, sizeof *t);
    t->entry = entry;
    t->arg = arg;
    t->prio = a ? a->prio : 700;
    t->policy = a && a->policy ? a->policy : 1;
    t->affinity = (a && a->affinity) ? a->affinity : 0x7f;
    snprintf(t->name, sizeof t->name, "%s", name ? name : "GuestThread");
    pthread_attr_t ha;
    pthread_attr_init(&ha);
    u64 stack = a && a->stacksize ? a->stacksize : (1u << 20);
    if (stack < (2u << 20)) stack = 2u << 20; // host code runs on guest stacks too
    pthread_attr_setstacksize(&ha, stack);
    if (a && a->detach) pthread_attr_setdetachstate(&ha, PTHREAD_CREATE_DETACHED);
    int r = pthread_create(&t->h, &ha, thread_trampoline, t);
    pthread_attr_destroy(&ha);
    if (r) { free(t); return r; }
    *out = t;
    int n = atomic_fetch_add(&thread_count, 1) + 1;
    if (g_verbose >= 1) d1_log("[thread] #%d \"%s\" created (stack %lu KiB)", n, t->name, stack >> 10);
    return 0;
}

HLE(libkernel)
s32 scePthreadCreate(GThread** out, GAttr** attr, void* entry, void* arg, const char* name) {
    int r = create_thread(out, attr, entry, arg, name);
    return r ? kerr_errno(r) : 0;
}
HLE(libScePosix, pthread_create)
int hle_pthread_create(GThread** out, GAttr** attr, void* entry, void* arg) {
    return d1_errno_to_bsd(create_thread(out, attr, entry, arg, NULL));
}
HLE(libkernel)
GThread* scePthreadSelf(void) { return cur_thread; }
HLE(libScePosix, pthread_self)
GThread* hle_pthread_self(void) { return cur_thread; }
HLE(libkernel)
int scePthreadEqual(GThread* a, GThread* b) { return a == b; }
HLE(libkernel)
s32 scePthreadJoin(GThread* t, void** ret) {
    int r = pthread_join(t->h, NULL);
    if (r) return kerr_errno(r);
    if (ret) *ret = t->ret;
    return 0;
}
HLE(libScePosix, pthread_join)
int hle_pthread_join(GThread* t, void** ret) {
    s32 r = scePthreadJoin(t, ret);
    return r ? (r & 0xffff) : 0;
}
HLE(libkernel)
s32 scePthreadDetach(GThread* t) { return pthread_detach(t->h) ? KERR(BSD_EINVAL) : 0; }
HLE(libkernel)
void scePthreadExit(void* ret) {
    GThread* t = cur_thread;
    t->ret = ret;
    longjmp(t->exit_jb, 1);
}
HLE(libkernel)
s32 scePthreadCancel(GThread* t) { d1_log("[hle] scePthreadCancel(%s) ignored", t ? t->name : "?"); return 0; }
HLE(libkernel)
s32 scePthreadYield(void) { sched_yield(); return 0; }
HLE(libkernel)
s32 scePthreadGetthreadid(void) { return (s32)gettid(); }
HLE(libkernel)
s32 scePthreadRename(GThread* t, const char* name) {
    if (!t || !name) return KERR(BSD_EINVAL);
    snprintf(t->name, sizeof t->name, "%s", name);
    char nm[16];
    snprintf(nm, sizeof nm, "%s", name);
    pthread_setname_np(t->h, nm);
    return 0;
}
HLE(libkernel)
s32 scePthreadSetprio(GThread* t, int prio) {
    if (t) {
        __atomic_store_n(&t->prio, prio, __ATOMIC_RELEASE);
        apply_thread_prio(t);
    }
    return 0;
}
HLE(libkernel)
s32 scePthreadGetprio(GThread* t, int* prio) { *prio = t ? __atomic_load_n(&t->prio, __ATOMIC_ACQUIRE) : 700; return 0; }
HLE(libkernel)
s32 scePthreadSetaffinity(GThread* t, u64 mask) {
    if (t) {
        __atomic_store_n(&t->affinity, mask, __ATOMIC_RELEASE);
        apply_thread_affinity(t);
    }
    return 0;
}
HLE(libkernel)
s32 scePthreadGetaffinity(GThread* t, u64* mask) {
    u64 m = t ? __atomic_load_n(&t->affinity, __ATOMIC_ACQUIRE) : 0;
    *mask = m ? m : 0x7f;
    return 0;
}
HLE(libkernel)
s32 scePthreadSetschedparam(GThread* t, int policy, const int* param) {
    if (t) {
        __atomic_store_n(&t->policy, policy, __ATOMIC_RELEASE);
        if (param) __atomic_store_n(&t->prio, *param, __ATOMIC_RELEASE);
        apply_thread_prio(t);
    }
    return 0;
}
HLE(libScePosix, pthread_setschedparam)
int hle_pthread_setschedparam(GThread* t, int policy, const int* param) { scePthreadSetschedparam(t, policy, param); return 0; }
HLE(libkernel)
s32 scePthreadGetschedparam(GThread* t, int* policy, int* param) {
    if (policy) *policy = t ? __atomic_load_n(&t->policy, __ATOMIC_ACQUIRE) : 1;
    if (param) *param = t ? __atomic_load_n(&t->prio, __ATOMIC_ACQUIRE) : 700;
    return 0;
}

// thread attributes
static GAttr* attr_new(void) {
    GAttr* a = calloc(1, sizeof *a);
    a->prio = 700;
    a->policy = 1;
    a->affinity = 0x7f;
    a->stacksize = 1u << 20;
    return a;
}
HLE(libkernel)
s32 scePthreadAttrInit(GAttr** a) { *a = attr_new(); return 0; }
HLE(libScePosix, pthread_attr_init)
int hle_pthread_attr_init(GAttr** a) { *a = attr_new(); return 0; }
HLE(libkernel)
s32 scePthreadAttrDestroy(GAttr** a) { free(*a); *a = NULL; return 0; }
HLE(libkernel)
s32 scePthreadAttrSetstacksize(GAttr** a, u64 s) { (*a)->stacksize = s; return 0; }
HLE(libkernel)
s32 scePthreadAttrSetdetachstate(GAttr** a, int d) { (*a)->detach = d; return 0; }
HLE(libScePosix, pthread_attr_setdetachstate)
int hle_pthread_attr_setdetachstate(GAttr** a, int d) { (*a)->detach = d; return 0; }
HLE(libkernel)
s32 scePthreadAttrSetinheritsched(GAttr** a, int i) { (*a)->inherit = i; return 0; }
HLE(libkernel)
s32 scePthreadAttrSetschedpolicy(GAttr** a, int p) { (*a)->policy = p; return 0; }
HLE(libkernel)
s32 scePthreadAttrSetschedparam(GAttr** a, const int* p) { if (p) (*a)->prio = *p; return 0; }
HLE(libkernel)
s32 scePthreadAttrGetschedparam(GAttr** a, int* p) { *p = (*a)->prio; return 0; }
HLE(libkernel)
s32 scePthreadAttrSetaffinity(GAttr** a, u64 m) { (*a)->affinity = m; return 0; }

// ==========================================================================================
// mutexes
typedef struct { pthread_mutex_t m; int type; char name[32]; } GMutex;
typedef struct { int type; int protocol; } GMutexAttr;
static pthread_mutex_t lazy_lock = PTHREAD_MUTEX_INITIALIZER;

static GMutex* mutex_new(int type, const char* name) {
    GMutex* g = calloc(1, sizeof *g);
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    int ht = PTHREAD_MUTEX_ERRORCHECK;
    if (type == 2) ht = PTHREAD_MUTEX_RECURSIVE;
#ifdef PTHREAD_MUTEX_ADAPTIVE_NP
    else if (type == 4) ht = PTHREAD_MUTEX_ADAPTIVE_NP;
#endif
    else if (type == 3 || type == 4) ht = PTHREAD_MUTEX_NORMAL;
    pthread_mutexattr_settype(&a, ht);
    pthread_mutex_init(&g->m, &a);
    pthread_mutexattr_destroy(&a);
    g->type = type;
    snprintf(g->name, sizeof g->name, "%s", name ? name : "");
    return g;
}
// FreeBSD static initializers: NULL (default type) and 1 (adaptive)
static GMutex* mutex_get(GMutex** p) {
    GMutex* g = __atomic_load_n(p, __ATOMIC_ACQUIRE);
    if ((uintptr_t)g > 16) return g;
    pthread_mutex_lock(&lazy_lock);
    g = *p;
    if ((uintptr_t)g <= 16) {
        g = mutex_new((uintptr_t)g == 1 ? 4 : 1, "static");
        __atomic_store_n(p, g, __ATOMIC_RELEASE);
    }
    pthread_mutex_unlock(&lazy_lock);
    return g;
}
HLE(libkernel)
s32 scePthreadMutexInit(GMutex** p, GMutexAttr** attr, const char* name) {
    *p = mutex_new(attr && *attr ? (*attr)->type : 1, name);
    return 0;
}
HLE(libScePosix, pthread_mutex_init)
int hle_pthread_mutex_init(GMutex** p, GMutexAttr** attr) { scePthreadMutexInit(p, attr, NULL); return 0; }
HLE(libkernel)
s32 scePthreadMutexDestroy(GMutex** p) {
    if ((uintptr_t)*p > 16) { pthread_mutex_destroy(&(*p)->m); free(*p); }
    *p = NULL;
    return 0;
}
HLE(libScePosix, pthread_mutex_destroy)
int hle_pthread_mutex_destroy(GMutex** p) { scePthreadMutexDestroy(p); return 0; }
HLE(libkernel)
s32 scePthreadMutexLock(GMutex** p) { int r = WS("scePthreadMutexLock", pthread_mutex_lock(&mutex_get(p)->m)); return r ? kerr_errno(r) : 0; }
HLE(libScePosix, pthread_mutex_lock)
int hle_pthread_mutex_lock(GMutex** p) { return d1_errno_to_bsd(WS("pthread_mutex_lock", pthread_mutex_lock(&mutex_get(p)->m))); }
HLE(libkernel)
s32 scePthreadMutexTrylock(GMutex** p) { int r = pthread_mutex_trylock(&mutex_get(p)->m); return r ? kerr_errno(r) : 0; }
HLE(libScePosix, pthread_mutex_trylock)
int hle_pthread_mutex_trylock(GMutex** p) { return d1_errno_to_bsd(pthread_mutex_trylock(&mutex_get(p)->m)); }
HLE(libkernel)
s32 scePthreadMutexUnlock(GMutex** p) { int r = pthread_mutex_unlock(&mutex_get(p)->m); return r ? kerr_errno(r) : 0; }
HLE(libScePosix, pthread_mutex_unlock)
int hle_pthread_mutex_unlock(GMutex** p) { return d1_errno_to_bsd(pthread_mutex_unlock(&mutex_get(p)->m)); }

HLE(libkernel)
s32 scePthreadMutexattrInit(GMutexAttr** a) { *a = calloc(1, sizeof(GMutexAttr)); (*a)->type = 1; return 0; }
HLE(libScePosix, pthread_mutexattr_init)
int hle_pthread_mutexattr_init(GMutexAttr** a) { return scePthreadMutexattrInit(a); }
HLE(libkernel)
s32 scePthreadMutexattrDestroy(GMutexAttr** a) { free(*a); *a = NULL; return 0; }
HLE(libkernel)
s32 scePthreadMutexattrSettype(GMutexAttr** a, int t) { (*a)->type = t; return 0; }
HLE(libScePosix, pthread_mutexattr_settype)
int hle_pthread_mutexattr_settype(GMutexAttr** a, int t) { (*a)->type = t; return 0; }
HLE(libkernel)
s32 scePthreadMutexattrSetprotocol(GMutexAttr** a, int p) { (*a)->protocol = p; return 0; }

// ==========================================================================================
// condition variables
typedef struct { pthread_cond_t c; clockid_t clock; } GCond;
static GCond* cond_new(clockid_t clk) {
    GCond* g = calloc(1, sizeof *g);
    pthread_condattr_t a;
    pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, clk);
    pthread_cond_init(&g->c, &a);
    pthread_condattr_destroy(&a);
    g->clock = clk;
    return g;
}
static GCond* cond_get(GCond** p, clockid_t clk) {
    GCond* g = __atomic_load_n(p, __ATOMIC_ACQUIRE);
    if (g) return g;
    pthread_mutex_lock(&lazy_lock);
    if (!*p) __atomic_store_n(p, cond_new(clk), __ATOMIC_RELEASE);
    g = *p;
    pthread_mutex_unlock(&lazy_lock);
    return g;
}
HLE(libkernel)
s32 scePthreadCondInit(GCond** p, void* attr, const char* name) { (void)attr; (void)name; *p = cond_new(CLOCK_MONOTONIC); return 0; }
HLE(libScePosix, pthread_cond_init)
int hle_pthread_cond_init(GCond** p, void* attr) { (void)attr; *p = cond_new(CLOCK_REALTIME); return 0; }
HLE(libkernel)
s32 scePthreadCondDestroy(GCond** p) { if (*p) { pthread_cond_destroy(&(*p)->c); free(*p); } *p = NULL; return 0; }
HLE(libScePosix, pthread_cond_destroy)
int hle_pthread_cond_destroy(GCond** p) { scePthreadCondDestroy(p); return 0; }
HLE(libkernel)
s32 scePthreadCondSignal(GCond** p) { pthread_cond_signal(&cond_get(p, CLOCK_MONOTONIC)->c); return 0; }
HLE(libScePosix, pthread_cond_signal)
int hle_pthread_cond_signal(GCond** p) { pthread_cond_signal(&cond_get(p, CLOCK_REALTIME)->c); return 0; }
HLE(libkernel)
s32 scePthreadCondBroadcast(GCond** p) { pthread_cond_broadcast(&cond_get(p, CLOCK_MONOTONIC)->c); return 0; }
HLE(libScePosix, pthread_cond_broadcast)
int hle_pthread_cond_broadcast(GCond** p) { pthread_cond_broadcast(&cond_get(p, CLOCK_REALTIME)->c); return 0; }
HLE(libkernel)
s32 scePthreadCondWait(GCond** c, GMutex** m) {
    int r = WS("scePthreadCondWait", pthread_cond_wait(&cond_get(c, CLOCK_MONOTONIC)->c, &mutex_get(m)->m));
    return r ? kerr_errno(r) : 0;
}
HLE(libScePosix, pthread_cond_wait)
int hle_pthread_cond_wait(GCond** c, GMutex** m) {
    return d1_errno_to_bsd(WS("pthread_cond_wait", pthread_cond_wait(&cond_get(c, CLOCK_REALTIME)->c, &mutex_get(m)->m)));
}
static void note_timeout(const char* what, u64 ra, u32 usec);
HLE(libkernel)
s32 scePthreadCondTimedwait(GCond** c, GMutex** m, u32 usec) {
    GCond* g = cond_get(c, CLOCK_MONOTONIC);
    struct timespec ts;
    abs_after_us(g->clock, usec, &ts);
    int r = WS("scePthreadCondTimedwait", pthread_cond_timedwait(&g->c, &mutex_get(m)->m, &ts));
    if (r == ETIMEDOUT) note_timeout("scePthreadCondTimedwait", (u64)__builtin_return_address(0), usec);
    return r ? kerr_errno(r) : 0;
}
HLE(libScePosix, pthread_cond_timedwait)
int hle_pthread_cond_timedwait(GCond** c, GMutex** m, const struct timespec* abs) {
    GCond* g = cond_get(c, CLOCK_REALTIME);
    struct timespec ts = *abs;
    if (g->clock != CLOCK_REALTIME) { // convert a realtime deadline
        struct timespec now_rt, now_c;
        clock_gettime(CLOCK_REALTIME, &now_rt);
        clock_gettime(g->clock, &now_c);
        s64 d = (abs->tv_sec - now_rt.tv_sec) * 1000000000ll + (abs->tv_nsec - now_rt.tv_nsec);
        if (d < 0) d = 0;
        s64 t = now_c.tv_sec * 1000000000ll + now_c.tv_nsec + d;
        ts.tv_sec = t / 1000000000ll; ts.tv_nsec = t % 1000000000ll;
    }
    int r = WS("pthread_cond_timedwait", pthread_cond_timedwait(&g->c, &mutex_get(m)->m, &ts));
    if (r == ETIMEDOUT) note_timeout("pthread_cond_timedwait", (u64)__builtin_return_address(0), 0);
    return d1_errno_to_bsd(r);
}
HLE(libkernel)
s32 scePthreadCondattrInit(void** a) { *a = calloc(1, 16); return 0; }
HLE(libScePosix, pthread_condattr_init)
int hle_pthread_condattr_init(void** a) { *a = calloc(1, 16); return 0; }
HLE(libkernel)
s32 scePthreadCondattrDestroy(void** a) { free(*a); *a = NULL; return 0; }

// ==========================================================================================
// thread-specific data and once
#ifdef _WIN32
// On Windows, host pthread_key_create invokes destructors using the Win64 ABI while guest
// destructors expect the SysV x86-64 ABI. Map each destructor-bearing key to a static Win64
// thunk that calls the stored PS4_SYSV_ABI function pointer.
#define MAX_WIN_TLS_KEYS 256
typedef void (PS4_SYSV_ABI *GuestTlsDtor)(void*);
static GuestTlsDtor g_win_tls_dtors[MAX_WIN_TLS_KEYS];
static pthread_key_t g_win_tls_host_keys[MAX_WIN_TLS_KEYS];
static unsigned char g_win_tls_used[MAX_WIN_TLS_KEYS];
static pthread_mutex_t g_win_tls_lock = PTHREAD_MUTEX_INITIALIZER;

static void win_tls_dtor_dispatch(int slot, void* val) {
    GuestTlsDtor fn = __atomic_load_n(&g_win_tls_dtors[slot], __ATOMIC_ACQUIRE);
    if (fn) fn(val);
}

#define WIN_TLS_THUNK_1(hi, lo) static void win_tls_thunk_##hi##lo(void* v) { win_tls_dtor_dispatch(0x##hi##lo, v); }
#define WIN_TLS_THUNK_16(hi) \
    WIN_TLS_THUNK_1(hi,0) WIN_TLS_THUNK_1(hi,1) WIN_TLS_THUNK_1(hi,2) WIN_TLS_THUNK_1(hi,3) \
    WIN_TLS_THUNK_1(hi,4) WIN_TLS_THUNK_1(hi,5) WIN_TLS_THUNK_1(hi,6) WIN_TLS_THUNK_1(hi,7) \
    WIN_TLS_THUNK_1(hi,8) WIN_TLS_THUNK_1(hi,9) WIN_TLS_THUNK_1(hi,a) WIN_TLS_THUNK_1(hi,b) \
    WIN_TLS_THUNK_1(hi,c) WIN_TLS_THUNK_1(hi,d) WIN_TLS_THUNK_1(hi,e) WIN_TLS_THUNK_1(hi,f)
WIN_TLS_THUNK_16(0) WIN_TLS_THUNK_16(1) WIN_TLS_THUNK_16(2) WIN_TLS_THUNK_16(3)
WIN_TLS_THUNK_16(4) WIN_TLS_THUNK_16(5) WIN_TLS_THUNK_16(6) WIN_TLS_THUNK_16(7)
WIN_TLS_THUNK_16(8) WIN_TLS_THUNK_16(9) WIN_TLS_THUNK_16(a) WIN_TLS_THUNK_16(b)
WIN_TLS_THUNK_16(c) WIN_TLS_THUNK_16(d) WIN_TLS_THUNK_16(e) WIN_TLS_THUNK_16(f)
#undef WIN_TLS_THUNK_16
#undef WIN_TLS_THUNK_1

#define WIN_TLS_PTR_16(hi) \
    win_tls_thunk_##hi##0, win_tls_thunk_##hi##1, win_tls_thunk_##hi##2, win_tls_thunk_##hi##3, \
    win_tls_thunk_##hi##4, win_tls_thunk_##hi##5, win_tls_thunk_##hi##6, win_tls_thunk_##hi##7, \
    win_tls_thunk_##hi##8, win_tls_thunk_##hi##9, win_tls_thunk_##hi##a, win_tls_thunk_##hi##b, \
    win_tls_thunk_##hi##c, win_tls_thunk_##hi##d, win_tls_thunk_##hi##e, win_tls_thunk_##hi##f
static void (*const g_win_tls_thunks[MAX_WIN_TLS_KEYS])(void*) = {
    WIN_TLS_PTR_16(0), WIN_TLS_PTR_16(1), WIN_TLS_PTR_16(2), WIN_TLS_PTR_16(3),
    WIN_TLS_PTR_16(4), WIN_TLS_PTR_16(5), WIN_TLS_PTR_16(6), WIN_TLS_PTR_16(7),
    WIN_TLS_PTR_16(8), WIN_TLS_PTR_16(9), WIN_TLS_PTR_16(a), WIN_TLS_PTR_16(b),
    WIN_TLS_PTR_16(c), WIN_TLS_PTR_16(d), WIN_TLS_PTR_16(e), WIN_TLS_PTR_16(f),
};
#undef WIN_TLS_PTR_16
#endif

HLE(libkernel)
s32 scePthreadKeyCreate(u32* key, void (PS4_SYSV_ABI *dtor)(void*)) {
    pthread_key_t k;
#ifdef _WIN32
    int slot = -1;
    void (*host_dtor)(void*) = NULL;
    if (dtor) {
        pthread_mutex_lock(&g_win_tls_lock);
        for (int i = 0; i < MAX_WIN_TLS_KEYS; i++) {
            if (!g_win_tls_used[i]) {
                g_win_tls_used[i] = 1;
                __atomic_store_n(&g_win_tls_dtors[i], dtor, __ATOMIC_RELEASE);
                slot = i;
                host_dtor = g_win_tls_thunks[i];
                break;
            }
        }
        pthread_mutex_unlock(&g_win_tls_lock);
        if (slot < 0) return KERR(BSD_EAGAIN);
    }
    int r = pthread_key_create(&k, host_dtor);
    if (r) {
        if (slot >= 0) {
            pthread_mutex_lock(&g_win_tls_lock);
            __atomic_store_n(&g_win_tls_dtors[slot], NULL, __ATOMIC_RELEASE);
            g_win_tls_used[slot] = 0;
            pthread_mutex_unlock(&g_win_tls_lock);
        }
        return kerr_errno(r);
    }
    if (slot >= 0) {
        pthread_mutex_lock(&g_win_tls_lock);
        g_win_tls_host_keys[slot] = k;
        pthread_mutex_unlock(&g_win_tls_lock);
    }
#else
    int r = pthread_key_create(&k, dtor);
    if (r) return kerr_errno(r);
#endif
    *key = k;
    return 0;
}
HLE(libkernel)
s32 scePthreadKeyDelete(u32 key) {
#ifdef _WIN32
    pthread_mutex_lock(&g_win_tls_lock);
    for (int i = 0; i < MAX_WIN_TLS_KEYS; i++) {
        if (g_win_tls_used[i] && g_win_tls_host_keys[i] == (pthread_key_t)key) {
            __atomic_store_n(&g_win_tls_dtors[i], NULL, __ATOMIC_RELEASE);
            g_win_tls_used[i] = 0;
            break;
        }
    }
    pthread_mutex_unlock(&g_win_tls_lock);
#endif
    pthread_key_delete(key);
    return 0;
}
HLE(libkernel)
void* scePthreadGetspecific(u32 key) { return pthread_getspecific(key); }
HLE(libkernel)
s32 scePthreadSetspecific(u32 key, const void* v) { return pthread_setspecific(key, v) ? KERR(BSD_EINVAL) : 0; }

#ifndef __linux__
static pthread_mutex_t g_once_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_once_cond = PTHREAD_COND_INITIALIZER;
#endif
// States: 0 = uninitialized, 1 = complete, 2 = running (no waiters), 3 = running (has waiters)
HLE(libkernel)
s32 scePthreadOnce(int* once, void (PS4_SYSV_ABI *fn)(void)) {
    if (__atomic_load_n(once, __ATOMIC_ACQUIRE) == 1) return 0;
    int expected = 0;
    if (__atomic_compare_exchange_n(once, &expected, 2, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        fn();
        int prev = __atomic_exchange_n(once, 1, __ATOMIC_RELEASE);
#ifdef __linux__
        if (prev == 3)
            syscall(SYS_futex, once, FUTEX_WAKE_PRIVATE, INT_MAX, NULL, NULL, 0);
#else
        (void)prev;
        pthread_mutex_lock(&g_once_lock);
        pthread_cond_broadcast(&g_once_cond);
        pthread_mutex_unlock(&g_once_lock);
#endif
        return 0;
    }
#ifdef __linux__
    for (;;) {
        int st = __atomic_load_n(once, __ATOMIC_ACQUIRE);
        if (st == 1) return 0;
        if (st == 2) {
            if (!__atomic_compare_exchange_n(once, &st, 3, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
                continue;
            st = 3;
        }
        if (st == 3)
            syscall(SYS_futex, once, FUTEX_WAIT_PRIVATE, 3, NULL, NULL, 0);
    }
#else
    pthread_mutex_lock(&g_once_lock);
    while (__atomic_load_n(once, __ATOMIC_ACQUIRE) != 1)
        pthread_cond_wait(&g_once_cond, &g_once_lock);
    pthread_mutex_unlock(&g_once_lock);
    return 0;
#endif
}

// ==========================================================================================
// semaphores
typedef struct {
    pthread_mutex_t m;
    pthread_cond_t c;
    int count, max, multi_waiters;
    int waiters, deleted;
    char name[32];
} GSema;
static GSema* sema_new(int init, int max, const char* name) {
    GSema* s = calloc(1, sizeof *s);
    pthread_mutex_init(&s->m, NULL);
    pthread_condattr_t a;
    pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(&s->c, &a);
    pthread_condattr_destroy(&a);
    s->count = init;
    s->max = max;
    snprintf(s->name, sizeof s->name, "%s", name ? name : "");
    return s;
}
static void sema_destroy_free(GSema* s) {
    pthread_cond_destroy(&s->c);
    pthread_mutex_destroy(&s->m);
    free(s);
}
static void sema_delete(GSema* s) {
    if (!s) return;
    pthread_mutex_lock(&s->m);
    s->deleted = 1;
    int do_free = (s->waiters == 0);
    if (!do_free) pthread_cond_broadcast(&s->c);
    pthread_mutex_unlock(&s->m);
    if (do_free) sema_destroy_free(s);
}

// Diagnostics: timed waits that ran out, by the game code that waited (shown with the draw stats).
typedef struct { u64 ra; const char* what; u32 usec; atomic_ulong n; } WaitTo;
static WaitTo g_wto[48];
static void note_timeout(const char* what, u64 ra, u32 usec) {
    for (int i = 0; i < 48; i++) {
        u64 cur = __atomic_load_n(&g_wto[i].ra, __ATOMIC_ACQUIRE);
        if (cur == ra || (!cur && __atomic_compare_exchange_n(&g_wto[i].ra, &cur, ra, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) || cur == ra) {
            g_wto[i].what = what; g_wto[i].usec = usec; atomic_fetch_add(&g_wto[i].n, 1); return;
        }
    }
}
void d1_kernel_wait_stats(void) {
    ws_report();
    for (int i = 0; i < 48; i++) {
        unsigned long n = atomic_exchange(&g_wto[i].n, 0);
        if (!n) continue;
        Module* m = d1_module_by_addr(g_wto[i].ra);
        d1_log("[wait] %s timed out %lu times (timeout %u us), called from %s+0x%lx", g_wto[i].what, n, g_wto[i].usec,
               m ? m->name : "?", (unsigned long)(m ? g_wto[i].ra - m->base : g_wto[i].ra));
    }
}
// returns 0, or a BSD errno
static int sema_wait(GSema* s, int need, const struct timespec* deadline_mono) {
    pthread_mutex_lock(&s->m);
    if (s->deleted) {
        pthread_mutex_unlock(&s->m);
        return BSD_ECANCELED;
    }
    s->waiters++;
    int r = 0;
    if (need > 1) s->multi_waiters++;
    while (!s->deleted && s->count < need) {
        if (deadline_mono) {
            if (pthread_cond_timedwait(&s->c, &s->m, deadline_mono) == ETIMEDOUT && !s->deleted && s->count < need) {
                r = BSD_ETIMEDOUT;
                break;
            }
        } else {
            pthread_cond_wait(&s->c, &s->m);
        }
    }
    if (need > 1) s->multi_waiters--;
    if (s->deleted) r = BSD_ECANCELED;
    else if (!r) s->count -= need;
    s->waiters--;
    int do_free = s->deleted && s->waiters == 0;
    pthread_mutex_unlock(&s->m);
    if (do_free) sema_destroy_free(s);
    return r;
}
HLE(libkernel)
s32 sceKernelCreateSema(GSema** out, const char* name, u32 attr, int init, int max, void* opt) {
    (void)attr; (void)opt;
    *out = sema_new(init, max, name);
    return 0;
}
HLE(libkernel)
s32 sceKernelDeleteSema(GSema* s) {
    if (!s) return KERR(BSD_ESRCH);
    sema_delete(s);
    return 0;
}
HLE(libkernel)
s32 sceKernelWaitSema(GSema* s, int need, u32* timeout) {
    if (!s) return KERR(BSD_ESRCH);
    struct timespec dl;
    if (timeout) abs_after_us(CLOCK_MONOTONIC, *timeout, &dl);
    u32 t0 = timeout ? *timeout : 0;
    int r = WS("sceKernelWaitSema", sema_wait(s, need, timeout ? &dl : NULL));
    if (r == BSD_ETIMEDOUT) { note_timeout("sceKernelWaitSema", (u64)__builtin_return_address(0), t0); *timeout = 0; return KERR(BSD_ETIMEDOUT); }
    if (r) return KERR(r);
    return 0;
}
HLE(libkernel)
s32 sceKernelPollSema(GSema* s, int need) {
    if (!s) return KERR(BSD_ESRCH);
    pthread_mutex_lock(&s->m);
    if (s->deleted) { pthread_mutex_unlock(&s->m); return KERR(BSD_ESRCH); }
    int ok = s->count >= need;
    if (ok) s->count -= need;
    pthread_mutex_unlock(&s->m);
    return ok ? 0 : KERR(BSD_EBUSY);
}
HLE(libkernel)
s32 sceKernelSignalSema(GSema* s, int n) {
    if (!s) return KERR(BSD_ESRCH);
    pthread_mutex_lock(&s->m);
    if (s->deleted) { pthread_mutex_unlock(&s->m); return KERR(BSD_ESRCH); }
    s->count += n;
    if (n == 1 && s->multi_waiters == 0) pthread_cond_signal(&s->c);
    else pthread_cond_broadcast(&s->c);
    pthread_mutex_unlock(&s->m);
    return 0;
}
// POSIX sem_t: we keep our object pointer in the first 8 bytes of the guest's sem_t
HLE(libScePosix, sem_init)
int hle_sem_init(GSema** s, int pshared, u32 value) { (void)pshared; *s = sema_new(value, 0x7fffffff, "posix"); return 0; }
HLE(libScePosix, sem_destroy)
int hle_sem_destroy(GSema** s) {
    if (!s || !*s) return posix_fail(EINVAL);
    GSema* obj = *s;
    *s = NULL;
    sema_delete(obj);
    return 0;
}
HLE(libScePosix, sem_post)
int hle_sem_post(GSema** s) { sceKernelSignalSema(*s, 1); return 0; }
HLE(libScePosix, sem_wait)
int hle_sem_wait(GSema** s) {
    int r = WS("sem_wait", sema_wait(*s, 1, NULL));
    if (r) { guest_errno = r; return -1; }
    return 0;
}
HLE(libScePosix, sem_trywait)
int hle_sem_trywait(GSema** s) { return sceKernelPollSema(*s, 1) ? posix_fail(EAGAIN) : 0; }
HLE(libScePosix, sem_timedwait)
int hle_sem_timedwait(GSema** s, const struct timespec* abs_rt) {
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    s64 d = (abs_rt->tv_sec - now.tv_sec) * 1000000ll + (abs_rt->tv_nsec - now.tv_nsec) / 1000;
    struct timespec dl;
    abs_after_us(CLOCK_MONOTONIC, d > 0 ? d : 0, &dl);
    int r = WS("sem_timedwait", sema_wait(*s, 1, &dl));
    if (r) { guest_errno = r; return -1; }
    return 0;
}

// ==========================================================================================
// event flags
typedef struct {
    pthread_mutex_t m;
    pthread_cond_t c;
    u64 bits;
    int waiters, deleted;
    char name[32];
} GEventFlag;
static void ef_destroy_free(GEventFlag* e) {
    pthread_cond_destroy(&e->c);
    pthread_mutex_destroy(&e->m);
    free(e);
}
HLE(libkernel)
s32 sceKernelCreateEventFlag(GEventFlag** out, const char* name, u32 attr, u64 init, void* opt) {
    (void)attr; (void)opt;
    GEventFlag* e = calloc(1, sizeof *e);
    pthread_mutex_init(&e->m, NULL);
    pthread_condattr_t a;
    pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(&e->c, &a);
    pthread_condattr_destroy(&a);
    e->bits = init;
    snprintf(e->name, sizeof e->name, "%s", name ? name : "");
    *out = e;
    return 0;
}
HLE(libkernel)
s32 sceKernelDeleteEventFlag(GEventFlag* e) {
    if (!e) return KERR(BSD_ESRCH);
    pthread_mutex_lock(&e->m);
    e->deleted = 1;
    int do_free = (e->waiters == 0);
    if (!do_free) pthread_cond_broadcast(&e->c);
    pthread_mutex_unlock(&e->m);
    if (do_free) ef_destroy_free(e);
    return 0;
}
static int ef_match(u64 bits, u64 pat, u32 mode) { return (mode & 1) ? (bits & pat) == pat : (bits & pat) != 0; }
static void ef_consume(GEventFlag* e, u64 pat, u32 mode, u64* result) {
    if (result) *result = e->bits;
    if (mode & 0x10) e->bits = 0;
    else if (mode & 0x20) e->bits &= ~pat;
}
HLE(libkernel)
s32 sceKernelWaitEventFlag(GEventFlag* e, u64 pat, u32 mode, u64* result, u32* timeout) {
    if (!e) return KERR(BSD_ESRCH);
    struct timespec dl;
    if (timeout) abs_after_us(CLOCK_MONOTONIC, *timeout, &dl);
    pthread_mutex_lock(&e->m);
    if (e->deleted) {
        pthread_mutex_unlock(&e->m);
        return KERR(BSD_ECANCELED);
    }
    e->waiters++;
    s32 ret = 0;
    while (!e->deleted && !ef_match(e->bits, pat, mode)) {
        if (timeout) {
            if (WS("sceKernelWaitEventFlag", pthread_cond_timedwait(&e->c, &e->m, &dl)) == ETIMEDOUT &&
                !e->deleted && !ef_match(e->bits, pat, mode)) {
                note_timeout("sceKernelWaitEventFlag", (u64)__builtin_return_address(0), *timeout);
                if (result) *result = e->bits;
                *timeout = 0;
                ret = KERR(BSD_ETIMEDOUT);
                break;
            }
        } else {
            WS("sceKernelWaitEventFlag", pthread_cond_wait(&e->c, &e->m));
        }
    }
    if (e->deleted) ret = KERR(BSD_ECANCELED);
    else if (!ret) ef_consume(e, pat, mode, result);
    e->waiters--;
    int do_free = e->deleted && e->waiters == 0;
    pthread_mutex_unlock(&e->m);
    if (do_free) ef_destroy_free(e);
    return ret;
}
HLE(libkernel)
s32 sceKernelPollEventFlag(GEventFlag* e, u64 pat, u32 mode, u64* result) {
    if (!e) return KERR(BSD_ESRCH);
    pthread_mutex_lock(&e->m);
    if (e->deleted) { pthread_mutex_unlock(&e->m); return KERR(BSD_ESRCH); }
    int ok = ef_match(e->bits, pat, mode);
    if (ok) ef_consume(e, pat, mode, result);
    else if (result) *result = e->bits;
    pthread_mutex_unlock(&e->m);
    return ok ? 0 : KERR(BSD_EBUSY);
}
HLE(libkernel)
s32 sceKernelSetEventFlag(GEventFlag* e, u64 pat) {
    if (!e) return KERR(BSD_ESRCH);
    pthread_mutex_lock(&e->m);
    if (e->deleted) { pthread_mutex_unlock(&e->m); return KERR(BSD_ESRCH); }
    e->bits |= pat;
    pthread_cond_broadcast(&e->c);
    pthread_mutex_unlock(&e->m);
    return 0;
}
HLE(libkernel)
s32 sceKernelClearEventFlag(GEventFlag* e, u64 pat) {
    if (!e) return KERR(BSD_ESRCH);
    pthread_mutex_lock(&e->m);
    if (e->deleted) { pthread_mutex_unlock(&e->m); return KERR(BSD_ESRCH); }
    e->bits &= pat;
    pthread_mutex_unlock(&e->m);
    return 0;
}

// ==========================================================================================
// event queues. Sources: the null GPU (end-of-pipe interrupts) and video out (flips).
// Events are cleared when they are returned by sceKernelWaitEqueue.
typedef struct { u64 ident; s16 filter; u16 flags; u32 fflags; u64 data; void* udata; } KEvent;
typedef struct { KEvent ev; int triggered; } EqSlot;
struct GEqueue {
    char name[32];
    pthread_mutex_t m;
    pthread_cond_t c;
    EqSlot slots[64];
    // Published under queues_lock. A filter collision only costs a lock:
    // the slots under m still decide which events actually fire.
    u32 filters;
    int n;
    struct GEqueue* next;
};
static struct GEqueue* all_queues;
static pthread_mutex_t queues_lock = PTHREAD_MUTEX_INITIALIZER;

HLE(libkernel)
s32 sceKernelCreateEqueue(GEqueue** out, const char* name) {
    GEqueue* q = calloc(1, sizeof *q);
    snprintf(q->name, sizeof q->name, "%s", name ? name : "");
    pthread_mutex_init(&q->m, NULL);
    pthread_condattr_t a;
    pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(&q->c, &a);
    pthread_condattr_destroy(&a);
    pthread_mutex_lock(&queues_lock);
    q->next = all_queues;
    all_queues = q;
    pthread_mutex_unlock(&queues_lock);
    *out = q;
    d1_log("[hle] sceKernelCreateEqueue(\"%s\")", q->name);
    return 0;
}

int d1_eq_add(GEqueue* q, u64 ident, s16 filter, void* udata, u64 data) {
    if (!q) return -1;
    // Registration is rare. Use the dispatch lock order so a concurrent
    // trigger sees the entire registration or runs before it.
    pthread_mutex_lock(&queues_lock);
    pthread_mutex_lock(&q->m);
    int i;
    for (i = 0; i < q->n; i++)
        if (q->slots[i].ev.ident == ident && q->slots[i].ev.filter == filter) break;
    if (i == q->n) {
        if (q->n >= 64) {
            pthread_mutex_unlock(&q->m);
            pthread_mutex_unlock(&queues_lock);
            return -1;
        }
        q->n++;
    }
    q->slots[i].ev = (KEvent){ident, filter, 1 /*EV_ADD*/, 0, data, udata};
    q->slots[i].triggered = 0;
    q->filters |= 1u << ((u16)filter & 31);
    pthread_mutex_unlock(&q->m);
    pthread_mutex_unlock(&queues_lock);
    return 0;
}

// Trigger (ident, filter) on every queue that has it. display=1 uses the video-out data format:
// low 12 bits time, bits 12-15 a count of unread triggers, upper bits from `data`.
void d1_eq_trigger(u64 ident, s16 filter, u64 data, int display) {
    pthread_mutex_lock(&queues_lock);
    for (GEqueue* q = all_queues; q; q = q->next) {
        if (!(q->filters & (1u << ((u16)filter & 31)))) continue;
        pthread_mutex_lock(&q->m);
        for (int i = 0; i < q->n; i++) {
            EqSlot* s = &q->slots[i];
            if (s->ev.ident != ident || s->ev.filter != filter) continue;
            if (display) {
                u64 count = s->triggered ? ((s->ev.data >> 12) & 0xf) : 0;
                if (count < 0xf) count++;
                s->ev.data = (__rdtsc() & 0xfff) | (count << 12) | (data & ~0xffffull);
            } else {
                s->ev.data = data;
            }
            s->triggered = 1;
            // Registration is unique per (ident, filter). The first reader
            // consumes the slot, so only one waiter on this queue can use it.
            pthread_cond_signal(&q->c);
            break;
        }
        pthread_mutex_unlock(&q->m);
    }
    pthread_mutex_unlock(&queues_lock);
}

static int eq_collect(GEqueue* q, KEvent* ev, int num) {
    int n = 0;
    for (int i = 0; i < q->n && n < num; i++)
        if (q->slots[i].triggered) {
            ev[n++] = q->slots[i].ev;
            q->slots[i].triggered = 0;
            q->slots[i].ev.data = 0;
        }
    return n;
}

HLE(libkernel)
s32 sceKernelWaitEqueue(GEqueue* q, KEvent* ev, int num, int* out, u32* timeout) {
    if (num < 1) {
        if (out) *out = 0;
        return KERR(BSD_EINVAL);
    }
    if (!q) return KERR(BSD_EBADF);
    struct timespec dl;
    // A zero timeout polls once under the lock, as in shadPS4's WaitForEvents.
    // Even an expired condvar wait would drop the lock and enter the scheduler.
    int poll = timeout && !*timeout;
    if (timeout && !poll) abs_after_us(CLOCK_MONOTONIC, *timeout, &dl);
    pthread_mutex_lock(&q->m);
    int n;
    while ((n = eq_collect(q, ev, num)) == 0 && !poll) {
        if (timeout) {
            if (WS("sceKernelWaitEqueue", pthread_cond_timedwait(&q->c, &q->m, &dl)) == ETIMEDOUT) {
                n = eq_collect(q, ev, num);
                break;
            }
        } else {
            WS("sceKernelWaitEqueue", pthread_cond_wait(&q->c, &q->m));
        }
    }
    pthread_mutex_unlock(&q->m);
    if (out) *out = n;
    if (!n && timeout) { note_timeout("sceKernelWaitEqueue", (u64)__builtin_return_address(0), *timeout); *timeout = 0; return KERR(BSD_ETIMEDOUT); }
    return 0;
}
HLE(libkernel)
u64 sceKernelGetEventData(const KEvent* ev) { return ev->data; }

// ==========================================================================================
// memory
#define DMEM_SIZE (5248ull << 20)
#define MAX_MAPS 65536
typedef struct { u64 start, end, offset, bk_off; int prot, type, bk; char name[32]; } MapEnt;  // bk: driver-memory backing (vk.c), bk_off = from its start // type: 0 flexible, 1 direct, 2 reserved, 3 file/posix
static MapEnt maps[MAX_MAPS];
static int nmaps;
static pthread_mutex_t mem_lock = PTHREAD_MUTEX_INITIALIZER;

// Coalescing interval free-list for direct physical memory [0, DMEM_SIZE), backed on Linux by
// a sparse memfd_create("d1_dmem", MFD_CLOEXEC) so multiple virtual mappings of the same
// physical offset genuinely alias the same physical pages.
#define MAX_DMEM_FREE 16384
#define MAX_DALLOCS 16384
typedef struct { u64 start, end; } DFree;
typedef struct { u64 start, len; int type; } DAlloc;
static DFree dmem_free[MAX_DMEM_FREE];
static int ndmem_free;
static int dmem_inited;
static u64 dmem_allocated;
static int dmem_fd = -2; // -2 not initialized, -1 unavailable, >=0 memfd
static DAlloc dallocs[MAX_DALLOCS];
static int ndallocs;
static u64 va_cursor = 0x200000000ull;

static void dmem_init_locked(void) {
    if (!dmem_inited) {
        dmem_free[0] = (DFree){0, DMEM_SIZE};
        ndmem_free = 1;
        dmem_inited = 1;
    }
}

static int dmem_backing_fd_locked(void) {
#ifdef __linux__
    if (dmem_fd == -2) {
        int fd = (int)syscall(SYS_memfd_create, "d1_dmem", MFD_CLOEXEC);
        if (fd >= 0 && ftruncate(fd, (off_t)DMEM_SIZE) != 0) {
            close(fd);
            fd = -1;
        }
        dmem_fd = fd;
        if (dmem_fd < 0)
            d1_log("[mem] memfd_create unavailable (%s): direct memory falls back to private mappings", strerror(errno));
    }
    return dmem_fd;
#else
    return -1;
#endif
}

// The GPU's view of memory. Each direct-memory map is backed by the shared dmem memfd (or driver
// dma-buf when active) and imported into Vulkan. g_pages records which physical page backs each
// 16 KiB guest page (below D1_GPU_VA_LIMIT). Caller must hold mem_lock.
static u32 g_pages[D1_GPU_PAGES];        // physical page + 1, or 0
static u32 g_phys_owner[(5248ull << 20) >> D1_GPU_PAGE_SHIFT];  // guest page + 1 mapping it, or 0
static u64 g_pages_gen;
static void gpu_pages_set_locked(u64 va, u64 len, u64 phys, int shared) {
    if (va >= D1_GPU_VA_LIMIT) {
        static int warned;
        if (!warned++) d1_log("[mem] direct map at 0x%lx is above the GPU page table's reach", va);
        return;
    }
    u64 n = (len + D1_GPU_PAGE - 1) / D1_GPU_PAGE;
    for (u64 i = 0; i < n && (va >> D1_GPU_PAGE_SHIFT) + i < D1_GPU_PAGES; i++) {
        u32 vp = (u32)((va >> D1_GPU_PAGE_SHIFT) + i);
        u32 old = g_pages[vp];
        if (old && g_phys_owner[old - 1] == vp + 1) g_phys_owner[old - 1] = 0;
        if (phys == ~0ull) { g_pages[vp] = 0; continue; }
        u32 pp = (u32)((phys >> D1_GPU_PAGE_SHIFT) + i);
        if (pp >= sizeof g_phys_owner / sizeof *g_phys_owner) continue;
        if (g_phys_owner[pp] && !shared) {
            static int warned;
            if (warned++ < 4)
                d1_log("[mem] physical 0x%lx is mapped twice (0x%lx and 0x%lx): the two views won't share contents",
                       (u64)pp << D1_GPU_PAGE_SHIFT, (u64)(g_phys_owner[pp] - 1) << D1_GPU_PAGE_SHIFT, (u64)vp << D1_GPU_PAGE_SHIFT);
        }
        g_phys_owner[pp] = vp + 1;
        g_pages[vp] = pp + 1;
    }
    __atomic_add_fetch(&g_pages_gen, 1, __ATOMIC_RELEASE);
}
static int gpu_phys_mapped_locked(u64 phys, u64 len) {
    u64 n = (len + D1_GPU_PAGE - 1) / D1_GPU_PAGE;
    u64 p0 = phys >> D1_GPU_PAGE_SHIFT;
    u64 limit = sizeof g_phys_owner / sizeof *g_phys_owner;
    for (u64 i = 0; i < n && p0 + i < limit; i++) {
        if (g_phys_owner[p0 + i]) return 1;
    }
    return 0;
}
// The current direct-memory maps (for Vulkan import); returns how many, sets *gen.
int d1_gpu_regions(u64* gen, u64 (*out)[4], int max) {
    pthread_mutex_lock(&mem_lock);
    *gen = g_pages_gen;
    int n = 0;
    for (int i = 0; i < nmaps && n < max; i++)
        if (maps[i].type == 1 && maps[i].end <= D1_GPU_VA_LIMIT) {
            out[n][0] = maps[i].start; out[n][1] = maps[i].end - maps[i].start;
            out[n][2] = (u64)maps[i].bk; out[n][3] = maps[i].bk ? maps[i].bk_off : 0;
            n++;
        }
    pthread_mutex_unlock(&mem_lock);
    return n;
}
const u32* d1_gpu_pages(u64* gen) { *gen = __atomic_load_n(&g_pages_gen, __ATOMIC_ACQUIRE); return g_pages; }
u64 d1_dmem_extent(void) { return __atomic_load_n(&dmem_allocated, __ATOMIC_ACQUIRE); }
u64 d1_dmem_size(void) { return DMEM_SIZE; }

static int host_prot(int p) {
    int r = 0;
    if (p & (1 | 0x10)) r |= PROT_READ;
    if (p & (2 | 0x20)) r |= PROT_WRITE | PROT_READ;
    if (p & 4) r |= PROT_EXEC | PROT_READ;
    return r;
}
static u64 g_maps_gen;  // bumped on every change to maps[]
u64 d1_mem_maps_gen(void) { return __atomic_load_n(&g_maps_gen, __ATOMIC_ACQUIRE); }

// Lock-free page-validity bitmap covering [0, D1_GPU_VA_LIMIT) (32 GiB) at 16 KiB granularity:
// 1 bit per page = 256 KiB total. Updated atomically under mem_lock on map/unmap/module load.
_Atomic u64 d1_valid_bitmap[D1_GPU_PAGES / 64];
static _Atomic int g_unaligned_maps;  // non-zero only if a valid map was not 16 KiB aligned

static void valid_bitmap_set_pages(u64 p0, u64 p1) {
    if (p0 >= D1_GPU_PAGES) return;
    if (p1 >= D1_GPU_PAGES) p1 = D1_GPU_PAGES - 1;
    u64 w0 = p0 >> 6, w1 = p1 >> 6;
    u64 m0 = ~0ull << (p0 & 63);
    u64 m1 = ~0ull >> (63 - (p1 & 63));
    if (w0 == w1) {
        __atomic_fetch_or(&d1_valid_bitmap[w0], m0 & m1, __ATOMIC_RELEASE);
        return;
    }
    __atomic_fetch_or(&d1_valid_bitmap[w0], m0, __ATOMIC_RELEASE);
    for (u64 wi = w0 + 1; wi < w1; wi++) __atomic_store_n(&d1_valid_bitmap[wi], ~0ull, __ATOMIC_RELEASE);
    __atomic_fetch_or(&d1_valid_bitmap[w1], m1, __ATOMIC_RELEASE);
}

static void valid_bitmap_clear_pages(u64 p0, u64 p1) {
    if (p0 >= D1_GPU_PAGES) return;
    if (p1 >= D1_GPU_PAGES) p1 = D1_GPU_PAGES - 1;
    u64 w0 = p0 >> 6, w1 = p1 >> 6;
    u64 m0 = ~0ull << (p0 & 63);
    u64 m1 = ~0ull >> (63 - (p1 & 63));
    if (w0 == w1) {
        __atomic_fetch_and(&d1_valid_bitmap[w0], ~(m0 & m1), __ATOMIC_RELEASE);
        return;
    }
    __atomic_fetch_and(&d1_valid_bitmap[w0], ~m0, __ATOMIC_RELEASE);
    for (u64 wi = w0 + 1; wi < w1; wi++) __atomic_store_n(&d1_valid_bitmap[wi], 0ull, __ATOMIC_RELEASE);
    __atomic_fetch_and(&d1_valid_bitmap[w1], ~m1, __ATOMIC_RELEASE);
}

static void valid_bitmap_mark(u64 s, u64 e) {
    if (e <= s || s >= D1_GPU_VA_LIMIT) return;
    if (e > D1_GPU_VA_LIMIT) e = D1_GPU_VA_LIMIT;
    if ((s | e) & (D1_GPU_PAGE - 1)) __atomic_add_fetch(&g_unaligned_maps, 1, __ATOMIC_RELEASE);
    // Set bits only for whole 16 KiB pages completely contained in [s, e)
    u64 ps = (s + D1_GPU_PAGE - 1) >> D1_GPU_PAGE_SHIFT;
    u64 pe = e >> D1_GPU_PAGE_SHIFT;
    if (ps < pe) valid_bitmap_set_pages(ps, pe - 1);
}

static void valid_bitmap_unmark(u64 s, u64 e) {
    if (e <= s || s >= D1_GPU_VA_LIMIT) return;
    if (e > D1_GPU_VA_LIMIT) e = D1_GPU_VA_LIMIT;
    if ((s | e) & (D1_GPU_PAGE - 1)) __atomic_add_fetch(&g_unaligned_maps, 1, __ATOMIC_RELEASE);
    u64 p0 = s >> D1_GPU_PAGE_SHIFT;
    u64 p1 = (e - 1) >> D1_GPU_PAGE_SHIFT;
    valid_bitmap_clear_pages(p0, p1);
    // Preserve loaded module pages in case an unmap touched adjacent addresses
    for (int i = 0; i < g_num_modules; i++) {
        u64 ms = g_modules[i].base, me = ms + g_modules[i].size;
        if (ms < e && me > s) valid_bitmap_mark(ms, me);
    }
}

void d1_mem_note_module(u64 base, u64 size) {
    if (!size) return;
    pthread_mutex_lock(&mem_lock);
    valid_bitmap_mark(base, base + size);
    __atomic_add_fetch(&g_maps_gen, 1, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&mem_lock);
}

static void maps_remove_ex(u64 s, u64 e, int clear_bitmap) {
    __atomic_add_fetch(&g_maps_gen, 1, __ATOMIC_RELEASE);
    if (clear_bitmap) valid_bitmap_unmark(s, e);
    if (e > s) {
        if (clear_bitmap) d1_draw_note_unmap(s, e - s);
        else d1_draw_note_cpu_write(s, e - s);
    }
    for (int i = 0; i < nmaps; i++) {
        MapEnt* m = &maps[i];
        if (m->end <= s || m->start >= e) continue;
        if (m->start >= s && m->end <= e) { maps[i--] = maps[--nmaps]; continue; }
        if (m->start < s && m->end > e && nmaps < MAX_MAPS) { // split
            maps[nmaps] = *m;
            maps[nmaps].offset += e - m->start;
            maps[nmaps].bk_off += e - m->start;
            maps[nmaps].start = e;
            nmaps++;
            m->end = s;
            continue;
        }
        if (m->start < s) m->end = s;
        else { m->offset += e - m->start; m->bk_off += e - m->start; m->start = e; }
    }
}
static void maps_remove(u64 s, u64 e) { maps_remove_ex(s, e, 1); }
static void maps_add(u64 s, u64 len, u64 off, int prot, int type, const char* name) {
    // When replacing a region with a valid mapping, keep bitmap bits continuously set so
    // concurrent lock-free d1_mem_valid() readers never observe a transient 0.
    maps_remove_ex(s, s + len, type == 2);
    if (nmaps >= MAX_MAPS) return;
    MapEnt* m = &maps[nmaps++];
    m->start = s; m->end = s + len; m->offset = off; m->bk_off = 0; m->prot = prot; m->type = type; m->bk = 0;
    if (type != 2) valid_bitmap_mark(s, s + len);
    __atomic_add_fetch(&g_maps_gen, 1, __ATOMIC_RELEASE);
    snprintf(m->name, sizeof m->name, "%s", name ? name : "");
}
// Map at *addr (fixed) or find a spot. Returns 0 or a BSD errno.
static int map_common(void** addr, u64 len, int prot, int fixed, u64 align, int fd, u64 off, int type, const char* name) {
    if (!len) return BSD_EINVAL;
    if (type == 1) d1_vk_device_early();  // GPU memory comes from the graphics driver when it can
    len = (len + 0x3fff) & ~0x3fffull;
    if (align < 0x4000) align = 0x4000;
    if (type == 1 && len >= (2u << 20) && align < (2u << 20)) align = 2u << 20;  // room for huge pages
    pthread_mutex_lock(&mem_lock);
    int use_dmem_fd = 0;
    if (type == 1 && fd < 0 && off <= DMEM_SIZE && len <= DMEM_SIZE - off) {
        int dfd = dmem_backing_fd_locked();
        if (dfd >= 0) { fd = dfd; use_dmem_fd = 1; }
    }
    int flags = fd >= 0 ? MAP_SHARED : (MAP_PRIVATE | MAP_ANONYMOUS);
    if (type == 2) flags |= MAP_NORESERVE;
    int hp = type == 2 ? PROT_NONE : host_prot(prot);
    if (type == 1) hp |= PROT_READ | PROT_WRITE;
    void* r = MAP_FAILED;
    u64 want = (u64)*addr;
    if (fixed) {
        __atomic_add_fetch(&g_maps_gen, 1, __ATOMIC_RELEASE);  // before the pages there go: d1_mem_valid must not say yes from its cache
        r = mmap((void*)want, len, hp, flags | MAP_FIXED, fd, (off_t)(fd >= 0 ? off : 0));
    } else {
        if (want) {
            u64 a = (want + align - 1) & ~(align - 1);
            r = mmap((void*)a, len, hp, flags | MAP_FIXED_NOREPLACE, fd, (off_t)(fd >= 0 ? off : 0));
        }
        for (int tries = 0; r == MAP_FAILED && tries < 4096; tries++) {
            u64 a = (va_cursor + align - 1) & ~(align - 1);
            r = mmap((void*)a, len, hp, flags | MAP_FIXED_NOREPLACE, fd, (off_t)(fd >= 0 ? off : 0));
            if (r == MAP_FAILED) va_cursor = a + 0x100000;
            else va_cursor = a + len;
        }
    }
    if (r == MAP_FAILED) { int e = errno; pthread_mutex_unlock(&mem_lock); return d1_errno_to_bsd(e); }
    // GPU-visible memory: when a physical range is already mapped (aliased), keep the shared
    // memfd_create mapping intact so both virtual views share the same physical pages.
    int aliased = (type == 1 && use_dmem_fd && gpu_phys_mapped_locked(off, len));
    int bk = (type == 1 && !aliased) ? d1vk_dmem_back((u64)r, len, prot) : 0;
#ifndef _WIN32
    if (type == 1 && !bk && !getenv("D1_NO_HUGEPAGES")) {
        if (len >= (2u << 20)) {
            static int told;
            if (!told++) {
                char thp[128] = "?";
                FILE* f = fopen("/sys/kernel/mm/transparent_hugepage/enabled", "r");
                if (f) { if (!fgets(thp, sizeof thp, f)) thp[0] = 0; fclose(f); }
                char* nl = strchr(thp, '\n'); if (nl) *nl = 0;
                d1_log("[mem] GPU memory asks for huge pages (transparent hugepages: %s)%s", thp,
                       strstr(thp, "[never]") ? " - they are switched off, so the graphics driver will spend more time per submission" : "");
            }
        }
        madvise(r, len, MADV_HUGEPAGE);
    }
#endif
    maps_add((u64)r, len, off, prot, type, name);
    if (bk && nmaps && maps[nmaps - 1].start == (u64)r) {
        maps[nmaps - 1].bk = bk;
        maps[nmaps - 1].bk_off = 0;
    }
    if (type == 1) gpu_pages_set_locked((u64)r, len, off, use_dmem_fd && !bk);
    pthread_mutex_unlock(&mem_lock);
    *addr = r;
    return 0;
}

// Is [addr, addr+len) inside memory the game mapped (or a game module)? Used by the GPU
// command processor so a stale packet can't scribble over random memory.
// Fast path: lock-free 16 KiB page bitmap for [0, 32 GiB), falling back to maps[] above 32 GiB.
int d1_mem_valid(u64 addr, u64 len) {
    if (!addr) return 0;
    u64 end = addr + len;
    if (end < addr) return 0;
    u64 last = len ? end - 1 : addr;
    if (__builtin_expect(last < D1_GPU_VA_LIMIT, 1)) {
        u64 p0 = addr >> D1_GPU_PAGE_SHIFT;
        u64 p1 = last >> D1_GPU_PAGE_SHIFT;
        if (__builtin_expect(p0 == p1, 1)) {
            u64 w = __atomic_load_n(&d1_valid_bitmap[p0 >> 6], __ATOMIC_RELAXED);
            if ((w >> (p0 & 63)) & 1) return 1;
            if (__builtin_expect(!__atomic_load_n(&g_unaligned_maps, __ATOMIC_ACQUIRE), 1)) return 0;
        } else {
            u64 w0 = p0 >> 6, w1 = p1 >> 6;
            u64 m0 = ~0ull << (p0 & 63);
            u64 m1 = ~0ull >> (63 - (p1 & 63));
            int ok = 1;
            if (w0 == w1) {
                u64 m = m0 & m1;
                ok = (__atomic_load_n(&d1_valid_bitmap[w0], __ATOMIC_RELAXED) & m) == m;
            } else {
                if ((__atomic_load_n(&d1_valid_bitmap[w0], __ATOMIC_RELAXED) & m0) != m0) ok = 0;
                for (u64 wi = w0 + 1; ok && wi < w1; wi++)
                    if (__atomic_load_n(&d1_valid_bitmap[wi], __ATOMIC_RELAXED) != ~0ull) ok = 0;
                if (ok && (__atomic_load_n(&d1_valid_bitmap[w1], __ATOMIC_RELAXED) & m1) != m1) ok = 0;
            }
            if (ok) return 1;
            if (__builtin_expect(!__atomic_load_n(&g_unaligned_maps, __ATOMIC_ACQUIRE), 1)) return 0;
        }
    }
    Module* m = d1_module_by_addr(addr);
    if (m) return end <= m->base + m->size;
    int ok = 0;
    pthread_mutex_lock(&mem_lock);
    u64 at = addr;
    for (int i = 0; i < nmaps; i++) {
        if (at < maps[i].start || at >= maps[i].end || maps[i].type == 2) continue;
        if (end <= maps[i].end) { ok = 1; break; }
        at = maps[i].end;  // goes on in the map right behind it: command memory spans adjacent maps
        i = -1;
    }
    pthread_mutex_unlock(&mem_lock);
    return ok;
}

HLE(libkernel)
u64 sceKernelGetDirectMemorySize(void) { TRACE(); return DMEM_SIZE; }
HLE(libkernel)
s32 sceKernelAllocateDirectMemory(s64 start, s64 end, u64 len, u64 align, int type, s64* out) {
    if (!len || !out || start < 0 || end <= start) return KERR(BSD_EINVAL);
    len = (len + 0x3fff) & ~0x3fffull;
    if (!align) align = 0x4000;
    u64 search_start = (u64)start;
    u64 search_end = (u64)end > DMEM_SIZE ? DMEM_SIZE : (u64)end;
    if (search_start >= search_end || len > search_end - search_start) return KERR(BSD_EAGAIN);

    pthread_mutex_lock(&mem_lock);
    dmem_init_locked();
    int found = -1;
    u64 a = 0;
    for (int i = 0; i < ndmem_free; i++) {
        u64 lo = dmem_free[i].start > search_start ? dmem_free[i].start : search_start;
        u64 hi = dmem_free[i].end < search_end ? dmem_free[i].end : search_end;
        if (lo >= hi) continue;
        u64 rem = lo % align;
        u64 cand = rem ? lo + (align - rem) : lo;
        if (cand < lo) continue; // overflow
        if (cand <= hi && len <= hi - cand) {
            a = cand;
            found = i;
            break;
        }
    }
    if (found < 0) {
        pthread_mutex_unlock(&mem_lock);
        d1_log("[hle] sceKernelAllocateDirectMemory: out of direct memory (len 0x%lx)", len);
        return KERR(BSD_EAGAIN);
    }
    u64 fend = dmem_free[found].end;
    u64 fstart = dmem_free[found].start;
    u64 aend = a + len;
    if (a == fstart && aend == fend) {
        memmove(&dmem_free[found], &dmem_free[found + 1], (size_t)(ndmem_free - found - 1) * sizeof(DFree));
        ndmem_free--;
    } else if (a == fstart) {
        dmem_free[found].start = aend;
    } else if (aend == fend) {
        dmem_free[found].end = a;
    } else {
        dmem_free[found].end = a;
        if (ndmem_free < MAX_DMEM_FREE) {
            memmove(&dmem_free[found + 2], &dmem_free[found + 1], (size_t)(ndmem_free - found - 1) * sizeof(DFree));
            dmem_free[found + 1] = (DFree){aend, fend};
            ndmem_free++;
        }
    }
    if (ndallocs < MAX_DALLOCS) dallocs[ndallocs++] = (DAlloc){a, len, type};
    u64 total = __atomic_add_fetch(&dmem_allocated, len, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&mem_lock);
    *out = (s64)a;
    if (g_verbose >= 2) d1_log("[mem] direct alloc 0x%lx bytes at 0x%lx (total %lu MiB)", len, a, total >> 20);
    return 0;
}
HLE(libkernel)
s32 sceKernelReleaseDirectMemory(s64 start, u64 len) {
    if (!len) return 0;
    if (start < 0) return KERR(BSD_EINVAL);
    u64 s = (u64)start;
    u64 alen = (len + 0x3fff) & ~0x3fffull;
    if (alen > DMEM_SIZE || s > DMEM_SIZE - alen) return KERR(BSD_EINVAL);
    u64 e = s + alen;

    pthread_mutex_lock(&mem_lock);
    dmem_init_locked();
    // Remove or split overlapping dallocs[] entries and count exact reclaimed bytes.
    u64 reclaimed = 0;
    for (int i = 0; i < ndallocs; i++) {
        u64 ds = dallocs[i].start, de = ds + dallocs[i].len;
        if (de <= s || ds >= e) continue;
        u64 ov_s = ds > s ? ds : s;
        u64 ov_e = de < e ? de : e;
        reclaimed += ov_e - ov_s;
        if (ds >= s && de <= e) {
            dallocs[i--] = dallocs[--ndallocs];
        } else if (ds < s && de > e) {
            int t = dallocs[i].type;
            dallocs[i].len = s - ds;
            if (ndallocs < MAX_DALLOCS) dallocs[ndallocs++] = (DAlloc){e, de - e, t};
        } else if (ds < s) {
            dallocs[i].len = s - ds;
        } else {
            dallocs[i].start = e;
            dallocs[i].len = de - e;
        }
    }
    // Insert [s, e) into sorted dmem_free[] and coalesce with adjacent/overlapping intervals.
    int idx = 0;
    while (idx < ndmem_free && dmem_free[idx].end < s) idx++;
    if (idx < ndmem_free && dmem_free[idx].start <= e) {
        if (s < dmem_free[idx].start) dmem_free[idx].start = s;
        u64 merged_end = e > dmem_free[idx].end ? e : dmem_free[idx].end;
        int j = idx + 1;
        while (j < ndmem_free && dmem_free[j].start <= merged_end) {
            if (dmem_free[j].end > merged_end) merged_end = dmem_free[j].end;
            j++;
        }
        dmem_free[idx].end = merged_end;
        if (j > idx + 1) {
            memmove(&dmem_free[idx + 1], &dmem_free[j], (size_t)(ndmem_free - j) * sizeof(DFree));
            ndmem_free -= (j - (idx + 1));
        }
    } else if (ndmem_free < MAX_DMEM_FREE) {
        memmove(&dmem_free[idx + 1], &dmem_free[idx], (size_t)(ndmem_free - idx) * sizeof(DFree));
        dmem_free[idx] = (DFree){s, e};
        ndmem_free++;
    }
    if (reclaimed) __atomic_sub_fetch(&dmem_allocated, reclaimed, __ATOMIC_RELEASE);
#ifdef __linux__
    if (dmem_fd >= 0)
        (void)fallocate(dmem_fd, FALLOC_FL_PUNCH_HOLE | FALLOC_FL_KEEP_SIZE, (off_t)s, (off_t)alen);
#endif
    pthread_mutex_unlock(&mem_lock);
    return 0;
}
HLE(libkernel)
s32 sceKernelGetDirectMemoryType(s64 addr, int* type, s64* rs, s64* re) {
    pthread_mutex_lock(&mem_lock);
    for (int i = 0; i < ndallocs; i++) {
        if ((u64)addr >= dallocs[i].start && (u64)addr < dallocs[i].start + dallocs[i].len) {
            if (type) *type = dallocs[i].type;
            if (rs) *rs = (s64)dallocs[i].start;
            if (re) *re = (s64)(dallocs[i].start + dallocs[i].len);
            pthread_mutex_unlock(&mem_lock);
            return 0;
        }
    }
    pthread_mutex_unlock(&mem_lock);
    return KERR(BSD_ENOENT);
}
HLE(libkernel)
s32 sceKernelMapDirectMemory(void** addr, u64 len, int prot, int flags, s64 phys, u64 align) {
    if (phys < 0) return KERR(BSD_EINVAL);
    int r = map_common(addr, len, prot, flags & 0x10, align, -1, (u64)phys, 1, "direct");
    if (r) d1_log("[mem] MapDirectMemory(0x%lx bytes, flags 0x%x) failed: errno %d", len, flags, r);
    else if (g_verbose >= 2) d1_log("[mem] direct map phys 0x%lx len 0x%lx -> 0x%lx%s", phys, len, (u64)*addr, flags & 0x10 ? " (fixed)" : "");
    return r ? KERR(r) : 0;
}
HLE(libkernel)
s32 sceKernelMapNamedFlexibleMemory(void** addr, u64 len, int prot, int flags, const char* name) {
    int r = map_common(addr, len, prot, flags & 0x10, 0x4000, -1, 0, 0, name);
    return r ? KERR(r) : 0;
}
HLE(libkernel)
s32 sceKernelMapFlexibleMemory(void** addr, u64 len, int prot, int flags) {
    return sceKernelMapNamedFlexibleMemory(addr, len, prot, flags, "flexible");
}
HLE(libkernel)
s32 sceKernelReserveVirtualRange(void** addr, u64 len, int flags, u64 align) {
    int r = map_common(addr, len, 0, flags & 0x10, align, -1, 0, 2, "reserved");
    return r ? KERR(r) : 0;
}
HLE(libkernel)
s32 sceKernelMunmap(void* addr, u64 len) {
    len = (len + 0x3fff) & ~0x3fffull;
    pthread_mutex_lock(&mem_lock);
    maps_remove((u64)addr, (u64)addr + len);  // first: d1_mem_valid must not say yes to memory that is gone
    gpu_pages_set_locked((u64)addr, len, ~0ull, 0);
    munmap(addr, len);
    pthread_mutex_unlock(&mem_lock);
    return 0;
}
HLE(libkernel, munmap)
int hle_munmap(void* addr, u64 len) { sceKernelMunmap(addr, len); return 0; }
HLE(libkernel)
s32 sceKernelMprotect(void* addr, u64 len, int prot) {
    int direct = 0;  // direct memory stays host read/write: the GPU reads it through this mapping
    pthread_mutex_lock(&mem_lock);
    for (int i = 0; i < nmaps; i++)
        if ((u64)addr >= maps[i].start && (u64)addr < maps[i].end && maps[i].type == 1) direct = 1;
    pthread_mutex_unlock(&mem_lock);
    int hp = host_prot(prot) | (direct ? PROT_READ | PROT_WRITE : 0);
    u64 alen = (len + 0xfff) & ~0xfffull;
    if (alen) {
        if (hp & PROT_WRITE) d1_draw_note_cpu_write((u64)addr, alen);
        else d1_draw_note_unmap((u64)addr, alen);
    }
    if (mprotect(addr, alen, hp)) return kerr_errno(errno);
    pthread_mutex_lock(&mem_lock);
    for (int i = 0; i < nmaps; i++)
        if ((u64)addr >= maps[i].start && (u64)addr < maps[i].end) maps[i].prot = prot;
    pthread_mutex_unlock(&mem_lock);
    return 0;
}
HLE(libkernel)
s32 sceKernelMlock(void* a, u64 l) { (void)a; (void)l; return 0; }
HLE(libkernel, msync)
int hle_msync(void* a, u64 l, int f) { (void)a; (void)l; (void)f; return 0; }
HLE(libkernel)
s32 sceKernelSetVirtualRangeName(void* a, u64 l, const char* n) { (void)a; (void)l; (void)n; return 0; }

// FreeBSD mmap flags: SHARED 1, PRIVATE 2, FIXED 0x10, ANON 0x1000
HLE(libkernel, mmap)
void* hle_mmap(void* addr, u64 len, int prot, int flags, int fd, s64 off) {
    void* a = addr;
    int anon = (flags & 0x1000) || fd < 0;
    int r = map_common(&a, len, prot, flags & 0x10, 0x4000, anon ? -1 : fd, anon ? 0 : off, 3, "mmap");
    if (r) { guest_errno = r; return (void*)-1; }
    return a;
}

static MapEnt* find_map(u64 addr, int next) {
    MapEnt* best = NULL;
    for (int i = 0; i < nmaps; i++) {
        if (addr >= maps[i].start && addr < maps[i].end) return &maps[i];
        if (next && maps[i].start > addr && (!best || maps[i].start < best->start)) best = &maps[i];
    }
    return best;
}
HLE(libkernel)
s32 sceKernelQueryMemoryProtection(void* addr, void** start, void** end, u32* prot) {
    pthread_mutex_lock(&mem_lock);
    MapEnt* m = find_map((u64)addr, 0);
    if (m) {
        if (start) *start = (void*)m->start;
        if (end) *end = (void*)m->end;
        if (prot) *prot = m->prot;
    }
    pthread_mutex_unlock(&mem_lock);
    if (!m) {
        Module* mod = d1_module_by_addr((u64)addr);
        if (!mod) return KERR(BSD_EACCES);
        if (start) *start = (void*)mod->base;
        if (end) *end = (void*)(mod->base + mod->size);
        if (prot) *prot = 7;
    }
    return 0;
}
typedef struct { u64 start, end, offset; s32 prot, mtype; u8 bits; char name[32]; } VQInfo;
HLE(libkernel)
s32 sceKernelVirtualQuery(const void* addr, int flags, VQInfo* info, u64 size) {
    (void)size;
    pthread_mutex_lock(&mem_lock);
    MapEnt* m = find_map((u64)addr, flags & 1);
    if (m) {
        memset(info, 0, sizeof *info);
        info->start = m->start; info->end = m->end; info->offset = m->offset;
        info->prot = m->type == 2 ? 0 : m->prot;
        info->bits = (m->type == 0 ? 1 : 0) | (m->type == 1 ? 2 : 0) | (m->type != 2 ? 0x10 : 0);
        snprintf(info->name, sizeof info->name, "%s", m->name);
    }
    pthread_mutex_unlock(&mem_lock);
    return m ? 0 : KERR(BSD_EACCES);
}

// ==========================================================================================
// files
static int ci_resolve(char* path) {
    // Case-insensitive fallback, component by component.
    struct stat st;
    if (!stat(path, &st)) return 0;
#ifdef _WIN32
    return -1;   // Windows paths are case-insensitive already
#endif
    char out[4096] = "";
    char* save = NULL;
    char copy[4096];
    snprintf(copy, sizeof copy, "%s", path);
    for (char* tok = strtok_r(copy, "/", &save); tok; tok = strtok_r(NULL, "/", &save)) {
        char trial[4096];
        snprintf(trial, sizeof trial, "%s/%s", out, tok);
        if (stat(trial, &st)) {
            DIR* d = opendir(out[0] ? out : "/");
            int found = 0;
            if (d) {
                struct dirent* de;
                while ((de = readdir(d)))
                    if (!strcasecmp(de->d_name, tok)) {
                        snprintf(trial, sizeof trial, "%s/%s", out, de->d_name);
                        found = 1;
                        break;
                    }
                closedir(d);
            }
            if (!found) return -1;
        }
        snprintf(out, sizeof out, "%s", trial);
    }
    strcpy(path, out);
    return 0;
}

static void mkdirs(const char* p) {
    char tmp[4096];
    snprintf(tmp, sizeof tmp, "%s", p);
    for (char* s = tmp + 1; *s; s++)
        if (*s == '/') { *s = 0; mkdir(tmp, 0755); *s = '/'; }
    mkdir(tmp, 0755);
}

static void host_path(const char* guest, char* out, size_t n) {
    static const struct { const char* prefix; const char* sub; } user_mounts[] = {
        {"/data", "data"}, {"/temp0", "temp0"}, {"/temp", "temp0"}, {"/download0", "download0"},
        {"/savedata0", "savedata0"}, {"/hostapp", "hostapp"},
    };
    if (!strncmp(guest, "/app0", 5) && (guest[5] == '/' || !guest[5])) {
        snprintf(out, n, "%s%s", g_app0, guest + 5);
        if (ci_resolve(out) && g_base) { // not in the game folder: try the base game folder
            char alt[4096];
            snprintf(alt, sizeof alt, "%s%s", g_base, guest + 5);
            if (!ci_resolve(alt)) snprintf(out, n, "%s", alt);
        }
        return;
    }
    for (unsigned i = 0; i < sizeof user_mounts / sizeof *user_mounts; i++) {
        size_t l = strlen(user_mounts[i].prefix);
        if (!strncmp(guest, user_mounts[i].prefix, l) && (guest[l] == '/' || !guest[l])) {
            char root[4096];
            snprintf(root, sizeof root, "%s/%s", g_userdir, user_mounts[i].sub);
            mkdirs(root);
            snprintf(out, n, "%s%s", root, guest + l);
            return;
        }
    }
    snprintf(out, n, "%s/other%s%s", g_userdir, guest[0] == '/' ? "" : "/", guest);
    static atomic_int warned;
    if (!atomic_exchange(&warned, 1)) d1_log("[fs] unmapped guest path %s (sent to %s)", guest, out);
}

static int bsd_open_flags(int f) {
    int r = f & 3;
    if (f & 0x4) r |= O_NONBLOCK;
    if (f & 0x8) r |= O_APPEND;
    if (f & 0x80) r |= O_SYNC;
    if (f & 0x200) r |= O_CREAT;
    if (f & 0x400) r |= O_TRUNC;
    if (f & 0x800) r |= O_EXCL;
    if (f & 0x20000) r |= O_DIRECTORY;
    return r | O_CLOEXEC;
}

__attribute__((weak)) const char* d1_glyphs_resolve_path(const char* host_path, int is_write, char* out, size_t out_n);

static int do_open(const char* path, int flags, int mode) {
    char hp[4096], gp[4096];
    host_path(path, hp, sizeof hp);
    int is_write = ((flags & 3) != 0) || ((flags & (0x200 | 0x400)) != 0);
    const char* target = d1_glyphs_resolve_path ? d1_glyphs_resolve_path(hp, is_write, gp, sizeof gp) : hp;
    int fd = open(target, bsd_open_flags(flags), mode ? mode : 0644);
    if (fd >= 0) d1_status_note_file(path);
    if (g_verbose >= 1) {
        if (fd >= 0) d1_log("[fs] open %s -> fd %d", path, fd);
        else d1_log("[fs] open %s failed: %s", path, strerror(errno));
    }
    return fd;
}
HLE(libkernel)
s32 sceKernelOpen(const char* path, int flags, int mode) {
    int fd = do_open(path, flags, mode);
    return fd < 0 ? kerr_errno(errno) : fd;
}
HLE(libScePosix, open)
int hle_posix_open(const char* path, int flags, int mode) {
    int fd = do_open(path, flags, mode);
    return fd < 0 ? posix_fail(errno) : fd;
}
HLE(libkernel)
s32 sceKernelClose(int fd) { return close(fd) ? kerr_errno(errno) : 0; }
HLE(libScePosix, close)
int hle_posix_close(int fd) { return close(fd) ? posix_fail(errno) : 0; }
HLE(libkernel)
s64 sceKernelRead(int fd, void* buf, u64 n) {
    if (n && buf) d1_draw_note_cpu_write((u64)(uintptr_t)buf, n);
    ssize_t r = read(fd, buf, n);
    if (r > 0) d1_draw_note_cpu_write((u64)(uintptr_t)buf, (u64)r);
    return r < 0 ? kerr_errno(errno) : r;
}
HLE(libScePosix, read)
s64 hle_posix_read(int fd, void* buf, u64 n) {
    if (n && buf) d1_draw_note_cpu_write((u64)(uintptr_t)buf, n);
    ssize_t r = read(fd, buf, n);
    if (r > 0) d1_draw_note_cpu_write((u64)(uintptr_t)buf, (u64)r);
    return r < 0 ? posix_fail(errno) : r;
}
HLE(libkernel)
s64 sceKernelWrite(int fd, const void* buf, u64 n) { ssize_t r = write(fd, buf, n); return r < 0 ? kerr_errno(errno) : r; }
HLE(libScePosix, write)
s64 hle_posix_write(int fd, const void* buf, u64 n) { ssize_t r = write(fd, buf, n); return r < 0 ? posix_fail(errno) : r; }
HLE(libkernel)
s64 sceKernelPread(int fd, void* buf, u64 n, s64 off) {
    if (n && buf) d1_draw_note_cpu_write((u64)(uintptr_t)buf, n);
    ssize_t r = pread(fd, buf, n, off);
    if (r > 0) d1_draw_note_cpu_write((u64)(uintptr_t)buf, (u64)r);
    return r < 0 ? kerr_errno(errno) : r;
}
HLE(libkernel)
s64 sceKernelPwrite(int fd, const void* buf, u64 n, s64 off) { ssize_t r = pwrite(fd, buf, n, off); return r < 0 ? kerr_errno(errno) : r; }
HLE(libkernel)
s64 sceKernelLseek(int fd, s64 off, int whence) { off_t r = lseek(fd, off, whence); return r < 0 ? kerr_errno(errno) : r; }
HLE(libScePosix, lseek)
s64 hle_posix_lseek(int fd, s64 off, int whence) { off_t r = lseek(fd, off, whence); return r < 0 ? posix_fail(errno) : r; }
HLE(libkernel)
s32 sceKernelFsync(int fd) { fsync(fd); return 0; }
HLE(libkernel)
s32 sceKernelFtruncate(int fd, s64 len) { return ftruncate(fd, len) ? kerr_errno(errno) : 0; }

typedef struct {
    u32 st_dev, st_ino; u16 st_mode, st_nlink; u32 st_uid, st_gid, st_rdev;
    struct timespec st_atim, st_mtim, st_ctim; s64 st_size, st_blocks; u32 st_blksize, st_flags, st_gen;
    s32 st_lspare; struct timespec st_birthtim;
} OrbisStat;
static void conv_stat(const struct stat* s, OrbisStat* o) {
    memset(o, 0, sizeof *o);
    o->st_dev = s->st_dev; o->st_ino = s->st_ino; o->st_mode = s->st_mode; o->st_nlink = s->st_nlink;
#ifdef _WIN32
    o->st_atim.tv_sec = s->st_atime; o->st_mtim.tv_sec = s->st_mtime; o->st_ctim.tv_sec = s->st_ctime;
    o->st_birthtim = o->st_mtim;
    o->st_size = s->st_size; o->st_blocks = (s->st_size + 511) / 512; o->st_blksize = 0x10000;
#else
    o->st_atim = s->st_atim; o->st_mtim = s->st_mtim; o->st_ctim = s->st_ctim; o->st_birthtim = s->st_mtim;
    o->st_size = s->st_size; o->st_blocks = s->st_blocks; o->st_blksize = 0x10000;
#endif
}
HLE(libkernel)
s32 sceKernelStat(const char* path, OrbisStat* out) {
    char hp[4096], gp[4096];
    host_path(path, hp, sizeof hp);
    const char* target = d1_glyphs_resolve_path ? d1_glyphs_resolve_path(hp, 0, gp, sizeof gp) : hp;
    struct stat st;
    if (stat(target, &st)) {
        if (g_verbose >= 1) d1_log("[fs] stat %s: not found", path);
        return kerr_errno(errno);
    }
    conv_stat(&st, out);
    return 0;
}
HLE(libkernel)
s32 sceKernelFstat(int fd, OrbisStat* out) {
    struct stat st;
    if (fstat(fd, &st)) return kerr_errno(errno);
    conv_stat(&st, out);
    return 0;
}
HLE(libkernel, fstat)
int hle_fstat(int fd, OrbisStat* out) { s32 r = sceKernelFstat(fd, out); return r ? posix_fail(EBADF) : 0; }

HLE(libkernel)
s32 sceKernelMkdir(const char* path, int mode) {
    char hp[4096];
    host_path(path, hp, sizeof hp);
    return mkdir(hp, mode ? mode : 0755) ? kerr_errno(errno) : 0;
}
HLE(libkernel)
s32 sceKernelRmdir(const char* path) {
    char hp[4096];
    host_path(path, hp, sizeof hp);
    return rmdir(hp) ? kerr_errno(errno) : 0;
}
HLE(libkernel)
s32 sceKernelUnlink(const char* path) {
    char hp[4096];
    host_path(path, hp, sizeof hp);
    return unlink(hp) ? kerr_errno(errno) : 0;
}
HLE(libkernel)
s32 sceKernelRename(const char* from, const char* to) {
    char a[4096], b[4096];
    host_path(from, a, sizeof a);
    host_path(to, b, sizeof b);
    return rename(a, b) ? kerr_errno(errno) : 0;
}
HLE(libkernel)
s32 sceKernelChmod(const char* path, int mode) { (void)path; (void)mode; return 0; }
HLE(libkernel)
s32 sceKernelUtimes(const char* path, const void* tv) { (void)path; (void)tv; return 0; }
HLE(libkernel)
s32 sceKernelTruncate(const char* path, s64 len) {
    char hp[4096];
    host_path(path, hp, sizeof hp);
    return truncate(hp, len) ? kerr_errno(errno) : 0;
}

// FreeBSD dirent: u32 fileno, u16 reclen, u8 type, u8 namlen, char name[]
HLE(libkernel)
s32 sceKernelGetdents(int fd, u8* buf, u64 nbytes) {
#ifdef _WIN32
    long long wn = d1w_getdents(fd, buf, nbytes);
    return wn < 0 ? kerr_errno(errno) : (s32)wn;
#else
    u8 tmp[65536];
    long n = syscall(SYS_getdents64, fd, tmp, nbytes < sizeof tmp ? nbytes : sizeof tmp);
    if (n < 0) return kerr_errno(errno);
    u64 out = 0;
    long pos = 0;
    s64 resume = -1;
    while (pos < n) {
        struct { u64 ino; s64 off; u16 reclen; u8 type; char name[]; }* d = (void*)(tmp + pos);
        size_t namlen = strlen(d->name);
        if (namlen > 255) namlen = 255;
        u16 rec = (u16)((8 + namlen + 1 + 7) & ~7u);
        if (out + rec > nbytes) { resume = d->off; break; }
        u8* o = buf + out;
        memset(o, 0, rec);
        *(u32*)o = (u32)d->ino;
        *(u16*)(o + 4) = rec;
        o[6] = d->type;
        o[7] = (u8)namlen;
        memcpy(o + 8, d->name, namlen);
        out += rec;
        pos += d->reclen;
        resume = d->off;
    }
    if (pos < n && resume >= 0) lseek(fd, resume, SEEK_SET);
    return (s32)out;
#endif
}

// ==========================================================================================
void d1_hle_init(void) {
    clock_gettime(CLOCK_MONOTONIC, &proc_start);
}

// ==========================================================================================
// status line (printed every 5 s and shown in the window title)
static char last_file[256];
static pthread_mutex_t status_lock = PTHREAD_MUTEX_INITIALIZER;
void d1_status_note_file(const char* path) {
    pthread_mutex_lock(&status_lock);
    snprintf(last_file, sizeof last_file, "%s", path);
    pthread_mutex_unlock(&status_lock);
}
const char* d1_status_line(void) {
    static char line[400];
    static u64 last_flips;
    static struct timespec last_t;
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    u64 flips = d1_flip_count();
    double dt = (now.tv_sec - last_t.tv_sec) + (now.tv_nsec - last_t.tv_nsec) / 1e9;
    double fps = last_t.tv_sec && dt > 0 ? (flips - last_flips) / dt : 0;
    last_flips = flips;
    last_t = now;
    pthread_mutex_lock(&status_lock);
    snprintf(line, sizeof line, "Destiny (d1native) | %.1f fps | %d threads | last file: %s", fps,
             d1_thread_count(), last_file[0] ? last_file : "-");
    pthread_mutex_unlock(&status_lock);
    return line;
}

static void d1_mem_hugepage_report_quiet(void);
#ifndef MADV_COLLAPSE
#define MADV_COLLAPSE 25
#endif
static void* collapse_thread(void* a) {
    (void)a;
    pthread_setname_np(pthread_self(), "d1:hugepages");
    // the GPU-visible maps as they are now (the list may change while this runs)
    u64 (*r)[2] = malloc(sizeof *r * MAX_MAPS);
    int n = 0;
    if (!r) return NULL;
    pthread_mutex_lock(&mem_lock);
    for (int i = 0; i < nmaps && n < MAX_MAPS; i++)
        if (maps[i].type == 1 && !maps[i].bk) { r[n][0] = maps[i].start; r[n][1] = maps[i].end; n++; }
    pthread_mutex_unlock(&mem_lock);
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    u64 done = 0, failed = 0;
    int unsupported = 0;
    for (int i = 0; i < n && !unsupported; i++) {
        u64 s = (r[i][0] + (2u << 20) - 1) & ~((2ull << 20) - 1), e = r[i][1] & ~((2ull << 20) - 1);
        for (u64 p = s; p + (2u << 20) <= e; p += 2u << 20) {
            pthread_mutex_lock(&mem_lock);  // still mapped as GPU memory?
            int ok = 0;
            for (int j = 0; j < nmaps; j++)
                if (maps[j].type == 1 && !maps[j].bk && p >= maps[j].start && p + (2u << 20) <= maps[j].end) { ok = 1; break; }
            pthread_mutex_unlock(&mem_lock);
            if (!ok) continue;
            if (madvise((void*)p, 2u << 20, MADV_COLLAPSE)) {
                if (errno == EINVAL) { unsupported = 1; break; }
                failed++;
            } else done++;
            if ((done + failed) % 64 == 0) usleep(1000);  // leave the CPU to the game
        }
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    free(r);
    if (unsupported) d1_log("[mem] this kernel can't gather memory into 2 MiB pages on request (MADV_COLLAPSE needs Linux 6.1)");
    else d1_log("[mem] gathered GPU memory into 2 MiB pages: %llu MiB done, %llu MiB not possible, in %.1f s",
                (unsigned long long)done * 2, (unsigned long long)failed * 2, (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9);
    d1_mem_hugepage_report_quiet();
    return NULL;
}

// How much of the GPU-visible (direct) memory sits in 2 MiB pages. Opt-in via
// D1_HUGEPAGE_REPORT=1 so production runs do not parse /proc/self/smaps or spawn MADV_COLLAPSE.
void d1_mem_hugepage_report(void) {
#ifdef _WIN32
    return;   // transparent huge pages and /proc/self/smaps are Linux diagnostics
#endif
    static int report_on = -1;
    if (report_on < 0) {
        const char* e = getenv("D1_HUGEPAGE_REPORT");
        report_on = e && *e == '1';
    }
    if (!report_on) return;
    FILE* f = fopen("/proc/self/smaps", "r");
    if (!f) return;
    char line[512];
    u64 rss = 0, huge = 0, vmas = 0, cur_in = 0;
    while (fgets(line, sizeof line, f)) {
        unsigned long long s, e;
        if (sscanf(line, "%llx-%llx ", &s, &e) == 2 && strchr(line, '-') && line[0] != ' ') {
            cur_in = 0;
            pthread_mutex_lock(&mem_lock);
            for (int i = 0; i < nmaps; i++)
                if (maps[i].type == 1 && !maps[i].bk && s >= maps[i].start && s < maps[i].end) { cur_in = 1; break; }
            pthread_mutex_unlock(&mem_lock);
            vmas += cur_in;
            continue;
        }
        if (!cur_in) continue;
        unsigned long long kb;
        if (sscanf(line, "Rss: %llu kB", &kb) == 1) rss += kb;
        else if (sscanf(line, "AnonHugePages: %llu kB", &kb) == 1) huge += kb;
    }
    fclose(f);
    if (!vmas) return;  // all of it is driver memory (vk.c): nothing for the kernel to re-walk
    char thp[96] = "?", defrag[96] = "?";
    if ((f = fopen("/sys/kernel/mm/transparent_hugepage/enabled", "r"))) { if (!fgets(thp, sizeof thp, f)) thp[0] = 0; fclose(f); }
    if ((f = fopen("/sys/kernel/mm/transparent_hugepage/defrag", "r"))) { if (!fgets(defrag, sizeof defrag, f)) defrag[0] = 0; fclose(f); }
    char* nl;
    if ((nl = strchr(thp, '\n'))) *nl = 0;
    if ((nl = strchr(defrag, '\n'))) *nl = 0;
    d1_log("[mem] GPU memory: %llu MiB resident in %llu mappings, %llu MiB of it in 2 MiB pages (%.0f%%); transparent hugepages: %s, defrag: %s",
           (unsigned long long)(rss >> 10), (unsigned long long)vmas, (unsigned long long)(huge >> 10), rss ? 100.0 * huge / rss : 0.0, thp, defrag);
    // Mostly small pages: gather them into 2 MiB pages in the background (MADV_COLLAPSE, Linux
    // 6.1+). D1_NO_COLLAPSE=1 leaves them.
    static time_t last_collapse;
    time_t now = time(NULL);
    if (rss > (256u << 10) && huge * 10 < rss * 8 && !getenv("D1_NO_COLLAPSE") && now - last_collapse >= 300 && !strstr(thp, "[never]")) {
        last_collapse = now;
        pthread_t t;
        if (!pthread_create(&t, NULL, collapse_thread, NULL)) pthread_detach(t);
    }
}
static void d1_mem_hugepage_report_quiet(void) {
    // after a collapse: report again (the collapse itself won't start again for 5 minutes)
    d1_mem_hugepage_report();
}
