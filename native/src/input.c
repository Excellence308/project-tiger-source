// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: window + input through SDL3, loaded at runtime (no build dependency).
// The window stays black until there is a renderer; it exists to receive keyboard/mouse input.
// A gamepad works without the window having focus.
#define _GNU_SOURCE
#include <dlfcn.h>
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
#include "settings.h"
#include "ui.h"
#include "d1pacer.h"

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

void d1_input_get(PadState* out) {
    pthread_mutex_lock(&in_lock);
    *out = cur;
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
static void (*pSDL_free)(void*);
static const char* (*pSDL_GetError)(void);
static const char* (*pSDL_GetGamepadName)(void*);
static u32 (*pSDL_GetRelativeMouseState)(float*, float*);
static bool (*pSDL_SetWindowRelativeMouseMode)(void*, bool);
static bool (*pSDL_SetWindowTitle)(void*, const char*);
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
static int local_url_port(const char* e);
static bool (*pSDL_OpenURL)(const char*);
static int fullscreen;
#ifdef __linux__
// SDL3 is loaded dynamically. Read the public SDL_DisplayMode prefix on
// the SDL thread and publish only the period to the VideoOut thread.
typedef struct {
    u32 display_id, format;
    int w, h;
    float density, refresh_rate;
} DisplayModePrefix;
static u64 (*pSDL_GetWindowFlags)(void*);
static u32 (*pSDL_GetDisplayForWindow)(void*);
static const void* (*pSDL_GetCurrentDisplayMode)(u32);
static u64 scanout_period;
u64 d1_input_scanout_period(void) { return __atomic_load_n(&scanout_period, __ATOMIC_RELAXED); }

static void update_scanout_period(int starting_fullscreen) {
    if (!pSDL_GetWindowFlags || !pSDL_GetDisplayForWindow || !pSDL_GetCurrentDisplayMode) return;
    // Query actual window state: a compositor shortcut can change it
    // independently of our F11 request. SDL3 flags are part of its ABI.
    const u64 flags = pSDL_GetWindowFlags(window);
    // On Wayland the first buffer commit can precede the fullscreen
    // configure. Use the request for that one commit, then follow SDL.
    int full = starting_fullscreen || (flags & 0x1), focused = !!(flags & 0x200);
    if (!full) {
        if (d1_input_scanout_period()) {
            __atomic_store_n(&scanout_period, 0, __ATOMIC_RELAXED);
            d1_log("[input] Wayland scanout pacing off (windowed)");
        }
        return;
    }
    u32 id = pSDL_GetDisplayForWindow(window);
    const void* mode = id ? pSDL_GetCurrentDisplayMode(id) : NULL;
    DisplayModePrefix m;
    if (!mode) return;
    memcpy(&m, mode, sizeof m);
    u64 ns = scanout_period_ns(m.refresh_rate, full, focused);
    if (ns == d1_input_scanout_period()) return;
    __atomic_store_n(&scanout_period, ns, __ATOMIC_RELAXED);
    d1_log("[input] Wayland scanout pacing: %s fullscreen, %.3f Hz output, %lu ns fallback for >2 images",
           focused ? "focused" : "unfocused", m.refresh_rate, ns);
}
#endif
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
        d1_log("[input] %s", on ? "fullscreen (F11 for a window)" : "windowed");
    } else d1_log("[input] fullscreen change failed: %s", pSDL_GetError());
}

static int load_sdl(void) {
    const char* names[] = {"libSDL3.so.0", "libSDL3.so", NULL};
    for (int i = 0; names[i] && !sdl; i++) sdl = dlopen(names[i], RTLD_NOW);
    if (!sdl) return 0;
#define SYM(n) if (!(p##n = dlsym(sdl, #n))) { d1_log("[input] SDL3 is missing %s", #n); return 0; }
    SYM(SDL_Init) SYM(SDL_CreateWindow) SYM(SDL_PollEvent) SYM(SDL_GetKeyboardState) SYM(SDL_GetGamepads)
    SYM(SDL_OpenGamepad) SYM(SDL_GetGamepadButton) SYM(SDL_GetGamepadAxis) SYM(SDL_GamepadConnected)
    SYM(SDL_CloseGamepad) SYM(SDL_free) SYM(SDL_GetError) SYM(SDL_GetGamepadName)
    SYM(SDL_GetRelativeMouseState) SYM(SDL_SetWindowRelativeMouseMode) SYM(SDL_SetWindowTitle)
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
    pSDL_OpenURL = dlsym(sdl, "SDL_OpenURL");
    pSDL_WaitEventTimeout = dlsym(sdl, "SDL_WaitEventTimeout");
    {
        const char* iu = getenv("D1_ITEMS_URL");
        if (local_url_port(iu)) d1_log("[ui] item manager: Our servers' relay on 127.0.0.1:%d (F10 > Tester)", local_url_port(iu));
    }
    if (!pSDL_RenderDebugText) d1_log("[input] this SDL3 has no SDL_RenderDebugText (needs 3.2+): the info screen will have no text");
    return 1;
}

static u8 axis8(s16 v) { int r = (v + 32768) >> 8; return r < 0 ? 0 : r > 255 ? 255 : (u8)r; }
static u8 trig8(s16 v) { int r = v >> 7; return r < 0 ? 0 : r > 255 ? 255 : (u8)r; }

static void poll_pad(PadState* s) {
    if (pad && !pSDL_GamepadConnected(pad)) {
        d1_log("[input] gamepad disconnected");
        pSDL_CloseGamepad(pad);
        pad = NULL;
    }
    if (!pad) {
        static time_t last;
        time_t now = time(NULL);
        if (now == last) return;
        last = now;
        int n = 0;
        u32* ids = pSDL_GetGamepads(&n);
        if (ids && n > 0) {
            pad = pSDL_OpenGamepad(ids[0]);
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
    for (unsigned i = 0; i < sizeof map / sizeof *map; i++)
        if (pSDL_GetGamepadButton(pad, map[i].sdl)) s->buttons |= map[i].ps;
    // merged with the keyboard and mouse: each stick and trigger takes whichever is pushed further
    // (a connected pad at rest used to overwrite WASD and the mouse's fire and aim)
#define STICK(f, a) { u8 v = axis8(pSDL_GetGamepadAxis(pad, a)); if (abs((int)v - 128) > abs((int)s->f - 128)) s->f = v; }
    STICK(lx, 0) STICK(ly, 1) STICK(rx, 2) STICK(ry, 3)
#undef STICK
    u8 l2 = trig8(pSDL_GetGamepadAxis(pad, 4)), r2 = trig8(pSDL_GetGamepadAxis(pad, 5));
    if (l2 > s->l2) s->l2 = l2;
    if (r2 > s->r2) s->r2 = r2;
}

// Keyboard and mouse (settings.c has the layout; d1mouse.c feeds the mouse to the game's own look
// and menu cursor). Mouse buttons follow the game's state: in menus left = cross (confirm) and
// right = circle (back); in play left = R2 (fire), right = L2 (aim), middle = R3, Mouse 4 = square,
// Mouse 5 = circle, the wheel taps triangle (switch weapon). Esc: circle in menus, else Options.
static int g_focus = 1, g_rel = -1;
static u32 g_mb;           // mouse buttons held: bit 0 left, 1 middle, 2 right, 3 X1, 4 X2
static u64 g_wheel_until;  // a wheel step taps triangle until then
static int g_blocked;      // keys held when the panel closed: ignored until all are released

static u64 ms_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u64)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void poll_keyboard(PadState* s) {
    int n = 0;
    const bool* k = pSDL_GetKeyboardState(&n);
    if (!k || n < 230) return;
    // F12 captures the next frame's GPU work; F11 fullscreen on and off
    static bool f12_was, fs_was;
    if (k[69] && !f12_was) d1_capture_request();
    f12_was = k[69];
    if (k[68] && !fs_was) set_fullscreen(!fullscreen);
    fs_was = k[68];
    if (d1_ui_open() || !g_focus) return;
    // a fireteam invitation in the corner: hold Y to join, N to ignore (the keys don't reach the game meanwhile)
    static bool n_was;
    int took_y = d1_ui_invite_key('y', k[28]);
    int took_n = k[17] && !n_was && d1_ui_invite_key('n', 1);
    n_was = k[17];
    d1_ui_invite_poll();
    if (took_y || took_n) return;
    if (g_blocked) {
        int any = k[41];
        for (int a = 0; a < D1_NACT && !any; a++)
            for (int j = 0; j < 2; j++) any |= g_set.keys[a][j] && g_set.keys[a][j] < n && k[g_set.keys[a][j]];
        if (any) return;
        g_blocked = 0;
    }
    int menu = d1_mouse_menu();
    for (int a = 0; a < D1_NACT; a++) {
        const D1Action* ac = &d1_actions[a];
        u16 k0 = g_set.keys[a][0], k1 = g_set.keys[a][1];
        if (!((k0 && k0 < n && k[k0]) || (k1 && k1 < n && k[k1]))) continue;
        s->buttons |= ac->buttons;
        u8 v = ac->dir < 0 ? 0 : 255;
        if (ac->axis == AX_LX) s->lx = v;
        else if (ac->axis == AX_LY) s->ly = v;
        else if (ac->axis == AX_RX) s->rx = v;
        else if (ac->axis == AX_RY) s->ry = v;
    }
    if (k[41]) s->buttons |= menu ? B_CIRCLE : B_OPTIONS;  // Esc
    if (g_set.mouse) {
        if (menu) {
            if (g_mb & 1) s->buttons |= B_CROSS;
            if (g_mb & 4) s->buttons |= B_CIRCLE;
        } else {
            if (g_mb & 1) s->buttons |= B_R2;
            if (g_mb & 4) s->buttons |= B_L2;
            if (g_mb & 2) s->buttons |= B_R3;
            if (g_mb & 8) s->buttons |= B_SQUARE;
            if (g_mb & 16) s->buttons |= B_CIRCLE;
            if (ms_now() < g_wheel_until) s->buttons |= B_TRIANGLE;
        }
    }
    if (s->buttons & B_L2) s->l2 = 255;
    if (s->buttons & B_R2) s->r2 = 255;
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

static void handle_event(const u8* ev) {
    u32 type = *(const u32*)ev;
    float f0, f1, f2, f3;
#ifdef __linux__
    // Window resize, display, focus and fullscreen events. SDL has already
    // updated its window flags when delivering these on the event thread.
    if (type >= 0x202 && type <= 0x218) update_scanout_period(0);
#endif
    switch (type) {
    case 0x300: {  // key down
        u32 sc = *(const u32*)(ev + 24);
        int repeat = ev[37];
        if (repeat) break;
        if (sc == 67) {  // F10: the settings panel
            int was = d1_ui_open();
            d1_ui_toggle();
            if (was) g_blocked = 1;
            d1_log("[ui] F10 panel %s", was ? "closed" : "open");
        } else if (d1_ui_open()) {
            d1_ui_key((u16)sc);
            if (!d1_ui_open()) g_blocked = 1;
        } else if (sc == 58) {  // F1: teleport forward (testing; F10 > Tester sets the distance)
            char st[128];
            d1_teleport(d1_ui_teleport_distance(), st, sizeof st);
            d1_ui_teleport_status(st);
        }
        break;
    }
    case 0x400:  // mouse motion
        memcpy(&f0, ev + 28, 4); memcpy(&f1, ev + 32, 4); memcpy(&f2, ev + 36, 4); memcpy(&f3, ev + 40, 4);
        if (d1_ui_open()) { float k = point_scale(); d1_ui_mouse_move(f0 * k, f1 * k); }
        // d1_mouse_add stamps accepted relative motion here, on the event thread.
        else if (g_rel == 1) d1_mouse_add(f2, f3);
        break;
    case 0x401: case 0x402: {  // mouse button
        int b = ev[24], down = ev[25];
        memcpy(&f0, ev + 28, 4); memcpy(&f1, ev + 32, 4);
        if (d1_ui_open()) {
            float k = point_scale();
            d1_ui_mouse_move(f0 * k, f1 * k);
            d1_ui_mouse_button(b == 1 ? 0 : b == 3 ? 1 : b == 2 ? 2 : -1, down);
        }
        if (b >= 1 && b <= 5) {
            u32 bit = 1u << (b - 1);
            if (down && !d1_ui_open()) g_mb |= bit;
            else if (!down) g_mb &= ~bit;
        }
        break;
    }
    case 0x403:  // wheel
        memcpy(&f1, ev + 28, 4);
        if (d1_ui_open()) d1_ui_wheel(f1);
        else if (f1 != 0 && g_set.mouse) g_wheel_until = ms_now() + 90;
        break;
    case 0x20E: g_focus = 1; break;
    case 0x20F: g_focus = 0; g_mb = 0; break;
    }
}

// raw mouse (relative mode) while the game has focus and the panel is closed
static void update_relative(void) {
    int want = g_set.mouse && g_focus && !d1_ui_open();
    if (want == g_rel || !window) return;
    if (!pSDL_SetWindowRelativeMouseMode(window, want)) return;
    g_rel = want;
    if (!want) {
        g_mb = 0;
        d1_mouse_reset_timing();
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

// SDL's driver list only falls back during video init. Once a Vulkan window or
// surface has been attempted, switching backends needs a fresh process.
static void suggest_x11(const char* driver) {
    const char* display = getenv("DISPLAY");
    if (driver && !strcmp(driver, "wayland") && display && *display)
        d1_log("[input] To try XWayland, restart with SDL_VIDEO_DRIVER=x11");
}

// Runs on the main thread until the game exits or the window is closed.
// Returns 0 if no window could be made (the caller then just waits for the game).
int d1_input_loop(volatile int* game_running) {
    if (getenv("D1_NO_WINDOW")) return 0;
    if (!load_sdl()) {
        d1_log("[input] SDL3 not found (install SDL3: sudo dnf install SDL3); running without input");
        return 0;
    }
    // Give the compositor a stable identity independent of the window title.
    // Let SDL honor the user's SDL_VIDEO_DRIVER list (or legacy SDL_VIDEODRIVER).
    pSDL_SetHint("SDL_APP_ID", "d1native");
    if (!pSDL_Init(0x20 | 0x2000 | 0x4000)) {
        d1_log("[input] SDL_Init failed: %s; running without input", pSDL_GetError());
        return 0;
    }
    const char* driver = pSDL_GetCurrentVideoDriver();
    d1_log("[input] SDL video driver: %s", driver ? driver : "unknown");
    int use_vk = d1_vk_enabled() && pSDL_Vulkan_CreateSurface;
    // 0x20 resizable, 0x10000000 Vulkan, 0x1 fullscreen (asked for at creation: Wayland ignores a
    // switch before the window is first shown)
    // D1_FULLSCREEN (or D1N_FULLSCREEN, in case a launcher uses the first for itself): 1/true/yes/on
    const char* fse = getenv("D1N_FULLSCREEN");
    if (!fse || !*fse) fse = getenv("D1_FULLSCREEN");
    // anything but 0/false/no/off/windowed means fullscreen (the Project Tiger launcher sets "borderless")
    int want_fs = fse && *fse && strcmp(fse, "0") && strcasecmp(fse, "false") && strcasecmp(fse, "no") && strcasecmp(fse, "off") &&
                  strcasecmp(fse, "windowed");
    if (g_set.fullscreen >= 0) want_fs = g_set.fullscreen;
    d1_log("[input] fullscreen setting: %d (%s)", want_fs, g_set.fullscreen >= 0 ? "settings.ini" : "launcher default");
    window = pSDL_CreateWindow(use_vk ? "Destiny (d1native)" : "Destiny (d1native) - no renderer", 1280, 720,
                               0x20 | 0x2000ull /* high pixel density: the real pixels with display scaling */ | (use_vk ? 0x10000000ull : 0) | (want_fs ? 0x1ull : 0));
    if (window && want_fs) { fullscreen = 1; d1_log("[input] starting in fullscreen (F11 for a window)"); }
    if (!window) {
        d1_log("[input] could not create a window: %s", pSDL_GetError());
        suggest_x11(driver);
        return 0;
    }
    int sync_fullscreen = 0;
#ifdef __linux__
    if (use_vk && driver && !strcmp(driver, "wayland")) {
        // Wayland fullscreen requests are asynchronous. Let SDL process
        // the initial configure before creating the Vulkan swapchain.
        bool (*sync_window)(void*) = dlsym(sdl, "SDL_SyncWindow");
        if (want_fs && sync_window) {
            sync_fullscreen = sync_window(window);
            if (!sync_fullscreen) d1_log("[input] fullscreen sync: %s", pSDL_GetError());
        }
        const char* pace = getenv("D1_SCANOUT_PACE");
        if (pace && !strcmp(pace, "1")) {
            pSDL_GetWindowFlags = dlsym(sdl, "SDL_GetWindowFlags");
            pSDL_GetDisplayForWindow = dlsym(sdl, "SDL_GetDisplayForWindow");
            pSDL_GetCurrentDisplayMode = dlsym(sdl, "SDL_GetCurrentDisplayMode");
            update_scanout_period(want_fs);
        }
        // Request relative mode before mapping. SDL applies it only while
        // focused, avoiding a visible cursor on the first fullscreen frame.
        if (want_fs && g_set.mouse && !d1_ui_open() && pSDL_SetWindowRelativeMouseMode(window, true))
            g_rel = 1;
    }
#endif
    // With Vulkan, our renderer owns the window. Otherwise (D1_GPU=null) draw an info screen:
    // Wayland only shows a window once something has been drawn into it.
    // D1_RENDER_DRIVER=software / opengl / vulkan picks the SDL renderer for the info screen.
    if (use_vk) {
        if (d1_vk_init(window) == 0) goto shown;
        d1_log("[input] Vulkan failed (see the [vk] lines above); showing the info screen instead");
        suggest_x11(driver);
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
    // SDL_CreateWindow already shows this window. Avoid a second activation
    // request while the compositor is mapping the first fullscreen image.
    if (!sync_fullscreen) {
        pSDL_ShowWindow(window);
        pSDL_RaiseWindow(window);
    }

    d1_log("[input] window open. F10: settings (keys, mouse, frame rate, FSR, field of view, volume). "
           "WASD move, mouse look, Space jump, Shift sprint, Ctrl crouch, R reload / E interact, C melee, Q grenade, "
           "F super, 1/2/wheel switch weapon, 3 heavy, Tab Ghost, I or Esc character screen, F11 fullscreen, F12 capture");
    u8 ev[128];
    u64 last_pad_ms = 0, last_title_ms = 0, last_info_ms = 0;
    while (*game_running) {
        int had_non_motion = 0;
        if (pSDL_WaitEventTimeout) {
            if (pSDL_WaitEventTimeout(ev, 1)) {
                do {
                    u32 type = *(u32*)ev;
                    if (type == 0x100 || type == 0x210) { // quit / window close
                        d1_log("[input] window closed");
                        d1_exit_summary(0);
                    }
                    if (type != 0x400) had_non_motion = 1;
                    handle_event(ev);
                } while (pSDL_PollEvent(ev));
            }
        } else {
            while (pSDL_PollEvent(ev)) {
                u32 type = *(u32*)ev;
                if (type == 0x100 || type == 0x210) { // quit / window close
                    d1_log("[input] window closed");
                    d1_exit_summary(0);
                }
                if (type != 0x400) had_non_motion = 1;
                handle_event(ev);
            }
        }
        if (d1_ui_exit_requested()) { d1_log("[input] exit from the F10 panel"); d1_exit_summary(0); }
        if (d1_ui_take_fullscreen_request()) set_fullscreen(!fullscreen);
        {
            char url[256];
            if (d1_ui_take_url(url, sizeof url)) items_open();
        }
        d1_ui_note_fullscreen(fullscreen);
        update_relative();
        u64 now = ms_now();
        if (had_non_motion || now - last_pad_ms >= 2) {
            last_pad_ms = now;
            PadState s = {0, 0x80, 0x80, 0x80, 0x80, 0, 0};
            poll_keyboard(&s);
            u32 kb = s.buttons;
            poll_pad(&s);
            static int seen_kb, seen_pad;
            if (kb && !seen_kb++) d1_log("[input] first keyboard input reached the game (buttons %06x)", kb);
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
            pthread_mutex_unlock(&in_lock);
            if (renderer && now - last_info_ms >= 32) {
                last_info_ms = now;
                draw_info(&s);
                static int frames;
                if (++frames == 1 || frames == 120)
                    d1_log("[input] info screen frame %d presented", frames);
            }
        }
        if (now - last_title_ms >= 1000) {
            last_title_ms = now;
#ifdef __linux__
            update_scanout_period(0);  // Follow output moves and refresh changes.
#endif
            pSDL_SetWindowTitle(window, d1_status_line());
        }
        if (!pSDL_WaitEventTimeout) usleep(1000);
    }
    return 1;
}

