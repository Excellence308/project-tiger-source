// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise first-use ordering and staging ownership with synthetic handles.
#include "../src/draw.c"
#include <assert.h>

u64 d1_tsc_freq(void) { return 0; }
void d1_log(const char* fmt, ...) {}
int d1vk_pipe_fs_stats(VkPipeline p, u32* r, u32* b, u32* s, u32* l) { return 0; }
u32 d1vk_find_mem(u32 bits, VkMemoryPropertyFlags want) { return 0; }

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
        tex_untile(dst, src, 6, 3, pitch, 2, 8, 0);
        for (u32 y = 0; y < 3; y++) assert(!memcmp(dst + y * 12, src + y * pitch * 2, 12));
        assert(dst[sizeof dst - 1] == 0xff);
    }
}

int main(void) {
    ShaderEnt ps = {.stage = GCN_STAGE_PS, .status = ST_OK};
    assert(depth_only_without_ps(&ps, 1, 0));
    assert(depth_only_without_ps(&ps, 0, 15));
    assert(!depth_only_without_ps(&ps, 1, 15));
    ps.emits_kill = 1;
    assert(!depth_only_without_ps(&ps, 1, 0));
    ps.emits_kill = 0;
    ps.writes_depth = 1;
    assert(!depth_only_without_ps(&ps, 1, 0));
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
    TexStage* page = stage_space(32, &off);
    assert(page && page != &D.stage && !off);
    stage_commit(page, off, 32);
    assert(stage_space(32, &off) == page && off == 32);
    assert(D.ts_write == TEX_STAGE - 16 && D.ts_read == 0);
    completed = 2;
    assert(stage_space(32, &off) == &D.stage && off == 0);
    stage_commit(&D.stage, off, 32);
    assert(D.ts_write - D.ts_read == TEX_STAGE && mappings == 1);
    while (D.spill_capacity < TEX_STAGE) {
        page = stage_space(TEX_STAGE / NSLOT, &off);
        assert(page && page != &D.stage);
        stage_commit(page, off, TEX_STAGE / NSLOT);
    }
    assert(!stage_space(TEX_STAGE_MAX_ONE, &off));
    stage_retire(&D.slot[D.cur]);
    assert(!D.spill_capacity && !allocations && !buffers && !mappings);
    puts("pipeline delivery and staging ownership OK");
}
