// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: code and data near the game's executable (within a rel32 jump/disp of the eboot),
// W^X sealing after boot-time patching, and detours (a host callback at a guest instruction).
#define _GNU_SOURCE
#include <pthread.h>
#include <string.h>
#include <sys/mman.h>

#include "d1.h"
#include "trampoline.h"

static u8* g_guard_page;
static u32 g_guard_used;
static u8* g_near_rw_page;
static u32 g_near_rw_used;
static atomic_int g_detour_sealed;
static pthread_mutex_t g_poke_m = PTHREAD_MUTEX_INITIALIZER;

#define GUARD_SPACE (256u << 10)
#define NEAR_RW_SPACE (64u << 10)
#define MAX_PATCHED_PAGES 512

static u64 g_patched_pages[MAX_PATCHED_PAGES];
static u32 g_num_patched_pages;

static int in_rel32_range(u64 a, u64 b) {
    s64 d = (s64)(a - b);
    return d <= 0x7fff0000ll && d >= -0x7fff0000ll;
}

static void* map_near_region(u64 near, u32 size, int prot) {
    // First free space 64 MiB to 1.9 GiB above the site (the eboot sits at 0x400000).
    for (u64 hint = ((near + (64ull << 20)) & ~0xFFFFFull); hint < near + (1900ull << 20); hint += 16ull << 20) {
        void* p = mmap((void*)hint, size, prot, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
        if (p == (void*)hint) return p;
        if (p != MAP_FAILED) munmap(p, size);
    }
    return NULL;
}

// Allocates trampoline code near `near` (mapped RW during boot patching; sealed RX by d1_detour_seal).
static u8* guard_alloc(u64 near, u32 n) {
    if (atomic_load_explicit(&g_detour_sealed, memory_order_acquire)) return NULL;
    if (!n || n > GUARD_SPACE) return NULL;
    if (!g_guard_page) {
        g_guard_page = map_near_region(near, GUARD_SPACE, PROT_READ | PROT_WRITE);
        if (!g_guard_page) return NULL;
    }
    u32 step = (n + 15u) & ~15u;
    if (step > GUARD_SPACE - g_guard_used) return NULL;
    u8* r = g_guard_page + g_guard_used;
    if (!in_rel32_range((u64)r, near)) return NULL;
    if (g_near_rw_page && !in_rel32_range((u64)r, (u64)g_near_rw_page)) return NULL;
    g_guard_used += step;
    return r;
}

u8* d1_near_alloc(u64 near, u32 n) { return guard_alloc(near, n); }

// Allocates read/write-only data near `near` (never mapped PROT_EXEC).
u8* d1_near_rw_alloc(u64 near, u32 n) {
    if (!n || n > NEAR_RW_SPACE) return NULL;
    if (!g_near_rw_page) {
        g_near_rw_page = map_near_region(near, NEAR_RW_SPACE, PROT_READ | PROT_WRITE);
        if (!g_near_rw_page) return NULL;
    }
    u32 step = (n + 15u) & ~15u;
    if (step > NEAR_RW_SPACE - g_near_rw_used) return NULL;
    u8* r = g_near_rw_page + g_near_rw_used;
    if (!in_rel32_range((u64)r, near)) return NULL;
    if (g_guard_page && !in_rel32_range((u64)r, (u64)g_guard_page)) return NULL;
    g_near_rw_used += step;
    return r;
}

void d1_detour_track_code(u64 addr, u32 n) {
    if (!addr || !n) return;
    u64 start = addr & ~0xFFFull;
    u64 end = (addr + n + 0xFFFull) & ~0xFFFull;
    for (u64 page = start; page < end; page += 0x1000) {
        int seen = 0;
        for (u32 i = 0; i < g_num_patched_pages; i++) {
            if (g_patched_pages[i] == page) { seen = 1; break; }
        }
        if (!seen && g_num_patched_pages < MAX_PATCHED_PAGES)
            g_patched_pages[g_num_patched_pages++] = page;
    }
}

int d1_detour_is_sealed(void) {
    return atomic_load_explicit(&g_detour_sealed, memory_order_acquire);
}

// Writes code bytes in the game's executable (W^X safe: RW -> write -> flush icache -> RX).
void d1_code_poke(u64 addr, const void* bytes, u32 n) {
    if (!addr || !bytes || !n) return;
    u64 a = addr & ~0xfffull, e = (addr + n + 0xfff) & ~0xfffull;
    pthread_mutex_lock(&g_poke_m);
    if (mprotect((void*)a, e - a, PROT_READ | PROT_WRITE) == 0) {
        memcpy((void*)addr, bytes, n);
        __builtin___clear_cache((char*)addr, (char*)addr + n);
        mprotect((void*)a, e - a, PROT_READ | PROT_EXEC);
    }
    pthread_mutex_unlock(&g_poke_m);
}

// Seals the trampoline page and every tracked patched code page to PROT_READ | PROT_EXEC (W^X).
// Called once after boot-time patching completes and before guest threads start.
int d1_detour_seal(void) {
    if (atomic_load_explicit(&g_detour_sealed, memory_order_acquire)) return 0;
    int err = 0;
    if (g_guard_page) {
        if (g_guard_used)
            __builtin___clear_cache((char*)g_guard_page, (char*)g_guard_page + g_guard_used);
        if (mprotect(g_guard_page, GUARD_SPACE, PROT_READ | PROT_EXEC) != 0) err = -1;
    }
    for (u32 i = 0; i < g_num_patched_pages; i++) {
        u64 page = g_patched_pages[i];
        __builtin___clear_cache((char*)page, (char*)page + 0x1000);
        if (mprotect((void*)page, 0x1000, PROT_READ | PROT_EXEC) != 0) err = -1;
    }
    if (!err) atomic_store_explicit(&g_detour_sealed, 1, memory_order_release);
    return err;
}

// ------------------------------------------------------------------------------------------
// Detours: at eboot+va, `len` bytes of whole instructions (checked against `span`, none of them
// RIP-relative) are replaced by a jump to a stub that saves every register (and ymm0-15),
// calls cb(regs, xmm) on the game's own thread, restores them, then runs the displaced
// instructions and jumps back. regs: rflags, r15 ... r8, rdi, rsi, rbp, rbx, rdx, rcx, rax;
// xmm: ymm0-15, 32 bytes each (float i*8 is xmm i's low lane). Install before the game runs.
int d1_detour(u64 va, const u8* span, u32 len, void (*cb)(u64* regs, float* xmm)) {
    if (atomic_load_explicit(&g_detour_sealed, memory_order_acquire)) return 0;
    u64 site = 0x400000 + va;
    if (len < 5 || len > 32 || !d1_module_by_addr(site) || memcmp((void*)site, span, len)) return 0;
    u8* t = guard_alloc(site, 448);
    if (!t) return 0;
    u8* p = tramp_emit_save(t);
    p = tramp_emit_call_host(p, cb);
    p = tramp_emit_restore(p);
    memcpy(p, span, len); p += len;                                        // the displaced instructions
    *p++ = 0xE9; p = tramp_put32(p, (s64)(site + len) - (s64)(u64)(p + 4)); // jmp back
    u8 j[32];
    memset(j, 0x90, len);
    j[0] = 0xE9;
    tramp_put32(j + 1, (s64)(u64)t - (s64)(site + 5));
    memcpy((void*)site, j, len);
    d1_detour_track_code(site, len);
    return 1;
}

// ------------------------------------------------------------------------------------------
// Pointer guards: at eboot+va, `site_len` bytes (checked against `span`) become a jump to
//   test reg,reg; jz skip; [<compare>; jne skip]; <normal> ; jmp eboot+normal_va
//   skip: lock inc [counter]; <skip_code>; jmp eboot+skip_va
// `compare`, `normal` and `skip_code` must be position-independent (no RIP-relative operands).
int d1_pointer_guard(u64 va, const u8* span, u32 site_len, enum D1GuardReg reg,
                     const u8* compare, u32 clen, const u8* normal, u32 nlen, u64 normal_va,
                     const u8* skip_code, u32 slen, u64 skip_va, u64* counter) {
    if (atomic_load_explicit(&g_detour_sealed, memory_order_acquire)) return 0;
    static const u8 test_reg[] = {[D1_GUARD_RDI] = 0xFF, [D1_GUARD_RCX] = 0xC9, [D1_GUARD_RAX] = 0xC0, [D1_GUARD_RSI] = 0xF6};
    if ((unsigned)reg >= sizeof test_reg || (clen && !compare) || !counter) return 0;
    u64 distance = nlen + 5ull + (clen ? clen + 2ull : 0);
    if (distance > 127) return 0;  // signed rel8
    u64 site = 0x400000 + va;
    if (site_len < 5 || site_len > 32 || !d1_module_by_addr(site) || memcmp((void*)site, span, site_len)) return 0;
    u8* t = d1_near_alloc(site, 64 + nlen + slen + clen);
    if (!t) return 0;
    u8* p = t;
    *p++ = 0x48; *p++ = 0x85; *p++ = test_reg[reg];          // test reg, reg
    *p++ = 0x74; *p++ = (u8)distance;                       // jz skip
    if (clen) {
        memcpy(p, compare, clen); p += clen;
        *p++ = 0x75; *p++ = (u8)(nlen + 5);                  // jne skip
    }
    memcpy(p, normal, nlen); p += nlen;
    *p++ = 0xE9; p = tramp_put32(p, (s64)(0x400000 + normal_va) - (s64)(u64)(p + 4));
    if (!in_rel32_range((u64)counter, (u64)(p + 8))) return 0;
    *p++ = 0xF0; *p++ = 0x48; *p++ = 0xFF; *p++ = 0x05;      // lock inc qword [rip+counter]
    p = tramp_put32(p, (s64)(u64)counter - (s64)(u64)(p + 4));
    if (slen) { memcpy(p, skip_code, slen); p += slen; }
    *p++ = 0xE9; p = tramp_put32(p, (s64)(0x400000 + skip_va) - (s64)(u64)(p + 4));
    u8 j[32];
    memset(j, 0x90, site_len);
    j[0] = 0xE9;
    tramp_put32(j + 1, (s64)(u64)t - (s64)(site + 5));
    memcpy((void*)site, j, site_len);
    d1_detour_track_code(site, site_len);
    return 1;
}
