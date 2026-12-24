// SPDX-License-Identifier: GPL-2.0-or-later
// Offline shader translation/caching. Only invented instructions, no guest dump or GPU.
#ifdef NDEBUG
#error This test requires assertions
#endif
#include <assert.h>
#include "../src/render.c"

static _Alignas(256) u32 program[2][64];
int d1_mem_valid(u64 a, u64 n) {
    u64 base = (uintptr_t)program;
    return a >= base && a - base <= sizeof program && n <= sizeof program - (a - base);
}
void d1_log(const char* fmt, ...) { (void)fmt; }
int d1_draw_flatten(void) { return 0; }
int d1_draw_direct_vsharp(void) { return 0; }
int d1_vk_enabled(void) { return 0; }
int d1vk_min_lod(void) { return 1; }
void d1_draw_dma_read(u64 a, void* out, u64 n) { (void)a; (void)out; (void)n; abort(); }

static ShaderEnt* get(size_t index) {
    const u32 user[16] = {0}, cntl[32] = {0};
    return translate_one((uintptr_t)program[index], 0, GCN_STAGE_PS, user, 0, 0, cntl, 4 | (6 << 4), 0, ~0ull);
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
    // Hours of play: the same shaders at ever new addresses. None may be refused, one in use must stay the same
    // entry, and one that comes back after being dropped must find its translation again.
    enum { LOADS = 2 * CACHE };
    ShaderEnt* lately = get(1);
    for (int i = 0; i < LOADS; i++) {
        ShaderEnt* e = lookup(0x100000000ull + (u64)i * 256, 0, GCN_STAGE_PS, ~0ull, 1);
        assert(e && !e->addr);
        e->addr = 0x100000000ull + (u64)i * 256;
        e->stage = GCN_STAGE_PS; e->key = ~0ull; e->link = 1; e->canon = first;
        g_ncache++;
        mark_used(e);
        if (i % 4 == 0) { mark_used(lately); sweep_shaders(); }
    }
    assert(g_swept > LOADS / 2 && g_ncache < CACHE / 4 && !g_cache_full);
    assert(get(1) == lately);
    ShaderEnt* back = get(0);
    assert(back != first && back->canon == first && back->spirv == first->spirv && g_counts[1][ST_OK] == 2);
    // The same code blending with two colours is another translation.
    const u32 user[16] = {0}, cntl[32] = {0};
    ShaderEnt* dual = translate_one((uintptr_t)program[0], 0, GCN_STAGE_PS, user, 0, 0, cntl, 4 | (6 << 4), 1, ~0ull);
    assert(dual && dual != first && !dual->canon && dual->link != first->link && get(0) == back);
    printf("shader_reuse_test: PASS (%zu bytes an entry)\n", sizeof(ShaderEnt));
    return 0;
}
