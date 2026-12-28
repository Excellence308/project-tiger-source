// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: the player's own element, and the colour of the grenade and melee boxes, for the mods
// (d1mods.c). Build 56578.
//
// The element is that of the worn subclass. The player's own profile is at [eboot+0x26BC148]: 340
// slots of 32 bytes from +0x38 (the item's content index, its instance at +8), and the instances worn
// from +0x2B80 (notes/ps4-56578-equip-2026-11-01.md).
//
// The boxes are pictures (cui::c_bitmap_widget) in the HUD's tree. A picture has its layout's name at
// +0x20 and the colour it is drawn in at +0x140, four floats. Only two of them have the abilities'
// blue: a ready box, and the small bars under it for further charges. The game leaves the colour alone
// once a box is made, and makes the HUD anew at a loading screen or another subclass, so both are looked for
// ten times a second, and only a colour that is the game's or one of ours is ever replaced.
//
// The game draws a picture again only when something about it changes, and a colour written here is not
// something it notices: a box kept its old colour until the ability was used. So a picture that gets another
// colour is hidden for one frame and shown again, both with the game's own function.
#include <stdatomic.h>
#include <string.h>
#include <time.h>

#include "d1abilities.h"
#include "d1mods.h"

enum {
    VA_PROFILE = 0x26BC148, SLOTS = 0x38, SLOT_SIZE = 32, SLOT_COUNT = 340, WORN = 0x2B80, WORN_COUNT = 20,
    WINDOW_SCREENS = 0xD0, SCREEN_NODE = 0x510,
    WIDGET_KIND = 0x1E, WIDGET_FLAGS = 0xA8, WIDGET_NAME = 0x20, WIDGET_NODE = 0x38, WIDGET_CHILDREN = 0x48,
    BITMAP_VT = 0x194D2E0, BITMAP_COLOUR = 0x140,
};
#define HUD_SCREEN 0x2FF97421u
#define BOX_READY  0xD6B3CCB0u
#define BOX_CHARGE 0x4CF26890u

static u64 g_eboot = 0x400000;  // the tests have their own

// The subclasses' content indexes (ps4/fixtures/56578/items/subclass-grid.tsv; a test holds the two together)
enum { ARC = 1, SOLAR, VOID };
static const char* const k_element[] = {"", "arc", "solar", "void"};
static const struct { u16 item; u8 element; } k_subclass[] = {
    {708, ARC},   {709, SOLAR},  {710, ARC},    {711, VOID},                  // Bladedancer, Gunslinger, Striker, Defender
    {712, SOLAR}, {713, VOID},   {4322, VOID},  {4323, VOID},                 // Sunsinger, Voidwalker, Nightstalker
    {4324, SOLAR}, {4325, SOLAR}, {4326, ARC},  {4327, ARC},                  // Sunbreaker, Stormcaller
};

static atomic_int g_element, g_wanted = -1;  // g_wanted: 0xRRGGBB, -1: the game's own
#define GAME_BLUE 0x4887BA
static int g_given[8], g_given_count;        // the colours boxes were given, the latest last (Game:Main)

const char* d1_abilities_element(void) { return k_element[atomic_load_explicit(&g_element, memory_order_relaxed)]; }
void d1_abilities_colour(int rgb) { atomic_store_explicit(&g_wanted, rgb, memory_order_relaxed); }

static int read_at(u64 at, void* out, u64 n) {
    if (!d1_mem_valid(at, n)) return 0;
    memcpy(out, (const void*)(uintptr_t)at, n);
    return 1;
}

static int worn_element(void) {
    u64 profile, worn[WORN_COUNT];
    if (!read_at(g_eboot + VA_PROFILE, &profile, 8) || !profile || !d1_mem_valid(profile, WORN + sizeof worn)) return 0;
    memcpy(worn, (const void*)(uintptr_t)(profile + WORN), sizeof worn);
    for (int s = 0; s < SLOT_COUNT; s++) {
        const u8* slot = (const u8*)(uintptr_t)(profile + SLOTS + (u64)s * SLOT_SIZE);
        u16 item;
        u64 instance;
        memcpy(&item, slot, 2);
        memcpy(&instance, slot + 8, 8);
        if (!instance) continue;
        for (size_t k = 0; k < sizeof k_subclass / sizeof *k_subclass; k++) {
            if (k_subclass[k].item != item) continue;
            for (int w = 0; w < WORN_COUNT; w++)
                if (worn[w] == instance) return k_subclass[k].element;
        }
    }
    return 0;
}

static void to_floats(int rgb, float out[3]) {
    for (int i = 0; i < 3; i++) out[i] = (float)((rgb >> (16 - 8 * i)) & 0xFF) / 255.0f;
}

static int same(const float a[3], const float b[3]) {
    for (int i = 0; i < 3; i++)
        if (!(a[i] - b[i] < 0.002f && b[i] - a[i] < 0.002f)) return 0;
    return 1;
}

static u64 g_hidden[16];  // the pictures to show again (Game:Main)
static int g_hidden_count;

typedef struct { float now[3]; int seen, show; } Paint;

// the game's own colour or one we gave: a HUD that was away while the colour changed can come back with an older one
static int known(const float c[3]) {
    float k[3];
    for (int i = -1; i < g_given_count; i++) {
        to_floats(i < 0 ? GAME_BLUE : g_given[i], k);
        if (same(c, k)) return 1;
    }
    return 0;
}

static void repaint(u64 widget, const Paint* p) {
    float c[3];
    u32 flags;
    if (!read_at(widget + WIDGET_FLAGS, &flags, 4)) return;
    if (p->show) {
        for (int i = 0; i < g_hidden_count; i++) {
            if (g_hidden[i] != widget) continue;
            if (!(flags & 3)) d1_cui_show(widget, 1);
            g_hidden[i] = g_hidden[--g_hidden_count];
            return;
        }
        return;
    }
    if (!read_at(widget + BITMAP_COLOUR, c, sizeof c) || same(c, p->now) || !known(c)) return;
    memcpy((void*)(uintptr_t)(widget + BITMAP_COLOUR), p->now, sizeof p->now);
    if (g_hidden_count < 16 && (flags & 3) && d1_cui_show(widget, 0)) g_hidden[g_hidden_count++] = widget;
}

static void paint(u64 widget, int depth, Paint* p) {
    u64 vt, node, head = widget + WIDGET_CHILDREN;
    u32 name;
    if (depth > 32 || ++p->seen > 20000) return;
    if (!read_at(widget, &vt, 8) || !read_at(widget + WIDGET_NAME, &name, 4)) return;
    if (vt == g_eboot + BITMAP_VT && (name == BOX_READY || name == BOX_CHARGE)) {
        repaint(widget, p);
        return;
    }
    if (!read_at(head, &node, 8)) return;
    for (int i = 0; i < 2048 && node > WIDGET_NODE && node != head; i++) {
        u64 next, child = node - WIDGET_NODE;
        u8 flags;
        if (read_at(child + WIDGET_KIND, &flags, 1) && (flags & 1)) paint(child, depth + 1, p);
        if (!read_at(node, &next, 8) || next == node) return;
        node = next;
    }
}

static void each_box(u64 manager, Paint* p) {
    u64 node, head = manager + WINDOW_SCREENS;
    if (!read_at(head, &node, 8)) return;
    for (int i = 0; i < 64 && node > SCREEN_NODE && node != head; i++) {
        u64 next;
        u32 name;
        if (read_at(node - SCREEN_NODE + WIDGET_NAME, &name, 4) && name == HUD_SCREEN) paint(node - SCREEN_NODE, 0, p);
        if (!read_at(node, &next, 8) || next == node) break;
        node = next;
    }
}

static void paint_boxes(u64 manager, int rgb) {
    Paint p = {.show = 0};
    int new = rgb >= 0;
    for (int i = 0; i < g_given_count; i++) new &= g_given[i] != rgb;
    if (new && g_given_count == 8) memmove(g_given, g_given + 1, --g_given_count * sizeof *g_given);
    if (new) g_given[g_given_count++] = rgb;
    to_floats(rgb < 0 ? GAME_BLUE : rgb, p.now);
    each_box(manager, &p);
}

void d1_abilities_frame(u64 cui_manager) {
    static u64 last;
    static int hid;  // in the frame before this one
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    u64 now = (u64)t.tv_sec * 1000 + (u64)t.tv_nsec / 1000000;
    int look = !last || now - last >= 100;
    if (g_hidden_count && (hid || look)) {
        Paint p = {.show = 1};
        each_box(cui_manager, &p);  // one that isn't there now waits until its HUD is back
    }
    hid = 0;
    if (!look) return;
    last = now;
    if (!d1_mods_on()) return;
    int element = worn_element();
    if (atomic_exchange_explicit(&g_element, element, memory_order_relaxed) != element)
        d1_log("[mods] the player's element: %s", element ? k_element[element] : "not known");
    int rgb = atomic_load_explicit(&g_wanted, memory_order_relaxed);
    if (rgb < 0 && !g_given_count) return;
    int before = g_hidden_count;
    paint_boxes(cui_manager, rgb);
    hid = g_hidden_count > before;
}
