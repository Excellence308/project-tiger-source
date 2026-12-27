// SPDX-License-Identifier: GPL-2.0-or-later
// The 56578 outer timer polls in microseconds. Only replace part of the final
// PAUSE loop. The guest still owns the deadline and the decision to advance.
#pragma once
#include <stdint.h>

typedef struct {
    uint64_t start, tsc;
    unsigned backoff;
} DisplayPacer;

// A scheduler wakeup needs some headroom for the final spin, and short waits
// that would barely repay the overhead are skipped. Windows' high-resolution
// waitable timer (the frame cap's sleep) can take 1 ms for a 0.5 ms request.
enum {
#ifdef _WIN32
    PACER_SPIN_US = 1500,
#else
    PACER_SPIN_US = 500,
#endif
    PACER_MIN_SLEEP_US = 100, PACER_LOOP_US = 3000,
    PACE_MAX_AGE_NS = 4000000,     // max video->ready age before treating frame as backed up
    PACE_MAX_BUDGET_NS = 5000000,  // max hold budget (min(period / 4, 5 ms) in deadline/adaptive modes)
    PACE_MAX_RISE_NS = 2000000,    // max per-frame deadline rise from a single late spike
    PACE_MAX_MARGIN_NS = 500000,   // upper bound on adaptive jitter margin
    PACE_QUIET_MARGIN_NS = 32000,  // quiet threshold for faster slack release
    PACE_DRAIN_TAU_NS = 533333333  // ~0.53 s wall-clock slack decay constant (16f @ 30, 32f @ 60+ fps)
};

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

// Single VideoOut consumer. All timestamps here use CLOCK_MONOTONIC ns.
enum {
    PACE_OFF, PACE_RESET, PACE_UNTAGGED, PACE_BUSY, PACE_BACKOFF,
    PACE_ON_TIME, PACE_WAIT, PACE_MISS, PACE_COUNT
};
typedef struct {
    uint64_t cadence, phase, returned, resume;
    uint64_t work;  // deadline mode: estimated ns from GNM phase to pre-lock readiness
    uint64_t ready, deadline, margin;  // adaptive mode: pre-lock sample and delivery target
    uint64_t released;                 // when the previous frame was let through
    unsigned result;
} PresentPacer;

// Called pre-acquire (before vkAcquireNextImageKHR and before taking any
// renderer/queue locks) so no swapchain image is held across a pacing wait.
// Returns now or the time we resumed. Set returned to zero on failure.
uint64_t d1_present_wait(PresentPacer* p, uint64_t now, uint64_t gnm, uint64_t video);

static inline void d1_present_pacer_reset(PresentPacer* p) {
    if (p) *p = (PresentPacer){0};
}
