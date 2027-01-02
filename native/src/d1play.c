// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: what the mods may do to the player's own Guardian, view, buttons and sound. Build 56578.
// A mod only leaves a wish here; each is carried out at its one place in the game's own work, on the game's thread.
// The runtime (../../mods/runtime/d1mod.c) takes every lasting wish back when its mod stops.
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>
#include <time.h>

#include "d1mod.h"
#include "d1play.h"
#include "settings.h"

enum { SLOT = 0x14, MOVE_FB = 0x2C0, MOVE_LR = 0x2C4, SLOTS_SIZE = 0x2E0, AHEAD = 0x494, UP = 0x4A0 };

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static float g_push[3];       // asked for, not given yet
static atomic_int g_pushed;
static _Atomic float g_gravity = 100, g_zoom = 1, g_tilt, g_volume = 100;
static atomic_int g_hud_off;
static atomic_uint g_hold, g_block, g_held;
static struct { float hz, left, volume, phase; int port; } g_tone;  // left: seconds; port 0: the next one that plays takes it

static int body(float v[8]) {
    u64 unit, tr, rb;
    if (d1_local_body(&unit, &tr, &rb) || !d1_mem_valid(rb + 0x1C0, 12) || !d1_mem_valid(rb + 0x230, 12) || !d1_mem_valid(unit + 0x230, 8)) return 0;
    float facing[2];
    memcpy(v, (void*)(rb + 0x1C0), 12);
    memcpy(v + 3, (void*)(rb + 0x230), 12);
    memcpy(facing, (void*)(unit + 0x230), 8);
    v[6] = atan2f(facing[1], facing[0]) * 57.29578f;
    for (int i = 0; i < 7; i++)
        if (!isfinite(v[i])) return 0;
    return 1;
}

int d1_play(int ask, float v[8]) {
    switch (ask) {
    case D1MOD_BODY: return body(v);
    case D1MOD_HELD: v[0] = (float)atomic_load(&g_held); return 1;
    case D1MOD_CLOCK: {
        time_t t = time(NULL);
        struct tm now;
#ifdef _WIN32
        if (localtime_s(&now, &t)) return 0;
#else
        if (!localtime_r(&t, &now)) return 0;
#endif
        v[0] = (float)now.tm_hour, v[1] = (float)now.tm_min, v[2] = (float)now.tm_sec;
        return 1;
    }
    case D1MOD_PUSH:
        pthread_mutex_lock(&g_lock);
        for (int i = 0; i < 3; i++) g_push[i] += v[i];
        atomic_store(&g_pushed, 1);
        pthread_mutex_unlock(&g_lock);
        return 1;
    case D1MOD_PLACE: d1_tele_place(v); return 1;
    case D1MOD_AMMO: d1_ammo_fill(); return 1;
    case D1MOD_TONE:
        pthread_mutex_lock(&g_lock);
        g_tone.hz = v[0], g_tone.left = v[1] / 1000, g_tone.volume = v[2] / 100, g_tone.phase = 0, g_tone.port = 0;
        pthread_mutex_unlock(&g_lock);
        return 1;
    case D1MOD_GRAVITY: atomic_store(&g_gravity, v[0]); return 1;
    case D1MOD_ZOOM: atomic_store(&g_zoom, v[0]); return 1;
    case D1MOD_TILT: atomic_store(&g_tilt, v[0]); return 1;
    case D1MOD_HUD: atomic_store(&g_hud_off, v[0] == 0); return 1;
    case D1MOD_HOLD: atomic_store(&g_hold, (unsigned)v[0]); return 1;
    case D1MOD_BLOCK: atomic_store(&g_block, (unsigned)v[0]); return 1;
    case D1MOD_VOLUME: atomic_store(&g_volume, v[0]); return 1;
    }
    return 0;
}

// Gravity: what the game took off the speed upwards since the last tick, a share of it back. That holds at every rate the game ticks at, and a
// jump, a landing or a hit, which change it the other way or all at once, stay as they are.
void d1_play_tick(void) {
    static float after;  // the speed upwards this left behind
    static int known;
    float gravity = atomic_load(&g_gravity) / 100, add[3] = {0}, v[3];
    int pushed = atomic_exchange(&g_pushed, 0);
    if (gravity == 1 && !pushed) { known = 0; return; }
    if (pushed) {
        pthread_mutex_lock(&g_lock);
        for (int i = 0; i < 3; i++) add[i] = g_push[i], g_push[i] = 0;
        pthread_mutex_unlock(&g_lock);
    }
    u64 unit, tr, rb;
    if (d1_local_body(&unit, &tr, &rb) || !d1_mem_valid(rb + 0x230, 12)) { known = 0; return; }
    memcpy(v, (void*)(rb + 0x230), 12);
    float fell = after - v[2];
    if (known && fell > 0 && fell < 4) add[2] += fell * (1 - gravity);
    for (int i = 0; i < 3; i++) v[i] = fminf(fmaxf(v[i] + add[i], -60), 60);
    memcpy((void*)(rb + 0x230), v, 12);
    after = v[2];
    known = 1;
}

// A slot: how long it is held (ms, +0), for how many ticks (+2), the same a tick ago (+3), flags (+4), how far (+8).
void d1_play_input(u64 slots) {
    static u8 ticks[D1_ACT_COUNT];
    static unsigned was;
    unsigned hold = atomic_load(&g_hold), block = atomic_load(&g_block), held = 0;
    if (!d1_mem_valid(slots, SLOTS_SIZE)) return;
    float fb, lr;
    memcpy(&fb, (void*)(slots + MOVE_FB), 4);
    memcpy(&lr, (void*)(slots + MOVE_LR), 4);
    for (int i = 0; i < D1_ACT_COUNT; i++)
        if (((u8*)(slots + (u64)i * SLOT))[2]) held |= 1u << i;
    held |= (fb > 0.3f) << D1MOD_FORWARD | (fb < -0.3f) << D1MOD_BACK | (lr > 0.3f) << D1MOD_LEFT | (lr < -0.3f) << D1MOD_RIGHT;
    atomic_store(&g_held, held);
    for (int i = 0; i < D1_ACT_COUNT; i++) {
        unsigned bit = 1u << i;
        if (!((hold | block | was) & bit)) { ticks[i] = 0; continue; }
        u8* slot = (u8*)(slots + (u64)i * SLOT);
        int down = !(block & bit) && ((hold | held) & bit);
        u8 before = ticks[i];
        ticks[i] = down ? (u8)(before < 255 ? before + 1 : 255) : 0;
        u16 ms = (u16)(ticks[i] * 33);
        float far = down;
        memcpy(slot, &ms, 2);
        slot[2] = ticks[i], slot[3] = before;
        if (!down) slot[4] &= (u8)~1u;
        memcpy(slot + 8, &far, 4);
    }
    was = hold | block;
    if (hold & 1u << D1MOD_FORWARD && fb > -0.3f) fb = 1;
    if (hold & 1u << D1MOD_BACK && fb < 0.3f) fb = -1;
    if (hold & 1u << D1MOD_LEFT && lr > -0.3f) lr = 1;
    if (hold & 1u << D1MOD_RIGHT && lr < 0.3f) lr = -1;
    if ((fb > 0 && block & 1u << D1MOD_FORWARD) || (fb < 0 && block & 1u << D1MOD_BACK)) fb = 0;
    if ((lr > 0 && block & 1u << D1MOD_LEFT) || (lr < 0 && block & 1u << D1MOD_RIGHT)) lr = 0;
    memcpy((void*)(slots + MOVE_FB), &fb, 4);
    memcpy((void*)(slots + MOVE_LR), &lr, 4);
}

float d1_play_zoom(void) { return atomic_load_explicit(&g_zoom, memory_order_relaxed); }
int d1_play_hud_off(void) { return atomic_load_explicit(&g_hud_off, memory_order_relaxed); }

// From the level, not from the way up the camera has: what was written there last frame must not add up.
void d1_play_tilt(u64 camera) {
    float tilt = atomic_load_explicit(&g_tilt, memory_order_relaxed) * 0.017453292f, a[3];
    if (tilt == 0 || !d1_mem_valid(camera + AHEAD, 24)) return;
    memcpy(a, (void*)(camera + AHEAD), 12);
    float flat = hypotf(a[0], a[1]);
    if (!(flat > 0.001f)) return;
    float right[3] = {a[1] / flat, -a[0] / flat, 0}, up[3] = {-a[2] * a[0] / flat, -a[2] * a[1] / flat, flat};
    for (int i = 0; i < 3; i++) up[i] = up[i] * cosf(tilt) + right[i] * sinf(tilt);
    memcpy((void*)(camera + UP), up, 12);
}

void d1_play_sound(float* samples, u32 frames, int channels, u32 rate, int port) {
    float volume = atomic_load_explicit(&g_volume, memory_order_relaxed) / 100;
    if (volume != 1)
        for (u32 i = 0; i < frames * (u32)channels; i++) samples[i] *= volume;
    pthread_mutex_lock(&g_lock);
    if (g_tone.left > 0 && channels >= 2 && (!g_tone.port || g_tone.port == port)) {
        g_tone.port = port;
        for (u32 i = 0; i < frames && g_tone.left > 0; i++) {
            float fade = fminf(1, g_tone.left / 0.05f);  // no click at its end
            float s = sinf(g_tone.phase) * g_tone.volume * fade * 0.3f * (float)g_set.volume / 100;
            samples[i * (u32)channels] += s, samples[i * (u32)channels + 1] += s;
            g_tone.phase = fmodf(g_tone.phase + 6.2831853f * g_tone.hz / (float)rate, 6.2831853f);
            g_tone.left -= 1 / (float)rate;
        }
    }
    pthread_mutex_unlock(&g_lock);
}
