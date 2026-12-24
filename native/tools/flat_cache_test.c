// SPDX-License-Identifier: GPL-2.0-or-later
// Production flat-block gather, direct-BDA V# encoding, and GCN direct-V# SPIR-V checks.
// Run with --bench to measure CPU time per synthetic block/V# preparation.
// Run with --dump <dir> to emit translated direct-V# SPIR-V modules for spirv-val.
#ifdef NDEBUG
#error This test requires assertions
#endif
#include "../src/draw.c"
#include <assert.h>

static _Alignas(D1_GPU_PAGE) u32 tables[2048][32];
static _Alignas(64) u8 stream[2048][128], shadow[2 << 20], constants[4][128];
static u64 valid_end;
static int allow_guest_dev = 1;

int d1_mem_valid(u64 a, u64 n) {
    if (a >= (u64)(uintptr_t)tables && a < valid_end && n <= valid_end - a) return 1;
    if (a >= (u64)(uintptr_t)constants && a < (u64)(uintptr_t)constants + sizeof constants &&
        n <= (u64)(uintptr_t)constants + sizeof constants - a)
        return 1;
    return 0;
}
int d1_vk_guest_dev(u64 a, u64 n, u64* dev) {
    (void)n;
    if (!allow_guest_dev) return -1;
    *dev = a + (1ull << 35);
    return 0;
}
int d1vk_extra_ok(void) { return 1; }
int d1vk_mirrored(u64 addr) { (void)addr; return 0; }
u32 d1vk_find_mem(u32 bits, VkMemoryPropertyFlags want) { (void)bits; (void)want; return 0; }
int d1_vk_guest_buffer(u64 addr, u64 len, VkBuffer* buf, u64* off) { (void)addr; (void)len; (void)buf; (void)off; abort(); }
void d1vk_geo_use(u64 addr, u64 len) { (void)addr; (void)len; }
void dq_drain(DrawQ* q) { (void)q; abort(); }
void d1_log(const char* fmt, ...) { (void)fmt; }
u64 d1_tsc_freq(void) { return 0; }
#define X(n) PFN_##n n;
FUNCS(X)
#undef X

static void descriptor(u32* v, u64 addr) {
    v[0] = (u32)addr;
    v[1] = (u32)(addr >> 32) | (16u << 16);
    v[2] = 8;
    v[3] = 0x20007u;
}

static void batch(void) {
    D.flushes++;
    P.batch = D.flushes + 1;
    P.off = 0;
    P.end = sizeof shadow;
}

static u32* block(const ShaderEnt* e, const void* ptr) {
    u32 user[2] = {(u32)(uintptr_t)ptr, (u32)((uintptr_t)ptr >> 32)};
    u64 ga = flat_fill(e, user);
    assert(ga >= SHADOW_VA && ga + e->flat_dwords * 4u <= SHADOW_VA + P.off);
    return (u32*)(shadow + (ga - SHADOW_VA));
}

static void fill_dma(void* dest, u32 value) {
    u64 a = (u64)(uintptr_t)dest;
    D.dma[0] = (typeof(D.dma[0])){.a = a, .b = a + 4, .tl = 1, .fill = 1, .val = value};
    D.ndma = 1;
    dma_note(&D.dma[0]);
}

static void clear_dma(void) {
    D.ndma = 0;
    D.dma_lo = ~0ull;
    D.dma_hi = 0;
    memset(D.dma_bd, 0, sizeof D.dma_bd);
    memset(D.dma_ba, 0, sizeof D.dma_ba);
    D.dma_big = 0;
    D.dma_gen++;
}

static u64 direct_bda(const u32* v) {
    assert(v[1] & 0x8000u);
    return v[0] | ((u64)(v[1] & 0x7fffu) << 32);
}

static void test_gather(void) {
    static GcnFlat packed[] = {
        {.ref = {.nlevels = 1}, .dwords = 4},
        {.ref = {.nlevels = 1, .offs = {16}}, .dwords = 4, .at = 4},
    };
    static GcnFlat sparse[] = {
        {.ref = {.nlevels = 1, .offs = {32}}, .dwords = 2},
        {.ref = {.nlevels = 1, .offs = {4}}, .dwords = 1, .at = 2},
    };
    static GcnFlat indirect[] = {{.ref = {.nlevels = 2, .offs = {0, 4}}, .dwords = 1}};
    ShaderEnt e = {.flat = packed, .nflat = 2, .flat_dwords = 8};
    ShaderEnt s = {.flat = sparse, .nflat = 2, .flat_dwords = 3};
    ShaderEnt p = {.flat = indirect, .nflat = 1, .flat_dwords = 1};
    batch();
    for (u32 i = 0; i < 32; i++) tables[0][i] = i + 1;
    u32* first = block(&e, tables[0]);
    assert(!memcmp(first, tables[0], 32) && first == block(&e, tables[0]));
    tables[0][6] = 71;
    assert(block(&e, tables[0])[6] == 71 && first[6] == 7);
    u32 want[] = {9, 10, 2};
    assert(!memcmp(block(&s, tables[0]), want, sizeof want));
    tables[1][0] = (u32)(uintptr_t)tables[0];
    tables[1][1] = (u32)((uintptr_t)tables[0] >> 32);
    assert(*block(&p, tables[1]) == 2);
    tables[1][0] += 4;
    assert(*block(&p, tables[1]) == 3);
    fill_dma(tables[1], (u32)(uintptr_t)tables[0]);
    assert(*block(&p, tables[1]) == 2);
    clear_dma();

    fill_dma(&tables[0][4], 77);
    assert(block(&e, tables[0])[4] == 77 && tables[0][4] == 5);
    clear_dma();
    assert(block(&e, tables[0])[4] == 5);

    // First load is mapped while the next page has been unmapped: second load zeros out.
    u64 boundary = (u64)(uintptr_t)tables + D1_GPU_PAGE;
    u32* last = (u32*)(uintptr_t)(boundary - 16);
    last[0] = 11;
    tables[D1_GPU_PAGE / sizeof tables[0]][0] = 13;
    assert(block(&e, last)[4] == 13);
    valid_end = boundary;
    u32* partial = block(&e, last);
    assert(partial[0] == 11 && !partial[4]);
    valid_end = (u64)(uintptr_t)tables + sizeof tables;
}

static void test_direct_vsharp(void) {
    static GcnFlat load = {.ref = {.nlevels = 1}, .dwords = 4};
    ShaderEnt e = {.flat = &load, .nflat = 1, .flat_dwords = 4, .nvsh = 1};
    u32* v = tables[2];
    batch();

    // Proven flattened V# pointing to guest memory gets direct 47-bit BDA from d1_vk_guest_dev().
    descriptor(v, (u64)(uintptr_t)constants[0]);
    u32* b0 = block(&e, v);
    assert(direct_bda(b0) == (u64)(uintptr_t)constants[0] + (1ull << 35));
    // Reused on identical draw in the same batch.
    assert(block(&e, v) == b0);
    // vsharp_range() must ignore already direct-BDA encoded descriptors.
    u64 ra = 0, rn = 0;
    assert(!vsharp_range(b0, &ra, &rn));

    // Identical raw V# acquires a CE dump dependency mid-batch: must invalidate cache and snap into shadow BDA.
    constants[0][0] = 17;
    dump_note((u64)(uintptr_t)constants[0], 128);
    u32* b1 = block(&e, v);
    u64 off1 = direct_bda(b1) - D.sh_dev;
    assert(off1 < P.off && shadow[off1] == 17);

    // Second dump at same address with new bytes must snap again without clobbering the first copy.
    constants[0][0] = 23;
    dump_note((u64)(uintptr_t)constants[0], 128);
    u32* b2 = block(&e, v);
    u64 off2 = direct_bda(b2) - D.sh_dev;
    assert(off2 < P.off && shadow[off2] == 23 && shadow[off1] == 17);

    // same_words() compares two direct-BDA shadow copies by their shadow payload bytes.
    u32 cmp_a[4], cmp_b[4];
    memcpy(cmp_a, b1, 16);
    memcpy(cmp_b, b2, 16);
    assert(!same_words(cmp_a, cmp_b, 4));
    shadow[off2] = 17;
    assert(same_words(cmp_a, cmp_b, 4));

    // Unrelated dump elsewhere must NOT break cache hit for a non-dumped V#.
    descriptor(v, (u64)(uintptr_t)constants[2]);
    u32* b_const2 = block(&e, v);
    assert(direct_bda(b_const2) == (u64)(uintptr_t)constants[2] + (1ull << 35));
    dump_note((u64)(uintptr_t)constants[3], 128);
    assert(block(&e, v) == b_const2);

    // Identical raw V# acquires a command-stream dependency mid-batch, then a pending DMA overlap.
    descriptor(v, (u64)(uintptr_t)constants[1]);
    assert(direct_bda(block(&e, v)) == (u64)(uintptr_t)constants[1] + (1ull << 35));
    d1_draw_note_stream((u64)(uintptr_t)constants[1], 128);
    assert(direct_bda(block(&e, v)) - D.sh_dev < P.off);
    fill_dma(constants[1], 7);
    assert(!memcmp(block(&e, v), v, 16));  // DMA overlap: leaves guest VA intact
    clear_dma();
    assert(direct_bda(block(&e, v)) - D.sh_dev < P.off);

    // When d1_vk_guest_dev refuses (e.g. Windows geo.on), guest V# stays guest VA, while stream V# still gets shadow BDA.
    batch();
    allow_guest_dev = 0;
    descriptor(v, (u64)(uintptr_t)constants[2]);
    u32* b_no_dev = block(&e, v);
    assert(!(b_no_dev[1] & 0x8000u) && !memcmp(b_no_dev, v, 16));
    descriptor(v, (u64)(uintptr_t)stream[0]);
    assert(direct_bda(block(&e, v)) - D.sh_dev < P.off);
    allow_guest_dev = 1;
}

static void test_user_vsharps(void) {
    batch();
    u32 u[16] = {0};
    descriptor(u + 0, (u64)(uintptr_t)stream[0]);
    descriptor(u + 4, (u64)(uintptr_t)stream[1]);
    descriptor(u + 8, (u64)(uintptr_t)stream[2]);
    descriptor(u + 12, (u64)(uintptr_t)stream[3]);
    u[3] = 8;      // valid swizzle only for proven descriptors (DST_SEL_X == 0, Y != 0)
    u[6] = 0;      // empty buffer (0 records)
    u[8] |= 1;     // misaligned base
    u64 before_snaps = P.cb_snaps, before_dir = P.vsharp_direct;
    // Proven at slot 12 only; heuristic skips slot 0 (swizzle&7==0), slot 4 (0 records), slot 8 (misaligned).
    snap_user_vsharps(u, 1u << 12);
    assert(P.cb_snaps == before_snaps + 1 && P.vsharp_direct == before_dir + 1);
    assert(direct_bda(u + 12) == D.sh_dev);
    assert(!(u[1] & 0x8000u) && !(u[5] & 0x8000u) && !(u[9] & 0x8000u));

    // Now mark slots 0, 4, 8, 12 proven: slot 0 succeeds with relaxed swizzle; 4 & 8 still rejected; 12 already direct.
    snap_user_vsharps(u, 0x1111u);
    assert(direct_bda(u + 0) == D.sh_dev + 128);
    assert(!(u[5] & 0x8000u) && !(u[9] & 0x8000u));

    // Proven guest-memory V# at slot 4 must not be straddled by heuristic scan at slot 1.
    memset(u, 0, sizeof u);
    u[1] = (u32)(uintptr_t)stream[4];
    u[2] = (u32)((uintptr_t)stream[4] >> 32) | (16u << 16);
    u[3] = 8;
    descriptor(u + 4, (u64)(uintptr_t)constants[2]);
    snap_user_vsharps(u, 1u << 4);
    assert(direct_bda(u + 4) == (u64)(uintptr_t)constants[2] + (1ull << 35));
    assert(!(u[2] & 0x8000u) && u[1] == (u32)(uintptr_t)stream[4]);

    // Heuristic stream V# (proven=0) snaps to SHADOW_VA guest VA, NOT bit-47 direct BDA.
    memset(u, 0, sizeof u);
    descriptor(u + 0, (u64)(uintptr_t)stream[5]);
    snap_user_vsharps(u, 0);
    assert(!(u[1] & 0x8000u));
    u64 snapped = u[0] | ((u64)(u[1] & 0xffffu) << 32);
    assert(snapped >= SHADOW_VA && snapped < SHADOW_VA + P.off);
}

static void test_collisions(void) {
    batch();
    u32 v[4];
    for (int i = 0; i < 8192; i++) memcpy((u8*)stream + i * 16, &i, 4);
    u64 reuse = P.snap_reuse;
    for (int i = 0; i < 16384; i++) {
        int id = i < 8192 ? i : 16383 - i;
        const u8* src = (const u8*)stream + id * 16;
        descriptor(v, (u64)(uintptr_t)src);
        v[1] = (v[1] & 0xffffu) | (16u << 16);
        v[2] = 1;
        assert(snap_vsharp_ex(v, 1));
        u64 off = direct_bda(v) - D.sh_dev;
        assert(off + 16 <= P.off);
        int got = -1;
        memcpy(&got, shadow + off, 4);
        assert(got == id);
    }
    assert(P.snap_reuse > reuse);
}

static void dump_spv(const char* dir, const char* name, const GcnShaderOut* out) {
    if (!dir) return;
    char path[1024];
    snprintf(path, sizeof path, "%s/%s.spv", dir, name);
    FILE* f = fopen(path, "wb");
    assert(f);
    assert(fwrite(out->spirv, 4, out->spirv_words, f) == out->spirv_words);
    fclose(f);
}

static void test_gcn_direct_vsharp(const char* dump_dir) {
    // Minimal GCN pixel shader reading:
    //  - s_load_dwordx4 s[8:11], s[0:1], 0   (flattened table V#)
    //  - s_buffer_load_dwordx4 s[12:15], s[8:11], 0
    //  - s_buffer_load_dwordx4 s[16:19], s[4:7], 0  (direct user-data V# at s[4:7])
    //  - buffer_load_dwordx4 v[0:3], off, s[4:7], 0 (MUBUF direct user-data V#)
    //  - exp mrt0, v0, v1, v2, v3 done
    //  - s_endpgm
    const u32 ps[] = {
        0xC0000000u | (2u << 22) | (8u << 15) | (0u << 9) | (1u << 8) | 0u,
        0xC0000000u | (10u << 22) | (12u << 15) | (4u << 9) | (1u << 8) | 0u,
        0xC0000000u | (10u << 22) | (16u << 15) | (2u << 9) | (1u << 8) | 0u,
        0xE0000000u | (14u << 18), (1u << 16) | (128u << 24),
        0xF800180Fu, 0x03020100u,
        0xBF810000u,
    };
    for (int dv = 0; dv < 2; dv++) {
        GcnShaderIn in = {.stage = GCN_STAGE_PS, .code = ps, .code_dwords = sizeof ps / 4,
                          .flatten = 1, .direct_vsharp = dv};
        GcnShaderOut out;
        assert(gcn_translate(&in, &out) == 0 && !out.unsupported);
        assert(out.nflat == 1 && out.unflat_loads == 0);
        assert(out.nflat_vsharp == 1 && out.flat_vsharp[0] == 0);
        assert(out.user_vsharp_mask == (1u << 4));
        int conds = 0, phis = 0;
        for (size_t i = 5; i < out.spirv_words; i += out.spirv[i] >> 16) {
            u32 op = out.spirv[i] & 0xffffu;
            if (op == SpvOpBranchConditional) conds++;
            if (op == SpvOpPhi) phis++;
        }
        // direct_vsharp=1 emits 3 extra V# direct-vs-table branches and 3x4=12 extra Phis over direct_vsharp=0.
        if (dv) assert(conds >= 6 && phis >= 24);
        else assert(conds == 3 && phis == 12);
        dump_spv(dump_dir, dv ? "direct_vsharp_on" : "direct_vsharp_off", &out);
        gcn_translate_free(&out);
    }
}

static int cmp_u64(const void* a, const void* b) {
    u64 x = *(const u64*)a, y = *(const u64*)b;
    return (x > y) - (x < y);
}

static void run_bench(void) {
    static GcnFlat load[] = {
        {.ref = {.nlevels = 1}, .dwords = 4},
        {.ref = {.nlevels = 1, .offs = {16}}, .dwords = 4, .at = 4},
    };
    ShaderEnt e = {.flat = load, .nflat = 2, .flat_dwords = 8, .vsh = {0, 4}, .nvsh = 2};
    descriptor(tables[0], (u64)(uintptr_t)constants[0]);
    descriptor(tables[0] + 4, (u64)(uintptr_t)stream[0]);
    u32 user[2] = {(u32)(uintptr_t)tables[0], (u32)((uintptr_t)tables[0] >> 32)};
    enum { ITERS = 100000, SAMPLES = 7 };
    const char* names[3] = {
        "flat_fill cache hit (2 direct-BDA V#s)",
        "flat_fill miss + 2 direct-BDA V#s (guest + stream)",
        "snap_user_vsharps proven direct-BDA (2 V#s)",
    };
    for (int mode = 0; mode < 3; mode++) {
        u64 times[SAMPLES];
        for (int s = 0; s < SAMPLES; s++) {
            batch();
            if (mode == 0) assert(flat_fill(&e, user) != 0);
            u64 t0 = now_ns();
            for (int i = 0; i < ITERS; i++) {
                if (mode == 0) {
                    assert(flat_fill(&e, user) != 0);
                } else if (mode == 1) {
                    if (P.off + 256 > P.end) batch();
                    tables[0][2] = (u32)(4 + (i & 7));
                    assert(flat_fill(&e, user) != 0);
                } else {
                    if (P.off + 256 > P.end) batch();
                    u32 u[16] = {0};
                    descriptor(u + 0, (u64)(uintptr_t)constants[0]);
                    descriptor(u + 4, (u64)(uintptr_t)stream[i & 255]);
                    snap_user_vsharps(u, (1u << 0) | (1u << 4));
                    if (d1_draw_direct_vsharp()) assert((u[1] & 0x8000u) && (u[5] & 0x8000u));
                }
            }
            times[s] = now_ns() - t0;
        }
        qsort(times, SAMPLES, sizeof *times, cmp_u64);
        printf("%s: %.2f ns/op (min %.2f, max %.2f)\n", names[mode],
               (double)times[SAMPLES / 2] / ITERS, (double)times[0] / ITERS, (double)times[SAMPLES - 1] / ITERS);
    }
}

int main(int argc, char** argv) {
    assert((uintptr_t)tables + sizeof tables < (1ull << 40));
    valid_end = (u64)(uintptr_t)tables + sizeof tables;
    D.sh_map = shadow;
    D.sh_dev = 1ull << 36;
    D.sh_ok = 1;
    P.end = sizeof shadow;
    d1_draw_note_stream((u64)(uintptr_t)stream, sizeof stream);
    if (argc == 2 && !strcmp(argv[1], "--bench")) {
        run_bench();
        return 0;
    }
    const char* dump_dir = (argc == 3 && !strcmp(argv[1], "--dump")) ? argv[2] : NULL;
    test_gather();
    test_direct_vsharp();
    test_user_vsharps();
    test_collisions();
    test_gcn_direct_vsharp(dump_dir);
    puts("PASS: flat_cache_test (flat gathers, direct-BDA V# encoding, dependencies, user V#s, SPIR-V)");
    return 0;
}
