// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the production acquire and swapchain lifecycle without a window.
#include "../src/vk.c"
#include <assert.h>
#include <stdio.h>

static int locked, hidden, fail_create, fail_sem, calls, created, retired, fail_logs;
static VkResult results[2];
static VkSwapchainKHR live;
static int handles[8], semaphore;

D1Settings g_set;
void d1_log(const char* fmt, ...) {
    if (strstr(fmt, "acquire failed:")) fail_logs++;
}
void d1_draw_lock(void) { assert(!locked); locked = 1; }
void d1_draw_unlock(void) { assert(locked); locked = 0; }
int d1_input_window_pixels(u32* w, u32* h) { *w = 640; *h = 360; return 0; }
int d1_input_window_hidden(void) { return hidden; }

static VkResult caps(VkPhysicalDevice pd, VkSurfaceKHR surface, VkSurfaceCapabilitiesKHR* c) {
    *c = (VkSurfaceCapabilitiesKHR){.currentExtent = {UINT32_MAX, UINT32_MAX}, .minImageCount = 2,
                                    .supportedCompositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR};
    return VK_SUCCESS;
}
static VkResult create(VkDevice d, const VkSwapchainCreateInfoKHR* ci, const VkAllocationCallbacks* a, VkSwapchainKHR* out) {
    assert(locked && ci->oldSwapchain == live && ci->minImageCount == 3u);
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
    assert((sem == vk.acquired[0] || sem == vk.acquired[1]) && !fence && calls < 2);
    VkResult r = results[calls++];
    if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR) *idx = 1;
    return r;
}
static void check(VkResult first, VkResult second, int attempts) {
    u32 idx = UINT32_MAX;
    calls = 0;
    results[0] = first;
    results[1] = second;
    VkResult r = acquire_frame(1, &idx);
    assert(calls == attempts && !locked);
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
    vk.sc_format = VK_FORMAT_B8G8R8A8_UNORM;
    vk.acquired[1] = (VkSemaphore)&calls;
    assert(!rebuild_for_present());
    check(VK_SUCCESS, 0, 1);
    check(VK_SUBOPTIMAL_KHR, 0, 1);
    check(VK_ERROR_OUT_OF_DATE_KHR, 0, 1);
    hidden = 1;
    check(VK_TIMEOUT, 0, 1);
    // Repeated timeouts log once per stall, reset on success/out-of-date.
    log_acquire_result(VK_TIMEOUT);
    log_acquire_result(VK_TIMEOUT);
    assert(fail_logs == 1);
    log_acquire_result(VK_NOT_READY);
    assert(fail_logs == 2);
    log_acquire_result(VK_SUCCESS);
    log_acquire_result(VK_TIMEOUT);
    assert(fail_logs == 3);
    log_acquire_result(VK_ERROR_OUT_OF_DATE_KHR);
    assert(vk.acquire_err == VK_SUCCESS);
    hidden = 0;
    check(VK_TIMEOUT, VK_SUCCESS, 2);
    assert(vk.next_acquire_rebuild);
    vk.next_acquire_rebuild = UINT64_MAX;
    check(VK_TIMEOUT, 0, 1);
    vk.next_acquire_rebuild = 0;
    check(VK_NOT_READY, VK_TIMEOUT, 2);
    vk.next_acquire_rebuild = 0;
    fail_create = 1;
    check(VK_TIMEOUT, 0, 1);
    assert(!vk.sc && retired == created);
    fail_create = 0;
    assert(!rebuild_for_present());
    fail_sem = 1;
    assert(rebuild_for_present() < 0 && !vk.sc && retired == created);
    fail_sem = 0;
    assert(!rebuild_for_present());
    check(VK_SUCCESS, 0, 1);
    puts("Swapchain timeout and retirement tests passed");
}
