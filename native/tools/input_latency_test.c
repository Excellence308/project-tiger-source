// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic late-view, guest queue, host flip and present samples. No guest image or GPU.
#include "../src/d1interp.c"
#include "../src/d1mouse.c"
#include <assert.h>
#include <errno.h>
#include <unistd.h>

// Simulate a failed consumer startup and retry without opening a window.
static int creates, detaches;
static int test_create(pthread_t* thread, const pthread_attr_t* attr, void* (*entry)(void*), void* arg) {
    if (!creates++) return EAGAIN;
    *thread = pthread_self();
    return 0;
}
static int test_detach(pthread_t thread) {
    assert(pthread_equal(thread, pthread_self()));
    detaches++;
    return 0;
}
#define pthread_create test_create
#define pthread_detach test_detach
#include "../src/hle_gpu.c"
#undef pthread_create
#undef pthread_detach

D1Settings g_set = {.mouse = 1, .look_sens = 1, .ads_mult = 1};
void d1_kbm_get(D1KbmGameplayState* out) { memset(out, 0, sizeof *out); }
static int test_cap, panel_open;
int d1_rate_current(void) { return test_cap; }
int d1_ui_open(void) { return panel_open; }
int d1_render_cap(void) { return test_cap; }
static u64 submitted, waited, test_flush_tv;
static int test_pending, test_flushes, test_label_writes;
u64 d1_render_frame(FrameWork* work) { work->draws = 1; return submitted; }
void d1_render_wait_done(u64 tv) {
    assert(tv && tv == submitted && !pthread_mutex_trylock(&vo.m));
    assert(vo.qh != vo.qt && vo.q[vo.qh].submitted == tv);
    assert(vo.st.flip_pending_num && vo.labels[vo.q[vo.qh].idx]);
    waited = tv;
    pthread_mutex_unlock(&vo.m);
}
u64 d1_render_flush_async(void) { return test_flush_tv; }
int d1_render_label_write(u64 addr, const void* src, u64 len) {
    (void)addr; (void)src; (void)len;
    test_label_writes++;
    test_pending = 1;
    return 1;
}
int d1_render_has_pending(void) { return test_pending; }
void d1_render_flush_why(int why) { if (why == 2) { test_flushes++; test_pending = 0; } }
void d1_capture_frame_boundary(u32 idx) { (void)idx; }
int d1_capture_active(void) { return 0; }
void d1_capture_begin_stream(const u32* cb, u64 n, int kind, int depth) { (void)cb; (void)n; (void)kind; (void)depth; }
void d1_capture_packet(int kind, u32 op, const u32* b, u32 n) { (void)kind; (void)op; (void)b; (void)n; }
void d1_draw_note_stream(u64 addr, u64 bytes) { (void)addr; (void)bytes; }
void d1_render_batch_begin(void) {}
void d1_render_batch_end(void) {}
int d1_draw_has_waiters(void) { return 0; }
void d1_render_batch_yield(void) {}
void d1_render_draw(const u32* ctx, const u32* sh, const u32* uc, const void* di) { (void)ctx; (void)sh; (void)uc; (void)di; }
int d1_render_dma(u64 dst, u64 src, u64 n, int fill, u32 val) { (void)dst; (void)src; (void)n; (void)fill; (void)val; return 0; }
void d1_render_dma_read(u64 a, void* out, u64 len) { (void)a; (void)out; (void)len; }
int d1_render_dma_overlap(u64 a, u64 len) { (void)a; (void)len; return 0; }
int d1_draw_ce_dump(u64 addr, const void* src, u64 len) { (void)addr; (void)src; (void)len; return 0; }
int d1_render_ce_dump(u64 addr, const void* src, u64 len) { (void)addr; (void)src; (void)len; return 0; }
int d1_render_cp_write(u64 addr, const void* src, u64 len) { (void)addr; (void)src; (void)len; return 0; }
void d1_render_dispatch(const u32* sh, u32 x, u32 y, u32 z, int indirect) { (void)sh; (void)x; (void)y; (void)z; (void)indirect; }
void d1_render_tex_census(const u32* sh) { (void)sh; }
void d1_render_bump_code_epoch_range(u64 addr, u64 len) { (void)addr; (void)len; }
int g_verbose, d1_draw_ndma, d1_render_enabled_flag = 1;
void d1_log(const char* fmt, ...) { (void)fmt; }
static u64 event_ns;
void d1_eq_trigger(u64 id, s16 filter, u64 data, int display) {
    assert(id == 0x40 && filter == FILTER_GRAPHICS && data == id && !display);
    event_ns = now_ns();
}
_Atomic u64 d1_valid_bitmap[D1_GPU_PAGES / 64];
int d1_mem_valid(u64 addr, u64 len) { return addr && len; }

static void* notify_gate(void* arg) {
    while (!atomic_load(&g_gate_waiters)) sched_yield();
    d1_submit_irq(0, 0); // The interrupt can precede the label.
    nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
    __atomic_store_n((u32*)arg, 0, __ATOMIC_RELEASE);
    // Holding the timing lock must not delay a recheck.
    pthread_mutex_lock(&g_input_lock);
    d1_submit_irq(1, now_ns());
    pthread_mutex_unlock(&g_input_lock);
    return NULL;
}

static void test_gate(void) {
    u32 queue[64] = {0}, label = UINT32_MAX;
    u64 caller = EB + GATE_RETURN, q = (u64)queue, l = (u64)&label;
    g_gate_wake = 1;
    gate_begin(11, &q, &l);
    assert(!d1_submit_sleep(caller + 1, 300));
    // The label immediately before zero must block, even across wrap.
    u64 start = now_ns();
    assert(d1_submit_sleep(caller, 300));
    assert(now_ns() - start >= 300000);
    assert(tl_gate.timing.sleeps == 1 && !tl_gate.timing.prechecks && !tl_gate.timing.wakes);
    pthread_t worker;
    assert(!pthread_create(&worker, NULL, notify_gate, &label));
    assert(d1_submit_sleep(caller, 1000000));
    assert(!pthread_join(worker, NULL));
    assert(tl_gate.timing.wakes == 1 && !atomic_load(&g_gate_waiters) && !label);
    // Already satisfied while the guest was helping. No IRQ is needed.
    queue[0xBC / 4] = UINT32_MAX;
    gate_begin(12, &q, &l);
    assert(d1_submit_sleep(caller, 300) && tl_gate.timing.prechecks == 1);
    g_gate_wake = 0;
    start = now_ns();
    assert(d1_submit_sleep(caller, 300) && now_ns() - start >= 300000);
    assert(tl_gate.timing.prechecks == 1 && tl_gate.timing.sleeps == 2);

    // A world flip without mouse motion can produce the next wait. An
    // unrelated flip, stale IRQ or unrelated EOP cannot take its place.
    tl_in_world_flip = 1;
    tl_world_gate = (WorldGate){11, now_ns()};
    tl_world_gate.end = now_ns();
    input_exchange(&g_submit_input, 11 + 0x30, (InputTiming){.extract_tick = 42});
    assert(!d1_input_take_flip(13 + 0x30).gnm_ns);
    FlipTiming src = d1_input_take_flip(11 + 0x30);
    assert(src.gnm_ns && !src.input.view_ns && src.input.extract_tick == 42);
    g_prior_gate = tl_world_gate;
    tl_in_world_flip = 0;
    tl_world_gate = (WorldGate){0};
    g_world_y6_end = now_ns();
    InputTiming t = {.motion_ns = 1, .view_ns = 2, .prior_y6_ns = g_world_y6_end};
    u64 first = now_ns();
    d1_submit_eop(src.gnm_ns, (u64)&label, UINT32_MAX);
    d1_submit_eop(src.gnm_ns, (u64)queue, UINT32_MAX);
    d1_submit_eop(src.gnm_ns - 1, (u64)&label, 0);
    pthread_mutex_lock(&g_input_lock);
    d1_submit_drained(src.gnm_ns, first, 1);
    pthread_mutex_unlock(&g_input_lock);
    assert(!g_producer.time.flushed_ns);
    d1_submit_drained(src.gnm_ns, first, 1);
    input_exchange(&g_submit_input, 12 + 0x30, t);
    input_mark(&g_submit_input, 12 + 0x30, GUEST_DEQUEUE);
    // Enqueue then emulate a retired timeline event on the IRQ worker.
    // A later command buffer may be current when this one is delivered.
    g_iq_started = 1;
    tl_submit.gnm_ns = src.gnm_ns;
    irq_after(5, 0x40, tl_submit.gnm_ns);
    assert(g_iqt == 1 && g_iq[0].tv == 5 && g_iq[0].gnm_ns == src.gnm_ns && tl_submit.irqs == 1);
    tl_submit = (typeof(tl_submit)){0};
    irq_now(g_iq[0].id, g_iq[0].gnm_ns);
    g_iqh++;
    d1_submit_irq(src.gnm_ns - 1, 1);
    input_mark(&g_submit_input, 12 + 0x30, GUEST_READY);
    t = d1_input_take_flip(12 + 0x30).input;
    GateProducer p = t.gate.producer;
    assert(p.gnm_ns == src.gnm_ns && p.first_ns == first && p.eop_ns >= first);
    assert(p.flushed_ns >= p.eop_ns && p.flushed_ns <= t.guest_ns[GUEST_DEQUEUE]);
    assert(p.dispatch_ns >= t.guest_ns[GUEST_DEQUEUE] && p.dispatch_ns <= event_ns && p.irq_ns >= event_ns);
    assert(p.irq_ns <= t.guest_ns[GUEST_READY]);

    // Multiple IRQs make the delivery ambiguous. A mismatched target
    // drops the entire producer, even if the address is the same.
    d1_submit_drained(src.gnm_ns, first, 2);
    input_exchange(&g_submit_input, 12 + 0x30, t);
    input_mark(&g_submit_input, 12 + 0x30, GUEST_READY);
    t = d1_input_take_flip(12 + 0x30).input;
    assert(t.gate.producer.eop_ns && !t.gate.producer.irq_ns);
    input_exchange(&g_submit_input, 12 + 0x30, t);
    input_mark(&g_submit_input, 12 + 0x30, GUEST_DEQUEUE);
    d1_submit_eop(src.gnm_ns, (u64)&label, 0);
    input_mark(&g_submit_input, 12 + 0x30, GUEST_READY);
    assert(!d1_input_take_flip(12 + 0x30).input.gate.producer.eop_ns);
    // Replaced queue, changed target or retired label while job helping.
    g_gate_wake = 1;
    gate_begin(13, &q, &l);
    q = 0;
    assert(d1_submit_sleep(caller, 300));
    q = (u64)queue;
    queue[0xBC / 4] = 1;
    assert(d1_submit_sleep(caller, 300));
    queue[0xBC / 4] = UINT32_MAX;
    l = 0;
    assert(d1_submit_sleep(caller, 300));
    assert(tl_gate.timing.sleep_ns >= 900000 && !tl_gate.timing.prechecks);
    gate_begin(14, &q, &l);
    assert(!d1_submit_sleep(caller, 300));
}

static MouseTiming pending(float* yaw, float* pitch, int* active) {
    float fy, fp;
    return d1_mouse_pending_angles(yaw, pitch, &fy, &fp, active);
}

static void test_motion(void) {
    float yaw, pitch;
    int active;
    g_native_look_ok = 1;
    g_last_look_ms = now_ms();
    d1_mouse_add(0, 0);
    d1_mouse_add(NAN, 1);
    assert(!pending(&yaw, &pitch, &active).yaw_ns && active && !yaw && !pitch);
    u64 start = now_ns();
    d1_mouse_add(2, 0);
    d1_mouse_add(0, 3);
    MouseTiming t = pending(&yaw, &pitch, &active);
    assert(start <= t.yaw_ns && t.yaw_ns <= t.pitch_ns && t.pitch_ns <= now_ns());
    assert(yaw == -2 * k_rad_per_count && pitch == -3 * k_rad_per_count);
    d1_mouse_add(-2, 0);
    assert(!pending(&yaw, &pitch, &active).yaw_ns && !yaw);
    d1_mouse_reset_timing();
    assert(!pending(&yaw, &pitch, &active).pitch_ns && pitch == -3 * k_rad_per_count);
    clear_motion();

    // A new axis can be pending while the other is still in flight.
    g_in_flight_pitch = 0.25f;
    g_flight_time.pitch_ns = t.pitch_ns;
    d1_mouse_add(1, 0);
    MouseTiming next = pending(&yaw, &pitch, &active);
    assert(next.yaw_ns >= t.pitch_ns && next.pitch_ns == t.pitch_ns);
    d1_mouse_latch_tick(NULL, &pitch, 0);
    assert(pitch == 0.25f && !pending(&yaw, &pitch, &active).pitch_ns);
    // Even if the new raw counts are valid, an ADS correction or focus
    // transition cannot be applied retroactively to an extracted view.
    next = pending(&yaw, &pitch, &active);
    update_zoom_estimate(0.5f, 0.25f);
    d1_mouse_add(1, 0);
    assert(!d1_mouse_refresh_angles(&next, &yaw, &pitch) && yaw == -k_rad_per_count);
    next = pending(&yaw, &pitch, &active);
    d1_mouse_add(2, 4);
    assert(d1_mouse_refresh_angles(&next, &yaw, &pitch));
    assert(yaw == -2 * k_rad_per_count && pitch == -k_rad_per_count);
    d1_mouse_reset_timing();
    d1_mouse_add(1, 1);
    assert(!d1_mouse_refresh_angles(&next, &yaw, &pitch) && pitch == -k_rad_per_count);
    update_zoom_estimate(1, 1);
    g_last_look_ms = now_ms() - 150;
    assert(!pending(&yaw, &pitch, &active).yaw_ns && !active);
    clear_motion();
}

static void test_view(void) {
    CamPose out = {.fwd = {1}, .up = {0, 0, 1}};
    tl_blend = out;
    rotate_cam_late(&tl_blend, 0.25f, 0);
    tl_out[0] = (u64)out.pos;
    tl_out[1] = (u64)out.fwd;
    tl_out[2] = (u64)out.up;
    tl_late_motion = now_ns();
    tl_view_input.extract_tick = 37;
    tl_serve = 1;
    // Outside build_view scope: neither camera output nor timing is touched.
    tl_in_build_view = 0;
    tl_rebuilding = 1;
    on_getter_after();
    assert(!tl_view_input.view_ns && out.fwd[1] == 0.0f);
    // Inside build_view scope, ordinary first view (not rebuilding): writes pose, no late-latch timing.
    tl_in_build_view = 1;
    tl_rebuilding = 0;
    on_getter_after();
    assert(!tl_view_input.view_ns && out.fwd[1] == tl_blend.fwd[1]);
    // Inside build_view scope, rebuilding MAIN_VIEW: writes pose and stamps timing.
    out = (CamPose){.fwd = {1}, .up = {0, 0, 1}};
    tl_rebuilding = 1;
    on_getter_after();
    assert(tl_view_input.motion_ns == tl_late_motion && tl_view_input.view_ns >= tl_late_motion);
    assert(tl_view_input.extract_tick == 37);
    assert(out.fwd[1] == tl_blend.fwd[1]);
    tl_in_build_view = 0;
    tl_rebuilding = 0;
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
    tl_late_motion = 0;
    tl_view_input = (InputTiming){0};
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
    assert(tl_have_late && !tl_serve && !tl_late_motion);
    d1_mouse_add(5, 0); // first motion after an idle extract
    assert(prepare_world_view() && !prepare_world_view());
    assert(fabsf(tl_blend.fwd[1] - sinf(-5 * k_rad_per_count)) < 1e-6f);
    assert(!tl_view_input.view_ns && tl_late_motion == g_pending_time.yaw_ns);
    CamPose out = {.fwd = {1}, .up = {0, 0, 1}};
    tl_out[0] = (u64)out.pos;
    tl_out[1] = (u64)out.fwd;
    tl_out[2] = (u64)out.up;
    tl_in_build_view = 1;
    tl_rebuilding = 1;
    on_getter_after();
    tl_rebuilding = 0;
    tl_in_build_view = 0;
    assert(out.fwd[1] == tl_blend.fwd[1] && tl_view_input.motion_ns == g_pending_time.yaw_ns);
    PoseSample pose;
    FpFrame stored;
    assert(pose_sample(42, 1, &pose, &stored) && pose.tick == 7 && pose.alpha == 0.5f);
    assert(fp.view[3] == 1 && !memcmp(&fp, &stored, sizeof fp));

    // A reversal between reads cancels the original rotation completely.
    begin_view();
    d1_mouse_add(-5, 0);
    assert(!prepare_world_view() && !tl_late_motion && !tl_serve);
    test_cap = 240;
    g_in_flight_pitch = 0.125f;
    g_flight_time.pitch_ns = now_ns();
    d1_mouse_add(2, 0);
    begin_view();
    d1_mouse_add(3, 0);
    assert(prepare_world_view() && tl_late_motion == g_pending_time.yaw_ns);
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

// Model two completed split packets and an overlapping third. No motion
// timestamps are needed to train the scheduler.
static void extract_packet(u64 packet, u64 x6, u64 work) {
    g_extract.building = packet;
    g_extract.x2 = x6 - 2 * work;
    extract_mark(packet, GUEST_X5_END, x6 - work);
    extract_mark(packet, GUEST_X6, x6);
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
    extract_packet(5, 500, 8);
    extract_mark(6, GUEST_X6, 510); // no X5 or ready marker
    assert(!g_extract.rendering && !g_extract.last.ready);
    g_late_extract = 1;
    extract_packet(7, 700, 10);
    input_packet_new(8);
    assert(g_extract.rendering == 7);
    input_packet_new(7);
    extract_finish(7, 790, 60);
    assert(!g_extract.rendering && !g_extract.last.ready);
    g_extract.building = 8;
    g_extract.x2 = 800;
    input_packet_new(8);
    extract_mark(8, GUEST_X5_END, 810);
    extract_mark(8, GUEST_X6, 820);
    assert(!g_extract.rendering && !g_extract.building);
    g_late_extract = 0;
}

static void* extract_notify(void* arg) {
    for (;;) {
        pthread_mutex_lock(&g_input_lock);
        int waiting = g_extract.waiting;
        pthread_mutex_unlock(&g_input_lock);
        if (waiting) break;
        sched_yield();
    }
    d1_submit_irq(0, 0); // cannot manufacture guest readiness
    tl_in_world_flip = 1;
    tl_world_gate = (WorldGate){.packet = 3, .record = 101, .end = now_ns()};
    tl_gate.record = 101;
    input_mark(&g_submit_input, 102 + 0x30, GUEST_READY);
    d1_mouse_add(3, 0);
    input_mark(&g_submit_input, 101 + 0x30, GUEST_READY);
    return NULL;
}

static void test_extract_wait(void) {
    g_late_extract = 1;
    g_last_look_ms = now_ms();
    g_native_look_ok = 1;
    clear_motion();
    const u64 second = 1000000000;
    u64 start = now_ns();
    g_extract = (typeof(g_extract)){
        .rendering = 3, .x6 = start, .work = 10,
        .last = {start - 10, second / 2, second / 3, 10},
        .prev = {start - second / 2, second / 2, second / 3, 10},
    };
    test_cap = 60;
    extract_begin(4, second);
    test_cap = 240;
    extract_begin(4, second);
    test_cap = 0;
    tl_in_world_flip = 1;
    extract_begin(4, second);
    tl_in_world_flip = 0;
    tl_gate.record = 100;
    extract_begin(4, second);
    tl_gate.record = 0;
    pthread_mutex_lock(&g_input_lock);
    extract_begin(4, second);
    pthread_mutex_unlock(&g_input_lock);
    assert(!c_extract_waits && !g_extract.building);

    pthread_t worker;
    assert(!pthread_create(&worker, NULL, extract_notify, NULL));
    extract_begin(4, second);
    assert(!pthread_join(worker, NULL));
    assert(c_extract_waits == 1 && c_extract_ready == 1 && !g_extract.waiting);
    assert(!g_extract.rendering && g_extract.building == 4);
    float yaw, pitch;
    int active;
    MouseTiming t = pending(&yaw, &pitch, &active);
    assert(active && yaw == -3 * k_rad_per_count && t.yaw_ns >= start && t.yaw_ns <= g_extract.x2);
    clear_motion();

    // No ready callback at all. One bounded wait, then progress with
    // whatever input is available, even if the guest needs this worker.
    start = now_ns();
    g_extract = (typeof(g_extract)){
        .rendering = 5, .x6 = start, .work = 10,
        .last = {start - 10, second / 2, 1000000, 10},
        .prev = {start - second / 2, second / 2, 1000000, 10},
    };
    g_last_look_ms = now_ms();
    extract_begin(6, second);
    assert(c_extract_waits == 2 && c_extract_ready == 1 && !g_extract.waiting);
    assert(g_extract.x2 >= start + 1000000 && g_extract.building == 6);
    g_late_extract = 0;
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
    tl_gate.timing.sleep_ns = asleep;
    input_mark(&g_submit_input, 101 + 0x30, GUEST_READY);
    tl_gate = (typeof(tl_gate)){0};
    tl_in_world_flip = 0;
    tl_world_gate = (WorldGate){0};
}

static void* overlap_notify(void* arg) {
    for (;;) {
        pthread_mutex_lock(&g_input_lock);
        int waiting = g_extract.waiting;
        pthread_mutex_unlock(&g_input_lock);
        if (waiting) break;
        sched_yield();
    }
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
        g_producer = (typeof(g_producer)){.time.gnm_ns = gnm, .addr = 11, .value = 42};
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
    g_producer.time.gnm_ns = prior;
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
    assert(g_pending_time.yaw_ns >= start && g_pending_time.yaw_ns <= g_extract.x2);
    begin_view();
    assert(prepare_world_view() && tl_late_motion == g_pending_time.yaw_ns);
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

static void test_video_start(void) {
    assert(video_submit_status() == GNM_FLIP_REQUEST_FAILED);
    assert(video_start(NULL) == EAGAIN && !detaches);
    assert(video_submit_status() == GNM_FLIP_REQUEST_FAILED);
    assert(!video_start(NULL) && !video_submit_status());
    assert(!video_start(NULL) && creates == 2 && detaches == 1);
}

static void test_queues(void) {
    InputTiming none = {0}, a = {10, 30}, b = {20, 40};
    a.extract_tick = 6;
    b.extract_tick = 7;
    a.newer_views = UINT32_MAX;  // view serial wraps through zero
    g_pkt_next = 0;
    input_exchange(&g_view_input, 1, a);
    input_exchange(&g_view_input, 2, b);
    input_mark(&g_view_input, 2, GUEST_X5_END);
    g_prior_gate = (WorldGate){1, 1, now_ns()};
    g_world_y6_end = now_ns();
    input_mark(&g_view_input, 2, GUEST_X6);
    input_mark(&g_view_input, 1, GUEST_Y6);
    // Both packets are ready before either is submitted. An unrelated flip
    // and a non-flipping queue record must not consume either timestamp.
    input_queue_record(300, 1);
    tl_world_flip = input_exchange(&g_view_input, 1, none);
    input_queue_record(400, 0);
    input_queue_record(100, 1);
    tl_world_flip = input_exchange(&g_view_input, 2, none);
    input_queue_record(200, 1);
    input_mark(&g_submit_input, 100 + 0x30, GUEST_DEQUEUE);
    input_mark(&g_submit_input, 100 + 0x30, GUEST_READY);
    assert(!d1_input_take_flip(300 + 0x30).input.view_ns);
    assert(!d1_input_take_flip(400 + 0x30).input.view_ns);
    Work second = {.flip = d1_input_take_flip(200 + 0x30)};
    Work first = {.flip = d1_input_take_flip(100 + 0x30)};
    assert(!d1_input_take_flip(100 + 0x30).input.view_ns);
    queue_flip(0, 0, first.flip, 0);
    queue_flip(1, 0, second.flip, 0);
    assert(vo.qt == 2 && vo.q[0].work.draws == 1);
    assert(vo.q[0].work.flip.input.motion_ns == 10 && vo.q[0].work.flip.input.view_ns == 30);
    assert(vo.q[1].work.flip.input.motion_ns == 20 && vo.q[1].work.flip.input.view_ns == 40);
    const InputTiming* f = &vo.q[0].work.flip.input;
    const InputTiming* s = &vo.q[1].work.flip.input;
    assert(f->extract_tick == 6 && s->extract_tick == 7);
    assert(f->newer_views == 1 && !s->newer_views);
    assert(!f->guest_ns[GUEST_X6] && !s->guest_ns[GUEST_Y6] && !s->guest_ns[GUEST_READY]);
    assert(s->guest_ns[GUEST_X5_END] && s->guest_ns[GUEST_X5_END] <= s->prior_y6_ns);
    assert(s->prior_y6_ns == g_world_y6_end && s->prior_y6_ns <= s->guest_ns[GUEST_X6]);
    assert(s->has_prior_gate && s->prior_gate_ns == g_prior_gate.end - s->guest_ns[GUEST_X5_END]);
    assert(f->guest_ns[GUEST_Y6] && f->guest_ns[GUEST_Y6] <= f->guest_ns[GUEST_RECORD]);
    assert(f->guest_ns[GUEST_RECORD] <= f->guest_ns[GUEST_DEQUEUE]);
    assert(f->guest_ns[GUEST_DEQUEUE] <= f->guest_ns[GUEST_READY]);

    queue_flip(0, 0, first.flip, 0);
    queue_flip(0, 0, first.flip, 0);
    queue_flip(2, 0, second.flip, 0);
    pthread_mutex_lock(&vo.m);
    assert(dequeue_flip().idx == 0 && vo.labels[0] && vo.queued[0] == 2);
    assert(dequeue_flip().idx == 1 && vo.labels[0] && vo.labels[1]);
    assert(dequeue_flip().idx == 0 && vo.labels[0] && !vo.labels[1]);
    assert(dequeue_flip().idx == 0 && vo.labels[0] && !vo.queued[0]);
    assert(dequeue_flip().idx == 2 && !vo.labels[0] && vo.labels[2]);
    pthread_mutex_unlock(&vo.m);

    // A real timeline starts at one. No pending count or label is released
    // during the wait. Zero denotes already completed synchronous work.
    submitted = 1;
    queue_flip(3, 0, first.flip, 0);
    finish_flip(vo.q[vo.qh].submitted);
    assert(waited == 1 && !vo.st.flip_pending_num && !vo.labels[2] && vo.labels[3]);
    submitted = waited = 0;
    queue_flip(4, 0, second.flip, 0);
    finish_flip(vo.q[vo.qh].submitted);
    assert(!waited && !vo.st.flip_pending_num && !vo.labels[3] && vo.labels[4]);

    // A tick alone survives both handoffs without manufacturing a mouse
    // sample, guest stage or a GNM timestamp that could enable pacing.
    InputTiming idle = {.extract_tick = 8};
    input_exchange(&g_view_input, 1, idle);
    input_mark(&g_view_input, 1, GUEST_X5_END);
    tl_world_flip = input_exchange(&g_view_input, 1, none);
    input_queue_record(100, 1);
    input_mark(&g_submit_input, 100 + 0x30, GUEST_READY);
    FlipTiming tagged = d1_input_take_flip(100 + 0x30);
    assert(tagged.input.extract_tick == 8 && !tagged.input.motion_ns && !tagged.input.view_ns);
    assert(!tagged.input.guest_ns[GUEST_X5_END] && !tagged.input.guest_ns[GUEST_READY] && !tagged.gnm_ns);
    assert(!d1_input_take_flip(100 + 0x30).input.extract_tick);
    input_exchange(&g_view_input, 1, idle);
    input_packet_new(1);
    assert(!input_exchange(&g_view_input, 1, none).extract_tick);

    // Recycled packet or command record, abandoned frame and history wrap.
    input_exchange(&g_view_input, 1, a);
    input_packet_new(1);
    assert(!input_exchange(&g_view_input, 1, none).view_ns);
    tl_world_flip = b;
    input_queue_record(100, 1);
    input_queue_record(100, 1);
    assert(!d1_input_take_flip(100 + 0x30).input.view_ns);
    for (unsigned i = 1; i <= INPUT_SLOTS + 1; i++) input_exchange(&g_view_input, i, b);
    assert(!input_exchange(&g_view_input, 1, none).view_ns);
    assert(input_exchange(&g_view_input, 2, none).view_ns == b.view_ns);
}

// Model procfs with a seekable, changing counter. Exercise the same queue
// copy as a world flip without mouse input, including recovery after a gap.
static FrameWork sample_flip(const char* line) {
    if (line) {
        assert(!ftruncate(gpu_sched_fd, 0));
        assert(pwrite(gpu_sched_fd, line, strlen(line), 0) == (ssize_t)strlen(line));
    }
    u64 start = gpu_clock();
    queue_flip(0, 0, (FlipTiming){.gnm_ns = start}, 0);
    pthread_mutex_lock(&vo.m);
    FrameWork work = dequeue_flip().work;
    pthread_mutex_unlock(&vo.m);
    assert(!work.flip.input.view_ns && work.video_ns >= start);
    return work;
}

static void test_runqueue(void) {
    assert(!sample_flip(NULL).runqueue_valid); // synchronous submission
    last_gpu_cpu = gpu_thread_cpu();
    assert(last_gpu_cpu && !sample_flip(NULL).runqueue_valid); // no procfs
    FILE* f = tmpfile();
    assert(f);
    gpu_sched_fd = fileno(f);
    assert(!sample_flip("0 0 0\n").runqueue_valid); // disabled
    assert(!sample_flip("0 0 1\n").runqueue_valid); // baseline
    FrameWork w = sample_flip("12 0 3\n");
    assert(w.runqueue_valid && !w.runqueue_ns);
    w = sample_flip("13 5000000000 4\n");
    assert(w.runqueue_valid && w.runqueue_ns == 5000000000ull);
    assert(!sample_flip("14 2 5\n").runqueue_valid); // reset
    w = sample_flip("15 9 6\n");
    assert(w.runqueue_valid && w.runqueue_ns == 7);
    assert(!sample_flip("16 15").runqueue_valid);
    assert(!sample_flip("17 18446744073709551616 7\n").runqueue_valid);
    assert(!sample_flip("18 41 8\n").runqueue_valid);
    w = sample_flip("19 45 9\n");
    assert(w.runqueue_valid && w.runqueue_ns == 4);
    assert(!fclose(f));
    gpu_sched_fd = -1;
    gpu_delay_valid = 0;
    last_gpu_cpu = 0;
}

enum { FLIPS = 4096 };
static void* produce(void* arg) {
    for (int i = 0; i < FLIPS; i++) {
        FlipTiming t = {{i + 1, i + 2}, i + 3, i + 4};
        queue_flip(i % 3, i, t, i + 5);
    }
    return NULL;
}

static void test_backpressure(void) {
    pthread_t th;
    assert(!pthread_create(&th, NULL, produce, NULL));
    pthread_mutex_lock(&vo.m);
    while (!vo.space_waiters) {
        pthread_mutex_unlock(&vo.m);
        nanosleep(&(struct timespec){.tv_nsec = 10000}, NULL);
        pthread_mutex_lock(&vo.m);
    }
    assert(vo.st.flip_pending_num == VIDEO_QUEUE_SIZE - 1);
    for (int i = 0; i < FLIPS; i++) {
        while (vo.qh == vo.qt) pthread_cond_wait(&vo.cv, &vo.m);
        VideoFlip f = dequeue_flip();
        assert(f.arg == i && f.idx == i % 3 && vo.st.flip_arg == i);
        assert(f.work.flip.input.motion_ns == (u64)i + 1 && f.work.flip.queued_ns == (u64)i + 4);
        assert(f.work.worker_ns == (u64)i + 5 && f.work.video_ns >= f.work.worker_ns);
        assert(vo.st.gc_queue_num == vo.st.flip_pending_num && vo.labels[f.idx]);
    }
    assert(!vo.st.flip_pending_num && vo.qh == vo.qt);
    for (int i = 0; i < NUM_LABELS; i++) assert(!vo.queued[i] && vo.labels[i] == (i == vo.prev));
    pthread_mutex_unlock(&vo.m);
    assert(!pthread_join(th, NULL));
}

static int paused, resumed;
int d1_render_batch_pause(void) { paused++; return 1; }
void d1_render_batch_resume(void) { resumed++; }
static void* reuse_display(void* ctx) {
    wait_display_writes(ctx);
    return NULL;
}

static void test_display_reuse(void) {
    // Two pending reads of the same image. A new registration must not
    // redirect either one or make its old storage writable.
    vo.buf[0] = 0x10000;
    queue_flip(0, 0, (FlipTiming){0}, 0);
    queue_flip(0, 1, (FlipTiming){0}, 0);
    vo.buf[0] = 0x20000;
    u32 ctx[0x400] = {[0x202] = 0x10, [0x08e] = 0xf, [0x318] = 0x200, [0x31c] = 4,
                      [0x327] = 0x100, [0x32b] = 4};
    wait_display_writes(ctx); // second attachment masked off
    assert(!paused);
    ctx[0x08e] |= 0xf0;
    pthread_t th;
    assert(!pthread_create(&th, NULL, reuse_display, ctx));
    pthread_mutex_lock(&vo.m);
    while (!vo.writers) {
        pthread_mutex_unlock(&vo.m);
        nanosleep(&(struct timespec){.tv_nsec = 10000}, NULL);
        pthread_mutex_lock(&vo.m);
    }
    assert(paused == 1 && !resumed);
    dequeue_flip();
    assert(display_pending(vo.reads, 0x10000));
    dequeue_flip();
    pthread_mutex_unlock(&vo.m);
    assert(!pthread_join(th, NULL));
    assert(!vo.reads && resumed == 1 && vo.reuse_waits == 1);
    wait_display_writes(ctx);
    assert(paused == 1);
    vo.buf[0] = 0;
}

static void test_stages(void) {
    static InputWindow w;
    PresentSample s = {.work = {.flip = {{1, 10}, 11, 13}, .worker_ns = 16, .video_ns = 20},
                       .begin_ns = 25, .fence = 6, .acquire = 7, .lock = 17, .draw_lock_ns = 8,
                       .submit = 10, .present = 11};
    input_window_add(&w, &s, 76);
    input_window_add(&w, &s, 76); // no duplicate stages
    assert(w.n == 1 && w.stages.n == 1 && w.stages.worst_ns == 66);
    for (unsigned j = 0; j < LAT_COUNT; j++) assert(w.stages.sum[j] == (j == LAT_PACE ? 0 : j + 1));
    s.work.flip.input.motion_ns++;
    s.draw_lock_ns = 9;
    s.present = 12;
    input_window_add(&w, &s, 77);
    assert(w.stages.n == 2 && w.stages.worst_ns == 67);
    assert(w.stages.sum[LAT_DRAW_LOCK] == 17 && w.stages.worst[LAT_DRAW_LOCK] == 9);
    assert(w.stages.worst[LAT_QUEUE_LOCK] == 8); // one real path, not independent maxima
    s.work.flip.input.motion_ns++;
    s.work.worker_ns = 12; // out of order
    input_window_add(&w, &s, 77);
    s.work.flip.input.motion_ns++;
    s.work.worker_ns = 16;
    input_window_add(&w, &s, 78); // inconsistent present phases
    assert(w.n == 4 && w.stages.n == 2);
    assert(!w.guest.n);
}

static void test_guest_stages(void) {
    static InputWindow w;
    PresentSample s = {0};
    FlipTiming* f = &s.work.flip;
    f->input.view_ns = 100;
    f->input.motion_ns = 1;
    uint64_t t = f->input.view_ns;
    for (unsigned j = 0; j < GUEST_GNM; ++j)
        f->input.guest_ns[j] = t += (j + 1) * 10;
    f->input.prior_y6_ns = f->input.guest_ns[GUEST_X5_END] + 7;
    f->input.prior_gate_ns = 5;
    f->input.has_prior_gate = 1;
    uint64_t begin = f->input.guest_ns[GUEST_DEQUEUE];
    f->input.gate = (GateTiming){40, 3, 1, 1, 1, {.gnm_ns = begin - 100, .eop_ns = begin + 30}};
    f->gnm_ns = t + GUEST_COUNT * 10;
    f->queued_ns = s.work.worker_ns = s.work.video_ns = s.begin_ns = f->gnm_ns + 1000;
    input_window_add(&w, &s, s.begin_ns);
    input_window_add(&w, &s, s.begin_ns);
    assert(w.guest.n == 1 && w.guest.prior_ns == 7 && w.guest.overlap[0] == 1);
    assert(w.guest.prior_gate_ns == 5 && w.guest.gate_sleep_ns == 40 && w.guest.gate_sleeps == 3);
    assert(w.guest.eops == 1 && w.guest.to_eop_ns == 30 && w.guest.after_eop_ns == 110);
    for (unsigned j = 0; j < GUEST_COUNT; ++j) assert(w.guest.sum[j] == (j + 1) * 10);

    // Slowest guest path differs from the slowest view-to-present path.
    f->input.motion_ns++;
    f->input.newer_views = 3;
    f->input.prior_y6_ns = 45;
    f->input.gate.producer = (GateProducer){begin - 100, begin - 95, begin - 20,
                                               begin - 17, begin + 120, begin + 123};
    f->input.gate.sleep_ns = UINT64_MAX;
    f->input.guest_ns[GUEST_READY] += 20;
    f->gnm_ns += 10;
    s.begin_ns = s.work.video_ns = s.work.worker_ns = f->queued_ns = f->gnm_ns;
    input_window_add(&w, &s, s.begin_ns);
    assert(w.guest.n == 2 && w.guest.overlap[2] == 1 && w.guest.worst_views == 3);
    assert(w.guest.prior_ns == 7 && !w.guest.worst_prior_ns);
    assert(w.guest.prior_gate_ns == 5 && w.guest.gate_sleep_ns == 40 && w.guest.eops == 1);
    assert(w.guest.early_eops == 1 && w.guest.lead_ns == 20 && w.guest.flushed == 1);
    assert(w.guest.backlog_ns == 5 && w.guest.recording_ns == 75 && w.guest.flush_ns == 3);
    assert(w.guest.before_gate_ns == 17 && w.guest.irqs == 1 && w.guest.to_irq_ns == 120);
    assert(w.guest.dispatch_ns == 3 && w.guest.after_irq_ns == 37);
    assert(w.guest.gates == 1 && w.guest.gate_ns == 140 && w.guest.prior_gates == 1);
    assert(w.guest.worst_ns == f->gnm_ns - f->input.view_ns);
    assert(w.guest.worst[GUEST_GNM] == GUEST_COUNT * 10 - 10);
    uint64_t total = 0;
    for (unsigned j = 0; j < GUEST_COUNT; ++j) total += w.guest.sum[j];
    assert(total == w.stages.sum[LAT_VIEW_TO_GNM]);

    // Reordered, missing and late guest hooks cannot poison the parent timings.
    f->input.motion_ns++;
    f->input.guest_ns[GUEST_READY] = t + 1000;
    input_window_add(&w, &s, s.begin_ns);
    f->input.motion_ns++;
    f->input.guest_ns[GUEST_READY] = t;
    f->input.guest_ns[GUEST_X6] = 0;
    input_window_add(&w, &s, s.begin_ns);
    f->input.motion_ns++;
    f->input.guest_ns[GUEST_X6] = f->input.guest_ns[GUEST_X7] + 1;
    input_window_add(&w, &s, s.begin_ns);
    assert(w.n == 5 && w.stages.n == 5 && w.guest.n == 2);
}

static void add_motion(InputWindow* w, InputTiming t, u64 presented) {
    input_window_add(w, &(PresentSample){.work.flip.input = t}, presented);
}

static void test_stats(void) {
    static InputWindow w;
    add_motion(&w, (InputTiming){0}, 100);
    add_motion(&w, (InputTiming){1, 0}, 100);
    add_motion(&w, (InputTiming){2, 1}, 100);
    add_motion(&w, (InputTiming){1, 10}, 9);
    assert(!w.n);
    for (unsigned i = 1; i <= 20; i++) {
        u64 t = i * 100000000ull;
        InputTiming sample = {t, t + i * 1000000};
        add_motion(&w, sample, t + 21000000);
        add_motion(&w, sample, t + 22000000);  // repeat view
    }
    assert(w.n == 20);
    InputPercentiles a = input_percentiles(w.to_view, w.n);
    InputPercentiles b = input_percentiles(w.from_view, w.n);
    InputPercentiles total = input_percentiles(w.total, w.n);
    assert(a.median_ms == 10.5 && b.median_ms == 10.5 && a.p95_ms == 19 && b.p95_ms == 19);
    assert(total.median_ms == 21 && total.p95_ms == 21);  // paired, not a sum of p95s
    w.n = 0;
    add_motion(&w, (InputTiming){w.last_motion_ns, w.last_motion_ns + 1}, 3000000000);
    add_motion(&w, (InputTiming){1, 2}, 3000000000);
    assert(!w.n);
    add_motion(&w, (InputTiming){3000000000, 3001000000}, 5000000000);
    assert(w.n == 1 && input_percentiles(w.total, w.n).p95_ms == 2000);  // keep real stalls
}

static pthread_mutex_t dq_test_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t dq_test_cv = PTHREAD_COND_INITIALIZER;
static int dq_test_block;
static atomic_uint dq_test_ran;
static void dq_test_run(u32 kind, void* body) {
    (void)kind; (void)body;
    pthread_mutex_lock(&dq_test_m);
    while (dq_test_block) pthread_cond_wait(&dq_test_cv, &dq_test_m);
    pthread_mutex_unlock(&dq_test_m);
    atomic_fetch_add(&dq_test_ran, 1);
}
static void* dq_test_unblock(void* arg) {
    DrawQ* q = arg;
    while (atomic_load(&q->want) == ~0ull) sched_yield();
    pthread_mutex_lock(&dq_test_m);
    dq_test_block = 0;
    pthread_cond_broadcast(&dq_test_cv);
    pthread_mutex_unlock(&dq_test_m);
    return NULL;
}

static void test_split_pipeline(void) {
    // 1. Split queue sizing and DrawQ q->seen refresh (no false full waits).
    assert(D1_SPLIT_QUEUE_BYTES == (16u << 20));
    DrawQ q;
    assert(!dq_start(&q, 64u << 10, dq_test_run));
    atomic_store(&dq_test_ran, 0);
    for (unsigned i = 0; i < 640; i++) {
        memset(dq_put(&q, DQ_USER, 512), (int)(i & 0xff), 512);
        if ((i & 31) == 31) dq_drain(&q);
    }
    dq_drain(&q);
    assert(atomic_load(&dq_test_ran) == 640 && q.waits == 0);

    // Block consumer so the ring genuinely fills; verify q.waits increments.
    pthread_mutex_lock(&dq_test_m);
    dq_test_block = 1;
    pthread_mutex_unlock(&dq_test_m);
    pthread_t unblocker;
    assert(!pthread_create(&unblocker, NULL, dq_test_unblock, &q));
    for (unsigned i = 0; i < 200; i++) memset(dq_put(&q, DQ_USER, 512), 1, 512);
    dq_drain(&q);
    assert(!pthread_join(unblocker, NULL));
    assert(atomic_load(&dq_test_ran) == 840 && q.waits >= 1);
    dq_stop(&q);

    // 2. End-to-end d1_split across a real recorder thread:
    //    DM_CORE metrics init, redundant DM_CTX elision, DM_WORK span propagation,
    //    DM_FENCE gnm_ns -> IRQ + EOP, DM_FLIP -> d1_submit_drained + queue_flip CPU stats,
    //    and D1_LATE_EXTRACT=2 gate_producer_matches().
    assert(!dq_start(&g_dq, 256u << 10, recorder_run));
    d1_split = &g_dq;
    g_wsync = 1;
    default_state();
    memcpy(g_rctx, g_ctx, sizeof g_rctx);
    dq_put(&g_dq, DM_CORE, 0);
    dq_drain(&g_dq);

    // Redundant SET_CONTEXT_REG writes must not emit DM_CTX; changed ones must update g_rctx.
    g_ctx[0x10] = g_rctx[0x10] = 0x12345678u;
    u32 ctx_same[3] = {0xC0000000u | (1u << 16) | (0x69u << 8), 0x10, 0x12345678u};
    u64 put_before = g_dq.put;
    process(ctx_same, 3, 0, 0x40);
    assert(g_dq.put == put_before);
    u32 ctx_diff[3] = {0xC0000000u | (1u << 16) | (0x69u << 8), 0x10, 0xCAFEBABEu};
    process(ctx_diff, 3, 0, 0x40);
    assert(g_dq.put > put_before);
    dq_drain(&g_dq);
    assert(g_ctx[0x10] == 0xCAFEBABEu && g_rctx[0x10] == 0xCAFEBABEu);

    // Tagged SubmitAndFlip through d1_split: EOP IRQ + EOP label write + flip flush.
    u32 label = 0;
    u64 label_addr = (u64)(uintptr_t)&label;
    atomic_store_explicit(&g_gate_addr, label_addr, memory_order_relaxed);
    u64 gnm = now_ns();
    g_producer = (typeof(g_producer)){.time.gnm_ns = gnm};
    g_prior_gate = (WorldGate){.gnm_ns = gnm, .end = gnm - 1};
    g_iq_started = 1;
    g_iqh = g_iqt = 0;
    test_flush_tv = 9;
    test_pending = test_flushes = test_label_writes = 0;

    // Packet 1: OP_EOP with int_sel=1, data_sel=0 (IRQ 0x40)
    // Packet 2: OP_EOP with int_sel=0, data_sel=1, addr=label_addr, data=0x55 (counter label)
    u32 dcb[12] = {
        0xC0000000u | (4u << 16) | (OP_EOP << 8), 0, 0, (1u << 24), 0, 0,
        0xC0000000u | (4u << 16) | (OP_EOP << 8), 0,
        (u32)label_addr, (1u << 29) | (u32)((label_addr >> 32) & 0xffffu), 0x55u, 0,
    };
    Work gfx = {.kind = W_GFX, .dcb = dcb, .dn = 12, .first = 1, .flip.gnm_ns = gnm};
    Work flip = {.kind = W_FLIP, .idx = 0, .arg = 77,
                 .flip = {.input = {.motion_ns = gnm - 20, .view_ns = gnm - 10},
                          .gnm_ns = gnm, .queued_ns = gnm}};
    work_run(&gfx);
    work_run(&flip);
    assert(!tl_submit.gnm_ns); // reader cleared its submit span at W_FLIP
    dq_drain(&g_dq);

    // Recorder flushed the batch, queued the tagged IRQ, recorded EOP + drained with irqs=1.
    assert(test_label_writes == 1 && test_flushes == 1);
    assert(g_iqt - g_iqh == 1);
    typeof(g_iq[0]) ev = g_iq[g_iqh++ % IRQQ];
    assert(ev.tv == 9 && ev.id == 0x40 && ev.gnm_ns == gnm);
    irq_now(ev.id, ev.gnm_ns);
    assert(g_producer.addr == label_addr && g_producer.value == 0x55u);
    assert(g_producer.irqs == 1);
    assert(g_producer.time.first_ns >= gnm && g_producer.time.eop_ns >= g_producer.time.first_ns);
    assert(g_producer.time.flushed_ns >= g_producer.time.eop_ns);
    assert(g_producer.time.dispatch_ns >= g_producer.time.flushed_ns ||
           g_producer.time.dispatch_ns > 0);
    assert(g_producer.time.irq_ns >= g_producer.time.dispatch_ns);

    // Verify D1_LATE_EXTRACT=2 matches the sleeping gate produced via d1_split.
    g_late_extract = 2;
    u64 matched_before = c_extract_matched;
    u64 ready_ts = now_ns();
    g_extract = (typeof(g_extract)){.rendering = 50, .x6 = gnm + 1, .work = 5};
    tl_in_world_flip = 1;
    tl_world_gate = (WorldGate){.packet = 50, .record = 201, .begin = ready_ts + 1000000, .end = ready_ts + 3000000};
    tl_gate.record = 201;
    tl_gate.label = label_addr;
    tl_gate.target = 0x55u;
    tl_gate.timing.sleep_ns = 1000000;
    assert(gate_producer_matches());
    input_mark(&g_submit_input, 201 + 0x30, GUEST_READY);
    assert(c_extract_matched == matched_before + 1);
    tl_gate = (typeof(tl_gate)){0};
    tl_in_world_flip = 0;
    tl_world_gate = (WorldGate){0};
    g_extract = (typeof(g_extract)){0};
    g_late_extract = 0;

    // Recorder's queue_flip must report non-zero command thread CPU time and ordered timestamps.
    pthread_mutex_lock(&vo.m);
    VideoFlip vf = dequeue_flip();
    pthread_mutex_unlock(&vo.m);
    assert(vf.arg == 77 && vf.work.thread_cpu_ns > 0);
    assert(vf.work.worker_ns >= gnm && vf.work.video_ns >= vf.work.worker_ns);

    // Interleaved untagged submission invalidates the span on both reader and recorder.
    u64 gnm2 = now_ns();
    g_producer = (typeof(g_producer)){.time.gnm_ns = gnm2};
    Work gfx2 = {.kind = W_GFX, .dcb = ctx_same, .dn = 3, .first = 1, .flip.gnm_ns = gnm2};
    Work inter = {.kind = W_GFX, .dcb = dcb, .dn = 12, .first = 0, .flip.gnm_ns = 0};
    Work flip2 = {.kind = W_FLIP, .idx = 1, .arg = 78, .flip.gnm_ns = gnm2};
    work_run(&gfx2);
    work_run(&inter);
    work_run(&flip2);
    dq_drain(&g_dq);
    assert(g_iqt - g_iqh == 1);
    ev = g_iq[g_iqh++ % IRQQ];
    assert(ev.gnm_ns == 0 && !g_producer.time.flushed_ns && !g_producer.addr);
    pthread_mutex_lock(&vo.m);
    dequeue_flip();
    pthread_mutex_unlock(&vo.m);

    dq_stop(&g_dq);
    d1_split = NULL;
    g_wsync = 0;
    test_flush_tv = 0;
}

static void test_late_extract_mode(void) {
    assert(late_extract_mode(NULL, 1) == 2);
    assert(late_extract_mode("", 1) == 2);
    assert(late_extract_mode("0", 1) == 0);
    assert(late_extract_mode("1", 1) == 1);
    assert(late_extract_mode("2", 1) == 2);
    assert(late_extract_mode("3", 1) == 0);
    assert(late_extract_mode("off", 1) == 0);
    assert(late_extract_mode(NULL, 0) == 0);
    assert(late_extract_mode("2", 0) == 0);
}

int main(void) {
    g_input_timing = 1;
    g_guest_timing = 1;
    test_late_extract_mode();
    test_motion();
    test_view();
    alarm(30);
    test_capped_refresh();
    test_video_start();
    test_queues();
    test_runqueue();
    test_gate();
    test_extract_budget();
    test_extract_wait();
    test_extract_overlap();
    test_backpressure();
    test_display_reuse();
    test_stages();
    test_guest_stages();
    test_stats();
    test_split_pipeline();
    puts("input_latency_test: PASS");
}
