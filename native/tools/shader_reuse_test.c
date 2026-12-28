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
static int flatten_on, direct_on, dyn_vbuf_on, vs_features;
int d1_draw_flatten(void) { return flatten_on; }
int d1_draw_direct_vsharp(void) { return direct_on; }
int d1_draw_dynamic_vbuf_fmt(void) { return dyn_vbuf_on; }
int d1_vk_enabled(void) { return 0; }
int d1vk_min_lod(void) { return 1; }
int d1vk_vs_features(void) { return vs_features; }
void d1_draw_dma_read(u64 a, void* out, u64 n) { (void)a; (void)out; (void)n; abort(); }

static ShaderEnt* get(size_t index) {
    const u32 user[16] = {0}, cntl[32] = {0};
    return translate_one((uintptr_t)program[index], 0, GCN_STAGE_PS, user, 0, 0, cntl, 32, 4 | (6 << 4), 0, ~0ull);
}

// Reference is the previous full StageKey construction + byte comparison. Check each
// input register independently, NULL vs zero controls, active vs stale slots, and normalized export formats.
static void check_stage_keys(void) {
    u32 ctrl[32] = {0};
    StageKey k = d1_stage_key(256, 512, 1, 2, NULL, 0, 4);
    for (int i = 0; i < 40; i++) {
        u64 addr = i == 32 ? 768 : 256, fetch = i == 33 ? 0 : 512;
        u32 ena = i == 34 ? 0 : 1, input = i == 35 ? 0 : 2;
        u32 fmt = i == 36 ? 6 : i == 37 ? 3 : 4;
        u32 n_interp = i == 39 ? 0 : 32;
        if (i < 32) ctrl[i] = 1;
        const u32* ptr = i == 38 ? NULL : ctrl;
        StageKey ref = d1_stage_key(addr, fetch, ena, input, ptr, n_interp, fmt);
        assert(same_stage_key(&k, addr, fetch, ena, input, ptr, n_interp, fmt) == !memcmp(&ref, &k, sizeof k));
        if (i < 32) ctrl[i] = 0;
    }
    StageKey k3 = d1_stage_key(256, 512, 1, 2, ctrl, 3, 4);
    for (int i = 0; i < 32; i++) {
        ctrl[i] = 0x10 + (u32)i;
        StageKey ref = d1_stage_key(256, 512, 1, 2, ctrl, 3, 4);
        assert(same_stage_key(&k3, 256, 512, 1, 2, ctrl, 3, 4) == !memcmp(&ref, &k3, sizeof k3));
        assert(same_stage_key(&k3, 256, 512, 1, 2, ctrl, 3, 4) == (i >= 3));
        ctrl[i] = 0;
    }
    assert(!same_stage_key(&k3, 256, 512, 1, 2, ctrl, 2, 4));
    assert(!same_stage_key(&k3, 256, 512, 1, 2, ctrl, 4, 4));
}

// Another V# format, or UINT against SINT, is another translation; more than 16 images read no further than 16.
static void check_signatures(void) {
    // buffer_load_format_xyzw v0, v0, s[0:3], idxen; s_endpgm
    const u32 code[] = {0xE0000000u | 3u << 18 | 1u << 13, 0x80u << 24, 0xbf810000};
    memcpy(program[0] + 32, code, sizeof code);
    u64 at = (uintptr_t)(program[0] + 32);
    u32 floats[16] = {0, 16u << 16, 4, 4u | 5u << 3 | 6u << 6 | 7u << 9 | 7u << 12 | 14u << 15};
    u32 bytes[16];
    memcpy(bytes, floats, sizeof bytes);
    bytes[3] = 4u | 5u << 3 | 6u << 6 | 7u << 9 | 10u << 15;
    u32 t[STAGE_MAX_RES][8];
    ShaderEnt* a = translate(at, 0, GCN_STAGE_VS, floats, 0, 0, NULL, 0, 0, 0, t);
    assert(a && a->status == ST_OK && a->nvbuf_fmts == 1 && image_sig(a, floats, t) == a->sig);
    ShaderEnt* b = translate(at, 0, GCN_STAGE_VS, bytes, 0, 0, NULL, 0, 0, 0, t);
    assert(b && b != a && image_sig(a, bytes, t) == b->sig);
    assert(translate(at, 0, GCN_STAGE_VS, floats, 0, 0, NULL, 0, 0, 0, t) == a);
    assert(translate(at, 0, GCN_STAGE_VS, bytes, 0, 0, NULL, 0, 0, 0, t) == b);

    // With dynamic_vbuf_fmt enabled, different V# formats share one translation with zero vbuf_fmts keys.
    const u32 dyn_code[] = {0xE0000000u | 3u << 18 | 1u << 13, 0x80u << 24 | 1u << 8, 0xbf810000};
    memcpy(program[1] + 32, dyn_code, sizeof dyn_code);
    u64 at_dyn = (uintptr_t)(program[1] + 32);
    dyn_vbuf_on = 1;
    ShaderEnt* da = translate(at_dyn, 0, GCN_STAGE_VS, floats, 0, 0, NULL, 0, 0, 0, t);
    assert(da && da->status == ST_OK && da->nvbuf_fmts == 0);
    ShaderEnt* db = translate(at_dyn, 0, GCN_STAGE_VS, bytes, 0, 0, NULL, 0, 0, 0, t);
    assert(db == da);
    dyn_vbuf_on = 0;

    GcnResource images[GCN_MAX_RES] = {0};
    ShaderEnt e = {.images = images};
    u32 img[STAGE_MAX_RES][8] = {{0, 4u << 26, 0, 9u << 28}};
    u32 user[16] = {0};
    e.nimages = 1;
    u64 uint_sig = image_sig(&e, user, img);
    img[0][1] = 5u << 26;
    assert(image_sig(&e, user, img) != uint_sig);
    images[0].type = 9;
    images[0].is_int = 1;
    assert(res_sig(&e) == uint_sig);
    e.nimages = STAGE_MAX_RES;
    u64 full = image_sig(&e, user, img);
    e.nimages = GCN_MAX_RES;
    assert(image_sig(&e, user, img) == full);
}

// D1_COMPUTE is off unless set to something but 0
static void check_compute_switch(void) {
    unsetenv("D1_COMPUTE");
    assert(!d1_switch("D1_COMPUTE"));
    setenv("D1_COMPUTE", "", 1);
    assert(!d1_switch("D1_COMPUTE"));
    setenv("D1_COMPUTE", "0", 1);
    assert(!d1_switch("D1_COMPUTE"));
    setenv("D1_COMPUTE", "1", 1);
    assert(d1_switch("D1_COMPUTE"));
    unsetenv("D1_COMPUTE");
}

// Every field the translator is told comes from its own input: none may silently become 0.
static void check_shader_in(void) {
    u32 code[1] = {0}, fetch[1] = {0}, cntl[32], extra[4] = {8, 4, 2, 0x99};
    for (int i = 0; i < 32; i++) cntl[i] = 100 + (u32)i;
    DescCtx dc = {0};
    flatten_on = direct_on = dyn_vbuf_on = 1;
    vs_features = 7;
    GcnShaderIn p = shader_in(GCN_STAGE_PS, code, 11, fetch, 12, 13, 14, cntl, 32, 5 | (6 << 4), 1, 0, NULL, &dc);
    assert(p.stage == GCN_STAGE_PS && p.code == code && p.code_dwords == 11 && p.fetch == fetch && p.fetch_dwords == 12);
    assert(p.ps_input_ena == 13 && p.ps_input_addr == 14 && !memcmp(p.ps_input_cntl, cntl, sizeof cntl));
    assert(p.desc == desc_value && p.desc_ctx == &dc && p.image_binding_base == BIND_PS_IMG && p.sampler_binding_base == BIND_PS_SMP);
    assert(d1_colf_key(5 | (6 << 4)) && p.col_format == d1_colf_key(5 | (6 << 4)));
    assert(p.flatten == 1 && p.direct_vsharp == 1 && p.dynamic_vbuf_fmt == 1 && p.dual_src == 1 && p.no_min_lod == 0);
    // Active slots 0..n_interp-1 are copied and stale slots >= n_interp are zeroed.
    GcnShaderIn p5 = shader_in(GCN_STAGE_PS, code, 11, NULL, 0, 13, 14, cntl, 5, 0, 0, 0, NULL, &dc);
    for (int i = 0; i < 32; i++) assert(p5.ps_input_cntl[i] == (i < 5 ? cntl[i] : 0u));
    GcnShaderIn p0 = shader_in(GCN_STAGE_PS, code, 11, NULL, 0, 13, 14, cntl, 0, 0, 0, 0, NULL, &dc);
    for (int i = 0; i < 32; i++) assert(p0.ps_input_cntl[i] == 0u);
    GcnShaderIn pclamp = shader_in(GCN_STAGE_PS, code, 11, NULL, 0, 13, 14, cntl, 40, 0, 0, 0, NULL, &dc);
    assert(!memcmp(pclamp.ps_input_cntl, cntl, sizeof cntl));
    GcnShaderIn v = shader_in(GCN_STAGE_VS, code, 1, NULL, 0, 0, 0, NULL, 0, 5, 0, 0x400001, NULL, &dc);
    assert(v.vs_out_cntl == 0x400001 && v.vs_features == 7 && !v.col_format && v.flatten == 1 && v.direct_vsharp == 1 && v.dynamic_vbuf_fmt == 1);
    assert(v.image_binding_base == BIND_VS_IMG && v.sampler_binding_base == BIND_VS_SMP);
    GcnShaderIn c = shader_in(GCN_STAGE_CS, code, 1, NULL, 0, 0, 0, NULL, 0, 0, 0, 0, extra, &dc);
    assert(c.cs_size[0] == 8 && c.cs_size[1] == 4 && c.cs_size[2] == 2 && c.cs_rsrc2 == 0x99 && !c.flatten && !c.direct_vsharp && !c.dynamic_vbuf_fmt);
    assert(c.image_binding_base == BIND_CS_IMG && c.sampler_binding_base == BIND_CS_SMP);
    flatten_on = direct_on = dyn_vbuf_on = 0;
    vs_features = 0;
}

// Two PS draws with identical active SPI_PS_INPUT_CNTL slots 0..n_interp-1 and differing stale
// slots >= n_interp must share the same ShaderEnt cache entry, while differing active slots
// or differing n_interp must produce distinct entries.
static void check_ps_num_interp(void) {
    const u32 user[16] = {0};
    u32 cntl_a[32] = {0}, cntl_b[32] = {0};
    u32 t[STAGE_MAX_RES][8];
    u64 addr = (uintptr_t)program[0];
    // Active slots 0..2 match; stale slots 3..31 differ between draws.
    cntl_a[0] = cntl_b[0] = 0x00000000u;
    cntl_a[1] = cntl_b[1] = 0x00000401u;
    cntl_a[2] = cntl_b[2] = 0x00000002u;
    for (u32 i = 3; i < 32; i++) {
        cntl_a[i] = 0x100u + i;
        cntl_b[i] = 0x500u + i * 3u;
    }
    int ncache_before = g_ncache;
    u64 ok_before = g_counts[GCN_STAGE_PS][ST_OK];
    u32 n3 = d1_ps_n_interp(0x100u | 3u);
    assert(n3 == 3u);

    ShaderEnt* e_a = translate_one(addr, 0, GCN_STAGE_PS, user, 1, 2, cntl_a, n3, 0, 0, ~0ull);
    assert(e_a && e_a->status == ST_OK);
    assert(g_ncache == ncache_before + 1 && g_counts[GCN_STAGE_PS][ST_OK] == ok_before + 1);

    // Same active slots, different stale high slots -> exact same ShaderEnt, no new translation.
    ShaderEnt* e_b = translate_one(addr, 0, GCN_STAGE_PS, user, 1, 2, cntl_b, n3, 0, 0, ~0ull);
    assert(e_b == e_a && g_ncache == ncache_before + 1 && g_counts[GCN_STAGE_PS][ST_OK] == ok_before + 1);
    // Also verify the draw-to-draw StageKey fast path (translate) hits the same ShaderEnt.
    assert(translate(addr, 0, GCN_STAGE_PS, user, 1, 2, cntl_a, n3, 0, 0, t) == e_a);
    assert(translate(addr, 0, GCN_STAGE_PS, user, 1, 2, cntl_b, n3, 0, 0, t) == e_a);

    // Differing active slot (< n_interp) -> distinct ShaderEnt and link hash.
    cntl_b[2] = 0x00000402u;
    ShaderEnt* e_active = translate_one(addr, 0, GCN_STAGE_PS, user, 1, 2, cntl_b, n3, 0, 0, ~0ull);
    assert(e_active && e_active != e_a && e_active->link != e_a->link);
    assert(translate(addr, 0, GCN_STAGE_PS, user, 1, 2, cntl_b, n3, 0, 0, t) == e_active);

    // Differing n_interp (even when the newly included slot is 0) -> distinct ShaderEnt and link hash.
    cntl_a[3] = 0;
    ShaderEnt* e_n4 = translate_one(addr, 0, GCN_STAGE_PS, user, 1, 2, cntl_a, 4, 0, 0, ~0ull);
    assert(e_n4 && e_n4 != e_a && e_n4->link != e_a->link);
    assert(translate(addr, 0, GCN_STAGE_PS, user, 1, 2, cntl_a, 4, 0, 0, t) == e_n4);

    // n_interp == 0 shares across arbitrary stale slots 0..31, but differs from n_interp == 1 with slot 0 == 0.
    ShaderEnt* e_n0a = translate_one(addr, 0, GCN_STAGE_PS, user, 1, 2, cntl_a, 0, 0, 0, ~0ull);
    cntl_b[0] = 0xdeadbeefu;
    ShaderEnt* e_n0b = translate_one(addr, 0, GCN_STAGE_PS, user, 1, 2, cntl_b, 0, 0, 0, ~0ull);
    assert(e_n0a && e_n0b == e_n0a);
    ShaderEnt* e_n1 = translate_one(addr, 0, GCN_STAGE_PS, user, 1, 2, cntl_a, 1, 0, 0, ~0ull);
    assert(e_n1 && e_n1 != e_n0a && e_n1->link != e_n0a->link);
}

int main(void) {
    check_shader_in();
    check_compute_switch();
    check_stage_keys();
    // The existing normalized_test instruction sequence: VOP2, export, end.
    const u32 original[] = {(45u << 25) | 256, 0xf8000c1f, 0, 0xbf810000};
    memcpy(program[0], original, sizeof original);
    memcpy(program[1], original, sizeof original);
    ShaderEnt* first = get(0);
    assert(first && first->status == ST_OK && first->spirv && first->spirv_words > 5);
    assert(first->spirv[0] == 0x07230203 && first->dwords == 4);
    assert(!first->images && !first->samplers);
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
    // image_sample with T# in s[0:7] and S# in s[8:11]. Address aliases share
    // both bindings, including when the first address falls out of the table.
    const u32 sample[] = {0xf0000000u | 32u << 18 | 1u << 8, 4u | 2u << 21, 0xbf810000};
    const u32 user[16] = {0}, cntl[32] = {0};
    memcpy(program[0] + 16, sample, sizeof sample);
    memcpy(program[1] + 16, sample, sizeof sample);
    u64 a = (uintptr_t)(program[0] + 16), b = (uintptr_t)(program[1] + 16);
    ShaderEnt* texture = translate_one(a, 0, GCN_STAGE_PS, user, 0, 0, cntl, 32, 0, 0, ~0ull);
    assert(texture && texture->status == ST_OK && texture->nimages == 1 && texture->nsamplers == 1);
    ShaderEnt* copy = translate_one(b, 0, GCN_STAGE_PS, user, 0, 0, cntl, 32, 0, 0, ~0ull);
    assert(copy && copy->canon == texture && copy->images == texture->images && copy->samplers == texture->samplers);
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
    assert(back != first && back->canon == first && back->spirv == first->spirv && g_counts[1][ST_OK] == 3);
    copy = translate_one(b, 0, GCN_STAGE_PS, user, 0, 0, cntl, 32, 0, 0, ~0ull);
    assert(copy && copy->canon == texture && copy->images == texture->images && copy->samplers == texture->samplers);
    assert(copy->images[0].binding == BIND_PS_IMG && copy->images[0].ref.user == 0);
    assert(copy->samplers[0].binding == BIND_PS_SMP && copy->samplers[0].ref.user == 8);
    // The same code blending with two colours is another translation.
    ShaderEnt* dual = translate_one((uintptr_t)program[0], 0, GCN_STAGE_PS, user, 0, 0, cntl, 32, 4 | (6 << 4), 1, ~0ull);
    assert(dual && dual != first && !dual->canon && dual->link != first->link && get(0) == back);
    check_signatures();
    check_ps_num_interp();
    printf("shader_reuse_test: PASS (%zu bytes an entry)\n", sizeof(ShaderEnt));
    return 0;
}
