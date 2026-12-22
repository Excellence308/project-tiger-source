// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic handles and SPIR-V envelopes. No guest, driver or device needed.
#include "../src/draw.c"
#include <assert.h>

u64 d1_tsc_freq(void) { return 0; }
void d1_log(const char* fmt, ...) {}
int d1vk_pipe_fs_stats(VkPipeline p, u32* r, u32* b, u32* s, u32* l) { return 0; }
int d1vk_depth_bounds(void) { return 0; }
int d1vk_cache_control(void) { return 1; }

static int modules, probes, builds, cached, block, fail;
static pthread_barrier_t gate;

static VkResult VKAPI_CALL module(VkDevice dev, const VkShaderModuleCreateInfo* ci,
                                  const VkAllocationCallbacks* a, VkShaderModule* m) {
    assert(ci->codeSize == 40 && ci->pCode[0] == 0x07230203);
    *m = (VkShaderModule)(uintptr_t)++modules;
    return VK_SUCCESS;
}
static void VKAPI_CALL destroy(VkDevice dev, VkShaderModule m, const VkAllocationCallbacks* a) {
    modules--;
}
static VkResult VKAPI_CALL build(VkDevice dev, VkPipelineCache pc, u32 count,
                                 const VkGraphicsPipelineCreateInfo* ci,
                                 const VkAllocationCallbacks* a, VkPipeline* p) {
    assert(count == 1 && ci->stageCount == 3);
    assert(ci->pInputAssemblyState->topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    if (ci->flags & VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT) {
        probes++;
        if (!cached) return VK_PIPELINE_COMPILE_REQUIRED;
    } else builds++;
    if (block) {
        pthread_barrier_wait(&gate);
        pthread_barrier_wait(&gate);
    }
    if (fail) return VK_ERROR_UNKNOWN;
    *p = (VkPipeline)(uintptr_t)71;
    return VK_SUCCESS;
}
PFN_vkCreateShaderModule vkCreateShaderModule = module;
PFN_vkDestroyShaderModule vkDestroyShaderModule = destroy;
PFN_vkCreateGraphicsPipelines vkCreateGraphicsPipelines = build;

int main(void) {
    char dir[] = "prewarm-test-XXXXXX";
    assert(mkdtemp(dir));
    snprintf(warm.path, sizeof warm.path, "%s/pipelines.bin.warm", dir);
    warm.header.version = 1;
    u32 vs[] = {0x07230203, 0x00010500, 0x00D1D100, 2, 0, (5u << 16) | SpvOpEntryPoint, 0, 1, 0x6e69616d, 0};
    u32 ps[10], gs[10];
    memcpy(gs, vs, sizeof vs); gs[6] = 3;
    memcpy(ps, vs, sizeof vs); ps[6] = 4;
    ShaderEnt vm = {.module = vs, .spirv = vs, .spirv_words = 10};
    ShaderEnt pm = {.module = vs, .crop_module = ps, .crop_spirv = ps, .crop_spirv_words = 10};
    D.ngs = 1;
    D.gs[0].m = (VkShaderModule)gs;
    D.gs[0].code = gs;
    D.gs[0].words = 10;
    PipeKey key = {.vs = vs, .gs = gs, .ps = ps, .state = {.topo_class = 2}};
    prewarm_learn(&key, &vm, &pm, WARM_MIN_NS - 1);
    assert(!warm.n);
    prewarm_learn(&key, &vm, &pm, WARM_MIN_NS * 2);
    WarmRecipe* r = warm.learned[0];
    assert(warm.n == 1 && warm_valid(r, warm_size(r)));
    vs[0] = 0;
    assert(r->data[0] == 0x07230203);
    vs[0] = 0x07230203;
    r->words[1] = UINT32_MAX;
    assert(!warm_valid(r, sizeof *r + 120));
    r->words[1] = 10;
    r->state.topo_class = 3;
    assert(!warm_valid(r, warm_size(r)));
    r->state.topo_class = 2;
    r->data[5] = 0;
    assert(!warm_valid(r, warm_size(r)));
    r->data[5] = vs[5];
    prewarm_save();
    struct stat st;
    assert(!stat(warm.path, &st) && !(st.st_mode & 077));
    warm.header.driver++;
    assert(!warm_load());
    warm.header.driver--;
    assert(!truncate(warm.path, st.st_size - 1) && !warm_load());
    warm.dirty = 1;
    prewarm_save();
    int fd = open(warm.path, O_WRONLY);
    assert(fd >= 0 && pwrite(fd, "!", 1, st.st_size - 1) == 1);
    close(fd);
    assert(!warm_load());
    warm.dirty = 1;
    prewarm_save();

    // An unrelated demand during file I/O cancels replay without waiting.
    struct PipeEnt entry = {.key = key};
    warm.count = -1;
    assert(!prewarm_claim(&entry, &vm, &pm));
    prewarm_worker(NULL);
    assert(!warm.count && !probes);
    // Reuse a completed driver hit with different handles but identical code.
    warm.count = -1;
    cached = 1;
    prewarm_worker(NULL);
    assert(warm.count == 1 && warm.ready == 1 && !modules && probes == 1 && !builds);
    vm.module = key.vs = &vm;
    entry.key = key;
    entry.key.state.depth = VK_FORMAT_D32_SFLOAT;
    assert(!prewarm_claim(&entry, &vm, &pm));
    entry.key = key;
    ps[3]++;
    assert(!prewarm_claim(&entry, &vm, &pm));
    ps[3]--;
    struct PipeEnt* pending;
    assert(!get_pipeline(&key, &vm, &pm, &pending) && pending);
    assert(pipe_resolve(pending, &vm, &pm) == (VkPipeline)(uintptr_t)71);
    assert(get_pipeline(&key, &vm, &pm, &pending) == (VkPipeline)(uintptr_t)71 && !pending);
    assert(warm.hits == 1 && probes == 1 && !builds && !D.pipe_waits);
    free(warm.items[0].recipe);

    // Demand during replay adopts the existing job. Failed replay must fall
    // back to a real build using the demand modules, preserving the draw.
    warm.items[0] = (WarmItem){0};
    warm.count = -1;
    cached = 0;
    block = fail = 1;
    pthread_t worker;
    assert(!pthread_barrier_init(&gate, NULL, 2));
    assert(!pthread_create(&worker, NULL, prewarm_worker, NULL));
    pthread_barrier_wait(&gate);
    assert(prewarm_claim(&entry, &vm, &pm) && warm.late == 1);
    pthread_barrier_wait(&gate);
    pthread_join(worker, NULL);
    pthread_barrier_destroy(&gate);
    assert(!modules && probes == 2 && builds == 1 && warm.failed == 1);
    block = fail = 0;
    assert(pipe_resolve(&entry, &vm, &pm) && builds == 2 && D.pipe_sync == 1);
    free(warm.items[0].recipe);
    warm.count = 0;
    for (int i = 1; i <= WARM_MAX + 4; i++) {
        vs[3] = i + 2;
        prewarm_learn(&key, &vm, &pm, WARM_MIN_NS * i);
    }
    assert(warm.n == WARM_MAX && warm.cost[0] == WARM_MIN_NS * (WARM_MAX + 4));
    prewarm_save();
    assert(warm_load() == WARM_MAX);
    for (int i = 0; i < WARM_MAX; i++) {
        free(warm.learned[i]);
        free(warm.items[i].recipe);
    }
    assert(!unlink(warm.path) && !rmdir(dir));
    free(D.pt);
    puts("pipeline prewarm: ok");
}
