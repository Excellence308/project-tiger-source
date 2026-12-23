// SPDX-License-Identifier: GPL-2.0-or-later
// F10 persistence through the Linux profile adapter. No game files, SDL or GPU.
#include "../src/ui.c"
#include <assert.h>

const char* g_userdir;
void d1_log(const char* fmt, ...) {}

int main(void) {
    assert(!getenv("D1_FPS"));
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
    assert(!strcmp(phase, "save") && g_set.fullscreen == -1);
    // the launcher's "Show the frame rate" turns the stats box on
    assert(g_set.stats == 0);
    setenv("D1_OVERLAY", "1", 1);
    d1_settings_load();
    assert(g_set.stats == 2);
    d1_settings_save();  // not kept: off in the launcher is off here
    unsetenv("D1_OVERLAY");
    d1_settings_load();
    assert(g_set.stats == 0);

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
    g_set.prompts = 1;  // changed in F10: kept
    d1_settings_save();
    d1_settings_load();
    assert(g_set.prompts == 2);
    d1_settings_prompts_chosen();  // and so is the controller picked there, which is what the launcher made of it too
    d1_settings_save();
    unsetenv("D1_KBM_PROMPTS");
    d1_settings_load();
    assert(g_set.prompts == 2);
    g_set.prompts = 0;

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
    d1_settings_load();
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
    g_set.fps = 144;
    d1_settings_save();
    return 0;
}
