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

D1Settings g_set = {.mouse = 1, .look_sens = 1.0f, .ads_mult = 1.0f, .cursor_sens = 1.0f};
static u64 g_test_keys_gen = 1;
u64 d1_settings_keys_gen(void) { return g_test_keys_gen; }
static D1KbmGameplayState g_test_kbm;
void d1_kbm_get(D1KbmGameplayState* out) { *out = g_test_kbm; }
void d1_log(const char* fmt, ...) { (void)fmt; }
int d1_render_height(void) { return 1080; }
int d1_interp_enabled(void) { return 1; }
int d1_mem_valid(u64 addr, u64 len) { return addr >= 0x10000 && len != 0; }
Module* d1_module_by_addr(u64 addr) { (void)addr; return NULL; }
void d1_code_poke(u64 addr, const void* bytes, u32 n) { (void)addr; (void)bytes; (void)n; }
int d1_detour(u64 va, const u8* span, u32 len, void (*cb)(u64* regs, float* xmm)) {
    (void)va; (void)span; (void)len; (void)cb; return 0;
}

static void force_dev(D1InputDevice dev) {
    atomic_store_explicit(&g_dev_switch_ms, 0, memory_order_relaxed);
    g_last_glyph_refresh_ms = 0;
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

    // 2. Mouse input switches active device to KBM; even with tl_lp.mouse_pass == 0 (mouse held
    //    completely still, zero wall-clock expiry), assist/recenter/spring remain suppressed.
    d1_mouse_add(1.0f, 0.0f);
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

    float x1 = 260.0f, y1 = 560.0f, bw = 140.0f, bh = 36.0f;
    memcpy(&w1_props[1], &x1, 4); memcpy(&w1_props[2], &y1, 4);
    memcpy(&w1_props[3], &bw, 4); memcpy(&w1_props[4], &bh, 4);
    *(u64*)w_confirm = EB + CUI_TEXT_VT;
    w_confirm[CUI_WIDGET_FLAGS] = 0x01;
    *(u64*)(w_confirm + CUI_WIDGET_PROPS) = (u64)(uintptr_t)w1_props;
    *(u64*)(w_confirm + CUI_TEXT_RICH) = (u64)(uintptr_t)rich1;
    u64 run1_node = (u64)(uintptr_t)(run1 + 0x10);
    *(u64*)rich1 = run1_node; *(u64*)run1_node = (u64)(uintptr_t)rich1;
    *(u64*)(run1 + 0x00) = (u64)(uintptr_t)txt_confirm;
    *(u32*)(run1 + 0x08) = (u32)(sizeof txt_confirm / sizeof *txt_confirm);

    float x2 = 440.0f, y2 = 560.0f;
    memcpy(&w2_props[1], &x2, 4); memcpy(&w2_props[2], &y2, 4);
    memcpy(&w2_props[3], &bw, 4); memcpy(&w2_props[4], &bh, 4);
    *(u64*)w_cancel = EB + CUI_TEXT_VT;
    w_cancel[CUI_WIDGET_FLAGS] = 0x01;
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
    d1_mouse_modal_set_cursor(320.0f / 1280.0f, 578.0f / 720.0f); // over Confirm
    assert(d1_mouse_modal_hit_button() == 0x4000u);
    assert(d1_mouse_modal_hover_rect(&hx0, &hy0, &hx1, &hy1, &hfade, &hkey) == 1 && hkey != 0 && hfade >= 0.0f && hfade <= 1.0f);
    // Hover rect suppressed while Gamepad is active
    force_dev(D1_INPUT_DEV_GAMEPAD);
    assert(d1_mouse_modal_hover_rect(NULL, NULL, NULL, NULL, NULL, &hkey) == 0 && hkey == 0);
    force_dev(D1_INPUT_DEV_KBM);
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
}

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
    // preserving vehicle context (bx); Gamepad preserves custom layout (r12=0x10) & swap_l1l2=1.
    u64 r_lay[16] = {0};
    r_lay[4] = 0x10ull;    // r12 = Jumper layout
    r_lay[12] = 0x0104ull; // bx = vehicle context
    r_lay[15] = 1ull;      // al = swap_l1l2 enabled
    on_gameplay_layout_flags(r_lay, xmm);
    assert(r_lay[4] == 1ull && (r_lay[15] & 0xFFull) == 0 && r_lay[12] == 0x0104ull);

    force_dev(D1_INPUT_DEV_GAMEPAD);
    r_lay[4] = 0x10ull; r_lay[15] = 1ull;
    on_gameplay_layout_flags(r_lay, xmm);
    assert(r_lay[4] == 0x10ull && (r_lay[15] & 0xFFull) == 1ull);

    // Button Layout screen detection ("Swap L1 / L2") marks controller layout active even under KBM.
    force_dev(D1_INPUT_DEV_KBM);
    u64 mgr = EB + VA_CUI_MGR;
    static _Alignas(16) u8 screen_bl[0x600], w_bl[0x240], rich_bl[32], run_bl[48];
    static u16 txt_bl[] = {'S','w','a','p',' ','L','1',' ','/',' ','L','2'};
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

    cui_list_init(mgr + CUI_WIN1_LIST_OFF);
    *(u64*)(mgr + CUI_WIN1_MASK_OFF) = 0;
    on_cui_update(r_cui, xmm);
    assert(d1_mouse_controller_layout_active() == 0);
}

static u16 call_glyph_lookup_render(u16 cp, u64 run, u64 lh, u64 cur_ptr) {
    _Alignas(16) u8 frame[320];
    memset(frame, 0, sizeof frame);
    u64* r = (u64*)frame;
    _Alignas(16) struct { u32 mode; u32 pad; u64 run, lh, cur_ptr; } it = {0, 0, run, lh, cur_ptr};
    u64 ret_va = EB + 0x8DB312ull;
    memcpy(frame + 256, &ret_va, 8);
    r[2] = (u64)(uintptr_t)&it;
    r[14] = (u64)cp;
    float xmm[128] = {0};
    on_glyph_lookup(r, xmm);
    return (u16)(r[14] & 0xFFFFu);
}

static u16 call_glyph_lookup_mode1(u16 cp, const u16* cur, const u16* end) {
    struct { u32 mode; u32 pad; u64 cur_ptr, end_ptr, pad2; } iter = {
        1, 0, (u64)(uintptr_t)cur, (u64)(uintptr_t)end, 0
    };
    u8 frame[300];
    memset(frame, 0, sizeof frame);
    u64* regs = (u64*)frame;
    regs[2] = (u64)(uintptr_t)&iter;
    regs[14] = (u64)cp;
    u64 ret_va = EB + 0x8DB312ull;
    memcpy(frame + 256, &ret_va, 8);
    float xmm[128] = {0};
    on_glyph_lookup(regs, xmm);
    return (u16)(regs[14] & 0xFFFFu);
}

static void test_dual_device_glyphs_and_tower_menus(void) {
    force_dev(D1_INPUT_DEV_KBM);
    atomic_store_explicit(&g_on_controller_layout, 0, memory_order_relaxed);
    atomic_store_explicit(&g_cui_ui_mode, (int)D1_UI_MODE_CURSOR, memory_order_relaxed);
    __atomic_store_n(&g_cui_ms, now_ms(), __ATOMIC_RELAXED);

    // 1. Tower Bounty Tracker / Vendor "[X] Accept" in CURSOR menu -> [LMB] (NOT [Enter]!),
    //    while "[X] Accept" in a MODAL dialog -> [Enter], and Frame-0 "[X] Set Screen Bounds" -> [Enter].
    static const u16 s_accept[] = {0xE000, ' ', 'A', 'c', 'c', 'e', 'p', 't'};
    static const u16 s_bounds[] = {0xE000, ' ', 'S', 'e', 't', ' ', 'S', 'c', 'r', 'e', 'e', 'n', ' ', 'B', 'o', 'u', 'n', 'd', 's'};
    assert(call_glyph_lookup_mode1(0xE000u, s_accept, s_accept + 8) == D1_PC_CP_LMB);
    assert(call_glyph_lookup_mode1(0xE000u, s_bounds, s_bounds + 19) == D1_PC_CP_ENTER);
    atomic_store_explicit(&g_cui_ui_mode, (int)D1_UI_MODE_MODAL, memory_order_relaxed);
    assert(call_glyph_lookup_mode1(0xE000u, s_accept, s_accept + 8) == D1_PC_CP_ENTER);
    atomic_store_explicit(&g_cui_ui_mode, (int)D1_UI_MODE_CURSOR, memory_order_relaxed);

    // 2. Standalone [L1] / [R1] in ANY cursor menu (Tower vendors, Vault, Postmaster, Character,
    //    Inventory, Settings, etc.) -> [A] / [D], never Grenade (Q) / Melee (C).
    static const u16 s_l1[] = {0xE008};
    static const u16 s_r1[] = {0xE009};
    assert(call_glyph_lookup_mode1(0xE008u, s_l1, s_l1 + 1) == D1_PC_CP_A);
    assert(call_glyph_lookup_mode1(0xE009u, s_r1, s_r1 + 1) == D1_PC_CP_A + ('D' - 'A'));
    // In gameplay HUD (mode NONE), standalone [L1]/[R1] -> Grenade (Q) / Melee (C).
    atomic_store_explicit(&g_cui_ui_mode, (int)D1_UI_MODE_NONE, memory_order_relaxed);
    assert(call_glyph_lookup_mode1(0xE008u, s_l1, s_l1 + 1) == D1_PC_CP_A + ('Q' - 'A'));
    assert(call_glyph_lookup_mode1(0xE009u, s_r1, s_r1 + 1) == D1_PC_CP_A + ('C' - 'A'));
    atomic_store_explicit(&g_cui_ui_mode, (int)D1_UI_MODE_CURSOR, memory_order_relaxed);

    // 3. Subclass tooltips "Binds to [L1]", "Binds to [R1]", "Binds to [X]", and
    //    "Binds to [L1] + [R1]" resolve dynamically from live keybinds (and reflect live swaps).
    static const u16 s_bind_gren[] = {'B','i','n','d','s',' ','t','o',' ',0xE008};
    static const u16 s_bind_mel[]  = {'B','i','n','d','s',' ','t','o',' ',0xE009};
    static const u16 s_bind_jmp[]  = {'B','i','n','d','s',' ','t','o',' ',0xE000};
    static const u16 s_sup[]       = {0xE008, ' ', '+', ' ', 0xE009};
    for (int i = 0; i < 9; i++) call_glyph_lookup_mode1(s_bind_gren[i], &s_bind_gren[i], s_bind_gren + 10);
    assert(call_glyph_lookup_mode1(0xE008u, &s_bind_gren[9], s_bind_gren + 10) == D1_PC_CP_A + ('Q' - 'A'));
    for (int i = 0; i < 9; i++) call_glyph_lookup_mode1(s_bind_mel[i], &s_bind_mel[i], s_bind_mel + 10);
    assert(call_glyph_lookup_mode1(0xE009u, &s_bind_mel[9], s_bind_mel + 10) == D1_PC_CP_A + ('C' - 'A'));
    for (int i = 0; i < 9; i++) call_glyph_lookup_mode1(s_bind_jmp[i], &s_bind_jmp[i], s_bind_jmp + 10);
    assert(call_glyph_lookup_mode1(0xE000u, &s_bind_jmp[9], s_bind_jmp + 10) == D1_PC_CP_SPACE);
    assert(call_glyph_lookup_mode1(s_sup[0], &s_sup[0], s_sup + 5) == D1_PC_CP_A + ('F' - 'A'));
    assert(call_glyph_lookup_mode1(s_sup[1], &s_sup[1], s_sup + 5) == D1_PC_CP_EMPTY);
    assert(call_glyph_lookup_mode1(s_sup[2], &s_sup[2], s_sup + 5) == D1_PC_CP_EMPTY);
    assert(call_glyph_lookup_mode1(s_sup[3], &s_sup[3], s_sup + 5) == D1_PC_CP_EMPTY);
    assert(call_glyph_lookup_mode1(s_sup[4], &s_sup[4], s_sup + 5) == D1_PC_CP_EMPTY);

    // Singly-linked multi-run "Binds to " -> [L1] and "Binds to " -> [X] (+8 intentionally zero).
    u8 sl_head[16] = {0}, r_pre[0x40] = {0}, r_a[0x40] = {0};
    u64 lh = (u64)(uintptr_t)sl_head;
    u64 rp = (u64)(uintptr_t)(r_pre + 0x20);
    u64 ra = (u64)(uintptr_t)(r_a + 0x20);
    static const u16 t_pre[] = {'B','i','n','d','s',' ','t','o',' '};
    static const u16 t_l1[] = {0xE008};
    static const u16 t_x[] = {0xE000};
    *(u64*)lh = rp; *(u64*)rp = ra; *(u64*)ra = lh;
    *(u64*)(rp - 0x10) = (u64)(uintptr_t)t_pre; *(u32*)(rp - 0x08) = 9;
    *(u64*)(ra - 0x10) = (u64)(uintptr_t)t_l1;  *(u32*)(ra - 0x08) = 1;
    assert(call_glyph_lookup_render(0xE008u, ra, lh, (u64)(uintptr_t)&t_l1[0]) == D1_PC_CP_A + ('Q' - 'A'));
    *(u64*)(ra - 0x10) = (u64)(uintptr_t)t_x;   *(u32*)(ra - 0x08) = 1;
    assert(call_glyph_lookup_render(0xE000u, ra, lh, (u64)(uintptr_t)&t_x[0]) == D1_PC_CP_SPACE);

    // Live swap Grenade <-> Super reflects immediately!
    g_set.keys[D1_KEY_GRENADE][0] = 9;  // F
    g_set.keys[D1_KEY_SUPER][0] = 20;   // Q
    *(u64*)(ra - 0x10) = (u64)(uintptr_t)t_l1;
    assert(call_glyph_lookup_render(0xE008u, ra, lh, (u64)(uintptr_t)&t_l1[0]) == D1_PC_CP_A + ('F' - 'A'));
    assert(call_glyph_lookup_mode1(s_sup[0], &s_sup[0], s_sup + 5) == D1_PC_CP_A + ('Q' - 'A'));
    g_set.keys[D1_KEY_GRENADE][0] = 0;
    g_set.keys[D1_KEY_SUPER][0] = 0;

    // 4. Gamepad and Button Layout preserve authentic PS4 codepoints.
    force_dev(D1_INPUT_DEV_GAMEPAD);
    assert(call_glyph_lookup_mode1(0xE008u, s_l1, s_l1 + 1) == 0xE008u);
    force_dev(D1_INPUT_DEV_KBM);
    atomic_store_explicit(&g_on_controller_layout, 1, memory_order_relaxed);
    assert(call_glyph_lookup_mode1(0xE008u, s_l1, s_l1 + 1) == 0xE008u);
    atomic_store_explicit(&g_on_controller_layout, 0, memory_order_relaxed);

    // 5. Targeted live invalidation on device switch & cvars reload touches ONLY glyph widgets.
    u64 mgr = EB + VA_CUI_MGR;
    static _Alignas(16) u8 screen_live[0x600], w_glyph[0x240], w_plain[0x240], lay_g[0x80], lay_p[0x80];
    static _Alignas(16) u8 rh_g[16], rn_g[0x40], rh_p[16], rn_p[0x40];
    static const u16 txt_g[] = {0xE000, ' ', 'S', 'e', 't'};
    static const u16 txt_p[] = {'S', 'e', 't', 't', 'i', 'n', 'g', 's'};
    memset(screen_live, 0, sizeof screen_live);
    memset(w_glyph, 0, sizeof w_glyph); memset(w_plain, 0, sizeof w_plain);
    memset(rh_g, 0, sizeof rh_g); memset(rn_g, 0, sizeof rn_g);
    memset(rh_p, 0, sizeof rh_p); memset(rn_p, 0, sizeof rn_p);
    u64 rnode_g = (u64)(uintptr_t)(rn_g + 0x20);
    *(u64*)rh_g = rnode_g; *(u64*)rnode_g = (u64)(uintptr_t)rh_g;
    *(u64*)(rnode_g - 0x10) = (u64)(uintptr_t)txt_g; *(u32*)(rnode_g - 0x08) = 5;
    u64 rnode_p = (u64)(uintptr_t)(rn_p + 0x20);
    *(u64*)rh_p = rnode_p; *(u64*)rnode_p = (u64)(uintptr_t)rh_p;
    *(u64*)(rnode_p - 0x10) = (u64)(uintptr_t)txt_p; *(u32*)(rnode_p - 0x08) = 8;
    u64 s_live = (u64)(uintptr_t)screen_live;
    *(u32*)(s_live + CUI_SCREEN_FLAGS) = 0x04u;
    u64 head = s_live + CUI_WIDGET_CHILDS;
    u64 wg_node = (u64)(uintptr_t)(w_glyph + CUI_WIDGET_NODE);
    u64 wp_node = (u64)(uintptr_t)(w_plain + CUI_WIDGET_NODE);
    *(u64*)head = wg_node; *(u64*)wg_node = wp_node; *(u64*)wp_node = head;
    *(u64*)(w_glyph + CUI_WIDGET_CHILDS) = (u64)(uintptr_t)(w_glyph + CUI_WIDGET_CHILDS);
    *(u64*)(w_plain + CUI_WIDGET_CHILDS) = (u64)(uintptr_t)(w_plain + CUI_WIDGET_CHILDS);
    *(u64*)w_glyph = EB + CUI_TEXT_VT; w_glyph[CUI_WIDGET_FLAGS] = 0x01;
    *(u64*)(w_glyph + CUI_TEXT_RICH) = (u64)(uintptr_t)rh_g;
    *(u64*)(w_glyph + CUI_TEXT_LAYOUT) = (u64)(uintptr_t)lay_g;
    w_glyph[0x112] = 8; w_glyph[0x187] = 10;
    *(u64*)w_plain = EB + CUI_TEXT_VT; w_plain[CUI_WIDGET_FLAGS] = 0x01;
    *(u64*)(w_plain + CUI_TEXT_RICH) = (u64)(uintptr_t)rh_p;
    *(u64*)(w_plain + CUI_TEXT_LAYOUT) = (u64)(uintptr_t)lay_p;
    w_plain[0x112] = 8; w_plain[0x187] = 20;
    cui_list_init(mgr + CUI_WIN0_LIST_OFF);
    cui_list_init(mgr + CUI_WIN1_LIST_OFF);
    cui_list_push_top(mgr + CUI_WIN1_LIST_OFF, s_live);
    *(u64*)(mgr + CUI_WIN1_MASK_OFF) = 1ull;
    u64 r_cui[16] = {0}; r_cui[1] = mgr; float xmm[128] = {0};
    g_last_glyph_ctx = -1;
    force_dev(D1_INPUT_DEV_GAMEPAD);
    on_cui_update(r_cui, xmm);
    force_dev(D1_INPUT_DEV_KBM);
    on_cui_update(r_cui, xmm);
    assert(w_glyph[0x112] == 4 && *(u64*)(w_glyph + CUI_TEXT_LAYOUT) == 0 && w_glyph[0x187] == 11);
    assert(w_plain[0x112] == 8 && *(u64*)(w_plain + CUI_TEXT_LAYOUT) == (u64)(uintptr_t)lay_p && w_plain[0x187] == 20);
    w_glyph[0x112] = 8; *(u64*)(w_glyph + CUI_TEXT_LAYOUT) = (u64)(uintptr_t)lay_g;
    g_test_keys_gen++;
    on_cui_update(r_cui, xmm);
    assert(w_glyph[0x112] == 4 && *(u64*)(w_glyph + CUI_TEXT_LAYOUT) == 0 && w_glyph[0x187] == 12);
    assert(w_plain[0x112] == 8 && w_plain[0x187] == 20);
}

int main(void) {
    test_active_device();
    test_cui_focus_and_modals();
    test_kbm_gameplay_and_layout_immunity();
    test_dual_device_glyphs_and_tower_menus();
    puts("PASS: active device, CUI modal routing, direct KBM action slots, layout immunity, and PC keycap glyphs");
    return 0;
}
