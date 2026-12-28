// SPDX-License-Identifier: GPL-2.0-or-later
// No cooldown for the player's own sprint (d1sprint.c), on a small stand-in for the game: a Guardian, its sprint and the
// player's record laid out as 56578 has them, and what its two functions do to them. With D1_EBOOT, every code check
// against the executable. No game, no window. Run from native/.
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
#include "../src/d1sprint.h"
#undef clock_gettime
#define clock_gettime(id, t) test_time(t)
#include "../src/d1sprint.c"

#define CODE 0x1019000
static u8 image[0x1A24000], pages[0x4000 * 0x40];
static u8 player[0x2AF0], units[2][0x100], movers[2][0xA00], sprints[2][0x1000], entries[2][0x40];
static int within(u64 at, u64 n, const void* p, size_t size) { return at >= (u64)(uintptr_t)p && at + n <= (u64)(uintptr_t)p + size; }
int d1_mem_valid(u64 at, u64 n) {
    return within(at, n, image, sizeof image) || within(at, n, pages, sizeof pages) || within(at, n, player, sizeof player) ||
           within(at, n, units, sizeof units) || within(at, n, movers, sizeof movers) || within(at, n, sprints, sizeof sprints) ||
           within(at, n, entries, sizeof entries);
}
static char said[1024];
static int lines;
void d1_log(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(said, sizeof said, fmt, ap);
    va_end(ap);
    lines++;
}
static u64 at(const void* p) { return (u64)(uintptr_t)p; }
static void put4(void* p, u32 v) { memcpy(p, &v, 4); }
static void put8(void* p, u64 v) { memcpy(p, &v, 8); }
static u32 get4(const void* p) { u32 v; memcpy(&v, p, 4); return v; }

// ---- the stand-in ----
#define OTHER 0xE722EE5Du
enum { ENTITY = 0x1234, UNIT = 0x100, MOVER = 0x200 };
static int alive, body, looked, gives, takes, unknown;  // body: which of the two Guardians is the player's

int d1_local_unit(u64* p, u64* unit) {
    looked++;
    *p = at(player);
    *unit = at(units[body]);
    return alive;
}
int d1_object(u32 handle, u64* o) {
    if (handle != MOVER + (u32)body) return 0;
    *o = at(movers[body]);
    return 1;
}

static u8* row(void) { return player + 0x2328 + get4(sprints[body] + 0x244) * 0x8C; }
static u8* server(void) { return player + 0xC68 + get4(sprints[body] + 0x244) * 0x44; }
static int times(u32 option) {
    for (u32 i = 0; i < get4(row() + 8); i++)
        if (get4(row() + 12 + 8 * i) == option) return (int)get4(row() + 16 + 8 * i);
    return 0;
}
static float drain(void) { float f; memcpy(&f, sprints[body] + 0xE08, 4); return f; }
static void values(void) {  // 0x615F40
    float f = times(0x50382BDE) ? 0.0f : 0.2f;
    memcpy(sprints[body] + 0x194, &f, 4);
    memcpy(sprints[body] + 0xE08, &f, 4);
}
static int into_row(u32 option) {  // 0x6207B0
    u32 n = get4(row() + 8);
    if (option == 0x811C9DC5 || unknown) return 0;
    for (u32 i = 0; i < n; i++)
        if (get4(row() + 12 + 8 * i) == option) { put4(row() + 16 + 8 * i, get4(row() + 16 + 8 * i) + 1); return 1; }
    if (n == 16) return 0;
    put4(row() + 12 + 8 * n, option);
    put4(row() + 16 + 8 * n, 1);
    put4(row() + 8, n + 1);
    return 1;
}
static u8 PS4_SYSV_ABI g_give(void* ability, const u32* option) {
    assert(ability == sprints[body] && *option == 0x50382BDE);
    gives++;
    if (!into_row(*option)) return 0;
    values();
    return 1;
}
static u8 PS4_SYSV_ABI g_take(void* ability, const u32* option) {
    assert(ability == sprints[body] && *option == 0x50382BDE);
    takes++;
    u32 n = get4(row() + 8);
    for (u32 i = 0; i < n; i++) {
        u8* e = row() + 12 + 8 * i;
        if (get4(e) != *option) continue;
        if (get4(e + 4) > 1) put4(e + 4, get4(e + 4) - 1);
        else {
            memmove(e, row() + 12 + 8 * (n - 1), 8);
            put4(row() + 8, n - 1);
        }
        values();
        return 1;
    }
    return 0;
}
// the servers say what the player wears: the game fills the row that counts anew (0x90FC90)
static void wear(int artifact, int for_every) {
    for (int i = 0; i < 16; i++) put4(server() + 4 + 4 * i, 0x811C9DC5);
    for (int i = 0; i < 32; i++) put4(player + 0xDBC + 4 * i, 0x811C9DC5);
    put4(server() + 4, OTHER);
    if (artifact) put4(server() + 8, 0x50382BDE);
    if (for_every) put4(player + 0xDBC + 4 * 31, 0x50382BDE);
    memset(row(), 0, 0x8C);
    for (int i = 0; i < 16; i++) into_row(get4(server() + 4 + 4 * i));
    for (int i = 0; i < 32; i++) into_row(get4(player + 0xDBC + 4 * i));
    values();
}
static void guardian(int which, u32 slot) {
    static const u32 content[2] = {0x80A6A003, 0x00FFE001};  // a high page (a package's) and a low one
    body = which;
    put4(units[which] + 0x2C, ENTITY + (u32)which);
    put4(units[which] + 0x68, MOVER + (u32)which);
    u32 h = content[which], page = h >> 13 & (h >> 31 ? 0x3FFF : 0x3FF);
    u8 *p = pages + page * 0x40, *e = entries[which] + 16;
    put8(p + 0x10, at(e) - (u64)(h & 0x1FFF) * 24);
    put4(p + 0x30, 24);
    put4(p + 0x34, 0xFFFFFFFF);
    put8(e + 8, at(e) - (at(sprints[which]) - 0x40));  // the entry says how far away it lies
    put4(movers[which] + 0x840, h);
    put8(movers[which] + 0x848, 0x40);
    memset(sprints[which], 0, sizeof *sprints);
    put4(sprints[which] + 0x2C, ENTITY + (u32)which);
    put4(sprints[which] + 0x244, slot);
    alive = 1;
}
static void frame(void) { clock_now += 16; d1_sprint_frame(); }
static void soon(void) { for (int i = 0; i < 8; i++) frame(); }  // it looks ten times a second
static void begin(void) {
    d1_sprint_cooldown(1);
    clock_now += 20000;
    soon();
    soon();
    memset(player, 0, sizeof player);
    put8(image + 0x1A238A0, at(image + 0x100));
    put8(image + 0x100, at(pages));
    unknown = 0;
    guardian(0, 4);
    wear(0, 0);
    gives = takes = lines = looked = 0;
    said[0] = 0;
}

static void nobody_asks(void) {
    guardian(0, 4);
    for (int i = 0; i < 100; i++) frame();
    assert(!looked && !lines);
}

static void off_leaves_it_alone(void) {
    begin();
    for (int i = 0; i < 100; i++) frame();
    assert(!looked && !gives && !takes && !lines && drain() > 0);
}

static void given_and_taken_back(void) {
    begin();
    u8 before[sizeof player];
    memcpy(before, player, sizeof player);
    d1_sprint_cooldown(0);
    soon();
    assert(gives == 1 && !takes && drain() == 0 && times(0x50382BDE) == 1 && times(OTHER) == 1);
    assert(lines == 1 && strstr(said, "no cooldown"));
    looked = 0;
    for (int i = 0; i < 625; i++) frame();  // ten seconds
    assert(gives == 1 && !takes && lines == 1 && looked >= 85 && looked <= 101);
    d1_sprint_cooldown(1);
    soon();
    assert(takes == 1 && gives == 1 && drain() > 0 && lines == 2);
    u8* r = row();
    memset(r + 12 + 8 * get4(r + 8), 0, 8);  // what lay behind the last option doesn't count
    assert(!memcmp(before, player, sizeof player));
    looked = 0;
    for (int i = 0; i < 100; i++) frame();
    assert(!looked && takes == 1);
}

static void the_artifact_itself(void) {
    for (int every = 0; every < 2; every++) {
        begin();
        wear(!every, every);
        d1_sprint_cooldown(0);
        soon();
        d1_sprint_cooldown(1);
        soon();
        assert(!gives && !takes && !drain() && times(0x50382BDE) == 1);  // nothing to do, and nothing to take away
        // the servers have said it, the game hasn't filled its own row yet: it is about to come
        begin();
        put4(every ? player + 0xDBC : server() + 8, 0x50382BDE);
        d1_sprint_cooldown(0);
        soon();
        assert(!gives && !takes);
        // put on while the mod is on: the mod off again leaves it
        begin();
        d1_sprint_cooldown(0);
        soon();
        assert(gives == 1);
        wear(!every, every);
        soon();
        d1_sprint_cooldown(1);
        soon();
        assert(gives == 1 && !takes && !drain() && times(0x50382BDE) == 1);
        // the same while ours is still there: ours goes, the artifact's comes
        begin();
        d1_sprint_cooldown(0);
        soon();
        put4(every ? player + 0xDBC : server() + 8, 0x50382BDE);
        soon();
        assert(gives == 1 && !takes);
        // and taken off while the mod is on
        wear(0, 0);
        assert(drain() > 0);
        soon();
        assert(gives == 2 && !drain());
    }
}

static void other_gear_and_another_class(void) {
    begin();
    d1_sprint_cooldown(0);
    soon();
    for (int i = 0; i < 3; i++) {
        wear(0, 0);
        assert(drain() > 0);
        soon();
        assert(gives == 2 + i && !takes && !drain() && times(0x50382BDE) == 1);
    }
    guardian(1, 2);  // another sprint, in another place
    wear(0, 0);
    soon();
    assert(gives == 5 && !drain());
    d1_sprint_cooldown(1);
    soon();
    assert(takes == 1 && drain() > 0);
}

static void death(void) {
    begin();
    d1_sprint_cooldown(0);
    soon();
    alive = 0;
    soon();
    guardian(1, 4);  // the next one starts with what the record says
    values();
    soon();
    assert(gives == 1 && !takes && !drain());
    // one that starts without it, though the record has it
    alive = 0;
    guardian(0, 4);
    float f = 0.2f;
    memcpy(sprints[0] + 0xE08, &f, 4);
    soon();
    assert(gives == 2 && takes == 1 && !drain() && times(0x50382BDE) == 1);
    // switched off while dead: taken back as soon as there is a Guardian
    alive = 0;
    d1_sprint_cooldown(1);
    soon();
    assert(takes == 1);
    guardian(1, 4);
    values();
    soon();
    assert(takes == 2 && drain() > 0 && !times(0x50382BDE));
}

static void nothing_it_is_not_sure_of(void) {
    static const struct { const char* what; u8* where; u32 value; } broken[] = {
        {"another's ability", sprints[0] + 0x2C, ENTITY + 1}, {"no such slot", sprints[0] + 0x244, 5},
        {"no slot", sprints[0] + 0x244, 0xFFFFFFFF},          {"no sprint", movers[0] + 0x840, 0xFFFFFFFF},
        {"sprint 0", movers[0] + 0x840, 0},                   {"an old handle", units[0] + 0x68, 0xFFFFFFFF},
        {"far away", movers[0] + 0x84C, 0x7FFF},              {"no such page", movers[0] + 0x840, 0x81000000},
        {"no record", player + 0x2328 + 4 * 0x8C + 8, 17},    {"a record below 0", player + 0x2328 + 4 * 0x8C + 8, 0x80000000},
    };
    for (size_t i = 0; i < sizeof broken / sizeof *broken; i++) {
        begin();
        put4(broken[i].where, broken[i].value);
        d1_sprint_cooldown(0);
        soon();
        if (gives || takes || lines) { fprintf(stderr, "%s: it went ahead\n", broken[i].what); abort(); }
    }
}

static void not_taken(void) {
    begin();
    unknown = 1;
    d1_sprint_cooldown(0);
    soon();
    assert(gives == 1 && drain() > 0 && lines == 1 && strstr(said, "didn't take"));
    for (int i = 0; i < 1250; i++) frame();  // twenty seconds
    assert(gives == 3 && lines == 1);        // tried now and then, said once
    unknown = 0;
    for (int i = 0; i < 625; i++) frame();
    assert(gives == 4 && !drain() && lines == 2);
}

static void other_build(void) {
    begin();
    g_bound = 0;
    d1_sprint_cooldown(0);
    soon();
    assert(g_bound == -1 && lines == 1 && strstr(said, "unexpected code") && !gives && drain() > 0);
    soon();
    assert(lines == 1);  // said once
}

static void eboot_sites(const char* path) {
    FILE* f = fopen(path, "rb");
    assert(f);
    assert(!fseek(f, 0x4000, SEEK_SET) && fread(image, 1, CODE, f) == CODE);
    fclose(f);
    assert(!other_code());
    for (size_t i = 0; i < sizeof k_code / sizeof *k_code; i++)
        for (int b = 0; b < SUM_BYTES; b++) {
            image[k_code[i].va + b] ^= 1;
            assert(other_code() == k_code[i].va);
            image[k_code[i].va + b] ^= 1;
        }
    g_bound = 0;
    take_code();
    assert(g_bound == 1 && at((void*)(uintptr_t)g_game.give) == g_image + 0x5B10D0 && at((void*)(uintptr_t)g_game.take) == g_image + 0x5B1360);
}

int main(void) {
    g_image = at(image);
    g_game = (Game){g_give, g_take};
    g_bound = 1;
    nobody_asks();
    off_leaves_it_alone();
    given_and_taken_back();
    the_artifact_itself();
    other_gear_and_another_class();
    death();
    nothing_it_is_not_sure_of();
    not_taken();
    other_build();
    const char* eboot = getenv("D1_EBOOT");
    if (eboot && *eboot) eboot_sites(eboot);
    else puts("sprint_test: D1_EBOOT not set, addresses not checked against the executable");
    puts("sprint_test: PASS");
    return 0;
}
