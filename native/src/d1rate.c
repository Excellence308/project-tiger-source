// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: Destiny's frame rate (build 56578).
//
// The PS4 game simulates 30 ticks a second. The 60 Hz client patch (in the lab-orbit patch file)
// raises the engine's time control to 60, and with D1_FPS=N this file sets any rate from 30 to
// 240 at boot instead. Facts about the executable come from the D1 Reimagined research notes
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
// Engine clock continuity across live rate changes (F10 panel / FPS guard):
//   Changing ticks_per_second in place rescales tick_count * tick_length for all past ticks, which
//   jumps world time-of-day (e.g. day <-> night). A piecewise-linear segment table tracks elapsed
//   seconds across rate changes and commits pending rates synchronously at the frame boundary:
//     0x591632  clock reset (restarts segments at tick 0)
//     0x591707  clock set_tick (restarts segments at the authoritative tick)
//     0x591710  clock frame update (commits pending rate synchronously on Game:Main)
//     0x5916B0  game_time_seconds() -> piecewise-linear elapsed seconds
//     0x2A2F6F  activity world elapsed periods -> (sec(cur) - sec(anchor)) * 1000 / period_ms
//
// Rules the game counts in 30 Hz ticks or per rendered frame, scaled to real time:
//   recoil         0x900BA2: the kick scales by dt / tick with strengths per 30 Hz tick, so at
//                  60 recoil doubled; it now scales by dt x 30 (the same at the stock clock)
//   jump           the hold boost (0x6F58A0) counts ticks held up to 15 and arms a 10-tick
//                  buffer; at 60 a 100-200 ms press jumped 15-19% higher than on PS4
//   ground window  0x4DABCB / 0x4DAC1B (<= 4 ticks after leaving the ground), 0x4D3D61 (starts 16)
//   weapons        0x6FEF7D: whole-tick shot intervals at rates that are not multiples of 30
//   loading spin   0x7E2CB0: both the boot heartbeat (28 ms loop) and main-loop overlay (per-frame
//                  counter) drive the shader at 30 Hz units; now driven by CLOCK_MONOTONIC * 30
//   menu cursor    0xA7E166: gamepad cursor smoothing applies a per-30Hz-frame alpha each frame;
//                  now converted to continuous time: 1 - (1 - k)^(min(dt, 0.034) * 30)
//
// D1_FPS=N        frame rate 30..240 (default: what the patch file sets, 60 with the 60 Hz patch)
// D1_FPS_GUARD    1: when the engine can't simulate the rate (game time below real time), lower
//                 it to what it achieves and try higher again later. Default on above 60.
// D1_RATE_RULES=0 leaves the recoil, jump, ground-window, weapon, spinner and cursor rules alone.
// D1_FLIP_IMMEDIATE=0 presents on a 60 Hz timer as before, instead of as each frame arrives.
#define _GNU_SOURCE
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "d1.h"
#include "settings.h"
#ifdef __linux__
#include <x86intrin.h>
#include "d1pacer.h"
#endif

#define EB 0x400000ull
#define CADENCE_PTR 0x26BCD08
#define CLOCK_PTR 0x26BC880

static atomic_int g_render_fps;  // F10 publishes the cap to render workers
static int g_boot_rate, g_sim_rate, g_target, g_guard, g_rules, g_decoupled, g_immediate = -1;
static u64* g_render_period_slot;
typedef struct { float tps, speed; } HudRate;
static _Atomic(HudRate) g_hud_rate;  // publish both values together to the UI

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
    double phase = (t - g_spin_t0) * 30.0;
    pthread_mutex_unlock(&g_spin_m);
    x[0] = (float)phase;
}

// gamepad menu cursor smoothing (0xA7E166): the function stores frame dt at [rbp-0xA0] (capped at
// 0.034 s) and a per-30Hz-frame smoothing alpha k at [rbp-0xC4], then applies v -= k * (v - target)
// once per rendered frame. Convert k to continuous time so decay per second matches stock 30 Hz.
static void on_cursor_drag(u64* r, float* x) {
    (void)x;
    u64 rbp = r[11];
    float dt = *(float*)(rbp - 0xA0);
    float* kp = (float*)(rbp - 0xC4);
    float k = *kp;
    if (k > 0.0f && k < 1.0f && dt > 0.0f) {
        float d = dt < 0.034f ? dt : 0.034f;
        *kp = 1.0f - powf(1.0f - k, d * 30.0f);
    }
}

static const struct { u64 va; u8 width; s32 at30; u8 code[4]; } k_imm[] = {
    {0x4DABCB, 1, 4, {0x83, 0x7F, 0x50, 0x04}},   // cmp dword [rdi+0x50], 4
    {0x4DAC1B, 1, 4, {0x83, 0x7F, 0x50, 0x04}},
    {0x4D3D61, 4, 16, {0xC7, 0x43, 0x50, 0x10}},  // mov dword [rbx+0x50], 16
};
static int g_imm_ok;
static u32 g_imm_rate;
static s32* g_gw_slots; // 3 RW near-data slots: ground window limit (x2) and start value

static int parse_gw_cmp_tail(u64 site, u32* len_out, u8* kind_out, u8* cc_out, u64* taken_out) {
    const u8* p = (const u8*)(site + 4);
    if (p[0] >= 0x70 && p[0] <= 0x7F) {
        *len_out = 6;
        *kind_out = 1; // short Jcc
        *cc_out = (u8)(p[0] & 0x0F);
        *taken_out = site + 6 + (s64)(s8)p[1];
        return 1;
    }
    if (p[0] == 0x0F && (p[1] & 0xF0) == 0x80) {
        s32 rel = 0;
        memcpy(&rel, p + 2, 4);
        *len_out = 10;
        *kind_out = 1; // near Jcc
        *cc_out = (u8)(p[1] & 0x0F);
        *taken_out = site + 10 + (s64)rel;
        return 1;
    }
    if (p[0] == 0x0F && (p[1] & 0xF0) == 0x90 && (p[2] & 0xC0) == 0xC0) {
        *len_out = 7;
        *kind_out = 2; // setcc reg8
        *cc_out = (u8)(p[1] & 0x0F);
        *taken_out = 0;
        return 1;
    }
    return 0;
}

static int install_ground_window_stubs(void) {
    static const u8 mov16[7] = {0xC7, 0x43, 0x50, 0x10, 0x00, 0x00, 0x00};
    u32 cmp_len[2] = {0};
    u8 cmp_kind[2] = {0}, cmp_cc[2] = {0};
    u64 cmp_taken[2] = {0};
    for (unsigned i = 0; i < 2; i++) {
        u64 site = EB + k_imm[i].va - 3;
        if (!code_is(k_imm[i].va - 3, k_imm[i].code, 4) ||
            !parse_gw_cmp_tail(site, &cmp_len[i], &cmp_kind[i], &cmp_cc[i], &cmp_taken[i])) {
            d1_log("[rate] ground-window ticks left alone: unexpected code at eboot+0x%lx", k_imm[i].va - 3);
            return 0;
        }
    }
    if (!code_is(k_imm[2].va - 3, mov16, sizeof mov16)) {
        d1_log("[rate] ground-window ticks left alone: unexpected code at eboot+0x%lx", k_imm[2].va - 3);
        return 0;
    }
    s32* slots = (s32*)d1_near_rw_alloc(EB + k_imm[0].va - 3, 3 * sizeof(s32));
    if (!slots) return 0;
    slots[0] = 4;
    slots[1] = 4;
    slots[2] = 16;
    u8* stubs[3];
    for (unsigned i = 0; i < 3; i++) {
        stubs[i] = d1_near_alloc(EB + k_imm[i].va - 3, 64);
        if (!stubs[i]) return 0;
    }
    // Sites 0 and 1: cmp dword [rdi+0x50], <rw slot>; followed by original Jcc or setcc
    for (unsigned i = 0; i < 2; i++) {
        u64 site = EB + k_imm[i].va - 3;
        u8* p = stubs[i];
        static const u8 pre[] = {0x48, 0x8D, 0x64, 0x24, 0x80, 0x50};  // lea rsp,[rsp-128]; push rax
        memcpy(p, pre, sizeof pre); p += sizeof pre;
        *p++ = 0x8B; *p++ = 0x05;                                      // mov eax, [rip + slot]
        s32 d = (s32)((s64)(u64)&slots[i] - (s64)(u64)(p + 4));
        memcpy(p, &d, 4); p += 4;
        *p++ = 0x39; *p++ = 0x47; *p++ = 0x50;                         // cmp [rdi+0x50], eax
        static const u8 post[] = {0x58, 0x48, 0x8D, 0xA4, 0x24, 0x80, 0x00, 0x00, 0x00}; // pop rax; lea rsp,[rsp+128]
        memcpy(p, post, sizeof post); p += sizeof post;
        if (cmp_kind[i] == 1) {
            *p++ = 0x0F; *p++ = (u8)(0x80 | cmp_cc[i]);                // jcc taken
            d = (s32)((s64)cmp_taken[i] - (s64)(u64)(p + 4));
            memcpy(p, &d, 4); p += 4;
        } else {
            memcpy(p, (const void*)(site + 4), 3); p += 3;             // setcc reg8
        }
        *p++ = 0xE9;                                                   // jmp fallthrough
        d = (s32)((s64)(site + cmp_len[i]) - (s64)(u64)(p + 4));
        memcpy(p, &d, 4);
        u8 j[10];
        memset(j, 0x90, cmp_len[i]);
        j[0] = 0xE9;
        d = (s32)((s64)(u64)stubs[i] - (s64)(site + 5));
        memcpy(j + 1, &d, 4);
        memcpy((void*)site, j, cmp_len[i]);
        d1_detour_track_code(site, cmp_len[i]);
    }
    // Site 2: mov dword [rbx+0x50], <rw slot>
    {
        u64 site = EB + k_imm[2].va - 3;
        u8* p = stubs[2];
        static const u8 pre[] = {0x48, 0x8D, 0x64, 0x24, 0x80, 0x50};
        memcpy(p, pre, sizeof pre); p += sizeof pre;
        *p++ = 0x8B; *p++ = 0x05;
        s32 d = (s32)((s64)(u64)&slots[2] - (s64)(u64)(p + 4));
        memcpy(p, &d, 4); p += 4;
        *p++ = 0x89; *p++ = 0x43; *p++ = 0x50;                         // mov [rbx+0x50], eax
        static const u8 post[] = {0x58, 0x48, 0x8D, 0xA4, 0x24, 0x80, 0x00, 0x00, 0x00};
        memcpy(p, post, sizeof post); p += sizeof post;
        *p++ = 0xE9;
        d = (s32)((s64)(site + 7) - (s64)(u64)(p + 4));
        memcpy(p, &d, 4);
        u8 j[7] = {0xE9, 0, 0, 0, 0, 0x90, 0x90};
        d = (s32)((s64)(u64)stubs[2] - (s64)(site + 5));
        memcpy(j + 1, &d, 4);
        memcpy((void*)site, j, 7);
        d1_detour_track_code(site, 7);
    }
    g_gw_slots = slots;
    return 1;
}

static void update_ground_window(u32 n) {
    if (!g_imm_ok || !g_gw_slots || n == g_imm_rate || !n) return;
    for (unsigned i = 0; i < 3; i++) {
        s32 t = ticks_for(k_imm[i].at30, 30.0f / (float)n);
        if (t < 1) t = 1;
        if (k_imm[i].width == 1 && t > 127) t = 127;
        __atomic_store_n(&g_gw_slots[i], t, __ATOMIC_RELEASE);
    }
    g_imm_rate = n;
}

static void install_rules(void) {
    // Loading spinner and menu cursor smoothing run per rendered frame even at native 30 Hz sim.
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
    if (!g_rules) { d1_log("[rate] D1_RATE_RULES=0: the jump, ground-window, weapon, spinner and cursor rules stay unscaled"); return; }
    g_imm_ok = install_ground_window_stubs();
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
}

// ------------------------------------------------------------------------------------------
// piecewise-linear engine clock continuity across live rate changes
typedef struct {
    u32 start_tick;
    u32 rate;
    double base_sec;
} ClockSeg;

static pthread_mutex_t g_clk_m = PTHREAD_MUTEX_INITIALIZER;
static ClockSeg* g_segs;
static u32 g_nsegs, g_cap_segs;
static atomic_uint g_pending_rate;
static atomic_uint g_clock_updates;
static int g_clock_hooks_ok;

static void clock_seg_reset_locked(u32 start_tick, u32 rate, double base_sec) {
    if (!rate) return;
    if (!g_segs) {
        g_segs = malloc(16 * sizeof *g_segs);
        if (!g_segs) { g_nsegs = 0; return; }
        g_cap_segs = 16;
    }
    g_segs[0] = (ClockSeg){start_tick, rate, base_sec};
    g_nsegs = 1;
}

static double clock_tick_to_sec_locked(u32 tick, u32 fallback_rate) {
    if (!g_nsegs) return fallback_rate ? (double)(s32)tick / (double)fallback_rate : 0.0;
    if ((s32)tick <= (s32)g_segs[0].start_tick)
        return g_segs[0].base_sec + (double)(s32)(tick - g_segs[0].start_tick) / (double)g_segs[0].rate;
    u32 lo = 0, hi = g_nsegs - 1;
    while (lo < hi) {
        u32 mid = lo + (hi - lo + 1) / 2;
        if ((s32)g_segs[mid].start_tick <= (s32)tick) lo = mid;
        else hi = mid - 1;
    }
    return g_segs[lo].base_sec + (double)(s32)(tick - g_segs[lo].start_tick) / (double)g_segs[lo].rate;
}

static void clock_push_rate_locked(u32 tick, u32 old_rate, u32 new_rate) {
    if (!new_rate) return;
    double cur_sec = clock_tick_to_sec_locked(tick, old_rate ? old_rate : new_rate);
    if (!g_nsegs) { clock_seg_reset_locked(tick, new_rate, cur_sec); return; }
    ClockSeg* last = &g_segs[g_nsegs - 1];
    if (tick == last->start_tick) { last->rate = new_rate; return; }
    if ((s32)tick < (s32)last->start_tick) { clock_seg_reset_locked(tick, new_rate, cur_sec); return; }
    if (last->rate == new_rate) return;
    if (g_nsegs == g_cap_segs) {
        u32 ncap = g_cap_segs ? g_cap_segs * 2 : 16;
        ClockSeg* p = realloc(g_segs, (size_t)ncap * sizeof *g_segs);
        if (!p) { clock_seg_reset_locked(tick, new_rate, cur_sec); return; }
        g_segs = p;
        g_cap_segs = ncap;
    }
    g_segs[g_nsegs++] = (ClockSeg){tick, new_rate, cur_sec};
}

// five live values (cadence table + engine clock) committed under g_clk_m
static void apply_rate_locked(u32 n) {
    u64 t = gptr(CADENCE_PTR, 0x48), c = gptr(CLOCK_PTR, 0x10);
    if (!t || !c || !n) return;
    u32 old_rate = *(volatile u32*)(c + 4);
    u32 cur_tick = *(volatile u32*)(c + 0x0C);
    clock_push_rate_locked(cur_tick, old_rate, n);
    *(volatile u32*)(c + 4) = n;
    *(volatile u64*)(t + 0x08) = (u64)(1001000.0 / n + 0.5);
    *(volatile u64*)(t + 0x38) = n;
    *(volatile u64*)(t + 0x40) = (u64)(1000000.0 / n + 0.5);
    *(volatile float*)(c + 0x08) = 1.0f / (float)n;
    update_ground_window(n);
}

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

static void on_clock_reset(u64* r, float* x) {
    (void)x;
    u32 rate = (u32)r[15];
    if (!rate) return;
    pthread_mutex_lock(&g_clk_m);
    clock_seg_reset_locked(0, rate, 0.0);
    u32 exp = rate;
    atomic_compare_exchange_strong(&g_pending_rate, &exp, 0);
    pthread_mutex_unlock(&g_clk_m);
}

static void on_clock_set_tick(u64* r, float* x) {
    (void)x;
    u64 c = gptr(CLOCK_PTR, 0x10);
    if (!c) return;
    u32 rate = *(volatile u32*)(c + 4);
    if (!rate) return;
    u32 tick = (u32)r[9];
    pthread_mutex_lock(&g_clk_m);
    clock_seg_reset_locked(tick, rate, (double)(s32)tick / (double)rate);
    pthread_mutex_unlock(&g_clk_m);
}

static void on_clock_update(u64* r, float* x) {
    (void)r; (void)x;
    d1_tele_tick();
    atomic_fetch_add_explicit(&g_clock_updates, 1, memory_order_relaxed);
    if (!atomic_load_explicit(&g_pending_rate, memory_order_acquire)) return;
    pthread_mutex_lock(&g_clk_m);
    u32 want = atomic_exchange_explicit(&g_pending_rate, 0, memory_order_acq_rel);
    if (want) apply_rate_locked(want);
    pthread_mutex_unlock(&g_clk_m);
}

static PS4_SYSV_ABI float game_time_seconds(void) {
    u64 c = gptr(CLOCK_PTR, 0x10);
    if (!c || *(volatile u8*)c == 0) return 0.0f;
    pthread_mutex_lock(&g_clk_m);
    u32 ticks = *(volatile u32*)(c + 0x0C);
    u32 rate = *(volatile u32*)(c + 4);
    double sec = clock_tick_to_sec_locked(ticks, rate);
    pthread_mutex_unlock(&g_clk_m);
    return (float)sec;
}

static void on_world_elapsed(u64* r, float* x) {
    u64 world = r[12];
    if (!world || !d1_mem_valid_fast(world + 0x18, 4)) return;
    float period_ms = *(float*)(world + 0x18);
    if (!(period_ms > 0.0f)) return;
    u32 anchor = (u32)r[1];
    u32 cur = anchor + (u32)r[2];
    u32 rate = (u32)r[14];
    pthread_mutex_lock(&g_clk_m);
    double dt_s = clock_tick_to_sec_locked(cur, rate) - clock_tick_to_sec_locked(anchor, rate);
    pthread_mutex_unlock(&g_clk_m);
    x[0] = (float)(dt_s * 1000.0 / (double)period_ms);
}

static void install_clock_continuity(void) {
    static const u8 s_reset[5] = {0xC5, 0xFA, 0x11, 0x43, 0x08};             // vmovss [rbx+8], xmm0
    static const u8 s_set[6] = {0x48, 0x8B, 0x00, 0x89, 0x78, 0x0C};         // mov rax,[rax]; mov [rax+0xc],edi
    static const u8 s_upd[6] = {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57};         // push rbp; mov rbp,rsp; push r15
    static const u8 s_sec0[10] = {0x48, 0x8D, 0x05, 0xC9, 0xB1, 0x12, 0x02, 0x48, 0x8B, 0x00};
    static const u8 s_sec1[11] = {0xC5, 0xFA, 0x2A, 0x40, 0x0C, 0xC5, 0xFA, 0x59, 0x40, 0x08, 0xC3};
    static const u8 s_world[6] = {0xC4, 0xE3, 0x79, 0x0A, 0xC0, 0x01};       // vroundss xmm0,xmm0,xmm0,1
    int ok = code_is(0x591632, s_reset, 5) && code_is(0x591707, s_set, 6) &&
             code_is(0x591710, s_upd, 6) && code_is(0x5916B0, s_sec0, 10) &&
             code_is(0x5916C8, s_sec1, 11) && code_is(0x2A2F6F, s_world, 6);
    if (!ok) {
        d1_log("[rate] engine clock continuity not installed: unexpected code");
        return;
    }
    u64 site = EB + 0x5916B0;
    u8* stub = d1_near_alloc(site, 16);
    if (!stub) {
        d1_log("[rate] engine clock continuity not installed: near alloc failed");
        return;
    }
    ok = d1_detour(0x591632, s_reset, 5, on_clock_reset) &&
         d1_detour(0x591707, s_set, 6, on_clock_set_tick) &&
         d1_detour(0x591710, s_upd, 6, on_clock_update) &&
         d1_detour(0x2A2F6F, s_world, 6, on_world_elapsed);
    if (!ok) {
        d1_log("[rate] engine clock continuity: a detour failed (partly installed)");
        return;
    }
    u64 fn = (u64)(uintptr_t)game_time_seconds;
    u8 tr[12] = {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0};  // mov rax, fn; jmp rax
    memcpy(tr + 2, &fn, 8);
    memcpy(stub, tr, 12);
    u8 j[5] = {0xE9, 0, 0, 0, 0};
    s32 d = (s32)((s64)(u64)stub - (s64)(site + 5));
    memcpy(j + 1, &d, 4);
    memcpy((void*)site, j, 5);
    d1_detour_track_code(site, 5);
    g_clock_hooks_ok = 1;
    d1_log("[rate] engine clock keeps elapsed seconds continuous across rate changes");
}

// ------------------------------------------------------------------------------------------
// decoupled render pacer (0x594A3B): replaces [rsi+8]/[rsi+0x28] with our live render period
// so display FPS changes never touch the simulation clock (*0x26BC880 / *0x26BCD08).
static u64 render_period_for(int fps) {
    if (fps <= 0) return 0;  // uncapped
    if (fps == g_sim_rate) return (u64)(1001000.0 / (double)fps + 0.5);
    return (u64)(1000000.0 / (double)fps + 0.5);
}

// Two entries into this block. Only the branch at +0x594667 needs a new
// period. +0x594650 jumps to the MOV at +0x594a3f, inside the old 7-byte
// patch. Redirect the first branch and leave the entire original block intact.
enum { CADENCE_BRANCH = 0x594667, CADENCE_ADD = 0x594A3B };
static const u8 cadence_branch[] = {0x0F, 0x85, 0xCE, 0x03, 0, 0}; // jne +0x594a3b
static const u8 cadence_add[] = {0x48, 0x03, 0x4E, 0x08, 0x49, 0x89, 0xCC};
static const u8 cadence_add60[] = {0x48, 0x03, 0x4E, 0x28, 0x49, 0x89, 0xCC};

#ifdef __linux__
static atomic_uint g_pacer_waits, g_pacer_late;
static atomic_ullong g_pacer_us;
static _Thread_local DisplayPacer t_pacer;

// Publish the exact engine period (low 32 bits, ns) and a generation in one
// snapshot. Even a round trip through uncapped between two flips drops phase.
static _Atomic u64 g_present_cadence;
// Selected once at boot before publishing cadence.
static enum { PRESENT_EARLY = 1, PRESENT_DEADLINE, PRESENT_ADAPTIVE } g_present_mode;
static int g_ready_stats;
static void publish_present_cadence(int fps) {
    u64 old = atomic_load_explicit(&g_present_cadence, memory_order_relaxed);
    u64 period = render_period_for(fps) * 1000;
    if (!old || (u32)old != period)
        atomic_store_explicit(&g_present_cadence, (((old >> 32) + 1) << 32) | period, memory_order_release);
}

static void install_present_pacer(void) {
    const char* e = getenv("D1_PRESENT_PACE");
    if (!e || *e < '1' || *e > '3' || e[1] || !d1_flip_immediate()) return;
    g_present_mode = *e - '0';
    const char* stats = getenv("D1_READY_STATS");
    g_ready_stats = g_present_mode == PRESENT_ADAPTIVE && stats && !strcmp(stats, "1");
    publish_present_cadence(g_render_fps);
    d1_log("[rate] experimental %s present pacing enabled for capped non-FIFO flips",
           g_present_mode == PRESENT_ADAPTIVE ? "adaptive deadline" :
           g_present_mode == PRESENT_DEADLINE ? "deadline" : "early");
    if (g_ready_stats) d1_log("[rate] capped pre-lock readiness statistics enabled");
}

// Predict readiness relative to the producer's phase. A late frame goes
// straight through. Raise the estimate by at most half the hold budget
// per frame to limit the latency cost of an isolated spike.
// On early frames trim 1/32 of the spare time and discard any excess over
// the budget immediately. A steady workload converges to no sleep.
static u64 present_deadline(PresentPacer* p, u64 now, u64 budget) {
    u64 due = p->phase + p->work;
    if (due <= now) {
        u64 late = now - due;
        p->work += late < budget / 2 ? late : budget / 2;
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
    // Reserve 1/8 of recent pre-lock interval jitter (at most 250 us).
    // Clip before averaging so one stall can't train a long-lived margin.
    u64 expected = p->ready + period;
    u64 jitter = now > expected ? now - expected : expected - now;
    if (jitter > budget) jitter = budget;
    p->ready = now;
    p->margin = (7 * p->margin + jitter / 8) / 8;

    u64 due = p->deadline + period;
    u64 aim = now + p->margin;
    if (aim > due) {
        // Limit the cost of an isolated spike. Never wait on a late frame.
        u64 rise = aim - due;
        p->deadline = due + (rise < budget / 2 ? rise : budget / 2);
        return due;
    }
    // Release slack slowly while arrivals fluctuate, faster once quiet.
    // Drop excess phase immediately after a shift to a lighter workload.
    if (due - now > budget) due = now + budget;
    p->deadline = due - (due - aim) / (p->margin < budget / 64 ? 16 : 64);
    return p->deadline;
}

u64 d1_present_wait(PresentPacer* p, u64 now, u64 gnm, u64 video) {
    if (!p) return now;
    u64 cadence = atomic_load_explicit(&g_present_cadence, memory_order_acquire);
    u64 period = (u32)cadence;
    if (cadence != p->cadence) *p = (PresentPacer){.cadence = cadence};
    p->due = 0;
    p->result = PACE_OFF;
    if (!period) return now;

    // VideoOut still owns the flip label. Don't hold a queued or already
    // expensive frame, or one lacking the matching submit/queue timestamps.
    u64 max_age = period / 16;
    if (max_age > 1000000) max_age = 1000000;
    u64 budget = g_present_mode == PRESENT_EARLY ? max_age : 2 * max_age;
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
    // Retain the old prediction only for diagnostics. A GNM phase break
    // gets its own group so large gate stalls cannot silently disappear.
    if (g_ready_stats && p->phase && p->returned && target >= p->phase)
        p->due = p->deadline + period;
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
    if (wake <= now || wake - now < PACER_MIN_SLEEP_US * 1000) return now;
    if (wake - now > budget) wake = now + budget;
    struct timespec until = {wake / 1000000000, wake % 1000000000}, ts;
    if (atomic_load_explicit(&g_present_cadence, memory_order_acquire) != cadence) return now;
    int err = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL);
    u64 end = clock_gettime(CLOCK_MONOTONIC, &ts) ? now : (u64)ts.tv_sec * 1000000000 + ts.tv_nsec;
    p->result = PACE_WAIT;
    // No retries or busy wait. Retire the estimate after a missed wake.
    if (err || end < wake || end - wake >= PACER_SPIN_US * 1000) {
        p->result = PACE_MISS;
        p->phase = 0;
        p->resume = end + 1000000000;
    }
    return end < now ? now : end;
}

// Compare acquire/UI completion with the previous delivery target + period.
// This is software readiness, not GPU completion, wake time or scanout.
// Only normal mode 3 decisions have a prediction. A scheduler miss after
// the sample cannot change its bucket. Never associate by arrival order.
void d1_ready_add(ReadyStats stats[READY_BUCKETS], const PresentPacer* p, const FrameWork* work) {
    if (!p->due || !p->returned) return;
    u64 gnm = work->flip.gnm_ns, video = work->video_ns;
    if (!gnm || video < gnm || p->ready < video || p->returned < p->ready) return;
    int late = p->ready > p->due;
    unsigned group = p->result == PACE_RESET ? READY_PHASE_BREAK : late ? READY_LATE : READY_ON_TIME;
    ReadyStats* s = &stats[group];
    u64 distance = group == READY_PHASE_BREAK ? 0 : late ? p->ready - p->due : p->due - p->ready;
    s->n++;
    s->distance += distance;
    if (distance > s->peak) s->peak = distance;
    s->gnm_video += video - gnm;
    s->video_ready += p->ready - video;
    if (frame_has_sched_split(work)) {
        s->split++;
        s->gnm_first += work->first_command_ns - gnm;
        s->first_video += video - work->first_command_ns;
    }

    // The view and guest gate must belong to this exact flip. Count views,
    // not distinct mouse events. Lack of motion can reduce coverage.
    const InputTiming* t = &work->flip.input;
    u64 begin = t->guest_ns[GUEST_DEQUEUE], end = t->guest_ns[GUEST_READY];
    if (!t->view_ns || !t->gate.tracked || begin < t->view_ns || end < begin ||
        end > gnm || t->gate.sleep_ns > end - begin) return;
    s->matched++;
    s->view_gate += begin - t->view_ns;
    s->gate += end - begin;
    s->gate_sleep += t->gate.sleep_ns;
    s->gate_gnm += gnm - end;
    s->gnm_ready += p->ready - gnm;
    s->matched_distance += distance;
}

void d1_ready_report(const ReadyStats stats[READY_BUCKETS]) {
    static const char* names[] = {"on time", "late", "GNM phase break"};
    for (unsigned group = 0; group < READY_BUCKETS; group++) {
        const ReadyStats* s = &stats[group];
        if (!s->n) continue;
        const char* side = names[group];
        int late = group == READY_LATE;
        double k = 1e-6 / s->n;
        if (group == READY_PHASE_BREAK)
            d1_log("[frame-ready] %s (%u), mean ms GNM to video %.3f, video to ready %.3f",
                   side, s->n, s->gnm_video * k, s->video_ready * k);
        else
            d1_log("[frame-ready] %s (%u), pre-lock %s ms mean %.3f max %.3f, mean GNM to video %.3f, video to ready %.3f",
                   side, s->n, late ? "overrun" : "slack", s->distance * k, s->peak * 1e-6,
                   s->gnm_video * k, s->video_ready * k);
        if (s->split) {
            k = 1e-6 / s->split;
            d1_log("[frame-ready] %s command split (%u/%u), mean ms GNM to first command %.3f, first to video %.3f",
                   side, s->split, s->n, s->gnm_first * k, s->first_video * k);
        }
        if (!s->matched) continue;
        k = 1e-6 / s->matched;
        // The budget can be negative if the prediction predates the view.
        double budget = (s->view_gate + s->gate + s->gate_gnm + s->gnm_ready) * k
                        + (late ? -k : k) * s->matched_distance;
        d1_log("[frame-ready] %s guest (%u/%u), mean ms view to %s %.3f, view to gate %.3f, "
               "gate %.3f (sleep %.3f), gate exit to GNM %.3f, GNM to ready %.3f",
               side, s->matched, s->n, group == READY_PHASE_BREAK ? "ready" : "deadline", budget,
               s->view_gate * k, s->gate * k, s->gate_sleep * k, s->gate_gnm * k, s->gnm_ready * k);
    }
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
    struct timespec until = {wake / 1000000000, wake % 1000000000};
    if (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL)) return;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) return;
    u64 end = (u64)ts.tv_sec * 1000000000 + ts.tv_nsec;
    atomic_fetch_add_explicit(&g_pacer_waits, 1, memory_order_relaxed);
    atomic_fetch_add_explicit(&g_pacer_us, (end - now) / 1000, memory_order_relaxed);
    if (end >= wake + PACER_SPIN_US * 1000ull) {
        t_pacer.backoff = cap; // leave the next second's worth of polls to the guest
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
    if ((e && *e == '0') || !d1_flip_immediate()) return;
    if (code_is(0x5945A6, pacer_clock, sizeof pacer_clock) &&
        code_is(0x594AFC, pacer_divide, sizeof pacer_divide) &&
        code_is(0x163EA68, (const u8*)&pacer_scale, sizeof pacer_scale) &&
        code_is(0x594BC6, pacer_spin, sizeof pacer_spin) && code_is(0x594C27, pacer_poll, sizeof pacer_poll) &&
        d1_detour(0x5945C7, pacer_clock + sizeof pacer_clock - 7, 7, on_pacer_clock) &&
        d1_detour(0x594BCE, pacer_spin + 8, 5, on_pacer_spin))
        d1_log("[rate] capped outer timer yields before final %u us spin (D1_PACER_SLEEP=0 to disable)", PACER_SPIN_US);
    else
        d1_log("[rate] outer timer hook unavailable, keeping guest spin");
}
#endif

static int install_render_pacer(void) {
    if (!code_is(CADENCE_BRANCH, cadence_branch, sizeof cadence_branch) ||
        (!code_is(CADENCE_ADD, cadence_add, sizeof cadence_add) &&
         !code_is(CADENCE_ADD, cadence_add60, sizeof cadence_add60))) {
        d1_log("[rate] decoupled render pacer not installed: unexpected outer cadence branch or add");
        return 0;
    }
    u64 branch_end = EB + CADENCE_BRANCH + sizeof cadence_branch;
    u8* stub = d1_near_alloc(branch_end, 16);
    u64* slot = (u64*)d1_near_rw_alloc(branch_end, sizeof(u64));
    if (!stub || !slot) return 0;
    s64 slot_disp = (s64)(u64)slot - (s64)(u64)(stub + 7);
    if (slot_disp > 0x7fff0000ll || slot_disp < -0x7fff0000ll) return 0;
    g_render_period_slot = slot;
    __atomic_store_n(g_render_period_slot, render_period_for(g_render_fps), __ATOMIC_RELEASE);
    // add rcx, [rip + slot_disp]; jmp back to mov r12, rcx
    u8 c[12] = {0x48, 0x03, 0x0D, 0, 0, 0, 0, 0xE9};
    s32 d = (s32)slot_disp;
    memcpy(c + 3, &d, 4);
    d = (s32)((s64)(EB + CADENCE_ADD + 4) - (s64)(u64)(stub + sizeof c));
    memcpy(c + 8, &d, 4);
    memcpy(stub, c, sizeof c);
    d = (s32)((s64)(u64)stub - (s64)branch_end);
    memcpy((void*)(branch_end - 4), &d, 4);
    d1_detour_track_code(branch_end - 4, 4);
    return 1;
}

// ------------------------------------------------------------------------------------------
// the rate at boot (boot-time stubs read atomic RW near-data slots so live rate changes
// never mutate executable code)
static u32* g_time_slots; // [0]=period f32 bits, [1]=rate u32, [2]=step f32 bits

static void update_time_slots(u32 rate) {
    if (!g_time_slots || !rate) return;
    float per = 1001.0f / (float)rate, step = 1000.0f / (float)rate;
    u32 pb = 0, sb = 0;
    memcpy(&pb, &per, 4);
    memcpy(&sb, &step, 4);
    __atomic_store_n(&g_time_slots[0], pb, __ATOMIC_RELEASE);
    __atomic_store_n(&g_time_slots[1], rate, __ATOMIC_RELEASE);
    __atomic_store_n(&g_time_slots[2], sb, __ATOMIC_RELEASE);
}

static int install_time_control_stubs(u32 rate) {
    static const u64 vas[3] = {0x592A03, 0x592A17, 0x592A21};
    u32* slots = (u32*)d1_near_rw_alloc(EB + vas[0], 3 * sizeof(u32));
    if (!slots) return 0;
    u8* stubs[3];
    for (int i = 0; i < 3; i++) {
        stubs[i] = d1_near_alloc(EB + vas[i], 48);
        if (!stubs[i]) return 0;
    }
    g_time_slots = slots;
    update_time_slots(rate);
    for (int i = 0; i < 3; i++) {
        u64 site = EB + vas[i];
        u8* p = stubs[i];
        static const u8 pre[] = {0x48, 0x8D, 0x64, 0x24, 0x80, 0x50}; // lea rsp,[rsp-128]; push rax
        memcpy(p, pre, sizeof pre); p += sizeof pre;
        *p++ = 0x8B; *p++ = 0x05;                                     // mov eax, [rip + slot]
        s32 d = (s32)((s64)(u64)&slots[i] - (s64)(u64)(p + 4));
        memcpy(p, &d, 4); p += 4;
        *p++ = 0x89; *p++ = 0x85;                                     // mov [rbp + disp32], eax
        memcpy(p, (const void*)(site + 2), 4); p += 4;
        static const u8 post[] = {0x58, 0x48, 0x8D, 0xA4, 0x24, 0x80, 0x00, 0x00, 0x00};
        memcpy(p, post, sizeof post); p += sizeof post;
        *p++ = 0xE9;                                                  // jmp site + 10
        d = (s32)((s64)(site + 10) - (s64)(u64)(p + 4));
        memcpy(p, &d, 4);
        u8 j[10];
        memset(j, 0x90, sizeof j);
        j[0] = 0xE9;
        d = (s32)((s64)(u64)stubs[i] - (s64)(site + 5));
        memcpy(j + 1, &d, 4);
        memcpy((void*)site, j, sizeof j);
        d1_detour_track_code(site, sizeof j);
    }
    return 1;
}

static void set_boot_rate(int want_interp) {
    static const u8 p[6] = {0xC7, 0x85, 0xBC, 0xFE, 0xFF, 0xFF}, r[6] = {0xC7, 0x85, 0xC4, 0xFE, 0xFF, 0xFF},
                    s[6] = {0xC7, 0x85, 0xC8, 0xFE, 0xFF, 0xFF};
    if (!code_is(0x592A03, p, 6) || !code_is(0x592A17, r, 6) || !code_is(0x592A21, s, 6)) {
        d1_log("[rate] the time control isn't build 56578's: frame rate left alone");
        g_target = 0;
        return;
    }
    memcpy(&g_boot_rate, (void*)(EB + 0x592A17 + 6), 4);
    // In decoupled mode, default simulation to native PS4 console rate (30 Hz) so physics,
    // animations, combat, AI, and world clock are identical to console (D1_SIM_FPS=60 opts into 60).
    int sim = want_interp ? 30 : g_boot_rate;
    const char* se = getenv("D1_SIM_FPS");
    if (se && *se) {
        int v = atoi(se);
        if (v == 30 || v == 60) sim = v;
        else d1_log("[rate] D1_SIM_FPS=%d ignored (use 30 or 60)", v);
    }
    int want = g_set.fps;  // -1: default (patch rate); 0: uncapped; 30..240: display cap
    if (want > 0 && (want < 30 || want > 240)) {
        d1_log("[rate] frame rate %d ignored (0 or 30..240)", want);
        want = -1;
    }
    if (want_interp) {
        g_sim_rate = sim;
        g_render_fps = want < 0 ? g_boot_rate : want;
        g_target = sim;
        install_time_control_stubs((u32)sim);
        // Decoupled sim + interpolated render requires wall-time accumulator (override off)
        u8* ov = (u8*)(EB + 0x18DCAA4);
        if (*ov != 0) { *ov = 0; d1_log("[rate] engine ticks by elapsed time (fixed-clock override off)"); }
        d1_log("[rate] simulation fixed at %d Hz (native console); display cap %d%s (patch set %d)", g_sim_rate,
               g_render_fps, g_render_fps == 0 ? " (uncapped)" : (want >= 0 ? " from settings" : ""), g_boot_rate);
        return;
    }
    // Legacy coupled mode (D1_INTERP=0)
    int coupled = want > 0 ? want : g_boot_rate;
    g_sim_rate = coupled;
    g_render_fps = coupled;
    g_target = coupled;
    install_time_control_stubs((u32)coupled);
    u8* ov = (u8*)(EB + 0x18DCAA4);
    if (g_target > 30 && *ov == 1) { *ov = 0; d1_log("[rate] engine ticks by elapsed time (fixed-clock override off)"); }
    // Always normalize +0x28 to +0x08 at boot in coupled mode: +0x08 is identical at 60 Hz and
    // follows any live rate change without ever modifying executable code at runtime.
    static const u8 oc60[4] = {0x48, 0x03, 0x4E, 0x28}, oc[4] = {0x48, 0x03, 0x4E, 0x08};
    if (code_is(0x594A3B, oc60, 4)) {
        memcpy((void*)(EB + 0x594A3B), oc, 4);
        d1_detour_track_code(EB + 0x594A3B, 4);
    }
    d1_log("[rate] frame rate %d%s (the patch file set %d; coupled mode)", g_target, want > 0 ? " from the settings" : "", g_boot_rate);
}

enum {
    RATE_POLLS_PER_SEC = 2, HUD_RATE_SECONDS = 3,
    HUD_RATE_SAMPLES = HUD_RATE_SECONDS * RATE_POLLS_PER_SEC
};
typedef struct { double dt, tps, speed; } RateSample;
typedef struct {
    RateSample samples[HUD_RATE_SAMPLES];
} HudRateWindow;

static void reset_hud_rate(HudRateWindow* w) {
    *w = (HudRateWindow){0};
    atomic_store_explicit(&g_hud_rate, (HudRate){0}, memory_order_relaxed);
}

// Newest first. Weight by wall time, clipping the oldest interval when a
// poll runs late. During warmup only the available time contributes.
static void update_hud_rate(HudRateWindow* w, double dt, double tps, double speed) {
    memmove(w->samples + 1, w->samples, sizeof w->samples - sizeof w->samples[0]);
    w->samples[0] = (RateSample){dt, tps, speed};
    double elapsed = 0, ticks = 0, game = 0;
    for (unsigned i = 0; i < HUD_RATE_SAMPLES && elapsed < HUD_RATE_SECONDS; i++) {
        RateSample s = w->samples[i];
        double span = fmin(s.dt, HUD_RATE_SECONDS - elapsed);
        elapsed += span;
        ticks += span * s.tps;
        game += span * s.speed;
    }
    HudRate rate = {ticks / elapsed, game / elapsed};
    atomic_store_explicit(&g_hud_rate, rate, memory_order_relaxed);
}

static void* rate_thread(void* a) {
    (void)a;
    pthread_setname_np(pthread_self(), "d1:rate");
    double last = now_s(), log_at = last + 10;
    u32 last_ticks = 0, rate = 0, prev_n = 0, ceiling = 0;
    u32 last_updates = atomic_load_explicit(&g_clock_updates, memory_order_relaxed);
    u64 last_flips = d1_flip_count();
    int have = 0, slow = 0, good = 0, mem_reports = 0;
    double sum_ticks = 0, sum_game = 0, sum_t = 0, slow_t = 0;
    u64 sum_flips = 0;
    HudRateWindow hud = {0};
    for (;;) {
        usleep(1000000 / RATE_POLLS_PER_SEC);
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
        if (!c) {
            reset_hud_rate(&hud);
            last = t; have = 0; prev_n = 0; continue;
        }
        u32 n = *(volatile u32*)(c + 4), ticks = *(volatile u32*)(c + 0x0C);
        float tick = *(volatile float*)(c + 0x08);
        u64 flips = d1_flip_count();
        update_ground_window(n);  // keep ground window synced if the clock is reset after loads
        if (!rate || (n && n != rate && n == (u32)g_target)) rate = n;
        if (have && dt > 0 && ticks >= last_ticks && n && (!prev_n || n == prev_n)) {
            double tps = (ticks - last_ticks) / dt, game = tps * tick;
            update_hud_rate(&hud, dt, tps, game);
            sum_ticks += ticks - last_ticks; sum_game += (ticks - last_ticks) * tick; sum_t += dt;
            sum_flips += flips - last_flips;
            if (game < 0.97) slow_t += dt;
            g_guard = g_decoupled ? 0 : g_set.fps_guard;
            if (g_guard && tps >= 2) {  // the clock stands still in loading and menus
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
        } else {
            reset_hud_rate(&hud);
        }
        last = t; last_ticks = ticks; last_flips = flips; prev_n = n; have = 1;
        if (t >= log_at) {
#ifdef __linux__
            unsigned sleeps = atomic_exchange_explicit(&g_pacer_waits, 0, memory_order_relaxed);
            if (sleeps) {
                u64 us = atomic_exchange_explicit(&g_pacer_us, 0, memory_order_relaxed);
                unsigned late = atomic_exchange_explicit(&g_pacer_late, 0, memory_order_relaxed);
                d1_log("[pacer] %u outer sleeps, %.2f ms total, %u exhausted spin margin", sleeps, us / 1e3, late);
            }
#endif
            if (sum_t > 0 && sum_ticks > 0)
                d1_log("[rate] last %.0f s: %.1f frames/s, the engine at %u ticks/s took %.1f a second, game time %.2fx real (%.0f s slower than real)",
                       sum_t, sum_flips / sum_t, n, sum_ticks / sum_t, sum_game / sum_t, slow_t);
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
    // Prefer D1_NATIVE_INTERP over D1_INTERP so the launcher's emulator knob does not override d1native.
    const char* ie = getenv("D1_NATIVE_INTERP");
    if (!ie) ie = getenv("D1_INTERP");
    int want_interp = !(ie && *ie == '0');
    set_boot_rate(want_interp);
    if (!g_target) return;
    if (want_interp) {
        if (d1_interp_boot() && install_render_pacer()) {
            g_decoupled = 1;
#ifdef __linux__
            install_pacer_sleep();
            install_present_pacer();
#endif
        } else {
            d1_log("[rate] decoupled interpolation unavailable; falling back to coupled clock");
            g_decoupled = 0;
        }
    }
    g_guard = g_decoupled ? 0 : g_set.fps_guard;
    if (!g_decoupled) install_clock_continuity();
    install_rules();
    update_ground_window((u32)g_target);
    if (g_imm_ok) d1_log("[rate] ground window: %d ticks", ticks_for(4, 30.0f / (float)g_target));
    d1_log("[rate] presenting %s; mode %s", d1_flip_immediate() ? "each frame as it arrives" : "on a 60 Hz timer",
           g_decoupled ? "decoupled fixed-sim + interpolated render"
                       : (g_guard ? "coupled (guard on)" : "coupled (guard off)"));
    pthread_t th;
    pthread_create(&th, NULL, rate_thread, NULL);
    pthread_detach(th);
}

// ---- live changes (the F10 panel) ----
void d1_rate_stats(float* ticks, float* speed) {
    HudRate rate = atomic_load_explicit(&g_hud_rate, memory_order_relaxed);
    *ticks = rate.tps;
    *speed = rate.speed;
}
int d1_rate_sim(void) { return g_sim_rate ? g_sim_rate : g_target; }
int d1_render_cap(void) {
    return g_decoupled ? atomic_load_explicit(&g_render_fps, memory_order_relaxed) : 0;
}
int d1_rate_current(void) {
    if (g_decoupled) return d1_render_cap();
    u32 pending = atomic_load_explicit(&g_pending_rate, memory_order_relaxed);
    if (pending) return (int)pending;
    u32 n = clock_rate();
    return n ? (int)n : g_target;
}
void d1_rate_set(int n) {
    if (!g_target) return;
    if (g_decoupled) {
        if (n != 0 && (n < 30 || n > 240)) return;
        if (g_render_period_slot)
            __atomic_store_n(g_render_period_slot, render_period_for(n), __ATOMIC_RELEASE);
        atomic_store_explicit(&g_render_fps, n, memory_order_release);
#ifdef __linux__
        if (atomic_load_explicit(&g_present_cadence, memory_order_relaxed)) publish_present_cadence(n);
#endif
        if (n > 0) d1_log("[rate] display cap %d FPS (simulation fixed at %d Hz)", n, g_sim_rate);
        else d1_log("[rate] display cap uncapped (simulation fixed at %d Hz)", g_sim_rate);
        return;
    }
    if (n < 30 || n > 240) return;
    // Update RW time-control slots so any loading screen clock setup keeps the new rate without SMC.
    update_time_slots((u32)n);
    if (n > 30) *(volatile u8*)(EB + 0x18DCAA4) = 0;  // ticks by elapsed time
    g_target = n;
    g_sim_rate = n;
    g_render_fps = n;
    request_rate((u32)n);
    d1_log("[rate] frame rate %d (from the F10 panel)", n);
}
