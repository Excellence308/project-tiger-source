// SPDX-License-Identifier: GPL-2.0-or-later
// The mods' glue, headless: authored SDL events go through the native event handler into the real
// runtime and the real chat mod; no SDL, window or Vulkan. Run from native/.
#define _GNU_SOURCE
#include <assert.h>
#ifdef NDEBUG
#error assertions required
#endif
#include <sys/stat.h>
#include "../src/input.c"
#include "../src/d1mouse.c"
#include "../src/settings.c"
#include "../src/d1mods.c"
#include "../src/d1abilities.c"
#include "../src/d1travel.c"
#include "../src/d1again.c"

static bool keys[512];
static int panel, shown, typing_on, typing_off;
static char sent[8192], painted[8192];
static const bool *key_state(int *n) { *n = 512; return keys; }
static bool start_typing(void *w) { (void)w; typing_on++; return true; }
static bool stop_typing(void *w) { (void)w; typing_off++; return true; }

void d1_log(const char *fmt, ...) { (void)fmt; }
const char *d1_user_name(void) { return "Tester"; }
int d1_shadnet_mod_send(const char *json, size_t n) {
    size_t at = strlen(sent);
    snprintf(sent + at, sizeof sent - at, "%.*s\n", (int)n, json);
    return 1;
}
int d1_invite_join(const char *s, const char *i) { (void)s; (void)i; return 1; }
int d1_ui_open(void) { return panel; }
void d1_ui_toggle(void) { panel = !panel; }
void d1_ui_key(u16 sc) { if (sc == 41) panel = 0; }
void d1_ui_text(const char *s) { (void)s; }
int d1_ui_typing(void) { return 0; }
int d1_ui_capturing_hotkey(void) { return 0; }
void d1_ui_mouse_move(float x, float y) { (void)x; (void)y; }
void d1_ui_mouse_button(int b, int down) { (void)b; (void)down; }
void d1_ui_wheel(float y) { (void)y; }
void d1_ui_mod_rect(float x, float y, float w, float h, u32 c, float r) { (void)x; (void)y; (void)w; (void)h; (void)c; (void)r; }
void d1_ui_mod_text(float x, float y, float size, u32 c, const char *s) {
    (void)x; (void)y; (void)size; (void)c;
    size_t at = strlen(painted);
    snprintf(painted + at, sizeof painted - at, "%s\n", s);
    shown++;
}
void d1_ui_mod_clip(float x, float y, float w, float h) { (void)x; (void)y; (void)w; (void)h; }
float d1_ui_mod_text_width(float size, const char *s) { return size / 2 * (float)strlen(s); }
int d1_ui_invite_key(int key, int down) { (void)key; (void)down; return 0; }
void d1_ui_invite_poll(void) {}
void d1_bots_poll(void) {}
int d1_ui_bots_click(float nx, float ny) { (void)nx; (void)ny; return 0; }
void d1_ui_teleport_status(const char *s) { (void)s; }
float d1_ui_teleport_distance(void) { return 0; }
void d1_teleport(float m, char *status, int n) { (void)m; (void)status; (void)n; }
int d1_teleport_on(void) { return 0; }
int d1_mem_valid(u64 addr, u64 len) { (void)addr; (void)len; return 0; }
int d1_render_height(void) { return 1080; }
int d1_render_width(void) { return 1920; }
void d1_prompts_input(int pad) { (void)pad; }
int d1_prompts_orbit_visible(void) { return 0; }
static char buttons[32];  // the controller whose buttons the prompts show (tools/pad_icons_test.c)
int d1_prompts_pad(const char *controller) { snprintf(buttons, sizeof buttons, "%s", controller ? controller : ""); return 1; }
void d1_capture_request(void) {}
static int cooldown = 1;  // of the sprint (tools/sprint_test.c)
void d1_sprint_cooldown(int on) { cooldown = on; }
void d1_sprint_frame(void) {}
static int hold = 1;  // of the Sparrow's button (tools/sparrow_test.c)
void d1_sparrow_wait(int on) { hold = on; }
void d1_sparrow_frame(void) {}
int d1_scene_height(void) { return 1080; }
int d1_scene_ready(void) { return 1; }
void d1_scene_want(int height) { (void)height; }
void d1_scene_again(void) {}
int d1_upscale_kind(void) { return D1_UP_FSR4; }
int d1_upscale_offered(int kind) { return kind != D1_UP_FSR1; }
void d1_play_input(u64 slots) { (void)slots; }
float d1_play_zoom(void) { return 1; }
void d1_play_tilt(u64 camera) { (void)camera; }
int d1_play(int ask, float v[8]) { (void)ask; (void)v; return 0; }
int d1_camera_is_free(void) { return 0; }
void d1_camera_turn(float dx, float dy) { (void)dx; (void)dy; }
void d1_camera_behind(int on, float distance, float up) { (void)on; (void)distance; (void)up; }
void d1_camera_free(int on) { (void)on; }
void d1_camera_fly(float a, float r, float u) { (void)a; (void)r; (void)u; }
int d1_camera_panorama(void) { return 0; }
void d1_camera_frame(u64 mgr) { (void)mgr; }
int d1_camera_away(void) { return 0; }
void d1_camera_apply(u64 camera, u8* stack, float* fov) { (void)camera, (void)stack, (void)fov; }
u8* d1_detour_stack(u64* regs) { return (u8*)regs; }
void d1_damage(int dealt, int taken) { (void)dealt; (void)taken; }
void d1_shot_request(void) {}
void d1_shot_key(void) {}
void d1_ui_mark(void) {}

static void key(u32 type, u32 sc, int repeat) {
    union { u32 aligned[32]; u8 raw[128]; } e = {0};
    memcpy(e.raw, &type, 4);
    memcpy(e.raw + 24, &sc, 4);
    e.raw[37] = (u8)repeat;
    handle_event(e.raw);
}
static void press(u32 sc) { keys[sc] = 1; key(0x300, sc, 0); }
static void release(u32 sc) { keys[sc] = 0; key(0x301, sc, 0); }
static void typed(const char *s) {
    union { u32 aligned[32]; u8 raw[128]; } e = {0};
    u32 type = 0x303;
    memcpy(e.raw, &type, 4);
    memcpy(e.raw + 24, &s, sizeof s);
    handle_event(e.raw);
}
static PadState sample(void) {
    PadState s = {0, 128, 128, 128, 128, 0, 0};
    D1KbmGameplayState gp = {0};
    poll_kbm(&gp, &s);
    if (gp.move_fb > 0.5f) s.ly = 0;
    return s;
}
static int quiet(void) { PadState s = sample(); return !s.buttons && s.ly == 128; }

const char* g_userdir;

// the program finds mods beside itself, and ../mods only in a source checkout
static void finds_mods(void) {
    char found[1024];
    mkdir("build/mods_glue/release", 0755);
    mkdir("build/mods_glue/release/mods", 0755);
    assert(d1_mods_find("build/mods_glue/release", found, sizeof found));
    assert(!strcmp(found, "build/mods_glue/release/mods"));
    mkdir("build/mods_glue/bin", 0755);
    mkdir("build/mods_glue/mods", 0755);
    remove("build/mods_glue/bin/Makefile");
    assert(!d1_mods_find("build/mods_glue/bin", found, sizeof found));
    FILE *f = fopen("build/mods_glue/bin/Makefile", "w");
    assert(f);
    fclose(f);
    assert(d1_mods_find("build/mods_glue/bin", found, sizeof found));
    assert(!strcmp(found, "build/mods_glue/bin/../mods"));
    // this very program's checkout: the chat is found from native/
    assert(d1_mods_find(".", found, sizeof found) && !strcmp(found, "./../mods"));
}

static void state(const char *json) {
    FILE *f = fopen("build/mods_glue/mods.json", "w");
    assert(f);
    fputs(json, f);
    fclose(f);
}

// a mod that isn't for Our servers runs only where the launcher, or D1_MODS_SERVER, says it is somewhere else
static void servers(void) {
    static const struct { const char *own, *launcher; int runs; } start[] = {
        {NULL, "this-pc", 1}, {"this-pc", NULL, 1},
        {NULL, NULL, 0},      {NULL, "ours", 0},         {"our", "this-pc", 0},
    };
    state("{\"v\":1,\"on\":{\"no-sprint-cooldown\":true,\"instant-sparrow\":true}}");
    for (size_t i = 0; i < sizeof start / sizeof *start; i++) {
        if (start[i].own) setenv("D1_MODS_SERVER", start[i].own, 1);
        else unsetenv("D1_MODS_SERVER");
        if (start[i].launcher) setenv("D1_LAUNCHER_SERVERS", start[i].launcher, 1);
        else unsetenv("D1_LAUNCHER_SERVERS");
        d1_mods_start();
        assert(cooldown == !start[i].runs && hold == !start[i].runs);
        d1_mods_stop();
        assert(cooldown == 1 && hold == 1);
    }
}

int main(void) {
    mkdir("build", 0755);
    mkdir("build/mods_glue", 0755);
    finds_mods();
    state("{\"v\":1,\"on\":{\"chat\":true},\"settings\":{}}");
    // build/ has a folder "mods" of its own (the runtime's objects), so the checkout's are named;
    // the state file is the default one, in the user folder
    setenv("D1_MODS_DIR", "../mods", 1);
    unsetenv("D1_MODS_STATE");
    g_userdir = "build/mods_glue";

    pSDL_GetKeyboardState = key_state;
    pSDL_StartTextInput = start_typing;
    pSDL_StopTextInput = stop_typing;
    d1_settings_default_keys();
    d1_settings_default_mouse();

    // the connection can be up before the mods start
    d1_mods_net_state(1);
    d1_mods_start();
    assert(d1_mods_on());

    // what a mod asks about the way out of the Tower reaches d1travel.c, each question its own function
    assert(!k_host.travel(NULL, D1MOD_TRAVEL_HERE, 0) && k_host.travel(NULL, D1MOD_TRAVEL_MAY, 93) == -1 && !k_host.travel(NULL, D1MOD_TRAVEL_GO, 93));
    g_here = 1;
    g_answer[93] = KNOWN | YES;
    assert(k_host.travel(NULL, D1MOD_TRAVEL_HERE, 0) == 1 && k_host.travel(NULL, D1MOD_TRAVEL_MAY, 93) == 1);
    assert(k_host.travel(NULL, D1MOD_TRAVEL_GO, 93) == 1 && g_go == 93);
    assert(k_host.travel(NULL, D1MOD_TRAVEL_DIRECTOR, 0) == 1 && g_director == 1 && k_host.travel(NULL, D1MOD_TRAVEL_STATE, 0) == D1MOD_TRAVEL_LOADING);
    g_director = g_outcome = 0;
    g_here = 0;
    g_go = -1;

    // chat stays shut on the title screen: Enter is the game's
    d1_mods_frame(1920, 1080);
    press(40);
    assert(!d1_mods_captured());
    release(40);

    static const char log[] = "[x] world_controller:state_manager: Entering state 'setup:orbit' (from y)\n";
    d1_mods_game_log(log, sizeof log - 1);
    d1_mods_frame(1920, 1080);
    assert(g_where == 2);

    // W is held as Enter opens the box: the game lets go of it
    press(26);
    assert(sample().ly == 0);
    press(40);
    assert(d1_mods_captured() && typing_on == 1);
    assert(quiet());
    key(0x300, 26, 1);  // its repeats go to the box, not the game
    release(40);
    release(26);

    // letters don't reach the game; typed text is sent with Enter
    press(7);
    typed("dd");
    assert(quiet());
    release(7);
    d1_mods_frame(1920, 1080);
    assert(strstr(painted, "dd"));
    press(40);
    release(40);
    assert(strstr(sent, "\"text\":\"dd\""));
    assert(!d1_mods_captured() && typing_off == 1);

    // Escape closes the box, and the same Escape doesn't open the menu however long it is held
    press(40);
    release(40);
    assert(d1_mods_captured());
    press(41);
    assert(!d1_mods_captured());
    assert(quiet());
    assert(quiet());
    release(41);
    assert(quiet());
    press(41);
    assert(sample().buttons & B_OPTIONS);
    release(41);

    // the panel's key comes first, also while typing
    press(40);
    release(40);
    press(67);  // F10
    assert(panel);
    release(67);
    press(41);  // the panel's Esc, not the box's
    release(41);
    assert(!panel && d1_mods_captured());

    // the server has no chat: said so, and the box closes to nothing new
    d1_mods_unavailable();
    d1_mods_net_state(0);
    press(41);
    release(41);
    assert(!d1_mods_captured());

    // losing the window closes the box and forgets the held keys
    d1_mods_net_state(1);
    d1_mods_frame(1920, 1080);
    d1_mods_stop();
    d1_mods_start();
    d1_mods_frame(1920, 1080);
    press(40);
    assert(d1_mods_captured());
    u32 lost = 0x20F;
    u8 ev[128] = {0};
    memcpy(ev, &lost, 4);
    handle_event(ev);
    assert(!d1_mods_captured());
    keys[40] = 0;

    // the Button icons mod reaches the prompts, and they are the game's own again once the mods stop
    assert(d1mod_set_on("button-icons", 1) && !strcmp(buttons, "Xbox One"));
    d1_mods_stop();
    assert(!d1_mods_on() && !buttons[0]);
    press(40);
    assert(!d1_mods_captured());
    servers();
    puts("PASS: mods glue");
    return 0;
}
