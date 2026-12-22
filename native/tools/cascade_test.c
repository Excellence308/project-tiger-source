// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic directional shadow inputs, no capture or Vulkan device required.
// cc -std=c11 -O2 tools/cascade_test.c -lm -o cascade_test
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../src/d1cascade.h"

int main(void) {
    D1CascadeOptions opt = d1_cascade_options(NULL, NULL);
    assert(opt.scale == 2 && opt.fit);
    opt = d1_cascade_options("2", "0");
    assert(opt.scale == 2 && !opt.fit);
    opt = d1_cascade_options("1", "0");
    assert(opt.scale == 1 && !opt.fit);
    opt = d1_cascade_options("invalid", NULL);
    assert(opt.scale == 1 && !opt.fit);
    opt = d1_cascade_options("1", NULL);
    assert(opt.scale == 1 && opt.fit);
    D1Cascade s = {.limit = 2048, .scale = opt.scale};
    D1CascadeFit fit = {.grid = {1024, 1024, 1024, 1024}};
    unsigned n = d1_cascade_size(&fit, s.limit);
    assert(n == 1024);
    d1_cascade_begin(&s, n, 1, n, n);
    assert(!s.scaled && s.addr == 1);
    s.verified_addr = s.addr;
    d1_cascade_begin(&s, n, 1, n, n);
    assert(!s.scaled && s.addr == 1 && !s.verified_addr);
    s.scale = 2;
    s.verified_addr = s.addr;
    d1_cascade_begin(&s, n, 1, n, n);
    assert(s.scaled);
    d1_cascade_begin(&s, n, 1, n, n); // previous resolve missing
    assert(!s.scaled);
    s.verified_addr = 1;
    d1_cascade_begin(&s, n, 2, n, n);
    assert(!s.scaled);
    s.verified_addr = 2;
    d1_cascade_begin(&s, n, 2, n, n/2);
    assert(!s.addr && !s.scaled);

    d1_cascade_snap(&fit, n * 2);
    assert(d1_cascade_size(&fit, s.limit) == 2 * n && fit.snap[0] == 1);
    assert(!d1_cascade_size(&fit, s.limit - 1));
    fit.grid[1] = 0;
    assert(!d1_cascade_size(&fit, s.limit));
    fit.grid[0] = NAN;
    assert(!d1_cascade_size(&fit, s.limit));

    D1CascadeFilter cb = {.texel = {n, n, 1.0f/n, 1.0f/n}};
    D1CascadeFilter orig = cb;
    assert(!d1_cascade_filter(&cb, n/2, n));
    assert(!memcmp(&orig, &cb, sizeof cb));
    assert(d1_cascade_filter(&cb, n, n * 2));
    for (int i = 0; i < 2; i++) {
        assert(cb.texel[i] == 2 * n);
        assert(cb.texel[i] * cb.texel[i+2] == 1.0f);
    }
    cb.texel[3] = 0;
    assert(!d1_cascade_filter(&cb, 2 * n, n));
    // A unit-width depth comparison ramp. Native texels span half a
    // unit in the near split and two in the far split.
    _Static_assert(sizeof cb == 0x1a0 && sizeof fit == 0x220, "shader CB sizes");
    cb = orig;
    float* m = cb.transform + 0x70 / sizeof(float);
    m[0] = m[5] = 4.0f/n;
    m[10] = 0.125f;
    cb.compare[0] = 8;
    assert(d1_cascade_footprint(&cb) == 0);
    m[0] = m[5] = 1.0f/n;
    assert(d1_cascade_footprint(&cb) == 2);
    // Rotation and translation cannot change the filter width.
    m[1] = m[0]; m[4] = -m[5]; m[0] = m[5] = 0;
    m[12] = 50; m[13] = -15;
    assert(d1_cascade_footprint(&cb) == 2);
    assert(d1_cascade_filter(&cb, n, 2*n));
    assert(d1_cascade_footprint(&cb) == 0);
    cb.compare[0] = INFINITY;
    assert(d1_cascade_footprint(&cb) == 0);
    m[4] = NAN;
    assert(d1_cascade_footprint(&cb) == 0);
    puts("PASS: cascade identification, snap grid, PCF constants and footprint");
}
