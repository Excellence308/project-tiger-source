// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: the Windows host layer. Everything the Linux build gets from libc/the kernel that the
// Windows build needs a replacement for: memory mapping at fixed addresses, dlopen, clocks, the
// thread block (TCB) slot, and the crash handler. The game code itself runs unchanged.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <string.h>
#include <stdio.h>
#undef near
#undef far

#include "d1.h"
#include "sys/mman.h"
#include "dlfcn.h"

// ------------------------------------------------------------------------------------------
// memory. Windows reserves in 64 KiB blocks and commits in 4 KiB pages; the game's fixed
// addresses (libc at 0x80968000) are only page aligned, so a fixed map reserves the blocks
// around it first. Track every reservation and live mapped range so munmap calls MEM_RELEASE
// as soon as a reservation has no remaining mapped pages instead of leaking VA space.
#define GRAN 0x10000ull
#define PAGE 0x1000ull

typedef struct { u64 base, end; } VaSpan;
static VaSpan *va_res, *va_live;
static int n_va_res, cap_va_res, n_va_live, cap_va_live;
static SRWLOCK va_lock = SRWLOCK_INIT;

static void va_push(VaSpan** arr, int* n, int* cap, u64 base, u64 end) {
    if (*n >= *cap) {
        int ncap = *cap ? *cap * 2 : 256;
        VaSpan* p = realloc(*arr, (size_t)ncap * sizeof(VaSpan));
        if (!p) return;
        *arr = p;
        *cap = ncap;
    }
    (*arr)[(*n)++] = (VaSpan){base, end};
}

static int va_overlaps(const VaSpan* arr, int n, u64 s, u64 e) {
    for (int i = 0; i < n; i++)
        if (arr[i].end > s && arr[i].base < e) return 1;
    return 0;
}

static int va_res_covers(u64 s, u64 e) {
    while (s < e) {
        u64 best = s;
        for (int i = 0; i < n_va_res; i++) {
            if (va_res[i].base <= s && va_res[i].end > best)
                best = va_res[i].end;
        }
        if (best == s) return 0;
        s = best;
    }
    return 1;
}

static void va_live_remove(u64 s, u64 e) {
    for (int i = 0; i < n_va_live; i++) {
        VaSpan* m = &va_live[i];
        if (m->end <= s || m->base >= e) continue;
        if (m->base >= s && m->end <= e) {
            va_live[i--] = va_live[--n_va_live];
            continue;
        }
        if (m->base < s && m->end > e) {
            u64 tail_end = m->end;
            m->end = s;
            va_push(&va_live, &n_va_live, &cap_va_live, e, tail_end);
            continue;
        }
        if (m->base < s) m->end = s;
        else m->base = e;
    }
}

static void va_live_add(u64 s, u64 e) {
    va_live_remove(s, e);
    va_push(&va_live, &n_va_live, &cap_va_live, s, e);
}

static void va_release_unused(u64 s, u64 e) {
    for (int i = 0; i < n_va_res; i++) {
        if (va_res[i].end <= s || va_res[i].base >= e) continue;
        if (!va_overlaps(va_live, n_va_live, va_res[i].base, va_res[i].end)) {
            VirtualFree((void*)va_res[i].base, 0, MEM_RELEASE);
            va_res[i--] = va_res[--n_va_res];
        }
    }
}

static DWORD win_prot(int prot) {
    if (prot & PROT_EXEC) return (prot & PROT_WRITE) ? PAGE_EXECUTE_READWRITE : PAGE_EXECUTE_READ;
    if (prot & PROT_WRITE) return PAGE_READWRITE;
    if (prot & PROT_READ) return PAGE_READONLY;
    return PAGE_NOACCESS;
}

// walks [a, e) region by region; fn(base, size, state, arg) with the part inside the range
typedef void (*RegionFn)(u64 base, u64 size, DWORD state, void* arg);
static void each_region(u64 a, u64 e, RegionFn fn, void* arg) {
    while (a < e) {
        MEMORY_BASIC_INFORMATION mi;
        if (!VirtualQuery((void*)a, &mi, sizeof mi)) return;
        u64 rend = (u64)mi.BaseAddress + mi.RegionSize;
        if (rend > e) rend = e;
        fn(a, rend - a, mi.State, arg);
        a = rend;
    }
}
static void r_isfree(u64 b, u64 s, DWORD st, void* arg) {
    if (st == MEM_FREE) return;
    // Allow mapping into unused pages of a reservation we kept for a sibling page in the same 64 KiB block.
    if (st == MEM_RESERVE && va_res_covers(b, b + s) && !va_overlaps(va_live, n_va_live, b, b + s)) return;
    *(int*)arg = 0;
}
// The geometry cache (vk.c) asks which pages were written, which Windows tracks only for memory
// reserved for it. D1_GEO_CACHE=0: only asked for when vk.c may keep the largest map on the GPU.
static DWORD write_watch(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("D1_GEO_CACHE"), *m = getenv("D1_GPU_MIRROR"); on = !e || strtoull(e, NULL, 10) != 0 || (m ? strcmp(m, "0") != 0 : d1w_ram() < 12ull << 30); }
    return on ? MEM_WRITE_WATCH : 0;
}
static void r_reserve(u64 b, u64 s, DWORD st, void* arg) {
    (void)arg;
    if (st != MEM_FREE) return;
    u64 lo = b & ~(GRAN - 1), hi = (b + s + GRAN - 1) & ~(GRAN - 1);
    if (VirtualAlloc((void*)lo, hi - lo, MEM_RESERVE | write_watch(), PAGE_NOACCESS))
        va_push(&va_res, &n_va_res, &cap_va_res, lo, hi);
}
static void r_decommit(u64 b, u64 s, DWORD st, void* arg) {
    (void)arg;
    if (st == MEM_COMMIT) VirtualFree((void*)b, s, MEM_DECOMMIT);
}
struct ProtArg { DWORD prot; int ok; };
static void r_protect(u64 b, u64 s, DWORD st, void* arg) {
    struct ProtArg* p = arg;
    if (st == MEM_FREE) { p->ok = 0; return; }
    if (st == MEM_RESERVE) {
        if (p->prot == PAGE_NOACCESS) return;
        if (!VirtualAlloc((void*)b, s, MEM_COMMIT, p->prot)) p->ok = 0;
    } else {
        DWORD old;
        if (!VirtualProtect((void*)b, s, p->prot, &old)) p->ok = 0;
    }
}

void* mmap(void* addr, size_t len, int prot, int flags, int fd, long long off) {
    if (!len) { errno = EINVAL; return MAP_FAILED; }
    u64 a = (u64)addr;
    u64 s = a & ~(PAGE - 1), e = (a + len + PAGE - 1) & ~(PAGE - 1);
    void* r;
    AcquireSRWLockExclusive(&va_lock);
    if (!a) {
        r = VirtualAlloc(NULL, len, MEM_RESERVE | (prot ? MEM_COMMIT : 0), win_prot(prot));
        if (!r) { ReleaseSRWLockExclusive(&va_lock); errno = ENOMEM; return MAP_FAILED; }
        u64 rb = (u64)r;
        u64 re = (rb + len + GRAN - 1) & ~(GRAN - 1);
        MEMORY_BASIC_INFORMATION mi;
        if (VirtualQuery(r, &mi, sizeof mi) && mi.RegionSize > 0) {
            u64 qend = (u64)mi.BaseAddress + mi.RegionSize;
            if (qend > re) re = qend;
        }
        va_push(&va_res, &n_va_res, &cap_va_res, rb, re);
        va_live_add(rb, (rb + len + PAGE - 1) & ~(PAGE - 1));
    } else {
        if (flags & MAP_FIXED_NOREPLACE) {
            int free_ = !va_overlaps(va_live, n_va_live, s, e);
            if (free_) each_region(s, e, r_isfree, &free_);
            if (!free_) { ReleaseSRWLockExclusive(&va_lock); errno = EEXIST; return MAP_FAILED; }
        }
        each_region(s, e, r_reserve, NULL);
        each_region(s, e, r_decommit, NULL);  // MAP_FIXED replaces: the new pages read as zero
        if (prot && !VirtualAlloc((void*)s, e - s, MEM_COMMIT, win_prot(prot))) {
            va_release_unused(s & ~(GRAN - 1), (e + GRAN - 1) & ~(GRAN - 1));
            ReleaseSRWLockExclusive(&va_lock);
            errno = ENOMEM;
            return MAP_FAILED;
        }
        va_live_add(s, e);
        r = (void*)a;
    }
    ReleaseSRWLockExclusive(&va_lock);
    if (fd >= 0 && !(flags & MAP_ANONYMOUS)) {
        // file mapping: a private copy of the file range
        DWORD old;
        if (!(prot & PROT_WRITE)) VirtualProtect(r, len, PAGE_READWRITE, &old);
        pread(fd, r, len, off);
        if (!(prot & PROT_WRITE)) VirtualProtect(r, len, win_prot(prot), &old);
    }
    return r;
}
int munmap(void* addr, size_t len) {
    if (!len) return 0;
    u64 s = (u64)addr & ~(PAGE - 1), e = ((u64)addr + len + PAGE - 1) & ~(PAGE - 1);
    AcquireSRWLockExclusive(&va_lock);
    each_region(s, e, r_decommit, NULL);
    va_live_remove(s, e);
    va_release_unused(s, e);
    ReleaseSRWLockExclusive(&va_lock);
    return 0;
}
int mprotect(void* addr, size_t len, int prot) {
    struct ProtArg p = {win_prot(prot), 1};
    u64 s = (u64)addr & ~(PAGE - 1), e = ((u64)addr + len + PAGE - 1) & ~(PAGE - 1);
    each_region(s, e, r_protect, &p);
    if (!p.ok) { errno = EACCES; return -1; }
    return 0;
}
int madvise(void* addr, size_t len, int advice) { return 0; }  // no huge-page hints on Windows

int d1w_watch_reset(u64 addr, u64 len) { return ResetWriteWatch((void*)addr, len) ? -1 : 0; }
// one reservation's part: 0 when Windows answered
static int written_in(u64 a, u64 e, void (*fn)(u64, void*), void* arg) {
    void* pg[256];
    for (;;) {
        ULONG_PTR n = 256;
        DWORD gran;
        if (GetWriteWatch(WRITE_WATCH_FLAG_RESET, (void*)a, e - a, pg, &n, &gran)) return -1;
        for (ULONG_PTR i = 0; i < n; i++) fn((u64)pg[i], arg);
        if (n < 256) return 0;
    }
}
void d1w_written(u64 addr, u64 len, void (*fn)(u64 page, void* arg), void* arg) {
    u64 a = addr, e = addr + len;
    if (!written_in(a, e, fn, arg)) return;
    while (a < e) {  // a query cannot span reservations: one at a time
        MEMORY_BASIC_INFORMATION mi;
        u64 end = a;
        void* base = NULL;
        while (end < e && VirtualQuery((void*)end, &mi, sizeof mi) && (end == a || mi.AllocationBase == base)) {
            base = mi.AllocationBase;
            end = (u64)mi.BaseAddress + mi.RegionSize;
        }
        if (end > e || end == a) end = e;
        if (written_in(a, end, fn, arg))
            for (u64 p = a; p < end; p += PAGE) fn(p, arg);  // unknown: count it as written
        a = end;
    }
}

// ------------------------------------------------------------------------------------------
// files: positional I/O on a CRT fd
long long pread(int fd, void* buf, size_t n, long long off) {
    HANDLE h = (HANDLE)_get_osfhandle(fd);
    OVERLAPPED ov = {0};
    ov.Offset = (DWORD)off; ov.OffsetHigh = (DWORD)((u64)off >> 32);
    DWORD got = 0;
    if (!ReadFile(h, buf, (DWORD)n, &got, &ov) && GetLastError() != ERROR_HANDLE_EOF) { errno = EIO; return -1; }
    return got;
}
long long pwrite(int fd, const void* buf, size_t n, long long off) {
    HANDLE h = (HANDLE)_get_osfhandle(fd);
    OVERLAPPED ov = {0};
    ov.Offset = (DWORD)off; ov.OffsetHigh = (DWORD)((u64)off >> 32);
    DWORD put = 0;
    if (!WriteFile(h, buf, (DWORD)n, &put, &ov)) { errno = EIO; return -1; }
    return put;
}
int d1w_truncate(const char* path, long long len) {
    int fd = _open(path, _O_RDWR | _O_BINARY);
    if (fd < 0) return -1;
    int r = _chsize_s(fd, len) ? -1 : 0;
    _close(fd);
    return r;
}

int d1w_rename(const char* from, const char* to) {
    DWORD at = GetFileAttributesA(from);  // a directory never takes a file's place
    if (MoveFileExA(from, to, at != INVALID_FILE_ATTRIBUTES && (at & FILE_ATTRIBUTE_DIRECTORY) ? 0 : MOVEFILE_REPLACE_EXISTING)) return 0;
    DWORD e = GetLastError();
    errno = e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND ? ENOENT : e == ERROR_NOT_SAME_DEVICE ? EXDEV : EACCES;
    return -1;
}

void* d1w_open_url(const char* url) { return (void*)ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL); }
long d1w_sysconf(int name) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    return name == _SC_NPROCESSORS_ONLN ? (long)si.dwNumberOfProcessors : 100;
}
unsigned long long d1w_ram(void) { MEMORYSTATUSEX m = {.dwLength = sizeof m}; return GlobalMemoryStatusEx(&m) ? m.ullTotalPhys : ~0ull; }
void d1w_error_box(const char* text) { MessageBoxA(NULL, text, "Destiny", MB_ICONERROR | MB_SETFOREGROUND); }

// ------------------------------------------------------------------------------------------
// dlopen: "libSDL3.so.0" -> SDL3.dll, "libvulkan.so.1" -> vulkan-1.dll, "libssl.so.3" -> libssl-3.dll or libssl-3-x64.dll
static __thread char dl_err[128];
void* dlopen(const char* name, int flags) {
    if (!name) return GetModuleHandleA(NULL);
    const char* b = strrchr(name, '/');
    b = b ? b + 1 : name;
    char dll[128];
    if (!strncmp(b, "libvulkan.so", 12)) snprintf(dll, sizeof dll, "vulkan-1.dll");
    else if (!strncmp(b, "libssl.so", 9) || !strncmp(b, "libcrypto.so", 12)) {
        // python.org's (and so the release's bin/python) OpenSSL 3 is libssl-3.dll; MSYS2's is libssl-3-x64.dll
        snprintf(dll, sizeof dll, "%.*s-3.dll", (int)(strchr(b, '.') - b), b);
        if (!GetModuleHandleA(dll) && !LoadLibraryA(dll)) snprintf(dll, sizeof dll, "%.*s-3-x64.dll", (int)(strchr(b, '.') - b), b);
    } else {
        const char* so = strstr(b, ".so");
        if (!so) snprintf(dll, sizeof dll, "%s", b);
        else snprintf(dll, sizeof dll, "%.*s.dll", (int)(so - (!strncmp(b, "lib", 3) ? b + 3 : b)), !strncmp(b, "lib", 3) ? b + 3 : b);
    }
    HMODULE h = LoadLibraryA(dll);
    if (!h) snprintf(dl_err, sizeof dl_err, "cannot load %s (error %lu)", dll, GetLastError());
    return h;
}
void* dlsym(void* h, const char* sym) { return (void*)GetProcAddress((HMODULE)h, sym); }
int dlclose(void* h) { return FreeLibrary((HMODULE)h) ? 0 : -1; }
char* dlerror(void) { return dl_err; }

// ------------------------------------------------------------------------------------------
// clocks and sleeping
static u64 qpc_freq;
static void qpc_to_ts(struct timespec* ts) {
    u64 freq = __atomic_load_n(&qpc_freq, __ATOMIC_ACQUIRE);
    if (!freq) {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        freq = (u64)f.QuadPart;
        __atomic_store_n(&qpc_freq, freq, __ATOMIC_RELEASE);
    }
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    unsigned __int128 ns = ((unsigned __int128)(u64)c.QuadPart * 1000000000ull) / freq;
    ts->tv_sec = (time_t)(ns / 1000000000ull);
    ts->tv_nsec = (long)(ns % 1000000000ull);
}
static void filetime_to_ts(struct timespec* ts) {
    FILETIME ft;
    GetSystemTimePreciseAsFileTime(&ft);
    u64 t = ((u64)ft.dwHighDateTime << 32 | ft.dwLowDateTime) - 116444736000000000ull;  // since 1970, 100 ns
    ts->tv_sec = (time_t)(t / 10000000ull);
    ts->tv_nsec = (long)(t % 10000000ull) * 100;
}
static void ft_to_ts(FILETIME ft, struct timespec* ts) {
    u64 t = (u64)ft.dwHighDateTime << 32 | ft.dwLowDateTime;
    ts->tv_sec = (time_t)(t / 10000000ull);
    ts->tv_nsec = (long)(t % 10000000ull) * 100;
}
int d1w_clock_gettime(int clk, struct timespec* ts) {
    switch (clk) {
    case CLOCK_MONOTONIC:
    case CLOCK_MONOTONIC_RAW:
        qpc_to_ts(ts);
        return 0;
    case CLOCK_PROCESS_CPUTIME_ID: case CLOCK_THREAD_CPUTIME_ID: {
        FILETIME cr, ex, k, u;
        if (clk == CLOCK_PROCESS_CPUTIME_ID) GetProcessTimes(GetCurrentProcess(), &cr, &ex, &k, &u);
        else GetThreadTimes(GetCurrentThread(), &cr, &ex, &k, &u);
        u64 t = ((u64)k.dwHighDateTime << 32 | k.dwLowDateTime) + ((u64)u.dwHighDateTime << 32 | u.dwLowDateTime);
        FILETIME sum = {(DWORD)t, (DWORD)(t >> 32)};
        ft_to_ts(sum, ts);
        return 0;
    }
    default: filetime_to_ts(ts); return 0;   // CLOCK_REALTIME
    }
}
// Locks (d1_win.h): an SRW lock and the owning thread. Releasing an SRW lock that is not held breaks it for good, so
// every kind checks the owner.
int d1w_mutex_lock(d1w_mutex_t* m) {
    DWORD me = GetCurrentThreadId();
    if (m->type && __atomic_load_n(&m->owner, __ATOMIC_RELAXED) == me) {
        if (m->type != PTHREAD_MUTEX_RECURSIVE) return EDEADLK;
        m->count++;
        return 0;
    }
    AcquireSRWLockExclusive((SRWLOCK*)&m->srw);
    __atomic_store_n(&m->owner, me, __ATOMIC_RELAXED);
    m->count = 1;
    return 0;
}
int d1w_mutex_trylock(d1w_mutex_t* m) {
    DWORD me = GetCurrentThreadId();
    if (m->type && __atomic_load_n(&m->owner, __ATOMIC_RELAXED) == me) {
        if (m->type != PTHREAD_MUTEX_RECURSIVE) return EBUSY;
        m->count++;
        return 0;
    }
    if (!TryAcquireSRWLockExclusive((SRWLOCK*)&m->srw)) return EBUSY;
    __atomic_store_n(&m->owner, me, __ATOMIC_RELAXED);
    m->count = 1;
    return 0;
}
int d1w_mutex_unlock(d1w_mutex_t* m) {
    if (__atomic_load_n(&m->owner, __ATOMIC_RELAXED) != GetCurrentThreadId()) return EPERM;
    if (--m->count) return 0;
    __atomic_store_n(&m->owner, 0, __ATOMIC_RELAXED);
    ReleaseSRWLockExclusive((SRWLOCK*)&m->srw);
    return 0;
}
int d1w_cond_wait(d1w_cond_t* c, d1w_mutex_t* m, const struct timespec* deadline) {
    DWORD ms = INFINITE, me = GetCurrentThreadId();
    if (__atomic_load_n(&m->owner, __ATOMIC_RELAXED) != me) return EPERM;
    if (deadline) {
        struct timespec now_rt, now_mono, now;
        filetime_to_ts(&now_rt);
        qpc_to_ts(&now_mono);
        s64 d_rt = (s64)deadline->tv_sec - (s64)now_rt.tv_sec;
        s64 d_mono = (s64)deadline->tv_sec - (s64)now_mono.tv_sec;
        if (d_rt < 0) d_rt = -d_rt;
        if (d_mono < 0) d_mono = -d_mono;
        now = (deadline->tv_sec >= 1000000000ll && d_rt < d_mono) ? now_rt : now_mono;
        if (deadline->tv_sec - now.tv_sec > 2000000) deadline = NULL;  // over 23 days: wait without end
        s64 ns = !deadline ? 0 : ((s64)deadline->tv_sec - now.tv_sec) * 1000000000ll + deadline->tv_nsec - now.tv_nsec;
        if (deadline && ns <= 0) return ETIMEDOUT;
        s64 up = (ns + 999999) / 1000000;
        if (deadline) ms = (DWORD)up;
    }
    int count = m->count;
    __atomic_store_n(&m->owner, 0, __ATOMIC_RELAXED);
    BOOL ok = SleepConditionVariableSRW((CONDITION_VARIABLE*)&c->cv, (SRWLOCK*)&m->srw, ms, 0);
    DWORD err = ok ? 0 : GetLastError();
    __atomic_store_n(&m->owner, me, __ATOMIC_RELAXED);
    m->count = count;
    return ok ? 0 : err == ERROR_TIMEOUT ? ETIMEDOUT : EINVAL;
}
int d1w_cond_wake(d1w_cond_t* c, int all) {
    if (all) WakeAllConditionVariable((CONDITION_VARIABLE*)&c->cv);
    else WakeConditionVariable((CONDITION_VARIABLE*)&c->cv);
    return 0;
}
// CPU time per thread of this process (the [cpu] line): tid, user+kernel in 100 ns units, thread name. Returns the count.
#include <tlhelp32.h>
#include <psapi.h>
int d1w_thread_times(int max, int* tid, size_t stride, unsigned long* ticks, char* name) {
    typedef HRESULT(WINAPI * GetDesc)(HANDLE, PWSTR*);
    static GetDesc gd;
    if (!gd) gd = (GetDesc)(void*)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetThreadDescription");
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    THREADENTRY32 te = {.dwSize = sizeof te};
    int n = 0;
    for (BOOL ok = Thread32First(snap, &te); ok && n < max; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != GetCurrentProcessId()) continue;
        HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, te.th32ThreadID);
        if (!h) continue;
        char* base = (char*)tid + (size_t)n * stride;
        ULONG64 cyc;
        // cycle time: GetThreadTimes is charged per scheduler tick, which misreads threads that sleep and wake every frame
        if (QueryThreadCycleTime(h, &cyc)) {
            *(int*)base = (int)te.th32ThreadID;
            *(unsigned long*)((char*)ticks + (size_t)n * stride) = (unsigned long)((double)cyc / (double)d1_tsc_freq() * 1e7);
            char* nm = (char*)name + (size_t)n * stride;
            PWSTR w = NULL;
            snprintf(nm, 20, "tid%lu", (unsigned long)te.th32ThreadID);
            if (gd && gd(h, &w) >= 0 && w) { if (*w) WideCharToMultiByte(CP_UTF8, 0, w, -1, nm, 20, NULL, NULL); LocalFree(w); }
            n++;
        }
        CloseHandle(h);
    }
    CloseHandle(snap);
    return n;
}
// D1_PROF=1: a helper thread stops the GPU thread about every millisecond, notes where it is, and every
// 10 s logs the 25 commonest places. A place is the start of the function (from the unwind tables) and,
// when that is outside d1native.exe (driver, memcpy, ntdll), the first return address into the exe found
// on its stack (a guess: it can be a stale one). exe addresses go straight to addr2line.
// Nothing that can take a lock runs while the thread is stopped.
// D1_PROF=2: also adds every sampled address of those 10 s to prof.txt in the user folder, for tools/prof_report.py
// (names functions and lines in the normal build too, where link-time optimisation leaves no unwind tables).
#define PROF_SLOTS 8192
#define PROF_STACK 2048
static struct { u64 fn, from; u32 n; } g_prof[PROF_SLOTS];
static HANDLE g_prof_target;
static int g_prof_raw;

// the code before a return address is a call
static int after_call(const u8* p) {
    if (p[-5] == 0xe8) return 1;
    for (int i = 2; i <= 7; i++) if (p[-i] == 0xff && (p[1 - i] >> 3 & 7) == 2) return 1;
    return 0;
}

static void prof_name(u64 a, char* out, size_t n) {
    HMODULE m = NULL;
    char path[MAX_PATH] = "?";
    if (!a) { snprintf(out, n, "-"); return; }
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(uintptr_t)a, &m)) {
        snprintf(out, n, "0x%llx", (unsigned long long)a);
        return;
    }
    if (m == GetModuleHandleA(NULL)) {  // as linked (ImageBase 0x140000000), whatever address it loaded at
        snprintf(out, n, "exe:0x%llx", (unsigned long long)(a - (u64)(uintptr_t)m + 0x140000000ull));
        return;
    }
    GetModuleFileNameA(m, path, sizeof path);
    const char* s = strrchr(path, '\\');
    snprintf(out, n, "%s+0x%llx", s ? s + 1 : path, (unsigned long long)(a - (u64)(uintptr_t)m));
}

// The share of each module over all samples: the list below only has the commonest places.
static void prof_modules(u32 total) {
    struct { HMODULE m; u32 n; } mod[16] = {{0}};
    char line[600];
    int at = 0;
    for (int i = 0; i < PROF_SLOTS; i++) {
        HMODULE m = NULL;
        if (!g_prof[i].n) continue;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(uintptr_t)g_prof[i].fn, &m);
        int k = 0;
        while (k < 15 && mod[k].n && mod[k].m != m) k++;
        mod[k].m = m;
        mod[k].n += g_prof[i].n;
    }
    for (int k = 0; k < 16 && mod[k].n && at < 500; k++) {
        char path[MAX_PATH] = "game code";  // the game's modules are loaded by us, not by Windows
        if (mod[k].m) GetModuleFileNameA(mod[k].m, path, sizeof path);
        const char* f = strrchr(path, '\\');
        at += snprintf(line + at, sizeof line - at, " %.40s %.1f%%", f ? f + 1 : path, 100.0 * mod[k].n / total);
    }
    d1_log("[prof] by module:%s", line);
}

static void prof_write(u32 total) {
    char path[600], a[96], b[96];
    snprintf(path, sizeof path, "%s/prof.txt", g_userdir);
    FILE* f = fopen(path, "a");
    if (!f) return;
    fprintf(f, "# %u samples\n", total);
    for (int i = 0; i < PROF_SLOTS; i++) {
        if (!g_prof[i].n) continue;
        prof_name(g_prof[i].fn, a, sizeof a);
        prof_name(g_prof[i].from, b, sizeof b);
        fprintf(f, "%u %s %s\n", g_prof[i].n, a, b);
    }
    fclose(f);
}

static DWORD WINAPI prof_thread(LPVOID arg) {
    static u64 stack[PROF_STACK];
    u8* exe = (u8*)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(exe + ((IMAGE_DOS_HEADER*)exe)->e_lfanew);
    u64 lo = (u64)(uintptr_t)exe, hi = lo + nt->OptionalHeader.SizeOfImage;
    u64 text = lo + nt->OptionalHeader.BaseOfCode + 8, text_end = lo + nt->OptionalHeader.BaseOfCode + nt->OptionalHeader.SizeOfCode;
    u32 total = 0, lost = 0;
    ULONGLONG t0 = GetTickCount64();
    (void)arg;
    for (;;) {
        Sleep(1);
        CONTEXT c;
        c.ContextFlags = CONTEXT_CONTROL;
        size_t have = 0;
        HANDLE target = __atomic_load_n(&g_prof_target, __ATOMIC_ACQUIRE);
        if (SuspendThread(target) == (DWORD)-1) continue;
        BOOL ok = GetThreadContext(target, &c);
        if (ok) {
            MEMORY_BASIC_INFORMATION mi;
            if (VirtualQuery((void*)(uintptr_t)c.Rsp, &mi, sizeof mi)) {
                size_t room = ((u8*)mi.BaseAddress + mi.RegionSize - (u8*)(uintptr_t)c.Rsp) / 8;
                have = room < PROF_STACK ? room : PROF_STACK;
                memcpy(stack, (const void*)(uintptr_t)c.Rsp, have * 8);
            }
        }
        ResumeThread(target);
        if (!ok) continue;
        DWORD64 base = 0;
        PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &base, NULL);
        u64 fn = f && !g_prof_raw ? base + f->BeginAddress : c.Rip, from = 0;
        if (c.Rip < lo || c.Rip >= hi)
            for (size_t i = 0; i < have; i++)
                if (stack[i] >= text && stack[i] < text_end && after_call((const u8*)(uintptr_t)stack[i])) { from = stack[i]; break; }
        if (from && !g_prof_raw) {  // group by the calling function, not the call site
            f = RtlLookupFunctionEntry(from, &base, NULL);
            if (f) from = base + f->BeginAddress;
        }
        total++;
        u32 h = (u32)(((fn ^ (from << 1)) * 0x9E3779B97F4A7C15ull) >> 51), k;
        for (k = 0; k < PROF_SLOTS; k++) {
            u32 i = (h + k) & (PROF_SLOTS - 1);
            if (!g_prof[i].n) { g_prof[i].fn = fn; g_prof[i].from = from; }
            if (g_prof[i].fn == fn && g_prof[i].from == from) { g_prof[i].n++; break; }
        }
        if (k == PROF_SLOTS) lost++;
        if (GetTickCount64() - t0 < 10000) continue;
        d1_log("[prof] recording thread: %u samples in %.1f s (%u not counted)", total, (GetTickCount64() - t0) / 1000.0, lost);
        prof_modules(total);
        if (g_prof_raw) prof_write(total);
        for (int r = 0; r < 25; r++) {
            int best = -1;
            for (int i = 0; i < PROF_SLOTS; i++)
                if (g_prof[i].n && (best < 0 || g_prof[i].n > g_prof[best].n)) best = i;
            if (best < 0) break;
            char a[96], b[96];
            prof_name(g_prof[best].fn, a, sizeof a);
            prof_name(g_prof[best].from, b, sizeof b);
            d1_log("[prof] %5.1f%% %s from %s", 100.0 * g_prof[best].n / total, a, b);
            g_prof[best].n = 0;
        }
        memset(g_prof, 0, sizeof g_prof);
        total = lost = 0;
        t0 = GetTickCount64();
    }
    return 0;  // not reached
}

// A handle of this thread's own that other threads can use.
static HANDLE this_thread(void) {
    static __thread HANDLE me;
    if (!me) DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &me, 0, FALSE, DUPLICATE_SAME_ACCESS);
    return me;
}

// Call on the thread to be sampled from now on.
void d1w_prof_start(void) {
    static int running;
    const char* e = getenv("D1_PROF");
    if (!e || (*e != '1' && *e != '2')) return;
    g_prof_raw = *e == '2';
    HANDLE me = this_thread();
    if (!me) return;
    __atomic_store_n(&g_prof_target, me, __ATOMIC_RELEASE);
    if (running) return;
    running = 1;
    HANDLE t = CreateThread(NULL, 0, prof_thread, NULL, 0, NULL);
    if (t) CloseHandle(t);
    d1_log("[prof] D1_PROF=%c: sampling the thread that records the draws", *e);
}

// D1_TIMER_RES (default on, 0 = off): without it every timed wait (cond/sema/eventflag/equeue) rounds up to the
// 15.6 ms system tick, so a 1 ms wait costs a frame.
void d1w_timer_init(void) {
    const char* k = getenv("D1_TIMER_RES");
    if (k && !strcmp(k, "0")) { d1_log("[timer] D1_TIMER_RES=0: system timer left as it is"); return; }
    HMODULE nt = GetModuleHandleA("ntdll.dll");
    typedef LONG(NTAPI * SetRes)(ULONG, BOOLEAN, PULONG);
    typedef LONG(NTAPI * QueryRes)(PULONG, PULONG, PULONG);
    SetRes set = (SetRes)(void*)GetProcAddress(nt, "NtSetTimerResolution");
    QueryRes query = (QueryRes)(void*)GetProcAddress(nt, "NtQueryTimerResolution");
    ULONG cur = 0;
    if (set && set(5000, TRUE, &cur) >= 0) {
        d1_log("[timer] NtSetTimerResolution(0.5 ms) ok");
    } else {
        typedef UINT(WINAPI * Begin)(UINT);
        HMODULE mm = LoadLibraryA("winmm.dll");
        Begin begin = mm ? (Begin)(void*)GetProcAddress(mm, "timeBeginPeriod") : NULL;
        d1_log("[timer] NtSetTimerResolution unavailable, timeBeginPeriod(1) %s", begin && begin(1) == 0 ? "ok" : "failed");
    }
    // Windows 11 may otherwise ignore the request for a process it thinks is in the background
    struct { ULONG version, control, state; } pt = {1, 0x1 | 0x4, 0};  // EXECUTION_SPEED | IGNORE_TIMER_RESOLUTION off
    typedef BOOL(WINAPI * SetInfo)(HANDLE, int, void*, DWORD);
    SetInfo si = (SetInfo)(void*)GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetProcessInformation");
    BOOL pok = si && si(GetCurrentProcess(), 4 /* ProcessPowerThrottling */, &pt, sizeof pt);
    ULONG mn = 0, mx = 0, now = 0;
    if (query) query(&mn, &mx, &now);
    d1_log("[timer] resolution now %.3f ms (finest %.3f, coarsest %.3f); power-throttling opt-out %s", now / 10000.0, mx / 10000.0, mn / 10000.0, pok ? "ok" : "failed");
}
// A core of its own for the thread that records the draws: it is the busiest by far, and shares its core's other half with
// whatever Windows puts there. The rest of the process keeps to the other cores. CPU sets are a preference, not a hard mask.
// Called on that thread; the one that had the core before gives it up. D1_GPU_CORE=0: off.
typedef struct { DWORD Size, Type, Id; WORD Group; BYTE LogicalProcessorIndex, CoreIndex, LastLevelCacheIndex, NumaNodeIndex, EfficiencyClass, AllFlags; DWORD Sched; ULONG64 Tag; } CpuSet;
typedef BOOL(WINAPI* GetSets)(void*, ULONG, PULONG, HANDLE, ULONG);
typedef BOOL(WINAPI* SetSets)(HANDLE, const ULONG*, ULONG);
void d1w_own_core(void) {
    const char* e = getenv("D1_GPU_CORE");
    if (e && !strcmp(e, "0")) return;
    HMODULE k = GetModuleHandleA("kernel32.dll");
    GetSets get = (GetSets)(void*)GetProcAddress(k, "GetSystemCpuSetInformation");
    SetSets set_thread = (SetSets)(void*)GetProcAddress(k, "SetThreadSelectedCpuSets");
    SetSets set_process = (SetSets)(void*)GetProcAddress(k, "SetProcessDefaultCpuSets");
    static ULONG64 buf[2048];
    ULONG len = 0;
    if (!get || !set_thread || !set_process || !get(buf, sizeof buf, &len, GetCurrentProcess(), 0)) return;
    // One of the fastest cores that share the first core's cache, but not the first (Windows' own interrupts land there). Only
    // with 8 of those: with fewer the game's own threads need them all. Measured on such a processor only.
    int best = -1, eff = -1, cores = 0, last = -1, llc = ((CpuSet*)buf)->LastLevelCacheIndex;
    for (ULONG o = 0; o + sizeof(CpuSet) <= len; o += ((CpuSet*)((u8*)buf + o))->Size) {
        CpuSet* c = (CpuSet*)((u8*)buf + o);
        if (c->Group) return;  // more than 64 processors: left to Windows
        if (c->LastLevelCacheIndex != llc || c->CoreIndex == last || c->EfficiencyClass < eff) continue;
        if (c->EfficiencyClass > eff) { eff = c->EfficiencyClass; cores = 0; }
        best = last = c->CoreIndex;
        cores++;
    }
    if (cores < 8) return;
    ULONG own_id[8], rest_id[256];
    ULONG own_n = 0, rest_n = 0;
    for (ULONG o = 0; o + sizeof(CpuSet) <= len; o += ((CpuSet*)((u8*)buf + o))->Size) {
        CpuSet* c = (CpuSet*)((u8*)buf + o);
        if (c->CoreIndex == best && own_n < 8) own_id[own_n++] = c->Id;
        else if (rest_n < 256) rest_id[rest_n++] = c->Id;
    }
    static HANDLE holder;
    if (holder) set_thread(holder, NULL, 0);
    if (!set_thread(GetCurrentThread(), own_id, own_n)) return;
    int first = !holder;
    holder = this_thread();
    if (set_process(GetCurrentProcess(), rest_id, rest_n)) { if (first) d1_log("[core] the drawing thread has a core to itself (D1_GPU_CORE=0: shared)"); }
    else set_thread(GetCurrentThread(), NULL, 0);
}
// a high-resolution waitable timer per thread (1 ms granularity of Sleep is too coarse for 16 ms frames)
static __thread HANDLE sleep_timer;
static void sleep_100ns(s64 rel) {
    if (rel <= 0) { Sleep(0); return; }
    if (!sleep_timer) sleep_timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (sleep_timer) {
        LARGE_INTEGER due;
        due.QuadPart = -rel;
        SetWaitableTimer(sleep_timer, &due, 0, NULL, NULL, FALSE);
        WaitForSingleObject(sleep_timer, INFINITE);
    } else {
        Sleep((DWORD)((rel + 9999) / 10000));
    }
}
int d1w_nanosleep(const struct timespec* rq, struct timespec* rm) {
    sleep_100ns((s64)rq->tv_sec * 10000000ll + (rq->tv_nsec + 99) / 100);
    if (rm) rm->tv_sec = rm->tv_nsec = 0;
    return 0;
}
int d1w_clock_nanosleep(int clk, int flags, const struct timespec* rq, struct timespec* rm) {
    if (!(flags & TIMER_ABSTIME)) return d1w_nanosleep(rq, rm), 0;
    struct timespec now;
    d1w_clock_gettime(clk, &now);
    sleep_100ns(((s64)rq->tv_sec - now.tv_sec) * 10000000ll + ((s64)rq->tv_nsec - now.tv_nsec) / 100);
    return 0;
}

// ------------------------------------------------------------------------------------------
// threads
int d1w_gettid(void) { return (int)GetCurrentThreadId(); }
int d1w_thread_setname(pthread_t t, const char* name) {
    // SetThreadDescription only for the calling thread (the only one the sources name by handle)
    if (!pthread_equal(t, pthread_self())) return 0;
    WCHAR w[64];
    if (!MultiByteToWideChar(CP_UTF8, 0, name, -1, w, 64)) return 0;
    typedef HRESULT(WINAPI * SetDesc)(HANDLE, PCWSTR);
    static SetDesc fn;
    if (!fn) fn = (SetDesc)(void*)GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetThreadDescription");
    if (fn) fn(GetCurrentThread(), w);
    return 0;
}

// ------------------------------------------------------------------------------------------
// the PS4 thread block. Linux moves it to gs; on Windows gs is the TEB, so each thread's TCB
// lives in a TLS slot and the game's `mov reg, fs:[0]` reads it from the TEB (loader.c).
static DWORD tcb_slot = TLS_OUT_OF_INDEXES;
u32 d1w_tls_slot(void) {
    if (tcb_slot == TLS_OUT_OF_INDEXES) {
        // D1_TLS_PAD=n takes n slots first: with n >= 64 the TCB lands in the expansion array, which
        // exercises the stub form of the fs:[0] rewrite (loader.c)
        const char* pad = getenv("D1_TLS_PAD");
        for (int i = pad ? atoi(pad) : 0; i > 0; i--) TlsAlloc();
        tcb_slot = TlsAlloc();
    }
    return tcb_slot;
}
void d1w_tcb_set(Tcb* tcb) { TlsSetValue(d1w_tls_slot(), tcb); }
Tcb* d1w_tcb_get(void) { return (Tcb*)TlsGetValue(tcb_slot); }

// ------------------------------------------------------------------------------------------
// A jump to a wild address is a return or call through a bad slot, and the normal report only lists
// module addresses. Also show the raw stack words and registers, and follow each nearby caller's call
// (and the first import that callee calls) through the import table to the code that really ran.
static int peek(u64 a, void* out, size_t n) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), (const void*)a, out, n, &got) && got == n;
}
static u64 call_target(const u8* call, u64 at) {   // `at`: the address of an E8 rel32
    s32 rel;
    memcpy(&rel, call + 1, 4);
    u64 t = at + 5 + rel;
    u8 b[6];
    if (peek(t, b, 6) && b[0] == 0xFF && b[1] == 0x25) {   // jmp [rip+d]: an import's PLT entry
        memcpy(&rel, b + 2, 4);
        if (!peek(t + 6 + rel, &t, 8)) t = 0;
        d1_log("      import at 0x%llx -> 0x%llx", (unsigned long long)at, (unsigned long long)t);
    }
    return t;
}
static int dump_code(u64 a, u8 b[32]) {
    char hex[65];
    if (!peek(a, b, 32)) {
        d1_log("      goes to 0x%llx, which can't be read", (unsigned long long)a);
        return 0;
    }
    for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", b[i]);
    d1_log("      code at 0x%llx: %s", (unsigned long long)a, hex);
    return 1;
}
static void wild_jump_report(const CONTEXT* c) {
    d1_log("\nwild jump to 0x%llx: exe at 0x%llx, rbp=0x%llx rbx=0x%llx rcx=0x%llx rdx=0x%llx", c->Rip,
           (unsigned long long)GetModuleHandleA(NULL), c->Rbp, c->Rbx, c->Rcx, c->Rdx);
    for (int i = 0; i < 4; i++) {
        u64 v;
        u8 call[5], code[32];
        if (!peek(c->Rsp + i * 8, &v, 8)) break;
        d1_log("    raw stack[%d]: 0x%llx", i, (unsigned long long)v);
        if (!d1_module_by_addr(v) || !peek(v - 5, call, 5) || call[0] != 0xE8) continue;
        u64 t = call_target(call, v - 5);
        if (!dump_code(t, code)) continue;
        for (int j = 0; j + 5 <= 32; j++)
            if (code[j] == 0xE8) {
                u64 t2 = call_target(code + j, t + j);
                if (dump_code(t2, code)) break;
            }
    }
}

// Names code in d1native or a DLL. Without the loader's lock, which the thread that crashed may hold.
int d1w_where(u64 addr, char* buf, size_t n) {
    MEMORY_BASIC_INFORMATION mi;
    char path[MAX_PATH];
    if (!VirtualQuery((void*)(uintptr_t)addr, &mi, sizeof mi) || mi.State != MEM_COMMIT || mi.Type != MEM_IMAGE || !(mi.Protect & 0xf0)) return 0;
    DWORD len = K32GetMappedFileNameA(GetCurrentProcess(), mi.AllocationBase, path, sizeof path - 1);
    path[len] = 0;
    const char* f = strrchr(path, '\\');
    snprintf(buf, n, "%s+0x%llx", f ? f + 1 : "module", (unsigned long long)(addr - (u64)(uintptr_t)mi.AllocationBase));
    return 1;
}
// What the memory at a fault is, and what ends just before it: an access that ran off a block shows here.
static void fault_memory(u64 a, u64 kind) {
    static const char* const how[] = {"read", "write"};
    MEMORY_BASIC_INFORMATION mi, lo;
    if (!a || !VirtualQuery((void*)(uintptr_t)a, &mi, sizeof mi)) return;
    int below = VirtualQuery((void*)(uintptr_t)((a & ~0xfffull) - 1), &lo, sizeof lo) != 0;
    d1_log("    %s of 0x%llx: %s, protection 0x%lx; the memory below it: %s, protection 0x%lx, 0x%llx bytes from 0x%llx", kind < 2 ? how[kind] : "execution",
           (unsigned long long)a, mi.State == MEM_FREE ? "nothing there" : mi.State == MEM_RESERVE ? "reserved, not committed" : "committed", mi.Protect,
           !below || lo.State == MEM_FREE ? "nothing" : lo.State == MEM_RESERVE ? "reserved" : "committed", below ? lo.Protect : 0,
           below ? (unsigned long long)((a & ~0xfffull) - (u64)(uintptr_t)lo.AllocationBase) : 0, below ? (unsigned long long)(uintptr_t)lo.AllocationBase : 0);
}

// crash handler: the Windows counterpart of the sigaction handler in loader.c
static LONG CALLBACK crash_veh(EXCEPTION_POINTERS* ep) {
    EXCEPTION_RECORD* er = ep->ExceptionRecord;
    CONTEXT* c = ep->ContextRecord;
    const char* what;
    int code;
    switch (er->ExceptionCode) {
    case EXCEPTION_ACCESS_VIOLATION: case EXCEPTION_IN_PAGE_ERROR: what = "access violation"; code = 11; break;
    case EXCEPTION_ILLEGAL_INSTRUCTION: what = "illegal instruction"; code = 4; break;
    case EXCEPTION_PRIV_INSTRUCTION: what = "privileged instruction"; code = 4; break;
    case EXCEPTION_INT_DIVIDE_BY_ZERO: case EXCEPTION_INT_OVERFLOW: what = "integer divide error"; code = 8; break;
    case EXCEPTION_STACK_OVERFLOW: what = "stack overflow"; code = 11; break;
    default: {
        // breakpoints, single steps and the like in the game's own code stop it the way a signal does;
        // everything else (debugger notifications, C++ exceptions of the host) is left alone
        static __thread char other[40];
        if (!d1_module_by_addr(c->Rip)) return EXCEPTION_CONTINUE_SEARCH;
        snprintf(other, sizeof other, "exception 0x%08lx", (unsigned long)er->ExceptionCode);
        what = other;
        code = 5;
    }
    }
    u64 fault = (er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION || er->ExceptionCode == EXCEPTION_IN_PAGE_ERROR) &&
                        er->NumberParameters >= 2 ? (u64)er->ExceptionInformation[1] : 0;
    if (c->Rip < 0x10000) wild_jump_report(c);
    static atomic_int once;
    if (!atomic_exchange(&once, 1)) {
        d1_log("");
        if (er->NumberParameters >= 2) fault_memory(fault, er->ExceptionInformation[0]);
        d1_log("    rbx=0x%llx rcx=0x%llx rdx=0x%llx rbp=0x%llx r8=0x%llx r9=0x%llx r10=0x%llx r11=0x%llx r12=0x%llx r13=0x%llx r14=0x%llx r15=0x%llx",
               c->Rbx, c->Rcx, c->Rdx, c->Rbp, c->R8, c->R9, c->R10, c->R11, c->R12, c->R13, c->R14, c->R15);
    }
    d1_crash_report(what, c->Rip, fault, c->Rsp, c->Rax, c->Rdi, c->Rsi, code);
    return EXCEPTION_CONTINUE_SEARCH;  // not reached: d1_crash_report exits
}
void d1w_install_crash_handler(void) { AddVectoredExceptionHandler(1, crash_veh); }

#endif

// ---- descriptors: files are CRT fds; sockets and epolls are win_net.c's; a directory opened with open()
// has no CRT fd, so it gets a slot here (D1W_DIR_BASE...) holding its path and a FindFirstFileW cursor.
#undef open
#undef close
#undef read
#undef write
#undef fstat
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#include "netcompat.h"
#define D1W_DIR_BASE 2048
#define D1W_DIR_MAX 256
static struct { int used; wchar_t path[4096]; HANDLE find; int done; WIN32_FIND_DATAW fd; } dirs[D1W_DIR_MAX];
static pthread_mutex_t dir_lock = PTHREAD_MUTEX_INITIALIZER;

static int dir_slot(int fd) { return fd >= D1W_DIR_BASE && fd < D1W_DIR_BASE + D1W_DIR_MAX && dirs[fd - D1W_DIR_BASE].used ? fd - D1W_DIR_BASE : -1; }

int d1w_open(const char* path, int flags, ...) {
    wchar_t w[4096];
    if (MultiByteToWideChar(CP_UTF8, 0, path, -1, w, 4096)) {
        DWORD a = GetFileAttributesW(w);
        if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)) {
            if ((flags & 3) != O_RDONLY) { errno = EISDIR; return -1; }
            pthread_mutex_lock(&dir_lock);
            for (int i = 0; i < D1W_DIR_MAX; i++)
                if (!dirs[i].used) {
                    dirs[i].used = 1; dirs[i].find = INVALID_HANDLE_VALUE; dirs[i].done = 0;
                    wcscpy(dirs[i].path, w);
                    pthread_mutex_unlock(&dir_lock);
                    return D1W_DIR_BASE + i;
                }
            pthread_mutex_unlock(&dir_lock);
            errno = EMFILE;
            return -1;
        }
    }
    return _open(path, flags | O_BINARY, 0644);
}
int d1w_close(int fd) {
    int s = dir_slot(fd);
    if (s >= 0) {
        pthread_mutex_lock(&dir_lock);
        if (dirs[s].find != INVALID_HANDLE_VALUE) FindClose(dirs[s].find);
        dirs[s].used = 0;
        pthread_mutex_unlock(&dir_lock);
        return 0;
    }
    int r = d1n_close(fd);
    return r == -2 ? _close(fd) : r;
}
long long d1w_read(int fd, void* b, size_t n) {
    if (dir_slot(fd) >= 0) { errno = EISDIR; return -1; }
    if (d1n_is_net_fd(fd)) return d1n_recv(fd, b, n, 0);
    return _read(fd, b, (unsigned)(n > 0x7fffffff ? 0x7fffffff : n));
}
long long d1w_write(int fd, const void* b, size_t n) {
    if (dir_slot(fd) >= 0) { errno = EISDIR; return -1; }
    if (d1n_is_net_fd(fd)) return d1n_send(fd, b, n, 0);
    return _write(fd, b, (unsigned)(n > 0x7fffffff ? 0x7fffffff : n));
}
int d1w_fstat(int fd, struct _stat64* st) {
    int s = dir_slot(fd);
    if (s < 0) return _fstat64(fd, st);
    return _wstat64(dirs[s].path, st);
}
// FreeBSD dirent: u32 fileno, u16 reclen, u8 type (4 dir, 8 file), u8 namlen, char name[], 8-byte aligned.
// Returns the bytes written, 0 at the end, -1 with errno set.
long long d1w_getdents(int fd, unsigned char* buf, unsigned long long nbytes) {
    int s = dir_slot(fd);
    if (s < 0) { errno = EBADF; return -1; }
    pthread_mutex_lock(&dir_lock);
    unsigned long long out = 0;
    long long ret = 0;
    while (!dirs[s].done) {
        if (dirs[s].find == INVALID_HANDLE_VALUE) {
            wchar_t pat[4100];
            _snwprintf(pat, 4100, L"%ls\\*", dirs[s].path);
            dirs[s].find = FindFirstFileW(pat, &dirs[s].fd);
            if (dirs[s].find == INVALID_HANDLE_VALUE) { dirs[s].done = 1; break; }
        }
        char name[768];
        int nl = WideCharToMultiByte(CP_UTF8, 0, dirs[s].fd.cFileName, -1, name, sizeof name, NULL, NULL);
        size_t namlen = nl > 1 ? (size_t)nl - 1 : 0;
        if (namlen > 255) namlen = 255;
        unsigned rec = (unsigned)((8 + namlen + 1 + 7) & ~7u);
        if (out + rec > nbytes) { if (!out) { errno = EINVAL; ret = -1; } break; }
        unsigned char* o = buf + out;
        memset(o, 0, rec);
        *(unsigned*)o = (unsigned)(s + 1) * 4096u + (unsigned)(out / 8) + 1;
        *(unsigned short*)(o + 4) = (unsigned short)rec;
        o[6] = (dirs[s].fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 4 : 8;
        o[7] = (unsigned char)namlen;
        memcpy(o + 8, name, namlen);
        out += rec;
        if (!FindNextFileW(dirs[s].find, &dirs[s].fd)) dirs[s].done = 1;
    }
    pthread_mutex_unlock(&dir_lock);
    return ret < 0 ? ret : (long long)out;
}
