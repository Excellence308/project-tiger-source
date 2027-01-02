// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: keyboard-and-mouse play, CUI modal focus/click routing, direct KBM action slots,
// explicit active-device tracking, and the custom field of view (build 56578).
//
// The mouse goes through the game's own keyboard-and-mouse look, with interpolation or without: not through
// the stick's look, whose curve, limit and target assist make it feel like a controller.
//
// Engine seams (build 56578, verified against eboot.bin and Project Tiger's d1_native_mouse):
//   CUI update      0x980635 mov dword [r15+0x8EC],0: runs once per frame on Game:Main right after
//                   both CUI windows (0 and 1) finish updating; r15 is the CUI manager singleton
//                   (EB+0x2757090, init byte EB+0x2757990). Mirrors CUI's own input router
//                   (0x959974 / 0x981810 / 0x981870: Window 1 priority over Window 0, top-to-bottom
//                   walk for first non-closing screen with flags_a8 & 0x4) and blocking-UI screen
//                   type mask (0x8de9d0: 0x3FFF673BECDULL) to distinguish cursor menus vs cursor-less
//                   modal dialogs vs gameplay.
//   KBM actions     0x927060 (save player 0 action latch bytes) & 0x928504 (epilogue of
//                   c_input_abstraction_game_system::update): writes D1KbmGameplayState directly
//                   into player 0's canonical action[0..16] slots (with 30 Hz edge-queued wheel
//                   taps) and movement axes when KBM is active in gameplay, bypassing PadState.
//   layout flags    0x746A81 (return value packer of 0x746830): forces canonical Default action
//                   table (r12 = 1, swap_l1l2 = 0) when KBM is active, preserving vehicle context
//                   and leaving controller button layouts untouched when Gamepad is active.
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
//                   assist slowdown/friction ([rbp-0x58]/[rbp-0x54]) for player 0 under KBM.
//   recoil offset   0x91C6B7 vmovss xmm0,[r15+0x18]: credits mouse pitch compensation against the
//                   recoil-recovery offset at [look_record+0xD0] (P+0xF0) so recovery only drains
//                   weapon kick and never pulls back mouse movement.
//   pitch recenter  0x921B07 vxorps xmm0,xmm0,xmm0; vmovss xmm1,[rbp-0x280]: neutralizes content
//                   pitch target and auto-look-centering latch (P+0xE8) for player 0 under KBM.
//   pitch spring    0x921F6F vmovss xmm3,[rbp-0x260]: neutralizes soft pitch-limit spring rate for
//                   player 0 under KBM while preserving the engine's hard clamp (+-1.4922565).
//   field of view   0x18DCA70: engine FOV override in degrees (-1: camera's own); 0x8F0300 / 0x8F0308.
//                   A film keeps its scene's own (0x8E07E0): the override is out while the film camera has the view, and
//                   while the game asks any camera (0x8E3290), so that one without its own gets the game's, not our last.
#define _GNU_SOURCE
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "d1.h"
#include "d1abilities.h"
#include "d1camera.h"
#include "d1play.h"
#include "d1sparrow.h"
#include "d1sprint.h"
#include "d1travel.h"
#include "settings.h"
#include "ui.h"
#ifdef __APPLE__
#include "mac_jit.h"
#endif

#define EB D1_EBOOT

// Build 56578 player 0, CUI manager, and look addresses/constants
enum {
    VA_PLAYER0_INPUT   = 0x273EFE0,
    VA_LOOK_STATE_PTR  = 0x273EB28,
    VA_VIDEO_CRI_ACTIVE = 0x2692558, // CRI video active flag byte (0x33db30 / 0x33e150)
    VA_VIDEO_CRI_PTR   = 0x2692560,  // cri video simulation globals* (+0x1B0 state in 1..5, 0x33d6f0)
    VA_VIDEO_PLAYER    = 0x274DBB8,  // 0x958D30 (0x274C2C8) + 0x18F0: NUE dismiss struct (0xAC4500)
    VA_CUI_MGR         = 0x2757090,  // 0x982110: (0x275709F & ~0xF)
    VA_CUI_INIT        = 0x2757990,  // 0x982160: CUI manager initialized byte
    VA_VIDEO_SYS       = 0x295C0A0,  // c_video_system singleton (+0x54 pending video id, -1 idle, 0x33e150)
    VA_VIDEO_SYS_GUARD = 0x295C100,  // C++ static init guard byte for c_video_system
    CUI_WIN0_LIST_OFF  = 0xD0,      // Window 0 screen list head (stride 0x38 -> Window 1 at 0x108)
    CUI_WIN0_MASK_OFF  = 0xE0,      // Window 0 active screen-type bitmask (0x982740)
    CUI_WIN0_AUX_OFF   = 0xE8,      // Window 0 aux screen-type bitmask (0x982770)
    CUI_WIN1_LIST_OFF  = 0x108,
    CUI_WIN1_MASK_OFF  = 0x118,     // Window 1 active screen-type bitmask (0xE0 + 0x38)
    CUI_WIN1_AUX_OFF   = 0x120,     // Window 1 aux screen-type bitmask (0xE8 + 0x38)
    CUI_SCREEN_NODE    = 0x510,     // list node offset inside c_screen_widget
    CUI_SCREEN_FLAGS   = 0xA8,      // bits 0x3 = visible/rendered (0x98ecdb), 0x4 = accepts input, 0x8000 = back-dismissible, 0x8000000 = covers below
    CUI_SCREEN_TYPE    = 0x2D4,     // screen_type enum (0..0x29)
    CUI_SCREEN_STATE   = 0x2E0,     // bit 0x2 = closing
    CUI_SCREEN_CURSOR  = 0x398,     // non-null when screen owns a cursor widget
    CUI_WIDGET_FLAGS   = 0x1E,      // bit 0x1 = is c_cui_widget (0x98ea88)
    CUI_WIDGET_NODE    = 0x38,      // intrusive child-list node inside c_cui_widget (0x98ea90)
    CUI_WIDGET_CHILDS  = 0x48,      // intrusive children list head inside c_cui_widget (0x98ea74)
    CUI_WIDGET_PROPS   = 0x98,      // property table (0x994260 / 0x994290: 0=alpha, 1=x, 2=y, 3=w, 4=h, 6=vis)
    CUI_TEXT_VT        = 0x1950BE0, // c_text_widget vtable VA (build 56578)
    CUI_SKIP_CINE_VT   = 0x1955CE0, // cui::c_skip_cinematic_event_handler_component vtable VA (build 56578)
    CUI_CINE_OVERLAY_VT = 0x1957A90, // cui::c_cinematic_overlay_data_component vtable VA (build 56578)
    CUI_TEXT_RICH      = 0x1B0,     // s_rich_text* list head of UTF-16 runs (0x8dc334)
    CUI_TEXT_LAYOUT    = 0x1C8,     // laid-out text bounds (+0x60..+0x6C: x0,y0,x1,y1; 0x970830)
    CUI_INFUSION_VT    = 0x195D470, // cui::c_investment_infusion_data_component vtable VA (build 56578)
    CUI_INFUSION_BOX   = 0xD8,      // Infusion popup container c_cui_widget* (0x9f6d7a / 0x9f694f)
    CUI_INFUSION_FLAGS = 0xF4,      // bit 0x01 = has eligible infusion items (0x9f7d62..0x9f7d95)
    CUI_INFUSION_STATE = 0x2F4,     // 0=closed, 1=opening, 2=open, 3=closing (0x9f6dc3 / 0x9f70cd)
    CUI_BITMAP_WIDGET_VT = 0x194D2E0, CUI_CROSSFADE_WIDGET_VT = 0x1967E90, CUI_CINEMATIC_BITMAP_VT = 0x195A020,  // c_bitmap_widget and two of its kind
    CUI_VIDEO_WIDGET_VT = 0x1969550, // cui::c_video_widget vtable VA (build 56578)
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
// Bumped whenever the look state changes: a camera sample older than that is not refreshed.
static u64 g_mouse_generation;
static float g_zoom_yaw = 1.0f, g_zoom_pitch = 1.0f;
static int g_last_aiming;
static u64 g_cursor_ms;       // last frame the active menu cursor update ran
static u64 g_cui_ms;          // last frame c_cui_manager::update ran
static atomic_int g_cui_top_type = -1;    // the top screen's CUI_SCREEN_TYPE, published with it
static atomic_int g_cui_ui_mode;          // D1MouseUiMode published on Game:Main
static atomic_int g_active_input_dev;     // explicit active input device (D1InputDevice)
static atomic_int g_on_controller_layout; // 1 while Settings -> Button Layout screen is active
static atomic_int g_vehicle_ctx;          // build 56578 0x746830 context mask (bx: 0x02..0x20 seated vehicle, 0x80 sword/relic)
static atomic_int g_hammer;               // the sword context is a Sunbreaker's hammer: it is thrown with Fire (R2), not Light attack (R1)
static _Atomic u64 g_vehicle_ctx_ms;      // timestamp of last 0x746A81 observation
static u64 g_last_look_ms;    // last time player 0's look pass ran outside menus
static int g_installed;
static int g_cui_ok;
static int g_cui_vis_ok;
static void (*g_cui_set_visible_fn)(u64 widget, int visible);
static int g_native_look_ok;
static int g_kbm_gp_ok;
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

// Live modal clickable buttons (extracted from top CUI screen's c_text_widget tree) and cursor handoff.
#define MAX_MODAL_BTNS 8
typedef struct {
    float x0, y0, x1, y1; // normalized [0..1] in the CUI canvas, which has the display's shape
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
static u64 g_hidden_modal_screen;
static u64 g_hidden_modal_cursor;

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

int d1_mouse_kbm_gp_active(void) {
    return g_kbm_gp_ok;
}

int d1_mouse_controller_layout_active(void) {
    return atomic_load_explicit(&g_on_controller_layout, memory_order_relaxed) != 0;
}

int d1_mouse_vehicle_ctx(void) {
    u64 t = atomic_load_explicit(&g_vehicle_ctx_ms, memory_order_relaxed);
    if (!t) return 0;
    u64 now = now_ms();
    if (now >= t && (now - t) > 250) return 0;
    return atomic_load_explicit(&g_vehicle_ctx, memory_order_relaxed);
}

int d1_mouse_in_vehicle(void) {
    return (d1_mouse_vehicle_ctx() & D1_VEH_CTX_MASK) != 0;
}

int d1_mouse_in_sword(void) {
    int ctx = d1_mouse_vehicle_ctx();
    return (ctx & D1_VEH_CTX_MASK) == 0 && (ctx & D1_SWORD_CTX_MASK) != 0 && !atomic_load_explicit(&g_hammer, memory_order_relaxed);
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
    pthread_mutex_lock(&g_mm);
    g_dx += dx;
    g_dy += dy;
    pthread_mutex_unlock(&g_mm);
}

// Focus or capture lost. Leave the game's raw counts and look state alone.
void d1_mouse_focus_lost(void) {
    pthread_mutex_lock(&g_mm);
    g_mouse_generation++;
    pthread_mutex_unlock(&g_mm);
}

static void clear_motion(void) {
    pthread_mutex_lock(&g_mm);
    g_mouse_generation++;
    g_dx = g_dy = 0.0f;
    g_in_flight_yaw = g_in_flight_pitch = 0.0f;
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

static u64 cui_screen_cursor_widget(u64 screen) {
    if (!screen || !d1_mem_valid(screen + CUI_SCREEN_CURSOR, 8)) return 0;
    u64 cursor = 0;
    memcpy(&cursor, (const void*)(screen + CUI_SCREEN_CURSOR), 8);
    return cursor;
}

static int cui_window_has_live_screen(u64 head, u64 target) {
    if (!head || !target || !d1_mem_valid(head, 16)) return 0;
    u64 first = 0, node = 0;
    memcpy(&first, (const void*)head, 8);
    if (!first || first == head) return 0;
    memcpy(&node, (const void*)(head + 8), 8);
    for (int i = 0; i < 64 && node && node != head; i++) {
        if (node <= CUI_SCREEN_NODE || !d1_mem_valid(node, 16)) break;
        u64 screen = node - CUI_SCREEN_NODE;
        if (screen == target && d1_mem_valid(screen + CUI_SCREEN_STATE, 1)) {
            u8 state = 0;
            memcpy(&state, (const void*)(screen + CUI_SCREEN_STATE), 1);
            return (state & 0x02u) == 0;
        }
        if (node == first) break;
        u64 prev = 0;
        memcpy(&prev, (const void*)(node + 8), 8);
        if (prev == node) break;
        node = prev;
    }
    return 0;
}

static void cui_set_visible_eboot(u64 widget, int visible) {
    if (!widget || !g_cui_vis_ok) return;
    D1_GAMEV((PS4_SYSV_ABI void (*)(u64, u32))(EB + 0x98D150ull), widget, visible ? 1u : 0u);
}

int d1_cui_show(u64 widget, int on) {
    if (!g_cui_set_visible_fn) return 0;
    g_cui_set_visible_fn(widget, on);
    return 1;
}

static void cui_restore_hidden_modal_cursor(u64 mgr) {
    if (!g_hidden_modal_screen || !g_hidden_modal_cursor) {
        g_hidden_modal_screen = 0;
        g_hidden_modal_cursor = 0;
        return;
    }
    if (g_cui_set_visible_fn && mgr &&
        (cui_window_has_live_screen(mgr + CUI_WIN1_LIST_OFF, g_hidden_modal_screen) ||
         cui_window_has_live_screen(mgr + CUI_WIN0_LIST_OFF, g_hidden_modal_screen)) &&
        cui_screen_cursor_widget(g_hidden_modal_screen) == g_hidden_modal_cursor) {
        g_cui_set_visible_fn(g_hidden_modal_cursor, 1);
    }
    g_hidden_modal_screen = 0;
    g_hidden_modal_cursor = 0;
}

static void cui_hide_modal_cursor(u64 mgr, u64 screen) {
    u64 cursor = cui_screen_cursor_widget(screen);
    if (!cursor) {
        cui_restore_hidden_modal_cursor(mgr);
        return;
    }
    if (g_hidden_modal_screen == screen && g_hidden_modal_cursor == cursor)
        return;
    cui_restore_hidden_modal_cursor(mgr);
    if (g_cui_set_visible_fn) {
        g_cui_set_visible_fn(cursor, 0);
        g_hidden_modal_screen = screen;
        g_hidden_modal_cursor = cursor;
    }
}

// Build 56578: walk a screen's CUI component tree (including non-widget components where
// [comp+0x1E] bit 0 is clear, matching 0x98ea88) for cui::c_investment_infusion_data_component
// (vtable EB+0x195D470). Returns its popup container widget [comp+0xD8] ONLY when the engine's
// own infusion state machine is opening/open ([comp+0x2F4] in {1, 2}) with zero eligible items
// ([comp+0xF4] bit 0 == 0). Never triggers on Subclass Tree, Hide Menu, Inspect load, or
// Infusion popups that have selectable items.
static u64 cui_find_empty_infusion_box_rec(u64 node_obj, int depth, int* visited) {
    if (!node_obj || depth > 14 || *visited >= 512) return 0;
    (*visited)++;
    if (!d1_mem_valid(node_obj, CUI_WIDGET_CHILDS + 8)) return 0;
    u64 vt = 0;
    memcpy(&vt, (const void*)node_obj, 8);
    if (vt == EB + CUI_INFUSION_VT && d1_mem_valid(node_obj + CUI_INFUSION_BOX, CUI_INFUSION_STATE - CUI_INFUSION_BOX + 1)) {
        u8 state = 0, fl = 0;
        u64 box = 0;
        memcpy(&box, (const void*)(node_obj + CUI_INFUSION_BOX), 8);
        memcpy(&fl, (const void*)(node_obj + CUI_INFUSION_FLAGS), 1);
        memcpy(&state, (const void*)(node_obj + CUI_INFUSION_STATE), 1);
        if ((state == 1u || state == 2u) && (fl & 0x01u) == 0 && box)
            return box;
        return 0;
    }
    u64 head = node_obj + CUI_WIDGET_CHILDS;
    u64 node = 0;
    memcpy(&node, (const void*)head, 8);
    for (int i = 0; i < 128 && node && node != head; i++) {
        if (node <= CUI_WIDGET_NODE || !d1_mem_valid(node, 8)) break;
        u64 child = node - CUI_WIDGET_NODE;
        u64 hit = cui_find_empty_infusion_box_rec(child, depth + 1, visited);
        if (hit) return hit;
        u64 next = 0;
        memcpy(&next, (const void*)node, 8);
        if (next == node) break;
        node = next;
    }
    return 0;
}

static u64 cui_find_empty_infusion_box(u64 top) {
    int visited = 0;
    return cui_find_empty_infusion_box_rec(top, 0, &visited);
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

// Mirror of 0x33e150 / 0x33d6f0 (c_video_system::is_playing): returns 1 while a CRI Sofdec2
// pre-rendered cinematic (such as the Rise of Iron prelude) is queued or playing.
static int cui_video_playing(void) {
    if (!d1_mem_valid(EB + VA_VIDEO_SYS_GUARD, 1) ||
        !d1_mem_valid(EB + VA_VIDEO_SYS + 0x54, 4) ||
        !d1_mem_valid(EB + VA_VIDEO_CRI_ACTIVE, 1) ||
        !d1_mem_valid(EB + VA_VIDEO_CRI_PTR, 8))
        return 0;
    u8 inited = 0;
    memcpy(&inited, (const void*)(EB + VA_VIDEO_SYS_GUARD), 1);
    if (!inited) return 0;
    u64 cri = 0;
    memcpy(&cri, (const void*)(EB + VA_VIDEO_CRI_PTR), 8);
    if (!cri) return 0; // c_video_system::initialize (0x33dd36) sets cri and +0x54 = -1 together
    s32 pending_id = -1;
    memcpy(&pending_id, (const void*)(EB + VA_VIDEO_SYS + 0x54), 4);
    if (pending_id != -1) return 1;
    u8 active = 0;
    memcpy(&active, (const void*)(EB + VA_VIDEO_CRI_ACTIVE), 1);
    if (active) return 1;
    if (!d1_mem_valid(cri + 0x1B0, 4)) return 0;
    u32 state = 0;
    memcpy(&state, (const void*)(cri + 0x1B0), 4);
    return (state - 1u) < 5u;
}

// Walk a screen's CUI component/widget tree (including non-widget components where [node+0x1E]
// bit 0 is clear) to detect video/cinematic screens: cui::c_video_widget (EB+0x1969550),
// cui::c_skip_cinematic_event_handler_component (EB+0x1955CE0), or
// cui::c_cinematic_overlay_data_component (EB+0x1957A90).
static int cui_screen_is_cinematic_rec(u64 node_obj, int depth, int* visited) {
    if (!node_obj || depth > 14 || *visited >= 512) return 0;
    (*visited)++;
    if (!d1_mem_valid(node_obj, CUI_WIDGET_CHILDS + 8)) return 0;
    u64 vt = 0;
    memcpy(&vt, (const void*)node_obj, 8);
    if (vt == EB + CUI_VIDEO_WIDGET_VT ||
        vt == EB + CUI_SKIP_CINE_VT ||
        vt == EB + CUI_CINE_OVERLAY_VT)
        return 1;
    u64 head = node_obj + CUI_WIDGET_CHILDS;
    u64 node = 0;
    memcpy(&node, (const void*)head, 8);
    for (int i = 0; i < 128 && node && node != head; i++) {
        if (node <= CUI_WIDGET_NODE || !d1_mem_valid(node, 8)) break;
        u64 child = node - CUI_WIDGET_NODE;
        if (cui_screen_is_cinematic_rec(child, depth + 1, visited))
            return 1;
        u64 next = 0;
        memcpy(&next, (const void*)node, 8);
        if (next == node) break;
        node = next;
    }
    return 0;
}

static int cui_screen_is_cinematic(u64 screen) {
    int visited = 0;
    return cui_screen_is_cinematic_rec(screen, 0, &visited);
}

// Mirror of 0xAC4500 (new_user_experience_game_interface dismiss handler called from 0x959961
// before CUI routing): returns 1 while a dismissible NUE prompt is active at EB+0x274DBB8 so Esc
// routes B_CIRCLE directly to PadState.
static int cui_video_skippable(void) {
    u64 vp = EB + VA_VIDEO_PLAYER;
    if (!d1_mem_valid(vp, 0x668)) return 0;
    u32 id = 0;
    u8 skipped = 0, skippable = 0;
    memcpy(&id, (const void*)vp, 4);
    memcpy(&skipped, (const void*)(vp + 0x660), 1);
    memcpy(&skippable, (const void*)(vp + 0x648), 1);
    return id != 0x811c9dc5u && skipped == 0 && skippable != 0;
}

static D1MouseUiMode cui_classify_ui(u64 mgr) {
    u64 top = cui_top_input_screen(mgr);
    if (!top) return (cui_video_playing() || cui_video_skippable()) ? D1_UI_MODE_PROMPT : D1_UI_MODE_NONE;
    if (cui_screen_has_cursor(top)) return D1_UI_MODE_CURSOR;
    if (cui_video_playing() || cui_screen_is_cinematic(top) || cui_video_skippable())
        return D1_UI_MODE_PROMPT;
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

int d1_mouse_director(void) {
    enum { TYPE_DIRECTOR = 0x20 };  // d1travel.c CLASS_DIRECTOR
    return d1_mouse_ui_mode() == D1_UI_MODE_CURSOR && atomic_load_explicit(&g_cui_top_type, memory_order_relaxed) == TYPE_DIRECTOR;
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
                         float* in_flight_pitch, u64* generation, int refresh) {
    if (!d1_mouse_look_active()) return 0;
    if (refresh) {
        if (pthread_mutex_trylock(&g_mm)) return 0;
        if (*generation != g_mouse_generation) {
            pthread_mutex_unlock(&g_mm);
            return 0;
        }
    } else {
        pthread_mutex_lock(&g_mm);
    }
    float dx = g_dx, dy = g_dy;
    float ify = g_in_flight_yaw, ifp = g_in_flight_pitch;
    float zy = g_zoom_yaw, zp = g_zoom_pitch;
    *generation = g_mouse_generation;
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
    return 1;
}

u64 d1_mouse_pending_angles(float* pend_yaw, float* pend_pitch, float* in_flight_yaw,
                            float* in_flight_pitch, int* active_out) {
    u64 generation = 0;
    *active_out = sample_angles(pend_yaw, pend_pitch, in_flight_yaw, in_flight_pitch, &generation, 0);
    if (!*active_out) *pend_yaw = *pend_pitch = *in_flight_yaw = *in_flight_pitch = 0.0f;
    return generation;
}

// Replace the whole prediction, including reversals to zero. Neither read
// drains raw counts or changes what the next simulation tick will receive.
int d1_mouse_refresh_angles(u64 generation, float* yaw, float* pitch) {
    float py, pp, fy, fp;
    if (!sample_angles(&py, &pp, &fy, &fp, &generation, 1)) return 0;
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

// another controller's buttons (d1prompts.c) count as the icons they stand for
__attribute__((weak)) u16 d1_prompts_icon(u16 ch);
static u16 icon_on_screen(u16 ch) { return d1_prompts_icon ? d1_prompts_icon(ch) : ch; }

static u32 glyph_cp_to_ps_button(u16 cp) {
    switch (icon_on_screen(cp)) {
    case 0xE000: case 0xE024: return 0x4000u; // Cross (Confirm)
    case 0xE001: return 0x2000u;              // Circle (Cancel)
    case 0xE002: return 0x8000u;              // Square
    case 0xE003: return 0x1000u;              // Triangle
    default: return 0;
    }
}

static int run_read_u16(u64 run, const u16** chars_out, u32* len_out) {
    if (!run || run <= 0x10 || !d1_mem_valid(run - 0x10, 12)) return 0;
    u64 cv = 0;
    u32 ln = 0;
    memcpy(&cv, (const void*)(run - 0x10), 8);
    memcpy(&ln, (const void*)(run - 0x8), 4);
    if (!cv || ln == 0 || ln > 256 || !d1_mem_valid(cv, (u64)ln * 2)) return 0;
    *chars_out = (const u16*)cv;
    *len_out = ln;
    return 1;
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

static int cui_find_widget_origin(u64 w, u64 target, float ox, float oy, int depth, int* visited,
                                  float* out_x, float* out_y) {
    if (!w || depth > 16 || *visited >= 512) return 0;
    (*visited)++;
    if (w == target) {
        *out_x = ox;
        *out_y = oy;
        return 1;
    }
    if (!d1_mem_valid(w, CUI_WIDGET_CHILDS + 8)) return 0;
    u64 head = w + CUI_WIDGET_CHILDS;
    u64 node = 0;
    memcpy(&node, (const void*)head, 8);
    for (int i = 0; i < 128 && node && node != head; i++) {
        if (node <= CUI_WIDGET_NODE || !d1_mem_valid(node, 8)) break;
        u64 child = node - CUI_WIDGET_NODE;
        if (d1_mem_valid(child + CUI_WIDGET_FLAGS, 1)) {
            u8 fl = 0;
            memcpy(&fl, (const void*)(child + CUI_WIDGET_FLAGS), 1);
            if (fl & 0x01u) {
                float cx = ox + cui_widget_prop(child, 1);
                float cy = oy + cui_widget_prop(child, 2);
                if (cui_find_widget_origin(child, target, cx, cy, depth + 1, visited, out_x, out_y))
                    return 1;
            }
        }
        u64 next = 0;
        memcpy(&next, (const void*)node, 8);
        if (next == node) break;
        node = next;
    }
    return 0;
}

// Mirror of 0x98ecdb..0x98edae (c_cui_widget::render): CUI skips a widget and its entire child
// subtree when both visibility bits [w+0xA8] & 0x03 are clear or effective opacity (prop 0:
// base * animated multiplier when mask bit 8 is set) is zero.
static int cui_widget_visible(u64 w) {
    if (!w || !d1_mem_valid(w + CUI_SCREEN_FLAGS, 4)) return 0;
    u32 flags = 0;
    memcpy(&flags, (const void*)(w + CUI_SCREEN_FLAGS), 4);
    if ((flags & 0x03u) == 0) return 0;
    if (!d1_mem_valid(w + CUI_WIDGET_PROPS, 16)) return 1;
    u64 slots = 0;
    u32 mask = 0;
    memcpy(&slots, (const void*)(w + CUI_WIDGET_PROPS), 8);
    memcpy(&mask, (const void*)(w + CUI_WIDGET_PROPS + 8), 4);
    if (!slots || !d1_mem_valid(slots, 8)) return 1;
    float alpha = 1.0f;
    if ((mask >> 8) & 1u) {
        u64 ptr = 0;
        memcpy(&ptr, (const void*)slots, 8);
        if (ptr && d1_mem_valid(ptr, 8)) {
            float mul = 1.0f;
            memcpy(&alpha, (const void*)ptr, 4);
            memcpy(&mul, (const void*)(ptr + 4), 4);
            alpha *= mul;
        }
    } else {
        memcpy(&alpha, (const void*)slots, 4);
    }
    return !isfinite(alpha) || alpha > 0.001f;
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
            if ((fl & 0x01u) && cui_widget_visible(child)) {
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

static void cui_update_modal_buttons(u64 top, u64 scan_root, D1MouseUiMode mode, int allow_log) {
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
    // Build 56578 0x987888: when prop 3/4 are 0, CUI falls back to the display canvas: 1920x1080 on a PS4, here what the interface is drawn at.
    if (!(cw >= 100.0f && cw <= 8192.0f)) cw = (float)d1_render_width();
    if (!(ch >= 100.0f && ch <= 8192.0f)) ch = (float)d1_render_height();
    float ox = cui_widget_prop(top, 1);
    float oy = cui_widget_prop(top, 2);

    ModalScan sc;
    memset(&sc, 0, sizeof sc);
    sc.cw = cw;
    sc.ch = ch;
    u64 root = scan_root ? scan_root : top;
    if (root != top) {
        int found_vis = 0;
        float mx = ox, my = oy;
        if (cui_find_widget_origin(top, root, ox, oy, 0, &found_vis, &mx, &my))
            cui_scan_widget_tree(root, mx, my, 0, &sc);
    } else {
        cui_scan_widget_tree(top, ox, oy, 0, &sc);
    }

    pthread_mutex_lock(&g_modal_mu);
    g_modal_nbtns = sc.n;
    if (sc.n > 0) memcpy(g_modal_btns, sc.btns, (size_t)sc.n * sizeof *sc.btns);
    pthread_mutex_unlock(&g_modal_mu);

    // once as it comes up, and once more when its buttons have their text
    static int logged_n;
    if (allow_log && (g_logged_modal_screen != root || (sc.n && !logged_n))) {
        g_logged_modal_screen = root;
        logged_n = sc.n;
        char desc[256] = "";
        int pos = 0;
        for (int i = 0; i < sc.n && pos < (int)sizeof desc - 48; i++) {
            pos += snprintf(desc + pos, sizeof desc - (size_t)pos, "%s0x%x(%.2f,%.2f..%.2f,%.2f)",
                            i ? ", " : "", sc.btns[i].button,
                            sc.btns[i].x0, sc.btns[i].y0, sc.btns[i].x1, sc.btns[i].y1);
        }
        d1_log("[mouse] modal popup (%.0fx%.0f, raw %.0fx%.0f, visited %d%s): %d clickable button(s)%s%s",
               cw, ch, cui_widget_prop(top, 3), cui_widget_prop(top, 4),
               sc.visited, root != top ? ", infusion" : "",
               sc.n, sc.n ? ": " : "", desc);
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

void d1_mouse_modal_clear_cursor(void) {
    pthread_mutex_lock(&g_modal_mu);
    g_modal_cursor_valid = 0;
    g_modal_hover_idx = -1;
    g_modal_hover_since_ms = 0;
    pthread_mutex_unlock(&g_modal_mu);
}

int d1_mouse_modal_cursor(float* nx, float* ny) {
    if (d1_mouse_ui_mode() != D1_UI_MODE_MODAL || !g_set.mouse ||
        d1_input_active_device() == D1_INPUT_DEV_GAMEPAD)
        return 0;
    pthread_mutex_lock(&g_modal_mu);
    int ok = g_modal_cursor_valid;
    if (ok) {
        if (nx) *nx = g_modal_nx;
        if (ny) *ny = g_modal_ny;
    }
    pthread_mutex_unlock(&g_modal_mu);
    return ok;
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

// A pop-up with none of its buttons found on it: its button is a picture, or one of our keys' names (d1prompts.c).
int d1_mouse_modal_bare(void) {
    if (d1_mouse_ui_mode() != D1_UI_MODE_MODAL) return 0;
    pthread_mutex_lock(&g_modal_mu);
    int bare = g_modal_nbtns == 0;
    pthread_mutex_unlock(&g_modal_mu);
    return bare;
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

// Language-independent detection of Settings -> Button Layout controller diagram:
// only the controller diagram displays R3 (0xE011), L3 (0xE013), and all four D-pad arrows
// (0xE014..0xE017) together on the same screen, regardless of game language (and none of these
// six codepoints are rewritten in string records by d1prompts.c when glyph pictures are active; the
// buttons of another controller are told by icon_on_screen()).
static const u32 k_ctrl_layout_icon_mask = (1u << 0x11) | (1u << 0x13) | (0xFu << 0x14);

typedef struct {
    u32 icon_mask;
    int visited;
} CtrlLayoutScan;

static void cui_scan_ctrl_layout(u64 w, int depth, CtrlLayoutScan* sc) {
    if (!w || depth > 18 || sc->visited >= 2048 ||
        (sc->icon_mask & k_ctrl_layout_icon_mask) == k_ctrl_layout_icon_mask)
        return;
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
                    for (u32 i = 0; i < ln; i++) {
                        u16 icon = icon_on_screen(s[i]);
                        if (icon >= 0xE000u && icon <= 0xE01Fu)
                            sc->icon_mask |= 1u << (icon - 0xE000u);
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
    for (int i = 0; i < 64 && node && node != head &&
                    (sc->icon_mask & k_ctrl_layout_icon_mask) != k_ctrl_layout_icon_mask; i++) {
        if (node <= CUI_WIDGET_NODE || !d1_mem_valid(node, 8)) break;
        u64 child = node - CUI_WIDGET_NODE;
        if (d1_mem_valid(child + CUI_WIDGET_FLAGS, 1)) {
            u8 fl = 0;
            memcpy(&fl, (const void*)(child + CUI_WIDGET_FLAGS), 1);
            if (fl & 0x01u) cui_scan_ctrl_layout(child, depth + 1, sc);
        }
        u64 next = 0;
        memcpy(&next, (const void*)node, 8);
        if (next == node) break;
        node = next;
    }
}

static void cui_scan_window_ctrl_flag(u64 head, u64 skip_screen, CtrlLayoutScan* sc) {
    if (!head || (sc->icon_mask & k_ctrl_layout_icon_mask) == k_ctrl_layout_icon_mask ||
        !d1_mem_valid(head, 16))
        return;
    u64 first = 0, node = 0;
    memcpy(&first, (const void*)head, 8);
    if (!first || first == head) return;
    memcpy(&node, (const void*)(head + 8), 8);
    for (int i = 0; i < 64 && node && node != head &&
                    (sc->icon_mask & k_ctrl_layout_icon_mask) != k_ctrl_layout_icon_mask; i++) {
        if (node <= CUI_SCREEN_NODE || !d1_mem_valid(node, 16)) break;
        u64 screen = node - CUI_SCREEN_NODE;
        if (screen != skip_screen && d1_mem_valid(screen + CUI_SCREEN_STATE, 1)) {
            u8 state = 0;
            memcpy(&state, (const void*)(screen + CUI_SCREEN_STATE), 1);
            if ((state & 0x02u) == 0)
                cui_scan_ctrl_layout(screen, 0, sc);
        }
        if (node == first) break;
        u64 prev = 0;
        memcpy(&prev, (const void*)(node + 8), 8);
        if (prev == node) break;
        node = prev;
    }
}

static void refresh_ctrl_layout_flag(u64 mgr, u64 top) {
    CtrlLayoutScan sc = {0};
    if (top && cui_ui_blocks_gameplay(mgr)) {
        cui_scan_ctrl_layout(top, 0, &sc);
        if ((sc.icon_mask & k_ctrl_layout_icon_mask) != k_ctrl_layout_icon_mask) {
            cui_scan_window_ctrl_flag(mgr + CUI_WIN1_LIST_OFF, top, &sc);
            cui_scan_window_ctrl_flag(mgr + CUI_WIN0_LIST_OFF, top, &sc);
        }
    }
    int on_ctrl = (sc.icon_mask & k_ctrl_layout_icon_mask) == k_ctrl_layout_icon_mask ? 1 : 0;
    int prev = atomic_exchange_explicit(&g_on_controller_layout, on_ctrl, memory_order_relaxed);
    if (on_ctrl != prev)
        d1_log("[input] %s controller button layout screen (%s prompts)",
               on_ctrl ? "entered" : "left", on_ctrl ? "PS4" : "PC");
}

// ---- 21:9 (D1_ASPECT): what the interface lays out for the whole of a 16:9 screen ----
// The interface is laid out for the real width, but some of it is made for 16:9 and begins at the left edge. Three kinds, each where it is drawn:
//  - a picture of the whole screen (a backdrop, a fade, a shade) is enlarged until it covers the display, its top and bottom cut; one of a part of
//    its height is only made wider;
//  - a video goes to the middle, with black beside it (vk.c);
//  - while the game starts up or loads, a block around the middle of a 16:9 screen (a logo, the loading screens' art) goes to the middle with all that
//    is in it, unless something in it is laid out for the whole display or takes the cursor: the game looks for the cursor where its own data has the
//    button, not where it is drawn. In the world and in the menus such blocks are only frames: what is in them (the reticle) has its right place;
//  - a part drawn to an image of its own first (the curved HUD) gets one as wide as what is in it, which would be cut off at 1920 (the death banner).
// Nothing of the game's own is written.
enum {
    CUI_WIDGET_PARENT = 0x30,
    CUI_INPUT_CONTAINER_VT = 0x196A360,  // c_input_event_container_widget (build 56578)
    CUI_HOLD_BUTTON_VT = 0x19682F0,      // cui::c_hold_button_event_widget
};
static atomic_ullong g_wide_ms;  // when a video in the middle was last drawn
static int near_to(float a, float b) { return fabsf(a - b) < 1.5f; }
static float wide_w169(void) { return (float)d1_render_height() * 16 / 9; }
static float wide_side(void) { return ((float)d1_render_width() - wide_w169()) / 2; }
static int wide_full(float w, float h) { return near_to(h, (float)d1_render_height()) && near_to(w, wide_w169()); }
static u64 cui_vt(u64 w) { u64 vt = 0; memcpy(&vt, (const void*)w, 8); return vt - EB; }
static u64 cui_parent(u64 w) {
    u64 p = 0;
    if (!d1_mem_valid(w + CUI_WIDGET_PARENT, 8)) return 0;
    memcpy(&p, (const void*)(w + CUI_WIDGET_PARENT), 8);
    return p && d1_mem_valid(p, 0xB8) ? p : 0;
}
// Where the game has what this widget is in. Returns how many widgets it is in.
static int wide_origin(u64 widget, float* x, float* y) {
    int n = 0;
    *x = *y = 0;
    for (u64 p = widget; n < 24 && (p = cui_parent(p)) != 0; n++) {
        if (!(*(const u8*)(p + CUI_WIDGET_FLAGS) & 1)) continue;  // a component, without a place
        *x += cui_widget_prop(p, 1);
        *y += cui_widget_prop(p, 2);
    }
    return n;
}
static int wide_takes_cursor(u64 widget) { u64 vt = cui_vt(widget); return vt == CUI_INPUT_CONTAINER_VT || vt == CUI_HOLD_BUTTON_VT; }
// Something in it is to stay where the game has it. left: how many more widgets to look at; when they run out, so is this.
static int wide_holds_fixed(u64 widget, int depth, int* left) {
    if (depth > 16) return 1;
    u64 head = widget + CUI_WIDGET_CHILDS, node = 0;
    memcpy(&node, (const void*)head, 8);
    while (node && node != head) {
        if (--*left < 0) return 1;
        u64 w = node - CUI_WIDGET_NODE;
        if (!d1_mem_valid(w, 0xB8)) return 1;
        if (*(const u8*)(w + CUI_WIDGET_FLAGS) & 1) {
            if (wide_takes_cursor(w) || cui_widget_prop(w, 3) > (wide_w169() + (float)d1_render_width()) / 2) return 1;
            if (wide_holds_fixed(w, depth + 1, left)) return 1;
        }
        memcpy(&node, (const void*)node, 8);
    }
    return 0;
}
static int wide_block(u64 widget, float x, float y, float w, float h) {
    float ax, ay, sw = wide_w169(), sh = (float)d1_render_height();
    if (w < sw / 2 || h < sh / 2 || w > (sw + (float)d1_render_width()) / 2) return 0;
    int video = cui_vt(widget) == CUI_VIDEO_WIDGET_VT, depth = wide_origin(widget, &ax, &ay);
    if (!near_to(ax + x + w / 2, sw / 2) || !near_to(ay + y + h / 2, sh / 2)) return 0;
    if (video) return 1;
    if (!d1_mods_loading()) return 0;
    if (depth < 1 || depth > 2) return 0;  // deeper ones slide about, and pass the middle
    for (u64 p = widget; p; p = cui_parent(p)) if (wide_takes_cursor(p)) return 0;
    int left = 600;
    return !wide_holds_fixed(widget, 0, &left);
}
// It is in something that goes to the middle
static int wide_inside(u64 widget) {
    u64 p = widget;
    for (int i = 0; i < 24 && (p = cui_parent(p)) != 0; i++)
        if ((*(const u8*)(p + CUI_WIDGET_FLAGS) & 1) && wide_block(p, cui_widget_prop(p, 1), cui_widget_prop(p, 2), cui_widget_prop(p, 3), cui_widget_prop(p, 4))) return 1;
    return 0;
}
// A picture of a whole 16:9 screen at the left edge, other than a video
static int wide_covers(u64 widget, float x, float y, float w, float h) {
    float ax, ay;
    if (!wide_full(w, h) || cui_vt(widget) == CUI_VIDEO_WIDGET_VT) return 0;
    wide_origin(widget, &ax, &ay);
    return near_to(ax + x, 0) && near_to(ay + y, 0);
}
static int wide_is_picture(u64 widget) {  // draws itself (0x95C780, 0x9D6F20): enlarged there
    u64 vt = cui_vt(widget);
    return vt == CUI_BITMAP_WIDGET_VT || vt == CUI_CROSSFADE_WIDGET_VT || vt == CUI_CINEMATIC_BITMAP_VT;
}
static void wide_note(u64 widget, float x, float y, float w, float h, const char* what) {  // each large widget once, for what still looks wrong
    static struct { u64 vt; const char* what; s16 w, h; } seen[160];
    static int n;
    if (n == 160 || w > 8192 || h > 8192) return;
    u64 vt = cui_vt(widget);
    for (int i = 0; i < n; i++) if (seen[i].vt == vt && seen[i].what == what && seen[i].w == (s16)w && seen[i].h == (s16)h) return;
    seen[n].vt = vt; seen[n].what = what; seen[n].w = (s16)w; seen[n++].h = (s16)h;
    float ax, ay;
    int depth = wide_origin(widget, &ax, &ay);
    d1_log("[wide] widget eboot+0x%lx at %.0f,%.0f in %.0f,%.0f, %.0fx%.0f, depth %d, alpha %.2f: %s", vt, x, y, ax, ay, w, h, depth, cui_widget_prop(widget, 0), what);
}
// 0x98EF18, every widget: r14 it, xmm2 and xmm3 its place, xmm1 and xmm0 its size
static void on_widget_place(u64* r, float* x) {
    u64 widget = r[2];
    float w = x[1 * 8], h = x[0], px = x[2 * 8], py = x[3 * 8];
    if (!(h >= (float)d1_render_height() / 2 && w >= 300) && !(w >= wide_w169() * 0.9f && h > 0)) return;  // nearly all of them
    const char* what = "stays";
    if (wide_is_picture(widget) && wide_full(w, h)) {
        what = wide_covers(widget, px, py, w, h) ? "covers the display" : what;
    } else if (wide_block(widget, px, py, w, h) && !wide_inside(widget)) {
        what = "to the middle";
        x[2 * 8] = px + wide_side();
    }
    if (cui_vt(widget) == CUI_VIDEO_WIDGET_VT && wide_full(w, h) && cui_widget_prop(widget, 0) > 0.99f && wide_block(widget, px, py, w, h))
        atomic_store_explicit(&g_wide_ms, now_ms(), memory_order_relaxed);
    wide_note(widget, px, py, w, h, what);
}
// 0x95C90C, a picture's own rectangle: r14 the widget, r15 left, right, top, bottom; xmm0 and xmm1 are added to it after
static void on_picture_rect(u64* r, float* x) {
    u64 widget = r[2];
    float w = cui_widget_prop(widget, 3), h = cui_widget_prop(widget, 4);
    if (!near_to(w, wide_w169()) || !wide_is_picture(widget) || cui_vt(widget) == CUI_CINEMATIC_BITMAP_VT) return;
    int band = h < (float)d1_render_height() - 1.5f;
    float ax, ay;
    wide_origin(widget, &ax, &ay);
    if (band ? !near_to(ax + cui_widget_prop(widget, 1), 0) : !wide_covers(widget, cui_widget_prop(widget, 1), cui_widget_prop(widget, 2), w, h)) return;
    float* q = (float*)r[1];
    float s = (float)d1_render_width() / w, up = h * (s - 1) / 2, back = wide_inside(widget) ? wide_side() : 0;
    q[0] = q[0] * s - back; q[1] = q[1] * s - back;
    x[0] *= s;
    if (band) return;
    q[2] = q[2] * s - up;   q[3] = q[3] * s - up;
    x[1 * 8] *= s;
}
// How far to the right what is in a widget goes, from the widget's own left edge. left: as in wide_holds_fixed.
static float wide_extent(u64 widget, float at, int depth, int* left) {
    float far = 0;
    u64 head = widget + CUI_WIDGET_CHILDS, node = 0;
    memcpy(&node, (const void*)head, 8);
    while (depth < 16 && node && node != head && --*left >= 0) {
        u64 w = node - CUI_WIDGET_NODE;
        if (!d1_mem_valid(w, 0xB8)) break;
        if ((*(const u8*)(w + CUI_WIDGET_FLAGS) & 1) && (*(const u8*)(w + CUI_SCREEN_FLAGS) & 3)) {
            float x = at + cui_widget_prop(w, 1);
            far = fmaxf(far, fmaxf(x + cui_widget_prop(w, 3), wide_extent(w, x, depth + 1, left)));
        }
        memcpy(&node, (const void*)node, 8);
    }
    return far;
}
// The width of the image a widget is drawn to first. Only one about as wide as a 16:9 screen, and not past the display's right edge.
static float wide_image(u64 widget, float w, float h) {
    if (w < wide_w169() * 0.9f || w >= (float)d1_render_width() - 1.5f) return w;
    float ax, ay;
    int left = 600;
    wide_origin(widget, &ax, &ay);
    float room = (float)d1_render_width() - ax - cui_widget_prop(widget, 1), to = fminf(wide_extent(widget, 0, 0, &left), room);
    float is = to > w + 1.5f ? ceilf(to) : w;
    wide_note(widget, cui_widget_prop(widget, 1), cui_widget_prop(widget, 2), w, h, is > w ? "its image is made wider" : "its image stays");
    return is;
}
static void wide_image_at(u64 widget, u64 width, u64 height) {
    float w, h;
    memcpy(&w, (const void*)width, 4);
    memcpy(&h, (const void*)height, 4);
    w = wide_image(widget, w, h);
    memcpy((void*)width, &w, 4);
}
// 0x98BC1D, a container with a transformation: rbx it, r13b whether it has an image; the width at rbp-0xC4, the height at rbp-0xC8 (both the function's own)
static void on_transform_image(u64* r, float* x) {
    (void)x;
    if (r[3] & 0xFF) wide_image_at(r[12], r[11] - 0xC4, r[11] - 0xC8);
}
// 0x98F2EB, every widget: r14 it, [rbp-0x1C4] whether it has an image, [rbp-0x1A0] the width, [rbp-0x1B4] the height
static void on_widget_image(u64* r, float* x) {
    (void)x;
    if (*(const u8*)(r[11] - 0x1C4)) wide_image_at(r[2], r[11] - 0x1A0, r[11] - 0x1B4);
}
// 0x9D70EA, a picture behind a scene's figures, which places its corners itself: r12 the widget, xmm1 and xmm5 across, xmm4 and xmm2 down
static void on_cinematic_rect(u64* r, float* x) {
    u64 widget = r[4];
    float *l = &x[1 * 8], *rt = &x[5 * 8], *t = &x[4 * 8], *b = &x[2 * 8];
    float w = fabsf(*rt - *l), h = fabsf(*b - *t);
    if (!wide_covers(widget, fminf(*l, *rt), fminf(*t, *b), w, h)) return;
    float s = (float)d1_render_width() / w, up = h * (s - 1) / 2;
    *l *= s; *rt *= s;
    *t = *t * s - up; *b = *b * s - up;
}
// A menu's layers are somewhat wider than a 16:9 screen and slide against the cursor: at centre + cursor * (display - layer) / 2, the centre being
// (display - layer) / 2 (0x98E510). On a wider display a layer is the narrower one: it slid with the cursor, and the orbit's Launch button away from it.
// These two are put right in the game's own sum, so what a layer holds is where the game looks for it under the cursor.
// Its page is laid out for the whole display (the orbit's, 2330 wide in a layer of 2016): a row that begins near its left edge and is as wide
static int wide_page(u64 widget, float at, int depth, int* left) {
    u64 head = widget + CUI_WIDGET_CHILDS, node = 0;
    memcpy(&node, (const void*)head, 8);
    while (depth < 8 && node && node != head && --*left >= 0) {
        u64 w = node - CUI_WIDGET_NODE;
        if (!d1_mem_valid(w, 0xB8)) break;
        if (*(const u8*)(w + CUI_WIDGET_FLAGS) & 1) {
            float x = at + cui_widget_prop(w, 1), ww = cui_widget_prop(w, 3);
            if (x >= 0 && x < (float)d1_render_width() / 10 && ww > (wide_w169() + (float)d1_render_width()) / 2 && ww <= (float)d1_render_width()) return 1;
            if (wide_page(w, x, depth + 1, left)) return 1;
        }
        memcpy(&node, (const void*)node, 8);
    }
    return 0;
}
static int wide_is_page(u64 layer, float w) {
    int left = 600;
    return w > wide_w169() + 1.5f && w < (float)d1_render_width() && wide_page(layer, 0, 0, &left);
}
static float wide_layer_centre(u64 layer, float w) {
    return ((wide_is_page(layer, w) ? wide_w169() : (float)d1_render_width()) - w) / 2;
}
// How far it slides with the cursor at the right edge; less than 0 is to the left
static float wide_layer_slide(u64 layer, float w) {
    float sw = wide_w169(), dw = (float)d1_render_width();
    if (w >= dw) return (dw - w) / 2;
    if (w <= sw || wide_is_page(layer, w)) return (sw - w) / 2;
    return -fminf(w - sw, dw - w) / 2;  // not past the display's edge
}
// 0x98E6B2 and 0x98E88F: r12 the layer, r13 its settings (+0xC: how the cursor slides it, or -1), [rbp-0xA0] (display - layer) / 2, read next
static void on_layer_centre(u64* r, float* x) {
    (void)x;
    u32 slides;
    memcpy(&slides, (const void*)(r[3] + 0xC), 4);
    float c = wide_layer_centre(r[4], cui_widget_prop(r[4], 3));
    if (slides != ~0u) memcpy((void*)(r[11] - 0xA0), &c, 4);
}
static void on_layer_slide(u64* r, float* x) {
    (void)x;
    float w = cui_widget_prop(r[4], 3), s = wide_layer_slide(r[4], w);
    memcpy((void*)(r[11] - 0xA0), &s, 4);
    if (w > 0) wide_note(r[4], cui_widget_prop(r[4], 1), cui_widget_prop(r[4], 2), w, cui_widget_prop(r[4], 4), wide_is_page(r[4], w) ? "slides, a page as wide as the display" : "slides");
}
// The sides of the display are to be black: a video is in the middle
int d1_mouse_wide_sides(void) {
    u64 t = atomic_load_explicit(&g_wide_ms, memory_order_relaxed);
    return t && now_ms() - t < 150;
}

static void on_cui_update(u64* r, float* x) {
    (void)x;
    u64 mgr = r[1]; // r15 = CUI manager singleton
    u64 top = cui_top_input_screen(mgr);
    D1MouseUiMode mode = cui_classify_ui(mgr);
    int empty_infusion = 0;
    if (mode == D1_UI_MODE_CURSOR && top) {
        u64 inf_box = cui_find_empty_infusion_box(top);
        if (inf_box) {
            cui_update_modal_buttons(top, inf_box, D1_UI_MODE_MODAL, 0);
            pthread_mutex_lock(&g_modal_mu);
            int nb = g_modal_nbtns;
            pthread_mutex_unlock(&g_modal_mu);
            if (nb >= 1) {
                empty_infusion = 1;
                mode = D1_UI_MODE_MODAL;
                cui_update_modal_buttons(top, inf_box, D1_UI_MODE_MODAL, 1);
            } else {
                cui_update_modal_buttons(0, 0, D1_UI_MODE_CURSOR, 0);
            }
        } else {
            cui_update_modal_buttons(0, 0, D1_UI_MODE_CURSOR, 0);
        }
    } else if (mode == D1_UI_MODE_PROMPT && top) {
        if (cui_video_playing() || cui_screen_is_cinematic(top)) {
            // Never promote a cinematic/video screen to D1_UI_MODE_MODAL (no modal pointer or hover box).
            cui_update_modal_buttons(0, 0, D1_UI_MODE_PROMPT, 0);
        } else {
            // Probe quietly (allow_log = 0) so standalone prompts never spam the log; if >= 2 distinct
            // clickable buttons exist (e.g. first-boot Confirm+Cancel), promote to D1_UI_MODE_MODAL.
            cui_update_modal_buttons(top, 0, D1_UI_MODE_MODAL, 0);
            pthread_mutex_lock(&g_modal_mu);
            int nb = g_modal_nbtns;
            pthread_mutex_unlock(&g_modal_mu);
            if (nb >= 2) {
                mode = D1_UI_MODE_MODAL;
                cui_update_modal_buttons(top, 0, D1_UI_MODE_MODAL, 1);
            } else {
                cui_update_modal_buttons(0, 0, D1_UI_MODE_PROMPT, 0);
            }
        }
    } else {
        cui_update_modal_buttons(top, 0, mode, 1);
    }

    if (empty_infusion && g_set.mouse &&
        d1_input_active_device() != D1_INPUT_DEV_GAMEPAD) {
        cui_hide_modal_cursor(mgr, top);
    } else {
        cui_restore_hidden_modal_cursor(mgr);
    }

    refresh_ctrl_layout_flag(mgr, top);
    u32 type = ~0u;
    if (top && d1_mem_valid(top + CUI_SCREEN_TYPE, 4)) memcpy(&type, (const void*)(top + CUI_SCREEN_TYPE), 4);
    // for a screen that keys and mouse can't close: what it is and how its input is read
    static int told;
    if (atomic_exchange_explicit(&g_cui_top_type, (int)type, memory_order_relaxed) != (int)type && top && mode != D1_UI_MODE_CURSOR && told < 64 && ++told)
        d1_log("[input] a screen of class %u without a cursor takes input (menu mode %d)", type, (int)mode);
    atomic_store_explicit(&g_cui_ui_mode, (int)mode, memory_order_relaxed);
    __atomic_store_n(&g_cui_ms, now_ms(), __ATOMIC_RELAXED);
    if (mode == D1_UI_MODE_MODAL || mode == D1_UI_MODE_PROMPT)
        clear_motion();
    d1_abilities_frame(mgr);
    d1_camera_frame(mgr);
    d1_sprint_frame();
    d1_sparrow_frame();
    d1_travel_frame();
}

static void on_cursor(u64* r, float* x) {
    (void)x;
    u64 root = r[1];  // r15 (regs: rflags, r15, r14, r13, ...)
    if (root && root == g_hidden_modal_screen) {
        clear_motion();
        return;
    }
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
    pthread_mutex_unlock(&g_mm);
    if (!d1_mem_valid(root + 0x350, 8)) return;
    float* xy = (float*)(root + 0x350);
    float cw = cui_widget_prop(root, 3);
    float ch = cui_widget_prop(root, 4);
    // No size of its own: the menu is as large as what the game renders
    if (!(ch >= 100.0f && ch <= 8192.0f)) ch = (float)d1_render_height();
    if (!(cw >= 100.0f && cw <= 8192.0f)) cw = (float)d1_render_width();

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
static void kbm_gameplay_update(void) {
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
static void on_kbm_gameplay_update(u64* r, float* x) {
    (void)r; (void)x;
    kbm_gameplay_update();
    if (d1_mouse_ui_mode() == D1_UI_MODE_NONE) d1_play_input(EB + VA_PLAYER0_INPUT);  // a controller's buttons too
}

// A Super's own weapon is the fourth of the Guardian's weapon holder (0 to 2: primary, special, heavy, so a sword is the third):
// 12 bytes each from +0x1F4, the handle and then 1 while it is in hand. The hook's function has the holder's data at [rbp-0x148].
static int super_weapon_in_hand(u64 rbp) {
    u64 data = 0;
    u32 slot[2] = {0xFFFFFFFFu, 0};
    if (rbp) memcpy(&data, (const void*)(rbp - 0x148), 8);
    if (data && d1_mem_valid(data + 0x218, sizeof slot)) memcpy(slot, (const void*)(data + 0x218), sizeof slot);
    return slot[0] != 0xFFFFFFFFu && slot[1] == 1;
}

// 0x746A81: return value packer of 0x746830 (live gameplay action-binding table selector).
// Captures the live 16-bit context mask (bx: 0x01 on-foot, 0x02..0x20 seated vehicle, 0x80 sword/relic)
// so KBM vehicle/Sparrow and sword/relic controls follow Destiny 1's own live mode cleanly. Forces
// canonical Default layout (r12 = 1) and swap_l1l2 = 0 (al = 0) ONLY when KBM is active, preserving
// vehicle/sparrow/turret context flags (bx). Controller and initial NONE states leave the player's
// chosen PS4 Controller Button Layout and Swap L1/L2 setting unmodified.
static void on_gameplay_layout_flags(u64* r, float* x) {
    (void)x;
    int ctx = (int)(r[12] & 0xFFFFu);
    int prev = atomic_exchange_explicit(&g_vehicle_ctx, ctx, memory_order_relaxed);
    atomic_store_explicit(&g_vehicle_ctx_ms, now_ms(), memory_order_relaxed);
    int hammer = (ctx & D1_SWORD_CTX_MASK) && d1_abilities_sunbreaker() && super_weapon_in_hand(r[11]);
    if (atomic_exchange_explicit(&g_hammer, hammer, memory_order_relaxed) != hammer && hammer) d1_log("[input] the hammer is out: Fire throws it");
    // Log transitions of gameplay control context (masking out 0x0040 social and 0x0100 UI bits).
    int prev_mode = prev & ~0x0140;
    int cur_mode = ctx & ~0x0140;
    if (cur_mode != prev_mode) {
        const char* kind = (cur_mode & D1_VEH_CTX_MASK) ? "vehicle"
                         : (cur_mode & D1_SWORD_CTX_MASK) ? "sword/melee"
                         : "on foot";
        d1_log("[input] control context 0x%04x -> 0x%04x (%s)", prev_mode, cur_mode, kind);
    }
    if (d1_input_active_device() != D1_INPUT_DEV_KBM) return;
    r[4] = 1ull;          // r12 = 1 << 0 (Default canonical action table)
    r[15] &= ~0xFFull;    // al = 0 (Swap L1/L2 & R1/R2 off for KBM)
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
    int aiming = !d1_mouse_in_vehicle() && !d1_mouse_in_sword() && (((const u8*)r13)[2] != 0);
    tl_lp.zoom_frame = rbp;

    // Drain Stage 1 counts and book Stage 2 in-flight angles atomically under g_mm so Phase 4
    // late-latch never observes a gap or double-count between Stage 1 and Stage 2.
    pthread_mutex_lock(&g_mm);
    g_mouse_generation++;
    float dx = g_dx, dy = g_dy;
    g_dx = g_dy = 0.0f;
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

// 0x921B07: neutralize content pitch target and auto-look-centering latch for player 0 under KBM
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

// 0x921F6F: neutralize soft pitch-limit spring rate for player 0 under KBM (hard clamp intact)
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
static int g_film_own = 1;  // D1_FILM_FOV=0: the player's number in films too, as before (for A/B)
static struct { int on; float fov, pos[3], fwd[3]; u64 back_ms; } g_film;  // the film camera's last view; when the player's opens again
static const u8 k_jne[2] = {0x75, 0x2B}, k_nops[2] = {0x90, 0x90};
static int g_jne_nopped;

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

static void fov_jne(int nop) {
#ifdef __APPLE__
    __atomic_store_n(&g_jne_nopped, nop, __ATOMIC_RELAXED);  // read at the jump (d1m_jne_off)
    return;
#endif
    u8* at = (u8*)(EB + 0x8F0308);
    if (nop && !g_jne_nopped && !memcmp(at, k_jne, 2)) { d1_code_poke((u64)at, k_nops, 2); g_jne_nopped = 1; }
    if (!nop && g_jne_nopped) { d1_code_poke((u64)at, k_jne, 2); g_jne_nopped = 0; }
}

// The view is the film camera's: c_cinematic_camera, in the director at +0x10 (the game asks its kind the same way at 0x8E39F0).
// That camera takes the field of view from the scene's keys, 2 atan(film width / 2 focal lengths), and flags it at every update
// as a first-person camera does (0x8E07E0), so the flag alone doesn't tell them apart.
static int film_camera(void) {
    u64 director, kind;
    memcpy(&director, (const void*)(EB + 0x273C150), 8);
    if (!d1_mem_valid(director + 0x10, 8)) return 0;
    memcpy(&kind, (const void*)(director + 0x10), 8);
    return kind == EB + 0x1949DF0;
}

// An in-engine film is the view: Esc skips it (circle), though no screen may be up for d1_mouse_ui_mode to tell.
int d1_mouse_film(void) {
    return g_cui_ok && d1_mem_valid(EB + 0x273C150, 8) && film_camera();
}

// One signal for "a cinematic plays" (d1upscale.c skips its temporal work while it is up):
//   - a pre-rendered Sofdec2 video is queued or playing (cui_video_playing, 0x33e150);
//   - an in-engine film runs (the cinematic director at EB+0x273C150 holds the
//     c_cinematic_camera, as the game's 0x8E39F0 asks);
//   - the top CUI screen carries a cinematic component (the skip handler, the overlay data or a
//     video widget). The film camera may stay after the film, and the screen may linger a frame:
//     a leftover only costs the upscaling for a moment.
int d1_cinematic_playing(void) {
    if (cui_video_playing() || film_camera()) return 1;
    u64 top = cui_top_input_screen(cui_mgr_live());
    return top && cui_screen_is_cinematic(top);
}

// The first view after a film. When it goes on from where the film left it, the field of view opens from the film's to the
// player's in half a second; after a cut it is the player's at once.
static void film_over(u64 cam) {
    float pos[3], fwd[3], far2 = 0, dot = 0;
    memcpy(pos, (const void*)(cam + 0x768), 12);
    memcpy(fwd, (const void*)(cam + 0x494), 12);
    for (int i = 0; i < 3; i++) {
        far2 += (pos[i] - g_film.pos[i]) * (pos[i] - g_film.pos[i]);
        dot += fwd[i] * g_film.fwd[i];
    }
    int goes_on = far2 < 0.25f && dot > 0.9f;
    g_film.on = 0;
    g_film.back_ms = goes_on ? now_ms() : 0;
    d1_log("[fov] the film is over: back to the player's %.0f degrees%s", g_set.fov, goes_on ? ", opening from the film's" : "");
}

// Before the game asks its cameras (0x8E3290; on_fov comes right after). One without a field of view of its own, a Sparrow's or a
// super's (c_following_camera, 0x8EA56D), takes the default. While our override is in, that is our last number, zoom of a scope
// included, and the ride kept it to its end. So the override is out while the game asks.
static void on_cameras(u64* r, float* x) {
    (void)r; (void)x;
    if (g_jne_nopped) *(float*)(EB + 0x18DCA70) = -1;
}

static void on_fov_own(u64* r) {
    float custom = g_set.fov;
    float* slot = (float*)(EB + 0x18DCA70);
    u64 r13 = r[3], view;
    int film = custom > 0 && g_film_own && film_camera();
    if (custom <= 0 || film) {
        // the game's own code and value, as on the console
        if (g_jne_nopped) { fov_jne(0); *slot = -1; g_last_written = -1; g_last_ratio = 1; }
        g_unflagged = 10;  // a camera without the flag that comes next has the game's own from its first view
        if (film) {
            memcpy(&g_film.fov, (const void*)(r13 + 0x794), 4);
            memcpy(g_film.pos, (const void*)(r13 + 0x768), 12);
            memcpy(g_film.fwd, (const void*)(r13 + 0x494), 12);
            if (!g_film.on) d1_log("[fov] a film: its own field of view, %.1f degrees at the start (the player's is %.0f)", g_film.fov * 57.29578f, custom);
        }
        g_film.on = film;
        g_film.back_ms = 0;
        return;
    }
    fov_jne(1);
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
        if (g_film.on) film_over(r13);
        if (g_film.back_ms) {
            float t = (float)(now_ms() - g_film.back_ms) / 500.0f, from = g_film.fov * 57.29578f;
            if (t < 1) custom = from + (custom - from) * t * t * (3 - 2 * t);
            else g_film.back_ms = 0;
        }
    } else if (++g_unflagged >= 10) {
        // a camera that leaves the field of view to the game (character creation): the game's own FOV
        g_last_ratio = 1;
        g_last_written = -1;
        *slot = -1;
        return;
    }
    g_last_ratio = ratio;
    g_last_written = custom * ratio * 0.017453292f;
    *slot = custom * ratio;
}

// 0x814BA0(view, ...) sets the frame's views up: view + 0x100 is 0 with the weapon in the player's hands, 2 behind its sights.
static void on_view(u64* r, float* x) {
    (void)x;
    if (d1_camera_away()) *(u32*)(uintptr_t)(r[9] + 0x100) = 1;
}

// The field of view seen through a mod's zoom, from the one the view would have without.
static void zoom_fov(u64 r13, float* fov) {
    static float base, written;  // degrees across
    float zoom = d1_play_zoom(), own = *(float*)(EB + 0x18DCA70);
    u64 view;
    if (zoom == 1) { written = 0; return; }
    if (*fov > 0) base = *fov;
    else if (own > 0) base = own;
    else {  // the game's own: the view has it, or what this wrote there last frame
        memcpy(&view, (void*)(r13 + 8), 8);
        if (!view || !d1_mem_valid(view, 0x34)) return;
        float v = *(float*)(view + 0x30) * 57.29578f;
        if (!(v > 1 && v < 170)) return;
        if (fabsf(v - written) > 0.01f) base = v;
    }
    written = *fov = 2 * atanf(tanf(base * 0.5f * 0.017453292f) / zoom) * 57.29578f;
}

static void on_fov(u64* r, float* x) {
    (void)x;
    float fov = 0;
    on_fov_own(r);
    d1_camera_apply(r[3], d1_detour_stack(r), &fov);
    d1_play_tilt(r[3]);
    zoom_fov(r[3], &fov);
    if (!(fov > 0)) return;
    fov_jne(1);
    *(float*)(EB + 0x18DCA70) = fov;
    g_last_written = fov * 0.017453292f;  // so that the next frame doesn't take it for the game's
}

void d1_mouse_install(void) {
    static const u8 s_cui[11]     = {0x41, 0xC7, 0x87, 0xEC, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    static const u8 s_kbm_sv[7]   = {0x31, 0xDB, 0x88, 0xC1, 0x4C, 0x89, 0xE0};
    static const u8 s_kbm_gp[7]   = {0x48, 0x81, 0xC4, 0xC8, 0x00, 0x00, 0x00};
    static const u8 s_gp_lay[7]   = {0x0F, 0xB7, 0xCB, 0x48, 0xC1, 0xE1, 0x10};
    static const u8 s_cursor[7]   = {0x41, 0x8B, 0x9F, 0x10, 0x02, 0x00, 0x00};
    static const u8 s_look[7]     = {0x48, 0x89, 0x9D, 0xE0, 0xFC, 0xFF, 0xFF};
    static const u8 s_restore[10] = {0x4D, 0x89, 0xF5, 0x4C, 0x89, 0xBD, 0xF8, 0xFC, 0xFF, 0xFF};
    static const u8 s_zoom[5]     = {0xC5, 0xF2, 0x59, 0x4D, 0xC8};
    static const u8 s_assist[9]   = {0xC5, 0xF8, 0x57, 0xC0, 0xC5, 0xFA, 0x10, 0x4D, 0xA8};
    static const u8 s_recoil[6]   = {0xC4, 0xC1, 0x7A, 0x10, 0x47, 0x18};
    static const u8 s_recenter[12]= {0xC5, 0xF8, 0x57, 0xC0, 0xC5, 0xFA, 0x10, 0x8D, 0x80, 0xFD, 0xFF, 0xFF};
    static const u8 s_spring[8]   = {0xC5, 0xFA, 0x10, 0x9D, 0xA0, 0xFD, 0xFF, 0xFF};
    static const u8 s_fov[8]      = {0x49, 0x8B, 0x45, 0x08, 0xF6, 0x40, 0x01, 0x80};
    static const u8 s_cameras[11] = {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56, 0x53, 0x48, 0x83, 0xEC, 0x20};
    static const u8 s_set_vis[12] = {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54};

    const char* film_fov = getenv("D1_FILM_FOV");
    g_film_own = !(film_fov && *film_fov == '0');

    int u = d1_detour(0x980635, s_cui, 11, on_cui_update);
    int ks = d1_detour(0x927060, s_kbm_sv, 7, on_kbm_save_latch);
    int kg = d1_detour(0x928504, s_kbm_gp, 7, on_kbm_gameplay_update);
    int gpl = d1_detour(0x746A81, s_gp_lay, 7, on_gameplay_layout_flags);
    int c = d1_detour(0x985D00, s_cursor, 7, on_cursor);
    g_cui_ok = u;
    if (d1_render_width() * 9 > d1_render_height() * 16) {
        static const u8 s_place[7] = {0x41, 0x8B, 0x86, 0xA8, 0x00, 0x00, 0x00};                                        // mov eax,[r14+0xA8]
        static const u8 s_rect[8] = {0x4C, 0x89, 0xFF, 0x48, 0x83, 0xC4, 0x18, 0x5B};                                   // mov rdi,r15; add rsp,0x18; pop rbx
        static const u8 s_cine[12] = {0xC5, 0xF0, 0x14, 0xDC, 0xC5, 0xF8, 0x29, 0x9D, 0x60, 0xFF, 0xFF, 0xFF};          // vunpcklps xmm3,xmm1,xmm4; vmovaps [rbp-0xA0],xmm3
        int wp = d1_detour(0x98EF18, s_place, 7, on_widget_place), wr = d1_detour(0x95C90C, s_rect, 8, on_picture_rect);
        int wc = d1_detour(0x9D70EA, s_cine, 12, on_cinematic_rect);
        static const u8 s_timg[7] = {0x48, 0x8D, 0xB3, 0x20, 0x01, 0x00, 0x00};                                         // lea rsi,[rbx+0x120]
        static const u8 s_wimg[7] = {0x80, 0xBD, 0x3C, 0xFE, 0xFF, 0xFF, 0x00};                                         // cmp byte [rbp-0x1C4],0
        int wi = d1_detour(0x98BC1D, s_timg, 7, on_transform_image) + d1_detour(0x98F2EB, s_wimg, 7, on_widget_image);
        static const u8 s_lctr[8] = {0xC5, 0xF9, 0x6F, 0x8D, 0x60, 0xFF, 0xFF, 0xFF};                                   // vmovdqa xmm1,[rbp-0xA0]
        static const u8 s_lsld[8] = {0xC5, 0xF8, 0x28, 0x85, 0x60, 0xFF, 0xFF, 0xFF};                                   // vmovaps xmm0,[rbp-0xA0]
        int wl = d1_detour(0x98E6B2, s_lctr, 8, on_layer_centre) + d1_detour(0x98E88F, s_lsld, 8, on_layer_slide);
        d1_log("[wide] 16:9 parts of the interface: blocks and videos %d, pictures %d, backdrops %d, images %d of 2, layers %d of 2 (0: unexpected code, they stay as they are)",
               wp, wr, wc, wi, wl);
    }
    g_cui_vis_ok = d1_module_by_addr(EB + 0x98D150ull) &&
                   memcmp((const void*)(EB + 0x98D150ull), s_set_vis, sizeof s_set_vis) == 0;
    g_cui_set_visible_fn = g_cui_vis_ok ? cui_set_visible_eboot : NULL;
    g_kbm_gp_ok = kg && gpl;
    static const u8 s_view[13] = {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53};
    d1_detour(0x814BA0, s_view, sizeof s_view, on_view);
    g_fov_ok = !memcmp((void*)(EB + 0x8F0308), k_jne, 2) && d1_detour(0x8E3290, s_cameras, 11, on_cameras) &&
               d1_detour(0x8F0300, s_fov, 8, on_fov);
#ifdef __APPLE__
    if (g_fov_ok) d1m_jne_off(EB + 0x8F0308, &g_jne_nopped);
#endif
    int l = d1_detour(0x91C7DC, s_look, 7, on_look);
    int r = d1_detour(0x91D447, s_restore, 10, on_restore_look);
    int z = d1_detour(0x91D540, s_zoom, 5, on_zoom_scale);
    int a = d1_detour(0x91D7DE, s_assist, 9, on_assist);
    int rc = d1_detour(0x91C6B7, s_recoil, 6, on_recoil_offset);
    int rn = d1_detour(0x921B07, s_recenter, 12, on_recenter);
    int sp = d1_detour(0x921F6F, s_spring, 8, on_pitch_spring);
    g_installed = c && l;
    g_native_look_ok = l && r;
    d1_log("[mouse] menu cursor %s (CUI focus %s, kbm-gp %d/%d/%d), native KBM look %s (restore %d zoom %d assist %d recoil %d recenter %d spring %d), custom FOV %s",
           c ? "on" : "NOT FOUND", u ? "on" : "off", ks, kg, gpl,
           g_native_look_ok ? "on (1:1, sprint-free)" : "fallback",
           r, z, a, rc, rn, sp, g_fov_ok ? "available" : "NOT FOUND");
}
int d1_fov_available(void) { return g_fov_ok; }
