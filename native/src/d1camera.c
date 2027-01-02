// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: a camera of its own, away from the Guardian, pictures all the way round, and the Guardian seen
// from behind, for the mods (d1mods.c, ../../mods/free-camera, ../../mods/third-person). Build 56578.
//
// At 0x8F0300 (d1mouse.c, on_fov) the game has worked out where its camera is and which way it looks, and is about to use it:
// the way ahead and the way up lie in the camera (r13), the place on its stack, from where 0x8F0E7B puts it into the camera less
// the way ahead times BACK. They are written over there, so nothing else in the game knows: the Guardian stays where it is, and
// what the servers hear of it doesn't change.
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>

#include "d1abilities.h"
#include "d1camera.h"
#include "d1play.h"

enum { PLACE = 0x768, STACK_PLACE = 0xB30, STACK_BACK = 0x50, AHEAD = 0x494, UP = 0x4A0, CAMERA_SIZE = 0x7A0 };
#define DEGREE 0.017453292f
#define TURN (0.1f * DEGREE)  // for a pixel
#define SETTLE 45             // frames before a picture: the game loads what comes into view, and the light adapts

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static float g_place[3], g_yaw, g_pitch;
static float g_fly[3];        // asked for, not flown yet
static int g_taken;           // the place is the game's camera's, as it was when this began
static atomic_int g_free;
static atomic_int g_face;     // 0: no panorama; 1 to 6: that picture
static atomic_int g_behind;   // the game's own view, seen from behind and above
static float g_behind_way, g_behind_up;
static int g_wait, g_asked;
static atomic_int g_moved, g_missed;  // third person's frames, seen from behind and left alone

static void reset(void) {
    g_taken = 0;
    memset(g_fly, 0, sizeof g_fly);
}

void d1_camera_free(int on) {
    pthread_mutex_lock(&g_lock);
    if (!!on != atomic_load(&g_free)) {
        if (on && !atomic_load(&g_face)) reset();
        atomic_store(&g_free, !!on);
        d1_log("[camera] %s", on ? "free" : "the game's own");
    }
    pthread_mutex_unlock(&g_lock);
}

int d1_camera_is_free(void) { return atomic_load_explicit(&g_free, memory_order_relaxed); }

void d1_camera_fly(float ahead, float right, float up) {
    pthread_mutex_lock(&g_lock);
    g_fly[0] += ahead, g_fly[1] += right, g_fly[2] += up;
    pthread_mutex_unlock(&g_lock);
}

void d1_camera_turn(float dx, float dy) {
    pthread_mutex_lock(&g_lock);
    g_yaw = remainderf(g_yaw - dx * TURN, 360 * DEGREE);
    g_pitch = fminf(fmaxf(g_pitch - dy * TURN, -89 * DEGREE), 89 * DEGREE);
    pthread_mutex_unlock(&g_lock);
}

void d1_camera_behind(int on, float distance, float up) {
    pthread_mutex_lock(&g_lock);
    int was = atomic_load(&g_behind);
    g_behind_way = distance, g_behind_up = up;
    atomic_store(&g_behind, !!on);
    pthread_mutex_unlock(&g_lock);
    if (on) d1_log("[camera] third person, %.0f m behind and %.0f m above", distance, up);
    else if (was) d1_log("[camera] the game's own, after %d frames from behind and %d left alone", atomic_exchange(&g_moved, 0), atomic_exchange(&g_missed, 0));
}

int d1_camera_panorama(void) {
    pthread_mutex_lock(&g_lock);
    int start = !atomic_load(&g_face) && !d1_shot_busy();
    if (start) {
        if (!atomic_load(&g_free)) reset();
        g_wait = SETTLE, g_asked = 0;
        atomic_store(&g_face, 1);
        d1_log("[camera] pictures all the way round");
    }
    pthread_mutex_unlock(&g_lock);
    return start;
}

static void look(float yaw, float pitch, float ahead[3], float up[3]) {
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
    ahead[0] = cp * cy, ahead[1] = cp * sy, ahead[2] = sp;
    up[0] = -sp * cy, up[1] = -sp * sy, up[2] = cp;
}

static int near_place(const u8* a, const u8* b) {
    float p[3], q[3];
    memcpy(p, a, sizeof p);
    memcpy(q, b, sizeof q);
    for (int i = 0; i < 3; i++)
        if (!(fabsf(p[i] - q[i]) < 10)) return 0;  // metres; not a number: no
    return 1;
}

void d1_camera_apply(u64 camera, u8* stack, float* fov) {
    int face = atomic_load_explicit(&g_face, memory_order_relaxed);
    int behind = atomic_load_explicit(&g_behind, memory_order_relaxed);
    if ((!face && !d1_camera_is_free() && !behind) || !d1_mem_valid(camera, CAMERA_SIZE)) return;
    float ahead[3], up[3];
    u8* c = (u8*)(uintptr_t)camera;
    int third = behind && !face && !d1_camera_is_free();
    // the game may have raised it off the ground, and moved it a little to the side (0x8F37D0, by the camera's own offset at
    // 0x774): while the Guardian moves, and in the Tower, where its own camera stands behind the Guardian
    if (!near_place(stack + STACK_PLACE, c + PLACE)) {
        if (third) g_missed++;
        return;
    }
    pthread_mutex_lock(&g_lock);
    if (third) {
        g_moved++;
        // third person: the game's own place and way of this frame, seen from behind and above. The way ahead
        // and up stay the game's, so the Guardian still moves, aims and shoots, and the HUD stays.
        float place[3];
        memcpy(ahead, c + AHEAD, sizeof ahead);
        memcpy(up, c + UP, sizeof up);
        memcpy(place, stack + STACK_PLACE, sizeof place);
        for (int i = 0; i < 3; i++) place[i] += -ahead[i] * g_behind_way + up[i] * g_behind_up;
        memcpy(stack + STACK_PLACE, place, sizeof place);
        memset(stack + STACK_BACK, 0, 4);  // the game takes ahead times BACK off: nothing left to take off
        pthread_mutex_unlock(&g_lock);
        return;
    }
    if (!g_taken) {
        memcpy(g_place, stack + STACK_PLACE, sizeof g_place);
        memcpy(ahead, c + AHEAD, sizeof ahead);
        g_yaw = atan2f(ahead[1], ahead[0]);
        g_pitch = asinf(fminf(fmaxf(ahead[2], -1), 1));
        g_taken = 1;
    }
    if (face) {
        // ahead, right, behind, left, up, down; level, however the camera is tilted. Upright pictures join at the edges.
        static const float k_yaw[6] = {0, -90, 180, 90, 0, 0}, k_pitch[6] = {0, 0, 0, 0, 90, -90};
        look(g_yaw + k_yaw[face - 1] * DEGREE, k_pitch[face - 1] * DEGREE, ahead, up);
        *fov = 2 * atanf(16.0f / 9.0f) / DEGREE;  // across at 16:9, which the game takes every field of view for; a square from the middle has 90 degrees
        if (g_wait) g_wait--;
        else if (!g_asked) {
            d1_shot_square();
            g_asked = 1;
        } else if (!d1_shot_busy()) {
            g_wait = SETTLE, g_asked = 0;
            atomic_store(&g_face, face == 6 ? 0 : face + 1);
            if (face == 6) d1_log("[camera] six pictures: ahead, right, behind, left, up, down");
        }
    } else {
        look(g_yaw, g_pitch, ahead, up);
        float right[3] = {ahead[1] * up[2] - ahead[2] * up[1], ahead[2] * up[0] - ahead[0] * up[2], ahead[0] * up[1] - ahead[1] * up[0]};
        for (int i = 0; i < 3; i++) g_place[i] += ahead[i] * g_fly[0] + right[i] * g_fly[1] + (i == 2 ? g_fly[2] : 0);
        memset(g_fly, 0, sizeof g_fly);
    }
    memcpy(stack + STACK_PLACE, g_place, sizeof g_place);
    memset(stack + STACK_BACK, 0, 4);
    memcpy(c + AHEAD, ahead, sizeof ahead);
    memcpy(c + UP, up, sizeof up);
    pthread_mutex_unlock(&g_lock);
}

int d1_camera_away(void) {
    return d1_camera_is_free() || atomic_load_explicit(&g_face, memory_order_relaxed) ||
           atomic_load_explicit(&g_behind, memory_order_relaxed);
}

// the HUD is away only when the camera has left the Guardian altogether; third person keeps it
static int hud_away(void) {
    return d1_camera_is_free() || atomic_load_explicit(&g_face, memory_order_relaxed);
}

void d1_camera_frame(u64 cui_manager) {
    static int away;
    int now = hud_away() || d1_play_hud_off();
    if (now || away) d1_hud_show(cui_manager, !now);  // every frame: the game makes its HUD anew
    away = now;
}
