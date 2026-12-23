// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: GCN -> SPIR-V shader translator.
#pragma once
#include <stddef.h>
#include <stdint.h>

enum { GCN_STAGE_VS, GCN_STAGE_PS, GCN_STAGE_CS };
enum { GCN_CASCADE_NONE, GCN_CASCADE_FIT, GCN_CASCADE_PCF };

// Where a descriptor (T#, S#, V#) comes from: user SGPR `user` directly (levels == 0), or a load
// chain: levels[0] is the byte offset from the pointer in user SGPRs [user, user+1], levels[1]
// the offset from the pointer found there, and so on.
typedef struct {
    int user;          // first user SGPR (0..15), or -1 for an inline sampler
    union {
        struct {
            int nlevels;       // 0: the descriptor is in user SGPRs
            uint32_t offs[3];  // byte offsets of each load
        };
        uint32_t sampler[4];   // preserve the size of the hot descriptor and flattening records
    };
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
    uint32_t ps_col_format;     // SPI_SHADER_COL_FORMAT: one export format nibble per MRT
    uint32_t ps_input_cntl[32]; // SPI_PS_INPUT_CNTL_n: which VS parameter feeds PS attribute n
    uint32_t vs_out_cntl;       // PA_CL_VS_OUT_CNTL: VS pos1..pos3 mapping (ClipDistance, PointSize, Layer)
    uint32_t cs_local_size[3];  // CS: COMPUTE_NUM_THREAD_X/Y/Z (0 defaults to 1)
    uint32_t cs_pgm_rsrc2;      // CS: COMPUTE_PGM_RSRC2 (user SGPRs, TGID enables, TIDIG_COMP_CNT, LDS)
    uint32_t cs_lds_dwords;     // CS: optional explicit LDS size in dwords (0 derives from cs_pgm_rsrc2)
    GcnDescFn desc;             // may be NULL: defaults (2D float textures, 32-bit float buffers)
    void* desc_ctx;
    int image_binding_base;     // descriptor set 0 binding of the first image (default 0)
    int sampler_binding_base;   // ... of the first sampler (default 0 = GCN_MAX_RES)
    int flatten;                // scalar loads through user-data pointers read a per-draw copy (see GcnFlat)
    int direct_flat;            // vs_flat/ps_flat push constants hold direct 64-bit Vulkan device addresses (skip mem_xlate)
    int direct_vsharp;          // V# descriptors with bit 47 (w1 & 0x8000) set hold direct 47-bit Vulkan device addresses
    int promote_1d_to_2d;       // emit Dim2D/Dim2D_Array for GCN 1D/1D_ARRAY (type 8/12) images
    int cascade;                // mask of allowed GCN_CASCADE_* specializations in the extended push layout
    int cascade_override;       // 1: enable Destiny 1 shadow cascade bytecode matching & SPIR-V rewrite
    int dual_src;               // PS: dual-source blending (MRT1 -> Location 0, Index 1)
    int no_subgroup;            // 1: disable GroupNonUniform subgroup ballot/shuffle ops
    int crop_uv;                // emit dynamically uniform per-slot 2D UV crop via push constants (GCN_PUSH_CROP_SIZE)
} GcnShaderIn;

#define GCN_MAX_RES 32
typedef struct {
    int binding;        // descriptor set 0 binding
    GcnRef ref;
    uint32_t type;      // images: T# type field (8 1D, 9 2D, 10 3D, 11 cube, 12 1D array, 13 2D array)
    int is_int;         // images: 0 float, 1 UINT, 2 SINT
    uint8_t load_only;  // images: 1 if only accessed via image_load* (0 if any sample/gather/lod/store touches it)
    uint8_t is_cmp;     // samplers: 1 if used by image_sample_c* / image_gather4_c* (compareEnable=VK_TRUE)
    uint8_t is_storage; // images: 1 if accessed as a storage image (image_store*, OpTypeImage Sampled=2)
} GcnResource;

// Runtime V# format/swizzle specialization record for buffer_load_format_* / buffer_store_format_*.
// Each distinct V# reference whose format was baked into SPIR-V is recorded so the shader cache
// can key variants by (dfmt, nfmt, dsel[0..3]).
#define GCN_MAX_VBUF_FMTS 32
typedef struct {
    GcnRef ref;
    uint32_t fmt;       // V# word 3 bits [18:0]: dsel[0..3] (0..11), nfmt (12..14), dfmt (15..18)
} GcnVbufFmt;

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
    GcnVbufFmt vbuf_fmts[GCN_MAX_VBUF_FMTS];
    int nvbuf_fmts;
    uint32_t outputs;       // VS: param locations written; PS: MRTs written
    int writes_depth;
    GcnFlat flat[GCN_MAX_FLAT];
    int nflat;
    uint32_t flat_dwords;
    uint16_t flat_vsharp[GCN_MAX_FLAT_VSHARP];  // block dwords that start a buffer descriptor (V#)
    int nflat_vsharp;
    uint16_t raw_user_mask;     // bit k (0..15): emitted SPIR-V may read initial push.user[k]
    uint16_t user_vsharp_mask;  // bit k (0..12): user[k..k+3] is directly used as a buffer descriptor (V#)
    union { uint8_t emits_kill; uint8_t kills; }; // PS: 1 if emitted SPIR-V contains SpvOpKill (disables Early-Z)
    uint8_t is_structured;      // 1 if structured CFG (or straight-line) was used, 0 if OpSwitch fallback
    uint8_t has_loops;          // 1 if shader contains at least one loop
    uint16_t nblocks;           // number of CFG basic blocks
    uint16_t n_mul_legacy;      // number of non-elided mul_legacy ops emitted
    uint16_t n_exec_sel;        // number of cur_exec_dyn masked OpSelect writes emitted
    uint8_t cascade;            // GCN_CASCADE_* recognized during translation
    uint16_t n_mimg;            // number of image sample/load ops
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
//   offset 136: uint64 vs_flat     guest address (or direct BDA if direct_flat=1) of VS flattened loads
//   offset 144: uint64 ps_flat     ... the pixel shader's
//   When crop_uv=1 or a cascade specialization is emitted (GCN_PUSH_CROP_SIZE = 168):
//   offset 152: uint32 crop_mask   bit i (0..15) = VS image i cropped; bit 16+i = PS image i cropped
//   offset 156: float cascade      fit subdivisions or nominal PCF footprint, zero for stock
//   offset 160: uint64 crop_bda    direct Vulkan device address of float crop_params[32][8] (32 B/slot):
//                                  {scale_x, scale_y, min_u, min_v, max_u, max_v, 0, 0}
#define GCN_PUSH_SIZE 152
#define GCN_PUSH_VS_FLAT 136
#define GCN_PUSH_PS_FLAT 144
#define GCN_PUSH_CROP_MASK 152
#define GCN_PUSH_CROP_BDA 160
#define GCN_PUSH_CROP_SIZE 168
#define GCN_PUSH_VS_USER 8
#define GCN_MEM_PAGE_SHIFT 14
#define GCN_MEM_PAGES (1u << 21)
#define GCN_PUSH_PS_USER 72

// Split at the first possible descriptor access. The translation borrows in and out
// until finish (which consumes it) or discard. The caller may attach the descriptor
// callback after begin and before finish. A NULL result means preparation failed.
typedef struct GcnTranslation GcnTranslation;
GcnTranslation* gcn_translate_begin(const GcnShaderIn* in, GcnShaderOut* out);
// Buffer format queries have no corresponding resource in GcnShaderOut.
// Callers can validate indirect image queries separately after emission.
int gcn_translate_may_query_indirect(const GcnTranslation* t, int include_images);
typedef struct { uint32_t type, is_int; } GcnImageFormat;
GcnImageFormat gcn_image_format(const uint32_t d[8]);  // NULL for an unresolved T#
uint32_t gcn_vbuf_format(const uint32_t d[4]);         // NULL for an unresolved V#
int gcn_translate_finish(GcnTranslation* t);
void gcn_translate_discard(GcnTranslation* t);

int gcn_translate(const GcnShaderIn* in, GcnShaderOut* out);
void gcn_translate_free(GcnShaderOut* out);

#ifdef __linux__
// Renderer only. Start once, then save on the serialized status/exit thread.
typedef struct { unsigned hits, disk_hits, misses, learned_bytes, rejected; } GcnCacheStats;
void gcn_translation_cache_start(void);
int gcn_translation_cache_summary(GcnCacheStats* stats);
#endif
