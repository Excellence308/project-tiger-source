// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: Linux page-level CPU write-watch invalidation for cached textures and VRAM buffers.
//
// Arms mprotect(PROT_READ) on 4 KiB guest pages backing promoted VRAM VB/IB chunks/spans and
// cached CPU textures. Any CPU write faults with SIGSEGV (SEGV_ACCERR + write bit in REG_ERR),
// sets the exact page bit in an atomic per-256 KiB region bitmap, restores PROT_READ | PROT_WRITE,
// and resumes the faulting store. Lookups check the dirty bitmap in O(1) with zero sampled-hash
// blind spots. Opt-out via D1_WRITE_WATCH=0 (or on non-Linux/non-x86-64, falls back to hashing).
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "d1.h"

#define WW_PAGE_SHIFT 12
#define WW_PAGE_SIZE (1ull << WW_PAGE_SHIFT)
#define WW_PAGE_MASK (WW_PAGE_SIZE - 1ull)
#define WW_REGION_SHIFT 18  // 256 KiB = 64 pages of 4 KiB -> one u64 bitmap per region
#define WW_REGION_SIZE (1ull << WW_REGION_SHIFT)
#define WW_REGION_MASK (WW_REGION_SIZE - 1ull)
#define WW_HT_BITS 15
#define WW_HT_CAP (1u << WW_HT_BITS)  // up to 32768 regions (8 GiB watched simultaneously)
#define WW_HT_MASK (WW_HT_CAP - 1u)

#if defined(__linux__) && defined(__x86_64__)
#include <signal.h>
#include <sys/mman.h>
#include <ucontext.h>

typedef struct {
    _Atomic u64 region_id;          // (addr >> WW_REGION_SHIFT) + 1; 0 = empty (slots are never deleted)
    _Atomic u32 lock;               // serializes arm/unwatch/disarm/forget (never taken in SIGSEGV handler)
    u32 pad;
    _Atomic u64 watched_mask;       // bit p: page p currently has page_refs[p] > 0
    _Atomic u64 ever_watched_mask;  // bit p: page p was armed since last unmap/RO-mprotect (absorbs stale faults)
    _Atomic u64 armed_mask;         // bit p: page p is currently armed PROT_READ
    _Atomic u64 dirty_mask;         // bit p: page p faulted on write since last arm/clear
    _Atomic u64 tex_mask;           // bit p: page p currently has tex_refs[p] > 0 (texture watch)
    u16 page_refs[64];              // GPU-thread refcount per 4 KiB page
    u16 tex_refs[64];               // GPU-thread texture-only refcount per 4 KiB page
} WwRegion;

static inline void ww_region_lock(WwRegion* r) {
    while (__atomic_exchange_n(&r->lock, 1u, __ATOMIC_ACQUIRE))
        __builtin_ia32_pause();
}
static inline void ww_region_unlock(WwRegion* r) {
    __atomic_store_n(&r->lock, 0u, __ATOMIC_RELEASE);
}

typedef struct {
    int enabled;
    int installed;
    struct sigaction prev_sa;
    _Atomic u64 dirty_seq;
    _Atomic u64 tex_dirty_seq;
    _Atomic u64 faults;
    _Atomic u64 pages_armed;
    u32 regions_used;
    WwRegion ht[WW_HT_CAP];
} D1WriteWatch;

static D1WriteWatch g_ww;

static inline u32 ww_hash(u64 rid) {
    return (u32)((rid * 0x9E3779B97F4A7C15ull) >> (64 - WW_HT_BITS)) & WW_HT_MASK;
}

// Compute bitmask of 4 KiB pages within region `rid` covered by [p0, p1) (both page-aligned).
static inline u64 ww_region_page_mask(u64 rbase, u64 p0, u64 p1) {
    u64 rend = rbase + WW_REGION_SIZE;
    u64 s = p0 > rbase ? p0 : rbase;
    u64 e = p1 < rend ? p1 : rend;
    if (e <= s) return 0;
    u32 b0 = (u32)((s - rbase) >> WW_PAGE_SHIFT);
    u32 cnt = (u32)((e - s) >> WW_PAGE_SHIFT);
    if (cnt >= 64) return ~0ull;
    return ((1ull << cnt) - 1ull) << b0;
}

static inline WwRegion* ww_find_region(u64 rid) {
    u32 idx = ww_hash(rid);
    for (u32 step = 0; step < WW_HT_CAP; step++) {
        WwRegion* r = &g_ww.ht[(idx + step) & WW_HT_MASK];
        u64 k = __atomic_load_n(&r->region_id, __ATOMIC_ACQUIRE);
        if (!k) return NULL;
        if (k == rid) return r;
    }
    return NULL;
}

// GPU-thread only: find or allocate a region slot. Region slots are never reclaimed so
// lock-free SIGSEGV handler probes never race with slot deletion.
static WwRegion* ww_get_or_insert_region(u64 rid) {
    u32 idx = ww_hash(rid);
    for (u32 step = 0; step < WW_HT_CAP; step++) {
        WwRegion* r = &g_ww.ht[(idx + step) & WW_HT_MASK];
        u64 k = __atomic_load_n(&r->region_id, __ATOMIC_ACQUIRE);
        if (k == rid) return r;
        if (!k) {
            if (g_ww.regions_used >= (WW_HT_CAP * 3u) / 4u) return NULL;
            __atomic_store_n(&r->lock, 0, __ATOMIC_RELAXED);
            __atomic_store_n(&r->watched_mask, 0, __ATOMIC_RELAXED);
            __atomic_store_n(&r->ever_watched_mask, 0, __ATOMIC_RELAXED);
            __atomic_store_n(&r->armed_mask, 0, __ATOMIC_RELAXED);
            __atomic_store_n(&r->dirty_mask, 0, __ATOMIC_RELAXED);
            __atomic_store_n(&r->tex_mask, 0, __ATOMIC_RELAXED);
            memset(r->page_refs, 0, sizeof r->page_refs);
            memset(r->tex_refs, 0, sizeof r->tex_refs);
            __atomic_store_n(&r->region_id, rid, __ATOMIC_RELEASE);
            g_ww.regions_used++;
            return r;
        }
    }
    return NULL;
}

// Coalesce contiguous bits in `mask` into minimal mprotect() syscalls.
// Returns mask of bits whose mprotect() succeeded.
static u64 ww_mprotect_runs(u64 rbase, u64 mask, int prot) {
    u64 ok_mask = 0;
    while (mask) {
        u32 b0 = (u32)__builtin_ctzll(mask);
        u64 shifted = mask >> b0;
        u32 len = (shifted == ~0ull) ? (64u - b0) : (u32)__builtin_ctzll(~shifted);
        if (b0 + len > 64u) len = 64u - b0;
        u64 run_mask = (len >= 64u) ? ~0ull : (((1ull << len) - 1ull) << b0);
        void* p = (void*)(uintptr_t)(rbase + ((u64)b0 << WW_PAGE_SHIFT));
        if (mprotect(p, (size_t)len << WW_PAGE_SHIFT, prot) == 0)
            ok_mask |= run_mask;
        mask &= ~run_mask;
    }
    return ok_mask;
}

// Async-signal-safe SIGSEGV handler: intercepts write faults on watched (or recently unwatched)
// pages, restores PROT_READ | PROT_WRITE, marks the exact page dirty atomically, and resumes.
// Never acquires r->lock so it is deadlock-free even if a signal interrupts any thread.
static void ww_sigsegv_handler(int sig, siginfo_t* info, void* uctx) {
    if (sig == SIGSEGV && info && uctx && info->si_code == SEGV_ACCERR) {
        const ucontext_t* uc = (const ucontext_t*)uctx;
        if (uc->uc_mcontext.gregs[REG_ERR] & 2) {
            u64 fault_addr = (u64)(uintptr_t)info->si_addr;
            u64 rid = (fault_addr >> WW_REGION_SHIFT) + 1;
            u64 bit = 1ull << ((fault_addr >> WW_PAGE_SHIFT) & 63u);
            WwRegion* r = ww_find_region(rid);
            if (r) {
                u64 watched = __atomic_load_n(&r->watched_mask, __ATOMIC_ACQUIRE);
                u64 ever = __atomic_load_n(&r->ever_watched_mask, __ATOMIC_ACQUIRE);
                if ((watched | ever) & bit) {
                    u64 page = fault_addr & ~WW_PAGE_MASK;
                    if (mprotect((void*)(uintptr_t)page, WW_PAGE_SIZE, PROT_READ | PROT_WRITE) == 0) {
                        u64 prev_armed = __atomic_fetch_and(&r->armed_mask, ~bit, __ATOMIC_ACQ_REL);
                        if (prev_armed & bit)
                            __atomic_fetch_sub(&g_ww.pages_armed, 1, __ATOMIC_RELAXED);
                        if ((watched | prev_armed) & bit) {
                            __atomic_fetch_or(&r->dirty_mask, bit, __ATOMIC_RELEASE);
                            __atomic_fetch_add(&g_ww.dirty_seq, 1, __ATOMIC_RELEASE);
                            if (__atomic_load_n(&r->tex_mask, __ATOMIC_ACQUIRE) & bit)
                                __atomic_fetch_add(&g_ww.tex_dirty_seq, 1, __ATOMIC_RELEASE);
                        }
                        __atomic_fetch_add(&g_ww.faults, 1, __ATOMIC_RELAXED);
                        return;
                    }
                }
            }
        }
    }
    if ((g_ww.prev_sa.sa_flags & SA_SIGINFO) && g_ww.prev_sa.sa_sigaction) {
        g_ww.prev_sa.sa_sigaction(sig, info, uctx);
        return;
    }
    if (g_ww.prev_sa.sa_handler && g_ww.prev_sa.sa_handler != SIG_DFL && g_ww.prev_sa.sa_handler != SIG_IGN) {
        g_ww.prev_sa.sa_handler(sig);
        return;
    }
    struct sigaction dfl = {0};
    dfl.sa_handler = SIG_DFL;
    sigaction(sig, &dfl, NULL);
    raise(sig);
}

static int ww_opt_enabled(void) {
    const char* e = getenv("D1_WRITE_WATCH");
    return !(e && *e && !strcmp(e, "0"));
}

static int ww_init(void) {
    if (!ww_opt_enabled()) {
        g_ww.enabled = 0;
        return 0;
    }
    if (g_ww.installed) {
        g_ww.enabled = 1;
        return 1;
    }
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = ww_sigsegv_handler;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    if (sigaction(SIGSEGV, &sa, &g_ww.prev_sa) != 0) {
        g_ww.enabled = 0;
        return 0;
    }
    g_ww.installed = 1;
    g_ww.enabled = 1;
    return 1;
}

static inline int ww_active(void) { return g_ww.enabled && g_ww.installed; }

// GPU-thread only: release watch refs on `mask` in region `r` (caller does NOT hold r->lock).
static void ww_unwatch_region(WwRegion* r, u64 rbase, u64 mask, int is_tex) {
    ww_region_lock(r);
    u64 drop = 0, tex_drop = 0;
    for (u64 m = mask; m; m &= m - 1) {
        int b = __builtin_ctzll(m);
        if (is_tex && r->tex_refs[b] && --r->tex_refs[b] == 0) tex_drop |= 1ull << b;
        if (r->page_refs[b] && --r->page_refs[b] == 0) drop |= 1ull << b;
    }
    if (tex_drop) __atomic_fetch_and(&r->tex_mask, ~tex_drop, __ATOMIC_RELEASE);
    if (drop) {
        u64 was = __atomic_fetch_and(&r->armed_mask, ~drop, __ATOMIC_ACQ_REL) & drop;
        u64 keep_watched = 0;
        if (was) {
            u64 ok = ww_mprotect_runs(rbase, was, PROT_READ | PROT_WRITE);
            if (ok) __atomic_fetch_sub(&g_ww.pages_armed, (u64)__builtin_popcountll(ok), __ATOMIC_RELAXED);
            if (ok != was) {
                u64 failed = was & ~ok;
                __atomic_fetch_or(&r->armed_mask, failed, __ATOMIC_RELEASE);
                keep_watched = failed;
            }
        }
        u64 clear = drop & ~keep_watched;
        if (clear) {
            __atomic_fetch_and(&r->dirty_mask, ~clear, __ATOMIC_RELEASE);
            __atomic_fetch_and(&r->watched_mask, ~clear, __ATOMIC_RELEASE);
        }
    }
    ww_region_unlock(r);
}

// GPU-thread only: arm page-level write watch on [addr, addr + len).
// Returns 0 on success (every page armed PROT_READ), -1 if unavailable/failed.
static int ww_arm_ex(u64 addr, u64 len, int is_tex) {
    if (!ww_active() || !addr || !len) return -1;
    u64 end = addr + len;
    if (end < addr) return -1;
    u64 p0 = addr & ~WW_PAGE_MASK;
    u64 p1 = (end + WW_PAGE_MASK) & ~WW_PAGE_MASK;
    if (p1 <= p0) return -1;

    u64 first_r = p0 >> WW_REGION_SHIFT;
    u64 last_r = (p1 - 1) >> WW_REGION_SHIFT;
    for (u64 ri = first_r; ri <= last_r; ri++) {
        WwRegion* r = ww_get_or_insert_region(ri + 1);
        if (!r) {
            for (u64 rj = first_r; rj < ri; rj++) {
                WwRegion* prev = ww_find_region(rj + 1);
                if (!prev) continue;
                u64 rbase = rj << WW_REGION_SHIFT;
                ww_unwatch_region(prev, rbase, ww_region_page_mask(rbase, p0, p1), is_tex);
            }
            return -1;
        }
        u64 rbase = ri << WW_REGION_SHIFT;
        u64 mask = ww_region_page_mask(rbase, p0, p1);
        ww_region_lock(r);
        u64 cur_armed = __atomic_load_n(&r->armed_mask, __ATOMIC_ACQUIRE);
        u64 to_arm = mask & ~cur_armed;
        __atomic_fetch_or(&r->ever_watched_mask, mask, __ATOMIC_RELEASE);
        __atomic_fetch_or(&r->watched_mask, mask, __ATOMIC_RELEASE);
        int arm_failed = 0;
        if (to_arm) {
            __atomic_fetch_and(&r->dirty_mask, ~to_arm, __ATOMIC_ACQ_REL);
            __atomic_fetch_or(&r->armed_mask, to_arm, __ATOMIC_RELEASE);
            u64 ok = ww_mprotect_runs(rbase, to_arm, PROT_READ);
            if (ok) __atomic_fetch_add(&g_ww.pages_armed, (u64)__builtin_popcountll(ok), __ATOMIC_RELAXED);
            if (ok != to_arm) {
                arm_failed = 1;
                u64 failed = to_arm & ~ok;
                __atomic_fetch_and(&r->armed_mask, ~failed, __ATOMIC_RELEASE);
                if (ok) {
                    u64 still = __atomic_fetch_and(&r->armed_mask, ~ok, __ATOMIC_ACQ_REL) & ok;
                    if (still) {
                        u64 restored = ww_mprotect_runs(rbase, still, PROT_READ | PROT_WRITE);
                        if (restored)
                            __atomic_fetch_sub(&g_ww.pages_armed, (u64)__builtin_popcountll(restored), __ATOMIC_RELAXED);
                        if (restored != still)
                            __atomic_fetch_or(&r->armed_mask, still & ~restored, __ATOMIC_RELEASE);
                    }
                }
                u64 unref = 0;
                u64 kept_armed = __atomic_load_n(&r->armed_mask, __ATOMIC_ACQUIRE);
                for (u64 m = mask; m; m &= m - 1) {
                    int b = __builtin_ctzll(m);
                    if (!r->page_refs[b] && !(kept_armed & (1ull << b))) unref |= 1ull << b;
                }
                if (unref) __atomic_fetch_and(&r->watched_mask, ~unref, __ATOMIC_RELEASE);
            }
        }
        if (!arm_failed) {
            if (is_tex) __atomic_fetch_or(&r->tex_mask, mask, __ATOMIC_RELEASE);
            for (u64 m = mask; m; m &= m - 1) {
                int b = __builtin_ctzll(m);
                if (r->page_refs[b] < UINT16_MAX) r->page_refs[b]++;
                if (is_tex && r->tex_refs[b] < UINT16_MAX) r->tex_refs[b]++;
            }
        }
        ww_region_unlock(r);
        if (arm_failed) {
            for (u64 rj = first_r; rj < ri; rj++) {
                WwRegion* prev = ww_find_region(rj + 1);
                if (!prev) continue;
                u64 pb = rj << WW_REGION_SHIFT;
                ww_unwatch_region(prev, pb, ww_region_page_mask(pb, p0, p1), is_tex);
            }
            return -1;
        }
    }
    return 0;
}

static inline int ww_arm(u64 addr, u64 len) { return ww_arm_ex(addr, len, 0); }
static inline int ww_arm_tex(u64 addr, u64 len) { return ww_arm_ex(addr, len, 1); }

// GPU-thread only: release one watch reference on [addr, addr + len).
static void ww_unwatch_ex(u64 addr, u64 len, int is_tex) {
    if (!g_ww.installed || !addr || !len) return;
    u64 end = addr + len;
    if (end < addr) return;
    u64 p0 = addr & ~WW_PAGE_MASK;
    u64 p1 = (end + WW_PAGE_MASK) & ~WW_PAGE_MASK;
    if (p1 <= p0) return;

    u64 first_r = p0 >> WW_REGION_SHIFT;
    u64 last_r = (p1 - 1) >> WW_REGION_SHIFT;
    for (u64 ri = first_r; ri <= last_r; ri++) {
        WwRegion* r = ww_find_region(ri + 1);
        if (!r) continue;
        u64 rbase = ri << WW_REGION_SHIFT;
        ww_unwatch_region(r, rbase, ww_region_page_mask(rbase, p0, p1), is_tex);
    }
}

static inline void ww_unwatch(u64 addr, u64 len) { ww_unwatch_ex(addr, len, 0); }
static inline void ww_unwatch_tex(u64 addr, u64 len) { ww_unwatch_ex(addr, len, 1); }

static void ww_disarm_region(WwRegion* r, u64 rbase, u64 mask, int forget) {
    ww_region_lock(r);
    u64 was = __atomic_fetch_and(&r->armed_mask, ~mask, __ATOMIC_ACQ_REL) & mask;
    if (was) {
        u64 ok = ww_mprotect_runs(rbase, was, PROT_READ | PROT_WRITE);
        if (ok) __atomic_fetch_sub(&g_ww.pages_armed, (u64)__builtin_popcountll(ok), __ATOMIC_RELAXED);
        if (ok != was)
            __atomic_fetch_or(&r->armed_mask, was & ~ok, __ATOMIC_RELEASE);
    }
    if (forget) {
        __atomic_fetch_and(&r->ever_watched_mask, ~mask, __ATOMIC_RELEASE);
        __atomic_fetch_and(&r->watched_mask, ~mask, __ATOMIC_RELEASE);
        __atomic_fetch_and(&r->dirty_mask, ~mask, __ATOMIC_RELEASE);
        __atomic_fetch_and(&r->tex_mask, ~mask, __ATOMIC_RELEASE);
    } else if (mask & __atomic_load_n(&r->watched_mask, __ATOMIC_ACQUIRE)) {
        __atomic_fetch_or(&r->dirty_mask, mask, __ATOMIC_RELEASE);
        __atomic_fetch_add(&g_ww.dirty_seq, 1, __ATOMIC_RELEASE);
        if (mask & __atomic_load_n(&r->tex_mask, __ATOMIC_ACQUIRE))
            __atomic_fetch_add(&g_ww.tex_dirty_seq, 1, __ATOMIC_RELEASE);
    }
    ww_region_unlock(r);
}

// Serialized per-region: disarm any armed pages in [addr, end) (called before host file reads,
// mprotect, or unmap). When `forget` is set, also clears `ever_watched_mask` so unmapped or
// explicitly read-only guest ranges continue to deliver real SIGSEGVs.
static void ww_disarm_range_ex(u64 addr, u64 end, int forget) {
    if (!g_ww.installed || !g_ww.regions_used || end <= addr) return;
    u64 p0 = addr & ~WW_PAGE_MASK;
    u64 p1 = (end + WW_PAGE_MASK) & ~WW_PAGE_MASK;
    if (p1 <= p0) return;
    u64 first_r = p0 >> WW_REGION_SHIFT;
    u64 last_r = (p1 - 1) >> WW_REGION_SHIFT;
    // Cap scan on huge unmap ranges (e.g. UINT64_MAX): if span exceeds table capacity, walk table.
    if (last_r - first_r >= WW_HT_CAP) {
        for (u32 i = 0; i < WW_HT_CAP; i++) {
            WwRegion* r = &g_ww.ht[i];
            u64 rid = __atomic_load_n(&r->region_id, __ATOMIC_ACQUIRE);
            if (!rid) continue;
            u64 ri = rid - 1;
            if (ri < first_r || ri > last_r) continue;
            u64 rbase = ri << WW_REGION_SHIFT;
            ww_disarm_region(r, rbase, ww_region_page_mask(rbase, p0, p1), forget);
        }
        return;
    }
    for (u64 ri = first_r; ri <= last_r; ri++) {
        WwRegion* r = ww_find_region(ri + 1);
        if (!r) continue;
        u64 rbase = ri << WW_REGION_SHIFT;
        ww_disarm_region(r, rbase, ww_region_page_mask(rbase, p0, p1), forget);
    }
}

static void ww_disarm_range(u64 addr, u64 end) { ww_disarm_range_ex(addr, end, 0); }
static void ww_forget_range(u64 addr, u64 end) { ww_disarm_range_ex(addr, end, 1); }

// O(1) per 256 KiB region: returns 1 if any page overlapping [addr, addr + len) is marked dirty.
static inline int ww_range_dirty(u64 addr, u64 len) {
    if (!addr || !len) return 0;
    u64 end = addr + len;
    if (end < addr) return 1;
    u64 p0 = addr & ~WW_PAGE_MASK;
    u64 p1 = (end + WW_PAGE_MASK) & ~WW_PAGE_MASK;
    u64 first_r = p0 >> WW_REGION_SHIFT;
    u64 last_r = (p1 - 1) >> WW_REGION_SHIFT;
    for (u64 ri = first_r; ri <= last_r; ri++) {
        WwRegion* r = ww_find_region(ri + 1);
        if (!r) continue;
        u64 mask = ww_region_page_mask(ri << WW_REGION_SHIFT, p0, p1);
        if (__atomic_load_n(&r->dirty_mask, __ATOMIC_ACQUIRE) & mask) return 1;
    }
    return 0;
}

static inline int ww_page_dirty(u64 addr) {
    u64 rid = (addr >> WW_REGION_SHIFT) + 1;
    WwRegion* r = ww_find_region(rid);
    if (!r) return 0;
    u64 bit = 1ull << ((addr >> WW_PAGE_SHIFT) & 63u);
    return (__atomic_load_n(&r->dirty_mask, __ATOMIC_ACQUIRE) & bit) != 0;
}

static inline u64 ww_dirty_seq(void) { return __atomic_load_n(&g_ww.dirty_seq, __ATOMIC_ACQUIRE); }
static inline u64 ww_tex_dirty_seq(void) { return __atomic_load_n(&g_ww.tex_dirty_seq, __ATOMIC_ACQUIRE); }
static inline int ww_has_new_faults(u64* seen) {
    u64 cur = __atomic_load_n(&g_ww.dirty_seq, __ATOMIC_ACQUIRE);
    if (__builtin_expect(cur == *seen, 1)) return 0;
    *seen = cur;
    return 1;
}
static inline int ww_has_new_tex_faults(u64* seen) {
    u64 cur = __atomic_load_n(&g_ww.tex_dirty_seq, __ATOMIC_ACQUIRE);
    if (__builtin_expect(cur == *seen, 1)) return 0;
    *seen = cur;
    return 1;
}
static inline u64 ww_fault_count(void) { return __atomic_load_n(&g_ww.faults, __ATOMIC_RELAXED); }
static inline u64 ww_pages_armed(void) { return __atomic_load_n(&g_ww.pages_armed, __ATOMIC_RELAXED); }

#else  // non-Linux or non-x86-64: graceful fallback to hash-based verification

static inline int ww_opt_enabled(void) { return 0; }
static inline int ww_init(void) { return 0; }
static inline int ww_active(void) { return 0; }
static inline int ww_arm(u64 addr, u64 len) { (void)addr; (void)len; return -1; }
static inline int ww_arm_tex(u64 addr, u64 len) { (void)addr; (void)len; return -1; }
static inline void ww_unwatch(u64 addr, u64 len) { (void)addr; (void)len; }
static inline void ww_unwatch_tex(u64 addr, u64 len) { (void)addr; (void)len; }
static inline void ww_disarm_range(u64 addr, u64 end) { (void)addr; (void)end; }
static inline void ww_forget_range(u64 addr, u64 end) { (void)addr; (void)end; }
static inline int ww_range_dirty(u64 addr, u64 len) { (void)addr; (void)len; return 0; }
static inline int ww_page_dirty(u64 addr) { (void)addr; return 0; }
static inline u64 ww_dirty_seq(void) { return 0; }
static inline u64 ww_tex_dirty_seq(void) { return 0; }
static inline int ww_has_new_faults(u64* seen) { (void)seen; return 0; }
static inline int ww_has_new_tex_faults(u64* seen) { (void)seen; return 0; }
static inline u64 ww_fault_count(void) { return 0; }
static inline u64 ww_pages_armed(void) { return 0; }

#endif
