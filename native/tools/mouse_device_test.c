// SPDX-License-Identifier: GPL-2.0-or-later
// Verify explicit active-input-device state (KBM vs GAMEPAD, hysteresis, no wall-clock decay),
// CUI focus gating and clickable modal popups, direct KBM action slots with 30 Hz wheel edge
// queuing, gameplay layout immunity, and Button Layout detection in d1mouse.c.
#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#include "../src/d1mouse.c"
static int game_loading;
int d1_mods_loading(void) { return game_loading; }

D1Settings g_set = {.mouse = 1, .look_sens = 1.0f, .ads_mult = 1.0f, .cursor_sens = 1.0f};
static D1KbmGameplayState g_test_kbm;
void d1_kbm_get(D1KbmGameplayState* out) { *out = g_test_kbm; }
void d1_log(const char* fmt, ...) { (void)fmt; }
static int render_h = 1080;
int d1_render_height(void) { return render_h; }
static int render_w;
int d1_render_width(void) { return render_w ? render_w : render_h * 16 / 9; }
int d1_abilities_sunbreaker(void) { return 0; }
int d1_interp_enabled(void) { return 1; }
int d1_mem_valid(u64 addr, u64 len) { return addr >= 0x10000 && len != 0; }
void d1_abilities_frame(u64 mgr) { (void)mgr; }  // tools/abilities_test.c
void d1_sprint_frame(void) {}                    // tools/sprint_test.c
void d1_sparrow_frame(void) {}
void d1_camera_frame(u64 mgr) { (void)mgr; }
int d1_camera_away(void) { return 0; }
void d1_camera_apply(u64 camera, u8* stack, float* fov) { (void)camera, (void)stack, (void)fov; }
u8* d1_detour_stack(u64* regs) { return (u8*)regs; }
void d1_play_input(u64 slots) { (void)slots; }
float d1_play_zoom(void) { return 1; }
void d1_play_tilt(u64 camera) { (void)camera; }
int d1_camera_is_free(void) { return 0; }
void d1_camera_turn(float dx, float dy) { (void)dx; (void)dy; }
void d1_camera_behind(int on, float distance, float up) { (void)on; (void)distance; (void)up; }
void d1_travel_frame(void) {}                    // tools/travel_test.c
void d1_code_poke(u64 addr, const void* bytes, u32 n) { (void)addr; (void)bytes; (void)n; }
int d1_detour(u64 va, const u8* span, u32 len, void (*cb)(u64* regs, float* xmm)) {
    (void)va; (void)span; (void)len; (void)cb; return 0;
}

static u64 g_test_vis_widget;
static int g_test_vis_state = -1;
static void test_set_visible_cb(u64 widget, int visible) {
    g_test_vis_widget = widget;
    g_test_vis_state = visible;
}

static void force_dev(D1InputDevice dev) {
    atomic_store_explicit(&g_dev_switch_ms, 0, memory_order_relaxed);
    d1_input_note_device(dev);
}

static void test_active_device(void) {
    // Map synthetic eboot data pages for VA_LOOK_STATE_PTR (0x273EB28) and VA_PLAYER0_INPUT (0x273EFE0).
    u64 data_page = (EB + VA_LOOK_STATE_PTR) & ~0xFFFull;
    void* p = mmap((void*)data_page, 8192, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    assert(p == (void*)data_page);

    _Alignas(16) u8 look_state[0x200];
    memset(look_state, 0, sizeof look_state);
    u64 ls_addr = (u64)(uintptr_t)look_state;
    memcpy((void*)(EB + VA_LOOK_STATE_PTR), &ls_addr, 8);

    // Synthetic stack frame for on_assist / on_recenter / on_pitch_spring.
    _Alignas(16) u8 stack[0x500];
    memset(stack, 0, sizeof stack);
    u64 rbp = (u64)(uintptr_t)(stack + 0x400);
    u64 p0_in = EB + VA_PLAYER0_INPUT;
    memcpy((void*)(rbp - 0x348), &p0_in, 8);
    u64 zero64 = 0;
    memcpy((void*)(rbp - 0x248), &zero64, 8);

    u64 regs_assist[16] = {0};
    regs_assist[11] = rbp;

    u64 regs_recenter[16] = {0};
    regs_recenter[2] = ls_addr;  // r14
    regs_recenter[3] = 0;        // r13
    regs_recenter[11] = rbp;

    u64 regs_spring[16] = {0};
    regs_spring[2] = ls_addr;                     // r14
    regs_spring[3] = ls_addr + LOOK_PITCH_OFFSET; // r13
    regs_spring[11] = rbp;

    float xmm[128] = {0};

    // 1. Initial NONE state: controller assist, recenter, and pitch spring stay untouched.
    assert(d1_input_active_device() == D1_INPUT_DEV_NONE);
    float a0 = 0.75f, a1 = 0.5f, rec = 0.25f, spr = 0.6f;
    memcpy((void*)(rbp - 0x58), &a0, 4);
    memcpy((void*)(rbp - 0x54), &a1, 4);
    memcpy((void*)(rbp - 0x280), &rec, 4);
    look_state[LOOK_RECENTER_OFF] = 1;
    memcpy((void*)(rbp - 0x260), &spr, 4);
    on_assist(regs_assist, xmm);
    on_recenter(regs_recenter, xmm);
    on_pitch_spring(regs_spring, xmm);
    assert(*(float*)(rbp - 0x58) == 0.75f && *(float*)(rbp - 0x54) == 0.5f);
    assert(*(float*)(rbp - 0x280) == 0.25f && look_state[LOOK_RECENTER_OFF] == 1);
    assert(*(float*)(rbp - 0x260) == 0.6f);

    // 2. Switching active device to KBM (deliberate input; raw 1-count d1_mouse_add desk bump does
    //    NOT flip active device by itself): even with tl_lp.mouse_pass == 0 (mouse held completely
    //    still, zero wall-clock expiry), assist/recenter/spring remain suppressed.
    d1_mouse_add(1.0f, 0.0f);
    assert(d1_input_active_device() == D1_INPUT_DEV_NONE);
    d1_input_note_device(D1_INPUT_DEV_KBM);
    assert(d1_input_active_device() == D1_INPUT_DEV_KBM);
    tl_lp.mouse_pass = 0;
    on_assist(regs_assist, xmm);
    on_recenter(regs_recenter, xmm);
    on_pitch_spring(regs_spring, xmm);
    assert(*(float*)(rbp - 0x58) == 0.0f && *(float*)(rbp - 0x54) == 0.0f);
    assert(*(float*)(rbp - 0x280) == 0.0f && look_state[LOOK_RECENTER_OFF] == 0);
    assert(*(float*)(rbp - 0x260) == 0.0f);

    // 3. Gamepad input switches active device to GAMEPAD; assist/recenter/spring re-engage immediately.
    d1_input_note_device(D1_INPUT_DEV_GAMEPAD);
    assert(d1_input_active_device() == D1_INPUT_DEV_GAMEPAD);
    memcpy((void*)(rbp - 0x58), &a0, 4);
    memcpy((void*)(rbp - 0x54), &a1, 4);
    memcpy((void*)(rbp - 0x280), &rec, 4);
    look_state[LOOK_RECENTER_OFF] = 1;
    memcpy((void*)(rbp - 0x260), &spr, 4);
    on_assist(regs_assist, xmm);
    on_recenter(regs_recenter, xmm);
    on_pitch_spring(regs_spring, xmm);
    assert(*(float*)(rbp - 0x58) == 0.75f && *(float*)(rbp - 0x54) == 0.5f);
    assert(*(float*)(rbp - 0x280) == 0.25f && look_state[LOOK_RECENTER_OFF] == 1);
    assert(*(float*)(rbp - 0x260) == 0.6f);

    // 4. Keyboard input switches back to KBM even without mouse motion.
    d1_input_note_device(D1_INPUT_DEV_KBM);
    assert(d1_input_active_device() == D1_INPUT_DEV_KBM);
    on_assist(regs_assist, xmm);
    on_recenter(regs_recenter, xmm);
    on_pitch_spring(regs_spring, xmm);
    assert(*(float*)(rbp - 0x58) == 0.0f && *(float*)(rbp - 0x280) == 0.0f && *(float*)(rbp - 0x260) == 0.0f);

    // 5. Menu open suppresses recenter/spring overrides while keeping device state intact.
    g_installed = 1;
    g_cursor_ms = now_ms();
    memcpy((void*)(rbp - 0x280), &rec, 4);
    look_state[LOOK_RECENTER_OFF] = 1;
    on_recenter(regs_recenter, xmm);
    assert(*(float*)(rbp - 0x280) == 0.25f && look_state[LOOK_RECENTER_OFF] == 1);
    assert(d1_input_active_device() == D1_INPUT_DEV_KBM);
    g_cursor_ms = 0;

    // 6. Simultaneous rapid ping-pong within < 250 ms is damped under live g_installed=1.
    force_dev(D1_INPUT_DEV_GAMEPAD);
    d1_input_note_device(D1_INPUT_DEV_KBM);
    assert(d1_input_active_device() == D1_INPUT_DEV_GAMEPAD);
    force_dev(D1_INPUT_DEV_KBM);
    assert(d1_input_active_device() == D1_INPUT_DEV_KBM);
}

static void cui_list_init(u64 head) {
    memcpy((void*)head, &head, 8);
    memcpy((void*)(head + 8), &head, 8);
}

static void cui_list_push_top(u64 head, u64 screen) {
    u64 node = screen + CUI_SCREEN_NODE;
    u64 old_prev = 0;
    memcpy(&old_prev, (void*)(head + 8), 8);
    memcpy((void*)node, &head, 8);
    memcpy((void*)(node + 8), &old_prev, 8);
    memcpy((void*)old_prev, &node, 8);
    memcpy((void*)(head + 8), &node, 8);
}

static void test_cui_focus_and_modals(void) {
    // Map synthetic CUI manager singleton pages covering VA_CUI_MGR (0x2757090) and VA_CUI_INIT (0x2757990).
    u64 cui_page = (EB + VA_CUI_MGR) & ~0xFFFull;
    void* p = mmap((void*)cui_page, 8192, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    assert(p == (void*)cui_page);
    u64 vp_page = (EB + VA_VIDEO_PLAYER) & ~0xFFFull;
    void* vpp = mmap((void*)vp_page, 8192, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    assert(vpp == (void*)vp_page);
    *(u32*)(EB + VA_VIDEO_PLAYER) = 0x811c9dc5u; // NUE dismiss inactive initially

    u64 cri_page = (EB + VA_VIDEO_CRI_ACTIVE) & ~0xFFFull;
    void* crip = mmap((void*)cri_page, 4096, PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    assert(crip == (void*)cri_page);
    u64 vsys_page = (EB + VA_VIDEO_SYS) & ~0xFFFull;
    void* vsysp = mmap((void*)vsys_page, 4096, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    assert(vsysp == (void*)vsys_page);
    // Leave VA_VIDEO_SYS_GUARD == 0 initially (with VA_VIDEO_SYS + 0x54 == 0, not -1) to verify
    // uninitialized BSS never triggers a false video-playing positive.

    u64 mgr = EB + VA_CUI_MGR;
    *(u8*)(EB + VA_CUI_INIT) = 1;
    g_cui_ok = 1;
    g_installed = 1;

    static _Alignas(16) u8 screen_settings[0x600];
    static _Alignas(16) u8 screen_submenu[0x600];
    static _Alignas(16) u8 screen_modal[0x600];
    static _Alignas(16) u8 screen_hud[0x600];
    memset(screen_settings, 0, sizeof screen_settings);
    memset(screen_submenu, 0, sizeof screen_submenu);
    memset(screen_modal, 0, sizeof screen_modal);
    memset(screen_hud, 0, sizeof screen_hud);

    u64 s_settings = (u64)(uintptr_t)screen_settings;
    u64 s_submenu = (u64)(uintptr_t)screen_submenu;
    u64 s_modal = (u64)(uintptr_t)screen_modal;
    u64 s_hud = (u64)(uintptr_t)screen_hud;
    u64 dummy_cursor = 0x12345678ull;

    // Settings: accepts input (0x4), has cursor, starts at (100, 200).
    *(u32*)(s_settings + CUI_SCREEN_FLAGS) = 0x04u;
    *(u32*)(s_settings + CUI_SCREEN_TYPE) = 0u;
    *(u64*)(s_settings + CUI_SCREEN_CURSOR) = dummy_cursor;
    *(float*)(s_settings + 0x350) = 100.0f;
    *(float*)(s_settings + 0x354) = 200.0f;

    // Submenu: accepts input (0x4), has cursor, starts at (300, 400).
    *(u32*)(s_submenu + CUI_SCREEN_FLAGS) = 0x04u;
    *(u32*)(s_submenu + CUI_SCREEN_TYPE) = 0u;
    *(u64*)(s_submenu + CUI_SCREEN_CURSOR) = dummy_cursor;
    *(float*)(s_submenu + 0x350) = 300.0f;
    *(float*)(s_submenu + 0x354) = 400.0f;

    // Modal dialog ("ARE YOU SURE?"): accepts input (0x4) + covers below (0x8000000), NO cursor.
    *(u32*)(s_modal + CUI_SCREEN_FLAGS) = 0x08000004u;
    *(u32*)(s_modal + CUI_SCREEN_TYPE) = 0u;
    *(u64*)(s_modal + CUI_SCREEN_CURSOR) = 0;

    // Non-blocking HUD/Ghost overlay: accepts input (0x4), NO cursor, type 1 (clear in 0x3FFF673BECD).
    *(u32*)(s_hud + CUI_SCREEN_FLAGS) = 0x04u;
    *(u32*)(s_hud + CUI_SCREEN_TYPE) = 1u;
    *(u64*)(s_hud + CUI_SCREEN_CURSOR) = 0;

    u64 r_cui[16] = {0};
    r_cui[1] = mgr;
    u64 r_settings[16] = {0};
    r_settings[1] = s_settings;
    u64 r_submenu[16] = {0};
    r_submenu[1] = s_submenu;
    float xmm[128] = {0};

    // 1. Single cursor menu (Settings) in Window 1: moves cursor normally.
    cui_list_init(mgr + CUI_WIN0_LIST_OFF);
    cui_list_init(mgr + CUI_WIN1_LIST_OFF);
    cui_list_push_top(mgr + CUI_WIN1_LIST_OFF, s_settings);
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_CURSOR);
    assert(d1_mouse_menu() == 1);
    on_cursor(r_settings, xmm); // prime menu cursor timestamp
    d1_mouse_add(12.0f, -8.0f);
    on_cursor(r_settings, xmm);
    assert(*(float*)(s_settings + 0x350) == 112.0f);
    assert(*(float*)(s_settings + 0x354) == 192.0f);

    // 2. Modal dialog pushed on top of Settings in Window 1:
    //    Settings cursor stays completely frozen and deltas are discarded.
    *(u64*)(mgr + CUI_WIN1_MASK_OFF) = 1ull; // blocking screen bit set (mirroring 0x8de9d0)
    cui_list_push_top(mgr + CUI_WIN1_LIST_OFF, s_modal);
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_MODAL);
    assert(d1_mouse_menu() == 1);
    assert(d1_mouse_modal_bare());  // no button found on it: a click is its LMB prompt
    d1_mouse_add(40.0f, 30.0f);
    on_cursor(r_settings, xmm);
    assert(*(float*)(s_settings + 0x350) == 112.0f);
    assert(*(float*)(s_settings + 0x354) == 192.0f);

    // 3. Marking modal closing (state |= 0x2) immediately returns focus to Settings without stale jump.
    *(u8*)(s_modal + CUI_SCREEN_STATE) = 0x02u;
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_CURSOR);
    on_cursor(r_settings, xmm); // no stale (40, 30) jump!
    assert(*(float*)(s_settings + 0x350) == 112.0f);
    assert(*(float*)(s_settings + 0x354) == 192.0f);
    d1_mouse_add(5.0f, 6.0f);
    on_cursor(r_settings, xmm);
    assert(*(float*)(s_settings + 0x350) == 117.0f);
    assert(*(float*)(s_settings + 0x354) == 198.0f);
    *(u8*)(s_modal + CUI_SCREEN_STATE) = 0;

    // 4. Window 1 modal over Window 0 cursor screen: Window 1 takes priority and freezes Window 0 cursor.
    cui_list_init(mgr + CUI_WIN0_LIST_OFF);
    cui_list_init(mgr + CUI_WIN1_LIST_OFF);
    cui_list_push_top(mgr + CUI_WIN0_LIST_OFF, s_settings);
    cui_list_push_top(mgr + CUI_WIN1_LIST_OFF, s_modal);
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_MODAL);
    d1_mouse_add(25.0f, 25.0f);
    on_cursor(r_settings, xmm);
    assert(*(float*)(s_settings + 0x350) == 117.0f);
    assert(*(float*)(s_settings + 0x354) == 198.0f);

    // 5. Stacked cursor screens (Settings below SubMenu): occluded Settings neither moves nor steals deltas.
    cui_list_init(mgr + CUI_WIN0_LIST_OFF);
    cui_list_init(mgr + CUI_WIN1_LIST_OFF);
    cui_list_push_top(mgr + CUI_WIN1_LIST_OFF, s_settings);
    cui_list_push_top(mgr + CUI_WIN1_LIST_OFF, s_submenu);
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_CURSOR);
    d1_mouse_add(15.0f, -10.0f);
    on_cursor(r_settings, xmm); // lower screen runs first: must not move or drain deltas
    assert(*(float*)(s_settings + 0x350) == 117.0f);
    assert(*(float*)(s_settings + 0x354) == 198.0f);
    on_cursor(r_submenu, xmm);  // upper screen runs second: consumes the exact deltas
    assert(*(float*)(s_submenu + 0x350) == 315.0f);
    assert(*(float*)(s_submenu + 0x354) == 390.0f);

    // 6. Standalone full-screen prompt (e.g. splash screen "Press X to Play", no underlying
    //    interactive screen): D1_UI_MODE_PROMPT so Mouse 1 / Space / Enter advance.
    cui_list_init(mgr + CUI_WIN0_LIST_OFF);
    cui_list_init(mgr + CUI_WIN1_LIST_OFF);
    cui_list_push_top(mgr + CUI_WIN1_LIST_OFF, s_modal);
    d1_mouse_add(10.0f, 10.0f);
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_PROMPT);
    assert(d1_mouse_menu() == 1);

    // 6b. Live CUI widget tree scan extracts Confirm (U+E000 -> Cross) and Cancel (U+E001 -> Circle)
    //     buttons, promotes a standalone 2-button dialog to D1_UI_MODE_MODAL, hit-tests the modal
    //     pointer, exposes fade-in hover rect (suppressed under GAMEPAD), and syncs cursor back on exit.
    static u64 root_props[8], w1_props[8], w2_props[8];
    static u8 w_confirm[0x240], w_cancel[0x240];
    static u8 rich1[32], run1[48], rich2[32], run2[48];
    static u16 txt_confirm[] = {0xE000, ' ', 'C', 'o', 'n', 'f', 'i', 'r', 'm'};
    static u16 txt_cancel[]  = {0xE001, ' ', 'C', 'a', 'n', 'c', 'e', 'l'};
    memset(w_confirm, 0, sizeof w_confirm);
    memset(w_cancel, 0, sizeof w_cancel);
    float f1280 = 1280.0f, f720 = 720.0f;
    memcpy(&root_props[3], &f1280, 4); memcpy(&root_props[4], &f720, 4);
    *(u64*)(s_modal + CUI_WIDGET_PROPS) = (u64)(uintptr_t)root_props;
    u64 mhead = s_modal + CUI_WIDGET_CHILDS;
    u64 n1 = (u64)(uintptr_t)(w_confirm + CUI_WIDGET_NODE);
    u64 n2 = (u64)(uintptr_t)(w_cancel + CUI_WIDGET_NODE);
    *(u64*)mhead = n1; *(u64*)n1 = n2; *(u64*)n2 = mhead;
    *(u64*)(w_confirm + CUI_WIDGET_CHILDS) = (u64)(uintptr_t)(w_confirm + CUI_WIDGET_CHILDS);
    *(u64*)(w_cancel + CUI_WIDGET_CHILDS)  = (u64)(uintptr_t)(w_cancel + CUI_WIDGET_CHILDS);

    float f1 = 1.0f, x1 = 260.0f, y1 = 560.0f, bw = 140.0f, bh = 36.0f;
    memcpy(&w1_props[0], &f1, 4);
    memcpy(&w1_props[1], &x1, 4); memcpy(&w1_props[2], &y1, 4);
    memcpy(&w1_props[3], &bw, 4); memcpy(&w1_props[4], &bh, 4);
    *(u64*)w_confirm = EB + CUI_TEXT_VT;
    w_confirm[CUI_WIDGET_FLAGS] = 0x01;
    *(u32*)(w_confirm + CUI_SCREEN_FLAGS) = 0x02u; // visible (0x98ecdb)
    *(u64*)(w_confirm + CUI_WIDGET_PROPS) = (u64)(uintptr_t)w1_props;
    *(u64*)(w_confirm + CUI_TEXT_RICH) = (u64)(uintptr_t)rich1;
    u64 run1_node = (u64)(uintptr_t)(run1 + 0x10);
    *(u64*)rich1 = run1_node; *(u64*)run1_node = (u64)(uintptr_t)rich1;
    *(u64*)(run1 + 0x00) = (u64)(uintptr_t)txt_confirm;
    *(u32*)(run1 + 0x08) = (u32)(sizeof txt_confirm / sizeof *txt_confirm);

    float x2 = 440.0f, y2 = 560.0f;
    memcpy(&w2_props[0], &f1, 4);
    memcpy(&w2_props[1], &x2, 4); memcpy(&w2_props[2], &y2, 4);
    memcpy(&w2_props[3], &bw, 4); memcpy(&w2_props[4], &bh, 4);
    *(u64*)w_cancel = EB + CUI_TEXT_VT;
    w_cancel[CUI_WIDGET_FLAGS] = 0x01;
    *(u32*)(w_cancel + CUI_SCREEN_FLAGS) = 0x02u; // visible (0x98ecdb)
    *(u64*)(w_cancel + CUI_WIDGET_PROPS) = (u64)(uintptr_t)w2_props;
    *(u64*)(w_cancel + CUI_TEXT_RICH) = (u64)(uintptr_t)rich2;
    u64 run2_node = (u64)(uintptr_t)(run2 + 0x10);
    *(u64*)rich2 = run2_node; *(u64*)run2_node = (u64)(uintptr_t)rich2;
    *(u64*)(run2 + 0x00) = (u64)(uintptr_t)txt_cancel;
    *(u32*)(run2 + 0x08) = (u32)(sizeof txt_cancel / sizeof *txt_cancel);

    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_MODAL);
    float hx0 = 0, hy0 = 0, hx1 = 0, hy1 = 0, hfade = 0;
    u64 hkey = 0;
    float mcx = 0.0f, mcy = 0.0f;
    assert(d1_mouse_modal_cursor(&mcx, &mcy) == 0);
    d1_mouse_modal_set_cursor(320.0f / 1280.0f, 578.0f / 720.0f); // over Confirm
    assert(d1_mouse_modal_cursor(&mcx, &mcy) == 1 && fabsf(mcx - 320.0f / 1280.0f) < 1e-4f);
    assert(d1_mouse_modal_hit_button() == 0x4000u);
    assert(!d1_mouse_modal_bare());
    assert(d1_mouse_modal_hover_rect(&hx0, &hy0, &hx1, &hy1, &hfade, &hkey) == 1 && hkey != 0 && hfade >= 0.0f && hfade <= 1.0f);
    // Hover rect and modal chevron cursor suppressed while Gamepad is active
    force_dev(D1_INPUT_DEV_GAMEPAD);
    assert(d1_mouse_modal_cursor(&mcx, &mcy) == 0);
    assert(d1_mouse_modal_hover_rect(NULL, NULL, NULL, NULL, NULL, &hkey) == 0 && hkey == 0);
    force_dev(D1_INPUT_DEV_KBM);
    assert(d1_mouse_modal_cursor(&mcx, &mcy) == 1);
    d1_mouse_modal_clear_cursor();
    assert(d1_mouse_modal_cursor(&mcx, &mcy) == 0);
    // the game's own popups name no size: their buttons are in the pixels the interface is drawn with, here 1440p
    float unnamed = 0;
    memcpy(&root_props[3], &unnamed, 4); memcpy(&root_props[4], &unnamed, 4);
    render_h = 1440;
    on_cui_update(r_cui, xmm);
    d1_mouse_modal_set_cursor(320.0f / 2560.0f, 578.0f / 1440.0f);
    assert(d1_mouse_modal_hit_button() == 0x4000u);
    d1_mouse_modal_set_cursor(500.0f / 2560.0f, 578.0f / 1440.0f);
    assert(d1_mouse_modal_hit_button() == 0x2000u);
    render_h = 1080;
    memcpy(&root_props[3], &f1280, 4); memcpy(&root_props[4], &f720, 4);
    on_cui_update(r_cui, xmm);
    d1_mouse_modal_set_cursor(500.0f / 1280.0f, 578.0f / 720.0f); // over Cancel
    assert(d1_mouse_modal_hit_button() == 0x2000u);
    d1_mouse_modal_set_cursor(0.10f, 0.10f); // outside buttons
    assert(d1_mouse_modal_hit_button() == 0);
    assert(d1_mouse_modal_hover_rect(NULL, NULL, NULL, NULL, NULL, &hkey) == 0 && hkey == 0);

    // Syncing pointer back on modal exit moves the restored cursor cleanly on next on_cursor frame
    // (1920x1080 default CUI canvas when root prop 3/4 are 0).
    *(u32*)(s_modal + CUI_SCREEN_FLAGS) = 0x08000004u;
    *(u64*)(s_modal + CUI_WIDGET_CHILDS) = 0;
    cui_list_init(mgr + CUI_WIN0_LIST_OFF);
    cui_list_init(mgr + CUI_WIN1_LIST_OFF);
    cui_list_push_top(mgr + CUI_WIN0_LIST_OFF, s_settings);
    on_cui_update(r_cui, xmm);
    d1_mouse_sync_cursor_norm(0.40f, 0.75f);
    on_cursor(r_settings, xmm);
    assert(fabsf(*(float*)(s_settings + 0x350) - 768.0f) < 0.5f);
    assert(fabsf(*(float*)(s_settings + 0x354) - 810.0f) < 0.5f);
    // At 4K the menu is twice as wide and high: the same place on the screen, there and back
    render_h = 2160;
    d1_mouse_sync_cursor_norm(0.40f, 0.75f);
    on_cursor(r_settings, xmm);
    assert(fabsf(*(float*)(s_settings + 0x350) - 1536.0f) < 0.5f);
    assert(fabsf(*(float*)(s_settings + 0x354) - 1620.0f) < 0.5f);
    float at_x = 0, at_y = 0;
    on_cursor(r_settings, xmm);
    d1_mouse_cursor_norm(&at_x, &at_y);
    assert(fabsf(at_x - 0.40f) < 0.001f && fabsf(at_y - 0.75f) < 0.001f);
    render_h = 1080;
    d1_mouse_sync_cursor_norm(0.40f, 0.75f);
    on_cursor(r_settings, xmm);

    // 6c. A cursor-owning screen ([screen + 0x398] != 0, e.g. Inspect Weapon, Subclass Tree,
    //     or Hide Menu) ALWAYS stays D1_UI_MODE_CURSOR when no empty Infusion popup is open,
    //     even when it has [Esc] Dismiss text widgets in its tree or when the game hides its
    //     cursor widget. When cui::c_investment_infusion_data_component (EB+0x195D470) reports
    //     state in {1, 2} (opening/open) with zero eligible items ([comp+0xF4] & 1 == 0), ONLY
    //     the popup box [comp+0xD8] is promoted to D1_UI_MODE_MODAL (hiding the circular cursor
    //     under KBM and restoring it on Gamepad, eligible items, or state=3/0 close).
    static _Alignas(16) u8 screen_inspect[0x600];
    static _Alignas(16) u8 w_insp_cursor[0x200];
    static _Alignas(16) u8 comp_infuse[0x400];
    static _Alignas(16) u8 w_inf_box[0x200];
    static _Alignas(16) u8 w_inf_dismiss[0x240];
    static u64 box_props[8], inf_dis_props[8];
    static u8 rich_dis[32], run_dis[48];
    static u16 txt_dismiss[] = {0xE001, ' ', 'D', 'i', 's', 'm', 'i', 's', 's'};
    memset(screen_inspect, 0, sizeof screen_inspect);
    memset(w_insp_cursor, 0, sizeof w_insp_cursor);
    memset(comp_infuse, 0, sizeof comp_infuse);
    memset(w_inf_box, 0, sizeof w_inf_box);
    memset(w_inf_dismiss, 0, sizeof w_inf_dismiss);
    u64 s_inspect = (u64)(uintptr_t)screen_inspect;
    u64 p_insp_cursor = (u64)(uintptr_t)w_insp_cursor;
    u64 p_inf_box = (u64)(uintptr_t)w_inf_box;
    u64 r_inspect[16] = {0};
    r_inspect[1] = s_inspect;
    *(u32*)(s_inspect + CUI_SCREEN_FLAGS) = 0x04u;
    *(u64*)(s_inspect + CUI_SCREEN_CURSOR) = p_insp_cursor;
    *(float*)(s_inspect + 0x350) = 500.0f;
    *(float*)(s_inspect + 0x354) = 500.0f;
    *(u32*)(w_insp_cursor + CUI_SCREEN_FLAGS) = 0u; // hidden by game (e.g. Hide Menu)
    *(u64*)(s_inspect + CUI_WIDGET_PROPS) = (u64)(uintptr_t)root_props;

    // Infusion data component (non-widget: flags bit 0 = 0), initially closed (state = 0).
    *(u64*)comp_infuse = EB + CUI_INFUSION_VT;
    *(u64*)(comp_infuse + CUI_INFUSION_BOX) = p_inf_box;
    *(u8*)(comp_infuse + CUI_INFUSION_FLAGS) = 0; // 0 eligible items
    *(u8*)(comp_infuse + CUI_INFUSION_STATE) = 0; // closed
    *(u64*)(comp_infuse + CUI_WIDGET_CHILDS) = (u64)(uintptr_t)(comp_infuse + CUI_WIDGET_CHILDS);

    // Offset Infusion popup container at (100, 80) containing [Esc] Dismiss at local (40, 500) -> (140, 580).
    float bx = 100.0f, by = 80.0f, ldx = 40.0f, ldy = 500.0f;
    memcpy(&box_props[1], &bx, 4); memcpy(&box_props[2], &by, 4);
    float shown = 1.0f; // alpha
    memcpy(&box_props[0], &shown, 4); memcpy(&inf_dis_props[0], &shown, 4);
    w_inf_box[CUI_WIDGET_FLAGS] = 0x01;
    *(u32*)(w_inf_box + CUI_SCREEN_FLAGS) = 0x02u; // visible (0x98ecdb)
    *(u64*)(w_inf_box + CUI_WIDGET_PROPS) = (u64)(uintptr_t)box_props;
    memcpy(&inf_dis_props[1], &ldx, 4); memcpy(&inf_dis_props[2], &ldy, 4);
    memcpy(&inf_dis_props[3], &bw, 4);  memcpy(&inf_dis_props[4], &bh, 4);
    *(u64*)w_inf_dismiss = EB + CUI_TEXT_VT;
    w_inf_dismiss[CUI_WIDGET_FLAGS] = 0x01;
    *(u32*)(w_inf_dismiss + CUI_SCREEN_FLAGS) = 0x02u; // visible (0x98ecdb)
    *(u64*)(w_inf_dismiss + CUI_WIDGET_PROPS) = (u64)(uintptr_t)inf_dis_props;
    *(u64*)(w_inf_dismiss + CUI_TEXT_RICH) = (u64)(uintptr_t)rich_dis;
    u64 run_dis_node = (u64)(uintptr_t)(run_dis + 0x10);
    *(u64*)rich_dis = run_dis_node; *(u64*)run_dis_node = (u64)(uintptr_t)rich_dis;
    *(u64*)(run_dis + 0x00) = (u64)(uintptr_t)txt_dismiss;
    *(u32*)(run_dis + 0x08) = (u32)(sizeof txt_dismiss / sizeof *txt_dismiss);
    *(u64*)(w_inf_dismiss + CUI_WIDGET_CHILDS) = (u64)(uintptr_t)(w_inf_dismiss + CUI_WIDGET_CHILDS);
    u64 bhead = p_inf_box + CUI_WIDGET_CHILDS;
    u64 bn1 = (u64)(uintptr_t)(w_inf_dismiss + CUI_WIDGET_NODE);
    *(u64*)bhead = bn1; *(u64*)bn1 = bhead;

    // Attach [w_confirm (screen footer), comp_infuse, w_inf_box] to s_inspect.
    u64 ihead = s_inspect + CUI_WIDGET_CHILDS;
    u64 in1 = (u64)(uintptr_t)(w_confirm + CUI_WIDGET_NODE);
    u64 in2 = (u64)(uintptr_t)(comp_infuse + CUI_WIDGET_NODE);
    u64 in3 = (u64)(uintptr_t)(w_inf_box + CUI_WIDGET_NODE);
    *(u64*)ihead = in1; *(u64*)in1 = in2; *(u64*)in2 = in3; *(u64*)in3 = ihead;

    g_cui_vis_ok = 1;
    g_cui_set_visible_fn = test_set_visible_cb;
    g_test_vis_widget = 0; g_test_vis_state = -1;
    force_dev(D1_INPUT_DEV_KBM);
    *(u64*)(mgr + CUI_WIN1_MASK_OFF) = 1ull;
    cui_list_init(mgr + CUI_WIN0_LIST_OFF);
    cui_list_init(mgr + CUI_WIN1_LIST_OFF);
    cui_list_push_top(mgr + CUI_WIN1_LIST_OFF, s_inspect);

    // Closed Infusion (state = 0): stays CURSOR even with w_confirm/w_inf_dismiss present & hidden cursor.
    for (int f = 0; f < 5; f++) {
        on_cui_update(r_cui, xmm);
        assert(d1_mouse_ui_mode() == D1_UI_MODE_CURSOR);
        assert(d1_mouse_modal_cursor(&mcx, &mcy) == 0);
        assert(d1_mouse_modal_hover_rect(NULL, NULL, NULL, NULL, NULL, &hkey) == 0);
    }

    // Open Infusion with 0 eligible items (state = 2, flags = 0): promotes immediately to MODAL,
    // hides circular cursor, freezes on_cursor, exposes ONLY w_inf_dismiss (NOT outer w_confirm).
    *(u8*)(comp_infuse + CUI_INFUSION_STATE) = 2;
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_MODAL);
    assert(g_test_vis_widget == p_insp_cursor && g_test_vis_state == 0);
    d1_mouse_add(30.0f, 30.0f);
    on_cursor(r_inspect, xmm);
    assert(*(float*)(s_inspect + 0x350) == 500.0f && *(float*)(s_inspect + 0x354) == 500.0f);
    d1_mouse_modal_set_cursor(200.0f / 1280.0f, 598.0f / 720.0f); // over w_inf_dismiss (140..280, 580..616)
    assert(d1_mouse_modal_hit_button() == 0x2000u);
    d1_mouse_modal_set_cursor(320.0f / 1280.0f, 578.0f / 720.0f); // over outer w_confirm -> must NOT match
    assert(d1_mouse_modal_hit_button() == 0);

    // Switching to GAMEPAD restores circular cursor; switching back to KBM re-hides it.
    force_dev(D1_INPUT_DEV_GAMEPAD);
    on_cui_update(r_cui, xmm);
    assert(g_test_vis_widget == p_insp_cursor && g_test_vis_state == 1);
    force_dev(D1_INPUT_DEV_KBM);
    on_cui_update(r_cui, xmm);
    assert(g_test_vis_widget == p_insp_cursor && g_test_vis_state == 0);

    // Eligible infusion items present (flags bit 0 = 1): returns to CURSOR and restores circular cursor.
    *(u8*)(comp_infuse + CUI_INFUSION_FLAGS) = 1;
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_CURSOR);
    assert(g_test_vis_widget == p_insp_cursor && g_test_vis_state == 1);

    // Empty Infusion closing (state = 3 -> 0): returns to CURSOR and restores circular cursor.
    *(u8*)(comp_infuse + CUI_INFUSION_FLAGS) = 0;
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_MODAL);
    *(u8*)(comp_infuse + CUI_INFUSION_STATE) = 3;
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_CURSOR);
    assert(g_test_vis_widget == p_insp_cursor && g_test_vis_state == 1);

    g_cui_vis_ok = 0;
    g_cui_set_visible_fn = NULL;
    g_hidden_modal_screen = 0;
    g_hidden_modal_cursor = 0;

    // 7. Non-blocking HUD/Ghost screen (mgr blocking masks clear even if flags & 0x08000004):
    //    D1_UI_MODE_NONE so gameplay look, fire/aim, and Esc stay intact in-game.
    *(u64*)(mgr + CUI_WIN0_MASK_OFF) = 0;
    *(u64*)(mgr + CUI_WIN0_AUX_OFF) = 0;
    *(u64*)(mgr + CUI_WIN1_MASK_OFF) = 0;
    *(u64*)(mgr + CUI_WIN1_AUX_OFF) = 0;
    *(u32*)(s_hud + CUI_SCREEN_FLAGS) = 0x08000004u;
    cui_list_init(mgr + CUI_WIN0_LIST_OFF);
    cui_list_init(mgr + CUI_WIN1_LIST_OFF);
    cui_list_push_top(mgr + CUI_WIN0_LIST_OFF, s_hud);
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_NONE);
    assert(d1_mouse_menu() == 0);

    // 8. Dismissible NUE prompt at EB + VA_VIDEO_PLAYER (0x274DBB8, mirroring 0xAC4500) classifies
    //    as D1_UI_MODE_PROMPT even with no blocking CUI screen so holding Esc sends B_CIRCLE to PadState.
    u64 vp = EB + VA_VIDEO_PLAYER;
    *(u32*)(vp + 0x000) = 0x12345678u; // active prompt hash (!= 0x811c9dc5)
    *(u8*)(vp + 0x648) = 1;            // dismissible
    *(u8*)(vp + 0x660) = 0;            // not yet dismissed
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_PROMPT);
    *(u8*)(vp + 0x660) = 1;            // already dismissed -> back to NONE
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_NONE);
    *(u32*)(vp + 0x000) = 0x811c9dc5u; // inactive
    *(u8*)(vp + 0x660) = 0;

    // 9. Hidden widgets inside a real modal dialog (visibility bits [w+0xA8] & 0x03 == 0 or
    //    effective opacity prop 0 == 0.0f) MUST NOT register hitboxes or hover rects.
    *(u64*)(mgr + CUI_WIN1_MASK_OFF) = 1ull;
    cui_list_init(mgr + CUI_WIN0_LIST_OFF);
    cui_list_init(mgr + CUI_WIN1_LIST_OFF);
    cui_list_push_top(mgr + CUI_WIN1_LIST_OFF, s_settings);
    cui_list_push_top(mgr + CUI_WIN1_LIST_OFF, s_modal);
    *(u64*)mhead = n1; *(u64*)n1 = n2; *(u64*)n2 = mhead;
    *(u32*)(w_confirm + CUI_SCREEN_FLAGS) = 0x00u; // hidden via visibility bits
    float f0 = 0.0f;
    memcpy(&w2_props[0], &f0, 4);                  // hidden via alpha = 0.0f
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_MODAL);
    d1_mouse_modal_set_cursor(320.0f / 1280.0f, 578.0f / 720.0f);
    assert(d1_mouse_modal_hit_button() == 0);
    assert(d1_mouse_modal_hover_rect(NULL, NULL, NULL, NULL, NULL, &hkey) == 0);
    d1_mouse_modal_set_cursor(500.0f / 1280.0f, 578.0f / 720.0f);
    assert(d1_mouse_modal_hit_button() == 0);
    // Restoring visibility bits and alpha brings both modal buttons back immediately.
    *(u32*)(w_confirm + CUI_SCREEN_FLAGS) = 0x02u;
    memcpy(&w2_props[0], &f1, 4);
    on_cui_update(r_cui, xmm);
    d1_mouse_modal_set_cursor(320.0f / 1280.0f, 578.0f / 720.0f);
    assert(d1_mouse_modal_hit_button() == 0x4000u);
    d1_mouse_modal_set_cursor(500.0f / 1280.0f, 578.0f / 720.0f);
    assert(d1_mouse_modal_hit_button() == 0x2000u);

    // 10. Pre-rendered CRI video (Rise of Iron prelude) and in-engine cinematics pushed over a
    //     cursor menu (Director) MUST stay D1_UI_MODE_PROMPT (never D1_UI_MODE_MODAL): no modal
    //     pointer, no selection box around skip prompts, and underlying Director cursor stays frozen.
    static _Alignas(16) u8 screen_cine[0x600];
    static _Alignas(16) u8 w_video[0x240];
    static _Alignas(16) u8 comp_skip_cine[0x100];
    static _Alignas(16) u8 cri_globals[0x200];
    memset(screen_cine, 0, sizeof screen_cine);
    memset(w_video, 0, sizeof w_video);
    memset(comp_skip_cine, 0, sizeof comp_skip_cine);
    memset(cri_globals, 0, sizeof cri_globals);
    u64 s_cine = (u64)(uintptr_t)screen_cine;
    *(u32*)(s_cine + CUI_SCREEN_FLAGS) = 0x08000004u; // accepts input + covers below, no cursor
    *(u64*)(s_cine + CUI_WIDGET_PROPS) = (u64)(uintptr_t)root_props;
    *(u64*)w_video = EB + CUI_VIDEO_WIDGET_VT;
    w_video[CUI_WIDGET_FLAGS] = 0x01;
    *(u32*)(w_video + CUI_SCREEN_FLAGS) = 0x02u;
    *(u64*)(w_video + CUI_WIDGET_CHILDS) = (u64)(uintptr_t)(w_video + CUI_WIDGET_CHILDS);
    *(u64*)comp_skip_cine = EB + CUI_SKIP_CINE_VT;
    *(u64*)(comp_skip_cine + CUI_WIDGET_CHILDS) = (u64)(uintptr_t)(comp_skip_cine + CUI_WIDGET_CHILDS);

    // Attach c_video_widget + two visible button-glyph text widgets (Confirm + Cancel) to verify
    // neither cursor_below nor nb >= 2 promotes a video screen to D1_UI_MODE_MODAL.
    u64 chead = s_cine + CUI_WIDGET_CHILDS;
    u64 cn0 = (u64)(uintptr_t)(w_video + CUI_WIDGET_NODE);
    *(u64*)chead = cn0; *(u64*)cn0 = n1; *(u64*)n1 = n2; *(u64*)n2 = chead;

    cui_list_init(mgr + CUI_WIN0_LIST_OFF);
    cui_list_init(mgr + CUI_WIN1_LIST_OFF);
    cui_list_push_top(mgr + CUI_WIN0_LIST_OFF, s_settings); // Director cursor screen underneath
    cui_list_push_top(mgr + CUI_WIN1_LIST_OFF, s_cine);
    *(float*)(s_settings + 0x350) = 400.0f;
    *(float*)(s_settings + 0x354) = 300.0f;
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_PROMPT);
    assert(d1_mouse_modal_hover_rect(NULL, NULL, NULL, NULL, NULL, &hkey) == 0);
    assert(d1_mouse_modal_hit_button() == 0);
    d1_mouse_add(50.0f, -40.0f);
    on_cursor(r_settings, xmm); // Director cursor below stays frozen
    assert(*(float*)(s_settings + 0x350) == 400.0f && *(float*)(s_settings + 0x354) == 300.0f);

    // In-engine cinematic screen (non-widget c_skip_cinematic_event_handler_component) over Director.
    u64 cn_skip = (u64)(uintptr_t)(comp_skip_cine + CUI_WIDGET_NODE);
    *(u64*)chead = cn_skip; *(u64*)cn_skip = n1; *(u64*)n1 = n2; *(u64*)n2 = chead;
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_PROMPT);
    assert(d1_mouse_modal_hover_rect(NULL, NULL, NULL, NULL, NULL, &hkey) == 0);

    // Active c_video_system state (0x33e150) keeps any cursor-less screen (or !top) in PROMPT,
    // and returns cleanly to MODAL/NONE once idle.
    *(u64*)chead = n1; *(u64*)n1 = n2; *(u64*)n2 = chead; // plain modal screen (no video/cine widget)
    *(u8*)(EB + VA_VIDEO_SYS_GUARD) = 1;
    *(u64*)(EB + VA_VIDEO_CRI_PTR) = (u64)(uintptr_t)cri_globals;
    *(s32*)(EB + VA_VIDEO_SYS + 0x54) = -1;
    *(u8*)(EB + VA_VIDEO_CRI_ACTIVE) = 0;
    *(u32*)(cri_globals + 0x1B0) = 0; // idle
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_MODAL); // idle video system does not block real modals

    *(u32*)(cri_globals + 0x1B0) = 3; // CRI playing (state in 1..5)
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_PROMPT);
    assert(d1_mouse_modal_hover_rect(NULL, NULL, NULL, NULL, NULL, &hkey) == 0);

    // Even with no top CUI screen (!top), playing CRI video classifies as PROMPT so Esc skips.
    cui_list_init(mgr + CUI_WIN0_LIST_OFF);
    cui_list_init(mgr + CUI_WIN1_LIST_OFF);
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_ui_mode() == D1_UI_MODE_PROMPT);

    // Clean up c_video_system test state.
    *(u32*)(cri_globals + 0x1B0) = 0;
    *(u8*)(EB + VA_VIDEO_SYS_GUARD) = 0;
    *(u64*)(EB + VA_VIDEO_CRI_PTR) = 0;
    *(u64*)(s_modal + CUI_WIDGET_CHILDS) = 0;
}

// another controller's buttons have characters of their own (tools/pad_icons_test.c)
u16 d1_prompts_icon(u16 ch) { return ch >= 0xEC00 && ch < 0xEC20 ? (u16)(ch - 0xC00) : ch; }

static void test_kbm_gameplay_and_layout_immunity(void) {
    u64 base = EB + VA_PLAYER0_INPUT;
    memset((void*)base, 0, 0x300);
    atomic_store_explicit(&g_cui_ui_mode, (int)D1_UI_MODE_NONE, memory_order_relaxed);
    __atomic_store_n(&g_cui_ms, now_ms(), __ATOMIC_RELAXED);
    force_dev(D1_INPUT_DEV_KBM);

    u64 r_sv[16] = {0};
    u64 r_gp[16] = {0};
    float xmm[128] = {0};

    // Tick 1: press Jump (slot 10) + Grenade (slot 14) + W+A movement.
    g_test_kbm = (D1KbmGameplayState){
        .actions = (1u << D1_ACT_JUMP) | (1u << D1_ACT_GRENADE),
        .move_fb = 0.70710678f,
        .move_lr = 0.70710678f,
    };
    on_kbm_save_latch(r_sv, xmm);
    on_kbm_gameplay_update(r_gp, xmm);

    u8* jump = (u8*)(base + (u64)D1_ACT_JUMP * 0x14u);
    u8* gren = (u8*)(base + (u64)D1_ACT_GRENADE * 0x14u);
    assert(jump[2] == 1 && jump[3] == 0 && *(float*)(jump + 8) == 1.0f);
    assert(gren[2] == 1 && gren[3] == 0 && *(float*)(gren + 8) == 1.0f);
    assert(fabsf(*(float*)(base + 0x2C0) - 0.70710678f) < 1e-4f);
    assert(fabsf(*(float*)(base + 0x2C4) - 0.70710678f) < 1e-4f);

    // Engine sets inhibit latch bit 0 on Jump; controller loop clears it while PadState is 0;
    // Tick 2 still holding Jump must preserve latch bit 0 and increment frames_down to 2.
    jump[4] = 1;
    on_kbm_save_latch(r_sv, xmm);
    jump[4] = 0; // simulate controller loop clearing latch when PadState == 0
    on_kbm_gameplay_update(r_gp, xmm);
    assert(jump[2] == 2 && jump[3] == 1 && jump[4] == 1);

    // Tick 3: release Jump -> frames_down=0, prev_frames_down=2 (falling edge), latch bit cleared.
    g_test_kbm.actions = 0;
    on_kbm_save_latch(r_sv, xmm);
    on_kbm_gameplay_update(r_gp, xmm);
    assert(jump[2] == 0 && jump[3] == 2 && jump[4] == 0 && *(float*)(jump + 8) == 0.0f);

    // Rapid 2-notch scroll wheel Jump (both notches arrive before the next 30 Hz sim tick):
    // must fire two guaranteed rising edges (Tick 4: 0->1, Tick 5: 1->0, Tick 6: 0->1, Tick 7: 1->0)
    // without merging into a single hold or dropping either notch.
    g_test_kbm.tap_seq[D1_ACT_JUMP] += 2;
    on_kbm_save_latch(r_sv, xmm); on_kbm_gameplay_update(r_gp, xmm);
    assert(jump[2] == 1 && jump[3] == 0 && *(float*)(jump + 8) == 1.0f); // Notch 1 rising edge
    on_kbm_save_latch(r_sv, xmm); on_kbm_gameplay_update(r_gp, xmm);
    assert(jump[2] == 0 && jump[3] == 1 && *(float*)(jump + 8) == 0.0f); // Clean 1-tick release
    on_kbm_save_latch(r_sv, xmm); on_kbm_gameplay_update(r_gp, xmm);
    assert(jump[2] == 1 && jump[3] == 0 && *(float*)(jump + 8) == 1.0f); // Notch 2 rising edge
    on_kbm_save_latch(r_sv, xmm); on_kbm_gameplay_update(r_gp, xmm);
    assert(jump[2] == 0 && jump[3] == 1 && *(float*)(jump + 8) == 0.0f); // Clean release

    // Focus-loss tap_flush_seq discards any buffered wheel taps cleanly.
    g_test_kbm.tap_seq[D1_ACT_JUMP] += 2;
    g_test_kbm.tap_flush_seq++;
    on_kbm_save_latch(r_sv, xmm); on_kbm_gameplay_update(r_gp, xmm);
    assert(jump[2] == 0 && jump[3] == 0 && *(float*)(jump + 8) == 0.0f);

    // Gameplay layout immunity (0x746A81): KBM forces Default (r12=1) & swap_l1l2=0 while
    // preserving vehicle context (bx) and publishing d1_mouse_in_vehicle()/d1_mouse_in_sword()
    // for BOTH KBM and Gamepad; BOTH Gamepad AND initial NONE preserve custom layout!
    u64 r_lay[16] = {0};
    r_lay[4] = 0x10ull;    // r12 = Jumper layout
    r_lay[12] = 0x0104ull; // bx = vehicle context (0x04)
    r_lay[15] = 1ull;      // al = swap_l1l2 enabled
    on_gameplay_layout_flags(r_lay, xmm);
    assert(r_lay[4] == 1ull && (r_lay[15] & 0xFFull) == 0 && r_lay[12] == 0x0104ull);
    assert(d1_mouse_in_vehicle() == 1 && (d1_mouse_vehicle_ctx() & 0xFFFF) == 0x0104);

    atomic_store_explicit(&g_active_input_dev, (int)D1_INPUT_DEV_NONE, memory_order_relaxed);
    r_lay[4] = 0x10ull; r_lay[12] = 0x0080ull; r_lay[15] = 1ull; // 0x80 = on-foot sword/relic (NOT vehicle)
    on_gameplay_layout_flags(r_lay, xmm);
    assert(r_lay[4] == 0x10ull && (r_lay[15] & 0xFFull) == 1ull);
    assert(d1_mouse_in_vehicle() == 0 && d1_mouse_in_sword() == 1);

    force_dev(D1_INPUT_DEV_GAMEPAD);
    r_lay[4] = 0x10ull; r_lay[12] = 0x0020ull; r_lay[15] = 1ull; // 0x20 = seated Sparrow under Gamepad
    on_gameplay_layout_flags(r_lay, xmm);
    assert(r_lay[4] == 0x10ull && (r_lay[15] & 0xFFull) == 1ull);
    assert(d1_mouse_in_vehicle() == 1 && d1_mouse_in_sword() == 0);
    r_lay[12] = 0x0001ull; // back on foot
    on_gameplay_layout_flags(r_lay, xmm);
    assert(d1_mouse_in_vehicle() == 0 && d1_mouse_in_sword() == 0);

    // Language-independent Button Layout screen detection: PS4 icons R3 (0xE011), L3 (0xE013),
    // and all 4 D-pad arrows (0xE014..0xE017) with ZERO English text mark controller layout active!
    force_dev(D1_INPUT_DEV_KBM);
    u64 mgr = EB + VA_CUI_MGR;
    static _Alignas(16) u8 screen_bl[0x600], w_bl[0x240], rich_bl[32], run_bl[48];
    static u16 txt_bl[] = {0xE011, 0xE013, 0xE014, 0xE015, 0xE016, 0xE017};
    memset(screen_bl, 0, sizeof screen_bl);
    memset(w_bl, 0, sizeof w_bl);
    u64 s_bl = (u64)(uintptr_t)screen_bl;
    *(u32*)(s_bl + CUI_SCREEN_FLAGS) = 0x04u;
    *(u64*)(s_bl + CUI_SCREEN_CURSOR) = 0x12345678ull;
    u64 bhead = s_bl + CUI_WIDGET_CHILDS;
    u64 bnode = (u64)(uintptr_t)(w_bl + CUI_WIDGET_NODE);
    *(u64*)bhead = bnode; *(u64*)bnode = bhead;
    *(u64*)(w_bl + CUI_WIDGET_CHILDS) = (u64)(uintptr_t)(w_bl + CUI_WIDGET_CHILDS);
    *(u64*)w_bl = EB + CUI_TEXT_VT;
    w_bl[CUI_WIDGET_FLAGS] = 0x01;
    *(u64*)(w_bl + CUI_TEXT_RICH) = (u64)(uintptr_t)rich_bl;
    u64 rnode = (u64)(uintptr_t)(run_bl + 0x10);
    *(u64*)rich_bl = rnode; *(u64*)rnode = (u64)(uintptr_t)rich_bl;
    *(u64*)(run_bl + 0x00) = (u64)(uintptr_t)txt_bl;
    *(u32*)(run_bl + 0x08) = (u32)(sizeof txt_bl / sizeof *txt_bl);

    *(u64*)(mgr + CUI_WIN1_MASK_OFF) = 1ull;
    cui_list_init(mgr + CUI_WIN0_LIST_OFF);
    cui_list_init(mgr + CUI_WIN1_LIST_OFF);
    cui_list_push_top(mgr + CUI_WIN1_LIST_OFF, s_bl);
    u64 r_cui[16] = {0};
    r_cui[1] = mgr;
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_controller_layout_active() == 1);
    // the same screen with the buttons of another controller on it (d1prompts.c's characters)
    assert(glyph_cp_to_ps_button(0xEC02) == 0x8000u);
    for (int i = 0; i < 6; i++) txt_bl[i] += 0xC00;
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_controller_layout_active() == 1);

    cui_list_init(mgr + CUI_WIN1_LIST_OFF);
    *(u64*)(mgr + CUI_WIN1_MASK_OFF) = 0;
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_controller_layout_active() == 0);
}

// 21:9: 16:9 blocks go to the middle once, pictures cover the display, and what has buttons or the full width stays
static _Alignas(16) u8 ww[5][0x200];
static u64 wp[5][16];
static void wide_set(int i, int parent, u64 vt, float x, float y, float w, float h) {
    float v[5] = {1, x, y, w, h};
    memset(ww[i], 0, sizeof ww[i]);
    for (int k = 0; k < 5; k++) { wp[i][k] = 0; memcpy(&wp[i][k], &v[k], 4); }
    *(u64*)ww[i] = EB + vt;
    *(u64*)(ww[i] + CUI_WIDGET_PROPS) = (u64)(uintptr_t)wp[i];
    ww[i][CUI_WIDGET_FLAGS] = 1;
    u64 head = (u64)(uintptr_t)(ww[i] + CUI_WIDGET_CHILDS);
    *(u64*)head = head;
    if (parent < 0) return;
    u64 ph = (u64)(uintptr_t)(ww[parent] + CUI_WIDGET_CHILDS), node = (u64)(uintptr_t)(ww[i] + CUI_WIDGET_NODE);
    *(u64*)(ww[i] + CUI_WIDGET_PARENT) = (u64)(uintptr_t)ww[parent];
    *(u64*)node = *(u64*)ph;
    *(u64*)ph = node;
}
static float wide_drawn(int i) {  // how far it is moved
    u64 r[16] = {0};
    float x[16 * 8] = {0}, v[5];
    for (int k = 0; k < 5; k++) memcpy(&v[k], &wp[i][k], 4);
    r[2] = (u64)(uintptr_t)ww[i];
    x[0] = v[4]; x[8] = v[3]; x[16] = v[1]; x[24] = v[2];
    on_widget_place(r, x);
    assert(x[0] == v[4] && x[8] == v[3] && x[24] == v[2]);
    return x[16] - v[1];
}
static void wide_rect(int i, float l, float rt, float t, float b) {
    u64 r[16] = {0};
    float x[16 * 8] = {0}, q[4] = {0, 1920, 0, 1080};
    r[1] = (u64)(uintptr_t)q;
    r[2] = (u64)(uintptr_t)ww[i];
    on_picture_rect(r, x);
    assert(near_to(q[0], l) && near_to(q[1], rt) && near_to(q[2], t) && near_to(q[3], b));
}
static void wide_widgets(void) {
    const u64 BOX = 0x1951770;  // c_cui_container_widget
    int was = render_h;
    render_h = 1080;
    render_w = 2560;
    game_loading = 1;
    // a loading screen: the page goes, what is in it goes with it, its backdrop covers the display
    wide_set(0, -1, BOX, 0, 0, 0, 0);
    wide_set(1, 0, BOX, 0, 0, 1920, 1080);
    wide_set(2, 1, CUI_BITMAP_WIDGET_VT, 0, 0, 1920, 1080);
    wide_set(3, 1, 0x1951CA0, -3, -423, 1926, 1926);
    assert(wide_drawn(1) == 320 && wide_drawn(2) == 0 && wide_drawn(3) == 0);
    wide_rect(2, -320, 2240, -180, 1260);
    // with a part laid out for the whole display it stays, and so does one with a button; the backdrop still covers
    wide_set(3, 1, BOX, 64, 27, 2432, 1026);
    assert(wide_drawn(1) == 0 && wide_drawn(3) == 0);
    wide_rect(2, 0, 2560, -180, 1260);
    wide_set(1, 0, BOX, 0, 0, 1920, 1080);
    wide_set(3, 1, CUI_HOLD_BUTTON_VT, 0, 0, 1920, 1080);
    assert(wide_drawn(1) == 0 && wide_drawn(3) == 0);
    wide_set(1, 0, CUI_INPUT_CONTAINER_VT, 0, 0, 1920, 1080);
    wide_set(2, 1, BOX, 0, 0, 1920, 1080);
    assert(wide_drawn(1) == 0 && wide_drawn(2) == 0);
    // a logo's box; what the game has in the middle already; something that slides past
    wide_set(1, 0, 0x1952200, 192, 108, 1536, 864);
    assert(wide_drawn(1) == 320);
    wide_set(1, 0, 0x1952200, 272, -27, 2016, 1134);
    assert(wide_drawn(1) == 0);
    wide_set(1, 0, BOX, 320, 0, 1920, 1080);
    wide_set(2, 1, CUI_BITMAP_WIDGET_VT, 0, 0, 1920, 1080);
    assert(wide_drawn(1) == 0);
    wide_rect(2, 0, 1920, 0, 1080);
    wide_set(1, 0, BOX, 0, 0, 0, 0); wide_set(2, 1, BOX, 0, 0, 0, 0); wide_set(3, 2, BOX, 0, 0, 1920, 1080);
    assert(wide_drawn(3) == 0);
    // a video: to the middle, black beside it, also with a button to skip it
    assert(!d1_mouse_wide_sides());
    wide_set(1, 0, CUI_INPUT_CONTAINER_VT, 0, 0, 1920, 1080);
    wide_set(2, 1, CUI_VIDEO_WIDGET_VT, 0, 0, 1920, 1080);
    assert(wide_drawn(2) == 320 && d1_mouse_wide_sides());
    wide_rect(2, 0, 1920, 0, 1080);
    // the picture behind the characters, mirrored as well
    wide_set(1, 0, CUI_CINEMATIC_BITMAP_VT, 0, 0, 1920, 1080);
    u64 r[16] = {0};
    float x[16 * 8] = {0};
    r[4] = (u64)(uintptr_t)ww[1];
    x[1 * 8] = 1920; x[5 * 8] = 0; x[4 * 8] = 0; x[2 * 8] = 1080;
    on_cinematic_rect(r, x);
    assert(near_to(x[1 * 8], 2560) && near_to(x[5 * 8], 0) && near_to(x[4 * 8], -180) && near_to(x[2 * 8], 1260));
    // the HUD's frame, in the world: what is in it has its right place
    wide_set(1, 0, 0x1952200, 0, 0, 1920, 1080);
    assert(wide_drawn(1) == 320);
    game_loading = 0;
    assert(wide_drawn(1) == 0);
    // a shade of a part of the height is made wider, no higher
    wide_set(1, 0, CUI_BITMAP_WIDGET_VT, 0, 700, 1920, 380);
    float q[4] = {0, 1920, 0, 380}, z[16 * 8] = {0};
    u64 g[16] = {0};
    g[1] = (u64)(uintptr_t)q; g[2] = (u64)(uintptr_t)ww[1];
    on_picture_rect(g, z);
    assert(near_to(q[0], 0) && near_to(q[1], 2560) && near_to(q[2], 0) && near_to(q[3], 380));
    // the image of a banner that goes past 1920; of one that doesn't; of one that goes past the display; of a small one
    wide_set(1, 0, 0x1951CA0, 0, 75, 1920, 200);
    wide_set(2, 1, BOX, 1800, 0, 600, 100);
    *(u32*)(ww[2] + CUI_SCREEN_FLAGS) = 2;
    assert(wide_image((u64)(uintptr_t)ww[1], 1920, 200) == 2400);
    memcpy(&wp[2][1], &(float){2300}, 4);
    assert(wide_image((u64)(uintptr_t)ww[1], 1920, 200) == 2560);
    memcpy(&wp[2][1], &(float){100}, 4);
    assert(wide_image((u64)(uintptr_t)ww[1], 1920, 200) == 1920);
    memcpy(&wp[2][1], &(float){1800}, 4);
    assert(wide_image((u64)(uintptr_t)ww[1], 600, 200) == 600);
    *(u32*)(ww[2] + CUI_SCREEN_FLAGS) = 0;  // not seen
    assert(wide_image((u64)(uintptr_t)ww[1], 1920, 200) == 1920);
    *(u32*)(ww[2] + CUI_SCREEN_FLAGS) = 2;
    u8 frame[0x400] = {0};
    u64 fr = (u64)(uintptr_t)(frame + 0x300);
    g[2] = g[12] = (u64)(uintptr_t)ww[1]; g[11] = fr;
    *(float*)(fr - 0xC4) = *(float*)(fr - 0x1A0) = 1920;
    *(float*)(fr - 0xC8) = *(float*)(fr - 0x1B4) = 200;
    on_widget_image(g, z); on_transform_image(g, z);  // neither has an image
    assert(*(float*)(fr - 0xC4) == 1920 && *(float*)(fr - 0x1A0) == 1920);
    frame[0x300 - 0x1C4] = 1; g[3] = 1;
    on_widget_image(g, z); on_transform_image(g, z);
    assert(*(float*)(fr - 0xC4) == 2400 && *(float*)(fr - 0x1A0) == 2400 && *(float*)(fr - 0xC8) == 200);
    // the orbit's page in its layer: as on a 16:9 screen; a layer with a map: around the middle, against the cursor, and not off the display
    wide_set(1, 0, 0x1952200, 272, -27, 2016, 1134);
    wide_set(2, 1, BOX, 64, 52, 2432, 1026);
    wide_set(3, 2, BOX, 51, 768, 2330, 201);
    u64 page = (u64)(uintptr_t)ww[1];
    assert(wide_layer_centre(page, 2016) == -48 && wide_layer_slide(page, 2016) == -48);
    wide_set(1, 0, 0x1952200, 272, -27, 2016, 1134);
    wide_set(2, 1, BOX, 418, 162, 1275, 864);
    assert(wide_layer_centre(page, 2016) == 272 && wide_layer_slide(page, 2016) == -48);
    assert(wide_layer_slide(page, 2496) == -32 && wide_layer_slide(page, 3000) == -220 && wide_layer_slide(page, 1800) == 60);
    u8 how[16] = {0};
    g[4] = page; g[3] = (u64)(uintptr_t)how; g[11] = fr;
    *(float*)(fr - 0xA0) = 272; *(float*)(fr - 0x9C) = -27;
    on_layer_centre(g, z);
    assert(*(float*)(fr - 0xA0) == 272);
    on_layer_slide(g, z);
    assert(*(float*)(fr - 0xA0) == -48 && *(float*)(fr - 0x9C) == -27);
    wide_set(2, 1, BOX, 64, 52, 2432, 1026);
    *(float*)(fr - 0xA0) = 272;
    memset(how + 12, 0xFF, 4);  // one that doesn't slide
    on_layer_centre(g, z);
    assert(*(float*)(fr - 0xA0) == 272);
    atomic_store(&g_wide_ms, 0);
    render_h = was;
    render_w = 0;
}

int main(void) {
    wide_widgets();
    test_active_device();
    test_cui_focus_and_modals();
    test_kbm_gameplay_and_layout_immunity();
    puts("PASS: active device, CUI modal routing, direct KBM action slots, and layout immunity");
    return 0;
}
