// SPDX-License-Identifier: GPL-2.0-or-later
// lock_test (Windows): the locks of src/win32/d1_win.h: how long timed waits take, the mutex kinds, wake-ups;
// and rename() over an existing file, as the F10 settings and the pipeline cache are saved.
//   gcc -O2 -std=gnu11 -Ibuild -Isrc -Isrc/win32 -include d1_win.h -o lock_test tools/lock_test.c -pthread -lshell32 -lws2_32
#include <stdio.h>
#include <stdlib.h>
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
#define OK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static double ms_now(void) {
    LARGE_INTEGER c, f;
    QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f);
    return c.QuadPart * 1000.0 / f.QuadPart;
}
static struct timespec in_ns(long ns) {
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    t.tv_nsec += ns;
    t.tv_sec += t.tv_nsec / 1000000000; t.tv_nsec %= 1000000000;
    return t;
}
static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER, g_r;
static pthread_cond_t g_c = PTHREAD_COND_INITIALIZER;
static int g_n, g_go, g_awake;
static void* adder(void* a) {
    for (int i = 0; i < 200000; i++) {
        pthread_mutex_lock(a); pthread_mutex_lock(a);  // recursive
        g_n++;
        pthread_mutex_unlock(a); pthread_mutex_unlock(a);
    }
    return NULL;
}
static void* waiter(void* a) {
    pthread_mutex_lock(a);
    while (!g_go) OK(pthread_cond_wait(&g_c, a) == 0);
    g_awake++;
    pthread_mutex_unlock(a);
    return NULL;
}
static void* other(void* a) {  // a lock another thread holds
    OK(pthread_mutex_trylock(a) == EBUSY);
    OK(pthread_mutex_unlock(a) == EPERM);
    return NULL;
}
static void put(const char* p, const char* t) { FILE* f = fopen(p, "wb"); OK(f); fputs(t, f); fclose(f); }
static void test_rename(void) {
    char got[8] = {0};
    remove("ren.b"); put("ren.b", "old"); put("ren.a", "new");
    OK(!rename("ren.a", "ren.b"));
    FILE* f = fopen("ren.b", "rb");
    OK(f && fread(got, 1, 7, f) == 3 && !strcmp(got, "new"));
    fclose(f); remove("ren.b");
    errno = 0;
    OK(rename("ren.a", "ren.b") && errno == ENOENT);
    OK(!mkdir("ren.d", 0)); put("ren.b", "old");
    OK(rename("ren.d", "ren.b"));
    remove("ren.b"); _rmdir("ren.d");
}

int main(void) {
    test_rename();
    pthread_t t[4];
    pthread_mutexattr_t at;
    pthread_mutexattr_init(&at);
    pthread_mutexattr_settype(&at, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&g_r, &at);
    pthread_mutexattr_settype(&at, PTHREAD_MUTEX_ERRORCHECK);
    pthread_mutex_t e;
    pthread_mutex_init(&e, &at);
    OK(pthread_mutex_unlock(&e) == EPERM);
    OK(pthread_mutex_lock(&e) == 0 && pthread_mutex_lock(&e) == EDEADLK && pthread_mutex_trylock(&e) == EBUSY);
    pthread_create(&t[0], NULL, other, &e); pthread_join(t[0], NULL);
    OK(pthread_mutex_unlock(&e) == 0 && pthread_mutex_unlock(&e) == EPERM);

    // A normal lock not held: refused, and it still works afterwards.
    OK(pthread_mutex_unlock(&g_m) == EPERM && pthread_cond_wait(&g_c, &g_m) == EPERM);
    OK(pthread_mutex_lock(&g_m) == 0);
    pthread_create(&t[0], NULL, other, &g_m); pthread_join(t[0], NULL);
    OK(pthread_mutex_unlock(&g_m) == 0 && pthread_mutex_trylock(&g_m) == 0 && pthread_mutex_unlock(&g_m) == 0);

    for (int i = 0; i < 4; i++) pthread_create(&t[i], NULL, adder, &g_r);
    for (int i = 0; i < 4; i++) pthread_join(t[i], NULL);
    OK(g_n == 800000);

    // Waiting on a recursive mutex gives it up and takes it back for the same thread.
    for (int i = 0; i < 4; i++) pthread_create(&t[i], NULL, waiter, &g_r);
    Sleep(20);
    pthread_mutex_lock(&g_r); g_go = 1; pthread_cond_broadcast(&g_c); pthread_mutex_unlock(&g_r);
    for (int i = 0; i < 4; i++) pthread_join(t[i], NULL);
    OK(g_awake == 4 && g_r.owner == 0);

    struct timespec past = in_ns(-1000000 + 1000000000); past.tv_sec--;
    pthread_mutex_lock(&g_m);
    OK(pthread_cond_timedwait(&g_c, &g_m, &past) == ETIMEDOUT);
    d1w_timer_init();
    static const double want[] = {0.5, 1, 3, 7, 16};
    int bad = 0;
    for (int i = 0; i < 5; i++) {
        double sum = 0, least = 1e9;
        for (int k = 0; k < 60; k++) {
            struct timespec d = in_ns((long)(want[i] * 1e6));
            double a = ms_now();
            OK(pthread_cond_timedwait(&g_c, &g_m, &d) == ETIMEDOUT);
            a = ms_now() - a;
            sum += a;
            if (a < least) least = a;
        }
        printf("asked %.1f ms: average %.2f, shortest %.2f\n", want[i], sum / 60, least);
        if (sum / 60 > want[i] + 2) bad = 1;
    }
    pthread_mutex_unlock(&g_m);
    puts(bad ? "FAILED: timed waits overshoot by more than 2 ms" : "all passed");
    return bad;
}
