// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic draw front end, no Vulkan or game inputs. Build from native/ with
// cc -O2 -std=gnu11 -no-pie -ffunction-sections -fdata-sections -Wl,--gc-sections tools/shader_pair_test.c src/{gcn_translate,gcn,spirv}.c -pthread -lm -o shader_pair_test
// Run normally and with D1_SYNC_SHADERS=1. -no-pie keeps test addresses within guest pointers.
#include "../src/render.c"
#include <assert.h>
#include <stdarg.h>

static pthread_t owner;
static u32 ctx[1024], sh[128], table[16];
enum { PAIRS = 512, WORDS = 256 };
// code_length validates up to four words even at the last s_endpgm.
static u32 vs[PAIRS + 1][WORDS] __attribute__((aligned(256)));
static u32 ps[PAIRS + 1][WORDS] __attribute__((aligned(256)));
static ShaderEnt *last_vs, *last_ps;
static int submitted, dma_reads, invalidate, remap;
_Atomic u64 d1_valid_bitmap[D1_GPU_PAGES / 64];
u64 d1_ps_link_gen, d1_draw_dma_lo, d1_draw_dma_hi;
int d1_draw_ndma;

void d1_log(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}
int d1_vk_enabled(void) { return 1; }
int d1_draw_has_waiters(void) { return 0; }
void d1_draw_batch_begin(void) {}
void d1_draw_batch_end(void) {}
int d1_draw_flatten(void) { return 1; }
int d1_draw_direct_flat(void) { return 0; }
int d1_draw_direct_vsharp(void) { return 0; }
int d1_draw_promote_1d(void) { return 0; }
int d1_draw_crop_uv(void) { return 0; }
int d1_video_display_index(u64 a) { (void)a; return -1; }
int d1_mem_valid(u64 a, u64 n) {
    assert(pthread_equal(owner, pthread_self()));
    return (a >= (u64)vs && a + n <= (u64)vs + sizeof vs) ||
           (a >= (u64)ps && a + n <= (u64)ps + sizeof ps) ||
           (a >= (u64)table && a + n <= (u64)table + sizeof table);
}
u64 d1_mem_maps_gen(void) {
    assert(pthread_equal(owner, pthread_self()));
    // Mutate the original just before join validation. Even an unreported write
    // must invalidate the result, including a partially compiled shader.
    if (invalidate && !--invalidate) ps[3][0] = 0x7e0002f2; // v_mov_b32 v0, 1.0
    if (remap && !--remap) return 1;
    return 0;
}
void d1_draw_dma_read(u64 a, void* dst, u64 len) {
    assert(pthread_equal(owner, pthread_self()));
    assert((a == (u64)table || a == (u64)(table + 8)) && (len == 32 || len == 16));
    memcpy(dst, (void*)a, len);
    dma_reads++;
}
void d1_draw_execute(const u32* c, const u32* s, const u32* uc, ShaderEnt* v, ShaderEnt* p,
                     const DrawInfo* di, const DescCache* dc) {
    (void)c; (void)s; (void)uc; (void)di; (void)dc;
    assert(pthread_equal(owner, pthread_self()) && !g_ps_job);
    assert(v->status == ST_OK && p->status == ST_OK && v->spirv && p->spirv);
    last_vs = v;
    last_ps = p;
    submitted++;
}

static void check_shader(ShaderEnt* e) {
    DescCtx dc = {&sh[e->stage == GCN_STAGE_PS ? 0x0C : 0x4C]};
    GcnShaderIn in = {.stage = e->stage, .code = (const u32*)e->addr, .code_dwords = e->dwords,
                      .flatten = 1, .desc = desc_value, .desc_ctx = &dc,
                      .image_binding_base = e->stage == GCN_STAGE_PS ? BIND_PS_IMG : BIND_VS_IMG,
                      .sampler_binding_base = e->stage == GCN_STAGE_PS ? BIND_PS_SMP : BIND_VS_SMP};
    ps_setup(&in, ctx);
    GcnShaderOut out;
    assert(!gcn_translate(&in, &out) && !out.unsupported);
    assert(out.spirv_words == e->spirv_words && !memcmp(e->spirv, out.spirv, out.spirv_words * 4));
    assert(e->nimages == out.nimages && !memcmp(e->images, out.images, sizeof e->images));
    assert(e->nflat == out.nflat && (!e->nflat || !memcmp(e->flat, out.flat, e->nflat * sizeof *e->flat)));
    gcn_translate_free(&out);
}

static void draw(int v, int p) {
    sh[0x48] = (u64)vs[v] >> 8;
    sh[0x08] = (u64)ps[p] >> 8;
    int before = submitted;
    DrawInfo di = {0};
    d1_render_draw(ctx, sh, NULL, &di);
    assert(submitted == before + 1);
    assert(last_vs->addr == (u64)vs[v] && last_ps->addr == (u64)ps[p]);
    check_shader(last_vs);
    check_shader(last_ps);
}

// New addresses with a common PS link use the same probe path for the
// paired worker and the regular lookup. Count probes without timing CI.
static void check_streamed_slots(u64 stride) {
    enum { N = 4096 };
    ShaderEnt* entries = calloc(N, sizeof *entries);
    ShaderEnt** home[N];
    assert(entries);
    u64 link = ps_link(ctx);
    for (int i = 0; i < N; i++) {
        entries[i].addr = (i + 1) * stride;
        entries[i].stage = GCN_STAGE_PS;
        entries[i].key = ~0ull;
        entries[i].link = link;
        home[i] = shader_slot(entries[i].addr, 0, GCN_STAGE_PS, ~0ull, link);
    }
    u64 probes = 0;
    for (int i = 0; i < N; i++) {
        ShaderEnt** slot = shader_slot(entries[i].addr, 0, GCN_STAGE_PS, ~0ull, link);
        assert(slot && !*slot);
        probes += 1 + ((slot - home[i]) & (CACHE - 1));
        *slot = &entries[i];
    }
    for (int i = 0; i < N; i++)
        assert(*shader_slot(entries[i].addr, 0, GCN_STAGE_PS, ~0ull, link) == &entries[i]);
    printf("PS stride %lu, %lu probes for %d insertions\n", stride, probes, N);
    assert(probes < 2 * N);
    memset(g_cache, 0, sizeof g_cache);
    free(entries);
}

// Synthetic cold pairs, timed separately from the byte-for-byte reference
// translations. Use --bench with and without D1_SYNC_SHADERS.
static void bench(int volume) {
    sh[0x0C] = (u64)table;
    table[3] = (volume ? 10u : 9u) << 28;
    for (int i = 0; i < PAIRS; i++) {
        vs[i][0] = ps[i][0] = 0x7e0002ff; // v_mov_b32 v0, literal
        vs[i][1] = ps[i][1] = i;
        for (int j = 2; j < WORDS - 3; j++) vs[i][j] = ps[i][j] = 0x06000100; // v_add_f32
        ps[i][2] = 0xc0c20100;
        ps[i][3] = 0xf0000f00;
        ps[i][4] = 1u << 16;
        vs[i][WORDS-3] = 0xf80018cf;
        ps[i][WORDS-3] = 0xf800180f;
        vs[i][WORDS-1] = ps[i][WORDS-1] = 0xbf810000;
    }
    struct timespec before, after;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &before);
    u64 t = shader_us();
    for (int i = 0; i < PAIRS; i++) {
        sh[0x48] = (u64)vs[i] >> 8;
        sh[0x08] = (u64)ps[i] >> 8;
        DrawInfo di = {0};
        d1_render_draw(ctx, sh, NULL, &di);
    }
    u64 elapsed = shader_us() - t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &after);
    double cpu_ms = (after.tv_sec - before.tv_sec) * 1e3 + (after.tv_nsec - before.tv_nsec) / 1e6;
    assert(submitted == PAIRS && !g_shared && g_async.retries <= (u64)volume);
    if (g_async.pairs) {
        assert(g_async.pairs == PAIRS);
        assert(volume ? g_async.resumed == PAIRS - 1 : g_async.full == PAIRS);
    }
    printf("%d cold indirect pairs, %lu worker completions, %lu resumed, %.2f ms wall, %.2f ms renderer CPU, %.2f ms join\n",
           PAIRS, g_async.full, g_async.resumed, elapsed / 1000., cpu_ms, g_async.wait_us / 1000.);
    check_shader(last_vs);
    check_shader(last_ps);
}

int main(int argc, char** argv) {
    owner = pthread_self();
    check_streamed_slots(256);
    check_streamed_slots(D1_GPU_PAGE);
    assert((u64)vs < (1ull << 40) && (u64)ps < (1ull << 40) && (u64)table < (1ull << 32));
    int async = !getenv("D1_SYNC_SHADERS") && sysconf(_SC_NPROCESSORS_ONLN) > 1;
    d1_render_enabled_flag = 1;
    if (argc == 2 && !strcmp(argv[1], "--bench")) { bench(0); return 0; }
    if (argc == 2 && !strcmp(argv[1], "--bench-volume")) { bench(1); return 0; }
    for (int i = 0; i < 64; i++) {
        vs[i][0] = ps[i][0] = 0x7e000280u + i; // v_mov_b32 v0, immediate
        vs[i][1] = ps[i][1] = 0x7c080100u;     // v_cmp_gt_f32
        vs[i][2] = 0xf80018cfu;                // exp pos0
        ps[i][2] = 0xf800180fu;                // exp mrt0
        vs[i][4] = ps[i][4] = 0xbf810000u;     // s_endpgm
    }
    draw(0, 0);
    ShaderEnt* base = last_ps;
    draw(0, 0);
    assert(last_ps == base);
    draw(1, 0); // VS miss only
    draw(1, 1); // PS miss only
    memcpy(ps[4], ps[0], sizeof ps[0]);
    draw(4, 4); // content hit at another address
    assert(last_ps->canon == base && g_shared == 1 && g_async.pairs == (u64)async);

    sh[0x0C] = (u64)table;
    d1_draw_ndma = 1;
    d1_draw_dma_lo = (u64)table;
    d1_draw_dma_hi = (u64)table + sizeof table;
    table[3] = 10u << 28;
    for (int i = 2; i <= 3; i++) {
        ps[i][1] = 0xc0c20100u; // s_load_dwordx8 s[4:11], s[0:1], 0
        ps[i][2] = 0xf0000f00u; // image_load v[0:3], v0, s[4:11]
        ps[i][3] = 1u << 16;
        ps[i][4] = 0xf800180fu;
        ps[i][6] = 0xbf810000u;
    }
    draw(2, 2);
    assert(g_async.mismatches == (u64)async && dma_reads == 3 && last_ps->images[0].type == 10);
    ShaderEnt* tex = last_ps;
    table[3] = 9u << 28;
    draw(2, 2);
    assert(last_ps != tex && last_ps->images[0].type == 9 && last_ps->key == last_ps->sig);
    ctx[0x1C5] = 4;
    draw(2, 2);
    assert(last_ps->link != tex->link && last_ps->key == ~0ull);
    if (async) invalidate = 2;
    draw(3, 3);
    assert(!invalidate && g_async.retries == 2u * async);
    ps[3][0] = 0x7e0002f0;
    d1_render_bump_code_epoch();
    draw(3, 3);
    assert(g_stale && g_async.pairs == 3u * async && g_async.full == (u64)async);
    int entries = g_ncache;
    if (async) remap = 2;
    draw(5, 5); // epoch change rejects even an already finished SPIR-V module
    assert(!remap && g_ncache == entries + 2 && g_async.retries == 3u * async);

    // Direct texture descriptors can be resolved entirely from the SGPR copy.
    ps[6][1] = 0xf0000f00u;
    ps[6][2] = 0;
    ps[6][3] = 0xf800180fu;
    ps[6][4] = 0;
    ps[6][5] = 0xbf810000u;
    sh[0x0F] = 10u << 28;
    draw(6, 6);
    assert(last_ps->images[0].type == 10 && g_async.full == 2u * async);

    // Two resumed float translations re-enable speculation after a mismatch.
    // Integer 2D needs the exact sampled type and one translation DMA read.
    for (int i = 7; i <= 14; i++) {
        memcpy(ps[i] + 1, ps[2] + 1, sizeof ps[i] - 4);
        table[1] = (i == 13 ? 5u : 0u) << 26;
        if (i == 10) { // Only the second T# mismatches. Replay both on retry.
            table[9] = 4u << 26;
            table[11] = 9u << 28;
            ps[i][4] = 0xc0c20108u;
            ps[i][5] = 0xf0000f00u;
            ps[i][6] = 1u << 16;
            ps[i][7] = 0xf800180fu;
            ps[i][9] = 0xbf810000u;
        }
        if (i == 14) { // buffer_load_format_x, format must be resolved on renderer
            ps[i][2] = 0xe0000000u;
            ps[i][3] = 0x80010000u;
        }
        int reads = dma_reads;
        draw(i, i);
        if (i == 10) {
            assert(last_ps->nimages == 2 && !last_ps->images[0].is_int && last_ps->images[1].is_int == 1);
            assert(dma_reads - reads == 6);
        } else if (i != 14) {
            assert(last_ps->images[0].is_int == (i == 13 ? 2 : 0));
            assert(dma_reads - reads == 3);
        } else assert(!last_ps->nimages && dma_reads - reads == 2);
    }
    assert(g_async.validated == (u64)async && g_async.mismatches == 3u * async);
    assert(g_async.resumed == 5u * async && g_async.retries == 5u * async);

    // Reuse the single slot across cold, branched shaders and immediate hits.
    for (int i = 15; i < 64; i++) {
        ps[i][2] = 0xbf860001u; // s_cbranch_vccz over one v_mov
        ps[i][3] = 0x7e0002f2u;
        ps[i][4] = 0xf800180fu;
        ps[i][6] = 0xbf810000u;
        draw(i, i);
        assert(last_ps->nblocks > 1);
        draw(i, i);
    }
    assert(g_async.pairs == 62u * async && g_async.full == 52u * async);
    printf("shader pair test passed (%d draws, %lu full, %lu resumed, %lu retries)\n",
           submitted, g_async.full, g_async.resumed, g_async.retries);
}
