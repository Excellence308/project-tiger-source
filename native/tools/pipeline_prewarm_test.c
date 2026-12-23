// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic handles and SPIR-V envelopes. No guest, driver or device needed.
// Pause a real save immediately after the snapshot, before its first write.
#define _GNU_SOURCE
#include <stdlib.h>
static int snapshot_open(char* path);
#define mkstemp snapshot_open
#include "../src/draw.c"
#undef mkstemp
#include <assert.h>

u64 d1_tsc_freq(void) { return 0; }
void d1_log(const char* fmt, ...) {}
int d1vk_pipe_fs_stats(VkPipeline p, u32* r, u32* b, u32* s, u32* l) { return 0; }
int d1vk_depth_bounds(void) { return 0; }
int d1vk_cache_control(void) { return 1; }

static _Atomic int modules, next_module, probes, builds, destroyed_pipes;
static int cached, block, fail;
static VkPipelineCreationFeedbackFlags feedback;
static pthread_barrier_t gate;
static int pause_save;
static int snapshot_open(char* path) {
    if (pause_save) {
        pthread_barrier_wait(&gate);
        pthread_barrier_wait(&gate);
    }
    return mkstemp(path);
}
static void* save_worker(void* arg) {
    prewarm_save();
    return NULL;
}
static void* hint_worker(void* arg) {
    prewarm_hint_run(arg);
    return NULL;
}

static VkResult VKAPI_CALL module(VkDevice dev, const VkShaderModuleCreateInfo* ci,
                                  const VkAllocationCallbacks* a, VkShaderModule* m) {
    assert((ci->codeSize == 40 || ci->codeSize == (64u << 10)) && ci->pCode[0] == 0x07230203);
    modules++;
    *m = (VkShaderModule)(uintptr_t)++next_module;
    return VK_SUCCESS;
}
static void VKAPI_CALL destroy(VkDevice dev, VkShaderModule m, const VkAllocationCallbacks* a) {
    modules--;
}
static void VKAPI_CALL destroy_pipe(VkDevice dev, VkPipeline p, const VkAllocationCallbacks* a) {
    assert(p);
    destroyed_pipes++;
}
static VkResult VKAPI_CALL build(VkDevice dev, VkPipelineCache pc, u32 count,
                                 const VkGraphicsPipelineCreateInfo* ci,
                                 const VkAllocationCallbacks* a, VkPipeline* p) {
    assert(count == 1 && (ci->stageCount == 2 || ci->stageCount == 3));
    assert(ci->pInputAssemblyState->topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    assert(ci->layout == D.pl && pc == D.pcache);
    if (pc) {
        const VkPipelineRenderingCreateInfo* ri = ci->pNext;
        const VkPipelineCreationFeedbackCreateInfo* report = ri->pNext;
        assert(report && report->sType == VK_STRUCTURE_TYPE_PIPELINE_CREATION_FEEDBACK_CREATE_INFO);
        report->pPipelineCreationFeedback->flags = feedback;
    }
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
PFN_vkDestroyPipeline vkDestroyPipeline = destroy_pipe;
PFN_vkCreateGraphicsPipelines vkCreateGraphicsPipelines = build;

// Simulate process boundaries only once both replay workers have finished.
static void reset_session(void) {
    prewarm_hint_reset();
    for (int i = 0; i < warm.count; i++) {
        warm_free(warm.items[i].recipe);
        warm.items[i] = (WarmItem){0};
    }
    for (int i = 0; i < warm.n; i++) warm_free(warm.learned[i].recipe);
    warm.nwait = warm.hidden = warm.n = warm.next = warm.have_early = warm.dirty = 0;
    warm.usage_changed = warm.saved = warm.saved_kib = warm.shared_kib = 0;
    warm.bytes = warm.count = 0;
    warm.retained = warm.rejected = warm.ready = warm.failed = 0;
    warm.pauses = warm.hits = warm.late = warm.skipped = warm.compiled = 0;
    probes = builds = destroyed_pipes = 0;
    memset(warm.early, 0, sizeof warm.early);
}

int main(void) {
    alarm(30);
    char dir[] = "prewarm-test-XXXXXX";
    assert(mkdtemp(dir));
    snprintf(warm.path, sizeof warm.path, "%s/pipelines.bin.warm", dir);
    warm.header.version = WARM_VERSION;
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
    // Driver hits can be expensive too. Exercise the exact threshold
    // without a scheduler-dependent sleep, and keep failed builds out.
    struct PipeEnt direct = {.key = key};
    assert(!pipe_demand_finish(&direct, &vm, &pm, WARM_MIN_NS));
    assert(!warm.n);
    direct.p = (VkPipeline)(uintptr_t)71;
    assert(pipe_demand_finish(&direct, &vm, &pm, WARM_MIN_NS - 1));
    assert(!warm.n);
    assert(pipe_demand_finish(&direct, &vm, &pm, WARM_MIN_NS));
    assert(warm.n == 1 && warm.nwait == 1 && !D.pipe_waits);
    memset(D.pipe_mru, 0, sizeof D.pipe_mru);
    reset_session();
    D.pcache_readonly = 1;
    prewarm_learn(&key, &vm, &pm, WARM_MIN_NS, 0);
    assert(!warm.n);
    D.pcache_readonly = 0;
    prewarm_learn(&key, &vm, &pm, WARM_MIN_NS - 1, 0);
    assert(!warm.n);
    prewarm_learn(&key, &vm, &pm, WARM_MIN_NS * 2, 0);
    WarmRecipe* r = warm.learned[0].recipe;
    assert(warm.n == 1 && warm_valid(r, 0));
    vs[0] = 0;
    assert(r->stage[0]->data[0] == 0x07230203);
    vs[0] = 0x07230203;
    WarmRecord bad = {.words = {UINT32_MAX, 0, 0}};
    size_t budget = WARM_BYTES;
    assert(!warm_decode(&bad, sizeof bad, 0, &budget) && budget == WARM_BYTES);
    r->state.topo_class = 3;
    assert(!warm_valid(r, 0));
    r->state.topo_class = 2;
    r->stage[0]->data[5] = 0;
    assert(!warm_valid(r, 0));
    r->stage[0]->data[5] = vs[5];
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

    // A demand during file I/O suppresses only that build. A save while
    // loading must not truncate the existing journal.
    struct PipeEnt entry = {.key = key};
    reset_session();
    warm.count = -1;
    assert(!prewarm_claim(&entry, &vm, &pm));
    assert(warm.count == -1);
    vs[3]++;
    prewarm_learn(&key, &vm, &pm, WARM_MIN_NS, 0);
    prewarm_save();
    assert(warm.dirty);
    prewarm_worker(NULL);
    assert(warm.count == 1 && warm.skipped == 1 && !probes);
    prewarm_save();
    reset_session();
    vs[3]--;
    // Reuse a completed driver hit with different handles but identical code.
    warm.count = -1;
    vs[3]++;
    assert(!prewarm_claim(&entry, &vm, &pm));
    vs[3]--;
    cached = 1;
    prewarm_worker(NULL);
    assert(warm.count == 2 && warm.skipped == 1 && warm.ready == 1 && !modules && probes == 1 && !builds);
    vm.module = key.vs = &vm;
    entry.key = key;
    entry.key.state.depth = VK_FORMAT_D32_SFLOAT;
    assert(!prewarm_claim(&entry, &vm, &pm));
    entry.key = key;
    ps[3]++;
    assert(!prewarm_claim(&entry, &vm, &pm));
    ps[3]--;
    struct PipeEnt* pending;
    // Neither the first ready replay nor the subsequent table hit should
    // force the rest of the render pass through the deferred draw queue.
    assert(get_pipeline(&key, &vm, &pm, &pending) == (VkPipeline)(uintptr_t)71 && !pending);
    assert(get_pipeline(&key, &vm, &pm, &pending) == (VkPipeline)(uintptr_t)71 && !pending);
    assert(warm.hits == 1 && probes == 1 && !builds && !D.pipe_waits);
    reset_session();

    // Force both workers into the driver together, even on a small CI host.
    // Neither may hold the job mutex during the call or take the same job.
    warm.count = warm_load();
    assert(warm.count == 2);
    struct PipeJob demand = {0};
    g_pj_head = g_pj_tail = &demand;
    warm_replay(&warm);
    assert(!warm.next && !probes); // the helper yields to queued demand
    pthread_t worker;
    assert(!pthread_create(&worker, NULL, warm_replay, NULL));
    while (!warm.pauses) sched_yield();
    // An exact match remains available for real demand during the pause.
    assert(!prewarm_claim(&entry, &vm, &pm));
    pthread_mutex_lock(&g_pj_m);
    assert(!warm.next && !probes);
    g_pj_head = g_pj_tail = NULL;
    pthread_mutex_unlock(&g_pj_m);
    pipe_publish(&demand, VK_NULL_HANDLE);
    assert(!pthread_join(worker, NULL));
    assert(warm.skipped == 1 && warm.ready == 1 && probes == 1);
    // Demand won the race without a replay hit. Rank the recipe ahead of
    // unused entries even if the driver's own cache made it cheap to create.
    WarmRecipe* ranked[2];
    warm_candidates(ranked, warm.count);
    assert(!warm.hits && !warm.late && warm.usage_changed);
    assert(ranked[0]->stage[0]->data[3] == vs[3] && ranked[1]->stage[0]->data[3] != vs[3]);
    reset_session();
    warm.count = warm_load();
    assert(warm.count == 2);
    block = 1;
    assert(!pthread_barrier_init(&gate, NULL, 2));
    assert(!pthread_create(&worker, NULL, warm_replay, &warm));
    warm_replay(NULL);
    assert(!pthread_join(worker, NULL));
    assert(!pthread_barrier_destroy(&gate));
    assert(!modules && probes == 2 && warm.items[0].job.p && warm.items[1].job.p);
    reset_session();

    // Demand during replay adopts the existing job. Failed replay must fall
    // back to a real build using the demand modules, preserving the draw.
    prewarm_learn(&key, &vm, &pm, WARM_MIN_NS, 0);
    prewarm_save();
    reset_session();
    warm.count = -1;
    cached = 0;
    block = fail = 1;
    assert(!pthread_barrier_init(&gate, NULL, 2));
    assert(!pthread_create(&worker, NULL, prewarm_worker, NULL));
    pthread_barrier_wait(&gate);
    assert(prewarm_claim(&entry, &vm, &pm) && warm.late == 1);
    pthread_barrier_wait(&gate);
    pthread_join(worker, NULL);
    pthread_barrier_destroy(&gate);
    assert(!modules && probes == 1 && builds == 1 && warm.failed == 1 && warm.compiled == 1);
    block = fail = 0;
    assert(pipe_resolve(&entry, &vm, &pm) && builds == 2 && D.pipe_sync == 1);
    reset_session();

    // Resolving an already-finished expensive worker job must record the
    // actual driver cost without manufacturing a draw-thread wait. Visible
    // waits rank ahead of even a much more expensive hidden build.
    struct PipeEnt ready = {.key = key, .job = calloc(1, sizeof(struct PipeJob))};
    assert(ready.job);
    ready.job->build_ns = WARM_MIN_NS * 50;
    pipe_publish(ready.job, (VkPipeline)(uintptr_t)72);
    assert(pipe_resolve(&ready, &vm, &pm) && !ready.job && !D.pipe_waits);
    assert(warm.n == 1 && warm.hidden == 1 && !warm.retained);
    vs[3]++;
    prewarm_learn(&key, &vm, &pm, WARM_MIN_NS, 2 * WARM_MIN_NS);
    assert(warm.n == 2 && warm.retained == 1 && warm.hidden == 1);
    assert(warm.learned[0].recipe->stage[0]->data[3] == vs[3] && warm.learned[0].cost == WARM_MIN_NS);
    prewarm_save();
    reset_session();
    warm.count = warm_load();
    assert(warm.count == 2 && warm.items[0].recipe->stage[0]->data[3] == vs[3]);
    warm_replay(NULL);
    vs[3]--;
    assert(prewarm_claim(&entry, &vm, &pm) && pipe_resolve(&entry, &vm, &pm));
    assert(warm.hits == 1 && !D.pipe_waits && !warm.n);
    reset_session();

    // Two sessions with new cold keys must not alternate eviction at the
    // old limit. All 33 are ready without another demand compile or wait.
    for (int i = 0; i < 32; i++) {
        vs[3] = i + 2;
        prewarm_learn(&key, &vm, &pm, WARM_MIN_NS * (i + 1), 0);
    }
    prewarm_save();
    reset_session();
    warm.count = warm_load();
    assert(warm.count == 32);
    vs[3]++;
    prewarm_learn(&key, &vm, &pm, WARM_MIN_NS * 33, 0);
    prewarm_save();
    reset_session();
    warm.count = -1;
    prewarm_worker(NULL);
    assert(!modules && warm.count == 33 && builds == 33);
    for (int i = 0; i < 33; i++) {
        vs[3] = i + 2;
        assert(prewarm_claim(&entry, &vm, &pm));
        assert(pipe_resolve(&entry, &vm, &pm));
    }
    assert(!D.pipe_waits && builds == 33 && warm.hits == 33);
    reset_session();

    for (int i = 1; i <= WARM_MAX + 4; i++) {
        vs[3] = i + 2;
        prewarm_learn(&key, &vm, &pm, WARM_MIN_NS * i, 0);
    }
    assert(warm.n == WARM_MAX && warm.learned[0].cost == WARM_MIN_NS * (WARM_MAX + 4) && warm.rejected == 4);
    prewarm_save();
    assert(warm.saved == WARM_MAX && !warm.budget_skips);
    reset_session();
    warm.count = warm_load();
    assert(warm.count == WARM_MAX && warm.items[WARM_MAX - 1].recipe->stage[0]->data[3] == 7);
    // Fill all slots and save before any demand. A late hit on the oldest
    // recipe should bring it back on the next save without new waits.
    for (int i = 1; i <= WARM_MAX; i++) {
        vs[3] = WARM_MAX + 6 + i;
        prewarm_learn(&key, &vm, &pm, WARM_MIN_NS * i, 0);
    }
    prewarm_save();
    assert(warm.saved == WARM_MAX && warm.budget_skips == WARM_MAX);
    D.pcache = (VkPipelineCache)(uintptr_t)1;
    D.pl = (VkPipelineLayout)(uintptr_t)2;
    feedback = VK_PIPELINE_CREATION_FEEDBACK_VALID_BIT | VK_PIPELINE_CREATION_FEEDBACK_APPLICATION_PIPELINE_CACHE_HIT_BIT;
    cached = 1;
    warm_replay(NULL);
    vs[3] = 7;
    assert(prewarm_claim(&entry, &vm, &pm) && pipe_resolve(&entry, &vm, &pm));
    assert(D.pcache_created == WARM_MAX && D.pcache_hits == WARM_MAX && !D.pcache_required);
    prewarm_save();
    reset_session();
    warm.count = warm_load();
    assert(warm.count == WARM_MAX && warm.items[0].recipe->stage[0]->data[3] == WARM_MAX * 2 + 6);
    assert(warm.items[1].recipe->stage[0]->data[3] == 7);
    // Valid internal hits, invalid feedback and compile requests are distinct.
    feedback = VK_PIPELINE_CREATION_FEEDBACK_VALID_BIT;
    assert(warm_create(warm.items[0].recipe));
    cached = 0;
    feedback = VK_PIPELINE_CREATION_FEEDBACK_APPLICATION_PIPELINE_CACHE_HIT_BIT;
    assert(warm_create(warm.items[0].recipe));
    assert(D.pcache_created == WARM_MAX + 2 && D.pcache_feedback == WARM_MAX + 1);
    assert(D.pcache_hits == WARM_MAX && D.pcache_required == 1 && builds == 1);
    reset_session();

    // Evict every pinned recipe while a save is paused. The old snapshot
    // must be complete, then a second save must pick up the new waits.
    for (int i = 0; i < WARM_MAX; i++) {
        vs[3] = i + 2;
        prewarm_learn(&key, &vm, &pm, 0, WARM_MIN_NS * (i + 1));
    }
    assert(warm.hidden == WARM_MAX && !warm.retained);
    pause_save = 1;
    assert(!pthread_barrier_init(&gate, NULL, 2));
    assert(!pthread_create(&worker, NULL, save_worker, NULL));
    pthread_barrier_wait(&gate);
    for (int i = 0; i < WARM_MAX; i++) {
        vs[3] = i + 2 + WARM_MAX;
        prewarm_learn(&key, &vm, &pm, WARM_MIN_NS, 0);
    }
    assert(warm.nretired == WARM_MAX && warm.retained == WARM_MAX && !warm.hidden);
    pthread_barrier_wait(&gate);
    assert(!pthread_join(worker, NULL));
    assert(!pthread_barrier_destroy(&gate));
    pause_save = 0;
    assert(warm.dirty && !warm.nretired);
    warm.count = warm_load();
    assert(warm.count == WARM_MAX && warm.items[0].recipe->stage[0]->data[3] == WARM_MAX + 1);
    prewarm_save();
    assert(!warm.dirty);
    reset_session();
    warm.count = warm_load();
    assert(warm.count == WARM_MAX && warm.items[0].recipe->stage[0]->data[3] == WARM_MAX + 2);
    reset_session();

    // A single large shader can exceed the old 256 KiB ceiling. The byte
    // budget must still cap both the learned set and the persisted journal.
    u32* big = malloc(WARM_WORDS * sizeof *big);
    assert(big);
    memcpy(big, vs, sizeof vs);
    for (size_t i = 10; i < WARM_WORDS; i++) big[i] = 1u << 16; // OpNop
    vm.spirv = big;
    // A 64 KiB VS and one GS shared by 768 distinct pixel shaders would
    // need over 48 MiB as flat records. Both sets must store each once.
    enum { variants = 768 };
    vm.spirv_words = 16u << 10;
    for (int i = 0; i < variants; i++) {
        ps[3] = i + 2;
        prewarm_learn(&key, &vm, &pm, 0, WARM_MIN_NS);
    }
    size_t learned = warm.bytes;
    assert(warm.n == variants && learned < (256u << 10) && !warm.rejected);
    // Same bytes under a new handle, now with a visible wait. Promote
    // without duplicating the recipe or discarding any other key.
    vm.module = key.vs = big;
    prewarm_learn(&key, &vm, &pm, 5 * WARM_MIN_NS, 0);
    assert(warm.retained == 1 && warm.hidden == variants - 1 && warm.bytes == learned);
    assert(warm.learned[0].recipe->stage[2]->data[3] == ps[3]);
    prewarm_save();
    assert(warm.saved == variants && warm.shared_kib >= 64 * (variants - 1));
    assert(!stat(warm.path, &st) && st.st_size < (256 << 10));
    reset_session();
    prewarm_worker(NULL);
    assert(warm.count == variants && warm.ready == variants && !modules);
    r = warm.items[0].recipe;
    assert(r->stage[0]->refs == variants && r->stage[1]->refs == variants && r->stage[2]->refs == 1);
    entry = (struct PipeEnt){.key = key};
    for (int i = 0; i < variants; i++) {
        ps[3] = i + 2;
        assert(prewarm_claim(&entry, &vm, &pm) && entry.p && !entry.job);
    }
    ps[3]++;
    assert(!prewarm_claim(&entry, &vm, &pm) && warm.hits == variants);
    // Forward/self references and trailing bytes are invalid, even when
    // the earlier references resolve. No leaked refs or budget on failure.
    bad = (WarmRecord){.state = key.state, .words = {WARM_REF, WARM_REF, WARM_REF | variants}};
    assert(!warm_decode(&bad, sizeof bad, variants, &budget));
    bad.words[2] = WARM_REF;
    assert(!warm_decode(&bad, sizeof bad + 4, variants, &budget));
    assert(r->stage[0]->refs == variants && r->stage[1]->refs == variants && budget == WARM_BYTES);
    reset_session();
    // The first record's inline bytes are identical to v1. A v1 reader
    // path must accept that record and reject the v2 references following it.
    fd = open(warm.path, O_WRONLY);
    u32 legacy = 1;
    assert(fd >= 0 && pwrite(fd, &legacy, sizeof legacy, 0) == sizeof legacy && !close(fd));
    warm.count = warm_load();
    assert(warm.count == 1 && warm.items[0].recipe->stage[2]->data[3] == variants + 1);
    reset_session();

    vm.spirv_words = WARM_WORDS;
    prewarm_learn(&key, &vm, &pm, WARM_MIN_NS, 0);
    assert(!warm.n && warm.rejected == 1); // GS + PS exceed the combined limit
    vm.spirv_words -= 20;
    size_t bytes = sizeof(WarmRecipe) + sizeof(WarmStage) + 4 * vm.spirv_words;
    size_t common = 2 * sizeof(WarmStage) + 80;
    int limit = (WARM_BYTES - common) / bytes;
    for (int i = 0; i <= limit; i++) {
        big[3] = i + 2;
        prewarm_learn(&key, &vm, &pm, WARM_MIN_NS * (i + 2), 0);
    }
    big[3]++;
    prewarm_learn(&key, &vm, &pm, WARM_MIN_NS, 0);
    assert(warm.n == limit && warm.bytes == common + bytes * limit && warm.rejected == 3);
    assert(warm.learned[0].recipe->stage[1]->active == limit);
    // A cheap state variant shares all stages. Dropping it would still
    // leave too little room for another shader. Roll the trial eviction
    // back without changing the ranking or any stage charges.
    big[3]--;
    PipeKey variant = key;
    variant.state.depth = VK_FORMAT_D32_SFLOAT;
    prewarm_learn(&variant, &vm, &pm, WARM_MIN_NS, 0);
    assert(warm.n == limit + 1 && warm.bytes == common + bytes * limit + sizeof(WarmRecipe));
    big[3]++;
    prewarm_learn(&key, &vm, &pm, 2 * WARM_MIN_NS, 0);
    assert(warm.rejected == 4 && warm.n == limit + 1);
    assert(warm.learned[limit].recipe->stage[0]->active == 2);
    assert(warm.learned[limit].recipe->stage[1]->active == limit + 1);
    prewarm_save();
    reset_session();
    warm.count = warm_load();
    assert(warm.count == limit + 1 && warm.items[limit - 1].recipe->stage[0]->data[3] == 3);
    assert(warm.items[limit].recipe->stage[0] == warm.items[0].recipe->stage[0]);
    reset_session();
    free(big);

    // Feedback-loop flags in PipeState.depth_clamp (bits 1 and 2) must validate
    // when D.feedback_loop_ok is enabled, reject when disabled, and never
    // truncate subsequent recipes in a saved journal.
    vm.spirv = vs;
    vm.spirv_words = 10;
    vm.module = key.vs = vs;
    pm.crop_module = key.ps = ps;
    key.gs = gs;
    D.depth_clamp_ok = 1;
    D.feedback_loop_ok = 0;
    warm.header.depth_clamp = 1;
    PipeKey fb_key = key;
    fb_key.state.depth_clamp = 2;
    prewarm_learn(&fb_key, &vm, &pm, WARM_MIN_NS, 0);
    assert(warm.n == 1 && !warm_valid(warm.learned[0].recipe, 0));
    D.feedback_loop_ok = 1;
    assert(warm_valid(warm.learned[0].recipe, 0));
    warm.learned[0].recipe->state.depth_clamp = 4;
    assert(warm_valid(warm.learned[0].recipe, 0));
    warm.learned[0].recipe->state.depth_clamp = 7;
    assert(warm_valid(warm.learned[0].recipe, 0));
    D.depth_clamp_ok = 0;
    assert(!warm_valid(warm.learned[0].recipe, 0)); // bit 0 requires depth_clamp_ok
    warm.learned[0].recipe->state.depth_clamp = 6;
    assert(warm_valid(warm.learned[0].recipe, 0));
    D.depth_clamp_ok = 1;
    warm.learned[0].recipe->state.depth_clamp = 8;
    assert(!warm_valid(warm.learned[0].recipe, 0)); // undefined bit always rejected
    reset_session();
    u16 dc_seq[5] = {0, 1, 2, 4, 7};
    for (int i = 0; i < 5; i++) {
        vs[3] = (u32)(20 + i);
        fb_key = key;
        fb_key.state.depth_clamp = dc_seq[i];
        prewarm_learn(&fb_key, &vm, &pm, WARM_MIN_NS * (5 - i), 0);
    }
    prewarm_save();
    assert(warm.saved == 5);
    reset_session();
    cached = 1;
    warm.count = -1;
    prewarm_worker(NULL);
    assert(warm.count == 5 && warm.ready == 5 && !warm.failed && !modules);
    for (int i = 0; i < 5; i++) {
        vs[3] = (u32)(20 + i);
        fb_key = key;
        fb_key.state.depth_clamp = dc_seq[i];
        struct PipeEnt e = {.key = fb_key};
        assert(prewarm_claim(&e, &vm, &pm) && e.p && !e.job);
    }
    assert(warm.hits == 5);
    reset_session();

    // Reader-side speculative pipeline lookahead: works even with warm.count == 0,
    // deduplicates via reader MRU/seen table and startup warm.items, promotes
    // adopted in-flight hints ahead of queued hints, falls back cleanly on build
    // failure, and bounds unclaimed ready pipelines without leaks.
    unsetenv("D1_SYNC_PIPELINES");
    unsetenv("D1_NO_PIPELINE_LOOKAHEAD");
    ShaderEnt hvm = {.module = vs, .spirv = vs, .spirv_words = 10};
    ShaderEnt hpm = {.module = ps, .spirv = ps, .spirv_words = 10};
    PipeKey hkey = {.vs = vs, .ps = ps, .state = {.topo_class = 2}};
    cached = 0;
    vs[3] = 100;
    prewarm_hint(&hkey.state, &hvm, &hpm);
    prewarm_hint(&hkey.state, &hvm, &hpm); // MRU hit
    assert(hint.queued == 1 && hint.live == 1 && hint.inflight == 1);
    pthread_mutex_lock(&g_pj_m);
    struct PipeJob* hj = prewarm_hint_pop_locked();
    pthread_mutex_unlock(&g_pj_m);
    assert(hj != NULL);
    prewarm_hint_run(hj);
    assert(!modules && hint.inflight == 0 && hint.nready == 1 && hint.compiled == 1);
    struct PipeEnt hent = {.key = hkey};
    assert(prewarm_claim(&hent, &hvm, &hpm) && hent.p == (VkPipeline)(uintptr_t)71 && !hent.job);
    assert(hint.hits == 1 && hint.live == 0 && hint.nready == 0);
    reset_session();

    // In-flight adoption promotes h2 ahead of queued h1; pipe_resolve joins and frees h2.
    u32 vs2[10];
    memcpy(vs2, vs, sizeof vs);
    vs[3] = 101;
    vs2[3] = 102;
    ShaderEnt hvm2 = {.module = vs2, .spirv = vs2, .spirv_words = 10};
    PipeKey hkey2 = {.vs = vs2, .ps = ps, .state = {.topo_class = 2}};
    prewarm_hint(&hkey.state, &hvm, &hpm);
    prewarm_hint(&hkey2.state, &hvm2, &hpm);
    assert(hint.queued == 2 && hint.inflight == 2);
    struct PipeEnt hent2 = {.key = hkey2};
    assert(prewarm_claim(&hent2, &hvm2, &hpm) && !hent2.p && hent2.job && hint.late == 1);
    pthread_mutex_lock(&g_pj_m);
    struct PipeJob* first_pop = prewarm_hint_pop_locked();
    struct PipeJob* second_pop = prewarm_hint_pop_locked();
    pthread_mutex_unlock(&g_pj_m);
    assert(first_pop == hent2.job && second_pop != NULL && second_pop != first_pop);
    block = 1;
    assert(!pthread_barrier_init(&gate, NULL, 2));
    assert(!pthread_create(&worker, NULL, hint_worker, first_pop));
    pthread_barrier_wait(&gate);
    pthread_barrier_wait(&gate);
    assert(pipe_resolve(&hent2, &hvm2, &hpm) == (VkPipeline)(uintptr_t)71 && !hent2.job);
    assert(!pthread_join(worker, NULL));
    assert(!pthread_barrier_destroy(&gate));
    block = 0;
    prewarm_hint_run(second_pop);
    hent = (struct PipeEnt){.key = hkey};
    assert(prewarm_claim(&hent, &hvm, &hpm) && hent.p == (VkPipeline)(uintptr_t)71);
    assert(!modules && hint.inflight == 0 && hint.live == 0);
    reset_session();

    // Startup warm.items suppresses duplicate reader hints.
    vs[3] = 103;
    prewarm_learn(&hkey, &hvm, &hpm, WARM_MIN_NS, 0);
    prewarm_save();
    reset_session();
    warm.count = warm_load();
    assert(warm.count == 1);
    prewarm_hint(&hkey.state, &hvm, &hpm);
    assert(hint.queued == 0 && hint.live == 0);
    reset_session();

    // Failed speculative hint returns 0 on claim without poisoning slot.
    vs[3] = 104;
    fail = 1;
    prewarm_hint(&hkey.state, &hvm, &hpm);
    pthread_mutex_lock(&g_pj_m);
    hj = prewarm_hint_pop_locked();
    pthread_mutex_unlock(&g_pj_m);
    assert(hj != NULL);
    prewarm_hint_run(hj);
    fail = 0;
    hent = (struct PipeEnt){.key = hkey};
    assert(!prewarm_claim(&hent, &hvm, &hpm) && !hent.p && !hent.job && hint.live == 0);
    reset_session();

    // Ready list eviction bounds unclaimed hints and destroys their VkPipelines.
    cached = 1;
    for (int i = 0; i < HINT_MAX_READY + 10; i++) {
        hkey.state.target_mask = (u32)(i & 0xf);
        hkey.state.blend[0] = (u32)(i + 1); // distinct PipeState per hint
        prewarm_hint(&hkey.state, &hvm, &hpm);
        pthread_mutex_lock(&g_pj_m);
        hj = prewarm_hint_pop_locked();
        pthread_mutex_unlock(&g_pj_m);
        assert(hj != NULL);
        prewarm_hint_run(hj);
    }
    assert(hint.nready == HINT_MAX_READY && hint.evicted == 10 && destroyed_pipes == 10);
    reset_session();
    assert(destroyed_pipes == 0 && hint.nready == 0 && hint.live == 0);

    assert(!unlink(warm.path) && !rmdir(dir));
    free(D.pt);
    puts("pipeline prewarm: ok");
}
