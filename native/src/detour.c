// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: code near the game's executable: room for small stubs within a rel32 jump of the
// eboot, live code writes, and detours (a host callback at a guest instruction).
#define _GNU_SOURCE
#include <string.h>
#include <sys/mman.h>

#include "d1.h"

static void put32(u8* p, s64 v) { s32 x = (s32)v; memcpy(p, &x, 4); }

static u8* g_guard_page;
static u32 g_guard_used;
#define GUARD_SPACE (256u << 10)
static u8* guard_alloc(u64 near, u32 n) {
    if (!g_guard_page) {
        // the first free space 64 MiB to 1.9 GiB above the site (the eboot sits at 0x400000)
        for (u64 hint = ((near + (64ull << 20)) & ~0xFFFFFull); hint < near + (1900ull << 20) && !g_guard_page; hint += 16ull << 20) {
            void* p = mmap((void*)hint, GUARD_SPACE, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
            if (p == (void*)hint) g_guard_page = p;
            else if (p != MAP_FAILED) munmap(p, GUARD_SPACE);
        }
        if (!g_guard_page) return NULL;
    }
    if (g_guard_used + n > GUARD_SPACE) return NULL;
    u8* r = g_guard_page + g_guard_used;
    s64 d = (s64)((u64)r - near);
    if (d > 0x7fff0000ll || d < -0x7fff0000ll) return NULL;
    g_guard_used += (n + 15) & ~15u;
    return r;
}
u8* d1_near_alloc(u64 near, u32 n) { return guard_alloc(near, n); }

// Writes code bytes in the game's executable while it runs (the page is made writable first).
void d1_code_poke(u64 addr, const void* bytes, u32 n) {
    u64 a = addr & ~0xfffull, e = (addr + n + 0xfff) & ~0xfffull;
    mprotect((void*)a, e - a, PROT_READ | PROT_WRITE | PROT_EXEC);
    memcpy((void*)addr, bytes, n);
    __builtin___clear_cache((char*)addr, (char*)addr + n);
}

// ------------------------------------------------------------------------------------------
// Detours: at eboot+va, `len` bytes of whole instructions (checked against `span`, none of them
// RIP-relative) are replaced by a jump to a stub that saves every register (and ymm0-15),
// calls cb(regs, xmm) on the game's own thread, restores them, then runs the displaced
// instructions and jumps back. regs: rflags, r15 ... r8, rdi, rsi, rbp, rbx, rdx, rcx, rax;
// xmm: ymm0-15, 32 bytes each (float i*8 is xmm i's low lane). Install before the game runs.
int d1_detour(u64 va, const u8* span, u32 len, void (*cb)(u64* regs, float* xmm)) {
    u64 site = 0x400000 + va;
    if (len < 5 || len > 32 || !d1_module_by_addr(site) || memcmp((void*)site, span, len)) return 0;
    u8* t = guard_alloc(site, 448);
    if (!t) return 0;
    u8* p = t;
#define EMIT(...) do { const u8 b_[] = {__VA_ARGS__}; memcpy(p, b_, sizeof b_); p += sizeof b_; } while (0)
    EMIT(0x48, 0x8D, 0x64, 0x24, 0x80);                                    // lea rsp, [rsp-128] (red zone)
    EMIT(0x50, 0x51, 0x52, 0x53, 0x55, 0x56, 0x57);                         // push rax rcx rdx rbx rbp rsi rdi
    EMIT(0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57); // r8..r15
    EMIT(0x9C);                                                            // pushfq
    EMIT(0x48, 0x89, 0xE3);                                                // mov rbx, rsp
    EMIT(0x48, 0x83, 0xE4, 0xE0);                                          // and rsp, -32
    EMIT(0x48, 0x81, 0xEC, 0x00, 0x02, 0x00, 0x00);                        // sub rsp, 512
    for (int i = 0; i < 16; i++) {                                         // vmovdqu [rsp+i*32], ymm_i
        EMIT(0xC5, i < 8 ? 0xFE : 0x7E, 0x7F, (u8)(0x84 | (i & 7) << 3), 0x24);
        put32(p, i * 32); p += 4;
    }
#ifdef _WIN32
    // cb is host code (Win64): rcx, rdx and 32 bytes of shadow space
    EMIT(0x48, 0x89, 0xD9);                                                // mov rcx, rbx
    EMIT(0x48, 0x89, 0xE2);                                                // mov rdx, rsp
    EMIT(0x48, 0x83, 0xEC, 0x20);                                          // sub rsp, 32
    EMIT(0x48, 0xB8); memcpy(p, &cb, 8); p += 8;                           // mov rax, cb
    EMIT(0xFF, 0xD0);                                                      // call rax
    EMIT(0x48, 0x83, 0xC4, 0x20);                                          // add rsp, 32
#else
    EMIT(0x48, 0x89, 0xDF);                                                // mov rdi, rbx
    EMIT(0x48, 0x89, 0xE6);                                                // mov rsi, rsp
    EMIT(0x48, 0xB8); memcpy(p, &cb, 8); p += 8;                           // mov rax, cb
    EMIT(0xFF, 0xD0);                                                      // call rax
#endif
    for (int i = 0; i < 16; i++) {                                         // vmovdqu ymm_i, [rsp+i*32]
        EMIT(0xC5, i < 8 ? 0xFE : 0x7E, 0x6F, (u8)(0x84 | (i & 7) << 3), 0x24);
        put32(p, i * 32); p += 4;
    }
    EMIT(0x48, 0x89, 0xDC);                                                // mov rsp, rbx
    EMIT(0x9D);                                                            // popfq
    EMIT(0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x41, 0x5B, 0x41, 0x5A, 0x41, 0x59, 0x41, 0x58);
    EMIT(0x5F, 0x5E, 0x5D, 0x5B, 0x5A, 0x59, 0x58);
    EMIT(0x48, 0x8D, 0xA4, 0x24, 0x80, 0x00, 0x00, 0x00);                  // lea rsp, [rsp+128]
    memcpy(p, span, len); p += len;                                        // the displaced instructions
    EMIT(0xE9); put32(p, (s64)(site + len) - (s64)(u64)(p + 4)); p += 4;   // jmp back
#undef EMIT
    u8 j[32];
    memset(j, 0x90, len);
    j[0] = 0xE9;
    put32(j + 1, (s64)(u64)t - (s64)(site + 5));
    memcpy((void*)site, j, len);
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
    static const u8 test_reg[] = {[D1_GUARD_RDI] = 0xFF, [D1_GUARD_RCX] = 0xC9, [D1_GUARD_RAX] = 0xC0};
    if ((unsigned)reg >= sizeof test_reg || (clen && !compare)) return 0;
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
    *p++ = 0xE9; put32(p, (s64)(0x400000 + normal_va) - (s64)(u64)(p + 4)); p += 4;
    *p++ = 0xF0; *p++ = 0x48; *p++ = 0xFF; *p++ = 0x05;      // lock inc qword [rip+counter]
    put32(p, (s64)(u64)counter - (s64)(u64)(p + 4)); p += 4;
    if (slen) { memcpy(p, skip_code, slen); p += slen; }
    *p++ = 0xE9; put32(p, (s64)(0x400000 + skip_va) - (s64)(u64)(p + 4)); p += 4;
    u8 j[32];
    memset(j, 0x90, site_len);
    j[0] = 0xE9;
    put32(j + 1, (s64)(u64)t - (s64)(site + 5));
    memcpy((void*)site, j, site_len);
    return 1;
}
