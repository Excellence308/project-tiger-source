// SPDX-License-Identifier: GPL-2.0-or-later
// Which pad button a picture shows (d1prompts.c), on drawn shapes: the four buttons in their colours, on a
// grey disc or on nothing, and pictures that are no button.
#include "../src/d1prompts.c"
#include <assert.h>

D1Settings g_set;
static int logged, mock_menu, mock_veh_ctx;
void d1_log(const char* fmt, ...) { (void)fmt; logged++; }
int d1_mouse_menu(void) { return mock_menu; }
D1MouseUiMode d1_mouse_ui_mode(void) { return mock_menu ? D1_UI_MODE_CURSOR : D1_UI_MODE_NONE; }
int d1_mouse_vehicle_ctx(void) { return mock_veh_ctx; }
int d1_mouse_in_vehicle(void) { return (mock_veh_ctx & D1_VEH_CTX_MASK) != 0; }
int d1_mouse_in_sword(void) { return (mock_veh_ctx & D1_VEH_CTX_MASK) == 0 && (mock_veh_ctx & D1_SWORD_CTX_MASK) != 0; }
const char* d1_key_name(u16 sc) { (void)sc; return ""; }
u16 d1_spare_key(int b) { (void)b; return 0; }
float d1_ui_label_width(const char* s, float em) { (void)s; return em; }
void d1_ui_label_draw(const char* s, float em, float x, float y, u8* out, int w, int h) {
    (void)s; (void)em; (void)x; (void)y; (void)out; (void)w; (void)h;
}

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

    // Triangle: the right mouse button in menus, Return to Orbit (O) in gameplay (Ghost Nav Mode).
    g_set.mouse = 1;
    g_set.keys[D1_KEY_ORBIT][0] = 18;      // O
    g_set.keys[D1_KEY_LEFT][0] = 4;        // A
    g_set.keys[D1_KEY_RIGHT][0] = 7;       // D
    g_set.keys[D1_KEY_INTERACT][0] = 8;    // E
    g_set.keys[D1_KEY_VEH_FIRE][0] = D1_BIND_LMB;
    g_set.keys[D1_KEY_VEH_BOOST][0] = D1_BIND_RMB;
    g_set.keys[D1_KEY_VEH_BRAKE][0] = 225; // Left Shift
    g_set.keys[D1_KEY_VEH_DODGE_L][0] = 0; // optional (double-tap A always dodges)
    g_set.keys[D1_KEY_VEH_DODGE_R][0] = 0; // optional (double-tap D always dodges)
    g_set.keys[D1_KEY_VEH_EXIT][0] = 44;   // Space
    g_set.keys[D1_KEY_VEH_HORN][0] = 9;    // F
    g_set.keys[D1_KEY_SWORD_LIGHT][0] = D1_BIND_LMB;
    g_set.keys[D1_KEY_SWORD_HEAVY][0] = D1_BIND_RMB;
    g_set.keys[D1_KEY_SWORD_BLOCK][0] = 6; // C
    char lbl[LABEL];
    mock_menu = 0;
    d1_prompts_button(IC_TRIANGLE);
    icon_label(IC_TRIANGLE, 0, lbl, sizeof lbl);
    assert(!strcmp(lbl, "O") && d1_prompts_orbit_visible());
    mock_menu = 1;
    icon_label(IC_TRIANGLE, 0, lbl, sizeof lbl);
    assert(!strcmp(lbl, "RMB"));
    // Menus change tabs with Left/Right.
    icon_label(IC_L1, 1, lbl, sizeof lbl); assert(!strcmp(lbl, "A"));
    icon_label(IC_R1, 1, lbl, sizeof lbl); assert(!strcmp(lbl, "D"));
    // Not in a sentence, and not without the mouse.
    icon_label(IC_L1, 0, lbl, sizeof lbl); assert(strcmp(lbl, "A"));
    g_set.mouse = 0;
    icon_label(IC_L1, 1, lbl, sizeof lbl); assert(strcmp(lbl, "A"));
    g_set.mouse = 1;

    // Vehicle (unarmed Sparrow 0x20, armed vehicle 0x10) and Sword (0x80) prompt labels.
    mock_menu = 0;
    mock_veh_ctx = 0x20;
    g_set.keys[D1_KEY_VEH_DODGE_L][0] = 0;
    g_set.keys[D1_KEY_VEH_DODGE_R][0] = 0;
    icon_label(IC_L2, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "RMB"));
    icon_label(IC_R2, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "Shift"));
    icon_label(IC_CIRCLE, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "F"));
    icon_label(IC_L1, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "A"));
    icon_label(IC_R1, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "D"));
    g_set.keys[D1_KEY_VEH_DODGE_L][0] = 20; // Q
    g_set.keys[D1_KEY_VEH_DODGE_R][0] = 8;  // E
    icon_label(IC_L1, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "Q"));
    icon_label(IC_R1, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "E"));
    g_set.keys[D1_KEY_VEH_DODGE_L][0] = 0;
    g_set.keys[D1_KEY_VEH_DODGE_R][0] = 0;
    mock_veh_ctx = 0x10;
    icon_label(IC_R2, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "LMB"));
    mock_veh_ctx = 0x80;
    icon_label(IC_R1, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "LMB"));
    icon_label(IC_R2, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "RMB"));
    icon_label(IC_L2, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "C"));
    mock_veh_ctx = 0;
    puts("PASS: button pictures");
    return 0;
}
