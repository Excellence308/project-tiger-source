/* SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The mod runtime (mod API 1): one library for the native game and the emulator.
 *
 * Threads: every function may be called from any thread. Calls are run one at a time; a mod's
 * script and the D1ModHost callbacks run on the thread that made the call (frame, key, text,
 * wheel, list, set_on, stop). d1mod_net and d1mod_net_state only queue, and never wait for a script.
 * A callback must not call back into this library, except d1mod_net and d1mod_net_state.
 * Call d1mod_net_state after d1mod_start (and again after every start): before it, nothing is kept.
 *
 * All strings are UTF-8, paths included. Coordinates are pixels from the top left. Colours are
 * 0xRRGGBBAA. A text's x, y is the top left of its line and size is the line's font height. */
#ifndef D1MOD_H
#define D1MOD_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    void* user;
    void (*rect)(void*, float x, float y, float w, float h, uint32_t rgba, float radius);
    void (*text)(void*, float x, float y, float size, uint32_t rgba, const char* utf8);
    float (*text_width)(void*, float size, const char* utf8);
    void (*clip)(void*, float x, float y, float w, float h); /* w<=0: none */
    void (*log)(void*, const char* mod, const char* line);
    int (*send)(void*, const char* json, size_t n); /* to the server, 1 = accepted */
    /* a mod's text box has the keyboard: the game gets no keys, no movement stays held. Called with
     * the library locked, from any thread: only note it, and do window or input calls later */
    void (*capture)(void*, int on);
    /* as if the player had accepted that invitation */
    int (*join)(void*, const char* session, const char* invitation);
    /* the player's own ability boxes on the game's HUD: 0xRRGGBB, or -1 for the game's own colour,
     * which the runtime also asks for once the mod that set one is off */
    void (*ability_colour)(void*, int rgb);
    /* the cooldown of the player's own sprint: 0 = none, 1 = the game's own rule, which the runtime also
     * asks for once no running mod wants it away */
    void (*sprint_cooldown)(void*, int on);
    /* from a social space or a patrol straight to a destination (an activity's index): what is asked is one of D1MOD_TRAVEL_* */
    int (*travel)(void*, int ask, int activity);
    /* the controller whose buttons the game's prompts show in place of the DualShock 4's, by its name ("Xbox 360"),
     * or NULL for the game's own, which the runtime also asks for once the mod that chose one is off. 0: no such */
    int (*button_icons)(void*, const char* controller);
    /* what the player's hits on enemies do, and what enemies' hits do to the player, in percent of the game's own.
     * 100, 100 = the game's own, which the runtime also asks for once the mod that set them is off */
    void (*damage)(void*, int dealt, int taken);
    /* the player's view: what is asked is one of D1MOD_CAMERA_*. FREE: a (0 or 1), which the runtime also ends with the mod that
     * asked. FLY: metres ahead, to the right and up. PANORAMA: 1 when it was begun. BEHIND: a (0 or 1), b metres behind and
     * c metres above the player, which the runtime also ends with the mod that asked */
    int (*camera)(void*, int ask, float a, float b, float c);
    /* how the picture is made: what is asked is one of D1MOD_PICTURE_* */
    int (*picture)(void*, int ask, int value);
    /* how long the player holds the button that calls the Sparrow: 0 = not at all, 1 = the game's own second, which the runtime also
     * asks for once no running mod wants it away */
    void (*sparrow_wait)(void*, int on);
    /* the player's own Guardian, view, buttons and sound: what is asked is one of D1MOD_BODY and the lines below it. v holds what is
     * given, or takes what was asked. 1: done. What lasts (from GRAVITY on) the runtime takes back once the mod that asked is off */
    int (*play)(void*, int ask, float v[8]);
} D1ModHost;

/* BODY: where they are (x, y, z in metres, z is up), how fast (the same three, metres a second), which way they face (degrees, against the
 * clock). HELD: the buttons the player holds, one bit for each. CLOCK: hour, minute, second of the PC's clock. PUSH: that much speed more
 * (x, y, z). PLACE: there (x, y, z). AMMO: all three kinds full. TONE: hertz, milliseconds, percent.
 * GRAVITY, VOLUME: percent of the game's own. ZOOM: times as near. TILT: degrees, clockwise. HUD: 0 away, 1 there.
 * HOLD, BLOCK: bits, the buttons held for the player and those that do nothing */
enum { D1MOD_BODY, D1MOD_HELD, D1MOD_CLOCK, D1MOD_PUSH, D1MOD_PLACE, D1MOD_AMMO, D1MOD_TONE,
       D1MOD_GRAVITY, D1MOD_ZOOM, D1MOD_TILT, D1MOD_HUD, D1MOD_HOLD, D1MOD_BLOCK, D1MOD_VOLUME, D1MOD_PLAY_KINDS };
/* those bits: the first 17 are the game's own order of its buttons */
enum { D1MOD_AIM = 0, D1MOD_FIRE = 1, D1MOD_SPRINT = 8, D1MOD_JUMP = 10, D1MOD_CROUCH = 11, D1MOD_RELOAD = 12, D1MOD_SWITCH = 13,
       D1MOD_GRENADE = 14, D1MOD_MELEE = 15, D1MOD_FORWARD = 17, D1MOD_BACK, D1MOD_LEFT, D1MOD_RIGHT };

/* SCENE and OUTPUT: how many lines the scene is drawn with, and the picture made of it (0: this game can't tell them apart). UPSCALING: the
 * D1MOD_UP_* in use. CAN: 1 when this card has that one. USE: takes it, and it stays the game's own setting. DRAW: the scene with that many
 * lines, at once, or 0 for the size the game is set to, which the runtime also asks for once the mod that chose one is off. 1: done */
enum { D1MOD_PICTURE_SCENE, D1MOD_PICTURE_OUTPUT, D1MOD_PICTURE_UPSCALING, D1MOD_PICTURE_CAN, D1MOD_PICTURE_USE, D1MOD_PICTURE_DRAW };
enum { D1MOD_UP_OFF, D1MOD_UP_FSR1, D1MOD_UP_FSR3, D1MOD_UP_FSR4, D1MOD_UP_METALFX, D1MOD_UP_XESS, D1MOD_UP_KINDS };

/* HERE: 1 while a destination can be taken. MAY: 1 when the game would let the player in, 0 when not, -1 when that
 * isn't known yet. GO: 1 when it was passed on. DIRECTOR: the same, for the game's own Director (when it is up, to close it).
 * STATE: what came of the last of these two: one of the next line, or D1MOD_TRAVEL_TO + the activity they are on the way to */
enum { D1MOD_TRAVEL_HERE, D1MOD_TRAVEL_MAY, D1MOD_TRAVEL_GO, D1MOD_TRAVEL_DIRECTOR, D1MOD_TRAVEL_STATE };
enum { D1MOD_CAMERA_FREE, D1MOD_CAMERA_FLY, D1MOD_CAMERA_PANORAMA, D1MOD_CAMERA_BEHIND };
enum { D1MOD_TRAVEL_NOTHING, D1MOD_TRAVEL_LOADING, D1MOD_TRAVEL_UP, D1MOD_TRAVEL_REFUSED, D1MOD_TRAVEL_FAILED, D1MOD_TRAVEL_TO = 16 };

typedef struct {
    const char* where; /* "title|select|orbit|loading|world" ("loading" includes films) */
    const char* activity;
    const char* player;
    int in_menu;
    const char* element; /* the player's own subclass: "arc|solar|void"; empty when not known */
} D1ModGame;

/* bits of mods_held */
enum { D1MOD_SHIFT = 1, D1MOD_CTRL = 2, D1MOD_ALT = 4 };

typedef struct {
    char id[33];
    char name[64];
    char version[24];
    char author[64];
    char description[256];
    char group[32];    /* "Camera and picture": mods are shown by it */
    char problem[200]; /* empty, or one plain sentence: why it isn't running */
    int on;            /* switched on by the player */
    int running;       /* its code is loaded */
    int own;           /* from the player's own folder */
} D1ModInfo;

/* one setting of a mod, for the F10 page */
enum { D1MOD_BOOL, D1MOD_CHOICE, D1MOD_NUMBER, D1MOD_KEY, D1MOD_TEXT };
typedef struct {
    char key[33];
    int type;
    char label[64];
    char value[800];     /* "true"/"false", a number, a choice, a key's name ("page_up") or the text */
    float min, max, step; /* number */
    int options;          /* choice */
    char option[8][32];
} D1ModSetting;

/* mods: the release's folder; user_mods: the player's (ignored unless built with D1MOD_PLAYER_MODS,
 * which no release is); state_file: mods.json
 * (NULL or empty: no mods, nothing is loaded); server: "our" or "this-pc" (anything
 * else counts as "our"). The host struct is copied. Returns the number of mods running, or -1.
 * A change to state_file is picked up within a second (d1mod_frame). */
int d1mod_start(const D1ModHost* host, const char* mods, const char* user_mods, const char* state_file,
                const char* server);
/* runs timers, then every mod's draw */
void d1mod_frame(float w, float h, float ui_scale, double now, const D1ModGame* game);
/* A mod sees keys only while it holds the keyboard, and the keys its own key settings name. F10 is
 * never offered; Escape gives the keyboard back before the mod hears of it.
 * scancode: SDL scancode. 1 = consumed (don't give it to the game). The key-up of a key whose
 * key-down the game got is never consumed. */
int d1mod_key(int scancode, int down, int mods_held);
/* the window lost (0) or got (1) the keyboard: on 0 a mod's box is closed and held keys forgotten */
void d1mod_focus(int focused);
int d1mod_text(const char* utf8); /* 1 = consumed */
int d1mod_wheel(float dy);        /* dy > 0: wheel up. 1 = consumed */
/* from the server, any thread: queued (at most 64 wait, 16 KB each). A message with "mod":"<id>"
 * reaches that mod; one without reaches the release's own mods. Hand {"op":"unavailable"} here
 * when the server answers ModMessage with "unknown command". */
void d1mod_net(const char* json, size_t n);
void d1mod_net_state(int up);
/* for the F10 page: fills up to max entries, returns how many mods there are */
int d1mod_list(D1ModInfo* out, int max);
/* switches a mod on or off now and writes it to the state file; 0 when it could not be written
 * (it still applies until the game is closed) or there is no such mod */
int d1mod_set_on(const char* id, int on);
/* fills up to max of the mod's settings, returns how many it has */
int d1mod_settings(const char* id, D1ModSetting* out, int max);
/* json_value: true, 2.5, "Large". 1 when it fits what mod.json says: written to the state file and
 * given to the running mod at once; else 0 and nothing changes. 0 too when the file could not be
 * written: the value then applies until the game is closed. */
int d1mod_set_setting(const char* id, const char* key, const char* json_value);
void d1mod_stop(void);

#ifdef __cplusplus
}
#endif

#endif
