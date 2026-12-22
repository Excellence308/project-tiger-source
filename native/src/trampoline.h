// SPDX-License-Identifier: GPL-2.0-or-later
// Shared AVX/YMM-safe register save/restore trampoline emitters (SysV x86-64 red-zone safe).
// Layout:
//   regs (u64[16]): rflags, r15, r14, r13, r12, r11, r10, r9, r8, rdi, rsi, rbp, rbx, rdx, rcx, rax
//   ymm  (float[128]): ymm0..ymm15, 32 bytes each (float i*8 is xmm i's low lane), 32-byte aligned.
#pragma once
#include <string.h>
#include "d1.h"

static inline u8* tramp_put32(u8* p, s64 v) {
    s32 x = (s32)v;
    memcpy(p, &x, 4);
    return p + 4;
}

// Emits prologue that skips the 128-byte SysV red zone, saves all 15 GPRs + RFLAGS onto the stack
// (pointed to by rbx), aligns rsp to 32 bytes, reserves 512 bytes, and saves full ymm0..ymm15 via
// vmovdqu (256-bit). On exit: rbx = &regs[0], rsp = &ymm[0] (32-byte aligned).
static inline u8* tramp_emit_save(u8* p) {
    static const u8 pro[] = {
        0x48, 0x8D, 0x64, 0x24, 0x80,                                           // lea rsp, [rsp-128]
        0x50, 0x51, 0x52, 0x53, 0x55, 0x56, 0x57,                               // push rax rcx rdx rbx rbp rsi rdi
        0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53,                         // push r8..r11
        0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57,                         // push r12..r15
        0x9C,                                                                   // pushfq
        0x48, 0x89, 0xE3,                                                       // mov rbx, rsp
        0x48, 0x83, 0xE4, 0xE0,                                                 // and rsp, -32
        0x48, 0x81, 0xEC, 0x00, 0x02, 0x00, 0x00                                // sub rsp, 512
    };
    memcpy(p, pro, sizeof pro);
    p += sizeof pro;
    for (int i = 0; i < 16; i++) {                                              // vmovdqu [rsp+i*32], ymm_i
        *p++ = 0xC5;
        *p++ = (u8)(i < 8 ? 0xFE : 0x7E);
        *p++ = 0x7F;
        *p++ = (u8)(0x84 | ((i & 7) << 3));
        *p++ = 0x24;
        p = tramp_put32(p, i * 32);
    }
    return p;
}

// Emits epilogue that restores full ymm0..ymm15, rflags, all 15 GPRs, and the 128-byte red zone.
static inline u8* tramp_emit_restore(u8* p) {
    for (int i = 0; i < 16; i++) {                                              // vmovdqu ymm_i, [rsp+i*32]
        *p++ = 0xC5;
        *p++ = (u8)(i < 8 ? 0xFE : 0x7E);
        *p++ = 0x6F;
        *p++ = (u8)(0x84 | ((i & 7) << 3));
        *p++ = 0x24;
        p = tramp_put32(p, i * 32);
    }
    static const u8 epi[] = {
        0x48, 0x89, 0xDC,                                                       // mov rsp, rbx
        0x9D,                                                                   // popfq
        0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C,                         // pop r15..r12
        0x41, 0x5B, 0x41, 0x5A, 0x41, 0x59, 0x41, 0x58,                         // pop r11..r8
        0x5F, 0x5E, 0x5D, 0x5B, 0x5A, 0x59, 0x58,                               // pop rdi..rax
        0x48, 0x8D, 0xA4, 0x24, 0x80, 0x00, 0x00, 0x00                          // lea rsp, [rsp+128]
    };
    memcpy(p, epi, sizeof epi);
    p += sizeof epi;
    return p;
}

// Emits host-ABI call to void (*cb)(u64* regs, float* ymm) with rbx=&regs, rsp=&ymm.
static inline u8* tramp_emit_call_host(u8* p, void (*cb)(u64* regs, float* xmm)) {
#ifdef _WIN32
    *p++ = 0x48; *p++ = 0x89; *p++ = 0xD9;                                      // mov rcx, rbx
    *p++ = 0x48; *p++ = 0x89; *p++ = 0xE2;                                      // mov rdx, rsp
    *p++ = 0x48; *p++ = 0x83; *p++ = 0xEC; *p++ = 0x20;                         // sub rsp, 32
    *p++ = 0x48; *p++ = 0xB8; memcpy(p, &cb, 8); p += 8;                        // mov rax, cb
    *p++ = 0xFF; *p++ = 0xD0;                                                   // call rax
    *p++ = 0x48; *p++ = 0x83; *p++ = 0xC4; *p++ = 0x20;                         // add rsp, 32
#else
    *p++ = 0x48; *p++ = 0x89; *p++ = 0xDF;                                      // mov rdi, rbx
    *p++ = 0x48; *p++ = 0x89; *p++ = 0xE6;                                      // mov rsi, rsp
    *p++ = 0x48; *p++ = 0xB8; memcpy(p, &cb, 8); p += 8;                        // mov rax, cb
    *p++ = 0xFF; *p++ = 0xD0;                                                   // call rax
#endif
    return p;
}
