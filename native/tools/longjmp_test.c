// SPDX-License-Identifier: GPL-2.0-or-later
// libc.prx's setjmp/longjmp as d1native binds them, without the game. Needs your own module:
//   longjmp_test <game-dir>   (or D1_GAME_DIR); skips without <game-dir>/sce_module/libc.prx.
// Build: compile this with build-win.ps1's flags and link it with the build/obj objects except
// loader.o (this file includes loader.c).
#define main d1native_main
#include "../src/loader.c"
#undef main

typedef __attribute__((sysv_abi, returns_twice)) int (*SetjmpFn)(void*);
typedef __attribute__((sysv_abi, noreturn)) void (*LongjmpFn)(void*, int);

static __attribute__((noinline)) int round_trips(SetjmpFn sj, LongjmpFn lj, int n) {
    static u64 buf[32];
    volatile int done = 0;
    while (done < n) {
        int v = sj(buf);
        if (!v) lj(buf, 1);
        if (v != 1) return 0;
        done++;
    }
    return 1;
}

int main(int argc, char** argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    const char* dir = argc > 1 ? argv[1] : getenv("D1_GAME_DIR");
    char path[4200];
    snprintf(path, sizeof path, "%s/sce_module/libc.prx", dir ? dir : ".");
    if (!dir || access(path, R_OK)) { puts("skip: no libc.prx (pass the game folder or set D1_GAME_DIR)"); return 0; }
    const char* trace = getenv("D1_HLE_TRACE");
    hle_trace_on = trace && atoi(trace);   // bind imports through the trace entry, as d1native does
    stub_code = mmap(NULL, MAX_STUBS * 32, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    Module* m = &g_modules[0];
    g_num_modules = 1;
    load_module(m, path, 0x80968000);
    collect_exports(m);
    d1_hle_init();
    relocate_table(m, m->rela, m->rela_size);
    relocate_table(m, m->jmprel, m->jmprel_size);
    patch_tls_reads(m);
    protect_module(m);
    install_crash_handler();
    u64 sj = export_find("gNQ1V2vfXDE#libc"), lj = export_find("lKEN2IebgJ0#libc");
    if (!sj || !lj) { puts("FAIL: setjmp/longjmp not exported"); return 1; }
    // longjmp's call of _sigprocmask: E8 rel32 at +0x17, to a jmp [rip+d] import entry
    const u8* call = (const u8*)lj + 0x17;
    s32 rel;
    memcpy(&rel, call + 1, 4);
    const u8* plt = call + 5 + rel;
    if (call[0] != 0xE8 || plt[0] != 0xFF || plt[1] != 0x25) { puts("FAIL: longjmp is not the expected code"); return 1; }
    memcpy(&rel, plt + 2, 4);
    void* target = *(void**)(plt + 6 + rel);
    extern void hle__sigprocmask(void);
    printf("_sigprocmask bound to %p; hle__sigprocmask %p (%s)\n", target, (void*)hle__sigprocmask,
           target == (void*)hle__sigprocmask ? "direct" : hle_trace_on ? "trace entry" : "OTHER");
    for (g_verbose = 0; g_verbose <= 2; g_verbose += 2)   // 2: every call also logs
        if (!round_trips((SetjmpFn)sj, (LongjmpFn)lj, g_verbose ? 3 : 100000)) { puts("FAIL: wrong setjmp value"); return 1; }
    mprotect((void*)(lj & ~0xfffull), 0x2000, PROT_READ | PROT_WRITE);   // d1native installs it before protect_module
    install_longjmp_guard();
    if (call[0] != 0x0F) { puts("FAIL: the longjmp guard was not installed"); return 1; }
    protect_module(m);
    if (!round_trips((SetjmpFn)sj, (LongjmpFn)lj, 100000)) { puts("FAIL: wrong setjmp value with the guard"); return 1; }
    puts("ok: longjmp returns to setjmp, with and without the guard");
    return 0;
}
