// SPDX-License-Identifier: GPL-2.0-or-later
// Offline verification for VK_EXT_extended_dynamic_state3 (EDS3) and
// VK_EXT_graphics_pipeline_library (GPL) stage caching, fast-link, and async LTO upgrade.
#ifdef NDEBUG
#error This standalone regression requires assertions; compile with -UNDEBUG.
#endif
#define _GNU_SOURCE
#include "../src/draw.c"
#include <assert.h>
#include <unistd.h>

#define X(n) PFN_##n n;
FUNCS(X)
#undef X

void d1_log(const char* fmt, ...) { (void)fmt; }
u64 d1_tsc_freq(void) { return 0; }
int d1vk_depth_bounds(void) { return 0; }
int d1vk_cache_control(void) { return 1; }
int d1vk_bias_clamp(void) { return 0; }
int d1_render_height(void) { return 1080; }
u32 d1vk_find_mem(u32 bits, VkMemoryPropertyFlags want) { (void)bits; (void)want; return 0; }
void d1_geo_drop(u64 addr, u64 len) { (void)addr; (void)len; }

// --- Mock EDS3 command-buffer state recorder ---
static int m_wmask_calls, m_ben_calls, m_beq_calls;
static u32 m_last_wmask_cnt, m_last_ben_cnt, m_last_beq_cnt;
static VkColorComponentFlags m_wmask[8];
static VkBool32 m_ben[8];
static VkColorBlendEquationEXT m_beq[8];

static void VKAPI_CALL mock_noop_vp(VkCommandBuffer cb, u32 f, u32 c, const VkViewport* v) { (void)cb; (void)f; (void)c; (void)v; }
static void VKAPI_CALL mock_noop_sc(VkCommandBuffer cb, u32 f, u32 c, const VkRect2D* r) { (void)cb; (void)f; (void)c; (void)r; }
static void VKAPI_CALL mock_noop_u32(VkCommandBuffer cb, u32 v) { (void)cb; (void)v; }
static void VKAPI_CALL mock_noop_ff(VkCommandBuffer cb, VkFrontFace v) { (void)cb; (void)v; }
static void VKAPI_CALL mock_noop_topo(VkCommandBuffer cb, VkPrimitiveTopology v) { (void)cb; (void)v; }
static void VKAPI_CALL mock_noop_cmp(VkCommandBuffer cb, VkCompareOp v) { (void)cb; (void)v; }
static void VKAPI_CALL mock_noop_bias(VkCommandBuffer cb, float a, float b, float c) { (void)cb; (void)a; (void)b; (void)c; }
static void VKAPI_CALL mock_noop_bc(VkCommandBuffer cb, const float c[4]) { (void)cb; (void)c; }
static void VKAPI_CALL mock_noop_sop(VkCommandBuffer cb, VkStencilFaceFlags f, VkStencilOp a, VkStencilOp b, VkStencilOp c, VkCompareOp d) {
    (void)cb; (void)f; (void)a; (void)b; (void)c; (void)d;
}
static void VKAPI_CALL mock_noop_sf(VkCommandBuffer cb, VkStencilFaceFlags f, u32 v) { (void)cb; (void)f; (void)v; }

#ifdef VK_EXT_extended_dynamic_state3
static void VKAPI_CALL mock_set_wmask(VkCommandBuffer cb, u32 first, u32 count, const VkColorComponentFlags* masks) {
    (void)cb;
    assert(first == 0 && count > 0 && count <= 8);
    m_wmask_calls++;
    m_last_wmask_cnt = count;
    for (u32 i = 0; i < count; i++) m_wmask[i] = masks[i];
}
static void VKAPI_CALL mock_set_ben(VkCommandBuffer cb, u32 first, u32 count, const VkBool32* enables) {
    (void)cb;
    assert(first == 0 && count > 0 && count <= 8);
    m_ben_calls++;
    m_last_ben_cnt = count;
    for (u32 i = 0; i < count; i++) m_ben[i] = enables[i];
}
static void VKAPI_CALL mock_set_beq(VkCommandBuffer cb, u32 first, u32 count, const VkColorBlendEquationEXT* eqs) {
    (void)cb;
    assert(first == 0 && count > 0 && count <= 8);
    m_beq_calls++;
    m_last_beq_cnt = count;
    for (u32 i = 0; i < count; i++) m_beq[i] = eqs[i];
}
#endif

// --- Mock pipeline creator supporting monolithic + GPL libraries + fast/LTO links ---
static _Atomic u64 m_next_pipe = 1000;
static _Atomic int m_vi_builds, m_pre_builds, m_fs_builds, m_fo_builds;
static _Atomic int m_fast_links, m_lto_links, m_mono_builds;
static _Atomic int m_pcache_hit_lto;
static _Atomic int m_fail_gpl_link;
static _Atomic int m_last_eds3_dyn_seen;
static _Atomic int m_destroyed;
static _Atomic int m_stage_destroyed;
static _Atomic u64 m_next_mod = 0x50000;
static _Atomic int m_mod_created;

static VkResult VKAPI_CALL mock_create_shader_module(VkDevice dev, const VkShaderModuleCreateInfo* ci,
                                                     const VkAllocationCallbacks* a, VkShaderModule* out) {
    (void)dev; (void)a;
    assert(ci && ci->pCode && ci->codeSize >= 4);
    atomic_fetch_add(&m_mod_created, 1);
    *out = (VkShaderModule)(uintptr_t)atomic_fetch_add(&m_next_mod, 1);
    return VK_SUCCESS;
}
static pthread_mutex_t m_lto_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t m_lto_c = PTHREAD_COND_INITIALIZER;
static int m_lto_hold;

static void VKAPI_CALL mock_destroy_pipe(VkDevice dev, VkPipeline p, const VkAllocationCallbacks* a) {
    (void)dev; (void)a;
    assert(p != VK_NULL_HANDLE);
    if (((uintptr_t)p & 0x300000ull) == 0) atomic_fetch_add(&m_stage_destroyed, 1);
    atomic_fetch_add(&m_destroyed, 1);
}

static VkResult VKAPI_CALL mock_create_pipes(VkDevice dev, VkPipelineCache pc, u32 count,
                                             const VkGraphicsPipelineCreateInfo* ci,
                                             const VkAllocationCallbacks* a, VkPipeline* out) {
    (void)dev; (void)pc; (void)a;
    assert(count == 1);
#if defined(VK_EXT_graphics_pipeline_library) && defined(VK_KHR_pipeline_library)
    const VkBaseInStructure* pnext = (const VkBaseInStructure*)ci->pNext;
    const VkGraphicsPipelineLibraryCreateInfoEXT* gpl_ci = NULL;
    const VkPipelineLibraryCreateInfoKHR* link_ci = NULL;
    while (pnext) {
        if (pnext->sType == VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_LIBRARY_CREATE_INFO_EXT)
            gpl_ci = (const VkGraphicsPipelineLibraryCreateInfoEXT*)pnext;
        else if (pnext->sType == VK_STRUCTURE_TYPE_PIPELINE_LIBRARY_CREATE_INFO_KHR)
            link_ci = (const VkPipelineLibraryCreateInfoKHR*)pnext;
        pnext = pnext->pNext;
    }
    if (gpl_ci) {
        assert(ci->flags & VK_PIPELINE_CREATE_LIBRARY_BIT_KHR);
        assert(ci->flags & VK_PIPELINE_CREATE_RETAIN_LINK_TIME_OPTIMIZATION_INFO_BIT_EXT);
        if (ci->flags & VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT)
            return VK_PIPELINE_COMPILE_REQUIRED;
        if (gpl_ci->flags & VK_GRAPHICS_PIPELINE_LIBRARY_VERTEX_INPUT_INTERFACE_BIT_EXT)
            atomic_fetch_add(&m_vi_builds, 1);
        else if (gpl_ci->flags & VK_GRAPHICS_PIPELINE_LIBRARY_PRE_RASTERIZATION_SHADERS_BIT_EXT)
            atomic_fetch_add(&m_pre_builds, 1);
        else if (gpl_ci->flags & VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_SHADER_BIT_EXT)
            atomic_fetch_add(&m_fs_builds, 1);
        else if (gpl_ci->flags & VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_OUTPUT_INTERFACE_BIT_EXT)
            atomic_fetch_add(&m_fo_builds, 1);
        *out = (VkPipeline)(uintptr_t)atomic_fetch_add(&m_next_pipe, 1);
        return VK_SUCCESS;
    }
    if (link_ci) {
        assert(link_ci->libraryCount == 4);
        for (u32 i = 0; i < 4; i++) assert(link_ci->pLibraries[i] != VK_NULL_HANDLE);
        if (atomic_load(&m_fail_gpl_link)) return VK_ERROR_UNKNOWN;
        if (ci->flags & VK_PIPELINE_CREATE_LINK_TIME_OPTIMIZATION_BIT_EXT) {
            if (ci->flags & VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT) {
                if (!atomic_load(&m_pcache_hit_lto)) return VK_PIPELINE_COMPILE_REQUIRED;
            } else {
                pthread_mutex_lock(&m_lto_m);
                while (m_lto_hold) pthread_cond_wait(&m_lto_c, &m_lto_m);
                pthread_mutex_unlock(&m_lto_m);
            }
            atomic_fetch_add(&m_lto_links, 1);
            *out = (VkPipeline)(uintptr_t)(0x200000ull + atomic_fetch_add(&m_next_pipe, 1));
            return VK_SUCCESS;
        }
        atomic_fetch_add(&m_fast_links, 1);
        *out = (VkPipeline)(uintptr_t)(0x100000ull + atomic_fetch_add(&m_next_pipe, 1));
        return VK_SUCCESS;
    }
#endif
    int eds3_cnt = 0;
#ifdef VK_EXT_extended_dynamic_state3
    if (ci->pDynamicState) {
        for (u32 i = 0; i < ci->pDynamicState->dynamicStateCount; i++) {
            VkDynamicState ds = ci->pDynamicState->pDynamicStates[i];
            if (ds == VK_DYNAMIC_STATE_COLOR_BLEND_ENABLE_EXT ||
                ds == VK_DYNAMIC_STATE_COLOR_BLEND_EQUATION_EXT ||
                ds == VK_DYNAMIC_STATE_COLOR_WRITE_MASK_EXT)
                eds3_cnt++;
        }
    }
#endif
    atomic_store(&m_last_eds3_dyn_seen, eds3_cnt);
    if (ci->flags & VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT)
        return VK_PIPELINE_COMPILE_REQUIRED;
    atomic_fetch_add(&m_mono_builds, 1);
    *out = (VkPipeline)(uintptr_t)(0x300000ull + atomic_fetch_add(&m_next_pipe, 1));
    return VK_SUCCESS;
}

static void test_eds3_dynamic_state(void) {
#ifdef VK_EXT_extended_dynamic_state3
    D.eds3_ok = 1;
    D.eds3 = (D1VkEds3Fns){
        .color_blend_enable = mock_set_ben,
        .color_blend_equation = mock_set_beq,
        .color_write_mask = mock_set_wmask,
    };

    // Verify create_pipeline registers all 3 EDS3 color-blend dynamic states when enabled
    PipeKey k = {.vs = (void*)(uintptr_t)1, .ps = (void*)(uintptr_t)2,
                 .color = {VK_FORMAT_R8G8B8A8_UNORM}, .topo_class = 2};
    VkPipeline tmp = VK_NULL_HANDLE;
    assert(create_pipeline(&k, 0, &tmp) == VK_SUCCESS && tmp);
    assert(atomic_load(&m_last_eds3_dyn_seen) == 3);

    // Verify dyn_apply across attachment count transitions: 0 -> 2 -> 1 -> 2 (catches stale att1!)
    g_dyn_ok = 0;
    m_wmask_calls = m_ben_calls = m_beq_calls = 0;
    DynState s0 = {.vp = {0, 0, 100, 100, 0, 1}, .sc = {{0, 0}, {100, 100}}, .eds3_ncolor = 0};
    dyn_apply(&s0);
    assert(m_wmask_calls == 0 && m_ben_calls == 0 && m_beq_calls == 0);  // NEVER call with attachmentCount == 0

    // Draw with 2 color targets: att0 blended (SRC_ALPHA, INV_SRC_ALPHA), att1 unblended, masks 0xf / 0xf
    u32 b_alpha = blend_state_word((1u << 30) | 4u | (0u << 5) | (5u << 8), 0);
    DynState s2 = s0;
    s2.eds3_ncolor = 2;
    s2.eds3_tmask = 0xffu;
    s2.eds3_blend[0] = b_alpha;
    s2.eds3_blend[1] = 0;
    dyn_apply(&s2);
    assert(m_wmask_calls == 1 && m_last_wmask_cnt == 2 && m_wmask[0] == 0xf && m_wmask[1] == 0xf);
    assert(m_ben_calls == 1 && m_last_ben_cnt == 2 && m_ben[0] == VK_TRUE && m_ben[1] == VK_FALSE);
    assert(m_beq_calls == 1 && m_last_beq_cnt == 2 && m_beq[0].srcColorBlendFactor == VK_BLEND_FACTOR_SRC_ALPHA);

    // Identical draw emits zero EDS3 calls
    u64 skips_before = g_dyn_skips;
    dyn_apply(&s2);
    assert(g_dyn_skips == skips_before + 1);
    assert(m_wmask_calls == 1 && m_ben_calls == 1 && m_beq_calls == 1);

    // Shrink to 1 color target with different write mask (0x7), leaving att1 GPU state at 0xf
    DynState s1 = s2;
    s1.eds3_ncolor = 1;
    s1.eds3_tmask = 0x07u;
    dyn_apply(&s1);
    assert(m_wmask_calls == 2 && m_last_wmask_cnt == 1 && m_wmask[0] == 0x7);
    assert(m_ben_calls == 1 && m_beq_calls == 1);  // att0 blend unchanged

    // Re-expand to 2 color targets where att1 wants mask 0x3 (must detect att1 != 0xf!)
    DynState s2b = s2;
    s2b.eds3_ncolor = 2;
    s2b.eds3_tmask = 0x37u;
    dyn_apply(&s2b);
    assert(m_wmask_calls == 3 && m_last_wmask_cnt == 2 && m_wmask[0] == 0x7 && m_wmask[1] == 0x3);
    assert(m_ben_calls == 1 && m_beq_calls == 1);

    // Dual-source blend factor encoding through blend_state_word + fill_blend_eq
    u32 b_dual = blend_state_word((1u << 30) | 15u | (0u << 5) | (16u << 8), 1);
    VkColorBlendEquationEXT eq;
    fill_blend_eq(&eq, b_dual);
    assert(eq.srcColorBlendFactor == VK_BLEND_FACTOR_SRC1_COLOR);
    assert(eq.dstColorBlendFactor == VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR);

    // Fallback when EDS3 is off omits all EDS3 dynamic states
    D.eds3_ok = 0;
    assert(create_pipeline(&k, 0, &tmp) == VK_SUCCESS);
    assert(atomic_load(&m_last_eds3_dyn_seen) == 0);
    D.eds3_ok = 1;
#endif
}

static void wait_job_done(const PipeKey* k) {
    struct PipeEnt* slot = pipe_slot(k, key_hash(k));
    assert(slot && slot->used && slot->job);
    for (int i = 0; i < 10000 && !atomic_load_explicit(&slot->job->done, memory_order_acquire); i++) usleep(100);
    assert(atomic_load_explicit(&slot->job->done, memory_order_acquire) == 1);
}

static void test_gpl_fast_link_and_lto(void) {
#if defined(VK_EXT_graphics_pipeline_library) && defined(VK_KHR_pipeline_library)
    D.gpl_ok = 1;
    D.eds3_ok = 1;

    // 1. Cold draw with unseen VS/PS: builds libs on worker, fast-links, and queues background LTO
    pthread_mutex_lock(&m_lto_m);
    m_lto_hold = 1;
    pthread_mutex_unlock(&m_lto_m);
    PipeKey k1 = {.vs = (void*)(uintptr_t)0x101, .ps = (void*)(uintptr_t)0x201,
                  .color = {VK_FORMAT_R8G8B8A8_UNORM}, .topo_class = 2};
    VkPipeline p1 = get_pipeline(&k1);
    assert(!p1 && g_pipe_pending);
    wait_job_done(&k1);
    p1 = get_pipeline(&k1);
    assert(p1 != VK_NULL_HANDLE && !g_pipe_pending);
    assert(((uintptr_t)p1 & 0x300000ull) == 0x100000ull);  // fast-linked pipeline
    assert(atomic_load(&D.gpl_fast_links) == 1);
    assert(atomic_load(&D.gpl_lto_queued) == 1);
    assert(atomic_load(&m_pre_builds) == 1 && atomic_load(&m_fs_builds) == 1 && atomic_load(&m_fo_builds) == 1);
    assert(g_urgent_workers >= 1);

    // 2. Second draw with SAME VS/PS but DIFFERENT RT format: fast-links synchronously with ZERO wait!
    PipeKey k2 = k1;
    k2.color[0] = VK_FORMAT_R16G16B16A16_SFLOAT;
    VkPipeline p2 = get_pipeline(&k2);
    assert(p2 != VK_NULL_HANDLE && !g_pipe_pending);  // immediate ready fast-link!
    assert(((uintptr_t)p2 & 0x300000ull) == 0x100000ull);
    assert(atomic_load(&D.gpl_fast_links) == 2);
    assert(atomic_load(&D.gpl_lto_queued) == 2);
    assert(atomic_load(&m_pre_builds) == 1 && atomic_load(&m_fs_builds) == 1);  // ZERO shader recompiles!
    assert(atomic_load(&m_fo_builds) == 2);

    // 3. Release background LTO worker for k1, then verify atomic swap + safe garbage retirement
    //    and verify source GPL stage libraries are NEVER destroyed while linked pipelines exist.
    struct PipeEnt* slot1 = pipe_slot(&k1, key_hash(&k1));
    assert(slot1->lto_job != NULL);
    pthread_mutex_lock(&m_lto_m);
    m_lto_hold = 0;
    pthread_cond_broadcast(&m_lto_c);
    pthread_mutex_unlock(&m_lto_m);
    for (int i = 0; i < 10000 && !atomic_load_explicit(&slot1->lto_job->done, memory_order_acquire); i++) usleep(100);
    assert(atomic_load_explicit(&slot1->lto_job->done, memory_order_acquire) == 1);
    int gar_before = D.ngarbage;
    int dest_before = atomic_load(&m_destroyed);
    VkPipeline p1_up = get_pipeline(&k1);
    assert(!g_pipe_pending && p1_up != p1);
    assert(((uintptr_t)p1_up & 0x300000ull) == 0x200000ull);  // upgraded to LTO!
    assert(slot1->lto_job == NULL);
    assert(atomic_load(&D.gpl_lto_upgrades) >= 1);
    assert(D.ngarbage == gar_before + 1 && D.garbage[gar_before].pipe == p1);
    assert(atomic_load(&m_destroyed) == dest_before);  // NOT destroyed while potentially in flight!
    assert(atomic_load(&m_stage_destroyed) == 0);      // GPL stage libraries kept alive!

    // 4. LTO cache hit path (warm restart): skips fast-link & LTO queue completely
    atomic_store(&m_pcache_hit_lto, 1);
    PipeKey k3 = k1;
    k3.depth = VK_FORMAT_D32_SFLOAT;
    u64 fl_before = atomic_load(&D.gpl_fast_links);
    VkPipeline p3 = get_pipeline(&k3);
    assert(p3 != VK_NULL_HANDLE && !g_pipe_pending);
    assert(((uintptr_t)p3 & 0x300000ull) == 0x200000ull);
    assert(atomic_load(&D.gpl_lto_hits) == 1);
    assert(atomic_load(&D.gpl_fast_links) == fl_before);
    atomic_store(&m_pcache_hit_lto, 0);

    // 5. Fallback path: if GPL link fails, falls back cleanly to monolithic create_pipeline()
    atomic_store(&m_fail_gpl_link, 1);
    PipeKey k4 = k1;
    k4.topo_class = 1;
    int mono_before = atomic_load(&m_mono_builds);
    VkPipeline p4 = get_pipeline(&k4);
    if (!p4 && g_pipe_pending) {
        wait_job_done(&k4);
        p4 = get_pipeline(&k4);
    }
    assert(p4 != VK_NULL_HANDLE);
    assert(((uintptr_t)p4 & 0x300000ull) == 0x300000ull);  // monolithic fallback
    assert(atomic_load(&m_mono_builds) == mono_before + 1);
    assert(atomic_load(&D.gpl_fallbacks) >= 1);
    atomic_store(&m_fail_gpl_link, 0);

    // 6. Depth-only (PS == NULL) with GPL works and reuses VS pre_lib without recompiling VS
    PipeKey k5 = {.vs = k1.vs, .ps = NULL, .depth = VK_FORMAT_D32_SFLOAT, .topo_class = 2};
    int pre_before = atomic_load(&m_pre_builds);
    VkPipeline p5 = get_pipeline(&k5);
    assert(!p5 && g_pipe_pending);
    wait_job_done(&k5);
    p5 = get_pipeline(&k5);
    assert(p5 != VK_NULL_HANDLE && !g_pipe_pending);
    assert(((uintptr_t)p5 & 0x300000ull) == 0x100000ull);
    assert(atomic_load(&m_pre_builds) == pre_before);  // VS pre_lib reused!
    assert(atomic_load(&m_stage_destroyed) == 0);

    // 7. GPL with EDS3 disabled distinguishes blend state in GplFoKey without recompiling shaders
    D.eds3_ok = 0;
    int fo_before = atomic_load(&m_fo_builds);
    int fs_before = atomic_load(&m_fs_builds);
    PipeKey k6 = k1;
    k6.target_mask = 0xfu;
    k6.color_control = 0x10u;
    k6.blend[0] = (1u << 30) | 4u | (5u << 8);
    VkPipeline p6 = get_pipeline(&k6);
    assert(p6 != VK_NULL_HANDLE && !g_pipe_pending);
    assert(atomic_load(&m_fo_builds) == fo_before + 1);
    PipeKey k7 = k6;
    k7.blend[0] = (1u << 30) | 1u | (1u << 8);
    VkPipeline p7 = get_pipeline(&k7);
    assert(p7 != VK_NULL_HANDLE && !g_pipe_pending && p7 != p6);
    assert(atomic_load(&m_fo_builds) == fo_before + 2);
    assert(atomic_load(&m_pre_builds) == pre_before && atomic_load(&m_fs_builds) == fs_before);
    D.eds3_ok = 1;
    assert(atomic_load(&m_stage_destroyed) == 0);

    // 8. Load-time precomp: d1_draw_gpl_ready(), SPIR-V module deduplication, background GPL stage
    //    precompilation via d1_draw_precomp_spirv(), and zero-wait synchronous fast-link on first draw.
    assert(!d1_draw_gpl_ready());
    __atomic_store_n(&D.ok, 1, __ATOMIC_RELEASE);
    assert(d1_draw_gpl_ready());

    int mods_before = atomic_load(&m_mod_created);
    u32 owned_spv[4] = {0x07230203u, 0x00010500u, 0x00D1D100u, 0x1111u};
    u32* c1 = malloc(sizeof owned_spv);
    u32* c2 = malloc(sizeof owned_spv);
    assert(c1 && c2);
    memcpy(c1, owned_spv, sizeof owned_spv);
    memcpy(c2, owned_spv, sizeof owned_spv);
    VkShaderModule om1 = draw_module_owned(c1, 4);
    VkShaderModule om2 = draw_module_owned(c2, 4);
    VkShaderModule om3 = draw_module(owned_spv, 4);
    assert(om1 != VK_NULL_HANDLE && om1 == om2 && om1 == om3);
    assert(atomic_load(&m_mod_created) == mods_before + 1);

    u64 pvs_before = atomic_load(&D.gpl_precomp_vs);
    u64 pps_before = atomic_load(&D.gpl_precomp_ps);
    pre_before = atomic_load(&m_pre_builds);
    fs_before = atomic_load(&m_fs_builds);
    u32 vs_spv[4] = {0x07230203u, 0x00010500u, 0x00D1D100u, 0x2222u};
    u32 ps_spv[4] = {0x07230203u, 0x00010500u, 0x00D1D100u, 0x3333u};
    for (int dup = 0; dup < 2; dup++) {
        u32* vb = malloc(sizeof vs_spv);
        u32* pb = malloc(sizeof ps_spv);
        assert(vb && pb);
        memcpy(vb, vs_spv, sizeof vs_spv);
        memcpy(pb, ps_spv, sizeof ps_spv);
        d1_draw_precomp_spirv(GCN_STAGE_VS, vb, 4);
        d1_draw_precomp_spirv(GCN_STAGE_PS, pb, 4);
    }
    for (int i = 0; i < 10000 && (atomic_load(&D.gpl_precomp_vs) < pvs_before + 1 ||
                                  atomic_load(&D.gpl_precomp_ps) < pps_before + 1); i++)
        usleep(100);
    assert(atomic_load(&D.gpl_precomp_vs) == pvs_before + 1);
    assert(atomic_load(&D.gpl_precomp_ps) == pps_before + 1);
    assert(atomic_load(&m_pre_builds) == pre_before + 1);
    assert(atomic_load(&m_fs_builds) == fs_before + 1);

    // First draw with identical SPIR-V reuses the precompiled VkShaderModule handles and fast-links
    // synchronously with zero waits and zero stage library rebuilds.
    int mods_after_precomp = atomic_load(&m_mod_created);
    VkShaderModule vs_mod = draw_module(vs_spv, 4);
    VkShaderModule ps_mod = draw_module(ps_spv, 4);
    assert(vs_mod != VK_NULL_HANDLE && ps_mod != VK_NULL_HANDLE);
    assert(atomic_load(&m_mod_created) == mods_after_precomp);
    PipeKey kp = {.vs = vs_mod, .ps = ps_mod, .color = {VK_FORMAT_R8G8B8A8_UNORM}, .topo_class = 2};
    VkPipeline pp = get_pipeline(&kp);
    assert(pp != VK_NULL_HANDLE && !g_pipe_pending);
    assert(((uintptr_t)pp & 0x300000ull) == 0x100000ull);
    assert(atomic_load(&m_pre_builds) == pre_before + 1);
    assert(atomic_load(&m_fs_builds) == fs_before + 1);
    assert(atomic_load(&m_stage_destroyed) == 0);

    // 9. 2-tier precomp queue (d1_draw_precomp_spirv_lo) and bg worker concurrency throttling:
    //    - Active urgent draw pauses bg workers (limit 0).
    //    - Loading / low-draw screen (< 500 draws) unlocks g_bg_workers_max (<= 6).
    //    - Active gameplay (>= 500 draws) caps precomp to min(g_bg_workers_max, 3) and LTO to 1.
    //    - Secondary-tier shaders drain cleanly via d1_draw_precomp_spirv_lo().
    pthread_mutex_lock(&g_pj_m);
    int saved_max = g_bg_workers_max;
    int saved_urgent = g_urgent_active;
    u64 saved_fdraws = atomic_load_explicit(&g_frame_draws, memory_order_relaxed);
    assert(!g_precomp_on && pipe_bg_limit_locked(1) == 1);  // without D1_LOAD_PRECOMP: one, as before
    g_precomp_on = 1;
    g_bg_workers_max = 6;
    g_urgent_active = 1;
    atomic_store_explicit(&g_frame_draws, 0, memory_order_relaxed);
    assert(pipe_bg_limit_locked(0) == 0);
    assert(pipe_bg_limit_locked(1) == 0);
    g_urgent_active = 0;
    assert(pipe_bg_limit_locked(0) == 6);
    assert(pipe_bg_limit_locked(1) == 6);
    atomic_store_explicit(&g_frame_draws, 2000, memory_order_relaxed);
    assert(pipe_bg_limit_locked(0) == 3);
    assert(pipe_bg_limit_locked(1) == 1);
    g_bg_workers_max = 2;
    assert(pipe_bg_limit_locked(0) == 2);
    assert(pipe_bg_limit_locked(1) == 1);
    g_bg_workers_max = saved_max;
    g_precomp_on = 0;
    g_urgent_active = saved_urgent;
    atomic_store_explicit(&g_frame_draws, saved_fdraws, memory_order_relaxed);
    pthread_mutex_unlock(&g_pj_m);

    u64 pps_lo_before = atomic_load(&D.gpl_precomp_ps);
    int fs_lo_before = atomic_load(&m_fs_builds);
    u32 ps_lo_spv[4] = {0x07230203u, 0x00010500u, 0x00D1D100u, 0x4444u};
    u32* pb_lo = malloc(sizeof ps_lo_spv);
    assert(pb_lo);
    memcpy(pb_lo, ps_lo_spv, sizeof ps_lo_spv);
    d1_draw_precomp_spirv_lo(GCN_STAGE_PS, pb_lo, 4);
    for (int i = 0; i < 10000 && atomic_load(&D.gpl_precomp_ps) < pps_lo_before + 1; i++)
        usleep(100);
    assert(atomic_load(&D.gpl_precomp_ps) == pps_lo_before + 1);
    assert(atomic_load(&m_fs_builds) == fs_lo_before + 1);
#endif
}

int main(void) {
    alarm(15);
    unsetenv("D1_SYNC_PIPELINES");
    unsetenv("D1_PIPE_WAIT");
    vkCreateShaderModule = mock_create_shader_module;
    vkCreateGraphicsPipelines = mock_create_pipes;
    vkDestroyPipeline = mock_destroy_pipe;
    vkCmdSetViewport = mock_noop_vp;
    vkCmdSetScissor = mock_noop_sc;
    vkCmdSetCullMode = mock_noop_u32;
    vkCmdSetFrontFace = mock_noop_ff;
    vkCmdSetPrimitiveTopology = mock_noop_topo;
    vkCmdSetPrimitiveRestartEnable = mock_noop_u32;
    vkCmdSetDepthTestEnable = mock_noop_u32;
    vkCmdSetDepthWriteEnable = mock_noop_u32;
    vkCmdSetDepthCompareOp = mock_noop_cmp;
    vkCmdSetDepthBias = mock_noop_bias;
    vkCmdSetBlendConstants = mock_noop_bc;
    vkCmdSetStencilTestEnable = mock_noop_u32;
    vkCmdSetStencilOp = mock_noop_sop;
    vkCmdSetStencilCompareMask = mock_noop_sf;
    vkCmdSetStencilWriteMask = mock_noop_sf;
    vkCmdSetStencilReference = mock_noop_sf;

    test_eds3_dynamic_state();
    test_gpl_fast_link_and_lto();
    printf("eds3_gpl_test: PASS\n");
    return 0;
}
