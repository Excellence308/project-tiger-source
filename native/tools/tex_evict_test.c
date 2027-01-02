// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Offline texture pressure with synthetic handles. No Vulkan device.
#include "../src/draw.c"
#include <assert.h>

#define X(n) PFN_##n n;
FUNCS(X)
#undef X
VkPhysicalDevice d1vk_physical(void) { abort(); }

enum { UNIT = 64 << 10 };
static const u64 second = 1000000000ull;

// The last slot is live but still waiting for its image.
static void fill(int n) {
    D.now = 4 * second;
    D.mem_budget_ok = D.ngarbage = 0;
    D.tex_evicted = D.tex_bytes = 0;
    g_ntex = n;
    g_tex_free = -1;
    memset(g_tex_head, -1, sizeof g_tex_head);
    for (int i = 0; i < n; i++) {
        uintptr_t id = i + 1;
        Tex* x = &g_tex[i];
        *x = (Tex){.key = {(u32)id}, .live = 1, .used = D.now - second, .addr = id * UNIT, .size = UNIT};
        if (i < n - 1) {
            x->bytes = UNIT;
            x->img = (VkImage)id;
            x->mem = (VkDeviceMemory)(id + MAX_TEX);
            x->view = (VkImageView)(id + 2 * MAX_TEX);
            D.tex_bytes += x->bytes;
        }
        u32 h = tex_key_hash(x->key);
        x->next = g_tex_head[h];
        g_tex_head[h] = i;
        g_ta[i] = x->addr;
        g_te[i] = x->addr + x->size;
    }
    D.tex_budget = D.tex_bytes;
}

static int by_age(const void* a, const void* b) {
    int i = *(const int*)a, j = *(const int*)b;
    if (g_tex[i].used == g_tex[j].used) return i - j;
    return g_tex[i].used < g_tex[j].used ? -1 : 1;
}

// Sort independently and take just the prefix needed to fit, or every eligible image.
static int check(u64 need, u64 limit) {
    static int order[MAX_TEX];
    int n = 0, live = 0, count = 0;
    for (int i = 0; i < g_ntex; i++) {
        const Tex* x = &g_tex[i];
        if (!x->live) continue;
        live++;
        if (x->bytes && D.now - x->used >= second) order[n++] = i;
    }
    qsort(order, n, sizeof *order, by_age);
    u64 bytes = D.tex_bytes, evicted = D.tex_evicted;
    while (bytes + need > limit && count < n) bytes -= g_tex[order[count++]].bytes;
    int start = D.ngarbage, tail = g_tex_free;
    assert(start + count <= (int)(sizeof D.garbage / sizeof *D.garbage));
    tex_evict(need);
    assert(D.tex_bytes == bytes && D.tex_evicted == evicted + count && D.ngarbage == start + count);
    int next = g_tex_free;
    for (int j = count - 1; j >= 0; j--) {
        int i = order[j];
        const Garbage* r = &D.garbage[start + j];
        assert((uintptr_t)r->img == i + 1u && (uintptr_t)r->mem == i + 1u + MAX_TEX && (uintptr_t)r->view == i + 1u + 2 * MAX_TEX);
        const Tex* x = &g_tex[i];
        assert(next == i && !x->live && !x->bytes && !x->img && !x->mem && !x->view && !g_ta[i] && !g_te[i]);
        next = x->next;
    }
    assert(next == tail);
    int chained = 0;
    for (u32 h = 0; h < TEX_HASH; h++)
        for (int i = g_tex_head[h]; i >= 0; i = g_tex[i].next) {
            assert(i < g_ntex && g_tex[i].live && tex_key_hash(g_tex[i].key) == h);
            assert(++chained <= live);
        }
    assert(chained == live - count);
    return count;
}

// The same bytes at another address show one image; whoever leaves last gives it back, once.
static void shared(void) {
    static u8 px[4096];
    for (u32 i = 0; i < sizeof px; i++) px[i] = (u8)(i * 7 ^ i >> 5);
    u64 c = tex_content(px, sizeof px);
    assert(c && c == tex_content(px, sizeof px) && !tex_content(px, 0) && !tex_content(px, 40) && c != tex_content(px, sizeof px - 32));
    // Verify 32-byte tail handling (32, 64, 96, 4064 bytes) and sensitivity to a single bit flip in every lane.
    const u64 sizes[] = {32, 64, 96, 128, 160, sizeof px - 32, sizeof px};
    for (size_t s = 0; s < sizeof sizes / sizeof sizes[0]; s++) {
        u64 sz = sizes[s], base = tex_content(px, sz);
        assert(base && base == tex_content(px, sz));
        for (u64 pos = 0; pos < sz && pos < 96; pos += 8) {
            px[pos] ^= 0x80;
            assert(tex_content(px, sz) != base);
            px[pos] ^= 0x80;
        }
        px[sz - 1] ^= 0x01;
        assert(tex_content(px, sz) != base);
        px[sz - 1] ^= 0x01;
        assert(tex_content(px, sz) == base);
    }
    // Keep the scalar fallback covered even when running on an AES-NI CPU.
    u64 sc = tex_content_scalar(px, sizeof px);
    assert(sc && sc == tex_content_scalar(px, sizeof px));
    px[7] ^= 0x80; px[39] ^= 0x80;  // the top bit of two words of one lane
    assert(tex_content(px, sizeof px) != c && tex_content_scalar(px, sizeof px) != sc);

    fill(6);
    u64 all = D.tex_bytes;
    g_tc[0] = c;
    for (int i = 1; i < 5; i++) {
        tex_free(&g_tex[i]);
        g_tex[i].key[1] = 0x12 + i;  // another address
    }
    D.ngarbage = 0;
    g_tex[3].key[3] = 1;            // other channels
    g_tex[4].key[1] |= 1u << 20;    // another format
    assert(!tex_share(&g_tex[1], 0) && !tex_share(&g_tex[1], c + 1) && !tex_share(&g_tex[3], c) && !tex_share(&g_tex[4], c));
    g_tex[2].size++;
    assert(!tex_share(&g_tex[2], c));
    g_tex[2].size--;
    VkImage img = g_tex[0].img;
    for (int i = 1; i < 3; i++) {
        assert(tex_share(&g_tex[i], c) && g_tex[i].img == img && g_tex[i].view == g_tex[0].view);
        g_tc[i] = c;
    }
    assert(D.tex_bytes == all - 4 * UNIT && g_tex[0].bytes + g_tex[1].bytes + g_tex[2].bytes == UNIT);
    g_tex[2].use_batch = 9;
    tex_free(&g_tex[2]);  // used in batch 9: whoever has the image now must not upload into it before that batch's draws
    tex_free(&g_tex[0]);
    assert(!D.ngarbage && !g_tex[0].img && !g_tex[2].img && g_tex[1].img == img && !g_tex[1].peer);
    assert(g_tex[1].use_batch == 9 && g_tex[1].bytes == UNIT && D.tex_bytes == all - 4 * UNIT);
    assert(!tex_share(&g_tex[1], c));  // not with itself
    tex_free(&g_tex[1]);
    assert(D.ngarbage == 1 && D.garbage[0].img == img && D.tex_bytes == all - 5 * UNIT);
    memset(g_tc, 0, sizeof g_tc);
}

int main(void) {
    shared();
    fill(0);
    assert(check(UNIT, 0) == 0);
    fill(2);
    assert(check(0, D.tex_budget) == 0);
    assert(check(1, D.tex_budget) == 1);
    assert(check(2 * UNIT, D.tex_budget) == 0);

    fill(99);  // equal timestamps, partial last group, holes and a pending upload
    tex_remove(1);
    g_tex[1].bytes = UNIT;  // even with stale metadata a dead slot is ineligible
    g_tex[98].used = 0;
    g_tex[2].used++;  // one nanosecond inside the grace period
    D.tex_budget = D.tex_bytes;
    assert(check(98 * UNIT, D.tex_budget) == 96);
    assert(g_tex[2].live && g_tex[98].live);
    D.now++;
    assert(check(98 * UNIT, D.tex_budget) == 1);

    fill(257);  // cached driver budget is tighter than the configured one
    D.mem_budget_ok = 1;
    D.tex_dyn_at = D.now;
    D.tex_dyn = D.tex_bytes - 5 * UNIT;
    assert(check(1, D.tex_dyn) == 6);

    fill(MAX_TEX);
    for (int i = 0; i < g_ntex - 1; i++) {
        Tex* x = &g_tex[i];
        x->used = (i * 73u % 128) * (second / 32);  // interleaved ties and recent images
        x->bytes += (i % 5) * UNIT;
        D.tex_bytes += x->bytes - UNIT;
    }
    D.tex_budget = D.tex_bytes;
    assert(check(64 * 1024 * 1024, D.tex_budget) > 1);
    for (int i = 0; i < g_ntex; i++) g_tex[i].used = D.now;
    assert(check(70 * 1024 * 1024, D.tex_budget) == 0);
    puts("tex_evict_test: ok");
    return 0;
}
