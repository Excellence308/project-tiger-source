// SPDX-License-Identifier: GPL-2.0-or-later
// Successful Vulkan present intervals. Keep just the longest 1% of a full window.
#pragma once
#include <stdint.h>
#include <math.h>
#include <stdlib.h>

// Build 56578 guest boundaries, in order. X extracts a packet, Y renders it.
// Each interval includes scheduling gaps up to the next observed boundary.
enum {
    GUEST_X5_END, GUEST_X6, GUEST_X7, GUEST_Y0, GUEST_Y1, GUEST_Y2, GUEST_Y3,
    GUEST_Y4, GUEST_Y5, GUEST_Y6, GUEST_FLIP, GUEST_RECORD, GUEST_DEQUEUE,
    GUEST_READY, GUEST_GNM, GUEST_COUNT
};

// Host boundaries for the preceding world flip. The IRQ can precede the
// label write. Neither IRQ delivery nor the flush return means label ready.
typedef struct {
    uint64_t gnm_ns, first_ns, eop_ns, flushed_ns, dispatch_ns, irq_ns;
} GateProducer;
typedef struct {
    uint64_t sleep_ns;
    unsigned sleeps, prechecks, wakes, tracked;
    GateProducer producer;
} GateTiming;

// CLOCK_MONOTONIC at SDL event handling and the corresponding late MAIN_VIEW getter.
typedef struct {
    uint64_t motion_ns, view_ns;
    uint64_t guest_ns[GUEST_GNM];  // final endpoint is FlipTiming.gnm_ns
    uint64_t prior_y6_ns;          // most recent world Y6 tail at X6 entry
    uint32_t newer_views;          // snapshot at getter, converted to a delta at GNM
    unsigned has_prior_gate;
    uint64_t prior_gate_ns;        // prior Y6's own flip gate overlapping X5 tail -> X6
    GateTiming gate;
    uint32_t extract_tick;          // guest clock at view build, zero if reset or unavailable
} InputTiming;

// Times on the same clock, attached to the matching submit-and-flip record.
typedef struct {
    InputTiming input;
    uint64_t gnm_ns, queued_ns;
} FlipTiming;

// Carried by value in the flip queue. Recording can run ahead of presentation.
typedef struct {
    uint64_t command_ns, translate_us, upload_ns, upload_bytes;
    uint64_t invalidations, promotions, draws;
    uint64_t pipeline_wait_ns, spill_bytes, deferred;
    uint64_t thread_cpu_ns;
    FlipTiming flip;
    uint64_t worker_ns, video_ns;
    uint64_t runqueue_ns;
    unsigned runqueue_valid;
    unsigned video_backlog;  // another flip was pending when this one left the queue
    uint64_t first_command_ns, recording_runqueue_ns; // first_command_ns != 0 validates both
} FrameWork;

typedef struct {
    FrameWork work;
    uint64_t fence, acquire, lock, submit, present;
    uint64_t draw_lock_ns, begin_ns;
    uint64_t pace_ns;
} PresentSample;

#define FRAME_WINDOW_LIMIT 10000
typedef struct {
    uint64_t pipeline_wait_ns, translate_us, upload_ns;
    uint64_t thread_cpu_ns, draws, upload_bytes;
    uint64_t runqueue_ns;
    unsigned waited, runqueue_valid;
    unsigned split_valid;
    uint64_t pre_command_runqueue_ns, recording_runqueue_ns;
} FrameCosts;

static inline int frame_has_sched_split(const FrameWork* f) {
    return f->runqueue_valid && f->flip.gnm_ns && f->first_command_ns >= f->flip.gnm_ns &&
           f->video_ns >= f->first_command_ns && f->runqueue_ns >= f->recording_runqueue_ns;
}

// Welford population deviation. Keep all intervals, including load stalls,
// without squaring a potentially very long interval in integer nanoseconds.
typedef struct {
    double mean, m2;
    unsigned n;
    double first[2], last[2], diff2[2];  // contiguous series only
} FrameJitter;

static inline void frame_jitter_add(FrameJitter* j, uint64_t ns) {
    double d = ns - j->mean;
    j->mean += d / ++j->n;
    j->m2 += d * (ns - j->mean);
}

static inline double frame_jitter_ms(const FrameJitter* j) {
    return j->n ? sqrt(j->m2 / j->n) / 1e6 : 0;
}

// Track successive differences at lags 1 and 2 without storing a frame history.
static inline void frame_series_add(FrameJitter* j, uint64_t value) {
    for (unsigned i = 0; i < 2; ++i) {
        if (j->n > i) {
            double d = value - j->last[i];
            j->diff2[i] += d * d;
        }
    }
    if (j->n < 2) j->first[j->n] = value;
    j->last[1] = j->last[0];
    j->last[0] = value;
    frame_jitter_add(j, value);
}

// Sample autocorrelation, normalized by full-window variance. Expanding
// (x[i]-x[i-k])^2 leaves the first and last k squared deviations missing.
// Sustained alternation approaches -1/+1. Flat series report zero.
typedef struct { double one, two; } FrameLag;
static inline FrameLag frame_lag(const FrameJitter* j) {
    if (j->n < 3 || j->m2 <= 0) return (FrameLag){0};
    double a = j->first[0] - j->mean, b = j->last[0] - j->mean;
    double c = j->first[1] - j->mean, d = j->last[1] - j->mean;
    double ends = a * a + b * b;
    return (FrameLag){1 - (j->diff2[0] + ends) / (2 * j->m2),
                      1 - (j->diff2[1] + ends + c * c + d * d) / (2 * j->m2)};
}

typedef struct {
    uint64_t cpu_ns, draws, upload_bytes, pace_ns, return_ns;
    unsigned n, over20;
} FrameTickWork;

typedef struct {
    FrameTickWork work[2]; // same tick, advanced one tick
    uint32_t last_tick, last_delta;
    unsigned adjacent, switches;
} FrameTicks;

// Compare consecutive presented extracts, never infer a tick from parity.
// Break the chain on untagged frames, resets, skips and window boundaries.
static inline void frame_ticks_add(FrameTicks* t, const PresentSample* s, uint64_t ns) {
    uint32_t tick = s->work.flip.input.extract_tick;
    uint32_t delta = tick && t->last_tick ? tick - t->last_tick : UINT32_MAX;
    if (delta <= 1) {
        FrameTickWork* w = &t->work[delta];
        w->n++;
        w->cpu_ns += s->work.thread_cpu_ns;
        w->draws += s->work.draws;
        w->upload_bytes += s->work.upload_bytes;
        w->pace_ns += s->pace_ns;
        w->return_ns += ns;
        w->over20 += ns > 20000000;
        if (t->last_delta <= 1) {
            t->adjacent++;
            t->switches += delta != t->last_delta;
        }
    }
    t->last_tick = tick;
    t->last_delta = delta;
}

// Timestamps for a single submitted frame, or intervals between two frames
// at each boundary. A missing tag breaks the chain, including across windows.
typedef struct {
    uint64_t gnm, video, begin, ready;
} FrameTimes;

static inline FrameTimes frame_intervals(FrameTimes* last, const PresentSample* s, uint64_t presented) {
    FrameTimes prev = *last, now = {s->work.flip.gnm_ns, s->work.video_ns, s->begin_ns};
    if (!now.gnm || now.video < now.gnm || now.begin < now.video || presented < now.begin ||
        s->fence > presented - now.begin || s->acquire > presented - now.begin - s->fence)
        now = (FrameTimes){0};
    else
        now.ready = now.begin + s->fence + s->acquire;  // before any present pacing
    *last = now;
    if (!prev.gnm || now.gnm <= prev.gnm || now.video <= prev.video || now.begin <= prev.begin ||
        now.ready <= prev.ready)
        return (FrameTimes){0};
    return (FrameTimes){now.gnm - prev.gnm, now.video - prev.video, now.begin - prev.begin,
                        now.ready - prev.ready};
}

// Each boundary ranks the same pairs independently. Only the return ranking
// over all frames also carries the per-flip work breakdown.
typedef uint64_t FrameTail[FRAME_WINDOW_LIMIT / 100];
static inline unsigned frame_keep_slow(FrameTail tail, unsigned n, uint64_t ns, FrameCosts* costs) {
    const unsigned cap = FRAME_WINDOW_LIMIT / 100;
    if (n >= cap && ns <= tail[cap - 1]) return cap;
    unsigned i = n < cap ? n : cap - 1;
    while (i && tail[i - 1] < ns) {
        tail[i] = tail[i - 1];
        if (costs) costs[i] = costs[i - 1];
        i--;
    }
    tail[i] = ns;
    return i;
}

typedef struct {
    uint64_t elapsed;
    FrameTail slow, gnm_tail, video_tail, ready_tail, return_tail;
    FrameCosts costs[FRAME_WINDOW_LIMIT / 100];
    uint64_t thread_cpu_ns, draws, upload_bytes;
    unsigned n, over16, over18, over20, over25, over33;
    FrameJitter arrival, returned;
    FrameJitter gnm, video;
    FrameJitter cpu, draw_count, upload, pace;
    FrameTicks ticks;
    FrameTimes worst_intervals;
    uint64_t runqueue_ns;
    unsigned runqueue_valid;
    uint64_t late_cpu_ns, late_upload_bytes, late_invalidations, late_pipeline_ns;
    PresentSample worst;
} FrameWindow;

static inline void frame_path_add(FrameWindow* w, FrameTimes gap, uint64_t ns) {
    if (!gap.gnm) return;
    unsigned n = w->gnm.n;
    frame_keep_slow(w->gnm_tail, n, gap.gnm, NULL);
    frame_keep_slow(w->video_tail, n, gap.video, NULL);
    frame_keep_slow(w->ready_tail, n, gap.ready, NULL);
    frame_keep_slow(w->return_tail, n, ns, NULL);
    frame_jitter_add(&w->gnm, gap.gnm);
    frame_jitter_add(&w->video, gap.video);
}

static inline int frame_window_add(FrameWindow* w, uint64_t ns, const PresentSample* sample) {
    const FrameWork* f = &sample->work;
    w->thread_cpu_ns += f->thread_cpu_ns;
    if (f->runqueue_valid) {
        w->runqueue_ns += f->runqueue_ns;
        w->runqueue_valid++;
    }
    w->draws += f->draws;
    w->upload_bytes += f->upload_bytes;
    if (!w->n || ns > w->slow[0]) w->worst = *sample;
    unsigned i = frame_keep_slow(w->slow, w->n, ns, w->costs);
    if (i < FRAME_WINDOW_LIMIT / 100) {
        w->costs[i] = (FrameCosts){f->pipeline_wait_ns, f->translate_us, f->upload_ns,
                                    f->thread_cpu_ns, f->draws, f->upload_bytes,
                                    f->runqueue_valid ? f->runqueue_ns : 0,
                                    f->pipeline_wait_ns != 0, f->runqueue_valid};
        if (frame_has_sched_split(f)) {
            w->costs[i].split_valid = 1;
            w->costs[i].pre_command_runqueue_ns = f->runqueue_ns - f->recording_runqueue_ns;
            w->costs[i].recording_runqueue_ns = f->recording_runqueue_ns;
        }
    }
    w->n++;
    w->elapsed += ns;
    w->over16 += ns > 1000000000ull / 60;
    w->over18 += ns > 18000000;
    if (ns > 20000000) {
        w->over20++;
        w->late_cpu_ns += f->thread_cpu_ns;
        w->late_upload_bytes += f->upload_bytes;
        w->late_invalidations += f->invalidations;
        w->late_pipeline_ns += f->pipeline_wait_ns;
    }
    w->over25 += ns > 25000000;
    w->over33 += ns > 1000000000ull / 30;
    frame_ticks_add(&w->ticks, sample, ns);
    frame_series_add(&w->returned, ns);
    frame_series_add(&w->pace, sample->pace_ns);
    // Zero means the thread clock was unavailable. Only report CPU pattern
    // statistics with full coverage, so missing reads cannot look like dips.
    if (f->thread_cpu_ns) frame_series_add(&w->cpu, f->thread_cpu_ns);
    frame_series_add(&w->draw_count, f->draws);
    frame_series_add(&w->upload, f->upload_bytes);
    return w->elapsed >= 10000000000ull || w->n == FRAME_WINDOW_LIMIT;
}

static inline FrameCosts frame_costs(const FrameWindow* w, unsigned k) {
    FrameCosts total = {0};
    for (unsigned i = 0; i < k; i++) {
        total.pipeline_wait_ns += w->costs[i].pipeline_wait_ns;
        total.translate_us += w->costs[i].translate_us;
        total.upload_ns += w->costs[i].upload_ns;
        total.thread_cpu_ns += w->costs[i].thread_cpu_ns;
        total.runqueue_ns += w->costs[i].runqueue_ns;
        total.runqueue_valid += w->costs[i].runqueue_valid;
        total.split_valid += w->costs[i].split_valid;
        total.pre_command_runqueue_ns += w->costs[i].pre_command_runqueue_ns;
        total.recording_runqueue_ns += w->costs[i].recording_runqueue_ns;
        total.draws += w->costs[i].draws;
        total.upload_bytes += w->costs[i].upload_bytes;
        total.waited += w->costs[i].waited;
    }
    return total;
}

// The HUD samples at most 240 frames. Its 1% low uses the longest one
// or two intervals, including ties. Preserve the existing summation order.
#define HUD_FRAME_COUNT 240
_Static_assert(HUD_FRAME_COUNT < 300, "HUD needs more than two slow samples");
typedef struct {
    float mean, min, max, slow;
} HudTimes;

static inline HudTimes frame_hud_times(const float* ms, unsigned n) {
    if (!n) return (HudTimes){0};
    float sum = 0, min = ms[0], max = 0, second = 0;
    for (unsigned i = 0; i < n; ++i) {
        float v = ms[i];
        sum += v;
        if (v < min) min = v;
        if (v >= max) { second = max; max = v; }
        else if (v > second) second = v;
    }
    return (HudTimes){sum / n, min, max, n < 200 ? max : (max + second) * 0.5f};
}

// Match the HUD convention, reciprocal of the mean of the longest k intervals.
static inline double frame_tail_low(const FrameTail tail, unsigned k) {
    uint64_t total = 0;
    for (unsigned i = 0; i < k; i++) total += tail[i];
    return total ? 1e9 * k / total : 0;
}

static inline double frame_low(const FrameWindow* w, unsigned k) {
    return frame_tail_low(w->slow, k);
}

// Contiguous software intervals. Keep the mean and a single actual slowest
// view-to-return path, so the breakdown adds up without sorting more arrays.
enum {
    LAT_VIEW_TO_GNM, LAT_GNM_SUBMIT, LAT_WORK_QUEUE, LAT_FLIP_WORK, LAT_VIDEO_QUEUE,
    LAT_FENCE, LAT_ACQUIRE, LAT_DRAW_LOCK, LAT_QUEUE_LOCK, LAT_COPY, LAT_PRESENT, LAT_PACE, LAT_COUNT
};
typedef struct {
    uint64_t sum[LAT_COUNT], worst[LAT_COUNT], worst_ns;
    unsigned n;
} InputStages;

typedef struct {
    uint64_t sum[GUEST_COUNT], worst[GUEST_COUNT], worst_ns;
    uint64_t prior_ns, worst_prior_ns;
    uint64_t prior_gate_ns, gate_sleep_ns, gate_ns, to_eop_ns, after_eop_ns;
    unsigned prior_gates, gates, gate_sleeps, prechecks, wakes, eops;
    unsigned n, overlap[3], worst_views;
    unsigned early_eops, flushed, irqs;
    uint64_t lead_ns, backlog_ns, recording_ns, flush_ns, before_gate_ns;
    uint64_t to_irq_ns, dispatch_ns, after_irq_ns;
} GuestStages;

// Keep guest coverage independent of the original end-to-end breakdown.
// Report one real slowest view-to-GNM path, including any scheduler stalls.
static inline void guest_stages_add(GuestStages* p, const FlipTiming* f) {
    const InputTiming* t = &f->input;
    uint64_t prev = t->view_ns, ns[GUEST_COUNT];
    for (unsigned i = 0; i < GUEST_COUNT; i++) {
        uint64_t next = i == GUEST_GNM ? f->gnm_ns : t->guest_ns[i];
        if (next < prev) return;
        ns[i] = next - prev;
        prev = next;
    }
    uint64_t total = prev - t->view_ns;
    // This is a subset of X5 tail -> X6, not another interval to add or
    // necessarily time asleep. X5 still has a tail call and jobs can overlap.
    uint64_t end = t->guest_ns[GUEST_X5_END];
    uint64_t prior = t->prior_y6_ns > end && t->prior_y6_ns <= t->guest_ns[GUEST_X6]
                         ? t->prior_y6_ns - end : 0;
    p->prior_ns += prior;
    if (t->has_prior_gate && t->prior_gate_ns <= prior) {
        p->prior_gates++;
        p->prior_gate_ns += t->prior_gate_ns;
    }
    const GateTiming* gate = &t->gate;
    if (gate->tracked && gate->sleep_ns <= ns[GUEST_READY]) {
        p->gates++;
        p->gate_ns += ns[GUEST_READY];
        p->gate_sleep_ns += gate->sleep_ns;
        p->gate_sleeps += gate->sleeps;
        p->prechecks += gate->prechecks;
        p->wakes += gate->wakes;
    }
    const GateProducer* src = &gate->producer;
    uint64_t begin = t->guest_ns[GUEST_DEQUEUE], ready = t->guest_ns[GUEST_READY];
    if (src->gnm_ns && src->gnm_ns <= begin && src->eop_ns >= src->gnm_ns && src->eop_ns <= ready) {
        if (src->eop_ns < begin) {
            p->early_eops++;
            p->lead_ns += begin - src->eop_ns;
        } else {
            p->eops++;
            p->to_eop_ns += src->eop_ns - begin;
            p->after_eop_ns += ready - src->eop_ns;
        }
        // Split only complete paths. A later IRQ, a missing worker or
        // queue interleaving can lose coverage without changing the mean gate.
        if (src->first_ns >= src->gnm_ns && src->first_ns <= src->eop_ns &&
            src->flushed_ns >= src->eop_ns && src->flushed_ns <= begin) {
            p->flushed++;
            p->backlog_ns += src->first_ns - src->gnm_ns;
            p->recording_ns += src->eop_ns - src->first_ns;
            p->flush_ns += src->flushed_ns - src->eop_ns;
            p->before_gate_ns += begin - src->flushed_ns;
            if (src->dispatch_ns >= begin && src->irq_ns >= src->dispatch_ns && src->irq_ns <= ready) {
                p->irqs++;
                p->to_irq_ns += src->dispatch_ns - begin;
                p->dispatch_ns += src->irq_ns - src->dispatch_ns;
                p->after_irq_ns += ready - src->irq_ns;
            }
        }
    }
    int worst = !p->n || total > p->worst_ns;
    if (worst) {
        p->worst_ns = total;
        p->worst_views = t->newer_views;
        p->worst_prior_ns = prior;
    }
    for (unsigned i = 0; i < GUEST_COUNT; i++) {
        p->sum[i] += ns[i];
        if (worst) p->worst[i] = ns[i];
    }
    p->overlap[t->newer_views < 2 ? t->newer_views : 2]++;
    p->n++;
}

// Present thread only. One newest contributing motion per served view, counted
// once even when a later extract sees the same pending or in-flight counts.
// The first successful present precedes the first interval in a pacing window.
typedef struct {
    uint64_t last_motion_ns;
    unsigned n;
    uint64_t to_view[FRAME_WINDOW_LIMIT + 1];
    uint64_t from_view[FRAME_WINDOW_LIMIT + 1];
    uint64_t total[FRAME_WINDOW_LIMIT + 1];
    InputStages stages;
    GuestStages guest;
} InputWindow;

static inline void input_window_add(InputWindow* w, const PresentSample* s, uint64_t presented) {
    const FrameWork* f = &s->work;
    const InputTiming* t = &f->flip.input;
    if (t->motion_ns <= w->last_motion_ns || t->view_ns < t->motion_ns || presented < t->view_ns ||
        w->n >= FRAME_WINDOW_LIMIT + 1) return;
    w->last_motion_ns = t->motion_ns;
    unsigned i = w->n++;
    w->to_view[i] = t->view_ns - t->motion_ns;
    w->from_view[i] = presented - t->view_ns;
    w->total[i] = presented - t->motion_ns;

    // Incomplete telemetry must never become a zero or wrapped queue delay.
    if (f->flip.gnm_ns < t->view_ns || f->flip.queued_ns < f->flip.gnm_ns ||
        f->worker_ns < f->flip.queued_ns || f->video_ns < f->worker_ns ||
        s->begin_ns < f->video_ns || presented < s->begin_ns || s->draw_lock_ns > s->lock ||
        s->fence + s->acquire + s->lock + s->submit + s->present + s->pace_ns != presented - s->begin_ns) return;
    uint64_t ns[LAT_COUNT] = {
        f->flip.gnm_ns - t->view_ns, f->flip.queued_ns - f->flip.gnm_ns,
        f->worker_ns - f->flip.queued_ns, f->video_ns - f->worker_ns, s->begin_ns - f->video_ns,
        s->fence, s->acquire, s->draw_lock_ns, s->lock - s->draw_lock_ns, s->submit, s->present, s->pace_ns
    };
    InputStages* p = &w->stages;
    int worst = !p->n || w->from_view[i] > p->worst_ns;
    p->n++;
    for (unsigned j = 0; j < LAT_COUNT; j++) {
        p->sum[j] += ns[j];
        if (worst) p->worst[j] = ns[j];
    }
    if (worst) p->worst_ns = w->from_view[i];
    guest_stages_add(&w->guest, &f->flip);
}

static inline int input_compare_ns(const void* x, const void* y) {
    uint64_t a = *(const uint64_t*)x, b = *(const uint64_t*)y;
    return (a > b) - (a < b);
}

typedef struct { double median_ms, p95_ms; } InputPercentiles;

// Only sort at the ten-second report, outside the draw and Vulkan locks.
static inline InputPercentiles input_percentiles(uint64_t* ns, unsigned n) {
    if (!n) return (InputPercentiles){0};
    qsort(ns, n, sizeof *ns, input_compare_ns);
    return (InputPercentiles){(ns[(n - 1) / 2] * 0.5 + ns[n / 2] * 0.5) / 1e6,
                              ns[(95 * n - 1) / 100] / 1e6};
}
