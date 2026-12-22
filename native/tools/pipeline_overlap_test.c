// SPDX-License-Identifier: GPL-2.0-or-later
// A pair of driver calls must overlap before either can return. Observe the
// command stream through synthetic handles, without a Vulkan device.
#include "../src/draw.c"
#include <assert.h>

#define X(n) PFN_##n n;
FUNCS(X)
#undef X
u64 d1_tsc_freq(void) { return 0; }
void d1_log(const char* fmt, ...) {}
int d1vk_pipe_fs_stats(VkPipeline p, u32* r, u32* b, u32* s, u32* l) { return 0; }
int d1vk_depth_bounds(void) { return 0; }
int d1vk_cache_control(void) { return 1; }

static pthread_barrier_t gate;
static int n, issued[DRAW_QUEUE_CAP + 8];
static u32 pushed;
static float width;
static VkResult VKAPI_CALL build(VkDevice dev, VkPipelineCache cache, u32 count,
                                 const VkGraphicsPipelineCreateInfo* info,
                                 const VkAllocationCallbacks* alloc, VkPipeline* out) {
    if (info->flags & VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT)
        return VK_PIPELINE_COMPILE_REQUIRED;
    pthread_barrier_wait(&gate);
    *out = (VkPipeline)info->pStages[0].module;
    return VK_SUCCESS;
}
static void VKAPI_CALL bind(VkCommandBuffer cb, VkPipelineBindPoint point, VkPipeline pipe) {
    assert(pipe && point == VK_PIPELINE_BIND_POINT_GRAPHICS);
}
static void VKAPI_CALL push(VkCommandBuffer cb, VkPipelineLayout layout, VkShaderStageFlags stages,
                            u32 off, u32 len, const void* data) {
    assert(len == GCN_PUSH_CROP_SIZE);
    pushed = ((const u32*)data)[len / 4 - 1];
}
static void VKAPI_CALL viewport(VkCommandBuffer cb, u32 first, u32 count, const VkViewport* vp) {
    width = vp->width;
}
static void VKAPI_CALL draw(VkCommandBuffer cb, u32 count, u32 instances, u32 first, u32 base) {
    assert(count == pushed && instances == 2 && width == count);
    issued[n++] = (int)(uintptr_t)D.last_pipe;
}
static void VKAPI_CALL index_buffer(VkCommandBuffer cb, VkBuffer buf, u64 off, VkIndexType type) {
    assert((uintptr_t)buf == 7 && off == 16 && type == VK_INDEX_TYPE_UINT16);
}
static void VKAPI_CALL indexed(VkCommandBuffer cb, u32 count, u32 instances, u32 first, s32 vertex, u32 base) {
    assert(count == 3 && D.last_ioff == 16);
    draw(cb, count, instances, first, base);
}
static void enqueue(struct PipeEnt* pending, u32 tag) {
    u32 data[GCN_PUSH_CROP_SIZE / 4] = {0};
    data[GCN_PUSH_CROP_SIZE / 4 - 1] = tag;
    DynState state = {.vp.width = tag};
    queue_draw(pending ? NULL : (VkPipeline)(uintptr_t)9, pending, NULL, NULL, NULL,
               data, sizeof data, &state, tag == 3, (VkBuffer)(uintptr_t)7, 16, VK_INDEX_TYPE_UINT16, tag, 2);
}
int main(void) {
    unsetenv("D1_SYNC_PIPELINES");
    alarm(15); // Fail a serialized worker regression instead of hanging at the gate.
    vkCreateGraphicsPipelines = build;
    vkCmdBindPipeline = bind;
    vkCmdPushConstants = push;
    vkCmdSetViewport = viewport;
    vkCmdDraw = draw;
    vkCmdBindIndexBuffer = index_buffer;
    vkCmdDrawIndexed = indexed;
    g_dyn_ok = 1;
    assert(!pthread_barrier_init(&gate, NULL, 2));
    PipeKey a = {.vs = (void*)(uintptr_t)1}, b = {.vs = (void*)(uintptr_t)2};
    struct PipeEnt *pa, *pb;
    assert(!get_pipeline(&a, NULL, NULL, &pa) && pa);
    enqueue(pa, 1);
    enqueue(NULL, 2);
    assert(pipe_grow()); // pa is now invalid
    assert(!get_pipeline(&b, NULL, NULL, &pb) && pb);
    enqueue(pb, 3);
    assert(!get_pipeline(&a, NULL, NULL, &pa) && pa);
    enqueue(pa, 4);
    assert(!n && D.pipe_async == 2);
    drain_draws();
    assert(n == 4 && issued[0] == 1 && issued[1] == 9 && issued[2] == 2 && issued[3] == 1);
    assert(!pa->job && !pb->job && deferred_multi == 1 && !queued_draws);
    assert(!pthread_barrier_destroy(&gate));
    // A draw can hold an already resolved slot if preparation ended a pass.
    enqueue(pa, 5);
    for (int i = 1; i < DRAW_QUEUE_CAP; i++) enqueue(NULL, 6);
    assert(!queued_draws && n == DRAW_QUEUE_CAP + 4 && issued[4] == 1 && issued[n - 1] == 9);
    free(D.pt);
    puts("pipeline overlap, ordered draw replay and table growth OK");
}
