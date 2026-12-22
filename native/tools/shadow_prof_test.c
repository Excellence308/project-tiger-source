// SPDX-License-Identifier: GPL-2.0-or-later
// Offline Vulkan timestamp stubs. From native/ with Vulkan headers installed
// cc -O2 -std=gnu11 -ffunction-sections -fdata-sections -Wl,--gc-sections tools/shadow_prof_test.c -pthread -lm -o shadow_prof_test
#include "../src/draw.c"
#include <assert.h>

static int resets, starts;
static VkResult read_status;
static int reverse_last;

static void VKAPI_CALL reset(VkCommandBuffer cb, VkQueryPool pool, u32 first, u32 count) {
    assert(first == (u32)starts * 2 && count == PROF_QUERY_BLOCK * 2);
    assert(first + count <= GPU_PROF_MAX_PASSES * 2);
    resets++;
}
static void VKAPI_CALL stamp(VkCommandBuffer cb, VkPipelineStageFlagBits stage, VkQueryPool pool, u32 i) {
    assert(stage == VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT && i == (u32)starts * 2);
    starts++;
}
static VkResult VKAPI_CALL results(VkDevice dev, VkQueryPool pool, u32 first, u32 count,
                                   size_t bytes, void* data, VkDeviceSize stride, VkQueryResultFlags flags) {
    const u64 times[] = {10, 20, 30, 50, 60, reverse_last ? 59 : 90};
    assert(!first && count == 6 && bytes == sizeof times && stride == sizeof(u64));
    assert(flags == VK_QUERY_RESULT_64_BIT);
    memcpy(data, times, bytes);
    return read_status;
}
PFN_vkCmdResetQueryPool vkCmdResetQueryPool = reset;
PFN_vkCmdWriteTimestamp vkCmdWriteTimestamp = stamp;
PFN_vkGetQueryPoolResults vkGetQueryPoolResults = results;
PFN_vkGetSemaphoreCounterValue vkGetSemaphoreCounterValue;
PFN_vkWaitSemaphores vkWaitSemaphores;
u64 d1_tsc_freq(void) { return 0; }
void d1_log(const char* fmt, ...) {}

static D1CascadeFit fit;
static D1CascadeFilter filter;
_Atomic u64 d1_valid_bitmap[D1_GPU_PAGES / 64];
int d1_mem_valid(u64 addr, u64 len) {
    return (addr == (u64)&fit && len == sizeof fit) || (addr == (u64)&filter && len == sizeof filter);
}
int d1_desc_value_slow(void* ctx, const GcnRef* r, int n, u32 out[8]) { return -1; }

static void check_cascade(unsigned scale, int specialize) {
    const unsigned n = 768;
    fit = (D1CascadeFit){.grid = {n, n, n, n}};
    filter = (D1CascadeFilter){.texel = {n, n, 1.0f/n, 1.0f/n}};
    u32 fv[4] = {(u32)(u64)&fit, ((u64)&fit >> 32) | (16u << 16), sizeof fit / 16};
    u32 rv[4] = {(u32)(u64)&filter, ((u64)&filter >> 32) | (16u << 16), sizeof filter / 16};
    GcnFlat ref = {0};
    ShaderEnt fs = {.flat = &ref, .nflat = 1, .flat_dwords = 4, .nvsh = 1, .nimages = 1,
                    .nsamplers = 1, .cascade = specialize ? GCN_CASCADE_FIT : 0};
    ShaderEnt rs = {.nimages = 2, .images = {{.load_only = 1}, {.load_only = 1}}, .user_vsharp_mask = 1};
    Target map = {.addr = 1, .depth = 1};
    TexBind tb[2] = {{0}, {.tg = &map}};
    u8 arena[2048];
    D.sh_map = arena;
    D.sh_end = sizeof arena;
    D.sh_off = 0;
    D.sun = (D1Cascade){.limit = n, .scale = scale};
    for (int pass = 0; pass < 2; pass++) {
        u64 flat = 1;
        float quality = 0;
        cascade_fit(&fs, fv, &flat, &quality);
        assert(D.sun.pending == n && quality == (pass && specialize ? 4 : 0));
        d1_cascade_begin(&D.sun, D.sun.pending, map.addr, n, n);
        D.sun.pending = 0;
        assert(D.sun.scaled == (pass && scale == 2));
        map.w = map.h = D.sun.scaled ? n * 2 : n;
        if (pass && (specialize || scale == 2)) {
            D1CascadeFit copy;
            assert(flat != 1);
            memcpy(&copy, arena, sizeof copy);
            assert(copy.grid[0] == map.w && copy.snap[0] == 1 && fit.snap[0] == 0);
        } else assert(flat == 1 && !D.sh_off);
        u32 push[4], before = D.sh_off;
        memcpy(push, rv, sizeof push);
        quality = 0;
        cascade_resolve(&rs, rv, push, tb, 2, &quality);
        assert(D.sun.verified_addr == map.addr && !D.sun.addr && !quality);
        if (map.w == n) assert(D.sh_off == before && !memcmp(push, rv, sizeof push));
        else {
            D1CascadeFilter copy;
            memcpy(&copy, arena + before, sizeof copy);
            assert(copy.texel[0] == map.w && copy.texel[2] == 1.0f/map.w && filter.texel[0] == n);
        }
    }
    D.sh_map = NULL;
    D.sun = (D1Cascade){0};
}

static void check_clear(void) {
    u32 ctx[0x92] = {0};
    VkExtent2D native = {512, 512}, large = {1024, 1024};
    ctx[0x00D] = (512u << 16) | 512;
    assert(full_clear_rect(depth_clear_rect(ctx, native, 0), native));
    assert(full_clear_rect(depth_clear_rect(ctx, large, 1), large));
    assert(!full_clear_rect(depth_clear_rect(ctx, large, 0), large));
    ctx[0x081] = (1u << 31) | 4;
    ctx[0x082] = (256u << 16) | 512;
    ctx[0x091] = (512u << 16) | 128;
    VkRect2D r = depth_clear_rect(ctx, large, 1);
    assert(!full_clear_rect(r, large) && r.offset.x == 8 && r.extent.width == 248 && r.extent.height == 512);
    ctx[0x090] = 129;
    assert(!depth_clear_rect(ctx, native, 0).extent.width);
    for (int mask = 1; mask <= 3; ++mask) {
        VkRenderingAttachmentInfo da = {.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD}, sa = da;
        VkClearAttachment cl = {0, 0, {.depthStencil = {0.75f, 7}}};
        if (mask & 1) cl.aspectMask |= VK_IMAGE_ASPECT_DEPTH_BIT;
        if (mask & 2) cl.aspectMask |= VK_IMAGE_ASPECT_STENCIL_BIT;
        depth_load_clear(&da, &sa, &cl);
        assert(!cl.aspectMask);
        assert(da.loadOp == (mask & 1 ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD));
        assert(sa.loadOp == (mask & 2 ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD));
        if (mask & 1) assert(da.clearValue.depthStencil.depth == 0.75f);
        if (mask & 2) assert(sa.clearValue.depthStencil.stencil == 7);
    }
}

static void check_profile_index(void) {
    // Route different keys through the final index slot to exercise wrapping.
    VkFormat fmt = VK_FORMAT_R8_UNORM;
    u64 a = 0, b;
    while (gpu_prof_hash(a, 64, 64, fmt) != PROF_INDEX_SIZE - 1) a++;
    b = a + 1;
    while (gpu_prof_hash(b, 64, 64, fmt) != PROF_INDEX_SIZE - 1) b++;
    gpu_prof_accum(a, 64, 64, fmt, 1, 2, NULL, NULL);
    gpu_prof_accum(b, 64, 64, fmt, 3, 4, NULL, NULL);
    assert(g_prof_index[PROF_INDEX_SIZE - 1] == 1 && g_prof_index[0] == 2);
    for (unsigned i = 2; i < GPU_PROF_BUCKETS; ++i)
        gpu_prof_accum(a, i, 32, fmt, 5, 6, NULL, NULL);
    assert(g_prof_nbuckets == GPU_PROF_BUCKETS && !g_prof_other_passes);
    gpu_prof_accum(a, 64, 64, VK_FORMAT_R16_SFLOAT, 7, 8, NULL, NULL);
    gpu_prof_accum(b, 64, 64, fmt, 11, 12, NULL, NULL);
    assert(g_prof_other_passes == 1 && g_prof_other_ns == 7 && g_prof_other_draws == 8);
    GpuProfBucket* snapshot = gpu_prof_swap();
    assert(!g_prof_nbuckets && snapshot != g_prof_tab);
    gpu_prof_accum(b, 64, 64, fmt, 13, 14, NULL, NULL);
    assert(g_prof_nbuckets == 1 && g_prof_tab[0].passes == 1 && g_prof_tab[0].total_ns == 13);
    assert(snapshot[1].passes == 2 && snapshot[1].total_ns == 14 && snapshot[1].draws == 16);
    gpu_prof_swap();
    g_prof_other_ns = g_prof_other_draws = g_prof_other_passes = 0;
}

int main(void) {
    check_profile_index();
    check_clear();
    for (unsigned scale = 1; scale <= 2; scale++)
        for (int fit_on = 0; fit_on <= 1; fit_on++) check_cascade(scale, fit_on);
    D.sun.scale = 2;
    unsetenv("D1_GPU_PROF");
    setenv("D1_SHADOW_PROF", "1", 1);
    assert(gpu_prof_opt() == GPU_PROF_SHADOW);
    Slot* sl = &D.slot[D.cur];
    sl->prof_qp = (VkQueryPool)1;
    sl->prof_pass = calloc(GPU_PROF_MAX_PASSES, sizeof(GpuProfPass));
    assert(sl->prof_pass && GPU_PROF_MAX_PASSES >= 3);
    D.ts_period = 2;
    Target dep = {.addr = 1, .depth = 1, .w = 512, .h = 512};
    gpu_prof_begin(NULL, 0, &dep); // no fit and clear
    d1_cascade_begin(&D.sun, 512, 2, 512, 512);
    gpu_prof_begin(NULL, 0, &dep); // unrelated address, identical size
    d1_cascade_begin(&D.sun, 512, 1, 512, 512);
    gpu_prof_begin(NULL, 1, &dep); // color pass
    gpu_prof_begin(NULL, 0, NULL);
    assert(!sl->nprof && !resets && !starts);
    gpu_prof_begin(NULL, 0, &dep);
    assert(D.prof_idx == 0);
    sl->prof_pass[0].draws = 4;
    D.sun.verified_addr = dep.addr;
    d1_cascade_begin(&D.sun, 512, 1, 512, 512);
    gpu_prof_begin(NULL, 0, &dep); // wrong physical extent for scaled depth
    dep.w = dep.h = 1024;
    gpu_prof_begin(NULL, 0, &dep);
    gpu_prof_begin(NULL, 0, &dep);
    assert(resets == 1 && starts == 3 && sl->nprof == 3 && D.prof_idx == 2);
    gpu_prof_retire(sl);
    assert(g_prof_nbuckets == 2);
    assert(g_prof_tab[0].w == 512 && g_prof_tab[0].draws == 4 && g_prof_tab[0].total_ns == 20);
    assert(g_prof_tab[1].w == 1024 && g_prof_tab[1].passes == 2 && g_prof_tab[1].total_ns == 100);
    read_status = VK_NOT_READY;
    gpu_prof_retire(sl);
    assert(g_prof_unread == 3 && !g_prof_full && !g_prof_reversed && g_prof_tab[1].passes == 2);
    read_status = VK_SUCCESS;
    reverse_last = 1;
    gpu_prof_retire(sl);
    assert(g_prof_reversed == 1 && g_prof_tab[1].passes == 3 && g_prof_tab[1].total_ns == 140);
    for (int i = starts; i < GPU_PROF_MAX_PASSES; i++) {
        gpu_prof_begin(NULL, 0, &dep);
        assert(starts == i + 1 && D.prof_idx == i);
        assert(resets == 1 + i / PROF_QUERY_BLOCK);
    }
    assert(sl->prof_pass[0].draws == 4 && !g_prof_full);
    gpu_prof_begin(NULL, 0, &dep);
    assert(g_prof_full == 1 && starts == GPU_PROF_MAX_PASSES && g_prof_unread == 3);
    sl->nprof = starts = 0;
    gpu_prof_begin(NULL, 0, &dep);
    assert(starts == 1 && resets == 1 + GPU_PROF_MAX_PASSES / PROF_QUERY_BLOCK);

    // Timing mode wins over shadow-only selection and includes colour passes.
    setenv("D1_GPU_PROF", "timing", 1);
    g_gpu_prof = -1;
    assert(gpu_prof_opt() == GPU_PROF_TIMING);
    gpu_prof_swap();
    assert(g_prof_classes.count[PROF_EMPTY] == 3 && g_prof_classes.ns[PROF_EMPTY] == 140);
    assert(g_prof_classes.count[PROF_DEPTH] == 2 && g_prof_classes.ns[PROF_DEPTH] == 40);
    g_prof_classes = (ProfClasses){0};
    sl->nprof = starts = resets = reverse_last = 0;
    Target colour = {.w = 800, .h = 600, .fmt = VK_FORMAT_R8G8B8A8_UNORM};
    Target* col[] = {&colour};
    gpu_prof_begin(col, 1, &dep);
    gpu_prof_begin(NULL, 0, &dep);
    gpu_prof_begin(col, 1, NULL);
    assert(resets == 1 && starts == 3 && sl->nprof == 3);
    sl->prof_pass[0].draws = 1;
    sl->prof_pass[2].draws = 2;
    gpu_prof_retire(sl);
    assert(g_prof_classes.ns[PROF_SINGLE_COLOR] == 20 && g_prof_classes.ns[PROF_MULTI_COLOR] == 60);
    assert(g_prof_classes.ns[PROF_EMPTY] == 40 && !g_prof_classes.count[PROF_DEPTH]);
    assert(g_prof_nbuckets == 2 && g_prof_tab[0].passes == 2 && g_prof_tab[0].total_ns == 80);
    assert(g_prof_tab[0].w == 800 && g_prof_tab[0].fmt == colour.fmt && g_prof_tab[1].w == dep.w);
    setenv("D1_GPU_PROF", "sample", 1);
    g_gpu_prof = -1;
    assert(gpu_prof_opt() == GPU_PROF_SAMPLE);
    sl->nprof = starts = resets = 0;
    unsigned coverage = 0;
    for (int group = 0; group < GPU_PROF_MAX_PASSES; group++) {
        for (int j = 0; j < PROF_SAMPLE_STRIDE; j++) {
            D.prof_idx = -1;
            gpu_prof_begin(col, 1, NULL);
            if (D.prof_idx >= 0) {
                assert(D.prof_idx == group);
                coverage |= 1u << j;
            }
        }
        assert(starts == group + 1 && sl->nprof == group + 1);
    }
    assert(coverage == (1u << PROF_SAMPLE_STRIDE) - 1);
    assert(resets == GPU_PROF_MAX_PASSES / PROF_QUERY_BLOCK);
    setenv("D1_GPU_PROF", "1", 1);
    assert(d1vk_profile_mode() == GPU_PROF_ALL);
    setenv("D1_GPU_PROF", "0", 1);
    assert(d1vk_profile_mode() == GPU_PROF_SHADOW);
    unsetenv("D1_SHADOW_PROF");
    assert(d1vk_profile_mode() == GPU_PROF_OFF);
    free(sl->prof_pass);
    puts("PASS: directional fit and resolve, depth clears, query reuse, size buckets and dropped samples");
}
