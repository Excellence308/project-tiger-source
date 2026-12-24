// SPDX-License-Identifier: GPL-2.0-or-later
// Offline regression and synthetic pass-break benchmark for render-pass merging,
// delayed pass starts, pre-batch texture uploads and unused-depth detection. No Vulkan device.
#ifdef NDEBUG
#error This standalone regression requires assertions; compile with -UNDEBUG.
#endif
#include "../src/draw.c"
#include <assert.h>

#define X(n) PFN_##n n;
FUNCS(X)
#undef X

void d1_log(const char* fmt, ...) { (void)fmt; }
int d1vk_depth_bounds(void) { return 0; }
int d1vk_bias_clamp(void) { return 0; }
int d1_render_height(void) { return 1080; }
u32 d1vk_find_mem(u32 bits, VkMemoryPropertyFlags want) { (void)bits; (void)want; return 0; }
void d1_geo_drop(u64 addr, u64 len) { (void)addr; (void)len; }

static Target color = {.w = 1920, .h = 1080, .fmt = VK_FORMAT_R8G8B8A8_UNORM,
                       .img = (VkImage)(uintptr_t)1, .view = (VkImageView)(uintptr_t)1};
static Target src = {.w = 1920, .h = 1080, .fmt = VK_FORMAT_R8G8B8A8_UNORM,
                     .img = (VkImage)(uintptr_t)2, .view = (VkImageView)(uintptr_t)2,
                     .sub_img = (VkImage)(uintptr_t)20, .sub_view = (VkImageView)(uintptr_t)20,
                     .sub_w = 960, .sub_h = 540};
static Target depth = {.w = 1920, .h = 1080, .depth = 1, .img = (VkImage)(uintptr_t)3,
                       .view = (VkImageView)(uintptr_t)3, .aview = (VkImageView)(uintptr_t)3};
static VkPipeline pipeline = (VkPipeline)(uintptr_t)1;
static VkDescriptorSet desc_set = (VkDescriptorSet)(uintptr_t)1;
static Target* col[8] = {&color};
static Target* src_col[8] = {&src};
static u32 slices[8];
static VkPipeline src_pipe = (VkPipeline)(uintptr_t)2;

static int inside, begins, ends, clears, img_copies, wb_copies;
static u64 mem_bars, img_bars;
static u32 pushed, drawn;

static void VKAPI_CALL mock_barrier(VkCommandBuffer cb, VkPipelineStageFlags src_s, VkPipelineStageFlags dst_s,
                                    VkDependencyFlags flags, u32 mc, const VkMemoryBarrier* mb,
                                    u32 bc, const VkBufferMemoryBarrier* bb,
                                    u32 ic, const VkImageMemoryBarrier* ib) {
    (void)cb; (void)src_s; (void)dst_s; (void)flags; (void)mb; (void)bc; (void)bb; (void)ib;
    assert(!inside);
    mem_bars += mc;
    img_bars += ic;
}

static void VKAPI_CALL mock_begin(VkCommandBuffer cb, const VkRenderingInfo* info) {
    (void)cb;
    assert(!inside && info->renderArea.extent.width == color.w && info->renderArea.extent.height == color.h);
    inside = 1;
    begins++;
    if (info->colorAttachmentCount) {
        const VkRenderingAttachmentInfo* c = info->pColorAttachments;
        assert((c->imageView == color.view || c->imageView == src.view) && c->loadOp == VK_ATTACHMENT_LOAD_OP_LOAD);
        assert(c->storeOp == VK_ATTACHMENT_STORE_OP_STORE);
    }
    const VkRenderingAttachmentInfo* d = info->pDepthAttachment;
    if (d && d->loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR) {
        assert(d->imageView == depth.aview && d->clearValue.depthStencil.depth == 0.25f);
        assert(info->pStencilAttachment && info->pStencilAttachment->loadOp == VK_ATTACHMENT_LOAD_OP_LOAD);
        clears++;
    }
}

static void VKAPI_CALL mock_end(VkCommandBuffer cb) {
    (void)cb;
    assert(inside);
    inside = 0;
    ends++;
}

static void VKAPI_CALL mock_bind_pipe(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipeline p) {
    (void)cb; (void)bp; (void)p;
    assert(inside);
}

static void VKAPI_CALL mock_bind_desc(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipelineLayout pl,
                                      u32 first, u32 n, const VkDescriptorSet* sets, u32 dc, const u32* doff) {
    (void)cb; (void)bp; (void)pl; (void)first; (void)n; (void)sets; (void)dc; (void)doff;
    assert(inside);
}

static void VKAPI_CALL mock_push(VkCommandBuffer cb, VkPipelineLayout layout, VkShaderStageFlags stages,
                                 u32 offset, u32 size, const void* data) {
    (void)cb; (void)layout; (void)stages; (void)offset;
    assert(inside && size == sizeof(u32));
    pushed = *(const u32*)data;
}

static void VKAPI_CALL mock_draw(VkCommandBuffer cb, u32 count, u32 instances, u32 first, u32 base) {
    (void)cb; (void)instances; (void)first; (void)base;
    assert(inside && pushed == count && count == drawn + 1);
    drawn++;
}

static void VKAPI_CALL mock_copy_img(VkCommandBuffer cb, VkImage s, VkImageLayout sl, VkImage d, VkImageLayout dl,
                                     u32 count, const VkImageCopy* rg) {
    (void)cb; (void)sl; (void)dl; (void)rg;
    assert(!inside && s == src.img && d == src.sub_img && count == 1);
    img_copies++;
}

static void VKAPI_CALL mock_copy_img_to_buf(VkCommandBuffer cb, VkImage image, VkImageLayout layout, VkBuffer buffer,
                                            u32 count, const VkBufferImageCopy* regions) {
    (void)cb; (void)layout; (void)buffer;
    assert(!inside && image == color.img && count == 1);
    assert(regions->imageExtent.width == color.w && regions->imageExtent.height == color.h);
    wb_copies++;
}

static void VKAPI_CALL noop_vp(VkCommandBuffer cb, u32 f, u32 n, const VkViewport* v) { (void)cb; (void)f; (void)n; (void)v; }
static void VKAPI_CALL noop_sc(VkCommandBuffer cb, u32 f, u32 n, const VkRect2D* r) { (void)cb; (void)f; (void)n; (void)r; }
static void VKAPI_CALL noop_u32(VkCommandBuffer cb, u32 a) { (void)cb; (void)a; }
static void VKAPI_CALL noop_bias(VkCommandBuffer cb, float a, float b, float c) { (void)cb; (void)a; (void)b; (void)c; }
static void VKAPI_CALL noop_bc(VkCommandBuffer cb, const float c[4]) { (void)cb; (void)c; }
static void VKAPI_CALL noop_sop(VkCommandBuffer cb, VkStencilFaceFlags f, VkStencilOp a, VkStencilOp b, VkStencilOp c, VkCompareOp d) {
    (void)cb; (void)f; (void)a; (void)b; (void)c; (void)d;
}
static void VKAPI_CALL noop_sf(VkCommandBuffer cb, VkStencilFaceFlags f, u32 v) { (void)cb; (void)f; (void)v; }
static void VKAPI_CALL noop_ts(VkCommandBuffer cb, VkPipelineStageFlagBits s, VkQueryPool qp, u32 q) {
    (void)cb; (void)s; (void)qp; (void)q;
}

// Simulate a preceding render pass drawing into src and a game flush before the next pass.
// Leaving src's pass open lets ensure_pass() close it via end_pass(), registering src in D.pend[].
static void begin_src_pass(void) {
    ensure_pass(src_col, slices, NULL, NULL, src_pipe);
    prepare_pass_draw();
    g_sync++;
}

static void issue_draw(Target* sample_tg, int region_copy) {
    D.draws++;
    D.pass_same_targets = D.rendering &&
                          !memcmp(D.pass_color, col, sizeof D.pass_color) &&
                          !memcmp(D.pass_slice, slices, sizeof D.pass_slice) &&
                          D.pass_depth == &depth;
    if (sample_tg) {
        sample_sync(sample_tg);
        if (region_copy) {
            VkImageView v = target_region_view(sample_tg, 960, 540);
            assert(v == sample_tg->sub_view);
        }
    }
    D.pass_same_targets = 0;
    ensure_pass(col, slices, &depth, NULL, pipeline);
    prepare_pass_draw();
    DynState state = {0};
    u32 id = (u32)(++D.slot[D.cur].ndraw);
    if (pass_start.pending || queued_draws)
        queue_draw(pipeline, desc_set, &id, sizeof id, &state, 0, VK_NULL_HANDLE, 0, VK_INDEX_TYPE_UINT16, id, 1);
    else
        record_draw(pipeline, desc_set, &id, sizeof id, &state, 0, VK_NULL_HANDLE, 0, VK_INDEX_TYPE_UINT16, id, 1);
}

static void test_repeated_splits(int enabled) {
    D.merge_passes = enabled;
    color.split_pipe = VK_NULL_HANDLE;
    color.split_after = 0;
    int b0 = begins;
    u64 mb0 = mem_bars, merged0 = D.pass_merges, pref0 = D.pass_prefixes, pd0 = D.pass_prefix_draws;
    u64 px0 = D.pass_merge_pixels;
    // The tail uses the same pipeline. Reopening it must not consume the
    // hint intended for the next occurrence of the whole pass.
    for (int i = 0; i < 12; i++) {
        begin_src_pass();
        issue_draw(NULL, 0);
        assert(pass_start.pending == (enabled && i > 0));
        issue_draw(&src, 0);
        issue_draw(&src, 0);
        end_rendering();
        assert(!inside && !queued_draws && !pass_start.pending && ends == begins);
        assert(drawn == D.slot[D.cur].ndraw);
    }
    int saved = enabled ? 11 : 0;
    // 12 iterations * (1 src pass + 2 color passes without merge) = 36 passes; merging avoids 11 splits -> 25 passes.
    assert(begins - b0 == 36 - saved);
    assert(D.pass_merges - merged0 == (u64)saved);
    assert(D.pass_prefixes - pref0 == (u64)saved);
    assert(D.pass_prefix_draws - pd0 == (u64)saved);
    assert(D.pass_merge_pixels - px0 == (u64)saved * color.w * color.h);
    assert(mem_bars - mb0 == 36);  // 12 end_pass attachment barriers + 12 hoisted/split sync barriers + 12 end_rendering barriers
    printf("sample_sync merge=%d: 36 draws, %d total passes (%d color passes), %lu splits avoided, %lu prefix draws\n",
           enabled, begins - b0, (begins - b0) - 12, (unsigned long)(D.pass_merges - merged0),
           (unsigned long)(D.pass_prefix_draws - pd0));
}

static void test_region_copy_hoist(int enabled) {
    D.merge_passes = enabled;
    color.split_pipe = VK_NULL_HANDLE;
    color.split_after = 0;
    int b0 = begins, cp0 = img_copies;
    u64 merged0 = D.pass_merges;
    for (int i = 0; i < 6; i++) {
        src.gen++;
        src.sub_gen = src.gen - 1;
        issue_draw(NULL, 0);
        assert(pass_start.pending == (enabled && i > 0));
        issue_draw(&src, 1);
        end_rendering();
        assert(!inside && !queued_draws && !pass_start.pending && ends == begins);
        assert(drawn == D.slot[D.cur].ndraw);
    }
    int saved = enabled ? 5 : 0;
    assert(begins - b0 == 12 - saved);
    assert(img_copies - cp0 == 6);
    assert(D.pass_merges - merged0 == (u64)saved);
    printf("region_copy merge=%d: 12 draws, %d passes, %d copies, %lu splits avoided\n",
           enabled, begins - b0, img_copies - cp0, (unsigned long)(D.pass_merges - merged0));
}

static void test_pre_batch_and_reupload_guard(void) {
    D.merge_passes = 1;
    D.recording = 1;
    VkCommandBuffer fake_tex_cb = (VkCommandBuffer)(uintptr_t)0x99;
    u64 cur_batch = D.flushes + 1;
    Tex t = {0};

    // Brand-new texture and clean first-in-batch re-upload use tex_cb (zero pass break).
    assert(tex_can_pre_batch_upload(&t, 1, cur_batch, 1, fake_tex_cb) == 1);
    assert(tex_can_pre_batch_upload(&t, 0, cur_batch, 1, fake_tex_cb) == 1);
    // Already sampled or uploaded in this batch, or in-flight GPU write -> cannot pre-batch.
    t.use_batch = cur_batch;
    assert(tex_can_pre_batch_upload(&t, 0, cur_batch, 1, fake_tex_cb) == 0);
    t.use_batch = 0;
    t.up_batch = cur_batch;
    assert(tex_can_pre_batch_upload(&t, 0, cur_batch, 1, fake_tex_cb) == 0);
    t.up_batch = 0;
    t.wr_tl = 1;
    assert(tex_can_pre_batch_upload(&t, 0, cur_batch, 1, fake_tex_cb) == 0);
    t.wr_tl = 0;
    // Disabled when merge_passes=0, capture active, or GPU profiler active.
    D.merge_passes = 0;
    assert(tex_can_pre_batch_upload(&t, 1, cur_batch, 1, fake_tex_cb) == 0);
    D.merge_passes = 1;
    g_cap_on = 1;
    assert(tex_can_pre_batch_upload(&t, 1, cur_batch, 1, fake_tex_cb) == 0);
    g_cap_on = 0;
    g_gp.mode = 1;
    assert(tex_can_pre_batch_upload(&t, 1, cur_batch, 1, fake_tex_cb) == 0);
    g_gp.mode = 0;

    // Same-pass texture re-upload hazard guard:
    // Queue draw 1 in a pending pass, then test hoisting for a texture sampled before vs during the prefix.
    color.split_pipe = pipeline;
    color.split_after = 2;
    u64 prior_draw = D.draws;
    issue_draw(NULL, 0);
    assert(pass_start.pending && queued_draws == 1);
    D.pass_same_targets = 1;
    // Texture sampled by the queued prefix draw (use_draw == start_draw) MUST NOT hoist.
    assert(try_hoist_before_pass(NULL, pass_start.start_draw) == 0);
    // Texture sampled strictly before this pass (use_draw <= prior_draw) MAY hoist.
    assert(try_hoist_before_pass(NULL, prior_draw) == 1);
    D.pass_same_targets = 0;
    end_rendering();
    assert(!inside && !queued_draws && ends == begins);
}

static void test_self_attachment_and_target_change_guards(void) {
    D.merge_passes = 1;
    color.split_pipe = pipeline;
    color.split_after = 2;
    issue_draw(NULL, 0);
    assert(pass_start.pending && queued_draws == 1);

    // Sampling an attachment bound in the open pass must never hoist.
    D.pass_same_targets = 1;
    assert(try_hoist_before_pass(&color, 0) == 0);
    assert(try_hoist_before_pass(&depth, 0) == 0);

    // Different-target draw (pass_same_targets == 0) must never hoist or pollute split_pipe.
    D.pass_same_targets = 0;
    u64 m0 = D.pass_merges;
    color.split_pipe = VK_NULL_HANDLE;
    assert(try_hoist_before_pass(&src, 0) == 0);
    assert(D.pass_merges == m0 && color.split_pipe == VK_NULL_HANDLE);
    end_rendering();
    assert(!inside && !queued_draws && ends == begins);
}

static void test_writeback_and_boundaries(void) {
    D.merge_passes = 1;

    // A pending linear writeback must prevent hoisting and flush before the next draw.
    color.split_pipe = pipeline;
    color.split_after = 2;
    issue_draw(NULL, 0);
    assert(pass_start.pending && queued_draws == 1);
    g_wb[0].img = color.img;
    g_wb[0].buf = (VkBuffer)(uintptr_t)1;
    g_wb[0].c = (VkBufferImageCopy){0, color.w, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {color.w, color.h, 1}};
    g_nwb = 1;
    D.pass_pend = 1;
    D.npend = 1;
    D.pend[0].t = &src;
    D.pend[0].sync = g_sync++;
    D.pass_same_targets = 1;
    assert(try_hoist_before_pass(&src, 0) == 0);
    D.pass_same_targets = 0;
    writeback_flush();
    assert(wb_copies == 1 && !g_nwb && !queued_draws && !inside);

    // Capture and GPU pass profiler disable delayed pass starts.
    color.split_pipe = pipeline;
    color.split_after = 5;
    g_cap_on = 1;
    issue_draw(NULL, 0);
    assert(inside && !pass_start.pending);
    end_rendering();
    g_cap_on = 0;

    g_gp.mode = 1;
    issue_draw(NULL, 0);
    assert(inside && !pass_start.pending);
    end_rendering();
    g_gp.mode = 0;

    // Stale hint with no late split still drains cleanly and expires.
    assert(color.split_pipe == pipeline);
    issue_draw(NULL, 0);
    assert(!inside && pass_start.pending && queued_draws == 1 && !color.split_pipe);
    end_rendering();
    assert(!inside && !queued_draws && drawn == D.slot[D.cur].ndraw && ends == begins);
}

static void test_depth_load_clear_sharing(void) {
    D.merge_passes = 1;
    col[0] = NULL;
    for (int i = 0; i < 2; i++) {
        if (i) begin_src_pass();
        int b0 = begins;
        VkClearAttachment cl = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, {.depthStencil = {0.25f, 0}}};
        ensure_pass(col, slices, &depth, &cl, VK_NULL_HANDLE);
        assert(!cl.aspectMask && pass_start.pending && !inside);
        cl.clearValue.depthStencil.depth = 1.0f;  // original value must be preserved in pass_start
        if (i) issue_draw(&src, 0);
        end_rendering();
        assert(begins == b0 + 1 && ends == begins && clears == i + 1);
    }
    col[0] = &color;
}

static void test_unused_depth_detach(void) {
    // DB_DEPTH_CONTROL bits: 0=STENCIL_ENABLE, 1=Z_ENABLE, 2=Z_WRITE_ENABLE, 3=DEPTH_BOUNDS_ENABLE
    // DB_RENDER_CONTROL bits: 0=DEPTH_CLEAR, 1=STENCIL_CLEAR
    assert(!gcn_dep_needed(0x0, 0x0));
    assert(!gcn_dep_needed(0x4, 0x0));   // Z_WRITE_ENABLE alone has no effect without Z_ENABLE
    assert(gcn_dep_needed(0x1, 0x0));    // STENCIL_ENABLE
    assert(gcn_dep_needed(0x2, 0x0));    // Z_ENABLE
    assert(gcn_dep_needed(0x8, 0x0));    // DEPTH_BOUNDS_ENABLE
    assert(gcn_dep_needed(0x0, 0x1));    // DEPTH_CLEAR
    assert(gcn_dep_needed(0x0, 0x2));    // STENCIL_CLEAR
}

int main(void) {
    vkCmdPipelineBarrier = mock_barrier;
    vkCmdBeginRendering = mock_begin;
    vkCmdEndRendering = mock_end;
    vkCmdBindPipeline = mock_bind_pipe;
    vkCmdBindDescriptorSets = mock_bind_desc;
    vkCmdPushConstants = mock_push;
    vkCmdDraw = mock_draw;
    vkCmdCopyImage = mock_copy_img;
    vkCmdCopyImageToBuffer = mock_copy_img_to_buf;
    vkCmdSetViewport = noop_vp;
    vkCmdSetScissor = noop_sc;
    vkCmdSetCullMode = noop_u32;
    vkCmdSetFrontFace = noop_u32;
    vkCmdSetPrimitiveTopology = noop_u32;
    vkCmdSetPrimitiveRestartEnable = noop_u32;
    vkCmdSetDepthTestEnable = noop_u32;
    vkCmdSetDepthWriteEnable = noop_u32;
    vkCmdSetDepthCompareOp = noop_u32;
    vkCmdSetDepthBias = noop_bias;
    vkCmdSetBlendConstants = noop_bc;
    vkCmdSetStencilTestEnable = noop_u32;
    vkCmdSetStencilOp = noop_sop;
    vkCmdSetStencilCompareMask = noop_sf;
    vkCmdSetStencilWriteMask = noop_sf;
    vkCmdSetStencilReference = noop_sf;
    vkCmdWriteTimestamp = noop_ts;
    static u16 gp_keys[64];
    g_gp.key[0] = gp_keys;
    g_gp.nkey = 1;

    g_dyn_ok = 1;
    g_gp.mode = 0;

    test_repeated_splits(0);
    test_repeated_splits(1);
    test_region_copy_hoist(0);
    test_region_copy_hoist(1);
    test_pre_batch_and_reupload_guard();
    test_self_attachment_and_target_change_guards();
    test_writeback_and_boundaries();
    test_depth_load_clear_sharing();
    test_unused_depth_detach();
    puts("pass merging, hoisting, pre-batch upload, writeback, clear and unused-depth checks OK");
    return 0;
}
