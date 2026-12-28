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
#include <stdatomic.h>
#include <sys/mman.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "gcn_translate.h"

#include "vk_int.h"
#include "d1mods.h"
#include "d1pacer.h"
#include "fsr.h"
#include "geo_slots.h"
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
    int srgb;
    VkPresentModeKHR present_mode;
    u64 next_acquire_rebuild;
    int acquire_stalled;  // the current stall is logged
    // per-frame
    VkCommandPool pool;
    VkCommandBuffer cb[2];
    VkFence fence[2];
    VkSemaphore acquired[2];
    int frame;
    // the display image (guest display buffer copied here, then scaled to the window)
    VkImage disp;
    VkDeviceMemory disp_mem;
    VkImageView disp_view;
    u32 disp_w, disp_h;
    // guest memory
    u64 import_align;
    struct Import { u64 va, len, dev; VkBuffer buf; VkDeviceMemory mem; int seen, bk, mirror; u64 bk_off; } imp[MAX_IMPORTS];
    int nimp;
    int shown;  // the first picture is on screen
    u64 imp_gen;
    u64 imported_bytes;
    VkBuffer table_buf;
    VkDeviceMemory table_mem;
    u64* table;  // mapped: the GPU page table (guest page -> device address offset)
    u64 table_dev;
    VkBuffer dummy_buf;  // what unmapped pages read: zeros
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
        static unsigned n_;                                                      \
        if (r_) { if (n_++ < 8) d1_log("[vk] %s failed: %d%s", #x, r_, n_ == 8 ? " (not said again)" : ""); return -1; } \
    } while (0)

// A card that stopped, or a submit that failed, can't be recovered from and the picture would only freeze.
// No exit summaries: they take renderer locks the calling thread may hold.
void d1_gpu_gone(const char* what, int vk_result) {
    static atomic_flag once = ATOMIC_FLAG_INIT;
    if (atomic_flag_test_and_set(&once)) for (;;) sleep(1);  // the first caller's box is up; it ends the process
    d1_log("[vk] the graphics card stopped responding (%s, VkResult %d): closing", what, vk_result);
    d1_input_rumble_stop();
    d1_error_box("The graphics card stopped responding. Your progress is kept on the server. Start the game again; "
                 "if it keeps happening, update the graphics driver and send a bug report from the launcher.");
    d1_end_process(1);
}

static u32 find_mem(u32 bits, VkMemoryPropertyFlags want) {
    for (u32 i = 0; i < vk.mp.memoryTypeCount; i++)
        if ((bits & (1u << i)) && (vk.mp.memoryTypes[i].propertyFlags & want) == want) return i;
    return ~0u;
}

// Memory of the GPU's own that the CPU can write (the PCI window: 256 MB, or all of it with resizable BAR). Shaders
// read it without crossing the bus. The CPU must never read it: that is uncached and very slow. ~0u: none, or
// D1_GPU_WINDOW=0.
u32 d1vk_find_window(u32 bits) {
    const char* e = getenv("D1_GPU_WINDOW");
    if (e && *e == '0') return ~0u;
    return find_mem(bits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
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
    u32 n = caps.minImageCount + 1;
    if (caps.maxImageCount && n > caps.maxImageCount) n = caps.maxImageCount;
    if (n > 8) n = 8;
    VkSwapchainKHR old = vk.sc;
    VkSwapchainCreateInfoKHR ci = {
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR, .surface = vk.surface, .minImageCount = n,
        .imageFormat = vk.sc_format, .imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR, .imageExtent = ext,
        .imageArrayLayers = 1, .imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
            (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT),  // F12 can ask for the picture at any time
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
            if (vk.sc_view[i]) {
                vkDestroyImageView(vk.dev, vk.sc_view[i], NULL);
                vk.sc_view[i] = VK_NULL_HANDLE;
            }
        }
        vkDestroySwapchainKHR(vk.dev, old, NULL);
    }
    if (created != VK_SUCCESS) {
        d1_log("[vk] swapchain creation failed: %d", created);
        return -1;
    }
    vk.sc_extent = ext;
    d1_log("[vk] swapchain %ux%u", ext.width, ext.height);
    vk.sc_n = 8;
    if (vkGetSwapchainImagesKHR(vk.dev, next, &vk.sc_n, vk.sc_img) < 0) {
        vkDestroySwapchainKHR(vk.dev, next, NULL);
        return -1;
    }
    for (u32 i = 0; i < vk.sc_n; i++) {
        if (vk.sc_done[i]) {
            vkDestroySemaphore(vk.dev, vk.sc_done[i], NULL);
            vk.sc_done[i] = VK_NULL_HANDLE;
        }
        VkSemaphoreCreateInfo si = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkResult sr = vkCreateSemaphore(vk.dev, &si, NULL, &vk.sc_done[i]);
        if (sr != VK_SUCCESS) {
            d1_log("[vk] swapchain semaphore creation failed: %d", sr);
            vkDestroySwapchainKHR(vk.dev, next, NULL);
            return -1;
        }
    }
    vk.sc = next;
    return 0;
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
static u64 g_bk_bytes, g_bk_fails;
static pthread_mutex_t g_bk_m = PTHREAD_MUTEX_INITIALIZER;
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
    VkExportMemoryAllocateInfo ex = {VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO, NULL, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
    VkMemoryAllocateFlagsInfo af = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, &ex, VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, 0};
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &af, len, g_bk_type};
    VkDeviceMemory mem;
    VkResult r = vkAllocateMemory(vk.dev, &ai, NULL, &mem);
    if (r) {
        if (g_bk_fails++ < 4) d1_log("[vk] driver memory for a %lu MiB direct map failed (%d): it stays shared the old way", len >> 20, r);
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
        if (g_bk_fails++ < 4) d1_log("[vk] mapping driver memory at 0x%lx failed (%d, errno %d): that map stays shared the old way", va, r, err);
        vkFreeMemory(vk.dev, mem, NULL);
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
        g_bk[g_nbk++] = (typeof(g_bk[0])){va, len, mem, id};
        g_bk_bytes += len;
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
// after max_id was read): freed once the GPU is idle. Returns how many.
static u64 g_bk_due;  // when the next unused backing may go (0: none waits)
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

// ------------------------------------------------------------------------------------------
// Geometry cache: pages that draws read their vertices from are copied into the GPU's own memory
// and the page table pointed there, so they are not fetched across PCIe by every draw. CPU
// writes (the game's, and the OS's: ReadFile) are found with Windows' write watch before the
// batch that could see them is submitted: nothing is write-protected and nothing faults. GPU and
// command-processor writes and unmapping say so themselves (d1_geo_drop, d1_geo_unmap).
// A page dropped goes back to system memory, which is always current.
enum { GS_FREE, GS_QUEUED, GS_COPYING, GS_RESIDENT };
enum { GD_CPU, GD_GPU, GD_UNMAP, GD_EVICT, GD_MOVE, GD_WHY };
#define GEO_PAGE D1_GPU_PAGE
#define GEO_COPY_PER_FRAME ((32u << 20) >> D1_GPU_PAGE_SHIFT)
#define GEO_BACKOFF 120u   // frames before a written page is a candidate again; doubles each time it is written soon after
#define GEO_QUIET (8 * GEO_BACKOFF)  // frames without a write that make the next one a first one again: another area was loaded there
#define GEO_GAP 32         // untracked pages a write-watch query runs over rather than making two
#define GEO_MOVE_RANGES 16  // per frame: index ranges copied again so that their slots are neighbours
static struct {
    int on;
    pthread_mutex_t m;  // a leaf lock: nothing else is taken while it is held
    VkBuffer buf;
    VkDeviceMemory mem;
    u64 dev;
    u32 n, nqueued, ncopying, nres, hand;
    struct GSlot { u32 page, used, state; u64 tl; } * slot;  // tl: copy done at / free for reuse at
    GeoSlots free;                // the slots without a page
    u64 *queued, *copying;        // one bit per slot in that state: found without reading them all
    u32 *of, *seen, *until;       // per guest page: slot + 1, first frame seen + 1, back-off end
    u8* level;                    // per guest page: times written in a row
    u8* moved;                    // per guest page: times copied again to lie next to its neighbours
    u64 tracked[D1_GPU_PAGES / 64];  // pages copying or resident: what the write watch is asked about
    u64 done, cur_tl, epoch, frame;
    u64 gen;  // bumped when a page's table entry changes
    u32 frame_copies, frame_moves;
    u64 copied, hits, misses, index_hits, drops[GD_WHY], polls, poll_ns, waiting, scattered;
} geo = {.m = PTHREAD_MUTEX_INITIALIZER};
static u64* g_table_last;  // what the page table holds for each page without this cache
#ifdef _WIN32
static int geo_watch_reset(u64 a, u64 len) { return d1w_watch_reset(a, len); }
static void geo_watch(u64 a, u64 len, void (*fn)(u64, void*), void* arg) { d1w_written(a, len, fn, arg); }
#else
static int geo_watch_reset(u64 a, u64 len) { (void)a; (void)len; return -1; }
static void geo_watch(u64 a, u64 len, void (*fn)(u64, void*), void* arg) { (void)a; (void)len; (void)fn; (void)arg; }
#endif
static u64 geo_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (u64)t.tv_sec * 1000000000ull + t.tv_nsec; }

static void geo_free_slot(u32 s, u64 tl) {
    geo.slot[s].state = GS_FREE;
    geo_slots_free(&geo.free, s, tl);
}
static void geo_bit(u64* bits, u32 s, int on) {
    if (on) bits[s >> 6] |= 1ull << (s & 63);
    else bits[s >> 6] &= ~(1ull << (s & 63));
}
// geo.m held: the page's slot s, claimed, is to be filled at the end of the batch
static void geo_queue(u32 p, u32 s, u32 frame) {
    geo.slot[s] = (struct GSlot){p, frame, GS_QUEUED, 0};
    geo.of[p] = s + 1;
    geo_bit(geo.queued, s, 1);
    geo.nqueued++;
    geo.frame_copies++;
}
// geo.m held, the page has a slot
static void geo_drop_page(u32 p, int why) {
    u32 s = geo.of[p] - 1;
    struct GSlot* g = &geo.slot[s];
    if (g->state == GS_RESIDENT) {
        __atomic_store_n(&vk.table[p], g_table_last[p], __ATOMIC_RELAXED);
        geo.nres--;
    } else if (g->state == GS_QUEUED) {
        geo_bit(geo.queued, s, 0);
        geo.nqueued--;
    } else {
        geo_bit(geo.copying, s, 0);
        geo.ncopying--;
    }
    geo.tracked[p >> 6] &= ~(1ull << (p & 63));
    geo.of[p] = 0;
    __atomic_add_fetch(&geo.gen, 1, __ATOMIC_RELEASE);
    geo.drops[why]++;
    if (why != GD_MOVE) geo.moved[p] = 0;  // what is there next may be moved again
    if (why == GD_CPU || why == GD_GPU) {
        if ((u32)geo.frame > geo.until[p] + GEO_QUIET) geo.level[p] = 0;
        if (geo.level[p] < 5) geo.level[p]++;  // at most 1,920 frames: what is there next may be a mesh
        geo.until[p] = (u32)geo.frame + (GEO_BACKOFF << (geo.level[p] - 1));
    }
    geo.seen[p] = 0;
    // batches up to the one being recorded may still read the slot
    geo_free_slot(s, geo.cur_tl);
}
// ------------------------------------------------------------------------------------------
// The mirror, for PCs with little memory. Windows shares at most half of the RAM with the GPU: with 8 GB, the game's
// 3.4 GB do not fit next to everything else, and AMD's driver refuses the rest and then crashes. There the largest map
// (the 2 GB the levels stream into) is not shared but has a buffer in the GPU's own memory. The pages a batch reads are
// copied there from the CPU right before it, and again once the CPU has written them (the write watch above). The GPU
// never writes this map: d1_vk_guest_buffer refuses it, so labels and copies into it go through the CPU.
enum { MP_NONE, MP_QUEUED, MP_ONCE, MP_VALID };  // once: queued, but the CPU is about to write it unseen by the watch
#define MIRROR_MIN (1ull << 30)
#define MIRROR_STAGE (4u << 20)  // per batch slot
#define MIRROR_READ (64ull << 20)  // the most one buffer brings along, as in the geometry cache
#define MIRROR_PAGES (MIRROR_STAGE / GEO_PAGE)
static struct {
    u64 va, len, dev;
    VkBuffer buf, sbuf;
    VkDeviceMemory mem, smem;
    u8 *st, *smap;
    u64* used;   // per page: the batch that named it last
    u32* queue;  // pages; one no longer queued is passed over
    u32 n, nqueue, nvalid;
    VkCommandPool pool;
    VkCommandBuffer cb[D1VK_SLOTS];
    VkFence fence;
    u64 copied, waits;
} mir;  // under geo.m
int d1vk_mirrored(u64 addr) { return addr - mir.va < mir.len; }
static u32 mir_page(u64 p) { return (u32)(p - (mir.va >> D1_GPU_PAGE_SHIFT)); }
static void mir_forget(u32 i, int st) {
    u64 p = (mir.va >> D1_GPU_PAGE_SHIFT) + i;
    if (mir.st[i] == MP_VALID) { mir.nvalid--; geo.tracked[p >> 6] &= ~(1ull << (p & 63)); }
    mir.st[i] = st;
}
static void mir_queue(u32 i) {
    if (mir.nqueue == 2 * mir.n) return;  // stays MP_NONE: queued by the next draw that names it
    mir_forget(i, MP_QUEUED);
    mir.queue[mir.nqueue++] = i;
}
static void mir_use(u64 addr, u64 len) {
    if (!d1vk_mirrored(addr)) return;  // given back meanwhile
    u64 end = mir.va + mir.len;
    if (len > end - addr) len = end - addr;
    if (len > MIRROR_READ) {
        static u32 said;
        if (said++ < 4) d1_log("[mirror] a draw names %llu MB at once: only the first %llu MB are copied", (unsigned long long)(len >> 20), MIRROR_READ >> 20);
        len = MIRROR_READ;
    }
    if (!len) return;
    for (u32 i = mir_page(addr >> D1_GPU_PAGE_SHIFT), e = mir_page((addr + len - 1) >> D1_GPU_PAGE_SHIFT); i <= e; i++) {
        mir.used[i] = geo.cur_tl;
        if (mir.st[i] == MP_NONE) mir_queue(i);
    }
}
// the CPU wrote a page the batch being recorded may already read, or one it doesn't
static void mir_written(u32 i) {
    if (mir.st[i] != MP_VALID) return;
    if (mir.used[i] == geo.cur_tl) mir_queue(i);
    else mir_forget(i, MP_NONE);
}
static void mir_drop(u64 p, int why) {
    u32 i = mir_page(p);
    // the batch being recorded reads the page: the CPU may have written it since the last look
    if (why != GD_UNMAP && mir.st[i] == MP_VALID && mir.used[i] == geo.cur_tl) mir_queue(i);
    if (why != GD_UNMAP && (mir.st[i] == MP_QUEUED || mir.st[i] == MP_ONCE)) mir.st[i] = MP_ONCE;
    else mir_forget(i, MP_NONE);
}
// an index buffer in the mirror: where to bind it
int d1vk_mirror_index(u64 addr, u64 len, VkBuffer* buf, u64* off) {
    if (!d1vk_mirrored(addr) || len > mir.va + mir.len - addr) return 0;
    pthread_mutex_lock(&geo.m);
    mir_use(addr, len);
    pthread_mutex_unlock(&geo.m);
    *buf = mir.buf;
    *off = addr - mir.va;
    return 1;
}
// Up to one slot's staging memory of queued pages. Returns how many.
static u32 mir_stage(u32 slot, VkBufferCopy* c, u32* nc) {
    u32 n = 0;
    u64 so = (u64)slot * MIRROR_STAGE;
    *nc = 0;
    pthread_mutex_lock(&geo.m);
    while (mir.nqueue && n < MIRROR_PAGES) {
        u32 i = mir.queue[--mir.nqueue];
        if (mir.st[i] != MP_QUEUED && mir.st[i] != MP_ONCE) continue;
        u64 o = (u64)i * GEO_PAGE, p = (mir.va >> D1_GPU_PAGE_SHIFT) + i;
        if (!d1_mem_valid(mir.va + o, GEO_PAGE)) { mir.st[i] = MP_NONE; continue; }  // unmapped, the import list not yet read again
        int watched = !geo_watch_reset(mir.va + o, GEO_PAGE);  // before the copy: a write from here on is seen
        memcpy(mir.smap + so + (u64)n * GEO_PAGE, (void*)(mir.va + o), GEO_PAGE);
        if (mir.st[i] == MP_ONCE || !watched) mir.st[i] = MP_NONE;
        else { mir.st[i] = MP_VALID; mir.nvalid++; geo.tracked[p >> 6] |= 1ull << (p & 63); }
        c[(*nc)++] = (VkBufferCopy){so + (u64)n++ * GEO_PAGE, o, GEO_PAGE};
    }
    pthread_mutex_unlock(&geo.m);
    mir.copied += (u64)n * GEO_PAGE;
    return n;
}
// The pages the batch about to be submitted reads and the mirror lacks: a command buffer to submit right before it, or
// NULL. The slot's last batch has finished. More than its staging memory holds is sent ahead and waited for.
VkCommandBuffer d1vk_mirror_record(u32 slot) {
    static VkBufferCopy c[MIRROR_PAGES];
    u32 nc;
    if (!mir.nqueue || !mir_stage(slot, c, &nc)) return NULL;
    VkCommandBuffer cb = mir.cb[slot];
    for (;;) {
        VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, NULL};
        vkBeginCommandBuffer(cb, &bi);
        // batches before this one still read what is there
        VkMemoryBarrier b = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, 0, VK_ACCESS_TRANSFER_WRITE_BIT};
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &b, 0, NULL, 0, NULL);
        vkCmdCopyBuffer(cb, mir.sbuf, mir.buf, nc, c);
        b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &b, 0, NULL, 0, NULL);
        vkEndCommandBuffer(cb);
        if (!mir.nqueue) return cb;
        VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, NULL, 0, NULL, NULL, 1, &cb, 0, NULL};
        pthread_mutex_lock(&vk.lock);
        VkResult r = vkQueueSubmit(vk.q, 1, &si, mir.fence);
        pthread_mutex_unlock(&vk.lock);
        if (r || vkWaitForFences(vk.dev, 1, &mir.fence, VK_TRUE, UINT64_MAX)) return NULL;  // the device is gone: the batch says so
        vkResetFences(vk.dev, 1, &mir.fence);
        mir.waits++;
        if (!mir_stage(slot, c, &nc)) return NULL;
    }
}
static int mir_on(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("D1_GPU_MIRROR");
        u64 vram = 0;
        for (u32 i = 0; i < vk.mp.memoryHeapCount; i++)
            if ((vk.mp.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) && vk.mp.memoryHeaps[i].size > vram) vram = vk.mp.memoryHeaps[i].size;
        on = e ? strcmp(e, "0") != 0 : 0;
#ifdef _WIN32
        if (!e) on = d1w_ram() < 12ull << 30 && vram > 5ull << 30;
#endif
        on = on && vk.timeline && !getenv("D1_SYNC_IRQ");  // filled as a batch with a timeline value is submitted
    }
    return on;
}
// GPU memory to leave for it; the map comes after the budgets are made
u64 d1vk_mirror_size(void) { return mir.len ? mir.len : mir_on() ? 2ull << 30 : 0; }
static VkBuffer mir_buffer(u64 len, VkBufferUsageFlags use, VkMemoryPropertyFlags want, VkDeviceMemory* mem) {
    VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, len, use, VK_SHARING_MODE_EXCLUSIVE};
    VkBuffer b;
    if (vkCreateBuffer(vk.dev, &bi, NULL, &b)) return VK_NULL_HANDLE;
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(vk.dev, b, &mr);
    VkMemoryAllocateFlagsInfo af = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, NULL, VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, 0};
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, use & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT ? &af : NULL, mr.size,
                               find_mem(mr.memoryTypeBits, want)};
    if (ai.memoryTypeIndex != ~0u && !vkAllocateMemory(vk.dev, &ai, NULL, mem)) {
        if (!vkBindBufferMemory(vk.dev, b, *mem, 0)) return b;
        vkFreeMemory(vk.dev, *mem, NULL);
    }
    *mem = VK_NULL_HANDLE;
    vkDestroyBuffer(vk.dev, b, NULL);
    return VK_NULL_HANDLE;
}
// Take over [va, va + len). 0, or -1: it is shared like the other maps then.
static int mir_open(u64 va, u64 len) {
    if (!mir.sbuf) {  // kept for good once made
        mir.sbuf = mir_buffer((u64)MIRROR_STAGE * D1VK_SLOTS, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &mir.smem);
        VkCommandPoolCreateInfo pi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, vk.qfam};
        VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, NULL, 0};
        VkCommandBufferAllocateInfo ci = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, VK_NULL_HANDLE, VK_COMMAND_BUFFER_LEVEL_PRIMARY, D1VK_SLOTS};
        if (!mir.sbuf || vkMapMemory(vk.dev, mir.smem, 0, VK_WHOLE_SIZE, 0, (void**)&mir.smap) || vkCreateFence(vk.dev, &fi, NULL, &mir.fence) ||
            vkCreateCommandPool(vk.dev, &pi, NULL, &mir.pool) || (ci.commandPool = mir.pool, vkAllocateCommandBuffers(vk.dev, &ci, mir.cb))) return -1;
    }
    if (!mir.pool) return -1;
    u32 n = (u32)(len / GEO_PAGE);
    u8* st = calloc(n, 1);
    u64* used = calloc(n, sizeof *used);
    u32* queue = calloc(2 * (size_t)n, sizeof *queue);
    VkDeviceMemory mem = VK_NULL_HANDLE;
    VkBuffer b = st && used && queue ? mir_buffer(len, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                                                  VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &mem) : VK_NULL_HANDLE;
    if (!b) {
        free(st); free(used); free(queue);
        d1_log("[vk] no %llu MB of GPU memory for a copy of the game's largest map: shared instead", (unsigned long long)(len >> 20));
        return -1;
    }
    VkBufferDeviceAddressInfo da = {VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, NULL, b};
    pthread_mutex_lock(&geo.m);
    free(mir.st); free(mir.used); free(mir.queue);
    mir.st = st; mir.used = used; mir.queue = queue;
    mir.n = n; mir.nqueue = mir.nvalid = 0;
    mir.buf = b; mir.mem = mem; mir.dev = vkGetBufferDeviceAddress(vk.dev, &da);
    mir.va = va; mir.len = len;
    pthread_mutex_unlock(&geo.m);
    d1_log("[vk] the game's largest map (%llu MB) is kept in the GPU's own memory: less shared memory for PCs with little RAM (D1_GPU_MIRROR=0: share it)",
           (unsigned long long)(len >> 20));
    return 0;
}
static void mir_close(void) {  // its buffer lives on in g_dead for the batches that name it
    pthread_mutex_lock(&geo.m);
    for (u32 i = 0; i < mir.n; i++) mir_forget(i, MP_NONE);
    mir.len = 0;
    mir.nqueue = 0;
    pthread_mutex_unlock(&geo.m);
}
static void geo_drop_range(u64 addr, u64 len, int why) {
    if ((!geo.on && !mir.len) || !len || addr >= D1_GPU_VA_LIMIT) return;
    if (len > D1_GPU_VA_LIMIT - addr) len = D1_GPU_VA_LIMIT - addr;
    pthread_mutex_lock(&geo.m);
    for (u64 p = addr >> D1_GPU_PAGE_SHIFT; p <= (addr + len - 1) >> D1_GPU_PAGE_SHIFT; p++) {
        if (d1vk_mirrored(p << D1_GPU_PAGE_SHIFT)) { mir_drop(p, why); continue; }
        if (!geo.on) continue;
        if (geo.of[p]) geo_drop_page((u32)p, why);
        if (why == GD_UNMAP) { geo.seen[p] = 0; geo.until[p] = 0; geo.level[p] = 0; }
    }
    pthread_mutex_unlock(&geo.m);
}
void d1_geo_drop(u64 addr, u64 len) { geo_drop_range(addr, len, GD_GPU); }
void d1_geo_unmap(u64 addr, u64 len) { geo_drop_range(addr, len, GD_UNMAP); }

static void geo_query(void);
// A draw reads [addr, addr + len). A page seen in two frames is queued for a copy.
void d1vk_geo_use(u64 addr, u64 len) {
    if (d1vk_mirrored(addr)) {
        pthread_mutex_lock(&geo.m);
        mir_use(addr, len);
        pthread_mutex_unlock(&geo.m);
        return;
    }
    if (!geo.on || !len || len > (64u << 20) || !addr || addr >= D1_GPU_VA_LIMIT - len) return;
    u32 frame = (u32)d1_flip_count() + 1;
    pthread_mutex_lock(&geo.m);
    if (frame != geo.frame) { geo.frame = frame; geo.frame_copies = geo.frame_moves = 0; }
    for (u64 first = addr >> D1_GPU_PAGE_SHIFT, last = (addr + len - 1) >> D1_GPU_PAGE_SHIFT, p = first; p <= last; p++) {
        if (geo.of[p]) {
            struct GSlot* g = &geo.slot[geo.of[p] - 1];
            g->used = frame;
            if (g->state == GS_RESIDENT) geo.hits++;
            continue;
        }
        geo.misses++;
        if (geo.until[p] > frame) { geo.waiting++; continue; }
        if (!geo.seen[p]) geo.seen[p] = frame;
        if (geo.seen[p] == frame || geo.frame_copies >= GEO_COPY_PER_FRAME) continue;
        geo_slots_release(&geo.free, geo.done);
        if (!geo.free.nready) continue;
        VkBuffer b;
        u64 off;
        if (d1_vk_guest_buffer(p << D1_GPU_PAGE_SHIFT, GEO_PAGE, &b, &off)) { geo.until[p] = frame + GEO_BACKOFF; continue; }
        // of[] is the slot + 1: the one after the previous page's
        u32 next = p > first && geo.of[p - 1] ? geo.of[p - 1] : ~0u;
        geo_queue((u32)p, (u32)geo_slots_take(&geo.free, next, (u32)(last - p + 1)), frame);
    }
    pthread_mutex_unlock(&geo.m);
}

// The index buffers found in the cache lately, so the same mesh drawn again (shadow cascades, the next frames) costs
// no lock or page walk. An entry lasts until a page leaves the cache, and is looked up afresh every 16 frames so its
// pages still count as used. Only the recording thread (one draw at a time) touches this.
static struct { u64 addr, len, gen, off; u32 age; } g_idx[4096];
#define IDX_SLOT(a) ((u32)(((a) * 0x9E3779B97F4A7C15ull) >> 52))
int d1vk_geo_index_again(u64 addr, u64 len, VkBuffer* buf, u64* off) {
    u32 i = IDX_SLOT(addr);
    // a submission newer than the last look for CPU writes: the slow way, which looks
    if (g_idx[i].addr != addr || g_idx[i].len != len || g_idx[i].gen != __atomic_load_n(&geo.gen, __ATOMIC_ACQUIRE) ||
        g_idx[i].age != (u32)(d1_flip_count() >> 4) || d1_gpu_work_current() > geo.epoch || !addr)
        return 0;
    *buf = geo.buf;
    *off = g_idx[i].off;
    geo.index_hits++;
    return 1;
}

// Index data is bound as a buffer while recording, not found through the page table when the batch runs, so the CPU
// writes behind a new submission are looked for here first. Sets buf and off to the GPU memory copy when every page
// is resident, in neighbouring slots; otherwise leaves them, and copies resident pages that lie apart again into a run.
// D1_GEO_INDEX=0: indices stay in system memory.
void d1vk_geo_index(u64 addr, u64 len, VkBuffer* buf, u64* off) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("D1_GEO_INDEX"); on = !e || strcmp(e, "0"); }
    if (!geo.on || !on || !len || len > (64u << 20) || !addr || addr >= D1_GPU_VA_LIMIT - len) return;
    d1vk_geo_use(addr, len);
    u64 first = addr >> D1_GPU_PAGE_SHIFT, last = (addr + len - 1) >> D1_GPU_PAGE_SHIFT;
    pthread_mutex_lock(&geo.m);
    // only writes made before the submission being executed was queued matter to its draws
    if (d1_gpu_work_current() > geo.epoch) {
        u64 epoch = d1_gpu_work_count();  // read first: writes before these are visible to the query
        if (geo.nres + geo.ncopying + mir.nvalid) geo_query();
        geo.epoch = epoch;
    }
    u32 s = geo.of[first];
    int ok = 1, in = 1;
    for (u64 p = first; in && p <= last; p++) {
        in = geo.of[p] && geo.slot[geo.of[p] - 1].state == GS_RESIDENT;
        ok &= in && geo.of[p] == s + (u32)(p - first);
    }
    geo.scattered += in && !ok;
    u32 pages = (u32)(last - first + 1);
    if (in && !ok && geo.frame_moves < GEO_MOVE_RANGES && pages <= GEO_COPY_PER_FRAME - geo.frame_copies) {
        geo_slots_release(&geo.free, geo.done);
        int64_t to = geo_slots_move(&geo.free, geo.moved + first, pages);  // claimed first: without a run all stays
        if (to >= 0) {
            geo.frame_moves++;
            for (u32 i = 0; i < pages; i++) {
                geo_drop_page((u32)first + i, GD_MOVE);
                geo_queue((u32)first + i, (u32)to + i, geo.frame);
            }
        }
    }
    if (ok) {
        *buf = geo.buf;
        *off = (u64)(s - 1) * GEO_PAGE + (addr & (GEO_PAGE - 1));
        geo.index_hits++;
        u32 i = IDX_SLOT(addr);
        g_idx[i].addr = addr; g_idx[i].len = len; g_idx[i].off = *off;
        g_idx[i].gen = geo.gen; g_idx[i].age = (u32)(d1_flip_count() >> 4);
    }
    pthread_mutex_unlock(&geo.m);
}

// The end of batch tl, outside any render pass: copy the queued pages. The write watch is reset
// before the copy is recorded, so a write from here on is seen. Returns how many.
u32 d1vk_geo_record(VkCommandBuffer cb, u64 tl) {
    if (!geo.on || !geo.nqueued) return 0;
    pthread_mutex_lock(&geo.m);
    u32 n = 0;
    VkBuffer from = VK_NULL_HANDLE;
    VkBufferCopy c = {0, 0, 0};
    for (u32 w = 0; w < GEO_WORDS(geo.n) && geo.nqueued; w++) for (u64 bits = geo.queued[w]; bits; bits &= bits - 1) {
        u32 s = w * 64 + __builtin_ctzll(bits);
        struct GSlot* g = &geo.slot[s];
        u64 a = (u64)g->page << D1_GPU_PAGE_SHIFT;
        VkBuffer b;
        u64 off;
        if (d1_vk_guest_buffer(a, GEO_PAGE, &b, &off)) { geo_drop_page(g->page, GD_UNMAP); continue; }
        if (geo_watch_reset(a, GEO_PAGE)) { geo_drop_page(g->page, GD_CPU); continue; }  // not watched: back off
        if (!n) {  // the copies read what this batch wrote
            VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT};
            vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
        }
        g->state = GS_COPYING;
        g->tl = tl;
        geo.tracked[g->page >> 6] |= 1ull << (g->page & 63);
        geo_bit(geo.queued, s, 0);
        geo_bit(geo.copying, s, 1);
        geo.nqueued--;
        geo.ncopying++;
        geo.copied += GEO_PAGE;
        n++;
        if (b == from && off == c.srcOffset + c.size && s * GEO_PAGE == c.dstOffset + c.size) { c.size += GEO_PAGE; continue; }
        if (c.size) vkCmdCopyBuffer(cb, from, geo.buf, 1, &c);
        from = b;
        c = (VkBufferCopy){off, s * GEO_PAGE, GEO_PAGE};
    }
    if (c.size) vkCmdCopyBuffer(cb, from, geo.buf, 1, &c);
    pthread_mutex_unlock(&geo.m);
    return n;
}

static void geo_written(u64 addr, void* arg) {
    (void)arg;
    u64 p = addr >> D1_GPU_PAGE_SHIFT;
    if (d1vk_mirrored(addr)) mir_written(mir_page(p));
    else if (geo.on && p < D1_GPU_PAGES && geo.of[p] && geo.slot[geo.of[p] - 1].state != GS_QUEUED) geo_drop_page((u32)p, GD_CPU);
}
// Ask about every tracked page, neighbours together.
static void geo_poll(void) {
    u64 first = 0, last = 0;  // the run so far, pages; page 0 is never guest memory
    for (u32 w = 0; w < D1_GPU_PAGES / 64; w++) {
        for (u64 bits = geo.tracked[w]; bits; bits &= bits - 1) {
            u64 p = (u64)w * 64 + __builtin_ctzll(bits);
            if (first && p - last > GEO_GAP) {
                geo_watch(first << D1_GPU_PAGE_SHIFT, (last - first + 1) << D1_GPU_PAGE_SHIFT, geo_written, NULL);
                first = 0;
            }
            if (!first) first = p;
            last = p;
        }
    }
    if (first) geo_watch(first << D1_GPU_PAGE_SHIFT, (last - first + 1) << D1_GPU_PAGE_SHIFT, geo_written, NULL);
}

static void geo_query(void) {
    u64 t0 = geo_ns();
    geo_poll();
    geo.poll_ns += geo_ns() - t0;
    geo.polls++;
}

// Batch tl is about to be submitted and the batches up to `done` have finished: drop what the
// CPU wrote, then point the table at the copies that have arrived.
void d1vk_geo_submit(u64 done, u64 tl) {
    if (!geo.on && !mir.len) return;
    // A CPU write matters to a draw only once the game has submitted it, so ask again only when
    // there are new submissions (read first: writes before them are visible to the query).
    u64 epoch = d1_gpu_work_count();
    pthread_mutex_lock(&geo.m);
    geo.done = done;
    geo.cur_tl = tl;  // a slot dropped now may be read by this batch
    if (epoch != geo.epoch && geo.nres + geo.ncopying + mir.nvalid) geo_query();
    geo.epoch = epoch;
    for (u32 w = 0; w < GEO_WORDS(geo.n) && geo.ncopying; w++) for (u64 bits = geo.copying[w]; bits; bits &= bits - 1) {
        u32 s = w * 64 + __builtin_ctzll(bits);
        struct GSlot* g = &geo.slot[s];
        if (g->tl > done) continue;
        g->state = GS_RESIDENT;
        geo_bit(geo.copying, s, 0);
        geo.ncopying--;
        geo.nres++;
        __atomic_store_n(&vk.table[g->page], geo.dev + s * GEO_PAGE - ((u64)g->page << D1_GPU_PAGE_SHIFT), __ATOMIC_RELAXED);
    }
    // nearly full: a clock hand frees pages no draw has named for a while
    for (u32 i = 0; i < 4096 && geo.free.nfree < geo.n / 16; i++) {
        struct GSlot* g = &geo.slot[geo.hand];
        geo.hand = (geo.hand + 1) % geo.n;
        if (g->state == GS_RESIDENT && (u32)geo.frame - g->used > 60) geo_drop_page(g->page, GD_EVICT);
    }
    geo.cur_tl = tl + 1;
    pthread_mutex_unlock(&geo.m);
}

void d1vk_geo_stats(double secs) {
    if (mir.len && secs > 0) {
        d1_log("[mirror] %llu of %llu MB in use, %.1f MB/s copied, %.1f waits per s for more staging memory",
               (unsigned long long)mir.nvalid * GEO_PAGE >> 20, (unsigned long long)(mir.len >> 20), mir.copied / secs / 1048576.0, mir.waits / secs);
        mir.copied = mir.waits = 0;
    }
    if (!geo.on || secs <= 0) return;
    pthread_mutex_lock(&geo.m);
    u64 seen = geo.hits + geo.misses;
    d1_log("[geo] %.0f index buffers per s bound from the copy, %.0f not because their pages lie apart (%.0f pages per s copied again for that); "
           "%.0f%% of page lookups wait after a write",
           geo.index_hits / secs, geo.scattered / secs, geo.drops[GD_MOVE] / secs, seen ? 100.0 * geo.waiting / seen : 0.0);
    d1_log("[geo] %llu of %llu MB resident, %.1f MB/s copied, %.0f%% of page lookups hit; dropped per s: %.0f written by the CPU, "
           "%.0f by the GPU or command processor, %.0f unmapped, %.0f evicted; write watch asked %.0f times per s, %.2f ms each",
           (unsigned long long)(geo.nres * GEO_PAGE >> 20), (unsigned long long)(geo.n * GEO_PAGE >> 20), geo.copied / secs / 1048576.0,
           seen ? 100.0 * geo.hits / seen : 0.0, geo.drops[GD_CPU] / secs, geo.drops[GD_GPU] / secs, geo.drops[GD_UNMAP] / secs,
           geo.drops[GD_EVICT] / secs, geo.polls / secs, geo.polls ? geo.poll_ns / 1e6 / geo.polls : 0.0);
    geo.copied = geo.hits = geo.misses = geo.index_hits = geo.polls = geo.poll_ns = geo.waiting = geo.scattered = 0;
    memset(geo.drops, 0, sizeof geo.drops);
    pthread_mutex_unlock(&geo.m);
}

// D1_GEO_CACHE=<MB> (default: a fifth of the GPU's memory, at most 1024; 0: off).
void d1vk_geo_init(int timeline) {
    const char* e = getenv("D1_GEO_CACHE");
#ifndef _WIN32
    (void)e; (void)timeline;
    d1_log("[geo] geometry cache: off (it needs Windows' write watch)");
#else
    u64 vram = 0;
    for (u32 i = 0; i < vk.mp.memoryHeapCount; i++)
        if ((vk.mp.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) && vk.mp.memoryHeaps[i].size > vram) vram = vk.mp.memoryHeaps[i].size;
    vram -= vram > d1vk_mirror_size() ? d1vk_mirror_size() : 0;
    u64 mb = e ? strtoull(e, NULL, 10) : vram / 5 >> 20;
    if (!e && mb > 1024) mb = 1024;
    if (!mb || !timeline || !vk.table) { d1_log("[geo] geometry cache: off%s", mb ? " (no timeline semaphores)" : ""); return; }
    VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, mb << 20,
                             VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                                 VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                             VK_SHARING_MODE_EXCLUSIVE};
    if (vkCreateBuffer(vk.dev, &bi, NULL, &geo.buf)) { d1_log("[geo] geometry cache: off (no buffer of %llu MB)", (unsigned long long)mb); return; }
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(vk.dev, geo.buf, &mr);
    VkMemoryAllocateFlagsInfo af = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, NULL, VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, 0};
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &af, mr.size, find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
    geo.n = (u32)((mb << 20) / GEO_PAGE);
    geo.slot = calloc(geo.n, sizeof *geo.slot);
    geo.queued = calloc(GEO_WORDS(geo.n), sizeof *geo.queued);
    geo.copying = calloc(GEO_WORDS(geo.n), sizeof *geo.copying);
    geo.of = calloc(D1_GPU_PAGES, sizeof *geo.of);
    geo.seen = calloc(D1_GPU_PAGES, sizeof *geo.seen);
    geo.until = calloc(D1_GPU_PAGES, sizeof *geo.until);
    geo.level = calloc(D1_GPU_PAGES, 1);
    geo.moved = calloc(D1_GPU_PAGES, 1);
    if (geo_slots_init(&geo.free, geo.n) || !geo.slot || !geo.queued || !geo.copying || !geo.of || !geo.seen || !geo.until || !geo.level || !geo.moved || ai.memoryTypeIndex == ~0u ||
        vkAllocateMemory(vk.dev, &ai, NULL, &geo.mem) || vkBindBufferMemory(vk.dev, geo.buf, geo.mem, 0)) {
        d1_log("[geo] geometry cache: off (no %llu MB of GPU memory)", (unsigned long long)mb);
        return;
    }
    VkBufferDeviceAddressInfo da = {VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, NULL, geo.buf};
    geo.dev = vkGetBufferDeviceAddress(vk.dev, &da);
    geo.cur_tl = 1;
    geo.on = 1;
    d1_log("[geo] geometry cache: %llu MB of GPU memory (D1_GEO_CACHE=0: off)", (unsigned long long)mb);
#endif
}

static u64 (*g_regions)[4];
// see d1vk_set_extra_map
static struct { u64 va, len, dev; _Atomic int bad; } extra;  // bad: also read while a command stream is read (d1vk_extra_ok)
// Imports whose map is gone. The frame being recorded may still name their buffer (an index buffer, a target
// waiting to be copied back) and waiting for the GPU doesn't cover it, so they are kept for two seconds.
static struct { VkBuffer buf; VkDeviceMemory mem; u64 t; } g_dead[MAX_IMPORTS];
static int g_ndead;
static void reap_imports(int all) {
    int n = 0;
    while (n < g_ndead && (all || geo_ns() - g_dead[n].t > IMPORT_KEEP_NS)) n++;  // oldest first
    if (!n) return;
    vkDeviceWaitIdle(vk.dev);
    for (int i = 0; i < n; i++) {
        vkDestroyBuffer(vk.dev, g_dead[i].buf, NULL);
        if (g_dead[i].mem) vkFreeMemory(vk.dev, g_dead[i].mem, NULL);
    }
    g_ndead -= n;
    memmove(g_dead, g_dead + n, sizeof *g_dead * g_ndead);
}
static int sync_memory(void) {
    u64 gen;
    reap_imports(0);
    if (!g_regions) g_regions = malloc(sizeof *g_regions * MAX_IMPORTS);
    int max_id = __atomic_load_n(&g_bk_next_id, __ATOMIC_ACQUIRE);  // backings made later aren't in the list
    int n = d1_gpu_regions(&gen, g_regions, MAX_IMPORTS);
    if (gen == vk.imp_gen && vk.table && !(g_bk_due && geo_ns() > g_bk_due)) return 0;
    vk.imp_gen = gen;
    for (int i = 0; i < vk.nimp; i++) vk.imp[i].seen = 0;
    int added = 0, removed = 0, failed = 0;
    u64 refused = 0;
    for (int i = 0; i < vk.nimp; i++) {  // the mirrored map gone or changed: free for the one that comes now
        int r = 0;
        while (vk.imp[i].mirror && r < n && (vk.imp[i].va != g_regions[r][0] || vk.imp[i].len != g_regions[r][1] || vk.imp[i].bk != (int)g_regions[r][2])) r++;
        if (r == n) mir_close();
    }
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
        m->mirror = m->len >= MIRROR_MIN && !mir.len && mir_on() && mir_open(m->va, m->len) == 0;
        if (m->mirror) { m->buf = mir.buf; m->mem = mir.mem; m->dev = mir.dev; }
        if (m->mirror || import_one(m) == 0) { m->seen = 1; vk.nimp++; added++; vk.imported_bytes += m->len; }
        else { failed++; refused += m->len; }
    }
    // maps that are gone: their imports are released a little later (reap_imports)
    for (int i = 0; i < vk.nimp; i++) {
        if (vk.imp[i].seen) continue;
        if (g_ndead == MAX_IMPORTS) reap_imports(1);
        g_dead[g_ndead].buf = vk.imp[i].buf; g_dead[g_ndead].mem = vk.imp[i].mem; g_dead[g_ndead++].t = geo_ns();
        vk.imported_bytes -= vk.imp[i].len;
        vk.imp[i--] = vk.imp[--vk.nimp];
        removed++;
    }
    if (g_nbk) removed += backings_release(g_regions, n, max_id, geo_ns());
    // page table: everything unmapped reads the zero page. Built aside and copied entry by entry
    // where it changed, so the GPU never sees a mapped page pass through "unmapped".
    static u64* scratch;  // g_table_last: what the table holds, so it is never read back
    if (!scratch) { scratch = malloc((size_t)D1_GPU_PAGES * 8); g_table_last = calloc(D1_GPU_PAGES, 8); }
    for (u32 p = 0; p < D1_GPU_PAGES; p++) scratch[p] = vk.dummy_dev - ((u64)p << D1_GPU_PAGE_SHIFT);
    for (int i = 0; i < vk.nimp; i++) {
        u64 first = vk.imp[i].va >> D1_GPU_PAGE_SHIFT, last = (vk.imp[i].va + vk.imp[i].len - 1) >> D1_GPU_PAGE_SHIFT;
        for (u64 p = first; p <= last && p < D1_GPU_PAGES; p++) scratch[p] = vk.imp[i].dev - vk.imp[i].va;
    }
    if (extra.len && !extra.bad) {
        for (int i = 0; i < vk.nimp; i++)
            if (vk.imp[i].va < extra.va + extra.len && extra.va < vk.imp[i].va + vk.imp[i].len) {
                extra.bad = 1;
                d1_log("[vk] the game mapped memory at 0x%lx, where the renderer keeps its shadow copies; they are off now", vk.imp[i].va);
                break;
            }
        if (!extra.bad)
            for (u64 p = extra.va >> D1_GPU_PAGE_SHIFT; p < (extra.va + extra.len) >> D1_GPU_PAGE_SHIFT && p < D1_GPU_PAGES; p++)
                scratch[p] = extra.dev - extra.va;
    }
    pthread_mutex_lock(&geo.m);
    for (u32 p = 0; p < D1_GPU_PAGES; p++)
        if (g_table_last[p] != scratch[p]) {
            if (geo.on && geo.of[p]) geo_drop_page(p, GD_UNMAP);
            g_table_last[p] = scratch[p];
            __atomic_store_n(&vk.table[p], scratch[p], __ATOMIC_RELAXED);
        }
    pthread_mutex_unlock(&geo.m);
    if (added || removed || failed)
        d1_log("[vk] guest GPU memory: %d maps (%lu MiB, %lu MiB of it driver memory, %lu MiB kept on the GPU)%s%s", vk.nimp, vk.imported_bytes >> 20, g_bk_bytes >> 20, mir.len >> 20,
               removed ? ", some released" : "", failed ? ", some FAILED (see above)" : "");
#ifdef _WIN32
    if (refused >> 24 && !vk.shown) {  // before the first picture: without it AMD's driver crashes on the first draws
        d1_log("[vk] %llu MB of the game's memory could not be shared with the GPU: stopping", (unsigned long long)(refused >> 20));
        d1w_error_box("This PC can't share enough memory with the graphics card for the version without the emulator.\n\n"
                      "Close other programs and try again, or play with the emulator: in the launcher's Settings, switch off "
                      "\"Run without the emulator\".");
        d1_end_process(1);
    }
#endif
    return 0;
}

// An extra mapping in the GPU page table that is not guest memory (the renderer's shadow
// copies). Dropped, with a note, if the game ever maps memory over it.
void d1vk_set_extra_map(u64 va, u64 len, u64 dev) {
    pthread_mutex_lock(&vk.lock);
    extra.va = va; extra.len = len; extra.dev = dev; extra.bad = 0;
    vk.imp_gen = ~0ull;
    sync_memory();
    pthread_mutex_unlock(&vk.lock);
}
static int g_bias_clamp, g_cache_control, g_depth_bounds, g_depth_copy, g_dual_src, g_min_lod, g_vs_features, g_storage_write, g_feedback_loop;
static int g_eds3, g_gpl;
#ifdef VK_EXT_extended_dynamic_state3
static D1VkEds3Fns g_eds3_fns;
#endif
int d1vk_vs_features(void) { return g_vs_features; }
int d1vk_storage_write(void) { return g_storage_write; }
int d1vk_feedback_loop(void) { return g_feedback_loop; }
int d1vk_eds3(void) { return g_eds3; }
int d1vk_gpl(void) { return g_gpl; }
#ifdef VK_EXT_extended_dynamic_state3
void d1vk_eds3_fns(D1VkEds3Fns* out) {
    if (out) *out = g_eds3_fns;
}
#endif
int d1vk_depth_bounds(void) { return g_depth_bounds; }
int d1vk_cache_control(void) { return g_cache_control; }
int d1vk_depth_copy(void) { return g_depth_copy; }  // copies between a depth and a colour image work
int d1vk_bias_clamp(void) { return g_bias_clamp; }
int d1vk_min_lod(void) { return g_min_lod; }
int d1vk_dual_src_blend(void) { return g_dual_src; }
int d1vk_extra_ok(void) { return extra.len && !extra.bad; }

// Guest address range -> (buffer, offset), if it lies inside one imported map.
int d1_vk_guest_buffer(u64 addr, u64 len, VkBuffer* buf, u64* off) {
    for (int i = 0; i < vk.nimp; i++)
        if (addr >= vk.imp[i].va && addr + len <= vk.imp[i].va + vk.imp[i].len && !vk.imp[i].mirror) {
            *buf = vk.imp[i].buf;
            *off = addr - vk.imp[i].va;
            return 0;
        }
    return -1;
}
// The device address of guest memory [addr, addr + len), for a shader to read without the page table (D1_DIRECT_VSHARP).
// -1: not all inside one shared map; or the maps have changed since the imports were made, so an address from them could be
// the old memory's; or only the page table knows where the data is (geometry cache, mirror). Any thread.
int d1_vk_guest_dev(u64 addr, u64 len, u64* dev) {
    if (geo.on) return -1;
    int r = -1;
    pthread_mutex_lock(&vk.lock);  // sync_memory changes the imports under it
    if (vk.imp_gen == d1_gpu_pages_gen())
        for (int i = 0; i < vk.nimp; i++) {  // shortcut: a linear search, as d1_vk_guest_buffer; sort if a profile shows it
            const struct Import* m = &vk.imp[i];
            if (addr < m->va || addr - m->va >= m->len || len > m->len - (addr - m->va) || m->mirror) continue;
            *dev = m->dev + (addr - m->va);
            r = 0;
            break;
        }
    pthread_mutex_unlock(&vk.lock);
    return r;
}
u64 d1vk_zero_page(void) { return vk.dummy_dev; }
VkDevice d1vk_device(void) { return vk.dev; }
int d1vk_has_timeline(void) { return vk.timeline; }
VkPhysicalDevice d1vk_physical(void) { return vk.pd; }
VkQueue d1vk_queue(void) { return vk.q; }
u32 d1vk_queue_family(void) { return vk.qfam; }
pthread_mutex_t* d1vk_lock(void) { return &vk.lock; }
u32 d1vk_find_mem(u32 bits, VkMemoryPropertyFlags want) { return find_mem(bits, want); }
u64 d1vk_mem_table(void) { return vk.table_dev; }
void d1vk_sync_memory(void) { sync_memory(); }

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

    VkPhysicalDeviceVulkan13Features f13 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    VkPhysicalDeviceVulkan12Features f12 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, .pNext = &f13};
    VkPhysicalDeviceFeatures2 have = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &f12};
    vkGetPhysicalDeviceFeatures2(vk.pd, &have);
    if (!f12.bufferDeviceAddress || !have.features.shaderInt64) {
        d1_log("[vk] %s lacks buffer device addresses or 64-bit shader integers", vk.name);
        return -1;
    }
    VkPhysicalDeviceVulkan13Features e13 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .dynamicRendering = 1,
                                            .pipelineCreationCacheControl = f13.pipelineCreationCacheControl};
    g_cache_control = f13.pipelineCreationCacheControl;
    VkPhysicalDeviceVulkan12Features e12 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, .pNext = &e13, .bufferDeviceAddress = 1, .timelineSemaphore = f12.timelineSemaphore};
    VkPhysicalDeviceFeatures2 en = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &e12};
    en.features.shaderInt64 = 1;
    en.features.shaderImageGatherExtended = have.features.shaderImageGatherExtended;
    en.features.samplerAnisotropy = have.features.samplerAnisotropy;
    en.features.independentBlend = have.features.independentBlend;
    en.features.geometryShader = have.features.geometryShader;
    en.features.fragmentStoresAndAtomics = have.features.fragmentStoresAndAtomics;
    en.features.textureCompressionBC = have.features.textureCompressionBC;
    en.features.depthClamp = have.features.depthClamp;
    en.features.shaderResourceMinLod = have.features.shaderResourceMinLod;
    g_min_lod = have.features.shaderResourceMinLod;
    en.features.depthBiasClamp = have.features.depthBiasClamp;
    en.features.depthBounds = have.features.depthBounds;
    g_depth_bounds = have.features.depthBounds && !getenv("D1_NO_DEPTH_BOUNDS");
    g_bias_clamp = have.features.depthBiasClamp;
    en.features.dualSrcBlend = have.features.dualSrcBlend;
    g_dual_src = have.features.dualSrcBlend;
    en.features.shaderClipDistance = have.features.shaderClipDistance;
    en.features.shaderCullDistance = have.features.shaderCullDistance;
    en.features.largePoints = have.features.largePoints;
    g_vs_features = (have.features.shaderClipDistance ? GCN_VS_CLIP : 0) | (have.features.shaderCullDistance ? GCN_VS_CULL : 0) |
                    (have.features.largePoints ? GCN_VS_PSIZE : 0);
    g_storage_write = d1_switch("D1_COMPUTE") && have.features.shaderStorageImageWriteWithoutFormat;
    en.features.shaderStorageImageWriteWithoutFormat = g_storage_write;
    en.features.pipelineStatisticsQuery = have.features.pipelineStatisticsQuery;  // D1_GPU_PASSES=2
    g_eds3 = 0;
    g_gpl = 0;
#ifdef VK_EXT_extended_dynamic_state3
    memset(&g_eds3_fns, 0, sizeof g_eds3_fns);
    VkPhysicalDeviceExtendedDynamicState3FeaturesEXT eeds3 = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_3_FEATURES_EXT,
        .extendedDynamicState3ColorBlendEnable = VK_TRUE,
        .extendedDynamicState3ColorBlendEquation = VK_TRUE,
        .extendedDynamicState3ColorWriteMask = VK_TRUE,
    };
#endif
#if defined(VK_EXT_graphics_pipeline_library) && defined(VK_KHR_pipeline_library)
    VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT egpl = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT,
        .graphicsPipelineLibrary = VK_TRUE,
    };
#endif
    const char* dext[12] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME, VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME};
    u32 ndext = 2;
    {   // GPU memory the driver owns, mapped into the game's address space (see d1vk_dmem_back)
        static VkExtensionProperties dx[512];
        u32 ndx = 512;
        vkEnumerateDeviceExtensionProperties(vk.pd, NULL, &ndx, dx);
        if (has_ext(dx, ndx, "VK_KHR_external_memory_fd") && has_ext(dx, ndx, "VK_EXT_external_memory_dma_buf")) {
            dext[ndext++] = "VK_KHR_external_memory_fd";
            dext[ndext++] = "VK_EXT_external_memory_dma_buf";
            vk.dmabuf = 1;
        }
        // copies straight between a depth and a colour image (by name and number: older headers don't have it yet)
        static struct { VkStructureType type; void* next; VkBool32 on; } m8 = {(VkStructureType)1000574000};
        if (has_ext(dx, ndx, "VK_KHR_maintenance8")) {
            VkPhysicalDeviceFeatures2 q = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &m8};
            vkGetPhysicalDeviceFeatures2(vk.pd, &q);
            if (m8.on) { dext[ndext++] = "VK_KHR_maintenance8"; m8.next = en.pNext; en.pNext = &m8; g_depth_copy = 1; }
            d1_log("[vk] a depth buffer and a colour target hand over %s", g_depth_copy ? "directly" : "through a buffer");
        }
#ifdef VK_EXT_attachment_feedback_loop_layout
        // D1_FEEDBACK_LOOP=1: tell the driver when a draw samples an attachment it writes (off: nothing changes)
        static VkPhysicalDeviceAttachmentFeedbackLoopLayoutFeaturesEXT fb = {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ATTACHMENT_FEEDBACK_LOOP_LAYOUT_FEATURES_EXT};
        if (d1_switch("D1_FEEDBACK_LOOP") && has_ext(dx, ndx, VK_EXT_ATTACHMENT_FEEDBACK_LOOP_LAYOUT_EXTENSION_NAME)) {
            VkPhysicalDeviceFeatures2 q = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &fb};
            vkGetPhysicalDeviceFeatures2(vk.pd, &q);
            if (fb.attachmentFeedbackLoopLayout) {
                dext[ndext++] = VK_EXT_ATTACHMENT_FEEDBACK_LOOP_LAYOUT_EXTENSION_NAME;
                fb.pNext = en.pNext;
                en.pNext = &fb;
                g_feedback_loop = 1;
            }
            d1_log("[vk] D1_FEEDBACK_LOOP: %s", g_feedback_loop ? "on" : "not supported by this GPU");
        }
#endif
        // Both have only run on NVIDIA so far. Other drivers build whole pipelines, unless D1_EDS3=1 / D1_GPL=1 asks.
        VkPhysicalDeviceProperties card;
        vkGetPhysicalDeviceProperties(vk.pd, &card);
        __attribute__((unused)) int tried = card.vendorID == 0x10DE;
#ifdef VK_EXT_extended_dynamic_state3
        if (!d1_switch("D1_NO_EDS3") && (tried || d1_switch("D1_EDS3")) && has_ext(dx, ndx, VK_EXT_EXTENDED_DYNAMIC_STATE_3_EXTENSION_NAME)) {
            VkPhysicalDeviceExtendedDynamicState3FeaturesEXT feds3 = {
                .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_3_FEATURES_EXT,
            };
            VkPhysicalDeviceFeatures2 q = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &feds3};
            vkGetPhysicalDeviceFeatures2(vk.pd, &q);
            if (feds3.extendedDynamicState3ColorBlendEnable &&
                feds3.extendedDynamicState3ColorBlendEquation &&
                feds3.extendedDynamicState3ColorWriteMask) {
                dext[ndext++] = VK_EXT_EXTENDED_DYNAMIC_STATE_3_EXTENSION_NAME;
                eeds3.pNext = en.pNext;
                en.pNext = &eeds3;
                g_eds3 = 1;
            }
        }
#endif
#if defined(VK_EXT_graphics_pipeline_library) && defined(VK_KHR_pipeline_library)
        // PS SPIR-V carries Flat decorations without matching ones on VS outputs, so GPL requires
        // graphicsPipelineLibraryIndependentInterpolationDecoration as well as fast linking.
        if (!d1_switch("D1_NO_GPL") && (tried || d1_switch("D1_GPL")) &&
            has_ext(dx, ndx, VK_KHR_PIPELINE_LIBRARY_EXTENSION_NAME) &&
            has_ext(dx, ndx, VK_EXT_GRAPHICS_PIPELINE_LIBRARY_EXTENSION_NAME)) {
            VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT fgpl = {
                .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT,
            };
            VkPhysicalDeviceFeatures2 q = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &fgpl};
            vkGetPhysicalDeviceFeatures2(vk.pd, &q);
            VkPhysicalDeviceGraphicsPipelineLibraryPropertiesEXT gplp = {
                .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_PROPERTIES_EXT,
            };
            VkPhysicalDeviceProperties2 qp = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, .pNext = &gplp};
            vkGetPhysicalDeviceProperties2(vk.pd, &qp);
            if (fgpl.graphicsPipelineLibrary &&
                gplp.graphicsPipelineLibraryFastLinking &&
                gplp.graphicsPipelineLibraryIndependentInterpolationDecoration) {
                dext[ndext++] = VK_KHR_PIPELINE_LIBRARY_EXTENSION_NAME;
                dext[ndext++] = VK_EXT_GRAPHICS_PIPELINE_LIBRARY_EXTENSION_NAME;
                egpl.pNext = en.pNext;
                en.pNext = &egpl;
                g_gpl = 1;
            }
        }
#endif
    }
    float prio = 1;
    VkDeviceQueueCreateInfo qci = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, NULL, 0, vk.qfam, 1, &prio};
    VkDeviceCreateInfo dci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &en, 0, 1, &qci, 0, NULL, ndext, dext, NULL};
    CK(vkCreateDevice(vk.pd, &dci, NULL, &vk.dev));
    // the device's own functions, without the loader's step in between
    PFN_vkGetDeviceProcAddr gdpa = (PFN_vkGetDeviceProcAddr)gipa(vk.inst, "vkGetDeviceProcAddr");
#define X(n) { PFN_vkVoidFunction f = gdpa && device_level(#n) ? gdpa(vk.dev, #n) : NULL; if (f) n = (PFN_##n)f; }
    FUNCS(X)
#undef X
#ifdef VK_EXT_extended_dynamic_state3
    if (g_eds3 && gdpa) {
        g_eds3_fns.color_blend_enable = (PFN_vkCmdSetColorBlendEnableEXT)gdpa(vk.dev, "vkCmdSetColorBlendEnableEXT");
        g_eds3_fns.color_blend_equation = (PFN_vkCmdSetColorBlendEquationEXT)gdpa(vk.dev, "vkCmdSetColorBlendEquationEXT");
        g_eds3_fns.color_write_mask = (PFN_vkCmdSetColorWriteMaskEXT)gdpa(vk.dev, "vkCmdSetColorWriteMaskEXT");
        if (!g_eds3_fns.color_blend_enable || !g_eds3_fns.color_blend_equation || !g_eds3_fns.color_write_mask) {
            memset(&g_eds3_fns, 0, sizeof g_eds3_fns);
            g_eds3 = 0;
        }
    } else {
        g_eds3 = 0;
    }
#endif
    vk.timeline = f12.timelineSemaphore;
    vkGetDeviceQueue(vk.dev, vk.qfam, 0, &vk.q);

    // the GPU page table and the zero page (host visible, device addressable)
    u64 tsize = (u64)GCN_MEM_PAGES * 8;
    VkMemoryAllocateFlagsInfo af = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, NULL, VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, 0};
    VkBuffer* bufs[2] = {&vk.table_buf, &vk.dummy_buf};
    VkDeviceMemory* mems[2] = {&vk.table_mem, &vk.dummy_mem};
    u64 sizes[2] = {tsize, D1_GPU_PAGE};
    u64* devs[2] = {&vk.table_dev, &vk.dummy_dev};
    void* maps[2];
    for (int i = 0; i < 2; i++) {
        VkBufferCreateInfo tbi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, sizes[i],
                                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VK_SHARING_MODE_EXCLUSIVE};
        CK(vkCreateBuffer(vk.dev, &tbi, NULL, bufs[i]));
        VkMemoryRequirements mr;
        vkGetBufferMemoryRequirements(vk.dev, *bufs[i], &mr);
        VkMemoryAllocateInfo tai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &af, mr.size,
                                    find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
        u32 host = tai.memoryTypeIndex, win = d1vk_find_window(mr.memoryTypeBits);
        if (win != ~0u) tai.memoryTypeIndex = win;
        VkResult ar = vkAllocateMemory(vk.dev, &tai, NULL, mems[i]);
        if (ar && win != ~0u) { tai.memoryTypeIndex = host; ar = vkAllocateMemory(vk.dev, &tai, NULL, mems[i]); }
        CK(ar);
        if (!i) d1_log("[vk] address table in %s memory", tai.memoryTypeIndex == host ? "system" : "the GPU's");
        CK(vkBindBufferMemory(vk.dev, *bufs[i], *mems[i], 0));
        CK(vkMapMemory(vk.dev, *mems[i], 0, sizes[i], 0, &maps[i]));
        memset(maps[i], 0, sizes[i]);
        VkBufferDeviceAddressInfo da = {VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, NULL, *bufs[i]};
        *devs[i] = vkGetBufferDeviceAddress(vk.dev, &da);
    }
    vk.table = maps[0];
    vk.imp_gen = ~0ull;
    sync_memory();
    d1_log("[vk] %s: Vulkan device ready (eds3=%d gpl=%d)%s", vk.name, g_eds3, g_gpl,
           vk.dmabuf ? "" : " (no dma-buf export: game memory stays shared with the driver the old way)");
    return 0;
}

// The window's half: its surface, the swapchain and presenting.
static int win_init(void) {
    if (d1_window_vk_surface(vk.inst, &vk.surface)) { d1_log("[vk] could not create a window surface"); return -1; }
    VkBool32 pres = 0;
    VkResult sr = vkGetPhysicalDeviceSurfaceSupportKHR(vk.pd, vk.qfam, vk.surface, &pres);
    if (sr || !pres) { d1_log("[vk] %s cannot present to this window from its drawing queue (%d)", vk.name, sr); return -1; }
    // swapchain format: BGRA8, sRGB preferred (the game's display buffers are sRGB)
    VkSurfaceFormatKHR fm[256];
    u32 nfm = 256;
    VkResult fr = vkGetPhysicalDeviceSurfaceFormatsKHR(vk.pd, vk.surface, &nfm, fm);  // VK_INCOMPLETE is fine
    if (fr < 0 || !nfm) { d1_log("[vk] no surface formats: %d", fr); return -1; }
    // The game's display bytes are already sRGB-encoded, so the window gets them unchanged (UNORM)
    vk.sc_format = VK_FORMAT_UNDEFINED;
    for (u32 i = 0; i < nfm; i++)
        if (fm[i].format == VK_FORMAT_B8G8R8A8_UNORM && fm[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) vk.sc_format = fm[i].format;
    if (!vk.sc_format)
        for (u32 i = 0; i < nfm; i++)
            if (fm[i].format == VK_FORMAT_R8G8B8A8_UNORM) vk.sc_format = fm[i].format;
    if (!vk.sc_format) vk.sc_format = fm[0].format;
    vk.srgb = vk.sc_format == VK_FORMAT_B8G8R8A8_SRGB;
    // present mode: mailbox (no tearing, no blocking), else immediate, else FIFO
    VkPresentModeKHR pm[32];
    u32 npm = 32;
    vkGetPhysicalDeviceSurfacePresentModesKHR(vk.pd, vk.surface, &npm, pm);
    vk.present_mode = VK_PRESENT_MODE_FIFO_KHR;
    for (u32 i = 0; i < npm; i++) if (pm[i] == VK_PRESENT_MODE_IMMEDIATE_KHR) vk.present_mode = pm[i];
    for (u32 i = 0; i < npm; i++) if (pm[i] == VK_PRESENT_MODE_MAILBOX_KHR) vk.present_mode = pm[i];
    {   // D1_PRESENT=immediate|fifo|mailbox picks one (an A/B test); a mode the window doesn't offer is ignored
        const char* e = getenv("D1_PRESENT");
        VkPresentModeKHR want = !e ? vk.present_mode : e[0] == 'i' ? VK_PRESENT_MODE_IMMEDIATE_KHR : e[0] == 'f' ? VK_PRESENT_MODE_FIFO_KHR : VK_PRESENT_MODE_MAILBOX_KHR;
        for (u32 i = 0; i < npm; i++) if (pm[i] == want) vk.present_mode = want;
    }
    if (make_swapchain() < 0) return -1;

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

    if (d1_draw_init() < 0) return -1;

    static const char* pmn[] = {"immediate", "mailbox", "fifo", "fifo relaxed"};
    d1_log("[vk] %s: Vulkan ready, window %ux%u %s, %s present", vk.name, vk.sc_extent.width, vk.sc_extent.height,
           vk.srgb ? "sRGB" : "UNORM", vk.present_mode < 4 ? pmn[vk.present_mode] : "?");
    return 0;
}

static int present_frame(u64 addr, u32 w, u32 h, u32 pitch, const D1PresentTiming* timing);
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

static void barrier(VkCommandBuffer cb, VkImage img, VkImageLayout from, VkImageLayout to, VkAccessFlags sa, VkAccessFlags da) {
    VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL, sa, da, from, to, VK_QUEUE_FAMILY_IGNORED,
                              VK_QUEUE_FAMILY_IGNORED, img, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &b);
}

// ------------------------------------------------------------------------------------------
// FSR 1 upscaling of the picture to the window (src/fsr.c): EASU to the window size into one
// image, RCAS sharpening into a second, then a plain copy into the swapchain image. Used when
// the window is larger than the game's picture. D1_FSR=0 turns it off (a smooth stretch, as
// before); D1_FSR_SHARPNESS is the RCAS amount in stops (0 = sharpest, default 0.25).
static struct {
    int state;  // 0 not tried, 1 ready, -1 off or failed
    float sharp;
    VkDescriptorSetLayout dsl;
    VkPipelineLayout pl;
    VkPipeline easu, rcas, gamma;
    VkDescriptorPool dp;
    VkDescriptorSet ds[2][2];  // [frame][pass]
    VkImage img[2];
    VkDeviceMemory mem[2];
    VkImageView view[2];
    u32 w, h;
    u64 frames;
} fsr;

static int fsr_init(void) {
    if (fsr.state) return fsr.state > 0;
    fsr.state = -1;
    // on or off, and the sharpness, come from the settings (F10 panel, D1_FSR, D1_FSR_SHARPNESS)
    VkDescriptorSetLayoutBinding lb[2] = {{0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL},
                                          {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL}};
    VkDescriptorSetLayoutCreateInfo dl = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, NULL, 0, 2, lb};
    if (vkCreateDescriptorSetLayout(vk.dev, &dl, NULL, &fsr.dsl)) return 0;
    VkPushConstantRange pcr = {VK_SHADER_STAGE_COMPUTE_BIT, 0, 48};
    VkPipelineLayoutCreateInfo pli = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, NULL, 0, 1, &fsr.dsl, 1, &pcr};
    if (vkCreatePipelineLayout(vk.dev, &pli, NULL, &fsr.pl)) return 0;
    VkPipeline* pipes[] = {&fsr.easu, &fsr.rcas, &fsr.gamma};
    uint32_t* (*shaders[])(size_t*) = {fsr_easu_spirv, fsr_rcas_spirv, display_gamma_spirv};
    for (int i = 0; i < 3; i++) {
        size_t nw;
        uint32_t* code = shaders[i](&nw);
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
    VkDescriptorPoolSize ps[2] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 4}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 4}};
    VkDescriptorPoolCreateInfo dpi = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, NULL, 0, 4, 2, ps};
    if (vkCreateDescriptorPool(vk.dev, &dpi, NULL, &fsr.dp)) return 0;
    VkDescriptorSetLayout l4[4] = {fsr.dsl, fsr.dsl, fsr.dsl, fsr.dsl};
    VkDescriptorSetAllocateInfo dai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, NULL, fsr.dp, 4, l4};
    if (vkAllocateDescriptorSets(vk.dev, &dai, &fsr.ds[0][0])) return 0;
    fsr.state = 1;
    d1_log("[vk] FSR 1 ready: used when the window is larger than the game's picture (F10 > Video, or D1_FSR=0)");
    return 1;
}
// the two working images at the output size
static int fsr_images(u32 w, u32 h) {
    if (fsr.img[0] && fsr.w == w && fsr.h == h) return 0;
    if (fsr.img[0]) {
        vkDeviceWaitIdle(vk.dev);
        for (int i = 0; i < 2; i++) { vkDestroyImageView(vk.dev, fsr.view[i], NULL); vkDestroyImage(vk.dev, fsr.img[i], NULL); vkFreeMemory(vk.dev, fsr.mem[i], NULL); }
        fsr.img[0] = fsr.img[1] = VK_NULL_HANDLE;
    }
    for (int i = 0; i < 2; i++) {
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D, VK_FORMAT_R16G16B16A16_SFLOAT, {w, h, 1}, 1, 1,
                                VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_SHARING_MODE_EXCLUSIVE, 0, NULL,
                                VK_IMAGE_LAYOUT_UNDEFINED};
        if (vkCreateImage(vk.dev, &ii, NULL, &fsr.img[i])) return -1;
        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(vk.dev, fsr.img[i], &mr);
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, d1vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
        if (vkAllocateMemory(vk.dev, &ai, NULL, &fsr.mem[i])) return -1;
        vkBindImageMemory(vk.dev, fsr.img[i], fsr.mem[i], 0);
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, fsr.img[i], VK_IMAGE_VIEW_TYPE_2D, VK_FORMAT_R16G16B16A16_SFLOAT, {0},
                                    {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        if (vkCreateImageView(vk.dev, &vi, NULL, &fsr.view[i])) return -1;
    }
    fsr.w = w;
    fsr.h = h;
    d1_log("[vk] FSR output %ux%u", w, h);
    return 0;
}
// src (GENERAL layout, sampled view) w x h -> fsr.img[1] (dw x dh), left in TRANSFER_SRC_OPTIMAL
static int fsr_run(VkCommandBuffer cb, int f, VkImageView src, u32 w, u32 h, u32 dw, u32 dh, float gamma) {
    if (!src || !fsr_init() || fsr_images(dw, dh)) return -1;
    for (int i = 0; i < 2; i++)
        barrier(cb, fsr.img[i], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT);
    VkDescriptorImageInfo ii[4] = {{VK_NULL_HANDLE, src, VK_IMAGE_LAYOUT_GENERAL}, {VK_NULL_HANDLE, fsr.view[0], VK_IMAGE_LAYOUT_GENERAL},
                                   {VK_NULL_HANDLE, fsr.view[0], VK_IMAGE_LAYOUT_GENERAL}, {VK_NULL_HANDLE, fsr.view[1], VK_IMAGE_LAYOUT_GENERAL}};
    VkWriteDescriptorSet wr[4];
    for (int i = 0; i < 4; i++)
        wr[i] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, fsr.ds[f][i / 2], (u32)(i & 1), 0, 1,
                                       (i & 1) ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &ii[i], NULL, NULL};
    vkUpdateDescriptorSets(vk.dev, 4, wr, 0, NULL);
    VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
    float c[12];
    fsr_easu_consts(c, w, h, dw, dh);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, fsr.easu);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, fsr.pl, 0, 1, &fsr.ds[f][0], 0, NULL);
    vkCmdPushConstants(cb, fsr.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 48, c);
    vkCmdDispatch(cb, (dw + 7) / 8, (dh + 7) / 8, 1);
    VkMemoryBarrier mb2 = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &mb2, 0, NULL, 0, NULL);
    fsr_rcas_consts(c, dw, dh, g_set.fsr_sharp > 0 ? g_set.fsr_sharp : 0, gamma);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, fsr.rcas);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, fsr.pl, 0, 1, &fsr.ds[f][1], 0, NULL);
    vkCmdPushConstants(cb, fsr.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 48, c);
    vkCmdDispatch(cb, (dw + 7) / 8, (dh + 7) / 8, 1);
    barrier(cb, fsr.img[1], VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    fsr.frames++;
    return 0;
}
// Standalone VideoOut display gamma without FSR: src (src_layout) w x h -> fsr.img[0] (TRANSFER_SRC_OPTIMAL)
static int gamma_run(VkCommandBuffer cb, int f, VkImageView src, VkImageLayout src_layout, u32 w, u32 h, float gamma) {
    if (!src || !fsr_init() || fsr_images(w, h)) return -1;
    barrier(cb, fsr.img[0], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
            VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT);
    VkDescriptorImageInfo ii[2] = {{VK_NULL_HANDLE, src, src_layout}, {VK_NULL_HANDLE, fsr.view[0], VK_IMAGE_LAYOUT_GENERAL}};
    VkWriteDescriptorSet wr[2] = {
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, fsr.ds[f][0], 0, 0, 1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &ii[0], NULL, NULL},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, fsr.ds[f][0], 1, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &ii[1], NULL, NULL},
    };
    vkUpdateDescriptorSets(vk.dev, 2, wr, 0, NULL);
    VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
    float c[12];
    display_gamma_consts(c, w, h, gamma);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, fsr.gamma);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, fsr.pl, 0, 1, &fsr.ds[f][0], 0, NULL);
    vkCmdPushConstants(cb, fsr.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 48, c);
    vkCmdDispatch(cb, (w + 7) / 8, (h + 7) / 8, 1);
    barrier(cb, fsr.img[0], VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    return 0;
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
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, vk.disp, VK_IMAGE_VIEW_TYPE_2D, ii.format, {0},
                                {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    CK(vkCreateImageView(vk.dev, &vi, NULL, &vk.disp_view));
    vk.disp_w = w;
    vk.disp_h = h;
    return 0;
}

// The F10 panel and the stats box (ui.c): drawn on the CPU into a host-visible buffer (one per
// frame in flight) and copied into the window image over the picture.
static struct { VkBuffer buf; VkDeviceMemory mem; u8* map; u64 size; } g_ov[2];
static void overlay(VkCommandBuffer cb, int f, VkImage sc) {
    u32 W = vk.sc_extent.width, H = vk.sc_extent.height;
    if (!d1_ui_showing()) return;
    u64 need = (u64)W * H * 4;
    if (g_ov[f].size < need) {
        if (g_ov[f].buf) { vkDeviceWaitIdle(vk.dev); vkDestroyBuffer(vk.dev, g_ov[f].buf, NULL); vkFreeMemory(vk.dev, g_ov[f].mem, NULL); }
        memset(&g_ov[f], 0, sizeof g_ov[f]);
        VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, need, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_SHARING_MODE_EXCLUSIVE};
        if (vkCreateBuffer(vk.dev, &bi, NULL, &g_ov[f].buf)) return;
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
            return;
        }
        g_ov[f].map = m;
        g_ov[f].size = need;
    }
    int bgra = vk.sc_format == VK_FORMAT_B8G8R8A8_UNORM || vk.sc_format == VK_FORMAT_B8G8R8A8_SRGB;
    UiRect r[4];
    int n = d1_ui_draw(g_ov[f].map, g_ov[f].size, (int)W, (int)H, bgra, r, 4);
    VkBufferImageCopy c[4];
    int nc = 0;
    for (int i = 0; i < n; i++) {
        if (r[i].x < 0 || r[i].y < 0 || r[i].w <= 0 || r[i].h <= 0 || (u32)(r[i].x + r[i].w) > W || (u32)(r[i].y + r[i].h) > H) continue;
        c[nc++] = (VkBufferImageCopy){r[i].off, (u32)r[i].w, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {r[i].x, r[i].y, 0}, {(u32)r[i].w, (u32)r[i].h, 1}};
    }
    if (!nc) return;
    VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
    vkCmdCopyBufferToImage(cb, g_ov[f].buf, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, (u32)nc, c);
}

// Hardware alpha-blended (SRC_ALPHA / ONE_MINUS_SRC_ALPHA) modal button hover border.
// Composites directly onto the swapchain image via Vulkan 1.3 dynamic rendering so the border
// fades smoothly from alpha 0 (invisible) to 255 (white) over any background.
static struct {
    int state; // 0 uninit, 1 ready, -1 unavailable
    VkFormat fmt;
    VkPipelineLayout pl;
    VkPipeline pipe;
} g_ui_rect;

// an alpha-blended rect pipeline (dynamic rendering into the swapchain) with that fragment shader
static int ui_pipeline(uint32_t* (*fs)(size_t*), VkPipelineLayout pl, VkBlendFactor src, VkPipeline* pipe) {
    size_t vnw = 0, fnw = 0;
    uint32_t* vcode = ui_rect_vs_spirv(&vnw);
    uint32_t* fcode = fs(&fnw);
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
        .srcColorBlendFactor = src,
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
        .pColorBlendState = &cb, .pDynamicState = &ds, .layout = pl,
    };
    VkResult pr = vkCreateGraphicsPipelines(vk.dev, VK_NULL_HANDLE, 1, &gpi, NULL, pipe);
    vkDestroyShaderModule(vk.dev, vsm, NULL);
    vkDestroyShaderModule(vk.dev, fsm, NULL);
    return pr == VK_SUCCESS;
}

static int ui_rect_init(void) {
    if (g_ui_rect.state < 0) return 0;
    if (g_ui_rect.state == 1 && g_ui_rect.fmt == vk.sc_format) return 1;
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
    if (!ui_pipeline(ui_rect_fs_spirv, g_ui_rect.pl, VK_BLEND_FACTOR_SRC_ALPHA, &g_ui_rect.pipe)) {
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

// Premultiplied 8x8-supersampled Destiny 2 two-piece metallic chevron cursor for modal popups,
// drawn in the Vulkan overlay so modal popups stay in relative mouse mode at exact cursor_sens.
enum { MODAL_CUR_MAX_SZ = 96 };
static struct {
    int state; // 0 uninit, 1 ready, -1 unavailable
    VkFormat fmt;
    VkDescriptorSetLayout dsl;
    VkPipelineLayout pl;
    VkPipeline pipe;
    VkDescriptorPool dp;
    VkDescriptorSet ds;
    VkBuffer buf;
    VkDeviceMemory mem;
    u32* map;
    int sz;
} g_modal_cur;

static int modal_pt_in_poly(float x, float y, const float (*p)[2], int n) {
    int in = 0;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        float x0 = p[j][0], y0 = p[j][1], x1 = p[i][0], y1 = p[i][1];
        if (((y0 > y) != (y1 > y)) && (x < (x1 - x0) * (y - y0) / (y1 - y0) + x0))
            in = !in;
    }
    return in;
}

static float modal_dist_poly(float x, float y, const float (*p)[2], int n) {
    float md = 1e9f;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        float x0 = p[j][0], y0 = p[j][1], dx = p[i][0] - x0, dy = p[i][1] - y0;
        float l2 = dx * dx + dy * dy;
        float t = l2 > 0.0f ? ((x - x0) * dx + (y - y0) * dy) / l2 : 0.0f;
        if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
        float d = hypotf(x - (x0 + t * dx), y - (y0 + t * dy));
        if (d < md) md = d;
    }
    return md;
}

static void render_d2_cursor_premul_rgba(u32* px, int sz) {
    static const float main_poly[][2] = {
        {0.10f, 0.08f}, // sharp tip (hotspot)
        {0.78f, 0.54f}, // right wing
        {0.39f, 0.56f}, // concave inner notch
        {0.14f, 0.78f}, // left tail
    };
    static const float accent_poly[][2] = {
        {0.18f, 0.87f},
        {0.42f, 0.65f},
        {0.80f, 0.64f},
        {0.73f, 0.71f},
        {0.45f, 0.72f},
        {0.23f, 0.93f},
    };
    const float rx = 0.39f - 0.10f, ry = 0.56f - 0.08f;
    const float outline = 0.042f;
    const int SS = 8;
    const float inv_sz = 1.0f / (float)sz;
    const float inv_ss = 1.0f / (float)SS;
    const float inv_n = 1.0f / (float)(SS * SS);

    for (int y = 0; y < sz; y++) {
        for (int x = 0; x < sz; x++) {
            float sr = 0.0f, sg = 0.0f, sb = 0.0f, sa = 0.0f;
            for (int sy = 0; sy < SS; sy++) {
                float fy = ((float)y + ((float)sy + 0.5f) * inv_ss) * inv_sz;
                for (int sx = 0; sx < SS; sx++) {
                    float fx = ((float)x + ((float)sx + 0.5f) * inv_ss) * inv_sz;
                    if (modal_pt_in_poly(fx, fy, main_poly, 4)) {
                        float side = (fx - 0.10f) * ry - (fy - 0.08f) * rx;
                        float r = side > 0.0f ? 222.0f : 252.0f;
                        float g = side > 0.0f ? 226.0f : 253.0f;
                        float b = side > 0.0f ? 232.0f : 255.0f;
                        sr += r; sg += g; sb += b; sa += 1.0f;
                    } else if (modal_pt_in_poly(fx, fy, accent_poly, 6)) {
                        sr += 232.0f; sg += 236.0f; sb += 241.0f; sa += 1.0f;
                    } else {
                        float d1 = modal_dist_poly(fx, fy, main_poly, 4);
                        float d2 = modal_dist_poly(fx, fy, accent_poly, 6);
                        float d = d1 < d2 ? d1 : d2;
                        if (d < outline) {
                            sr += 14.0f; sg += 17.0f; sb += 22.0f; sa += 1.0f;
                        }
                    }
                }
            }
            if (sa <= 0.0f) {
                px[y * sz + x] = 0;
            } else {
                u8 a = (u8)lrintf(sa * inv_n * 255.0f);
                u8 r = (u8)lrintf(sr * inv_n);
                u8 g = (u8)lrintf(sg * inv_n);
                u8 b = (u8)lrintf(sb * inv_n);
                px[y * sz + x] = ((u32)a << 24) | ((u32)b << 16) | ((u32)g << 8) | (u32)r;
            }
        }
    }
}

static int modal_cur_init(int sz) {
    if (sz < 24) sz = 24; else if (sz > MODAL_CUR_MAX_SZ) sz = MODAL_CUR_MAX_SZ;
    if (g_modal_cur.state < 0) return 0;
    if (g_modal_cur.state != 1 || g_modal_cur.fmt != vk.sc_format) {
        int ok = vkCreateGraphicsPipelines && vkCmdBeginRendering && vkCmdEndRendering && vkCreateImageView;
        if (ok && !g_modal_cur.dsl) {
            VkDescriptorSetLayoutBinding lb = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, NULL};
            VkDescriptorSetLayoutCreateInfo dl = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, NULL, 0, 1, &lb};
            ok = !vkCreateDescriptorSetLayout(vk.dev, &dl, NULL, &g_modal_cur.dsl);
            VkPushConstantRange pcr = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 32};
            VkPipelineLayoutCreateInfo pli = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, NULL, 0, 1, &g_modal_cur.dsl, 1, &pcr};
            ok = ok && !vkCreatePipelineLayout(vk.dev, &pli, NULL, &g_modal_cur.pl);
            VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1};
            VkDescriptorPoolCreateInfo pi = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, NULL, 0, 1, 1, &ps};
            ok = ok && !vkCreateDescriptorPool(vk.dev, &pi, NULL, &g_modal_cur.dp);
            VkDescriptorSetAllocateInfo ai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, NULL, g_modal_cur.dp, 1, &g_modal_cur.dsl};
            ok = ok && !vkAllocateDescriptorSets(vk.dev, &ai, &g_modal_cur.ds);
            u64 cap = (u64)MODAL_CUR_MAX_SZ * MODAL_CUR_MAX_SZ * 4;
            VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, cap, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_SHARING_MODE_EXCLUSIVE};
            ok = ok && !vkCreateBuffer(vk.dev, &bi, NULL, &g_modal_cur.buf);
            if (ok) {
                VkMemoryRequirements mr;
                vkGetBufferMemoryRequirements(vk.dev, g_modal_cur.buf, &mr);
                u32 t = find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
                VkMemoryAllocateInfo mai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, t};
                void* m = NULL;
                ok = (t != ~0u) && !vkAllocateMemory(vk.dev, &mai, NULL, &g_modal_cur.mem) &&
                     !vkBindBufferMemory(vk.dev, g_modal_cur.buf, g_modal_cur.mem, 0) &&
                     !vkMapMemory(vk.dev, g_modal_cur.mem, 0, cap, 0, &m);
                if (ok) {
                    g_modal_cur.map = m;
                    VkDescriptorBufferInfo dbi = {g_modal_cur.buf, 0, VK_WHOLE_SIZE};
                    VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, g_modal_cur.ds, 0, 0, 1,
                                              VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, NULL, &dbi, NULL};
                    vkUpdateDescriptorSets(vk.dev, 1, &w, 0, NULL);
                }
            }
        }
        if (ok && g_modal_cur.pipe) {
            vkDestroyPipeline(vk.dev, g_modal_cur.pipe, NULL);
            g_modal_cur.pipe = VK_NULL_HANDLE;
        }
        ok = ok && ui_pipeline(ui_image_fs_spirv, g_modal_cur.pl, VK_BLEND_FACTOR_ONE, &g_modal_cur.pipe);
        g_modal_cur.fmt = vk.sc_format;
        g_modal_cur.state = ok ? 1 : -1;
        if (!ok) return 0;
    }
    if (g_modal_cur.sz != sz) {
        render_d2_cursor_premul_rgba(g_modal_cur.map, sz);
        g_modal_cur.sz = sz;
    }
    return 1;
}

static int modal_border_record(VkCommandBuffer cb, u32 idx, VkImage sc) {
    if (d1_ui_open()) return 0;
    float hx0 = 0, hy0 = 0, hx1 = 0, hy1 = 0, hfade = 0.0f;
    int have_border = d1_mouse_modal_hover_rect(&hx0, &hy0, &hx1, &hy1, &hfade, NULL) && hfade > 0.001f;
    float mx = 0.5f, my = 0.5f;
    int have_cur = d1_mouse_modal_cursor(&mx, &my);
    if (!have_border && !have_cur) return 0;
    u32 W = vk.sc_extent.width, H = vk.sc_extent.height;
    if (!W || !H) return 0;

    float vx0, vy0, vdw, vdh;
    if (W * 9 > H * 16) {
        vdh = (float)H; vdw = (float)H * (16.0f / 9.0f);
        vx0 = ((float)W - vdw) * 0.5f; vy0 = 0.0f;
    } else {
        vdw = (float)W; vdh = (float)W * (9.0f / 16.0f);
        vx0 = 0.0f; vy0 = ((float)H - vdh) * 0.5f;
    }

    float bx0 = 0, by0 = 0, bx1 = 0, by1 = 0, t = (H >= 1440) ? 2.0f : 1.0f;
    if (have_border) {
        if (hfade > 1.0f) hfade = 1.0f;
        bx0 = floorf(vx0 + hx0 * vdw); by0 = floorf(vy0 + hy0 * vdh);
        bx1 = ceilf(vx0 + hx1 * vdw);  by1 = ceilf(vy0 + hy1 * vdh);
        if (bx0 < 0.0f) bx0 = 0.0f;
        if (by0 < 0.0f) by0 = 0.0f;
        if (bx1 > (float)W) bx1 = (float)W;
        if (by1 > (float)H) by1 = (float)H;
        if (bx1 - bx0 <= t * 2.0f || by1 - by0 <= t * 2.0f || !ui_rect_init())
            have_border = 0;
    }

    int cur_sz = (int)lrintf(40.0f * vdh / 1080.0f);
    if (cur_sz < 24) cur_sz = 24; else if (cur_sz > MODAL_CUR_MAX_SZ) cur_sz = MODAL_CUR_MAX_SZ;
    float cx0 = 0, cy0 = 0, qx0 = 0, qy0 = 0, qx1 = 0, qy1 = 0;
    int rect_cur = 0;
    if (have_cur) {
        cx0 = floorf(vx0 + mx * vdw) - floorf(0.10f * (float)cur_sz + 0.5f);
        cy0 = floorf(vy0 + my * vdh) - floorf(0.08f * (float)cur_sz + 0.5f);
        qx0 = cx0 < 0.0f ? 0.0f : cx0;
        qy0 = cy0 < 0.0f ? 0.0f : cy0;
        qx1 = cx0 + (float)cur_sz; if (qx1 > (float)W) qx1 = (float)W;
        qy1 = cy0 + (float)cur_sz; if (qy1 > (float)H) qy1 = (float)H;
        if (qx1 <= qx0 || qy1 <= qy0 || !modal_cur_init(cur_sz)) {
            // The pointer pipeline is unavailable (now or from the start): the OS cursor is hidden in relative
            // mouse mode, so draw a plain arrow from rectangles instead of leaving the modal without a pointer.
            rect_cur = qx1 > qx0 && qy1 > qy0 && ui_rect_init();
            have_cur = 0;
        }
    }
    if (!have_border && !have_cur && !rect_cur) return 0;

    if (!vk.sc_view[idx]) {
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, sc, VK_IMAGE_VIEW_TYPE_2D,
                                    vk.sc_format, {0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        if (vkCreateImageView(vk.dev, &vi, NULL, &vk.sc_view[idx]) != VK_SUCCESS) return 0;
    }

    barrier(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);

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
    float fW = (float)W, fH = (float)H;

    if (have_border) {
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, g_ui_rect.pipe);
        float alpha = 1.0f - (1.0f - hfade) * (1.0f - hfade);
        ui_rect_emit(cb, fW, fH, bx0, by0, bx1, by0 + t, 0.94f, 0.96f, 0.98f, alpha);
        ui_rect_emit(cb, fW, fH, bx0, by1 - t, bx1, by1, 0.94f, 0.96f, 0.98f, alpha);
        ui_rect_emit(cb, fW, fH, bx0, by0 + t, bx0 + t, by1 - t, 0.94f, 0.96f, 0.98f, alpha);
        ui_rect_emit(cb, fW, fH, bx1 - t, by0 + t, bx1, by1 - t, 0.94f, 0.96f, 0.98f, alpha);
    }
    if (have_cur) {
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, g_modal_cur.pipe);
        vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, g_modal_cur.pl, 0, 1, &g_modal_cur.ds, 0, NULL);
        float is_srgb = (vk.sc_format == VK_FORMAT_B8G8R8A8_SRGB || vk.sc_format == VK_FORMAT_R8G8B8A8_SRGB) ? 1.0f : 0.0f;
        float pc[8] = {
            (qx0 / fW) * 2.0f - 1.0f, (qy0 / fH) * 2.0f - 1.0f,
            (qx1 / fW) * 2.0f - 1.0f, (qy1 / fH) * 2.0f - 1.0f,
            cx0, cy0, (float)cur_sz, is_srgb,
        };
        vkCmdPushConstants(cb, g_modal_cur.pl, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 32, pc);
        vkCmdDraw(cb, 4, 1, 0, 0);
    }
    if (rect_cur) {
        float hx = cx0 + floorf(0.10f * (float)cur_sz + 0.5f), hy = cy0 + floorf(0.08f * (float)cur_sz + 0.5f);
        float len = 0.7f * (float)cur_sz;
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, g_ui_rect.pipe);
        for (int pass = 0; pass < 2; pass++) {  // dark outline, then the light arrow
            float o = pass ? 0.0f : 1.0f, c = pass ? 0.94f : 0.05f;
            for (float yy = 0.0f; yy < len; yy += 3.0f)
                ui_rect_emit(cb, fW, fH, hx - o, hy + yy - o, hx + 2.0f + yy * 0.55f + o, hy + yy + 3.0f + o, c, c, c + 0.02f, 1.0f);
        }
    }
    vkCmdEndRendering(cb);
    return 1;
}

// What the mods draw (ui.c paints it): premultiplied pixels in a buffer per frame slot, blended
// over the picture before the panel. Nothing drawn: nothing recorded.
static struct {
    int state; // 0 uninit, 1 ready, -1 unavailable
    VkFormat fmt;
    VkDescriptorSetLayout dsl;
    VkPipelineLayout pl;
    VkPipeline pipe;
    VkDescriptorPool dp;
    VkDescriptorSet ds[2];
    VkBuffer buf[2];
    VkDeviceMemory mem[2];
    u32* map[2];
    u64 size[2];
    UiRect box[2];
    u32* pixels; // painted here first: mapped memory is slow to read back
    u64 pixels_size;
} g_mod_px;

static int mod_px_init(void) {
    if (g_mod_px.state < 0) return 0;
    if (g_mod_px.state == 1 && g_mod_px.fmt == vk.sc_format) return 1;
    int ok = vkCreateGraphicsPipelines && vkCmdBeginRendering && vkCmdEndRendering && vkCreateImageView;
    if (ok && !g_mod_px.dsl) {
        VkDescriptorSetLayoutBinding lb = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, NULL};
        VkDescriptorSetLayoutCreateInfo dl = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, NULL, 0, 1, &lb};
        ok = !vkCreateDescriptorSetLayout(vk.dev, &dl, NULL, &g_mod_px.dsl);
        VkPushConstantRange pcr = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 32};
        VkPipelineLayoutCreateInfo pli = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, NULL, 0, 1, &g_mod_px.dsl, 1, &pcr};
        ok = ok && !vkCreatePipelineLayout(vk.dev, &pli, NULL, &g_mod_px.pl);
        VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2};
        VkDescriptorPoolCreateInfo pi = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, NULL, 0, 2, 1, &ps};
        ok = ok && !vkCreateDescriptorPool(vk.dev, &pi, NULL, &g_mod_px.dp);
        VkDescriptorSetLayout two[2] = {g_mod_px.dsl, g_mod_px.dsl};
        VkDescriptorSetAllocateInfo ai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, NULL, g_mod_px.dp, 2, two};
        ok = ok && !vkAllocateDescriptorSets(vk.dev, &ai, g_mod_px.ds);
    }
    if (ok && g_mod_px.pipe) {
        vkDestroyPipeline(vk.dev, g_mod_px.pipe, NULL);
        g_mod_px.pipe = VK_NULL_HANDLE;
    }
    ok = ok && ui_pipeline(ui_image_fs_spirv, g_mod_px.pl, VK_BLEND_FACTOR_ONE, &g_mod_px.pipe);
    g_mod_px.fmt = vk.sc_format;
    g_mod_px.state = ok ? 1 : -1;
    if (!ok) d1_log("[vk] mods can't be drawn on this graphics driver");
    return ok;
}

// Runs the mods' frame and puts their picture into slot f's buffer, whose fence has been waited
// for. Before the draw lock: a mod's time is not the GPU thread's.
static int mod_prepare(int f) {
    u32 W = vk.sc_extent.width, H = vk.sc_extent.height;
    if (!d1_mods_on() || !W || !H) return 0;
    d1_ui_mod_begin();
    d1_mods_frame((int)W, (int)H);
    UiRect* box = &g_mod_px.box[f];
    if (!d1_ui_mod_bounds((int)W, (int)H, box) || !mod_px_init()) return 0;
    u64 need = (u64)box->w * box->h * 4;
    if (g_mod_px.pixels_size < need) {
        free(g_mod_px.pixels);
        g_mod_px.pixels = malloc(need);
        g_mod_px.pixels_size = g_mod_px.pixels ? need : 0;
        if (!g_mod_px.pixels) return 0;
    }
    if (g_mod_px.size[f] < need) {
        if (g_mod_px.buf[f]) { vkDestroyBuffer(vk.dev, g_mod_px.buf[f], NULL); vkFreeMemory(vk.dev, g_mod_px.mem[f], NULL); }
        g_mod_px.buf[f] = VK_NULL_HANDLE;
        g_mod_px.mem[f] = VK_NULL_HANDLE;
        g_mod_px.size[f] = 0;
        u64 room = need + need / 2; // the box grows a line at a time
        VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, room, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_SHARING_MODE_EXCLUSIVE};
        if (vkCreateBuffer(vk.dev, &bi, NULL, &g_mod_px.buf[f])) return 0;
        VkMemoryRequirements mr;
        vkGetBufferMemoryRequirements(vk.dev, g_mod_px.buf[f], &mr);
        u32 t = find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, t};
        void* m = NULL;
        if (t == ~0u || vkAllocateMemory(vk.dev, &ai, NULL, &g_mod_px.mem[f]) ||
            vkBindBufferMemory(vk.dev, g_mod_px.buf[f], g_mod_px.mem[f], 0) ||
            vkMapMemory(vk.dev, g_mod_px.mem[f], 0, room, 0, &m)) {
            vkDestroyBuffer(vk.dev, g_mod_px.buf[f], NULL);
            vkFreeMemory(vk.dev, g_mod_px.mem[f], NULL);
            g_mod_px.buf[f] = VK_NULL_HANDLE;
            g_mod_px.mem[f] = VK_NULL_HANDLE;
            return 0;
        }
        g_mod_px.map[f] = m;
        g_mod_px.size[f] = room;
        VkDescriptorBufferInfo dbi = {g_mod_px.buf[f], 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, g_mod_px.ds[f], 0, 0, 1,
                                  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, NULL, &dbi, NULL};
        vkUpdateDescriptorSets(vk.dev, 1, &w, 0, NULL);
    }
    d1_ui_mod_paint(g_mod_px.pixels, box);
    memcpy(g_mod_px.map[f], g_mod_px.pixels, need);
    return 1;
}

static void mod_record(VkCommandBuffer cb, int f, u32 idx, VkImage sc) {
    if (!vk.sc_view[idx]) {
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, sc, VK_IMAGE_VIEW_TYPE_2D,
                                    vk.sc_format, {0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        if (vkCreateImageView(vk.dev, &vi, NULL, &vk.sc_view[idx]) != VK_SUCCESS) return;
    }
    u32 W = vk.sc_extent.width, H = vk.sc_extent.height;
    const UiRect* box = &g_mod_px.box[f];
    if ((u32)(box->x + box->w) > W || (u32)(box->y + box->h) > H) return; // the window just changed size
    barrier(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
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
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, g_mod_px.pipe);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, g_mod_px.pl, 0, 1, &g_mod_px.ds[f], 0, NULL);
    float pc[8] = {
        (float)box->x / W * 2.0f - 1.0f, (float)box->y / H * 2.0f - 1.0f,
        (float)(box->x + box->w) / W * 2.0f - 1.0f, (float)(box->y + box->h) / H * 2.0f - 1.0f,
        (float)box->x, (float)box->y, (float)box->w, vk.srgb ? 1.0f : 0.0f,
    };
    vkCmdPushConstants(cb, g_mod_px.pl, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 32, pc);
    vkCmdDraw(cb, 4, 1, 0, 0);
    vkCmdEndRendering(cb);
    barrier(cb, sc, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT);
}

// Show guest display buffer `addr` (BGRA8, `pitch` pixels per row; 0 = black) in the window.
static u64 pt_fence, pt_acq, pt_lock, pt_rec, pt_pres, pt_n;
static u64 pns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (u64)t.tv_sec * 1000000000ull + t.tv_nsec; }
void d1_vk_stats(void) {
    if (!pt_n) return;
    double k = 1e-6 / pt_n;
    d1_log("[present] %lu frames shown (%s); per frame: waiting for the previous one %.2f ms, getting a window image %.2f ms, "
           "waiting for the renderer %.2f ms, copying %.2f ms, handing to the compositor %.2f ms",
           pt_n, vk.present_mode == VK_PRESENT_MODE_MAILBOX_KHR ? "mailbox" : vk.present_mode == VK_PRESENT_MODE_IMMEDIATE_KHR ? "immediate" : "fifo",
           pt_fence * k, pt_acq * k, pt_lock * k, pt_rec * k, pt_pres * k);
    pt_fence = pt_acq = pt_lock = pt_rec = pt_pres = pt_n = 0;
}
static int rebuild_for_present(void) {
    d1_draw_lock();  // lock order: draw lock, then queue lock
    pthread_mutex_lock(&vk.lock);
    int result = make_swapchain();
    pthread_mutex_unlock(&vk.lock);
    d1_draw_unlock();
    return result;
}

// SDL keeps reporting a size for a covered or minimised window, so ask for its flags.
static uint64_t (*sdl_window_flags)(void*);
static int window_hidden(void) {
    if (!sdl_window_flags) {
        void* sdl = dlopen("libSDL3.so.0", RTLD_NOW);
        if (!sdl) sdl = dlopen("libSDL3.so", RTLD_NOW);
        if (sdl) sdl_window_flags = (uint64_t (*)(void*))dlsym(sdl, "SDL_GetWindowFlags");
    }
    // SDL_WINDOW_OCCLUDED | SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED
    return sdl_window_flags && (sdl_window_flags(vk.window) & (0x4 | 0x8 | 0x40));
}

// Image release can stop entirely during a compositor handoff. Limit the
// wait, then retry this flip once with fresh images. VK_TIMEOUT leaves the
// acquire semaphore unsignaled. Never wait on WSI with renderer locks held.
static VkResult acquire_frame(int f, u32* idx) {
    const u64 timeout = 100000000ull;  // 100 ms, independent of the FPS cap
    VkResult r = vkAcquireNextImageKHR(vk.dev, vk.sc, timeout, vk.acquired[f], VK_NULL_HANDLE, idx);
    if (r != VK_TIMEOUT && r != VK_NOT_READY) return r;
    u64 now = pns();
    u32 w, h;
    // Occluded surfaces may stay unavailable. Don't churn swapchains while
    // hidden or rebuild on every timeout during a prolonged compositor stall.
    if (now < vk.next_acquire_rebuild || window_hidden() || d1_input_window_pixels(&w, &h) || !w || !h)
        return r;
    vk.next_acquire_rebuild = now + 1000000000ull;
    d1_log("[vk] image acquisition timed out, rebuilding swapchain");
    if (rebuild_for_present()) return r;
    return vkAcquireNextImageKHR(vk.dev, vk.sc, timeout, vk.acquired[f], VK_NULL_HANDLE, idx);
}

int d1_vk_present(u64 addr, u32 w, u32 h, u32 pitch, const D1PresentTiming* timing) {
    if (!d1_vk_ready()) return -1;
    return present_frame(addr, w, h, pitch, timing);
}
static struct { VkBuffer buf; VkDeviceMemory mem; u8* map; VkDeviceSize size; u32 w, h; u64 next; int n, frame, every, key; } shot = {.frame = -1};
// The F12 screenshot: one at a time, from the press until its file is written.
enum { SHOT_IDLE, SHOT_ASKED, SHOT_BUSY };
static atomic_int g_shot_key;
void d1_shot_request(void) {
    int idle = SHOT_IDLE;
    atomic_compare_exchange_strong(&g_shot_key, &idle, SHOT_ASKED);
}
static void shot_unavailable(void) {
    static int told;
    if (!told++) d1_log("[shot] screenshots aren't available with this window's picture format");
    atomic_store(&g_shot_key, SHOT_IDLE);
}
// 4-byte window pixels to RGB triplets; dst may be src
static void shot_rgb(u8* dst, const u8* src, size_t n, int bgra) {
    int r = bgra ? 2 : 0;
    for (size_t i = 0; i < n; i++) {
        u8 c0 = src[i * 4 + (size_t)r], c1 = src[i * 4 + 1], c2 = src[i * 4 + 2 - (size_t)r];
        dst[i * 3] = c0; dst[i * 3 + 1] = c1; dst[i * 3 + 2] = c2;
    }
}
typedef struct { u32 w, h; int bgra; u8 px[]; } ShotCopy;
// <user folder>/screenshots/<date>_<time>[-n].png, written aside first so a half file never has that name
static void* shot_write(void* arg) {
    ShotCopy* s = arg;
    shot_rgb(s->px, s->px, (size_t)s->w * s->h, s->bgra);
    char dir[600], stamp[32], path[700], tmp[704];
    snprintf(dir, sizeof dir, "%s/screenshots", g_userdir ? g_userdir : ".");
    mkdir(dir, 0755);
    time_t t = time(NULL);
    struct tm tm;
    strftime(stamp, sizeof stamp, "%Y-%m-%d_%H-%M-%S", localtime_r(&t, &tm));
    const char* ext = d1_input_picture_ext();
    snprintf(path, sizeof path, "%s/%s.%s", dir, stamp, ext);
    for (int n = 2; !access(path, F_OK); n++) snprintf(path, sizeof path, "%s/%s-%d.%s", dir, stamp, n, ext);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (!d1_input_save_picture(tmp, s->px, (int)s->w, (int)s->h) && !rename(tmp, path))
        d1_log("[shot] saved %s", strrchr(path, '/') + 1);
    else {
        unlink(tmp);
        d1_log("[shot] the screenshot could not be saved");
    }
    free(s);
    atomic_store(&g_shot_key, SHOT_IDLE);
    return NULL;
}
static void shot_record(VkCommandBuffer cb, int f, VkImage sc) {
    VkSurfaceCapabilitiesKHR caps;
    if (shot.frame >= 0) return;
    int every = 0, asked = SHOT_ASKED;
    if (shot_every() && pns() >= shot.next) {
        every = shot.next != 0;  // at the start the window is still empty
        shot.next = pns() + (u64)shot_every() * 1000000000ull;
    }
    int key = atomic_compare_exchange_strong(&g_shot_key, &asked, SHOT_BUSY);
    if (!every && !key) return;
    if ((vk.sc_format != VK_FORMAT_B8G8R8A8_UNORM && vk.sc_format != VK_FORMAT_R8G8B8A8_UNORM) ||
        vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vk.pd, vk.surface, &caps) || !(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT)) {
        if (key) shot_unavailable();
        return;
    }
    VkDeviceSize size = (VkDeviceSize)vk.sc_extent.width * vk.sc_extent.height * 4;
    if (size > shot.size) {
        if (shot.buf) { vkDestroyBuffer(vk.dev, shot.buf, NULL); vkFreeMemory(vk.dev, shot.mem, NULL); }
        shot.buf = VK_NULL_HANDLE; shot.mem = VK_NULL_HANDLE; shot.size = 0;
        VkBufferCreateInfo ci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE};
        if (vkCreateBuffer(vk.dev, &ci, NULL, &shot.buf)) goto fail;
        VkMemoryRequirements mr;
        vkGetBufferMemoryRequirements(vk.dev, shot.buf, &mr);
        VkMemoryPropertyFlags hv = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        u32 mt = find_mem(mr.memoryTypeBits, hv | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);  // uncached memory is very slow to read
        if (mt == ~0u) mt = find_mem(mr.memoryTypeBits, hv);
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, mt};
        if (vkAllocateMemory(vk.dev, &ai, NULL, &shot.mem) || vkBindBufferMemory(vk.dev, shot.buf, shot.mem, 0) ||
            vkMapMemory(vk.dev, shot.mem, 0, VK_WHOLE_SIZE, 0, (void**)&shot.map)) goto fail;
        shot.size = size;
    }
    shot.w = vk.sc_extent.width; shot.h = vk.sc_extent.height; shot.frame = f;
    shot.every = every; shot.key = key;
    barrier(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    VkBufferImageCopy c = {0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {shot.w, shot.h, 1}};
    vkCmdCopyImageToBuffer(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, shot.buf, 1, &c);
    VkMemoryBarrier hb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &hb, 0, NULL, 0, NULL);
    barrier(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
    return;
fail:
    if (key) {
        d1_log("[shot] the screenshot could not be saved: no memory for the picture");
        atomic_store(&g_shot_key, SHOT_IDLE);
    }
}
static void shot_save(int f) {  // the GPU is through with frame slot f
    if (shot.frame != f) return;
    shot.frame = -1;
    int bgra = vk.sc_format == VK_FORMAT_B8G8R8A8_UNORM;
    if (shot.key) {  // only the copy happens here: converting and writing would stall the picture
        ShotCopy* s = malloc(sizeof *s + (size_t)shot.w * shot.h * 4);
        pthread_t t;
        if (s) {
            s->w = shot.w; s->h = shot.h; s->bgra = bgra;
            memcpy(s->px, shot.map, (size_t)shot.w * shot.h * 4);
        }
        if (s && !pthread_create(&t, NULL, shot_write, s)) pthread_detach(t);
        else {
            free(s);
            d1_log("[shot] the screenshot could not be saved: no memory for the picture");
            atomic_store(&g_shot_key, SHOT_IDLE);
        }
    }
    if (!shot.every) return;
    char path[600];
    snprintf(path, sizeof path, "%s/shot-%03d.ppm", g_userdir ? g_userdir : ".", ++shot.n);
    FILE* o = fopen(path, "wb");
    if (!o) return;
    fprintf(o, "P6 %u %u 255\n", shot.w, shot.h);
    u8* line = malloc((size_t)shot.w * 3);
    for (u32 y = 0; line && y < shot.h; y++) {
        shot_rgb(line, shot.map + (size_t)y * shot.w * 4, shot.w, bgra);
        fwrite(line, 3, shot.w, o);
    }
    free(line);
    fclose(o);
}
static int present_frame(u64 addr, u32 w, u32 h, u32 pitch, const D1PresentTiming* timing) {
    u64 q0 = pns();
    // Waiting for the previous present and for a swapchain image happens before taking the
    // locks: holding the draw lock here would stop the GPU thread from recording meanwhile.
    // (Only this thread uses the swapchain, the present fences and the acquire semaphores.)
    int f = vk.frame++ & 1;
    vkWaitForFences(vk.dev, 1, &vk.fence[f], 1, UINT64_MAX);
    shot_save(f);
    int resize = 0;
    {   // the window changed size (fullscreen, a resize): Wayland doesn't say so through the
        // swapchain, so compare with the window and make a new one
        u32 ww, wh;
        if (!vk.sc) {
            if (rebuild_for_present()) return -1;
            resize = 1;
        } else if (vk.sc_extent.width && d1_input_window_pixels(&ww, &wh) == 0 && (ww != vk.sc_extent.width || wh != vk.sc_extent.height)) {
            VkSurfaceCapabilitiesKHR caps;
            if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vk.pd, vk.surface, &caps) == VK_SUCCESS && caps.currentExtent.width == 0xFFFFFFFF) {
                rebuild_for_present();
                resize = 1;
            }
        }
    }
    if (!vk.sc) return -1;
    u64 q1 = pns();
    static _Thread_local PresentPacer pace;
    u64 acq_start = q1;
    // Pace BEFORE acquiring a swapchain image so we never sleep while holding an image idle.
    if (!resize && vk.present_mode != VK_PRESENT_MODE_FIFO_KHR && addr && timing && !timing->backlog)
        acq_start = d1_present_wait(&pace, q1, timing->gnm_ns, timing->video_ns);
    else
        d1_present_pacer_reset(&pace);
    u32 idx;
    VkResult r = acquire_frame(f, &idx);
    int mods_drawn = r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR ? mod_prepare(f) : 0;
    u64 q2 = pns();
    d1_draw_lock();  // lock order: draw lock, then queue lock
    pthread_mutex_lock(&vk.lock);
    u64 q3 = pns(), q4 = q3;
    pt_fence += q1 - q0; pt_acq += q2 - acq_start; pt_lock += q3 - q2;
    int rc = -1;
    if (r == VK_ERROR_OUT_OF_DATE_KHR) { pace.returned = 0; make_swapchain(); goto out; }
    if (r == VK_ERROR_DEVICE_LOST) d1_gpu_gone("acquiring a picture", r);
    if (r && r != VK_SUBOPTIMAL_KHR) {
        pace.returned = 0;
        int stall = r == VK_TIMEOUT || r == VK_NOT_READY;
        if (!stall || !vk.acquire_stalled) d1_log("[vk] acquire failed: %d", r);  // every flip fails while stalled
        vk.acquire_stalled = stall;
        goto out;
    }
    vk.acquire_stalled = 0;
    sync_memory();
    vkResetFences(vk.dev, 1, &vk.fence[f]);
    VkCommandBuffer cb = vk.cb[f];
    vkResetCommandBuffer(cb, 0);
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    vkBeginCommandBuffer(cb, &bi);
    VkImage sc = vk.sc_img[idx];
    barrier(cb, sc, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
    VkBuffer gb;
    u64 goff;
    int shown = 0;
    VkImage drawn = VK_NULL_HANDLE;
    VkImageView drawn_view = VK_NULL_HANDLE;
    u32 dw_, dh_;
    if (addr && d1_draw_display_image(addr, &drawn, &drawn_view, &dw_, &dh_) == 0) {
        // the renderer drew this display buffer: show its image (kept in GENERAL layout)
        w = dw_ < w || !w ? dw_ : w;
        h = dh_ < h || !h ? dh_ : h;
    } else drawn = VK_NULL_HANDLE;
    if (addr && w && h && (drawn || (ensure_disp(w, h) == 0 && d1_vk_guest_buffer(addr, (u64)pitch * h * 4, &gb, &goff) == 0))) {
        float gamma = d1_video_gamma();
        VkImage src = drawn;
        VkImageLayout src_layout = VK_IMAGE_LAYOUT_GENERAL;
        if (!drawn) {
            src = vk.disp;
            src_layout = gamma != 1.0f ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            barrier(cb, vk.disp, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
            VkBufferImageCopy c = {goff, pitch, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {w, h, 1}};
            vkCmdCopyBufferToImage(cb, gb, vk.disp, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
            barrier(cb, vk.disp, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, src_layout,
                    VK_ACCESS_TRANSFER_WRITE_BIT,
                    VK_ACCESS_TRANSFER_READ_BIT | (gamma != 1.0f ? VK_ACCESS_SHADER_READ_BIT : 0));
        } else {
            VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_MEMORY_WRITE_BIT,
                                  VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_SHADER_READ_BIT};
            vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                                 VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                 0, 1, &mb, 0, NULL, 0, NULL);
        }
        // keep the aspect ratio: letterbox into the window
        u32 W = vk.sc_extent.width, H = vk.sc_extent.height;
        u32 dw = W, dh = (u32)((u64)W * h / w);
        if (dh > H) { dh = H; dw = (u32)((u64)H * w / h); }
        s32 x0 = (s32)(W - dw) / 2, y0 = (s32)(H - dh) / 2;
        VkClearColorValue black = {{0, 0, 0, 1}};
        VkImageSubresourceRange rr = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &rr);
        if (drawn && g_set.fsr && (dw > w || dh > h) && fsr_run(cb, f, drawn_view, w, h, dw, dh, gamma) == 0) {
            // FSR made the window-sized picture: copy it in (1:1; the blit converts the format)
            VkImageBlit bl = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{0, 0, 0}, {(s32)dw, (s32)dh, 1}},
                              {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{x0, y0, 0}, {x0 + (s32)dw, y0 + (s32)dh, 1}}};
            vkCmdBlitImage(cb, fsr.img[1], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_NEAREST);
        } else if (gamma != 1.0f && gamma_run(cb, f, drawn ? drawn_view : vk.disp_view, src_layout, w, h, gamma) == 0) {
            VkImageBlit bl = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{0, 0, 0}, {(s32)w, (s32)h, 1}},
                              {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{x0, y0, 0}, {x0 + (s32)dw, y0 + (s32)dh, 1}}};
            vkCmdBlitImage(cb, fsr.img[0], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl,
                           (dw == w && dh == h) ? VK_FILTER_NEAREST : VK_FILTER_LINEAR);
        } else {
            VkImageBlit bl = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{0, 0, 0}, {(s32)w, (s32)h, 1}},
                              {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{x0, y0, 0}, {x0 + (s32)dw, y0 + (s32)dh, 1}}};
            vkCmdBlitImage(cb, src, src_layout, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_LINEAR);
        }
        shown = 1;
    } else {
        VkClearColorValue c = {{0.02f, 0.02f, 0.03f, 1}};
        VkImageSubresourceRange rr = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &c, 1, &rr);
        if (addr) {
            static int warned;
            if (!warned++) d1_log("[vk] display buffer 0x%lx is outside imported guest memory", addr);
        }
    }
    if (mods_drawn) mod_record(cb, f, idx, sc);
    overlay(cb, f, sc);
    if (modal_border_record(cb, idx, sc)) {
        barrier(cb, sc, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    }
    shot_record(cb, f, sc);
    barrier(cb, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_TRANSFER_WRITE_BIT, 0);
    vkEndCommandBuffer(cb);
    d1_ui_frame_presented();
    VkPipelineStageFlags ws = VK_PIPELINE_STAGE_TRANSFER_BIT;
    VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, NULL, 1, &vk.acquired[f], &ws, 1, &cb, 1, &vk.sc_done[idx]};
    r = vkQueueSubmit(vk.q, 1, &si, vk.fence[f]);
    if (r) d1_gpu_gone("submitting the picture for the screen", r);  // its fence would never signal
    VkPresentInfoKHR pi = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, NULL, 1, &vk.sc_done[idx], 1, &vk.sc, &idx, NULL};
    q4 = pns();
    r = vkQueuePresentKHR(vk.q, &pi);
    u64 presented = pns();
    pt_pres += presented - q4;
    pt_rec += q4 - q3;
    pt_n++;
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) { pace.returned = 0; make_swapchain(); }
    else if (r == VK_ERROR_DEVICE_LOST) d1_gpu_gone("presenting a picture", r);
    else if (r) { pace.returned = 0; d1_log("[vk] present failed: %d", r); }
    else pace.returned = presented;
    static int first;
    vk.shown |= shown;
    if (shown && !first++) d1_log("[vk] first display buffer shown (0x%lx, %ux%u)", addr, w, h);
    static int first_drawn;
    if (drawn && !first_drawn++) d1_log("[vk] first frame drawn by the renderer is on screen");
    rc = 0;
out:
    pthread_mutex_unlock(&vk.lock);
    d1_draw_unlock();
    return rc;
}
