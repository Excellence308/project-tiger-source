// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: no cooldown for the player's own sprint, as with the artifact Memory of Jolder, for the mods (d1mods.c,
// ../../mods/no-sprint-cooldown). Build 56578.
//
// A sprint uses up a charge (the ability's +0x1FC, 1 when full), 0.2 of it a second and 0.334 for a slide. Once it is empty, the
// next sprint is refused (0x613B10) until the charge is full again, which it only starts to get 1.334 s after the end of the last
// one, and until the effect that began with that end is over. The artifact's node "Jolder's Joy" gives the sprint ability one of
// its own options, 0x50382BDE, and all that this option holds is another drain: 0 a second instead of 0.2. The artifact's other
// nodes have nothing to do with it.
//
// So the player's sprint is given that option, with the game's own functions for giving an ability an option and for taking
// it back (0x5B10D0, 0x5B1360): they write it into the player's record on this PC and work the ability's values out
// again. Nothing of the game's code is changed, and the servers and the other players aren't told. What the servers say the player
// wears stays as it is; when they say something new the game fills the record anew, without the option, and it is given again.
//
// The way to the ability is the game's own (0x6167A0): the player's unit, the object that moves it, its sprint.
#include <stdatomic.h>
#include <string.h>
#include <time.h>

#include "d1sprint.h"

#define NO_DRAIN 0x50382BDEu
#define NONE     0xFFFFFFFFu

enum {
    CONTENT = 0x1A238A0,                                    // the table of loaded content and what lives in it
    UNIT_ENTITY = 0x2C, UNIT_MOVER = 0x68, MOVER_SPRINT = 0x840, MOVER_SPRINT_AT = 0x848,
    ABILITY_ENTITY = 0x2C, ABILITY_SLOT = 0x244, ABILITY_DRAIN = 0xE08, ABILITY_SIZE = 0xE10,
    PLAYER_ABILITIES = 0x2328,                              // what counts: a Row for each slot
    SERVER_ABILITIES = 0xC68, SERVER_ROW = 0x44, SERVER_EVERY = 0xDBC,  // as the servers have it: rows of a number and 16 options, then 32 for every ability
    SLOTS = 5, OPTIONS = 16, EVERY = 32,
};
typedef struct { u32 ability; u8 number, pad[3]; s32 count; struct { u32 option; s32 times; } has[OPTIONS]; } Row;
_Static_assert(sizeof(Row) == 0x8C, "the game's layout");

typedef struct {
    u8 (PS4_SYSV_ABI *give)(void* ability, const u32* option);
    u8 (PS4_SYSV_ABI *take)(void* ability, const u32* option);
} Game;

// The functions in Game's order, then the places this relies on without calling them. sum: FNV-1a over the 48 bytes there
// (tools/sprint_test.c holds them against the executable).
#define SUM_BYTES 48
static const struct { u32 va, sum; } k_code[] = {
    {0x5B10D0, 0x675D982A}, {0x5B1360, 0x4ED63F43},
    {0x5B1110, 0xB76FD57C},  // what both do
    {0x6207B0, 0xE890D555},  // an option goes into a row, if the ability knows it
    {0x90FC90, 0x9AEBC362},  // the servers' rows become the ones that count
    {0x6167A0, 0x5C373174},  // from the unit to its sprint
    {0x615F40, 0x7CA24BDD},  // the sprint's values from its options, the drain last
};

static u64 g_image = 0x400000;  // the tests have their own
static Game g_game;
static int g_bound;             // 1: g_game can be used, -1: this isn't the code it is made for (Game:Main)
static atomic_int g_cooldown = 1;

void d1_sprint_cooldown(int on) { atomic_store_explicit(&g_cooldown, !!on, memory_order_relaxed); }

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
        d1_log("[sprint] unexpected code at eboot+0x%x: the sprint keeps its cooldown", other);
        return;
    }
    g_game.give = (void*)(uintptr_t)(g_image + k_code[0].va);
    g_game.take = (void*)(uintptr_t)(g_image + k_code[1].va);
}

static int read_at(u64 at, void* out, u64 n) {
    if (!d1_mem_valid(at, n)) return 0;
    memcpy(out, (const void*)(uintptr_t)at, n);
    return 1;
}
#define READ(at, v) read_at((at), &(v), sizeof(v))

// Where the thing with this handle lies in the table of content
static int content(u32 handle, u64* out) {
    u64 table, pages, base, link;
    u32 stride;
    s32 mask;
    if (!handle || handle == NONE || !READ(g_image + CONTENT, table) || !READ(table, pages)) return 0;
    u64 page = pages + (u64)(handle >> 13 & (handle >> 31 ? 0x3FFF : 0x3FF)) * 0x40;
    if (!READ(page + 0x10, base) || !base || !READ(page + 0x30, stride) || !READ(page + 0x34, mask)) return 0;
    u64 at = base + (u64)(handle & 0x1FFF) * stride;
    if (!READ(at + 8, link)) return 0;
    *out = at - ((u64)(s64)mask & link);
    return 1;
}

typedef struct { u64 player, ability; u32 slot; } Sprint;

static int find(Sprint* s) {
    u64 unit, mover, base, at;
    u32 handle, entity, of;
    return d1_local_unit(&s->player, &unit) && READ(unit + UNIT_ENTITY, entity) && READ(unit + UNIT_MOVER, handle) && d1_object(handle, &mover) &&
           READ(mover + MOVER_SPRINT, handle) && READ(mover + MOVER_SPRINT_AT, at) && content(handle, &base) &&
           d1_mem_valid(s->ability = base + at, ABILITY_SIZE) && READ(s->ability + ABILITY_ENTITY, of) && of == entity &&
           READ(s->ability + ABILITY_SLOT, s->slot) && s->slot < SLOTS;
}

// How often the row that counts has the option, and how often it is there because of what the player wears
static int options(const Sprint* s, int* has, int* worn) {
    Row row;
    u32 server[OPTIONS], every[EVERY];
    if (!READ(s->player + PLAYER_ABILITIES + s->slot * sizeof row, row) || !READ(s->player + SERVER_ABILITIES + s->slot * SERVER_ROW + 4, server) ||
        !READ(s->player + SERVER_EVERY, every) || row.count < 0 || row.count > OPTIONS)
        return 0;
    *has = *worn = 0;
    for (int i = 0; i < row.count; i++)
        if (row.has[i].option == NO_DRAIN) *has += row.has[i].times;
    for (int i = 0; i < OPTIONS; i++) *worn += server[i] == NO_DRAIN;
    for (int i = 0; i < EVERY; i++) *worn += every[i] == NO_DRAIN;
    return 1;
}

static int drains(const Sprint* s) {
    float drain;
    return READ(s->ability + ABILITY_DRAIN, drain) && drain != 0;
}

void d1_sprint_frame(void) {
    static int given;        // since the mod asked, and not taken back yet
    static int failed;
    static u64 look;
    static const u32 option = NO_DRAIN;
    int cooldown = atomic_load_explicit(&g_cooldown, memory_order_relaxed), has, worn;
    if ((cooldown && !given) || g_bound < 0) return;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    u64 now = (u64)t.tv_sec * 1000 + (u64)t.tv_nsec / 1000000;
    if (now < look) return;
    look = now + 100;
    if (!g_bound) take_code();
    Sprint s;
    if (g_bound < 0 || !find(&s) || !options(&s, &has, &worn)) return;  // no Guardian in a world: the record keeps what it has until there is
    void* ability = (void*)(uintptr_t)s.ability;
    if (cooldown) {
        given = 0;
        if (has <= worn) return;  // the game filled the record anew since
        g_game.take(ability, &option);
        d1_log("[sprint] the game's own cooldown again");
        return;
    }
    if (worn || (has && !drains(&s))) return;  // the artifact itself, or done already
    if (has) g_game.take(ability, &option);    // in the record, but this ability never heard of it
    g_game.give(ability, &option);
    given = 1;
    int ok = options(&s, &has, &worn) && has && !drains(&s);
    if (ok) d1_log("[sprint] no cooldown for the player's sprint");
    else if (!failed) d1_log("[sprint] the sprint didn't take the option and keeps its cooldown; tried again every ten seconds");
    if (!ok) look = now + 10000;
    failed = !ok;
}
