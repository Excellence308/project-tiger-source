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
    assert(g_set.keys[D1_KEY_VEH_FIRE][0] == D1_BIND_LMB && g_set.keys[D1_KEY_VEH_FIRE][1] == 0);
    assert(g_set.keys[D1_KEY_VEH_BOOST][0] == D1_BIND_RMB && g_set.keys[D1_KEY_VEH_BOOST][1] == 0);
    assert(g_set.keys[D1_KEY_VEH_BRAKE][0] == 225 && g_set.keys[D1_KEY_VEH_BRAKE][1] == 0);
    assert(g_set.keys[D1_KEY_VEH_DODGE_L][0] == 0 && g_set.keys[D1_KEY_VEH_DODGE_L][1] == 0);
    assert(g_set.keys[D1_KEY_VEH_DODGE_R][0] == 0 && g_set.keys[D1_KEY_VEH_DODGE_R][1] == 0);
    assert(g_set.keys[D1_KEY_VEH_EXIT][0] == 44 && g_set.keys[D1_KEY_VEH_EXIT][1] == 0);
    assert(g_set.keys[D1_KEY_VEH_HORN][0] == 9 && g_set.keys[D1_KEY_VEH_HORN][1] == 0);
    // Sparrow horn (VEH context) shares F with on-foot Super without conflict.
    assert(g_set.keys[D1_KEY_SUPER][0] == 9 && g_set.keys[D1_KEY_VEH_HORN][0] == 9);
    assert(g_set.keys[D1_KEY_SWORD_LIGHT][0] == D1_BIND_LMB && g_set.keys[D1_KEY_SWORD_LIGHT][1] == 0);
    assert(g_set.keys[D1_KEY_SWORD_HEAVY][0] == D1_BIND_RMB && g_set.keys[D1_KEY_SWORD_HEAVY][1] == 0);
    assert(g_set.keys[D1_KEY_SWORD_BLOCK][0] == 6 && g_set.keys[D1_KEY_SWORD_BLOCK][1] == 0);

    // Every action says where it is live; the vehicle and sword ones follow an on-foot key by default,
    // match it at the defaults, and are in the README's key table.
    static char readme[256 * 1024];
    FILE* rf = fopen("README.md", "r");
    assert(rf != NULL);
    readme[fread(readme, 1, sizeof readme - 1, rf)] = 0;
    fclose(rf);
    for (int i = 0; i < D1_NACT; i++) {
        const D1Action* a = &d1_actions[i];
        assert(a->ctx && !a->cvar == (a->ctx == D1_CTX_HOT));  // shortcuts stay out of cvars.xml
        assert(g_set.keys[i][0] == a->def[0] && g_set.keys[i][1] == a->def[1]);
        if (i < D1_KEY_VEH_FIRE) continue;
        assert(strstr(readme, a->name) != NULL);
        if (a->ctx == D1_CTX_HOT) continue;
        assert(a->ctx == D1_CTX_VEH || a->ctx == D1_CTX_SWORD);
        assert(g_set.follow >> i & 1);
    }
    d1_keys_follow();
    for (int i = 0; i < D1_NACT; i++)
        assert(g_set.keys[i][0] == d1_actions[i].def[0] && g_set.keys[i][1] == d1_actions[i].def[1]);

    // A bind moves only off actions live at the same time.
    d1_keys_bind(D1_KEY_FIRE, 1, D1_BIND_LMB);
    assert(g_set.keys[D1_KEY_VEH_FIRE][1] == D1_BIND_LMB && g_set.keys[D1_KEY_SWORD_LIGHT][1] == D1_BIND_LMB);
    d1_keys_bind(D1_KEY_VEH_HORN, 0, D1_BIND_LMB);
    assert(g_set.keys[D1_KEY_FIRE][1] == D1_BIND_LMB && g_set.keys[D1_KEY_SWORD_LIGHT][1] == D1_BIND_LMB);
    assert(g_set.keys[D1_KEY_VEH_FIRE][0] == 0 && g_set.keys[D1_KEY_VEH_FIRE][1] == 0);
    d1_keys_bind(D1_KEY_FWD, 0, 8);  // E: off Interact, Exit still follows Jump (Space only)
    assert(!g_set.keys[D1_KEY_INTERACT][0] && g_set.keys[D1_KEY_VEH_EXIT][0] == 44 && !g_set.keys[D1_KEY_VEH_EXIT][1]);
    assert(g_set.follow >> D1_KEY_VEH_EXIT & 1);
    // Secondary Jump bind (e.g. Wheel Down) does not leak into Exit vehicle slot 2.
    d1_keys_bind(D1_KEY_JUMP, 1, D1_BIND_MWD);
    assert(g_set.keys[D1_KEY_VEH_EXIT][0] == 44 && g_set.keys[D1_KEY_VEH_EXIT][1] == 0);
    // Jump cleared, or on the wheel with Space second: Exit keeps a key that can be held.
    d1_settings_default_keys();
    d1_keys_bind(D1_KEY_JUMP, 0, 0);
    assert(g_set.keys[D1_KEY_VEH_EXIT][0] == 0 && g_set.keys[D1_KEY_VEH_EXIT][1] == 8);  // E
    d1_settings_default_keys();
    d1_keys_bind(D1_KEY_JUMP, 0, D1_BIND_MWD);
    d1_keys_bind(D1_KEY_JUMP, 1, 44);
    assert(g_set.keys[D1_KEY_VEH_EXIT][0] == D1_BIND_MWD && g_set.keys[D1_KEY_VEH_EXIT][1] == 44);
    // Binding Vehicle dodge left/right to A/D never steals Move left/right (nor unbinding them).
    d1_settings_default_keys();
    d1_keys_bind(D1_KEY_VEH_DODGE_L, 0, 4);
    d1_keys_bind(D1_KEY_VEH_DODGE_R, 0, 7);
    assert(g_set.keys[D1_KEY_LEFT][0] == 4 && g_set.keys[D1_KEY_RIGHT][0] == 7);
    assert(g_set.keys[D1_KEY_VEH_DODGE_L][0] == 4 && g_set.keys[D1_KEY_VEH_DODGE_R][0] == 7);
    d1_keys_bind(D1_KEY_VEH_DODGE_L, 0, 0);
    d1_keys_bind(D1_KEY_VEH_DODGE_R, 0, 0);
    assert(g_set.keys[D1_KEY_LEFT][0] == 4 && g_set.keys[D1_KEY_RIGHT][0] == 7);

    // The horn's own F gives way to Exit or a live-everywhere bind, and comes back when F is free;
    // binding on-foot Grenade to F does NOT conflict with Sparrow horn.
    d1_settings_default_keys();
    d1_keys_bind(D1_KEY_GRENADE, 0, 9);
    assert(g_set.keys[D1_KEY_GRENADE][0] == 9 && g_set.keys[D1_KEY_VEH_HORN][0] == 9);
    d1_settings_default_keys();
    d1_keys_bind(D1_KEY_JUMP, 0, 9);
    assert(g_set.keys[D1_KEY_VEH_EXIT][0] == 9 && !g_set.keys[D1_KEY_VEH_HORN][0]);
    d1_keys_bind(D1_KEY_JUMP, 0, 44);
    assert(g_set.keys[D1_KEY_VEH_HORN][0] == 9);
    d1_keys_bind(D1_KEY_MENU, 1, 9);  // an action live everywhere
    assert(!g_set.keys[D1_KEY_VEH_HORN][0] && (g_set.follow >> D1_KEY_VEH_HORN & 1));
    d1_keys_bind(D1_KEY_MENU, 1, 0);
    assert(g_set.keys[D1_KEY_VEH_HORN][0] == 9);

    // Restore default keys also drops the other names' lines from a kept file.
    char alias_xml[256];
    snprintf(alias_xml, sizeof alias_xml, "%s/alias.xml", dir);
    FILE* af = fopen(alias_xml, "w");
    assert(af != NULL);
    fputs("<cvars>\n<namespace name=\"key_bindings\">\n<cvar name=\"sword_light_attack\" value=\"g!unused\" />\n"
          "<cvar name=\"sparrow_horn\" value=\"j!unused\" />\n</namespace>\n</cvars>\n", af);
    fclose(af);
    assert(d1_cvars_load(alias_xml) == 1 && g_set.keys[D1_KEY_SWORD_LIGHT][0] == 10 && g_set.keys[D1_KEY_VEH_HORN][0] == 13);
    d1_settings_default_keys();
    assert(d1_cvars_save(alias_xml) == 0);
    d1_settings_default_keys();
    d1_cvars_load(alias_xml);
    assert(g_set.keys[D1_KEY_SWORD_LIGHT][0] == D1_BIND_LMB && g_set.keys[D1_KEY_VEH_HORN][0] == 9);
    unlink(alias_xml);
    d1_settings_default_keys();

    // Settings saved before these actions existed: following, saved as no line at all.
    char old_xml[256];
    snprintf(old_xml, sizeof old_xml, "%s/cvars.xml", dir);
    FILE* of = fopen(old_xml, "w");
    assert(of != NULL);
    fputs("<cvars>\n<namespace name=\"key_bindings\">\n"
          "<cvar name=\"move_forward\" value=\"e!unused\" />\n<cvar name=\"move_backward\" value=\"d!unused\" />\n"
          "<cvar name=\"move_left\" value=\"s!unused\" />\n<cvar name=\"move_right\" value=\"f!unused\" />\n"
          "<cvar name=\"block\" value=\"e!unused\" />\n"
          "</namespace>\n</cvars>\n", of);
    fclose(of);
    d1_settings_load();
    assert(g_set.keys[D1_KEY_VEH_EXIT][0] == 44 && g_set.keys[D1_KEY_VEH_EXIT][1] == 0);
    assert(g_set.keys[D1_KEY_VEH_DODGE_L][0] == 0 && g_set.keys[D1_KEY_VEH_DODGE_R][0] == 0);
    assert(g_set.keys[D1_KEY_SWORD_BLOCK][0] == 8);  // set explicitly: kept
    g_set.volume = 70;
    d1_keys_bind(D1_KEY_JUMP, 1, 10);
    d1_settings_save();
    static char saved[8192];
    of = fopen(old_xml, "r");
    assert(of != NULL);
    saved[fread(saved, 1, sizeof saved - 1, of)] = 0;
    fclose(of);
    assert(strstr(saved, "\"block\"") && !strstr(saved, "vehicle_") && !strstr(saved, "light_attack"));
    d1_settings_load();
    assert(g_set.follow >> D1_KEY_VEH_EXIT & 1);
    unlink(old_xml);
    snprintf(old_xml, sizeof old_xml, "%s/settings.ini", dir);
    unlink(old_xml);
    d1_settings_load();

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
    //     Ghost, Fire, and Menu) carry over untouched into cvars.xml; custom Fire key (H = 11)
    //     keeps H AND gets LMB in the free secondary slot so mouse firing never stops working;
    //     existing E (8) / O (18) binds prevent default Interact/Orbit collisions!
    unlink(xml_path);
    f = fopen(ini_path, "w");
    assert(f != NULL);
    fprintf(f,
            "key.0 = 8 0\n"
            "key.4 = 29 0\n"
            "key.6 = 6 0\n"
            "key.7 = 10 0\n"
            "key.8 = 18 0\n"
            "key.13 = 11 0\n"
            "key.16 = 15 0\n"
            "key.17 = 14 0\n");
    fclose(f);
    d1_settings_load();
    assert(g_set.keys[D1_KEY_FWD][0] == 8 && g_set.keys[D1_KEY_FWD][1] == 0);
    assert(g_set.keys[D1_KEY_JUMP][0] == 29 && g_set.keys[D1_KEY_JUMP][1] == 0);
    assert(g_set.keys[D1_KEY_CROUCH][0] == 6 && g_set.keys[D1_KEY_CROUCH][1] == 0);
    assert(g_set.keys[D1_KEY_RELOAD][0] == 10 && g_set.keys[D1_KEY_RELOAD][1] == 0);
    assert(g_set.keys[D1_KEY_MELEE][0] == 18 && g_set.keys[D1_KEY_MELEE][1] == 0);
    assert(g_set.keys[D1_KEY_FIRE][0] == 11 && g_set.keys[D1_KEY_FIRE][1] == D1_BIND_LMB);
    assert(g_set.keys[D1_KEY_MENU][0] == 15 && g_set.keys[D1_KEY_MENU][1] == 0);
    assert(g_set.keys[D1_KEY_GHOST][0] == 14 && g_set.keys[D1_KEY_GHOST][1] == 0);
    assert(g_set.keys[D1_KEY_INTERACT][0] == 0 && g_set.keys[D1_KEY_INTERACT][1] == 0); // E already taken by Move forward
    assert(g_set.keys[D1_KEY_ORBIT][0] == 0 && g_set.keys[D1_KEY_ORBIT][1] == 0);       // O already taken by Melee
    assert(access(xml_path, R_OK) == 0);

    // 3. Hand-edit Destiny 2 cvars.xml directly (including comments, another namespace, an unknown
    //    cvar, and a trailing unused alias `charged_melee` after canonical `melee`): verify
    //    cvars.xml overrides settings.ini, aliases never unbind canonical keys, slider saves do
    //    not touch cvars.xml, and keybind saves preserve comments/other sections/unknown cvars!
    f = fopen(xml_path, "w");
    assert(f != NULL);
    fprintf(f,
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<!-- keep user comment -->\n"
            "<cvars>\n"
            "  <namespace name=\"graphics\">\n"
            "    <cvar name=\"window_mode\" value=\"3\" />\n"
            "  </namespace>\n"
            "  <namespace name=\"key_bindings\">\n"
            "    <cvar name=\"jump\" value=\"space!unused\" />\n"
            "    <cvar name=\"hold_crouch\" value=\"left_control!c\" />\n"
            "    <cvar name=\"reload\" value=\"r!unused\" />\n"
            "    <cvar name=\"interact\" value=\"e!unused\" />\n"
            "    <cvar name=\"grenade\" value=\"f!mouse_button_4\" />\n"
            "    <cvar name=\"melee\" value=\"v!unused\" />\n"
            "    <cvar name=\"charged_melee\" value=\"unused!unused\" />\n"
            "    <cvar name=\"super\" value=\"q!unused\" />\n"
            "    <cvar name=\"ui_open_director\" value=\"tab!unused\" />\n"
            "    <cvar name=\"fire\" value=\"left_mouse_button!unused\" />\n"
            "    <cvar name=\"aim_down_sights\" value=\"right_mouse_button!unused\" />\n"
            "    <cvar name=\"future_custom_bind\" value=\"k!unused\" />\n"
            "  </namespace>\n"
            "</cvars>\n");
    fclose(f);

    d1_settings_load();
    assert(g_set.keys[D1_KEY_CROUCH][0] == 224 && g_set.keys[D1_KEY_CROUCH][1] == 6);
    assert(g_set.keys[D1_KEY_GRENADE][0] == 9 && g_set.keys[D1_KEY_GRENADE][1] == D1_BIND_MB4);
    assert(g_set.keys[D1_KEY_MELEE][0] == 25 && g_set.keys[D1_KEY_SUPER][0] == 20); // V preserved despite charged_melee=unused!
    assert(g_set.keys[D1_KEY_GHOST][0] == 43 && g_set.keys[D1_KEY_GHOST][1] == 0);

    // Slider-only save must NOT rewrite cvars.xml (mtime stays unchanged).
    struct timespec old_ts[2] = {{.tv_sec = 1700000000, .tv_nsec = 0}, {.tv_sec = 1700000000, .tv_nsec = 0}};
    assert(utimensat(-1, xml_path, old_ts, 0) == 0);
    g_set.fov = 95.0f;
    d1_settings_save();
    struct stat st_after_slider;
    assert(stat(xml_path, &st_after_slider) == 0 && st_after_slider.st_mtime == 1700000000);

    // Changing a binding writes cvars.xml in place while preserving comments, graphics namespace, and unknown cvars.
    g_set.keys[D1_KEY_SUPER][1] = D1_BIND_MB5;
    d1_settings_save();
    f = fopen(xml_path, "r");
    assert(f != NULL);
    char xml_buf[4096] = {0};
    size_t nread = fread(xml_buf, 1, sizeof xml_buf - 1, f);
    fclose(f);
    assert(nread > 0);
    assert(strstr(xml_buf, "<!-- keep user comment -->") != NULL);
    assert(strstr(xml_buf, "<namespace name=\"graphics\">") != NULL);
    assert(strstr(xml_buf, "window_mode") != NULL);
    assert(strstr(xml_buf, "future_custom_bind") != NULL);
    assert(strstr(xml_buf, "name=\"super\" value=\"q!mouse_button_5\"") != NULL);

    // 4. Save + reload round-trip preserves exact Destiny 2 XML format and mirrors key.N into settings.ini.
    memset(g_set.keys, 0, sizeof g_set.keys);
    d1_settings_load();
    assert(g_set.keys[D1_KEY_GRENADE][0] == 9 && g_set.keys[D1_KEY_GRENADE][1] == D1_BIND_MB4);
    assert(g_set.keys[D1_KEY_SUPER][0] == 20 && g_set.keys[D1_KEY_SUPER][1] == D1_BIND_MB5);
    assert(g_set.keys[D1_KEY_RELOAD][0] == 21 && g_set.keys[D1_KEY_INTERACT][0] == 8);
    assert(!strcmp(d1_cvar_key_token(D1_BIND_LMB), "left_mouse_button"));
    assert(!strcmp(d1_cvar_key_token(44), "space"));
    assert(d1_cvar_parse_key("left_control") == 224);

    // 4b. Damaged cvars.xml falls back to settings.ini bindings and is left untouched after slider save!
    f = fopen(xml_path, "w");
    assert(f != NULL);
    fprintf(f, "CORRUPT_BROKEN_XML\n");
    fclose(f);
    memset(g_set.keys, 0, sizeof g_set.keys);
    d1_settings_load();
    assert(g_set.keys[D1_KEY_GRENADE][0] == 9 && g_set.keys[D1_KEY_GRENADE][1] == D1_BIND_MB4);
    g_set.volume = 80;
    d1_settings_save();
    f = fopen(xml_path, "r");
    assert(f != NULL);
    char broken_check[64] = {0};
    assert(fgets(broken_check, sizeof broken_check, f) != NULL);
    fclose(f);
    assert(!strcmp(broken_check, "CORRUPT_BROKEN_XML\n")); // damaged file untouched!

    // 4c. Locked / unwriteable cvars.xml (simulated portably via a directory blocking cvars.xml.tmp,
    //     matching Windows rename failure on a locked or read-only cvars.xml): settings.ini sets
    //     keys_newer = 1 and wins on next load EVEN WITH the stale cvars.xml still on disk; once
    //     unlocked, the next save catches cvars.xml up and clears keys_newer!
    f = fopen(xml_path, "w");
    assert(f != NULL);
    fprintf(f, "<?xml version=\"1.0\"?>\n<cvars><namespace name=\"key_bindings\">\n"
               "<cvar name=\"grenade\" value=\"f!unused\" />\n</namespace></cvars>\n");
    fclose(f);
    d1_settings_load();
    char tmp_block[280];
    snprintf(tmp_block, sizeof tmp_block, "%s.tmp", xml_path);
    assert(mkdir(tmp_block, 0700) == 0); // forces d1_cvars_save() to fail!
    g_set.keys[D1_KEY_GRENADE][0] = 10;  // G
    d1_settings_save();
    // Stale cvars.xml (with Grenade=F) is STILL on disk; reload must keep Grenade=G from settings.ini!
    memset(g_set.keys, 0, sizeof g_set.keys);
    d1_settings_load();
    assert(g_set.keys[D1_KEY_GRENADE][0] == 10);
    // Unlock cvars.xml and save again (even without changing keys): cvars.xml catches up to G!
    assert(rmdir(tmp_block) == 0);
    d1_settings_save();
    unlink(ini_path);
    memset(g_set.keys, 0, sizeof g_set.keys);
    d1_settings_load();
    assert(g_set.keys[D1_KEY_GRENADE][0] == 10);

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

    // 6. Destiny 2 vehicle / Sparrow and Sword cvars round-trip and alias support (including Sparrow Horn).
    f = fopen(xml_path, "w");
    assert(f != NULL);
    fprintf(f,
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<cvars>\n"
            "  <namespace name=\"key_bindings\">\n"
            "    <cvar name=\"melee\" value=\"v!unused\" />\n"
            "    <cvar name=\"vehicle_fire_primary\" value=\"left_mouse_button!unused\" />\n"
            "    <cvar name=\"vehicle_boost\" value=\"right_mouse_button!left_alt\" />\n"
            "    <cvar name=\"vehicle_brake\" value=\"left_shift!unused\" />\n"
            "    <cvar name=\"vehicle_dodge_left\" value=\"a!q\" />\n"
            "    <cvar name=\"vehicle_dodge_right\" value=\"d!e\" />\n"
            "    <cvar name=\"vehicle_exit\" value=\"space!e\" />\n"
            "    <cvar name=\"sparrow_horn\" value=\"h!left_control\" />\n"
            "    <cvar name=\"light_attack\" value=\"left_mouse_button!unused\" />\n"
            "    <cvar name=\"heavy_attack\" value=\"right_mouse_button!unused\" />\n"
            "    <cvar name=\"block\" value=\"c!mouse_button_4\" />\n"
            "  </namespace>\n"
            "</cvars>\n");
    fclose(f);
    assert(d1_cvars_load(xml_path) == 1);
    assert(g_set.keys[D1_KEY_MELEE][0] == 25 && g_set.keys[D1_KEY_MELEE][1] == 0); // light_attack never clobbers melee!
    assert(g_set.keys[D1_KEY_VEH_FIRE][0] == D1_BIND_LMB && g_set.keys[D1_KEY_VEH_FIRE][1] == 0);
    assert(g_set.keys[D1_KEY_VEH_BOOST][0] == D1_BIND_RMB && g_set.keys[D1_KEY_VEH_BOOST][1] == 226);
    assert(g_set.keys[D1_KEY_VEH_BRAKE][0] == 225 && g_set.keys[D1_KEY_VEH_BRAKE][1] == 0);
    assert(g_set.keys[D1_KEY_VEH_DODGE_L][0] == 4 && g_set.keys[D1_KEY_VEH_DODGE_L][1] == 20);
    assert(g_set.keys[D1_KEY_VEH_DODGE_R][0] == 7 && g_set.keys[D1_KEY_VEH_DODGE_R][1] == 8);
    assert(g_set.keys[D1_KEY_VEH_EXIT][0] == 44 && g_set.keys[D1_KEY_VEH_EXIT][1] == 8);
    assert(g_set.keys[D1_KEY_VEH_HORN][0] == 11 && g_set.keys[D1_KEY_VEH_HORN][1] == 224);
    assert(g_set.keys[D1_KEY_SWORD_LIGHT][0] == D1_BIND_LMB && g_set.keys[D1_KEY_SWORD_LIGHT][1] == 0);
    assert(g_set.keys[D1_KEY_SWORD_HEAVY][0] == D1_BIND_RMB && g_set.keys[D1_KEY_SWORD_HEAVY][1] == 0);
    assert(g_set.keys[D1_KEY_SWORD_BLOCK][0] == 6 && g_set.keys[D1_KEY_SWORD_BLOCK][1] == D1_BIND_MB4);

    // Save canonical cvars.xml and verify vehicle_* and sword cvars are written cleanly.
    assert(d1_cvars_save(xml_path) == 0);
    f = fopen(xml_path, "r");
    assert(f != NULL);
    char vbuf[8192];
    size_t vlen = fread(vbuf, 1, sizeof vbuf - 1, f);
    vbuf[vlen] = 0;
    fclose(f);
    assert(strstr(vbuf, "<cvar name=\"vehicle_primary_fire\" value=\"left_mouse_button!unused\" />") != NULL);
    assert(strstr(vbuf, "<cvar name=\"vehicle_boost\" value=\"right_mouse_button!left_alt\" />") != NULL);
    assert(strstr(vbuf, "<cvar name=\"vehicle_brake\" value=\"left_shift!unused\" />") != NULL);
    assert(strstr(vbuf, "<cvar name=\"vehicle_dodge_left\" value=\"a!q\" />") != NULL);
    assert(strstr(vbuf, "<cvar name=\"vehicle_dodge_right\" value=\"d!e\" />") != NULL);
    assert(strstr(vbuf, "<cvar name=\"vehicle_exit\" value=\"space!e\" />") != NULL);
    assert(strstr(vbuf, "<cvar name=\"vehicle_horn\" value=\"h!left_control\" />") != NULL);
    assert(strstr(vbuf, "<cvar name=\"light_attack\" value=\"left_mouse_button!unused\" />") != NULL);
    assert(strstr(vbuf, "<cvar name=\"heavy_attack\" value=\"right_mouse_button!unused\" />") != NULL);
    assert(strstr(vbuf, "<cvar name=\"block\" value=\"c!mouse_button_4\" />") != NULL);

    // Shortcuts: a file without them gets the defaults and keeps its own keys; cvars.xml never names them.
    unlink(xml_path);
    f = fopen(ini_path, "w");
    assert(f != NULL);
    fprintf(f, "key.4 = 29 0\n");
    fclose(f);
    d1_settings_load();
    assert(g_set.keys[D1_KEY_JUMP][0] == 29);
    assert(g_set.keys[D1_KEY_TELEPORT][0] == 58 && g_set.keys[D1_KEY_PANEL][0] == 67);
    assert(g_set.keys[D1_KEY_FULLSCREEN][0] == 68 && g_set.keys[D1_KEY_SCREENSHOT][0] == 69);
    assert(d1_hotkey(58, 1) == D1_KEY_TELEPORT && d1_hotkey(58, 0) == -1 && d1_hotkey(67, 0) == D1_KEY_PANEL);
    // A bind moves among the shortcuts only: F1 stays on Character / menu, and an action keeps a shortcut's key.
    d1_keys_bind(D1_KEY_FULLSCREEN, 0, 58);
    assert(!g_set.keys[D1_KEY_TELEPORT][0] && g_set.keys[D1_KEY_MENU][0] == 58);
    d1_keys_bind(D1_KEY_JUMP, 0, 68);
    assert(g_set.keys[D1_KEY_JUMP][0] == 68);
    // The panel cannot be lost: cleared, given away or given Escape or the left button, it has F10 (or its own key).
    d1_keys_bind(D1_KEY_PANEL, 0, 0);
    assert(g_set.keys[D1_KEY_PANEL][0] == 67);
    d1_keys_bind(D1_KEY_SCREENSHOT, 0, 67);  // refused: the screenshot keeps its own key
    assert(g_set.keys[D1_KEY_PANEL][0] == 67 && g_set.keys[D1_KEY_SCREENSHOT][0] == 69);
    d1_keys_bind(D1_KEY_PANEL, 0, 41);
    d1_keys_bind(D1_KEY_PANEL, 0, D1_BIND_LMB);
    assert(g_set.keys[D1_KEY_PANEL][0] == 67);
    d1_keys_bind(D1_KEY_PANEL, 0, D1_BIND_MB5);
    d1_settings_save();
    d1_settings_load();
    assert(g_set.keys[D1_KEY_PANEL][0] == D1_BIND_MB5 && g_set.keys[D1_KEY_FULLSCREEN][0] == 58 && !g_set.keys[D1_KEY_TELEPORT][0]);
    f = fopen(xml_path, "r");
    assert(f != NULL);
    vlen = fread(vbuf, 1, sizeof vbuf - 1, f);
    vbuf[vlen] = 0;
    fclose(f);
    assert(!strstr(vbuf, "(null)") && !strstr(vbuf, "mouse_button_5"));
    f = fopen(ini_path, "w");
    assert(f != NULL);
    fprintf(f, "key.39 = 0 0\n");
    fclose(f);
    d1_settings_load();
    assert(g_set.keys[D1_KEY_PANEL][0] == 67);
    f = fopen(ini_path, "w");
    assert(f != NULL);
    fprintf(f, "key.39 = 999 0\n");  // no such key
    fclose(f);
    d1_settings_load();
    assert(g_set.keys[D1_KEY_PANEL][0] == 67);

    // 7. Declarative token/alias normalization and order-independent precedence, as before:
    //    a canonical line (even `unused`) beats an alias, regardless of XML line order, so a key the
    //    player removed stays removed; an alias alone binds the action.
    assert(d1_cvar_parse_key("left mouse button") == D1_BIND_LMB);
    assert(d1_cvar_parse_key("  mouse  wheel  down ") == D1_BIND_MWD);
    assert(d1_cvar_parse_key("caps lock") == 57);
    assert(d1_cvar_parse_key("control") == 224 && d1_cvar_parse_key("shift") == 225 && d1_cvar_parse_key("alt") == 226);

    for (int order = 0; order < 2; order++) {
        f = fopen(xml_path, "w");
        assert(f != NULL);
        fprintf(f, "<?xml version=\"1.0\"?>\n<cvars>\n  <namespace name=\"key bindings\">\n");
        if (order == 0) {
            fprintf(f, "    <cvar name=\"toggle_crouch\" value=\"control!unused\" />\n"
                       "    <cvar name=\"hold_crouch\" value=\"unused!unused\" />\n"
                       "    <cvar name=\"hold_zoom\" value=\"x!unused\" />\n");
        } else {
            fprintf(f, "    <cvar name=\"hold_crouch\" value=\"unused!unused\" />\n"
                       "    <cvar name=\"toggle_crouch\" value=\"control!unused\" />\n"
                       "    <cvar name=\"hold_zoom\" value=\"x!unused\" />\n");
        }
        fprintf(f, "    <cvar name=\"vehicle_jump\" value=\"space!unused\" />\n"
                   "    <cvar name=\"vehicle_honk\" value=\"f!unused\" />\n"
                   "    <cvar name=\"melee_uncharged\" value=\"c!unused\" />\n"
                   "    <cvar name=\"ui_gamepad_button_back\" value=\"tab!unused\" />\n"
                   "    <cvar name=\"ui_abort_activity\" value=\"o!unused\" />\n"
                   "    <cvar name=\"keep_unknown_cvar\" value=\"1\" />\n"
                   "  </namespace>\n</cvars>\n");
        fclose(f);
        d1_settings_default_keys();
        assert(d1_cvars_load(xml_path) > 0);
        assert(g_set.keys[D1_KEY_CROUCH][0] == 0);  // hold_crouch = unused wins over the alias
        assert(g_set.keys[D1_KEY_AIM][0] == 27);
        assert(g_set.keys[D1_KEY_VEH_EXIT][0] == 44);
        assert(g_set.keys[D1_KEY_VEH_HORN][0] == 9);
        assert(g_set.keys[D1_KEY_MELEE][0] == 6);
        assert(g_set.keys[D1_KEY_GHOST][0] == 43);
        assert(g_set.keys[D1_KEY_ORBIT][0] == 18);
    }
    // Saving keeps unknown cvars; an explicit unbind is written as a canonical line and stays unbound.
    d1_keys_bind(D1_KEY_VEH_HORN, 0, 0);
    d1_keys_bind(D1_KEY_VEH_HORN, 1, 0);
    assert(d1_cvars_save(xml_path) == 0);
    f = fopen(xml_path, "r");
    assert(f != NULL);
    vlen = fread(vbuf, 1, sizeof vbuf - 1, f);
    vbuf[vlen] = 0;
    fclose(f);
    assert(strstr(vbuf, "name=\"key bindings\"") != NULL);
    assert(strstr(vbuf, "keep_unknown_cvar") != NULL);
    d1_settings_default_keys();
    assert(d1_cvars_load(xml_path) > 0);
    assert(g_set.keys[D1_KEY_VEH_HORN][0] == 0 && g_set.keys[D1_KEY_VEH_HORN][1] == 0);
    assert(g_set.keys[D1_KEY_CROUCH][0] == 0);

    // Of two aliases for one action the last bound one wins, as on main.
    f = fopen(xml_path, "w");
    assert(f != NULL);
    fputs("<cvars>\n<namespace name=\"key_bindings\">\n<cvar name=\"toggle_crouch\" value=\"z!unused\" />\n"
          "<cvar name=\"toggle_crouch\" value=\"x!unused\" />\n</namespace>\n</cvars>\n", f);
    fclose(f);
    d1_settings_default_keys();
    assert(d1_cvars_load(xml_path) > 0 && g_set.keys[D1_KEY_CROUCH][0] == 27);

    unlink(ini_path);
    unlink(xml_path);
    rmdir(dir);
    puts("Destiny 2 cvars.xml keybind, vehicle/Sparrow, Sword, and live hot-reload tests passed");
    return 0;
}
