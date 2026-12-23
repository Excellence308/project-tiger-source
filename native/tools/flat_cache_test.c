// SPDX-License-Identifier: GPL-2.0-or-later
// Production descriptor preparation with synthetic guest and shadow memory.
// Run with --bench to measure thread CPU time per synthetic block.
#include "../src/draw.c"
#include <assert.h>

_Atomic u64 d1_valid_bitmap[D1_GPU_PAGES / 64];
static _Alignas(D1_GPU_PAGE) u32 tables[2048][32];
static _Alignas(64) u8 stream[2048][128], shadow[2 << 20], constants[3][128];
static u64 valid_end;

int d1_mem_valid(u64 a, u64 n) {
    return a >= (u64)tables && a < valid_end && n <= valid_end - a;
}
int d1_vk_guest_dev(u64 a, u64 n, u64* dev) { *dev = a + (1ull << 35); return 0; }
int d1vk_extra2_ok(void) { return 1; }
int d1_vk_guest_buffer(u64 addr, u64 len, VkBuffer* buf, u64* off) { abort(); }
void d1_log(const char* fmt, ...) { abort(); }
u64 d1_tsc_freq(void) { return 0; }
#define X(n) PFN_##n n;
FUNCS(X)
#undef X

static void descriptor(u32* v, u64 addr) {
    v[0] = addr;
    v[1] = (addr >> 32) | 16u << 16;
    v[2] = 8;
    v[3] = 0x20007;
}

static void batch(void) {
    D.flushes++;
    D.sh_off = 0;
    vsh_batch_epoch_bump();
    if (!(D.flushes % 4)) vsh_frame_epoch_bump();
}

static u32* block(const ShaderEnt* e, const void* ptr) {
    u32 user[2] = {(u32)(uintptr_t)ptr, (uintptr_t)ptr >> 32};
    u64 ga = flat_fill(e, user);
    assert(ga >= SHADOW_VA && ga + e->flat_dwords * 4u <= SHADOW_VA + D.sh_off);
    return (u32*)(shadow + (ga - SHADOW_VA));
}

static void fill_dma(void* dest, u32 value) {
    u64 a = (u64)dest;
    D.dma[0] = (typeof(D.dma[0])){.a = a, .b = a + 4, .tl = 1, .fill = 1, .val = value};
    D.ndma = 1;
    dma_note(D.dma);
    D.dma_gen++;
}

static void test_gather(void) {
    static GcnFlat packed[] = {
        {.ref = {.nlevels = 1}, .dwords = 4},
        {.ref = {.nlevels = 1, .offs = {16}}, .dwords = 4, .at = 4}
    };
    static GcnFlat sparse[] = {
        {.ref = {.nlevels = 1, .offs = {32}}, .dwords = 2},
        {.ref = {.nlevels = 1, .offs = {4}}, .dwords = 1, .at = 2}
    };
    static GcnFlat indirect[] = {{.ref = {.nlevels = 2, .offs = {0, 4}}, .dwords = 1}};
    ShaderEnt e = {.flat = packed, .nflat = 2, .flat_dwords = 8};
    ShaderEnt s = {.flat = sparse, .nflat = 2, .flat_dwords = 3};
    ShaderEnt p = {.flat = indirect, .nflat = 1, .flat_dwords = 1};
    for (u32 i = 0; i < 32; i++) tables[0][i] = i + 1;
    u32* first = block(&e, tables[0]);
    assert(!memcmp(first, tables[0], 32) && first == block(&e, tables[0]));
    // Simulate a matching tag with different comparison bytes.
    g_fc_raw[0] ^= 1;
    u32* second = block(&e, tables[0]);
    assert(second != first && second[0] == tables[0][0]);
    tables[0][6] = 71;
    assert(block(&e, tables[0])[6] == 71 && first[6] == 7);
    u32 want[] = {9, 10, 2};
    assert(!memcmp(block(&s, tables[0]), want, sizeof want));
    tables[1][0] = (u32)(u64)tables[0];
    assert(*block(&p, tables[1]) == 2);
    tables[1][0] += 4;
    assert(*block(&p, tables[1]) == 3);
    fill_dma(tables[1], (u32)(u64)tables[0]);
    assert(*block(&p, tables[1]) == 2);
    dma_prune_with(1);

    fill_dma(&tables[0][4], 77);
    assert(block(&e, tables[0])[4] == 77 && tables[0][4] == 5);
    dma_prune_with(1);
    assert(block(&e, tables[0])[4] == 5);

    // The first load is still mapped, while the next page has been unmapped.
    u64 boundary = (u64)tables + D1_GPU_PAGE, pg = boundary >> D1_GPU_PAGE_SHIFT;
    u32* last = (u32*)(boundary - 16);
    last[0] = 11;
    tables[D1_GPU_PAGE / sizeof tables[0]][0] = 13;
    assert(block(&e, last)[4] == 13);
    d1_valid_bitmap[pg >> 6] &= ~(1ull << (pg & 63));
    valid_end = boundary;
    u32* partial = block(&e, last);
    assert(partial[0] == 11 && !partial[4]);
    valid_end = (u64)tables + sizeof tables;
    d1_valid_bitmap[pg >> 6] |= 1ull << (pg & 63);

    g_wb_lo = (u64)tables;
    g_wb_hi = g_wb_lo + 32;
    g_wb_watch[0] = (WbWatch){.addr = g_wb_lo, .end = g_wb_hi};
    g_nwb_watch = 1;
    assert(block(&e, tables[0])[6] == 71 && g_wb_watch[0].v_reads == 2);
}

static u64 direct(const u32* v) {
    assert(v[1] & 0x8000u);
    return v[0] | ((u64)(v[1] & 0x7fffu) << 32);
}

static void test_targets(void) {
    static GcnFlat load = {.ref = {.nlevels = 1}, .dwords = 4};
    ShaderEnt e = {.flat = &load, .nflat = 1, .flat_dwords = 4, .nvsh = 1};
    u32* v = tables[2];
    batch();
    // Identical raw descriptors acquire new dependencies during a batch.
    descriptor(v, (u64)constants[0]);
    assert(direct(block(&e, v)) == (u64)constants + (1ull << 35));
    constants[0][0] = 17;
    dump_note((u64)constants[0], 128);
    u64 off = direct(block(&e, v)) - D.sh_dev;
    assert(off < D.sh_off && shadow[off] == 17);
    constants[0][0] = 23;
    dump_note((u64)constants[0], 128);
    u64 next = direct(block(&e, v)) - D.sh_dev;
    assert(next < D.sh_off && shadow[next] == 23 && shadow[off] == 17);

    descriptor(v, (u64)constants[1]);
    assert(direct(block(&e, v)) == (u64)constants[1] + (1ull << 35));
    d1_draw_note_stream((u64)constants[1], 128);
    assert(direct(block(&e, v)) - D.sh_dev < D.sh_off);
    fill_dma(constants[1], 7);
    assert(!memcmp(block(&e, v), v, 16));
    dma_prune_with(1);
    assert(direct(block(&e, v)) - D.sh_dev < D.sh_off);

    descriptor(v, (u64)constants[2]);
    block(&e, v);
    g_wb_hi = (u64)constants[2] + 128;
    if (g_wb_lo > (u64)constants[2]) g_wb_lo = (u64)constants[2];
    g_wb_watch[1] = (WbWatch){.addr = (u64)constants[2], .end = g_wb_hi};
    g_nwb_watch++;
    vsh_static_epoch_bump();
    vsh_frame_epoch_bump();
    block(&e, v);
    assert(g_wb_watch[1].v_reads == 1 && g_wb_watch[1].v_reads_direct == 1);

    // DEVICE_LOCAL linear writeback V# redirect: redirects straight to vram_dev.
    g_wb_watch[1].vram_buf = (VkBuffer)(uintptr_t)1;
    g_wb_watch[1].vram_dev = 1ull << 38;
    g_wb_watch[1].vram_size = 128;
    g_wb_watch[1].vram_only = 1;
    g_wb_mode_gen++;
    vsh_static_epoch_bump();
    vsh_frame_epoch_bump();
    assert(direct(block(&e, v)) == (1ull << 38));
    g_wb_watch[1].vram_only = 0;
    g_wb_mode_gen++;
    vsh_static_epoch_bump();
    vsh_frame_epoch_bump();

    u64 base = 1ull << 32;
    descriptor(v, base);
    D.vram_dev = 1ull << 37;
    assert(vram_chunk_ht_insert((base >> VRAM_CHUNK_SHIFT) + 1, 0, 0));
    assert(direct(block(&e, v)) == D.vram_dev);
    vram_cache_invalidate(base, 128);
    assert(direct(block(&e, v)) == base + (1ull << 35));

    // Room for the target but not the final block. A retry may reuse the
    // snapshot but cannot return an unpublished flat cache entry.
    batch();
    descriptor(v, (u64)stream);
    u32 user[2] = {(u32)(u64)v, 0};
    D.sh_end = 128;
    assert(!flat_fill(&e, user) && D.flat_bad == 1);
    assert(g_fc_count == 1 && !g_fc_dwords);
    D.sh_end = sizeof shadow;
    assert(direct(block(&e, v)) == D.sh_dev);
    assert(g_fc_count == 1 && g_fc_dwords == 4);
    stream[0][0] = 81;
    batch();
    assert(direct(block(&e, v)) == D.sh_dev && shadow[0] == 81);
}

// Exercise collisions across both ways, then exhaust the CPU mirror and
// confirm that lookups still work and a new batch recycles its storage.
static void test_flat_slots(void) {
    static GcnFlat load = {.ref = {.nlevels = 1}, .dwords = 1};
    ShaderEnt e = {.flat = &load, .nflat = 1, .flat_dwords = 1};
    u32* src = tables[3];
    u32 user[] = {(u32)(u64)src, 0};
    batch();
    for (u32 i = 0; i < 4 * FC_BUCKETS; i++) {
        *src = i;
        u32* result = block(&e, src);
        assert(*result == i && result == block(&e, src));
    }
    assert(g_fc_count <= FC_BUCKETS * FC_WAYS && g_fc_dwords == 4 * FC_BUCKETS);
    assert(g_fc_count > FC_BUCKETS);
    u32* last = block(&e, src);
    g_fc_dwords = SLOT_SHADOW / sizeof(u32) - 1;
    *src += 1;
    u32* final = block(&e, src);
    assert(*final == *src && g_fc_dwords == SLOT_SHADOW / sizeof(u32));
    assert(final == block(&e, src));
    *src += 1;
    assert(!flat_fill(&e, user));
    assert(*last + 1 == *final);
    batch();
    assert(*block(&e, src) == *src && g_fc_count == 1 && g_fc_dwords == 1);
}

static void test_user_vsharps(void) {
    batch();
    u32 u[16] = {0};
    descriptor(u, (u64)stream[0]);
    descriptor(u + 4, (u64)stream[1]);
    descriptor(u + 8, (u64)stream[2]);
    descriptor(u + 12, (u64)stream[3]);
    u[3] = 8;      // A valid swizzle only for proven descriptors.
    u[6] = 0;      // Empty buffer.
    u[8] |= 1;     // Misaligned base.
    u64 before = D.n_snap;
    snap_user_vsharps(u, 1, 1u << 12);
    assert(D.n_snap == before + 1 && direct(u + 12) == D.sh_dev);
    snap_user_vsharps(u, 0, 0x1111);
    assert(D.n_snap == before + 2 && direct(u) == D.sh_dev + 128);
    assert(!(u[5] & 0x8000) && !(u[9] & 0x8000));
}

// Overfill the snapshot index, then revisit every buffer with the descriptor
// memo disabled. Even conflicting entries must resolve to the correct bytes.
static void test_collisions(void) {
    batch();
    D.vsh_cache_on = 0;
    u32 v[4];
    for (int i = 0; i < 8192; i++) memcpy((u8*)stream + i * 16, &i, 4);
    u64 reuse = D.snap_reuse;
    for (int i = 0; i < 16384; i++) {
        int id = i < 8192 ? i : 16383 - i;
        const u8* src = (u8*)stream + id * 16;
        descriptor(v, (u64)src);
        v[2] = 1;
        assert(snap_vsharp_ex(v, 1));
        u64 off = direct(v) - D.sh_dev;
        assert(off < D.sh_off && !memcmp(shadow + off, src, 16));
    }
    assert(D.snap_reuse > reuse);
}

// Mixed blocks combine a per-draw stream, a shared stream and two static
// buffers. Repeat every fifth input, and churn unrelated CE generations.
enum { MIXED, STREAM, RAW, ALTERNATE, MULTIPLE, SCATTER, INDIRECT, SINGLE, MODES };
static void bench(int mode, int loops) {
    static const char* names[] = {"mixed", "stream", "raw", "alternate", "multiple", "scatter", "indirect", "single"};
    static ShaderEnt shaders[128];
    static GcnFlat plans[MODES][6];
    GcnFlat* loads = plans[mode];
    int n = mode == STREAM ? 2 : mode == SINGLE ? 1 : 6;
    for (int j = 0; j < n; j++) {
        int off = mode == SCATTER ? (j * 5) % 6 : j;
        loads[j] = (GcnFlat){.ref = {.nlevels = 1, .offs = {off * 16}}, .dwords = 4, .at = j * 4};
        if (mode == INDIRECT) loads[j].ref = (GcnRef){.nlevels = 2, .offs = {112, j * 16}};
    }
    if (mode == MULTIPLE) loads[4].ref.user = 2;
    for (int j = 0; j < 128; j++)
        shaders[j] = (ShaderEnt){.flat = loads, .flat_dwords = 4 * n, .nflat = n,
                                 .nvsh = mode == RAW ? 0 : n < 4 ? n : 4, .vsh = {0, 4, 8, 12}};
    int mixed = mode != STREAM && mode != RAW && mode != ALTERNATE;
    u32 ids[2048];
    for (int i = 0; i < 2048; i++) {
        int id = mixed ? i - (i % 5 == 4) : mode == ALTERNATE ? i % 256 : i;
        ids[i] = id;
        for (int j = 0; j < 4; j++) {
            u64 addr = (1ull << 32) + 128 * ((id / 8 * 3 + j) % 512);
            if (mode == STREAM || (mixed && j == 0)) addr = (u64)stream[id];
            if (mixed && j == 1) addr = (u64)stream[id / 8 * 8];
            descriptor(tables[id] + 4 * j, addr);
        }
        tables[id][19] = id;
        tables[id][28] = (u32)(u64)tables[id];
    }
    u64 reuse = g_flat_reuse, hits = D.vsh_cache_hits, copies = D.n_snapcopy, sum = 0;
    struct timespec start, end;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &start);
    for (int k = 0; k < loops; k++) {
        batch();
        for (int i = 0; i < 2048; i++) {
            int id = ids[i];
            u32 addr = (u32)(u64)tables[id], user[4] = {addr, 0, addr, 0};
            ++g_dump_gen;
            u64 ga = flat_fill(&shaders[(id / 8) % 128], user);
            assert(ga);
            sum += ga;
        }
    }
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &end);
    double ns = (end.tv_sec - start.tv_sec) * 1e9 + end.tv_nsec - start.tv_nsec;
    printf("%s %.2f ns/block reuse=%lu hits=%lu copies=%lu sum=%lx\n", names[mode],
           ns / (2048 * loops), g_flat_reuse - reuse,
           D.vsh_cache_hits - hits, D.n_snapcopy - copies, sum);
}

int main(int argc, char** argv) {
    assert((u64)tables < (1ull << 32));
    valid_end = (u64)tables + sizeof tables;
    for (u64 p = (u64)tables >> D1_GPU_PAGE_SHIFT; p < valid_end >> D1_GPU_PAGE_SHIFT; p++)
        d1_valid_bitmap[p >> 6] |= 1ull << (p & 63);
    D.sh_map = shadow;
    D.vram_chunk_cap = 1;
    D.sh_dev = 1ull << 36;
    D.sh_ok = D.direct_vsharp_on = D.vsh_cache_on = D.vram_ok = 1;
    D.sh_end = sizeof shadow;
    d1_draw_note_stream((u64)stream, sizeof stream);
    if (argc == 2 && !strcmp(argv[1], "--bench")) {
        dump_note((u64)tables, sizeof tables);
        for (int i = 0; i < MODES; i++) bench(i, 512);
        return 0;
    }
    test_gather();
    test_targets();
    test_flat_slots();
    test_user_vsharps();
    test_collisions();
    puts("PASS: flat gathers, dependencies and V# snapshots");
}
