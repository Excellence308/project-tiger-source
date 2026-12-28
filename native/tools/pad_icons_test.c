// SPDX-License-Identifier: GPL-2.0-or-later
// Another controller's buttons in the game's prompts (src/d1prompts.c, src/d1padart.h): every button has a picture, the picture is
// of the control that gives the game that button when the real reader (src/input.c) reads a made-up controller, and the game's own
// come back. With made-up strings and textures: no controller and no game needed. D1_EBOOT (build 56578): the game's own code reads
// the formats made here.
//   pad_icons_test sheet.ppm     also writes a sheet with every picture, to look at
#undef NDEBUG
#include <assert.h>
#include <time.h>
static long g_ms = 5000;  // the test's own clock
static int test_clock(clockid_t id, struct timespec* t) { (void)id; t->tv_sec = g_ms / 1000; t->tv_nsec = g_ms % 1000 * 1000000; return 0; }
#undef clock_gettime
#define clock_gettime test_clock
#include "../src/input.c"
#include "../src/d1prompts.c"
#undef clock_gettime
#ifdef _WIN32
__declspec(dllimport) void* __stdcall VirtualAlloc(void*, size_t, unsigned long, unsigned long);
#else
#include <sys/mman.h>
#endif

#ifdef _WIN32  // (src/win32.c, which needs half of the program; there is one thread here)
int d1w_mutex_lock(d1w_mutex_t* m) { (void)m; return 0; }
int d1w_mutex_unlock(d1w_mutex_t* m) { (void)m; return 0; }
#endif

D1Settings g_set;
void d1_log(const char* fmt, ...) { (void)fmt; }
static int menu_open, layout_screen;
static D1InputDevice device = D1_INPUT_DEV_KBM;
void d1_input_note_device(D1InputDevice d) { device = d; }
D1InputDevice d1_input_active_device(void) { return device; }
int d1_mouse_menu(void) { return menu_open; }
D1MouseUiMode d1_mouse_ui_mode(void) { return menu_open ? D1_UI_MODE_CURSOR : D1_UI_MODE_NONE; }
int d1_mouse_vehicle_ctx(void) { return 0; }
int d1_mouse_in_vehicle(void) { return 0; }
int d1_mouse_in_sword(void) { return 0; }
int d1_mouse_controller_layout_active(void) { return layout_screen; }
const char* d1_key_name(u16 sc) { (void)sc; return ""; }
u16 d1_spare_key(int b) { (void)b; return 0; }
float d1_ui_label_width(const char* s, float em) { return (float)strlen(s) * em * 0.6f; }
void d1_ui_label_draw(const char* s, float em, float x, float y, u8* out, int w, int h) { (void)s; (void)em; (void)x; (void)y; (void)out; (void)w; (void)h; }

// ---- the made-up controller ----
static bool held[32];
static s16 pushed[8];
static bool pad_there(void* p) { (void)p; return true; }
static bool pad_button(void* p, int b) { (void)p; return held[b]; }
static s16 pad_axis(void* p, int a) { (void)p; return pushed[a]; }
static PadState read_pad(void) {
    PadState s = {0, 128, 128, 128, 128, 0, 0};
    poll_pad(&s);
    return s;
}
// The game's buttons, and the control of each controller that is expected to be shown for it
enum { SETS = 3 };
static const struct { u32 ic, bit; const char* name[SETS]; } k_game[] = {
    {IC_CROSS, 0x4000, {"A", "A", "cross"}}, {IC_CIRCLE, 0x2000, {"B", "B", "circle"}}, {IC_SQUARE, 0x8000, {"X", "X", "square"}}, {IC_TRIANGLE, 0x1000, {"Y", "Y", "triangle"}},
    {IC_TOUCHPAD, 0x100000, {"Back", "View", "SELECT"}}, {IC_TOUCHPAD2, 0x100000, {"Back", "View", "SELECT"}},
    {IC_OPTIONS, 0x8, {"Start", "Menu", "START"}}, {IC_OPTIONS2, 0x8, {"Start", "Menu", "START"}},
    {IC_L1, 0x400, {"LB", "LB", "L1"}}, {IC_R1, 0x800, {"RB", "RB", "R1"}}, {IC_L3, 0x2, {"LS", "LS", "L3"}}, {IC_R3, 0x4, {"RS", "RS", "R3"}},
    {IC_UP, 0x10, {"D-pad up", "D-pad up", "D-pad up"}}, {IC_RIGHT, 0x20, {"D-pad right", "D-pad right", "D-pad right"}},
    {IC_DOWN, 0x40, {"D-pad down", "D-pad down", "D-pad down"}}, {IC_LEFT, 0x80, {"D-pad left", "D-pad left", "D-pad left"}},
    {IC_L2, 0, {"LT", "LT", "L2"}}, {IC_R2, 0, {"RT", "RT", "R2"}},
    {IC_LSTICK, 0, {"left stick", "left stick", "left stick"}}, {IC_RSTICK, 0, {"right stick", "right stick", "right stick"}},
};
enum { GAME = sizeof k_game / sizeof *k_game };

static void test_reader(void) {
    pad = (void*)1;
    pSDL_GamepadConnected = pad_there;
    pSDL_GetGamepadButton = pad_button;
    pSDL_GetGamepadAxis = pad_axis;
    assert((int)PAD_SETS == (int)SETS);
    for (int set = 1; set <= PAD_SETS; set++)
        for (int i = 0; i < GAME; i++) {
            const PadButton* b = pad_shows(set, k_game[i].ic);
            if (!b || strcmp(b->name, k_game[i].name[set - 1])) printf("%s: U+%04X is %s\n", k_pad_sets[set - 1].name, 0xE000 + k_game[i].ic, b ? b->name : "nothing");
            assert(b && !strcmp(b->name, k_game[i].name[set - 1]));
            // that control pressed on the controller: the game gets the button it asked for, and nothing else
            int control = (int)(b - k_pad_sets[set - 1].b);
            memset(held, 0, sizeof held);
            memset(pushed, 0, sizeof pushed);
            if (control < PAD_AXIS) held[control] = true;
            else pushed[control - PAD_AXIS] = 32767;
            PadState s = read_pad();
            u32 ic = k_game[i].ic;
            assert(s.buttons == k_game[i].bit && (s.l2 == 255) == (ic == IC_L2) && (s.r2 == 255) == (ic == IC_R2));
            assert((s.lx == 255) == (ic == IC_LSTICK) && (s.rx == 255) == (ic == IC_RSTICK) && s.ly == 128 && s.ry == 128);
        }
    // and no picture of a control that does nothing in the game
    for (int set = 1; set <= PAD_SETS; set++)
        for (int control = 0; control < PAD_CONTROLS; control++) {
            int used = 0;
            for (int i = 0; i < GAME; i++) used |= pad_shows(set, k_game[i].ic) == &k_pad_sets[set - 1].b[control];
            assert(used == (k_pad_sets[set - 1].b[control].name != NULL));
        }
    memset(held, 0, sizeof held);
    memset(pushed, 0, sizeof pushed);
    read_pad();
}

// ---- the pictures ----
static double light(const u8* q) {  // relative luminance
    double l = 0;
    static const double part[3] = {0.2126, 0.7152, 0.0722};
    for (int c = 0; c < 3; c++) l += part[c] * pow(q[c] / 255.0, 2.2);
    return l;
}
static double contrast(const u8* a, const u8* b) {
    double x = light(a) + 0.05, y = light(b) + 0.05;
    return x > y ? x / y : y / x;
}
static void test_art(void) {
    enum { MOST = 96 * 320 };
    static u8 all[PAD_CONTROLS][MOST], rgba[3][84 * 84 * 4];
    for (int set = 0; set < PAD_SETS; set++) {
        const PadButton* b = k_pad_sets[set].b;
        for (int h = 14; h <= 96; h += h < 32 ? 1 : 8)
            for (int i = 0; i < PAD_CONTROLS; i++) {
                if (!b[i].name) continue;
                int w = d1_padart_width(&b[i], h, 0), on = 0, off = 0;
                assert(w >= h && w * h <= MOST);
                memset(all[i], 0, MOST);
                d1_padart_text(&b[i], w, h, 0, all[i]);
                for (int k = 0; k < w * h; k++) { on += all[i][k] >= 230; off += all[i][k] < 26; }
                if (on < h * h / 16 || off < h * h / 12) printf("%s %s at %d: %d on, %d off\n", k_pad_sets[set].name, b[i].name, h, on, off);
                assert(on >= h * h / 16 && off >= h * h / 12);  // there is something to see, and something cut out of it or around it
                for (int j = 0; j < i; j++) {  // told apart from every other one at this size
                    if (!b[j].name || d1_padart_width(&b[j], h, 0) != w) continue;
                    int apart = 0;
                    for (int k = 0; k < w * h; k++) apart += abs(all[i][k] - all[j][k]) > 100;
                    if (apart < h * h / 50 + 2) printf("%s: %s and %s look alike at %d: %d\n", k_pad_sets[set].name, b[i].name, b[j].name, h, apart);
                    assert(apart >= h * h / 50 + 2);
                }
            }
        for (int i = 0; i < PAD_CONTROLS; i++) {
            if (!b[i].name) continue;
            PaBody k = pa_body(&b[i]);
            for (int side = 0; side < 4; side++)  // nothing is cut off at the edges
                for (float at = -1; at <= 1; at += 0.02f) {
                    float x = side < 2 ? at * k.half_w : (side == 2 ? -1 : 1) * (k.half_w + 0.03f), y = side >= 2 ? at : side ? 1.03f : -1.03f;
                    PaLook o = pa_look(&b[i], &k, x, y, 50, !k.filled, 0);
                    if (k.filled ? o.away < 0.5f : o.line > 0) printf("%s %s is cut off at %.2f,%.2f\n", k_pad_sets[set].name, b[i].name, x, y);
                    assert(k.filled ? o.away >= 0.5f : o.line <= 0);
                }
        }
        // where the button's texture was: legible in all three states, on black and on white, and no two states the same
        for (u32 ic = IC_CROSS; ic <= IC_TRIANGLE; ic++)
            for (int n = 42; n <= 84; n *= 2) {
                for (int state = 0; state < 3; state++) {
                    u8* p = rgba[state];
                    d1_padart_button(pad_shows(set + 1, ic), n, state, p);
                    assert(!p[3] && !p[(n * n - 1) * 4 + 3]);
                    const u8 *lightest = NULL, *darkest = NULL;
                    int lights = 0, darks = 0;
                    for (int k = 0; k < n * n; k++) {
                        const u8* q = p + k * 4;
                        if (q[3] < 255) continue;
                        if (!lightest || light(q) > light(lightest)) lightest = q;
                        if (!darkest || light(q) < light(darkest)) darkest = q;
                    }
                    for (int k = 0; k < n * n; k++) {
                        lights += p[k * 4 + 3] == 255 && contrast(p + k * 4, lightest) < 1.1;
                        darks += p[k * 4 + 3] == 255 && contrast(p + k * 4, darkest) < 1.1;
                    }
                    double c = contrast(lightest, darkest);
                    if (c < (state == PA_OFF ? 2.5 : 4.5)) printf("%s U+%04X, state %d: contrast %.2f\n", k_pad_sets[set].name, 0xE000 + ic, state, c);
                    assert(c >= (state == PA_OFF ? 2.5 : 4.5) && lights > n * n / 20 && darks > n * n / 20);
                }
                assert(memcmp(rgba[0], rgba[1], (size_t)n * n * 4) && memcmp(rgba[0], rgba[2], (size_t)n * n * 4));
            }
        // in a line of text the colours stand out on the game's dark panels, and can still be seen on white
        static const u8 dark[3] = {24, 28, 36}, white[3] = {255, 255, 255};
        for (int i = 0; i < PAD_CONTROLS; i++) {
            const u8 own[3] = {(u8)(b[i].rgb >> 16), (u8)(b[i].rgb >> 8), (u8)b[i].rgb};
            assert(!b[i].name || !b[i].rgb || (contrast(own, dark) > 4.5 && contrast(own, white) > 1.7));
        }
    }
    // what makes the two Xbox controllers different, and no button of one of them looks as on the PS3's
    static u8 one[2][64 * 128];
    static const int differ[] = {PAD_SOUTH, PAD_EAST, PAD_WEST, PAD_NORTH, PAD_BACK, PAD_START, PAD_L1, PAD_R1, PAD_L2, PAD_R2};
    for (unsigned i = 0; i < sizeof differ / sizeof *differ; i++) {
        int apart = 0;
        memset(one, 0, sizeof one);
        for (int s = 0; s < 2; s++) d1_padart_text(&k_pad_sets[s].b[differ[i]], 64, 32, 0, one[s]);
        for (int k = 0; k < 64 * 32; k++) apart += abs(one[0][k] - one[1][k]) > 100;
        assert(apart > 32);
    }
}

// ---- strings, as the game keeps them ----
typedef struct { Rec r; Part p[16]; u8 text[16][64]; } Str;
static _Alignas(16) Fmt k_dark = {.mode = 1, .colour = {0.25f, 0.25f, 0.25f, 1}}, k_light = {.mode = 1, .colour = {0.9f, 0.9f, 0.9f, 1}};
// "Press @5 to": @ and a character is an icon, U+E000 and that character less '0' (so @5 is E005, @P is E020, @@ is E010)
static u64 string_of(Str* s, const char* text) {
    memset(s, 0, sizeof *s);
    u32 n = 0;
    while (*text) {
        assert(n < 16);
        Part* p = &s->p[n];
        p->text = (s64)s->text[n] - (s64)&p->text;
        p->shift = 7;
        if (*text == '@') {
            u32 ic = (u32)((u8)text[1] - '0'), c = 0xE000 + ic - 7;
            s->text[n][0] = (u8)c;
            s->text[n][1] = (u8)(c >> 8);
            p->bytes = 2;
            p->chars = 1;
            p->fmt = (s64)(ic <= IC_TOUCHPAD ? &k_dark : &k_light) - (s64)p;
            text += 2;
        } else {
            while (*text && *text != '@') { s->text[n][p->bytes] = (u8)(*text++ - 7); p->bytes += 2; p->chars++; }
        }
        n++;
    }
    s->r = (Rec){(s64)s->p - (s64)&s->r, n, 0};
    return (u64)(uintptr_t)&s->r;
}
// What a record says: text as it is, one of our pictures as <its name>, an icon as @ and its character. After a picture its format:
// * a colour of its own, ' the icon's, nothing the text's.
static const char* read_back(u64 rec) {
    static char out[256];
    const Rec* r = (const Rec*)(uintptr_t)rec;
    const Part* p = (const Part*)(uintptr_t)(rec + (u64)r->parts);
    size_t n = 0;
    for (u32 i = 0; i < r->count; i++) {
        const u8* t = (const u8*)&p[i].text + p[i].text;
        const Fmt* f = p[i].fmt ? (const Fmt*)((const u8*)&p[i] + p[i].fmt) : NULL;
        for (int k = 0; k < p[i].chars; k++) {
            u32 c = p[i].flags & 4 ? t[k] < 0x80 ? t[k] : (u32)((t[0] & 0xF) << 12 | (t[1] & 0x3F) << 6 | (t[2] & 0x3F)) : (u32)(t[k * 2] | t[k * 2 + 1] << 8) & 0xFFFF;
            c = (c + p[i].shift) & 0xFFFF;
            if (c >= PIC_CHAR && c < PIC_CHAR + MAX_PIC) {
                const char* l = g_pic[c - PIC_CHAR];
                n += (size_t)snprintf(out + n, sizeof out - n, "<%s>%s", label_text(l), !f ? "" : f == &k_light ? "'" : f == &k_dark ? "?" : "*");
                if (f && f != &k_light && f != &k_dark) {
                    u32 rgb = pad_of(l)->rgb;
                    assert(!((uintptr_t)f & 15) && f->mode == 1 && f->colour[3] == 1);
                    for (int m = 0; m < 3; m++) assert(fabsf(f->colour[m] * 255 - (float)(rgb >> (16 - 8 * m) & 0xFF)) < 0.01f);
                    for (unsigned m = 0; m < sizeof f->other; m++) assert(!f->other[m]);
                }
            } else if (c >= 0xE000) n += (size_t)snprintf(out + n, sizeof out - n, "@%c", '0' + (int)(c - 0xE000));
            else out[n++] = (char)c, out[n] = 0;
        }
    }
    return out;
}
static int says(const char* text, const char* want) {
    static Str s[4];
    static int at;
    Str* one = &s[at++ % 4];
    u64 rec = string_of(one, text), got = swap(rec);
    int own = !strcmp(text, want);  // the game's own: its very record, not a copy
    const char* is = read_back(got);
    if (strcmp(is, want)) printf("\"%s\" became \"%s\", not \"%s\"\n", text, is, want);
    return !strcmp(is, want) && (!own || got == rec);
}
static void start(const char* controller) {
    g_set.prompts = 0;
    g_set.keys[D1_KEY_INTERACT][0] = 8;  // E
    menu_open = layout_screen = g_debug = 0;
    assert(d1_prompts_pad(controller));
    d1_prompts_input(1);
}
#define GAMES says("Press @P@2, @Q@5 or @8", "Press @P@2, @Q@5 or @8")

static void test_strings(void) {
    start("Xbox 360");
    assert(says("Press @P@2 to loot", "Press <X>* to loot") && says("Press @Q@5 to enter Nav Mode.", "Press <Back> to enter Nav Mode."));
    assert(says("@8 + @9", "<LB>' + <RB>'") && says("@7 + @6", "<LT>' + <RT>'") && says("@8", "<LB>'") && says("Press @H START", "Press <Start>' START"));
    assert(says("@B to move, @@ Rotate, @A Lock, @C Hide", "<left stick>' to move, <right stick>' Rotate, <RS>' Lock, <LS>' Hide"));
    assert(says("@D @F @G @E", "<D-pad up>' <D-pad down>' <D-pad left>' <D-pad right>'") && says("@P@0 Select   @P@1 Dismiss", "<A>* Select   <B>* Dismiss"));
    assert(says("No icons", "No icons") && says("PSN@\x80", "PSN@\x80"));  // the PSN sign (E050) is no button
    // the same in menus with the mouse on, and on the page with the controller's drawing
    menu_open = g_set.mouse = 1;
    assert(says("@P@3 Details  @8", "<Y>* Details  <LB>'"));
    layout_screen = 1;
    assert(says("@D @A @C", "<D-pad up>' <RS>' <LS>'"));
    d1_prompts_input(0);
    assert(says("@D @A @P@0", "<D-pad up>' <RS>' <A>*"));  // with the keyboard too: it is about the controller
    menu_open = g_set.mouse = 0;
    start("Xbox One");
    assert(says("@P@0 @Q@5 @H @7", "<A>* <View> <Menu>' <LT>'"));
    start("PS3");
    assert(says("@P@0 @P@1 @P@2 @P@3", "<cross>* <circle>* <square>* <triangle>*") && says("@Q@5 @H @7 @C", "<SELECT> <START>' <L2>' <L3>'"));
    // the game's own at once: switched off, or a controller there are no pictures for
    assert(d1_prompts_pad(NULL) && GAMES);
    start("PS3");
    assert(!d1_prompts_pad("Abacus") && GAMES);
    // an unchanged string keeps its copy, a changed one gets another: the screens compare them
    static Str s;
    start("Xbox 360");
    u64 rec = string_of(&s, "Press @P@0"), one = swap(rec);
    assert(one != rec && swap(rec) == one);
    start("Xbox One");
    assert(swap(rec) != one && !strcmp(read_back(swap(rec)), "Press <A>*"));
    // without our glyphs: as text
    g_pics = 0;
    assert(says("Press @P@2, @Q@5", "Press [X], [View]") && says("@8", "LB"));
    g_pics = 1;
    // every choice of the mod is a controller there are pictures for, and the other way round
    FILE* f = fopen("../mods/button-icons/mod.json", "rb");
    assert(f);
    static char json[4096];
    json[fread(json, 1, sizeof json - 1, f)] = 0;
    fclose(f);
    char* at = strstr(json, "\"options\": [");
    int choices = 0;
    assert(at);
    for (char* c = strtok(at + 12, "\""); c && c[0] != ']'; c = strtok(NULL, "\"")) {
        if (c[0] == ',' || c[0] == ' ') continue;
        assert(d1_prompts_pad(c) && atomic_load(&g_pad_set) == choices + 1);
        choices++;
    }
    assert(choices == PAD_SETS);
}

// Only while the controller was used last
static void test_last_used(void) {
#define SHOWS(x) says("@P@2", x)
    start("Xbox One");
    d1_prompts_input(0);
    assert(SHOWS("<E>"));
    // a controller that lies there, a little off its middle, takes nothing from the keyboard; a press does, once
    device = D1_INPUT_DEV_KBM;
    for (int i = 0; i < 500; i++) {
        g_ms += 10;
        pushed[0] = (s16)(i * 37 % 9000 - 4500);
        read_pad();
        assert(SHOWS("<E>"));
    }
    held[PAD_WEST] = true;
    read_pad();
    assert(SHOWS("<X>*"));
    held[PAD_WEST] = false;
    pushed[0] = 0;
    for (int i = 0; i < 500; i++) { g_ms += 10; read_pad(); assert(SHOWS("<X>*")); }
    d1_prompts_input(0);
    assert(SHOWS("<E>"));
    g_set.prompts = 2;  // "Controller"
    assert(SHOWS("<X>*"));
    g_set.prompts = 1;  // "Keyboard & mouse"
    d1_prompts_input(1);
    assert(SHOWS("<E>"));
    // keys are what they were, with the mod and without
    start("PS3");
    d1_prompts_input(0);
    assert(says("Press @P@2, @Q@5", "Press <E>, @Q@5"));
    assert(d1_prompts_pad(NULL) && says("Press @P@2, @Q@5", "Press <E>, @Q@5"));
    start("PS3");
    g_debug = 1;
    assert(says("@P@2", "[E020][E002]"));
    g_debug = 0;
}

// ---- prompts in the world, glyphs, textures ----
static void test_runs(void) {
    struct { u8 before[0x48]; u64 link; } run[4];
    u16 text[4][8] = {{0xE020, 0xE002, 0}, {0xE021, 0xE005, 0}, {0xE008, 0}, {'G', 'o', ' ', 0xE003, 0xE100, 0}};
    u64 head = (u64)(uintptr_t)&run[0].link;
    memset(run, 0, sizeof run);
    for (int i = 0; i < 4; i++) {
        *(u16**)(run[i].before + 0x38) = text[i];
        *(u32*)(run[i].before + 0x40) = 8;
        *(u32*)(run[i].before + 0x18) = 1;
        for (int k = 0; k < 4; k++) *(float*)(run[i].before + 0x1C + 4 * k) = 0.5f;
        run[i].link = i < 3 ? (u64)(uintptr_t)&run[i + 1].link : 0;
    }
#define COLOUR(i, k) (*(float*)(run[i].before + 0x1C + 4 * (k)))
#define IS(at, name) (!strcmp(label_text(g_pic[(at) - PIC_CHAR]), name))
    start(NULL);
    fix_runs((u64)(uintptr_t)&head);
    assert(text[0][0] == 0xE020 && text[0][1] == 0xE002 && text[1][1] == 0xE005 && COLOUR(0, 0) == 0.5f);
    start("Xbox 360");
    g_ms += 1000;
    assert(!d1_prompts_interact_visible());
    fix_runs((u64)(uintptr_t)&head);
    assert(text[0][0] == PIC_CHAR && IS(text[0][1], "X") && text[1][0] == PIC_CHAR && IS(text[1][1], "Back") && IS(text[2][0], "LB") && IS(text[3][3], "Y") && text[3][4] == 0xE100);
    for (int k = 0; k < 3; k++) assert(fabsf(COLOUR(0, k) * 255 - (float)(PA_BLUE >> (16 - 8 * k) & 0xFF)) < 0.01f);  // the button's own colour
    assert(COLOUR(0, 3) == 1 && COLOUR(1, 0) == 1 && COLOUR(1, 3) == 1);         // light, not dark as on the disc that is gone
    assert(COLOUR(2, 0) == 0.5f && COLOUR(3, 0) == 0.5f);                        // as it was; and words keep theirs
    assert(d1_prompts_interact_visible() && d1_prompts_orbit_visible());
    // our pictures count as the icons they stand for (d1mouse.c looks for them on the screen)
    for (int set = 0; set < PAD_SETS; set++) {
        start(k_pad_sets[set].name);
        for (int i = 0; i < GAME; i++) {
            int pic = loose_icon(0xE000 + k_game[i].ic, "test");
            assert(pic > 0 && d1_prompts_icon((u16)(PIC_CHAR + pic)) == 0xE000 + k_game[i].ic);
        }
    }
    assert(d1_prompts_icon('A') == 'A' && d1_prompts_icon(0xE002) == 0xE002 && d1_prompts_icon(PIC_CHAR) == PIC_CHAR && d1_prompts_icon(PIC_CHAR + MAX_PIC - 1) == PIC_CHAR + MAX_PIC - 1);
}
static void test_glyphs(void) {
    for (int set = 0; set < PAD_SETS; set++)
        for (int i = 0; i < GAME; i++) {
            start(k_pad_sets[set].name);
            int pic = loose_icon(0xE000 + k_game[i].ic, "test");
            for (int size = 8; size <= 96; size += size < 24 ? 4 : 24) {
                BitmapGlyph* g = pic_glyph(pic, size);
                assert(g && g == pic_glyph(pic, size) && g->buffer && g->pitch == g->width && g->rows == size && g->pixel_mode == 2 && g->num_grays == 256);
                assert((g->advance_x >> 16) >= g->width && g->top > size / 2 && g->top <= size && g->top - g->rows >= -size / 5);  // on the line, as the icon was
            }
            // where its colour can't be changed any more, the game's disc stays and gets another sign: narrower or as wide, and nothing but it
            int sign = late_icon(0xE000 + k_game[i].ic);
            if (k_game[i].ic > IC_TOUCHPAD) { assert(sign == pic); continue; }
            BitmapGlyph* g = pic_glyph(sign, 40);
            long sum = 0;
            for (int k = 0; k < g->width * g->rows; k++) sum += g->buffer[k];
            assert(sign != pic && g->width == (k_game[i].ic <= IC_TRIANGLE ? 40 : 57) && sum > 255 * 40 * 40 / 20 && sum < 255 * 40 * 40 / 2);
        }
    assert(late_icon(0xE020) == -1 && late_icon(0xE021) == -1 && loose_icon(0xE020, "test") == 0 && late_icon(0xE050) == -1);
    start(NULL);
    assert(late_icon(0xE002) == -1 && loose_icon(0xE020, "test") == -1);
}
static const char* shown_for(int button) {
    int pic = d1_prompts_button(button);
    assert(pic < 256);  // draw.c has room for that many
    if (pic <= 0) return "";
    const char* l = g_pic[pic];
    static char out[LABEL];
    snprintf(out, sizeof out, "%.1s%s", *l == '+' || *l == '-' ? l : "", label_text(l + (*l == '+' || *l == '-')));
    return out;
}
static int blue_cross(int n) {
    static u8 px[96 * 96 * 4];
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            float s = (float)n, r = s * 0.26f, d = pa_sign((PaPt){(float)x + 0.5f - s / 2, (float)y + 0.5f - s / 2}, "x", NULL, 2 * r, s * 0.03f);
            const u8 q[4] = {124, 178, 232, (u8)(cover(d) * 255)};
            memcpy(px + (y * n + x) * 4, q, 4);
        }
    return d1_prompts_classify(px, n);
}
static void test_textures(void) {
    g_on = 1;
    assert(blue_cross(42) == IC_CROSS && blue_cross(64) == IC_CROSS && blue_cross(96) == -1);  // so large it is an item's icon
    for (int set = 0; set < PAD_SETS; set++) {
        start(k_pad_sets[set].name);
        for (int i = 0; i < 4; i++) {
            char want[LABEL];
            assert(!strcmp(shown_for((int)k_game[i].ic), k_game[i].name[set]));
            snprintf(want, sizeof want, "+%s", k_game[i].name[set]);
            assert(!strcmp(shown_for((int)k_game[i].ic | IC_CUTOUT_LIGHT), want));
            want[0] = '-';
            assert(!strcmp(shown_for((int)k_game[i].ic | IC_CUTOUT_DARK), want));
        }
    }
    static u8 got[84 * 84 * 4], want[84 * 84 * 4];
    static const int state[3] = {0, IC_CUTOUT_LIGHT, IC_CUTOUT_DARK};
    start("Xbox One");
    for (int s = 0; s < 3; s++) {
        d1_prompts_button_draw(d1_prompts_button(IC_SQUARE | state[s]), got, 84);
        d1_padart_button(&k_pad_sets[1].b[PAD_WEST], 84, s, want);
        assert(!memcmp(got, want, sizeof got));
    }
    d1_prompts_input(0);
    assert(!strcmp(shown_for(IC_SQUARE), "E"));
    start(NULL);
    assert(!shown_for(IC_SQUARE)[0] && !shown_for(IC_SQUARE | IC_CUTOUT_LIGHT)[0] && d1_prompts_interact_visible());
}

// ---- the game's own reader of a format ----
static void test_format(void) {
    enum { AT = 0x8DA200, SIZE = 0x75, TEXT = 0x4000 };  // where the code is, and where the file has it
    static const u8 first[] = {0x0F, 0xBE, 0x46, 0x08};   // movsx eax, byte ptr [rsi + 8]
    const char* path = getenv("D1_EBOOT");
    if (!path || !*path) { puts("pad_icons_test: D1_EBOOT not set, the formats were not given to the game's own reader"); return; }
#ifdef _WIN32
    u8* code = VirtualAlloc(NULL, 4096, 0x3000, 0x40);
#else
    u8* code = mmap(NULL, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(code != MAP_FAILED);
#endif
    FILE* f = fopen(path, "rb");
    assert(code && f && !fseek(f, TEXT + AT, SEEK_SET) && fread(code, 1, SIZE, f) == SIZE);
    fclose(f);
    assert(!memcmp(code, first, sizeof first) && code[SIZE - 1] == 0xC3);  // it calls nothing and has no addresses
    for (int set = 0; set < PAD_SETS; set++) {
        start(k_pad_sets[set].name);
        for (u32 ic = IC_CROSS; ic <= IC_TRIANGLE; ic++) {
            struct { s32 pair[3][2], mode; float colour[4]; } run;  // what a run begins with
            memset(&run, 0xCC, sizeof run);
            ((void (__attribute__((sysv_abi))*)(void*, const void*))(void*)code)(&run, &g_pad_fmt[set][ic]);
            for (int i = 0; i < 3; i++) assert(!run.pair[i][0] && !run.pair[i][1]);
            assert(run.mode == 1 && run.colour[3] == 1);
            for (int c = 0; c < 3; c++) assert(run.colour[c] == channel(pad_shows(set + 1, ic)->rgb, c));
        }
    }
}

// ---- the sheet: each controller's buttons at the sizes of the game's text, on dark and on light, and the button textures' three states ----
static int write_sheet(const char* path) {
    enum { W = 1400, SET_H = 4 * 12 + 20 + 24 + 32 + 48 + 106, H = 2 * PAD_SETS * SET_H };
    static const int sizes[] = {20, 24, 32, 48};
    static u8 px[H][W][3];
    int y0 = 0;
    for (int bright = 0; bright < 2; bright++) {
        int top = y0;
        for (int y = top; y < H; y++) memset(px[y], bright ? 226 : 26, sizeof px[y]);
#define BLEND(X, Y, C, A) do { u8* q_ = &px[Y][X][c]; *q_ = (u8)((*q_ * (255 - (A)) + (C) * (A)) / 255); } while (0)
        for (int set = 0; set < PAD_SETS; set++) {
            for (int s = 0; s < 4; s++) {
                int x0 = 10, h = sizes[s];
                for (int i = 0; i < GAME; i++) {
                    const PadButton* b = pad_shows(set + 1, k_game[i].ic);
                    if (i && pad_shows(set + 1, k_game[i - 1].ic) == b) continue;
                    static u8 one[48 * 300];
                    int w = d1_padart_width(b, h, 0);
                    d1_padart_text(b, w, h, 0, one);
                    for (int y = 0; y < h; y++) for (int x = 0; x < w && x0 + x < W; x++) for (int c = 0; c < 3; c++)
                        BLEND(x0 + x, y0 + 6 + y, b->rgb ? (int)(b->rgb >> (16 - 8 * c) & 0xFF) : bright ? 30 : 230, one[y * w + x]);
                    x0 += w + h / 4 + 4;
                }
                y0 += h + 12;
            }
            for (int i = 0; i < 24; i++) {
                static u8 one[84 * 84 * 4];
                int n = i < 12 ? 84 : 42, x0 = 10 + (i < 12 ? i * 92 : 12 * 92 + (i - 12) % 6 * 46), at = y0 + 6 + (i < 18 ? 0 : 44);
                d1_padart_button(pad_shows(set + 1, (u32)i % 4), n, i / 4 % 3, one);
                for (int y = 0; y < n; y++) for (int x = 0; x < n && x0 + x < W; x++) for (int c = 0; c < 3; c++) BLEND(x0 + x, at + y, one[(y * n + x) * 4 + c], one[(y * n + x) * 4 + 3]);
            }
            y0 += 106;
        }
    }
#undef BLEND
    assert(y0 == H);
    FILE* f = fopen(path, "wb");
    if (!f) return 0;
    fprintf(f, "P6\n%d %d\n255\n", W, y0);
    fwrite(px, sizeof px[0], (size_t)y0, f);
    return !fclose(f);
}

int main(int argc, char** argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    g_pics = g_font = 1;
    g_copy = calloc(NCOPY, sizeof *g_copy);
    assert(g_copy);
    test_reader();
    test_art();
    test_strings();
    test_last_used();
    test_runs();
    test_glyphs();
    test_textures();
    test_format();
    if (argc > 1) {
        if (!write_sheet(argv[1])) { printf("pad_icons_test: could not write %s\n", argv[1]); return 1; }
        printf("pad_icons_test: the pictures are in %s\n", argv[1]);
    }
    puts("PASS: another controller's buttons");
    return 0;
}
