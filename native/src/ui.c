// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: the F10 panel and the stats overlay. Drawn on the CPU into the picture's own pixel
// format and copied into the window's image after the game's picture (vk.c), so they need no
// shaders. Text comes from a system font (fontconfig's sans-serif; Segoe UI on Windows) through stb_truetype.
//
// Tabs: Video (frame rate, frame-rate guard, FSR and its sharpness, field of view, fullscreen),
// Mouse (look sensitivity, aim multiplier, menu cursor speed, invert), Audio (volume), Controls
// (each action's keys: click and press a key, right-click to clear) and Overlay (stats). Every
// change applies at once and is saved to settings.ini.
#define _GNU_SOURCE
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "d1.h"
#include "settings.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../third_party/stb_truetype.h"
#pragma GCC diagnostic pop

// ---- shared state (input thread writes, present thread draws) ----
static pthread_mutex_t g_um = PTHREAD_MUTEX_INITIALIZER;
static int g_open;
static float g_mx = -1, g_my = -1, g_wheel;
static int g_down[3], g_pressed[3];  // left, right, middle: held, pressed since the last frame
static int g_wait_bind = -1;         // action * 2 + slot waiting for a key
static int g_fs_request, g_fullscreen;
static int g_exit_armed, g_exit_request;
static int g_tab;
static float g_scroll;
static u32 g_active;              // the widget a drag belongs to
static int g_dirty;

// Called with g_um held. Only an active slider drag defers a write.
static void save_changes(void) {
    if (g_dirty) d1_settings_save();
    g_dirty = 0;
}
static void close_panel(void) {
    g_open = 0;
    g_active = 0;
    memset(g_down, 0, sizeof g_down);
    memset(g_pressed, 0, sizeof g_pressed);
    save_changes();
}

int d1_ui_open(void) { return __atomic_load_n(&g_open, __ATOMIC_RELAXED); }
void d1_ui_toggle(void) {
    pthread_mutex_lock(&g_um);
    if (g_open) close_panel();
    else g_open = 1;
    g_wait_bind = -1;
    g_exit_armed = 0;
    pthread_mutex_unlock(&g_um);
}
void d1_ui_mouse_move(float x, float y) {
    pthread_mutex_lock(&g_um);
    g_mx = x; g_my = y;
    pthread_mutex_unlock(&g_um);
}
void d1_ui_mouse_button(int b, int down) {  // 0 left, 1 right, 2 middle
    if (b < 0 || b > 2) return;
    pthread_mutex_lock(&g_um);
    if (down && !g_down[b]) g_pressed[b] = 1;
    g_down[b] = down;
    if (!b && !down && g_active) {
        g_active = 0;
        save_changes();
    }
    pthread_mutex_unlock(&g_um);
}
void d1_ui_wheel(float dy) {
    pthread_mutex_lock(&g_um);
    g_wheel += dy;
    pthread_mutex_unlock(&g_um);
}
// a key while the panel is open: a rebind takes it; Esc closes (or cancels a rebind)
void d1_ui_key(u16 sc) {
    pthread_mutex_lock(&g_um);
    if (g_wait_bind >= 0) {
        if (sc != 41 && sc != 67 && sc != 68 && sc != 69) {  // not Esc, F10, F11, F12
            int a = g_wait_bind / 2, slot = g_wait_bind % 2;
            for (int i = 0; i < D1_NACT; i++)  // a key already on another action moves here
                for (int k = 0; k < 2; k++)
                    if (g_set.keys[i][k] == sc) g_set.keys[i][k] = 0;
            g_set.keys[a][slot] = sc;
            g_dirty = 1;
            save_changes();
        }
        g_wait_bind = -1;
    } else if (sc == 41) {
        close_panel();
    }
    pthread_mutex_unlock(&g_um);
}
int d1_ui_exit_requested(void) { return __atomic_load_n(&g_exit_request, __ATOMIC_RELAXED); }
int d1_ui_take_fullscreen_request(void) { return __atomic_exchange_n(&g_fs_request, 0, __ATOMIC_RELAXED); }
void d1_ui_note_fullscreen(int on) { g_fullscreen = on; }

// ---- frame statistics ----
static float g_ft[HUD_FRAME_COUNT];
static int g_ftn, g_fth;
static u64 g_last_present;

static void log_input_stages(const char* label, const uint64_t ns[LAT_COUNT], unsigned n) {
    double k = 1e-6 / n, total = 0;
    for (unsigned i = 0; i < LAT_COUNT; i++) total += ns[i] * k;
    d1_log("[input-stages] %s (%u), view to present return %.2f ms, view to GNM %.2f, "
           "GNM submit %.2f, work queue %.2f, flip work %.2f, video queue %.2f, "
           "fence/resize %.2f, acquire/UI %.2f, draw lock %.2f, queue lock %.2f, "
           "copy/submit %.2f, present %.2f, pacing %.2f",
           label, n, total, ns[LAT_VIEW_TO_GNM] * k, ns[LAT_GNM_SUBMIT] * k,
           ns[LAT_WORK_QUEUE] * k, ns[LAT_FLIP_WORK] * k, ns[LAT_VIDEO_QUEUE] * k,
           ns[LAT_FENCE] * k, ns[LAT_ACQUIRE] * k, ns[LAT_DRAW_LOCK] * k,
           ns[LAT_QUEUE_LOCK] * k, ns[LAT_COPY] * k, ns[LAT_PRESENT] * k, ns[LAT_PACE] * k);
}

static void log_guest_stages(const char* label, const uint64_t ns[GUEST_COUNT], unsigned n) {
    double k = 1e-6 / n, total = 0;
    for (unsigned i = 0; i < GUEST_COUNT; ++i) total += ns[i] * k;
    d1_log("[input-guest] %s (%u), view to GNM %.2f ms, view to X5 tail %.2f, "
           "to X6 %.2f, to X7 %.2f, to Y0 %.2f, Y0..5 %.2f/%.2f/%.2f/%.2f/%.2f/%.2f, "
           "Y6 to flip %.2f, build record %.2f, guest queue %.2f, counter gate %.2f, to GNM %.2f",
           label, n, total, ns[GUEST_X5_END] * k, ns[GUEST_X6] * k, ns[GUEST_X7] * k,
           ns[GUEST_Y0] * k, ns[GUEST_Y1] * k, ns[GUEST_Y2] * k, ns[GUEST_Y3] * k,
           ns[GUEST_Y4] * k, ns[GUEST_Y5] * k, ns[GUEST_Y6] * k, ns[GUEST_FLIP] * k,
           ns[GUEST_RECORD] * k, ns[GUEST_DEQUEUE] * k, ns[GUEST_READY] * k, ns[GUEST_GNM] * k);
}

static void log_frame_pattern(const FrameWindow* w) {
    FrameLag draws = frame_lag(&w->draw_count);
    FrameLag upload = frame_lag(&w->upload), pace = frame_lag(&w->pace), ret = frame_lag(&w->returned);
    char cpu[80];
    if (w->cpu.n == w->n) {
        FrameLag r = frame_lag(&w->cpu);
        snprintf(cpu, sizeof cpu, "%.2f/%.2f (SD %.3f ms)", r.one, r.two, frame_jitter_ms(&w->cpu));
    } else {
        snprintf(cpu, sizeof cpu, "unavailable (%u/%u)", w->cpu.n, w->n);
    }
    d1_log("[frame-pattern] lag 1/2 autocorrelation (%u flips), command CPU %s, "
           "draws %.2f/%.2f, upload bytes %.2f/%.2f, pacing wait %.2f/%.2f, return interval %.2f/%.2f",
           w->n, cpu, draws.one, draws.two,
           upload.one, upload.two, pace.one, pace.two, ret.one, ret.two);
    const FrameTicks* t = &w->ticks;
    const FrameTickWork *a = &t->work[0], *b = &t->work[1];
    if (!a->n || !b->n) {
        d1_log("[frame-ticks] extract same/+1 %u/%u of %u pairs, no comparison", a->n, b->n, w->n - 1);
        return;
    }
    double x = 1.0 / a->n, y = 1.0 / b->n;
    if (w->cpu.n == w->n)
        snprintf(cpu, sizeof cpu, "%.3f/%.3f ms", a->cpu_ns * x / 1e6, b->cpu_ns * y / 1e6);
    d1_log("[frame-ticks] extract same/+1 %u/%u of %u pairs, switched %u/%u, mean command CPU %s, "
           "draws %.1f/%.1f, upload %.1f/%.1f KiB, pacing wait %.3f/%.3f ms, return %.3f/%.3f ms, >20 ms %u/%u",
           a->n, b->n, w->n - 1, t->switches, t->adjacent, cpu,
           a->draws * x, b->draws * y, a->upload_bytes * x / 1024, b->upload_bytes * y / 1024,
           a->pace_ns * x / 1e6, b->pace_ns * y / 1e6, a->return_ns * x / 1e6, b->return_ns * y / 1e6,
           a->over20, b->over20);
}

// Only the present thread writes or reads these windows. Keep long stalls in the
// log even when the short rolling HUD excludes them.
void d1_ui_frame_presented(u64 ns, const PresentSample* sample) {
    static FrameWindow window;
    static u64 last_begin;
    static FrameTimes last;
    static InputWindow input;
    FrameTimes intervals = frame_intervals(&last, sample, ns);
    input_window_add(&input, sample, ns);
    if (g_last_present && ns > g_last_present) {
        u64 dt = ns - g_last_present;
        float ms = (float)(dt / 1e6);
        if (ms < 1000) {
            g_ft[g_fth] = ms;
            g_fth = (g_fth + 1) % HUD_FRAME_COUNT;
            if (g_ftn < HUD_FRAME_COUNT) g_ftn++;
        }
        if (last_begin && sample->begin_ns > last_begin)
            frame_jitter_add(&window.arrival, sample->begin_ns - last_begin);
        frame_path_add(&window, intervals, dt);
        if (!window.n || dt > window.slow[0]) window.worst_intervals = intervals;
        if (frame_window_add(&window, dt, sample)) {
            unsigned k = window.n >= 100 ? window.n / 100 : 1;
            unsigned j = window.n >= 1000 ? window.n / 1000 : 1;
            d1_log("[pacing] %u present intervals in %.2f s: %.1f fps, 1%% low %.1f (%u), "
                   "0.1%% low %.1f (%u), worst %.2f ms, >16.67 ms %u, >33.33 ms %u",
                   window.n, window.elapsed / 1e9, 1e9 * window.n / window.elapsed,
                   frame_low(&window, k), k, frame_low(&window, j), j,
                   window.slow[0] / 1e6, window.over16, window.over33);
            d1_log("[pacing-detail] >18 ms %u, >20 ms %u, >25 ms %u, interval SD ms "
                   "present entry %.3f (%u), return %.3f (%u)",
                   window.over18, window.over20, window.over25,
                   frame_jitter_ms(&window.arrival), window.arrival.n,
                   frame_jitter_ms(&window.returned), window.returned.n);
            if (window.n >= 3) log_frame_pattern(&window);
            if (window.gnm.n) {
                d1_log("[pacing-path] interval SD ms GNM %.3f, video enqueue %.3f (%u/%u pairs)",
                       frame_jitter_ms(&window.gnm), frame_jitter_ms(&window.video), window.gnm.n, window.n);
                unsigned m = window.gnm.n >= 100 ? window.gnm.n / 100 : 1;
                d1_log("[pacing-path] 1%% low fps GNM %.1f, video enqueue %.1f, before pacing %.1f, "
                       "return %.1f (slowest %u of %u pairs per stage)",
                       frame_tail_low(window.gnm_tail, m), frame_tail_low(window.video_tail, m),
                       frame_tail_low(window.ready_tail, m), frame_tail_low(window.return_tail, m), m, window.gnm.n);
            }
            FrameTimes gap = window.worst_intervals;
            if (gap.gnm)
                d1_log("[pacing-path] worst flip intervals ms GNM %.2f, video enqueue %.2f, present entry %.2f, return %.2f",
                       gap.gnm / 1e6, gap.video / 1e6, gap.begin / 1e6, window.slow[0] / 1e6);
            if (window.over20)
                d1_log("[pacing-detail] >20 ms mean command CPU %.2f ms, uploaded %.1f KiB, "
                       "VB/IB invalidations %.1f, pipeline wait %.2f ms",
                       window.late_cpu_ns / 1e6 / window.over20,
                       window.late_upload_bytes / 1024.0 / window.over20,
                       (double)window.late_invalidations / window.over20,
                       window.late_pipeline_ns / 1e6 / window.over20);
            if (input.n) {
                InputPercentiles a = input_percentiles(input.to_view, input.n);
                InputPercentiles b = input_percentiles(input.from_view, input.n);
                InputPercentiles total = input_percentiles(input.total, input.n);
                d1_log("[input-latency] %u fresh late-latched mouse samples, software median/p95 ms, "
                       "SDL handler to view %.2f/%.2f, view to present return %.2f/%.2f, "
                       "total %.2f/%.2f (excludes device and display latency)",
                       input.n, a.median_ms, a.p95_ms, b.median_ms, b.p95_ms, total.median_ms, total.p95_ms);
                if (input.stages.n) {
                    log_input_stages("mean", input.stages.sum, input.stages.n);
                    log_input_stages("slowest", input.stages.worst, 1);
                    GuestStages* g = &input.guest;
                    if (g->n) {
                        log_guest_stages("mean", g->sum, g->n);
                        log_guest_stages("slowest", g->worst, 1);
                        d1_log("[input-guest] %u/%u complete, newer view builds before GNM "
                               "(0/1/2+) %u/%u/%u, slowest %u, portion of X5 tail to X6 before "
                               "prior Y6 tail (mean/slowest path) %.2f/%.2f ms",
                               g->n, input.stages.n, g->overlap[0], g->overlap[1], g->overlap[2],
                               g->worst_views, g->prior_ns * 1e-6 / g->n, g->worst_prior_ns * 1e-6);
                        d1_log("[input-gate] prior Y6 flip gate observed %u/%u, mean overlap with "
                               "X5 tail to X6 %.2f ms, current gate tracked %u/%u, "
                               "mean sleep calls %.2f ms of %.2f ms, %u calls, "
                               "label ready before wait / on wake %u/%u",
                               g->prior_gates, g->n, g->prior_gates ? g->prior_gate_ns * 1e-6 / g->prior_gates : 0,
                               g->gates, g->n, g->gates ? g->gate_sleep_ns * 1e-6 / g->gates : 0,
                               g->gates ? g->gate_ns * 1e-6 / g->gates : 0, g->gate_sleeps, g->prechecks, g->wakes);
                        d1_log("[input-gate] prior flip EOP decoded before gate %u/%u (mean lead %.2f ms), "
                               "during %u, unmatched %u",
                               g->early_eops, g->n, g->early_eops ? g->lead_ns * 1e-6 / g->early_eops : 0,
                               g->eops, g->n - g->early_eops - g->eops);
                        if (g->flushed)
                            d1_log("[input-gate] prior flip flushed before gate %u/%u, mean ms from GNM "
                                   "to first command buffer %.2f, to EOP decode %.2f, to flush return %.2f, "
                                   "to gate %.2f",
                                   g->flushed, g->n, g->backlog_ns * 1e-6 / g->flushed,
                                   g->recording_ns * 1e-6 / g->flushed, g->flush_ns * 1e-6 / g->flushed,
                                   g->before_gate_ns * 1e-6 / g->flushed);
                        if (g->irqs)
                            d1_log("[input-gate] prior flip single timeline IRQ delivered during gate %u/%u "
                                   "of early flushes, mean gate to dispatch %.2f ms, event delivery %.2f us, "
                                   "delivery to ready %.2f us",
                                   g->irqs, g->flushed, g->to_irq_ns * 1e-6 / g->irqs,
                                   g->dispatch_ns * 1e-3 / g->irqs, g->after_irq_ns * 1e-3 / g->irqs);
                        if (g->eops)
                            d1_log("[input-gate] %u/%u matching EOP packets decoded during gate, "
                                   "mean dequeue to decode %.2f ms, decode to ready %.2f ms",
                                   g->eops, g->n, g->to_eop_ns * 1e-6 / g->eops,
                                   g->after_eop_ns * 1e-6 / g->eops);
                        *g = (GuestStages){0};
                    } else {
                        d1_log("[input-guest] 0/%u complete", input.stages.n);
                    }
                    input.stages = (InputStages){0};
                }
                input.n = 0;  // retain the last motion across reporting boundaries
            } else {
                d1_log("[input-latency] 0 fresh late-latched mouse samples");
            }
            FrameCosts c = frame_costs(&window, k);
            d1_log("[slow-frames] slowest 1%% (%u flips): %u waited for pipelines (%.2f ms), "
                   "translation %.2f ms, uploads %.2f ms total",
                   k, c.waited, c.pipeline_wait_ns / 1e6, c.translate_us / 1e3, c.upload_ns / 1e6);
            d1_log("[frame-work] mean per flip (all / slowest 1%%): %.0f / %.0f draws, "
                   "%.1f / %.1f KiB uploaded, %.2f / %.2f ms command thread CPU",
                   (double)window.draws / window.n, (double)c.draws / k,
                   window.upload_bytes / 1024.0 / window.n, c.upload_bytes / 1024.0 / k,
                   window.thread_cpu_ns / 1e6 / window.n, c.thread_cpu_ns / 1e6 / k);
            const PresentSample* s = &window.worst;
            const FrameWork* w = &s->work;
            if (window.runqueue_valid)
                d1_log("[frame-work] command thread run queue ms, mean %.3f (%u/%u), slowest 1%% %.3f (%u/%u), "
                       "worst flip %.3f (%u/1)",
                       window.runqueue_ns / 1e6 / window.runqueue_valid, window.runqueue_valid, window.n,
                       c.runqueue_valid ? c.runqueue_ns / 1e6 / c.runqueue_valid : 0, c.runqueue_valid, k,
                       w->runqueue_ns / 1e6, w->runqueue_valid);
            if (c.split_valid)
                d1_log("[frame-work] slowest 1%% (%u/%u) mean runnable ms, prior flip sample to first command %.3f, "
                       "then to recording end %.3f", c.split_valid, k, c.pre_command_runqueue_ns / 1e6 / c.split_valid,
                       c.recording_runqueue_ns / 1e6 / c.split_valid);
            if (frame_has_sched_split(w)) {
                d1_log("[frame-work] worst flip ms, GNM to first command %.3f, first command to video enqueue %.3f, "
                       "runnable from prior flip sample to first command %.3f, then to recording end %.3f",
                       (w->first_command_ns - w->flip.gnm_ns) / 1e6, (w->video_ns - w->first_command_ns) / 1e6,
                       (w->runqueue_ns - w->recording_runqueue_ns) / 1e6, w->recording_runqueue_ns / 1e6);
            }
            u64 in_present = s->fence + s->acquire + s->lock + s->submit + s->present + s->pace_ns;
            d1_log("[slow-flip] before present %.2f ms, fence/resize %.2f, acquire/UI %.2f, "
                   "draw lock %.2f, queue lock %.2f, copy/submit %.2f, present %.2f | %lu draws, command buffers %.2f ms, "
                   "translation %.2f ms, pipeline wait %.2f ms, upload %.2f ms (%lu KiB, %lu KiB overflow, "
                   "%lu deferred), %lu VB/IB invalidations, %lu promotions, command thread CPU %.2f ms, pacing %.2f ms",
                   (window.slow[0] > in_present ? window.slow[0] - in_present : 0) / 1e6, s->fence / 1e6, s->acquire / 1e6,
                   s->draw_lock_ns / 1e6, (s->lock - s->draw_lock_ns) / 1e6,
                   s->submit / 1e6, s->present / 1e6, w->draws, w->command_ns / 1e6, w->translate_us / 1e3,
                   w->pipeline_wait_ns / 1e6, w->upload_ns / 1e6, w->upload_bytes >> 10, w->spill_bytes >> 10,
                   w->deferred, w->invalidations, w->promotions, w->thread_cpu_ns / 1e6, s->pace_ns / 1e6);
            window = (FrameWindow){0};
        }
    }
    last_begin = sample->begin_ns;
    g_last_present = ns;
}

// ---- font ----
static stbtt_bakedchar g_chars[96];
static u8* g_atlas;
static int g_aw, g_ah, g_px, g_baked_px, g_font_ok;
static u8* g_ttf;
static int g_line;  // line height in pixels
enum { FONT_UNINIT = 0, FONT_LOADING = 1, FONT_READY = 2, FONT_FAILED = 3 };
static atomic_int g_font_state;

static void font_load_sync(void) {
#ifdef _WIN32
    const char* win = getenv("WINDIR");
    char seg[512], arial[512];
    snprintf(seg, sizeof seg, "%s/Fonts/segoeui.ttf", win ? win : "C:/Windows");
    snprintf(arial, sizeof arial, "%s/Fonts/arial.ttf", win ? win : "C:/Windows");
    const char* fallbacks[] = {seg, arial, NULL};
#else
    char path[512] = "";
    FILE* p = popen("fc-match -f '%{file}' 'sans-serif:style=Regular' 2>/dev/null", "r");
    if (p) { if (!fgets(path, sizeof path, p)) path[0] = 0; pclose(p); }
    const char* fallbacks[] = {path, "/usr/share/fonts/google-noto/NotoSans-Regular.ttf", "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf",
                               "/usr/share/fonts/liberation-sans/LiberationSans-Regular.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                               "/usr/share/fonts/TTF/DejaVuSans.ttf", NULL};
#endif
    u8* loaded = NULL;
    for (int i = 0; fallbacks[i] && !loaded; i++) {
        if (!fallbacks[i][0]) continue;
        FILE* f = fopen(fallbacks[i], "rb");
        if (!f) continue;
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        u8* d = n > 0 && n < (64 << 20) ? malloc(n) : NULL;
        if (d && fread(d, 1, n, f) == (size_t)n && stbtt_GetFontOffsetForIndex(d, 0) >= 0) {
            loaded = d;
            d1_log("[ui] font: %s", fallbacks[i]);
        } else free(d);
        fclose(f);
    }
    if (loaded) {
        g_ttf = loaded;
        atomic_store_explicit(&g_font_state, FONT_READY, memory_order_release);
    } else {
        d1_log("[ui] no font found (Windows: Segoe UI, Arial; Linux: fontconfig's sans-serif, Noto, DejaVu, Liberation): the F10 panel has no text");
        atomic_store_explicit(&g_font_state, FONT_FAILED, memory_order_release);
    }
}

static void* font_load_worker(void* arg) {
    (void)arg;
    pthread_setname_np(pthread_self(), "d1:font");
    font_load_sync();
    return NULL;
}

static void font_wait_ready(void) {
    int st = atomic_load_explicit(&g_font_state, memory_order_acquire);
    if (st == FONT_UNINIT) {
        int expected = FONT_UNINIT;
        if (atomic_compare_exchange_strong(&g_font_state, &expected, FONT_LOADING)) {
            font_load_sync();
            return;
        }
        st = expected;
    }
    while (st == FONT_LOADING) {
        struct timespec ts = {0, 1000000};
        nanosleep(&ts, NULL);
        st = atomic_load_explicit(&g_font_state, memory_order_acquire);
    }
}

// The panel's font for d1prompts.c's keys (any thread): a label's width at `em` pixels, and its
// coverage drawn into a w*h mask from x with its baseline at y. Width 0: no font.
float d1_ui_label_width(const char* s, float em) {
    font_wait_ready();
    stbtt_fontinfo f;
    if (!g_ttf || !stbtt_InitFont(&f, g_ttf, 0)) return 0;
    float k = stbtt_ScaleForMappingEmToPixels(&f, em), w = 0;
    for (; *s; s++) { int adv, lsb; stbtt_GetCodepointHMetrics(&f, (u8)*s, &adv, &lsb); w += adv * k; }
    return w;
}
void d1_ui_label_draw(const char* s, float em, float x, float y, u8* mask, int w, int h) {
    font_wait_ready();
    stbtt_fontinfo f;
    if (!g_ttf || !stbtt_InitFont(&f, g_ttf, 0)) return;
    float k = stbtt_ScaleForMappingEmToPixels(&f, em);
    for (; *s; s++) {
        int adv, lsb, x0, y0, x1, y1, ix = (int)floorf(x), iy = (int)floorf(y);
        float fx = x - ix, fy = y - iy;
        stbtt_GetCodepointHMetrics(&f, (u8)*s, &adv, &lsb);
        stbtt_GetCodepointBitmapBoxSubpixel(&f, (u8)*s, k, k, fx, fy, &x0, &y0, &x1, &y1);
        int gw = x1 - x0, gh = y1 - y0;
        u8* g = gw > 0 && gh > 0 ? malloc((size_t)gw * gh) : NULL;
        if (g) {
            stbtt_MakeCodepointBitmapSubpixel(&f, g, gw, gh, gw, k, k, fx, fy, (u8)*s);
            for (int j = 0; j < gh; j++)
                for (int i = 0; i < gw; i++) {
                    int px = ix + x0 + i, py = iy + y0 + j;
                    if (px >= 0 && py >= 0 && px < w && py < h && g[j * gw + i] > mask[py * w + px]) mask[py * w + px] = g[j * gw + i];
                }
            free(g);
        }
        x += adv * k;
    }
}

// Starts asynchronous font discovery off the Vulkan present thread (safe to call at boot).
void d1_ui_font_preload(void) {
    int expected = FONT_UNINIT;
    if (!atomic_compare_exchange_strong(&g_font_state, &expected, FONT_LOADING)) return;
    pthread_t th;
    if (pthread_create(&th, NULL, font_load_worker, NULL) == 0) {
        pthread_detach(th);
    } else {
        atomic_store_explicit(&g_font_state, FONT_FAILED, memory_order_release);
    }
}

static void font_bake(int px) {
    g_px = px;
    g_line = (int)(px * 1.25f);
    int st = atomic_load_explicit(&g_font_state, memory_order_acquire);
    if (st == FONT_UNINIT) {
        d1_ui_font_preload();
        return;
    }
    if (st != FONT_READY || !g_ttf || px == g_baked_px) return;
    g_aw = g_ah = px > 28 ? 1024 : 512;
    free(g_atlas);
    g_atlas = calloc((size_t)g_aw * g_ah, 1);
    g_font_ok = g_atlas && stbtt_BakeFontBitmap(g_ttf, 0, (float)px, g_atlas, g_aw, g_ah, 32, 96, g_chars) != 0;
    g_baked_px = px;
}

// ---- drawing into the canvas (0xAARRGGBB colours, opaque output) ----
static u32* C;
static int CW, CH, Cbgra;
static inline u32 px_of(u32 argb) {
    return Cbgra ? argb : (argb & 0xFF00FF00u) | ((argb >> 16) & 0xFF) | ((argb & 0xFF) << 16);
}
static void fill(int x, int y, int w, int h, u32 argb) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > CW) w = CW - x;
    if (y + h > CH) h = CH - y;
    if (w <= 0 || h <= 0) return;
    u32 v = px_of(argb | 0xFF000000u);
    for (int j = 0; j < h; j++) {
        u32* row = C + (size_t)(y + j) * CW + x;
        for (int i = 0; i < w; i++) row[i] = v;
    }
}
static void frame_rect(int x, int y, int w, int h, int t, u32 argb) {
    fill(x, y, w, t, argb); fill(x, y + h - t, w, t, argb); fill(x, y, t, h, argb); fill(x + w - t, y, t, h, argb);
}
static inline u32 blend(u32 dst, u32 src_argb, int a) {
    u32 s = px_of(src_argb);
    u32 rb = ((dst & 0xFF00FF) * (255 - a) + (s & 0xFF00FF) * a) >> 8 & 0xFF00FF;
    u32 g = ((dst & 0xFF00) * (255 - a) + (s & 0xFF00) * a) >> 8 & 0xFF00;
    return 0xFF000000u | rb | g;
}
static int text_w(const char* s) {
    if (!g_font_ok) return (int)strlen(s) * g_px / 2;
    float x = 0, y = 0;
    for (; *s; s++) {
        int c = (u8)*s;
        if (c < 32 || c >= 128) c = '?';
        stbtt_aligned_quad q;
        stbtt_GetBakedQuad(g_chars, g_aw, g_ah, c - 32, &x, &y, &q, 1);
    }
    return (int)(x + 0.5f);
}
// text with its top at y
static void text(int x, int y, const char* s, u32 argb) {
    if (!g_font_ok) return;
    float fx = (float)x, fy = (float)y + g_px * 0.8f;
    for (; *s; s++) {
        int c = (u8)*s;
        if (c < 32 || c >= 128) c = '?';
        stbtt_aligned_quad q;
        stbtt_GetBakedQuad(g_chars, g_aw, g_ah, c - 32, &fx, &fy, &q, 1);
        int x0 = (int)q.x0, y0 = (int)q.y0, w = (int)(q.x1 - q.x0), h = (int)(q.y1 - q.y0);
        int sx0 = (int)(q.s0 * g_aw), sy0 = (int)(q.t0 * g_ah);
        for (int j = 0; j < h; j++) {
            int yy = y0 + j;
            if (yy < 0 || yy >= CH) continue;
            const u8* srow = g_atlas + (size_t)(sy0 + j) * g_aw + sx0;
            u32* drow = C + (size_t)yy * CW;
            for (int i = 0; i < w; i++) {
                int xx = x0 + i, a = srow[i];
                if (a && xx >= 0 && xx < CW) drow[xx] = blend(drow[xx], argb, a);
            }
        }
    }
}

// ---- immediate-mode widgets ----
enum { COL_BG = 0xFF15171C, COL_HEAD = 0xFF1E2128, COL_W = 0xFF2A2E37, COL_HOV = 0xFF363B46, COL_TXT = 0xFFE9E9EC,
       COL_DIM = 0xFF8D929C, COL_ACC = 0xFFD0343F, COL_LINE = 0xFF30343D };
static float S;                   // scale
static int PX, PY;                // the panel's position in the window
static int mx, my, down0, press0, press1;  // the mouse in panel coordinates, this frame
static int cx, cy, cw;            // layout cursor and width
static u32 hash(const char* s) { u32 h = 2166136261u; while (*s) h = (h ^ (u8)*s++) * 16777619u; return h; }
static int over(int x, int y, int w, int h) { return mx >= x && mx < x + w && my >= y && my < y + h; }
#define U(v) ((int)((v) * S + 0.5f))

static void label(const char* s, u32 col) { text(cx, cy, s, col); cy += g_line; }
// a label broken at spaces to the layout width
static void label_wrap(const char* s, u32 col) {
    char line[256];
    while (*s) {
        int n = 0, cut = 0;
        for (;;) {
            if (!s[n] || n >= (int)sizeof line - 1) { cut = n; break; }
            memcpy(line, s, n + 1); line[n + 1] = 0;
            if (text_w(line) > cw) { if (!cut) cut = n ? n : 1; break; }
            if (s[n] == ' ') cut = n;
            n++;
        }
        memcpy(line, s, cut); line[cut] = 0;
        label(line, col);
        s += cut;
        while (*s == ' ') s++;
    }
}
static void heading(const char* s) {
    cy += U(6);
    text(cx, cy, s, COL_ACC);
    cy += g_line;
    fill(cx, cy, cw, 1, COL_LINE);
    cy += U(8);
}
static int checkbox(const char* s, int* v) {
    int b = g_px, h = g_line, changed = 0;
    int hov = over(cx, cy, cw, h);
    fill(cx, cy + (h - b) / 2, b, b, hov ? COL_HOV : COL_W);
    if (*v) fill(cx + b / 4, cy + (h - b) / 2 + b / 4, b - b / 2, b - b / 2, COL_ACC);
    text(cx + b + U(10), cy + (h - g_px) / 2 - U(2), s, COL_TXT);
    if (hov && press0) { *v = !*v; changed = 1; g_dirty = 1; }
    cy += h + U(6);
    return changed;
}
static int slider(const char* s, float* v, float lo, float hi, const char* fmt) {
    char val[48];
    snprintf(val, sizeof val, fmt, *v);
    text(cx, cy, s, COL_TXT);
    text(cx + cw - text_w(val), cy, val, COL_DIM);
    cy += g_line;
    int h = U(10), y = cy + U(4);
    u32 id = hash(s);
    int hov = over(cx, cy - U(4), cw, h + U(12));
    if (hov && press0) g_active = id;
    int changed = 0;
    if (g_active == id) {
        if (!down0) g_active = 0;
        else {
            float t = (float)(mx - cx) / (float)cw;
            if (t < 0) t = 0;
            if (t > 1) t = 1;
            float nv = lo + t * (hi - lo);
            if (nv != *v) { *v = nv; changed = 1; g_dirty = 1; }
        }
    }
    fill(cx, y, cw, h, hov || g_active == id ? COL_HOV : COL_W);
    int f = (int)((*v - lo) / (hi - lo) * cw);
    fill(cx, y, f, h, COL_ACC);
    fill(cx + f - U(3), y - U(4), U(6), h + U(8), COL_TXT);
    cy += h + U(18);
    return changed;
}
static int button_at(int x, int y, int w, int h, const char* s, int on) {
    int hov = over(x, y, w, h);
    fill(x, y, w, h, on ? COL_ACC : hov ? COL_HOV : COL_W);
    int tw = text_w(s);
    text(x + (w - tw) / 2, y + (h - g_px) / 2 - U(2), s, COL_TXT);
    return hov && press0;
}
static int options(const char* s, const char* const* names, int n, int* idx) {
    if (s) { text(cx, cy, s, COL_TXT); cy += g_line; }
    int gap = U(6), w = (cw - gap * (n - 1)) / n, h = g_line + U(6), changed = 0;
    for (int i = 0; i < n; i++)
        if (button_at(cx + i * (w + gap), cy, w, h, names[i], *idx == i)) { *idx = i; changed = 1; g_dirty = 1; }
    cy += h + U(12);
    return changed;
}

// ---- tabs ----
void d1_rate_set(int fps);
int d1_rate_current(void);
void d1_rate_stats(float* ticks, float* speed);
int d1_fov_available(void);

static const int k_rates[] = {30, 60, 72, 120, 144, 240, 0};
static const char* const k_rate_names[] = {"30", "60", "72", "120", "144", "240", "Max"};

static void tab_video(void) {
    heading("Frame rate");
    int cur = d1_rate_current(), idx = -1;
    for (int i = 0; i < 7; i++) if (k_rates[i] == cur) idx = i;
    int pick = idx;
    if (options(NULL, k_rate_names, 7, &pick) && pick >= 0) { g_set.fps = k_rates[pick]; d1_rate_set(g_set.fps); }
    if (d1_interp_enabled()) {
        char b[96];
        snprintf(b, sizeof b, "Simulation fixed at %d Hz; display rate decoupled with interpolation.", d1_rate_sim());
        label(b, COL_DIM);
    } else {
        if (idx < 0 && cur) { char b[64]; snprintf(b, sizeof b, "Now %d (lowered by the guard)", cur); label(b, COL_DIM); }
        checkbox("Lower the frame rate when the game can't keep real time", &g_set.fps_guard);
    }
    label("72 is half of a 144 Hz screen: frame generation at 2x fills it evenly.", COL_DIM);
    heading("Picture");
    int fixed, res = d1_settings_resolution(&fixed);
    if (fixed) {
        char b[96];
        snprintf(b, sizeof b, "Render size: %dp, set in the launcher", res);
        label(b, COL_DIM);
    } else {
        static const char* const names[] = {"1080p", "1440p", "4K"};
        int pick = res == 2160 ? 2 : res == 1440;
        if (options("Render size", names, 3, &pick)) g_set.resolution = pick == 2 ? 2160 : pick ? 1440 : 1080;
        if (res != d1_render_height()) label("Starts with the next launch.", COL_DIM);
    }
    checkbox("FSR 1 upscaling (when the window is larger than the picture)", &g_set.fsr);
    if (g_set.fsr) slider("Sharpening (0 = sharpest)", &g_set.fsr_sharp, 0.0f, 2.0f, "%.2f");
    int fs = g_fullscreen;
    if (checkbox("Fullscreen (F11)", &fs)) { g_set.fullscreen = fs; g_fs_request = 1; }
    heading("Field of view");
    if (!d1_fov_available()) { label("Not available in this build of the game", COL_DIM); return; }
    int custom = g_set.fov > 0;
    if (checkbox("Custom field of view", &custom)) g_set.fov = custom ? 90.0f : 0.0f;
    if (custom && slider("Degrees", &g_set.fov, 50.0f, 120.0f, "%.0f")) g_set.fov = roundf(g_set.fov);
}
static void tab_mouse(void) {
    heading("Mouse");
    checkbox("Mouse look, mouse buttons and the menu cursor", &g_set.mouse);
    slider("Look sensitivity", &g_set.look_sens, 0.1f, 5.0f, "%.2f");
    slider("While aiming (x look sensitivity)", &g_set.ads_mult, 0.1f, 2.0f, "x %.2f");
    slider("Menu cursor speed", &g_set.cursor_sens, 0.2f, 4.0f, "%.2f");
    checkbox("Invert vertical look", &g_set.invert_y);
    cy += U(6);
    if (button_at(cx, cy, U(200), g_line + U(6), "Reset to defaults", 0)) { d1_settings_default_mouse(); g_dirty = 1; }
    cy += g_line + U(20);
    label("Left button: fire / confirm. Right: aim / back. Middle: R3.", COL_DIM);
    label("Mouse 4: reload. Mouse 5: crouch. Wheel: switch weapon.", COL_DIM);
}
static void tab_audio(void) {
    heading("Audio");
    float v = (float)g_set.volume;
    if (slider("Volume", &v, 0, 100, "%.0f %%")) g_set.volume = (int)(v + 0.5f);
}
static void tab_controls(int area_h) {
    if (d1_prompts_available()) {
        static const char* const names[] = {"Last used", "Keyboard & mouse", "Controller"};
        if (options("Buttons in the game's prompts", names, 3, &g_set.prompts)) d1_settings_prompts_chosen();
    }
    heading("Keys");
    label("Click a key and press the new one (Esc cancels). Right-click clears.", COL_DIM);
    int top = cy, rowh = g_line + U(8);
    int list_h = (area_h - g_line - U(36)) - top - (g_line + U(6)) - U(24);
    if (list_h < rowh) list_h = rowh;
    int content = D1_NACT * rowh;
    if (over(cx, top, cw, list_h) && g_wheel != 0) g_scroll -= g_wheel * rowh;
    float maxs = (float)(content - list_h);
    if (g_scroll > maxs) g_scroll = maxs;
    if (g_scroll < 0) g_scroll = 0;
    int kw = U(150);
    for (int a = 0; a < D1_NACT; a++) {
        int y = top + a * rowh - (int)g_scroll;
        if (y < top - U(2) || y + rowh > top + list_h) continue;
        text(cx, y + U(3), d1_actions[a].name, COL_TXT);
        for (int k = 0; k < 2; k++) {
            int x = cx + cw - (2 - k) * (kw + U(6)) + U(6);
            int waiting = g_wait_bind == a * 2 + k;
            const char* nm = waiting ? "press a key" : g_set.keys[a][k] ? d1_key_name(g_set.keys[a][k]) : "unbound";
            if (button_at(x, y, kw, rowh - U(6), nm, waiting)) g_wait_bind = a * 2 + k;
            if (over(x, y, kw, rowh - U(6)) && press1 && g_set.keys[a][k]) { g_set.keys[a][k] = 0; g_dirty = 1; }
        }
    }
    if (content > list_h) {  // a scroll bar, and a hint
        int bh = list_h * list_h / content, by = top + (int)(g_scroll / (content - list_h) * (list_h - bh));
        fill(cx + cw + U(10), top, U(4), list_h, COL_W);
        fill(cx + cw + U(10), by, U(4), bh, COL_ACC);
    }
    cy = top + list_h + U(8);
    if (button_at(cx, cy, U(220), g_line + U(6), "Restore default keys", 0)) { d1_settings_default_keys(); g_dirty = 1; }
    if (content > list_h) text(cx + U(236), cy + U(4), "Scroll the list with the mouse wheel.", COL_DIM);
    cy += g_line + U(12);
}
static void tab_overlay(void) {
    heading("Statistics");
    static const char* const names[] = {"Off", "FPS", "Full"};
    options(NULL, names, 3, &g_set.stats);
    label("Shown in the top-right corner, also while this panel is closed. Full adds a graph of the frame times.", COL_DIM);
}

// ---- Tester: position, teleport, item manager ----
int d1_player_pos(float pos[3]);
void d1_teleport(float metres, char* status, int n);
static char g_tele_status[160], g_items_status[256];
static char g_url_request[256];
float d1_ui_teleport_distance(void) { return g_set.teleport_distance; }
void d1_ui_teleport_status(const char* s) {
    pthread_mutex_lock(&g_um);
    snprintf(g_tele_status, sizeof g_tele_status, "%s", s);
    pthread_mutex_unlock(&g_um);
}
void d1_ui_items_status(const char* s) {
    pthread_mutex_lock(&g_um);
    snprintf(g_items_status, sizeof g_items_status, "%s", s);
    pthread_mutex_unlock(&g_um);
}
// the address the main thread should open in the browser (empty: none)
int d1_ui_take_url(char* out, int n) {
    pthread_mutex_lock(&g_um);
    int have = g_url_request[0] != 0;
    if (have) { snprintf(out, n, "%s", g_url_request); g_url_request[0] = 0; }
    pthread_mutex_unlock(&g_um);
    return have;
}
// the item manager's address: d1native's input thread works it out when the button is pressed
// (input.c items_open: D1_ITEMS_URL, the hosted run's relay-items.txt, or This PC's 8777)
static void fireteam_section(void);
static void tab_tester(void) {
    heading("Position");
    float p[3];
    char b[160];
    if (d1_player_pos(p)) snprintf(b, sizeof b, "x %.2f   y %.2f   z %.2f", p[0], p[1], p[2]);
    else snprintf(b, sizeof b, "Not available right now (loading, or not in a world)");
    label(b, COL_TXT);
    heading("Teleport (testing)");
    slider("Distance forward", &g_set.teleport_distance, 1, 30, "%.0f m");
    if (button_at(cx, cy, U(240), g_line + U(6), "Teleport forward", 0)) d1_teleport(g_set.teleport_distance, g_tele_status, sizeof g_tele_status);
    text(cx + U(256), cy + U(4), "Hotkey: F1", COL_DIM);
    cy += g_line + U(14);
    d1_tele_status(g_tele_status, sizeof g_tele_status);
    if (g_tele_status[0]) label_wrap(g_tele_status, COL_DIM);
    heading("Item manager");
    if (button_at(cx, cy, U(240), g_line + U(6), "Open item manager", 0)) {
        snprintf(g_url_request, sizeof g_url_request, "items");
        snprintf(g_items_status, sizeof g_items_status, "Looking for the item manager ...");
    }
    cy += g_line + U(14);
    label_wrap(g_items_status[0] ? g_items_status : "Opens the item manager for this session in your browser (Our servers or This PC).", COL_DIM);
    fireteam_section();
}

// ---- fireteam invitations: the corner notice and the Tester tab's list ----
static char g_notice_id[61];
static u64 g_notice_since, g_hold_since;
static int g_hold_y;
static u64 ui_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u64)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
#define NOTICE_MS 60000
#define HOLD_MS 600
// the newest pending invitation the notice is about (0: none showing)
static int notice_current(D1Invite* out) {
    D1Invite inv[8];
    int n = d1_invites(inv, 8);
    if (!n) { g_notice_id[0] = 0; return 0; }
    D1Invite* last = &inv[n - 1];
    u64 now = ui_ms();
    if (strcmp(last->invitation, g_notice_id)) { // a new one
        snprintf(g_notice_id, sizeof g_notice_id, "%s", last->invitation);
        g_notice_since = now;
        g_hold_y = 0;
    }
    if (now - g_notice_since > NOTICE_MS) return 0; // shown for a minute; still in F10 > Tester
    *out = *last;
    return 1;
}
// Y (held) joins, N ignores, while a notice shows; 1 when the key was the notice's
int d1_ui_invite_key(int key, int down) {
    D1Invite inv;
    if (d1_ui_open() || !notice_current(&inv)) { g_hold_y = 0; return 0; }
    if (key == 'n' && down) { d1_invite_decline(inv.invitation); return 1; }
    if (key == 'y') {
        if (down && !g_hold_y) { g_hold_y = 1; g_hold_since = ui_ms(); }
        if (!down) g_hold_y = 0;
        return 1;
    }
    return 0;
}
// called every frame by the input thread: a Y held long enough accepts
void d1_ui_invite_poll(void) {
    D1Invite inv;
    if (g_hold_y && ui_ms() - g_hold_since >= HOLD_MS && notice_current(&inv)) {
        g_hold_y = 0;
        d1_invite_accept(inv.invitation);
    }
}
static int draw_notice(int w, const D1Invite* inv) {
    char a[96], b[96];
    snprintf(a, sizeof a, "%s invited you to their fireteam", inv->from[0] ? inv->from : "A Guardian");
    snprintf(b, sizeof b, "Hold Y to join  -  N to ignore");
    int h = 2 * g_line + U(18);
    fill(0, 0, w, h, COL_BG);
    fill(0, 0, U(3), h, COL_ACC);
    text(U(14), U(7), a, COL_TXT);
    text(U(14), U(7) + g_line, b, COL_DIM);
    if (g_hold_y) {
        u64 t = ui_ms() - g_hold_since;
        int pw_ = (int)((w - U(6)) * (t > HOLD_MS ? HOLD_MS : t) / HOLD_MS);
        fill(U(3), h - U(4), pw_, U(4), COL_ACC);
    }
    u64 left = NOTICE_MS - (ui_ms() - g_notice_since);
    fill(U(3), h - U(1), (int)((w - U(3)) * (left > NOTICE_MS ? 0 : left) / NOTICE_MS), U(1), COL_LINE);
    return h;
}
static void fireteam_section(void) {
    heading("Fireteam (Play together)");
    char st[200], b[220];
    d1_shadnet_status(st, sizeof st);
    snprintf(b, sizeof b, "shadNet: %s", st);
    label_wrap(b, COL_TXT);
    u32 self = d1_net_self();
    if (self) snprintf(b, sizeof b, "Play together: this game is 10.78.%u.%u among the players", (self >> 8) & 255, self & 255);
    else snprintf(b, sizeof b, "Play together: off (playing on your own)");
    label(b, COL_DIM);
    D1Invite inv[8];
    int n = d1_invites(inv, 8);
    if (!n) { label("No invitations.", COL_DIM); return; }
    for (int i = n - 1; i >= 0; i--) {
        snprintf(b, sizeof b, "%s invited you", inv[i].from[0] ? inv[i].from : "A Guardian");
        text(cx, cy + U(4), b, COL_TXT);
        int bx = cx + cw - U(220);
        if (button_at(bx, cy, U(100), g_line + U(6), "Join", 0)) { d1_invite_accept(inv[i].invitation); close_panel(); }
        if (button_at(bx + U(110), cy, U(100), g_line + U(6), "Ignore", 0)) d1_invite_decline(inv[i].invitation);
        cy += g_line + U(12);
    }
}

// the stats box; returns its height
static int draw_stats(int w) {
    int n = g_ftn;
    HudTimes t = frame_hud_times(g_ft, n);
    float fps = t.mean > 0 ? 1000.0f / t.mean : 0;
    char l[6][64];
    int nl = 0;
    snprintf(l[nl++], 64, "%.0f FPS", fps);
    if (g_set.stats == 2 && n) {
        float ticks = 0, speed = 0;
        d1_rate_stats(&ticks, &speed);
        snprintf(l[nl++], 64, "%.1f ms (%.1f - %.1f)", t.mean, t.min, t.max);
        snprintf(l[nl++], 64, "1%% low %.0f FPS", t.slow > 0 ? 1000.0f / t.slow : 0);
        snprintf(l[nl++], 64, "Game %.0f ticks/s (%.2fx)", ticks, speed);
        int cap = d1_rate_current();
        if (cap > 0) snprintf(l[nl++], 64, "Cap %d FPS (sim %d Hz)", cap, d1_rate_sim());
        else snprintf(l[nl++], 64, "Cap Max (sim %d Hz)", d1_rate_sim());
    }
    int gh = g_set.stats == 2 && n ? U(48) : 0, gy = nl * g_line + U(12), gw = w - U(24);
    int h = gy + (gh ? gh + U(12) : 0);
    fill(0, 0, w, h, COL_BG);
    fill(0, 0, U(3), h, COL_ACC);
    // the last frames' times, oldest on the left; the graph's top is 50 ms, the line across it the time a frame has at the set rate
    for (int x = 0; gh && x < gw; x++) {
        float ms = 0;  // the slowest of the frames that share this column
        for (int i = x * n / gw; i == x * n / gw || i < (x + 1) * n / gw; i++) ms = fmaxf(ms, g_ft[(g_fth + HUD_FRAME_COUNT - n + i) % HUD_FRAME_COUNT]);
        int bar = (int)(gh * (ms < 50 ? ms : 50) / 50 + 0.5f);
        fill(U(12) + x, gy + gh - bar, 1, bar, COL_ACC);
    }
    int rate = d1_rate_current();
    if (gh && rate > 20) fill(U(12), gy + gh - gh * 20 / rate, gw, 1, COL_TXT);
    for (int i = 0; i < nl; i++) text(U(12), U(6) + i * g_line, l[i], i == 0 ? COL_TXT : COL_DIM);
    return h;
}

int d1_ui_has_notice(void) {
    D1Invite inv;
    return notice_current(&inv);
}

#include "ui.h"
// Draws what is showing into buf (at most cap bytes), in the window's pixel format; returns the
// number of rectangles to copy to the window image.
static void emit_solid_rect(u8* buf, u64 cap, u64* off, int x, int y, int w, int h,
                            u32 col, UiRect* out, int* nr, int max) {
    if (*nr >= max || w <= 0 || h <= 0) return;
    u64 bytes = (u64)w * (u64)h * 4;
    if (*off + bytes > cap) return;
    u32* dst = (u32*)(buf + *off);
    u32 p = px_of(col);
    for (u64 i = 0; i < (u64)w * (u64)h; i++) dst[i] = p;
    out[(*nr)++] = (UiRect){x, y, w, h, *off};
    *off += (bytes + 255) & ~255ull;
}

int d1_ui_draw(u8* buf, u64 cap, int win_w, int win_h, int bgra, UiRect* out, int max) {
    int open = d1_ui_open();
    D1Invite inv;
    int notice = !open && notice_current(&inv);
    float hx0 = 0, hy0 = 0, hx1 = 0, hy1 = 0, hfade = 1.0f;
    int modal_hover = !open && d1_mouse_modal_hover_rect(&hx0, &hy0, &hx1, &hy1, &hfade, NULL);
    if ((!open && !g_set.stats && !notice && !modal_hover) || win_w < 320 || win_h < 240 || max < 3) return 0;
    S = win_h / 1080.0f;
    if (S < 0.7f) S = 0.7f;
    font_bake((int)(19 * S + 0.5f));
    Cbgra = bgra;
    int nr = 0;
    u64 off = 0;
    if (g_set.stats) {
        int sw = U(g_set.stats == 2 ? 250 : 110), sh = U(210);
        if ((u64)sw * sh * 4 <= cap) {
            C = (u32*)buf; CW = sw; CH = sh;
            memset(C, 0, (size_t)sw * sh * 4);
            int h = draw_stats(sw);
            out[nr++] = (UiRect){win_w - sw - U(12), U(12), sw, h, 0};
            off = ((u64)sw * h * 4 + 255) & ~255ull;
        }
    }
    if (notice) {
        int nw = U(440), nh = 2 * g_line + U(18) + 2;
        if (off + (u64)nw * nh * 4 <= cap) {
            C = (u32*)(buf + off); CW = nw; CH = nh;
            memset(C, 0, (size_t)nw * nh * 4);
            int h = draw_notice(nw, &inv);
            out[nr++] = (UiRect){U(16), U(16), nw, h, off};
            off += ((u64)nw * h * 4 + 255) & ~255ull;
        }
    }
    if (modal_hover && nr + 4 <= max) {
        // Destiny-2-style subtle crisp hollow border around the hovered modal button (Confirm/Cancel).
        float vx0, vy0, vdw, vdh;
        if (win_w * 9 > win_h * 16) {
            vdh = (float)win_h; vdw = (float)win_h * (16.0f / 9.0f);
            vx0 = ((float)win_w - vdw) * 0.5f; vy0 = 0.0f;
        } else {
            vdw = (float)win_w; vdh = (float)win_w * (9.0f / 16.0f);
            vx0 = 0.0f; vy0 = ((float)win_h - vdh) * 0.5f;
        }
        int bx0 = (int)lrintf(vx0 + hx0 * vdw), by0 = (int)lrintf(vy0 + hy0 * vdh);
        int bx1 = (int)lrintf(vx0 + hx1 * vdw), by1 = (int)lrintf(vy0 + hy1 * vdh);
        if (bx0 < 0) bx0 = 0;
        if (by0 < 0) by0 = 0;
        if (bx1 > win_w) bx1 = win_w;
        if (by1 > win_h) by1 = win_h;
        int bw = bx1 - bx0, bh = by1 - by0;
        int t = (S >= 1.4f) ? 2 : 1;
        if (bw > t * 2 && bh > t * 2) {
            if (hfade < 0.0f) hfade = 0.0f; else if (hfade > 1.0f) hfade = 1.0f;
            float e = 1.0f - (1.0f - hfade) * (1.0f - hfade); // smooth ease-out fade-in
            u8 cr = (u8)lrintf(14.0f + e * (216.0f - 14.0f));
            u8 cg = (u8)lrintf(16.0f + e * (222.0f - 16.0f));
            u8 cb = (u8)lrintf(20.0f + e * (228.0f - 20.0f));
            u32 border_col = 0xFF000000u | ((u32)cr << 16) | ((u32)cg << 8) | (u32)cb;
            emit_solid_rect(buf, cap, &off, bx0, by0, bw, t, border_col, out, &nr, max);
            emit_solid_rect(buf, cap, &off, bx0, by1 - t, bw, t, border_col, out, &nr, max);
            emit_solid_rect(buf, cap, &off, bx0, by0 + t, t, bh - t * 2, border_col, out, &nr, max);
            emit_solid_rect(buf, cap, &off, bx1 - t, by0 + t, t, bh - t * 2, border_col, out, &nr, max);
        }
    }
    if (!open) return nr;
    int pw = U(720), ph = U(640);
    if (pw > win_w - 20) pw = win_w - 20;
    if (ph > win_h - 20) ph = win_h - 20;
    if (off + (u64)pw * ph * 4 > cap) return nr;
    C = (u32*)(buf + off); CW = pw; CH = ph;
    PX = (win_w - pw) / 2; PY = (win_h - ph) / 2;
    pthread_mutex_lock(&g_um);
    mx = (int)g_mx - PX; my = (int)g_my - PY;
    down0 = g_down[0];
    press0 = g_pressed[0]; press1 = g_pressed[1];
    g_pressed[0] = g_pressed[1] = g_pressed[2] = 0;
    float wheel_saved = g_wheel;
    (void)wheel_saved;
    // draw in panel coordinates
    int saved_px = PX, saved_py = PY;
    PX = PY = 0;
    fill(0, 0, pw, ph, COL_BG);
    fill(0, 0, pw, g_line + U(20), COL_HEAD);
    fill(0, 0, pw, U(3), COL_ACC);
    text(U(18), U(12), "d1native", COL_TXT);
    text(U(18) + text_w("d1native") + U(12), U(12), "settings", COL_DIM);
    // tabs
    static const char* const tabs[] = {"Video", "Mouse", "Audio", "Controls", "Overlay", "Tester"};
    int ty = g_line + U(28), tw = (pw - U(36) - U(6) * 5) / 6;
    for (int i = 0; i < 6; i++)
        if (button_at(U(18) + i * (tw + U(6)), ty, tw, g_line + U(8), tabs[i], g_tab == i)) { g_tab = i; g_wait_bind = -1; }
    cx = U(24); cw = pw - U(48); cy = ty + g_line + U(20);
    switch (g_tab) {
    case 0: tab_video(); break;
    case 1: tab_mouse(); break;
    case 2: tab_audio(); break;
    case 3: tab_controls(ph); break;
    case 4: tab_overlay(); break;
    default: tab_tester(); break;
    }
    g_wheel = 0;
    // bottom row
    int by = ph - g_line - U(24), bh = g_line + U(8);
    fill(0, by - U(12), pw, 1, COL_LINE);
    if (button_at(U(18), by, U(170), bh, g_exit_armed ? "Click to confirm" : "Exit game", g_exit_armed)) {
        if (g_exit_armed) g_exit_request = 1;  // the main thread exits
        g_exit_armed = 1;
    }
    if (button_at(pw - U(18) - U(150), by, U(150), bh, "Close (F10)", 0)) close_panel();
    text(U(200), by + (bh - g_px) / 2 - U(2), "Changes apply and save at once.", COL_DIM);
    frame_rect(0, 0, pw, ph, 1, COL_LINE);
    PX = saved_px; PY = saved_py;
    if (!g_active) save_changes();
    pthread_mutex_unlock(&g_um);
    out[nr++] = (UiRect){PX, PY, pw, ph, off};
    return nr;
}
