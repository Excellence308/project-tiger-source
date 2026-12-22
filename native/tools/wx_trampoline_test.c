// SPDX-License-Identifier: GPL-2.0-or-later
// Verify W^X sealing (d1_near_rw_alloc, d1_detour_seal, /proc/self/maps permissions) and
// full 256-bit YMM0..15 preservation across both detour.c and d1interp.c trampolines.
#define _GNU_SOURCE
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include "../src/detour.c"
#include "../src/d1interp.c"

_Atomic u64 d1_valid_bitmap[D1_GPU_PAGES / 64];
int d1_mem_valid(u64 addr, u64 len) { return addr && len; }
void d1_log(const char* fmt, ...) { (void)fmt; }
int d1_rate_current(void) { return 0; }
int d1_render_cap(void) { return 0; }
int d1_ui_open(void) { return 0; }
int d1_flip_immediate(void) { return 1; }
int d1_tele_tick(void) { return 0; }
void d1_mouse_latch_tick(float* y, float* p, int r) { (void)r; if (y) *y = 0; if (p) *p = 0; }
int d1_mouse_look_active(void) { return 0; }
MouseTiming d1_mouse_pending_angles(float* py, float* pp, float* fy, float* fp, int* a) {
    *py = *pp = *fy = *fp = 0; *a = 0; return (MouseTiming){0};
}
int d1_mouse_refresh_angles(MouseTiming* m, float* y, float* p) { (void)m; (void)y; (void)p; return 0; }

static u64 g_fake_base, g_fake_size;
Module* d1_module_by_addr(u64 addr) {
    static Module m;
    return (addr >= g_fake_base && addr < g_fake_base + g_fake_size) ? &m : NULL;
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

// Helper for pointer guard execution: pass rdi=arg, return eax (0 if skipped, 1 if normal)
extern u32 call_guard_site(void* fn, void* arg);
__asm__(
    ".text\n"
    "call_guard_site: jmp *%rdi\n"
);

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
    u64* rw_counter = (u64*)d1_near_rw_alloc(page_addr, sizeof(u64));
    assert(rw_counter != NULL);
    *rw_counter = 0;
    char perms[5] = {0};
    assert(maps_perms_for((u64)rw_counter, perms));
    assert(perms[0] == 'r' && perms[1] == 'w' && perms[2] == '-');

    // 2. Install a d1_detour at page_va + 0x00 (5 NOPs + ret).
    static const u8 nops5[5] = {0x90, 0x90, 0x90, 0x90, 0x90};
    u8* detour_site = (u8*)(page_addr + 0x00);
    memcpy(detour_site, nops5, 5);
    detour_site[5] = 0xC3;
    assert(d1_detour(page_va + 0x00, nops5, 5, on_test_detour));

    // 3. Install a d1interp.c trampoline (emit_enter / emit_leave with YMM0-15) at page_va + 0x40.
    //    Use H_DIRCALL_BEFORE (no-op handler that returns 0) and also a stub calling clobber_all_ymm
    //    inside the trampoline frame to verify upper YMM lanes survive!
    u8* interp_site = (u8*)(page_addr + 0x40);
    memcpy(interp_site, nops5, 5);
    interp_site[5] = 0xC3;
    InterpSite test_site = {
        .name = "ymm_test", .va = page_va + 0x40, .kind = K_ENTRY,
        .id = H_DIRCALL_BEFORE, .len = 5, .pinned = {0x90, 0x90, 0x90, 0x90, 0x90}
    };
    assert(install_site(&test_site));

    // Build a custom interp-layout trampoline that invokes clobber_all_ymm() between emit_enter/emit_leave.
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

    // 4. Install a pointer guard at page_va + 0x80 using rw_counter in d1_near_rw_alloc!
    //    At +0x80: mov eax, 1 (B8 01 00 00 00); ret (C3)
    //    At +0x90: xor eax, eax (31 C0); ret (C3)
    static const u8 mov_eax_1[5] = {0xB8, 0x01, 0x00, 0x00, 0x00};
    u8* guard_site = (u8*)(page_addr + 0x80);
    memcpy(guard_site, mov_eax_1, 5);
    guard_site[5] = 0xC3;
    u8* skip_site = (u8*)(page_addr + 0x90);
    skip_site[0] = 0x31; skip_site[1] = 0xC0; skip_site[2] = 0xC3;
    assert(d1_pointer_guard(page_va + 0x80, mov_eax_1, 5, D1_GUARD_RDI, NULL, 0,
                            mov_eax_1, 5, page_va + 0x85, NULL, 0, page_va + 0x90, rw_counter));

    // 5. Seal W^X!
    assert(!d1_detour_is_sealed());
    assert(d1_detour_seal() == 0);
    assert(d1_detour_is_sealed());
    assert(d1_detour_seal() == 0); // idempotent

    // Verify /proc/self/maps:
    //   - g_guard_page must be r-xp (RX, NOT writable!)
    //   - patched guest page must be r-xp (RX, NOT writable!)
    //   - g_near_rw_page must be rw-p (RW, NOT executable!)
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
                             mov_eax_1, 5, page_va + 0x85, NULL, 0, page_va + 0x90, rw_counter));
    u32* post_seal_rw = (u32*)d1_near_rw_alloc(page_addr, sizeof(u32));
    assert(post_seal_rw != NULL);
    *post_seal_rw = 0x12345678u;
    assert(*post_seal_rw == 0x12345678u);

    // 6. Execute sealed pointer guard: null rdi skips and increments RW counter; non-null runs normal.
    typedef u32 (*GuardFn)(void*);
    GuardFn gfn = (GuardFn)(uintptr_t)guard_site;
    assert(gfn(NULL) == 0 && *rw_counter == 1);
    assert(gfn(NULL) == 0 && *rw_counter == 2);
    assert(gfn((void*)0x1234) == 1 && *rw_counter == 2);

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
        puts("W^X sealing and full 256-bit YMM0-15 trampoline save/restore passed");
    } else {
        puts("W^X sealing passed (AVX unavailable, skipped YMM register execution)");
    }
    return 0;
}
