// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! Unicorn must survive leaving its generated code in a process with Control Flow Guard or a shadow stack on:
//! one tester's Windows turns it on for every program, and both servers that use Unicorn died at once.

use d1_oracle::unicorn_jump::unicorn;
use unicorn_engine::Prot;

/// Each round leaves generated code through longjmp: the read faults.
#[test]
fn faults_come_back_as_errors() {
    let mut uc = unicorn().unwrap();
    uc.mem_map(0x1000, 0x1000, Prot::ALL).unwrap();
    uc.mem_write(0x1000, &[0x48, 0x8B, 0x04, 0x25, 0, 0, 0x10, 0])
        .unwrap(); // mov rax, [0x100000]
    for _ in 0..1000 {
        assert!(uc.emu_start(0x1000, 0x1008, 0, 0).is_err());
    }
}

#[cfg(all(windows, target_env = "msvc", target_arch = "x86_64"))]
mod protected {
    use std::ffi::c_void;
    use std::io::Write;
    use std::os::windows::ffi::OsStrExt;
    use std::ptr::{null, null_mut};

    extern "C" {
        fn longjmp();
        fn d1_longjmp();
    }
    #[link(name = "kernel32")]
    extern "system" {
        fn InitializeProcThreadAttributeList(
            list: *mut c_void,
            n: u32,
            flags: u32,
            size: *mut usize,
        ) -> i32;
        fn UpdateProcThreadAttribute(
            list: *mut c_void,
            flags: u32,
            attribute: usize,
            value: *const c_void,
            size: usize,
            previous: *mut c_void,
            returned: *mut usize,
        ) -> i32;
        fn CreateProcessW(
            app: *const u16,
            command: *mut u16,
            process: *const c_void,
            thread: *const c_void,
            inherit: i32,
            flags: u32,
            environment: *const c_void,
            directory: *const u16,
            startup: *const c_void,
            information: *mut c_void,
        ) -> i32;
        fn WaitForSingleObject(handle: *mut c_void, milliseconds: u32) -> u32;
        fn GetExitCodeProcess(handle: *mut c_void, code: *mut u32) -> i32;
        fn GetModuleHandleA(name: *const u8) -> *mut c_void;
        fn GetProcAddress(module: *mut c_void, name: *const u8) -> *const c_void;
    }

    /// Exit code of one test of this program, run with these creation mitigations on; None if Windows refuses them.
    fn run(test: &str, policy: [u64; 2]) -> Option<u32> {
        let exe = std::env::current_exe().unwrap();
        let mut command: Vec<u16> = "\""
            .encode_utf16()
            .chain(exe.as_os_str().encode_wide())
            .collect();
        command.extend(format!("\" --exact {test} --include-ignored\0").encode_utf16());
        let mut list = [0u64; 64];
        let mut size = std::mem::size_of_val(&list);
        let mut startup = [0u64; 14]; // STARTUPINFOEXW: 104 bytes, then the list
        startup[0] = 112;
        startup[13] = list.as_mut_ptr() as u64;
        let mut information = [null_mut::<c_void>(); 3];
        unsafe {
            assert_ne!(
                InitializeProcThreadAttributeList(list.as_mut_ptr().cast(), 1, 0, &mut size),
                0
            );
            // PROC_THREAD_ATTRIBUTE_MITIGATION_POLICY, EXTENDED_STARTUPINFO_PRESENT
            if UpdateProcThreadAttribute(
                list.as_mut_ptr().cast(),
                0,
                0x20007,
                policy.as_ptr().cast(),
                16,
                null_mut(),
                null_mut(),
            ) == 0
                || CreateProcessW(
                    null(),
                    command.as_mut_ptr(),
                    null(),
                    null(),
                    0,
                    0x80000,
                    null(),
                    null(),
                    startup.as_ptr().cast(),
                    information.as_mut_ptr().cast(),
                ) == 0
            {
                return None;
            }
            assert_eq!(
                WaitForSingleObject(information[0], 120_000),
                0,
                "{test} hangs"
            );
            let mut code = 0;
            assert_ne!(GetExitCodeProcess(information[0], &mut code), 0);
            Some(code)
        }
    }

    const CFG: [u64; 2] = [1 << 40, 0]; // CONTROL_FLOW_GUARD_ALWAYS_ON
    const SHADOW_STACK: [u64; 2] = [0, 1 << 28]; // CET_USER_SHADOW_STACKS_ALWAYS_ON

    #[test]
    fn faults_come_back_with_the_protections_on() {
        assert_eq!(
            longjmp as *const () as usize, d1_longjmp as *const () as usize,
            "the C runtime's longjmp is linked"
        );
        assert_eq!(
            run("faults_come_back_as_errors", CFG),
            Some(0),
            "Control Flow Guard"
        );
        let shadow = run("faults_come_back_as_errors", SHADOW_STACK);
        assert!(
            matches!(shadow, None | Some(0)),
            "shadow stack: {shadow:x?}"
        );
        // Not asserted, the runtime is Microsoft's: c0000409 here is the fault this crate avoids.
        // Straight to stderr, which cargo test shows for a passing test too.
        let _ = writeln!(std::io::stderr(), "shadow stack {shadow:x?}; the C runtime's own longjmp: off {:x?}, Control Flow Guard {:x?}",
            run("protected::runtime_longjmp", [0, 0]), run("protected::runtime_longjmp", CFG));
    }

    /// The C runtime's longjmp on a buffer without a frame, as Unicorn's wrapper makes them.
    #[test]
    #[ignore = "run by the test above"]
    fn runtime_longjmp() {
        #[repr(align(16))]
        struct Buffer([u64; 32]);
        extern "C" fn landed() -> ! {
            std::process::exit(0)
        }
        let stack = vec![0u128; 0x10000];
        let mut buffer = Buffer([0; 32]);
        buffer.0[2] = stack.as_ptr() as u64 + 0xF_0000 - 8; // rsp as at a function's first instruction
        buffer.0[10] = landed as *const () as u64;
        buffer.0[11] = 0x1F80 | 0x27F << 32; // default MXCSR and x87 control word
        unsafe {
            let f = GetProcAddress(
                GetModuleHandleA(c"VCRUNTIME140.dll".as_ptr().cast()),
                c"longjmp".as_ptr().cast(),
            );
            assert!(!f.is_null());
            let f: extern "C" fn(*mut Buffer, i32) -> ! = std::mem::transmute(f);
            f(&mut buffer, 1)
        }
    }
}
