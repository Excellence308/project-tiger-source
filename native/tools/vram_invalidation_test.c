// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the renderer's private cache directly. Vulkan headers only, no device.
// cc -O2 -std=gnu11 -ffunction-sections -fdata-sections -Wl,--gc-sections tools/vram_invalidation_test.c -pthread -lm -o vram_invalidation_test
#include "../src/draw.c"
#undef NDEBUG
#include <assert.h>

PFN_vkGetSemaphoreCounterValue vkGetSemaphoreCounterValue; // D.tl stays null

static void add_chunk(u64 id) {
    static u16 slot;
    assert(vram_chunk_ht_insert(id + 1, 0, slot++));
    D.vram_chunk_entries++;
    D.vram_chunk_bytes += VRAM_CHUNK_SIZE;
}

static void add_span(u64 base, u64 bytes) {
    static u64 off;
    assert(vram_ht_insert_promoted(base, bytes, off, bytes, 0));
    off += bytes;
    D.vram_entries++;
    D.vram_bytes += bytes;
}

static void check_index(void) {
    assert(g_vram_used == g_vram_nprom && D.vram_entries == g_vram_used);
    u64 mx = 0, bytes = 0;
    for (u32 i = 0; i < g_vram_nprom; i++) {
        const VramProm* p = &g_vram_prom[i];
        assert(!i || g_vram_prom[i - 1].base <= p->base);
        if (p->end > mx) mx = p->end;
        assert(p->prefix_max_end == mx);
        VramBuf* e = vram_ht_find(p->base, p->end - p->base);
        assert(e && e == &g_vram_ht[p->ht_idx] && e->slab_off == p->slab_off);
        assert(vram_bloom_maybe(p->base, p->end - p->base));
        bytes += e->slab_size;
    }
    assert(bytes == D.vram_bytes);
}

static unsigned queries;
static VkResult VKAPI_CALL timeline(VkDevice dev, VkSemaphore tl, u64* done) {
    queries++;
    *done = 0;
    return VK_SUCCESS;
}

static void test_span_burst(void) {
    const u64 base = 1ull << 32, stride = 8192;
    const u32 removed = VRAM_HT_CAP / 4, total = removed + removed / 2;
    const u32 retired = g_vram_nretire;
    // Many overlapping writes used to move the entire surviving suffix
    // repeatedly. Cross the tombstone limit and verify the rebuilt slots.
    for (u32 i = 0; i < total; i++) add_span(base + i * stride, 4096);
    D.tl = (VkSemaphore)1;
    vkGetSemaphoreCounterValue = timeline;
    vram_cache_invalidate(base, removed * stride);
    assert(queries == 1 && g_vram_nretire == retired + removed);
    assert(!g_vram_tombs && g_vram_nprom == total - removed);
    for (u32 i = 0; i < total; i++)
        assert(!!vram_ht_find(base + i * stride, 4096) == (i >= removed));
    check_index();
    vram_cache_invalidate(base, total * stride);
    assert(queries == 2 && g_vram_nretire == retired + total);
    check_index();
    D.tl = VK_NULL_HANDLE;
    vkGetSemaphoreCounterValue = NULL;
}

static void test_nested_spans(void) {
    const u64 base = 2ull << 32;
    // Long spans interleaved with survivors, shared starts, and endpoints
    // exactly touching the invalidated half-open range.
    for (int i = 63; i >= 0; i--) {
        add_span(base + i * 4096, 4096);
        if (!(i % 3)) add_span(base + i * 4096, 128 * 4096);
    }
    check_index();
    vram_cache_invalidate(base + 32 * 4096, 4096);
    for (int i = 0; i < 64; i++) {
        assert(!!vram_ht_find(base + i * 4096, 4096) == (i != 32));
        if (!(i % 3)) assert(!!vram_ht_find(base + i * 4096, 128 * 4096) == (i > 32));
    }
    check_index();
    vram_ht_rehash();
    check_index();
    vram_cache_invalidate(base, 192 * 4096);
    check_index();
}

static void test_union(void) {
    const u64 base = 100 * VRAM_CHUNK_SIZE;
    d1_draw_note_cpu_write(base, 0);
    assert(!g_vram_ninv);
    // Reverse order, duplicates, a bridge, and a gap exactly one span wide.
    add_span(base + 4096, 4096);
    add_span(base + 8191, 4096);
    d1_draw_note_cpu_write(base + 8192, 1);
    d1_draw_note_cpu_write(base + 2048, 2048);
    for (u32 i = 0; i < VRAM_INV_CAP * 2; i++)
        d1_draw_note_cpu_write(base, 1024);
    d1_draw_note_cpu_write(base + 1024, 1024);
    assert(!g_vram_inv_all && g_vram_ninv == 2);
    vram_poll_cpu_invalidations();
    assert(vram_ht_find(base + 4096, 4096) && !vram_ht_find(base + 8191, 4096));
    assert(D.vram_cpu_ranges == 2 && D.vram_cpu_merged == VRAM_INV_CAP * 2 + 1);
    assert(D.vram_inv_cpu == 1 && !D.vram_cpu_overflows);

    // A full queue can still merge. A genuinely disjoint overflow must fail closed.
    for (u32 i = VRAM_INV_CAP; i > 0; i--) d1_draw_note_cpu_write(i * 2, 1);
    d1_draw_note_cpu_write(3, 1);
    assert(!g_vram_inv_all && g_vram_ninv == VRAM_INV_CAP - 1);
    d1_draw_note_cpu_write(2 * VRAM_INV_CAP + 2, 1);
    d1_draw_note_cpu_write(2 * VRAM_INV_CAP + 4, 1);
    assert(g_vram_inv_all);
    add_chunk(3);
    vram_poll_cpu_invalidations();
    assert(!g_vram_nprom && !g_vram_ncactive && !g_vram_inv_all && !g_vram_ninv);
    assert(D.vram_cpu_overflows == 1 && D.vram_inv_overflow == 2);
}

static void test_random_union(void) {
    unsigned seed = 1;
    for (int trial = 0; trial < 32; trial++) {
        u8 bytes[1024] = {0};
        for (int i = 0; i < 1024; i++) {
            u32 a = rand_r(&seed) % (sizeof bytes - 8);
            u32 n = 1 + rand_r(&seed) % 8;
            memset(bytes + a, 1, n);
            d1_draw_note_cpu_write(a, n);
            if (i % 64 == 63) {
                assert(!g_vram_inv_all);
                u8 queued[sizeof bytes] = {0};
                for (u32 j = 0; j < g_vram_ninv; j++) {
                    VramWrite w = g_vram_inv[j];
                    assert(w.a < w.b && w.b <= sizeof bytes);
                    assert(!j || g_vram_inv[j - 1].b < w.a);
                    memset(queued + w.a, 1, w.b - w.a);
                }
                assert(!memcmp(bytes, queued, sizeof bytes));
            }
        }
        vram_poll_cpu_invalidations();
    }
}

static void test_large(void) {
    const u64 c = VRAM_CHUNK_SIZE;
    u32 retired_chunks = g_vram_ncretire, retired_spans = g_vram_nretire;
    const u64 ids[] = {10, 9, 265, 100, 267, 266};
    for (u32 i = 0; i < sizeof ids / sizeof ids[0]; i++) add_chunk(ids[i]);
    add_span(10 * c - 4096, 4096);
    add_span(10 * c - 4096, 4097);
    add_span(267 * c, 4096);
    add_span(267 * c - 1, 4096);
    vram_chunk_note_cooldown(50, 0, 0);
    vram_chunk_note_cooldown(500, 0, 0);
    atomic_store(&D.frame_id, 42);
    // Adjacent small writes coalesce past the old whole-cache threshold.
    for (u64 i = 10; i < 267; i++) d1_draw_note_cpu_write(i * c, c);
    vram_poll_cpu_invalidations();
    assert(g_vram_ncactive == 2 && g_vram_nprom == 2);
    assert(vram_chunk_ht_find(10) && vram_chunk_ht_find(268));
    assert(vram_ht_find(10 * c - 4096, 4096) && vram_ht_find(267 * c, 4096));
    assert(D.vram_large_ranges == 1 && D.vram_large_chunks == 4);
    assert(g_vram_ccand[vram_chunk_cand_set(50)][0].last_frame == 42);
    assert(g_vram_ccand[vram_chunk_cand_set(500)][0].cool_until == VRAM_CHUNK_COOLDOWN);
    for (u32 i = 0; i < g_vram_ncactive; i++)
        assert(g_vram_cht[g_vram_cactive[i]].active_pos == i);
    // Nothing can be reused before the batch referencing these entries retires.
    assert(!g_vram_ncfree && g_vram_ncretire == retired_chunks + 4 && g_vram_nretire == retired_spans + 2);
    vram_cache_invalidate(1000 * c, 300 * c);
    assert(g_vram_ncactive == 2 && g_vram_nprom == 2);
    d1_draw_note_cpu_write(267 * c, UINT64_MAX);
    vram_poll_cpu_invalidations();
    assert(g_vram_ncactive == 1 && g_vram_nprom == 1);
    vram_cache_invalidate(10 * c - 1, 1);
    assert(!g_vram_ncactive && !g_vram_nprom);
    assert(D.vram_inv_gpu == 2);
}

static atomic_int finished;
static void* writer(void* arg) {
    u64 id = *(u64*)arg;
    for (u32 i = 0; i < 4096; i++)
        d1_draw_note_cpu_write(id * VRAM_CHUNK_SIZE + i, 1);
    atomic_fetch_add(&finished, 1);
    return NULL;
}

static void test_producers(void) {
    pthread_t threads[4];
    u64 ids[] = {1, 3, 5, 7};
    for (u64 i = 1; i <= 8; i++) add_chunk(i);
    u64 writes = D.vram_cpu_writes;
    for (int i = 0; i < 4; i++) assert(!pthread_create(&threads[i], NULL, writer, &ids[i]));
    while (atomic_load(&finished) != 4) vram_poll_cpu_invalidations();
    for (int i = 0; i < 4; i++) assert(!pthread_join(threads[i], NULL));
    vram_poll_cpu_invalidations();
    assert(D.vram_cpu_writes == writes + 4 * 4096 && D.vram_cpu_overflows == 1);
    assert(g_vram_ncactive == 4);
    for (u64 i = 1; i <= 8; i++) assert(!!vram_chunk_ht_find(i + 1) == !(i & 1));
}

int main(void) {
    D.vram_ok = 1;
    test_union();
    test_random_union();
    test_large();
    test_producers();
    test_nested_spans();
    test_span_burst();
    assert(D.vram_invalidations == D.vram_inv_gpu + D.vram_inv_cpu + D.vram_inv_overflow + D.vram_inv_verify);
    puts("PASS: VB/IB CPU queue, exact overlap, overflow, retirement and concurrent producers");
}
