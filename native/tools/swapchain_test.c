// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the production acquire and swapchain lifecycle without a window.
#include "../src/vk.c"
#include <assert.h>
#include <stdio.h>

static int locked, hidden, fail_create, fail_sem, calls, created, retired;
static int ui_open_val, ui_notice_val, ui_draws;
static u64 scanout_ns = 1000000000 / 60;
static VkResult results[2];
static VkSwapchainKHR live;
static int handles[8], semaphore;
static u8 ov_mem[2][64 * 64 * 4];

D1Settings g_set;
void d1_log(const char* fmt, ...) {}
void d1_render_present_lock(void) { assert(!locked); locked = 1; }
void d1_draw_unlock(void) { assert(locked); locked = 0; }
u64 d1_input_scanout_period(void) { return scanout_ns; }
int d1_input_window_pixels(u32* w, u32* h) { *w = 640; *h = 360; return hidden ? -1 : 0; }
int d1_ui_open(void) { return ui_open_val; }
int d1_ui_has_notice(void) { return ui_notice_val; }
int d1_ui_draw(u8* buf, u64 cap, int win_w, int win_h, int bgra, UiRect* out, int max) {
    ui_draws++;
    u32* px = (u32*)buf;
    px[0] = 0xFF804020u;
    out[0] = (UiRect){0, 0, 1, 1, 0};
    return 1;
}

static VkResult caps(VkPhysicalDevice pd, VkSurfaceKHR surface, VkSurfaceCapabilitiesKHR* c) {
    *c = (VkSurfaceCapabilitiesKHR){.currentExtent = {UINT32_MAX, UINT32_MAX}, .minImageCount = 2,
                                    .supportedCompositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR};
    return VK_SUCCESS;
}
static VkResult create(VkDevice d, const VkSwapchainCreateInfoKHR* ci, const VkAllocationCallbacks* a, VkSwapchainKHR* out) {
    assert(locked && ci->oldSwapchain == live && ci->minImageCount == (scanout_ns ? 2u : 3u));
    assert(ci->imageFormat == VK_FORMAT_A2B10G10R10_UNORM_PACK32);
    live = VK_NULL_HANDLE;
    if (fail_create) return VK_ERROR_OUT_OF_HOST_MEMORY;
    *out = live = (VkSwapchainKHR)&handles[created++];
    return VK_SUCCESS;
}
static VkResult images(VkDevice d, VkSwapchainKHR sc, u32* n, VkImage* out) {
    assert(sc == live && *n >= 2);
    *n = 2;
    return VK_SUCCESS;
}
static VkResult idle(VkDevice d) { return VK_SUCCESS; }
static void destroy(VkDevice d, VkSwapchainKHR sc, const VkAllocationCallbacks* a) {
    assert(sc == (VkSwapchainKHR)&handles[retired++]);
    if (sc == live) live = VK_NULL_HANDLE;
}
static VkResult sem_create(VkDevice d, const VkSemaphoreCreateInfo* ci, const VkAllocationCallbacks* a, VkSemaphore* out) {
    if (fail_sem) return VK_ERROR_OUT_OF_HOST_MEMORY;
    *out = (VkSemaphore)&semaphore;
    return VK_SUCCESS;
}
static void sem_destroy(VkDevice d, VkSemaphore sem, const VkAllocationCallbacks* a) {
    assert(sem == (VkSemaphore)&semaphore);
}
static VkResult acquire(VkDevice d, VkSwapchainKHR sc, u64 timeout, VkSemaphore sem, VkFence fence, u32* idx) {
    assert(!locked && !pthread_mutex_trylock(&vk.lock));
    pthread_mutex_unlock(&vk.lock);
    assert(sc && sc == live && timeout && timeout != UINT64_MAX);
    assert(sem == vk.acquired[1] && !fence && calls < 2);
    VkResult r = results[calls++];
    if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR) *idx = 1;
    return r;
}
static void check(VkResult first, VkResult second, int attempts, int rebuilt) {
    int resize = 0;
    u32 idx = UINT32_MAX;
    calls = 0;
    results[0] = first;
    results[1] = second;
    VkResult r = acquire_frame(1, &idx, &resize);
    assert(calls == attempts && resize == rebuilt && !locked);
    assert(r == results[calls - 1]);
    assert(idx == (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR ? 1 : UINT32_MAX));
}
int main(void) {
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR = caps;
    vkCreateSwapchainKHR = create;
    vkGetSwapchainImagesKHR = images;
    vkDeviceWaitIdle = idle;
    vkDestroySwapchainKHR = destroy;
    vkCreateSemaphore = sem_create;
    vkDestroySemaphore = sem_destroy;
    vkAcquireNextImageKHR = acquire;
    vk.sc_format = VK_FORMAT_A2B10G10R10_UNORM_PACK32;
    vk.acquired[1] = (VkSemaphore)&calls;
    assert(!rebuild_for_present());
    check(VK_SUCCESS, 0, 1, 0);
    check(VK_SUBOPTIMAL_KHR, 0, 1, 0);
    check(VK_ERROR_OUT_OF_DATE_KHR, 0, 1, 0);
    hidden = 1;
    check(VK_TIMEOUT, 0, 1, 0);
    hidden = 0;
    check(VK_TIMEOUT, VK_SUCCESS, 2, 1);
    assert(vk.next_acquire_rebuild);
    vk.next_acquire_rebuild = UINT64_MAX;
    check(VK_TIMEOUT, 0, 1, 0);
    vk.next_acquire_rebuild = 0;
    check(VK_NOT_READY, VK_TIMEOUT, 2, 1);
    vk.next_acquire_rebuild = 0;
    fail_create = 1;
    check(VK_TIMEOUT, 0, 1, 1);
    assert(!vk.sc && retired == created);
    fail_create = 0;
    assert(!rebuild_for_present());
    fail_sem = 1;
    assert(rebuild_for_present() < 0 && !vk.sc && retired == created);
    fail_sem = 0;
    assert(!rebuild_for_present());
    check(VK_SUCCESS, 0, 1, 0);
    // Timeout recovery also works without scanout pacing (3-image swapchain).
    scanout_ns = 0;
    assert(!rebuild_for_present());
    vk.next_acquire_rebuild = 0;
    check(VK_TIMEOUT, VK_SUCCESS, 2, 1);
    // Overlay cache: 20 Hz stats redraw, immediate redraw while F10 panel is open.
    g_ov[0].map = ov_mem[0]; g_ov[0].size = sizeof ov_mem[0];
    g_ov[1].map = ov_mem[1]; g_ov[1].size = sizeof ov_mem[1];
    VkBufferImageCopy copies[4];
    g_set.stats = 0; ui_open_val = 0; ui_notice_val = 0;
    assert(overlay_prepare(0, 64, 64, copies) == 0 && ui_draws == 0);
    g_set.stats = 2;
    assert(overlay_prepare(0, 64, 64, copies) == 1 && ui_draws == 1);
    assert(overlay_prepare(1, 64, 64, copies) == 1 && ui_draws == 2);
    // Subsequent frames within 50 ms reuse cached double-buffered staging buffers.
    assert(overlay_prepare(0, 64, 64, copies) == 1 && ui_draws == 2);
    assert(overlay_prepare(1, 64, 64, copies) == 1 && ui_draws == 2);
    // Simulated 50 ms tick triggers one refresh per slot.
    g_ov_cache.last_ns -= 60000000ull;
    assert(overlay_prepare(0, 64, 64, copies) == 1 && ui_draws == 3);
    assert(overlay_prepare(1, 64, 64, copies) == 1 && ui_draws == 4);
    assert(overlay_prepare(0, 64, 64, copies) == 1 && ui_draws == 4);
    // Interactive F10 panel redraws every frame.
    ui_open_val = 1;
    assert(overlay_prepare(0, 64, 64, copies) == 1 && ui_draws == 5);
    assert(overlay_prepare(0, 64, 64, copies) == 1 && ui_draws == 6);
    ui_open_val = 0;
    assert(overlay_prepare(0, 64, 64, copies) == 1 && ui_draws == 7);
    assert(overlay_prepare(0, 64, 64, copies) == 1 && ui_draws == 7);
    puts("Swapchain timeout, retirement, and overlay cache tests passed");
}
