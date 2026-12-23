// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: texture-based hold-button prompts ("Hold [E] Summon Vehicle", "Hold [Tab] Go to Orbit")
// and shared prompt-device state.
//
// Text prompts use the pre-baked vector PC keycap atlas in d1glyphs.c + context-aware remapping in
// d1mouse.c (0x8D68D0). World and Ghost hold prompts are uploaded by Destiny 1 as small RGBA8 button
// textures rather than text glyphs; draw.c classifies those textures here by hue and outline shape
// and redraws them as Destiny-2-style white-outlined PC keycaps matching live cvars.xml / F10 binds.
#define _GNU_SOURCE
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "settings.h"
#include "ui.h"

#define LABEL 24
#define MAX_PIC 256

enum {
    IC_CROSS, IC_CIRCLE, IC_SQUARE, IC_TRIANGLE,
    IC_R2 = 6, IC_L2, IC_L1, IC_R1,
    IC_RSTICK = 0x10, IC_LSTICK = 0x12, IC_OPTIONS = 0x18,
};

static int g_on, g_font;
static atomic_int g_pad_last;
static atomic_ullong g_square_prompt_ms; // last frame a hold-Square world/Ghost prompt texture was drawn
static atomic_ullong g_orbit_prompt_ms;  // last frame Ghost Nav Mode's hold-Triangle Go to Orbit texture was drawn
static atomic_ullong g_drawn[4];         // symbols U+E000..U+E0FF drawn as text so far (for F12 capture report)

static char g_pic[MAX_PIC][LABEL];
static atomic_int g_npic = 1;
static pthread_mutex_t g_pic_m = PTHREAD_MUTEX_INITIALIZER;

static u64 prompts_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u64)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

int d1_prompts_interact_visible(void) {
    u64 t = atomic_load_explicit(&g_square_prompt_ms, memory_order_relaxed);
    return t && (prompts_ms() - t) < 200;
}

int d1_prompts_orbit_visible(void) {
    u64 t = atomic_load_explicit(&g_orbit_prompt_ms, memory_order_relaxed);
    return t && (prompts_ms() - t) < 200;
}

void d1_prompts_input(int pad) { atomic_store_explicit(&g_pad_last, pad, memory_order_relaxed); }

void d1_prompts_note_glyph(u32 cp) {
    if (cp >= 0xE000u && cp < 0xE100u)
        atomic_fetch_or(&g_drawn[(cp & 0xFFu) / 64u], 1ull << (cp & 63u));
}

void d1_prompts_report(void) {
    char s[1400] = "";
    size_t n = 0;
    for (u32 i = 0; i < 256; i++)
        if (atomic_load(&g_drawn[i / 64]) >> (i % 64) & 1)
            n += (size_t)snprintf(s + n, sizeof s - n, " %04X", 0xE000 + i);
    d1_log("[prompts] symbols drawn as text so far:%s", n ? s : " none");
}

__attribute__((weak)) D1InputDevice d1_input_active_device(void);
__attribute__((weak)) int d1_mouse_controller_layout_active(void) { return 0; }

static int keys_wanted(void) {
    if (g_set.prompts == 1) return 1;
    if (g_set.prompts == 2) return 0;
    if (d1_input_active_device) {
        D1InputDevice dev = d1_input_active_device();
        if (dev == D1_INPUT_DEV_GAMEPAD) return 0;
        if (dev == D1_INPUT_DEV_KBM) return 1;
    }
    return !atomic_load_explicit(&g_pad_last, memory_order_relaxed);
}

static void key_label(u16 sc, char* out, size_t n) {
    switch (sc) {
    case 224: case 228: snprintf(out, n, "Ctrl"); return;
    case 225: case 229: snprintf(out, n, "Shift"); return;
    case 226: case 230: snprintf(out, n, "Alt"); return;
    case 57:  snprintf(out, n, "Caps"); return;
    case D1_BIND_LMB: snprintf(out, n, "LMB"); return;
    case D1_BIND_RMB: snprintf(out, n, "RMB"); return;
    case D1_BIND_MMB: snprintf(out, n, "MMB"); return;
    case D1_BIND_MB4: snprintf(out, n, "M4"); return;
    case D1_BIND_MB5: snprintf(out, n, "M5"); return;
    case D1_BIND_MWU: snprintf(out, n, "MWU"); return;
    case D1_BIND_MWD: snprintf(out, n, "MWD"); return;
    }
    if (sc >= 4 && sc <= 29) { snprintf(out, n, "%c", 'A' + sc - 4); return; }
    if (sc >= 30 && sc <= 38) { snprintf(out, n, "%c", '1' + sc - 30); return; }
    if (sc >= 58 && sc <= 69) { snprintf(out, n, "F%d", sc - 57); return; }
    if (sc >= 89 && sc <= 97) { snprintf(out, n, "N%d", sc - 88); return; }
    snprintf(out, n, "%s", sc ? d1_key_name(sc) : "");
}

static void action_label(int a, char* out, size_t n) {
    u16 k0 = g_set.keys[a][0], k1 = g_set.keys[a][1];
    key_label(k0 ? k0 : k1, out, n);
}

static void icon_label(u32 ic, char* out, size_t n) {
    out[0] = 0;
    int menu = d1_mouse_menu();
    switch (ic) {
    case IC_CROSS:
        if (menu && g_set.mouse) snprintf(out, n, "LMB");
        else action_label(D1_KEY_JUMP, out, n);
        break;
    case IC_CIRCLE:
        if (menu) snprintf(out, n, "Esc");
        else action_label(D1_KEY_CROUCH, out, n);
        break;
    case IC_SQUARE:
        action_label(D1_KEY_INTERACT, out, n);
        if (!out[0]) action_label(D1_KEY_RELOAD, out, n);
        break;
    case IC_TRIANGLE:
        // World/Ghost hold-Triangle texture is "GO TO ORBIT" -> Return to Orbit key (O)
        action_label(D1_KEY_ORBIT, out, n);
        if (!out[0]) key_label(d1_spare_key(SPARE_TRIANGLE), out, n);
        break;
    }
}

static int is_mouse(const char* l) { return !strcmp(l, "LMB") || !strcmp(l, "RMB") || !strcmp(l, "Mouse"); }

static int pic_of(const char* label) {
    if (!is_mouse(label) && !g_font) return -1;
    int n = atomic_load(&g_npic);
    for (int i = 1; i < n; i++) if (!strcmp(g_pic[i], label)) return i;
    pthread_mutex_lock(&g_pic_m);
    n = atomic_load(&g_npic);
    int i = 1;
    while (i < n && strcmp(g_pic[i], label)) i++;
    if (i == n) {
        if (n == MAX_PIC) i = -1;
        else { snprintf(g_pic[n], LABEL, "%s", label); atomic_store(&g_npic, n + 1); }
    }
    pthread_mutex_unlock(&g_pic_m);
    return i;
}

static float rbox(float x, float y, float hw, float hh, float r) {
    float dx = fabsf(x) - hw + r, dy = fabsf(y) - hh + r;
    float ox = dx > 0 ? dx : 0, oy = dy > 0 ? dy : 0, in = dx > dy ? dx : dy;
    return sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - r;
}

static float cover(float d) { return d <= -0.5f ? 1 : d >= 0.5f ? 0 : 0.5f - d; }

static float mouse_cover(const char* l, float px, float py, float W, float H, float* body) {
    float t = H * 0.08f, hw = W / 2, hh = H / 2, split = -hh + H * 0.42f;
    if (t < 1.2f) t = 1.2f;
    float d = rbox(px, py, hw, hh, hw * 0.95f), in = cover(d), a = cover(fabsf(d + t / 2) - t / 2), b = 0, c;
    if (body) *body = in;
    if (l[0] == 'M') {
        c = cover(rbox(px, py - (split - H * 0.10f), t * 0.9f, H * 0.12f, t * 0.9f));
    } else {
        b = cover(fabsf(py - split) - t / 2);
        c = cover(fabsf(px) - t / 2) * cover(py - split);
        float f = cover(l[0] == 'L' ? px : -px) * cover(py - split);
        if (f > b) b = f;
    }
    if (c > b) b = c;
    b *= in;
    return a > b ? a : b;
}

// ---- button textures (draw.c) ----
// Hold prompts (Ghost nav menu, "Approach", "Summon Vehicle") draw the face button as an RGBA8
// texture: a grey disc with the shape in its PlayStation colour. Classify n*n pictures into
// IC_CROSS..IC_TRIANGLE (or -1) by colour hue and outline geometry.
static int spread(const u8* p) {
    int hi = p[0] > p[1] ? p[0] : p[1], lo = p[0] < p[1] ? p[0] : p[1];
    return (p[2] > hi ? p[2] : hi) - (p[2] < lo ? p[2] : lo);
}

static int hue_of(int r, int g, int b) {
    int hi = r > g ? r : g, lo = r < g ? r : g;
    if (b > hi) hi = b;
    if (b < lo) lo = b;
    int d = hi - lo;
    if (d * 3 < hi) return -1;
    int h = hi == r ? 60 * (g - b) / d : hi == g ? 120 + 60 * (b - r) / d : 240 + 60 * (r - g) / d;
    return h < 0 ? h + 360 : h;
}

int d1_prompts_classify(const u8* p, int n) {
    if (n < 30 || n > 128) return -1;
    int x0 = n, y0 = n, x1 = -1, y1 = -1, in = 0, sum[3] = {0};
#define SHAPE(X, Y) (p[((Y) * n + (X)) * 4 + 3] > 128 && spread(p + ((Y) * n + (X)) * 4) > 50)
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            if (SHAPE(x, y)) {
                in++;
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
                for (int c = 0; c < 3; c++) sum[c] += p[(y * n + x) * 4 + c];
            }
        }
    int w = x1 - x0 + 1, h = y1 - y0 + 1;
    if (!in || w < n / 4 || h < n / 4 || w > n * 7 / 8 || h > n * 7 / 8 || abs(w - h) > n / 6) return -1;
    if (abs(x0 + x1 + 1 - n) > n / 5 || abs(y0 + y1 + 1 - n) > n / 4) return -1;
    if (in < w * h / 8 || in > w * h * 7 / 10) return -1;
    if (p[3] > 64 || p[(n - 1) * 4 + 3] > 64) return -1;
    int R = sum[0] / in, G = sum[1] / in, B = sum[2] / in, hue = hue_of(R, G, B);
    static const s16 hues[4][2] = {{198, 240}, {325, 372}, {285, 358}, {140, 200}};
    static const float line[4][8] = {
        {0, 0, 1, 1, 1, 0, 0, 1}, {0}, {0, 0, 1, 0, 1, 1, 0, 1}, {0.5f, 0, 1, 1, 0, 1, 0.5f, 0},
    };
    static const int steps = 64;
    int best = -1;
    float best_d = 0.0075f, near_d = 9;
    for (int k = IC_CROSS; k <= IC_TRIANGLE; k++) {
        const s16* own = hues[k - IC_CROSS];
        if (hue < 0 || !((hue >= own[0] && hue <= own[1]) || hue + 360 <= own[1])) continue;
        float at[64][2];
        for (int i = 0; i < steps; i++) {
            float t = (float)i / (float)steps;
            const float* l = line[k - IC_CROSS];
            if (k == IC_CIRCLE) {
                at[i][0] = 0.5f + 0.5f * cosf(t * 6.2832f);
                at[i][1] = 0.5f + 0.5f * sinf(t * 6.2832f);
            } else if (k == IC_CROSS) {
                const float* e = l + (i & 1) * 4;
                at[i][0] = e[0] + (e[2] - e[0]) * t;
                at[i][1] = e[1] + (e[3] - e[1]) * t;
            } else {
                int c = k == IC_SQUARE ? 4 : 3, j = (int)(t * (float)c), m = (j + 1) % c;
                float f = t * (float)c - (float)j;
                at[i][0] = l[j * 2] + (l[m * 2] - l[j * 2]) * f;
                at[i][1] = l[j * 2 + 1] + (l[m * 2 + 1] - l[j * 2 + 1]) * f;
            }
            at[i][0] = (float)x0 + (0.05f + at[i][0] * 0.9f) * (float)w;
            at[i][1] = (float)y0 + (0.05f + at[i][1] * 0.9f) * (float)h;
        }
        float near_px[64], sum_px = 0, sum_line = 0;
        for (int i = 0; i < steps; i++) near_px[i] = 1e9f;
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                if (!SHAPE(x, y)) continue;
                float m = 1e9f;
                for (int i = 0; i < steps; i++) {
                    float dx = (float)x + 0.5f - at[i][0], dy = (float)y + 0.5f - at[i][1], d = dx * dx + dy * dy;
                    if (d < m) m = d;
                    if (d < near_px[i]) near_px[i] = d;
                }
                sum_px += m;
            }
        for (int i = 0; i < steps; i++) sum_line += near_px[i];
        float d = (sum_px / (float)in + sum_line / (float)steps) / (float)(w * h);
        if (d < near_d) near_d = d;
        if (d < best_d) { best_d = d; best = k; }
    }
#undef SHAPE
    static u64 said[64];
    static int nsaid;
    u64 it = (u64)in << 32 | (u32)n << 24 | (u32)R << 16 | (u32)G << 8 | (u32)B;
    for (int i = 0; i < nsaid; i++) if (said[i] == it) return best;
    if (nsaid == 64) return best;
    said[nsaid++] = it;
    static const char* const names[] = {"cross", "circle", "square", "triangle"};
    if (best >= 0) d1_log("[prompts] button texture %dx%d: %s, colour %d %d %d", n, n, names[best - IC_CROSS], R, G, B);
    else if (near_d < 9)
        d1_log("[prompts] no button: %dx%d picture, colour %d %d %d, shape %dx%d at %d,%d, %d pixels, off by %.4f", n, n, R, G, B, w, h, x0, y0, in, near_d);
    else
        d1_log("[prompts] no button, by its colour: %dx%d picture, colour %d %d %d, shape %dx%d at %d,%d, %d pixels", n, n, R, G, B, w, h, x0, y0, in);
    return best;
}

// Always records live prompt visibility (for Interact vs Reload & Ghost Tab-hold Orbit) even under gamepad.
int d1_prompts_button(int button) {
    if (button == IC_SQUARE)
        atomic_store_explicit(&g_square_prompt_ms, prompts_ms(), memory_order_relaxed);
    else if (button == IC_TRIANGLE)
        atomic_store_explicit(&g_orbit_prompt_ms, prompts_ms(), memory_order_relaxed);
    if (!g_on || button < 0 || !keys_wanted() || d1_mouse_controller_layout_active()) return -1;
    if (!g_font) g_font = d1_ui_label_width("M", 16) > 0;
    char name[LABEL - 2];
    icon_label((u32)button, name, sizeof name);
    if (!name[0]) return -1;
    return pic_of(name);
}

// Draws an n*n RGBA Destiny-2-style white-outlined rounded keycap with crisp white label.
void d1_prompts_button_draw(int pic, u8* out, int n) {
    const char* l = g_pic[pic];
    float N = (float)n, W, H, em = 0;
    int mouse = is_mouse(l);
    u8* text = calloc((size_t)n * n, 1);
    if (mouse) { H = N * 0.86f; W = H * 0.72f; }
    else {
        size_t len = strlen(l);
        int one = len == 1;
        em = N * (one ? 0.48f : (len <= 3 ? 0.34f : 0.28f));
        float w = d1_ui_label_width(l, em), most = N * 0.68f;
        if (w > most && w > 1.0f) { em *= most / w; w = most; }
        H = N * 0.82f;
        W = w + N * 0.24f;
        if (W < H) W = H;
        if (W > N * 0.94f) W = N * 0.94f;
        if (text) d1_ui_label_draw(l, em, (N - w) / 2, N / 2 + em * 0.36f, text, n, n);
    }
    float border = fmaxf(2.2f, N * 0.058f);
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            float px = x + 0.5f - N / 2, py = y + 0.5f - N / 2, a = 0.0f, v = 255.0f;
            if (mouse) {
                float body, m = mouse_cover(l, px, py, W, H, &body);
                a = m > 0.0f ? m : body * 0.12f;
                v = 248.0f;
            } else {
                float d = rbox(px, py, W / 2, H / 2, N * 0.14f);
                float inside = cover(d);
                float stroke = cover(fabsf(d + border * 0.5f) - border * 0.5f);
                float glyph = text ? (text[y * n + x] / 255.0f) : 0.0f;
                float fg = stroke > glyph ? stroke : glyph;
                float bg = inside * 0.24f;
                a = fg > bg ? fg : bg;
                v = (a > 0.001f) ? ((fg * 252.0f + (a - fg) * 16.0f) / a) : 0.0f;
            }
            u8* q = out + (y * n + x) * 4;
            q[0] = q[1] = q[2] = (u8)lrintf(v);
            q[3] = (u8)lrintf(a * 255.0f);
        }
    free(text);
}

int d1_prompts_available(void) { return g_on; }

void d1_prompts_install(void) {
    g_on = 1;
    g_font = d1_ui_label_width("M", 16) > 0;
    d1_log("[prompts] texture hold-button prompts active (mode: %s, text glyphs via d1glyphs vector atlas)",
           g_set.prompts == 1 ? "keyboard and mouse" : g_set.prompts == 2 ? "controller" : "last used");
}
