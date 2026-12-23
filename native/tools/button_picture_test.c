// SPDX-License-Identifier: GPL-2.0-or-later
// Which pad button a picture shows (d1prompts.c), on drawn shapes: the four buttons in their colours, on a
// grey disc or on nothing, and pictures that are no button.
#include "../src/d1prompts.c"
#include <assert.h>

D1Settings g_set;
static int logged;
void d1_log(const char* fmt, ...) { (void)fmt; logged++; }

static u8 px[64 * 64 * 4];
static float line(float x, float y, float ax, float ay, float bx, float by) {
    float vx = bx - ax, vy = by - ay, t = ((x - ax) * vx + (y - ay) * vy) / (vx * vx + vy * vy);
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return hypotf(x - ax - t * vx, y - ay - t * vy);
}
// kind: 0 cross, 1 circle, 2 square, 3 triangle, 4 a filled dot, 5 one bar
static int shown(int kind, const u8 c[3], int n, int disc) {
    float r = (float)n * 0.26f, t = (float)n * 0.035f;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            float X = (float)x + 0.5f - (float)n / 2, Y = (float)y + 0.5f - (float)n / 2, d = 0;
            if (kind == 0) d = fminf(line(X, Y, -r, -r, r, r), line(X, Y, -r, r, r, -r));
            if (kind == 1) d = fabsf(hypotf(X, Y) - r);
            if (kind == 2) d = fabsf(fmaxf(fabsf(X), fabsf(Y)) - r);
            if (kind == 3) d = fminf(line(X, Y, -r, r * 0.75f, r, r * 0.75f), fminf(line(X, Y, -r, r * 0.75f, 0, -r), line(X, Y, r, r * 0.75f, 0, -r)));
            if (kind == 4) d = hypotf(X, Y) - r;
            if (kind == 5) d = line(X, Y, -r, 0, r, 0);
            float in = cover(d - t), back = disc ? cover(hypotf(X, Y) - (float)n * 0.43f) : in;
            u8* q = px + (y * n + x) * 4;
            for (int k = 0; k < 3; k++) q[k] = (u8)(74 + ((float)c[k] - 74) * in);
            q[3] = (u8)(back * 255);
        }
    return d1_prompts_classify(px, n);
}

int main(void) {
    static const u8 blue[3] = {124, 178, 232}, red[3] = {255, 102, 102}, pink[3] = {240, 130, 160}, magenta[3] = {255, 105, 248};
    static const u8 teal[3] = {0, 170, 186}, green[3] = {64, 226, 160}, grey[3] = {220, 220, 220};
    static const u8 other[6][3] = {{255, 140, 40}, {230, 180, 60}, {255, 215, 0}, {80, 220, 80}, {150, 230, 60}, {205, 225, 250}};  // orange, golds, greens, pale blue
    static const u8 sky[2][3] = {{120, 190, 255}, {90, 150, 250}};  // light blue: the cross's alone
    static const int size[] = {36, 42, 48, 64};
    for (int i = 0; i < 4; i++)
        for (int disc = 0; disc < 2; disc++) {
            int n = size[i];
            assert(shown(0, blue, n, disc) == IC_CROSS && shown(1, red, n, disc) == IC_CIRCLE);
            assert(shown(2, pink, n, disc) == IC_SQUARE && shown(2, magenta, n, disc) == IC_SQUARE);
            assert(shown(3, teal, n, disc) == IC_TRIANGLE && shown(3, green, n, disc) == IC_TRIANGLE);  // teal: bluer than green
            for (int kind = 0; kind < 4; kind++) assert(shown(kind, grey, n, disc) == -1);
            // a ring, square, cross or triangle in another colour is some other marker
            for (int c = 0; c < 6; c++)
                for (int kind = 0; kind < 4; kind++) assert(shown(kind, other[c], n, disc) == -1);
            for (int c = 0; c < 2; c++) assert(shown(3, sky[c], n, disc) == -1 && shown(1, sky[c], n, disc) == -1);
            assert(shown(0, teal, n, disc) == -1 && shown(3, blue, n, disc) == -1 && shown(1, blue, n, disc) == -1 && shown(0, red, n, disc) == -1);
            assert(shown(4, red, n, disc) == -1 && shown(5, blue, n, disc) == -1 && shown(4, teal, n, disc) == -1);
        }
    // a picture loaded again is not logged again, and there is an end to it
    assert(logged > 0 && logged <= 64);
    int before = logged;
    for (int i = 0; i < 100; i++) assert(shown(2, pink, 42, 1) == IC_SQUARE);
    assert(logged == before);
    puts("PASS: button pictures");
    return 0;
}
