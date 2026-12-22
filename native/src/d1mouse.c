// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: native keyboard-and-mouse look (Destiny 1's own KBM mode) and custom FOV (build 56578).
//
// Engine seams (build 56578, verified against eboot.bin and Project Tiger's d1_native_mouse):
//   menu cursor     0x985D00 mov ebx,[r15+0x210]: runs once per frame while a menu cursor exists;
//                   r15 is the UI root, cursor position floats at +0x350 / +0x354.
//   native KBM look 0x91C7DC mov [rbp-0x320],rbx: before 0x928670 (look input converter). For
//                   player 0 (r13 == eboot+0x273EFE0), when the mouse moved, sets record+0x2A0 = 1
//                   (Destiny 1's own native KBM flag) and writes direct per-sample angles into
//                   +0x2C8 (yaw) and +0x2D0/+0x2D8 (pitch), normalized by the engine's current
//                   [rbp-0x228]/[rbp-0x224] rates so mouse look is exact 1:1 horizontal/vertical,
//                   immune to controller sensitivity and sprint turn-radius reduction, and skips
//                   the entire 3120-byte pad stick-acceleration/curve/clamp block (0x91C817..0x91D447).
//                   When the mouse is idle, the record is untouched so gamepad stick look works.
//   restore look    0x91D447 mov r13,r14; mov [rbp-0x308],r15: restores record+0x2A0 and axes
//                   after the pad block (deferring +0x2D4 until the next pass so 0x91D9BC sees 0).
//   zoom scale      0x91D540 vmulss xmm1,xmm1,[rbp-0x38]: captures the engine's exact weapon ADS
//                   zoom ratio (xmm1 yaw, xmm0 pitch) for Phase 4 late-latched view rotation.
//   aim assist      0x91D7DE vxorps xmm0,xmm0,xmm0; vmovss xmm1,[rbp-0x58]: zeroes late target
//                   assist slowdown/friction ([rbp-0x58]/[rbp-0x54]) for player 0 under mouse use.
//   recoil offset   0x91C6B7 vmovss xmm0,[r15+0x18]: credits mouse pitch compensation against the
//                   recoil-recovery offset at [look_record+0xD0] (P+0xF0) so recovery only drains
//                   weapon kick and never pulls back mouse movement.
//   pitch recenter  0x921B07 vxorps xmm0,xmm0,xmm0; vmovss xmm1,[rbp-0x280]: neutralizes content
//                   pitch target and auto-look-centering latch (P+0xE8) for player 0 under mouse.
//   pitch spring    0x921F6F vmovss xmm3,[rbp-0x260]: neutralizes soft pitch-limit spring rate for
//                   player 0 under mouse while preserving the engine's hard clamp (+-1.4922565).
//   field of view   0x18DCA70: engine FOV override in degrees (-1: camera's own); 0x8F0300 / 0x8F0308.
#define _GNU_SOURCE
#include <math.h>
#include <pthread.h>
#include <string.h>
#include <time.h>

#include "d1.h"
#include "settings.h"
#include "trampoline.h"

#define EB 0x400000ull

// Build 56578 player 0 addresses and look constants
enum {
    VA_PLAYER0_INPUT   = 0x273EFE0,
    VA_LOOK_STATE_PTR  = 0x273EB28,
    LOOK_RECORD_BIAS   = 0x20,
    LOOK_PITCH_OFFSET  = 0x3C,
    LOOK_RECENTER_OFF  = 0xE8,
    RECOIL_OFFSET_OFF  = 0xD0,
};

// Base angular sensitivity: 0.030 deg/count (0.0005235988 rad/count) on BOTH yaw and pitch (1:1).
// Matches previous horizontal sensitivity at look_sens = 1.0 (default controller rate 2*pi/3 * 0.00025),
// while raising vertical to exact 1:1 and making both axes independent of controller sensitivity and sprint.
static const float k_rad_per_count = 0.0005235988f;
static const float k_recoil_eps = 1e-4f;

static pthread_mutex_t g_mm = PTHREAD_MUTEX_INITIALIZER;
static float g_dx, g_dy;
static float g_in_flight_yaw, g_in_flight_pitch;  // Stage 2: consumed by on_look, awaiting camera tick snapshot
// Bookkeeping follows the same two stages under g_mm. Director-absorbed
// motion is no longer a late latch, even if the camera is still interpolating.
static MouseTiming g_pending_time, g_flight_time;
// Only raw SDL additions may be folded into an already extracted camera.
// All other writers invalidate that snapshot while holding g_mm.
static u64 g_mouse_generation;
static float g_zoom_yaw = 1.0f, g_zoom_pitch = 1.0f;
static int g_last_aiming;
static u64 g_cursor_ms;       // last frame the menu cursor update ran
static atomic_int g_active_input_dev; // explicit active input device (D1InputDevice)
static u64 g_last_look_ms;    // last time player 0's look pass ran outside menus
static int g_installed;
static int g_native_look_ok;

static u64 now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u64)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

void d1_input_note_device(D1InputDevice dev) {
    if (dev == D1_INPUT_DEV_KBM || dev == D1_INPUT_DEV_GAMEPAD)
        atomic_store_explicit(&g_active_input_dev, (int)dev, memory_order_relaxed);
}

D1InputDevice d1_input_active_device(void) {
    return (D1InputDevice)atomic_load_explicit(&g_active_input_dev, memory_order_relaxed);
}

static int kbm_active(void) {
    return g_set.mouse && d1_input_active_device() == D1_INPUT_DEV_KBM;
}

static u64 look_state_base(void) {
    u64 p = 0;
    memcpy(&p, (const void*)(EB + VA_LOOK_STATE_PTR), 8);
    return p;
}

void d1_mouse_add(float dx, float dy) {
    if (!isfinite(dx) || !isfinite(dy)) return;
    if (dx == 0.0f && dy == 0.0f) return;
    // Start at the SDL handler, before contending for g_mm. SDL event
    // timestamps have their own epoch. Vulkan present uses CLOCK_MONOTONIC.
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    u64 ns = (u64)t.tv_sec * 1000000000ull + t.tv_nsec;
    pthread_mutex_lock(&g_mm);
    if (dx) g_pending_time.yaw_ns = ns;
    if (dy) g_pending_time.pitch_ns = ns;
    g_dx += dx;
    g_dy += dy;
    pthread_mutex_unlock(&g_mm);
    d1_input_note_device(D1_INPUT_DEV_KBM);
}

// Focus or capture lost. Leave the game's raw counts and look state alone.
void d1_mouse_reset_timing(void) {
    pthread_mutex_lock(&g_mm);
    g_mouse_generation++;
    g_pending_time = g_flight_time = (MouseTiming){0};
    pthread_mutex_unlock(&g_mm);
}

static void clear_motion(void) {
    pthread_mutex_lock(&g_mm);
    g_mouse_generation++;
    g_dx = g_dy = 0.0f;
    g_in_flight_yaw = g_in_flight_pitch = 0.0f;
    g_pending_time = g_flight_time = (MouseTiming){0};
    pthread_mutex_unlock(&g_mm);
}

// a menu cursor is up (its update ran within the last 100 ms)
int d1_mouse_menu(void) {
    u64 t = __atomic_load_n(&g_cursor_ms, __ATOMIC_RELAXED);
    return g_installed && t && now_ms() - t < 100;
}

// Phase 4 late-latch bridge (called by d1interp.c on camera director tick snapshots)
void d1_mouse_latch_tick(float* in_flight_yaw, float* in_flight_pitch, int reset_only) {
    pthread_mutex_lock(&g_mm);
    g_mouse_generation++;
    float y = g_in_flight_yaw, p = g_in_flight_pitch;
    g_flight_time = (MouseTiming){0};
    g_in_flight_yaw = 0.0f;
    g_in_flight_pitch = 0.0f;
    pthread_mutex_unlock(&g_mm);
    if (!reset_only) {
        if (in_flight_yaw) *in_flight_yaw = y;
        if (in_flight_pitch) *in_flight_pitch = p;
    } else {
        if (in_flight_yaw) *in_flight_yaw = 0.0f;
        if (in_flight_pitch) *in_flight_pitch = 0.0f;
    }
}

int d1_mouse_look_active(void) {
    u64 now = now_ms();
    u64 look_t = __atomic_load_n(&g_last_look_ms, __ATOMIC_RELAXED);
    return g_native_look_ok && g_set.mouse && !d1_mouse_menu() && look_t && (now - look_t < 150);
}

static int sample_angles(float* pend_yaw, float* pend_pitch, float* in_flight_yaw,
                         float* in_flight_pitch, MouseTiming* motion, int refresh) {
    if (!d1_mouse_look_active()) return 0;
    if (refresh) {
        if (pthread_mutex_trylock(&g_mm)) return 0;
        if (motion->generation != g_mouse_generation) {
            pthread_mutex_unlock(&g_mm);
            return 0;
        }
    } else {
        pthread_mutex_lock(&g_mm);
    }
    float dx = g_dx, dy = g_dy;
    float ify = g_in_flight_yaw, ifp = g_in_flight_pitch;
    float zy = g_zoom_yaw, zp = g_zoom_pitch;
    MouseTiming pending = g_pending_time, flight = g_flight_time;
    u64 generation = g_mouse_generation;
    int aiming = g_last_aiming;
    pthread_mutex_unlock(&g_mm);

    const float lim = 16384.0f;
    if (dx > lim) dx = lim; else if (dx < -lim) dx = -lim;
    if (dy > lim) dy = lim; else if (dy < -lim) dy = -lim;
    float sens = g_set.look_sens * (aiming ? g_set.ads_mult : 1.0f);
    float rad = k_rad_per_count * sens;
    *pend_yaw = -dx * rad * zy;
    *pend_pitch = (g_set.invert_y ? dy : -dy) * rad * zp;
    *in_flight_yaw = ify;
    *in_flight_pitch = ifp;
    *motion = (MouseTiming){*pend_yaw ? pending.yaw_ns : flight.yaw_ns,
                            *pend_pitch ? pending.pitch_ns : flight.pitch_ns, generation};
    return 1;
}

MouseTiming d1_mouse_pending_angles(float* pend_yaw, float* pend_pitch, float* in_flight_yaw,
                                    float* in_flight_pitch, int* active_out) {
    MouseTiming motion = {0};
    *active_out = sample_angles(pend_yaw, pend_pitch, in_flight_yaw, in_flight_pitch, &motion, 0);
    if (!*active_out) *pend_yaw = *pend_pitch = *in_flight_yaw = *in_flight_pitch = 0.0f;
    return motion;
}

// Replace the whole prediction, including reversals to zero. Neither read
// drains raw counts or changes what the next simulation tick will receive.
int d1_mouse_refresh_angles(MouseTiming* motion, float* yaw, float* pitch) {
    float py, pp, fy, fp;
    if (!sample_angles(&py, &pp, &fy, &fp, motion, 1)) return 0;
    *yaw = fy + py;
    *pitch = fp + pp;
    return 1;
}

static void on_cursor(u64* r, float* x) {
    (void)x;
    u64 now = now_ms();
    u64 prev = __atomic_exchange_n(&g_cursor_ms, now, __ATOMIC_RELAXED);
    pthread_mutex_lock(&g_mm);
    g_mouse_generation++;
    float dx = g_dx, dy = g_dy;
    g_dx = g_dy = 0.0f;
    g_in_flight_yaw = g_in_flight_pitch = 0.0f;
    g_pending_time = g_flight_time = (MouseTiming){0};
    pthread_mutex_unlock(&g_mm);
    if (!g_set.mouse || !prev || now - prev >= 100) return;  // menu just opened: no stale travel
    if (dx == 0.0f && dy == 0.0f) return;
    u64 root = r[1];  // r15 (regs: rflags, r15, r14, r13, ...)
    if (!d1_mem_valid(root + 0x350, 8)) return;
    float* xy = (float*)(root + 0x350);
    float nx = xy[0] + dx * g_set.cursor_sens, ny = xy[1] + dy * g_set.cursor_sens;
    if (isfinite(nx) && isfinite(ny)) { xy[0] = nx; xy[1] = ny; }
}

// Per-pass native KBM override state (runs on Game:Main)
typedef struct {
    u64 state;
    u64 frame;
    u8 mode;
    float axes[6];
    u64 pending_vert_state;
    float pending_vert;
    u64 mouse_frame;      // rbp of the pass driven by mouse (consumed by on_recoil_offset)
    u64 zoom_frame;       // rbp of player 0's pass (consumed by on_zoom_scale / on_assist)
    int zoom_seen;
    int mouse_pass;
    float raw_yaw_rad;    // pre-zoom yaw delta injected this pass
    float raw_pitch_rad;  // pre-zoom geometric pitch delta (+ = look up) injected this pass
    float est_zy, est_zp; // zoom estimate already booked into g_in_flight during on_look
} LookPass;
static __thread LookPass tl_lp;

static void on_look(u64* r, float* x) {
    (void)x;
    u64 r13 = r[3], rbp = r[11];
    if (r13 != EB + VA_PLAYER0_INPUT) return;
    d1_tele_tick();

    // Restore deferred +0x2D4 (stick pitch) from the previous mouse pass before anything reads it.
    if (tl_lp.pending_vert_state) {
        memcpy((u8*)tl_lp.pending_vert_state + 0x2D4, &tl_lp.pending_vert, 4);
        tl_lp.pending_vert_state = 0;
    }
    tl_lp.mouse_frame = 0;
    tl_lp.mouse_pass = 0;
    tl_lp.zoom_frame = 0;
    tl_lp.zoom_seen = 0;

    if (!g_set.mouse || d1_mouse_menu()) {
        clear_motion();
        return;
    }
    float dt = 0.0f;
    memcpy(&dt, (const void*)(rbp - 0x2DC), 4);
    if (!(dt > 0.0001f && dt <= 0.25f)) return;  // counts wait for the next valid tick

    __atomic_store_n(&g_last_look_ms, now_ms(), __ATOMIC_RELAXED);
    int aiming = ((const u8*)r13)[2] != 0;
    tl_lp.zoom_frame = rbp;

    // Drain Stage 1 counts and book Stage 2 in-flight angles atomically under g_mm so Phase 4
    // late-latch never observes a gap or double-count between Stage 1 and Stage 2.
    pthread_mutex_lock(&g_mm);
    g_mouse_generation++;
    float dx = g_dx, dy = g_dy;
    g_dx = g_dy = 0.0f;
    MouseTiming motion = g_pending_time;
    g_pending_time = (MouseTiming){0};
    g_last_aiming = aiming;
    float est_zy = g_zoom_yaw, est_zp = g_zoom_pitch;

    if (dx == 0.0f && dy == 0.0f) {
        pthread_mutex_unlock(&g_mm);
        return;  // idle mouse leaves controller stick look completely untouched
    }

    const float lim = 16384.0f;
    if (dx > lim) dx = lim; else if (dx < -lim) dx = -lim;
    if (dy > lim) dy = lim; else if (dy < -lim) dy = -lim;

    float rates[2] = {0.0f, 0.0f};
    memcpy(rates, (const void*)(rbp - 0x228), 8);

    float sens = g_set.look_sens * (aiming ? g_set.ads_mult : 1.0f);
    float rad = k_rad_per_count * sens;
    float target_yaw_rad = -dx * rad;
    float target_pitch_in = (g_set.invert_y ? -dy : dy) * rad;        // input-record sign (+ = down)
    float target_pitch_geom = (g_set.invert_y ? dy : -dy) * rad;      // world elevation sign (+ = up)

    int yaw_ok = isfinite(rates[0]) && fabsf(rates[0]) > 1e-4f;
    int pitch_ok = isfinite(rates[1]) && fabsf(rates[1]) > 1e-4f;
    float kbm_yaw = yaw_ok ? (target_yaw_rad / rates[0]) : 0.0f;
    float kbm_pitch = pitch_ok ? (target_pitch_in / rates[1]) : 0.0f;
    float raw_yaw = yaw_ok ? target_yaw_rad : 0.0f;
    float raw_pitch = pitch_ok ? target_pitch_geom : 0.0f;

    if (!isfinite(kbm_yaw) || !isfinite(kbm_pitch)) {
        pthread_mutex_unlock(&g_mm);
        return;
    }

    if (raw_yaw) g_flight_time.yaw_ns = motion.yaw_ns;
    if (raw_pitch) g_flight_time.pitch_ns = motion.pitch_ns;
    g_in_flight_yaw += raw_yaw * est_zy;
    g_in_flight_pitch += raw_pitch * est_zp;
    pthread_mutex_unlock(&g_mm);

    if (g_native_look_ok) {
        u8* rec = (u8*)r13;
        tl_lp.state = r13;
        tl_lp.frame = rbp;
        tl_lp.mode = rec[0x2A0];
        memcpy(tl_lp.axes, rec + 0x2C8, sizeof tl_lp.axes);
        float kbm_axes[6] = {kbm_yaw, 0.0f, kbm_pitch, 0.0f, kbm_pitch, 0.0f};
        memcpy(rec + 0x2C8, kbm_axes, sizeof kbm_axes);
        rec[0x2A0] = 1;  // Destiny 1 native KBM mode: skips 0x91C817..0x91D447 pad stick block
        tl_lp.mouse_frame = rbp;
        tl_lp.mouse_pass = 1;
        tl_lp.raw_yaw_rad = raw_yaw;
        tl_lp.raw_pitch_rad = raw_pitch;
        tl_lp.est_zy = est_zy;
        tl_lp.est_zp = est_zp;
    } else {
        // Fallback if restore site wasn't found (should not occur on build 56578)
        float* yaw = (float*)(r13 + 0x2CC);
        float* pitch = (float*)(r13 + 0x2D4);
        *yaw += kbm_yaw / dt;
        *pitch += kbm_pitch / dt;
    }
}

static void on_restore_look(u64* r, float* x) {
    (void)x;
    u64 rbp = r[11];
    if (!tl_lp.state || tl_lp.frame != rbp) return;
    u8* rec = (u8*)tl_lp.state;
    for (int i = 0; i < 6; i++) {
        if (i == 3) continue;  // +0x2D4 stays 0 until next on_look so 0x91D9BC sees 0
        memcpy(rec + 0x2C8 + (u64)i * 4, &tl_lp.axes[i], 4);
    }
    tl_lp.pending_vert_state = tl_lp.state;
    tl_lp.pending_vert = tl_lp.axes[3];
    rec[0x2A0] = tl_lp.mode;
    tl_lp.state = 0;
    tl_lp.frame = 0;
}

static void update_zoom_estimate(float zy, float zp) {
    pthread_mutex_lock(&g_mm);
    g_mouse_generation++;
    g_zoom_yaw = zy;
    g_zoom_pitch = zp;
    if (tl_lp.mouse_pass) {
        g_in_flight_yaw += tl_lp.raw_yaw_rad * (zy - tl_lp.est_zy);
        g_in_flight_pitch += tl_lp.raw_pitch_rad * (zp - tl_lp.est_zp);
        tl_lp.est_zy = zy;
        tl_lp.est_zp = zp;
    }
    pthread_mutex_unlock(&g_mm);
}

// 0x91D540: vmulss xmm1, xmm1, [rbp-0x38] — xmm1 = exact zoom_yaw, xmm0 = exact zoom_pitch
static void on_zoom_scale(u64* r, float* x) {
    u64 rbp = r[11];
    if (!tl_lp.zoom_frame || tl_lp.zoom_frame != rbp) return;
    float zp = x[0];   // xmm0 low lane
    float zy = x[8];   // xmm1 low lane
    if (!isfinite(zy) || !isfinite(zp) || zy < 0.0f || zy > 4.0f || zp < 0.0f || zp > 4.0f) return;
    tl_lp.zoom_seen = 1;
    update_zoom_estimate(zy, zp);
}

// 0x91D7DE: late target-assist slowdown/friction gate
static void on_assist(u64* r, float* x) {
    (void)x;
    u64 rbp = r[11];
    if (tl_lp.zoom_frame && tl_lp.zoom_frame == rbp) {
        if (!tl_lp.zoom_seen) update_zoom_estimate(1.0f, 1.0f);
        tl_lp.zoom_frame = 0;
    }
    if (!g_set.mouse || d1_mouse_menu()) return;
    u64 input = 0;
    memcpy(&input, (const void*)(rbp - 0x348), 8);
    if (input != EB + VA_PLAYER0_INPUT) return;
    if (!tl_lp.mouse_pass && !kbm_active()) return;
    float zero = 0.0f;
    memcpy((void*)(rbp - 0x58), &zero, 4);
    memcpy((void*)(rbp - 0x54), &zero, 4);
}

// 0x91C6B7: recoil-recovery offset gate (prevents recoil recovery from pulling back mouse aim)
static int mouse_clears_recoil_offset(float pitch_delta, float pitch_offset) {
    if (!(fabsf(pitch_delta) > k_recoil_eps) || !(fabsf(pitch_offset) > k_recoil_eps)) return 0;
    return ((pitch_delta > 0.0f) == (pitch_offset > 0.0f)) || (fabsf(pitch_delta) >= fabsf(pitch_offset));
}

static void on_recoil_offset(u64* r, float* x) {
    (void)x;
    u64 rbp = r[11], r15 = r[1];
    int override_pass = tl_lp.mouse_frame != 0 && tl_lp.mouse_frame == rbp;
    tl_lp.mouse_frame = 0;
    if (!override_pass || !g_set.mouse || d1_mouse_menu()) return;
    u64 look_rec = 0, input_rec = 0;
    memcpy(&look_rec, (const void*)(rbp - 0x330), 8);
    memcpy(&input_rec, (const void*)(rbp - 0x340), 8);
    u64 ls = look_state_base();
    if (!ls || look_rec != ls + LOOK_RECORD_BIAS || input_rec != EB + VA_PLAYER0_INPUT) return;
    float delta = 0.0f, offset = 0.0f;
    memcpy(&delta, (const void*)(r15 + 0x18), 4);
    memcpy(&offset, (const void*)(look_rec + RECOIL_OFFSET_OFF), 4);
    if (!mouse_clears_recoil_offset(delta, offset)) return;
    u64 cleared = 0;
    memcpy((void*)(look_rec + RECOIL_OFFSET_OFF), &cleared, 8);
}

// 0x921B07: neutralize content pitch target and auto-look-centering latch for player 0 under mouse
static void on_recenter(u64* r, float* x) {
    (void)x;
    if (!kbm_active() || d1_mouse_menu()) return;
    u64 r14 = r[2], r13 = r[3], rbp = r[11];
    u64 ls = look_state_base();
    if (!ls || r14 != ls || r13 != 0) return;
    float zero = 0.0f;
    memcpy((void*)(rbp - 0x280), &zero, 4);
    *(u8*)(r14 + r13 + LOOK_RECENTER_OFF) = 0;
}

// 0x921F6F: neutralize soft pitch-limit spring rate for player 0 under mouse (hard clamp intact)
static void on_pitch_spring(u64* r, float* x) {
    (void)x;
    if (!kbm_active() || d1_mouse_menu()) return;
    u64 r14 = r[2], r13 = r[3], rbp = r[11];
    u64 saved_player_off = 0;
    memcpy(&saved_player_off, (const void*)(rbp - 0x248), 8);
    u64 ls = look_state_base();
    if (!ls || r14 != ls || saved_player_off != 0 || r13 != ls + LOOK_PITCH_OFFSET) return;
    float zero = 0.0f;
    memcpy((void*)(rbp - 0x260), &zero, 4);
}

// ---- field of view ----
static int g_fov_ok;
static float g_last_written = -1, g_last_ratio = 1, g_last_default;
static int g_unflagged;
static const u8 k_jne[2] = {0x75, 0x2B};
static u32* g_fov_override_active; // RW near-data flag read by the boot-time FOV stub

// the camera settings object, found the way the game's 0x526F80 does
static const u8* camera_settings(void) {
    s32 h;
    memcpy(&h, (void*)(EB + 0x26B0A28), 4);
    if (h == -1) return (const u8*)(EB + 0x26B0800);
    s32 hi = h >> 13;
    u32 bucket = (((u32)hi >> 18) | 0x3FF) & (u32)hi;
    u64 idx = (u64)bucket << 6, reg_ptr, reg, pool, raw;
    s32 mask;
    u32 stride;
    memcpy(&reg_ptr, (void*)(EB + 0x1A238A0), 8);
    if (!d1_mem_valid(reg_ptr, 8)) return NULL;
    memcpy(&reg, (void*)reg_ptr, 8);
    if (!d1_mem_valid(reg + 0x10 + idx, 0x28)) return NULL;
    memcpy(&pool, (void*)(reg + 0x10 + idx), 8);
    memcpy(&stride, (void*)(reg + 0x30 + idx), 4);
    memcpy(&mask, (void*)(reg + 0x34 + idx), 4);
    u32 at = (u32)(h & 0x1FFF) * stride;
    if (!d1_mem_valid(pool + 8 + at, 8)) return NULL;
    memcpy(&raw, (void*)(pool + 8 + at), 8);
    u64 addr = pool + at - ((u64)(s64)mask & raw);
    return d1_mem_valid(addr, 0x20) ? (const u8*)addr : NULL;
}

static void on_fov(u64* r, float* x) {
    (void)x;
    float custom = g_set.fov;
    float* slot = (float*)(EB + 0x18DCA70);
    if (custom <= 0) {
        if (g_fov_override_active && __atomic_load_n(g_fov_override_active, __ATOMIC_RELAXED)) {
            __atomic_store_n(g_fov_override_active, 0u, __ATOMIC_RELEASE);
            *slot = -1;
            g_last_written = -1;
            g_last_ratio = 1;
        }
        return;
    }
    if (g_fov_override_active) __atomic_store_n(g_fov_override_active, 1u, __ATOMIC_RELEASE);
    u64 r13 = r[3], view;
    memcpy(&view, (void*)(r13 + 8), 8);
    float ratio = g_last_ratio;
    if (view && d1_mem_valid(view, 0x34) && (((u8*)view)[1] & 0x80)) {
        const u8* cs = camera_settings();
        float def = cs ? *(const float*)(cs + 0x18) : g_last_default;
        if (cs && isfinite(def) && def > 0) g_last_default = def;
        if (!(def > 0)) return;
        float v = *(float*)(view + 0x30);
        int own = fabsf(v - g_last_written) <= fmaxf(1e-5f, g_last_written * 1e-4f);
        if (!own && isfinite(v) && v > 0) {
            ratio = v / def;
            if (ratio < 0.05f) ratio = 0.05f;
            if (ratio > 2) ratio = 2;
        }
        g_unflagged = 0;
    } else if (++g_unflagged >= 10) {
        // no first-person camera (character creation, cutscenes, the sparrow): the game's own FOV
        g_last_ratio = 1;
        g_last_written = -1;
        *slot = -1;
        return;
    }
    g_last_ratio = ratio;
    g_last_written = custom * ratio * 0.017453292f;
    *slot = custom * ratio;
}

// Boot-time FOV stub covering 0x8F0300..0x8F030A (mov rax,[r13+8]; test byte [rax+1],0x80; jne +0x2B).
// Reads atomic *g_fov_override_active in RW near-data so toggling custom FOV never mutates code.
static int install_fov_stub(const u8 s_fov[8]) {
    u64 site = EB + 0x8F0300;
    if (!d1_module_by_addr(site) || memcmp((void*)site, s_fov, 8) || memcmp((void*)(site + 8), k_jne, 2))
        return 0;
    u32* flag = (u32*)d1_near_rw_alloc(site, sizeof(u32));
    u8* t = d1_near_alloc(site, 512);
    if (!flag || !t) return 0;
    *flag = 0;
    g_fov_override_active = flag;
    u8* p = tramp_emit_save(t);
    p = tramp_emit_call_host(p, on_fov);
    p = tramp_emit_restore(p);
    // mov rax, [r13 + 8]
    memcpy(p, s_fov, 4); p += 4;
    // cmp dword [rip + flag], 0
    s64 flag_disp = (s64)(u64)flag - (s64)(u64)(p + 7);
    if (flag_disp > 0x7fff0000ll || flag_disp < -0x7fff0000ll) return 0;
    *p++ = 0x83; *p++ = 0x3D; p = tramp_put32(p, flag_disp); *p++ = 0x00;
    // jne .override
    *p++ = 0x75;
    u8* jne_disp = p++;
    // stock path: test byte [rax + 1], 0x80; jnz EB+0x8F0335; jmp EB+0x8F030A
    memcpy(p, s_fov + 4, 4); p += 4;
    *p++ = 0x0F; *p++ = 0x85; p = tramp_put32(p, (s64)(EB + 0x8F0335) - (s64)(u64)(p + 4));
    *p++ = 0xE9; p = tramp_put32(p, (s64)(EB + 0x8F030A) - (s64)(u64)(p + 4));
    // .override: test byte [rax + 1], 0x80; jmp EB+0x8F030A (same flags as stock NOP'd jne)
    *jne_disp = (u8)(p - (jne_disp + 1));
    memcpy(p, s_fov + 4, 4); p += 4;
    *p++ = 0xE9; p = tramp_put32(p, (s64)(EB + 0x8F030A) - (s64)(u64)(p + 4));
    u8 j[10];
    memset(j, 0x90, sizeof j);
    j[0] = 0xE9;
    tramp_put32(j + 1, (s64)(u64)t - (s64)(site + 5));
    memcpy((void*)site, j, sizeof j);
    d1_detour_track_code(site, sizeof j);
    return 1;
}

void d1_mouse_install(void) {
    static const u8 s_cursor[7]   = {0x41, 0x8B, 0x9F, 0x10, 0x02, 0x00, 0x00};
    static const u8 s_look[7]     = {0x48, 0x89, 0x9D, 0xE0, 0xFC, 0xFF, 0xFF};
    static const u8 s_restore[10] = {0x4D, 0x89, 0xF5, 0x4C, 0x89, 0xBD, 0xF8, 0xFC, 0xFF, 0xFF};
    static const u8 s_zoom[5]     = {0xC5, 0xF2, 0x59, 0x4D, 0xC8};
    static const u8 s_assist[9]   = {0xC5, 0xF8, 0x57, 0xC0, 0xC5, 0xFA, 0x10, 0x4D, 0xA8};
    static const u8 s_recoil[6]   = {0xC4, 0xC1, 0x7A, 0x10, 0x47, 0x18};
    static const u8 s_recenter[12]= {0xC5, 0xF8, 0x57, 0xC0, 0xC5, 0xFA, 0x10, 0x8D, 0x80, 0xFD, 0xFF, 0xFF};
    static const u8 s_spring[8]   = {0xC5, 0xFA, 0x10, 0x9D, 0xA0, 0xFD, 0xFF, 0xFF};
    static const u8 s_fov[8]      = {0x49, 0x8B, 0x45, 0x08, 0xF6, 0x40, 0x01, 0x80};

    int c = d1_detour(0x985D00, s_cursor, 7, on_cursor);
    int l = d1_detour(0x91C7DC, s_look, 7, on_look);
    int r = d1_detour(0x91D447, s_restore, 10, on_restore_look);
    int z = d1_detour(0x91D540, s_zoom, 5, on_zoom_scale);
    int a = d1_detour(0x91D7DE, s_assist, 9, on_assist);
    int rc = d1_detour(0x91C6B7, s_recoil, 6, on_recoil_offset);
    int rn = d1_detour(0x921B07, s_recenter, 12, on_recenter);
    int sp = d1_detour(0x921F6F, s_spring, 8, on_pitch_spring);
    g_installed = c && l;
    g_native_look_ok = l && r;
    g_fov_ok = install_fov_stub(s_fov);
    d1_log("[mouse] menu cursor %s, native KBM look %s (restore %d zoom %d assist %d recoil %d recenter %d spring %d), custom FOV %s",
           c ? "on" : "NOT FOUND", g_native_look_ok ? "on (1:1, sprint-free)" : "fallback",
           r, z, a, rc, rn, sp, g_fov_ok ? "available" : "NOT FOUND");
}
int d1_fov_available(void) { return g_fov_ok; }
