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
#include <ctype.h>
#include <stdatomic.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "d1damage.h"
#include "d1.h"
#include "d1bots.h"
#include "d1mod.h"
#include "d1mods.h"
#include "d1rules.h"
#include "d1scene.h"
#include "settings.h"
#include "d1upscale.h"
#include "d1mission.h"
#include "ui.h"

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
static int g_wait_mod = -1;       // a mod's key setting waiting for a key
static int g_type_mod = -1;       // a mod's text setting being typed
static char g_typed[800];
int d1_ui_typing(void) { return __atomic_load_n(&g_type_mod, __ATOMIC_RELAXED) >= 0; }
static void close_panel(void) {
    g_open = 0;
    g_wait_mod = g_type_mod = -1;
    g_active = 0;
    memset(g_down, 0, sizeof g_down);
    memset(g_pressed, 0, sizeof g_pressed);
    save_changes();
}

int d1_ui_open(void) { return __atomic_load_n(&g_open, __ATOMIC_RELAXED); }
int d1_ui_capturing_hotkey(void) { return d1_ui_open() && __atomic_load_n(&g_wait_bind, __ATOMIC_RELAXED) >= D1_KEY_TELEPORT * 2; }
// "Fullscreen (F11)": the player's key for a shortcut, after what it does (the name alone when it has none)
static const char* with_key(const char* what, int act) {
    static char b[96];
    u16 code = g_set.keys[act][0] ? g_set.keys[act][0] : g_set.keys[act][1];
    if (code) snprintf(b, sizeof b, "%s (%s)", what, d1_key_name(code));
    else snprintf(b, sizeof b, "%s", what);
    return b;
}
void d1_ui_toggle(void) {
    pthread_mutex_lock(&g_um);
    if (g_open) close_panel();
    else g_open = 1;
    g_wait_bind = -1;
    g_wait_mod = g_type_mod = -1;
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
    d1_keys_bind(a, slot, code);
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
// The Mods page: which mod is unfolded, its settings, and what a key or a typed line was for.
static char g_mod_open[33];
static D1ModSetting g_mod_set[32];
static int g_mod_sets;
static int g_mod_unsaved; // the last change could not be written
static void json_text(const char* s, char* out, size_t cap) {
    size_t n = 0;
    out[n++] = '"';
    for (; *s && n + 8 < cap; s++) {
        if (*s == '"' || *s == '\\') out[n++] = '\\';
        if ((u8)*s >= 32) out[n++] = *s;
    }
    out[n++] = '"';
    out[n] = 0;
}
static void set_text(int i, const char* value) {
    char json[1700];
    json_text(value, json, sizeof json);
    if (i >= 0 && i < g_mod_sets) g_mod_unsaved = !d1mod_set_setting(g_mod_open, g_mod_set[i].key, json);
}
void d1_ui_text(const char* utf8) {
    pthread_mutex_lock(&g_um);
    size_t n = strlen(g_typed), add = utf8 ? strlen(utf8) : 0;
    if (g_type_mod >= 0 && n + add < 256) memcpy(g_typed + n, utf8, add + 1);
    pthread_mutex_unlock(&g_um);
}
// a key for a mod's setting; 1 when one was waiting. Called with g_um held.
static int mod_setting_key(u16 sc) {
    if (g_wait_mod >= 0) {
        if (sc != 41) set_text(g_wait_mod, d1_cvar_key_token(sc));
        g_wait_mod = -1;
        return 1;
    }
    if (g_type_mod < 0) return 0;
    if (sc == 42) { // backspace: the last character, whole
        size_t n = strlen(g_typed);
        while (n && ((u8)g_typed[n - 1] & 0xC0) == 0x80) n--;
        if (n) n--;
        g_typed[n] = 0;
    } else if (sc == 40 || sc == 88) {
        set_text(g_type_mod, g_typed);
        g_type_mod = -1;
    } else if (sc == 41) g_type_mod = -1;
    return 1;
}

// a key while the panel is open: a rebind takes it; Esc closes (or cancels a rebind)
void d1_ui_key(u16 sc) {
    pthread_mutex_lock(&g_um);
    if (mod_setting_key(sc)) {
    } else if (g_wait_bind >= 0) {
        if (sc != 41)  // not Esc (a shortcut's key only arrives here while a shortcut is being rebound)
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

// ---- what the mods draw: a list filled by the runtime's callbacks, painted with their alpha ----
typedef struct { float x, y, w, h, r; u32 rgba; int text; float cx0, cy0, cx1, cy1; } ModCmd;  // text < 0: a rectangle
static ModCmd g_cmd[4096];
static char g_cmd_text[1 << 16];
static int g_ncmd, g_ntext;
static float g_clip[4] = {0, 0, 1e9f, 1e9f};
static stbtt_fontinfo g_info;
static int g_info_ok;
static pthread_once_t g_info_once = PTHREAD_ONCE_INIT;
static void info_load(void) {
    font_ready();
    g_info_ok = g_ttf && stbtt_InitFont(&g_info, g_ttf, 0);
}
static int info_ready(void) {
    pthread_once(&g_info_once, info_load);
    return g_info_ok;
}
// the next code point of valid UTF-8 (the runtime passes nothing else)
static u32 utf8_next(const char** s) {
    const u8* p = (const u8*)*s;
    u32 c = *p++;
    if (c >= 0xC0) {
        c &= c >= 0xF0 ? 7u : c >= 0xE0 ? 15u : 31u;
        while ((*p & 0xC0) == 0x80) c = c << 6 | (*p++ & 0x3F);
    }
    *s = (const char*)p;
    return c;
}
static float mod_size(float size) { return size < 4 ? 4 : size > 200 ? 200 : size; }
// the advance of one character; glyph 0: the font doesn't have it, and a box stands in
static float advance(u32 cp, float size, int* glyph) {
    *glyph = info_ready() ? stbtt_FindGlyphIndex(&g_info, (int)cp) : 0;
    if (!*glyph) return size * (cp == ' ' ? 0.3f : 0.55f);
    int adv, lsb;
    stbtt_GetGlyphHMetrics(&g_info, *glyph, &adv, &lsb);
    return adv * stbtt_ScaleForPixelHeight(&g_info, size);
}
float d1_ui_mod_text_width(float size, const char* s) {
    float w = 0;
    int g;
    size = mod_size(size);
    while (*s) w += advance(utf8_next(&s), size, &g);
    return w;
}
void d1_ui_mod_begin(void) {
    g_ncmd = g_ntext = 0;
    d1_ui_mod_clip(0, 0, 0, 0);
}
void d1_ui_mod_clip(float x, float y, float w, float h) {
    g_clip[0] = w > 0 ? x : 0;
    g_clip[1] = w > 0 ? y : 0;
    g_clip[2] = w > 0 ? x + w : 1e9f;
    g_clip[3] = w > 0 ? y + h : 1e9f;
}
static void mod_add(float x, float y, float w, float h, float r, u32 rgba, int text_at) {
    if (g_ncmd == (int)(sizeof g_cmd / sizeof *g_cmd) || !(rgba & 255)) return;
    g_cmd[g_ncmd++] = (ModCmd){x, y, w, h, r, rgba, text_at, g_clip[0], g_clip[1], g_clip[2], g_clip[3]};
}
void d1_ui_mod_rect(float x, float y, float w, float h, u32 rgba, float radius) {
    if (w > 0 && h > 0) mod_add(x, y, w, h, radius, rgba, -1);
}
void d1_ui_mod_text(float x, float y, float size, u32 rgba, const char* s) {
    size_t n = strlen(s) + 1;
    if ((size_t)g_ntext + n > sizeof g_cmd_text) return;
    memcpy(g_cmd_text + g_ntext, s, n);
    size = mod_size(size);
    int before = g_ncmd;
    mod_add(x, y, d1_ui_mod_text_width(size, s), size, 0, rgba, g_ntext);
    if (g_ncmd != before) g_ntext += (int)n;
}
int d1_ui_mod_bounds(int win_w, int win_h, UiRect* box) {
    float x0 = 1e9f, y0 = 1e9f, x1 = 0, y1 = 0;
    for (int i = 0; i < g_ncmd; i++) {
        const ModCmd* c = &g_cmd[i];
        // glyphs reach a little past their advance and below their line
        float pad = c->text < 0 ? 0 : c->h * 0.35f;
        float a = fmaxf(c->x - pad, c->cx0), b = fmaxf(c->y - pad, c->cy0);
        float d = fminf(c->x + c->w + pad, c->cx1), e = fminf(c->y + c->h + pad, c->cy1);
        if (d <= a || e <= b) continue;
        x0 = fminf(x0, a);
        y0 = fminf(y0, b);
        x1 = fmaxf(x1, d);
        y1 = fmaxf(y1, e);
    }
    x0 = fmaxf(floorf(x0), 0);
    y0 = fmaxf(floorf(y0), 0);
    x1 = fminf(ceilf(x1), (float)win_w);
    y1 = fminf(ceilf(y1), (float)win_h);
    if (x1 <= x0 || y1 <= y0) return 0;
    *box = (UiRect){(int)x0, (int)y0, (int)(x1 - x0), (int)(y1 - y0), 0};
    return 1;
}
// colour over pixel: both premultiplied, bytes R G B A; cover 0..255 is how much of the pixel
static inline void over_pixel(u32* dst, u32 rgba, u32 cover) {
    u32 a = (rgba & 255) * cover / 255;
    if (!a) return;
    u32 d = *dst, keep = 255 - a;
    u32 r = ((rgba >> 24) * a + (d & 255) * keep + 127) / 255;
    u32 g = ((rgba >> 16 & 255) * a + (d >> 8 & 255) * keep + 127) / 255;
    u32 b = ((rgba >> 8 & 255) * a + (d >> 16 & 255) * keep + 127) / 255;
    u32 o = a + ((d >> 24) * keep + 127) / 255;
    *dst = r | g << 8 | b << 16 | o << 24;
}
// rasterised characters, kept: the same ones are drawn every frame (drawing thread only)
typedef struct { u32 key; int w, h, x, y; u8* bits; } Glyph;
static Glyph g_glyph[1024];
static const Glyph* glyph_of(int glyph, float size) {
    u32 px = (u32)(size * 4 + 0.5f), key = (u32)glyph << 10 | px;  // quarter pixels, up to 255
    Glyph* g = &g_glyph[(key * 2654435761u) >> 22];
    if (g->key != key || !g->bits) {
        free(g->bits);
        float k = stbtt_ScaleForPixelHeight(&g_info, (float)px / 4);
        int x1, y1;
        stbtt_GetGlyphBitmapBox(&g_info, glyph, k, k, &g->x, &g->y, &x1, &y1);
        g->w = x1 - g->x;
        g->h = y1 - g->y;
        g->key = key;
        g->bits = g->w > 0 && g->h > 0 ? calloc((size_t)g->w, (size_t)g->h) : NULL;
        if (g->bits) stbtt_MakeGlyphBitmap(&g_info, g->bits, g->w, g->h, g->w, k, k, glyph);
    }
    return g;
}
void d1_ui_mod_paint(u32* px, const UiRect* box) {
    memset(px, 0, (size_t)box->w * box->h * 4);
    for (int i = 0; i < g_ncmd; i++) {
        const ModCmd* c = &g_cmd[i];
        int l = (int)fmaxf(c->cx0, (float)box->x), t = (int)fmaxf(c->cy0, (float)box->y);
        int r = (int)fminf(c->cx1, (float)(box->x + box->w)), b = (int)fminf(c->cy1, (float)(box->y + box->h));
        if (c->text < 0) {
            float rad = fminf(c->r, fminf(c->w, c->h) / 2);
            int x0 = (int)fmaxf(c->x, (float)l), x1 = (int)fminf(c->x + c->w + 0.5f, (float)r);
            int y0 = (int)fmaxf(c->y, (float)t), y1 = (int)fminf(c->y + c->h + 0.5f, (float)b);
            for (int y = y0; y < y1; y++) {
                u32* row = px + (size_t)(y - box->y) * box->w - box->x;
                float dy = fmaxf(0, fmaxf(c->y + rad - (y + 0.5f), y + 0.5f - (c->y + c->h - rad)));
                for (int x = x0; x < x1; x++) {
                    float cover = 1;
                    if (rad > 0 && dy > 0) {
                        float dx = fmaxf(0, fmaxf(c->x + rad - (x + 0.5f), x + 0.5f - (c->x + c->w - rad)));
                        if (dx > 0) cover = fminf(1, fmaxf(0, rad + 0.5f - sqrtf(dx * dx + dy * dy)));
                    }
                    over_pixel(&row[x], c->rgba, (u32)(cover * 255 + 0.5f));
                }
            }
            continue;
        }
        const char* s = g_cmd_text + c->text;
        float pen = c->x;
        int base = (int)(c->y + c->h * 0.8f + 0.5f);
        while (*s) {
            u32 cp = utf8_next(&s);
            int glyph;
            float adv = advance(cp, c->h, &glyph);
            if (glyph) {
                const Glyph* g = glyph_of(glyph, c->h);
                for (int j = 0; g->bits && j < g->h; j++) {
                    int y = base + g->y + j;
                    if (y < t || y >= b) continue;
                    for (int k = 0; k < g->w; k++) {
                        int x = (int)(pen + 0.5f) + g->x + k;
                        if (x >= l && x < r && g->bits[j * g->w + k])
                            over_pixel(&px[(size_t)(y - box->y) * box->w + x - box->x], c->rgba, g->bits[j * g->w + k]);
                    }
                }
            } else if (cp != ' ') { // a box rather than nothing
                int x0 = (int)(pen + 1.5f), x1 = (int)(pen + adv - 0.5f), y0 = (int)(base - c->h * 0.55f), y1 = base;
                for (int y = y0; y < y1; y++)
                    for (int x = x0; x < x1; x++)
                        if (x >= l && x < r && y >= t && y < b && (x == x0 || x == x1 - 1 || y == y0 || y == y1 - 1))
                            over_pixel(&px[(size_t)(y - box->y) * box->w + x - box->x], c->rgba, 255);
            }
            pen += adv;
        }
    }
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

static const int k_rates[] = {30, 40, 60, 72, 120, 144, 240, 0};
static const char* const k_rate_names[] = {"30", "40", "60", "72", "120", "144", "240", "Max"};

static void tab_video(void) {
    heading("Frame rate");
    int cur = d1_rate_current(), idx = -1;
    int n = d1_interp_enabled() ? 8 : 6;  // 240 and Max come with interpolation
    for (int i = 0; i < n; i++) if (k_rates[i] == cur) idx = i;
    int pick = idx;
    if (options(NULL, k_rate_names, n, &pick) && pick >= 0) { g_set.fps = k_rates[pick]; d1_rate_set(g_set.fps); }
    if (d1_interp_enabled()) {
        char b[96];
        snprintf(b, sizeof b, "Simulation fixed at %d Hz; display rate decoupled with interpolation.", d1_rate_sim());
        label(b, COL_DIM);
    } else {
        if (idx < 0 && cur) { char b[64]; snprintf(b, sizeof b, "Now %d (lowered by the guard)", cur); label(b, COL_DIM); }
        float ticks, speed;
        d1_rate_stats(&ticks, &speed);  // guard rule 2 keeps the limit and steps once a drawn frame
        if (g_set.fps_guard == 2 && ticks > 1 && ticks < 0.97f * cur) { char b[64]; snprintf(b, sizeof b, "Now %.0f", ticks); label(b, COL_DIM); }
        static const char* const rules[] = {"Do nothing", "Lower the rate", "Follow the picture"};
        options("When the game can't keep real time", rules, 3, &g_set.fps_guard);
    }
    checkbox("V-Sync: each picture waits for the screen", &g_set.vsync);
    checkbox("Interpolated rendering: the game simulates at 30 Hz, the picture runs faster", &g_set.interp);
    if (g_set.interp != d1_interp_enabled())
        label(g_set.interp ? "Starts with the next launch (if it still says so then, the log says why)." : "Stops with the next launch.", COL_DIM);
    label("72 is half of a 144 Hz screen: frame generation at 2x fills it evenly.", COL_DIM);
    static const char* const paces[] = {"Off", "Early", "Deadline", "Adaptive"};
    static int pace0 = -1, refresh0;  // as the game started
    if (pace0 < 0) { pace0 = g_set.pace; refresh0 = g_set.mouse_refresh; }
    if (d1_interp_enabled()) {  // both belong to the interpolated renderer
        options("Even frame pacing under a frame rate limit", paces, 4, &g_set.pace);
        checkbox("Read the mouse again just before drawing (under a limit)", &g_set.mouse_refresh);
    }
    if (g_set.pace != pace0 || g_set.mouse_refresh != refresh0) label("Starts with the next launch.", COL_DIM);
    heading("Picture");
    int fixed, res = d1_settings_resolution(&fixed);
    if (fixed) {
        char b[96];
        snprintf(b, sizeof b, "Render size: %dp, set in the launcher", res);
        label(b, COL_DIM);
    } else {
        static const char* const names[] = {"720p", "864p", "1080p", "1440p", "4K"};
        static const int heights[] = {720, 864, 1080, 1440, 2160};
        int pick = 2;
        for (int i = 0; i < 5; i++) if (heights[i] == res) pick = i;
        if (options("Render size", names, 5, &pick)) d1_scene_want(g_set.resolution = heights[pick]);
        if (d1_scene_ready() ? g_set.resolution > d1_render_height() : g_set.resolution != d1_scene_height()) label("Starts with the next launch.", COL_DIM);
    }
    int wide_fixed, wide = d1_settings_wide(&wide_fixed);
    if (wide_fixed) label(wide ? "Ultrawide: 21:9, set by D1_ASPECT (experimental)" : "Ultrawide: off, set by D1_ASPECT", COL_DIM);
    else if (checkbox("Ultrawide 21:9 (experimental, 2560x1080)", &g_set.wide)) wide = g_set.wide;
    if (wide != (d1_render_width() * 9 > d1_render_height() * 16)) label(wide ? "21:9 starts with the next launch." : "16:9 starts with the next launch.", COL_DIM);
    else if (!wide && d1_scene_ready()) {
        static const char* const outs[] = {"1080p", "1440p", "4K"};
        int now = d1_settings_display(), o = now == 2160 ? 2 : now == 1440;
        if (!getenv("D1_DISPLAY") && options("Interface and output size", outs, 3, &o)) g_set.display = o == 2 ? 2160 : o ? 1440 : 1080;
        if (d1_settings_display() != d1_render_height()) label("Starts with the next launch.", COL_DIM);
    }
    static const char* const ups[] = {"Off", "FSR 1", "FSR 3.1", "FSR 4", "MetalFX", "XeSS"};
    const char* name[D1_UP_KINDS];
    int kind[D1_UP_KINDS], nk = 0, at = 0;
    for (int i = 0; i < D1_UP_KINDS; i++) {
        if (!d1_upscale_offered(i)) continue;
        if (i == d1_upscale_kind()) at = nk;
        name[nk] = ups[i];
        kind[nk++] = i;
    }
    int again = options("Upscaling", name, nk, &at);
    if (again) { g_set.upscale = kind[at]; g_set.fsr = kind[at] != D1_UP_OFF; }
    if (g_set.fsr && res >= d1_render_height()) {
        if (d1_scene_ready() && d1_up_temporal(d1_upscale_kind())) again |= checkbox("Anti-aliasing at full size (smoother edges, costs some speed)", &g_set.full_aa);
        else label("Upscales when the render size is smaller than the interface and output size.", COL_DIM);
    }
    if (again) d1_scene_want(d1_settings_resolution(&fixed));
    if (g_set.fsr) slider("Sharpening (0 = sharpest)", &g_set.fsr_sharp, 0.0f, 2.0f, "%.2f");
    int fs = g_fullscreen;
    if (checkbox(with_key("Fullscreen", D1_KEY_FULLSCREEN), &fs)) { g_set.fullscreen = fs; g_fs_request = 1; }
    checkbox(with_key("Screenshots also go to the clipboard", D1_KEY_SCREENSHOT), &g_set.shot_copy);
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
        heading("Button prompt icons");
        static const char* const names[] = {"Auto (last used)", "Keyboard & mouse", "Controller"};
        if (options(NULL, names, 3, &g_set.prompts)) d1_settings_prompts_chosen();
        label("Changes on-screen button icons only (controller layouts are in the game's Settings).", COL_DIM);
    }
    heading("Keyboard & mouse bindings");
    label("Click a slot, then press a key, mouse button or wheel (Esc cancels). Right-click clears.", COL_DIM);
    int top = cy, rowh = g_line + U(8);
    int list_h = (area_h - g_line - U(36)) - top - (g_line + U(6)) - U(24);
    if (list_h < rowh) list_h = rowh;
    int content = (D1_NACT + 3) * rowh; // +3 for the "Vehicles / Sparrow", "Swords / Relics" and "Shortcuts" subheadings
    if (over(cx, top, cw, list_h) && g_wheel != 0) g_scroll -= g_wheel * rowh;
    float maxs = (float)(content - list_h);
    if (g_scroll > maxs) g_scroll = maxs;
    if (g_scroll < 0) g_scroll = 0;
    int kw = U(150);
    for (int a = 0; a < D1_NACT; a++) {
        if (a == D1_KEY_VEH_FIRE) {
            int hy = top + a * rowh - (int)g_scroll;
            if (hy >= top - U(2) && hy + rowh <= top + list_h) {
                text(cx, hy + U(6), "Vehicles / Sparrow (double-tap Move left / right always dodges)", COL_ACC);
                fill(cx, hy + rowh - U(3), cw, 1, COL_LINE);
            }
        } else if (a == D1_KEY_SWORD_LIGHT) {
            int hy = top + (a + 1) * rowh - (int)g_scroll;
            if (hy >= top - U(2) && hy + rowh <= top + list_h) {
                text(cx, hy + U(6), "Swords / Relics", COL_ACC);
                fill(cx, hy + rowh - U(3), cw, 1, COL_LINE);
            }
        } else if (a == D1_KEY_TELEPORT) {
            int hy = top + (a + 2) * rowh - (int)g_scroll;
            if (hy >= top - U(2) && hy + rowh <= top + list_h) {
                text(cx, hy + U(6), "Shortcuts (the key does only this; keys and mouse 4 / 5)", COL_ACC);
                fill(cx, hy + rowh - U(3), cw, 1, COL_LINE);
            }
        }
        int row = a + (a >= D1_KEY_VEH_FIRE) + (a >= D1_KEY_SWORD_LIGHT) + (a >= D1_KEY_TELEPORT);
        int y = top + row * rowh - (int)g_scroll;
        if (y < top - U(2) || y + rowh > top + list_h) continue;
        text(cx, y + U(3), d1_actions[a].name, COL_TXT);
        for (int k = 0; k < 2; k++) {
            int x = cx + cw - (2 - k) * (kw + U(6)) + U(6);
            int waiting = g_wait_bind == a * 2 + k;
            const char* nm = waiting ? "press input..." : g_set.keys[a][k] ? d1_key_name(g_set.keys[a][k]) : "unbound";
            if (button_at(x, y, kw, rowh - U(6), nm, waiting)) g_wait_bind = a * 2 + k;
            if (over(x, y, kw, rowh - U(6)) && press1 && g_set.keys[a][k]) {
                d1_keys_bind(a, k, 0);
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
    if (!d1_bots_available()) return;
    heading("Bots (experimental)");
    for (int i = 0; i < D1_BOTS_N; i++) {
        int on = g_set.bots >> i & 1;
        if (checkbox(d1_bots_names[i], &on)) g_set.bots ^= 1 << i;
    }
    label("They fill your fireteam, or both teams of a match, from the next start of such an activity on. The Director has the same switches.", COL_DIM);
}

// ---- Mods (../../mods): each with its switch; one unfolded to what it says and its settings ----
static void mod_settings(void) {
    for (int i = 0; i < g_mod_sets; i++) {
        D1ModSetting* s = &g_mod_set[i];
        if (s->type == D1MOD_BOOL) {
            int v = !strcmp(s->value, "true");
            if (checkbox(s->label, &v)) g_mod_unsaved = !d1mod_set_setting(g_mod_open, s->key, v ? "true" : "false");
        } else if (s->type == D1MOD_NUMBER) {
            float v = (float)atof(s->value);
            if (slider(s->label, &v, s->min, s->max, "%g")) {
                v = s->min + roundf((v - s->min) / s->step) * s->step;
                char json[32];
                snprintf(json, sizeof json, "%g", v > s->max ? s->max : v);
                if (strcmp(json, s->value)) g_mod_unsaved = !d1mod_set_setting(g_mod_open, s->key, json);
            }
        } else if (s->type == D1MOD_CHOICE) {
            const char* names[8];
            int at = -1;
            for (int j = 0; j < s->options; j++) {
                names[j] = s->option[j];
                if (!strcmp(s->value, s->option[j])) at = j;
            }
            if (s->options && options(s->label, names, s->options, &at) && at >= 0) set_text(i, s->option[at]);
        } else {
            text(cx, cy + U(4), s->label, COL_TXT);
            int key = s->type == D1MOD_KEY, waiting = key ? g_wait_mod == i : g_type_mod == i;
            u16 code = key ? d1_cvar_parse_key(s->value) : 0;
            const char* shown = waiting ? (key ? "press a key..." : g_typed) : key ? (code ? d1_key_name(code) : s->value) : s->value;
            if (button_at(cx + cw - U(280), cy, U(280), g_line + U(6), shown, waiting)) {
                g_wait_mod = key ? i : -1;
                g_type_mod = key ? -1 : i;
                if (!key) snprintf(g_typed, sizeof g_typed, "%s", s->value);
            }
            cy += g_line + U(14);
        }
    }
}
static void tab_mods(void) {
    static D1ModInfo list[64];
    if (!d1_mods_on()) {
        label_wrap("No mods: the game found no mods folder beside it.", COL_DIM);
        return;
    }
    int n = d1mod_list(list, 64);
    label("A mod is extra: each is off until you switch it on. Changes apply at once.", COL_DIM);
    label("These came with the game. Player-made mods come later.", COL_DIM);
    if (g_mod_unsaved) label_wrap("Not saved: this change may be gone when you start the game again (mods.json could not be written).", COL_ACC);
    if (!n) { label("No mods found.", COL_DIM); return; }
    cy += U(4);
    for (int i = 1; i < n && i < 64; i++)  // by group, each in the runtime's order
        for (int k = i; k && strcmp(list[k - 1].group, list[k].group) > 0; k--) { D1ModInfo t = list[k]; list[k] = list[k - 1]; list[k - 1] = t; }
    for (int i = 0; i < n && i < 64; i++) {
        D1ModInfo* m = &list[i];
        if (m->group[0] && (!i || strcmp(list[i - 1].group, m->group))) label(m->group, COL_ACC);
        int open = !strcmp(g_mod_open, m->id), h = g_line + U(6);
        char line[220];
        snprintf(line, sizeof line, "%s %s%s%s", m->name, m->version, m->author[0] ? "  by " : "", m->author);
        if (button_at(cx, cy, cw - U(90), h, line, open)) {
            snprintf(g_mod_open, sizeof g_mod_open, "%s", open ? "" : m->id);
            g_wait_mod = g_type_mod = -1;
        }
        if (button_at(cx + cw - U(80), cy, U(80), h, m->on ? "On" : "Off", m->on)) g_mod_unsaved = !d1mod_set_on(m->id, !m->on);
        cy += h + U(6);
        if (m->problem[0]) label_wrap(m->problem, COL_ACC);
        if (strcmp(g_mod_open, m->id)) continue;
        if (m->description[0]) label_wrap(m->description, COL_DIM);
        g_mod_sets = d1mod_settings(m->id, g_mod_set, 32);
        if (g_mod_sets > 32) g_mod_sets = 32;
        mod_settings();
        cy += U(8);
    }
}

// ---- Tester: position, teleport, item manager ----
int d1_player_pos(float pos[3]);
void d1_teleport(float metres, char* status, int n);
void d1_teleport_to(const float pos[3]);
int d1_teleport_on(void);
static char g_tele_status[160], g_items_status[256];
static char g_url_request[256], g_copy_request[1024], g_tester_status[200];
float d1_ui_teleport_distance(void) { return g_set.teleport_distance; }
void d1_ui_teleport_status(const char* s) {
    pthread_mutex_lock(&g_um);
    snprintf(g_tele_status, sizeof g_tele_status, "%s", s);
    pthread_mutex_unlock(&g_um);
}
void d1_ui_items_status(const char* s) {
    pthread_mutex_lock(&g_um);
    snprintf(g_items_status, sizeof g_items_status, "%s", s);
    pthread_mutex_unlock(&g_um);
}
// the address the main thread should open in the browser (empty: none)
int d1_ui_take_url(char* out, int n) {
    pthread_mutex_lock(&g_um);
    int have = g_url_request[0] != 0;
    if (have) { snprintf(out, n, "%s", g_url_request); g_url_request[0] = 0; }
    pthread_mutex_unlock(&g_um);
    return have;
}
int d1_ui_take_copy(char* out, int n) {
    pthread_mutex_lock(&g_um);
    int have = g_copy_request[0] != 0;
    if (have) { snprintf(out, n, "%s", g_copy_request); g_copy_request[0] = 0; }
    pthread_mutex_unlock(&g_um);
    return have;
}
// the item manager's address: d1native's input thread works it out when the button is pressed
// (input.c items_open: D1_ITEMS_URL, the hosted run's relay-items.txt, or This PC's 8777)
static void fireteam_section(void);
// a row of buttons; the one that was clicked, else -1
static int buttons(const char* const* names, int n) {
    int gap = U(6), w = (cw - gap * (n - 1)) / n, h = g_line + U(6), hit = -1;
    for (int i = 0; i < n; i++)
        if (button_at(cx + i * (w + gap), cy, w, h, names[i], 0)) hit = i;
    cy += h + U(12);
    return hit;
}
// the mission of this PC's own servers: where its scripts are, and moving them on
static void mission_section(const D1Mission* m) {
    char b[200];
    heading("Mission (This PC)");
    snprintf(b, sizeof b, "%s, step %d of %d: %s", m->world, m->step + 1, m->steps, m->name[m->step]);
    label_wrap(b, COL_TXT);
    cy += U(4);
    static const char* const names[] = {"Step back", "Restart step", "Next step", "Clear enemies", "Reload scripts"};
    int hit = buttons(names, 5), step = m->step + hit - 1, ok = 1;
    // below the buttons: the list grows and shrinks, and they must not move under the mouse
    for (int i = 0; i < m->waits; i++) {
        snprintf(b, sizeof b, "waits for %s", m->wait[i]);
        label_wrap(b, COL_DIM);
    }
    if (hit < 0) return;
    if (hit < 3 && (step < 0 || step >= m->steps)) {
        snprintf(g_tester_status, sizeof g_tester_status, "There is no step %s this one.", step < 0 ? "before" : "after");
        return;
    }
    if (hit < 3) {
        snprintf(b, sizeof b, "phase %d", step);
        ok = d1_mission_ask(b);
    } else ok = d1_mission_ask(hit == 3 ? "clear all" : "reload");
    snprintf(g_tester_status, sizeof g_tester_status, "%s: %s", names[hit], ok ? "asked for. Your Guardian stays where they are." : "the servers couldn't be reached.");
}
// what a report needs, in one line of text
static void where_am_i(char* out, size_t n) {
    static D1Mission m;
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    float p[3];
    char at[96] = "no position", doing[260], name[300] = "";
    if (d1_player_pos(p)) snprintf(at, sizeof at, "x %.2f y %.2f z %.2f", p[0], p[1], p[2]);
    if (d1_doing(doing, sizeof doing)) snprintf(name, sizeof name, "%s, ", doing);
    pthread_mutex_lock(&lock);
    if (!d1_mission_now(&m)) snprintf(out, n, "%s%s", name, at);
    else if (m.activity < 0) snprintf(out, n, "%s%s, step %d (%s), %s", name, m.world, m.step, m.name[m.step], at);
    else snprintf(out, n, "%sactivity %d, %s, step %d (%s), %s", name, m.activity, m.world, m.step, m.name[m.step], at);
    pthread_mutex_unlock(&lock);
}
void d1_ui_mark(void) {
    static atomic_int marks;
    char b[600], when[32];
    time_t now = time(NULL);
    struct tm tm;
    strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", localtime_r(&now, &tm));
    where_am_i(b, sizeof b);
    d1_log("[mark] %d at %s: %s", atomic_fetch_add(&marks, 1) + 1, when, b);
    d1_shot_request();
}
// The open issues that name where the player is; without a name (orbit, or the servers don't say) the testers' list.
static void issues_url(const char* doing, char* out, size_t n) {
    size_t name = strcspn(doing, "("), k;
    while (name && doing[name - 1] == ' ') name--;
    int known = name && strncmp(doing, "Orbit", name) && strncmp(doing, "In an activity", name);
    snprintf(out, n, "https://github.com/p3n1cillin/project-tiger-source/issues?q=is%%3Aissue+is%%3Aopen+%s", known ? "%22" : "label%3Atester-visible");
    if (!known) return;
    k = strlen(out);
    for (size_t i = 0; i < name && k + 8 < n; i++) k += (size_t)snprintf(out + k, n - k, isalnum((u8)doing[i]) ? "%c" : "%%%02X", (u8)doing[i]);
    snprintf(out + k, n - k, "%%22");
}
static void tab_tester(void) {
    static D1Mission m;
    static float saved[3];
    static int have_saved;
    float p[3];
    char b[1024], doing[260] = "", line[180];
    int here = d1_player_pos(p), mission = d1_mission_now(&m);
    heading("Where you are");
    if (d1_doing(doing, sizeof doing)) label_wrap(doing, COL_TXT);
    if (here) snprintf(b, sizeof b, "x %.2f   y %.2f   z %.2f", p[0], p[1], p[2]);
    else snprintf(b, sizeof b, "No position right now (loading, or not in a world)");
    label(b, COL_TXT);
    static const char* const names[] = {"Mark problem", "Copy place", "Save place", "Back to it"};
    int hit = buttons(names, d1_teleport_on() ? 4 : 2);
    if (hit == 0) {
        d1_ui_mark();
        snprintf(g_tester_status, sizeof g_tester_status, "Marked: the place and the time are in the log, which every report takes along. The screenshot is in your screenshots folder.");
        close_panel();
    } else if (hit == 1) {
        where_am_i(b, sizeof b);
        for (int i = 0; d1_log_error(i, line, sizeof line); i++) {
            size_t n = strlen(b);
            snprintf(b + n, sizeof b - n, "\n%s", line);
        }
        snprintf(g_copy_request, sizeof g_copy_request, "%s", b);
        snprintf(g_tester_status, sizeof g_tester_status, "Copied, with the last errors.");
    } else if (hit == 2 && here) {
        memcpy(saved, p, sizeof saved);
        have_saved = 1;
        snprintf(g_tester_status, sizeof g_tester_status, "Saved. It is a place of this world only.");
    } else if (hit == 3) {
        if (have_saved) d1_teleport_to(saved);
        snprintf(g_tester_status, sizeof g_tester_status, have_saved ? "Going back." : "No place saved yet.");
    }
    static const char* const more[] = {"Known issues here", "Send report with a picture"};
    hit = buttons(more, d1_report_ready() ? 2 : 1);
    if (hit == 0) issues_url(doing, g_url_request, sizeof g_url_request);
    else if (hit == 1) {
        where_am_i(b, sizeof b);
        int sent = d1_report_ask(here ? p : NULL, b);
        snprintf(g_tester_status, sizeof g_tester_status, sent ? "Sending the report, with a screenshot ..." : "The launcher couldn't be reached.");
        if (sent) {
            d1_ui_mark();
            close_panel();  // the picture is of the game
        }
    }
    d1_report_answer(g_tester_status, sizeof g_tester_status);
    if (g_tester_status[0]) label_wrap(g_tester_status, COL_DIM);
    if (mission) mission_section(&m);
    if (d1_log_error(0, line, sizeof line)) {
        heading("Last errors");
        for (int i = 0; d1_log_error(i, line, sizeof line); i++) label_wrap(line, COL_DIM);
    }
    if (d1_teleport_on()) {
        static int unhurt, one_hit;
        heading("Fighting (testing)");
        int changed = checkbox("Enemies can't hurt me", &unhurt);
        changed |= checkbox("One hit kills", &one_hit);
        if (changed) d1_damage_testing(unhurt, one_hit);
        heading("Teleport (testing)");
        slider("Distance forward", &g_set.teleport_distance, 1, 30, "%.0f m");
        if (button_at(cx, cy, U(240), g_line + U(6), "Teleport forward", 0)) d1_teleport(g_set.teleport_distance, g_tele_status, sizeof g_tele_status);
        u16 code = g_set.keys[D1_KEY_TELEPORT][0] ? g_set.keys[D1_KEY_TELEPORT][0] : g_set.keys[D1_KEY_TELEPORT][1];
        snprintf(b, sizeof b, "Hotkey: %s", code ? d1_key_name(code) : "none");
        text(cx + U(256), cy + U(4), b, COL_DIM);
        cy += g_line + U(14);
        d1_tele_status(g_tele_status, sizeof g_tele_status);
        if (g_tele_status[0]) label_wrap(g_tele_status, COL_DIM);
    }
    heading("Items");
    static const char* const items[] = {"Open TIM", "Give items"};
    hit = buttons(items, !strcmp(d1_mods_server(NULL, getenv("D1_LAUNCHER_SERVERS")), "this-pc") ? 2 : 1);
    if (hit >= 0) {
        snprintf(g_url_request, sizeof g_url_request, hit ? "give" : "items");
        snprintf(g_items_status, sizeof g_items_status, "Looking for it ...");
    }
    label_wrap(g_items_status[0] ? g_items_status : "TIM opens in your browser: it moves, equips and locks what your Guardians and your vault have.", COL_DIM);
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
    if (now - g_notice_since > NOTICE_MS) return 0; // shown for a minute; still in the panel's Tester tab
    *out = *last;
    return 1;
}
// Y (held) joins, N ignores (or the player's keys for them), while a notice shows; 1 when the key was the notice's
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
// The bots' switches while the Director is open. The game's own cursor points at them.
static float g_bots_box[D1_BOTS_N][4];  // as drawn last, 0 to 1 across the window
static int bots_showing(void) { return !d1_ui_open() && d1_bots_available() && d1_mouse_director(); }
static int draw_bots(int w, int x0, int y0, int win_w, int win_h) {
    int h = g_line + U(16), x = U(12), bh = g_line + U(4);
    fill(0, 0, w, h, COL_BG);
    fill(0, 0, w, U(2), COL_ACC);
    text(x, U(8), "Bots (experimental)", COL_DIM);
    x += text_w("Bots (experimental)") + U(12);
    float nx, ny;  // the strip covers the game's cursor: the switch under it lights up instead
    d1_mouse_cursor_norm(&nx, &ny);
    mx = (int)(nx * win_w) - x0; my = (int)(ny * win_h) - y0;
    press0 = 0;
    for (int i = 0; i < D1_BOTS_N; i++) {
        int bw = text_w(d1_bots_names[i]) + U(20);
        button_at(x, U(7), bw, bh, d1_bots_names[i], g_set.bots >> i & 1);
        g_bots_box[i][0] = (float)(x0 + x) / win_w;      g_bots_box[i][1] = (float)(y0 + U(7)) / win_h;
        g_bots_box[i][2] = (float)(x0 + x + bw) / win_w; g_bots_box[i][3] = (float)(y0 + U(7) + bh) / win_h;
        x += bw + U(6);
    }
    return h;
}
static int bots_width(void) {
    int w = U(18) + text_w("Bots (experimental)") + U(12);
    for (int i = 0; i < D1_BOTS_N; i++) w += text_w(d1_bots_names[i]) + U(26);
    return w;
}
int d1_ui_bots_click(float nx, float ny) {
    if (!bots_showing()) return 0;
    for (int i = 0; i < D1_BOTS_N; i++) {
        const float* b = g_bots_box[i];
        if (nx < b[0] || nx >= b[2] || ny < b[1] || ny >= b[3]) continue;
        g_set.bots ^= 1 << i;
        d1_settings_save();
        return 1;
    }
    return 0;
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
    u16 y = g_set.keys[D1_KEY_INVITE_JOIN][0] ? g_set.keys[D1_KEY_INVITE_JOIN][0] : g_set.keys[D1_KEY_INVITE_JOIN][1];
    u16 no = g_set.keys[D1_KEY_INVITE_IGNORE][0] ? g_set.keys[D1_KEY_INVITE_IGNORE][0] : g_set.keys[D1_KEY_INVITE_IGNORE][1];
    int len = y ? snprintf(b, sizeof b, "Hold %s to join", d1_key_name(y)) : snprintf(b, sizeof b, "Join in the panel's Tester tab");
    if (no) snprintf(b + len, sizeof b - (size_t)len, "  -  %s to ignore", d1_key_name(no));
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
    return d1_ui_open() || g_set.stats || notice_current(&inv) || maint_current(msg, when, sizeof when) || bots_showing();
}
// A tab drawn into its own strip of the panel, height pixels from the layout cursor on: what does not fit is
// reached with the wheel, and nothing is drawn or clicked outside the strip.
// scroll[1]: how far it could go when last drawn, so that a turn of the wheel never draws the tab past its end.
static void scrolled(void (*tab)(void), float scroll[2], int height) {
    u32* canvas = C;
    int canvas_h = CH, mouse_y = my, top = cy;
    if (height < g_line) return;
    if (over(0, top, CW, height)) *scroll -= g_wheel * (g_line + U(8)) * 2;
    if (*scroll > scroll[1]) *scroll = scroll[1];
    if (*scroll < 0) *scroll = 0;
    my = my >= top && my < top + height ? my - top : -10000;
    C += (size_t)top * CW;
    CH = height;
    cy = -(int)*scroll;
    tab();
    int content = cy + (int)*scroll, most = content > height ? content - height : 0;
    if (most) {
        int bh = height * height / content, at = (int)*scroll > most ? most : (int)*scroll;  // more than most: a row has just gone
        fill(cx + cw + U(10), 0, U(4), height, COL_W);
        fill(cx + cw + U(10), (int)((float)at / most * (height - bh)), U(4), bh, COL_DIM);
    }
    scroll[1] = (float)most;
    C = canvas;
    CH = canvas_h;
    my = mouse_y;
}

// Draws what is showing into buf (at most cap bytes), in the window's pixel format; returns the
// number of rectangles to copy to the window image.
int d1_ui_draw(u8* buf, u64 cap, int win_w, int win_h, int bgra, UiRect* out, int max) {
    int open = d1_ui_open();
    D1Invite inv;
    int notice = !open && notice_current(&inv);
    char mmsg[201], mwhen[32];
    int maint = maint_current(mmsg, mwhen, sizeof mwhen), bots = bots_showing();
    if ((!open && !g_set.stats && !notice && !maint && !bots) || win_w < 320 || win_h < 240 || max < 4) return 0;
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
    if (bots) {
        int bw = bots_width(), bh = g_line + U(16);
        if (bw <= win_w && off + (u64)bw * bh * 4 <= cap) {
            C = (u32*)(buf + off); CW = bw; CH = bh;
            int x = (win_w - bw) / 2, y = win_h - bh - U(64);  // above the Director's row of buttons
            draw_bots(bw, x, y, win_w, win_h);
            out[nr++] = (UiRect){x, y, bw, bh, off};
            off += ((u64)bw * bh * 4 + 255) & ~255ull;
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
    static const char* const tabs[] = {"Video", "Mouse", "Audio", "Controls", "Overlay", "Mods", "Tester"};
    int ty = g_line + U(28), tw = (pw - U(36) - U(6) * 6) / 7;
    for (int i = 0; i < 7; i++)
        if (button_at(U(18) + i * (tw + U(6)), ty, tw, g_line + U(8), tabs[i], g_tab == i)) {
            g_tab = i;
            g_wait_bind = g_wait_mod = g_type_mod = -1;
        }
    cx = U(24); cw = pw - U(48); cy = ty + g_line + U(20);
    int by = ph - g_line - U(24), bh = g_line + U(8);  // the bottom row
    static void (*const draw[])(void) = {tab_video, tab_mouse, tab_audio, NULL, tab_overlay, tab_mods, tab_tester};
    static float scroll[7][2];
    if (draw[g_tab]) scrolled(draw[g_tab], scroll[g_tab], by - U(16) - cy);
    else tab_controls(ph);  // scrolls its list under its own fixed rows
    g_wheel = 0;
    fill(0, by - U(12), pw, 1, COL_LINE);
    if (button_at(U(18), by, U(170), bh, g_exit_armed ? "Click to confirm" : "Exit game", g_exit_armed)) {
        if (g_exit_armed) g_exit_request = 1;  // the main thread exits
        g_exit_armed = 1;
    }
    if (button_at(pw - U(18) - U(150), by, U(150), bh, with_key("Close", D1_KEY_PANEL), 0)) close_panel();
    text(U(200), by + (bh - g_px) / 2 - U(2), "Changes apply and save at once.", COL_DIM);
    frame_rect(0, 0, pw, ph, 1, COL_LINE);
    PX = saved_px; PY = saved_py;
    if (!g_active) save_changes();
    pthread_mutex_unlock(&g_um);
    out[nr++] = (UiRect){PX, PY, pw, ph, off};
    return nr;
}
