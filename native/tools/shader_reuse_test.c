// SPDX-License-Identifier: GPL-2.0-or-later
// Offline shader translation/caching. Only invented instructions, no guest dump or GPU.
#define _GNU_SOURCE
#ifdef NDEBUG
#error This test requires assertions
#endif
#include <assert.h>
#include "../src/render.c"

static _Alignas(256) u32 program[2][64];
_Atomic u64 d1_valid_bitmap[D1_GPU_PAGES / 64];
u64 d1_ps_link_gen, d1_draw_dma_lo, d1_draw_dma_hi;
int d1_draw_ndma;
static u64 test_epoch = 1;
int d1_mem_valid(u64 a, u64 n) {
    u64 base = (uintptr_t)program;
    return a >= base && a - base <= sizeof program && n <= sizeof program - (a - base);
}
u64 d1_mem_maps_gen(void) { return 1; }
void d1_log(const char* fmt, ...) { (void)fmt; }
int d1_draw_flatten(void) { return 0; }
int d1_draw_direct_flat(void) { return 0; }
int d1_draw_direct_vsharp(void) { return 0; }
int d1_draw_promote_1d(void) { return 0; }
int d1_draw_crop_uv(void) { return 0; }
int d1_vk_enabled(void) { return 0; }
void d1_draw_dma_read(u64 a, void* out, u64 n) { (void)a; (void)out; (void)n; abort(); }

static ShaderEnt* get(size_t index) {
    static u32 sh[1024], ctx[1024];
    ctx[0x08F] = 4 | (6 << 4);
    return translate_one((uintptr_t)program[index], 0, GCN_STAGE_PS, sh, ctx, ~0ull, ps_link(ctx), ++test_epoch);
}

// Reference is the previous full StageKey construction + byte comparison. Check each
// input register independently, NULL vs zero controls, and normalized export formats.
static void check_stage_keys(void) {
    u32 ctrl[32] = {0};
    StageKey k = d1_stage_key(256, 512, 1, 2, NULL, 4);
    for (int i = 0; i < 39; i++) {
        u64 addr = i == 32 ? 768 : 256, fetch = i == 33 ? 0 : 512;
        u32 ena = i == 34 ? 0 : 1, input = i == 35 ? 0 : 2;
        u32 fmt = i == 36 ? 6 : i == 37 ? 3 : 4;
        if (i < 32) ctrl[i] = 1;
        const u32* ptr = i == 38 ? NULL : ctrl;
        StageKey ref = d1_stage_key(addr, fetch, ena, input, ptr, fmt);
        assert(same_stage_key(&k, addr, fetch, ena, input, ptr, fmt) == !memcmp(&ref, &k, sizeof k));
        if (i < 32) ctrl[i] = 0;
    }
}

int main(void) {
    check_stage_keys();
    // The existing normalized_test instruction sequence: VOP2, export, end.
    const u32 original[] = {(45u << 25) | 256, 0xf8000c1f, 0, 0xbf810000};
    memcpy(program[0], original, sizeof original);
    memcpy(program[1], original, sizeof original);
    ShaderEnt* first = get(0);
    assert(first && first->status == ST_OK && first->spirv && first->spirv_words > 5);
    assert(first->spirv[0] == 0x07230203 && first->dwords == 4);
    assert(get(0) == first && g_ncache == 1 && g_shared == 0);
    ShaderEnt* alias = get(1);
    assert(alias && alias != first && alias->canon == first && alias->addr == (uintptr_t)program[1]);
    assert(alias->spirv == first->spirv && alias->spirv_words == first->spirv_words);
    assert(g_shared == 1 && g_counts[1][ST_OK] == 1);
    // A changed export must not reuse the old translation at the same address.
    program[1][1] = 0xf800000f;
    ShaderEnt* updated = get(1);
    assert(alias->dead && updated && updated != alias && updated->status == ST_OK);
    assert(updated->spirv != first->spirv && get(0) == first && get(1) == updated);
    assert(updated->spirv_words != first->spirv_words || memcmp(updated->spirv, first->spirv, first->spirv_words * sizeof(u32)));
    assert(g_shared == 1 && g_counts[1][ST_OK] == 2);
    puts("shader_reuse_test: PASS");
    return 0;
}
