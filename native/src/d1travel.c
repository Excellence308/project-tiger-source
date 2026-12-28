// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: from a social space straight to a destination, for the mods (d1mods.c, ../../mods/tower-travel). Build 56578.
//
// The game has no launch from the Tower. Its launch countdown (0x78BAC0) only starts in the state setup:orbit, and the
// Director is not even there to open: its pages are in the interface package ui_orbit, which is loaded in orbit alone
// (0xAC4A40: one set of packages for each stage of the interface).
//
// But it goes from one activity to the next by itself. When a mission is followed by another, the one to come is noted in
// a record (0x574EF0, filled at 0x56F8BF), CONTINUE makes "orbit" the fireteam's goal (0x783E90), and the first step of
// orbit (0x7AC910) launches what the record names, at once and without the countdown. The same three steps are taken here
// with the activity the player picked. So orbit is still passed through, on the loading screen, and everything the servers and the rest
// of the fireteam see is the game's own way of doing it.
//
// The goal needs the reason 0, "normal flow", as CONTINUE gives it: the way out (0x7A5506) empties the record for
// every other reason but those of an activity that starts over, "return to orbit" among them.
//
// Nothing of the game's code is changed. The functions called are its own, and called only when all of them are the expected ones.
#include <stdatomic.h>
#include <string.h>
#include <time.h>

#include "d1travel.h"

enum {
    MODE_ONLINE = 3, STATE_ORBIT = 27, STATE_IN_WORLD = 36,  // the world controller's states (their names: 0x1945340)
    STAGE_SOCIAL = 9,                                        // the interface's stage that has ui_social
    REASON_NORMAL = 0, FIRETEAM = 0, PLAYER_FULL = 4,
    LAUNCH_AT_ONCE = 1,                                      // the record's type: orbit takes 1 and 2
    ACTIVITIES = 1024,
};

// What a launch names: the game's 0x8C bytes. After these come up to 32 pairs, `pairs` of them in use.
typedef struct { u8 type, pad; u16 activity; u8 tier, pad2; u16 variant; s32 pairs; u16 pair[32][2]; } Launch;
_Static_assert(sizeof(Launch) == 0x8C && offsetof(Launch, activity) == 2 && offsetof(Launch, variant) == 6 && offsetof(Launch, pairs) == 8, "the game's layout");
typedef struct { u16 activity, pad; u32 status, who; } Start;  // status 0: it can start

typedef struct {
    u8 (PS4_SYSV_ABI *mode_is)(u32 mode);
    u32 (PS4_SYSV_ABI *state)(void);
    u32 (PS4_SYSV_ABI *goal)(u32 fireteam);
    u32 (PS4_SYSV_ABI *stage)(void);
    u8 (PS4_SYSV_ABI *leads)(u32 fireteam);
    u16 (PS4_SYSV_ABI *playing)(void);
    void* (PS4_SYSV_ABI *player)(u32 what);
    void* (PS4_SYSV_ABI *activity)(u32 activity);
    u8 (PS4_SYSV_ABI *needs_addon)(u32 activity);
    u8 (PS4_SYSV_ABI *let_in)(void* player, u32 activity);   // level, quests and bans; what the loading screen asks at the end
    void (PS4_SYSV_ABI *size_fits)(u32 activity, Start* out);  // the fireteam's size
    u8 (PS4_SYSV_ABI *has_tiers)(void* player, u32 activity);
    u8 (PS4_SYSV_ABI *tier)(void* player, u32 activity);
    Launch* (PS4_SYSV_ABI *record)(void);
    void (PS4_SYSV_ABI *clear)(Launch* l);
    void (PS4_SYSV_ABI *note)(Launch* record, const Launch* l);
    u8 (PS4_SYSV_ABI *set_goal)(u32 fireteam, u32 state, u32 reason);
} Game;

// The functions in Game's order, then the two places this relies on without calling them. sum: FNV-1a over the 48 bytes there
// (tools/travel_test.c holds them against the executable).
#define SUM_BYTES 48
static const struct { u32 va, sum; } k_code[] = {
    {0x752150, 0xCF2AF936}, {0x7850A0, 0x89D56C5C}, {0x785060, 0xF6204A90}, {0x788DD0, 0xDBFCF8A0}, {0x7754D0, 0x2B9F09FD},
    {0x78DF40, 0x27DAC36B}, {0x5753C0, 0xAC71A273}, {0x269050, 0x75CDFDE0}, {0x5505A0, 0x583ADA7E}, {0x547EF0, 0xF2A74840},
    {0x547460, 0x7A06F8F7}, {0x26B6D0, 0x1961CF51}, {0x26B7F0, 0xE28DDDCE}, {0x574EF0, 0x8039044B}, {0x1018280, 0x45EB2D12},
    {0x574DC0, 0x9430CA9D}, {0x783E90, 0x8EC6B4DC},
    {0x7A5506, 0x1E0D06CF},  // the way out: which reasons empty the record
    {0x7ACA89, 0x0896773C},  // orbit's step: a leader with a record of type 1 or 2 launches it
};
_Static_assert(sizeof(Game) / sizeof(void*) == sizeof k_code / sizeof *k_code - 2, "one address for each function");

static u64 g_image = 0x400000;  // the tests have their own
static Game g_game;
static int g_bound;             // 1: g_game can be used, -1: this isn't the code it is made for (Game:Main)

static atomic_ullong g_asked_ms;  // when d1_travel_here was last asked
static atomic_int g_here, g_go = -1;
enum { KNOWN = 1, YES = 2, ASKED = 4 };
static atomic_uchar g_answer[ACTIVITIES];

static u64 clock_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u64)t.tv_sec * 1000 + (u64)t.tv_nsec / 1000000;
}

int d1_travel_here(void) {
    atomic_store_explicit(&g_asked_ms, clock_ms(), memory_order_relaxed);
    return atomic_load_explicit(&g_here, memory_order_acquire);
}

int d1_travel_may(int activity) {
    if (activity < 0 || activity >= ACTIVITIES) return 0;
    if (!atomic_load_explicit(&g_here, memory_order_acquire)) return -1;
    u8 a = atomic_load_explicit(&g_answer[activity], memory_order_relaxed);
    if (a & KNOWN) return !!(a & YES);
    atomic_fetch_or_explicit(&g_answer[activity], ASKED, memory_order_relaxed);
    return -1;
}

int d1_travel_go(int activity) {
    int none = -1;
    return activity >= 0 && activity < ACTIVITIES && atomic_load_explicit(&g_here, memory_order_acquire) &&
           atomic_compare_exchange_strong(&g_go, &none, activity);
}

// The first address whose code isn't the expected one, or 0
static u32 other_code(void) {
    for (size_t i = 0; i < sizeof k_code / sizeof *k_code; i++) {
        const u8* code = (const u8*)(uintptr_t)(g_image + k_code[i].va);
        u32 sum = 0x811C9DC5;
        if (!d1_mem_valid((u64)(uintptr_t)code, SUM_BYTES)) return k_code[i].va;
        for (int b = 0; b < SUM_BYTES; b++) sum = (sum ^ code[b]) * 0x01000193;
        if (sum != k_code[i].sum) return k_code[i].va;
    }
    return 0;
}

static void take_code(void) {
    u32 other = other_code();
    g_bound = other ? -1 : 1;
    if (other) {
        d1_log("[travel] unexpected code at eboot+0x%x: destinations are only launched from orbit", other);
        return;
    }
    void* at[sizeof(Game) / sizeof(void*)];
    for (size_t i = 0; i < sizeof at / sizeof *at; i++) at[i] = (void*)(uintptr_t)(g_image + k_code[i].va);
    memcpy(&g_game, at, sizeof at);
}

// In a social space, with nothing under way, and the one the fireteam follows (alone, that is the player)
static int can_leave(void) {
    return g_game.mode_is(MODE_ONLINE) && g_game.state() == STATE_IN_WORLD && g_game.goal(FIRETEAM) == STATE_IN_WORLD &&
           g_game.stage() == STAGE_SOCIAL && g_game.leads(FIRETEAM);
}

// Why the game would turn the player away, or NULL. It asks the same when the destination has loaded; then it's back to orbit.
static const char* refusal(int activity) {
    void* player = g_game.player(PLAYER_FULL);
    Start start = {0};
    if (!player) return "the Guardian isn't loaded";
    if (!g_game.activity((u32)activity)) return "there is no such activity";
    if (g_game.playing() == activity) return "that is where you are";
    if (g_game.needs_addon((u32)activity)) return "it belongs to an add-on that isn't there";
    if (!g_game.let_in(player, (u32)activity)) return "its requirements are not met";
    g_game.size_fits((u32)activity, &start);
    return start.status ? "it doesn't fit the fireteam's size" : NULL;
}

static void launch(int activity) {
    const char* why = refusal(activity);
    if (why) {
        d1_log("[travel] activity %d: not launched, %s", activity, why);
        return;
    }
    // as the Director fills it in when a destination is chosen (0x9DF1DB), and the end of a mission (0x56F7EF)
    void* player = g_game.player(PLAYER_FULL);
    _Alignas(16) Launch l = {0};
    g_game.clear(&l);
    l.type = LAUNCH_AT_ONCE;
    l.activity = (u16)activity;
    l.tier = g_game.has_tiers(player, (u32)activity) ? g_game.tier(player, (u32)activity) : 0xFF;
    l.pairs = 0;
    Launch* record = g_game.record();
    g_game.note(record, &l);
    if (!g_game.set_goal(FIRETEAM, STATE_ORBIT, REASON_NORMAL)) {
        g_game.clear(record);  // or the next return to orbit would launch it
        d1_log("[travel] activity %d: not launched, the fireteam's goal can't be changed now", activity);
        return;
    }
    atomic_store_explicit(&g_here, 0, memory_order_release);
    d1_log("[travel] to activity %d (tier %d), through orbit without a stop", activity, l.tier == 0xFF ? -1 : l.tier);
}

void d1_travel_frame(void) {
    static int was;
    static u64 looked;
    u64 asked = atomic_load_explicit(&g_asked_ms, memory_order_relaxed), now = clock_ms();
    int here = 0;
    if (asked && now - asked < 2000 && g_bound >= 0) {
        if (!g_bound) take_code();
        here = g_bound > 0 && can_leave();
    }
    if (here && (!was || now - looked >= 10000)) {  // a quest handed in here can open a mission: look again, the old answer counts meanwhile
        looked = now;
        for (int i = 0; i < ACTIVITIES; i++) {
            if (!was) atomic_store_explicit(&g_answer[i], 0, memory_order_relaxed);
            else if (atomic_load_explicit(&g_answer[i], memory_order_relaxed)) atomic_fetch_or_explicit(&g_answer[i], ASKED, memory_order_relaxed);
        }
    }
    was = here;
    atomic_store_explicit(&g_here, here, memory_order_release);
    int activity = atomic_exchange(&g_go, -1);
    if (!here) return;
    if (activity >= 0) {
        launch(activity);
        return;
    }
    for (int i = 0, done = 0; i < ACTIVITIES && done < 8; i++) {
        if (!(atomic_load_explicit(&g_answer[i], memory_order_relaxed) & ASKED)) continue;
        atomic_store_explicit(&g_answer[i], refusal(i) ? KNOWN : KNOWN | YES, memory_order_relaxed);
        done++;
    }
}
