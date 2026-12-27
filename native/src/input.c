// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: window + input through SDL3, loaded at runtime (no build dependency).
// The window stays black until there is a renderer; it exists to receive keyboard/mouse input.
// A gamepad works without the window having focus.
#define _GNU_SOURCE
#include <math.h>
#include <dlfcn.h>
#include <math.h>
#include <stdlib.h>
#include <strings.h>
#include <pthread.h>
#include <stdbool.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>

#include "d1.h"
#include "d1mods.h"
#include "d1rules.h"
#include "pad_select.h"
#include "settings.h"
#include "ui.h"

// PS4 pad button bits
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

static pthread_mutex_t in_lock = PTHREAD_MUTEX_INITIALIZER;
static PadState cur = {0, 0x80, 0x80, 0x80, 0x80, 0, 0};
static D1KbmGameplayState cur_kbm = {0};

void d1_input_get(PadState* out) {
    pthread_mutex_lock(&in_lock);
    *out = cur;
    pthread_mutex_unlock(&in_lock);
}

void d1_kbm_get(D1KbmGameplayState* out) {
    pthread_mutex_lock(&in_lock);
    *out = cur_kbm;
    pthread_mutex_unlock(&in_lock);
}

// SDL3 entry points
static bool (*pSDL_Init)(u32);
static void* (*pSDL_CreateWindow)(const char*, int, int, u64);
static bool (*pSDL_PollEvent)(void*);
static bool (*pSDL_WaitEventTimeout)(void*, s32);
static const bool* (*pSDL_GetKeyboardState)(int*);
static u32* (*pSDL_GetGamepads)(int*);
static void* (*pSDL_OpenGamepad)(u32);
static bool (*pSDL_GetGamepadButton)(void*, int);
static s16 (*pSDL_GetGamepadAxis)(void*, int);
static bool (*pSDL_GamepadConnected)(void*);
static void (*pSDL_CloseGamepad)(void*);
static bool (*pSDL_RumbleGamepad)(void*, u16, u16, u32);
static void (*pSDL_free)(void*);
static const char* (*pSDL_GetError)(void);
static const char* (*pSDL_GetGamepadName)(void*);
static bool (*pSDL_SetWindowRelativeMouseMode)(void*, bool);
static void* (*pSDL_CreateRenderer)(void*, const char*);
static bool (*pSDL_SetRenderDrawColor)(void*, u8, u8, u8, u8);
static bool (*pSDL_RenderClear)(void*);
static bool (*pSDL_RenderPresent)(void*);
static bool (*pSDL_RenderDebugText)(void*, float, float, const char*);
static bool (*pSDL_SetRenderScale)(void*, float, float);
static void* renderer;
static const char* (*pSDL_GetCurrentVideoDriver)(void);
static bool (*pSDL_ShowWindow)(void*);
static bool (*pSDL_RaiseWindow)(void*);
static const char* (*pSDL_GetRendererName)(void*);
static bool (*pSDL_SetHint)(const char*, const char*);
static bool (*pSDL_RenderFillRect)(void*, const float*);

static void* sdl;
// Vulkan window support (SDL3)
static const char* const* (*pSDL_Vulkan_GetInstanceExtensions)(u32*);
static bool (*pSDL_Vulkan_CreateSurface)(void*, void*, const void*, void*);
static void* window;
static void* pad;
static bool (*pSDL_SetWindowFullscreen)(void*, bool);
static bool (*pSDL_GetWindowSizeInPixels)(void*, int*, int*);
static bool (*pSDL_GetWindowSize)(void*, int*, int*);
static void (*pSDL_WarpMouseInWindow)(void*, float, float);
static void* (*pSDL_CreateSurfaceFrom)(int, int, u32, void*, int);
static bool (*pSDL_AddSurfaceAlternateImage)(void*, void*);
static void (*pSDL_DestroySurface)(void*);
static void* (*pSDL_CreateColorCursor)(void*, int, int);
static bool (*pSDL_SetCursor)(void*);
static void* (*pSDL_GetDefaultCursor)(void);
static void* g_d2_cursor;
static bool (*pSDL_SavePNG)(void*, const char*);  // SDL 3.4+
static bool (*pSDL_SaveBMP)(void*, const char*);
static int local_url_port(const char* e);
static bool (*pSDL_OpenURL)(const char*);
static bool (*pSDL_StartTextInput)(void*);
static bool (*pSDL_StopTextInput)(void*);
static int fullscreen;
// The window's size in pixels (the swapchain follows it; Wayland leaves it to the application)
int d1_input_window_pixels(u32* w, u32* h) {
    int iw = 0, ih = 0;
    if (!window || !pSDL_GetWindowSizeInPixels || !pSDL_GetWindowSizeInPixels(window, &iw, &ih) || iw <= 0 || ih <= 0) return -1;
    *w = (u32)iw; *h = (u32)ih;
    return 0;
}
static void set_fullscreen(int on) {
    if (!pSDL_SetWindowFullscreen || !window) return;
    if (pSDL_SetWindowFullscreen(window, on)) {
        fullscreen = on;
        d1_log("[input] %s", on ? "fullscreen" : "windowed");
    } else d1_log("[input] fullscreen change failed: %s", pSDL_GetError());
}

#ifdef _WIN32
// The user folder's path is in the PC's code page (getenv); SDL takes UTF-8. <windows.h> clashes with d1.h.
__declspec(dllimport) int __stdcall MultiByteToWideChar(unsigned, unsigned long, const char*, int, wchar_t*, int);
__declspec(dllimport) int __stdcall WideCharToMultiByte(unsigned, unsigned long, const wchar_t*, int, char*, int, const char*, int*);
#endif
const char* d1_input_picture_ext(void) { return pSDL_SavePNG ? "png" : "bmp"; }
// w x h RGB triplets to a picture file (from any thread); 0 on success
int d1_input_save_picture(const char* path, void* rgb, int w, int h) {
    bool (*save)(void*, const char*) = pSDL_SavePNG ? pSDL_SavePNG : pSDL_SaveBMP;
    if (!save || !pSDL_CreateSurfaceFrom || !pSDL_DestroySurface) return -1;
#ifdef _WIN32
    wchar_t wide[1024];
    char utf8[3072];
    if (!MultiByteToWideChar(0 /* CP_ACP */, 0, path, -1, wide, 1024) ||
        !WideCharToMultiByte(65001 /* CP_UTF8 */, 0, wide, -1, utf8, sizeof utf8, NULL, NULL)) return -1;
    path = utf8;
#endif
    void* surf = pSDL_CreateSurfaceFrom(w, h, 0x17101803u /* SDL_PIXELFORMAT_RGB24 */, rgb, w * 3);
    if (!surf) return -1;
    int ok = save(surf, path);
    pSDL_DestroySurface(surf);
    return ok ? 0 : -1;
}

static int load_sdl(void) {
    const char* names[] = {"libSDL3.so.0", "libSDL3.so", NULL};
    for (int i = 0; names[i] && !sdl; i++) sdl = dlopen(names[i], RTLD_NOW);
    if (!sdl) return 0;
#define SYM(n) if (!(p##n = dlsym(sdl, #n))) { d1_log("[input] SDL3 is missing %s", #n); return 0; }
    SYM(SDL_Init) SYM(SDL_CreateWindow) SYM(SDL_PollEvent) SYM(SDL_GetKeyboardState) SYM(SDL_GetGamepads)
    SYM(SDL_OpenGamepad) SYM(SDL_GetGamepadButton) SYM(SDL_GetGamepadAxis) SYM(SDL_GamepadConnected)
    SYM(SDL_CloseGamepad) SYM(SDL_free) SYM(SDL_GetError) SYM(SDL_GetGamepadName)
    SYM(SDL_SetWindowRelativeMouseMode)
    SYM(SDL_CreateRenderer) SYM(SDL_SetRenderDrawColor) SYM(SDL_RenderClear) SYM(SDL_RenderPresent)
    SYM(SDL_SetRenderScale) SYM(SDL_GetCurrentVideoDriver) SYM(SDL_ShowWindow) SYM(SDL_RaiseWindow)
    SYM(SDL_GetRendererName) SYM(SDL_SetHint) SYM(SDL_RenderFillRect)
#undef SYM
    pSDL_Vulkan_GetInstanceExtensions = dlsym(sdl, "SDL_Vulkan_GetInstanceExtensions");
    pSDL_Vulkan_CreateSurface = dlsym(sdl, "SDL_Vulkan_CreateSurface");
    pSDL_RenderDebugText = dlsym(sdl, "SDL_RenderDebugText"); // SDL 3.2+
    pSDL_SetWindowFullscreen = dlsym(sdl, "SDL_SetWindowFullscreen");
    pSDL_GetWindowSizeInPixels = dlsym(sdl, "SDL_GetWindowSizeInPixels");
    pSDL_GetWindowSize = dlsym(sdl, "SDL_GetWindowSize");
    pSDL_WarpMouseInWindow = dlsym(sdl, "SDL_WarpMouseInWindow");
    pSDL_CreateSurfaceFrom = dlsym(sdl, "SDL_CreateSurfaceFrom");
    pSDL_AddSurfaceAlternateImage = dlsym(sdl, "SDL_AddSurfaceAlternateImage");
    pSDL_DestroySurface = dlsym(sdl, "SDL_DestroySurface");
    pSDL_CreateColorCursor = dlsym(sdl, "SDL_CreateColorCursor");
    pSDL_SetCursor = dlsym(sdl, "SDL_SetCursor");
    pSDL_GetDefaultCursor = dlsym(sdl, "SDL_GetDefaultCursor");
    pSDL_OpenURL = dlsym(sdl, "SDL_OpenURL");
    pSDL_StartTextInput = dlsym(sdl, "SDL_StartTextInput"); // SDL 3: typed characters are asked for
    pSDL_StopTextInput = dlsym(sdl, "SDL_StopTextInput");
    pSDL_SavePNG = dlsym(sdl, "SDL_SavePNG");
    pSDL_SaveBMP = dlsym(sdl, "SDL_SaveBMP");
    pSDL_WaitEventTimeout = dlsym(sdl, "SDL_WaitEventTimeout");
    pSDL_RumbleGamepad = dlsym(sdl, "SDL_RumbleGamepad");
    {
        const char* iu = getenv("D1_ITEMS_URL");
        if (local_url_port(iu)) d1_log("[ui] item manager: Our servers' relay on 127.0.0.1:%d (F10 > Tester)", local_url_port(iu));
    }
    if (!pSDL_RenderDebugText) d1_log("[input] this SDL3 has no SDL_RenderDebugText (needs 3.2+): the info screen will have no text");
    return 1;
}

static u8 axis8(s16 v) { int r = (v + 32768) >> 8; return r < 0 ? 0 : r > 255 ? 255 : (u8)r; }
static u8 trig8(s16 v) { int r = v >> 7; return r < 0 ? 0 : r > 255 ? 255 : (u8)r; }

static u64 ms_now(void);
static u32 g_pad_prev_btn;
static u8  g_pad_prev_stick[4], g_pad_prev_trig[2];
static s16 g_pad_prev_axis[4];
static int g_pad_want_switch;
static int g_kbm_held;
static u64 g_last_mouse_move_ms;

// Vibration: the game's thread only notes what it asked for; the pad belongs to the main loop, which passes it on.
static atomic_uint g_rumble;  // large motor << 8 | small motor
static u32 g_rumble_sent;
void d1_input_rumble(u8 large, u8 small) { atomic_store(&g_rumble, (u32)large << 8 | small); }
static void send_rumble(void) {
    u32 v = atomic_load(&g_rumble);
    if (!pad || !pSDL_RumbleGamepad || v == g_rumble_sent) return;
    g_rumble_sent = v;
    // SDL's low-frequency motor is the pad's large one; it lasts until the next call (SDL caps a run at 65 s)
    pSDL_RumbleGamepad(pad, d1_rumble_scale((u8)(v >> 8)), d1_rumble_scale((u8)v), 0xFFFFFFFFu);
}
// On the way out: a motor left running keeps going after the program has gone.
void d1_input_rumble_stop(void) {
    if (pad && pSDL_RumbleGamepad) pSDL_RumbleGamepad(pad, 0, 0, 0);
}

static void poll_pad(PadState* s) {
    if (pad && !pSDL_GamepadConnected(pad)) {
        d1_log("[input] gamepad disconnected");
        pSDL_CloseGamepad(pad);
        pad = NULL;
        g_rumble_sent = 0;
        g_pad_prev_btn = 0;
        g_pad_want_switch = 0;
        memset(g_pad_prev_stick, 0, sizeof g_pad_prev_stick);
        memset(g_pad_prev_trig, 0, sizeof g_pad_prev_trig);
        memset(g_pad_prev_axis, 0, sizeof g_pad_prev_axis);
    }
    if (!pad) {
        static time_t last;
        time_t now = time(NULL);
        if (now == last) return;
        last = now;
        int n = 0;
        u32* ids = pSDL_GetGamepads(&n);
        if (ids && n > 0) {
            const char* fallback = getenv("D1_PAD_TRY_ALL");
            pad = d1_open_pad(ids, n, fallback, pSDL_OpenGamepad);
            if (pad) d1_log("[input] gamepad: %s", pSDL_GetGamepadName(pad));
        }
        if (ids) pSDL_free(ids);
        if (!pad) return;
    }
    static const struct { int sdl; u32 ps; } map[] = {
        {0, B_CROSS}, {1, B_CIRCLE}, {2, B_SQUARE}, {3, B_TRIANGLE}, {4, B_TOUCHPAD}, {6, B_OPTIONS},
        {7, B_L3}, {8, B_R3}, {9, B_L1}, {10, B_R1}, {11, B_UP}, {12, B_DOWN}, {13, B_LEFT},
        {14, B_RIGHT}, {20, B_TOUCHPAD},
    };
    u32 pad_btn = 0;
    for (unsigned i = 0; i < sizeof map / sizeof *map; i++)
        if (pSDL_GetGamepadButton(pad, map[i].sdl)) pad_btn |= map[i].ps;
    s->buttons |= pad_btn;
    // Switch active device on rising edges (new press, stick crossing main's 16000 threshold or
    // moving deliberately past it, or trigger crossing 100/255), OR when the controller is actively
    // held while KBM holds nothing and the mouse is idle (so a mouse bump never strands a held
    // stick or trigger). An edge suppressed during the 250 ms cooldown is remembered and applied
    // once the cooldown expires if the pad is still held.
    int pad_edge = (pad_btn & ~g_pad_prev_btn) != 0;
    int pad_held = pad_btn != 0;
    g_pad_prev_btn = pad_btn;
    // merged with the keyboard and mouse: each stick and trigger takes whichever is pushed further
    // (a connected pad at rest used to overwrite WASD and the mouse's fire and aim)
#define STICK(f, a) { \
    s16 raw_ = pSDL_GetGamepadAxis(pad, a); \
    int mag_ = abs((int)raw_); \
    if (mag_ > 16000) { \
        pad_held = 1; \
        if (!g_pad_prev_stick[a] || abs((int)raw_ - (int)g_pad_prev_axis[a]) > 4000) { \
            pad_edge = 1; \
            g_pad_prev_axis[a] = raw_; \
        } \
        g_pad_prev_stick[a] = 1; \
    } else if (mag_ < 12000) { \
        g_pad_prev_stick[a] = 0; \
        g_pad_prev_axis[a] = raw_; \
    } \
    u8 v = axis8(raw_); \
    if (abs((int)v - 128) > abs((int)s->f - 128)) s->f = v; \
}
    STICK(lx, 0) STICK(ly, 1) STICK(rx, 2) STICK(ry, 3)
#undef STICK
    u8 l2 = trig8(pSDL_GetGamepadAxis(pad, 4)), r2 = trig8(pSDL_GetGamepadAxis(pad, 5));
    if (l2 > 100) { pad_held = 1; if (!g_pad_prev_trig[0]) pad_edge = 1; g_pad_prev_trig[0] = 1; }
    else if (l2 < 60) g_pad_prev_trig[0] = 0;
    if (r2 > 100) { pad_held = 1; if (!g_pad_prev_trig[1]) pad_edge = 1; g_pad_prev_trig[1] = 1; }
    else if (r2 < 60) g_pad_prev_trig[1] = 0;
    if (l2 > s->l2) s->l2 = l2;
    if (r2 > s->r2) s->r2 = r2;
    if (pad_edge) g_pad_want_switch = 1;
    if (!pad_held) g_pad_want_switch = 0;
    u64 now = ms_now();
    int mouse_busy = g_last_mouse_move_ms && now >= g_last_mouse_move_ms && (now - g_last_mouse_move_ms) < 250;
    int reclaim = pad_held && !g_kbm_held && !mouse_busy && d1_input_active_device() == D1_INPUT_DEV_KBM;
    if (g_pad_want_switch || reclaim) {
        d1_input_note_device(D1_INPUT_DEV_GAMEPAD);
        if (d1_input_active_device() == D1_INPUT_DEV_GAMEPAD) {
            g_pad_want_switch = 0;
            d1_prompts_input(1);
        }
    }
}

// Keyboard and mouse (settings.c has the layout; d1mouse.c feeds the mouse to the game's own look
// and menu cursor). In cursor menus (Destiny 2 PC style): LMB = Cross (select/equip), RMB = Triangle
// (inspect/details, never closes menus), Esc = Circle (back/close), A/D = L1/R1 (prev/next tab),
// W/S & wheel = D-pad up/down (Character <-> Equipment), and WASD never moves the cursor.
// In modal popups: a Destiny-2-style pointer moves freely above the popup so Confirm/Cancel buttons
// are hoverable and clickable, alongside Enter (confirm) and Esc (cancel).
static int g_focus = 1, g_rel = -1, g_modal_ptr_active;
static u32 g_mb;                  // mouse buttons held: bit 0 left, 1 middle, 2 right, 3 X1, 4 X2
static int g_lmb_consume;         // ignore held LMB after a modal click until physically released
static int g_esc_mode;            // 0 = released, 1 = latched in gameplay (OPTIONS), 2 = latched in UI (CIRCLE)
static u64 g_wheel_until;         // a menu wheel step pulses up/down until then
static u32 g_wheel_btn;           // menu button pulsed by mouse wheel
static u64 g_gp_wheel_until;      // fallback PadState wheel tap when direct action hooks are inactive
static u32 g_gp_wheel_btn;
static u32 g_kbm_prev_act, g_kbm_prev_ui;
static int g_kbm_prev_move;
static int g_kbm_want_switch;
static float g_wheel_accum;       // fractional/high-res scroll accumulator (Wayland/libinput)
static u64 g_wheel_accum_ms;
static u32 g_kbm_tap_seq[D1_ACT_COUNT]; // monotonic discrete gameplay pulse counters (wheel notches)
static u32 g_kbm_tap_flush_seq;         // incremented on focus loss to flush buffered wheel pulses
static u64 g_modal_click_until;   // a modal button click pulses its PS4 button until then
static u32 g_modal_click_btn;
static float g_modal_last_nx = 0.5f, g_modal_last_ny = 0.5f;
static int g_blocked;             // keys held when the panel closed: ignored until all are released
static int g_was_veh, g_veh_sq_stale; // square held since before mounting is ignored until let go: it would dismount
static int g_veh_dtap_prev[2];        // vehicle side-dodge double-tap state (0=left, 1=right)
static u64 g_veh_dtap_last_ms[2];
static u64 g_veh_dtap_pulse_until[2];
static int g_menu_lock_stale;         // Shift held since before entering a cursor menu is ignored until let go
static int g_menu_hide_stale;         // Ctrl held since before entering a cursor menu is ignored until let go
static u64 g_menu_lock_since, g_menu_hide_since;  // when Shift / Ctrl went down in a cursor menu; they act after a short hold
static int g_menu_dismantle_stale;    // F held since before entering a cursor menu is ignored until let go
static int g_menu_compare_stale;      // Q held since before entering a cursor menu is ignored until let go

// Render an 8x8-supersampled Destiny 2 two-piece metallic chevron pointer into RGBA32 pixels.
// Matches Destiny 2's sleek white/cool-silver split arrowhead + lower parallel chevron accent
// with a razor-sharp dark charcoal outline and zero aliasing or halo fringing.
static int pt_in_poly(float x, float y, const float (*p)[2], int n) {
    int in = 0;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        float x0 = p[j][0], y0 = p[j][1], x1 = p[i][0], y1 = p[i][1];
        if (((y0 > y) != (y1 > y)) && (x < (x1 - x0) * (y - y0) / (y1 - y0) + x0))
            in = !in;
    }
    return in;
}

static float dist_poly(float x, float y, const float (*p)[2], int n) {
    float md = 1e9f;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        float x0 = p[j][0], y0 = p[j][1], dx = p[i][0] - x0, dy = p[i][1] - y0;
        float l2 = dx * dx + dy * dy;
        float t = l2 > 0.0f ? ((x - x0) * dx + (y - y0) * dy) / l2 : 0.0f;
        if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
        float d = hypotf(x - (x0 + t * dx), y - (y0 + t * dy));
        if (d < md) md = d;
    }
    return md;
}

static void render_d2_cursor_rgba(u32* px, int sz) {
    // Upper main arrowhead (4 vertices, hotspot at tip (0.10, 0.08))
    static const float main_poly[][2] = {
        {0.10f, 0.08f}, // sharp tip
        {0.78f, 0.54f}, // right wing
        {0.39f, 0.56f}, // concave inner notch
        {0.14f, 0.78f}, // left tail
    };
    // Lower sleek chevron accent echoing the concave notch underneath
    static const float accent_poly[][2] = {
        {0.18f, 0.87f},
        {0.42f, 0.65f},
        {0.80f, 0.64f},
        {0.73f, 0.71f},
        {0.45f, 0.72f},
        {0.23f, 0.93f},
    };
    // Diagonal bevel ridge from tip (0.10, 0.08) to notch (0.39, 0.56)
    const float rx = 0.39f - 0.10f, ry = 0.56f - 0.08f;
    const float outline = 0.042f;
    const int SS = 8;
    const float inv_sz = 1.0f / (float)sz;
    const float inv_ss = 1.0f / (float)SS;

    for (int y = 0; y < sz; y++) {
        for (int x = 0; x < sz; x++) {
            float sr = 0.0f, sg = 0.0f, sb = 0.0f, sa = 0.0f;
            for (int sy = 0; sy < SS; sy++) {
                float fy = ((float)y + ((float)sy + 0.5f) * inv_ss) * inv_sz;
                for (int sx = 0; sx < SS; sx++) {
                    float fx = ((float)x + ((float)sx + 0.5f) * inv_ss) * inv_sz;
                    if (pt_in_poly(fx, fy, main_poly, 4)) {
                        // Subtle Destiny 2 two-tone metallic white bevel across the center ridge
                        float side = (fx - 0.10f) * ry - (fy - 0.08f) * rx;
                        float r = side > 0.0f ? 222.0f : 252.0f;
                        float g = side > 0.0f ? 226.0f : 253.0f;
                        float b = side > 0.0f ? 232.0f : 255.0f;
                        sr += r; sg += g; sb += b; sa += 1.0f;
                    } else if (pt_in_poly(fx, fy, accent_poly, 6)) {
                        sr += 232.0f; sg += 236.0f; sb += 241.0f; sa += 1.0f;
                    } else {
                        float d1 = dist_poly(fx, fy, main_poly, 4);
                        float d2 = dist_poly(fx, fy, accent_poly, 6);
                        float d = d1 < d2 ? d1 : d2;
                        if (d < outline) {
                            // Crisp dark charcoal-black Destiny 2 outline
                            sr += 14.0f; sg += 17.0f; sb += 22.0f; sa += 1.0f;
                        }
                    }
                }
            }
            if (sa <= 0.0f) {
                px[y * sz + x] = 0;
            } else {
                u8 a = (u8)lrintf((sa / (float)(SS * SS)) * 255.0f);
                u8 r = (u8)lrintf(sr / sa);
                u8 g = (u8)lrintf(sg / sa);
                u8 b = (u8)lrintf(sb / sa);
                // SDL_PIXELFORMAT_ABGR8888 = RGBA bytes in memory on little-endian
                px[y * sz + x] = ((u32)a << 24) | ((u32)b << 16) | ((u32)g << 8) | (u32)r;
            }
        }
    }
}

static void* make_d2_cursor(void) {
    if (!pSDL_CreateSurfaceFrom || !pSDL_CreateColorCursor || !pSDL_DestroySurface) return NULL;
    enum { SZ1 = 40, SZ2 = 80 };
    static u32 px1[SZ1 * SZ1];
    static u32 px2[SZ2 * SZ2];
    render_d2_cursor_rgba(px1, SZ1);
    void* surf1 = pSDL_CreateSurfaceFrom(SZ1, SZ1, 0x16762004u, px1, SZ1 * 4);
    if (!surf1) return NULL;
    void* surf2 = NULL;
    if (pSDL_AddSurfaceAlternateImage) {
        render_d2_cursor_rgba(px2, SZ2);
        surf2 = pSDL_CreateSurfaceFrom(SZ2, SZ2, 0x16762004u, px2, SZ2 * 4);
        if (surf2) pSDL_AddSurfaceAlternateImage(surf1, surf2);
    }
    int hx = (int)lrintf(0.10f * SZ1), hy = (int)lrintf(0.08f * SZ1);
    void* cur_c = pSDL_CreateColorCursor(surf1, hx, hy);
    if (surf2) pSDL_DestroySurface(surf2);
    pSDL_DestroySurface(surf1);
    return cur_c;
}

static void fit_16_9(int win_w, int win_h, float* x0, float* y0, float* dw, float* dh) {
    if (win_w * 9 > win_h * 16) {
        *dh = (float)win_h;
        *dw = (float)win_h * (16.0f / 9.0f);
        *x0 = ((float)win_w - *dw) * 0.5f;
        *y0 = 0.0f;
    } else {
        *dw = (float)win_w;
        *dh = (float)win_w * (9.0f / 16.0f);
        *x0 = 0.0f;
        *y0 = ((float)win_h - *dh) * 0.5f;
    }
}

static int win_pixels_to_game_norm(float px, float py, float* nx, float* ny) {
    u32 W = 0, H = 0;
    if (d1_input_window_pixels(&W, &H) != 0 || W == 0 || H == 0) return 0;
    float x0, y0, dw, dh;
    fit_16_9((int)W, (int)H, &x0, &y0, &dw, &dh);
    if (dw <= 0.0f || dh <= 0.0f) return 0;
    float gx = (px - x0) / dw;
    float gy = (py - y0) / dh;
    if (gx < 0.0f) gx = 0.0f; else if (gx > 1.0f) gx = 1.0f;
    if (gy < 0.0f) gy = 0.0f; else if (gy > 1.0f) gy = 1.0f;
    *nx = gx;
    *ny = gy;
    return 1;
}

static u64 ms_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u64)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

__attribute__((weak)) int d1_prompts_interact_visible(void);
__attribute__((weak)) int d1_prompts_orbit_visible(void);

static int bind_down(u16 code, const bool* k, int n, u32 mb, int wheel_dir) {
    if (!code) return 0;
    if (code < 512) return code < n && k[code];
    if (!g_set.mouse) return 0;
    switch (code) {
    case D1_BIND_LMB: return (mb & 1u) != 0;
    case D1_BIND_RMB: return (mb & 4u) != 0;
    case D1_BIND_MMB: return (mb & 2u) != 0;
    case D1_BIND_MB4: return (mb & 8u) != 0;
    case D1_BIND_MB5: return (mb & 16u) != 0;
    case D1_BIND_MWU: return wheel_dir > 0;
    case D1_BIND_MWD: return wheel_dir < 0;
    default: return 0;
    }
}

// 1 when a vehicle action has the key (the brake is off on an armed vehicle: the weapon has R2)
static int veh_uses(u16 code, int armed) {
    for (int a = 0; a <= D1_KEY_VEH_HORN; a++)
        if ((d1_actions[a].ctx & D1_CTX_VEH) && !(a == D1_KEY_VEH_BRAKE && armed) &&
            (g_set.keys[a][0] == code || g_set.keys[a][1] == code)) return 1;
    return 0;
}

static int sword_uses(u16 code) {
    for (int a = D1_KEY_SWORD_LIGHT; a <= D1_KEY_SWORD_BLOCK; a++)
        if (g_set.keys[a][0] == code || g_set.keys[a][1] == code) return 1;
    return 0;
}

// On a vehicle, only actions live in D1_CTX_VEH (movement, look, menu/Ghost/Orbit, emotes, R3,
// and the dedicated vehicle binds) run: on-foot combat binds (Grenade Q, Melee C, Super F,
// Reload R, Crouch Ctrl, Interact E, Jump Space, etc.) never leak into vehicle controls.
// With a sword or relic, on-foot actions stay live except Fire/Aim/Melee when a sword bind owns the key.
static int on_foot_taken(int a, u16 code, int in_veh, int armed, int in_sword) {
    (void)armed;
    if (in_veh) return !(d1_actions[a].ctx & D1_CTX_VEH);
    return in_sword && d1_actions[a].ctx == D1_CTX_FOOT && sword_uses(code);
}

static int any_action_uses_bind(u16 code, int in_veh, int armed, int in_sword) {
    for (int a = 0; a < D1_KEY_VEH_FIRE; a++)
        if (g_set.keys[a][0] == code || g_set.keys[a][1] == code) return 1;
    return (in_veh && veh_uses(code, armed)) || (in_sword && sword_uses(code));
}

static void veh_dtap_reset(void) {
    g_veh_dtap_prev[0] = g_veh_dtap_prev[1] = 0;
    g_veh_dtap_last_ms[0] = g_veh_dtap_last_ms[1] = 0;
    g_veh_dtap_pulse_until[0] = g_veh_dtap_pulse_until[1] = 0;
}

// Vehicle side-dodge helper (Destiny 2 PC behavior):
// - Double-tapping the player's Move left / Move right key within 260 ms ALWAYS pulses
//   L1 / R1 for 90 ms (~3 sim ticks), regardless of whether a dedicated dodge key is bound.
// - Any dedicated key bound to Vehicle dodge left / right (distinct from Move left / right)
//   triggers L1 / R1 immediately on a single press.
static int veh_dodge_down(int dir, const bool* k, int n, u32 mb, u64 now) {
    int act = dir ? D1_KEY_VEH_DODGE_R : D1_KEY_VEH_DODGE_L;
    int steer = dir ? D1_KEY_RIGHT : D1_KEY_LEFT;
    int steer_down = 0, direct_down = 0;
    for (int j = 0; j < 2; j++) {
        u16 sc = g_set.keys[steer][j];
        if (sc) steer_down |= bind_down(sc, k, n, mb, 0);
    }
    for (int j = 0; j < 2; j++) {
        u16 code = g_set.keys[act][j];
        if (!code) continue;
        int is_steer = (code == g_set.keys[steer][0] || code == g_set.keys[steer][1]);
        if (!is_steer) direct_down |= bind_down(code, k, n, mb, 0);
    }
    if (steer_down && !g_veh_dtap_prev[dir]) {
        if (g_veh_dtap_last_ms[dir] && now >= g_veh_dtap_last_ms[dir] &&
            (now - g_veh_dtap_last_ms[dir]) <= 260) {
            g_veh_dtap_pulse_until[dir] = now + 90;
            g_veh_dtap_last_ms[dir] = 0;
        } else {
            g_veh_dtap_last_ms[dir] = now;
        }
    }
    g_veh_dtap_prev[dir] = steer_down;
    return direct_down || (now < g_veh_dtap_pulse_until[dir]);
}

static void queue_wheel_bind(u16 wbind, u32 steps) {
    int matched = 0;
    int in_veh = d1_mouse_in_vehicle();
    int in_sword = !in_veh && d1_mouse_in_sword();
    int armed = d1_mouse_vehicle_ctx() & D1_VEH_CTX_ARMED;
    u32 pad_btn = 0;
    for (int a = 0; a < D1_NACT; a++) {
        if (g_set.keys[a][0] != wbind && g_set.keys[a][1] != wbind) continue;
        if (a >= D1_KEY_SWORD_LIGHT) {
            if (!in_sword) continue;
            matched = 1;
            if (a == D1_KEY_SWORD_LIGHT)      { g_kbm_tap_seq[D1_ACT_MELEE] += steps; pad_btn |= B_R1; }
            else if (a == D1_KEY_SWORD_HEAVY) { g_kbm_tap_seq[D1_ACT_FIRE]  += steps; pad_btn |= B_R2; }
            else                              { g_kbm_tap_seq[D1_ACT_AIM]   += steps; pad_btn |= B_L2; }
            continue;
        }
        if (a >= D1_KEY_VEH_FIRE) {
            if (!in_veh || (a == D1_KEY_VEH_BRAKE && armed)) continue;
            matched = 1;
            switch (a) {
            case D1_KEY_VEH_FIRE:
            case D1_KEY_VEH_BRAKE:   g_kbm_tap_seq[D1_ACT_FIRE]    += steps; pad_btn |= B_R2; break;
            case D1_KEY_VEH_BOOST:   g_kbm_tap_seq[D1_ACT_AIM]     += steps; pad_btn |= B_L2; break;
            case D1_KEY_VEH_DODGE_L: g_kbm_tap_seq[D1_ACT_GRENADE] += steps; pad_btn |= B_L1; break;
            case D1_KEY_VEH_DODGE_R: g_kbm_tap_seq[D1_ACT_MELEE]   += steps; pad_btn |= B_R1; break;
            case D1_KEY_VEH_EXIT:    g_kbm_tap_seq[D1_ACT_RELOAD]  += steps; pad_btn |= B_SQUARE; break;
            case D1_KEY_VEH_HORN:    g_kbm_tap_seq[D1_ACT_CROUCH]  += steps; pad_btn |= B_CIRCLE; break;
            }
            continue;
        }
        if (on_foot_taken(a, wbind, in_veh, armed, in_sword)) continue;
        matched = 1;
        switch (a) {
        case D1_KEY_JUMP:     g_kbm_tap_seq[D1_ACT_JUMP]     += steps; pad_btn |= B_CROSS; break;
        case D1_KEY_SPRINT:   g_kbm_tap_seq[D1_ACT_SPRINT]   += steps; pad_btn |= B_L3; break;
        case D1_KEY_CROUCH:   g_kbm_tap_seq[D1_ACT_CROUCH]   += steps; pad_btn |= B_CIRCLE; break;
        case D1_KEY_RELOAD:   g_kbm_tap_seq[D1_ACT_RELOAD]   += steps; pad_btn |= B_SQUARE; break;
        case D1_KEY_INTERACT:
            if ((d1_prompts_interact_visible && d1_prompts_interact_visible()) ||
                (d1_prompts_orbit_visible && d1_prompts_orbit_visible())) {
                g_kbm_tap_seq[D1_ACT_RELOAD] += steps;
                pad_btn |= B_SQUARE;
            }
            break;
        case D1_KEY_ORBIT:
            if (d1_prompts_orbit_visible && d1_prompts_orbit_visible()) {
                g_kbm_tap_seq[D1_ACT_SWITCH] += steps;
                pad_btn |= B_TRIANGLE;
            }
            break;
        case D1_KEY_MELEE:    g_kbm_tap_seq[D1_ACT_MELEE]    += steps; pad_btn |= B_R1; break;
        case D1_KEY_GRENADE:  g_kbm_tap_seq[D1_ACT_GRENADE]  += steps; pad_btn |= B_L1; break;
        case D1_KEY_SUPER:
            g_kbm_tap_seq[D1_ACT_GRENADE] += steps;
            g_kbm_tap_seq[D1_ACT_MELEE]   += steps;
            pad_btn |= B_L1 | B_R1;
            break;
        case D1_KEY_SWITCH:
        case D1_KEY_HEAVY:    g_kbm_tap_seq[D1_ACT_SWITCH]   += steps; pad_btn |= B_TRIANGLE; break;
        case D1_KEY_FIRE:     g_kbm_tap_seq[D1_ACT_FIRE]     += steps; pad_btn |= B_R2; break;
        case D1_KEY_AIM:      g_kbm_tap_seq[D1_ACT_AIM]      += steps; pad_btn |= B_L2; break;
        case D1_KEY_R3:       g_kbm_tap_seq[D1_ACT_R3]       += steps; pad_btn |= B_R3; break;
        case D1_KEY_EMOTE_UP: g_kbm_tap_seq[D1_ACT_UP]       += steps; pad_btn |= B_UP; break;
        case D1_KEY_EMOTE_DN: g_kbm_tap_seq[D1_ACT_DOWN]     += steps; pad_btn |= B_DOWN; break;
        case D1_KEY_EMOTE_LT: g_kbm_tap_seq[D1_ACT_LEFT]     += steps; pad_btn |= B_LEFT; break;
        case D1_KEY_EMOTE_RT: g_kbm_tap_seq[D1_ACT_RIGHT]    += steps; pad_btn |= B_RIGHT; break;
        default: break;
        }
    }
    if (!matched && !in_veh) {
        g_kbm_tap_seq[D1_ACT_SWITCH] += steps;
        pad_btn |= B_TRIANGLE;
    }
    if (pad_btn) {
        g_gp_wheel_btn = pad_btn;
        g_gp_wheel_until = ms_now() + 90;
    }
}

// Fallback PadState mapping used only when direct KBM gameplay action hooks did not match
// (d1_mouse_kbm_gp_active() == 0), preserving full keyboard/mouse play via PadState.
static void kbm_apply_to_pad(const D1KbmGameplayState* gp, PadState* s, u64 now) {
    if (gp->move_fb > 0.25f) s->ly = 0; else if (gp->move_fb < -0.25f) s->ly = 255;
    if (gp->move_lr > 0.25f) s->lx = 0; else if (gp->move_lr < -0.25f) s->lx = 255;
    if (gp->look_ky < -0.25f) s->ry = 0; else if (gp->look_ky > 0.25f) s->ry = 255;
    if (gp->look_kx > 0.25f) s->rx = 0; else if (gp->look_kx < -0.25f) s->rx = 255;
    if (gp->actions & (1u << D1_ACT_FIRE))    { s->buttons |= B_R2; s->r2 = 255; }
    if (gp->actions & (1u << D1_ACT_AIM))     { s->buttons |= B_L2; s->l2 = 255; }
    if (gp->actions & (1u << D1_ACT_GRENADE)) s->buttons |= B_L1;
    if (gp->actions & (1u << D1_ACT_MELEE))   s->buttons |= B_R1;
    if (gp->actions & (1u << D1_ACT_JUMP))    s->buttons |= B_CROSS;
    if (gp->actions & (1u << D1_ACT_CROUCH))  s->buttons |= B_CIRCLE;
    if (gp->actions & (1u << D1_ACT_RELOAD))  s->buttons |= B_SQUARE;
    if (gp->actions & (1u << D1_ACT_SWITCH))  s->buttons |= B_TRIANGLE;
    if (gp->actions & (1u << D1_ACT_SPRINT))  s->buttons |= B_L3;
    if (gp->actions & (1u << D1_ACT_R3))      s->buttons |= B_R3;
    if (gp->actions & (1u << D1_ACT_UP))      s->buttons |= B_UP;
    if (gp->actions & (1u << D1_ACT_DOWN))    s->buttons |= B_DOWN;
    if (gp->actions & (1u << D1_ACT_LEFT))    s->buttons |= B_LEFT;
    if (gp->actions & (1u << D1_ACT_RIGHT))   s->buttons |= B_RIGHT;
    if (now < g_gp_wheel_until && g_gp_wheel_btn) {
        s->buttons |= g_gp_wheel_btn;
        if (g_gp_wheel_btn & B_L2) s->l2 = 255;
        if (g_gp_wheel_btn & B_R2) s->r2 = 255;
    }
}

// a key or mouse button 4 / 5 of an action is down
static bool action_held(int act, const bool* k, int n) {
    for (int j = 0; j < 2; j++) {
        u16 c = g_set.keys[act][j];
        if (c == D1_BIND_MB4 ? g_mb & 8 : c == D1_BIND_MB5 ? g_mb & 16 : c && c < n && k[c]) return true;
    }
    return false;
}

// A key either of these two codes is on an action other than the Sprint / Crouch it comes with.
static int menu_key_taken(u16 a, u16 b) {
    for (int i = 0; i < D1_KEY_VEH_FIRE; i++) {
        if (i == D1_KEY_SPRINT || i == D1_KEY_CROUCH) continue;
        for (int j = 0; j < 2; j++)
            if (g_set.keys[i][j] && (g_set.keys[i][j] == a || g_set.keys[i][j] == b)) return 1;
    }
    return 0;
}

static void poll_kbm(D1KbmGameplayState* gp, PadState* ui_pad) {
    // Always preserve monotonic discrete tap counters even on early return (UI open / unfocused)
    // so cur_kbm.tap_seq never resets to 0.
    memcpy(gp->tap_seq, g_kbm_tap_seq, sizeof gp->tap_seq);
    gp->tap_flush_seq = g_kbm_tap_flush_seq;
    int n = 0;
    const bool* k = pSDL_GetKeyboardState(&n);
    if (!k || n < 230) return;
    if (d1_ui_open() || !g_focus || d1_mods_captured()) return;
    // a shortcut's key does only the shortcut (handle_event): the game's actions never see it
    static bool held[512];
    int teleport = d1_teleport_on();
    if (n > 512) n = 512;
    memcpy(held, k, (size_t)n * sizeof *held);
    d1_mods_mask(held, n); // keys a mod used, until they are let go
    for (int sc = 0; sc < n; sc++)
        if (held[sc] && d1_hotkey((u16)sc, teleport) >= 0) held[sc] = false;
    k = held;
    // a fireteam invitation in the corner: hold Y to join, N to ignore (the keys don't reach the game meanwhile)
    static bool n_was;
    bool join = action_held(D1_KEY_INVITE_JOIN, k, n), ignore = action_held(D1_KEY_INVITE_IGNORE, k, n);
    int took_y = d1_ui_invite_key('y', join);
    int took_n = ignore && !n_was && d1_ui_invite_key('n', 1);
    n_was = ignore;
    d1_ui_invite_poll();
    if (took_y || took_n) return;
    if (g_blocked) {
        int any = k[41] || k[58];
        for (int a = 0; a < D1_NACT && !any; a++)
            for (int j = 0; j < 2; j++) any |= g_set.keys[a][j] && g_set.keys[a][j] < (u16)n && k[g_set.keys[a][j]];
        if (any) return;
        g_blocked = 0;
    }

    D1MouseUiMode ui_mode = d1_mouse_ui_mode();
    if (!k[41]) g_esc_mode = 0;
    else if (!g_esc_mode) g_esc_mode = (ui_mode == D1_UI_MODE_NONE) ? 1 : 2;
    int kbm_used = 0;
    u64 now = ms_now();
    u32 mb = g_lmb_consume ? (g_mb & ~1u) : g_mb;

    if (ui_mode == D1_UI_MODE_NONE) {
        g_menu_lock_stale = (k[225] || k[229]) ? 1 : 0;
        g_menu_hide_stale = (k[224] || k[228]) ? 1 : 0;
        g_menu_lock_since = g_menu_hide_since = 0;
        g_menu_dismantle_stale = k[9] ? 1 : 0;
        g_menu_compare_stale = k[20] ? 1 : 0;
        // Gameplay: Keyboard + Mouse populates D1KbmGameplayState directly (injected into Destiny 1's
        // c_input_abstraction canonical action slots, completely separate from PadState and immune to
        // in-game PS4 Controller Button Layout presets). Only menu/Ghost openers (OPTIONS/TOUCHPAD)
        // also pass to ui_pad so CUI can open overlays from gameplay.
        int in_veh = d1_mouse_in_vehicle();
        int in_sword = !in_veh && d1_mouse_in_sword();
        int armed = d1_mouse_vehicle_ctx() & D1_VEH_CTX_ARMED;
        for (int a = 0; a < D1_KEY_VEH_FIRE; a++) {
            u16 k0 = g_set.keys[a][0], k1 = g_set.keys[a][1];
            if (!(bind_down(k0, k, n, mb, 0) && !on_foot_taken(a, k0, in_veh, armed, in_sword)) &&
                !(bind_down(k1, k, n, mb, 0) && !on_foot_taken(a, k1, in_veh, armed, in_sword))) continue;
            kbm_used = 1;
            switch (a) {
            case D1_KEY_FWD:      gp->move_fb += 1.0f; break;
            case D1_KEY_BACK:     gp->move_fb -= 1.0f; break;
            case D1_KEY_LEFT:     gp->move_lr += 1.0f; break;
            case D1_KEY_RIGHT:    gp->move_lr -= 1.0f; break;
            case D1_KEY_JUMP:     gp->actions |= (1u << D1_ACT_JUMP); break;
            case D1_KEY_SPRINT:   gp->actions |= (1u << D1_ACT_SPRINT); break;
            case D1_KEY_CROUCH:   gp->actions |= (1u << D1_ACT_CROUCH); break;
            case D1_KEY_RELOAD:   gp->actions |= (1u << D1_ACT_RELOAD); break;
            case D1_KEY_INTERACT:
                // Interact (E) only activates Square when a world/Ghost interact prompt is visible,
                // so pressing E in open combat never reloads the weapon (only Reload R reloads).
                if ((d1_prompts_interact_visible && d1_prompts_interact_visible()) ||
                    (d1_prompts_orbit_visible && d1_prompts_orbit_visible()))
                    gp->actions |= (1u << D1_ACT_RELOAD);
                break;
            case D1_KEY_ORBIT:
                // Return to Orbit (O) only activates hold-Triangle while Ghost Nav Mode is open,
                // so pressing O in normal gameplay never switches weapons.
                if (d1_prompts_orbit_visible && d1_prompts_orbit_visible())
                    gp->actions |= (1u << D1_ACT_SWITCH);
                break;
            case D1_KEY_MELEE:    gp->actions |= (1u << D1_ACT_MELEE); break;
            case D1_KEY_GRENADE:  gp->actions |= (1u << D1_ACT_GRENADE); break;
            case D1_KEY_SUPER:    gp->actions |= (1u << D1_ACT_GRENADE) | (1u << D1_ACT_MELEE); break;
            case D1_KEY_SWITCH:
            case D1_KEY_HEAVY:    gp->actions |= (1u << D1_ACT_SWITCH); break;
            case D1_KEY_FIRE:     gp->actions |= (1u << D1_ACT_FIRE); break;
            case D1_KEY_AIM:      gp->actions |= (1u << D1_ACT_AIM); break;
            case D1_KEY_R3:       gp->actions |= (1u << D1_ACT_R3); break;
            case D1_KEY_MENU:     gp->actions |= (1u << D1_ACT_OPTIONS); ui_pad->buttons |= B_OPTIONS; break;
            case D1_KEY_GHOST:
                gp->actions |= (1u << D1_ACT_TOUCHPAD) | (1u << D1_ACT_TOUCH2);
                ui_pad->buttons |= B_TOUCHPAD;
                break;
            case D1_KEY_EMOTE_UP: gp->actions |= (1u << D1_ACT_UP); break;
            case D1_KEY_EMOTE_DN: gp->actions |= (1u << D1_ACT_DOWN); break;
            case D1_KEY_EMOTE_LT: gp->actions |= (1u << D1_ACT_LEFT); break;
            case D1_KEY_EMOTE_RT: gp->actions |= (1u << D1_ACT_RIGHT); break;
            case D1_KEY_LOOK_UP:  gp->look_ky -= 1.0f; break;
            case D1_KEY_LOOK_DN:  gp->look_ky += 1.0f; break;
            case D1_KEY_LOOK_LT:  gp->look_kx += 1.0f; break;
            case D1_KEY_LOOK_RT:  gp->look_kx -= 1.0f; break;
            }
        }
        if (in_veh) {
            for (int a = D1_KEY_VEH_FIRE; a <= D1_KEY_VEH_HORN; a++) {
                u16 k0 = g_set.keys[a][0], k1 = g_set.keys[a][1];
                if (!bind_down(k0, k, n, mb, 0) && !bind_down(k1, k, n, mb, 0)) continue;
                switch (a) {
                case D1_KEY_VEH_FIRE:  gp->actions |= (1u << D1_ACT_FIRE);   kbm_used = 1; break;
                case D1_KEY_VEH_BOOST: gp->actions |= (1u << D1_ACT_AIM);    kbm_used = 1; break;
                case D1_KEY_VEH_BRAKE: if (!armed) { gp->actions |= (1u << D1_ACT_FIRE); kbm_used = 1; } break;
                case D1_KEY_VEH_EXIT:  gp->actions |= (1u << D1_ACT_RELOAD); kbm_used = 1; break;
                case D1_KEY_VEH_HORN:  gp->actions |= (1u << D1_ACT_CROUCH); kbm_used = 1; break;
                }
            }
            if (veh_dodge_down(0, k, n, mb, now)) { gp->actions |= (1u << D1_ACT_GRENADE); kbm_used = 1; }
            if (veh_dodge_down(1, k, n, mb, now)) { gp->actions |= (1u << D1_ACT_MELEE);   kbm_used = 1; }
        } else {
            veh_dtap_reset();
            if (in_sword) {
                for (int a = D1_KEY_SWORD_LIGHT; a <= D1_KEY_SWORD_BLOCK; a++) {
                    u16 k0 = g_set.keys[a][0], k1 = g_set.keys[a][1];
                    if (!bind_down(k0, k, n, mb, 0) && !bind_down(k1, k, n, mb, 0)) continue;
                    kbm_used = 1;
                    if (a == D1_KEY_SWORD_LIGHT)      gp->actions |= (1u << D1_ACT_MELEE);
                    else if (a == D1_KEY_SWORD_HEAVY) gp->actions |= (1u << D1_ACT_FIRE);
                    else if (a == D1_KEY_SWORD_BLOCK) gp->actions |= (1u << D1_ACT_AIM);
                }
            }
        }

        if (!in_veh) {
            u16 tri = d1_spare_key(SPARE_TRIANGLE);
            if (tri && tri < n && k[tri]) { gp->actions |= (1u << D1_ACT_SWITCH); kbm_used = 1; }
            if (g_set.mouse) {
                if ((mb & 8) && !any_action_uses_bind(D1_BIND_MB4, in_veh, armed, in_sword)) gp->actions |= (1u << D1_ACT_RELOAD);
                if ((mb & 16) && !any_action_uses_bind(D1_BIND_MB5, in_veh, armed, in_sword)) gp->actions |= (1u << D1_ACT_CROUCH);
            }
        }
        // Exit vehicle held since before mounting is ignored until let go so it does not immediately dismount.
        if (in_veh && !g_was_veh) g_veh_sq_stale = 1;
        g_was_veh = in_veh;
        if (!(gp->actions & (1u << D1_ACT_RELOAD))) g_veh_sq_stale = 0;
        else if (in_veh && g_veh_sq_stale) gp->actions &= ~(1u << D1_ACT_RELOAD);

        if (gp->move_fb != 0.0f && gp->move_lr != 0.0f) {
            gp->move_fb *= 0.70710678f;
            gp->move_lr *= 0.70710678f;
        }
        if (k[58] || (k[41] && g_esc_mode == 1)) { // F1 / fresh Esc in gameplay -> Character / Menu
            gp->actions |= (1u << D1_ACT_OPTIONS);
            ui_pad->buttons |= B_OPTIONS;
            kbm_used = 1;
        }
        int cur_move = (gp->move_fb > 0.25f ? 1 : 0) | (gp->move_fb < -0.25f ? 2 : 0) |
                       (gp->move_lr > 0.25f ? 4 : 0) | (gp->move_lr < -0.25f ? 8 : 0) |
                       (gp->look_kx != 0.0f ? 16 : 0) | (gp->look_ky != 0.0f ? 32 : 0);
        int kbm_edge = ((gp->actions & ~g_kbm_prev_act) != 0) || ((cur_move & ~g_kbm_prev_move) != 0);
        int kbm_held = (gp->actions != 0) || (cur_move != 0) || ((mb & 31) != 0);
        g_kbm_held = kbm_held;
        g_kbm_prev_act = gp->actions;
        g_kbm_prev_move = cur_move;
        g_kbm_prev_ui = 0;
        if (kbm_edge) g_kbm_want_switch = 1;
        if (!kbm_held) g_kbm_want_switch = 0;
        if (g_kbm_want_switch) {
            d1_input_note_device(D1_INPUT_DEV_KBM);
            if (d1_input_active_device() == D1_INPUT_DEV_KBM) {
                g_kbm_want_switch = 0;
                d1_prompts_input(0);
            }
        }
        if (!d1_mouse_kbm_gp_active()) kbm_apply_to_pad(gp, ui_pad, now);
        return;
    }

    // Blocking UI (cursor menus, modal dialogs, splash screen): route clean Destiny 2 PC UI
    // controls to CUI without leaking gameplay/vehicle binds (Ctrl/Space/Q/F/H) or controller presets.
    veh_dtap_reset();
    for (int a = 0; a < D1_KEY_VEH_FIRE; a++) {
        const D1Action* ac = &d1_actions[a];
        // On PC keyboard, Crouch (Ctrl / B_CIRCLE) NEVER cancels menus, prompts, or countdowns
        // (only Esc does), and Jump (Space / B_CROSS) NEVER clicks/confirms (Enter / LMB do).
        if (ac->buttons & (B_CROSS | B_CIRCLE)) continue;
        if (ui_mode == D1_UI_MODE_CURSOR) {
            // Destiny 2 PC cursor-menu stick-click rules: Lock/Unlock Item (R3) is bound to Shift
            // and Hide Menu (L3) is bound to Ctrl below, never in-world Highlight Player
            // (D1_KEY_R3, e.g. G in Destiny 2 cvars.xml) or Sprint (D1_KEY_SPRINT / L3).
            if (a == D1_KEY_SPRINT || a == D1_KEY_R3) continue;
        }
        if (ui_mode == D1_UI_MODE_CURSOR && g_set.mouse) {
            // Destiny 2 PC menu rules:
            // - Reload (R) does NOT dismantle/discard (F does below, unless F is a movement key).
            // - Melee (8), Grenade (9), Super (10) do NOT switch menu tabs (only A/D do).
            // - Weapon switches (11, 12) do NOT open item inspect by themselves (RMB, and the spare Triangle key, do).
            // - Arrow keys move the menu cursor via lx/ly below; emotes on any other key stay the D-pad.
            // - Fire (13) and Aim (14) mouse buttons are handled explicitly below.
            if ((a == D1_KEY_RELOAD && !d1_key_moves(9)) ||
                a == D1_KEY_MELEE || a == D1_KEY_GRENADE || a == D1_KEY_SUPER ||
                a == D1_KEY_SWITCH || a == D1_KEY_HEAVY) continue;
        }
        u16 k0 = g_set.keys[a][0], k1 = g_set.keys[a][1];
        int hit = (k0 && k0 < (u16)n && k[k0]) || (k1 && k1 < (u16)n && k[k1]);
        if (ui_mode == D1_UI_MODE_CURSOR && g_set.mouse && a >= D1_KEY_EMOTE_UP && a <= D1_KEY_EMOTE_RT)  // not by a cursor arrow
            hit = (k0 && k0 < (u16)n && k[k0] && (k0 < 79 || k0 > 82)) || (k1 && k1 < (u16)n && k[k1] && (k1 < 79 || k1 > 82));
        if (!hit) continue;
        kbm_used = 1;
        if (ui_mode == D1_UI_MODE_CURSOR && g_set.mouse && (ac->axis == AX_LX || ac->axis == AX_LY)) {
            // Destiny 2 PC menu navigation: A/D switch menu tabs (L1/R1), S goes down to Equipment
            // (D-pad Down), W returns up to Character (D-pad Up), and WASD never moves the cursor.
            if (ac->axis == AX_LX) ui_pad->buttons |= (ac->dir < 0) ? B_L1 : B_R1;
            else ui_pad->buttons |= (ac->dir < 0) ? B_UP : B_DOWN;
            continue;
        }
        if (ui_mode == D1_UI_MODE_CURSOR && a == D1_KEY_INTERACT) {
            // Destiny 2 PC menu bind: Interact (E) holds L2 -> Show Damage Types.
            ui_pad->buttons |= B_L2;
            continue;
        }
        if (ui_mode == D1_UI_MODE_MODAL && (ac->axis == AX_LX || ac->axis == AX_LY)) {
            // Allow WASD to drive both D-pad and left stick in modals like Screen Bounds.
            if (ac->axis == AX_LX) ui_pad->buttons |= (ac->dir < 0) ? B_LEFT : B_RIGHT;
            else ui_pad->buttons |= (ac->dir < 0) ? B_UP : B_DOWN;
        }
        ui_pad->buttons |= ac->buttons;
        u8 v = ac->dir < 0 ? 0 : 255;
        if (ac->axis == AX_LX) ui_pad->lx = v;
        else if (ac->axis == AX_LY) ui_pad->ly = v;
        else if (ac->axis == AX_RX) ui_pad->rx = v;
        else if (ac->axis == AX_RY) ui_pad->ry = v;
    }
    if (ui_mode == D1_UI_MODE_CURSOR) {
        // Destiny 2 PC cursor-menu stick-click binds:
        // - Shift toggles item Lock / Unlock (R3 = 0xE011).
        // - Ctrl toggles Hide Menu on Inspect screens (L3 = 0xE013).
        // Keys held since before entering a cursor menu (e.g. sprinting/crouching into menu)
        // are ignored until released so they never toggle lock or hide menu by accident.
        // A hold (not a tap) acts, so Shift+Tab or a stray tap never unlocks an item; a key the player gave to
        // another action (not Sprint or Crouch) is not also R3 / L3.
        int shift_down = (k[225] || k[229]) && !menu_key_taken(225, 229);
        int ctrl_down  = (k[224] || k[228]) && !menu_key_taken(224, 228);
        if (!shift_down) g_menu_lock_stale = 0, g_menu_lock_since = 0;
        else if (!g_menu_lock_stale) {
            if (!g_menu_lock_since) g_menu_lock_since = now;
            if (now - g_menu_lock_since >= 200) { ui_pad->buttons |= B_R3; kbm_used = 1; }
        }
        if (!ctrl_down) g_menu_hide_stale = 0, g_menu_hide_since = 0;
        else if (!g_menu_hide_stale) {
            if (!g_menu_hide_since) g_menu_hide_since = now;
            if (now - g_menu_hide_since >= 200) { ui_pad->buttons |= B_L3; kbm_used = 1; }
        }
    } else {
        g_menu_lock_stale = (k[225] || k[229]) ? 1 : 0;
        g_menu_hide_stale = (k[224] || k[228]) ? 1 : 0;
        g_menu_lock_since = g_menu_hide_since = 0;
    }
    if (ui_mode == D1_UI_MODE_CURSOR && g_set.mouse) {
        // Destiny 2 PC cursor-menu fixed binds:
        // - F holds Dismantle / Discard / Abandon / Use (Square = 0xE002).
        // - Q holds Compare (R2 = 0xE006).
        // Keys held since before entering a cursor menu (e.g. casting Super or throwing a grenade)
        // are ignored until released so they never dismantle or compare by accident.
        int f_down = k[9] && !d1_key_moves(9);
        int q_down = k[20] && !d1_key_moves(20);
        if (!f_down) g_menu_dismantle_stale = 0;
        else if (!g_menu_dismantle_stale) { ui_pad->buttons |= B_SQUARE; kbm_used = 1; }
        if (!q_down) g_menu_compare_stale = 0;
        else if (!g_menu_compare_stale) { ui_pad->buttons |= B_R2; kbm_used = 1; }
    } else {
        g_menu_dismantle_stale = k[9] ? 1 : 0;
        g_menu_compare_stale = k[20] ? 1 : 0;
    }
    if (ui_mode != D1_UI_MODE_NONE) {
        if (k[40] || k[88]) { ui_pad->buttons |= B_CROSS; kbm_used = 1; } // Enter / Num Enter confirms in all UI modes (including cursor menus with Mouse off)
    }
    if (ui_mode == D1_UI_MODE_PROMPT) {
        if (k[44]) { ui_pad->buttons |= B_CROSS; kbm_used = 1; } // Space advances the title splash screen only
    }
    if (k[58]) { ui_pad->buttons |= B_OPTIONS; kbm_used = 1; }                   // F1 = Character / Menu
    if (k[41] && g_esc_mode == 2) { ui_pad->buttons |= B_CIRCLE; kbm_used = 1; } // Esc = Cancel / Back
    u16 tri = d1_spare_key(SPARE_TRIANGLE);
    if (tri && tri < n && k[tri]) { ui_pad->buttons |= B_TRIANGLE; kbm_used = 1; }
    if (ui_mode != D1_UI_MODE_NONE) {
        u16 l2 = d1_spare_key(SPARE_L2), r2 = d1_spare_key(SPARE_R2);
        if (l2 && l2 < n && k[l2]) { ui_pad->buttons |= B_L2; kbm_used = 1; }
        if (r2 && r2 < n && k[r2]) { ui_pad->buttons |= B_R2; kbm_used = 1; }
    }
    if (g_set.mouse) {
        if (ui_mode == D1_UI_MODE_CURSOR) {
            // Arrow keys nudge the menu cursor (left stick) so keyboard-only users are never stuck
            // on cursor screens such as Character Select when mouse play is enabled. Arrows that move
            // the player keep their movement meaning here.
            int left = k[80] && !d1_key_moves(80), right = k[79] && !d1_key_moves(79);
            int up = k[82] && !d1_key_moves(82), down = k[81] && !d1_key_moves(81);
            if (left != right) { ui_pad->lx = left ? 0 : 255; kbm_used = 1; }
            if (up != down) { ui_pad->ly = up ? 0 : 255; kbm_used = 1; }
            // Destiny 2 PC cursor menus: LMB = select/confirm, RMB = inspect/details (never closes menu).
            if (mb & 1) ui_pad->buttons |= B_CROSS;
            if (mb & 4) ui_pad->buttons |= B_TRIANGLE;
            if (mb & 16) ui_pad->buttons |= B_CIRCLE; // Mouse 5 = back
            if (now < g_wheel_until && (g_wheel_btn == B_UP || g_wheel_btn == B_DOWN)) {
                ui_pad->buttons |= g_wheel_btn;
                kbm_used = 1;
            }
        } else if (ui_mode == D1_UI_MODE_PROMPT) {
            if (mb & 1) ui_pad->buttons |= B_CROSS;
        } else if (ui_mode == D1_UI_MODE_MODAL) {
            if (now < g_modal_click_until && g_modal_click_btn) {
                ui_pad->buttons |= g_modal_click_btn;
                kbm_used = 1;
            }
        }
    }
    (void)kbm_used;
    int ui_stick = (ui_pad->lx != 128 ? 1 : 0) | (ui_pad->ly != 128 ? 2 : 0);
    int ui_edge = ((ui_pad->buttons & ~g_kbm_prev_ui) != 0) || ((ui_stick & ~g_kbm_prev_move) != 0);
    int ui_held = (ui_pad->buttons != 0) || (ui_stick != 0) || ((mb & 31) != 0);
    g_kbm_held = ui_held;
    g_kbm_prev_ui = ui_pad->buttons;
    g_kbm_prev_act = 0;
    g_kbm_prev_move = ui_stick;
    if (ui_edge) g_kbm_want_switch = 1;
    if (!ui_held) g_kbm_want_switch = 0;
    if (g_kbm_want_switch) {
        d1_input_note_device(D1_INPUT_DEV_KBM);
        if (d1_input_active_device() == D1_INPUT_DEV_KBM) {
            g_kbm_want_switch = 0;
            d1_prompts_input(0);
        }
    }
    if (ui_pad->buttons & B_L2) ui_pad->l2 = 255;
    if (ui_pad->buttons & B_R2) ui_pad->r2 = 255;
}

// pixels per window point (the panel works in pixels; SDL reports points)
static float point_scale(void) {
    int pw = 0, ph = 0, ww = 0, wh = 0;
    if (pSDL_GetWindowSizeInPixels && pSDL_GetWindowSize && pSDL_GetWindowSizeInPixels(window, &pw, &ph) && pSDL_GetWindowSize(window, &ww, &wh) && ww > 0)
        return (float)pw / (float)ww;
    return 1.0f;
}

// 1 if something listens on 127.0.0.1:port
static int port_answers(int port) {
    if (port <= 0 || port > 65535) return 0;
    int fd = socket(AF_INET, SOCK_STREAM, 0), up = 0;
    if (fd < 0) return 0;
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((u16)port)};
    a.sin_addr.s_addr = htonl(0x7F000001);
    struct timeval tv = {0, 300000};
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    up = connect(fd, (struct sockaddr*)&a, sizeof a) == 0;
    close(fd);
    return up;
}

// The hosted run's own answer: d1-linux.sh writes relay-items.txt next to emulator.log (our stdout)
// as the relay client's items port, "none" or "cannot-bind"; it is rewritten when a reconnect
// changes it. Returns 0 when there is no such file (not a hosted start, or no items port asked for).
static int relay_items(char* out, int n) {
    char path[4096];
#ifdef _WIN32
    return 0;   // hosted-run hand-off file: found through /proc/self/fd/1 on Linux
    ssize_t l = 0;
#else
    ssize_t l = readlink("/proc/self/fd/1", path, sizeof path - 32);
#endif
    if (l <= 0) return 0;
    path[l] = 0;
    char* slash = strrchr(path, '/');
    if (!slash) return 0;
    strcpy(slash + 1, "relay-items.txt");
    FILE* f = fopen(path, "r");
    if (!f) return 0;
    int got = fgets(out, n, f) != NULL;
    fclose(f);
    if (!got) return 0;
    out[strcspn(out, "\r\n \t")] = 0;
    return out[0] != 0;
}

static int local_url_port(const char* e) {
    if (!e || strlen(e) > 200 || strpbrk(e, " \\\"'<>")) return 0;
    if (strncmp(e, "http://127.0.0.1:", 17) && strncmp(e, "http://localhost:", 17)) return 0;
    int port = atoi(e + 17);
    return port > 0 && port < 65536 ? port : 0;
}

#ifdef _WIN32
void* d1w_open_url(const char* url);
#define system_open d1w_open_url
#endif
static void open_in_browser(const char* url) {
    if (fullscreen) set_fullscreen(0);  // the browser opens over the game
    int ok = pSDL_OpenURL && pSDL_OpenURL(url);
    if (!ok) {
#ifdef _WIN32
        ok = (intptr_t)system_open(url) > 32;   // ShellExecute through win32.c
#else
        pid_t p = fork();
        if (p == 0) { execlp("xdg-open", "xdg-open", url, (char*)NULL); _exit(127); }
        ok = p > 0;
#endif
    }
    d1_ui_items_status(ok ? "Opened in your browser." : "Could not open the browser (xdg-open).");
    d1_log("[ui] item manager on 127.0.0.1:%s: %s", strrchr(url, ':') + 1, ok ? "opened" : "could not open the browser");
}

// F10 > Tester > Open item manager. Our servers: the server runs this session's item manager and
// the relay client carries it to 127.0.0.1:<D1_LAUNCHER_ITEMS_PORT> (D1_ITEMS_URL when it was
// listening at the start; relay-items.txt after a late start or a reconnect). This PC: the
// launcher's own item manager on D1_ITEM_MANAGER_PORT or 8777.
static void items_open(void) {
    char url[64], rel[32] = "";
    int port = local_url_port(getenv("D1_ITEMS_URL"));
    if (relay_items(rel, sizeof rel)) {
        if (!strcmp(rel, "none")) {
            d1_ui_items_status("Our servers aren't offering the item manager to this session (yet). Try again in a moment.");
            d1_log("[ui] item manager: the relay says items are not offered");
            return;
        }
        if (!strcmp(rel, "cannot-bind")) {
            d1_ui_items_status("The relay couldn't listen on the item manager's port: another program has it. Restart with another D1_LAUNCHER_ITEMS_PORT.");
            d1_log("[ui] item manager: the relay could not bind its items port");
            return;
        }
        int rp = atoi(rel);
        if (rp > 0 && rp < 65536) port = rp;
    }
    int hosted = port != 0;
    if (!port) {
        const char* pe = getenv("D1_ITEM_MANAGER_PORT");
        port = pe ? atoi(pe) : 0;
        if (port < 1024 || port > 65535) port = 8777;
    }
    if (!port_answers(port)) {
        if (hosted) d1_ui_items_status("The relay isn't answering on the item manager's port: is the session still connected?");
        else d1_ui_items_status("No item manager found. Our servers: add D1_LAUNCHER_ITEMS_PORT=8778 to linux.env (or start from the launcher) and restart. This PC: start it with the launcher's Items button.");
        d1_log("[ui] item manager: nothing answers on 127.0.0.1:%d (%s)", port, hosted ? "the relay's port" : "no relay port; This PC default");
        return;
    }
    snprintf(url, sizeof url, "http://127.0.0.1:%d/", port);
    open_in_browser(url);
}

// The prompts go back to the keyboard and mouse once the mouse has moved a little within a tenth of a
// second: a fast mouse sends only a count or two at a time, and a knock on the desk doesn't count.
static void mouse_used(float dx, float dy) {
    static float x, y;
    static u64 since;
    u64 now = ms_now();
    if (now - since > 100) { since = now; x = y = 0; }
    x += dx;
    y += dy;
    if (fabsf(x) + fabsf(y) > 8) {
        g_last_mouse_move_ms = now;
        d1_prompts_input(0);
        d1_input_note_device(D1_INPUT_DEV_KBM);
        x = y = 0;
    }
}
// A key or mouse button 4 / 5 went down: 1 when it was a shortcut's and is done with. Shortcuts are looked at
// before the game's actions (F10 > Controls > Shortcuts); the panel takes the key while one is being rebound.
static int hotkey_press(u16 code) {
    if (d1_ui_capturing_hotkey()) return 0;
    switch (d1_hotkey(code, d1_teleport_on())) {
    case D1_KEY_PANEL: {
        int was = d1_ui_open();
        d1_ui_toggle();
        if (was) g_blocked = 1;
        d1_log("[ui] settings panel %s", was ? "closed" : "open");
        return 1;
    }
    case D1_KEY_TELEPORT: {  // forward (Test servers; F10 > Tester sets the distance)
        if (d1_ui_open()) return 0;  // the panel has a button
        char st[128];
        d1_teleport(d1_ui_teleport_distance(), st, sizeof st);
        d1_ui_teleport_status(st);
        return 1;
    }
    case D1_KEY_FULLSCREEN:
        set_fullscreen(!fullscreen);
        return 1;
    case D1_KEY_SCREENSHOT: {  // D1_CAPTURE_KEY=1: captures the next frame's GPU work instead
        const char* cap = getenv("D1_CAPTURE_KEY");
        if (cap && !strcmp(cap, "1")) d1_capture_request();
        else d1_shot_request();
        return 1;
    }
    default:
        return 0;
    }
}

// Typed text is asked for while a mod's box or one of the panel's has the keyboard. Taking the
// keyboard also lets go of what the game is being given (mouse buttons, wheel steps).
static void sync_typing(void) {
    static int captured, typing;
    int c = d1_mods_captured(), t = c || d1_ui_typing();
    if (c && !captured) {
        g_mb = 0;
        g_wheel_until = g_gp_wheel_until = 0;
        g_wheel_accum = 0.0f;
        g_kbm_tap_flush_seq++;
    }
    captured = c;
    if (t == typing) return;
    typing = t;
    bool (*f)(void*) = t ? pSDL_StartTextInput : pSDL_StopTextInput;
    if (f) f(window);
}

// While a mod's box has the keyboard only the panel's key works; the other shortcuts too when
// their key types nothing (F1 to F12).
static int shortcut_first(u16 sc) {
    int act = d1_hotkey(sc, d1_teleport_on());
    return !d1_mods_captured() || act == D1_KEY_PANEL || (sc >= 58 && sc <= 69);
}

static void handle_event(const u8* ev) {
    u32 type = *(const u32*)ev;
    float f0, f1, f2, f3;
    switch (type) {
    case 0x300: {  // key down
        u32 sc = *(const u32*)(ev + 24);
        int repeat = ev[37];
        u16 mod;
        memcpy(&mod, ev + 32, 2);
        // repeats only matter to a box being typed in
        if (repeat && !d1_mods_captured() && !d1_ui_typing()) break;
        d1_prompts_input(0);
        if (!repeat && shortcut_first((u16)sc) && hotkey_press((u16)sc)) break;
        if (d1_ui_open()) {
            d1_ui_key((u16)sc);
            if (!d1_ui_open()) g_blocked = 1;
        } else {
            d1_mods_key((u16)sc, 1, repeat, mod);
            d1_input_note_device(D1_INPUT_DEV_KBM);
        }
        sync_typing();
        break;
    }
    case 0x301: {  // key up: the mods are told (the game reads the keyboard's state)
        u16 mod;
        memcpy(&mod, ev + 32, 2);
        d1_mods_key((u16)*(const u32*)(ev + 24), 0, 0, mod);
        sync_typing();
        break;
    }
    case 0x303: {  // typed text
        const char* typed;
        memcpy(&typed, ev + 24, sizeof typed);
        if (d1_ui_open()) d1_ui_text(typed);
        else d1_mods_text(typed);
        break;
    }
    case 0x400:  // mouse motion
        memcpy(&f0, ev + 28, 4); memcpy(&f1, ev + 32, 4); memcpy(&f2, ev + 36, 4); memcpy(&f3, ev + 40, 4);
        if (d1_ui_open()) {
            float k = point_scale();
            d1_ui_mouse_move(f0 * k, f1 * k);
        } else if (d1_mods_captured()) {
            break;
        } else if (g_modal_ptr_active) {
            float k = point_scale(), nx = 0.5f, ny = 0.5f;
            if (win_pixels_to_game_norm(f0 * k, f1 * k, &nx, &ny)) {
                g_modal_last_nx = nx;
                g_modal_last_ny = ny;
                d1_mouse_modal_set_cursor(nx, ny);
                d1_input_note_device(D1_INPUT_DEV_KBM);
            }
        }
        // d1_mouse_add stamps accepted relative motion here, on the event thread. While Gamepad
        // is active (or on a modal without pointer), wait for mouse_used() (>8 px) so a desk bump
        // never flips glyphs or pops the modal cursor.
        else if (g_focus && g_rel == 1 && d1_mouse_ui_mode() != D1_UI_MODE_MODAL &&
                 d1_input_active_device() != D1_INPUT_DEV_GAMEPAD) d1_mouse_add(f2, f3);
        if (g_focus) mouse_used(f2, f3);
        break;
    case 0x401: case 0x402: {  // mouse button
        int b = ev[24], down = ev[25];
        if (down) d1_prompts_input(0);
        // as a shortcut, the button never reaches the game (its release below clears nothing)
        if (down && (b == 4 || b == 5) && hotkey_press(b == 4 ? D1_BIND_MB4 : D1_BIND_MB5)) break;
        memcpy(&f0, ev + 28, 4); memcpy(&f1, ev + 32, 4);
        if (d1_ui_open()) {
            float k = point_scale();
            d1_ui_mouse_move(f0 * k, f1 * k);
            int ub = b == 1 ? 0 : b == 3 ? 1 : b == 2 ? 2 : b == 4 ? 3 : b == 5 ? 4 : -1;
            d1_ui_mouse_button(ub, down);
        } else if (d1_mods_captured()) {
            if (down) break;
        } else if (g_modal_ptr_active && b == 1 && down) {
            float k = point_scale(), nx = 0.5f, ny = 0.5f;
            if (win_pixels_to_game_norm(f0 * k, f1 * k, &nx, &ny)) {
                g_modal_last_nx = nx;
                g_modal_last_ny = ny;
                d1_mouse_modal_set_cursor(nx, ny);
            }
            u32 hit = d1_mouse_modal_hit_button();
            if (hit) {
                g_modal_click_btn = hit;
                g_modal_click_until = ms_now() + 90;
                g_lmb_consume = 1; // never let this click bleed into the underlying menu when modal closes
                d1_input_note_device(D1_INPUT_DEV_KBM);
            }
        }
        if (b >= 1 && b <= 5) {
            u32 bit = 1u << (b - 1);
            if (down && g_focus && !d1_ui_open()) { g_mb |= bit; d1_input_note_device(D1_INPUT_DEV_KBM); }
            else if (!down) {
                g_mb &= ~bit;
                if (b == 1) g_lmb_consume = 0;
            }
        }
        break;
    }
    case 0x403:  // wheel
        memcpy(&f1, ev + 28, 4);
        if (d1_ui_open()) d1_ui_wheel(f1);
        else if (g_focus && f1 != 0 && !d1_mods_wheel(f1) && g_set.mouse) {
            D1MouseUiMode m = d1_mouse_ui_mode();
            if (m == D1_UI_MODE_CURSOR) {
                g_wheel_btn = (f1 > 0.0f) ? B_UP : B_DOWN;
                g_wheel_until = ms_now() + 90;
                d1_prompts_input(0);
                d1_input_note_device(D1_INPUT_DEV_KBM);
            } else if (m == D1_UI_MODE_NONE) {
                u64 wnow = ms_now();
                if ((f1 > 0.0f && g_wheel_accum < 0.0f) || (f1 < 0.0f && g_wheel_accum > 0.0f) ||
                    (g_wheel_accum_ms && wnow - g_wheel_accum_ms > 250))
                    g_wheel_accum = 0.0f;
                g_wheel_accum += f1;
                g_wheel_accum_ms = wnow;
                u32 steps = 0;
                int dir = 0;
                while (g_wheel_accum >= 0.99f && steps < 4) { g_wheel_accum -= 1.0f; steps++; dir = 1; }
                while (g_wheel_accum <= -0.99f && steps < 4) { g_wheel_accum += 1.0f; steps++; dir = -1; }
                if (g_wheel_accum > 4.0f || g_wheel_accum < -4.0f) g_wheel_accum = 0.0f;
                if (steps > 0) {
                    queue_wheel_bind(dir > 0 ? D1_BIND_MWU : D1_BIND_MWD, steps);
                    d1_prompts_input(0);
                    d1_input_note_device(D1_INPUT_DEV_KBM);
                }
            }
        }
        break;
    case 0x20E: g_focus = 1; d1_mods_focus(1); break;
    case 0x20F:  // focus loss takes effect before the next event, not just at the next poll
        g_focus = 0; g_mb = 0; g_kbm_held = 0; g_kbm_want_switch = 0; g_wheel_until = 0; g_gp_wheel_until = 0; g_wheel_accum = 0.0f; g_kbm_tap_flush_seq++; g_esc_mode = 0; g_menu_lock_stale = 1; g_menu_hide_stale = 1; g_menu_dismantle_stale = 1; g_menu_compare_stale = 1; d1_mods_focus(0); sync_typing(); break;
    }
}

// Raw mouse (relative mode) in gameplay and cursor menus; free visible Destiny-2 pointer in modal
// popups (so the cursor floats above the popup and Confirm/Cancel buttons are clickable) and F10.
static void update_relative(void) {
    if (!window) return;
    int ui_open = d1_ui_open();
    D1MouseUiMode mode = d1_mouse_ui_mode();
    int modal_ptr = g_set.mouse && g_focus && !ui_open && (mode == D1_UI_MODE_MODAL) &&
                    (d1_input_active_device() != D1_INPUT_DEV_GAMEPAD);
    int want = g_set.mouse && g_focus && !ui_open && !modal_ptr;

    if (modal_ptr && !g_modal_ptr_active) {
        // Entering a modal popup: warp the pointer to the background menu cursor's last position
        // before disabling relative mode so the cursor never jumps.
        float nx = 0.5f, ny = 0.5f;
        d1_mouse_cursor_norm(&nx, &ny);
        g_modal_last_nx = nx;
        g_modal_last_ny = ny;
        d1_mouse_modal_set_cursor(nx, ny);
        u32 W = 0, H = 0;
        if (pSDL_WarpMouseInWindow && d1_input_window_pixels(&W, &H) == 0 && W && H) {
            float x0, y0, dw, dh;
            fit_16_9((int)W, (int)H, &x0, &y0, &dw, &dh);
            float k = point_scale();
            if (k <= 0.0f) k = 1.0f;
            pSDL_WarpMouseInWindow(window, (x0 + nx * dw) / k, (y0 + ny * dh) / k);
        }
        if (!g_d2_cursor) g_d2_cursor = make_d2_cursor();
        if (g_d2_cursor && pSDL_SetCursor) pSDL_SetCursor(g_d2_cursor);
        g_modal_ptr_active = 1;
    } else if (!modal_ptr && g_modal_ptr_active) {
        if (pSDL_SetCursor && pSDL_GetDefaultCursor) pSDL_SetCursor(pSDL_GetDefaultCursor());
        if (!ui_open && mode == D1_UI_MODE_CURSOR)
            d1_mouse_sync_cursor_norm(g_modal_last_nx, g_modal_last_ny);
        if (g_mb & 1) g_lmb_consume = 1;
        g_modal_ptr_active = 0;
        g_modal_click_btn = 0;
        g_modal_click_until = 0;
    }

    if (want == g_rel) return;
    if (!pSDL_SetWindowRelativeMouseMode(window, want)) return;
    g_rel = want;
    if (!want) {
        g_mb = 0;
        d1_mouse_focus_lost();
    }
}

static void text(float x, float y, const char* str) {
    if (pSDL_RenderDebugText) pSDL_RenderDebugText(renderer, x, y, str);
}

static void draw_info(const PadState* s) {
    pSDL_SetRenderDrawColor(renderer, 24, 28, 48, 255);
    pSDL_RenderClear(renderer);
    // a red bar across the top; it turns green while any button is held, so input is visible
    // even if text drawing fails
    float bar[4] = {0, 0, 1280, 8};
    if (s->buttons) pSDL_SetRenderDrawColor(renderer, 60, 200, 80, 255);
    else pSDL_SetRenderDrawColor(renderer, 200, 50, 50, 255);
    pSDL_RenderFillRect(renderer, bar);
    pSDL_SetRenderScale(renderer, 2.0f, 2.0f);
    pSDL_SetRenderDrawColor(renderer, 230, 60, 60, 255);
    text(8, 8, "DESTINY - d1native (no renderer yet: the game runs, nothing is drawn)");
    pSDL_SetRenderDrawColor(renderer, 220, 220, 220, 255);
    static char status[400];
    static int n;
    if (n++ % 30 == 0) snprintf(status, sizeof status, "%s", d1_status_line() + strlen("Destiny (d1native) | "));
    text(8, 24, status);
    char buf[200];
    snprintf(buf, sizeof buf, "pad: buttons %06x  L(%3u,%3u)  R(%3u,%3u)  L2 %3u  R2 %3u  %s%s", s->buttons,
             s->lx, s->ly, s->rx, s->ry, s->l2, s->r2, pad ? "[gamepad] " : "", g_rel == 1 ? "[mouse]" : "");
    text(8, 36, buf);
    pSDL_SetRenderScale(renderer, 1.0f, 1.0f);
    pSDL_SetRenderDrawColor(renderer, 150, 200, 150, 255);
    text(16, 110, "recent log:");
    pSDL_SetRenderDrawColor(renderer, 200, 200, 200, 255);
    for (int i = 0; i < D1_LOG_RING; i++) {
        const char* l = d1_log_recent(i);
        if (l && l[0]) text(16, 126 + i * 12, l);
    }
    if (!pSDL_RenderPresent(renderer)) {
        static int warned;
        if (!warned++) d1_log("[input] SDL_RenderPresent failed: %s", pSDL_GetError());
    }
}

const char* const* d1_window_vk_extensions(u32* n) {
    return pSDL_Vulkan_GetInstanceExtensions ? pSDL_Vulkan_GetInstanceExtensions(n) : NULL;
}
int d1_window_vk_surface(void* instance, void* surface_out) {
    if (!pSDL_Vulkan_CreateSurface || !pSDL_Vulkan_CreateSurface(window, instance, NULL, surface_out)) {
        d1_log("[input] SDL_Vulkan_CreateSurface failed: %s", pSDL_GetError());
        return -1;
    }
    return 0;
}

void d1_error_box(const char* text) {
#ifdef _WIN32
    d1w_error_box(text);
#else
    bool (*box)(u32, const char*, const char*, void*) = sdl ? dlsym(sdl, "SDL_ShowSimpleMessageBox") : NULL;
    const char* quiet = getenv("D1_NO_ERROR_BOX");  // unattended runs: nobody to close it
    if ((quiet && !strcmp(quiet, "1")) || !box || !box(0x10 /* SDL_MESSAGEBOX_ERROR */, "Destiny", text, NULL)) d1_log("[input] no error box: %s", text);
#endif
}

// Before the game starts: without SDL3 it would run on with no window and no input, and a launcher would wait for that window forever.
void d1_input_check(void) {
    if (getenv("D1_NO_WINDOW") || load_sdl()) return;
#ifdef _WIN32
    d1_log("[input] SDL3.dll is missing, too old or could not be loaded: no window, so the game does not start");
    d1w_error_box("Destiny cannot open its window: SDL3.dll is missing, too old or could not be loaded.\n\n"
                  "Put the 64-bit SDL3.dll in the same folder as the game's program and start it again.");
#else
    d1_log("[input] SDL3 is missing or too old (install SDL3, e.g. sudo dnf install SDL3): no window, so the game does not start "
           "(D1_NO_WINDOW=1 runs without one)");
#endif
    d1_exit_summary(1);
}

// Runs on the main thread until the game exits or the window is closed.
// Returns 0 if no window could be made (the caller then just waits for the game).
int d1_input_loop(volatile int* game_running) {
    if (getenv("D1_NO_WINDOW")) return 0;
    if (!load_sdl()) return 0;
    if (!pSDL_Init(0x20 | 0x2000 | 0x4000)) {
        d1_log("[input] SDL_Init failed: %s; running without input", pSDL_GetError());
        return 0;
    }
    int use_vk = d1_vk_enabled() && pSDL_Vulkan_CreateSurface;
    // 0x20 resizable, 0x10000000 Vulkan, 0x1 fullscreen (asked for at creation: Wayland ignores a
    // switch before the window is first shown)
    int want_fs = g_set.fullscreen > 0;  // settings.ini, or the launcher's D1_FULLSCREEN / D1N_FULLSCREEN (settings.c)
    d1_log("[input] fullscreen setting: %d", want_fs);
    window = pSDL_CreateWindow(use_vk ? "Destiny (d1native)" : "Destiny (d1native) - no renderer", 1280, 720,
                               0x20 | 0x2000ull /* high pixel density: the real pixels with display scaling */ | (use_vk ? 0x10000000ull : 0) | (want_fs ? 0x1ull : 0));
    if (window && want_fs) { fullscreen = 1; d1_log("[input] starting in fullscreen"); }
    if (!window) {
        d1_log("[input] could not create a window: %s", pSDL_GetError());
        return 0;
    }
    d1_log("[input] SDL video driver: %s", pSDL_GetCurrentVideoDriver());
    // With Vulkan, our renderer owns the window. Otherwise (D1_GPU=null) draw an info screen:
    // Wayland only shows a window once something has been drawn into it.
    // D1_RENDER_DRIVER=software / opengl / vulkan picks the SDL renderer for the info screen.
    if (use_vk) {
        if (d1_vk_init(window) == 0) goto shown;
        d1_log("[input] Vulkan failed (see the [vk] lines above); showing the info screen instead");
    }
    if (getenv("D1_RENDER_DRIVER")) pSDL_SetHint("SDL_RENDER_DRIVER", getenv("D1_RENDER_DRIVER"));
    renderer = pSDL_CreateRenderer(window, NULL);
    if (!renderer) {
        d1_log("[input] default SDL renderer failed (%s), trying software", pSDL_GetError());
        pSDL_SetHint("SDL_RENDER_DRIVER", "software");
        renderer = pSDL_CreateRenderer(window, NULL);
    }
    if (renderer) d1_log("[input] SDL renderer: %s", pSDL_GetRendererName(renderer));
    else d1_log("[input] no SDL renderer (%s); the window will not show", pSDL_GetError());
shown:
    pSDL_ShowWindow(window);
    pSDL_RaiseWindow(window);
    d1_mods_start();

    d1_log("[input] window open. Default keys (F10 > Controls changes them): F10 settings (keys, mouse, frame rate, FSR, field of view, volume), "
           "WASD move, mouse look, Space jump, Shift sprint, Ctrl crouch, R reload / E interact, C melee, Q grenade, "
           "F super, 1/2/wheel switch weapon, 3 heavy, Tab Ghost, O orbit, F1/I or Esc character screen, F11 fullscreen, F12 screenshot");
    u8 ev[128];
    while (*game_running) {
        while (pSDL_PollEvent(ev)) {
            u32 type = *(u32*)ev;
            if (type == 0x100 || type == 0x210) { // quit / window close
                d1_log("[input] window closed");
                d1_mods_stop();
                d1_exit_summary(0);
            }
            handle_event(ev);
        }
        if (d1_ui_exit_requested()) { d1_log("[input] exit from the F10 panel"); d1_mods_stop(); d1_exit_summary(0); }
        sync_typing();  // a mod can take or give back the keyboard from the drawing thread
        if (d1_ui_take_fullscreen_request()) set_fullscreen(!fullscreen);
        {
            char url[256];
            if (d1_ui_take_url(url, sizeof url)) items_open();
        }
        d1_ui_note_fullscreen(fullscreen);
        update_relative();
        u64 now = ms_now();
        static u64 last_cvars_ms;
        if (now - last_cvars_ms >= 500) {
            last_cvars_ms = now;
            d1_cvars_poll_reload();
        }
        PadState s = {0, 0x80, 0x80, 0x80, 0x80, 0, 0};
        D1KbmGameplayState kbm = {0};
        poll_kbm(&kbm, &s);
        u32 kb = s.buttons;
        poll_pad(&s);
        send_rumble();
        static int seen_kb, seen_pad;
        if ((kb || kbm.actions || kbm.move_fb != 0.0f || kbm.move_lr != 0.0f) && !seen_kb++)
            d1_log("[input] first keyboard/mouse input reached the game (ui %06x, gp %05x)", kb, kbm.actions);
        if ((s.buttons & ~kb) && !seen_pad++) d1_log("[input] first gamepad input reached the game (buttons %06x)", s.buttons);
        {   // button presses and releases, with how long each was held (up to 400 lines)
            static u32 prev; static u64 down_at[32]; static int nlog;
            u32 ch = s.buttons ^ prev;
            if (ch && nlog < 400) {
                for (int b = 0; b < 32; b++) {
                    if (!((ch >> b) & 1)) continue;
                    if (s.buttons >> b & 1) { down_at[b] = now; d1_log("[input] button %06x down", 1u << b); if ((1u << b) == 0x4000) d1_hle_trace_mark("X press"); }
                    else d1_log("[input] button %06x up after %lu ms", 1u << b, (unsigned long)(now - down_at[b]));
                    nlog++;
                }
            }
            prev = s.buttons;
        }
        pthread_mutex_lock(&in_lock);
        cur = s;
        cur_kbm = kbm;
        pthread_mutex_unlock(&in_lock);
        static int tick;
        ++tick;
        if (renderer && tick % 8 == 0) {
            draw_info(&s);
            static int frames;
            if (++frames == 1 || frames == 120)
                d1_log("[input] info screen frame %d presented", frames);
        }
        // with interpolation, mouse motion is taken as it arrives
        if (d1_interp_enabled() && pSDL_WaitEventTimeout) pSDL_WaitEventTimeout(NULL, 1);
        else usleep(4000);
    }
    return 1;
}

