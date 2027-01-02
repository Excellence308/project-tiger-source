// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: the small rules that need no game to be tested (tools/rules_test.c).
#pragma once

#include <math.h>
#include <string.h>

// The test teleport is for This PC only: the launchers leave D1_TELEPORT unset anywhere else.
static inline int d1_teleport_allowed(const char* env) { return env && !strcmp(env, "1"); }

// The system language for sceSystemServiceParamGetInt: the launchers' D1_LAUNCHER_LANGUAGE, one of the ids
// Destiny 1 shipped (Japanese 0 ... Portuguese (Brazil) 17). Unset or anything else: 1, US English.
static inline int d1_language(const char* env) {
    static const char* const ids[] = {"0", "1", "2", "3", "4", "5", "17"};
    for (unsigned i = 0; env && i < sizeof ids / sizeof *ids; i++)
        if (!strcmp(env, ids[i])) return i < 6 ? (int)i : 17;
    return 1;
}

// Which servers these are, for mods that don't run on all of them: "our" or "this-pc". D1_MODS_SERVER goes first, then what the
// launchers say (D1_LAUNCHER_SERVERS). Our servers unless something says otherwise, so a mod that isn't for them never runs there by mistake.
static inline const char* d1_mods_server(const char* own, const char* launcher) {
    const char* say = own && *own ? own : launcher;
    return say && !strcmp(say, "this-pc") ? "this-pc" : "our";
}

// Frame-rate rules that hold with and without interpolation.
// Cloth: the game's fixed 1/30 s step, shortened to the tick when the simulation runs faster (fork #98).
static inline float d1_cloth_step(float stock, float tick) { return tick > 0.001f && tick < stock ? tick : stock; }
// The loading spinner's frame counter, at 30 a second of wall time.
static inline float d1_spinner_phase(double seconds) { return (float)(seconds * 30.0); }
// The menu cursor's per-30Hz-frame smoothing k, for a frame of dt seconds (the game caps dt at 0.034).
static inline float d1_cursor_alpha(float k, float dt) {
    float d = dt < 0.034f ? dt : 0.034f;
    return k > 0.0f && k < 1.0f && dt > 0.0f ? 1.0f - powf(1.0f - k, d * 30.0f) : k;
}

// FPS guard rule 2 (d1rate.c): while the PC draws fewer frames than the limit, the engine takes one tick a frame (its
// fixed-clock mode) and the tick length follows the frames drawn. The pacing keeps the limit, which is how the rate comes back.
// Under 30 d1rate.c hands over to rule 1's 30 (pacing too, two ticks a frame: real time down to 15).
#define D1_FOLLOW_BUCKETS 4
#define D1_FOLLOW_REPAY 0.15  // the most the game runs faster or slower than the picture to make up for lost or gained time
typedef struct { unsigned limit, n, next, count, level; double owed, fps, secs, frames[D1_FOLLOW_BUCKETS], span[D1_FOLLOW_BUCKETS]; } D1Follow;
// One drawn frame of dt seconds -> the level the PC draws at (now: clock), the limit or under it.
static inline unsigned d1_follow_level(D1Follow* f, unsigned limit, unsigned clock, double dt) {
    if (!(dt > 0) || dt > 0.25) return clock;  // one very long frame says nothing about the rate
    f->secs += dt;
    if (++f->count, f->secs < 0.25) return clock;
    unsigned last = f->next, prev = (last + D1_FOLLOW_BUCKETS - 1) % D1_FOLLOW_BUCKETS;
    f->frames[last] = f->count;
    f->span[last] = f->secs;
    f->next = (last + 1) % D1_FOLLOW_BUCKETS;
    f->count = 0;
    f->secs = 0;
    double latest = f->frames[last] / f->span[last], fps = latest;
    if (f->n < D1_FOLLOW_BUCKETS) f->n++;
    if (clock < limit && latest > clock * 1.15) {
        // clearly faster: follow at once, the game runs fast until then
        for (int i = 0; i < D1_FOLLOW_BUCKETS; i++) f->frames[i] = f->frames[last], f->span[i] = f->span[last];
        f->n = D1_FOLLOW_BUCKETS;
    } else if (clock < limit && f->n > 1 && fmax(latest, f->frames[prev] / f->span[prev]) < 0.95 * clock) {
        fps = (f->frames[last] + f->frames[prev]) / (f->span[last] + f->span[prev]);  // slower twice running: no hitch
    } else {
        if (f->n < D1_FOLLOW_BUCKETS) return clock;
        double sorted[D1_FOLLOW_BUCKETS];
        for (int i = 0; i < D1_FOLLOW_BUCKETS; i++) {
            double r = f->frames[i] / f->span[i];
            int j = i;
            for (; j && sorted[j - 1] > r; j--) sorted[j] = sorted[j - 1];
            sorted[j] = r;
        }
        // buckets well under the median hold a hitch, not a level the PC draws at
        double sum = 0, time = 0;
        for (int i = 0; i < D1_FOLLOW_BUCKETS; i++)
            if (f->frames[i] / f->span[i] >= 0.85 * sorted[D1_FOLLOW_BUCKETS / 2]) sum += f->frames[i], time += f->span[i];
        fps = sum / time;
    }
    f->fps = fps;  // the frames drawn; 0 until the window is full
    // the limit itself draws 0.999 of its number: leave it only under 0.97 (two buckets running), come back from 0.98
    double bar = 0.97 * limit;
    if (fps >= bar && (clock >= limit || fps >= 0.98 * limit)) return limit;
    if (clock >= limit && (latest >= bar || f->frames[prev] / f->span[prev] >= bar)) return clock;
    unsigned low = limit < 30 ? limit : 30, want = (unsigned)(fps + 0.5);
    want = want < low ? low : want > limit ? limit : want;
    return clock >= limit || want == low || fabs(fps - clock) >= 0.75 ? want : clock;
}

// The same -> the ticks a second the clock should run at (now: clock). Zero *f while it stands still. The level is known late,
// so while the frame rate moves one tick a frame loses or gains time: what is owed is made up over about a second.
static inline unsigned d1_follow_frame(D1Follow* f, unsigned limit, unsigned clock, double dt) {
    if (f->limit != limit) *f = (D1Follow){.limit = limit, .level = clock};
    f->level = d1_follow_level(f, limit, f->level, dt);
    unsigned want = clock;
    if (!f->count) {  // four times a second
        double owed = fmax(-D1_FOLLOW_REPAY, fmin(D1_FOLLOW_REPAY, f->owed));
        unsigned low = limit < 30 ? limit : 30, top = f->level < limit ? limit - 1 : limit;
        want = (unsigned)fmax(low, fmin(top, f->level / (1 + owed) + 0.5));
    }
    if (want >= limit) f->owed = 0;  // the accumulator keeps the time there
    else if (dt > 0 && dt <= 0.25) f->owed += dt - 1.0 / want;
    return want;
}

// scePadSetVibration's motor strength (0..255) on SDL's scale (0..65535).
static inline unsigned short d1_rumble_scale(unsigned char v) { return (unsigned short)(v * 0x101); }

// The call-stack capture's link reads (d1guard.c): mov rax,[rax] or mov rax,[rax+8]. 1 for either.
static inline int d1_is_link_read(const unsigned char* c) {
    return c[0] == 0x48 && c[1] == 0x8B && (c[2] == 0x00 || (c[2] == 0x40 && c[3] == 0x08));
}

// The ammunition an Ammo Synthesis item fills, by content index: 0 primary, 1 special, 2 heavy; -1 for any other item.
static inline int d1_ammo_kind(unsigned short content) { return content == 716 ? 0 : content == 718 ? 1 : content == 714 ? 2 : -1; }

// A setting both the launcher's environment and F10 set (settings.c). now / noted: the launcher's value at this start and
// at the last one, "-" for none ("" noted: no note yet, a fresh or an earlier build's settings.ini). cur: settings.ini's
// value or the default; was: the one in force before the launcher set it; of_now / of_noted: what now / noted stand for.
// A new launcher value wins; an unchanged one leaves what settings.ini has (F10's). One the launcher took away goes back
// to was, unless F10 had changed it. Without a note a saved value is kept.
static inline float d1_env_value(const char* now, const char* noted, int saved, float cur, float was, float of_now, float of_noted) {
    int set = strcmp(now, "-") != 0;
    if (!noted[0]) return set && !saved ? of_now : cur;
    if (!strncmp(now, noted, 31)) return cur;
    if (set) return of_now;
    return fabsf(cur - of_noted) < 0.01f ? was : cur;
}
