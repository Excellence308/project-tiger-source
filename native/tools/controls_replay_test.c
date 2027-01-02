// SPDX-License-Identifier: GPL-2.0-or-later
// Replay authored SDL input through the native event handler and pad poller without opening SDL.
// Guest camera/subclass/UI state is not emulated. SDL scancodes and button bits are inputs/outputs.
#define _GNU_SOURCE
#include <assert.h>
#ifdef NDEBUG
#error assertions required
#endif
#include <time.h>
static long replay_ms=123;
static int replay_time(clockid_t id,struct timespec *t) { (void)id; t->tv_sec=1000+replay_ms/1000; t->tv_nsec=replay_ms%1000*1000000; return 0; }
#define clock_gettime replay_time
#include "../src/input.c"
#include "../src/d1mouse.c"
int d1_mods_loading(void) { return 0; }
#include "../src/settings.c"
#undef clock_gettime

// Only the two cursor coordinates consumed by on_cursor are mapped in this mock.
static struct { u8 unused[0x350]; float xy[2]; } menu_cursor;
static u8 holder_data[0x220]; // the Guardian's weapon holder: only the Super weapon's slot is read
int d1_mem_valid(u64 addr,u64 len) {
    return (addr==(uintptr_t)menu_cursor.xy && len==sizeof menu_cursor.xy) || (addr==(uintptr_t)holder_data+0x218 && len==8);
}
static int sunbreaker;
int d1_abilities_sunbreaker(void) { return sunbreaker; }
static bool keys[512];
static int panel;
static int render_h=1080;
int d1_render_height(void) { return render_h; }
int d1_render_width(void) { return render_h * 16 / 9; }
static int prompts_pad=-1; // what the prompts were last told was used
void d1_prompts_input(int pad) { prompts_pad=pad; }
static int orbit_vis;
int d1_prompts_orbit_visible(void) { return orbit_vis; }

static const bool *key_state(int *n) { *n=512; return keys; }
static bool mock_pad_btn[32];
static s16 mock_pad_axis[8];
static bool mock_pad_connected(void *p) { (void)p; return true; }
static bool mock_pad_get_btn(void *p, int b) { (void)p; return b >= 0 && b < 32 ? mock_pad_btn[b] : false; }
static s16 mock_pad_get_axis(void *p, int a) { (void)p; return a >= 0 && a < 8 ? mock_pad_axis[a] : 0; }


// no mods (tools/mods_glue_test.c has them)
void d1_mods_start(void) {}
void d1_mods_stop(void) {}
int d1_mods_captured(void) { return 0; }
int d1_mods_key(u16 sc,int down,int repeat,u16 mod) { (void)sc;(void)down;(void)repeat;(void)mod;return 0; }
void d1_mods_mask(bool *k,int n) { (void)k;(void)n; }
void d1_mods_focus(int f) { (void)f; }
void d1_mods_text(const char *s) { (void)s; }
int d1_mods_wheel(float y) { (void)y;return 0; }
void d1_abilities_frame(u64 mgr) { (void)mgr; }
void d1_sprint_frame(void) {}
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
void d1_travel_frame(void) {}
int d1_ui_typing(void) { return 0; }
void d1_ui_text(const char *s) { (void)s; }

int d1_ui_open(void) { return panel; }
void d1_ui_toggle(void) { panel=!panel; }
void d1_ui_key(u16 sc) { (void)sc; }
static int hot_capture, shots, teleports, tele_on;
int d1_ui_capturing_hotkey(void) { return hot_capture; }
void d1_ui_mouse_move(float x,float y) { (void)x;(void)y; }
void d1_ui_mouse_button(int b,int down) { (void)b;(void)down; }
void d1_ui_wheel(float y) { (void)y; }
void d1_capture_request(void) {}
void d1_shot_request(void) { shots++; }
void d1_shot_key(void) { shots++; }
void d1_ui_mark(void) {}
void d1_log(const char *fmt,...) { (void)fmt; }
int d1_ui_invite_key(int key,int down) { (void)key;(void)down;return 0; }
void d1_ui_invite_poll(void) {}
void d1_bots_poll(void) {}
int d1_ui_bots_click(float nx, float ny) { (void)nx; (void)ny; return 0; }
void d1_ui_teleport_status(const char *s){(void)s;}
float d1_ui_teleport_distance(void){return 0;}
void d1_teleport(float metres,char *status,int n){(void)metres;(void)status;(void)n;teleports++;}
int d1_teleport_on(void){return tele_on;}

// The event bytes are authored SDL3 ABI records, not traces from a player.
static void event(u32 type,int button,float x,float y) {
    union { u32 aligned[32]; u8 raw[128]; } e={0};
    memcpy(e.raw,&type,4);
    if(type==0x400) { memcpy(e.raw+36,&x,4); memcpy(e.raw+40,&y,4); }
    if(type==0x401 || type==0x402) {e.raw[24]=(u8)button; e.raw[25]=type==0x401;}
    if(type==0x403) memcpy(e.raw+28,&y,4);
    handle_event(e.raw);
}
static void key_down(u32 sc) {
    union { u32 aligned[32]; u8 raw[128]; } e={0};
    u32 type=0x300;
    memcpy(e.raw,&type,4); memcpy(e.raw+24,&sc,4);
    handle_event(e.raw);
}
static PadState sample(void) {
    PadState s={0,128,128,128,128,0,0};
    D1KbmGameplayState gp={0};
    poll_kbm(&gp, &s);
    if (gp.move_fb > 0.5f) s.ly = 0; else if (gp.move_fb < -0.5f) s.ly = 255;
    if (gp.move_lr > 0.5f) s.lx = 0; else if (gp.move_lr < -0.5f) s.lx = 255;
    if (gp.actions & (1u << D1_ACT_FIRE))    { s.buttons |= B_R2; s.r2 = 255; }
    if (gp.actions & (1u << D1_ACT_AIM))     { s.buttons |= B_L2; s.l2 = 255; }
    if (gp.actions & (1u << D1_ACT_GRENADE)) s.buttons |= B_L1;
    if (gp.actions & (1u << D1_ACT_MELEE))   s.buttons |= B_R1;
    if (gp.actions & (1u << D1_ACT_JUMP))    s.buttons |= B_CROSS;
    if (gp.actions & (1u << D1_ACT_CROUCH))  s.buttons |= B_CIRCLE;
    if (gp.actions & (1u << D1_ACT_RELOAD))  s.buttons |= B_SQUARE;
    if (gp.actions & (1u << D1_ACT_SWITCH))  s.buttons |= B_TRIANGLE;
    return s;
}
// Every key that did something before vehicle and sword controls existed (what it pressed then, in any of
// these four), and what it presses now. A difference needs a reason.
#define LSU (1u << 28)
#define LSD (1u << 29)
#define LSL (1u << 30)
#define LSR (1u << 31)
static u32 pressed(u16 code, int ctx) {
    u64 r[16] = {0};
    replay_ms += 400;  // past a dodge's double tap
    memset(keys, 0, sizeof keys);
    g_cursor_ms = 0; g_mb = 0; g_gp_wheel_until = g_wheel_until = 0;
    if (ctx) { r[12] = (u64)ctx; on_gameplay_layout_flags(r, NULL); }
    else { g_vehicle_ctx_ms = 0; g_cursor_ms = now_ms(); }  // 0: a cursor menu
    sample();  // releases Esc's and the mouse's latches
    if (code == D1_BIND_MWU) event(0x403, 0, 0, 1);
    else if (d1_bind_is_mouse(code)) event(0x401, code == D1_BIND_LMB ? 1 : code == D1_BIND_MMB ? 2 : code == D1_BIND_RMB ? 3 : code == D1_BIND_MB4 ? 4 : 5, 0, 0);
    else keys[code] = 1;
    PadState s = {0, 128, 128, 128, 128, 0, 0};
    D1KbmGameplayState gp = {0};
    poll_kbm(&gp, &s);
    if (ctx) kbm_apply_to_pad(&gp, &s, now_ms());
    u32 got = s.buttons;
    got |= (s.ly == 0 ? LSU : 0) | (s.ly == 255 ? LSD : 0) | (s.lx == 0 ? LSL : 0) | (s.lx == 255 ? LSR : 0);
    keys[code < 512 ? code : 0] = 0;
    if (d1_bind_is_mouse(code) && code != D1_BIND_MWU) event(0x402, code == D1_BIND_LMB ? 1 : code == D1_BIND_MMB ? 2 : code == D1_BIND_RMB ? 3 : code == D1_BIND_MB4 ? 4 : 5, 0, 0);
    return got;
}
static void every_old_key(void) {
    enum { FOOT, VEH, ARMED, SWORD, MENU, N };
    static const int ctx[N] = {0x01, 0x20, 0x10, 0x80, 0};
    static const char* const where[N] = {"on foot", "vehicle", "armed vehicle", "sword", "menu"};
    static const struct { u16 code; u32 before_play, before_menu; u32 now[N]; const char* why; } rows[] = {
#define SAME(c, p, m) {c, p, m, {p, p, p, p, m}, NULL}
        SAME(26, LSU, B_UP), SAME(22, LSD, B_DOWN), SAME(4, LSL, B_L1), SAME(7, LSR, B_R1),  // W S A D
        {224, B_CIRCLE, 0, {B_CIRCLE, 0, 0, B_CIRCLE, 0}, "Ctrl Crouch does not honk on vehicles"},
        {21, B_SQUARE, B_SQUARE, {B_SQUARE, 0, 0, B_SQUARE, 0}, "R Reload does not dismount vehicles or dismantle in cursor menus"},
        SAME(18, 0, 0),                                                                      // O
        {20, B_L1, 0, {B_L1, 0, 0, B_L1, B_R2}, "Q Grenade does not dodge on vehicles; Q compares (R2) in cursor menus"},
        {9, B_L1 | B_R1, 0, {B_L1 | B_R1, B_CIRCLE, B_CIRCLE, B_L1 | B_R1, B_SQUARE}, "F honks on vehicles instead of leaking Super; F dismantles (Square) in cursor menus"},
        {30, B_TRIANGLE, B_TRIANGLE, {B_TRIANGLE, 0, 0, B_TRIANGLE, B_TRIANGLE}, "1 does not leak Triangle in vehicles"},
        {31, B_TRIANGLE, 0, {B_TRIANGLE, 0, 0, B_TRIANGLE, 0}, "2 does not leak Triangle in vehicles"},
        {32, B_TRIANGLE, 0, {B_TRIANGLE, 0, 0, B_TRIANGLE, 0}, "3 does not leak Triangle in vehicles"},
        SAME(D1_BIND_MMB, B_R3, 0),
        {D1_BIND_MB4, B_SQUARE, 0, {B_SQUARE, 0, 0, B_SQUARE, 0}, "unbound Mouse 4 does not dismount vehicles"},
        {D1_BIND_MB5, B_CIRCLE, B_CIRCLE, {B_CIRCLE, 0, 0, B_CIRCLE, B_CIRCLE}, "unbound Mouse 5 does not honk on vehicles"},
        SAME(58, B_OPTIONS, B_OPTIONS), SAME(12, B_OPTIONS, B_OPTIONS), SAME(43, B_TOUCHPAD, B_TOUCHPAD),
        SAME(41, B_OPTIONS, B_CIRCLE), SAME(40, 0, B_CROSS), SAME(29, 0, B_L2), SAME(27, 0, B_R2),  // Esc Enter Z X
        {D1_BIND_MWU, B_TRIANGLE, B_UP, {B_TRIANGLE, 0, 0, B_TRIANGLE, B_UP}, "unbound wheel does not leak Triangle in vehicles"},
        {44, B_CROSS, 0, {B_CROSS, B_SQUARE, B_SQUARE, B_CROSS, 0}, "Space leaves a vehicle"},
        {225, B_L3, B_L3, {B_L3, B_R2, 0, B_L3, 0}, "Shift brakes an unarmed vehicle and stays quiet on armed ones; in menus a short press does nothing (a hold locks)"},
        SAME(8, 0, B_L2),                                                                    // E does not dismount vehicles
        {6, B_R1, 0, {B_R1, 0, 0, B_L2, 0}, "C blocks with a sword and does not dodge on vehicles"},
        {D1_BIND_LMB, B_R2, B_CROSS, {B_R2, B_R2, B_R2, B_R1, B_CROSS}, "left button: light attack with a sword"},
        {D1_BIND_RMB, B_L2, B_TRIANGLE, {B_L2, B_L2, B_L2, B_R2, B_TRIANGLE}, "right button: heavy attack with a sword"},
        {82, B_UP, B_UP, {B_UP, B_UP, B_UP, B_UP, LSU}, "arrows move the menu cursor"},
        {81, B_DOWN, B_DOWN, {B_DOWN, B_DOWN, B_DOWN, B_DOWN, LSD}, "arrows move the menu cursor"},
        {80, B_LEFT, B_LEFT, {B_LEFT, B_LEFT, B_LEFT, B_LEFT, LSL}, "arrows move the menu cursor"},
        {79, B_RIGHT, B_RIGHT, {B_RIGHT, B_RIGHT, B_RIGHT, B_RIGHT, LSR}, "arrows move the menu cursor"},
#undef SAME
    };
    d1_settings_default_keys();
    int bad = 0;
    for (unsigned i = 0; i < sizeof rows / sizeof *rows; i++) {
        int differs = 0;
        for (int c = 0; c < N; c++) {
            u32 got = pressed(rows[i].code, ctx[c]), want = rows[i].now[c];
            if (got != want) { printf("key %u %s: %08x, expected %08x\n", rows[i].code, where[c], got, want); bad++; }
            differs |= want != (c == MENU ? rows[i].before_menu : rows[i].before_play);
        }
        assert(differs == (rows[i].why != NULL));
    }
    assert(!bad);
    // An emote on a key that is not an arrow stays the D-pad in menus.
    g_set.keys[D1_KEY_EMOTE_UP][0] = 10;
    assert(pressed(10, 0) == B_UP);
    d1_settings_default_keys();
    g_cursor_ms = 0; g_gp_wheel_until = 0; g_vehicle_ctx_ms = 0;
    memset(keys, 0, sizeof keys);
}
int main(void) {
    pSDL_GetKeyboardState=key_state; d1_settings_default_keys(); d1_settings_default_mouse(); g_rel=1;
    g_installed=1; g_native_look_ok=1; g_kbm_gp_ok=1; g_last_look_ms=now_ms(); // authored active-look state, not a guest hook
    event(0x400,0,12,-4); assert(g_dx==12 && g_dy==-4);
    float sy,sp,fy,fp; int active;
    d1_mouse_pending_angles(&sy,&sp,&fy,&fp,&active); assert(active && sy!=0 && sp!=0);
    keys[26]=1; // W
    event(0x401,1,0,0); event(0x400,0,12,-4);
    PadState s=sample(); assert(s.ly==0 && s.r2==255 && s.buttons==B_R2 && g_dx==24 && g_dy==-8);
    float my,mp;
    d1_mouse_pending_angles(&my,&mp,&fy,&fp,&active); assert(active && my==2*sy && mp==2*sp);
    event(0x402,1,0,0); s=sample(); assert(s.ly==0 && !s.r2 && !s.buttons);
    keys[26]=0; keys[20]=1; s=sample(); assert(s.buttons==B_L1); // Q is grenade, not jump
    keys[20]=0; keys[44]=1; s=sample(); assert(s.buttons==B_CROSS);
    keys[44]=0;
    int grenade=-1;
    for(int i=0;i<D1_NACT;i++) if(!strcmp(d1_actions[i].name,"Grenade"))grenade=i;
    assert(grenade>=0); g_set.keys[grenade][0]=10; // remap to G
    assert(!strcmp(d1_key_name(g_set.keys[grenade][0]),"G"));
    keys[20]=1;assert(!sample().buttons);keys[20]=0;keys[10]=1;assert(sample().buttons==B_L1);keys[10]=0;
    g_cursor_ms=now_ms(); event(0x401,1,0,0); assert(sample().buttons==B_CROSS);event(0x402,1,0,0);
    // In cursor menus / countdowns, Ctrl (224, Crouch) and Space (44, Jump) must NOT cancel or click;
    // Esc (41) cancels, F (9) holds Square (Dismantle / Discard / Abandon), Q (20) holds R2
    // (Compare), E (8, Interact) holds L2 (Show Damage Types), and R (21) does not leak Square.
    keys[224]=1; assert(!(sample().buttons & B_CIRCLE)); keys[224]=0;
    keys[44]=1; assert(!(sample().buttons & B_CROSS)); keys[44]=0;
    keys[41]=1; assert(sample().buttons & B_CIRCLE);
    // Holding Esc across a UI -> NONE transition (e.g. closing Solar System back to Orbit)
    // must NOT leak into B_OPTIONS and bounce into Character screen until Esc is released!
    g_cursor_ms=0; assert(!(sample().buttons & B_OPTIONS));
    keys[41]=0; assert(!sample().buttons);
    // Conversely, pressing Esc in gameplay (NONE) opens Menu (B_OPTIONS) and holding it as the
    // menu opens (CURSOR) must NOT immediately emit B_CIRCLE and close the menu!
    keys[41]=1; assert(sample().buttons & B_OPTIONS);
    g_cursor_ms=now_ms(); assert(!(sample().buttons & B_CIRCLE));
    keys[41]=0;
    keys[8]=1; s=sample(); assert((s.buttons & B_L2) && s.l2==255 && !(s.buttons & B_TRIANGLE)); keys[8]=0;
    // Inventory / cursor menu Lock/Unlock Item (R3) is Destiny 2 PC's Shift (Left/Right), and Hide Menu (L3)
    // is Ctrl, each only after a short hold (a tap, or Shift+Tab, must not unlock an item); never in-world
    // Highlight Player (D1_KEY_R3, e.g. G) and never Sprint's L3.
#define HELD(code) (keys[code]=1, g_cursor_ms=now_ms(), (void)sample(), replay_ms+=250, g_cursor_ms=now_ms(), s=sample(), keys[code]=0, (void)sample(), s)
    keys[225]=1; assert(!(sample().buttons & B_R3)); keys[225]=0; (void)sample();  // a tap
    assert(HELD(225).buttons == B_R3);
    assert(HELD(229).buttons == B_R3);
    g_set.keys[D1_KEY_R3][0] = 10; // Destiny 2 cvars.xml default highlight_player = g!unused
    assert(HELD(10).buttons == 0); // G does NOT lock items in cursor menus
    assert(HELD(225).buttons == B_R3);
    // Rebinding Sprint (e.g. Left Alt = 226) neither leaks L3 in menus nor breaks Shift item locking.
    g_set.keys[D1_KEY_SPRINT][0] = 226;
    assert(HELD(226).buttons == 0);
    assert(HELD(225).buttons == B_R3);
    g_set.keys[D1_KEY_SPRINT][0] = 225;
    // Shift or Ctrl a player gave to another action does not also press R3 / L3.
    g_set.keys[D1_KEY_INTERACT][0] = 224;
    assert(HELD(224).buttons == B_L2);
    g_set.keys[D1_KEY_INTERACT][0] = 8;
    // In gameplay (NONE), G still triggers Highlight Player (D1_ACT_R3) and Shift still triggers Sprint (D1_ACT_SPRINT);
    // holding Shift while sprinting into a cursor menu must not toggle item lock until released.
    g_cursor_ms = 0;
    keys[10]=1;
    {
        PadState ps = {0, 128, 128, 128, 128, 0, 0};
        D1KbmGameplayState gp = {0};
        poll_kbm(&gp, &ps);
        assert((gp.actions & (1u << D1_ACT_R3)) != 0);
    }
    keys[10]=0;
    keys[225]=1;
    {
        PadState ps = {0, 128, 128, 128, 128, 0, 0};
        D1KbmGameplayState gp = {0};
        poll_kbm(&gp, &ps);
        assert((gp.actions & (1u << D1_ACT_SPRINT)) != 0);
    }
    g_cursor_ms = now_ms();
    (void)sample(); replay_ms += 250; g_cursor_ms = now_ms();
    assert(!(sample().buttons & B_R3)); // Shift held across NONE -> CURSOR is ignored until let go
    keys[225]=0; (void)sample();
    assert(HELD(225).buttons == B_R3); // a fresh hold locks
    // Ctrl toggles Hide Menu (B_L3, never B_CIRCLE); Ctrl held across NONE -> CURSOR is ignored until released.
    g_cursor_ms = 0; keys[224] = 1; (void)sample();
    g_cursor_ms = now_ms(); (void)sample(); replay_ms += 250; g_cursor_ms = now_ms();
    assert(!(sample().buttons & (B_L3 | B_CIRCLE)));
    keys[224] = 0; (void)sample();
    assert(HELD(224).buttons == B_L3);
    assert(HELD(228).buttons == B_L3);
    // Focus loss marks keys still held as stale: coming back with Shift or Ctrl down locks or hides nothing.
    g_cursor_ms = 0; keys[225] = 1; keys[224] = 1; (void)sample();
    event(0x20F, 0, 0, 0); event(0x20E, 0, 0, 0);
    g_cursor_ms = now_ms(); (void)sample(); replay_ms += 250; g_cursor_ms = now_ms();
    assert(!(sample().buttons & (B_R3 | B_L3)));
    keys[225] = 0; keys[224] = 0; (void)sample();
    g_set.keys[D1_KEY_R3][0] = D1_BIND_MMB;
#undef HELD
    keys[21]=1; s=sample(); assert(s.buttons == 0); keys[21]=0;
    keys[9]=1; s=sample(); assert(s.buttons == B_SQUARE); keys[9]=0;
    keys[20]=1; s=sample(); assert(s.buttons == B_R2 && s.r2==255); keys[20]=0;
    // Swapping Super/Grenade and rebinding Reload keeps F = Dismantle (B_SQUARE) and Q = Compare (B_R2).
    g_set.keys[D1_KEY_SUPER][0] = 20;   // Q
    g_set.keys[D1_KEY_GRENADE][0] = 9;  // F
    g_set.keys[D1_KEY_RELOAD][0] = 23;  // T
    keys[9]=1; assert(sample().buttons == B_SQUARE); keys[9]=0;
    keys[20]=1; s=sample(); assert(s.buttons == B_R2 && s.r2==255); keys[20]=0;
    keys[23]=1; assert(sample().buttons == 0); keys[23]=0;
    d1_settings_default_keys();
    // Holding F or Q across NONE -> CURSOR is ignored until released; so is a key still held after focus loss.
    g_cursor_ms = 0; keys[9] = 1; keys[20] = 1; (void)sample();
    g_cursor_ms = now_ms();
    assert(!(sample().buttons & (B_SQUARE | B_R2)));
    keys[9] = 0; keys[20] = 0; (void)sample();
    keys[9] = 1; assert(sample().buttons == B_SQUARE); keys[9] = 0;
    keys[20] = 1; s = sample(); assert(s.buttons == B_R2 && s.r2 == 255); keys[20] = 0;
    g_cursor_ms = 0; keys[9] = 1; keys[20] = 1; (void)sample();
    event(0x20F, 0, 0, 0); event(0x20E, 0, 0, 0);
    g_cursor_ms = now_ms();
    assert(!(sample().buttons & (B_SQUARE | B_R2)));  // still held after the window came back: nothing is dismantled
    keys[9] = 0; keys[20] = 0; (void)sample();
    keys[9] = 1; assert(sample().buttons == B_SQUARE); keys[9] = 0;
    // ESDF (F bound to Move right): F switches tab right (B_R1) without dismantling, and R dismantles.
    d1_keys_bind(D1_KEY_RIGHT, 0, 9);
    keys[9] = 1; assert(sample().buttons == B_R1); keys[9] = 0;
    keys[21] = 1; assert(sample().buttons == B_SQUARE); keys[21] = 0;
    d1_settings_default_keys();
    // In cursor menus with mouse enabled, arrow keys move the cursor (lx/ly) instead of emitting D-pad,
    // so keyboard-only players can still navigate Character Select and menus.
    keys[79]=1; s=sample(); assert(s.lx==255 && !(s.buttons & B_RIGHT)); keys[79]=0;
    keys[80]=1; s=sample(); assert(s.lx==0 && !(s.buttons & B_LEFT)); keys[80]=0;
    keys[82]=1; s=sample(); assert(s.ly==0 && !(s.buttons & B_UP)); keys[82]=0;
    keys[81]=1; s=sample(); assert(s.ly==255 && !(s.buttons & B_DOWN)); keys[81]=0;
    // The results screen's CONTINUE is a held Triangle: the right mouse button holds it, E stays L2.
    event(0x401, 3, 0, 0);
    assert(sample().buttons & B_TRIANGLE);
    replay_ms += 400; g_cursor_ms = now_ms();
    assert(sample().buttons & B_TRIANGLE);
    event(0x402, 3, 0, 0); sample();
    // Arrows that move the player keep that meaning in menus instead of moving the cursor.
    g_set.keys[D1_KEY_LEFT][0] = 80;
    keys[80]=1; s=sample(); assert(s.lx == 128 && (s.buttons & B_L1)); keys[80]=0;
    g_set.keys[D1_KEY_LEFT][0] = 4;
    g_cursor_ms=0;

    // The event loop drains queued SDL events before update_relative(). Losing focus must gate
    // input immediately, even if focus returns in that same drain and g_rel never changes.
    u32 sw_before = g_kbm_tap_seq[D1_ACT_SWITCH];
    event(0x20F,0,0,0); event(0x401,1,0,0); event(0x400,0,12,-4); event(0x403,0,0,1);
    event(0x20E,0,0,0); s=sample();
    assert(!s.buttons && !s.r2 && g_dx==24 && g_dy==-8 && g_kbm_tap_seq[D1_ACT_SWITCH]==sw_before);
    // Discard a pending weapon-switch tap on blur as well via tap_flush_seq.
    u32 flush_before = g_kbm_tap_flush_seq;
    event(0x403,0,0,1); assert(g_kbm_tap_seq[D1_ACT_SWITCH]==sw_before+1);
    event(0x20F,0,0,0);event(0x20E,0,0,0);assert(g_kbm_tap_flush_seq==flush_before+1);
    // New events after regaining focus still work.
    event(0x401,1,0,0);event(0x400,0,4,2);s=sample();
    assert(s.r2==255 && g_dx==28 && g_dy==-6);
    // Drive the actual native cursor consumption routine, pointed at synthetic coordinates only.
    u64 regs[2]={0,(uintptr_t)&menu_cursor};
    menu_cursor.xy[0]=20; menu_cursor.xy[1]=40;
    g_cursor_ms=0; on_cursor(regs,NULL); // first menu tick consumes stale travel without moving
    assert(menu_cursor.xy[0]==20 && menu_cursor.xy[1]==40 && !g_dx && !g_dy);
    event(0x400,0,4,-7); on_cursor(regs,NULL);
    assert(menu_cursor.xy[0]==24 && menu_cursor.xy[1]==33 && !g_dx && !g_dy);
    render_h=2160; event(0x400,0,4,-7); on_cursor(regs,NULL); render_h=1080; // twice the space, twice the step
    assert(menu_cursor.xy[0]==32 && menu_cursor.xy[1]==19);
    // The prompts follow the mouse, but not a nudge of it, and not while another window has the focus.
    replay_ms+=500; prompts_pad=1; event(0x400,0,2,1); assert(prompts_pad==1);
    event(0x400,0,12,-4); assert(!prompts_pad);
    replay_ms+=500; prompts_pad=1; for(int i=0;i<12;i++) {replay_ms++; event(0x400,0,1,0);} assert(!prompts_pad); // 1000 reports a second, a count each
    replay_ms+=500; prompts_pad=1; for(int i=0;i<40;i++) {replay_ms++; event(0x400,0,i&1?2:-2,0);} assert(prompts_pad==1); // shaken, not moved
    for(int i=0;i<10;i++) {replay_ms+=200; event(0x400,0,2,0);} assert(prompts_pad==1); // drifting
    prompts_pad=1; event(0x20F,0,0,0); event(0x400,0,12,-4); assert(prompts_pad==1); event(0x20E,0,0,0);
    // Pad buttons left without a key: V is triangle once neither weapon action has one, Z and X are
    // L2 and R2 in menus only, and none of them takes a key that an action has.
    event(0x402,1,0,0); d1_settings_default_keys(); g_cursor_ms=0; s=sample(); assert(!s.buttons);
    keys[29]=1; assert(!sample().buttons); g_cursor_ms=now_ms(); assert(sample().buttons==B_L2); keys[29]=0;
    keys[27]=1; assert(sample().buttons==B_R2); keys[27]=0; g_cursor_ms=0;
    memset(g_set.keys[11],0,sizeof g_set.keys[11]); memset(g_set.keys[12],0,sizeof g_set.keys[12]);
    keys[25]=1; assert(sample().buttons==B_TRIANGLE);
    g_set.keys[grenade][0]=25; assert(!d1_spare_key(SPARE_TRIANGLE) && sample().buttons==B_L1); keys[25]=0;
    // Secondary Jump bound to Wheel Down queues discrete Jump edges (never Switch Weapon),
    // supports high-res fractional wheel accumulation, while unbound Wheel Up queues Switch Weapon.
    d1_settings_default_keys();
    g_cursor_ms = 0;
    g_set.keys[D1_KEY_JUMP][1] = D1_BIND_MWD;
    u32 j0 = g_kbm_tap_seq[D1_ACT_JUMP], sw0 = g_kbm_tap_seq[D1_ACT_SWITCH];
    event(0x403, 0, 0, -1.0f);
    event(0x403, 0, 0, -1.0f); // rapid 2-notch scroll -> 2 distinct jump taps
    assert(g_kbm_tap_seq[D1_ACT_JUMP] == j0 + 2 && g_kbm_tap_seq[D1_ACT_SWITCH] == sw0);
    event(0x403, 0, 0, -0.5f);
    assert(g_kbm_tap_seq[D1_ACT_JUMP] == j0 + 2);
    event(0x403, 0, 0, -0.5f); // fractional Wayland wheel sums to 1 notch
    assert(g_kbm_tap_seq[D1_ACT_JUMP] == j0 + 3);
    event(0x403, 0, 0, 1.0f);  // unbound Wheel Up -> Switch Weapon
    assert(g_kbm_tap_seq[D1_ACT_SWITCH] == sw0 + 1 && g_kbm_tap_seq[D1_ACT_JUMP] == j0 + 3);
    // Return to Orbit (O, scancode 18) only holds Triangle when Ghost Nav Mode is visible.
    keys[18] = 1;
    orbit_vis = 0; assert(!(sample().buttons & B_TRIANGLE));
    orbit_vis = 1; assert(sample().buttons & B_TRIANGLE);
    orbit_vis = 0; keys[18] = 0;

    // Review point 5: Enter confirms (B_CROSS) in CURSOR menus even with Mouse off.
    g_cursor_ms = now_ms();
    g_set.mouse = 0;
    keys[40] = 1; assert(sample().buttons & B_CROSS); keys[40] = 0;
    g_set.mouse = 1;
    g_cursor_ms = 0;

    // Review point 6: when direct KBM gameplay hooks did not match (g_kbm_gp_ok == 0),
    // poll_kbm falls back to PadState directly so keyboard and mouse still work completely.
    g_kbm_gp_ok = 0;
    keys[26] = 1; keys[44] = 1; event(0x401, 1, 0, 0);
    {
        PadState raw_pad = {0, 128, 128, 128, 128, 0, 0};
        D1KbmGameplayState gp = {0};
        poll_kbm(&gp, &raw_pad);
        assert(raw_pad.ly == 0 && (raw_pad.buttons & B_CROSS) && (raw_pad.buttons & B_R2) && raw_pad.r2 == 255);
    }
    keys[26] = 0; keys[44] = 0; event(0x402, 1, 0, 0);
    g_kbm_gp_ok = 1;
    sample(); // poll sees W / Space release before dual-device test

    // Review point 3 & 4: edge-based device switching with both devices held simultaneously over > 1s.
    // A plugged-in controller with a drifted stick (18000) held steadily while W is held on keyboard
    // must NOT ping-pong every 250 ms, and a small desk bump (2, 1) must NOT kick Gamepad off!
    pSDL_GamepadConnected = mock_pad_connected;
    pSDL_GetGamepadButton = mock_pad_get_btn;
    pSDL_GetGamepadAxis = mock_pad_get_axis;
    pad = (void*)1;
    memset(mock_pad_btn, 0, sizeof mock_pad_btn);
    memset(mock_pad_axis, 0, sizeof mock_pad_axis);
    mock_pad_axis[0] = 18000; // steady stick drift past 16000
    {
        PadState ps = {0, 128, 128, 128, 128, 0, 0};
        poll_pad(&ps); // initial rising edge latches drift
        assert(d1_input_active_device() == D1_INPUT_DEV_GAMEPAD);
    }
    // Small mouse bump (2, 1) leaves active device as GAMEPAD (slow walk / aim assist preserved).
    replay_ms += 500;
    event(0x400, 0, 2, 1);
    assert(d1_input_active_device() == D1_INPUT_DEV_GAMEPAD);
    // Press W -> rising edge switches cleanly to KBM. Holding both W and the drifted stick for
    // 1.5 seconds (150 polls x 10 ms) must keep active device pinned to KBM with zero flip-flops!
    replay_ms += 300;
    keys[26] = 1;
    for (int i = 0; i < 150; i++) {
        replay_ms += 10;
        PadState ps = {0, 128, 128, 128, 128, 0, 0};
        D1KbmGameplayState gp = {0};
        poll_kbm(&gp, &ps);
        poll_pad(&ps);
        assert(d1_input_active_device() == D1_INPUT_DEV_KBM);
        assert(gp.move_fb > 0.5f);
    }
    keys[26] = 0;
    // New gamepad button press edge switches back cleanly to GAMEPAD.
    replay_ms += 300;
    mock_pad_btn[0] = true;
    {
        PadState ps = {0, 128, 128, 128, 128, 0, 0};
        D1KbmGameplayState gp = {0};
        poll_kbm(&gp, &ps);
        poll_pad(&ps);
        assert(d1_input_active_device() == D1_INPUT_DEV_GAMEPAD);
    }
    mock_pad_btn[0] = false;
    {
        PadState ps = {0, 128, 128, 128, 128, 0, 0};
        poll_pad(&ps);
    }

    // Second-review point 1: held pad stick + deliberate mouse bump (> 8 px) while KBM holds
    // nothing -> device briefly switches to KBM, then after the 250 ms cooldown the held pad stick
    // reclaims GAMEPAD automatically without needing a new stick delta or button press!
    replay_ms += 300;
    event(0x400, 0, 12, -4); // bump past 8 px switches to KBM
    assert(d1_input_active_device() == D1_INPUT_DEV_KBM);
    replay_ms += 260;
    {
        PadState ps = {0, 128, 128, 128, 128, 0, 0};
        D1KbmGameplayState gp = {0};
        poll_kbm(&gp, &ps); // KBM holds nothing
        poll_pad(&ps);      // held stick (18000) reclaims GAMEPAD
        assert(d1_input_active_device() == D1_INPUT_DEV_GAMEPAD);
    }

    // Second-review point 2: edge inside the 250 ms cooldown is NOT lost!
    // Switch KBM -> GAMEPAD at t=0 (tap pad button), press and hold W 100 ms later -> deferred
    // during cooldown, then takes over automatically once 250 ms elapses without re-pressing W!
    mock_pad_axis[0] = 0;
    {
        PadState ps = {0, 128, 128, 128, 128, 0, 0};
        poll_pad(&ps);
    }
    replay_ms += 300;
    event(0x400, 0, 12, -4); // start on KBM so the pad tap below starts a fresh 250 ms cooldown
    assert(d1_input_active_device() == D1_INPUT_DEV_KBM);
    replay_ms += 300;
    mock_pad_btn[0] = true;
    {
        PadState ps = {0, 128, 128, 128, 128, 0, 0};
        poll_pad(&ps);
        assert(d1_input_active_device() == D1_INPUT_DEV_GAMEPAD);
    }
    mock_pad_btn[0] = false;
    {
        PadState ps = {0, 128, 128, 128, 128, 0, 0};
        poll_pad(&ps);
    }
    replay_ms += 100; // inside 250 ms cooldown
    keys[26] = 1;
    {
        PadState ps = {0, 128, 128, 128, 128, 0, 0};
        D1KbmGameplayState gp = {0};
        poll_kbm(&gp, &ps);
        assert(d1_input_active_device() == D1_INPUT_DEV_GAMEPAD); // still cooling down
    }
    replay_ms += 160; // total 260 ms elapsed, W still held!
    {
        PadState ps = {0, 128, 128, 128, 128, 0, 0};
        D1KbmGameplayState gp = {0};
        poll_kbm(&gp, &ps);
        assert(d1_input_active_device() == D1_INPUT_DEV_KBM); // remembered edge applied!
        assert(gp.move_fb > 0.5f);
    }
    // Symmetric reverse: press and hold pad Cross 100 ms after switching to KBM -> applies at 260 ms!
    keys[26] = 0;
    replay_ms += 100;
    mock_pad_btn[0] = true;
    {
        PadState ps = {0, 128, 128, 128, 128, 0, 0};
        D1KbmGameplayState gp = {0};
        poll_kbm(&gp, &ps);
        poll_pad(&ps);
        assert(d1_input_active_device() == D1_INPUT_DEV_KBM); // still cooling down
    }
    replay_ms += 160;
    {
        PadState ps = {0, 128, 128, 128, 128, 0, 0};
        D1KbmGameplayState gp = {0};
        poll_kbm(&gp, &ps);
        poll_pad(&ps);
        assert(d1_input_active_device() == D1_INPUT_DEV_GAMEPAD); // remembered pad edge applied!
    }
    mock_pad_btn[0] = false;
    pad = NULL;

    // Sparrow / Vehicle controls (Destiny 2 PC defaults + Sparrow Horn):
    // Mount Sparrow via 0x746A81 context mask (bx = 0x20 seated unarmed vehicle).
    d1_settings_default_keys();
    replay_ms += 300;
    event(0x400, 0, 12, -4);
    assert(d1_input_active_device() == D1_INPUT_DEV_KBM);
    u64 r_veh[16] = {0};
    r_veh[12] = 0x0020ull; // mounted Sparrow
    on_gameplay_layout_flags(r_veh, NULL);
    assert(d1_mouse_in_vehicle() == 1);

    // Steering + Boost (RMB -> L2) + Brake/Roll Stabilizer (Left Shift -> R2, NOT L3 Sprint!):
    keys[26] = 1; // W
    event(0x401, 3, 0, 0); // RMB down
    s = sample();
    assert(s.ly == 0 && (s.buttons & B_L2) && s.l2 == 255 && !(s.buttons & B_R2));
    event(0x402, 3, 0, 0); // RMB up
    keys[225] = 1; // Left Shift = Vehicle brake / roll stabilizer
    {
        PadState ps = {0, 128, 128, 128, 128, 0, 0};
        D1KbmGameplayState gp = {0};
        poll_kbm(&gp, &ps);
        assert((gp.actions & (1u << D1_ACT_FIRE)) != 0);
        assert((gp.actions & (1u << D1_ACT_SPRINT)) == 0);
    }
    keys[225] = 0; keys[26] = 0;

    // Primary fire (LMB -> R2):
    event(0x401, 1, 0, 0);
    s = sample();
    assert((s.buttons & B_R2) && s.r2 == 255);
    event(0x402, 1, 0, 0);

    // Exit vehicle: Space (44) triggers Square; on-foot Reload (R), Interact (E), Grenade (Q),
    // Melee (C), and Crouch (Left Ctrl) do NOT leak onto Sparrows!
    keys[44] = 1; assert(sample().buttons == B_SQUARE); keys[44] = 0;
    keys[8] = 1;  assert(!sample().buttons); keys[8] = 0;
    keys[21] = 1; assert(!sample().buttons); keys[21] = 0;
    keys[20] = 1; assert(!sample().buttons); keys[20] = 0;
    keys[6] = 1;  assert(!sample().buttons); keys[6] = 0;

    // Sparrow Horn: F (9) triggers Circle only (never on-foot Super L1+R1); H (11) and Left Ctrl (224) do not honk by default.
    keys[9] = 1;   assert(sample().buttons == B_CIRCLE); keys[9] = 0;
    keys[11] = 1;  assert(!sample().buttons); keys[11] = 0;
    keys[224] = 1; assert(!sample().buttons); keys[224] = 0;

    // Side Dodge Left/Right (Destiny 2 PC behavior):
    // - Vehicle dodge left/right are unbound by default; single tap A/D steers cleanly without dodging;
    // - Double-tap A/D within 260 ms ALWAYS pulses L1/R1 (even with dodge binds unbound!);
    // - Slow taps (> 300 ms apart) never dodge;
    // - Rebinding Vehicle dodge left/right to A/D via d1_keys_bind never steals Move left/right,
    //   never makes A/D dodge on first press, and keeps A/D working in menus;
    // - Dedicated dodge binds (e.g. Q / E) trigger immediately on single press while double-tap A/D still works.
    assert(g_set.keys[D1_KEY_VEH_DODGE_L][0] == 0 && g_set.keys[D1_KEY_VEH_DODGE_R][0] == 0);
    keys[4] = 1; s = sample(); assert(s.lx == 0 && !(s.buttons & B_L1)); keys[4] = 0; sample();
    replay_ms += 350; // slow second tap: still steering only (refresh live 30 Hz vehicle ctx)
    on_gameplay_layout_flags(r_veh, NULL);
    keys[4] = 1; s = sample(); assert(s.lx == 0 && !(s.buttons & B_L1)); keys[4] = 0; sample();
    replay_ms += 120; // fast double-tap A -> Dodge Left (L1)!
    on_gameplay_layout_flags(r_veh, NULL);
    keys[4] = 1; s = sample(); assert((s.buttons & B_L1) != 0); keys[4] = 0;
    replay_ms += 100; on_gameplay_layout_flags(r_veh, NULL);
    s = sample(); assert(!(s.buttons & B_L1)); // pulse expires cleanly

    keys[7] = 1; s = sample(); assert(s.lx == 255 && !(s.buttons & B_R1)); keys[7] = 0; sample();
    replay_ms += 120; // fast double-tap D -> Dodge Right (R1)!
    on_gameplay_layout_flags(r_veh, NULL);
    keys[7] = 1; s = sample(); assert((s.buttons & B_R1) != 0); keys[7] = 0;
    replay_ms += 100; on_gameplay_layout_flags(r_veh, NULL);
    s = sample(); assert(!(s.buttons & B_R1));

    // Rebinding dodge left/right to A/D via d1_keys_bind keeps Move left/right intact and still requires double-tap:
    d1_keys_bind(D1_KEY_VEH_DODGE_L, 0, 4);
    d1_keys_bind(D1_KEY_VEH_DODGE_R, 0, 7);
    assert(g_set.keys[D1_KEY_LEFT][0] == 4 && g_set.keys[D1_KEY_RIGHT][0] == 7);
    replay_ms += 350; on_gameplay_layout_flags(r_veh, NULL);
    keys[4] = 1; s = sample(); assert(s.lx == 0 && !(s.buttons & B_L1)); keys[4] = 0; sample();
    replay_ms += 120; on_gameplay_layout_flags(r_veh, NULL);
    keys[4] = 1; s = sample(); assert((s.buttons & B_L1) != 0); keys[4] = 0;
    replay_ms += 100; on_gameplay_layout_flags(r_veh, NULL); sample();
    // Unbinding dodge left/right still preserves Move left/right and double-tap A/D:
    d1_keys_bind(D1_KEY_VEH_DODGE_L, 0, 0);
    d1_keys_bind(D1_KEY_VEH_DODGE_R, 0, 0);
    assert(g_set.keys[D1_KEY_LEFT][0] == 4 && g_set.keys[D1_KEY_RIGHT][0] == 7);
    replay_ms += 350; on_gameplay_layout_flags(r_veh, NULL);
    keys[4] = 1; s = sample(); assert(s.lx == 0 && !(s.buttons & B_L1)); keys[4] = 0; sample();
    replay_ms += 120; on_gameplay_layout_flags(r_veh, NULL);
    keys[4] = 1; s = sample(); assert((s.buttons & B_L1) != 0); keys[4] = 0;
    replay_ms += 100; on_gameplay_layout_flags(r_veh, NULL); sample();

    // Dedicated dodge bind (Q = 20, E = 8) triggers immediately on single press while double-tap A still works:
    d1_keys_bind(D1_KEY_VEH_DODGE_L, 0, 20);
    d1_keys_bind(D1_KEY_VEH_DODGE_R, 0, 8);
    keys[20] = 1; assert((sample().buttons & B_L1) != 0); keys[20] = 0;
    keys[8] = 1;  assert((sample().buttons & B_R1) != 0); keys[8] = 0;
    replay_ms += 350; on_gameplay_layout_flags(r_veh, NULL);
    keys[4] = 1; s = sample(); assert(s.lx == 0 && !(s.buttons & B_L1)); keys[4] = 0; sample();
    replay_ms += 120; on_gameplay_layout_flags(r_veh, NULL);
    keys[4] = 1; s = sample(); assert((s.buttons & B_L1) != 0); keys[4] = 0;
    replay_ms += 100; on_gameplay_layout_flags(r_veh, NULL); sample();
    d1_settings_default_keys();

    // Stale vehicle context (> 250 ms without 0x746A81, e.g. Orbit/loading) clears automatically:
    replay_ms += 300;
    assert(d1_mouse_in_vehicle() == 0);
    on_gameplay_layout_flags(r_veh, NULL);
    assert(d1_mouse_in_vehicle() == 1);

    // Dismount (bx = 0x01 on-foot): restores on-foot R reload, F super, Shift sprint, Ctrl crouch, Q grenade!
    r_veh[12] = 0x0001ull;
    on_gameplay_layout_flags(r_veh, NULL);
    assert(d1_mouse_in_vehicle() == 0 && d1_mouse_in_sword() == 0);
    keys[21] = 1; assert(sample().buttons & B_SQUARE); keys[21] = 0;
    keys[9] = 1;  assert(sample().buttons == (B_L1 | B_R1)); keys[9] = 0;
    keys[11] = 1; assert(!sample().buttons); keys[11] = 0;

    // Sword / Relic controls (Destiny 2 PC defaults, bx = 0x80):
    // LMB = Light Attack (R1), RMB = Heavy Attack / Slam (R2), C = Block / Guard (L2),
    // on-foot Melee (e.g. V = 25) still hits, and Super/Grenade/Jump/Switch stay active!
    g_set.keys[D1_KEY_MELEE][0] = 25; // V = on-foot melee
    r_veh[12] = 0x0080ull;
    on_gameplay_layout_flags(r_veh, NULL);
    assert(d1_mouse_in_vehicle() == 0 && d1_mouse_in_sword() == 1);
    event(0x401, 1, 0, 0); // LMB -> Light Attack (R1), NOT Heavy Slam (R2)!
    s = sample(); assert(s.buttons == B_R1 && !s.r2);
    event(0x402, 1, 0, 0);
    event(0x401, 3, 0, 0); // RMB -> Heavy Attack / Slam (R2), NOT Block (L2)!
    s = sample(); assert(s.buttons == B_R2 && s.r2 == 255 && !s.l2);
    event(0x402, 3, 0, 0);
    keys[6] = 1; // C -> Block / Guard (L2), NOT Light Attack (R1)!
    s = sample(); assert(s.buttons == B_L2 && s.l2 == 255);
    keys[6] = 0;
    keys[25] = 1; assert(sample().buttons == B_R1); keys[25] = 0; // on-foot Melee (V) still hits
    keys[9] = 1;  assert(sample().buttons == (B_L1 | B_R1)); keys[9] = 0; // Super (F) still works
    keys[44] = 1; assert(sample().buttons == B_CROSS); keys[44] = 0;       // Jump (Space) still works
    keys[30] = 1; assert(sample().buttons == B_TRIANGLE); keys[30] = 0;    // Switch weapon (1) still works
    // Rebinding Block to Mouse 4 must block (L2) without firing unbound Mouse 4 Reload fallback:
    g_set.keys[D1_KEY_SWORD_BLOCK][0] = D1_BIND_MB4;
    event(0x401, 4, 0, 0);
    s = sample(); assert(s.buttons == B_L2 && !(s.buttons & B_SQUARE));
    event(0x402, 4, 0, 0);
    // A Sunbreaker's hammer has the sword's context, but Fire throws it: only while the Super's own weapon is in hand.
    u64 frame[0x150 / 8] = {0};
    frame[1] = (uintptr_t)holder_data; // [rbp-0x148]
    r_veh[11] = (uintptr_t)frame + 0x150;
    u32* super_slot = (u32*)(holder_data + 0x218);
    super_slot[0] = 1; super_slot[1] = 1; sunbreaker = 1;
    on_gameplay_layout_flags(r_veh, NULL);
    assert(!d1_mouse_in_sword());
    event(0x401, 1, 0, 0); s = sample(); assert(s.buttons == B_R2 && s.r2 == 255); event(0x402, 1, 0, 0);
    event(0x401, 3, 0, 0); s = sample(); assert(s.buttons == B_L2); event(0x402, 3, 0, 0);
    super_slot[0] = 0xFFFFFFFFu; on_gameplay_layout_flags(r_veh, NULL); assert(d1_mouse_in_sword()); // the same Guardian's sword
    super_slot[0] = 1; sunbreaker = 0; on_gameplay_layout_flags(r_veh, NULL); assert(d1_mouse_in_sword()); // another subclass's Super
    r_veh[11] = 0;
    // Back to guns (bx = 0x01): LMB fires (R2), RMB aims (L2), V melees (R1).
    r_veh[12] = 0x0001ull;
    on_gameplay_layout_flags(r_veh, NULL);
    assert(d1_mouse_in_sword() == 0);
    event(0x401, 1, 0, 0); s = sample(); assert(s.buttons == B_R2); event(0x402, 1, 0, 0);
    keys[25] = 1; assert(sample().buttons == B_R1); keys[25] = 0;

    // An armed vehicle (0x10): Shift never fires the weapon and on-foot combat keys do not leak.
    d1_settings_default_keys();
    r_veh[12] = 0x0010ull;
    on_gameplay_layout_flags(r_veh, NULL);
    keys[225] = 1; assert(sample().buttons == 0 && d1_mouse_in_vehicle());
    {
        PadState ps = {0, 128, 128, 128, 128, 0, 0};
        D1KbmGameplayState gp = {0};
        poll_kbm(&gp, &ps);
        assert(gp.actions == 0);
    }
    keys[225] = 0;
    g_gp_wheel_btn = 0;
    queue_wheel_bind(225, 1);
    assert(g_gp_wheel_btn == 0);
    g_gp_wheel_until = 0;
    // Grenade's and Melee's keys do not leak into armed vehicle dodges either.
    keys[20] = 1; assert(sample().buttons == 0); keys[20] = 0;
    keys[6] = 1; assert(sample().buttons == 0); keys[6] = 0;

    // ESDF, fire on G, nothing set for vehicles or swords: they follow the player's keys.
    d1_settings_default_keys();
    d1_keys_bind(D1_KEY_FWD, 0, 8);    // E
    d1_keys_bind(D1_KEY_BACK, 0, 7);   // D
    d1_keys_bind(D1_KEY_LEFT, 0, 22);  // S
    d1_keys_bind(D1_KEY_RIGHT, 0, 9);  // F
    d1_keys_bind(D1_KEY_FIRE, 0, 10);  // G
    on_gameplay_layout_flags(r_veh, NULL);
    keys[8] = 1; s = sample(); assert(s.ly == 0 && !s.buttons); keys[8] = 0;    // forward does not dismount
    keys[7] = 1; s = sample(); assert(s.ly == 255 && !s.buttons); keys[7] = 0;  // back does not dodge
    keys[10] = 1; assert(sample().buttons == B_R2); keys[10] = 0;
    replay_ms += 350; on_gameplay_layout_flags(r_veh, NULL);
    keys[22] = 1; assert(!sample().buttons); keys[22] = 0; sample();
    replay_ms += 100;
    keys[22] = 1; assert(sample().buttons == B_L1); keys[22] = 0;  // double-tap of the steering key
    replay_ms += 350;
    r_veh[12] = 0x0080ull;
    on_gameplay_layout_flags(r_veh, NULL);
    keys[10] = 1; assert(sample().buttons == B_R1); keys[10] = 0;  // the Fire key swings

    every_old_key();

    // Exit vehicle (Space) held since before mounting does not dismount; a new press does.
    u64 r_mount[16] = {0};
    {
        replay_ms += 400;
        r_mount[12] = 0x0001; on_gameplay_layout_flags(r_mount, NULL);
        keys[44] = 1;
        sample();
        r_mount[12] = 0x0020; on_gameplay_layout_flags(r_mount, NULL);
        assert(!(sample().buttons & B_SQUARE) && !(sample().buttons & B_SQUARE));
        keys[44] = 0;
        sample();
        keys[44] = 1; assert(sample().buttons & B_SQUARE); keys[44] = 0;
        sample();
    }

    // Shortcuts. F1: Character / menu while the teleport is off, the teleport alone while it is on.
    d1_settings_default_keys(); r_mount[12] = 0x0001; on_gameplay_layout_flags(r_mount, NULL);
    memset(keys, 0, sizeof keys); sample();
    keys[58] = 1; key_down(58); assert(sample().buttons == B_OPTIONS && !teleports); keys[58] = 0; sample();
    tele_on = 1;
    keys[58] = 1; key_down(58); assert(!sample().buttons && teleports == 1); keys[58] = 0;
    keys[12] = 1; assert(sample().buttons == B_OPTIONS); keys[12] = 0; sample();  // I still opens it
    // A shortcut on an action's key or on Mouse 4 does only the shortcut; a rebind in the panel gets the press.
    d1_keys_bind(D1_KEY_SCREENSHOT, 0, D1_BIND_MB4);
    event(0x401, 4, 0, 0); assert(shots == 1 && !sample().buttons); event(0x402, 4, 0, 0);
    hot_capture = 1; key_down(67); assert(!panel); hot_capture = 0;
    key_down(67); assert(panel); key_down(67); assert(!panel);
    tele_on = 0;

    puts("PASS: movement/fire, pending look angles, remap, menu cursor/buttons, menu Triangle, arrow cursor, dual-device, Sparrow/vehicle, and Sword replay");
}
