// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: Destiny's frame rate (build 56578).
//
// The PS4 game simulates 30 ticks a second. The 60 Hz client patch (in the lab-orbit patch file)
// raises the engine's time control to 60, and with D1_FPS=N this file sets any rate from 30 to
// 240 at boot instead. With D1_NATIVE_INTERP=1 (off by default) the simulation stays at 30 Hz and
// D1_FPS only caps the display, with d1interp.c drawing the frames in between.
// Facts about the executable come from the Project Tiger research notes
// (the project's 56578 frame-rate notes) and the Project Tiger shadPS4 fork's findings
// (d1_frame_rate.cpp, d1_recoil.cpp); the code here is our own.
//
//   time control   0x592A03 period (f32 ms, 1001/N), 0x592A17 rate (u32 N), 0x592A21 step
//                  (f32 ms, 1000/N): immediates the clock is set up from
//   override byte  0x18DCAA4: 1 = one tick per frame (game speed follows the frame rate);
//                  0 = the engine's accumulator ticks by wall time
//   outer cadence  0x594A3B add rcx,[rsi+8] (the present deadline, the table's period); the 60 Hz
//                  patch reads +0x28 instead, which stays 16,683 us and caps any rate at 60
//   cadence table  *0x26BCD08: +0x08 period us (1001000/N), +0x38 rate, +0x40 step us (1000000/N)
//   engine clock   *0x26BC880: +0x04 ticks a second, +0x08 tick length s, +0x0C tick count
//
// Engine clock continuity across live rate changes (F10 panel / FPS guard; on in coupled mode,
// D1_CLOCK_CONTINUITY=0 leaves the game's arithmetic; #1744):
//   The game's elapsed time is ticks x the current tick length, so a new rate moves time of day and
//   running timers. d1clock.h keeps a piecewise-linear table and the list of call sites it serves.
//   Pending rates are committed at the frame boundary:
//     0x591632  clock reset (the game's own values again)
//     0x591707  clock set_tick (the game's own values again)
//     0x591710  clock frame update (commits pending rate synchronously on Game:Main; guard rule 2)
//     0x591ADA  its outputs, while rule 2 has one tick a frame: the accumulator's count and step too
//     0x5916B0  game_time_seconds() -> piecewise-linear elapsed seconds
//     0x2A2F6F  activity world elapsed periods -> (sec(cur) - sec(anchor)) * 1000 / period_ms
//     the sites in d1clock.h: the seconds the last n ticks lasted, not n x the current tick length
//     and its phases (sky and light clock, frame record, an effect's saw, periodic triggers, a looping
//     animation clip, which the game also cuts short at rates other than 30)
//
// Rules the game counts in 30 Hz ticks or per rendered frame, scaled to real time:
//   recoil         0x900BA2: the kick scales by dt / tick with strengths per 30 Hz tick, so at
//                  60 recoil doubled; it now scales by dt x 30 (the same at the stock clock)
//   jump           the hold boost (0x6F58A0) counts ticks held up to 15 and arms a 10-tick
//                  buffer; at 60 a 100-200 ms press jumped 15-19% higher than on PS4
//   ground window  0x4DABCB / 0x4DAC1B (<= 4 ticks after leaving the ground), 0x4D3D61 (starts 16)
//   weapons        0x6FEF7D: whole-tick shot intervals at rates that are not multiples of 30
//   weapon cycle   0x7007C0 and the recoil of each round 0x7048BF: whole ticks, so up to one of 1/60 s off the
//                  PS4's (d1ticks.h)
//   animations     0x491F47, 0x492FA6: a wait "as long as this animation" counts its frames, which are 1/30 s, as
//                  ticks: at 60 it was over at half the animation, and an arriving ship went on past its stop
//   grenade throw  0x37D250..0x380DE8 (action_impl_grenade): its ticks are signed bytes, too small above
//                  60; counted in steps of at most 30 a second (d1ticks.h)
//   loading spin   0x7E2CB0: both the boot heartbeat (28 ms loop) and main-loop overlay (per-frame
//                  counter) drive the shader at 30 Hz units; now driven by CLOCK_MONOTONIC * 30
//   menu model     0xACCD95: the character or item in the menus is drawn if the interface asked for it since the
//                  last tick; it asks once a frame, so a frame of two ticks hid it (on_menu_model)
//   animation step 0x33B252, 0x33B3D6: the objects' animations advance by ticks x a tick length copied when the world
//                  was set up; in slow motion once the clock ran slower than it did then (anim_step)
//   menu cursor    0xA7E166: gamepad cursor smoothing applies a per-30Hz-frame alpha each frame;
//                  now converted to continuous time: 1 - (1 - k)^(min(dt, 0.034) * 30)
//
// D1_FPS=N        frame rate 30..240 (default: what the patch file sets, 60 with the 60 Hz patch).
//                 With interpolation it is the display cap, and 0 is uncapped.
// D1_NATIVE_INTERP=1     fixed simulation rate, interpolated display (also "Interpolated rendering" in F10)
// D1_SIM_FPS=N    simulation rate with interpolation: 30 (default) or 60
// D1_CLOCK_CONTINUITY=0  let a live rate change move the engine's elapsed time, as before
// D1_FPS_GUARD    1: when the engine can't simulate the rate (game time below real time),
//                 lower rate and pacing to what it achieves and try higher again later.
//                 2 (default): while fewer frames are drawn than the rate, one tick a frame (override byte 1) and
//                 the tick length follows the frames drawn (d1_follow_frame); the pacing keeps the rate.
//                 Under 30 drawn it paces 30 as rule 1 does. 0: off. Not used with interpolation.
// D1_RATE_RULES=0 leaves the recoil, jump, ground-window, weapon, grenade, spinner and cursor rules alone.
// D1_CLOTH_FIX=0 leaves the cloth step at 1/30 s when the simulation runs at the frame rate.
// D1_FLIP_IMMEDIATE=0 presents on a 60 Hz timer as before, instead of as each frame arrives.
// D1_PRESENT_PACE=1..3 paces capped non-FIFO presents (default 0: off; also in F10; only with interpolation).
// D1_PACER_SLEEP=1 yields part of the guest's 3 ms busy-spin in the capped outer display loop (default off).
#define _GNU_SOURCE
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <x86intrin.h>

#include "d1.h"
#include "d1clock.h"
#include "d1ticks.h"
#include "d1pacer.h"
#include "d1rules.h"
#include "settings.h"

#define EB D1_EBOOT
#define CADENCE_PTR 0x26BCD08
#define CLOCK_PTR 0x26BC880

static atomic_int g_render_fps;  // F10 publishes the cap to render/extract workers
static int g_boot_rate, g_sim_rate, g_target, g_rules, g_decoupled, g_immediate = -1;
static u64 g_render_period;  // read by the pacer stub: host data, never in a code page
static float g_stat_tps, g_stat_speed;

static double now_s(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

int d1_flip_immediate(void) {
    if (g_immediate < 0) {
        const char* e = getenv("D1_FLIP_IMMEDIATE");
        g_immediate = !(e && *e == '0');
    }
    return g_immediate;
}

static int code_is(u64 va, const u8* b, u32 n) { return d1_module_by_addr(EB + va) && !memcmp((void*)(EB + va), b, n); }

// guest pointers held in the eboot's data
static u64 gptr(u64 va, u64 span) {
    u64 p;
    memcpy(&p, (void*)(EB + va), 8);
    return p && d1_mem_valid(p, span) ? p : 0;
}
static u32 clock_rate(void) {
    u64 c = gptr(CLOCK_PTR, 0x10);
    return c ? *(volatile u32*)(c + 4) : 0;
}

// ------------------------------------------------------------------------------------------
// the 30 Hz rules
static float step_scale(void) {  // 30 / ticks a second
    u32 n = clock_rate();
    return n ? 30.0f / (float)n : 1.0f;
}
static s32 ticks_for(s32 at30, float step) { return (s32)lroundf((float)at30 / step); }

// jump: t = ticks held / 15, taken at the 30 Hz tick the moment falls in
static void jump_time(u64* r, float* x) {
    (void)r;
    x[1 * 8] = floorf(x[1 * 8] * 15.0f * step_scale() + 1e-3f) / 15.0f;
}
// ticks held: min(held, 15 x N/30)
static void jump_count(u64* r, float* x) {
    (void)x;
    s32 held = (s32)r[15];
    s32 cap = ticks_for(15, step_scale());
    r[14] = (u32)(held < cap ? held : cap);
}
// a fresh press arms 10 x N/30 ticks
static void jump_buffer(u64* r, float* x) {
    (void)x;
    u64 c = r[12];
    if (*(u8*)(c + 0x1BC) == 0 && *(s32*)(c + 0x1B8) == 10) *(s32*)(c + 0x1B8) = ticks_for(10, step_scale());
}
// takeoff: keep the 30 Hz integrator's first half-step, g x (1/30 - 1/N) / 2
static __thread int t_takeoff;
static void jump_takeoff(u64* r, float* x) {
    (void)r;
    u32 n = clock_rate();
    u64 g = gptr(0x2647D10, 0x14);
    if (n > 30 && g) {
        float gs = *(float*)(g + 0x10), gv = *(float*)g * sqrtf(gs);
        if (isfinite(gv) && gv >= 0) x[0] += gv * (1.0f / 30.0f - 1.0f / (float)n) * 0.5f;
    }
    t_takeoff = 1;
}
// held boost: only on the first subtick of each 30 Hz tick
static void jump_store(u64* r, float* x) {
    if (t_takeoff) { t_takeoff = 0; return; }
    u32 n = clock_rate();
    s32 held = *(s32*)(r[3] + 0x1C0);
    if (n > 30 && held > 0 && (u64)held * 30 / n == (u64)(held - 1) * 30 / n) x[0] = 0;
}
// weapons: an interval of whole PS4 ticks, rounded at burst boundaries at rates not a multiple of 30
static void weapon_gate(u64* r, float* x) {
    u32 rate = clock_rate();
    if (rate <= 30 || rate % 30 == 0) return;
    s32 shots = *(s32*)(r[12] + 0x1440);
    float iv = x[1 * 8];
    if (shots <= 0 || !(iv > 1 && iv < 16777216.0f)) return;
    double at30 = (double)iv * 30 / rate;
    u64 t30 = (u64)(at30 + 0.5);
    if (!t30 || fabs(at30 - (double)t30) > 1e-5) return;
    u64 scaled = t30 * rate, frac = scaled % 30, n = (u64)shots;
    x[1 * 8] = (float)(scaled / 30 + (n * frac + 29) / 30 - ((n - 1) * frac + 29) / 30);
}

// 0x7007C0 begins: xmm0 = the cycle's seconds, [r13+rbx+0x65C] = the share its second phase has of them
static __thread float t_cycle, t_share;
static void weapon_seconds(u64* r, float* x) {
    t_cycle = x[0];
    t_share = *(const float*)(r[3] + r[12] + 0x65C);
}
// and ends: [r15] = the whole cycle in ticks, [r14] = its first phase
static void weapon_cycle(u64* r, float* x) {
    (void)x;
    d1_weapon_cycle((s32*)r[1], (s32*)r[2], t_cycle, t_share, clock_rate());
}
// a round's recoil: xmm0 = the whole ticks until the next one, which the game multiplies by the tick length;
// [rbp-0x30] = rounds a second, and below the game's own limit it takes no time
static void weapon_recoil(u64* r, float* x) {
    u32 rate = clock_rate();
    float rounds = *(const float*)(r[11] - 0x30);
    if (rate > 30 && rounds >= *(const float*)(EB + 0x1648074)) x[0] = ceilf(30.0f / rounds) * (float)rate / 30.0f;
}

// a wait as long as an animation: xmm0 = its length x 30, about to be rounded down to ticks
static void animation_ticks(u64* r, float* x) {
    (void)r;
    x[0] /= step_scale();
}
// the same in first person: the frames at [rax+0x128], less one. rax isn't used again, so it may point at ours
static void animation_frames(u64* r, float* x) {
    (void)x;
    static __thread s16 t_frames;
    s16 frames = *(const s16*)(r[15] + 0x128);
    if (frames <= 1) return;
    s32 n = ticks_for(frames - 1, step_scale()) + 1;
    t_frames = (s16)(n < 0x7FFF ? n : 0x7FFF);
    r[15] = (u64)&t_frames - 0x128;
}
static void install_cycles(void) {
    static const u8 s_cycle[5] = {0x48, 0x83, 0xC4, 0x08, 0x5B};                    // add rsp, 8; pop rbx
    static const u8 s_store[5] = {0xC5, 0xFA, 0x11, 0x45, 0xD4};                    // vmovss [rbp-0x2C], xmm0
    static const u8 s_length[6] = {0xC4, 0xE3, 0x79, 0x0A, 0xC0, 0x01};             // vroundss xmm0, xmm0, xmm0, 1
    static const u8 s_frames[8] = {0x44, 0x0F, 0xBF, 0xA0, 0x28, 0x01, 0x00, 0x00};  // movsx r12d, word [rax+0x128]
    d1_log(d1_detour(0x700855, s_store, 5, weapon_seconds) && d1_detour(0x7008BA, s_cycle, 5, weapon_cycle) && d1_detour(0x7048BF, s_store, 5, weapon_recoil)
               ? "[rate] weapon cycles and each round's recoil last as on PS4" : "[rate] weapon cycles not installed: unexpected code");
    d1_log(d1_detour(0x491F47, s_length, 6, animation_ticks) && d1_detour(0x492FA6, s_frames, 8, animation_frames)
               ? "[rate] what waits for an animation waits for all of it" : "[rate] animation waits not installed: unexpected code");
}

// grenade throw: rax (r[15]) holds a time in ticks about to be stored in a byte
static void grenade_time(u64* r, float* x) {
    (void)x;
    r[15] = (u32)d1_ticks_to_steps((s32)r[15], clock_rate());
}
// ... and here the ticks of this update, about to be added to the byte that counts the throw
static void grenade_count(u64* r, float* x) {
    (void)x;
    u64 c = gptr(CLOCK_PTR, 0x10);
    if (c) r[15] = d1_steps_passed(*(volatile u32*)(c + 0xC), (u32)r[15], *(volatile u32*)(c + 4));
}
static const struct { u64 va; u8 len; u8 code[10]; } k_grenade[] = {
    {0x37DA1E, 8, {0x41, 0x88, 0x84, 0x24, 0xE7, 0x01, 0x00, 0x00}},  // mov [r12+0x1E7], al: the start's length
    {0x37E2C4, 8, {0x41, 0x88, 0x84, 0x24, 0xE9, 0x01, 0x00, 0x00}},  // the whole throw, from the animation
    {0x37E2DC, 8, {0x41, 0x88, 0x84, 0x24, 0xEB, 0x01, 0x00, 0x00}},  // three moments in it
    {0x37E2F4, 8, {0x41, 0x88, 0x84, 0x24, 0xE8, 0x01, 0x00, 0x00}},
    {0x37E317, 8, {0x41, 0x88, 0x84, 0x24, 0xEA, 0x01, 0x00, 0x00}},
    {0x37E339, 8, {0x41, 0x88, 0x84, 0x24, 0xEC, 0x01, 0x00, 0x00}},
    {0x37E4D5, 8, {0x41, 0x88, 0x84, 0x24, 0xE7, 0x01, 0x00, 0x00}},  // the start's length by kind
    {0x37E4E5, 8, {0x41, 0x88, 0x84, 0x24, 0xE8, 0x01, 0x00, 0x00}},
    {0x37E506, 8, {0x41, 0x88, 0x84, 0x24, 0xE9, 0x01, 0x00, 0x00}},  // 2 s where the animation says nothing
    {0x380493, 10, {0x44, 0x01, 0xF0, 0x41, 0x88, 0x87, 0xED, 0x01, 0x00, 0x00}},  // add eax, r14d; mov [r15+0x1ED], al
    {0x38055E, 7, {0x31, 0xC9, 0x85, 0xC0, 0x0F, 0x49, 0xC8}},  // xor ecx, ecx; test eax, eax; cmovns ecx, eax
};
static void install_grenade(void) {
    static const u8 s_count[] = {0x41, 0x0F, 0xB6, 0x8C, 0x24, 0xE6, 0x01, 0x00, 0x00};  // movzx ecx, [r12+0x1E6]
    int ok = code_is(0x3806D0, s_count, 9);
    for (u32 i = 0; i < sizeof k_grenade / sizeof *k_grenade; i++) ok &= code_is(k_grenade[i].va, k_grenade[i].code, k_grenade[i].len);
    if (!ok) { d1_log("[rate] grenade rule not installed: unexpected code"); return; }
    ok = d1_detour(0x3806D0, s_count, 9, grenade_count);
    for (u32 i = 0; ok && i < sizeof k_grenade / sizeof *k_grenade; i++)
        ok = d1_detour(k_grenade[i].va, k_grenade[i].code, k_grenade[i].len, grenade_time);
    d1_log(ok ? "[rate] a grenade throw's times fit at any rate" : "[rate] grenade rule: a detour failed (partly installed)");
}

// loading spinner (0x7E2CB0): both the early boot heartbeat (28 ms sleep -> ~35.7 Hz) and the
// main-loop overlay (per-frame counter -> 2x at 60 FPS, 4x at 120 FPS) pass a 30 Hz frame counter
// in xmm0 to the procedural spinner shader. Drive it from CLOCK_MONOTONIC * 30 so the animation
// runs at stock 30 Hz speed at any frame rate while keeping high-FPS motion smooth.
static pthread_mutex_t g_spin_m = PTHREAD_MUTEX_INITIALIZER;
static int g_spin_active;
static double g_spin_t0, g_spin_last;
static void on_spinner_draw(u64* r, float* x) {
    (void)r;
    double t = now_s();
    pthread_mutex_lock(&g_spin_m);
    if (!g_spin_active || t - g_spin_last > 1.0) {
        g_spin_t0 = t;
        g_spin_active = 1;
    }
    g_spin_last = t;
    float phase = d1_spinner_phase(t - g_spin_t0);
    pthread_mutex_unlock(&g_spin_m);
    x[0] = phase;
}

// gamepad menu cursor smoothing (0xA7E166): the function stores frame dt at [rbp-0xA0] (capped at
// 0.034 s) and a per-30Hz-frame smoothing alpha k at [rbp-0xC4], then applies v -= k * (v - target)
// once per rendered frame. Convert k to continuous time so decay per second matches stock 30 Hz.
static void on_cursor_drag(u64* r, float* x) {
    (void)x;
    u64 rbp = r[11];
    float dt = *(float*)(rbp - 0xA0);
    float* kp = (float*)(rbp - 0xC4);
    *kp = d1_cursor_alpha(*kp, dt);
}

// The animation manager's tick length [+0xC] is copied from the clock once (0x33A6EB, 0x33A865); refreshed before each use.
static void anim_step(u64 manager) {
    u64 c = gptr(CLOCK_PTR, 0x10);
    if (c) *(volatile float*)(manager + 0xC) = *(volatile float*)(c + 8);
}
static void anim_step_rbx(u64* r, float* x) { (void)x; anim_step(r[12]); }
static void anim_step_rdi(u64* r, float* x) { (void)x; anim_step(r[9]); }

// The 3D model of the menus (your Guardian, a Ghost, a weapon). The interface asks for one after a frame's last tick, and
// each tick's update (0xACCD40) takes the request and clears it. With two ticks in a frame the second found none, and the
// model was gone for a frame or two: a flicker wherever the frame rate is a little under the engine's. On a tick that isn't
// the frame's last (the frame record's +0x2B, from 0x59201D) the request now stays for the next one.
#define FRAME_RECORD 0x26C6FD8  // two of 0x38 bytes, the current one's index at +0x70
static void on_menu_model(u64* r, float* x) {
    (void)x;
    const u8* rec = (const u8*)(EB + FRAME_RECORD);
    if (rec[(*(const volatile s32*)(rec + 0x70) & 1) * 0x38 + 0x2B]) return;
    *(s32*)(r[12] + 0x584) = (s32)r[15];  // rbx: the scene; eax: the request it has just cleared
    static int said;
    if (!said) said = 1, d1_log("[rate] a frame of two ticks in a menu: its 3D model stays");
}

// The frame limiter (0x594AA3, r14 = the frame's start in us). The game's next deadline is one period after the time a frame
// really started, so every small delay is added to the next one: 58 frames a second for a limit of 60, while the engine
// ticks by that same clock. About twice a second a frame then had two ticks, and what moves fast jumped. A frame that
// starts a little late now keeps its deadline as its start: each has one tick, and the next one makes up the delay. When
// frames can't keep up the start stays START_LATE_US behind at most. D1_EVEN_STARTS=0 leaves it.
#define START_LATE_US 8000
// D1_SLIDE_LOG=1 (measuring): how long and how far each slide goes, and how far the Guardian still moves after it.
int d1_player_pos(float pos[3]);
static struct { double began, seen, ended; float len, event, at, from[3], end[3], last[3]; int ticks; } g_slide;
static float flat(const float* a, const float* b) { return hypotf(a[0] - b[0], a[1] - b[1]); }
static void on_slide_tick(u64* r, float* x) {
    (void)x;
    const float* anim = (const float*)(r[13] + 0x30);  // rdx: the action; +0x30 its length, +0x34 the time in it
    double t = now_s();
    if (t - g_slide.seen > 0.3) {
        g_slide.began = t, g_slide.ticks = 0;
        d1_player_pos(g_slide.from);
    }
    g_slide.seen = t, g_slide.ended = 0, g_slide.ticks++;
    g_slide.len = anim[0], g_slide.at = anim[1], g_slide.event = *(const float*)(r[13] + 0x54);
}
static void slide_frame(void) {
    double t = now_s();
    if (g_slide.seen == 0 || t - g_slide.seen < 0.05) return;
    float p[3];
    if (!d1_player_pos(p)) return;
    if (!g_slide.ended) {
        g_slide.ended = t;
        memcpy(g_slide.end, p, sizeof p);
        d1_log("[slide] %.2f s, %d ticks, %.2f m (animation %.2f of %.2f s, free from %.2f s) at %d a second", g_slide.seen - g_slide.began, g_slide.ticks,
               flat(p, g_slide.from), g_slide.at, g_slide.len, g_slide.event, g_target);
    } else if (g_slide.ended > 0 && t - g_slide.ended >= 0.25) {
        static int n;
        static double prev;
        if (prev < g_slide.ended) n = 0, prev = g_slide.ended, memcpy(g_slide.last, g_slide.end, sizeof p);
        if (t - prev < 0.25) return;
        d1_log("[slide]   +%.2f s: %.2f m further, %.2f m/s", t - g_slide.ended, flat(p, g_slide.end), flat(p, g_slide.last) / (t - prev));
        memcpy(g_slide.last, p, sizeof p);
        prev = t;
        if (++n == 6) g_slide.seen = 0;
    }
}

static void* slide_thread(void* a) {
    for (;;) usleep(5000), slide_frame();
    return a;
}

int d1_even_starts_off;  // for A/B while the game runs
__attribute__((unused)) static void on_frame_start(u64* r, float* x) {
    (void)x;
    u64 obj = r[14], table = gptr(CADENCE_PTR, 0x48), now = r[2];  // rcx, r14
    if (d1_even_starts_off || !table) return;
    u64 last = *(volatile u64*)(obj + 0x10), period = *(volatile u64*)(table + 0x08);
    u64 due = last + period;
    if (!last || !period || period > 40000 || due >= now || now - due > 100000) return;  // early, or a long stop: as the game does
    r[2] = now - due > START_LATE_US ? now - START_LATE_US : due;
}

static const struct { u64 va; u8 width; s32 at30; u8 code[4]; } k_imm[] = {
    {0x4DABCB, 1, 4, {0x83, 0x7F, 0x50, 0x04}},   // cmp dword [rdi+0x50], 4
    {0x4DAC1B, 1, 4, {0x83, 0x7F, 0x50, 0x04}},
    {0x4D3D61, 4, 16, {0xC7, 0x43, 0x50, 0x10}},  // mov dword [rbx+0x50], 16
};
static int g_imm_ok;
static u32 g_imm_rate;
static void write_immediates(u32 n, int live) {
    if (!g_imm_ok || n == g_imm_rate || !n) return;
    for (unsigned i = 0; i < sizeof k_imm / sizeof *k_imm; i++) {
        s32 t = ticks_for(k_imm[i].at30, 30.0f / (float)n);
        if (t < 1) t = 1;
        if (k_imm[i].width == 1) {
            s8 v = (s8)(t > 127 ? 127 : t);
            if (live) d1_code_poke(EB + k_imm[i].va, &v, 1); else memcpy((void*)(EB + k_imm[i].va), &v, 1);
        } else {
            if (live) d1_code_poke(EB + k_imm[i].va, &t, 4); else memcpy((void*)(EB + k_imm[i].va), &t, 4);
        }
    }
    g_imm_rate = n;
}

static void install_rules(void) {
    // Loading spinner and menu cursor smoothing run per rendered frame, with or without interpolation.
    if (g_rules) {
        static const u8 s_spin[6] = {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57};  // push rbp; mov rbp, rsp; push r15
        static const u8 s_drag[5] = {0xC5, 0xF9, 0x70, 0xE1, 0x01};        // vpshufd xmm4, xmm1, 0x1
        if (code_is(0x7E2CB0, s_spin, 6) && d1_detour(0x7E2CB0, s_spin, 6, on_spinner_draw))
            d1_log("[rate] loading spinner runs at 30 Hz wall time");
        else
            d1_log("[rate] loading spinner not hooked: unexpected code at eboot+0x7e2cb0");
        if (code_is(0xA7E166, s_drag, 5) && d1_detour(0xA7E166, s_drag, 5, on_cursor_drag))
            d1_log("[rate] menu cursor smoothing follows real time");
        else
            d1_log("[rate] menu cursor smoothing not hooked: unexpected code at eboot+0xa7e166");
    }
    static const u8 s_model[17] = {0xC7, 0x83, 0x84, 0x05, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF,  // mov dword [rbx+0x584], -1
                                   0x48, 0x8D, 0x83, 0x80, 0x05, 0, 0};                    // lea rax, [rbx+0x580]
    if (!code_is(0xACCD8B, s_model, 17) || !d1_detour(0xACCD95, s_model + 10, 7, on_menu_model))
        d1_log("[rate] the menus' 3D model may flicker: unexpected code at eboot+0xaccd8b");
    static const u8 s_anim[2][5] = {{0xC5, 0xFA, 0x59, 0x43, 0x0C}, {0xC5, 0xFA, 0x59, 0x47, 0x0C}};  // vmulss xmm0, xmm0, [rbx/rdi+0xC]
    d1_log(code_is(0x33B252, s_anim[0], 5) && code_is(0x33B3D6, s_anim[1], 5) && d1_detour(0x33B252, s_anim[0], 5, anim_step_rbx) &&
                   d1_detour(0x33B3D6, s_anim[1], 5, anim_step_rdi)
               ? "[rate] animations follow the clock when its rate changes" : "[rate] animation step not installed: unexpected code");
    // At native console 30 Hz simulation in decoupled mode, leave stock PS4 recoil, jump,
    // ground-window, and weapon rules completely untouched.
    if (g_decoupled && g_sim_rate == 30) {
        d1_log("[rate] native 30 Hz simulation: stock PS4 recoil, jump, ground-window and weapon code untouched");
        return;
    }
    // recoil: vmovss xmm1,[rbp-0x6C]; vdivss xmm0,xmm1,xmm0  ->  xmm0 = dt x 30
    static const u8 kick[9] = {0xC5, 0xFA, 0x10, 0x4D, 0x94, 0xC5, 0xF2, 0x5E, 0xC0};
    const char* rf = getenv("D1_RECOIL_FIX");
    if (rf && *rf == '0') d1_log("[rate] D1_RECOIL_FIX=0: recoil left as the 60 Hz patch makes it");
    else if (!code_is(0x900BA2, kick, 9)) d1_log("[rate] recoil fix not installed: unexpected code at eboot+0x900ba2");
    else {
        u64 site = EB + 0x900BA2;
        u8* t = d1_near_alloc(site, 48);
        if (t) {
            static const float thirty = 30.0f;
            u8 c[] = {0xC5, 0xFA, 0x10, 0x4D, 0x94,        // vmovss xmm1, [rbp-0x6C]
                      0xC5, 0xF2, 0x59, 0x05, 0, 0, 0, 0,  // vmulss xmm0, xmm1, [rip+30.0]
                      0xE9, 0, 0, 0, 0};                   // jmp site + 9
            s32 d = (s32)((s64)(u64)(t + 32) - (s64)(u64)(t + 13));
            memcpy(c + 9, &d, 4);
            d = (s32)((s64)(site + 9) - (s64)(u64)(t + 18));
            memcpy(c + 14, &d, 4);
            memcpy(t, c, sizeof c);
            memcpy(t + 32, &thirty, 4);
            u8 j[9] = {0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90};
            d = (s32)((s64)(u64)t - (s64)(site + 5));
            memcpy(j + 1, &d, 4);
            memcpy((void*)site, j, 9);
            d1_detour_track_code(site, 9);
            d1_log("[rate] recoil follows 30 Hz kicks at any frame rate (D1_RECOIL_FIX=0 to leave it)");
        }
    }
    if (!g_rules) { d1_log("[rate] D1_RATE_RULES=0: the jump, ground-window, weapon and grenade rules stay per tick"); return; }
    g_imm_ok = 1;
    for (unsigned i = 0; i < sizeof k_imm / sizeof *k_imm; i++)
        if (!code_is(k_imm[i].va - 3, k_imm[i].code, 4)) {
            g_imm_ok = 0;
            d1_log("[rate] ground-window ticks left alone: unexpected code at eboot+0x%lx", k_imm[i].va - 3);
            break;
        }
    static const u8 s_time[6] = {0x81, 0xCA, 0xFF, 0x03, 0x00, 0x00};       // or edx, 0x3ff
    static const u8 s_take[5] = {0xC5, 0xFA, 0x10, 0x4D, 0x9C};             // vmovss xmm1, [rbp-0x64]
    static const u8 s_store[6] = {0xC4, 0xC1, 0x7A, 0x11, 0x46, 0x34};      // vmovss [r14+0x34], xmm0
    static const u8 s_count[7] = {0x41, 0x89, 0x8D, 0xC0, 0x01, 0x00, 0x00}; // mov [r13+0x1c0], ecx
    static const u8 s_buf[7] = {0xC6, 0x83, 0xBC, 0x01, 0x00, 0x00, 0x01};   // mov byte [rbx+0x1bc], 1
    static const u8 s_gate[6] = {0x2B, 0x83, 0x34, 0x14, 0x00, 0x00};       // sub eax, [rbx+0x1434]
    int ok = code_is(0x6F5A32, s_time, 6) && code_is(0x6F5B04, s_time, 6) && code_is(0x6F5A97, s_take, 5) &&
             code_is(0x6F5AA0, s_store, 6) && code_is(0x6F4619, s_count, 7) && code_is(0x6F3CA9, s_buf, 7);
    if (ok) {
        ok = d1_detour(0x6F5A32, s_time, 6, jump_time) && d1_detour(0x6F5B04, s_time, 6, jump_time) &&
             d1_detour(0x6F5A97, s_take, 5, jump_takeoff) && d1_detour(0x6F5AA0, s_store, 6, jump_store) &&
             d1_detour(0x6F4619, s_count, 7, jump_count) && d1_detour(0x6F3CA9, s_buf, 7, jump_buffer);
        d1_log(ok ? "[rate] the jump's hold boost follows 30 Hz ticks" : "[rate] jump rule: a detour failed (partly installed)");
    } else d1_log("[rate] jump rule not installed: unexpected code");
    if (code_is(0x6FEF7D, s_gate, 6) && d1_detour(0x6FEF7D, s_gate, 6, weapon_gate))
        d1_log("[rate] weapon intervals keep whole PS4 ticks at any rate");
    install_cycles();
    install_grenade();
}

// ------------------------------------------------------------------------------------------
// piecewise-linear engine clock continuity across live rate changes
static pthread_mutex_t g_clk_m = PTHREAD_MUTEX_INITIALIZER;  // serializes g_clock's writers
static D1Clock g_clock;
static atomic_uint g_pending_rate;
static atomic_uint g_clock_updates;
static atomic_uint g_frames_by_ticks[3];  // clock updates that gave 0, 1, 2+ ticks, since the last log line
static int g_clock_hooks_ok;
#define OVERRIDE_BYTE 0x18DCAA4
#define WORLD_PTR 0x273DCD0
#define STATE_PTR 0x26BC888  // +0 flags (2: paused), +4 time scale
static atomic_int g_follow_on;  // guard rule 2 has the override byte set; changed under g_clk_m
static int g_follow_ok;
// Game:Main's
static D1Follow g_follow;
static atomic_int g_low;        // under 30 drawn, rule 1's 30 stands in: the limit it does so for, else 0
static int g_probe;             // back at the limit to see what is drawn
static double g_low_secs, g_low_wait = 10;
static void follow_forget(void) {
    g_follow = (D1Follow){0};
    atomic_store(&g_low, 0);
    g_probe = 0;
    g_low_secs = 0;
    g_low_wait = 10;
}

static int guard_mode(void) {
    if (g_decoupled || !g_set.fps_guard) return 0;
    return g_set.fps_guard == 2 && g_follow_ok ? 2 : 1;
}
static void override_byte(int on) { *(volatile u8*)(EB + OVERRIDE_BYTE) = (u8)on; }

// five live values (cadence table + engine clock) committed under g_clk_m. The only writer of the
// clock's rate: a guard asks through request_rate() or follow_frame(), so g_clock sees every change.
// clock_only: the cadence table keeps the limit (guard rule 2).
static void commit_rate_locked(u32 n, int clock_only) {
    u64 t = gptr(CADENCE_PTR, 0x48), c = gptr(CLOCK_PTR, 0x10);
    if (!t || !c || !n) return;
    u32 old_rate = *(volatile u32*)(c + 4);
    d1clock_write_begin(&g_clock);
    d1clock_change(&g_clock, *(volatile s32*)(c + 0x0C), old_rate, n);
    *(volatile u32*)(c + 4) = n;
    if (!clock_only) {
        *(volatile u64*)(t + 0x08) = (u64)(1001000.0 / n + 0.5);
        *(volatile u64*)(t + 0x38) = n;
        *(volatile u64*)(t + 0x40) = (u64)(1000000.0 / n + 0.5);
        u64 w = gptr(WORLD_PTR, 0x10);
        if (w) *(volatile u32*)(w + 8) = n;  // what the clock goes back to after slow motion or a reset (0x591862, 0x591618)
        if (atomic_exchange(&g_follow_on, 0)) override_byte(0);  // a new rate: back to the accumulator
    }
    *(volatile float*)(c + 0x08) = 1.0f / (float)n;
    d1clock_write_end(&g_clock);
    write_immediates(n, 1);
}

static void apply_rate_locked(u32 n) { commit_rate_locked(n, 0); }

static void request_rate(u32 n) {
    if (!n) return;
    if (g_clock_hooks_ok) {
        atomic_store_explicit(&g_pending_rate, n, memory_order_release);
    } else {
        pthread_mutex_lock(&g_clk_m);
        apply_rate_locked(n);
        pthread_mutex_unlock(&g_clk_m);
    }
}

static void clock_restart_locked(void) {
    d1clock_write_begin(&g_clock);
    d1clock_restart(&g_clock);
    d1clock_write_end(&g_clock);
}

static void on_clock_reset(u64* r, float* x) {
    (void)x;
    u32 rate = (u32)r[15];
    if (!rate) return;
    pthread_mutex_lock(&g_clk_m);
    clock_restart_locked();
    if (atomic_exchange(&g_follow_on, 0)) override_byte(0);
    follow_forget();
    u32 exp = rate;
    atomic_compare_exchange_strong(&g_pending_rate, &exp, 0);
    pthread_mutex_unlock(&g_clk_m);
}

static void on_clock_set_tick(u64* r, float* x) {
    (void)x;
    u64 c = gptr(CLOCK_PTR, 0x10);
    pthread_mutex_lock(&g_clk_m);
    clock_restart_locked();
    // the game stores edi after this hook, outside the lock: store it here too, so that a rate
    // commit in between starts from the new tick
    if (c) *(volatile u32*)(c + 0x0C) = (u32)r[9];
    pthread_mutex_unlock(&g_clk_m);
}

// The world's clock runs: as 0x906E00 decides it, and not paused. Otherwise one tick a frame would tick where the game doesn't.
static int world_runs(void) {
    u64 w = gptr(WORLD_PTR, 0x2B49), c = gptr(CLOCK_PTR, 0x10), s = gptr(STATE_PTR, 8);
    if (!w || !c || !s) return 0;
    const volatile u8* p = (const volatile u8*)w;
    if (!p[0x2B48] || p[0] || !p[1]) return 0;
    return !(*(volatile u8*)c && (*(volatile u8*)s & 2));
}

// Guard rule 2, once a drawn frame on the game's thread, before the engine reads the byte and the tick length.
static void follow_frame(float dt) {
    int mode = guard_mode(), on = atomic_load(&g_follow_on), low = atomic_load(&g_low);
    u32 limit = (u32)g_target, before = clock_rate();
    u64 t = gptr(CADENCE_PTR, 0x48), s = gptr(STATE_PTR, 8);
    if ((mode != 2 && !on && !low) || !before || !limit || !t || !s) { follow_forget(); return; }
    int runs = world_runs();
    // the engine takes one tick only at a time scale of 1 (0x591A5B)
    int plain = fabsf(*(volatile float*)(s + 4) - 1.0f) < 0.001f;
    pthread_mutex_lock(&g_clk_m);
    if (low && (u32)low != limit) follow_forget();  // a new limit
    u32 want = 0;  // the rate the clock alone should run at; 0: as it is
    if (mode != 2 || !plain) {  // switched off in F10, or slow motion: the limit, as without the rule
        follow_forget();
        want = limit;
    } else if (!runs) {
        g_follow = (D1Follow){0};
        g_low_secs = 0;
    } else if (g_low) {
        d1_follow_frame(&g_follow, 30, 30, dt);
        if (g_follow.fps >= 29) g_low_secs += dt;
        else if (g_follow.fps > 0) g_low_secs = 0;
        if (g_low_secs >= g_low_wait) {  // 30 is held: only the limit's pacing shows whether more is
            atomic_store(&g_low, 0);
            g_probe = 1;
            g_follow = (D1Follow){0};
        }
    } else {
        want = d1_follow_frame(&g_follow, limit, before, dt);
        if (limit > 30 && g_follow.fps > 0 && g_follow.fps < (g_probe ? 32 : 29.5)) {
            if (g_probe && g_low_wait < 60) g_low_wait *= 2;
            atomic_store(&g_low, (int)limit);
            g_probe = 0;
            g_low_secs = 0;
            g_follow = (D1Follow){0};
            want = 0;
        } else if (g_probe && g_follow.fps > 0) g_probe = 0, g_low_wait = 10;
    }
    u32 pace = g_low ? 30 : limit;
    if (*(volatile u64*)(t + 0x38) != pace) {  // rule 1's 30, back from it, or what rule 1 had lowered
        commit_rate_locked(pace, 0);
        if (want == before) want = 0;
    }
    if (want && want != clock_rate()) commit_rate_locked(want, 1);
    u32 now = clock_rate();
    int follow = !g_low && now < limit;
    on = atomic_exchange(&g_follow_on, follow) || on;
    if (follow || on) override_byte(follow && runs);  // at the limit the byte is left alone
    pthread_mutex_unlock(&g_clk_m);
    static u32 said;  // small steps come a few times a second: only those of a twentieth and more, and every change of kind
    if (now != before && (follow != on || g_low != low || abs((int)now - (int)said) * 20 >= (int)said)) {
        d1_log("[rate] frame limit %u: the clock steps %u a second (was %u), %s", limit, now, said ? said : before,
               follow ? "one tick a frame" : g_low ? "paced at 30, two ticks a frame" : "the limit is paced again");
        said = now;
    }
}

// One tick a frame: what the frame record and the clock take from the accumulator (count, step) is that tick too.
static void follow_outputs(u64* r, float* x) {
    if (!atomic_load_explicit(&g_follow_on, memory_order_relaxed)) return;
    // The one tick path passes over the tick cap (r13d: 0xB9F400, 0x93E0A0). It is only known here, inside the call, so
    // where no tick is allowed the outputs are corrected: no ticks and no time, as the accumulator gives.
    if (*(volatile u8*)(EB + OVERRIDE_BYTE) && (s32)r[3] < 1) {
        r[12] = 0;
        *(float*)(r[11] - 0x38) = 0;
    }
    r[2] = (u32)r[12];                        // r14d = ebx, the ticks
    x[2 * 8] = *(const float*)(r[11] - 0x38); // xmm2 = the step it returns, [rbp-0x38]
}
static void on_clock_outputs(u64* r, float* x) {
    follow_outputs(r, x);
    s32 ticks = (s32)r[2];
    atomic_fetch_add_explicit(&g_frames_by_ticks[ticks <= 0 ? 0 : ticks == 1 ? 1 : 2], 1, memory_order_relaxed);
}

static void on_clock_update(u64* r, float* x) {
    (void)r;
    d1_tele_tick();
    atomic_fetch_add_explicit(&g_clock_updates, 1, memory_order_relaxed);
    if (atomic_load_explicit(&g_pending_rate, memory_order_acquire)) {
        pthread_mutex_lock(&g_clk_m);
        u32 want = atomic_exchange_explicit(&g_pending_rate, 0, memory_order_acq_rel);
        if (want) apply_rate_locked(want);
        pthread_mutex_unlock(&g_clk_m);
    }
    follow_frame(x[0]);
}

// The game's clock as its own helpers reach it: no validity probe, they run hundreds of times a frame.
static const volatile u8* engine_clock(void) { return *(const volatile u8* const volatile*)(EB + CLOCK_PTR); }

static PS4_SYSV_ABI float game_time_seconds(void) {
    const volatile u8* c = engine_clock();
    return c && *c ? d1clock_now(&g_clock, c) : 0.0f;
}
static PS4_SYSV_ABI float ticks_since(float n) {
    const volatile u8* c = engine_clock();
    return c ? d1clock_elapsed(&g_clock, c, n) : 0.0f;
}
static PS4_SYSV_ABI s32 ticks_since_round(s32 n) {
    const volatile u8* c = engine_clock();
    if (c) n = (s32)lroundf(d1clock_ticks(&g_clock, c, (float)n));
    return D1_GAME(s32, (PS4_SYSV_ABI s32 (*)(s32))(uintptr_t)(EB + D1_CLOCK_ROUND), n);
}
static void on_inline_since(u64* r, float* x) {
    (void)r;
    const volatile u8* c = engine_clock();
    if (c) x[0] = d1clock_ticks(&g_clock, c, x[0]);
}

static PS4_SYSV_ABI float day_phase(float ticks) {
    const volatile u8* c = engine_clock();
    return c ? d1clock_phase(&g_clock, c, D1_CLOCK_DAY, ticks * d1clock_period(c)) : 0.0f;
}
static void on_frame_phases(u64* r, float* x) {
    const volatile u8* c = engine_clock();
    float* record = (float*)(uintptr_t)r[12];
    if (!c) return;
    record[3] = d1clock_phase(&g_clock, c, D1_CLOCK_DAY, record[3]);
    record[4] = d1clock_phase(&g_clock, c, 420.0, record[4]);
    x[0] = d1clock_phase(&g_clock, c, 1.0, x[0]);
}
static void on_saw(u64* r, float* x) {
    (void)x;
    const volatile u8* c = engine_clock();
    if (c) r[15] = (u32)d1clock_saw(&g_clock, c, (s32)r[15], *(float*)(uintptr_t)(r[12] + 0x48));
}
static void on_trigger(u64* r, float* x) {
    (void)x;
    const volatile u8* c = engine_clock();
    if (!c) return;
    s32 t = d1clock_tick(c), since = (s32)r[12];
    r[12] = (u32)d1clock_trigger(&g_clock, since, t - since, t, *(float*)(uintptr_t)(r[2] + 0x48), 0);
}
// the dividend (rax) is the tick
static void trigger_at_tick(u64* r, const volatile u8* c, double period) {
    s32 t = (s32)r[15];
    r[15] = (u32)d1clock_trigger(&g_clock, t, 0, t, period, 0);
}
static void on_emit(u64* r, float* x) {
    const volatile u8* c = engine_clock();
    if (c) trigger_at_tick(r, c, (double)x[0] * d1clock_period(c));
}
static void on_emit_local(u64* r, float* x) {
    (void)x;
    const volatile u8* c = engine_clock();
    if (c) trigger_at_tick(r, c, *(float*)(uintptr_t)(r[4] + r[3] + 0x60));
}
static void on_clip(u64* r, float* x) {
    const volatile u8* c = engine_clock();
    if (c) x[1 * 8] = d1clock_clip(&g_clock, c, *(s32*)(uintptr_t)(r[11] - 0x3C), x[0]);
}
static void on_every(u64* r, float* x) {
    (void)x;
    const volatile u8* c = engine_clock();
    if (c) trigger_at_tick(r, c, *(float*)(uintptr_t)(r[4] + 0x3B0));
}
static void on_stagger(u64* r, float* x) {
    (void)x;
    const volatile u8* c = engine_clock();
    if (!c) return;
    s32 t = d1clock_tick(c), own = (s32)r[15];
    r[15] = (u32)d1clock_trigger(&g_clock, own, 0, t, D1_CLOCK_STAGGER_PERIOD,
                                 (double)(own - t) * d1clock_period(c));
}

static void on_world_elapsed(u64* r, float* x) {
    u64 world = r[12];
    if (!world || !d1_mem_valid(world + 0x18, 4)) return;
    float period_ms = *(float*)(world + 0x18);
    if (!(period_ms > 0.0f)) return;
    u32 anchor = (u32)r[1];
    u32 cur = anchor + (u32)r[2];
    double dt_s;
    if (d1clock_span(&g_clock, (s32)anchor, (s32)cur, &dt_s)) x[0] = (float)(dt_s * 1000.0 / (double)period_ms);
}

// a call or jmp rel32 at va: its target (an eboot offset), or 0
static u64 branch_target(u64 va) {
    if (!d1_module_by_addr(EB + va)) return 0;
    const u8* p = (const u8*)(EB + va);
    s32 d;
    if (*p != 0xE8 && *p != 0xE9) return 0;
    memcpy(&d, p + 1, 4);
    return va + 5 + (s64)d;
}
// a jump within rel32 of `near` that reaches the host function
static u8* host_stub(u64 near, u64 fn) {
    u8* stub = d1_near_alloc(near, 16);
    u8 tr[12] = {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0};  // mov rax, fn; jmp rax
    memcpy(tr + 2, &fn, 8);
    if (stub) memcpy(stub, tr, sizeof tr);
    return stub;
}
static void retarget(u64 va, const u8* to) {
    u64 site = EB + va;
    s32 d = (s32)((s64)(u64)to - (s64)(site + 5));
    memcpy((void*)(site + 1), &d, 4);
    d1_detour_track_code(site, 5);
}

static void install_clock_continuity(void) {
    static const u8 s_reset[5] = {0xC5, 0xFA, 0x11, 0x43, 0x08};             // vmovss [rbx+8], xmm0
    static const u8 s_set[6] = {0x48, 0x8B, 0x00, 0x89, 0x78, 0x0C};         // mov rax,[rax]; mov [rax+0xc],edi
    static const u8 s_upd[6] = {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57};         // push rbp; mov rbp,rsp; push r15
    static const u8 s_sec0[10] = {0x48, 0x8D, 0x05, 0xC9, 0xB1, 0x12, 0x02, 0x48, 0x8B, 0x00};
    static const u8 s_sec1[11] = {0xC5, 0xFA, 0x2A, 0x40, 0x0C, 0xC5, 0xFA, 0x59, 0x40, 0x08, 0xC3};
    static const u8 s_world[6] = {0xC4, 0xE3, 0x79, 0x0A, 0xC0, 0x01};       // vroundss xmm0,xmm0,xmm0,1
    const unsigned nsince = sizeof k_d1clock_since / sizeof *k_d1clock_since;
    const unsigned ninline = sizeof k_d1clock_inline / sizeof *k_d1clock_inline;
    int ok = code_is(0x591632, s_reset, 5) && code_is(0x591707, s_set, 6) &&
             code_is(0x591710, s_upd, 6) && code_is(0x5916B0, s_sec0, 10) &&
             code_is(0x5916C8, s_sec1, 11) && code_is(0x2A2F6F, s_world, 6) &&
             branch_target(D1_CLOCK_MUL_THUNK) == D1_CLOCK_MUL && branch_target(D1_CLOCK_ROUND_SITE) == D1_CLOCK_ROUND &&
             branch_target(D1_CLOCK_DAY_JMP) == D1_CLOCK_MUL_THUNK &&
             code_is(D1_CLOCK_FRAME_SITE, k_d1clock_frame_code, sizeof k_d1clock_frame_code) &&
             code_is(D1_CLOCK_SAW_SITE, k_d1clock_saw_code, sizeof k_d1clock_saw_code) &&
             code_is(D1_CLOCK_TRIGGER_SITE, k_d1clock_trigger_code, sizeof k_d1clock_trigger_code) &&
             code_is(D1_CLOCK_EMIT_LOCAL, k_d1clock_emit_local_code, sizeof k_d1clock_emit_local_code) &&
             code_is(D1_CLOCK_EVERY_SITE, k_d1clock_every_code, sizeof k_d1clock_every_code) &&
             code_is(D1_CLOCK_STAGGER_SITE, k_d1clock_emit_code, sizeof k_d1clock_emit_code) &&
             code_is(D1_CLOCK_CLIP_SITE, k_d1clock_clip_code, sizeof k_d1clock_clip_code);
    const unsigned nemit = sizeof k_d1clock_emit / sizeof *k_d1clock_emit;
    for (unsigned i = 0; ok && i < nemit; i++)
        ok = code_is(k_d1clock_emit[i], k_d1clock_emit_code, sizeof k_d1clock_emit_code);
    for (unsigned i = 0; ok && i < nsince; i++) {
        u64 to = branch_target(k_d1clock_since[i]);
        ok = to == D1_CLOCK_MUL || to == D1_CLOCK_MUL_THUNK;
    }
    for (unsigned i = 0; ok && i < ninline; i++)
        ok = code_is(k_d1clock_inline[i].va, k_d1clock_inline[i].code, k_d1clock_inline[i].len);
    if (!ok) {
        d1_log("[rate] engine clock continuity not installed: unexpected code");
        return;
    }
    u8* sec = host_stub(EB + 0x5916B0, D1_HOST(game_time_seconds));
    u8* since = host_stub(EB + D1_CLOCK_MUL, D1_HOST(ticks_since));
    u8* round = host_stub(EB + D1_CLOCK_ROUND, D1_HOST(ticks_since_round));
    u8* day = host_stub(EB + D1_CLOCK_MUL, D1_HOST(day_phase));
    if (!sec || !since || !round || !day) {
        d1_log("[rate] engine clock continuity not installed: near alloc failed");
        return;
    }
    ok = d1_detour(0x591632, s_reset, 5, on_clock_reset) &&
         d1_detour(0x591707, s_set, 6, on_clock_set_tick) &&
         d1_detour(0x591710, s_upd, 6, on_clock_update) &&
         d1_detour(0x2A2F6F, s_world, 6, on_world_elapsed) &&
         d1_detour(D1_CLOCK_FRAME_SITE, k_d1clock_frame_code, sizeof k_d1clock_frame_code, on_frame_phases) &&
         d1_detour(D1_CLOCK_SAW_SITE, k_d1clock_saw_code, sizeof k_d1clock_saw_code, on_saw) &&
         d1_detour(D1_CLOCK_TRIGGER_SITE, k_d1clock_trigger_code, sizeof k_d1clock_trigger_code, on_trigger) &&
         d1_detour(D1_CLOCK_EMIT_LOCAL, k_d1clock_emit_local_code, sizeof k_d1clock_emit_local_code, on_emit_local) &&
         d1_detour(D1_CLOCK_EVERY_SITE, k_d1clock_every_code, sizeof k_d1clock_every_code, on_every) &&
         d1_detour(D1_CLOCK_STAGGER_SITE, k_d1clock_emit_code, sizeof k_d1clock_emit_code, on_stagger) &&
         d1_detour(D1_CLOCK_CLIP_SITE, k_d1clock_clip_code, sizeof k_d1clock_clip_code, on_clip);
    for (unsigned i = 0; ok && i < nemit; i++)
        ok = d1_detour(k_d1clock_emit[i], k_d1clock_emit_code, sizeof k_d1clock_emit_code, on_emit);
    for (unsigned i = 0; ok && i < ninline; i++)
        ok = d1_detour(k_d1clock_inline[i].va, k_d1clock_inline[i].code, k_d1clock_inline[i].len, on_inline_since);
    if (!ok) {
        d1_log("[rate] engine clock continuity: a detour failed (partly installed)");
        return;
    }
    for (unsigned i = 0; i < nsince; i++) retarget(k_d1clock_since[i], since);
    retarget(D1_CLOCK_ROUND_SITE, round);
    retarget(D1_CLOCK_DAY_JMP, day);
    u8 j[5] = {0xE9, 0, 0, 0, 0};
    u64 site = EB + 0x5916B0;
    s32 d = (s32)((s64)(u64)sec - (s64)(site + 5));
    memcpy(j + 1, &d, 4);
    memcpy((void*)site, j, 5);
    d1_detour_track_code(site, 5);
    g_clock_hooks_ok = 1;
    d1_tele_note_tick_hook();
    d1_log("[rate] engine clock keeps elapsed time continuous across rate changes (%u timer sites; "
           "D1_CLOCK_CONTINUITY=0 to leave it)", nsince + ninline + nemit + 9);
}

// The frame update's outputs: the tick count for the log, and guard rule 2, which needs continuity.
static void install_clock_outputs(void) {
    static const u8 s_out[9] = {0x48, 0x8B, 0x45, 0xA8, 0xC5, 0xFA, 0x10, 0x45, 0xC8};  // mov rax, [rbp-0x58]; vmovss xmm0, [rbp-0x38]
    int ok = d1_detour(0x591ADA, s_out, 9, on_clock_outputs);
    g_follow_ok = ok && g_clock_hooks_ok;
    if (!ok) d1_log("[rate] no tick counts and no FPS guard rule 2: unexpected code at eboot+0x591ada");
}

// ------------------------------------------------------------------------------------------
// decoupled render pacer (0x594667 -> stub -> 0x594A3F): replaces [rsi+8]/[rsi+0x28] with our
// live render period so display FPS changes never touch the simulation clock (*0x26BC880 / *0x26BCD08).
// Two entries reach 0x594A3F: only the branch at +0x594667 needs our period; +0x594650 jumps
// directly to the MOV at +0x594A3F. Redirect the branch and leave the original block intact.
static u64 render_period_for(int fps) {
    if (fps <= 0) return 0;  // uncapped
    if (fps == g_sim_rate) return (u64)(1001000.0 / (double)fps + 0.5);
    return (u64)(1000000.0 / (double)fps + 0.5);
}

enum { CADENCE_BRANCH = 0x594667, CADENCE_ADD = 0x594A3B };
static const u8 cadence_branch[] = {0x0F, 0x85, 0xCE, 0x03, 0, 0}; // jne +0x594a3b
static const u8 cadence_add[] = {0x48, 0x03, 0x4E, 0x08, 0x49, 0x89, 0xCC};
static const u8 cadence_add60[] = {0x48, 0x03, 0x4E, 0x28, 0x49, 0x89, 0xCC};

static atomic_uint g_pacer_waits, g_pacer_late;
static atomic_ullong g_pacer_us;
static _Thread_local DisplayPacer t_pacer;

// Publish the exact engine period (low 32 bits, ns) and a generation in one
// snapshot. Even a round trip through uncapped between two flips drops phase.
static _Atomic u64 g_present_cadence;
// Selected once at boot before publishing cadence.
static enum { PRESENT_EARLY = 1, PRESENT_DEADLINE, PRESENT_ADAPTIVE } g_present_mode;

static void publish_present_cadence(int fps) {
    u64 old = atomic_load_explicit(&g_present_cadence, memory_order_relaxed);
    u64 period = render_period_for(fps) * 1000;
    if (!old || (u32)old != period)
        atomic_store_explicit(&g_present_cadence, (((old >> 32) + 1) << 32) | period, memory_order_release);
}

static void install_present_pacer(void) {
    const char* e = getenv("D1_PRESENT_PACE");
    if (e && *e && (*e < '0' || *e > '3' || e[1])) d1_log("[rate] D1_PRESENT_PACE=%s ignored (use 0..3)", e);
    if (!d1_flip_immediate()) {
        g_present_mode = 0;
        atomic_store_explicit(&g_present_cadence, 0, memory_order_release);
        return;
    }
    if (!g_set.pace) {
        g_present_mode = 0;
        atomic_store_explicit(&g_present_cadence, 0, memory_order_release);
        return;
    }
    g_present_mode = g_set.pace;
    publish_present_cadence(atomic_load_explicit(&g_render_fps, memory_order_relaxed));
    d1_log("[rate] %s present pacing enabled for capped non-FIFO flips",
           g_present_mode == PRESENT_ADAPTIVE ? "adaptive deadline" :
           g_present_mode == PRESENT_DEADLINE ? "deadline" : "early");
}

// Predict readiness relative to the producer's phase. A late frame goes
// straight through. Raise the estimate by at most min(budget / 2, 2 ms)
// per frame to limit the latency cost of an isolated spike.
// On early frames trim 1/32 of the spare time and discard any excess over
// the budget immediately. A steady workload converges to no sleep.
static u64 present_deadline(PresentPacer* p, u64 now, u64 budget) {
    u64 due = p->phase + p->work;
    if (due <= now) {
        u64 late = now - due;
        u64 max_rise = budget / 2;
        if (max_rise > PACE_MAX_RISE_NS) max_rise = PACE_MAX_RISE_NS;
        p->work += late < max_rise ? late : max_rise;
        return now;
    }
    u64 spare = due - now;
    if (spare > budget) spare = budget;
    due = now + spare - spare / 32;
    p->work = due > p->phase ? due - p->phase : 0;
    return due;
}

// Advance delivery on its own absolute clock. GNM still detects dropped
// frames, but a noisy submit timestamp doesn't move the delivery phase.
static u64 adaptive_deadline(PresentPacer* p, u64 now, u64 period, u64 budget) {
    // Reserve 1/8 of recent pre-lock interval jitter, capped so steady-state
    // hold latency stays tight even as the hold budget scales up at lower caps.
    // Clip before averaging so one stall can't train a long-lived margin.
    u64 expected = p->ready + period;
    u64 jitter = now > expected ? now - expected : expected - now;
    if (jitter > budget) jitter = budget;
    p->ready = now;
    u64 max_margin = budget / 8;
    if (max_margin > PACE_MAX_MARGIN_NS) max_margin = PACE_MAX_MARGIN_NS;
    u64 sample_margin = jitter / 8;
    if (sample_margin > max_margin) sample_margin = max_margin;
    p->margin = (7 * p->margin + sample_margin) / 8;

    u64 due = p->deadline + period;
    u64 aim = now + p->margin;
    if (now > due) {
        // Limit the latency cost of an isolated spike. Never wait on a late frame.
        u64 rise = now - due;
        u64 max_rise = budget / 2;
        if (max_rise > PACE_MAX_RISE_NS) max_rise = PACE_MAX_RISE_NS;
        p->deadline = due + (rise < max_rise ? rise : max_rise);
        return due;
    }
    if (aim >= due) {
        // On-time within the jitter margin band: hold phase without ratcheting upward.
        p->deadline = due;
        return due;
    }
    // Release slack on a wall-clock time constant (~0.53 s, faster once quiet).
    // Drop excess phase immediately after a shift to a lighter workload.
    if (due - now > budget) due = now + budget;
    u64 quiet = budget / 64;
    if (quiet > PACE_QUIET_MARGIN_NS) quiet = PACE_QUIET_MARGIN_NS;
    u64 drain_div = ((u64)PACE_DRAIN_TAU_NS + period / 2) / period;
    if (drain_div < 16) drain_div = 16;
    if (drain_div > 32) drain_div = 32;
    p->deadline = due - (due - aim) / (p->margin < quiet ? drain_div / 2 : drain_div);
    return p->deadline;
}

static u64 present_wait(PresentPacer* p, u64 now, u64 gnm, u64 video) {
    u64 cadence = atomic_load_explicit(&g_present_cadence, memory_order_acquire);
    u64 period = (u32)cadence;
    if (cadence != p->cadence) *p = (PresentPacer){.cadence = cadence};
    p->result = PACE_OFF;
    if (!period) return now;

    // VideoOut still owns the flip label. Don't hold a queued or already
    // expensive frame, or one lacking the matching submit/queue timestamps.
    u64 max_age = period / 8;
    if (max_age > PACE_MAX_AGE_NS) max_age = PACE_MAX_AGE_NS;
    u64 budget = g_present_mode == PRESENT_EARLY ? max_age : period / 4;
    if (budget > PACE_MAX_BUDGET_NS) budget = PACE_MAX_BUDGET_NS;
    if (!gnm || !video || gnm > video || video > now) {
        p->result = PACE_UNTAGGED;
        p->phase = 0;
        return now;
    }
    if (gnm <= p->returned || now - video > max_age || now - gnm >= period - budget) {
        p->result = PACE_BUSY;
        p->phase = 0;
        return now;
    }
    if (now < p->resume) {
        p->result = PACE_BACKOFF;
        return now;
    }

    // No exact guest deadline travels with a flip. Follow 1/8 of the
    // phase error, using GNM in deadline mode so recording spikes don't
    // reset the producer clock. Never feed wake or return time into phase.
    u64 sample = g_present_mode == PRESENT_EARLY ? now : gnm;
    u64 target = p->phase + period;
    u64 error = sample > target ? sample - target : target - sample;
    if (!p->phase || !p->returned || target < p->phase || error >= period / 4) {
        p->result = PACE_RESET;
        p->phase = sample;
        p->work = now - sample;
        p->ready = p->deadline = now;
        p->margin = 0;
        return now;
    }
    p->phase = sample > target ? target + error / 8 : target - error / 8;
    p->result = PACE_ON_TIME;
    u64 wake = p->phase;
    if (g_present_mode == PRESENT_ADAPTIVE) wake = adaptive_deadline(p, now, period, budget);
    else if (g_present_mode == PRESENT_DEADLINE) wake = present_deadline(p, now, budget);
    // The cap only asks for one period between frames: never hold one longer than that.
    if (wake > p->released + period) wake = p->released + period;
    const u64 spin_ns = PACER_SPIN_US * 1000ull;
    const u64 min_sleep_ns = PACER_MIN_SLEEP_US * 1000ull;
    if (wake <= now || wake - now < min_sleep_ns) return now;
    if (wake - now > budget) wake = now + budget;
    if (atomic_load_explicit(&g_present_cadence, memory_order_acquire) != cadence) {
        p->result = PACE_OFF;
        return now;
    }

    // Hybrid wait: sleep until PACER_SPIN_US before the deadline, then finish
    // with a short PAUSE spin so kernel timer slack never leaks into present intervals.
    u64 end = now;
    int err = 0;
    struct timespec ts;
    if (wake - now >= spin_ns + min_sleep_ns) {
        u64 sleep_until = wake - spin_ns;
        struct timespec until = {(time_t)(sleep_until / 1000000000), (long)(sleep_until % 1000000000)};
        err = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL);
        end = clock_gettime(CLOCK_MONOTONIC, &ts) ? now : (u64)ts.tv_sec * 1000000000 + ts.tv_nsec;
        if (atomic_load_explicit(&g_present_cadence, memory_order_acquire) != cadence) {
            p->result = PACE_OFF;
            return end < now ? now : end;
        }
    }
    if (!err) {
        while (end < wake) {
            if (atomic_load_explicit(&g_present_cadence, memory_order_acquire) != cadence) {
                p->result = PACE_OFF;
                return end < now ? now : end;
            }
            _mm_pause();
            if (clock_gettime(CLOCK_MONOTONIC, &ts)) { err = 1; break; }
            end = (u64)ts.tv_sec * 1000000000 + ts.tv_nsec;
        }
    }
    p->result = PACE_WAIT;
    // Retire the estimate if interrupted or preempted past the spin margin.
    if (err || end < wake || end - wake >= spin_ns) {
        p->result = PACE_MISS;
        p->phase = 0;
        p->resume = (end < now ? now : end) + 1000000000;
    }
    return end < now ? now : end;
}

u64 d1_present_wait(PresentPacer* p, u64 now, u64 gnm, u64 video) {
    if (!p) return now;
    u64 end = present_wait(p, now, gnm, video);
    p->released = end;
    return end;
}

// 56578: sample once where the outer loop finishes building R14 (now in
// us). RAX still holds the sceKernelReadTsc result used in that conversion.
static void on_pacer_clock(u64* r, float* x) {
    (void)x;
    t_pacer.start = r[2];
    t_pacer.tsc = r[15];
}

// After the interruptible wait the guest busy-polls the last <=3 ms. XMM0
// is about to be truncated to the spin duration in us. Keep R14, the entire
// poll loop and the game's decision to advance intact. No hook inside PAUSE.
static void on_pacer_spin(u64* r, float* x) {
    int cap = atomic_load_explicit(&g_render_fps, memory_order_relaxed);
    if (cap <= 0) return;
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) return;
    unsigned us = pacer_budget(&t_pacer, cap, r[2], x[0], __rdtsc(), d1_tsc_freq());
    if (!us) return;
    u64 now = (u64)ts.tv_sec * 1000000000 + ts.tv_nsec;
    u64 wake = now + us * 1000ull;
    struct timespec until = {(time_t)(wake / 1000000000), (long)(wake % 1000000000)};
    if (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL)) return;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) return;
    u64 end = (u64)ts.tv_sec * 1000000000 + ts.tv_nsec;
    atomic_fetch_add_explicit(&g_pacer_waits, 1, memory_order_relaxed);
    atomic_fetch_add_explicit(&g_pacer_us, (end - now) / 1000, memory_order_relaxed);
    if (end >= wake + PACER_SPIN_US * 1000ull) {
        t_pacer.backoff = (unsigned)cap; // leave the next second's worth of polls to the guest
        atomic_fetch_add_explicit(&g_pacer_late, 1, memory_order_relaxed);
    }
}

// Guard the TSC sample and R14 construction, the us -> ms -> us conversion
// and the final compare/back edge. Only the CMP and VCVTTSS2SI are displaced.
static const u8 pacer_clock[] = {
    0xE8, 0xD5, 0x51, 0xAD, 0xFF, 0x48, 0x89, 0xC1, 0x48, 0x2B, 0x4B, 0x08,
    0xC4, 0xE1, 0xFA, 0x2A, 0xC1, 0xC5, 0xFA, 0x5E, 0x43, 0x28, 0xC4, 0xE1, 0xFA, 0x2C, 0xC8,
    0x4C, 0x8B, 0x33, 0x49, 0x01, 0xCE, 0x48, 0x81, 0xF9, 0x41, 0x42, 0x0F, 0
};
static const u8 pacer_divide[] = {0xC5, 0xFA, 0x5E, 0x05, 0x64, 0x9F, 0x0A, 0x01};
static const u8 pacer_spin[] = {0xC5, 0xFA, 0x59, 0x05, 0x9A, 0x9E, 0x0A, 0x01, 0xC4, 0x61, 0xFA, 0x2C, 0xF8};
static const u8 pacer_poll[] = {0x4C, 0x29, 0xF1, 0x4C, 0x39, 0xF9, 0xB8, 0, 0, 0, 0, 0x7C, 0xB6};
static const float pacer_scale = 1000.0f;

static void install_pacer_sleep(void) {
    const char* e = getenv("D1_PACER_SLEEP");
    if (!e || strcmp(e, "1") || !d1_flip_immediate()) return;
    if (code_is(0x5945A6, pacer_clock, sizeof pacer_clock) &&
        code_is(0x594AFC, pacer_divide, sizeof pacer_divide) &&
        code_is(0x163EA68, (const u8*)&pacer_scale, sizeof pacer_scale) &&
        code_is(0x594BC6, pacer_spin, sizeof pacer_spin) && code_is(0x594C27, pacer_poll, sizeof pacer_poll) &&
        d1_detour(0x5945C7, pacer_clock + sizeof pacer_clock - 7, 7, on_pacer_clock) &&
        d1_detour(0x594BCE, pacer_spin + 8, 5, on_pacer_spin))
        d1_log("[rate] capped outer timer yields before final %u us spin (D1_PACER_SLEEP=1)", PACER_SPIN_US);
    else
        d1_log("[rate] outer timer hook unavailable, keeping guest spin");
}

static u8* g_pacer_stub;
static int prepare_render_pacer(void) {
    if (!code_is(CADENCE_BRANCH, cadence_branch, sizeof cadence_branch) ||
        (!code_is(CADENCE_ADD, cadence_add, sizeof cadence_add) &&
         !code_is(CADENCE_ADD, cadence_add60, sizeof cadence_add60))) {
        d1_log("[rate] decoupled render pacer not installed: unexpected bytes at eboot+0x594667 or 0x594a3b");
        return 0;
    }
    u8* stub = d1_near_alloc(EB + CADENCE_BRANCH, 32);
    if (!stub) return 0;
    // mov r12, &g_render_period; add rcx, [r12]; jmp to the mov r12, rcx after the game's add,
    // which overwrites the scratch register
    u8 c[19] = {0x49, 0xBC, 0, 0, 0, 0, 0, 0, 0, 0, 0x49, 0x03, 0x0C, 0x24, 0xE9, 0, 0, 0, 0};
    u64 period = (u64)(uintptr_t)&g_render_period;
    memcpy(c + 2, &period, 8);
    s32 d = (s32)((s64)(EB + CADENCE_ADD + 4) - (s64)(u64)(stub + sizeof c));
    memcpy(c + 15, &d, 4);
    memcpy(stub, c, sizeof c);
    g_pacer_stub = stub;
    return 1;
}
static void install_render_pacer(void) {
    u64 branch_end = EB + CADENCE_BRANCH + sizeof cadence_branch;
    int fps = atomic_load_explicit(&g_render_fps, memory_order_relaxed);
    __atomic_store_n(&g_render_period, render_period_for(fps), __ATOMIC_RELEASE);
    s32 d = (s32)((s64)(u64)g_pacer_stub - (s64)branch_end);
    memcpy((void*)(branch_end - 4), &d, 4);
    d1_detour_track_code(branch_end - 4, 4);
}

// ------------------------------------------------------------------------------------------
// the rate at boot
static void put_f32(u64 va, float v) { memcpy((void*)(EB + va), &v, 4); }
static int time_control_is_known(void) {
    static const u8 p[6] = {0xC7, 0x85, 0xBC, 0xFE, 0xFF, 0xFF}, r[6] = {0xC7, 0x85, 0xC4, 0xFE, 0xFF, 0xFF},
                    s[6] = {0xC7, 0x85, 0xC8, 0xFE, 0xFF, 0xFF};
    return code_is(0x592A03, p, 6) && code_is(0x592A17, r, 6) && code_is(0x592A21, s, 6);
}
static void set_boot_rate(int want_interp) {
    if (!time_control_is_known()) {
        d1_log("[rate] the time control isn't build 56578's: frame rate left alone");
        g_target = 0;
        return;
    }
    memcpy(&g_boot_rate, (void*)(EB + 0x592A17 + 6), 4);
    int want = g_set.fps;  // settings.ini or D1_FPS (settings.c); -1 = not set; 0 = uncapped with interpolation, else as not set
    if (want > 0 && (want < 30 || want > 240)) {
        d1_log("[rate] frame rate %d ignored (0 or 30..240)", want);
        want = -1;
    }
    if (want_interp) {
        // the console's own 30 Hz, so physics, combat and the world clock are the PS4's (D1_SIM_FPS=60 opts into 60)
        int sim = 30;
        const char* se = getenv("D1_SIM_FPS");
        if (se && *se) {
            int v = atoi(se);
            if (v == 30 || v == 60) sim = v;
            else d1_log("[rate] D1_SIM_FPS=%d ignored (use 30 or 60)", v);
        }
        g_sim_rate = sim;
        int rfps = want < 0 ? g_boot_rate : want;
        atomic_store_explicit(&g_render_fps, rfps, memory_order_release);
        g_target = sim;
        if (sim != g_boot_rate) {
            put_f32(0x592A03 + 6, 1001.0f / (float)sim);
            memcpy((void*)(EB + 0x592A17 + 6), &sim, 4);
            put_f32(0x592A21 + 6, 1000.0f / (float)sim);
        }
        // Decoupled sim + interpolated render requires wall-time accumulator (override off)
        u8* ov = (u8*)(EB + 0x18DCAA4);
        if (*ov != 0) { *ov = 0; d1_log("[rate] engine ticks by elapsed time (fixed-clock override off)"); }
        d1_log("[rate] simulation fixed at %d Hz; display cap %d%s (patch set %d)", g_sim_rate,
               rfps, rfps == 0 ? " (uncapped)" : (want >= 0 ? " from settings" : ""), g_boot_rate);
        return;
    }
    // coupled: the engine simulates every frame it shows
    int coupled = want > 0 ? want : g_boot_rate;
    g_sim_rate = coupled;
    atomic_store_explicit(&g_render_fps, coupled, memory_order_release);
    g_target = coupled;
    if (coupled != g_boot_rate) {
        put_f32(0x592A03 + 6, 1001.0f / (float)coupled);
        memcpy((void*)(EB + 0x592A17 + 6), &coupled, 4);
        put_f32(0x592A21 + 6, 1000.0f / (float)coupled);
    }
    u8* ov = (u8*)(EB + 0x18DCAA4);
    if (g_target > 30 && *ov == 1) { *ov = 0; d1_log("[rate] engine ticks by elapsed time (fixed-clock override off)"); }
    static const u8 oc60[4] = {0x48, 0x03, 0x4E, 0x28}, oc[4] = {0x48, 0x03, 0x4E, 0x08};
    if (g_target != 60 && code_is(0x594A3B, oc60, 4)) memcpy((void*)(EB + 0x594A3B), oc, 4);
    d1_log("[rate] frame rate %d%s (the patch file set %d)", g_target, want > 0 ? " from the settings" : "", g_boot_rate);
}

static void* rate_thread(void* a) {
    (void)a;
    pthread_setname_np(pthread_self(), "d1:rate");
    double last = now_s(), log_at = last + 10;
    u32 last_ticks = 0, rate = 0, prev_n = 0, ceiling = 0;
    u32 last_updates = atomic_load_explicit(&g_clock_updates, memory_order_relaxed);
    u64 last_flips = d1_flip_count();
    int mode = guard_mode();
    int have = 0, slow = 0, good = 0, mem_reports = 0;
    double sum_ticks = 0, sum_game = 0, sum_t = 0, slow_t = 0, last_sec = 0;
    u64 sum_flips = 0;
    for (;;) {
        usleep(500000);
        d1_guards_poll();
        // if Game:Main isn't calling clock_update (e.g. during loads), commit pending rate here
        u32 updates = atomic_load_explicit(&g_clock_updates, memory_order_relaxed);
        if (g_clock_hooks_ok && updates == last_updates &&
            atomic_load_explicit(&g_pending_rate, memory_order_acquire)) {
            pthread_mutex_lock(&g_clk_m);
            u32 want = atomic_exchange_explicit(&g_pending_rate, 0, memory_order_acq_rel);
            if (want) apply_rate_locked(want);
            pthread_mutex_unlock(&g_clk_m);
        }
        last_updates = updates;
        u64 c = gptr(CLOCK_PTR, 0x10);
        double t = now_s(), dt = t - last;
        if (!c) { last = t; have = 0; prev_n = 0; continue; }
        u32 n = *(volatile u32*)(c + 4), ticks = *(volatile u32*)(c + 0x0C);
        float tick = *(volatile float*)(c + 0x08);
        u64 flips = d1_flip_count();
        pthread_mutex_lock(&g_clk_m);  // not over a newer rate Game:Main is applying
        write_immediates(clock_rate(), 1);  // the clock is set up again after loads
        pthread_mutex_unlock(&g_clk_m);
        if (!rate || (n && n != rate && n == (u32)g_target)) rate = n;
        double sec = g_clock_hooks_ok ? d1clock_now(&g_clock, (const volatile void*)c) : 0;
        if (have && ticks >= last_ticks && n) {
            double passed = (ticks - last_ticks) * tick;
            // the rate may have changed in between: what the ticks really lasted, unless the clock was set in between
            if (g_clock_hooks_ok && sec >= last_sec && sec - last_sec < 2 * dt) passed = sec - last_sec;
            double tps = (ticks - last_ticks) / dt, game = passed / dt;
            g_stat_tps = (float)tps; g_stat_speed = (float)game;
            sum_ticks += ticks - last_ticks; sum_game += passed; sum_t += dt;
            sum_flips += flips - last_flips;
            if (game < 0.97) slow_t += dt;
            if (guard_mode() != mode) {  // switched in F10
                mode = guard_mode();
                ceiling = 0;
                slow = good = 0;
                if (mode != 2 && n != (u32)g_target && !atomic_load(&g_follow_on)) request_rate((u32)g_target);
            }
            if (mode == 1 && n == prev_n && tps >= 2 && !atomic_load(&g_follow_on)) {  // the clock stands still in loading and menus
                if (game < 0.97) {
                    good = 0;
                    if (++slow >= 3 && n > 30) {
                        u32 lower = (u32)(tps * 0.96);
                        if (lower < 30) lower = 30;
                        if (lower < n) {
                            d1_log("[rate] the engine ran %.0f ticks a second at %u: holding %u so game time stays real", tps, n, lower);
                            ceiling = n;
                            request_rate(lower);
                            rate = lower;
                        }
                        slow = 0;
                    }
                } else {
                    slow = 0;
                    if (n < (u32)g_target && ++good >= 20) {  // 10 s at real time: try higher
                        u32 up = n + (n / 8 > 5 ? n / 8 : 5);
                        if (ceiling && up >= ceiling) up = ceiling > n + 5 ? ceiling - 5 : n;
                        if (up > (u32)g_target) up = g_target;
                        if (up > n) { request_rate(up); rate = up; }
                        good = 0;
                    }
                }
            }
        }
        last = t; last_sec = sec; last_ticks = ticks; last_flips = flips; prev_n = n; have = 1;
        if (t >= log_at) {
            if (sum_t > 0 && sum_ticks > 0)
                d1_log("[rate] last %.0f s: %.1f frames/s, the engine at %u ticks/s took %.1f a second, game time %.2fx real (%.0f s slower than real)",
                       sum_t, sum_flips / sum_t, n, sum_ticks / sum_t, sum_game / sum_t, slow_t);
            unsigned by[3];
            for (int i = 0; i < 3; i++) by[i] = atomic_exchange_explicit(&g_frames_by_ticks[i], 0, memory_order_relaxed);
            if (by[0] | by[1] | by[2]) d1_log("[rate] frames with 0/1/2+ ticks: %u/%u/%u", by[0], by[1], by[2]);
            unsigned pwaits = atomic_exchange_explicit(&g_pacer_waits, 0, memory_order_relaxed);
            u64 pus = atomic_exchange_explicit(&g_pacer_us, 0, memory_order_relaxed);
            unsigned plate = atomic_exchange_explicit(&g_pacer_late, 0, memory_order_relaxed);
            if (pwaits)
                d1_log("[pacer] %u sleeps, %.1f ms asleep, %u late wakeups", pwaits, pus / 1000.0, plate);
            sum_ticks = sum_game = sum_t = slow_t = 0;
            sum_flips = 0;
            log_at = t + 10;
            if (++mem_reports % 6 == 1) d1_mem_hugepage_report();  // every minute
            ceiling = 0;
        }
    }
    return NULL;
}

void d1_rate_boot(void) {
    const char* e = getenv("D1_RATE_RULES");
    g_rules = !(e && *e == '0');
    if (g_set.interp) {
        g_decoupled = time_control_is_known() && prepare_render_pacer() && d1_interp_boot();
        if (!g_decoupled) d1_log("[rate] interpolation unavailable: the frame rate works as without D1_NATIVE_INTERP");
    }
    set_boot_rate(g_decoupled);
    if (!g_target) return;
    if (g_decoupled) {
        install_render_pacer();
        install_pacer_sleep();
        install_present_pacer();
    }
    const char* cc = getenv("D1_CLOCK_CONTINUITY");
    if (!g_decoupled && !(cc && *cc == '0')) install_clock_continuity();
    if (!g_decoupled) install_clock_outputs();
    if (!g_decoupled) d1_cloth_tick_boot();
    static const u8 s_slide[6] = {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57};  // push rbp; mov rbp, rsp; push r15
    const char* sl = getenv("D1_SLIDE_LOG");
    pthread_t slide;
    if (sl && *sl == '1' && d1_detour(0x384D20, s_slide, 6, on_slide_tick) && !pthread_create(&slide, NULL, slide_thread, NULL)) {
        pthread_detach(slide);
        d1_log("[slide] measured");
    }
#ifdef __APPLE__
    static const u8 s_start[7] = {0x4C, 0x89, 0x71, 0x10, 0x4C, 0x89, 0xF7};  // mov [rcx+0x10], r14; mov rdi, r14
    const char* even = getenv("D1_EVEN_STARTS");
    if (!g_decoupled && !(even && *even == '0'))
        d1_log(d1_detour(0x594AA3, s_start, 7, on_frame_start) ? "[rate] a frame that starts a little late keeps its place in time"
                                                                : "[rate] the limiter is the game's: unexpected code at eboot+0x594aa3");
#endif
    install_rules();
    write_immediates((u32)g_target, 0);
    if (g_imm_ok) d1_log("[rate] ground window: %d ticks", ticks_for(4, 30.0f / (float)g_target));
    d1_log("[rate] presenting %s; guard %s", d1_flip_immediate() ? "each frame as it arrives" : "on a 60 Hz timer",
           g_decoupled ? "off (interpolation)" : guard_mode() == 2 ? "one tick a drawn frame under the limit (D1_FPS_GUARD=2, floor 30)" :
           guard_mode() ? "on (lowers the rate when the engine can't keep real time)" : "off");
    pthread_t th;
    pthread_create(&th, NULL, rate_thread, NULL);
    pthread_detach(th);
}

// ---- live changes (the F10 panel) ----
void d1_rate_stats(float* ticks, float* speed) { *ticks = g_stat_tps; *speed = g_stat_speed; }
int d1_rate_sim(void) { return g_sim_rate ? g_sim_rate : g_target; }
int d1_render_cap(void) {
    return g_decoupled ? atomic_load_explicit(&g_render_fps, memory_order_relaxed) : 0;
}
int d1_rate_current(void) {
    if (g_decoupled) return d1_render_cap();
    u32 pending = atomic_load_explicit(&g_pending_rate, memory_order_relaxed);
    if (atomic_load(&g_follow_on) || atomic_load(&g_low)) return g_target;  // rule 2 keeps the player's limit
    if (pending) return (int)pending;
    u32 n = clock_rate();
    return n ? (int)n : g_target;
}
void d1_rate_set(int n) {
    if (!g_target) return;
    if (g_decoupled) {
        if (n != 0 && (n < 30 || n > 240)) return;
        __atomic_store_n(&g_render_period, render_period_for(n), __ATOMIC_RELEASE);
        atomic_store_explicit(&g_render_fps, n, memory_order_release);
        if (atomic_load_explicit(&g_present_cadence, memory_order_relaxed)) publish_present_cadence(n);
        if (n > 0) d1_log("[rate] display cap %d FPS (simulation fixed at %d Hz)", n, g_sim_rate);
        else d1_log("[rate] display cap uncapped (simulation fixed at %d Hz)", g_sim_rate);
        return;
    }
    if (n < 30 || n > 240) return;
    // the boot values too, so a loading screen that sets the clock up again keeps the new rate
    static const u8 p[6] = {0xC7, 0x85, 0xBC, 0xFE, 0xFF, 0xFF};
    if (code_is(0x592A03, p, 6)) {
        float per = 1001.0f / (float)n, step = 1000.0f / (float)n;
        d1_code_poke(EB + 0x592A03 + 6, &per, 4);
        d1_code_poke(EB + 0x592A17 + 6, &n, 4);
        d1_code_poke(EB + 0x592A21 + 6, &step, 4);
    }
    if (n > 30) *(volatile u8*)(EB + 0x18DCAA4) = 0;  // ticks by elapsed time
    static const u8 oc60[4] = {0x48, 0x03, 0x4E, 0x28}, oc[4] = {0x48, 0x03, 0x4E, 0x08};
    if (code_is(0x594A3B, oc60, 4)) d1_code_poke(EB + 0x594A3B, oc, 4);  // +0x08 is the same at 60, and right at any other rate
    g_target = n;
    g_sim_rate = n;
    atomic_store_explicit(&g_render_fps, n, memory_order_release);
    request_rate((u32)n);
    d1_log("[rate] frame rate %d (from the F10 panel)", n);
}
