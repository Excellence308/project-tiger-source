// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// A target read as two sizes in turn keeps both copies; the waiting ones stay inside their limit. No Vulkan device.
#include "../src/draw.c"
#include <assert.h>

#define X(n) PFN_##n n;
FUNCS(X)
#undef X

void d1_log(const char* fmt, ...) { (void)fmt; }
u64 d1_flip_count(void) { return 0; }
int d1_render_height(void) { return 1080; }
int d1_render_width(void) { return 1920; }
int d1_scene_frame(u32* w, u32* h) { (void)w; (void)h; return 0; }
int d1vk_depth_bounds(void) { return 0; }
int d1vk_bias_clamp(void) { return 0; }
void d1_geo_drop(u64 addr, u64 len) { (void)addr; (void)len; }
// linked through get_target (a slot taken over); nothing here submits a batch
void d1_ftl_gpu_time(u64 tv, u64 ns) { (void)tv; (void)ns; }
void d1_ftl_qsubmit(u64 tl) { (void)tl; }
void d1_gpu_gone(const char* what, int r) { (void)what; (void)r; abort(); }
u64 d1_tsc_freq(void) { return 0; }
u64 d1_ws_now(void) { return 0; }
void d1_ws_add(const char* what, u64 ra, u64 t0) { (void)what; (void)ra; (void)t0; }
int d1vk_depth_copy(void) { return 0; }
u32 d1vk_geo_record(VkCommandBuffer cb, u64 tl) { (void)cb; (void)tl; return 0; }
void d1vk_geo_submit(u64 done, u64 tl) { (void)done; (void)tl; }
VkCommandBuffer d1vk_mirror_record(u32 slot) { (void)slot; return NULL; }
pthread_mutex_t* d1vk_lock(void) { static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER; return &m; }
VkQueue d1vk_queue(void) { return NULL; }
void d1vk_sync_memory(void) {}
u32 d1vk_find_mem(u32 bits, VkMemoryPropertyFlags want) { (void)bits; (void)want; return 0; }

static uintptr_t handles = 100;
static int made, copies;
static int fail_allocs, fail_views;  // how many of the next ones fail
static int nfreed;
static VkBool32 want_dedicated;
static int req2_calls, dedicated_allocs;
static VkImage last_dedicated_img;
static VkImageView gone[64];  // views destroyed at once
static int ngone;
static VkResult VKAPI_CALL create_image(VkDevice d, const VkImageCreateInfo* i, const VkAllocationCallbacks* a, VkImage* o) {
    (void)d; (void)i; (void)a; made++; *o = (VkImage)++handles; return VK_SUCCESS;
}
static void VKAPI_CALL requirements(VkDevice d, VkImage i, VkMemoryRequirements* r) {
    (void)d; (void)i; *r = (VkMemoryRequirements){.size = 100, .alignment = 1, .memoryTypeBits = 1};
}
static void VKAPI_CALL requirements2(VkDevice d, const VkImageMemoryRequirementsInfo2* info, VkMemoryRequirements2* out) {
    (void)d;
    req2_calls++;
    out->memoryRequirements = (VkMemoryRequirements){.size = 100, .alignment = 1, .memoryTypeBits = 1};
    VkBaseOutStructure* p = (VkBaseOutStructure*)out->pNext;
    while (p) {
        if (p->sType == VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS) {
            VkMemoryDedicatedRequirements* dr = (VkMemoryDedicatedRequirements*)p;
            dr->prefersDedicatedAllocation = want_dedicated;
            dr->requiresDedicatedAllocation = VK_FALSE;
        }
        p = p->pNext;
    }
    assert(info && info->sType == VK_STRUCTURE_TYPE_IMAGE_MEMORY_REQUIREMENTS_INFO_2 && info->image != VK_NULL_HANDLE);
}
static VkResult VKAPI_CALL allocate(VkDevice d, const VkMemoryAllocateInfo* i, const VkAllocationCallbacks* a, VkDeviceMemory* o) {
    (void)d; (void)a;
    if (i && i->pNext) {
        const VkMemoryDedicatedAllocateInfo* dai = (const VkMemoryDedicatedAllocateInfo*)i->pNext;
        assert(dai->sType == VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO && dai->buffer == VK_NULL_HANDLE);
        dedicated_allocs++;
        last_dedicated_img = dai->image;
    }
    if (fail_allocs) { fail_allocs--; *o = (VkDeviceMemory)(uintptr_t)0xdead; return VK_ERROR_OUT_OF_DEVICE_MEMORY; }  // output undefined
    *o = (VkDeviceMemory)++handles; return VK_SUCCESS;
}
static VkResult VKAPI_CALL bind_memory(VkDevice d, VkImage i, VkDeviceMemory m, VkDeviceSize o) {
    (void)d; (void)i; (void)m; (void)o; return VK_SUCCESS;
}
static VkResult VKAPI_CALL create_view(VkDevice d, const VkImageViewCreateInfo* i, const VkAllocationCallbacks* a, VkImageView* o) {
    (void)d; (void)i; (void)a;
    if (fail_views) { fail_views--; return VK_ERROR_OUT_OF_DEVICE_MEMORY; }
    *o = (VkImageView)++handles; return VK_SUCCESS;
}
static void VKAPI_CALL barrier(VkCommandBuffer cb, VkPipelineStageFlags s, VkPipelineStageFlags ds, VkDependencyFlags f, u32 mc,
                               const VkMemoryBarrier* mb, u32 bc, const VkBufferMemoryBarrier* bb, u32 ic, const VkImageMemoryBarrier* ib) {
    (void)cb; (void)s; (void)ds; (void)f; (void)mc; (void)mb; (void)bc; (void)bb; (void)ic; (void)ib;
}
static void VKAPI_CALL copy(VkCommandBuffer cb, VkImage s, VkImageLayout sl, VkImage d, VkImageLayout dl, u32 n, const VkImageCopy* r) {
    (void)cb; (void)s; (void)sl; (void)d; (void)dl; (void)n; (void)r; copies++;
}

static void VKAPI_CALL destroy_image(VkDevice d, VkImage i, const VkAllocationCallbacks* a) { (void)d; (void)i; (void)a; }
static void VKAPI_CALL destroy_view(VkDevice d, VkImageView v, const VkAllocationCallbacks* a) {
    (void)d; (void)a;
    if (v && ngone < 64) gone[ngone++] = v;
}
static void VKAPI_CALL free_memory(VkDevice d, VkDeviceMemory m, const VkAllocationCallbacks* a) {
    (void)d; (void)a;
    if (m) nfreed++;
}

// no image, memory or view may be retired twice, nor a failed allocation's leftover at all
static void retired_once(void) {
    for (int i = 0; i < D.ngarbage; i++) {
        assert(D.garbage[i].mem != (VkDeviceMemory)(uintptr_t)0xdead);
        for (int j = 0; j < i; j++) {
            assert(!D.garbage[i].img || D.garbage[i].img != D.garbage[j].img);
            assert(!D.garbage[i].mem || D.garbage[i].mem != D.garbage[j].mem);
            assert(!D.garbage[i].view || D.garbage[i].view != D.garbage[j].view);
        }
    }
}

// Volume, row and corner copies whose next shape can't be made, then the target grows or its slot is taken.
static void failures(int evict) {
    Target* t = &D.tg[0];
    *t = (Target){.addr = 0x1000, .kw = 64, .kh = 64, .w = 64, .h = 64, .layers = 4, .fmt = VK_FORMAT_R8G8B8A8_UNORM, .gen = 1,
                  .img = (VkImage)++handles, .mem = (VkDeviceMemory)++handles, .view = (VkImageView)++handles};
    D.ngarbage = 0;
    D.spare_max = 1000;
    u32 tsharp[8] = {0, 10u << 20, 15};  // RGBA8, 16 texels
    VkImageView vol = target_volume_view(t, 2), row = target_row_view(t, tsharp, 0), sub = target_region_view(t, 32, 32);
    assert(vol && row && sub != t->view);
    fail_allocs = 1;
    assert(!target_volume_view(t, 3) && !t->vol_img && !t->vol_mem && !t->vol_view);
    tsharp[2] = 31;
    fail_allocs = 1;
    assert(!target_row_view(t, tsharp, 0) && !t->row_img && !t->row_mem && !t->row_view);
    fail_allocs = 1;
    assert(target_region_view(t, 16, 16) == t->view && !t->sub_img && !t->sub_mem && !t->sub_view);
    fail_views = 1;  // a copy without its view is not kept
    assert(!target_volume_view(t, 4) && !t->vol_img && !t->vol_mem && !t->vol_view);
    if (evict) {
        D.ntg = MAX_TARGETS;
        for (int i = 1; i < MAX_TARGETS; i++) D.tg[i].stamp = 1;
        assert(get_target(0x200000, 8, 8, VK_FORMAT_R8G8B8A8_UNORM, 0, 1, 8, 8) == t && !g_spare_bytes);
    } else grow_extent(t, 128, 128);
    spare_forget(t);
    retired_once();
}

// Out of memory: the waiting copies of finished batches are freed at once and the allocation is tried again.
static void reclaim(void) {
    static Target t = {.w = 512, .h = 256, .fmt = VK_FORMAT_R8G8B8A8_UNORM, .img = (VkImage)(uintptr_t)1,
                       .view = (VkImageView)(uintptr_t)1, .gen = 1};
    D.spare_max = 1000;
    D.flushes = 10;
    target_region_view(&t, 100, 100);
    target_region_view(&t, 101, 101);  // 100 waits, parked while batch 11 is recorded
    nfreed = 0;
    fail_allocs = 1;
    assert(target_region_view(&t, 102, 102) == t.view && !nfreed);  // that batch may still run: nothing to free
    target_region_view(&t, 103, 103);
    D.flushes = 11 + NSLOT;
    fail_allocs = 1;
    assert(target_region_view(&t, 104, 104) != t.view && nfreed && !fail_allocs);
    spare_forget(&t);
}

// A grow or promotion that runs out of memory destroys a waiting copy's channel-select view on the way: the rolled back
// target must not hold it again.
static void rollback(int promote) {
    Target t = {.w = 512, .h = 256, .layers = 1, .fmt = VK_FORMAT_R8G8B8A8_UNORM, .img = (VkImage)(uintptr_t)7,
                .view = (VkImageView)(uintptr_t)7, .gen = 1};
    D.spare_max = 1000;
    D.flushes = 100;
    VkImageView a = target_region_view(&t, 100, 100), sw = target_swizzled(&t, a, 4);
    assert(sw != a);
    VkImageView b = target_region_view(&t, 101, 101), kept = target_swizzled(&t, b, 4);  // A waits
    D.flushes = 101 + NSLOT;
    ngone = 0;
    fail_allocs = 2;  // the new image, and again after the reclaim
    if (promote) promote_layers(&t, 2);
    else grow_extent(&t, 1024, 512);
    assert(!fail_allocs && t.w == 512 && t.layers == 1 && t.img == (VkImage)(uintptr_t)7);
    int dead = 0, held = 0;
    for (int i = 0; i < ngone; i++) dead += gone[i] == sw;
    for (int i = 0; i < 4; i++) {
        assert(t.swz_view[i] != sw && t.swz_base[i] != a);
        held += t.swz_view[i] == kept;
    }
    assert(dead == 1 && held == 1);  // the current copy's view stays
    spare_forget(&t);
}

// Render targets chain VkMemoryDedicatedAllocateInfo when vkGetImageMemoryRequirements2 reports a preference;
// transient copies and the opt-out flag keep plain allocations.
static void dedicated_target_memory(void) {
    vkGetImageMemoryRequirements2 = requirements2;
    want_dedicated = VK_TRUE;
    req2_calls = 0; dedicated_allocs = 0; last_dedicated_img = VK_NULL_HANDLE;
    Target t = {.w = 256, .h = 256, .fmt = VK_FORMAT_R8G8B8A8_UNORM};
    assert(make_image(&t) == 0);
    assert(req2_calls == 1 && dedicated_allocs == 1 && last_dedicated_img == t.img);

    // Non-target image_memory() does not request dedicated allocation.
    VkDeviceMemory m = VK_NULL_HANDLE;
    assert(image_memory((VkImage)(uintptr_t)999, &m, NULL) == VK_SUCCESS);
    assert(req2_calls == 1 && dedicated_allocs == 1);

    // Driver reports no preference -> no dedicated pNext chained.
    want_dedicated = VK_FALSE;
    Target t2 = {.w = 256, .h = 256, .fmt = VK_FORMAT_R8G8B8A8_UNORM};
    assert(make_image(&t2) == 0);
    assert(req2_calls == 2 && dedicated_allocs == 1);

    // Opt-out disables the requirements2 path completely.
    want_dedicated = VK_TRUE;
    D.no_dedicated = 1;
    Target t3 = {.w = 256, .h = 256, .fmt = VK_FORMAT_R8G8B8A8_UNORM};
    assert(make_image(&t3) == 0);
    assert(req2_calls == 2 && dedicated_allocs == 1);
    D.no_dedicated = 0;

    // Missing function pointer falls back cleanly to vkGetImageMemoryRequirements.
    vkGetImageMemoryRequirements2 = NULL;
    Target t4 = {.w = 256, .h = 256, .fmt = VK_FORMAT_R8G8B8A8_UNORM};
    assert(make_image(&t4) == 0);
    assert(req2_calls == 2 && dedicated_allocs == 1);
}

int main(void) {
    vkCreateImage = create_image; vkGetImageMemoryRequirements = requirements; vkAllocateMemory = allocate;
    vkBindImageMemory = bind_memory; vkCreateImageView = create_view; vkCmdPipelineBarrier = barrier; vkCmdCopyImage = copy;
    vkDestroyImage = destroy_image; vkDestroyImageView = destroy_view; vkFreeMemory = free_memory;
    static Target t = {.w = 512, .h = 256, .fmt = VK_FORMAT_R8G8B8A8_UNORM, .img = (VkImage)(uintptr_t)1,
                       .view = (VkImageView)(uintptr_t)1, .gen = 1};
    D.spare_max = 1000;
    D.now = 1;

    VkImageView a = target_region_view(&t, 256, 128), b = target_region_view(&t, 128, 64);
    assert(a != b && made == 2 && copies == 2);
    for (int i = 0; i < 100; i++)
        assert(target_region_view(&t, 256, 128) == a && target_region_view(&t, 128, 64) == b);
    assert(made == 2 && copies == 2 && D.img_made[IMG_SUB] == 2);  // unchanged target: nothing made, nothing copied
    t.gen++;
    assert(target_region_view(&t, 256, 128) == a && copies == 3);  // drawn into: the waiting copy is refilled

    D.spare_max = 250;  // two waiting copies fit
    for (u32 w = 10; w < 20; w++) target_region_view(&t, w, w);
    assert(g_spare_bytes <= 250 && D.ngarbage > 0);
    D.now += 2 * SPARE_IDLE_NS;
    spare_expire();
    assert(!g_spare_bytes);
    int n = D.ngarbage;
    target_region_view(&t, 30, 30);  // the current one waits again
    spare_forget(&t);
    assert(!g_spare_bytes && D.ngarbage == n + 1);
    D.spare_max = 0;  // nothing may wait: retired at once
    n = D.ngarbage;
    target_region_view(&t, 31, 31);
    assert(!g_spare_bytes && D.ngarbage == n + 1);
    reclaim();
    failures(0);
    failures(1);
    rollback(0);
    rollback(1);
    dedicated_target_memory();
    puts("copy_spare_test: ok");
    return 0;
}
