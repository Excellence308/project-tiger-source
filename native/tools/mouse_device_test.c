// SPDX-License-Identifier: GPL-2.0-or-later
// Verify explicit active-input-device state (KBM vs GAMEPAD, no wall-clock decay) in d1mouse.c
// and atomic teleport queuing / Game:Main tick execution in d1tele.c.
#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#include "../src/d1mouse.c"
#include "../src/d1tele.c"

D1Settings g_set = {.mouse = 1, .look_sens = 1.0f, .ads_mult = 1.0f, .cursor_sens = 1.0f};
void d1_log(const char* fmt, ...) { (void)fmt; }
int d1_mem_valid(u64 addr, u64 len) { return addr >= 0x10000 && len != 0; }
Module* d1_module_by_addr(u64 addr) { (void)addr; return NULL; }
u8* d1_near_alloc(u64 near, u32 n) { (void)near; (void)n; return NULL; }
u8* d1_near_rw_alloc(u64 near, u32 n) { (void)near; (void)n; return NULL; }
void d1_detour_track_code(u64 addr, u32 n) { (void)addr; (void)n; }
int d1_detour(u64 va, const u8* span, u32 len, void (*cb)(u64* regs, float* xmm)) {
    (void)va; (void)span; (void)len; (void)cb; return 0;
}

static void test_active_device(void) {
    // Map synthetic eboot data pages for VA_LOOK_STATE_PTR (0x273EB28) and VA_PLAYER0_INPUT (0x273EFE0).
    u64 data_page = (EB + VA_LOOK_STATE_PTR) & ~0xFFFull;
    void* p = mmap((void*)data_page, 8192, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    assert(p == (void*)data_page);

    _Alignas(16) u8 look_state[0x200];
    memset(look_state, 0, sizeof look_state);
    u64 ls_addr = (u64)(uintptr_t)look_state;
    memcpy((void*)(EB + VA_LOOK_STATE_PTR), &ls_addr, 8);

    // Synthetic stack frame for on_assist / on_recenter / on_pitch_spring.
    _Alignas(16) u8 stack[0x500];
    memset(stack, 0, sizeof stack);
    u64 rbp = (u64)(uintptr_t)(stack + 0x400);
    u64 p0_in = EB + VA_PLAYER0_INPUT;
    memcpy((void*)(rbp - 0x348), &p0_in, 8);
    u64 zero64 = 0;
    memcpy((void*)(rbp - 0x248), &zero64, 8);

    u64 regs_assist[16] = {0};
    regs_assist[11] = rbp;

    u64 regs_recenter[16] = {0};
    regs_recenter[2] = ls_addr;  // r14
    regs_recenter[3] = 0;        // r13
    regs_recenter[11] = rbp;

    u64 regs_spring[16] = {0};
    regs_spring[2] = ls_addr;                     // r14
    regs_spring[3] = ls_addr + LOOK_PITCH_OFFSET; // r13
    regs_spring[11] = rbp;

    float xmm[128] = {0};

    // 1. Initial NONE state: controller assist, recenter, and pitch spring stay untouched.
    assert(d1_input_active_device() == D1_INPUT_DEV_NONE);
    float a0 = 0.75f, a1 = 0.5f, rec = 0.25f, spr = 0.6f;
    memcpy((void*)(rbp - 0x58), &a0, 4);
    memcpy((void*)(rbp - 0x54), &a1, 4);
    memcpy((void*)(rbp - 0x280), &rec, 4);
    look_state[LOOK_RECENTER_OFF] = 1;
    memcpy((void*)(rbp - 0x260), &spr, 4);
    on_assist(regs_assist, xmm);
    on_recenter(regs_recenter, xmm);
    on_pitch_spring(regs_spring, xmm);
    assert(*(float*)(rbp - 0x58) == 0.75f && *(float*)(rbp - 0x54) == 0.5f);
    assert(*(float*)(rbp - 0x280) == 0.25f && look_state[LOOK_RECENTER_OFF] == 1);
    assert(*(float*)(rbp - 0x260) == 0.6f);

    // 2. Mouse input switches active device to KBM; even with tl_lp.mouse_pass == 0 (mouse held
    //    completely still, zero wall-clock expiry), assist/recenter/spring remain suppressed!
    d1_mouse_add(1.0f, 0.0f);
    assert(d1_input_active_device() == D1_INPUT_DEV_KBM);
    tl_lp.mouse_pass = 0;
    on_assist(regs_assist, xmm);
    on_recenter(regs_recenter, xmm);
    on_pitch_spring(regs_spring, xmm);
    assert(*(float*)(rbp - 0x58) == 0.0f && *(float*)(rbp - 0x54) == 0.0f);
    assert(*(float*)(rbp - 0x280) == 0.0f && look_state[LOOK_RECENTER_OFF] == 0);
    assert(*(float*)(rbp - 0x260) == 0.0f);

    // 3. Gamepad input switches active device to GAMEPAD; assist/recenter/spring re-engage immediately.
    d1_input_note_device(D1_INPUT_DEV_GAMEPAD);
    assert(d1_input_active_device() == D1_INPUT_DEV_GAMEPAD);
    memcpy((void*)(rbp - 0x58), &a0, 4);
    memcpy((void*)(rbp - 0x54), &a1, 4);
    memcpy((void*)(rbp - 0x280), &rec, 4);
    look_state[LOOK_RECENTER_OFF] = 1;
    memcpy((void*)(rbp - 0x260), &spr, 4);
    on_assist(regs_assist, xmm);
    on_recenter(regs_recenter, xmm);
    on_pitch_spring(regs_spring, xmm);
    assert(*(float*)(rbp - 0x58) == 0.75f && *(float*)(rbp - 0x54) == 0.5f);
    assert(*(float*)(rbp - 0x280) == 0.25f && look_state[LOOK_RECENTER_OFF] == 1);
    assert(*(float*)(rbp - 0x260) == 0.6f);

    // 4. Keyboard input switches back to KBM even without mouse motion.
    d1_input_note_device(D1_INPUT_DEV_KBM);
    assert(d1_input_active_device() == D1_INPUT_DEV_KBM);
    on_assist(regs_assist, xmm);
    on_recenter(regs_recenter, xmm);
    on_pitch_spring(regs_spring, xmm);
    assert(*(float*)(rbp - 0x58) == 0.0f && *(float*)(rbp - 0x280) == 0.0f && *(float*)(rbp - 0x260) == 0.0f);

    // 5. Menu open suppresses recenter/spring overrides while keeping device state intact.
    g_installed = 1;
    g_cursor_ms = now_ms();
    memcpy((void*)(rbp - 0x280), &rec, 4);
    look_state[LOOK_RECENTER_OFF] = 1;
    on_recenter(regs_recenter, xmm);
    assert(*(float*)(rbp - 0x280) == 0.25f && look_state[LOOK_RECENTER_OFF] == 1);
    assert(d1_input_active_device() == D1_INPUT_DEV_KBM);
    g_cursor_ms = 0;

    // 6. Queued teleport does not execute until d1_tele_tick() runs.
    //    Point EB + 0x273EA80 (mapped above!) to 0 so tele_apply_now cleanly reports "no player".
    u64 zero_pool = 0;
    memcpy((void*)(EB + 0x273EA80), &zero_pool, 8);
    char st[128] = {0};
    assert(d1_tele_tick() == 0);
    d1_teleport(10.0f, st, sizeof st);
    assert(strstr(st, "queued") != NULL);
    assert(d1_tele_tick() == 1);
    assert(d1_tele_tick() == 0);
    assert(d1_tele_status(st, sizeof st));
    assert(strstr(st, "no player") != NULL);
}

int main(void) {
    test_active_device();
    puts("Explicit active input device and queued teleport tick passed");
    return 0;
}
