// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: settings the F10 panel changes, saved in <user dir>/settings.ini.
#pragma once
#include "d1.h"

// keyboard actions: each presses pad buttons and/or pushes a stick
enum { AX_NONE, AX_LX, AX_LY, AX_RX, AX_RY };
typedef struct {
    const char* name;
    u32 buttons;   // PS4 pad bits
    int axis, dir; // stick and direction (-1 / +1)
    u16 def[2];    // default SDL scancodes (0 = none)
} D1Action;
#define D1_NACT 26
extern const D1Action d1_actions[D1_NACT];
enum { SPARE_L2, SPARE_R2, SPARE_TRIANGLE };
u16 d1_spare_key(int button);  // a key for a pad button that may have none (L2 and R2: in menus only); 0 when it is taken

typedef struct {
    int fps, fps_guard;           // frame rate; guard: lower it when the engine can't keep up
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
    u16 keys[D1_NACT][2];         // SDL scancodes
} D1Settings;
extern D1Settings g_set;

void d1_settings_load(void);  // once at start (environment variables still win where set)
int d1_settings_resolution(int* fixed);  // the height to start with; *fixed: D1_RESOLUTION (the launcher) says so, not F10
void d1_settings_save(void);  // writes the file (cheap; called after each change)
void d1_settings_default_keys(void);
void d1_settings_default_mouse(void);
void d1_settings_prompts_chosen(void);  // g_set.prompts was picked in F10: saved, whatever the launcher made of it
const char* d1_key_name(u16 scancode);
