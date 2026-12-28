// SPDX-License-Identifier: GPL-2.0-or-later
// The player's element and the colour of the ability boxes (d1abilities.c), on a profile and a HUD
// built here the way the game lays them out. No game, no window. Run from native/.
#include <assert.h>
#ifdef NDEBUG
#error assertions required
#endif
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static long now_ms = 1000;
static int test_time(struct timespec* t) { t->tv_sec = now_ms / 1000; t->tv_nsec = now_ms % 1000 * 1000000; return 0; }
#include "../src/d1abilities.h"
#undef clock_gettime
#define clock_gettime(id, t) test_time(t)
#include "../src/d1abilities.c"

static u8 eboot[0x2758000], profile[0x7000], heap[64][0x200];
static int used, mods_on = 1;

static int within(u64 at, u64 n, const void* p, size_t size) { return at >= (u64)(uintptr_t)p && at + n <= (u64)(uintptr_t)p + size; }
int d1_mem_valid(u64 at, u64 n) {
    return within(at, n, eboot, sizeof eboot) || within(at, n, profile, sizeof profile) || within(at, n, heap, sizeof heap);
}
int d1_mods_on(void) { return mods_on; }
void d1_log(const char* fmt, ...) { (void)fmt; }

// Like the game's: a picture is drawn again only when it is hidden or shown, not when its colour is written.
static int shows, show_works = 1;
static int drawn_of(u64 widget);
static void draw(u64 widget);
int d1_cui_show(u64 widget, int on) {
    u32 flags;
    if (!show_works) return 0;
    memcpy(&flags, (const void*)(uintptr_t)(widget + WIDGET_FLAGS), 4);
    assert(!!(flags & 2) == !on);  // never a second time
    flags ^= 2;
    memcpy((void*)(uintptr_t)(widget + WIDGET_FLAGS), &flags, 4);
    if (on) draw(widget);
    shows++;
    return 1;
}

static void put8(u64 at, u64 v) { memcpy((void*)(uintptr_t)at, &v, 8); }

static void item(int slot, u16 content, u64 instance) {
    u8* s = profile + SLOTS + slot * SLOT_SIZE;
    memcpy(s, &content, 2);
    memcpy(s + 8, &instance, 8);
}
static void wear(int entry, u64 instance) { memcpy(profile + WORN + 8 * entry, &instance, 8); }

static void colour(u64 widget, int rgb) {
    float c[4] = {0, 0, 0, 1};
    to_floats(rgb, c);
    memcpy((void*)(uintptr_t)(widget + BITMAP_COLOUR), c, sizeof c);
}
static int colour_of(u64 widget) {
    float c[4];
    memcpy(c, (const void*)(uintptr_t)(widget + BITMAP_COLOUR), sizeof c);
    assert(c[3] == 1);  // the fourth stays the game's
    return (int)(c[0] * 255 + 0.5f) << 16 | (int)(c[1] * 255 + 0.5f) << 8 | (int)(c[2] * 255 + 0.5f);
}

static int drawn[64];
static int at_of(u64 widget) { return (int)((widget - (u64)(uintptr_t)heap) / sizeof heap[0]); }
static int drawn_of(u64 widget) { return drawn[at_of(widget)]; }
static void draw(u64 widget) { drawn[at_of(widget)] = colour_of(widget); }
static int shown(u64 widget) { return *(const u32*)(uintptr_t)(widget + WIDGET_FLAGS) == 0x102426; }

// a widget of the layout's name, last among its parent's children (0: none)
static u64 widget(u64 parent, u64 vt, u32 name) {
    u64 w = (u64)(uintptr_t)heap[used++], head = w + WIDGET_CHILDREN;
    assert(used <= 64);
    memset((void*)(uintptr_t)w, 0, sizeof heap[0]);
    put8(w, g_eboot + vt);
    *(u8*)(uintptr_t)(w + WIDGET_KIND) = 1;
    *(u32*)(uintptr_t)(w + WIDGET_FLAGS) = 0x102426;
    memcpy((void*)(uintptr_t)(w + WIDGET_NAME), &name, 4);
    put8(head, head);
    if (parent) {
        u64 at = parent + WIDGET_CHILDREN, end = at, next;
        for (;;) {
            memcpy(&next, (const void*)(uintptr_t)at, 8);
            if (next == end) break;
            at = next;
        }
        put8(at, w + WIDGET_NODE);
        put8(w + WIDGET_NODE, end);
    }
    return w;
}

enum { CONTAINER_VT = 0x1950000 };
static u64 manager, box[2], bar, lookalike, other_name, white, menu_box;

// the HUD's screen (a screen is bigger than a widget: its list node lies further on) and a menu's
static u64 screen(u32 name) {
    u64 s = widget(0, CONTAINER_VT, name);
    used += 2;
    return s;
}
static void hud(void) {
    used = 0;
    u64 menu = screen(0x11111111), s = screen(HUD_SCREEN), head = manager + WINDOW_SCREENS;
    put8(head, menu + SCREEN_NODE);
    put8(menu + SCREEN_NODE, s + SCREEN_NODE);
    put8(s + SCREEN_NODE, head);
    menu_box = widget(menu, BITMAP_VT, BOX_READY);
    colour(menu_box, 0x4887BA);
    u64 list = widget(widget(s, CONTAINER_VT, 1), CONTAINER_VT, 2);
    for (int i = 0; i < 2; i++) {
        u64 one = widget(list, CONTAINER_VT, 3);
        white = widget(one, BITMAP_VT, 0x082523F4);
        colour(white, 0xFFFFFF);
        box[i] = widget(one, BITMAP_VT, BOX_READY);
        colour(box[i], 0x4887BA);
        if (i) continue;
        bar = widget(widget(one, CONTAINER_VT, 4), BITMAP_VT, BOX_CHARGE);
        colour(bar, 0x4887BA);
    }
    lookalike = widget(list, CONTAINER_VT, BOX_READY);  // the name, but not a picture
    colour(lookalike, 0x4887BA);
    other_name = widget(list, BITMAP_VT, 5);            // the blue, but another picture
    colour(other_name, 0x4887BA);
    draw(box[0]);
    draw(box[1]);
    draw(bar);
}

// a look at the boxes, and the frame after it
static void frame(void) {
    now_ms += 100;
    d1_abilities_frame(manager);
    d1_abilities_frame(manager);
    assert(colour_of(white) == 0xFFFFFF && colour_of(lookalike) == 0x4887BA && colour_of(other_name) == 0x4887BA &&
           colour_of(menu_box) == 0x4887BA);
}
static int is(u64 widget, int rgb) { return colour_of(widget) == rgb && drawn_of(widget) == rgb && shown(widget); }
static int all(int rgb) { return is(box[0], rgb) && is(box[1], rgb) && is(bar, rgb); }

static void elements(void) {
    // the committed table of subclasses, whole: nothing missing and nothing more
    FILE* f = fopen("../ps4/fixtures/56578/items/subclass-grid.tsv", "r");
    assert(f);
    char line[256];
    size_t rows = 0;
    while (fgets(line, sizeof line, f)) {
        int content = atoi(line), known = 0;
        if (!content) continue;
        for (size_t i = 0; i < sizeof k_subclass / sizeof *k_subclass; i++) known += k_subclass[i].item == content;
        assert(known == 1);
        rows++;
    }
    fclose(f);
    assert(rows == sizeof k_subclass / sizeof *k_subclass);

    frame();
    assert(!strcmp(d1_abilities_element(), ""));  // no profile yet
    put8(g_eboot + VA_PROFILE, (u64)(uintptr_t)profile);
    frame();
    assert(!strcmp(d1_abilities_element(), ""));  // an empty one

    // a Titan with all three, wearing one
    item(40, 710, 0xD1001);
    item(41, 711, 0xD1002);
    item(42, 4324, 0xD1003);
    item(93, 9000, 0xD1004);
    wear(6, 0xD1004);
    frame();
    assert(!strcmp(d1_abilities_element(), ""));
    static const struct { u64 instance; const char* element; } worn[] = {{0xD1001, "arc"}, {0xD1002, "void"}, {0xD1003, "solar"}};
    for (int i = 0; i < 3; i++) {
        wear(0, worn[i].instance);
        frame();
        assert(!strcmp(d1_abilities_element(), worn[i].element));
    }
    for (size_t i = 0; i < sizeof k_subclass / sizeof *k_subclass; i++) {
        item(42, k_subclass[i].item, 0xD1003);
        frame();
        assert(!strcmp(d1_abilities_element(), k_element[k_subclass[i].element]));
    }
    put8(g_eboot + VA_PROFILE, 0x1000);  // a pointer that leads nowhere
    frame();
    assert(!strcmp(d1_abilities_element(), ""));
}

static void boxes(void) {
    frame();
    assert(all(0x4887BA));  // nobody asked
    d1_abilities_colour(0xD25A1C);
    now_ms += 50;
    d1_abilities_frame(manager);
    assert(all(0x4887BA));  // ten times a second, not every frame
    now_ms += 50;
    d1_abilities_frame(manager);
    assert(!shown(box[0]) && !shown(box[1]) && !shown(bar));  // for one frame, so that the game draws them again
    d1_abilities_frame(manager);
    assert(all(0xD25A1C) && shows == 6);
    frame();
    assert(all(0xD25A1C) && shows == 6);  // and only when the colour changes

    d1_abilities_colour(0);  // from ours to ours, black too
    frame();
    assert(all(0));
    d1_abilities_colour(0x75488A);
    frame();
    assert(all(0x75488A));

    hud();  // the game made its HUD anew
    assert(all(0x4887BA));
    frame();
    assert(all(0x75488A));

    colour(box[1], 0x123456);  // the game gave a box a colour we don't know: left alone
    frame();
    assert(colour_of(box[1]) == 0x123456 && colour_of(box[0]) == 0x75488A);
    colour(box[1], 0x75488A);

    // a box the game itself has hidden stays hidden
    *(u32*)(uintptr_t)(bar + WIDGET_FLAGS) = 0x102424;
    d1_abilities_colour(0x112233);
    frame();
    assert(!shown(bar) && colour_of(bar) == 0x112233 && is(box[0], 0x112233));
    *(u32*)(uintptr_t)(bar + WIDGET_FLAGS) = 0x102426;
    draw(bar);

    // the HUD goes away between hiding and showing, and comes back
    u64 first, none = manager + WINDOW_SCREENS;
    memcpy(&first, (const void*)(uintptr_t)none, 8);
    d1_abilities_colour(0x445566);
    now_ms += 100;
    d1_abilities_frame(manager);
    int before = shows;
    put8(none, none);
    d1_abilities_frame(manager);
    assert(shows == before && !shown(box[0]));
    put8(none, first);
    frame();
    assert(all(0x445566));

    // away while the colour changes twice, and while it goes back to the game's
    put8(none, none);
    d1_abilities_colour(0x665544);
    frame();
    d1_abilities_colour(0x778899);
    frame();
    put8(none, first);
    frame();
    assert(all(0x778899));
    put8(none, none);
    d1_abilities_colour(-1);
    frame();
    frame();
    put8(none, first);
    frame();
    assert(all(GAME_BLUE));

    // made anew in that frame: the new one is only given its colour
    d1_abilities_colour(0x445566);
    now_ms += 100;
    d1_abilities_frame(manager);
    hud();
    frame();
    assert(all(0x445566));
    for (int i = 0; i < 20; i++) {  // more colours than are remembered
        d1_abilities_colour(0x010203 * (i + 1));
        frame();
        assert(all(0x010203 * (i + 1)));
    }
    show_works = 0;  // a build where the function isn't found: the colour alone
    d1_abilities_colour(0x75488A);
    frame();
    assert(colour_of(box[0]) == 0x75488A && shown(box[0]));
    show_works = 1;
    hud();
    frame();

    d1_abilities_colour(-1);
    frame();
    assert(all(0x4887BA));
    d1_abilities_colour(0x4CA3B2);
    frame();
    assert(all(0x4CA3B2));
    d1_abilities_colour(-1);
    frame();
    assert(all(0x4887BA));

    mods_on = 0;
    d1_abilities_colour(0xFFFFFF);
    frame();
    assert(all(0x4887BA));
    mods_on = 1;

    // broken lists end, whatever they point at
    put8(box[0] + WIDGET_NODE, box[0] + WIDGET_NODE);
    frame();
    put8(manager + WINDOW_SCREENS, 0x1234);
    frame();
    put8(manager + WINDOW_SCREENS, 0);
    frame();
}

int main(void) {
    g_eboot = (u64)(uintptr_t)eboot;
    manager = g_eboot + 0x2757090;
    hud();
    elements();
    boxes();
    puts("PASS: abilities");
    return 0;
}
