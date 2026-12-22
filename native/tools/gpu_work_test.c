// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic image dependencies. No device or game inputs required.
#include "../src/draw.c"
#include <assert.h>

void d1_log(const char* fmt, ...) {}
int d1vk_sep_ds_layout(void) { return 1; }

static int calls;
static VkImageMemoryBarrier2 last;
static void VKAPI_CALL record(VkCommandBuffer cb, const VkDependencyInfo* dep) {
    assert(dep->imageMemoryBarrierCount == 1);
    last = dep->pImageMemoryBarriers[0];
    assert(last.subresourceRange.aspectMask == VK_IMAGE_ASPECT_COLOR_BIT);
    assert(!last.subresourceRange.baseArrayLayer && last.subresourceRange.layerCount == VK_REMAINING_ARRAY_LAYERS);
    calls++;
}
PFN_vkCmdPipelineBarrier2 vkCmdPipelineBarrier2 = record;

static void attach(Target* t, u32 layer, ImgUse mode, int expected) {
    BarList bl = {0};
    Target* col[8] = {t};
    u32 slices[8] = {layer};
    ImgUse uses[8] = {mode};
    int before = calls;
    color_attachment_use(&bl, col, slices, uses, 0);
    bar_flush(&bl);
    assert(calls == before + expected);
    assert(t->state.layout == img_use_layout(mode));
    assert(t->state.wr_stage == VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
    assert(t->state.wr_access == VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    if (expected) {
        assert(last.image == t->img);
        assert(last.dstAccessMask & VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
        assert(last.dstAccessMask & VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    }
}

static void run_layers(u32 n) {
    Target t = {.layers = n, .img = (VkImage)(uintptr_t)1};
    int before = calls;
    for (u32 i = 0; i < n; i++) attach(&t, (i * 17) % n, IMG_COLOR_ATT, i == 0);
    assert(calls == before + 1);
    assert(last.oldLayout == VK_IMAGE_LAYOUT_UNDEFINED);
    // The volume copy still waits for every store, including the last layer.
    BarList bl = {0};
    img_use(&bl, t.img, &t.state, VK_IMAGE_ASPECT_COLOR_BIT, IMG_COPY_SRC);
    bar_flush(&bl);
    assert(calls == before + 2);
    assert(last.srcAccessMask == VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    assert(last.srcStageMask == VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
    assert(last.dstAccessMask == VK_ACCESS_2_TRANSFER_READ_BIT);
    attach(&t, 0, IMG_COLOR_ATT, 1);
    assert(last.srcStageMask == VK_PIPELINE_STAGE_2_COPY_BIT);
}

static void run_sampling(void) {
    const VkPipelineStageFlags2 fs = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    const VkPipelineStageFlags2 vs = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
    const VkPipelineStageFlags2 cs = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    const VkImageAspectFlags color = VK_IMAGE_ASPECT_COLOR_BIT;
    Target t = {.layers = 1, .img = (VkImage)(uintptr_t)3};
    Target depth = {.depth = 1};
    assert(sampled_use(&t, 1) == IMG_SAMPLE_GFX); // wide fallback
    D.fragment_targets = 1;
    assert(sampled_use(NULL, 1) == IMG_SAMPLE_GFX); // uploads and placeholders
    assert(sampled_use(&depth, 1) == IMG_DEPTH_RO);
    assert(sampled_use(&t, 0) == IMG_SAMPLE_GFX);
    assert(sampled_use(&t, 1) == IMG_SAMPLE_FS);
    BarList bl = {0};
    attach(&t, 0, IMG_COLOR_ATT, 1);
    img_use(&bl, t.img, &t.state, color, sampled_use(&t, 1));
    bar_flush(&bl);
    assert(last.srcStageMask == VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
    assert(last.srcAccessMask == VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    assert(last.dstStageMask == fs && last.dstAccessMask == VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    assert(!img_needs_barrier_ro(&t.state, last.newLayout, fs));
    assert(img_needs_barrier_ro(&t.state, last.newLayout, vs | fs));
    img_use(&bl, t.img, &t.state, color, IMG_SAMPLE_FS);
    assert(!bl.nimg);

    // A later VS descriptor must end the pass and extend visibility exactly once.
    img_use(&bl, t.img, &t.state, color, sampled_use(&t, 0));
    bar_flush(&bl);
    assert(last.oldLayout == last.newLayout && !last.srcAccessMask);
    assert(last.srcStageMask == fs && last.dstStageMask == vs);
    assert(last.dstAccessMask == VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    assert(!img_needs_barrier_ro(&t.state, last.newLayout, fs | vs));
    img_use(&bl, t.img, &t.state, color, IMG_SAMPLE_CS);
    bar_flush(&bl);
    assert(last.srcStageMask == (fs | vs) && last.dstStageMask == cs);
    assert(D.sample_widened == 2);
    attach(&t, 0, IMG_COLOR_ATT, 1);
    assert(last.srcStageMask == (fs | vs | cs));

    // Both stages in a single draw. The VS binding goes first, so there
    // must be just one barrier even before flushing the list.
    img_use(&bl, t.img, &t.state, color, sampled_use(&t, 0));
    img_use(&bl, t.img, &t.state, color, sampled_use(&t, 1));
    assert(bl.nimg == 1 && bl.img[0].dstStageMask == (vs | fs));
    bar_flush(&bl);
    assert(D.fragment_barriers == (u64)layout_opt());
}

static void run_depth_sampling(void) {
    const VkPipelineStageFlags2 fs = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    const VkPipelineStageFlags2 vs = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
    const VkPipelineStageFlags2 tests = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    Target t = {.depth = 1, .aview = (VkImageView)(uintptr_t)1, .img = (VkImage)(uintptr_t)4};
    VkImageAspectFlags aspects = dep_aspect(&t);
    BarList bl = {0};
    D.fragment_depth = 1;
    assert(sampled_use(&t, 0) == IMG_DEPTH_RO);
    assert(sampled_use(&t, 1) == IMG_DEPTH_SAMPLE_FS);
    for (int i = 0; i < 2; i++) {
        img_use(&bl, t.img, &t.state, aspects, IMG_DEPTH_ATT);
        assert(bl.nimg == 1);
        if (i) assert(bl.img[0].srcStageMask == (vs | fs | tests));
        bl.nimg = 0;
        // Vertex bindings are processed first for a shared resource.
        if (i) img_use(&bl, t.img, &t.state, aspects, sampled_use(&t, 0));
        img_use(&bl, t.img, &t.state, aspects, sampled_use(&t, 1));
        img_use(&bl, t.img, &t.state, aspects, sampled_use(&t, 1));
        assert(bl.nimg == 1 && bl.img[0].srcStageMask == tests);
        assert(bl.img[0].srcAccessMask == VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
        assert(bl.img[0].subresourceRange.aspectMask == aspects);
        assert(bl.img[0].newLayout == img_use_layout(IMG_DEPTH_RO));
        assert(bl.img[0].dstStageMask == (i ? (fs | vs | tests) : fs));
        if (!i) {
            assert(bl.img[0].dstAccessMask == VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
            assert(img_needs_barrier_ro(&t.state, t.state.layout, fs | vs));
            assert(img_needs_barrier_ro(&t.state, t.state.layout, tests));
            bl.nimg = 0;
            img_use(&bl, t.img, &t.state, aspects, IMG_DEPTH_RO);
            assert(bl.nimg == 1 && bl.img[0].srcStageMask == fs);
            assert(bl.img[0].oldLayout == bl.img[0].newLayout);
        }
        assert(bl.img[0].dstAccessMask == (VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_SHADER_SAMPLED_READ_BIT));
        assert(!img_needs_barrier_ro(&t.state, t.state.layout, tests | fs | vs));
        bl.nimg = 0;
    }
    assert(D.depth_fragment_barriers == (u64)layout_opt() && D.depth_widened == 1);
    img_use(&bl, t.img, &t.state, aspects, IMG_COPY_DST);
    bl.nimg = 0;
    img_use(&bl, t.img, &t.state, aspects, IMG_DEPTH_SAMPLE_FS);
    assert(bl.nimg == 1 && bl.img[0].srcStageMask == VK_PIPELINE_STAGE_2_COPY_BIT);
    bl.nimg = 0;
    img_use(&bl, t.img, &t.state, aspects, IMG_DEPTH_ATT);
    assert(bl.nimg == 1 && bl.img[0].srcStageMask == fs && bl.img[0].dstStageMask == tests);
}

static void run_stencil_keep(void) {
    Target t = {.depth = 1};
    assert(!stencil_keep_only(&t, 1, 0, 0, 0));
    D.readonly_stencil = 1;
    assert(stencil_keep_only(&t, 1, 0xfff000, 0, 0)); // back ops ignored
    assert(stencil_keep_only(&t, 0x81, 0, 0, 0));
    for (int i = 0; i < 6; i++)
        for (u32 op = 1; op < 16; op++)
            assert(!stencil_keep_only(&t, 0x81, op << (4 * i), 0, 0));
    assert(!stencil_keep_only(&t, 1, 0, 1, 0));
    assert(!stencil_keep_only(&t, 1, 0, 0, 1));
    D.nwb = 1;
    assert(!stencil_keep_only(&t, 1, 0, 0, 0));
    D.nwb = 0;
    D.rendering = 1;
    D.pass_depth = &t;
    D.pass_dep_use = IMG_DEPTH_GENERAL;
    assert(!stencil_keep_only(&t, 1, 0, 0, 0));
    D.pass_dep_use = IMG_DEPTH_ATT;
    Target* col[8] = {0};
    ImgUse uses[8], dep;
    compute_pass_use(col, 0, &t, 0, 1, 0, !stencil_keep_only(&t, 1, 0, 0, 0), uses, &dep);
    assert(dep == IMG_DEPTH_RO);
    D.pass_dep_use = dep;
    compute_pass_use(col, 0, &t, 0, 0, 0, !stencil_keep_only(&t, 1, 3, 0, 0), uses, &dep);
    assert(dep == IMG_DEPTH_ATT); // the next writer must leave the read-only pass
    D.rendering = 0;
    D.pass_depth = NULL;
}

static VkImageCopy region;
static int ncopy, nread, nwrite, nbuf, npair;

static void VKAPI_CALL record_barriers(VkCommandBuffer cb, const VkDependencyInfo* dep) {
    if (dep->imageMemoryBarrierCount) {
        assert(dep->imageMemoryBarrierCount == 2);
        const VkImageMemoryBarrier2* b = dep->pImageMemoryBarriers;
        assert(b[0].dstStageMask == VK_PIPELINE_STAGE_2_COPY_BIT && b[0].dstAccessMask == VK_ACCESS_2_TRANSFER_READ_BIT);
        assert(b[1].dstStageMask == VK_PIPELINE_STAGE_2_COPY_BIT && b[1].dstAccessMask == VK_ACCESS_2_TRANSFER_WRITE_BIT);
        assert(b[0].srcAccessMask == VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
        assert(b[0].subresourceRange.aspectMask == (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT));
        assert(b[1].subresourceRange.aspectMask == VK_IMAGE_ASPECT_COLOR_BIT);
        npair++;
    }
    if (dep->bufferMemoryBarrierCount) {
        assert(dep->bufferMemoryBarrierCount == 1);
        const VkBufferMemoryBarrier2* b = dep->pBufferMemoryBarriers;
        assert(b->srcStageMask == VK_PIPELINE_STAGE_2_COPY_BIT && b->dstStageMask == VK_PIPELINE_STAGE_2_COPY_BIT);
        assert(b->srcAccessMask == (nbuf ? VK_ACCESS_2_TRANSFER_WRITE_BIT : 0));
        assert(b->dstAccessMask == (nbuf ? VK_ACCESS_2_TRANSFER_READ_BIT : VK_ACCESS_2_TRANSFER_WRITE_BIT));
        nbuf++;
    }
}

static void VKAPI_CALL record_copy(VkCommandBuffer cb, VkImage src, VkImageLayout sl, VkImage dst,
                                  VkImageLayout dl, u32 count, const VkImageCopy* r) {
    assert(count == 1 && sl == img_use_layout(IMG_COPY_SRC) && dl == img_use_layout(IMG_COPY_DST));
    region = *r;
    ncopy++;
}
static void VKAPI_CALL record_read(VkCommandBuffer cb, VkImage src, VkImageLayout sl, VkBuffer buf,
                                  u32 count, const VkBufferImageCopy* r) {
    assert(count == 1 && nbuf == 1 && r->imageSubresource.aspectMask == VK_IMAGE_ASPECT_DEPTH_BIT);
    assert(r->imageOffset.x == 5 && r->imageOffset.y == 7 && !r->bufferOffset);
    nread++;
}
static void VKAPI_CALL record_write(VkCommandBuffer cb, VkBuffer buf, VkImage dst, VkImageLayout dl,
                                   u32 count, const VkBufferImageCopy* r) {
    assert(count == 1 && nbuf == 2 && nread == 1 && r->imageSubresource.aspectMask == VK_IMAGE_ASPECT_COLOR_BIT);
    assert(r->imageOffset.x == 5 && r->imageOffset.y == 7 && !r->bufferOffset);
    nwrite++;
}
PFN_vkCmdCopyImage vkCmdCopyImage = record_copy;
PFN_vkCmdCopyImageToBuffer vkCmdCopyImageToBuffer = record_read;
PFN_vkCmdCopyBufferToImage vkCmdCopyBufferToImage = record_write;

static void run_copies(void) {
    const VkImageAspectFlags z = VK_IMAGE_ASPECT_DEPTH_BIT, s = VK_IMAGE_ASPECT_STENCIL_BIT;
    const VkFormat ds = VK_FORMAT_D32_SFLOAT_S8_UINT;
    assert(!direct_ds_pair(ds, z, VK_FORMAT_R32_SFLOAT));
    assert(!direct_ds_pair(ds, s, VK_FORMAT_R8_UINT));
    D.direct_ds_copy = 1;
    assert(direct_ds_pair(ds, z, VK_FORMAT_R32_SFLOAT));
    assert(direct_ds_pair(VK_FORMAT_D32_SFLOAT, z, VK_FORMAT_R32_UINT));
    assert(direct_ds_pair(ds, s, VK_FORMAT_R8_UINT));
    assert(!direct_ds_pair(ds, z, VK_FORMAT_R8G8B8A8_UNORM));
    assert(!direct_ds_pair(ds, z | s, VK_FORMAT_R32_UINT));
    assert(!direct_ds_pair(VK_FORMAT_D32_SFLOAT, s, VK_FORMAT_R8_UINT));
    assert(!direct_ds_pair(VK_FORMAT_D24_UNORM_S8_UINT, z, VK_FORMAT_R32_SFLOAT));

    vkCmdPipelineBarrier2 = record_barriers;
    for (int i = 0; i < 3; i++) {
        Target src = {.depth = 1, .aview = (VkImageView)(uintptr_t)1, .img = (VkImage)(uintptr_t)2};
        Target dst = {.img = (VkImage)(uintptr_t)3};
        src.state = (ImgState){img_use_layout(IMG_DEPTH_ATT), VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                               VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT};
        const u32 plane = i == 1 ? s : z;
        copy_plane(target_plane(&src, plane), target_plane(&dst, VK_IMAGE_ASPECT_COLOR_BIT),
                   (VkRect2D){{5, 7}, {37, 29}}, 37 * 29 * (plane == z ? 4 : 1),
                   i == 2 ? (VkBuffer)(uintptr_t)4 : VK_NULL_HANDLE);
        assert(dst.state.wr_stage == VK_PIPELINE_STAGE_2_COPY_BIT);
        assert(src.state.rd_stage == VK_PIPELINE_STAGE_2_COPY_BIT);
        if (i != 2) {
            assert(ncopy == i + 1 && !nbuf && !nread && !nwrite);
            assert(region.srcSubresource.aspectMask == plane && region.dstSubresource.aspectMask == VK_IMAGE_ASPECT_COLOR_BIT);
            assert(region.srcOffset.x == 5 && region.dstOffset.x == 5 && region.srcOffset.y == 7 && region.dstOffset.y == 7);
            assert(region.extent.width == 37 && region.extent.height == 29 && region.extent.depth == 1);
        }
    }
    assert(npair == 3 && ncopy == 2 && nread == 1 && nwrite == 1 && nbuf == 2);
    assert(D.direct_depth == 1 && D.direct_stencil == 1 && D.staged_ds == 1 && D.direct_ds_bytes == 37 * 29 * 5);
}

static void run_damage(void) {
    const u32 z = VK_IMAGE_ASPECT_DEPTH_BIT, s = VK_IMAGE_ASPECT_STENCIL_BIT;
    Target t = {.depth = 1, .w = 128, .h = 96, .sub_img = (VkImage)(uintptr_t)1, .s8_img = (VkImage)(uintptr_t)2};
    VkRect2D a = {{11, 7}, {53, 20}}, b = {{3, 15}, {14, 30}};
    target_written(&t, s, a, 1);
    target_written(&t, s, b, 2);
    assert(t.gen == 2 && t.wstamp == 2);
    VkRect2D r = copy_damage(&t.s8_damage, t.gen, 0, t.w, t.h, 1);
    assert(r.offset.x == 3 && r.offset.y == 7 && r.extent.width == 61 && r.extent.height == 38);
    assert(!copy_damage(&t.sub_damage, t.gen, 0, 48, 32, 4).extent.width);
    assert(D.copy_reduced == 1 && D.copy_skipped == 1);
    assert(D.copy_bytes_saved == 128 * 96 - 61 * 38 + 48 * 32 * 4);

    // A depth-only update crossing the crop edge leaves a current stencil copy alone.
    t.s8_damage = (CopyDamage){.through = t.gen};
    target_written(&t, z, a, 3);
    assert(!copy_damage(&t.s8_damage, t.gen, 0, t.w, t.h, 1).extent.width);
    r = copy_damage(&t.sub_damage, t.gen, 0, 48, 32, 4);
    assert(r.offset.x == 11 && r.offset.y == 7 && r.extent.width == 37 && r.extent.height == 20);
    assert(!copy_damage(&t.sub_damage, t.gen, 0, 11, 32, 4).extent.width);
    assert(!copy_damage(&t.sub_damage, t.gen, 0, 48, 7, 4).extent.height);
    VkExtent2D e = {48, 32};
    assert(full_clear_rect(copy_damage(&t.sub_damage, t.gen, 1, 48, 32, 4), e));
    t.gen++;  // untracked change, e.g. alias import, followed by a tracked write
    target_written(&t, z | s, b, 4);
    assert(full_clear_rect(copy_damage(&t.sub_damage, t.gen, 0, 48, 32, 4), e));
    assert(full_clear_rect(copy_damage(&t.s8_damage, t.gen, 0, 48, 32, 1), e));

    Target color = {.sub_img = (VkImage)(uintptr_t)3};
    target_written(&color, VK_IMAGE_ASPECT_COLOR_BIT, b, 5);
    r = copy_damage(&color.sub_damage, color.gen, 0, 48, 32, 8);
    assert(r.offset.x == 3 && r.offset.y == 15 && r.extent.width == 14 && r.extent.height == 17);

    DynState n = {.sten = 1, .wmask = {0xff, 0}, .sop = {{0}, {VK_STENCIL_OP_REPLACE}}};
    assert(!draw_ds_aspects(&n)); // KEEP in front, masked out in back
    n.wmask[1] = 1;
    assert(draw_ds_aspects(&n) == s);
    n.dwe = 1;
    assert(draw_ds_aspects(&n) == (z | s));
    n.sten = 0;
    assert(draw_ds_aspects(&n) == z);

    u32 ctx[0x92] = {1};
    assert(alias_overwritten(ctx, &t));
    assert(!alias_overwritten(NULL, &t)); // colour attachments may limit the render area
    ctx[0x091] = ((t.h - 1) << 16) | t.w;
    assert(!alias_overwritten(ctx, &t));
    ctx[0x091] = (t.h << 16) | t.w;
    ctx[0x090] = 1;
    assert(!alias_overwritten(ctx, &t));
    ctx[0x090] = 0;
    ctx[0] = 2;
    assert(!alias_overwritten(ctx, &t));
    ctx[0] = 3;
    assert(alias_overwritten(ctx, &t));
    D.sun.scaled = 1;
    assert(!alias_overwritten(ctx, &t));
    D.sun.scaled = 0;
    D.full_target_copies = 1;
    assert(!alias_overwritten(ctx, &t));
    CopyDamage empty = {0};
    assert(full_clear_rect(copy_damage(&empty, 0, 0, 48, 32, 4), e));
    D.full_target_copies = 0;
}

int main(void) {
    run_layers(1);
    run_layers(32);
    run_layers(64);
    assert(D.layer_bar_saved == 31 + 63);
    Target t = {.layers = 64, .img = (VkImage)(uintptr_t)2};
    attach(&t, 1, IMG_COLOR_ATT, 1);
    attach(&t, 63, IMG_COLOR_ATT, 0);
    attach(&t, 1, IMG_COLOR_ATT, 1); // overlap with an earlier, non-adjacent pass
    assert(last.srcAccessMask == VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    attach(&t, 63, IMG_COLOR_ATT, 0);
    attach(&t, 2, IMG_COLOR_GENERAL, 1);
    attach(&t, 3, IMG_COLOR_ATT, 1);
    assert(last.srcStageMask & VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
    // A second output slot referencing this image must also be tracked.
    Target* col[8] = {&t, NULL, &t};
    u32 slices[8] = {2, 0, 5};
    ImgUse uses[8] = {0};
    BarList bl = {0};
    color_attachment_use(&bl, col, slices, uses, 0);
    assert(!bl.nimg);
    attach(&t, 5, IMG_COLOR_ATT, 1);
    const ImgUse other[] = {IMG_SAMPLE_GFX, IMG_SAMPLE_CS, IMG_COPY_SRC, IMG_COPY_DST, IMG_XFER_SRC, IMG_XFER_DST};
    for (u32 i = 0; i < sizeof other / sizeof *other; i++) {
        img_use(&bl, t.img, &t.state, VK_IMAGE_ASPECT_COLOR_BIT, other[i]);
        assert(bl.nimg == 1);
        bar_flush(&bl);
        attach(&t, i + 6, IMG_COLOR_ATT, 1);
    }
    t.state = (ImgState){0}; // image replacement
    attach(&t, 30, IMG_COLOR_ATT, 1);
    assert(last.oldLayout == VK_IMAGE_LAYOUT_UNDEFINED);
    run_sampling();
    run_depth_sampling();
    run_stencil_keep();
    run_copies();
    run_damage();
    puts("PASS: disjoint layers, feedback, depth and colour visibility, read-only stencil and per-aspect copies");
}
