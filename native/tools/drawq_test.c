// SPDX-License-Identifier: GPL-2.0-or-later
// The queue between the thread that reads the command stream and the one that records draws (src/drawq.c): order and
// contents through a small, always full queue, drain, sleeping while idle, stop and start again.
#define _GNU_SOURCE
#ifdef NDEBUG
#error Build with assertions enabled
#endif
#include <assert.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include "../src/win32.c"
// What the rest of win32.c calls; the locks use none of it.
const char* g_userdir = ".";
void d1_log(const char* fmt, ...) { (void)fmt; }
Module* d1_module_by_addr(u64 a) { (void)a; return NULL; }
void d1_crash_report(const char* w, u64 a, u64 b, u64 c, u64 d, u64 e, u64 f, int g) { (void)w; (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; }
u64 d1_tsc_freq(void) { return 1; }
int d1n_close(int fd) { (void)fd; return -2; }
int d1n_is_net_fd(int fd) { (void)fd; return 0; }
long long d1n_send(int fd, const void* b, size_t n, int f) { (void)fd; (void)b; (void)n; (void)f; return -1; }
long long d1n_recv(int fd, void* b, size_t n, int f) { (void)fd; (void)b; (void)n; (void)f; return -1; }
#endif
#include "../src/drawq.c"

typedef struct { u64 seq; u32 n; u8 data[]; } Msg;
static u64 g_ran, g_bytes;  // the running thread's; read by the other only after a drain or a stop
static u32 rnd(u32* s) { *s ^= *s << 13; *s ^= *s >> 17; *s ^= *s << 5; return *s; }
static void nap(void) { struct timespec t = {0, 200000}; nanosleep(&t, NULL); }
static void run(u32 kind, void* body) {
    Msg* m = body;
    assert(kind == DQ_USER + m->seq % 3 && m->seq == g_ran);
    for (u32 i = 0; i < m->n; i++) assert(m->data[i] == (u8)(m->seq + i));
    g_ran++;
    g_bytes += m->n;
    if (m->seq % 5000 == 77) nap();  // the queue fills up and the other side goes to sleep
}
static u64 cpu_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t);
    return (u64)t.tv_sec * 1000000000ull + t.tv_nsec;
}

int main(void) {
    static DrawQ q;
    u32 s = 1;
    for (int round = 0; round < 3; round++) {
        assert(!dq_start(&q, 65536, run));
        g_ran = g_bytes = 0;
        u64 sent = 0;
        for (u64 i = 0; i < 200000; i++) {
            u32 r = rnd(&s), n = r % 1000 == 0 ? DQ_MAX - sizeof(Msg) : r % 600;
            Msg* m = dq_put(&q, DQ_USER + i % 3, sizeof(Msg) + n);
            assert(!((uintptr_t)m & 15));
            m->seq = i; m->n = n;
            for (u32 k = 0; k < n; k++) m->data[k] = (u8)(i + k);
            sent += n;
            if (r % 4096 == 1) { dq_drain(&q); assert(g_ran == i + 1 && g_bytes == sent); }
            if (r % 9000 == 2) { dq_send(&q); nap(); }  // the running thread goes to sleep
        }
        assert(q.waits);
        dq_drain(&q);
        assert(g_ran == 200000 && g_bytes == sent);
        u64 c0 = cpu_ns();
        for (int i = 0; i < 500; i++) nap();
        assert(cpu_ns() - c0 < 60000000);  // idle for 100 ms or more: neither side spins
        Msg* m = dq_put(&q, DQ_USER + 200000 % 3, sizeof(Msg));
        m->seq = 200000; m->n = 0;
        dq_stop(&q);  // runs what was put, then ends
        assert(g_ran == 200001);
    }
    printf("drawq: order, full queue, drain, idle sleep, stop: ok\n");
    return 0;
}
