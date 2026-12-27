// SPDX-License-Identifier: GPL-2.0-or-later
// F10 persistence through the Linux profile adapter. No game files, SDL or GPU.
#include "../src/ui.c"
#include <assert.h>
#include <sys/stat.h>

const char* g_userdir;
void d1_log(const char* fmt, ...) {}
int d1_mods_on(void) { return 0; }

// What the panel asks the game: everything on, so every optional row is drawn, and three invitations.
int d1_fov_available(void) { return 1; }
int d1_interp_enabled(void) { return 1; }
int d1_prompts_available(void) { return 1; }
int d1_teleport_on(void) { return 1; }
int d1_rate_current(void) { return 60; }
int d1_rate_sim(void) { return 30; }
void d1_rate_set(int fps) { (void)fps; }
void d1_rate_stats(float* ticks, float* speed) { *ticks = 60; *speed = 1; }
int d1_render_height(void) { return 720; }
int d1_player_pos(float pos[3]) { pos[0] = pos[1] = pos[2] = 0; return 1; }
int d1_tele_status(char* out, int n) { snprintf(out, (size_t)n, "status"); return 1; }
void d1_teleport(float metres, char* status, int n) { (void)metres; (void)status; (void)n; }
u32 d1_net_self(void) { return 0x0100000A; }
void d1_shadnet_status(char* out, size_t cap) { snprintf(out, cap, "signed in"); }
int d1_invites(D1Invite* out, int max) { memset(out, 0, sizeof *out * (size_t)max); return 3; }
int d1_invite_accept(const char* invitation) { (void)invitation; return 0; }
void d1_invite_decline(const char* invitation) { (void)invitation; }

int main(void) {
    assert(getenv("D1_FPS") && !strcmp(getenv("D1_FPS"), "60"));  // the shared profile's, passed on
    assert(getenv("D1_FPS60") && !strcmp(getenv("D1_FPS60"), "1"));
    g_userdir = getenv("D1_BASE");
    assert(g_userdir && !strcmp(g_userdir, getenv("HOME")));
    d1_settings_load();
    const char* phase = getenv("SETTINGS_TEST");
    assert(phase);
    if (!strcmp(phase, "reload")) {
        assert(g_set.fps == 144 && g_set.fullscreen == 1 && g_set.stats == 2);
        assert(g_set.keys[0][0] == 5 && d1_ui_teleport_distance() == 14);
        // Launching the binary directly still allows an explicit rate override.
        setenv("D1_FPS", "72", 1);
        d1_settings_load();
        assert(g_set.fps == 72);
        puts("F10 settings passed");
        return 0;
    }
    assert(!strcmp(phase, "save") && g_set.fullscreen == -1 && g_set.fps == 60);
    // the launcher's "Show the frame rate" turns the stats box on
    assert(g_set.stats == 0);
    setenv("D1_OVERLAY", "1", 1);
    d1_settings_load();
    assert(g_set.stats == 2);
    d1_settings_save();  // not kept: off in the launcher is off here
    unsetenv("D1_OVERLAY");
    d1_settings_load();
    assert(g_set.stats == 0);

    // the maintenance notice: the file the launcher writes, and the time beside its title
    long long at = 0;
    char msg[201], when[32];
    assert(d1_maint_parse("v1\n1000\nServers restart\n", &at, msg) && at == 1000 && !strcmp(msg, "Servers restart"));
    assert(d1_maint_parse("v1\r\n0\r\nHello", &at, msg) && at == 0 && !strcmp(msg, "Hello"));
    static const char* const bad[] = {"", "v2\n0\nx", "v1\nsoon\nx", "v1\n0\n", "v1\n0\nx\ny", "v1\n-5\nx"};
    for (int i = 0; i < 6; i++) assert(!d1_maint_parse(bad[i], &at, msg));
    static const struct { long long start, now; int show; const char* text; } times[] = {
        {0, 50, 1, ""}, {8000, 500, 1, "in 2 h 5 min"}, {1000, 280, 1, "in 12 min"}, {1000, 955, 1, "in 45 s"},
        {1000, 1299, 1, "now"}, {1000, 1300, 0, ""}};
    for (int i = 0; i < 6; i++) assert(d1_maint_when(times[i].start, times[i].now, when, sizeof when) == times[i].show && !strcmp(when, times[i].text));

    // the launcher's "Keyboard keys in the game's prompts": off is the controller, on is F10's choice or the last used
    static const int prompts[3][3] = {{0, 2, 0}, {1, 2, 1}, {2, 2, 0}};  // saved, with it off, with it on
    for (int i = 0; i < 3; i++) {
        g_set.prompts = prompts[i][0];
        d1_settings_save();
        for (int on = 0; on < 2; on++) {
            setenv("D1_KBM_PROMPTS", on ? "1" : "0", 1);
            d1_settings_load();
            assert(g_set.prompts == prompts[i][1 + on]);
            d1_settings_save();  // not kept
            unsetenv("D1_KBM_PROMPTS");
            d1_settings_load();
            assert(g_set.prompts == prompts[i][0]);
        }
    }
    setenv("D1_KBM_PROMPTS", "0", 1);
    d1_settings_load();
    g_set.prompts = 1;  // changed in F10: kept while the launcher says the same
    d1_settings_save();
    d1_settings_load();
    assert(g_set.prompts == 1);
    d1_settings_prompts_chosen();
    d1_settings_save();
    setenv("D1_KBM_PROMPTS", "1", 1);  // the launcher's value is new: it wins (on: the choice made in F10)
    d1_settings_load();
    assert(g_set.prompts == 1);
    unsetenv("D1_KBM_PROMPTS");
    d1_settings_load();
    g_set.prompts = 0;
    d1_settings_save();
    setenv("D1_KBM_PROMPTS", "0", 1);
    d1_settings_load();
    assert(g_set.prompts == 2);
    d1_settings_prompts_chosen();  // and so is the controller picked there, which is what the launcher made of it too
    d1_settings_save();
    unsetenv("D1_KBM_PROMPTS");
    d1_settings_load();
    assert(g_set.prompts == 2);
    g_set.prompts = 0;

    // the same for every setting both set: F10's choice stays until the launcher's value changes, and a value that goes
    // back to an earlier one counts as a change
    static const char* const both[] = {"D1_FPS", "D1_FPS_GUARD", "D1_FSR", "D1_MOUSE_INVERT_Y", "D1_MOUSE_LOOK_SENS", "D1_FULLSCREEN"};
    const char* const first[] = {"60", "1", "1", "1", "2", "borderless"};
    for (int i = 0; i < 6; i++) setenv(both[i], first[i], 1);
    d1_settings_load();  // new values
    assert(g_set.fps == 60 && g_set.fps_guard && g_set.fsr && g_set.invert_y && g_set.look_sens == 2 && g_set.fullscreen == 1);
    g_set.fps = 120; g_set.fps_guard = g_set.fsr = g_set.invert_y = g_set.fullscreen = 0; g_set.look_sens = 3;
    d1_settings_save();
    d1_settings_load();
    assert(g_set.fps == 120 && !g_set.fps_guard && !g_set.fsr && !g_set.invert_y && g_set.look_sens == 3 && !g_set.fullscreen);
    setenv("D1_FPS", "90", 1);
    d1_settings_load();
    assert(g_set.fps == 90 && g_set.look_sens == 3);
    setenv("D1_FPS", "60", 1);  // back to the first value, with no F10 save in between
    d1_settings_load();
    assert(g_set.fps == 60);
    d1_settings_load();
    assert(g_set.fps == 60);
    for (int i = 0; i < 6; i++) unsetenv(both[i]);

    // frame pacing and the second mouse read: from the environment, kept from F10, and an unknown value is off
    static const struct { const char* env; int pace; } paces[] = {{"2", 2}, {"0", 0}, {"3", 3}, {"3x", 0}, {"1", 1}, {"20", 0}, {"9", 0}};
    for (int i = 0; i < 7; i++) {
        setenv("D1_PRESENT_PACE", paces[i].env, 1);
        setenv("D1_MOUSE_REFRESH", i & 1 ? "off" : "1", 1);
        d1_settings_load();
        assert(g_set.pace == paces[i].pace && g_set.mouse_refresh == !(i & 1));
    }
    unsetenv("D1_PRESENT_PACE");
    unsetenv("D1_MOUSE_REFRESH");
    d1_settings_load();  // the environment's value is gone
    g_set.pace = 2; g_set.mouse_refresh = 1;
    d1_settings_save();
    d1_settings_load();
    assert(g_set.pace == 2 && g_set.mouse_refresh);
    g_set.pace = g_set.mouse_refresh = 0;
    d1_settings_save();
    d1_settings_load();
    assert(!g_set.pace && !g_set.mouse_refresh);

    // the first start after an update (values, no notes): the saved ones stay, then a new launcher value wins
    char ini[4200];
    snprintf(ini, sizeof ini, "%s/settings.ini", g_userdir);
    FILE* f = fopen(ini, "w");
    assert(f);
    fputs("fps = 144\nfullscreen = 0\n", f);
    fclose(f);
    setenv("D1_FPS", "60", 1);
    setenv("D1_FULLSCREEN", "borderless", 1);
    for (int i = 0; i < 2; i++) {
        d1_settings_load();
        assert(g_set.fps == 144 && g_set.fullscreen == 0);
    }
    setenv("D1_FPS", "90", 1);
    d1_settings_load();
    assert(g_set.fps == 90 && g_set.fullscreen == 0);
    // a settings.ini that can't be replaced: the start still works
    assert(!chmod(g_userdir, 0500));
    setenv("D1_FPS", "72", 1);
    d1_settings_load();
    assert(g_set.fps == 72);
    assert(!chmod(g_userdir, 0700));
    unsetenv("D1_FPS");
    unsetenv("D1_FULLSCREEN");
    d1_settings_load();
    g_set.fps = -1; g_set.fullscreen = -1;
    d1_settings_save();
    setenv("D1_FPS", "60", 1);  // the launcher's again, as the reload run below has it
    d1_settings_load();

    // the render size: F10's, unless the launcher gives one, which is not saved
    int fixed;
    assert(g_set.resolution == 1080 && d1_settings_resolution(&fixed) == 1080 && !fixed);
    g_set.resolution = 1440;
    d1_settings_save();
    d1_settings_load();
    assert(d1_settings_resolution(&fixed) == 1440 && !fixed);
    static const struct { const char* env; int height; } sizes[] = {{"1920x1080", 1080}, {"2560x1440", 1440}, {"1440p", 1440}, {"3840x2160", 2160}, {"4K", 2160}, {"1280x720", 1080}};
    for (int i = 0; i < 6; i++) {
        setenv("D1_RESOLUTION", sizes[i].env, 1);
        d1_settings_load();
        assert(d1_settings_resolution(&fixed) == sizes[i].height && fixed && g_set.resolution == 1440);
    }
    unsetenv("D1_RESOLUTION");
    g_set.resolution = 1080;

    d1_ui_toggle();
    g_set.fps = 120;
    g_set.fullscreen = 1;
    g_set.stats = 2;
    g_set.prompts = 1;
    g_wait_bind = 0;
    d1_ui_key(5);
    d1_settings_load();
    assert(g_set.fps == 120 && g_set.fullscreen == 1 && g_set.stats == 2 && g_set.prompts == 1 && g_set.keys[0][0] == 5);

    // Mouse buttons (LMB, RMB, MMB, Mouse 4, Mouse 5) and scroll wheel (Up/Down) can all be bound in F10.
    g_set.keys[D1_KEY_FIRE][0] = 0;
    g_set.keys[D1_KEY_AIM][0] = 0;
    g_wait_bind = D1_KEY_FIRE * 2 + 0;
    d1_ui_mouse_button(0, 0); // releasing the click that opened rebind must not bind
    assert(g_wait_bind == D1_KEY_FIRE * 2 + 0);
    d1_ui_mouse_button(0, 1); // LMB binds Fire without triggering UI click
    assert(g_wait_bind == -1 && g_pressed[0] == 0 && g_set.keys[D1_KEY_FIRE][0] == D1_BIND_LMB);
    g_wait_bind = D1_KEY_AIM * 2 + 0;
    d1_ui_mouse_button(1, 1); // RMB binds Aim without clearing
    assert(g_wait_bind == -1 && g_pressed[1] == 0 && g_set.keys[D1_KEY_AIM][0] == D1_BIND_RMB);
    g_wait_bind = D1_KEY_JUMP * 2 + 1;
    d1_ui_wheel(-1.0f);       // Wheel Down binds secondary Jump without scrolling list
    assert(g_wait_bind == -1 && g_wheel == 0.0f && g_set.keys[D1_KEY_JUMP][1] == D1_BIND_MWD);
    g_wait_bind = D1_KEY_MELEE * 2 + 1;
    d1_ui_mouse_button(3, 1); // Mouse 4
    assert(g_wait_bind == -1 && g_set.keys[D1_KEY_MELEE][1] == D1_BIND_MB4);
    g_wait_bind = D1_KEY_GRENADE * 2 + 1;
    d1_ui_wheel(1.0f);        // Wheel Up
    assert(g_wait_bind == -1 && g_wheel == 0.0f && g_set.keys[D1_KEY_GRENADE][1] == D1_BIND_MWU);
    // A shortcut's row takes F-keys and mouse 4 / 5; while it waits, the panel says so (input.c sends it the press).
    g_wait_bind = D1_KEY_SCREENSHOT * 2;
    assert(d1_ui_capturing_hotkey());
    d1_ui_key(62);  // F5
    assert(!d1_ui_capturing_hotkey() && g_set.keys[D1_KEY_SCREENSHOT][0] == 62);
    g_wait_bind = D1_KEY_PANEL * 2;
    d1_ui_key(41);  // Esc only cancels
    assert(g_wait_bind == -1 && g_set.keys[D1_KEY_PANEL][0] == 67 && d1_ui_open());

    d1_settings_load();
    assert(g_set.keys[D1_KEY_SCREENSHOT][0] == 62);
    assert(g_set.keys[D1_KEY_FIRE][0] == D1_BIND_LMB);
    assert(g_set.keys[D1_KEY_AIM][0] == D1_BIND_RMB);
    assert(g_set.keys[D1_KEY_JUMP][1] == D1_BIND_MWD);
    assert(g_set.keys[D1_KEY_MELEE][1] == D1_BIND_MB4);
    assert(g_set.keys[D1_KEY_GRENADE][1] == D1_BIND_MWU);

    // End successive drags by releasing the mouse, closing with F10, and pressing Esc.
    for (int i = 0; i < 3; i++) {
        if (!d1_ui_open()) d1_ui_toggle();
        d1_ui_mouse_button(0, 1);
        g_active = g_dirty = 1;
        g_set.teleport_distance = 12 + i;
        if (i == 0) d1_ui_mouse_button(0, 0);
        if (i == 1) d1_ui_toggle();
        if (i == 2) d1_ui_key(41);
        assert(!g_active && !g_dirty);
        d1_settings_load();
        assert(d1_ui_teleport_distance() == 12 + i && g_set.fps == 120);
    }
    // No tab draws outside its own strip: the bottom row (Exit game, Close) looks the same under each, in every
    // window size, with every optional row of the Video tab shown, wherever the tab is scrolled to.
    {
        static const int sizes[][2] = {{1280, 720}, {1920, 1080}, {3840, 2160}, {900, 500}};
        u64 cap = 3840ull * 2160 * 4;
        u8 *a = malloc(cap), *b = malloc(cap), *first = malloc(cap);
        UiRect r[4], r2[4];
        assert(a && b && first);
        // Wait for async font discovery so all tabs render with identical font state.
        (void)d1_ui_label_width("M", 16.0f);
        g_set.fov = 90; g_set.fsr = 1;
        d1_ui_mouse_button(0, 0);
        if (!d1_ui_open()) d1_ui_toggle();
        for (int s = 0; s < 4; s++) {
            int w = sizes[s][0], h = sizes[s][1];
            for (int t = 0; t < 6; t++)
                for (int down = 0; down < 2; down++) {
                    g_tab = t;
                    d1_ui_mouse_move(w / 2.0f, h / 2.0f);
                    if (down) d1_ui_wheel(-100);
                    int n = d1_ui_draw(a, cap, w, h, 1, r, 4);
                    assert(n >= 1);
                    UiRect* q = &r[n - 1];
                    if (down) {  // at the end of the tab already: the next picture is the same one
                        assert(d1_ui_draw(b, cap, w, h, 1, r2, 4) == n);
                        assert(!memcmp(a + q->off, b + r2[n - 1].off, (size_t)q->h * q->w * 4));
                    }
                    int row = q->h - g_line - U(24) - U(12);
                    u8* bottom = a + q->off + (size_t)row * q->w * 4;
                    size_t size = (size_t)(q->h - row) * q->w * 4;
                    if (!t && !down) memcpy(first, bottom, size);
                    else assert(!memcmp(first, bottom, size));
                }
        }
        free(a); free(b); free(first);
    }
    g_set.fps = 144;
    d1_settings_save();
    return 0;
}
