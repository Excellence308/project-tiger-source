// SPDX-License-Identifier: GPL-2.0-or-later
// CPU-only synthetic renderer-front-end benchmark. Build as shader_reuse_test.c (see README).
#ifdef NDEBUG
#error Build with assertions enabled
#endif
#include <assert.h>
#include "../src/render.c"

enum { DRAWS = 100000, SAMPLES = 7 };
static _Alignas(256) u32 prog[2][64];
static u32 ctx[0x400], sh[0x100], uc[32];
static DrawInfo di = {.count = 3, .instances = 1};
static unsigned recorded;
static u64 observed;
u64 d1_prof_xlat_ns;
int d1_mem_valid(u64 a, u64 n) {
    u64 b = (uintptr_t)prog;
    return a >= b && a - b <= sizeof prog && n <= sizeof prog - (a - b);
}
u64 d1_prof_now(void) { return 0; }
int d1_vk_enabled(void) { return 1; }  // enter the real frontend, with a recording sink instead of Vulkan
int d1_draw_flatten(void) { return 0; }
int d1_draw_direct_vsharp(void) { return 0; }
int d1_draw_dynamic_vbuf_fmt(void) { return 0; }
int d1vk_dual_src_blend(void) { return 0; }
int d1vk_min_lod(void) { return 1; }
int d1vk_vs_features(void) { return 0; }
int d1_video_display_index(u64 a) { (void)a; return 0; }
void d1_log(const char* fmt, ...) { (void)fmt; }
void d1_draw_dma_read(u64 a, void* out, u64 n) { (void)a; (void)out; (void)n; abort(); }
void d1_draw_execute(const u32* c, const u32* s, const u32* u, ShaderEnt* vs, ShaderEnt* ps,
                     const DrawInfo* info, const DrawImages* images) {
    (void)s; (void)u; (void)images;
    assert(vs->status == ST_OK && ps->status == ST_OK);
    recorded++;
    observed = observed * 33 + info->count + vs->spirv_words + ps->spirv_words + c[0x191];
}
static u64 now(void) {
    struct timespec t;
    assert(!clock_gettime(CLOCK_MONOTONIC, &t));
    return (u64)t.tv_sec * 1000000000 + t.tv_nsec;
}
static int cmp(const void* a, const void* b) {
    u64 x = *(const u64*)a, y = *(const u64*)b;
    return (x > y) - (x < y);
}
// Materialise results; the empty asm is a compiler barrier, not renderer work.
#define KEEP(x) __asm__ volatile ("" : : "m"(x) : "memory")

static u64 measure(int phase) {
    const GcnRef ref = {.user = 0};
    u32 tex[STAGE_MAX_RES][8];
    u64 begin = now();
    for (int i = 0; i < DRAWS; i++) {
        ctx[0x191] = (i / 16) & 1;  // authored cadence: two link states in groups of sixteen
        __asm__ volatile ("" : : : "memory");
        if (phase == 0) d1_render_draw(ctx, sh, uc, &di);
        else if (phase == 1) {
            u64 vs = sh_addr(sh, 0x48), ps = sh_addr(sh, 0x08);
            KEEP(vs); KEEP(ps);
        } else if (phase == 2) {
            StageKey k = d1_stage_key((uintptr_t)prog[1], 0, 0, 0, ctx + 0x191, d1_ps_n_interp(ctx[0x1b6]), ctx[0x1c5]);
            KEEP(k);
        } else if (phase == 3) {
            ShaderEnt* x = translate((uintptr_t)prog[1], 0, GCN_STAGE_PS, sh + 12, 0, 0, ctx + 0x191, d1_ps_n_interp(ctx[0x1b6]), ctx[0x1c5], 0, tex);
            KEEP(x);
        } else {
            DescCtx dc = {sh + 12};
            u32 desc[8];
            assert(!d1_desc_value(&dc, &ref, 8, desc)); KEEP(desc);
        }
    }
    return now() - begin;
}
int main(void) {
    // Two tiny hand-authored stages, only the compiler path is real.
    prog[0][0] = 0xbf810000;
    prog[1][0] = (45u << 25) | 256;
    prog[1][1] = 0xf8000c1f;
    prog[1][3] = 0xbf810000;
    for (int i = 0; i < 2; i++) {
        u64 a = (uintptr_t)prog[i];
        u32 index = i ? 8 : 0x48;
        sh[index] = a >> 8; sh[index+1] = a >> 40;
        assert(sh_addr(sh, index) == a);
    }
    ctx[0x08e] = 1; ctx[0x1b6] = 1; ctx[0x1c5] = 4 | (6 << 4);
    const char* names[] = {"front-end draw (VS+PS; stub sink)", "register address decode (two stages)",
        "stage key construction (PS)", "shader lookup/validation (PS)", "inline descriptor read (8 words)"};
    for (int phase = 0; phase < 5; phase++) {
        recorded = 0; observed = 0;
        measure(phase); // warm both link states
        u64 expected = observed;
        if (!phase) assert(recorded == DRAWS);
        u64 times[SAMPLES];
        for (int i = 0; i < SAMPLES; i++) {
            recorded = 0; observed = 0; times[i] = measure(phase);
            if (!phase) assert(recorded == DRAWS && observed == expected);
        }
        qsort(times, SAMPLES, sizeof *times, cmp);
        printf("%s: %.2f ns/op (min %.2f, max %.2f)\n", names[phase],
               (double)times[SAMPLES/2]/DRAWS, (double)times[0]/DRAWS, (double)times[SAMPLES-1]/DRAWS);
        if (!phase) printf("accepted %d draws; output signature %llu\n", DRAWS, (unsigned long long)expected);
    }
    puts("Separate probes, not additive. Texture uploads and Vulkan command recording: not exercised.");
    return 0;
}
