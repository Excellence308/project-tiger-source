// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: load-time GCN shader and TFX technique pre-compiler (Destiny 1 PS4 build 56578).
#define _GNU_SOURCE
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

#include "d1.h"
#include "d1precomp.h"
#include "gcn.h"
#include "gcn_translate.h"
#include "render_int.h"

extern int d1vk_min_lod(void);
extern int d1vk_vs_features(void);
extern void d1_draw_precomp_spirv_lo(int stage, u32* spirv, size_t words) __attribute__((weak));

// ---- Build 56578 guest constants (verified directly against build 56578 eboot.bin) ----
enum {
    EB_DEFAULT              = 0x400000,

    // Verified non-RIP hook sites (no internal branch targets inside any displaced span):
    VA_PKG_VS_DONE          = 0x7d4955, // pop rbx; pop r14; pop rbp; ret (al==1 -> rbx=s_vs_shader_resource*)
    VA_BUILTIN_VS_DONE      = 0x7e5104, // add rsp, 0x38; pop rbx (rax!=0 -> rax=s_vs_shader_resource*)
    VA_PKG_PS_DONE          = 0x7d4c09, // pop rbx; pop r14; pop rbp; ret (al==1 -> rbx=Gnmx::PsShader*)
    VA_BUILTIN_PS_DONE      = 0x7e51ef, // add rsp, 0x28; pop rbx (rax!=0 -> rax=Gnmx::PsShader*)
    VA_BUILTIN_TABLE_DONE   = 0x7e4fb6, // add rsp, 0xd8 (r13 -> *r13 = builtin shader table +0x20..+0x78)
    VA_TAG_POSTLOAD         = 0x0d2660, // push rbp; mov rbp, rsp; push r15 (esi=event, rcx=entry*, r8d=tid, r9=data*)
    VA_CORE_TECH_DONE       = 0x821bc1, // pop rbx; pop r14; pop rbp; ret (dl==1 -> 0x2707f50[416] ready)

    // Verified globals:
    VA_TAG_TABLE_PTR        = 0x1a238a0, // void*** -> *ptr -> table[bucket * 0x40]
    VA_CORE_TECH_READY      = 0x2707ed1, // u8 flag set to 1 by 0x821ad0
    VA_CORE_TECH_TABLE      = 0x2707f50, // u32[416] (0x680 bytes) core technique tag IDs
    CORE_TECH_COUNT         = 416,

    // s_vs_shader_resource offsets:
    VSRES_FETCH_PTR         = 0x08,      // void* fetch_shader_ptr (NULL if flags == 2)
    VSRES_FLAGS             = 0x10,      // u32 (2 = no fetch shader)
    VSRES_VS_HDR            = 0x14,      // embedded Gnmx::VsShader
    VS_HDR_MIN_SIZE         = 0x28,
    VSRES_MIN_SIZE          = VSRES_VS_HDR + VS_HDR_MIN_SIZE,

    // Gnmx::VsShader offsets (relative to vs_hdr):
    VS_NUM_USAGE            = 0x03,      // u8 m_numInputUsageSlots
    VS_PGM_LO               = 0x08,      // u32 SPI_SHADER_PGM_LO_VS
    VS_PGM_HI               = 0x0c,      // u32 SPI_SHADER_PGM_HI_VS
    VS_OUT_CNTL             = 0x20,      // u32 PA_CL_VS_OUT_CNTL
    VS_NUM_IN_SEM           = 0x24,      // u8 m_numInputSemantics
    VS_NUM_EXP_SEM          = 0x25,      // u8 m_numExportSemantics
    VS_USAGE_SLOTS          = 0x28,      // InputUsageSlot[nUsage], InputSem[nIn], ExportSem[nExp]

    // Gnmx::PsShader offsets:
    PS_NUM_USAGE            = 0x03,      // u8 m_numInputUsageSlots
    PS_PGM_LO               = 0x08,      // u32 SPI_SHADER_PGM_LO_PS
    PS_PGM_HI               = 0x0c,      // u32 SPI_SHADER_PGM_HI_PS
    PS_COL_FORMAT           = 0x1c,      // u32 SPI_SHADER_COL_FORMAT
    PS_INPUT_ENA            = 0x20,      // u32 SPI_PS_INPUT_ENA
    PS_INPUT_ADDR           = 0x24,      // u32 SPI_PS_INPUT_ADDR
    PS_IN_CONTROL           = 0x28,      // u32 SPI_PS_IN_CONTROL
    PS_NUM_IN_SEM           = 0x38,      // u8 m_numInputSemantics
    PS_USAGE_SLOTS          = 0x3c,      // InputUsageSlot[nUsage], PixelInputSemantic[nIn]
    PS_HDR_MIN_SIZE         = 0x3c,

    // s_tfx_technique offsets (verified against 0x82b490, 0x82b850, 0x82b8a0, 0x82be10, 0x82d020, 0x82d070):
    TECH_KIND               = 0x08,      // s8 (1 = VS+PS, 2 = VS-only)
    TECH_VS_TAG             = 0x28,      // u32 vs_tag_id
    TECH_VS_STAGE           = 0x38,      // s_tfx_shader_stage
    TECH_PS_TAG             = 0x2a8,     // u32 ps_tag_id
    TECH_PS_STAGE           = 0x2b8,     // s_tfx_shader_stage (+0x00 count, +0x08 rel_off)
    TECH_MIN_SIZE           = 0x2c8,

    // Gnmx::InputUsageSlot::m_usageType (verified against CUE jump table at 0xf8d570):
    GNMX_USAGE_IMM_RES      = 0x00,      // kShaderInputUsageImmResource (T# or V# in SGPR or EUD)
    GNMX_USAGE_PTR_RES_TBL  = 0x13,      // kShaderInputUsagePtrResourceTable (32 B/slot)
    GNMX_USAGE_PTR_EUD      = 0x1b,      // kShaderInputUsagePtrExtendedUserData

    // d1_detour register indices (trampoline.h):
    REG_R13                 = 3,
    REG_R9                  = 7,
    REG_R8                  = 8,
    REG_RSI                 = 10,
    REG_RBX                 = 12,
    REG_RDX                 = 13,
    REG_RCX                 = 14,
    REG_RAX                 = 15,

    // Bounds & table sizes:
    PRECOMP_MAX_CODE_DW     = 65536,     // matches render.c SHADER_MAX_DWORDS
    PRECOMP_MAX_FETCH_DW    = 4096,
    PRECOMP_MAX_USAGE_SLOTS = 64,
    PRECOMP_MAX_VS_EXP      = 64,
    PRECOMP_VS_OUT_BITS     = 0x00e1ffffu, // matches render.c VS_OUT_BITS

    JOB_Q_CAP               = 8192,
    DEDUP_CAP               = 1u << 16,  // 65536 open-addressed slots
    DEDUP_LIMIT             = (DEDUP_CAP * 3u) / 4u,
    CODE_SEEN_CAP           = 1u << 14,  // 16384 unique (stage, code) primary slots
    CODE_SEEN_LIMIT         = (CODE_SEEN_CAP * 3u) / 4u,
    PEND_TECH_CAP           = 4096,
    PEND_VS_CAP             = 1024,
    DEFER_PS_CAP            = 256,
    MAX_WORKERS             = 4,
};

typedef struct {
    int stage;
    u32* code;
    u32 code_dwords;
    u32* fetch;
    u32 fetch_dwords;
    u32 vs_out_cntl;
    u32 ps_input_ena;
    u32 ps_input_addr;
    u32 ps_col_format;
    u32 ps_n_interp;
    u32 ps_input_cntl[32];
    D1PrecompSlotMap slots;
    D1PrecompStaticTex static_tex[D1_PRECOMP_MAX_STATIC_TEX];
    u32 n_static_tex;
    u64 hash;
    u64 code_hash;
    u8 is_primary; // 1 for first-seen (stage, code) bytecode, 0 for secondary linkage/tex permutations
    u64 ps_hdr_va; // non-zero only for deferred standalone PS jobs
    u64 due_ns;    // monotonic release time for deferred standalone PS jobs
} PrecompJob;

typedef struct {
    u64 ps_hdr_va;
    u64 pair_hash;
    u32 ps_input_cntl[32];
    D1PrecompStaticTex static_tex[D1_PRECOMP_MAX_STATIC_TEX];
    u32 n_static_tex;
    u64 seq;
} PendTech;

typedef struct {
    u64 vs_res_va;
    u64 pair_hash;
    D1PrecompStaticTex static_tex[D1_PRECOMP_MAX_STATIC_TEX];
    u32 n_static_tex;
    u64 seq;
} PendVsTech;

static u64 g_eboot_base = EB_DEFAULT;
static u64 g_defer_ns = 50ull * 1000000ull; // 50 ms grace window for technique pairing

static pthread_once_t g_init_once = PTHREAD_ONCE_INIT;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cond;
static pthread_cond_t g_drain_cond;

static PrecompJob* g_q[JOB_Q_CAP];
static u32 g_q_head, g_q_tail, g_q_count;
static u32 g_in_flight;

static PrecompJob* g_defer[DEFER_PS_CAP];
static u32 g_defer_count;

static PendTech g_pend[PEND_TECH_CAP];
static u64 g_pend_seq;

static PendVsTech g_pend_vs[PEND_VS_CAP];
static u64 g_pend_vs_seq;

static u64 g_dedup[DEDUP_CAP];
static u32 g_dedup_count;
static u64 g_code_seen[CODE_SEEN_CAP];
static u32 g_code_seen_count;

static pthread_t g_workers[MAX_WORKERS];
static int g_n_workers;
static _Atomic int g_active;
static _Atomic int g_stop;
static _Atomic u32 g_tech_class_id;

static _Atomic u64 g_st_vs_queued;
static _Atomic u64 g_st_ps_paired;
static _Atomic u64 g_st_ps_fallback;
static _Atomic u64 g_st_tech_seen;
static _Atomic u64 g_st_core_tech;
static _Atomic u64 g_st_builtin_tbl;
static _Atomic u64 g_st_dedup;
static _Atomic u64 g_st_dropped;
static _Atomic u64 g_st_invalid;
static _Atomic u64 g_st_inv_vs_hdr;
static _Atomic u64 g_st_inv_vs_code;
static _Atomic u64 g_st_inv_vs_fetch;
static _Atomic u64 g_st_inv_ps_hdr;
static _Atomic u64 g_st_inv_ps_code;
static _Atomic u64 g_st_inv_tech;
static _Atomic u64 g_st_pend_evict;
static _Atomic u64 g_st_xlat_ok;
static _Atomic u64 g_st_xlat_gaps;
static _Atomic u64 g_st_xlat_fail;
static _Atomic u64 g_st_xlat_us;

static void init_sync_and_names(void) {
    pthread_condattr_t attr;
    pthread_condattr_init(&attr);
    pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
    pthread_cond_init(&g_cond, &attr);
    pthread_cond_init(&g_drain_cond, &attr);
    pthread_condattr_destroy(&attr);
    // Prime gcn.c's VOPC opcode name table before any concurrent gcn_translate() calls.
    for (unsigned op = 0; op < 256; op++) (void)gcn_op_name(GCN_VOPC, op);
}

static inline u64 mono_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (u64)ts.tv_sec * 1000000000ull + (u64)ts.tv_nsec;
}

static inline int precomp_mem_ok(u64 addr, u64 len) {
    if (!addr || !len) return 0;
    u64 end = addr + len;
    if (end < addr) return 0;
    if (d1_mem_valid(addr, len)) return 1;
    Module* m = d1_module_by_addr(addr);
    return m && end <= m->base + m->size;
}

static inline int read_guest(u64 addr, void* dst, size_t len) {
    if (!precomp_mem_ok(addr, len)) return 0;
    memcpy(dst, (const void*)(uintptr_t)addr, len);
    return 1;
}

static void job_free(PrecompJob* j) {
    if (!j) return;
    free(j->code);
    free(j->fetch);
    free(j);
}

// Extracts the texture type and integer class that affect gcn_translate() SPIR-V output.
static inline u64 precomp_tsharp_sig(u32 slot, const u32 tsharp[8]) {
    u32 type = tsharp[3] >> 28;
    if (type < 8u) type = 9u;
    u32 nfmt = (tsharp[1] >> 26) & 0xfu;
    u32 is_int = (nfmt == 4u) ? 1u : (nfmt == 5u) ? 2u : 0u;
    return ((u64)slot << 16) | ((u64)type << 4) | (u64)is_int;
}

// ---- Exact build 56578 replicas ----

void d1_precomp_gen_ps_usage_table(u32 out_cntl[32], const u16* vs_exports, u32 n_vs,
                                   const u16* ps_inputs, u32 n_ps) {
    memset(out_cntl, 0, 32u * sizeof(u32));
    if (!ps_inputs || !n_ps) return;
    if (n_ps > 32u) n_ps = 32u;
    if (!vs_exports) n_vs = 0;
    if (n_vs > PRECOMP_MAX_VS_EXP) n_vs = PRECOMP_MAX_VS_EXP;

    // Bit-exact replica of 0xf82f30..0xf82fd3 (Gnm::generatePsShaderUsageTable).
    for (u32 i = 0; i < n_ps; i++) {
        u16 p = ps_inputs[i];
        u8 ps_sem = (u8)(p & 0xffu);
        u32 offset = 0x20u; // unmatched semantic -> default value
        for (u32 j = 0; j < n_vs; j++) {
            if ((u8)(vs_exports[j] & 0xffu) == ps_sem) {
                offset = (u8)(vs_exports[j] >> 8);
                break;
            }
        }
        u32 val = ((((u32)p >> 7) & 0x1e0u) | offset) & 0x3fu;
        val |= (((u32)p >> 8) & 0x3u) << 8;
        val |= ((((u32)p >> 10) | ((u32)p >> 12)) & 1u) << 10;
        out_cntl[i] = val;
    }
}

void d1_precomp_gen_identity_cntl(u32 out_cntl[32], const u16* ps_inputs, u32 n_ps) {
    memset(out_cntl, 0, 32u * sizeof(u32));
    if (!ps_inputs || !n_ps) return;
    if (n_ps > 32u) n_ps = 32u;
    for (u32 i = 0; i < n_ps; i++) {
        u16 p = ps_inputs[i];
        u32 val = ((((u32)p >> 7) & 0x1e0u) | i) & 0x3fu;
        val |= (((u32)p >> 8) & 0x3u) << 8;
        val |= ((((u32)p >> 10) | ((u32)p >> 12)) & 1u) << 10;
        out_cntl[i] = val;
    }
}

void d1_precomp_parse_usage_slots(const u8* slots, u32 n_slots, D1PrecompSlotMap* out) {
    memset(out, 0, sizeof *out);
    out->eud_reg = -1;
    if (!slots || !n_slots) return;
    if (n_slots > PRECOMP_MAX_USAGE_SLOTS) n_slots = PRECOMP_MAX_USAGE_SLOTS;

    // Pass 1: find EUD user SGPR (usageType == 0x1b, kShaderInputUsagePtrExtendedUserData).
    for (u32 i = 0; i < n_slots; i++) {
        u8 utype = slots[i * 4 + 0];
        u8 sreg = slots[i * 4 + 2];
        if (utype == GNMX_USAGE_PTR_EUD && sreg < 16u) {
            out->eud_reg = (int)sreg;
            break;
        }
    }

    // Pass 2: record ImmResource (0x00) and PtrResourceTable (0x13) entries.
    for (u32 i = 0; i < n_slots; i++) {
        u8 utype = slots[i * 4 + 0];
        u8 api = slots[i * 4 + 1];
        u8 sreg = slots[i * 4 + 2];
        u8 rcnt = slots[i * 4 + 3] & 1u;
        if (utype == GNMX_USAGE_IMM_RES) {
            if (out->n_imm < D1_PRECOMP_MAX_IMM_SLOTS) {
                out->imm[out->n_imm++] = (D1PrecompImmSlot){
                    .api_slot = api, .start_reg = sreg, .reg_count = rcnt,
                };
            }
        } else if (utype == GNMX_USAGE_PTR_RES_TBL) {
            if (out->n_res_tbl < D1_PRECOMP_MAX_RES_TABLES) {
                if (sreg < 16u) {
                    out->res_tbl[out->n_res_tbl++] = (D1PrecompResTable){
                        .chunk = api, .in_eud = 0, .reg = sreg, .eud_off = 0,
                    };
                } else if (out->eud_reg >= 0) {
                    out->res_tbl[out->n_res_tbl++] = (D1PrecompResTable){
                        .chunk = api, .in_eud = 1, .reg = 0, .eud_off = (u32)(sreg - 16u) * 4u,
                    };
                }
            }
        }
    }
}

int d1_precomp_desc_lookup(const D1PrecompSlotMap* map, const D1PrecompStaticTex* tex, u32 n_tex,
                           const GcnRef* ref, int dwords, u32 out[8]) {
    if (!map || !tex || !n_tex || !ref || dwords != 8 || ref->user < 0) return -1;

    int found_slot = -1;
    if (ref->nlevels == 0) {
        // Direct user SGPR immediate 8-dword T# (reg_count == 1).
        for (u32 i = 0; i < map->n_imm; i++) {
            if (map->imm[i].reg_count == 1u && map->imm[i].start_reg < 16u &&
                (int)map->imm[i].start_reg == ref->user) {
                found_slot = (int)map->imm[i].api_slot;
                break;
            }
        }
    } else if (ref->nlevels == 1) {
        // Either an EUD immediate 8-dword T# or a direct ResourceTable pointer load (32 B/slot).
        if (map->eud_reg >= 0 && ref->user == map->eud_reg) {
            for (u32 i = 0; i < map->n_imm; i++) {
                if (map->imm[i].reg_count == 1u && map->imm[i].start_reg >= 16u &&
                    (u32)(map->imm[i].start_reg - 16u) * 4u == ref->offs[0]) {
                    found_slot = (int)map->imm[i].api_slot;
                    break;
                }
            }
        }
        if (found_slot < 0 && (ref->offs[0] & 31u) == 0u) {
            for (u32 i = 0; i < map->n_res_tbl; i++) {
                if (!map->res_tbl[i].in_eud && (int)map->res_tbl[i].reg == ref->user) {
                    found_slot = (int)map->res_tbl[i].chunk * 128 + (int)(ref->offs[0] >> 5);
                    break;
                }
            }
        }
    } else if (ref->nlevels == 2) {
        // EUD-indirect ResourceTable pointer load (32 B/slot).
        if (map->eud_reg >= 0 && ref->user == map->eud_reg && (ref->offs[1] & 31u) == 0u) {
            for (u32 i = 0; i < map->n_res_tbl; i++) {
                if (map->res_tbl[i].in_eud && map->res_tbl[i].eud_off == ref->offs[0]) {
                    found_slot = (int)map->res_tbl[i].chunk * 128 + (int)(ref->offs[1] >> 5);
                    break;
                }
            }
        }
    }

    if (found_slot < 0) return -1;
    for (u32 i = 0; i < n_tex; i++) {
        if (tex[i].slot == (u32)found_slot && (tex[i].tsharp[3] >> 28) >= 8u) {
            memcpy(out, tex[i].tsharp, 32);
            return 0;
        }
    }
    return -1;
}

static int precomp_job_desc_fn(void* ctx, const GcnRef* ref, int dwords, uint32_t out[8]) {
    const PrecompJob* j = (const PrecompJob*)ctx;
    return d1_precomp_desc_lookup(&j->slots, j->static_tex, j->n_static_tex, ref, dwords, out);
}

// ---- Guest memory & Tiger tag helpers ----

// Exact build 56578 tag lookup via *(void***)(eboot + 0x1a238a0), validating every pointer.
static u64 resolve_tag_entry(u32 tag_id, u64* entry_va_out) {
    if (entry_va_out) *entry_va_out = 0;
    if (tag_id == 0xffffffffu) return 0;

    u64 p0 = 0, table = 0;
    if (!read_guest(g_eboot_base + VA_TAG_TABLE_PTR, &p0, 8) || !p0) return 0;
    if (!read_guest(p0, &table, 8) || !table) return 0;

    // Signed arithmetic right shift by 13 without UB:
    u32 pkg_u = (tag_id >> 13) | ((tag_id & 0x80000000u) ? 0xfff80000u : 0u);
    u32 mask = (pkg_u >> 18) | 0x3ffu;
    u32 bucket = pkg_u & mask;

    u8 slot_buf[0x40];
    if (!read_guest(table + (u64)bucket * 0x40ull, slot_buf, sizeof slot_buf)) return 0;

    u64 entries = 0;
    u32 stride = 0;
    s32 off_mask_i32 = 0;
    memcpy(&entries, slot_buf + 0x10, 8);
    memcpy(&stride, slot_buf + 0x30, 4);
    memcpy(&off_mask_i32, slot_buf + 0x34, 4);
    if (!entries || !stride || stride > 0x10000u) return 0;

    u64 byte_off = (u64)((u32)((tag_id & 0x1fffu) * stride));
    u64 entry_va = entries + byte_off;
    if (entry_va < entries) return 0;

    u64 raw_off = 0;
    if (!read_guest(entry_va + 0x08, &raw_off, 8)) return 0;
    if (entry_va_out) *entry_va_out = entry_va;

    u64 rel = raw_off & (u64)(s64)off_mask_i32;
    u64 data_va = entry_va - rel;
    if (!data_va || data_va == entry_va) return 0;
    return data_va;
}

// Measures GCN shader bytecode length in dwords using gcn_decode() until s_endpgm (or s_setpc_b64 for fetch).
static u32 measure_code_dwords(u64 addr, int is_fetch) {
    if (!addr || (addr & 3ull)) return 0;
    u32 limit = is_fetch ? PRECOMP_MAX_FETCH_DW : PRECOMP_MAX_CODE_DW;
    u32 i = 0;
    while (i < limit) {
        u32 buf[4];
        size_t avail = 0;
        for (size_t k = 0; k < 4 && i + (u32)k < limit; k++) {
            if (!read_guest(addr + (u64)(i + (u32)k) * 4ull, &buf[k], 4)) break;
            avail++;
        }
        if (!avail) return 0;
        GcnInst ins;
        if (gcn_decode(buf, avail, &ins) != 0 || !ins.dwords) return 0;
        i += ins.dwords;
        if (!is_fetch && ins.enc == GCN_SOPP && ins.op == 1) return i;
        if (is_fetch && ins.enc == GCN_SOP1 && ins.op == 32) return i;
    }
    return 0;
}

static inline u64 decode_pgm_va(u32 lo, u32 hi) {
    if (hi == 0xffffffffu || (!lo && !hi)) return 0;
    return ((u64)lo << 8) | ((u64)(hi & 0xffu) << 40);
}

// ---- Hashing, deduplication, queueing, and two-order technique pairing ----

static inline u64 fnv_u64(u64 h, u64 v) {
    return (h ^ v) * 0x100000001b3ull;
}

static u64 compute_job_hash(const PrecompJob* j) {
    u64 h = 0xcbf29ce484222325ull;
    h = fnv_u64(h, (u64)j->stage);
    h = fnv_u64(h, (u64)j->code_dwords);
    for (u32 i = 0; i < j->code_dwords; i++) h = fnv_u64(h, j->code[i]);
    if (j->stage == GCN_STAGE_VS) {
        h = fnv_u64(h, (u64)j->fetch_dwords);
        for (u32 i = 0; i < j->fetch_dwords; i++) h = fnv_u64(h, j->fetch[i]);
        h = fnv_u64(h, (u64)(j->vs_out_cntl & PRECOMP_VS_OUT_BITS));
    } else {
        h = fnv_u64(h, (u64)j->ps_input_ena);
        h = fnv_u64(h, (u64)j->ps_input_addr);
        h = fnv_u64(h, (u64)d1_colf_key(j->ps_col_format));
        for (int i = 0; i < 32; i++) h = fnv_u64(h, (u64)j->ps_input_cntl[i]);
    }
    // Mix static T# format signature (slot, type, is_int) so distinct cube/3D/array/int
    // variants never collide while identical 2D-float textures deduplicate cleanly.
    for (u32 i = 0; i < j->n_static_tex; i++)
        h = fnv_u64(h, precomp_tsharp_sig(j->static_tex[i].slot, j->static_tex[i].tsharp));
    h ^= h >> 33;
    return h ? h : 1ull; // 0 is empty sentinel in g_dedup[]
}

static int dedup_insert_locked(u64 h) {
    u32 idx = (u32)(h & (DEDUP_CAP - 1u));
    for (u32 step = 0; step < DEDUP_CAP; step++) {
        u32 slot = (idx + step) & (DEDUP_CAP - 1u);
        if (g_dedup[slot] == h) return 0; // already seen
        if (g_dedup[slot] == 0) {
            if (g_dedup_count < DEDUP_LIMIT) {
                g_dedup[slot] = h;
                g_dedup_count++;
            }
            return 1;
        }
    }
    return 1;
}

static u64 compute_code_hash(const PrecompJob* j) {
    u64 h = 0xcbf29ce484222325ull;
    h = fnv_u64(h, (u64)j->stage);
    h = fnv_u64(h, (u64)j->code_dwords);
    for (u32 i = 0; i < j->code_dwords; i++) h = fnv_u64(h, j->code[i]);
    h ^= h >> 33;
    return h ? h : 1ull;
}

static int code_seen_insert_locked(u64 h) {
    u32 idx = (u32)(h & (CODE_SEEN_CAP - 1u));
    for (u32 step = 0; step < CODE_SEEN_CAP; step++) {
        u32 slot = (idx + step) & (CODE_SEEN_CAP - 1u);
        if (g_code_seen[slot] == h) return 0; // secondary permutation of an already-seen bytecode
        if (g_code_seen[slot] == 0) {
            if (g_code_seen_count < CODE_SEEN_LIMIT) {
                g_code_seen[slot] = h;
                g_code_seen_count++;
            }
            return 1;
        }
    }
    return 1;
}

static int enqueue_job_locked(PrecompJob* j) {
    if (!dedup_insert_locked(j->hash)) {
        atomic_fetch_add_explicit(&g_st_dedup, 1, memory_order_relaxed);
        job_free(j);
        return 0;
    }
    if (g_q_count >= JOB_Q_CAP) {
        atomic_fetch_add_explicit(&g_st_dropped, 1, memory_order_relaxed);
        job_free(j);
        return 0;
    }
    j->code_hash = compute_code_hash(j);
    j->is_primary = (u8)code_seen_insert_locked(j->code_hash);
    g_q[g_q_tail] = j;
    g_q_tail = (g_q_tail + 1u) & (JOB_Q_CAP - 1u);
    g_q_count++;
    pthread_cond_signal(&g_cond);
    return 1;
}

static void cancel_deferred_ps_locked(u64 ps_hdr_va) {
    for (u32 i = 0; i < g_defer_count; ) {
        if (g_defer[i]->ps_hdr_va == ps_hdr_va) {
            job_free(g_defer[i]);
            g_defer[i] = g_defer[--g_defer_count];
            continue;
        }
        i++;
    }
}

static void defer_ps_locked(PrecompJob* j) {
    // Replace any older deferred entry for the same ps_hdr_va.
    for (u32 i = 0; i < g_defer_count; i++) {
        if (g_defer[i]->ps_hdr_va == j->ps_hdr_va) {
            job_free(g_defer[i]);
            g_defer[i] = j;
            pthread_cond_signal(&g_cond);
            return;
        }
    }
    if (g_defer_count >= DEFER_PS_CAP) {
        // Evict the oldest deferred PS directly into the main queue.
        u32 oldest = 0;
        for (u32 i = 1; i < g_defer_count; i++) {
            if (g_defer[i]->due_ns < g_defer[oldest]->due_ns) oldest = i;
        }
        PrecompJob* ev = g_defer[oldest];
        g_defer[oldest] = j;
        if (enqueue_job_locked(ev))
            atomic_fetch_add_explicit(&g_st_ps_fallback, 1, memory_order_relaxed);
        return;
    }
    g_defer[g_defer_count++] = j;
    pthread_cond_signal(&g_cond);
}

static u64 compute_pair_hash(u64 hdr_va, const u32* cntl, const D1PrecompStaticTex* tex, u32 n_tex) {
    u64 h = 0xcbf29ce484222325ull;
    h = fnv_u64(h, hdr_va);
    if (cntl) {
        for (int i = 0; i < 32; i++) h = fnv_u64(h, cntl[i]);
    }
    for (u32 i = 0; i < n_tex && tex; i++)
        h = fnv_u64(h, precomp_tsharp_sig(tex[i].slot, tex[i].tsharp));
    h ^= h >> 33;
    return h ? h : 1ull;
}

static void store_pending_tech_locked(u64 ps_hdr_va, const u32 cntl[32],
                                      const D1PrecompStaticTex* tex, u32 n_tex) {
    if (n_tex > D1_PRECOMP_MAX_STATIC_TEX) n_tex = D1_PRECOMP_MAX_STATIC_TEX;
    u64 ph = compute_pair_hash(ps_hdr_va, cntl, tex, n_tex);
    u32 target = PEND_TECH_CAP;
    u64 oldest_seq = ~0ull;
    u32 oldest_idx = 0;
    for (u32 i = 0; i < PEND_TECH_CAP; i++) {
        if (g_pend[i].ps_hdr_va == ps_hdr_va && g_pend[i].pair_hash == ph) {
            g_pend[i].seq = ++g_pend_seq;
            return;
        }
        if (g_pend[i].ps_hdr_va == 0 && target == PEND_TECH_CAP) target = i;
        if (g_pend[i].seq < oldest_seq) { oldest_seq = g_pend[i].seq; oldest_idx = i; }
    }
    if (target == PEND_TECH_CAP) {
        target = oldest_idx;
        atomic_fetch_add_explicit(&g_st_pend_evict, 1, memory_order_relaxed);
    }
    g_pend[target].ps_hdr_va = ps_hdr_va;
    g_pend[target].pair_hash = ph;
    memcpy(g_pend[target].ps_input_cntl, cntl, sizeof g_pend[target].ps_input_cntl);
    g_pend[target].n_static_tex = n_tex;
    if (n_tex && tex) memcpy(g_pend[target].static_tex, tex, n_tex * sizeof *tex);
    g_pend[target].seq = ++g_pend_seq;
}

static int take_pending_tech_locked(u64 ps_hdr_va, u32 cntl_out[32],
                                    D1PrecompStaticTex tex_out[D1_PRECOMP_MAX_STATIC_TEX],
                                    u32* n_tex_out) {
    for (u32 i = 0; i < PEND_TECH_CAP; i++) {
        if (g_pend[i].ps_hdr_va == ps_hdr_va) {
            memcpy(cntl_out, g_pend[i].ps_input_cntl, 32u * sizeof(u32));
            *n_tex_out = g_pend[i].n_static_tex;
            if (g_pend[i].n_static_tex)
                memcpy(tex_out, g_pend[i].static_tex, g_pend[i].n_static_tex * sizeof *tex_out);
            g_pend[i].ps_hdr_va = 0;
            g_pend[i].pair_hash = 0;
            return 1;
        }
    }
    return 0;
}

static void store_pending_vs_locked(u64 vs_res_va, const D1PrecompStaticTex* tex, u32 n_tex) {
    if (!n_tex || !tex) return;
    if (n_tex > D1_PRECOMP_MAX_STATIC_TEX) n_tex = D1_PRECOMP_MAX_STATIC_TEX;
    u64 ph = compute_pair_hash(vs_res_va, NULL, tex, n_tex);
    u32 target = PEND_VS_CAP;
    u64 oldest_seq = ~0ull;
    u32 oldest_idx = 0;
    for (u32 i = 0; i < PEND_VS_CAP; i++) {
        if (g_pend_vs[i].vs_res_va == vs_res_va && g_pend_vs[i].pair_hash == ph) {
            g_pend_vs[i].seq = ++g_pend_vs_seq;
            return;
        }
        if (g_pend_vs[i].vs_res_va == 0 && target == PEND_VS_CAP) target = i;
        if (g_pend_vs[i].seq < oldest_seq) { oldest_seq = g_pend_vs[i].seq; oldest_idx = i; }
    }
    if (target == PEND_VS_CAP) {
        target = oldest_idx;
        atomic_fetch_add_explicit(&g_st_pend_evict, 1, memory_order_relaxed);
    }
    g_pend_vs[target].vs_res_va = vs_res_va;
    g_pend_vs[target].pair_hash = ph;
    g_pend_vs[target].n_static_tex = n_tex;
    memcpy(g_pend_vs[target].static_tex, tex, n_tex * sizeof *tex);
    g_pend_vs[target].seq = ++g_pend_vs_seq;
}

static int take_pending_vs_locked(u64 vs_res_va, D1PrecompStaticTex tex_out[D1_PRECOMP_MAX_STATIC_TEX],
                                  u32* n_tex_out) {
    for (u32 i = 0; i < PEND_VS_CAP; i++) {
        if (g_pend_vs[i].vs_res_va == vs_res_va) {
            *n_tex_out = g_pend_vs[i].n_static_tex;
            if (g_pend_vs[i].n_static_tex)
                memcpy(tex_out, g_pend_vs[i].static_tex, g_pend_vs[i].n_static_tex * sizeof *tex_out);
            g_pend_vs[i].vs_res_va = 0;
            g_pend_vs[i].pair_hash = 0;
            return 1;
        }
    }
    return 0;
}

// ---- Guest struct snapshotting (runs on guest/I/O thread, zero translation) ----

static u32 snapshot_stage_static_tex(u64 stage_va, D1PrecompStaticTex out[D1_PRECOMP_MAX_STATIC_TEX]) {
    s64 count = 0, rel_off = 0;
    if (!read_guest(stage_va + 0x00, &count, 8)) return 0;
    if (count <= 0 || count > 128) return 0;
    if (!read_guest(stage_va + 0x08, &rel_off, 8) || rel_off == 0) return 0;

    // Verified against 0x82be40..0x82be57:
    //   r13 = stage + 8; r14 = r13 + *(s64*)r13; entry[i] = {u32 slot, u32 tex_tag_id} at r14 + 0x10 + i*8.
    u64 arr_va = (stage_va + 0x08) + (u64)rel_off + 0x10ull;
    if (!precomp_mem_ok(arr_va, (u64)count * 8ull)) return 0;

    u32 n_out = 0;
    for (s64 i = 0; i < count && n_out < D1_PRECOMP_MAX_STATIC_TEX; i++) {
        u32 pair[2];
        if (!read_guest(arr_va + (u64)i * 8ull, pair, 8)) break;
        u32 slot = pair[0];
        u32 tex_tid = pair[1];
        if (tex_tid == 0xffffffffu) continue;
        u64 tex_va = resolve_tag_entry(tex_tid, NULL);
        if (!tex_va) continue;
        u32 tsharp[8];
        if (!read_guest(tex_va, tsharp, 32)) continue;
        // 0xf84710 Gnm::Texture::isTexture(): bit 31 of T#[3] (type >= 8).
        if (!(tsharp[3] & 0x80000000u)) continue;
        out[n_out].slot = slot;
        memcpy(out[n_out].tsharp, tsharp, 32);
        n_out++;
    }
    return n_out;
}

static PrecompJob* snapshot_vs(u64 vs_res_va, const D1PrecompStaticTex* static_tex, u32 n_tex) {
    u8 hdr[VSRES_MIN_SIZE];
    if (!read_guest(vs_res_va, hdr, sizeof hdr)) {
        atomic_fetch_add_explicit(&g_st_invalid, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&g_st_inv_vs_hdr, 1, memory_order_relaxed);
        return NULL;
    }

    u64 fetch_ptr = 0;
    u32 flags = 0, pgm_lo = 0, pgm_hi = 0, vs_out_cntl = 0;
    memcpy(&fetch_ptr, hdr + VSRES_FETCH_PTR, 8);
    memcpy(&flags, hdr + VSRES_FLAGS, 4);
    memcpy(&pgm_lo, hdr + VSRES_VS_HDR + VS_PGM_LO, 4);
    memcpy(&pgm_hi, hdr + VSRES_VS_HDR + VS_PGM_HI, 4);
    memcpy(&vs_out_cntl, hdr + VSRES_VS_HDR + VS_OUT_CNTL, 4);
    u8 n_usage = hdr[VSRES_VS_HDR + VS_NUM_USAGE];

    u64 code_va = decode_pgm_va(pgm_lo, pgm_hi);
    if (!code_va) return NULL;
    u32 code_dw = measure_code_dwords(code_va, 0);
    if (!code_dw) {
        atomic_fetch_add_explicit(&g_st_invalid, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&g_st_inv_vs_code, 1, memory_order_relaxed);
        return NULL;
    }

    u64 fetch_va = (flags == 2u) ? 0ull : fetch_ptr;
    u32 fetch_dw = 0;
    if (fetch_va) {
        fetch_dw = measure_code_dwords(fetch_va, 1);
        if (!fetch_dw) {
            atomic_fetch_add_explicit(&g_st_invalid, 1, memory_order_relaxed);
            atomic_fetch_add_explicit(&g_st_inv_vs_fetch, 1, memory_order_relaxed);
            return NULL;
        }
    }

    PrecompJob* j = calloc(1, sizeof *j);
    if (!j) return NULL;
    j->stage = GCN_STAGE_VS;
    j->code = malloc((size_t)code_dw * 4u);
    if (!j->code || !read_guest(code_va, j->code, (size_t)code_dw * 4u)) {
        job_free(j);
        return NULL;
    }
    j->code_dwords = code_dw;

    if (fetch_dw) {
        j->fetch = malloc((size_t)fetch_dw * 4u);
        if (!j->fetch || !read_guest(fetch_va, j->fetch, (size_t)fetch_dw * 4u)) {
            job_free(j);
            return NULL;
        }
        j->fetch_dwords = fetch_dw;
    }

    j->vs_out_cntl = vs_out_cntl;
    if (n_usage) {
        u32 nu = n_usage > PRECOMP_MAX_USAGE_SLOTS ? PRECOMP_MAX_USAGE_SLOTS : n_usage;
        u8 slots_buf[PRECOMP_MAX_USAGE_SLOTS * 4];
        if (read_guest(vs_res_va + VSRES_VS_HDR + VS_USAGE_SLOTS, slots_buf, (size_t)nu * 4u))
            d1_precomp_parse_usage_slots(slots_buf, nu, &j->slots);
        else
            j->slots.eud_reg = -1;
    } else {
        j->slots.eud_reg = -1;
    }
    if (n_tex && static_tex) {
        if (n_tex > D1_PRECOMP_MAX_STATIC_TEX) n_tex = D1_PRECOMP_MAX_STATIC_TEX;
        memcpy(j->static_tex, static_tex, n_tex * sizeof *static_tex);
        j->n_static_tex = n_tex;
    }
    j->hash = compute_job_hash(j);
    return j;
}

static PrecompJob* snapshot_ps(u64 ps_hdr_va, const u32* explicit_cntl,
                               const D1PrecompStaticTex* static_tex, u32 n_tex,
                               u8* n_in_out, u8* n_usage_out) {
    u8 hdr[PS_HDR_MIN_SIZE];
    if (!read_guest(ps_hdr_va, hdr, sizeof hdr)) {
        atomic_fetch_add_explicit(&g_st_invalid, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&g_st_inv_ps_hdr, 1, memory_order_relaxed);
        return NULL;
    }

    u8 n_usage = hdr[PS_NUM_USAGE];
    u8 n_in = hdr[PS_NUM_IN_SEM];
    if (n_in_out) *n_in_out = n_in;
    if (n_usage_out) *n_usage_out = n_usage;

    u32 pgm_lo = 0, pgm_hi = 0, col_fmt = 0, ena = 0, addr_reg = 0, in_ctrl = 0;
    memcpy(&pgm_lo, hdr + PS_PGM_LO, 4);
    memcpy(&pgm_hi, hdr + PS_PGM_HI, 4);
    memcpy(&col_fmt, hdr + PS_COL_FORMAT, 4);
    memcpy(&ena, hdr + PS_INPUT_ENA, 4);
    memcpy(&addr_reg, hdr + PS_INPUT_ADDR, 4);
    memcpy(&in_ctrl, hdr + PS_IN_CONTROL, 4);

    u64 code_va = decode_pgm_va(pgm_lo, pgm_hi);
    if (!code_va) return NULL;
    u32 code_dw = measure_code_dwords(code_va, 0);
    if (!code_dw) {
        atomic_fetch_add_explicit(&g_st_invalid, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&g_st_inv_ps_code, 1, memory_order_relaxed);
        return NULL;
    }

    PrecompJob* j = calloc(1, sizeof *j);
    if (!j) return NULL;
    j->stage = GCN_STAGE_PS;
    j->code = malloc((size_t)code_dw * 4u);
    if (!j->code || !read_guest(code_va, j->code, (size_t)code_dw * 4u)) {
        job_free(j);
        return NULL;
    }
    j->code_dwords = code_dw;
    j->ps_col_format = col_fmt;
    j->ps_input_ena = ena;
    j->ps_input_addr = addr_reg;
    u32 n_interp = in_ctrl & 0x3fu;
    if (!n_interp && n_in) n_interp = n_in;
    if (n_interp > 32u) n_interp = 32u;
    j->ps_n_interp = n_interp;

    if (n_usage) {
        u32 nu = n_usage > PRECOMP_MAX_USAGE_SLOTS ? PRECOMP_MAX_USAGE_SLOTS : n_usage;
        u8 slots_buf[PRECOMP_MAX_USAGE_SLOTS * 4];
        if (read_guest(ps_hdr_va + PS_USAGE_SLOTS, slots_buf, (size_t)nu * 4u))
            d1_precomp_parse_usage_slots(slots_buf, nu, &j->slots);
        else
            j->slots.eud_reg = -1;
    } else {
        j->slots.eud_reg = -1;
    }

    if (explicit_cntl) {
        memcpy(j->ps_input_cntl, explicit_cntl, sizeof j->ps_input_cntl);
    } else if (n_in) {
        u32 ni = n_in > 32u ? 32u : n_in;
        u16 ps_sem[32];
        u64 ps_sem_va = ps_hdr_va + PS_USAGE_SLOTS + (u64)n_usage * 4ull;
        if (read_guest(ps_sem_va, ps_sem, (size_t)ni * 2u))
            d1_precomp_gen_identity_cntl(j->ps_input_cntl, ps_sem, ni);
    }
    if (j->ps_n_interp < 32u)
        memset(&j->ps_input_cntl[j->ps_n_interp], 0, (32u - j->ps_n_interp) * sizeof(u32));

    if (n_tex && static_tex) {
        if (n_tex > D1_PRECOMP_MAX_STATIC_TEX) n_tex = D1_PRECOMP_MAX_STATIC_TEX;
        memcpy(j->static_tex, static_tex, n_tex * sizeof *static_tex);
        j->n_static_tex = n_tex;
    }

    j->hash = compute_job_hash(j);
    return j;
}

// ---- Public / hook event handlers ----

void d1_precomp_on_vs(u64 vs_res_va) {
    if (!vs_res_va) return;
    int drained = 0;
    for (;;) {
        D1PrecompStaticTex pend_tex[D1_PRECOMP_MAX_STATIC_TEX];
        u32 pend_ntex = 0;
        pthread_mutex_lock(&g_lock);
        int has_pend = take_pending_vs_locked(vs_res_va, pend_tex, &pend_ntex);
        pthread_mutex_unlock(&g_lock);
        if (!has_pend) break;
        drained = 1;
        PrecompJob* j = snapshot_vs(vs_res_va, pend_tex, pend_ntex);
        if (!j) return;
        pthread_mutex_lock(&g_lock);
        if (enqueue_job_locked(j))
            atomic_fetch_add_explicit(&g_st_vs_queued, 1, memory_order_relaxed);
        pthread_mutex_unlock(&g_lock);
    }
    if (drained) return;
    PrecompJob* j = snapshot_vs(vs_res_va, NULL, 0);
    if (!j) return;
    pthread_mutex_lock(&g_lock);
    if (enqueue_job_locked(j))
        atomic_fetch_add_explicit(&g_st_vs_queued, 1, memory_order_relaxed);
    pthread_mutex_unlock(&g_lock);
}

void d1_precomp_on_ps(u64 ps_hdr_va, int is_builtin) {
    if (!ps_hdr_va) return;

    int had_any_tech = 0;
    for (;;) {
        u32 paired_cntl[32];
        D1PrecompStaticTex paired_tex[D1_PRECOMP_MAX_STATIC_TEX];
        u32 paired_ntex = 0;

        pthread_mutex_lock(&g_lock);
        int had_tech = take_pending_tech_locked(ps_hdr_va, paired_cntl, paired_tex, &paired_ntex);
        pthread_mutex_unlock(&g_lock);
        if (!had_tech) break;

        had_any_tech = 1;
        PrecompJob* j = snapshot_ps(ps_hdr_va, paired_cntl, paired_tex, paired_ntex, NULL, NULL);
        if (!j) return;
        pthread_mutex_lock(&g_lock);
        cancel_deferred_ps_locked(ps_hdr_va);
        if (enqueue_job_locked(j))
            atomic_fetch_add_explicit(&g_st_ps_paired, 1, memory_order_relaxed);
        pthread_mutex_unlock(&g_lock);
    }
    if (had_any_tech) return;

    u8 n_in = 0, n_usage = 0;
    PrecompJob* j = snapshot_ps(ps_hdr_va, NULL, NULL, 0, &n_in, &n_usage);
    if (!j) return;

    // Immediately enqueue pure no-input, no-texture PSs (or no-input builtin PSs).
    // Package PSs with n_in == 0 and usage slots (e.g., standalone clear/resolve shaders with
    // CBs/textures) have zero input linkage dependence, so defer briefly for technique pairing
    // and fall back if no technique owns them. Package PSs with n_in > 0 always wait for their
    // owning s_tfx_technique; builtin PSs still use the short deferral fallback.
    if (n_in == 0 && (is_builtin || n_usage == 0)) {
        pthread_mutex_lock(&g_lock);
        if (enqueue_job_locked(j))
            atomic_fetch_add_explicit(&g_st_ps_fallback, 1, memory_order_relaxed);
        pthread_mutex_unlock(&g_lock);
    } else if (is_builtin || n_in == 0) {
        j->ps_hdr_va = ps_hdr_va;
        j->due_ns = mono_ns() + g_defer_ns;
        pthread_mutex_lock(&g_lock);
        defer_ps_locked(j);
        pthread_mutex_unlock(&g_lock);
    } else {
        job_free(j);
    }
}

static void pair_vs_ps_ptrs(u64 vs_res_va, u64 ps_hdr_va) {
    if (!ps_hdr_va) return;
    u8 ps_hdr[PS_HDR_MIN_SIZE];
    if (!read_guest(ps_hdr_va, ps_hdr, sizeof ps_hdr)) return;

    u8 vs_hdr[VSRES_MIN_SIZE];
    int have_vs_hdr = vs_res_va && read_guest(vs_res_va, vs_hdr, sizeof vs_hdr);

    u32 cntl[32];
    memset(cntl, 0, sizeof cntl);
    u8 ps_n_usage = ps_hdr[PS_NUM_USAGE];
    u8 ps_n_in = ps_hdr[PS_NUM_IN_SEM];
    if (ps_n_in > 0) {
        u32 ni = ps_n_in > 32u ? 32u : ps_n_in;
        u16 ps_sem[32];
        u64 ps_sem_va = ps_hdr_va + PS_USAGE_SLOTS + (u64)ps_n_usage * 4ull;
        if (read_guest(ps_sem_va, ps_sem, (size_t)ni * 2u)) {
            u16 vs_exp[PRECOMP_MAX_VS_EXP];
            u32 n_vs_exp = 0;
            if (have_vs_hdr) {
                u8 vs_nu = vs_hdr[VSRES_VS_HDR + VS_NUM_USAGE];
                u8 vs_ni = vs_hdr[VSRES_VS_HDR + VS_NUM_IN_SEM];
                u8 vs_ne = vs_hdr[VSRES_VS_HDR + VS_NUM_EXP_SEM];
                if (vs_ne > 0) {
                    u32 ne = vs_ne > PRECOMP_MAX_VS_EXP ? PRECOMP_MAX_VS_EXP : vs_ne;
                    u64 vs_exp_va = vs_res_va + VSRES_VS_HDR + VS_USAGE_SLOTS +
                                    (u64)((u32)vs_nu + (u32)vs_ni) * 4ull;
                    if (read_guest(vs_exp_va, vs_exp, (size_t)ne * 2u)) n_vs_exp = ne;
                }
            }
            if (have_vs_hdr)
                d1_precomp_gen_ps_usage_table(cntl, vs_exp, n_vs_exp, ps_sem, ni);
            else
                d1_precomp_gen_identity_cntl(cntl, ps_sem, ni);
        }
    }

    PrecompJob* pj = snapshot_ps(ps_hdr_va, cntl, NULL, 0, NULL, NULL);
    if (!pj) return;
    pthread_mutex_lock(&g_lock);
    cancel_deferred_ps_locked(ps_hdr_va);
    if (enqueue_job_locked(pj))
        atomic_fetch_add_explicit(&g_st_ps_paired, 1, memory_order_relaxed);
    pthread_mutex_unlock(&g_lock);
}

// Handles the 10 compiler-inlined builtin PS shaders initialized in 0x7e47db..0x7e4f78:
//   [tbl+0x20] = builtin VS #0, paired with PSs [tbl+0x28, 0x30, 0x38, 0x40]
//   [tbl+0x48] = builtin VS #1, paired with PSs [tbl+0x50, 0x58, 0x60, 0x68, 0x70, 0x78]
void d1_precomp_on_builtin_table(u64 tbl_va) {
    if (!tbl_va) return;
    u64 ptrs[12];
    if (!read_guest(tbl_va + 0x20ull, ptrs, sizeof ptrs)) return;
    u64 vs0 = ptrs[0]; // +0x20
    u64 vs1 = ptrs[5]; // +0x48
    if (vs0) d1_precomp_on_vs(vs0);
    if (vs1) d1_precomp_on_vs(vs1);
    for (int i = 1; i <= 4; i++) {
        if (ptrs[i]) {
            pair_vs_ps_ptrs(vs0, ptrs[i]);
            atomic_fetch_add_explicit(&g_st_builtin_tbl, 1, memory_order_relaxed);
        }
    }
    for (int i = 6; i <= 11; i++) {
        if (ptrs[i]) {
            pair_vs_ps_ptrs(vs1, ptrs[i]);
            atomic_fetch_add_explicit(&g_st_builtin_tbl, 1, memory_order_relaxed);
        }
    }
}

void d1_precomp_on_technique(u64 tech_va) {
    if (!tech_va) return;
    if (!precomp_mem_ok(tech_va, TECH_MIN_SIZE)) {
        atomic_fetch_add_explicit(&g_st_invalid, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&g_st_inv_tech, 1, memory_order_relaxed);
        return;
    }

    s8 kind = 0;
    u32 vs_tid = 0xffffffffu, ps_tid = 0xffffffffu;
    if (!read_guest(tech_va + TECH_KIND, &kind, 1) ||
        !read_guest(tech_va + TECH_VS_TAG, &vs_tid, 4) ||
        !read_guest(tech_va + TECH_PS_TAG, &ps_tid, 4))
        return;

    atomic_fetch_add_explicit(&g_st_tech_seen, 1, memory_order_relaxed);

    u64 vs_res_va = resolve_tag_entry(vs_tid, NULL);
    u8 vs_hdr[VSRES_MIN_SIZE];
    int have_vs_hdr = vs_res_va && read_guest(vs_res_va, vs_hdr, sizeof vs_hdr);

    // Enqueue VS (with any VS static textures), handling Order B cleanly without bogus invalid counts.
    if (have_vs_hdr) {
        D1PrecompStaticTex vs_tex[D1_PRECOMP_MAX_STATIC_TEX];
        u32 n_vs_tex = snapshot_stage_static_tex(tech_va + TECH_VS_STAGE, vs_tex);
        u32 vs_lo = 0, vs_hi = 0;
        memcpy(&vs_lo, vs_hdr + VSRES_VS_HDR + VS_PGM_LO, 4);
        memcpy(&vs_hi, vs_hdr + VSRES_VS_HDR + VS_PGM_HI, 4);
        u64 vs_code_va = decode_pgm_va(vs_lo, vs_hi);
        if (vs_code_va && precomp_mem_ok(vs_code_va, 4)) {
            PrecompJob* vj = snapshot_vs(vs_res_va, vs_tex, n_vs_tex);
            if (vj) {
                pthread_mutex_lock(&g_lock);
                if (enqueue_job_locked(vj))
                    atomic_fetch_add_explicit(&g_st_vs_queued, 1, memory_order_relaxed);
                pthread_mutex_unlock(&g_lock);
            }
        } else if (n_vs_tex > 0) {
            pthread_mutex_lock(&g_lock);
            store_pending_vs_locked(vs_res_va, vs_tex, n_vs_tex);
            pthread_mutex_unlock(&g_lock);
        }
    }

    // VS-only techniques (kind == 2) have no pixel shader stage.
    if (kind == 2 || ps_tid == 0xffffffffu) return;

    u64 ps_hdr_va = resolve_tag_entry(ps_tid, NULL);
    u8 ps_hdr[PS_HDR_MIN_SIZE];
    if (!ps_hdr_va || !read_guest(ps_hdr_va, ps_hdr, sizeof ps_hdr)) return;

    // Compute exact SPI_PS_INPUT_CNTL[32] via Gnm::generatePsShaderUsageTable replica.
    u32 cntl[32];
    memset(cntl, 0, sizeof cntl);
    u8 ps_n_usage = ps_hdr[PS_NUM_USAGE];
    u8 ps_n_in = ps_hdr[PS_NUM_IN_SEM];
    if (ps_n_in > 0) {
        u32 ni = ps_n_in > 32u ? 32u : ps_n_in;
        u16 ps_sem[32];
        u64 ps_sem_va = ps_hdr_va + PS_USAGE_SLOTS + (u64)ps_n_usage * 4ull;
        if (read_guest(ps_sem_va, ps_sem, (size_t)ni * 2u)) {
            u16 vs_exp[PRECOMP_MAX_VS_EXP];
            u32 n_vs_exp = 0;
            if (have_vs_hdr) {
                u8 vs_nu = vs_hdr[VSRES_VS_HDR + VS_NUM_USAGE];
                u8 vs_ni = vs_hdr[VSRES_VS_HDR + VS_NUM_IN_SEM];
                u8 vs_ne = vs_hdr[VSRES_VS_HDR + VS_NUM_EXP_SEM];
                if (vs_ne > 0) {
                    u32 ne = vs_ne > PRECOMP_MAX_VS_EXP ? PRECOMP_MAX_VS_EXP : vs_ne;
                    u64 vs_exp_va = vs_res_va + VSRES_VS_HDR + VS_USAGE_SLOTS +
                                    (u64)((u32)vs_nu + (u32)vs_ni) * 4ull;
                    if (read_guest(vs_exp_va, vs_exp, (size_t)ne * 2u)) n_vs_exp = ne;
                }
            }
            if (have_vs_hdr)
                d1_precomp_gen_ps_usage_table(cntl, vs_exp, n_vs_exp, ps_sem, ni);
            else
                d1_precomp_gen_identity_cntl(cntl, ps_sem, ni);
        }
    }

    D1PrecompStaticTex ps_tex[D1_PRECOMP_MAX_STATIC_TEX];
    u32 n_ps_tex = snapshot_stage_static_tex(tech_va + TECH_PS_STAGE, ps_tex);

    // Check if PS bytecode is already patched (Order A) or pending 0x7d4c09 (Order B).
    u32 ps_lo = 0, ps_hi = 0;
    memcpy(&ps_lo, ps_hdr + PS_PGM_LO, 4);
    memcpy(&ps_hi, ps_hdr + PS_PGM_HI, 4);
    u64 ps_code_va = decode_pgm_va(ps_lo, ps_hi);

    if (ps_code_va && precomp_mem_ok(ps_code_va, 4)) {
        PrecompJob* pj = snapshot_ps(ps_hdr_va, cntl, ps_tex, n_ps_tex, NULL, NULL);
        if (pj) {
            pthread_mutex_lock(&g_lock);
            cancel_deferred_ps_locked(ps_hdr_va);
            if (enqueue_job_locked(pj))
                atomic_fetch_add_explicit(&g_st_ps_paired, 1, memory_order_relaxed);
            pthread_mutex_unlock(&g_lock);
            return;
        }
    }

    // Order B: ps_hdr bytecode not yet patched; stash exact pairing for 0x7d4c09.
    pthread_mutex_lock(&g_lock);
    store_pending_tech_locked(ps_hdr_va, cntl, ps_tex, n_ps_tex);
    pthread_mutex_unlock(&g_lock);
}

void d1_precomp_scan_core_techniques(void) {
    u8 ready = 0;
    if (!read_guest(g_eboot_base + VA_CORE_TECH_READY, &ready, 1) || !ready) return;

    u32 tids[CORE_TECH_COUNT];
    if (!read_guest(g_eboot_base + VA_CORE_TECH_TABLE, tids, sizeof tids)) return;

    u32 learned_cid = atomic_load_explicit(&g_tech_class_id, memory_order_acquire);
    u64 scanned = 0;
    for (u32 i = 0; i < CORE_TECH_COUNT; i++) {
        if (tids[i] == 0xffffffffu) continue;
        u64 entry_va = 0;
        u64 tech_va = resolve_tag_entry(tids[i], &entry_va);
        if (!tech_va) continue;

        // Derive s_tfx_technique's 0x8080xxxx struct class ID directly from the client's
        // own core technique table entries (flags & 0x10 -> reference_id at entry+0x10).
        if (!learned_cid && entry_va) {
            u16 flags = 0;
            u32 ref_id = 0;
            if (read_guest(entry_va + 0x04, &flags, 2) &&
                read_guest(entry_va + 0x10, &ref_id, 4) &&
                (flags & 0x0010u) && (ref_id & 0xffff0000u) == 0x80800000u) {
                learned_cid = ref_id;
                atomic_store_explicit(&g_tech_class_id, learned_cid, memory_order_release);
                d1_log("[precomp] discovered s_tfx_technique class 0x%08x from core table", learned_cid);
            }
        }

        d1_precomp_on_technique(tech_va);
        scanned++;
    }
    if (scanned)
        atomic_fetch_add_explicit(&g_st_core_tech, scanned, memory_order_relaxed);
}

// ---- Guest detour callbacks ----

static void cb_pkg_vs_done(u64* regs, float* xmm) {
    (void)xmm;
    if ((regs[REG_RAX] & 0xffu) != 1u) return;
    d1_precomp_on_vs(regs[REG_RBX]);
}

static void cb_builtin_vs_done(u64* regs, float* xmm) {
    (void)xmm;
    if (!regs[REG_RAX]) return;
    d1_precomp_on_vs(regs[REG_RAX]);
}

static void cb_pkg_ps_done(u64* regs, float* xmm) {
    (void)xmm;
    if ((regs[REG_RAX] & 0xffu) != 1u) return;
    d1_precomp_on_ps(regs[REG_RBX], 0);
}

static void cb_builtin_ps_done(u64* regs, float* xmm) {
    (void)xmm;
    if (!regs[REG_RAX]) return;
    d1_precomp_on_ps(regs[REG_RAX], 1);
}

static void cb_builtin_table_done(u64* regs, float* xmm) {
    (void)xmm;
    u64 obj_va = regs[REG_R13];
    if (!obj_va) return;
    u64 tbl_va = 0;
    if (!read_guest(obj_va, &tbl_va, 8) || !tbl_va) return;
    d1_precomp_on_builtin_table(tbl_va);
}

static void cb_tag_postload(u64* regs, float* xmm) {
    (void)xmm;
    u32 event = (u32)regs[REG_RSI];
    if (event != 0u && event != 3u) return; // 0 = post-load ready, 3 = sync relocate
    u32 want_cid = atomic_load_explicit(&g_tech_class_id, memory_order_acquire);
    if (!want_cid) return;

    u64 entry_va = regs[REG_RCX];
    u64 data_va = regs[REG_R9];
    if (!entry_va || !data_va) return;

    u16 flags = 0;
    u32 ref_id = 0;
    if (!read_guest(entry_va + 0x04, &flags, 2)) return;
    if (!(flags & 0x0010u)) return;
    if (!read_guest(entry_va + 0x10, &ref_id, 4)) return;
    if (ref_id != want_cid) return;

    d1_precomp_on_technique(data_va);
}

static void cb_core_tech_done(u64* regs, float* xmm) {
    (void)xmm;
    if ((regs[REG_RDX] & 0xffu) != 1u) return;
    d1_precomp_scan_core_techniques();
}

// ---- Background translator workers (nice +5 "d1 precomp" threads on Linux) ----

static void translate_and_submit(PrecompJob* j) {
    int ps = (j->stage == GCN_STAGE_PS);
    u32 vs_out = ps ? 0u : (j->vs_out_cntl & PRECOMP_VS_OUT_BITS);

    GcnShaderIn in = {
        .stage                = j->stage,
        .code                 = j->code,
        .code_dwords          = j->code_dwords,
        .fetch                = j->fetch,
        .fetch_dwords         = j->fetch_dwords,
        .ps_input_ena         = ps ? j->ps_input_ena : 0u,
        .ps_input_addr        = ps ? j->ps_input_addr : 0u,
        .col_format           = ps ? d1_colf_key(j->ps_col_format) : 0u,
        .vs_out_cntl          = vs_out,
        .vs_features          = vs_out ? (uint32_t)d1vk_vs_features() : 0u,
        .desc                 = j->n_static_tex ? precomp_job_desc_fn : NULL,
        .desc_ctx             = j->n_static_tex ? j : NULL,
        .image_binding_base   = ps ? BIND_PS_IMG : BIND_VS_IMG,
        .sampler_binding_base = ps ? BIND_PS_SMP : BIND_VS_SMP,
        .flatten              = d1_draw_flatten(),
        .direct_vsharp        = d1_draw_direct_vsharp(),
        .dual_src             = 0,
        .no_min_lod           = !d1vk_min_lod(),
    };
    if (ps) memcpy(in.ps_input_cntl, j->ps_input_cntl, sizeof in.ps_input_cntl);

    GcnShaderOut out;
    memset(&out, 0, sizeof out);
    u64 t0 = mono_ns();
    int rc = gcn_translate(&in, &out);
    u64 dt_us = (mono_ns() - t0) / 1000ull;
    atomic_fetch_add_explicit(&g_st_xlat_us, dt_us, memory_order_relaxed);

    if (rc == 0 && out.spirv && out.spirv_words > 0) {
        if (out.unsupported || out.nimages > STAGE_MAX_RES || out.nsamplers > STAGE_MAX_RES) {
            atomic_fetch_add_explicit(&g_st_xlat_gaps, 1, memory_order_relaxed);
        } else {
            u32* spirv = out.spirv;
            size_t words = out.spirv_words;
            out.spirv = NULL; // ownership transfers to d1_draw_precomp_spirv*()
            if (!j->is_primary && d1_draw_precomp_spirv_lo)
                d1_draw_precomp_spirv_lo(j->stage, spirv, words);
            else
                d1_draw_precomp_spirv(j->stage, spirv, words);
            atomic_fetch_add_explicit(&g_st_xlat_ok, 1, memory_order_relaxed);
        }
    } else {
        atomic_fetch_add_explicit(&g_st_xlat_fail, 1, memory_order_relaxed);
    }
    gcn_translate_free(&out);
}

static void promote_due_deferred_locked(u64 now_ns) {
    int promoted_any = 0;
    for (u32 i = 0; i < g_defer_count; ) {
        if (g_defer[i]->due_ns <= now_ns) {
            PrecompJob* j = g_defer[i];
            g_defer[i] = g_defer[--g_defer_count];
            promoted_any = 1;
            if (enqueue_job_locked(j))
                atomic_fetch_add_explicit(&g_st_ps_fallback, 1, memory_order_relaxed);
            continue;
        }
        i++;
    }
    if (promoted_any && g_q_count == 0 && g_defer_count == 0 && g_in_flight == 0)
        pthread_cond_broadcast(&g_drain_cond);
}

static void* precomp_worker(void* arg) {
    (void)arg;
#ifdef __linux__
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 5);
#endif

    // Wait until Vulkan device/GPL state is initialized so GcnShaderIn options match render.c.
    while (!atomic_load_explicit(&g_stop, memory_order_acquire) && !d1_draw_gpl_ready()) {
        struct timespec ts = {0, 5000000}; // 5 ms
        nanosleep(&ts, NULL);
    }

    pthread_mutex_lock(&g_lock);
    for (;;) {
        u64 now = mono_ns();
        promote_due_deferred_locked(now);

        if (g_q_count > 0) {
            // LIFO: translate newest-loaded zone/bubble shaders first.
            g_q_tail = (g_q_tail - 1u) & (JOB_Q_CAP - 1u);
            PrecompJob* j = g_q[g_q_tail];
            g_q_count--;
            g_in_flight++;
            pthread_mutex_unlock(&g_lock);

            translate_and_submit(j);
            job_free(j);

            pthread_mutex_lock(&g_lock);
            g_in_flight--;
            if (g_q_count == 0 && g_defer_count == 0 && g_in_flight == 0)
                pthread_cond_broadcast(&g_drain_cond);
            continue;
        }

        if (atomic_load_explicit(&g_stop, memory_order_acquire)) break;

        if (g_defer_count > 0) {
            u64 earliest = g_defer[0]->due_ns;
            for (u32 i = 1; i < g_defer_count; i++) {
                if (g_defer[i]->due_ns < earliest) earliest = g_defer[i]->due_ns;
            }
            struct timespec abstime = {
                .tv_sec = (time_t)(earliest / 1000000000ull),
                .tv_nsec = (long)(earliest % 1000000000ull),
            };
            pthread_cond_timedwait(&g_cond, &g_lock, &abstime);
        } else {
            pthread_cond_wait(&g_cond, &g_lock);
        }
    }
    pthread_mutex_unlock(&g_lock);
    return NULL;
}

// ---- Boot, lifecycle, and stats ----

typedef struct {
    const char* name;
    u64 va;
    u32 len;
    u8 span[8];
    void (*cb)(u64* regs, float* xmm);
} PrecompHook;

static const PrecompHook k_hooks[] = {
    {"pkg VS",      VA_PKG_VS_DONE,        5, {0x5B, 0x41, 0x5E, 0x5D, 0xC3},             cb_pkg_vs_done},
    {"builtin VS",  VA_BUILTIN_VS_DONE,    5, {0x48, 0x83, 0xC4, 0x38, 0x5B},             cb_builtin_vs_done},
    {"pkg PS",      VA_PKG_PS_DONE,        5, {0x5B, 0x41, 0x5E, 0x5D, 0xC3},             cb_pkg_ps_done},
    {"builtin PS",  VA_BUILTIN_PS_DONE,    5, {0x48, 0x83, 0xC4, 0x28, 0x5B},             cb_builtin_ps_done},
    {"builtin tbl", VA_BUILTIN_TABLE_DONE, 7, {0x48, 0x81, 0xC4, 0xD8, 0x00, 0x00, 0x00}, cb_builtin_table_done},
    {"tag load",    VA_TAG_POSTLOAD,       6, {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57},       cb_tag_postload},
    {"core tech",   VA_CORE_TECH_DONE,     5, {0x5B, 0x41, 0x5E, 0x5D, 0xC3},             cb_core_tech_done},
};

static void rollback_hooks(size_t count) {
    for (size_t j = 0; j < count; j++) {
        u64 site = g_eboot_base + k_hooks[j].va;
        memcpy((void*)(uintptr_t)site, k_hooks[j].span, k_hooks[j].len);
    }
}

int d1_precomp_start_workers(int n_threads) {
    pthread_once(&g_init_once, init_sync_and_names);
    if (n_threads < 1) n_threads = 1;
    if (n_threads > MAX_WORKERS) n_threads = MAX_WORKERS;

    atomic_store_explicit(&g_stop, 0, memory_order_release);
    int spawned = 0;
    for (int i = 0; i < n_threads; i++) {
        if (pthread_create(&g_workers[spawned], NULL, precomp_worker, NULL) == 0) {
            pthread_setname_np(g_workers[spawned], "d1 precomp");
            spawned++;
        }
    }
    g_n_workers = spawned;
    atomic_store_explicit(&g_active, spawned > 0 ? 1 : 0, memory_order_release);
    return spawned;
}

int d1_precomp_boot(void) {
    const char* off = getenv("D1_NO_LOAD_PRECOMP");
    if (off && *off && strcmp(off, "0") != 0) {
        d1_log("[precomp] disabled via D1_NO_LOAD_PRECOMP");
        return 0;
    }
    if (atomic_load_explicit(&g_active, memory_order_acquire)) return 1;

    pthread_once(&g_init_once, init_sync_and_names);

    // Byte-pin every seam all-or-nothing before modifying any guest instruction.
    size_t nhooks = sizeof(k_hooks) / sizeof(k_hooks[0]);
    for (size_t i = 0; i < nhooks; i++) {
        u64 site = g_eboot_base + k_hooks[i].va;
        if (!d1_module_by_addr(site) || memcmp((const void*)(uintptr_t)site, k_hooks[i].span, k_hooks[i].len) != 0) {
            d1_log("[precomp] build 56578 signature mismatch at 0x%llx (%s); disabled",
                   (unsigned long long)k_hooks[i].va, k_hooks[i].name);
            return 0;
        }
    }

    for (size_t i = 0; i < nhooks; i++) {
        if (!d1_detour(k_hooks[i].va, k_hooks[i].span, k_hooks[i].len, k_hooks[i].cb)) {
            d1_log("[precomp] failed to install detour at 0x%llx (%s); rolling back %zu hook(s)",
                   (unsigned long long)k_hooks[i].va, k_hooks[i].name, i);
            rollback_hooks(i);
            return 0;
        }
    }

    int n_threads = 2;
    const char* env_t = getenv("D1_PRECOMP_THREADS");
    if (env_t && *env_t) {
        int v = atoi(env_t);
        if (v >= 1 && v <= MAX_WORKERS) n_threads = v;
    }
    int spawned = d1_precomp_start_workers(n_threads);
    if (!spawned) {
        d1_log("[precomp] could not spawn worker threads; rolling back %zu hook(s)", nhooks);
        rollback_hooks(nhooks);
        return 0;
    }
    d1_log("[precomp] load-time shader precompiler active (%zu hooks, %d workers)",
           nhooks, spawned);
    return 1;
}

void d1_precomp_get_stats(D1PrecompStats* out) {
    if (!out) return;
    out->vs_queued     = atomic_load_explicit(&g_st_vs_queued, memory_order_relaxed);
    out->ps_paired     = atomic_load_explicit(&g_st_ps_paired, memory_order_relaxed);
    out->ps_fallback   = atomic_load_explicit(&g_st_ps_fallback, memory_order_relaxed);
    out->tech_seen     = atomic_load_explicit(&g_st_tech_seen, memory_order_relaxed);
    out->core_tech     = atomic_load_explicit(&g_st_core_tech, memory_order_relaxed);
    out->builtin_tbl   = atomic_load_explicit(&g_st_builtin_tbl, memory_order_relaxed);
    out->dedup         = atomic_load_explicit(&g_st_dedup, memory_order_relaxed);
    out->dropped       = atomic_load_explicit(&g_st_dropped, memory_order_relaxed);
    out->invalid       = atomic_load_explicit(&g_st_invalid, memory_order_relaxed);
    out->inv_vs_hdr    = atomic_load_explicit(&g_st_inv_vs_hdr, memory_order_relaxed);
    out->inv_vs_code   = atomic_load_explicit(&g_st_inv_vs_code, memory_order_relaxed);
    out->inv_vs_fetch  = atomic_load_explicit(&g_st_inv_vs_fetch, memory_order_relaxed);
    out->inv_ps_hdr    = atomic_load_explicit(&g_st_inv_ps_hdr, memory_order_relaxed);
    out->inv_ps_code   = atomic_load_explicit(&g_st_inv_ps_code, memory_order_relaxed);
    out->inv_tech      = atomic_load_explicit(&g_st_inv_tech, memory_order_relaxed);
    out->pend_evict    = atomic_load_explicit(&g_st_pend_evict, memory_order_relaxed);
    out->xlat_ok       = atomic_load_explicit(&g_st_xlat_ok, memory_order_relaxed);
    out->xlat_gaps     = atomic_load_explicit(&g_st_xlat_gaps, memory_order_relaxed);
    out->xlat_fail     = atomic_load_explicit(&g_st_xlat_fail, memory_order_relaxed);
    out->xlat_us       = atomic_load_explicit(&g_st_xlat_us, memory_order_relaxed);
    out->tech_class_id = atomic_load_explicit(&g_tech_class_id, memory_order_relaxed);
}

void d1_precomp_stats(void) {
    D1PrecompStats s;
    d1_precomp_get_stats(&s);
    if (!atomic_load_explicit(&g_active, memory_order_acquire) &&
        !s.vs_queued && !s.ps_paired && !s.ps_fallback)
        return;
    d1_log("[precomp] vs=%llu ps_pair=%llu ps_solo=%llu tech=%llu (core=%llu builtin=%llu class=0x%08x) "
           "dedup=%llu drop=%llu evict=%llu invalid=%llu (vh=%llu vc=%llu vf=%llu ph=%llu pc=%llu t=%llu) "
           "xlat: ok=%llu gaps=%llu fail=%llu (%.1f ms)",
           (unsigned long long)s.vs_queued,
           (unsigned long long)s.ps_paired,
           (unsigned long long)s.ps_fallback,
           (unsigned long long)s.tech_seen,
           (unsigned long long)s.core_tech,
           (unsigned long long)s.builtin_tbl,
           s.tech_class_id,
           (unsigned long long)s.dedup,
           (unsigned long long)s.dropped,
           (unsigned long long)s.pend_evict,
           (unsigned long long)s.invalid,
           (unsigned long long)s.inv_vs_hdr,
           (unsigned long long)s.inv_vs_code,
           (unsigned long long)s.inv_vs_fetch,
           (unsigned long long)s.inv_ps_hdr,
           (unsigned long long)s.inv_ps_code,
           (unsigned long long)s.inv_tech,
           (unsigned long long)s.xlat_ok,
           (unsigned long long)s.xlat_gaps,
           (unsigned long long)s.xlat_fail,
           (double)s.xlat_us / 1000.0);
}

void d1_precomp_set_guest_base(u64 eboot_base, u32 defer_ms) {
    g_eboot_base = eboot_base;
    g_defer_ns = (u64)defer_ms * 1000000ull;
}

void d1_precomp_drain(void) {
    pthread_once(&g_init_once, init_sync_and_names);
    pthread_mutex_lock(&g_lock);
    while (g_q_count > 0 || g_defer_count > 0 || g_in_flight > 0) {
        if (g_q_count == 0 && g_defer_count > 0) {
            u64 earliest = g_defer[0]->due_ns;
            for (u32 i = 1; i < g_defer_count; i++) {
                if (g_defer[i]->due_ns < earliest) earliest = g_defer[i]->due_ns;
            }
            struct timespec abstime = {
                .tv_sec = (time_t)(earliest / 1000000000ull),
                .tv_nsec = (long)(earliest % 1000000000ull),
            };
            pthread_cond_timedwait(&g_drain_cond, &g_lock, &abstime);
            // Wake workers in case deferred entry just became due.
            pthread_cond_broadcast(&g_cond);
        } else {
            pthread_cond_wait(&g_drain_cond, &g_lock);
        }
    }
    pthread_mutex_unlock(&g_lock);
}

void d1_precomp_shutdown(void) {
    if (!g_n_workers) return;
    atomic_store_explicit(&g_stop, 1, memory_order_release);
    pthread_mutex_lock(&g_lock);
    pthread_cond_broadcast(&g_cond);
    pthread_mutex_unlock(&g_lock);
    for (int i = 0; i < g_n_workers; i++) pthread_join(g_workers[i], NULL);
    g_n_workers = 0;
    atomic_store_explicit(&g_active, 0, memory_order_release);

    pthread_mutex_lock(&g_lock);
    while (g_q_count > 0) {
        job_free(g_q[g_q_head]);
        g_q_head = (g_q_head + 1u) & (JOB_Q_CAP - 1u);
        g_q_count--;
    }
    for (u32 i = 0; i < g_defer_count; i++) job_free(g_defer[i]);
    g_defer_count = 0;
    pthread_mutex_unlock(&g_lock);
}

void d1_precomp_reset_for_test(void) {
    d1_precomp_shutdown();
    pthread_once(&g_init_once, init_sync_and_names);
    pthread_mutex_lock(&g_lock);
    g_q_head = g_q_tail = g_q_count = 0;
    g_defer_count = 0;
    g_in_flight = 0;
    memset(g_pend, 0, sizeof g_pend);
    g_pend_seq = 0;
    memset(g_pend_vs, 0, sizeof g_pend_vs);
    g_pend_vs_seq = 0;
    memset(g_dedup, 0, sizeof g_dedup);
    g_dedup_count = 0;
    memset(g_code_seen, 0, sizeof g_code_seen);
    g_code_seen_count = 0;
    pthread_mutex_unlock(&g_lock);

    atomic_store_explicit(&g_tech_class_id, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_vs_queued, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_ps_paired, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_ps_fallback, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_tech_seen, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_core_tech, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_builtin_tbl, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_dedup, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_dropped, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_invalid, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_inv_vs_hdr, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_inv_vs_code, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_inv_vs_fetch, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_inv_ps_hdr, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_inv_ps_code, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_inv_tech, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_pend_evict, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_xlat_ok, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_xlat_gaps, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_xlat_fail, 0, memory_order_relaxed);
    atomic_store_explicit(&g_st_xlat_us, 0, memory_order_relaxed);
}
