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
#include "d1rules.h"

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

// Where an action is live. On-foot actions stay live with a sword or relic, except the gun's own three.
#define GUN  D1_CTX_FOOT
#define FOOT (D1_CTX_FOOT | D1_CTX_SWORD)
#define VEH  D1_CTX_VEH
#define SWD  D1_CTX_SWORD
#define ALL  (D1_CTX_FOOT | D1_CTX_VEH | D1_CTX_SWORD)
const D1Action d1_actions[D1_NACT] = {
    {"Move forward",        "move_forward",                      0,             AX_LY, -1, {26, 0}, ALL},            // W
    {"Move back",           "move_backward",                     0,             AX_LY,  1, {22, 0}, ALL},            // S
    {"Move left",           "move_left",                         0,             AX_LX, -1, {4, 0}, ALL},             // A
    {"Move right",          "move_right",                        0,             AX_LX,  1, {7, 0}, ALL},             // D
    {"Jump",                "jump",                              B_CROSS,       0,      0, {44, 0}, FOOT},            // Space
    {"Sprint",              "toggle_sprint",                     B_L3,          0,      0, {225, 0}, FOOT},           // Left Shift
    {"Crouch",              "hold_crouch",                       B_CIRCLE,      0,      0, {224, 0}, FOOT},           // Left Ctrl
    {"Reload",              "reload",                            B_SQUARE,      0,      0, {21, 0}, FOOT},            // R
    {"Melee",               "melee",                             B_R1,          0,      0, {6, 0}, GUN},             // C
    {"Grenade",             "grenade",                           B_L1,          0,      0, {20, 0}, FOOT},            // Q
    {"Super",               "super",                             B_L1 | B_R1,   0,      0, {9, 0}, FOOT},             // F
    {"Switch weapon",       "primary_weapon",                    B_TRIANGLE,    0,      0, {30, 31}, FOOT},           // 1, 2
    {"Heavy weapon (hold)", "heavy_weapon",                      B_TRIANGLE,    0,      0, {32, 0}, FOOT},            // 3
    {"Fire",                "fire",                              B_R2,          0,      0, {D1_BIND_LMB, 0}, GUN},   // Left Mouse Button
    {"Aim",                 "aim_down_sights",                   B_L2,          0,      0, {D1_BIND_RMB, 0}, GUN},   // Right Mouse Button
    {"Highlight / R3",      "highlight_player",                  B_R3,          0,      0, {D1_BIND_MMB, 0}, ALL},   // Middle Mouse Button
    {"Character / menu",    "open_start_menu_character_screen",  B_OPTIONS,     0,      0, {58, 12}, ALL},           // F1, I
    {"Ghost / Director",    "ui_open_director",                  B_TOUCHPAD,    0,      0, {43, 0}, ALL},            // Tab
    {"Emote up",            "emote_1",                           B_UP,          0,      0, {82, 0}, ALL},            // Up
    {"Emote down",          "emote_2",                           B_DOWN,        0,      0, {81, 0}, ALL},            // Down
    {"Emote left",          "emote_3",                           B_LEFT,        0,      0, {80, 0}, ALL},            // Left
    {"Emote right",         "emote_4",                           B_RIGHT,       0,      0, {79, 0}, ALL},            // Right
    {"Look up (keys)",      "look_up",                           0,             AX_RY, -1, {0, 0}, ALL},
    {"Look down (keys)",    "look_down",                         0,             AX_RY,  1, {0, 0}, ALL},
    {"Look left (keys)",    "look_left",                         0,             AX_RX, -1, {0, 0}, ALL},
    {"Look right (keys)",   "look_right",                        0,             AX_RX,  1, {0, 0}, ALL},
    {"Interact",            "interact",                          B_SQUARE,      0,      0, {8, 0}, FOOT},             // E
    {"Return to Orbit",     "return_to_orbit",                   0,             0,      0, {18, 0}, ALL},            // O
    {"Vehicle primary fire","vehicle_primary_fire",              B_R2,          0,      0, {D1_BIND_LMB, 0}, VEH, {D1_KEY_FIRE, D1_KEY_FIRE}},   // Left Mouse Button
    {"Vehicle boost",       "vehicle_boost",                     B_L2,          0,      0, {D1_BIND_RMB, 0}, VEH, {D1_KEY_AIM, D1_KEY_AIM}},   // Right Mouse Button
    {"Vehicle brake / roll","vehicle_brake",                     B_R2,          0,      0, {225, 0}, VEH, {D1_KEY_SPRINT, D1_KEY_SPRINT}},           // Left Shift
    {"Vehicle dodge left",  "vehicle_dodge_left",                B_L1,          0,      0, {0, 0}, VEH, {0, 0}},                                  // optional key (double-tap Move left always dodges)
    {"Vehicle dodge right", "vehicle_dodge_right",               B_R1,          0,      0, {0, 0}, VEH, {0, 0}},                                  // optional key (double-tap Move right always dodges)
    {"Exit vehicle",        "vehicle_exit",                      B_SQUARE,      0,      0, {44, 0}, VEH, {D1_KEY_JUMP, 0}},                       // Space
    {"Sparrow horn",        "vehicle_horn",                      B_CIRCLE,      0,      0, {9, 0}, VEH, {0, 0}},                                  // F (D2 SRL vehicle_honk; VEH context never conflicts with on-foot Super/Grenade)
    {"Sword light attack",  "light_attack",                      B_R1,          0,      0, {D1_BIND_LMB, 0}, SWD, {D1_KEY_FIRE, D1_KEY_FIRE}},   // Left Mouse Button
    {"Sword heavy attack",  "heavy_attack",                      B_R2,          0,      0, {D1_BIND_RMB, 0}, SWD, {D1_KEY_AIM, D1_KEY_AIM}},   // Right Mouse Button
    {"Sword block",         "block",                             B_L2,          0,      0, {6, 0}, SWD, {D1_KEY_MELEE, D1_KEY_MELEE}},             // C
    {"Teleport forward (This PC)",          NULL,                0,             0,      0, {58, 0}, D1_CTX_HOT},      // F1
    {"Settings panel",                      NULL,                0,             0,      0, {67, 0}, D1_CTX_HOT},      // F10
    {"Fullscreen",                          NULL,                0,             0,      0, {68, 0}, D1_CTX_HOT},      // F11
    {"Screenshot",                          NULL,                0,             0,      0, {69, 0}, D1_CTX_HOT},      // F12
    {"Join fireteam invitation (hold)",     NULL,                0,             0,      0, {28, 0}, D1_CTX_HOT},      // Y
    {"Ignore fireteam invitation",          NULL,                0,             0,      0, {17, 0}, D1_CTX_HOT},      // N
    {"Mark problem",                        NULL,                0,             0,      0, {66, 0}, D1_CTX_HOT},      // F9
};
#undef GUN
#undef FOOT
#undef VEH
#undef SWD
#undef ALL

D1Settings g_set;

void d1_settings_default_keys(void) {
    g_set.follow = 0;
    for (int i = 0; i < D1_NACT; i++) {
        g_set.keys[i][0] = d1_actions[i].def[0];
        g_set.keys[i][1] = d1_actions[i].def[1];
        if (d1_actions[i].ctx == D1_CTX_VEH || d1_actions[i].ctx == D1_CTX_SWORD) g_set.follow |= 1ull << i;
    }
}
int d1_key_moves(u16 code) {
    for (int m = D1_KEY_FWD; m <= D1_KEY_RIGHT; m++)
        if (code && (g_set.keys[m][0] == code || g_set.keys[m][1] == code)) return 1;
    return 0;
}
// A keyboard key (SDL scancodes 4..231), or mouse 4 / 5: the left, right and middle buttons and the wheel would take
// the clicks, and Escape closes the panel
static int hotkey_code_ok(u16 code) { return !code || (code >= 4 && code <= 231 && code != 41) || code == D1_BIND_MB4 || code == D1_BIND_MB5; }
// The panel always has a key, or nobody could get back into it: F10 again, taken from any other shortcut.
static void keep_panel_key(void) {
    for (int a = D1_KEY_TELEPORT; a < D1_NACT; a++)
        for (int k = 0; k < 2; k++)
            if (!hotkey_code_ok(g_set.keys[a][k])) g_set.keys[a][k] = 0;
    if (g_set.keys[D1_KEY_PANEL][0] || g_set.keys[D1_KEY_PANEL][1]) return;
    for (int a = D1_KEY_TELEPORT; a < D1_NACT; a++)
        for (int k = 0; k < 2; k++)
            if (g_set.keys[a][k] == d1_actions[D1_KEY_PANEL].def[0]) g_set.keys[a][k] = 0;
    g_set.keys[D1_KEY_PANEL][0] = d1_actions[D1_KEY_PANEL].def[0];
}
int d1_hotkey(u16 code, int teleport_on) {
    static const u8 order[] = {D1_KEY_PANEL, D1_KEY_TELEPORT, D1_KEY_FULLSCREEN, D1_KEY_SCREENSHOT, D1_KEY_MARK};  // the panel first
    for (unsigned i = 0; code && i < sizeof order; i++) {
        if (order[i] == D1_KEY_TELEPORT && !teleport_on) continue;
        if (g_set.keys[order[i]][0] == code || g_set.keys[order[i]][1] == code) return order[i];
    }
    return -1;
}
static int holdable_key(u16 c) { return c && c != D1_BIND_MWU && c != D1_BIND_MWD; }  // the wheel only taps
void d1_keys_follow(void) {
    for (int a = 0; a < D1_NACT; a++) {
        if (!(g_set.follow >> a & 1)) continue;
        const D1Action* ac = &d1_actions[a];
        for (int k = 0; k < 2; k++) {
            int src = ac->from[k], same = ac->from[0] == ac->from[1];
            u16 code = !src ? ac->def[k] : same ? g_set.keys[src][k] : g_set.keys[src][0] ? g_set.keys[src][0] : g_set.keys[src][1];
            // a key the player moves with is not taken by vehicle/sword followers
            if (d1_key_moves(code)) code = 0;
            // nor is a default of its own (the horn's F) that anything else live in the same context has
            for (int i = 0; !src && code && i < D1_NACT; i++)
                if (i != a && (d1_actions[i].ctx & ac->ctx) && (g_set.keys[i][0] == code || g_set.keys[i][1] == code)) code = 0;
            g_set.keys[a][k] = code;
        }
        if (a == D1_KEY_VEH_EXIT) {
            // Never leave a vehicle with no way off: if Exit has no key that can be held (Jump cleared or on the wheel
            // only), Jump's second key, then Interact's, then Reload's, takes over.
            u16* e = g_set.keys[a];
            if (!holdable_key(e[0]) && !holdable_key(e[1])) {
                const u16 alt[] = {g_set.keys[D1_KEY_JUMP][1], g_set.keys[D1_KEY_INTERACT][0], g_set.keys[D1_KEY_INTERACT][1],
                                   g_set.keys[D1_KEY_RELOAD][0], g_set.keys[D1_KEY_RELOAD][1]};
                for (unsigned i = 0; i < sizeof alt / sizeof *alt; i++)
                    if (holdable_key(alt[i]) && !d1_key_moves(alt[i])) { e[1] = alt[i]; break; }
            }
        }
    }
}
void d1_keys_bind(int a, int slot, u16 code) {
    if ((d1_actions[a].ctx & D1_CTX_HOT) && code && !hotkey_code_ok(code)) return;
    // another shortcut can't have F10 while it is the panel's only key
    const u16 f10 = d1_actions[D1_KEY_PANEL].def[0], *panel = g_set.keys[D1_KEY_PANEL];
    if (code == f10 && a != D1_KEY_PANEL && (d1_actions[a].ctx & D1_CTX_HOT) && (!panel[0] || panel[0] == f10) && (!panel[1] || panel[1] == f10)) return;
    g_set.follow &= ~(1ull << a);
    if (!code) g_set.keys[a][slot] = 0;
    // A bind moves here from the actions live at the same time: first from the player's own, then, once the
    // followers have dropped what their on-foot action lost, from any follower that still has it.
    for (int pass = 0; code && pass < 2; pass++) {
        for (int i = 0; i < D1_NACT; i++) {
            if (!(d1_actions[i].ctx & d1_actions[a].ctx) || (int)(g_set.follow >> i & 1) != pass) continue;
            // Binding Vehicle dodge left/right to the corresponding Move left/right key must never
            // steal steering (double-tap Move left/right always dodges without unbinding movement).
            if ((a == D1_KEY_VEH_DODGE_L && i == D1_KEY_LEFT) ||
                (a == D1_KEY_VEH_DODGE_R && i == D1_KEY_RIGHT)) continue;
            for (int k = 0; k < 2; k++)
                // (a follower of the action just bound has the key because of it, and keeps it)
                if (g_set.keys[i][k] == code && !(pass && a && d1_actions[i].from[k] == a)) {
                    g_set.keys[i][k] = 0;
                    g_set.follow &= ~(1ull << i);
                }
        }
        g_set.keys[a][slot] = code;
        d1_keys_follow();
    }
    d1_keys_follow();
    keep_panel_key();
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
    for (int i = 0; i < D1_KEY_VEH_FIRE; i++) if (g_set.keys[i][0] == sc || g_set.keys[i][1] == sc) return 0;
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

// Declarative key token aliases (lowercase, whitespace normalized to '_').
static const struct { const char* tok; u16 code; } k_cvar_key_aliases[] = {
    {"return", 40}, {"esc", 41},
    {"control", 224}, {"ctrl", 224}, {"lcontrol", 224}, {"left_ctrl", 224}, {"lctrl", 224},
    {"rcontrol", 228}, {"right_ctrl", 228}, {"rctrl", 228},
    {"shift", 225}, {"lshift", 225}, {"rshift", 229},
    {"alt", 226}, {"lalt", 226}, {"ralt", 230},
    {"tilde", 53}, {"backquote", 53},
    {"up_arrow", 82}, {"down_arrow", 81}, {"left_arrow", 80}, {"right_arrow", 79},
    {"lmb", D1_BIND_LMB}, {"mouse1", D1_BIND_LMB},
    {"rmb", D1_BIND_RMB}, {"mouse2", D1_BIND_RMB},
    {"mmb", D1_BIND_MMB}, {"mouse3", D1_BIND_MMB},
    {"mouse4", D1_BIND_MB4}, {"extra_mouse_button_1", D1_BIND_MB4},
    {"mouse5", D1_BIND_MB5}, {"extra_mouse_button_2", D1_BIND_MB5},
};

u16 d1_cvar_parse_key(const char* tok) {
    if (!tok) return 0;
    while (*tok && isspace((unsigned char)*tok)) tok++;
    char s[48];
    size_t n = 0;
    int prev_space = 0;
    for (const char* p = tok; *p && n + 1 < sizeof s; p++) {
        unsigned char ch = (unsigned char)*p;
        if (isspace(ch)) {
            prev_space = 1;
            continue;
        }
        if (prev_space && n > 0) {
            s[n++] = '_';
            if (n + 1 >= sizeof s) break;
        }
        prev_space = 0;
        s[n++] = (char)tolower(ch);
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
    for (unsigned i = 0; i < sizeof k_cvar_key_aliases / sizeof *k_cvar_key_aliases; i++)
        if (!strcmp(s, k_cvar_key_aliases[i].tok)) return k_cvar_key_aliases[i].code;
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

static int is_key_bindings_ns(const char* ns) {
    return !strcmp(ns, "key_bindings") || !strcmp(ns, "key bindings");
}

// Declarative mapping from alternate/legacy cvar names to canonical D1 actions.
static const struct { const char* name; int act; } k_cvar_aliases[] = {
    {"toggle_crouch", D1_KEY_CROUCH},
    {"hold_sprint", D1_KEY_SPRINT},
    {"hold_zoom", D1_KEY_AIM},
    {"toggle_zoom", D1_KEY_AIM},
    {"charged_melee", D1_KEY_MELEE},
    {"uncharged_melee", D1_KEY_MELEE},
    {"melee_charged", D1_KEY_MELEE},
    {"melee_uncharged", D1_KEY_MELEE},
    {"special_weapon", D1_KEY_SWITCH},
    {"switch_weapons", D1_KEY_SWITCH},
    {"ui_open_start_menu_settings_top", D1_KEY_MENU},
    {"ui_gamepad_button_back", D1_KEY_GHOST},
    {"ui_abort_activity", D1_KEY_ORBIT},
    {"vehicle_fire_primary", D1_KEY_VEH_FIRE},
    {"vehicle_secondary_fire", D1_KEY_VEH_BOOST},
    {"vehicle_fire_secondary", D1_KEY_VEH_BOOST},
    {"vehicle_jump", D1_KEY_VEH_EXIT},
    {"vehicle_honk", D1_KEY_VEH_HORN},
    {"sparrow_horn", D1_KEY_VEH_HORN},
    {"sword_light_attack", D1_KEY_SWORD_LIGHT},
    {"sword_heavy_attack", D1_KEY_SWORD_HEAVY},
    {"sword_block", D1_KEY_SWORD_BLOCK},
    {"guard", D1_KEY_SWORD_BLOCK},
};

static int cvar_alias_action(const char* name) {
    for (unsigned i = 0; i < sizeof k_cvar_aliases / sizeof *k_cvar_aliases; i++)
        if (!strcmp(name, k_cvar_aliases[i].name)) return k_cvar_aliases[i].act;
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
static u64 g_saved_follow;

static void note_saved_keys(void) {
    memcpy(g_saved_keys, g_set.keys, sizeof g_saved_keys);
    g_saved_follow = g_set.follow;
    g_saved_keys_valid = 1;
}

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

static int cvars_parse_into(const char* path, u16 keys[D1_NACT][2], u64* follow) {
    if (!path || !*path) return 0;
    FILE* f = fopen(path, "r");
    if (!f) return 0;
    // A canonical line, even an unbound one, beats an alias whatever the line order (so a key the player
    // removed stays removed); of several aliases the last bound one wins.
    char line[512];
    int saw_open = 0, saw_close = 0, in_keys = 0, loaded = 0;
    u8 seen_canonical[D1_NACT] = {0};
    while (fgets(line, sizeof line, f)) {
        if (strstr(line, "<cvars")) saw_open = 1;
        if (strstr(line, "</cvars>")) saw_close = 1;
        if (strstr(line, "<namespace")) {
            char ns[64] = "";
            if (xml_extract_attr(line, "name", ns, sizeof ns))
                in_keys = is_key_bindings_ns(ns);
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
        if (canon < 0 && (!(k0 || k1) || seen_canonical[act])) continue;
        keys[act][0] = k0;
        keys[act][1] = k1;
        if (canon >= 0) seen_canonical[act] = 1;
        *follow &= ~(1ull << act);
        loaded++;
    }
    fclose(f);
    return (saw_open && saw_close) ? loaded : 0;
}

int d1_cvars_load(const char* path) {
    u16 tmp[D1_NACT][2];
    memcpy(tmp, g_set.keys, sizeof tmp);
    u64 follow = g_set.follow;
    int loaded = cvars_parse_into(path, tmp, &follow);
    if (loaded > 0) {
        memcpy(g_set.keys, tmp, sizeof tmp);
        g_set.follow = follow;
        d1_keys_follow();
        note_saved_keys();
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
    u64 follow = g_set.follow;
    int loaded = cvars_parse_into(cp, tmp, &follow);
    if (loaded <= 0) return 0; // mid-write or invalid file: keep existing live binds intact
    g_cvars_mtime = st.st_mtime;
    g_cvars_mtim_nsec = nsec;
    g_cvars_size = st.st_size;
    g_cvars_stamp_valid = 1;
    g_cvars_damaged = 0;
    u16 before[D1_NACT][2];
    memcpy(before, g_set.keys, sizeof before);
    memcpy(g_set.keys, tmp, sizeof tmp);
    g_set.follow = follow;
    d1_keys_follow();
    if (memcmp(before, g_set.keys, sizeof before) != 0) {
        note_saved_keys();
        d1_settings_bump_keys_gen();
        d1_log("[settings] reloaded %s (%d key bindings)", cp, loaded);
        return 1;
    }
    return 0;
}

static void write_cvar_line(FILE* f, const char* indent, int act) {
    if (!d1_actions[act].cvar || (g_set.follow >> act & 1)) return;  // a shortcut; or not the player's: no line, so it goes on following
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
                if (xml_extract_attr(line, "name", ns, sizeof ns) && is_key_bindings_ns(ns))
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
                    in_keys = is_key_bindings_ns(ns);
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
                    int act = cvar_canonical_action(name), alias = act < 0 ? cvar_alias_action(name) : -1;
                    if (alias >= 0 && (g_set.follow >> alias & 1)) continue;  // it would bind the action again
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
    note_saved_keys();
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

// The settings both the launcher's environment and F10 set (d1_env_value). settings.ini has the value in force,
// "env.<name>": the launcher's at the last start ("-": none), and "was.<name>": the value before the launcher's.
enum { E_FPS, E_FPS_GUARD, E_INTERP, E_PACE, E_MOUSE_REFRESH, E_FSR, E_UPSCALE, E_FSR_SHARP, E_LOOK, E_ADS, E_INVERT, E_MOUSE, E_STATS, E_PROMPTS, E_FULLSCREEN, E_N };
static const struct { const char *name, *env, *env2; size_t at; int real; } k_env[E_N] = {
#define F(f) offsetof(D1Settings, f)
    [E_FPS] = {"fps", "D1_FPS", NULL, F(fps), 0},
    [E_FPS_GUARD] = {"fps_rule", "D1_FPS_GUARD", NULL, F(fps_guard), 0},
    // Its own name: the launcher sets D1_INTERP=1 for the emulator, and the port gets the same environment.
    [E_INTERP] = {"interp", "D1_NATIVE_INTERP", NULL, F(interp), 0},
    [E_PACE] = {"pace", "D1_PRESENT_PACE", NULL, F(pace), 0},
    [E_MOUSE_REFRESH] = {"mouse_refresh", "D1_MOUSE_REFRESH", NULL, F(mouse_refresh), 0},
    [E_FSR] = {"fsr", "D1_FSR", NULL, F(fsr), 0},
    [E_UPSCALE] = {"upscale", "D1_UPSCALE", NULL, F(upscale), 0},
    [E_FSR_SHARP] = {"fsr_sharpness", "D1_FSR_SHARPNESS", NULL, F(fsr_sharp), 1},
    [E_LOOK] = {"look_sensitivity", "D1_MOUSE_LOOK_SENS", "D1_MOUSE_SENS", F(look_sens), 1},
    [E_ADS] = {"ads_multiplier", "D1_MOUSE_ADS_SENS", NULL, F(ads_mult), 1},
    [E_INVERT] = {"invert_y", "D1_MOUSE_INVERT_Y", NULL, F(invert_y), 0},
    [E_MOUSE] = {"mouse", "D1_MOUSE", NULL, F(mouse), 0},
    [E_STATS] = {"stats", "D1_OVERLAY", NULL, F(stats), 0},   // the launcher's "Show the frame rate"
    [E_PROMPTS] = {"prompts", "D1_KBM_PROMPTS", NULL, F(prompts), 0},  // "Keyboard keys in the game's prompts"
    [E_FULLSCREEN] = {"fullscreen", "D1N_FULLSCREEN", "D1_FULLSCREEN", F(fullscreen), 0},
#undef F
};
static struct { char noted[32]; int saved; float was; } g_env[E_N];  // saved: settings.ini has the value
static float get_setting(const D1Settings* s, int i) {
    const char* p = (const char*)s + k_env[i].at;
    return k_env[i].real ? *(const float*)p : (float)*(const int*)p;
}
static void put_setting(D1Settings* s, int i, float v) {
    char* p = (char*)s + k_env[i].at;
    if (k_env[i].real) *(float*)p = v; else *(int*)p = (int)v;
}
// What a new installation gets; where it doesn't run, the next best does (d1_upscale_kind)
#ifdef __APPLE__
enum { UP_BEST = D1_UP_METALFX };
#else
enum { UP_BEST = D1_UP_FSR4 };
#endif
static const char* const k_up[D1_UP_KINDS] = {"off", "fsr1", "fsr3", "fsr4", "metalfx", "xess"};
const char* d1_up_name(int kind) { return kind >= 0 && kind < D1_UP_KINDS ? k_up[kind] : "?"; }
int d1_up_kind(const char* name) {
    for (int i = 0; name && i < D1_UP_KINDS; i++) if (!strcasecmp(name, k_up[i])) return i;
    return -1;
}
static float from_env(int i, const char* e, float was) {
    int on = *e != '0';
    switch (i) {
    case E_FPS: return (float)atoi(e);
    case E_FPS_GUARD: return *e == '2' ? 2 : (float)on;
    case E_PACE: return *e >= '1' && *e <= '3' && !e[1] ? (float)(*e - '0') : 0;
    case E_MOUSE_REFRESH: return !strcmp(e, "1");
    case E_UPSCALE: { int k = d1_up_kind(e); return k >= 0 ? (float)k : was; }
    case E_FSR_SHARP: case E_LOOK: case E_ADS: return (float)atof(e);
    case E_STATS: return !on ? 0 : was ? was : 2;
    // off is the controller's buttons; on is the choice made in F10 (or, when that was the controller, the last used)
    case E_PROMPTS: return !on ? 2 : was == 2 ? 0 : was;
    // anything but these means fullscreen (the Project Tiger launcher sets "borderless")
    case E_FULLSCREEN: return on && strcasecmp(e, "false") && strcasecmp(e, "no") && strcasecmp(e, "off") && strcasecmp(e, "windowed");
    default: return (float)on;
    }
}
void d1_settings_prompts_chosen(void) { g_env[E_PROMPTS].was = (float)g_set.prompts; }  // picked in F10: it comes back too
static void write_ini(void);
void d1_settings_load(void) {
    g_cvars_damaged = 0;
    g_cvars_stamp_valid = 0;
    g_keys_newer = 0;
    g_set.fps = 60;
    g_set.fps_guard = 2;
    g_set.pace = g_set.mouse_refresh = 0;
#ifdef __APPLE__
    g_set.vsync = 1;  // Metal offers no mailbox: without it pictures are lost and others shown twice
#else
    g_set.vsync = 0;
#endif
    g_set.fullscreen = -1;
    g_set.teleport_distance = 8;
    g_set.resolution = 1080;
    g_set.display = 0;
    g_set.fsr = 1;
    g_set.upscale = UP_BEST;
    g_set.fsr_sharp = 0.25f;
    g_set.fov = 0;
    g_set.volume = 100;
    g_set.shot_copy = 1;
    g_set.privacy = 1;
    g_set.stats = 0;
    g_set.prompts = 0;
    g_set.bots = 0;
    d1_settings_default_mouse();
    d1_settings_default_keys();
    memset(g_env, 0, sizeof g_env);
    char p[SETTINGS_PATH_CAP], cp[SETTINGS_PATH_CAP];
    const char* dir = g_userdir ? g_userdir : ".";
    int n = snprintf(p, sizeof p, "%s/settings.ini", dir);
    int cn = snprintf(cp, sizeof cp, "%s/cvars.xml", dir);
    FILE* f = n >= 0 && (size_t)n < sizeof p ? fopen(p, "r") : NULL;
    int had_file = f != NULL, have_fps = 0, had_legacy_keys = 0, ini_keys_newer = 0;
    if (f) {
        char line[256];
        while (fgets(line, sizeof line, f)) {
            char k[64];
            char v[160];
            if (sscanf(line, " %63[^= ] = %159[^\n]", k, v) != 2) continue;
            for (int i = 0; i < E_N; i++) {
                if (!strcmp(k, k_env[i].name)) g_env[i].saved = 1;
                else if (!strncmp(k, "env.", 4) && !strcmp(k + 4, k_env[i].name)) snprintf(g_env[i].noted, sizeof g_env[i].noted, "%.31s", v);
                else if (!strncmp(k, "was.", 4) && !strcmp(k + 4, k_env[i].name)) g_env[i].was = (float)atof(v);
            }
            if (!strcmp(k, "fps")) { g_set.fps = atoi(v); have_fps = 1; }
            else if (!strcmp(k, "bots")) g_set.bots = atoi(v);
            else if (!strcmp(k, "fps_rule")) g_set.fps_guard = atoi(v);
            else if (!strcmp(k, "fps_guard")) { if (atoi(v) != 1) g_set.fps_guard = atoi(v); }  // up to 0.1.44, where 1 was the default
            else if (!strcmp(k, "interp")) g_set.interp = atoi(v) != 0;
            else if (!strcmp(k, "vsync")) g_set.vsync = atoi(v) != 0;
            else if (!strcmp(k, "pace") && v[0] >= '0' && v[0] <= '3' && v[1] <= ' ') g_set.pace = v[0] - '0';
            else if (!strcmp(k, "mouse_refresh")) g_set.mouse_refresh = atoi(v) != 0;
            else if (!strcmp(k, "fullscreen") && (v[0] == '0' || v[0] == '1')) g_set.fullscreen = v[0] - '0';
            else if (!strcmp(k, "teleport_distance")) g_set.teleport_distance = (float)atof(v);
            else if (!strcmp(k, "resolution")) g_set.resolution = atoi(v);
            else if (!strcmp(k, "display")) g_set.display = atoi(v);
            else if (!strcmp(k, "fsr")) g_set.fsr = atoi(v);
            else if (!strcmp(k, "upscale")) { int u = d1_up_kind(v); if (u >= 0) g_set.upscale = u; }
            else if (!strcmp(k, "full_aa")) g_set.full_aa = atoi(v) == 1;
            else if (!strcmp(k, "ultrawide")) g_set.wide = atoi(v) == 1;
            else if (!strcmp(k, "fsr_sharpness")) g_set.fsr_sharp = (float)atof(v);
            else if (!strcmp(k, "fov")) g_set.fov = (float)atof(v);
            else if (!strcmp(k, "mouse")) g_set.mouse = atoi(v);
            else if (!strcmp(k, "look_sensitivity")) g_set.look_sens = (float)atof(v);
            else if (!strcmp(k, "ads_multiplier")) g_set.ads_mult = (float)atof(v);
            else if (!strcmp(k, "cursor_speed")) g_set.cursor_sens = (float)atof(v);
            else if (!strcmp(k, "invert_y")) g_set.invert_y = atoi(v);
            else if (!strcmp(k, "volume")) g_set.volume = atoi(v);
            else if (!strcmp(k, "stats")) g_set.stats = atoi(v);
            else if (!strcmp(k, "shot_copy")) g_set.shot_copy = atoi(v) != 0;
            else if (!strcmp(k, "fireteam_privacy")) { int c = atoi(v); if (c >= 0 && c <= 4 && c != 3) g_set.privacy = c; }
            else if (!strcmp(k, "prompts")) g_set.prompts = atoi(v);
            else if (!strcmp(k, "keys_newer")) ini_keys_newer = atoi(v) != 0;
            else if (!strncmp(k, "key.", 4)) {
                int a = atoi(k + 4);
                unsigned k0 = 0, k1 = 0;
                if (a >= 0 && a < D1_NACT && sscanf(v, "%u %u", &k0, &k1) >= 1) {
                    g_set.keys[a][0] = (u16)k0;
                    g_set.keys[a][1] = (u16)k1;
                    g_set.follow &= ~(1ull << a);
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
    d1_keys_follow();
    keep_panel_key();
    if (!g_keys_newer) note_saved_keys();
    if (!have_fps) g_set.fps = -1;  // -1: default to patch rate; 0: uncapped
    // the environment's (the launcher's) values win when new
    if (g_set.stats < 0 || g_set.stats > 2) g_set.stats = 0;
    int note = 0;
    for (int i = 0; i < E_N; i++) {
        const char* e = envs(k_env[i].env, k_env[i].env2);
        const char* now = e ? e : "-";
        char* noted = g_env[i].noted;
        float cur = get_setting(&g_set, i);
        if (!noted[0] || !strcmp(noted, "-")) g_env[i].was = cur;
        // earlier builds saved F10's own counter and prompts with the launcher's on top: a saved one says nothing there
        int saved = g_env[i].saved && i != E_STATS && i != E_PROMPTS;
        float was = g_env[i].was;
        put_setting(&g_set, i, d1_env_value(now, noted, saved, cur, was, e ? from_env(i, e, was) : 0, noted[0] ? from_env(i, noted, was) : 0));
        if (strncmp(now, noted, 31) && (had_file || e)) note = 1;
        snprintf(noted, sizeof g_env[i].noted, "%.31s", now);
    }
    if (!(g_set.teleport_distance >= 1 && g_set.teleport_distance <= 30)) g_set.teleport_distance = 8;
    if (g_set.resolution != 720 && g_set.resolution != 864 && g_set.resolution != 1440 && g_set.resolution != 2160) g_set.resolution = 1080;
    if (g_set.display != 1080 && g_set.display != 1440 && g_set.display != 2160) g_set.display = 0;
    // FSR 1 isn't a choice any more, only what is left where nothing newer runs. Up to 0.1.45 it was the default and stands in every saved file.
    if (g_set.upscale < 0 || g_set.upscale >= D1_UP_KINDS || g_set.upscale == D1_UP_FSR1) g_set.upscale = UP_BEST;
    if (g_set.volume < 0) g_set.volume = 0;
    if (g_set.volume > 100) g_set.volume = 100;
    if (g_set.prompts < 0 || g_set.prompts > 2) g_set.prompts = 0;
    if (!(g_set.look_sens > 0.01f && g_set.look_sens < 50)) g_set.look_sens = 1;
    if (!(g_set.ads_mult > 0.01f && g_set.ads_mult < 10)) g_set.ads_mult = 0.75f;
    if (!(g_set.cursor_sens > 0.01f && g_set.cursor_sens < 50)) g_set.cursor_sens = 1;
    if (g_set.fov && (g_set.fov < 50 || g_set.fov > 120)) g_set.fov = 0;
    // Kept now, not at F10's next save: a launcher value that goes back must count as new again. A file that can't be
    // written is logged and the start goes on.
    if (note) write_ini();
}

// D1_RESOLUTION wins (the launcher's render size): 720p, 864p, 1080p, 1440p, 4k, or a size such as 2560x1440. The two below the
// console's 1080p have a width the GPU's tiles divide (128 pixels), as the others do; the game or an upscaler brings them to the display's size (d1scene.c, d1upscale.c).
int d1_settings_resolution(int* fixed) {
    static const struct { const char* name; int height; } sizes[] = {
        {"720p", 720}, {"1280x720", 720}, {"864p", 864}, {"1536x864", 864}, {"1080p", 1080}, {"1920x1080", 1080}, {"1440p", 1440}, {"2560x1440", 1440}, {"4k", 2160}, {"2160p", 2160}, {"3840x2160", 2160}};
    const char* e = envs("D1_RESOLUTION", NULL);
    *fixed = e != NULL;
    if (!e) return g_set.resolution;
    for (unsigned i = 0; i < sizeof sizes / sizeof *sizes; i++) if (!strcasecmp(e, sizes[i].name)) return sizes[i].height;
    static int said;  // F10 asks every frame
    if (!said++) d1_log("[res] D1_RESOLUTION=%s: use 720p, 864p, 1080p, 1440p or 4k", e);
    return 1080;
}
// 21:9 (experimental; F10, or D1_ASPECT, which wins): the game draws 2560x1080. Other sizes of that shape need more memory for the game's surfaces than was measured, so
// D1_DISPLAY and F10's output size don't count with it, and a larger scene is drawn at 1080 lines.
int d1_settings_wide(int* fixed) {
    const char* e = envs("D1_ASPECT", NULL);
    if (fixed) *fixed = e != NULL;
    if (!e) return g_set.wide;
    if (!strcmp(e, "16:9")) return 0;
    if (!strcmp(e, "21:9")) return 1;
    static int said;
    if (!said++) d1_log("[res] D1_ASPECT=%s: use 16:9 or 21:9", e);
    return 0;
}
// D1_DISPLAY: 1080p, 1440p or 4k, for a scene smaller than the display. Without it, and without a choice in F10, the display is as large as the screen
// when FSR 3.1 or 4 can bring the scene up to that (d1_settings_screen), else as large as the scene, but not under 1080p.
static int g_screen;
void d1_settings_screen(int w, int h) {
    if (h > w * 9 / 16) h = w * 9 / 16;
    g_screen = !g_set.fsr || !d1_up_temporal(g_set.upscale) || g_set.fullscreen <= 0 ? 0 : h >= 2160 ? 2160 : h >= 1440 ? 1440 : 0;
}
int d1_settings_display(void) {
    if (d1_settings_wide(NULL)) return 1080;
    int fixed, scene = d1_settings_resolution(&fixed), h = g_set.display ? g_set.display : g_screen;
    const char* e = envs("D1_DISPLAY", NULL);
    if (e) h = !strcasecmp(e, "1440p") ? 1440 : !strcasecmp(e, "4k") || !strcasecmp(e, "2160p") ? 2160 : 1080;
    if (h < scene) h = scene;
    return h < 1080 ? 1080 : h;
}
int d1_settings_display_width(void) { return d1_settings_wide(NULL) ? 2560 : d1_settings_display() * 16 / 9; }

static void write_ini(void) {
    char p[SETTINGS_PATH_CAP], tmp[SETTINGS_PATH_CAP + 4];
    int n = snprintf(p, sizeof p, "%s/settings.ini", g_userdir ? g_userdir : ".");
    if (n < 0 || (size_t)n >= sizeof p) return;
    memcpy(tmp, p, (size_t)n);
    memcpy(tmp + n, ".tmp", sizeof ".tmp");
    FILE* f = fopen(tmp, "w");
    if (!f) { d1_log("[settings] could not open %s for writing", tmp); return; }
    fprintf(f, "# d1native settings (the F10 panel writes this file; KBM keybinds live in cvars.xml)\n");
    for (int i = 0; i < E_N; i++) {
        if (!g_env[i].noted[0]) continue;
        fprintf(f, "env.%s = %s\n", k_env[i].name, g_env[i].noted);
        if (strcmp(g_env[i].noted, "-")) fprintf(f, "was.%s = %.3f\n", k_env[i].name, g_env[i].was);
    }
    if (g_set.fps >= 0) fprintf(f, "fps = %d\n", g_set.fps);
    if (g_set.fullscreen >= 0) fprintf(f, "fullscreen = %d\n", g_set.fullscreen);
    if (g_set.interp) fprintf(f, "interp = 1\n");
    fprintf(f, "vsync = %d\n", g_set.vsync);
    fprintf(f, "pace = %d\nmouse_refresh = %d\n", g_set.pace, g_set.mouse_refresh);
    fprintf(f, "teleport_distance = %.3f\nresolution = %d\ndisplay = %d\n", g_set.teleport_distance, g_set.resolution, g_set.display);
    fprintf(f, "fps_rule = %d\nfsr = %d\nupscale = %s\nfsr_sharpness = %.2f\nfov = %.0f\n", g_set.fps_guard, g_set.fsr, d1_up_name(g_set.upscale), g_set.fsr_sharp, g_set.fov);
    fprintf(f, "mouse = %d\nlook_sensitivity = %.3f\nads_multiplier = %.3f\ncursor_speed = %.3f\ninvert_y = %d\n", g_set.mouse,
            g_set.look_sens, g_set.ads_mult, g_set.cursor_sens, g_set.invert_y);
    fprintf(f, "volume = %d\nstats = %d\nprompts = %d\n", g_set.volume, g_set.stats, g_set.prompts);
    fprintf(f, "bots = %d\nfull_aa = %d\nultrawide = %d\nshot_copy = %d\nfireteam_privacy = %d\n", g_set.bots, g_set.full_aa, g_set.wide, g_set.shot_copy, g_set.privacy);
    if (g_keys_newer) fprintf(f, "keys_newer = 1\n");
    // Keep writing key.N lines to settings.ini as a fallback/mirror (protects against read-only
    // or damaged cvars.xml and lets older builds read bindings back).
    for (int i = 0; i < D1_NACT; i++)
        if (!(g_set.follow >> i & 1)) fprintf(f, "key.%d = %u %u\n", i, (unsigned)g_set.keys[i][0], (unsigned)g_set.keys[i][1]);
    int failed = ferror(f);
    if (fclose(f) || failed || rename(tmp, p)) {
        d1_log("[settings] could not save %s", p);
        remove(tmp);
    }
}


void d1_settings_save(void) {
    char p[SETTINGS_PATH_CAP], cp[SETTINGS_PATH_CAP];
    const char* dir = g_userdir ? g_userdir : ".";
    int n = snprintf(p, sizeof p, "%s/settings.ini", dir);
    if (n < 0 || (size_t)n >= sizeof p) return;

    int keys_changed = !g_saved_keys_valid || g_saved_follow != g_set.follow ||
                       memcmp(g_saved_keys, g_set.keys, sizeof g_saved_keys) != 0;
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

    write_ini();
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
