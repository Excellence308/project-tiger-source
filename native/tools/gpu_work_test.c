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
    puts("PASS: disjoint layers, repeated writes, multiple slots, feedback, copies and sampling");
}
