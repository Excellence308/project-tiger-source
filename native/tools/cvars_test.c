// SPDX-License-Identifier: GPL-2.0-or-later
// Verify Destiny 2 cvars.xml KBM keybind parsing, round-trip persistence, clean defaults,
// and automatic migration from legacy settings.ini key.* lines.
#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "../src/settings.h"

const char* g_userdir;
void d1_log(const char* fmt, ...) { (void)fmt; }

int main(void) {
    char tmpl[] = "/tmp/d1cvarsXXXXXX";
    char* dir = mkdtemp(tmpl);
    assert(dir != NULL);
    g_userdir = dir;

    // 1. Clean defaults: no Enter on Jump, no Backspace on Crouch, no E on Reload, no M on Ghost.
    d1_settings_load();
    assert(g_set.keys[D1_KEY_JUMP][0] == 44 && g_set.keys[D1_KEY_JUMP][1] == 0);
    assert(g_set.keys[D1_KEY_CROUCH][0] == 224 && g_set.keys[D1_KEY_CROUCH][1] == 0);
    assert(g_set.keys[D1_KEY_RELOAD][0] == 21 && g_set.keys[D1_KEY_RELOAD][1] == 0);
    assert(g_set.keys[D1_KEY_INTERACT][0] == 8 && g_set.keys[D1_KEY_INTERACT][1] == 0);
    assert(g_set.keys[D1_KEY_ORBIT][0] == 18 && g_set.keys[D1_KEY_ORBIT][1] == 0);
    assert(g_set.keys[D1_KEY_GHOST][0] == 43 && g_set.keys[D1_KEY_GHOST][1] == 0);
    assert(g_set.keys[D1_KEY_FIRE][0] == D1_BIND_LMB && g_set.keys[D1_KEY_FIRE][1] == 0);
    assert(g_set.keys[D1_KEY_AIM][0] == D1_BIND_RMB && g_set.keys[D1_KEY_AIM][1] == 0);
    assert(g_set.keys[D1_KEY_R3][0] == D1_BIND_MMB && g_set.keys[D1_KEY_R3][1] == 0);

    // 2. Write a legacy settings.ini (with Enter/Backspace/E/M and custom F/V/Q) and verify
    //    automatic clean migration + cvars.xml creation.
    char ini_path[256], xml_path[256];
    snprintf(ini_path, sizeof ini_path, "%s/settings.ini", dir);
    snprintf(xml_path, sizeof xml_path, "%s/cvars.xml", dir);
    FILE* f = fopen(ini_path, "w");
    assert(f != NULL);
    fprintf(f,
            "key.4 = 44 40\n"
            "key.6 = 224 42\n"
            "key.7 = 21 8\n"
            "key.8 = 25 0\n"
            "key.9 = 9 0\n"
            "key.10 = 20 0\n"
            "key.13 = 0 0\n"
            "key.14 = 0 0\n"
            "key.15 = 0 0\n"
            "key.16 = 12 0\n"
            "key.17 = 43 16\n");
    fclose(f);

    d1_settings_load();
    assert(g_set.keys[D1_KEY_JUMP][0] == 44 && g_set.keys[D1_KEY_JUMP][1] == 0);
    assert(g_set.keys[D1_KEY_CROUCH][0] == 224 && g_set.keys[D1_KEY_CROUCH][1] == 0);
    assert(g_set.keys[D1_KEY_RELOAD][0] == 21 && g_set.keys[D1_KEY_RELOAD][1] == 0);
    assert(g_set.keys[D1_KEY_INTERACT][0] == 8 && g_set.keys[D1_KEY_INTERACT][1] == 0);
    assert(g_set.keys[D1_KEY_MELEE][0] == 25 && g_set.keys[D1_KEY_MELEE][1] == 0);    // V preserved
    assert(g_set.keys[D1_KEY_GRENADE][0] == 9 && g_set.keys[D1_KEY_GRENADE][1] == 0); // F preserved
    assert(g_set.keys[D1_KEY_SUPER][0] == 20 && g_set.keys[D1_KEY_SUPER][1] == 0);    // Q preserved
    assert(g_set.keys[D1_KEY_MENU][0] == 58 && g_set.keys[D1_KEY_MENU][1] == 12);     // F1!I
    assert(g_set.keys[D1_KEY_GHOST][0] == 43 && g_set.keys[D1_KEY_GHOST][1] == 0);    // Tab only
    assert(g_set.keys[D1_KEY_FIRE][0] == D1_BIND_LMB);
    assert(g_set.keys[D1_KEY_AIM][0] == D1_BIND_RMB);
    assert(access(xml_path, R_OK) == 0);

    // 2b. Custom user bindings in legacy settings.ini (non-default keys on Jump, Crouch, Reload,
    //     Ghost, Fire, and Menu) must carry over untouched into cvars.xml!
    unlink(xml_path);
    f = fopen(ini_path, "w");
    assert(f != NULL);
    fprintf(f,
            "key.4 = 29 0\n"
            "key.6 = 6 0\n"
            "key.7 = 10 0\n"
            "key.13 = 11 0\n"
            "key.16 = 15 0\n"
            "key.17 = 14 0\n");
    fclose(f);
    d1_settings_load();
    assert(g_set.keys[D1_KEY_JUMP][0] == 29 && g_set.keys[D1_KEY_JUMP][1] == 0);
    assert(g_set.keys[D1_KEY_CROUCH][0] == 6 && g_set.keys[D1_KEY_CROUCH][1] == 0);
    assert(g_set.keys[D1_KEY_RELOAD][0] == 10 && g_set.keys[D1_KEY_RELOAD][1] == 0);
    assert(g_set.keys[D1_KEY_FIRE][0] == 11 && g_set.keys[D1_KEY_FIRE][1] == 0);
    assert(g_set.keys[D1_KEY_MENU][0] == 15 && g_set.keys[D1_KEY_MENU][1] == 0);
    assert(g_set.keys[D1_KEY_GHOST][0] == 14 && g_set.keys[D1_KEY_GHOST][1] == 0);
    assert(access(xml_path, R_OK) == 0);

    // 3. Hand-edit Destiny 2 cvars.xml directly and verify cvars.xml overrides settings.ini.
    f = fopen(xml_path, "w");
    assert(f != NULL);
    fprintf(f,
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<cvars>\n"
            "  <namespace name=\"key_bindings\">\n"
            "    <cvar name=\"jump\" value=\"space!unused\" />\n"
            "    <cvar name=\"hold_crouch\" value=\"left_control!c\" />\n"
            "    <cvar name=\"reload\" value=\"r!unused\" />\n"
            "    <cvar name=\"interact\" value=\"e!unused\" />\n"
            "    <cvar name=\"grenade\" value=\"f!mouse_button_4\" />\n"
            "    <cvar name=\"melee\" value=\"v!unused\" />\n"
            "    <cvar name=\"super\" value=\"q!unused\" />\n"
            "    <cvar name=\"ui_open_director\" value=\"tab!unused\" />\n"
            "    <cvar name=\"fire\" value=\"left_mouse_button!unused\" />\n"
            "    <cvar name=\"aim_down_sights\" value=\"right_mouse_button!unused\" />\n"
            "  </namespace>\n"
            "</cvars>\n");
    fclose(f);

    d1_settings_load();
    assert(g_set.keys[D1_KEY_CROUCH][0] == 224 && g_set.keys[D1_KEY_CROUCH][1] == 6);
    assert(g_set.keys[D1_KEY_GRENADE][0] == 9 && g_set.keys[D1_KEY_GRENADE][1] == D1_BIND_MB4);
    assert(g_set.keys[D1_KEY_MELEE][0] == 25 && g_set.keys[D1_KEY_SUPER][0] == 20);
    assert(g_set.keys[D1_KEY_GHOST][0] == 43 && g_set.keys[D1_KEY_GHOST][1] == 0);

    // 4. Save + reload round-trip preserves exact Destiny 2 XML format.
    d1_settings_save();
    memset(g_set.keys, 0, sizeof g_set.keys);
    d1_settings_load();
    assert(g_set.keys[D1_KEY_GRENADE][0] == 9 && g_set.keys[D1_KEY_GRENADE][1] == D1_BIND_MB4);
    assert(g_set.keys[D1_KEY_RELOAD][0] == 21 && g_set.keys[D1_KEY_INTERACT][0] == 8);
    assert(!strcmp(d1_cvar_key_token(D1_BIND_LMB), "left_mouse_button"));
    assert(!strcmp(d1_cvar_key_token(44), "space"));
    assert(d1_cvar_parse_key("left_control") == 224);

    // 5. Live hot-reload of external cvars.xml edits (e.g. swapping Grenade F <-> Super Q):
    //    no change returns 0; valid edit reloads keys and bumps d1_settings_keys_gen();
    //    partial/truncated edit leaves live bindings untouched.
    u64 gen0 = d1_settings_keys_gen();
    assert(d1_cvars_poll_reload() == 0);
    assert(d1_settings_keys_gen() == gen0);

    f = fopen(xml_path, "w");
    assert(f != NULL);
    fprintf(f,
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<cvars>\n"
            "  <namespace name=\"key_bindings\">\n"
            "    <cvar name=\"grenade\" value=\"q!unused\" />\n"
            "    <cvar name=\"super\" value=\"f!unused\" />\n"
            "    <cvar name=\"jump\" value=\"right_mouse_button!unused\" />\n"
            "  </namespace>\n"
            "</cvars>\n");
    fclose(f);
    struct timespec ts[2] = {{.tv_sec = time(NULL) + 2, .tv_nsec = 123456},
                             {.tv_sec = time(NULL) + 2, .tv_nsec = 123456}};
    assert(utimensat(-1, xml_path, ts, 0) == 0);

    assert(d1_cvars_poll_reload() == 1);
    assert(d1_settings_keys_gen() > gen0);
    assert(g_set.keys[D1_KEY_GRENADE][0] == 20 && g_set.keys[D1_KEY_GRENADE][1] == 0);
    assert(g_set.keys[D1_KEY_SUPER][0] == 9 && g_set.keys[D1_KEY_SUPER][1] == 0);
    assert(g_set.keys[D1_KEY_JUMP][0] == D1_BIND_RMB && g_set.keys[D1_KEY_JUMP][1] == 0);
    // Unchanged on next poll -> returns 0.
    u64 gen1 = d1_settings_keys_gen();
    assert(d1_cvars_poll_reload() == 0);
    assert(d1_settings_keys_gen() == gen1);

    // Partial/truncated write mid-save must not clobber live keybinds.
    f = fopen(xml_path, "w");
    assert(f != NULL);
    fprintf(f, "<?xml version=\"1.0\"?>\n<cvars>\n");
    fclose(f);
    ts[0].tv_sec += 2; ts[1].tv_sec += 2;
    assert(utimensat(-1, xml_path, ts, 0) == 0);
    assert(d1_cvars_poll_reload() == 0);
    assert(d1_settings_keys_gen() == gen1);
    assert(g_set.keys[D1_KEY_GRENADE][0] == 20 && g_set.keys[D1_KEY_SUPER][0] == 9);

    unlink(ini_path);
    unlink(xml_path);
    rmdir(dir);
    puts("Destiny 2 cvars.xml keybind and live hot-reload tests passed");
    return 0;
}
