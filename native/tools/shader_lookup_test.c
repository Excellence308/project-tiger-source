// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic cache placement and identity checks; no guest memory or GPU.
#define _GNU_SOURCE
#ifdef NDEBUG
#error Build this test with assertions enabled.
#endif
#include <assert.h>
#include "../src/render.c"

static ShaderEnt* remember(u64 a, u64 f, int s, u64 k, u64 l) {
    ShaderEnt* e = lookup(a, f, s, k, l);
    assert(e && !e->addr);
    e->addr = a; e->fetch = f; e->stage = s; e->key = k; e->link = l;
    g_ncache++;
    return e;
}

int main(void) {
    enum { N = 64 };
    ShaderEnt* saved[N];
    // Same low index bits, different high address bits, as in separate allocations.
    for (int i = 0; i < N; i++) saved[i] = remember((u64)(i + 1) * CACHE, 0, 0, ~0ull, 0);
    for (int i = N - 1; i >= 0; i--) {
        u64 a = (u64)(i + 1) * CACHE;
        assert(lookup(a, 0, 0, ~0ull, 0) == saved[i]);
    }
    unsigned longest = 0, run = 0;
    for (unsigned i = 0; i < 2u * CACHE; i++) {
        run = g_cache[i % CACHE] ? run + 1 : 0;
        if (run > longest) longest = run;
    }
    printf("longest occupied run: %u of %u synthetic entries\n", longest, N);
    fflush(stdout);
    assert(longest < N); // The old index creates one linear-probe cluster.
    u64 a = CACHE;
    ShaderEnt* by_fetch = remember(a, 256, 0, ~0ull, 0);
    ShaderEnt* by_stage = remember(a, 0, 1, ~0ull, 0);
    ShaderEnt* by_key = remember(a, 0, 0, 0, 0);
    ShaderEnt* by_link = remember(a, 0, 0, ~0ull, 1);
    saved[0]->dead = 1;
    ShaderEnt* replacement = remember(a, 0, 0, ~0ull, 0);
    assert(lookup(a, 0, 0, ~0ull, 0) == replacement && replacement != saved[0]);
    assert(lookup(a, 256, 0, ~0ull, 0) == by_fetch && lookup(a, 0, 1, ~0ull, 0) == by_stage);
    assert(lookup(a, 0, 0, 0, 0) == by_key && lookup(a, 0, 0, ~0ull, 1) == by_link);
    for (unsigned i = 0; i < CACHE; i++) free(g_cache[i]);
    puts("shader_lookup_test: PASS");
    return 0;
}
