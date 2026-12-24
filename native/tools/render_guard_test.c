// SPDX-License-Identifier: GPL-2.0-or-later
// Offline 56578 object lookup. Run only the handle loop with a synthetic
// table and a recording consumer. Never enter the game or start its threads.
#define main loader_main
#include "../src/loader.c"
#undef main
#include "../src/d1guard.c"
#include <assert.h>

int d1_mem_valid(u64 addr, u64 len) { return addr >= 0x10000 && len != 0; }

// Supply the loop's frame, count, list, index, and scratch vector. Replace
// the fallthrough with ret and the rendering call's target with a recorder.
extern u32 run_list(void* loop, void* list, u32* out);
__asm__(
    ".text\n"
    "run_list: push %rbp; push %rbx; push %r12; push %r13; push %r14; push %r15;"
    "sub $8,%rsp; mov %rsp,%rbp; sub $128,%rsp;"
    "mov %rsi,%rbx; mov 0x188(%rbx),%eax; xor %r14d,%r14d;"
    "lea -0x70(%rbp),%r13; mov %rdx,%r15; call *%rdi;"
    "mov %r14d,%eax; add $136,%rsp;"
    "pop %r15; pop %r14; pop %r13; pop %r12; pop %rbx; pop %rbp; ret\n");

int main(void) {
    const char* path = getenv("D1_EBOOT");
    if (!path || !*path || (access(path, F_OK) && errno == ENOENT)) {
        puts("SKIP render guard: set D1_EBOOT to the build 56578 executable");
        return 0;
    }
    const u64 base = 0x400000;
    load_module(&g_modules[0], path, base);
    g_num_modules = 1;
    u8* code = (u8*)base;
    assert(d1_module_by_addr(base + 0x2709891));
    assert(!mprotect(code + 0x833000, 4096, PROT_READ | PROT_WRITE));
    assert(!mprotect(code + 0x837000, 4096, PROT_READ | PROT_WRITE));
    // A different loop bound or displacement must leave the site untouched.
    u8 original = code[0x833411];
    u64 unused = 0;
    code[0x8333E4] ^= 1;
    assert(!guard_render_object(&unused) && code[0x833411] == original);
    code[0x8333E4] ^= 1;
    code[0x833455] ^= 1;
    assert(!guard_render_object(&unused) && code[0x833411] == original);
    code[0x833455] ^= 1;
    // The halt on a long pause: its je becomes a jmp to the same place, only where every byte is the known one.
    assert(!mprotect(code + 0x92A000, 4096, PROT_READ | PROT_WRITE));
    code[0x92A869] ^= 1;
    assert(hitch_halt() == -1 && code[0x92A876] == 0x84);
    code[0x92A869] ^= 1;
    assert(!setenv("D1_HITCH_HALT", "1", 1));
    assert(hitch_halt() == 1 && code[0x92A876] == 0x84);
    assert(!unsetenv("D1_HITCH_HALT"));
    assert(!setenv("D1_CRASH_GUARDS", "0", 1));
    d1_guards_install();
    assert(!g_counts && code[0x833411] == original);
    assert(!unsetenv("D1_CRASH_GUARDS"));
    d1_guards_install();
    assert(g_counts && code[0x833411] == 0xE9);
    assert(code[0x92A875] == 0x90 && code[0x92A876] == 0xE9 && *(s32*)(code + 0x92A877) == 0x3A0);
    // the render guards: every site's bytes are the real executable's
    assert(code[0x935322] == 0xE9 && code[0x935341] == 0xE9 && code[0x7D6AA6] == 0xE9 && code[0x3458D3] == 0xE9);
    u64 rax = 1;
    assert(d1_guard_fault(base + 0x5D3C0, &rax) && *(u64*)rax == 0 && ((u64*)rax)[1] == 0);
    assert(!d1_guard_fault(base + 0x5D3C1, &rax) && !d1_guard_fault(base + 0x6494E, &rax));
    assert(!guard_render_object(&unused));

    code[0x833465] = 0xC3;
    const u8 record[] = {
        0x8B, 0x02,                   // mov eax,[rdx] (first vector component)
        0x31, 0xF0,                   // xor eax,esi (object field at +0xc0)
        0x42, 0x89, 0x04, 0xB7,       // mov [rdi+r14*4],eax
        0xC3
    };
    memcpy(code + 0x837360, record, sizeof record);
    d1_detour_track_code((u64)(code + 0x837360), sizeof record);
    assert(d1_detour_seal() == 0);
    u64 entries[2][4] = {0};
    _Alignas(16) u32 object[64] = {0};
    const u32 live = (1u << 13) | 1;
    object[0x24 / 4] = live;
    object[0x80 / 4] = 0x1234;
    object[0xC0 / 4] = 0x5678;
    entries[0][1] = (u64)entries[0];                // link resolves to null
    entries[1][1] = (u64)entries[1] - (u64)object;
    u8* table = code + 0x26897F0;
    *(u64*)(table + 8) = (u64)entries;
    *(u32*)(table + 0x10) = sizeof entries[0];
    *(s32*)(table + 0x28) = -1;
    struct { u8 pad[0x188]; u32 n, handles[6]; } list = {
        .n = 6, .handles = {live, UINT32_MAX, 0, 1, 0, live}
    };
    u32 out[6] = {0};
    assert(run_list(code + 0x8333E0, &list, out) == list.n);
    assert(g_counts[4] == 3);
    assert(out[0] == (0x1234 ^ 0x5678) && out[5] == out[0]);
    assert(!out[1] && !out[2] && !out[3] && !out[4]);
    puts("56578 render guard passed: two live, one empty, two retired, one recycled, full loop completed");
    return 0;
}
