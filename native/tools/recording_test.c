// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic constant-engine writes and draw-time reads. No Vulkan device.
#include "../src/draw.c"
#undef NDEBUG
#include <assert.h>

PFN_vkGetSemaphoreCounterValue vkGetSemaphoreCounterValue;
PFN_vkWaitSemaphores vkWaitSemaphores;
u64 d1_tsc_freq(void) { return 0; }

static u8 guest[256], shadow[1024];

static u8* redirect(u64 addr) {
    u32 user[16] = {(u32)addr, (u32)(addr >> 32)};
    redirect_user_dumps(user, 3);
    u64 va = user[0] | ((u64)user[1] << 32);
    assert(va >= SHADOW_VA && va - SHADOW_VA < D.sh_off);
    return shadow + (va - SHADOW_VA);
}

static void check_snapshots(void) {
    u64 a = (u64)(uintptr_t)guest;
    D.sh_map = shadow;
    D.sh_end = sizeof shadow;
    memset(guest, 1, sizeof guest);
    dump_note(a, sizeof guest);
    u8* original = redirect(a + 64);
    assert(*original == 1 && redirect(a + 64) == original);
    memset(guest + 64, 2, 64);
    dump_note(a + 64, 64);
    dump_note(a + 192, 64);
    u8* changed = redirect(a + 64);
    assert(changed != original && *changed == 2 && *original == 1);
    assert(redirect(a + 128) == original + 64);
    assert(!g_didx_synced && g_didx_recent == 4);

    // A pending fill must appear in the next copy, leaving both prior ones intact.
    D.dma[0] = (typeof(D.dma[0])){.a = a + 68, .b = a + 72, .tl = 1,
                                  .fill = 1, .val = 0x03030303};
    D.ndma = 1;
    dma_note(&D.dma[0]);
    dump_note(a + 64, 64);
    u8* filled = redirect(a + 64);
    assert(filled[3] == 2 && filled[4] == 3 && filled[7] == 3 && filled[8] == 2);
    assert(original[4] == 1 && changed[4] == 2 && guest[68] == 2);
    assert(D.dump_copies == 3);
}

// Compare both accelerated queries with a reverse scan of the live FIFO.
static void check_range(u64 a, u64 end) {
    int newest = -1, overlap = 0;
    for (int j = 1; j <= g_ndumps; j++) {
        int k = (g_dump_head + NDUMPS - j) & (NDUMPS - 1);
        if (a >= g_dumps[k].b || end <= g_dumps[k].a) continue;
        overlap = 1;
        if (a >= g_dumps[k].a) { newest = k; break; }
    }
    assert(vram_range_has_dump(a, end) == overlap);
    assert(dump_find(a) == newest);
}

int main(void) {
    check_snapshots();
    const u64 base = 1ull << 30;
    for (int i = 0; i < NDUMPS; i++) dump_note(base + i * 16384, 64);
    didx_sync();
    // Cross-page overlap on the final byte, same-page miss, and an older
    // indexed hit after several unrelated writes.
    dump_note(base + 16384 - 1, 2);
    check_range(base + 4096, base + 16384);
    check_range(base + 4096, base + 16383);
    check_range(base + 4096, base + 8192);
    check_range(base + 16384, base + 16385);
    for (int j = 0; j < 16; j++) dump_note(base + j * 16, 8);
    check_range(base + 32 * 16384, base + 32 * 16384 + 1);
    check_range(base + 9, base + 10);

    // Defer indexing past a complete ring turnover, then query an evicted
    // record and a still-live record outside the recent probe window.
    for (int i = 0; i <= NDUMPS; i++) {
        u64 a = base + i * 4096;
        dump_note(a, 64);
        assert(dump_find(a) == (g_dump_head + NDUMPS - 1) % NDUMPS);
    }
    check_range(base, base + 1);
    check_range(base + 4096, base + 4097);

    unsigned seed = 1;
    for (int i = 0; i < 5 * NDUMPS; i++) {
        u64 a = base + rand_r(&seed) % (4096 * 4096);
        u64 n = 1 + rand_r(&seed) % 1024;
        dump_note(a, n);
        check_range(a + n - 1, a + n);
        check_range(a + n, a + n + 1);
        u64 q = base + rand_r(&seed) % (4096 * 4096);
        check_range(q, q + VRAM_CHUNK_SIZE);
    }
    // A dump too large to populate the page filter forces exact scans.
    dump_note(base, (16ull << 20) + 1);
    assert(g_dump_pbloom_full);
    assert(vram_range_has_dump(base + (16ull << 20), base + (17ull << 20)));
    puts("PASS: draw snapshots, deferred DMA, overlapping dumps and VRAM range checks");
}
