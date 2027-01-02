// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: what the mod runtime (mods/runtime/d1mod.h) asks of the game: drawing goes to the
// overlay (ui.c), chat lines to the shadNet connection, joining to the fireteam invitations.
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef _WIN32
#include <unistd.h>
#endif
#ifdef _WIN32
#include <windows.h>
#endif

#include "d1.h"
#include "d1abilities.h"
#include "d1again.h"
#include "d1mod.h"
#include "d1mod_os.h"
#include "d1mods.h"
#include "d1rules.h"
#include "d1camera.h"
#include "d1damage.h"
#include "d1play.h"
#include "d1scene.h"
#include "d1sparrow.h"
#include "d1sprint.h"
#include "d1travel.h"
#include "settings.h"
#include "ui.h"
int d1_upscale_kind(void), d1_upscale_offered(int kind);  // d1upscale.h: windows.h has "near" and "far" for itself

static int g_on, g_capture, g_net_up, g_where;
static int g_loading = 1;  // the game starts up or loads: neither a menu nor the world is there
static bool g_held_back[512]; // consumed keys that are still down (input thread only)

static const char* const k_where[] = {"title", "select", "orbit", "loading", "world"};

int d1_mods_on(void) { return __atomic_load_n(&g_on, __ATOMIC_RELAXED); }
int d1_mods_captured(void) { return __atomic_load_n(&g_capture, __ATOMIC_RELAXED); }

// ---- the host ----
static void h_rect(void* u, float x, float y, float w, float h, u32 rgba, float radius) { d1_ui_mod_rect(x, y, w, h, rgba, radius); }
static void h_text(void* u, float x, float y, float size, u32 rgba, const char* s) { d1_ui_mod_text(x, y, size, rgba, s); }
static float h_width(void* u, float size, const char* s) { return d1_ui_mod_text_width(size, s); }
static void h_clip(void* u, float x, float y, float w, float h) { d1_ui_mod_clip(x, y, w, h); }
static void h_log(void* u, const char* mod, const char* line) { d1_log("[mods] %s: %s", mod, line); }
static int h_send(void* u, const char* json, size_t n) { return d1_shadnet_mod_send(json, n); }
// any thread: only a flag; the input thread acts on it (text input, held keys)
static void h_capture(void* u, int on) { __atomic_store_n(&g_capture, on, __ATOMIC_RELAXED); }
static int h_join(void* u, const char* session, const char* invitation) { return d1_invite_join(session, invitation); }
static void h_abilities(void* u, int rgb) { d1_abilities_colour(rgb); }
static void h_sprint(void* u, int cooldown) { d1_sprint_cooldown(cooldown); }
static void h_sparrow(void* u, int wait) { d1_sparrow_wait(wait); }
static void h_damage(void* u, int dealt, int taken) { d1_damage(dealt, taken); }
static int h_camera(void* u, int ask, float a, float b, float c) {
    if (ask == D1MOD_CAMERA_PANORAMA) return d1_camera_panorama();
    if (ask == D1MOD_CAMERA_BEHIND) d1_camera_behind(a != 0, b, c);
    else if (ask == D1MOD_CAMERA_FREE) d1_camera_free(a != 0);
    else d1_camera_fly(a, b, c);
    return 1;
}
static int h_travel(void* u, int ask, int activity) {
    switch (ask) {
    case D1MOD_TRAVEL_HERE: return d1_travel_here();
    case D1MOD_TRAVEL_MAY: return d1_travel_may(activity);
    case D1MOD_TRAVEL_GO: return d1_travel_go(activity);
    case D1MOD_TRAVEL_DIRECTOR: return d1_travel_director();
    case D1MOD_TRAVEL_STATE: return d1_travel_state();
    }
    return 0;
}
_Static_assert((int)D1MOD_TRAVEL_NOTHING == D1_TRAVEL_NOTHING && (int)D1MOD_TRAVEL_LOADING == D1_TRAVEL_LOADING && (int)D1MOD_TRAVEL_UP == D1_TRAVEL_DIRECTOR &&
               (int)D1MOD_TRAVEL_REFUSED == D1_TRAVEL_REFUSED && (int)D1MOD_TRAVEL_FAILED == D1_TRAVEL_FAILED && (int)D1MOD_TRAVEL_TO == D1_TRAVEL_TO, "the same answers");
static int h_picture(void* u, int ask, int value) {
    int fixed;
    switch (ask) {
    case D1MOD_PICTURE_SCENE: return d1_scene_height();
    case D1MOD_PICTURE_OUTPUT: return d1_scene_ready() ? d1_render_height() : 0;
    case D1MOD_PICTURE_UPSCALING: return d1_upscale_kind();
    case D1MOD_PICTURE_CAN: return d1_upscale_offered(value);
    case D1MOD_PICTURE_USE:
        if (!d1_upscale_offered(value)) return 0;
        g_set.upscale = value;
        g_set.fsr = value != D1_UP_OFF;
        d1_scene_again();
        d1_settings_save();
        return 1;
    case D1MOD_PICTURE_DRAW:
        d1_scene_want(value ? value : d1_settings_resolution(&fixed));
        return d1_scene_ready();
    }
    return 0;
}
_Static_assert((int)D1MOD_UP_OFF == D1_UP_OFF && (int)D1MOD_UP_FSR1 == D1_UP_FSR1 && (int)D1MOD_UP_FSR3 == D1_UP_FSR3 && (int)D1MOD_UP_FSR4 == D1_UP_FSR4 &&
               (int)D1MOD_UP_METALFX == D1_UP_METALFX && (int)D1MOD_UP_XESS == D1_UP_XESS && (int)D1MOD_UP_KINDS == D1_UP_KINDS, "the same names");
static int h_buttons(void* u, const char* controller) { return d1_prompts_pad(controller); }
static int h_play(void* u, int ask, float v[8]) { return d1_play(ask, v); }
static const D1ModHost k_host = {NULL, h_rect, h_text, h_width, h_clip, h_log, h_send, h_capture, h_join, h_abilities, h_sprint, h_travel, h_buttons, h_damage, h_camera, h_picture, h_sparrow, h_play};

static int is_folder(const char* path) {
    int kind = d1os_kind(path);
    return kind == D1OS_DIR || kind == D1OS_LINK;
}

// an environment value as UTF-8 (Windows holds it wide: paths carry the user's name)
static const char* env_utf8(const char* name, char out[1024]) {
#ifdef _WIN32
    wchar_t wide[64];
    int i = 0;
    for (; name[i] && i < 63; i++) wide[i] = (wchar_t)name[i];
    wide[i] = 0;
    const wchar_t* v = _wgetenv(wide);
    if (!v || !WideCharToMultiByte(CP_UTF8, 0, v, -1, out, 1024, NULL, NULL)) return NULL;
    return out;
#else
    const char* v = getenv(name);
    return v ? strncpy(out, v, 1023) : NULL;
#endif
}

// The game's own mods: the folder "mods" beside the program, as every release has it. A program
// built in a source checkout (its folder has the Makefile) takes ../mods.
int d1_mods_find(const char* program_dir, char* out, size_t cap) {
    char mark[1024];
    if ((size_t)snprintf(out, cap, "%s/mods", program_dir) < cap && is_folder(out)) return 1;
    if ((size_t)snprintf(mark, sizeof mark, "%s/Makefile", program_dir) >= sizeof mark || d1os_kind(mark) != D1OS_FILE) return 0;
    return (size_t)snprintf(out, cap, "%s/../mods", program_dir) < cap && is_folder(out);
}

static int program_dir(char out[1024]) {
#ifdef _WIN32
    wchar_t w[1024];
    DWORD n = GetModuleFileNameW(NULL, w, 1024);
    if (!n || n >= 1024 || !WideCharToMultiByte(CP_UTF8, 0, w, -1, out, 1024, NULL, NULL)) return 0;
    for (char* p = out; *p; p++)
        if (*p == '\\') *p = '/';
#else
    ssize_t n = readlink("/proc/self/exe", out, 1023);
    if (n <= 0 || n >= 1023) return 0;
    out[n] = 0;
#endif
    char* cut = strrchr(out, '/');
    if (cut) *cut = 0;
    return cut != NULL;
}

// mods.json in the game's own settings folder, beside settings.ini
static int state_path(char out[1024]) {
    const char* dir = g_userdir ? g_userdir : ".";
#ifdef _WIN32
    // the folder's name comes from the environment in the system's code page
    wchar_t w[1024];
    char utf8[1024];
    if (!MultiByteToWideChar(CP_ACP, 0, dir, -1, w, 1024) || !WideCharToMultiByte(CP_UTF8, 0, w, -1, utf8, 1024, NULL, NULL)) return 0;
    dir = utf8;
#endif
    return snprintf(out, 1024, "%s/mods.json", dir) < 1024;
}

void d1_mods_start(void) {
    static char mods[1024], state[1024], server[1024], launcher[1024];
    const char *folder = NULL, *file = NULL;
    char here[1024];
#ifdef D1MOD_DEV
    // the runtime's own tests; no release sets it, so no environment variable names a mods folder
    folder = env_utf8("D1_MODS_DIR", mods);
    file = env_utf8("D1_MODS_STATE", state);
#endif
    if (!folder && program_dir(here) && d1_mods_find(here, mods, sizeof mods)) folder = mods;
    if (!file && state_path(state)) file = state;
    if (!folder || !file) return;
    int n = d1mod_start(&k_host, folder, NULL, file, d1_mods_server(env_utf8("D1_MODS_SERVER", server), env_utf8("D1_LAUNCHER_SERVERS", launcher)));
    if (n < 0) {
        d1_log("[mods] could not start");
        return;
    }
    __atomic_store_n(&g_on, 1, __ATOMIC_RELEASE);
    d1mod_net_state(__atomic_load_n(&g_net_up, __ATOMIC_RELAXED));
    d1_log("[mods] %d running, %d found", n, d1mod_list(NULL, 0));
}

void d1_mods_stop(void) {
    if (!__atomic_exchange_n(&g_on, 0, __ATOMIC_ACQ_REL)) return;
    d1mod_stop();
}

int d1_mods_key(u16 scancode, int down, int repeat, u16 sdl_mod) {
    if (!d1_mods_on() || scancode >= 512) return 0;
    int captured = d1_mods_captured();
    // a dialog or a "press to continue" screen keeps its keys (Enter confirms there)
    if (down && !captured) {
        D1MouseUiMode m = d1_mouse_ui_mode();
        if (repeat || m == D1_UI_MODE_MODAL || m == D1_UI_MODE_PROMPT) return 0;
    }
    int held = (sdl_mod & 0x0003 ? D1MOD_SHIFT : 0) | (sdl_mod & 0x00C0 ? D1MOD_CTRL : 0) | (sdl_mod & 0x0300 ? D1MOD_ALT : 0);
    int used = d1mod_key(scancode, down, held);
    if (!down) g_held_back[scancode] = false;
    else if (used && !repeat) g_held_back[scancode] = true;
    return used;
}

void d1_mods_focus(int focused) {
    if (!d1_mods_on()) return;
    d1mod_focus(focused);
    if (!focused) memset(g_held_back, 0, sizeof g_held_back);
}

void d1_mods_mask(bool* keys, int n) {
    for (int i = 0; i < n && i < 512; i++)
        if (g_held_back[i]) {
            if (keys[i]) keys[i] = false;
            else g_held_back[i] = false; // its release never reached us (the window lost focus)
        }
}

void d1_mods_text(const char* utf8) {
    if (d1_mods_on() && utf8) d1mod_text(utf8);
}

int d1_mods_wheel(float dy) { return d1_mods_on() && d1mod_wheel(dy); }

void d1_mods_frame(int win_w, int win_h) {
    if (!d1_mods_on()) return;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    float scale = win_h / 1080.0f;
    D1ModGame game = {k_where[__atomic_load_n(&g_where, __ATOMIC_RELAXED)], "", d1_user_name(), d1_mouse_menu(), d1_abilities_element()};
    d1mod_frame((float)win_w, (float)win_h, scale < 0.7f ? 0.7f : scale, (double)t.tv_sec + t.tv_nsec * 1e-9, &game);
}

void d1_mods_net(const u8* json, size_t n) {
    if (d1_mods_on()) d1mod_net((const char*)json, n);
}

void d1_mods_net_state(int up) {
    __atomic_store_n(&g_net_up, up, __ATOMIC_RELAXED);
    if (d1_mods_on()) d1mod_net_state(up);
}

void d1_mods_unavailable(void) {
    static const char json[] = "{\"op\":\"unavailable\"}";
    d1_mods_net((const u8*)json, sizeof json - 1);
}

int d1_mods_loading(void) { return __atomic_load_n(&g_loading, __ATOMIC_RELAXED); }

// "world_controller:state_manager: Entering state 'activity:in_world' ..."
void d1_mods_game_log(const void* text, size_t n) {
    static const char k_mark[] = "state_manager: Entering state '";
    const size_t m = sizeof k_mark - 1;
    const char* s = text;
    if (d1_again_on()) d1_again_log(s, n);
    for (const char* p = s; n >= m && (p = memchr(p, 's', n - (size_t)(p - s))) && (size_t)(p - s) + m <= n; p++) {
        if (memcmp(p, k_mark, m)) continue;
        const char* name = p + m;
        const char* end = memchr(name, '\'', n - (size_t)(name - s));
        if (!end) return;
        char state[64];
        snprintf(state, sizeof state, "%.*s", (int)(end - name), name);
        __atomic_store_n(&g_loading, !strncmp(state, "bootflow:", 9) || strstr(state, "loading") || strstr(state, "transition"), __ATOMIC_RELAXED);
        if (!d1_mods_on()) continue;
        int where = !strcmp(state, "activity:in_world") ? 4
                  : !strcmp(state, "setup:orbit") ? 2
                  : !strcmp(state, "character:signin") ? 1
                  : !strncmp(state, "bootflow:", 9) && strcmp(state, "bootflow:prepare_for_orbit") ? 0
                  : 3;
        if (__atomic_exchange_n(&g_where, where, __ATOMIC_RELAXED) != where)
            d1_log("[mods] the game is at: %s (%s)", k_where[where], state);
        p = end;
    }
}
