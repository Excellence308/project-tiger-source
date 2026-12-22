// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic branch targets in anonymous pages, with the production detour
// generator and deterministic clocks. No executable or Vulkan device needed.
#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <stdarg.h>
#include <time.h>
#include <x86intrin.h>
#include "../src/detour.c"

static u64 counter, now_ns, wake_ns, delay_ns;
static unsigned sleeps;
static int interrupted;
static int test_now(clockid_t id, struct timespec* t) {
    assert(id == CLOCK_MONOTONIC);
    *t = (struct timespec){now_ns / 1000000000, now_ns % 1000000000};
    return 0;
}
static int test_wait(clockid_t id, int flags, const struct timespec* t, struct timespec* rem) {
    assert(id == CLOCK_MONOTONIC && flags == TIMER_ABSTIME && !rem);
    assert(t->tv_nsec >= 0 && t->tv_nsec < 1000000000);
    wake_ns = t->tv_sec * 1000000000ull + t->tv_nsec;
    sleeps++;
    if (interrupted) return EINTR;
    now_ns = wake_ns + delay_ns;
    return 0;
}
#define clock_gettime test_now
#define clock_nanosleep test_wait
#undef __rdtsc
#define __rdtsc() counter
#include "../src/d1rate.c"

u64 d1_tsc_freq(void) { return 3000000000; }
static char report[4096];
void d1_log(const char* fmt, ...) {
    if (strncmp(fmt, "[frame-ready]", 13)) return;
    va_list ap;
    va_start(ap, fmt);
    size_t len = strlen(report);
    int n = vsnprintf(report + len, sizeof report - len, fmt, ap);
    va_end(ap);
    assert(n > 0 && (size_t)n < sizeof report - len);
}
int d1_mem_valid(u64 addr, u64 len) { assert(0); return 0; }
Module* d1_module_by_addr(u64 addr) {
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

static void check_branch(const u8* original) {
    u8* branch = at(CADENCE_BRANCH);
    u8* add = at(CADENCE_ADD);
    memcpy(branch, cadence_branch, sizeof cadence_branch);
    memcpy(add, original, sizeof cadence_add);
    branch[6] = add[7] = 0xC3; // return at fall-through or after MOV
    branch[2] ^= 1;
    assert(!install_render_pacer());
    branch[2] ^= 1;
    assert(install_render_pacer());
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
    setenv("D1_PACER_SLEEP", "0", 1);
    install_pacer_sleep();
    assert(*clock != 0xE9 && *spin != 0xE9);
    setenv("D1_PACER_SLEEP", "1", 1);
    g_immediate = 0;
    install_pacer_sleep();
    assert(*clock != 0xE9 && *spin != 0xE9);
    g_immediate = 1;
    *at(0x594C27) ^= 1;
    install_pacer_sleep();
    assert(*clock != 0xE9 && *spin != 0xE9);
    *at(0x594C27) ^= 1;
    install_pacer_sleep();
    assert(*clock == 0xE9 && *spin == 0xE9);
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

static void check_present(void) {
    PresentPacer p = {0};
    sleeps = delay_ns = 0;
    d1_rate_set(60);
    const u64 t = 1000000000, period = 16667000;
    unsetenv("D1_PRESENT_PACE");
    install_present_pacer();
    assert(!g_present_cadence);
    setenv("D1_PRESENT_PACE", "20", 1);
    install_present_pacer();
    assert(!g_present_cadence);
    setenv("D1_PRESENT_PACE", "3x", 1);
    install_present_pacer();
    assert(!g_present_cadence);
    g_immediate = 0;
    setenv("D1_PRESENT_PACE", "3", 1);
    install_present_pacer();
    assert(!g_present_cadence);
    setenv("D1_PRESENT_PACE", "2", 1);
    install_present_pacer();
    assert(!g_present_cadence);
    setenv("D1_PRESENT_PACE", "1", 1);
    install_present_pacer();
    assert(!g_present_cadence);
    g_immediate = 1;
    install_present_pacer();
    assert(!arrive(&p, t) && p.result == PACE_RESET && (u32)p.cadence == period);
    assert(arrive(&p, t + period - 800000) == 700000);
    assert(wake_ns == t + period - 100000 && p.result == PACE_WAIT);
    assert(!arrive(&p, t + 2 * period + 800000) && p.result == PACE_ON_TIME);
    assert(arrive(&p, t + 3 * period - 2000000) == 1000000);
    assert(sleeps == 2);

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
    assert(arrive(&p, t + 11 * period + 4167000 - 700000) == 4167000 / 16);
    assert(d1_rate_sim() == 30);

    d1_rate_set(60);
    const u64 now = 2 * t;
    assert(!arrive(&p, now - period + 800000));
    PresentPacer q = p;
    assert(d1_present_wait(&q, now, 0, 0) == now && q.result == PACE_UNTAGGED);
    q = p;
    assert(d1_present_wait(&q, now, now - period, now - 50000) == now && q.result == PACE_BUSY);
    q = p;
    assert(d1_present_wait(&q, now, now - 3000000, now - 2000000) == now && q.result == PACE_BUSY);
    q = p;
    q.returned = now - 500000; // GNM already queued before the previous present returned
    assert(!arrive(&q, now) && q.result == PACE_BUSY);
    assert(!arrive(&q, now + period) && q.result == PACE_RESET);

    q = p;
    unsigned before = sleeps;
    interrupted = 1;
    assert(!arrive(&q, now) && q.result == PACE_MISS && sleeps == before + 1);
    interrupted = 0;
    delay_ns = 600000;
    assert(arrive(&p, now) == 1300000 && p.result == PACE_MISS);
    assert(!arrive(&p, now + period) && p.result == PACE_BACKOFF);
    assert(!arrive(&p, now + 2 * t) && p.result == PACE_RESET);

    // Periodic arrival jitter with a nonzero scheduler delay. A relative
    // limiter would walk later each frame. Compare actual returned intervals.
    delay_ns = 40000;
    FrameJitter raw = {0}, paced = {0};
    u64 prev = 0, returned = 0, total = 0;
    p = (PresentPacer){0};
    for (unsigned i = 0; i < 3600; i++) {
        u64 at = t + i * period + (i & 1 ? 0 : 1200000);
        u64 wait = arrive(&p, at);
        assert(wait <= 1000000 + delay_ns);
        total += wait;
        if (i) {
            frame_jitter_add(&raw, at - prev);
            frame_jitter_add(&paced, p.returned - returned);
        }
        prev = at;
        returned = p.returned;
    }
    assert(frame_jitter_ms(&paced) < frame_jitter_ms(&raw) * 0.6);
    assert(total / 3600 < 350000 && fabs(paced.mean - period) < 500);
    for (unsigned i = 0; i < 1000; i++) {
        prev += period;
        u64 wait = arrive(&p, prev);
        if (i > 30) assert(!wait);
    }
}

// Replay identical arrivals, wake delays and post-wait work across modes.
enum Stream { ALTERNATING, BURSTS, SUBMISSIONS, BUSY };
static u64 replay(const char* mode, enum Stream stream, FrameWindow* window) {
    static const char* names[] = {"alternating", "bursts", "submissions", "busy"};
    setenv("D1_PRESENT_PACE", mode, 1);
    install_present_pacer();
    PresentPacer p = {0}, observed = {0};
    ReadyStats stats[READY_BUCKETS] = {0};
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
        // Replay the same stream with instrumentation. Every decision and
        // return timestamp must agree, including busy bursts and recovery.
        if (*mode == '3') {
            assert(!p.due);
            g_ready_stats = 1;
            assert(arrive_work(&observed, gnm, work) == wait);
            g_ready_stats = 0;
            assert(observed.result == p.result && observed.returned == p.returned);
            assert(observed.deadline == p.deadline && observed.phase == p.phase);
            if (p.result == PACE_BUSY) assert(!observed.due);
            FrameWork f = {.flip.gnm_ns = gnm, .video_ns = gnm + work - 50000};
            d1_ready_add(stats, &observed, &f);
        }
        assert(wait <= (*mode == '1' ? 1000000 : 2000000) + delay_ns);
        if (stream == BUSY && i % 180 >= 160) assert(!wait && p.result == PACE_BUSY);
        if (stream == BUSY && i % 180 == 0) assert(!wait && p.result == PACE_RESET);
        total += wait;
        if (i) frame_window_add(window, p.returned - prev, &(PresentSample){0});
    }
    if (*mode == '3') assert(stats[READY_ON_TIME].n && stats[READY_LATE].n);
    assert(fabs(window->returned.mean - period) < 1000);
    printf("Synthetic %s mode %s: 1%% low %.2f fps, SD %.3f ms, mean wait %.3f ms\n",
           names[stream], mode, frame_low(window, window->n / 100),
           frame_jitter_ms(&window->returned), total / 1e6 / window->n);
    return total / window->n;
}

static void check_deadline(void) {
    d1_rate_set(60);
    g_decoupled = 0;
    assert(!d1_render_cap());
    g_decoupled = 1;
    assert(d1_render_cap() == 60 && d1_rate_sim() == 30);
    for (enum Stream stream = ALTERNATING; stream <= BUSY; ++stream) {
        FrameWindow deadline = {0}, adaptive = {0};
        u64 deadline_wait = replay("2", stream, &deadline);
        u64 adaptive_wait = replay("3", stream, &adaptive);
        double low = frame_low(&deadline, deadline.n / 100);
        double trial = frame_low(&adaptive, adaptive.n / 100);
        assert(adaptive_wait < deadline_wait + 250000);
        if (stream == BURSTS || stream == SUBMISSIONS) {
            assert(trial > low);
            assert(frame_jitter_ms(&adaptive.returned) < frame_jitter_ms(&deadline.returned));
        }
        if (stream == SUBMISSIONS) assert(adaptive_wait < 1000000);
        if (stream == SUBMISSIONS || stream == BUSY) continue;
        FrameWindow early = {0};
        u64 early_wait = replay("1", stream, &early);
        assert(low > frame_low(&early, early.n / 100) + 1);
        assert(frame_jitter_ms(&deadline.returned) < frame_jitter_ms(&early.returned) * 0.8);
        assert(deadline_wait < early_wait + 1000000);
        if (stream == ALTERNATING) assert(low > 59.5 && deadline_wait < 850000 && trial > 59.5);
    }

    setenv("D1_PRESENT_PACE", "2", 1);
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
    assert(wait > 0 && wait <= 1000000 && p.result == PACE_WAIT);
    for (unsigned i = 3; i < 180; ++i) {
        u64 next = arrive_work(&p, t + i * period, 5000000);
        assert(next <= wait && p.phase == t + i * period);
        wait = next;
    }
    assert(!wait);

    // Bypass stale, queued, failed and discontinuous flips even with
    // a trained deadline. A missed sleep also retires that deadline.
    const u64 gnm = t + 2 * period;
    p = after_spike;
    assert(d1_present_wait(&p, gnm + 5000000, gnm, gnm + 3800000) == gnm + 5000000);
    assert(p.result == PACE_BUSY); // stale even though the hold budget is larger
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
    delay_ns = 600000;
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
    assert(wait > 0 && wait <= fast / 8 && d1_rate_sim() == 30);
}

static void check_adaptive(void) {
    setenv("D1_PRESENT_PACE", "3", 1);
    d1_rate_set(60);
    install_present_pacer();
    const u64 period = render_period_for(60) * 1000, work = 5000000;
    u64 gnm = 1000000000;
    PresentPacer p = {0}, delayed = {0};
    // Scheduler jitter must never shift the next deadline. Train a margin
    // with alternating arrivals, then let it drain on a quiet stream.
    for (unsigned i = 0; i < 120; i++, gnm += period) {
        u64 cost = work + (i & 1) * 1600000;
        delay_ns = 0;
        u64 hold = arrive_work(&p, gnm, cost);
        delay_ns = (i % 5) * 50000;
        assert(arrive_work(&delayed, gnm, cost) == (hold ? hold + delay_ns : 0));
        assert(delayed.deadline == p.deadline && p.deadline <= gnm + cost + 2000000);
        assert(p.margin <= 250000);
    }
    assert(p.margin > 0 && p.phase == gnm - period);
    PresentPacer trained = p;
    delay_ns = 0;
    for (unsigned i = 0; i < 120; i++) {
        u64 hold = arrive_work(&p, gnm + i * period, work);
        if (!i) assert(hold && hold <= 2000000);
        if (i >= 80) assert(!hold);
    }
    assert(!p.margin);

    // A late frame passes through, a lighter following frame can't inherit
    // the whole spike, and a discontinuity discards both estimates.
    p = trained;
    assert(!arrive_work(&p, gnm, work + 6000000) && p.result == PACE_ON_TIME);
    assert(p.deadline <= trained.deadline + period + 1000000);
    u64 hold = arrive_work(&p, gnm + period, work);
    assert(hold && hold <= 2000000 && p.deadline <= p.ready + 2000000);
    assert(!arrive_work(&p, gnm + 3 * period, work) && p.result == PACE_RESET);
    assert(!p.margin && p.deadline == p.ready);

    p = trained;
    delay_ns = 600000;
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

static void check_readiness(void) {
    const u64 period = render_period_for(60) * 1000, t = 1000000000, work = 5000000;
    setenv("D1_READY_STATS", "1x", 1);
    install_present_pacer();
    assert(!g_ready_stats);
    setenv("D1_READY_STATS", "1", 1);
    setenv("D1_PRESENT_PACE", "2", 1);
    install_present_pacer();
    assert(!g_ready_stats);
    setenv("D1_PRESENT_PACE", "3", 1);
    install_present_pacer();
    assert(g_ready_stats);
    ReadyStats stats[READY_BUCKETS] = {0};
    PresentPacer p = {0};
    delay_ns = 0;
    assert(!arrive_work(&p, t, work) && !p.due);

    // A late producer moves the next target. Its own overrun uses the
    // original prediction. All intervals refer to the same submitted flip.
    u64 gnm = t + period + 1500000;
    assert(!arrive_work(&p, gnm, work) && p.due == t + period + work);
    assert(p.deadline > p.due && p.ready == gnm + work);
    FrameWork f = {.flip.gnm_ns = gnm, .video_ns = p.ready - 50000,
                   .runqueue_valid = 1, .first_command_ns = gnm + 4500000};
    InputTiming* in = &f.flip.input;
    in->view_ns = gnm - 4000000;
    in->guest_ns[GUEST_DEQUEUE] = gnm - 2000000;
    in->guest_ns[GUEST_READY] = gnm - 100000;
    in->gate = (GateTiming){.tracked = 1, .sleep_ns = 1800000};
    d1_ready_add(stats, &p, &f);
    ReadyStats* l = &stats[READY_LATE];
    assert(l->n == 1 && l->distance == 1500000 && l->peak == l->distance);
    assert(l->matched == 1 && l->view_gate == 2000000 && l->gate == 1900000);
    assert(l->gate_sleep == 1800000 && l->gate_gnm == 100000 && l->gnm_ready == work);
    assert(l->split == 1 && l->gnm_first == 4500000 && l->first_video == 450000);
    assert(l->gnm_video == 4950000 && l->video_ready == 50000);
    d1_ready_report(stats);
    assert(strstr(report, "overrun ms mean 1.500") && strstr(report, "view to deadline 7.500"));

    // Partial samples only affect their own denominators.
    f.first_command_ns = f.video_ns + 1;
    in->gate.sleep_ns = 2000000;
    d1_ready_add(stats, &p, &f);
    in->view_ns = 0;
    in->gate.sleep_ns = 0;
    d1_ready_add(stats, &p, &f);
    assert(l->n == 3 && l->matched == 1 && l->split == 1);
    PresentPacer failed = p;
    failed.returned = 0;
    d1_ready_add(stats, &failed, &f);
    f.video_ns = gnm - 1;
    d1_ready_add(stats, &p, &f);
    assert(l->n == 3);

    // A late wake is still an early arrival. Backoff and busy bypasses
    // must clear the observation even though p->ready can remain populated.
    PresentPacer q = p;
    gnm = t + 2 * period;
    delay_ns = 600000;
    assert(arrive_work(&q, gnm, work) && q.result == PACE_MISS && q.returned > q.due);
    f = (FrameWork){.flip.gnm_ns = gnm, .video_ns = q.ready - 50000};
    d1_ready_add(stats, &q, &f);
    assert(stats[READY_ON_TIME].n == 1 && stats[READY_ON_TIME].distance == 1000000);
    assert(!arrive_work(&q, gnm + period, work) && q.result == PACE_BACKOFF && !q.due);
    delay_ns = 0;
    q = p;
    assert(!arrive_work(&q, gnm, period - 1000000) && q.result == PACE_BUSY && !q.due);
    q = p;
    assert(d1_present_wait(&q, gnm + work, 0, 0) == gnm + work && !q.due);
    q = p;
    assert(!arrive_work(&q, gnm + period, work) && q.result == PACE_RESET);
    f = (FrameWork){.flip.gnm_ns = gnm + period, .video_ns = q.ready - 50000};
    d1_ready_add(stats, &q, &f);
    assert(stats[READY_PHASE_BREAK].n == 1 && l->n == 3);
    d1_rate_set(0);
    assert(!arrive_work(&p, gnm, work) && !p.due && p.result == PACE_OFF);
    d1_rate_set(60);
    assert(!arrive_work(&p, gnm + period, work) && !p.due && p.result == PACE_RESET);
    unsetenv("D1_READY_STATS");
    install_present_pacer();
    assert(!g_ready_stats && d1_rate_sim() == 30);
}

static void check_hud_rate(void) {
    HudRateWindow hud = {0};
    float tps, speed;
    update_hud_rate(&hud, 0.5, 28, 28.0 / 30);
    d1_rate_stats(&tps, &speed);
    assert(tps == 28 && fabsf(speed - 28.0f / 30) < 1e-6f);
    for (int i = 1; i < 12; i++) {
        double sample = i % 2 ? 32 : 28;
        update_hud_rate(&hud, 0.5, sample, sample / 30);
        d1_rate_stats(&tps, &speed);
        if (i >= 5 || i % 2) assert(tps == 30 && speed == 1);
    }
    // A genuine stall must show up immediately and age out after three seconds.
    update_hud_rate(&hud, 0.5, 0, 0);
    d1_rate_stats(&tps, &speed);
    assert(fabsf(tps - 76.0f / 3) < 1e-5f && fabsf(speed - 76.0f / 90) < 1e-6f);
    for (int i = 0; i < 6; i++) update_hud_rate(&hud, 0.5, 30, 1);
    d1_rate_stats(&tps, &speed);
    assert(tps == 30 && speed == 1);

    // A delayed poll leaves only 0.75 s of the previous rate in the window.
    update_hud_rate(&hud, 2.25, 10, 1.0 / 3);
    d1_rate_stats(&tps, &speed);
    assert(tps == 15 && speed == 0.5f);
    reset_hud_rate(&hud);
    d1_rate_stats(&tps, &speed);
    assert(!tps && !speed);
    update_hud_rate(&hud, 0.5, 60, 1);
    d1_rate_stats(&tps, &speed);
    assert(tps == 60 && speed == 1);
}

int main(void) {
    unsetenv("D1_READY_STATS");
    check_hud_rate();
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
    check_deadline();
    check_adaptive();
    check_readiness();
    puts("Display pacer OK");
}
