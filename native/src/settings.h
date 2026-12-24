// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: settings the F10 panel changes, saved in <user dir>/settings.ini.
#pragma once
#include "d1.h"

// keyboard & mouse actions: each maps to Destiny 1 gameplay/UI actions and Destiny 2 cvars.xml binds.
// Bind codes: 0 = unbound ("unused"), 1..511 = SDL scancodes, 0x1001..0x1007 = mouse buttons/wheel.
enum {
    D1_BIND_LMB = 0x1001,
    D1_BIND_RMB = 0x1002,
    D1_BIND_MMB = 0x1003,
    D1_BIND_MB4 = 0x1004,
    D1_BIND_MB5 = 0x1005,
    D1_BIND_MWU = 0x1006,
    D1_BIND_MWD = 0x1007,
};
static inline int d1_bind_is_mouse(u16 b) { return b >= D1_BIND_LMB && b <= D1_BIND_MWD; }

enum {
    D1_KEY_FWD      = 0,
    D1_KEY_BACK     = 1,
    D1_KEY_LEFT     = 2,
    D1_KEY_RIGHT    = 3,
    D1_KEY_JUMP     = 4,
    D1_KEY_SPRINT   = 5,
    D1_KEY_CROUCH   = 6,
    D1_KEY_RELOAD   = 7,
    D1_KEY_MELEE    = 8,
    D1_KEY_GRENADE  = 9,
    D1_KEY_SUPER    = 10,
    D1_KEY_SWITCH   = 11,
    D1_KEY_HEAVY    = 12,
    D1_KEY_FIRE     = 13,
    D1_KEY_AIM      = 14,
    D1_KEY_R3       = 15,
    D1_KEY_MENU     = 16,
    D1_KEY_GHOST    = 17,
    D1_KEY_EMOTE_UP = 18,
    D1_KEY_EMOTE_DN = 19,
    D1_KEY_EMOTE_LT = 20,
    D1_KEY_EMOTE_RT = 21,
    D1_KEY_LOOK_UP  = 22,
    D1_KEY_LOOK_DN  = 23,
    D1_KEY_LOOK_LT  = 24,
    D1_KEY_LOOK_RT  = 25,
    D1_KEY_INTERACT    = 26,
    D1_KEY_ORBIT       = 27,
    D1_KEY_VEH_FIRE    = 28,
    D1_KEY_VEH_BOOST   = 29,
    D1_KEY_VEH_BRAKE   = 30,
    D1_KEY_VEH_DODGE_L = 31,
    D1_KEY_VEH_DODGE_R = 32,
    D1_KEY_VEH_EXIT    = 33,
    D1_KEY_VEH_HORN    = 34,
    D1_KEY_SWORD_LIGHT = 35,
    D1_KEY_SWORD_HEAVY = 36,
    D1_KEY_SWORD_BLOCK = 37,
    D1_NACT            = 38,
};

enum { AX_NONE, AX_LX, AX_LY, AX_RX, AX_RY };
typedef struct {
    const char* name;
    const char* cvar;  // Destiny 2 cvars.xml <namespace name="key_bindings"> cvar name
    u32 buttons;       // PS4 pad bits
    int axis, dir;     // stick and direction (-1 / +1)
    u16 def[2];        // default bind codes (SDL scancodes or D1_BIND_*, 0 = unused)
} D1Action;
extern const D1Action d1_actions[D1_NACT];
enum { SPARE_L2, SPARE_R2, SPARE_TRIANGLE };
u16 d1_spare_key(int button);  // a key for a pad button that may have none (L2 and R2: in menus only); 0 when it is taken

typedef struct {
    int fps, fps_guard;           // frame rate (-1 not set, 0 "Max" with interpolation); guard: lower it when the engine can't keep up
    int interp;                   // interpolated rendering (d1interp.c), taken at start
    int fullscreen;               // -1 follows the launcher's window mode
    float teleport_distance;      // F10 > Tester, metres
    int resolution;               // height the game renders at: 1080, 1440 or 2160; taken at start (see d1_settings_resolution)
    int fsr;                      // FSR 1 when the window is larger than the picture
    float fsr_sharp;              // RCAS stops: 0 sharpest
    float fov;                    // degrees, 0 = the game's own
    int mouse;                    // mouse look, buttons and menu cursor
    float look_sens, ads_mult, cursor_sens;
    int invert_y;
    int volume;                   // 0..100
    int stats;                    // 0 off, 1 FPS, 2 full
    int prompts;                  // button prompts: 0 whichever was used last, 1 keyboard and mouse, 2 controller
    u16 keys[D1_NACT][2];         // bind codes (SDL scancodes or D1_BIND_*)
} D1Settings;
extern D1Settings g_set;

void d1_settings_load(void);  // once at start (environment variables still win where set)
int d1_settings_resolution(int* fixed);  // the height to start with; *fixed: D1_RESOLUTION (the launcher) says so, not F10
void d1_settings_save(void);  // writes settings.ini and Destiny 2 cvars.xml (called after each change)
int d1_cvars_load(const char* path);     // reads Destiny 2 cvars.xml key_bindings into g_set.keys
int d1_cvars_save(const char* path);     // writes g_set.keys in Destiny 2 cvars.xml format
int d1_cvars_poll_reload(void);          // hot-reloads <user dir>/cvars.xml if modified on disk
u64 d1_settings_keys_gen(void);          // monotonic generation counter bumped on any keybind change
void d1_settings_bump_keys_gen(void);
u16 d1_cvar_parse_key(const char* token);
const char* d1_cvar_key_token(u16 code);
void d1_settings_default_keys(void);
void d1_settings_default_mouse(void);
void d1_settings_prompts_chosen(void);  // g_set.prompts was picked in F10: saved, whatever the launcher made of it
const char* d1_key_name(u16 scancode);
