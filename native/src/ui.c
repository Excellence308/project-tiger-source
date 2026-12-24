// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: the F10 panel and the stats overlay. Drawn on the CPU into the picture's own pixel
// format and copied into the window's image after the game's picture (vk.c), so they need no
// shaders. Text comes from a system font (fontconfig's sans-serif; Segoe UI on Windows) through stb_truetype.
//
// Tabs: Video (frame rate, frame-rate guard, FSR and its sharpness, field of view, fullscreen),
// Mouse (look sensitivity, aim multiplier, menu cursor speed, invert), Audio (volume), Controls
// (each action's keys: click and press a key, right-click to clear) and Overlay (stats). Every
// change applies at once and is saved to settings.ini.
#define _GNU_SOURCE
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "d1.h"
#include "settings.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../third_party/stb_truetype.h"
#pragma GCC diagnostic pop

// ---- shared state (input thread writes, present thread draws) ----
static pthread_mutex_t g_um = PTHREAD_MUTEX_INITIALIZER;
static int g_open;
static float g_mx = -1, g_my = -1, g_wheel;
static int g_down[3], g_pressed[3];  // left, right, middle: held, pressed since the last frame
static int g_wait_bind = -1;         // action * 2 + slot waiting for a key
static int g_fs_request, g_fullscreen;
static int g_exit_armed, g_exit_request;
static int g_tab;
static float g_scroll;
static u32 g_active;              // the widget a drag belongs to
static int g_dirty;

// Called with g_um held. Only an active slider drag defers a write.
static void save_changes(void) {
    if (g_dirty) d1_settings_save();
    g_dirty = 0;
}
static void close_panel(void) {
    g_open = 0;
    g_active = 0;
    memset(g_down, 0, sizeof g_down);
    memset(g_pressed, 0, sizeof g_pressed);
    save_changes();
}

int d1_ui_open(void) { return __atomic_load_n(&g_open, __ATOMIC_RELAXED); }
void d1_ui_toggle(void) {
    pthread_mutex_lock(&g_um);
    if (g_open) close_panel();
    else g_open = 1;
    g_wait_bind = -1;
    g_exit_armed = 0;
    pthread_mutex_unlock(&g_um);
}
void d1_ui_mouse_move(float x, float y) {
    pthread_mutex_lock(&g_um);
    g_mx = x; g_my = y;
    pthread_mutex_unlock(&g_um);
}
// Called with g_um held when a key, mouse button, or scroll wheel completes a Controls rebind.
static void commit_bind(u16 code) {
    int a = g_wait_bind / 2, slot = g_wait_bind % 2;
    for (int i = 0; i < D1_NACT; i++)  // a bind already on another action moves here
        for (int k = 0; k < 2; k++)
            if (g_set.keys[i][k] == code) g_set.keys[i][k] = 0;
    g_set.keys[a][slot] = code;
    d1_settings_bump_keys_gen();
    g_dirty = 1;
    save_changes();
    g_wait_bind = -1;
}
void d1_ui_mouse_button(int b, int down) {  // 0 left, 1 right, 2 middle, 3 mouse 4, 4 mouse 5
    if (b < 0 || b > 4) return;
    pthread_mutex_lock(&g_um);
    if (g_wait_bind >= 0) {
        if (down) {
            static const u16 mb_codes[5] = {
                D1_BIND_LMB, D1_BIND_RMB, D1_BIND_MMB, D1_BIND_MB4, D1_BIND_MB5,
            };
            commit_bind(mb_codes[b]);
        } else if (b <= 2) {
            g_down[b] = 0;
        }
        pthread_mutex_unlock(&g_um);
        return;
    }
    if (b <= 2) {
        if (down && !g_down[b]) g_pressed[b] = 1;
        g_down[b] = down;
        if (!b && !down && g_active) {
            g_active = 0;
            save_changes();
        }
    }
    pthread_mutex_unlock(&g_um);
}
void d1_ui_wheel(float dy) {
    pthread_mutex_lock(&g_um);
    if (g_wait_bind >= 0 && dy != 0.0f) {
        commit_bind(dy > 0.0f ? D1_BIND_MWU : D1_BIND_MWD);
        pthread_mutex_unlock(&g_um);
        return;
    }
    g_wheel += dy;
    pthread_mutex_unlock(&g_um);
}
// a key while the panel is open: a rebind takes it; Esc closes (or cancels a rebind)
void d1_ui_key(u16 sc) {
    pthread_mutex_lock(&g_um);
    if (g_wait_bind >= 0) {
        if (sc != 41 && sc != 67 && sc != 68 && sc != 69)  // not Esc, F10, F11, F12
            commit_bind(sc);
        else
            g_wait_bind = -1;
    } else if (sc == 41) {
        close_panel();
    }
    pthread_mutex_unlock(&g_um);
}
int d1_ui_exit_requested(void) { return __atomic_load_n(&g_exit_request, __ATOMIC_RELAXED); }
int d1_ui_take_fullscreen_request(void) { return __atomic_exchange_n(&g_fs_request, 0, __ATOMIC_RELAXED); }
void d1_ui_note_fullscreen(int on) { g_fullscreen = on; }

// ---- frame statistics ----
#define NFT 240
static float g_ft[NFT];
static int g_ftn, g_fth;
static u64 g_last_present;
void d1_ui_frame_presented(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    u64 ns = (u64)t.tv_sec * 1000000000ull + t.tv_nsec;
    if (g_last_present) {
        float ms = (float)((ns - g_last_present) / 1e6);
        if (ms < 1000) {
            g_ft[g_fth] = ms;
            g_fth = (g_fth + 1) % NFT;
            if (g_ftn < NFT) g_ftn++;
        }
    }
    g_last_present = ns;
}

// ---- font ----
static stbtt_bakedchar g_chars[96];
static u8* g_atlas;
static int g_aw, g_ah, g_px, g_font_ok;
static u8* g_ttf;
static int g_line;  // line height in pixels

static void font_load(void) {
#ifdef _WIN32
    const char* win = getenv("WINDIR");
    char seg[512], arial[512];
    snprintf(seg, sizeof seg, "%s/Fonts/segoeui.ttf", win ? win : "C:/Windows");
    snprintf(arial, sizeof arial, "%s/Fonts/arial.ttf", win ? win : "C:/Windows");
    const char* fallbacks[] = {seg, arial, NULL};
#else
    char path[512] = "";
    FILE* p = popen("fc-match -f '%{file}' 'sans-serif:style=Regular' 2>/dev/null", "r");
    if (p) { if (!fgets(path, sizeof path, p)) path[0] = 0; pclose(p); }
    const char* fallbacks[] = {path, "/usr/share/fonts/google-noto/NotoSans-Regular.ttf", "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf",
                               "/usr/share/fonts/liberation-sans/LiberationSans-Regular.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                               "/usr/share/fonts/TTF/DejaVuSans.ttf", NULL};
#endif
    for (int i = 0; fallbacks[i] && !g_ttf; i++) {
        if (!fallbacks[i][0]) continue;
        FILE* f = fopen(fallbacks[i], "rb");
        if (!f) continue;
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        u8* d = n > 0 && n < (64 << 20) ? malloc(n) : NULL;
        if (d && fread(d, 1, n, f) == (size_t)n && stbtt_GetFontOffsetForIndex(d, 0) >= 0) {
            g_ttf = d;
            d1_log("[ui] font: %s", fallbacks[i]);
        } else free(d);
        fclose(f);
    }
    if (!g_ttf) d1_log("[ui] no font found (Windows: Segoe UI, Arial; Linux: fontconfig's sans-serif, Noto, DejaVu, Liberation): the F10 panel has no text");
}
static pthread_once_t g_font_once = PTHREAD_ONCE_INIT;
static void font_ready(void) { pthread_once(&g_font_once, font_load); }

// The panel's font for d1prompts.c's keys (any thread): a label's width at `em` pixels, and its
// coverage drawn into a w*h mask from x with its baseline at y. Width 0: no font.
float d1_ui_label_width(const char* s, float em) {
    font_ready();
    stbtt_fontinfo f;
    if (!g_ttf || !stbtt_InitFont(&f, g_ttf, 0)) return 0;
    float k = stbtt_ScaleForMappingEmToPixels(&f, em), w = 0;
    for (; *s; s++) { int adv, lsb; stbtt_GetCodepointHMetrics(&f, (u8)*s, &adv, &lsb); w += adv * k; }
    return w;
}
void d1_ui_label_draw(const char* s, float em, float x, float y, u8* mask, int w, int h) {
    font_ready();
    stbtt_fontinfo f;
    if (!g_ttf || !stbtt_InitFont(&f, g_ttf, 0)) return;
    float k = stbtt_ScaleForMappingEmToPixels(&f, em);
    for (; *s; s++) {
        int adv, lsb, x0, y0, x1, y1, ix = (int)floorf(x), iy = (int)floorf(y);
        float fx = x - ix, fy = y - iy;
        stbtt_GetCodepointHMetrics(&f, (u8)*s, &adv, &lsb);
        stbtt_GetCodepointBitmapBoxSubpixel(&f, (u8)*s, k, k, fx, fy, &x0, &y0, &x1, &y1);
        int gw = x1 - x0, gh = y1 - y0;
        u8* g = gw > 0 && gh > 0 ? malloc((size_t)gw * gh) : NULL;
        if (g) {
            stbtt_MakeCodepointBitmapSubpixel(&f, g, gw, gh, gw, k, k, fx, fy, (u8)*s);
            for (int j = 0; j < gh; j++)
                for (int i = 0; i < gw; i++) {
                    int px = ix + x0 + i, py = iy + y0 + j;
                    if (px >= 0 && py >= 0 && px < w && py < h && g[j * gw + i] > mask[py * w + px]) mask[py * w + px] = g[j * gw + i];
                }
            free(g);
        }
        x += adv * k;
    }
}
static void font_bake(int px) {
    font_ready();
    if (!g_ttf || px == g_px) return;
    g_aw = g_ah = px > 28 ? 1024 : 512;
    free(g_atlas);
    g_atlas = calloc((size_t)g_aw * g_ah, 1);
    g_font_ok = g_atlas && stbtt_BakeFontBitmap(g_ttf, 0, (float)px, g_atlas, g_aw, g_ah, 32, 96, g_chars) != 0;
    g_px = px;
    g_line = (int)(px * 1.25f);
}

// ---- drawing into the canvas (0xAARRGGBB colours, opaque output) ----
static u32* C;
static int CW, CH, Cbgra;
static inline u32 px_of(u32 argb) {
    return Cbgra ? argb : (argb & 0xFF00FF00u) | ((argb >> 16) & 0xFF) | ((argb & 0xFF) << 16);
}
static void fill(int x, int y, int w, int h, u32 argb) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > CW) w = CW - x;
    if (y + h > CH) h = CH - y;
    if (w <= 0 || h <= 0) return;
    u32 v = px_of(argb | 0xFF000000u);
    for (int j = 0; j < h; j++) {
        u32* row = C + (size_t)(y + j) * CW + x;
        for (int i = 0; i < w; i++) row[i] = v;
    }
}
static void frame_rect(int x, int y, int w, int h, int t, u32 argb) {
    fill(x, y, w, t, argb); fill(x, y + h - t, w, t, argb); fill(x, y, t, h, argb); fill(x + w - t, y, t, h, argb);
}
static inline u32 blend(u32 dst, u32 src_argb, int a) {
    u32 s = px_of(src_argb);
    u32 rb = ((dst & 0xFF00FF) * (255 - a) + (s & 0xFF00FF) * a) >> 8 & 0xFF00FF;
    u32 g = ((dst & 0xFF00) * (255 - a) + (s & 0xFF00) * a) >> 8 & 0xFF00;
    return 0xFF000000u | rb | g;
}
// The next character as the font has it (ASCII): dashes and quotes as their plain forms, any other
// letter outside it as one '?'.
static int next_char(const char** s) {
    const u8* p = (const u8*)*s;
    int c = *p++;
    if (c >= 0xC0) {
        int e2 = c == 0xE2 && p[0] == 0x80 ? p[1] : 0;
        while ((*p & 0xC0) == 0x80) p++;
        c = e2 >= 0x90 && e2 <= 0x95 ? '-' : e2 == 0x98 || e2 == 0x99 ? '\'' : e2 == 0x9C || e2 == 0x9D ? '"' : '?';
    } else if (c < 32 || c >= 127) c = '?';
    *s = (const char*)p;
    return c;
}
static int text_w(const char* s) {
    if (!g_font_ok) return (int)strlen(s) * g_px / 2;
    float x = 0, y = 0;
    while (*s) {
        int c = next_char(&s);
        stbtt_aligned_quad q;
        stbtt_GetBakedQuad(g_chars, g_aw, g_ah, c - 32, &x, &y, &q, 1);
    }
    return (int)(x + 0.5f);
}
// text with its top at y
static void text(int x, int y, const char* s, u32 argb) {
    if (!g_font_ok) return;
    float fx = (float)x, fy = (float)y + g_px * 0.8f;
    while (*s) {
        int c = next_char(&s);
        stbtt_aligned_quad q;
        stbtt_GetBakedQuad(g_chars, g_aw, g_ah, c - 32, &fx, &fy, &q, 1);
        int x0 = (int)q.x0, y0 = (int)q.y0, w = (int)(q.x1 - q.x0), h = (int)(q.y1 - q.y0);
        int sx0 = (int)(q.s0 * g_aw), sy0 = (int)(q.t0 * g_ah);
        for (int j = 0; j < h; j++) {
            int yy = y0 + j;
            if (yy < 0 || yy >= CH) continue;
            const u8* srow = g_atlas + (size_t)(sy0 + j) * g_aw + sx0;
            u32* drow = C + (size_t)yy * CW;
            for (int i = 0; i < w; i++) {
                int xx = x0 + i, a = srow[i];
                if (a && xx >= 0 && xx < CW) drow[xx] = blend(drow[xx], argb, a);
            }
        }
    }
}

// ---- immediate-mode widgets ----
enum { COL_BG = 0xFF15171C, COL_HEAD = 0xFF1E2128, COL_W = 0xFF2A2E37, COL_HOV = 0xFF363B46, COL_TXT = 0xFFE9E9EC,
       COL_DIM = 0xFF8D929C, COL_ACC = 0xFFD0343F, COL_LINE = 0xFF30343D };
static float S;                   // scale
static int PX, PY;                // the panel's position in the window
static int mx, my, down0, press0, press1;  // the mouse in panel coordinates, this frame
static int cx, cy, cw;            // layout cursor and width
static u32 hash(const char* s) { u32 h = 2166136261u; while (*s) h = (h ^ (u8)*s++) * 16777619u; return h; }
static int over(int x, int y, int w, int h) { return mx >= x && mx < x + w && my >= y && my < y + h; }
#define U(v) ((int)((v) * S + 0.5f))

static void label(const char* s, u32 col) { text(cx, cy, s, col); cy += g_line; }
// a label broken at spaces to the layout width
static void label_wrap(const char* s, u32 col) {
    char line[256];
    while (*s) {
        int n = 0, cut = 0;
        for (;;) {
            if (!s[n] || n >= (int)sizeof line - 1) { cut = n; break; }
            memcpy(line, s, n + 1); line[n + 1] = 0;
            if (text_w(line) > cw) { if (!cut) cut = n ? n : 1; break; }
            if (s[n] == ' ') cut = n;
            n++;
        }
        memcpy(line, s, cut); line[cut] = 0;
        label(line, col);
        s += cut;
        while (*s == ' ') s++;
    }
}
static void heading(const char* s) {
    cy += U(6);
    text(cx, cy, s, COL_ACC);
    cy += g_line;
    fill(cx, cy, cw, 1, COL_LINE);
    cy += U(8);
}
static int checkbox(const char* s, int* v) {
    int b = g_px, h = g_line, changed = 0;
    int hov = over(cx, cy, cw, h);
    fill(cx, cy + (h - b) / 2, b, b, hov ? COL_HOV : COL_W);
    if (*v) fill(cx + b / 4, cy + (h - b) / 2 + b / 4, b - b / 2, b - b / 2, COL_ACC);
    text(cx + b + U(10), cy + (h - g_px) / 2 - U(2), s, COL_TXT);
    if (hov && press0) { *v = !*v; changed = 1; g_dirty = 1; }
    cy += h + U(6);
    return changed;
}
static int slider(const char* s, float* v, float lo, float hi, const char* fmt) {
    char val[48];
    snprintf(val, sizeof val, fmt, *v);
    text(cx, cy, s, COL_TXT);
    text(cx + cw - text_w(val), cy, val, COL_DIM);
    cy += g_line;
    int h = U(10), y = cy + U(4);
    u32 id = hash(s);
    int hov = over(cx, cy - U(4), cw, h + U(12));
    if (hov && press0) g_active = id;
    int changed = 0;
    if (g_active == id) {
        if (!down0) g_active = 0;
        else {
            float t = (float)(mx - cx) / (float)cw;
            if (t < 0) t = 0;
            if (t > 1) t = 1;
            float nv = lo + t * (hi - lo);
            if (nv != *v) { *v = nv; changed = 1; g_dirty = 1; }
        }
    }
    fill(cx, y, cw, h, hov || g_active == id ? COL_HOV : COL_W);
    int f = (int)((*v - lo) / (hi - lo) * cw);
    fill(cx, y, f, h, COL_ACC);
    fill(cx + f - U(3), y - U(4), U(6), h + U(8), COL_TXT);
    cy += h + U(18);
    return changed;
}
static int button_at(int x, int y, int w, int h, const char* s, int on) {
    int hov = over(x, y, w, h);
    fill(x, y, w, h, on ? COL_ACC : hov ? COL_HOV : COL_W);
    int tw = text_w(s);
    text(x + (w - tw) / 2, y + (h - g_px) / 2 - U(2), s, COL_TXT);
    return hov && press0;
}
static int options(const char* s, const char* const* names, int n, int* idx) {
    if (s) { text(cx, cy, s, COL_TXT); cy += g_line; }
    int gap = U(6), w = (cw - gap * (n - 1)) / n, h = g_line + U(6), changed = 0;
    for (int i = 0; i < n; i++)
        if (button_at(cx + i * (w + gap), cy, w, h, names[i], *idx == i)) { *idx = i; changed = 1; g_dirty = 1; }
    cy += h + U(12);
    return changed;
}

// ---- tabs ----
void d1_rate_set(int fps);
int d1_rate_current(void);
void d1_rate_stats(float* ticks, float* speed);
int d1_fov_available(void);

static const int k_rates[] = {30, 60, 72, 120, 144, 240, 0};
static const char* const k_rate_names[] = {"30", "60", "72", "120", "144", "240", "Max"};

static void tab_video(void) {
    heading("Frame rate");
    int cur = d1_rate_current(), idx = -1;
    int n = d1_interp_enabled() ? 7 : 5;  // 240 and Max come with interpolation
    for (int i = 0; i < n; i++) if (k_rates[i] == cur) idx = i;
    int pick = idx;
    if (options(NULL, k_rate_names, n, &pick) && pick >= 0) { g_set.fps = k_rates[pick]; d1_rate_set(g_set.fps); }
    if (d1_interp_enabled()) {
        char b[96];
        snprintf(b, sizeof b, "Simulation fixed at %d Hz; display rate decoupled with interpolation.", d1_rate_sim());
        label(b, COL_DIM);
    } else {
        if (idx < 0 && cur) { char b[64]; snprintf(b, sizeof b, "Now %d (lowered by the guard)", cur); label(b, COL_DIM); }
        checkbox("Lower the frame rate when the game can't keep real time", &g_set.fps_guard);
    }
    checkbox("Interpolated rendering: the game simulates at 30 Hz, the picture runs faster", &g_set.interp);
    if (g_set.interp != d1_interp_enabled())
        label(g_set.interp ? "Starts with the next launch (if it still says so then, the log says why)." : "Stops with the next launch.", COL_DIM);
    label("72 is half of a 144 Hz screen: frame generation at 2x fills it evenly.", COL_DIM);
    heading("Picture");
    int fixed, res = d1_settings_resolution(&fixed);
    if (fixed) {
        char b[96];
        snprintf(b, sizeof b, "Render size: %dp, set in the launcher", res);
        label(b, COL_DIM);
    } else {
        static const char* const names[] = {"1080p", "1440p", "4K"};
        int pick = res == 2160 ? 2 : res == 1440;
        if (options("Render size", names, 3, &pick)) g_set.resolution = pick == 2 ? 2160 : pick ? 1440 : 1080;
        if (res != d1_render_height()) label("Starts with the next launch.", COL_DIM);
    }
    checkbox("FSR 1 upscaling (when the window is larger than the picture)", &g_set.fsr);
    if (g_set.fsr) slider("Sharpening (0 = sharpest)", &g_set.fsr_sharp, 0.0f, 2.0f, "%.2f");
    int fs = g_fullscreen;
    if (checkbox("Fullscreen (F11)", &fs)) { g_set.fullscreen = fs; g_fs_request = 1; }
    heading("Field of view");
    if (!d1_fov_available()) { label("Not available in this build of the game", COL_DIM); return; }
    int custom = g_set.fov > 0;
    if (checkbox("Custom field of view", &custom)) g_set.fov = custom ? 90.0f : 0.0f;
    if (custom && slider("Degrees", &g_set.fov, 50.0f, 120.0f, "%.0f")) g_set.fov = roundf(g_set.fov);
}
static void tab_mouse(void) {
    heading("Mouse");
    checkbox("Mouse look, mouse buttons and the menu cursor", &g_set.mouse);
    slider("Look sensitivity", &g_set.look_sens, 0.1f, 5.0f, "%.2f");
    slider("While aiming (x look sensitivity)", &g_set.ads_mult, 0.1f, 2.0f, "x %.2f");
    slider("Menu cursor speed", &g_set.cursor_sens, 0.2f, 4.0f, "%.2f");
    checkbox("Invert vertical look", &g_set.invert_y);
    cy += U(6);
    if (button_at(cx, cy, U(200), g_line + U(6), "Reset to defaults", 0)) { d1_settings_default_mouse(); g_dirty = 1; }
    cy += g_line + U(20);
    label("Left button: fire / confirm. Right: aim / back. Middle: R3.", COL_DIM);
    label("Mouse 4: reload. Mouse 5: crouch. Wheel: switch weapon.", COL_DIM);
}
static void tab_audio(void) {
    heading("Audio");
    float v = (float)g_set.volume;
    if (slider("Volume", &v, 0, 100, "%.0f %%")) g_set.volume = (int)(v + 0.5f);
}
static void tab_controls(int area_h) {
    if (d1_prompts_available()) {
        static const char* const names[] = {"Last used", "Keyboard & mouse", "Controller"};
        if (options("Buttons in the game's prompts", names, 3, &g_set.prompts)) d1_settings_prompts_chosen();
    }
    heading("Keys");
    label("Click a slot, then press a key, mouse button or wheel (Esc cancels). Right-click clears.", COL_DIM);
    int top = cy, rowh = g_line + U(8);
    int list_h = (area_h - g_line - U(36)) - top - (g_line + U(6)) - U(24);
    if (list_h < rowh) list_h = rowh;
    int content = (D1_NACT + 2) * rowh; // +2 for "Vehicles / Sparrow" and "Swords / Relics" subheadings
    if (over(cx, top, cw, list_h) && g_wheel != 0) g_scroll -= g_wheel * rowh;
    float maxs = (float)(content - list_h);
    if (g_scroll > maxs) g_scroll = maxs;
    if (g_scroll < 0) g_scroll = 0;
    int kw = U(150);
    for (int a = 0; a < D1_NACT; a++) {
        if (a == D1_KEY_VEH_FIRE) {
            int hy = top + a * rowh - (int)g_scroll;
            if (hy >= top - U(2) && hy + rowh <= top + list_h) {
                text(cx, hy + U(6), "Vehicles / Sparrow (double-tap A/D to side-dodge)", COL_ACC);
                fill(cx, hy + rowh - U(3), cw, 1, COL_LINE);
            }
        } else if (a == D1_KEY_SWORD_LIGHT) {
            int hy = top + (a + 1) * rowh - (int)g_scroll;
            if (hy >= top - U(2) && hy + rowh <= top + list_h) {
                text(cx, hy + U(6), "Swords / Relics", COL_ACC);
                fill(cx, hy + rowh - U(3), cw, 1, COL_LINE);
            }
        }
        int row = a >= D1_KEY_SWORD_LIGHT ? a + 2 : (a >= D1_KEY_VEH_FIRE ? a + 1 : a);
        int y = top + row * rowh - (int)g_scroll;
        if (y < top - U(2) || y + rowh > top + list_h) continue;
        text(cx, y + U(3), d1_actions[a].name, COL_TXT);
        for (int k = 0; k < 2; k++) {
            int x = cx + cw - (2 - k) * (kw + U(6)) + U(6);
            int waiting = g_wait_bind == a * 2 + k;
            const char* nm = waiting ? "press input..." : g_set.keys[a][k] ? d1_key_name(g_set.keys[a][k]) : "unbound";
            if (button_at(x, y, kw, rowh - U(6), nm, waiting)) g_wait_bind = a * 2 + k;
            if (over(x, y, kw, rowh - U(6)) && press1 && g_set.keys[a][k]) {
                g_set.keys[a][k] = 0;
                d1_settings_bump_keys_gen();
                g_dirty = 1;
            }
        }
    }
    if (content > list_h) {  // a scroll bar, and a hint
        int bh = list_h * list_h / content, by = top + (int)(g_scroll / (content - list_h) * (list_h - bh));
        fill(cx + cw + U(10), top, U(4), list_h, COL_W);
        fill(cx + cw + U(10), by, U(4), bh, COL_ACC);
    }
    cy = top + list_h + U(8);
    if (button_at(cx, cy, U(220), g_line + U(6), "Restore default keys", 0)) {
        d1_settings_default_keys();
        d1_settings_bump_keys_gen();
        g_dirty = 1;
    }
    if (content > list_h) text(cx + U(236), cy + U(4), "Scroll the list with the mouse wheel.", COL_DIM);
    cy += g_line + U(12);
}
static void tab_overlay(void) {
    heading("Statistics");
    static const char* const names[] = {"Off", "FPS", "Full"};
    options(NULL, names, 3, &g_set.stats);
    label("Shown in the top-right corner, also while this panel is closed. Full adds a graph of the frame times.", COL_DIM);
}

// ---- Tester: position, teleport, item manager ----
int d1_player_pos(float pos[3]);
void d1_teleport(float metres, char* status, int n);
int d1_teleport_on(void);
static char g_tele_status[160], g_items_status[256];
static char g_url_request[256];
float d1_ui_teleport_distance(void) { return g_set.teleport_distance; }
void d1_ui_teleport_status(const char* s) { snprintf(g_tele_status, sizeof g_tele_status, "%s", s); }
void d1_ui_items_status(const char* s) { snprintf(g_items_status, sizeof g_items_status, "%s", s); }
// the address the main thread should open in the browser (empty: none)
int d1_ui_take_url(char* out, int n) {
    pthread_mutex_lock(&g_um);
    int have = g_url_request[0] != 0;
    if (have) { snprintf(out, n, "%s", g_url_request); g_url_request[0] = 0; }
    pthread_mutex_unlock(&g_um);
    return have;
}
// the item manager's address: d1native's input thread works it out when the button is pressed
// (input.c items_open: D1_ITEMS_URL, the hosted run's relay-items.txt, or This PC's 8777)
static void fireteam_section(void);
static void tab_tester(void) {
    heading("Position");
    float p[3];
    char b[160];
    if (d1_player_pos(p)) snprintf(b, sizeof b, "x %.2f   y %.2f   z %.2f", p[0], p[1], p[2]);
    else snprintf(b, sizeof b, "Not available right now (loading, or not in a world)");
    label(b, COL_TXT);
    if (d1_teleport_on()) {
        heading("Teleport (testing)");
        slider("Distance forward", &g_set.teleport_distance, 1, 30, "%.0f m");
        if (button_at(cx, cy, U(240), g_line + U(6), "Teleport forward", 0)) d1_teleport(g_set.teleport_distance, g_tele_status, sizeof g_tele_status);
        text(cx + U(256), cy + U(4), "Hotkey: F9", COL_DIM);
        cy += g_line + U(14);
        if (g_tele_status[0]) label_wrap(g_tele_status, COL_DIM);
    }
    heading("Item manager");
    if (button_at(cx, cy, U(240), g_line + U(6), "Open item manager", 0)) {
        snprintf(g_url_request, sizeof g_url_request, "items");
        snprintf(g_items_status, sizeof g_items_status, "Looking for the item manager ...");
    }
    cy += g_line + U(14);
    label_wrap(g_items_status[0] ? g_items_status : "Opens the item manager for this session in your browser (Our servers or This PC).", COL_DIM);
    fireteam_section();
}

// ---- fireteam invitations: the corner notice and the Tester tab's list ----
static char g_notice_id[61];
static u64 g_notice_since, g_hold_since;
static int g_hold_y;
static u64 ui_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u64)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
#define NOTICE_MS 60000
#define HOLD_MS 600
// the newest pending invitation the notice is about (0: none showing)
static int notice_current(D1Invite* out) {
    D1Invite inv[8];
    int n = d1_invites(inv, 8);
    if (!n) { g_notice_id[0] = 0; return 0; }
    D1Invite* last = &inv[n - 1];
    u64 now = ui_ms();
    if (strcmp(last->invitation, g_notice_id)) { // a new one
        snprintf(g_notice_id, sizeof g_notice_id, "%s", last->invitation);
        g_notice_since = now;
        g_hold_y = 0;
    }
    if (now - g_notice_since > NOTICE_MS) return 0; // shown for a minute; still in F10 > Tester
    *out = *last;
    return 1;
}
// Y (held) joins, N ignores, while a notice shows; 1 when the key was the notice's
int d1_ui_invite_key(int key, int down) {
    D1Invite inv;
    if (d1_ui_open() || !notice_current(&inv)) { g_hold_y = 0; return 0; }
    if (key == 'n' && down) { d1_invite_decline(inv.invitation); return 1; }
    if (key == 'y') {
        if (down && !g_hold_y) { g_hold_y = 1; g_hold_since = ui_ms(); }
        if (!down) g_hold_y = 0;
        return 1;
    }
    return 0;
}
// called every frame by the input thread: a Y held long enough accepts
void d1_ui_invite_poll(void) {
    D1Invite inv;
    if (g_hold_y && ui_ms() - g_hold_since >= HOLD_MS && notice_current(&inv)) {
        g_hold_y = 0;
        d1_invite_accept(inv.invitation);
    }
}
// ---- the server maintenance notice: D1_NOTICE_FILE, which the launcher keeps current ----
// Three lines: "v1", the start in unix seconds (0: no time), the message (at most 200 bytes).
static pthread_mutex_t g_maint_m = PTHREAD_MUTEX_INITIALIZER;
static char g_maint[201];
static long long g_maint_start;
int d1_maint_parse(const char* s, long long* start, char msg[201]) {
    long long at;
    int used = 0;
    if (sscanf(s, "v1%*[\r\n]%18lld%*[\r\n]%n", &at, &used) != 1 || !used || at < 0) return 0;
    size_t n = strcspn(s + used, "\r\n");
    if (!n || n > 200 || strspn(s + used + n, "\r\n") != strlen(s + used + n)) return 0;
    memcpy(msg, s + used, n);
    msg[n] = 0;
    *start = at;
    return 1;
}
// the text beside "Server maintenance"; 0 when the notice is over (5 minutes after its start)
int d1_maint_when(long long start, long long now, char* out, int n) {
    long long left = start - now, m = left / 60;
    out[0] = 0;
    if (start <= 0) return 1;
    if (left <= -300) return 0;
    if (left <= 0) snprintf(out, n, "now");
    else if (left < 60) snprintf(out, n, "in %lld s", left);
    else if (m < 60) snprintf(out, n, "in %lld min", m);
    else snprintf(out, n, "in %lld h %lld min", m / 60, m % 60);
    return 1;
}
static void* maint_thread(void* path) {
    for (int misses = 0;; sleep(1)) {
        char buf[512], msg[201] = "";
        long long start = 0;
#ifdef _WIN32
        FILE* f = _wfopen(path, L"rb");      // the path holds the Windows user's name
#else
        FILE* f = fopen(path, "rb");
#endif
        buf[f ? fread(buf, 1, sizeof buf - 1, f) : 0] = 0;
        if (f) fclose(f);
        // the launcher replaces the file by renaming: one failed read may be that moment
        if (!d1_maint_parse(buf, &start, msg) && ++misses < 2) continue;
        if (msg[0]) misses = 0;
        pthread_mutex_lock(&g_maint_m);
        memcpy(g_maint, msg, sizeof g_maint);
        g_maint_start = start;
        pthread_mutex_unlock(&g_maint_m);
    }
    return NULL;
}
// what to show now; 0: nothing
static int maint_current(char msg[201], char* when, int n) {
    static int started;
#ifdef _WIN32
    wchar_t* path = _wgetenv(L"D1_NOTICE_FILE");
#else
    char* path = getenv("D1_NOTICE_FILE");
#endif
    if (!path || !path[0]) return 0;
    if (!started) {
        pthread_t t;
        started = 1;
        if (!pthread_create(&t, NULL, maint_thread, path)) pthread_detach(t);
    }
    pthread_mutex_lock(&g_maint_m);
    memcpy(msg, g_maint, sizeof g_maint);
    long long start = g_maint_start;
    pthread_mutex_unlock(&g_maint_m);
    return msg[0] && d1_maint_when(start, (long long)time(NULL), when, n);
}
static int draw_maint(int w, int h, const char* msg, const char* when) {
    fill(0, 0, w, h, COL_BG);
    fill(0, 0, w, U(3), COL_ACC);
    cx = U(14); cw = w - U(28); cy = U(10);
    text(cx, cy, "Server maintenance", COL_ACC);
    text(cx + text_w("Server maintenance") + U(10), cy, when, COL_TXT);
    cy += g_line;
    label_wrap(msg, COL_TXT);
    return cy + U(8) < h ? cy + U(8) : h;
}
static int draw_notice(int w, const D1Invite* inv) {
    char a[96], b[96];
    snprintf(a, sizeof a, "%s invited you to their fireteam", inv->from[0] ? inv->from : "A Guardian");
    snprintf(b, sizeof b, "Hold Y to join  -  N to ignore");
    int h = 2 * g_line + U(18);
    fill(0, 0, w, h, COL_BG);
    fill(0, 0, U(3), h, COL_ACC);
    text(U(14), U(7), a, COL_TXT);
    text(U(14), U(7) + g_line, b, COL_DIM);
    if (g_hold_y) {
        u64 t = ui_ms() - g_hold_since;
        int pw_ = (int)((w - U(6)) * (t > HOLD_MS ? HOLD_MS : t) / HOLD_MS);
        fill(U(3), h - U(4), pw_, U(4), COL_ACC);
    }
    u64 left = NOTICE_MS - (ui_ms() - g_notice_since);
    fill(U(3), h - U(1), (int)((w - U(3)) * (left > NOTICE_MS ? 0 : left) / NOTICE_MS), U(1), COL_LINE);
    return h;
}
static void fireteam_section(void) {
    heading("Fireteam (Play together)");
    char st[200], b[220];
    d1_shadnet_status(st, sizeof st);
    snprintf(b, sizeof b, "shadNet: %s", st);
    label_wrap(b, COL_TXT);
    u32 self = d1_net_self();
    if (self) snprintf(b, sizeof b, "Play together: this game is 10.78.%u.%u among the players", (self >> 8) & 255, self & 255);
    else snprintf(b, sizeof b, "Play together: off (playing on your own)");
    label(b, COL_DIM);
    D1Invite inv[8];
    int n = d1_invites(inv, 8);
    if (!n) { label("No invitations.", COL_DIM); return; }
    for (int i = n - 1; i >= 0; i--) {
        snprintf(b, sizeof b, "%s invited you", inv[i].from[0] ? inv[i].from : "A Guardian");
        text(cx, cy + U(4), b, COL_TXT);
        int bx = cx + cw - U(220);
        if (button_at(bx, cy, U(100), g_line + U(6), "Join", 0)) { d1_invite_accept(inv[i].invitation); close_panel(); }
        if (button_at(bx + U(110), cy, U(100), g_line + U(6), "Ignore", 0)) d1_invite_decline(inv[i].invitation);
        cy += g_line + U(12);
    }
}

// the stats box; returns its height
static int draw_stats(int w) {
    float sum = 0, mn = 1e9f, mx_ = 0, sorted[NFT];
    int n = g_ftn;
    for (int i = 0; i < n; i++) { sum += g_ft[i]; sorted[i] = g_ft[i]; if (g_ft[i] < mn) mn = g_ft[i]; if (g_ft[i] > mx_) mx_ = g_ft[i]; }
    float avg = n ? sum / n : 0, fps = avg > 0 ? 1000.0f / avg : 0;
    char l[6][64];
    int nl = 0;
    snprintf(l[nl++], 64, "%.0f FPS", fps);
    if (g_set.stats == 2 && n) {
        // 1% low: the average of the slowest 1% of frames
        for (int i = 1; i < n; i++) { float v = sorted[i]; int j = i - 1; while (j >= 0 && sorted[j] < v) { sorted[j + 1] = sorted[j]; j--; } sorted[j + 1] = v; }
        int k = n / 100 > 0 ? n / 100 : 1;
        float slow = 0;
        for (int i = 0; i < k; i++) slow += sorted[i];
        slow /= k;
        float ticks = 0, speed = 0;
        d1_rate_stats(&ticks, &speed);
        snprintf(l[nl++], 64, "%.1f ms (%.1f - %.1f)", avg, mn, mx_);
        snprintf(l[nl++], 64, "1%% low %.0f FPS", slow > 0 ? 1000.0f / slow : 0);
        snprintf(l[nl++], 64, "Game %.0f ticks/s (%.2fx)", ticks, speed);
        int cap = d1_rate_current();
        if (!d1_interp_enabled()) snprintf(l[nl++], 64, "Rate %d", cap);
        else if (cap > 0) snprintf(l[nl++], 64, "Cap %d FPS (sim %d Hz)", cap, d1_rate_sim());
        else snprintf(l[nl++], 64, "Cap Max (sim %d Hz)", d1_rate_sim());
    }
    int gh = g_set.stats == 2 && n ? U(48) : 0, gy = nl * g_line + U(12), gw = w - U(24);
    int h = gy + (gh ? gh + U(12) : 0);
    fill(0, 0, w, h, COL_BG);
    fill(0, 0, U(3), h, COL_ACC);
    // the last frames' times, oldest on the left; the graph's top is 50 ms, the line across it the time a frame has at the set rate
    for (int x = 0; gh && x < gw; x++) {
        float ms = 0;  // the slowest of the frames that share this column
        for (int i = x * n / gw; i == x * n / gw || i < (x + 1) * n / gw; i++) ms = fmaxf(ms, g_ft[(g_fth + NFT - n + i) % NFT]);
        int bar = (int)(gh * (ms < 50 ? ms : 50) / 50 + 0.5f);
        fill(U(12) + x, gy + gh - bar, 1, bar, COL_ACC);
    }
    int rate = d1_rate_current();
    if (gh && rate > 20) fill(U(12), gy + gh - gh * 20 / rate, gw, 1, COL_TXT);
    for (int i = 0; i < nl; i++) text(U(12), U(6) + i * g_line, l[i], i == 0 ? COL_TXT : COL_DIM);
    return h;
}

#include "ui.h"
// Whether there is anything to draw: the panel, the stats box, an invitation or the maintenance notice.
int d1_ui_showing(void) {
    D1Invite inv;
    char msg[201], when[32];
    return d1_ui_open() || g_set.stats || notice_current(&inv) || maint_current(msg, when, sizeof when);
}
// Draws what is showing into buf (at most cap bytes), in the window's pixel format; returns the
// number of rectangles to copy to the window image.
int d1_ui_draw(u8* buf, u64 cap, int win_w, int win_h, int bgra, UiRect* out, int max) {
    int open = d1_ui_open();
    D1Invite inv;
    int notice = !open && notice_current(&inv);
    char mmsg[201], mwhen[32];
    int maint = maint_current(mmsg, mwhen, sizeof mwhen);
    if ((!open && !g_set.stats && !notice && !maint) || win_w < 320 || win_h < 240 || max < 4) return 0;
    S = win_h / 1080.0f;
    if (S < 0.7f) S = 0.7f;
    font_bake((int)(19 * S + 0.5f));
    Cbgra = bgra;
    int nr = 0;
    u64 off = 0;
    if (g_set.stats) {
        int sw = U(g_set.stats == 2 ? 250 : 110), sh = U(210);
        if ((u64)sw * sh * 4 <= cap) {
            C = (u32*)buf; CW = sw; CH = sh;
            memset(C, 0, (size_t)sw * sh * 4);
            int h = draw_stats(sw);
            out[nr++] = (UiRect){win_w - sw - U(12), U(12), sw, h, 0};
            off = ((u64)sw * h * 4 + 255) & ~255ull;
        }
    }
    if (notice) {
        int nw = U(440), nh = 2 * g_line + U(18) + 2;
        if (off + (u64)nw * nh * 4 <= cap) {
            C = (u32*)(buf + off); CW = nw; CH = nh;
            memset(C, 0, (size_t)nw * nh * 4);
            int h = draw_notice(nw, &inv);
            out[nr++] = (UiRect){U(16), U(16), nw, h, off};
            off += ((u64)nw * h * 4 + 255) & ~255ull;
        }
    }
    if (maint && !open) {
        int mw = U(520), mh = 7 * g_line + U(18);
        if (mw > win_w - 20) mw = win_w - 20;
        if (off + (u64)mw * mh * 4 <= cap) {
            C = (u32*)(buf + off); CW = mw; CH = mh;
            memset(C, 0, (size_t)mw * mh * 4);
            int h = draw_maint(mw, mh, mmsg, mwhen);
            int x = (win_w - mw) / 2, y = U(16);
            for (int i = 0; i < nr; i++)      // below the invitation or the stats box in a small window
                if (x < out[i].x + out[i].w && out[i].x < x + mw && y < out[i].y + out[i].h) y = out[i].y + out[i].h + U(8);
            if (y + h > win_h) h = win_h - y;
            if (h > 0) out[nr++] = (UiRect){x, y, mw, h, off};
            off += ((u64)mw * h * 4 + 255) & ~255ull;
        }
    }
    if (!open) return nr;
    int pw = U(720), ph = U(640);
    if (pw > win_w - 20) pw = win_w - 20;
    if (ph > win_h - 20) ph = win_h - 20;
    if (off + (u64)pw * ph * 4 > cap) return nr;
    C = (u32*)(buf + off); CW = pw; CH = ph;
    PX = (win_w - pw) / 2; PY = (win_h - ph) / 2;
    pthread_mutex_lock(&g_um);
    mx = (int)g_mx - PX; my = (int)g_my - PY;
    down0 = g_down[0];
    press0 = g_pressed[0]; press1 = g_pressed[1];
    g_pressed[0] = g_pressed[1] = g_pressed[2] = 0;
    float wheel_saved = g_wheel;
    (void)wheel_saved;
    // draw in panel coordinates
    int saved_px = PX, saved_py = PY;
    PX = PY = 0;
    fill(0, 0, pw, ph, COL_BG);
    fill(0, 0, pw, g_line + U(20), COL_HEAD);
    fill(0, 0, pw, U(3), COL_ACC);
    text(U(18), U(12), "d1native", COL_TXT);
    text(U(18) + text_w("d1native") + U(12), U(12), "settings", COL_DIM);
    // tabs
    static const char* const tabs[] = {"Video", "Mouse", "Audio", "Controls", "Overlay", "Tester"};
    int ty = g_line + U(28), tw = (pw - U(36) - U(6) * 5) / 6;
    for (int i = 0; i < 6; i++)
        if (button_at(U(18) + i * (tw + U(6)), ty, tw, g_line + U(8), tabs[i], g_tab == i)) { g_tab = i; g_wait_bind = -1; }
    cx = U(24); cw = pw - U(48); cy = ty + g_line + U(20);
    switch (g_tab) {
    case 0: tab_video(); break;
    case 1: tab_mouse(); break;
    case 2: tab_audio(); break;
    case 3: tab_controls(ph); break;
    case 4: tab_overlay(); break;
    default: tab_tester(); break;
    }
    g_wheel = 0;
    // bottom row
    int by = ph - g_line - U(24), bh = g_line + U(8);
    fill(0, by - U(12), pw, 1, COL_LINE);
    if (button_at(U(18), by, U(170), bh, g_exit_armed ? "Click to confirm" : "Exit game", g_exit_armed)) {
        if (g_exit_armed) g_exit_request = 1;  // the main thread exits
        g_exit_armed = 1;
    }
    if (button_at(pw - U(18) - U(150), by, U(150), bh, "Close (F10)", 0)) close_panel();
    text(U(200), by + (bh - g_px) / 2 - U(2), "Changes apply and save at once.", COL_DIM);
    frame_rect(0, 0, pw, ph, 1, COL_LINE);
    PX = saved_px; PY = saved_py;
    if (!g_active) save_changes();
    pthread_mutex_unlock(&g_um);
    out[nr++] = (UiRect){PX, PY, pw, ph, off};
    return nr;
}
