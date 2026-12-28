// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: GCN -> SPIR-V shader translator.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum { GCN_STAGE_VS, GCN_STAGE_PS, GCN_STAGE_CS };
// GcnShaderIn.vs_features: what the device can take from pos1..pos3; a missing one is left out, as before
enum { GCN_VS_CLIP = 1, GCN_VS_CULL = 2, GCN_VS_PSIZE = 4 };

// Where a descriptor (T#, S#, V#) comes from: user SGPR `user` directly (levels == 0), or a load
// chain: levels[0] is the byte offset from the pointer in user SGPRs [user, user+1], levels[1]
// the offset from the pointer found there, and so on.
typedef struct {
    int user;          // first user SGPR (0..15)
    int nlevels;       // 0: the descriptor is in user SGPRs
    uint32_t offs[3];  // byte offsets of each load
    uint32_t k[4];     // user == -1: a descriptor built from constants in the shader (an inline S#)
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
    uint32_t vs_out_cntl;       // PA_CL_VS_OUT_CNTL: what VS pos1..pos3 are
    uint32_t vs_features;       // GCN_VS_*
    uint32_t cs_size[3];        // CS: COMPUTE_NUM_THREAD_X/Y/Z
    uint32_t cs_rsrc2;          // CS: COMPUTE_PGM_RSRC2 (user SGPRs, group ids, thread ids, LDS size)
    GcnDescFn desc;             // may be NULL: defaults (2D float textures, 32-bit float buffers)
    void* desc_ctx;
    int live;                   // for a draw or dispatch now: a texture desc() cannot answer for stays 2D, 1D and 3D are not guessed
    int image_binding_base;     // descriptor set 0 binding of the first image (default 0)
    int sampler_binding_base;   // ... of the first sampler (default 0 = GCN_MAX_RES)
    int flatten;                // scalar loads through user-data pointers read a per-draw copy (see GcnFlat)
    int direct_vsharp;          // V# descriptors with bit 47 (w1 & 0x8000) set hold direct 47-bit Vulkan device addresses
    int dynamic_vbuf_fmt;       // decode V# word 3 (dfmt/nfmt/dsel) dynamically in SPIR-V for buffer_load_format_*
    uint32_t col_format;        // PS: SPI_SHADER_COL_FORMAT (4 bits per MRT): how compressed exports pack
    int dual_src;               // PS: dual source blending: MRT1's export is the second colour of MRT0
    int no_min_lod;             // the device lacks shaderResourceMinLod: the _cl (LOD clamp) samples are gaps
} GcnShaderIn;

// The draw blends MRT0 with the pixel shader's second colour (CB_BLEND0_CONTROL has a SRC1 factor, 15..18), and MRT0
// is the only colour target (common GPUs allow no more with such a blend). ctx: the context registers.
static inline int gcn_dual_src(const uint32_t* ctx) {
    uint32_t b = ctx[0x1E0], mask = ctx[0x08E];
    if (!(b & (1u << 30)) || !(mask & 0xf)) return 0;
    for (int i = 1; i < 8; i++)  // another target: written, with a format and an address
        if (((mask >> (4 * i)) & 0xf) && ((ctx[0x318 + i * 0xf + 4] >> 2) & 0x1f) && ctx[0x318 + i * 0xf]) return 0;
    int nshift = b & (1u << 29) ? 4 : 2;  // colour source and destination; alpha's own with SEPARATE_ALPHA_BLEND
    for (int i = 0; i < nshift; i++) {
        uint32_t f = (b >> (8 * i)) & 0x1f;
        if (f >= 15 && f <= 18) return 1;
    }
    return 0;
}
// The pipeline's side of it: the shader, translated with that choice, must also export MRT1 (GcnShaderOut.outputs).
// Without the export there is no second colour, and the blend reads the first.
static inline int gcn_blend_second(const uint32_t* ctx, uint32_t ps_outputs) { return (ps_outputs & 2) && gcn_dual_src(ctx); }

// A sampler descriptor (S#), without the depth compare part.
typedef struct {
    uint64_t key;                // every field below, as used: what Vulkan ignores is left out
    uint32_t wrap[3], border;    // SQ_TEX_CLAMP, SQ_TEX_BORDER_COLOR
    int mag_linear, min_linear, mip_linear;
    float min_lod, max_lod, lod_bias, aniso;  // aniso: the ratio, 1 when neither filter is anisotropic
} GcnSampler;
#define GCN_SAMPLER_SHAPE 0x3fffull  // the key's wrap modes, filters and border colour

static inline GcnSampler gcn_sampler(const uint32_t s[4]) {
    uint32_t mag = (s[2] >> 20) & 3, min = (s[2] >> 22) & 3, mip = (s[2] >> 26) & 3, ratio = (s[0] >> 9) & 7;
    GcnSampler r = {.wrap = {s[0] & 7, (s[0] >> 3) & 7, (s[0] >> 6) & 7}, .border = s[3] >> 30,
                    .mag_linear = mag & 1, .min_linear = min & 1, .mip_linear = mip == 2, .aniso = 1};
    // only the clamp-to-border modes (6, 7) read a border colour; 3 (from a table) is read as transparent, like 0
    if ((r.wrap[0] < 6 && r.wrap[1] < 6 && r.wrap[2] < 6) || r.border == 3) r.border = 0;
    ratio = mag >= 2 || min >= 2 ? (ratio > 4 ? 4 : ratio) : 0;
    r.aniso = (float)(1u << ratio);
    r.lod_bias = (float)((int32_t)((s[2] & 0x3fff) ^ 0x2000) - 0x2000) / 256.0f;  // signed 6.8
    r.min_lod = (float)(s[1] & 0xfff) / 256.0f;                                    // unsigned 4.8
    r.max_lod = (float)((s[1] >> 12) & 0xfff) / 256.0f;
    if (!mip) {  // no mip filter: the base level only, with both of the other filters still in use
        r.min_lod = 0;
        r.max_lod = 0.25f;
    } else if (r.max_lod < r.min_lod) r.max_lod = r.min_lod;
    r.key = (s[0] & 0x1ff) | (uint64_t)r.mag_linear << 9 | (uint64_t)r.min_linear << 10 | (uint64_t)r.mip_linear << 11 |
            (uint64_t)r.border << 12 | (uint64_t)ratio << 14 | (uint64_t)(r.min_lod * 256) << 17 |
            (uint64_t)(r.max_lod * 256) << 29 | (uint64_t)(s[2] & 0x3fff) << 41;
    return r;
}

#define GCN_MAX_RES 32
typedef struct {
    int binding;     // descriptor set 0 binding
    GcnRef ref;
    uint32_t type;   // images: T# type field (8 1D, 9 2D, 10 3D, 11 cube, 12 1D array, 13 2D array)
    int is_int;      // images: integer sampled type (1 UINT, 2 SINT)
    int is_storage;  // images: written by image_store (compute only)
    int strict;      // images: compared, or a cube loaded from: skip the draw rather than read stale guest memory
} GcnResource;

// The V# format a buffer_load_format_* was translated for: the shader cache keys a variant by it.
#define GCN_MAX_VBUF_FMTS 32
typedef struct {
    GcnRef ref;
    uint32_t fmt;    // V# word 3 bits [18:0]: dsel[0..3], nfmt, dfmt
} GcnVbufFmt;
uint32_t gcn_vbuf_format(const uint32_t d[4]);  // NULL for an unresolved V#
#define GCN_MAX_STORES 8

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
    GcnVbufFmt vbuf_fmts[GCN_MAX_VBUF_FMTS];  // shortcut: further buffers' formats are not keyed
    int nvbuf_fmts;
    GcnRef stores[GCN_MAX_STORES];  // CS: the V#s it writes through
    int nstores;
    uint32_t outputs;       // VS: param locations written; PS: MRTs written
    int writes_depth;
    int kills;              // PS: it can discard pixels
    GcnFlat flat[GCN_MAX_FLAT];
    int nflat;
    uint32_t flat_dwords;
    uint16_t flat_vsharp[GCN_MAX_FLAT_VSHARP];  // block dwords that start a buffer descriptor (V#)
    int nflat_vsharp;
    uint16_t user_vsharp_mask;  // bit k (0..12): user[k..k+3] is directly used as a buffer descriptor (V#)
    int unflat_loads;       // scalar loads still read from game memory (address not known)
    int unsupported;        // instructions that were not translated
    char unsupported_list[512];
    char dropped_list[512];  // left out of a shader that still draws
    char error[256];
} GcnShaderOut;

// Push constants every translated shader expects:
//   offset 0:  uint64 mem_table   device address of uint64[GCN_MEM_PAGES], one per 16 KiB page
//                                 of guest address space: device address of guest address g =
//                                 g + mem_table[(g >> 14) & (GCN_MEM_PAGES - 1)]
//   offset 8:  uint32 vs_user[16] the vertex shader's user SGPRs
//   offset 72: uint32 ps_user[16] the pixel shader's user SGPRs
//   offset 136: uint64 vs_flat   device address of the vertex shader's flattened loads
//   offset 144: uint64 ps_flat   ... the pixel shader's
#define GCN_PUSH_SIZE 152
#define GCN_PUSH_VS_FLAT 136
#define GCN_PUSH_PS_FLAT 144
#define GCN_PUSH_VS_USER 8
#define GCN_MEM_PAGE_SHIFT 14
#define GCN_MEM_PAGES (1u << 21)
#define GCN_PUSH_PS_USER 72

// Adds name to a space separated list unless it is there as a whole word. 1: added.
static inline int gcn_list_add(char* list, size_t cap, const char* name) {
    size_t n = strlen(name), l = strlen(list);
    for (const char* p = list; (p = strstr(p, name)); p += n)
        if ((p == list || p[-1] == ' ') && (!p[n] || p[n] == ' ')) return 0;
    if (l + n + 2 > cap) return 0;
    if (l) list[l++] = ' ';
    memcpy(list + l, name, n + 1);
    return 1;
}

int gcn_translate(const GcnShaderIn* in, GcnShaderOut* out);
void gcn_translate_free(GcnShaderOut* out);
