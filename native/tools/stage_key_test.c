// SPDX-License-Identifier: GPL-2.0-or-later
// Every input of a stage's translation choice must change its key (the draw-to-draw reuse in render.c).
#include "../src/render_int.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int differs(StageKey a, StageKey b) { return memcmp(&a, &b, sizeof a) != 0; }

int main(void) {
    u32 cntl[32] = {0};
    StageKey k = d1_stage_key(0x1000, 0x2000, 1, 2, cntl, 0);
    assert(!differs(k, d1_stage_key(0x1000, 0x2000, 1, 2, cntl, 0)));
    assert(differs(k, d1_stage_key(0x1100, 0x2000, 1, 2, cntl, 0)));
    assert(differs(k, d1_stage_key(0x1000, 0x2100, 1, 2, cntl, 0)));
    assert(differs(k, d1_stage_key(0x1000, 0x2000, 3, 2, cntl, 0)));
    assert(differs(k, d1_stage_key(0x1000, 0x2000, 1, 3, cntl, 0)));
    for (int i = 0; i < 32; i++) {
        cntl[i] = 1;
        assert(differs(k, d1_stage_key(0x1000, 0x2000, 1, 2, cntl, 0)));
        cntl[i] = 0;
    }
    for (u32 f = 0; f < 16; f++)  // only the packed 16-bit export formats other than half floats count
        for (int mrt = 0; mrt < 8; mrt++)
            assert(differs(k, d1_stage_key(0x1000, 0x2000, 1, 2, cntl, f << (4 * mrt))) == (f >= 5 && f <= 8));
    puts("stage_key_test: PASS");
}
