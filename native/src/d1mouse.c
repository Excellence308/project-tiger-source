// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: native keyboard-and-mouse look (Destiny 1's own KBM mode) and custom FOV (build 56578).
//
// Engine seams (build 56578, verified against eboot.bin and Project Tiger's d1_native_mouse):
//   CUI update      0x980635 mov dword [r15+0x8EC],0: runs once per frame on Game:Main right after
//                   both CUI windows (0 and 1) finish updating; r15 is the CUI manager singleton
//                   (EB+0x2757090, init byte EB+0x2757990). Mirrors CUI's own input router
//                   (0x959974 / 0x981810 / 0x981870: Window 1 priority over Window 0, top-to-bottom
//                   walk for first non-closing screen with flags_a8 & 0x4) and blocking-UI screen
//                   type mask (0x8de9d0: 0x3FFF673BECDULL) to distinguish cursor menus vs cursor-less
//                   modal dialogs vs gameplay.
//   menu cursor     0x985D00 mov ebx,[r15+0x210]: runs once per frame for every screen with a cursor
//                   widget ([r15+0x398] != 0); r15 is the c_screen_widget, cursor floats at
//                   +0x350 / +0x354. Gated to r15 == top_input_screen so occluded background menus
//                   (e.g. Settings behind an "ARE YOU SURE?" modal dialog) stay frozen.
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
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "d1.h"
#include "settings.h"
#include "trampoline.h"
#include "ui.h"

#define EB 0x400000ull

// Build 56578 player 0, CUI manager, and look addresses/constants
enum {
    VA_PLAYER0_INPUT   = 0x273EFE0,
    VA_LOOK_STATE_PTR  = 0x273EB28,
    VA_CUI_MGR         = 0x2757090, // 0x982110: (0x275709F & ~0xF)
    VA_CUI_INIT        = 0x2757990, // 0x982160: CUI manager initialized byte
    CUI_WIN0_LIST_OFF  = 0xD0,      // Window 0 screen list head (stride 0x38 -> Window 1 at 0x108)
    CUI_WIN0_MASK_OFF  = 0xE0,      // Window 0 active screen-type bitmask (0x982740)
    CUI_WIN0_AUX_OFF   = 0xE8,      // Window 0 aux screen-type bitmask (0x982770)
    CUI_WIN1_LIST_OFF  = 0x108,
    CUI_WIN1_MASK_OFF  = 0x118,     // Window 1 active screen-type bitmask (0xE0 + 0x38)
    CUI_WIN1_AUX_OFF   = 0x120,     // Window 1 aux screen-type bitmask (0xE8 + 0x38)
    CUI_SCREEN_NODE    = 0x510,     // list node offset inside c_screen_widget
    CUI_SCREEN_FLAGS   = 0xA8,      // bit 0x4 = accepts input, 0x8000 = back-dismissible, 0x8000000 = covers below
    CUI_SCREEN_TYPE    = 0x2D4,     // screen_type enum (0..0x29)
    CUI_SCREEN_STATE   = 0x2E0,     // bit 0x2 = closing
    CUI_SCREEN_CURSOR  = 0x398,     // non-null when screen owns a cursor widget
    CUI_WIDGET_FLAGS   = 0x1E,      // bit 0x1 = active/visible (0x98ea88)
    CUI_WIDGET_NODE    = 0x38,      // intrusive child-list node inside c_cui_widget (0x98ea90)
    CUI_WIDGET_CHILDS  = 0x48,      // intrusive children list head inside c_cui_widget (0x98ea74)
    CUI_WIDGET_PROPS   = 0x98,      // property table (0x994260 / 0x994290: 1=x, 2=y, 3=w, 4=h)
    CUI_TEXT_VT        = 0x1950BE0, // c_text_widget vtable VA (build 56578)
    CUI_TEXT_RICH      = 0x1B0,     // s_rich_text* list head of UTF-16 runs (0x8dc334)
    CUI_TEXT_LAYOUT    = 0x1C8,     // laid-out text bounds (+0x60..+0x6C: x0,y0,x1,y1; 0x970830)
    LOOK_RECORD_BIAS   = 0x20,
    LOOK_PITCH_OFFSET  = 0x3C,
    LOOK_RECENTER_OFF  = 0xE8,
    RECOIL_OFFSET_OFF  = 0xD0,
};

// Build 56578 0x8de9d0: exact gameplay-blocking bitmasks tested against mgr+0xE0/0xE8/0x118/0x120.
static const u64 k_cui_blocking_mask = 0x3FFF673BECDull;
static const u64 k_cui_aux_mask      = 0x3FFF673BECEull;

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
static u64 g_cursor_ms;       // last frame the active menu cursor update ran
static u64 g_cui_ms;          // last frame c_cui_manager::update ran
static atomic_int g_cui_ui_mode;          // D1MouseUiMode published on Game:Main
static atomic_int g_active_input_dev;     // explicit active input device (D1InputDevice)
static atomic_int g_on_controller_layout; // 1 while Settings -> Button Layout screen is active
static atomic_int g_on_tabbed_menu;       // 1 while top screen owns the Roster/Progress/Character/Inventory/Settings tab bar
static u64 g_last_look_ms;    // last time player 0's look pass ran outside menus
static int g_installed;
static int g_cui_ok;
static int g_cui_dirty_ok;
static int g_native_look_ok;
static int g_kbm_gp_ok;
static int g_last_glyph_ctx = -1;
static u64 g_last_keys_gen;
static u64 g_last_glyph_refresh_ms;
static _Atomic u64 g_dev_switch_ms;

// Persistent KBM gameplay button hold/latch and discrete wheel-tap state (Game:Main, player 0)
static u8  g_kbm_frames[D1_ACT_COUNT];
static u16 g_kbm_msec[D1_ACT_COUNT];
static u8  g_kbm_saved_flags[D1_ACT_COUNT];
static u32 g_kbm_tap_seen[D1_ACT_COUNT];
static u8  g_kbm_tap_pending[D1_ACT_COUNT];
static u32 g_kbm_tap_flush_seen;
static int g_kbm_flags_valid;
static u64 g_kbm_last_ms;

// Measure-pass, MODE 1 preceding-text, and Super-combo TLS context for on_glyph_lookup (0x8D68D0).
static __thread u64 tl_meas_run;
static __thread u64 tl_meas_head;
static __thread u64 tl_super_l1_ptr;
static __thread u64 tl_super_plus_ptr;
static __thread u64 tl_super_end_ptr;
static __thread u64 tl_m1_end;
static __thread u64 tl_m1_last_ptr;
static __thread u16 tl_m1_buf[32];
static __thread int tl_m1_n;

// Live modal clickable buttons (extracted from top CUI screen's c_text_widget tree) and cursor handoff.
#define MAX_MODAL_BTNS 8
typedef struct {
    float x0, y0, x1, y1; // normalized [0..1] in 16:9 CUI canvas
    u32 button;           // PS4 pad bit (B_CROSS=0x4000, B_CIRCLE=0x2000, B_SQUARE=0x8000, B_TRIANGLE=0x1000)
} ModalBtn;

static pthread_mutex_t g_modal_mu = PTHREAD_MUTEX_INITIALIZER;
static ModalBtn g_modal_btns[MAX_MODAL_BTNS];
static int g_modal_nbtns;
static float g_modal_nx = 0.5f, g_modal_ny = 0.5f;
static int g_modal_cursor_valid;
static int g_modal_hover_idx = -1;
static u64 g_modal_hover_since_ms;
static float g_last_cursor_nx = 0.5f, g_last_cursor_ny = 0.5f;
static float g_sync_cursor_nx = 0.5f, g_sync_cursor_ny = 0.5f;
static int g_sync_cursor_pending;
static u64 g_logged_modal_screen;
static u64 g_ctrl_checked_top;

static int ptr_readable(u64 addr, u64 len) {
    if (!addr || !len) return 0;
    if (d1_mem_valid(addr, len)) return 1;
    // Allow reads inside the current thread's own live stack frame (d1_mem_valid only tracks guest
    // heap/direct memory and loaded modules, not host pthread stack frames).
    volatile int stack_anchor = 0;
    u64 sp = (u64)(uintptr_t)&stack_anchor;
    return addr + len >= addr && addr >= sp - 0x40000ull && addr + len <= sp + 0x40000ull;
}

static u64 now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u64)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

void d1_input_note_device(D1InputDevice dev) {
    if (dev != D1_INPUT_DEV_KBM && dev != D1_INPUT_DEV_GAMEPAD) return;
    int cur = atomic_load_explicit(&g_active_input_dev, memory_order_relaxed);
    if (cur == (int)dev) return;
    // Hysteresis in live gameplay/UI: prevent rapid ping-ponging if both DS4 and KBM are touched
    // simultaneously, while keeping deliberate switches (> 250 ms idle) instantaneous.
    if (g_installed) {
        u64 now = now_ms();
        u64 prev = atomic_load_explicit(&g_dev_switch_ms, memory_order_relaxed);
        if (prev && now >= prev && (now - prev) < 250) return;
        atomic_store_explicit(&g_dev_switch_ms, now, memory_order_relaxed);
    }
    atomic_store_explicit(&g_active_input_dev, (int)dev, memory_order_relaxed);
}

D1InputDevice d1_input_active_device(void) {
    return (D1InputDevice)atomic_load_explicit(&g_active_input_dev, memory_order_relaxed);
}

int d1_mouse_controller_layout_active(void) {
    return atomic_load_explicit(&g_on_controller_layout, memory_order_relaxed) != 0;
}

static int kbm_active(void) {
    return g_set.mouse && d1_input_active_device() == D1_INPUT_DEV_KBM;
}

// True when KBM PC glyphs (U+E200+) should be shown instead of authentic PS4 controller icons:
// disabled when Controller prompts are forced, when Gamepad is the active device (in Auto mode),
// or on the Settings -> Button Layout controller diagram screen.
__attribute__((weak)) int d1_glyphs_active(void) { return g_set.mouse != 0; }
static void refresh_screen_flags(int force_scan);

static int pc_glyphs_live(void) {
    if (!d1_glyphs_active() || g_set.prompts == 2)
        return 0;
    if (g_set.prompts == 0 && d1_input_active_device() == D1_INPUT_DEV_GAMEPAD)
        return 0;
    refresh_screen_flags(0);
    return !atomic_load_explicit(&g_on_controller_layout, memory_order_relaxed);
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

// Exact mirror of 0x981810 / 0x981870: walk a CUI window's doubly-linked screen stack from top
// (head->prev at +0x8) to bottom, returning the first non-closing screen with ACCEPTS_INPUT (0x4).
static u64 cui_window_top_input_screen(u64 head) {
    if (!head || !d1_mem_valid(head, 16)) return 0;
    u64 first = 0, node = 0;
    memcpy(&first, (const void*)head, 8);
    if (!first || first == head) return 0;
    memcpy(&node, (const void*)(head + 8), 8);
    for (int i = 0; i < 64 && node && node != head; i++) {
        if (node <= CUI_SCREEN_NODE || !d1_mem_valid(node, 16)) break;
        u64 screen = node - CUI_SCREEN_NODE;
        if (!d1_mem_valid(screen + CUI_SCREEN_FLAGS, 4) ||
            !d1_mem_valid(screen + CUI_SCREEN_STATE, 1))
            break;
        u32 flags = 0;
        u8 state = 0;
        memcpy(&flags, (const void*)(screen + CUI_SCREEN_FLAGS), 4);
        memcpy(&state, (const void*)(screen + CUI_SCREEN_STATE), 1);
        if ((state & 0x02u) == 0 && (flags & 0x04u) != 0)
            return screen;
        if (node == first) break;
        u64 prev = 0;
        memcpy(&prev, (const void*)(node + 8), 8);
        if (prev == node) break;
        node = prev;
    }
    return 0;
}

// Mirror of 0x959974 -> 0x981810 -> 0x981870: Window 1 takes input priority over Window 0.
static u64 cui_top_input_screen(u64 mgr) {
    if (!mgr) return 0;
    u64 top = cui_window_top_input_screen(mgr + CUI_WIN1_LIST_OFF);
    if (top) return top;
    return cui_window_top_input_screen(mgr + CUI_WIN0_LIST_OFF);
}

static u64 cui_mgr_live(void) {
    if (!g_cui_ok) return 0;
    if (!d1_mem_valid(EB + VA_CUI_INIT, 1)) return 0;
    u8 inited = 0;
    memcpy(&inited, (const void*)(EB + VA_CUI_INIT), 1);
    return inited ? (EB + VA_CUI_MGR) : 0;
}

static int cui_screen_has_cursor(u64 screen) {
    if (!screen || !d1_mem_valid(screen + CUI_SCREEN_CURSOR, 8)) return 0;
    u64 cursor = 0;
    memcpy(&cursor, (const void*)(screen + CUI_SCREEN_CURSOR), 8);
    return cursor != 0;
}

static int cui_window_has_other_cursor(u64 head, u64 exclude) {
    if (!head || !d1_mem_valid(head, 16)) return 0;
    u64 first = 0, node = 0;
    memcpy(&first, (const void*)head, 8);
    if (!first || first == head) return 0;
    memcpy(&node, (const void*)(head + 8), 8);
    for (int i = 0; i < 64 && node && node != head; i++) {
        if (node <= CUI_SCREEN_NODE || !d1_mem_valid(node, 16)) break;
        u64 screen = node - CUI_SCREEN_NODE;
        if (screen != exclude && d1_mem_valid(screen + CUI_SCREEN_STATE, 1)) {
            u8 state = 0;
            memcpy(&state, (const void*)(screen + CUI_SCREEN_STATE), 1);
            if ((state & 0x02u) == 0 && cui_screen_has_cursor(screen))
                return 1;
        }
        if (node == first) break;
        u64 prev = 0;
        memcpy(&prev, (const void*)(node + 8), 8);
        if (prev == node) break;
        node = prev;
    }
    return 0;
}

// Exact mirror of 0x8de9d0 (0x982740 / 0x982770): Destiny 1's own live bitmask check for
// whether any active CUI screen currently blocks gameplay input. Excludes the in-game HUD.
static int cui_ui_blocks_gameplay(u64 mgr) {
    if (!mgr || !d1_mem_valid(mgr + CUI_WIN0_MASK_OFF, 0x48)) return 0;
    u64 m0 = 0, a0 = 0, m1 = 0, a1 = 0;
    memcpy(&m0, (const void*)(mgr + CUI_WIN0_MASK_OFF), 8);
    memcpy(&a0, (const void*)(mgr + CUI_WIN0_AUX_OFF), 8);
    memcpy(&m1, (const void*)(mgr + CUI_WIN1_MASK_OFF), 8);
    memcpy(&a1, (const void*)(mgr + CUI_WIN1_AUX_OFF), 8);
    u64 combined = (m0 | m1) | ((a0 | a1) & k_cui_aux_mask);
    return (combined & k_cui_blocking_mask) != 0;
}

static D1MouseUiMode cui_classify_ui(u64 mgr) {
    u64 top = cui_top_input_screen(mgr);
    if (!top) return D1_UI_MODE_NONE;
    if (cui_screen_has_cursor(top)) return D1_UI_MODE_CURSOR;
    // Use Destiny 1's own blocking bitmask (0x8de9d0) so the in-game HUD is never mistaken for
    // a modal dialog or splash prompt.
    if (!cui_ui_blocks_gameplay(mgr))
        return D1_UI_MODE_NONE;
    // Overlay modals (e.g. "ARE YOU SURE?", "Screen Bounds" opened from Settings) sit above a
    // cursor menu screen. Standalone full-screen blocking screens with no cursor menu below (such
    // as the title splash screen "PRESS TO PLAY") default to D1_UI_MODE_PROMPT so Mouse 1 / Enter
    // / Space advance cleanly, unless on_cui_update detects >= 2 distinct modal buttons.
    int cursor_below = cui_window_has_other_cursor(mgr + CUI_WIN1_LIST_OFF, top) ||
                       cui_window_has_other_cursor(mgr + CUI_WIN0_LIST_OFF, top);
    return cursor_below ? D1_UI_MODE_MODAL : D1_UI_MODE_PROMPT;
}

D1MouseUiMode d1_mouse_ui_mode(void) {
    if (g_cui_ok) {
        u64 t = __atomic_load_n(&g_cui_ms, __ATOMIC_RELAXED);
        if (t && now_ms() - t < 150)
            return (D1MouseUiMode)atomic_load_explicit(&g_cui_ui_mode, memory_order_relaxed);
    }
    u64 t = __atomic_load_n(&g_cursor_ms, __ATOMIC_RELAXED);
    return (g_installed && t && now_ms() - t < 100) ? D1_UI_MODE_CURSOR : D1_UI_MODE_NONE;
}

// Any blocking UI (cursor menu or modal dialog) currently owns input.
int d1_mouse_menu(void) {
    return d1_mouse_ui_mode() != D1_UI_MODE_NONE;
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

// Mirror of 0x994260 / 0x994290: read a CUI widget float property (1=x, 2=y, 3=w, 4=h).
static float cui_widget_prop(u64 w, int idx) {
    if (!w || idx < 0 || idx > 15 || !d1_mem_valid(w + CUI_WIDGET_PROPS, 16)) return 0.0f;
    u64 slots = 0;
    u32 mask = 0;
    u8 anim = 0;
    memcpy(&slots, (const void*)(w + CUI_WIDGET_PROPS), 8);
    memcpy(&mask, (const void*)(w + CUI_WIDGET_PROPS + 8), 4);
    memcpy(&anim, (const void*)(w + CUI_WIDGET_PROPS + 9), 1);
    if (!slots || !d1_mem_valid(slots + (u64)idx * 8, 8)) return 0.0f;
    float base = 0.0f, delta = 0.0f;
    if ((mask >> (idx + 8)) & 1u) {
        u64 ptr = 0;
        memcpy(&ptr, (const void*)(slots + (u64)idx * 8), 8);
        if (ptr && d1_mem_valid(ptr, 8)) {
            memcpy(&base, (const void*)ptr, 4);
            if (idx >= 1 && idx <= 4 && (anim & (1u << idx)))
                memcpy(&delta, (const void*)(ptr + 4), 4);
        }
    } else {
        memcpy(&base, (const void*)(slots + (u64)idx * 8), 4);
    }
    float v = base + delta;
    return isfinite(v) ? v : 0.0f;
}

static u32 glyph_cp_to_ps_button(u16 cp) {
    switch (cp) {
    case 0xE000: case 0xE024: return 0x4000u; // Cross (Confirm)
    case 0xE001: return 0x2000u;              // Circle (Cancel)
    case 0xE002: return 0x8000u;              // Square
    case 0xE003: return 0x1000u;              // Triangle
    default: return 0;
    }
}

typedef struct {
    ModalBtn btns[MAX_MODAL_BTNS];
    int n;
    float cw, ch;
    int visited;
} ModalScan;

static void cui_scan_text_widget(u64 w, float sx, float sy, ModalScan* sc) {
    if (!d1_mem_valid(w + CUI_TEXT_RICH, 0x20)) return;
    u64 rich = 0;
    memcpy(&rich, (const void*)(w + CUI_TEXT_RICH), 8);
    if (!rich || !d1_mem_valid(rich, 8)) return;

    u32 found_btn[4] = {0};
    u32 found_pos[4] = {0};
    int nfound = 0;
    u32 total_chars = 0;

    u64 run = 0;
    memcpy(&run, (const void*)rich, 8);
    for (int r = 0; r < 32 && run && run != rich; r++) {
        if (run <= 0x10 || !d1_mem_valid(run - 0x10, 0x18)) break;
        u64 chars_va = 0;
        u32 len = 0;
        memcpy(&chars_va, (const void*)(run - 0x10), 8);
        memcpy(&len, (const void*)(run - 0x8), 4);
        if (len > 256) len = 256;
        if (chars_va && len && d1_mem_valid(chars_va, (u64)len * 2)) {
            const u16* s = (const u16*)chars_va;
            for (u32 i = 0; i < len; i++) {
                u32 btn = glyph_cp_to_ps_button(s[i]);
                if (btn && nfound < 4) {
                    int dup = 0;
                    for (int k = 0; k < nfound; k++) if (found_btn[k] == btn) dup = 1;
                    if (!dup) {
                        found_btn[nfound] = btn;
                        found_pos[nfound] = total_chars + i;
                        nfound++;
                    }
                }
            }
        }
        total_chars += len;
        u64 next = 0;
        memcpy(&next, (const void*)run, 8);
        if (next == run) break;
        run = next;
    }
    if (!nfound) return;

    float bw = cui_widget_prop(w, 3);
    float bh = cui_widget_prop(w, 4);
    float rx0 = sx, ry0 = sy, rx1 = sx + bw, ry1 = sy + bh;

    u64 lay = 0;
    memcpy(&lay, (const void*)(w + CUI_TEXT_LAYOUT), 8);
    if (lay && d1_mem_valid(lay + 0x60, 16)) {
        float lx0 = 0, ly0 = 0, lx1 = 0, ly1 = 0;
        memcpy(&lx0, (const void*)(lay + 0x60), 4);
        memcpy(&ly0, (const void*)(lay + 0x64), 4);
        memcpy(&lx1, (const void*)(lay + 0x68), 4);
        memcpy(&ly1, (const void*)(lay + 0x6C), 4);
        if (isfinite(lx0) && isfinite(lx1) && lx1 > lx0 + 4.0f && (lx1 - lx0) <= sc->cw) {
            rx0 = sx + lx0;
            rx1 = sx + lx1;
        }
        if (isfinite(ly0) && isfinite(ly1) && ly1 > ly0 + 4.0f && (ly1 - ly0) <= sc->ch) {
            ry0 = sy + ly0;
            ry1 = sy + ly1;
        }
    }
    if (rx1 <= rx0 + 4.0f || ry1 <= ry0 + 4.0f) return;

    float span_w = rx1 - rx0;
    float pad_x = sc->cw * 0.0045f;
    float pad_y = sc->ch * 0.0022f;
    float split_gap = (nfound > 1) ? (sc->cw * 0.006f) : 0.0f;
    for (int k = 0; k < nfound && sc->n < MAX_MODAL_BTNS; k++) {
        float bx0 = rx0, bx1 = rx1;
        if (nfound > 1 && total_chars > 0) {
            float t0 = (float)found_pos[k] / (float)total_chars;
            float t1 = (k + 1 < nfound) ? ((float)found_pos[k + 1] / (float)total_chars) : 1.0f;
            bx0 = rx0 + span_w * t0;
            bx1 = rx0 + span_w * t1 - ((k + 1 < nfound) ? split_gap : 0.0f);
        }
        float nx0 = (bx0 - pad_x) / sc->cw;
        float ny0 = (ry0 - pad_y) / sc->ch;
        float nx1 = (bx1 + pad_x) / sc->cw;
        float ny1 = (ry1 + pad_y) / sc->ch;
        if (nx0 < 0.0f) nx0 = 0.0f;
        if (ny0 < 0.0f) ny0 = 0.0f;
        if (nx1 > 1.0f) nx1 = 1.0f;
        if (ny1 > 1.0f) ny1 = 1.0f;
        if (nx1 <= nx0 || ny1 <= ny0) continue;
        sc->btns[sc->n++] = (ModalBtn){nx0, ny0, nx1, ny1, found_btn[k]};
    }
}

static void cui_scan_widget_tree(u64 w, float ox, float oy, int depth, ModalScan* sc) {
    if (!w || depth > 16 || sc->visited >= 256 || sc->n >= MAX_MODAL_BTNS) return;
    sc->visited++;
    if (!d1_mem_valid(w, CUI_WIDGET_CHILDS + 8)) return;

    u64 vt = 0;
    memcpy(&vt, (const void*)w, 8);
    if (vt == EB + CUI_TEXT_VT)
        cui_scan_text_widget(w, ox, oy, sc);

    u64 head = w + CUI_WIDGET_CHILDS;
    u64 node = 0;
    memcpy(&node, (const void*)head, 8);
    for (int i = 0; i < 64 && node && node != head; i++) {
        if (node <= CUI_WIDGET_NODE || !d1_mem_valid(node, 8)) break;
        u64 child = node - CUI_WIDGET_NODE;
        if (d1_mem_valid(child + CUI_WIDGET_FLAGS, 1)) {
            u8 fl = 0;
            memcpy(&fl, (const void*)(child + CUI_WIDGET_FLAGS), 1);
            if (fl & 0x01u) {
                float cx = ox + cui_widget_prop(child, 1);
                float cy = oy + cui_widget_prop(child, 2);
                cui_scan_widget_tree(child, cx, cy, depth + 1, sc);
            }
        }
        u64 next = 0;
        memcpy(&next, (const void*)node, 8);
        if (next == node) break;
        node = next;
    }
}

static void cui_update_modal_buttons(u64 top, D1MouseUiMode mode, int allow_log) {
    if (mode != D1_UI_MODE_MODAL || !top) {
        pthread_mutex_lock(&g_modal_mu);
        g_modal_nbtns = 0;
        g_modal_cursor_valid = 0;
        g_modal_hover_idx = -1;
        g_modal_hover_since_ms = 0;
        pthread_mutex_unlock(&g_modal_mu);
        if (mode == D1_UI_MODE_NONE || mode == D1_UI_MODE_CURSOR)
            g_logged_modal_screen = 0;
        return;
    }
    float cw = cui_widget_prop(top, 3);
    float ch = cui_widget_prop(top, 4);
    // Build 56578 0x987888: when prop 3/4 are 0, CUI falls back to the 1920x1080 PS4 display canvas.
    if (!(cw >= 100.0f && cw <= 8192.0f)) cw = 1920.0f;
    if (!(ch >= 100.0f && ch <= 8192.0f)) ch = 1080.0f;
    float ox = cui_widget_prop(top, 1);
    float oy = cui_widget_prop(top, 2);

    ModalScan sc;
    memset(&sc, 0, sizeof sc);
    sc.cw = cw;
    sc.ch = ch;
    cui_scan_widget_tree(top, ox, oy, 0, &sc);

    pthread_mutex_lock(&g_modal_mu);
    g_modal_nbtns = sc.n;
    if (sc.n > 0) memcpy(g_modal_btns, sc.btns, (size_t)sc.n * sizeof *sc.btns);
    pthread_mutex_unlock(&g_modal_mu);

    if (allow_log && g_logged_modal_screen != top) {
        g_logged_modal_screen = top;
        char desc[256] = "";
        int pos = 0;
        for (int i = 0; i < sc.n && pos < (int)sizeof desc - 48; i++) {
            pos += snprintf(desc + pos, sizeof desc - (size_t)pos, "%s0x%x(%.2f,%.2f..%.2f,%.2f)",
                            i ? ", " : "", sc.btns[i].button,
                            sc.btns[i].x0, sc.btns[i].y0, sc.btns[i].x1, sc.btns[i].y1);
        }
        d1_log("[mouse] modal popup (%.0fx%.0f, raw %.0fx%.0f, visited %d): %d clickable button(s)%s%s",
               cw, ch, cui_widget_prop(top, 3), cui_widget_prop(top, 4),
               sc.visited, sc.n, sc.n ? ": " : "", desc);
    }
}

void d1_mouse_cursor_norm(float* nx, float* ny) {
    pthread_mutex_lock(&g_modal_mu);
    if (nx) *nx = g_last_cursor_nx;
    if (ny) *ny = g_last_cursor_ny;
    pthread_mutex_unlock(&g_modal_mu);
}

void d1_mouse_sync_cursor_norm(float nx, float ny) {
    if (!isfinite(nx) || !isfinite(ny)) return;
    if (nx < 0.0f) nx = 0.0f; else if (nx > 1.0f) nx = 1.0f;
    if (ny < 0.0f) ny = 0.0f; else if (ny > 1.0f) ny = 1.0f;
    pthread_mutex_lock(&g_modal_mu);
    g_sync_cursor_nx = nx;
    g_sync_cursor_ny = ny;
    g_sync_cursor_pending = 1;
    g_last_cursor_nx = nx;
    g_last_cursor_ny = ny;
    pthread_mutex_unlock(&g_modal_mu);
}

void d1_mouse_modal_set_cursor(float nx, float ny) {
    if (!isfinite(nx) || !isfinite(ny)) return;
    if (nx < 0.0f) nx = 0.0f; else if (nx > 1.0f) nx = 1.0f;
    if (ny < 0.0f) ny = 0.0f; else if (ny > 1.0f) ny = 1.0f;
    pthread_mutex_lock(&g_modal_mu);
    g_modal_nx = nx;
    g_modal_ny = ny;
    g_modal_cursor_valid = 1;
    pthread_mutex_unlock(&g_modal_mu);
}

static int modal_find_hover_locked(void) {
    if (!g_modal_cursor_valid) return -1;
    for (int i = 0; i < g_modal_nbtns; i++) {
        const ModalBtn* b = &g_modal_btns[i];
        if (g_modal_nx >= b->x0 && g_modal_nx <= b->x1 &&
            g_modal_ny >= b->y0 && g_modal_ny <= b->y1)
            return i;
    }
    return -1;
}

u32 d1_mouse_modal_hit_button(void) {
    if (d1_mouse_ui_mode() != D1_UI_MODE_MODAL) return 0;
    pthread_mutex_lock(&g_modal_mu);
    int idx = modal_find_hover_locked();
    u32 btn = (idx >= 0) ? g_modal_btns[idx].button : 0;
    pthread_mutex_unlock(&g_modal_mu);
    return btn;
}

int d1_mouse_modal_hover_rect(float* x0, float* y0, float* x1, float* y1, float* fade_out, u64* key_out) {
    if (d1_mouse_ui_mode() != D1_UI_MODE_MODAL ||
        d1_input_active_device() == D1_INPUT_DEV_GAMEPAD) {
        if (fade_out) *fade_out = 0.0f;
        if (key_out) *key_out = 0;
        return 0;
    }
    u64 now = now_ms();
    pthread_mutex_lock(&g_modal_mu);
    int idx = modal_find_hover_locked();
    if (idx < 0) {
        g_modal_hover_idx = -1;
        g_modal_hover_since_ms = 0;
        pthread_mutex_unlock(&g_modal_mu);
        if (fade_out) *fade_out = 0.0f;
        if (key_out) *key_out = 0;
        return 0;
    }
    if (idx != g_modal_hover_idx || !g_modal_hover_since_ms) {
        g_modal_hover_idx = idx;
        g_modal_hover_since_ms = now;
    }
    u64 elapsed = (now >= g_modal_hover_since_ms) ? (now - g_modal_hover_since_ms) : 0;
    ModalBtn b = g_modal_btns[idx];
    pthread_mutex_unlock(&g_modal_mu);

    // Destiny-2-style hover selection box fade-in (~800 ms, alpha 0 -> 255).
    float fade = (elapsed >= 800) ? 1.0f : ((float)elapsed / 800.0f);
    u64 fstep = (u64)lrintf(fade * 63.0f);
    if (x0) *x0 = b.x0;
    if (y0) *y0 = b.y0;
    if (x1) *x1 = b.x1;
    if (y1) *y1 = b.y1;
    if (fade_out) *fade_out = fade;
    if (key_out) {
        u64 k = ((u64)(u16)lrintf(b.x0 * 1000.0f) << 44) |
                ((u64)(u16)lrintf(b.y0 * 1000.0f) << 30) |
                ((u64)(u16)lrintf(b.x1 * 1000.0f) << 16) |
                ((u64)(u16)lrintf(b.y1 * 1000.0f) << 7) |
                (fstep << 1) | 1ull;
        *key_out = k;
    }
    return 1;
}

// Build 56578 dual-device text layout, style, and glyph-lookup hooks:
//   0x8DB9F4 (rendered per-run style builder) & 0x8DC3D4 (text measure pass):
//     When pc_glyphs_live() is true, neutralize PlayStation dark-grey button color tags on
//     controller glyph runs (U+E000..U+E021) by restoring the widget's white base text color.
//     Zero writes to UTF-16 s_rich_text buffers.
//   0x8D68D0 (the sole glyph lookup function, called from 0x8DB30D render and 0x8DC44F measure):
//     When pc_glyphs_live() is true, non-destructively remap PS4 codepoints (U+E000..U+E026,
//     plus Super "[L1]+[R1]") to the pre-baked PC keycap atlas (U+E200..U+E259) appended in
//     destiny_symbols_pc.ttf. When Gamepad is active or on the Settings -> Button Layout screen,
//     leaves U+E000..U+E026 and PS4 colors 100% untouched for instant live device switching.

static int run_read_u16(u64 run, const u16** chars_out, u32* len_out) {
    if (!run || run <= 0x10 || !ptr_readable(run - 0x10, 12)) return 0;
    u64 cv = 0;
    u32 ln = 0;
    memcpy(&cv, (const void*)(run - 0x10), 8);
    memcpy(&ln, (const void*)(run - 0x8), 4);
    if (!cv || ln == 0 || ln > 256 || !ptr_readable(cv, (u64)ln * 2)) return 0;
    *chars_out = (const u16*)cv;
    *len_out = ln;
    return 1;
}

static int run_is_controller_glyph_only(u64 run) {
    const u16* s = NULL;
    u32 len = 0;
    if (!run_read_u16(run, &s, &len) || len > 8) return 0;
    int has_ctrl = 0;
    for (u32 i = 0; i < len; i++) {
        u16 cp = s[i];
        if (cp >= 0xE000u && cp <= 0xE026u) has_ctrl = 1;
        else if (cp != 0x0020u && cp != 0x00A0u) return 0;
    }
    return has_ctrl;
}

// Surrounding UTF-16 context around a glyph codepoint (collected read-only across BOTH the current
// run around `cur_ptr` and adjacent runs in `list_head`, or plain MODE 1 [cur_ptr..end_ptr]).
typedef struct {
    char before[64]; // lowercase ASCII before glyph (in reading order)
    char after[64];  // lowercase ASCII after glyph (in reading order)
    int has_alnum_before;
    int has_alnum_after;
    u16 prev_sig;    // nearest significant non-space/non-halo UTF-16 codepoint before glyph
    u16 prev2_sig;   // second nearest significant UTF-16 codepoint before glyph
    u16 next_sig;    // nearest significant non-space/non-halo UTF-16 codepoint after glyph
    u16 next2_sig;   // second nearest significant UTF-16 codepoint after glyph
} GlyphCtx;

static int is_ignorable_space(u16 cp) {
    return cp <= 0x0020u || cp == 0x00A0u || (cp >= 0xE020u && cp <= 0xE026u) ||
           (cp >= 0x2000u && cp <= 0x200Fu) || cp == 0xFEFFu;
}

static int is_ascii_alnum(u16 cp) {
    return (cp >= '0' && cp <= '9') || (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z');
}

static char to_lower_ascii(u16 cp) {
    if (cp >= 'A' && cp <= 'Z') return (char)(cp - 'A' + 'a');
    if (cp >= 0x20u && cp < 0x7Fu) return (char)cp;
    return ' ';
}

static void ctx_push_before_cp(GlyphCtx* ctx, char rev_buf[64], int* rev_n, u16 cp) {
    if (!is_ignorable_space(cp)) {
        if (!ctx->prev_sig) ctx->prev_sig = cp;
        else if (!ctx->prev2_sig) ctx->prev2_sig = cp;
    }
    if (is_ascii_alnum(cp)) ctx->has_alnum_before = 1;
    if (cp < 0x80u && *rev_n < 63) {
        char c = to_lower_ascii(cp);
        if (c != ' ' || (*rev_n > 0 && rev_buf[*rev_n - 1] != ' '))
            rev_buf[(*rev_n)++] = c;
    }
}

static void ctx_push_after_cp(GlyphCtx* ctx, int* an, u16 cp) {
    if (!is_ignorable_space(cp)) {
        if (!ctx->next_sig) ctx->next_sig = cp;
        else if (!ctx->next2_sig) ctx->next2_sig = cp;
    }
    if (is_ascii_alnum(cp)) ctx->has_alnum_after = 1;
    if (cp < 0x80u && *an < 63) {
        char c = to_lower_ascii(cp);
        if (c != ' ' || (*an > 0 && ctx->after[*an - 1] != ' '))
            ctx->after[(*an)++] = c;
    }
}

static void collect_glyph_ctx(GlyphCtx* ctx, u64 run, u64 list_head, u64 cur_ptr, u64 end_ptr) {
    memset(ctx, 0, sizeof *ctx);
    char rev_before[64];
    int rev_n = 0, an = 0;

    if (run && list_head) {
        const u16* s = NULL;
        u32 ln = 0;
        if (run_read_u16(run, &s, &ln)) {
            u64 s_va = (u64)(uintptr_t)s;
            u32 idx = ln;
            if (cur_ptr >= s_va && cur_ptr < s_va + (u64)ln * 2u && ((cur_ptr - s_va) & 1u) == 0)
                idx = (u32)((cur_ptr - s_va) / 2u);
            if (idx < ln) {
                for (u32 i = idx; i > 0; i--)
                    ctx_push_before_cp(ctx, rev_before, &rev_n, s[i - 1]);
                for (u32 i = idx + 1; i < ln; i++)
                    ctx_push_after_cp(ctx, &an, s[i]);
            }
        }
        // Walk forward from list_head to collect up to 8 runs preceding `run`.
        // Build 56578 s_rich_text run lists link forward via *(u64*)node; +8 is NOT a prev link.
        if (ptr_readable(list_head, 8)) {
            u64 prev_runs[8];
            int pn = 0;
            u64 cur = 0;
            memcpy(&cur, (const void*)list_head, 8);
            for (int step = 0; step < 64 && cur && cur != list_head && cur != run && ptr_readable(cur, 8); step++) {
                prev_runs[pn & 7] = cur;
                pn++;
                u64 nxt = 0;
                memcpy(&nxt, (const void*)cur, 8);
                if (nxt == cur) break;
                cur = nxt;
            }
            if (cur == run) {
                int take = pn < 8 ? pn : 8;
                for (int k = 0; k < take; k++) {
                    u64 pr = prev_runs[(pn - 1 - k) & 7];
                    if (run_read_u16(pr, &s, &ln)) {
                        for (u32 i = ln; i > 0; i--)
                            ctx_push_before_cp(ctx, rev_before, &rev_n, s[i - 1]);
                    }
                }
            }
        }
        // Walk next runs forward
        u64 cur = run;
        for (int step = 0; step < 8 && ptr_readable(cur, 8); step++) {
            u64 next = 0;
            memcpy(&next, (const void*)cur, 8);
            if (!next || next == list_head || next == cur) break;
            if (run_read_u16(next, &s, &ln)) {
                for (u32 i = 0; i < ln; i++)
                    ctx_push_after_cp(ctx, &an, s[i]);
            }
            cur = next;
        }
    } else if (cur_ptr && end_ptr > cur_ptr && (end_ptr - cur_ptr) <= 512) {
        // MODE 1 plain UTF-16 string [cur_ptr .. end_ptr]: feed preceding chars recorded in TLS
        // during the sequential walk (never reading before cur_ptr) plus forward chars in [cur_ptr..end_ptr].
        if (tl_m1_end == end_ptr && tl_m1_last_ptr + 2u == cur_ptr && tl_m1_n > 0) {
            int take = tl_m1_n < 32 ? tl_m1_n : 32;
            for (int k = 0; k < take; k++) {
                u16 bcp = tl_m1_buf[(tl_m1_n - 1 - k) & 31];
                ctx_push_before_cp(ctx, rev_before, &rev_n, bcp);
            }
        }
        u32 rem = (u32)((end_ptr - cur_ptr) / 2u);
        if (rem > 1 && ptr_readable(cur_ptr, (u64)rem * 2u)) {
            const u16* s = (const u16*)cur_ptr;
            for (u32 i = 1; i < rem; i++)
                ctx_push_after_cp(ctx, &an, s[i]);
        }
    }

    // Reverse rev_before into ctx->before and trim leading/trailing spaces
    int bn = 0;
    for (int i = rev_n - 1; i >= 0 && bn < 63; i--) ctx->before[bn++] = rev_before[i];
    ctx->before[bn] = 0;
    ctx->after[an] = 0;
}

static int str_starts_with_trimmed(const char* s, const char* pref) {
    while (*s == ' ') s++;
    return strncmp(s, pref, strlen(pref)) == 0;
}

static int ctx_is_modal_verb(const GlyphCtx* c) {
    return str_starts_with_trimmed(c->after, "confirm") ||
           str_starts_with_trimmed(c->after, "to confirm") ||
           str_starts_with_trimmed(c->after, "set screen") ||
           str_starts_with_trimmed(c->after, "to set screen") ||
           str_starts_with_trimmed(c->after, "to play") ||
           str_starts_with_trimmed(c->after, "play") ||
           str_starts_with_trimmed(c->after, "accept") ||
           str_starts_with_trimmed(c->after, "to accept") ||
           str_starts_with_trimmed(c->after, "continue") ||
           str_starts_with_trimmed(c->after, "to continue") ||
           str_starts_with_trimmed(c->after, "apply") ||
           str_starts_with_trimmed(c->after, "reset") ||
           str_starts_with_trimmed(c->after, "ok");
}

static int ctx_is_damage_or_compare_text(const GlyphCtx* c) {
    return strstr(c->after, "damage") || strstr(c->before, "damage") ||
           strstr(c->after, "compare") || strstr(c->before, "compare");
}

static int ctx_is_tab_bar(const GlyphCtx* c) {
    if (strstr(c->after, "roster") || strstr(c->after, "progress") ||
        strstr(c->after, "character") || strstr(c->after, "inventory") ||
        strstr(c->after, "settings") || strstr(c->before, "settings") ||
        strstr(c->before, "inventory") || strstr(c->before, "roster"))
        return 1;
    // Standalone L1/R1 widgets are only menu tabs on a top-level tabbed screen (never on Subclass/Inspect).
    if (!c->has_alnum_before && !c->has_alnum_after)
        return atomic_load_explicit(&g_on_tabbed_menu, memory_order_relaxed) != 0;
    return 0;
}

static int ctx_is_crouch_text(const GlyphCtx* c) {
    return strstr(c->before, "crouch") || strstr(c->after, "crouch") ||
           strstr(c->before, "slide") || strstr(c->after, "slide") ||
           strstr(c->before, "evade") || strstr(c->after, "evade") ||
           strstr(c->before, "dodge") || strstr(c->after, "dodge") ||
           strstr(c->before, "shadestep") || strstr(c->after, "shadestep");
}

static int ctx_is_jump_text(const GlyphCtx* c) {
    return c->has_alnum_before ||
           strstr(c->after, "airborne") || strstr(c->after, "midair") ||
           strstr(c->after, "jump") || strstr(c->after, "again");
}

static int ctx_is_weapon_text(const GlyphCtx* c) {
    return strstr(c->before, "weapon") || strstr(c->after, "weapon") ||
           strstr(c->before, "heavy") || strstr(c->after, "heavy") ||
           strstr(c->before, "switch") || strstr(c->after, "switch");
}

static int ctx_is_reload_text(const GlyphCtx* c) {
    return strstr(c->before, "reload") || strstr(c->after, "reload");
}

static int ctx_is_orbit_text(const GlyphCtx* c) {
    return strstr(c->before, "orbit") || strstr(c->after, "orbit");
}

static int is_plus_cp(u16 cp) { return cp == '+' || cp == 0xFF0Bu; }

// Non-destructive PS4 (U+E000..U+E026) -> pre-baked PC keycap atlas (U+E200..U+E259) mapping.
// Resolves each action's live keybind dynamically from g_set.keys so cvars.xml / F10 edits
// reflect immediately on screen without reloading fonts.
static u16 map_pc_glyph(u16 cp, u64 run, u64 list_head, u64 cur_ptr, u64 end_ptr) {
    GlyphCtx ctx;
    collect_glyph_ctx(&ctx, run, list_head, cur_ptr, end_ptr);

    if (cp == ' ' || cp == 0x00A0u) {
        int same_slice = (end_ptr == tl_super_end_ptr);
        if ((ctx.prev_sig == 0xE008u && is_plus_cp(ctx.next_sig) && ctx.next2_sig == 0xE009u) ||
            (is_plus_cp(ctx.prev_sig) && ctx.prev2_sig == 0xE008u && ctx.next_sig == 0xE009u) ||
            (same_slice && tl_super_l1_ptr && cur_ptr > tl_super_l1_ptr && cur_ptr - tl_super_l1_ptr <= 4 && is_plus_cp(ctx.next_sig)) ||
            (same_slice && tl_super_plus_ptr && cur_ptr > tl_super_plus_ptr && cur_ptr - tl_super_plus_ptr <= 4 && ctx.next_sig == 0xE009u))
            return D1_PC_CP_EMPTY;
        return cp;
    }
    if (is_plus_cp(cp)) {
        int same_slice = (end_ptr == tl_super_end_ptr);
        int after_l1 = (ctx.prev_sig == 0xE008u) ||
                       (same_slice && tl_super_l1_ptr && cur_ptr > tl_super_l1_ptr && cur_ptr - tl_super_l1_ptr <= 8);
        if (after_l1 && ctx.next_sig == 0xE009u) {
            tl_super_plus_ptr = cur_ptr;
            tl_super_end_ptr = end_ptr;
            return D1_PC_CP_EMPTY; // collapse "+" in "[L1]+[R1]" Super prompt
        }
        return cp;
    }
    if (cp < 0xE000u || cp > 0xE026u) return cp;

    D1MouseUiMode mode = d1_mouse_ui_mode();

    if (cp == 0xE008u) {
        if (is_plus_cp(ctx.next_sig) && ctx.next2_sig == 0xE009u) {
            tl_super_l1_ptr = cur_ptr;
            tl_super_plus_ptr = 0;
            tl_super_end_ptr = end_ptr;
            return d1_glyphs_cp_for_action(D1_KEY_SUPER, 0, D1_PC_CP_A + ('Q' - 'A'));
        }
        if (ctx_is_tab_bar(&ctx))
            return d1_glyphs_cp_for_action(D1_KEY_LEFT, 0, D1_PC_CP_A);
        return d1_glyphs_cp_for_action(D1_KEY_GRENADE, 0, D1_PC_CP_A + ('F' - 'A'));
    }
    if (cp == 0xE009u) {
        int same_slice = (end_ptr == tl_super_end_ptr);
        int after_super = (is_plus_cp(ctx.prev_sig) && ctx.prev2_sig == 0xE008u) ||
                          (same_slice && tl_super_plus_ptr && cur_ptr > tl_super_plus_ptr && cur_ptr - tl_super_plus_ptr <= 8) ||
                          (same_slice && tl_super_l1_ptr && cur_ptr > tl_super_l1_ptr && cur_ptr - tl_super_l1_ptr <= 12);
        if (after_super) {
            tl_super_l1_ptr = 0;
            tl_super_plus_ptr = 0;
            tl_super_end_ptr = 0;
            return D1_PC_CP_EMPTY; // second half of Super -> empty
        }
        if (ctx_is_tab_bar(&ctx))
            return d1_glyphs_cp_for_action(D1_KEY_RIGHT, 0, D1_PC_CP_A + ('D' - 'A'));
        return d1_glyphs_cp_for_action(D1_KEY_MELEE, 0, D1_PC_CP_A + ('V' - 'A'));
    }
    if (cp == 0xE000u) {
        if (ctx_is_modal_verb(&ctx)) return D1_PC_CP_ENTER; // Confirm / Set Screen / Play -> [Enter]
        if (mode == D1_UI_MODE_NONE)
            return d1_glyphs_cp_for_action(D1_KEY_JUMP, 0, D1_PC_CP_SPACE);
        if (mode == D1_UI_MODE_CURSOR) {
            if (ctx_is_jump_text(&ctx))
                return d1_glyphs_cp_for_action(D1_KEY_JUMP, 0, D1_PC_CP_SPACE);
            return D1_PC_CP_LMB; // Cursor menu Select / Track / Equip / Set Brightness -> [LMB]
        }
        return D1_PC_CP_ENTER; // Modal / Splash -> [Enter]
    }
    if (cp == 0xE001u) {
        if (ctx_is_crouch_text(&ctx))
            return d1_glyphs_cp_for_action(D1_KEY_CROUCH, 0, D1_PC_CP_CTRL);
        return D1_PC_CP_ESC; // Cancel countdown / Cancel / Back / Dismiss -> [Esc]
    }
    if (cp == 0xE002u) {
        if (ctx_is_reload_text(&ctx))
            return d1_glyphs_cp_for_action(D1_KEY_RELOAD, 0, D1_PC_CP_A + ('R' - 'A'));
        if (mode == D1_UI_MODE_CURSOR &&
            !strstr(ctx.after, "interact") && !strstr(ctx.before, "interact") &&
            !strstr(ctx.after, "summon") && !strstr(ctx.before, "summon"))
            return d1_glyphs_cp_for_action(D1_KEY_RELOAD, 0, D1_PC_CP_A + ('R' - 'A'));
        return d1_glyphs_cp_for_action(D1_KEY_INTERACT, 0, D1_PC_CP_A + ('E' - 'A'));
    }
    if (cp == 0xE003u) {
        if (ctx_is_orbit_text(&ctx))
            return d1_glyphs_cp_for_action(D1_KEY_ORBIT, 0, D1_PC_CP_A + ('O' - 'A'));
        if (mode == D1_UI_MODE_NONE || ctx_is_weapon_text(&ctx))
            return d1_glyphs_cp_for_action(D1_KEY_SWITCH, 0, D1_PC_CP_0 + 1);
        return D1_PC_CP_RMB; // Menu Details / Inspect / Invite -> [RMB]
    }
    if (cp == 0xE007u) {
        if (mode == D1_UI_MODE_CURSOR || ctx_is_damage_or_compare_text(&ctx))
            return d1_glyphs_cp_for_action(D1_KEY_INTERACT, 0, D1_PC_CP_A + ('E' - 'A'));
        return d1_glyphs_cp_for_action(D1_KEY_AIM, 0, D1_PC_CP_RMB);
    }

    switch (cp) {
    case 0xE004u: case 0xE005u: return d1_glyphs_cp_for_action(D1_KEY_GHOST, 0, D1_PC_CP_TAB);
    case 0xE006u: return d1_glyphs_cp_for_action(D1_KEY_FIRE, 0, D1_PC_CP_LMB);
    case 0xE010u: return D1_PC_CP_MOUSE;
    case 0xE011u: return d1_glyphs_cp_for_action(D1_KEY_R3, 0, D1_PC_CP_MMB);
    case 0xE012u: return D1_PC_CP_WASD;
    case 0xE013u: return d1_glyphs_cp_for_action(D1_KEY_SPRINT, 0, D1_PC_CP_SHIFT);
    case 0xE014u: return d1_glyphs_cp_for_action(D1_KEY_EMOTE_UP, 0, D1_PC_CP_UP);
    case 0xE015u: return d1_glyphs_cp_for_action(D1_KEY_EMOTE_RT, 0, D1_PC_CP_RIGHT);
    case 0xE016u: return d1_glyphs_cp_for_action(D1_KEY_EMOTE_DN, 0, D1_PC_CP_DOWN);
    case 0xE017u: return d1_glyphs_cp_for_action(D1_KEY_EMOTE_LT, 0, D1_PC_CP_LEFT);
    case 0xE018u: case 0xE019u: return d1_glyphs_cp_for_action(D1_KEY_MENU, 58, D1_PC_CP_F1);
    case 0xE020u: case 0xE021u: case 0xE022u: case 0xE023u:
    case 0xE024u: case 0xE025u: case 0xE026u:
        return D1_PC_CP_EMPTY; // PS4 solid button backdrops -> zero-width empty
    default: return cp;
    }
}

// 0x8D68D0: sole glyph lookup function (called from 0x8DB30D render and 0x8DC44F measure).
// Non-destructively maps ecx (UTF-16 codepoint) from PS4 U+E000..U+E026 to PC U+E200..U+E259.
__attribute__((weak)) void d1_prompts_note_glyph(u32 cp);

static void on_glyph_lookup(u64* r, float* x) {
    (void)x;
    u32 cp = (u32)(r[14] & 0xFFFFu); // rcx
    if (cp >= 0xE000u && cp < 0xE100u && d1_prompts_note_glyph)
        d1_prompts_note_glyph(cp);
    u64 ret_va = 0;
    memcpy(&ret_va, (const u8*)r + 256, 8); // original [rsp] above red-zone + saved regs
    u64 run = 0, list_head = 0, cur_ptr = 0, end_ptr = 0;
    int is_mode1 = 0;
    if (ret_va == EB + 0x8DB312ull) {
        u64 r14 = r[2];
        u64 iter = (r14 + 0xFull) & ~7ull;
        if (ptr_readable(r14, 4) && ptr_readable(iter, 24)) {
            u32 iter_mode = 0;
            memcpy(&iter_mode, (const void*)r14, 4);
            if (iter_mode == 0) {
                memcpy(&run, (const void*)iter, 8);
                memcpy(&list_head, (const void*)(iter + 8), 8);
                memcpy(&cur_ptr, (const void*)(iter + 16), 8);
            } else if (iter_mode == 1) {
                is_mode1 = 1;
                memcpy(&cur_ptr, (const void*)iter, 8);
                memcpy(&end_ptr, (const void*)(iter + 8), 8);
            }
        }
    } else if (ret_va == EB + 0x8DC454ull) {
        run = tl_meas_run;
        list_head = tl_meas_head;
        cur_ptr = r[4]; // r12 = current UTF-16 char ptr in 0x8DC410 loop
    }

    int super_space = (cp == ' ' || cp == 0x00A0u) && (tl_super_l1_ptr || tl_super_plus_ptr);
    if (((cp >= 0xE000u && cp <= 0xE026u) || is_plus_cp((u16)cp) || super_space) && pc_glyphs_live()) {
        u16 mapped = map_pc_glyph((u16)cp, run, list_head, cur_ptr, end_ptr);
        if (mapped != (u16)cp)
            r[14] = (r[14] & ~0xFFFFFFFFull) | (u64)mapped;
    }

    // Track MODE 1 sequential UTF-16 walk in TLS so glyphs at the end of plain strings
    // (e.g. "Binds to [X]") see preceding text without ever reading memory before cur_ptr.
    if (is_mode1 && cur_ptr && end_ptr > cur_ptr) {
        if (tl_m1_end != end_ptr || cur_ptr != tl_m1_last_ptr + 2u) tl_m1_n = 0;
        tl_m1_end = end_ptr;
        tl_m1_last_ptr = cur_ptr;
        tl_m1_buf[tl_m1_n & 31] = (u16)cp;
        tl_m1_n++;
    }
}

// 0x8DB9F4: right after call 0x8DA3B0 in the rendered per-run s_text_style[] builder.
// r12 (r[4]) = output s_text_style for this run, r14 (r[2]) = widget base style, rbx (r[12]) = run node.
static void on_text_quad_style(u64* r, float* x) {
    (void)x;
    if (!pc_glyphs_live()) return;
    u64 r14 = r[2], r12 = r[4], rbx = r[12];
    if (!r12 || !r14 || !rbx) return;
    if (!run_is_controller_glyph_only(rbx)) return;
    if (!ptr_readable(r14 + 0x18, 20) || !ptr_readable(r12 + 0x18, 20)) return;
    memcpy((void*)(r12 + 0x18), (const void*)(r14 + 0x18), 20);
}

// 0x8DC3D4: right after call 0x8DA3B0 in the text measurement pass (0x8DC2A0).
static void on_text_run_style(u64* r, float* x) {
    (void)x;
    u64 rbp = r[11], rbx = r[12];
    u64 list_head = 0;
    if (rbp && ptr_readable(rbp - 0xB8, 8))
        memcpy(&list_head, (const void*)(rbp - 0xB8), 8);
    tl_meas_run = rbx;
    tl_meas_head = list_head;
    if (!pc_glyphs_live() || !rbp || !rbx) return;
    if (!run_is_controller_glyph_only(rbx)) return;
    if (!ptr_readable(rbp - 0xB0, 8) || !ptr_readable(rbp - 0x80, 20)) return;
    u64 base = 0;
    memcpy(&base, (const void*)(rbp - 0xB0), 8);
    if (!base || !ptr_readable(base + 0x18, 20)) return;
    memcpy((void*)(rbp - 0x80), (const void*)(base + 0x18), 20);
}

// ---- Separate native KBM gameplay input pipeline (immune to PS4 Controller Button Layouts) ----

// 0x927060: right before c_input_abstraction's controller button loop runs for player r15d.
// Saves player 0's action[0..16] latch bytes (+0x04) before the controller loop clears them while
// PadState is idle, so KBM holds preserve the engine's inhibit-until-release semantics identically.
static void on_kbm_save_latch(u64* r, float* x) {
    (void)x;
    if ((u32)r[1] != 0) return; // player 0 only (r15d == 0)
    u64 base = EB + VA_PLAYER0_INPUT;
    if (!d1_mem_valid(base, (u64)D1_ACT_COUNT * 0x14u)) return;
    for (int i = 0; i < D1_ACT_COUNT; i++)
        g_kbm_saved_flags[i] = *(const u8*)(base + (u64)i * 0x14u + 4u);
    g_kbm_flags_valid = 1;
}

// 0x928504: epilogue of c_input_abstraction_game_system::update (once per sim tick).
// When KBM is the active device in gameplay, writes D1KbmGameplayState directly into player 0's
// canonical action[0..16] slots and movement axes, completely bypassing PadState and controller
// presets. When Gamepad is active or UI owns input, leaves player 0's pad state untouched.
static void on_kbm_gameplay_update(u64* r, float* x) {
    (void)r; (void)x;
    int flags_valid = g_kbm_flags_valid;
    g_kbm_flags_valid = 0;

    D1KbmGameplayState kbm;
    d1_kbm_get(&kbm);

    if (d1_input_active_device() != D1_INPUT_DEV_KBM || d1_mouse_ui_mode() != D1_UI_MODE_NONE) {
        g_kbm_tap_flush_seen = kbm.tap_flush_seq;
        memcpy(g_kbm_tap_seen, kbm.tap_seq, sizeof g_kbm_tap_seen);
        memset(g_kbm_tap_pending, 0, sizeof g_kbm_tap_pending);
        memset(g_kbm_frames, 0, sizeof g_kbm_frames);
        memset(g_kbm_msec, 0, sizeof g_kbm_msec);
        g_kbm_last_ms = 0;
        return;
    }

    u64 base = EB + VA_PLAYER0_INPUT;
    if (!d1_mem_valid(base, 0x2E0)) return;

    if (kbm.tap_flush_seq != g_kbm_tap_flush_seen) {
        g_kbm_tap_flush_seen = kbm.tap_flush_seq;
        memcpy(g_kbm_tap_seen, kbm.tap_seq, sizeof g_kbm_tap_seen);
        memset(g_kbm_tap_pending, 0, sizeof g_kbm_tap_pending);
    }

    u64 now = now_ms();
    u32 dt_ms = 33;
    if (g_kbm_last_ms && now >= g_kbm_last_ms) {
        u64 d = now - g_kbm_last_ms;
        if (d > 200) dt_ms = 33;
        else dt_ms = (u32)(d < 1 ? 1 : (d > 100 ? 100 : d));
    }
    g_kbm_last_ms = now;

    for (int i = 0; i < D1_ACT_COUNT; i++) {
        u8* slot = (u8*)(base + (u64)i * 0x14u);
        u8 prev_f = g_kbm_frames[i];
        int held = (kbm.actions >> i) & 1u;
        u32 delta = kbm.tap_seq[i] - g_kbm_tap_seen[i];
        g_kbm_tap_seen[i] = kbm.tap_seq[i];
        if (held) {
            g_kbm_tap_pending[i] = 0;
        } else if (delta > 0) {
            u32 p = (u32)g_kbm_tap_pending[i] + delta;
            g_kbm_tap_pending[i] = (u8)(p > 3u ? 3u : p);
        }

        // Discrete wheel notches fire guaranteed 1-tick rising edges (prev_f == 0 -> frames = 1)
        // separated by 1-tick releases (prev_f > 0 -> frames = 0), so rapid multi-notch scrolling
        // never merges into a single hold or drops between 30 Hz simulation ticks.
        int down = held;
        if (!down && g_kbm_tap_pending[i] > 0) {
            if (prev_f == 0) {
                down = 1;
                g_kbm_tap_pending[i]--;
            }
        }
        if (down) {
            if (g_kbm_frames[i] < 255) g_kbm_frames[i]++;
            u32 ms = (u32)g_kbm_msec[i] + dt_ms;
            g_kbm_msec[i] = (ms > 65535u) ? 65535u : (u16)ms;
        } else {
            g_kbm_frames[i] = 0;
            g_kbm_msec[i] = 0;
        }
        memcpy(slot + 0, &g_kbm_msec[i], 2);
        slot[2] = g_kbm_frames[i];
        slot[3] = prev_f;
        if (flags_valid) {
            u8 fl = g_kbm_saved_flags[i];
            if (!down) fl &= (u8)~1u;
            slot[4] = fl;
        } else if (!down) {
            slot[4] &= (u8)~1u;
        }
        float an = down ? 1.0f : 0.0f;
        memcpy(slot + 8, &an, 4);
    }

    memcpy((void*)(base + 0x2C0), &kbm.move_fb, 4);
    memcpy((void*)(base + 0x2C4), &kbm.move_lr, 4);
    if (kbm.look_kx != 0.0f) {
        float yaw = 0.0f;
        memcpy(&yaw, (const void*)(base + 0x2CC), 4);
        yaw += kbm.look_kx;
        memcpy((void*)(base + 0x2CC), &yaw, 4);
    }
    if (kbm.look_ky != 0.0f) {
        float pitch = 0.0f;
        memcpy(&pitch, (const void*)(base + 0x2D4), 4);
        pitch += kbm.look_ky;
        memcpy((void*)(base + 0x2D4), &pitch, 4);
    }
}

// 0x746A81: return value packer of 0x746830 (live gameplay action-binding table selector).
// Forces canonical Default layout (r12 = 1) and swap_l1l2 = 0 (al = 0) whenever KBM is active,
// preserving vehicle/sparrow/turret context flags (bx). Controller mode uses the player's chosen
// PS4 Controller Button Layout and Swap L1/L2 setting unmodified.
static void on_gameplay_layout_flags(u64* r, float* x) {
    (void)x;
    if (d1_input_active_device() == D1_INPUT_DEV_GAMEPAD) return;
    r[4] = 1ull;          // r12 = 1 << 0 (Default canonical action table)
    r[15] &= ~0xFFull;    // al = 0 (Swap L1/L2 & R1/R2 off for KBM)
}

// 0x748FE0: entry of UI string-variable layout lookup (layout_idx=edi, category=esi, swap_l1l2=edx).
// Forces canonical Default glyphs when KBM is active (except on the Button Layout diagram screen).
static void on_ui_layout_def(u64* r, float* x) {
    (void)x;
    refresh_screen_flags(1); // catch Button Layout & tabbed menu state even on Frame 0
    if (!pc_glyphs_live()) return;
    r[9] = 0ull;  // edi = 0 (Default)
    r[13] = 0ull; // edx = 0 (swap_l1l2 = 0)
}

// 0x94BA84: Super prompt swap_l1l2 branch inside UI string-variable resolver.
static void on_ui_super_swap(u64* r, float* x) {
    (void)x;
    refresh_screen_flags(1);
    if (!pc_glyphs_live()) return;
    r[15] &= ~0xFFull; // al = 0 (always emit [L1]+[R1] for Super so map_pc_glyph maps to Super key)
}

// Detect screen-level glyph context on the active top screen in a single pass:
//  - Settings -> Button Layout controller diagram (always shows authentic PS4 icons)
//  - Top-level tabbed menu bar (Roster / Progress / Character / Inventory / Settings) so only
//    its standalone L1/R1 widgets map to [A]/[D] while Subclass Grenade/Melee stay [F]/[V].
static int utf16_contains_ci(const u16* s, u32 len, const char* needle) {
    size_t nlen = strlen(needle);
    if (!s || len < nlen) return 0;
    for (u32 i = 0; i + nlen <= len; i++) {
        size_t j = 0;
        for (; j < nlen; j++) {
            u16 c = s[i + j];
            if (c >= 'A' && c <= 'Z') c = (u16)(c - 'A' + 'a');
            char nc = needle[j];
            if (nc >= 'A' && nc <= 'Z') nc = (char)(nc - 'A' + 'a');
            if (c != (u16)(unsigned char)nc) break;
        }
        if (j == nlen) return 1;
    }
    return 0;
}

static int utf16_equals_trimmed_ci(const u16* s, u32 len, const char* word) {
    size_t wlen = strlen(word);
    u32 a = 0, b = len;
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == 0x00A0u)) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == 0x00A0u)) b--;
    if (b - a != wlen) return 0;
    for (size_t i = 0; i < wlen; i++) {
        u16 c = s[a + i];
        if (c >= 'A' && c <= 'Z') c = (u16)(c - 'A' + 'a');
        if (c != (u16)(unsigned char)word[i]) return 0;
    }
    return 1;
}

typedef struct {
    int on_ctrl;
    u32 tab_mask; // bits 0..4: roster, progress, character, inventory, settings
    int visited;
} ScreenFlagsScan;

static void cui_scan_screen_flags(u64 w, int depth, ScreenFlagsScan* sc, int check_tabs) {
    if (!w || depth > 18 || sc->visited >= 2048) return;
    sc->visited++;
    if (!d1_mem_valid(w, CUI_WIDGET_CHILDS + 8)) return;
    u64 vt = 0;
    memcpy(&vt, (const void*)w, 8);
    if (vt == EB + CUI_TEXT_VT && d1_mem_valid(w + CUI_TEXT_RICH, 8)) {
        u64 rich = 0;
        memcpy(&rich, (const void*)(w + CUI_TEXT_RICH), 8);
        if (rich && d1_mem_valid(rich, 8)) {
            u64 run = 0;
            memcpy(&run, (const void*)rich, 8);
            for (int r = 0; r < 16 && run && run != rich; r++) {
                const u16* s = NULL;
                u32 ln = 0;
                if (run_read_u16(run, &s, &ln)) {
                    if (utf16_contains_ci(s, ln, "aim down sights") ||
                        utf16_contains_ci(s, ln, "super ability") ||
                        utf16_contains_ci(s, ln, "player highlight") ||
                        utf16_contains_ci(s, ln, "game status") ||
                        utf16_contains_ci(s, ln, "reload / interact") ||
                        utf16_contains_ci(s, ln, "green thumb") ||
                        utf16_contains_ci(s, ln, "cold shoulder") ||
                        utf16_contains_ci(s, ln, "puppeteer") ||
                        utf16_contains_ci(s, ln, "swap l1"))
                        sc->on_ctrl = 1;
                    if (check_tabs && ln <= 16) {
                        if (utf16_equals_trimmed_ci(s, ln, "roster")) sc->tab_mask |= 1u << 0;
                        else if (utf16_equals_trimmed_ci(s, ln, "progress")) sc->tab_mask |= 1u << 1;
                        else if (utf16_equals_trimmed_ci(s, ln, "character")) sc->tab_mask |= 1u << 2;
                        else if (utf16_equals_trimmed_ci(s, ln, "inventory")) sc->tab_mask |= 1u << 3;
                        else if (utf16_equals_trimmed_ci(s, ln, "settings")) sc->tab_mask |= 1u << 4;
                    }
                }
                if (!d1_mem_valid(run, 8)) break;
                u64 next = 0;
                memcpy(&next, (const void*)run, 8);
                if (next == run) break;
                run = next;
            }
        }
    }
    u64 head = w + CUI_WIDGET_CHILDS;
    u64 node = 0;
    memcpy(&node, (const void*)head, 8);
    for (int i = 0; i < 64 && node && node != head; i++) {
        if (node <= CUI_WIDGET_NODE || !d1_mem_valid(node, 8)) break;
        u64 child = node - CUI_WIDGET_NODE;
        if (d1_mem_valid(child + CUI_WIDGET_FLAGS, 1)) {
            u8 fl = 0;
            memcpy(&fl, (const void*)(child + CUI_WIDGET_FLAGS), 1);
            if (fl & 0x01u) cui_scan_screen_flags(child, depth + 1, sc, check_tabs);
        }
        u64 next = 0;
        memcpy(&next, (const void*)node, 8);
        if (next == node) break;
        node = next;
    }
}

static void cui_scan_window_ctrl_flag(u64 head, u64 skip_screen, ScreenFlagsScan* sc) {
    if (!head || sc->on_ctrl || !d1_mem_valid(head, 16)) return;
    u64 first = 0, node = 0;
    memcpy(&first, (const void*)head, 8);
    if (!first || first == head) return;
    memcpy(&node, (const void*)(head + 8), 8);
    for (int i = 0; i < 64 && node && node != head && !sc->on_ctrl; i++) {
        if (node <= CUI_SCREEN_NODE || !d1_mem_valid(node, 16)) break;
        u64 screen = node - CUI_SCREEN_NODE;
        if (screen != skip_screen && d1_mem_valid(screen + CUI_SCREEN_STATE, 1)) {
            u8 state = 0;
            memcpy(&state, (const void*)(screen + CUI_SCREEN_STATE), 1);
            if ((state & 0x02u) == 0)
                cui_scan_screen_flags(screen, 0, sc, 0);
        }
        if (node == first) break;
        u64 prev = 0;
        memcpy(&prev, (const void*)(node + 8), 8);
        if (prev == node) break;
        node = prev;
    }
}

static void refresh_screen_flags(int force_scan) {
    u64 mgr = cui_mgr_live();
    if (!mgr) return;
    u64 top = cui_top_input_screen(mgr);
    if (!force_scan && top == g_ctrl_checked_top) return;
    g_ctrl_checked_top = top;
    ScreenFlagsScan sc = {0};
    if (top && cui_ui_blocks_gameplay(mgr)) {
        cui_scan_screen_flags(top, 0, &sc, 1);
        if (!sc.on_ctrl) {
            cui_scan_window_ctrl_flag(mgr + CUI_WIN1_LIST_OFF, top, &sc);
            cui_scan_window_ctrl_flag(mgr + CUI_WIN0_LIST_OFF, top, &sc);
        }
    }
    int on_tab = (!sc.on_ctrl && __builtin_popcount(sc.tab_mask) >= 3) ? 1 : 0;
    atomic_store_explicit(&g_on_tabbed_menu, on_tab, memory_order_relaxed);
    int prev = atomic_exchange_explicit(&g_on_controller_layout, sc.on_ctrl, memory_order_relaxed);
    if (sc.on_ctrl != prev)
        d1_log("[input] %s controller button layout screen (%s glyphs)",
               sc.on_ctrl ? "entered" : "left", sc.on_ctrl ? "PS4" : "PC");
}

static int cui_text_widget_has_glyph(u64 w) {
    if (!d1_mem_valid(w + CUI_TEXT_RICH, 8)) return 0;
    u64 rich = 0;
    memcpy(&rich, (const void*)(w + CUI_TEXT_RICH), 8);
    if (!rich || !d1_mem_valid(rich, 8)) return 0;
    u64 run = 0;
    memcpy(&run, (const void*)rich, 8);
    for (int r = 0; r < 32 && run && run != rich; r++) {
        const u16* s = NULL;
        u32 ln = 0;
        if (run_read_u16(run, &s, &ln)) {
            for (u32 i = 0; i < ln; i++) {
                u16 cp = s[i];
                if ((cp >= 0xE000u && cp <= 0xE026u) || (cp >= D1_PC_CP_ENTER && cp <= D1_PC_CP_LAST))
                    return 1;
            }
        }
        if (!d1_mem_valid(run, 8)) break;
        u64 next = 0;
        memcpy(&next, (const void*)run, 8);
        if (next == run) break;
        run = next;
    }
    return 0;
}

// Live device-switch glyph refresh (build 56578): refresh ONLY c_text_widgets that actually
// contain button glyphs (U+E000..U+E026), using Destiny 1's own exact invalidation sequence
// from 0x1091AE2..0x1091B45 (free cached layout [w+0x1C8] via 0x8DB540, mark visual dirty via
// 0x9777C0(w, 1), bump rev [w+0x187], set state [w+0x112]=4 if >=4, schedule update 0x977670(w, 1)).
// Plain text labels (tab bar titles, headings, etc.) are untouched so the screen never flashes.
static void cui_invalidate_text_tree(u64 w, int depth, int* visited, int* invalidated) {
    if (!w || depth > 18 || *visited >= 2048) return;
    (*visited)++;
    if (!d1_mem_valid(w, CUI_WIDGET_CHILDS + 8)) return;
    u64 vt = 0;
    memcpy(&vt, (const void*)w, 8);
    if (vt == EB + CUI_TEXT_VT && cui_text_widget_has_glyph(w)) {
        u8 fl_aa = 0;
        if (d1_mem_valid(w + 0xAA, 1))
            memcpy(&fl_aa, (const void*)(w + 0xAA), 1);
        if (!(fl_aa & 0x80u)) {
            if (d1_mem_valid(w + 0x1C0, 16)) {
                u64 alloc = 0, lay = 0;
                memcpy(&alloc, (const void*)(w + 0x1C0), 8);
                memcpy(&lay, (const void*)(w + 0x1C8), 8);
                if (lay) {
                    u64 zero = 0;
                    memcpy((void*)(w + 0x1C8), &zero, 8);
                    if (g_cui_dirty_ok && alloc) {
                        u64 pair[2] = {alloc, lay};
                        ((PS4_SYSV_ABI void (*)(void*, u64))(EB + 0x8DB540ull))(pair, lay);
                    }
                }
            }
            if (g_cui_dirty_ok)
                ((PS4_SYSV_ABI void (*)(u64, u32))(EB + 0x9777C0ull))(w, 1);
        }
        if (d1_mem_valid(w + 0x187, 1)) {
            u8 rev = 0;
            memcpy(&rev, (const void*)(w + 0x187), 1);
            rev++;
            memcpy((void*)(w + 0x187), &rev, 1);
        }
        if (d1_mem_valid(w + 0x112, 1)) {
            s8 st = 0;
            memcpy(&st, (const void*)(w + 0x112), 1);
            if (st >= 4) {
                s8 s4 = 4;
                memcpy((void*)(w + 0x112), &s4, 1);
            }
        }
        if (g_cui_dirty_ok)
            ((PS4_SYSV_ABI void (*)(u64, u32))(EB + 0x977670ull))(w, 1);
        (*invalidated)++;
    }
    u64 head = w + CUI_WIDGET_CHILDS;
    u64 node = 0;
    memcpy(&node, (const void*)head, 8);
    for (int i = 0; i < 64 && node && node != head; i++) {
        if (node <= CUI_WIDGET_NODE || !d1_mem_valid(node, 8)) break;
        u64 child = node - CUI_WIDGET_NODE;
        if (d1_mem_valid(child + CUI_WIDGET_FLAGS, 1)) {
            u8 fl = 0;
            memcpy(&fl, (const void*)(child + CUI_WIDGET_FLAGS), 1);
            if (fl & 0x01u)
                cui_invalidate_text_tree(child, depth + 1, visited, invalidated);
        }
        u64 next = 0;
        memcpy(&next, (const void*)node, 8);
        if (next == node) break;
        node = next;
    }
}

static void cui_invalidate_window_list(u64 head, int* invalidated) {
    if (!head || !d1_mem_valid(head, 16)) return;
    u64 first = 0, node = 0;
    memcpy(&first, (const void*)head, 8);
    if (!first || first == head) return;
    memcpy(&node, (const void*)(head + 8), 8);
    for (int i = 0; i < 64 && node && node != head; i++) {
        if (node <= CUI_SCREEN_NODE || !d1_mem_valid(node, 16)) break;
        u64 screen = node - CUI_SCREEN_NODE;
        if (d1_mem_valid(screen + CUI_SCREEN_STATE, 1)) {
            u8 state = 0;
            memcpy(&state, (const void*)(screen + CUI_SCREEN_STATE), 1);
            if ((state & 0x02u) == 0) {
                int visited = 0;
                cui_invalidate_text_tree(screen, 0, &visited, invalidated);
            }
        }
        if (node == first) break;
        u64 prev = 0;
        memcpy(&prev, (const void*)(node + 8), 8);
        if (prev == node) break;
        node = prev;
    }
}

static int cui_invalidate_all_text(u64 mgr) {
    int invalidated = 0;
    cui_invalidate_window_list(mgr + CUI_WIN1_LIST_OFF, &invalidated);
    cui_invalidate_window_list(mgr + CUI_WIN0_LIST_OFF, &invalidated);
    return invalidated;
}

static void on_cui_update(u64* r, float* x) {
    (void)x;
    u64 mgr = r[1]; // r15 = CUI manager singleton
    u64 top = cui_top_input_screen(mgr);
    D1MouseUiMode mode = cui_classify_ui(mgr);
    refresh_screen_flags(1);
    int prev_pc = (g_last_glyph_ctx >= 0) ? (g_last_glyph_ctx >> 4) : -1;
    int cur_pc = pc_glyphs_live();
    int on_tab = atomic_load_explicit(&g_on_tabbed_menu, memory_order_relaxed) ? 1 : 0;
    int cur_ctx = (cur_pc << 4) | (on_tab << 3) | ((int)mode & 7);
    u64 kgen = d1_settings_keys_gen();
    int keys_changed = (g_last_keys_gen != 0 && kgen != g_last_keys_gen);
    if (g_last_glyph_ctx < 0) {
        g_last_glyph_ctx = cur_ctx;
        g_last_keys_gen = kgen;
    } else if (cur_ctx != g_last_glyph_ctx || keys_changed) {
        int pc_changed = (cur_pc != prev_pc);
        if (pc_changed || cur_pc) {
            u64 now = now_ms();
            // Screen/mode transitions, Button Layout entry, and live cvars.xml/F10 keybind changes
            // refresh immediately; device-switch refreshes respect the 250 ms anti-thrash cooldown.
            int immediate = !pc_changed || keys_changed ||
                            atomic_load_explicit(&g_on_controller_layout, memory_order_relaxed);
            if (!g_installed || immediate || !g_last_glyph_refresh_ms || (now - g_last_glyph_refresh_ms) >= 250) {
                int n = cui_invalidate_all_text(mgr);
                if (pc_changed) g_last_glyph_refresh_ms = now;
                g_last_glyph_ctx = cur_ctx;
                g_last_keys_gen = kgen;
                if (n > 0)
                    d1_log("[glyphs] live %s -> %s glyphs (refreshed %d glyph widget%s)",
                           keys_changed ? "keybind reload" : "switch",
                           cur_pc ? "PC" : "PS4", n, n == 1 ? "" : "s");
            }
        } else {
            g_last_glyph_ctx = cur_ctx;
            g_last_keys_gen = kgen;
        }
    }
    if (mode == D1_UI_MODE_PROMPT && top) {
        // Probe quietly (allow_log = 0) so standalone prompts never spam the log; if >= 2 distinct
        // clickable buttons exist (e.g. first-boot Confirm+Cancel), promote to D1_UI_MODE_MODAL.
        cui_update_modal_buttons(top, D1_UI_MODE_MODAL, 0);
        pthread_mutex_lock(&g_modal_mu);
        int nb = g_modal_nbtns;
        pthread_mutex_unlock(&g_modal_mu);
        if (nb >= 2) {
            mode = D1_UI_MODE_MODAL;
            cui_update_modal_buttons(top, D1_UI_MODE_MODAL, 1);
        } else {
            cui_update_modal_buttons(0, D1_UI_MODE_PROMPT, 0);
        }
    } else {
        cui_update_modal_buttons(top, mode, 1);
    }
    atomic_store_explicit(&g_cui_ui_mode, (int)mode, memory_order_relaxed);
    __atomic_store_n(&g_cui_ms, now_ms(), __ATOMIC_RELAXED);
    if (mode == D1_UI_MODE_MODAL || mode == D1_UI_MODE_PROMPT)
        clear_motion();
}

static void on_cursor(u64* r, float* x) {
    (void)x;
    u64 root = r[1];  // r15 (regs: rflags, r15, r14, r13, ...)
    u64 mgr = cui_mgr_live();
    if (mgr) {
        u64 top = cui_top_input_screen(mgr);
        if (top && top != root) {
            // This cursor screen is occluded by a higher input-accepting screen (e.g. a modal
            // dialog on top of Settings, or a stacked cursor submenu). Never move the occluded
            // cursor. Only discard pending mouse deltas if the top screen itself has no cursor;
            // if the top screen has a cursor, leave deltas for it to consume this frame.
            if (!cui_screen_has_cursor(top))
                clear_motion();
            return;
        }
    }
    u64 now = now_ms();
    u64 prev = __atomic_exchange_n(&g_cursor_ms, now, __ATOMIC_RELAXED);
    pthread_mutex_lock(&g_mm);
    g_mouse_generation++;
    float dx = g_dx, dy = g_dy;
    g_dx = g_dy = 0.0f;
    g_in_flight_yaw = g_in_flight_pitch = 0.0f;
    g_pending_time = g_flight_time = (MouseTiming){0};
    pthread_mutex_unlock(&g_mm);
    if (!d1_mem_valid(root + 0x350, 8)) return;
    float* xy = (float*)(root + 0x350);
    float cw = cui_widget_prop(root, 3);
    float ch = cui_widget_prop(root, 4);
    if (!(cw >= 100.0f && cw <= 8192.0f)) cw = 1920.0f;
    if (!(ch >= 100.0f && ch <= 8192.0f)) ch = 1080.0f;

    // If a modal popup just closed, sync the restored menu cursor to where the pointer ended up.
    int synced = 0;
    float snx = 0.5f, sny = 0.5f;
    pthread_mutex_lock(&g_modal_mu);
    if (g_sync_cursor_pending) {
        snx = g_sync_cursor_nx;
        sny = g_sync_cursor_ny;
        g_sync_cursor_pending = 0;
        synced = 1;
    }
    pthread_mutex_unlock(&g_modal_mu);
    if (synced) {
        xy[0] = snx * cw;
        xy[1] = sny * ch;
        return;
    }

    if (g_set.mouse && prev && now - prev < 100 && (dx != 0.0f || dy != 0.0f)) {
        float k = g_set.cursor_sens * (float)d1_render_height() / 1080.0f;  // the menu's space is the render size: the same travel crosses it at any
        float nx = xy[0] + dx * k, ny = xy[1] + dy * k;
        if (isfinite(nx) && isfinite(ny)) { xy[0] = nx; xy[1] = ny; }
    }
    if (isfinite(xy[0]) && isfinite(xy[1])) {
        float lnx = xy[0] / cw, lny = xy[1] / ch;
        if (lnx < 0.0f) lnx = 0.0f; else if (lnx > 1.0f) lnx = 1.0f;
        if (lny < 0.0f) lny = 0.0f; else if (lny > 1.0f) lny = 1.0f;
        pthread_mutex_lock(&g_modal_mu);
        g_last_cursor_nx = lnx;
        g_last_cursor_ny = lny;
        pthread_mutex_unlock(&g_modal_mu);
    }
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
    static const u8 s_cui[11]     = {0x41, 0xC7, 0x87, 0xEC, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    static const u8 s_glyph[8]    = {0x55, 0x48, 0x89, 0xE5, 0x48, 0x83, 0xEC, 0x20};
    static const u8 s_quad_col[7] = {0x49, 0x83, 0xC4, 0x2C, 0x48, 0x8B, 0x1B};
    static const u8 s_text_col[8] = {0x8B, 0x45, 0xC8, 0xB9, 0xFF, 0xFF, 0x0F, 0x00};
    static const u8 s_kbm_sv[7]   = {0x31, 0xDB, 0x88, 0xC1, 0x4C, 0x89, 0xE0};
    static const u8 s_kbm_gp[7]   = {0x48, 0x81, 0xC4, 0xC8, 0x00, 0x00, 0x00};
    static const u8 s_gp_lay[7]   = {0x0F, 0xB7, 0xCB, 0x48, 0xC1, 0xE1, 0x10};
    static const u8 s_ui_lay[7]   = {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56, 0x53};
    static const u8 s_ui_sup[6]   = {0x84, 0xC0, 0x48, 0x0F, 0x45, 0xD1};
    static const u8 s_cursor[7]   = {0x41, 0x8B, 0x9F, 0x10, 0x02, 0x00, 0x00};
    static const u8 s_look[7]     = {0x48, 0x89, 0x9D, 0xE0, 0xFC, 0xFF, 0xFF};
    static const u8 s_restore[10] = {0x4D, 0x89, 0xF5, 0x4C, 0x89, 0xBD, 0xF8, 0xFC, 0xFF, 0xFF};
    static const u8 s_zoom[5]     = {0xC5, 0xF2, 0x59, 0x4D, 0xC8};
    static const u8 s_assist[9]   = {0xC5, 0xF8, 0x57, 0xC0, 0xC5, 0xFA, 0x10, 0x4D, 0xA8};
    static const u8 s_recoil[6]   = {0xC4, 0xC1, 0x7A, 0x10, 0x47, 0x18};
    static const u8 s_recenter[12]= {0xC5, 0xF8, 0x57, 0xC0, 0xC5, 0xFA, 0x10, 0x8D, 0x80, 0xFD, 0xFF, 0xFF};
    static const u8 s_spring[8]   = {0xC5, 0xFA, 0x10, 0x9D, 0xA0, 0xFD, 0xFF, 0xFF};
    static const u8 s_fov[8]      = {0x49, 0x8B, 0x45, 0x08, 0xF6, 0x40, 0x01, 0x80};

    int u = d1_detour(0x980635, s_cui, 11, on_cui_update);
    int gl = d1_detour(0x8D68D0, s_glyph, 8, on_glyph_lookup);
    int qc = d1_detour(0x8DB9F4, s_quad_col, 7, on_text_quad_style);
    int tc = d1_detour(0x8DC3D4, s_text_col, 8, on_text_run_style);
    int ks = d1_detour(0x927060, s_kbm_sv, 7, on_kbm_save_latch);
    int kg = d1_detour(0x928504, s_kbm_gp, 7, on_kbm_gameplay_update);
    int gpl = d1_detour(0x746A81, s_gp_lay, 7, on_gameplay_layout_flags);
    int uil = d1_detour(0x748FE0, s_ui_lay, 7, on_ui_layout_def);
    int uis = d1_detour(0x94BA84, s_ui_sup, 6, on_ui_super_swap);
    int c = d1_detour(0x985D00, s_cursor, 7, on_cursor);
    int l = d1_detour(0x91C7DC, s_look, 7, on_look);
    int r = d1_detour(0x91D447, s_restore, 10, on_restore_look);
    int z = d1_detour(0x91D540, s_zoom, 5, on_zoom_scale);
    int a = d1_detour(0x91D7DE, s_assist, 9, on_assist);
    int rc = d1_detour(0x91C6B7, s_recoil, 6, on_recoil_offset);
    int rn = d1_detour(0x921B07, s_recenter, 12, on_recenter);
    int sp = d1_detour(0x921F6F, s_spring, 8, on_pitch_spring);
    static const u8 s_dirty[8]    = {0x55, 0x48, 0x89, 0xE5, 0x53, 0x50, 0x48, 0x89};
    static const u8 s_free_lay[8] = {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56};
    g_installed = c && l;
    g_cui_ok = u;
    g_cui_dirty_ok = d1_module_by_addr(EB + 0x977670ull) &&
                     d1_module_by_addr(EB + 0x9777C0ull) &&
                     d1_module_by_addr(EB + 0x8DB540ull) &&
                     memcmp((const void*)(EB + 0x977670ull), s_dirty, sizeof s_dirty) == 0 &&
                     memcmp((const void*)(EB + 0x9777C0ull), s_dirty, sizeof s_dirty) == 0 &&
                     memcmp((const void*)(EB + 0x8DB540ull), s_free_lay, sizeof s_free_lay) == 0;
    g_native_look_ok = l && r;
    g_kbm_gp_ok = kg && gpl;
    g_fov_ok = install_fov_stub(s_fov);
    d1_log("[mouse] menu cursor %s (CUI focus %s, dual-glyphs %d/%d/%d, live-refresh %d, kbm-gp %d/%d/%d, ui-layout %d/%d), native KBM look %s (restore %d zoom %d assist %d recoil %d recenter %d spring %d), custom FOV %s",
           c ? "on" : "NOT FOUND", u ? "on" : "off", gl, qc, tc, g_cui_dirty_ok, ks, kg, gpl, uil, uis,
           g_native_look_ok ? "on (1:1, sprint-free)" : "fallback",
           r, z, a, rc, rn, sp, g_fov_ok ? "available" : "NOT FOUND");
}
int d1_fov_available(void) { return g_fov_ok; }
