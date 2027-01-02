// SPDX-License-Identifier: GPL-2.0-or-later
// Verify W^X detour enforcement (never RWX, sealed RX after boot patching, RW-only near data,
// d1_code_poke back to RX), full 256-bit YMM0..15 preservation across detour.c and d1interp.c
// trampolines, and on-thread teleport queueing/gating in d1tele.c.
#define _GNU_SOURCE
#ifdef NDEBUG
#error This standalone regression requires assertions; compile with -UNDEBUG.
#endif
#include <assert.h>
#include <inttypes.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include "../src/detour.c"
#include "../src/d1interp.c"

static u64 g_fake_base, g_fake_size;
static u64 g_tele_lo, g_tele_hi;

int d1_mem_valid(u64 addr, u64 len) { return addr && len; }
void d1_log(const char* fmt, ...) { (void)fmt; }
int d1_rate_sim(void) { return 30; }
int d1_flip_immediate(void) { return 1; }
void d1_mouse_latch_tick(float* y, float* p, int r) { (void)r; if (y) *y = 0; if (p) *p = 0; }
u64 d1_mouse_pending_angles(float* py, float* pp, float* fy, float* fp, int* a) {
    *py = *pp = *fy = *fp = 0;
    *a = 0;
    return 0;
}
int d1_mouse_look_active(void) { return 0; }
int d1_mouse_refresh_angles(u64 g, float* y, float* p) { (void)g; (void)y; (void)p; return 0; }
int d1_render_cap(void) { return 0; }
int d1_rate_current(void) { return 0; }
int d1_ui_open(void) { return 0; }
void d1_play_tick(void) {}
void d1_teleport(float metres, char* status, int n);
int d1_teleport_on(void);

Module* d1_module_by_addr(u64 addr) {
    static Module m;
    if (addr >= g_fake_base && addr < g_fake_base + g_fake_size) return &m;
    if (g_tele_lo && addr >= g_tele_lo && addr < g_tele_hi) return &m;
    return NULL;
}

static int maps_perms_for(u64 addr, char perms[5]) {
    FILE* f = fopen("/proc/self/maps", "r");
    assert(f);
    char line[512];
    int found = 0;
    while (fgets(line, sizeof line, f)) {
        unsigned long long lo = 0, hi = 0;
        char p[5] = {0};
        if (sscanf(line, "%llx-%llx %4s", &lo, &hi, p) == 3) {
            if (addr >= lo && addr < hi) {
                memcpy(perms, p, 5);
                found = 1;
                break;
            }
        }
    }
    fclose(f);
    return found;
}

static int g_detour_hits;
static float g_seen_xmm0;

// Deliberately clobber all 16 YMM registers (both lower and upper 128-bit lanes) inside the callback.
__attribute__((target("avx"), noinline))
static void clobber_all_ymm(void) {
    __asm__ volatile(
        "vpcmpeqd %%ymm0, %%ymm0, %%ymm0\n"
        "vpcmpeqd %%ymm1, %%ymm1, %%ymm1\n"
        "vpcmpeqd %%ymm2, %%ymm2, %%ymm2\n"
        "vpcmpeqd %%ymm3, %%ymm3, %%ymm3\n"
        "vpcmpeqd %%ymm4, %%ymm4, %%ymm4\n"
        "vpcmpeqd %%ymm5, %%ymm5, %%ymm5\n"
        "vpcmpeqd %%ymm6, %%ymm6, %%ymm6\n"
        "vpcmpeqd %%ymm7, %%ymm7, %%ymm7\n"
        "vpcmpeqd %%ymm8, %%ymm8, %%ymm8\n"
        "vpcmpeqd %%ymm9, %%ymm9, %%ymm9\n"
        "vpcmpeqd %%ymm10, %%ymm10, %%ymm10\n"
        "vpcmpeqd %%ymm11, %%ymm11, %%ymm11\n"
        "vpcmpeqd %%ymm12, %%ymm12, %%ymm12\n"
        "vpcmpeqd %%ymm13, %%ymm13, %%ymm13\n"
        "vpcmpeqd %%ymm14, %%ymm14, %%ymm14\n"
        "vpcmpeqd %%ymm15, %%ymm15, %%ymm15\n"
        ::: "ymm0","ymm1","ymm2","ymm3","ymm4","ymm5","ymm6","ymm7",
            "ymm8","ymm9","ymm10","ymm11","ymm12","ymm13","ymm14","ymm15");
}

static void on_test_detour(u64* regs, float* xmm) {
    (void)regs;
    g_detour_hits++;
    g_seen_xmm0 = xmm[0];
    clobber_all_ymm();
}

// Loads 16 distinct 32-byte patterns into ymm0..ymm15, calls `fn`, stores ymm0..ymm15 into `out`.
__attribute__((target("avx"), noinline))
static void run_ymm_probe(void (*fn)(void), const u8 in[16][32], u8 out[16][32]) {
    __asm__ volatile(
        "vmovdqu 0*32(%1), %%ymm0\n"
        "vmovdqu 1*32(%1), %%ymm1\n"
        "vmovdqu 2*32(%1), %%ymm2\n"
        "vmovdqu 3*32(%1), %%ymm3\n"
        "vmovdqu 4*32(%1), %%ymm4\n"
        "vmovdqu 5*32(%1), %%ymm5\n"
        "vmovdqu 6*32(%1), %%ymm6\n"
        "vmovdqu 7*32(%1), %%ymm7\n"
        "vmovdqu 8*32(%1), %%ymm8\n"
        "vmovdqu 9*32(%1), %%ymm9\n"
        "vmovdqu 10*32(%1), %%ymm10\n"
        "vmovdqu 11*32(%1), %%ymm11\n"
        "vmovdqu 12*32(%1), %%ymm12\n"
        "vmovdqu 13*32(%1), %%ymm13\n"
        "vmovdqu 14*32(%1), %%ymm14\n"
        "vmovdqu 15*32(%1), %%ymm15\n"
        "call *%0\n"
        "vmovdqu %%ymm0, 0*32(%2)\n"
        "vmovdqu %%ymm1, 1*32(%2)\n"
        "vmovdqu %%ymm2, 2*32(%2)\n"
        "vmovdqu %%ymm3, 3*32(%2)\n"
        "vmovdqu %%ymm4, 4*32(%2)\n"
        "vmovdqu %%ymm5, 5*32(%2)\n"
        "vmovdqu %%ymm6, 6*32(%2)\n"
        "vmovdqu %%ymm7, 7*32(%2)\n"
        "vmovdqu %%ymm8, 8*32(%2)\n"
        "vmovdqu %%ymm9, 9*32(%2)\n"
        "vmovdqu %%ymm10, 10*32(%2)\n"
        "vmovdqu %%ymm11, 11*32(%2)\n"
        "vmovdqu %%ymm12, 12*32(%2)\n"
        "vmovdqu %%ymm13, 13*32(%2)\n"
        "vmovdqu %%ymm14, 14*32(%2)\n"
        "vmovdqu %%ymm15, 15*32(%2)\n"
        "vzeroupper\n"
        :
        : "r"(fn), "r"(in), "r"(out)
        : "rax","rcx","rdx","rsi","rdi","r8","r9","r10","r11","memory",
          "ymm0","ymm1","ymm2","ymm3","ymm4","ymm5","ymm6","ymm7",
          "ymm8","ymm9","ymm10","ymm11","ymm12","ymm13","ymm14","ymm15");
}

typedef struct {
    float metres;
    char status[160];
} TeleReq;

static void* tele_worker(void* arg) {
    TeleReq* req = arg;
    d1_teleport(req->metres, req->status, (int)sizeof req->status);
    return NULL;
}

static void test_on_thread_teleport(void) {
    // 1. Test-server-only gating (#1702): disabled when D1_TELEPORT is unset or != "1".
    assert(!unsetenv("D1_TELEPORT"));
    assert(!d1_teleport_on());
    char st[160] = {0};
    d1_teleport(5.0f, st, sizeof st);
    assert(strstr(st, "disabled") != NULL);
    assert(d1_tele_tick() == 0);

    assert(!setenv("D1_TELEPORT", "0", 1));
    assert(!d1_teleport_on());
    d1_teleport(5.0f, st, sizeof st);
    assert(strstr(st, "disabled") != NULL);
    assert(d1_tele_tick() == 0);

    // 2. Enabled on This PC (D1_TELEPORT=1): invalid distances are rejected without queueing.
    assert(!setenv("D1_TELEPORT", "1", 1));
    assert(d1_teleport_on());
    d1_teleport(NAN, st, sizeof st);
    assert(strstr(st, "invalid") != NULL);
    assert(d1_tele_tick() == 0);

    // 3. Synthetic Guardian memory at build-56578 offsets to verify worker thread only queues and
    //    only d1_tele_tick() on Game:Main mutates rigid body + transforms + velocity.
    const u64 tele_base = EB + 0x2647000;
    const size_t tele_len = 0x100000;
    void* mem = mmap((void*)tele_base, tele_len, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    assert(mem == (void*)tele_base);
    g_tele_lo = tele_base;
    g_tele_hi = tele_base + tele_len;

    static u8 players[16 * 0x2AF0];
    static u64 pool[2];
    static u64 obj_entries[4][4];
    static u8 unit_obj[0x400];
    static u8 phys_obj[0x300];
    static u8 tr_table[4][0x100];
    static u32 phys_handles[4];
    static u8 phys_ents[0x80];
    static u8 rigid_body[0x300];

    memset(players, 0, sizeof players);
    for (int i = 0; i < 16; i++) {
        s32 neg1 = -1;
        memcpy(players + i * 0x2AF0 + 0x34, &neg1, 4);
    }
    const u32 unit_h = (1u << 13) | 1u;
    const u32 tr_h = (1u << 13) | 2u;
    const u32 phys_h = (1u << 13) | 3u;
    s32 ctrl0 = 0;
    memcpy(players + 0x34, &ctrl0, 4);
    memcpy(players + 0x644, &unit_h, 4);
    pool[1] = (u64)(uintptr_t)players;
    u64 pool_addr = (u64)(uintptr_t)pool;
    memcpy((void*)(EB + 0x273EA80), &pool_addr, 8);

    // Object table at EB + 0x26897F0
    u64 entries_addr = (u64)(uintptr_t)obj_entries;
    u32 stride32 = 32;
    s32 mask_all = -1;
    memcpy((void*)(EB + 0x26897F0 + 8), &entries_addr, 8);
    memcpy((void*)(EB + 0x26897F0 + 0x10), &stride32, 4);
    memcpy((void*)(EB + 0x26897F0 + 0x28), &mask_all, 4);
    obj_entries[1][1] = (u64)(uintptr_t)&obj_entries[1][0] - (u64)(uintptr_t)unit_obj;
    obj_entries[3][1] = (u64)(uintptr_t)&obj_entries[3][0] - (u64)(uintptr_t)phys_obj;

    // Unit: handle at +0x24, transform handle at +0x2C, facing +X at +0x230 and +0x3A0
    memcpy(unit_obj + 0x24, &unit_h, 4);
    memcpy(unit_obj + 0x2C, &tr_h, 4);
    float facing[3] = {1.0f, 0.0f, 0.0f};
    memcpy(unit_obj + 0x230, facing, 12);
    memcpy(unit_obj + 0x3A0, facing, 12);

    // Transform table at EB + 0x2692228 / +0x2692230
    u64 tr_base = (u64)(uintptr_t)tr_table;
    u32 tr_stride = sizeof tr_table[0];
    memcpy((void*)(EB + 0x2692228), &tr_base, 8);
    memcpy((void*)(EB + 0x2692230), &tr_stride, 4);
    float pos0[3] = {10.0f, 20.0f, 30.0f};
    memcpy(tr_table[2] + 0xC0, pos0, 12);
    memcpy(tr_table[2] + 0xE0, pos0, 12);

    // Physics handle array at EB + 0x2647B88
    phys_handles[2] = phys_h;
    u64 ph_addr = (u64)(uintptr_t)phys_handles;
    memcpy((void*)(EB + 0x2647B88), &ph_addr, 8);

    // Physics entry + rigid body
    memcpy(phys_obj + 0x24, &phys_h, 4);
    memcpy(phys_obj + 0x2C, &tr_h, 4);
    phys_obj[0x220] = 0;
    u64 pe_addr = (u64)(uintptr_t)phys_ents;
    s32 rb_idx = 0, rb_cnt = 1;
    memcpy(phys_obj + 0x180, &pe_addr, 8);
    memcpy(phys_obj + 0x1F0, &rb_idx, 4);
    memcpy(phys_obj + 0x188, &rb_cnt, 4);
    u64 rb_addr = (u64)(uintptr_t)rigid_body;
    memcpy(phys_ents + 0x20, &rb_addr, 8);
    memcpy(rigid_body + 0x1C0, pos0, 12);
    float vel0[3] = {4.0f, -2.0f, 1.0f};
    memcpy(rigid_body + 0x230, vel0, 12);

    // Request teleport from a separate host thread (must only queue, never mutate Guardian memory)
    TeleReq req = {.metres = 5.0f};
    pthread_t th;
    assert(pthread_create(&th, NULL, tele_worker, &req) == 0);
    assert(pthread_join(th, NULL) == 0);
    assert(strstr(req.status, "queued") != NULL);

    float cur_rb[3], cur_tr1[3], cur_tr2[3], cur_vel[3];
    memcpy(cur_rb, rigid_body + 0x1C0, 12);
    memcpy(cur_tr1, tr_table[2] + 0xC0, 12);
    memcpy(cur_tr2, tr_table[2] + 0xE0, 12);
    memcpy(cur_vel, rigid_body + 0x230, 12);
    assert(cur_rb[0] == 10.0f && cur_tr1[0] == 10.0f && cur_tr2[0] == 10.0f && cur_vel[0] == 4.0f);

    // Execute on Game:Main tick boundary
    assert(d1_tele_tick() == 1);
    memcpy(cur_rb, rigid_body + 0x1C0, 12);
    memcpy(cur_tr1, tr_table[2] + 0xC0, 12);
    memcpy(cur_tr2, tr_table[2] + 0xE0, 12);
    memcpy(cur_vel, rigid_body + 0x230, 12);
    assert(fabsf(cur_rb[0] - 15.0f) < 1e-4f && fabsf(cur_rb[1] - 20.0f) < 1e-4f && fabsf(cur_rb[2] - 30.3f) < 1e-4f);
    assert(fabsf(cur_tr1[0] - 15.0f) < 1e-4f && fabsf(cur_tr1[2] - 30.3f) < 1e-4f);
    assert(fabsf(cur_tr2[0] - 15.0f) < 1e-4f && fabsf(cur_tr2[2] - 30.3f) < 1e-4f);
    assert(cur_vel[0] == 0.0f && cur_vel[1] == 0.0f && cur_vel[2] == 0.0f);

    assert(d1_tele_status(st, sizeof st) == 1);
    assert(strstr(st, "Moved 5 m") != NULL);

    // Drained: second tick is a no-op
    assert(d1_tele_tick() == 0);
    memcpy(cur_rb, rigid_body + 0x1C0, 12);
    assert(fabsf(cur_rb[0] - 15.0f) < 1e-4f);

    munmap(mem, tele_len);
    g_tele_lo = g_tele_hi = 0;
    assert(!unsetenv("D1_TELEPORT"));
}

int main(void) {
    // Map a synthetic guest code page at 0x400000 + 0x10000 (RW initially, just like loader.c).
    const u64 page_va = 0x10000;
    const u64 page_addr = EB + page_va;
    void* p = mmap((void*)page_addr, 4096, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    assert(p == (void*)page_addr);
    g_fake_base = page_addr;
    g_fake_size = 4096;

    // 1. Near RW allocator must be RW and NEVER executable.
    u64* rw_counter = (u64*)d1_near_rw_alloc(page_addr, 2 * sizeof(u64));
    assert(rw_counter != NULL);
    rw_counter[0] = 0;
    rw_counter[1] = 0;
    char perms[5] = {0};
    assert(maps_perms_for((u64)rw_counter, perms));
    assert(perms[0] == 'r' && perms[1] == 'w' && perms[2] == '-');

    // 2. Install a d1_detour at page_va + 0x00 (5 NOPs + ret).
    static const u8 nops5[5] = {0x90, 0x90, 0x90, 0x90, 0x90};
    u8* detour_site = (u8*)(page_addr + 0x00);
    memcpy(detour_site, nops5, 5);
    detour_site[5] = 0xC3;
    assert(d1_detour(page_va + 0x00, nops5, 5, on_test_detour));

    // Before sealing, g_guard_page must be RW and NEVER RWX!
    assert(g_guard_page != NULL);
    assert(maps_perms_for((u64)g_guard_page, perms));
    assert(perms[0] == 'r' && perms[1] == 'w' && perms[2] == '-');

    // 3. Install a d1interp.c trampoline (emit_enter / emit_leave with YMM0-15) at page_va + 0x40.
    u8* interp_site = (u8*)(page_addr + 0x40);
    memcpy(interp_site, nops5, 5);
    interp_site[5] = 0xC3;
    InterpSite test_site = {
        .name = "ymm_test", .va = page_va + 0x40, .kind = K_ENTRY,
        .id = H_DIRCALL_BEFORE, .len = 5, .pinned = {0x90, 0x90, 0x90, 0x90, 0x90}
    };
    assert(install_site(&test_site));

    // Build a custom stub using shared tramp_emit_save/tramp_emit_restore that calls clobber_all_ymm().
    u8* custom_tramp = d1_near_alloc(page_addr, 512);
    assert(custom_tramp != NULL);
    {
        u8* w = tramp_emit_save(custom_tramp);
        u64 fn = (u64)(uintptr_t)clobber_all_ymm;
        *w++ = 0x48; *w++ = 0xB8; memcpy(w, &fn, 8); w += 8; // mov rax, clobber_all_ymm
        *w++ = 0xFF; *w++ = 0xD0;                            // call rax
        w = tramp_emit_restore(w);
        *w++ = 0xC3;                                         // ret
    }

    // 4. Install pointer guards at page_va + 0x80 (D1_GUARD_RDI) and +0xA0 (D1_GUARD_RSI).
    static const u8 mov_eax_1[5] = {0xB8, 0x01, 0x00, 0x00, 0x00};
    u8* guard_site = (u8*)(page_addr + 0x80);
    memcpy(guard_site, mov_eax_1, 5);
    guard_site[5] = 0xC3;
    u8* skip_site = (u8*)(page_addr + 0x90);
    skip_site[0] = 0x31; skip_site[1] = 0xC0; skip_site[2] = 0xC3;
    assert(d1_pointer_guard(page_va + 0x80, mov_eax_1, 5, D1_GUARD_RDI, NULL, 0,
                            mov_eax_1, 5, page_va + 0x85, NULL, 0, page_va + 0x90, &rw_counter[0]));

    u8* guard_rsi_site = (u8*)(page_addr + 0xA0);
    memcpy(guard_rsi_site, mov_eax_1, 5);
    guard_rsi_site[5] = 0xC3;
    assert(d1_pointer_guard(page_va + 0xA0, mov_eax_1, 5, D1_GUARD_RSI, NULL, 0,
                            mov_eax_1, 5, page_va + 0xA5, NULL, 0, page_va + 0x90, &rw_counter[1]));

    // 5. Seal W^X!
    assert(!d1_detour_is_sealed());
    assert(d1_detour_seal() == 0);
    assert(d1_detour_is_sealed());
    assert(d1_detour_seal() == 0); // idempotent

    // Verify /proc/self/maps:
    //   - g_guard_page must be r-xp (RX, NOT writable)
    //   - patched guest page must be r-xp (RX, NOT writable)
    //   - g_near_rw_page must be rw-p (RW, NOT executable)
    assert(maps_perms_for((u64)g_guard_page, perms));
    assert(perms[0] == 'r' && perms[1] == '-' && perms[2] == 'x');
    assert(maps_perms_for(page_addr, perms));
    assert(perms[0] == 'r' && perms[1] == '-' && perms[2] == 'x');
    assert(maps_perms_for((u64)rw_counter, perms));
    assert(perms[0] == 'r' && perms[1] == 'w' && perms[2] == '-');

    // Post-seal code allocations and detours must be refused, while RW data allocation still works.
    assert(d1_near_alloc(page_addr, 32) == NULL);
    assert(!d1_detour(page_va + 0x00, nops5, 5, on_test_detour));
    assert(!d1_pointer_guard(page_va + 0x80, mov_eax_1, 5, D1_GUARD_RDI, NULL, 0,
                             mov_eax_1, 5, page_va + 0x85, NULL, 0, page_va + 0x90, &rw_counter[0]));
    u32* post_seal_rw = (u32*)d1_near_rw_alloc(page_addr, sizeof(u32));
    assert(post_seal_rw != NULL);
    *post_seal_rw = 0x12345678u;
    assert(*post_seal_rw == 0x12345678u);

    // d1_code_poke must update bytes on a sealed code page and leave it RX.
    static const u8 mov_eax_7_ret[6] = {0xB8, 0x07, 0x00, 0x00, 0x00, 0xC3};
    u8* poke_site = (u8*)(page_addr + 0xC0);
    d1_code_poke((u64)poke_site, mov_eax_7_ret, sizeof mov_eax_7_ret);
    assert(maps_perms_for(page_addr, perms));
    assert(perms[0] == 'r' && perms[1] == '-' && perms[2] == 'x');
    typedef u32 (*PokeFn)(void);
    assert(((PokeFn)(uintptr_t)poke_site)() == 7);

    // 6. Execute sealed pointer guards: null skips and increments RW counter; non-null runs normal.
    typedef u32 (*GuardFn1)(void*);
    typedef u32 (*GuardFn2)(void*, void*);
    GuardFn1 gfn1 = (GuardFn1)(uintptr_t)guard_site;
    assert(gfn1(NULL) == 0 && rw_counter[0] == 1);
    assert(gfn1(NULL) == 0 && rw_counter[0] == 2);
    assert(gfn1((void*)0x1234) == 1 && rw_counter[0] == 2);
    GuardFn2 gfn2 = (GuardFn2)(uintptr_t)guard_rsi_site;
    assert(gfn2((void*)0x1234, NULL) == 0 && rw_counter[1] == 1);
    assert(gfn2(NULL, (void*)0x1234) == 1 && rw_counter[1] == 1);

    // 7. Verify full 256-bit YMM0..15 preservation across sealed trampolines (if CPU supports AVX).
    if (__builtin_cpu_supports("avx")) {
        _Alignas(32) u8 in[16][32], out[16][32];
        for (int r = 0; r < 16; r++) {
            for (int b = 0; b < 32; b++) in[r][b] = (u8)((r + 1) * 17 + b * 3);
        }
        float expected_xmm0 = 42.25f;
        memcpy(&in[0][0], &expected_xmm0, 4);

        // (a) detour.c trampoline (callback clobbers all YMM0..15)
        memset(out, 0, sizeof out);
        run_ymm_probe((void (*)(void))(uintptr_t)detour_site, in, out);
        assert(g_detour_hits == 1 && g_seen_xmm0 == expected_xmm0);
        assert(memcmp(in, out, sizeof in) == 0);

        // (b) d1interp.c emit_enter/emit_leave trampoline
        memset(out, 0, sizeof out);
        run_ymm_probe((void (*)(void))(uintptr_t)interp_site, in, out);
        assert(memcmp(in, out, sizeof in) == 0);

        // (c) shared tramp_emit_save/tramp_emit_restore with aggressive YMM clobber
        memset(out, 0, sizeof out);
        run_ymm_probe((void (*)(void))(uintptr_t)custom_tramp, in, out);
        assert(memcmp(in, out, sizeof in) == 0);
    }

    // 8. Verify on-thread teleport execution and Test-server gating.
    test_on_thread_teleport();

    puts(__builtin_cpu_supports("avx")
             ? "W^X sealing, full 256-bit YMM0-15 trampolines, and on-thread teleport passed"
             : "W^X sealing and on-thread teleport passed (AVX unavailable, skipped YMM probe)");
    return 0;
}
