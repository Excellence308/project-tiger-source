// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the production acquire and swapchain lifecycle without a window.
#include "../src/vk.c"
#include <assert.h>
#include <dirent.h>
#include <stdio.h>

static int locked, fail_create, fail_sem, calls, created, retired;
static VkResult results[2];
static VkSwapchainKHR live;
static uint64_t flags;
static int handles[8], semaphore;

D1Settings g_set;
static u64 pages_gen = 1;
u64 d1_gpu_pages_gen(void) { return pages_gen; }
void d1_log(const char* fmt, ...) {}
void d1_draw_lock(void) { assert(!locked); locked = 1; }
void d1_draw_unlock(void) { assert(locked); locked = 0; }
int d1_input_window_pixels(u32* w, u32* h) { *w = 640; *h = 360; return 0; }  // a hidden window keeps its size
static uint64_t window_flags(void* window) { return flags; }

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
    assert(sem == vk.acquired[1] && !fence && calls < 2);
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
// D1_DIRECT_VSHARP: an address only for a range wholly inside one shared import, and only while the maps are unchanged
static void direct_address(void) {
    u64 dev = 0;
    vk.imp[0] = (struct Import){.va = 0x10000, .len = 0x8000, .dev = 0x900000};
    vk.nimp = 1;
    vk.imp_gen = pages_gen;
    assert(!d1_vk_guest_dev(0x10100, 0x100, &dev) && dev == 0x900100);
    assert(!d1_vk_guest_dev(0x17f00, 0x100, &dev) && d1_vk_guest_dev(0x17f00, 0x101, &dev));  // past the end
    assert(d1_vk_guest_dev(0xfff0, 0x20, &dev) && d1_vk_guest_dev(0x18000, 4, &dev) && d1_vk_guest_dev(0x10000, ~0ull, &dev));
    pages_gen++;  // unmapped or remapped since
    assert(d1_vk_guest_dev(0x10100, 0x100, &dev));
    vk.imp_gen = pages_gen;
    vk.imp[0].mirror = 1;
    assert(d1_vk_guest_dev(0x10100, 0x100, &dev));
    vk.imp[0].mirror = 0;
    geo.on = 1;
    assert(d1_vk_guest_dev(0x10100, 0x100, &dev));
    geo.on = 0;
    vk.nimp = 0;
}

// the F12 screenshot: RGB pixels, one file per press under its own name, nothing left when the write fails
const char* g_userdir;
static int save_fails;
const char* d1_input_picture_ext(void) { return "png"; }
int d1_input_save_picture(const char* path, void* rgb, int w, int h) {
    assert(w == 2 && h == 1 && !memcmp(rgb, (u8[]){3, 2, 1, 7, 6, 5}, 6) && strstr(path, ".png.tmp"));
    FILE* o = fopen(path, "wb");
    assert(o && !fclose(o));
    return save_fails ? -1 : 0;
}
static void screenshot(void) {
    char dir[] = "/tmp/d1shot-XXXXXX", sub[64], path[400];
    assert(mkdtemp(dir));
    g_userdir = dir;
    for (int i = 0; i < 3; i++) {
        d1_shot_request();
        assert(atomic_load(&g_shot_key) == SHOT_ASKED);
        atomic_store(&g_shot_key, SHOT_BUSY);
        d1_shot_request();  // ignored while one is being saved
        assert(atomic_load(&g_shot_key) == SHOT_BUSY);
        ShotCopy* s = malloc(sizeof *s + 8);
        *s = (ShotCopy){2, 1, 1};
        memcpy(s->px, (u8[]){1, 2, 3, 255, 5, 6, 7, 255}, 8);  // BGRA
        save_fails = i == 2;
        shot_write(s);
        assert(atomic_load(&g_shot_key) == SHOT_IDLE);
    }
    snprintf(sub, sizeof sub, "%s/screenshots", dir);
    DIR* d = opendir(sub);
    assert(d);
    int files = 0;
    for (struct dirent* e; (e = readdir(d));) {
        if (e->d_name[0] == '.') continue;
        assert(!strstr(e->d_name, ".tmp") && strstr(e->d_name, ".png"));
        snprintf(path, sizeof path, "%s/%s", sub, e->d_name);
        unlink(path);
        files++;
    }
    closedir(d);
    assert(files == 2);
    rmdir(sub);
    rmdir(dir);
}

static void modal_cursor_bitmap(void) {
    enum { SZ = 40 };
    u32 px[SZ * SZ];
    render_d2_cursor_premul_rgba(px, SZ);
    // Transparent corners outside the chevron silhouette
    assert(px[0] == 0 && px[SZ - 1] == 0 && px[(SZ - 1) * SZ] == 0 && px[SZ * SZ - 1] == 0);
    // Every pixel must satisfy premultiplied RGBA (r, g, b <= a) and have interior + outline coverage
    int opaque = 0, bright = 0;
    for (int i = 0; i < SZ * SZ; i++) {
        u8 r = (u8)(px[i] & 0xFFu);
        u8 g = (u8)((px[i] >> 8) & 0xFFu);
        u8 b = (u8)((px[i] >> 16) & 0xFFu);
        u8 a = (u8)((px[i] >> 24) & 0xFFu);
        assert(r <= a && g <= a && b <= a);
        if (a == 255) {
            opaque++;
            if (r > 200 && g > 200 && b > 200) bright++;
        }
    }
    assert(opaque > 50 && bright > 20);
}

int main(void) {
    modal_cursor_bitmap();
    screenshot();
    direct_address();
    // which functions may be asked of vkGetDeviceProcAddr (a layer can answer for the others wrongly)
    assert(!device_level("vkGetPhysicalDeviceSurfaceSupportKHR") && !device_level("vkGetPhysicalDeviceFormatProperties"));
    assert(!device_level("vkEnumeratePhysicalDevices") && !device_level("vkCreateInstance") && !device_level("vkCreateDevice"));
    assert(device_level("vkGetDeviceQueue") && device_level("vkCreateSwapchainKHR") && device_level("vkQueuePresentKHR") && device_level("vkCmdDraw"));

    vkGetPhysicalDeviceSurfaceCapabilitiesKHR = caps;
    vkCreateSwapchainKHR = create;
    vkGetSwapchainImagesKHR = images;
    vkDeviceWaitIdle = idle;
    vkDestroySwapchainKHR = destroy;
    vkCreateSemaphore = sem_create;
    vkDestroySemaphore = sem_destroy;
    vkAcquireNextImageKHR = acquire;
    sdl_window_flags = window_flags;
    vk.sc_format = VK_FORMAT_B8G8R8A8_UNORM;
    vk.acquired[1] = (VkSemaphore)&calls;
    assert(!rebuild_for_present());
    check(VK_SUCCESS, 0, 1);
    check(VK_SUBOPTIMAL_KHR, 0, 1);
    check(VK_ERROR_OUT_OF_DATE_KHR, 0, 1);
    for (flags = 0x4; flags <= 0x40; flags <<= 1) {  // occluded, hidden, (not 0x10: borderless), minimised
        if (flags == 0x10 || flags == 0x20) continue;
        check(VK_TIMEOUT, 0, 1);
        assert(!vk.next_acquire_rebuild);
    }
    flags = 0;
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
