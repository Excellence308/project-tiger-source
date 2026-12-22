// SPDX-License-Identifier: GPL-2.0-or-later
// Check the production texture index against a full scan, without a Vulkan device.
#include "../src/draw.c"
#undef NDEBUG
#include <assert.h>

static int add_texture(u64 a, u64 size, u64 used) {
    int i = g_tex_free;
    if (i >= 0) g_tex_free = g_tex[i].next;
    else i = g_ntex++;
    assert(i < MAX_TEX);
    Tex* t = &g_tex[i];
    *t = (Tex){.live = 1, .img = (VkImage)(uintptr_t)(i + 1), .addr = a, .size = size, .used = used};
    t->key[0] = i;
    u32 hash = tex_key_hash(t->key);
    t->next = g_tex_head[hash];
    g_tex_head[hash] = i;
    tex_span_note(i, a, size);
    return i;
}

static void check_write(u64 a, u64 n) {
    for (int i = 0; i < g_ntex; i++) {
        g_tex[i].checked = 1;
        g_tex[i].wr_tl = 0;
    }
    u64 gen = D.tex_gen;
    tex_note_write(a, n);
    int any = 0;
    for (int i = 0; i < g_ntex; i++) {
        const Tex* t = &g_tex[i];
        int hit = n >= 4096 && t->live && t->img && a < t->addr + t->size && t->addr < a + n;
        assert(t->checked == (u64)!hit);
        assert(t->wr_tl == (hit ? D.tl_val + 1 : 0));
        any |= hit;
    }
    assert(D.tex_gen == gen + any);
}

int main(void) {
    tex_init();
    D.tl_val = 17;
    D.now = 2000000000ull;
    const u64 band = 1ull << TEX_BAND_SHIFT, turn = band * TEX_BANDS;
    int big = add_texture(0, 80 * band, 0);
    check_write(79 * band, 4096);
    check_write(80 * band, 4096);
    tex_remove(big);
    int old = add_texture(turn - 4096, 8192, 0);
    assert(old == big);
    int alias = add_texture(0, 4096, 0);
    int recent = add_texture(turn, band, D.now - 1000000000ull);
    int adjacent = add_texture(turn + band, band, 0);
    int fresh = add_texture(turn, band, 0);
    check_write(turn - 8192, 4096);
    check_write(turn, 4095);
    check_write(turn, 4096);
    tex_drop_overlapping(&g_tex[fresh]);
    assert(D.tex_stale == 1 && !g_tex[old].live && g_tex[recent].live);
    assert(g_tex[fresh].live && g_tex[adjacent].live && g_tex[alias].live);
    for (int b = 0; b < TEX_BANDS; b++) assert(!(g_tex_bands[b][old >> 6] & (1ull << (old & 63))));
    assert(add_texture(band, turn + 4096, 0) == old);
    check_write(turn, 4096);
    check_write(0, 2 * turn);
    tex_remove(old);

    unsigned seed = 43;
    for (int i = 0; i < 513; i++)
        add_texture(rand_r(&seed), 4096ull << (rand_r(&seed) % 11), 0);
    for (int j = 0; j < 2000; j++) {
        int i = rand_r(&seed) % g_ntex;
        tex_remove(i);
        u64 a = rand_r(&seed);
        assert(add_texture(a, 1 + rand_r(&seed) % (4 * band), 0) == i);
        check_write(j % 2 ? a : (u64)rand_r(&seed), 4096ull << (rand_r(&seed) % 15));
    }
    free(D.garbage);
    puts("texture range index OK");
    return 0;
}
