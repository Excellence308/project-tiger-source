// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// D1 (CUSA00219, executable 56578): the crash guards the native client found after
// d1_stability.cpp's, at the same places and with the same outcome. native/src/d1guard.c says at
// length what the game does at each.
//
//   render object  0x833411: a queued handle whose object is gone or is another one by now. Skipped
//                  at the loop's reload, 0x833453.
//   absent entity  0xB5900E, 0xB58D43, 0xB58D48, 0xB593D6: a record for an entity that is not here
//                  takes the pass's own "flag not set" exit.
//   physics pair   0xFF87B7, 0xFF8740: a pair whose second half has no object: the next pair.
//   session result 0x2B6294: a request that ended between two questions about it is not a failure:
//                  the next tick finds it done.
//   list count     0x10231AA, 0x1023332: a count past the list's room becomes 0.
//   copied count   the four walks that copy a state field by field: the same.
//   no definition  0x274C4A: number 0xFFFF has no definition: an empty list.
//   stale map      0x324893: a map that is gone: the function's own "not found".
//   missing callback 0x1CFCA0: a callback that isn't there: a function that returns 0.
//   blank update   0xB54D3F: an update with no field marked is called off, or the game halts.
//   left view      0xB621B0: a view leaves a peer's list by the number it joined with, or the list
//                  (room for three, never checked) fills up with views that are gone.
//   no own player  0x65FD84: a label over a player while there is no own player to compare with:
//                  the player is compared with itself.
//   unknown type   0x102C243 and five more: a value in another console's update whose type (six
//                  bits) is past the table of 42 readers is read as type 0, nothing.
//   unset parent   0x32F5C0: an object attached by a reference that was never set stays where it is.
//   physics memory 0x2114A0, 0x2114BD: 8 MB, not 3, or the game halts when an area is built again.
// D1_CRASH_GUARDS=0 leaves them all out.

#include <array>
#include <atomic>
#include <bit>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <span>

#include "common/logging/log.h"
#include "common/memory_patcher.h"
#include "core/cpu_patches.h"
#include "core/d1_stability.h"

namespace Core::D1Stability {

namespace {

using Regs = D1DetourRegisters;

template <typename T>
T& At(u64 address) {
    return *reinterpret_cast<T*>(address);
}

u8* Code(u64 vaddr) {
    return reinterpret_cast<u8*>(MemoryPatcher::g_eboot_address + vaddr);
}

enum Guard {
    RenderObject,
    AbsentEntity,
    PhysicsPair,
    SessionResult,
    ListCount,
    CopiedCount,
    NoDefinition,
    StaleMap,
    BlankUpdate,
    LeftView,
    NoOwnPlayer,
    UnknownType,
    UnsetParent,
    GuardCount,
};
constexpr std::array<const char*, GuardCount> Names = {
    "render object", "absent entity", "physics pair", "session result", "list count",
    "copied count",  "no definition", "stale map",    "blank update",   "left view",
    "no own player", "unknown type",   "unset parent"};
std::array<std::atomic<u64>, GuardCount> g_caught{};

/// Counts a catch and logs the first and every 100th. Returns true, for the skips.
bool Caught(Guard guard) {
    const u64 n = g_caught[guard].fetch_add(1, std::memory_order_relaxed) + 1;
    if (n == 1 || n % 100 == 0) {
        LOG_WARNING(Core, "D1 crash guard: {}: {} caught so far", Names[guard], n);
    }
    return true;
}

template <u64 Regs::* Reg, Guard Which>
bool PS4_SYSV_ABI SkipNull(Regs* r) {
    return r->*Reg == 0 && Caught(Which);
}

bool PS4_SYSV_ABI SkipPairAdd(Regs* r) {
    if (r->rax != 0) {
        return false;
    }
    return Caught(PhysicsPair); // rax stays 0: "the filter said no"
}

bool PS4_SYSV_ABI SkipRenderObject(Regs* r) {
    const u32 handle = At<u32>(r->rbx + r->r14 * 4 + 0x18C);
    return (r->rax == 0 || At<u32>(r->rax + 0x24) != handle) && Caught(RenderObject);
}

/// A map's size is a power of two, and its 16-bit answers can name 0x20000 at most.
bool PS4_SYSV_ABI SkipStaleMap(Regs* r) {
    if (r->rdi != 0) {
        const u32 size = At<u32>(r->rdi + 8);
        if (std::has_single_bit(size) && size <= 0x20000) {
            return false;
        }
    }
    return Caught(StaleMap);
}

// [rbp-0x658] holds the list's room, rax the count the game has just read from the state (r11).
void CheckListCount(Regs* r, s64 offset) {
    if (static_cast<s64>(r->rax) <= At<s64>(r->rbp - 0x658)) {
        return;
    }
    r->rax = 0;
    At<s32>(r->r11 + offset) = 0;
    Caught(ListCount);
}
void PS4_SYSV_ABI OnListCount(Regs* r, u64) {
    CheckListCount(r, At<s32>(r->r12 + r->r9 * 8 + 0x40));
}
void PS4_SYSV_ABI OnNestedListCount(Regs* r, u64) {
    CheckListCount(r, At<s64>(r->rbp - 0x688));
}

// The walk has just put its place on its own stack at rbp: the type (-0x730), the field's index
// (-0x728), whether the type is an array (-0x718), the state (-0x710) and the copy (-0x708). A
// field is 40 bytes from +0x20 of its type; where its count lies is at +0x1C for one of the two
// layouts and at +0x20 for the other. Room: the register with the list's type.
template <u64 Regs::* Room, int Layout>
void PS4_SYSV_ABI OnCopiedCount(Regs* r, u64) {
    const u64 room = r->*Room;
    const u64 top = r->rbp + 0x38 * static_cast<s64>(At<s32>(r->rbp - 0x738) - 1);
    const u64 field =
        At<u64>(top - 0x730) + 0x20 + (At<u8>(top - 0x718) ? 0 : 40 * At<u64>(top - 0x728));
    if (room == 0 || At<u8>(field + 0x18) != 1) {
        return; // without a count
    }
    const s64 most = At<s32>(room + 0x18) > 0 ? At<s32>(room + 0x18) : At<s64>(room);
    s32& count = At<s32>(At<u64>(top - 0x710) + static_cast<s64>(At<s32>(field + Layout)));
    if (count <= most) {
        return;
    }
    count = 0;
    At<s32>(At<u64>(top - 0x708) + static_cast<s64>(At<s32>(field + 0x3C - Layout))) = 0;
    Caught(CopiedCount);
}

// The function that stands in for a callback that isn't there is the game's own `xor eax,eax; ret`.
constexpr u64 ReturnsZero = 0x1DF0;
void PS4_SYSV_ABI OnCallbackCleared(Regs* r, u64) {
    At<u64>(r->rbx + 8) = MemoryPatcher::g_eboot_address + ReturnsZero;
}
bool PS4_SYSV_ABI SkipMissingCallback(Regs* r) {
    return r->rcx == 0; // [rbx+8] keeps the one from above
}

// r12: the object's place in the table, in bytes. Its marked fields lie in one word, or in a list
// whose size is in the next one (read as 0xBAAE22 and 0x2C7650 do).
void PS4_SYSV_ABI OnUpdate(Regs* r, u64) {
    const u64 entry = MemoryPatcher::g_eboot_address + 0x28832D8 + r->r12;
    u8& waits = At<u8>(entry + 0x78);
    if ((waits & 2) == 0) {
        return;
    }
    const u32 size = At<u32>(entry + 0x20);
    const u32* marked = &At<u32>(entry + 0x18);
    s32 words = 1;
    if (((static_cast<s32>(size << 18) >> 18) & ~1) == -2) {
        marked = At<u32*>(entry + 0x18);
        words = ((static_cast<s32>(size << 4) >> 18) + 31) >> 5;
    }
    for (s32 i = 0; i < words; ++i) {
        if (marked[i] != 0) {
            return;
        }
    }
    waits &= static_cast<u8>(~2);
    Caught(BlankUpdate);
}

// rdi: the list, how many at +0xA0, 0x58 bytes each from +0xA8: the number, then the address of
// +0x100 in the view. rsi: the number of the one to remove. rbx: its view, in both callers.
void PS4_SYSV_ABI OnViewLeaves(Regs* r, u64) {
    for (s32 i = 0; i < At<s32>(r->rdi + 0xA0) && i < 3; ++i) {
        const u64 entry = r->rdi + 0xA8 + 0x58 * static_cast<u64>(i);
        if (At<u64>(entry + 8) == r->rbx + 0x100 && At<u64>(entry) != r->rsi) {
            r->rsi = At<u64>(entry);
            Caught(LeftView);
            return;
        }
    }
}

// ax: the own player's number; [rbp-0x11C]: that of the player the label is for.
void PS4_SYSV_ABI OnLabel(Regs* r, u64) {
    if (static_cast<u16>(r->rax) == 0xFFFF) {
        const u16 other = At<u16>(r->rbp - 0x11C);
        r->rax = other == 0xFFFF ? 0 : other;
        Caught(NoOwnPlayer);
    }
}

// rax: the type just read.
void PS4_SYSV_ABI OnValueType(Regs* r, u64) {
    if (static_cast<u32>(r->rax) >= 42) {
        r->rax = 0;
        Caught(UnknownType);
    }
}

// rsi: the attachment, its reference at +0x18: a handle and, at +0x20, the place in that object.
bool PS4_SYSV_ABI SkipUnsetParent(Regs* r) {
    return At<u32>(r->rsi + 0x18) == 0 && At<u64>(r->rsi + 0x20) == 0 && Caught(UnsetParent);
}

/// Bytes that must be at a place, so a site is only touched in the code it was found in.
struct Bytes {
    u64 vaddr;
    std::array<u8, 16> code;
    u8 size;

    std::span<const u8> Span() const {
        return {code.data(), size};
    }
    bool Found() const {
        return std::memcmp(Code(vaddr), code.data(), size) == 0;
    }
};
struct Skip {
    Bytes site;
    u64 to;
    D1SkipCallback when;
};
struct Hook {
    Bytes site;
    D1DetourCallback run;
    bool after = false;
};

/// All of a guard's sites or none.
void InstallGuard(const char* name, std::initializer_list<Bytes> around,
                  std::initializer_list<Skip> skips, std::initializer_list<Hook> hooks) {
    bool ok = true;
    for (const auto& b : around) {
        ok = ok && b.Found();
    }
    for (const auto& s : skips) {
        ok = ok && s.site.Found();
    }
    for (const auto& h : hooks) {
        ok = ok && h.site.Found();
    }
    for (const auto& s : skips) {
        ok = ok && InstallD1Skip(s.site.vaddr, s.site.Span(), s.to, s.when);
    }
    for (const auto& h : hooks) {
        ok = ok && InstallD1Detour(h.site.vaddr, h.site.Span(), h.run, h.after);
    }
    if (ok) {
        LOG_INFO(Core, "D1 crash guard: {}: on", name);
    } else {
        LOG_ERROR(Core, "D1 crash guard: {}: the 56578 code was not found; left alone", name);
    }
}

} // namespace

void InstallCrashGuards() {
    if (const char* v = std::getenv("D1_CRASH_GUARDS"); v != nullptr && std::strcmp(v, "0") == 0) {
        LOG_INFO(Core, "D1 crash guards: left out (D1_CRASH_GUARDS=0)");
        return;
    }
    InstallGuard(Names[RenderObject],
                 {{0x8333E0, {0x42, 0x8B, 0x8C, 0xB3, 0x8C, 0x01, 0x00, 0x00}, 8},
                  {0x83340B, {0x48, 0x01, 0xC8, 0x48, 0x29, 0xD0}, 6},
                  {0x833419, {0x48, 0x8D, 0x0D}, 3},
                  {0x833453, {0x8B, 0x83, 0x88, 0x01, 0x00, 0x00, 0x49, 0xFF, 0xC6}, 9}},
                 {{{0x833411, {0xC5, 0xF8, 0x28, 0x80, 0x80, 0x00, 0x00, 0x00}, 8},
                   0x833453,
                   SkipRenderObject}},
                 {});
    InstallGuard(Names[AbsentEntity],
                 {{0xB59009, {0x40, 0x42, 0x10, 0x74, 0x1C}, 5},
                  {0xB58D3E, {0xF6, 0xC0, 0x04, 0x74, 0x05}, 5},
                  {0xB593D1, {0x84, 0xF2, 0x00, 0x00, 0x00}, 5},
                  {0xB5902A, {0xC3}, 1},
                  {0xB58D5F, {0xC3}, 1},
                  {0xB594C8, {0x49, 0x8B, 0x04, 0x24}, 4}},
                 {{{0xB5900E, {0x41, 0x8A, 0x50, 0x44, 0x25, 0xFF, 0x3F, 0x00, 0x00}, 9},
                   0xB5902A,
                   SkipNull<&Regs::rsi, AbsentEntity>},
                  {{0xB58D43, {0x41, 0x80, 0x49, 0x50, 0x20}, 5},
                   0xB58D5F,
                   SkipNull<&Regs::r9, AbsentEntity>},
                  {{0xB58D48, {0x66, 0x8B, 0x4E, 0x02, 0x66, 0x41, 0x39, 0x49, 0x02}, 9},
                   0xB58D5F,
                   SkipNull<&Regs::r9, AbsentEntity>},
                  {{0xB593D6, {0x41, 0x0F, 0xBE, 0x36, 0x48, 0x8B, 0x7B, 0x10}, 8},
                   0xB594C8,
                   SkipNull<&Regs::r13, AbsentEntity>}},
                 {});
    InstallGuard(Names[PhysicsPair],
                 {{0xFF87B2, {0x0B, 0x48, 0x8B, 0x43, 0x08}, 5},
                  {0xFF873B, {0x0B, 0x48, 0x8B, 0x43, 0x08}, 5},
                  {0xFF87D5, {0x48, 0x83, 0xC3, 0x10, 0x41, 0xFF, 0xCE}, 7},
                  {0xFF8759, {0x41, 0xFF, 0xCF, 0x84, 0xC0, 0x74, 0xD0}, 7}},
                 {{{0xFF87B7, {0x48, 0x0F, 0xBE, 0x49, 0x04}, 5},
                   0xFF87D5,
                   SkipNull<&Regs::rax, PhysicsPair>},
                  {{0xFF8740, {0x48, 0x0F, 0xBE, 0x71, 0x05}, 5}, 0xFF8759, SkipPairAdd}},
                 {});
    InstallGuard(Names[SessionResult],
                 {{0x2B6287,
                   {0x48, 0x8B, 0x07, 0x48, 0x8D, 0xB5, 0x70, 0xFE, 0xFF, 0xFF, 0xFF, 0x50, 0x28},
                   13},
                  {0x2B6430, {0x48, 0x8B, 0x05, 0x01, 0x88, 0x3B, 0x02, 0x48, 0x85, 0xC0}, 10}},
                 {{{0x2B6294, {0xBF, 0x13, 0x00, 0x00, 0x00, 0xBE, 0x04, 0x00, 0x00, 0x00}, 10},
                   0x2B6430,
                   SkipNull<&Regs::rax, SessionResult>}},
                 {});
    InstallGuard(Names[NoDefinition],
                 {{0x274C4F, {0x0F, 0x8E, 0xFC, 0x00, 0x00, 0x00}, 6},
                  {0x274D51, {0x89, 0xC8, 0x48, 0x83, 0xC4, 0x38}, 6}},
                 {{{0x274C4A, {0x48, 0x83, 0x78, 0x18, 0x00}, 5},
                   0x274D51,
                   SkipNull<&Regs::rax, NoDefinition>}},
                 {});
    InstallGuard(
        Names[StaleMap],
        {{0x32488F, {0x4C, 0x8B, 0x4F, 0x10}, 4},
         {0x32489A, {0x44, 0x21, 0xC0, 0x49, 0x8D, 0x4C, 0x39, 0x20}, 8},
         {0x3248C6, {0x31, 0xC0, 0x66, 0xBE, 0xFF, 0xFF, 0xEB, 0x0F, 0x0F}, 9}},
        {{{0x324893, {0x44, 0x8B, 0x47, 0x08, 0x41, 0xFF, 0xC8}, 7}, 0x3248C6, SkipStaleMap}}, {});
    InstallGuard("missing callback",
                 {{0x1CFCC3, {0x85, 0xFF, 0x74, 0x25}, 4},
                  {0x1CFCE8, {0x48, 0x89, 0x4B, 0x08, 0x48, 0x83, 0xC4, 0x08, 0x5B}, 9},
                  {ReturnsZero, {0x31, 0xC0, 0xC3}, 3}},
                 {{{0x1CFCE0, {0x48, 0x8B, 0x40, 0x08, 0x48, 0x89, 0x43, 0x10}, 8},
                   0x1CFCEC,
                   SkipMissingCallback}},
                 {{{0x1CFCBB, {0x48, 0xC7, 0x43, 0x08, 0x00, 0x00, 0x00, 0x00}, 8},
                   OnCallbackCleared,
                   true}});
    InstallGuard(Names[BlankUpdate], {{0xB54D44, {0xF6, 0x00, 0x02, 0x74, 0x57}, 5}}, {},
                 {{{0xB54D3F, {0x48, 0x8B, 0x44, 0x24, 0x70}, 5}, OnUpdate}});
    // around: where an entry gets the address of its view
    InstallGuard(Names[LeftView], {{0xB62067, {0x4E, 0x89, 0x8C, 0x33, 0xB0, 0x00, 0x00, 0x00}, 8}},
                 {}, {{{0xB621B0, {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57}, 6}, OnViewLeaves}});
    InstallGuard(
        Names[NoOwnPlayer], {{0x65FD8E, {0x83, 0xF9, 0xFF}, 3}}, {},
        {{{0x65FD84, {0x44, 0x0F, 0xB7, 0xE0, 0x8B, 0x8D, 0xE4, 0xFE, 0xFF, 0xFF}, 10}, OnLabel}});
    InstallGuard(
        Names[UnknownType], {}, {},
        {{{0x102C243, {0x48, 0x8B, 0x04, 0xC1, 0x4C, 0x89, 0xEF}, 7}, OnValueType},
         {{0x102C2B3, {0x89, 0xC0, 0x48, 0x8D, 0x7D, 0xC8}, 6}, OnValueType},
         {{0x102CE73, {0x48, 0x8B, 0x84, 0xC1, 0x50, 0x01, 0x00, 0x00}, 8}, OnValueType},
         {{0x102CEE3, {0x89, 0xC0, 0x48, 0x8D, 0x7D, 0xC8}, 6}, OnValueType},
         {{0x102D88B, {0x41, 0x89, 0xC6, 0x49, 0x8D, 0x7F, 0x04}, 7}, OnValueType},
         {{0x102DFEB, {0x41, 0x89, 0xC6, 0x49, 0x8D, 0x7F, 0x04}, 7}, OnValueType}});
    InstallGuard(
        Names[UnsetParent], {{0x32F5B5, {0xC3}, 1}},
        {{{0x32F5C0, {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57}, 6}, 0x32F5B5, SkipUnsetParent}}, {});
    InstallGuard(
        Names[ListCount],
        {{0x10231A6, {0x49, 0x63, 0x04, 0x03}, 4}, {0x102332E, {0x49, 0x63, 0x04, 0x03}, 4}}, {},
        {{{0x10231AA, {0x48, 0x89, 0x85, 0xA8, 0xF9, 0xFF, 0xFF}, 7}, OnListCount},
         {{0x1023332, {0x48, 0x89, 0x85, 0xA8, 0xF9, 0xFF, 0xFF}, 7}, OnNestedListCount}});
    // each walk has a site for a field and one for an array's element
    InstallGuard(Names[CopiedCount],
                 {{0x1022435, {0x49, 0x63, 0x0C, 0x06}, 4},
                  {0x1022597, {0x41, 0x0F, 0x9F, 0xC0}, 4},
                  {0x10229C7, {0x49, 0x63, 0x04, 0x03}, 4},
                  {0x1022C11, {0x49, 0x63, 0x04, 0x03}, 4},
                  {0x1024E58, {0x49, 0x63, 0x04, 0x07}, 4},
                  {0x1024CA3, {0x48, 0x63, 0x04, 0x03}, 4},
                  {0x1026478, {0x49, 0x63, 0x04, 0x07}, 4},
                  {0x10262C3, {0x48, 0x63, 0x04, 0x03}, 4}},
                 {},
                 {{{0x1022430, {0x4A, 0x63, 0x44, 0xD3, 0x3C}, 5}, OnCopiedCount<&Regs::r9, 0x1C>},
                  {{0x1022590, {0x48, 0x63, 0x4F, 0x18, 0x48, 0x85, 0xC9}, 7},
                   OnCopiedCount<&Regs::rdi, 0x1C>},
                  {{0x10229C2, {0x49, 0x63, 0x44, 0xC2, 0x40}, 5}, OnCopiedCount<&Regs::r9, 0x20>},
                  {{0x1022C0A, {0x48, 0x8B, 0x85, 0x80, 0xF8, 0xFF, 0xFF}, 7},
                   OnCopiedCount<&Regs::r10, 0x20>},
                  {{0x1024E53, {0x4B, 0x63, 0x44, 0xD0, 0x3C}, 5}, OnCopiedCount<&Regs::r9, 0x1C>},
                  {{0x1024C9C, {0x48, 0x8B, 0x85, 0x68, 0xF8, 0xFF, 0xFF}, 7},
                   OnCopiedCount<&Regs::r8, 0x1C>},
                  {{0x1026473, {0x4B, 0x63, 0x44, 0xD0, 0x40}, 5}, OnCopiedCount<&Regs::r9, 0x20>},
                  {{0x10262BC, {0x48, 0x8B, 0x85, 0x68, 0xF8, 0xFF, 0xFF}, 7},
                   OnCopiedCount<&Regs::r8, 0x20>}});

    // what the physics is told it has, and what it is given
    constexpr std::array<u64, 2> sizes = {0x2114A0, 0x2114BD};
    constexpr u32 was = 3u << 20, now = 8u << 20;
    if (At<u32>(reinterpret_cast<u64>(Code(sizes[0]))) == was &&
        At<u32>(reinterpret_cast<u64>(Code(sizes[1]))) == was) {
        for (const u64 at : sizes) {
            std::memcpy(Code(at), &now, sizeof now);
        }
        LOG_INFO(Core, "D1 crash guard: the physics has 8 MB");
    } else {
        LOG_ERROR(Core, "D1 crash guard: the physics keeps its 3 MB: 56578 code not found");
    }
}

} // namespace Core::D1Stability
