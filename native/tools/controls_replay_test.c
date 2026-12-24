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
#include "../src/settings.c"
#undef clock_gettime

// Only the two cursor coordinates consumed by on_cursor are mapped in this mock.
static struct { u8 unused[0x350]; float xy[2]; } menu_cursor;
int d1_mem_valid(u64 addr,u64 len) { return addr==(uintptr_t)menu_cursor.xy && len==sizeof menu_cursor.xy; }
static bool keys[512];
static int panel;
static int render_h=1080;
int d1_render_height(void) { return render_h; }
static int prompts_pad=-1; // what the prompts were last told was used
void d1_prompts_input(int pad) { prompts_pad=pad; }
static int orbit_vis, menu_continue_vis;
int d1_prompts_orbit_visible(void) { return orbit_vis; }
int d1_prompts_menu_continue_visible(void) { return menu_continue_vis; }

static const bool *key_state(int *n) { *n=512; return keys; }
static bool mock_pad_btn[32];
static s16 mock_pad_axis[8];
static bool mock_pad_connected(void *p) { (void)p; return true; }
static bool mock_pad_get_btn(void *p, int b) { (void)p; return b >= 0 && b < 32 ? mock_pad_btn[b] : false; }
static s16 mock_pad_get_axis(void *p, int a) { (void)p; return a >= 0 && a < 8 ? mock_pad_axis[a] : 0; }


int d1_ui_open(void) { return panel; }
void d1_ui_toggle(void) { panel=!panel; }
void d1_ui_key(u16 sc) { (void)sc; }
void d1_ui_mouse_move(float x,float y) { (void)x;(void)y; }
void d1_ui_mouse_button(int b,int down) { (void)b;(void)down; }
void d1_ui_wheel(float y) { (void)y; }
void d1_capture_request(void) {}
void d1_log(const char *fmt,...) { (void)fmt; }
int d1_ui_invite_key(int key,int down) { (void)key;(void)down;return 0; }
void d1_ui_invite_poll(void) {}
void d1_ui_teleport_status(const char *s){(void)s;}
float d1_ui_teleport_distance(void){return 0;}
void d1_teleport(float metres,char *status,int n){(void)metres;(void)status;(void)n;}
int d1_teleport_on(void){return 0;}

// The event bytes are authored SDL3 ABI records, not traces from a player.
static void event(u32 type,int button,float x,float y) {
    union { u32 aligned[32]; u8 raw[128]; } e={0};
    memcpy(e.raw,&type,4);
    if(type==0x400) { memcpy(e.raw+36,&x,4); memcpy(e.raw+40,&y,4); }
    if(type==0x401 || type==0x402) {e.raw[24]=(u8)button; e.raw[25]=type==0x401;}
    if(type==0x403) memcpy(e.raw+28,&y,4);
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
    // Esc (41) cancels, and E (8, Interact) holds L2 (Show Damage Type / Compare).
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
    // In cursor menus with mouse enabled, 1 (Switch Weapon / SPARE_TRIANGLE) must NEVER leak B_TRIANGLE.
    keys[30]=1; assert(!(sample().buttons & B_TRIANGLE)); keys[30]=0;
    // In cursor menus with mouse enabled, arrow keys move the cursor (lx/ly) instead of emitting D-pad,
    // so keyboard-only players can still navigate Character Select and menus.
    keys[79]=1; s=sample(); assert(s.lx==255 && !(s.buttons & B_RIGHT)); keys[79]=0;
    keys[80]=1; s=sample(); assert(s.lx==0 && !(s.buttons & B_LEFT)); keys[80]=0;
    keys[82]=1; s=sample(); assert(s.ly==0 && !(s.buttons & B_UP)); keys[82]=0;
    keys[81]=1; s=sample(); assert(s.ly==255 && !(s.buttons & B_DOWN)); keys[81]=0;
    // Post-Game Carnage Report (Mission Summary / Advancement / Activity Rewards) CONTINUE:
    // E holds B_TRIANGLE continuously, 1 and O do nothing, and RMB only fires a brief tap (~75 ms)
    // so [RMB] Details works on player rows without holding RMB ever completing CONTINUE.
    menu_continue_vis = 1;
    keys[30] = 1; assert(!(sample().buttons & B_TRIANGLE)); keys[30] = 0;
    keys[18] = 1; assert(!(sample().buttons & B_TRIANGLE)); keys[18] = 0;
    keys[8] = 1;
    s = sample(); assert((s.buttons & B_TRIANGLE) && !(s.buttons & B_L2));
    replay_ms += 400; g_cursor_ms = now_ms();
    s = sample(); assert((s.buttons & B_TRIANGLE) && !(s.buttons & B_L2));
    keys[8] = 0;
    event(0x401, 3, 0, 0); // RMB down: brief tap opens Details
    assert(sample().buttons & B_TRIANGLE);
    replay_ms += 80; g_cursor_ms = now_ms(); // still holding RMB past 75 ms -> stops emitting Triangle!
    assert(!(sample().buttons & B_TRIANGLE));
    event(0x402, 3, 0, 0); sample();
    menu_continue_vis = 0;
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

    // Exit vehicle: Space (44) and E (8) BOTH trigger Square even without interact prompt;
    // on-foot Reload (R = 21) does NOT accidentally dismount!
    keys[21] = 1; assert(!(sample().buttons & B_SQUARE)); keys[21] = 0;
    keys[44] = 1; assert(sample().buttons & B_SQUARE); keys[44] = 0;
    keys[8] = 1;  assert(sample().buttons & B_SQUARE); keys[8] = 0;

    // Sparrow Horn: H (11) and Left Ctrl (224) trigger Circle; removing Left Ctrl stops it honking.
    keys[11] = 1;  assert(sample().buttons & B_CIRCLE); keys[11] = 0;
    keys[224] = 1; assert(sample().buttons & B_CIRCLE); keys[224] = 0;
    g_set.keys[D1_KEY_VEH_HORN][1] = 0;
    keys[224] = 1; assert(!(sample().buttons & B_CIRCLE)); keys[224] = 0;
    keys[11] = 1;  assert(sample().buttons & B_CIRCLE); keys[11] = 0;

    // Side Dodge Left/Right: single tap A/D steers cleanly without dodging;
    // double-tap A within 260 ms pulses L1, double-tap D within 260 ms pulses R1;
    // slow taps (> 300 ms apart) never dodge; dedicated custom bind (Q = 20) triggers on single press!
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

    // Dedicated dodge bind (Q = 20) triggers immediately on single press:
    g_set.keys[D1_KEY_VEH_DODGE_L][0] = 20;
    keys[20] = 1; assert((sample().buttons & B_L1) != 0); keys[20] = 0;
    // Unbound dodge (0) never dodges even on fast double-tap:
    g_set.keys[D1_KEY_VEH_DODGE_L][0] = 0;
    keys[4] = 1; sample(); keys[4] = 0; sample();
    replay_ms += 100; on_gameplay_layout_flags(r_veh, NULL);
    keys[4] = 1; assert(!(sample().buttons & B_L1)); keys[4] = 0;

    // Stale vehicle context (> 250 ms without 0x746A81, e.g. Orbit/loading) clears automatically:
    replay_ms += 300;
    assert(d1_mouse_in_vehicle() == 0);
    on_gameplay_layout_flags(r_veh, NULL);
    assert(d1_mouse_in_vehicle() == 1);

    // Dismount (bx = 0x01 on-foot): restores on-foot R reload, Shift sprint, Ctrl crouch, Q grenade!
    r_veh[12] = 0x0001ull;
    on_gameplay_layout_flags(r_veh, NULL);
    assert(d1_mouse_in_vehicle() == 0 && d1_mouse_in_sword() == 0);
    keys[21] = 1; assert(sample().buttons & B_SQUARE); keys[21] = 0;
    keys[11] = 1; assert(!sample().buttons); keys[11] = 0;

    // Sword / Relic controls (Destiny 2 PC defaults, bx = 0x80):
    // LMB = Light Attack (R1), RMB = Heavy Attack / Slam (R2), C = Block / Guard (L2),
    // while on-foot Melee (e.g. V = 25) does NOT leak into Light Attack, and Super/Grenade/Jump/Switch stay active!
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
    keys[25] = 1; assert(!sample().buttons); keys[25] = 0; // on-foot Melee (V) quiet in sword mode
    keys[9] = 1;  assert(sample().buttons == (B_L1 | B_R1)); keys[9] = 0; // Super (F) still works
    keys[44] = 1; assert(sample().buttons == B_CROSS); keys[44] = 0;       // Jump (Space) still works
    keys[30] = 1; assert(sample().buttons == B_TRIANGLE); keys[30] = 0;    // Switch weapon (1) still works
    // Rebinding Block to Mouse 4 must block (L2) without firing unbound Mouse 4 Reload fallback:
    g_set.keys[D1_KEY_SWORD_BLOCK][0] = D1_BIND_MB4;
    event(0x401, 4, 0, 0);
    s = sample(); assert(s.buttons == B_L2 && !(s.buttons & B_SQUARE));
    event(0x402, 4, 0, 0);
    // Back to guns (bx = 0x01): LMB fires (R2), RMB aims (L2), V melees (R1).
    r_veh[12] = 0x0001ull;
    on_gameplay_layout_flags(r_veh, NULL);
    assert(d1_mouse_in_sword() == 0);
    event(0x401, 1, 0, 0); s = sample(); assert(s.buttons == B_R2); event(0x402, 1, 0, 0);
    keys[25] = 1; assert(sample().buttons == B_R1); keys[25] = 0;

    puts("PASS: movement/fire, pending look angles, remap, menu cursor/buttons, PGCR Continue, arrow cursor, dual-device, Sparrow/vehicle, and Sword replay");
}
