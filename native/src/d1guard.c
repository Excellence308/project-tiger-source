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
//   stale node     0x935322 / 0x935341: the per-frame cull loop reads a flag byte (+0x28) of nodes that can
//                  dangle after slice-set changes. 0x30 bytes unreadable: a zeroed node instead, so the
//                  code takes its own "no node" path. The list is a ground probe's hits (only 0x4D2B40 fills it, only
//                  0x4D2DD1 reads it), and the first node of each is the probe's own shape: its flag is always 0, and it
//                  lay on the stack of the thread that cast, gone when it is read. So the first is always the zeroed
//                  node, unasked and uncounted (it was counted about 100 times a second); only the second can be stale.
//   handle unhook  0x7D6AA6 mov r11d,[rax+r10*8+0x14]: after a world change an object's id array can point
//                  at nothing. Unreadable: the invalid handle 0xFFFFFFFF, and r8 (the loop's count) ends it.
//   slice mask     0x3458D3 and rdi,[rsi+rax+8]: a slice set with no registered record gives a null page
//                  (load crashes). Null: an empty mask (rax = rdx = 0), continue at 0x3458E8.
//   stack walk     0x5D2EF..0x6494E: the game's call-stack capture follows rbp links without checking them.
//                  A fault on a link read is taken as the end of the stack (d1_guard_fault, from the
//                  crash handler).
//   absent entity  0xB5900E, 0xB58D43, 0xB58D48, 0xB593D6: three passes over a batch of received entity records look each
//                  entity up and use the null of one that is not here (crash at 0xB579F6). Null: the pass's own
//                  "flag not set" exit, as the pass at 0xB58D60 does itself. The batch frees its records later anyway.
//   physics pair   0xFF87B7 / 0xFF8740: the broad phase names its boundary node, which has no object, as the second of a pair.
//                  Null: the next pair. No contact can exist for such a pair, as adding one reads the object first.
//   hitch halt     0x92A875 je 0x92AC1B: the thread BLOCK_DETECT ends the game when a watched job stands longer than its
//                  limit (a disk or a driver on a PC can). The je becomes a jmp: the game's own report-only path, and the
//                  game carries on when the job does. D1_HITCH_HALT=1 keeps the halt.
//   device orders  eleven jae after bt ecx,eax: an order to a device group, to one device or object, a device's whole state, and
//                  the check for a door that opens for who comes near all skip a device whose bit in the active-entity
//                  table is clear. A map-placed door (the Exclusion Zone's garage, the first door of The Coming War)
//                  stays shut for good that way. The jumps become nops: the order reaches every device.
//                  D1_DEVICE_ORDERS_ALL=0 keeps the skip.
//   session result 0x2B6294 mov edi,0x13; mov esi,4: a tick job asks a session request "done well?" (no), then "still running?"
//                  (no), and takes that for a failure. The main thread can mark the request finished between the two (0x23AB7B).
//                  The error the job then asks for (0x2BC970) is 0 only when the request is done well: that goes to the
//                  function's end, and the next tick finds it done. Left alone, a new session now and then "fails" on a good
//                  answer, and the player is back at the title (error.platform_session_not_failed).
//   list count     0x10231AA / 0x1023332 mov [rbp-0x658],rax: before an object's state is used, a pass at 0x1022D00 asks whether
//                  the resources it names are there. For a list it takes the count from the state without a check: a count
//                  past the list's room walks off the type's fields and calls through type 0 (0x10231FF, fault address
//                  0x801D12410; three players of one fireteam within two seconds). [rbp-0x658] holds the room. A count
//                  past it becomes 0, in the state too: the copies and comparisons that follow trust the same number.
//   copied count   the four walks that copy a state field by field (0x10221C0, 0x1022740, 0x1024790, 0x1025DB0) take a list's count
//                  the same way, and not every copy comes after the pass above: past the room they write beyond the copy
//                  (a crash in the 4-byte copy they call, 0x102E472). Just before the count is read, one past the room
//                  becomes 0 in both the state and the copy.
//   no definition  0x274C4A cmp qword [rax+0x18],0: a list of needs is looked up by the number of a definition, and number 0xFFFF
//                  has none (fault address 0x18; one player twice, with the same registers). Null: an empty list, as the caller
//                  takes the next lookup of the same number.
//   stale map      0x324893 mov r8d,[rdi+8]; dec r8d: a hash is looked up in the map of a parent's definition, and the map can be
//                  gone by then (fault at 0x3248A7, two seconds after a Crucible match, while the orbit loaded). Its size is a
//                  power of two. Anything else, or more than its 16-bit answers can name: the function's own "not found".
//   missing callback 0x1CFCA0 turns the number of a callback into its function. For one that isn't there (any more) it leaves null, and
//                  none of its 28 callers asks before the call (jump to 0 from 0x3553C3, one player). They get a function that does
//                  nothing and returns 0 instead: there is nothing that could have been called.
//   blank update   0xB54D3F mov rax,[rsp+0x70]; test byte [rax],2: an object waits to send an update in which no field is marked, and
//                  the game halts ("Injecting an update into gameworld with a blank update mask", one player in a mission). Its own
//                  request (0xB56538) never asks for such an update; what blanks one that waits is not known. The wait is called
//                  off: there is nothing in it to send.
//   handle's owner 0xBA7EA0 / 0xBA7F59 and rsi,[rdx+rax+8]: two functions take a handle to its object and give back the handle at
//                  +0xB8 of it, or -1. The handle they find can be a stale one (fault addresses 0xDEADBEF7 and 0x14FEFE0FC6, two
//                  players within a few minutes). Unreadable: an object whose +0xB8 is -1.
//   left view      0xB621B0: a peer's list has room for three worlds' views and is never checked. A view that goes is looked up by
//                  its world's number of that moment; when the number has changed since it joined, the view stays. The fourth
//                  then lies over the counts behind the list (0xB61F89, 0xB62458, 0xB63A05, 0xB63A18, 0xB5E222: nine crashes in
//                  two days, the pointer's upper half being the flag at +0x1BC). Both callers hold the view in rbx, and the
//                  list has its address: it goes by the number it joined with.
//   no own player  0x65FD84 movzx r12d,ax: the label over a player compares levels with the PC's own player. Without one the number
//                  is -1, read as entry 0xFFFF of the players (fault at 0x6600F5). The player is compared with itself: no
//                  difference.
//   unknown type   0x102C243 (and five more): a value of an update from another console begins with its type, six bits that choose its
//                  reader from a table of 42. A higher number, from an update read out of step, takes a function of the table behind
//                  it, which copies to an address made of the value's place (0x102E452 with type 49, 0x102E472 with type 61: two
//                  players). It is read as type 0, nothing: as the game reads an empty value. What put the reading out of step is
//                  not known.
//   unset parent   0x32F5C0: an object follows the one it is attached to by a reference at +0x18. One that was never set (handle
//                  and place both 0) has no object (fault address 0x18 at 0x325DBC, one player). The object stays where it is. Not
//                  the game's own answer for "no object", -1: the caller takes it as a place in its table.
// D1_CRASH_GUARDS=0 leaves them all out. Each logs the first time it catches one, and again at ten times as many.
#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>

#include "d1.h"
#include "d1rules.h"

static u64* g_counts;  // near the eboot (the stubs count with rip-relative increments)
#define NGUARDS 23
static u64 g_seen[NGUARDS];
static const char* k_names[NGUARDS] = {"entity bucket (eboot+0x4cd7ea)", "handle slot loop (eboot+0x336b67)",
                                       "handle slot object (eboot+0xd2348)", "ground-probe result store (eboot+0x20f34f)",
                                       "render object lookup (eboot+0x833411)", "stale render node (eboot+0x935341)",
                                       "handle unhook (eboot+0x7d6aa6)", "slice mask (eboot+0x3458d3)", "stack walk (eboot+0x5d2ef)",
                                       "record of an absent entity (eboot+0xb579f6)", "physics pair without an object (eboot+0xff87c3)",
                                       "session result (eboot+0x2b6294)", "list count past its room (eboot+0x1022d00)",
                                       "copied list count past its room (eboot+0x102e472)", "definition that is not there (eboot+0x274c4a)",
                                       "definition map that is gone (eboot+0x324870)", "missing callback (eboot+0x1cfca0)",
                                       "blank update (eboot+0xb54d3f)", "owner of a stale handle (eboot+0xba7f59)", "view left in a peer's list (eboot+0xb621b0)",
                                       "label without an own player (eboot+0x6600f5)",
                                       "value of an unknown type (eboot+0x102e452)", "parent never set (eboot+0x325dbc)"};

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
    return d1_module_by_addr(D1_EBOOT + site) &&
           !memcmp((void*)(D1_EBOOT + 0x8333E0), compare, 8) &&
           !memcmp((void*)(D1_EBOOT + site + sizeof load), next, sizeof next) &&
           !memcmp((void*)(D1_EBOOT + site - sizeof resolve), resolve, sizeof resolve) &&
           !memcmp((void*)(D1_EBOOT + reload), tail, sizeof tail) &&
           d1_pointer_guard(site, load, sizeof load, D1_GUARD_RAX, compare, sizeof compare,
                            load, sizeof load, site + sizeof load, NULL, 0, reload, count);
}

static void count(int i) { __atomic_add_fetch(&g_counts[i], 1, __ATOMIC_RELAXED); }
static _Alignas(16) u8 g_node_sink[0x40];               // a node whose flag byte (+0x28) is not 1
static _Alignas(16) u32 g_unhook_sink = 0xFFFFFFFF;     // the handle the function itself rejects
// regs: rflags, r15 ... r8, rdi, rsi, rbp, rbx, rdx, rcx, rax (detour.c)
static void on_probe_shape(u64* r, float* x) { (void)x; r[15] = (u64)g_node_sink; }
static void on_stale_node(u64* r, float* x) {
    (void)x;
    if (d1_mem_valid(r[1], 0x30)) return;
    r[1] = (u64)g_node_sink;
    count(5);
}
static void on_unhook(u64* r, float* x) {
    (void)x;
    u64 r10 = r[6];
    if (d1_mem_valid(r[15] + r10 * 8 + 0x14, 4)) return;
    r[15] = (u64)&g_unhook_sink - r10 * 8 - 0x14;  // the displaced load then reads the sink
    r[8] = (r10 + 1) & 0xFFFFFFFF;                 // and the loop ends after this pass
    count(6);
}

static _Alignas(16) const u32 g_owner_sink[0x30] = {[0xB8 / 4] = 0xFFFFFFFF};  // +8: the object is this slot itself
static void on_handle_owner(u64* r, float* x) {
    (void)x;
    u64 slot = r[13] + r[15];
    if (d1_mem_valid(slot, 16) && d1_mem_valid(slot - (r[10] & *(u64*)(slot + 8)) + 0xB8, 4)) return;
    r[13] = (u64)g_owner_sink - r[15];
    count(18);
}
static int handle_owner(void) {  // both sites or neither
    static const u64 site[2] = {0xBA7EA0, 0xBA7F59};
    static const u8 span[5] = {0x48, 0x23, 0x74, 0x02, 0x08}, next[6] = {0x48, 0x01, 0xC2, 0x48, 0x29, 0xF2};  // add rdx,rax; sub rdx,rsi
    for (int i = 0; i < 2; i++)
        if (memcmp((void*)(D1_EBOOT + site[i]), span, sizeof span) || memcmp((void*)(D1_EBOOT + site[i] + 5), next, sizeof next)) return 0;
    return d1_detour(site[0], span, 5, on_handle_owner) && d1_detour(site[1], span, 5, on_handle_owner);
}

// A list: how many at +0xA0, 0x58 bytes each from +0xA8: the number, then the address of +0x100 in the view.
static void on_view_leaves(u64* r, float* x) {
    (void)x;
    for (s32 i = 0; i < *(s32*)(r[9] + 0xA0) && i < 3; i++) {
        const u64* e = (u64*)(r[9] + 0xA8 + 0x58 * (u64)i);
        if (e[1] != r[12] + 0x100 || e[0] == r[10]) continue;
        r[10] = e[0];
        count(19);
        return;
    }
}
static int view_leaves(void) {
    static const u8 span[6] = {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57}, joins[8] = {0x4E, 0x89, 0x8C, 0x33, 0xB0, 0, 0, 0};  // mov [rbx+r14+0xB0],r9
    return !memcmp((void*)(D1_EBOOT + 0xB62067), joins, sizeof joins) && d1_detour(0xB621B0, span, sizeof span, on_view_leaves);
}

static void on_label(u64* r, float* x) {
    (void)x;
    if ((u16)r[15] != 0xFFFF) return;
    u16 other = *(u16*)(r[11] - 0x11C);  // whose label it is
    r[15] = other == 0xFFFF ? 0 : other;
    count(20);
}
static int label(void) {
    static const u8 span[10] = {0x44, 0x0F, 0xB7, 0xE0, 0x8B, 0x8D, 0xE4, 0xFE, 0xFF, 0xFF}, next[3] = {0x83, 0xF9, 0xFF};
    return !memcmp((void*)(D1_EBOOT + 0x65FD8E), next, sizeof next) && d1_detour(0x65FD84, span, sizeof span, on_label);
}

static void on_value_type(u64* r, float* x) {
    (void)x;
    if ((u32)r[15] < 42) return;
    r[15] = 0;
    count(21);
}
static int value_types(void) {  // right after each read of the six bits; all sites or none
    static const struct { u32 site; u8 n, code[8]; } s[] = {
        {0x102C243, 7, {0x48, 0x8B, 0x04, 0xC1, 0x4C, 0x89, 0xEF}},        // mov rax,[rcx+rax*8]; mov rdi,r13
        {0x102C2B3, 6, {0x89, 0xC0, 0x48, 0x8D, 0x7D, 0xC8}},              // mov eax,eax; lea rdi,[rbp-0x38]
        {0x102CE73, 8, {0x48, 0x8B, 0x84, 0xC1, 0x50, 0x01, 0, 0}},        // mov rax,[rcx+rax*8+0x150]
        {0x102CEE3, 6, {0x89, 0xC0, 0x48, 0x8D, 0x7D, 0xC8}},
        {0x102D88B, 7, {0x41, 0x89, 0xC6, 0x49, 0x8D, 0x7F, 0x04}},        // mov r14d,eax; lea rdi,[r15+4]
        {0x102DFEB, 7, {0x41, 0x89, 0xC6, 0x49, 0x8D, 0x7F, 0x04}},
    };
    for (int i = 0; i < 6; i++)
        if (memcmp((void*)(u64)(D1_EBOOT + s[i].site), s[i].code, s[i].n)) return 0;
    for (int i = 0; i < 6; i++)
        if (!d1_detour(s[i].site, s[i].code, s[i].n, on_value_type)) return 0;
    return 1;
}

static int unset_parent(u64* count) {
    static const u8 span[6] = {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57};
    static const u8 set[] = {
        0x48, 0x8B, 0x46, 0x20, 0x8B, 0x4E, 0x18,     // mov rax,[rsi+0x20]; mov ecx,[rsi+0x18]: both free here
        0x48, 0x09, 0xC8, 0x48, 0x83, 0xF8, 0x01,     // or rax,rcx; cmp rax,1
        0x19, 0xC0                                    // sbb eax,eax (0 unless both are 0)
    };
    return *(u8*)(D1_EBOOT + 0x32F5B5) == 0xC3 &&
           d1_pointer_guard(0x32F5C0, span, sizeof span, D1_GUARD_RSI, set, sizeof set, span, sizeof span, 0x32F5C6, NULL, 0, 0x32F5B5, count);
}

static void list_count_check(u64* r, s64 offset) {
    if ((s64)r[15] <= *(s64*)(r[11] - 0x658)) return;
    r[15] = 0;
    *(s32*)(r[5] + (u64)offset) = 0;  // where the game has just read it
    count(12);
}
static void on_list_count(u64* r, float* x) { (void)x; list_count_check(r, *(s32*)(r[4] + r[7] * 8 + 0x40)); }
static void on_nested_list_count(u64* r, float* x) { (void)x; list_count_check(r, *(s64*)(r[11] - 0x688)); }
static int list_count(void) {  // both sites or neither
    static const u8 span[7] = {0x48, 0x89, 0x85, 0xA8, 0xF9, 0xFF, 0xFF};
    static const u8 before[4] = {0x49, 0x63, 0x04, 0x03};  // movsxd rax,[r11+rax]
    static const u64 site[2] = {0x10231AA, 0x1023332};
    for (int i = 0; i < 2; i++)
        if (memcmp((void*)(D1_EBOOT + site[i] - 4), before, 4) || memcmp((void*)(D1_EBOOT + site[i]), span, 7)) return 0;
    return d1_detour(site[0], span, 7, on_list_count) && d1_detour(site[1], span, 7, on_nested_list_count);
}

// The walk has just put its place on its own stack at rbp: the type (-0x730), the field's index (-0x728), whether the type is an
// array (-0x718), the state (-0x710) and the copy (-0x708). A field is 40 bytes from +0x20 of its type; where its count lies is at
// +0x1C for one of the two layouts and at +0x20 for the other. `room`: the list's type, `at`: the state's layout.
static void copied_count(u64* r, u64 room, int at) {
    u64 top = r[11] + 0x38 * (s64)(*(s32*)(r[11] - 0x738) - 1);
    u64 field = *(u64*)(top - 0x730) + 0x20 + (*(u8*)(top - 0x718) ? 0 : 40 * *(u64*)(top - 0x728));
    if (!room || *(u8*)(field + 0x18) != 1) return;  // without a count
    s64 most = *(s32*)(room + 0x18) > 0 ? *(s32*)(room + 0x18) : *(s64*)room;
    s32* n = (s32*)(*(u64*)(top - 0x710) + (s64)*(s32*)(field + at));
    if (*n <= most) return;
    *n = 0;
    *(s32*)(*(u64*)(top - 0x708) + (s64)*(s32*)(field + (0x3C - at))) = 0;
    count(13);
}
static void on_copy_r9_1c(u64* r, float* x) { (void)x; copied_count(r, r[7], 0x1C); }
static void on_copy_rdi_1c(u64* r, float* x) { (void)x; copied_count(r, r[9], 0x1C); }
static void on_copy_r8_1c(u64* r, float* x) { (void)x; copied_count(r, r[8], 0x1C); }
static void on_copy_r9_20(u64* r, float* x) { (void)x; copied_count(r, r[7], 0x20); }
static void on_copy_r10_20(u64* r, float* x) { (void)x; copied_count(r, r[6], 0x20); }
static void on_copy_r8_20(u64* r, float* x) { (void)x; copied_count(r, r[8], 0x20); }
static int copied_counts(void) {  // all sites or none; each walk has one for a field and one for an array's element
    static const struct { u32 site; u8 n, code[11]; void (*on)(u64*, float*); } s[] = {
        // movsxd rax,[type+index*8+0x3C or 0x40]; movsxd <count>,[state+rax]   or   mov rax,[rbp-...]; the same
        {0x1022430, 5, {0x4A, 0x63, 0x44, 0xD3, 0x3C, 0x49, 0x63, 0x0C, 0x06}, on_copy_r9_1c},
        {0x1022590, 7, {0x48, 0x63, 0x4F, 0x18, 0x48, 0x85, 0xC9, 0x41, 0x0F, 0x9F, 0xC0}, on_copy_rdi_1c},  // the room's own read
        {0x10229C2, 5, {0x49, 0x63, 0x44, 0xC2, 0x40, 0x49, 0x63, 0x04, 0x03}, on_copy_r9_20},
        {0x1022C0A, 7, {0x48, 0x8B, 0x85, 0x80, 0xF8, 0xFF, 0xFF, 0x49, 0x63, 0x04, 0x03}, on_copy_r10_20},
        {0x1024E53, 5, {0x4B, 0x63, 0x44, 0xD0, 0x3C, 0x49, 0x63, 0x04, 0x07}, on_copy_r9_1c},
        {0x1024C9C, 7, {0x48, 0x8B, 0x85, 0x68, 0xF8, 0xFF, 0xFF, 0x48, 0x63, 0x04, 0x03}, on_copy_r8_1c},
        {0x1026473, 5, {0x4B, 0x63, 0x44, 0xD0, 0x40, 0x49, 0x63, 0x04, 0x07}, on_copy_r9_20},
        {0x10262BC, 7, {0x48, 0x8B, 0x85, 0x68, 0xF8, 0xFF, 0xFF, 0x48, 0x63, 0x04, 0x03}, on_copy_r8_20},
    };
    for (int i = 0; i < 8; i++)
        if (memcmp((void*)(u64)(D1_EBOOT + s[i].site), s[i].code, s[i].n + 4u)) return 0;
    for (int i = 0; i < 8; i++)
        if (!d1_detour(s[i].site, s[i].code, s[i].n, s[i].on)) return 0;
    return 1;
}

// The stack walk guard: a link read that faulted reads two zero words, and the capture's own end test stops it.
static int g_walk;
static const u64 g_end_of_chain[2];
int d1_guard_fault(u64 rip, u64* rax) {
    if (!g_walk || rip < D1_EBOOT + 0x5D2EF || rip >= D1_EBOOT + 0x6494E || !d1_is_link_read((const u8*)rip)) return 0;
    *rax = (u64)g_end_of_chain;
    count(8);
    return 1;
}

// the render guards: the fork's sites and byte checks; returns the bits for the log line
static int render_guards(void) {
    int ok = 0;
    {   // stale node: both sites or neither
        static const u8 a[5] = {0x8A, 0x48, 0x28, 0x31, 0xDB}, an[8] = {0x80, 0xF9, 0x01, 0xBF, 0x00, 0x00, 0x00, 0x00};
        static const u8 b[5] = {0x41, 0x80, 0x7F, 0x28, 0x01}, bn[8] = {0x75, 0x08, 0x49, 0x0F, 0xBE, 0x5F, 0x20, 0x4C};
        if (!memcmp((void*)(D1_EBOOT + 0x935322), a, 5) && !memcmp((void*)(D1_EBOOT + 0x935327), an, 8) &&
            !memcmp((void*)(D1_EBOOT + 0x935341), b, 5) && !memcmp((void*)(D1_EBOOT + 0x935346), bn, 8) &&
            d1_detour(0x935322, a, 5, on_probe_shape) && d1_detour(0x935341, b, 5, on_stale_node))
            ok |= 1;
    }
    {   // handle unhook
        static const u8 span[5] = {0x46, 0x8B, 0x5C, 0xD0, 0x14}, next[6] = {0x44, 0x89, 0xD8, 0xC1, 0xE8, 0x07};
        if (!memcmp((void*)(D1_EBOOT + 0x7D6AAB), next, 6) && d1_detour(0x7D6AA6, span, 5, on_unhook)) ok |= 2;
    }
    {   // slice mask
        static const u8 span[5] = {0x48, 0x23, 0x7C, 0x06, 0x08};
        static const u8 next[16] = {0x48, 0x01, 0xC6, 0x48, 0x29, 0xFE, 0x48, 0x8B, 0x44, 0x31, 0x04, 0x48, 0x8B, 0x54, 0x31, 0x0C};
        static const u8 skip[4] = {0x31, 0xC0, 0x31, 0xD2};  // xor eax,eax; xor edx,edx
        if (!memcmp((void*)(D1_EBOOT + 0x3458D8), next, 16) &&
            d1_pointer_guard(0x3458D3, span, 5, D1_GUARD_RSI, NULL, 0, span, 5, 0x3458D8, skip, 4, 0x3458E8, &g_counts[7]))
            ok |= 4;
    }
    {   // stack walk: the capture's known fault site says the code is there
        static const u8 code[4] = {0x48, 0x8B, 0x40, 0x08};
        if (!memcmp((void*)(D1_EBOOT + 0x5D3C0), code, 4)) { g_walk = 1; ok |= 8; }
    }
    return ok;
}

// Null pointers in the entity records' passes (bit 1) and the physics pair lists (bit 2)
static int null_guards(void) {
    static const struct { u32 site, skip, reg; u8 n, code[9], before[5], next[5]; } s[] = {
        // mov dl,[r8+0x44]; and eax,0x3fff   after test byte [r8+0x42],0x10; je
        {0xB5900E, 0xB5902A, D1_GUARD_RSI, 9, {0x41, 0x8A, 0x50, 0x44, 0x25, 0xFF, 0x3F, 0, 0}, {0x40, 0x42, 0x10, 0x74, 0x1C}, {0x48, 0x8D, 0x04, 0x40, 0x88}},
        // or byte [r9+0x50],0x20   after test r8b,4; je
        {0xB58D43, 0xB58D5F, D1_GUARD_R9, 5, {0x41, 0x80, 0x49, 0x50, 0x20}, {0xF6, 0xC0, 0x04, 0x74, 0x05}, {0x66, 0x8B, 0x4E, 0x02, 0x66}},
        // mov cx,[rsi+2]; cmp [r9+2],cx
        {0xB58D48, 0xB58D5F, D1_GUARD_R9, 9, {0x66, 0x8B, 0x4E, 0x02, 0x66, 0x41, 0x39, 0x49, 0x02}, {0}, {0x74, 0x05, 0x66, 0x41, 0x89}},
        // movsx esi,byte [r14]; mov rdi,[rbx+0x10]   after test byte [r14+0x42],2; je
        {0xB593D6, 0xB594C8, D1_GUARD_R13, 8, {0x41, 0x0F, 0xBE, 0x36, 0x48, 0x8B, 0x7B, 0x10}, {0x84, 0xF2, 0, 0, 0}, {0xE8, 0x0D, 0x98, 0x05, 0}},
        // remove pairs: movsx rcx,byte [rcx+4]   after mov rcx,[rbx]; mov rax,[rbx+8]
        {0xFF87B7, 0xFF87D5, D1_GUARD_RAX, 5, {0x48, 0x0F, 0xBE, 0x49, 0x04}, {0x0B, 0x48, 0x8B, 0x43, 0x08}, {0x48, 0xC1, 0xE1, 0x06, 0x4C}},
        // add pairs: movsx rsi,byte [rcx+5]   after the same loads
        {0xFF8740, 0xFF8759, D1_GUARD_RAX, 5, {0x48, 0x0F, 0xBE, 0x71, 0x05}, {0x0B, 0x48, 0x8B, 0x43, 0x08}, {0x48, 0x01, 0xCE, 0x48, 0x0F}},
    };
    // where the skips land
    static const u8 ret = 0xC3, leave[4] = {0x49, 0x8B, 0x04, 0x24};                // mov rax,[r12] (the canary check)
    static const u8 removed[7] = {0x48, 0x83, 0xC3, 0x10, 0x41, 0xFF, 0xCE};        // add rbx,16; dec r14d
    static const u8 added[7] = {0x41, 0xFF, 0xCF, 0x84, 0xC0, 0x74, 0xD0};          // dec r15d; test al,al; je next
    static const u8 filtered[2] = {0x31, 0xC0};                                     // xor eax,eax: "the filter said no"
    const u8* base = (u8*)D1_EBOOT;
    int good[2] = {base[0xB5902A] == ret && base[0xB58D5F] == ret && !memcmp(base + 0xB594C8, leave, sizeof leave),
                   !memcmp(base + 0xFF87D5, removed, sizeof removed) && !memcmp(base + 0xFF8759, added, sizeof added)};
    for (int i = 0; i < 6; i++) {  // a group's sites all match or none is touched
        const u8* site = base + s[i].site;
        if (memcmp(site, s[i].code, s[i].n) || memcmp(site + s[i].n, s[i].next, 5) || (i != 2 && memcmp(site - 5, s[i].before, 5))) good[i > 3] = 0;
    }
    for (int i = 0; i < 6; i++)
        if (good[i > 3] && !d1_pointer_guard(s[i].site, s[i].code, s[i].n, s[i].reg, NULL, 0, s[i].code, s[i].n, s[i].site + s[i].n,
                                            filtered, i == 5 ? sizeof filtered : 0, s[i].skip, &g_counts[i > 3 ? 10 : 9])) good[i > 3] = 0;
    return good[0] | good[1] << 1;
}

static int no_definition(u64* count) {
    static const u8 span[5] = {0x48, 0x83, 0x78, 0x18, 0x00}, next[6] = {0x0F, 0x8E, 0xFC, 0, 0, 0}, end[6] = {0x89, 0xC8, 0x48, 0x83, 0xC4, 0x38};
    return !memcmp((void*)(D1_EBOOT + 0x274C4F), next, sizeof next) && !memcmp((void*)(D1_EBOOT + 0x274D51), end, sizeof end) &&
           d1_pointer_guard(0x274C4A, span, sizeof span, D1_GUARD_RAX, NULL, 0, span, sizeof span, 0x274C4F, NULL, 0, 0x274D51, count);
}

static int stale_map(u64* count) {
    static const u8 span[7] = {0x44, 0x8B, 0x47, 0x08, 0x41, 0xFF, 0xC8}, before[4] = {0x4C, 0x8B, 0x4F, 0x10};
    static const u8 next[8] = {0x44, 0x21, 0xC0, 0x49, 0x8D, 0x4C, 0x39, 0x20};                 // and eax,r8d; lea rcx,[r9+rdi+0x20]: both free before
    static const u8 none[9] = {0x31, 0xC0, 0x66, 0xBE, 0xFF, 0xFF, 0xEB, 0x0F, 0x0F};           // xor eax,eax; mov si,-1; jmp to the end
    static const u8 size[] = {
        0x8B, 0x4F, 0x08, 0xFF, 0xC9,                // mov ecx,[rdi+8]; dec ecx
        0x44, 0x8D, 0x41, 0x01, 0x41, 0x21, 0xC8,    // lea r8d,[rcx+1]; and r8d,ecx (0 for a power of two)
        0x81, 0xE1, 0, 0, 0xFE, 0xFF,                // and ecx,0xFFFE0000 (0 up to 0x20000, not for a size of 0)
        0x41, 0x09, 0xC8                             // or r8d,ecx
    };
    const u8* f = (u8*)(D1_EBOOT + 0x324893);
    return !memcmp(f - sizeof before, before, sizeof before) && !memcmp(f + sizeof span, next, sizeof next) &&
           !memcmp((void*)(D1_EBOOT + 0x3248C6), none, sizeof none) &&
           d1_pointer_guard(0x324893, span, sizeof span, D1_GUARD_RDI, size, sizeof size, span, sizeof span, 0x32489A, NULL, 0, 0x3248C6, count);
}

static int missing_callback(u64* count) {  // both sites or neither
    static const u8 zero[8] = {0x48, 0xC7, 0x43, 0x08, 0, 0, 0, 0}, test[4] = {0x85, 0xFF, 0x74, 0x25};  // mov qword [rbx+8],0; test edi,edi; je
    static const u8 span[8] = {0x48, 0x8B, 0x40, 0x08, 0x48, 0x89, 0x43, 0x10};                          // mov rax,[rax+8]; mov [rbx+0x10],rax
    static const u8 next[9] = {0x48, 0x89, 0x4B, 0x08, 0x48, 0x83, 0xC4, 0x08, 0x5B};                    // mov [rbx+8],rcx; add rsp,8; pop rbx
    u8 nothing[] = {0xF0, 0x48, 0xFF, 0x05, 0, 0, 0, 0, 0x31, 0xC0, 0xC5, 0xF8, 0x57, 0xC0, 0xC3};       // count; xor eax,eax; vxorps xmm0,xmm0,xmm0; ret
    u8* site = (u8*)(D1_EBOOT + 0x1CFCBB);
    if (memcmp(site, zero, sizeof zero) || memcmp(site + 8, test, sizeof test) || memcmp(site + 0x2D, next, sizeof next)) return 0;
    u8* t = d1_near_alloc((u64)site, sizeof nothing + 15);
    if (!t) return 0;
    t = (u8*)(((u64)t + 15) & ~15ull);  // the callers take an odd address for a virtual function's
    if ((u64)t > 0x7FFFFFFF) return 0;  // what the store can hold
    s32 d = (s32)((s64)(u64)count - (s64)(u64)(t + 8)), to = (s32)(u64)t;
    memcpy(nothing + 4, &d, 4);
    memcpy(t, nothing, sizeof nothing);
    if (!d1_pointer_guard(0x1CFCE0, span, sizeof span, D1_GUARD_RCX, NULL, 0, span, sizeof span, 0x1CFCE8, NULL, 0, 0x1CFCEC, count)) return 0;
    memcpy(site + 4, &to, 4);
    d1_detour_track_code((u64)site, sizeof zero);
    return 1;
}

// r12: the object's place in the table, in bytes. Its marked fields lie in one word, or in a list whose size is in the next one.
static void on_update(u64* r, float* x) {
    (void)x;
    u8* e = (u8*)(D1_EBOOT + 0x28832D8 + r[4]);
    if (!(e[0x78] & 2)) return;
    u32 size = *(u32*)(e + 0x20);
    const u32* marked = (u32*)(e + 0x18);
    s32 n = 1;
    if (((s32)(size << 18) >> 18 & ~1) == -2) {  // as 0xBAAE22 and 0x2C7650 read it
        marked = *(u32**)marked;
        n = (((s32)(size << 4) >> 18) + 31) >> 5;
    }
    for (s32 i = 0; i < n; i++)
        if (marked[i]) return;
    e[0x78] &= (u8)~2;
    count(17);
}
static int blank_update(void) {
    static const u8 span[5] = {0x48, 0x8B, 0x44, 0x24, 0x70}, next[5] = {0xF6, 0x00, 0x02, 0x74, 0x57};
    return !memcmp((void*)(D1_EBOOT + 0xB54D44), next, sizeof next) && d1_detour(0xB54D3F, span, sizeof span, on_update);
}

static int session_result(u64* count) {
    static const u8 ask[] = {0x48, 0x8B, 0x07, 0x48, 0x8D, 0xB5, 0x70, 0xFE, 0xFF, 0xFF, 0xFF, 0x50, 0x28};  // the call for the error
    static const u8 span[] = {0xBF, 0x13, 0, 0, 0, 0xBE, 4, 0, 0, 0}, end[] = {0x48, 0x8B, 0x05, 0x01, 0x88, 0x3B, 0x02, 0x48, 0x85, 0xC0};
    const u64 site = 0x2B6294;
    return !memcmp((void*)(D1_EBOOT + site - sizeof ask), ask, sizeof ask) && !memcmp((void*)(D1_EBOOT + 0x2B6430), end, sizeof end) &&
           d1_pointer_guard(site, span, sizeof span, D1_GUARD_RAX, NULL, 0, span, sizeof span, site + sizeof span, NULL, 0, 0x2B6430, count);
}

// -1: other bytes there, 1: kept, 0: left out
static int hitch_halt(void) {
    static const u8 test[12] = {0x48, 0x8B, 0x84, 0x24, 0xF0, 0, 0, 0, 0xF6, 0x40, 0x01, 0x01};  // mov rax,[rsp+0xF0]; test byte [rax+1],1
    static const u8 je[6] = {0x0F, 0x84, 0xA0, 0x03, 0, 0}, jmp[6] = {0x90, 0xE9, 0xA0, 0x03, 0, 0};
    u8* site = (u8*)(D1_EBOOT + 0x92A875);
    if (memcmp(site - sizeof test, test, sizeof test) || memcmp(site, je, sizeof je)) return -1;
    const char* e = getenv("D1_HITCH_HALT");
    if (e && *e == '1') return 1;
    memcpy(site, jmp, sizeof jmp);
    d1_detour_track_code((u64)site, sizeof jmp);
    return 0;
}

// -1: other bytes there, 1: kept, 0: left out
static int device_skip(void) {
    static const u8 test[3] = {0x0F, 0xA3, 0xC1};  // bt ecx,eax
    static const struct { u32 site; u8 n, jae[6]; } s[] = {
        {0x5D18C4, 2, {0x73, 0x26}}, {0x5D1924, 2, {0x73, 0x26}}, {0x5D1984, 2, {0x73, 0x26}},  // device groups: position, power, lock
        {0x5D2CA6, 6, {0x0F, 0x83, 0x0C, 1, 0, 0}}, {0x5D2E48, 2, {0x73, 0x4B}}, {0x5D2F4B, 6, {0x0F, 0x83, 0x21, 1, 0, 0}},  // doors that open for who comes near
        {0x5D3DBA, 2, {0x73, 0x39}}, {0x5D3E4A, 2, {0x73, 0x39}}, {0x5D3EDA, 2, {0x73, 0x39}},  // one device: position, power, lock
        {0x404178, 6, {0x0F, 0x83, 0x8B, 0, 0, 0}},  // an object's own order
        {0x5D33CE, 6, {0x0F, 0x83, 0x6C, 1, 0, 0}},  // a device's whole state
    };
    enum { N = sizeof s / sizeof *s };
    const char* e = getenv("D1_DEVICE_ORDERS_ALL");
    if (e && *e == '0') return 1;
    for (int i = 0; i < N; i++) {
        const u8* code = (u8*)(u64)(D1_EBOOT + s[i].site);
        if (memcmp(code - 3, test, 3) || memcmp(code, s[i].jae, s[i].n)) return -1;
    }
    for (int i = 0; i < N; i++) {
        memset((u8*)(u64)(D1_EBOOT + s[i].site), 0x90, s[i].n);
        d1_detour_track_code(D1_EBOOT + s[i].site, s[i].n);
    }
    return 0;
}

void d1_guards_install(void) {
    const char* e = getenv("D1_CRASH_GUARDS");
    if (e && *e == '0') { d1_log("[guard] D1_CRASH_GUARDS=0: the crash guards are left out"); return; }
    g_counts = (u64*)d1_near_rw_alloc(D1_EBOOT + 0x4CD7EA, sizeof g_seen);
    if (!g_counts) return;
    memset(g_counts, 0, sizeof g_seen);
    int ok = 0;
    {   // entity bucket
        static const u8 span[5] = {0x48, 0x23, 0x5C, 0x07, 0x08};
        static const u8 next[15] = {0x48, 0x01, 0xC7, 0x48, 0x29, 0xDF, 0xE8, 0x66, 0x00, 0x00, 0x00, 0x49, 0x83, 0xC5, 0x04};
        if (!memcmp((void*)(D1_EBOOT + 0x4CD7EA + 5), next, sizeof next) &&
            d1_pointer_guard(0x4CD7EA, span, 5, D1_GUARD_RDI, NULL, 0, span, 5, 0x4CD7EF, NULL, 0, 0x4CD7FA, &g_counts[0]))
            ok |= 1;
    }
    {   // handle slot loop
        static const u8 span[5] = {0x48, 0x23, 0x4C, 0x17, 0x08};
        static const u8 next[14] = {0x48, 0x01, 0xD7, 0x48, 0x29, 0xCF, 0x48, 0x89, 0xFE, 0xE8, 0x26, 0xA6, 0xE9, 0xFF};
        static const u8 skip[4] = {0x48, 0x8B, 0x5D, 0xB0};  // mov rbx, [rbp-0x50]
        static const u8 inc[4] = {0x49, 0x83, 0xC6, 0x0C};   // at 0x336C60: add r14, 12
        if (!memcmp((void*)(D1_EBOOT + 0x336B67 + 5), next, sizeof next) && !memcmp((void*)(D1_EBOOT + 0x336C60), inc, 4) &&
            d1_pointer_guard(0x336B67, span, 5, D1_GUARD_RDI, NULL, 0, span, 5, 0x336B6C, skip, 4, 0x336C60, &g_counts[1]))
            ok |= 2;
    }
    {   // handle slot object
        static const u8 span[5] = {0x8B, 0x51, 0x0C, 0xEB, 0x0C};
        static const u8 next[15] = {0xBA, 0x00, 0x00, 0x00, 0xC0, 0x0B, 0x55, 0xB0, 0x4C, 0x8B, 0x7D, 0xA8, 0x8B, 0x5D, 0xA4};
        static const u8 load[3] = {0x8B, 0x51, 0x0C};  // mov edx, [rcx+12]
        if (!memcmp((void*)(D1_EBOOT + 0xD2348 + 5), next, sizeof next) &&
            d1_pointer_guard(0xD2348, span, 5, D1_GUARD_RCX, NULL, 0, load, 3, 0xD2359, NULL, 0, 0xD234D, &g_counts[2]))
            ok |= 4;
    }
    {   // ground probes cast at once
        static const u8 cmp[7] = {0x80, 0xBD, 0x87, 0xF9, 0xFF, 0xFF, 0x00};
        static const u8 je[2] = {0x74, 0x17}, nops[2] = {0x90, 0x90};
        const char* gi = getenv("D1_GROUND_CAST_INLINE");
        if (gi && *gi == '0') ok |= 16;
        else if (!memcmp((void*)(D1_EBOOT + 0x4D14FD), cmp, 7) && !memcmp((void*)(D1_EBOOT + 0x4D1504), je, 2)) {
            memcpy((void*)(D1_EBOOT + 0x4D1504), nops, 2);
            d1_detour_track_code(D1_EBOOT + 0x4D1504, 2);
            ok |= 8;
        }
    }
    {   // a late probe job's store
        static const u8 span[7] = {0x48, 0x8B, 0x43, 0x08, 0x48, 0x85, 0xC0};  // mov rax,[rbx+8]; test rax,rax
        static const u8 next[6] = {0x74, 0x05, 0x8B, 0x4D, 0xDC, 0x89};        // je +5; mov ecx,[rbp-0x24]; mov [rax],ecx
        u64 site = D1_EBOOT + 0x20F34F;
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
    int dv = device_skip();
    d1_log("[guard] device orders: %s", dv < 0 ? "NOT FOUND" : dv ? "doors that are not active are skipped (D1_DEVICE_ORDERS_ALL=0)" : "reach every door");
    int h = hitch_halt();
    d1_log("[guard] the game's halt on a long pause: %s", h < 0 ? "NOT FOUND" : h ? "kept (D1_HITCH_HALT=1)" : "left out");
    d1_log("[guard] crash guards: entity bucket %s, handle slot loop %s, handle slot object %s, ground probes %s, probe result store %s, render object lookup %s (D1_CRASH_GUARDS=0 to leave them out)",
           ok & 1 ? "on" : "NOT FOUND", ok & 2 ? "on" : "NOT FOUND", ok & 4 ? "on" : "NOT FOUND",
           ok & 8 ? "cast at once" : ok & 16 ? "background jobs (D1_GROUND_CAST_INLINE=0)" : "NOT FOUND", ok & 32 ? "on" : "NOT FOUND",
           ok & 64 ? "on" : "NOT FOUND");
    d1_log("[guard] session result: %s", session_result(&g_counts[11]) ? "on" : "NOT FOUND");
    d1_log("[guard] no definition: %s", no_definition(&g_counts[14]) ? "on" : "NOT FOUND");
    d1_log("[guard] stale map: %s", stale_map(&g_counts[15]) ? "on" : "NOT FOUND");
    d1_log("[guard] missing callback: %s", missing_callback(&g_counts[16]) ? "on" : "NOT FOUND");
    d1_log("[guard] blank update: %s", blank_update() ? "on" : "NOT FOUND");
    d1_log("[guard] handle's owner: %s", handle_owner() ? "on" : "NOT FOUND");
    d1_log("[guard] left view: %s", view_leaves() ? "on" : "NOT FOUND");
    d1_log("[guard] no own player: %s", label() ? "on" : "NOT FOUND");
    d1_log("[guard] unknown type: %s", value_types() ? "on" : "NOT FOUND");
    d1_log("[guard] unset parent: %s", unset_parent(&g_counts[22]) ? "on" : "NOT FOUND");
    d1_log("[guard] list count: %s", list_count() ? "on" : "NOT FOUND");
    d1_log("[guard] copied list count: %s", copied_counts() ? "on" : "NOT FOUND");
    int r = render_guards();
    d1_log("[guard] render guards: stale node %s, handle unhook %s, slice mask %s, stack walk %s",
           r & 1 ? "on" : "NOT FOUND", r & 2 ? "on" : "NOT FOUND", r & 4 ? "on" : "NOT FOUND", r & 8 ? "on" : "NOT FOUND");
    int n = null_guards();
    d1_log("[guard] null guards: absent entity %s, physics pair %s", n & 1 ? "on" : "NOT FOUND", n & 2 ? "on" : "NOT FOUND");
}

void d1_guards_poll(void) {
    if (!g_counts) return;
    for (int i = 0; i < NGUARDS; i++) {
        u64 n = __atomic_load_n(&g_counts[i], __ATOMIC_RELAXED);
        if (!n || (g_seen[i] && n / 10 < g_seen[i])) continue;
        g_seen[i] = n;
        if (i == 4)
            d1_log("[guard] %s: skipped %llu stale handles so far", k_names[i], (unsigned long long)n);
        else if (i == 11)
            d1_log("[guard] %s: a request ended while the game asked about it (%llu so far); it asks again next tick", k_names[i], (unsigned long long)n);
        else
            d1_log("[guard] %s: caught a bad pointer (%llu so far); the game skipped that step instead of crashing", k_names[i],
                   (unsigned long long)n);
    }
}
