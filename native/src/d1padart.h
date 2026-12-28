// SPDX-License-Identifier: GPL-2.0-or-later AND MIT
// d1native: the buttons of other controllers as pictures, for the game's prompts (d1prompts.c). Lines, circles and letters drawn anew
// for every size: no picture files, nobody else's artwork, and no maker's sign.
//
// The way they are drawn (shapes as distances, the letters' strokes, the three states of a button) comes from RubiconVR's
// src/ui/ButtonArt.h, in C and with other shapes:
//
//   MIT License. Copyright (c) 2026 endynamoo
//
//   Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files
//   (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge,
//   publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do
//   so, subject to the following conditions: The above copyright notice and this permission notice shall be included in all copies or
//   substantial portions of the Software.
//   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
//   MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE
//   FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
//   WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
//
// Another controller is another table at the end of this file, and its name in mods/button-icons/mod.json.
#pragma once
#include <math.h>
#include <string.h>
#include "d1.h"
#include "pad_map.h"

// What a button looks like: its body, and the sign on it. The signs of a body for the right hand start with an R: it is mirrored.
enum {
    PA_DISC,     // a filled disc
    PA_RING,     // a ring
    PA_OVAL,     // a small wide button
    PA_PLATE,    // a plate as wide as its word
    PA_POINTER,  // the same, pointed to the right
    PA_BUMPER_360, PA_TRIGGER_360, PA_BUMPER_ONE, PA_TRIGGER_ONE, PA_BUMPER_PS3, PA_TRIGGER_PS3,
    PA_STICK,    // a stick from above, with four arrows
    PA_CROSS,    // a d-pad in one piece, the way of the sign filled
    PA_ARMS,     // a d-pad in four pieces
};
// Signs: capitals and digits as they are; x o q t: PlayStation's cross, circle, square and triangle; < > ^ v: arrows, or a d-pad's way;
// = three lines (menu); # two windows (view); + and - as they are.
typedef struct { const char* name; u8 body; const char* sign; u32 rgb; } PadButton;  // rgb 0: no colour of its own
typedef struct { const char* name; PadButton b[PAD_CONTROLS]; } PadSet;

typedef struct { float x, y; } PaPt;
static inline float pa_clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline float pa_segment(PaPt p, float ax, float ay, float bx, float by) {
    float px = p.x - ax, py = p.y - ay, vx = bx - ax, vy = by - ay, all = vx * vx + vy * vy;
    float t = all > 0 ? pa_clamp((px * vx + py * vy) / all, 0, 1) : 0;
    return hypotf(px - vx * t, py - vy * t);
}
static inline float pa_box(PaPt p, float hw, float hh, float round) {  // below 0 inside, as all of these
    float x = fabsf(p.x) - hw + round, y = fabsf(p.y) - hh + round;
    return hypotf(fmaxf(x, 0), fmaxf(y, 0)) + fminf(fmaxf(x, y), 0) - round;
}
static inline float pa_shape(PaPt p, const float (*v)[2], int n, float round) {  // any outline, its corners rounded outwards
    float d = 1e9f;
    int in = 0;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        d = fminf(d, pa_segment(p, v[j][0], v[j][1], v[i][0], v[i][1]));
        if ((v[i][1] > p.y) != (v[j][1] > p.y) && p.x < (v[j][0] - v[i][0]) * (p.y - v[i][1]) / (v[j][1] - v[i][1]) + v[i][0]) in = !in;
    }
    return (in ? -d : d) - round;
}
static inline float pa_arrow(PaPt p, char way, float half, float deep) {  // its point is `deep` in front of its middle, its foot as far behind
    float x = way == '<' ? -p.x : way == '>' ? p.x : way == '^' ? -p.y : p.y, y = way == '<' || way == '>' ? p.y : p.x;
    const float v[3][2] = {{deep, 0}, {-deep, -half}, {-deep, half}};
    return pa_shape((PaPt){x, y}, v, 3, 0);
}

// The strokes of a letter, 100 high, y down, its middle at 0,0. An arc goes clockwise from one angle to the other (0: right, 90: down).
typedef struct { char what; u8 arc; s16 v[5]; } PaStroke;  // a line: x0 y0 x1 y1; an arc: x y, radius, from, to
#define PL(c, ...) {c, 0, {__VA_ARGS__}}
#define PC(c, ...) {c, 1, {__VA_ARGS__}}
static const PaStroke k_pa_stroke[] = {
    PL('A', 0, -50, -40, 50), PL('A', 0, -50, 40, 50), PL('A', -27, 20, 27, 20),
    PL('B', -30, -50, -30, 50), PL('B', -30, -50, 6, -50), PL('B', -30, -2, 6, -2), PL('B', -30, 50, 8, 50), PC('B', 6, -26, 24, -90, 90), PC('B', 8, 24, 26, -90, 90),
    PL('C', -28, -22, -28, 22), PC('C', 0, -22, 28, 180, 335), PC('C', 0, 22, 28, 25, 180),
    PL('E', -26, -50, -26, 50), PL('E', -26, -50, 26, -50), PL('E', -26, 0, 20, 0), PL('E', -26, 50, 26, 50),
    PL('L', -26, -50, -26, 50), PL('L', -26, 50, 26, 50),
    PL('R', -29, -50, -29, 50), PL('R', -29, -50, 4, -50), PL('R', -29, 3, 4, 3), PC('R', 4, -24, 27, -90, 90), PL('R', 2, 3, 31, 50),
    PC('S', -3, -25, 25, 90, 270), PL('S', -3, -50, 24, -50), PL('S', -3, 0, 3, 0), PC('S', 3, 25, 25, -90, 90), PL('S', 3, 50, -26, 50),
    PL('T', -32, -50, 32, -50), PL('T', 0, -50, 0, 50),
    PL('X', -36, -50, 36, 50), PL('X', 36, -50, -36, 50),
    PL('Y', -38, -50, 0, 4), PL('Y', 38, -50, 0, 4), PL('Y', 0, 4, 0, 50),
    PL('1', -16, -32, 4, -50), PL('1', 4, -50, 4, 50),
    PC('2', 0, -24, 26, 185, 385), PL('2', 24, -13, -26, 50), PL('2', -26, 50, 28, 50),
    PC('3', 0, -25, 25, 205, 450), PC('3', 0, 25, 25, -90, 155),
    PL('+', -40, 0, 40, 0), PL('+', 0, -40, 0, 40), PL('-', -40, 0, 40, 0),
};
#undef PL
#undef PC
enum { PA_STROKES = sizeof k_pa_stroke / sizeof *k_pa_stroke };
static inline void pa_reach(char c, float* left, float* right) {  // how far its strokes go from its middle
    *left = *right = 0;
    for (int i = 0; i < PA_STROKES; i++) {
        const s16* v = k_pa_stroke[i].v;
        if (k_pa_stroke[i].what != c) continue;
        int lo = v[0] < v[2] ? v[0] : v[2], hi = v[0] < v[2] ? v[2] : v[0];
        if (k_pa_stroke[i].arc) {
            lo = v[4] > 135 ? v[0] - v[2] : v[0];
            hi = v[3] < 0 || v[4] > 325 ? v[0] + v[2] : v[0];
        }
        *left = fmaxf(*left, (float)-lo / 100);
        *right = fmaxf(*right, (float)hi / 100);
    }
}
static inline float pa_letter(PaPt p, char c, float tall) {  // to the middle of its strokes
    float d = 1e9f, x = p.x / tall * 100, y = p.y / tall * 100;
    for (int i = 0; i < PA_STROKES; i++) {
        const s16* v = k_pa_stroke[i].v;
        if (k_pa_stroke[i].what != c) continue;
        if (!k_pa_stroke[i].arc) {
            d = fminf(d, pa_segment((PaPt){x, y}, v[0], v[1], v[2], v[3]));
            continue;
        }
        float dx = x - v[0], dy = y - v[1], at = atan2f(dy, dx) * 57.29578f, r = v[2];
        while (at < (float)v[3]) at += 360;
        if (at <= (float)v[4]) d = fminf(d, fabsf(hypotf(dx, dy) - r));
        else for (int e = 3; e < 5; e++) d = fminf(d, hypotf(dx - r * cosf((float)v[e] / 57.29578f), dy - r * sinf((float)v[e] / 57.29578f)));
    }
    return d * tall / 100;
}
enum { PA_WORD = 8, PA_GAP = 24 };  // letters at most, and what is between two letters' strokes, in hundredths of their height
// Where the middles of a word's letters are, and its width between its outermost strokes, for letters 1 high
static inline float pa_word(const char* w, float at[PA_WORD]) {
    float all = 0, left, right;
    int n = 0;
    for (; w[n] && n < PA_WORD; n++) {
        pa_reach(w[n], &left, &right);
        at[n] = all + left;
        all += left + right + (w[n + 1] ? PA_GAP / 100.0f : 0);
    }
    for (int i = 0; i < n; i++) at[i] -= all / 2;
    return all;
}
// The sign, `tall` high, with strokes of at least `half` to each side
static inline float pa_sign(PaPt p, const char* s, const float at[PA_WORD], float tall, float half) {
    float d = 1e9f;
    switch (s[0]) {
    case 'x': half *= 1.1f; tall *= 0.5f; return fminf(pa_segment(p, -tall, -tall, tall, tall), pa_segment(p, tall, -tall, -tall, tall)) - half;
    case 'o': return fabsf(hypotf(p.x, p.y) - tall * 0.56f) - half;
    case 'q': return fabsf(pa_box(p, tall * 0.5f, tall * 0.5f, 0)) - half;
    case 't': {
        const float v[3][2] = {{0, -0.62f * tall}, {-0.60f * tall, 0.40f * tall}, {0.60f * tall, 0.40f * tall}};
        return fabsf(pa_shape(p, v, 3, 0)) - half;
    }
    case '<': case '>': case '^': case 'v': return pa_arrow(p, s[0], tall * 0.62f, tall * 0.46f);
    case '=':
        d = fminf(pa_segment(p, -tall * 0.52f, 0, tall * 0.52f, 0), pa_segment((PaPt){p.x, fabsf(p.y)}, -tall * 0.52f, tall * 0.42f, tall * 0.52f, tall * 0.42f));
        return d - half * 0.8f;
    case '#': {  // one window behind the other
        PaPt a = {p.x + tall * 0.20f, p.y + tall * 0.18f}, b = {p.x - tall * 0.20f, p.y - tall * 0.18f};
        float w = tall * 0.42f, h = tall * 0.32f, back = fmaxf(pa_box(a, w, h, 0.03f), -pa_box(a, w - 1.5f * half, h - 1.5f * half, 0.01f)), front = pa_box(b, w, h, 0.03f);
        return fminf(fmaxf(back, -(front - 1.3f * half)), front);
    }
    }
    for (int i = 0; s[i] && i < PA_WORD; i++) {
        float x = p.x - at[i] * tall;
        if (fabsf(x) < tall) d = fminf(d, pa_letter((PaPt){x, p.y}, s[i], tall));  // (the others are too far away to matter)
    }
    return d - half;
}

// How a body is made: half its width (its height is from -1 to 1), and where its sign is
typedef struct { float half_w, tall, y, stroke, least; int filled; float at[PA_WORD]; } PaBody;  // stroke: of the sign's height; least: half a stroke, in pixels
static inline PaBody pa_body(const PadButton* b) {
    float at[PA_WORD] = {0}, word = pa_word(b->sign, at) * 0.86f / 2;
    PaBody k = {1, 0, 0, 0, 0, 0, {0}};
    switch (b->body) {
    case PA_DISC: k = b->sign[1] ? (PaBody){1, 0.84f, 0, 0.105f, 0.75f, 1, {0}} : (PaBody){1, 0.96f, 0, 0.13f, 0.95f, 1, {0}}; break;
    case PA_RING: k = (PaBody){1, 0.84f, 0, 0.13f, 0.85f, 0, {0}}; break;
    case PA_OVAL: k = (PaBody){1.16f, 0.78f, 0, 0, 0, 1, {0}}; break;
    case PA_PLATE: k = (PaBody){word + 0.34f, 0.86f, 0, 0.10f, 0.65f, 1, {0}}; break;
    case PA_POINTER: k = (PaBody){word + 0.52f, 0.86f, 0, 0.10f, 0.65f, 1, {0}}; break;
    case PA_BUMPER_360: case PA_BUMPER_ONE: case PA_BUMPER_PS3: k = (PaBody){1.2f, 0.80f, 0.02f, 0.115f, 0.75f, 1, {0}}; break;
    case PA_TRIGGER_360: case PA_TRIGGER_ONE: case PA_TRIGGER_PS3: k = (PaBody){1, 0.86f, 0.06f, 0.115f, 0.75f, 1, {0}}; break;
    case PA_STICK: k = (PaBody){1, 0.66f, 0, 0.15f, 0.80f, 0, {0}}; break;
    }
    memcpy(k.at, at, sizeof at);
    return k;
}
// How far a point is from the whole of a body, its sign not cut out
static inline float pa_away(const PadButton* b, const PaBody* k, PaPt p) {
    static const float bumper360[5][2] = {{-1.02f, 0.50f}, {-1.02f, 0.02f}, {-0.52f, -0.50f}, {1.02f, -0.50f}, {1.02f, 0.50f}};
    static const float trigger360[7][2] = {{-0.80f, 0.80f}, {-0.74f, -0.06f}, {-0.48f, -0.60f}, {-0.06f, -0.80f}, {0.36f, -0.80f}, {0.60f, -0.56f}, {0.74f, 0.80f}};
    static const float bumper1[4][2] = {{-1.02f, 0.50f}, {-0.84f, -0.50f}, {0.50f, -0.50f}, {1.02f, 0.50f}};
    static const float trigger1[6][2] = {{-0.36f, 0.80f}, {-0.80f, 0.36f}, {-0.80f, -0.40f}, {-0.40f, -0.80f}, {0.66f, -0.80f}, {0.66f, 0.80f}};
    static const float trigger3[8][2] = {{-0.86f, 0.84f}, {-0.86f, 0.60f}, {-0.62f, 0.30f}, {-0.62f, -0.84f}, {0.62f, -0.84f}, {0.62f, 0.30f}, {0.86f, 0.60f}, {0.86f, 0.84f}};
    if (b->sign[0] == 'R' && b->body >= PA_BUMPER_360 && b->body <= PA_TRIGGER_PS3) p.x = -p.x;
    switch (b->body) {
    case PA_OVAL: return pa_box(p, k->half_w, 0.74f, 0.74f);
    case PA_PLATE: return pa_box(p, k->half_w, 0.76f, 0.20f);
    case PA_POINTER: {
        const float w = k->half_w - 0.14f, v[5][2] = {{-w, -0.62f}, {w - 0.36f, -0.62f}, {w, 0}, {w - 0.36f, 0.62f}, {-w, 0.62f}};
        return pa_shape(p, v, 5, 0.14f);
    }
    case PA_BUMPER_360: return pa_shape(p, bumper360, 5, 0.18f);
    case PA_TRIGGER_360: return pa_shape(p, trigger360, 7, 0.20f);
    case PA_BUMPER_ONE: return pa_shape(p, bumper1, 4, 0.18f);
    case PA_TRIGGER_ONE: return pa_shape(p, trigger1, 6, 0.20f);
    case PA_BUMPER_PS3: return pa_box(p, k->half_w, 0.66f, 0.30f);
    case PA_TRIGGER_PS3: return pa_shape(p, trigger3, 8, 0.14f);
    case PA_CROSS: return fminf(pa_box(p, 1, 0.36f, 0.12f), pa_box(p, 0.36f, 1, 0.12f));
    case PA_ARMS: {  // pointed towards the middle
        static const float arm[5][2] = {{0.24f, 0}, {0.52f, -0.28f}, {0.92f, -0.28f}, {0.92f, 0.28f}, {0.52f, 0.28f}};
        float x = fabsf(p.x), y = fabsf(p.y);
        return pa_shape(x > y ? (PaPt){x, p.y} : (PaPt){y, p.x}, arm, 5, 0.08f);
    }
    default: return hypotf(p.x, p.y) - 1;
    }
}

// What there is at a point, `px` pixels to a unit. line: how much of it the sign and the outline cover; away: pixels to the body.
// ring: 1 an outline, 2 a thin one.
typedef struct { float line, away; } PaLook;
static inline PaLook pa_look(const PadButton* b, const PaBody* k, float x, float y, float px, int ring, int bare) {
    PaPt p = {x, y};
    PaLook o = {0, pa_away(b, k, p) * px};
    float half = fmaxf(k->stroke * k->tall, k->least / px), line = fmaxf(0.075f, 0.80f / px), d = 1e9f;
    if (b->body == PA_CROSS || b->body == PA_ARMS) {  // the way that counts, and the others dim
        char way = b->sign[0];
        float along = way == '<' ? -x : way == '>' ? x : way == '^' ? -y : y, across = way == '<' || way == '>' ? fabsf(y) : fabsf(x);
        float own = b->body == PA_ARMS ? (across - along) * 0.7071f : 0.36f - along, in = pa_clamp(0.5f - o.away, 0, 1), it = pa_clamp(0.5f - own * px, 0, 1);
        // a thin gap sets the arm off from the rest of the cross
        float gap = b->body == PA_CROSS && across < 0.36f ? pa_clamp(fabsf(own - 0.08f) * px - fmaxf(0.5f, 0.06f * px) + 0.5f, 0, 1) : 1;
        o.line = in * (it + (1 - it) * 0.36f) * gap;
        return o;
    }
    if (b->sign[0]) d = pa_sign((PaPt){p.x, p.y - k->y}, b->sign, k->at, k->tall, half);
    if (b->body == PA_STICK && !bare) {
        d = fminf(d, fabsf(hypotf(x, y) - 0.70f + line) - line);
        for (const char* w = "^v<>"; *w; w++) {
            float ox = *w == '<' ? -0.89f : *w == '>' ? 0.89f : 0, oy = *w == '^' ? -0.89f : *w == 'v' ? 0.89f : 0;
            d = fminf(d, pa_arrow((PaPt){x - ox, y - oy}, *w, 0.27f, 0.10f));
        }
    } else if (ring) d = fminf(d, fabsf(hypotf(x, y) - 1 + line / (float)ring) - line / (float)ring);
    o.line = pa_clamp(0.5f - d * px, 0, 1);
    return o;
}

// In a line of text, one byte a pixel: as high as the text, this wide. bare: the sign alone, for the game's own disc behind it.
enum { PA_TOUCHPAD_W = 142 };  // half the width of the game's own touchpad, of its half height in hundredths
static inline int d1_padart_width(const PadButton* b, int h, int bare) {
    float half_w = bare ? strchr("xoqtABXY", b->sign[0]) && !b->sign[1] ? 1 : PA_TOUCHPAD_W / 100.0f : pa_body(b).half_w;
    return (int)lrintf(half_w * (float)h);
}
static inline void d1_padart_text(const PadButton* b, int w, int h, int bare, u8* cover) {
    PaBody k = pa_body(b);
    float px = (float)h / 2;
    if (bare && b->sign[1]) k.tall *= 0.8f;  // a word on a small touchpad
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            PaLook o = pa_look(b, &k, ((float)x + 0.5f - (float)w / 2) / px, ((float)y + 0.5f) / px - 1, px, !k.filled, bare);
            cover[y * w + x] = (u8)lrintf((k.filled && !bare ? pa_clamp(0.5f - o.away, 0, 1) * (1 - o.line) : o.line) * 255);
        }
}
// In place of a picture of the pad's button, n*n RGBA, straight alpha, with a thin dark hem for a bright background. PA_PRESSED: dark on
// white; PA_OFF: dim, for a button that does nothing now.
enum { PA_READY, PA_PRESSED, PA_OFF };
static inline void d1_padart_button(const PadButton* b, int n, int state, u8* rgba) {
    PaBody k = pa_body(b);
    float hem = fmaxf(1.0f, (float)n * 0.03f), px = ((float)n / 2 - hem) / fmaxf(1, k.half_w), area[3], lines[3];
    for (int c = 0; c < 3; c++) {
        float own = b->rgb ? (float)(b->rgb >> (16 - 8 * c) & 0xFF) : 236;
        area[c] = state == PA_PRESSED ? 255 : k.filled ? state == PA_OFF ? 128 : own : state == PA_OFF ? 44 : 36;
        lines[c] = state == PA_PRESSED || k.filled ? 28 : state == PA_OFF ? 132 : own;
    }
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            u8* q = rgba + (y * n + x) * 4;
            PaLook o = pa_look(b, &k, ((float)x + 0.5f - (float)n / 2) / px, ((float)y + 0.5f - (float)n / 2) / px, px, !k.filled ? 1 : state == PA_PRESSED ? 2 : 0, 0);
            float fill = pa_clamp(0.5f - o.away, 0, 1), edge = 0.8f * pa_clamp((hem - o.away) / hem, 0, 1);
            for (int c = 0; c < 3; c++) {
                float v = 28 + (area[c] - 28) * fill;
                q[c] = (u8)lrintf(v + (lines[c] - v) * o.line);
            }
            q[3] = (u8)lrintf(fmaxf(fill, edge) * 255);
        }
}

// ---- the controllers ----
enum { PA_GREEN = 0x6CC03A, PA_RED = 0xF0524A, PA_BLUE = 0x4A9CF0, PA_YELLOW = 0xF2B632,       // A, B, X, Y
       PA_CROSS_BLUE = 0x7C9CF0, PA_ROUND_RED = 0xF56A64, PA_SQUARE_PINK = 0xDC88BC, PA_TRI_GREEN = 0x62BE9C };
#define PA_DPAD(body) [PAD_UP] = {"D-pad up", body, "^", 0}, [PAD_RIGHT] = {"D-pad right", body, ">", 0}, [PAD_DOWN] = {"D-pad down", body, "v", 0}, [PAD_LEFT] = {"D-pad left", body, "<", 0}
#define PA_STICKS [PAD_LX] = {"left stick", PA_STICK, "L", 0}, [PAD_RX] = {"right stick", PA_STICK, "R", 0}
static const PadSet k_pad_sets[] = {
    {"Xbox 360", {
        [PAD_SOUTH] = {"A", PA_DISC, "A", PA_GREEN}, [PAD_EAST] = {"B", PA_DISC, "B", PA_RED}, [PAD_WEST] = {"X", PA_DISC, "X", PA_BLUE}, [PAD_NORTH] = {"Y", PA_DISC, "Y", PA_YELLOW},
        [PAD_BACK] = {"Back", PA_OVAL, "<", 0}, [PAD_START] = {"Start", PA_OVAL, ">", 0}, [PAD_L3] = {"LS", PA_DISC, "LS", 0}, [PAD_R3] = {"RS", PA_DISC, "RS", 0},
        [PAD_L1] = {"LB", PA_BUMPER_360, "LB", 0}, [PAD_R1] = {"RB", PA_BUMPER_360, "RB", 0}, [PAD_L2] = {"LT", PA_TRIGGER_360, "LT", 0}, [PAD_R2] = {"RT", PA_TRIGGER_360, "RT", 0},
        PA_DPAD(PA_CROSS), PA_STICKS}},
    {"Xbox One", {
        [PAD_SOUTH] = {"A", PA_RING, "A", PA_GREEN}, [PAD_EAST] = {"B", PA_RING, "B", PA_RED}, [PAD_WEST] = {"X", PA_RING, "X", PA_BLUE}, [PAD_NORTH] = {"Y", PA_RING, "Y", PA_YELLOW},
        [PAD_BACK] = {"View", PA_RING, "#", 0}, [PAD_START] = {"Menu", PA_RING, "=", 0}, [PAD_L3] = {"LS", PA_DISC, "LS", 0}, [PAD_R3] = {"RS", PA_DISC, "RS", 0},
        [PAD_L1] = {"LB", PA_BUMPER_ONE, "LB", 0}, [PAD_R1] = {"RB", PA_BUMPER_ONE, "RB", 0}, [PAD_L2] = {"LT", PA_TRIGGER_ONE, "LT", 0}, [PAD_R2] = {"RT", PA_TRIGGER_ONE, "RT", 0},
        PA_DPAD(PA_CROSS), PA_STICKS}},
    {"PS3", {
        [PAD_SOUTH] = {"cross", PA_DISC, "x", PA_CROSS_BLUE}, [PAD_EAST] = {"circle", PA_DISC, "o", PA_ROUND_RED}, [PAD_WEST] = {"square", PA_DISC, "q", PA_SQUARE_PINK},
        [PAD_NORTH] = {"triangle", PA_DISC, "t", PA_TRI_GREEN}, [PAD_BACK] = {"SELECT", PA_PLATE, "SELECT", 0}, [PAD_START] = {"START", PA_POINTER, "START", 0},
        [PAD_L3] = {"L3", PA_DISC, "L3", 0}, [PAD_R3] = {"R3", PA_DISC, "R3", 0}, [PAD_L1] = {"L1", PA_BUMPER_PS3, "L1", 0}, [PAD_R1] = {"R1", PA_BUMPER_PS3, "R1", 0},
        [PAD_L2] = {"L2", PA_TRIGGER_PS3, "L2", 0}, [PAD_R2] = {"R2", PA_TRIGGER_PS3, "R2", 0}, PA_DPAD(PA_ARMS), PA_STICKS}},
};
#undef PA_DPAD
#undef PA_STICKS
enum { PAD_SETS = sizeof k_pad_sets / sizeof *k_pad_sets };

// The picture for a button of the DualShock 4 (a bit of pad_map.h): that of the control which presses it. NULL: there is none.
static inline const PadButton* d1_padart_find(int set, u32 ps) {
    for (int i = 0; i < PAD_MAPPED; i++)
        if (ps && k_pad_map[i].ps == ps && k_pad_sets[set].b[k_pad_map[i].control].name) return &k_pad_sets[set].b[k_pad_map[i].control];
    return NULL;
}
