// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the cross-platform static VB/IB VRAM cache and dirty-range invalidation directly.
// Vulkan headers only, no device required.
#ifdef NDEBUG
#error Build with assertions enabled
#endif
#include "../src/draw.c"
#include <assert.h>

#ifdef _WIN32
// Stubs for symbols referenced by win32.c when linked with --gc-sections on Windows.
const char* g_userdir = ".";
void d1_log(const char* fmt, ...) { (void)fmt; }
Module* d1_module_by_addr(u64 a) { (void)a; return NULL; }
void d1_crash_report(const char* w, u64 a, u64 b, u64 c, u64 d, u64 e, u64 f, int g) {
    (void)w; (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g;
}
int d1_guard_fault(u64 a, u64* b) { (void)a; (void)b; return 0; }
u64 d1_tsc_freq(void) { return 1; }
int d1n_close(int fd) { (void)fd; return -2; }
int d1n_is_net_fd(int fd) { (void)fd; return 0; }
long long d1n_send(int fd, const void* b, size_t n, int f) { (void)fd; (void)b; (void)n; (void)f; return -1; }
long long d1n_recv(int fd, void* b, size_t n, int f) { (void)fd; (void)b; (void)n; (void)f; return -1; }
#endif

PFN_vkGetSemaphoreCounterValue vkGetSemaphoreCounterValue;
PFN_vkCmdCopyBuffer vkCmdCopyBuffer;
PFN_vkCmdEndRendering vkCmdEndRendering;
PFN_vkCmdPipelineBarrier vkCmdPipelineBarrier;

static int g_test_extra2_ok;
static u64 g_test_guest_lo, g_test_guest_hi;
static u64 g_test_mirror_lo, g_test_mirror_hi;
static u32 g_test_copy_calls, g_test_end_rendering_calls, g_test_barrier_calls;

int d1vk_extra2_ok(void) { return g_test_extra2_ok; }
int d1vk_mirrored(u64 addr) { return g_test_mirror_hi > g_test_mirror_lo && addr >= g_test_mirror_lo && addr < g_test_mirror_hi; }

int d1_mem_valid(u64 addr, u64 len) {
    return g_test_guest_lo && addr >= g_test_guest_lo && len <= g_test_guest_hi - addr;
}

int d1_vk_guest_buffer(u64 addr, u64 len, VkBuffer* out_buf, u64* out_off) {
    if (!d1_mem_valid(addr, len) || d1vk_mirrored(addr)) return -1;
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

static void VKAPI_CALL spy_cmd_pipeline_barrier(VkCommandBuffer cb, VkPipelineStageFlags src,
                                                VkPipelineStageFlags dst, VkDependencyFlags dep,
                                                uint32_t mbc, const VkMemoryBarrier* mb,
                                                uint32_t bmc, const VkBufferMemoryBarrier* bm,
                                                uint32_t imc, const VkImageMemoryBarrier* im) {
    (void)cb; (void)src; (void)dst; (void)dep;
    (void)mbc; (void)mb; (void)bmc; (void)bm; (void)imc; (void)im;
    g_test_barrier_calls++;
}

typedef struct {
    void* raw;
    u8* ptr;
} AlignedBuf;

static AlignedBuf alloc_aligned(size_t align, size_t size) {
    void* raw = malloc(size + align);
    assert(raw);
    uintptr_t p = ((uintptr_t)raw + align - 1u) & ~(uintptr_t)(align - 1u);
    return (AlignedBuf){raw, (u8*)p};
}

static u32 xorshift32(u32* s) {
    u32 x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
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
    (void)dev; (void)tl;
    queries++;
    *done = 0;
    return VK_SUCCESS;
}

static void test_span_burst(void) {
    const u64 base = 1ull << 32, stride = 8192;
    const u32 removed = VRAM_HT_CAP / 4, total = removed + removed / 2;
    const u32 retired = g_vram_nretire;
    for (u32 i = 0; i < total; i++) add_span(base + i * stride, 4096);
    D.tl = (VkSemaphore)(uintptr_t)1;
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
    for (int i = 63; i >= 0; i--) {
        add_span(base + (u64)i * 4096, 4096);
        if (!(i % 3)) add_span(base + (u64)i * 4096, 128 * 4096);
    }
    check_index();
    vram_cache_invalidate(base + 32 * 4096, 4096);
    for (int i = 0; i < 64; i++) {
        assert(!!vram_ht_find(base + (u64)i * 4096, 4096) == (i != 32));
        if (!(i % 3)) assert(!!vram_ht_find(base + (u64)i * 4096, 128 * 4096) == (i > 32));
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

    // Full queue can still merge; disjoint overflow must fail closed.
    for (u32 i = VRAM_INV_CAP; i > 0; i--) d1_draw_note_cpu_write((u64)i * 2, 1);
    d1_draw_note_cpu_write(3, 1);
    assert(!g_vram_inv_all && g_vram_ninv == VRAM_INV_CAP - 1);
    d1_draw_note_cpu_write(2ull * VRAM_INV_CAP + 2, 1);
    d1_draw_note_cpu_write(2ull * VRAM_INV_CAP + 4, 1);
    assert(g_vram_inv_all);
    add_chunk(3);
    vram_poll_cpu_invalidations();
    assert(!g_vram_nprom && !g_vram_ncactive && !g_vram_inv_all && !g_vram_ninv);
    assert(D.vram_cpu_overflows == 1 && D.vram_inv_overflow == 2);
}

static void test_gpu_drop_queue(void) {
    const u64 base = 200 * VRAM_CHUNK_SIZE;
    add_span(base + 4096, 4096);
    add_span(base + 16384, 4096);
    u64 gpu_before = D.vram_inv_gpu;
    // Coalesced GPU writes through the leaf-locked d1_draw_note_gpu_write queue.
    d1_draw_note_gpu_write(base + 4096, 2048);
    d1_draw_note_gpu_write(base + 6144, 2048);
    assert(!g_vram_ginv_all && g_vram_nginv == 1);
    vram_poll_cpu_invalidations();
    assert(!vram_ht_find(base + 4096, 4096) && vram_ht_find(base + 16384, 4096));
    assert(D.vram_inv_gpu == gpu_before + 1);

    // Disjoint overflow on GPU drop queue fails closed and clears all surviving entries.
    u64 ovf_before = D.vram_inv_overflow;
    u32 live_before = g_vram_ncactive + g_vram_nprom;
    assert(live_before >= 1);
    for (u32 i = 0; i <= VRAM_INV_CAP; i++)
        d1_draw_note_gpu_write(base + (u64)(i + 1) * 8192, 1);
    assert(g_vram_ginv_all);
    vram_poll_cpu_invalidations();
    assert(!g_vram_nprom && !g_vram_ncactive && !g_vram_ginv_all && !g_vram_nginv);
    assert(D.vram_inv_overflow == ovf_before + live_before);
}

static void test_random_union(void) {
    u32 seed = 1;
    for (int trial = 0; trial < 32; trial++) {
        u8 bytes[1024] = {0};
        for (int i = 0; i < 1024; i++) {
            u32 a = xorshift32(&seed) % (sizeof bytes - 8);
            u32 n = 1 + xorshift32(&seed) % 8;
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
    assert(!g_vram_ncfree && g_vram_ncretire == retired_chunks + 4 && g_vram_nretire == retired_spans + 2);
    vram_cache_invalidate(1000 * c, 300 * c);
    assert(g_vram_ncactive == 2 && g_vram_nprom == 2);
    d1_draw_note_cpu_write(267 * c, UINT64_MAX);
    vram_poll_cpu_invalidations();
    assert(g_vram_ncactive == 1 && g_vram_nprom == 1);
    u64 gpu_before = D.vram_inv_gpu;
    vram_cache_invalidate(10 * c - 1, 1);
    assert(!g_vram_ncactive && !g_vram_nprom);
    assert(D.vram_inv_gpu == gpu_before + 2);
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

static void reset_vram_env(u8* arena, size_t arena_sz, u32 chunk_cap, u64 span_bytes) {
    while (g_vram_ncactive > 0)
        vram_chunk_drop(&g_vram_cht[g_vram_cactive[g_vram_ncactive - 1]], 0);
    vram_chunk_ht_rehash();
    while (g_vram_nprom > 0)
        vram_drop_entry(&g_vram_ht[g_vram_prom[g_vram_nprom - 1].ht_idx], 0);
    vram_ht_rehash();
    memset(g_vram_ccand, 0, sizeof g_vram_ccand);
    memset(g_vram_cand, 0, sizeof g_vram_cand);
    vram_cwarm_clear();
    vram_cooldown_clear();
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
    D.bar_tail = 0;
    D.vram_wr_pend = 0;
    D.now = 1000000000ull;
    D.tl_val = 0;
    D.retired_tl = 0;
    g_vram_budget_fid = 0;
    g_vram_ib_chunk.c = NULL;
    g_test_extra2_ok = 1;
    g_test_guest_lo = (u64)(uintptr_t)arena;
    g_test_guest_hi = g_test_guest_lo + arena_sz;
    g_test_mirror_lo = g_test_mirror_hi = 0;
    g_test_copy_calls = 0;
    g_test_end_rendering_calls = 0;
    g_test_barrier_calls = 0;
    vkCmdCopyBuffer = spy_cmd_copy_buffer;
    vkCmdEndRendering = spy_cmd_end_rendering;
    vkCmdPipelineBarrier = spy_cmd_pipeline_barrier;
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
    vram_cooldown_clear();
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
    D.vram_wr_pend = 0;
    g_test_extra2_ok = 0;
    g_test_guest_lo = 0;
    g_test_guest_hi = 0;
    g_test_mirror_lo = g_test_mirror_hi = 0;
}

static void test_split_vram_restore(void) {
    const size_t arena_sz = 2u << 20;
    AlignedBuf mem = alloc_aligned(256u << 10, arena_sz);
    memset(mem.ptr, 0x5A, arena_sz);
    reset_vram_env(mem.ptr, arena_sz, 64, 16ull << 20);
    D.recording = 1;
    D.rendering = 0;

    static u8 sh_backing[SLOT_SHADOW];
    memset(sh_backing, 0, sizeof sh_backing);
    D.sh_map = sh_backing;
    D.sh_from = 0;
    D.sh_res_hi = 0;
    D.sh_vram_inv_hi = 0;
    D.sh_rec_from = D.sh_rec_off = SLOT_SHADOW - REC_SHADOW;
    D.sh_rec_end = SLOT_SHADOW;

    static DrawQ dummy_q;
    d1_split = &dummy_q;

    // Promote one Region A chunk (64 KiB) and verify split_resolve_flat rewrites in place,
    // then invalidating it updates sh_vram_inv_hi and re-resolves into recorder tail space.
    const u64 guest_vb = (u64)(uintptr_t)mem.ptr + 0x1200ull;
    u64 vva = 0;
    for (u64 f = 1; f <= 3; f++) {
        atomic_store(&D.frame_id, f);
        assert(vram_vb_lookup(guest_vb, 1024, &vva) == (f == 3));
    }
    assert(vva >= VRAM_CACHE_VA && vva < VRAM_CACHE_VA + D.vram_slab_size);

    ShaderEnt se = {0};
    se.flat_dwords = 16;
    se.nvsh = 1;
    se.vsh[0] = 0;
    u32* blk = (u32*)(D.sh_map + 64);
    blk[0] = (u32)guest_vb;
    blk[1] = (16u << 16) | (u32)((guest_vb >> 32) & 0xffffu);
    blk[2] = 64;
    blk[3] = 0x00020007u;

    u64 ga = SHADOW_VA + 64;
    u64 resolved = split_resolve_flat(&se, ga);
    assert(resolved == ga && D.sh_res_hi == 128);
    u64 rewritten = (u64)blk[0] | ((u64)(blk[1] & 0xffffu) << 32);
    assert(rewritten == vva);
    assert(split_vram_restore_guest(blk) == guest_vb);

    // Same-batch reuse with no invalidation returns original ga without touching recorder tail.
    assert(split_resolve_flat(&se, ga) == ga && D.sh_rec_off == SLOT_SHADOW - REC_SHADOW);

    // Invalidate chunk -> sh_vram_inv_hi advances; reusing ga copies to recorder tail and restores guest VA!
    vram_cache_invalidate((u64)(uintptr_t)mem.ptr, VRAM_CHUNK_SIZE);
    assert(D.sh_vram_inv_hi == 128);
    u64 reresolved = split_resolve_flat(&se, ga);
    assert(reresolved == SHADOW_VA + (SLOT_SHADOW - REC_SHADOW));
    const u32* tail_blk = (const u32*)(D.sh_map + (reresolved - SHADOW_VA));
    u64 restored = (u64)tail_blk[0] | ((u64)(tail_blk[1] & 0xffffu) << 32);
    assert(restored == guest_vb);

    D.sh_map = NULL;
    d1_split = NULL;
    teardown_vram_env();
    free(mem.raw);
}

static void test_region_b_cooldown(void) {
    const size_t arena_sz = 2u << 20;
    AlignedBuf mem = alloc_aligned(256u << 10, arena_sz);
    memset(mem.ptr, 0xA5, arena_sz);
    reset_vram_env(mem.ptr, arena_sz, 32, 16ull << 20);
    D.recording = 1;
    D.rendering = 0;

    // 128 KiB dynamic VB (> 64 KiB chunk size -> Region B).
    const u64 dyn_base = (u64)(uintptr_t)mem.ptr;
    const u64 dyn_bytes = 128u << 10;
    u64 vva = 0;

    for (u64 f = 1; f <= 3; f++) {
        atomic_store(&D.frame_id, f);
        int hit = vram_vb_lookup(dyn_base, dyn_bytes, &vva);
        assert(hit == (f == 3));
    }
    assert(g_test_copy_calls == 1 && D.vram_wr_pend == 1);
    assert(vram_ht_find(dyn_base, dyn_bytes) != NULL);

    // Frame 4: GPU write invalidates span -> strikes=1, cooldown=120 frames (until frame 124).
    atomic_store(&D.frame_id, 4);
    u64 inv_before = D.vram_inv_gpu;
    vram_cache_invalidate(dyn_base + 4096, 4096);
    assert(D.vram_inv_gpu == inv_before + 1);
    assert(vram_ht_find(dyn_base, dyn_bytes) == NULL);

    for (u64 f = 5; f < 4 + VRAM_SPAN_COOLDOWN; f++) {
        atomic_store(&D.frame_id, f);
        assert(!vram_vb_lookup(dyn_base, dyn_bytes, &vva));
    }
    assert(g_test_copy_calls == 1);

    // Frame 124 (hash) + Frame 125 (re-promote with strikes=1 carried onto VramBuf).
    atomic_store(&D.frame_id, 4 + VRAM_SPAN_COOLDOWN);
    assert(!vram_vb_lookup(dyn_base, dyn_bytes, &vva));
    atomic_store(&D.frame_id, 4 + VRAM_SPAN_COOLDOWN + 1);
    assert(vram_vb_lookup(dyn_base, dyn_bytes, &vva));
    assert(g_test_copy_calls == 2);

    // 2nd invalidation doubles cooldown to 240 frames.
    u64 f2 = 4 + VRAM_SPAN_COOLDOWN + 2;
    atomic_store(&D.frame_id, f2);
    vram_cache_invalidate(dyn_base + 8192, 4096);
    for (u64 f = f2 + 1; f < f2 + VRAM_SPAN_COOLDOWN * 2; f++) {
        atomic_store(&D.frame_id, f);
        assert(!vram_vb_lookup(dyn_base, dyn_bytes, &vva));
    }
    assert(g_test_copy_calls == 2);

    teardown_vram_env();
    free(mem.raw);
}

static void test_deferred_midpass_promotion(void) {
    const size_t arena_sz = 2u << 20;
    AlignedBuf mem = alloc_aligned(256u << 10, arena_sz);
    memset(mem.ptr, 0x5A, arena_sz);
    reset_vram_env(mem.ptr, arena_sz, 32, 16ull << 20);
    D.recording = 1;
    D.rendering = 1;  // active render pass

    const u64 chunk_a = (u64)(uintptr_t)mem.ptr;
    const u64 chunk_b = chunk_a + VRAM_CHUNK_SIZE;
    VkBuffer ibuf = VK_NULL_HANDLE; u64 ioff = 0;

    // 3 frames inside an active render pass: MUST defer to g_vram_pend with ZERO pass breaks.
    for (u64 f = 1; f <= 3; f++) {
        atomic_store(&D.frame_id, f);
        assert(!vram_ib_lookup(chunk_a + 0x100, 512, &ibuf, &ioff));
        assert(!vram_ib_lookup(chunk_b + 0x100, 512, &ibuf, &ioff));
    }
    assert(g_test_end_rendering_calls == 0);
    assert(g_test_copy_calls == 0);
    assert(g_vram_npend == 2);

    // Invalidate chunk_b while still queued: must drop chunk_b from g_vram_pend.
    atomic_store(&D.frame_id, 3);
    vram_cache_invalidate(chunk_b + 0x100, 512);
    assert(g_vram_npend == 1);

    // End pass and drain pending promotions: chunk_a copies once with 1 pre-barrier, chunk_b skipped.
    D.rendering = 0;
    D.bar_tail = 0;
    vram_drain_pending_promotions();
    assert(g_vram_npend == 0);
    assert(g_test_copy_calls == 1 && g_test_barrier_calls == 1 && D.vram_wr_pend == 1);
    assert(g_test_end_rendering_calls == 0);
    assert(vram_ib_lookup(chunk_a + 0x100, 512, &ibuf, &ioff) && ibuf == D.vram_slab);
    assert(!vram_ib_lookup(chunk_b + 0x100, 512, &ibuf, &ioff));

    teardown_vram_env();
    free(mem.raw);
}

static void test_mixed_chunk_region_b_fallback(void) {
    const size_t arena_sz = 2u << 20;
    AlignedBuf mem = alloc_aligned(256u << 10, arena_sz);
    memset(mem.ptr, 0x3C, arena_sz);
    reset_vram_env(mem.ptr, arena_sz, 32, 16ull << 20);
    D.recording = 1;
    D.rendering = 0;

    const u64 blk = (u64)(uintptr_t)mem.ptr;
    const u64 static_ib = blk + 0x100;
    const u64 adj_dma = blk + VRAM_CHUNK_SIZE;
    VkBuffer ibuf = VK_NULL_HANDLE; u64 ioff = 0;

    // 1) Adjacent chunk DMA must NOT invalidate static_ib's chunk.
    for (u64 f = 1; f <= 3; f++) {
        atomic_store(&D.frame_id, f);
        assert(vram_ib_lookup(static_ib, 512, &ibuf, &ioff) == (f == 3));
    }
    for (u64 f = 4; f <= 10; f++) {
        atomic_store(&D.frame_id, f);
        vram_cache_invalidate(adj_dma, 4096);
        assert(vram_ib_lookup(static_ib, 512, &ibuf, &ioff) && ibuf == D.vram_slab);
    }
    assert(vram_chunk_ht_find((static_ib >> VRAM_CHUNK_SHIFT) + 1) != NULL);

    // 2) Same-chunk dynamic DMA cools Region A; static sub-mesh IB isolates into Region B and hits.
    const u64 mixed_chunk = blk + (512u << 10);
    const u64 small_ib = mixed_chunk + 0x200;
    const u64 same_dma = mixed_chunk + 0x8000;

    for (u64 f = 20; f <= 22; f++) {
        atomic_store(&D.frame_id, f);
        assert(vram_ib_lookup(small_ib, 512, &ibuf, &ioff) == (f == 22));
    }
    atomic_store(&D.frame_id, 23);
    vram_cache_invalidate(same_dma, 4096);
    assert(vram_chunk_ht_find((mixed_chunk >> VRAM_CHUNK_SHIFT) + 1) == NULL);

    for (u64 f = 24; f <= 26; f++) {
        atomic_store(&D.frame_id, f);
        vram_cache_invalidate(same_dma, 4096);
        int h1 = vram_ib_lookup(small_ib, 512, &ibuf, &ioff);
        int h2 = vram_ib_lookup(small_ib, 512, &ibuf, &ioff);
        assert(h1 == (f == 26) && h2 == (f == 26));
    }
    assert(vram_ht_find(small_ib, 512) != NULL);

    for (u64 f = 27; f <= 35; f++) {
        atomic_store(&D.frame_id, f);
        vram_cache_invalidate(same_dma, 4096);
        assert(vram_ib_lookup(small_ib, 512, &ibuf, &ioff) && ibuf == D.vram_slab);
    }
    atomic_store(&D.frame_id, 36);
    vram_cache_invalidate(small_ib, 512);
    assert(vram_ht_find(small_ib, 512) == NULL);

    teardown_vram_env();
    free(mem.raw);
}

static void test_cooldown_eviction_protection(void) {
    const size_t arena_sz = 16u << 20;
    AlignedBuf mem = alloc_aligned(256u << 10, arena_sz);
    memset(mem.ptr, 0x7E, arena_sz);
    reset_vram_env(mem.ptr, arena_sz, 64, 32ull << 20);
    D.recording = 1;
    D.rendering = 0;

    const u64 base = (u64)(uintptr_t)mem.ptr;
    const u64 dyn_span = base;
    const u64 span_sz = 128u << 10;
    u64 vva = 0;

    for (u64 f = 1; f <= 3; f++) {
        atomic_store(&D.frame_id, f);
        assert(vram_vb_lookup(dyn_span, span_sz, &vva) == (f == 3));
    }
    assert(g_test_copy_calls == 1);
    atomic_store(&D.frame_id, 4);
    vram_cache_invalidate(dyn_span, 4096);
    assert(vram_ht_find(dyn_span, span_sz) == NULL);

    u32 target_set = vram_cand_set(dyn_span, span_sz);
    u64 colliders[8];
    int ncoll = 0;
    for (u64 off = 256u << 10; off + span_sz <= arena_sz && ncoll < 8; off += 256) {
        if (vram_cand_set(base + off, span_sz) == target_set)
            colliders[ncoll++] = base + off;
    }
    assert(ncoll >= 4);

    for (u64 f = 5; f <= 50; f++) {
        atomic_store(&D.frame_id, f);
        for (int i = 0; i < ncoll; i++)
            (void)vram_vb_lookup(colliders[i], span_sz, &vva);
        assert(!vram_vb_lookup(dyn_span, span_sz, &vva));
    }
    assert(g_test_copy_calls == 1);

    const u64 dyn_chunk = base + (4u << 20);
    VkBuffer ibuf = VK_NULL_HANDLE; u64 ioff = 0;
    for (u64 f = 60; f <= 62; f++) {
        atomic_store(&D.frame_id, f);
        assert(vram_ib_lookup(dyn_chunk + 0x100, 512, &ibuf, &ioff) == (f == 62));
    }
    u32 copies_after_chunk = g_test_copy_calls;
    atomic_store(&D.frame_id, 63);
    vram_cache_invalidate(dyn_chunk + 0x100, 512);
    assert(vram_chunk_ht_find((dyn_chunk >> VRAM_CHUNK_SHIFT) + 1) == NULL);

    u64 chunk_id = dyn_chunk >> VRAM_CHUNK_SHIFT;
    u32 cset = vram_chunk_cand_set(chunk_id + 1);
    u64 ccoll[8];
    int nccoll = 0;
    for (u64 id = chunk_id + 1; id < chunk_id + 65536 && nccoll < 8; id++) {
        if (vram_chunk_cand_set(id + 1) == cset) ccoll[nccoll++] = id;
    }
    assert(nccoll >= 4);
    for (u64 f = 64; f <= 90; f++) {
        atomic_store(&D.frame_id, f);
        for (int i = 0; i < nccoll; i++)
            (void)vram_chunk_lookup_or_promote(ccoll[i], NULL);
        int cooled = 0;
        assert(vram_chunk_lookup_or_promote(chunk_id, &cooled) == NULL);
        assert(cooled == 1);
    }
    assert(g_test_copy_calls == copies_after_chunk);

    teardown_vram_env();
    free(mem.raw);
}

static void test_dynamic_dma_page_cooldown_vs_bubble_load(void) {
    const size_t arena_sz = 4u << 20;
    AlignedBuf mem = alloc_aligned(256u << 10, arena_sz);
    memset(mem.ptr, 0x33, arena_sz);
    reset_vram_env(mem.ptr, arena_sz, 32, 16ull << 20);
    D.recording = 1;
    D.rendering = 0;

    const u64 base = (u64)(uintptr_t)mem.ptr;
    u64 vva = 0;
    VkBuffer ibuf = VK_NULL_HANDLE; u64 ioff = 0;

    // 1) One-time DMA bubble reload must NOT trigger page-level cooldown.
    const u64 bubble_pg = base;
    const u64 old_vb = bubble_pg;
    const u64 new_vb = bubble_pg + 4096;
    for (u64 f = 1; f <= 3; f++) {
        atomic_store(&D.frame_id, f);
        assert(vram_vb_lookup(old_vb, 96u << 10, &vva) == (f == 3));
    }
    atomic_store(&D.frame_id, 4);
    vram_cache_invalidate(bubble_pg, 128u << 10);
    assert(vram_ht_find(old_vb, 96u << 10) == NULL);
    for (u64 f = 5; f <= 7; f++) {
        atomic_store(&D.frame_id, f);
        assert(vram_vb_lookup(new_vb, 96u << 10, &vva) == (f == 7));
    }
    assert(vram_ht_find(new_vb, 96u << 10) != NULL);

    // 2) Repeated GPU writes to shifting sub-allocations activate 16 KiB page cooldown
    //    while an isolated static IB in another 16 KiB sub-page of the same 64 KiB chunk hits.
    const u64 pool_chunk = base + (1u << 20);
    const u64 static_ib = pool_chunk + 0x8200;

    atomic_store(&D.frame_id, 20);
    vram_chunk_note_cooldown((pool_chunk >> VRAM_CHUNK_SHIFT) + 1, 20, 4);

    for (u32 strike = 0; strike < VRAM_PCOOL_THRESHOLD; strike++) {
        u64 f = 21 + strike * 2;
        u64 sub_addr = pool_chunk + (u64)strike * 1024;
        atomic_store(&D.frame_id, f);
        assert(!vram_vb_lookup(sub_addr, 512, &vva));
        vram_cache_invalidate(sub_addr, 512);
    }
    u32 copies_before = g_test_copy_calls;

    for (u64 f = 30; f <= 40; f++) {
        atomic_store(&D.frame_id, f);
        vram_cache_invalidate(pool_chunk + 0x400, 512);
        u64 fresh = pool_chunk + 0x1000 + (f - 30) * 128;
        assert(!vram_vb_lookup(fresh, 128, &vva));
    }
    assert(g_test_copy_calls == copies_before);

    for (u64 f = 41; f <= 43; f++) {
        atomic_store(&D.frame_id, f);
        vram_cache_invalidate(pool_chunk + 0x400, 512);
        assert(vram_ib_lookup(static_ib, 512, &ibuf, &ioff) == (f == 43));
    }
    assert(vram_ht_find(static_ib, 512) != NULL);

    u64 f_rec = 43 + VRAM_SPAN_COOLDOWN;
    const u64 recovered = pool_chunk + 0x2000;
    for (u64 f = f_rec; f <= f_rec + 2; f++) {
        atomic_store(&D.frame_id, f);
        assert(vram_vb_lookup(recovered, 512, &vva) == (f == f_rec + 2));
    }
    assert(vram_ht_find(recovered, 512) != NULL);

    teardown_vram_env();
    free(mem.raw);
}

static void test_bulk_invalidation_batching(void) {
    const size_t arena_sz = 16u << 20;
    AlignedBuf mem = alloc_aligned(256u << 10, arena_sz);
    memset(mem.ptr, 0xCC, arena_sz);
    reset_vram_env(mem.ptr, arena_sz, 32, 32ull << 20);
    D.recording = 1;
    D.rendering = 0;

    static DrawQ dummy_q;
    d1_split = &dummy_q;
    D.sh_res_hi = 1234;
    D.sh_vram_inv_hi = 0;
    D.tl = (VkSemaphore)(uintptr_t)1;
    D.tl_val = 10;
    queries = 0;
    vkGetSemaphoreCounterValue = timeline;

    const u64 base = (u64)(uintptr_t)mem.ptr;
    for (u32 i = 0; i < 16; i++) {
        u64 cid = (base >> VRAM_CHUNK_SHIFT) + i;
        u16 slot = g_vram_cfree[--g_vram_ncfree];
        VramChunk* c = vram_chunk_ht_insert(cid + 1, 0, slot);
        assert(c);
        c->last_tl = 0;
        D.vram_chunk_entries++;
        D.vram_chunk_bytes += VRAM_CHUNK_SIZE;
    }
    for (u32 i = 0; i < 512; i++) {
        u64 off = 0, sz = 0;
        assert(vram_slab_alloc(4096, &off, &sz) == 0);
        VramBuf* e = vram_ht_insert_promoted(base + (2u << 20) + (u64)i * 8192, 4096, off, sz, 0);
        assert(e);
        e->last_tl = 0;
        D.vram_entries++;
        D.vram_bytes += sz;
    }

    u64 sig_before = atomic_load(&g_signals);
    u64 gen_before = g_vram_gen;

    vram_cache_invalidate(base, 8u << 20);

    assert(g_vram_ncactive == 0 && g_vram_nprom == 0);
    assert(queries == 1);
    assert(atomic_load(&g_signals) == sig_before + 1);
    assert(g_vram_gen == gen_before + 1);
    assert(D.sh_vram_inv_hi == 1234);
    assert(g_vram_free && g_vram_free->next == NULL);
    assert(g_vram_free->off == 32ull * VRAM_CHUNK_SIZE && g_vram_free->size == (32ull << 20));
    assert(g_vram_ncfree == 32);

    D.tl = VK_NULL_HANDLE;
    vkGetSemaphoreCounterValue = NULL;
    d1_split = NULL;
    teardown_vram_env();
    free(mem.raw);
}

static void test_slot_cap_eviction_and_u16_indices(void) {
    assert(VRAM_HT_CAP == 32768u && VRAM_PROM_CAP == 16384u);
    assert(VRAM_CAND_CAP == 16384u && VRAM_PCOOL_THRESHOLD == 2u);
    assert((u32)(u16)(VRAM_HT_CAP - 1u) == VRAM_HT_CAP - 1u);

    const u64 stride = 1024ull;
    const size_t arena_sz = (size_t)(VRAM_PROM_CAP + 64u) * (size_t)stride;
    AlignedBuf mem = alloc_aligned(256u << 10, arena_sz);
    memset(mem.ptr, 0x42, arena_sz);
    reset_vram_env(mem.ptr, arena_sz, 32, 128ull << 20);
    D.recording = 1;
    D.rendering = 0;
    D.tl_val = 10;

    const u64 base = (u64)(uintptr_t)mem.ptr;
    u32 high_idx_seen = 0;
    for (u32 i = 0; i < VRAM_PROM_CAP; i++) {
        u64 addr = base + (u64)i * stride;
        u64 off = 0, sz = 0;
        assert(vram_slab_alloc(512, &off, &sz) == 0);
        VramBuf* e = vram_ht_insert_promoted(addr, 512, off, sz, vram_buf_hash((const u8*)(uintptr_t)addr, 512));
        assert(e);
        e->last_tl = 0;
        e->last_used = D.now;
        D.vram_entries++;
        D.vram_bytes += sz;
        u32 ht_idx = (u32)(e - g_vram_ht);
        assert(ht_idx < VRAM_HT_CAP && (u32)(u16)ht_idx == ht_idx);
        if (ht_idx >= 16384u) high_idx_seen++;
    }
    assert(g_vram_used == VRAM_PROM_CAP && g_vram_nprom == VRAM_PROM_CAP && high_idx_seen > 0);

    // 1) All spans fresh (< 250 ms): must refuse to thrash.
    u64 new_base = base + (u64)VRAM_PROM_CAP * stride;
    u64 new_h = vram_buf_hash((const u8*)(uintptr_t)new_base, 512);
    u64 ev_before = D.vram_evictions;
    assert(vram_span_promote_now(new_base, 512, new_h, NULL, 0, 10, 0, NULL) == NULL);
    assert(D.vram_evictions == ev_before && g_vram_used == VRAM_PROM_CAP);

    // 2) Advance 300 ms (>= 250 ms young fallback): slot-cap eviction succeeds.
    D.now += 300000000ull;
    VramBuf* p1 = vram_span_promote_now(new_base, 512, new_h, NULL, 0, 11, 0, NULL);
    assert(p1 && vram_ht_find(new_base, 512) == p1);
    assert(D.vram_evictions == ev_before + 1);
    assert(g_vram_used == VRAM_PROM_CAP && g_vram_nprom == VRAM_PROM_CAP);
    p1->last_tl = 0;

    // 3) Advance 2 s (>= 1 s stale), refresh 32 hot spans, promote 32 more via deferred drain.
    D.now += 2000000000ull;
    u8 was_hot[32] = {0};
    u32 hot_alive = 0;
    for (u32 i = 0; i < 32; i++) {
        VramBuf* h = vram_ht_find(base + (u64)i * stride, 512);
        if (h) { h->last_used = D.now; was_hot[i] = 1; hot_alive++; }
    }
    assert(hot_alive >= 31);
    D.rendering = 1;
    for (u32 i = 1; i <= 32; i++) {
        u64 addr = base + (u64)(VRAM_PROM_CAP + i) * stride;
        u64 h = vram_buf_hash((const u8*)(uintptr_t)addr, 512);
        vram_pend_enqueue(addr, 512, h, 0, 0);
    }
    D.rendering = 0;
    atomic_store(&D.frame_id, 12);
    vram_drain_pending_promotions();
    assert(g_vram_used == VRAM_PROM_CAP && g_vram_nprom == VRAM_PROM_CAP);
    assert(D.vram_evictions >= ev_before + 33);
    for (u32 i = 1; i <= 32; i++)
        assert(vram_ht_find(base + (u64)(VRAM_PROM_CAP + i) * stride, 512) != NULL);
    for (u32 i = 0; i < 32; i++)
        if (was_hot[i]) assert(vram_ht_find(base + (u64)i * stride, 512) != NULL);
    check_index();

    teardown_vram_env();
    free(mem.raw);
}

static void test_whole_chunk_replace_and_pcool_decay(void) {
    const size_t arena_sz = 32u << 20;
    AlignedBuf mem = alloc_aligned(256u << 10, arena_sz);
    memset(mem.ptr, 0x22, arena_sz);
    reset_vram_env(mem.ptr, arena_sz, 64, 32ull << 20);
    D.recording = 1;
    D.rendering = 0;

    const u64 base = (u64)(uintptr_t)mem.ptr;
    VkBuffer ibuf = VK_NULL_HANDLE; u64 ioff = 0;

    // 1) Whole-chunk asset-streamer block replacement drops cleanly without cooling Region A.
    const u64 stream_blk = base;
    for (u64 f = 1; f <= 3; f++) {
        atomic_store(&D.frame_id, f);
        assert(vram_ib_lookup(stream_blk + 0x100, 512, &ibuf, &ioff) == (f == 3));
    }
    atomic_store(&D.frame_id, 10);
    vram_cache_invalidate(stream_blk, 256u << 10);
    assert(vram_chunk_ht_find((stream_blk >> VRAM_CHUNK_SHIFT) + 1) == NULL);
    for (u64 f = 11; f <= 13; f++) {
        atomic_store(&D.frame_id, f);
        assert(vram_ib_lookup(stream_blk + 0x200, 512, &ibuf, &ioff) == (f == 13));
    }
    assert(vram_chunk_ht_find((stream_blk >> VRAM_CHUNK_SHIFT) + 1) != NULL);

    // 2) Repeated whole-chunk writes within <= 60 frames MUST cool BOTH Region A and pcool.
    const u64 dyn_blk = base + (6u << 20);
    for (u64 f = 300; f <= 302; f++) {
        atomic_store(&D.frame_id, f);
        assert(vram_ib_lookup(dyn_blk + 0x100, 512, &ibuf, &ioff) == (f == 302));
    }
    atomic_store(&D.frame_id, 310);
    vram_cache_invalidate(dyn_blk, 128u << 10);
    assert(!vram_pcool_is_cooled(dyn_blk, 128u << 10, 310));
    for (u64 f = 311; f <= 313; f++) {
        atomic_store(&D.frame_id, f);
        assert(vram_ib_lookup(dyn_blk + 0x100, 512, &ibuf, &ioff) == (f == 313));
    }
    assert(vram_chunk_ht_find((dyn_blk >> VRAM_CHUNK_SHIFT) + 1) != NULL);

    u64 f_dyn2 = 310 + VRAM_PCOOL_DECAY_FRAMES;
    atomic_store(&D.frame_id, f_dyn2);
    vram_cache_invalidate(dyn_blk, 128u << 10);
    assert(vram_chunk_ht_find((dyn_blk >> VRAM_CHUNK_SHIFT) + 1) == NULL);
    assert(vram_pcool_is_cooled(dyn_blk, 128u << 10, f_dyn2));
    u32 copies_before = g_test_copy_calls;
    for (u64 f = f_dyn2 + 1; f < f_dyn2 + VRAM_CHUNK_COOLDOWN; f++) {
        atomic_store(&D.frame_id, f);
        assert(!vram_ib_lookup(dyn_blk + 0x100, 512, &ibuf, &ioff));
    }
    assert(g_test_copy_calls == copies_before);

    // 3) Sub-chunk (< 64 KiB) GPU write cools Region A on 1st write and pcool on 2nd.
    const u64 sub_blk = base + (7u << 20);
    for (u64 f = 500; f <= 502; f++) {
        atomic_store(&D.frame_id, f);
        assert(vram_ib_lookup(sub_blk + 0x100, 512, &ibuf, &ioff) == (f == 502));
    }
    atomic_store(&D.frame_id, 505);
    vram_cache_invalidate(sub_blk + 0x100, 4096);
    int sub_cooled = 0;
    assert(vram_chunk_lookup_or_promote(sub_blk >> VRAM_CHUNK_SHIFT, &sub_cooled) == NULL && sub_cooled == 1);
    atomic_store(&D.frame_id, 515);
    vram_cache_invalidate(sub_blk + 0x100, 4096);
    assert(vram_pcool_is_cooled(sub_blk + 0x100, 4096, 515));

    // 4) pcool 60-frame decay boundary.
    const u64 decay_pg = base + (8u << 20);
    atomic_store(&D.frame_id, 600);
    vram_cache_invalidate(decay_pg, 4096);
    assert(!vram_pcool_is_cooled(decay_pg, 4096, 600));
    atomic_store(&D.frame_id, 600 + VRAM_PCOOL_DECAY_FRAMES + 1);
    vram_cache_invalidate(decay_pg, 4096);
    assert(!vram_pcool_is_cooled(decay_pg, 4096, 600 + VRAM_PCOOL_DECAY_FRAMES + 1));
    atomic_store(&D.frame_id, 600 + VRAM_PCOOL_DECAY_FRAMES + 1 + VRAM_PCOOL_DECAY_FRAMES);
    vram_cache_invalidate(decay_pg, 4096);
    assert(vram_pcool_is_cooled(decay_pg, 4096, 600 + VRAM_PCOOL_DECAY_FRAMES + 1 + VRAM_PCOOL_DECAY_FRAMES));

    // 5) Coarse >= 16 MiB range cooldown obeys the same 60-frame decay.
    const u64 big_blk = base + (10u << 20);
    const u64 big_len = 20u << 20;
    atomic_store(&D.frame_id, 800);
    vram_cache_invalidate(big_blk, big_len);
    assert(!vram_pcool_is_cooled(big_blk + (8u << 20), 4096, 800));
    atomic_store(&D.frame_id, 800 + VRAM_PCOOL_DECAY_FRAMES + 1);
    vram_cache_invalidate(big_blk, big_len);
    assert(!vram_pcool_is_cooled(big_blk + (8u << 20), 4096, 800 + VRAM_PCOOL_DECAY_FRAMES + 1));
    atomic_store(&D.frame_id, 800 + VRAM_PCOOL_DECAY_FRAMES + 11);
    vram_cache_invalidate(big_blk, big_len);
    assert(vram_pcool_is_cooled(big_blk + (8u << 20), 4096, 800 + VRAM_PCOOL_DECAY_FRAMES + 11));

    // 6) Deferred pending chunk invalidated by fresh whole-chunk write promotes cleanly after.
    const u64 pend_blk = base + (9u << 20);
    D.rendering = 1;
    for (u64 f = 900; f <= 902; f++) {
        atomic_store(&D.frame_id, f);
        assert(!vram_ib_lookup(pend_blk + 0x100, 512, &ibuf, &ioff));
    }
    assert(g_vram_npend == 1);
    atomic_store(&D.frame_id, 903);
    vram_cache_invalidate(pend_blk, VRAM_CHUNK_SIZE);
    assert(g_vram_npend == 0);
    D.rendering = 0;
    for (u64 f = 904; f <= 906; f++) {
        atomic_store(&D.frame_id, f);
        assert(vram_ib_lookup(pend_blk + 0x200, 512, &ibuf, &ioff) == (f == 906));
    }
    assert(vram_chunk_ht_find((pend_blk >> VRAM_CHUNK_SHIFT) + 1) != NULL);

    teardown_vram_env();
    free(mem.raw);
}

static void test_staggered_hash_verify_and_mirror_skip(void) {
    const size_t arena_sz = 2u << 20;
    AlignedBuf mem = alloc_aligned(256u << 10, arena_sz);
    memset(mem.ptr, 0x11, arena_sz);
    reset_vram_env(mem.ptr, arena_sz, 32, 16ull << 20);
    D.recording = 1;
    D.rendering = 0;

    const u64 base = (u64)(uintptr_t)mem.ptr;
    const u64 chunk_va = base;
    const u64 span_va = base + (256u << 10);
    const u64 mirror_va = base + (1u << 20);
    g_test_mirror_lo = mirror_va;
    g_test_mirror_hi = mirror_va + (512u << 10);

    // Mirrored addresses (D1_GPU_MIRROR) are already in DEVICE_LOCAL VRAM and must be skipped.
    u64 vva = 0;
    for (u64 f = 1; f <= 5; f++) {
        atomic_store(&D.frame_id, f);
        assert(!vram_vb_lookup(mirror_va + 0x100, 4096, &vva));
    }

    // Promote a Region A chunk and a Region B span.
    for (u64 f = 1; f <= 3; f++) {
        atomic_store(&D.frame_id, f);
        assert(vram_vb_lookup(chunk_va + 0x100, 4096, &vva) == (f == 3));
        assert(vram_vb_lookup(span_va, 96u << 10, &vva) == (f == 3));
    }

    // Mutate guest memory silently (untracked direct CPU store), advance clock past 500 ms + max jitter (~768 ms),
    // and verify cross-platform staggered content-hash recheck drops both cleanly.
    mem.ptr[0x10] ^= 0xFF;
    mem.ptr[256u << 10] ^= 0xFF;
    D.now += 1000000000ull;
    atomic_store(&D.frame_id, 4);
    atomic_store(&D.vram_rechecks, 0);
    u64 ver_before = D.vram_inv_verify;
    assert(!vram_vb_lookup(chunk_va + 0x100, 4096, &vva));
    assert(!vram_vb_lookup(span_va, 96u << 10, &vva));
    assert(D.vram_inv_verify == ver_before + 2);
    assert(vram_chunk_ht_find((chunk_va >> VRAM_CHUNK_SHIFT) + 1) == NULL);
    assert(vram_ht_find(span_va, 96u << 10) == NULL);

    teardown_vram_env();
    free(mem.raw);
}

static void test_offline_hit_rate_benchmark(void) {
    const size_t arena_sz = 16u << 20;
    AlignedBuf mem = alloc_aligned(256u << 10, arena_sz);
    memset(mem.ptr, 0x6B, arena_sz);
    reset_vram_env(mem.ptr, arena_sz, 256, 48ull << 20);
    D.recording = 1;
    D.rendering = 0;

    const u64 base = (u64)(uintptr_t)mem.ptr;
    const u32 static_chunks = 32;  // 2 MiB of small VBs + IBs
    const u32 large_spans = 16;    // 16 x 96 KiB = 1.5 MiB of large VBs
    const u64 dyn_ring = base + (8u << 20);  // dynamic per-frame GPU-written VB

    D.vram_vb_hits = D.vram_vb_misses = 0;
    D.vram_ib_hits = D.vram_ib_misses = 0;
    D.vram_promotions = D.vram_evictions = D.vram_invalidations = 0;

    for (u64 f = 1; f <= 120; f++) {
        d1_draw_frame();
        atomic_store(&D.frame_id, f);
        D.now += 16666667ull;
        // Per-frame GPU write to dynamic ring.
        d1_draw_note_gpu_write(dyn_ring, 64u << 10);
        // Simulate draws across static chunks, large spans, and dynamic ring.
        u64 vva = 0;
        VkBuffer ibuf = VK_NULL_HANDLE; u64 ioff = 0;
        for (u32 c = 0; c < static_chunks; c++) {
            u64 cbase = base + (u64)c * VRAM_CHUNK_SIZE;
            for (u32 d = 0; d < 8; d++) {
                (void)vram_vb_lookup(cbase + (u64)d * 4096, 4096, &vva);
                (void)vram_ib_lookup(cbase + 0x8000 + (u64)d * 1024, 1024, &ibuf, &ioff);
            }
        }
        for (u32 s = 0; s < large_spans; s++) {
            u64 sbase = base + (4u << 20) + (u64)s * (128u << 10);
            for (u32 d = 0; d < 4; d++)
                (void)vram_vb_lookup(sbase, 96u << 10, &vva);
        }
        (void)vram_vb_lookup(dyn_ring, 64u << 10, &vva);
    }
    u64 vb_tot = D.vram_vb_hits + D.vram_vb_misses;
    u64 ib_tot = D.vram_ib_hits + D.vram_ib_misses;
    double vb_pct = 100.0 * (double)D.vram_vb_hits / (double)vb_tot;
    double ib_pct = 100.0 * (double)D.vram_ib_hits / (double)ib_tot;
    assert(vb_pct >= 95.0 && ib_pct >= 95.0);
    assert(D.vram_evictions == 0);
    printf("vram_invalidation_test offline workload (120 frames): "
           "VB hits %llu/%llu (%.1f%%), IB hits %llu/%llu (%.1f%%), "
           "promotions %llu, evictions %llu, invalidations %llu, VRAM used %.2f MiB\n",
           (unsigned long long)D.vram_vb_hits, (unsigned long long)vb_tot, vb_pct,
           (unsigned long long)D.vram_ib_hits, (unsigned long long)ib_tot, ib_pct,
           (unsigned long long)D.vram_promotions, (unsigned long long)D.vram_evictions,
           (unsigned long long)D.vram_invalidations,
           (double)(D.vram_chunk_bytes + D.vram_bytes) / (1024.0 * 1024.0));

    teardown_vram_env();
    free(mem.raw);
}

int main(void) {
    D.vram_ok = 1;
    test_union();
    test_random_union();
    test_large();
    test_producers();
    test_gpu_drop_queue();
    test_nested_spans();
    test_span_burst();
    test_split_vram_restore();
    test_region_b_cooldown();
    test_deferred_midpass_promotion();
    test_mixed_chunk_region_b_fallback();
    test_cooldown_eviction_protection();
    test_dynamic_dma_page_cooldown_vs_bubble_load();
    test_bulk_invalidation_batching();
    test_slot_cap_eviction_and_u16_indices();
    test_whole_chunk_replace_and_pcool_decay();
    test_staggered_hash_verify_and_mirror_skip();
    assert(D.vram_invalidations == D.vram_inv_gpu + D.vram_inv_cpu + D.vram_inv_overflow + D.vram_inv_verify);
    test_offline_hit_rate_benchmark();
    puts("vram_invalidation_test: ok");
    return 0;
}
