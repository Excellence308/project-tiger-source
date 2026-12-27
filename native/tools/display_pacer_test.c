// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic branch targets in anonymous pages, with the production detour
// generator and deterministic clocks. No executable or Vulkan device needed.
#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <time.h>
#include <x86intrin.h>
#include "../src/detour.c"

static u64 counter, now_ns, wake_ns, delay_ns, spin_step_ns;
static unsigned sleeps, spins;
static int interrupted;
static void (*on_pause_hook)(void);
static int test_now(clockid_t id, struct timespec* t) {
    assert(id == CLOCK_MONOTONIC);
    *t = (struct timespec){(time_t)(now_ns / 1000000000), (long)(now_ns % 1000000000)};
    return 0;
}
static int test_wait(clockid_t id, int flags, const struct timespec* t, struct timespec* rem) {
    assert(id == CLOCK_MONOTONIC && flags == TIMER_ABSTIME && !rem);
    assert(t->tv_nsec >= 0 && t->tv_nsec < 1000000000);
    wake_ns = (u64)t->tv_sec * 1000000000ull + (u64)t->tv_nsec;
    sleeps++;
    if (interrupted) return EINTR;
    now_ns = wake_ns + delay_ns;
    return 0;
}
static void test_pause(void) {
    spins++;
    now_ns += spin_step_ns ? spin_step_ns : 1000;
    if (on_pause_hook) on_pause_hook();
}
#define clock_gettime test_now
#define clock_nanosleep test_wait
#undef _mm_pause
#define _mm_pause test_pause
#undef __rdtsc
#define __rdtsc() counter
#include "../src/d1rate.c"

// Minimal offline Welford jitter, lag-1 autocorrelation, and 1% low helpers.
typedef struct {
    double mean, m2;
    unsigned n;
    double first, last, diff2;
} IntervalJitter;

static void jitter_add(IntervalJitter* j, u64 ns) {
    if (j->n) {
        double step = (double)ns - j->last;
        j->diff2 += step * step;
    } else {
        j->first = (double)ns;
    }
    j->last = (double)ns;
    double d = (double)ns - j->mean;
    j->mean += d / ++j->n;
    j->m2 += d * ((double)ns - j->mean);
}

static double jitter_sd_ms(const IntervalJitter* j) {
    return j->n ? sqrt(j->m2 / j->n) / 1e6 : 0.0;
}

static double jitter_lag1(const IntervalJitter* j) {
    if (j->n < 3 || j->m2 <= 0.0) return 0.0;
    double a = j->first - j->mean, b = j->last - j->mean;
    return 1.0 - (j->diff2 + a * a + b * b) / (2.0 * j->m2);
}

enum { TAIL_CAP = 100 };
typedef struct {
    u64 slow[TAIL_CAP];
    unsigned n;
    IntervalJitter returned;
} IntervalWindow;

static void window_add(IntervalWindow* w, u64 ns) {
    if (w->n < TAIL_CAP || ns > w->slow[TAIL_CAP - 1]) {
        unsigned i = w->n < TAIL_CAP ? w->n : TAIL_CAP - 1;
        while (i && w->slow[i - 1] < ns) {
            w->slow[i] = w->slow[i - 1];
            i--;
        }
        w->slow[i] = ns;
    }
    w->n++;
    jitter_add(&w->returned, ns);
}

static double window_low_fps(const IntervalWindow* w) {
    unsigned k = w->n / 100;
    if (!k) return 0.0;
    if (k > TAIL_CAP) k = TAIL_CAP;
    u64 sum = 0;
    for (unsigned i = 0; i < k; i++) sum += w->slow[i];
    return sum ? 1e9 * k / (double)sum : 0.0;
}

D1Settings g_set;
u64 d1_tsc_freq(void) { return 3000000000; }
void d1_log(const char* fmt, ...) { (void)fmt; }
int d1_mem_valid(u64 addr, u64 len) { (void)addr; (void)len; assert(0); return 0; }
void d1_guards_poll(void) {}
void d1_cloth_tick_boot(void) {}
int d1_interp_boot(void) { return 0; }
u64 d1_flip_count(void) { return 0; }
void d1_mem_hugepage_report(void) {}
Module* d1_module_by_addr(u64 addr) {
    (void)addr;
    static Module m;
    return &m;
}

static u8* at(u64 off) { return (u8*)(EB + off); }
static void map_page(u64 off) {
    void* p = at(off & ~4095ull);
    assert(mmap(p, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) == p);
}

// Call short generated fragments with known registers. Return the arithmetic
// flags and capture both the input and output registers after the detour.
extern u64 run_branch(u8* site, u64* result, int taken, u64 rcx);
extern u64 run_spin(u8* clock, u8* spin, u64* result, float duration);
__asm__(
    ".text\n"
    "run_branch: push %r12; mov $-1,%r12; test %edx,%edx; call *%rdi;"
    "pushfq; pop %rax; mov %rcx,(%rsi); mov %r12,8(%rsi); pop %r12; ret\n"
    "run_spin: push %r14; push %r15; mov $123,%r14; mov $456,%rax; mov $789,%rcx;"
    "call *%rdi; call *%rsi; pushfq; pop %rdi;"
    "mov %r14,(%rdx); mov %rax,8(%rdx); mov %rcx,16(%rdx); mov %r15,24(%rdx);"
    "mov %rdi,%rax; pop %r15; pop %r14; ret\n");

// The stubs are sealed executable only after boot (d1_detour_seal). Here later cases still write them.
static void run_stubs(void) {
    assert(!mprotect(g_guard_page, GUARD_SPACE, PROT_READ | PROT_WRITE | PROT_EXEC));
}

static void check_branch(const u8* original) {
    u8* branch = at(CADENCE_BRANCH);
    u8* add = at(CADENCE_ADD);
    memcpy(branch, cadence_branch, sizeof cadence_branch);
    memcpy(add, original, sizeof cadence_add);
    branch[6] = add[7] = 0xC3; // return at fall-through or after MOV
    branch[2] ^= 1;
    assert(!prepare_render_pacer());
    branch[2] ^= 1;
    assert(prepare_render_pacer());
    install_render_pacer();
    run_stubs();
    assert(!memcmp(add, original, sizeof cadence_add));
    u64 r[2];
    d1_rate_set(60);
    assert(d1_rate_current() == 60 && d1_rate_sim() == 30);
    assert(run_branch(branch, r, 1, -16667ull) & 1); // ADD set carry
    assert(!r[0] && !r[1]);
    assert(run_branch(branch, r, 0, 333) & 64); // fall-through retains ZF
    assert(r[0] == 333 && r[1] == UINT64_MAX);
    assert(run_branch(add + 4, r, 0, 444) & 64); // independent MOV entry
    assert(r[0] == 444 && r[1] == 444);
    d1_rate_set(144);
    run_branch(branch, r, 1, 77);
    assert(r[1] == 77 + 6944);
    d1_rate_set(0);
    run_branch(branch, r, 1, 77);
    assert(d1_rate_current() == 0 && r[1] == 77 && d1_rate_sim() == 30);
}

static void check_spin(void) {
    u8* clock = at(0x5945C7);
    u8* spin = at(0x594BCE);
    memcpy(at(0x5945A6), pacer_clock, sizeof pacer_clock);
    memcpy(at(0x594AFC), pacer_divide, sizeof pacer_divide);
    memcpy(at(0x163EA68), &pacer_scale, sizeof pacer_scale);
    memcpy(at(0x594BC6), pacer_spin, sizeof pacer_spin);
    memcpy(at(0x594C27), pacer_poll, sizeof pacer_poll);
    clock[7] = spin[5] = 0xC3;
    g_immediate = 1;
    setenv("D1_PACER_SLEEP", "0", 1);  // explicit disable leaves guest bytes untouched
    install_pacer_sleep();
    assert(*clock != 0xE9 && *spin != 0xE9);
    unsetenv("D1_PACER_SLEEP");
    g_immediate = 0;  // FIFO flips never install the outer spin sleep
    install_pacer_sleep();
    assert(*clock != 0xE9 && *spin != 0xE9);
    setenv("D1_PACER_SLEEP", "1", 1);
    install_pacer_sleep();
    assert(*clock != 0xE9 && *spin != 0xE9);
    g_immediate = 1;
    *at(0x594C27) ^= 1;
    install_pacer_sleep();
    assert(*clock != 0xE9 && *spin != 0xE9);
    *at(0x594C27) ^= 1;
    install_pacer_sleep();  // explicit D1_PACER_SLEEP=1 enables
    assert(*clock == 0xE9 && *spin == 0xE9);
    memcpy(at(0x5945A6), pacer_clock, sizeof pacer_clock);
    memcpy(at(0x594BC6), pacer_spin, sizeof pacer_spin);
    clock[7] = spin[5] = 0xC3;
    unsetenv("D1_PACER_SLEEP");  // default ON for immediate flips
    install_pacer_sleep();
    assert(*clock == 0xE9 && *spin == 0xE9);
    run_stubs();
    assert(!memcmp(at(0x594C27), pacer_poll, sizeof pacer_poll));

    u64 r[4];
    counter = 456 + 300000;
    now_ns = 999900000;
    run_spin(clock, spin, r, 2000);
    assert(!sleeps);  // still uncapped
    d1_rate_set(60);
    u64 flags = run_spin(clock, spin, r, 2000.75f);
    assert((flags & 1) && !(flags & 64)); // cmp 789,1000001 survived the spin callback
    assert(r[0] == 123 && r[1] == 456 && r[2] == 789 && r[3] == 2000);
    assert(sleeps == 1 && wake_ns == 1001300000); // 2000 - 100 elapsed - 500 guard
    assert(g_pacer_us == 1400 && !g_pacer_late);
    delay_ns = 600000;
    run_spin(clock, spin, r, 1200);
    assert(sleeps == 2 && g_pacer_late == 1 && t_pacer.backoff == 60);
    for (unsigned i = 0; i < 60; ++i) run_spin(clock, spin, r, 1200);
    assert(sleeps == 2 && !t_pacer.backoff);
    run_spin(clock, spin, r, 1200);
    assert(sleeps == 3);
}

static u64 arrive_work(PresentPacer* p, u64 gnm, u64 work) {
    u64 now = gnm + work;
    now_ns = now;
    u64 ready = d1_present_wait(p, now, gnm, now - 50000);
    assert(ready == now_ns && ready >= now);
    p->returned = ready + 100000;  // synthetic time from draw lock to present return
    return ready - now;
}

static u64 arrive(PresentPacer* p, u64 now) {
    return arrive_work(p, now - 2000000, 2000000);
}

static void abort_cap_mid_spin(void) {
    on_pause_hook = NULL;
    d1_rate_set(0);
}

static void check_present(void) {
    PresentPacer p = {0};
    sleeps = spins = delay_ns = spin_step_ns = 0;
    d1_rate_set(60);
    const u64 t = 1000000000, period = 16667000, spin = PACER_SPIN_US * 1000ull;
    const u64 max_age60 = period / 8;

    // Non-immediate (FIFO) flips leave present pacing disabled whatever the setting.
    g_immediate = 0;
    g_set.pace = 0;
    install_present_pacer();
    assert(!g_present_cadence);
    g_set.pace = 3;
    install_present_pacer();
    assert(!g_present_cadence);
    g_set.pace = 2;
    install_present_pacer();
    assert(!g_present_cadence);
    g_set.pace = 1;
    install_present_pacer();
    assert(!g_present_cadence);

    // Off unless asked for: never reads a clock or waits.
    g_immediate = 1;
    g_set.pace = 0;
    {
        install_present_pacer();
        assert(!g_present_cadence && !g_present_mode);
        now_ns = t;
        assert(d1_present_wait(&p, t, t - 1000000, t - 50000) == t && p.result == PACE_OFF);
        assert(!sleeps && !spins);
    }

    // Booting uncapped publishes a zero period (PACE_OFF, zero overhead), and
    // switching to a cap live activates pacing without re-installing.
    atomic_store_explicit(&g_render_fps, 0, memory_order_release);
    g_set.pace = 3;
    install_present_pacer();
    assert(g_present_cadence && (u32)g_present_cadence == 0);
    assert(!arrive(&p, t) && p.result == PACE_OFF);
    d1_rate_set(60);
    assert((u32)g_present_cadence == period);

    // Mode 1 (early) unit tests including hybrid sleep + spin precision.
    g_set.pace = 1;
    install_present_pacer();
    p = (PresentPacer){0};
    assert(!arrive(&p, t) && p.result == PACE_RESET && (u32)p.cadence == period);
    // 700 us wait >= 600 us: sleeps to wake - 500 us, then spins to exact wake.
    assert(arrive(&p, t + period - 800000) == 700000);
    assert(wake_ns == t + period - 100000 - spin && p.result == PACE_WAIT);
    assert(sleeps == 1 && spins > 0);
    assert(!arrive(&p, t + 2 * period + 800000) && p.result == PACE_ON_TIME);
    // Within max_age60 (2.083 ms): hybrid sleep + spin hits target (1.761 ms) without clipping.
    u64 w2 = arrive(&p, t + 3 * period - 2000000);
    assert(w2 >= 1760938 && w2 <= 1760938 + 1000);
    assert(sleeps == 2 && p.result == PACE_WAIT);
    // Beyond max_age60: clamped cleanly to max_age60.
    u64 w3 = arrive(&p, t + 4 * period - 3500000);
    assert(w3 >= max_age60 && w3 <= max_age60 + 1000);
    assert(sleeps == 3 && p.result == PACE_WAIT);

    // Short wait (100..599 us) skips clock_nanosleep and finishes purely via spin.
    unsigned s_before = sleeps, sp_before = spins;
    p = (PresentPacer){0};
    assert(!arrive(&p, t) && p.result == PACE_RESET);
    assert(arrive(&p, t + period - 400000) == 350000 && p.result == PACE_WAIT);
    assert(sleeps == s_before && spins > sp_before);

    // Mid-spin live cap change (F10 -> uncapped) exits immediately with PACE_OFF.
    p = (PresentPacer){0};
    assert(!arrive(&p, t) && p.result == PACE_RESET);
    on_pause_hook = abort_cap_mid_spin;
    u64 aborted = arrive(&p, t + period - 400000);
    assert(!on_pause_hook && aborted < 350000 && p.result == PACE_OFF);
    d1_rate_set(60);

    // A cap round trip without a flip, a missed frame and a failed present
    // must each start over. Preserve the engine's special console period.
    d1_rate_set(0);
    d1_rate_set(60);
    assert(!arrive(&p, t + 4 * period - 1500000) && p.result == PACE_RESET);
    assert(!arrive(&p, t + 7 * period) && p.result == PACE_RESET);
    p.returned = 0;
    assert(!arrive(&p, t + 8 * period - 900000) && p.result == PACE_RESET);
    d1_rate_set(0);
    assert(!arrive(&p, t + 9 * period) && p.result == PACE_OFF);
    d1_rate_set(30);
    assert(!arrive(&p, t + 10 * period) && (u32)p.cadence == 33367000);
    d1_rate_set(240);
    assert(!arrive(&p, t + 11 * period) && p.result == PACE_RESET);
    u64 fast_wait = arrive(&p, t + 11 * period + 4167000 - 700000);
    assert(fast_wait >= 4167000 / 8 && fast_wait <= 4167000 / 8 + 1000);
    assert(d1_rate_sim() == 30);

    d1_rate_set(60);
    const u64 now = 2 * t;
    assert(!arrive(&p, now - period + 800000));
    PresentPacer q = p;
    assert(d1_present_wait(&q, now, 0, 0) == now && q.result == PACE_UNTAGGED);
    q = p;
    assert(d1_present_wait(&q, now, now - period, now - 50000) == now && q.result == PACE_BUSY);
    // Minor video->ready age (1.5 ms < max_age60 = 2.083 ms) must NOT falsely trip PACE_BUSY,
    // while stale age (2.5 ms > max_age60) MUST trip PACE_BUSY.
    q = p;
    now_ns = now;
    assert(d1_present_wait(&q, now, now - 3000000, now - 1500000) > now && q.result == PACE_WAIT);
    q = p;
    assert(d1_present_wait(&q, now, now - 3000000, now - 2500000) == now && q.result == PACE_BUSY);
    q = p;
    q.returned = now - 500000; // GNM already queued before the previous present returned
    assert(!arrive(&q, now) && q.result == PACE_BUSY);
    assert(!arrive(&q, now + period) && q.result == PACE_RESET);

    // Hybrid wakeup tolerance: 400 us kernel delay is absorbed by spin (0 overshoot),
    // 600 us delay (100 us past wake) stays PACE_WAIT, and 1.1 ms delay (600 us past wake)
    // or EINTR trips PACE_MISS and 1 s backoff.
    q = p;
    unsigned before = sleeps;
    sp_before = spins;
    interrupted = 1;
    assert(!arrive(&q, now) && q.result == PACE_MISS && sleeps == before + 1 && spins == sp_before);
    interrupted = 0;
    q = p;
    delay_ns = 400000;
    assert(arrive(&q, now) == 700000 && q.result == PACE_WAIT);
    q = p;
    delay_ns = 600000;
    assert(arrive(&q, now) == 800000 && q.result == PACE_WAIT);
    delay_ns = 1100000;
    assert(arrive(&p, now) == 1300000 && p.result == PACE_MISS);
    assert(!arrive(&p, now + period) && p.result == PACE_BACKOFF);
    assert(!arrive(&p, now + 2 * t) && p.result == PACE_RESET);

    // Periodic arrival jitter with nonzero kernel wakeup delay (absorbed by final spin).
    // A relative limiter would walk later each frame. Compare actual returned intervals.
    delay_ns = 150000;
    IntervalJitter raw = {0}, paced = {0};
    u64 prev = 0, returned = 0, total = 0;
    p = (PresentPacer){0};
    for (unsigned i = 0; i < 3600; i++) {
        u64 at = t + i * period + (i & 1 ? 0 : 1200000);
        u64 wait = arrive(&p, at);
        assert(wait <= max_age60 + 1000);
        total += wait;
        if (i) {
            jitter_add(&raw, at - prev);
            jitter_add(&paced, p.returned - returned);
        }
        prev = at;
        returned = p.returned;
    }
    assert(jitter_sd_ms(&paced) < jitter_sd_ms(&raw) * 0.6);
    assert(total / 3600 < 350000 && fabs(paced.mean - (double)period) < 500);
    for (unsigned i = 0; i < 1000; i++) {
        prev += period;
        u64 wait = arrive(&p, prev);
        if (i > 30) assert(!wait);
    }
}

// Replay identical arrivals, wake delays and post-wait work across modes.
enum Stream { ALTERNATING, BURSTS, SUBMISSIONS, BUSY };
static u64 replay(const char* mode, enum Stream stream, IntervalWindow* window) {
    static const char* names[] = {"alternating", "bursts", "submissions", "busy"};
    g_set.pace = *mode - '0';
    install_present_pacer();
    PresentPacer p = {0};
    const u64 period = render_period_for(60) * 1000;
    u64 total = 0;
    u32 seed = 1;
    delay_ns = 40000;
    for (unsigned i = 0; i <= 3600; ++i) {
        u64 gnm = 1000000000 + i * period, work = 5000000;
        if (stream == BURSTS) {
            gnm += (i * 7 % 11) * 80000;
            work += (i * 3 % 7) * 100000;
            if (i % 120 == 119) work += 6000000;
            else if (i % 24 == 23) work += 3000000;
        } else if (stream == ALTERNATING) {
            if (i & 1) work += 1600000;
        } else {
            // Repeatable producer jitter with constant recording cost, then
            // the same stream with runs of flips too expensive to hold.
            for (int j = 0; j < 4; ++j) {
                seed = seed * 1664525u + 1013904223u;
                gnm += (seed >> 16) * 14;
            }
            if (stream == BUSY && i % 180 >= 160) {
                gnm = 1000000000 + i * period;
                work = period - 1000000;
            }
        }
        u64 prev = p.returned;
        u64 wait = arrive_work(&p, gnm, work);
        u64 cap = *mode == '1' ? period / 8 : period / 4;
        assert(wait <= cap + 1000);
        if (stream == BUSY && i % 180 >= 160) assert(!wait && p.result == PACE_BUSY);
        if (stream == BUSY && i % 180 == 0) assert(!wait && p.result == PACE_RESET);
        total += wait;
        if (i) window_add(window, p.returned - prev);
    }
    assert(fabs(window->returned.mean - (double)period) < (double)(period / 4) / window->n + 500);
    printf("Synthetic %s mode %s: 1%% low %.2f fps, SD %.3f ms, mean wait %.3f ms\n",
           names[stream], mode, window_low_fps(window),
           jitter_sd_ms(&window->returned), total / 1e6 / window->n);
    return total / window->n;
}

// Whatever a mode has learnt, no frame is held past one period after the previous one was let through.
static void check_cap_bound(void) {
    d1_rate_set(60);
    const u64 period = render_period_for(60) * 1000;
    for (char mode = '1'; mode <= '3'; mode++) {
        g_set.pace = mode - '0';
        install_present_pacer();
        PresentPacer p = {0};
        delay_ns = 0;
        u32 seed = 7;
        u64 released = 0;
        for (unsigned i = 0; i < 1200; i++) {
            seed = seed * 1664525u + 1013904223u;
            u64 gnm = 1000000000 + i * period, work = 2000000 + (seed >> 16) * 90;
            u64 arrived = gnm + work;
            arrive_work(&p, gnm, work);
            u64 due = released + period;
            assert(p.released <= (arrived > due ? arrived : due) + 1000);
            released = p.released;
        }
    }
}

static void check_deadline(void) {
    d1_rate_set(60);
    g_decoupled = 0;
    assert(!d1_render_cap());
    g_decoupled = 1;
    assert(d1_render_cap() == 60 && d1_rate_sim() == 30);
    for (enum Stream stream = ALTERNATING; stream <= BUSY; ++stream) {
        IntervalWindow deadline = {0}, adaptive = {0};
        u64 deadline_wait = replay("2", stream, &deadline);
        u64 adaptive_wait = replay("3", stream, &adaptive);
        double low = window_low_fps(&deadline);
        double trial = window_low_fps(&adaptive);
        assert(adaptive_wait < deadline_wait + 250000);
        if (stream == BURSTS || stream == SUBMISSIONS) {
            assert(trial > low);
            assert(jitter_sd_ms(&adaptive.returned) < jitter_sd_ms(&deadline.returned));
        }
        if (stream == SUBMISSIONS) assert(adaptive_wait < 1000000);
        if (stream == SUBMISSIONS || stream == BUSY) continue;
        IntervalWindow early = {0};
        u64 early_wait = replay("1", stream, &early);
        assert(low > window_low_fps(&early) + 1);
        assert(jitter_sd_ms(&deadline.returned) < jitter_sd_ms(&early.returned) * 0.8);
        assert(deadline_wait < early_wait + PACE_MAX_RISE_NS);
        if (stream == ALTERNATING) assert(low > 59.5 && deadline_wait < 850000 && trial > 59.5);
    }

    g_set.pace = 2;
    install_present_pacer();
    // A recording spike longer than the phase reset threshold leaves
    // the producer phase intact. Subsequent early frames shed the delay.
    PresentPacer p = {0};
    const u64 period = render_period_for(60) * 1000, t = 1000000000;
    delay_ns = 0;
    assert(!arrive_work(&p, t, 5000000) && p.result == PACE_RESET);
    assert(!arrive_work(&p, t + period, 11000000) && p.result == PACE_ON_TIME);
    assert(p.phase == t + period);
    PresentPacer after_spike = p;
    u64 wait = arrive_work(&p, t + 2 * period, 5000000);
    assert(wait > 0 && wait <= PACE_MAX_RISE_NS + 1000 && p.result == PACE_WAIT);
    for (unsigned i = 3; i < 180; ++i) {
        u64 next = arrive_work(&p, t + i * period, 5000000);
        assert(next <= wait + 1000 && p.phase == t + i * period);
        wait = next;
    }
    assert(!wait);

    // Bypass stale, queued, failed and discontinuous flips even with
    // a trained deadline. A missed sleep also retires that deadline.
    const u64 gnm = t + 2 * period;
    p = after_spike;
    assert(d1_present_wait(&p, gnm + 5000000, gnm, gnm + 2500000) == gnm + 5000000);
    assert(p.result == PACE_BUSY); // stale (> period / 8) even though the hold budget is larger
    p = after_spike;
    assert(!arrive_work(&p, gnm, period - 1500000) && p.result == PACE_BUSY);
    p = after_spike;
    p.returned = gnm;
    assert(!arrive_work(&p, gnm, 5000000) && p.result == PACE_BUSY);
    p = after_spike;
    p.returned = 0;
    assert(!arrive_work(&p, gnm, 5000000) && p.result == PACE_RESET);
    p = after_spike;
    assert(!arrive_work(&p, gnm + period, 5000000) && p.result == PACE_RESET);
    p = after_spike;
    delay_ns = 1100000;
    assert(arrive_work(&p, gnm, 5000000) && p.result == PACE_MISS);
    assert(!arrive_work(&p, gnm + period, 5000000) && p.result == PACE_BACKOFF);
    delay_ns = 0;
    p = after_spike;
    d1_rate_set(0);
    assert(!d1_render_cap() && !arrive_work(&p, gnm, 5000000) && p.result == PACE_OFF);
    p = after_spike;
    d1_rate_set(60);
    assert(!arrive_work(&p, gnm, 5000000) && p.result == PACE_RESET);
    d1_rate_set(240);
    assert(!arrive_work(&p, gnm + period, 2500000) && p.result == PACE_RESET);
    u64 fast = render_period_for(240) * 1000;
    wait = arrive_work(&p, gnm + period + fast, 1500000);
    assert(wait > 0 && wait <= fast / 4 + 1000 && d1_rate_sim() == 30);
}

static void check_adaptive(void) {
    g_set.pace = 3;
    d1_rate_set(60);
    install_present_pacer();
    const u64 period = render_period_for(60) * 1000, work = 5000000;
    const u64 budget60 = period / 4;
    u64 gnm = 1000000000;
    PresentPacer p = {0}, delayed = {0};
    // Scheduler wakeup jitter must never shift the next deadline or leak into wait
    // when within the final spin window. Train a margin, then drain on a quiet stream.
    for (unsigned i = 0; i < 120; i++, gnm += period) {
        u64 cost = work + (i & 1) * 1600000;
        delay_ns = 0;
        u64 hold = arrive_work(&p, gnm, cost);
        delay_ns = (i % 5) * 80000; // up to 320 us kernel wakeup jitter, absorbed by spin
        u64 dhold = arrive_work(&delayed, gnm, cost);
        assert(dhold == hold);
        assert(delayed.deadline == p.deadline && p.deadline <= gnm + cost + budget60);
        assert(p.margin <= PACE_MAX_MARGIN_NS);
    }
    assert(p.margin > 0 && p.phase == gnm - period);
    PresentPacer trained = p;
    delay_ns = 0;
    for (unsigned i = 0; i < 120; i++) {
        u64 hold = arrive_work(&p, gnm + i * period, work);
        if (!i) assert(hold && hold <= budget60 + 1000);
        if (i >= 80) assert(!hold);
    }
    assert(!p.margin);

    // An early frame arriving inside the jitter margin band holds phase steady
    // without ratcheting p.deadline upward.
    p = trained;
    u64 expected_due = p.deadline + period;
    u64 near_cost = expected_due > gnm + 120000 ? expected_due - gnm - 120000 : work;
    assert(near_cost + p.margin >= expected_due - gnm);
    assert(arrive_work(&p, gnm, near_cost) == 120000 && p.result == PACE_WAIT);
    assert(p.deadline == expected_due);

    // A late frame passes through, a lighter following frame can't inherit
    // the whole spike, and a discontinuity discards both estimates.
    p = trained;
    assert(!arrive_work(&p, gnm, work + 6000000) && p.result == PACE_ON_TIME);
    assert(p.deadline <= trained.deadline + period + PACE_MAX_RISE_NS);
    u64 hold = arrive_work(&p, gnm + period, work);
    assert(hold && hold <= budget60 + 1000 && p.deadline <= p.ready + budget60);
    assert(!arrive_work(&p, gnm + 3 * period, work) && p.result == PACE_RESET);
    assert(!p.margin && p.deadline == p.ready);

    p = trained;
    delay_ns = 1100000;
    assert(arrive_work(&p, gnm, work) && p.result == PACE_MISS);
    delay_ns = 0;
    assert(!arrive_work(&p, gnm + period, work) && p.result == PACE_BACKOFF);
    assert(!arrive_work(&p, gnm + 61 * period, work) && p.result == PACE_RESET && !p.margin);
    p = trained;
    p.returned = 0;
    assert(!arrive_work(&p, gnm, work) && p.result == PACE_RESET && !p.margin);
    p = trained;
    d1_rate_set(0);
    assert(!arrive_work(&p, gnm, work) && p.result == PACE_OFF && !p.deadline);
    d1_rate_set(60);
    assert(!arrive_work(&trained, gnm, work) && trained.result == PACE_RESET && !trained.margin);
    assert(d1_rate_sim() == 30);
}

// Deterministic zero-mean approximate Gaussian sample in ns (sum of 6 uniforms).
static s64 synth_gauss_ns(u32* seed, s64 sd_ns) {
    s64 sum = 0;
    for (int i = 0; i < 6; ++i) {
        *seed = *seed * 1664525u + 1013904223u;
        sum += (s64)((*seed >> 16) & 0xFFFFu) - 32768;
    }
    return (sum * sd_ns) / 46341;
}

static void run_realistic_cap(const char* label, int fps, s64 gnm_sd_ns, s64 work_mean_ns,
                              s64 work_sd_ns, unsigned spike_every, s64 spike_ns,
                              double max_paced_sd_ms, double max_mean_wait_ms) {
    g_set.pace = 3;
    d1_rate_set(fps);
    install_present_pacer();
    assert(g_present_mode == PRESENT_ADAPTIVE);
    const u64 period = render_period_for(fps) * 1000;
    const u64 budget = period / 4 > PACE_MAX_BUDGET_NS ? PACE_MAX_BUDGET_NS : period / 4;
    PresentPacer p = {0};
    IntervalWindow raw_w = {0}, paced_w = {0};
    u32 seed = (u32)(fps * 997 + work_sd_ns / 1000);
    u64 prev_raw = 0, prev_ret = 0, total_wait = 0, max_wait = 0;
    unsigned misses = 0, busy = 0;
    delay_ns = 150000; // realistic 150 us kernel timer wakeup latency, absorbed by spin
    const unsigned N = 3600;
    for (unsigned i = 0; i <= N; ++i) {
        s64 gnm_jit = synth_gauss_ns(&seed, gnm_sd_ns);
        u64 gnm = (u64)(1000000000ll + (s64)i * (s64)period + gnm_jit);
        s64 work = work_mean_ns + synth_gauss_ns(&seed, work_sd_ns);
        if (work < 2000000) work = 2000000;
        if (spike_every && i > 0 && i % spike_every == spike_every / 2) work += spike_ns;
        u64 raw_t = gnm + (u64)work;
        u64 wait = arrive_work(&p, gnm, (u64)work);
        assert(wait <= budget + 1000);
        if (p.result == PACE_MISS) misses++;
        if (p.result == PACE_BUSY) busy++;
        total_wait += wait;
        if (wait > max_wait) max_wait = wait;
        if (i) {
            window_add(&raw_w, raw_t - prev_raw);
            window_add(&paced_w, p.returned - prev_ret);
        }
        prev_raw = raw_t;
        prev_ret = p.returned;
    }
    double raw_sd = jitter_sd_ms(&raw_w.returned);
    double paced_sd = jitter_sd_ms(&paced_w.returned);
    double raw_low = window_low_fps(&raw_w);
    double paced_low = window_low_fps(&paced_w);
    double mean_wait = total_wait / 1e6 / N;
    double raw_r1 = jitter_lag1(&raw_w.returned);
    double paced_r1 = jitter_lag1(&paced_w.returned);
    printf("Realistic %s (%d fps): raw SD %.3f ms (1%% %.2f, r1 %.2f) -> paced SD %.3f ms (1%% %.2f, r1 %.2f), "
           "mean wait %.3f ms (max %.3f ms, misses %u, busy %u)\n",
           label, fps, raw_sd, raw_low, raw_r1, paced_sd, paced_low, paced_r1,
           mean_wait, max_wait / 1e6, misses, busy);
    assert(misses == 0 && busy == 0);
    assert(raw_r1 < -0.40);
    assert(paced_sd < raw_sd * 0.40);
    assert(paced_sd <= max_paced_sd_ms);
    assert(paced_low > raw_low + 0.8);
    assert(mean_wait <= max_mean_wait_ms);
    assert(fabs(paced_w.returned.mean - (double)period) < (double)budget / N + 500);
}

static void check_capped_30_60(void) {
    // 30 FPS high-jitter workload (mean 6 ms, SD 1.2 ms, +6 ms spikes)
    run_realistic_cap("30fps-jitter", 30, 300000, 6000000, 1200000, 90, 6000000, 0.70, 1.70);
    // 30 FPS steady workload (mean 6 ms, SD 0.8 ms, rare +6 ms spike)
    run_realistic_cap("30fps-steady", 30, 250000, 6000000, 800000, 150, 6000000, 0.55, 1.25);
    // 60 FPS realistic workload (mean 5 ms, SD 0.8 ms, +4.5 ms spikes)
    run_realistic_cap("60fps-jitter", 60, 200000, 5000000, 800000, 120, 4500000, 0.40, 1.50);

    // Realistic Cosmodrome 30 FPS trace: moderate jitter + isolated +4 ms spikes +
    // 3-frame +4.5 ms traversal bursts. Wall-time decay and 5 ms budget bound both
    // mean and worst-case hold without sacrificing smoothness.
    {
        g_set.pace = 3;
        d1_rate_set(30);
        install_present_pacer();
        const u64 p30 = render_period_for(30) * 1000;
        const u64 budget = p30 / 4 > PACE_MAX_BUDGET_NS ? PACE_MAX_BUDGET_NS : p30 / 4;
        PresentPacer cp = {0};
        IntervalWindow raw_w = {0}, paced_w = {0};
        u32 seed = 777777;
        u64 prev_raw = 0, prev_ret = 0, total_wait = 0, max_wait = 0;
        unsigned misses = 0, busy = 0;
        delay_ns = 150000;
        const unsigned N = 3600;
        for (unsigned i = 0; i <= N; ++i) {
            s64 gnm_jit = synth_gauss_ns(&seed, 300000);
            u64 gnm = (u64)(1000000000ll + (s64)i * (s64)p30 + gnm_jit);
            s64 work = 6500000 + synth_gauss_ns(&seed, 1050000);
            if (i > 0 && (i % 150 >= 70 && i % 150 <= 72)) work += 4500000;
            else if (i > 0 && i % 55 == 27) work += 4000000;
            if (work < 2500000) work = 2500000;
            u64 raw_t = gnm + (u64)work;
            u64 wait = arrive_work(&cp, gnm, (u64)work);
            assert(wait <= budget + 1000);
            if (cp.result == PACE_MISS) misses++;
            if (cp.result == PACE_BUSY) busy++;
            total_wait += wait;
            if (wait > max_wait) max_wait = wait;
            if (i) {
                window_add(&raw_w, raw_t - prev_raw);
                window_add(&paced_w, cp.returned - prev_ret);
            }
            prev_raw = raw_t;
            prev_ret = cp.returned;
        }
        double raw_sd = jitter_sd_ms(&raw_w.returned);
        double paced_sd = jitter_sd_ms(&paced_w.returned);
        double raw_low = window_low_fps(&raw_w);
        double paced_low = window_low_fps(&paced_w);
        double mean_wait = total_wait / 1e6 / N;
        printf("Realistic 30fps-cosmodrome (30 fps): raw SD %.3f ms (1%% %.2f) -> paced SD %.3f ms (1%% %.2f), "
               "mean wait %.3f ms (max %.3f ms, misses %u, busy %u)\n",
               raw_sd, raw_low, paced_sd, paced_low, mean_wait, max_wait / 1e6, misses, busy);
        assert(misses == 0 && busy == 0);
        assert(paced_sd < raw_sd * 0.36 && paced_sd <= 0.65);
        assert(paced_low > raw_low + 1.0);
        assert(mean_wait <= 1.70 && max_wait <= PACE_MAX_BUDGET_NS + 1000);
    }

    // 30 FPS single-spike latency discipline: one +6 ms spike cannot lift hold
    // latency beyond PACE_MAX_RISE_NS (2 ms), and wall-time decay drains quiet
    // frames back to 0 within ~1 s (under 40 frames).
    g_set.pace = 3;
    d1_rate_set(30);
    install_present_pacer();
    const u64 p30 = render_period_for(30) * 1000, base = 1000000000, work = 6000000;
    PresentPacer p = {0};
    delay_ns = 0;
    assert(!arrive_work(&p, base, work) && p.result == PACE_RESET);
    assert(!arrive_work(&p, base + p30, work + 6000000) && p.result == PACE_ON_TIME);
    u64 after = arrive_work(&p, base + 2 * p30, work);
    assert(after > 0 && after <= PACE_MAX_RISE_NS + 1000);
    for (unsigned i = 3; i < 90; ++i) {
        u64 w = arrive_work(&p, base + i * p30, work);
        if (i >= 40) assert(!w);
    }
    assert(!p.margin);
}

int main(void) {
    DisplayPacer p;
#define BUDGET(start, us, delta) pacer_budget(&(DisplayPacer){123, 456, 0}, 60, start, us, 456 + (delta), d1_tsc_freq())
    assert(!BUDGET(122, 1500, 0) && !BUDGET(123, 1500, -1));
    assert(!BUDGET(123, NAN, 0) && !BUDGET(123, 3001, 0));
    assert(!BUDGET(123, 599, 0) && !BUDGET(123, 600, 1));
    assert(!BUDGET(123, 1500, 5000000) && !BUDGET(123, 1500, 50000000));
    assert(BUDGET(123, 3000, 0) == 2500);
    p = (DisplayPacer){123, 456, 0};
    assert(pacer_budget(&p, 60, 123, 600, 456, d1_tsc_freq()) == 100);
    assert(!pacer_budget(&p, 60, 123, 600, 456, d1_tsc_freq()));
    map_page(CADENCE_ADD);
    map_page(0x163EA68);
    g_target = g_sim_rate = 30;
    g_decoupled = 1;
    check_branch(cadence_add);
    check_branch(cadence_add60);
    if (__builtin_cpu_supports("avx")) check_spin();
    else puts("Skipping detour execution: AVX unavailable");
    check_present();
    check_cap_bound();
    check_deadline();
    check_adaptive();
    check_capped_30_60();
    puts("Display pacer OK");
    return 0;
}
