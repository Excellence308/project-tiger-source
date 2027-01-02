// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! Where every Unicorn engine is made, so that on Windows it jumps with our own `_setjmp`/`longjmp`.
//!
//! Unicorn leaves its generated code with `longjmp`, and its `setjmp` stores no stack frame because generated code
//! has no unwind data. In a process with Control Flow Guard on, VCRUNTIME140's `longjmp` refuses such a buffer and
//! ends the process (c0000409, parameter 0xd) without a word. Ours only puts the registers back, which is all
//! Unicorn needs.

use unicorn_engine::{uc_error, Arch, Mode, Unicorn};

pub fn unicorn() -> Result<Unicorn<'static, ()>, uc_error> {
    #[cfg(all(windows, target_env = "msvc", target_arch = "x86_64"))]
    {
        extern "C" {
            fn d1_longjmp();
        }
        // Links the object below before the linker gets to VCRUNTIME140's import library, so ours are the ones used.
        std::hint::black_box(d1_longjmp as *const ());
    }
    Unicorn::new(Arch::X86, Mode::MODE_64)
}

// The buffer is the CRT's _JUMP_BUFFER, except that the frame field holds the shadow stack pointer (0 without one:
// rdsspq is then a no-op), so a process with hardware stack protection is left consistent too.
#[cfg(all(windows, target_env = "msvc", target_arch = "x86_64"))]
std::arch::global_asm!(
    r#"
    .text
    .globl _setjmp
    .p2align 4
_setjmp:
    xor eax, eax
    rdsspq rax
    mov [rcx], rax
    mov [rcx + 0x08], rbx
    lea rax, [rsp + 8]
    mov [rcx + 0x10], rax
    mov [rcx + 0x18], rbp
    mov [rcx + 0x20], rsi
    mov [rcx + 0x28], rdi
    mov [rcx + 0x30], r12
    mov [rcx + 0x38], r13
    mov [rcx + 0x40], r14
    mov [rcx + 0x48], r15
    mov rax, [rsp]
    mov [rcx + 0x50], rax
    stmxcsr [rcx + 0x58]
    fnstcw [rcx + 0x5c]
    movups [rcx + 0x60], xmm6
    movups [rcx + 0x70], xmm7
    movups [rcx + 0x80], xmm8
    movups [rcx + 0x90], xmm9
    movups [rcx + 0xa0], xmm10
    movups [rcx + 0xb0], xmm11
    movups [rcx + 0xc0], xmm12
    movups [rcx + 0xd0], xmm13
    movups [rcx + 0xe0], xmm14
    movups [rcx + 0xf0], xmm15
    xor eax, eax
    ret

    .globl longjmp
    .globl d1_longjmp
    .p2align 4
longjmp:
d1_longjmp:
    xor eax, eax
    rdsspq rax
    test rax, rax
    jz 3f
    // Drop the shadow stack entries above setjmp's caller; incsspq takes at most 255 at a time.
    mov r8, [rcx]
    add r8, 8
    sub r8, rax
    shr r8, 3
    mov r9d, 255
2:
    cmp r8, r9
    cmovb r9, r8
    incsspq r9
    sub r8, r9
    jnz 2b
3:
    mov eax, edx
    cmp eax, 1
    adc eax, 0
    mov rbx, [rcx + 0x08]
    mov rbp, [rcx + 0x18]
    mov rsi, [rcx + 0x20]
    mov rdi, [rcx + 0x28]
    mov r12, [rcx + 0x30]
    mov r13, [rcx + 0x38]
    mov r14, [rcx + 0x40]
    mov r15, [rcx + 0x48]
    ldmxcsr [rcx + 0x58]
    fnclex
    fldcw [rcx + 0x5c]
    movups xmm6, [rcx + 0x60]
    movups xmm7, [rcx + 0x70]
    movups xmm8, [rcx + 0x80]
    movups xmm9, [rcx + 0x90]
    movups xmm10, [rcx + 0xa0]
    movups xmm11, [rcx + 0xb0]
    movups xmm12, [rcx + 0xc0]
    movups xmm13, [rcx + 0xd0]
    movups xmm14, [rcx + 0xe0]
    movups xmm15, [rcx + 0xf0]
    mov rdx, [rcx + 0x50]
    mov rsp, [rcx + 0x10]
    jmp rdx
"#
);
