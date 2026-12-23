// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise first-use ordering and staging ownership with synthetic handles.
#include "../src/draw.c"
#include <assert.h>

#define X(n) PFN_##n n;
FUNCS(X)
#undef X

u64 d1_tsc_freq(void) { return 0; }
void d1_log(const char* fmt, ...) {}
int d1vk_pipe_fs_stats(VkPipeline p, u32* r, u32* b, u32* s, u32* l) { return 0; }
int d1vk_depth_bounds(void) { return 0; }
int d1vk_sep_ds_layout(void) { return 0; }
int d1vk_extra2_ok(void) { return 0; }
int d1_vk_guest_buffer(u64 addr, u64 len, VkBuffer* buf, u64* off) { abort(); }
u32 d1vk_find_mem(u32 bits, VkMemoryPropertyFlags want) { return 0; }
VkPhysicalDevice d1vk_physical(void) { return VK_NULL_HANDLE; }
int d1_mem_valid(u64 addr, u64 len) { return addr && len; }

static u64 completed;
static int buffers, mappings, allocations, fail_map;
static VkResult VKAPI_CALL counter(VkDevice dev, VkSemaphore sem, u64* value) {
    *value = completed;
    return VK_SUCCESS;
}
static VkResult VKAPI_CALL create(VkDevice dev, const VkBufferCreateInfo* info,
                                  const VkAllocationCallbacks* cb, VkBuffer* buf) {
    assert(info->usage == VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    *buf = (VkBuffer)(uintptr_t)++buffers;
    return VK_SUCCESS;
}
static void VKAPI_CALL requirements(VkDevice dev, VkBuffer buf, VkMemoryRequirements* mr) {
    *mr = (VkMemoryRequirements){TEX_STAGE, 16, 1};
}
static VkResult VKAPI_CALL allocate(VkDevice dev, const VkMemoryAllocateInfo* info,
                                    const VkAllocationCallbacks* cb, VkDeviceMemory* mem) {
    *mem = (VkDeviceMemory)(uintptr_t)++allocations;
    return VK_SUCCESS;
}
static VkResult VKAPI_CALL bind(VkDevice dev, VkBuffer buf, VkDeviceMemory mem, VkDeviceSize offset) {
    return VK_SUCCESS;
}
static VkResult VKAPI_CALL map(VkDevice dev, VkDeviceMemory mem, VkDeviceSize offset,
                               VkDeviceSize size, VkMemoryMapFlags flags, void** out) {
    if (fail_map) return VK_ERROR_MEMORY_MAP_FAILED;
    *out = &mappings;
    mappings++;
    return VK_SUCCESS;
}
static void VKAPI_CALL destroy(VkDevice dev, VkBuffer buf, const VkAllocationCallbacks* cb) { buffers--; }
static void VKAPI_CALL release(VkDevice dev, VkDeviceMemory mem, const VkAllocationCallbacks* cb) { allocations--; }
static void VKAPI_CALL unmap(VkDevice dev, VkDeviceMemory mem) { mappings--; }
PFN_vkGetSemaphoreCounterValue vkGetSemaphoreCounterValue = counter;
PFN_vkCreateBuffer vkCreateBuffer = create;
PFN_vkGetBufferMemoryRequirements vkGetBufferMemoryRequirements = requirements;
PFN_vkAllocateMemory vkAllocateMemory = allocate;
PFN_vkBindBufferMemory vkBindBufferMemory = bind;
PFN_vkMapMemory vkMapMemory = map;
PFN_vkDestroyBuffer vkDestroyBuffer = destroy;
PFN_vkFreeMemory vkFreeMemory = release;
PFN_vkUnmapMemory vkUnmapMemory = unmap;

static void* publish(void* arg) {
    pipe_publish(arg, (VkPipeline)(uintptr_t)17);
    return NULL;
}

static void test_stage_prefix(void) {
    enum { bytes = 256 * 256 * 8 };
    static _Alignas(64) u8 map[bytes + 64];
    TexLayout bc = {.w = 1024, .h = 1024, .bpe = 8, .blk = 4, .tile = 14};
    D.stage = (TexStage){.map = map, .capacity = TEX_STAGE};
    D.ts_write = 16;
    u64 pad = stage_prefix(&D.stage, 16, bytes, &bc);
#ifdef __SSE2__
    assert(pad == 48);
#else
    assert(pad == 0);
#endif
    stage_commit(&D.stage, 16, bytes + pad);
    assert(D.ts_write == 16 + bytes + pad);
    assert(!stage_prefix(&D.stage, 0, bytes, &bc));
    // Room for the payload alone, limited by unread data or the buffer end.
    D.ts_write = TEX_STAGE + 16;
    D.ts_read = bytes + 16;
    assert(!stage_prefix(&D.stage, 16, bytes, &bc));
    D.ts_write = D.ts_read = TEX_STAGE - bytes - 16;
    assert(!stage_prefix(&D.stage, D.ts_write, bytes + 16, &bc));
    TexStage page = {.map = map, .capacity = sizeof map, .used = 16};
    assert(stage_prefix(&page, 16, bytes, &bc) == pad);
    page.capacity -= 16;
    assert(!stage_prefix(&page, 16, bytes, &bc));
    D.ts_write = D.ts_read = 0;
    D.stage = (TexStage){0};
}

static void test_linear_upload(void) {
    u8 src[3 * 16], dst[3 * 12 + 1];
    for (size_t i = 0; i < sizeof src; i++) src[i] = (u8)i;
    for (u32 pitch = 6; pitch <= 8; pitch += 2) {
        memset(dst, 0xff, sizeof dst);
        tex_untile(dst, src, 6, 3, pitch, 2, 8, 0, 0);
        for (u32 y = 0; y < 3; y++) assert(!memcmp(dst + y * 12, src + y * pitch * 2, 12));
        assert(dst[sizeof dst - 1] == 0xff);
    }
}

static pthread_mutex_t queue_lock = PTHREAD_MUTEX_INITIALIZER;
static int cap, submits, resets, polls, imports, pass_ends;
static u64 pages;
static VkResult fence_result, submit_result;
pthread_mutex_t* d1vk_lock(void) { return &queue_lock; }
VkQueue d1vk_queue(void) { return (VkQueue)(uintptr_t)1; }
int d1_render_cap(void) { return cap; }
const u32* d1_gpu_pages(u64* gen) { *gen = pages; return NULL; }
void d1vk_sync_memory_cb(VkCommandBuffer cb) { imports++; }
u64 d1_mem_maps_gen(void) { return 1; }
u64 d1_ws_now(void) { return 0; }
void d1_ws_add(const char* what, u64 ra, u64 t0) {}

static VkResult VKAPI_CALL poll_fence(VkDevice dev, u32 n, const VkFence* fences, VkBool32 all, u64 timeout) {
    assert(!timeout && all && n == 1 && *fences == D.slot[0].fence);
    polls++;
    return fence_result;
}
static VkResult VKAPI_CALL reset_fence(VkDevice dev, u32 n, const VkFence* fences) {
    assert(fence_result == VK_SUCCESS && polls && n == 1 && *fences == D.slot[0].fence);
    resets++;
    return VK_SUCCESS;
}
static VkResult VKAPI_CALL reset_pool(VkDevice dev, VkCommandPool pool, VkCommandPoolResetFlags flags) {
    assert(resets && pool == D.slot[0].pool);
    return VK_SUCCESS;
}
static VkResult VKAPI_CALL begin_cb(VkCommandBuffer cb, const VkCommandBufferBeginInfo* info) {
    assert(cb == D.slot[D.cur].cb);
    return VK_SUCCESS;
}
static void VKAPI_CALL end_pass(VkCommandBuffer cb) {
    assert(cb == D.cb && D.rendering && !submits);
    pass_ends++;
}
static VkResult VKAPI_CALL end_cb(VkCommandBuffer cb) {
    assert(cb == D.slot[D.cur].cb && !D.rendering && pass_ends == 1);
    return VK_SUCCESS;
}
static VkResult VKAPI_CALL submit_cb(VkQueue q, u32 n, const VkSubmitInfo* info, VkFence fence) {
    assert(pthread_mutex_trylock(&queue_lock) != 0);
    assert(q == d1vk_queue() && n == 1 && fence == D.slot[D.cur].fence);
    assert(info->commandBufferCount == 1 && *info->pCommandBuffers == D.cb);
    assert(info->signalSemaphoreCount == 1 && *info->pSignalSemaphores == D.tl);
    const VkTimelineSemaphoreSubmitInfo* signals = info->pNext;
    assert(signals->signalSemaphoreValueCount == 1 && *signals->pSignalSemaphoreValues == D.tl_val + 1);
    submits++;
    return submit_result;
}

static void test_first_batch(void) {
    vkWaitForFences = poll_fence;
    vkResetFences = reset_fence;
    vkResetCommandPool = reset_pool;
    vkBeginCommandBuffer = begin_cb;
    vkEndCommandBuffer = end_cb;
    vkCmdEndRendering = end_pass;
    vkQueueSubmit = submit_cb;
    g_gpu_prof = GPU_PROF_OFF;
    D.ok = 1;
    D.tl = (VkSemaphore)(uintptr_t)3;
    D.tl_val = completed = 20;
    D.cur = NSLOT - 1;
    Slot *cur = &D.slot[D.cur], *next = &D.slot[0];
    *cur = (Slot){.cb = (VkCommandBuffer)(uintptr_t)2, .fence = (VkFence)(uintptr_t)5};
    *next = (Slot){.cb = (VkCommandBuffer)(uintptr_t)4, .fence = (VkFence)(uintptr_t)6,
                   .pending = 1, .tl = 9, .ts_end = 256};
    Target* col[8] = {0};
    u32 slice[8] = {0};
    FrameWork work = {0};
    unsetenv("D1_FIRST_BATCH_US");
    unsetenv("D1_GPU_SYNC");
    setenv("D1_BATCH_DRAWS", "100", 1);
    configure_batching();
    d1_draw_frame(&work);
    assert(!D.first_open && !D.first_budget_ns && D.batch_draws == 100);
    setenv("D1_FIRST_BATCH_US", "500ms", 1);
    configure_batching();
    assert(!D.first_budget_ns);
    setenv("D1_FIRST_BATCH_US", "500", 1);
    setenv("D1_BATCH_DRAWS", "0", 1);
    configure_batching();
    assert(!D.batch_draws && !D.first_budget_ns);
    setenv("D1_BATCH_DRAWS", "100", 1);
    configure_batching();
    assert(D.first_budget_ns == 500000);
    pages = 1;
    d1_draw_frame(&work);
    assert(!D.first_open); // no host cap
    cap = 60;
    d1_draw_frame(&work);
    begin_batch();
    assert(imports == 1 && D.first_due_ns == D.now + D.first_budget_ns);
    D.now = D.first_due_ns;
    assert(!batch_boundary(100, col, slice, NULL)); // empty
    cur->ndraw = 42;
    D.now--;
    assert(!batch_boundary(100, col, slice, NULL));
    D.now++;
    assert(!batch_boundary(0, col, slice, NULL)); // splits disabled
    D.rendering = 1;
    assert(!batch_boundary(100, col, slice, NULL)); // same pass
    slice[0] = 1;
    assert(batch_boundary(100, col, slice, NULL));

    // Each rejected attempt consumes its opportunity, leaving the ordinary
    // draw-count path and all ownership intact.
    D.dma[0].tl = D.tl_val + 1;
    for (int i = 0; i < 12; i++) {
        D.first_open = 1;
        D.first_due_ns = D.now;
        cap = i == 0 ? 0 : 60;
        pages = i == 1 ? 2 : 1;
        D.nplab = i == 2;
        queued_draws = i == 3;
        D.nwb = i == 4;
        D.nwr = i == 5;
        g_cap_on = i == 6;
        D.m_waiters = i == 7;
        completed = i == 8 ? 19 : 20;
        fence_result = i == 9 ? VK_TIMEOUT : VK_SUCCESS;
        D.ndma = i == 10;
        if (i == 11) pthread_mutex_lock(&queue_lock);
        try_first_batch();
        if (i == 11) pthread_mutex_unlock(&queue_lock);
        assert(!D.first_open && !batch_boundary(100, col, slice, NULL));
        assert(batch_boundary(42, col, slice, NULL));
        assert(!pass_ends && !submits && !resets && next->pending && !D.ts_read && D.recording);
    }
    D.first_open = 1;
    D.first_due_ns = D.now;
    try_first_batch();
    assert(submits == 1 && polls == 3 && resets == 1 && imports == 1);
    assert(D.cur == 0 && D.recording && D.cb == next->cb && !next->pending && D.ts_read == 256);
    assert(cur->pending && cur->tl == 21 && D.tl_val == 21 && !D.first_open);
    assert(D.first_sent == 1 && D.first_draws == 42);
    next->ndraw = 19;
    assert(!batch_boundary(100, col, slice, NULL));
    // The actual EOP follows the continuation and receives its own value.
    D.async_irq = 1;
    assert(d1_draw_flush_async() == 22 && submits == 2 && next->pending && next->tl == 22);
    assert(d1_draw_frame(&work) == 22 && D.first_open);
    // Failed submission must not advertise a new timeline value, recycle
    // another slot, or begin a continuation.
    completed = 22;
    begin_batch();
    D.slot[D.cur].ndraw = 1;
    D.now = D.first_due_ns;
    assert(batch_boundary(100, col, slice, NULL));
    submit_result = VK_ERROR_DEVICE_LOST;
    try_first_batch();
    assert(submits == 3 && D.first_sent == 1 && !D.recording && !D.ok && D.tl_val == 22);
    assert(resets == 1 && imports == 2);
    assert(!pthread_mutex_trylock(&queue_lock));
    pthread_mutex_unlock(&queue_lock);
}

static VkResult VKAPI_CALL reject_image(VkDevice dev, const VkImageCreateInfo* info,
                                         const VkAllocationCallbacks* alloc, VkImage* out) {
    return VK_ERROR_OUT_OF_DEVICE_MEMORY;
}

int main(void) {
    vkCreateImage = reject_image;
    for (int attempt = 0; attempt < 2; attempt++) {
        assert(!get_target(256, 32, 32, VK_FORMAT_R8_UNORM, 0, 1, 32, 32, NULL));
        assert(!D.ntg && !tg_ht_find(256));
    }
    u32 ctx[0x400] = {0};
    note_unbound_targets(ctx, 0, 0);
    assert(D.disabled_draws == 1 && !D.unbound_draws);
    ctx[0x318 + 2 * 0xf + 4] = 1u << 2;
    note_unbound_targets(ctx, 0xfff, 1);
    assert(D.unbound_draws == 1 && D.unbound_color_format == 1 && D.unbound_color_base == 1);
    assert(D.unbound_depth_format == 1 && !D.unbound_depth_base);
    ctx[0x010] = 3;
    note_unbound_targets(ctx, 0, 1);
    assert(D.unbound_draws == 2 && D.unbound_depth_base == 1);
    PipeState state = {.target_mask = 15};
    assert(pipe_pass(&state) == 0);
    state.depth = VK_FORMAT_D32_SFLOAT;
    assert(pipe_pass(&state) == 1);
    state.target_mask = 0;
    assert(pipe_pass(&state) == 2);
    ShaderEnt ps = {.stage = GCN_STAGE_PS, .status = ST_OK};
    assert(depth_only_without_ps(&ps, 0));
    assert(!depth_only_without_ps(&ps, 15));
    ps.emits_kill = 1;
    assert(!depth_only_without_ps(&ps, 0));
    ps.emits_kill = 0;
    ps.writes_depth = 1;
    assert(!depth_only_without_ps(&ps, 0));
    assert(pipeline_blend(0x3fffffffu) == 0);
    assert(pipeline_blend(0x5fffffff) == 0x40001fff);
    assert(pipeline_blend(0xffffffff) == 0x7fff1fff);
    for (int early = 0; early < 2; early++) {
        struct PipeEnt entry = {.job = calloc(1, sizeof(struct PipeJob))};
        pthread_t th;
        if (early) publish(entry.job);
        else assert(!pthread_create(&th, NULL, publish, entry.job));
        assert(pipe_ready(&entry) == (VkPipeline)(uintptr_t)17);
        assert(!entry.job && pipe_ready(&entry) == entry.p);
        if (!early) pthread_join(th, NULL);
    }
    struct PipeEnt failed = {.job = calloc(1, sizeof(struct PipeJob))};
    pipe_publish(failed.job, VK_NULL_HANDLE);
    assert(!pipe_ready(&failed) && !failed.job);

    test_stage_prefix();
    test_linear_upload();
    u64 off;
    D.tl = (VkSemaphore)(uintptr_t)1;
    D.ts_write = TEX_STAGE - 16;
    D.slot[1].pending = 1;
    D.slot[1].tl = 2;
    D.slot[1].ts_end = 32;
    completed = 1;
    fail_map = 1;
    assert(!stage_space(32, &off));
    assert(!allocations && !buffers && !mappings && !D.spill_capacity);
    fail_map = 0;
    TexStage* first_spill = stage_space(32, &off);
    assert(first_spill && first_spill != &D.stage && !off);
    stage_commit(first_spill, off, 32);
    assert(stage_space(32, &off) == first_spill && off == 32);
    assert(D.ts_write == TEX_STAGE - 16 && D.ts_read == 0);
    completed = 2;
    assert(stage_space(32, &off) == &D.stage && off == 0);
    stage_commit(&D.stage, off, 32);
    assert(D.ts_write - D.ts_read == TEX_STAGE && mappings == 1);
    stage_commit(first_spill, 32, first_spill->capacity - 32);
    while (D.spill_capacity < TEX_STAGE) {
        TexStage* page = stage_space(TEX_STAGE / NSLOT, &off);
        assert(page && page != &D.stage);
        stage_commit(page, off, TEX_STAGE / NSLOT);
    }
    assert(!stage_space(16384, &off));
    assert(!stage_space(TEX_STAGE_MAX_ONE, &off));
    // Deferred texture fast-path: staging pressure defers once per batch without thrashing
    // subsequent draws in the same batch, and retries as soon as the batch or ring advances.
    static _Alignas(256) u8 guest_tex[64 * 64 * 4];
    u64 taddr = (u64)(uintptr_t)guest_tex;
    u32 tdesc[8] = {
        (u32)(taddr >> 8),
        (u32)((taddr >> 40) & 0xffu) | (10u << 20) | (0u << 26), // R8G8B8A8 UNORM (dfmt 10, nfmt 0)
        (63u) | (63u << 14),                                     // 64x64
        (4u) | (5u << 3) | (6u << 6) | (7u << 9) | (8u << 20),   // RGBA swizzle, tile 8 (linear)
        (63u << 13),                                             // pitch 64
        0, 0, 0
    };
    D.tex_on = 1;
    D.flushes = 10;
    u64 def_before = D.tex_deferred;
    assert(texture_upload_tex(tdesc, 9) == NULL);
    assert(D.tex_deferred == def_before + 1);
    // Same batch and same ts_read: suppressed without re-running layout/upload or incrementing deferred.
    assert(texture_upload_tex(tdesc, 9) == NULL);
    assert(D.tex_deferred == def_before + 1);
    // Advancing the batch allows the retry.
    D.flushes++;
    assert(texture_upload_tex(tdesc, 9) == NULL);
    assert(D.tex_deferred == def_before + 2);
    // Advancing D.ts_read within the same batch also unlocks retry.
    D.ts_read += 16;
    assert(texture_upload_tex(tdesc, 9) == NULL);
    assert(D.tex_deferred == def_before + 3);
    D.tex_on = 0;

    // Retiring spill pages moves them to the bounded reusable pool (zero Vulkan alloc/free churn).
    int allocs_peak = allocations, bufs_peak = buffers, maps_peak = mappings;
    D.now = 10000000000ull;
    stage_retire(&D.slot[D.cur]);
    assert(!D.spill_capacity && D.spill_pool_bytes == TEX_STAGE);
    assert(allocations == allocs_peak && buffers == bufs_peak && mappings == maps_peak);
    // Second burst reuses pooled pages with zero new allocations.
    TexStage* page = stage_space(TEX_STAGE / NSLOT, &off);
    assert(page && page != &D.stage && !off);
    assert(allocations == allocs_peak && buffers == bufs_peak && mappings == maps_peak);
    assert(D.spill_capacity + D.spill_pool_bytes == TEX_STAGE);
    // Requesting a larger page evicts idle pooled pages to stay within TEX_STAGE.
    TexStage* big = stage_space(TEX_STAGE / NSLOT * 2, &off);
    assert(big && big != &D.stage && big->capacity == TEX_STAGE / NSLOT * 2);
    assert(D.spill_capacity + D.spill_pool_bytes <= TEX_STAGE);
    stage_retire(&D.slot[D.cur]);
    assert(!D.spill_capacity && D.spill_pool_bytes > 0);
    // Idle pages stay pooled before STAGE_SPILL_IDLE_NS and are freed once idle threshold passes.
    stage_reap_spill(D.now + STAGE_SPILL_IDLE_NS - 1, STAGE_SPILL_IDLE_NS);
    assert(D.spill_pool_bytes > 0 && allocations > 0);
    stage_reap_spill(D.now + STAGE_SPILL_IDLE_NS, STAGE_SPILL_IDLE_NS);
    assert(!D.spill_capacity && !D.spill_pool_bytes && !allocations && !buffers && !mappings);
    D.now = 0;
    D.flushes = 0;
    D.ts_write = D.ts_read = 0;
    D.slot[1] = (Slot){0};
    test_first_batch();
    puts("pipeline delivery, staging ownership and early batch handoff OK");
}
