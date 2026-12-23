// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the renderer's private cache directly. Vulkan headers only, no device.
// cc -O2 -std=gnu11 -ffunction-sections -fdata-sections -Wl,--gc-sections tools/vram_invalidation_test.c -pthread -lm -o vram_invalidation_test
#include "../src/draw.c"
#undef NDEBUG
#include <assert.h>

PFN_vkGetSemaphoreCounterValue vkGetSemaphoreCounterValue; // D.tl stays null
PFN_vkCmdCopyBuffer vkCmdCopyBuffer;
PFN_vkCmdEndRendering vkCmdEndRendering;
PFN_vkCmdPipelineBarrier2 vkCmdPipelineBarrier2;

static int g_test_extra2_ok;
static u64 g_test_guest_lo, g_test_guest_hi;
static u32 g_test_copy_calls, g_test_end_rendering_calls, g_test_barrier_calls;

int d1vk_extra2_ok(void) { return g_test_extra2_ok; }

int d1_mem_valid(u64 addr, u64 len) {
    return g_test_guest_lo && addr >= g_test_guest_lo && len <= g_test_guest_hi - addr;
}

int d1_vk_guest_buffer(u64 addr, u64 len, VkBuffer* out_buf, u64* out_off) {
    if (!d1_mem_valid(addr, len)) return -1;
    *out_buf = (VkBuffer)(uintptr_t)0xCAFE0001u;
    *out_off = addr - g_test_guest_lo;
    return 0;
}

static void VKAPI_CALL spy_cmd_copy_buffer(VkCommandBuffer cb, VkBuffer src, VkBuffer dst,
                                           uint32_t count, const VkBufferCopy* regions) {
    (void)cb; (void)src; (void)dst; (void)count; (void)regions;
    assert(D.recording && !D.rendering);
    g_test_copy_calls++;
}

static void VKAPI_CALL spy_cmd_end_rendering(VkCommandBuffer cb) {
    (void)cb;
    g_test_end_rendering_calls++;
}

static void VKAPI_CALL spy_cmd_pipeline_barrier2(VkCommandBuffer cb, const VkDependencyInfo* dep) {
    (void)cb; (void)dep;
    g_test_barrier_calls++;
}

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

static void test_split_pend_and_flat(void) {
    // Verify split-mode pending DMA bloom uses all 65,536 bits, prunes completed DMAs
    // lock-free past MAX_DMA without sticking, and detects >16 MiB ranges.
    static DrawQ dummy_q;
    d1_split = &dummy_q;
    pend_clear();
    g_pend.next_seq = 0;
    g_pend.last_done = 0;
    D.dma_seq = 0;
    D.pend_done_pub = 0;
    atomic_store_explicit(&g_pend_done_seq, 0, memory_order_release);

    for (u64 i = 0; i < MAX_DMA + 4096; i++) {
        u64 addr = (1ull << 32) + (i * 0x10000ull);
        u64 seq = ++g_pend.next_seq;
        assert(pend_note(addr, addr + 4096, seq));
        if (i >= 32) {
            D.dma_seq = seq - 32;
            pend_publish_done();
        }
    }
    assert(g_pend.n <= 64);
    assert(d1_draw_ndma == g_pend.n);
    // Verify upper bloom words (bits[16..1023]) are reachable (regressed by >> 54 bug).
    int high_words = 0;
    for (int w = 16; w < 1024; w++) if (g_pend.bits[w]) high_words++;
    assert(high_words > 0);
    // Completed entry must not hit even before prune; active entry must hit.
    u64 old_addr = (1ull << 32);
    u64 live_addr = (1ull << 32) + ((MAX_DMA + 4095ull) * 0x10000ull);
    assert(!pend_hit(old_addr, 4096));
    assert(pend_hit(live_addr, 4096));
    // Large (>16 MiB) range must set g_pend.big and still hit past the first 16 MiB.
    u64 big_base = 8ull << 32;
    u64 big_seq = ++g_pend.next_seq;
    assert(pend_note(big_base, big_base + (32ull << 20), big_seq));
    assert(g_pend.big == 1);
    assert(pend_hit(big_base + (24ull << 20), 4096));

    // Verify chunk drop updates sh_vram_inv_hi and split_vram_restore_guest recovers the guest VA.
    D.sh_res_hi = 64;
    D.sh_vram_inv_hi = 0;
    D.vram_dev = 0x1000000000ull;
    D.vram_slab_size = 64ull << 20;
    D.vram_chunk_cap = 64;

    u64 cid = 512;
    u64 guest_base = cid << VRAM_CHUNK_SHIFT;
    VramChunk* c = vram_chunk_ht_insert(cid + 1, 0, 7);
    assert(c && g_vram_slot_guest[7] == guest_base);
    D.vram_chunk_entries++;
    D.vram_chunk_bytes += VRAM_CHUNK_SIZE;

    u32 v[4];
    u64 vram_bda = D.vram_dev + (7ull << VRAM_CHUNK_SHIFT) + 0x1200ull;
    v[0] = (u32)vram_bda;
    v[1] = (16u << 16) | (u32)((vram_bda >> 32) & 0x7fffu) | 0x8000u;
    v[2] = 64;
    v[3] = 0x00020007u;
    vram_cache_invalidate(guest_base, VRAM_CHUNK_SIZE);
    assert(D.sh_vram_inv_hi == 64);
    assert(split_vram_restore_guest(v) == guest_base + 0x1200ull);

    D.vram_dev = 0;
    D.vram_slab_size = 0;
    D.vram_chunk_cap = 0;
    d1_split = NULL;
}

static void reset_vram_env(u8* arena, size_t arena_sz, u32 chunk_cap, u64 span_bytes) {
    // Drain any existing state cleanly without affecting global invalidation accounting.
    while (g_vram_ncactive > 0)
        vram_chunk_drop(&g_vram_cht[g_vram_cactive[g_vram_ncactive - 1]], 0);
    vram_chunk_ht_rehash();
    while (g_vram_nprom > 0)
        vram_drop_entry(&g_vram_ht[g_vram_prom[g_vram_nprom - 1].ht_idx], 0);
    vram_ht_rehash();
    memset(g_vram_ccand, 0, sizeof g_vram_ccand);
    memset(g_vram_cand, 0, sizeof g_vram_cand);
    vram_cwarm_clear();
    vram_pend_clear();
    g_vram_ncretire = 0;
    g_vram_nretire = 0;
    while (g_vram_free) {
        VramSpan* nx = g_vram_free->next;
        free(g_vram_free);
        g_vram_free = nx;
    }
    u64 chunk_bytes = (u64)chunk_cap * VRAM_CHUNK_SIZE;
    g_vram_free = malloc(sizeof *g_vram_free);
    assert(g_vram_free);
    *g_vram_free = (VramSpan){chunk_bytes, span_bytes, NULL};
    D.vram_chunk_cap = chunk_cap;
    g_vram_ncfree = chunk_cap;
    for (u32 i = 0; i < chunk_cap; i++)
        g_vram_cfree[i] = (u16)(chunk_cap - 1 - i);
    D.vram_slab = (VkBuffer)(uintptr_t)0xBEEF0001u;
    D.vram_slab_size = chunk_bytes + span_bytes;
    D.cb = (VkCommandBuffer)(uintptr_t)0xBEEF0002u;
    D.buf_wr_stage = 0;
    D.buf_wr_access = 0;
    D.now = 1000000000ull;
    g_vram_budget_fid = 0;
    g_test_extra2_ok = 1;
    g_test_guest_lo = (u64)(uintptr_t)arena;
    g_test_guest_hi = g_test_guest_lo + arena_sz;
    g_test_copy_calls = 0;
    g_test_end_rendering_calls = 0;
    g_test_barrier_calls = 0;
    vkCmdCopyBuffer = spy_cmd_copy_buffer;
    vkCmdEndRendering = spy_cmd_end_rendering;
    vkCmdPipelineBarrier2 = spy_cmd_pipeline_barrier2;
}

static void teardown_vram_env(void) {
    while (g_vram_ncactive > 0)
        vram_chunk_drop(&g_vram_cht[g_vram_cactive[g_vram_ncactive - 1]], 0);
    vram_chunk_ht_rehash();
    while (g_vram_nprom > 0)
        vram_drop_entry(&g_vram_ht[g_vram_prom[g_vram_nprom - 1].ht_idx], 0);
    vram_ht_rehash();
    memset(g_vram_ccand, 0, sizeof g_vram_ccand);
    memset(g_vram_cand, 0, sizeof g_vram_cand);
    vram_cwarm_clear();
    vram_pend_clear();
    g_vram_ncretire = 0;
    g_vram_nretire = 0;
    while (g_vram_free) {
        VramSpan* nx = g_vram_free->next;
        free(g_vram_free);
        g_vram_free = nx;
    }
    D.recording = 0;
    D.rendering = 0;
    D.vram_chunk_cap = 0;
    D.vram_slab = VK_NULL_HANDLE;
    D.vram_slab_size = 0;
    D.cb = VK_NULL_HANDLE;
    g_test_extra2_ok = 0;
    g_test_guest_lo = 0;
    g_test_guest_hi = 0;
}

static void test_region_b_cooldown(void) {
    void* mem = NULL;
    const size_t arena_sz = 2u << 20;
    assert(posix_memalign(&mem, 256u << 10, arena_sz) == 0);
    memset(mem, 0xA5, arena_sz);
    reset_vram_env(mem, arena_sz, 32, 16ull << 20);
    D.recording = 1;
    D.rendering = 0;

    // 128 KiB dynamic VB (> 64 KiB chunk size -> Region B).
    const u64 dyn_base = (u64)(uintptr_t)mem;
    const u64 dyn_bytes = 128u << 10;
    u64 vva = 0; u16 idx = 0; int is_span = 0;

    // Frames 1..3: promotes on frame 3.
    for (u64 f = 1; f <= 3; f++) {
        atomic_store(&D.frame_id, f);
        int hit = vram_vb_lookup(dyn_base, dyn_bytes, &vva, &idx, &is_span);
        assert(hit == (f == 3));
    }
    assert(is_span == 1 && g_test_copy_calls == 1);
    assert(vram_ht_find(dyn_base, dyn_bytes) != NULL);

    // Frame 4: GPU write invalidates span -> strikes=1, cooldown=120 frames (until frame 124).
    atomic_store(&D.frame_id, 4);
    u64 inv_before = D.vram_inv_gpu;
    vram_cache_invalidate(dyn_base + 4096, 4096);
    assert(D.vram_inv_gpu == inv_before + 1);
    assert(vram_ht_find(dyn_base, dyn_bytes) == NULL);

    // Frames 5..123: must stay cooled down with ZERO re-promotions.
    for (u64 f = 5; f < 4 + VRAM_SPAN_COOLDOWN; f++) {
        atomic_store(&D.frame_id, f);
        assert(!vram_vb_lookup(dyn_base, dyn_bytes, &vva, &idx, &is_span));
    }
    assert(g_test_copy_calls == 1);

    // Frame 124 (hash) + Frame 125 (promote again with strikes=1 carried onto VramBuf).
    atomic_store(&D.frame_id, 4 + VRAM_SPAN_COOLDOWN);
    assert(!vram_vb_lookup(dyn_base, dyn_bytes, &vva, &idx, &is_span));
    atomic_store(&D.frame_id, 4 + VRAM_SPAN_COOLDOWN + 1);
    assert(vram_vb_lookup(dyn_base, dyn_bytes, &vva, &idx, &is_span) && is_span == 1);
    assert(g_test_copy_calls == 2);
    VramBuf* e = vram_ht_find(dyn_base, dyn_bytes);
    assert(e && e->strikes == 1);

    // Frame 126: second GPU write invalidation -> strikes=2, exponential cooldown = 240 frames!
    u64 f_inv2 = 4 + VRAM_SPAN_COOLDOWN + 2;
    atomic_store(&D.frame_id, f_inv2);
    vram_cache_invalidate(dyn_base + 8192, 4096);
    assert(vram_ht_find(dyn_base, dyn_bytes) == NULL);
    for (u64 f = f_inv2 + 1; f < f_inv2 + ((u64)VRAM_SPAN_COOLDOWN << 1); f++) {
        atomic_store(&D.frame_id, f);
        assert(!vram_vb_lookup(dyn_base, dyn_bytes, &vva, &idx, &is_span));
    }
    assert(g_test_copy_calls == 2);

    // Warming-candidate invalidation: a dynamic Region B span written BEFORE promoting is cooled immediately.
    const u64 warm_base = dyn_base + (256u << 10);
    const u64 warm_bytes = 128u << 10;
    u64 f_warm = 500;
    atomic_store(&D.frame_id, f_warm);
    assert(!vram_vb_lookup(warm_base, warm_bytes, &vva, &idx, &is_span));
    assert(g_vram_ncwarm == 1);
    vram_cache_invalidate(warm_base + 16384, 4096);
    assert(g_vram_ncwarm == 0);
    for (u64 f = f_warm + 1; f < f_warm + VRAM_SPAN_COOLDOWN; f++) {
        atomic_store(&D.frame_id, f);
        assert(!vram_vb_lookup(warm_base, warm_bytes, &vva, &idx, &is_span));
    }
    assert(g_test_copy_calls == 2);

    teardown_vram_env();
    free(mem);
}

static void test_deferred_promotion_no_midpass_end_rendering(void) {
    void* mem = NULL;
    const size_t arena_sz = 2u << 20;
    assert(posix_memalign(&mem, 256u << 10, arena_sz) == 0);
    memset(mem, 0x5A, arena_sz);
    reset_vram_env(mem, arena_sz, 32, 16ull << 20);
    D.recording = 1;
    D.rendering = 1;  // Active render pass!

    const u64 base = (u64)(uintptr_t)mem;
    const u64 chunk_ib = base + 0x200;               // 1 KiB IB in Region A chunk 0
    const u64 span_vb1 = base + (256u << 10);        // 128 KiB VB in Region B
    const u64 span_vb2 = base + (512u << 10);        // 96 KiB VB in Region B (invalidated before drain)
    const u64 span_vb3 = base + (768u << 10);        // 96 KiB VB in Region B (mutated before drain)
    VkBuffer ibuf = VK_NULL_HANDLE; u64 ioff = 0;
    u64 vva = 0; u16 idx = 0; int is_span = 0;

    // Warm all four across frames 1..3 while inside an active render pass.
    for (u64 f = 1; f <= 3; f++) {
        atomic_store(&D.frame_id, f);
        assert(!vram_ib_lookup(chunk_ib, 1024, &ibuf, &ioff));
        assert(!vram_vb_lookup(span_vb1, 128u << 10, &vva, &idx, &is_span));
        assert(!vram_vb_lookup(span_vb2, 96u << 10, &vva, &idx, &is_span));
        assert(!vram_vb_lookup(span_vb3, 96u << 10, &vva, &idx, &is_span));
    }
    // Must NEVER call end_rendering() or vkCmdCopyBuffer() mid-pass!
    assert(D.rendering == 1);
    assert(g_test_end_rendering_calls == 0);
    assert(g_test_copy_calls == 0);
    assert(g_vram_npend == 4);

    // Invalidate span_vb2 and silently mutate span_vb3 before the pass ends.
    vram_cache_invalidate(span_vb2 + 1024, 4096);
    assert(g_vram_npend == 3);
    ((u8*)(uintptr_t)span_vb3)[16] ^= 0xFF;

    // Pass ends naturally; prior buf_wr_stage is set to verify single coalesced pre-copy barrier.
    D.rendering = 0;
    D.buf_wr_stage = VK_PIPELINE_STAGE_2_COPY_BIT;
    D.buf_wr_access = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    vram_drain_pending_promotions();

    assert(g_vram_npend == 0);
    assert(g_test_end_rendering_calls == 0);
    assert(g_test_copy_calls == 2);     // chunk_ib + span_vb1 promoted; span_vb2 invalidated, span_vb3 mutated
    assert(g_test_barrier_calls == 1);  // ONE coalesced pre-copy barrier for both copies
    assert(D.buf_wr_stage & VK_PIPELINE_STAGE_2_COPY_BIT);

    // Frame 4: chunk_ib and span_vb1 hit immediately; span_vb2 and span_vb3 stay out of cache.
    atomic_store(&D.frame_id, 4);
    assert(vram_ib_lookup(chunk_ib, 1024, &ibuf, &ioff) && ibuf == D.vram_slab);
    assert(vram_vb_lookup(span_vb1, 128u << 10, &vva, &idx, &is_span) && is_span == 1);
    assert(!vram_ht_find(span_vb2, 96u << 10));
    assert(!vram_ht_find(span_vb3, 96u << 10));

    teardown_vram_env();
    free(mem);
}

static void test_static_ib_isolation(void) {
    void* mem = NULL;
    const size_t arena_sz = 2u << 20;
    assert(posix_memalign(&mem, 256u << 10, arena_sz) == 0);
    memset(mem, 0x3C, arena_sz);
    reset_vram_env(mem, arena_sz, 32, 16ull << 20);
    D.recording = 1;
    D.rendering = 0;

    // 1) Finer 64 KiB chunks isolate a static IB from a DMA write 64 KiB away
    //    (which previously collided in the same 256 KiB chunk).
    const u64 blk = (u64)(uintptr_t)mem;
    const u64 static_ib = blk + 0x100;             // 512 B IB in 64 KiB chunk 0
    const u64 adj_dma = blk + VRAM_CHUNK_SIZE + 0x1000;  // 4 KiB DMA in 64 KiB chunk 1
    VkBuffer ibuf = VK_NULL_HANDLE; u64 ioff = 0;

    for (u64 f = 1; f <= 3; f++) {
        atomic_store(&D.frame_id, f);
        int hit = vram_ib_lookup(static_ib, 512, &ibuf, &ioff);
        assert(hit == (f == 3));
    }
    assert(vram_chunk_ht_find((static_ib >> VRAM_CHUNK_SHIFT) + 1) != NULL);
    for (u64 f = 4; f <= 12; f++) {
        atomic_store(&D.frame_id, f);
        vram_cache_invalidate(adj_dma, 4096);
        assert(vram_ib_lookup(static_ib, 512, &ibuf, &ioff) && ibuf == D.vram_slab);
    }
    assert(vram_chunk_ht_find((static_ib >> VRAM_CHUNK_SHIFT) + 1) != NULL);

    // 2) Same 64 KiB chunk mixed static sub-mesh IB (< 4 KiB) + dynamic DMA write:
    //    when the 64 KiB chunk cools down, static sub-mesh IB isolates into Region B and hits!
    const u64 mixed_chunk = blk + (512u << 10);
    const u64 small_ib = mixed_chunk + 0x200;     // 512 B static IB (< old 4 KiB Region B floor)
    const u64 same_dma = mixed_chunk + 0x8000;    // 4 KiB dynamic DMA in the SAME 64 KiB chunk

    // Promote mixed_chunk into Region A, then invalidate it via same_dma -> chunk enters cooldown.
    for (u64 f = 20; f <= 22; f++) {
        atomic_store(&D.frame_id, f);
        int hit = vram_ib_lookup(small_ib, 512, &ibuf, &ioff);
        assert(hit == (f == 22));
    }
    atomic_store(&D.frame_id, 23);
    vram_cache_invalidate(same_dma, 4096);
    assert(vram_chunk_ht_find((mixed_chunk >> VRAM_CHUNK_SHIFT) + 1) == NULL);

    // Frames 24..26: even with repeated draws per frame and per-frame DMA to same_dma,
    // small_ib falls back from the cooled Region A chunk to Region B and promotes on frame 26!
    for (u64 f = 24; f <= 26; f++) {
        atomic_store(&D.frame_id, f);
        vram_cache_invalidate(same_dma, 4096);
        int h1 = vram_ib_lookup(small_ib, 512, &ibuf, &ioff);
        int h2 = vram_ib_lookup(small_ib, 512, &ibuf, &ioff);
        assert(h1 == (f == 26) && h2 == (f == 26));
    }
    assert(vram_ht_find(small_ib, 512) != NULL);

    // Ongoing DMA writes to same_dma must NOT invalidate small_ib in Region B!
    for (u64 f = 27; f <= 35; f++) {
        atomic_store(&D.frame_id, f);
        vram_cache_invalidate(same_dma, 4096);
        assert(vram_ib_lookup(small_ib, 512, &ibuf, &ioff) && ibuf == D.vram_slab);
    }
    // A write overlapping small_ib itself MUST invalidate it cleanly.
    atomic_store(&D.frame_id, 36);
    vram_cache_invalidate(small_ib, 512);
    assert(vram_ht_find(small_ib, 512) == NULL);

    teardown_vram_env();
    free(mem);
}

int main(void) {
    D.vram_ok = 1;
    test_union();
    test_random_union();
    test_large();
    test_producers();
    test_nested_spans();
    test_span_burst();
    test_split_pend_and_flat();
    test_region_b_cooldown();
    test_deferred_promotion_no_midpass_end_rendering();
    test_static_ib_isolation();
    assert(D.vram_invalidations == D.vram_inv_gpu + D.vram_inv_cpu + D.vram_inv_overflow + D.vram_inv_verify);
    puts("PASS: VB/IB CPU queue, exact overlap, overflow, retirement, cooldown, deferred promotion, and IB isolation");
}
