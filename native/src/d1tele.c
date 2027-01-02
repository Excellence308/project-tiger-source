// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: the local Guardian, its position and "teleport forward" (testing; F1 by default or F10 > Tester, on This PC).
//
// The structures come from Project Tiger's findings for build 56578 (d1_teleport.cpp): the local
// player is one of the table at [[eboot+0x273EA80]+8] (local_player); its unit handle is at +0x644, resolved through the object table
// at eboot+0x26897F0 (entries +8, stride 32 at +0x10, link mask at +0x28; the object's own handle
// at +0x24). The unit's facing is the unit vectors at +0x230 and +0x3A0; its transform handle at
// +0x2C indexes the transform table ([eboot+0x2692228], stride [eboot+0x2692230]: positions at
// +0xC0 and +0xE0) and the physics body handles ([eboot+0x2647B88], 4 bytes each). The physics
// entry (an object, owner +0x2C, flag +0x220 = 0) holds its rigid bodies at [+0x180], index +0x1F0,
// count +0x188, 0x40 bytes each, the body at +0x20: position +0x1C0, velocity +0x230. Moving the
// Guardian takes the body position and both transform positions together (either alone is undone
// within milliseconds), with the velocity cleared.
//
// Requests from UI (Vulkan present thread) or SDL input thread are queued atomically and applied
// on Game:Main at a simulation tick boundary via d1_tele_tick(), never mutating Havok memory
// concurrently from host threads.
#define _GNU_SOURCE
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "d1.h"
#include "d1play.h"
#include "d1rules.h"
#ifdef D1_LAB
#include "d1lab.h"
#endif

#define EB D1_EBOOT

static atomic_int g_tele_pending;
static atomic_uint g_tele_metres_bits;
static float g_tele_place[3];  // under g_tele_status_m
static atomic_int g_tele_hooked;
static pthread_mutex_t g_tele_status_m = PTHREAD_MUTEX_INITIALIZER;
static char g_tele_last_status[160];

static int rd(u64 a, void* out, u32 n) {
    if (!d1_mem_valid(a, n)) return 0;
    memcpy(out, (void*)a, n);
    return 1;
}
#define RD(a, v) rd((a), &(v), sizeof(v))

static int object(u32 handle, u64* out) {
    u64 t = EB + 0x26897F0, entries, link;
    u32 stride, check;
    s32 mask;
    if (!RD(t + 8, entries) || !RD(t + 0x10, stride) || stride != 32 || !RD(t + 0x28, mask)) return 0;
    u64 e = entries + (u64)(handle & 0x1FFF) * stride;
    if (!RD(e + 8, link)) return 0;
    u64 o = e - ((u64)(s64)mask & link);
    if (!o || !RD(o + 0x24, check) || check != handle) return 0;
    *out = o;
    return 1;
}

// The player at this machine in [[eboot+0x273EA80]+8] (16 entries, 0x2AF0 apart): +0x34 is 0 for it and -1 for the
// others. A lone player's can be -1 too (local servers): then the only Guardian in the table is ours, and among several the one the
// game's own [eboot+0x273EB28]+0x1C0 names.
static int local_player(u64* out) {
    u64 pool, data, only = 0, own, named = 0;
    u32 count = 0, mine = 0;
    if (!RD(EB + 0x273EA80, pool) || !pool || !RD(pool + 8, data) || !data) return 0;
    if (!RD(EB + 0x273EB28, own) || !own || !RD(own + 0x1C0, mine) || mine == 0xFFFFFFFF) mine = 0;
    for (u64 i = 0; i < 16; i++) {
        u64 player = data + i * 0x2AF0;
        s32 controller;
        u32 unit;
        if (!RD(player + 0x34, controller) || !RD(player + 0x644, unit)) return 0;
        if (!controller && unit) { *out = player; return 1; }
        if (unit && unit != 0xFFFFFFFF) { only = player; count++; }
        if (mine && unit == mine) named = player;
    }
    *out = count == 1 ? only : named;
    return *out != 0;
}

int d1_object(u32 handle, u64* at) { return handle && handle != 0xFFFFFFFF && object(handle, at); }

int d1_local_unit(u64* player, u64* unit) {
    u32 handle;
    return local_player(player) && RD(*player + 0x644, handle) && d1_object(handle, unit);
}

int d1_local_entity(u32* entity) {
    u64 player, unit;
    return d1_local_unit(&player, &unit) && RD(unit + 0x2C, *entity);
}

typedef struct { float x, y, z; } V3;
static int unit_vec(V3 v) {
    if (!isfinite(v.x) || !isfinite(v.y) || !isfinite(v.z)) return 0;
    float l = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
    return fabsf(l - 1) < 0.02f && hypotf(v.x, v.y) > 0.01f;
}

// the unit, its transform record and its rigid body; 0 and a reason if any link is missing
const char* d1_local_body(u64* unit_out, u64* tr_out, u64* rb_out) {
    u64 player, unit, tbase, handles, pe, ents, rb;
    u32 uh, th, tstride, peh, owner;
    u8 flag;
    s32 idx, count;
    if (!local_player(&player)) return "no player (loading?)";
    if (!RD(player + 0x644, uh) || !uh || uh == 0xFFFFFFFF) return "no unit (loading?)";
    if (!object(uh, &unit)) return "the unit's handle is stale";
    if (!RD(unit + 0x2C, th)) return "no transform handle";
    if (!RD(EB + 0x2692228, tbase) || !RD(EB + 0x2692230, tstride) || !tbase || !tstride || tstride > 0x1000) return "no transform table";
    if (!RD(EB + 0x2647B88, handles) || !handles || !RD(handles + (u64)(th & 0x1FFF) * 4, peh) || peh == 0xFFFFFFFF) return "no physics body";
    if (!object(peh, &pe) || !RD(pe + 0x2C, owner) || owner != th || !RD(pe + 0x220, flag) || flag) return "the physics entry doesn't match";
    if (!RD(pe + 0x180, ents) || !RD(pe + 0x1F0, idx) || !RD(pe + 0x188, count) || !ents || idx < 0 || idx >= count ||
        !RD(ents + 0x20 + (u64)idx * 0x40, rb) || !rb)
        return "no rigid body";
    *unit_out = unit;
    *tr_out = tbase + (u64)(th & 0x1FFF) * tstride;
    *rb_out = rb;
    return NULL;
}

int d1_player_pos(float pos[3]) {
    u64 unit, tr, rb;
    V3 p;
    if (d1_local_body(&unit, &tr, &rb) || !RD(rb + 0x1C0, p)) return 0;
    pos[0] = p.x; pos[1] = p.y; pos[2] = p.z;
    return 1;
}

static int add3(u64 a, V3 d) {
    V3 v;
    if (!RD(a, v) || !d1_mem_valid(a, 12)) return 0;
    v.x += d.x; v.y += d.y; v.z += d.z;
    memcpy((void*)a, &v, 12);
    return 1;
}

static void publish_status(const char* s) {
    pthread_mutex_lock(&g_tele_status_m);
    snprintf(g_tele_last_status, sizeof g_tele_last_status, "%s", s);
    pthread_mutex_unlock(&g_tele_status_m);
}

int d1_tele_status(char* out, int n) {
    if (!out || n <= 0) return 0;
    pthread_mutex_lock(&g_tele_status_m);
    int have = g_tele_last_status[0] != 0;
    if (have) snprintf(out, (size_t)n, "%s", g_tele_last_status);
    pthread_mutex_unlock(&g_tele_status_m);
    return have;
}

int d1_teleport_on(void) { return d1_teleport_allowed(getenv("D1_TELEPORT")); }

// To a place of this world the Guardian has stood at before (F10 > Tester's saved place).
static void tele_place_now(char* status, int n) {
    u64 unit, tr, rb;
    V3 from, to, zero = {0, 0, 0};
    pthread_mutex_lock(&g_tele_status_m);
    memcpy(&to, g_tele_place, sizeof to);
    pthread_mutex_unlock(&g_tele_status_m);
    const char* why = d1_local_body(&unit, &tr, &rb);
    if (!why && !RD(rb + 0x1C0, from)) why = "position unreadable";
    if (!why && (!d1_mem_valid(tr + 0xC0, 12) || !d1_mem_valid(tr + 0xE0, 12) || !d1_mem_valid(rb + 0x230, 12))) why = "not writable";
    if (why) {
        snprintf(status, (size_t)n, "Not moved: %s", why);
        return;
    }
    V3 d = {to.x - from.x, to.y - from.y, to.z - from.z + 0.3f};
    add3(rb + 0x1C0, d);
    add3(tr + 0xC0, d);
    add3(tr + 0xE0, d);
    memcpy((void*)(rb + 0x230), &zero, 12);
    snprintf(status, (size_t)n, "Moved to (%.1f, %.1f, %.1f)", to.x, to.y, to.z);
    d1_log("[teleport] to (%.2f, %.2f, %.2f) from (%.2f, %.2f, %.2f)", to.x, to.y, to.z, from.x, from.y, from.z);
}

void d1_teleport_to(const float pos[3]) {
    if (d1_teleport_on()) d1_tele_place(pos);
}

void d1_tele_place(const float pos[3]) {
    if (!isfinite(pos[0]) || !isfinite(pos[1]) || !isfinite(pos[2])) return;
    pthread_mutex_lock(&g_tele_status_m);
    memcpy(g_tele_place, pos, sizeof g_tele_place);
    pthread_mutex_unlock(&g_tele_status_m);
    atomic_store_explicit(&g_tele_pending, 2, memory_order_release);
}

// Applies the teleport on Game:Main at a simulation tick boundary.
static void tele_apply_now(float metres, char* status, int n) {
    u64 unit, tr, rb;
    const char* why = d1_local_body(&unit, &tr, &rb);
    V3 f1, f2, from;
    if (!why && (!RD(unit + 0x230, f1) || !RD(unit + 0x3A0, f2) || !unit_vec(f1) || !unit_vec(f2))) why = "facing unreadable";
    float yaw = 0;
    if (!why) {
        yaw = atan2f(f1.y, f1.x);
        float d = fabsf(yaw - atan2f(f2.y, f2.x));
        if (d > 3.14159265f) d = 6.2831853f - d;
        if (d > 0.1f) why = "facing inconsistent";
    }
    if (!why && !RD(rb + 0x1C0, from)) why = "position unreadable";
    if (!why && (!d1_mem_valid(tr + 0xC0, 12) || !d1_mem_valid(tr + 0xE0, 12) || !d1_mem_valid(rb + 0x230, 12))) why = "not writable";
    if (why) {
        snprintf(status, (size_t)n, "Not moved: %s", why);
        d1_log("[teleport] refused: %s", why);
        return;
    }
    V3 d = {metres * cosf(yaw), metres * sinf(yaw), 0.3f}, zero = {0, 0, 0};
    add3(rb + 0x1C0, d);
    add3(tr + 0xC0, d);
    add3(tr + 0xE0, d);
    memcpy((void*)(rb + 0x230), &zero, 12);
    snprintf(status, (size_t)n, "Moved %.0f m to (%.1f, %.1f, %.1f)", metres, from.x + d.x, from.y + d.y, from.z + d.z);
    d1_log("[teleport] %.0f m from (%.2f, %.2f, %.2f)", metres, from.x, from.y, from.z);
}

// Queues a teleport request atomically from any thread (UI or SDL input); executed on Game:Main
// by d1_tele_tick() at the next simulation tick hook boundary.
void d1_teleport(float metres, char* status, int n) {
    char msg[160];
    if (!d1_teleport_on()) {
        snprintf(msg, sizeof msg, "Not moved: teleport is disabled");
        publish_status(msg);
        if (status && n > 0) snprintf(status, (size_t)n, "%s", msg);
        return;
    }
    if (!isfinite(metres)) {
        snprintf(msg, sizeof msg, "Not moved: invalid distance");
        publish_status(msg);
        if (status && n > 0) snprintf(status, (size_t)n, "%s", msg);
        return;
    }
    u32 bits = 0;
    memcpy(&bits, &metres, 4);
    atomic_store_explicit(&g_tele_metres_bits, bits, memory_order_relaxed);
    atomic_store_explicit(&g_tele_pending, 1, memory_order_release);
    snprintf(msg, sizeof msg, "Teleport queued (%.0f m)...", metres);
    publish_status(msg);
    if (status && n > 0) snprintf(status, (size_t)n, "%s", msg);
}

// Called on Game:Main at a tick/hook boundary; applies any queued teleport safely.
int d1_tele_tick(void) {
#ifdef D1_LAB
    d1_lab_tick();
#endif
    d1_play_tick();
    if (!atomic_load_explicit(&g_tele_pending, memory_order_acquire)) return 0;
    int what = atomic_exchange_explicit(&g_tele_pending, 0, memory_order_acq_rel);
    if (!what) return 0;
    u32 bits = atomic_load_explicit(&g_tele_metres_bits, memory_order_relaxed);
    float metres = 0.0f;
    memcpy(&metres, &bits, 4);
    char msg[160];
    if (what == 2) tele_place_now(msg, sizeof msg);
    else tele_apply_now(metres, msg, sizeof msg);
    publish_status(msg);
    return 1;
}

void d1_tele_note_tick_hook(void) {
    atomic_store_explicit(&g_tele_hooked, 1, memory_order_release);
}

static void on_tele_clock_update(u64* r, float* x) {
    (void)r;
    (void)x;
    d1_tele_tick();
}

// Ensures Game:Main drains queued teleports and what the mods ask for (d1play.c) even when interpolation and clock continuity are off.
void d1_tele_install(void) {
    if (atomic_load_explicit(&g_tele_hooked, memory_order_acquire)) return;
    static const u8 s_sec0[10] = {0x48, 0x8D, 0x05, 0xC9, 0xB1, 0x12, 0x02, 0x48, 0x8B, 0x00};
    static const u8 s_upd[6] = {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57};
    if (!d1_module_by_addr(EB + 0x5916B0) || memcmp((void*)(EB + 0x5916B0), s_sec0, sizeof s_sec0) ||
        !d1_detour(0x591710, s_upd, sizeof s_upd, on_tele_clock_update)) {
        d1_log("[teleport] on-thread tick hook not installed: unexpected code at eboot+0x591710");
        return;
    }
    atomic_store_explicit(&g_tele_hooked, 1, memory_order_release);
    d1_log("[teleport] on-thread tick hook installed at eboot+0x591710");
}
