// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: load-time GCN shader and TFX technique pre-compiler (Destiny 1 PS4 build 56578).
//
// Hooks verified build 56578 package/builtin VS & PS post-patch sites, Tiger tag post-load,
// and core technique table population. Snapshots bytecode, fetch shaders, exact PS input
// linkage (via Sony Gnm::generatePsShaderUsageTable replica), and static T# descriptors on
// the guest thread, then translates GCN -> SPIR-V on background worker threads and hands
// finished SPIR-V to draw.c for GPL stage-library precompilation.
//
// Opt out with D1_NO_LOAD_PRECOMP=1.
#pragma once
#include <stddef.h>
#include <stdlib.h>
#include "d1.h"
#include "gcn_translate.h"

// Provided by draw.c:
// - d1_draw_gpl_ready(): non-zero once Vulkan device/pipeline cache and GPL state are ready.
// - d1_draw_precomp_spirv(): consumes a malloc-allocated SPIR-V stage binary (takes ownership).
extern int d1_draw_gpl_ready(void);
extern void d1_draw_precomp_spirv(int stage, u32* spirv, size_t words);
extern void d1_draw_precomp_spirv_lo(int stage, u32* spirv, size_t words);

// Boot-time entry point (call before d1_detour_seal()):
// Byte-pins all build 56578 seams all-or-nothing, installs detours (rolling back cleanly on
// any partial failure), and spawns background "d1 precomp" translator threads. Returns 1 if
// active, 0 if disabled or signature mismatch.
int d1_precomp_boot(void);

// Safe to call once the 416-entry core technique table (eboot+0x2707f50) is populated.
// Also invoked automatically from the 0x821bc1 hook.
void d1_precomp_scan_core_techniques(void);

// Logs a one-line summary of precompilation queue and translation statistics.
void d1_precomp_stats(void);

// ---- Pure helpers & test seams (used by precomp_test.c) ----

#define D1_PRECOMP_MAX_IMM_SLOTS 32
#define D1_PRECOMP_MAX_RES_TABLES 4
#define D1_PRECOMP_MAX_STATIC_TEX 32

typedef struct {
    u8 api_slot;
    u8 start_reg;   // < 16: direct user SGPR; >= 16: EUD dword (start_reg - 16)
    u8 reg_count;   // 0 = 4 dwords (V#/S#), 1 = 8 dwords (T#)
} D1PrecompImmSlot;

typedef struct {
    u8 chunk;       // api_slot (chunk of 128 resources)
    u8 in_eud;      // 0: user SGPR `reg`; 1: EUD byte offset `eud_off`
    u8 reg;
    u32 eud_off;
} D1PrecompResTable;

typedef struct {
    int eud_reg;    // user SGPR holding EUD pointer (0..14), or -1 if none
    u32 n_imm;
    D1PrecompImmSlot imm[D1_PRECOMP_MAX_IMM_SLOTS];
    u32 n_res_tbl;
    D1PrecompResTable res_tbl[D1_PRECOMP_MAX_RES_TABLES];
} D1PrecompSlotMap;

typedef struct {
    u32 slot;       // API texture slot
    u32 tsharp[8];  // 8-dword GCN T# descriptor (Gnm::Texture)
} D1PrecompStaticTex;

typedef struct {
    u64 vs_queued;
    u64 ps_paired;
    u64 ps_fallback;
    u64 tech_seen;
    u64 core_tech;
    u64 builtin_tbl;
    u64 dedup;
    u64 dropped;
    u64 invalid;
    u64 inv_vs_hdr;
    u64 inv_vs_code;
    u64 inv_vs_fetch;
    u64 inv_ps_hdr;
    u64 inv_ps_code;
    u64 inv_tech;
    u64 pend_evict;
    u64 xlat_ok;
    u64 xlat_gaps;
    u64 xlat_fail;
    u64 xlat_us;
    u32 tech_class_id;
} D1PrecompStats;

// D1_LOAD_PRECOMP=1: off unless asked for.
static inline int d1_precomp_wanted(void) {
    const char* on = getenv("D1_LOAD_PRECOMP");
    return on && *on && strcmp(on, "0") != 0;
}

// Bit-exact replica of build 56578 0xf82f30 (Gnm::generatePsShaderUsageTable).
// Fills out_cntl[0..min(n_ps,32)-1] and zeroes out_cntl[min(n_ps,32)..31].
void d1_precomp_gen_ps_usage_table(u32 out_cntl[32], const u16* vs_exports, u32 n_vs,
                                   const u16* ps_inputs, u32 n_ps);

// Identity fallback SPI_PS_INPUT_CNTL when no VS pairing is available: preserves per-input
// default value, flat-shade, and custom-semantic bits from PixelInputSemantic[i].
void d1_precomp_gen_identity_cntl(u32 out_cntl[32], const u16* ps_inputs, u32 n_ps);

// Parses Gnmx::InputUsageSlot[n_slots] (4 bytes each: usageType, apiSlot, startReg, regCount).
void d1_precomp_parse_usage_slots(const u8* slots, u32 n_slots, D1PrecompSlotMap* out);

// GcnDescFn-compatible static T# lookup using parsed InputUsageSlot table and static T# snapshot.
// Returns 0 and writes 8 dwords to `out` on hit, or -1 to fall back to translator defaults.
int d1_precomp_desc_lookup(const D1PrecompSlotMap* map, const D1PrecompStaticTex* tex, u32 n_tex,
                           const GcnRef* ref, int dwords, u32 out[8]);

// Guest event entry points and lifecycle helpers (for offline unit tests).
void d1_precomp_set_guest_base(u64 eboot_base, u32 defer_ms);
int d1_precomp_start_workers(int n_threads);
void d1_precomp_on_vs(u64 vs_res_va);
void d1_precomp_on_ps(u64 ps_hdr_va, int is_builtin);
void d1_precomp_on_technique(u64 tech_va);
void d1_precomp_on_builtin_table(u64 tbl_va);
void d1_precomp_drain(void);
void d1_precomp_shutdown(void);
void d1_precomp_get_stats(D1PrecompStats* out);
void d1_precomp_reset_for_test(void);
