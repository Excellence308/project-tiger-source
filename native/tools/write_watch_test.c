// SPDX-License-Identifier: GPL-2.0-or-later
// Unit tests for Linux page write-watch invalidation, canonical target scale/range lookup,
// per-slot UV crop mask, dual-source blend factors, feedback loop defaults, stencil refs,
// and Vulkan compute pipeline dispatch. No GPU or game inputs required.
#define _GNU_SOURCE
#include "../src/draw.c"
#undef NDEBUG
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/mman.h>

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
VkPhysicalDevice d1vk_physical(void) { return VK_NULL_HANDLE; }
VkQueue d1vk_queue(void) { return VK_NULL_HANDLE; }
const u32* d1_gpu_pages(u64* gen) { if (gen) *gen = 0; return NULL; }
_Atomic u64 d1_valid_bitmap[D1_GPU_PAGES / 64];
int d1_desc_value_slow(void* ctx, const GcnRef* r, int dwords, u32 out[8]) {
    memset(out, 0, (size_t)dwords * 4u);
    return -1;
}
pthread_mutex_t* d1vk_lock(void) {
    static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
    return &m;
}
void d1vk_sync_memory_cb(VkCommandBuffer cb) {}
u64 d1_mem_maps_gen(void) { return 1; }
u64 d1_ws_now(void) { return 0; }
void d1_ws_add(const char* what, u64 ra, u64 t0) {}
int d1_vk_guest_buffer(u64 addr, u64 len, VkBuffer* buf, u64* off) {
    *buf = (VkBuffer)(uintptr_t)0x5555;
    *off = addr & 0xfffu;
    return 0;
}

static void test_write_watch_512k(void) {
#if defined(__linux__) && defined(__x86_64__)
    unsetenv("D1_WRITE_WATCH");
    assert(ww_opt_enabled());
    assert(ww_init() == 1);
    assert(ww_active());

    const size_t len = 512u << 10;
    u8* buf = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(buf != MAP_FAILED);
    for (size_t i = 0; i < len; i++) buf[i] = (u8)(i * 131u + 7u);

    // Find an interior 1-byte offset inside the 512 KiB buffer that vram_buf_hash() misses.
    size_t blind_off = 0;
    u64 orig_vram_h = vram_buf_hash(buf, len);
    for (size_t off = 128 * 1024 + 512; off < 384 * 1024; off += 37) {
        buf[off] ^= 0x5Au;
        u64 h2 = vram_buf_hash(buf, len);
        buf[off] ^= 0x5Au;
        if (h2 == orig_vram_h) {
            blind_off = off;
            break;
        }
    }
    assert(blind_off != 0);

    // Arm write-watch on the entire 512 KiB buffer.
    u64 base = (u64)(uintptr_t)buf;
    assert(ww_arm(base, len) == 0);
    assert(ww_pages_armed() == len / WW_PAGE_SIZE);
    assert(!ww_range_dirty(base, len));
    assert(!ww_page_dirty(base + blind_off));

    // Also register a watched VramBuf span covering this buffer to test end-to-end invalidation.
    D.vram_ok = 1;
    D.write_watch_on = 1;
    D.ww_seen_seq = ww_dirty_seq();
    VramBuf* vb = vram_ht_insert_promoted(base, len, 0, len, orig_vram_h);
    assert(vb != NULL);
    assert(ww_arm(base, len) == 0);  // second ref on same pages
    vb->watched = 1;
    D.vram_entries++;
    D.vram_bytes += len;

    u64 faults_before = ww_fault_count();
    u8 expect = (u8)(buf[blind_off] ^ 0xA5u);

    // Single 1-byte CPU write at the blind-spot offset: SIGSEGV handler must catch it,
    // mark that exact 4 KiB page dirty, restore RW, and resume without crashing.
    buf[blind_off] = expect;
    assert(buf[blind_off] == expect);
    assert(ww_fault_count() == faults_before + 1);
    assert(ww_range_dirty(base, len));
    assert(ww_page_dirty(base + blind_off));
    assert(!ww_page_dirty(base + blind_off - WW_PAGE_SIZE));
    assert(!ww_page_dirty(base + blind_off + WW_PAGE_SIZE));

    // vram_buf_hash() still thinks the buffer is unchanged, but write-watch catches it!
    assert(vram_buf_hash(buf, len) == orig_vram_h);

    // Next poll invalidates the exact VramBuf immediately.
    u64 inv_before = D.vram_inv_verify;
    vram_poll_cpu_invalidations();
    assert(!vram_ht_find(base, len));
    assert(D.vram_inv_verify == inv_before + 1);

    // Release our direct test watch ref and verify clean teardown.
    ww_unwatch(base, len);
    assert(ww_pages_armed() == 0);
    // Writing another previously-armed page now succeeds without faulting.
    u64 faults_after = ww_fault_count();
    buf[4096] = 0x33;
    assert(buf[4096] == 0x33 && ww_fault_count() == faults_after);

    ww_forget_range(base, base + len);
    WwRegion* r0 = ww_find_region((base >> WW_REGION_SHIFT) + 1);
    assert(r0 != NULL);
    assert((__atomic_load_n(&r0->ever_watched_mask, __ATOMIC_ACQUIRE) &
            ww_region_page_mask(base & ~WW_REGION_MASK, base, base + len)) == 0);

    assert(munmap(buf, len) == 0);

    // Verify D1_WRITE_WATCH=0 opt-out.
    setenv("D1_WRITE_WATCH", "0", 1);
    assert(!ww_opt_enabled());
    unsetenv("D1_WRITE_WATCH");
#endif
}

#if defined(__linux__) && defined(__x86_64__)
typedef struct {
    u8* buf;
    size_t len;
    _Atomic int stop;
    _Atomic u64 writes;
} WwStressCtx;

static void* ww_stress_writer(void* arg) {
    WwStressCtx* ctx = (WwStressCtx*)arg;
    u32 v = 1;
    while (!__atomic_load_n(&ctx->stop, __ATOMIC_RELAXED)) {
        // Sequential 48-byte stores crossing every 4 KiB page boundary (mirrors guest job workers).
        for (size_t off = 0; off + 48 <= ctx->len; off += 48) {
            u32* p = (u32*)(ctx->buf + off);
            p[0] = v;
            p[4] = v ^ 0x55AA55AAu;
            p[11] = v + 1;
            v++;
        }
        __atomic_fetch_add(&ctx->writes, 1, __ATOMIC_RELAXED);
    }
    return NULL;
}

static void* ww_stress_disarmer(void* arg) {
    WwStressCtx* ctx = (WwStressCtx*)arg;
    u64 base = (u64)(uintptr_t)ctx->buf;
    size_t step = 0;
    while (!__atomic_load_n(&ctx->stop, __ATOMIC_RELAXED)) {
        u64 off = (step++ * 16384u) % ctx->len;
        ww_disarm_range(base + off, base + off + 16384u);
    }
    return NULL;
}
#endif

static void test_write_watch_concurrent_race(void) {
#if defined(__linux__) && defined(__x86_64__)
    const size_t len = 256u << 10;
    u8* buf = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(buf != MAP_FAILED);
    u64 base = (u64)(uintptr_t)buf;

    WwStressCtx ctx = {.buf = buf, .len = len};
    pthread_t w1, w2, dis;
    assert(pthread_create(&w1, NULL, ww_stress_writer, &ctx) == 0);
    assert(pthread_create(&w2, NULL, ww_stress_writer, &ctx) == 0);
    assert(pthread_create(&dis, NULL, ww_stress_disarmer, &ctx) == 0);

    for (int i = 0; i < 400; i++) {
        assert(ww_arm(base, len) == 0);
        // Yield briefly so concurrent writers hit PROT_READ while ww_unwatch/ww_disarm_range race.
        for (int spin = 0; spin < 64; spin++) __builtin_ia32_pause();
        ww_unwatch(base, len);
    }
    __atomic_store_n(&ctx.stop, 1, __ATOMIC_RELAXED);
    pthread_join(w1, NULL);
    pthread_join(w2, NULL);
    pthread_join(dis, NULL);

    assert(__atomic_load_n(&ctx.writes, __ATOMIC_RELAXED) > 0);
    assert(ww_pages_armed() == 0);
    // All pages must be writable with zero new faults after teardown.
    u64 f0 = ww_fault_count();
    memset(buf, 0x77, len);
    assert(ww_fault_count() == f0);

    ww_forget_range(base, base + len);
    assert(munmap(buf, len) == 0);

    // Verify exponential cooldown backoff on repeatedly invalidated VRAM chunks.
    memset(g_vram_ccand, 0, sizeof g_vram_ccand);
    u64 key = 0x12345ull;
    vram_chunk_note_cooldown(key, 1000, 0);
    u32 set = vram_chunk_cand_set(key);
    VramChunkCand* c = (g_vram_ccand[set][0].key == key) ? &g_vram_ccand[set][0] : &g_vram_ccand[set][1];
    assert(c->strikes == 1 && c->cool_until == 1000 + VRAM_CHUNK_COOLDOWN);
    vram_chunk_note_cooldown(key, 2000, c->strikes);
    assert(c->strikes == 2 && c->cool_until == 2000 + (VRAM_CHUNK_COOLDOWN << 1));
    vram_chunk_note_cooldown(key, 3000, c->strikes);
    assert(c->strikes == 3 && c->cool_until == 3000 + (VRAM_CHUNK_COOLDOWN << 2));
#endif
}

static void test_target_canonical_and_crop_mask(void) {
    // Scaled 1440p target with canonical 1080p guest dimensions.
    Target t1440 = {.w = 2560, .h = 1440, .kw = 2560, .kh = 1440, .fmt = VK_FORMAT_R8G8B8A8_UNORM, .layers = 1};
    target_set_canonical(&t1440, 1920, 1080);
    assert(t1440.guest_w == 1920 && t1440.guest_h == 1080);
    assert(t1440.scale_x > 1.33f && t1440.scale_x < 1.34f);
    assert(whole_target_sample(&t1440, 2560, 1440));
    assert(whole_target_sample(&t1440, 1920, 1080));
    assert(whole_target_sample(&t1440, 2048, 1152));
    assert(!whole_target_sample(&t1440, 1280, 720));

    // Unscaled 1080p target: 1600x900 (>70% of 1920x1080) must NOT be treated as whole target!
    Target t1080 = {.w = 1920, .h = 1080, .kw = 1920, .kh = 1080, .fmt = VK_FORMAT_R8G8B8A8_UNORM, .layers = 1};
    target_set_canonical(&t1080, 1920, 1080);
    assert(t1080.scale_x == 1.0f && t1080.scale_y == 1.0f);
    assert(whole_target_sample(&t1080, 1920, 1080));
    assert(!whole_target_sample(&t1080, 1600, 900));

    // 2x scaled shadow cascade.
    Target tshad = {.w = 2048, .h = 2048, .kw = 2048, .kh = 2048, .fmt = VK_FORMAT_D32_SFLOAT, .depth = 1, .layers = 1};
    target_set_canonical(&tshad, 1024, 1024);
    assert(tshad.scale_x == 2.0f && tshad.scale_y == 2.0f);
    assert(whole_target_sample(&tshad, 1024, 1024));
    assert(!whole_target_sample(&tshad, 512, 512));

    // Interval/range target lookup for interior slice offsets.
    D.ntg = 1;
    D.tg_lo = ~0ull;
    D.tg_hi = 0;
    D.tg[0] = (Target){
        .addr = 0x20000000ull, .w = 256, .h = 256, .kw = 256, .kh = 256,
        .fmt = VK_FORMAT_R8G8B8A8_UNORM, .layers = 4, .fresh = 0, .stamp = 10, .addr_next = -1,
    };
    target_update_footprint(&D.tg[0]);
    tg_ht_rebuild();
    u64 off = ~0ull;
    assert(find_target_range(0x20000000ull, &off) == &D.tg[0] && off == 0);
    u64 slice2 = 2ull * 256 * 256 * 4;
    assert(find_target_range(0x20000000ull + slice2, &off) == &D.tg[0] && off == slice2);
    assert(find_target_range(0x20000000ull + 4ull * 256 * 256 * 4, &off) == NULL);
    assert(find_target_range(0x10000000ull, &off) == NULL);
    D.ntg = 0;
    tg_ht_rebuild();

    // Per-slot clamp mask: slot 0 clamps (linear), slot 1 wraps (nearest).
    u32 smp[2][4] = {
        {(2u) | (2u << 3), 0, (1u << 20) | (1u << 22), 0},  // CLAMP_TO_EDGE + linear
        {(0u) | (0u << 3), 0, 0, 0},                        // REPEAT (wrap) + nearest
    };
    u16 lmask = 0;
    u16 cmask = stage_crop_slot_mask(smp, 2, 2, &lmask);
    assert(cmask == 0x1u && lmask == 0x1u);

    // Both samplers clamp -> both slots eligible.
    smp[1][0] = (2u) | (2u << 3);
    cmask = stage_crop_slot_mask(smp, 2, 2, &lmask);
    assert(cmask == 0x3u && lmask == 0x1u);

    // Single wrapping sampler -> no slot eligible.
    u32 wrap1[1][4] = {{0, 0, 0, 0}};
    assert(stage_crop_slot_mask(wrap1, 1, 3, &lmask) == 0);

    // Zero samplers (load-only stage) -> all slots eligible.
    assert(stage_crop_slot_mask(wrap1, 0, 3, &lmask) == 0x7u && lmask == 0);
}

static void test_blend_stencil_feedback(void) {
    // Dual-source blend mapping.
    assert(BLEND[15] == VK_BLEND_FACTOR_SRC1_COLOR);
    assert(BLEND[16] == VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR);
    assert(BLEND[17] == VK_BLEND_FACTOR_SRC1_ALPHA);
    assert(BLEND[18] == VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA);

    D.dev = (VkDevice)(uintptr_t)1;
    D.dual_src_blend_ok = 1;
    assert(bf(15) == VK_BLEND_FACTOR_SRC1_COLOR);
    assert(bf(16) == VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR);
    assert(bf(17) == VK_BLEND_FACTOR_SRC1_ALPHA);
    assert(bf(18) == VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA);
    D.dual_src_blend_ok = 0;
    assert(bf(15) == VK_BLEND_FACTOR_SRC_COLOR);
    assert(bf(16) == VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR);
    assert(bf(17) == VK_BLEND_FACTOR_SRC_ALPHA);
    assert(bf(18) == VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA);
    D.dev = VK_NULL_HANDLE;

    // Feedback barrier defaults to ON (opt-out via D1_FEEDBACK_BARRIER=0).
    unsetenv("D1_FEEDBACK_BARRIER");
    assert(feedback_barrier() == 1);

    // Attachment feedback loop layout selection.
    D.feedback_loop_ok = 0;
    assert(img_use_layout(IMG_COLOR_GENERAL) == VK_IMAGE_LAYOUT_GENERAL);
    assert(img_use_layout(IMG_DEPTH_GENERAL) == VK_IMAGE_LAYOUT_GENERAL);
#ifdef VK_EXT_attachment_feedback_loop_layout
    D.feedback_loop_ok = 1;
    assert(img_use_layout(IMG_COLOR_GENERAL) == VK_IMAGE_LAYOUT_ATTACHMENT_FEEDBACK_LOOP_OPTIMAL_EXT);
    assert(img_use_layout(IMG_DEPTH_GENERAL) == VK_IMAGE_LAYOUT_ATTACHMENT_FEEDBACK_LOOP_OPTIMAL_EXT);
    D.feedback_loop_ok = 0;
#endif

    // Stencil reference must never corrupt TEST_VAL with OP_VAL when REPLACE_OP isn't active.
    u32 rm = 0x77u | (0xffu << 8) | (0xffu << 16) | (0x22u << 24);  // TEST=0x77, CMASK=ff, WMASK=ff, OP=0x22
    u32 rm_nowrite = 0x77u | (0xffu << 8) | (0x00u << 16) | (0x22u << 24);
    // Write mask 0 -> always TEST_VAL even if REPLACE_OP is set.
    assert(stencil_ref(0x040u, rm_nowrite, VK_COMPARE_OP_ALWAYS, 1) == 0x77u);
    // Real comparison (EQUAL) -> never overwrite TEST_VAL with OP_VAL.
    assert(stencil_ref(0x040u, rm, VK_COMPARE_OP_EQUAL, 1) == 0x77u);
    // ALWAYS with fail=REPLACE_OP (unreachable!) and zpass=KEEP -> stays TEST_VAL.
    assert(stencil_ref(0x004u, rm, VK_COMPARE_OP_ALWAYS, 1) == 0x77u);
    // ALWAYS with zpass=REPLACE_OP and OP_VAL=0x22 -> uses OP_VAL.
    assert(stencil_ref(0x040u, rm, VK_COMPARE_OP_ALWAYS, 1) == 0x22u);
    // ALWAYS with zfail=REPLACE_OP when depth_test=0 (unreachable!) -> stays TEST_VAL.
    assert(stencil_ref(0x400u, rm, VK_COMPARE_OP_ALWAYS, 0) == 0x77u);
    assert(stencil_ref(0x400u, rm, VK_COMPARE_OP_ALWAYS, 1) == 0x22u);
    // REPLACE_OP with OP_VAL=0 maps to VK_STENCIL_OP_ZERO (preserves TEST_VAL!).
    assert(stencil_op(4, 0x00ffff77u) == VK_STENCIL_OP_ZERO);
    assert(stencil_op(4, rm) == VK_STENCIL_OP_REPLACE);
    // GCN bitwise logic stencil ops (10..15) are guarded cleanly to KEEP.
    for (u32 op = 10; op <= 15; op++) assert(stencil_op(op, rm) == VK_STENCIL_OP_KEEP);
}

// Synthetic Vulkan mocks for compute dispatch testing.
static int cs_pipes_created, cs_dispatches, cs_indirects, cs_barriers, cs_pushes;
static u32 cs_last_gx, cs_last_gy, cs_last_gz;
static VkPipelineStageFlags2 cs_last_dst_stage;

static VkResult VKAPI_CALL mock_dsl(VkDevice d, const VkDescriptorSetLayoutCreateInfo* ci,
                                    const VkAllocationCallbacks* a, VkDescriptorSetLayout* out) {
    *out = (VkDescriptorSetLayout)(uintptr_t)0x10;
    return VK_SUCCESS;
}
static VkResult VKAPI_CALL mock_pl(VkDevice d, const VkPipelineLayoutCreateInfo* ci,
                                   const VkAllocationCallbacks* a, VkPipelineLayout* out) {
    *out = (VkPipelineLayout)(uintptr_t)0x20;
    return VK_SUCCESS;
}
static VkResult VKAPI_CALL mock_dp(VkDevice d, const VkDescriptorPoolCreateInfo* ci,
                                   const VkAllocationCallbacks* a, VkDescriptorPool* out) {
    *out = (VkDescriptorPool)(uintptr_t)0x30;
    return VK_SUCCESS;
}
static VkResult VKAPI_CALL mock_alloc_ds(VkDevice d, const VkDescriptorSetAllocateInfo* ai, VkDescriptorSet* out) {
    *out = (VkDescriptorSet)(uintptr_t)0x40;
    return VK_SUCCESS;
}
static VkResult VKAPI_CALL mock_sm(VkDevice d, const VkShaderModuleCreateInfo* ci,
                                   const VkAllocationCallbacks* a, VkShaderModule* out) {
    *out = (VkShaderModule)(uintptr_t)0x50;
    return VK_SUCCESS;
}
static VkResult VKAPI_CALL mock_cp(VkDevice d, VkPipelineCache pc, u32 n, const VkComputePipelineCreateInfo* ci,
                                   const VkAllocationCallbacks* a, VkPipeline* out) {
    assert(n == 1 && ci->stage.stage == VK_SHADER_STAGE_COMPUTE_BIT);
    cs_pipes_created++;
    *out = (VkPipeline)(uintptr_t)(0x100 + cs_pipes_created);
    return VK_SUCCESS;
}
static void VKAPI_CALL mock_upd_ds(VkDevice d, u32 nw, const VkWriteDescriptorSet* w, u32 nc, const VkCopyDescriptorSet* c) {}
static void VKAPI_CALL mock_bar2(VkCommandBuffer cb, const VkDependencyInfo* dep) {
    cs_barriers++;
    if (dep->memoryBarrierCount) cs_last_dst_stage |= dep->pMemoryBarriers[0].dstStageMask;
}
static void VKAPI_CALL mock_bind_pipe(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipeline p) {
    assert(bp == VK_PIPELINE_BIND_POINT_COMPUTE && p != VK_NULL_HANDLE);
}
static void VKAPI_CALL mock_bind_ds(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipelineLayout pl,
                                    u32 first, u32 n, const VkDescriptorSet* ds, u32 nd, const u32* dyn) {
    assert(bp == VK_PIPELINE_BIND_POINT_COMPUTE && n == 1);
}
static void VKAPI_CALL mock_push(VkCommandBuffer cb, VkPipelineLayout pl, VkShaderStageFlags st,
                                 u32 off, u32 sz, const void* data) {
    assert(st == VK_SHADER_STAGE_COMPUTE_BIT && off == 0 && sz == GCN_CS_PUSH_SIZE);
    cs_pushes++;
}
static void VKAPI_CALL mock_dispatch(VkCommandBuffer cb, u32 x, u32 y, u32 z) {
    cs_dispatches++;
    cs_last_gx = x; cs_last_gy = y; cs_last_gz = z;
}
static void VKAPI_CALL mock_dispatch_ind(VkCommandBuffer cb, VkBuffer buf, VkDeviceSize off) {
    assert(buf != VK_NULL_HANDLE);
    cs_indirects++;
}
static VkResult VKAPI_CALL mock_begin_cb(VkCommandBuffer cb, const VkCommandBufferBeginInfo* bi) { return VK_SUCCESS; }

static void test_compute_dispatch(void) {
    vkCreateDescriptorSetLayout = mock_dsl;
    vkCreatePipelineLayout = mock_pl;
    vkCreateDescriptorPool = mock_dp;
    vkAllocateDescriptorSets = mock_alloc_ds;
    vkCreateShaderModule = mock_sm;
    vkCreateComputePipelines = mock_cp;
    vkUpdateDescriptorSets = mock_upd_ds;
    vkCmdPipelineBarrier2 = mock_bar2;
    vkCmdBindPipeline = mock_bind_pipe;
    vkCmdBindDescriptorSets = mock_bind_ds;
    vkCmdPushConstants = mock_push;
    vkCmdDispatch = mock_dispatch;
    vkCmdDispatchIndirect = mock_dispatch_ind;
    vkBeginCommandBuffer = mock_begin_cb;

    D.ok = 1;
    D.recording = 1;
    D.cb = (VkCommandBuffer)(uintptr_t)0x99;
    D.buf_wr_stage = VK_PIPELINE_STAGE_2_COPY_BIT;
    D.buf_wr_access = VK_ACCESS_2_TRANSFER_WRITE_BIT;

    static const u32 fake_spirv[4] = {0x07230203u, 0x00010500u, 0, 1};
    u32 user[16] = {1, 2, 3, 4};
    u64 ssbo_a[1] = {0x40000000ull}, ssbo_s[1] = {4096};
    D1ComputeDispatch d = {
        .spirv = fake_spirv, .spirv_words = 4, .shader_key = 0x12345600ull,
        .user = user, .gx = 8, .gy = 4, .gz = 1,
        .ssbo_addr = ssbo_a, .ssbo_size = ssbo_s, .nssbo = 1, .writes_guest_mem = 1,
    };
    assert(d1_draw_dispatch_compute(&d) == 0);
    assert(cs_pipes_created == 1 && cs_dispatches == 1 && cs_pushes == 1 && cs_barriers == 1);
    assert(cs_last_gx == 8 && cs_last_gy == 4 && cs_last_gz == 1);
    assert(cs_last_dst_stage & VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    assert(D.buf_wr_stage & VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);

    // Second dispatch with same SPIR-V/key reuses cached pipeline and executes indirect dispatch.
    d.indirect = 1;
    d.indirect_addr = 0x40001000ull;
    assert(d1_draw_dispatch_compute(&d) == 0);
    assert(cs_pipes_created == 1 && cs_indirects == 1 && cs_pushes == 2);
    assert(cs_last_dst_stage & VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT);
    assert(D.cs_dispatches == 2);
}

static void test_write_watch_tex_seq_split(void) {
#if defined(__linux__) && defined(__x86_64__)
    assert(ww_active());
    const size_t len = 16384;
    u8* buf_vb = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    u8* buf_tex = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(buf_vb != MAP_FAILED && buf_tex != MAP_FAILED);
    u64 a_vb = (u64)(uintptr_t)buf_vb, a_tex = (u64)(uintptr_t)buf_tex;

    assert(ww_arm(a_vb, len) == 0);
    assert(ww_arm_tex(a_tex, len) == 0);
    u64 all_seq = ww_dirty_seq();
    u64 tex_seq = ww_tex_dirty_seq();

    // Fault on VB page must advance all_seq but MUST NOT advance tex_dirty_seq.
    buf_vb[128] = 0x42;
    assert(ww_dirty_seq() > all_seq);
    assert(!ww_has_new_tex_faults(&tex_seq));

    // Fault on texture page MUST advance tex_dirty_seq.
    buf_tex[256] = 0x99;
    assert(ww_has_new_tex_faults(&tex_seq));
    assert(!ww_has_new_tex_faults(&tex_seq));

    ww_unwatch(a_vb, len);
    ww_unwatch_tex(a_tex, len);
    assert(ww_pages_armed() == 0);
    ww_forget_range(a_vb, a_vb + len);
    ww_forget_range(a_tex, a_tex + len);
    assert(munmap(buf_vb, len) == 0 && munmap(buf_tex, len) == 0);
#endif
}

int main(void) {
    test_write_watch_512k();
    test_write_watch_tex_seq_split();
    test_write_watch_concurrent_race();
    test_target_canonical_and_crop_mask();
    test_blend_stencil_feedback();
    test_compute_dispatch();
    puts("PASS: write-watch 512 KiB 1-byte trap, concurrent arm/unwatch/disarm stress, backoff, canonical scale/range, crop mask, dual-src blend, feedback, stencil, compute");
    return 0;
}
