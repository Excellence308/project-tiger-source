// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: AMD FidelityFX Super Resolution 1 (EASU upscale + RCAS sharpen) as two compute
// shaders, built here as SPIR-V with our own builder (no shader compiler needed). Written from
// the algorithm as AMD published it (MIT licence); the math follows ffx_fsr1.h's FsrEasuF and
// FsrRcasF in their full-precision, no-denoise form.
//
// The FSR 1 algorithm and constants are from AMD FidelityFX ffx_fsr1.h:
//   Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved.
//   Permission is hereby granted, free of charge, to any person obtaining a copy of this software and
//   associated documentation files (the "Software"), to deal in the Software without restriction,
//   including without limitation the rights to use, copy, modify, merge, publish, distribute,
//   sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
//   furnished to do so, subject to the following conditions: The above copyright notice and this
//   permission notice shall be included in all copies or substantial portions of the Software.
//   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT
//   NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
//   NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
//   DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT
//   OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
//
// EASU: binding 0 = input sampled image, binding 1 = output RGBA8 or RGB10A2 storage image, binding 2 =
// nearest/clamp-to-edge sampler (used with OpImageGather). RCAS: bindings 0 & 1 (texelFetch).
// Push constants = 3 vec4 (see fsr.h). Work groups are 8x8.
#include "fsr.h"

#include <stdlib.h>
#include <math.h>
#include <string.h>

typedef struct {
    Spv* m;
    SpvWords* f;
    SpvId tf, tv2, tv3, tv4, ti, tiv2, tu, tuv3, tb;
} B;

static SpvId op1(B* b, uint32_t op, SpvId t, SpvId x) { SpvId r = spv_id(b->m); SPV_OP(b->f, op, t, r, x); return r; }
static SpvId op2(B* b, uint32_t op, SpvId t, SpvId x, SpvId y) { SpvId r = spv_id(b->m); SPV_OP(b->f, op, t, r, x, y); return r; }
static SpvId ext1(B* b, SpvId t, uint32_t i, SpvId x) { SpvId r = spv_id(b->m); SPV_OP(b->f, SpvOpExtInst, t, r, b->m->glsl, i, x); return r; }
static SpvId ext2(B* b, SpvId t, uint32_t i, SpvId x, SpvId y) { SpvId r = spv_id(b->m); SPV_OP(b->f, SpvOpExtInst, t, r, b->m->glsl, i, x, y); return r; }
static SpvId ext3(B* b, SpvId t, uint32_t i, SpvId x, SpvId y, SpvId z) {
    SpvId r = spv_id(b->m); SPV_OP(b->f, SpvOpExtInst, t, r, b->m->glsl, i, x, y, z); return r;
}
enum { GLSL_Pow = 26, GLSL_FMin = 37, GLSL_FMax = 40, GLSL_SClamp = 45 };

// scalar float helpers
static SpvId C(B* b, float v) { return spv_const_f32(b->m, v); }
static SpvId add(B* b, SpvId x, SpvId y) { return op2(b, SpvOpFAdd, b->tf, x, y); }
static SpvId sub(B* b, SpvId x, SpvId y) { return op2(b, SpvOpFSub, b->tf, x, y); }
static SpvId mul(B* b, SpvId x, SpvId y) { return op2(b, SpvOpFMul, b->tf, x, y); }
static SpvId fdiv(B* b, SpvId x, SpvId y) { return op2(b, SpvOpFDiv, b->tf, x, y); }
static SpvId fmin_(B* b, SpvId x, SpvId y) { return ext2(b, b->tf, GLSL_FMin, x, y); }
static SpvId fmax_(B* b, SpvId x, SpvId y) { return ext2(b, b->tf, GLSL_FMax, x, y); }
static SpvId fabs_(B* b, SpvId x) { return ext1(b, b->tf, GLSLFAbs, x); }
static SpvId sat(B* b, SpvId x) { return ext3(b, b->tf, GLSLFClamp, x, C(b, 0), C(b, 1)); }
static SpvId rcp(B* b, SpvId x) { return fdiv(b, C(b, 1), x); }
static SpvId sel(B* b, SpvId t, SpvId c, SpvId x, SpvId y) { SpvId r = spv_id(b->m); SPV_OP(b->f, SpvOpSelect, t, r, c, x, y); return r; }
// vec3 helpers
static SpvId vadd(B* b, SpvId x, SpvId y) { return op2(b, SpvOpFAdd, b->tv3, x, y); }
static SpvId vsub(B* b, SpvId x, SpvId y) { return op2(b, SpvOpFSub, b->tv3, x, y); }
static SpvId vmul(B* b, SpvId x, SpvId y) { return op2(b, SpvOpFMul, b->tv3, x, y); }
static SpvId vdiv(B* b, SpvId x, SpvId y) { return op2(b, SpvOpFDiv, b->tv3, x, y); }
static SpvId vscale(B* b, SpvId v, SpvId s) { return op2(b, 142 /*OpVectorTimesScalar*/, b->tv3, v, s); }
static SpvId vmin(B* b, SpvId x, SpvId y) { return ext2(b, b->tv3, GLSL_FMin, x, y); }
static SpvId vmax(B* b, SpvId x, SpvId y) { return ext2(b, b->tv3, GLSL_FMax, x, y); }
static SpvId splat(B* b, SpvId s) { SpvId r = spv_id(b->m); SPV_OP(b->f, SpvOpCompositeConstruct, b->tv3, r, s, s, s); return r; }
static SpvId ext(B* b, SpvId t, SpvId v, uint32_t i) { SpvId r = spv_id(b->m); SPV_OP(b->f, SpvOpCompositeExtract, t, r, v, i); return r; }
static SpvId v4add(B* b, SpvId x, SpvId y) { return op2(b, SpvOpFAdd, b->tv4, x, y); }
static SpvId v4scale(B* b, SpvId v, SpvId s) { return op2(b, 142 /*OpVectorTimesScalar*/, b->tv4, v, s); }
static SpvId vec3(B* b, SpvId x, SpvId y, SpvId z) { SpvId r = spv_id(b->m); SPV_OP(b->f, SpvOpCompositeConstruct, b->tv3, r, x, y, z); return r; }

// common module setup: types, the bindings, push constants, the invocation id, and main's
// prologue up to the bounds check. Returns the output pixel (ix, iy as int) inside the "in range"
// block; fsr_end closes it.
typedef struct {
    Spv m;
    B b;
    SpvId fn, v_in, v_out, v_smp, v_pc, v_gid, t_img_in, t_img_out, t_smp, lbl_body, lbl_merge;
    SpvId con[3];  // the three push-constant vec4s, loaded
    SpvId ox, oy;  // output pixel, int
    SpvId in_w1, in_h1;  // input size - 1, int
    int with_sampler, ten_bit;
} Mod;

static void fsr_begin(Mod* d, int with_sampler, int ten_bit) {
    Spv* m = &d->m;
    spv_init(m);
    d->with_sampler = with_sampler;
    d->ten_bit = ten_bit;
    B* b = &d->b;
    b->m = m;
    b->f = &m->funcs;
    b->tf = spv_float(m, 32);
    b->tv2 = spv_vec(m, b->tf, 2);
    b->tv3 = spv_vec(m, b->tf, 3);
    b->tv4 = spv_vec(m, b->tf, 4);
    b->ti = spv_int(m, 32);
    b->tiv2 = spv_vec(m, b->ti, 2);
    b->tu = spv_uint(m, 32);
    b->tuv3 = spv_vec(m, b->tu, 3);
    b->tb = spv_bool(m);
    SpvId t_void = spv_void(m);
    // images: OpTypeImage sampled type, dim 2D(1), depth 0, arrayed 0, ms 0, sampled 1/2, format
    d->t_img_in = spv_type(m, SpvOpTypeImage, (uint32_t[]){b->tf, 1, 0, 0, 0, 1, 0 /*Unknown*/}, 7);
    d->t_img_out = spv_type(m, SpvOpTypeImage, (uint32_t[]){b->tf, 1, 0, 0, 0, 2, ten_bit ? 11 /*Rgb10A2*/ : 4 /*Rgba8*/}, 7);
    d->v_in = spv_id(m);
    d->v_out = spv_id(m);
    SPV_OP(&m->globals, SpvOpVariable, spv_ptr(m, SpvStorageUniformConstant, d->t_img_in), d->v_in, SpvStorageUniformConstant);
    SPV_OP(&m->globals, SpvOpVariable, spv_ptr(m, SpvStorageUniformConstant, d->t_img_out), d->v_out, SpvStorageUniformConstant);
    SPV_OP(&m->decos, SpvOpDecorate, d->v_in, SpvDecorationDescriptorSet, 0);
    SPV_OP(&m->decos, SpvOpDecorate, d->v_in, SpvDecorationBinding, 0);
    SPV_OP(&m->decos, SpvOpDecorate, d->v_out, SpvDecorationDescriptorSet, 0);
    SPV_OP(&m->decos, SpvOpDecorate, d->v_out, SpvDecorationBinding, 1);
    SPV_OP(&m->decos, SpvOpDecorate, d->v_out, 25 /*NonReadable*/);
    if (with_sampler) {
        d->t_smp = spv_id(m);
        SPV_OP(&m->globals, SpvOpTypeSampler, d->t_smp);
        d->v_smp = spv_id(m);
        SPV_OP(&m->globals, SpvOpVariable, spv_ptr(m, SpvStorageUniformConstant, d->t_smp), d->v_smp, SpvStorageUniformConstant);
        SPV_OP(&m->decos, SpvOpDecorate, d->v_smp, SpvDecorationDescriptorSet, 0);
        SPV_OP(&m->decos, SpvOpDecorate, d->v_smp, SpvDecorationBinding, 2);
    }
    // push constants: struct { vec4 c0, c1, c2; }
    SpvId t_pc = spv_id(m);
    SPV_OP(&m->globals, SpvOpTypeStruct, t_pc, b->tv4, b->tv4, b->tv4);
    SPV_OP(&m->decos, SpvOpDecorate, t_pc, SpvDecorationBlock);
    for (int i = 0; i < 3; i++) SPV_OP(&m->decos, SpvOpMemberDecorate, t_pc, i, SpvDecorationOffset, i * 16);
    d->v_pc = spv_id(m);
    SPV_OP(&m->globals, SpvOpVariable, spv_ptr(m, SpvStoragePushConstant, t_pc), d->v_pc, SpvStoragePushConstant);
    d->v_gid = spv_id(m);
    SPV_OP(&m->globals, SpvOpVariable, spv_ptr(m, SpvStorageInput, b->tuv3), d->v_gid, SpvStorageInput);
    SPV_OP(&m->decos, SpvOpDecorate, d->v_gid, SpvDecorationBuiltIn, 28 /*GlobalInvocationId*/);

    d->fn = spv_id(m);
    SpvWords* f = b->f;
    SPV_OP(f, SpvOpFunction, t_void, d->fn, 0, spv_func_type0(m, t_void));
    SPV_OP(f, SpvOpLabel, spv_id(m));
    for (int i = 0; i < 3; i++) {
        SpvId p = spv_id(m);
        SPV_OP(f, SpvOpAccessChain, spv_ptr(m, SpvStoragePushConstant, b->tv4), p, d->v_pc, spv_const_i32(m, i));
        d->con[i] = op1(b, SpvOpLoad, b->tv4, p);
    }
    SpvId gid = op1(b, SpvOpLoad, b->tuv3, d->v_gid);
    SpvId gx = ext(b, b->tu, gid, 0), gy = ext(b, b->tu, gid, 1);
    d->ox = op1(b, SpvOpBitcast, b->ti, gx);
    d->oy = op1(b, SpvOpBitcast, b->ti, gy);
    // con[2] = (in_w, in_h, out_w, out_h)
    SpvId ow = op1(b, SpvOpConvertFToS, b->ti, ext(b, b->tf, d->con[2], 2));
    SpvId oh = op1(b, SpvOpConvertFToS, b->ti, ext(b, b->tf, d->con[2], 3));
    SpvId iw = op1(b, SpvOpConvertFToS, b->ti, ext(b, b->tf, d->con[2], 0));
    SpvId ih = op1(b, SpvOpConvertFToS, b->ti, ext(b, b->tf, d->con[2], 1));
    d->in_w1 = op2(b, SpvOpISub, b->ti, iw, spv_const_i32(m, 1));
    d->in_h1 = op2(b, SpvOpISub, b->ti, ih, spv_const_i32(m, 1));
    SpvId inx = op2(b, SpvOpULessThan, b->tb, gx, op1(b, SpvOpBitcast, b->tu, ow));
    SpvId iny = op2(b, SpvOpULessThan, b->tb, gy, op1(b, SpvOpBitcast, b->tu, oh));
    SpvId in = op2(b, SpvOpLogicalAnd, b->tb, inx, iny);
    d->lbl_body = spv_id(m);
    d->lbl_merge = spv_id(m);
    SPV_OP(f, SpvOpSelectionMerge, d->lbl_merge, 0);
    SPV_OP(f, SpvOpBranchConditional, in, d->lbl_body, d->lbl_merge);
    SPV_OP(f, SpvOpLabel, d->lbl_body);
}

// the input pixel (x + dx, y + dy), clamped to the image, as rgb
static SpvId fetch(Mod* d, SpvId img, SpvId x, SpvId y, int dx, int dy) {
    B* b = &d->b;
    Spv* m = &d->m;
    if (dx) x = op2(b, SpvOpIAdd, b->ti, x, spv_const_i32(m, dx));
    if (dy) y = op2(b, SpvOpIAdd, b->ti, y, spv_const_i32(m, dy));
    x = ext3(b, b->ti, GLSL_SClamp, x, spv_const_i32(m, 0), d->in_w1);
    y = ext3(b, b->ti, GLSL_SClamp, y, spv_const_i32(m, 0), d->in_h1);
    SpvId xy = op2(b, SpvOpCompositeConstruct, b->tiv2, x, y);
    SpvId r = spv_id(m);
    SPV_OP(b->f, SpvOpImageFetch, b->tv4, r, img, xy, 2 /*Lod*/, spv_const_i32(m, 0));
    SpvId rgb = spv_id(m);
    SPV_OP(b->f, SpvOpVectorShuffle, b->tv3, rgb, r, r, 0, 1, 2);
    return rgb;
}

static uint32_t* fsr_end(Mod* d, SpvId rgb, size_t* nwords) {
    B* b = &d->b;
    Spv* m = &d->m;
    SpvWords* f = b->f;
    SpvId px = spv_id(m);
    SPV_OP(f, SpvOpCompositeConstruct, b->tv4, px, ext(b, b->tf, rgb, 0), ext(b, b->tf, rgb, 1), ext(b, b->tf, rgb, 2), C(b, 1));
    SpvId out = op1(b, SpvOpLoad, d->t_img_out, d->v_out);
    SpvId xy = op2(b, SpvOpCompositeConstruct, b->tiv2, d->ox, d->oy);
    SPV_OP(f, 99 /*OpImageWrite*/, out, xy, px);
    SPV_OP(f, SpvOpBranch, d->lbl_merge);
    SPV_OP(f, SpvOpLabel, d->lbl_merge);
    spv_emit0(f, SpvOpReturn);
    spv_emit0(f, SpvOpFunctionEnd);
    SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityShader);
    if (d->ten_bit) SPV_OP(&m->caps, SpvOpCapability, 49 /*StorageImageExtendedFormats*/);
    SPV_OP(&m->memmodel, SpvOpMemoryModel, 0, 1);
    uint32_t iface[5] = {d->v_in, d->v_out, d->v_pc, d->v_gid, d->v_smp};
    uint32_t pre[2] = {5 /*GLCompute*/, d->fn};
    spv_string_op(&m->entries, SpvOpEntryPoint, pre, 2, "main", iface, d->with_sampler ? 5 : 4);
    SPV_OP(&m->modes, SpvOpExecutionMode, d->fn, 17 /*LocalSize*/, 8, 8, 1);
    uint32_t* w = spv_finish(m, nwords);
    spv_free(m);
    return w;
}

static SpvId gather(Mod* d, SpvId si, SpvId uv, uint32_t comp) {
    Spv* m = &d->m;
    SpvId r = spv_id(m);
    SPV_OP(d->b.f, SpvOpImageGather, d->b.tv4, r, si, uv, spv_const_u32(m, comp));
    return r;
}

static SpvId luma4(B* b, SpvId r, SpvId g, SpvId bl) {  // FSR's cheap luma on a 2x2 quad: 0.5 r + 0.5 b + g
    return v4add(b, v4scale(b, v4add(b, r, bl), C(b, 0.5f)), g);
}

static SpvId quad_rgb(B* b, SpvId qR, SpvId qG, SpvId qB, uint32_t idx) {
    return vec3(b, ext(b, b->tf, qR, idx), ext(b, b->tf, qG, idx), ext(b, b->tf, qB, idx));
}

// FsrEasuSetF: one bilinear quadrant's contribution to the direction and length
static void easu_set(B* b, SpvId* dirx, SpvId* diry, SpvId* len, SpvId w, SpvId lA, SpvId lB, SpvId lC, SpvId lD, SpvId lE) {
    SpvId dc = sub(b, lD, lC), cb = sub(b, lC, lB);
    SpvId lenX = rcp(b, fmax_(b, fmax_(b, fabs_(b, dc), fabs_(b, cb)), C(b, 1e-8f)));
    SpvId dX = sub(b, lD, lB);
    lenX = sat(b, mul(b, fabs_(b, dX), lenX));
    lenX = mul(b, lenX, lenX);
    *dirx = add(b, *dirx, mul(b, dX, w));
    *len = add(b, *len, mul(b, lenX, w));
    SpvId ec = sub(b, lE, lC), ca = sub(b, lC, lA);
    SpvId lenY = rcp(b, fmax_(b, fmax_(b, fabs_(b, ec), fabs_(b, ca)), C(b, 1e-8f)));
    SpvId dY = sub(b, lE, lA);
    lenY = sat(b, mul(b, fabs_(b, dY), lenY));
    lenY = mul(b, lenY, lenY);
    *diry = add(b, *diry, mul(b, dY, w));
    *len = add(b, *len, mul(b, lenY, w));
}

// FsrEasuTapF: one tap of the lanczos-like kernel, stretched along the edge direction
static void easu_tap(B* b, SpvId* aC, SpvId* aW, SpvId offx, SpvId offy, SpvId dirx, SpvId diry, SpvId len2x, SpvId len2y,
                     SpvId lob, SpvId clp, SpvId c) {
    SpvId vx = add(b, mul(b, offx, dirx), mul(b, offy, diry));
    SpvId vy = sub(b, mul(b, offy, dirx), mul(b, offx, diry));
    vx = mul(b, vx, len2x);
    vy = mul(b, vy, len2y);
    SpvId d2 = add(b, mul(b, vx, vx), mul(b, vy, vy));
    d2 = fmin_(b, d2, clp);
    SpvId wB = sub(b, mul(b, C(b, 2.0f / 5.0f), d2), C(b, 1));
    SpvId wA = sub(b, mul(b, lob, d2), C(b, 1));
    wB = mul(b, wB, wB);
    wA = mul(b, wA, wA);
    wB = sub(b, mul(b, C(b, 25.0f / 16.0f), wB), C(b, 25.0f / 16.0f - 1.0f));
    SpvId w = mul(b, wB, wA);
    *aC = vadd(b, *aC, vscale(b, c, w));
    *aW = add(b, *aW, w);
}

// EASU. con0 = (scale x, scale y, offset x, offset y): input position = output pixel * scale + offset
//       con1 = (1/in_w, 1/in_h, 0, 0)
uint32_t* fsr_easu_spirv(size_t* nwords, int ten_bit) {
    Mod d;
    memset(&d, 0, sizeof d);
    fsr_begin(&d, 1, ten_bit);
    B* b = &d.b;
    Spv* m = &d.m;
    SpvId img = op1(b, SpvOpLoad, d.t_img_in, d.v_in);
    SpvId smp = op1(b, SpvOpLoad, d.t_smp, d.v_smp);
    SpvId t_si = spv_type(m, SpvOpTypeSampledImage, (uint32_t[]){d.t_img_in}, 1);
    SpvId si = op2(b, SpvOpSampledImage, t_si, img, smp);
    SpvId fx = op1(b, SpvOpConvertSToF, b->tf, d.ox), fy = op1(b, SpvOpConvertSToF, b->tf, d.oy);
    SpvId ppx = add(b, mul(b, fx, ext(b, b->tf, d.con[0], 0)), ext(b, b->tf, d.con[0], 2));
    SpvId ppy = add(b, mul(b, fy, ext(b, b->tf, d.con[0], 1)), ext(b, b->tf, d.con[0], 3));
    SpvId fpx = ext1(b, b->tf, GLSLFloor, ppx), fpy = ext1(b, b->tf, GLSLFloor, ppy);
    ppx = sub(b, ppx, fpx);
    ppy = sub(b, ppy, fpy);
    // 12 taps via 4 2x2 textureGathers per channel (hardware CLAMP_TO_EDGE):
    //          b c      p0 = (fpx + 1, fpy + 0) * rcp -> .w=b(0,-1), .z=c(1,-1)
    //        e f g h    p1 = (fpx + 0, fpy + 1) * rcp -> .x=i(-1,1), .y=j(0,1), .z=f(0,0), .w=e(-1,0)
    //        i j k l    p2 = (fpx + 2, fpy + 1) * rcp -> .x=k(1,1),  .y=l(2,1), .z=h(2,0), .w=g(1,0)
    //          n o      p3 = (fpx + 1, fpy + 2) * rcp -> .x=n(0,2),  .y=o(1,2)
    SpvId rx = ext(b, b->tf, d.con[1], 0), ry = ext(b, b->tf, d.con[1], 1);
    SpvId u0 = mul(b, fpx, rx), u1 = mul(b, add(b, fpx, C(b, 1)), rx), u2 = mul(b, add(b, fpx, C(b, 2)), rx);
    SpvId v0 = mul(b, fpy, ry), v1 = mul(b, add(b, fpy, C(b, 1)), ry), v2 = mul(b, add(b, fpy, C(b, 2)), ry);
    SpvId p0 = op2(b, SpvOpCompositeConstruct, b->tv2, u1, v0);
    SpvId p1 = op2(b, SpvOpCompositeConstruct, b->tv2, u0, v1);
    SpvId p2 = op2(b, SpvOpCompositeConstruct, b->tv2, u2, v1);
    SpvId p3 = op2(b, SpvOpCompositeConstruct, b->tv2, u1, v2);
    SpvId q0R = gather(&d, si, p0, 0), q0G = gather(&d, si, p0, 1), q0B = gather(&d, si, p0, 2);
    SpvId q1R = gather(&d, si, p1, 0), q1G = gather(&d, si, p1, 1), q1B = gather(&d, si, p1, 2);
    SpvId q2R = gather(&d, si, p2, 0), q2G = gather(&d, si, p2, 1), q2B = gather(&d, si, p2, 2);
    SpvId q3R = gather(&d, si, p3, 0), q3G = gather(&d, si, p3, 1), q3B = gather(&d, si, p3, 2);
    SpvId q0L = luma4(b, q0R, q0G, q0B), q1L = luma4(b, q1R, q1G, q1B);
    SpvId q2L = luma4(b, q2R, q2G, q2B), q3L = luma4(b, q3R, q3G, q3B);
    SpvId bL = ext(b, b->tf, q0L, 3), cL = ext(b, b->tf, q0L, 2);
    SpvId iL = ext(b, b->tf, q1L, 0), jL = ext(b, b->tf, q1L, 1), fL = ext(b, b->tf, q1L, 2), eL = ext(b, b->tf, q1L, 3);
    SpvId kL = ext(b, b->tf, q2L, 0), lL = ext(b, b->tf, q2L, 1), hL = ext(b, b->tf, q2L, 2), gL = ext(b, b->tf, q2L, 3);
    SpvId nL = ext(b, b->tf, q3L, 0), oL = ext(b, b->tf, q3L, 1);
    SpvId cb = quad_rgb(b, q0R, q0G, q0B, 3), cc = quad_rgb(b, q0R, q0G, q0B, 2);
    SpvId ci = quad_rgb(b, q1R, q1G, q1B, 0), cj = quad_rgb(b, q1R, q1G, q1B, 1), cf = quad_rgb(b, q1R, q1G, q1B, 2), ce = quad_rgb(b, q1R, q1G, q1B, 3);
    SpvId ck = quad_rgb(b, q2R, q2G, q2B, 0), cl = quad_rgb(b, q2R, q2G, q2B, 1), ch = quad_rgb(b, q2R, q2G, q2B, 2), cg = quad_rgb(b, q2R, q2G, q2B, 3);
    SpvId cn = quad_rgb(b, q3R, q3G, q3B, 0), co = quad_rgb(b, q3R, q3G, q3B, 1);
    SpvId one = C(b, 1);
    SpvId nx = sub(b, one, ppx), ny = sub(b, one, ppy);
    SpvId dirx = C(b, 0), diry = C(b, 0), len = C(b, 0);
    easu_set(b, &dirx, &diry, &len, mul(b, nx, ny), bL, eL, fL, gL, jL);
    easu_set(b, &dirx, &diry, &len, mul(b, ppx, ny), cL, fL, gL, hL, kL);
    easu_set(b, &dirx, &diry, &len, mul(b, nx, ppy), fL, iL, jL, kL, nL);
    easu_set(b, &dirx, &diry, &len, mul(b, ppx, ppy), gL, jL, kL, lL, oL);
    // normalise the direction (a zero direction becomes (1, 0))
    SpvId dirR = add(b, mul(b, dirx, dirx), mul(b, diry, diry));
    SpvId zro = op2(b, SpvOpFOrdLessThan, b->tb, dirR, C(b, 1.0f / 32768.0f));
    dirR = ext1(b, b->tf, GLSLInverseSqrt, fmax_(b, dirR, C(b, 1.0f / 32768.0f)));
    dirR = sel(b, b->tf, zro, one, dirR);
    dirx = sel(b, b->tf, zro, one, dirx);
    dirx = mul(b, dirx, dirR);
    diry = mul(b, diry, dirR);
    len = mul(b, len, C(b, 0.5f));
    len = mul(b, len, len);
    SpvId stretch = fdiv(b, add(b, mul(b, dirx, dirx), mul(b, diry, diry)), fmax_(b, fabs_(b, dirx), fabs_(b, diry)));
    SpvId len2x = add(b, one, mul(b, sub(b, stretch, one), len));
    SpvId len2y = sub(b, one, mul(b, C(b, 0.5f), len));
    SpvId lob = add(b, C(b, 0.5f), mul(b, C(b, (1.0f / 4.0f - 0.04f) - 0.5f), len));
    SpvId clp = rcp(b, lob);
    // deringing limits: the 2x2 around the position
    SpvId mn = vmin(b, vmin(b, cf, cg), vmin(b, cj, ck));
    SpvId mx = vmax(b, vmax(b, cf, cg), vmax(b, cj, ck));
    SpvId aC = splat(b, C(b, 0)), aW = C(b, 0);
    struct { int dx, dy; SpvId c; } taps[12] = {{0, -1, cb}, {1, -1, cc}, {-1, 1, ci}, {0, 1, cj}, {0, 0, cf}, {-1, 0, ce},
                                                {1, 1, ck}, {2, 1, cl}, {2, 0, ch}, {1, 0, cg}, {1, 2, co}, {0, 2, cn}};
    for (int t = 0; t < 12; t++) {
        SpvId offx = sub(b, C(b, (float)taps[t].dx), ppx), offy = sub(b, C(b, (float)taps[t].dy), ppy);
        easu_tap(b, &aC, &aW, offx, offy, dirx, diry, len2x, len2y, lob, clp, taps[t].c);
    }
    SpvId pix = vdiv(b, aC, splat(b, aW));
    pix = vmin(b, mx, vmax(b, mn, pix));
    (void)m;
    return fsr_end(&d, pix, nwords);
}

// One static threshold per pixel, shared by RGB. Odd strides permute all
// 256 bins along either axis. The low byte permutes the columns, so a
// 256 x 256 tile visits every 16-bit midpoint exactly once. Dyadic steps
// keep the phase exact even near the far corner of a 4K display.
static SpvId display_dither(Mod* d, SpvId rgb) {
    B* b = &d->b;
    SpvId x = op1(b, SpvOpConvertSToF, b->tf, d->ox);
    SpvId y = op1(b, SpvOpConvertSToF, b->tf, d->oy);
    // Choose strides with low discrepancy in small square neighborhoods.
    SpvId dx = C(b, 143.0f / 256), dy = C(b, 81.0f / 256);
    SpvId bin = ext1(b, b->tf, GLSLFract, add(b, mul(b, x, dx), mul(b, y, dy)));
    SpvId fine = ext1(b, b->tf, GLSLFract, mul(b, x, dy));
    SpvId noise = add(b, bin, mul(b, add(b, fine, C(b, 0.5f / 256)), C(b, 1.0f / 256)));

    // Mix adjacent codes in proportion to their linear light. For sRGB
    // decode L, the upper share is (L(n+f)-L(n))/(L(n+1)-L(n)). Expand
    // about the interval midpoint to avoid three extra powers per channel:
    // f - f(1-f) L''/(2 L'). Below the sRGB knee L is linear.
    float max_code = d->ten_bit ? 1023.0f : 255.0f;
    SpvId codes = vscale(b, rgb, C(b, max_code));
    SpvId n = ext1(b, b->tv3, GLSLFloor, codes);
    SpvId f = vsub(b, codes, n), one = splat(b, C(b, 1));
    SpvId mid = vadd(b, n, splat(b, C(b, 0.5f + 0.055f * max_code)));
    SpvId weight = vscale(b, vmul(b, f, vsub(b, one, f)), C(b, (2.4f - 1) / 2));
    SpvId bool3 = spv_vec(b->m, b->tb, 3);
    SpvId linear = op2(b, SpvOpFOrdLessThan, bool3, n, splat(b, C(b, floorf(0.04045f * max_code))));
    SpvId share = sel(b, b->tv3, linear, f, vsub(b, f, vdiv(b, weight, mid)));
    SpvId up = op2(b, SpvOpFOrdGreaterThan, bool3, share, splat(b, noise));
    return vscale(b, sel(b, b->tv3, up, vadd(b, n, one), n), C(b, 1.0f / max_code));
}

// The display image holds sRGB codes. Apply the linear-light power curve
// across both brightening and darkening, then re-encode to sRGB and dither.
static SpvId display_gamma(Mod* d, SpvId rgb) {
    B* b = &d->b;
    SpvId power = ext(b, b->tf, d->con[0], 1);
    SpvId adjust = op2(b, SpvOpFOrdNotEqual, b->tb, power, C(b, 1));
    SpvId apply = spv_id(b->m), done = spv_id(b->m), result = spv_id(b->m);
    SPV_OP(b->f, SpvOpSelectionMerge, done, 0);
    SPV_OP(b->f, SpvOpBranchConditional, adjust, apply, done);
    SPV_OP(b->f, SpvOpLabel, apply);

    SpvId bool3 = spv_vec(b->m, b->tb, 3);
    SpvId a = splat(b, C(b, 1.055f)), bias = splat(b, C(b, 0.055f));
    SpvId in_low = op2(b, SpvOpFOrdLessThan, bool3, rgb, splat(b, C(b, 0.04045f)));
    SpvId base = sel(b, b->tv3, in_low, vscale(b, rgb, C(b, 1.0f / 12.92f)), vdiv(b, vadd(b, rgb, bias), a));
    SpvId decode = sel(b, b->tv3, in_low, splat(b, C(b, 1)), splat(b, C(b, 2.4f)));

    // Both cutoffs are expressed in input codes. Collapse the decode,
    // adjustment and encode powers into one pow per channel.
    SpvId cutoff = ext(b, b->tf, d->con[0], 2);
    SpvId out_low = op2(b, SpvOpFOrdLessThan, bool3, rgb, splat(b, cutoff));
    SpvId encode = sel(b, b->tv3, out_low, splat(b, power), splat(b, ext(b, b->tf, d->con[0], 3)));
    SpvId v = ext2(b, b->tv3, GLSL_Pow, base, vmul(b, decode, encode));
    // Anchor at white to keep 1.0 exact even at a zero dither threshold.
    SpvId one = splat(b, C(b, 1));
    SpvId high = vadd(b, one, vmul(b, a, vsub(b, v, one)));
    SpvId low = vscale(b, v, C(b, 12.92f));
    SpvId encoded = sel(b, b->tv3, out_low, low, high);
    SpvId corrected = display_dither(d, encoded);

    SPV_OP(b->f, SpvOpBranch, done);
    SPV_OP(b->f, SpvOpLabel, done);
    SPV_OP(b->f, SpvOpPhi, b->tv3, result, rgb, d->lbl_body, corrected, apply);
    return result;
}

// No FSR: read just the corresponding display texel. Scaling stays with the blit.
uint32_t* display_gamma_spirv(size_t* nwords, int ten_bit) {
    Mod d = {0};
    fsr_begin(&d, 0, ten_bit);
    SpvId img = op1(&d.b, SpvOpLoad, d.t_img_in, d.v_in);
    SpvId rgb = fetch(&d, img, d.ox, d.oy, 0, 0);
    return fsr_end(&d, display_gamma(&d, rgb), nwords);
}

// RCAS. con0.x = sharpness as a linear factor (exp2(-stops)); same size in and out
uint32_t* fsr_rcas_spirv(size_t* nwords, int ten_bit) {
    Mod d;
    memset(&d, 0, sizeof d);
    fsr_begin(&d, 0, ten_bit);
    B* b = &d.b;
    SpvId img = op1(b, SpvOpLoad, d.t_img_in, d.v_in);
    //    b
    //  d e f
    //    h
    SpvId cb = fetch(&d, img, d.ox, d.oy, 0, -1), cd = fetch(&d, img, d.ox, d.oy, -1, 0), ce = fetch(&d, img, d.ox, d.oy, 0, 0);
    SpvId cf = fetch(&d, img, d.ox, d.oy, 1, 0), ch = fetch(&d, img, d.ox, d.oy, 0, 1);
    SpvId mn4 = vmin(b, vmin(b, cb, cd), vmin(b, cf, ch));
    SpvId mx4 = vmax(b, vmax(b, cb, cd), vmax(b, cf, ch));
    // hitMin = min(mn4, e) / (4 mx4); hitMax = (1 - max(mx4, e)) / min(4 mn4 - 4, -1e-5)
    SpvId four = splat(b, C(b, 4)), onev = splat(b, C(b, 1));
    SpvId hitMin = vdiv(b, vmin(b, mn4, ce), vmul(b, four, vmax(b, mx4, splat(b, C(b, 1.0f / 65536.0f)))));
    SpvId hitMaxDen = vmin(b, vsub(b, vmul(b, four, mn4), four), splat(b, C(b, -1e-5f)));
    SpvId hitMax = vdiv(b, vsub(b, onev, vmax(b, mx4, ce)), hitMaxDen);
    SpvId negMin = op1(b, SpvOpFNegate, b->tv3, hitMin);
    SpvId lobeRGB = vmax(b, negMin, hitMax);
    SpvId lobe = fmax_(b, fmax_(b, ext(b, b->tf, lobeRGB, 0), ext(b, b->tf, lobeRGB, 1)), ext(b, b->tf, lobeRGB, 2));
    lobe = fmax_(b, C(b, -(0.25f - 1.0f / 16.0f)), fmin_(b, lobe, C(b, 0)));
    lobe = mul(b, lobe, ext(b, b->tf, d.con[0], 0));
    SpvId rcpL = rcp(b, add(b, mul(b, C(b, 4), lobe), C(b, 1)));
    SpvId sum = vadd(b, vadd(b, cb, cd), vadd(b, cf, ch));
    SpvId pix = vscale(b, vadd(b, vscale(b, sum, lobe), ce), rcpL);
    pix = vmin(b, onev, vmax(b, splat(b, C(b, 0)), pix));
    return fsr_end(&d, display_gamma(&d, pix), nwords);
}

// The push constants for a w x h -> W x H upscale (EASU) and for sharpening (RCAS)
void fsr_easu_consts(float c[12], uint32_t w, uint32_t h, uint32_t W, uint32_t H) {
    float sx = (float)w / (float)W, sy = (float)h / (float)H;
    c[0] = sx; c[1] = sy; c[2] = 0.5f * sx - 0.5f; c[3] = 0.5f * sy - 0.5f;
    c[4] = w ? 1.0f / (float)w : 0.0f; c[5] = h ? 1.0f / (float)h : 0.0f; c[6] = c[7] = 0;
    c[8] = (float)w; c[9] = (float)h; c[10] = (float)W; c[11] = (float)H;
}
void display_gamma_consts(float c[12], uint32_t w, uint32_t h, float gamma) {
    memset(c, 0, 12 * sizeof(float));
    // The exponent is the one shadPS4's post_process.frag applies (GPL-2.0-or-later).
    c[1] = 2.4f / (3.4f - gamma);
    c[3] = c[1] / 2.4f;
    // c[2]: the input code whose adjusted light is sRGB's linear/power split.
    float split = powf(0.0031308f, 1.0f / c[1]);
    c[2] = split <= 0.0031308f ? 12.92f * split : 1.055f * powf(split, 1.0f / 2.4f) - 0.055f;
    c[8] = c[10] = (float)w;
    c[9] = c[11] = (float)h;
}
void fsr_rcas_consts(float c[12], uint32_t W, uint32_t H, float sharp_stops, float gamma) {
    display_gamma_consts(c, W, H, gamma);
    c[0] = exp2f(-sharp_stops);
}

// ---- Minimal SPIR-V shaders for alpha-blended UI overlay rectangles (e.g. modal hover border) ----
// Push constant block (32 bytes): { vec4 rect (x0,y0,x1,y1 in NDC); vec4 color (r,g,b,a); }.
uint32_t* ui_rect_vs_spirv(size_t* nwords) {
    Spv m;
    spv_init(&m);
    SPV_OP(&m.caps, SpvOpCapability, 1);         // Shader
    SPV_OP(&m.memmodel, SpvOpMemoryModel, 0, 1); // Logical, GLSL450

    SpvId t_void = spv_void(&m), t_bool = spv_bool(&m);
    SpvId t_i32 = spv_int(&m, 32), t_f32 = spv_float(&m, 32);
    SpvId t_v4 = spv_vec(&m, t_f32, 4);

    SpvId pc_f[2] = {t_v4, t_v4};
    SpvId t_pc = spv_type(&m, SpvOpTypeStruct, pc_f, 2);
    SPV_OP(&m.decos, SpvOpDecorate, t_pc, 2);                // Block
    SPV_OP(&m.decos, SpvOpMemberDecorate, t_pc, 0, 35, 0);   // Offset 0
    SPV_OP(&m.decos, SpvOpMemberDecorate, t_pc, 1, 35, 16);  // Offset 16
    SpvId v_pc = spv_id(&m);
    SPV_OP(&m.globals, SpvOpVariable, spv_ptr(&m, 9, t_pc), v_pc, 9); // PushConstant

    SpvId v_vi = spv_id(&m);
    SPV_OP(&m.globals, SpvOpVariable, spv_ptr(&m, 1, t_i32), v_vi, 1); // Input
    SPV_OP(&m.decos, SpvOpDecorate, v_vi, 11, 42);                     // BuiltIn VertexIndex

    SpvId pv_f[1] = {t_v4};
    SpvId t_pv = spv_type(&m, SpvOpTypeStruct, pv_f, 1);
    SPV_OP(&m.decos, SpvOpDecorate, t_pv, 2);               // Block
    SPV_OP(&m.decos, SpvOpMemberDecorate, t_pv, 0, 11, 0);  // BuiltIn Position
    SpvId v_out = spv_id(&m);
    SPV_OP(&m.globals, SpvOpVariable, spv_ptr(&m, 3, t_pv), v_out, 3); // Output

    SpvId fn = spv_id(&m), lbl = spv_id(&m);
    uint32_t ep_pre[2] = {0, fn}, ep_post[3] = {v_pc, v_vi, v_out}; // ExecutionModel Vertex = 0
    spv_string_op(&m.entries, SpvOpEntryPoint, ep_pre, 2, "main", ep_post, 3);

    SPV_OP(&m.funcs, SpvOpFunction, t_void, fn, 0, spv_func_type0(&m, t_void));
    SPV_OP(&m.funcs, SpvOpLabel, lbl);

    SpvId vi = spv_id(&m);
    SPV_OP(&m.funcs, SpvOpLoad, t_i32, vi, v_vi);
    SpvId c0 = spv_const_i32(&m, 0), c1 = spv_const_i32(&m, 1), c2 = spv_const_i32(&m, 2);
    SpvId p_rect = spv_id(&m), rect = spv_id(&m);
    SPV_OP(&m.funcs, SpvOpAccessChain, spv_ptr(&m, 9, t_v4), p_rect, v_pc, c0);
    SPV_OP(&m.funcs, SpvOpLoad, t_v4, rect, p_rect);

    SpvId x0 = spv_id(&m), y0 = spv_id(&m), x1 = spv_id(&m), y1 = spv_id(&m);
    SPV_OP(&m.funcs, SpvOpCompositeExtract, t_f32, x0, rect, 0);
    SPV_OP(&m.funcs, SpvOpCompositeExtract, t_f32, y0, rect, 1);
    SPV_OP(&m.funcs, SpvOpCompositeExtract, t_f32, x1, rect, 2);
    SPV_OP(&m.funcs, SpvOpCompositeExtract, t_f32, y1, rect, 3);

    SpvId bit0 = spv_id(&m), bit1 = spv_id(&m), bx = spv_id(&m), by = spv_id(&m);
    SPV_OP(&m.funcs, SpvOpBitwiseAnd, t_i32, bit0, vi, c1);
    SPV_OP(&m.funcs, SpvOpBitwiseAnd, t_i32, bit1, vi, c2);
    SPV_OP(&m.funcs, SpvOpINotEqual, t_bool, bx, bit0, c0);
    SPV_OP(&m.funcs, SpvOpINotEqual, t_bool, by, bit1, c0);

    SpvId px = spv_id(&m), py = spv_id(&m), pos = spv_id(&m), p_pos = spv_id(&m);
    SPV_OP(&m.funcs, SpvOpSelect, t_f32, px, bx, x1, x0);
    SPV_OP(&m.funcs, SpvOpSelect, t_f32, py, by, y1, y0);
    SPV_OP(&m.funcs, SpvOpCompositeConstruct, t_v4, pos, px, py, spv_const_f32(&m, 0.0f), spv_const_f32(&m, 1.0f));
    SPV_OP(&m.funcs, SpvOpAccessChain, spv_ptr(&m, 3, t_v4), p_pos, v_out, c0);
    SPV_OP(&m.funcs, SpvOpStore, p_pos, pos);
    spv_emit0(&m.funcs, SpvOpReturn);
    spv_emit0(&m.funcs, SpvOpFunctionEnd);

    uint32_t* w = spv_finish(&m, nwords);
    spv_free(&m);
    return w;
}

uint32_t* ui_rect_fs_spirv(size_t* nwords) {
    Spv m;
    spv_init(&m);
    SPV_OP(&m.caps, SpvOpCapability, 1);         // Shader
    SPV_OP(&m.memmodel, SpvOpMemoryModel, 0, 1); // Logical, GLSL450

    SpvId t_void = spv_void(&m), t_f32 = spv_float(&m, 32);
    SpvId t_v4 = spv_vec(&m, t_f32, 4);

    SpvId pc_f[2] = {t_v4, t_v4};
    SpvId t_pc = spv_type(&m, SpvOpTypeStruct, pc_f, 2);
    SPV_OP(&m.decos, SpvOpDecorate, t_pc, 2);                // Block
    SPV_OP(&m.decos, SpvOpMemberDecorate, t_pc, 0, 35, 0);   // Offset 0
    SPV_OP(&m.decos, SpvOpMemberDecorate, t_pc, 1, 35, 16);  // Offset 16
    SpvId v_pc = spv_id(&m);
    SPV_OP(&m.globals, SpvOpVariable, spv_ptr(&m, 9, t_pc), v_pc, 9); // PushConstant

    SpvId v_col = spv_id(&m);
    SPV_OP(&m.globals, SpvOpVariable, spv_ptr(&m, 3, t_v4), v_col, 3); // Output
    SPV_OP(&m.decos, SpvOpDecorate, v_col, 30, 0);                     // Location 0

    SpvId fn = spv_id(&m), lbl = spv_id(&m);
    uint32_t ep_pre[2] = {4, fn}, ep_post[2] = {v_pc, v_col}; // ExecutionModel Fragment = 4
    spv_string_op(&m.entries, SpvOpEntryPoint, ep_pre, 2, "main", ep_post, 2);
    SPV_OP(&m.modes, SpvOpExecutionMode, fn, 7);        // OriginUpperLeft

    SPV_OP(&m.funcs, SpvOpFunction, t_void, fn, 0, spv_func_type0(&m, t_void));
    SPV_OP(&m.funcs, SpvOpLabel, lbl);

    SpvId p_col = spv_id(&m), col = spv_id(&m);
    SPV_OP(&m.funcs, SpvOpAccessChain, spv_ptr(&m, 9, t_v4), p_col, v_pc, spv_const_i32(&m, 1));
    SPV_OP(&m.funcs, SpvOpLoad, t_v4, col, p_col);
    SPV_OP(&m.funcs, SpvOpStore, v_col, col);
    spv_emit0(&m.funcs, SpvOpReturn);
    spv_emit0(&m.funcs, SpvOpFunctionEnd);

    uint32_t* w = spv_finish(&m, nwords);
    spv_free(&m);
    return w;
}
