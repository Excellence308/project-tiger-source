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

// The crash block's stack walk: it starts past a guard page, keeps the game's frames past 40, and ends at memory
// that is not there.
static void test_print_stack(void) {
    u8* map = mmap(NULL, 3 * 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(map != MAP_FAILED && !mprotect(map, 4096, PROT_NONE) && !munmap(map + 2 * 4096, 4096));
    u64* page = (u64*)(map + 4096);
    g_modules[0] = (Module){.name = "fake", .base = 0x1000, .size = 0x1000};
    g_num_modules = 1;
    for (int i = 0; i < 45; i++) page[i] = 0x1800;
    for (int i = 509; i < 512; i++) page[i] = 0x1800;
    assert(print_stack(page) == 48);
    assert(print_stack(page + 509) == 3);
    assert(print_stack(page - 12) == 48);
    g_num_modules = 0;
    munmap(map, 2 * 4096);
}

typedef __attribute__((sysv_abi)) void (*Pass)(void* table, void* record);
typedef __attribute__((sysv_abi)) void (*Pairs)(void* dispatch, void* pairs, s32 n, void* filter);
static int g_calls;
static __attribute__((sysv_abi)) u8 on_pair(void) { g_calls++; return 1; }

// The game's own passes and pair loops, run with a record of an entity that is not there and with pairs that have no second object.
static void test_null_guards(u8* code) {
    static u64 canary = 0x1234;
    *(u64*)(code + 0x1A1F100) = (u64)&canary;
    static _Alignas(16) u8 table[0x13500], record[0x84];
    static u8 before[sizeof table];
    memset(record + 8, 0xFF, 4);  // no entity
    static const struct { u32 fn; u8 flags; } pass[] = {{0xB58FB0, 0x10}, {0xB58CE0, 0x20}, {0xB58CE0, 0x24}, {0xB59350, 2}};
    for (int i = 0; i < 4; i++) {
        record[0x42] = 0;
        ((Pass)(code + pass[i].fn))(table, record);
        assert(g_counts[9] == (u64)i);  // nothing to do: not counted
        record[0x42] = pass[i].flags;
        ((Pass)(code + pass[i].fn))(table, record);
        assert(g_counts[9] == (u64)i + 1);
    }
    assert(!memcmp(table, before, sizeof table));

    void* vt[4] = {on_pair, on_pair, on_pair, on_pair};
    void* object = vt;
    void* dispatch[64];
    for (int i = 0; i < 64; i++) dispatch[i] = &object;
    static u8 a[16], b[16];
    a[4] = 1; b[4] = 2;
    void* pairs[4][2] = {{a, b}, {a, NULL}, {b, a}, {a, NULL}};
    ((Pairs)(code + 0xFF8790))(dispatch, pairs, 4, NULL);
    assert(g_calls == 2 && g_counts[10] == 2);
    ((Pairs)(code + 0xFF8710))(dispatch, pairs, 4, &object);  // the filter, then the add, for each of the two
    assert(g_calls == 6 && g_counts[10] == 4);
}

// The poll of the session requests (0x2B60F0) on a request that the main thread marks finished between the poll's two questions,
// with the game's own answers to them.
#define GAME_ABI __attribute__((sysv_abi))
static u8 g_request[0x80];
static int g_marks, g_ends, g_told, g_well;
static GAME_ABI u8 done_well(void* request) {
    u8 yes = ((GAME_ABI u8 (*)(void*))(0x400000ull + 0x2BA0B0))(request);
    if (g_marks) *(u32*)(g_request + 0x10) = 3;  // 0x23AB7B
    return yes;
}
static GAME_ABI void ends(void* request) { (void)request; g_ends++; }
static GAME_ABI void told(u32 msi, u32 well) { g_told += msi == 5; g_well = (int)well; }
static void poll_request(u32 state, u32 status, int marks) {
    static u64 canary;
    static void* table[6];
    u8* code = (u8*)0x400000;
    table[0] = (void*)ends; table[2] = code + 0x2BA0A0; table[4] = (void*)done_well; table[5] = code + 0x2BC970;
    static const u32 pages[] = {0xE4000, 0x23A000, 0x2B6000, 0x2BA000, 0x2BC000, 0x2C1000};  // the poll and what it calls
    for (int i = 0; i < 6; i++) assert(!mprotect(code + pages[i], 4096, PROT_READ | PROT_EXEC));
    *(u64**)(code + 0x1A1F100) = &canary;
    if (state) {
        memset(g_request, 0, sizeof g_request);
        *(void**)g_request = table;
        *(u32*)(g_request + 0x10) = state;   // 2: running, 3: finished
        *(u64*)(g_request + 0x60) = 0x10000; // the web request
        *(u32*)(g_request + 0x70) = status;
        *(u32*)(code + 0x266EC48) = 2;       // the operation: not the update, whose failures the game forgives
        *(void**)(code + 0x266EC50) = g_request;
        *(void**)(code + 0x266EC58) = (void*)told;
        *(u32*)(code + 0x266EC60) = 5;
        g_ends = g_told = g_well = 0;
    }
    g_marks = marks;
    ((GAME_ABI void (*)(void))(code + 0x2B60F0))();
}
static void test_session_result(void) {
    poll_request(2, 201, 1);  // it ends well between the two questions
    assert(!g_told && !g_ends && g_counts[11] == 1);
    poll_request(0, 0, 0);    // the next tick
    assert(g_told == 1 && g_well == 1 && g_ends == 1);
    poll_request(2, 201, 0);  // still running: nothing yet
    assert(!g_told && !g_ends);
    poll_request(3, 500, 0);  // a real failure stays one
    assert(g_told == 1 && !g_well && g_ends == 1);
    poll_request(2, 500, 1);  // also when it fails between the two questions
    assert(g_told == 1 && !g_well && g_ends == 1 && g_counts[11] == 1);
}

// The game's own pass over a state's resources (0x1022D00): a list with room for one whose count says otherwise.
typedef struct { s64 fields; u32 tag, size; u64 pad; s32 array, pad2; struct { u32 pad, at, bit, start; u8 kind, optional, pad2[2]; u32 child; u8 counted, pad3[3]; u32 pad4; s32 count_at, pad5; } f[3]; } Type;
_Static_assert(sizeof(((Type*)0)->f[0]) == 40, "a field is 40 bytes");
static int g_asked;
static GAME_ABI u32 ask(void) { g_asked++; return 1; }
static u32 ask_about(u8* code, Type* type, s32* state) {
    u32 mask[8];
    memset(mask, 0xFF, sizeof mask);
    struct { void* mask; u32 pad, bit; void* state; void* extra; } about = {mask, 0, 0, state, NULL};
    g_asked = 0;
    return ((GAME_ABI u32 (*)(void*, void*))(code + 0x1022D00))(type, &about);
}
static void test_list_count(u8* code) {
    static u64 canary = 0x4321;
    static Type item = {.fields = 1, .f = {{.kind = 2}, {.kind = 0xF0}, {.kind = 0xF0}}};  // past the one field: nonsense
    static Type list = {.fields = 2, .f = {{.kind = 5}, {.at = 4, .kind = 1, .counted = 1}}};
    static Type lists = {.fields = 1, .array = 1, .f = {{.kind = 1, .counted = 1}}};
    static struct { u8 pad[0x48]; u64 to_type; } row;
    static struct { u8 pad[0x10]; void* rows; u8 pad2[0x18]; u32 row_size; s32 link; } classes = {.rows = &row};
    static void* registry = &classes;
    assert(!mprotect(code + 0x1022000, 2 * 4096, PROT_READ | PROT_EXEC));
    row.to_type = (u64)&item - (u64)&row.to_type;
    *(u64**)(code + 0x1A1F100) = &canary;
    *(void**)(code + 0x1A238A0) = &registry;
    for (int i = 0; i < 40; i++) ((void**)(code + 0x1912490))[i] = (void*)ask;
    s32 state[8] = {1};
    assert(ask_about(code, &list, state) == 1 && g_asked == 2 && state[0] == 1 && !g_counts[12]);
    state[0] = 3;  // the crash
    assert(ask_about(code, &list, state) == 1 && g_asked == 1 && state[0] == 0 && g_counts[12] == 1);
    state[0] = 1;
    assert(ask_about(code, &lists, state) == 1 && g_asked == 1 && state[0] == 1 && g_counts[12] == 1);
    state[0] = 0x7FFFFFFF;
    assert(ask_about(code, &lists, state) == 1 && g_asked == 0 && state[0] == 0 && g_counts[12] == 2);
}

// The game's own four walks that copy a state (0x1022740 and 0x1025DB0 from the layout whose offsets are second in a field, the others
// from the first), on a list with room for one that is followed by memory the copy must not touch.
static int g_copied;
static GAME_ABI void copy4(s32* from, s32* to) { *to = *from; g_copied++; }
static void test_copied_count(u8* code) {
    static u64 canary = 0x5678;
    static Type list = {.fields = 2, .f = {{.kind = 5}, {.pad = 4, .at = 4, .kind = 1, .counted = 1}}};
    static Type items = {.fields = 1, .array = 1, .f = {{.pad = 4, .at = 4, .kind = 5}}};
    static Type lists = {.fields = 1, .array = 1, .f = {{.kind = 1, .counted = 1}}};
    static struct { u8 pad[0x48]; u64 to_type; } row;
    static struct { u8 pad[0x10]; void* rows; u8 pad2[0x18]; u32 row_size; s32 link; } classes = {.rows = &row};
    static void* registry = &classes;
    static const u32 walk[] = {0x10221C0, 0x1022740, 0x1024790, 0x1025DB0};
    assert(!mprotect(code + 0x1022000, 5 * 4096, PROT_READ | PROT_EXEC));
    row.to_type = (u64)&items - (u64)&row.to_type;
    *(u64**)(code + 0x1A1F100) = &canary;
    *(void**)(code + 0x1A238A0) = &registry;
    for (int i = 0; i < 42; i++) ((void**)(code + 0x19135A0 + 0x150))[i] = ((void**)(code + 0x19135A0 + 0x2A0))[i] = (void*)copy4;
    u64 before = g_counts[13];
    for (int w = 0; w < 4; w++) {
        for (int kind = 0; kind < 2; kind++) {
            static const s32 counts[] = {1, 0, 2, 0x7FFFFFFF};
            for (int c = 0; c < 4; c++) {
                s32 state[8] = {counts[c], 7, 8, 9}, copy[8] = {0, 0, 55, 55};
                u32 mask[8];
                struct { void *from, *over; void* mask; u32 a, b; void* to; void* extra; } about = {state, copy, mask, 0, 0, copy, NULL};
                memset(mask, 0xFF, sizeof mask);
                g_copied = 0;
                ((GAME_ABI void (*)(void*, void*))(code + walk[w]))(kind ? &lists : &list, &about);
                int bad = counts[c] > 1;
                before += (u64)bad;
                assert(g_counts[13] == before && copy[2] == 55 && copy[3] == 55);
                assert(state[0] == (bad ? 0 : counts[c]) && (kind || copy[0] == state[0]));
                assert(g_copied == !kind + (counts[c] == 1));
            }
        }
    }
}

// The game's own lookup of a hash in a definition's map (0x324870) on maps that are there and one that is gone.
static void test_stale_map(u8* code) {
    int (*find)(const void*, u32, u16*) __attribute__((sysv_abi)) = (void*)(code + 0x324870);
    _Alignas(16) struct { u32 seed, pad, size, pad2; u64 offset; u8 gap[24]; struct { u32 hash; s16 index; u16 flags; } e[4]; } map = {0};
    map.offset = (u64)((u8*)map.e - (u8*)&map) - 0x20;
    for (int i = 0; i < 4; i++) { map.e[i].hash = 0xABCD1234; map.e[i].index = 7; map.e[i].flags = 3; }
    u16 more = 9;
    for (map.size = 1; map.size <= 4; map.size *= 2) assert(find(&map, 0xABCD1234, &more) == 7 && more == 3);
    map.size = 4;
    assert(find(&map, 0x1111, &more) == -1 && more == 0 && g_counts[15] == 0);
    static const u32 gone[] = {0, 3, 0x40000, 0x80000000, 0xFFFFFFFF, 0x0B5D1237};
    for (int i = 0; i < 6; i++) {
        map.size = gone[i]; more = 9;
        assert(find(&map, 0xABCD1234, &more) == -1 && more == 0 && g_counts[15] == (u64)i + 1);
    }
    puts("56578 stale map passed: real maps answer as before, a size that cannot be is \"not found\"");
}

// F10 > Tester's last errors: the newest first, the same one once, the oldest gone.
static void test_log_errors(void) {
    char b[200];
    assert(!d1_log_error(0, b, sizeof b));
    d1_log("[vk] all is well");
    assert(!d1_log_error(0, b, sizeof b));
    for (int i = 0; i < 6; i++) d1_log("[test] try %d failed", i);
    d1_log("[test] try %d failed", 4);
    assert(d1_log_error(0, b, sizeof b) && strstr(b, "try 4") && d1_log_error(1, b, sizeof b) && strstr(b, "try 5"));
    assert(d1_log_error(3, b, sizeof b) && strstr(b, "try 2") && !d1_log_error(4, b, sizeof b));
}

// The game's own step from a callback's number to its function (0x1CFCA0), for numbers that stand for none, one that is there and one
// whose function is null. The lookup itself is replaced.
static GAME_ABI u32 seven(void) { return 7; }
static void test_missing_callback(u8* code) {
    struct { u32 number, more; GAME_ABI u32 (*fn)(void); u64 adjust; } out;
    static const u32 gone[2] = {0, UINT32_MAX};
    for (int i = 0; i < 2; i++) {
        u32 in[2] = {gone[i], 5};
        memset(&out, 0xEE, sizeof out);
        ((GAME_ABI void (*)(void*, const u32*))(code + 0x1CFCA0))(&out, in);
        assert(out.number == gone[i] && out.more == 5 && !out.adjust && !((u64)out.fn & 15));
        assert(out.fn() == 0 && g_counts[16] == (u64)i + 1);
    }
    static u64 found[2] = {0, 0x40};
    u8 known[] = {0xB0, 1, 0xC3}, look[11] = {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xC3};  // mov al,1; ret   mov rax,found; ret
    memcpy(look + 2, &(u64){(u64)found}, 8);
    assert(!mprotect(code + 0xE9000, 4096, PROT_READ | PROT_WRITE) && !mprotect(code + 0x1D2000, 4096, PROT_READ | PROT_WRITE));
    memcpy(code + 0xE93E0, known, sizeof known);
    memcpy(code + 0x1D21C0, look, sizeof look);
    assert(!mprotect(code + 0xE9000, 4096, PROT_READ | PROT_EXEC) && !mprotect(code + 0x1D2000, 4096, PROT_READ | PROT_EXEC));
    for (int there = 0; there < 2; there++) {
        found[0] = there ? (u64)seven : 0;
        ((GAME_ABI void (*)(void*, const u32*))(code + 0x1CFCA0))(&out, (u32[2]){4, 5});
        assert(out.adjust == (there ? 0x40 : 0) && out.fn() == (there ? 7 : 0));
    }
    assert(g_counts[16] == 4);  // the null one counts when it is looked up and when it is called
}

// An object that waits to send an update: only one without a marked field stops waiting.
static void test_blank_update(u8* code) {
    u8* e = code + 0x28832D8 + 3 * 128;
    u64 r[16] = {[4] = 3 * 128};
    u32 list[2] = {0};
    assert(!mprotect(code + 0x2C7000, 4096, PROT_READ | PROT_EXEC));
    for (int i = 0; i < 5; i++) {
        static const struct { u32 word, second, flags, left; } c[] = {{1, 0, 3, 3}, {0, 0, 3, 1}, {0, 0, 1, 1}, {0, 8, 2, 2}, {0, 0, 2, 0}};
        memset(e, 0, 128);
        *(u32*)(e + 0x18) = c[i].word;
        if (i >= 3) {  // a list of 40 bits
            list[1] = c[i].second;
            *(u32**)(e + 0x18) = list;
            *(u32*)(e + 0x20) = 0x3FFE | 40 << 14;
        }
        *(u16*)(e + 0x78) = (u16)c[i].flags;
        int blank = ((GAME_ABI u8 (*)(void*))(code + 0x2C7650))(e + 0x18);
        if (i >= 3) assert(blank == (i == 4));  // the game's own answer
        on_update(r, NULL);
        assert(*(u16*)(e + 0x78) == c[i].left);
    }
    assert(g_counts[17] == 2);
}

// A handle's object whose page is gone has no owner; a good one is left alone.
static void test_handle_owner(u8* code) {
    _Alignas(16) u64 slot[2] = {0, 0};
    u64 r[16] = {[10] = ~0ull, [13] = (u64)slot - 0x40, [15] = 0x40};
    on_handle_owner(r, NULL);
    assert(r[13] == (u64)slot - 0x40 && g_counts[18] == 0);
    r[13] = 0x40;  // below the test's first readable address
    on_handle_owner(r, NULL);
    u64 at = r[13] + r[15];
    assert(g_counts[18] == 1 && *(u64*)(at + 8) == 0 && *(u32*)(at + 0xB8) == 0xFFFFFFFF);
    assert(code[0xBA7EA0] == 0xE9 && code[0xBA7F59] == 0xE9);
}

// A probe's own shape is never looked at or counted; a body that is gone counts.
static void test_stale_node(void) {
    static u64 body[6];
    u64 r[16] = {[1] = (u64)body, [15] = 0x40};
    on_probe_shape(r, NULL);
    on_stale_node(r, NULL);
    assert(r[15] == (u64)g_node_sink && r[1] == (u64)body && g_counts[5] == 0);
    r[1] = 0x40;
    on_stale_node(r, NULL);
    assert(r[1] == (u64)g_node_sink && g_counts[5] == 1);
}

// The game's own removal from a peer's list, for a view whose world has another number than when it joined.
static void test_left_view(u8* code) {
    static u64 canary, view[2][0x40];
    *(u64*)(code + 0x1A1F100) = (u64)&canary;
    static _Alignas(16) u8 list[0x200];
    static const u32 pages[] = {0x68000, 0xB62000};
    for (int i = 0; i < 2; i++) assert(!mprotect(code + pages[i], 4096, PROT_READ | PROT_EXEC));
    *(u32*)(list + 0x10) = *(u32*)(list + 0xA0) = 2;
    for (u64 i = 0; i < 2; i++) {
        *(u64*)(list + 0x18 + 16 * i) = *(u64*)(list + 0xA8 + 0x58 * i) = 100 + i;
        *(u64*)(list + 0xB0 + 0x58 * i) = (u64)view[i] + 0x100;
    }
    // rbx: the view, as both callers hold it
    u64 rdi = (u64)list, rsi = 200, rax = (u64)code + 0xB621B0;
    __asm__ volatile("mov %%rsp,%%r12; and $-16,%%rsp; call *%%rax; mov %%r12,%%rsp"
                     : "+D"(rdi), "+S"(rsi), "+a"(rax) : "b"(view[1]) : "rcx", "rdx", "r8", "r9", "r10", "r11", "r12", "memory", "cc");
    assert(g_counts[19] == 1 && *(u32*)(list + 0xA0) == 1 && *(u64*)(list + 0xB0) == (u64)view[0] + 0x100);
    u64 r[16] = {[9] = (u64)list, [10] = 100, [12] = (u64)view[0]};
    on_view_leaves(r, NULL);
    assert(r[10] == 100 && g_counts[19] == 1);  // the right number: left alone
}

static void test_label(void) {
    u8 frame[0x200];
    u64 r[16] = {[11] = (u64)frame + 0x180, [15] = 2};
    *(u32*)(frame + 0x180 - 0x11C) = 5;
    on_label(r, NULL);
    assert(r[15] == 2 && g_counts[20] == 0);
    r[15] = 0xFFFFFFFF;
    on_label(r, NULL);
    assert(r[15] == 5 && g_counts[20] == 1);
}

// The game's own reader of a typed value and its own attachment, each given what ended the game.
static void test_value_type(u8* code) {
    u64 r[16] = {[15] = 41};
    on_value_type(r, NULL);
    assert(r[15] == 41 && g_counts[21] == 0);
    _Alignas(16) u8 out[16] = {0xFF}, bits[16] = {49 << 2}, stream[0x80] = {0};
    *(u64*)(stream + 8) = (u64)bits + sizeof bits;
    *(s32*)(stream + 0x30) = 64;  // nothing read ahead
    *(u64*)(stream + 0x38) = (u64)bits;
    assert(!mprotect(code + 0x1913000, 4096, PROT_READ | PROT_WRITE));
    static const u32 runs[] = {0x72000, 0x2C0000, 0x102E000};  // its reader of bits, the ret, its own second half
    for (int i = 0; i < 3; i++) assert(!mprotect(code + runs[i], 4096, PROT_READ | PROT_EXEC));
    *(u64*)(code + 0x1913060 + 0x3F0) = (u64)code + 0x2C03A0;  // what the loader puts there for type 0: a ret
    __attribute__((sysv_abi)) void (*game)(void*, int, void*, void*, void*) = (void*)(code + 0x102DFC0);
    game(out, 8, NULL, stream, NULL);
    assert(out[0] == 0 && g_counts[21] == 1);
}
static void test_unset_parent(u8* code) {
    u64 entry[8] = {0};
    __attribute__((sysv_abi)) void (*follow)(int, void*, int) = (void*)(code + 0x32F5C0);
    follow(0, entry, 1);  // without the guard: a fault at 0x325DBC
    assert(g_counts[22] == 1);
}

int main(void) {
    test_log_errors();
    test_print_stack();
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
    // Orders reach a device that is not active, only where all eleven sites have the known bytes.
    assert(!mprotect(code + 0x5D1000, 3 * 4096, PROT_READ | PROT_WRITE));
    assert(!mprotect(code + 0x404000, 4096, PROT_READ | PROT_WRITE));
    assert(!setenv("D1_DEVICE_ORDERS_ALL", "0", 1));
    assert(device_skip() == 1 && code[0x5D18C4] == 0x73);
    assert(!unsetenv("D1_DEVICE_ORDERS_ALL"));
    code[0x5D33D0] ^= 1;  // the last site's displacement
    assert(device_skip() == -1 && code[0x5D18C4] == 0x73);
    code[0x5D33D0] ^= 1;
    assert(!setenv("D1_CRASH_GUARDS", "0", 1));
    d1_guards_install();
    assert(!g_counts && code[0x833411] == original);
    assert(!unsetenv("D1_CRASH_GUARDS"));
    // One wrong byte leaves a whole group out (tried before the counters exist: nothing may be written).
    code[0xB593DE] ^= 1; code[0xFF8759] ^= 1;
    assert(!null_guards() && code[0xB5900E] == 0x41 && code[0xFF87B7] == 0x48);
    code[0xB593DE] ^= 1; code[0xFF8759] ^= 1;
    d1_guards_install();
    assert(g_counts && code[0x833411] == 0xE9);
    static const u32 null_site[] = {0xB5900E, 0xB58D43, 0xB58D48, 0xB593D6, 0xFF87B7, 0xFF8740};
    for (int i = 0; i < 6; i++) assert(code[null_site[i]] == 0xE9);
    assert(code[0x1CFCE0] == 0xE9 && *(u32*)(code + 0x1CFCBF) && code[0xB54D3F] == 0xE9);
    assert(code[0x274C4A] == 0xE9 && code[0x324893] == 0xE9);
    assert(code[0x92A875] == 0x90 && code[0x92A876] == 0xE9 && *(s32*)(code + 0x92A877) == 0x3A0);
    static const struct { u32 site; int n; } door[] = {{0x5D18C4, 2}, {0x5D1924, 2}, {0x5D1984, 2}, {0x5D2CA6, 6}, {0x5D2E48, 2}, {0x5D2F4B, 6},
        {0x5D3DBA, 2}, {0x5D3E4A, 2}, {0x5D3EDA, 2}, {0x404178, 6}, {0x5D33CE, 6}};
    for (int i = 0; i < 11; i++) {
        for (int k = 0; k < door[i].n; k++) assert(code[door[i].site + k] == 0x90);
        assert(code[door[i].site + door[i].n] != 0x90);
    }
    // the render guards: every site's bytes are the real executable's
    assert(code[0x935322] == 0xE9 && code[0x935341] == 0xE9 && code[0x7D6AA6] == 0xE9 && code[0x3458D3] == 0xE9);
    assert(code[0xB621B0] == 0xE9 && code[0x65FD84] == 0xE9);
    static const u32 typed[] = {0x102C243, 0x102C2B3, 0x102CE73, 0x102CEE3, 0x102D88B, 0x102DFEB, 0x32F5C0};
    for (int i = 0; i < 7; i++) assert(code[typed[i]] == 0xE9);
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
    test_missing_callback(code);
    test_blank_update(code);
    test_handle_owner(code);
    test_stale_node();
    test_left_view(code);
    test_label();
    test_value_type(code);
    test_unset_parent(code);
    test_stale_map(code);
    test_null_guards(code);
    test_session_result();
    test_list_count(code);
    test_copied_count(code);
    puts("56578 missing callback passed: one that isn't there is a call that does nothing");
    puts("56578 blank update passed: only a wait without a marked field is called off");
    puts("56578 copied list count passed: none of the four copies writes past a list's room");
    puts("56578 list count passed: a count past the list's room empties the list instead of ending the game");
    puts("56578 null guards passed: absent entity in all three passes, two of four physics pairs without an object");
    puts("56578 session result passed: a good answer between two questions waits a tick, real failures are told at once");
    puts("56578 render guard passed: two live, one empty, two retired, one recycled, full loop completed");
    return 0;
}
