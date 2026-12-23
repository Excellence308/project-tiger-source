// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: settings the F10 panel changes, saved in <user dir>/settings.ini as "key = value"
// lines. The keyboard layout follows Destiny 2's PC defaults wherever D1 has the same action (the
// layout the Project Tiger shadPS4 fork uses); keys press the pad buttons the game reads.
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "settings.h"

#define B_L3 0x2
#define B_R3 0x4
#define B_OPTIONS 0x8
#define B_UP 0x10
#define B_RIGHT 0x20
#define B_DOWN 0x40
#define B_LEFT 0x80
#define B_L2 0x100
#define B_R2 0x200
#define B_L1 0x400
#define B_R1 0x800
#define B_TRIANGLE 0x1000
#define B_CIRCLE 0x2000
#define B_CROSS 0x4000
#define B_SQUARE 0x8000
#define B_TOUCHPAD 0x100000

const D1Action d1_actions[D1_NACT] = {
    {"Move forward", 0, AX_LY, -1, {26, 0}},            // W
    {"Move back", 0, AX_LY, 1, {22, 0}},                // S
    {"Move left", 0, AX_LX, -1, {4, 0}},                // A
    {"Move right", 0, AX_LX, 1, {7, 0}},                // D
    {"Jump", B_CROSS, 0, 0, {44, 0}},                   // Space
    {"Sprint", B_L3, 0, 0, {225, 0}},                   // Left Shift
    {"Crouch", B_CIRCLE, 0, 0, {224, 42}},              // Left Ctrl, Backspace
    {"Reload / interact", B_SQUARE, 0, 0, {21, 8}},     // R, E
    {"Melee", B_R1, 0, 0, {6, 0}},                      // C
    {"Grenade", B_L1, 0, 0, {20, 0}},                   // Q
    {"Super", B_L1 | B_R1, 0, 0, {9, 0}},               // F
    {"Switch weapon", B_TRIANGLE, 0, 0, {30, 31}},      // 1, 2
    {"Heavy weapon (hold)", B_TRIANGLE, 0, 0, {32, 53}},// 3, `
    {"Fire", B_R2, 0, 0, {0, 0}},                       // left mouse button
    {"Aim", B_L2, 0, 0, {0, 0}},                        // right mouse button
    {"Highlight / R3", B_R3, 0, 0, {0, 0}},             // middle mouse button
    {"Character / menu", B_OPTIONS, 0, 0, {12, 0}},     // I (plus F1, Esc in play)
    {"Ghost / Director", B_TOUCHPAD, 0, 0, {43, 16}},   // Tab, M
    {"Emote up", B_UP, 0, 0, {82, 0}},
    {"Emote down", B_DOWN, 0, 0, {81, 0}},
    {"Emote left", B_LEFT, 0, 0, {80, 0}},
    {"Emote right", B_RIGHT, 0, 0, {79, 0}},
    {"Look up (keys)", 0, AX_RY, -1, {0, 0}},
    {"Look down (keys)", 0, AX_RY, 1, {0, 0}},
    {"Look left (keys)", 0, AX_RX, -1, {0, 0}},
    {"Look right (keys)", 0, AX_RX, 1, {0, 0}},
};

D1Settings g_set;

void d1_settings_default_keys(void) {
    for (int i = 0; i < D1_NACT; i++) { g_set.keys[i][0] = d1_actions[i].def[0]; g_set.keys[i][1] = d1_actions[i].def[1]; }
}
// Pad buttons that can be left without a key. In menus the left and right mouse buttons are Select
// and Back, so L2 ("Show Damage Types") and R2 get Z and X there, unless Aim and Fire have keys of
// their own. Triangle ("Details", "Go to Orbit") gets V when Switch weapon and Heavy weapon have no
// key: the wheel can't be held, and does nothing in menus. 0 when an action already has that key.
u16 d1_spare_key(int button) {
    static const struct { u8 a, b, key; } spare[3] = {{14, 14, 29}, {13, 13, 27}, {11, 12, 25}};
    const u16 *a = g_set.keys[spare[button].a], *b = g_set.keys[spare[button].b];
    u16 own = a[0] ? a[0] : a[1] ? a[1] : b[0] ? b[0] : b[1], sc = spare[button].key;
    if (own) return own;
    for (int i = 0; i < D1_NACT; i++) if (g_set.keys[i][0] == sc || g_set.keys[i][1] == sc) return 0;
    return sc;
}
void d1_settings_default_mouse(void) {
    g_set.mouse = 1;
    g_set.look_sens = 1.0f;
    g_set.ads_mult = 0.75f;
    g_set.cursor_sens = 1.0f;
    g_set.invert_y = 0;
}

// loader.c stores the user directory in 4096 bytes (including its terminator).
enum { SETTINGS_PATH_CAP = 4096 + 32 };

static const char* envs(const char* a, const char* b) {
    const char* e = getenv(a);
    if ((!e || !*e) && b) e = getenv(b);
    return e && *e ? e : NULL;
}

static int stats_env;  // the stats box is on because the launcher says so
static int prompts_file, prompts_env = -1;  // the prompts in settings.ini, and what the launcher made of them (-1: nothing)
void d1_settings_prompts_chosen(void) { prompts_env = -1; }
void d1_settings_load(void) {
    g_set.fps = 60;
    g_set.fps_guard = 1;
    g_set.fullscreen = -1;
    g_set.teleport_distance = 8;
    g_set.resolution = 1080;
    g_set.fsr = 1;
    g_set.fsr_sharp = 0.25f;
    g_set.fov = 0;
    g_set.volume = 100;
    g_set.stats = 0;
    g_set.prompts = 0;
    d1_settings_default_mouse();
    d1_settings_default_keys();
    char p[SETTINGS_PATH_CAP];
    int n = snprintf(p, sizeof p, "%s/settings.ini", g_userdir ? g_userdir : ".");
    FILE* f = n >= 0 && (size_t)n < sizeof p ? fopen(p, "r") : NULL;
    int have_fps = 0;
    if (f) {
        char line[256];
        while (fgets(line, sizeof line, f)) {
            char k[64];
            char v[160];
            if (sscanf(line, " %63[^= ] = %159[^\n]", k, v) != 2) continue;
            if (!strcmp(k, "fps")) { g_set.fps = atoi(v); have_fps = 1; }
            else if (!strcmp(k, "fps_guard")) g_set.fps_guard = atoi(v);
            else if (!strcmp(k, "fullscreen") && (v[0] == '0' || v[0] == '1')) g_set.fullscreen = v[0] - '0';
            else if (!strcmp(k, "teleport_distance")) g_set.teleport_distance = (float)atof(v);
            else if (!strcmp(k, "resolution")) g_set.resolution = atoi(v);
            else if (!strcmp(k, "fsr")) g_set.fsr = atoi(v);
            else if (!strcmp(k, "fsr_sharpness")) g_set.fsr_sharp = (float)atof(v);
            else if (!strcmp(k, "fov")) g_set.fov = (float)atof(v);
            else if (!strcmp(k, "mouse")) g_set.mouse = atoi(v);
            else if (!strcmp(k, "look_sensitivity")) g_set.look_sens = (float)atof(v);
            else if (!strcmp(k, "ads_multiplier")) g_set.ads_mult = (float)atof(v);
            else if (!strcmp(k, "cursor_speed")) g_set.cursor_sens = (float)atof(v);
            else if (!strcmp(k, "invert_y")) g_set.invert_y = atoi(v);
            else if (!strcmp(k, "volume")) g_set.volume = atoi(v);
            else if (!strcmp(k, "stats")) g_set.stats = atoi(v);
            else if (!strcmp(k, "prompts")) g_set.prompts = atoi(v);
            else if (!strncmp(k, "key.", 4)) {
                int a = atoi(k + 4);
                unsigned k0 = 0, k1 = 0;
                if (a >= 0 && a < D1_NACT && sscanf(v, "%u %u", &k0, &k1) >= 1) { g_set.keys[a][0] = (u16)k0; g_set.keys[a][1] = (u16)k1; }
            }
        }
        fclose(f);
        d1_log("[settings] read %s", p);
    }
    // environment variables win where set (the launcher's linux.env)
    const char* e;
    if ((e = envs("D1_FPS", NULL))) { g_set.fps = atoi(e); have_fps = 1; }
    if ((e = envs("D1_FPS_GUARD", NULL))) g_set.fps_guard = *e != '0';
    if ((e = envs("D1_FSR", NULL))) g_set.fsr = *e != '0';
    if ((e = envs("D1_FSR_SHARPNESS", NULL))) g_set.fsr_sharp = (float)atof(e);
    if ((e = envs("D1_MOUSE_LOOK_SENS", "D1_MOUSE_SENS"))) g_set.look_sens = (float)atof(e);
    if ((e = envs("D1_MOUSE_ADS_SENS", NULL))) g_set.ads_mult = (float)atof(e);
    if ((e = envs("D1_MOUSE_INVERT_Y", NULL))) g_set.invert_y = *e != '0';
    if ((e = envs("D1_MOUSE", NULL))) g_set.mouse = *e != '0';
    // the launcher's "Show the frame rate"; not saved, so turning it off there works
    stats_env = (e = envs("D1_OVERLAY", NULL)) && *e != '0' && !g_set.stats;
    if (stats_env) g_set.stats = 2;
    if (!have_fps) g_set.fps = -1;  // -1: default to patch rate; 0: uncapped
    if (!(g_set.teleport_distance >= 1 && g_set.teleport_distance <= 30)) g_set.teleport_distance = 8;
    if (g_set.resolution != 1440 && g_set.resolution != 2160) g_set.resolution = 1080;
    if (g_set.volume < 0) g_set.volume = 0;
    if (g_set.volume > 100) g_set.volume = 100;
    if (g_set.prompts < 0 || g_set.prompts > 2) g_set.prompts = 0;
    // The launcher's "Keyboard keys in the game's prompts": off is the controller's buttons, on is the choice made in F10
    // (or, when that was the controller, whichever was used last). Not saved either.
    prompts_file = g_set.prompts;
    prompts_env = -1;
    if ((e = envs("D1_KBM_PROMPTS", NULL))) prompts_env = g_set.prompts = *e == '0' ? 2 : g_set.prompts == 2 ? 0 : g_set.prompts;
    if (g_set.stats < 0 || g_set.stats > 2) g_set.stats = 0;
    if (!(g_set.look_sens > 0.01f && g_set.look_sens < 50)) g_set.look_sens = 1;
    if (!(g_set.ads_mult > 0.01f && g_set.ads_mult < 10)) g_set.ads_mult = 0.75f;
    if (!(g_set.cursor_sens > 0.01f && g_set.cursor_sens < 50)) g_set.cursor_sens = 1;
    if (g_set.fov && (g_set.fov < 50 || g_set.fov > 120)) g_set.fov = 0;
}

// D1_RESOLUTION wins (the launcher's render size): 1080p, 1440p, 4k, or a size such as 2560x1440.
int d1_settings_resolution(int* fixed) {
    static const struct { const char* name; int height; } sizes[] = {
        {"1080p", 1080}, {"1920x1080", 1080}, {"1440p", 1440}, {"2560x1440", 1440}, {"4k", 2160}, {"2160p", 2160}, {"3840x2160", 2160}};
    const char* e = envs("D1_RESOLUTION", NULL);
    *fixed = e != NULL;
    if (!e) return g_set.resolution;
    for (unsigned i = 0; i < sizeof sizes / sizeof *sizes; i++) if (!strcasecmp(e, sizes[i].name)) return sizes[i].height;
    static int said;  // F10 asks every frame
    if (!said++) d1_log("[res] D1_RESOLUTION=%s: use 1080p, 1440p or 4k", e);
    return 1080;
}

void d1_settings_save(void) {
    char p[SETTINGS_PATH_CAP], tmp[SETTINGS_PATH_CAP + 4];
    int n = snprintf(p, sizeof p, "%s/settings.ini", g_userdir ? g_userdir : ".");
    if (n < 0 || (size_t)n >= sizeof p) return;
    memcpy(tmp, p, (size_t)n);
    memcpy(tmp + n, ".tmp", sizeof ".tmp");
    FILE* f = fopen(tmp, "w");
    if (!f) { d1_log("[settings] could not open %s for writing", tmp); return; }
    fprintf(f, "# d1native settings (the F10 panel writes this file)\n");
    if (g_set.fps >= 0) fprintf(f, "fps = %d\n", g_set.fps);
    if (g_set.fullscreen >= 0) fprintf(f, "fullscreen = %d\n", g_set.fullscreen);
    fprintf(f, "teleport_distance = %.3f\nresolution = %d\n", g_set.teleport_distance, g_set.resolution);
    fprintf(f, "fps_guard = %d\nfsr = %d\nfsr_sharpness = %.2f\nfov = %.0f\n", g_set.fps_guard, g_set.fsr, g_set.fsr_sharp, g_set.fov);
    fprintf(f, "mouse = %d\nlook_sensitivity = %.3f\nads_multiplier = %.3f\ncursor_speed = %.3f\ninvert_y = %d\n", g_set.mouse,
            g_set.look_sens, g_set.ads_mult, g_set.cursor_sens, g_set.invert_y);
    fprintf(f, "volume = %d\nstats = %d\nprompts = %d\n", g_set.volume, stats_env && g_set.stats == 2 ? 0 : g_set.stats,
            g_set.prompts == prompts_env ? prompts_file : g_set.prompts);
    for (int i = 0; i < D1_NACT; i++) fprintf(f, "key.%d = %u %u   # %s\n", i, g_set.keys[i][0], g_set.keys[i][1], d1_actions[i].name);
    int failed = ferror(f);
    if (fclose(f) || failed || rename(tmp, p)) {
        d1_log("[settings] could not save %s", p);
        remove(tmp);
    }
}

const char* d1_key_name(u16 sc) {
    static char buf[16];
    if (sc >= 4 && sc <= 29) { buf[0] = (char)('A' + sc - 4); buf[1] = 0; return buf; }
    if (sc >= 30 && sc <= 38) { buf[0] = (char)('1' + sc - 30); buf[1] = 0; return buf; }
    if (sc >= 58 && sc <= 69) { snprintf(buf, sizeof buf, "F%d", sc - 57); return buf; }
    if (sc >= 89 && sc <= 97) { snprintf(buf, sizeof buf, "Num %d", sc - 88); return buf; }
    switch (sc) {
    case 0: return "";
    case 39: return "0";
    case 40: return "Enter";
    case 41: return "Esc";
    case 42: return "Backspace";
    case 43: return "Tab";
    case 44: return "Space";
    case 45: return "-";
    case 46: return "=";
    case 47: return "[";
    case 48: return "]";
    case 49: return "\\";
    case 51: return ";";
    case 52: return "'";
    case 53: return "`";
    case 54: return ",";
    case 55: return ".";
    case 56: return "/";
    case 57: return "Caps Lock";
    case 73: return "Insert";
    case 74: return "Home";
    case 75: return "Page Up";
    case 76: return "Delete";
    case 77: return "End";
    case 78: return "Page Down";
    case 79: return "Right";
    case 80: return "Left";
    case 81: return "Down";
    case 82: return "Up";
    case 98: return "Num 0";
    case 88: return "Num Enter";
    case 224: return "Left Ctrl";
    case 225: return "Left Shift";
    case 226: return "Left Alt";
    case 228: return "Right Ctrl";
    case 229: return "Right Shift";
    case 230: return "Right Alt";
    }
    snprintf(buf, sizeof buf, "Key %u", sc);
    return buf;
}
