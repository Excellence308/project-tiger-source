// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic late-view, guest queue, mouse refresh, counter-gate and late-extraction tests.
// No guest image or GPU needed.
#include "../src/d1interp.c"
#include "../src/d1mouse.c"
int d1_mods_loading(void) { return 0; }
#include <assert.h>
#include <errno.h>
#include <sched.h>
#include <sys/mman.h>
#include <unistd.h>

D1Settings g_set = {.mouse = 1, .look_sens = 1, .ads_mult = 1};
int d1_mem_valid(u64 addr, u64 len) { return addr && len; }
void d1_kbm_get(D1KbmGameplayState* out) { memset(out, 0, sizeof *out); }
void d1_log(const char* fmt, ...) { (void)fmt; }
static int g_mapped;  // test_hooks_off maps a synthetic image
Module* d1_module_by_addr(u64 a) { static Module m; (void)a; return g_mapped ? &m : NULL; }
int d1_flip_immediate(void) { return 1; }
void d1_play_input(u64 slots) { (void)slots; }
float d1_play_zoom(void) { return 1; }
void d1_play_tilt(u64 camera) { (void)camera; }
int d1_tele_tick(void) { return 0; }
void d1_tele_note_tick_hook(void) {}
static u64 g_tracked[64];
static unsigned g_tracked_n;
void d1_detour_track_code(u64 addr, u32 n) {
    (void)n;
    if (g_tracked_n < 64) g_tracked[g_tracked_n++] = addr;
}
static int tracked(u64 addr) {
    for (unsigned i = 0; i < g_tracked_n; i++)
        if (g_tracked[i] == addr) return 1;
    return 0;
}
u8* d1_near_alloc(u64 near, u32 n) {
    static u8* pool;
    static u32 used;
    enum { POOL = 1 << 20 };
    (void)near;
    if (!pool) {
        pool = mmap((void*)0x20000000, POOL, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
        assert(pool != MAP_FAILED);
    }
    assert(used + n <= POOL);
    used += n;
    return pool + used - n;
}
static int test_cap, test_coupled, panel_open;
int d1_rate_current(void) { return test_cap; }
int d1_render_cap(void) { return test_coupled ? 0 : test_cap; }
int d1_ui_open(void) { return panel_open; }

static u64 pending(float* yaw, float* pitch, int* active) {
    float fy, fp;
    return d1_mouse_pending_angles(yaw, pitch, &fy, &fp, active);
}

#ifdef __linux__
static void test_late_extract_mode(void) {
    assert(late_extract_mode(NULL, 1) == 0);
    assert(late_extract_mode("", 1) == 0);
    assert(late_extract_mode("0", 1) == 0);
    assert(late_extract_mode("1", 1) == 1);
    assert(late_extract_mode("2", 1) == 2);
    assert(late_extract_mode("3", 1) == 0);
    assert(late_extract_mode("off", 1) == 0);
    assert(late_extract_mode(NULL, 0) == 0);
    assert(late_extract_mode("2", 0) == 0);
}
#endif

static void test_motion(void) {
    float yaw, pitch;
    int active;
    g_native_look_ok = 1;
    g_last_look_ms = now_ms();
    d1_mouse_add(0, 0);
    d1_mouse_add(NAN, 1);
    pending(&yaw, &pitch, &active);
    assert(active && !yaw && !pitch);
    d1_mouse_add(2, 0);
    d1_mouse_add(0, 3);
    pending(&yaw, &pitch, &active);
    assert(yaw == -2 * k_rad_per_count && pitch == -3 * k_rad_per_count);
    d1_mouse_add(-2, 0);
    pending(&yaw, &pitch, &active);
    assert(!yaw && pitch == -3 * k_rad_per_count);
    clear_motion();

    // A new axis can be pending while the other is still in flight.
    g_in_flight_pitch = 0.25f;
    d1_mouse_add(1, 0);
    u64 next = pending(&yaw, &pitch, &active);
    d1_mouse_latch_tick(NULL, &pitch, 0);
    assert(pitch == 0.25f);
    // Even if the new raw counts are valid, an ADS correction or focus
    // transition cannot be applied retroactively to an extracted view.
    next = pending(&yaw, &pitch, &active);
    update_zoom_estimate(0.5f, 0.25f);
    d1_mouse_add(1, 0);
    assert(!d1_mouse_refresh_angles(next, &yaw, &pitch) && yaw == -k_rad_per_count);
    next = pending(&yaw, &pitch, &active);
    d1_mouse_add(2, 4);
    assert(d1_mouse_refresh_angles(next, &yaw, &pitch));
    assert(yaw == -2 * k_rad_per_count && pitch == -k_rad_per_count);
    d1_mouse_focus_lost();
    d1_mouse_add(1, 1);
    assert(!d1_mouse_refresh_angles(next, &yaw, &pitch) && pitch == -k_rad_per_count);
    update_zoom_estimate(1, 1);
    g_last_look_ms = now_ms() - 150;
    pending(&yaw, &pitch, &active);
    assert(!yaw && !active);
    clear_motion();
}

static void test_view(void) {
    CamPose out = {.fwd = {1}, .up = {0, 0, 1}};
    tl_live = tl_blend = out;
    rotate_cam_late(&tl_blend, 0.25f, 0);
    tl_out[0] = (u64)out.pos;
    tl_out[1] = (u64)out.fwd;
    tl_out[2] = (u64)out.up;
    tl_serve = 1;
    // Another camera (scripted, aiming down sights) is left alone.
    CamPose other = {.pos = {3, 4, 5}, .fwd = {0, 1}, .up = {0, 0, 1}};
    out = other;
    on_getter_after();
    assert(!memcmp(&out, &other, sizeof out));
    float vis[6] = {0, 0.5f, 0.6f, 7, 8, 9}, was[6], fov = 0.5f;
    memcpy(was, vis, sizeof vis);
    tl_blend.fov = 1.5f;
    tl_vis_out = (u64)vis;
    on_vis_after();
    on_fov_after(&fov);
    assert(!memcmp(vis, was, sizeof vis) && fov == 0.5f);
    // The player's own view.
    out = tl_live;
    on_getter_after();
    assert(out.fwd[1] == tl_blend.fwd[1]);
    tl_serve = 0;
}

// A stationary first-person camera between simulation ticks. Use the real
// extract and FP switch logic, stopping before the guest build_view call.
static FpFrame begin_view(void) {
    float cam[(CAM_VIS_OFF + CAM_VIS_LEN) / 4] = {
        [CAM_FWD / 4] = 1, [CAM_UP / 4 + 2] = 1, [CAM_FOV / 4] = 1, [CAM_FP_FOV / 4] = 1,
    };
    const u8 rec[0x38] = {0};
    FpFrame fp = {0};
    g_last_look_ms = now_ms();
    tl_serve = tl_have_late = 0;
    camera_update((u64)cam, rec, 7, 0.5f, &fp);
    pkt_stash_put(42, rec, 7, 0.5f, &fp);
    on_pose_owner(&(InterpRegs){.r14 = 42, .rcx = 1});
    return fp;
}

static void test_capped_refresh(void) {
    g_late_latch_on = g_native_look_ok = g_mouse_refresh = 1;
    test_cap = 60;
    clear_motion();
    begin_view(); // initial camera quarantine
    assert(!tl_have_late);
    g_dir_pub++;
    FpFrame fp = begin_view();
    assert(tl_have_late && !tl_serve);
    d1_mouse_add(5, 0); // first motion after an idle extract
    assert(prepare_world_view() && !prepare_world_view());
    assert(fabsf(tl_blend.fwd[1] - sinf(-5 * k_rad_per_count)) < 1e-6f);
    CamPose out = {.fwd = {1}, .up = {0, 0, 1}};
    tl_out[0] = (u64)out.pos;
    tl_out[1] = (u64)out.fwd;
    tl_out[2] = (u64)out.up;
    on_getter_after();
    assert(out.fwd[1] == tl_blend.fwd[1]);
    PoseSample pose;
    FpFrame stored;
    assert(pose_sample(42, 1, &pose, &stored) && pose.tick == 7 && pose.alpha == 0.5f);
    assert(fp.view[3] == 1 && !memcmp(&fp, &stored, sizeof fp));

    // A reversal between reads cancels the original rotation completely.
    begin_view();
    d1_mouse_add(-5, 0);
    assert(!prepare_world_view() && !tl_serve);
    test_cap = 240;
    g_in_flight_pitch = 0.125f;
    d1_mouse_add(2, 0);
    begin_view();
    d1_mouse_add(3, 0);
    assert(prepare_world_view());
    assert(tl_late.yaw == -5 * k_rad_per_count && tl_late.pitch == 0.125f);
    assert(c_mouse_checks == 3 && c_mouse_changed == 3 && !c_mouse_fallback);
    assert(g_dx == 5 && g_in_flight_pitch == 0.125f);

    // Never block at the switch or mix in motion from a new look state.
    begin_view();
    d1_mouse_add(1, 0);
    pthread_mutex_lock(&g_mm);
    assert(prepare_world_view() && tl_late.yaw == -5 * k_rad_per_count);
    pthread_mutex_unlock(&g_mm);
    begin_view();
    float pitch;
    d1_mouse_latch_tick(NULL, &pitch, 0);
    d1_mouse_add(1, 0);
    assert(prepare_world_view() && tl_late.pitch == pitch && tl_late.yaw == -6 * k_rad_per_count);
    begin_view();
    g_dir_pub++;
    d1_mouse_add(1, 0);
    assert(prepare_world_view() && tl_late.yaw == -7 * k_rad_per_count);
    assert(c_mouse_fallback == 3 && c_mouse_checks == 6 && c_mouse_changed == 3);

    // Switching to uncapped, then disabling the option at a live cap,
    // preserves the original sample. Later counts remain for the next view.
    test_cap = 0;
    begin_view();
    d1_mouse_add(1, 0);
    assert(prepare_world_view() && tl_late.yaw == -8 * k_rad_per_count);
    g_mouse_refresh = 0;
    test_cap = 60;
    begin_view();
    d1_mouse_add(1, 0);
    assert(prepare_world_view() && tl_late.yaw == -9 * k_rad_per_count);
    assert(c_mouse_checks == 6 && g_dx == 10);
    test_cap = 0;
    clear_motion();
}

// Only the world flip drained inside the world path is tracked, by its queue record.
static void test_flip_tracking(void) {
    g_producer = (typeof(g_producer)){0};
    tl_in_world_flip = 1;
    tl_world_gate = (WorldGate){.packet = 1};
    input_queue_record(300, 0);
    assert(!tl_world_gate.record);
    input_queue_record(100, 1);
    assert(tl_world_gate.record == 100);
    d1_flip_submitted(100 + 0x30, 5);  // the gate hasn't passed yet
    tl_world_gate.end = 4;
    d1_flip_submitted(200 + 0x30, 6);  // another record
    assert(!g_producer.gnm_ns);
    d1_flip_submitted(100 + 0x30, 7);
    assert(g_producer.gnm_ns == 7 && tl_world_gate.gnm_ns == 7);
    tl_in_world_flip = 0;
    input_queue_record(400, 1);  // the other flip path
    assert(tl_world_gate.record == 100);
    tl_world_gate = (WorldGate){0};
    g_producer = (typeof(g_producer)){0};
}

#ifdef __linux__
static void* notify_gate(void* arg) {
    while (!atomic_load(&g_gate_waiters)) sched_yield();
    d1_submit_irq(); // The interrupt can precede the label.
    nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
    __atomic_store_n((u32*)arg, 0, __ATOMIC_RELEASE);
    // Holding the timing lock must not delay a recheck.
    pthread_mutex_lock(&g_input_lock);
    d1_submit_irq();
    pthread_mutex_unlock(&g_input_lock);
    return NULL;
}

static void test_gate(void) {
    u32 queue[64] = {0}, label = UINT32_MAX;
    u64 q = (u64)queue, l = (u64)&label;
    g_gate_wake = 1;
    gate_begin(11, &q, &l);
    // The label immediately before zero must block, even across wrap.
    u64 start = now_ns();
    pthread_t notifier;
    assert(!pthread_create(&notifier, NULL, notify_gate, &label));
    assert(submit_sleep_run(500000));
    assert(!pthread_join(notifier, NULL));
    assert(now_ns() - start < 200000000 && tl_gate.sleep_ns >= 1000000);
    // Once satisfied, it returns without sleeping.
    start = now_ns();
    assert(submit_sleep_run(500000) && now_ns() - start < 200000000);
    // Queue or label change falls back to timed sleep.
    queue[0xBC / 4] = 1;
    assert(submit_sleep_run(300));
    l = 0;
    assert(submit_sleep_run(300));
    gate_begin(14, &q, &l);
    assert(!submit_sleep_run(300));
    tl_gate = (typeof(tl_gate)){0};
}

// Model two completed split packets and an overlapping third. No motion
// timestamps are needed to train the scheduler.
static void extract_packet(u64 packet, u64 x6, u64 work) {
    g_extract.building = packet;
    g_extract.x2 = x6 - 2 * work;
    extract_mark(packet, EXTRACT_STAGE_X5_END, x6 - work);
    extract_mark(packet, EXTRACT_STAGE_X6, x6);
}

static void test_extract_budget(void) {
    extract_packet(1, 100, 10);
    extract_finish(1, 180, 50);
    extract_packet(2, 200, 12);
    assert(!extract_deadline(3, 205, 200)); // one hitch
    extract_finish(2, 290, 60);
    extract_packet(3, 300, 8);
    assert(extract_deadline(4, 305, 200) == 355); // shorter observed sleep
    assert(extract_deadline(4, 330, 200) == 368); // shorter service minus slower X2..X5
    assert(!extract_deadline(4, 368, 200)); // already too late
    assert(!extract_deadline(4, 305, 100)); // stale history
    assert(!extract_deadline(3, 305, 200)); // recycled packet
    g_extract.work = 50;
    assert(!extract_deadline(4, 305, 200)); // extraction itself consumed the slack
    extract_finish(99, 390, 60); // unrelated world packet
    assert(!g_extract.rendering && !g_extract.last.ready);
    extract_packet(4, 400, 8);
    extract_finish(4, 490, 0); // no sleep
    assert(!g_extract.last.ready);
    g_extract = (typeof(g_extract)){0};
}

// Model a sleeping counter paired with the previous world's final EOP.
// The dispatcher only carries a sleep budget across exact matches.
static void overlap_ready(u64 packet, u64 begin, u64 end, u64 asleep, u32 target) {
    tl_in_world_flip = 1;
    tl_world_gate = (WorldGate){.packet = packet, .record = 101, .begin = begin, .end = end};
    tl_gate.record = 101;
    tl_gate.label = g_producer.addr;
    tl_gate.target = target;
    tl_gate.sleep_ns = asleep;
    input_mark(101 + 0x30, EXTRACT_STAGE_READY);
    tl_gate = (typeof(tl_gate)){0};
    tl_in_world_flip = 0;
    tl_world_gate = (WorldGate){0};
}

static void* overlap_notify(void* arg) {
    u64 delay = arg ? *(const u64*)arg : 0;
    for (;;) {
        pthread_mutex_lock(&g_input_lock);
        int waiting = g_extract.waiting;
        pthread_mutex_unlock(&g_input_lock);
        if (waiting) break;
        sched_yield();
    }
    nanosleep(&(struct timespec){.tv_nsec = (long)delay}, NULL);
    u64 end = now_ns();
    overlap_ready(3, end - 10000000, end, 9000000, 42);
    // Wait for the second timed wait, after the prior gate has cleared.
    // Adding counts here must still affect this packet's actual camera.
    for (;;) {
        pthread_mutex_lock(&g_input_lock);
        int second = g_extract.waiting == EXTRACT_WAIT_HOLD;
        assert(second || !g_extract.x2);
        if (second) d1_mouse_add(8, 0);
        pthread_mutex_unlock(&g_input_lock);
        if (second) break;
        sched_yield();
    }
    return NULL;
}

static void test_extract_overlap(void) {
    g_late_extract = 2;
    u64 interval = 0;
    for (u64 i = 1; i <= 3; ++i) {
        u64 gnm = 100 * i;
        g_producer = (typeof(g_producer)){.gnm_ns = gnm, .addr = 11, .value = 42};
        g_prior_gate = (WorldGate){.gnm_ns = gnm, .end = gnm - 1};
        g_world_y6_end = gnm + 8;
        extract_packet(i, gnm + 10, 5);
        overlap_ready(i, gnm + 30, gnm + 99, 60, i == 1 ? 41 : 42);
        assert(g_extract.last.interval == (i == 1 ? 0 : 99));
        if (i < 3) assert(!extract_slack(200, &interval)); // wrong target, then one valid sample
    }
    // Five for X2..X5, two after Y6 and twenty from X6..dequeue.
    assert(extract_slack(200, &interval) == 99 - 27 && interval == 99);
    assert(!extract_slack(100, &interval)); // discontinuity
    g_extract.prev.production = 100;
    assert(!extract_slack(200, &interval)); // no spare time
    g_extract.prev.production = 35;
    g_extract.last.interval = 110;
    assert(extract_slack(200, &interval) == 99 - 35);
    assert(c_extract_matched == 2);
    assert(extract_overlap(4, 450, 200) == 450); // already past the hold deadline
    extract_packet(4, 410, 5);
    overlap_ready(4, 430, 430, 0, 42);
    assert(!extract_slack(200, &interval)); // no actual sleep

    // Stretch the synthetic timeline so a real notification can arrive.
    const u64 ms = 1000000, tick = 500 * ms;
    u64 start = now_ns(), prior = start - 100 * ms;
    g_prior_gate = (WorldGate){.gnm_ns = prior, .end = prior - 1};
    g_producer.gnm_ns = prior;
    g_extract = (typeof(g_extract)){
        .rendering = 3, .x6 = start - 12 * ms, .work = ms,
        .last = {.ready = prior - 1, .interval = 160 * ms, .production = 10 * ms},
        .prev = {.ready = prior - 160 * ms, .interval = 160 * ms, .production = 10 * ms},
    };
    g_last_look_ms = now_ms();
    u64 waits = c_extract_waits;
    panel_open = 1;
    extract_begin(4, tick);
    panel_open = 0;
    assert(!g_extract.building && c_extract_waits == waits);
    pthread_t worker;
    assert(!pthread_create(&worker, NULL, overlap_notify, NULL));
    extract_begin(4, tick);
    assert(!pthread_join(worker, NULL));
    assert(c_extract_holds == 1 && c_extract_waits == waits + 1 && c_extract_matched == 3);
    begin_view();
    assert(prepare_world_view());
    assert(fabsf(tl_blend.fwd[1] - sinf(-8 * k_rad_per_count)) < 1e-6f);
    assert(g_dx == 8); // the next look tick still owns every count
    clear_motion();

    // No prior READY. The timeout releases the worker without adding the
    // second hold. Rebuild history before another attempt.
    start = now_ns();
    g_prior_gate = (WorldGate){.gnm_ns = start, .end = start - 1};
    g_extract = (typeof(g_extract)){
        .rendering = 5, .x6 = start, .work = 1,
        .last = {.ready = start - 1, .interval = 4 * ms, .production = ms},
        .prev = {.ready = start - 4 * ms, .interval = 4 * ms, .production = ms},
    };
    g_last_look_ms = now_ms();
    extract_begin(6, tick);
    assert(c_extract_holds == 1 && !g_extract.last.ready && !g_extract.waiting);
    assert(g_extract.x2 >= start + 7 * ms && g_extract.building == 6);
    g_extract = (typeof(g_extract)){0};
    g_late_extract = 0;
}

static void* gate_blocked_notify(void* arg) {
    u64 packet = *(u64*)arg;
    for (;;) {
        pthread_mutex_lock(&g_input_lock);
        int waiting = g_extract.waiting == EXTRACT_WAIT_READY;
        pthread_mutex_unlock(&g_input_lock);
        if (waiting) break;
        sched_yield();
    }
    d1_mouse_add(6, 0);
    u64 end = now_ns();
    overlap_ready(packet, end - 5000000, end, 4000000, 42);
    return NULL;
}

static void test_capped_extract_and_gate_overlap(void) {
    // Steady capped frames (no counter gate sleep) must never sleep in extract_begin.
    const u64 ms = 1000000, tick = 500 * ms;
    g_late_extract = 2;
    g_native_look_ok = 1;
    g_last_look_ms = now_ms();
    g_extract = (typeof(g_extract)){0};
    atomic_store_explicit(&g_world_gate_packet, 0, memory_order_release);
    cnt_take(&c_extract_waits);
    cnt_take(&c_extract_holds);
    cnt_take(&c_extract_ready);
    cnt_take(&c_extract_skip_hist);
    test_cap = 30;
    test_coupled = 0;
    panel_open = 0;
    clear_motion();

    extract_begin(301, tick);
    assert(g_extract.building == 301 && !c_extract_waits && cnt_take(&c_extract_skip_hist) == 1);
    u64 x5 = g_extract.x2 + 100;
    extract_mark(301, EXTRACT_STAGE_X5_END, x5);
    extract_mark(301, EXTRACT_STAGE_X6, x5 + 50);
    // Instant precheck hit in gate_wait must NOT mark g_world_gate_packet.
    u32 queue[64] = {0}, label = 0;
    u64 q = (u64)queue, l = (u64)&label;
    g_gate_wake = 1;
    tl_in_world_flip = 1;
    tl_world_gate = (WorldGate){.packet = 301, .record = 150, .begin = x5 + 100};
    gate_begin(150, &q, &l);
    assert(submit_sleep_run(300));
    assert(atomic_load_explicit(&g_world_gate_packet, memory_order_acquire) == 0);
    tl_gate = (typeof(tl_gate)){0};
    tl_in_world_flip = 0;
    tl_world_gate = (WorldGate){0};
    overlap_ready(301, x5 + 100, x5 + 120, 0, 42); // zero sleep: steady capped frame
    assert(!g_extract.rendering && !g_extract.last.ready);

    // First-frame stall while capped at 30 FPS: Frame 302 is genuinely blocked in the
    // GPU counter gate (g_world_gate_packet == 302) with ZERO prior 2-frame history.
    // Frame 303 must wait for Frame 302's READY, capture mouse motion added during the
    // wait, skip Phase 2 hold (no 2-frame slack yet), and clear g_world_gate_packet.
    extract_begin(302, tick);
    assert(g_extract.building == 302 && !c_extract_waits);
    x5 = g_extract.x2 + 100;
    extract_mark(302, EXTRACT_STAGE_X5_END, x5);
    extract_mark(302, EXTRACT_STAGE_X6, x5 + 50);
    assert(g_extract.rendering == 302);
    label = UINT32_MAX;
    tl_in_world_flip = 1;
    tl_world_gate = (WorldGate){.packet = 302, .record = 151, .begin = x5 + 100};
    gate_begin(151, &q, &l);
    assert(submit_sleep_run(200));
    assert(atomic_load_explicit(&g_world_gate_packet, memory_order_acquire) == 302);
    tl_gate = (typeof(tl_gate)){0};
    tl_in_world_flip = 0;
    tl_world_gate = (WorldGate){0};

    u64 start = now_ns(), blocked_pkt = 302;
    pthread_t worker;
    assert(!pthread_create(&worker, NULL, gate_blocked_notify, &blocked_pkt));
    extract_begin(303, tick);
    assert(!pthread_join(worker, NULL));
    assert(c_extract_waits == 1 && c_extract_ready == 1 && !c_extract_holds);
    assert(!g_extract.rendering && g_extract.building == 303);
    assert(atomic_load_explicit(&g_world_gate_packet, memory_order_acquire) == 0);
    assert(g_dx == 6);

    // Packet recycle also clears g_world_gate_packet cleanly.
    atomic_store_explicit(&g_world_gate_packet, 303, memory_order_release);
    input_packet_new(303);
    assert(atomic_load_explicit(&g_world_gate_packet, memory_order_acquire) == 0);
    assert(!g_extract.building);

    // Sustained 2-frame counter-gate sleep while capped at 60 FPS engages both phases.
    test_cap = 60;
    clear_motion();
    start = now_ns();
    u64 prior = start - 100 * ms;
    g_prior_gate = (WorldGate){.gnm_ns = prior, .end = prior - 1};
    g_producer = (typeof(g_producer)){.gnm_ns = prior, .addr = 11, .value = 42};
    g_extract = (typeof(g_extract)){
        .rendering = 3, .x6 = start - 12 * ms, .work = ms,
        .last = {.ready = prior - 1, .interval = 160 * ms, .production = 10 * ms},
        .prev = {.ready = prior - 160 * ms, .interval = 160 * ms, .production = 10 * ms},
    };
    g_last_look_ms = now_ms();
    assert(!pthread_create(&worker, NULL, overlap_notify, NULL));
    extract_begin(304, tick);
    assert(!pthread_join(worker, NULL));
    assert(c_extract_holds == 1 && c_extract_waits == 2);
    assert(g_dx == 8);

    clear_motion();
    test_cap = 0;
    g_extract = (typeof(g_extract)){0};
    g_late_extract = 0;
}

static void test_extract_x2_pipeline(void) {
    // Verify build 56578 hook wiring: 0x7ECE89 (X2 split-path view build called
    // from 0x8068fb) maps to H_X2_VIEW_BEFORE; 0x7EBE7C (standalone job) stays H_VIEW_BEFORE.
    int seen_job = 0, seen_x2 = 0;
    for (unsigned i = 0; i < sizeof k_sites / sizeof *k_sites; ++i) {
        if (k_sites[i].va == 0x7EBE7C) {
            assert(k_sites[i].id == H_VIEW_BEFORE);
            seen_job = 1;
        } else if (k_sites[i].va == 0x7ECE89) {
            assert(k_sites[i].id == H_X2_VIEW_BEFORE);
            seen_x2 = 1;
        }
    }
    assert(seen_job && seen_x2);

    cnt_take(&c_extract_matched);
    cnt_take(&c_extract_waits);
    cnt_take(&c_extract_holds);
    cnt_take(&c_extract_ready);
    cnt_take(&c_extract_skip_inactive);
    cnt_take(&c_extract_skip_gate);
    cnt_take(&c_extract_skip_lock);
    cnt_take(&c_extract_skip_x6);
    cnt_take(&c_extract_skip_pkt);
    cnt_take(&c_extract_skip_prod);
    cnt_take(&c_extract_skip_hist);
    g_extract = (typeof(g_extract)){0};
    g_late_extract = 2;
    g_native_look_ok = 1;
    g_last_look_ms = now_ms();
    test_cap = 0;
    panel_open = 0;
    const u64 ms = 1000000, tick = 500 * ms;

    extract_begin(0, tick);                                   // inactive (no packet / non-FP)
    assert(cnt_take(&c_extract_skip_inactive) == 1);
    test_cap = 60;
    test_coupled = 1;
    extract_begin(10, tick);                                  // inactive (coupled fallback)
    test_coupled = 0;
    test_cap = 0;
    assert(cnt_take(&c_extract_skip_inactive) == 1);
    pthread_mutex_lock(&g_input_lock);
    extract_begin(10, tick);                                  // lock contention
    pthread_mutex_unlock(&g_input_lock);
    assert(cnt_take(&c_extract_skip_lock) == 1);

    // X6 without X5_END counts as skip_x6.
    extract_begin(10, tick);
    assert(cnt_take(&c_extract_skip_hist) == 1 && g_extract.building == 10);
    extract_mark(10, EXTRACT_STAGE_X6, now_ns() + 1000);
    assert(cnt_take(&c_extract_skip_x6) == 1 && !g_extract.rendering);

    // Unmatched packet at READY counts as skip_pkt; wrong EOP target counts as skip_prod.
    u64 base = now_ns();
    g_producer = (typeof(g_producer)){.gnm_ns = base, .addr = 11, .value = 42};
    g_prior_gate = (WorldGate){.gnm_ns = base, .end = base - 1};
    overlap_ready(99, base + 10, base + 50, 30, 42);
    assert(cnt_take(&c_extract_skip_pkt) == 1);
    extract_packet(11, base + 10, 5);
    overlap_ready(11, base + 20, base + 90, 50, 41); // target mismatch
    assert(cnt_take(&c_extract_skip_prod) == 1 && !cnt_take(&c_extract_matched));

    // Full pipelined 3-frame overlap where frame 2 runs X2 as a recursive helper job
    // inside frame 1's counter gate: must NEVER sleep in-gate, must count skip_gate,
    // must STILL track X2..X5 -> X6 -> READY, and must preserve 2-frame history!
    g_extract = (typeof(g_extract)){0};
    u64 t0 = now_ns();
    g_producer = (typeof(g_producer)){.gnm_ns = t0, .addr = 11, .value = 42};
    g_prior_gate = (WorldGate){.gnm_ns = t0, .end = t0 - 1};
    g_world_y6_end = t0 + 1;

    extract_begin(21, tick);
    assert(g_extract.building == 21 && cnt_take(&c_extract_skip_hist) == 1);
    u64 f1_x5 = g_extract.x2 + 100;
    extract_mark(21, EXTRACT_STAGE_X5_END, f1_x5);
    u64 f1_x6 = f1_x5 + 100;
    extract_mark(21, EXTRACT_STAGE_X6, f1_x6);
    assert(g_extract.rendering == 21 && !g_extract.building);

    tl_in_world_flip = 1;
    tl_gate.record = 101;
    extract_begin(22, tick);
    assert(!c_extract_waits && g_extract.building == 22 && g_extract.x2);
    assert(cnt_take(&c_extract_skip_gate) == 1);
    u64 f2_x5 = g_extract.x2 + 100;
    extract_mark(22, EXTRACT_STAGE_X5_END, f2_x5);

    u64 f1_begin = f1_x6 + 200, f1_end = f1_begin + 10 * ms;
    overlap_ready(21, f1_begin, f1_end, 9 * ms, 42);
    assert(cnt_take(&c_extract_matched) == 1 && !g_extract.rendering && g_extract.building == 22);
    u64 f1_gnm = f1_end + 10;
    g_producer = (typeof(g_producer)){.gnm_ns = f1_gnm, .addr = 11, .value = 43};
    g_prior_gate = (WorldGate){.gnm_ns = f1_gnm, .end = f1_end};
    g_world_y6_end = f1_gnm + 10;

    u64 f2_x6 = g_world_y6_end + 50;
    extract_mark(22, EXTRACT_STAGE_X6, f2_x6);
    assert(g_extract.rendering == 22 && !g_extract.building && !cnt_take(&c_extract_skip_x6));
    u64 f2_begin = f2_x6 + 200, f2_end = f2_begin + 10 * ms;
    overlap_ready(22, f2_begin, f2_end, 9 * ms, 43);
    assert(cnt_take(&c_extract_matched) == 1);
    u64 interval = 0;
    assert(extract_slack(tick, &interval) > 0 && interval == f2_end - f1_gnm);

    g_extract = (typeof(g_extract)){0};
    g_late_extract = 0;
}
static void* uncap_80fps_notify(void* arg) {
    u64 x6 = *(const u64*)arg;
    const u64 ms = 1000000;
    for (;;) {
        pthread_mutex_lock(&g_input_lock);
        int waiting = g_extract.waiting == EXTRACT_WAIT_READY;
        pthread_mutex_unlock(&g_input_lock);
        if (waiting) break;
        sched_yield();
    }
    // Sleep 6 ms (well past the old 2 ms spin cap) to model an 80 FPS GPU-bound counter gate.
    nanosleep(&(struct timespec){.tv_nsec = 6 * ms}, NULL);
    u64 end = now_ns();
    u64 begin = x6 + 3 * ms;
    if (begin >= end) begin = end - ms;
    overlap_ready(3, begin, end, end - begin, 42);
    for (;;) {
        pthread_mutex_lock(&g_input_lock);
        int second = g_extract.waiting == EXTRACT_WAIT_HOLD;
        int done = !g_extract.waiting && g_extract.x2 != 0;
        if (second) d1_mouse_add(8, 0);
        pthread_mutex_unlock(&g_input_lock);
        if (second || done) break;
        sched_yield();
    }
    return NULL;
}

// Both waits of one view sleep on a futex and share one bounded budget so GPU-bound
// uncapped frames (~40..240+ FPS) wake on prior READY and execute the post-ready hold.
static void test_extract_wait_budget(void) {
    assert(g_extract_max_wait_ns == 25000000);
    const u64 ms = 1000000;

    // 1. Default 25 ms budget at realistic 30 Hz sim / ~80 FPS GPU-bound (12 ms frame):
    //    must wake on prior READY after ~6 ms (not time out at 2 ms), hold for Phase 2,
    //    capture mouse motion added during Phase 2, and preserve 2-frame history.
    g_late_extract = 2;
    g_native_look_ok = 1;
    clear_motion();
    cnt_take(&c_extract_waits);
    cnt_take(&c_extract_ready);
    cnt_take(&c_extract_holds);
    cnt_take(&c_extract_late);
    cnt_take(&c_extract_matched);
    u64 tick30 = 33333333;
    u64 start = now_ns(), prior = start - 5 * ms, x6 = start - ms;
    g_prior_gate = (WorldGate){.gnm_ns = prior, .end = prior - 1};
    g_producer = (typeof(g_producer)){.gnm_ns = prior, .addr = 11, .value = 42};
    g_extract = (typeof(g_extract)){
        .rendering = 3, .x6 = x6, .work = ms,
        .last = {.ready = prior - 1, .interval = 12 * ms, .production = 4 * ms},
        .prev = {.ready = prior - 12 * ms, .interval = 12 * ms, .production = 4 * ms},
    };
    g_last_look_ms = now_ms();
    pthread_t worker;
    assert(!pthread_create(&worker, NULL, uncap_80fps_notify, &x6));
    extract_begin(4, tick30);
    assert(!pthread_join(worker, NULL));
    assert(cnt_take(&c_extract_waits) == 1 && cnt_take(&c_extract_ready) == 1);
    assert(cnt_take(&c_extract_holds) == 1 && !cnt_take(&c_extract_late));
    assert(g_extract.last.ready && g_extract.prev.ready && !g_extract.rendering);
    assert(g_extract.x2 >= start + 9 * ms && g_dx == 8);
    cnt_take(&c_extract_matched);
    clear_motion();

    // 2. Both waits together still respect a tighter configured wait budget.
    const u64 tick = 500 * ms, budget = 100 * ms, ready_after = 60 * ms;
    g_extract_max_wait_ns = budget;
    start = now_ns();
    prior = start - 100 * ms;
    g_prior_gate = (WorldGate){.gnm_ns = prior, .end = prior - 1};
    g_producer = (typeof(g_producer)){.gnm_ns = prior, .addr = 11, .value = 42};
    g_extract = (typeof(g_extract)){
        .rendering = 3, .x6 = start - 12 * ms, .work = ms,
        .last = {.ready = prior - 1, .interval = 400 * ms, .production = 10 * ms},
        .prev = {.ready = prior - 400 * ms, .interval = 400 * ms, .production = 10 * ms},
    };
    g_last_look_ms = now_ms();
    u64 holds = cnt_take(&c_extract_holds);
    assert(!pthread_create(&worker, NULL, overlap_notify, (void*)&ready_after));
    extract_begin(4, tick);
    assert(!pthread_join(worker, NULL));
    assert(cnt_take(&c_extract_holds) == 1 && g_extract.x2 >= start + budget && g_extract.x2 < start + budget + 40 * ms);
    cnt_add(&c_extract_holds, holds);
    cnt_take(&c_extract_waits);
    cnt_take(&c_extract_ready);
    cnt_take(&c_extract_matched);
    clear_motion();
    g_extract = (typeof(g_extract)){0};
    g_late_extract = 0;
}

static void* brief_input_lock_holder(void* arg) {
    _Atomic int* ready = arg;
    pthread_mutex_lock(&g_input_lock);
    atomic_store_explicit(ready, 1, memory_order_release);
    u64 until = now_ns() + 20000ull; // 20 us deterministic brief contention (no timer-slack oversleep)
    while (now_ns() < until) __builtin_ia32_pause();
    pthread_mutex_unlock(&g_input_lock);
    return NULL;
}

static void test_extract_resilience(void) {
    const u64 ms = 1000000ull, tick = 33333333ull;
    g_extract = (typeof(g_extract)){0};
    g_late_extract = 2;
    g_guest_timing = 1;
    g_native_look_ok = 1;
    g_last_look_ms = now_ms();
    test_cap = 0;
    panel_open = 0;
    cnt_take(&c_extract_skip_lock);
    cnt_take(&c_extract_skip_prod);
    cnt_take(&c_extract_skip_hist);
    cnt_take(&c_extract_matched);

    // 1. Brief cross-thread contention on g_input_lock must NOT drop d1_flip_submitted()
    //    or skip extract_begin() with skip_lock.
    _Atomic int held = 0;
    pthread_t th;
    assert(pthread_create(&th, NULL, brief_input_lock_holder, &held) == 0);
    while (!atomic_load_explicit(&held, memory_order_acquire)) sched_yield();
    tl_in_world_flip = 1;
    tl_world_gate = (WorldGate){.packet = 401, .record = 500, .end = 1000};
    u64 stamp = now_ns();
    d1_flip_submitted(500 + 0x30, stamp);
    assert(pthread_join(th, NULL) == 0);
    assert(tl_world_gate.gnm_ns == stamp && g_producer.gnm_ns == stamp);
    tl_in_world_flip = 0;
    tl_world_gate = (WorldGate){0};

    held = 0;
    assert(pthread_create(&th, NULL, brief_input_lock_holder, &held) == 0);
    while (!atomic_load_explicit(&held, memory_order_acquire)) sched_yield();
    extract_begin(402, tick);
    assert(pthread_join(th, NULL) == 0);
    assert(cnt_take(&c_extract_skip_lock) == 0 && g_extract.building == 402);

    // 2. Train 2 matched mode-2 frames, then inject an isolated 1-frame transient prod mismatch.
    //    EWMA cadence must be preserved so the next frame STILL has positive extract_slack()
    //    instead of triggering 2-3 consecutive skip_hist frames.
    g_extract = (typeof(g_extract)){0};
    u64 base = now_ns();
    for (int i = 0; i < 2; i++) {
        u64 gnm = base + (u64)i * 10 * ms;
        u64 pkt = 410 + (u64)i;
        g_producer = (typeof(g_producer)){.gnm_ns = gnm, .addr = 11, .value = (u32)(60 + i)};
        g_prior_gate = (WorldGate){.gnm_ns = gnm, .end = gnm - 100};
        g_world_y6_end = gnm + 100;
        extract_packet(pkt, gnm + 2 * ms, 1 * ms);
        overlap_ready(pkt, gnm + 3 * ms, gnm + 10 * ms, 7 * ms, (u32)(60 + i));
    }
    assert(cnt_take(&c_extract_matched) == 2 && g_extract.ema_interval == 10 * ms);

    // Isolated transient prod mismatch (wrong target): must count skip_prod, yet preserve slack!
    u64 gnm2 = base + 20 * ms;
    g_producer = (typeof(g_producer)){.gnm_ns = gnm2, .addr = 11, .value = 62};
    g_prior_gate = (WorldGate){.gnm_ns = gnm2, .end = gnm2 - 100};
    g_world_y6_end = gnm2 + 100;
    extract_packet(412, gnm2 + 2 * ms, 1 * ms);
    overlap_ready(412, gnm2 + 3 * ms, gnm2 + 10 * ms, 7 * ms, 999);
    assert(cnt_take(&c_extract_skip_prod) == 1);
    u64 iv = 0;
    assert(extract_slack(tick, &iv) > 0 && iv == 10 * ms);
    assert(g_extract.miss_streak == 1);

    // 3rd consecutive prod mismatch clears EWMA safely.
    for (int m = 0; m < 2; m++) {
        u64 gm = base + (u64)(30 + m * 10) * ms;
        extract_packet(413 + (u64)m, gm + 2 * ms, 1 * ms);
        overlap_ready(413 + (u64)m, gm + 3 * ms, gm + 10 * ms, 7 * ms, 999);
    }
    assert(g_extract.ema_interval == 0 && g_extract.miss_streak == 0);

    // 3. Slew-limiting caps single-frame Phase 2 hold jump to <= 1.5 ms while staying inside reserve.
    g_extract = (typeof(g_extract)){
        .prev = {.ready = base, .service = 8 * ms, .asleep = 6 * ms, .work = 1 * ms, .interval = 12 * ms, .production = 3 * ms},
        .last = {.ready = base + 12 * ms, .service = 8 * ms, .asleep = 6 * ms, .work = 1 * ms, .interval = 12 * ms, .production = 3 * ms},
        .ema_interval = 12 * ms,
        .ema_production = 3 * ms,
        .ema_ready = base + 12 * ms,
        .last_hold_ns = 2 * ms,
    };
    // Raw slack = 9 ms -> target_hold = 6 ms, but slew cap limits it to 2 + 1.5 = 3.5 ms.
    // Call extract_overlap at base + 12 ms + 4 ms (already past 3.5 ms slew-capped deadline):
    // must return immediately without sleeping!
    u64 t_check = base + 12 * ms + 4 * ms;
    assert(extract_overlap(420, t_check, tick) == t_check);

    g_extract = (typeof(g_extract)){0};
    g_late_extract = 0;
}
#endif

static void put_image(u64 va, const void* bytes, u32 n) {
    for (u64 page = (EB + va) & ~0xfffull; page < EB + va + n; page += 0x1000) {
        void* p = mmap((void*)page, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
        assert(p == (void*)page || errno == EEXIST);
    }
    memcpy((void*)(EB + va), bytes, n);
}

#define COUNT(a) (sizeof(a) / sizeof *(a))
static void put_sites(const InterpSite* s, unsigned n) {
    for (unsigned i = 0; i < n; i++) put_image(s[i].va, s[i].pinned, s[i].len);
}
static unsigned hooked(const InterpSite* s, unsigned n) {
    unsigned h = 0;
    for (unsigned i = 0; i < n; i++) h += memcmp((const void*)(EB + s[i].va), s[i].pinned, s[i].len) != 0;
    return h;
}

// Boot on a synthetic image. The optional hooks are written only when their switch is on.
static void boot(void) {
    static const u8 packet_load[] = {0x48, 0x8B, 0x05, 0x1E, 0x87, 0xEF, 0x01};
    static const u8 dcb_lea[] = {0x49, 0x8D, 0x74, 0x24, 0x30};
    put_sites(k_sites, COUNT(k_sites));
    put_sites(&k_pose_owner, 1);
    put_sites(&k_emitter, 1);
    put_sites(k_light_sites, COUNT(k_light_sites));
    put_sites(&k_wind_gust, 1);
    put_sites(&k_obs_post, 1);
    put_sites(&k_cui_x4, 1);
    put_sites(&k_hud_enemy, 1);
    put_sites(k_flip_sites, COUNT(k_flip_sites));
    put_sites(k_extract_sites, COUNT(k_extract_sites));
    put_sites(k_gate_sites, COUNT(k_gate_sites));
    put_image(0x7EB4C3, packet_load, sizeof packet_load);
    put_image(0x7DD40A, dcb_lea, sizeof dcb_lea);
    put_image(GATE_RETURN - 10, gate_loop, sizeof gate_loop);
    put_image(GATE_LABEL, "", 1);
    g_tracked_n = 0;
    put_image(0x74BB24, "", 9);
    put_image(0xACBB04, "", 8);
    put_image(0xECD1DF - EB, "", 5);  // the backdrop tick call
    put_image(VA_CLOTH_MT_DT, k_cloth_mt_dt_orig, sizeof k_cloth_mt_dt_orig);
    put_sites(&k_world_controller, 1);
    put_sites(k_cloth_interp_sites, COUNT(k_cloth_interp_sites));
    assert(d1_interp_boot() && g_phase2_fp_ok && hooked(k_sites, INTERP_CORE_SITES) == INTERP_CORE_SITES);
    int expect_wc = !getenv("D1_NO_WC_GATE");
    assert(g_wc_gate_ok == expect_wc && hooked(&k_world_controller, 1) == (unsigned)expect_wc &&
           tracked(EB + k_world_controller.va) == expect_wc);
    assert(hooked(k_light_sites, COUNT(k_light_sites)) == COUNT(k_light_sites));
    assert(hooked(&k_wind_gust, 1) == 1);
    assert(memcmp((const void*)(EB + VA_CLOTH_MT_DT), k_cloth_mt_dt_patch, sizeof k_cloth_mt_dt_patch) == 0 &&
           tracked(EB + VA_CLOTH_MT_DT));
    assert(g_cloth_interp_ok && hooked(k_cloth_interp_sites, COUNT(k_cloth_interp_sites)) == COUNT(k_cloth_interp_sites));
    // The gate's sleep call is redirected, and its page noted for sealing, only when the gate is hooked.
    const u8* call = (const u8*)(EB + GATE_RETURN - 5);
    int redirected = memcmp(call, gate_loop + 5, 5) != 0;
    assert(redirected == g_gate_enabled && tracked((u64)call) == g_gate_enabled);
}

static void test_hooks_off(void) {
    unsetenv("D1_LATE_EXTRACT");
    unsetenv("D1_SUBMIT_WAKE");
    unsetenv("D1_MOUSE_REFRESH");
    unsetenv("D1_NO_WC_GATE");
    setenv("D1_LATE_LATCH_3P", "0", 1);
    setenv("D1_HUD_PROJ_SYNC", "0", 1);
    g_mapped = 1;
    boot();
    assert(!g_mouse_refresh && !g_late_extract && !g_gate_wake && !g_guest_timing);
    assert(!g_late_latch_3p_on && !g_obs_pivot_ok && !hooked(&k_obs_post, 1));
    assert(!g_hud_proj_sync && !hooked(&k_cui_x4, 1) && !hooked(&k_hud_enemy, 1));
    assert(!hooked(k_flip_sites, COUNT(k_flip_sites)) && !hooked(k_extract_sites, COUNT(k_extract_sites)) &&
           !hooked(k_gate_sites, COUNT(k_gate_sites)));
    unsetenv("D1_LATE_LATCH_3P");
    unsetenv("D1_HUD_PROJ_SYNC");
    setenv("D1_NO_WC_GATE", "1", 1);
    boot();
    unsetenv("D1_NO_WC_GATE");
    setenv("D1_SUBMIT_WAKE", "1", 1);
    boot();
    assert(g_late_latch_3p_on && g_obs_pivot_ok && hooked(&k_obs_post, 1) == 1);
    assert(g_hud_proj_sync && hooked(&k_cui_x4, 1) == 1 && hooked(&k_hud_enemy, 1) == 1);
    assert(g_gate_wake && hooked(k_gate_sites, COUNT(k_gate_sites)) == COUNT(k_gate_sites));
    assert(!hooked(k_flip_sites, COUNT(k_flip_sites)) && !hooked(k_extract_sites, COUNT(k_extract_sites)));
    unsetenv("D1_SUBMIT_WAKE");
    setenv("D1_LATE_EXTRACT", "2", 1);
    boot();
    assert(g_late_latch_3p_on && g_obs_pivot_ok && hooked(&k_obs_post, 1) == 1);
    assert(g_hud_proj_sync && hooked(&k_cui_x4, 1) == 1 && hooked(&k_hud_enemy, 1) == 1);
    assert(g_late_extract == 2 && !g_gate_wake && hooked(k_extract_sites, COUNT(k_extract_sites)) == COUNT(k_extract_sites));
    unsetenv("D1_LATE_EXTRACT");
    g_mapped = 0;
    g_late_extract = 0;
}

int main(void) {
#ifdef __linux__
    test_hooks_off();
#endif
    g_guest_timing = 1;
#ifdef __linux__
    test_late_extract_mode();
#endif
    test_motion();
    test_view();
    alarm(30);
    test_capped_refresh();
    test_flip_tracking();
#ifdef __linux__
    test_gate();
    test_extract_wait_budget();
    g_extract_max_wait_ns = 200000000;  // the notifier threads below need time to be scheduled
    test_extract_budget();
    test_extract_overlap();
    test_capped_extract_and_gate_overlap();
    test_extract_x2_pipeline();
    test_extract_resilience();
#endif
    puts("input_latency_test: PASS");
    return 0;
}
