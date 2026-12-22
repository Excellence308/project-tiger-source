// SPDX-License-Identifier: GPL-2.0-or-later
// Build 56578 directional shadow passes. Sizes come from the fit shader's
// constant buffer and must agree with the depth clear and PCF kernel.
#pragma once
#include <stdint.h>
#include <math.h>
#include <string.h>

typedef struct {
    unsigned scale;
    int fit;
} D1CascadeOptions;

// At native resolution specialize only the one-pixel fit. Keep the game's
// nine-tap resolve, including its original texel grid and comparison ramp.
static inline D1CascadeOptions d1_cascade_options(const char* scale, const char* filter) {
    int doubled = !scale || !strcmp(scale, "2");
    int fit = (doubled || !strcmp(scale, "1")) && (!filter || strcmp(filter, "0"));
    return (D1CascadeOptions){doubled ? 2u : 1u, fit};
}

typedef struct {
    uint32_t limit, pending, size, scale;
    uint64_t addr, verified_addr, resolves, wide;
    int scaled;
} D1Cascade;

// Only a full depth clear directly following a fit can start a cascade.
// A previously validated resolve at the same guest address and size is
// required before allocating a larger image. A missing resolve disarms it.
static inline void d1_cascade_begin(D1Cascade* s, unsigned fit, uint64_t addr,
                                    unsigned width, unsigned height) {
    if (!fit || width != fit || height != fit) addr = 0;
    s->scaled = s->scale == 2 && addr && addr == s->verified_addr && fit == s->size;
    s->addr = addr;
    s->size = fit;
    s->verified_addr = 0;
}

typedef struct {
    float params[0x200 / sizeof(float)];
    float grid[4];   // s_buffer_load_dwordx2 at 0x200, used to quantize XY
    float snap[4];   // s_buffer_load_dword at 0x210, enables scale and origin snapping
} D1CascadeFit;

typedef struct {
    float transform[0xf0 / sizeof(float)];
    float texel[4];  // width, height, du, dv for integer image_load_mip and tent weights
    float screen[4];
    float compare[4];  // depth ramp slope, unused, contrast, unused
    float rest[(0x1a0 - 0x120) / sizeof(float)];
} D1CascadeFilter;

static inline unsigned d1_cascade_size(const D1CascadeFit* fit, unsigned limit) {
    float n = fit->grid[0], snap = fit->snap[0];
    if (!(n > 0 && n <= limit) || (unsigned)n != n || (snap != 0 && snap != 1)) return 0;
    for (int i = 1; i < 4; i++)
        if (fit->grid[i] != n || fit->snap[i] != snap) return 0;
    return (unsigned)n;
}

static inline void d1_cascade_snap(D1CascadeFit* fit, unsigned size) {
    for (int i = 0; i < 4; i++) {
        fit->grid[i] = (float)size;
        fit->snap[i] = 1.0f;
    }
}

static inline int d1_cascade_filter(D1CascadeFilter* cb, unsigned guest, unsigned actual) {
    if (!guest || !actual) return 0;
    for (int i = 0; i < 2; i++)
        if (cb->texel[i] != (float)guest || cb->texel[i+2] != 1.0f / guest) return 0;
    cb->texel[0] = cb->texel[1] = (float)actual;
    cb->texel[2] = cb->texel[3] = 1.0f / actual;
    return 1;
}

// The view-to-light transform maps the XY extent to [-1,1], and depth
// to [0,1]. Compare the geometric mean texel footprint to the width of
// the game's depth comparison ramp, both in world units. The fit shader
// can zoom in further, so the resolve divides by its actual XY scale.
static inline float d1_cascade_footprint(const D1CascadeFilter* cb) {
    const float* m = cb->transform + 0x70 / sizeof(float);
    float norm[3] = {0};
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i) norm[j] += m[4*i+j] * m[4*i+j];
    if (!(norm[0] > 0 && norm[1] > 0 && norm[2] > 0 && cb->texel[0] > 0)) return 0;
    float xy = sqrtf(sqrtf(norm[0] * norm[1]));
    float ratio = 2.0f * sqrtf(norm[2]) * cb->compare[0] / (cb->texel[0] * xy);
    return isfinite(ratio) && ratio > 1.0f ? ratio : 0.0f;
}
