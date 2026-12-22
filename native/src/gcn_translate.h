// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: GCN -> SPIR-V shader translator.
#pragma once
#include <stddef.h>
#include <stdint.h>

enum { GCN_STAGE_VS, GCN_STAGE_PS };

// Where a descriptor (T#, S#, V#) comes from: user SGPR `user` directly (levels == 0), or a load
// chain: levels[0] is the byte offset from the pointer in user SGPRs [user, user+1], levels[1]
// the offset from the pointer found there, and so on.
typedef struct {
    int user;          // first user SGPR (0..15)
    int nlevels;       // 0: the descriptor is in user SGPRs
    uint32_t offs[3];  // byte offsets of each load
} GcnRef;

// Specialization inputs the translator needs about a descriptor (its type and formats). The
// renderer answers from the descriptor's current value; translations are cached by the answers.
typedef int (*GcnDescFn)(void* ctx, const GcnRef* ref, int dwords, uint32_t out[8]);

typedef struct {
    int stage;
    const uint32_t* code;
    size_t code_dwords;
    const uint32_t* fetch;      // VS: the fetch shader, or NULL
    size_t fetch_dwords;
    uint32_t ps_input_ena, ps_input_addr;
    uint32_t ps_input_cntl[32]; // SPI_PS_INPUT_CNTL_n: which VS parameter feeds PS attribute n
    GcnDescFn desc;             // may be NULL: defaults (2D float textures, 32-bit float buffers)
    void* desc_ctx;
    int image_binding_base;     // descriptor set 0 binding of the first image (default 0)
    int sampler_binding_base;   // ... of the first sampler (default 0 = GCN_MAX_RES)
    int flatten;                // scalar loads through user-data pointers read a per-draw copy (see GcnFlat)
    int direct_flat;            // vs_flat/ps_flat push constants hold direct 64-bit Vulkan device addresses (skip mem_xlate)
} GcnShaderIn;

#define GCN_MAX_RES 32
typedef struct {
    int binding;     // descriptor set 0 binding
    GcnRef ref;
    uint32_t type;   // images: T# type field (8 1D, 9 2D, 10 3D, 11 cube, 12 1D array, 13 2D array)
    int is_int;      // images: integer sampled type
} GcnResource;

// Flattening (as shadPS4 does): a scalar load whose address is known from user data (a load
// chain with constant offsets) reads its dwords from a per-draw block the renderer fills on the
// CPU when the draw is recorded, instead of from game memory when the GPU runs. Each entry is
// `dwords` dwords from `ref` (ref.offs[nlevels-1] is the byte offset of the first), placed at
// dword `at` of the stage's block, whose guest address is in push constants.
#define GCN_MAX_FLAT 96
#define GCN_MAX_FLAT_VSHARP 64
typedef struct {
    GcnRef ref;
    uint16_t dwords, at;
} GcnFlat;

typedef struct {
    uint32_t* spirv;
    size_t spirv_words;
    GcnResource images[GCN_MAX_RES], samplers[GCN_MAX_RES];
    int nimages, nsamplers;
    uint32_t outputs;       // VS: param locations written; PS: MRTs written
    int writes_depth;
    GcnFlat flat[GCN_MAX_FLAT];
    int nflat;
    uint32_t flat_dwords;
    uint16_t flat_vsharp[GCN_MAX_FLAT_VSHARP];  // block dwords that start a buffer descriptor (V#)
    int nflat_vsharp;
    int unflat_loads;       // scalar loads still read from game memory (address not known)
    int unsupported;        // instructions that were not translated
    char unsupported_list[512];
    char error[256];
} GcnShaderOut;

// Push constants every translated shader expects:
//   offset 0:  uint64 mem_table   device address of uint64[GCN_MEM_PAGES], one per 16 KiB page
//                                 of guest address space: device address of guest address g =
//                                 g + mem_table[(g >> 14) & (GCN_MEM_PAGES - 1)]
//   offset 8:  uint32 vs_user[16] the vertex shader's user SGPRs
//   offset 72: uint32 ps_user[16] the pixel shader's user SGPRs
//   offset 136: uint64 vs_flat   guest address (or direct BDA if direct_flat=1) of VS flattened loads
//   offset 144: uint64 ps_flat   ... the pixel shader's
#define GCN_PUSH_SIZE 152
#define GCN_PUSH_VS_FLAT 136
#define GCN_PUSH_PS_FLAT 144
#define GCN_PUSH_VS_USER 8
#define GCN_MEM_PAGE_SHIFT 14
#define GCN_MEM_PAGES (1u << 21)
#define GCN_PUSH_PS_USER 72

int gcn_translate(const GcnShaderIn* in, GcnShaderOut* out);
void gcn_translate_free(GcnShaderOut* out);
