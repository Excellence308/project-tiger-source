// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: the keyboard's keys and the mouse's buttons in place of the controller's button icons in
// the game's prompts ("Hold (E) to ..."), from the keys set in F10 > Controls. And, while a controller is used and the mod
// Button icons (../mods/button-icons) asks for it, another controller's buttons in place of the DualShock 4's (d1padart.h).
//
// Build 56578's text (layout and icon codes from Project Tiger's findings, d1_kbm_prompts.cpp in its
// shadPS4 fork; the code is our own): a string is a record {s64 offset of its parts, u32 count}, a part
// is 0x20 bytes: +0 s64 offset of its format (0: the default look), +8 s64 offset of its text, +0x10 u32
// hash of the string to put here, +0x14 u16 bytes, +0x16 u16 characters, +0x18 u16 added to every
// character, +0x1A u8, +0x1B u8 flags (bits 0-1: 0 plain text; bit 2: UTF-8). Offsets count from their own
// field's struct. A button icon is a one-character plain part whose character plus the shift is U+E000 and up.
//
// 1. Strings. Nearly every string the game shows comes out of two lookups, which end at eboot+0x8D5212
//    (record in rax) and eboot+0x8D5359 (record in r12). There a record with icons is swapped for a copy of
//    it with our characters, U+EC00 and up, one per picture. The game's own tables are never written, so the
//    keys can change at any time: the screens look their text up again and rebuild it when it differs
//    (eboot+0x94BE40), which also shows a key changed in F10, or the pad's icons again once it is used.
// 2. Prompts in the world (the Ghost's menu, "Hold to pick up") put the button's icon into the string
//    from the game's code, not from a string. Two functions build those texts as a list of runs; when the
//    list is done (eboot+0xA66A52 and eboot+0x9B6D58) the icons in it are replaced, and lose the pad
//    button's colour. A run is linked at +0x48: +0x18 u32 "has a colour", +0x1C four floats of colour,
//    +0x38 its UTF-16 text, +0x40 u32 length.
//    The button itself is often a texture there: see "button textures" below.
// 3. Glyphs. The game draws text with FreeType's cache. The character lookup (eboot+0x8D75A0) gives a
//    picture's character a glyph number of our own, and the bitmap lookup (eboot+0x8D7920) then returns
//    our bitmap for it, drawn at the text's size. An icon that got this far by another way is replaced
//    here too, in the colour it has.
//
// The game's icons: U+E000 to E003 cross, circle, square and triangle, E004 and E005 the touchpad, E006 R2, E007 L2, E008 L1, E009 R1,
// E010 and E012 the right and the left stick, E011 R3, E013 L3, E014 to E017 the d-pad up, right, down and left, E018 and E019 options.
// E020 and E021 are the discs drawn behind a face button and behind the touchpad: the disc has the button's colour, the icon on it is dark.
#define _GNU_SOURCE
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "d1padart.h"
#include "settings.h"
#include "ui.h"

typedef struct { s64 fmt, text; u32 hash; u16 bytes, chars, shift; u8 style, flags; u32 pad; } Part;
typedef struct { s64 parts; u32 count, pad; } Rec;
_Static_assert(sizeof(Part) == 0x20 && sizeof(Rec) == 0x10, "the game's layout");
// A part's format, as eboot+0x8DA200 reads it into a run's: three pairs of a mode and a number, which no icon of the game's uses, and
// a colour with its mode (0: none, 1: this one, 2: times the text's, 3: plus it). The colour is read as a vector: 16 byte aligned.
typedef struct { u8 other[0x30]; s8 mode; u8 pad[15]; float colour[4]; } Fmt;
_Static_assert(offsetof(Fmt, mode) == 0x30 && offsetof(Fmt, colour) == 0x40, "the game's layout");

#define MAX_PARTS 64
#define LABEL 24
typedef struct {
    Rec r;
    Part p[MAX_PARTS];
    char label[MAX_PARTS][LABEL];
} Copy;

// Copies are used by the game right after the lookup; a ring this long is many frames' worth.
#ifndef NCOPY
#define NCOPY 1024
#endif
#define NSEEN 4096
static Copy* g_copy;
static u32 g_next;
static struct { u64 rec; u32 at; } g_seen[NSEEN];  // the copy last made for a record
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_debug, g_on, g_pics, g_font;  // our glyphs can be shown; there is a font to name keys with
static atomic_int g_pad_last;  // the controller was used last (input.c)
static atomic_ullong g_square_prompt_ms; // last frame a hold-Square world/Ghost prompt texture was drawn
static atomic_ullong g_orbit_prompt_ms;  // last frame Ghost Nav Mode's hold-Triangle Go to Orbit texture was drawn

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

enum {
    IC_CROSS, IC_CIRCLE, IC_SQUARE, IC_TRIANGLE, IC_TOUCHPAD2, IC_TOUCHPAD,
    IC_R2 = 6, IC_L2, IC_L1, IC_R1,
    IC_RSTICK = 0x10, IC_R3 = 0x11, IC_LSTICK = 0x12, IC_L3 = 0x13, IC_UP, IC_RIGHT, IC_DOWN, IC_LEFT, IC_OPTIONS = 0x18, IC_OPTIONS2,
    IC_DISC = 0x20, IC_DISC_TOUCHPAD,
    // Flags encoded in d1_prompts_classify() return values for monochrome hold-button cutout overlays
    // (e.g. Mission Summary CONTINUE's pulsing white disc with a transparent Triangle cutout).
    // Fits within draw.c's u8 x->icon (value + 1).
    IC_CUTOUT_LIGHT = 0x40,
    IC_CUTOUT_DARK  = 0x80,
    IC_CUTOUT_MASK  = 0xC0,
};
// actions in settings.c
enum { A_FWD = D1_KEY_FWD, A_BACK = D1_KEY_BACK, A_LEFT = D1_KEY_LEFT, A_RIGHT = D1_KEY_RIGHT,
       A_JUMP = D1_KEY_JUMP, A_SPRINT = D1_KEY_SPRINT, A_CROUCH = D1_KEY_CROUCH, A_RELOAD = D1_KEY_RELOAD,
       A_USE = D1_KEY_INTERACT, A_ORBIT = D1_KEY_ORBIT, A_MELEE = D1_KEY_MELEE, A_GRENADE = D1_KEY_GRENADE,
       A_FIRE = D1_KEY_FIRE, A_AIM = D1_KEY_AIM, A_R3 = D1_KEY_R3, A_MENU = D1_KEY_MENU };

void d1_prompts_input(int pad) { atomic_store_explicit(&g_pad_last, pad, memory_order_relaxed); }

__attribute__((weak)) int d1_mouse_controller_layout_active(void);
__attribute__((weak)) int d1_mouse_vehicle_ctx(void);
__attribute__((weak)) int d1_mouse_in_vehicle(void);
__attribute__((weak)) int d1_mouse_in_sword(void);

static int keys_wanted(void) {
    if (d1_mouse_controller_layout_active && d1_mouse_controller_layout_active()) return 0;
    return g_debug || g_set.prompts == 1 || (g_set.prompts == 0 && !atomic_load_explicit(&g_pad_last, memory_order_relaxed));
}

// Whose buttons to show now: the keyboard's and mouse's, those of k_pad_sets[n - 1], or the game's own.
enum { BY_KEYS = -1, BY_GAME = 0 };
static atomic_int g_pad_set;
static int shown_by(void) { return keys_wanted() ? BY_KEYS : g_debug ? BY_GAME : atomic_load_explicit(&g_pad_set, memory_order_relaxed); }

// a key's name, short enough for a prompt; "" when unbound (or not plain ASCII)
static void key_label(u16 sc, char* out, size_t n) {
    switch (sc) {
    case 224: case 228: snprintf(out, n, "Ctrl"); return;
    case 225: case 229: snprintf(out, n, "Shift"); return;
    case 226: case 230: snprintf(out, n, "Alt"); return;
    case 57: snprintf(out, n, "Caps"); return;
    case D1_BIND_LMB: snprintf(out, n, "LMB"); return;
    case D1_BIND_RMB: snprintf(out, n, "RMB"); return;
    case D1_BIND_MMB: snprintf(out, n, "MMB"); return;
    case D1_BIND_MB4: snprintf(out, n, "M4"); return;
    case D1_BIND_MB5: snprintf(out, n, "M5"); return;
    case D1_BIND_MWU: snprintf(out, n, "MWU"); return;
    case D1_BIND_MWD: snprintf(out, n, "MWD"); return;
    }
    // (d1_key_name has one static buffer, shared with the panel: the simple keys are named here)
    if (sc >= 4 && sc <= 29) { snprintf(out, n, "%c", 'A' + sc - 4); return; }
    if (sc >= 30 && sc <= 38) { snprintf(out, n, "%c", '1' + sc - 30); return; }
    if (sc >= 58 && sc <= 69) { snprintf(out, n, "F%d", sc - 57); return; }
    if (sc >= 89 && sc <= 97) { snprintf(out, n, "Num %d", sc - 88); return; }
    snprintf(out, n, "%s", sc ? d1_key_name(sc) : "");
}
static void action_label(int a, int second, char* out, size_t n) {
    u16 k0 = g_set.keys[a][0], k1 = g_set.keys[a][1];
    key_label(second ? (k1 ? k1 : k0) : (k0 ? k0 : k1), out, n);
}

static int prompts_key_moves(u16 sc) {
    for (int m = A_FWD; m <= A_RIGHT; m++)
        if (g_set.keys[m][0] == sc || g_set.keys[m][1] == sc) return 1;
    return 0;
}

// The name for button icon U+E000+ic; "" leaves the icon. lone: the text is this icon alone (L1 and R1: a menu's tab mark).
static void icon_label(u32 ic, int lone, char* out, size_t n) {
    out[0] = 0;
    if (g_debug) { snprintf(out, n, "%04X", 0xE000 + ic); return; }
    int menu = d1_mouse_menu();
    int cursor_menu = g_set.mouse && d1_mouse_ui_mode() == D1_UI_MODE_CURSOR;
    int tabs = lone && cursor_menu;
    int in_veh = !menu && d1_mouse_in_vehicle && d1_mouse_in_vehicle();
    int in_sword = !menu && !in_veh && d1_mouse_in_sword && d1_mouse_in_sword();
    switch (ic) {
    case IC_CROSS:  // in menus a click selects (or Enter); in play the jump/exit-vehicle key
        if (menu && g_set.mouse) snprintf(out, n, "LMB");
        else action_label(in_veh ? D1_KEY_VEH_EXIT : A_JUMP, menu, out, n);
        break;
    case IC_CIRCLE:
        if (menu) snprintf(out, n, "Esc");
        else action_label(in_veh ? D1_KEY_VEH_HORN : A_CROUCH, 0, out, n);
        break;
    case IC_SQUARE:
        if (cursor_menu) {
            if (!prompts_key_moves(9)) snprintf(out, n, "F");
            else action_label(A_RELOAD, 0, out, n);
            break;
        }
        action_label(in_veh ? D1_KEY_VEH_EXIT : A_USE, 0, out, n);
        if (!out[0]) action_label(A_RELOAD, 0, out, n);
        break;
    case IC_TRIANGLE:
        // In menus with the mouse on, Triangle (Details, the results screen's Continue) is the right
        // button; in gameplay (Ghost Nav Mode GO TO ORBIT) it is Return to Orbit (O).
        if (menu && g_set.mouse) snprintf(out, n, "RMB");
        else action_label(A_ORBIT, 0, out, n);
        if (!out[0]) key_label(d1_spare_key(SPARE_TRIANGLE), out, n);
        break;
    case IC_R2: case IC_L2:
        if (ic == IC_R2 && cursor_menu && !prompts_key_moves(20)) { snprintf(out, n, "Q"); break; }
        if (ic == IC_L2 && cursor_menu) {
            action_label(A_USE, 0, out, n);
            if (!out[0]) key_label(d1_spare_key(SPARE_L2), out, n);
            break;
        }
        if (menu) { key_label(d1_spare_key(ic == IC_R2 ? SPARE_R2 : SPARE_L2), out, n); break; }
        if (in_veh) {
            int veh_ctx = d1_mouse_vehicle_ctx ? d1_mouse_vehicle_ctx() : 0;
            int act = (ic == IC_L2) ? D1_KEY_VEH_BOOST
                                    : ((veh_ctx & D1_VEH_CTX_ARMED) ? D1_KEY_VEH_FIRE : D1_KEY_VEH_BRAKE);
            action_label(act, 0, out, n);
            break;
        }
        if (in_sword) {
            action_label(ic == IC_R2 ? D1_KEY_SWORD_HEAVY : D1_KEY_SWORD_BLOCK, 0, out, n);
            break;
        }
        action_label(ic == IC_R2 ? A_FIRE : A_AIM, 0, out, n);
        if (!out[0] && g_set.mouse) snprintf(out, n, ic == IC_R2 ? "LMB" : "RMB");
        break;
    // With the mouse on, menus change tabs with Left/Right, not with the grenade and melee keys (input.c).
    case IC_L1:
        if (tabs) action_label(A_LEFT, 0, out, n);
        else if (in_veh) {
            action_label(D1_KEY_VEH_DODGE_L, 0, out, n);
            if (!out[0]) action_label(A_LEFT, 0, out, n);
        } else action_label(A_GRENADE, 0, out, n);
        break;
    case IC_R1:
        if (tabs) action_label(A_RIGHT, 0, out, n);
        else if (in_veh) {
            action_label(D1_KEY_VEH_DODGE_R, 0, out, n);
            if (!out[0]) action_label(A_RIGHT, 0, out, n);
        } else action_label(in_sword ? D1_KEY_SWORD_LIGHT : A_MELEE, 0, out, n);
        break;
    case IC_OPTIONS: action_label(A_MENU, 0, out, n); break;
    case IC_RSTICK: if (g_set.mouse) snprintf(out, n, "Mouse"); break;
    case IC_R3:  // the keys work in menus with a cursor only
        if (d1_mouse_ui_mode() == D1_UI_MODE_CURSOR) snprintf(out, n, "Shift");
        else if (!menu) action_label(A_R3, 0, out, n);
        break;
    case IC_L3:
        if (d1_mouse_ui_mode() == D1_UI_MODE_CURSOR) snprintf(out, n, "Ctrl");
        else if (!menu) action_label(A_SPRINT, 0, out, n);
        break;
    case IC_LSTICK: {
        char k[4][LABEL];
        static const int a[4] = {A_FWD, A_LEFT, A_BACK, A_RIGHT};
        int single = 1;
        for (int i = 0; i < 4; i++) { action_label(a[i], 0, k[i], LABEL); single &= strlen(k[i]) == 1; }
        if (single) snprintf(out, n, "%s%s%s%s", k[0], k[1], k[2], k[3]);
        else if (!strcmp(k[0], "Up")) snprintf(out, n, "Arrows");
        break;
    }
    }
}

// Another controller's buttons. A label for one is PAD_LABEL, the set and the icon it stands for; PAD_SIGN is its sign alone.
enum { PAD_LABEL = 1, PAD_SIGN = 2, PAD_LABEL_SET = '0', PAD_LABEL_ICON = 0x40 };
static int is_pad(const char* l) { return l[0] == PAD_LABEL || l[0] == PAD_SIGN; }
static const PadButton* pad_shows(int set, u32 ic) {
    static const u32 ps[0x20] = {
        [IC_CROSS] = B_CROSS, [IC_CIRCLE] = B_CIRCLE, [IC_SQUARE] = B_SQUARE, [IC_TRIANGLE] = B_TRIANGLE, [IC_TOUCHPAD2] = B_TOUCHPAD, [IC_TOUCHPAD] = B_TOUCHPAD,
        [IC_R2] = B_R2, [IC_L2] = B_L2, [IC_L1] = B_L1, [IC_R1] = B_R1, [IC_RSTICK] = B_RSTICK, [IC_R3] = B_R3, [IC_LSTICK] = B_LSTICK, [IC_L3] = B_L3,
        [IC_UP] = B_UP, [IC_RIGHT] = B_RIGHT, [IC_DOWN] = B_DOWN, [IC_LEFT] = B_LEFT, [IC_OPTIONS] = B_OPTIONS, [IC_OPTIONS2] = B_OPTIONS};
    return ic < 0x20 ? d1_padart_find(set - 1, ps[ic]) : NULL;
}
static const PadButton* pad_of(const char* l) { return pad_shows(l[1] - PAD_LABEL_SET, (u32)(l[2] - PAD_LABEL_ICON)); }
static void label_by(int by, u32 ic, int lone, char* out, size_t n) {
    if (by == BY_KEYS) { icon_label(ic, lone, out, n); return; }
    if (pad_shows(by, ic)) snprintf(out, n, "%c%c%c", PAD_LABEL, PAD_LABEL_SET + by, (int)(PAD_LABEL_ICON + ic));
    else out[0] = 0;
}
static int on_disc(u32 ic) { return ic <= IC_TOUCHPAD; }  // the game's icon has a disc behind it, and is dark itself
static const char* label_text(const char* l) { return is_pad(l) ? pad_of(l)->name : l; }

// The format for a button with a colour of its own, to be used in place of the game's for its disc and its icon.
static _Alignas(16) Fmt g_pad_fmt[PAD_SETS][0x20];
static float channel(u32 rgb, int c) { return (float)(rgb >> (16 - 8 * c) & 0xFF) / 255.0f; }
int d1_prompts_pad(const char* name) {
    int set = 0;
    for (int i = 0; name && i < PAD_SETS; i++)
        if (!strcmp(name, k_pad_sets[i].name)) set = i + 1;
    for (u32 ic = 0; set && ic < 0x20; ic++) {
        const PadButton* b = pad_shows(set, ic);
        Fmt* f = &g_pad_fmt[set - 1][ic];
        for (int c = 0; b && c < 3; c++) f->colour[c] = channel(b->rgb, c);
        f->colour[3] = 1;
        f->mode = 1;
    }
    if (atomic_exchange(&g_pad_set, set) != set) d1_log("[prompts] the controller's buttons shown: %s", set ? k_pad_sets[set - 1].name : "the game's own");
    return !name || set;
}

// ---- pictures ----
#define PIC_CHAR 0xEC00   // the character that stands for picture 0
#define PIC_GLYPH 0xF800  // and its glyph number (past any glyph of the game's fonts)
#define MAX_PIC 256
#define MAX_BMP 2048
static char g_pic[MAX_PIC][LABEL];  // what each picture shows; 0 is nothing at all, for the discs behind buttons
static atomic_int g_npic = 1;
static pthread_mutex_t g_pic_m = PTHREAD_MUTEX_INITIALIZER;

static int is_mouse(const char* l) {
    if (l[0] == '+' || l[0] == '-') l++;
    return !strcmp(l, "LMB") || !strcmp(l, "RMB") || !strcmp(l, "Mouse");
}
// the picture for a label, or -1 (no font to draw a key with, or too many)
static int pic_of(const char* label) {
    if (!is_mouse(label) && !is_pad(label + (label[0] == '+' || label[0] == '-')) && !g_font) return -1;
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
// The game's icon that a character of a text stands for: itself, or the one another controller's button is shown for.
u16 d1_prompts_icon(u16 ch) {
    int pic = ch - PIC_CHAR;
    return pic > 0 && pic < atomic_load(&g_npic) && is_pad(g_pic[pic]) ? (u16)(0xE000 + g_pic[pic][2] - PAD_LABEL_ICON) : ch;
}

// FreeType's FT_BitmapGlyphRec, as the game's version has it
typedef struct {
    u64 library, clazz;
    u32 format, pad0;
    s64 advance_x, advance_y;  // 16.16 pixels
    s32 left, top;
    s32 rows, width, pitch, pad1;
    u8* buffer;
    s16 num_grays;
    u8 pixel_mode, palette_mode;
    u32 pad2;
    u64 palette;
} BitmapGlyph;
_Static_assert(offsetof(BitmapGlyph, left) == 0x28 && offsetof(BitmapGlyph, buffer) == 0x40 && offsetof(BitmapGlyph, pixel_mode) == 0x4A, "FreeType's layout");

static float rbox(float x, float y, float hw, float hh, float r) {  // signed distance to a rounded box at 0,0
    float dx = fabsf(x) - hw + r, dy = fabsf(y) - hh + r;
    float ox = dx > 0 ? dx : 0, oy = dy > 0 ? dy : 0, in = dx > dy ? dx : dy;
    return sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - r;
}
static float cover(float d) { return d <= -0.5f ? 1 : d >= 0.5f ? 0 : 0.5f - d; }

// A mouse W by H around 0,0: its outline, and the button to press filled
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

// Draws picture `pic` for text of `size` pixels. In one colour, as all text here: a key is a solid
// cap with its name cut out, the mouse an outline with the button to press filled. A controller's button is as high as the game's icons.
static BitmapGlyph* pic_draw(int pic, int size) {
    BitmapGlyph* g = calloc(1, sizeof *g);
    if (!g) return NULL;
    g->format = 0x62697473;  // 'bits'
    g->num_grays = 256;
    g->pixel_mode = 2;  // 8-bit coverage
    if (!pic || size < 4) return g;
    const char* l = g_pic[pic];
    float S = (float)size, H = roundf(S * 0.94f), W, em = 0;
    int mouse = is_mouse(l), other = is_pad(l);
    if (mouse) W = roundf(S * 0.68f);
    else if (other) {
        H = S;
        W = (float)d1_padart_width(pad_of(l), size, l[0] == PAD_SIGN);
    } else {
        em = S * (strlen(l) > 1 ? 0.62f : 0.74f);
        W = roundf(d1_ui_label_width(l, em) + S * 0.44f);
        if (W < H) W = H;
    }
    int w = (int)W, h = (int)H;
    g->buffer = calloc((size_t)w * h, 1);
    if (!g->buffer) return g;
    if (other) d1_padart_text(pad_of(l), w, h, l[0] == PAD_SIGN, g->buffer);
    else if (mouse) {
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) g->buffer[y * w + x] = (u8)(mouse_cover(l, x + 0.5f - W / 2, y + 0.5f - H / 2, W, H, NULL) * 255 + 0.5f);
    } else {
        u8* text = calloc((size_t)w * h, 1);
        if (text) d1_ui_label_draw(l, em, (W - d1_ui_label_width(l, em)) / 2, H / 2 + em * 0.36f, text, w, h);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                float a = cover(rbox(x + 0.5f - W / 2, y + 0.5f - H / 2, W / 2, H / 2, S * 0.17f));
                g->buffer[y * w + x] = (u8)(a * (255 - (text ? text[y * w + x] : 0)) + 0.5f);
            }
        free(text);
    }
    g->rows = h; g->width = g->pitch = w;
    int side = (int)(S * (other ? 0.06f : 0.07f) + 0.5f);
    g->left = side;
    g->top = (int)roundf(S * 0.36f + H / 2);  // centred on the capitals
    g->advance_x = (s64)(w + 2 * side) << 16;
    return g;
}
// Kept for good: the game's glyph worker reads a bitmap some frames after it was looked up.
static BitmapGlyph* pic_glyph(int pic, int size) {
    static struct { int pic, size; BitmapGlyph* g; } c[MAX_BMP];
    static int n;
    pthread_mutex_lock(&g_pic_m);
    BitmapGlyph* g = NULL;
    for (int i = 0; i < n && !g; i++) if (c[i].pic == pic && c[i].size == size) g = c[i].g;
    if (!g && n < MAX_BMP && pic < atomic_load(&g_npic) && (g = pic_draw(pic, size))) { c[n].pic = pic; c[n].size = size; c[n++].g = g; }
    pthread_mutex_unlock(&g_pic_m);
    return g;
}

// The icon a part is (its code less U+E000), or -1.
static int icon_of(const Part* p) {
    if ((p->flags & 3) || p->chars != 1 || !p->bytes || !p->text) return -1;
    const u8* t = (const u8*)p + 8 + p->text;
    u32 c;
    if (!(p->flags & 4)) c = t[0] | t[1] << 8;
    else if (t[0] < 0x80) c = t[0];
    else if ((t[0] & 0xE0) == 0xC0) c = (t[0] & 0x1Fu) << 6 | (t[1] & 0x3F);
    else if ((t[0] & 0xF0) == 0xE0) c = (t[0] & 0xFu) << 12 | (t[1] & 0x3Fu) << 6 | (t[2] & 0x3F);
    else return -1;
    c = (c + p->shift) & 0xFFFF;
    return c >= 0xE000 && c < 0xE040 ? (int)(c - 0xE000) : -1;
}
static int face_named(void) {  // all four face buttons have a key: their discs can go
    for (u32 i = IC_CROSS; i <= IC_TRIANGLE; i++) { char l[LABEL - 2]; icon_label(i, 0, l, sizeof l); if (!l[0]) return 0; }
    return 1;
}
static int is_disc(int ic) { return ic == IC_DISC || ic == IC_DISC_TOUCHPAD; }  // the coloured disc drawn behind a button

static void note_unmapped(int ic) {
    static u64 told;
    if (is_disc(ic) || told >> ic & 1) return;
    told |= 1ull << ic;
    d1_log("[prompts] button icon U+%04X has nothing to show in its place: left as the game's", 0xE000 + ic);
}

// The record to show for rec: itself, or our copy with names for its icons.
static u64 swap(u64 rec) {
    int by = rec ? shown_by() : BY_GAME;
    if (by == BY_GAME) return rec;
    const Rec* r = (const Rec*)rec;
    u32 n = r->count;
    if (!n || n > MAX_PARTS || !r->parts) return rec;
    const Part* p = (const Part*)(rec + r->parts);
    u32 i = 0;
    while (i < n && icon_of(&p[i]) < 0) i++;
    if (i == n) return rec;  // no icons: nearly every string

    // built here first (offsets as addresses), then written to a ring entry unless that one is the same already
    struct { Part p[MAX_PARTS]; char label[MAX_PARTS][LABEL]; } b;
    u32 out = 0;
    int named = 0;
    for (i = 0; i < n; i++) {
        int ic = icon_of(&p[i]);
        char name[LABEL - 2] = "";
        if (ic >= 0) {
            if (is_disc(ic) && !g_debug && i + 1 < n) {  // goes with its button's icon
                int nx = icon_of(&p[i + 1]);
                char nn[LABEL - 2] = "";
                if (nx >= 0 && !is_disc(nx)) label_by(by, (u32)nx, 0, nn, sizeof nn);
                if (nn[0]) continue;
            } else if (by == BY_KEYS && !g_debug && g_pics && g_font && (ic == IC_R3 || ic == IC_L3)) {
                // Keep R3/L3 raw in string records so d1mouse.c's Button Layout scan sees them;
                // on_char() -> loose_icon() substitutes the PC keycap at glyph lookup instead.
            } else {
                label_by(by, (u32)ic, n == 1, name, sizeof name);
                if (!name[0]) note_unmapped(ic);
            }
        }
        Part* q = &b.p[out];
        memset(b.label[out], 0, LABEL);
        *q = p[i];
        if (name[0]) {
            // as text without a font of ours. L1 and R1 alone are the marks beside the menus' tabs, one
            // icon wide: no brackets there
            int bare = n == 1 && (ic == IC_L1 || ic == IC_R1) && !g_debug, pic = g_pics && !g_debug ? pic_of(name) : -1, l;
            q->fmt = 0;  // the default look (the icon's own is for the symbol font's size and colour)
            if (by > 0) {  // another controller's button: in its own colour, or in the icon's
                if (pad_shows(by, (u32)ic)->rgb) q->fmt = (s64)&g_pad_fmt[by - 1][ic];
                else if (p[i].fmt && !on_disc((u32)ic)) q->fmt = (s64)&p[i] + p[i].fmt;
            }
            if (pic > 0) {
                u32 c = PIC_CHAR + (u32)pic;
                l = snprintf(b.label[out], LABEL, "%c%c%c", 0xE0 | c >> 12, 0x80 | (c >> 6 & 0x3F), 0x80 | (c & 0x3F));
                q->chars = 1;
            } else q->chars = (u16)(l = snprintf(b.label[out], LABEL, bare ? "%s" : "[%s]", label_text(name)));
            q->bytes = (u16)l;
            q->shift = 0;
            q->flags |= 4;
            named++;
        } else {
            q->fmt = p[i].fmt ? (s64)&p[i] + p[i].fmt : 0;
            q->text = p[i].text ? (s64)&p[i] + 8 + p[i].text : 0;
        }
        out++;
    }
    if (!named) return rec;

    pthread_mutex_lock(&g_lock);
    u32 h = (u32)((rec * 0x9E3779B97F4A7C15ull) >> 52);
    Copy* c = g_seen[h].rec == rec ? &g_copy[g_seen[h].at] : NULL;
    for (int again = c == NULL; ; again = 1) {
        if (again) { g_seen[h].rec = rec; g_seen[h].at = g_next; c = &g_copy[g_next]; g_next = (g_next + 1) % NCOPY; }
        // offsets for this place
        static Part t[MAX_PARTS];
        for (i = 0; i < out; i++) {
            t[i] = b.p[i];
            if (t[i].fmt) t[i].fmt -= (s64)&c->p[i];
            if (b.label[i][0]) t[i].text = (s64)c->label[i];
            if (t[i].text) t[i].text -= (s64)&c->p[i] + 8;
        }
        if (!again) {
            if (c->r.count == out && !memcmp(c->p, t, out * sizeof *t) && !memcmp(c->label, b.label, out * LABEL)) break;
            continue;  // changed (or reused since): a fresh entry, as another thread may be reading this one
        }
        c->r.parts = (s64)((u64)c->p - (u64)c);
        c->r.count = out;
        memcpy(c->p, t, out * sizeof *t);
        memcpy(c->label, b.label, out * LABEL);
        break;
    }
    pthread_mutex_unlock(&g_lock);
    return (u64)c;
}

static void on_rax(u64* r, float* x) { (void)x; r[15] = swap(r[15]); }
static void on_r12(u64* r, float* x) { (void)x; r[4] = swap(r[4]); }

// ---- glyphs ----
// The picture for an icon that isn't from a swapped string; 0 is the blank one, -1 leaves the icon.
static int loose_icon(u32 ch, const char* where) {
    if (ch < 0xE000 || ch >= 0xE040 || g_debug) return -1;
    int ic = (int)(ch - 0xE000), by = shown_by();
    if (by == BY_GAME) return -1;
    if (is_disc(ic)) return by > 0 || face_named() ? 0 : -1;
    char name[LABEL - 2];
    label_by(by, (u32)ic, 0, name, sizeof name);
    if (!name[0]) { note_unmapped(ic); return -1; }
    static atomic_ullong told;
    if (!(atomic_fetch_or(&told, 1ull << ic) >> ic & 1)) d1_log("[prompts] button icon U+%04X in %s: shown as %s", ch, where, label_text(name));
    return pic_of(name);
}
// The same at the last moment, when its colour can't be changed any more, and that is dark for the disc behind it. For another
// controller's button the game's disc stays, with another sign on it.
static int late_icon(u32 ch) {
    int pic = loose_icon(ch, "text built by the game's code");
    if (pic < 0 || shown_by() <= 0 || !(pic == 0 || on_disc(ch - 0xE000))) return pic;
    if (!pic) return -1;
    char sign[LABEL];
    snprintf(sign, sizeof sign, "%s", g_pic[pic]);
    if (is_pad(sign)) sign[0] = PAD_SIGN;
    return pic_of(sign);
}

static atomic_ullong g_drawn[4];  // symbols U+E000 to U+E0FF drawn as text so far
// With a frame capture: which button icons are text. One on screen that isn't listed is a texture.
void d1_prompts_report(void) {
    char s[1400] = "";
    size_t n = 0;
    for (u32 i = 0; i < 256; i++)
        if (atomic_load(&g_drawn[i / 64]) >> (i % 64) & 1) n += (size_t)snprintf(s + n, sizeof s - n, " %04X", 0xE000 + i);
    d1_log("[prompts] symbols drawn as text so far:%s", n ? s : " none");
}

static __thread int t_char, t_glyph, t_size;  // the picture being looked up on this thread, plus 1

// 0x8D75FF: edx = the character, about to be looked up in the text's fonts
static void on_char(u64* r, float* x) {
    (void)x;
    u32 ch = (u32)r[13] & 0xFFFF;
    if (ch >= 0xE000 && ch < 0xE100) atomic_fetch_or(&g_drawn[(ch & 0xFF) / 64], 1ull << (ch & 63));
    int pic = ch >= PIC_CHAR && ch < PIC_CHAR + MAX_PIC ? (int)(ch - PIC_CHAR) : late_icon(ch);
    t_char = pic + 1;
    if (pic >= 0) r[13] = 'M';  // any letter: gives the text's own font, for the line's height
}
// 0x8D7617: found; [rbp-0x3C] = its glyph number
static void on_char_found(u64* r, float* x) {
    (void)x;
    if (t_char) *(u32*)(r[11] - 0x3C) = PIC_GLYPH + (u32)t_char - 1;
    t_char = 0;
}
// 0x8D7920: rsi = {u16 font, u16 size}, edx = glyph number
static void on_glyph(u64* r, float* x) {
    (void)x;
    u32 g = (u32)r[13];
    t_glyph = 0;
    if (g < PIC_GLYPH || g >= PIC_GLYPH + MAX_PIC) return;
    t_glyph = (int)(g - PIC_GLYPH) + 1;
    t_size = ((const u16*)r[10])[1];
    r[13] = 0;  // a glyph every font has: what the cache counts and the game releases later
}
// 0x8D7983: al = looked up, [rbp-0x38] = the FT_Glyph
static void on_glyph_found(u64* r, float* x) {
    (void)x;
    if (t_glyph && (r[15] & 0xFF)) {
        BitmapGlyph* g = pic_glyph(t_glyph - 1, t_size);
        if (g) *(u64*)(r[11] - 0x38) = (u64)g;
    }
    t_glyph = 0;
}

// a finished list of runs: `head` is its {first, ...}
static void fix_runs(u64 head) {
    if (!head) return;
    int left = 256;
    for (u64 l = *(u64*)head; l && l != head && left--; l = *(u64*)l) {
        u64 run = l - 0x48;
        u16* t = *(u16**)(run + 0x38);
        u32 n = *(u32*)(run + 0x40);
        if (!t || n > 1024) continue;
        int only = 1;  // nothing in it but icons
        for (u32 i = 0; i < n && t[i]; i++) only &= t[i] >= 0xE000 && t[i] < 0xE040;
        for (u32 i = 0; i < n && t[i]; i++) {
            // World/Ghost text prompts built in code (0xA66A52 / 0x9B6D58) also expose Square
            // (Interact) and Triangle (Go to Orbit) visibility even when not drawn as textures.
            u16 icon = d1_prompts_icon(t[i]);
            if (icon == 0xE002u)
                atomic_store_explicit(&g_square_prompt_ms, prompts_ms(), memory_order_relaxed);
            else if (icon == 0xE003u)
                atomic_store_explicit(&g_orbit_prompt_ms, prompts_ms(), memory_order_relaxed);
            int pic = loose_icon(t[i], "a prompt in the world");
            if (pic < 0) continue;
            t[i] = (u16)(PIC_CHAR + pic);
            if (!pic) continue;
            u32 rgb = is_pad(g_pic[pic]) ? pad_of(g_pic[pic])->rgb : 0;
            if (is_pad(g_pic[pic]) && (!only || (!rgb && !on_disc(icon - 0xE000u)))) continue;  // the colour it has is right
            *(u32*)(run + 0x18) = 1;
            for (int k = 0; k < 4; k++) ((float*)(run + 0x1C))[k] = rgb && k < 3 ? channel(rgb, k) : 1.0f;
        }
    }
}
static void on_runs_a(u64* r, float* x) { (void)x; fix_runs(*(u64*)(r[11] - 0x50)); }
static void on_runs_b(u64* r, float* x) { (void)x; fix_runs(*(u64*)(r[11] - 0x858)); }

// ---- button textures (draw.c) ----
// Hold prompts (Ghost nav menu, "Approach", "Summon Vehicle", Mission Summary "CONTINUE") draw the
// face button as RGBA8 textures: a base grey disc with the shape in its PlayStation colour, plus a
// monochrome (white or dark-grey) disc with a transparent button-shape cutout pulsed on top for the
// idle blink animation. Classify n*n pictures into IC_CROSS..IC_TRIANGLE (with IC_CUTOUT_LIGHT or
// IC_CUTOUT_DARK set for monochrome cutouts), or -1.
static int spread(const u8* p) {  // how coloured a pixel is
    int hi = p[0] > p[1] ? p[0] : p[1], lo = p[0] < p[1] ? p[0] : p[1];
    return (p[2] > hi ? p[2] : hi) - (p[2] < lo ? p[2] : lo);
}
// Where a colour is on the colour circle, in degrees (red 0, green 120, blue 240), or -1 for a pale or grey one
static int hue_of(int r, int g, int b) {
    int hi = r > g ? r : g, lo = r < g ? r : g;
    if (b > hi) hi = b;
    if (b < lo) lo = b;
    int d = hi - lo;
    if (d * 3 < hi) return -1;
    int h = hi == r ? 60 * (g - b) / d : hi == g ? 120 + 60 * (b - r) / d : 240 + 60 * (r - g) / d;
    return h < 0 ? h + 360 : h;
}

static float outline_dist(int k, int x0, int y0, int x1, int y1, const u8* mask, int n, int in) {
    static const float line[4][8] = {
        {0, 0, 1, 1, 1, 0, 0, 1}, {0}, {0, 0, 1, 0, 1, 1, 0, 1}, {0.5f, 0, 1, 1, 0, 1, 0.5f, 0},
    };
    static const int steps = 64;
    int w = x1 - x0 + 1, h = y1 - y0 + 1;
    float at[64][2];
    for (int i = 0; i < steps; i++) {
        float t = (float)i / (float)steps;
        const float* l = line[k - IC_CROSS];
        if (k == IC_CIRCLE) {
            at[i][0] = 0.5f + 0.5f * cosf(t * 6.2832f);
            at[i][1] = 0.5f + 0.5f * sinf(t * 6.2832f);
        } else if (k == IC_CROSS) {  // two lines
            const float* e = l + (i & 1) * 4;
            at[i][0] = e[0] + (e[2] - e[0]) * t;
            at[i][1] = e[1] + (e[3] - e[1]) * t;
        } else {  // a closed line through the points
            int c = k == IC_SQUARE ? 4 : 3, j = (int)(t * (float)c), m = (j + 1) % c;
            float f = t * (float)c - (float)j;
            at[i][0] = l[j * 2] + (l[m * 2] - l[j * 2]) * f;
            at[i][1] = l[j * 2 + 1] + (l[m * 2 + 1] - l[j * 2 + 1]) * f;
        }
        at[i][0] = (float)x0 + (0.05f + at[i][0] * 0.9f) * (float)w;  // (the line's middle is a little inside the box)
        at[i][1] = (float)y0 + (0.05f + at[i][1] * 0.9f) * (float)h;
    }
    float near_px[64], sum_px = 0, sum_line = 0;
    for (int i = 0; i < steps; i++) near_px[i] = 1e9f;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            if (!mask[y * n + x]) continue;
            float m = 1e9f;
            for (int i = 0; i < steps; i++) {
                float dx = (float)x + 0.5f - at[i][0], dy = (float)y + 0.5f - at[i][1], d = dx * dx + dy * dy;
                if (d < m) m = d;
                if (d < near_px[i]) near_px[i] = d;
            }
            sum_px += m;
        }
    for (int i = 0; i < steps; i++) sum_line += near_px[i];
    return (sum_px / (float)in + sum_line / (float)steps) / (float)(w * h);
}

static int classify_cutout(const u8* p, int n, int* out_in, int* out_luma) {
    // Corners must be transparent (circular disc silhouette).
    if (p[3] > 64 || p[(n - 1) * 4 + 3] > 64 ||
        p[((n - 1) * n) * 4 + 3] > 64 || p[((n - 1) * n + n - 1) * 4 + 3] > 64)
        return -1;
    float cx = (float)n * 0.5f, cy = (float)n * 0.5f, r_max = 0.0f;
    int op_n = 0, col_n = 0, luma_sum = 0;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            const u8* q = p + (y * n + x) * 4;
            if (q[3] > 128) {
                op_n++;
                if (spread(q) > 24) col_n++;
                luma_sum += ((int)q[0] + q[1] + q[2]) / 3;
                float dist = hypotf((float)x + 0.5f - cx, (float)y + 0.5f - cy);
                if (dist > r_max) r_max = dist;
            }
        }
    // Must be a flat monochrome disc (>95% neutral pixels, centered radius).
    if (!op_n || col_n * 20 > op_n) return -1;
    if (r_max < (float)n * 0.36f || r_max > (float)n * 0.54f) return -1;
    int mean_luma = luma_sum / op_n;

    u8 mask[128 * 128];
    memset(mask, 0, (size_t)n * (size_t)n);
    int within16 = 0, rim_tot = 0, rim_op = 0, disc_tot = 0, disc_op = 0;
    int x0 = n, y0 = n, x1 = -1, y1 = -1, hole_n = 0;
    float r_in = r_max - 1.5f;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            const u8* q = p + (y * n + x) * 4;
            float dist = hypotf((float)x + 0.5f - cx, (float)y + 0.5f - cy);
            if (q[3] > 128) {
                int lum = ((int)q[0] + q[1] + q[2]) / 3;
                if (abs(lum - mean_luma) <= 16) within16++;
            }
            if (dist >= 0.82f * r_max && dist <= 0.95f * r_max) {
                rim_tot++;
                if (q[3] > 128) rim_op++;
            }
            if (dist <= r_in) {
                disc_tot++;
                if (q[3] > 128) disc_op++;
                else if (q[3] < 128) {
                    mask[y * n + x] = 1;
                    hole_n++;
                    if (x < x0) x0 = x;
                    if (x > x1) x1 = x;
                    if (y < y0) y0 = y;
                    if (y > y1) y1 = y;
                }
            }
        }
    // Reject drop-shadowed/shaded icons, hollow rings, and solid discs with no cutout.
    if (within16 * 100 < op_n * 95) return -1;
    if (!rim_tot || rim_op * 100 < rim_tot * 80) return -1;
    if (!disc_tot || disc_op * 100 < disc_tot * 55) return -1;
    if (!hole_n) return -1;

    int w = x1 - x0 + 1, h = y1 - y0 + 1;
    if (w < n / 4 || h < n / 4 || w > n * 7 / 8 || h > n * 7 / 8 || abs(w - h) > n / 6) return -1;
    if (abs(x0 + x1 + 1 - n) > n / 5 || abs(y0 + y1 + 1 - n) > n / 4) return -1;
    if (hole_n < w * h / 8 || hole_n > w * h * 7 / 10) return -1;

    int best = -1;
    float best_d = 0.0045f;
    for (int k = IC_CROSS; k <= IC_TRIANGLE; k++) {
        float d = outline_dist(k, x0, y0, x1, y1, mask, n, hole_n);
        if (d < best_d) { best_d = d; best = k; }
    }
    if (best < 0) return -1;
    *out_in = hole_n;
    *out_luma = mean_luma;
    return best | (mean_luma >= 160 ? IC_CUTOUT_LIGHT : IC_CUTOUT_DARK);
}

int d1_prompts_classify(const u8* p, int n) {
    // the game's are 42 wide. Two of its icons, 96 wide, look alike: a blue knife across a lightning, and a red ring
    if (n < 30 || n > 64) return -1;
    u8 mask[128 * 128];
    memset(mask, 0, (size_t)n * (size_t)n);
    int x0 = n, y0 = n, x1 = -1, y1 = -1, in = 0, sum[3] = {0};
#define SHAPE(X, Y) (p[((Y) * n + (X)) * 4 + 3] > 128 && spread(p + ((Y) * n + (X)) * 4) > 50)
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            if (SHAPE(x, y)) {
                mask[y * n + x] = 1;
                in++;
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
                for (int c = 0; c < 3; c++) sum[c] += p[(y * n + x) * 4 + c];
            }
        }
#undef SHAPE
    // each picture is logged once: the game loads the same ones again and again (one thread at a time gets here)
    static u64 said[64];
    static int nsaid;
    static const char* const names[] = {"cross", "circle", "square", "triangle"};
    if (!in) {
        int hole_n = 0, luma = 0;
        int cut = classify_cutout(p, n, &hole_n, &luma);
        if (cut < 0) return -1;
        u64 it = (u64)hole_n << 32 | (u32)n << 24 | (u32)luma << 16 | (u32)luma << 8 | (u32)luma;
        for (int i = 0; i < nsaid; i++) if (said[i] == it) return cut;
        if (nsaid < 64) {
            said[nsaid++] = it;
            d1_log("[prompts] button cutout texture %dx%d: %s (%s), luma %d",
                   n, n, names[(cut & ~IC_CUTOUT_MASK) - IC_CROSS],
                   (cut & IC_CUTOUT_LIGHT) ? "pulse" : "dark", luma);
        }
        return cut;
    }
    int w = x1 - x0 + 1, h = y1 - y0 + 1;
    if (w < n / 4 || h < n / 4 || w > n * 7 / 8 || h > n * 7 / 8 || abs(w - h) > n / 6) return -1;
    if (abs(x0 + x1 + 1 - n) > n / 5 || abs(y0 + y1 + 1 - n) > n / 4) return -1;  // not in the middle
    if (in < w * h / 8 || in > w * h * 7 / 10) return -1;
    if (p[3] > 64 || p[(n - 1) * 4 + 3] > 64) return -1;  // the disc leaves the corners empty
    int R = sum[0] / in, G = sum[1] / in, B = sum[2] / in, hue = hue_of(R, G, B);
    // each button has its own part of the colour circle (degrees, from..to), pale colours have none. In the
    // game the square is near 340 and the triangle near 185; the pad's own are 0, 300, 210 and 155.
    static const s16 hues[4][2] = {{198, 240}, {325, 372}, {285, 358}, {140, 200}};
    int best = -1;
    float best_d = 0.0075f, near_d = 9;  // of the box's size, squared
    for (int k = IC_CROSS; k <= IC_TRIANGLE; k++) {
        const s16* own = hues[k - IC_CROSS];
        if (hue < 0 || !((hue >= own[0] && hue <= own[1]) || hue + 360 <= own[1])) continue;
        float d = outline_dist(k, x0, y0, x1, y1, mask, n, in);
        if (d < near_d) near_d = d;
        if (d < best_d) { best_d = d; best = k; }
    }
    u64 it = (u64)in << 32 | (u32)n << 24 | (u32)R << 16 | (u32)G << 8 | (u32)B;
    for (int i = 0; i < nsaid; i++) if (said[i] == it) return best;
    if (nsaid == 64) return best;
    said[nsaid++] = it;
    if (best >= 0) d1_log("[prompts] button texture %dx%d: %s, colour %d %d %d", n, n, names[best - IC_CROSS], R, G, B);
    else if (near_d < 9)
        d1_log("[prompts] no button: %dx%d picture, colour %d %d %d, shape %dx%d at %d,%d, %d pixels, off by %.4f", n, n, R, G, B, w, h, x0, y0, in, near_d);
    else
        d1_log("[prompts] no button, by its colour: %dx%d picture, colour %d %d %d, shape %dx%d at %d,%d, %d pixels", n, n, R, G, B, w, h, x0, y0, in);
    return best;
}
// The picture to show for that button now, or -1 for the game's own.
// Always records live hold-prompt visibility (for Interact vs Reload & Return to Orbit) even under gamepad.
int d1_prompts_button(int button) {
    if (button < 0) return -1;
    int base = button & ~IC_CUTOUT_MASK;
    int cutout = button & IC_CUTOUT_MASK;
    if (base == IC_SQUARE && !d1_mouse_menu())
        atomic_store_explicit(&g_square_prompt_ms, prompts_ms(), memory_order_relaxed);
    else if (base == IC_TRIANGLE)
        atomic_store_explicit(&g_orbit_prompt_ms, prompts_ms(), memory_order_relaxed);
    int by = shown_by();
    if (!g_on || g_debug || by == BY_GAME) return -1;
    char name[LABEL - 2];
    label_by(by, (u32)base, 0, name, sizeof name);
    if (!name[0]) { note_unmapped(base); return -1; }
    if (cutout) {
        char key[LABEL];
        snprintf(key, sizeof key, "%c%s", (cutout & IC_CUTOUT_LIGHT) ? '+' : '-', name);
        return pic_of(key);
    }
    return pic_of(name);
}
// Draws it, n*n RGBA: another controller's button, a light key with a dark name, a mouse, or a matching cutout pulse/dark
// overlay ('+' / '-' prefix) so hold-button blink animations pulse the PC keycap rather than
// flashing a PS4 face-button silhouette over it.
void d1_prompts_button_draw(int pic, u8* out, int n) {
    const char* l = g_pic[pic];
    int cutout = 0;
    if (l[0] == '+') { cutout = 1; l++; }
    else if (l[0] == '-') { cutout = 2; l++; }
    if (is_pad(l)) { d1_padart_button(pad_of(l), n, cutout == 1 ? PA_PRESSED : cutout ? PA_OFF : PA_READY, out); return; }
    float N = (float)n, W, H, em = 0;
    int mouse = is_mouse(l);
    u8* text = calloc((size_t)n * n, 1);
    if (mouse) { H = N * 0.86f; W = H * 0.72f; }
    else {
        int one = strlen(l) == 1;
        em = N * (one ? 0.62f : 0.46f);
        float w = d1_ui_label_width(l, em), most = N * 0.86f;
        if (w > most) { em *= most / w; w = most; }
        H = N * (one ? 0.80f : 0.66f);
        W = w + N * 0.14f;
        if (W < N * 0.80f) W = N * 0.80f;
        if (text) d1_ui_label_draw(l, em, (N - w) / 2, N / 2 + em * 0.36f, text, n, n);
    }
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            float px = x + 0.5f - N / 2, py = y + 0.5f - N / 2, a, v;
            if (mouse) {
                float body, m = mouse_cover(l, px, py, W, H, &body);
                if (cutout) {
                    a = body * (1.0f - m) * (cutout == 1 ? 0.85f : 1.0f);
                    v = cutout == 1 ? 255.0f : 74.0f;
                } else {
                    a = body * (m > 0.8f ? 1 : 0.8f + m * 0.2f);
                    v = 48 + m * 190;
                }
            } else {
                float inside = cover(rbox(px, py, W / 2, H / 2, N * 0.13f));
                float glyph = text ? (text[y * n + x] / 255.0f) : 0.0f;
                if (cutout) {
                    a = inside * (1.0f - glyph) * (cutout == 1 ? 0.85f : 1.0f);
                    v = cutout == 1 ? 255.0f : 74.0f;
                } else {
                    a = inside;
                    v = 236 - glyph * 200;
                }
            }
            u8* q = out + (y * n + x) * 4;
            q[0] = q[1] = q[2] = (u8)lrintf(v);
            q[3] = (u8)lrintf(a * 255.0f);
        }
    free(text);
}

int d1_prompts_available(void) { return g_on; }

void d1_prompts_install(void) {
    const char* e = getenv("D1_PROMPTS_DEBUG");
    g_debug = e && *e == '1';
    if (!d1_module_by_addr(0x400000 + 0x8D5212)) return;
    g_copy = calloc(NCOPY, sizeof *g_copy);
    if (!g_copy) return;
    // pop rbx; ret; padding   (every way out of the first lookup)
    static const u8 a[] = {0x5B, 0xC3, 0x66, 0x66, 0x66};
    // mov rax, r12; add rsp, 8   (every way out of the second)
    static const u8 b[] = {0x4C, 0x89, 0xE0, 0x48, 0x83, 0xC4, 0x08};
    int ok = d1_detour(0x8D5212, a, sizeof a, on_rax), ok2 = d1_detour(0x8D5359, b, sizeof b, on_r12);
    g_on = ok && ok2;
    static const u8 c1[] = {0x48, 0x8D, 0x4D, 0xC2, 0x4C, 0x8D, 0x45, 0xC4};                    // lea rcx, [rbp-0x3E]; lea r8, [rbp-0x3C]
    static const u8 c2[] = {0x48, 0x89, 0x5D, 0x90, 0x4C, 0x8D, 0xBB, 0xD0, 0x10, 0x00, 0x00};  // mov [rbp-0x70], rbx; lea r15, [rbx+0x10D0]
    static const u8 g1[] = {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57};                                // push rbp; mov rbp, rsp; push r15
    static const u8 g2[] = {0x88, 0xC1, 0x30, 0xC0, 0x84, 0xC9};                                // mov cl, al; xor al, al; test cl, cl
    static const u8 ra[] = {0x4C, 0x8B, 0xBD, 0xE8, 0xFE, 0xFF, 0xFF};                          // mov r15, [rbp-0x118]
    static const u8 rb[] = {0x48, 0x8B, 0x83, 0xD0, 0x00, 0x00, 0x00};                          // mov rax, [rbx+0xD0]
    // from the last step to the first: a glyph number of ours is only made where its bitmap can be had
    if (g_on && d1_detour(0x8D7983, g2, sizeof g2, on_glyph_found) && d1_detour(0x8D7920, g1, sizeof g1, on_glyph) &&
        d1_detour(0x8D7617, c2, sizeof c2, on_char_found) && d1_detour(0x8D75FF, c1, sizeof c1, on_char)) {
        g_pics = 1;
        g_font = d1_ui_label_width("M", 16) > 0;  // (finds the font now, not during play)
        if (!d1_detour(0xA66A52, ra, sizeof ra, on_runs_a) || !d1_detour(0x9B6D58, rb, sizeof rb, on_runs_b))
            d1_log("[prompts] prompts in the world keep the controller's colours");
    }
    if (g_on) d1_log("[prompts] button prompts: %s (F10 > Controls)", g_debug ? "icon codes (D1_PROMPTS_DEBUG)" :
                     g_set.prompts == 1 ? "keyboard and mouse" : g_set.prompts == 2 ? "controller" : "whichever was used last");
    else d1_log("[prompts] key names in prompts not available: the text lookups aren't what build 56578 has");
    if (g_on && !g_pics) d1_log("[prompts] key pictures not available: keys are shown as text");
}
