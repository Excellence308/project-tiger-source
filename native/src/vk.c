// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: Vulkan device, window presentation and guest memory, our own renderer's base.
//
// libvulkan is loaded at run time, and the device is made before the game's first direct-memory
// map. Each direct map is memory the graphics driver allocates (CPU-cached system memory,
// exported as a dma-buf and mapped at the game's address), so the GPU reads the game's memory in
// place, with no copies; D1_DMEM=host (or a driver without dma-buf export) imports the game's
// own memory with VK_EXT_external_memory_host instead, as before. The GPU page table turns each 16 KiB page of guest address space into a device
// address; translated shaders read memory through it.
//
// At each flip the flipped display buffer is copied from guest memory into an image and scaled
// into the window. D1_GPU=null keeps the old info screen and no Vulkan.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <math.h>
#include <sys/mman.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>

#include "gcn_translate.h"

#include "vk_int.h"
#include "d1display.h"
#include "d1pacer.h"
#include "fsr.h"
#include "settings.h"
#include "ui.h"

#define X(n) PFN_##n n;
FUNCS(X)
#undef X
static PFN_vkGetInstanceProcAddr gipa;

#define MAX_IMPORTS 4096

static struct {
    int on, ready, failed, timeline, dmabuf;
    void* window;
    VkInstance inst;
    VkSurfaceKHR surface;
    VkPhysicalDevice pd;
    VkPhysicalDeviceMemoryProperties mp;
    VkDevice dev;
    VkQueue q;
    u32 qfam;
    char name[256];
    // swapchain
    VkSwapchainKHR sc;
    VkFormat sc_format;
    VkExtent2D sc_extent;
    VkImage sc_img[8];
    VkImageView sc_view[8];
    VkSemaphore sc_done[8];
    u32 sc_n;
    int can_sdr10;
    VkPresentModeKHR present_mode;
    u64 next_acquire_rebuild;
    int present_wait_ok;
    u64 present_id;
    u64 slot_present_id[2];
    u64 present_wait_backoff_until;
    int present_wait_warned;
    // per-frame
    VkCommandPool pool;
    VkCommandBuffer cb[2];
    VkFence fence[2];
    VkSemaphore acquired[2];
    unsigned frame;
    VkQueryPool display_queries;
    u32 timestamp_bits, profile_stride;
    float timestamp_period;
    int pending_display[2];  // 0 = no sample, 1 = direct, 2 = gamma, 3 = FSR
    // the display image (guest display buffer copied here, then scaled to the window)
    VkImage disp;
    VkDeviceMemory disp_mem;
    u32 disp_w, disp_h;
    VkImageView disp_view;
    VkPipelineStageFlags2 disp_read_stage;
    // guest memory
    u64 import_align;
    struct Import { u64 va, len, dev; VkBuffer buf; VkDeviceMemory mem; int seen, bk; u64 bk_off; } imp[MAX_IMPORTS];
    int nimp;
    struct ImpSpan { u64 va, end, dev; VkBuffer buf; } imp_sorted[MAX_IMPORTS];
    int nimp_sorted;
    _Atomic u64 imp_seq;  // seqlock over imp_sorted[] (even = stable, odd = updating)
    int shown;            // the first picture is on screen
    u64 imp_gen;
    u64 imported_bytes;
    VkBuffer table_buf;       // DEVICE_LOCAL VRAM: the GPU page table (guest page -> device address offset)
    VkDeviceMemory table_mem;
    u64 table_dev;
    VkBuffer table_stage_buf; // HOST_VISIBLE | HOST_COHERENT | HOST_CACHED staging buffer for dirty uploads
    VkDeviceMemory table_stage_mem;
    u64* table_stage;
    u64* table_cpu;           // CPU mirror of what is currently uploaded to table_buf
    int table_stage_in_cb;
    VkCommandPool xfer_pool;  // one-shot transfer pool/cb/fence for sync_memory() outside an active CB
    VkCommandBuffer xfer_cb;
    VkFence xfer_fence;
    VkBuffer dummy_buf;       // DEVICE_LOCAL VRAM zero page: what unmapped pages read
    VkDeviceMemory dummy_mem;
    u64 dummy_dev;
    pthread_mutex_t lock;
} vk = {.lock = PTHREAD_MUTEX_INITIALIZER};

int d1_vk_enabled(void) {
    const char* g = getenv("D1_GPU");
    return !(g && !strcmp(g, "null"));
}

#define CK(x)                                                                    \
    do {                                                                         \
        VkResult r_ = (x);                                                       \
        if (r_) { d1_log("[vk] %s failed: %d", #x, r_); return -1; }             \
    } while (0)

static u32 find_mem(u32 bits, VkMemoryPropertyFlags want) {
    for (u32 i = 0; i < vk.mp.memoryTypeCount; i++)
        if ((bits & (1u << i)) && (vk.mp.memoryTypes[i].propertyFlags & want) == want) return i;
    return ~0u;
}

static int has_ext(VkExtensionProperties* e, u32 n, const char* name) {
    for (u32 i = 0; i < n; i++)
        if (!strcmp(e[i].extensionName, name)) return 1;
    return 0;
}

// ------------------------------------------------------------------------------------------
// swapchain
// D1_SHOT_EVERY=N: every N seconds the window's picture is saved, to look at a run nobody watched.
static int shot_every(void) {
    static int n = -1;
    if (n < 0) { const char* e = getenv("D1_SHOT_EVERY"); n = e && atoi(e) > 0 ? atoi(e) : 0; }
    return n;
}
static int make_swapchain(void) {
    VkSurfaceCapabilitiesKHR caps;
    CK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vk.pd, vk.surface, &caps));
    VkExtent2D ext = caps.currentExtent;
    if (ext.width == 0xFFFFFFFF) {  // Wayland: the window's size is ours to pick, so follow it
        u32 w = 1280, h = 720;
        d1_input_window_pixels(&w, &h);
        if (w < caps.minImageExtent.width) w = caps.minImageExtent.width;
        if (h < caps.minImageExtent.height) h = caps.minImageExtent.height;
        if (caps.maxImageExtent.width && w > caps.maxImageExtent.width) w = caps.maxImageExtent.width;
        if (caps.maxImageExtent.height && h > caps.maxImageExtent.height) h = caps.maxImageExtent.height;
        ext = (VkExtent2D){w, h};
    }
    if (!ext.width || !ext.height) return 1;  // minimized
    u32 n = d1_swapchain_count(caps.minImageCount, caps.maxImageCount);
    if (caps.minImageCount > 8) return -1;
    if (n > 8) n = 8;
    VkSwapchainKHR old = vk.sc;
    VkSwapchainCreateInfoKHR ci = {
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR, .surface = vk.surface, .minImageCount = n,
        .imageFormat = vk.sc_format, .imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR, .imageExtent = ext,
        .imageArrayLayers = 1, .imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
            (shot_every() ? caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0),
        .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE, .preTransform = caps.currentTransform,
        .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, .presentMode = vk.present_mode, .clipped = 1,
        .oldSwapchain = old};
    if (!(caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR))
        ci.compositeAlpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    // Passing oldSwapchain retires it even when creation fails. Never
    // acquire from the retired handle or publish a partially built chain.
    VkSwapchainKHR next = VK_NULL_HANDLE;
    VkResult created = vkCreateSwapchainKHR(vk.dev, &ci, NULL, &next);
    vk.sc = VK_NULL_HANDLE;
    if (old) {
        vkDeviceWaitIdle(vk.dev);
        for (u32 i = 0; i < 8; i++) {
            if (vk.sc_view[i]) { vkDestroyImageView(vk.dev, vk.sc_view[i], NULL); vk.sc_view[i] = VK_NULL_HANDLE; }
        }
        vkDestroySwapchainKHR(vk.dev, old, NULL);
    }
    if (created != VK_SUCCESS) {
        d1_log("[vk] swapchain creation failed: %d", created);
        return -1;
    }
    vk.sc_extent = ext;
    vk.sc_n = 8;
    if (vkGetSwapchainImagesKHR(vk.dev, next, &vk.sc_n, vk.sc_img) != VK_SUCCESS) goto fail;
    d1_log("[vk] swapchain %ux%u, %u images (requested %u)", ext.width, ext.height, vk.sc_n, n);
    for (u32 i = 0; i < vk.sc_n; i++) {
        if (vk.sc_done[i]) vkDestroySemaphore(vk.dev, vk.sc_done[i], NULL);
        vk.sc_done[i] = VK_NULL_HANDLE;
        VkSemaphoreCreateInfo si = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkSemaphore sem;
        if (vkCreateSemaphore(vk.dev, &si, NULL, &sem) != VK_SUCCESS) goto fail;
        vk.sc_done[i] = sem;
    }
    vk.sc = next;
    vk.present_id = 0;
    vk.slot_present_id[0] = 0;
    vk.slot_present_id[1] = 0;
    vk.present_wait_backoff_until = 0;
    return 0;
fail:
    vkDestroySwapchainKHR(vk.dev, next, NULL);
    d1_log("[vk] swapchain image or semaphore setup failed");
    return -1;
}

static int dev_init(void);
// The Vulkan device, made on first need: before the game's first direct-memory map, so that
// memory can come from the driver (or at the window, whichever is first).
static pthread_mutex_t g_early_m = PTHREAD_MUTEX_INITIALIZER;
static int g_dev_state;  // 0 not tried, 1 ready, -1 failed
int d1_vk_device_early(void) {
    if (!d1_vk_enabled()) return 0;
    pthread_mutex_lock(&g_early_m);
    if (!g_dev_state) g_dev_state = dev_init() == 0 ? 1 : -1;
    int ok = g_dev_state > 0;
    pthread_mutex_unlock(&g_early_m);
    return ok;
}

// ------------------------------------------------------------------------------------------
// Driver-owned guest memory. A direct-memory map imported with VK_EXT_external_memory_host is the
// kernel's "userptr" memory, and the amdgpu kernel driver re-walks every page of every such map
// on each GPU submission (with the 3.4 GB the game maps, ~45% of a core at ~300 submissions a
// second, and 1-2 ms added to each). Instead each direct map is allocated from the driver
// (system memory, CPU-cached), exported as a dma-buf and mapped at the game's address: the
// kernel then checks nothing per page. D1_DMEM=host keeps the old way.
#define MAX_BACKINGS 2048
#define IMPORT_KEEP_NS 2000000000ull  // see reap_imports
static struct { u64 va, len; VkDeviceMemory mem; int id; u64 unused; } g_bk[MAX_BACKINGS];  // unused: since when no map holds it
static int g_nbk, g_bk_next_id;
static u64 g_bk_bytes, g_bk_fails, g_bk_due;  // g_bk_due: when the next unused backing may go (0: none waits)
static pthread_mutex_t g_bk_m = PTHREAD_MUTEX_INITIALIZER;
static u64 vk_now_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (u64)t.tv_sec * 1000000000ull + (u64)t.tv_nsec; }
static int dmem_mode(void) {
    static int m = -1;
    if (m < 0) { const char* e = getenv("D1_DMEM"); m = !(e && !strcmp(e, "host")); }
    return m;
}
static u32 g_bk_type = ~0u;
// Back [va, va+len) (already mapped) with driver memory. Returns the backing id (> 0), or 0 to
// keep the anonymous memory. Called with the game's memory lock held: takes no Vulkan lock.
int d1vk_dmem_back(u64 va, u64 len, int prot) {
    if (g_dev_state <= 0 || !vk.dmabuf || !dmem_mode() || !len) return 0;
    if (g_bk_type == ~0u) {
        // system memory the CPU caches (the game reads and writes it all the time), not VRAM
        for (u32 i = 0; i < vk.mp.memoryTypeCount; i++) {
            VkMemoryPropertyFlags f = vk.mp.memoryTypes[i].propertyFlags;
            if ((f & (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT)) ==
                    (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT) &&
                !(f & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) { g_bk_type = i; break; }
        }
        if (g_bk_type == ~0u) { g_bk_type = ~1u; d1_log("[vk] no CPU-cached system memory type: game memory stays shared the old way"); }
    }
    if (g_bk_type == ~1u) return 0;
    // Query buffer memory requirements so the allocation satisfies alignment/size padding for
    // external dma-buf buffers that import_one() will bind later.
    u64 alloc_len = len;
    {
        VkExternalMemoryBufferCreateInfo ebi = {VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO, NULL,
                                                VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
        VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, &ebi, 0, len,
                                 VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                                     VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                                     VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                                 VK_SHARING_MODE_EXCLUSIVE};
        VkBuffer probe = VK_NULL_HANDLE;
        if (vkCreateBuffer(vk.dev, &bi, NULL, &probe) == VK_SUCCESS) {
            VkMemoryRequirements mr;
            vkGetBufferMemoryRequirements(vk.dev, probe, &mr);
            vkDestroyBuffer(vk.dev, probe, NULL);
            if (!(mr.memoryTypeBits & (1u << g_bk_type))) {
                d1_log("[vk] driver memory type %u cannot back dma-buf buffers: game memory stays shared the old way", g_bk_type);
                g_bk_type = ~1u;
                return 0;
            }
            if (mr.size > alloc_len) alloc_len = mr.size;
        }
    }
    VkExportMemoryAllocateInfo ex = {VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO, NULL, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
    VkMemoryAllocateFlagsInfo af = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, &ex, VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, 0};
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &af, alloc_len, g_bk_type};
    VkDeviceMemory mem;
    VkResult r = vkAllocateMemory(vk.dev, &ai, NULL, &mem);
    if (r) {
        if (g_bk_fails++ < 4) d1_log("[vk] driver memory for a %lu MiB direct map failed (%d): it stays shared the old way", alloc_len >> 20, r);
        return 0;
    }
    int fd = -1;
    VkMemoryGetFdInfoKHR gi = {VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR, NULL, mem, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
    r = vkGetMemoryFdKHR(vk.dev, &gi, &fd);
    void* p = MAP_FAILED;
    int hp = PROT_READ | PROT_WRITE | ((prot & 4) ? PROT_EXEC : 0);
    if (!r && fd >= 0) p = mmap((void*)va, len, hp, MAP_SHARED | MAP_FIXED, fd, 0);
    if (p == MAP_FAILED && fd >= 0 && (hp & PROT_EXEC)) p = mmap((void*)va, len, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, fd, 0);
    int err = errno;
    if (fd >= 0) close(fd);
    if (p == MAP_FAILED) {
        // MAP_FIXED failed: the old anonymous mapping is still in place
        if (g_bk_fails++ < 4) d1_log("[vk] mapping driver memory at 0x%lx failed (%d, errno %d): game memory stays shared the old way", va, r, err);
        vkFreeMemory(vk.dev, mem, NULL);
        if (r != VK_SUCCESS || err == EINVAL || err == ENOSYS || err == ENODEV || err == EPERM || err == EACCES)
            g_bk_type = ~1u;
        return 0;
    }
    // Once: check that our mapping shows the same bytes as the driver's own (vkMapMemory) view,
    // so the CPU and the GPU agree on where each byte is.
    static int verified;
    if (!verified) {
        void* dv = NULL;
        int same = 0;
        if (vkMapMemory(vk.dev, mem, 0, VK_WHOLE_SIZE, 0, &dv) == VK_SUCCESS && dv) {
            u64 offs[3] = {0, len > 8192 ? 4096 : 0, len - 64};
            same = 1;
            for (int i = 0; i < 3; i++) {
                volatile u64* a = (volatile u64*)(va + offs[i]);
                volatile u64* b = (volatile u64*)((u8*)dv + offs[i]);
                *a = 0xD1D1C0DE00000000ull | (u64)i;
                if (*b != *a) same = 0;
                *a = 0;
            }
            vkUnmapMemory(vk.dev, mem);
        }
        if (!same) {
            d1_log("[vk] driver memory mapped into the game didn't match the driver's view: game memory stays shared the old way");
            mmap((void*)va, len, hp, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
            vkFreeMemory(vk.dev, mem, NULL);
            g_bk_type = ~1u;
            return 0;
        }
        verified = 1;
    }
    pthread_mutex_lock(&g_bk_m);
    int id = 0;
    if (g_nbk < MAX_BACKINGS) {
        id = __atomic_add_fetch(&g_bk_next_id, 1, __ATOMIC_RELEASE);
        g_bk[g_nbk++] = (typeof(g_bk[0])){va, alloc_len, mem, id, 0};
        g_bk_bytes += alloc_len;
    }
    pthread_mutex_unlock(&g_bk_m);
    if (!id) {  // no room to track it: back to anonymous memory
        mmap((void*)va, len, hp, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
        vkFreeMemory(vk.dev, mem, NULL);
        return 0;
    }
    static int told;
    if (!told++) d1_log("[vk] the game's GPU memory comes from the graphics driver (D1_DMEM=host for the old way)");
    return id;
}
static VkDeviceMemory backing_mem(int id) {
    VkDeviceMemory m = VK_NULL_HANDLE;
    pthread_mutex_lock(&g_bk_m);
    for (int i = 0; i < g_nbk; i++)
        if (g_bk[i].id == id) { m = g_bk[i].mem; break; }
    pthread_mutex_unlock(&g_bk_m);
    return m;
}
// Backings no direct map uses any more, among those older than the map list `regions` (made
// after max_id was read): kept for IMPORT_KEEP_NS so in-flight frames can finish, then freed once
// the GPU is idle. Returns how many.
static int backings_release(u64 (*regions)[4], int n, int max_id, u64 now) {
    int freed = 0;
    g_bk_due = 0;
    pthread_mutex_lock(&g_bk_m);
    for (int i = 0; i < g_nbk; i++) {
        if (g_bk[i].id > max_id) continue;
        int used = 0;
        for (int r = 0; r < n && !used; r++) used = (int)regions[r][2] == g_bk[i].id;
        if (used) { g_bk[i].unused = 0; continue; }
        if (!g_bk[i].unused) g_bk[i].unused = now;
        if (now - g_bk[i].unused < IMPORT_KEEP_NS) { g_bk_due = now + IMPORT_KEEP_NS; continue; }
        if (!freed) vkDeviceWaitIdle(vk.dev);
        vkFreeMemory(vk.dev, g_bk[i].mem, NULL);
        g_bk_bytes -= g_bk[i].len;
        g_bk[i--] = g_bk[--g_nbk];
        freed++;
    }
    pthread_mutex_unlock(&g_bk_m);
    return freed;
}

// ------------------------------------------------------------------------------------------
// guest memory: import each direct-memory map, keep the GPU page table in step
static int import_one(struct Import* m) {
    if (m->bk) {
        VkDeviceMemory bm = backing_mem(m->bk);
        if (!bm) return -1;
        VkExternalMemoryBufferCreateInfo ebi = {VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO, NULL,
                                                VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
        VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, &ebi, 0, m->len,
                                 VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                                     VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                                     VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                                 VK_SHARING_MODE_EXCLUSIVE};
        CK(vkCreateBuffer(vk.dev, &bi, NULL, &m->buf));
        VkMemoryRequirements mr;
        vkGetBufferMemoryRequirements(vk.dev, m->buf, &mr);
        if (!(mr.memoryTypeBits & (1u << g_bk_type)) || (m->bk_off & (mr.alignment - 1))) {
            d1_log("[vk] a buffer can't use the driver memory of map 0x%lx", m->va);
            vkDestroyBuffer(vk.dev, m->buf, NULL);
            return -1;
        }
        if (vkBindBufferMemory(vk.dev, m->buf, bm, m->bk_off)) { vkDestroyBuffer(vk.dev, m->buf, NULL); return -1; }
        m->mem = VK_NULL_HANDLE;  // the backing owns it
        VkBufferDeviceAddressInfo da = {VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, NULL, m->buf};
        m->dev = vkGetBufferDeviceAddress(vk.dev, &da);
        return 0;
    }
    void* host = (void*)m->va;
    VkMemoryHostPointerPropertiesEXT hp = {VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT};
    CK(vkGetMemoryHostPointerPropertiesEXT(vk.dev, VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, host, &hp));
    VkExternalMemoryBufferCreateInfo ebi = {VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO, NULL,
                                            VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT};
    VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, &ebi, 0, m->len,
                             VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                                 VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                                 VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                             VK_SHARING_MODE_EXCLUSIVE};
    CK(vkCreateBuffer(vk.dev, &bi, NULL, &m->buf));
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(vk.dev, m->buf, &mr);
    u32 type = find_mem(hp.memoryTypeBits & mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);
    if (type == ~0u) { d1_log("[vk] no memory type can import guest memory"); vkDestroyBuffer(vk.dev, m->buf, NULL); return -1; }
    VkImportMemoryHostPointerInfoEXT imp = {VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT, NULL,
                                            VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, host};
    VkMemoryAllocateFlagsInfo af = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, &imp, VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, 0};
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &af, m->len, type};
    VkResult r = vkAllocateMemory(vk.dev, &ai, NULL, &m->mem);
    if (r) {
        d1_log("[vk] importing guest memory 0x%lx (+0x%lx) failed: %d", m->va, m->len, r);
        vkDestroyBuffer(vk.dev, m->buf, NULL);
        return -1;
    }
    vkBindBufferMemory(vk.dev, m->buf, m->mem, 0);
    VkBufferDeviceAddressInfo da = {VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, NULL, m->buf};
    m->dev = vkGetBufferDeviceAddress(vk.dev, &da);
    return 0;
}

static u64 (*g_regions)[4];
// Extra page-table mappings not owned by guest direct memory:
//   [0] shadow copies & flattened loads (SHADOW_VA)
//   [1] DEVICE_LOCAL static VB/IB VRAM cache slab (VRAM_CACHE_VA)
static struct { u64 va, len, dev; _Atomic int bad; } extra[2];

static void upload_table_spans(VkCommandBuffer cb, const VkBufferCopy* reg, u32 nreg) {
    VkMemoryBarrier pre = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, 0, VK_ACCESS_TRANSFER_WRITE_BIT};
    VkPipelineStageFlags sh = VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                              VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    VkMemoryBarrier post = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT};
    if (cb != VK_NULL_HANDLE) {
        vkCmdPipelineBarrier(cb, sh, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &pre, 0, NULL, 0, NULL);
        vkCmdCopyBuffer(cb, vk.table_stage_buf, vk.table_buf, nreg, reg);
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, sh, 0, 1, &post, 0, NULL, 0, NULL);
        vk.table_stage_in_cb = 1;
        return;
    }
    vkResetCommandBuffer(vk.xfer_cb, 0);
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    vkBeginCommandBuffer(vk.xfer_cb, &bi);
    vkCmdPipelineBarrier(vk.xfer_cb, sh, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &pre, 0, NULL, 0, NULL);
    vkCmdCopyBuffer(vk.xfer_cb, vk.table_stage_buf, vk.table_buf, nreg, reg);
    vkCmdPipelineBarrier(vk.xfer_cb, VK_PIPELINE_STAGE_TRANSFER_BIT, sh, 0, 1, &post, 0, NULL, 0, NULL);
    vkEndCommandBuffer(vk.xfer_cb);
    vkResetFences(vk.dev, 1, &vk.xfer_fence);
    VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, NULL, 0, NULL, NULL, 1, &vk.xfer_cb, 0, NULL};
    if (vkQueueSubmit(vk.q, 1, &si, vk.xfer_fence) == VK_SUCCESS)
        vkWaitForFences(vk.dev, 1, &vk.xfer_fence, 1, UINT64_MAX);
}

// Imports whose map is gone. The frame being recorded may still name their buffer (an index buffer,
// a target waiting to be copied back) and waiting for the GPU doesn't cover it, so they are kept
// for two seconds.
static struct { VkBuffer buf; VkDeviceMemory mem; u64 t; } g_dead[MAX_IMPORTS];
static int g_ndead;
static void reap_imports(int all) {
    int n = 0;
    u64 now = all ? 0 : vk_now_ns();
    while (n < g_ndead && (all || now - g_dead[n].t > IMPORT_KEEP_NS)) n++;  // oldest first
    if (!n) return;
    vkDeviceWaitIdle(vk.dev);
    for (int i = 0; i < n; i++) {
        vkDestroyBuffer(vk.dev, g_dead[i].buf, NULL);
        if (g_dead[i].mem) vkFreeMemory(vk.dev, g_dead[i].mem, NULL);
    }
    g_ndead -= n;
    memmove(g_dead, g_dead + n, sizeof *g_dead * g_ndead);
}

static int sync_memory_cb(VkCommandBuffer cb) {
    u64 gen;
    reap_imports(0);
    if (!g_regions) g_regions = malloc(sizeof *g_regions * MAX_IMPORTS);
    int max_id = __atomic_load_n(&g_bk_next_id, __ATOMIC_ACQUIRE);  // backings made later aren't in the list
    int n = d1_gpu_regions(&gen, g_regions, MAX_IMPORTS);
    if (gen == vk.imp_gen && vk.table_cpu && !(g_bk_due && vk_now_ns() > g_bk_due)) return 0;
    vk.imp_gen = gen;
    for (int i = 0; i < vk.nimp; i++) vk.imp[i].seen = 0;
    int added = 0, removed = 0, failed = 0;
    u64 refused = 0;
    for (int r = 0; r < n; r++) {
        int found = 0;
        for (int i = 0; i < vk.nimp; i++)
            if (vk.imp[i].va == g_regions[r][0] && vk.imp[i].len == g_regions[r][1] && vk.imp[i].bk == (int)g_regions[r][2]) {
                vk.imp[i].seen = 1; found = 1; break;
            }
        if (found || vk.nimp >= MAX_IMPORTS) continue;
        struct Import* m = &vk.imp[vk.nimp];
        memset(m, 0, sizeof *m);
        m->va = g_regions[r][0];
        m->len = g_regions[r][1];
        m->bk = (int)g_regions[r][2];
        m->bk_off = g_regions[r][3];
        if (import_one(m) == 0) { m->seen = 1; vk.nimp++; added++; vk.imported_bytes += m->len; }
        else { failed++; refused += m->len; }
    }
    // maps that are gone: their imports are released after IMPORT_KEEP_NS (reap_imports)
    u64 now = vk_now_ns();
    for (int i = 0; i < vk.nimp; i++) {
        if (vk.imp[i].seen) continue;
        if (g_ndead == MAX_IMPORTS) reap_imports(1);
        g_dead[g_ndead].buf = vk.imp[i].buf;
        g_dead[g_ndead].mem = vk.imp[i].mem;
        g_dead[g_ndead++].t = now;
        vk.imported_bytes -= vk.imp[i].len;
        vk.imp[i--] = vk.imp[--vk.nimp];
        removed++;
    }
    if (g_nbk) removed += backings_release(g_regions, n, max_id, now);
    // Keep imp_sorted[] sorted by va ascending and publish under seqlock so d1_vk_guest_buffer()
    // and d1_vk_guest_dev() can do lock-free O(log N) binary search + thread-local MRU lookups.
    if (added || removed) {
        static struct ImpSpan tmp[MAX_IMPORTS];
        int ns = vk.nimp;
        for (int i = 0; i < ns; i++) {
            struct ImpSpan s = {vk.imp[i].va, vk.imp[i].va + vk.imp[i].len, vk.imp[i].dev, vk.imp[i].buf};
            int j = i;
            while (j > 0 && (tmp[j - 1].va > s.va || (tmp[j - 1].va == s.va && tmp[j - 1].end < s.end))) {
                tmp[j] = tmp[j - 1];
                j--;
            }
            tmp[j] = s;
        }
        u64 seq = __atomic_load_n(&vk.imp_seq, __ATOMIC_RELAXED);
        __atomic_store_n(&vk.imp_seq, seq + 1, __ATOMIC_RELEASE);
        __atomic_thread_fence(__ATOMIC_ACQ_REL);
        for (int i = 0; i < ns; i++) {
            __atomic_store_n(&vk.imp_sorted[i].va, tmp[i].va, __ATOMIC_RELAXED);
            __atomic_store_n(&vk.imp_sorted[i].end, tmp[i].end, __ATOMIC_RELAXED);
            __atomic_store_n(&vk.imp_sorted[i].dev, tmp[i].dev, __ATOMIC_RELAXED);
            __atomic_store_n(&vk.imp_sorted[i].buf, tmp[i].buf, __ATOMIC_RELAXED);
        }
        __atomic_store_n(&vk.nimp_sorted, ns, __ATOMIC_RELAXED);
        __atomic_store_n(&vk.imp_seq, seq + 2, __ATOMIC_RELEASE);
    }
    // page table: everything unmapped reads the zero page. Diff against our CPU mirror in cached
    // RAM and upload only dirty spans into DEVICE_LOCAL VRAM.
    static u64* scratch;
    if (!scratch) scratch = malloc((size_t)D1_GPU_PAGES * 8);
    for (u32 p = 0; p < D1_GPU_PAGES; p++) scratch[p] = vk.dummy_dev - ((u64)p << D1_GPU_PAGE_SHIFT);
    for (int i = 0; i < vk.nimp; i++) {
        u64 first = vk.imp[i].va >> D1_GPU_PAGE_SHIFT, last = (vk.imp[i].va + vk.imp[i].len - 1) >> D1_GPU_PAGE_SHIFT;
        for (u64 p = first; p <= last && p < D1_GPU_PAGES; p++) scratch[p] = vk.imp[i].dev - vk.imp[i].va;
    }
    for (int e = 0; e < 2; e++) {
        if (!extra[e].len || extra[e].bad) continue;
        for (int i = 0; i < vk.nimp; i++)
            if (vk.imp[i].va < extra[e].va + extra[e].len && extra[e].va < vk.imp[i].va + vk.imp[i].len) {
                extra[e].bad = 1;
                d1_log("[vk] the game mapped memory at 0x%lx, overlapping renderer %s; disabling it",
                       vk.imp[i].va, e == 0 ? "shadow copies" : "VRAM buffer cache");
                break;
            }
        if (!extra[e].bad)
            for (u64 p = extra[e].va >> D1_GPU_PAGE_SHIFT; p < (extra[e].va + extra[e].len) >> D1_GPU_PAGE_SHIFT && p < D1_GPU_PAGES; p++)
                scratch[p] = extra[e].dev - extra[e].va;
    }
    u32 first_dirty = D1_GPU_PAGES, last_dirty = 0;
    for (u32 p = 0; p < D1_GPU_PAGES; p++) {
        if (vk.table_cpu[p] != scratch[p]) {
            if (first_dirty == D1_GPU_PAGES) first_dirty = p;
            last_dirty = p;
        }
    }
    if (first_dirty < D1_GPU_PAGES) {
        if (vk.table_stage_in_cb) {
            vkDeviceWaitIdle(vk.dev);
            vk.table_stage_in_cb = 0;
        }
        enum { MAX_SPANS = 64, GAP_COALESCE = 512 };
        VkBufferCopy reg[MAX_SPANS];
        u32 nreg = 0;
        int collapsed = 0;
        u32 span_start = 0, span_end = 0;
        int in_span = 0;
        for (u32 p = first_dirty; p <= last_dirty; p++) {
            if (vk.table_cpu[p] == scratch[p]) continue;
            vk.table_cpu[p] = scratch[p];
            vk.table_stage[p] = scratch[p];
            if (!in_span) {
                span_start = span_end = p;
                in_span = 1;
            } else if (p <= span_end + GAP_COALESCE) {
                span_end = p;
            } else {
                if (nreg < MAX_SPANS) {
                    u64 off = (u64)span_start * 8;
                    reg[nreg++] = (VkBufferCopy){off, off, (u64)(span_end - span_start + 1) * 8};
                } else {
                    collapsed = 1;
                }
                span_start = span_end = p;
            }
        }
        if (in_span) {
            if (nreg < MAX_SPANS) {
                u64 off = (u64)span_start * 8;
                reg[nreg++] = (VkBufferCopy){off, off, (u64)(span_end - span_start + 1) * 8};
            } else {
                collapsed = 1;
            }
        }
        if (collapsed) {
            u64 off = (u64)first_dirty * 8;
            reg[0] = (VkBufferCopy){off, off, (u64)(last_dirty - first_dirty + 1) * 8};
            nreg = 1;
        }
        upload_table_spans(cb, reg, nreg);
    }
    if (added || removed || failed)
        d1_log("[vk] guest GPU memory: %d maps (%lu MiB, %lu MiB of it driver memory)%s%s", vk.nimp, vk.imported_bytes >> 20, g_bk_bytes >> 20,
               removed ? ", some released" : "", failed ? ", some FAILED (see above)" : "");
#ifdef _WIN32
    if (refused >> 24 && !vk.shown) {  // before the first picture: without it AMD's driver crashes on the first draws
        d1_log("[vk] %llu MB of the game's memory could not be shared with the GPU: stopping", (unsigned long long)(refused >> 20));
        d1w_error_box("This PC can't share enough memory with the graphics card for the version without the emulator.\n\n"
                      "Close other programs and try again, or play with the emulator: in the launcher's Settings, switch off "
                      "\"Run without the emulator\".");
        _exit(1);
    }
#else
    (void)refused;
#endif
    return 0;
}
static int sync_memory(void) { return sync_memory_cb(VK_NULL_HANDLE); }

// Extra mappings in the GPU page table that are not guest memory (shadow copies and VRAM
// buffer cache). Dropped, with a note, if the game ever maps memory over them.
static void set_extra_slot(int idx, u64 va, u64 len, u64 dev) {
    pthread_mutex_lock(&vk.lock);
    extra[idx].va = va; extra[idx].len = len; extra[idx].dev = dev; extra[idx].bad = 0;
    vk.imp_gen = ~0ull;
    sync_memory();
    pthread_mutex_unlock(&vk.lock);
}
void d1vk_set_extra_map(u64 va, u64 len, u64 dev) { set_extra_slot(0, va, len, dev); }
void d1vk_set_extra_map2(u64 va, u64 len, u64 dev) { set_extra_slot(1, va, len, dev); }
static int g_bias_clamp, g_depth_clamp, g_cache_control, g_depth_bounds, g_sep_ds_layout;
static int g_direct_ds_copy, g_feedback_loop, g_dual_src_blend, g_present_wait;
static int g_pipe_exec_props;
static PFN_vkGetPipelineExecutablePropertiesKHR g_get_pipe_exec_props;
static PFN_vkGetPipelineExecutableStatisticsKHR g_get_pipe_exec_stats;
#ifdef VK_KHR_present_wait
static PFN_vkWaitForPresentKHR g_wait_for_present;
#endif
int d1vk_depth_bounds(void) { return g_depth_bounds; }
int d1vk_cache_control(void) { return g_cache_control; }
int d1vk_bias_clamp(void) { return g_bias_clamp; }
int d1vk_depth_clamp(void) { return g_depth_clamp; }
int d1vk_sep_ds_layout(void) { return g_sep_ds_layout; }
int d1vk_direct_ds_copy(void) { return g_direct_ds_copy; }
int d1vk_feedback_loop(void) { return g_feedback_loop; }
int d1vk_dual_src_blend(void) { return g_dual_src_blend; }
int d1vk_present_wait(void) { return g_present_wait; }
int d1vk_pipe_exec_props(void) { return g_pipe_exec_props; }
int d1vk_extra_ok(void) { return extra[0].len && !extra[0].bad; }
int d1vk_extra2_ok(void) { return extra[1].len && !extra[1].bad; }

// Opt-in D1_GPU_PROF=1 helper: extract fragment-shader register count, binary/SASS size, stack
// bytes, and local-memory/spill bytes from a pipeline built with CAPTURE_STATISTICS_BIT_KHR.
int d1vk_pipe_fs_stats(VkPipeline pipe, u32* regs, u32* bin_bytes, u32* stack_bytes, u32* lmem_bytes) {
    if (!g_pipe_exec_props || !pipe || !g_get_pipe_exec_props || !g_get_pipe_exec_stats) return 0;
    VkPipelineInfoKHR pi = {VK_STRUCTURE_TYPE_PIPELINE_INFO_KHR, NULL, pipe};
    u32 ne = 0;
    if (g_get_pipe_exec_props(vk.dev, &pi, &ne, NULL) != VK_SUCCESS || !ne) return 0;
    if (ne > 16) ne = 16;
    VkPipelineExecutablePropertiesKHR props[16];
    for (u32 i = 0; i < ne; i++)
        props[i] = (VkPipelineExecutablePropertiesKHR){.sType = VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_PROPERTIES_KHR};
    if (g_get_pipe_exec_props(vk.dev, &pi, &ne, props) != VK_SUCCESS || !ne) return 0;
    u32 target = ~0u;
    for (u32 i = 0; i < ne; i++) {
        if (props[i].stages & VK_SHADER_STAGE_FRAGMENT_BIT) { target = i; break; }
    }
    if (target == ~0u) target = 0;
    VkPipelineExecutableInfoKHR ei = {VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_INFO_KHR, NULL, pipe, target};
    u32 ns = 0;
    if (g_get_pipe_exec_stats(vk.dev, &ei, &ns, NULL) != VK_SUCCESS || !ns) return 0;
    if (ns > 32) ns = 32;
    VkPipelineExecutableStatisticKHR stats[32];
    for (u32 j = 0; j < ns; j++)
        stats[j] = (VkPipelineExecutableStatisticKHR){.sType = VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_STATISTIC_KHR};
    if (g_get_pipe_exec_stats(vk.dev, &ei, &ns, stats) != VK_SUCCESS || !ns) return 0;
    u32 r_val = 0, b_val = 0, st_val = 0, lm_val = 0;
    int got = 0;
    for (u32 j = 0; j < ns; j++) {
        u64 v = 0;
        if (stats[j].format == VK_PIPELINE_EXECUTABLE_STATISTIC_FORMAT_UINT64_KHR) v = stats[j].value.u64;
        else if (stats[j].format == VK_PIPELINE_EXECUTABLE_STATISTIC_FORMAT_INT64_KHR && stats[j].value.i64 >= 0) v = (u64)stats[j].value.i64;
        else continue;
        const char* nm = stats[j].name;
        if (!strcmp(nm, "Register Count") || !strcmp(nm, "VGPRs") || !strcmp(nm, "GRF registers")) {
            r_val = (u32)v;
            got = 1;
        } else if (!strcmp(nm, "Binary Size") || !strcmp(nm, "Code Size") || !strcmp(nm, "Instruction Count")) {
            b_val = (u32)v;
            got = 1;
        } else if (!strcmp(nm, "Stack Size")) {
            st_val = (u32)v;
            got = 1;
        } else if (!strcmp(nm, "Local Memory Size") || !strcmp(nm, "Scratch Size") || strstr(nm, "Spill")) {
            // NVIDIA driver 620.x packs alignment in upper 32 bits of Local Memory Size; low 32 bits hold bytes.
            lm_val = (u32)v;
            got = 1;
        }
    }
    if (!got) return 0;
    if (regs) *regs = r_val;
    if (bin_bytes) *bin_bytes = b_val;
    if (stack_bytes) *stack_bytes = st_val;
    if (lmem_bytes) *lmem_bytes = lm_val;
    return 1;
}

// Guest address range -> imported map span, if it lies completely inside one imported map.
// Lock-free 4-slot thread-local MRU + O(log N) binary search over imp_sorted[], synchronized
// against sync_memory_cb() via the imp_seq seqlock.
static __thread struct {
    u64 seq;
    u32 next;
    struct ImpSpan slot[4];
} t_imp_mru;

static int guest_imp_lookup(u64 addr, u64 len, struct ImpSpan* out) {
    u64 end = addr + len;
    if (__builtin_expect(end < addr, 0)) return -1;
    u64 seq = __atomic_load_n(&vk.imp_seq, __ATOMIC_ACQUIRE);
    if (__builtin_expect((seq & 1) == 0 && seq != 0 && t_imp_mru.seq == seq, 1)) {
        for (int i = 0; i < 4; i++) {
            if (t_imp_mru.slot[i].buf != VK_NULL_HANDLE &&
                addr >= t_imp_mru.slot[i].va && end <= t_imp_mru.slot[i].end) {
                *out = t_imp_mru.slot[i];
                return 0;
            }
        }
    }
    for (;;) {
        seq = __atomic_load_n(&vk.imp_seq, __ATOMIC_ACQUIRE);
        if (__builtin_expect(seq & 1, 0)) {
            __builtin_ia32_pause();
            continue;
        }
        int n = __atomic_load_n(&vk.nimp_sorted, __ATOMIC_RELAXED);
        int lo = 0, hi = n;
        while (lo < hi) {
            int mid = lo + ((hi - lo) >> 1);
            u64 mva = __atomic_load_n(&vk.imp_sorted[mid].va, __ATOMIC_RELAXED);
            if (mva <= addr) lo = mid + 1;
            else hi = mid;
        }
        int found = 0;
        struct ImpSpan hit = {0};
        if (lo > 0) {
            int idx = lo - 1;
            hit.va = __atomic_load_n(&vk.imp_sorted[idx].va, __ATOMIC_RELAXED);
            hit.end = __atomic_load_n(&vk.imp_sorted[idx].end, __ATOMIC_RELAXED);
            hit.dev = __atomic_load_n(&vk.imp_sorted[idx].dev, __ATOMIC_RELAXED);
            hit.buf = __atomic_load_n(&vk.imp_sorted[idx].buf, __ATOMIC_RELAXED);
            if (addr >= hit.va && end <= hit.end) found = 1;
        }
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (__builtin_expect(__atomic_load_n(&vk.imp_seq, __ATOMIC_RELAXED) != seq, 0))
            continue;
        if (found) {
            if (t_imp_mru.seq != seq) {
                memset(t_imp_mru.slot, 0, sizeof t_imp_mru.slot);
                t_imp_mru.seq = seq;
                t_imp_mru.next = 0;
            }
            t_imp_mru.slot[t_imp_mru.next++ & 3] = hit;
            *out = hit;
            return 0;
        }
        return -1;
    }
}

int d1_vk_guest_buffer(u64 addr, u64 len, VkBuffer* buf, u64* off) {
    struct ImpSpan hit;
    if (guest_imp_lookup(addr, len, &hit) != 0) return -1;
    *buf = hit.buf;
    *off = addr - hit.va;
    return 0;
}

int d1_vk_guest_dev(u64 addr, u64 len, u64* out_dev) {
    struct ImpSpan hit;
    if (guest_imp_lookup(addr, len, &hit) != 0 || !hit.dev) return -1;
    *out_dev = hit.dev + (addr - hit.va);
    return 0;
}
u64 d1_vk_mem_table(void) { return vk.table_dev; }
VkDevice d1vk_device(void) { return vk.dev; }
int d1vk_has_timeline(void) { return vk.timeline; }
VkPhysicalDevice d1vk_physical(void) { return vk.pd; }
VkQueue d1vk_queue(void) { return vk.q; }
u32 d1vk_queue_family(void) { return vk.qfam; }
pthread_mutex_t* d1vk_lock(void) { return &vk.lock; }
u32 d1vk_find_mem(u32 bits, VkMemoryPropertyFlags want) { return find_mem(bits, want); }
u64 d1vk_mem_table(void) { return vk.table_dev; }
void d1vk_sync_memory(void) { sync_memory_cb(VK_NULL_HANDLE); }
void d1vk_sync_memory_cb(VkCommandBuffer cb) { sync_memory_cb(cb); }

// ------------------------------------------------------------------------------------------
// Is this one of FUNCS that takes a device, queue or command buffer? Only those may come from
// vkGetDeviceProcAddr: the driver answers NULL for the others, but a layer (frame generation, an
// overlay) can hand out its own hook, which then gets the loader's handle instead of the one it knows
// and says, for one, that the GPU can't present to the window.
static int device_level(const char* name) {
    static const char* const inst[] = {"vkGetPhysicalDevice", "vkEnumerate", "vkCreateInstance", "vkCreateDevice"};
    for (unsigned i = 0; i < sizeof inst / sizeof *inst; i++)
        if (!strncmp(name, inst[i], strlen(inst[i]))) return 0;
    return 1;
}

static int dev_init(void) {
    void* lib = dlopen("libvulkan.so.1", RTLD_NOW);
    if (!lib) lib = dlopen("libvulkan.so", RTLD_NOW);
    if (!lib) { d1_log("[vk] libvulkan not found (sudo dnf install vulkan-loader)"); return -1; }
    gipa = (PFN_vkGetInstanceProcAddr)dlsym(lib, "vkGetInstanceProcAddr");
    vkCreateInstance = (PFN_vkCreateInstance)gipa(NULL, "vkCreateInstance");

    // The device is made before the window exists (the game's GPU memory comes from it), so the
    // instance takes every window-system surface extension there is; SDL makes the surface later.
    PFN_vkEnumerateInstanceExtensionProperties enum_iext =
        (PFN_vkEnumerateInstanceExtensionProperties)gipa(NULL, "vkEnumerateInstanceExtensionProperties");
    static VkExtensionProperties iext[256];
    u32 niext = 256;
    if (!enum_iext || enum_iext(NULL, &niext, iext) < 0) niext = 0;
    static const char* want_ext[] = {"VK_KHR_surface", "VK_KHR_wayland_surface", "VK_KHR_xlib_surface", "VK_KHR_xcb_surface", "VK_KHR_win32_surface",
                                     "VK_KHR_get_surface_capabilities2", "VK_EXT_swapchain_colorspace"};
    const char* wext[8];
    u32 nwext = 0;
    for (unsigned i = 0; i < sizeof want_ext / sizeof *want_ext; i++)
        if (has_ext(iext, niext, want_ext[i])) wext[nwext++] = want_ext[i];
    if (!nwext || strcmp(wext[0], "VK_KHR_surface")) { d1_log("[vk] this Vulkan has no window surfaces"); return -1; }
    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, NULL, "Destiny (d1native)", 1, "d1native", 1, VK_API_VERSION_1_3};
    VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, NULL, 0, &app, 0, NULL, nwext, wext};
    CK(vkCreateInstance(&ici, NULL, &vk.inst));
#define X(n) n = (PFN_##n)gipa(vk.inst, #n);
    FUNCS(X)
#undef X

    // pick a device: prefer discrete, need graphics+present, host import and device addresses
    VkPhysicalDevice pds[8];
    u32 npd = 8;
    VkResult er = vkEnumeratePhysicalDevices(vk.inst, &npd, pds);
    if (er < 0) { d1_log("[vk] vkEnumeratePhysicalDevices failed: %d", er); return -1; }
    int best = -1, best_score = -1;
    for (u32 i = 0; i < npd; i++) {
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(pds[i], &p);
        VkExtensionProperties ext[512];
        u32 ne = 512;
        vkEnumerateDeviceExtensionProperties(pds[i], NULL, &ne, ext);
        if (!has_ext(ext, ne, VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME) || !has_ext(ext, ne, VK_KHR_SWAPCHAIN_EXTENSION_NAME) ||
            p.apiVersion < VK_API_VERSION_1_3) {
            d1_log("[vk] skipping %s (needs Vulkan 1.3, swapchain and external host memory)", p.deviceName);
            continue;
        }
        int score = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 : 1;
        if (getenv("D1_VK_DEVICE") && strstr(p.deviceName, getenv("D1_VK_DEVICE"))) score = 100;
        if (score > best_score) { best_score = score; best = (int)i; }
    }
    if (best < 0) { d1_log("[vk] no usable Vulkan device"); return -1; }
    vk.pd = pds[best];
    VkPhysicalDeviceSubgroupProperties sgp = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES};
    VkPhysicalDeviceExternalMemoryHostPropertiesEXT hostp = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_MEMORY_HOST_PROPERTIES_EXT, &sgp};
    VkPhysicalDeviceProperties2 p2 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &hostp};
    vkGetPhysicalDeviceProperties2(vk.pd, &p2);
    // pixel shaders that read their 2x2 neighbours (ds_swizzle) become quad broadcasts
    if (!(sgp.supportedOperations & VK_SUBGROUP_FEATURE_QUAD_BIT) || !(sgp.supportedStages & VK_SHADER_STAGE_FRAGMENT_BIT))
        d1_log("[vk] this GPU has no quad operations in pixel shaders: some materials (foliage, metals) will look wrong");
    snprintf(vk.name, sizeof vk.name, "%s", p2.properties.deviceName);
    vk.import_align = hostp.minImportedHostPointerAlignment;
    vkGetPhysicalDeviceMemoryProperties(vk.pd, &vk.mp);

    VkQueueFamilyProperties qf[16];
    u32 nqf = 16;
    vkGetPhysicalDeviceQueueFamilyProperties(vk.pd, &nqf, qf);
    vk.qfam = ~0u;
    for (u32 i = 0; i < nqf; i++)
        if (qf[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) { vk.qfam = i; break; }  // presenting is checked once the window exists
    if (vk.qfam == ~0u) { d1_log("[vk] %s has no queue that can draw", vk.name); return -1; }

    int mode = d1vk_profile_mode();
    int want_pipe_exec = mode == GPU_PROF_ALL;
    if (mode == GPU_PROF_SAMPLE || mode == GPU_PROF_TIMING || want_pipe_exec) {
        vk.timestamp_bits = qf[vk.qfam].timestampValidBits;
        vk.timestamp_period = p2.properties.limits.timestampPeriod;
        vk.profile_stride = mode == GPU_PROF_SAMPLE ? 16 : 1;
    }
    VkPhysicalDevicePipelineExecutablePropertiesFeaturesKHR fpep = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_EXECUTABLE_PROPERTIES_FEATURES_KHR,
    };
    VkPhysicalDeviceVulkan13Features f13 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
                                            .pNext = want_pipe_exec ? &fpep : NULL};
#ifdef VK_KHR_maintenance8
    VkPhysicalDeviceMaintenance8FeaturesKHR m8 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_8_FEATURES_KHR, f13.pNext};
    f13.pNext = &m8;
#endif
#ifdef VK_EXT_attachment_feedback_loop_layout
    VkPhysicalDeviceAttachmentFeedbackLoopLayoutFeaturesEXT afl = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ATTACHMENT_FEEDBACK_LOOP_LAYOUT_FEATURES_EXT,
        .pNext = f13.pNext,
    };
    f13.pNext = &afl;
#endif
#if defined(VK_KHR_present_wait) && defined(VK_KHR_present_id)
    VkPhysicalDevicePresentIdFeaturesKHR fpid = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR,
        .pNext = f13.pNext,
    };
    VkPhysicalDevicePresentWaitFeaturesKHR fpw = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR,
        .pNext = &fpid,
    };
    f13.pNext = &fpw;
#endif
    VkPhysicalDeviceVulkan12Features f12 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, .pNext = &f13};
    VkPhysicalDeviceFeatures2 have = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &f12};
    vkGetPhysicalDeviceFeatures2(vk.pd, &have);
    if (!f12.bufferDeviceAddress || !have.features.shaderInt64) {
        d1_log("[vk] %s lacks buffer device addresses or 64-bit shader integers", vk.name);
        return -1;
    }
    const char* dext[12] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME, VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME};
    u32 ndext = 2;
    int en_pipe_exec = 0;
    g_direct_ds_copy = 0;
    g_feedback_loop = 0;
    g_present_wait = 0;
    {   // GPU memory the driver owns, mapped into the game's address space (see d1vk_dmem_back)
        static VkExtensionProperties dx[512];
        u32 ndx = 512;
        vkEnumerateDeviceExtensionProperties(vk.pd, NULL, &ndx, dx);
        if (has_ext(dx, ndx, "VK_KHR_external_memory_fd") && has_ext(dx, ndx, "VK_EXT_external_memory_dma_buf")) {
            dext[ndext++] = "VK_KHR_external_memory_fd";
            dext[ndext++] = "VK_EXT_external_memory_dma_buf";
            vk.dmabuf = 1;
        }
        if (want_pipe_exec && fpep.pipelineExecutableInfo &&
            has_ext(dx, ndx, VK_KHR_PIPELINE_EXECUTABLE_PROPERTIES_EXTENSION_NAME)) {
            dext[ndext++] = VK_KHR_PIPELINE_EXECUTABLE_PROPERTIES_EXTENSION_NAME;
            en_pipe_exec = 1;
        }
#ifdef VK_KHR_maintenance8
        if (m8.maintenance8 && has_ext(dx, ndx, VK_KHR_MAINTENANCE_8_EXTENSION_NAME) && !getenv("D1_NO_DIRECT_DS_COPY")) {
            dext[ndext++] = VK_KHR_MAINTENANCE_8_EXTENSION_NAME;
            g_direct_ds_copy = 1;
        }
#endif
#ifdef VK_EXT_attachment_feedback_loop_layout
        if (afl.attachmentFeedbackLoopLayout &&
            has_ext(dx, ndx, VK_EXT_ATTACHMENT_FEEDBACK_LOOP_LAYOUT_EXTENSION_NAME) &&
            !getenv("D1_NO_FEEDBACK_LOOP_EXT")) {
            dext[ndext++] = VK_EXT_ATTACHMENT_FEEDBACK_LOOP_LAYOUT_EXTENSION_NAME;
            g_feedback_loop = 1;
        }
#endif
#if defined(VK_KHR_present_wait) && defined(VK_KHR_present_id)
        if (fpid.presentId && fpw.presentWait &&
            has_ext(dx, ndx, VK_KHR_PRESENT_ID_EXTENSION_NAME) &&
            has_ext(dx, ndx, VK_KHR_PRESENT_WAIT_EXTENSION_NAME) &&
            !getenv("D1_NO_PRESENT_WAIT")) {
            dext[ndext++] = VK_KHR_PRESENT_ID_EXTENSION_NAME;
            dext[ndext++] = VK_KHR_PRESENT_WAIT_EXTENSION_NAME;
            g_present_wait = 1;
        }
#endif
    }
    VkPhysicalDevicePipelineExecutablePropertiesFeaturesKHR epep = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_EXECUTABLE_PROPERTIES_FEATURES_KHR,
        .pipelineExecutableInfo = VK_TRUE,
    };
    VkPhysicalDeviceVulkan13Features e13 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
                                            .pNext = en_pipe_exec ? &epep : NULL,
                                            .dynamicRendering = 1,
                                            .synchronization2 = 1,
                                            .pipelineCreationCacheControl = f13.pipelineCreationCacheControl};
#ifdef VK_KHR_maintenance8
    if (g_direct_ds_copy) {
        m8.pNext = e13.pNext;
        e13.pNext = &m8;
    }
#endif
#ifdef VK_EXT_attachment_feedback_loop_layout
    VkPhysicalDeviceAttachmentFeedbackLoopLayoutFeaturesEXT eafl = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ATTACHMENT_FEEDBACK_LOOP_LAYOUT_FEATURES_EXT,
        .pNext = e13.pNext,
        .attachmentFeedbackLoopLayout = VK_TRUE,
    };
    if (g_feedback_loop) e13.pNext = &eafl;
#endif
#if defined(VK_KHR_present_wait) && defined(VK_KHR_present_id)
    VkPhysicalDevicePresentIdFeaturesKHR epid = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR,
        .pNext = e13.pNext,
        .presentId = VK_TRUE,
    };
    VkPhysicalDevicePresentWaitFeaturesKHR epw = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR,
        .pNext = &epid,
        .presentWait = VK_TRUE,
    };
    if (g_present_wait) e13.pNext = &epw;
#endif
    g_cache_control = f13.pipelineCreationCacheControl;
    VkPhysicalDeviceVulkan12Features e12 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
                                            .pNext = &e13,
                                            .bufferDeviceAddress = 1,
                                            .timelineSemaphore = f12.timelineSemaphore,
                                            .separateDepthStencilLayouts = f12.separateDepthStencilLayouts};
    g_sep_ds_layout = f12.separateDepthStencilLayouts;
    VkPhysicalDeviceFeatures2 en = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &e12};
    en.features.shaderInt64 = 1;
    // A Wayland surface can advertise 10-bit formats even on an 8-bit desktop.
    // Only request the extended storage format for an explicit 10-bit profile.
    const char* bits = getenv("D1_SDR_BITS");
    if (bits && !strcmp(bits, "10") && have.features.shaderStorageImageExtendedFormats) {
        VkFormatProperties props;
        vkGetPhysicalDeviceFormatProperties(vk.pd, VK_FORMAT_A2B10G10R10_UNORM_PACK32, &props);
        VkFormatFeatureFlags need = VK_FORMAT_FEATURE_BLIT_DST_BIT | VK_FORMAT_FEATURE_BLIT_SRC_BIT |
                                    VK_FORMAT_FEATURE_TRANSFER_SRC_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT |
                                    VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT |
                                    VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
        vk.can_sdr10 = (props.optimalTilingFeatures & need) == need;
        en.features.shaderStorageImageExtendedFormats = vk.can_sdr10;
    }
    en.features.shaderImageGatherExtended = have.features.shaderImageGatherExtended;
    en.features.samplerAnisotropy = have.features.samplerAnisotropy;
    en.features.independentBlend = have.features.independentBlend;
    en.features.geometryShader = have.features.geometryShader;
    en.features.fragmentStoresAndAtomics = have.features.fragmentStoresAndAtomics;
    en.features.textureCompressionBC = have.features.textureCompressionBC;
    en.features.depthClamp = have.features.depthClamp;
    en.features.depthBiasClamp = have.features.depthBiasClamp;
    en.features.depthBounds = have.features.depthBounds;
    g_depth_bounds = have.features.depthBounds && !getenv("D1_NO_DEPTH_BOUNDS");
    g_bias_clamp = have.features.depthBiasClamp;
    g_depth_clamp = have.features.depthClamp;
    en.features.dualSrcBlend = have.features.dualSrcBlend;
    g_dual_src_blend = have.features.dualSrcBlend != 0;
    float prio = 1;
    VkDeviceQueueCreateInfo qci = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, NULL, 0, vk.qfam, 1, &prio};
    VkDeviceCreateInfo dci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &en, 0, 1, &qci, 0, NULL, ndext, dext, NULL};
    CK(vkCreateDevice(vk.pd, &dci, NULL, &vk.dev));
    // Drivers can key compiled pipelines on enabled features even with the same cache UUID.
    char cache_uuid[2 * VK_UUID_SIZE + 1];
    for (unsigned i = 0; i < VK_UUID_SIZE; i++)
        snprintf(cache_uuid + 2 * i, 3, "%02x", (unsigned)p2.properties.pipelineCacheUUID[i]);
    PFN_vkGetDeviceProcAddr gdpa = (PFN_vkGetDeviceProcAddr)gipa(vk.inst, "vkGetDeviceProcAddr");
#define X(n) { PFN_vkVoidFunction f = gdpa && device_level(#n) ? gdpa(vk.dev, #n) : NULL; if (f) n = (PFN_##n)f; }
    FUNCS(X)
#undef X
#ifdef VK_KHR_present_wait
    if (g_present_wait && gdpa) {
        g_wait_for_present = (PFN_vkWaitForPresentKHR)gdpa(vk.dev, "vkWaitForPresentKHR");
        if (g_wait_for_present) vk.present_wait_ok = 1;
        else g_present_wait = 0;
    } else {
        g_present_wait = 0;
    }
#endif
    d1_log("[vk] pipeline cache device=%04x:%04x driver=0x%08x uuid=%s maintenance8=%d feedbackLoop=%d dualSrcBlend=%d presentWait=%d cacheControl=%d pipelineExecutableInfo=%d",
           p2.properties.vendorID, p2.properties.deviceID, p2.properties.driverVersion, cache_uuid,
           g_direct_ds_copy, g_feedback_loop, g_dual_src_blend, g_present_wait, g_cache_control, en_pipe_exec);
    if (en_pipe_exec && gdpa) {
        g_get_pipe_exec_props = (PFN_vkGetPipelineExecutablePropertiesKHR)gdpa(vk.dev, "vkGetPipelineExecutablePropertiesKHR");
        g_get_pipe_exec_stats = (PFN_vkGetPipelineExecutableStatisticsKHR)gdpa(vk.dev, "vkGetPipelineExecutableStatisticsKHR");
        if (g_get_pipe_exec_props && g_get_pipe_exec_stats) {
            g_pipe_exec_props = 1;
            d1_log("[vk] D1_GPU_PROF=1: VK_KHR_pipeline_executable_properties enabled");
        }
    }
    vk.timeline = f12.timelineSemaphore;
    vkGetDeviceQueue(vk.dev, vk.qfam, 0, &vk.q);

    // dedicated one-shot transfer command buffer for sync_memory() outside an active CB
    {
        VkCommandPoolCreateInfo xpi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, vk.qfam};
        CK(vkCreateCommandPool(vk.dev, &xpi, NULL, &vk.xfer_pool));
        VkCommandBufferAllocateInfo xai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, vk.xfer_pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
        CK(vkAllocateCommandBuffers(vk.dev, &xai, &vk.xfer_cb));
        VkFenceCreateInfo xfi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, NULL, 0};
        CK(vkCreateFence(vk.dev, &xfi, NULL, &vk.xfer_fence));
    }

    // the GPU page table and zero page in DEVICE_LOCAL VRAM (device addressable)
    u64 tsize = (u64)GCN_MEM_PAGES * 8;
    VkMemoryAllocateFlagsInfo af = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, NULL, VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, 0};
    VkBuffer* bufs[2] = {&vk.table_buf, &vk.dummy_buf};
    VkDeviceMemory* mems[2] = {&vk.table_mem, &vk.dummy_mem};
    u64 sizes[2] = {tsize, D1_GPU_PAGE};
    u64* devs[2] = {&vk.table_dev, &vk.dummy_dev};
    for (int i = 0; i < 2; i++) {
        VkBufferCreateInfo tbi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, sizes[i],
                                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                      VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                  VK_SHARING_MODE_EXCLUSIVE};
        CK(vkCreateBuffer(vk.dev, &tbi, NULL, bufs[i]));
        VkMemoryRequirements mr;
        vkGetBufferMemoryRequirements(vk.dev, *bufs[i], &mr);
        u32 mt = find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (mt == ~0u) mt = find_mem(mr.memoryTypeBits, 0);
        VkMemoryAllocateInfo tai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &af, mr.size, mt};
        CK(vkAllocateMemory(vk.dev, &tai, NULL, mems[i]));
        CK(vkBindBufferMemory(vk.dev, *bufs[i], *mems[i], 0));
        VkBufferDeviceAddressInfo da = {VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, NULL, *bufs[i]};
        *devs[i] = vkGetBufferDeviceAddress(vk.dev, &da);
    }
    // host-cached staging buffer for dirty page-table uploads + CPU mirror for diffing
    {
        VkBufferCreateInfo sbi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, tsize,
                                  VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_SHARING_MODE_EXCLUSIVE};
        CK(vkCreateBuffer(vk.dev, &sbi, NULL, &vk.table_stage_buf));
        VkMemoryRequirements mr;
        vkGetBufferMemoryRequirements(vk.dev, vk.table_stage_buf, &mr);
        u32 mt = find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                                                 VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        if (mt == ~0u) mt = find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        VkMemoryAllocateInfo sai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, mt};
        CK(vkAllocateMemory(vk.dev, &sai, NULL, &vk.table_stage_mem));
        CK(vkBindBufferMemory(vk.dev, vk.table_stage_buf, vk.table_stage_mem, 0));
        void* smap = NULL;
        CK(vkMapMemory(vk.dev, vk.table_stage_mem, 0, tsize, 0, &smap));
        memset(smap, 0, tsize);
        vk.table_stage = smap;
        vk.table_cpu = calloc(GCN_MEM_PAGES, 8);
        if (!vk.table_cpu) return -1;
    }
    // zero-fill dummy_buf in VRAM once
    {
        VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
        vkBeginCommandBuffer(vk.xfer_cb, &bi);
        vkCmdFillBuffer(vk.xfer_cb, vk.dummy_buf, 0, D1_GPU_PAGE, 0);
        VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT};
        vkCmdPipelineBarrier(vk.xfer_cb, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 1, &mb, 0, NULL, 0, NULL);
        vkEndCommandBuffer(vk.xfer_cb);
        VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, NULL, 0, NULL, NULL, 1, &vk.xfer_cb, 0, NULL};
        CK(vkQueueSubmit(vk.q, 1, &si, vk.xfer_fence));
        CK(vkWaitForFences(vk.dev, 1, &vk.xfer_fence, 1, UINT64_MAX));
    }
    vk.imp_gen = ~0ull;
    sync_memory();
    d1_log("[vk] %s: Vulkan device ready%s", vk.name, vk.dmabuf ? "" : " (no dma-buf export: game memory stays shared with the driver the old way)");
    return 0;
}

// The window's half: its surface, the swapchain and presenting.
static int win_init(void) {
    if (d1_window_vk_surface(vk.inst, &vk.surface)) { d1_log("[vk] could not create a window surface"); return -1; }
    VkBool32 pres = 0;
    VkResult sr = vkGetPhysicalDeviceSurfaceSupportKHR(vk.pd, vk.qfam, vk.surface, &pres);
    if (sr || !pres) { d1_log("[vk] %s cannot present to this window from its drawing queue (%d)", vk.name, sr); return -1; }
    // Select only complete sRGB nonlinear format/color-space pairs.
    VkSurfaceFormatKHR fm[256];
    u32 nfm = 256;
    VkResult fr = vkGetPhysicalDeviceSurfaceFormatsKHR(vk.pd, vk.surface, &nfm, fm);  // VK_INCOMPLETE is fine
    if (fr < 0 || !nfm) { d1_log("[vk] no surface formats: %d", fr); return -1; }
    vk.sc_format = d1_sdr_format(fm, nfm, vk.can_sdr10);
    if (!vk.sc_format) { d1_log("[vk] no compatible SDR surface format"); return -1; }
    // present mode: mailbox (no tearing, no blocking), else immediate, else FIFO.
    // D1_PRESENT_MODE=immediate|mailbox|fifo requests a specific supported mode.
    VkPresentModeKHR pm[32];
    u32 npm = 32;
    vkGetPhysicalDeviceSurfacePresentModesKHR(vk.pd, vk.surface, &npm, pm);
    vk.present_mode = VK_PRESENT_MODE_FIFO_KHR;
    for (u32 i = 0; i < npm; i++) if (pm[i] == VK_PRESENT_MODE_IMMEDIATE_KHR) vk.present_mode = pm[i];
    for (u32 i = 0; i < npm; i++) if (pm[i] == VK_PRESENT_MODE_MAILBOX_KHR) vk.present_mode = pm[i];
    const char* want_pm = getenv("D1_PRESENT_MODE");
    if (want_pm && *want_pm) {
        VkPresentModeKHR req = (VkPresentModeKHR)-1;
        if (!strcmp(want_pm, "immediate")) req = VK_PRESENT_MODE_IMMEDIATE_KHR;
        else if (!strcmp(want_pm, "mailbox")) req = VK_PRESENT_MODE_MAILBOX_KHR;
        else if (!strcmp(want_pm, "fifo")) req = VK_PRESENT_MODE_FIFO_KHR;
        for (u32 i = 0; i < npm; i++) if (pm[i] == req) { vk.present_mode = req; break; }
    }
    if (make_swapchain() < 0) {
        if (vk.sc_format != VK_FORMAT_A2B10G10R10_UNORM_PACK32 || vk.sc) return -1;
        vk.sc_format = d1_sdr_format(fm, nfm, 0);
        if (!vk.sc_format || make_swapchain() < 0) return -1;
    }
    const char* bits = getenv("D1_SDR_BITS");
    if (bits && !strcmp(bits, "10") && vk.sc_format != VK_FORMAT_A2B10G10R10_UNORM_PACK32)
        d1_log("[vk] 10-bit SDR unavailable, using 8-bit SDR");

    VkCommandPoolCreateInfo cpi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, vk.qfam};
    CK(vkCreateCommandPool(vk.dev, &cpi, NULL, &vk.pool));
    VkCommandBufferAllocateInfo cai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, vk.pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 2};
    CK(vkAllocateCommandBuffers(vk.dev, &cai, vk.cb));
    for (int i = 0; i < 2; i++) {
        VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, NULL, VK_FENCE_CREATE_SIGNALED_BIT};
        CK(vkCreateFence(vk.dev, &fi, NULL, &vk.fence[i]));
        VkSemaphoreCreateInfo si = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        CK(vkCreateSemaphore(vk.dev, &si, NULL, &vk.acquired[i]));
    }

    if (vk.timestamp_bits && vk.timestamp_period > 0) {
        VkQueryPoolCreateInfo qi = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, NULL, 0, VK_QUERY_TYPE_TIMESTAMP, 6};
        VkQueryPool pool;
        if (vkCreateQueryPool(vk.dev, &qi, NULL, &pool) == VK_SUCCESS) vk.display_queries = pool;
        else d1_log("[vk] display timestamps unavailable");
    }
    if (d1_draw_init() < 0) return -1;

    static const char* pmn[] = {"immediate", "mailbox", "fifo", "fifo relaxed"};
    d1_log("[vk] %s: Vulkan ready, window %ux%u %s, %s present", vk.name, vk.sc_extent.width, vk.sc_extent.height,
           vk.sc_format == VK_FORMAT_A2B10G10R10_UNORM_PACK32 ? "A2B10G10R10 SDR" :
           vk.sc_format == VK_FORMAT_B8G8R8A8_UNORM ? "BGRA8 SDR" : "RGBA8 SDR",
           vk.present_mode < 4 ? pmn[vk.present_mode] : "?");
    return 0;
}

static int present_frame(u64 addr, u32 w, u32 h, u32 pitch, const FrameWork* work);

// Called on the main thread once the window exists.
int d1_vk_init(void* window) {
    vk.window = window;
    if (!d1_vk_device_early() || win_init() < 0) {
        vk.failed = 1;
        d1_log("[vk] Vulkan setup failed; the game keeps running without a picture (D1_GPU=null for the info screen)");
        return -1;
    }
    // Map the Wayland surface before handing exclusive use of the swapchain
    // and its acquire semaphores to the video thread.
    present_frame(0, 0, 0, 0, NULL);
    __atomic_store_n(&vk.ready, 1, __ATOMIC_RELEASE);
    return 0;
}
int d1_vk_ready(void) { return __atomic_load_n(&vk.ready, __ATOMIC_ACQUIRE); }

static VkImageMemoryBarrier2 img_bar2(VkImage img, VkImageLayout from, VkImageLayout to,
                                      VkPipelineStageFlags2 ss, VkAccessFlags2 sa,
                                      VkPipelineStageFlags2 ds, VkAccessFlags2 da) {
    return (VkImageMemoryBarrier2){
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .srcStageMask = ss,
        .srcAccessMask = sa,
        .dstStageMask = ds,
        .dstAccessMask = da,
        .oldLayout = from,
        .newLayout = to,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = img,
        .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
    };
}
static void img_barriers2(VkCommandBuffer cb, const VkImageMemoryBarrier2* b, u32 n) {
    VkDependencyInfo dep = {
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .imageMemoryBarrierCount = n,
        .pImageMemoryBarriers = b,
    };
    vkCmdPipelineBarrier2(cb, &dep);
}

// ------------------------------------------------------------------------------------------
// VideoOut gamma shares the FSR compute resources. At native size or without
// FSR it uses one pass, skipped entirely at unit gamma. With FSR it runs in RCAS.
// FSR 1 upscaling of the picture to the window (src/fsr.c): EASU to the window size into one
// image, RCAS sharpening into a second, then a plain copy into the swapchain image. Used when
// the window is larger than the game's picture. D1_FSR=0 turns it off (a smooth stretch, as
// before); D1_FSR_SHARPNESS is the RCAS amount in stops (0 = sharpest, default 0.25).
static struct {
    int state;  // 0 not tried, 1 ready, -1 off or failed
    float sharp;
    VkSampler smp;
    VkDescriptorSetLayout dsl;
    VkPipelineLayout pl;
    VkPipeline easu, rcas, gamma;
    VkFormat format;
    VkDescriptorPool dp;
    VkDescriptorSet ds[2][2];  // [frame][pass]
    VkImageView last_src[2];
    VkImageLayout last_src_layout[2];
    VkImage img[2];
    VkDeviceMemory mem[2];
    VkImageView view[2];
    u32 w, h;
    VkPipelineStageFlags2 last_read_stage[2];
    u64 frames;
} fsr;

static int fsr_init(void) {
    if (fsr.state) return fsr.state > 0;
    fsr.state = -1;
    // on or off, and the sharpness, come from the settings (F10 panel, D1_FSR, D1_FSR_SHARPNESS)
    VkSamplerCreateInfo sci = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, NULL, 0, VK_FILTER_NEAREST, VK_FILTER_NEAREST,
                               VK_SAMPLER_MIPMAP_MODE_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                               VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE};
    if (vkCreateSampler(vk.dev, &sci, NULL, &fsr.smp)) return 0;
    VkDescriptorSetLayoutBinding lb[3] = {{0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL},
                                          {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL},
                                          {2, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, &fsr.smp}};
    VkDescriptorSetLayoutCreateInfo dl = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, NULL, 0, 3, lb};
    if (vkCreateDescriptorSetLayout(vk.dev, &dl, NULL, &fsr.dsl)) return 0;
    VkPushConstantRange pcr = {VK_SHADER_STAGE_COMPUTE_BIT, 0, 48};
    VkPipelineLayoutCreateInfo pli = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, NULL, 0, 1, &fsr.dsl, 1, &pcr};
    if (vkCreatePipelineLayout(vk.dev, &pli, NULL, &fsr.pl)) return 0;
    VkPipeline* pipes[] = {&fsr.easu, &fsr.rcas, &fsr.gamma};
    int ten_bit = vk.sc_format == VK_FORMAT_A2B10G10R10_UNORM_PACK32;
    fsr.format = ten_bit ? vk.sc_format : VK_FORMAT_R8G8B8A8_UNORM;
    uint32_t* (*shaders[])(size_t*, int) = {fsr_easu_spirv, fsr_rcas_spirv, display_gamma_spirv};
    for (int i = 0; i < 3; i++) {
        size_t nw;
        uint32_t* code = shaders[i](&nw, ten_bit);
        VkShaderModuleCreateInfo smi = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, NULL, 0, nw * 4, code};
        VkShaderModule sm;
        VkResult r = vkCreateShaderModule(vk.dev, &smi, NULL, &sm);
        free(code);
        if (r) return 0;
        VkComputePipelineCreateInfo cpi = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, NULL, 0,
                                           {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0, VK_SHADER_STAGE_COMPUTE_BIT, sm, "main", NULL},
                                           fsr.pl, VK_NULL_HANDLE, 0};
        if (vkCreateComputePipelines(vk.dev, VK_NULL_HANDLE, 1, &cpi, NULL, pipes[i])) return 0;
    }
    VkDescriptorPoolSize ps[3] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 4}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 4},
                                  {VK_DESCRIPTOR_TYPE_SAMPLER, 4}};
    VkDescriptorPoolCreateInfo dpi = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, NULL, 0, 4, 3, ps};
    if (vkCreateDescriptorPool(vk.dev, &dpi, NULL, &fsr.dp)) return 0;
    VkDescriptorSetLayout l4[4] = {fsr.dsl, fsr.dsl, fsr.dsl, fsr.dsl};
    VkDescriptorSetAllocateInfo dai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, NULL, fsr.dp, 4, l4};
    if (vkAllocateDescriptorSets(vk.dev, &dai, &fsr.ds[0][0])) return 0;
    fsr.state = 1;
    d1_log("[vk] FSR 1 ready: used when the window is larger than the game's picture (F10 > Video, or D1_FSR=0)");
    return 1;
}
// Allocate only the first working image for gamma alone.
static int fsr_images(u32 w, u32 h, int upscale) {
    if (fsr.view[upscale] && fsr.w == w && fsr.h == h) return 0;
    if (fsr.img[0]) {
        vkDeviceWaitIdle(vk.dev);
        for (int i = 0; i < 2; i++) { vkDestroyImageView(vk.dev, fsr.view[i], NULL); vkDestroyImage(vk.dev, fsr.img[i], NULL); vkFreeMemory(vk.dev, fsr.mem[i], NULL); }
        memset(fsr.img, 0, sizeof fsr.img);
        memset(fsr.view, 0, sizeof fsr.view);
        memset(fsr.mem, 0, sizeof fsr.mem);
        fsr.w = fsr.h = 0;
    }
    for (int i = 0; i <= upscale; i++) {
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D, fsr.format, {w, h, 1}, 1, 1,
                                VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_SHARING_MODE_EXCLUSIVE, 0, NULL,
                                VK_IMAGE_LAYOUT_UNDEFINED};
        if (vkCreateImage(vk.dev, &ii, NULL, &fsr.img[i])) return -1;
        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(vk.dev, fsr.img[i], &mr);
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
        if (vkAllocateMemory(vk.dev, &ai, NULL, &fsr.mem[i])) return -1;
        if (vkBindImageMemory(vk.dev, fsr.img[i], fsr.mem[i], 0)) return -1;
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, fsr.img[i], VK_IMAGE_VIEW_TYPE_2D, fsr.format, {0},
                                    {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        if (vkCreateImageView(vk.dev, &vi, NULL, &fsr.view[i])) return -1;
    }
    // Cache all static descriptor bindings once per resize (pass 0 output + both pass 1 bindings).
    VkDescriptorImageInfo di[2] = {{VK_NULL_HANDLE, fsr.view[0], VK_IMAGE_LAYOUT_GENERAL},
                                   {VK_NULL_HANDLE, fsr.view[1], VK_IMAGE_LAYOUT_GENERAL}};
    VkWriteDescriptorSet wr[6];
    u32 count = 0;
    for (int f = 0; f < 2; f++) {
        wr[count++] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, fsr.ds[f][0], 1, 0, 1,
                                               VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &di[0], NULL, NULL};
        if (!upscale) continue;
        wr[count++] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, fsr.ds[f][1], 0, 0, 1,
                                               VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &di[0], NULL, NULL};
        wr[count++] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, fsr.ds[f][1], 1, 0, 1,
                                               VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &di[1], NULL, NULL};
    }
    vkUpdateDescriptorSets(vk.dev, count, wr, 0, NULL);
    fsr.last_src[0] = fsr.last_src[1] = VK_NULL_HANDLE;
    fsr.last_src_layout[0] = fsr.last_src_layout[1] = VK_IMAGE_LAYOUT_UNDEFINED;
    fsr.w = w;
    fsr.h = h;
    fsr.last_read_stage[0] = fsr.last_read_stage[1] = VK_PIPELINE_STAGE_2_NONE;
    d1_log("[vk] %s output %ux%u (%s)", upscale ? "FSR" : "VideoOut", w, h,
           fsr.format == VK_FORMAT_A2B10G10R10_UNORM_PACK32 ? "A2B10G10R10" : "RGBA8");
    return 0;
}

// Each dispatch overwrites every texel. Wait on the previous reader (compute
// or transfer) before discarding its contents, including when FSR is toggled.
static VkImageMemoryBarrier2 display_write(int i) {
    return img_bar2(fsr.img[i], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                    fsr.last_read_stage[i], 0,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
}

static void display_compute(VkCommandBuffer cb, int f, VkImageView src, VkImageLayout src_layout,
                            u32 w, u32 h, int upscale, float gamma) {
    u32 dw = fsr.w, dh = fsr.h;
    if (src != fsr.last_src[f] || src_layout != fsr.last_src_layout[f]) {
        VkDescriptorImageInfo si = {VK_NULL_HANDLE, src, src_layout};
        VkWriteDescriptorSet wr = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, fsr.ds[f][0], 0, 0, 1,
                                   VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &si, NULL, NULL};
        vkUpdateDescriptorSets(vk.dev, 1, &wr, 0, NULL);
        fsr.last_src[f] = src;
        fsr.last_src_layout[f] = src_layout;
    }
    VkImageMemoryBarrier2 pre = display_write(0);
    img_barriers2(cb, &pre, 1);
    float c[12];
    if (upscale) fsr_easu_consts(c, w, h, dw, dh);
    else display_gamma_consts(c, w, h, gamma);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, upscale ? fsr.easu : fsr.gamma);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, fsr.pl, 0, 1, &fsr.ds[f][0], 0, NULL);
    vkCmdPushConstants(cb, fsr.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 48, c);
    vkCmdDispatch(cb, (dw + 7) / 8, (dh + 7) / 8, 1);
    if (!upscale) return;
    fsr.last_read_stage[0] = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    // Single coalesced barrier between EASU and RCAS:
    //  - fsr.img[0]: EASU storage write -> RCAS sampled read
    //  - fsr.img[1]: previous blit/copy read (WAR, srcAccess=0) -> RCAS storage write
    VkImageMemoryBarrier2 mid[2] = {
        img_bar2(fsr.img[0], VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
                 VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT),
        display_write(1),
    };
    img_barriers2(cb, mid, 2);
    fsr_rcas_consts(c, dw, dh, g_set.fsr_sharp > 0 ? g_set.fsr_sharp : 0, gamma);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, fsr.rcas);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, fsr.pl, 0, 1, &fsr.ds[f][1], 0, NULL);
    vkCmdPushConstants(cb, fsr.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 48, c);
    vkCmdDispatch(cb, (dw + 7) / 8, (dh + 7) / 8, 1);
    fsr.frames++;
}

static int ensure_disp(u32 w, u32 h) {
    if (vk.disp_view && vk.disp_w == w && vk.disp_h == h) return 0;
    if (vk.disp) {
        vkDeviceWaitIdle(vk.dev);
        vkDestroyImageView(vk.dev, vk.disp_view, NULL);
        vkDestroyImage(vk.dev, vk.disp, NULL);
        vkFreeMemory(vk.dev, vk.disp_mem, NULL);
        vk.disp_view = VK_NULL_HANDLE;
        vk.disp = VK_NULL_HANDLE;
        vk.disp_mem = VK_NULL_HANDLE;
        fsr.last_src[0] = fsr.last_src[1] = VK_NULL_HANDLE;
    }
    VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D,
                            VK_FORMAT_B8G8R8A8_UNORM, {w, h, 1}, 1, 1,
                            VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                            VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_SHARING_MODE_EXCLUSIVE};
    CK(vkCreateImage(vk.dev, &ii, NULL, &vk.disp));
    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(vk.dev, vk.disp, &mr);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
    CK(vkAllocateMemory(vk.dev, &ai, NULL, &vk.disp_mem));
    CK(vkBindImageMemory(vk.dev, vk.disp, vk.disp_mem, 0));
    vk.disp_w = w;
    vk.disp_h = h;
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, vk.disp, VK_IMAGE_VIEW_TYPE_2D, ii.format, {0},
                                {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    CK(vkCreateImageView(vk.dev, &vi, NULL, &vk.disp_view));
    vk.disp_read_stage = VK_PIPELINE_STAGE_2_NONE;
    return 0;
}

static u64 pns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (u64)t.tv_sec * 1000000000ull + t.tv_nsec; }

// The F10 panel and the stats box (ui.c): drawn on the CPU into a host-visible buffer (one per
// frame in flight) outside the draw/queue locks, then copied into the window image over the picture.
// When the interactive F10 panel is closed, cache the rasterized stats/notice HUD at 20 Hz so high
// frame rates do not re-sort, re-rasterize glyphs, and repack 10-bit pixels thousands of times/s.
static struct {
    VkBuffer buf;
    VkDeviceMemory mem;
    u8* map;
    u64 size;
    u64 gen;
    int nc;
    VkBufferImageCopy copy[8];
} g_ov[2];
static struct {
    u64 gen, last_ns, hover_key;
    u32 w, h;
    VkFormat fmt;
    int open, stats, notice;
} g_ov_cache;
static int overlay_prepare(int f, u32 W, u32 H, VkBufferImageCopy c[8]) {
    int open = d1_ui_open();
    int stats = g_set.stats;
    int notice = !open && d1_ui_has_notice();
    if (!open && !stats && !notice) {
        g_ov_cache.open = 0;
        g_ov_cache.stats = 0;
        g_ov_cache.notice = 0;
        return 0;
    }
    u64 now = pns();
    int dirty = open || !g_ov_cache.gen || W != g_ov_cache.w || H != g_ov_cache.h ||
                vk.sc_format != g_ov_cache.fmt || open != g_ov_cache.open ||
                stats != g_ov_cache.stats || notice != g_ov_cache.notice ||
                now - g_ov_cache.last_ns >= 50000000ull;  // 20 Hz HUD refresh
    if (dirty) {
        g_ov_cache.gen++;
        g_ov_cache.last_ns = now;
        g_ov_cache.w = W;
        g_ov_cache.h = H;
        g_ov_cache.fmt = vk.sc_format;
        g_ov_cache.open = open;
        g_ov_cache.stats = stats;
        g_ov_cache.notice = notice;
    }
    u64 need = (u64)W * H * 4;
    if (g_ov[f].size < need) {
        if (g_ov[f].buf) {
            pthread_mutex_lock(&vk.lock);
            vkDeviceWaitIdle(vk.dev);
            pthread_mutex_unlock(&vk.lock);
            vkDestroyBuffer(vk.dev, g_ov[f].buf, NULL);
            vkFreeMemory(vk.dev, g_ov[f].mem, NULL);
        }
        memset(&g_ov[f], 0, sizeof g_ov[f]);
        VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, need, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_SHARING_MODE_EXCLUSIVE};
        if (vkCreateBuffer(vk.dev, &bi, NULL, &g_ov[f].buf)) return 0;
        VkMemoryRequirements mr;
        vkGetBufferMemoryRequirements(vk.dev, g_ov[f].buf, &mr);
        u32 t = find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        if (t == ~0u) t = find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, t};
        void* m = NULL;
        if (t == ~0u || vkAllocateMemory(vk.dev, &ai, NULL, &g_ov[f].mem) || vkBindBufferMemory(vk.dev, g_ov[f].buf, g_ov[f].mem, 0) ||
            vkMapMemory(vk.dev, g_ov[f].mem, 0, need, 0, &m)) {
            vkDestroyBuffer(vk.dev, g_ov[f].buf, NULL);
            memset(&g_ov[f], 0, sizeof g_ov[f]);
            return 0;
        }
        g_ov[f].map = m;
        g_ov[f].size = need;
    }
    if (g_ov[f].gen == g_ov_cache.gen) {
        if (g_ov[f].nc) memcpy(c, g_ov[f].copy, (size_t)g_ov[f].nc * sizeof *c);
        return g_ov[f].nc;
    }
    int bgra = vk.sc_format == VK_FORMAT_B8G8R8A8_UNORM;
    UiRect r[8];
    int n = d1_ui_draw(g_ov[f].map, g_ov[f].size, (int)W, (int)H, bgra, r, 8);
    int nc = 0;
    for (int i = 0; i < n; i++) {
        if (r[i].x < 0 || r[i].y < 0 || r[i].w <= 0 || r[i].h <= 0 || (u32)(r[i].x + r[i].w) > W || (u32)(r[i].y + r[i].h) > H) continue;
        if (vk.sc_format == VK_FORMAT_A2B10G10R10_UNORM_PACK32) {
            u32* pixels = (u32*)(g_ov[f].map + r[i].off);
            for (size_t j = 0; j < (size_t)r[i].w * r[i].h; j++) pixels[j] = d1_sdr_overlay10(pixels[j]);
        }
        c[nc++] = (VkBufferImageCopy){r[i].off, (u32)r[i].w, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {r[i].x, r[i].y, 0}, {(u32)r[i].w, (u32)r[i].h, 1}};
    }
    g_ov[f].nc = nc;
    if (nc) memcpy(g_ov[f].copy, c, (size_t)nc * sizeof *c);
    g_ov[f].gen = g_ov_cache.gen;
    return nc;
}
// Hardware alpha-blended (SRC_ALPHA / ONE_MINUS_SRC_ALPHA) modal button hover border.
// Composites directly onto the swapchain image via Vulkan 1.3 dynamic rendering so the border
// fades smoothly from alpha 0 (invisible) to 255 (white) over any background, 8-bit or 10-bit.
static struct {
    int state; // 0 uninit, 1 ready, -1 unavailable
    VkFormat fmt;
    VkPipelineLayout pl;
    VkPipeline pipe;
} g_ui_rect;

static int ui_rect_init(void) {
    if (g_ui_rect.state == 1 && g_ui_rect.fmt == vk.sc_format) return 1;
    if (g_ui_rect.state < 0) return 0;
    if (!vkCreateGraphicsPipelines || !vkCmdBeginRendering || !vkCmdEndRendering || !vkCreateImageView) {
        g_ui_rect.state = -1;
        return 0;
    }
    if (g_ui_rect.pipe) {
        vkDestroyPipeline(vk.dev, g_ui_rect.pipe, NULL);
        g_ui_rect.pipe = VK_NULL_HANDLE;
    }
    if (!g_ui_rect.pl) {
        VkPushConstantRange pcr = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 32};
        VkPipelineLayoutCreateInfo pli = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, NULL, 0, 0, NULL, 1, &pcr};
        if (vkCreatePipelineLayout(vk.dev, &pli, NULL, &g_ui_rect.pl) != VK_SUCCESS) {
            g_ui_rect.state = -1;
            return 0;
        }
    }
    size_t vnw = 0, fnw = 0;
    uint32_t* vcode = ui_rect_vs_spirv(&vnw);
    uint32_t* fcode = ui_rect_fs_spirv(&fnw);
    VkShaderModule vsm = VK_NULL_HANDLE, fsm = VK_NULL_HANDLE;
    VkResult vr = VK_ERROR_OUT_OF_HOST_MEMORY, fr = VK_ERROR_OUT_OF_HOST_MEMORY;
    if (vcode && vnw) {
        VkShaderModuleCreateInfo smi = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, NULL, 0, vnw * 4, vcode};
        vr = vkCreateShaderModule(vk.dev, &smi, NULL, &vsm);
    }
    if (fcode && fnw) {
        VkShaderModuleCreateInfo smi = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, NULL, 0, fnw * 4, fcode};
        fr = vkCreateShaderModule(vk.dev, &smi, NULL, &fsm);
    }
    free(vcode);
    free(fcode);
    if (vr != VK_SUCCESS || fr != VK_SUCCESS) {
        if (vsm) vkDestroyShaderModule(vk.dev, vsm, NULL);
        if (fsm) vkDestroyShaderModule(vk.dev, fsm, NULL);
        g_ui_rect.state = -1;
        return 0;
    }
    VkPipelineShaderStageCreateInfo stages[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0, VK_SHADER_STAGE_VERTEX_BIT, vsm, "main", NULL},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fsm, "main", NULL},
    };
    VkPipelineVertexInputStateCreateInfo vi = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, NULL, 0,
                                                 VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP, VK_FALSE};
    VkPipelineViewportStateCreateInfo vp = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, NULL, 0, 1, NULL, 1, NULL};
    VkPipelineRasterizationStateCreateInfo rs = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL, .cullMode = VK_CULL_MODE_NONE,
        .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE, .lineWidth = 1.0f,
    };
    VkPipelineMultisampleStateCreateInfo ms = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
                                               .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
    VkPipelineColorBlendAttachmentState ba = {
        .blendEnable = VK_TRUE,
        .srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA,
        .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .colorBlendOp = VK_BLEND_OP_ADD,
        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
        .dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO,
        .alphaBlendOp = VK_BLEND_OP_ADD,
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    };
    VkPipelineColorBlendStateCreateInfo cb = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
                                              .attachmentCount = 1, .pAttachments = &ba};
    VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo ds = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, NULL, 0, 2, dyn};
    VkPipelineRenderingCreateInfo rend = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, NULL, 0, 1, &vk.sc_format,
                                          VK_FORMAT_UNDEFINED, VK_FORMAT_UNDEFINED};
    VkGraphicsPipelineCreateInfo gpi = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .pNext = &rend,
        .stageCount = 2, .pStages = stages, .pVertexInputState = &vi, .pInputAssemblyState = &ia,
        .pViewportState = &vp, .pRasterizationState = &rs, .pMultisampleState = &ms,
        .pColorBlendState = &cb, .pDynamicState = &ds, .layout = g_ui_rect.pl,
    };
    VkResult pr = vkCreateGraphicsPipelines(vk.dev, VK_NULL_HANDLE, 1, &gpi, NULL, &g_ui_rect.pipe);
    vkDestroyShaderModule(vk.dev, vsm, NULL);
    vkDestroyShaderModule(vk.dev, fsm, NULL);
    if (pr != VK_SUCCESS) {
        g_ui_rect.state = -1;
        return 0;
    }
    g_ui_rect.fmt = vk.sc_format;
    g_ui_rect.state = 1;
    return 1;
}

static void ui_rect_emit(VkCommandBuffer cb, float W, float H, float x0, float y0, float x1, float y1,
                         float r, float g, float b, float a) {
    float pc[8] = {
        (x0 / W) * 2.0f - 1.0f, (y0 / H) * 2.0f - 1.0f,
        (x1 / W) * 2.0f - 1.0f, (y1 / H) * 2.0f - 1.0f,
        r, g, b, a,
    };
    vkCmdPushConstants(cb, g_ui_rect.pl, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 32, pc);
    vkCmdDraw(cb, 4, 1, 0, 0);
}

// Returns 1 if swapchain image `sc` was transitioned to COLOR_ATTACHMENT_OPTIMAL and rendered to.
static int modal_border_record(VkCommandBuffer cb, u32 idx, VkImage sc, VkPipelineStageFlags2 prev_wr_stage) {
    if (d1_ui_open()) return 0;
    float hx0 = 0, hy0 = 0, hx1 = 0, hy1 = 0, hfade = 0.0f;
    if (!d1_mouse_modal_hover_rect(&hx0, &hy0, &hx1, &hy1, &hfade, NULL)) return 0;
    if (hfade <= 0.001f) return 0;
    if (hfade > 1.0f) hfade = 1.0f;
    if (!ui_rect_init()) return 0;
    if (!vk.sc_view[idx]) {
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, sc, VK_IMAGE_VIEW_TYPE_2D,
                                    vk.sc_format, {0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        if (vkCreateImageView(vk.dev, &vi, NULL, &vk.sc_view[idx]) != VK_SUCCESS) return 0;
    }
    u32 W = vk.sc_extent.width, H = vk.sc_extent.height;
    float vx0, vy0, vdw, vdh;
    if (W * 9 > H * 16) {
        vdh = (float)H; vdw = (float)H * (16.0f / 9.0f);
        vx0 = ((float)W - vdw) * 0.5f; vy0 = 0.0f;
    } else {
        vdw = (float)W; vdh = (float)W * (9.0f / 16.0f);
        vx0 = 0.0f; vy0 = ((float)H - vdh) * 0.5f;
    }
    float bx0 = floorf(vx0 + hx0 * vdw), by0 = floorf(vy0 + hy0 * vdh);
    float bx1 = ceilf(vx0 + hx1 * vdw),  by1 = ceilf(vy0 + hy1 * vdh);
    if (bx0 < 0.0f) bx0 = 0.0f;
    if (by0 < 0.0f) by0 = 0.0f;
    if (bx1 > (float)W) bx1 = (float)W;
    if (by1 > (float)H) by1 = (float)H;
    float t = (H >= 1440) ? 2.0f : 1.0f;
    if (bx1 - bx0 <= t * 2.0f || by1 - by0 <= t * 2.0f) return 0;

    VkImageMemoryBarrier2 to_att = img_bar2(sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                            prev_wr_stage, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                            VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    img_barriers2(cb, &to_att, 1);

    VkRenderingAttachmentInfo ca = {
        .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageView = vk.sc_view[idx],
        .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
    };
    VkRenderingInfo ri = {
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .renderArea = {{0, 0}, {W, H}},
        .layerCount = 1,
        .colorAttachmentCount = 1,
        .pColorAttachments = &ca,
    };
    vkCmdBeginRendering(cb, &ri);
    VkViewport vp = {0.0f, 0.0f, (float)W, (float)H, 0.0f, 1.0f};
    VkRect2D scis = {{0, 0}, {W, H}};
    vkCmdSetViewport(cb, 0, 1, &vp);
    vkCmdSetScissor(cb, 0, 1, &scis);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, g_ui_rect.pipe);

    // Smooth ease-out alpha fade-in from 0 (invisible) to 1 (255, crisp Destiny 2 white)
    float alpha = 1.0f - (1.0f - hfade) * (1.0f - hfade);
    float fW = (float)W, fH = (float)H;
    ui_rect_emit(cb, fW, fH, bx0, by0, bx1, by0 + t, 0.94f, 0.96f, 0.98f, alpha);
    ui_rect_emit(cb, fW, fH, bx0, by1 - t, bx1, by1, 0.94f, 0.96f, 0.98f, alpha);
    ui_rect_emit(cb, fW, fH, bx0, by0 + t, bx0 + t, by1 - t, 0.94f, 0.96f, 0.98f, alpha);
    ui_rect_emit(cb, fW, fH, bx1 - t, by0 + t, bx1, by1 - t, 0.94f, 0.96f, 0.98f, alpha);
    vkCmdEndRendering(cb);
    return 1;
}

static void overlay_record(VkCommandBuffer cb, int f, VkImage sc, VkPipelineStageFlags2 prev_wr_stage,
                           const VkBufferImageCopy* c, int nc) {
    if (!nc) return;
    VkImageMemoryBarrier2 b = img_bar2(sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                       prev_wr_stage, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                       VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    img_barriers2(cb, &b, 1);
    vkCmdCopyBufferToImage(cb, g_ov[f].buf, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, (u32)nc, c);
}

// Show guest display buffer `addr` (BGRA8, `pitch` pixels per row; 0 = black) in the window.
typedef struct {
    u64 fence, acquire, overlay, draw_lock, queue_lock, record, present, count;
    struct { u64 count; double compute, transfer; } display[3];
    u64 pace, pace_max, decisions[PACE_COUNT];
#ifdef __linux__
    ReadyStats readiness[READY_BUCKETS];
#endif
} PresentTimes;
static PresentTimes pt;
static pthread_mutex_t pt_lock = PTHREAD_MUTEX_INITIALIZER;
// Called only after the existing frame fence. Never wait for a query or
// read a slot whose submission failed. Timestamps measure completion gaps,
// which can include dependencies on rendering and swapchain acquisition.
static void retire_display(int f) {
    int path = vk.pending_display[f] - 1;
    vk.pending_display[f] = 0;
    u64 t[3];
    u32 n = path ? 3 : 2;
    if (vkGetQueryPoolResults(vk.dev, vk.display_queries, 3 * f, n, sizeof t, t, sizeof *t,
                              VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) return;
    pthread_mutex_lock(&pt_lock);
    pt.display[path].count++;
    if (path) pt.display[path].compute += d1_timestamp_ticks(t[0], t[1], vk.timestamp_bits) * (double)vk.timestamp_period;
    pt.display[path].transfer += d1_timestamp_ticks(t[n-2], t[n-1], vk.timestamp_bits) * (double)vk.timestamp_period;
    pthread_mutex_unlock(&pt_lock);
}
void d1_vk_stats(void) {
    // Snapshot whole samples on the status thread. Never log under a renderer lock.
    pthread_mutex_lock(&pt_lock);
    PresentTimes t = pt;
    pt = (PresentTimes){0};
    pthread_mutex_unlock(&pt_lock);
    static const char* paths[] = {"direct", "gamma", "FSR"};
    for (int i = 0; i < 3; i++) if (t.display[i].count) {
        double ms = 1e-6 / t.display[i].count;
        d1_log("[gpu-display] %s, %lu samples, completion gaps: compute %.3f ms, transfer %.3f ms",
               paths[i], t.display[i].count, t.display[i].compute * ms, t.display[i].transfer * ms);
    }
    if (!t.count) return;
    double k = 1e-6 / t.count;
    d1_log("[present] %lu frames shown (%s); per frame: waiting for the previous one %.2f ms, getting a window image %.2f ms, "
           "overlay %.2f ms, waiting for the draw lock %.2f ms, queue lock %.2f ms, copying %.2f ms, handing to the compositor %.2f ms",
           t.count, vk.present_mode == VK_PRESENT_MODE_MAILBOX_KHR ? "mailbox" : vk.present_mode == VK_PRESENT_MODE_IMMEDIATE_KHR ? "immediate" : "fifo",
           t.fence * k, t.acquire * k, t.overlay * k, t.draw_lock * k, t.queue_lock * k, t.record * k, t.present * k);
    const u64* d = t.decisions;
    if (t.count > d[PACE_OFF])
        d1_log("[present-pace] %lu waits (%lu missed), %.3f ms/frame, %.3f ms max; "
               "no wait: %lu on time/late, %lu reset, %lu untagged, %lu busy, %lu backoff, %lu inactive",
               d[PACE_WAIT] + d[PACE_MISS], d[PACE_MISS], t.pace * k, t.pace_max / 1e6,
               d[PACE_ON_TIME], d[PACE_RESET], d[PACE_UNTAGGED], d[PACE_BUSY], d[PACE_BACKOFF], d[PACE_OFF]);
#ifdef __linux__
    d1_ready_report(t.readiness);
#endif
}
static int rebuild_for_present(void) {
    d1_render_present_lock();
    pthread_mutex_lock(&vk.lock);
    int result = make_swapchain();
    pthread_mutex_unlock(&vk.lock);
    d1_draw_unlock();
    return result;
}

// Image release can stop entirely during a compositor handoff. Limit the
// wait, then retry this flip once with fresh images. VK_TIMEOUT leaves the
// acquire semaphore unsignaled. Never wait on WSI with renderer locks held.
static VkResult acquire_frame(int f, u32* idx, int* resize) {
    const u64 timeout = 100000000ull; // 100 ms, independent of the FPS cap
    VkResult r = vkAcquireNextImageKHR(vk.dev, vk.sc, timeout, vk.acquired[f], VK_NULL_HANDLE, idx);
    if (r != VK_TIMEOUT && r != VK_NOT_READY) return r;
    u64 now = pns();
    u32 w, h;
    // Occluded surfaces may stay unavailable. Don't churn swapchains while
    // hidden or rebuild on every timeout during a prolonged compositor stall.
    if (now < vk.next_acquire_rebuild || d1_input_window_pixels(&w, &h) || !w || !h)
        return r;
    vk.next_acquire_rebuild = now + 1000000000ull;
    d1_log("[vk] image acquisition timed out, rebuilding swapchain");
    *resize = 1;
    if (rebuild_for_present()) return r;
    return vkAcquireNextImageKHR(vk.dev, vk.sc, timeout, vk.acquired[f], VK_NULL_HANDLE, idx);
}

int d1_vk_present(u64 addr, u32 w, u32 h, u32 pitch, const FrameWork* work) {
    if (!d1_vk_ready()) return -1;
    return present_frame(addr, w, h, pitch, work);
}
#ifdef VK_KHR_present_wait
// Wait for the previous presentation using this frame slot to be displayed (bounds
// compositor queue depth cleanly without sleeping while holding an acquired image).
static void present_wait_slot(int f, int* resize) {
    if (!vk.present_wait_ok || !vk.slot_present_id[f] || !vk.sc || *resize) return;
    u64 pid = vk.slot_present_id[f];
    vk.slot_present_id[f] = 0;
    if (vk.present_wait_backoff_until) {
        if (pns() < vk.present_wait_backoff_until) return;
        vk.present_wait_backoff_until = 0;
    }
    VkResult wr = g_wait_for_present(vk.dev, vk.sc, pid, 100000000ull);
    if (wr == VK_SUCCESS || wr == VK_SUBOPTIMAL_KHR) {
        vk.present_wait_backoff_until = 0;
    } else if (wr == VK_ERROR_OUT_OF_DATE_KHR || wr == VK_ERROR_SURFACE_LOST_KHR) {
        vk.slot_present_id[0] = 0;
        vk.slot_present_id[1] = 0;
        vk.present_wait_backoff_until = 0;
        *resize = 1;
    } else if (wr == VK_TIMEOUT) {
        vk.slot_present_id[0] = 0;
        vk.slot_present_id[1] = 0;
        vk.present_wait_backoff_until = pns() + 2000000000ull;
        if (!vk.present_wait_warned++)
            d1_log("[vk] vkWaitForPresentKHR timed out, backing off for 2 s");
    } else {
        vk.slot_present_id[0] = 0;
        vk.slot_present_id[1] = 0;
        vk.present_wait_ok = 0;
        d1_log("[vk] vkWaitForPresentKHR failed (%d), disabling present wait", wr);
    }
}
#endif

static struct { VkBuffer buf; VkDeviceMemory mem; u8* map; VkDeviceSize size; u32 w, h; u64 next; int n, frame; } shot = {.frame = -1};
static void shot_record(VkCommandBuffer cb, int f, VkImage sc, VkPipelineStageFlags2 src_stage) {
    VkSurfaceCapabilitiesKHR caps;
    if (!shot_every() || shot.frame >= 0 || pns() < shot.next) return;
    int start = !shot.next;
    shot.next = pns() + (u64)shot_every() * 1000000000ull;
    if (start) return;  // the window is still empty
    if ((vk.sc_format != VK_FORMAT_B8G8R8A8_UNORM && vk.sc_format != VK_FORMAT_R8G8B8A8_UNORM) ||
        vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vk.pd, vk.surface, &caps) || !(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT)) return;
    VkDeviceSize size = (VkDeviceSize)vk.sc_extent.width * vk.sc_extent.height * 4;
    if (size > shot.size) {
        if (shot.buf) { vkDestroyBuffer(vk.dev, shot.buf, NULL); vkFreeMemory(vk.dev, shot.mem, NULL); }
        shot.buf = VK_NULL_HANDLE; shot.mem = VK_NULL_HANDLE; shot.size = 0;
        VkBufferCreateInfo ci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE};
        if (vkCreateBuffer(vk.dev, &ci, NULL, &shot.buf)) return;
        VkMemoryRequirements mr;
        vkGetBufferMemoryRequirements(vk.dev, shot.buf, &mr);
        VkMemoryPropertyFlags hv = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        u32 mt = find_mem(mr.memoryTypeBits, hv | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);  // uncached memory is very slow to read
        if (mt == ~0u) mt = find_mem(mr.memoryTypeBits, hv);
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, mt};
        if (vkAllocateMemory(vk.dev, &ai, NULL, &shot.mem) || vkBindBufferMemory(vk.dev, shot.buf, shot.mem, 0) ||
            vkMapMemory(vk.dev, shot.mem, 0, VK_WHOLE_SIZE, 0, (void**)&shot.map)) return;
        shot.size = size;
    }
    shot.w = vk.sc_extent.width; shot.h = vk.sc_extent.height; shot.frame = f;
    VkImageMemoryBarrier2 to_src = img_bar2(sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                            src_stage, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                            VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    img_barriers2(cb, &to_src, 1);
    VkBufferImageCopy c = {0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {shot.w, shot.h, 1}};
    vkCmdCopyImageToBuffer(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, shot.buf, 1, &c);
    VkMemoryBarrier hb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &hb, 0, NULL, 0, NULL);
    VkImageMemoryBarrier2 to_dst = img_bar2(sc, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                            VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
                                            VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    img_barriers2(cb, &to_dst, 1);
}
static void shot_save(int f) {  // the GPU is through with frame slot f
    if (shot.frame != f) return;
    shot.frame = -1;
    char path[600];
    snprintf(path, sizeof path, "%s/shot-%03d.ppm", g_userdir ? g_userdir : ".", ++shot.n);
    FILE* o = fopen(path, "wb");
    if (!o) return;
    fprintf(o, "P6 %u %u 255\n", shot.w, shot.h);
    int r = vk.sc_format == VK_FORMAT_B8G8R8A8_UNORM ? 2 : 0;
    u8* line = malloc((size_t)shot.w * 3);
    for (u32 y = 0; line && y < shot.h; y++) {
        const u8* p = shot.map + (size_t)y * shot.w * 4;
        for (u32 x = 0; x < shot.w; x++) { line[x * 3] = p[x * 4 + (u32)r]; line[x * 3 + 1] = p[x * 4 + 1]; line[x * 3 + 2] = p[x * 4 + 2 - (u32)r]; }
        fwrite(line, 3, shot.w, o);
    }
    free(line);
    fclose(o);
}

static int present_frame(u64 addr, u32 w, u32 h, u32 pitch, const FrameWork* work) {
    u64 q0 = pns();
    // Waiting for the previous present and for a swapchain image happens before taking the
    // locks: holding the draw lock here would stop the GPU thread from recording meanwhile.
    // (Only this thread uses the swapchain, the present fences and the acquire semaphores.)
    int f = vk.frame++ & 1;
    if (vkWaitForFences(vk.dev, 1, &vk.fence[f], 1, UINT64_MAX) != VK_SUCCESS) return -1;
    shot_save(f);
    if (vk.pending_display[f]) retire_display(f);
    int sample = vk.display_queries && work && !(vk.frame % vk.profile_stride);
    int sampled_path = 0;
    int resize = 0;
    {   // the window changed size (fullscreen, a resize): Wayland doesn't say so through the
        // swapchain, so compare with the window and make a new one
        u32 ww, wh;
        resize = vk.sc_extent.width && d1_input_window_pixels(&ww, &wh) == 0 && (ww != vk.sc_extent.width || wh != vk.sc_extent.height);
        if (!vk.sc) {
            if (rebuild_for_present()) return -1;
            resize = 1;
        } else if (resize) {
            VkSurfaceCapabilitiesKHR caps;
            if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vk.pd, vk.surface, &caps) == VK_SUCCESS && caps.currentExtent.width == 0xFFFFFFFF) {
                if (rebuild_for_present()) return -1;
            }
        }
    }
#ifdef VK_KHR_present_wait
    present_wait_slot(f, &resize);
#endif
    u64 q1 = pns();
    static _Thread_local PresentPacer pace;
    u64 pace_start = q1, ready = pace_start;
#ifdef __linux__
    // Pace BEFORE acquiring a swapchain image so we never sleep while holding an image idle.
    if (!resize && vk.present_mode != VK_PRESENT_MODE_FIFO_KHR &&
        addr && work && !work->pipeline_wait_ns && !work->video_backlog)
        ready = d1_present_wait(&pace, pace_start, work->flip.gnm_ns, work->video_ns);
    else
        pace = (PresentPacer){0};
#endif
    u64 acq_start = ready;
    u32 idx;
    VkResult r = acquire_frame(f, &idx, &resize);
    u64 acquired = pns();
    if (r == VK_TIMEOUT || r == VK_NOT_READY) {
        // No image. Leave the frame fence signaled and don't count a present.
        pace = (PresentPacer){0};
        return -1;
    }
    // Render CPU overlay before acquiring draw/queue locks so UI drawing never stalls the GPU thread.
    VkBufferImageCopy ov_copy[8];
    int ov_nc = (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR) ? overlay_prepare(f, vk.sc_extent.width, vk.sc_extent.height, ov_copy) : 0;
    u64 q2 = pns();
    d1_render_present_lock();  // lock order: draw lock, then queue lock
    u64 draw_acquired = pns();
    int draw_locked = 1;
    pthread_mutex_lock(&vk.lock);
    u64 q3 = pns(), q4 = q3, presented = 0;
    int rc = -1;
    if (r == VK_ERROR_OUT_OF_DATE_KHR) { make_swapchain(); goto out; }
    if (r && r != VK_SUBOPTIMAL_KHR) { d1_log("[vk] acquire failed: %d", r); goto out; }
    vkResetFences(vk.dev, 1, &vk.fence[f]);
    VkCommandBuffer cb = vk.cb[f];
    vkResetCommandBuffer(cb, 0);
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    vkBeginCommandBuffer(cb, &bi);
    sync_memory_cb(cb);
    VkImage sc = vk.sc_img[idx];
    VkPipelineStageFlags2 sc_wr_stage = VK_PIPELINE_STAGE_2_CLEAR_BIT;
    VkBuffer gb = VK_NULL_HANDLE;
    u64 goff = 0;
    int shown = 0;
    VkImage drawn = VK_NULL_HANDLE;
    VkImageView drawn_view = VK_NULL_HANDLE;
    u32 dw_, dh_;
    static int vk_test = -1;
    if (vk_test < 0) vk_test = getenv("D1_VK_TEST") != NULL;
    if (addr && !vk_test && d1_draw_display_image(addr, &drawn, &drawn_view, &dw_, &dh_) == 0) {
        // the renderer drew this display buffer: transition its tracked layout before use
        w = dw_ < w || !w ? dw_ : w;
        h = dh_ < h || !h ? dh_ : h;
    } else drawn = VK_NULL_HANDLE;
    if (addr && w && h && (drawn || (ensure_disp(w, h) == 0 && d1_vk_guest_buffer(addr, (u64)pitch * h * 4, &gb, &goff) == 0))) {
        // keep the aspect ratio: letterbox into the window
        u32 W = vk.sc_extent.width, H = vk.sc_extent.height;
        u32 dw = W, dh = (u32)((u64)W * h / w);
        if (dh > H) { dh = H; dw = (u32)((u64)H * w / h); }
        s32 x0 = (s32)(W - dw) / 2, y0 = (s32)(H - dh) / 2;
        int letterbox = (x0 || y0 || dw != W || dh != H);
        float gamma = d1_video_gamma();
        int upscale = drawn && drawn_view && g_set.fsr && (dw > w || dh > h);
        VkImageView view = drawn ? drawn_view : vk.disp_view;
        int compute = view && (upscale || gamma != 1.0f);
        if (compute && (!fsr_init() || fsr_images(upscale ? dw : w, upscale ? dh : h, upscale))) {
            static int warned;
            if (!warned++) d1_log("[vk] display compute unavailable, falling back to plain blit");
            compute = 0;
        }
        VkImage src = drawn;
        VkImageLayout src_layout;
        VkImageMemoryBarrier2 barriers[2];
        u32 nbar = 0;
        if (drawn) {
            src_layout = d1_draw_transition_display(cb, addr, compute);
        } else {
            src = vk.disp;
            src_layout = compute ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            VkImageMemoryBarrier2 pre = img_bar2(src, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                                 vk.disp_read_stage, 0, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
            img_barriers2(cb, &pre, 1);
            VkBufferImageCopy c = {goff, pitch, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {w, h, 1}};
            vkCmdCopyBufferToImage(cb, gb, src, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
            vk.disp_read_stage = compute ? VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT : VK_PIPELINE_STAGE_2_BLIT_BIT;
            barriers[nbar++] = img_bar2(src, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, src_layout,
                                        VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, vk.disp_read_stage,
                                        compute ? VK_ACCESS_2_SHADER_SAMPLED_READ_BIT : VK_ACCESS_2_TRANSFER_READ_BIT);
            if (compute) {
                img_barriers2(cb, barriers, nbar);
                nbar = 0;
            }
        }
        int copy = compute && fsr.w == dw && fsr.h == dh && vk.sc_format == fsr.format;
        sc_wr_stage = copy ? VK_PIPELINE_STAGE_2_COPY_BIT : VK_PIPELINE_STAGE_2_BLIT_BIT;
        if (sample) {
            sampled_path = compute ? (upscale ? 3 : 2) : 1;
            vkCmdResetQueryPool(cb, vk.display_queries, 3 * f, 3);
            vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, vk.display_queries, 3 * f);
        }
        if (compute) {
            display_compute(cb, f, view, src_layout, w, h, upscale, gamma);
            if (sample) vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, vk.display_queries, 3 * f + 1);
            src = fsr.img[upscale];
            w = fsr.w;
            h = fsr.h;
            src_layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            fsr.last_read_stage[upscale] = sc_wr_stage;
            barriers[nbar++] = img_bar2(src, VK_IMAGE_LAYOUT_GENERAL, src_layout,
                                        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                                        sc_wr_stage, VK_ACCESS_2_TRANSFER_READ_BIT);
        }
        // Acquire at transfer, leaving display compute free to run ahead of the window.
        barriers[nbar++] = img_bar2(sc, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                    VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, 0,
                                    letterbox ? VK_PIPELINE_STAGE_2_CLEAR_BIT : sc_wr_stage, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        img_barriers2(cb, barriers, nbar);
        if (letterbox) {
            VkClearColorValue black = {{0, 0, 0, 1}};
            VkImageSubresourceRange rr = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdClearColorImage(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &rr);
            VkImageMemoryBarrier2 lb = img_bar2(sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                                VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                                sc_wr_stage, VK_ACCESS_2_TRANSFER_WRITE_BIT);
            img_barriers2(cb, &lb, 1);
        }
        if (copy) {
            VkImageCopy cp = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0},
                              {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {x0, y0, 0}, {dw, dh, 1}};
            vkCmdCopyImage(cb, src, src_layout, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
        } else {
            VkImageBlit bl = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{0, 0, 0}, {(s32)w, (s32)h, 1}},
                              {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{x0, y0, 0}, {x0 + (s32)dw, y0 + (s32)dh, 1}}};
            VkFilter flt = (dw == w && dh == h) ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
            vkCmdBlitImage(cb, src, src_layout, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, flt);
        }
        if (sample) vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, vk.display_queries, 3 * f + 1 + compute);
        shown = 1;
    } else {
        VkImageMemoryBarrier2 sc_b = img_bar2(sc, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                              VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, 0,
                                              VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        img_barriers2(cb, &sc_b, 1);
        VkClearColorValue c = {{0.02f, 0.02f, 0.03f, 1}};
        VkImageSubresourceRange rr = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &c, 1, &rr);
        sc_wr_stage = VK_PIPELINE_STAGE_2_CLEAR_BIT;
        if (addr) {
            static int warned;
            if (!warned++) d1_log("[vk] display buffer 0x%lx is outside imported guest memory", addr);
        }
    }
    if (ov_nc) {
        overlay_record(cb, f, sc, sc_wr_stage, ov_copy, ov_nc);
        sc_wr_stage = VK_PIPELINE_STAGE_2_COPY_BIT;
    }
    int drew_border = modal_border_record(cb, idx, sc, sc_wr_stage);
    if (drew_border) {
        VkImageMemoryBarrier2 to_pres = img_bar2(sc, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                                                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                                                 VK_PIPELINE_STAGE_2_NONE, 0);
        img_barriers2(cb, &to_pres, 1);
    } else {
        shot_record(cb, f, sc, sc_wr_stage);
        // Transition to PRESENT_SRC_KHR with dstStageMask = NONE so present never drains subsequent
        // graphics/compute work queued on vk.q for the next frame.
        VkImageMemoryBarrier2 pres_b = img_bar2(sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                                                sc_wr_stage, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                                VK_PIPELINE_STAGE_2_NONE, 0);
        img_barriers2(cb, &pres_b, 1);
    }
    vkEndCommandBuffer(cb);
    VkPipelineStageFlags ws = VK_PIPELINE_STAGE_TRANSFER_BIT;
    VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, NULL, 1, &vk.acquired[f], &ws, 1, &cb, 1, &vk.sc_done[idx]};
    r = vkQueueSubmit(vk.q, 1, &si, vk.fence[f]);
    if (r) { d1_log("[vk] submit failed: %d", r); goto out; }
    vk.pending_display[f] = sampled_path;
    // Release the draw lock before presenting so the GPU thread can resume recording immediately;
    // keep vk.lock around vkQueuePresentKHR as required by Vulkan queue host synchronization.
    d1_draw_unlock();
    draw_locked = 0;
    VkPresentInfoKHR pi = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, NULL, 1, &vk.sc_done[idx], 1, &vk.sc, &idx, NULL};
#if defined(VK_KHR_present_wait) && defined(VK_KHR_present_id)
    u64 pid = 0;
    VkPresentIdKHR pid_info = {VK_STRUCTURE_TYPE_PRESENT_ID_KHR, NULL, 1, &pid};
    if (vk.present_wait_ok) {
        pid = ++vk.present_id;
        pi.pNext = &pid_info;
    }
#endif
    q4 = pns();
    r = vkQueuePresentKHR(vk.q, &pi);
    u64 q5 = pns();
#if defined(VK_KHR_present_wait) && defined(VK_KHR_present_id)
    if (vk.present_wait_ok && (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR))
        vk.slot_present_id[f] = pid;
#endif
    if (addr && (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR)) presented = q5;
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) make_swapchain();
    else if (r) d1_log("[vk] present failed: %d", r);
    static int first;
    vk.shown |= shown;
    if (shown && !first++) d1_log("[vk] first display buffer shown (0x%lx, %ux%u)", addr, w, h);
    static int first_drawn;
    if (drawn && !first_drawn++) d1_log("[vk] first frame drawn by the renderer is on screen");
    rc = 0;
out:
    pthread_mutex_unlock(&vk.lock);
    if (draw_locked) d1_draw_unlock();
    pace.returned = presented && r == VK_SUCCESS && shown && drawn ? presented : 0;
    if (presented && work) {
        u64 pace_ns = ready - pace_start;
        pthread_mutex_lock(&pt_lock);
        pt.fence += q1 - q0;
        pt.acquire += acquired - acq_start;
        pt.overlay += q2 - acquired;
        pt.decisions[pace.result]++;
#ifdef __linux__
        if (pace.due) d1_ready_add(pt.readiness, &pace, work);
#endif
        pt.pace += pace_ns;
        if (pace_ns > pt.pace_max) pt.pace_max = pace_ns;
        pt.draw_lock += draw_acquired - q2;
        pt.queue_lock += q3 - draw_acquired;
        pt.record += q4 - q3;
        pt.present += presented - q4;
        pt.count++;
        pthread_mutex_unlock(&pt_lock);
        PresentSample s = {*work, q1 - q0, q2 - acq_start, q3 - q2, q4 - q3, presented - q4};
        s.draw_lock_ns = draw_acquired - q2;
        s.pace_ns = pace_ns;
        s.begin_ns = q0;
        if (!shown || !drawn) s.work.flip = (FlipTiming){0};  // black, test or fallback image
        d1_ui_frame_presented(presented, &s);
    }
    return rc;
}
