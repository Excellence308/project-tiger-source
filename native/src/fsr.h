// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: FSR 1 (EASU upscale + RCAS sharpen) compute shaders, built as SPIR-V at run time.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "spirv.h"

uint32_t* fsr_easu_spirv(size_t* nwords, int ten_bit);  // caller frees
uint32_t* fsr_rcas_spirv(size_t* nwords, int ten_bit);
uint32_t* display_gamma_spirv(size_t* nwords, int ten_bit);
uint32_t* ui_rect_vs_spirv(size_t* nwords);             // alpha-blended NDC rect overlay VS
uint32_t* ui_rect_fs_spirv(size_t* nwords);             // alpha-blended NDC rect overlay FS
// 12 floats (3 vec4) of push constants
void fsr_easu_consts(float c[12], uint32_t w, uint32_t h, uint32_t W, uint32_t H);
void fsr_rcas_consts(float c[12], uint32_t W, uint32_t H, float sharp_stops, float gamma);
void display_gamma_consts(float c[12], uint32_t w, uint32_t h, float gamma);
