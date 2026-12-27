// SPDX-License-Identifier: GPL-2.0-or-later
// Every input of a stage's translation choice must change its key (the draw-to-draw reuse in render.c).
#include "../src/render_int.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int differs(StageKey a, StageKey b) { return memcmp(&a, &b, sizeof a) != 0; }

int main(void) {
    assert(d1_ps_n_interp(0) == 0);
    assert(d1_ps_n_interp(5) == 5);
    assert(d1_ps_n_interp(32) == 32);
    assert(d1_ps_n_interp(33) == 32);
    assert(d1_ps_n_interp(0x3fu) == 32);
    assert(d1_ps_n_interp(0xfffffc00u | 7u) == 7);

    u32 cntl[32] = {0};
    StageKey k = d1_stage_key(0x1000, 0x2000, 1, 2, cntl, 32, 0);
    assert(!differs(k, d1_stage_key(0x1000, 0x2000, 1, 2, cntl, 32, 0)));
    assert(!differs(k, d1_stage_key(0x1000, 0x2000, 1, 2, cntl, 40, 0)));  // clamped to 32
    assert(differs(k, d1_stage_key(0x1100, 0x2000, 1, 2, cntl, 32, 0)));
    assert(differs(k, d1_stage_key(0x1000, 0x2100, 1, 2, cntl, 32, 0)));
    assert(differs(k, d1_stage_key(0x1000, 0x2000, 3, 2, cntl, 32, 0)));
    assert(differs(k, d1_stage_key(0x1000, 0x2000, 1, 3, cntl, 32, 0)));
    for (int i = 0; i < 32; i++) {
        cntl[i] = 1;
        assert(differs(k, d1_stage_key(0x1000, 0x2000, 1, 2, cntl, 32, 0)));
        cntl[i] = 0;
    }
    // Only slots < n_interp count; stale slots >= n_interp are ignored, while n_interp itself counts.
    StageKey k4 = d1_stage_key(0x1000, 0x2000, 1, 2, cntl, 4, 0);
    assert(differs(k4, d1_stage_key(0x1000, 0x2000, 1, 2, cntl, 3, 0)));
    assert(differs(k4, d1_stage_key(0x1000, 0x2000, 1, 2, cntl, 5, 0)));
    for (int i = 0; i < 32; i++) {
        cntl[i] = 0x55 + (u32)i;
        assert(differs(k4, d1_stage_key(0x1000, 0x2000, 1, 2, cntl, 4, 0)) == (i < 4));
        cntl[i] = 0;
    }
    // n_interp == 0 ignores all slots and matches NULL cntl, while differing from n_interp == 1.
    StageKey k0 = d1_stage_key(0x1000, 0x2000, 1, 2, cntl, 0, 0);
    assert(!differs(k0, d1_stage_key(0x1000, 0x2000, 1, 2, NULL, 9, 0)));
    assert(differs(k0, d1_stage_key(0x1000, 0x2000, 1, 2, cntl, 1, 0)));
    for (int i = 0; i < 32; i++) cntl[i] = 0x100 + (u32)i;
    assert(!differs(k0, d1_stage_key(0x1000, 0x2000, 1, 2, cntl, 0, 0)));
    memset(cntl, 0, sizeof cntl);
    for (u32 f = 0; f < 16; f++)  // only the packed 16-bit export formats other than half floats count
        for (int mrt = 0; mrt < 8; mrt++)
            assert(differs(k, d1_stage_key(0x1000, 0x2000, 1, 2, cntl, 32, f << (4 * mrt))) == (f >= 5 && f <= 8));
    puts("stage_key_test: PASS");
}
