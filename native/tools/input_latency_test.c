// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic late-view, guest queue and flip handoff. No guest image or GPU.
#include "../src/d1interp.c"
#include "../src/d1mouse.c"
#include <assert.h>

D1Settings g_set = {.mouse = 1, .look_sens = 1, .ads_mult = 1};
int d1_mem_valid(u64 addr, u64 len) { return addr && len; }
void d1_kbm_get(D1KbmGameplayState* out) { memset(out, 0, sizeof *out); }
u64 d1_settings_keys_gen(void) { return 1; }
Module* d1_module_by_addr(u64 addr) { (void)addr; return NULL; }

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
    g_last_look_ms = now_ms() - 150;
    assert(!pending(&yaw, &pitch, &active).yaw_ns && !active);
    clear_motion();
}

static void test_view(void) {
    CamPose out = {.fwd = {1}, .up = {0, 0, 1}};
    tl_live = tl_blend = out;
    rotate_cam_late(&tl_blend, 0.25f, 0);
    tl_out[0] = (u64)out.pos;
    tl_out[1] = (u64)out.fwd;
    tl_out[2] = (u64)out.up;
    tl_late_motion = now_ns();
    tl_serve = 1;
    on_getter_after();  // ordinary first view
    assert(!tl_view_input.view_ns);
    tl_rebuilding = 1;
    on_getter_after();  // mismatched guest output
    assert(!tl_view_input.view_ns);
    out = tl_live;
    on_getter_after();
    assert(tl_view_input.motion_ns == tl_late_motion && tl_view_input.view_ns >= tl_late_motion);
    assert(out.fwd[1] == tl_blend.fwd[1]);
    tl_rebuilding = 0;
    tl_serve = 0;
}

static void test_queues(void) {
    InputTiming none = {0}, a = {10, 30}, b = {20, 40};
    input_exchange(&g_view_input, 1, a);
    input_exchange(&g_view_input, 2, b);
    // Both packets are ready before either is submitted. An unrelated flip
    // and a non-flipping queue record must not consume either timestamp.
    input_queue_record(300, 1);
    tl_world_flip = input_exchange(&g_view_input, 1, none);
    input_queue_record(400, 0);
    input_queue_record(100, 1);
    tl_world_flip = input_exchange(&g_view_input, 2, none);
    input_queue_record(200, 1);
    assert(!d1_input_take_flip(300 + 0x30).view_ns);
    assert(!d1_input_take_flip(400 + 0x30).view_ns);
    InputTiming second = d1_input_take_flip(200 + 0x30);
    InputTiming first = d1_input_take_flip(100 + 0x30);
    assert(!d1_input_take_flip(100 + 0x30).view_ns);
    assert(first.motion_ns == 10 && first.view_ns == 30);
    assert(second.motion_ns == 20 && second.view_ns == 40);

    // Recycled packet or command record, abandoned frame and history wrap.
    input_exchange(&g_view_input, 1, a);
    input_exchange(&g_view_input, 1, none);
    assert(!input_exchange(&g_view_input, 1, none).view_ns);
    tl_world_flip = b;
    input_queue_record(100, 1);
    input_queue_record(100, 1);
    assert(!d1_input_take_flip(100 + 0x30).view_ns);
    for (unsigned i = 1; i <= INPUT_SLOTS + 1; i++) input_exchange(&g_view_input, i, b);
    assert(!input_exchange(&g_view_input, 1, none).view_ns);
    assert(input_exchange(&g_view_input, 2, none).view_ns == b.view_ns);
}

int main(void) {
    g_input_timing = 1;
    test_motion();
    test_view();
    test_queues();
    puts("input_latency_test: PASS");
}
