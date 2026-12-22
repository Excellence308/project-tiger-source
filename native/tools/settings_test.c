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

    d1_ui_toggle();
    g_set.fps = 120;
    g_set.fullscreen = 1;
    g_set.stats = 2;
    g_wait_bind = 0;
    d1_ui_key(5);
    d1_settings_load();
    assert(g_set.fps == 120 && g_set.fullscreen == 1 && g_set.stats == 2 && g_set.keys[0][0] == 5);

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
