// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: settings the F10 panel changes (saved in <user dir>/settings.ini) and Destiny-2-format
// KBM keybinds (saved in <user dir>/cvars.xml under <namespace name="key_bindings">).
#define _GNU_SOURCE
#include <ctype.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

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
    {"Move forward",        "move_forward",                      0,             AX_LY, -1, {26, 0}},            // W
    {"Move back",           "move_backward",                     0,             AX_LY,  1, {22, 0}},            // S
    {"Move left",           "move_left",                         0,             AX_LX, -1, {4, 0}},             // A
    {"Move right",          "move_right",                        0,             AX_LX,  1, {7, 0}},             // D
    {"Jump",                "jump",                              B_CROSS,       0,      0, {44, 0}},            // Space
    {"Sprint",              "toggle_sprint",                     B_L3,          0,      0, {225, 0}},           // Left Shift
    {"Crouch",              "hold_crouch",                       B_CIRCLE,      0,      0, {224, 0}},           // Left Ctrl
    {"Reload",              "reload",                            B_SQUARE,      0,      0, {21, 0}},            // R
    {"Melee",               "melee",                             B_R1,          0,      0, {6, 0}},             // C
    {"Grenade",             "grenade",                           B_L1,          0,      0, {20, 0}},            // Q
    {"Super",               "super",                             B_L1 | B_R1,   0,      0, {9, 0}},             // F
    {"Switch weapon",       "primary_weapon",                    B_TRIANGLE,    0,      0, {30, 31}},           // 1, 2
    {"Heavy weapon (hold)", "heavy_weapon",                      B_TRIANGLE,    0,      0, {32, 0}},            // 3
    {"Fire",                "fire",                              B_R2,          0,      0, {D1_BIND_LMB, 0}},   // Left Mouse Button
    {"Aim",                 "aim_down_sights",                   B_L2,          0,      0, {D1_BIND_RMB, 0}},   // Right Mouse Button
    {"Highlight / R3",      "highlight_player",                  B_R3,          0,      0, {D1_BIND_MMB, 0}},   // Middle Mouse Button
    {"Character / menu",    "open_start_menu_character_screen",  B_OPTIONS,     0,      0, {58, 12}},           // F1, I
    {"Ghost / Director",    "ui_open_director",                  B_TOUCHPAD,    0,      0, {43, 0}},            // Tab
    {"Emote up",            "emote_1",                           B_UP,          0,      0, {82, 0}},            // Up
    {"Emote down",          "emote_2",                           B_DOWN,        0,      0, {81, 0}},            // Down
    {"Emote left",          "emote_3",                           B_LEFT,        0,      0, {80, 0}},            // Left
    {"Emote right",         "emote_4",                           B_RIGHT,       0,      0, {79, 0}},            // Right
    {"Look up (keys)",      "look_up",                           0,             AX_RY, -1, {0, 0}},
    {"Look down (keys)",    "look_down",                         0,             AX_RY,  1, {0, 0}},
    {"Look left (keys)",    "look_left",                         0,             AX_RX, -1, {0, 0}},
    {"Look right (keys)",   "look_right",                        0,             AX_RX,  1, {0, 0}},
    {"Interact",            "interact",                          B_SQUARE,      0,      0, {8, 0}},             // E
    {"Return to Orbit",     "return_to_orbit",                   0,             0,      0, {18, 0}},            // O
};

D1Settings g_set;

void d1_settings_default_keys(void) {
    for (int i = 0; i < D1_NACT; i++) { g_set.keys[i][0] = d1_actions[i].def[0]; g_set.keys[i][1] = d1_actions[i].def[1]; }
}
// Pad buttons that can be left without a keyboard key. In menus the left and right mouse buttons
// are Select and Inspect, so L2 ("Show Damage Types") and R2 get Z and X there unless Aim and Fire
// have keyboard keys of their own. Triangle gets V when Switch weapon and Heavy weapon have no key.
u16 d1_spare_key(int button) {
    static const struct { u8 a, b, key; } spare[3] = {{14, 14, 29}, {13, 13, 27}, {11, 12, 25}};
    const u16 *a = g_set.keys[spare[button].a], *b = g_set.keys[spare[button].b];
    u16 own = 0;
    if (a[0] && !d1_bind_is_mouse(a[0])) own = a[0];
    else if (a[1] && !d1_bind_is_mouse(a[1])) own = a[1];
    else if (b[0] && !d1_bind_is_mouse(b[0])) own = b[0];
    else if (b[1] && !d1_bind_is_mouse(b[1])) own = b[1];
    u16 sc = spare[button].key;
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

// ---- Destiny 2 cvars.xml key token table ----
static const struct { u16 code; const char* tok; } k_cvar_keys[] = {
    {0, "unused"},
    {40, "enter"}, {41, "escape"}, {42, "backspace"}, {43, "tab"}, {44, "space"},
    {45, "minus"}, {46, "equals"}, {47, "left_bracket"}, {48, "right_bracket"},
    {49, "backslash"}, {51, "semicolon"}, {52, "apostrophe"}, {53, "grave"},
    {54, "comma"}, {55, "period"}, {56, "slash"}, {57, "caps_lock"},
    {73, "insert"}, {74, "home"}, {75, "page_up"}, {76, "delete"}, {77, "end"}, {78, "page_down"},
    {79, "right"}, {80, "left"}, {81, "down"}, {82, "up"}, {88, "numpad_enter"},
    {98, "numpad_0"},
    {224, "left_control"}, {225, "left_shift"}, {226, "left_alt"},
    {228, "right_control"}, {229, "right_shift"}, {230, "right_alt"},
    {D1_BIND_LMB, "left_mouse_button"},
    {D1_BIND_RMB, "right_mouse_button"},
    {D1_BIND_MMB, "middle_mouse_button"},
    {D1_BIND_MB4, "mouse_button_4"},
    {D1_BIND_MB5, "mouse_button_5"},
    {D1_BIND_MWU, "mouse_wheel_up"},
    {D1_BIND_MWD, "mouse_wheel_down"},
};

const char* d1_cvar_key_token(u16 sc) {
    static char buf[24];
    if (sc >= 4 && sc <= 29) { buf[0] = (char)('a' + sc - 4); buf[1] = 0; return buf; }
    if (sc >= 30 && sc <= 38) { buf[0] = (char)('1' + sc - 30); buf[1] = 0; return buf; }
    if (sc == 39) return "0";
    if (sc >= 58 && sc <= 69) { snprintf(buf, sizeof buf, "f%d", sc - 57); return buf; }
    if (sc >= 89 && sc <= 97) { snprintf(buf, sizeof buf, "numpad_%d", sc - 88); return buf; }
    for (unsigned i = 0; i < sizeof k_cvar_keys / sizeof *k_cvar_keys; i++)
        if (k_cvar_keys[i].code == sc) return k_cvar_keys[i].tok;
    snprintf(buf, sizeof buf, "scancode_%u", sc);
    return buf;
}

u16 d1_cvar_parse_key(const char* tok) {
    if (!tok) return 0;
    while (*tok && isspace((unsigned char)*tok)) tok++;
    char s[48];
    size_t n = 0;
    while (tok[n] && !isspace((unsigned char)tok[n]) && n + 1 < sizeof s) {
        s[n] = (char)tolower((unsigned char)tok[n]);
        n++;
    }
    s[n] = 0;
    if (!n || !strcmp(s, "unused") || !strcmp(s, "none")) return 0;
    if (n == 1) {
        if (s[0] >= 'a' && s[0] <= 'z') return (u16)(4 + (s[0] - 'a'));
        if (s[0] >= '1' && s[0] <= '9') return (u16)(30 + (s[0] - '1'));
        if (s[0] == '0') return 39;
    }
    if (s[0] == 'f' && n >= 2 && n <= 3 && isdigit((unsigned char)s[1])) {
        int fn = atoi(s + 1);
        if (fn >= 1 && fn <= 12) return (u16)(57 + fn);
    }
    if ((!strncmp(s, "numpad_", 7) || !strncmp(s, "num_", 4))) {
        const char* rest = s[3] == '_' ? (s + 4) : (s + 7);
        if (strlen(rest) == 1 && rest[0] >= '1' && rest[0] <= '9') return (u16)(88 + (rest[0] - '0'));
        if (!strcmp(rest, "0")) return 98;
        if (!strcmp(rest, "enter") || !strcmp(rest, "return")) return 88;
    }
    if (!strncmp(s, "scancode_", 9)) {
        unsigned sc = (unsigned)atoi(s + 9);
        return sc < 512 ? (u16)sc : 0;
    }
    for (unsigned i = 0; i < sizeof k_cvar_keys / sizeof *k_cvar_keys; i++)
        if (!strcmp(s, k_cvar_keys[i].tok)) return k_cvar_keys[i].code;
    // Common Destiny 2 / user aliases
    if (!strcmp(s, "return")) return 40;
    if (!strcmp(s, "esc")) return 41;
    if (!strcmp(s, "lcontrol") || !strcmp(s, "left_ctrl") || !strcmp(s, "lctrl")) return 224;
    if (!strcmp(s, "rcontrol") || !strcmp(s, "right_ctrl") || !strcmp(s, "rctrl")) return 228;
    if (!strcmp(s, "lshift")) return 225;
    if (!strcmp(s, "rshift")) return 229;
    if (!strcmp(s, "lalt")) return 226;
    if (!strcmp(s, "ralt")) return 230;
    if (!strcmp(s, "tilde") || !strcmp(s, "backquote")) return 53;
    if (!strcmp(s, "up_arrow")) return 82;
    if (!strcmp(s, "down_arrow")) return 81;
    if (!strcmp(s, "left_arrow")) return 80;
    if (!strcmp(s, "right_arrow")) return 79;
    if (!strcmp(s, "lmb") || !strcmp(s, "mouse1")) return D1_BIND_LMB;
    if (!strcmp(s, "rmb") || !strcmp(s, "mouse2")) return D1_BIND_RMB;
    if (!strcmp(s, "mmb") || !strcmp(s, "mouse3")) return D1_BIND_MMB;
    if (!strcmp(s, "mouse4") || !strcmp(s, "extra_mouse_button_1")) return D1_BIND_MB4;
    if (!strcmp(s, "mouse5") || !strcmp(s, "extra_mouse_button_2")) return D1_BIND_MB5;
    return 0;
}

static int xml_extract_attr(const char* line, const char* attr, char* out, size_t cap) {
    char pat[48];
    snprintf(pat, sizeof pat, "%s=\"", attr);
    const char* p = strstr(line, pat);
    if (!p) return 0;
    p += strlen(pat);
    const char* end = strchr(p, '"');
    if (!end) return 0;
    size_t len = (size_t)(end - p);
    if (len >= cap) len = cap - 1;
    memcpy(out, p, len);
    out[len] = 0;
    return 1;
}

static int cvar_canonical_action(const char* name) {
    for (int i = 0; i < D1_NACT; i++)
        if (d1_actions[i].cvar && !strcmp(d1_actions[i].cvar, name)) return i;
    return -1;
}

static int cvar_alias_action(const char* name) {
    // Destiny 2 fallback aliases mapped to the corresponding D1 action only when the canonical
    // cvar was not set and the alias carries a non-empty binding (never unbinding via "unused").
    if (!strcmp(name, "toggle_crouch")) return D1_KEY_CROUCH;
    if (!strcmp(name, "hold_sprint")) return D1_KEY_SPRINT;
    if (!strcmp(name, "light_attack") || !strcmp(name, "charged_melee") || !strcmp(name, "uncharged_melee")) return D1_KEY_MELEE;
    if (!strcmp(name, "special_weapon") || !strcmp(name, "switch_weapons")) return D1_KEY_SWITCH;
    if (!strcmp(name, "ui_open_start_menu_settings_top")) return D1_KEY_MENU;
    return -1;
}

static _Atomic u64 g_keys_gen = 1;
static time_t g_cvars_mtime;
static long g_cvars_mtim_nsec;
static off_t g_cvars_size;
static int g_cvars_stamp_valid;
static int g_cvars_damaged;
static int g_keys_newer; // 1 when settings.ini holds newer bindings than a read-only/locked cvars.xml
static u16 g_saved_keys[D1_NACT][2];
static int g_saved_keys_valid;

u64 d1_settings_keys_gen(void) {
    return atomic_load_explicit(&g_keys_gen, memory_order_acquire);
}

void d1_settings_bump_keys_gen(void) {
    atomic_fetch_add_explicit(&g_keys_gen, 1, memory_order_release);
}

static void cvars_note_stamp(const char* path) {
    struct stat st;
    if (!path || stat(path, &st) != 0) return;
    g_cvars_mtime = st.st_mtime;
#ifdef _WIN32
    g_cvars_mtim_nsec = 0;
#else
    g_cvars_mtim_nsec = st.st_mtim.tv_nsec;
#endif
    g_cvars_size = st.st_size;
    g_cvars_stamp_valid = 1;
}

static int cvars_parse_into(const char* path, u16 keys[D1_NACT][2]) {
    if (!path || !*path) return 0;
    FILE* f = fopen(path, "r");
    if (!f) return 0;
    char line[512];
    int saw_open = 0, saw_close = 0, in_keys = 0, loaded = 0;
    u8 seen_canonical[D1_NACT] = {0};
    while (fgets(line, sizeof line, f)) {
        if (strstr(line, "<cvars")) saw_open = 1;
        if (strstr(line, "</cvars>")) saw_close = 1;
        if (strstr(line, "<namespace")) {
            char ns[64] = "";
            if (xml_extract_attr(line, "name", ns, sizeof ns))
                in_keys = !strcmp(ns, "key_bindings");
            continue;
        }
        if (strstr(line, "</namespace")) { in_keys = 0; continue; }
        if (!in_keys || !strstr(line, "<cvar")) continue;
        char name[96] = "", val[96] = "";
        if (!xml_extract_attr(line, "name", name, sizeof name) ||
            !xml_extract_attr(line, "value", val, sizeof val))
            continue;
        int canon = cvar_canonical_action(name);
        int act = canon >= 0 ? canon : cvar_alias_action(name);
        if (act < 0) continue;
        u16 k0 = 0, k1 = 0;
        char* bang = strchr(val, '!');
        if (bang) {
            *bang = 0;
            k0 = d1_cvar_parse_key(val);
            k1 = d1_cvar_parse_key(bang + 1);
        } else {
            k0 = d1_cvar_parse_key(val);
        }
        if (canon >= 0) {
            keys[act][0] = k0;
            keys[act][1] = k1;
            seen_canonical[act] = 1;
            loaded++;
        } else if (!seen_canonical[act] && (k0 || k1)) {
            keys[act][0] = k0;
            keys[act][1] = k1;
            loaded++;
        }
    }
    fclose(f);
    return (saw_open && saw_close) ? loaded : 0;
}

int d1_cvars_load(const char* path) {
    u16 tmp[D1_NACT][2];
    memcpy(tmp, g_set.keys, sizeof tmp);
    int loaded = cvars_parse_into(path, tmp);
    if (loaded > 0) {
        memcpy(g_set.keys, tmp, sizeof tmp);
        memcpy(g_saved_keys, g_set.keys, sizeof g_saved_keys);
        g_saved_keys_valid = 1;
        g_cvars_damaged = 0;
        cvars_note_stamp(path);
        d1_settings_bump_keys_gen();
        d1_log("[settings] read %s (%d key bindings)", path, loaded);
    }
    return loaded > 0;
}

int d1_cvars_poll_reload(void) {
    const char* dir = g_userdir ? g_userdir : ".";
    char cp[4096 + 32];
    int cn = snprintf(cp, sizeof cp, "%s/cvars.xml", dir);
    if (cn < 0 || (size_t)cn >= sizeof cp) return 0;
    struct stat st;
    if (stat(cp, &st) != 0) return 0;
#ifdef _WIN32
    long nsec = 0;
#else
    long nsec = st.st_mtim.tv_nsec;
#endif
    if (g_cvars_stamp_valid && st.st_mtime == g_cvars_mtime &&
        nsec == g_cvars_mtim_nsec && st.st_size == g_cvars_size)
        return 0;
    u16 tmp[D1_NACT][2];
    memcpy(tmp, g_set.keys, sizeof tmp);
    int loaded = cvars_parse_into(cp, tmp);
    if (loaded <= 0) return 0; // mid-write or invalid file: keep existing live binds intact
    g_cvars_mtime = st.st_mtime;
    g_cvars_mtim_nsec = nsec;
    g_cvars_size = st.st_size;
    g_cvars_stamp_valid = 1;
    g_cvars_damaged = 0;
    if (memcmp(tmp, g_set.keys, sizeof tmp) != 0) {
        memcpy(g_set.keys, tmp, sizeof tmp);
        memcpy(g_saved_keys, g_set.keys, sizeof g_saved_keys);
        g_saved_keys_valid = 1;
        d1_settings_bump_keys_gen();
        d1_log("[settings] reloaded %s (%d key bindings)", cp, loaded);
        return 1;
    }
    return 0;
}

static void write_cvar_line(FILE* f, const char* indent, int act) {
    char k0[24], k1[24];
    snprintf(k0, sizeof k0, "%s", d1_cvar_key_token(g_set.keys[act][0]));
    snprintf(k1, sizeof k1, "%s", d1_cvar_key_token(g_set.keys[act][1]));
    fprintf(f, "%s<cvar name=\"%s\" value=\"%s!%s\" />\n", indent, d1_actions[act].cvar, k0, k1);
}

int d1_cvars_save(const char* path) {
    if (!path || !*path) return -1;
    size_t n = strlen(path);
    if (n + 5 >= 4096 + 40) return -1;
    char tmp[4096 + 48];
    memcpy(tmp, path, n);
    memcpy(tmp + n, ".tmp", 5);

    // Check if an existing valid cvars.xml has a key_bindings section we can update in place,
    // preserving comments, other namespaces, and unknown cvar entries verbatim.
    int preserve = 0;
    FILE* old = fopen(path, "r");
    if (old) {
        char line[512];
        int in_keys = 0, saw_ns_end = 0, saw_root_end = 0;
        while (fgets(line, sizeof line, old)) {
            if (strstr(line, "<namespace")) {
                char ns[64] = "";
                if (xml_extract_attr(line, "name", ns, sizeof ns) && !strcmp(ns, "key_bindings"))
                    in_keys = 1;
            } else if (in_keys && strstr(line, "</namespace")) {
                saw_ns_end = 1;
                in_keys = 0;
            }
            if (strstr(line, "</cvars>")) saw_root_end = 1;
        }
        if (saw_ns_end && saw_root_end) {
            rewind(old);
            preserve = 1;
        } else {
            fclose(old);
            old = NULL;
        }
    }

    FILE* f = fopen(tmp, "w");
    if (!f) {
        if (old) fclose(old);
        d1_log("[settings] could not open %s for writing", tmp);
        return -1;
    }

    if (preserve && old) {
        char line[512];
        int in_keys = 0;
        u8 written[D1_NACT] = {0};
        while (fgets(line, sizeof line, old)) {
            if (strstr(line, "<namespace")) {
                char ns[64] = "";
                if (xml_extract_attr(line, "name", ns, sizeof ns))
                    in_keys = !strcmp(ns, "key_bindings");
                fputs(line, f);
                continue;
            }
            if (in_keys && strstr(line, "</namespace")) {
                for (int i = 0; i < D1_NACT; i++)
                    if (!written[i]) write_cvar_line(f, "    ", i);
                in_keys = 0;
                fputs(line, f);
                continue;
            }
            if (in_keys && strstr(line, "<cvar")) {
                char name[96] = "";
                if (xml_extract_attr(line, "name", name, sizeof name)) {
                    int act = cvar_canonical_action(name);
                    if (act >= 0 && !written[act]) {
                        char indent[32] = "    ";
                        size_t il = 0;
                        while (il < sizeof indent - 1 && (line[il] == ' ' || line[il] == '\t')) {
                            indent[il] = line[il];
                            il++;
                        }
                        if (il > 0) indent[il] = 0;
                        write_cvar_line(f, indent, act);
                        written[act] = 1;
                        continue;
                    }
                }
            }
            fputs(line, f);
        }
        fclose(old);
    } else {
        if (old) fclose(old);
        fprintf(f, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
        fprintf(f, "<cvars>\n");
        fprintf(f, "  <namespace name=\"key_bindings\">\n");
        for (int i = 0; i < D1_NACT; i++)
            write_cvar_line(f, "    ", i);
        fprintf(f, "  </namespace>\n");
        fprintf(f, "</cvars>\n");
    }

    int failed = ferror(f);
    if (fclose(f) || failed || rename(tmp, path)) {
        d1_log("[settings] could not save %s", path);
        remove(tmp);
        return -1;
    }
    memcpy(g_saved_keys, g_set.keys, sizeof g_saved_keys);
    g_saved_keys_valid = 1;
    g_cvars_damaged = 0;
    cvars_note_stamp(path);
    return 0;
}

// loader.c stores the user directory in 4096 bytes (including its terminator).
enum { SETTINGS_PATH_CAP = 4096 + 32 };

static const char* envs(const char* a, const char* b) {
    const char* e = getenv(a);
    if ((!e || !*e) && b) e = getenv(b);
    return e && *e ? e : NULL;
}

static void ensure_mouse_bind(int act, u16 mbind) {
    if (g_set.keys[act][0] == mbind || g_set.keys[act][1] == mbind) return;
    if (!g_set.keys[act][0]) g_set.keys[act][0] = mbind;
    else if (!g_set.keys[act][1]) g_set.keys[act][1] = mbind;
}

static int legacy_key_taken(u16 sc, int exclude_act) {
    for (int i = 0; i < 26; i++) {
        if (i == exclude_act) continue;
        if (g_set.keys[i][0] == sc || g_set.keys[i][1] == sc) return 1;
    }
    return 0;
}

static int stats_env;  // the stats box is on because the launcher says so
static int prompts_file, prompts_env = -1;  // the prompts in settings.ini, and what the launcher made of them (-1: nothing)
void d1_settings_prompts_chosen(void) { prompts_env = -1; }
void d1_settings_load(void) {
    g_cvars_damaged = 0;
    g_cvars_stamp_valid = 0;
    g_keys_newer = 0;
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
    char p[SETTINGS_PATH_CAP], cp[SETTINGS_PATH_CAP];
    const char* dir = g_userdir ? g_userdir : ".";
    int n = snprintf(p, sizeof p, "%s/settings.ini", dir);
    int cn = snprintf(cp, sizeof cp, "%s/cvars.xml", dir);
    FILE* f = n >= 0 && (size_t)n < sizeof p ? fopen(p, "r") : NULL;
    int have_fps = 0, had_legacy_keys = 0, ini_keys_newer = 0;
    if (f) {
        char line[256];
        while (fgets(line, sizeof line, f)) {
            char k[64];
            char v[160];
            if (sscanf(line, " %63[^= ] = %159[^\n]", k, v) != 2) continue;
            if (!strcmp(k, "fps")) { g_set.fps = atoi(v); have_fps = 1; }
            else if (!strcmp(k, "fps_guard")) g_set.fps_guard = atoi(v);
            else if (!strcmp(k, "interp")) g_set.interp = atoi(v) != 0;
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
            else if (!strcmp(k, "keys_newer")) ini_keys_newer = atoi(v) != 0;
            else if (!strncmp(k, "key.", 4)) {
                int a = atoi(k + 4);
                unsigned k0 = 0, k1 = 0;
                if (a >= 0 && a < D1_NACT && sscanf(v, "%u %u", &k0, &k1) >= 1) {
                    g_set.keys[a][0] = (u16)k0;
                    g_set.keys[a][1] = (u16)k1;
                    had_legacy_keys = 1;
                }
            }
        }
        fclose(f);
        d1_log("[settings] read %s", p);
    }
    // Destiny-2-format cvars.xml owns KBM keybinds when present and valid; settings.ini also
    // carries key.N lines as a fallback/mirror. If cvars.xml is empty or damaged, keep the
    // settings.ini bindings and leave the damaged file untouched. If cvars.xml does not exist yet
    // on upgrade from legacy settings.ini, carry over all user bindings cleanly and materialize it.
    struct stat cv_st;
    int cvars_exists = cn >= 0 && (size_t)cn < sizeof cp && stat(cp, &cv_st) == 0;
    int have_cvars = 0;
    if (ini_keys_newer && had_legacy_keys) {
        // A previous save wrote newer bindings to settings.ini because cvars.xml could not be
        // updated (e.g. read-only or locked on Windows): keep settings.ini bindings and retry
        // writing cvars.xml on the next save.
        g_keys_newer = 1;
        g_saved_keys_valid = 0;
        if (cvars_exists) cvars_note_stamp(cp);
        d1_log("[settings] settings.ini has newer keybindings than %s: keeping settings.ini bindings", cp);
    } else {
        have_cvars = cvars_exists && d1_cvars_load(cp);
        if (cvars_exists && !have_cvars) {
            g_cvars_damaged = 1;
            d1_log("[settings] %s is empty or damaged: keeping settings.ini bindings and leaving it untouched", cp);
        }
    }
    if (!cvars_exists && had_legacy_keys && !ini_keys_newer) {
        int had_new_interact = 0, had_new_orbit = 0;
        // Re-check whether key.26 / key.27 were already written by a newer settings.ini.
        if (g_set.keys[D1_KEY_INTERACT][0] != 8 || g_set.keys[D1_KEY_INTERACT][1] != 0) had_new_interact = 1;
        if (g_set.keys[D1_KEY_ORBIT][0] != 18 || g_set.keys[D1_KEY_ORBIT][1] != 0) had_new_orbit = 1;

        if (g_set.keys[D1_KEY_JUMP][0] == 44 && g_set.keys[D1_KEY_JUMP][1] == 40) g_set.keys[D1_KEY_JUMP][1] = 0;
        if (g_set.keys[D1_KEY_CROUCH][0] == 224 && g_set.keys[D1_KEY_CROUCH][1] == 42) g_set.keys[D1_KEY_CROUCH][1] = 0;
        int moved_e = 0;
        if (g_set.keys[D1_KEY_RELOAD][0] == 21 && g_set.keys[D1_KEY_RELOAD][1] == 8) {
            g_set.keys[D1_KEY_RELOAD][1] = 0;
            moved_e = 1;
        }
        if (g_set.keys[D1_KEY_GHOST][0] == 43 && g_set.keys[D1_KEY_GHOST][1] == 16) g_set.keys[D1_KEY_GHOST][1] = 0;
        // On legacy main, LMB/RMB/MMB always fired/aimed/R3 regardless of key.13..15: keep any
        // custom keyboard key AND add the default mouse bind whenever a slot is free.
        ensure_mouse_bind(D1_KEY_FIRE, D1_BIND_LMB);
        ensure_mouse_bind(D1_KEY_AIM, D1_BIND_RMB);
        ensure_mouse_bind(D1_KEY_R3, D1_BIND_MMB);
        if (g_set.keys[D1_KEY_MENU][0] == 12 && !g_set.keys[D1_KEY_MENU][1]) {
            g_set.keys[D1_KEY_MENU][0] = 58;
            g_set.keys[D1_KEY_MENU][1] = 12;
        }
        // Do not collide default Interact (E) or Return to Orbit (O) with a player's existing keys.
        if (!had_new_interact) {
            if (legacy_key_taken(8, moved_e ? D1_KEY_RELOAD : -1)) {
                g_set.keys[D1_KEY_INTERACT][0] = 0;
                g_set.keys[D1_KEY_INTERACT][1] = 0;
            } else if (moved_e) {
                g_set.keys[D1_KEY_INTERACT][0] = 8;
                g_set.keys[D1_KEY_INTERACT][1] = 0;
            }
        }
        if (!had_new_orbit && legacy_key_taken(18, -1)) {
            g_set.keys[D1_KEY_ORBIT][0] = 0;
            g_set.keys[D1_KEY_ORBIT][1] = 0;
        }
        if (g_userdir && cn >= 0 && (size_t)cn < sizeof cp)
            d1_cvars_save(cp);
    }
    if (!g_keys_newer) {
        memcpy(g_saved_keys, g_set.keys, sizeof g_saved_keys);
        g_saved_keys_valid = 1;
    }
    // environment variables win where set (the launcher's linux.env)
    const char* e;
    if ((e = envs("D1_FPS", NULL))) { g_set.fps = atoi(e); have_fps = 1; }
    if ((e = envs("D1_FPS_GUARD", NULL))) g_set.fps_guard = *e != '0';
    // Its own name: the launcher sets D1_INTERP=1 for the emulator, and the port gets the same environment.
    if ((e = envs("D1_NATIVE_INTERP", NULL))) g_set.interp = *e != '0';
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
    char p[SETTINGS_PATH_CAP], tmp[SETTINGS_PATH_CAP + 4], cp[SETTINGS_PATH_CAP];
    const char* dir = g_userdir ? g_userdir : ".";
    int n = snprintf(p, sizeof p, "%s/settings.ini", dir);
    if (n < 0 || (size_t)n >= sizeof p) return;

    int keys_changed = !g_saved_keys_valid || memcmp(g_saved_keys, g_set.keys, sizeof g_saved_keys) != 0;
    int cn = snprintf(cp, sizeof cp, "%s/cvars.xml", dir);
    if (!g_cvars_damaged && cn >= 0 && (size_t)cn < sizeof cp) {
        struct stat st;
        int cvars_missing = stat(cp, &st) != 0;
        if (keys_changed || cvars_missing || g_keys_newer) {
            if (d1_cvars_save(cp) == 0) {
                g_keys_newer = 0;
            } else {
                // cvars.xml could not be written (read-only or locked on Windows): mark settings.ini
                // as newer so it wins on next load and leave g_saved_keys stale to retry later.
                g_keys_newer = 1;
                g_saved_keys_valid = 0;
            }
        }
    } else if (g_cvars_damaged && keys_changed) {
        g_keys_newer = 1;
        g_saved_keys_valid = 0;
    }

    memcpy(tmp, p, (size_t)n);
    memcpy(tmp + n, ".tmp", sizeof ".tmp");
    FILE* f = fopen(tmp, "w");
    if (!f) { d1_log("[settings] could not open %s for writing", tmp); return; }
    fprintf(f, "# d1native settings (the F10 panel writes this file; KBM keybinds live in cvars.xml)\n");
    if (g_set.fps >= 0) fprintf(f, "fps = %d\n", g_set.fps);
    if (g_set.fullscreen >= 0) fprintf(f, "fullscreen = %d\n", g_set.fullscreen);
    if (g_set.interp) fprintf(f, "interp = 1\n");
    fprintf(f, "teleport_distance = %.3f\nresolution = %d\n", g_set.teleport_distance, g_set.resolution);
    fprintf(f, "fps_guard = %d\nfsr = %d\nfsr_sharpness = %.2f\nfov = %.0f\n", g_set.fps_guard, g_set.fsr, g_set.fsr_sharp, g_set.fov);
    fprintf(f, "mouse = %d\nlook_sensitivity = %.3f\nads_multiplier = %.3f\ncursor_speed = %.3f\ninvert_y = %d\n", g_set.mouse,
            g_set.look_sens, g_set.ads_mult, g_set.cursor_sens, g_set.invert_y);
    fprintf(f, "volume = %d\nstats = %d\nprompts = %d\n", g_set.volume, stats_env && g_set.stats == 2 ? 0 : g_set.stats,
            g_set.prompts == prompts_env ? prompts_file : g_set.prompts);
    if (g_keys_newer) fprintf(f, "keys_newer = 1\n");
    // Keep writing key.N lines to settings.ini as a fallback/mirror (protects against read-only
    // or damaged cvars.xml and lets older builds read bindings back).
    for (int i = 0; i < D1_NACT; i++)
        fprintf(f, "key.%d = %u %u\n", i, (unsigned)g_set.keys[i][0], (unsigned)g_set.keys[i][1]);
    int failed = ferror(f);
    if (fclose(f) || failed || rename(tmp, p)) {
        d1_log("[settings] could not save %s", p);
        remove(tmp);
    }
    if (keys_changed)
        d1_settings_bump_keys_gen();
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
    case D1_BIND_LMB: return "LMB";
    case D1_BIND_RMB: return "RMB";
    case D1_BIND_MMB: return "MMB";
    case D1_BIND_MB4: return "Mouse 4";
    case D1_BIND_MB5: return "Mouse 5";
    case D1_BIND_MWU: return "Wheel Up";
    case D1_BIND_MWD: return "Wheel Down";
    }
    snprintf(buf, sizeof buf, "Key %u", sc);
    return buf;
}
