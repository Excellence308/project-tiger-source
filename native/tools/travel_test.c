// SPDX-License-Identifier: GPL-2.0-or-later
// From a social space straight to a destination (d1travel.c), on a small stand-in for the game: a fireteam's goal, the
// record of the activity to come, and what the way out and orbit do with it (56578: 0x7A5506 and 0x7ACA89). With
// D1_EBOOT, every address and code check against the executable. No game, no window. Run from native/.
#include <assert.h>
#ifdef NDEBUG
#error assertions required
#endif
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static long clock_now = 1000;
static int test_time(struct timespec* t) { t->tv_sec = clock_now / 1000; t->tv_nsec = clock_now % 1000 * 1000000; return 0; }
#include "../src/d1travel.h"
#undef clock_gettime
#define clock_gettime(id, t) test_time(t)
#include "../src/d1travel.c"

static u8 image[0x1019000];
int d1_mem_valid(u64 at, u64 n) { return at >= (u64)(uintptr_t)image && at + n <= (u64)(uintptr_t)image + sizeof image; }
static char said[1024];
void d1_log(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(said, sizeof said, fmt, ap);
    va_end(ap);
}

// ---- the stand-in ----
static struct { u32 mode, state, goal, reason, stage; int leads, goal_taken; u16 playing; Launch record; int launched, tier, calls, looks; } w;
static int no_guardian, tiers;

static u8 PS4_SYSV_ABI g_mode_is(u32 m) { w.calls++; return w.mode == m; }
static u32 PS4_SYSV_ABI g_state(void) { return w.state; }
static u32 PS4_SYSV_ABI g_goal(u32 f) { assert(!f); return w.goal; }
static u32 PS4_SYSV_ABI g_stage(void) { return w.stage; }
static u8 PS4_SYSV_ABI g_leads(u32 f) { assert(!f); return (u8)w.leads; }
static u16 PS4_SYSV_ABI g_playing(void) { return w.playing; }
static void* PS4_SYSV_ABI g_player(u32 what) { assert(what == 4); return no_guardian ? NULL : &w; }
static void* PS4_SYSV_ABI g_activity(u32 a) { w.looks++; return a < 653 ? &w : NULL; }
static u8 PS4_SYSV_ABI g_needs_addon(u32 a) { return a == 94; }
static u8 PS4_SYSV_ABI g_let_in(void* p, u32 a) { assert(p == &w); return a != 160; }
static void PS4_SYSV_ABI g_size_fits(u32 a, Start* s) { s->activity = (u16)a; s->status = a == 12 ? 8 : 0; s->who = 0; }
static u8 PS4_SYSV_ABI g_has_tiers(void* p, u32 a) { assert(p == &w && a); return (u8)tiers; }
static u8 PS4_SYSV_ABI g_tier(void* p, u32 a) { assert(p == &w && a); return 1; }
static Launch* PS4_SYSV_ABI g_record(void) { return &w.record; }
static void PS4_SYSV_ABI g_clear(Launch* l) { memset(l, 0, sizeof *l); l->activity = l->variant = 0xFFFF; l->tier = 0xFF; }
static void PS4_SYSV_ABI g_note(Launch* r, const Launch* l) { *r = *l; }
static u8 PS4_SYSV_ABI g_set_goal(u32 f, u32 state, u32 reason) {
    assert(!f);
    if (!w.goal_taken) return 0;
    w.goal = state;
    w.reason = reason;
    return 1;
}

static void tower(void) {
    memset(&w, 0, sizeof w);
    w.mode = 3, w.state = w.goal = 36, w.stage = 9, w.leads = 1, w.goal_taken = 1, w.playing = 1, w.launched = -1;
    g_clear(&w.record);
    no_guardian = tiers = 0;
    said[0] = 0;
}
// what the game does next: the way out keeps the record for a few reasons only, and orbit launches what it finds
static void leave(void) {
    if (w.goal != 27) return;
    w.state = 23;
    if (w.reason != 0 && w.reason != 5 && w.reason != 6 && w.reason != 0x119) g_clear(&w.record);
    w.state = 27;
    if (w.leads && (w.record.type == 1 || w.record.type == 2) && w.record.activity != 0xFFFF) {
        w.launched = w.record.activity;
        w.tier = w.record.tier;
        w.goal = 36;
    }
}
static void frame(void) { clock_now += 16; d1_travel_frame(); }
static void arrive(void) {  // the last place is left behind, and the mod looks around
    w.state = 31;
    d1_travel_here();
    frame();
    assert(!d1_travel_here());
    w.state = 36;
    frame();
}

static void nobody_asks(void) {
    tower();
    for (int i = 0; i < 100; i++) frame();
    assert(!w.calls);  // with the mod off the game is left alone
    assert(d1_travel_may(93) == -1 && !d1_travel_go(93));
    assert(!d1_travel_here());
    frame();
    assert(w.calls == 1 && d1_travel_here());
    clock_now += 5000;  // the mod was switched off
    int before = w.calls;
    frame();
    frame();
    assert(w.calls == before);
}

static void only_from_the_tower(void) {
    static const struct { const char* what; size_t at; u32 value; } not_here[] = {
        {"offline", offsetof(__typeof__(w), mode), 1},          {"loading", offsetof(__typeof__(w), state), 31},
        {"orbit", offsetof(__typeof__(w), state), 27},          {"already leaving", offsetof(__typeof__(w), goal), 27},
        {"patrol", offsetof(__typeof__(w), stage), 7},          {"the Crucible", offsetof(__typeof__(w), stage), 8},
        {"another leads", offsetof(__typeof__(w), leads), 0},
    };
    for (size_t i = 0; i < sizeof not_here / sizeof *not_here; i++) {
        tower();
        arrive();
        assert(d1_travel_here() && d1_travel_go(93));  // asked for just before
        memcpy((char*)&w + not_here[i].at, &not_here[i].value, 4);
        u32 goal = w.goal;
        frame();
        if (d1_travel_here() || w.goal != goal || w.record.type) { fprintf(stderr, "%s: it went off\n", not_here[i].what); abort(); }
        assert(!d1_travel_go(93) && d1_travel_may(93) == -1);
    }
    // and a pick that came too late isn't made up for in the next place
    tower();
    arrive();
    frame();
    assert(w.goal == 36 && !w.record.type);
}

static void there_at_once(void) {
    tower();
    arrive();
    assert(d1_travel_go(93) && !d1_travel_go(96));  // one at a time
    frame();
    assert(w.goal == 27 && w.record.type == 1 && w.record.activity == 93 && w.record.tier == 0xFF && w.record.variant == 0xFFFF && !w.record.pairs);
    assert(!d1_travel_here() && !d1_travel_go(96));
    assert(strstr(said, "activity 93"));
    leave();
    assert(w.launched == 93 && w.goal == 36);
    // an activity with tiers starts at the one the Director would take
    tower();
    tiers = 1;
    arrive();
    assert(d1_travel_go(15));
    frame();
    leave();
    assert(w.launched == 15 && w.tier == 1);
}

static void refused(void) {
    static const struct { int activity; const char* why; } no[] = {{94, "add-on"}, {160, "requirements"}, {12, "size"}, {700, "no such"}, {1, "where you are"}};
    for (size_t i = 0; i < sizeof no / sizeof *no; i++) {
        tower();
        arrive();
        assert(d1_travel_may(no[i].activity) == -1);
        frame();
        assert(d1_travel_may(no[i].activity) == 0);
        assert(d1_travel_go(no[i].activity));
        frame();
        assert(w.goal == 36 && !w.record.type && strstr(said, no[i].why));
        assert(d1_travel_here());  // still there, and another can be picked
    }
    assert(d1_travel_may(-1) == 0 && d1_travel_may(ACTIVITIES) == 0 && !d1_travel_go(-1) && !d1_travel_go(ACTIVITIES));
    tower();
    no_guardian = 1;
    arrive();
    assert(d1_travel_go(93));
    frame();
    assert(w.goal == 36 && !w.record.type);
    // the goal isn't taken: nothing may be left for the next return to orbit
    tower();
    w.goal_taken = 0;
    arrive();
    assert(d1_travel_go(93));
    frame();
    assert(w.goal == 36 && !w.record.type && w.record.activity == 0xFFFF);
}

static void answers(void) {
    tower();
    arrive();
    for (int a = 100; a < 120; a++) assert(d1_travel_may(a) == -1);
    w.looks = 0;
    frame();
    assert(w.looks == 8);  // a few a frame
    frame();
    frame();
    for (int a = 100; a < 120; a++) assert(d1_travel_may(a) == 1);
    assert(w.looks == 20);
    for (int i = 0; i < 100; i++) frame();
    assert(w.looks == 20);  // and not every frame
    // looked at again after a while (a quest was handed in), with the old answer until then
    no_guardian = 1;
    clock_now += 9000;
    d1_travel_here();
    frame();
    assert(d1_travel_may(100) == 0 || d1_travel_may(110) == 1);
    frame();
    frame();
    for (int a = 100; a < 120; a++) assert(d1_travel_may(a) == 0);
    // forgotten in the next place
    arrive();
    assert(d1_travel_may(100) == -1);
}

static void other_build(void) {
    g_bound = 0;
    g_image = (u64)(uintptr_t)image;
    tower();
    d1_travel_here();
    frame();
    assert(g_bound == -1 && strstr(said, "unexpected code") && !d1_travel_here() && !w.calls);
    said[0] = 0;
    frame();
    assert(!said[0]);  // said once
}

static void eboot_sites(const char* path) {
    FILE* f = fopen(path, "rb");
    assert(f);
    assert(!fseek(f, 0x4000, SEEK_SET) && fread(image, 1, sizeof image, f) == sizeof image);
    fclose(f);
    assert(!other_code());
    for (size_t i = 0; i < sizeof k_code / sizeof *k_code; i++)
        for (int b = 0; b < SUM_BYTES; b++) {
            image[k_code[i].va + b] ^= 1;
            assert(other_code());
            image[k_code[i].va + b] ^= 1;
        }
    g_bound = 0;
    take_code();
    assert(g_bound == 1 && (u64)(uintptr_t)g_game.set_goal == g_image + 0x783E90 && (u64)(uintptr_t)g_game.mode_is == g_image + 0x752150);
}

int main(void) {
    g_game = (Game){g_mode_is, g_state, g_goal, g_stage, g_leads, g_playing, g_player, g_activity, g_needs_addon,
                    g_let_in, g_size_fits, g_has_tiers, g_tier, g_record, g_clear, g_note, g_set_goal};
    g_bound = 1;
    nobody_asks();
    only_from_the_tower();
    there_at_once();
    refused();
    answers();
    other_build();
    const char* eboot = getenv("D1_EBOOT");
    if (eboot && *eboot) eboot_sites(eboot);
    else puts("travel_test: D1_EBOOT not set, addresses not checked against the executable");
    puts("travel_test: PASS");
    return 0;
}
