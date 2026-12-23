// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: guards against crashes the game hits on PC timing (build 56578). The sites and what
// the game does around them come from the Project Tiger shadPS4 fork's findings
// (d1_stability.cpp); the stubs are our own.
//
//   entity bucket  0x4CD7EA and rbx,[rdi+rax+8]: in the pending entity-bucket update loop an
//                  unbacked bucket slot gives rdi = 0 (crashed mid-mission: fault address 0x8).
//                  Null: skip the entry (continue at 0x4CD7FA, the loop's increment).
//   handle slot    0x336B67 and rcx,[rdi+rdx+8]: the same handle lookup in another loop. Null:
//                  restore the loop index rbx from [rbp-0x50] (as 0x336C41 does) and continue at
//                  the loop increment 0x336C60.
//   handle object  0xD2348 mov edx,[rcx+12]; jmp 0xD2359: null object. Null: take the function's
//                  own "no bound object" path at 0xD234D.
//   ground probes 0x4D14FD cmp byte [rbp-0x679],0; je 0x4D151D: a character's ground probe either
//                  casts at once or spawns a background job into a pooled record the frame's drain
//                  reads without waiting; a job that ends late writes into the record after it was
//                  cleared and handed out again (faults at 0x4D2EBF, 0x20F30C and 0xC5A2A9, the
//                  last one seen mid-mission here). The je becomes two nops: every probe casts at
//                  once on its own thread. D1_GROUND_CAST_INLINE=0 keeps the background jobs.
//   cast out       0x20F34F mov rax,[rbx+8]; test rax,rax; je: such a late job's result store. When
//                  the pointer is neither 0 nor the record's own field (rbx+0x16C), the store is
//                  skipped.
// D1_CRASH_GUARDS=0 leaves them all out. Each logs the first time and every 100th time it catches one.
#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>

#include "d1.h"

static u64* g_counts;  // near the eboot (the stubs count with rip-relative increments)
#define NGUARDS 5
static u64 g_seen[NGUARDS];
static const char* k_names[NGUARDS] = {"entity bucket (eboot+0x4cd7ea)", "handle slot loop (eboot+0x336b67)",
                                       "handle slot object (eboot+0xd2348)", "ground-probe result store (eboot+0x20f34f)",
                                       "render object lookup (eboot+0x833411)"};

// 56578: the job dispatched at 0x83943C walks handles at [rbx+0x18C].
// The -1 branch skips empty entries, but during world cleanup a queued
// handle can resolve to null or a new occupant of the same 13-bit slot.
// Compare the full handle as in d1tele.c before loading either vector.
// RCX is dead here, overwritten by LEA immediately after the load. EAX
// no longer holds the count, so rejoin at its reload, not at the increment.
static int guard_render_object(u64* count) {
    static const u8 compare[] = {
        0x42, 0x8B, 0x8C, 0xB3, 0x8C, 1, 0, 0,  // mov ecx,[rbx+r14*4+0x18C]
        0x39, 0x48, 0x24                        // cmp [rax+0x24],ecx
    };
    static const u8 next[] = {0x48, 0x8D, 0x0D};  // lea rcx,[rip+...]
    static const u8 resolve[] = {0x48, 0x01, 0xC8, 0x48, 0x29, 0xD0};  // add rax,rcx; sub rax,rdx
    static const u8 load[] = {0xC5, 0xF8, 0x28, 0x80, 0x80, 0, 0, 0};  // vmovaps xmm0,[rax+0x80]
    static const u8 tail[] = {
        0x8B, 0x83, 0x88, 0x01, 0, 0,           // mov eax,[rbx+0x188]
        0x49, 0xFF, 0xC6, 0x41, 0x39, 0xC6,     // inc r14; cmp r14d,eax
        0x0F, 0x8C, 0x7B, 0xFF, 0xFF, 0xFF      // jl 0x8333E0
    };
    const u64 site = 0x833411, reload = 0x833453;
    return d1_module_by_addr(0x400000 + site) &&
           !memcmp((void*)(0x400000 + 0x8333E0), compare, 8) &&
           !memcmp((void*)(0x400000 + site + sizeof load), next, sizeof next) &&
           !memcmp((void*)(0x400000 + site - sizeof resolve), resolve, sizeof resolve) &&
           !memcmp((void*)(0x400000 + reload), tail, sizeof tail) &&
           d1_pointer_guard(site, load, sizeof load, D1_GUARD_RAX, compare, sizeof compare,
                            load, sizeof load, site + sizeof load, NULL, 0, reload, count);
}

void d1_guards_install(void) {
    const char* e = getenv("D1_CRASH_GUARDS");
    if (e && *e == '0') { d1_log("[guard] D1_CRASH_GUARDS=0: entity-bucket and handle-slot guards left out"); return; }
    g_counts = (u64*)d1_near_rw_alloc(0x400000 + 0x4CD7EA, 64);
    if (!g_counts) return;
    memset(g_counts, 0, 64);
    int ok = 0;
    {   // entity bucket
        static const u8 span[5] = {0x48, 0x23, 0x5C, 0x07, 0x08};
        static const u8 next[15] = {0x48, 0x01, 0xC7, 0x48, 0x29, 0xDF, 0xE8, 0x66, 0x00, 0x00, 0x00, 0x49, 0x83, 0xC5, 0x04};
        if (!memcmp((void*)(0x400000 + 0x4CD7EA + 5), next, sizeof next) &&
            d1_pointer_guard(0x4CD7EA, span, 5, D1_GUARD_RDI, NULL, 0, span, 5, 0x4CD7EF, NULL, 0, 0x4CD7FA, &g_counts[0]))
            ok |= 1;
    }
    {   // handle slot loop
        static const u8 span[5] = {0x48, 0x23, 0x4C, 0x17, 0x08};
        static const u8 next[14] = {0x48, 0x01, 0xD7, 0x48, 0x29, 0xCF, 0x48, 0x89, 0xFE, 0xE8, 0x26, 0xA6, 0xE9, 0xFF};
        static const u8 skip[4] = {0x48, 0x8B, 0x5D, 0xB0};  // mov rbx, [rbp-0x50]
        static const u8 inc[4] = {0x49, 0x83, 0xC6, 0x0C};   // at 0x336C60: add r14, 12
        if (!memcmp((void*)(0x400000 + 0x336B67 + 5), next, sizeof next) && !memcmp((void*)(0x400000 + 0x336C60), inc, 4) &&
            d1_pointer_guard(0x336B67, span, 5, D1_GUARD_RDI, NULL, 0, span, 5, 0x336B6C, skip, 4, 0x336C60, &g_counts[1]))
            ok |= 2;
    }
    {   // handle slot object
        static const u8 span[5] = {0x8B, 0x51, 0x0C, 0xEB, 0x0C};
        static const u8 next[15] = {0xBA, 0x00, 0x00, 0x00, 0xC0, 0x0B, 0x55, 0xB0, 0x4C, 0x8B, 0x7D, 0xA8, 0x8B, 0x5D, 0xA4};
        static const u8 load[3] = {0x8B, 0x51, 0x0C};  // mov edx, [rcx+12]
        if (!memcmp((void*)(0x400000 + 0xD2348 + 5), next, sizeof next) &&
            d1_pointer_guard(0xD2348, span, 5, D1_GUARD_RCX, NULL, 0, load, 3, 0xD2359, NULL, 0, 0xD234D, &g_counts[2]))
            ok |= 4;
    }
    {   // ground probes cast at once
        static const u8 cmp[7] = {0x80, 0xBD, 0x87, 0xF9, 0xFF, 0xFF, 0x00};
        static const u8 je[2] = {0x74, 0x17}, nops[2] = {0x90, 0x90};
        const char* gi = getenv("D1_GROUND_CAST_INLINE");
        if (gi && *gi == '0') ok |= 16;
        else if (!memcmp((void*)(0x400000 + 0x4D14FD), cmp, 7) && !memcmp((void*)(0x400000 + 0x4D1504), je, 2)) {
            memcpy((void*)(0x400000 + 0x4D1504), nops, 2);
            d1_detour_track_code(0x400000 + 0x4D1504, 2);
            ok |= 8;
        }
    }
    {   // a late probe job's store
        static const u8 span[7] = {0x48, 0x8B, 0x43, 0x08, 0x48, 0x85, 0xC0};  // mov rax,[rbx+8]; test rax,rax
        static const u8 next[6] = {0x74, 0x05, 0x8B, 0x4D, 0xDC, 0x89};        // je +5; mov ecx,[rbp-0x24]; mov [rax],ecx
        u64 site = 0x400000 + 0x20F34F;
        u8* t;
        if (!memcmp((void*)site, span, 7) && !memcmp((void*)(site + 7), next, 6) && (t = d1_near_alloc(site, 64))) {
            u8 c[64], *p = c;
#define B(...) do { const u8 b_[] = {__VA_ARGS__}; memcpy(p, b_, sizeof b_); p += sizeof b_; } while (0)
            B(0x48, 0x8B, 0x43, 0x08);              // mov rax, [rbx+8]
            B(0x48, 0x85, 0xC0);                    // test rax, rax
            u8* jz = p; B(0x74, 0x00);              // jz back (ZF set: the game's je skips the store)
            B(0x48, 0x2D, 0x6C, 0x01, 0x00, 0x00);  // sub rax, 0x16c
            B(0x48, 0x39, 0xD8);                    // cmp rax, rbx
            B(0x48, 0x8D, 0x80, 0x6C, 0x01, 0x00, 0x00);  // lea rax, [rax+0x16c] (flags kept)
            u8* jne = p; B(0x75, 0x00);             // jne bad
            B(0x48, 0x85, 0xC0);                    // test rax, rax (non-zero: the store runs)
            u8* back = p; B(0xE9, 0, 0, 0, 0);      // jmp site+7 (the game's je)
            u8* bad = p;
            B(0xF0, 0x48, 0xFF, 0x05, 0, 0, 0, 0);  // lock inc [count]
            u8* cnt = p - 4;
            B(0x31, 0xC0);                          // xor eax, eax (ZF set: skipped)
            u8* back2 = p; B(0xE9, 0, 0, 0, 0);     // jmp site+7
#undef B
            jz[1] = (u8)(back - (jz + 2));
            jne[1] = (u8)(bad - (jne + 2));
            s32 d = (s32)((s64)(site + 7) - (s64)(u64)(t + (back - c) + 5)); memcpy(back + 1, &d, 4);
            d = (s32)((s64)(site + 7) - (s64)(u64)(t + (back2 - c) + 5)); memcpy(back2 + 1, &d, 4);
            d = (s32)((s64)(u64)&g_counts[3] - (s64)(u64)(t + (cnt - c) + 4)); memcpy(cnt, &d, 4);
            memcpy(t, c, (size_t)(p - c));
            u8 j[7] = {0xE9, 0, 0, 0, 0, 0x90, 0x90};
            d = (s32)((s64)(u64)t - (s64)(site + 5)); memcpy(j + 1, &d, 4);
            memcpy((void*)site, j, 7);
            d1_detour_track_code(site, 7);
            ok |= 32;
        }
    }
    if (guard_render_object(&g_counts[4])) ok |= 64;
    d1_log("[guard] crash guards: entity bucket %s, handle slot loop %s, handle slot object %s, ground probes %s, probe result store %s, render object lookup %s (D1_CRASH_GUARDS=0 to leave them out)",
           ok & 1 ? "on" : "NOT FOUND", ok & 2 ? "on" : "NOT FOUND", ok & 4 ? "on" : "NOT FOUND",
           ok & 8 ? "cast at once" : ok & 16 ? "background jobs (D1_GROUND_CAST_INLINE=0)" : "NOT FOUND", ok & 32 ? "on" : "NOT FOUND",
           ok & 64 ? "on" : "NOT FOUND");
}

void d1_guards_poll(void) {
    if (!g_counts) return;
    for (int i = 0; i < NGUARDS; i++) {
        u64 n = __atomic_load_n(&g_counts[i], __ATOMIC_RELAXED);
        if (n == g_seen[i] || (g_seen[i] && n / 100 == g_seen[i] / 100)) continue;
        g_seen[i] = n;
        if (i == 4)
            d1_log("[guard] %s: skipped %llu stale handles so far", k_names[i], (unsigned long long)n);
        else
            d1_log("[guard] %s: caught a bad pointer (%llu so far); the game skipped that step instead of crashing", k_names[i],
                   (unsigned long long)n);
    }
}
