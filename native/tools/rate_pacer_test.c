// SPDX-License-Identifier: GPL-2.0-or-later
// The render pacer's redirect on a synthetic copy of the outer cadence code: the branch is redirected,
// and the block at 0x594a3b, which a second branch enters at 0x594a3f, stays as it was. Also the
// present pacer's sleep margin, with a mocked clock and a late timer.
#define _GNU_SOURCE
#ifdef NDEBUG
#error This standalone regression requires assertions; compile with -UNDEBUG.
#endif
#include <assert.h>
#include <stdio.h>
#include <sys/mman.h>
#include <time.h>
#include <x86intrin.h>

static unsigned long long now_ns, oversleep_ns;
static int test_now(int id, struct timespec* t) {
    (void)id;
    *t = (struct timespec){(time_t)(now_ns / 1000000000), (long)(now_ns % 1000000000)};
    return 0;
}
static int test_wait(int id, int flags, const struct timespec* t, struct timespec* rem) {
    (void)id; (void)flags; (void)rem;
    now_ns = (unsigned long long)t->tv_sec * 1000000000 + t->tv_nsec + oversleep_ns;
    return 0;
}
#undef clock_gettime
#define clock_gettime test_now
#undef clock_nanosleep
#define clock_nanosleep test_wait
#undef _mm_pause
#define _mm_pause() (now_ns += 1000)
#include "../src/d1rate.c"

void d1_log(const char* fmt, ...) { (void)fmt; }
D1Settings g_set;
int d1_mem_valid(u64 a, u64 n) { (void)n; return a != 0; }
Module* d1_module_by_addr(u64 a) { static Module m; (void)a; return &m; }

static u64 rel32_target(u64 next) { s32 d; memcpy(&d, (void*)(next - 4), 4); return next + (s64)d; }

// Guard rule 2 on synthetic engine globals: cadence table, clock, clock state, world and the override byte.
static u8 world[0x3000], clk[0x40], state[0x40], table[0x80];
static void map_page(u64 va) {
    u8* at = (u8*)((EB + va) & ~0xfffull);
    assert(mmap(at, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) == at);
}
static void draw(double fps, double seconds) {
    for (double s = 0; s < seconds; s += 1 / fps) follow_frame((float)(1 / fps));
}
static u32 rate_at(const u8* p) { u32 v; memcpy(&v, p, 4); return v; }
static int byte_set(void) { return *(u8*)(EB + OVERRIDE_BYTE); }
static int paced(void) { return (int)rate_at(table + 0x38); }
static int ticking(void) { return (int)rate_at(clk + 4); }
// seconds drawn at fps until the pacing is `pace`
static double until(double fps, int pace) {
    double s = 0;
    for (; paced() != pace && s < 100; s += 1 / fps) follow_frame((float)(1 / fps));
    return s;
}
static void follow_rule(void) {
    map_page(OVERRIDE_BYTE);
    map_page(CADENCE_PTR);  // the three clock pointers share it
    map_page(WORLD_PTR);
    void* p[] = {table, clk, state, world};
    const u64 at[] = {CADENCE_PTR, CLOCK_PTR, STATE_PTR, WORLD_PTR};
    for (int i = 0; i < 4; i++) memcpy((void*)(EB + at[i]), &p[i], 8);
    const u32 sixty = 60;
    const float one = 1, half = 0.5f;
    memcpy(table + 0x38, &sixty, 4);
    memcpy(clk + 4, &sixty, 4);
    memcpy(state + 4, &one, 4);
    g_decoupled = 0;
    g_target = 60;
    g_follow_ok = 1;
    g_set.fps_guard = 2;

    // 0x906E00: true only with [w+0x2B48] != 0, [w] == 0 and [w+1] != 0
    static const u8 rows[][4] = {{0, 0, 1, 0}, {1, 1, 1, 0}, {1, 0, 0, 0}, {1, 0, 1, 1}};  // +0x2B48, +0, +1: runs
    for (int i = 0; i < 4; i++) {
        world[0x2B48] = rows[i][0], world[0] = rows[i][1], world[1] = rows[i][2];
        assert(world_runs() == rows[i][3]);
        draw(45, 2);
        assert(byte_set() == rows[i][3] && ticking() == (rows[i][3] ? 45 : 60) && paced() == 60);
    }
    clk[0] = 1, state[0] = 2;  // paused
    draw(45, 0.5);
    assert(!byte_set() && ticking() == 45 && d1_rate_current() == 60);
    state[0] = 0;
    draw(45, 0.5);
    assert(byte_set());

    // no tick allowed: none, and no time; else the one tick goes to the count and step too
    for (int cap = 0; cap < 2; cap++) {
        u64 r[16] = {0};
        float x[128] = {0}, frame[16] = {0};
        frame[2] = 1.0f / 45;  // [rbp-0x38]
        r[11] = (u64)(uintptr_t)frame + 2 * 4 + 0x38, r[12] = 1, r[3] = (u64)cap, r[2] = 2;
        on_clock_outputs(r, x);
        assert(r[12] == (u64)cap && r[2] == (u64)cap && x[16] == (cap ? 1.0f / 45 : 0) && frame[2] == x[16]);
    }

    memcpy(state + 4, &half, 4);  // slow motion: the limit, as without the rule
    draw(45, 0.1);
    assert(!byte_set() && ticking() == 60);
    memcpy(state + 4, &one, 4);

    draw(20, 3);  // under 30: rule 1's 30, pacing too
    assert(!byte_set() && paced() == 30 && ticking() == 30 && d1_rate_current() == 60);
    double held = until(30, 60);  // held: the limit is tried again after 10 s
    assert(held > 9 && held < 13);
    assert(until(30, 30) < 2 && g_low_wait == 20);  // nothing more drawn: back, and the next try waits twice as long
    held = until(30, 60);
    assert(held > 19 && held < 23);
    draw(45, 3);
    assert(paced() == 60 && ticking() == 45 && byte_set());

    u8 anim[0x10];  // the animation manager, set up at 144: its tick length is the clock's, here the one being followed
    const float old = 1.0f / 144;
    u64 r[16] = {0};
    r[12] = r[9] = (u64)(uintptr_t)anim;
    void (*const step[])(u64*, float*) = {anim_step_rbx, anim_step_rdi};
    for (int i = 0; i < 2; i++) {
        memcpy(anim + 0xC, &old, 4);
        step[i](r, 0);
        assert(!memcmp(anim + 0xC, clk + 8, 4) && memcmp(anim + 0xC, &old, 4));
    }

    g_set.fps_guard = 0;  // switched off while following
    draw(45, 0.1);
    assert(!byte_set() && ticking() == 60 && paced() == 60);

    apply_rate_locked(72);  // a new limit: the rate the world goes back to after slow motion as well
    assert(ticking() == 72 && paced() == 72 && rate_at(world + 8) == 72);
}

int main(void) {
    u8* at = (u8*)(EB + 0x594000);
    assert(mmap(at, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) == at);
    u64 branch = EB + CADENCE_BRANCH, add = EB + CADENCE_ADD;

    memcpy((void*)add, cadence_add, sizeof cadence_add);
    assert(!prepare_render_pacer());  // unknown branch: nothing is installed
    memcpy((void*)branch, cadence_branch, sizeof cadence_branch);
    assert(rel32_target(branch + 6) == add);

    assert(prepare_render_pacer());
    g_sim_rate = 30;
    g_render_fps = 60;
    install_render_pacer();
    u64 stub = (u64)g_pacer_stub;
    assert(!memcmp((void*)branch, cadence_branch, 2) && rel32_target(branch + 6) == stub);
    assert(!memcmp((void*)add, cadence_add, sizeof cadence_add));
    // the stub reads the period from host data through r12, which the game's next instruction overwrites
    u64 slot = 0;
    memcpy(&slot, (void*)(stub + 2), 8);
    assert(!memcmp((void*)stub, "\x49\xbc", 2) && !memcmp((void*)(stub + 10), "\x49\x03\x0c\x24", 4));
    assert(slot == (u64)(uintptr_t)&g_render_period && g_render_period == 16667);
    assert(*(u8*)(stub + 14) == 0xE9 && rel32_target(stub + 19) == add + 4);

    // Windows' timer can take 1 ms for a 0.5 ms request: the margin before the final spin covers it.
#ifdef _WIN32
    oversleep_ns = 1000000;
#else
    oversleep_ns = 400000;
#endif
    g_decoupled = 1;
    g_present_mode = PRESENT_EARLY;
    publish_present_cadence(60);
    const u64 period = render_period_for(60) * 1000, t = 1000000000;
    PresentPacer p = {0};
    now_ns = t;
    assert(d1_present_wait(&p, t, t - 2000000, t - 50000) == t && p.result == PACE_RESET);
    p.returned = t + 100000;
    now_ns = t + period - 2000000;
    u64 end = d1_present_wait(&p, now_ns, t + period - 4000000, now_ns - 50000);
    assert(p.result == PACE_WAIT && end > t + period - 2000000 && end <= t + period);
    follow_rule();
    puts("rate_pacer_test: PASS");
    return 0;
}
