// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// The D1 crash guards: what each decides, and (with D1_EBOOT) that the 56578 code is at every site.
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

#include "core/d1_crash_guards.cpp"

namespace MemoryPatcher {
uintptr_t g_eboot_address;
}

static int g_sites;
namespace Core {
bool InstallD1Skip(u64 site, std::span<const u8> span, u64, D1SkipCallback) {
    const auto* at = reinterpret_cast<const u8*>(MemoryPatcher::g_eboot_address + site);
    assert(span.size() >= 5 && std::memcmp(at, span.data(), span.size()) == 0);
    return ++g_sites;
}
bool InstallD1Detour(u64 site, std::span<const u8> span, D1DetourCallback, bool) {
    return InstallD1Skip(site, span, 0, nullptr);
}
} // namespace Core

using namespace Core::D1Stability;

static u64 Addr(const void* p) {
    return reinterpret_cast<u64>(p);
}

static void Decisions() {
    Regs r{};
    assert((SkipNull<&Regs::r9, AbsentEntity>(&r)));
    r.r9 = 1;
    assert(!(SkipNull<&Regs::r9, AbsentEntity>(&r)));

    u32 map[4] = {0, 0, 64, 0};
    r.rdi = Addr(map);
    assert(!SkipStaleMap(&r));
    for (const u32 size : {0u, 3u, 0x40000u}) {
        map[2] = size;
        assert(SkipStaleMap(&r));
    }
    r.rdi = 0;
    assert(SkipStaleMap(&r));

    u8 job[0x200]{}, object[0x40]{};
    At<u32>(Addr(job) + 0x18C + 4) = At<u32>(Addr(object) + 0x24) = 77;
    r = {.r14 = 1, .rbx = Addr(job), .rax = Addr(object)};
    assert(!SkipRenderObject(&r));
    At<u32>(Addr(object) + 0x24) = 78;
    assert(SkipRenderObject(&r));
    r.rax = 0;
    assert(SkipRenderObject(&r));

    // a list with room for 4, whose count lies at +8 of the state
    u8 frame[0x800]{}, type[0x80]{}, state[0x20]{}, copy[0x20]{};
    const u64 rbp = Addr(frame) + 0x780;
    At<s64>(rbp - 0x658) = 4;
    At<s64>(rbp - 0x688) = 8;
    for (const s32 count : {4, 5}) {
        At<s32>(Addr(state) + 8) = count;
        r = {.r11 = Addr(state), .rbp = rbp, .rax = static_cast<u64>(count)};
        OnNestedListCount(&r, 0);
        const s32 want = count == 4 ? 4 : 0;
        assert(r.rax == static_cast<u64>(want) && At<s32>(Addr(state) + 8) == want);
    }

    // the same list in a copy, as field 1 of its type
    u64 room[4] = {4};
    At<s32>(rbp - 0x738) = 1;
    At<u64>(rbp - 0x730) = Addr(type);
    At<u64>(rbp - 0x728) = 1;
    At<u64>(rbp - 0x710) = Addr(state);
    At<u64>(rbp - 0x708) = Addr(copy);
    const u64 field = Addr(type) + 0x20 + 40;
    At<u8>(field + 0x18) = 1;
    At<s32>(field + 0x1C) = 8;
    At<s32>(field + 0x20) = 12;
    for (const s32 count : {4, 5}) {
        At<s32>(Addr(state) + 8) = At<s32>(Addr(copy) + 12) = count;
        r = {.r9 = Addr(room), .rbp = rbp};
        OnCopiedCount<&Regs::r9, 0x1C>(&r, 0);
        const s32 want = count == 4 ? 4 : 0;
        assert(At<s32>(Addr(state) + 8) == want && At<s32>(Addr(copy) + 12) == want);
    }

    // an update that waits: called off only when nothing in it is marked
    u8 entry[0x80]{};
    MemoryPatcher::g_eboot_address = Addr(entry) - 0x28832D8;
    u32 marks[2] = {0, 1};
    for (const bool list : {false, true}) {
        At<u32>(Addr(entry) + 0x20) = list ? 0x3FFE | 64u << 14 : 0;
        At<u64>(Addr(entry) + 0x18) = list ? Addr(marks) : 1;
        entry[0x78] = 3;
        r = {};
        OnUpdate(&r, 0);
        assert(entry[0x78] == 3);
        marks[1] = 0;
        if (!list) {
            At<u64>(Addr(entry) + 0x18) = 0;
            marks[1] = 1;
        }
        OnUpdate(&r, 0);
        assert(entry[0x78] == 1);
    }

    // a view that leaves goes by the number it joined with
    alignas(8) u8 list[0x200]{};
    At<s32>(Addr(list) + 0xA0) = 2;
    for (u64 i = 0; i < 2; ++i) {
        At<u64>(Addr(list) + 0xA8 + 0x58 * i) = 100 + i;
        At<u64>(Addr(list) + 0xB0 + 0x58 * i) = 0x1100 + 0x1000 * i;
    }
    for (const u64 number : {101, 200}) {
        r = {.rdi = Addr(list), .rsi = number, .rbx = 0x2000};
        OnViewLeaves(&r, 0);
        assert(r.rsi == 101);
    }

    // a label without an own player: compared with the player it is for
    At<u32>(rbp - 0x11C) = 5;
    for (const u32 own : {2u, 0xFFFFFFFFu}) {
        r = {.rbp = rbp, .rax = own};
        OnLabel(&r, 0);
        assert(r.rax == (own == 2 ? 2 : 5));
    }

    // a value's type past the 42 readers is read as nothing
    for (const u64 type : {41, 42, 61}) {
        r = {.rax = type};
        OnValueType(&r, 0);
        assert(r.rax == (type == 41 ? 41 : 0));
    }

    // an attachment without a parent is skipped; one with either half of the reference is not
    u64 attached[5]{};
    r = {.rsi = Addr(attached)};
    assert(SkipUnsetParent(&r));
    attached[4] = 0x80;
    assert(!SkipUnsetParent(&r));
    attached[4] = 0;
    attached[3] = 0x2001;
    assert(!SkipUnsetParent(&r));
}

static void Sites(const char* path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<u8> elf{std::istreambuf_iterator<char>(file), {}};
    assert(elf.size() > 64);
    const u64 headers = Addr(elf.data()) + At<u64>(Addr(elf.data()) + 32);
    std::vector<u8> image(0x3000000);
    for (u16 i = 0; i < At<u16>(Addr(elf.data()) + 56); ++i) {
        const u64 h = headers + i * 56;
        if (At<u32>(h) == 1 || At<u32>(h) == 0x61000010) {
            std::memcpy(image.data() + At<u64>(h + 16), elf.data() + At<u64>(h + 8),
                        At<u64>(h + 32));
        }
    }
    MemoryPatcher::g_eboot_address = Addr(image.data());
    InstallCrashGuards();
    assert(g_sites == 32);
    assert(At<u32>(Addr(image.data()) + 0x2114A0) == 8u << 20);
}

int main() {
    Decisions();
    if (const char* path = std::getenv("D1_EBOOT")) {
        Sites(path);
    } else {
        std::puts("SKIP: the sites, D1_EBOOT is not set");
    }
    std::puts("PASS: D1 crash guards");
}
