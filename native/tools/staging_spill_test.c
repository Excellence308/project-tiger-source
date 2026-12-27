// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the circular texture staging ring and bounded pooled spill pages offline
// with synthetic Vulkan handles (no GPU, window, or game files required).
#ifdef NDEBUG
#error Build this test with assertions enabled.
#endif
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "../src/tex_stage.h"

static u32 g_mem_type = 0;
static int g_fail_create, g_fail_alloc, g_fail_bind, g_fail_map;
static int g_live_buffers, g_live_allocs, g_live_maps;
static u64 g_total_allocs, g_total_frees;
static u64 g_last_buf_size;
static u8 g_fake_map_backing[64];

u32 d1vk_find_mem(u32 bits, VkMemoryPropertyFlags want) {
    (void)bits;
    (void)want;
    return g_mem_type;
}

static VkResult VKAPI_CALL fake_create_buffer(VkDevice dev, const VkBufferCreateInfo* info,
                                              const VkAllocationCallbacks* cb, VkBuffer* out) {
    (void)dev;
    (void)cb;
    assert(info->usage == VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    if (g_fail_create) return VK_ERROR_OUT_OF_HOST_MEMORY;
    g_last_buf_size = info->size;
    g_live_buffers++;
    *out = (VkBuffer)(uintptr_t)(g_total_allocs + (u64)g_live_buffers + 1);
    return VK_SUCCESS;
}

static void VKAPI_CALL fake_get_mem_reqs(VkDevice dev, VkBuffer buf, VkMemoryRequirements* mr) {
    (void)dev;
    (void)buf;
    *mr = (VkMemoryRequirements){.size = g_last_buf_size, .alignment = 16, .memoryTypeBits = 1};
}

static VkResult VKAPI_CALL fake_alloc_mem(VkDevice dev, const VkMemoryAllocateInfo* info,
                                          const VkAllocationCallbacks* cb, VkDeviceMemory* out) {
    (void)dev;
    (void)info;
    (void)cb;
    if (g_fail_alloc) return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    g_live_allocs++;
    g_total_allocs++;
    *out = (VkDeviceMemory)(uintptr_t)g_total_allocs;
    return VK_SUCCESS;
}

static VkResult VKAPI_CALL fake_bind_mem(VkDevice dev, VkBuffer buf, VkDeviceMemory mem, VkDeviceSize off) {
    (void)dev;
    (void)buf;
    (void)mem;
    (void)off;
    return g_fail_bind ? VK_ERROR_OUT_OF_DEVICE_MEMORY : VK_SUCCESS;
}

static VkResult VKAPI_CALL fake_map_mem(VkDevice dev, VkDeviceMemory mem, VkDeviceSize off,
                                        VkDeviceSize size, VkMemoryMapFlags flags, void** out) {
    (void)dev;
    (void)mem;
    (void)off;
    (void)size;
    (void)flags;
    if (g_fail_map) return VK_ERROR_MEMORY_MAP_FAILED;
    g_live_maps++;
    *out = g_fake_map_backing;
    return VK_SUCCESS;
}

static void VKAPI_CALL fake_unmap_mem(VkDevice dev, VkDeviceMemory mem) {
    (void)dev;
    (void)mem;
    assert(g_live_maps > 0);
    g_live_maps--;
}

static void VKAPI_CALL fake_destroy_buffer(VkDevice dev, VkBuffer buf, const VkAllocationCallbacks* cb) {
    (void)dev;
    (void)buf;
    (void)cb;
    assert(g_live_buffers > 0);
    g_live_buffers--;
}

static void VKAPI_CALL fake_free_mem(VkDevice dev, VkDeviceMemory mem, const VkAllocationCallbacks* cb) {
    (void)dev;
    (void)mem;
    (void)cb;
    assert(g_live_allocs > 0);
    g_live_allocs--;
    g_total_frees++;
}

PFN_vkCreateBuffer vkCreateBuffer = fake_create_buffer;
PFN_vkGetBufferMemoryRequirements vkGetBufferMemoryRequirements = fake_get_mem_reqs;
PFN_vkAllocateMemory vkAllocateMemory = fake_alloc_mem;
PFN_vkBindBufferMemory vkBindBufferMemory = fake_bind_mem;
PFN_vkMapMemory vkMapMemory = fake_map_mem;
PFN_vkUnmapMemory vkUnmapMemory = fake_unmap_mem;
PFN_vkDestroyBuffer vkDestroyBuffer = fake_destroy_buffer;
PFN_vkFreeMemory vkFreeMemory = fake_free_mem;

typedef struct {
    TexStagePool* pool;
    TexStageSlot* slots;
    u64* slot_tl;
    int* slot_pending;
    int nslots;
    u64 completed_tl;
    int reclaim_calls;
} ReclaimCtx;

static void fake_reclaim(void* v, u64 now) {
    ReclaimCtx* c = (ReclaimCtx*)v;
    c->reclaim_calls++;
    for (int i = 0; i < c->nslots; i++) {
        if (c->slot_pending[i] && c->slot_tl[i] && c->slot_tl[i] <= c->completed_tl)
            tex_stage_retire(c->pool, &c->slots[i], now);
    }
}

static void test_init_failures_clean(void) {
    TexStagePool p;
    VkDevice dev = (VkDevice)(uintptr_t)1;

    g_fail_create = 1;
    assert(!tex_stage_init(&p, dev, TEX_STAGE, TEX_STAGE / D1VK_SLOTS, TEX_STAGE));
    assert(!g_live_buffers && !g_live_allocs && !g_live_maps);
    g_fail_create = 0;

    g_mem_type = ~0u;
    assert(!tex_stage_init(&p, dev, TEX_STAGE, TEX_STAGE / D1VK_SLOTS, TEX_STAGE));
    assert(!g_live_buffers && !g_live_allocs && !g_live_maps);
    g_mem_type = 0;

    g_fail_alloc = 1;
    assert(!tex_stage_init(&p, dev, TEX_STAGE, TEX_STAGE / D1VK_SLOTS, TEX_STAGE));
    assert(!g_live_buffers && !g_live_allocs && !g_live_maps);
    g_fail_alloc = 0;

    g_fail_bind = 1;
    assert(!tex_stage_init(&p, dev, TEX_STAGE, TEX_STAGE / D1VK_SLOTS, TEX_STAGE));
    assert(!g_live_buffers && !g_live_allocs && !g_live_maps);
    g_fail_bind = 0;

    g_fail_map = 1;
    assert(!tex_stage_init(&p, dev, TEX_STAGE, TEX_STAGE / D1VK_SLOTS, TEX_STAGE));
    assert(!g_live_buffers && !g_live_allocs && !g_live_maps);
    g_fail_map = 0;
}

static void test_ring_spill_pool_lifecycle(void) {
    TexStagePool p;
    VkDevice dev = (VkDevice)(uintptr_t)1;
    const u64 min_page = TEX_STAGE / D1VK_SLOTS;
    assert(tex_stage_init(&p, dev, TEX_STAGE, min_page, TEX_STAGE));
    assert(g_live_buffers == 1 && g_live_allocs == 1 && g_live_maps == 1);

    TexStageSlot slots[D1VK_SLOTS];
    u64 slot_tl[D1VK_SLOTS];
    int slot_pending[D1VK_SLOTS];
    memset(slots, 0, sizeof slots);
    memset(slot_tl, 0, sizeof slot_tl);
    memset(slot_pending, 0, sizeof slot_pending);
    ReclaimCtx rctx = {&p, slots, slot_tl, slot_pending, D1VK_SLOTS, 1, 0};

    // Invalid and oversized single requests are rejected without allocating.
    u64 off = 123;
    assert(!tex_stage_space(&p, &slots[0], 0, 1000, fake_reclaim, &rctx, &off));
    assert(!tex_stage_space(&p, &slots[0], TEX_STAGE / 2 + 16, 1000, fake_reclaim, &rctx, &off));
    assert(!p.spill_capacity && !p.spill_allocs);

    // Normal ring allocation near the end of the circular buffer.
    p.ts_write = TEX_STAGE - 16;
    slot_pending[1] = 1;
    slot_tl[1] = 2;
    slots[1].ts_end = 64;

    // Failed spill allocation cleans up every Vulkan handle without leaking.
    g_fail_map = 1;
    assert(!tex_stage_space(&p, &slots[0], 32, 1000, fake_reclaim, &rctx, &off));
    assert(g_live_buffers == 1 && g_live_allocs == 1 && g_live_maps == 1);
    assert(!p.spill_capacity && !p.spill_allocs && rctx.reclaim_calls == 1);
    g_fail_map = 0;

    // Pressure while batch 1 is still running spills cleanly instead of waiting on a fence.
    TexStage* sp0 = tex_stage_space(&p, &slots[0], 32, 1000, fake_reclaim, &rctx, &off);
    assert(sp0 && sp0 != &p.ring && off == 0 && sp0->capacity == min_page);
    tex_stage_commit(&p, sp0, off, 32);
    assert(p.spill_bytes == 32 && p.spill_allocs == 1 && p.spill_capacity == min_page);
    // Subsequent small upload packs into the same spill page.
    assert(tex_stage_space(&p, &slots[0], 32, 1000, fake_reclaim, &rctx, &off) == sp0 && off == 32);
    assert(p.ts_write == TEX_STAGE - 16 && p.ts_read == 0);

    // Once batch 1 finishes on the timeline, non-blocking reclaim frees ring bytes and wraps to 0.
    rctx.completed_tl = 2;
    TexStage* ring_hit = tex_stage_space(&p, &slots[0], 64, 1000, fake_reclaim, &rctx, &off);
    assert(ring_hit == &p.ring && off == 0 && p.ts_read == 64);
    tex_stage_commit(&p, ring_hit, off, 64);
    assert(p.ts_write - p.ts_read == TEX_STAGE);

    // Fill the rest of sp0 and exhaust the full TEX_STAGE spill budget.
    tex_stage_commit(&p, sp0, 32, sp0->capacity - 32);
    while (p.spill_capacity < TEX_STAGE) {
        TexStage* page = tex_stage_space(&p, &slots[0], min_page, 1000, fake_reclaim, &rctx, &off);
        assert(page && page != &p.ring && off == 0);
        tex_stage_commit(&p, page, off, min_page);
    }
    assert(p.spill_capacity == TEX_STAGE);
    assert(!tex_stage_space(&p, &slots[0], 16384, 1000, fake_reclaim, &rctx, &off));
    assert(!tex_stage_space(&p, &slots[0], TEX_STAGE_MAX_ONE, 1000, fake_reclaim, &rctx, &off));

    // Retiring slot 0 moves all spill pages into the bounded idle pool with zero Vulkan frees.
    int peak_bufs = g_live_buffers, peak_allocs = g_live_allocs, peak_maps = g_live_maps;
    u64 allocs_before_reuse = g_total_allocs;
    u64 t0 = 10000000000ull;
    tex_stage_retire(&p, &slots[0], t0);
    assert(!p.spill_capacity && p.spill_pool_bytes == TEX_STAGE);
    assert(g_live_buffers == peak_bufs && g_live_allocs == peak_allocs && g_live_maps == peak_maps);
    // Retiring the same slot a second time is idempotent.
    tex_stage_retire(&p, &slots[0], t0 + 100);
    assert(!p.spill_capacity && p.spill_pool_bytes == TEX_STAGE);

    // Second burst reuses pooled pages via best-fit with ZERO new Vulkan allocations.
    TexStage* reused = tex_stage_space(&p, &slots[2], min_page, t0 + 1000, fake_reclaim, &rctx, &off);
    assert(reused && reused != &p.ring && off == 0);
    assert(g_total_allocs == allocs_before_reuse && p.spill_reuses == 1);
    assert(p.spill_capacity + p.spill_pool_bytes == TEX_STAGE);

    // Larger request evicts idle pooled pages so active + idle spill stays <= TEX_STAGE.
    TexStage* big = tex_stage_space(&p, &slots[2], min_page * 2, t0 + 2000, fake_reclaim, &rctx, &off);
    assert(big && big != &p.ring && big->capacity == min_page * 2 && off == 0);
    assert(p.spill_capacity + p.spill_pool_bytes <= TEX_STAGE);
    assert(p.spill_evictions >= 2);

    // Retire slot 2; pages stay pooled before STAGE_SPILL_IDLE_NS and are reaped once idle.
    tex_stage_retire(&p, &slots[2], t0 + 3000);
    assert(!p.spill_capacity && p.spill_pool_bytes > 0);
    tex_stage_reap(&p, t0 + 3000 + STAGE_SPILL_IDLE_NS - 1, STAGE_SPILL_IDLE_NS);
    assert(p.spill_pool_bytes > 0 && g_live_allocs > 1);
    tex_stage_reap(&p, t0 + 3000 + STAGE_SPILL_IDLE_NS, STAGE_SPILL_IDLE_NS);
    assert(!p.spill_capacity && !p.spill_pool_bytes);
    assert(g_live_buffers == 1 && g_live_allocs == 1 && g_live_maps == 1);

    // Clean shutdown destroys active-after-retire spill pages and primary ring with zero leaks.
    TexStage* tail = tex_stage_space(&p, &slots[3], min_page, t0 + 4000, fake_reclaim, &rctx, &off);
    assert(tail && tail != &p.ring);
    for (int i = 0; i < D1VK_SLOTS; i++) tex_stage_retire(&p, &slots[i], 0);
    tex_stage_shutdown(&p);
    assert(!g_live_buffers && !g_live_allocs && !g_live_maps);
    assert(!p.ring.buf && !p.ring.mem && !p.ring.map && !p.spill_free);
    assert(!p.spill_capacity && !p.spill_pool_bytes);
}

// Compare the previous 4-partition static staging (NTSTAGE=4, 48 MiB per partition, synchronous
// fence wait whenever >4 batches upload textures, early flush when one batch exceeds 48 MiB)
// against the circular ring + pooled spill across repeated multi-batch streaming bursts.
typedef struct {
    u64 fence_stalls;
    u64 early_flushes;
    u64 spill_allocs;
    u64 spill_reuses;
    u64 uploaded_mb;
} BurstMetrics;

static BurstMetrics simulate_static_4part(int bursts, int batches_per_burst, int uploads_per_batch, u64 upload_bytes) {
    enum { NTSTAGE = 4 };
    const u64 slot_stage = TEX_STAGE / NTSTAGE;
    int part_owner[NTSTAGE];
    u64 ts_next = 0;
    BurstMetrics m = {0};

    for (int b = 0; b < bursts; b++) {
        for (int i = 0; i < NTSTAGE; i++) part_owner[i] = -1;
        for (int s = 0; s < batches_per_burst; s++) {
            u64 used = 0;
            int has_part = 0;
            for (int u = 0; u < uploads_per_batch; u++) {
                if (!has_part) {
                    int part = (int)(ts_next++ % NTSTAGE);
                    if (part_owner[part] >= 0) m.fence_stalls++;
                    part_owner[part] = s;
                    used = 0;
                    has_part = 1;
                }
                if (used + upload_bytes > slot_stage) {
                    m.early_flushes++;
                    int part = (int)(ts_next++ % NTSTAGE);
                    if (part_owner[part] >= 0) m.fence_stalls++;
                    part_owner[part] = s;
                    used = 0;
                }
                used += upload_bytes;
                m.uploaded_mb += upload_bytes >> 20;
            }
        }
    }
    return m;
}

// The batches of one burst as the GPU queue: a slot stays unfinished until something waits for it.
typedef struct {
    TexStagePool* pool;
    TexStageSlot slots[D1VK_SLOTS];
    int oldest, cur;  // batch numbers: the oldest unfinished one and the one being recorded
    u64 now, waits;
} Queue;

static int fake_wait_oldest(void* v) {
    Queue* q = (Queue*)v;
    while (q->oldest < q->cur) {
        TexStageSlot* sl = &q->slots[q->oldest++ % D1VK_SLOTS];
        if (sl->ts_end > q->pool->ts_read || sl->spill) {
            tex_stage_retire(q->pool, sl, q->now);
            q->waits++;
            return 1;
        }
    }
    return 0;
}

static BurstMetrics simulate_pooled_ring(int bursts, int batches_per_burst, int uploads_per_batch, u64 upload_bytes) {
    TexStagePool p;
    VkDevice dev = (VkDevice)(uintptr_t)1;
    assert(tex_stage_init(&p, dev, TEX_STAGE_RING, TEX_STAGE / D1VK_SLOTS, TEX_STAGE_SPILL));

    Queue q = {.pool = &p, .now = 1000000000ull};
    BurstMetrics m = {0};
    assert(batches_per_burst <= D1VK_SLOTS);

    for (int b = 0; b < bursts; b++) {
        q.oldest = 0;
        for (q.cur = 0; q.cur < batches_per_burst; q.cur++) {
            TexStageSlot* sl = &q.slots[q.cur];
            for (int u = 0; u < uploads_per_batch; u++) {
                u64 off = 0;
                TexStage* st = tex_stage_take(&p, sl, upload_bytes, q.now, NULL, fake_wait_oldest, &q, &off);
                assert(st != NULL);  // these batches never fill the staging memory by themselves
                tex_stage_commit(&p, st, off, upload_bytes);
                m.uploaded_mb += upload_bytes >> 20;
                assert(p.ring.capacity + p.spill_capacity + p.spill_pool_bytes <= TEX_STAGE);
            }
            sl->ts_end = p.ts_write;
        }
        // Frame completes: retire all in-flight batches (pages move to pool, reused next burst).
        q.now += 16666666ull;
        for (int s = 0; s < batches_per_burst; s++) tex_stage_retire(&p, &q.slots[s], q.now);
        p.ts_read = p.ts_write;
    }

    m.fence_stalls = q.waits;
    m.spill_allocs = p.spill_allocs;
    m.spill_reuses = p.spill_reuses;
    tex_stage_shutdown(&p);
    assert(!g_live_buffers && !g_live_allocs && !g_live_maps);
    return m;
}

// Ring and spill full of unfinished batches: waits, oldest first, then gives up when only the current batch holds them.
static void test_wait_before_giving_up(void) {
    TexStagePool p;
    VkDevice dev = (VkDevice)(uintptr_t)1;
    assert(tex_stage_init(&p, dev, TEX_STAGE_RING, TEX_STAGE / D1VK_SLOTS, TEX_STAGE_SPILL));
    Queue q = {.pool = &p, .now = 1};
    u64 off = 0;
    for (q.cur = 0; q.cur < 2; q.cur++) {
        TexStage* st = tex_stage_take(&p, &q.slots[q.cur], TEX_STAGE_MAX_ONE, q.now, NULL, fake_wait_oldest, &q, &off);
        assert(st == &p.ring);
        tex_stage_commit(&p, st, off, TEX_STAGE_MAX_ONE);
        q.slots[q.cur].ts_end = p.ts_write;
    }
    TexStage* st = tex_stage_take(&p, &q.slots[2], TEX_STAGE_MAX_ONE, q.now, NULL, fake_wait_oldest, &q, &off);
    assert(st == &p.ring && q.waits == 1 && q.oldest == 1);
    tex_stage_commit(&p, st, off, TEX_STAGE_MAX_ONE);
    st = tex_stage_take(&p, &q.slots[2], TEX_STAGE_MAX_ONE, q.now, NULL, fake_wait_oldest, &q, &off);
    assert(st == &p.ring && q.waits == 2);
    tex_stage_commit(&p, st, off, TEX_STAGE_MAX_ONE);
    assert(!tex_stage_take(&p, &q.slots[2], TEX_STAGE_MAX_ONE, q.now, NULL, fake_wait_oldest, &q, &off) && q.waits == 2);
    for (int i = 0; i < 3; i++) tex_stage_retire(&p, &q.slots[i], q.now);
    tex_stage_shutdown(&p);
    assert(!g_live_buffers && !g_live_allocs && !g_live_maps);
}

static void test_burst_comparison(void) {
    // Scenario 1: 12 in-flight batches x 8 MiB/batch = 96 MiB (fits in 240 MiB ring, >4 batches).
    BurstMetrics old1 = simulate_static_4part(4, 12, 2, 4u << 20);
    BurstMetrics new1 = simulate_pooled_ring(4, 12, 2, 4u << 20);
    assert(old1.fence_stalls == 32 && new1.fence_stalls == 0 && new1.early_flushes == 0);
    assert(new1.spill_allocs == 0 && new1.spill_reuses == 0);

    // Scenario 2: 4 repeated streaming bursts of 10 batches x 32 MiB/batch = 320 MiB/burst
    // (exceeds 240 MiB ring + 48 MiB spill -> spills on burst 1, reuses pool on bursts 2..4).
    BurstMetrics old2 = simulate_static_4part(4, 10, 8, 4u << 20);
    BurstMetrics new2 = simulate_pooled_ring(4, 10, 8, 4u << 20);
    // More than the staging memory holds, so it waits too, but less often than the four fixed parts.
    assert(old2.fence_stalls == 24 && new2.fence_stalls > 0 && new2.fence_stalls < old2.fence_stalls && new2.early_flushes == 0);
    assert(new2.spill_allocs > 0 && new2.spill_reuses > 0);

    // Scenario 3: Heavy batches uploading 80 MiB each (exceeds 72 MiB static partition;
    // 5 batches x 80 MiB = 400 MiB/burst).
    BurstMetrics old3 = simulate_static_4part(4, 5, 20, 4u << 20);
    BurstMetrics new3 = simulate_pooled_ring(4, 5, 20, 4u << 20);
    assert(old3.early_flushes == 20 && old3.fence_stalls == 24);
    assert(new3.early_flushes == 0 && new3.fence_stalls > 0 && new3.fence_stalls < old3.fence_stalls);
    assert(new3.spill_allocs > 0 && new3.spill_reuses > 0);

    // Scenario 4: Spawn / bubble-load burst (5 batches x 40 MiB = 200 MiB/burst) fits cleanly
    // in the 240 MiB primary ring with ZERO fence stalls and ZERO spill allocations.
    BurstMetrics new4 = simulate_pooled_ring(4, 5, 10, 4u << 20);
    assert(new4.fence_stalls == 0 && new4.early_flushes == 0);
    assert(new4.spill_allocs == 0 && new4.spill_reuses == 0);

    printf("staging_spill_test: PASS\n");
    printf("  12x8MiB (96MiB/burst, 4 bursts):   static4 stalls=%" PRIu64 " flushes=%" PRIu64
           " | pooled_ring stalls=%" PRIu64 " flushes=%" PRIu64 " allocs=%" PRIu64 " reuses=%" PRIu64 "\n",
           old1.fence_stalls, old1.early_flushes, new1.fence_stalls, new1.early_flushes, new1.spill_allocs, new1.spill_reuses);
    printf("  10x32MiB (320MiB/burst, 4 bursts): static4 stalls=%" PRIu64 " flushes=%" PRIu64
           " | pooled_ring stalls=%" PRIu64 " flushes=%" PRIu64 " allocs=%" PRIu64 " reuses=%" PRIu64 "\n",
           old2.fence_stalls, old2.early_flushes, new2.fence_stalls, new2.early_flushes, new2.spill_allocs, new2.spill_reuses);
    printf("  5x80MiB (400MiB/burst, 4 bursts):  static4 stalls=%" PRIu64 " flushes=%" PRIu64
           " | pooled_ring stalls=%" PRIu64 " flushes=%" PRIu64 " allocs=%" PRIu64 " reuses=%" PRIu64 "\n",
           old3.fence_stalls, old3.early_flushes, new3.fence_stalls, new3.early_flushes, new3.spill_allocs, new3.spill_reuses);
    printf("  5x40MiB (200MiB/burst, 4 bursts):  pooled_ring stalls=%" PRIu64 " flushes=%" PRIu64
           " allocs=%" PRIu64 " reuses=%" PRIu64 "\n",
           new4.fence_stalls, new4.early_flushes, new4.spill_allocs, new4.spill_reuses);
}

int main(void) {
    test_init_failures_clean();
    test_ring_spill_pool_lifecycle();
    test_wait_before_giving_up();
    test_burst_comparison();
    return 0;
}
