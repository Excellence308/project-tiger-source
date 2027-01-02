// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: using an Ammo Synthesis fills that ammunition. The game only sends the use to the server (service 402), and
// no server message is known that reaches its add-ammo function, so the use is noted here and that function is called
// from the Guardian's own tick, as a picked-up brick does. Project Tiger's d1_ammo_synthesis.cpp, build 56578.
// D1_AMMO_SYNTHESIS=0 turns it off.
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "d1.h"
#include "d1rules.h"

#define EB D1_EBOOT
// The steps of 0x62F610, which tops up a Guardian's weapons: the entity's weapon holder (FindComponent), the weapon
// that takes an ammunition kind (WeaponForAmmo: 0 primary, 1 special, 2 heavy), and AddAmmo(weapon, in rounds, amount,
// in clips, source: 0 = a brick).
typedef u8 (PS4_SYSV_ABI *find_fn)(u64 slot, u32 type, void* found, u32);
typedef u32 (PS4_SYSV_ABI *weapon_fn)(void* holder, u32 kind);
typedef float (PS4_SYSV_ABI *add_fn)(u32 weapon, u32 in_rounds, float amount, u32 in_clips, u32 source);

static atomic_uint g_pending;  // one bit per ammunition kind
void d1_ammo_fill(void) { atomic_store(&g_pending, 7); }

static u64 at64(u64 a) { u64 v; memcpy(&v, (void*)a, 8); return v; }
static u32 at32(u64 a) { u32 v; memcpy(&v, (void*)a, 4); return v; }

static u64 resolve(u32 handle) {
    s32 high = (s32)handle >> 13;
    u32 page = (((u32)high >> 18) | 0x3FF) & (u32)high;
    u64 entry = at64(at64(EB + 0x1A238A0)) + ((u64)page << 6);
    u64 slot = at64(entry + 0x10) + (u64)(handle & 0x1FFF) * at32(entry + 0x30);
    u64 mask = (u64)(s64)(s32)at32(entry + 0x34);
    return slot - (mask & at64(slot + 8));
}

typedef struct { u64 unused[2]; u32 instance, pad; u64 holder, offset; u32 extra, room[21]; } Found;
typedef struct { u64 instance, data, holder, offset; u32 extra, pad; u8 flag, room[23]; } Holder;
_Static_assert(offsetof(Found, instance) == 0x10 && offsetof(Found, extra) == 0x28, "the game's layout");
_Static_assert(offsetof(Holder, flag) == 0x28, "the game's layout");

static int fill(u32 entity, u32 kind) {
    u64 slot = at64(EB + 0x2692220 + 8) + (u64)(entity & 0x1FFF) * at32(EB + 0x2692220 + 0x10);
    _Alignas(16) Found found = {0};
    if (!D1_GAME(u8, (find_fn)(EB + 0x337FE0), slot, at32(at64(EB + 0x19B2430)), &found, 0)) return 0;
    _Alignas(16) Holder h = {0};
    h.instance = resolve(found.instance);
    h.data = resolve((u32)found.holder) + found.offset;
    h.holder = found.holder;
    h.offset = found.offset;
    h.extra = found.extra;
    u32 weapon = D1_GAME(u32, (weapon_fn)(EB + 0x353640), &h, kind);
    if (weapon == 0xFFFFFFFF) return 0;
    float added = D1_GAME(float, (add_fn)(EB + 0x630930), weapon, 1, 9999.0f, 0, 0);  // the weapon's own limit caps it
    d1_log("[ammo] synthesis: kind %u filled (%g)", kind, added);
    return 1;
}

// SendItemAction(bool instanced (rdi), u64* instance, s32 content (rdx), s32 held, dest) sends 402.
static void on_item_action(u64* regs, float* xmm) {
    (void)xmm;
    int kind = d1_ammo_kind((u16)regs[13]);
    if (!(regs[9] & 0xFF) && kind >= 0) atomic_fetch_or(&g_pending, 1u << kind);
}

// PlayerTick(component (rdi), ...) runs each tick; the component's +0x2C is the Guardian's entity handle.
static void on_player_tick(u64* regs, float* xmm) {
    (void)xmm;
    if (!atomic_load_explicit(&g_pending, memory_order_relaxed)) return;
    u32 local, entity = at32(regs[9] + 0x2C);
    if (!d1_local_entity(&local) || entity != local) return;
    u32 kinds = atomic_exchange(&g_pending, 0);
    for (u32 kind = 0; kind < 3; kind++)
        if ((kinds & (1u << kind)) && !fill(entity, kind)) d1_log("[ammo] synthesis: no weapon takes kind %u", kind);
}

void d1_ammo_install(void) {
    const char* opt = getenv("D1_AMMO_SYNTHESIS");
    if (opt && !strcmp(opt, "0")) return;
    static const u8 prologue[6] = {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57};  // push rbp; mov rbp, rsp; push r15 (both)
    // Many functions start like that and fill() calls three more unchecked: an instruction only 56578 has there names the build first.
    static const u8 display[7] = {0x41, 0xC7, 0x85, 0xF8, 0x28, 0, 0};
    if (!d1_module_by_addr(EB + 0x7E40CF) || memcmp((void*)(EB + 0x7E40CF), display, 7) || !d1_detour(0x6B3AA0, prologue, 6, on_player_tick) || !d1_detour(0x5525E0, prologue, 6, on_item_action))
        d1_log("[ammo] synthesis not hooked: unexpected code");
    else d1_log("[ammo] an Ammo Synthesis fills its ammunition");
}
