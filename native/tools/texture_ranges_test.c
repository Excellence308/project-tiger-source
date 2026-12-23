// SPDX-License-Identifier: GPL-2.0-or-later
// Check the production texture index against a full scan, without a Vulkan device.
#include "../src/draw.c"
#undef NDEBUG
#include <assert.h>

PFN_vkGetSemaphoreCounterValue vkGetSemaphoreCounterValue;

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
        g_tex[i].dirty = 0;
        g_tex[i].wr_tl = 0;
    }
    u64 gen = D.tex_gen;
    tex_note_write(a, n);
    int any = 0;
    for (int i = 0; i < g_ntex; i++) {
        const Tex* t = &g_tex[i];
        int hit = n && t->live && t->img && a < t->addr + t->size && t->addr < a + n;
        assert(t->dirty == hit);
        assert(t->checked == (u64)!hit);
        assert(t->wr_tl == (hit ? D.flushes + 1 : 0));
        any |= hit;
    }
    assert(D.tex_gen == gen + any);
}

static void check_layout(void) {
    TexLayout l;
    // 256x128, 3 slices padded to 4, 3 mip levels. The last level is micro.
    u32 desc[8] = {0, 10u << 20, 255 | (127u << 14), 2u << 16, 255u << 13, 2u << 13};
    for (unsigned tile = 0; tile <= 10; ++tile) {
        desc[3] = (tile << 20) | (2u << 16);
        if (tile >= 6 && tile <= 8) {
            assert(tex_layout(desc, 13, &l) == -2);
            continue;
        }
        assert(!tex_layout(desc, 13, &l));
        assert(l.slots == 4 && l.slices == 3 && l.levels == 3 && l.bpe == 4);
        assert(l.ltile[0] == tile && l.ltile[2] == (tile <= 5 ? 5 : 9));
        assert(l.off[1] == 4 * l.lsize[0] && l.off[2] == l.off[1] + 4 * l.lsize[1]);
        assert(l.total == l.off[2] + 4 * l.lsize[2]);
        assert(tex_layout(desc, 10, &l) == -2);
    }
    assert(swap_sel(6 | 5 << 3 | 4 << 6 | 7 << 9, 1) == 0xfac);
    assert(swap_sel(4 << 9, 0) == 4 << 9);
    Target color = {.kw=128, .kh=64, .w=120, .h=64, .layers=1, .fmt=VK_FORMAT_R32_SFLOAT};
    Target depth = {.kw=128, .kh=80, .w=120, .h=80, .layers=1, .depth=1, .fmt=VK_FORMAT_D32_SFLOAT};
    assert(alias_extent_compatible(&depth, &color) && alias_extent_compatible(&color, &depth));
    color.kw = 256;
    assert(!alias_extent_compatible(&depth, &color));
    color.kw = 128;
    color.fmt = VK_FORMAT_R8G8B8A8_UNORM;
    assert(!alias_extent_compatible(&depth, &color));
    u64 gen = D.tg_gen;
    target_set_swap(&color, 1);
    target_set_swap(&color, 1);
    assert(D.tg_gen == gen + 1);
}

static void check_image_key(void) {
    u32 a[7], b[7], t[8] = {0};
    for (u32 type = 8; type <= 13; type++) {
        tex_image_key(a, t, type);
        // Change sampling hints, swizzle bits (t[3] bits 0..11), and unused bits without changing the image.
        u32 other[8] = {0, 0xfffu << 8, 0xfu << 28, (3u << 26) | 0xfffu, 0x1fu << 27, 0x3fu << 26};
        tex_image_key(b, other, type);
        assert(!memcmp(a, b, sizeof a));
        for (int word = 0; word <= 5; word++) {
            t[word] = 1;
            tex_image_key(b, t, type);
            int used = word < 3 || (word == 4 ? type == 10 : word == 5 ? (type == 12 || type == 13) : 0);
            assert(!!memcmp(a, b, sizeof a) == used);
            t[word] = 0;
        }
        t[3] = 1u << 12;
        tex_image_key(b, t, type);
        assert(memcmp(a, b, sizeof a));
        t[3] = 0;
    }
}

static void check_bc3d_and_span_hash(void) {
    // 3D BC5 texture (dfmt=39, nfmt=0, tile=13, type=10), 64x64x16
    u32 desc[8] = {0, 39u << 20, 63u | (63u << 14), 13u << 20, 15u | (63u << 13), 0};
    TexLayout l;
    D.bc_ok = 1;
    D.bc3d_ok = 0;
    assert(tex_layout(desc, 10, &l) == -2);
    D.bc3d_ok = 1;
    assert(!tex_layout(desc, 10, &l));
    assert(l.vol == 1 && l.blk == 4 && l.bpe == 16 && l.fmt == VK_FORMAT_BC5_UNORM_BLOCK);
    assert(l.w == 64 && l.h == 64 && l.depth == 16 && l.levels == 1 && l.total > 0);
    VkBufferImageCopy rg[16];
    u64 upload_bytes = tex_regions(&l, rg);
    assert(upload_bytes == 16ull * 16ull * 16ull * 16ull);
    assert(rg[0].imageExtent.width == 64 && rg[0].imageExtent.height == 64 && rg[0].imageExtent.depth == 16);

    // tex_view_span narrows mip-view and single-mip slice-view spans
    u32 t2[8] = {0, 10u << 20, 255 | (127u << 14), (13u << 20) | (2u << 16) | (1u << 12), 255u << 13, (2u << 13) | 1u};
    assert(!tex_layout(t2, 13, &l));
    u64 va = 0, vs = 0;
    tex_view_span(0x100000ull, &l, &va, &vs);
    assert(va == 0x100000ull + l.off[1] && vs == l.total - l.off[1] && vs < l.total);

    // tex_sum128 covers all bytes up to 512 KiB (detects 1-byte interior flips)
    u8* buf = calloc(1, 256u << 10);
    assert(buf != NULL);
    u64 hi0 = 0, lo0 = tex_sum128(buf, 256u << 10, &hi0);
    buf[123457] = 1;
    u64 hi1 = 0, lo1 = tex_sum128(buf, 256u << 10, &hi1);
    assert(lo0 != lo1 || hi0 != hi1);
    free(buf);
}

static void check_subresources(void) {
    TexLayout l;
    VkBufferImageCopy rg[16];
    u32 t[8] = {0, 10u << 20, 255 | (127u << 14), (13u << 20) | (2u << 16), 255u << 13, 2u << 13};
    assert(!tex_layout(t, 13, &l));
    assert(tex_regions(&l, rg) == (256*128 + 128*64 + 64*32) * 4 * 3);
    u64 off = l.off[1];
    t[3] |= 1u << 12;
    t[5] |= 1;
    assert(!tex_layout(t, 13, &l));
    assert(l.first_level == 1 && l.first_slice == 1 && l.off[1] == off);
    assert(tex_regions(&l, rg) == (128*64 + 64*32) * 4 * 2);
    assert(rg[0].imageExtent.width == 128 && rg[0].imageExtent.height == 64);
    assert(rg[0].imageSubresource.baseArrayLayer == 0 && rg[0].imageSubresource.layerCount == 2);
    assert(!rg[0].imageSubresource.mipLevel && rg[1].imageSubresource.mipLevel == 1);
    assert(rg[1].bufferOffset == 128*64*4*2);
    // Volume mip depth shrinks, array layers do not. Cubes keep all faces.
    t[4] |= 7;
    assert(!tex_layout(t, 10, &l) && !l.first_slice);
    assert(tex_regions(&l, rg) == (128*64*4 + 64*32*2) * 4);
    assert(rg[0].imageExtent.depth == 4 && rg[1].imageExtent.depth == 2);
    assert(!tex_layout(t, 11, &l) && !l.first_slice);
    assert(tex_regions(&l, rg) == (128*64 + 64*32) * 4 * 6);
    assert(rg[0].imageSubresource.layerCount == 6);
    // Tiny mips need independent aligned regions and a content-sensitive hash.
    t[1] = 1u << 20;
    t[2] = 3 | (3u << 14);
    t[4] = 3u << 13;
    assert(!tex_layout(t, 9, &l));
    assert(tex_regions(&l, rg) == 32 && rg[1].bufferOffset == 16);
    assert(tex_sum((const u8*)"a", 1) != tex_sum((const u8*)"b", 1));
    t[3] |= 15u << 12;
    t[5] |= 7;
    assert(!tex_layout(t, 13, &l) && !l.first_level && !l.first_slice);
}

int main(void) {
    check_image_key();
    check_bc3d_and_span_hash();
    check_subresources();
    check_layout();
    tex_init();
    D.flushes = 17;
    D.now = 2000000000ull;
    const u64 band = 1ull << TEX_BAND_SHIFT, turn = band * TEX_BANDS;
    int big = add_texture(0, 80 * band, 0);
    D.tex_on = 1;
    D.vram_ok = 0;
    Tex* t = &g_tex[big];
    t->checked = D.now;
    t->sum = 123;
    d1_draw_note_cpu_write(1024, 1);
    d1_draw_note_cpu_write(1024, 1);
    vram_poll_cpu_invalidations();
    assert(t->dirty && !t->checked && !t->wr_tl && t->sum == 123);
    tex_note_write(32, 1);
    tex_note_write(32, 1);
    assert(t->dirty && !t->checked && t->wr_tl == 18);
    t->dirty = 0;
    t->checked = D.now;
    for (int i = 0; i <= VRAM_INV_CAP; i++)
        d1_draw_note_cpu_write(100 * band + 2 * i, 1);
    assert(g_vram_inv_all);
    vram_poll_cpu_invalidations();
    assert(t->dirty && !t->checked && t->wr_tl == 18);
    D.tl = (VkSemaphore)(uintptr_t)1;
    D.tl_val = 31;
    tex_note_write(32, 1);
    assert(t->wr_tl == 32);
    D.tl = VK_NULL_HANDLE;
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
