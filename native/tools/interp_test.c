// SPDX-License-Identifier: GPL-2.0-or-later
// cc -O2 -std=gnu11 -ffunction-sections -fdata-sections tools/interp_test.c -Wl,--gc-sections -lm -o interp_test
// Exercise the actual extract/prepare callbacks using only synthetic host records.
#include "../src/d1interp.c"
#include <assert.h>
#include <sys/mman.h>

static int g_reject_unmapped;
int d1_mem_valid(u64 addr, u64 len) { return !g_reject_unmapped && addr && len; }

enum { SLOT = 7, OWNER = MAX_SLOTS + SLOT };
static u8 frame[0x38];
static const FpFrame identity = {.inv_live = {0,0,0,1}, .view = {0,0,0,1}};
static void extract(u64 packet, u32 owner, u32 tick, float alpha) {
    pkt_stash_put(packet, frame, tick, alpha, &identity);
    on_pose_owner(&(InterpRegs){.r14 = packet, .rcx = owner});
}

static Xform pose(float x) {
    return (Xform){.q = {0, 0, 0, 1}, .ps = {x, 0, 0, 1}};
}

static Xform prepare(u64 packet, u32 mesh, int twin, int derived, Xform root, Xform nodes[2]) {
    u64 stack[16] = {0}, accessor[16] = {0}, record[16] = {0};
    u8 parent[0x80] = {0};
    u32 slot = SLOT, count = 2;
    u64 ptr = (u64)nodes;
    stack[2] = packet;
    stack[6] = (u64)parent;
    parent[0x79] = derived;
    memcpy(accessor, &mesh, 4);
    memcpy((u8*)accessor + 0x68, &slot, 4);
    memcpy((u8*)record + 0x18, &count, 4);
    memcpy((u8*)record + 0x20, &ptr, 8);
    memcpy((u8*)record + 0x30, &root, sizeof root);
    InterpRegs regs = {.rbp = (u64)(stack + 16), .rdi = (u64)accessor, .rdx = (u64)record};
    on_prepare_skin(&regs, twin);
    memcpy(&root, (u8*)record + 0x30, sizeof root);
    return root;
}

static void draw(u64 packet, u32 mesh, int twin, int derived, float raw, float expected) {
    Xform nodes[] = {pose(raw), pose(raw + 2)};
    Xform root = prepare(packet, mesh, twin, derived, pose(raw), nodes);
    assert(root.ps[0] == expected && nodes[0].ps[0] == expected);
    assert(fabsf(nodes[1].ps[0] - ((derived ? raw : expected) + 2)) < 1e-5f);
}

static void near3(const float* a, const float* b) {
    for (int i = 0; i < 3; i++) assert(fabsf(a[i] - b[i]) < 1e-5f);
}

static void test_swipes(void) {
    CamPose prev = {.fwd = {1}, .up = {0, 0, 1}};
    const float swipes[][2] = {{3.14159265f, 0}, {-3.14159265f, 0}, {2.8f, 1.3f},
                               {-2.8f, -2.6f}, {4.7f, 1.0f}, {-4.7f, 0.3f}};
    Xform nodes[] = {pose(0), pose(1)};
    for (unsigned i = 0; i < sizeof swipes / sizeof *swipes; ++i) {
        float yaw = swipes[i][0], pitch = swipes[i][1];
        CamPose cur = prev;
        rotate_cam_late(&cur, yaw, pitch);
        for (int sub = 0; sub < 8; ++sub) {
            float t = sub / 8.0f;
            CamPose view;
            blend_mouse_cam(&prev, &cur, t, yaw, pitch, &view);
            near3(cur.fwd, view.fwd);
            near3(cur.up, view.up);
            // A further reversal can arrive between simulation ticks.
            CamPose world = view;
            rotate_cam_late(&world, -yaw, -pitch);
            near3(world.fwd, prev.fwd);
            near3(world.up, prev.up);

            // Add animation independent of the turn. Construct raw translation
            // directly from camera axes, then check its projected position.
            float x = 0.1f * i;
            Xform root = pose(0);
            assert(camera_quat(&cur, root.q));
            for (int j = 0; j < 3; ++j) root.ps[j] = x * cur.fwd[j] - cur.up[j];
            // Also cover a residual view rotation unrelated to mouse input.
            rotate_cam_late(&view, 0.1f * (1 - t), 0.03f * t);
            FpFrame fp;
            fp_frame(&fp, &cur, &view);
            pkt_stash_put(8, frame, i + 20, t, &fp);
            on_pose_owner(&(InterpRegs){.r14 = 8, .rcx = OWNER});
            root = prepare(8, 20 + sub, 1, 0, root, nodes);
            float expected = i ? x - 0.1f * (1 - t) : x;
            assert(fabsf(dot3(root.ps, view.fwd) - expected) < 1e-5f);
            assert(fabsf(dot3(root.ps, view.up) + 1) < 1e-5f);
            float alignment = dot3(root.q, fp.view) + root.q[3] * fp.view[3];
            assert(fabsf(fabsf(alignment) - 1) < 1e-5f && root.ps[3] == 1);
        }
        prev = cur;
    }
    assert(!c_pose_misses);
}

static void test_projectile(void) {
    RigidSlot slot = {0};
    Xform xf = pose(0);
    rigid_slot_step(&slot, OWNER, &xf, 10, 0.5f);
    for (int sub = 0; sub < 4; sub++) {
        xf = pose(2);
        rigid_slot_step(&slot, OWNER, &xf, 11, sub * 0.25f);
        assert(xf.ps[0] == sub * 0.5f);
    }
    xf = pose(20);
    rigid_slot_step(&slot, OWNER + MAX_SLOTS, &xf, 12, 0.5f);
    assert(xf.ps[0] == 20);
    rigid_slot_step(&slot, OWNER, &xf, 11, 0.5f);
    assert(slot.handle == OWNER + MAX_SLOTS);
    xf = pose(40);
    rigid_slot_step(&slot, slot.handle, &xf, 13, 0.5f);
    assert(xf.ps[0] == 40);
}

static void test_emitters(void) {
    static Xform render[PARTICLE_HEAP / sizeof(Xform)], sim[PARTICLE_HEAP / sizeof(Xform)];
    u64 dst[7] = {[6] = (u64)render}, src[7] = {[6] = (u64)sim};
    u64 heaps[] = {(u64)dst, (u64)src};
    u8 stack[0x600] = {0}, *base = stack + sizeof stack, *rec = base - 0x2f0;
    u64 packet = 90, offset[] = {32, 64};
    memcpy(base - 0x5b8, &packet, 8);
    memcpy(rec + 0xa8, offset, sizeof offset);
    rec[0x84] = rec[0x85] = rec[0xb8] = rec[0xb9] = 1;
    InterpRegs regs = {.rbp = (u64)base, .rbx = (u64)heaps, .r15 = SLOT, .r12 = OWNER, .rax = 1};
    sim[1] = pose(42);
    render[1] = pose(0);
    render[2] = pose(5);
    extract(packet, OWNER, 10, 0);
    on_emitter(&regs);
    // Every frame receives a fresh copy of the same raw tick positions.
    for (int sub = 0; sub < 4; sub++) {
        extract(packet, OWNER, 11, sub * 0.25f);
        render[1] = pose(2);
        render[2] = pose(4);
        on_emitter(&regs);
        assert(render[1].ps[0] == sub * 0.5f && render[2].ps[0] == 5 - sub * 0.25f);
        assert(render[1].ps[3] == 1 && render[1].q[3] == 1 && sim[1].ps[0] == 42);
    }
    // One point already has sub-tick motion. Leave it alone.
    render[1] = pose(2.1f);
    render[2] = pose(4);
    on_emitter(&regs);
    assert(render[1].ps[0] == 2.1f);
    extract(packet, OWNER, 12, 0.5f);
    render[1] = pose(3);
    render[2] = pose(40);
    on_emitter(&regs);
    assert(render[1].ps[0] == 3 && render[2].ps[0] == 40);
    regs.r12++;
    extract(packet, OWNER, 13, 0.5f);
    render[2] = pose(41);
    on_emitter(&regs);
    assert(render[2].ps[0] == 41);
    extract(packet, OWNER, 14, 0.5f);
    render[2] = pose(42);
    rec[0x78] = 4;
    on_emitter(&regs);
    rec[0x78] = 0;
    heaps[1] = heaps[0];
    on_emitter(&regs);
    assert(render[2].ps[0] == 42 && g_emitters[SLOT][1].tick == 13);
    heaps[1] = (u64)src;
    offset[1] = PARTICLE_HEAP;
    memcpy(rec + 0xa8, offset, sizeof offset);
    on_emitter(&regs);
    assert(g_emitters[SLOT][1].tick == 13);
}

// what the handler's other cases call: none of them runs here
void d1_log(const char* fmt, ...) { (void)fmt; }
Module* d1_module_by_addr(u64 a) { (void)a; return NULL; }
void d1_mouse_latch_tick(float* y, float* p, int reset) { (void)y; (void)p; (void)reset; }
int d1_mouse_look_active(void) { return 0; }
int d1_mouse_refresh_angles(MouseTiming* m, float* y, float* p) { (void)m; (void)y; (void)p; return 0; }
int d1_render_cap(void) { return 0; }
int d1_rate_current(void) { return 0; }
int d1_ui_open(void) { return 0; }
MouseTiming d1_mouse_pending_angles(float* a, float* b, float* c, float* d, int* on) {
    *a = *b = *c = *d = 0; *on = 0; return (MouseTiming){0};
}

static void test_capped_fp_alignment(void) {
    // At 30 FPS cap (due = 1, slowly drifting alpha), mouse rotation consumed by the
    // simulation tick is folded into the blended view so FP weapon root (aligned to the
    // unrotated blended view) stays locked to FP_VIEW while late-latch rotates only the
    // world view and obeys the +-1.4922565 pitch clamp.
    CamPose prev = {.pos = {0, 0, 0}, .fwd = {1, 0, 0}, .up = {0, 0, 1}, .fov = 1.2f, .fp_fov = 0.9f};
    CamPose cur = prev;
    cur.pos[0] = 0.5f;
    rotate_cam_late(&cur, 0.35f, 0.2f);

    CamPose blended;
    blend_mouse_cam(&prev, &cur, 0.25f, 0.35f, 0.2f, &blended);
    assert(fabsf(blended.pos[0] - 0.125f) < 1e-5f);
    near3(blended.fwd, cur.fwd);
    near3(blended.up, cur.up);

    // FP weapon root transformed via fp_frame(live=cur, view=blended) stays aligned to blended.
    FpFrame fp;
    fp_frame(&fp, &cur, &blended);
    Xform root = pose(0), nodes[2] = {pose(0), pose(1)};
    assert(camera_quat(&cur, root.q));
    for (int j = 0; j < 3; j++) root.ps[j] = 0.4f * cur.fwd[j] - 0.2f * cur.up[j];
    pkt_stash_put(77, frame, 40, 0.25f, &fp);
    on_pose_owner(&(InterpRegs){.r14 = 77, .rcx = OWNER + 2 * MAX_SLOTS});
    root = prepare(77, 100, 1, 0, root, nodes);
    assert(fabsf(dot3(root.ps, blended.fwd) - 0.4f) < 1e-5f);
    assert(fabsf(dot3(root.ps, blended.up) + 0.2f) < 1e-5f);

    // Late-latch pitch past the hard stop clamps cleanly and reports pitched == 0 when saturated.
    CamPose top = {.fwd = {1, 0, 0}, .up = {0, 0, 1}};
    assert(rotate_cam_late(&top, 0.0f, 2.0f) == 1);
    assert(fabsf(asinf(clampf(top.fwd[2], -1.0f, 1.0f)) - 1.4922565f) < 1e-5f);
    assert(rotate_cam_late(&top, 0.0f, 0.5f) == 0);
}

// The trampoline keeps every YMM register whole, whatever the handler's host code does to them:
// load ymm0-15, enter, vzeroupper (as host code may), leave, store them.
static void test_trampoline_keeps_ymm(void) {
    u8* code = mmap(NULL, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(code != MAP_FAILED);
    u8* w = code;
    for (int i = 0; i < 16; i++) {  // vmovdqu ymm_i, [rdi+32i]
        *w++ = 0xC5; *w++ = i < 8 ? 0xFE : 0x7E; *w++ = 0x6F; *w++ = (u8)(0x87 | (i & 7) << 3);
        w = put32(w, i * 32);
    }
    w = emit_enter(w, ~0u);  // no such handler: it does nothing
    *w++ = 0xC5; *w++ = 0xF8; *w++ = 0x77;  // vzeroupper
    w = emit_leave(w);
    for (int i = 0; i < 16; i++) {  // vmovdqu [rsi+32i], ymm_i
        *w++ = 0xC5; *w++ = i < 8 ? 0xFE : 0x7E; *w++ = 0x7F; *w++ = (u8)(0x86 | (i & 7) << 3);
        w = put32(w, i * 32);
    }
    *w++ = 0xC3;
    u8 in[512], out[512];
    for (int i = 0; i < 512; i++) in[i] = (u8)(i * 7 + 1);
    ((void (*)(const u8*, u8*))code)(in, out);
    assert(!memcmp(in, out, sizeof in));
    munmap(code, 4096);
}

int main(void) {
    test_trampoline_keeps_ymm();
    test_projectile();
    test_emitters();
    extract(1, OWNER, 10, 0);
    draw(1, 11, 0, 0, 0, 0);
    draw(1, 11, 1, 0, 0, 0);
    // Different winning meshes across both tick boundaries and zero-tick frames.
    // A newer packet can be extracted before the previous one is prepared.
    extract(2, OWNER, 11, 0.25f);
    extract(3, OWNER, 11, 0.75f);
    for (int twin = 0; twin <= 1; ++twin) {
        draw(2, 12, twin, 0, 1, 0.25f);
        draw(3, 13, twin, 0, 1, 0.75f);
    }
    assert(c_fp_snaps == 1 && c_skin_snaps == 1 && c_fp_blends == 2 && c_skin_blends == 2);
    // Zoom projections follow the same fractional progress as the gun.
    CamPose start = {.fwd = {1}, .up = {0, 0, 1}, .fov = 1.5f, .fp_fov = 1.0f};
    CamPose end = start;
    end.fov = 1.0f;
    end.fp_fov = 0.75f;
    PoseSample sample;
    assert(pose_sample(3, SLOT, &sample, NULL) && !cam_jumped(&start, &end, 1));
    blend_cam(&start, &end, sample.alpha, &tl_blend);
    tl_serve = 1;
    // Outside build_view call-frame scope: outputs must remain untouched.
    float vis[6] = {0, end.fov, end.fp_fov}, fov = end.fov;
    tl_in_build_view = 0;
    tl_vis_out = (u64)vis;
    on_vis_after();
    on_fov_after(&fov);
    assert(vis[1] == end.fov && fov == end.fov && vis[2] == end.fp_fov);
    // Inside build_view call-frame scope: blended FOV and FP FOV are served.
    tl_in_build_view = 1;
    tl_vis_out = (u64)vis;
    on_vis_after();
    on_fov_after(&fov);
    // Regression check: 0x52CE65 passes host pthread stack pointers (-0x40/-0x50/-0x60(%rbp))
    // which are NOT in guest maps tracked by d1_mem_valid(). on_getter_after() must still
    // substitute tl_blend, increment c_cam_served, and stamp late-latch input timing.
    float stack_pos[3] = {9, 9, 9}, stack_fwd[3] = {0, 1, 0}, stack_up[3] = {1, 0, 0};
    tl_out[0] = (u64)(uintptr_t)stack_pos;
    tl_out[1] = (u64)(uintptr_t)stack_fwd;
    tl_out[2] = (u64)(uintptr_t)stack_up;
    tl_rebuilding = 1;
    tl_late_motion = 123456789ull;
    g_input_timing = 1;
    tl_view_input = (InputTiming){0};
    u64 served_before = c_cam_served;
    g_reject_unmapped = 1;
    on_getter_after();
    g_reject_unmapped = 0;
    tl_rebuilding = 0;
    tl_in_build_view = 0;
    assert(vis[1] == 1.125f && fov == vis[1] && vis[2] == 0.8125f);
    assert(c_cam_served == served_before + 1);
    near3(stack_pos, tl_blend.pos);
    near3(stack_fwd, tl_blend.fwd);
    near3(stack_up, tl_blend.up);
    assert(tl_view_input.motion_ns == 123456789ull && tl_view_input.view_ns != 0);

    // A new generation in the same slot starts fresh. An older draw cannot
    // resurrect its predecessor. Derived finger bones must not blend twice.
    extract(4, OWNER + MAX_SLOTS, 12, 0.5f);
    draw(4, 13, 1, 0, 2, 2);
    draw(3, 12, 1, 0, 1, 1);
    extract(5, OWNER + MAX_SLOTS, 13, 0.5f);
    draw(5, 14, 1, 0, 3, 2.5f);
    assert(c_fp_snaps == 2);
    extract(6, OWNER + MAX_SLOTS, 14, 0.5f);
    draw(6, 14, 1, 1, 4, 4);
    extract(7, OWNER + MAX_SLOTS, 15, 0.5f);
    draw(7, 15, 1, 1, 5, 4.5f);
    assert(!c_pose_misses);
    // Neither pointer reuse nor wrapping the timing ring may revive an owner.
    for (int i = 0; i < PKT_HISTORY; i++) pkt_stash_put(7, frame, 16, 0.5f, &identity);
    draw(7, 15, 1, 1, 6, 6);
    assert(c_pose_misses == 1 && !pose_sample(1, SLOT, &sample, NULL));
    cnt_take(&c_pose_misses);
    test_swipes();
    test_capped_fp_alignment();
    puts("rigid, particle attachment, pose ownership, packet reuse, ADS and swipe interpolation passed");
    return 0;
}
