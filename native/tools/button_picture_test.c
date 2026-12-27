// SPDX-License-Identifier: GPL-2.0-or-later
// Which pad button a picture shows (d1prompts.c), on drawn shapes: the four buttons in their colours, on a
// grey disc or on nothing, and pictures that are no button.
#include "../src/d1prompts.c"
#include <assert.h>

D1Settings g_set;
static int logged, mock_menu, mock_veh_ctx, mock_ctrl_layout;
void d1_log(const char* fmt, ...) { (void)fmt; logged++; }
int d1_mouse_controller_layout_active(void) { return mock_ctrl_layout; }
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

// Monochrome flat disc with a transparent outline cutout (e.g. Mission Summary CONTINUE's
// pulsing white disc with a Triangle cutout, or dark-grey cutout twin).
static int shown_cutout(int kind, u8 luma, int n) {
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
            float cut = (kind < 0) ? 0.0f : cover(d - t);
            float disc = cover(hypotf(X, Y) - (float)n * 0.45f);
            float a = disc * (1.0f - cut);
            u8* q = px + (y * n + x) * 4;
            q[0] = q[1] = q[2] = luma;
            q[3] = (u8)lrintf(a * 255.0f);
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
    // Monochrome flat-disc cutout overlays (e.g. Mission Summary CONTINUE pulsing white disc with
    // transparent Triangle cutout, and dark-grey twin) classify cleanly without false positives.
    for (int i = 0; i < 4; i++) {
        int n = size[i];
        assert(shown_cutout(3, 255, n) == (IC_TRIANGLE | IC_CUTOUT_LIGHT));
        assert(shown_cutout(3, 74, n)  == (IC_TRIANGLE | IC_CUTOUT_DARK));
        assert(shown_cutout(2, 255, n) == (IC_SQUARE | IC_CUTOUT_LIGHT));
        assert(shown_cutout(2, 74, n)  == (IC_SQUARE | IC_CUTOUT_DARK));
        // Solid disc (no cutout) and non-button cutouts must be rejected.
        assert(shown_cutout(-1, 255, n) == -1);
        assert(shown_cutout(4, 255, n)  == -1);
        assert(shown_cutout(5, 255, n)  == -1);
        // Hollow progress ring (empty center) must be rejected.
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++) {
                float r = hypotf((float)x + 0.5f - (float)n / 2, (float)y + 0.5f - (float)n / 2);
                float a = cover(fabsf(r - (float)n * 0.40f) - (float)n * 0.06f);
                u8* q = px + (y * n + x) * 4;
                q[0] = q[1] = q[2] = 255;
                q[3] = (u8)lrintf(a * 255.0f);
            }
        assert(d1_prompts_classify(px, n) == -1);
        // Shaded/drop-shadowed concentric ring (non-uniform disc luma) must be rejected.
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++) {
                float r = hypotf((float)x + 0.5f - (float)n / 2, (float)y + 0.5f - (float)n / 2);
                float disc_a = cover(r - (float)n * 0.44f);
                float ring_cut = cover(fabsf(r - (float)n * 0.25f) - (float)n * 0.035f);
                float a = disc_a * (1.0f - ring_cut);
                u8 lum = r > (float)n * 0.36f ? 100 : 250; // dark outer rim shadow
                u8* q = px + (y * n + x) * 4;
                q[0] = q[1] = q[2] = lum;
                q[3] = (u8)lrintf(a * 255.0f);
            }
        assert(d1_prompts_classify(px, n) == -1);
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
    g_on = 1;
    g_font = 1;
    g_set.prompts = 0;
    char lbl[LABEL];
    mock_menu = 0;
    int pic_orbit_base = d1_prompts_button(IC_TRIANGLE);
    int pic_orbit_pulse = d1_prompts_button(IC_TRIANGLE | IC_CUTOUT_LIGHT);
    int pic_orbit_dark = d1_prompts_button(IC_TRIANGLE | IC_CUTOUT_DARK);
    icon_label(IC_TRIANGLE, 0, lbl, sizeof lbl);
    assert(!strcmp(lbl, "O") && d1_prompts_orbit_visible());
    assert(pic_orbit_base > 0 && pic_orbit_pulse > 0 && pic_orbit_dark > 0);
    assert(pic_orbit_base != pic_orbit_pulse && pic_orbit_pulse != pic_orbit_dark);
    assert(!strcmp(g_pic[pic_orbit_base], "O") && !strcmp(g_pic[pic_orbit_pulse], "+O") && !strcmp(g_pic[pic_orbit_dark], "-O"));

    // Verify rendered pulse/dark cutout textures stay strictly inside the rounded keycap and draw
    // pure white (255) / grey (74) interior fill while leaving corners transparent.
    u8 drawn[64 * 64 * 4];
    d1_prompts_button_draw(pic_orbit_pulse, drawn, 64);
    assert(drawn[3] == 0 && drawn[(63) * 4 + 3] == 0);
    // Center pixel inside keycap (text stub draws nothing) has white RGB and pulsing interior alpha.
    const u8* mid = drawn + (32 * 64 + 32) * 4;
    assert(mid[0] == 255 && mid[1] == 255 && mid[2] == 255 && mid[3] > 180 && mid[3] < 240);
    d1_prompts_button_draw(pic_orbit_dark, drawn, 64);
    assert(mid[0] == 74 && mid[1] == 74 && mid[2] == 74 && mid[3] == 255);

    mock_menu = 1;
    int pic_menu_base = d1_prompts_button(IC_TRIANGLE);
    int pic_menu_pulse = d1_prompts_button(IC_TRIANGLE | IC_CUTOUT_LIGHT);
    int pic_menu_dark = d1_prompts_button(IC_TRIANGLE | IC_CUTOUT_DARK);
    icon_label(IC_TRIANGLE, 0, lbl, sizeof lbl);
    assert(!strcmp(lbl, "RMB"));
    assert(pic_menu_base > 0 && pic_menu_pulse > 0 && pic_menu_dark > 0);
    assert(pic_menu_base != pic_menu_pulse && pic_menu_pulse != pic_menu_dark);
    assert(!strcmp(g_pic[pic_menu_base], "RMB") && !strcmp(g_pic[pic_menu_pulse], "+RMB") && !strcmp(g_pic[pic_menu_dark], "-RMB"));
    d1_prompts_button_draw(pic_menu_pulse, drawn, 64);
    assert(drawn[3] == 0 && drawn[(63) * 4 + 3] == 0);
    d1_prompts_button_draw(pic_menu_dark, drawn, 64);
    assert(drawn[3] == 0 && drawn[(63) * 4 + 3] == 0);

    // Rebinding Interact updates both base and pulse overlay labels live, including mouse binds.
    mock_menu = 0;
    g_set.keys[D1_KEY_INTERACT][0] = 10; // rebind Interact -> G
    icon_label(IC_SQUARE, 0, lbl, sizeof lbl);
    assert(!strcmp(lbl, "G"));
    int pic_rebind_pulse = d1_prompts_button(IC_SQUARE | IC_CUTOUT_LIGHT);
    assert(pic_rebind_pulse > 0 && !strcmp(g_pic[pic_rebind_pulse], "+G"));
    g_set.keys[D1_KEY_INTERACT][0] = D1_BIND_LMB;
    int pic_lmb_pulse = d1_prompts_button(IC_SQUARE | IC_CUTOUT_LIGHT);
    assert(pic_lmb_pulse > 0 && !strcmp(g_pic[pic_lmb_pulse], "+LMB"));
    d1_prompts_button_draw(pic_lmb_pulse, drawn, 64);
    assert(drawn[3] == 0);
    g_set.keys[D1_KEY_INTERACT][0] = 8;

    // Controller mode (prompts == 2) leaves both base and pulsing cutout on authentic PS4 textures.
    g_set.prompts = 2;
    assert(d1_prompts_button(IC_TRIANGLE) == -1);
    assert(d1_prompts_button(IC_TRIANGLE | IC_CUTOUT_LIGHT) == -1);
    assert(d1_prompts_button(IC_TRIANGLE | IC_CUTOUT_DARK) == -1);
    g_set.prompts = 0;
    mock_menu = 1;
    // Menus change tabs with Left/Right, Dismantle/Discard/Abandon with F, Compare (R2) with Q, Show Damage Types (L2) with E.
    icon_label(IC_L1, 1, lbl, sizeof lbl); assert(!strcmp(lbl, "A"));
    icon_label(IC_R1, 1, lbl, sizeof lbl); assert(!strcmp(lbl, "D"));
    icon_label(IC_SQUARE, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "F"));
    icon_label(IC_R2, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "Q"));
    icon_label(IC_L2, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "E"));
    // Not in a sentence, and not without the mouse.
    icon_label(IC_L1, 0, lbl, sizeof lbl); assert(strcmp(lbl, "A"));
    g_set.mouse = 0;
    icon_label(IC_L1, 1, lbl, sizeof lbl); assert(strcmp(lbl, "A"));
    icon_label(IC_SQUARE, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "E"));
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

    // R3 (0xE011) and L3 (0xE013): Shift (Lock/Unlock) and Ctrl (Hide Menu) in menus,
    // live Highlight Player (D1_KEY_R3) and Sprint (D1_KEY_SPRINT) binds in gameplay.
    g_set.keys[D1_KEY_SPRINT][0] = 225; // Left Shift
    g_set.keys[D1_KEY_R3][0] = 10;      // G (Destiny 2 highlight_player default)
    mock_menu = 1;
    icon_label(IC_R3, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "Shift"));
    icon_label(IC_L3, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "Ctrl"));
    mock_menu = 0;
    icon_label(IC_R3, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "G"));
    icon_label(IC_L3, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "Shift"));
    g_set.keys[D1_KEY_R3][0] = D1_BIND_MMB;
    g_set.keys[D1_KEY_SPRINT][0] = 226; // Left Alt
    icon_label(IC_R3, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "MMB"));
    icon_label(IC_L3, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "Alt"));
    mock_menu = 1;
    icon_label(IC_R3, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "Shift"));
    icon_label(IC_L3, 0, lbl, sizeof lbl); assert(!strcmp(lbl, "Ctrl"));

    // With glyph pictures active, swap() leaves R3/L3 raw in string records so Button Layout
    // detection still sees U+E011/U+E013; loose_icon() maps them at glyph lookup unless on
    // Button Layout or gamepad.
    g_pics = 1;
    g_font = 1;
    g_copy = calloc(NCOPY, sizeof *g_copy);
    assert(g_copy != NULL);
    struct { Rec r; Part p[2]; u16 ch[2]; } rec = {0};
    rec.r.parts = (s64)((u64)rec.p - (u64)&rec.r);
    rec.r.count = 2;
    rec.ch[0] = 0xE011u;
    rec.ch[1] = 0xE013u;
    for (int i = 0; i < 2; i++) {
        rec.p[i].text = (s64)((u64)&rec.ch[i] - ((u64)&rec.p[i] + 8));
        rec.p[i].bytes = 2;
        rec.p[i].chars = 1;
    }
    assert(swap((u64)&rec.r) == (u64)&rec.r);
    int p_r3 = loose_icon(0xE011u, "test");
    int p_l3 = loose_icon(0xE013u, "test");
    assert(p_r3 > 0 && !strcmp(g_pic[p_r3], "Shift"));
    assert(p_l3 > 0 && !strcmp(g_pic[p_l3], "Ctrl"));
    mock_ctrl_layout = 1;
    assert(loose_icon(0xE011u, "test") == -1);
    assert(loose_icon(0xE013u, "test") == -1);
    mock_ctrl_layout = 0;
    d1_prompts_input(1);
    assert(loose_icon(0xE011u, "test") == -1);
    assert(loose_icon(0xE013u, "test") == -1);
    d1_prompts_input(0);
    free(g_copy);
    g_copy = NULL;
    puts("PASS: button pictures");
    return 0;
}
