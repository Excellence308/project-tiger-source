// SPDX-License-Identifier: GPL-2.0-or-later
// cc -O2 -std=gnu11 -ffunction-sections -fdata-sections tools/interp_test.c -Wl,--gc-sections -lm -o interp_test
// Exercise the actual extract/prepare callbacks using only synthetic host records.
#include "../src/d1interp.c"
#include <assert.h>
#ifdef __linux__
#include <sched.h>
#endif
#include <sys/mman.h>

int d1_mem_valid(u64 addr, u64 len) { return addr && len; }

enum { SLOT = 7, OWNER = MAX_SLOTS + SLOT };
static int g_test_module, g_test_allocs;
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
Module* d1_module_by_addr(u64 a) { static int m; (void)a; return g_test_module ? (Module*)&m : NULL; }
u8* d1_near_alloc(u64 near, u32 n) {
    (void)near;
    if (g_test_allocs-- <= 0) return NULL;
    static uintptr_t at = 0x20000000;  // within a jump of EB
    u8* p = mmap((void*)(at += 0x10000), n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return p == MAP_FAILED ? NULL : p;
}
void d1_detour_track_code(u64 a, u32 n) { (void)a; (void)n; }
int d1_tele_tick(void) { return 0; }
void d1_mouse_latch_tick(float* y, float* p, int reset) { (void)y; (void)p; (void)reset; }
int d1_mouse_look_active(void) { return 0; }
int d1_mouse_refresh_angles(u64 m, float* y, float* p) { (void)m; (void)y; (void)p; return 0; }
int d1_render_cap(void) { return 0; }
int d1_rate_current(void) { return 0; }
int d1_ui_open(void) { return 0; }
u64 d1_mouse_pending_angles(float* a, float* b, float* c, float* d, int* on) {
    *a = *b = *c = *d = 0; *on = 0; return 0;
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
    u8* code = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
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
    assert(mprotect(code, 4096, PROT_READ | PROT_EXEC) == 0);
    u8 in[512], out[512];
    for (int i = 0; i < 512; i++) in[i] = (u8)(i * 7 + 1);
    ((void (*)(const u8*, u8*))code)(in, out);
    assert(!memcmp(in, out, sizeof in));
    munmap(code, 4096);
}

static void test_director_gating(void) {
    // 0x4CCA40 runs both director_update (0x8E3290) and observer_update (0x8EFAB0)
    // using the dt saved at 0x4CCA60. Verify the site table and tick/dt gating.
    assert(k_sites[0].va == 0x4CCA40 && k_sites[0].id == H_DIRECTOR && k_sites[0].kind == K_ENTRY_SKIP);
    assert(k_sites[1].va == 0x4CCA60 && k_sites[1].id == H_DIRECTOR_DT && k_sites[1].kind == K_MID);
    assert(k_sites[2].va == 0x4CCA7C && k_sites[2].id == H_DIRCALL_BEFORE && k_sites[2].kind == K_WRAP);

    g_dir_seen = 0;
    g_dir_exit_ok = 1;
    g_dir_run = (typeof(g_dir_run)){0};
    g_dir_stalled = 0;
    const float h = 1.0f / 30.0f;
    u64 t = 1000000000ull;

    // First call runs with stock dt (no override) and queues a snap tick.
    float xmm[8] = {h};
    assert(on_director_step(100, h, 0, t) == 0);
    assert(g_dir_run.pending && g_dir_run.span == 1 && g_dir_run.snap == 1 && g_dir_run.tick == 100);
    on_director_dt(xmm);
    assert(fabsf(xmm[0] - h) < 1e-7f);
    publish_dir_run();
    assert(!g_dir_run.pending);

    // Zero-tick rendered frames skip both director_update and observer_update.
    t += 11000000ull;
    assert(on_director_step(100, h, 0, t) == 1);
    assert(!g_dir_run.pending && !tl_dir_dt_override && !g_dir_stalled);
    t += 11000000ull;
    assert(on_director_step(100, h, 0, t) == 1);
    assert(!g_dir_run.pending && !tl_dir_dt_override && !g_dir_stalled);

    // Single simulation tick runs both with dt = h and clears override after one use.
    t += 11333333ull;
    xmm[0] = 0.0f;
    assert(on_director_step(101, h, 0, t) == 0);
    assert(g_dir_run.pending && g_dir_run.span == 1 && g_dir_run.snap == 0 && g_dir_run.tick == 101);
    on_director_dt(xmm);
    assert(fabsf(xmm[0] - h) < 1e-7f && !tl_dir_dt_override);
    xmm[0] = 0.123f;
    on_director_dt(xmm);
    assert(fabsf(xmm[0] - 0.123f) < 1e-7f);
    publish_dir_run();

    // Two-tick catch-up passes 2*h to both director_update and observer_update.
    t += 66666667ull;
    xmm[0] = h;
    assert(on_director_step(103, h, 0, t) == 0);
    assert(g_dir_run.pending && g_dir_run.span == 2 && g_dir_run.snap == 0 && g_dir_run.tick == 103);
    on_director_dt(xmm);
    assert(fabsf(xmm[0] - 2.0f * h) < 1e-7f);
    publish_dir_run();

    // Paused zero-tick frame falls back to clamped wall time without advancing sim ticks.
    t += 16000000ull;
    xmm[0] = h;
    assert(on_director_step(103, h, 1, t) == 0);
    assert(g_dir_stalled == 1 && !g_dir_run.pending);
    on_director_dt(xmm);
    assert(fabsf(xmm[0] - 0.016f) < 1e-6f);

    // Tick resumes cleanly after stall.
    t += 17000000ull;
    xmm[0] = 0.0f;
    assert(on_director_step(104, h, 0, t) == 0);
    assert(g_dir_stalled == 0 && g_dir_run.pending && g_dir_run.span == 1 && g_dir_run.snap == 0);
    on_director_dt(xmm);
    assert(fabsf(xmm[0] - h) < 1e-7f);
    publish_dir_run();
}

static void test_world_controller_gating(void) {
    // 0x7520A2 is the sole caller of world_controller_update (0x767E70) in F0.
    // Gated via K_CALL_SKIP so zero-tick high-FPS frames skip 0x767E70 while
    // sim-tick frames stay 1:1 with 0x302C80 (sim queue) and 0x4E3370 (cinematics).
    assert(k_world_controller.va == 0x7520A2 && k_world_controller.id == H_WORLD_CTRL &&
           k_world_controller.kind == K_CALL_SKIP);

    g_wc_seen = 0;
    g_wc_last_tick_ns = g_wc_last_run_ns = 0;
    cnt_take(&c_wc_runs);
    cnt_take(&c_wc_skips);
    const float h = 1.0f / 30.0f;
    u64 t = 1000000000ull;

    // Early bootflow (sim clock not active yet): first call runs, then paces at 30 Hz wall time.
    assert(on_world_controller_step(0, h, t) == 0);
    for (int i = 0; i < 7; i++) {
        t += 4166667ull;  // 240 FPS
        assert(on_world_controller_step(0, h, t) == 1);
    }
    t += 4200000ull;  // > 33.33 ms since first run
    assert(on_world_controller_step(0, h, t) == 0);

    // Active simulation clock at 240 FPS: sim_tick == 1 runs, intermediate zero-tick frames skip.
    t += 10000000ull;
    assert(on_world_controller_step(1, h, t) == 0);
    for (int i = 0; i < 7; i++) {
        t += 4166667ull;
        assert(on_world_controller_step(0, h, t) == 1);
    }
    // Slight jitter past 1*h (e.g. 40 ms < 2*h) still waits for the next sim tick.
    t += 11000000ull;
    assert(on_world_controller_step(0, h, t) == 1);
    // Next sim tick arrives and runs immediately.
    t += 2000000ull;
    assert(on_world_controller_step(1, h, t) == 0);

    // Catch-up (due == 2): two back-to-back sim_tick == 1 calls both run 1:1 with 0x302C80.
    t += 66666667ull;
    assert(on_world_controller_step(1, h, t) == 0);
    assert(on_world_controller_step(1, h, t) == 0);

    // Sim clock pauses or transitions (> 2*h without sim_tick): falls back to 30 Hz wall pacing.
    t += 50000000ull;
    assert(on_world_controller_step(0, h, t) == 1);
    t += 20000000ull;  // 70 ms > 2*h
    assert(on_world_controller_step(0, h, t) == 0);
    t += 10000000ull;
    assert(on_world_controller_step(0, h, t) == 1);
    t += 24000000ull;  // 34 ms >= h
    assert(on_world_controller_step(0, h, t) == 0);

    // Resumes 1:1 lockstep immediately once sim_tick returns.
    t += 5000000ull;
    assert(on_world_controller_step(1, h, t) == 0);
    t += 4166667ull;
    assert(on_world_controller_step(0, h, t) == 1);
    assert(cnt_take(&c_wc_runs) == 9 && cnt_take(&c_wc_skips) == 18);
}

// Opt-out, unexpected bytes, and near-alloc failure all leave the game's code unchanged.
static void test_world_controller_install(void) {
    const u64 page = 0x752000;
    assert(mmap((void*)(uintptr_t)(EB + page), 0x1000, PROT_READ | PROT_WRITE,
                MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != MAP_FAILED);
    u8* site = (u8*)(uintptr_t)(EB + k_world_controller.va);
    memcpy(site, k_world_controller.pinned, k_world_controller.len);
    static u8 before[0x1000];
    memcpy(before, (void*)(uintptr_t)(EB + page), 0x1000);
    g_test_module = 1;

    // D1_NO_WC_GATE=1 skips install without touching code or allocating trampolines.
    setenv("D1_NO_WC_GATE", "1", 1);
    g_test_allocs = 10;
    assert(!install_world_controller_gate() && g_test_allocs == 10);
    assert(!memcmp(before, (void*)(uintptr_t)(EB + page), 0x1000));
    unsetenv("D1_NO_WC_GATE");

    // Byte mismatch skips install cleanly without allocating.
    site[0] = 0x90;
    g_test_allocs = 10;
    assert(!install_world_controller_gate() && g_test_allocs == 10);
    site[0] = k_world_controller.pinned[0];

    // Near-alloc failure leaves the call site unchanged.
    g_test_allocs = 0;
    assert(!install_world_controller_gate() && g_test_allocs == -1);
    assert(!memcmp(before, (void*)(uintptr_t)(EB + page), 0x1000));

    // Normal install hooks the 5-byte call site with a rel32 jump.
    g_test_allocs = 100;
    assert(install_world_controller_gate() && site[0] == 0xE9 &&
           memcmp(site, k_world_controller.pinned, k_world_controller.len) != 0);
    g_test_module = 0;
}

static void test_cloth_dt(void) {
    static u8 pkt[PKT_ACCEPTED + 8];
    u64 addr = (u64)(uintptr_t)pkt;
    InterpRegs regs = {.rdx = addr};
    float xmm[8] = {0};

    // High-FPS frame (fallback path with cloth VB interp off): uses PKT_ACCEPTED directly.
    g_cloth_interp_ok = 0;
    float dt = 1.0f / 120.0f;
    memcpy(pkt + PKT_ACCEPTED, &dt, 4);
    on_cloth(&regs, xmm);
    assert(fabsf(xmm[0] - dt) < 1e-7f);

    // Multi-tick catch-up frame (due == 2): preserves full PKT_ACCEPTED elapsed time.
    dt = 2.0f / 30.0f;
    memcpy(pkt + PKT_ACCEPTED, &dt, 4);
    on_cloth(&regs, xmm);
    assert(fabsf(xmm[0] - dt) < 1e-7f);

    // Paused (0.0f), clamped (> 0.1f), negative, and NaN inputs.
    dt = 0.0f;
    memcpy(pkt + PKT_ACCEPTED, &dt, 4);
    on_cloth(&regs, xmm);
    assert(xmm[0] == 0.0f);

    dt = 0.5f;
    memcpy(pkt + PKT_ACCEPTED, &dt, 4);
    on_cloth(&regs, xmm);
    assert(fabsf(xmm[0] - 0.1f) < 1e-7f);

    dt = -0.02f;
    memcpy(pkt + PKT_ACCEPTED, &dt, 4);
    on_cloth(&regs, xmm);
    assert(xmm[0] == 0.0f);

    dt = NAN;
    memcpy(pkt + PKT_ACCEPTED, &dt, 4);
    on_cloth(&regs, xmm);
    assert(xmm[0] == 0.0f);

    // the packet's published share wins over its accepted time, as on main
    u8 rec[0x38] = {0};
    float share = 1.0f / 240.0f;
    dt = 1.0f / 30.0f;
    memcpy(rec + REC_ACCEPTED, &dt, 4);
    memcpy(rec + REC_SHARE, &share, 4);
    memcpy(pkt + PKT_ACCEPTED, &dt, 4);
    pkt_stash_put(addr, rec, 1, 0.0f, &identity);
    on_cloth(&regs, xmm);
    assert(xmm[0] == share);
}

// An instance not captured whole keeps main's path: its transfer runs and its job steps by the packet's share.
static void test_cloth_fallback(void) {
    const u64 inst = 0x2000;
    float job = 1.0f / 30.0f;
    InterpRegs regs = {.rdi = inst, .rsi = (u64)(uintptr_t)&job};
    memset(g_cloth_ok, 0, sizeof g_cloth_ok);
    g_cloth_frame = (ClothFrameState){.should_step = 0, .step_dt = job, .share = 1.0f / 120.0f};
    assert(!on_cloth_xfer(&regs) && !on_cloth_prestep(&regs) && job == 1.0f / 120.0f && !tl_cloth_skip);
    *cloth_ok_at(inst) = inst;
    g_cloth_frame.should_step = 1;
    job = 1.0f / 30.0f;
    assert(!on_cloth_xfer(&regs) && !on_cloth_prestep(&regs) && job == 1.0f / 30.0f);
    g_cloth_frame.should_step = 0;
    assert(on_cloth_xfer(&regs));
    job = 0.0f;  // frozen stays frozen
    assert(!on_cloth_prestep(&regs) && job == 0.0f);
    memset(g_cloth_ok, 0, sizeof g_cloth_ok);
}

// The opt-out and a hook that fails part way both leave the game's code as it was.
static void test_cloth_install(void) {
    const unsigned n = sizeof k_cloth_interp_sites / sizeof *k_cloth_interp_sites;
    const u64 pages[] = {0x7F2000, 0x84D000};
    for (int i = 0; i < 2; i++)
        assert(mmap((void*)(uintptr_t)(EB + pages[i]), 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != MAP_FAILED);
    for (unsigned i = 0; i < n; i++) memcpy((void*)(uintptr_t)(EB + k_cloth_interp_sites[i].va), k_cloth_interp_sites[i].pinned, k_cloth_interp_sites[i].len);
    memcpy((void*)(uintptr_t)(EB + VA_CLOTH_MT_DT), k_cloth_mt_dt_orig, sizeof k_cloth_mt_dt_orig);
    static u8 before[2][0x1000];
    for (int i = 0; i < 2; i++) memcpy(before[i], (void*)(uintptr_t)(EB + pages[i]), 0x1000);
    g_test_module = 1;
    for (int opt_out = 1; opt_out >= 0; opt_out--) {
        if (opt_out) setenv("D1_NO_CLOTH_INTERP", "1", 1);
        else unsetenv("D1_NO_CLOTH_INTERP");
        g_test_allocs = 3;  // the fourth hook finds no room
        assert(!install_cloth_interp() && g_test_allocs == (opt_out ? 3 : -1));
        for (int i = 0; i < 2; i++) assert(!memcmp(before[i], (void*)(uintptr_t)(EB + pages[i]), 0x1000));
    }
    g_test_allocs = 100;
    assert(install_cloth_interp() && !memcmp((void*)(uintptr_t)(EB + VA_CLOTH_MT_DT), k_cloth_mt_dt_patch, sizeof k_cloth_mt_dt_patch));
    g_test_module = 0;
}

static void test_cloth_interp(void) {
    // 1. Verify 30 Hz sim-tick decision logic vs due == 0 skip and stalled/menu fallback.
    const float h = 1.0f / 30.0f;
    int seen = 0;
    u32 last_tick = 0;

    // First active frame steps once with h, no blend (snaps initial state).
    ClothFrameState cf = cloth_frame_decide(100, 0.25f, h, 1.0f / 120.0f, 0, &seen, &last_tick);
    assert(cf.should_step == 1 && cf.blend_ok == 0 && cf.snap_all == 1 && fabsf(cf.step_dt - h) < 1e-7f);

    // Intermediate due == 0 frames (same tick 100): skip sim, enable VB interpolation.
    cf = cloth_frame_decide(100, 0.50f, h, 1.0f / 120.0f, 0, &seen, &last_tick);
    assert(cf.should_step == 0 && cf.blend_ok == 1 && cf.snap_all == 0 && fabsf(cf.alpha - 0.50f) < 1e-7f);

    // Next 30 Hz sim tick (101): steps once with exact 1/30 s and blends by alpha.
    cf = cloth_frame_decide(101, 0.10f, h, 1.0f / 120.0f, 0, &seen, &last_tick);
    assert(cf.should_step == 1 && cf.blend_ok == 1 && cf.snap_all == 0 && fabsf(cf.step_dt - h) < 1e-7f);

    // Catch-up tick (due == 2: 101 -> 103): steps with 2*h.
    cf = cloth_frame_decide(103, 0.20f, h, 2.0f / 30.0f, 0, &seen, &last_tick);
    assert(cf.should_step == 1 && cf.blend_ok == 1 && cf.snap_all == 0 && fabsf(cf.step_dt - 2.0f * h) < 1e-6f);

    // Large tick jump (103 -> 120): snaps cleanly instead of smearing.
    cf = cloth_frame_decide(120, 0.40f, h, 1.0f / 60.0f, 0, &seen, &last_tick);
    assert(cf.should_step == 1 && cf.blend_ok == 0 && cf.snap_all == 1 && fabsf(cf.step_dt - h) < 1e-7f);

    // Stalled / paused (e.g. menu preview): falls back to wall pkt_dt and resets seen.
    cf = cloth_frame_decide(120, 1.0f, h, 1.0f / 240.0f, 1, &seen, &last_tick);
    assert(cf.should_step == 1 && cf.blend_ok == 0 && cf.snap_all == 1 && seen == 0 &&
           fabsf(cf.step_dt - 1.0f / 240.0f) < 1e-7f);

    // 2. Verify ClothBufSlot capture + 48-byte vertex interpolation (pos lerp, nrm/tan nlerp, .w preserved).
    memset(g_cloth_slots, 0, sizeof g_cloth_slots);
    cnt_take(&c_cloth_snaps);
    const u64 buf_key = 0x1000, inst_key = 0x2000;
    float vb[2 * CLOTH_VERT_FLTS];
    // Tick 10: vert 0 at (0,0,0), nrm (0,0,1), tan (1,0,0,-1); vert 1 at (1,2,3), nrm (1,0,0), tan (0,1,0,+1)
    float v10[2 * CLOTH_VERT_FLTS] = {
        0.0f, 0.0f, 0.0f, 1.0f,   0.0f, 0.0f, 1.0f, 0.0f,   1.0f, 0.0f, 0.0f, -1.0f,
        1.0f, 2.0f, 3.0f, 1.0f,   1.0f, 0.0f, 0.0f, 0.0f,   0.0f, 1.0f, 0.0f,  1.0f,
    };
    float v11[2 * CLOTH_VERT_FLTS] = {
        2.0f, 0.0f, 0.0f, 1.0f,   0.0f, 1.0f, 0.0f, 0.0f,   0.0f, 0.0f, 1.0f, -1.0f,
        3.0f, 4.0f, 5.0f, 1.0f,   0.0f, 1.0f, 0.0f, 0.0f,   1.0f, 0.0f, 0.0f,  1.0f,
    };

    ClothBufSlot* s = cloth_slot_find(buf_key, inst_key, 1, 1);
    assert(s != NULL);
    ClothFrameState f10 = {.tick_now = 10, .alpha = 0.0f, .should_step = 1, .blend_ok = 0, .snap_all = 1};
    memcpy(vb, v10, sizeof vb);
    cloth_slot_capture(s, inst_key, vb, 2, &f10);
    assert(fabsf(vb[0] - 0.0f) < 1e-6f && cnt_take(&c_cloth_snaps) == 1);

    // Tick 11 with alpha = 0.25: captures v11 and blends 25% from v10 -> v11.
    ClothFrameState f11 = {.tick_now = 11, .alpha = 0.25f, .should_step = 1, .blend_ok = 1, .snap_all = 0};
    memcpy(vb, v11, sizeof vb);
    cloth_slot_capture(s, inst_key, vb, 2, &f11);
    assert(fabsf(vb[0] - 0.5f) < 1e-6f && fabsf(vb[12] - 1.5f) < 1e-6f);
    assert(vb[11] == -1.0f && vb[23] == 1.0f);  // tangent handedness preserved

    // Intermediate due == 0 frame at alpha = 0.50: emits 50% blend without simulating.
    ClothFrameState f11_mid = {.tick_now = 11, .alpha = 0.50f, .should_step = 0, .blend_ok = 1, .snap_all = 0};
    memset(vb, 0, sizeof vb);
    assert(cloth_slot_emit(s, inst_key, vb, 2, &f11_mid) == 1);
    assert(fabsf(vb[0] - 1.0f) < 1e-6f && fabsf(vb[12] - 2.0f) < 1e-6f && fabsf(vb[13] - 3.0f) < 1e-6f);
    // Normal at 50% between (0,0,1) and (0,1,0) is normalized (0, 1/sqrt(2), 1/sqrt(2)).
    float inv_sqrt2 = 0.70710678f;
    assert(fabsf(vb[5] - inv_sqrt2) < 1e-5f && fabsf(vb[6] - inv_sqrt2) < 1e-5f);
    assert(vb[11] == -1.0f && vb[23] == 1.0f);

    // Teleport jump (> 7.5 m in 1 tick): snaps cleanly without smearing.
    float v12_far[2 * CLOTH_VERT_FLTS];
    memcpy(v12_far, v11, sizeof v12_far);
    v12_far[0] = 50.0f;
    ClothFrameState f12 = {.tick_now = 12, .alpha = 0.50f, .should_step = 1, .blend_ok = 1, .snap_all = 0};
    memcpy(vb, v12_far, sizeof vb);
    cloth_slot_capture(s, inst_key, vb, 2, &f12);
    assert(fabsf(vb[0] - 50.0f) < 1e-6f && cnt_take(&c_cloth_snaps) == 1);
}

static void test_deferred_lights(void) {
    memset(g_lights, 0, sizeof g_lights);
    memset(g_pkt_stash, 0, sizeof g_pkt_stash);
    cnt_take(&c_light_blends);
    cnt_take(&c_light_snaps);

    const u8 rec[0x38] = {0};
    const u64 pkt = 0x50000;
    struct {
        u32 handle;
        u32 type;
        u64 pad;
        u64 extracted;
    } slot_entry = {0};
    struct {
        u8 pad[0x20];
        u32 mode;
    } light_def = {0};
    struct {
        Xform xf;
        float active;
    } ext = {0};

    // 1. Sparrow boost scenario (mode 3): 0.85 m/tick forward, thruster light 0.70 m behind Guardian.
    // Un-interpolated light at tick T would sit +0.15 m in front of the interpolated Guardian at alpha=0.
    // With deferred light interpolation, relative offset stays exactly -0.70 m at every alpha.
    const u32 boost_handle = 0x00020042u;
    light_def.mode = 3;
    slot_entry.handle = boost_handle;
    slot_entry.extracted = (u64)(uintptr_t)&ext;

    // Tick 100 (seed)
    pkt_stash_put(pkt, rec, 100, 0.0f, &identity);
    ext.xf = (Xform){{0, 0, 0, 1}, {10.0f - 0.70f, 0.0f, 1.0f, 2.5f}};
    ext.active = 1.0f;
    InterpRegs r = {.rsi = (u64)(uintptr_t)&slot_entry, .rdx = (u64)(uintptr_t)&light_def, .rcx = pkt};
    on_light_before(&r);
    on_light_after();
    assert(fabsf(ext.xf.ps[0] - 9.30f) < 1e-6f && cnt_take(&c_light_snaps) == 1);

    // Tick 101 across due==1 (alpha=0.0) and due==0 (alpha=0.25, 0.50, 0.75)
    const float alphas[4] = {0.0f, 0.25f, 0.50f, 0.75f};
    for (int i = 0; i < 4; i++) {
        pkt_stash_put(pkt, rec, 101, alphas[i], &identity);
        ext.xf = (Xform){{0, 0, 0, 1}, {10.85f - 0.70f, 0.0f, 1.0f, 2.5f}};
        ext.active = 1.0f;
        on_light_before(&r);
        on_light_after();
        float guardian_x = 10.0f + 0.85f * alphas[i];
        float expected_light_x = guardian_x - 0.70f;
        assert(fabsf(ext.xf.ps[0] - expected_light_x) < 1e-5f);
        assert(ext.xf.ps[0] < guardian_x - 0.69f);
    }
    assert(cnt_take(&c_light_blends) == 4);

    // 2. Pulsing thruster scale (ps[3] changes on due==0) keeps live scale while still blending position.
    pkt_stash_put(pkt, rec, 101, 0.50f, &identity);
    ext.xf = (Xform){{0, 0, 0, 1}, {10.85f - 0.70f, 0.0f, 1.0f, 3.1f}};
    ext.active = 1.0f;
    on_light_before(&r);
    on_light_after();
    assert(fabsf(ext.xf.ps[0] - (10.0f + 0.85f * 0.50f - 0.70f)) < 1e-5f);
    assert(fabsf(ext.xf.ps[3] - 3.1f) < 1e-6f);
    assert(cnt_take(&c_light_blends) == 1);

    // 3. Mode 4 (animated dynamic light) also interpolates.
    const u32 anim_handle = 0x00020043u;
    light_def.mode = 4;
    slot_entry.handle = anim_handle;
    pkt_stash_put(pkt, rec, 100, 0.0f, &identity);
    ext.xf = (Xform){{0, 0, 0, 1}, {0.0f, 0.0f, 0.0f, 1.0f}};
    ext.active = 1.0f;
    on_light_before(&r);
    on_light_after();
    pkt_stash_put(pkt, rec, 101, 0.5f, &identity);
    ext.xf = (Xform){{0, 0, 0, 1}, {2.0f, 0.0f, 0.0f, 1.0f}};
    ext.active = 1.0f;
    on_light_before(&r);
    on_light_after();
    assert(fabsf(ext.xf.ps[0] - 1.0f) < 1e-6f);

    // 4. Static modes (1, 2), culled lights (active <= 0), and FP-projected lights (0x860DA2) are untouched.
    light_def.mode = 1;
    ext.xf = (Xform){{0, 0, 0, 1}, {9.0f, 0.0f, 0.0f, 1.0f}};
    on_light_before(&r);
    on_light_after();
    assert(ext.xf.ps[0] == 9.0f);

    light_def.mode = 2;
    on_light_before(&r);
    on_light_after();
    assert(ext.xf.ps[0] == 9.0f);

    light_def.mode = 3;
    ext.active = -1.0f;
    on_light_before(&r);
    on_light_after();
    assert(ext.xf.ps[0] == 9.0f);

    ext.active = 1.0f;
    on_light_before(&r);
    tl_light.fp_proj = 1;
    on_light_after();
    assert(ext.xf.ps[0] == 9.0f);

    // 5. Out-of-order late packet (dtick == -1) does not evict newer tick state.
    slot_entry.handle = boost_handle;
    pkt_stash_put(pkt, rec, 100, 0.5f, &identity);
    ext.xf = (Xform){{0, 0, 0, 1}, {50.0f, 0.0f, 0.0f, 1.0f}};
    on_light_before(&r);
    on_light_after();
    assert(ext.xf.ps[0] == 50.0f);

    // 6. Idle gap (boost turned off for 10 ticks, then back on) resets cleanly and blends on next tick.
    pkt_stash_put(pkt, rec, 111, 0.5f, &identity);
    ext.xf = (Xform){{0, 0, 0, 1}, {30.0f, 0.0f, 0.0f, 2.5f}};
    on_light_before(&r);
    on_light_after();
    assert(fabsf(ext.xf.ps[0] - 30.0f) < 1e-6f);
    pkt_stash_put(pkt, rec, 112, 0.5f, &identity);
    ext.xf = (Xform){{0, 0, 0, 1}, {30.85f, 0.0f, 0.0f, 2.5f}};
    on_light_before(&r);
    on_light_after();
    assert(fabsf(ext.xf.ps[0] - 30.425f) < 1e-5f);

    // 7. Single-tick teleport (> 7.5 m) quarantines cleanly without smearing across the cut.
    pkt_stash_put(pkt, rec, 113, 0.5f, &identity);
    ext.xf = (Xform){{0, 0, 0, 1}, {100.0f, 0.0f, 0.0f, 2.5f}};
    on_light_before(&r);
    on_light_after();
    assert(fabsf(ext.xf.ps[0] - 100.0f) < 1e-6f);
    pkt_stash_put(pkt, rec, 114, 0.5f, &identity);
    ext.xf = (Xform){{0, 0, 0, 1}, {100.85f, 0.0f, 0.0f, 2.5f}};
    on_light_before(&r);
    on_light_after();
    assert(fabsf(ext.xf.ps[0] - 100.85f) < 1e-6f);  // quarantine tick holds live pose
    pkt_stash_put(pkt, rec, 115, 0.5f, &identity);
    ext.xf = (Xform){{0, 0, 0, 1}, {101.70f, 0.0f, 0.0f, 2.5f}};
    on_light_before(&r);
    on_light_after();
    assert(fabsf(ext.xf.ps[0] - 101.275f) < 1e-5f);  // blends smoothly again

    // 8. A light whose 3D position already varies within due==0 is left untouched.
    const u32 var_handle = 0x00020044u;
    slot_entry.handle = var_handle;
    pkt_stash_put(pkt, rec, 120, 0.0f, &identity);
    ext.xf = (Xform){{0, 0, 0, 1}, {1.0f, 0.0f, 0.0f, 1.0f}};
    on_light_before(&r);
    on_light_after();
    pkt_stash_put(pkt, rec, 120, 0.5f, &identity);
    ext.xf = (Xform){{0, 0, 0, 1}, {1.25f, 0.0f, 0.0f, 1.0f}};
    on_light_before(&r);
    on_light_after();
    assert(fabsf(ext.xf.ps[0] - 1.25f) < 1e-6f);
    pkt_stash_put(pkt, rec, 121, 0.5f, &identity);
    ext.xf = (Xform){{0, 0, 0, 1}, {1.50f, 0.0f, 0.0f, 1.0f}};
    on_light_before(&r);
    on_light_after();
    assert(fabsf(ext.xf.ps[0] - 1.50f) < 1e-6f);
}

// D1_NO_LIGHT_INTERP opt-out, byte mismatch, and partial-install failure all leave both sites untouched.
static void test_light_install(void) {
    const unsigned n = sizeof k_light_sites / sizeof *k_light_sites;
    const u64 pages[] = {0x1063000, 0x860000};
    for (int i = 0; i < 2; i++)
        assert(mmap((void*)(uintptr_t)(EB + pages[i]), 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != MAP_FAILED);
    for (unsigned i = 0; i < n; i++)
        memcpy((void*)(uintptr_t)(EB + k_light_sites[i].va), k_light_sites[i].pinned, k_light_sites[i].len);
    static u8 before[2][0x1000];
    for (int i = 0; i < 2; i++) memcpy(before[i], (void*)(uintptr_t)(EB + pages[i]), 0x1000);
    g_test_module = 1;

    // 1. Opt-out leaves both sites untouched without consuming any allocations.
    setenv("D1_NO_LIGHT_INTERP", "1", 1);
    g_test_allocs = 10;
    assert(!install_light_interp() && g_test_allocs == 10);
    for (int i = 0; i < 2; i++) assert(!memcmp(before[i], (void*)(uintptr_t)(EB + pages[i]), 0x1000));
    unsetenv("D1_NO_LIGHT_INTERP");

    // 2. Byte mismatch on the second site prevents hooking the first.
    *(u8*)(uintptr_t)(EB + k_light_sites[1].va) ^= 0xFF;
    g_test_allocs = 10;
    assert(!install_light_interp() && g_test_allocs == 10);
    assert(!memcmp(before[0], (void*)(uintptr_t)(EB + pages[0]), 0x1000));
    *(u8*)(uintptr_t)(EB + k_light_sites[1].va) ^= 0xFF;

    // 3. Partial-install failure rolls back the first site completely.
    g_test_allocs = 1;
    assert(!install_light_interp() && g_test_allocs == -1);
    for (int i = 0; i < 2; i++) assert(!memcmp(before[i], (void*)(uintptr_t)(EB + pages[i]), 0x1000));

    // 4. Normal install patches both sites.
    g_test_allocs = 10;
    assert(install_light_interp());
    for (unsigned i = 0; i < n; i++)
        assert(memcmp((void*)(uintptr_t)(EB + k_light_sites[i].va), k_light_sites[i].pinned, k_light_sites[i].len) != 0);
    g_test_module = 0;
}

static void test_shader_time_and_wind_gust(void) {
    const float h = 1.0f / 30.0f;
    ShaderTimeState st = {0};
    u64 now = 1000000000ull;
    const u64 dt100 = 10000000ull; // 10 ms (100 FPS)

    // Normal 100 FPS advance: strictly monotonic.
    float t0 = 100.0f * h + shader_time_step(&st, 100, h, 0.25f, 0, now);
    now += dt100;
    float t1 = 100.0f * h + shader_time_step(&st, 100, h, 0.55f, 0, now);
    now += dt100;
    float t2 = 100.0f * h + shader_time_step(&st, 100, h, 0.85f, 0, now);
    assert(t1 > t0 && t2 > t1);

    // Race B: kept_fraction wrapped (0.15) BEFORE sim_tick incremented (still 100).
    // Shader time must NEVER go backwards!
    now += dt100;
    float t3 = 100.0f * h + shader_time_step(&st, 100, h, 0.15f, 0, now);
    assert(t3 >= t2 && t3 <= 101.0f * h + 1e-5f);
    now += dt100;
    float t4 = 101.0f * h + shader_time_step(&st, 101, h, 0.45f, 0, now);
    assert(t4 >= t3);

    // Race A: sim_tick incremented (102) BEFORE kept_fraction wrapped (still 0.90).
    // Must advance smoothly by ~wall time rather than spiking +1 tick early.
    now += dt100;
    float t5 = 102.0f * h + shader_time_step(&st, 102, h, 0.90f, 0, now);
    assert(t5 >= t4 && (t5 - t4) < 0.025f);
    now += dt100;
    float t6 = 102.0f * h + shader_time_step(&st, 102, h, 0.35f, 0, now);
    assert(t6 >= t5);

    // Pause / stall must hold continuous time instead of snapping backwards to integer tick.
    now += dt100;
    float t7 = 102.0f * h + shader_time_step(&st, 102, h, 0.0f, 1, now);
    assert(t7 >= t6 - 1e-6f);

    // Map reset (large negative tick jump) snaps cleanly to the new timeline.
    now += dt100;
    float t_reset = 5.0f * h + shader_time_step(&st, 5, h, 0.25f, 0, now);
    assert(fabsf(t_reset - 5.25f * h) < 1e-5f);

    // Wrap helper keeps cyclic shader timers in [0, period).
    assert(fabsf(wrap_time_add(0.95f, 0.10f, 1.0f) - 0.05f) < 1e-5f);
    assert(fabsf(wrap_time_add(28799.98f, 0.05f, 28800.0f) - 0.03f) < 1e-3f);

    // SpeedTree::CWind::Gust threshold scaling:
    //  - 30 FPS (dt = 1/30): exact PS4 stock threshold (dt * freq * 0.01).
    //  - 100 FPS (dt = 1/100): scaled by 30 * dt = 0.3x so gusts/sec matches 30 Hz.
    //  - Negative or zero dt: always < rand_val (suppresses spurious 99.9% gust bug).
    float freq = 0.5f;
    float th30 = wind_gust_threshold(1.0f / 30.0f, freq, 0.0f);
    assert(fabsf(th30 - (1.0f / 30.0f) * freq * 0.01f) < 1e-7f);
    float th100 = wind_gust_threshold(0.01f, freq, 0.0f);
    assert(fabsf(th100 - 0.01f * freq * 0.01f * 0.3f) < 1e-7f);
    float r_neg = -0.015f;
    assert(wind_gust_threshold(-0.025f, freq, r_neg) < r_neg);
    assert(wind_gust_threshold(0.0f, freq, 0.0f) < 0.0f);
}

static void test_wall_clock_alpha(void) {
    const float h = 1.0f / 30.0f;
    const u64 ms = 1000000ull;
    WallAlphaState st = {0};
    u64 t0 = 10000000000ull;

    // Anchor tick 100 at t0 with kept_fraction = 0.05.
    wall_alpha_anchor(&st, 100, 0.05f, t0);

    // Pre-sleep vs post-sleep extract_begin() hold: 8 ms sleep after Game:Main wrote raw_kf=0.05
    // must advance pkt_alpha by +8 ms / 33.33 ms = +0.24 (total ~0.29), matching post-sleep wall time.
    float a0 = wall_alpha_eval(&st, 100, h, 1.0f, 0.05f, 0, 0, 1, t0 + 1 * ms);
    float a1 = wall_alpha_eval(&st, 100, h, 1.0f, 0.05f, 0, 0, 1, t0 + 9 * ms);
    assert(fabsf(a0 - 0.08f) < 0.01f);
    assert(fabsf(a1 - 0.32f) < 0.01f);
    assert(a1 > a0);

    // Monotonic advancement across a 30 Hz boundary even when kept_fraction wraps early (Race B).
    float a2 = wall_alpha_eval(&st, 100, h, 1.0f, 0.02f, 0, 0, 1, t0 + 32 * ms);
    assert(a2 >= 0.99f && a2 <= 1.0f);
    // sim_tick advances to 101 BEFORE publish_dir_run anchors 101: wall phase stays smooth.
    float a3 = wall_alpha_eval(&st, 101, h, 1.0f, 0.02f, 0, 0, 1, t0 + 34 * ms);
    assert(a3 >= 0.0f && a3 < 0.15f);
    assert(101.0 + a3 >= 100.0 + a2 - 1e-6);

    // Anchor tick 101 and test slow-mo (time_scale = 0.5).
    wall_alpha_anchor(&st, 101, 0.10f, t0 + 35 * ms);
    float as0 = wall_alpha_eval(&st, 101, h, 0.5f, 0.10f, 0, 0, 1, t0 + 35 * ms);
    float as1 = wall_alpha_eval(&st, 101, h, 0.5f, 0.10f, 0, 0, 1, t0 + 45 * ms);
    assert(fabsf((as1 - as0) - 0.15f) < 0.01f);

    // Pause (paused=1 or time_scale=0) freezes wall advancement cleanly.
    float ap0 = wall_alpha_eval(&st, 101, h, 1.0f, 0.10f, 1, 0, 1, t0 + 55 * ms);
    float ap1 = wall_alpha_eval(&st, 101, h, 1.0f, 0.10f, 1, 0, 1, t0 + 75 * ms);
    assert(fabsf(ap0 - as1) < 1e-5f && fabsf(ap1 - ap0) < 1e-5f);

    // REC_LAST == 0 or stalled -> 1.0f and resets monotonic state cleanly.
    assert(wall_alpha_eval(&st, 101, h, 1.0f, 0.25f, 0, 0, 0, t0 + 80 * ms) == 1.0f);
    assert(!st.valid);
    assert(wall_alpha_eval(&st, 101, h, 1.0f, 0.25f, 0, 1, 1, t0 + 85 * ms) == 1.0f);
    assert(!st.valid);

    // Fallback without anchor (Race A: sim_tick incremented before kept_fraction wrapped).
    WallAlphaState st2 = {0};
    float f0 = wall_alpha_eval(&st2, 200, h, 1.0f, 0.75f, 0, 0, 1, t0);
    float f1 = wall_alpha_eval(&st2, 201, h, 1.0f, 0.90f, 0, 0, 1, t0 + 10 * ms);
    assert(fabsf(f0 - 0.75f) < 1e-5f);
    assert(f1 >= 0.0f && f1 < 0.20f); // advanced smoothly by ~0.30 ticks, not +1.15

    // Steady extract_begin() wait phase offset: 100 FPS (10 ms/frame) with 8 ms extract sleep.
    // Without subtracting steady-state phase_lag_ns, frame 4 (t_main=30 ms, t_wake=38 ms) clamps
    // early to 1.00 before tick 101 publishes; with phase_lag_ns it sweeps [0.05..0.95] cleanly.
    WallAlphaState st3 = {0};
    u64 base = 20000000000ull;
    double prev_cont = 0.0;
    u32 sim_tick = 500;
    double acc = 0.05;
    wall_alpha_anchor(&st3, sim_tick, (float)acc, base);
    for (int f = 0; f < 10; f++) {
        u64 t_main = base + (u64)f * 10 * ms;
        if (f > 0) {
            acc += 10.0 / (1000.0 / 30.0);
            if (acc >= 1.0) {
                acc -= 1.0;
                sim_tick++;
                wall_alpha_anchor(&st3, sim_tick, (float)acc, t_main);
            }
        }
        // Simulate one skipped extract (wait=0) at f==6 and steady 8 ms wait on all other frames.
        u64 wait_ns = (f == 6) ? 0ull : 8 * ms;
        u64 t_wake = t_main + wait_ns;
        wall_alpha_note_wait(&st3, wait_ns, h);
        float a = wall_alpha_eval(&st3, sim_tick, h, 1.0f, (float)acc, 0, 0, 1, t_wake);
        assert(a >= 0.0f && a < 0.99f); // zero early 1.0 plateau across all 10 frames / 3 ticks
        double cont = (double)sim_tick + (double)a;
        if (f > 0) {
            assert(cont >= prev_cont - 1e-6); // strictly monotonic even on wait=0 skip frame
            if (f != 6 && f != 7) {
                double step = cont - prev_cont;
                assert(fabs(step - 0.30) < 0.02); // uniform 10 ms / 33.33 ms = 0.30 tick steps
            }
        }
        prev_cont = cont;
    }
    // Decays smoothly back to 0 when extract turns off.
    for (int i = 0; i < 120; i++) wall_alpha_note_wait(&st3, 0, h);
    assert(st3.phase_lag_ns == 0.0);

    // Coherent packed view phase publication for rigid_alpha.
    atomic_store_explicit(&g_view_phase_packed, pack_view_phase(300, 0.625f), memory_order_release);
    atomic_store_explicit(&g_view_phase_valid, 1, memory_order_release);
    u32 pt = 0;
    float pa = 0.0f;
    assert(load_view_phase(300, &pt, &pa) && pt == 300 && fabsf(pa - 0.625f) < 1e-6f);
    assert(load_view_phase(301, &pt, &pa) && pt == 300 && fabsf(pa - 0.625f) < 1e-6f);
    assert(!load_view_phase(305, &pt, &pa)); // stale >1 tick rejected cleanly
    atomic_store_explicit(&g_view_phase_valid, 0, memory_order_release);
}

static void test_third_person_orbit_late_latch(void) {
    const float k_half_pi = 1.57079632679f;
    CamPose cam = {
        .pos = {7.0f, 20.0f, 2.0f},
        .fwd = {1.0f, 0.0f, 0.0f},
        .up  = {0.0f, 0.0f, 1.0f},
        .fov = 1.2f,
        .pivot = {10.0f, 20.0f, 2.0f},
        .arm_len = 3.0f,
        .col_frac = 1.0f,
        .has_pivot = 1,
    };

    // 90-degree yaw orbit around pivot: camera moves to (10, 17, 2) and looks along +Y.
    CamPose orb = cam;
    rotate_cam_late_3p(&orb, k_half_pi, 0.0f);
    float exp_fwd[3] = {0.0f, 1.0f, 0.0f};
    float exp_pos[3] = {10.0f, 17.0f, 2.0f};
    near3(orb.fwd, exp_fwd);
    near3(orb.pos, exp_pos);

    // Pitch orbit maintains constant arm radius (3.0 m) and keeps camera aimed at pivot.
    CamPose pitched = cam;
    assert(rotate_cam_late_3p(&pitched, 0.0f, 0.5f) == 1);
    float arm[3] = {pitched.pos[0] - pitched.pivot[0], pitched.pos[1] - pitched.pivot[1],
                    pitched.pos[2] - pitched.pivot[2]};
    assert(fabsf(sqrtf(dot3(arm, arm)) - 3.0f) < 1e-5f);
    float dot_aim = dot3(arm, pitched.fwd) / 3.0f;
    assert(fabsf(dot_aim - (-1.0f)) < 1e-4f);

    // Collision pullback safety (col_frac < 0.95): large flick clamped so camera cannot swing into wall.
    CamPose tight = cam;
    tight.pos[0] = 8.8f; // pulled in to 1.2 m
    tight.arm_len = 1.2f;
    tight.col_frac = 0.4f;
    rotate_cam_late_3p(&tight, 2.5f, 0.0f);
    float yaw_applied = atan2f(tight.fwd[1], tight.fwd[0]);
    assert(fabsf(yaw_applied - 0.65f) < 1e-4f);
    float tarm[3] = {tight.pos[0] - tight.pivot[0], tight.pos[1] - tight.pivot[1],
                     tight.pos[2] - tight.pivot[2]};
    assert(fabsf(sqrtf(dot3(tarm, tarm)) - 1.2f) < 1e-4f);

    // 3P blend_mouse_cam: rotating prev around prev.pivot eliminates double-counting and snap-back.
    CamPose cur = cam;
    rotate_cam_late_3p(&cur, 0.8f, -0.25f);
    for (int sub = 0; sub <= 4; sub++) {
        CamPose out;
        blend_mouse_cam(&cam, &cur, sub * 0.25f, 0.8f, -0.25f, &out);
        near3(out.fwd, cur.fwd);
        near3(out.up, cur.up);
        near3(out.pos, cur.pos);
    }

    // A camera already steeper than the 3P limit must not jump back to it.
    CamPose steep = cam;
    rotate_cam_late(&steep, 0.0f, 1.45f);
    CamPose held = steep;
    assert(rotate_cam_late_3p(&held, 0.0f, 0.01f) == 0);
    near3(held.fwd, steep.fwd);

    // An observer update without the 3P join drops the pivot; one with it keeps it.
    g_obs_pivot.valid = g_obs_seen = 1;
    obs_update_done();
    assert(obs_pivot_active());
    obs_update_done();
    assert(!obs_pivot_active());
}

#ifdef __linux__
static void* cui_sync_worker(void* arg) {
    u64 pkt = (u64)(uintptr_t)arg;
    on_cui_x4_before(pkt);
    return NULL;
}
#endif

static void test_hud_projection_sync(void) {
    // Enemy nameplate 3D world-position interpolation on local stack copy.
    HudTargetSlot slot = {0};
    float p[3] = {10.0f, 2.0f, 1.0f};
    hud_target_step(&slot, 42, p, 10, 0.5f); // first frame: quarantine snap
    assert(fabsf(p[0] - 10.0f) < 1e-5f);

    p[0] = 12.0f;
    hud_target_step(&slot, 42, p, 11, 0.5f); // second frame: exits quarantine cleanly
    assert(fabsf(p[0] - 12.0f) < 1e-5f);

    // Third tick: smooth interpolation across render sub-frames.
    for (int sub = 1; sub <= 3; sub++) {
        float a = sub * 0.25f;
        float q[3] = {14.0f, 2.0f, 1.0f};
        hud_target_step(&slot, 42, q, 12, a);
        assert(fabsf(q[0] - (12.0f + 2.0f * a)) < 1e-5f);
    }

    // Teleport (>15 m in 1 tick) snaps cleanly instead of smearing across the screen.
    float tp[3] = {80.0f, 2.0f, 1.0f};
    hud_target_step(&slot, 42, tp, 13, 0.25f);
    assert(fabsf(tp[0] - 80.0f) < 1e-5f);

    // Slot reuse by a different enemy handle snaps cleanly.
    float other[3] = {-5.0f, 3.0f, 1.0f};
    hud_target_step(&slot, 99, other, 13, 0.25f);
    assert(fabsf(other[0] - (-5.0f)) < 1e-5f);

    // A new timeline (ticks start again) starts fresh; a slightly late draw changes nothing.
    float late[3] = {-4.0f, 3.0f, 1.0f};
    hud_target_step(&slot, 99, late, 12, 0.25f);
    assert(slot.last_tick == 13);
    hud_target_step(&slot, 99, late, 2, 0.25f);
    assert(slot.last_tick == 2 && fabsf(late[0] + 4.0f) < 1e-5f);

#ifdef __linux__
    // X4 CUI sync waits for X2 view completion and skips non-world packets cleanly.
    static u8 fake_pkt[0x20000];
    memset(fake_pkt, 0, sizeof fake_pkt);
    u64 pkt = (u64)(uintptr_t)fake_pkt;
    g_hud_proj_sync = 1;
    __atomic_store_n(&g_dir_stalled, 0, __ATOMIC_RELEASE);
    atomic_store_explicit(&g_x2_done_packet, 0, memory_order_release);
    cnt_take(&c_hud_waits);

    // Non-world packet ([pkt+0x1FC48] == 0): must NOT wait.
    on_cui_x4_before(pkt);
    assert(cnt_take(&c_hud_waits) == 0);

    // World packet ([pkt+0x1FC48] == 1): blocks until X2 publishes completion.
    fake_pkt[0x1FC48] = 1;
    pthread_t th;
    assert(pthread_create(&th, NULL, cui_sync_worker, (void*)(uintptr_t)pkt) == 0);
    while (__atomic_load_n(&c_hud_waits, __ATOMIC_RELAXED) == 0) sched_yield();
    x2_view_publish_done(pkt);
    assert(pthread_join(th, NULL) == 0);
    assert(cnt_take(&c_hud_waits) == 1);

    // Already completed packet: returns immediately with zero wait.
    on_cui_x4_before(pkt);
    assert(cnt_take(&c_hud_waits) == 0);
    x2_view_invalidate(pkt);
    assert(atomic_load_explicit(&g_x2_done_packet, memory_order_acquire) == 0);

    // A helper job inside the counter gate must not wait: X2 may wait for that gate.
    tl_in_world_flip = 1;
    on_cui_x4_before(pkt);
    tl_in_world_flip = 0;
    assert(cnt_take(&c_hud_waits) == 0);

    // Eight waits in a row that run out switch the wait off.
    for (int i = 0; i < 8; i++) on_cui_x4_before(pkt);
    assert(cnt_take(&c_hud_waits) == 8 && !atomic_load(&g_x4_sync));
    on_cui_x4_before(pkt);
    assert(cnt_take(&c_hud_waits) == 0);
    atomic_store(&g_x4_sync, 1);
    atomic_store(&g_x4_misses, 0);
#endif
}

int main(void) {
    test_trampoline_keeps_ymm();
    test_director_gating();
    test_world_controller_gating();
    test_world_controller_install();
    test_cloth_dt();
    test_cloth_interp();
    test_cloth_fallback();
    test_cloth_install();
    test_deferred_lights();
    test_light_install();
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
    tl_live = end;
    tl_serve = 1;
    float vis[6] = {0, end.fov, end.fp_fov}, fov = end.fov;
    tl_vis_out = (u64)vis;
    on_vis_after();
    on_fov_after(&fov);
    assert(vis[1] == 1.125f && fov == vis[1] && vis[2] == 0.8125f);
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
    test_shader_time_and_wind_gust();
    test_wall_clock_alpha();
    test_third_person_orbit_late_latch();
    test_hud_projection_sync();
    puts("rigid, particle attachment, pose ownership, packet reuse, ADS, wall-alpha, 3P orbit, HUD sync and swipe interpolation passed");
    return 0;
}
