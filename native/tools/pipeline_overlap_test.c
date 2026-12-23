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
static struct PipeJob* publish_on_draw;
static int n, issued[DRAW_QUEUE_CAP + 8];
static u32 pushed;
static float width;
static int module_attempts;
static VkResult VKAPI_CALL shader_module(VkDevice dev, const VkShaderModuleCreateInfo* info,
                                         const VkAllocationCallbacks* alloc, VkShaderModule* out) {
    if (!module_attempts++) return VK_ERROR_OUT_OF_HOST_MEMORY;
    *out = (VkShaderModule)(uintptr_t)(module_attempts - 1);
    return VK_SUCCESS;
}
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
    if (publish_on_draw) {
        assert(!n && queued_draws == DRAW_QUEUE_CAP);
        pipe_publish(publish_on_draw, (VkPipeline)(uintptr_t)12);
        publish_on_draw = NULL;
    }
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

static void test_lookahead(void) {
    // The worker for this key cannot finish until the renderer discovers
    // another miss beyond the first checkpoint. No sleeps or timing guesses.
    n = 0;
    assert(!pthread_barrier_init(&gate, NULL, 2));
    PipeKey a = {.vs = (void*)(uintptr_t)12}, b = {.vs = (void*)(uintptr_t)13};
    struct PipeEnt *pa, *pb;
    assert(!get_pipeline(&a, NULL, NULL, &pa) && pa);
    enqueue(NULL, 1);
    enqueue(pa, 2);
    for (int i = 2; i < DRAW_QUEUE_STEP; i++) enqueue(NULL, 4);
    assert(!n && queued_draws == DRAW_QUEUE_STEP && queue_checked == 1);
    assert(pipe_grow());
    assert(!get_pipeline(&a, NULL, NULL, &pa) && pa);
    enqueue(pa, 3);
    assert(!get_pipeline(&b, NULL, NULL, &pb) && pb);
    enqueue(pb, 5);
    drain_draws(); // pass boundary, even in the middle of an extension
    assert(!pthread_barrier_destroy(&gate));
    assert(!queue_checked && !queued_draws && !queue_extended_at);
    assert(n == DRAW_QUEUE_STEP + 2 && issued[0] == 9 && issued[1] == 12);
    for (int i = 2; i < DRAW_QUEUE_STEP; i++) assert(issued[i] == 9);
    assert(issued[n - 2] == 12 && issued[n - 1] == 13);
    assert(extended_groups == 1 && extended_draws == 2 && extended_jobs == 1 && !extended_full);

    // Release only when the hard cap forces the first (cached) draw to
    // issue. Repeated uses of the pending key still count as one job.
    n = 0;
    pa->job = calloc(1, sizeof *pa->job);
    assert(pa->job);
    publish_on_draw = pa->job;
    enqueue(NULL, 7);
    for (int i = 1; i < DRAW_QUEUE_CAP; i++) enqueue(pa, 6);
    assert(!queued_draws && !pa->job && !publish_on_draw && n == DRAW_QUEUE_CAP && issued[0] == 9);
    for (int i = 1; i < n; i++) assert(issued[i] == 12);
    assert(extended_full == 1 && extended_jobs == 1);

    // A completed but unjoined job can drain at the next checkpoint.
    n = 0;
    pa->job = calloc(1, sizeof *pa->job);
    assert(pa->job);
    enqueue(pa, 8);
    for (int i = 1; i < DRAW_QUEUE_STEP; i++) enqueue(NULL, 9);
    assert(!n);
    pipe_publish(pa->job, (VkPipeline)(uintptr_t)12);
    for (int i = 0; i < DRAW_QUEUE_STEP; i++) enqueue(NULL, 9);
    assert(n == 2 * DRAW_QUEUE_STEP && !queued_draws && !pa->job && !queue_checked);
    assert(extended_groups == 3 && extended_draws == 2 + DRAW_QUEUE_CAP && extended_full == 1);
}

static void test_pipeline_keys(void) {
    // Same shader handles, differing only in the final state words.
    PipeKey keys[PIPE_MRU_N] = {0};
    for (int i = 0; i < PIPE_MRU_N; i++) {
        PipeKey* k = &keys[i];
        k->vs = (void*)(uintptr_t)42;
        k->state.topo_class = i / 2;
        k->state.depth_clamp = i % 2;
        u32 h = key_hash(k);
        struct PipeEnt* e = pipe_slot(k, h);
        assert(!e->used);
        *e = (struct PipeEnt){.used = 1, .h = h, .key = *k, .p = (VkPipeline)(uintptr_t)(100 + i),
                              .stats = {.valid = 1, .regs = 20 + i}};
        D.npipes++;
    }
    g_gpu_prof = GPU_PROF_ALL;
    for (int pass = 0; pass < 2; pass++) {
        u64 hits = D.pipe_mru_hits;
        for (int i = 0; i < 2 * PIPE_MRU_N; i++) {
            int j = i % PIPE_MRU_N;
            PipeKey k = keys[j];
            // Tail padding is not part of the pipeline state.
            memset((u8*)&k + PIPE_KEY_BYTES, 0xab, sizeof k - PIPE_KEY_BYTES);
            assert(key_hash(&k) == key_hash(&keys[j]));
            struct PipeEnt* pending;
            assert((uintptr_t)get_pipeline(&k, NULL, NULL, &pending) == (uintptr_t)(100 + j));
            assert(!pending && g_last_pipe_stats.regs == (u32)(20 + j));
        }
        assert(D.pipe_mru_hits - hits == (draw_cache_on() ? PIPE_MRU_N : 0));
        if (!pass) assert(pipe_grow());
    }
    // Feedback-loop flags in depth_clamp (bits 1..2) must produce distinct keys.
    static const u16 dc_vals[] = {0, 1, 2, 4, 6, 7};
    for (size_t i = 0; i < sizeof dc_vals / sizeof *dc_vals; i++) {
        PipeKey k = {.vs = (void*)(uintptr_t)99, .state = {.topo_class = 2, .depth_clamp = dc_vals[i]}};
        u32 h = key_hash(&k);
        struct PipeEnt* e = pipe_slot(&k, h);
        assert(!e->used);
        *e = (struct PipeEnt){.used = 1, .h = h, .key = k, .p = (VkPipeline)(uintptr_t)(200 + i)};
        D.npipes++;
    }
    for (size_t i = 0; i < sizeof dc_vals / sizeof *dc_vals; i++) {
        PipeKey k = {.vs = (void*)(uintptr_t)99, .state = {.topo_class = 2, .depth_clamp = dc_vals[i]}};
        struct PipeEnt* pending = NULL;
        assert((uintptr_t)get_pipeline(&k, NULL, NULL, &pending) == (uintptr_t)(200 + i) && !pending);
    }
    draw_caches_reset();
    g_gpu_prof = GPU_PROF_OFF;
}

int main(void) {
    unsetenv("D1_SYNC_PIPELINES");
    setenv("D1_RESOLUTION", "2160p", 1);
    unsetenv("D1_NO_DEPTH_GROW");
    alarm(15); // Fail a serialized worker regression instead of hanging at the gate.
    vkCreateGraphicsPipelines = build;
    vkCreateShaderModule = shader_module;
    account_upload(100, 79);
    account_upload(13, 0);
    account_upload(1, 2);
    assert(D.tu_ns == 34 && D.upload_pipe_wait_ns == 81);
    vkCmdBindPipeline = bind;
    vkCmdPushConstants = push;
    vkCmdSetViewport = viewport;
    vkCmdDraw = draw;
    vkCmdBindIndexBuffer = index_buffer;
    vkCmdDrawIndexed = indexed;
    g_dyn_ok = 1;
    assert(!pthread_barrier_init(&gate, NULL, 2));
    // Different guest linkage with byte-identical translations still has
    // one pipeline key. A failed creation must remain retryable.
    static u32 code[] = {1, 2, 3}, same[] = {1, 2, 3}, other[] = {1, 2, 4};
    ShaderEnt first = {.spirv = code, .spirv_words = 3};
    ShaderEnt alias = {.spirv = same, .spirv_words = 3};
    assert(!base_module(&first, &first));
    PipeKey a = {.vs = base_module(&first, &first)}, b = {.vs = draw_module(other, 3)};
    assert(a.vs && b.vs && a.vs != b.vs);
    assert(draw_module(code, 2) != a.vs);
    struct PipeEnt *pa, *pb = NULL;
    ShaderEnt vs = {.module = b.vs, .nimages = 1}, ps = {.module = &ps, .nimages = 1};
    ShaderEnt pixel_alias = {.canon = &ps, .nimages = 1};
    ShaderEnt* stages[] = {&vs, &pixel_alias};
    u32 image_a[8] = {1}, image_b[8] = {2, 1};
    const u32* images[] = {image_a, image_b};
    u16 clamp[] = {1, 1};
    D.crop_uv_on = 1;
    u64 base = (((u64)image_b[1] << 32) | image_b[0]) << 8;
    tg_ht_get_or_insert(base)->newest = 0;
    D.tg[0].w = 64;
    D.tg[0].h = 32;
    pixel_alias.images[0].type = 9;
    PipeKey early = {0};
    // A potentially cropped sample, missing descriptor, capture or full
    // profiler must defer lookup. A load-only target cannot select a crop.
    assert(!pipe_prepare_base(&early, stages, &vs, &ps, clamp, images, 2, &pb));
    assert(!pb && !early.vs && !D.npipes);
    assert(!pipe_base_known(stages, clamp, images, 1));
    ps.base_has_crop_uv = 1;
    assert(pipe_base_known(stages, clamp, images, 2));
    ps.base_has_crop_uv = 0;
    clamp[1] = 0;
    assert(pipe_base_known(stages, clamp, images, 2));
    clamp[1] = 1;
    pixel_alias.images[0].load_only = 1;
    assert(pipe_base_known(stages, clamp, images, 2));
    pixel_alias.images[0].load_only = 0;
    image_b[2] = 62 | (31 << 14);
    assert(!pipe_base_known(stages, clamp, images, 2));
    image_b[2] = 63 | (30 << 14);
    assert(!pipe_base_known(stages, clamp, images, 2));
    image_b[2] = 63 | (31 << 14);
    assert(pipe_base_known(stages, clamp, images, 2));
    pixel_alias.images[0].type = 8;
    assert(!pipe_base_known(stages, clamp, images, 2));
    pixel_alias.images[0].type = 9;
    D.tg[0].w = 2000;
    D.tg[0].h = 1000;
    target_set_canonical(&D.tg[0], 1400, 700);
    image_b[2] = 1399 | (699 << 14);
    assert(pipe_base_known(stages, clamp, images, 2));
    image_b[2]--;
    assert(!pipe_base_known(stages, clamp, images, 2));
    image_b[2]++;
    g_gpu_prof = GPU_PROF_ALL;
    assert(!pipe_prepare_base(&early, stages, &vs, &ps, clamp, images, 2, &pb) && !pb);
    g_gpu_prof = GPU_PROF_OFF;
    g_cap_on = 1;
    assert(!pipe_prepare_base(&early, stages, &vs, &ps, clamp, images, 2, &pb) && !pb);
    g_cap_on = 0;
    assert(!early.vs && !D.npipes);
    assert(!get_pipeline(&a, NULL, NULL, &pa) && pa);
    PipeKey duplicate = {.vs = base_module(&alias, &alias)};
    assert(duplicate.vs == a.vs && module_attempts == 4 && D.modules_reused == 1);
    assert(!get_pipeline(&duplicate, &alias, NULL, &pb) && pb == pa && D.pipe_async == 1);
    pb = NULL;
    enqueue(pa, 1);
    enqueue(NULL, 2);
    assert(pipe_grow()); // pa is now invalid
    assert(!pipe_prepare_base(&early, stages, &vs, &ps, clamp, images, 2, &pb) && pb);
    assert(early.vs == vs.module && early.ps == ps.module && pixel_alias.module == ps.module);
    assert(D.pipe_early == 1 && !n);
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
    for (int i = 1; i < DRAW_QUEUE_STEP; i++) enqueue(NULL, 6);
    assert(!queued_draws && !extended_groups && n == DRAW_QUEUE_STEP + 4 && issued[4] == 1 && issued[n - 1] == 9);
    // The next draw starts an eligible job before a texture operation
    // drains the preceding group. Finishing that group must not wait for
    // this draw to be enqueued or consume its pipeline.
    assert(!pthread_barrier_init(&gate, NULL, 2));
    PipeKey c = {.vs = (void*)(uintptr_t)10}, next = {0};
    assert(!get_pipeline(&c, NULL, NULL, &pa) && pa);
    enqueue(pa, 7);
    vs.module = (void*)(uintptr_t)11;
    stages[1] = NULL;
    assert(!pipe_prepare_base(&next, stages, &vs, NULL, clamp, images, 1, &pb) && pb);
    drain_draws();
    assert(n == DRAW_QUEUE_STEP + 5 && issued[n - 1] == 10 && pb->job);
    enqueue(pb, 8);
    drain_draws();
    assert(n == DRAW_QUEUE_STEP + 6 && issued[n - 1] == 11 && D.pipe_early == 2);
    assert(!pthread_barrier_destroy(&gate));
    test_lookahead();
    test_pipeline_keys();
    free(D.pt);
    puts("pipeline overlap, ordered draw replay and table growth OK");
}
