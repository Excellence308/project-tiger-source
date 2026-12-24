// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the production acquire and swapchain lifecycle without a window.
#include "../src/vk.c"
#include <assert.h>
#include <stdio.h>

static int locked, fail_create, fail_sem, calls, created, retired;
static VkResult results[2];
static VkSwapchainKHR live;
static uint64_t flags;
static int handles[8], semaphore;
static int idle_calls, copy_calls, barrier_calls;
static u32 copy_regions;
static VkBufferCopy last_copies[64];
static u64 mock_gen;
static int mock_nreg;
static u64 mock_regs[8][4];
static u64 mock_stage[D1_GPU_PAGES];
static VkBuffer mock_bufs[8];

D1Settings g_set;
void d1_log(const char* fmt, ...) {}
int d1_mem_valid(u64 addr, u64 len) { (void)addr; (void)len; return 1; }
u64 d1_flip_count(void) { return 0; }
u64 d1_gpu_work_count(void) { return 0; }
u64 d1_gpu_work_current(void) { return 0; }
int d1_gpu_regions(u64* gen, u64 (*out)[4], int max) {
    *gen = mock_gen;
    int n = mock_nreg < max ? mock_nreg : max;
    for (int i = 0; i < n; i++) memcpy(out[i], mock_regs[i], sizeof mock_regs[i]);
    return n;
}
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
static VkResult idle(VkDevice d) { (void)d; idle_calls++; return VK_SUCCESS; }
static void cmd_copy_buf(VkCommandBuffer cb, VkBuffer src, VkBuffer dst, u32 n, const VkBufferCopy* r) {
    (void)cb;
    assert(src == vk.table_stage_buf && dst == vk.table_buf && n > 0 && n <= 64);
    copy_calls++;
    copy_regions = n;
    memcpy(last_copies, r, n * sizeof *r);
}
static void cmd_barrier(VkCommandBuffer cb, VkPipelineStageFlags s, VkPipelineStageFlags d, VkDependencyFlags f,
                        u32 nm, const VkMemoryBarrier* m, u32 nb, const VkBufferMemoryBarrier* b, u32 ni, const VkImageMemoryBarrier* im) {
    (void)cb; (void)s; (void)d; (void)f; (void)nm; (void)m; (void)nb; (void)b; (void)ni; (void)im;
    barrier_calls++;
}
static void test_guest_imp_and_table_sync(void) {
    vkCmdCopyBuffer = cmd_copy_buf;
    vkCmdPipelineBarrier = cmd_barrier;
    vk.table = NULL;
    vk.table_buf = (VkBuffer)&mock_bufs[0];
    vk.table_stage_buf = (VkBuffer)&mock_bufs[1];
    vk.table_stage = mock_stage;
    vk.dummy_dev = 0x100000000ull;
    vk.imp_gen = ~0ull;
    // Seed two existing imports (one normal, one mirrored) already tracked by vk.imp[].
    vk.nimp = 2;
    vk.imp[0] = (struct Import){.va = 0x20000000ull, .len = 0x100000ull, .dev = 0x500000000ull, .buf = (VkBuffer)&mock_bufs[2], .mirror = 0};
    vk.imp[1] = (struct Import){.va = 0x10000000ull, .len = 0x200000ull, .dev = 0x600000000ull, .buf = (VkBuffer)&mock_bufs[3], .mirror = 1};
    mock_nreg = 2;
    mock_regs[0][0] = vk.imp[0].va; mock_regs[0][1] = vk.imp[0].len; mock_regs[0][2] = 0; mock_regs[0][3] = 0;
    mock_regs[1][0] = vk.imp[1].va; mock_regs[1][1] = vk.imp[1].len; mock_regs[1][2] = 0; mock_regs[1][3] = 0;
    mock_gen = 1;
    VkCommandBuffer fake_cb = (VkCommandBuffer)&handles[0];
    copy_calls = barrier_calls = idle_calls = 0;
    d1vk_sync_memory_cb(fake_cb);
    assert(copy_calls == 1 && barrier_calls == 2 && vk.table_stage_in_cb == 1);
    assert(vk.nimp_sorted == 2 && vk.imp_sorted[0].va == 0x10000000ull && vk.imp_sorted[1].va == 0x20000000ull);
    // d1_vk_guest_buffer finds non-mirrored map, rejects mirrored map.
    VkBuffer gb = VK_NULL_HANDLE;
    u64 goff = 0;
    assert(d1_vk_guest_buffer(0x20004000ull, 64, &gb, &goff) == 0 && gb == (VkBuffer)&mock_bufs[2] && goff == 0x4000ull);
    assert(d1_vk_guest_buffer(0x10004000ull, 64, &gb, &goff) == -1);
    // d1_vk_guest_dev resolves both when geo.on == 0, and rejects non-mirrored when geo.on == 1.
    u64 gdev = 0;
    geo.on = 0;
    assert(d1_vk_guest_dev(0x20004000ull, 64, &gdev) == 0 && gdev == 0x500004000ull);
    assert(d1_vk_guest_dev(0x10004000ull, 64, &gdev) == 0 && gdev == 0x600004000ull);
    assert(d1_vk_guest_dev(0x200ffff0ull, 64, &gdev) == -1);  // straddles end
    geo.on = 1;
    assert(d1_vk_guest_dev(0x20004000ull, 64, &gdev) == -1);  // geo cache owns page-table remapping
    assert(d1_vk_guest_dev(0x10004000ull, 64, &gdev) == 0 && gdev == 0x600004000ull);
    geo.on = 0;
    // Subsequent dirty staged upload must wait idle before overwriting vk.table_stage.
    extra.va = 0x40000000ull; extra.len = 0x40000ull; extra.dev = 0x700000000ull; extra.bad = 0;
    mock_gen = 2;
    d1vk_sync_memory_cb(fake_cb);
    assert(idle_calls == 1 && copy_calls == 2 && copy_regions == 1);
    assert(last_copies[0].srcOffset == (0x40000000ull >> D1_GPU_PAGE_SHIFT) * 8);
    assert(last_copies[0].size == (0x40000ull >> D1_GPU_PAGE_SHIFT) * 8);
    assert(vk.table_stage_in_cb == 1);
}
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
static int cmp_u64(const void* a, const void* b) {
    u64 x = *(const u64*)a, y = *(const u64*)b;
    return (x > y) - (x < y);
}
static int bench_imp_lookup(void) {
    // Compare O(N) linear scan of vk.imp[] (old d1_vk_guest_buffer) vs seqlock imp_sorted[] + 4-slot MRU
    // across 64 imported regions (typical Destiny 1 direct-memory map count).
    enum { NMAP = 64, ITERS = 200000, SAMPLES = 7 };
    vk.nimp = NMAP;
    for (int i = 0; i < NMAP; i++) {
        vk.imp[i] = (struct Import){
            .va = 0x10000000ull + (u64)i * 0x1000000ull,
            .len = 0x800000ull,
            .dev = 0x400000000ull + (u64)i * 0x1000000ull,
            .buf = (VkBuffer)(uintptr_t)(i + 1),
            .mirror = 0,
        };
        vk.imp_sorted[i] = (struct ImpSpan){vk.imp[i].va, vk.imp[i].va + vk.imp[i].len, vk.imp[i].dev, vk.imp[i].buf, 0};
    }
    vk.nimp_sorted = NMAP;
    __atomic_store_n(&vk.imp_seq, 2, __ATOMIC_RELEASE);
    geo.on = 0;
    u64 addrs[4] = {vk.imp[10].va + 4096, vk.imp[31].va + 8192, vk.imp[48].va + 12288, vk.imp[62].va + 16384};
    u64 lin_t[SAMPLES], mru_t[SAMPLES], bsearch_t[SAMPLES];
    u64 sink = 0;
    for (int s = 0; s < SAMPLES; s++) {
        u64 t0 = geo_ns();
        for (int k = 0; k < ITERS; k++) {
            u64 a = addrs[k & 3];
            for (int i = 0; i < vk.nimp; i++)
                if (a >= vk.imp[i].va && a + 64 <= vk.imp[i].va + vk.imp[i].len && !vk.imp[i].mirror) {
                    sink += vk.imp[i].dev + (a - vk.imp[i].va);
                    break;
                }
        }
        lin_t[s] = geo_ns() - t0;

        t0 = geo_ns();
        for (int k = 0; k < ITERS; k++) {
            u64 dev = 0;
            assert(d1_vk_guest_dev(addrs[k & 3], 64, &dev) == 0);
            sink += dev;
        }
        mru_t[s] = geo_ns() - t0;

        t0 = geo_ns();
        for (int k = 0; k < ITERS; k++) {
            u64 dev = 0;
            u64 a = vk.imp[(k * 7) & (NMAP - 1)].va + 4096;
            assert(d1_vk_guest_dev(a, 64, &dev) == 0);
            sink += dev;
        }
        bsearch_t[s] = geo_ns() - t0;
    }
    __asm__ volatile("" : : "r"(sink));
    qsort(lin_t, SAMPLES, sizeof *lin_t, cmp_u64);
    qsort(mru_t, SAMPLES, sizeof *mru_t, cmp_u64);
    qsort(bsearch_t, SAMPLES, sizeof *bsearch_t, cmp_u64);
    printf("guest_imp linear scan (64 maps, 4 hot): %.2f ns/op (min %.2f, max %.2f)\n",
           (double)lin_t[SAMPLES / 2] / ITERS, (double)lin_t[0] / ITERS, (double)lin_t[SAMPLES - 1] / ITERS);
    printf("d1_vk_guest_dev seqlock+MRU (64 maps, 4 hot): %.2f ns/op (min %.2f, max %.2f)\n",
           (double)mru_t[SAMPLES / 2] / ITERS, (double)mru_t[0] / ITERS, (double)mru_t[SAMPLES - 1] / ITERS);
    printf("d1_vk_guest_dev seqlock+bsearch (64 maps, uniform): %.2f ns/op (min %.2f, max %.2f)\n",
           (double)bsearch_t[SAMPLES / 2] / ITERS, (double)bsearch_t[0] / ITERS, (double)bsearch_t[SAMPLES - 1] / ITERS);
    return 0;
}
int main(int argc, char** argv) {
    if (argc == 2 && !strcmp(argv[1], "--bench")) return bench_imp_lookup();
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
    test_guest_imp_and_table_sync();
    puts("Swapchain, guest import lookup, and staged page-table sync tests passed");
}
