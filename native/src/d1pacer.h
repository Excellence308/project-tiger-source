// SPDX-License-Identifier: GPL-2.0-or-later
// The 56578 outer timer polls in microseconds. Only replace part of the final
// PAUSE loop. The guest still owns the deadline and the decision to advance.
#pragma once
#include <stdint.h>
#include "frame_stats.h"

typedef struct {
    uint64_t start, tsc;
    unsigned backoff;
} DisplayPacer;

// A scheduler wakeup needs some headroom. Leave at least half a millisecond
// to the guest and skip short sleeps that would barely repay a context switch.
enum { PACER_SPIN_US = 500, PACER_MIN_SLEEP_US = 100, PACER_LOOP_US = 3000 };

static inline unsigned pacer_budget(DisplayPacer* p, int cap, uint64_t start, float duration,
                                    uint64_t tsc, uint64_t hz) {
    uint64_t stamp = p->tsc;
    p->tsc = 0;  // one spin per clock sample, even after a signal
    if (cap <= 0 || !stamp || p->start != start || tsc < stamp || !hz ||
        !(duration >= PACER_SPIN_US + PACER_MIN_SLEEP_US && duration <= PACER_LOOP_US)) return 0;
    // Subtract everything since the game's original sample, including time
    // descheduled or checking for work. Round elapsed time up.
    uint64_t delta = tsc - stamp;
    if (delta > UINT64_MAX / 1000000) return 0;
    uint64_t elapsed = delta ? (delta * 1000000 - 1) / hz + 1 : 0;
    if (elapsed > (unsigned)duration - PACER_SPIN_US - PACER_MIN_SLEEP_US) return 0;
    if (p->backoff) {
        p->backoff--;
        return 0;
    }
    return (unsigned)duration - elapsed - PACER_SPIN_US;
}

// A normal window is composited, so it needs no direct-scanout throttle.
// On focus loss async flips can stop. Allow a refresh for the pending
// flip to latch and another for the compositor to retire it.
static inline uint64_t scanout_period_ns(double hz, int fullscreen, int focused) {
    if (!fullscreen || !(hz >= 1.0)) return 0;
    return (uint64_t)((focused ? 1e9 : 2e9) / hz + 0.5);
}

// Never catch up after a missed flip. A fresh interval starts at the
// previous successful present return, including any driver backpressure.
static inline uint64_t scanout_delay(uint64_t now, uint64_t last, uint64_t period) {
    if (!last || now < last || now - last >= period) return 0;
    return period - (now - last);
}

// Single VideoOut consumer. All timestamps here use CLOCK_MONOTONIC ns.
enum {
    PACE_OFF, PACE_RESET, PACE_UNTAGGED, PACE_BUSY, PACE_BACKOFF,
    PACE_ON_TIME, PACE_WAIT, PACE_MISS, PACE_COUNT
};
typedef struct {
    uint64_t cadence, phase, returned, resume;
    uint64_t work;  // deadline mode: estimated ns from GNM phase to pre-lock readiness
    uint64_t ready, deadline, margin;  // adaptive mode: pre-lock sample and delivery target
    uint64_t due;  // optional observation of the adaptive target BEFORE this frame's correction
    unsigned result;
} PresentPacer;

// Called after acquire and overlay preparation, before taking either renderer
// lock. Returns now or the time we resumed. Set returned to zero on failure.
uint64_t d1_present_wait(PresentPacer* p, uint64_t now, uint64_t gnm, uint64_t video);

#ifdef __linux__
// Keep GNM phase breaks separate. Their old deadline is no longer usable.
// All durations in ns.
// Each subset has its own denominator. Empty subsets have no timing data.
enum { READY_ON_TIME, READY_LATE, READY_PHASE_BREAK, READY_BUCKETS };
typedef struct {
    unsigned n, matched, split;
    uint64_t distance, peak, gnm_video, video_ready;
    uint64_t view_gate, gate, gate_sleep, gate_gnm, gnm_ready, matched_distance;
    uint64_t gnm_first, first_video;
} ReadyStats;

void d1_ready_add(ReadyStats stats[READY_BUCKETS], const PresentPacer* p, const FrameWork* work);
void d1_ready_report(const ReadyStats stats[READY_BUCKETS]);
#endif
