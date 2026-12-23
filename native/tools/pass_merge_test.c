// SPDX-License-Identifier: GPL-2.0-or-later
// Dynamic rendering command order with synthetic targets. No Vulkan device.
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
int d1vk_sep_ds_layout(void) { return 1; }
int d1vk_extra2_ok(void) { return 0; }
u32 d1vk_find_mem(u32 bits, VkMemoryPropertyFlags want) { return 0; }
int d1_vk_guest_buffer(u64 addr, u64 len, VkBuffer* buf, u64* off) {
    *buf = (VkBuffer)(uintptr_t)1;
    *off = 0;
    return 0;
}

static Target color = {.w = 1920, .h = 1080, .fmt = VK_FORMAT_R8G8B8A8_UNORM,
                       .img = (VkImage)(uintptr_t)1, .view = (VkImageView)(uintptr_t)1};
static Target src = {.img = (VkImage)(uintptr_t)2};
static Target depth = {.w = 1920, .h = 1080, .depth = 1, .img = (VkImage)(uintptr_t)3,
                       .aview = (VkImageView)(uintptr_t)3};
static VkPipeline pipeline = (VkPipeline)(uintptr_t)1;
static Target* col[8] = {&color};
static ImgUse uses[8];
static u32 slices[8];
static int inside, begins, ends, clears, copies;
static u32 pushed, drawn;
static VkPipelineStageFlags2 readers;

static void VKAPI_CALL barriers(VkCommandBuffer cb, const VkDependencyInfo* info) {
    assert(!inside);
    for (u32 i = 0; i < info->imageMemoryBarrierCount; i++) {
        const VkImageMemoryBarrier2* b = &info->pImageMemoryBarriers[i];
        if (b->image == src.img) readers = b->dstStageMask;
        for (u32 j = 0; j < i; j++) assert(info->pImageMemoryBarriers[j].image != b->image);
    }
}

static void VKAPI_CALL begin(VkCommandBuffer cb, const VkRenderingInfo* info) {
    assert(!inside && info->renderArea.extent.width == color.w);
    inside = 1;
    begins++;
    if (info->colorAttachmentCount) {
        const VkRenderingAttachmentInfo* c = info->pColorAttachments;
        assert(c->imageView == color.view && c->loadOp == VK_ATTACHMENT_LOAD_OP_LOAD);
        assert(c->storeOp == VK_ATTACHMENT_STORE_OP_STORE);
    }
    const VkRenderingAttachmentInfo* d = info->pDepthAttachment;
    if (d && d->loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR) {
        assert(d->imageView == depth.aview && d->clearValue.depthStencil.depth == 0.25f);
        assert(info->pStencilAttachment->loadOp == VK_ATTACHMENT_LOAD_OP_LOAD);
        clears++;
    }
}
static void VKAPI_CALL end(VkCommandBuffer cb) {
    assert(inside);
    inside = 0;
    ends++;
}
static void VKAPI_CALL push(VkCommandBuffer cb, VkPipelineLayout layout, VkShaderStageFlags stages,
                            u32 offset, u32 size, const void* data) {
    assert(inside && size == sizeof(u32));
    pushed = *(const u32*)data;
}
static void VKAPI_CALL draw(VkCommandBuffer cb, u32 count, u32 instances, u32 first, u32 base) {
    assert(inside && pushed == count && count == drawn + 1);
    drawn++;
}
static void VKAPI_CALL copy(VkCommandBuffer cb, VkImage image, VkImageLayout layout, VkBuffer buffer,
                            u32 count, const VkBufferImageCopy* regions) {
    assert(!inside && image == color.img && count == 1);
    assert(regions->imageExtent.width == color.w && regions->imageExtent.height == color.h);
    copies++;
}

static void issue(const TexBind* tb) {
    ensure_pass(col, slices, uses, &depth, IMG_DEPTH_ATT, tb, tb != NULL, 0, NULL, pipeline);
    prepare_pass_draw(0);
    DynState state = {0};
    u32 id = ++D.slot[D.cur].ndraw;
    if (pass_start.pending)
        queue_draw(pipeline, NULL, NULL, NULL, NULL, &id, sizeof id, &state, 0, NULL, 0, 0, id, 1);
    else
        record_draw(pipeline, NULL, &id, sizeof id, &state, 0, NULL, 0, 0, id, 1);
}

static TexBind texture(void) {
    src.state = (ImgState){.layout = img_use_layout(IMG_COLOR_ATT),
                           .wr_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                           .wr_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT};
    return (TexBind){.img = src.img, .tg = &src, .state = &src.state,
                     .aspect = VK_IMAGE_ASPECT_COLOR_BIT, .sample_use = IMG_SAMPLE_FS};
}

static void repeated(int enabled) {
    D.merge_passes = enabled;
    int before = begins;
    u64 cmds = D.bar_cmds, images = D.bar_imgs, merged = D.pass_merges;
    // The tail uses the same pipeline. Reopening it must not consume the
    // hint intended for the next occurrence of the whole pass.
    for (int i = 0; i < 12; i++) {
        TexBind tb = texture();
        issue(NULL);
        assert(pass_start.pending == (enabled && i));
        issue(&tb);
        issue(&tb);
        end_rendering();
        assert(!inside && !queued_draws && !pass_start.pending && ends == begins);
        assert(drawn == D.slot[D.cur].ndraw);
    }
    int saved = enabled ? 11 : 0;
    assert(begins - before == 24 - saved && D.pass_merges - merged == (u64)saved);
    assert(D.bar_cmds - cmds == (u64)(24 - saved));
    assert(D.bar_imgs - images == (u64)(60 - 2 * saved));
    assert(D.pass_prefix_draws == (u64)saved && !deferred_groups);
    printf("merge=%d: 36 draws, %d passes, %lu barrier calls, %lu image barriers\n",
           enabled, begins - before, D.bar_cmds - cmds, D.bar_imgs - images);
}

static void boundaries(void) {
    color.split_pipe = pipeline;
    color.split_after = 5;
    g_cap_on = 1;
    issue(NULL);
    assert(inside && !pass_start.pending);
    end_rendering();
    g_cap_on = 0;
    g_gpu_prof = GPU_PROF_ALL;
    issue(NULL);
    assert(inside && !pass_start.pending);
    end_rendering();
    g_gpu_prof = GPU_PROF_OFF;
    uses[0] = IMG_COLOR_GENERAL;
    issue(NULL);
    assert(inside && !pass_start.pending);
    end_rendering();
    uses[0] = IMG_COLOR_ATT;

    // Stale hint, no late reader. An intervening buffer dependency
    // still drains the prefix before opening a new pass.
    issue(NULL);
    assert(!inside && queued_draws == 1);
    u64 breaks = D.pb_buf_wr;
    D.buf_wr_stage = VK_PIPELINE_STAGE_2_COPY_BIT;
    D.buf_wr_access = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    issue(NULL);
    assert(!queued_draws && inside && D.pb_buf_wr == breaks + 1);
    assert(!color.split_pipe && drawn == D.slot[D.cur].ndraw);
    end_rendering();

    // A compile miss hands the queue back to pipeline lookahead.
    color.split_pipe = pipeline;
    issue(NULL);
    assert(!inside && queued_draws == 1);
    prepare_pass_draw(1);
    assert(inside && !queued_draws && drawn == D.slot[D.cur].ndraw);
    end_rendering();
}

static void test_feedback_non_sticky(void) {
    col[0] = &color;
    D.rendering = 0;
    D.pass_col_general_mask = 0;
    D.pass_col_dirty_mask = 0;
    D.pass_col_sampled_mask = 0;
    D.pass_dep_dirty = 0;
    D.pass_dep_sampled = 0;
    u64 fb0 = D.pb_feedback, use0 = D.pb_use;
    int b0 = begins;

    ImgUse wcol[8], wdep;
    // Draw 1: color feedback draw (samples + writes col[0]) -> enters IMG_COLOR_GENERAL
    compute_pass_use(col, 1u, &depth, 0, 0, 0, 0, wcol, &wdep);
    assert(wcol[0] == IMG_COLOR_GENERAL && wdep == IMG_DEPTH_ATT);
    ensure_pass_ex(col, slices, wcol, &depth, wdep, NULL, 0, 0, NULL, pipeline, 1u, 1u, 0, 0, 0, 0);
    D.pass_col_dirty_mask |= 1u;
    D.pass_col_sampled_mask |= 1u;
    assert(begins == b0 + 1 && D.pb_feedback == fb0);

    // Draw 2: consecutive feedback draw on col[0] -> must break with RAW/WAR feedback barrier
    compute_pass_use(col, 1u, &depth, 0, 0, 0, 0, wcol, &wdep);
    assert(wcol[0] == IMG_COLOR_GENERAL);
    ensure_pass_ex(col, slices, wcol, &depth, wdep, NULL, 0, 0, NULL, pipeline, 1u, 1u, 0, 0, 0, 0);
    D.pass_col_dirty_mask |= 1u;
    D.pass_col_sampled_mask |= 1u;
    assert(begins == b0 + 2 && D.pb_feedback == fb0 + 1);

    // Draw 3: non-sampling write to col[0] -> exits sticky IMG_COLOR_GENERAL cleanly back to IMG_COLOR_ATT
    compute_pass_use(col, 0u, &depth, 0, 0, 0, 0, wcol, &wdep);
    assert(wcol[0] == IMG_COLOR_ATT);
    ensure_pass_ex(col, slices, wcol, &depth, wdep, NULL, 0, 0, NULL, pipeline, 0u, 1u, 0, 0, 0, 0);
    D.pass_col_dirty_mask |= 1u;
    assert(begins == b0 + 3 && D.pb_use == use0 + 1 && D.pb_feedback == fb0 + 1);

    // Draws 4..6: further non-sampling writes stay in IMG_COLOR_ATT with zero pass breaks
    for (int i = 0; i < 3; i++) {
        compute_pass_use(col, 0u, &depth, 0, 0, 0, 0, wcol, &wdep);
        assert(wcol[0] == IMG_COLOR_ATT);
        ensure_pass_ex(col, slices, wcol, &depth, wdep, NULL, 0, 0, NULL, pipeline, 0u, 1u, 0, 0, 0, 0);
        D.pass_col_dirty_mask |= 1u;
    }
    assert(begins == b0 + 3 && D.pb_feedback == fb0 + 1);
    end_rendering();

    // Depth feedback -> read-only depth draw (no break!) -> depth-writing draw (exits GENERAL once)
    b0 = begins; fb0 = D.pb_feedback;
    compute_pass_use(col, 0u, &depth, 1, 0, 1, 0, wcol, &wdep);
    assert(wdep == IMG_DEPTH_GENERAL);
    ensure_pass_ex(col, slices, wcol, &depth, wdep, NULL, 0, 0, NULL, pipeline, 0u, 1u, 1, 0, 1, 0);
    D.pass_col_dirty_mask |= 1u;
    D.pass_dep_dirty |= 1u;
    D.pass_dep_sampled |= 1u;
    assert(begins == b0 + 1);

    // Non-sampling, non-writing depth draw stays in IMG_DEPTH_GENERAL with zero break
    compute_pass_use(col, 0u, &depth, 0, 0, 0, 0, wcol, &wdep);
    assert(wdep == IMG_DEPTH_GENERAL);
    ensure_pass_ex(col, slices, wcol, &depth, wdep, NULL, 0, 0, NULL, pipeline, 0u, 1u, 0, 0, 0, 0);
    assert(begins == b0 + 1 && D.pb_feedback == fb0);

    // Non-sampling depth-writing draw leaves IMG_DEPTH_GENERAL cleanly back to IMG_DEPTH_ATT
    compute_pass_use(col, 0u, &depth, 0, 0, 1, 0, wcol, &wdep);
    assert(wdep == IMG_DEPTH_ATT);
    ensure_pass_ex(col, slices, wcol, &depth, wdep, NULL, 0, 0, NULL, pipeline, 0u, 1u, 0, 0, 1, 0);
    D.pass_dep_dirty |= 1u;
    assert(begins == b0 + 2 && D.pb_feedback == fb0);
    end_rendering();
}

int main(void) {
    vkCmdPipelineBarrier2 = barriers;
    vkCmdBeginRendering = begin;
    vkCmdEndRendering = end;
    vkCmdPushConstants = push;
    vkCmdDraw = draw;
    vkCmdCopyImageToBuffer = copy;
    D.last_pipe = pipeline;
    D.sample_layout = img_use_layout(IMG_SAMPLE_FS);
    g_dyn_ok = 1;
    g_gpu_prof = GPU_PROF_OFF;
    repeated(0);
    repeated(1);

    // A deferred FS transition followed by a VS read has one wide destination.
    TexBind tb = texture();
    issue(&tb);
    assert(queued_draws == 1);
    tb.sample_use = IMG_SAMPLE_GFX;
    issue(&tb);
    assert(readers == (VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT));
    end_rendering();

    // A real linear writeback still ends the pass before the next draw.
    tb = texture();
    issue(NULL);
    assert(pass_start.pending);
    color.wb_pitch = color.w;
    color.wb_dirty = 1;
    D.wb_list[D.nwb++] = &color;
    issue(&tb);
    assert(copies == 1 && !D.nwb && !color.wb_dirty && !queued_draws);
    end_rendering();
    boundaries();

    // A clear and the first sample share a pass. Ending without a draw
    // still executes the clear, including the original stencil LOAD.
    col[0] = NULL;
    for (int i = 0; i < 2; i++) {
        int before = begins;
        VkClearAttachment cl = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, {.depthStencil = {0.25f, 0}}};
        ensure_pass(col, slices, uses, &depth, IMG_DEPTH_ATT, NULL, 0, 0, &cl, NULL);
        assert(!cl.aspectMask && pass_start.pending && !inside);
        cl.clearValue.depthStencil.depth = 1;
        if (i) {
            tb = texture();
            issue(&tb);
        }
        end_rendering();
        assert(begins == before + 1 && ends == begins && clears == i + 1);
    }
    test_feedback_non_sticky();
    puts("pass ordering, read scope, writeback, feedback and clear preservation OK");
}
