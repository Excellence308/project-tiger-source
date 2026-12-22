// SPDX-License-Identifier: GPL-2.0-or-later
// d1native on Windows (MinGW-w64): the POSIX names the sources use, mapped onto win32.c.
// Force-included (-include) before every source file; it never includes <windows.h>, whose
// macros (near, far, ...) would clash with the sources.
#pragma once
#include <direct.h>
#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <malloc.h>
#include <pthread.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

// ---- clocks. CLOCK_MONOTONIC reads the wall clock on purpose: the sources build wait deadlines from it and from
// CLOCK_REALTIME, and d1w_cond_timedwait takes one clock.
// shortcut: a wall-clock step moves those deadlines, when it matters give the conditions their clock.
#undef CLOCK_REALTIME
#undef CLOCK_MONOTONIC
#undef CLOCK_PROCESS_CPUTIME_ID
#undef CLOCK_THREAD_CPUTIME_ID
#define CLOCK_REALTIME 0
#define CLOCK_MONOTONIC 1
#define CLOCK_PROCESS_CPUTIME_ID 2
#define CLOCK_THREAD_CPUTIME_ID 3
#define CLOCK_MONOTONIC_RAW 4   // QueryPerformanceCounter
#define TIMER_ABSTIME 1
typedef int d1w_clockid_t;
#define clockid_t d1w_clockid_t
int d1w_clock_gettime(int clk, struct timespec* ts);
int d1w_clock_nanosleep(int clk, int flags, const struct timespec* rq, struct timespec* rm);
int d1w_nanosleep(const struct timespec* rq, struct timespec* rm);
#define clock_gettime d1w_clock_gettime
#define clock_nanosleep d1w_clock_nanosleep
#define nanosleep d1w_nanosleep
static inline int d1w_condattr_setclock(pthread_condattr_t* a, int c) { return 0; }  // every clock is the wall clock above
#define pthread_condattr_setclock(a, c) d1w_condattr_setclock((a), (c))

// ---- locks: Windows' own. winpthreads' timed waits overshoot: 1 ms took 11 ms and 3 ms took 6 (measured with the
// 0.5 ms timer set), so a game thread that naps until its next frame overslept it.
typedef struct { void* srw; unsigned owner; int count, type; } d1w_mutex_t;  // all zero: a normal mutex
typedef struct { void* cv; } d1w_cond_t;
int d1w_mutex_lock(d1w_mutex_t* m);
int d1w_mutex_trylock(d1w_mutex_t* m);
int d1w_mutex_unlock(d1w_mutex_t* m);
int d1w_cond_wait(d1w_cond_t* c, d1w_mutex_t* m, const struct timespec* deadline);  // NULL: no deadline
int d1w_cond_wake(d1w_cond_t* c, int all);
static inline int d1w_mutex_init(d1w_mutex_t* m, const int* type) { *m = (d1w_mutex_t){.type = type ? *type : 0}; return 0; }
static inline int d1w_no_op(const void* p) { (void)p; return 0; }
static inline int d1w_mutexattr_settype(int* a, int type) { *a = type; return 0; }
static inline int d1w_cond_init(d1w_cond_t* c, const void* a) { (void)a; c->cv = 0; return 0; }
#undef PTHREAD_MUTEX_INITIALIZER
#undef PTHREAD_COND_INITIALIZER
#undef PTHREAD_MUTEX_NORMAL
#undef PTHREAD_MUTEX_ERRORCHECK
#undef PTHREAD_MUTEX_RECURSIVE
#define PTHREAD_MUTEX_INITIALIZER {0}
#define PTHREAD_COND_INITIALIZER {0}
#define PTHREAD_MUTEX_NORMAL 0
#define PTHREAD_MUTEX_ERRORCHECK 1
#define PTHREAD_MUTEX_RECURSIVE 2
#define pthread_mutex_t d1w_mutex_t
#define pthread_cond_t d1w_cond_t
#define pthread_mutexattr_t int
#define pthread_mutexattr_init(a) (*(a) = 0)
#define pthread_mutexattr_settype(a, t) d1w_mutexattr_settype((a), (t))
#define pthread_mutexattr_destroy(a) ((void)(a))
#define pthread_mutex_init(m, a) d1w_mutex_init((m), (a))
#define pthread_mutex_destroy(m) d1w_no_op(m)
#define pthread_mutex_lock(m) d1w_mutex_lock(m)
#define pthread_mutex_trylock(m) d1w_mutex_trylock(m)
#define pthread_mutex_unlock(m) d1w_mutex_unlock(m)
#define pthread_cond_init(c, a) d1w_cond_init((c), (a))
#define pthread_cond_destroy(c) d1w_no_op(c)
#define pthread_cond_wait(c, m) d1w_cond_wait((c), (m), NULL)
#define pthread_cond_timedwait(c, m, d) d1w_cond_wait((c), (m), (d))
#define pthread_cond_signal(c) d1w_cond_wake((c), 0)
#define pthread_cond_broadcast(c) d1w_cond_wake((c), 1)

// ---- threads
int d1w_thread_setname(pthread_t t, const char* name);
int d1w_gettid(void);
#define pthread_setname_np(t, n) d1w_thread_setname((t), (n))
#define gettid() d1w_gettid()

// ---- files: 64-bit offsets, binary mode, no fds for directories
#undef stat
#undef fstat
#define stat _stat64
/* fstat: see the descriptors block below */
#define lseek _lseeki64
#define O_NONBLOCK 0
#define O_SYNC 0
#define O_DIRECTORY 0
#define O_CLOEXEC O_BINARY   // every open() is binary
#define fsync(fd) _commit(fd)
#define ftruncate(fd, len) (_chsize_s((fd), (len)) ? -1 : 0)
#define mkdir(p, m) _mkdir(p)
#define realpath(p, r) ((void)(r), _fullpath(NULL, (p), 0))
#define aligned_alloc(a, n) _aligned_malloc((n), (a))  // never freed by the sources
#define _SC_NPROCESSORS_ONLN 1
#define _SC_CLK_TCK 2
long d1w_sysconf(int name);
#define sysconf d1w_sysconf
long long pread(int fd, void* buf, size_t n, long long off);
long long pwrite(int fd, const void* buf, size_t n, long long off);
int d1w_truncate(const char* path, long long len);
#define truncate d1w_truncate
int d1w_rename(const char* from, const char* to);
#define rename(from, to) d1w_rename((from), (to))   // over an existing file, as on Linux: Windows refuses

// ---- descriptors: sockets, epolls and directories share the int space with files (win32.c, win_net.c)
int d1w_open(const char* path, int flags, ...);
int d1w_close(int fd);
long long d1w_read(int fd, void* b, size_t n);
long long d1w_write(int fd, const void* b, size_t n);
int d1w_fstat(int fd, struct _stat64* st);
long long d1w_getdents(int fd, unsigned char* buf, unsigned long long nbytes);
#define open d1w_open
#define close(fd) d1w_close(fd)
#define read(fd, b, n) d1w_read((fd), (b), (n))
#define write(fd, b, n) d1w_write((fd), (b), (n))
#undef fstat
#define fstat d1w_fstat
