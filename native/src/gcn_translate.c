// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: GCN (PS4) -> SPIR-V shader translator.
//
// Model: one SPIR-V invocation per GCN lane. Every register is a Function-storage u32 variable
// (the driver's compiler promotes them to SSA). 64-bit lane masks (exec, vcc, compare results)
// are kept as "this lane's bit" in bit 0 of the low word, so mask arithmetic (s_and_b64 ...)
// works unchanged and "lane active" is (exec_lo & 1). Memory is read through physical device
// addresses (guest address + mem_offset from push constants); images and samplers need real
// descriptors, so their T#/S# sources are traced back to user data and reported as resources.
// Control flow: straight-line shaders are emitted as-is; shaders with branches run as a block
// dispatcher (a loop around a switch on the block index), which handles any CFG structurally.
#include "gcn_translate.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gcn.h"
#include "spirv.h"

#define MAX_INST 16384
#define MAX_BLOCKS 512

typedef struct {
    GcnInst in;
    uint32_t pc;    // byte offset in its program
    int fetch;      // from the fetch shader
    int leader;     // starts a block (main program only)
} Inst;

enum { PROV_NONE, PROV_USER, PROV_LOAD, PROV_CONST };
typedef struct { int kind; GcnRef ref; int dword; int flat; } Prov;  // flat: block dword + 1, or 0

// Where SGPRs are written and where branches go, by instruction index (see stable()).
struct Flow {
    uint16_t nw[128], w[128][32];
    uint8_t over[128];
    int nedge, edge_over;
    uint16_t e[256][2];
};

typedef struct {
    uint8_t exec_all_ones;  // 1 if exec is strictly guaranteed all-ones (not via s_wqm_b64)
    uint8_t exec_wqm_ones;  // 1 if SPIR-V exec_lo is guaranteed 0xffffffff (includes s_wqm_b64)
    uint64_t ones_lo;       // bit r (0..63): s[r:r+1] guaranteed all-ones
    uint64_t ones_hi;       // bit r-64 (64..107): s[r:r+1] guaranteed all-ones
} ExecState;

typedef struct {
    uint64_t fin[4], small[4], med[4], unit[4];
} FloatClassState;

typedef struct {
    uint64_t lo;   // bit r (0..63): s[r] guaranteed 2x2-quad-uniform
    uint64_t hi;   // bit r-64 (64..127): s[r] guaranteed 2x2-quad-uniform (includes vcc/exec)
    uint8_t scc;   // 1 if scc guaranteed 2x2-quad-uniform
} UnifState;

enum { TERM_FALL, TERM_END, TERM_JUMP, TERM_CBRANCH };
typedef struct {
    int start, end;      // instruction indices [start, end)
    int term;            // TERM_*
    int term_i;          // instruction index of branch/endpgm, or -1
    int succ[2], nsucc;  // block indices (0..nblocks-1), or nblocks for shader exit
    int exec_in;         // legacy (!spv_opt): 1 if exec may have cleared lanes on entry
    ExecState exec_state_in; // exact forward dataflow lattice on entry (spv_opt)
    uint8_t exec_vis;    // visited flag for exact EXEC dataflow meet
    uint8_t must_exp_in; // 1 if every path to this block already ran exp (tgt<=8) with exec_all_ones
    uint16_t user_live_in; // bit k (0..15): s[k] may still hold initial push.user[k] on entry
    FloatClassState fclass_in; // CFG-wide known-finite VGPR classes on entry (spv_opt)
    uint8_t fclass_vis;
    UnifState unif_in;   // CFG-wide 2x2-quad-uniform SGPR/SCC state on entry (spv_opt)
    uint8_t unif_vis;
    uint8_t inline_end;  // 1: pure small TERM_END epilogue cloned inline at predecessors
    uint8_t reach;       // reachable from block 0
} Block;

static int gcnx_vsdebug(void) {
    static _Thread_local int v = -1;
    if (v < 0) v = getenv("GCNX_VSDEBUG") != NULL;
    return v;
}
static int gcnx_debug(void) {
    static _Thread_local int v = -1;
    if (v < 0) v = getenv("GCNX_DEBUG") != NULL;
    return v;
}

typedef struct GcnTranslation {
    Spv m;
    SpvId fn, entry_label;
    SpvWords vars, prolog, body;
    SpvWords* out_sec;          // active emission section (&t->body, &t->prolog, or &t->m.funcs)
    const GcnShaderIn* in;
    GcnShaderOut* out;
    int ps, cs;
    unsigned cs_user_sgprs;
    int no_subgroup;
    struct { int start, sum; unsigned slope; SpvId u, v, z; } sun;
    int spv_opt;                // 1 unless D1_NO_SPV_OPT is set
    int earlyz_opt;             // 1 unless D1_NO_SPV_OPT or D1_NO_EARLYZ_OPT is set
    int struct_ext;             // 1 unless D1_NO_SPV_OPT or D1_NO_STRUCT_EXT is set
    // types
    SpvId t_void, t_bool, t_u32, t_i32, t_f32, t_u64, t_v2f, t_v3f, t_v4f, t_v2u, t_v3u, t_v4u, t_v4i, t_v2i,
        t_v3i, t_fptr_u32, t_psb_u32, t_psb_v2u, t_psb_v4u, t_psb_u64, t_psb_v2f, t_psb_v4f,
        t_pc_u32, t_pc_u64, t_mul_u32, t_mul_i32;
    SpvId c0, c1, cf0, cf1;
    // lazy private helper functions for cold page-table walks
    SpvId fn_load_u32, fn_load_v2u, fn_load_v4u;
    // entry-hoisted push constants & promoted-1D v_row (populated in t->prolog on first use)
    SpvId cached_flat_base, cached_crop_mask, cached_crop_bda;
    SpvId cached_1d_vrow[GCN_MAX_RES];
    // At most one live crop rectangle, local to an emitted GCN block.
    struct { int reuse, slot; SpvId enabled, rect, limit; } crop;
    // registers
    SpvId sgpr[128], vgpr[256], scc, pcvar, itervar;
    Prov prov[128];
    struct Flow* fi;            // decode-only prescan information (NULL for straight-line code)
    int cur_i;                  // index of the instruction being translated
    int exec_dynamic;           // 1 if any reachable instruction modifies exec dynamically
    int may_discard;            // 1 if PS may discard pixels (requires OpKill)
    int emit_kill;              // 1 if PS emits t->exported tracking and SpvOpKill
    int cur_exec_dyn;           // 1 if exec may be non-all-1s at the current instruction
    ExecState cur_exec;         // exact EXEC + all-ones SGPR pair state at current instruction
    uint16_t cur_user_live;     // bit k (0..15): s[k] may still hold initial push.user[k] here
    // CFG-wide conservative float range bitmasks for VGPRs v[0..255]:
    //   fin:   class 1: guaranteed finite (not NaN, not +/-Inf)
    //   small: class 2: guaranteed finite with |x| <= 2^40 (small*small + small is always finite)
    //   med:   class 3: guaranteed finite with |x| <= 2^16 (med*med + med stays in small)
    //   unit:  class 4: guaranteed finite with |x| <= 1.0  (x*unit preserves x's class)
    FloatClassState cur_fclass;
    UnifState cur_unif;         // 2x2-quad-uniformity state of SGPRs and scc at current instruction
    // SGPR spills: v_writelane/v_readlane with a constant lane act as extra scalar registers
    // (allocated lazily only when v_writelane_b32 with a constant lane is encountered)
    SpvId (*lane_var)[64];
    Prov (*lane_prov)[64];
    // interface
    SpvId push_var, iface[96];
    int niface;
    SpvId in_attr[32], out_param[32], out_mrt[8], out_pos, out_clip, out_ptsize, out_layer, out_depth,
        in_fragcoord, in_vertidx, in_instidx, in_frontface, in_sglane, in_wgid, in_lid, lds_var;
    uint32_t lds_dwords;
    int use_quad, use_ballot, use_shuffle, use_1d, use_image_1d, use_storage_img_write, use_clip, use_layer;
    SpvId exported;  // pixel shaders that change exec: did this lane export while active?
    int has_exp;
    SpvId img_var[GCN_MAX_RES], img_type[GCN_MAX_RES], smp_var[GCN_MAX_RES], t_sampler;
    // block structure
    Inst* insts;
    int ninst;
    int* block_of_pc;           // main program pc/4 -> block index (+1), 0 none
    size_t block_of_pc_len;
    Block* blk;
    int nblocks;
    SpvId block_label[MAX_BLOCKS + 1];
    SpvId merge_label;  // switch merge, when dispatching
    SpvId cur_blk;      // label ID of the basic block currently being emitted (for OpPhi predecessors)
    int ended;          // current block already set pc / terminated
    int dispatch;       // nblocks > 1 (shader has branches)
    int structured;     // 1: emit structured OpSelectionMerge/OpLoopMerge instead of OpSwitch
    int has_loops;      // 1: structured CFG contains at least one loop
    int cfg_has_loops;  // 1: CFG contains at least one reachable back-edge
} T;

// ------------------------------------------------------------------------------------------
// emission helpers
static SpvId emit(T* t, uint32_t op, SpvId type, int n, ...) {
    uint32_t w[16];
    int k = 0;
    SpvId id = spv_id(&t->m);
    w[k++] = type;
    w[k++] = id;
    va_list a;
    va_start(a, n);
    for (int i = 0; i < n; i++) w[k++] = va_arg(a, uint32_t);
    va_end(a);
    spv_emit(t->out_sec, op, w, k);
    return id;
}
static void emitv(T* t, uint32_t op, int n, ...) {
    uint32_t w[16];
    va_list a;
    va_start(a, n);
    for (int i = 0; i < n; i++) w[i] = va_arg(a, uint32_t);
    va_end(a);
    if (op == SpvOpLabel && n >= 1) t->cur_blk = w[0];
    spv_emit(t->out_sec, op, w, n);
}
static SpvId ext(T* t, SpvId type, uint32_t inst, int n, ...) {
    uint32_t w[8];
    int k = 0;
    SpvId id = spv_id(&t->m);
    w[k++] = type;
    w[k++] = id;
    w[k++] = t->m.glsl;
    w[k++] = inst;
    va_list a;
    va_start(a, n);
    for (int i = 0; i < n; i++) w[k++] = va_arg(a, uint32_t);
    va_end(a);
    spv_emit(t->out_sec, SpvOpExtInst, w, k);
    return id;
}
static SpvId ku(T* t, uint32_t v) { return spv_const_u32(&t->m, v); }
static SpvId kf(T* t, float v) { return spv_const_f32(&t->m, v); }
static SpvId ki(T* t, int32_t v) { return spv_const_i32(&t->m, v); }
static SpvId F(T* t, SpvId u) { return emit(t, SpvOpBitcast, t->t_f32, 1, u); }
static SpvId U(T* t, SpvId f) { return emit(t, SpvOpBitcast, t->t_u32, 1, f); }
static SpvId I(T* t, SpvId u) { return emit(t, SpvOpBitcast, t->t_i32, 1, u); }
static SpvId UI(T* t, SpvId i) { return emit(t, SpvOpBitcast, t->t_u32, 1, i); }
static SpvId sel(T* t, SpvId type, SpvId c, SpvId a, SpvId b) { return emit(t, SpvOpSelect, type, 3, c, a, b); }
static SpvId b2u(T* t, SpvId b) { return sel(t, t->t_u32, b, t->c1, t->c0); }
static SpvId bit0(T* t, SpvId u) {  // u32 -> bool (bit 0)
    return emit(t, SpvOpINotEqual, t->t_bool, 2, emit(t, SpvOpBitwiseAnd, t->t_u32, 2, u, t->c1), t->c0);
}

static SpvId global_var(T* t, SpvId type, uint32_t sc, int iface) {
    SpvId id = spv_id(&t->m);
    SPV_OP(&t->m.globals, SpvOpVariable, spv_ptr(&t->m, sc, type), id, sc);
    if (iface && t->niface < (int)(sizeof t->iface / sizeof *t->iface)) t->iface[t->niface++] = id;
    return id;
}
static void deco(T* t, SpvId id, uint32_t d, int n, ...) {
    uint32_t w[4] = {id, d};
    va_list a;
    va_start(a, n);
    for (int i = 0; i < n; i++) w[2 + i] = va_arg(a, uint32_t);
    va_end(a);
    spv_emit(&t->m.decos, SpvOpDecorate, w, 2 + n);
}

// ------------------------------------------------------------------------------------------
// registers
static SpvId reg_var(T* t, SpvId* slot, SpvId init) {
    if (!*slot) {
        *slot = spv_id(&t->m);
        SPV_OP(&t->vars, SpvOpVariable, t->t_pc_u32, *slot, SpvStorageFunction, init ? init : t->c0);
    }
    return *slot;
}
static SpvId sreg(T* t, unsigned i) {
    unsigned r = i & 127;
    SpvId init = (t->spv_opt && (r == 126 || r == 127)) ? ku(t, 0xffffffff) : 0;
    return reg_var(t, &t->sgpr[r], init);
}
static SpvId vreg(T* t, unsigned i) { return reg_var(t, &t->vgpr[i & 255], 0); }
static SpvId ld(T* t, SpvId var) { return emit(t, SpvOpLoad, t->t_u32, 1, var); }
static void st(T* t, SpvId var, SpvId v) { emitv(t, SpvOpStore, 2, var, v); }

static void mark_user_read(T* t, unsigned i) {
    if (i < 16 && (t->cur_user_live & (1u << i)))
        t->out->raw_user_mask |= (uint16_t)(1u << i);
}
static void mark_user_vsharp(T* t, unsigned s) {
    for (unsigned k = 0; k < 4; k++) mark_user_read(t, s + k);
}
static SpvId sget(T* t, unsigned i) {
    mark_user_read(t, i);
    return ld(t, sreg(t, i));
}
static void sset(T* t, unsigned i, SpvId v) {
    if (i < 16) t->cur_user_live &= (uint16_t)~(1u << i);
    if (i < 128) t->prov[i].kind = PROV_NONE;
    if (i == 124 || i <= 107 || i == 126 || i == 127) st(t, sreg(t, i), v);
}
// Provenance is tracked in program order. With branches, the value a register holds when an
// instruction runs can come from another write than the last one before it in the program:
// a write after it reaching it around a loop, or an earlier one when the last write sits on a
// path that can be jumped over. Loads through such a register are not flattened.
static int stable(T* t, unsigned s) {
    const struct Flow* f = t->fi;
    if (!f || !t->dispatch || s >= 128) return 1;
    if (f->over[s] || f->edge_over) return 0;
    int P = t->cur_i, D = -1;
    for (int k = 0; k < f->nw[s]; k++) {
        int q = f->w[s][k];
        if (q < P) { if (q > D) D = q; continue; }
        for (int e = 0; e < f->nedge; e++)  // a back edge from at or after q to at or before P
            if (f->e[e][0] >= q && f->e[e][1] <= P) return 0;
    }
    if (D >= 0)
        for (int e = 0; e < f->nedge; e++)  // a jump over the last write
            if (f->e[e][0] < D && f->e[e][1] > D && f->e[e][1] <= P) return 0;
    return 1;
}
static SpvId scc_get(T* t) { return ld(t, reg_var(t, &t->scc, 0)); }
static void scc_set(T* t, SpvId b) { st(t, reg_var(t, &t->scc, 0), b2u(t, b)); }

static int vbit_get(const uint64_t m[4], unsigned r) { return (int)((m[r >> 6] >> (r & 63)) & 1u); }
static void vbit_set(uint64_t m[4], unsigned r, int v) {
    if (v) m[r >> 6] |= 1ull << (r & 63);
    else m[r >> 6] &= ~(1ull << (r & 63));
}
static int fc_get(const FloatClassState* fc, unsigned r) {
    r &= 255;
    if (vbit_get(fc->unit, r)) return 4;
    if (vbit_get(fc->med, r)) return 3;
    if (vbit_get(fc->small, r)) return 2;
    if (vbit_get(fc->fin, r)) return 1;
    return 0;
}
static void fc_set(FloatClassState* fc, unsigned r, int cls) {
    r &= 255;
    vbit_set(fc->fin, r, cls >= 1);
    vbit_set(fc->small, r, cls >= 2);
    vbit_set(fc->med, r, cls >= 3);
    vbit_set(fc->unit, r, cls >= 4);
}
static void fc_clear(FloatClassState* fc, unsigned r) { fc_set(fc, r, 0); }
static int vreg_fclass(const T* t, unsigned r) { return fc_get(&t->cur_fclass, r); }
static void vreg_set_fclass(T* t, unsigned r, int cls) { fc_set(&t->cur_fclass, r, cls); }
static void vreg_clear_fclass(T* t, unsigned r) { fc_clear(&t->cur_fclass, r); }

static int unif_get(const UnifState* st, unsigned r) {
    if (r < 64) return (int)((st->lo >> r) & 1u);
    if (r < 128) return (int)((st->hi >> (r - 64)) & 1u);
    return 0;
}
static void unif_set(UnifState* st, unsigned r, int u) {
    if (r < 64) {
        if (u) st->lo |= 1ull << r;
        else st->lo &= ~(1ull << r);
    } else if (r < 128) {
        if (u) st->hi |= 1ull << (r - 64);
        else st->hi &= ~(1ull << (r - 64));
    }
}
static void unif_set_range(UnifState* st, unsigned sd, unsigned w, int u) {
    for (unsigned k = 0; k < w && sd + k < 128; k++) unif_set(st, sd + k, u);
}
static int src_is_unif(const UnifState* st, unsigned s, int is64) {
    if (s == 128 || (s >= 129 && s <= 208) || (s >= 240 && s <= 247) || s == 255) return 1;
    if (s == 251) return unif_get(st, 106);
    if (s == 252) return unif_get(st, 126);
    if (s == 253) return st->scc;
    if (s <= 107 || s == 124 || s == 126 || s == 127) {
        if (!unif_get(st, s)) return 0;
        if (is64 && s < 127) return unif_get(st, s + 1);
        return 1;
    }
    return 0;
}

static int ones_get(const ExecState* st, unsigned r) {
    if (r < 64) return (int)((st->ones_lo >> r) & 1u);
    if (r < 128) return (int)((st->ones_hi >> (r - 64)) & 1u);
    return 0;
}
static void ones_set(ExecState* st, unsigned r) {
    if (r <= 102) {
        if (r < 64) st->ones_lo |= 1ull << r;
        else st->ones_hi |= 1ull << (r - 64);
    } else if (r == 106) {
        st->ones_hi |= 1ull << (106 - 64);
    }
}
static void ones_clear_bit(ExecState* st, unsigned r) {
    if (r < 64) st->ones_lo &= ~(1ull << r);
    else if (r < 128) st->ones_hi &= ~(1ull << (r - 64));
}
// Clear every SGPR pair (r, r+1) overlapping [sd, sd + w).
static void ones_clear_range(ExecState* st, unsigned sd, unsigned w) {
    if (!w) return;
    unsigned lo = sd > 0 ? sd - 1 : 0;
    unsigned hi = sd + w - 1;
    if (hi > 127) hi = 127;
    for (unsigned r = lo; r <= hi; r++) ones_clear_bit(st, r);
}
static int is_pair_all_ones(const ExecState* st, unsigned s) {
    if (s == 193) return 1;  // inline -1 sign-extends to 0xffffffff_ffffffff
    if (s == 126) return st->exec_all_ones;
    if (s <= 102 || s == 106) return ones_get(st, s);
    return 0;
}

static SpvId lane_active(T* t) {
    if (!t->cur_exec_dyn) return spv_const_bool(&t->m, 1);
    return bit0(t, sget(t, 126));
}
static void vset(T* t, unsigned i, SpvId v) {
    SpvId var = vreg(t, i);
    if (t->cur_exec_dyn) {
        if (t->out->n_exec_sel < UINT16_MAX) t->out->n_exec_sel++;
        v = sel(t, t->t_u32, lane_active(t), v, ld(t, var));
    }
    st(t, var, v);
    vreg_clear_fclass(t, i);
}
// a lane-mask result (v_cmp, carry): this lane's bit, 0 when inactive
static void mask_set(T* t, unsigned sd, SpvId b) {
    if (t->cur_exec_dyn) b = emit(t, SpvOpLogicalAnd, t->t_bool, 2, b, lane_active(t));
    sset(t, sd, b2u(t, b));
    sset(t, sd + 1, t->c0);
}

static const float FCONST[8] = {0.5f, -0.5f, 1.0f, -1.0f, 2.0f, -2.0f, 4.0f, -4.0f};

static uint32_t f32_to_u32(float f) {
    uint32_t u;
    memcpy(&u, &f, 4);
    return u;
}
static int src_const_u32(unsigned s, uint32_t lit, uint32_t* out) {
    if (s == 128) { *out = 0; return 1; }
    if (s >= 129 && s <= 192) { *out = s - 128; return 1; }
    if (s >= 193 && s <= 208) { *out = (uint32_t)-(int)(s - 192); return 1; }
    if (s >= 240 && s <= 247) { *out = f32_to_u32(FCONST[s - 240]); return 1; }
    if (s == 255) { *out = lit; return 1; }
    return 0;
}
static int is_const_nonzero_finite_f32(unsigned s, uint32_t lit) {
    uint32_t u;
    if (!src_const_u32(s, lit, &u)) return 0;
    uint32_t mag = u & 0x7fffffffu;
    return mag != 0 && (mag & 0x7f800000u) != 0x7f800000u;
}
static int is_const_zero_f32(unsigned s, uint32_t lit) {
    uint32_t u;
    if (!src_const_u32(s, lit, &u)) return 0;
    return (u & 0x7fffffffu) == 0;
}
static int u32_bits_f32_class(uint32_t u) {
    if ((u & 0x7f800000u) == 0x7f800000u) return 0;  // Inf or NaN
    uint32_t mag = u & 0x7fffffffu;
    if (mag <= 0x3f800000u) return 4;  // |x| <= 1.0
    if (mag <= 0x47800000u) return 3;  // |x| <= 2^16
    if (mag <= 0x53800000u) return 2;  // |x| <= 2^40
    return 1;
}
static int fc_src_class(const FloatClassState* fc, unsigned s, uint32_t lit) {
    uint32_t u;
    if (src_const_u32(s, lit, &u)) return u32_bits_f32_class(u);
    if (s >= 256 && s < 512) return fc_get(fc, s - 256);
    return 0;
}
static int src_f32_class(const T* t, unsigned s, uint32_t lit) {
    return fc_src_class(&t->cur_fclass, s, lit);
}

// a 9-bit source operand as u32
static SpvId src(T* t, unsigned s, uint32_t lit) {
    if (s >= 256) return ld(t, vreg(t, s - 256));
    if (s <= 107 || s == 124 || s == 126 || s == 127) return sget(t, s);
    if (s == 128) return t->c0;
    if (s >= 129 && s <= 192) return ku(t, s - 128);
    if (s >= 193 && s <= 208) return ku(t, (uint32_t)-(int)(s - 192));
    if (s >= 240 && s <= 247)
        return t->spv_opt ? ku(t, f32_to_u32(FCONST[s - 240])) : U(t, kf(t, FCONST[s - 240]));
    if (s == 251) return b2u(t, emit(t, SpvOpLogicalNot, t->t_bool, 1, bit0(t, sget(t, 106))));
    if (s == 252) return b2u(t, emit(t, SpvOpLogicalNot, t->t_bool, 1, bit0(t, sget(t, 126))));
    if (s == 253) return scc_get(t);
    if (s == 255) return ku(t, lit);
    return t->c0;
}

static void unsupported(T* t, const char* name) {
    t->out->unsupported++;
    if (!name) name = "?";
    if (!strstr(t->out->unsupported_list, name)) {
        size_t l = strlen(t->out->unsupported_list);
        snprintf(t->out->unsupported_list + l, sizeof t->out->unsupported_list - l, "%s%s", l ? " " : "", name);
    }
}

// ------------------------------------------------------------------------------------------
// memory (physical addresses)
static SpvId push_mem_table(T* t) {
    SpvId p = emit(t, SpvOpAccessChain, spv_ptr(&t->m, SpvStoragePushConstant, t->t_u64), 2, t->push_var, ku(t, 0));
    return emit(t, SpvOpLoad, t->t_u64, 1, p);
}
static SpvId psb_load(T* t, SpvId dev_addr, SpvId elem_type, SpvId psb_elem_ptr, uint32_t align) {
    SpvId p = emit(t, SpvOpConvertUToPtr, psb_elem_ptr, 1, dev_addr);
    return emit(t, SpvOpLoad, elem_type, 3, p, SpvMemoryAccessAligned, align);
}
// guest address -> device address through the page table
static SpvId mem_xlate(T* t, SpvId g) {
    // An address past the page table's reach (a bad descriptor, a stray pointer) would wrap
    // around the table and land far outside any buffer: the GPU faults and hangs. Send it to the
    // zero page instead (page 0 is never guest memory).
    SpvId far = emit(t, SpvOpINotEqual, t->t_bool, 2,
                     emit(t, SpvOpShiftRightLogical, t->t_u64, 2, g, ku(t, GCN_MEM_PAGE_SHIFT + 21)), spv_const_u64(&t->m, 0));
    g = sel(t, t->t_u64, far, emit(t, SpvOpBitwiseAnd, t->t_u64, 2, g, spv_const_u64(&t->m, (1u << GCN_MEM_PAGE_SHIFT) - 4)), g);
    SpvId idx = emit(t, SpvOpShiftRightLogical, t->t_u64, 2, g, ku(t, GCN_MEM_PAGE_SHIFT));
    if (!t->spv_opt)
        idx = emit(t, SpvOpBitwiseAnd, t->t_u64, 2, idx, spv_const_u64(&t->m, GCN_MEM_PAGES - 1));
    SpvId ea = emit(t, SpvOpIAdd, t->t_u64, 2, push_mem_table(t), emit(t, SpvOpShiftLeftLogical, t->t_u64, 2, idx, ku(t, 3)));
    SpvId off = psb_load(t, ea, t->t_u64, t->t_psb_u64, 8);
    return emit(t, SpvOpIAdd, t->t_u64, 2, g, off);
}
// Lazy private SPIR-V helper functions for cold page-table walks (emitted once per module before main).
// Marked DontInline so the driver does not inline the cold page-table fallback back into every hot load.
static SpvId get_fn_load_u32(T* t) {
    if (!t->fn_load_u32) t->fn_load_u32 = spv_id(&t->m);
    return t->fn_load_u32;
}
static SpvId get_fn_load_v2u(T* t) {
    get_fn_load_u32(t);
    if (!t->fn_load_v2u) t->fn_load_v2u = spv_id(&t->m);
    return t->fn_load_v2u;
}
static SpvId get_fn_load_v4u(T* t) {
    get_fn_load_u32(t);
    if (!t->fn_load_v4u) t->fn_load_v4u = spv_id(&t->m);
    return t->fn_load_v4u;
}
static void emit_helper_vec_load(T* t, SpvId fn_id, SpvId vec_t, SpvId psb_vec_ptr, int n, const char* name) {
    SpvId ft = spv_func_type1(&t->m, vec_t, t->t_u64);
    SPV_OP(t->out_sec, SpvOpFunction, vec_t, fn_id, SpvFunctionControlDontInline, ft);
    SpvId g = emit(t, SpvOpFunctionParameter, t->t_u64, 0);
    SpvId l_entry = spv_id(&t->m), l_fast = spv_id(&t->m), l_slow = spv_id(&t->m), l_merge = spv_id(&t->m);
    emitv(t, SpvOpLabel, 1, l_entry);
    uint64_t page_sz = 1ull << GCN_MEM_PAGE_SHIFT;
    SpvId page_off = emit(t, SpvOpBitwiseAnd, t->t_u64, 2, g, spv_const_u64(&t->m, page_sz - 1));
    SpvId same_page = emit(t, SpvOpULessThanEqual, t->t_bool, 2, page_off, spv_const_u64(&t->m, page_sz - (uint64_t)n * 4));
    emitv(t, SpvOpSelectionMerge, 2, l_merge, 0);
    emitv(t, SpvOpBranchConditional, 3, same_page, l_fast, l_slow);
    emitv(t, SpvOpLabel, 1, l_fast);
    SpvId vf = psb_load(t, mem_xlate(t, g), vec_t, psb_vec_ptr, 4);
    emitv(t, SpvOpBranch, 1, l_merge);
    emitv(t, SpvOpLabel, 1, l_slow);
    SpvId sv[4];
    for (int i = 0; i < n; i++) {
        SpvId ai = i ? emit(t, SpvOpIAdd, t->t_u64, 2, g, spv_const_u64(&t->m, (uint64_t)i * 4)) : g;
        sv[i] = emit(t, SpvOpFunctionCall, t->t_u32, 2, t->fn_load_u32, ai);
    }
    SpvId vs = (n == 4) ? emit(t, SpvOpCompositeConstruct, vec_t, 4, sv[0], sv[1], sv[2], sv[3])
                        : emit(t, SpvOpCompositeConstruct, vec_t, 2, sv[0], sv[1]);
    emitv(t, SpvOpBranch, 1, l_merge);
    emitv(t, SpvOpLabel, 1, l_merge);
    SpvId res = emit(t, SpvOpPhi, vec_t, 4, vf, l_fast, vs, l_slow);
    emitv(t, SpvOpReturnValue, 1, res);
    spv_emit0(t->out_sec, SpvOpFunctionEnd);
    spv_name(&t->m, fn_id, name);
}
static void emit_helper_funcs(T* t) {
    if (!t->fn_load_u32) return;
    SpvWords* prev = t->out_sec;
    t->out_sec = &t->m.funcs;
    {
        SpvId ft = spv_func_type1(&t->m, t->t_u32, t->t_u64);
        SPV_OP(t->out_sec, SpvOpFunction, t->t_u32, t->fn_load_u32, SpvFunctionControlDontInline, ft);
        SpvId g = emit(t, SpvOpFunctionParameter, t->t_u64, 0);
        SpvId l_entry = spv_id(&t->m);
        emitv(t, SpvOpLabel, 1, l_entry);
        SpvId v = psb_load(t, mem_xlate(t, g), t->t_u32, t->t_psb_u32, 4);
        emitv(t, SpvOpReturnValue, 1, v);
        spv_emit0(t->out_sec, SpvOpFunctionEnd);
        spv_name(&t->m, t->fn_load_u32, "mem_load_u32");
    }
    if (t->fn_load_v2u)
        emit_helper_vec_load(t, t->fn_load_v2u, t->t_v2u, t->t_psb_v2u, 2, "mem_load_v2u");
    if (t->fn_load_v4u)
        emit_helper_vec_load(t, t->fn_load_v4u, t->t_v4u, t->t_psb_v4u, 4, "mem_load_v4u");
    t->out_sec = prev;
}
static SpvId addr64(T* t, SpvId lo, SpvId hi) {
    SpvId l = emit(t, SpvOpUConvert, t->t_u64, 1, lo);
    SpvId h = emit(t, SpvOpUConvert, t->t_u64, 1, hi);
    h = emit(t, SpvOpShiftLeftLogical, t->t_u64, 2, h, spv_const_u32(&t->m, 32));
    return emit(t, SpvOpBitwiseOr, t->t_u64, 2, l, h);
}
// Load `n` contiguous u32 dwords from an already-translated, 4-byte-aligned device address
// using coalesced v4u/v2u/u32 loads (Aligned 4 is always safe on NVIDIA Ampere).
static void mem_load_dev_n(T* t, SpvId dev_addr, int n, SpvId* vals) {
    int i = 0;
    while (i + 4 <= n) {
        SpvId a = i ? emit(t, SpvOpIAdd, t->t_u64, 2, dev_addr, spv_const_u64(&t->m, (uint64_t)i * 4)) : dev_addr;
        SpvId v = psb_load(t, a, t->t_v4u, t->t_psb_v4u, 4);
        for (int k = 0; k < 4; k++) vals[i + k] = emit(t, SpvOpCompositeExtract, t->t_u32, 2, v, (uint32_t)k);
        i += 4;
    }
    if (i + 2 <= n) {
        SpvId a = i ? emit(t, SpvOpIAdd, t->t_u64, 2, dev_addr, spv_const_u64(&t->m, (uint64_t)i * 4)) : dev_addr;
        SpvId v = psb_load(t, a, t->t_v2u, t->t_psb_v2u, 4);
        vals[i] = emit(t, SpvOpCompositeExtract, t->t_u32, 2, v, 0);
        vals[i + 1] = emit(t, SpvOpCompositeExtract, t->t_u32, 2, v, 1);
        i += 2;
    }
    if (i < n) {
        SpvId a = i ? emit(t, SpvOpIAdd, t->t_u64, 2, dev_addr, spv_const_u64(&t->m, (uint64_t)i * 4)) : dev_addr;
        vals[i] = psb_load(t, a, t->t_u32, t->t_psb_u32, 4);
    }
}
static void mem_load_direct_n(T* t, SpvId dev_base, uint32_t byte_off, int n, SpvId* vals) {
    SpvId a = byte_off ? emit(t, SpvOpIAdd, t->t_u64, 2, dev_base, spv_const_u64(&t->m, byte_off)) : dev_base;
    mem_load_dev_n(t, a, n, vals);
}
static SpvId mem_load_addr(T* t, SpvId aligned_guest) {
    if (t->spv_opt)
        return emit(t, SpvOpFunctionCall, t->t_u32, 2, get_fn_load_u32(t), aligned_guest);
    SpvId p = emit(t, SpvOpConvertUToPtr, t->t_psb_u32, 1, mem_xlate(t, aligned_guest));
    return emit(t, SpvOpLoad, t->t_u32, 3, p, SpvMemoryAccessAligned, 4);
}
// Coalesced multi-dword guest load from an already-aligned guest address: translates the 16 KiB
// page ONCE when all `n` dwords fit in a single page, falling back to per-dword mem_xlate() only
// on a rare page straddle.
static void mem_load_aligned_n(T* t, SpvId g, int n, SpvId* vals) {
    if (n <= 1) { vals[0] = mem_load_addr(t, g); return; }
    if (t->spv_opt) {
        int i = 0;
        while (i < n) {
            int w = (i + 4 <= n) ? 4 : (i + 2 <= n) ? 2 : 1;
            SpvId a = i ? emit(t, SpvOpIAdd, t->t_u64, 2, g, spv_const_u64(&t->m, (uint64_t)i * 4)) : g;
            SpvId ct = (w == 4) ? t->t_v4u : (w == 2) ? t->t_v2u : t->t_u32;
            SpvId fn = (w == 4) ? get_fn_load_v4u(t) : (w == 2) ? get_fn_load_v2u(t) : get_fn_load_u32(t);
            SpvId v = emit(t, SpvOpFunctionCall, ct, 2, fn, a);
            if (w == 1) vals[i++] = v;
            else {
                for (int k = 0; k < w; k++)
                    vals[i++] = emit(t, SpvOpCompositeExtract, t->t_u32, 2, v, (uint32_t)k);
            }
        }
        return;
    }
    uint64_t page_sz = 1ull << GCN_MEM_PAGE_SHIFT;
    SpvId page_off = emit(t, SpvOpBitwiseAnd, t->t_u64, 2, g, spv_const_u64(&t->m, page_sz - 1));
    SpvId same_page = emit(t, SpvOpULessThanEqual, t->t_bool, 2, page_off, spv_const_u64(&t->m, page_sz - (uint64_t)n * 4));
    SpvId l_fast = spv_id(&t->m), l_slow = spv_id(&t->m), l_merge = spv_id(&t->m);
    emitv(t, SpvOpSelectionMerge, 2, l_merge, 0);
    emitv(t, SpvOpBranchConditional, 3, same_page, l_fast, l_slow);
    emitv(t, SpvOpLabel, 1, l_fast);
    SpvId fv[16];
    mem_load_dev_n(t, mem_xlate(t, g), n, fv);
    emitv(t, SpvOpBranch, 1, l_merge);
    emitv(t, SpvOpLabel, 1, l_slow);
    SpvId sv[16];
    for (int i = 0; i < n; i++) {
        SpvId ai = i ? emit(t, SpvOpIAdd, t->t_u64, 2, g, spv_const_u64(&t->m, (uint64_t)i * 4)) : g;
        sv[i] = mem_load_addr(t, ai);
    }
    emitv(t, SpvOpBranch, 1, l_merge);
    emitv(t, SpvOpLabel, 1, l_merge);
    for (int i = 0; i < n; i++) vals[i] = emit(t, SpvOpPhi, t->t_u32, 4, fv[i], l_fast, sv[i], l_slow);
}
static SpvId mem_addr_add_u32(T* t, SpvId base, SpvId byte_off) {
    if (t->spv_opt && byte_off == t->c0) return base;
    return emit(t, SpvOpIAdd, t->t_u64, 2, base, emit(t, SpvOpUConvert, t->t_u64, 1, byte_off));
}
static SpvId mem_addr_add_const(T* t, SpvId base, uint32_t const_off) {
    if (!const_off) return base;
    return emit(t, SpvOpIAdd, t->t_u64, 2, base, spv_const_u64(&t->m, const_off));
}
static void mem_load_n(T* t, SpvId a64, SpvId byte_off, int n, SpvId* vals) {
    SpvId g = mem_addr_add_u32(t, a64, byte_off);
    g = emit(t, SpvOpBitwiseAnd, t->t_u64, 2, g, spv_const_u64(&t->m, ~3ull));
    mem_load_aligned_n(t, g, n, vals);
}
static void mem_load_const_n(T* t, SpvId a64, uint32_t const_off, int n, SpvId* vals) {
    SpvId g;
    if (t->spv_opt && (const_off & 3u) == 0) {
        g = emit(t, SpvOpBitwiseAnd, t->t_u64, 2, a64, spv_const_u64(&t->m, ~3ull));
        g = mem_addr_add_const(t, g, const_off);
    } else {
        g = t->spv_opt ? mem_addr_add_const(t, a64, const_off)
                       : emit(t, SpvOpIAdd, t->t_u64, 2, a64, emit(t, SpvOpUConvert, t->t_u64, 1, ku(t, const_off)));
        g = emit(t, SpvOpBitwiseAnd, t->t_u64, 2, g, spv_const_u64(&t->m, ~3ull));
    }
    mem_load_aligned_n(t, g, n, vals);
}
// Decode V# base address (w0, w1). When direct_vsharp=1, bit 47 (w1 & 0x8000) is a wavefront-uniform
// SGPR flag indicating that bits 46:0 already hold a direct Vulkan buffer device address.
static void vsharp_decode(T* t, SpvId w0, SpvId w1, SpvId* out_base, SpvId* out_is_direct) {
    if (!t->in->direct_vsharp) {
        *out_base = addr64(t, w0, emit(t, SpvOpBitwiseAnd, t->t_u32, 2, w1, ku(t, 0xffff)));
        *out_is_direct = 0;
        return;
    }
    SpvId hi = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, w1, ku(t, 0x7fff));
    SpvId flag = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, w1, ku(t, 0x8000));
    *out_base = addr64(t, w0, hi);
    *out_is_direct = emit(t, SpvOpINotEqual, t->t_bool, 2, flag, t->c0);
}
static void mem_load_vsharp_aligned_n(T* t, SpvId g, SpvId is_direct, int n, SpvId* vals) {
    if (!is_direct) { mem_load_aligned_n(t, g, n, vals); return; }
    if (t->spv_opt) {
        // Chunk into v4u/v2u/u32 so l_dir does coalesced vector loads, l_tbl calls outlined
        // private helper functions (zero inline mem_xlate bloat), and l_merge needs only 1 Phi per chunk.
        int nch = 0, ch_off[6], ch_w[6];
        SpvId ch_t[6];
        for (int i = 0; i < n; ) {
            int w = (i + 4 <= n) ? 4 : (i + 2 <= n) ? 2 : 1;
            ch_off[nch] = i * 4;
            ch_w[nch] = w;
            ch_t[nch] = (w == 4) ? t->t_v4u : (w == 2) ? t->t_v2u : t->t_u32;
            nch++;
            i += w;
        }
        SpvId l_dir = spv_id(&t->m), l_tbl = spv_id(&t->m), l_merge = spv_id(&t->m);
        emitv(t, SpvOpSelectionMerge, 2, l_merge, 0);
        emitv(t, SpvOpBranchConditional, 3, is_direct, l_dir, l_tbl);
        emitv(t, SpvOpLabel, 1, l_dir);
        SpvId dv[6];
        for (int c = 0; c < nch; c++) {
            SpvId a = ch_off[c] ? emit(t, SpvOpIAdd, t->t_u64, 2, g, spv_const_u64(&t->m, (uint64_t)ch_off[c])) : g;
            SpvId pt = (ch_w[c] == 4) ? t->t_psb_v4u : (ch_w[c] == 2) ? t->t_psb_v2u : t->t_psb_u32;
            dv[c] = psb_load(t, a, ch_t[c], pt, 4);
        }
        emitv(t, SpvOpBranch, 1, l_merge);
        emitv(t, SpvOpLabel, 1, l_tbl);
        // Cold fallback (<0.1% when direct_vsharp=1): call leaf DontInline mem_load_u32 so the
        // shader keeps a single 1-return-register leaf helper (lowest NVIDIA SM 86 register pressure).
        SpvId tv[6];
        for (int c = 0; c < nch; c++) {
            SpvId a = ch_off[c] ? emit(t, SpvOpIAdd, t->t_u64, 2, g, spv_const_u64(&t->m, (uint64_t)ch_off[c])) : g;
            if (ch_w[c] == 1) {
                tv[c] = emit(t, SpvOpFunctionCall, t->t_u32, 2, get_fn_load_u32(t), a);
            } else {
                SpvId sv[4];
                for (int k = 0; k < ch_w[c]; k++) {
                    SpvId ak = k ? emit(t, SpvOpIAdd, t->t_u64, 2, a, spv_const_u64(&t->m, (uint64_t)k * 4)) : a;
                    sv[k] = emit(t, SpvOpFunctionCall, t->t_u32, 2, get_fn_load_u32(t), ak);
                }
                tv[c] = (ch_w[c] == 4) ? emit(t, SpvOpCompositeConstruct, t->t_v4u, 4, sv[0], sv[1], sv[2], sv[3])
                                       : emit(t, SpvOpCompositeConstruct, t->t_v2u, 2, sv[0], sv[1]);
            }
        }
        emitv(t, SpvOpBranch, 1, l_merge);
        emitv(t, SpvOpLabel, 1, l_merge);
        SpvId mv[6];
        for (int c = 0; c < nch; c++)
            mv[c] = emit(t, SpvOpPhi, ch_t[c], 4, dv[c], l_dir, tv[c], l_tbl);
        int out_i = 0;
        for (int c = 0; c < nch; c++) {
            if (ch_w[c] == 1) vals[out_i++] = mv[c];
            else {
                for (int k = 0; k < ch_w[c]; k++)
                    vals[out_i++] = emit(t, SpvOpCompositeExtract, t->t_u32, 2, mv[c], (uint32_t)k);
            }
        }
        return;
    }
    SpvId l_dir = spv_id(&t->m), l_tbl = spv_id(&t->m), l_merge = spv_id(&t->m);
    emitv(t, SpvOpSelectionMerge, 2, l_merge, 0);
    emitv(t, SpvOpBranchConditional, 3, is_direct, l_dir, l_tbl);
    emitv(t, SpvOpLabel, 1, l_dir);
    SpvId dv[16];
    mem_load_dev_n(t, g, n, dv);
    SpvId dir_end = t->cur_blk;
    emitv(t, SpvOpBranch, 1, l_merge);
    emitv(t, SpvOpLabel, 1, l_tbl);
    SpvId tv[16];
    mem_load_aligned_n(t, g, n, tv);
    SpvId tbl_end = t->cur_blk;
    emitv(t, SpvOpBranch, 1, l_merge);
    emitv(t, SpvOpLabel, 1, l_merge);
    for (int i = 0; i < n; i++) vals[i] = emit(t, SpvOpPhi, t->t_u32, 4, dv[i], dir_end, tv[i], tbl_end);
}
static void mem_load_vsharp_n(T* t, SpvId base, SpvId is_direct, SpvId byte_off, int n, SpvId* vals) {
    SpvId g = mem_addr_add_u32(t, base, byte_off);
    g = emit(t, SpvOpBitwiseAnd, t->t_u64, 2, g, spv_const_u64(&t->m, ~3ull));
    mem_load_vsharp_aligned_n(t, g, is_direct, n, vals);
}
static void mem_load_vsharp_const_n(T* t, SpvId base, SpvId is_direct, uint32_t const_off, int n, SpvId* vals) {
    SpvId g;
    if (t->spv_opt && (const_off & 3u) == 0) {
        g = emit(t, SpvOpBitwiseAnd, t->t_u64, 2, base, spv_const_u64(&t->m, ~3ull));
        g = mem_addr_add_const(t, g, const_off);
    } else {
        g = t->spv_opt ? mem_addr_add_const(t, base, const_off)
                       : emit(t, SpvOpIAdd, t->t_u64, 2, base, emit(t, SpvOpUConvert, t->t_u64, 1, ku(t, const_off)));
        g = emit(t, SpvOpBitwiseAnd, t->t_u64, 2, g, spv_const_u64(&t->m, ~3ull));
    }
    mem_load_vsharp_aligned_n(t, g, is_direct, n, vals);
}
static SpvId mem_load_vsharp_addr(T* t, SpvId aligned_addr, SpvId is_direct) {
    if (!is_direct) return mem_load_addr(t, aligned_addr);
    SpvId l_dir = spv_id(&t->m), l_tbl = spv_id(&t->m), l_merge = spv_id(&t->m);
    emitv(t, SpvOpSelectionMerge, 2, l_merge, 0);
    emitv(t, SpvOpBranchConditional, 3, is_direct, l_dir, l_tbl);
    emitv(t, SpvOpLabel, 1, l_dir);
    SpvId vd = psb_load(t, aligned_addr, t->t_u32, t->t_psb_u32, 4);
    SpvId dir_end = t->cur_blk;
    emitv(t, SpvOpBranch, 1, l_merge);
    emitv(t, SpvOpLabel, 1, l_tbl);
    SpvId vt = mem_load_addr(t, aligned_addr);
    SpvId tbl_end = t->cur_blk;
    emitv(t, SpvOpBranch, 1, l_merge);
    emitv(t, SpvOpLabel, 1, l_merge);
    return emit(t, SpvOpPhi, t->t_u32, 4, vd, dir_end, vt, tbl_end);
}
static void psb_store(T* t, SpvId dev_addr, SpvId val, SpvId psb_elem_ptr, uint32_t align) {
    SpvId p = emit(t, SpvOpConvertUToPtr, psb_elem_ptr, 1, dev_addr);
    emitv(t, SpvOpStore, 4, p, val, SpvMemoryAccessAligned, align);
}
static void mem_store_dev_n(T* t, SpvId dev_addr, int n, const SpvId* vals) {
    for (int i = 0; i < n; i++) {
        SpvId a = i ? emit(t, SpvOpIAdd, t->t_u64, 2, dev_addr, spv_const_u64(&t->m, (uint64_t)i * 4)) : dev_addr;
        psb_store(t, a, vals[i], t->t_psb_u32, 4);
    }
}
static void mem_store_aligned_n(T* t, SpvId g, int n, const SpvId* vals) {
    for (int i = 0; i < n; i++) {
        SpvId ai = i ? emit(t, SpvOpIAdd, t->t_u64, 2, g, spv_const_u64(&t->m, (uint64_t)i * 4)) : g;
        psb_store(t, mem_xlate(t, ai), vals[i], t->t_psb_u32, 4);
    }
}
static void mem_store_vsharp_aligned_n(T* t, SpvId g, SpvId is_direct, int n, const SpvId* vals) {
    if (!is_direct) { mem_store_aligned_n(t, g, n, vals); return; }
    SpvId l_dir = spv_id(&t->m), l_tbl = spv_id(&t->m), l_merge = spv_id(&t->m);
    emitv(t, SpvOpSelectionMerge, 2, l_merge, 0);
    emitv(t, SpvOpBranchConditional, 3, is_direct, l_dir, l_tbl);
    emitv(t, SpvOpLabel, 1, l_dir);
    mem_store_dev_n(t, g, n, vals);
    emitv(t, SpvOpBranch, 1, l_merge);
    emitv(t, SpvOpLabel, 1, l_tbl);
    mem_store_aligned_n(t, g, n, vals);
    emitv(t, SpvOpBranch, 1, l_merge);
    emitv(t, SpvOpLabel, 1, l_merge);
}
static void mem_store_vsharp_n(T* t, SpvId base, SpvId is_direct, SpvId byte_off, int n, const SpvId* vals) {
    SpvId g = mem_addr_add_u32(t, base, byte_off);
    g = emit(t, SpvOpBitwiseAnd, t->t_u64, 2, g, spv_const_u64(&t->m, ~3ull));
    mem_store_vsharp_aligned_n(t, g, is_direct, n, vals);
}
static void mem_store_vsharp_const_n(T* t, SpvId base, SpvId is_direct, uint32_t const_off, int n, const SpvId* vals) {
    SpvId g = mem_addr_add_const(t, base, const_off);
    g = emit(t, SpvOpBitwiseAnd, t->t_u64, 2, g, spv_const_u64(&t->m, ~3ull));
    mem_store_vsharp_aligned_n(t, g, is_direct, n, vals);
}

// ------------------------------------------------------------------------------------------
// descriptors: where s[i..i+n) came from
static int ref_of(T* t, unsigned s, int n, GcnRef* r) {
    if (s + n > 104) return 0;
    Prov* p = &t->prov[s];
    if (p->kind == PROV_USER) {
        for (int i = 0; i < n; i++)
            if (t->prov[s + i].kind != PROV_USER || t->prov[s + i].ref.user != p->ref.user + i) return 0;
        *r = p->ref;
        return 1;
    }
    if (p->kind == PROV_LOAD) {
        for (int i = 0; i < n; i++) {
            Prov* q = &t->prov[s + i];
            if (q->kind != PROV_LOAD || memcmp(&q->ref, &p->ref, sizeof q->ref) || q->dword != p->dword + i) return 0;
        }
        *r = p->ref;
        r->offs[r->nlevels - 1] += p->dword * 4;
        return 1;
    }
    return 0;
}

static int desc_query(T* t, const GcnRef* r, int dwords, uint32_t out[8]) {
    memset(out, 0, 32);
    return t->in->desc ? t->in->desc(t->in->desc_ctx, r, dwords, out) : -1;
}

static int find_img_res(GcnResource* list, int n, const GcnRef* r, uint8_t is_storage) {
    for (int i = 0; i < n; i++)
        if (list[i].is_storage == is_storage && !memcmp(&list[i].ref, r, sizeof *r)) return i;
    return -1;
}

static uint32_t img_dim_count(uint32_t type) {  // coordinate count
    switch (type) {
    case 8: return 1;
    case 10: case 11: case 13: return 3;
    default: return 2;
    }
}

// The complete descriptor-dependent input to image emission. Keep the
// worker's post-join validation and normal translation on the same path.
GcnImageFormat gcn_image_format(const uint32_t d[8]) {
    if (!d) return (GcnImageFormat){9, 0};
    uint32_t type = d[3] >> 28, nfmt = (d[1] >> 26) & 0xf;
    return (GcnImageFormat){type < 8 ? 9 : type, nfmt == 4 ? 1 : nfmt == 5 ? 2 : 0};
}

// Complete descriptor-dependent format/swizzle bits for buffer_load_format_* / buffer_store_format_*.
// Word 3 bits [18:0]: dsel[0..3] (0..11), nfmt (12..14), dfmt (15..18).
uint32_t gcn_vbuf_format(const uint32_t d[4]) {
    if (!d) return (0u << 15) | (7u << 12) | 4u | (5u << 3) | (6u << 6) | (7u << 9);
    return d[3] & 0x7FFFFu;
}

// image resource for T# in s[srsrc..+8)
static int image_res(T* t, unsigned srsrc, int is_storage) {
    GcnRef r;
    memset(&r, 0, sizeof r);
    if (!ref_of(t, srsrc, 8, &r) && !ref_of(t, srsrc, 4, &r)) return -1;
    GcnShaderOut* o = t->out;
    uint8_t stor = (uint8_t)(is_storage != 0);
    int i = find_img_res(o->images, o->nimages, &r, stor);
    if (i >= 0) return i;
    if (o->nimages >= GCN_MAX_RES) return -1;
    uint32_t d[8];
    GcnImageFormat format = gcn_image_format(desc_query(t, &r, 8, d) ? NULL : d);
    uint32_t type = format.type, is_int = format.is_int;
    i = o->nimages++;
    int bind_idx = i;
    if (t->cs) {
        int cnt = 0;
        for (int j = 0; j < i; j++)
            if (o->images[j].is_storage == stor) cnt++;
        bind_idx = stor ? (16 + cnt) : cnt;
    }
    o->images[i] = (GcnResource){
        .binding = t->in->image_binding_base + bind_idx,
        .ref = r,
        .type = type,
        .is_int = (int)is_int,
        .load_only = stor ? 0 : 1,
        .is_storage = stor,
    };
    int promoted_1d = t->in->promote_1d_to_2d && (type == 8 || type == 12);
    uint32_t dim = (type == 8 || type == 12) ? (promoted_1d ? 1 : 0) : type == 10 ? 2 : type == 11 ? 3 : 1;
    if (dim == 0) {
        if (stor) t->use_image_1d = 1;
        else t->use_1d = 1;
    }
    uint32_t arrayed = type == 12 || type == 13;
    // Depth = 2 ("no indication") allows both regular and Dref shadow ops on the same image
    // binding; keep Depth = 0 for storage, 3D, and integer images (never depth formats in Vulkan).
    uint32_t depth = (!stor && !is_int && type != 10) ? 2 : 0;
    uint32_t sampled = stor ? 2 : 1;
    SpvId st_ = is_int == 1 ? t->t_u32 : is_int == 2 ? t->t_i32 : t->t_f32;
    t->img_type[i] = spv_type(&t->m, SpvOpTypeImage, (uint32_t[]){st_, dim, depth, arrayed, 0, sampled, 0}, 7);
    t->img_var[i] = global_var(t, t->img_type[i], SpvStorageUniformConstant, 1);
    deco(t, t->img_var[i], SpvDecorationDescriptorSet, 1, 0);
    deco(t, t->img_var[i], SpvDecorationBinding, 1, o->images[i].binding);
    return i;
}
static int find_sampler(const GcnResource* list, int n, const GcnRef* r, uint8_t is_cmp) {
    for (int i = 0; i < n; i++)
        if (!memcmp(&list[i].ref, r, sizeof *r) && list[i].is_cmp == is_cmp) return i;
    return -1;
}
static int sampler_res(T* t, unsigned ssamp, int is_cmp) {
    GcnRef r;
    memset(&r, 0, sizeof r);
    if (!ref_of(t, ssamp, 4, &r)) {
        // A shader may assemble S# in SGPRs. Every word must dominate this use.
        if (ssamp > 104 - 4) return -1;
        r.user = -1;
        for (unsigned j = 0; j < 4; ++j) {
            Prov* p = &t->prov[ssamp + j];
            if (p->kind != PROV_CONST || !stable(t, ssamp + j)) return -1;
            r.sampler[j] = (uint32_t)p->dword;
        }
    }
    GcnShaderOut* o = t->out;
    uint8_t cmp = (uint8_t)(is_cmp != 0);
    int i = find_sampler(o->samplers, o->nsamplers, &r, cmp);
    if (i >= 0) return i;
    if (o->nsamplers >= GCN_MAX_RES) return -1;
    i = o->nsamplers++;
    int sb = t->in->sampler_binding_base ? t->in->sampler_binding_base : GCN_MAX_RES;
    o->samplers[i] = (GcnResource){.binding = sb + i, .ref = r, .is_cmp = cmp};
    t->smp_var[i] = global_var(t, t->t_sampler, SpvStorageUniformConstant, 1);
    deco(t, t->smp_var[i], SpvDecorationDescriptorSet, 1, 0);
    deco(t, t->smp_var[i], SpvDecorationBinding, 1, o->samplers[i].binding);
    return i;
}

// ------------------------------------------------------------------------------------------
// flattening (see GcnFlat)
static SpvId flat_base(T* t) {
    if (t->spv_opt) {
        if (!t->cached_flat_base) {
            SpvWords* prev = t->out_sec;
            t->out_sec = &t->prolog;
            SpvId p = emit(t, SpvOpAccessChain, spv_ptr(&t->m, SpvStoragePushConstant, t->t_u64), 2,
                           t->push_var, ku(t, t->ps ? 3 : 2));
            t->cached_flat_base = emit(t, SpvOpLoad, t->t_u64, 1, p);
            t->out_sec = prev;
        }
        return t->cached_flat_base;
    }
    SpvId p = emit(t, SpvOpAccessChain, spv_ptr(&t->m, SpvStoragePushConstant, t->t_u64), 2, t->push_var, ku(t, t->ps ? 3 : 2));
    return emit(t, SpvOpLoad, t->t_u64, 1, p);
}
// block dword where `n` dwords from `r` are placed (an entry is added if new), or -1
static int flat_entry(T* t, const GcnRef* r, int n) {
    GcnShaderOut* o = t->out;
    for (int i = 0; i < o->nflat; i++) {
        GcnFlat* f = &o->flat[i];
        if (f->ref.user != r->user || f->ref.nlevels != r->nlevels) continue;
        int same = 1;
        for (int l = 0; l + 1 < r->nlevels; l++) same &= f->ref.offs[l] == r->offs[l];
        if (!same) continue;
        uint32_t a = f->ref.offs[r->nlevels - 1], b = r->offs[r->nlevels - 1];
        if (b >= a && b + n * 4u <= a + f->dwords * 4u) return f->at + (int)((b - a) / 4);  // inside an earlier entry
    }
    if (o->nflat >= GCN_MAX_FLAT || o->flat_dwords + n > 4096) return -1;
    GcnFlat* f = &o->flat[o->nflat++];
    f->ref = *r;
    f->dwords = (uint16_t)n;
    f->at = (uint16_t)o->flat_dwords;
    o->flat_dwords += n;
    return f->at;
}
// s[s..s+4) holds a V# that came from the block: the renderer checks it (command-stream memory)
static void flat_mark_vsharp(T* t, unsigned s) {
    if (s + 4 > 104) return;
    int at = t->prov[s].flat;
    if (gcnx_vsdebug()) fprintf(stderr, "V# use s[%u] prov kind %d flat %d\n", s, t->prov[s].kind, at);
    if (!at) return;
    for (int i = 1; i < 4; i++) if (t->prov[s + i].flat != at + i) return;
    GcnShaderOut* o = t->out;
    for (int i = 0; i < o->nflat_vsharp; i++) if (o->flat_vsharp[i] == at - 1) return;
    if (o->nflat_vsharp < GCN_MAX_FLAT_VSHARP) o->flat_vsharp[o->nflat_vsharp++] = (uint16_t)(at - 1);
}
static void mark_vsharp_src(T* t, unsigned s) {
    flat_mark_vsharp(t, s);
    mark_user_vsharp(t, s);
    GcnRef r;
    if (ref_of(t, s, 4, &r) && r.nlevels == 0 && r.user >= 0 && r.user <= 12)
        t->out->user_vsharp_mask |= (uint16_t)(1u << r.user);
}

// ------------------------------------------------------------------------------------------
// scalar ALU
static void do_smrd(T* t, const GcnInst* in) {
    uint32_t d = in->w0;
    unsigned off = d & 0xff, imm = (d >> 8) & 1, sbase = ((d >> 9) & 0x3f) * 2, sdst = (d >> 15) & 0x7f;
    const char* nm = gcn_op_name(GCN_SMRD, in->op);
    int buffer = in->op >= 8;
    int n = 1 << (in->op & 7);
    if (!nm || n > 16) { unsupported(t, nm); return; }
    uint32_t const_off = 0;
    int is_const = 1;
    if (imm) const_off = off * 4;
    else if (off == 255) const_off = in->literal * 4;
    else { is_const = 0; }
    // provenance: loads through a known pointer give a known descriptor source
    Prov np = {PROV_NONE};
    if (!buffer && is_const) {
        GcnRef r;
        memset(&r, 0, sizeof r);
        if (ref_of(t, sbase, 2, &r) && r.nlevels < 3) {
            np.kind = PROV_LOAD;
            np.ref = r;
            np.ref.offs[np.ref.nlevels++] = const_off;
        }
    }
    if (buffer) mark_vsharp_src(t, sbase);  // s_buffer_load reads through this V#
    int at = -1;
    if (t->in->flatten && !buffer) {
        if (np.kind && stable(t, sbase) && stable(t, sbase + 1)) at = flat_entry(t, &np.ref, n);
        if (at < 0) t->out->unflat_loads++;
    }
    SpvId vals[16];
    if (at >= 0) {
        SpvId fb = flat_base(t);
        if (t->in->direct_flat) mem_load_direct_n(t, fb, (uint32_t)at * 4, n, vals);
        else mem_load_const_n(t, fb, (uint32_t)at * 4, n, vals);
    } else if (is_const) {
        if (buffer) {  // V# in s[sbase..+4): base = d0 | (d1 & 0xffff) << 32 (bit 47 = direct BDA)
            SpvId base, is_direct;
            vsharp_decode(t, sget(t, sbase), sget(t, sbase + 1), &base, &is_direct);
            mem_load_vsharp_const_n(t, base, is_direct, const_off, n, vals);
        } else {
            SpvId base = addr64(t, sget(t, sbase), emit(t, SpvOpBitwiseAnd, t->t_u32, 2, sget(t, sbase + 1), ku(t, 0xff)));
            mem_load_const_n(t, base, const_off, n, vals);
        }
    } else {
        SpvId byteoff = sget(t, off);
        if (buffer) {  // V# in s[sbase..+4): base = d0 | (d1 & 0xffff) << 32 (bit 47 = direct BDA)
            SpvId base, is_direct;
            vsharp_decode(t, sget(t, sbase), sget(t, sbase + 1), &base, &is_direct);
            mem_load_vsharp_n(t, base, is_direct, byteoff, n, vals);
        } else {
            SpvId base = addr64(t, sget(t, sbase), emit(t, SpvOpBitwiseAnd, t->t_u32, 2, sget(t, sbase + 1), ku(t, 0xff)));
            mem_load_n(t, base, byteoff, n, vals);
        }
    }
    for (int i = 0; i < n; i++) {
        sset(t, sdst + i, vals[i]);
        if (np.kind && sdst + i < 128) { t->prov[sdst + i] = np; t->prov[sdst + i].dword = i; t->prov[sdst + i].flat = at >= 0 ? at + i + 1 : 0; }
    }
}

// word i of a (possibly 64-bit) scalar operand; inline constants sign-extend
static SpvId s64src(T* t, unsigned s, uint32_t lit, int i) {
    if (!i) return src(t, s, lit);
    if (s <= 107 || s == 126 || s == 127) return src(t, s + 1, lit);
    if (s >= 193 && s <= 208) return ku(t, 0xffffffff);
    return t->c0;
}

static void do_sop2(T* t, const GcnInst* in) {
    uint32_t d = in->w0;
    unsigned s0 = d & 0xff, s1 = (d >> 8) & 0xff, sd = (d >> 16) & 0x7f;
    const char* nm = gcn_op_name(GCN_SOP2, in->op);
    if (!nm) { unsupported(t, "sop2?"); return; }
    int is64 = strstr(nm, "_b64") || strstr(nm, "_u64") || strstr(nm, "_i64");
    int words = is64 ? 2 : 1;
    SpvId a[2], b[2], r[2];
    for (int i = 0; i < words; i++) {
        a[i] = s64src(t, s0, in->literal, i);
        b[i] = s64src(t, s1, in->literal, i);
    }
    uint32_t op = 0;
    int nott = 0, notb = 0;
    if (!strncmp(nm, "s_and_", 6)) op = SpvOpBitwiseAnd;
    else if (!strncmp(nm, "s_or_", 5)) op = SpvOpBitwiseOr;
    else if (!strncmp(nm, "s_xor_", 6)) op = SpvOpBitwiseXor;
    else if (!strncmp(nm, "s_andn2_", 8)) { op = SpvOpBitwiseAnd; notb = 1; }
    else if (!strncmp(nm, "s_orn2_", 7)) { op = SpvOpBitwiseOr; notb = 1; }
    else if (!strncmp(nm, "s_nand_", 7)) { op = SpvOpBitwiseAnd; nott = 1; }
    else if (!strncmp(nm, "s_nor_", 6)) { op = SpvOpBitwiseOr; nott = 1; }
    else if (!strncmp(nm, "s_xnor_", 7)) { op = SpvOpBitwiseXor; nott = 1; }
    if (op) {
        if (t->spv_opt && op == SpvOpBitwiseOr && !nott && !notb && is64 && sd == 126 &&
            (is_pair_all_ones(&t->cur_exec, s0) || is_pair_all_ones(&t->cur_exec, s1))) {
            sset(t, 126, ku(t, 0xffffffff));
            sset(t, 127, ku(t, 0xffffffff));
            scc_set(t, spv_const_bool(&t->m, 1));
            return;
        }
        SpvId any = 0;
        for (int i = 0; i < words; i++) {
            SpvId bb = notb ? emit(t, SpvOpNot, t->t_u32, 1, b[i]) : b[i];
            r[i] = emit(t, op, t->t_u32, 2, a[i], bb);
            if (nott) r[i] = emit(t, SpvOpNot, t->t_u32, 1, r[i]);
            SpvId nz = emit(t, SpvOpINotEqual, t->t_bool, 2, r[i], t->c0);
            any = any ? emit(t, SpvOpLogicalOr, t->t_bool, 2, any, nz) : nz;
        }
        for (int i = 0; i < words; i++) sset(t, sd + i, r[i]);
        scc_set(t, any);
        return;
    }
    if (!strcmp(nm, "s_add_u32") || !strcmp(nm, "s_add_i32")) {
        SpvId s = emit(t, SpvOpIAdd, t->t_u32, 2, a[0], b[0]);
        sset(t, sd, s);
        scc_set(t, emit(t, SpvOpULessThan, t->t_bool, 2, s, a[0]));
        return;
    }
    if (!strcmp(nm, "s_addc_u32")) {
        SpvId s = emit(t, SpvOpIAdd, t->t_u32, 2, emit(t, SpvOpIAdd, t->t_u32, 2, a[0], b[0]), scc_get(t));
        sset(t, sd, s);
        scc_set(t, emit(t, SpvOpULessThan, t->t_bool, 2, s, a[0]));
        return;
    }
    if (!strcmp(nm, "s_sub_u32") || !strcmp(nm, "s_sub_i32")) {
        sset(t, sd, emit(t, SpvOpISub, t->t_u32, 2, a[0], b[0]));
        scc_set(t, emit(t, SpvOpULessThan, t->t_bool, 2, a[0], b[0]));
        return;
    }
    if (!strcmp(nm, "s_mul_i32")) { sset(t, sd, emit(t, SpvOpIMul, t->t_u32, 2, a[0], b[0])); return; }
    if (!strcmp(nm, "s_lshl_b32") || !strcmp(nm, "s_lshr_b32")) {
        uint32_t cb;
        SpvId sh = (t->spv_opt && src_const_u32(s1, in->literal, &cb))
                       ? ku(t, cb & 31)
                       : emit(t, SpvOpBitwiseAnd, t->t_u32, 2, b[0], ku(t, 31));
        SpvId r0 = emit(t, nm[5] == 'l' ? SpvOpShiftLeftLogical : SpvOpShiftRightLogical, t->t_u32, 2, a[0], sh);
        sset(t, sd, r0);
        scc_set(t, emit(t, SpvOpINotEqual, t->t_bool, 2, r0, t->c0));
        return;
    }
    if (!strcmp(nm, "s_cselect_b32") || !strcmp(nm, "s_cselect_b64")) {
        SpvId c = bit0(t, scc_get(t));
        for (int i = 0; i < words; i++) sset(t, sd + i, sel(t, t->t_u32, c, a[i], b[i]));
        return;
    }
    if (!strcmp(nm, "s_min_u32") || !strcmp(nm, "s_max_u32")) {
        sset(t, sd, ext(t, t->t_u32, nm[3] == 'i' ? GLSLUMin : GLSLUMax, 2, a[0], b[0]));
        return;
    }
    if (!strcmp(nm, "s_bfe_u32")) {
        uint32_t cb;
        SpvId off, w;
        if (t->spv_opt && src_const_u32(s1, in->literal, &cb)) {
            off = ku(t, cb & 31);
            w = ku(t, (cb >> 16) & 0x7f);
        } else {
            off = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, b[0], ku(t, 31));
            w = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, emit(t, SpvOpShiftRightLogical, t->t_u32, 2, b[0], ku(t, 16)), ku(t, 0x7f));
        }
        SpvId r0 = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, a[0], off, w);
        sset(t, sd, r0);
        scc_set(t, emit(t, SpvOpINotEqual, t->t_bool, 2, r0, t->c0));
        return;
    }
    unsupported(t, nm);
}

static SpvId quad_any(T* t, SpvId b);

static void do_sop1(T* t, const GcnInst* in, int* swappc) {
    uint32_t d = in->w0;
    unsigned s0 = d & 0xff, sd = (d >> 16) & 0x7f;
    const char* nm = gcn_op_name(GCN_SOP1, in->op);
    if (!nm) { unsupported(t, "sop1?"); return; }
    if (!strcmp(nm, "s_mov_b32")) {
        Prov p = s0 < 104 && stable(t, s0) ? t->prov[s0] : (Prov){PROV_NONE};
        sset(t, sd, src(t, s0, in->literal));
        uint32_t bits;
        if (src_const_u32(s0, in->literal, &bits))
            p = (Prov){.kind = PROV_CONST, .dword = (int)bits};
        if (sd < 104) t->prov[sd] = p;
        return;
    }
    if (!strcmp(nm, "s_mov_b64")) {
        if (t->spv_opt && sd == 126 && is_pair_all_ones(&t->cur_exec, s0)) {
            sset(t, 126, ku(t, 0xffffffff));
            sset(t, 127, ku(t, 0xffffffff));
            return;
        }
        int sreg_src = s0 < 128 && s0 != 124;
        int ok = s0 < 103 && stable(t, s0) && stable(t, s0 + 1);
        Prov p0 = ok ? t->prov[s0] : (Prov){PROV_NONE}, p1 = ok ? t->prov[s0 + 1] : (Prov){PROV_NONE};
        SpvId lo = src(t, s0, in->literal);
        SpvId hi = sreg_src ? src(t, s0 + 1, 0) : (s0 >= 193 && s0 <= 208) ? ku(t, 0xffffffff) : t->c0;
        sset(t, sd, lo);
        sset(t, sd + 1, hi);
        if (sd < 103) { t->prov[sd] = p0; t->prov[sd + 1] = p1; }
        return;
    }
    if (!strcmp(nm, "s_wqm_b64")) {
        // whole quad mode: set all 4 lanes of a 2x2 quad if any lane in the quad has src0 set.
        if (t->spv_opt && is_pair_all_ones(&t->cur_exec, s0)) {
            sset(t, sd, ku(t, 0xffffffff));
            sset(t, sd + 1, ku(t, 0xffffffff));
            scc_set(t, spv_const_bool(&t->m, 1));
            return;
        }
        SpvId pred = bit0(t, src(t, s0, in->literal));
        SpvId q = !t->no_subgroup ? quad_any(t, pred) : pred;
        SpvId res = sel(t, t->t_u32, q, ku(t, 0xffffffff), t->c0);
        sset(t, sd, res);
        sset(t, sd + 1, res);
        scc_set(t, q);
        return;
    }
    if (!strcmp(nm, "s_not_b32") || !strcmp(nm, "s_not_b64")) {
        int w = nm[7] == '6' ? 2 : 1;  // s_not_b[6]4
        SpvId any = 0;
        for (int i = 0; i < w; i++) {
            SpvId r = emit(t, SpvOpNot, t->t_u32, 1, src(t, s0 + i, in->literal));
            sset(t, sd + i, r);
            SpvId nz = emit(t, SpvOpINotEqual, t->t_bool, 2, r, t->c0);
            any = any ? emit(t, SpvOpLogicalOr, t->t_bool, 2, any, nz) : nz;
        }
        scc_set(t, any);
        return;
    }
    if (!strncmp(nm, "s_and_saveexec_b64", 18) || !strncmp(nm, "s_or_saveexec_b64", 17) ||
        !strncmp(nm, "s_andn2_saveexec_b64", 20) || !strncmp(nm, "s_xor_saveexec_b64", 18)) {
        SpvId a0 = src(t, s0, in->literal), a1 = s0 < 128 ? src(t, s0 + 1, 0) : t->c0;
        SpvId e0, e1, n0, n1;
        if (t->spv_opt && t->cur_exec.exec_all_ones && !strncmp(nm, "s_and_saveexec_b64", 18)) {
            e0 = ku(t, 0xffffffff);
            e1 = ku(t, 0xffffffff);
            n0 = a0;
            n1 = a1;
        } else {
            e0 = sget(t, 126);
            e1 = sget(t, 127);
            uint32_t op = nm[2] == 'a' && nm[5] == '_' ? SpvOpBitwiseAnd : nm[2] == 'o' ? SpvOpBitwiseOr :
                          nm[2] == 'x' ? SpvOpBitwiseXor : SpvOpBitwiseAnd;
            SpvId x0 = e0, x1 = e1;
            if (!strncmp(nm, "s_andn2", 7)) { x0 = emit(t, SpvOpNot, t->t_u32, 1, e0); x1 = emit(t, SpvOpNot, t->t_u32, 1, e1); }
            n0 = emit(t, op, t->t_u32, 2, a0, x0);
            n1 = emit(t, op, t->t_u32, 2, a1, x1);
        }
        sset(t, sd, e0);
        sset(t, sd + 1, e1);
        sset(t, 126, n0);
        sset(t, 127, n1);
        scc_set(t, emit(t, SpvOpINotEqual, t->t_bool, 2, emit(t, SpvOpBitwiseOr, t->t_u32, 2, n0, n1), t->c0));
        return;
    }
    if (!strcmp(nm, "s_swappc_b64")) { *swappc = 1; return; }
    if (!strcmp(nm, "s_setpc_b64")) return;  // end of an inlined fetch shader
    if (!strcmp(nm, "s_brev_b32")) { sset(t, sd, emit(t, SpvOpBitReverse, t->t_u32, 1, src(t, s0, in->literal))); return; }
    unsupported(t, nm);
}

static void do_sopk(T* t, const GcnInst* in) {
    uint32_t d = in->w0;
    unsigned sd = (d >> 16) & 0x7f;
    int16_t simm = (int16_t)(d & 0xffff);
    const char* nm = gcn_op_name(GCN_SOPK, in->op);
    if (!nm) { unsupported(t, "sopk?"); return; }
    if (!strcmp(nm, "s_movk_i32")) {
        sset(t, sd, ku(t, (uint32_t)(int32_t)simm));
        if (sd < 104) t->prov[sd] = (Prov){.kind = PROV_CONST, .dword = simm};
        return;
    }
    if (!strcmp(nm, "s_addk_i32")) { sset(t, sd, emit(t, SpvOpIAdd, t->t_u32, 2, sget(t, sd), ku(t, (uint32_t)(int32_t)simm))); return; }
    if (!strcmp(nm, "s_mulk_i32")) { sset(t, sd, emit(t, SpvOpIMul, t->t_u32, 2, sget(t, sd), ku(t, (uint32_t)(int32_t)simm))); return; }
    if (!strncmp(nm, "s_cmpk_", 7)) {
        const char* c = nm + 7;
        int u = strstr(nm, "_u32") != NULL;
        SpvId a = sget(t, sd), b = ku(t, u ? (uint32_t)(uint16_t)simm : (uint32_t)(int32_t)simm);
        uint32_t op = !strncmp(c, "eq", 2) ? SpvOpIEqual : !strncmp(c, "lg", 2) ? SpvOpINotEqual :
                      !strncmp(c, "gt", 2) ? (u ? SpvOpUGreaterThan : SpvOpSGreaterThan) :
                      !strncmp(c, "ge", 2) ? (u ? SpvOpUGreaterThanEqual : SpvOpSGreaterThanEqual) :
                      !strncmp(c, "lt", 2) ? (u ? SpvOpULessThan : SpvOpSLessThan) :
                      (u ? SpvOpULessThanEqual : SpvOpSLessThanEqual);
        scc_set(t, emit(t, op, t->t_bool, 2, a, b));
        return;
    }
    unsupported(t, nm);
}

static void do_sopc(T* t, const GcnInst* in) {
    uint32_t d = in->w0;
    const char* nm = gcn_op_name(GCN_SOPC, in->op);
    if (!nm) { unsupported(t, "sopc?"); return; }
    SpvId a = src(t, d & 0xff, in->literal), b = src(t, (d >> 8) & 0xff, in->literal);
    const char* c = nm + 6;
    int u = strstr(nm, "_u32") != NULL;
    uint32_t op = !strncmp(c, "eq", 2) ? SpvOpIEqual : !strncmp(c, "lg", 2) ? SpvOpINotEqual :
                  !strncmp(c, "gt", 2) ? (u ? SpvOpUGreaterThan : SpvOpSGreaterThan) :
                  !strncmp(c, "ge", 2) ? (u ? SpvOpUGreaterThanEqual : SpvOpSGreaterThanEqual) :
                  !strncmp(c, "lt", 2) ? (u ? SpvOpULessThan : SpvOpSLessThan) :
                  !strncmp(c, "le", 2) ? (u ? SpvOpULessThanEqual : SpvOpSLessThanEqual) : 0;
    if (!strncmp(nm, "s_bitcmp", 8)) {
        SpvId bit = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, emit(t, SpvOpShiftRightLogical, t->t_u32, 2, a,
                         emit(t, SpvOpBitwiseAnd, t->t_u32, 2, b, ku(t, 31))), t->c1);
        scc_set(t, emit(t, nm[8] == '1' ? SpvOpINotEqual : SpvOpIEqual, t->t_bool, 2, bit, t->c0));
        return;
    }
    if (!op) { unsupported(t, nm); return; }
    scc_set(t, emit(t, op, t->t_bool, 2, a, b));
}

// ------------------------------------------------------------------------------------------
// vector ALU
typedef struct {
    const char* nm;
    int vop3;
    unsigned dst, sdst, src[3];
    uint32_t lit;
    unsigned abs, neg, clamp, omod;
} Valu;

static int is_float_dst_op(const char* nm) {
    size_t l = strlen(nm);
    if (!strncmp(nm, "v_cmp", 5) || !strncmp(nm, "v_cvt_i32", 9) || !strncmp(nm, "v_cvt_u32", 9) ||
        !strncmp(nm, "v_cvt_pk", 8) || !strncmp(nm, "v_cvt_flr", 9) || !strncmp(nm, "v_cvt_rpi", 9) ||
        !strncmp(nm, "v_frexp_exp", 11))
        return 0;
    return (l > 4 && !strcmp(nm + l - 4, "_f32")) || !strncmp(nm, "v_cvt_f32", 9);
}

// read float source i with VOP3 input modifiers
static SpvId fsrc(T* t, const Valu* v, int i) {
    uint32_t u;
    if (t->spv_opt && src_const_u32(v->src[i], v->lit, &u)) {
        if (v->abs & (1u << i)) u &= 0x7fffffffu;
        if (v->neg & (1u << i)) u ^= 0x80000000u;
        return spv_const_f32_bits(&t->m, u);
    }
    SpvId f = F(t, src(t, v->src[i], v->lit));
    if (v->abs & (1u << i)) f = ext(t, t->t_f32, GLSLFAbs, 1, f);
    if (v->neg & (1u << i)) f = emit(t, SpvOpFNegate, t->t_f32, 1, f);
    return f;
}
static SpvId usrc(T* t, const Valu* v, int i) { return src(t, v->src[i], v->lit); }

static SpvId fout(T* t, const Valu* v, SpvId f) {
    if (v->omod == 1) f = emit(t, SpvOpFMul, t->t_f32, 2, f, kf(t, 2.0f));
    else if (v->omod == 2) f = emit(t, SpvOpFMul, t->t_f32, 2, f, kf(t, 4.0f));
    else if (v->omod == 3) f = emit(t, SpvOpFMul, t->t_f32, 2, f, kf(t, 0.5f));
    if (v->clamp) f = ext(t, t->t_f32, t->spv_opt ? GLSLNClamp : GLSLFClamp, 3, f, t->cf0, t->cf1);
    return U(t, f);
}

static int fc_can_elide_mul_legacy(const FloatClassState* fc, const Valu* v) {
    if (is_const_nonzero_finite_f32(v->src[0], v->lit) ||
        is_const_nonzero_finite_f32(v->src[1], v->lit))
        return 1;
    return fc_src_class(fc, v->src[0], v->lit) >= 1 &&
           fc_src_class(fc, v->src[1], v->lit) >= 1;
}
static int can_elide_mul_legacy(const T* t, const Valu* v) {
    return t->spv_opt && fc_can_elide_mul_legacy(&t->cur_fclass, v);
}

static int min2i(int a, int b) { return a < b ? a : b; }
static int med3i(int a, int b, int c) {
    if (a > b) { int x = a; a = b; b = x; }
    if (b > c) { int x = b; b = c; c = x; }
    if (a > b) { int x = a; a = b; b = x; }
    return b;
}
static int mul_fclass(int a, int b) {
    if (!a || !b) return 0;
    if (a == 4) return b;
    if (b == 4) return a;
    if (a >= 3 && b >= 3) return 2;  // <= 2^32 <= 2^40
    if (a >= 2 && b >= 2) return 1;  // <= 2^80 << 2^128
    return 0;
}
static int add_fclass(int a, int b) {
    if (a >= 4 && b >= 4) return 3;  // <= 2 <= 2^16
    if (a >= 3 && b >= 3) return 2;  // <= 2^17 <= 2^40
    if (a >= 2 && b >= 2) return 1;  // <= 2^41 << 2^128
    return 0;
}
static int fma_fclass(int a, int b, int c) {
    if (a >= 4 && b >= 4 && c >= 4) return 3;  // <= 2 <= 2^16
    if (a >= 3 && b >= 3 && c >= 3) return 2;  // <= 2^32 + 2^16 <= 2^40
    if (a >= 2 && b >= 2 && c >= 2) return 1;  // <= 2^80 + 2^40 << 2^128
    return add_fclass(mul_fclass(a, b), c);
}
static int apply_fout_fclass(const Valu* v, int rc) {
    if (v->clamp) return 4;  // GLSLNClamp(x, 0.0, 1.0) is strictly in [0, 1] even for NaN/Inf
    if (v->omod == 1 || v->omod == 2) {
        if (rc >= 4) return 3;  // |x|<=1 -> |4x|<=4 <= 2^16
        if (rc >= 3) return 2;  // |x|<=2^16 -> |4x|<=2^18 <= 2^40
        if (rc >= 2) return 1;  // |x|<=2^40 -> |4x|<=2^42, guaranteed finite
        return 0;
    }
    return rc;
}

// Shared conservative float-class transfer for VALU instructions (returns -1 if no VGPR is written).
static int valu_out_fclass(const FloatClassState* fc, const Valu* v, int cur_exec_dyn) {
    const char* nm = v->nm;
    if (!nm) return 0;
    if (!strncmp(nm, "v_cmp", 5) || !strcmp(nm, "v_readlane_b32") ||
        !strcmp(nm, "v_readfirstlane_b32") || !strcmp(nm, "v_nop"))
        return -1;
    if (!strcmp(nm, "v_writelane_b32"))
        return (v->src[1] >= 128 && v->src[1] <= 191) ? -1 : 0;
    int old_cls = cur_exec_dyn ? fc_get(fc, v->dst) : 4;
    int c0 = fc_src_class(fc, v->src[0], v->lit);
    int c1 = fc_src_class(fc, v->src[1], v->lit);
    int c2 = fc_src_class(fc, v->src[2], v->lit);
    if (!strcmp(nm, "v_cndmask_b32"))
        return min2i(min2i(c0, c1), old_cls);
    if (!strcmp(nm, "v_mov_b32"))
        return min2i(c0, old_cls);
    if (!is_float_dst_op(nm))
        return 0;
    int rc = 0;
    if (!strcmp(nm, "v_add_f32") || !strcmp(nm, "v_sub_f32") || !strcmp(nm, "v_subrev_f32")) {
        rc = add_fclass(c0, c1);
    } else if (!strcmp(nm, "v_mul_f32")) {
        rc = mul_fclass(c0, c1);
    } else if (!strcmp(nm, "v_mul_legacy_f32")) {
        if (is_const_zero_f32(v->src[0], v->lit) || is_const_zero_f32(v->src[1], v->lit)) rc = 4;
        else if (fc_can_elide_mul_legacy(fc, v)) rc = mul_fclass(c0, c1);
    } else if (!strcmp(nm, "v_mac_f32")) {
        rc = fma_fclass(c0, c1, fc_get(fc, v->dst));
    } else if (!strcmp(nm, "v_mac_legacy_f32")) {
        int cd = fc_get(fc, v->dst);
        if (is_const_zero_f32(v->src[0], v->lit) || is_const_zero_f32(v->src[1], v->lit)) rc = cd;
        else if (fc_can_elide_mul_legacy(fc, v)) rc = fma_fclass(c0, c1, cd);
    } else if (!strcmp(nm, "v_madmk_f32")) {
        rc = fma_fclass(c0, u32_bits_f32_class(v->lit), c1);
    } else if (!strcmp(nm, "v_madak_f32")) {
        rc = fma_fclass(c0, c1, u32_bits_f32_class(v->lit));
    } else if (!strcmp(nm, "v_mad_f32") || !strcmp(nm, "v_fma_f32")) {
        rc = fma_fclass(c0, c1, c2);
    } else if (!strcmp(nm, "v_mad_legacy_f32")) {
        if (is_const_zero_f32(v->src[0], v->lit) || is_const_zero_f32(v->src[1], v->lit)) rc = c2;
        else if (fc_can_elide_mul_legacy(fc, v)) rc = fma_fclass(c0, c1, c2);
    } else if (!strcmp(nm, "v_min_f32") || !strcmp(nm, "v_min_legacy_f32") ||
               !strcmp(nm, "v_max_f32") || !strcmp(nm, "v_max_legacy_f32")) {
        rc = min2i(c0, c1);
    } else if (!strcmp(nm, "v_min3_f32") || !strcmp(nm, "v_max3_f32")) {
        rc = min2i(c0, min2i(c1, c2));
    } else if (!strcmp(nm, "v_med3_f32")) {
        rc = med3i(c0, c1, c2);
    } else if (!strcmp(nm, "v_fract_f32")) {
        rc = (c0 >= 1) ? 4 : 0;
    } else if (!strcmp(nm, "v_trunc_f32") || !strcmp(nm, "v_ceil_f32") ||
               !strcmp(nm, "v_rndne_f32") || !strcmp(nm, "v_floor_f32")) {
        rc = c0;
    } else if (!strcmp(nm, "v_sin_f32") || !strcmp(nm, "v_cos_f32")) {
        rc = (c0 >= 2) ? 4 : 0;
    } else if (!strcmp(nm, "v_cvt_f32_i32") || !strcmp(nm, "v_cvt_f32_u32")) {
        rc = 2;
    } else if (!strncmp(nm, "v_cvt_f32_ubyte", 15) || !strcmp(nm, "v_cubeid_f32")) {
        rc = 3;
    }
    return min2i(apply_fout_fclass(v, rc), old_cls);
}

static int fsrc_const_nonnan_f32(const Valu* v, int i, float* out) {
    uint32_t u;
    if (!src_const_u32(v->src[i], v->lit, &u)) return 0;
    if (v->abs & (1u << i)) u &= 0x7fffffffu;
    if (v->neg & (1u << i)) u ^= 0x80000000u;
    if ((u & 0x7fffffffu) > 0x7f800000u) return 0;  // NaN
    memcpy(out, &u, 4);
    return 1;
}

// legacy multiply: 0 * anything (inf, nan) = 0
static SpvId mul_legacy(T* t, SpvId a, SpvId b) {
    if (t->out->n_mul_legacy < UINT16_MAX) t->out->n_mul_legacy++;
    SpvId z = emit(t, SpvOpLogicalOr, t->t_bool, 2, emit(t, SpvOpFOrdEqual, t->t_bool, 2, a, t->cf0),
                   emit(t, SpvOpFOrdEqual, t->t_bool, 2, b, t->cf0));
    return sel(t, t->t_f32, z, t->cf0, emit(t, SpvOpFMul, t->t_f32, 2, a, b));
}

static SpvId fcmp(T* t, const char* c, SpvId a, SpvId b) {
    static const struct { const char* n; uint32_t op, unord_op; int negate; } tab[] = {
        {"lt", SpvOpFOrdLessThan, SpvOpFOrdLessThan, 0},
        {"eq", SpvOpFOrdEqual, SpvOpFOrdEqual, 0},
        {"le", SpvOpFOrdLessThanEqual, SpvOpFOrdLessThanEqual, 0},
        {"gt", SpvOpFOrdGreaterThan, SpvOpFOrdGreaterThan, 0},
        {"lg", SpvOpFOrdNotEqual, SpvOpFOrdNotEqual, 0},
        {"ge", SpvOpFOrdGreaterThanEqual, SpvOpFOrdGreaterThanEqual, 0},
        {"nge", SpvOpFOrdGreaterThanEqual, SpvOpFUnordLessThan, 1},
        {"nlg", SpvOpFOrdNotEqual, SpvOpFUnordEqual, 1},
        {"ngt", SpvOpFOrdGreaterThan, SpvOpFUnordLessThanEqual, 1},
        {"nle", SpvOpFOrdLessThanEqual, SpvOpFUnordGreaterThan, 1},
        {"neq", SpvOpFOrdEqual, SpvOpFUnordNotEqual, 1},
        {"nlt", SpvOpFOrdLessThan, SpvOpFUnordGreaterThanEqual, 1},
    };
    if (!strcmp(c, "f")) return spv_const_bool(&t->m, 0);
    if (!strcmp(c, "tru")) return spv_const_bool(&t->m, 1);
    if (!strcmp(c, "o") || !strcmp(c, "u")) {
        SpvId n = emit(t, SpvOpLogicalOr, t->t_bool, 2, emit(t, SpvOpIsNan, t->t_bool, 1, a), emit(t, SpvOpIsNan, t->t_bool, 1, b));
        return c[0] == 'u' ? n : emit(t, SpvOpLogicalNot, t->t_bool, 1, n);
    }
    for (size_t i = 0; i < sizeof tab / sizeof *tab; i++)
        if (!strcmp(c, tab[i].n)) {
            if (t->spv_opt) return emit(t, tab[i].unord_op, t->t_bool, 2, a, b);
            SpvId r = emit(t, tab[i].op, t->t_bool, 2, a, b);
            return tab[i].negate ? emit(t, SpvOpLogicalNot, t->t_bool, 1, r) : r;
        }
    return 0;
}
static SpvId icmp(T* t, const char* c, int u, SpvId a, SpvId b) {
    if (!strcmp(c, "f")) return spv_const_bool(&t->m, 0);
    if (!strcmp(c, "t")) return spv_const_bool(&t->m, 1);
    uint32_t op = !strcmp(c, "lt") ? (u ? SpvOpULessThan : SpvOpSLessThan) : !strcmp(c, "eq") ? SpvOpIEqual :
                  !strcmp(c, "le") ? (u ? SpvOpULessThanEqual : SpvOpSLessThanEqual) :
                  !strcmp(c, "gt") ? (u ? SpvOpUGreaterThan : SpvOpSGreaterThan) :
                  !strcmp(c, "ne") ? SpvOpINotEqual : !strcmp(c, "ge") ? (u ? SpvOpUGreaterThanEqual : SpvOpSGreaterThanEqual) : 0;
    if (!op) return 0;
    return emit(t, op, t->t_bool, 2, a, b);
}

// v_cmp_class_f32: mask bits 0 sNaN, 1 qNaN, 2 -inf, 3 -normal, 4 -denorm, 5 -0, 6 +0, 7 +denorm,
// 8 +normal, 9 +inf
static SpvId fclass(T* t, SpvId bits, SpvId mask) {
    SpvId ex = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, emit(t, SpvOpShiftRightLogical, t->t_u32, 2, bits, ku(t, 23)), ku(t, 0xff));
    SpvId man = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, bits, ku(t, 0x7fffff));
    SpvId neg = emit(t, SpvOpINotEqual, t->t_bool, 2, emit(t, SpvOpShiftRightLogical, t->t_u32, 2, bits, ku(t, 31)), t->c0);
    SpvId pos = emit(t, SpvOpLogicalNot, t->t_bool, 1, neg);
    SpvId exmax = emit(t, SpvOpIEqual, t->t_bool, 2, ex, ku(t, 0xff));
    SpvId exzero = emit(t, SpvOpIEqual, t->t_bool, 2, ex, t->c0);
    SpvId manzero = emit(t, SpvOpIEqual, t->t_bool, 2, man, t->c0);
    SpvId mannz = emit(t, SpvOpLogicalNot, t->t_bool, 1, manzero);
    SpvId quiet = emit(t, SpvOpINotEqual, t->t_bool, 2, emit(t, SpvOpBitwiseAnd, t->t_u32, 2, bits, ku(t, 0x400000)), t->c0);
    SpvId nan = emit(t, SpvOpLogicalAnd, t->t_bool, 2, exmax, mannz);
    SpvId inf = emit(t, SpvOpLogicalAnd, t->t_bool, 2, exmax, manzero);
    SpvId zero = emit(t, SpvOpLogicalAnd, t->t_bool, 2, exzero, manzero);
    SpvId den = emit(t, SpvOpLogicalAnd, t->t_bool, 2, exzero, mannz);
    SpvId norm = emit(t, SpvOpLogicalNot, t->t_bool, 1,
                      emit(t, SpvOpLogicalOr, t->t_bool, 2, exzero, exmax));
    SpvId cls[10] = {
        emit(t, SpvOpLogicalAnd, t->t_bool, 2, nan, emit(t, SpvOpLogicalNot, t->t_bool, 1, quiet)),
        emit(t, SpvOpLogicalAnd, t->t_bool, 2, nan, quiet),
        emit(t, SpvOpLogicalAnd, t->t_bool, 2, inf, neg), emit(t, SpvOpLogicalAnd, t->t_bool, 2, norm, neg),
        emit(t, SpvOpLogicalAnd, t->t_bool, 2, den, neg), emit(t, SpvOpLogicalAnd, t->t_bool, 2, zero, neg),
        emit(t, SpvOpLogicalAnd, t->t_bool, 2, zero, pos), emit(t, SpvOpLogicalAnd, t->t_bool, 2, den, pos),
        emit(t, SpvOpLogicalAnd, t->t_bool, 2, norm, pos), emit(t, SpvOpLogicalAnd, t->t_bool, 2, inf, pos),
    };
    SpvId r = 0;
    for (int i = 0; i < 10; i++) {
        SpvId want = bit0(t, emit(t, SpvOpShiftRightLogical, t->t_u32, 2, mask, ku(t, i)));
        SpvId m = emit(t, SpvOpLogicalAnd, t->t_bool, 2, want, cls[i]);
        r = r ? emit(t, SpvOpLogicalOr, t->t_bool, 2, r, m) : m;
    }
    return r;
}

// cube map helpers (the major axis decides each value)
static void cube_axes(T* t, SpvId x, SpvId y, SpvId z, SpvId* zmaj, SpvId* ymaj) {
    SpvId ax = ext(t, t->t_f32, GLSLFAbs, 1, x), ay = ext(t, t->t_f32, GLSLFAbs, 1, y), az = ext(t, t->t_f32, GLSLFAbs, 1, z);
    *zmaj = emit(t, SpvOpLogicalAnd, t->t_bool, 2, emit(t, SpvOpFOrdGreaterThanEqual, t->t_bool, 2, az, ax),
                 emit(t, SpvOpFOrdGreaterThanEqual, t->t_bool, 2, az, ay));
    *ymaj = emit(t, SpvOpFOrdGreaterThanEqual, t->t_bool, 2, ay, ax);
}
static SpvId fneg(T* t, SpvId f) { return emit(t, SpvOpFNegate, t->t_f32, 1, f); }
static SpvId flt0(T* t, SpvId f) { return emit(t, SpvOpFOrdLessThan, t->t_bool, 2, f, t->cf0); }

static void do_valu(T* t, const Valu* v) {
    const char* nm = v->nm;
    SpvId r = 0;  // u32 result for dst
    int fdst = is_float_dst_op(nm);
#define FS(i) fsrc(t, v, i)
#define US(i) usrc(t, v, i)
#define FOP2(op) r = emit(t, op, t->t_f32, 2, FS(0), FS(1))
#define E1(x) r = ext(t, t->t_f32, x, 1, FS(0))
    if (!strncmp(nm, "v_cmp", 5)) {
        int x = nm[5] == 'x';
        const char* c = nm + (x ? 7 : 6);
        char cond[8] = {0};
        size_t cl = strcspn(c, "_");
        if (cl >= sizeof cond) { unsupported(t, nm); return; }
        memcpy(cond, c, cl);
        const char* ty = c + cl + 1;
        SpvId b = 0;
        if (!strcmp(cond, "class") && !strcmp(ty, "f32")) {
            uint32_t cmask;
            if (t->spv_opt && src_const_u32(v->src[1], v->lit, &cmask)) {
                cmask &= 0x3ffu;
                if (cmask == 0) b = spv_const_bool(&t->m, 0);
                else if (cmask == 0x3ffu) b = spv_const_bool(&t->m, 1);
                else if (cmask == 0x3u) b = emit(t, SpvOpIsNan, t->t_bool, 1, FS(0));
                else if (cmask == 0x204u) b = emit(t, SpvOpIsInf, t->t_bool, 1, FS(0));
                else if (cmask == 0x207u) {
                    SpvId f0 = FS(0);
                    b = emit(t, SpvOpLogicalOr, t->t_bool, 2, emit(t, SpvOpIsNan, t->t_bool, 1, f0),
                             emit(t, SpvOpIsInf, t->t_bool, 1, f0));
                } else if (cmask == 0x60u) {
                    b = emit(t, SpvOpFOrdEqual, t->t_bool, 2, FS(0), t->cf0);
                } else {
                    b = fclass(t, US(0), ku(t, cmask));
                }
            } else {
                b = fclass(t, US(0), US(1));
            }
        }
        else if (!strcmp(ty, "f32")) b = fcmp(t, cond, FS(0), FS(1));
        else if (!strcmp(ty, "i32") || !strcmp(ty, "u32")) b = icmp(t, cond, ty[0] == 'u', US(0), US(1));
        if (!b) { unsupported(t, nm); return; }
        mask_set(t, v->sdst, b);
        if (x) { sset(t, 126, sget(t, v->sdst)); sset(t, 127, t->c0); }
        return;
    }
    if (!strcmp(nm, "v_cndmask_b32")) {
        int rc = t->spv_opt ? min2i(src_f32_class(t, v->src[0], v->lit), src_f32_class(t, v->src[1], v->lit)) : 0;
        int old_cls = (t->spv_opt && t->cur_exec_dyn) ? vreg_fclass(t, v->dst) : 4;
        SpvId m = v->vop3 ? src(t, v->src[2], 0) : sget(t, 106);
        SpvId cond = bit0(t, m);
        if (v->vop3 && (v->abs || v->neg)) {  // VOP3 modifiers on a float select
            r = sel(t, t->t_u32, cond, U(t, FS(1)), U(t, FS(0)));
        } else {
            r = sel(t, t->t_u32, cond, US(1), US(0));
        }
        vset(t, v->dst, r);
        if (t->spv_opt && rc) vreg_set_fclass(t, v->dst, min2i(rc, old_cls));
        return;
    }
    if (!strcmp(nm, "v_mov_b32")) {
        int rc = t->spv_opt ? src_f32_class(t, v->src[0], v->lit) : 0;
        int old_cls = (t->spv_opt && t->cur_exec_dyn) ? vreg_fclass(t, v->dst) : 4;
        vset(t, v->dst, US(0));
        if (t->spv_opt && rc) vreg_set_fclass(t, v->dst, min2i(rc, old_cls));
        return;
    }
    if (!strcmp(nm, "v_readlane_b32") || !strcmp(nm, "v_readfirstlane_b32")) {
        unsigned vs = v->src[0] - 256, ls = v->src[1];
        if (nm[6] == 'l' && v->src[0] >= 256 && ls >= 128 && ls <= 191 && t->lane_var && t->lane_var[vs][ls - 128]) {
            // a spilled scalar coming back
            sset(t, v->dst, ld(t, t->lane_var[vs][ls - 128]));
            if (v->dst < 128) t->prov[v->dst] = t->lane_prov[vs][ls - 128];
            return;
        }
        if (v->src[0] >= 256 && !t->no_subgroup) {
            if (nm[6] == 'f') {
                t->use_ballot = 1;
                SpvId b = spv_subgroup_broadcast_first(&t->m, t->out_sec, t->t_u32,
                                                       ku(t, SpvScopeSubgroup), US(0));
                sset(t, v->dst, b);
                return;
            }
            t->use_shuffle = 1;
            SpvId lane = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, US(1), ku(t, 63));
            SpvId s = spv_subgroup_shuffle(&t->m, t->out_sec, t->t_u32,
                                           ku(t, SpvScopeSubgroup), US(0), lane);
            sset(t, v->dst, s);
            return;
        }
        // scalar/constant source or subgroup disabled: our own lane's value
        sset(t, v->dst, US(0));
        return;
    }
    if (!strcmp(nm, "v_writelane_b32")) {
        unsigned ls = v->src[1];
        if (ls >= 128 && ls <= 191) {
            if (!t->lane_var) {
                t->lane_var = calloc(256, sizeof *t->lane_var);
                t->lane_prov = calloc(256, sizeof *t->lane_prov);
            }
            if (t->lane_var && t->lane_prov) {
                unsigned l = ls - 128;
                st(t, reg_var(t, &t->lane_var[v->dst][l], 0), US(0));
                t->lane_prov[v->dst][l] = v->src[0] < 128 ? t->prov[v->src[0]] : (Prov){PROV_NONE};
                return;
            }
        }
        st(t, vreg(t, v->dst), US(0));
        vreg_clear_fclass(t, v->dst);
        return;
    }
    int rc = 0;
    int old_cls = (t->spv_opt && t->cur_exec_dyn) ? vreg_fclass(t, v->dst) : 4;
    int c0 = t->spv_opt ? src_f32_class(t, v->src[0], v->lit) : 0;
    int c1 = t->spv_opt ? src_f32_class(t, v->src[1], v->lit) : 0;
    int c2 = t->spv_opt ? src_f32_class(t, v->src[2], v->lit) : 0;
    if (!strcmp(nm, "v_add_f32")) {
        FOP2(SpvOpFAdd);
        rc = add_fclass(c0, c1);
    } else if (!strcmp(nm, "v_sub_f32")) {
        FOP2(SpvOpFSub);
        rc = add_fclass(c0, c1);
    } else if (!strcmp(nm, "v_subrev_f32")) {
        r = emit(t, SpvOpFSub, t->t_f32, 2, FS(1), FS(0));
        rc = add_fclass(c0, c1);
    } else if (!strcmp(nm, "v_mul_f32")) {
        FOP2(SpvOpFMul);
        rc = mul_fclass(c0, c1);
    } else if (!strcmp(nm, "v_mul_legacy_f32")) {
        if (t->spv_opt && (is_const_zero_f32(v->src[0], v->lit) || is_const_zero_f32(v->src[1], v->lit))) {
            r = t->cf0;
            rc = 4;
        } else if (can_elide_mul_legacy(t, v)) {
            FOP2(SpvOpFMul);
            rc = mul_fclass(c0, c1);
        } else {
            r = mul_legacy(t, FS(0), FS(1));
        }
    } else if (!strcmp(nm, "v_mac_f32")) {
        int cd = t->spv_opt ? vreg_fclass(t, v->dst) : 0;
        r = ext(t, t->t_f32, GLSLFma, 3, FS(0), FS(1), F(t, ld(t, vreg(t, v->dst))));
        rc = fma_fclass(c0, c1, cd);
    } else if (!strcmp(nm, "v_mac_legacy_f32")) {
        int cd = t->spv_opt ? vreg_fclass(t, v->dst) : 0;
        SpvId acc = F(t, ld(t, vreg(t, v->dst)));
        if (t->spv_opt && (is_const_zero_f32(v->src[0], v->lit) || is_const_zero_f32(v->src[1], v->lit))) {
            r = emit(t, SpvOpFAdd, t->t_f32, 2, t->cf0, acc);
            rc = cd;
        } else if (can_elide_mul_legacy(t, v)) {
            r = ext(t, t->t_f32, GLSLFma, 3, FS(0), FS(1), acc);
            rc = fma_fclass(c0, c1, cd);
        } else {
            r = emit(t, SpvOpFAdd, t->t_f32, 2, mul_legacy(t, FS(0), FS(1)), acc);
        }
    } else if (!strcmp(nm, "v_madmk_f32")) {
        int ck = t->spv_opt ? u32_bits_f32_class(v->lit) : 0;
        SpvId k = t->spv_opt ? spv_const_f32_bits(&t->m, v->lit) : F(t, ku(t, v->lit));
        r = ext(t, t->t_f32, GLSLFma, 3, FS(0), k, FS(1));
        rc = fma_fclass(c0, ck, c1);
    } else if (!strcmp(nm, "v_madak_f32")) {
        int ck = t->spv_opt ? u32_bits_f32_class(v->lit) : 0;
        SpvId k = t->spv_opt ? spv_const_f32_bits(&t->m, v->lit) : F(t, ku(t, v->lit));
        r = ext(t, t->t_f32, GLSLFma, 3, FS(0), FS(1), k);
        rc = fma_fclass(c0, c1, ck);
    } else if (!strcmp(nm, "v_mad_f32")) {
        r = ext(t, t->t_f32, GLSLFma, 3, FS(0), FS(1), FS(2));
        rc = fma_fclass(c0, c1, c2);
    } else if (!strcmp(nm, "v_fma_f32")) {
        r = ext(t, t->t_f32, GLSLFma, 3, FS(0), FS(1), FS(2));
        rc = fma_fclass(c0, c1, c2);
    } else if (!strcmp(nm, "v_mad_legacy_f32")) {
        if (t->spv_opt && (is_const_zero_f32(v->src[0], v->lit) || is_const_zero_f32(v->src[1], v->lit))) {
            r = emit(t, SpvOpFAdd, t->t_f32, 2, t->cf0, FS(2));
            rc = c2;
        } else if (can_elide_mul_legacy(t, v)) {
            r = ext(t, t->t_f32, GLSLFma, 3, FS(0), FS(1), FS(2));
            rc = fma_fclass(c0, c1, c2);
        } else {
            r = emit(t, SpvOpFAdd, t->t_f32, 2, mul_legacy(t, FS(0), FS(1)), FS(2));
        }
    } else if (!strcmp(nm, "v_min_f32") || !strcmp(nm, "v_min_legacy_f32")) {
        r = ext(t, t->t_f32, GLSLNMin, 2, FS(0), FS(1));
        rc = min2i(c0, c1);
    } else if (!strcmp(nm, "v_max_f32") || !strcmp(nm, "v_max_legacy_f32")) {
        r = ext(t, t->t_f32, GLSLNMax, 2, FS(0), FS(1));
        rc = min2i(c0, c1);
    } else if (!strcmp(nm, "v_min3_f32")) {
        r = ext(t, t->t_f32, GLSLNMin, 2, ext(t, t->t_f32, GLSLNMin, 2, FS(0), FS(1)), FS(2));
        rc = min2i(c0, min2i(c1, c2));
    } else if (!strcmp(nm, "v_max3_f32")) {
        r = ext(t, t->t_f32, GLSLNMax, 2, ext(t, t->t_f32, GLSLNMax, 2, FS(0), FS(1)), FS(2));
        rc = min2i(c0, min2i(c1, c2));
    } else if (!strcmp(nm, "v_med3_f32")) {
        float k[3];
        int kc[3] = {
            t->spv_opt && fsrc_const_nonnan_f32(v, 0, &k[0]),
            t->spv_opt && fsrc_const_nonnan_f32(v, 1, &k[1]),
            t->spv_opt && fsrc_const_nonnan_f32(v, 2, &k[2]),
        };
        if (kc[0] + kc[1] + kc[2] >= 2) {
            int var_i = !kc[0] ? 0 : !kc[1] ? 1 : 2;
            int c_a = (var_i == 0) ? 1 : 0;
            int c_b = (var_i == 2) ? 1 : 2;
            float lo = k[c_a] <= k[c_b] ? k[c_a] : k[c_b];
            float hi = k[c_a] <= k[c_b] ? k[c_b] : k[c_a];
            r = ext(t, t->t_f32, GLSLNClamp, 3, FS(var_i), kf(t, lo), kf(t, hi));
        } else {
            SpvId a = FS(0), b = FS(1), c = FS(2);
            r = ext(t, t->t_f32, GLSLNMax, 2, ext(t, t->t_f32, GLSLNMin, 2, a, b),
                    ext(t, t->t_f32, GLSLNMin, 2, ext(t, t->t_f32, GLSLNMax, 2, a, b), c));
        }
        rc = med3i(c0, c1, c2);
    } else if (!strcmp(nm, "v_fract_f32")) { E1(GLSLFract); rc = (c0 >= 1) ? 4 : 0; }
    else if (!strcmp(nm, "v_trunc_f32")) { E1(GLSLTrunc); rc = c0; }
    else if (!strcmp(nm, "v_ceil_f32")) { E1(GLSLCeil); rc = c0; }
    else if (!strcmp(nm, "v_rndne_f32")) { E1(GLSLRoundEven); rc = c0; }
    else if (!strcmp(nm, "v_floor_f32")) { E1(GLSLFloor); rc = c0; }
    else if (!strcmp(nm, "v_exp_f32") || !strcmp(nm, "v_exp_legacy_f32")) E1(GLSLExp2);
    else if (!strcmp(nm, "v_log_f32") || !strcmp(nm, "v_log_clamp_f32") || !strcmp(nm, "v_log_legacy_f32")) E1(GLSLLog2);
    else if (!strcmp(nm, "v_rcp_f32") || !strcmp(nm, "v_rcp_iflag_f32") || !strcmp(nm, "v_rcp_legacy_f32") ||
             !strcmp(nm, "v_rcp_clamp_f32")) {
        r = emit(t, SpvOpFDiv, t->t_f32, 2, t->cf1, FS(0));
        if (strstr(nm, "clamp")) r = ext(t, t->t_f32, GLSLFClamp, 3, r, kf(t, -3.4028235e38f), kf(t, 3.4028235e38f));
    } else if (!strcmp(nm, "v_rsq_f32") || !strcmp(nm, "v_rsq_legacy_f32")) E1(GLSLInverseSqrt);
    else if (!strcmp(nm, "v_rsq_clamp_f32")) {
        r = ext(t, t->t_f32, GLSLFClamp, 3, ext(t, t->t_f32, GLSLInverseSqrt, 1, FS(0)), kf(t, -3.4028235e38f), kf(t, 3.4028235e38f));
    } else if (!strcmp(nm, "v_sqrt_f32")) E1(GLSLSqrt);
    else if (!strcmp(nm, "v_sin_f32") || !strcmp(nm, "v_cos_f32")) {
        SpvId a = emit(t, SpvOpFMul, t->t_f32, 2, FS(0), kf(t, 6.28318530718f));
        r = ext(t, t->t_f32, nm[2] == 's' ? GLSLSin : GLSLCos, 1, a);
        rc = (c0 >= 2) ? 4 : 0;  // |x|<=2^40 => 2*pi*x finite => sin/cos in [-1, 1]
    } else if (!strcmp(nm, "v_cvt_f32_i32")) { r = emit(t, SpvOpConvertSToF, t->t_f32, 1, I(t, US(0))); rc = 2; }
    else if (!strcmp(nm, "v_cvt_f32_u32")) { r = emit(t, SpvOpConvertUToF, t->t_f32, 1, US(0)); rc = 2; }
    else if (!strncmp(nm, "v_cvt_f32_ubyte", 15)) {
        SpvId b = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, US(0), ku(t, (nm[15] - '0') * 8), ku(t, 8));
        r = emit(t, SpvOpConvertUToF, t->t_f32, 1, b);
        rc = 3;
    } else if (!strcmp(nm, "v_cvt_f32_f16")) {
        SpvId v2 = ext(t, t->t_v2f, GLSLUnpackHalf2x16, 1, US(0));
        r = emit(t, SpvOpCompositeExtract, t->t_f32, 2, v2, 0);
    } else if (!strcmp(nm, "v_cvt_f16_f32")) {
        SpvId v2 = emit(t, SpvOpCompositeConstruct, t->t_v2f, 2, FS(0), t->cf0);
        vset(t, v->dst, ext(t, t->t_u32, GLSLPackHalf2x16, 1, v2));
        return;
    } else if (!strcmp(nm, "v_cvt_i32_f32") || !strcmp(nm, "v_cvt_flr_i32_f32") || !strcmp(nm, "v_cvt_rpi_i32_f32")) {
        SpvId f = FS(0);
        if (nm[6] == 'f') f = ext(t, t->t_f32, GLSLFloor, 1, f);
        if (nm[6] == 'r') f = ext(t, t->t_f32, GLSLFloor, 1, emit(t, SpvOpFAdd, t->t_f32, 2, f, kf(t, 0.5f)));
        f = ext(t, t->t_f32, GLSLFClamp, 3, f, kf(t, -2147483648.0f), kf(t, 2147483520.0f));
        SpvId i = emit(t, SpvOpConvertFToS, t->t_i32, 1, f);
        if (!t->spv_opt || c0 == 0)
            i = sel(t, t->t_i32, emit(t, SpvOpIsNan, t->t_bool, 1, f), ki(t, 0), i);
        vset(t, v->dst, UI(t, i));
        return;
    } else if (!strcmp(nm, "v_cvt_u32_f32")) {
        SpvId f = ext(t, t->t_f32, t->spv_opt ? GLSLNClamp : GLSLFClamp, 3, FS(0), t->cf0, kf(t, 4294967040.0f));
        vset(t, v->dst, emit(t, SpvOpConvertFToU, t->t_u32, 1, f));
        return;
    } else if (!strcmp(nm, "v_lshl_b64") || !strcmp(nm, "v_lshr_b64") || !strcmp(nm, "v_ashr_i64")) {
        unsigned s = v->src[0];
        SpvId hi = s >= 256 ? ld(t, vreg(t, s - 255)) : s64src(t, s, v->lit, 1);
        SpvId pair = addr64(t, US(0), hi);
        SpvId sh = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, US(1), ku(t, 63));
        unsigned op = !strcmp(nm, "v_lshl_b64") ? SpvOpShiftLeftLogical :
                      !strcmp(nm, "v_ashr_i64") ? SpvOpShiftRightArithmetic : SpvOpShiftRightLogical;
        SpvId result = emit(t, op, t->t_u64, 2, pair, sh);
        vset(t, v->dst, emit(t, SpvOpUConvert, t->t_u32, 1, result));
        hi = emit(t, SpvOpShiftRightLogical, t->t_u64, 2, result, ku(t, 32));
        vset(t, v->dst + 1, emit(t, SpvOpUConvert, t->t_u32, 1, hi));
        return;
    } else if (!strcmp(nm, "v_cvt_pkrtz_f16_f32")) {
        // Correct PackHalf's nearest rounding when it increased the magnitude.
        // The previous half encoding is one step toward zero for either sign,
        // including finite overflow to infinity. Zero cannot borrow across lanes.
        SpvId f[] = {FS(0), FS(1)};
        SpvId v2 = emit(t, SpvOpCompositeConstruct, t->t_v2f, 2, f[0], f[1]);
        SpvId packed = ext(t, t->t_u32, GLSLPackHalf2x16, 1, v2);
        SpvId rounded = ext(t, t->t_v2f, GLSLUnpackHalf2x16, 1, packed);
        for (unsigned j = 0; j < 2; j++) {
            SpvId h = emit(t, SpvOpCompositeExtract, t->t_f32, 2, rounded, j);
            // Compare IEEE magnitudes as unsigned bits. Exclude non-finite
            // inputs explicitly, including NaNs whose payload changed in packing.
            SpvId mask = ku(t, 0x7fffffff);
            SpvId mag = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, U(t, f[j]), mask);
            SpvId out_mag = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, U(t, h), mask);
            SpvId finite = emit(t, SpvOpULessThan, t->t_bool, 2, mag, ku(t, 0x7f800000));
            SpvId above = emit(t, SpvOpUGreaterThan, t->t_bool, 2, out_mag, mag);
            SpvId over = emit(t, SpvOpLogicalAnd, t->t_bool, 2, finite, above);
            SpvId step = sel(t, t->t_u32, over, ku(t, 1u << (16 * j)), t->c0);
            packed = emit(t, SpvOpISub, t->t_u32, 2, packed, step);
        }
        vset(t, v->dst, packed);
        return;
    } else if (!strcmp(nm, "v_cvt_pknorm_u16_f32") || !strcmp(nm, "v_cvt_pknorm_i16_f32")) {
        SpvId v2 = emit(t, SpvOpCompositeConstruct, t->t_v2f, 2, FS(0), FS(1));
        unsigned pack = !strcmp(nm, "v_cvt_pknorm_u16_f32") ? GLSLPackUnorm2x16 : GLSLPackSnorm2x16;
        vset(t, v->dst, ext(t, t->t_u32, pack, 1, v2));
        return;
    } else if (!strcmp(nm, "v_cvt_pk_u8_f32")) {
        // byte src1 of src2 = u8(src0)
        SpvId b = emit(t, SpvOpConvertFToU, t->t_u32, 1, ext(t, t->t_f32, GLSLFClamp, 3, ext(t, t->t_f32, GLSLRoundEven, 1, FS(0)), t->cf0, kf(t, 255.0f)));
        SpvId sh = emit(t, SpvOpIMul, t->t_u32, 2, emit(t, SpvOpBitwiseAnd, t->t_u32, 2, US(1), ku(t, 3)), ku(t, 8));
        vset(t, v->dst, emit(t, SpvOpBitFieldInsert, t->t_u32, 4, US(2), b, sh, ku(t, 8)));
        return;
    } else if (!strcmp(nm, "v_ldexp_f32")) r = ext(t, t->t_f32, GLSLLdexp, 2, FS(0), I(t, US(1)));
    else if (!strcmp(nm, "v_cubeid_f32") || !strcmp(nm, "v_cubesc_f32") || !strcmp(nm, "v_cubetc_f32") ||
             !strcmp(nm, "v_cubema_f32")) {
        SpvId x = FS(0), y = FS(1), z = FS(2), zm, ym;
        cube_axes(t, x, y, z, &zm, &ym);
        char k = nm[6];
        if (k == 'i') {
            SpvId fz = sel(t, t->t_f32, flt0(t, z), kf(t, 5), kf(t, 4));
            SpvId fy = sel(t, t->t_f32, flt0(t, y), kf(t, 3), kf(t, 2));
            SpvId fx = sel(t, t->t_f32, flt0(t, x), kf(t, 1), kf(t, 0));
            r = sel(t, t->t_f32, zm, fz, sel(t, t->t_f32, ym, fy, fx));
            rc = 3;
        } else if (k == 's') {
            SpvId sz = sel(t, t->t_f32, flt0(t, z), fneg(t, x), x);
            SpvId sx = sel(t, t->t_f32, flt0(t, x), z, fneg(t, z));
            r = sel(t, t->t_f32, zm, sz, sel(t, t->t_f32, ym, x, sx));
        } else if (k == 't') {
            SpvId ty = sel(t, t->t_f32, flt0(t, y), fneg(t, z), z);
            r = sel(t, t->t_f32, zm, fneg(t, y), sel(t, t->t_f32, ym, ty, fneg(t, y)));
        } else {
            SpvId m = sel(t, t->t_f32, zm, z, sel(t, t->t_f32, ym, y, x));
            r = emit(t, SpvOpFMul, t->t_f32, 2, kf(t, 2.0f), m);
        }
    }
    // integer ops
    else if (!strcmp(nm, "v_and_b32")) { vset(t, v->dst, emit(t, SpvOpBitwiseAnd, t->t_u32, 2, US(0), US(1))); return; }
    else if (!strcmp(nm, "v_or_b32")) { vset(t, v->dst, emit(t, SpvOpBitwiseOr, t->t_u32, 2, US(0), US(1))); return; }
    else if (!strcmp(nm, "v_xor_b32")) { vset(t, v->dst, emit(t, SpvOpBitwiseXor, t->t_u32, 2, US(0), US(1))); return; }
    else if (!strcmp(nm, "v_not_b32")) { vset(t, v->dst, emit(t, SpvOpNot, t->t_u32, 1, US(0))); return; }
    else if (!strcmp(nm, "v_lshlrev_b32") || !strcmp(nm, "v_lshl_b32") || !strcmp(nm, "v_lshrrev_b32") ||
             !strcmp(nm, "v_lshr_b32") || !strcmp(nm, "v_ashrrev_i32") || !strcmp(nm, "v_ashr_i32")) {
        int rev = strstr(nm, "rev") != NULL;
        unsigned sh_s = rev ? v->src[0] : v->src[1];
        uint32_t cs;
        SpvId val = rev ? US(1) : US(0);
        SpvId sh = (t->spv_opt && src_const_u32(sh_s, v->lit, &cs))
                       ? ku(t, cs & 31)
                       : emit(t, SpvOpBitwiseAnd, t->t_u32, 2, rev ? US(0) : US(1), ku(t, 31));
        uint32_t op = nm[2] == 'a' ? SpvOpShiftRightArithmetic : nm[5] == 'l' ? SpvOpShiftLeftLogical : SpvOpShiftRightLogical;  // v_lsh[l|r]
        vset(t, v->dst, emit(t, op, t->t_u32, 2, val, sh));
        return;
    } else if (!strcmp(nm, "v_add_i32") || !strcmp(nm, "v_sub_i32") || !strcmp(nm, "v_subrev_i32")) {
        SpvId a = US(0), b = US(1);
        if (nm[2] == 's' && nm[5] == 'r') { SpvId x = a; a = b; b = x; }
        int add = nm[2] == 'a';
        SpvId s = emit(t, add ? SpvOpIAdd : SpvOpISub, t->t_u32, 2, a, b);
        SpvId carry = add ? emit(t, SpvOpULessThan, t->t_bool, 2, s, a) : emit(t, SpvOpULessThan, t->t_bool, 2, a, b);
        vset(t, v->dst, s);
        mask_set(t, v->sdst, carry);
        return;
    } else if (!strcmp(nm, "v_mul_lo_u32") || !strcmp(nm, "v_mul_lo_i32") || !strcmp(nm, "v_mul_u32_u24") || !strcmp(nm, "v_mul_i32_i24")) {
        SpvId a = US(0), b = US(1);
        if (strstr(nm, "u24")) {
            uint32_t ca, cb;
            a = (t->spv_opt && src_const_u32(v->src[0], v->lit, &ca)) ? ku(t, ca & 0xffffffu)
                : emit(t, SpvOpBitwiseAnd, t->t_u32, 2, a, ku(t, 0xffffff));
            b = (t->spv_opt && src_const_u32(v->src[1], v->lit, &cb)) ? ku(t, cb & 0xffffffu)
                : emit(t, SpvOpBitwiseAnd, t->t_u32, 2, b, ku(t, 0xffffff));
        }
        if (strstr(nm, "i24")) {
            a = UI(t, emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, I(t, a), ku(t, 0), ku(t, 24)));
            b = UI(t, emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, I(t, b), ku(t, 0), ku(t, 24)));
        }
        vset(t, v->dst, emit(t, SpvOpIMul, t->t_u32, 2, a, b));
        return;
    } else if (!strcmp(nm, "v_mul_hi_u32")) {
        if (!t->t_mul_u32) {
            t->t_mul_u32 = spv_id(&t->m);
            SPV_OP(&t->m.globals, SpvOpTypeStruct, t->t_mul_u32, t->t_u32, t->t_u32);
        }
        SpvId ex = emit(t, SpvOpUMulExtended, t->t_mul_u32, 2, US(0), US(1));
        vset(t, v->dst, emit(t, SpvOpCompositeExtract, t->t_u32, 2, ex, 1));
        return;
    } else if (!strcmp(nm, "v_mul_hi_i32")) {
        if (!t->t_mul_i32) {
            t->t_mul_i32 = spv_id(&t->m);
            SPV_OP(&t->m.globals, SpvOpTypeStruct, t->t_mul_i32, t->t_i32, t->t_i32);
        }
        SpvId ex = emit(t, SpvOpSMulExtended, t->t_mul_i32, 2, I(t, US(0)), I(t, US(1)));
        vset(t, v->dst, UI(t, emit(t, SpvOpCompositeExtract, t->t_i32, 2, ex, 1)));
        return;
    } else if (!strcmp(nm, "v_mad_u32_u24")) {
        uint32_t ca, cb;
        SpvId a = (t->spv_opt && src_const_u32(v->src[0], v->lit, &ca)) ? ku(t, ca & 0xffffffu)
                  : emit(t, SpvOpBitwiseAnd, t->t_u32, 2, US(0), ku(t, 0xffffff));
        SpvId b = (t->spv_opt && src_const_u32(v->src[1], v->lit, &cb)) ? ku(t, cb & 0xffffffu)
                  : emit(t, SpvOpBitwiseAnd, t->t_u32, 2, US(1), ku(t, 0xffffff));
        vset(t, v->dst, emit(t, SpvOpIAdd, t->t_u32, 2, emit(t, SpvOpIMul, t->t_u32, 2, a, b), US(2)));
        return;
    } else if (!strcmp(nm, "v_bfe_u32") || !strcmp(nm, "v_bfe_i32")) {
        uint32_t co, cw;
        SpvId off = (t->spv_opt && src_const_u32(v->src[1], v->lit, &co))
                        ? ku(t, co & 31)
                        : emit(t, SpvOpBitwiseAnd, t->t_u32, 2, US(1), ku(t, 31));
        SpvId w = (t->spv_opt && src_const_u32(v->src[2], v->lit, &cw))
                      ? ku(t, cw & 31)
                      : emit(t, SpvOpBitwiseAnd, t->t_u32, 2, US(2), ku(t, 31));
        SpvId x = nm[6] == 'u' ? emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, US(0), off, w)
                               : UI(t, emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, I(t, US(0)), off, w));
        vset(t, v->dst, x);
        return;
    } else if (!strcmp(nm, "v_bfi_b32")) {
        SpvId m = US(0);
        vset(t, v->dst, emit(t, SpvOpBitwiseOr, t->t_u32, 2, emit(t, SpvOpBitwiseAnd, t->t_u32, 2, m, US(1)),
                             emit(t, SpvOpBitwiseAnd, t->t_u32, 2, emit(t, SpvOpNot, t->t_u32, 1, m), US(2))));
        return;
    } else if (!strcmp(nm, "v_bfm_b32")) {
        uint32_t cw, co;
        SpvId w = (t->spv_opt && src_const_u32(v->src[0], v->lit, &cw))
                      ? ku(t, cw & 31)
                      : emit(t, SpvOpBitwiseAnd, t->t_u32, 2, US(0), ku(t, 31));
        SpvId o = (t->spv_opt && src_const_u32(v->src[1], v->lit, &co))
                      ? ku(t, co & 31)
                      : emit(t, SpvOpBitwiseAnd, t->t_u32, 2, US(1), ku(t, 31));
        SpvId mask = emit(t, SpvOpISub, t->t_u32, 2, emit(t, SpvOpShiftLeftLogical, t->t_u32, 2, t->c1, w), t->c1);
        vset(t, v->dst, emit(t, SpvOpShiftLeftLogical, t->t_u32, 2, mask, o));
        return;
    } else if (!strcmp(nm, "v_min_i32") || !strcmp(nm, "v_max_i32") || !strcmp(nm, "v_min_u32") || !strcmp(nm, "v_max_u32")) {
        int u = nm[6] == 'u', mn = nm[3] == 'i';  // v_min_[u]32
        if (u) vset(t, v->dst, ext(t, t->t_u32, mn ? GLSLUMin : GLSLUMax, 2, US(0), US(1)));
        else vset(t, v->dst, UI(t, ext(t, t->t_i32, mn ? GLSLSMin : GLSLSMax, 2, I(t, US(0)), I(t, US(1)))));
        return;
    } else if (!strcmp(nm, "v_bcnt_u32_b32")) {
        vset(t, v->dst, emit(t, SpvOpIAdd, t->t_u32, 2, UI(t, emit(t, SpvOpBitCount, t->t_i32, 1, US(0))), US(1)));
        return;
    } else if (!strcmp(nm, "v_mbcnt_lo_u32_b32") || !strcmp(nm, "v_mbcnt_hi_u32_b32")) {
        if (!t->no_subgroup) {
            t->use_ballot = 1;
            int hi = nm[8] == 'h';
            SpvId s0 = US(0);
            SpvId bvec = hi ? emit(t, SpvOpCompositeConstruct, t->t_v4u, 4, t->c0, s0, t->c0, t->c0)
                            : emit(t, SpvOpCompositeConstruct, t->t_v4u, 4, s0, t->c0, t->c0, t->c0);
            SpvId cnt = spv_subgroup_ballot_bit_count(&t->m, t->out_sec, t->t_u32,
                                                      ku(t, SpvScopeSubgroup), SpvGroupOperationExclusiveScan, bvec);
            vset(t, v->dst, emit(t, SpvOpIAdd, t->t_u32, 2, cnt, US(1)));
            return;
        }
        vset(t, v->dst, US(1));
        return;
    } else if (!strcmp(nm, "v_nop")) return;
    else { unsupported(t, nm); return; }
#undef FS
#undef US
#undef FOP2
#undef E1
    if (!r) { unsupported(t, nm); return; }
    (void)fdst;
    vset(t, v->dst, fout(t, v, r));
    if (t->spv_opt) {
        int out_cls = min2i(apply_fout_fclass(v, rc), old_cls);
        if (out_cls) vreg_set_fclass(t, v->dst, out_cls);
    }
}

static void decode_valu(const GcnInst* in, Valu* v) {
    memset(v, 0, sizeof *v);
    uint32_t d = in->w0;
    v->lit = in->literal;
    v->nm = gcn_op_name(in->enc, in->op);
    switch (in->enc) {
    case GCN_VOP2:
        v->src[0] = d & 0x1ff;
        v->src[1] = 256 + ((d >> 9) & 0xff);
        v->dst = (d >> 17) & 0xff;
        v->sdst = 106;
        // read/writelane: the vsrc1 field holds the lane select, a scalar operand
        if (v->nm && (!strcmp(v->nm, "v_readlane_b32") || !strcmp(v->nm, "v_writelane_b32"))) v->src[1] = (d >> 9) & 0xff;
        break;
    case GCN_VOP1:
        v->src[0] = d & 0x1ff;
        v->dst = (d >> 17) & 0xff;
        break;
    case GCN_VOPC:
        v->src[0] = d & 0x1ff;
        v->src[1] = 256 + ((d >> 9) & 0xff);
        v->sdst = 106;
        break;
    case GCN_VOP3: {
        uint32_t e = in->w1;
        v->vop3 = 1;
        v->dst = d & 0xff;
        v->src[0] = e & 0x1ff;
        v->src[1] = (e >> 9) & 0x1ff;
        v->src[2] = (e >> 18) & 0x1ff;
        v->omod = (e >> 27) & 3;
        v->neg = (e >> 29) & 7;
        int vop3b = in->op == 256 + 37 || in->op == 256 + 38 || in->op == 256 + 39 || in->op == 256 + 40 ||
                    in->op == 256 + 41 || in->op == 256 + 42 || in->op == 365 || in->op == 366;
        if (vop3b) v->sdst = (d >> 8) & 0x7f;
        else { v->abs = (d >> 8) & 7; v->clamp = (d >> 11) & 1; }
        if (in->op < 256) v->sdst = d & 0xff;  // compares: the destination is an SGPR pair
        break;
    }
    }
}

// ------------------------------------------------------------------------------------------
// vertex fetch (buffer_load_format_*) with a V# in s[srsrc..+4)
static SpvId unpack_comp(T* t, SpvId word, uint32_t bitoff, uint32_t bits, uint32_t nfmt) {
    SpvId raw = bits == 32 ? word : emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, word, ku(t, bitoff), ku(t, bits));
    float maxu = (float)((1ull << bits) - 1), maxs = (float)((1ull << (bits - 1)) - 1);
    switch (nfmt) {
    case 0: return U(t, emit(t, SpvOpFMul, t->t_f32, 2, emit(t, SpvOpConvertUToF, t->t_f32, 1, raw), kf(t, 1.0f / maxu)));
    case 1: {
        SpvId s = emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, I(t, word), ku(t, bitoff), ku(t, bits));
        SpvId f = emit(t, SpvOpFMul, t->t_f32, 2, emit(t, SpvOpConvertSToF, t->t_f32, 1, s), kf(t, 1.0f / maxs));
        return U(t, ext(t, t->t_f32, GLSLNMax, 2, f, kf(t, -1.0f)));
    }
    case 2: return U(t, emit(t, SpvOpConvertUToF, t->t_f32, 1, raw));  // uscaled
    case 3: return U(t, emit(t, SpvOpConvertSToF, t->t_f32, 1, emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, I(t, word), ku(t, bitoff), ku(t, bits))));
    case 4: return raw;
    case 5: return bits == 32 ? raw : UI(t, emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, I(t, word), ku(t, bitoff), ku(t, bits)));
    case 7:
        if (bits == 32) return raw;
        if (bits == 16) {
            SpvId v2 = ext(t, t->t_v2f, GLSLUnpackHalf2x16, 1, raw);
            return U(t, emit(t, SpvOpCompositeExtract, t->t_f32, 2, v2, 0));
        }
        return raw;
    default: return raw;
    }
}

static uint32_t vbuf_fmt_query(T* t, unsigned srsrc) {
    GcnRef r;
    memset(&r, 0, sizeof r);
    if (!ref_of(t, srsrc, 4, &r)) return gcn_vbuf_format(NULL);
    GcnShaderOut* o = t->out;
    for (int i = 0; i < o->nvbuf_fmts; i++) {
        if (!memcmp(&o->vbuf_fmts[i].ref, &r, sizeof r)) return o->vbuf_fmts[i].fmt;
    }
    uint32_t vd[8];
    uint32_t vfmt = gcn_vbuf_format(desc_query(t, &r, 4, vd) ? NULL : vd);
    if (o->nvbuf_fmts < GCN_MAX_VBUF_FMTS)
        o->vbuf_fmts[o->nvbuf_fmts++] = (GcnVbufFmt){.ref = r, .fmt = vfmt};
    return vfmt;
}

static void do_mubuf(T* t, const GcnInst* in) {
    uint32_t d = in->w0, e = in->w1;
    int tbuf = in->enc == GCN_MTBUF;
    const char* nm = gcn_op_name(in->enc, in->op);
    if (!nm) { unsupported(t, "mubuf?"); return; }
    if (tbuf) nm++;  // "tbuffer_load/store_format_*": the format comes from the instruction
    unsigned offset = d & 0xfff, offen = (d >> 12) & 1, idxen = (d >> 13) & 1;
    unsigned vaddr = e & 0xff, vdata = (e >> 8) & 0xff, srsrc = ((e >> 16) & 0x1f) * 4, soff = (e >> 24) & 0xff;
    int is_store = !strncmp(nm, "buffer_store_", 13);
    int fmt = is_store ? !strncmp(nm, "buffer_store_format_", 20) : !strncmp(nm, "buffer_load_format_", 19);
    int dword = is_store ? !strncmp(nm, "buffer_store_dword", 18) : !strncmp(nm, "buffer_load_dword", 17);
    if (!fmt && !dword) { unsupported(t, nm); return; }
    int ncomp;
    if (is_store) ncomp = fmt ? (int)strlen(nm + 20) : (nm[18] == 'x' ? nm[19] - '0' : 1);
    else ncomp = fmt ? (int)strlen(nm + 19) : (nm[17] == 'x' ? nm[18] - '0' : 1);
    if (ncomp < 1 || ncomp > 4) { unsupported(t, nm); return; }
    mark_vsharp_src(t, srsrc);
    // V#: base (48 bits, bit 47 = direct BDA when direct_vsharp=1), stride
    SpvId w0 = sget(t, srsrc), w1 = sget(t, srsrc + 1);
    SpvId base, is_direct;
    vsharp_decode(t, w0, w1, &base, &is_direct);
    SpvId off = 0;
    uint32_t soff_c = 0;
    int has_const_off = 0;
    uint32_t const_off = 0;
    if (t->spv_opt) {
        if (src_const_u32(soff, in->literal, &soff_c)) {
            const_off = offset + soff_c;
            has_const_off = !idxen && !offen;
            if (!has_const_off && const_off) off = ku(t, const_off);
        } else {
            SpvId sv = src(t, soff, in->literal);
            off = offset ? emit(t, SpvOpIAdd, t->t_u32, 2, ku(t, offset), sv) : sv;
        }
        unsigned va = vaddr;
        if (idxen) {
            SpvId stride = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, w1, ku(t, 16), ku(t, 14));
            SpvId idx = ld(t, vreg(t, va++));
            SpvId ioff = emit(t, SpvOpIMul, t->t_u32, 2, idx, stride);
            off = off ? emit(t, SpvOpIAdd, t->t_u32, 2, off, ioff) : ioff;
        }
        if (offen) {
            SpvId vo = ld(t, vreg(t, va));
            off = off ? emit(t, SpvOpIAdd, t->t_u32, 2, off, vo) : vo;
        }
        if (!has_const_off && !off) off = t->c0;
    } else {
        SpvId stride = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, w1, ku(t, 16), ku(t, 14));
        off = emit(t, SpvOpIAdd, t->t_u32, 2, ku(t, offset), src(t, soff, in->literal));
        unsigned va = vaddr;
        if (idxen) {
            SpvId idx = ld(t, vreg(t, va++));
            off = emit(t, SpvOpIAdd, t->t_u32, 2, off, emit(t, SpvOpIMul, t->t_u32, 2, idx, stride));
        }
        if (offen) off = emit(t, SpvOpIAdd, t->t_u32, 2, off, ld(t, vreg(t, va)));
    }
    if (is_store) {
        SpvId vals[4];
        for (int i = 0; i < ncomp; i++) vals[i] = ld(t, vreg(t, vdata + (unsigned)i));
        SpvId l_act = 0, l_done = 0;
        if (t->cur_exec_dyn) {
            SpvId act = lane_active(t);
            l_act = spv_id(&t->m);
            l_done = spv_id(&t->m);
            emitv(t, SpvOpSelectionMerge, 2, l_done, 0);
            emitv(t, SpvOpBranchConditional, 3, act, l_act, l_done);
            emitv(t, SpvOpLabel, 1, l_act);
        }
        if (has_const_off) mem_store_vsharp_const_n(t, base, is_direct, const_off, ncomp, vals);
        else mem_store_vsharp_n(t, base, is_direct, off, ncomp, vals);
        if (t->cur_exec_dyn) {
            emitv(t, SpvOpBranch, 1, l_done);
            emitv(t, SpvOpLabel, 1, l_done);
        }
        return;
    }
    // format: from the descriptor's current value if the renderer tells us; default 32-bit float
    uint32_t dfmt = 0, nfmt = 7, dsel[4] = {4, 5, 6, 7};
    if (tbuf) {
        dfmt = (d >> 19) & 15;
        nfmt = (d >> 23) & 7;
    } else if (fmt) {
        uint32_t vfmt = vbuf_fmt_query(t, srsrc);
        for (int i = 0; i < 4; i++) dsel[i] = (vfmt >> (i * 3)) & 7;
        nfmt = (vfmt >> 12) & 7;
        dfmt = (vfmt >> 15) & 15;
    }
    static const struct { uint8_t n, bits[4]; } DF[16] = {
        {0}, {1, {8}}, {1, {16}}, {2, {8, 8}}, {1, {32}}, {2, {16, 16}}, {3, {10, 11, 11}}, {3, {11, 11, 10}},
        {4, {10, 10, 10, 2}}, {4, {2, 10, 10, 10}}, {4, {8, 8, 8, 8}}, {2, {32, 32}}, {4, {16, 16, 16, 16}},
        {3, {32, 32, 32}}, {4, {32, 32, 32, 32}}, {0},
    };
    SpvId comp[4];
    int have = 0;
    if (dword || dfmt == 0 || DF[dfmt].n == 0 || dfmt == 6 || dfmt == 7) {
        // raw dwords (direct BDA fast path or coalesced page-table walk + v2u/v4u Aligned 4 load)
        if (has_const_off) mem_load_vsharp_const_n(t, base, is_direct, const_off, ncomp, comp);
        else mem_load_vsharp_n(t, base, is_direct, off, ncomp, comp);
        have = ncomp;
        if (fmt) for (int i = 0; i < 4; i++) dsel[i] = 4 + i;
    } else {
        uint32_t total = 0;
        for (int i = 0; i < DF[dfmt].n; i++) total += DF[dfmt].bits[i];
        SpvId words[4];
        if (total < 32) {
            // Sub-dword formats (8-bit, 16-bit, 8_8) may sit at non-4-byte offsets: align down to
            // a 4-byte boundary so PhysicalStorageBuffer Aligned 4 loads never exhibit UB.
            SpvId raw = has_const_off ? mem_addr_add_const(t, base, const_off) : mem_addr_add_u32(t, base, off);
            SpvId aligned = emit(t, SpvOpBitwiseAnd, t->t_u64, 2, raw, spv_const_u64(&t->m, ~3ull));
            SpvId rem = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, emit(t, SpvOpUConvert, t->t_u32, 1, raw), ku(t, 3));
            SpvId sh = emit(t, SpvOpShiftLeftLogical, t->t_u32, 2, rem, ku(t, 3));
            SpvId rw0 = mem_load_vsharp_addr(t, aligned, is_direct);
            if (total <= 8) {
                words[0] = emit(t, SpvOpShiftRightLogical, t->t_u32, 2, rw0, sh);
            } else {
                // 16-bit format: straddles a 4-byte boundary only when (raw & 3) == 3
                SpvId straddle = emit(t, SpvOpIEqual, t->t_bool, 2, rem, ku(t, 3));
                SpvId l_str = spv_id(&t->m), l_ok = spv_id(&t->m), l_m = spv_id(&t->m);
                emitv(t, SpvOpSelectionMerge, 2, l_m, 0);
                emitv(t, SpvOpBranchConditional, 3, straddle, l_str, l_ok);
                emitv(t, SpvOpLabel, 1, l_str);
                SpvId rw1 = mem_load_vsharp_addr(t, emit(t, SpvOpIAdd, t->t_u64, 2, aligned, spv_const_u64(&t->m, 4)), is_direct);
                SpvId lo8 = emit(t, SpvOpShiftRightLogical, t->t_u32, 2, rw0, ku(t, 24));
                SpvId hi8 = emit(t, SpvOpShiftLeftLogical, t->t_u32, 2, rw1, ku(t, 8));
                SpvId w_str = emit(t, SpvOpBitwiseOr, t->t_u32, 2, lo8, hi8);
                SpvId str_end = t->cur_blk;
                emitv(t, SpvOpBranch, 1, l_m);
                emitv(t, SpvOpLabel, 1, l_ok);
                SpvId w_ok = emit(t, SpvOpShiftRightLogical, t->t_u32, 2, rw0, sh);
                emitv(t, SpvOpBranch, 1, l_m);
                emitv(t, SpvOpLabel, 1, l_m);
                words[0] = emit(t, SpvOpPhi, t->t_u32, 4, w_str, str_end, w_ok, l_ok);
            }
        } else {
            int nwords = (int)((total + 31) / 32);
            if (has_const_off) mem_load_vsharp_const_n(t, base, is_direct, const_off, nwords, words);
            else mem_load_vsharp_n(t, base, is_direct, off, nwords, words);
        }
        uint32_t bo = 0;
        for (int i = 0; i < DF[dfmt].n; i++) {
            uint32_t b = DF[dfmt].bits[i];
            comp[i] = unpack_comp(t, words[bo / 32], bo % 32, b, nfmt);
            bo += b;
        }
        have = DF[dfmt].n;
    }
    int isint = nfmt == 4 || nfmt == 5;
    for (int i = 0; i < ncomp; i++) {
        SpvId val;
        uint32_t s = dsel[i];
        if (s >= 4 && s - 4 < (uint32_t)have) val = comp[s - 4];
        else if (s == 1 || (s >= 4 && s - 4 == 3)) val = isint ? t->c1 : (t->spv_opt ? ku(t, 0x3f800000u) : U(t, t->cf1));
        else val = t->c0;
        vset(t, vdata + i, val);
    }
}

// ------------------------------------------------------------------------------------------
// images

// Coordinate for OpImageQueryLod (never includes array layer).
static SpvId query_lod_coord(T* t, const SpvId c[3], uint32_t type, int promoted_1d) {
    if ((type == 8 || type == 12) && !promoted_1d) return c[0];
    if (type == 10 || type == 11) return emit(t, SpvOpCompositeConstruct, t->t_v3f, 3, c[0], c[1], c[2]);
    return emit(t, SpvOpCompositeConstruct, t->t_v2f, 2, c[0], c[1]);
}

static SpvId push_crop_mask(T* t) {
    if (t->spv_opt) {
        if (!t->cached_crop_mask) {
            SpvWords* prev = t->out_sec;
            t->out_sec = &t->prolog;
            SpvId p = emit(t, SpvOpAccessChain, spv_ptr(&t->m, SpvStoragePushConstant, t->t_u32), 2, t->push_var, ku(t, 4));
            t->cached_crop_mask = emit(t, SpvOpLoad, t->t_u32, 1, p);
            t->out_sec = prev;
        }
        return t->cached_crop_mask;
    }
    SpvId p = emit(t, SpvOpAccessChain, spv_ptr(&t->m, SpvStoragePushConstant, t->t_u32), 2, t->push_var, ku(t, 4));
    return emit(t, SpvOpLoad, t->t_u32, 1, p);
}
static SpvId push_crop_bda(T* t) {
    if (t->spv_opt) {
        if (!t->cached_crop_bda) {
            SpvWords* prev = t->out_sec;
            t->out_sec = &t->prolog;
            SpvId p = emit(t, SpvOpAccessChain, spv_ptr(&t->m, SpvStoragePushConstant, t->t_u64), 2, t->push_var, ku(t, 6));
            t->cached_crop_bda = emit(t, SpvOpLoad, t->t_u64, 1, p);
            t->out_sec = prev;
        }
        return t->cached_crop_bda;
    }
    SpvId p = emit(t, SpvOpAccessChain, spv_ptr(&t->m, SpvStoragePushConstant, t->t_u64), 2, t->push_var, ku(t, 6));
    return emit(t, SpvOpLoad, t->t_u64, 1, p);
}

// A filter often takes many taps from one image. Look ahead only to the
// next image instruction so single taps keep their existing shader binaries.
// Register equality is a hint only. Reuse requires the resolved image slot.
static int next_crop_tap(const T* t) {
    const GcnInst* current = &t->insts[t->cur_i].in;
    for (int i = t->cur_i + 1; i < t->ninst && !t->insts[i].leader; ++i) {
        const GcnInst* g = &t->insts[i].in;
        if (g->enc != GCN_MIMG) continue;
        const char* name = gcn_op_name(GCN_MIMG, g->op);
        return !((g->w1 ^ current->w1) & (31u << 16)) && name &&
               (!strncmp(name, "image_sample", 12) || !strncmp(name, "image_gather4", 13));
    }
    return 0;
}

static void crop_transform(T* t, SpvId w0, SpvId w1, SpvId* u, SpvId* v, SpvId* gx, SpvId* gy) {
    SpvId sx = emit(t, SpvOpCompositeExtract, t->t_f32, 2, w0, 0);
    SpvId sy = emit(t, SpvOpCompositeExtract, t->t_f32, 2, w0, 1);
    SpvId min_u = emit(t, SpvOpCompositeExtract, t->t_f32, 2, w0, 2);
    SpvId min_v = emit(t, SpvOpCompositeExtract, t->t_f32, 2, w0, 3);
    SpvId max_u = emit(t, SpvOpCompositeExtract, t->t_f32, 2, w1, 0);
    SpvId max_v = emit(t, SpvOpCompositeExtract, t->t_f32, 2, w1, 1);
    SpvId u_c = ext(t, t->t_f32, GLSLFClamp, 3, emit(t, SpvOpFMul, t->t_f32, 2, *u, sx), min_u, max_u);
    SpvId v_c = ext(t, t->t_f32, GLSLFClamp, 3, emit(t, SpvOpFMul, t->t_f32, 2, *v, sy), min_v, max_v);
    SpvId gx_c = 0, gy_c = 0;
    if (*gx) {
        SpvId sv = emit(t, SpvOpCompositeConstruct, t->t_v2f, 2, sx, sy);
        gx_c = emit(t, SpvOpFMul, t->t_v2f, 2, *gx, sv);
        gy_c = emit(t, SpvOpFMul, t->t_v2f, 2, *gy, sv);
    }
    *u = u_c;
    *v = v_c;
    *gx = gx_c;
    *gy = gy_c;
}

// Dynamically uniform 2D UV crop for padded target region views.
// Push constant member 4 = crop_mask (bit i = VS image i, bit 16+i = PS image i);
// member 6 = crop_bda -> float[32][8]: {scale_x, scale_y, min_u, min_v, max_u, max_v, 0, 0}.
static void crop_uv_2d(T* t, int slot, SpvId* u, SpvId* v, SpvId* gx, SpvId* gy) {
    if (t->crop.enabled && t->crop.slot == slot) {
        // Only the first tap may dereference the BDA, which can be null or
        // shorter than this slot when its mask bit is clear. Select the
        // original values on that path, including signed zeros and NaNs.
        SpvId a = *u, b = *v, dx = *gx, dy = *gy;
        crop_transform(t, t->crop.rect, t->crop.limit, &a, &b, &dx, &dy);
        *u = sel(t, t->t_f32, t->crop.enabled, a, *u);
        *v = sel(t, t->t_f32, t->crop.enabled, b, *v);
        if (*gx) {
            *gx = sel(t, t->t_v2f, t->crop.enabled, dx, *gx);
            *gy = sel(t, t->t_v2f, t->crop.enabled, dy, *gy);
        }
        return;
    }
    t->crop.enabled = 0;
    unsigned bit_idx = (unsigned)slot + (t->ps ? 16u : 0u);
    SpvId mask = push_crop_mask(t);
    SpvId masked = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, mask, ku(t, 1u << bit_idx));
    SpvId do_crop = emit(t, SpvOpINotEqual, t->t_bool, 2, masked, t->c0);
    SpvId l_then = spv_id(&t->m), l_else = spv_id(&t->m), l_merge = spv_id(&t->m);
    emitv(t, SpvOpSelectionMerge, 2, l_merge, 0);
    emitv(t, SpvOpBranchConditional, 3, do_crop, l_then, l_else);

    emitv(t, SpvOpLabel, 1, l_then);
    SpvId bda = push_crop_bda(t);
    SpvId addr0 = bit_idx ? emit(t, SpvOpIAdd, t->t_u64, 2, bda, spv_const_u64(&t->m, (uint64_t)bit_idx * 32)) : bda;
    SpvId addr1 = emit(t, SpvOpIAdd, t->t_u64, 2, addr0, spv_const_u64(&t->m, 16));
    SpvId w0 = psb_load(t, addr0, t->t_v4f, t->t_psb_v4f, 4);
    SpvId w1 = psb_load(t, addr1, t->t_v2f, t->t_psb_v2f, 4);
    SpvId u_c = *u, v_c = *v, gx_c = *gx, gy_c = *gy;
    crop_transform(t, w0, w1, &u_c, &v_c, &gx_c, &gy_c);
    emitv(t, SpvOpBranch, 1, l_merge);

    emitv(t, SpvOpLabel, 1, l_else);
    emitv(t, SpvOpBranch, 1, l_merge);

    emitv(t, SpvOpLabel, 1, l_merge);
    if (t->crop.reuse && next_crop_tap(t)) {
        SpvId zero[] = {t->cf0, t->cf0, t->cf0, t->cf0};
        SpvId z4 = spv_const_composite(&t->m, t->t_v4f, zero, 4);
        SpvId z2 = spv_const_composite(&t->m, t->t_v2f, zero, 2);
        t->crop.slot = slot;
        t->crop.enabled = do_crop;
        t->crop.rect = emit(t, SpvOpPhi, t->t_v4f, 4, w0, l_then, z4, l_else);
        t->crop.limit = emit(t, SpvOpPhi, t->t_v2f, 4, w1, l_then, z2, l_else);
    }
    *u = emit(t, SpvOpPhi, t->t_f32, 4, u_c, l_then, *u, l_else);
    *v = emit(t, SpvOpPhi, t->t_f32, 4, v_c, l_then, *v, l_else);
    if (*gx) {
        *gx = emit(t, SpvOpPhi, t->t_v2f, 4, gx_c, l_then, *gx, l_else);
        *gy = emit(t, SpvOpPhi, t->t_v2f, 4, gy_c, l_then, *gy, l_else);
    }
}

// Texel offsets on samples must be constants in Vulkan; GCN takes them from a VGPR. Add them to
// the coordinates instead, scaled by the size of the level that is sampled.
static SpvId apply_offset(T* t, SpvId img, SpvId si, SpvId coord, SpvId qcoord, uint32_t vk_ncoord,
                          uint32_t type, int promoted_1d, SpvId offset, SpvId lod) {
    if (vk_ncoord == 1 || type == 11) return coord;
    SpvId level;
    if (lod) level = emit(t, SpvOpConvertFToS, t->t_i32, 1, lod);
    else if (t->ps) {
        SpvId q = emit(t, SpvOpImageQueryLod, t->t_v2f, 2, si, qcoord);
        level = emit(t, SpvOpConvertFToS, t->t_i32, 1, emit(t, SpvOpCompositeExtract, t->t_f32, 2, q, 0));
    } else level = ki(t, 0);
    uint32_t dims = (type == 10 || type == 13 || (type == 12 && promoted_1d)) ? 3 : 2;  // size query width
    SpvId szt = dims == 3 ? t->t_v3i : t->t_v2i;
    SpvId size = emit(t, SpvOpImageQuerySizeLod, szt, 2, img, level);
    SpvId sx = emit(t, SpvOpConvertSToF, t->t_f32, 1, emit(t, SpvOpCompositeExtract, t->t_i32, 2, size, 0));
    SpvId ox = emit(t, SpvOpConvertSToF, t->t_f32, 1, emit(t, SpvOpCompositeExtract, t->t_i32, 2, offset, 0));
    SpvId c[3];
    for (uint32_t i = 0; i < vk_ncoord; i++) c[i] = emit(t, SpvOpCompositeExtract, t->t_f32, 2, coord, i);
    c[0] = emit(t, SpvOpFAdd, t->t_f32, 2, c[0], emit(t, SpvOpFDiv, t->t_f32, 2, ox, sx));
    if (!promoted_1d && type != 12) {
        SpvId sy = emit(t, SpvOpConvertSToF, t->t_f32, 1, emit(t, SpvOpCompositeExtract, t->t_i32, 2, size, 1));
        SpvId oy = emit(t, SpvOpConvertSToF, t->t_f32, 1, emit(t, SpvOpCompositeExtract, t->t_i32, 2, offset, 1));
        c[1] = emit(t, SpvOpFAdd, t->t_f32, 2, c[1], emit(t, SpvOpFDiv, t->t_f32, 2, oy, sy));
    }
    if (type == 10) {
        SpvId sz = emit(t, SpvOpConvertSToF, t->t_f32, 1, emit(t, SpvOpCompositeExtract, t->t_i32, 2, size, 2));
        SpvId oz = emit(t, SpvOpConvertSToF, t->t_f32, 1, emit(t, SpvOpCompositeExtract, t->t_i32, 2, offset, 2));
        c[2] = emit(t, SpvOpFAdd, t->t_f32, 2, c[2], emit(t, SpvOpFDiv, t->t_f32, 2, oz, sz));
    }
    return vk_ncoord == 2 ? emit(t, SpvOpCompositeConstruct, t->t_v2f, 2, c[0], c[1])
                          : emit(t, SpvOpCompositeConstruct, t->t_v3f, 3, c[0], c[1], c[2]);
}
static void do_mimg(T* t, const GcnInst* in) {
    uint32_t d = in->w0, e = in->w1;
    const char* nm = gcn_op_name(GCN_MIMG, in->op);
    if (!nm) { unsupported(t, "mimg?"); return; }
    unsigned dmask = (d >> 8) & 15, da = (d >> 14) & 1;
    unsigned vaddr = e & 0xff, vdata = (e >> 8) & 0xff, srsrc = ((e >> 16) & 0x1f) * 4, ssamp = ((e >> 21) & 0x1f) * 4;
    int is_store = !strncmp(nm, "image_store", 11);
    if (is_store && strcmp(nm, "image_store") && strcmp(nm, "image_store_mip")) { unsupported(t, nm); return; }
    int ii = image_res(t, srsrc, is_store);
    if (ii < 0) {
        if (gcnx_debug()) fprintf(stderr, "untraced T# s[%u:%u] kinds %d %d\n", srsrc, srsrc + 7, t->prov[srsrc].kind, t->prov[srsrc + 4].kind);
        unsupported(t, "image(untraced T#)");
        return;
    }
    GcnResource* res = &t->out->images[ii];
    int is_int = res->is_int;
    int promoted_1d = t->in->promote_1d_to_2d && (res->type == 8 || res->type == 12);
    SpvId comp_t = is_int == 1 ? t->t_u32 : is_int ? t->t_i32 : t->t_f32;
    SpvId vec4 = is_int == 1 ? t->t_v4u : is_int ? t->t_v4i : t->t_v4f;
    SpvId img = emit(t, SpvOpLoad, t->img_type[ii], 1, t->img_var[ii]);
    uint32_t ncoord = img_dim_count(res->type);
    if (res->type == 9 && da) ncoord = 3;
    unsigned va = vaddr;
    if (t->out->n_mimg < UINT16_MAX) t->out->n_mimg++;
    if (is_store) {
        if (res->type == 11) { unsupported(t, "image_store(cube)"); return; }
        t->use_storage_img_write = 1;
        SpvId c[3];
        for (uint32_t i = 0; i < ncoord; i++) c[i] = I(t, ld(t, vreg(t, va++)));
        if (!strcmp(nm, "image_store_mip")) va++;  // mip level bound via VkImageView
        SpvId coord;
        if (promoted_1d) {
            coord = res->type == 8 ? emit(t, SpvOpCompositeConstruct, t->t_v2i, 2, c[0], ki(t, 0))
                                   : emit(t, SpvOpCompositeConstruct, t->t_v3i, 3, c[0], ki(t, 0), c[1]);
        } else {
            SpvId ct = ncoord == 1 ? t->t_i32 : ncoord == 2 ? t->t_v2i : t->t_v3i;
            coord = ncoord == 1 ? c[0] : ncoord == 2 ? emit(t, SpvOpCompositeConstruct, ct, 2, c[0], c[1])
                                                     : emit(t, SpvOpCompositeConstruct, ct, 3, c[0], c[1], c[2]);
        }
        SpvId comp[4];
        unsigned k = 0;
        SpvId zero_c = is_int == 1 ? t->c0 : is_int ? ki(t, 0) : t->cf0;
        for (int i = 0; i < 4; i++) {
            if (dmask & (1u << i)) {
                SpvId raw = ld(t, vreg(t, vdata + k++));
                comp[i] = is_int == 1 ? raw : is_int ? I(t, raw) : F(t, raw);
            } else {
                comp[i] = zero_c;
            }
        }
        SpvId texel = emit(t, SpvOpCompositeConstruct, vec4, 4, comp[0], comp[1], comp[2], comp[3]);
        if (t->cur_exec_dyn) {
            SpvId act = lane_active(t);
            SpvId l_act = spv_id(&t->m), l_done = spv_id(&t->m);
            emitv(t, SpvOpSelectionMerge, 2, l_done, 0);
            emitv(t, SpvOpBranchConditional, 3, act, l_act, l_done);
            emitv(t, SpvOpLabel, 1, l_act);
            emitv(t, SpvOpImageWrite, 3, img, coord, texel);
            emitv(t, SpvOpBranch, 1, l_done);
            emitv(t, SpvOpLabel, 1, l_done);
        } else {
            emitv(t, SpvOpImageWrite, 3, img, coord, texel);
        }
        return;
    }
    SpvId result = 0;
    int result_scalar = 0;
    int is_cmp_sample = 0;
    int is_load = !strncmp(nm, "image_load", 10);
    int is_lod = !strcmp(nm, "image_get_lod");
    if (is_load) {
        if (strcmp(nm, "image_load_mip") && strcmp(nm, "image_load")) { unsupported(t, nm); return; }
        SpvId c[3];
        for (uint32_t i = 0; i < ncoord; i++) c[i] = I(t, ld(t, vreg(t, va++)));
        SpvId lod = !strcmp(nm, "image_load_mip") ? I(t, ld(t, vreg(t, va++))) : ki(t, 0);
        SpvId coord;
        if (promoted_1d) {
            coord = res->type == 8 ? emit(t, SpvOpCompositeConstruct, t->t_v2i, 2, c[0], ki(t, 0))
                                   : emit(t, SpvOpCompositeConstruct, t->t_v3i, 3, c[0], ki(t, 0), c[1]);
        } else {
            SpvId ct = ncoord == 1 ? t->t_i32 : ncoord == 2 ? t->t_v2i : t->t_v3i;
            coord = ncoord == 1 ? c[0] : ncoord == 2 ? emit(t, SpvOpCompositeConstruct, ct, 2, c[0], c[1])
                                                     : emit(t, SpvOpCompositeConstruct, ct, 3, c[0], c[1], c[2]);
        }
        if (res->type == 11) { unsupported(t, "image_load(cube)"); return; }
        result = emit(t, SpvOpImageFetch, vec4, 4, img, coord, 2 /*Lod*/, lod);
    } else {
        res->load_only = 0;
        const char* mods = nm + (!strncmp(nm, "image_sample", 12) ? 12 : 13);
        int gather = !strncmp(nm, "image_gather4", 13);
        int has_o = strstr(mods, "_o") != NULL && mods[strlen(mods) - 1] == 'o';
        const char* cpos = strstr(mods, "_c");
        int has_c = cpos && (cpos[2] == '\0' || cpos[2] == '_');
        is_cmp_sample = has_c;
        int has_cl = strstr(mods, "_cl") != NULL;
        int has_b = strstr(mods, "_b") != NULL;
        int has_l = strstr(mods, "_l") != NULL && strstr(mods, "_lz") == NULL;
        int has_lz = strstr(mods, "_lz") != NULL;
        int has_d = strstr(mods, "_d") != NULL || strstr(mods, "_cd") != NULL;
        if ((has_c && (is_int || res->type == 10 || is_lod)) ||
            (has_d && (has_b || has_l || has_lz || has_cl || gather || is_lod || res->type == 11)) ||
            (gather && !promoted_1d && (res->type == 8 || res->type == 12 || res->type == 10)) ||
            (gather && !has_c && (has_b || has_l || has_cl))) {
            unsupported(t, nm);
            return;
        }
        int si = sampler_res(t, ssamp, has_c);
        if (si < 0) { unsupported(t, "image(untraced S#)"); return; }
        // GCN Sea Islands MIMG vaddr order: [offset], [bias], [zcompare/dref], [derivs], [coords], [lod], [clamp]
        SpvId offset = 0, bias = 0, dref = 0, lod = 0, lod_clamp = 0, gx = 0, gy = 0;
        if (has_o) {
            SpvId o = ld(t, vreg(t, va++));
            SpvId ox = emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, I(t, o), ku(t, 0), ku(t, 6));
            SpvId oy = emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, I(t, o), ku(t, 8), ku(t, 6));
            SpvId oz = emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, I(t, o), ku(t, 16), ku(t, 6));
            offset = promoted_1d ? emit(t, SpvOpCompositeConstruct, t->t_v2i, 2, ox, ki(t, 0))
                     : ncoord >= 3 && res->type == 10 ? emit(t, SpvOpCompositeConstruct, t->t_v3i, 3, ox, oy, oz)
                     : ncoord == 1 ? ox : emit(t, SpvOpCompositeConstruct, t->t_v2i, 2, ox, oy);
        }
        if (has_b) bias = F(t, ld(t, vreg(t, va++)));
        if (has_c) dref = F(t, ld(t, vreg(t, va++)));
        if (has_d) {
            // explicit gradients: d/dx for each dimension, then d/dy (array slices have none)
            unsigned nd = (res->type == 8 || res->type == 12) ? 1 : res->type == 10 ? 3 : 2;
            SpvId g[6];
            for (unsigned i = 0; i < 2 * nd; i++) g[i] = F(t, ld(t, vreg(t, va++)));
            if (promoted_1d) {
                gx = emit(t, SpvOpCompositeConstruct, t->t_v2f, 2, g[0], t->cf0);
                gy = emit(t, SpvOpCompositeConstruct, t->t_v2f, 2, g[1], t->cf0);
            } else {
                SpvId gt = nd == 1 ? t->t_f32 : nd == 2 ? t->t_v2f : t->t_v3f;
                gx = nd == 1 ? g[0] : nd == 2 ? emit(t, SpvOpCompositeConstruct, gt, 2, g[0], g[1])
                                              : emit(t, SpvOpCompositeConstruct, gt, 3, g[0], g[1], g[2]);
                gy = nd == 1 ? g[1] : nd == 2 ? emit(t, SpvOpCompositeConstruct, gt, 2, g[2], g[3])
                                              : emit(t, SpvOpCompositeConstruct, gt, 3, g[3], g[4], g[5]);
            }
        }
        SpvId c[3] = {0, 0, 0};
        for (uint32_t i = 0; i < ncoord; i++) c[i] = F(t, ld(t, vreg(t, va++)));
        if (has_l) lod = F(t, ld(t, vreg(t, va++)));
        if (has_cl) lod_clamp = F(t, ld(t, vreg(t, va++)));
        if (has_lz || (!t->ps && !has_l && !has_d && !has_cl)) lod = t->cf0;
        uint32_t vk_ncoord = ncoord;
        if (promoted_1d) {
            SpvId v_row;
            if (t->spv_opt) {
                if (!t->cached_1d_vrow[ii]) {
                    SpvWords* prev = t->out_sec;
                    t->out_sec = &t->prolog;
                    SpvId pimg = emit(t, SpvOpLoad, t->img_type[ii], 1, t->img_var[ii]);
                    SpvId szt = res->type == 12 ? t->t_v3i : t->t_v2i;
                    SpvId sz = emit(t, SpvOpImageQuerySizeLod, szt, 2, pimg, ki(t, 0));
                    SpvId h = emit(t, SpvOpConvertSToF, t->t_f32, 1, emit(t, SpvOpCompositeExtract, t->t_i32, 2, sz, 1));
                    t->cached_1d_vrow[ii] = emit(t, SpvOpFDiv, t->t_f32, 2, kf(t, 0.5f), h);
                    t->out_sec = prev;
                }
                v_row = t->cached_1d_vrow[ii];
            } else {
                SpvId szt = res->type == 12 ? t->t_v3i : t->t_v2i;
                SpvId sz = emit(t, SpvOpImageQuerySizeLod, szt, 2, img, ki(t, 0));
                SpvId h = emit(t, SpvOpConvertSToF, t->t_f32, 1, emit(t, SpvOpCompositeExtract, t->t_i32, 2, sz, 1));
                v_row = emit(t, SpvOpFDiv, t->t_f32, 2, kf(t, 0.5f), h);
            }
            if (res->type == 12) c[2] = c[1];
            c[1] = v_row;
            vk_ncoord = res->type == 12 ? 3 : 2;
        } else if (res->type == 11) {
            // GCN cube coordinates (s,t in [1,2] on face f) -> a direction vector
            SpvId u = t->spv_opt
                          ? ext(t, t->t_f32, GLSLFma, 3, c[0], kf(t, 2.0f), kf(t, -3.0f))
                          : emit(t, SpvOpFMul, t->t_f32, 2, emit(t, SpvOpFSub, t->t_f32, 2, c[0], kf(t, 1.5f)), kf(t, 2.0f));
            SpvId v = t->spv_opt
                          ? ext(t, t->t_f32, GLSLFma, 3, c[1], kf(t, 2.0f), kf(t, -3.0f))
                          : emit(t, SpvOpFMul, t->t_f32, 2, emit(t, SpvOpFSub, t->t_f32, 2, c[1], kf(t, 1.5f)), kf(t, 2.0f));
            SpvId f = ext(t, t->t_f32, GLSLRoundEven, 1, c[2]);
            SpvId nu = fneg(t, u), nv = fneg(t, v), p1 = t->cf1, n1 = kf(t, -1.0f);
            SpvId x, y, z;
            if (t->spv_opt) {
                SpvId is0 = emit(t, SpvOpFOrdEqual, t->t_bool, 2, f, t->cf0);
                SpvId is1 = emit(t, SpvOpFOrdEqual, t->t_bool, 2, f, t->cf1);
                SpvId is2 = emit(t, SpvOpFOrdEqual, t->t_bool, 2, f, kf(t, 2.0f));
                SpvId is3 = emit(t, SpvOpFOrdEqual, t->t_bool, 2, f, kf(t, 3.0f));
                SpvId is4 = emit(t, SpvOpFOrdEqual, t->t_bool, 2, f, kf(t, 4.0f));
                // The reference chain defaults to face 5 for out-of-range and NaN inputs too.
                SpvId pos_x = emit(t, SpvOpLogicalOr, t->t_bool, 2, is2,
                                   emit(t, SpvOpLogicalOr, t->t_bool, 2, is3, is4));
                x = sel(t, t->t_f32, is0, p1, sel(t, t->t_f32, is1, n1, sel(t, t->t_f32, pos_x, u, nu)));
                y = sel(t, t->t_f32, is2, p1, sel(t, t->t_f32, is3, n1, nv));
                z = sel(t, t->t_f32, is0, nu, sel(t, t->t_f32, is1, u,
                        sel(t, t->t_f32, is2, v, sel(t, t->t_f32, is3, nv, sel(t, t->t_f32, is4, p1, n1)))));
            } else {
                SpvId X[6] = {p1, n1, u, u, u, nu}, Y[6] = {nv, nv, p1, n1, nv, nv}, Z[6] = {nu, u, v, nv, p1, n1};
                x = X[5]; y = Y[5]; z = Z[5];
                for (int k = 4; k >= 0; k--) {
                    SpvId is = emit(t, SpvOpFOrdEqual, t->t_bool, 2, f, kf(t, (float)k));
                    x = sel(t, t->t_f32, is, X[k], x);
                    y = sel(t, t->t_f32, is, Y[k], y);
                    z = sel(t, t->t_f32, is, Z[k], z);
                }
            }
            c[0] = x; c[1] = y; c[2] = z;
            offset = 0;
        }
        if (t->in->crop_uv && ii < 16 && !is_lod && (res->type == 9 || res->type == 13 || promoted_1d))
            crop_uv_2d(t, ii, &c[0], &c[1], &gx, &gy);
        // Emit OpSampledImage after crop_uv_2d so it sits in the same basic block as its consumers
        // (required by SPIR-V validation rules).
        SpvId smp = emit(t, SpvOpLoad, t->t_sampler, 1, t->smp_var[si]);
        SpvId sit = spv_type(&t->m, SpvOpTypeSampledImage, (uint32_t[]){t->img_type[ii]}, 1);
        SpvId si_ = emit(t, SpvOpSampledImage, sit, 2, img, smp);
        SpvId ct = vk_ncoord == 1 ? t->t_f32 : vk_ncoord == 2 ? t->t_v2f : t->t_v3f;
        SpvId coord = vk_ncoord == 1 ? c[0] : vk_ncoord == 2 ? emit(t, SpvOpCompositeConstruct, ct, 2, c[0], c[1])
                                                             : emit(t, SpvOpCompositeConstruct, ct, 3, c[0], c[1], c[2]);
        SpvId qcoord = 0;
        if (is_lod || (!gather && (lod_clamp || offset))) {
            if ((res->type == 9 && vk_ncoord == 2) || (promoted_1d && res->type == 8) ||
                res->type == 10 || res->type == 11 || (res->type == 8 && !promoted_1d))
                qcoord = coord;
            else
                qcoord = query_lod_coord(t, c, res->type, promoted_1d);
        }
        if (is_lod) {
            if (!t->ps) { unsupported(t, nm); return; }
            SpvId q = emit(t, SpvOpImageQueryLod, t->t_v2f, 2, si_, qcoord);
            SpvId q0 = emit(t, SpvOpCompositeExtract, t->t_f32, 2, q, 0), q1 = emit(t, SpvOpCompositeExtract, t->t_f32, 2, q, 1);
            result = emit(t, SpvOpCompositeConstruct, t->t_v4f, 4, q0, q1, t->cf0, t->cf0);
            comp_t = t->t_f32;
            is_int = 0;
        } else if (gather) {
            if (has_c) {
                // OpImageDrefGather has no Component operand and no Lod/Bias operand (always mip 0).
                if (offset) result = emit(t, SpvOpImageDrefGather, t->t_v4f, 5, si_, coord, dref, 0x10 /*Offset*/, offset);
                else result = emit(t, SpvOpImageDrefGather, t->t_v4f, 3, si_, coord, dref);
                comp_t = t->t_f32;
                is_int = 0;
            } else {
                uint32_t compi = dmask & 1 ? 0 : dmask & 2 ? 1 : dmask & 4 ? 2 : 3;
                if (offset) result = emit(t, SpvOpImageGather, vec4, 5, si_, coord, ku(t, compi), 0x10 /*Offset*/, offset);
                else result = emit(t, SpvOpImageGather, vec4, 3, si_, coord, ku(t, compi));
            }
            dmask = 15;
        } else {
            if (lod_clamp) {
                SpvId base_lod;
                if (t->ps) {
                    SpvId q = emit(t, SpvOpImageQueryLod, t->t_v2f, 2, si_, qcoord);
                    base_lod = emit(t, SpvOpCompositeExtract, t->t_f32, 2, q, 1);
                } else base_lod = t->cf0;
                if (bias) base_lod = emit(t, SpvOpFAdd, t->t_f32, 2, base_lod, bias);
                lod = ext(t, t->t_f32, GLSLNMax, 2, base_lod, lod_clamp);
            }
            if (offset) coord = apply_offset(t, img, si_, coord, qcoord, vk_ncoord, res->type, promoted_1d, offset, lod);
            if (has_c) {
                result_scalar = 1;
                if (gx) result = emit(t, SpvOpImageSampleDrefExplicitLod, t->t_f32, 6, si_, coord, dref, 0x4 /*Grad*/, gx, gy);
                else if (lod) result = emit(t, SpvOpImageSampleDrefExplicitLod, t->t_f32, 5, si_, coord, dref, 0x2 /*Lod*/, lod);
                else if (bias) result = emit(t, SpvOpImageSampleDrefImplicitLod, t->t_f32, 5, si_, coord, dref, 0x1 /*Bias*/, bias);
                else result = emit(t, SpvOpImageSampleDrefImplicitLod, t->t_f32, 3, si_, coord, dref);
            } else {
                if (gx) result = emit(t, SpvOpImageSampleExplicitLod, vec4, 5, si_, coord, 0x4 /*Grad*/, gx, gy);
                else if (lod) result = emit(t, SpvOpImageSampleExplicitLod, vec4, 4, si_, coord, 0x2, lod);
                else if (bias) result = emit(t, SpvOpImageSampleImplicitLod, vec4, 4, si_, coord, 0x1, bias);
                else result = emit(t, SpvOpImageSampleImplicitLod, vec4, 2, si_, coord);
            }
        }
    }
    unsigned k = 0;
    if (result_scalar) {
        SpvId bits = U(t, result);
        for (int i = 0; i < 4; i++) {
            if (!(dmask & (1u << i))) continue;
            unsigned dst_v = vdata + k++;
            int old_cls = (t->spv_opt && t->cur_exec_dyn) ? vreg_fclass(t, dst_v) : 4;
            vset(t, dst_v, bits);
            if (t->spv_opt && is_cmp_sample) vreg_set_fclass(t, dst_v, min2i(4, old_cls));
        }
    } else {
        for (int i = 0; i < 4; i++) {
            if (!(dmask & (1u << i))) continue;
            unsigned dst_v = vdata + k++;
            int old_cls = (t->spv_opt && t->cur_exec_dyn) ? vreg_fclass(t, dst_v) : 4;
            SpvId c = emit(t, SpvOpCompositeExtract, comp_t, 2, result, i);
            vset(t, dst_v, is_int == 1 ? c : is_int ? UI(t, c) : U(t, c));
            if (t->spv_opt && is_cmp_sample) vreg_set_fclass(t, dst_v, min2i(4, old_cls));
        }
    }
}

// true if the condition holds for any pixel of this 2x2 quad (helper pixels included)
static SpvId quad_any(T* t, SpvId b) {
    t->use_quad = 1;
    if (t->spv_opt)
        return spv_subgroup_quad_or(&t->m, t->out_sec, t->t_bool, ku(t, SpvScopeSubgroup), b, t->c0, t->c1);
    SpvId u = b2u(t, b);
    u = emit(t, SpvOpBitwiseOr, t->t_u32, 2, u,
             spv_subgroup_quad_swap(&t->m, t->out_sec, t->t_u32, ku(t, SpvScopeSubgroup), u, t->c0));
    u = emit(t, SpvOpBitwiseOr, t->t_u32, 2, u,
             spv_subgroup_quad_swap(&t->m, t->out_sec, t->t_u32, ku(t, SpvScopeSubgroup), u, t->c1));
    return emit(t, SpvOpINotEqual, t->t_bool, 2, u, t->c0);
}

static SpvId get_lds(T* t) {
    if (!t->lds_var) {
        uint32_t dwords = t->in->cs_lds_dwords;
        if (!dwords) {
            uint32_t blocks = (t->in->cs_pgm_rsrc2 >> 15) & 0x1ffu;
            dwords = blocks ? blocks * 128u : 4096u;
        }
        if (dwords > 16384u) dwords = 16384u;
        t->lds_dwords = dwords;
        SpvId arr = spv_array(&t->m, t->t_u32, dwords);
        t->lds_var = global_var(t, arr, SpvStorageWorkgroup, 1);
        spv_name(&t->m, t->lds_var, "lds");
    }
    return t->lds_var;
}

static SpvId lds_ptr(T* t, SpvId addr_bytes, uint32_t byte_off) {
    SpvId lds = get_lds(t);
    SpvId ba = byte_off ? emit(t, SpvOpIAdd, t->t_u32, 2, addr_bytes, ku(t, byte_off)) : addr_bytes;
    SpvId idx = emit(t, SpvOpShiftRightLogical, t->t_u32, 2, ba, ku(t, 2));
    if ((t->lds_dwords & (t->lds_dwords - 1u)) == 0)
        idx = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, idx, ku(t, t->lds_dwords - 1u));
    else
        idx = ext(t, t->t_u32, GLSLUMin, 2, idx, ku(t, t->lds_dwords - 1u));
    return emit(t, SpvOpAccessChain, spv_ptr(&t->m, SpvStorageWorkgroup, t->t_u32), 2, lds, idx);
}

static void lds_store_u32(T* t, SpvId addr_bytes, uint32_t byte_off, SpvId val) {
    SpvId p = lds_ptr(t, addr_bytes, byte_off);
    if (t->cur_exec_dyn) {
        SpvId act = lane_active(t);
        SpvId l_act = spv_id(&t->m), l_done = spv_id(&t->m);
        emitv(t, SpvOpSelectionMerge, 2, l_done, 0);
        emitv(t, SpvOpBranchConditional, 3, act, l_act, l_done);
        emitv(t, SpvOpLabel, 1, l_act);
        emitv(t, SpvOpStore, 2, p, val);
        emitv(t, SpvOpBranch, 1, l_done);
        emitv(t, SpvOpLabel, 1, l_done);
    } else {
        emitv(t, SpvOpStore, 2, p, val);
    }
}

// Basic LDS DS operations for compute shaders (Workgroup storage class array).
static int do_ds_lds(T* t, const GcnInst* in) {
    if (!t->cs || ((in->w0 >> 17) & 1)) return 0;  // GDS or non-CS not handled here
    uint32_t off0 = in->w0 & 0xff, off1 = (in->w0 >> 8) & 0xff, off16 = in->w0 & 0xffff;
    unsigned addr_r = in->w1 & 0xff, data0 = (in->w1 >> 8) & 0xff, data1 = (in->w1 >> 16) & 0xff,
             vdst = (in->w1 >> 24) & 0xff;
    SpvId addr = ld(t, vreg(t, addr_r));
    switch (in->op) {
    case 13:  // ds_write_b32
        lds_store_u32(t, addr, off16, ld(t, vreg(t, data0)));
        return 1;
    case 14:  // ds_write2_b32
        lds_store_u32(t, addr, off0 * 4u, ld(t, vreg(t, data0)));
        lds_store_u32(t, addr, off1 * 4u, ld(t, vreg(t, data1)));
        return 1;
    case 15:  // ds_write2st64_b32
        lds_store_u32(t, addr, off0 * 256u, ld(t, vreg(t, data0)));
        lds_store_u32(t, addr, off1 * 256u, ld(t, vreg(t, data1)));
        return 1;
    case 77:  // ds_write_b64
        lds_store_u32(t, addr, off16, ld(t, vreg(t, data0)));
        lds_store_u32(t, addr, off16 + 4u, ld(t, vreg(t, data0 + 1)));
        return 1;
    case 54:  // ds_read_b32
        vset(t, vdst, emit(t, SpvOpLoad, t->t_u32, 1, lds_ptr(t, addr, off16)));
        return 1;
    case 55:  // ds_read2_b32
        vset(t, vdst, emit(t, SpvOpLoad, t->t_u32, 1, lds_ptr(t, addr, off0 * 4u)));
        vset(t, vdst + 1, emit(t, SpvOpLoad, t->t_u32, 1, lds_ptr(t, addr, off1 * 4u)));
        return 1;
    case 56:  // ds_read2st64_b32
        vset(t, vdst, emit(t, SpvOpLoad, t->t_u32, 1, lds_ptr(t, addr, off0 * 256u)));
        vset(t, vdst + 1, emit(t, SpvOpLoad, t->t_u32, 1, lds_ptr(t, addr, off1 * 256u)));
        return 1;
    case 118: // ds_read_b64
        vset(t, vdst, emit(t, SpvOpLoad, t->t_u32, 1, lds_ptr(t, addr, off16)));
        vset(t, vdst + 1, emit(t, SpvOpLoad, t->t_u32, 1, lds_ptr(t, addr, off16 + 4u)));
        return 1;
    default:
        return 0;
    }
}

// ds_swizzle_b32: lanes trading values. Pixel shaders use the quad form to read their 2x2
// neighbours (hand-made screen-space gradients). Vulkan's quad broadcast numbers a quad's
// pixels the same way GCN does (0 top-left, 1 top-right, 2 bottom-left, 3 bottom-right).
static void do_ds_swizzle(T* t, const GcnInst* in) {
    uint32_t off = in->w0 & 0xffff, addr = in->w1 & 0xff, vdst = (in->w1 >> 24) & 0xff;
    unsigned s[4];
    if (off & 0x8000) {
        for (int i = 0; i < 4; i++) s[i] = (off >> (2 * i)) & 3;
    } else {
        unsigned am = off & 31, om = (off >> 5) & 31, xm = (off >> 10) & 31;
        if ((am & 0x1c) != 0x1c || (om & 0x1c) || (xm & 0x1c)) { unsupported(t, "ds_swizzle(bitmask)"); return; }
        for (unsigned i = 0; i < 4; i++) s[i] = (((i & am) | om) ^ xm) & 3;
    }
    if (!t->ps) { unsupported(t, "ds_swizzle(vs)"); return; }
    int src_cls = t->spv_opt ? vreg_fclass(t, addr) : 0;
    int old_cls = (t->spv_opt && t->cur_exec_dyn) ? vreg_fclass(t, vdst) : 4;
    SpvId v = ld(t, vreg(t, addr));
    // Fast paths: identity, and the three single-instruction QuadSwap permutations
    // (0x80b1 horizontal, 0x804e vertical, 0x801b diagonal, or equivalent bitmask encodings).
    if (s[0] == 0 && s[1] == 1 && s[2] == 2 && s[3] == 3) {
        vset(t, vdst, v);
        if (t->spv_opt && src_cls) vreg_set_fclass(t, vdst, min2i(src_cls, old_cls));
        return;
    }
    t->use_quad = 1;
    if (s[0] == 1 && s[1] == 0 && s[2] == 3 && s[3] == 2) {
        vset(t, vdst, emit(t, SpvOpGroupNonUniformQuadSwap, t->t_u32, 3, ku(t, 3), v, ku(t, 0)));
        if (t->spv_opt && src_cls) vreg_set_fclass(t, vdst, min2i(src_cls, old_cls));
        return;
    }
    if (s[0] == 2 && s[1] == 3 && s[2] == 0 && s[3] == 1) {
        vset(t, vdst, emit(t, SpvOpGroupNonUniformQuadSwap, t->t_u32, 3, ku(t, 3), v, ku(t, 1)));
        if (t->spv_opt && src_cls) vreg_set_fclass(t, vdst, min2i(src_cls, old_cls));
        return;
    }
    if (s[0] == 3 && s[1] == 2 && s[2] == 1 && s[3] == 0) {
        vset(t, vdst, emit(t, SpvOpGroupNonUniformQuadSwap, t->t_u32, 3, ku(t, 3), v, ku(t, 2)));
        if (t->spv_opt && src_cls) vreg_set_fclass(t, vdst, min2i(src_cls, old_cls));
        return;
    }
    SpvId b[4] = {0, 0, 0, 0};
    for (int i = 0; i < 4; i++)
        if (!b[s[i]]) b[s[i]] = emit(t, SpvOpGroupNonUniformQuadBroadcast, t->t_u32, 3, ku(t, 3 /*Subgroup*/), v, ku(t, s[i]));
    SpvId r = b[s[0]];
    if (s[1] != s[0] || s[2] != s[0] || s[3] != s[0]) {
        if (!t->in_sglane) {
            t->in_sglane = global_var(t, t->t_u32, SpvStorageInput, 1);
            deco(t, t->in_sglane, SpvDecorationBuiltIn, 1, SpvBuiltInSubgroupLocalInvocationId);
            deco(t, t->in_sglane, SpvDecorationFlat, 0);
        }
        SpvId q = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, emit(t, SpvOpLoad, t->t_u32, 1, t->in_sglane), ku(t, 3));
        r = b[s[3]];
        for (int i = 2; i >= 0; i--) r = sel(t, t->t_u32, emit(t, SpvOpIEqual, t->t_bool, 2, q, ku(t, i)), b[s[i]], r);
    }
    vset(t, vdst, r);
    if (t->spv_opt && src_cls) vreg_set_fclass(t, vdst, min2i(src_cls, old_cls));
}

// ------------------------------------------------------------------------------------------
// pixel shader inputs and exports
static SpvId ps_input(T* t, unsigned attr) {
    if (attr >= 32) attr = 31;
    if (!t->in_attr[attr]) {
        uint32_t cntl = t->in->ps_input_cntl[attr];
        uint32_t loc = cntl ? (cntl & 0x1f) : attr;
        t->in_attr[attr] = global_var(t, t->t_v4f, SpvStorageInput, 1);
        deco(t, t->in_attr[attr], SpvDecorationLocation, 1, loc);
        if (cntl & (1u << 10)) deco(t, t->in_attr[attr], SpvDecorationFlat, 0);
        char nm[16];
        snprintf(nm, sizeof nm, "attr%u", attr);
        spv_name(&t->m, t->in_attr[attr], nm);
    }
    return t->in_attr[attr];
}

static void do_vintrp(T* t, const GcnInst* in) {
    uint32_t d = in->w0;
    unsigned chan = (d >> 8) & 3, attr = (d >> 10) & 0x3f, vdst = (d >> 18) & 0xff;
    if (in->op == 0) return;  // p1: the interpolated value is produced by p2
    if (!t->ps) { unsupported(t, "v_interp(vs)"); return; }
    SpvId var = ps_input(t, attr);
    SpvId p = emit(t, SpvOpAccessChain, spv_ptr(&t->m, SpvStorageInput, t->t_f32), 2, var, ku(t, chan));
    vset(t, vdst, U(t, emit(t, SpvOpLoad, t->t_f32, 1, p)));
}

static SpvId out_var(T* t, SpvId* slot, SpvId type, uint32_t loc, const char* name) {
    if (!*slot) {
        *slot = global_var(t, type, SpvStorageOutput, 1);
        if (loc != ~0u) deco(t, *slot, SpvDecorationLocation, 1, loc);
        spv_name(&t->m, *slot, name);
    }
    return *slot;
}

static void do_exp(T* t, const GcnInst* in) {
    if (t->cs) return;
    uint32_t d = in->w0, e = in->w1;
    unsigned en = d & 15, tgt = (d >> 4) & 0x3f, compr = (d >> 10) & 1;
    if (t->ps && tgt <= 9) {
        // GCN drops a pixel whose exec bit is clear at its exports (alpha test, cut-outs)
        t->has_exp = 1;
        if (t->emit_kill) {
            // The pixel survives only if its exec bit is set at the final (done / valid-mask)
            // export. Earlier exports can run with exec widened by s_wqm (killed lanes kept alive
            // as derivative helpers), so they must not keep a killed pixel alive.
            SpvId ex = reg_var(t, &t->exported, 0);
            if ((d >> 11) & 3) st(t, ex, b2u(t, lane_active(t)));
            else st(t, ex, emit(t, SpvOpBitwiseOr, t->t_u32, 2, ld(t, ex), b2u(t, lane_active(t))));
        }
    }
    if (tgt == 9) return;  // null
    if (tgt < 8 && !t->ps) return;
    if (tgt == 8 && !t->ps) return;
    if (tgt >= 12 && tgt <= 15 && t->ps) return;
    SpvId f[4] = {0, 0, 0, 0};
    unsigned out_en = en;
    if (compr) {
        // EXP carries raw pairs. SPI_SHADER_COL_FORMAT controls their interpretation,
        // independently of the packing instruction and the attachment's storage format.
        unsigned fmt = tgt < 8 ? (t->in->ps_col_format >> (4 * tgt)) & 15 : 0;
        unsigned unpack = fmt == 5 ? GLSLUnpackUnorm2x16 :
                          fmt == 6 ? GLSLUnpackSnorm2x16 : GLSLUnpackHalf2x16;
        // compressed: en bits 0-1 cover vsrc0, bits 2-3 cover vsrc1 (vsrc2/vsrc3 are unused)
        out_en = (en & 1 ? 3 : 0) | (en & 4 ? 12 : 0);
        if (!t->spv_opt || (en & 1)) {
            SpvId a = ext(t, t->t_v2f, unpack, 1, ld(t, vreg(t, e & 0xff)));
            f[0] = emit(t, SpvOpCompositeExtract, t->t_f32, 2, a, 0);
            f[1] = emit(t, SpvOpCompositeExtract, t->t_f32, 2, a, 1);
        }
        if (!t->spv_opt || (en & 4)) {
            SpvId b = ext(t, t->t_v2f, unpack, 1, ld(t, vreg(t, (e >> 8) & 0xff)));
            f[2] = emit(t, SpvOpCompositeExtract, t->t_f32, 2, b, 0);
            f[3] = emit(t, SpvOpCompositeExtract, t->t_f32, 2, b, 1);
        }
        if (!t->spv_opt) {
            (void)ld(t, vreg(t, (e >> 16) & 0xff));
            (void)ld(t, vreg(t, (e >> 24) & 0xff));
        }
    } else {
        for (int i = 0; i < 4; i++) {
            if (!t->spv_opt || ((en & (1u << i)) && (tgt != 8 || i == 0)))
                f[i] = F(t, ld(t, vreg(t, (e >> (i * 8)) & 0xff)));
        }
    }
    if (tgt >= 13 && tgt <= 15) {
        // VS pos1..pos3: ClipDistance, PointSize, and Layer per PA_CL_VS_OUT_CNTL.
        uint32_t cntl = t->in->vs_out_cntl;
        int kind = 0;  // 1 = misc (PointSize/Layer), 2 = ClipDistance[0..3], 3 = ClipDistance[4..7]
        if (cntl) {
            int misc_ena = ((cntl & (1u << 21)) != 0) || ((cntl & (0x1Fu << 16)) != 0);
            int cc0_ena = ((cntl & (1u << 22)) != 0) || ((cntl & 0x0Fu) != 0);
            int cc1_ena = ((cntl & (1u << 23)) != 0) || ((cntl & 0xF0u) != 0);
            unsigned slot = 13;
            if (misc_ena) { if (tgt == slot) kind = 1; slot++; }
            if (cc0_ena)  { if (tgt == slot) kind = 2; slot++; }
            if (cc1_ena)  { if (tgt == slot) kind = 3; slot++; }
        } else {
            if (tgt == 13) kind = 2;
            else if (tgt == 14) kind = 3;
            else if (tgt == 15) kind = 1;
        }
        if (kind == 1) {
            int want_ptsize = !cntl || ((cntl & (1u << 16)) != 0);
            int want_layer = !cntl || ((cntl & (1u << 18)) != 0);
            if (want_ptsize && (out_en & 1)) {
                SpvId pv = out_var(t, &t->out_ptsize, t->t_f32, ~0u, "point_size");
                SpvId v = f[0];
                if (t->cur_exec_dyn) {
                    if (t->out->n_exec_sel < UINT16_MAX) t->out->n_exec_sel++;
                    v = sel(t, t->t_f32, lane_active(t), v, emit(t, SpvOpLoad, t->t_f32, 1, pv));
                }
                emitv(t, SpvOpStore, 2, pv, v);
            }
            if (want_layer && (out_en & 4)) {
                t->use_layer = 1;
                SpvId lv = out_var(t, &t->out_layer, t->t_i32, ~0u, "layer");
                SpvId raw_u = compr ? U(t, f[2]) : ld(t, vreg(t, (e >> 16) & 0xff));
                SpvId v = I(t, emit(t, SpvOpBitwiseAnd, t->t_u32, 2, raw_u, ku(t, 0x7ff)));
                if (t->cur_exec_dyn) {
                    if (t->out->n_exec_sel < UINT16_MAX) t->out->n_exec_sel++;
                    v = sel(t, t->t_i32, lane_active(t), v, emit(t, SpvOpLoad, t->t_i32, 1, lv));
                }
                emitv(t, SpvOpStore, 2, lv, v);
            }
        } else if (kind == 2 || kind == 3) {
            uint32_t base_idx = (kind == 3) ? 4u : 0u;
            if (!t->out_clip) {
                t->use_clip = 1;
                SpvId arr = spv_array(&t->m, t->t_f32, 8);
                t->out_clip = global_var(t, arr, SpvStorageOutput, 1);
                deco(t, t->out_clip, SpvDecorationBuiltIn, 1, SpvBuiltInClipDistance);
                spv_name(&t->m, t->out_clip, "clip_dist");
            }
            for (int i = 0; i < 4; i++) {
                if (!(out_en & (1u << i))) continue;
                if (cntl && (cntl & 0xffu) && !(cntl & (1u << (base_idx + (uint32_t)i)))) continue;
                SpvId p = emit(t, SpvOpAccessChain, spv_ptr(&t->m, SpvStorageOutput, t->t_f32), 2,
                               t->out_clip, ku(t, base_idx + (uint32_t)i));
                SpvId v = f[i];
                if (t->cur_exec_dyn) {
                    if (t->out->n_exec_sel < UINT16_MAX) t->out->n_exec_sel++;
                    v = sel(t, t->t_f32, lane_active(t), v, emit(t, SpvOpLoad, t->t_f32, 1, p));
                }
                emitv(t, SpvOpStore, 2, p, v);
            }
        }
        return;
    }
    SpvId var = 0;
    char name[16];
    if (tgt < 8) {
        if (tgt == 1 && t->in->dual_src) {
            if (!t->out_mrt[1]) {
                t->out_mrt[1] = global_var(t, t->t_v4f, SpvStorageOutput, 1);
                deco(t, t->out_mrt[1], SpvDecorationLocation, 1, 0);
                deco(t, t->out_mrt[1], SpvDecorationIndex, 1, 1);
                spv_name(&t->m, t->out_mrt[1], "mrt0_idx1");
            }
            var = t->out_mrt[1];
            t->out->outputs |= 1u << 1;
        } else {
            int created = !t->out_mrt[tgt];
            snprintf(name, sizeof name, "mrt%u", tgt);
            var = out_var(t, &t->out_mrt[tgt], t->t_v4f, tgt, name);
            if (created && tgt == 0 && t->in->dual_src)
                deco(t, var, SpvDecorationIndex, 1, 0);
            t->out->outputs |= 1u << tgt;
        }
    } else if (tgt == 8) {
        var = out_var(t, &t->out_depth, t->t_f32, ~0u, "depth");
        if (t->out->writes_depth == 0) deco(t, var, SpvDecorationBuiltIn, 1, SpvBuiltInFragDepth);
        t->out->writes_depth = 1;
        if (out_en & 1) {
            SpvId v = f[0];
            if (t->cur_exec_dyn) {
                if (t->out->n_exec_sel < UINT16_MAX) t->out->n_exec_sel++;
                v = sel(t, t->t_f32, lane_active(t), v, emit(t, SpvOpLoad, t->t_f32, 1, var));
            }
            emitv(t, SpvOpStore, 2, var, v);
        }
        return;
    } else if (tgt == 12) {
        var = out_var(t, &t->out_pos, t->t_v4f, ~0u, "pos");
        if (!t->out->outputs) {}  // builtin decoration added once at creation below
    } else if (tgt >= 32 && tgt < 64) {
        snprintf(name, sizeof name, "param%u", tgt - 32);
        var = out_var(t, &t->out_param[tgt - 32], t->t_v4f, tgt - 32, name);
        t->out->outputs |= 1u << (tgt - 32);
    } else { unsupported(t, "exp(target)"); return; }
    for (int i = 0; i < 4; i++) {
        if (!(out_en & (1u << i))) continue;
        SpvId p = emit(t, SpvOpAccessChain, spv_ptr(&t->m, SpvStorageOutput, t->t_f32), 2, var, ku(t, i));
        SpvId v = f[i];
        if (t->cur_exec_dyn) {
            if (t->out->n_exec_sel < UINT16_MAX) t->out->n_exec_sel++;
            v = sel(t, t->t_f32, lane_active(t), v, emit(t, SpvOpLoad, t->t_f32, 1, p));
        }
        emitv(t, SpvOpStore, 2, p, v);
    }
}

// ------------------------------------------------------------------------------------------
// program structure
static int is_branch(const GcnInst* in) {
    if (in->enc != GCN_SOPP) return 0;
    return in->op == 2 || (in->op >= 4 && in->op <= 9);
}

// How instruction `g` affects EXEC: 0 = unchanged, 1 = restored to all-ones, 2 = dynamic mask.
static int inst_exec_effect(const GcnInst* g) {
    const char* nm = gcn_op_name(g->enc, g->op);
    if (!nm) return 0;
    if (strstr(nm, "saveexec") || !strncmp(nm, "v_cmpx", 6) || !strncmp(nm, "v_cmpsx", 7)) return 2;
    unsigned sd = ~0u, w = 1;
    switch (g->enc) {
    case GCN_SOP1:
        if (!strcmp(nm, "s_swappc_b64") || !strcmp(nm, "s_setpc_b64")) return 0;
        sd = (g->w0 >> 16) & 0x7f;
        w = strstr(nm, "_b64") ? 2 : 1;
        break;
    case GCN_SOP2:
        sd = (g->w0 >> 16) & 0x7f;
        w = (strstr(nm, "_b64") || strstr(nm, "_u64") || strstr(nm, "_i64")) ? 2 : 1;
        break;
    case GCN_SOPK:
        if (!strncmp(nm, "s_cmpk_", 7)) return 0;
        sd = (g->w0 >> 16) & 0x7f;
        break;
    case GCN_SMRD:
        sd = (g->w0 >> 15) & 0x7f;
        w = 1u << (g->op & 7);
        break;
    case GCN_VOP2:
        if (!strcmp(nm, "v_readlane_b32")) sd = (g->w0 >> 17) & 0xff;
        break;
    case GCN_VOP1:
        if (!strcmp(nm, "v_readfirstlane_b32")) sd = (g->w0 >> 17) & 0xff;
        break;
    case GCN_VOP3:
        if (g->op < 256) { sd = g->w0 & 0xff; w = 2; }
        else if (g->op == 256 + 1 || g->op == 384 + 2) { sd = g->w0 & 0xff; }
        else if (g->op == 256 + 37 || g->op == 256 + 38 || g->op == 256 + 39 || g->op == 256 + 40 ||
                 g->op == 256 + 41 || g->op == 256 + 42 || g->op == 365 || g->op == 366) {
            sd = (g->w0 >> 8) & 0x7f; w = 2;
        }
        break;
    default: break;
    }
    if (sd <= 127 && sd + w > 126) {
        if (!strcmp(nm, "s_wqm_b64") && (g->w0 & 0xff) == 193) return 1;
        if (!strcmp(nm, "s_mov_b64") && (g->w0 & 0xff) == 193) return 1;  // s_mov_b64 exec, -1
        return 2;
    }
    return 0;
}

// Sound forward transfer function on (exec_all_ones, exec_wqm_ones, ones[0..107]) for instruction g.
// Returns 1 if g may set exec to a non-all-ones mask.
static int exec_state_step(ExecState* st, const GcnInst* g) {
    const char* nm = gcn_op_name(g->enc, g->op);
    if (!nm) {
        if (g->enc == GCN_SOP1 || g->enc == GCN_SOP2 || g->enc == GCN_SOPK || g->enc == GCN_SMRD) {
            st->ones_lo = st->ones_hi = 0;
            st->exec_all_ones = st->exec_wqm_ones = 0;
            return 1;
        }
        return 0;
    }
    switch (g->enc) {
    case GCN_SOP1: {
        if (!strcmp(nm, "s_setpc_b64") || !strcmp(nm, "s_rfe_b64") || !strcmp(nm, "s_cbranch_join"))
            return 0;
        if (!strcmp(nm, "s_movreld_b32") || !strcmp(nm, "s_movreld_b64")) {
            st->ones_lo = st->ones_hi = 0;
            return 0;
        }
        unsigned s0 = g->w0 & 0xff;
        unsigned sd = (g->w0 >> 16) & 0x7f;
        if (strstr(nm, "saveexec")) {
            int saved_ones = st->exec_all_ones;
            int s0_ones = is_pair_all_ones(st, s0);
            int new_exec = 0;
            if (!strcmp(nm, "s_and_saveexec_b64")) new_exec = saved_ones && s0_ones;
            else if (!strcmp(nm, "s_or_saveexec_b64")) new_exec = saved_ones || s0_ones;
            else if (!strcmp(nm, "s_orn2_saveexec_b64")) new_exec = s0_ones;
            if (sd != 126) {
                ones_clear_range(st, sd, 2);
                if (saved_ones) ones_set(st, sd);
            }
            st->exec_all_ones = (uint8_t)new_exec;
            st->exec_wqm_ones = (uint8_t)new_exec;
            return !new_exec;
        }
        if (!strcmp(nm, "s_mov_b64") || !strcmp(nm, "s_wqm_b64") ||
            !strcmp(nm, "s_not_b64") || !strcmp(nm, "s_cmov_b64")) {
            int is_wqm = nm[2] == 'w';
            int r_ones = is_wqm || nm[2] == 'm' ? is_pair_all_ones(st, s0)
                         : nm[2] == 'n' ? (s0 == 128)
                         : (is_pair_all_ones(st, sd) && is_pair_all_ones(st, s0));
            if (sd == 126) {
                st->exec_all_ones = (uint8_t)r_ones;
                st->exec_wqm_ones = (uint8_t)r_ones;
                return !r_ones;
            }
            ones_clear_range(st, sd, 2);
            if (r_ones) ones_set(st, sd);
            if (sd <= 127 && sd + 2 > 126) {
                st->exec_all_ones = st->exec_wqm_ones = 0;
                return 1;
            }
            return 0;
        }
        unsigned w = (strstr(nm, "_b64") || strstr(nm, "_i64") || strstr(nm, "_u64")) ? 2 : 1;
        ones_clear_range(st, sd, w);
        if (sd <= 127 && sd + w > 126) {
            st->exec_all_ones = st->exec_wqm_ones = 0;
            return 1;
        }
        return 0;
    }
    case GCN_SOP2: {
        if (!strcmp(nm, "s_cbranch_g_fork")) return 0;
        unsigned s0 = g->w0 & 0xff;
        unsigned s1 = (g->w0 >> 8) & 0xff;
        unsigned sd = (g->w0 >> 16) & 0x7f;
        if (!strcmp(nm, "s_or_b64") || !strcmp(nm, "s_and_b64") ||
            !strcmp(nm, "s_orn2_b64") || !strcmp(nm, "s_cselect_b64")) {
            int r_ones = !strcmp(nm, "s_or_b64") ? (is_pair_all_ones(st, s0) || is_pair_all_ones(st, s1))
                         : !strcmp(nm, "s_orn2_b64") ? (is_pair_all_ones(st, s0) || s1 == 128)
                         : (is_pair_all_ones(st, s0) && is_pair_all_ones(st, s1));
            if (sd == 126) {
                st->exec_all_ones = (uint8_t)r_ones;
                st->exec_wqm_ones = (uint8_t)r_ones;
                return !r_ones;
            }
            ones_clear_range(st, sd, 2);
            if (r_ones) ones_set(st, sd);
            if (sd <= 127 && sd + 2 > 126) {
                st->exec_all_ones = st->exec_wqm_ones = 0;
                return 1;
            }
            return 0;
        }
        unsigned w = (strstr(nm, "_b64") || strstr(nm, "_u64") || strstr(nm, "_i64")) ? 2 : 1;
        ones_clear_range(st, sd, w);
        if (sd <= 127 && sd + w > 126) {
            st->exec_all_ones = st->exec_wqm_ones = 0;
            return 1;
        }
        return 0;
    }
    case GCN_SOPK: {
        if (!strncmp(nm, "s_cmpk_", 7) || !strncmp(nm, "s_setreg", 8) || !strcmp(nm, "s_cbranch_i_fork"))
            return 0;
        unsigned sd = (g->w0 >> 16) & 0x7f;
        ones_clear_range(st, sd, 1);
        if (sd == 126 || sd == 127) {
            st->exec_all_ones = st->exec_wqm_ones = 0;
            return 1;
        }
        return 0;
    }
    case GCN_SMRD: {
        if (g->op == 0x1d || g->op == 0x1f) return 0;
        unsigned sd = (g->w0 >> 15) & 0x7f;
        unsigned w = (g->op == 0x1e) ? 2u : (1u << (g->op & 7));
        ones_clear_range(st, sd, w);
        if (sd <= 127 && sd + w > 126) {
            st->exec_all_ones = st->exec_wqm_ones = 0;
            return 1;
        }
        return 0;
    }
    case GCN_VOP1:
        if (!strcmp(nm, "v_readfirstlane_b32")) {
            unsigned sd = (g->w0 >> 17) & 0xff;
            ones_clear_range(st, sd, 1);
            if (sd == 126 || sd == 127) { st->exec_all_ones = st->exec_wqm_ones = 0; return 1; }
        }
        return 0;
    case GCN_VOP2:
        if (!strcmp(nm, "v_readlane_b32")) {
            unsigned sd = (g->w0 >> 17) & 0xff;
            ones_clear_range(st, sd, 1);
            if (sd == 126 || sd == 127) { st->exec_all_ones = st->exec_wqm_ones = 0; return 1; }
        } else if (g->op >= 37 && g->op <= 42) {
            ones_clear_range(st, 106, 2);
        }
        return 0;
    case GCN_VOPC:
        ones_clear_range(st, 106, 2);
        if (!strncmp(nm, "v_cmpx", 6) || !strncmp(nm, "v_cmpsx", 7)) {
            st->exec_all_ones = st->exec_wqm_ones = 0;
            return 1;
        }
        return 0;
    case GCN_VOP3: {
        if (g->op < 256) {
            unsigned sd = g->w0 & 0xff;
            ones_clear_range(st, sd, 2);
            if (!strncmp(nm, "v_cmpx", 6) || !strncmp(nm, "v_cmpsx", 7) || (sd <= 127 && sd + 2 > 126)) {
                st->exec_all_ones = st->exec_wqm_ones = 0;
                return 1;
            }
        } else if (g->op == 256 + 1 || g->op == 384 + 2) {
            unsigned sd = g->w0 & 0xff;
            ones_clear_range(st, sd, 1);
            if (sd == 126 || sd == 127) { st->exec_all_ones = st->exec_wqm_ones = 0; return 1; }
        } else if ((g->op >= 256 + 37 && g->op <= 256 + 42) || g->op == 365 || g->op == 366 ||
                   g->op == 320 + 54 || g->op == 320 + 55) {
            unsigned sd = (g->w0 >> 8) & 0x7f;
            ones_clear_range(st, sd, 2);
            if (sd <= 127 && sd + 2 > 126) { st->exec_all_ones = st->exec_wqm_ones = 0; return 1; }
        }
        return 0;
    }
    default:
        return 0;
    }
}

// Bitmask of user SGPRs s[0..15] that instruction `g` is guaranteed to overwrite unconditionally.
// Used for the CFG-wide user_live_in forward dataflow; omitting an op is conservatively safe.
static uint16_t inst_user_kill_mask(const GcnInst* g) {
    const char* nm = gcn_op_name(g->enc, g->op);
    if (!nm) return 0;
    unsigned sd = 128, w = 0;
    switch (g->enc) {
    case GCN_SMRD: {
        int n = 1 << (g->op & 7);
        if (n <= 16) { sd = (g->w0 >> 15) & 0x7f; w = (unsigned)n; }
        break;
    }
    case GCN_SOP1:
        if (!strcmp(nm, "s_mov_b32") || !strcmp(nm, "s_not_b32") || !strcmp(nm, "s_brev_b32")) {
            sd = (g->w0 >> 16) & 0x7f; w = 1;
        } else if (!strcmp(nm, "s_mov_b64") || !strcmp(nm, "s_wqm_b64") || !strcmp(nm, "s_not_b64") ||
                   !strncmp(nm, "s_and_saveexec_b64", 18) || !strncmp(nm, "s_or_saveexec_b64", 17) ||
                   !strncmp(nm, "s_andn2_saveexec_b64", 20) || !strncmp(nm, "s_xor_saveexec_b64", 18)) {
            sd = (g->w0 >> 16) & 0x7f; w = 2;
        }
        break;
    case GCN_SOP2:
        if (!strncmp(nm, "s_and_", 6) || !strncmp(nm, "s_or_", 5) || !strncmp(nm, "s_xor_", 6) ||
            !strncmp(nm, "s_andn2_", 8) || !strncmp(nm, "s_orn2_", 7) || !strncmp(nm, "s_nand_", 7) ||
            !strncmp(nm, "s_nor_", 6) || !strncmp(nm, "s_xnor_", 7) ||
            !strcmp(nm, "s_add_u32") || !strcmp(nm, "s_add_i32") || !strcmp(nm, "s_addc_u32") ||
            !strcmp(nm, "s_sub_u32") || !strcmp(nm, "s_sub_i32") || !strcmp(nm, "s_mul_i32") ||
            !strcmp(nm, "s_lshl_b32") || !strcmp(nm, "s_lshr_b32") ||
            !strcmp(nm, "s_cselect_b32") || !strcmp(nm, "s_cselect_b64") ||
            !strcmp(nm, "s_min_u32") || !strcmp(nm, "s_max_u32") || !strcmp(nm, "s_bfe_u32")) {
            sd = (g->w0 >> 16) & 0x7f;
            w = (strstr(nm, "_b64") || strstr(nm, "_u64") || strstr(nm, "_i64")) ? 2 : 1;
        }
        break;
    case GCN_SOPK:
        if (!strcmp(nm, "s_movk_i32") || !strcmp(nm, "s_addk_i32") || !strcmp(nm, "s_mulk_i32")) {
            sd = (g->w0 >> 16) & 0x7f; w = 1;
        }
        break;
    case GCN_VOP1: case GCN_VOP2: case GCN_VOPC: case GCN_VOP3: {
        Valu v;
        decode_valu(g, &v);
        if (!v.nm) break;
        if (!strcmp(v.nm, "v_readlane_b32") || !strcmp(v.nm, "v_readfirstlane_b32")) {
            sd = v.dst; w = 1;
        } else if (!strcmp(v.nm, "v_add_i32") || !strcmp(v.nm, "v_sub_i32") || !strcmp(v.nm, "v_subrev_i32")) {
            sd = v.sdst; w = 2;
        }
        break;
    }
    default: break;
    }
    uint16_t mask = 0;
    for (unsigned k = 0; k < w; k++)
        if (sd + k < 16) mask |= (uint16_t)(1u << (sd + k));
    return mask;
}

static void fclass_step(FloatClassState* fc, const GcnInst* g, int cur_exec_dyn) {
    switch (g->enc) {
    case GCN_VOP1: case GCN_VOP2: case GCN_VOPC: case GCN_VOP3: {
        Valu v;
        decode_valu(g, &v);
        if (!v.nm) { memset(fc, 0, sizeof *fc); return; }
        int out_cls = valu_out_fclass(fc, &v, cur_exec_dyn);
        if (out_cls >= 0) fc_set(fc, v.dst, out_cls);
        // The high word is also overwritten. Do not propagate its old float
        // range proof into the next block after a 64-bit shift.
        if (g->enc == GCN_VOP3 && g->op >= 353 && g->op <= 355) fc_clear(fc, v.dst + 1);
        return;
    }
    case GCN_VINTRP:
        if (g->op != 0) fc_clear(fc, (g->w0 >> 18) & 0xff);
        return;
    case GCN_MUBUF: case GCN_MTBUF: {
        const char* nm = gcn_op_name(g->enc, g->op);
        unsigned vdata = (g->w1 >> 8) & 0xff;
        int ncomp = 4;
        if (nm) {
            if (g->enc == GCN_MTBUF) nm++;
            if (!strncmp(nm, "buffer_store_", 13)) return;
            if (!strncmp(nm, "buffer_load_format_", 19)) ncomp = (int)strlen(nm + 19);
            else if (!strncmp(nm, "buffer_load_dword", 17)) ncomp = nm[17] == 'x' ? nm[18] - '0' : 1;
            if (ncomp < 1 || ncomp > 4) ncomp = 4;
        }
        for (int k = 0; k < ncomp; k++) fc_clear(fc, vdata + (unsigned)k);
        return;
    }
    case GCN_MIMG: {
        const char* nm = gcn_op_name(GCN_MIMG, g->op);
        if (nm && !strncmp(nm, "image_store", 11)) return;
        unsigned dmask = (g->w0 >> 8) & 15;
        unsigned vdata = (g->w1 >> 8) & 0xff;
        int gather = nm && !strncmp(nm, "image_gather4", 13);
        int is_cmp = 0;
        if (nm && (!strncmp(nm, "image_sample", 12) || gather)) {
            const char* mods = nm + (gather ? 13 : 12);
            const char* cpos = strstr(mods, "_c");
            if (cpos && (cpos[2] == '\0' || cpos[2] == '_')) is_cmp = 1;
        }
        int nw = 0;
        if (!nm || gather) nw = 4;
        else {
            for (int i = 0; i < 4; i++) if (dmask & (1u << i)) nw++;
        }
        for (int k = 0; k < nw; k++) {
            unsigned r = vdata + (unsigned)k;
            if (is_cmp) fc_set(fc, r, min2i(4, cur_exec_dyn ? fc_get(fc, r) : 4));
            else fc_clear(fc, r);
        }
        return;
    }
    case GCN_DS: {
        unsigned vdst = (g->w1 >> 24) & 0xff;
        if (g->op == 53) {
            unsigned addr = g->w1 & 0xff;
            int sc = fc_get(fc, addr);
            int oc = cur_exec_dyn ? fc_get(fc, vdst) : 4;
            fc_set(fc, vdst, min2i(sc, oc));
            return;
        }
        if (g->op == 13 || g->op == 14 || g->op == 15 || g->op == 77) return;  // ds_write*
        if (g->op == 54) { fc_clear(fc, vdst); return; }                       // ds_read_b32
        if (g->op == 55 || g->op == 56 || g->op == 118) {                      // ds_read2/b64
            fc_clear(fc, vdst);
            fc_clear(fc, vdst + 1);
            return;
        }
        memset(fc, 0, sizeof *fc);
        return;
    }
    case GCN_SOP1: case GCN_SOP2: case GCN_SOPK: case GCN_SOPC: case GCN_SOPP:
    case GCN_SMRD: case GCN_EXP:
        return;
    default:
        memset(fc, 0, sizeof *fc);
        return;
    }
}

// Conservative 2x2-quad-uniformity transfer for SGPRs and SCC.
// Every PS branch in our translator is quad-uniform (either proven uniform or wrapped in quad_any),
// so control flow never diverges within a 2x2 quad; non-uniformity enters SGPRs only via VALU
// dataflow (v_cmp*, v_cmpx*, v_add/sub carry, v_readlane, v_readfirstlane) or unknown ops.
static void unif_state_step(UnifState* st, const GcnInst* g) {
    const char* nm = gcn_op_name(g->enc, g->op);
    if (!nm) {
        if (g->enc == GCN_SOP1 || g->enc == GCN_SOP2 || g->enc == GCN_SOPK ||
            g->enc == GCN_SOPC || g->enc == GCN_SMRD) {
            st->lo = st->hi = 0;
            st->scc = 0;
        }
        return;
    }
    switch (g->enc) {
    case GCN_SMRD: {
        int n = 1 << (g->op & 7);
        if (n > 16) { st->lo = st->hi = 0; st->scc = 0; return; }
        unsigned off = g->w0 & 0xff, imm = (g->w0 >> 8) & 1;
        unsigned sbase = ((g->w0 >> 9) & 0x3f) * 2, sdst = (g->w0 >> 15) & 0x7f;
        int u = unif_get(st, sbase) && unif_get(st, sbase + 1) &&
                (imm || off == 255 || unif_get(st, off));
        unif_set_range(st, sdst, (unsigned)n, u);
        return;
    }
    case GCN_SOP2: {
        unsigned s0 = g->w0 & 0xff, s1 = (g->w0 >> 8) & 0xff, sd = (g->w0 >> 16) & 0x7f;
        int is64 = strstr(nm, "_b64") || strstr(nm, "_u64") || strstr(nm, "_i64");
        unsigned w = is64 ? 2u : 1u;
        int u = src_is_unif(st, s0, is64) && src_is_unif(st, s1, is64);
        if (!strcmp(nm, "s_cselect_b32") || !strcmp(nm, "s_cselect_b64")) {
            unif_set_range(st, sd, w, u && st->scc);
            return;
        }
        if (!strcmp(nm, "s_mul_i32") || !strcmp(nm, "s_min_u32") || !strcmp(nm, "s_max_u32")) {
            unif_set_range(st, sd, w, u);
            return;
        }
        if (!strcmp(nm, "s_addc_u32")) {
            u &= st->scc;
            unif_set_range(st, sd, 1, u);
            st->scc = (uint8_t)u;
            return;
        }
        if (!strncmp(nm, "s_and_", 6) || !strncmp(nm, "s_or_", 5) || !strncmp(nm, "s_xor_", 6) ||
            !strncmp(nm, "s_andn2_", 8) || !strncmp(nm, "s_orn2_", 7) || !strncmp(nm, "s_nand_", 7) ||
            !strncmp(nm, "s_nor_", 6) || !strncmp(nm, "s_xnor_", 7) ||
            !strcmp(nm, "s_add_u32") || !strcmp(nm, "s_add_i32") ||
            !strcmp(nm, "s_sub_u32") || !strcmp(nm, "s_sub_i32") ||
            !strcmp(nm, "s_lshl_b32") || !strcmp(nm, "s_lshr_b32") || !strcmp(nm, "s_bfe_u32")) {
            if (!strcmp(nm, "s_or_b64") && (s0 == 193 || s1 == 193)) u = 1;
            unif_set_range(st, sd, w, u);
            st->scc = (uint8_t)u;
            return;
        }
        unif_set_range(st, sd, w, 0);
        st->scc = 0;
        return;
    }
    case GCN_SOP1: {
        if (!strcmp(nm, "s_swappc_b64") || !strcmp(nm, "s_setpc_b64")) return;
        unsigned s0 = g->w0 & 0xff, sd = (g->w0 >> 16) & 0x7f;
        if (!strcmp(nm, "s_mov_b32") || !strcmp(nm, "s_brev_b32")) {
            unif_set(st, sd, src_is_unif(st, s0, 0));
            return;
        }
        if (!strcmp(nm, "s_mov_b64")) {
            unif_set_range(st, sd, 2, src_is_unif(st, s0, 1));
            return;
        }
        if (!strcmp(nm, "s_wqm_b64")) {
            unif_set_range(st, sd, 2, 1);
            st->scc = 1;
            return;
        }
        if (!strcmp(nm, "s_not_b32") || !strcmp(nm, "s_not_b64")) {
            unsigned w = nm[7] == '6' ? 2u : 1u;
            int u = src_is_unif(st, s0, w == 2);
            unif_set_range(st, sd, w, u);
            st->scc = (uint8_t)u;
            return;
        }
        if (strstr(nm, "saveexec")) {
            int eu = unif_get(st, 126) && unif_get(st, 127);
            int nu = eu && src_is_unif(st, s0, 1);
            unif_set_range(st, sd, 2, eu);
            unif_set_range(st, 126, 2, nu);
            st->scc = (uint8_t)nu;
            return;
        }
        unif_set_range(st, sd, strstr(nm, "_b64") ? 2u : 1u, 0);
        st->scc = 0;
        return;
    }
    case GCN_SOPK: {
        unsigned sd = (g->w0 >> 16) & 0x7f;
        if (!strcmp(nm, "s_movk_i32")) { unif_set(st, sd, 1); return; }
        if (!strcmp(nm, "s_addk_i32") || !strcmp(nm, "s_mulk_i32")) {
            unif_set(st, sd, unif_get(st, sd));
            return;
        }
        if (!strncmp(nm, "s_cmpk_", 7)) { st->scc = (uint8_t)unif_get(st, sd); return; }
        unif_set(st, sd, 0);
        st->scc = 0;
        return;
    }
    case GCN_SOPC: {
        unsigned s0 = g->w0 & 0xff, s1 = (g->w0 >> 8) & 0xff;
        st->scc = (uint8_t)(src_is_unif(st, s0, 0) && src_is_unif(st, s1, 0));
        return;
    }
    case GCN_VOP1: case GCN_VOP2: case GCN_VOPC: case GCN_VOP3: {
        Valu v;
        decode_valu(g, &v);
        if (!v.nm) return;
        if (!strncmp(v.nm, "v_cmp", 5)) {
            unif_set_range(st, v.sdst, 2, 0);
            if (v.nm[5] == 'x') unif_set_range(st, 126, 2, 0);
        } else if (!strcmp(v.nm, "v_readlane_b32") || !strcmp(v.nm, "v_readfirstlane_b32")) {
            unif_set(st, v.dst, 0);
        } else if (!strcmp(v.nm, "v_add_i32") || !strcmp(v.nm, "v_sub_i32") || !strcmp(v.nm, "v_subrev_i32")) {
            unif_set_range(st, v.sdst, 2, 0);
        } else if (g->enc == GCN_VOP3 &&
                   ((g->op >= 256 + 37 && g->op <= 256 + 42) || g->op == 365 || g->op == 366)) {
            unif_set_range(st, v.sdst, 2, 0);
        }
        return;
    }
    default:
        return;
    }
}

static void analyze(T* t);
#ifdef __linux__
#include "d1translation.h"
#else
#define analyze_cached analyze
#endif

static int collect(T* t) {
    const GcnShaderIn* in = t->in;
    size_t pc = 0, max_target_dw = 0;
    int have_fetch = 0;
    while (pc < in->code_dwords && t->ninst < MAX_INST) {
        Inst* x = &t->insts[t->ninst];
        memset(x, 0, sizeof *x);
        if (gcn_decode(in->code + pc, in->code_dwords - pc, &x->in)) {
            snprintf(t->out->error, sizeof t->out->error, "undecodable instruction at 0x%zx", pc * 4);
            return -1;
        }
        x->pc = (uint32_t)(pc * 4);
        t->ninst++;
        pc += x->in.dwords;
        if (is_branch(&x->in)) {
            int64_t tgt = (int64_t)pc + (int16_t)(x->in.w0 & 0xffff);
            if (tgt > (int64_t)max_target_dw && (size_t)tgt < in->code_dwords) max_target_dw = (size_t)tgt;
        }
        if (x->in.enc == GCN_SOP1 && x->in.op == 33 && !have_fetch) {  // s_swappc: inline the fetch shader
            have_fetch = 1;
            if (!in->fetch) continue;
            size_t fp = 0;
            while (fp < in->fetch_dwords && t->ninst < MAX_INST) {
                Inst* f = &t->insts[t->ninst];
                memset(f, 0, sizeof *f);
                if (gcn_decode(in->fetch + fp, in->fetch_dwords - fp, &f->in)) {
                    snprintf(t->out->error, sizeof t->out->error, "undecodable fetch instruction at 0x%zx", fp * 4);
                    return -1;
                }
                f->pc = (uint32_t)(fp * 4);
                f->fetch = 1;
                t->ninst++;
                fp += f->in.dwords;
                if (f->in.enc == GCN_SOP1 && f->in.op == 32) break;  // s_setpc
            }
        }
        if (gcn_is_end(&x->in) && x->in.enc == GCN_SOPP && pc > max_target_dw) break;
    }
    if (!t->ninst) { snprintf(t->out->error, sizeof t->out->error, "empty shader"); return -1; }
    // blocks
    int any_branch = 0;
    for (int i = 0; i < t->ninst; i++) {
        if (!t->insts[i].fetch && is_branch(&t->insts[i].in)) any_branch = 1;
        if (t->ps && t->insts[i].in.enc == GCN_EXP && (((t->insts[i].in.w0 >> 4) & 0x3f) <= 9))
            t->has_exp = 1;
    }
    t->insts[0].leader = 1;
    // Reuse the block index as a PC -> instruction index during leader
    // discovery. Only decoded main-program PCs can be branch targets.
    t->block_of_pc_len = pc + 1;
    t->block_of_pc = calloc(t->block_of_pc_len, sizeof *t->block_of_pc);
    if (!t->block_of_pc) return -1;
    if (any_branch) {
        for (int i = 0; i < t->ninst; i++)
            if (!t->insts[i].fetch) t->block_of_pc[t->insts[i].pc / 4] = i + 1;
        for (int i = 0; i < t->ninst; i++) {
            Inst* x = &t->insts[i];
            if (x->fetch || !is_branch(&x->in)) continue;
            uint32_t target = x->pc + 4 + (uint32_t)((int16_t)(x->in.w0 & 0xffff) * 4);
            int found = target / 4 < pc ? t->block_of_pc[target / 4] : 0;
            if (!found) {
                snprintf(t->out->error, sizeof t->out->error, "branch at 0x%x to 0x%x outside the program", x->pc, target);
                return -1;
            }
            t->insts[found - 1].leader = 1;
            for (int j = i + 1; j < t->ninst; j++)
                if (!t->insts[j].fetch) { t->insts[j].leader = 1; break; }
        }
        memset(t->block_of_pc, 0, t->block_of_pc_len * sizeof *t->block_of_pc);
    }
    t->nblocks = 0;
    for (int i = 0; i < t->ninst; i++)
        if (t->insts[i].leader && !t->insts[i].fetch) {
            if (t->nblocks >= MAX_BLOCKS) { snprintf(t->out->error, sizeof t->out->error, "too many blocks"); return -1; }
            if ((size_t)(t->insts[i].pc / 4) < t->block_of_pc_len)
                t->block_of_pc[t->insts[i].pc / 4] = ++t->nblocks;
        }
    if (!t->nblocks) { snprintf(t->out->error, sizeof t->out->error, "no blocks"); return -1; }
    t->blk = calloc((size_t)t->nblocks, sizeof *t->blk);
    if (!t->blk) return -1;
    int bi = -1;
    for (int i = 0; i < t->ninst; i++) {
        if (t->insts[i].leader && !t->insts[i].fetch) {
            if (bi >= 0) t->blk[bi].end = i;
            bi++;
            t->blk[bi].start = i;
            t->blk[bi].term = TERM_FALL;
            t->blk[bi].term_i = -1;
        }
    }
    if (bi >= 0) t->blk[bi].end = t->ninst;
    t->dispatch = t->nblocks > 1;
    // build CFG edges per block
    for (int b = 0; b < t->nblocks; b++) {
        Block* bk = &t->blk[b];
        for (int i = bk->start; i < bk->end; i++) {
            Inst* x = &t->insts[i];
            if (x->fetch) continue;
            if (x->in.enc == GCN_SOPP && x->in.op == 1) {  // s_endpgm
                bk->term = TERM_END;
                bk->term_i = i;
                bk->nsucc = 0;
                break;
            }
            if (is_branch(&x->in)) {
                uint32_t target = x->pc + 4 + (uint32_t)((int16_t)(x->in.w0 & 0xffff) * 4);
                int tb = (size_t)(target / 4) < t->block_of_pc_len ? t->block_of_pc[target / 4] - 1 : -1;
                if (tb < 0 || tb >= t->nblocks) {
                    snprintf(t->out->error, sizeof t->out->error, "invalid branch target 0x%x", target);
                    return -1;
                }
                bk->term_i = i;
                if (x->in.op == 2 || tb == b + 1) {
                    bk->term = TERM_JUMP;
                    bk->succ[0] = tb;
                    bk->nsucc = 1;
                } else {
                    bk->term = TERM_CBRANCH;
                    bk->succ[0] = tb;
                    bk->succ[1] = b + 1;
                    bk->nsucc = 2;
                }
                break;
            }
        }
        if (bk->term == TERM_FALL) {
            bk->succ[0] = b + 1;
            bk->nsucc = 1;
        }
    }
    // reachability from block 0
    int q[MAX_BLOCKS], qh = 0, qt = 0;
    t->blk[0].reach = 1;
    q[qt++] = 0;
    while (qh < qt) {
        int u = q[qh++];
        for (int k = 0; k < t->blk[u].nsucc; k++) {
            int v = t->blk[u].succ[k];
            if (v >= 0 && v < t->nblocks) {
                if (v <= u) t->cfg_has_loops = 1;
                if (!t->blk[v].reach) { t->blk[v].reach = 1; q[qt++] = v; }
            }
        }
    }
    analyze_cached(t);
    t->emit_kill = t->ps && t->has_exp && (t->earlyz_opt ? t->may_discard : t->exec_dynamic);
    // Mark small pure out-of-line TERM_END epilogue blocks (e.g. shared `exp null; s_endpgm`)
    // so structured CFG can clone them inline as structured OpReturn exits from any depth.
    if (t->struct_ext && t->dispatch) {
        for (int b = 1; b < t->nblocks; b++) {
            Block* bk = &t->blk[b];
            if (!bk->reach || bk->term != TERM_END) continue;
            if (bk->term_i < bk->start || bk->term_i - bk->start > 16) continue;
            int pure = 1;
            for (int i = bk->start; i < bk->term_i; i++) {
                int enc = t->insts[i].in.enc;
                if (enc == GCN_SMRD || enc == GCN_MUBUF || enc == GCN_MTBUF ||
                    enc == GCN_MIMG || enc == GCN_DS) {
                    pure = 0;
                    break;
                }
            }
            if (!pure) continue;
            int has_nonadj_branch = 0;
            for (int p = 0; p < t->nblocks; p++) {
                if (!t->blk[p].reach) continue;
                for (int k = 0; k < t->blk[p].nsucc; k++) {
                    if (t->blk[p].succ[k] == b &&
                        (p != b - 1 || t->blk[p].term == TERM_JUMP || t->blk[p].term == TERM_CBRANCH)) {
                        if (p != b - 1) has_nonadj_branch = 1;
                    }
                }
            }
            if (has_nonadj_branch) bk->inline_end = 1;
        }
    }
    return 0;
}

static void analyze(T* t) {
    const GcnShaderIn* in = t->in;
    // block-scoped EXEC forward dataflow + PS may_discard analysis.
    t->exec_dynamic = 0;
    t->may_discard = 0;
    if (t->spv_opt) {
        t->blk[0].exec_vis = 1;
        t->blk[0].exec_state_in = (ExecState){.exec_all_ones = 1, .exec_wqm_ones = 1, .ones_lo = 0, .ones_hi = 0};
        t->blk[0].must_exp_in = 0;
        int changed = 1;
        while (changed) {
            changed = 0;
            for (int b = 0; b < t->nblocks; b++) {
                if (!t->blk[b].reach || !t->blk[b].exec_vis) continue;
                ExecState st = t->blk[b].exec_state_in;
                uint8_t mexp = t->blk[b].must_exp_in;
                for (int i = t->blk[b].start; i < t->blk[b].end; i++) {
                    if (i == t->blk[b].term_i) break;
                    const GcnInst* g = &t->insts[i].in;
                    if (t->ps && g->enc == GCN_EXP) {
                        unsigned tgt = (g->w0 >> 4) & 0x3f;
                        if (tgt <= 8 && st.exec_all_ones) mexp = 1;
                    }
                    if (exec_state_step(&st, g)) t->exec_dynamic = 1;
                }
                for (int k = 0; k < t->blk[b].nsucc; k++) {
                    int s = t->blk[b].succ[k];
                    if (s < 0 || s >= t->nblocks) continue;
                    if (!t->blk[s].exec_vis) {
                        t->blk[s].exec_vis = 1;
                        t->blk[s].exec_state_in = st;
                        t->blk[s].must_exp_in = mexp;
                        changed = 1;
                    } else {
                        ExecState prev = t->blk[s].exec_state_in;
                        uint8_t pm = t->blk[s].must_exp_in;
                        t->blk[s].exec_state_in.exec_all_ones &= st.exec_all_ones;
                        t->blk[s].exec_state_in.exec_wqm_ones &= st.exec_wqm_ones;
                        t->blk[s].exec_state_in.ones_lo &= st.ones_lo;
                        t->blk[s].exec_state_in.ones_hi &= st.ones_hi;
                        t->blk[s].must_exp_in &= mexp;
                        if (prev.exec_all_ones != t->blk[s].exec_state_in.exec_all_ones ||
                            prev.exec_wqm_ones != t->blk[s].exec_state_in.exec_wqm_ones ||
                            prev.ones_lo != t->blk[s].exec_state_in.ones_lo ||
                            prev.ones_hi != t->blk[s].exec_state_in.ones_hi ||
                            pm != t->blk[s].must_exp_in)
                            changed = 1;
                    }
                }
            }
        }
        // Final converged pass: check whether PS can discard any pixel.
        if (t->ps) {
            int has_real_exp = 0;
            for (int b = 0; b < t->nblocks && !has_real_exp; b++) {
                if (!t->blk[b].reach || !t->blk[b].exec_vis) continue;
                for (int i = t->blk[b].start; i < t->blk[b].end; i++) {
                    if (i == t->blk[b].term_i) break;
                    const GcnInst* g = &t->insts[i].in;
                    if (g->enc == GCN_EXP && (((g->w0 >> 4) & 0x3f) <= 8)) { has_real_exp = 1; break; }
                }
            }
            for (int b = 0; b < t->nblocks; b++) {
                if (!t->blk[b].reach || !t->blk[b].exec_vis) continue;
                ExecState st = t->blk[b].exec_state_in;
                uint8_t mexp = t->blk[b].must_exp_in;
                for (int i = t->blk[b].start; i < t->blk[b].end; i++) {
                    if (i == t->blk[b].term_i) break;
                    const GcnInst* g = &t->insts[i].in;
                    if (!t->insts[i].fetch && g->enc == GCN_SOP1 && g->op == 32) {
                        // Indirect jump (s_setpc_b64) in PS: target is unknown, conservatively keep kill.
                        t->may_discard = 1;
                    }
                    if (g->enc == GCN_EXP) {
                        unsigned tgt = (g->w0 >> 4) & 0x3f;
                        if (tgt == 9) {
                            if (t->exec_dynamic || has_real_exp || !st.exec_all_ones) t->may_discard = 1;
                            else mexp = 1;
                        } else if (tgt <= 8) {
                            if (!st.exec_all_ones) t->may_discard = 1;
                            else mexp = 1;
                        }
                    }
                    exec_state_step(&st, g);
                }
                int exits = t->blk[b].term == TERM_END;
                for (int k = 0; k < t->blk[b].nsucc; k++)
                    if (t->blk[b].succ[k] >= t->nblocks) exits = 1;
                if (exits && !mexp) t->may_discard = 1;
            }
        }
    } else {
        int changed = 1;
        while (changed) {
            changed = 0;
            for (int b = 0; b < t->nblocks; b++) {
                if (!t->blk[b].reach) continue;
                int st_ = t->blk[b].exec_in;
                for (int i = t->blk[b].start; i < t->blk[b].end; i++) {
                    int eff = inst_exec_effect(&t->insts[i].in);
                    if (eff == 2) { st_ = 1; t->exec_dynamic = 1; }
                    else if (eff == 1) st_ = 0;
                    if (i == t->blk[b].term_i) break;
                }
                if (st_) {
                    for (int k = 0; k < t->blk[b].nsucc; k++) {
                        int s = t->blk[b].succ[k];
                        if (s >= 0 && s < t->nblocks && !t->blk[s].exec_in) {
                            t->blk[s].exec_in = 1;
                            changed = 1;
                        }
                    }
                }
            }
        }
        t->may_discard = t->exec_dynamic;
    }
    // block-scoped user_live_in forward dataflow: bit u is 1 if s[u] may still hold its initial
    // push.user[u] value along some CFG path reaching block b.
    t->blk[0].user_live_in = t->cs_user_sgprs >= 16 ? 0xFFFFu : (uint16_t)((1u << t->cs_user_sgprs) - 1u);
    int uchanged = 1;
    while (uchanged) {
        uchanged = 0;
        for (int b = 0; b < t->nblocks; b++) {
            if (!t->blk[b].reach) continue;
            uint16_t live = t->blk[b].user_live_in;
            for (int i = t->blk[b].start; i < t->blk[b].end; i++) {
                if (i == t->blk[b].term_i) break;
                live &= (uint16_t)~inst_user_kill_mask(&t->insts[i].in);
            }
            for (int k = 0; k < t->blk[b].nsucc; k++) {
                int s = t->blk[b].succ[k];
                if (s >= 0 && s < t->nblocks) {
                    uint16_t next = t->blk[s].user_live_in | live;
                    if (next != t->blk[s].user_live_in) {
                        t->blk[s].user_live_in = next;
                        uchanged = 1;
                    }
                }
            }
        }
    }
    // CFG-wide conservative float-class and 2x2-quad-uniformity forward dataflows (spv_opt).
    if (t->spv_opt) {
        t->blk[0].fclass_vis = 1;
        // Every non-input VGPR OpVariable is zero-initialized (+0.0f = class 4 unit_v), so
        // EXEC-masked writes to temporary VGPRs preserve finiteness on inactive lanes.
        memset(&t->blk[0].fclass_in, 0xff, sizeof t->blk[0].fclass_in);
        if (t->ps) {
            uint32_t ena = in->ps_input_addr ? in->ps_input_addr : in->ps_input_ena;
            static const uint8_t cnt[16] = {2, 2, 2, 3, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1};
            unsigned v = 0;
            for (int b = 0; b < 8; b++) if (ena & (1u << b)) v += cnt[b];
            for (int b = 8; b < 12; b++) if (ena & (1u << b)) v++;
            if (ena & (1u << 12)) v++;
            for (unsigned r = 0; r < v && r < 256; r++) fc_clear(&t->blk[0].fclass_in, r);
        } else if (t->cs) {
            fc_clear(&t->blk[0].fclass_in, 0);
            fc_clear(&t->blk[0].fclass_in, 1);
            fc_clear(&t->blk[0].fclass_in, 2);
        } else {
            fc_clear(&t->blk[0].fclass_in, 0);
            fc_clear(&t->blk[0].fclass_in, 3);
        }
        int fchanged = 1;
        while (fchanged) {
            fchanged = 0;
            for (int b = 0; b < t->nblocks; b++) {
                if (!t->blk[b].reach || !t->blk[b].fclass_vis) continue;
                FloatClassState fc = t->blk[b].fclass_in;
                ExecState es = t->blk[b].exec_state_in;
                for (int i = t->blk[b].start; i < t->blk[b].end; i++) {
                    if (i == t->blk[b].term_i) break;
                    const GcnInst* g = &t->insts[i].in;
                    fclass_step(&fc, g, !es.exec_wqm_ones);
                    exec_state_step(&es, g);
                }
                for (int k = 0; k < t->blk[b].nsucc; k++) {
                    int s = t->blk[b].succ[k];
                    if (s < 0 || s >= t->nblocks) continue;
                    if (!t->blk[s].fclass_vis) {
                        t->blk[s].fclass_vis = 1;
                        t->blk[s].fclass_in = fc;
                        fchanged = 1;
                    } else {
                        for (int w = 0; w < 4; w++) {
                            uint64_t p0 = t->blk[s].fclass_in.fin[w];
                            uint64_t p1 = t->blk[s].fclass_in.small[w];
                            uint64_t p2 = t->blk[s].fclass_in.med[w];
                            uint64_t p3 = t->blk[s].fclass_in.unit[w];
                            t->blk[s].fclass_in.fin[w] &= fc.fin[w];
                            t->blk[s].fclass_in.small[w] &= fc.small[w];
                            t->blk[s].fclass_in.med[w] &= fc.med[w];
                            t->blk[s].fclass_in.unit[w] &= fc.unit[w];
                            if (p0 != t->blk[s].fclass_in.fin[w] || p1 != t->blk[s].fclass_in.small[w] ||
                                p2 != t->blk[s].fclass_in.med[w] || p3 != t->blk[s].fclass_in.unit[w])
                                fchanged = 1;
                        }
                    }
                }
            }
        }
        t->blk[0].unif_vis = 1;
        t->blk[0].unif_in = (UnifState){.lo = ~0ull, .hi = ~0ull, .scc = 1};
        int quchanged = 1;
        while (quchanged) {
            quchanged = 0;
            for (int b = 0; b < t->nblocks; b++) {
                if (!t->blk[b].reach || !t->blk[b].unif_vis) continue;
                UnifState us = t->blk[b].unif_in;
                for (int i = t->blk[b].start; i < t->blk[b].end; i++) {
                    if (i == t->blk[b].term_i) break;
                    unif_state_step(&us, &t->insts[i].in);
                }
                for (int k = 0; k < t->blk[b].nsucc; k++) {
                    int s = t->blk[b].succ[k];
                    if (s < 0 || s >= t->nblocks) continue;
                    if (!t->blk[s].unif_vis) {
                        t->blk[s].unif_vis = 1;
                        t->blk[s].unif_in = us;
                        quchanged = 1;
                    } else {
                        UnifState prev = t->blk[s].unif_in;
                        t->blk[s].unif_in.lo &= us.lo;
                        t->blk[s].unif_in.hi &= us.hi;
                        t->blk[s].unif_in.scc &= us.scc;
                        if (prev.lo != t->blk[s].unif_in.lo || prev.hi != t->blk[s].unif_in.hi ||
                            prev.scc != t->blk[s].unif_in.scc)
                            quchanged = 1;
                    }
                }
            }
        }
    }
}

// Lightweight decode-only prescan of SGPR writes and branch edges for stable() (replaces Pass 1).
static void flow_write(struct Flow* f, unsigned reg, int cur_i) {
    if (reg >= 128) return;
    if (f->nw[reg] && f->w[reg][f->nw[reg] - 1] == (uint16_t)cur_i) return;
    if (f->nw[reg] < 32) f->w[reg][f->nw[reg]++] = (uint16_t)cur_i;
    else f->over[reg] = 1;
}

static void prescan_flow(const T* t, struct Flow* f) {
    memset(f, 0, sizeof *f);
    for (int b = 0; b < t->nblocks; b++) {
        const Block* bk = &t->blk[b];
        for (int i = bk->start; i < bk->end; i++) {
            const Inst* x = &t->insts[i];
            const GcnInst* g = &x->in;
            if (!x->fetch && g->enc == GCN_SOPP && is_branch(g)) {
                uint32_t target = x->pc + 4 + (uint32_t)((int16_t)(g->w0 & 0xffff) * 4);
                int tb = (size_t)(target / 4) < t->block_of_pc_len ? t->block_of_pc[target / 4] - 1 : -1;
                if (tb >= 0 && tb < t->nblocks) {
                    if (f->nedge < 256) {
                        f->e[f->nedge][0] = (uint16_t)i;
                        f->e[f->nedge][1] = (uint16_t)t->blk[tb].start;
                        f->nedge++;
                    } else {
                        f->edge_over = 1;
                    }
                }
                break;
            }
            if (i == bk->term_i) break;
            switch (g->enc) {
            case GCN_SMRD: {
                int n = 1 << (g->op & 7);
                if (gcn_op_name(GCN_SMRD, g->op) && n <= 16) {
                    unsigned sdst = (g->w0 >> 15) & 0x7f;
                    for (int k = 0; k < n; k++) flow_write(f, sdst + (unsigned)k, i);
                }
                break;
            }
            case GCN_SOP2: {
                const char* nm = gcn_op_name(GCN_SOP2, g->op);
                if (!nm) break;
                unsigned sd = (g->w0 >> 16) & 0x7f;
                int is64 = strstr(nm, "_b64") || strstr(nm, "_u64") || strstr(nm, "_i64");
                flow_write(f, sd, i);
                if (is64) flow_write(f, sd + 1, i);
                break;
            }
            case GCN_SOP1: {
                const char* nm = gcn_op_name(GCN_SOP1, g->op);
                if (!nm || !strcmp(nm, "s_swappc_b64") || !strcmp(nm, "s_setpc_b64")) break;
                unsigned sd = (g->w0 >> 16) & 0x7f;
                int is64 = strstr(nm, "_b64") != NULL;
                flow_write(f, sd, i);
                if (is64) flow_write(f, sd + 1, i);
                if (strstr(nm, "saveexec")) { flow_write(f, 126, i); flow_write(f, 127, i); }
                break;
            }
            case GCN_SOPK: {
                const char* nm = gcn_op_name(GCN_SOPK, g->op);
                if (!nm || !strncmp(nm, "s_cmpk_", 7)) break;
                flow_write(f, (g->w0 >> 16) & 0x7f, i);
                break;
            }
            case GCN_VOP1: case GCN_VOP2: case GCN_VOPC: case GCN_VOP3: {
                Valu v;
                decode_valu(g, &v);
                if (!v.nm) break;
                if (!strncmp(v.nm, "v_cmp", 5)) {
                    flow_write(f, v.sdst, i);
                    flow_write(f, v.sdst + 1, i);
                    if (v.nm[5] == 'x') { flow_write(f, 126, i); flow_write(f, 127, i); }
                } else if (!strcmp(v.nm, "v_readlane_b32") || !strcmp(v.nm, "v_readfirstlane_b32")) {
                    flow_write(f, v.dst, i);
                } else if (!strcmp(v.nm, "v_add_i32") || !strcmp(v.nm, "v_sub_i32") || !strcmp(v.nm, "v_subrev_i32")) {
                    flow_write(f, v.sdst, i);
                    flow_write(f, v.sdst + 1, i);
                }
                break;
            }
            default: break;
            }
        }
    }
}

// ------------------------------------------------------------------------------------------
// Structured CFG recognizer & emitter (OpSelectionMerge / OpLoopMerge), with OpSwitch fallback.
typedef struct {
    int hdr;
    int exit0;
    int exit1;
    SpvId cont_lbl;
    int* cont_reached;
    SpvId merge_lbl;
    int* merge_reached;
    SpvId exit1_var;
} LoopCtx;

static int is_active_blk(const T* t, int b) {
    return b >= 0 && b < t->nblocks && t->blk[b].reach && !t->blk[b].inline_end;
}

static int is_inline_end(const T* t, int b) {
    return t->struct_ext && b >= 0 && b < t->nblocks && t->blk[b].inline_end;
}

static int is_loop_target(const LoopCtx* lp, int b) {
    return lp->hdr >= 0 && (b == lp->hdr || b == lp->exit0 || (lp->exit1 >= 0 && b == lp->exit1));
}

static int max_latch_of(const T* t, int b) {
    int ml = -1;
    for (int p = b; p < t->nblocks; p++) {
        if (!is_active_blk(t, p)) continue;
        for (int k = 0; k < t->blk[p].nsucc; k++)
            if (t->blk[p].succ[k] == b && p > ml) ml = p;
    }
    return ml;
}

static int has_external_entry(const T* t, int rlo, int rhi) {
    for (int p = 0; p < t->nblocks; p++) {
        if (!is_active_blk(t, p) || (p >= rlo && p < rhi)) continue;
        for (int k = 0; k < t->blk[p].nsucc; k++) {
            int s = t->blk[p].succ[k];
            if (is_inline_end(t, s)) continue;
            if (s > rlo && s < rhi) return 1;
        }
    }
    return 0;
}

static int only_entered_from(const T* t, int rlo, int rhi, int pred) {
    for (int p = 0; p < t->nblocks; p++) {
        if (!is_active_blk(t, p) || (p >= rlo && p < rhi)) continue;
        for (int k = 0; k < t->blk[p].nsucc; k++) {
            int s = t->blk[p].succ[k];
            if (is_inline_end(t, s)) continue;
            if (s >= rlo && s < rhi && !(s == rlo && p == pred)) return 1;
        }
    }
    return 0;
}

static int only_entered_at_head_from_range(const T* t, int rlo, int rhi, int plo, int phi) {
    for (int p = 0; p < t->nblocks; p++) {
        if (!is_active_blk(t, p) || (p >= rlo && p < rhi)) continue;
        for (int k = 0; k < t->blk[p].nsucc; k++) {
            int s = t->blk[p].succ[k];
            if (is_inline_end(t, s)) continue;
            if (s >= rlo && s < rhi && !(s == rlo && p >= plo && p < phi)) return 1;
        }
    }
    return 0;
}

static int any_active(const T* t, int lo, int hi) {
    for (int b = lo; b < hi; b++)
        if (is_active_blk(t, b)) return 1;
    return 0;
}

static int last_active_in(const T* t, int lo, int hi) {
    for (int b = hi - 1; b >= lo; b--)
        if (is_active_blk(t, b)) return b;
    return -1;
}

enum { LOOP_NONE = 0, LOOP_SIMPLE, LOOP_EXIT_OUTER, LOOP_DUAL_EPI, LOOP_DUAL_OUTER };
typedef struct {
    int kind;
    int ml;
    int exit0, exit1;
    int epi_hi;
    int next_cur;
} LoopPlan;

enum { CB_NONE = 0, CB_DIAMOND, CB_OR_CHAIN, CB_EXEC_IFELSE, CB_SIMPLE_IF };
typedef struct {
    int kind;
    int merge;
    int else_hi;
    int lt_i;
} CBranchPlan;

static int struct_check(const T* t, int lo, int hi, int exit_blk, LoopCtx loop,
                        int in_loop_body, int* has_loops);

static int classify_loop(const T* t, int cur, int hi, int exit_blk, LoopCtx outer,
                         LoopPlan* plan, int* has_loops) {
    memset(plan, 0, sizeof *plan);
    plan->exit1 = -1;
    int ml = max_latch_of(t, cur);
    if (ml < cur || ml >= hi || has_external_entry(t, cur, ml + 1)) return 0;
    plan->ml = ml;
    int exits[4], nexits = 0;
    for (int p = cur; p <= ml; p++) {
        if (!is_active_blk(t, p)) continue;
        for (int k = 0; k < t->blk[p].nsucc; k++) {
            int s = t->blk[p].succ[k];
            if (s >= cur && s <= ml) continue;
            if (is_inline_end(t, s)) continue;
            int seen = 0;
            for (int j = 0; j < nexits; j++) if (exits[j] == s) seen = 1;
            if (!seen) {
                if (nexits >= 3) return 0;
                exits[nexits++] = s;
            }
        }
    }
    int def_exit = (ml + 1 < hi) ? (ml + 1) : exit_blk;
    if (nexits == 0) {
        plan->kind = LOOP_SIMPLE;
        plan->exit0 = def_exit;
        plan->next_cur = ml + 1;
    } else if (nexits == 1) {
        int e = exits[0];
        if (e == def_exit) {
            plan->kind = LOOP_SIMPLE;
            plan->exit0 = e;
            plan->next_cur = ml + 1;
        } else if (t->struct_ext && e > ml + 1 && (e < hi || e == exit_blk) &&
                   !any_active(t, ml + 1, e <= hi ? e : hi)) {
            plan->kind = LOOP_SIMPLE;
            plan->exit0 = e;
            plan->next_cur = (e <= hi) ? e : hi;
        } else if (t->struct_ext && is_loop_target(&outer, e) && !any_active(t, ml + 1, hi)) {
            plan->kind = LOOP_EXIT_OUTER;
            plan->exit0 = e;
            plan->next_cur = hi;
        } else {
            return 0;
        }
    } else if (nexits == 2 && t->struct_ext) {
        int e0 = def_exit, e1 = -1;
        if (exits[0] == e0) e1 = exits[1];
        else if (exits[1] == e0) e1 = exits[0];
        else return 0;
        if (is_loop_target(&outer, e1)) {
            plan->kind = LOOP_DUAL_OUTER;
            plan->exit0 = e0;
            plan->exit1 = e1;
            plan->next_cur = ml + 1;
        } else if (e1 > ml + 1 && (e1 < hi || (e1 == hi && hi == exit_blk) || e1 == exit_blk)) {
            int epi_hi = (e1 <= hi) ? e1 : hi;
            int dummy = 0;
            if (only_entered_at_head_from_range(t, ml + 1, epi_hi, cur, ml + 1)) return 0;
            if (!struct_check(t, ml + 1, epi_hi, e1, outer, 0, &dummy)) return 0;
            plan->kind = LOOP_DUAL_EPI;
            plan->exit0 = e0;
            plan->exit1 = e1;
            plan->epi_hi = epi_hi;
            plan->next_cur = epi_hi;
            if (has_loops && dummy) *has_loops = 1;
        } else {
            return 0;
        }
    } else {
        return 0;
    }
    LoopCtx inner = {.hdr = cur, .exit0 = plan->exit0, .exit1 = plan->exit1};
    int dummy = 0;
    if (!struct_check(t, cur, ml + 1, plan->exit0, inner, 1, &dummy)) return 0;
    if (has_loops) *has_loops = 1;
    return 1;
}

static int classify_unrotated_loop(const T* t, int cur, int hi, int exit_blk,
                                   int* out_cond_b, int* out_lexit, int* has_loops) {
    if (!t->struct_ext) return 0;
    const Block* bk = &t->blk[cur];
    if (bk->term != TERM_JUMP) return 0;
    int cond_b = bk->succ[0];
    if (cond_b <= cur + 1 || cond_b >= hi || !is_active_blk(t, cond_b)) return 0;
    const Block* cb = &t->blk[cond_b];
    if (cb->term != TERM_CBRANCH || cb->succ[0] != cur + 1 || cb->succ[1] != cond_b + 1) return 0;
    if (max_latch_of(t, cur + 1) != cond_b) return 0;
    // External entries into [cur+1, cond_b+1) must ONLY be cur -> cond_b.
    for (int p = 0; p < t->nblocks; p++) {
        if (!is_active_blk(t, p) || (p >= cur + 1 && p <= cond_b)) continue;
        for (int k = 0; k < t->blk[p].nsucc; k++) {
            int s = t->blk[p].succ[k];
            if (is_inline_end(t, s)) continue;
            if (s >= cur + 1 && s <= cond_b && !(p == cur && s == cond_b)) return 0;
        }
    }
    int lexit = (cond_b + 1 < hi) ? (cond_b + 1) : exit_blk;
    LoopCtx inner = {.hdr = cond_b, .exit0 = lexit, .exit1 = -1};
    int dummy = 0;
    if (!struct_check(t, cur + 1, cond_b, cond_b, inner, 0, &dummy)) return 0;
    *out_cond_b = cond_b;
    *out_lexit = lexit;
    if (has_loops) *has_loops = 1;
    return 1;
}

#define MAX_OR_CHAIN 32

static int classify_cbranch(const T* t, int cur, int hi, int exit_blk, LoopCtx loop,
                            CBranchPlan* plan, int* has_loops) {
    memset(plan, 0, sizeof *plan);
    int tb = t->blk[cur].succ[0];
    if (tb <= cur || tb >= hi) return 0;
    int lt_i = last_active_in(t, cur + 1, tb);

    // 1. Standard if-else diamond (including nested merge == exit_blk when struct_ext=1)
    if (lt_i >= 0 && t->blk[lt_i].term == TERM_JUMP && (t->struct_ext || lt_i == tb - 1)) {
        int merge = t->blk[lt_i].succ[0];
        if (merge > tb && (merge < hi || (merge == hi && hi == exit_blk) ||
                           (t->struct_ext && merge == exit_blk))) {
            int else_hi = (merge <= hi) ? merge : hi;
            int d1 = 0, d2 = 0;
            if (!only_entered_from(t, cur + 1, tb, cur) &&
                !only_entered_from(t, tb, else_hi, cur) &&
                struct_check(t, cur + 1, tb, merge, loop, 0, &d1) &&
                struct_check(t, tb, else_hi, merge, loop, 0, &d2)) {
                plan->kind = CB_DIAMOND;
                plan->merge = merge;
                plan->else_hi = else_hi;
                plan->lt_i = lt_i;
                if (has_loops && (d1 || d2)) *has_loops = 1;
                return 1;
            }
        }
    }

    // 2. Chained short-circuit || (a || b || c ... -> [tb, else_hi))
    if (t->struct_ext && tb - cur >= 3 && tb - cur <= MAX_OR_CHAIN) {
        int chain_ok = 1;
        for (int j = cur; j < tb - 1; j++) {
            if (!is_active_blk(t, j) || t->blk[j].term != TERM_CBRANCH ||
                t->blk[j].succ[0] != tb || t->blk[j].succ[1] != j + 1) {
                chain_ok = 0;
                break;
            }
        }
        const Block* ltb = &t->blk[tb - 1];
        if (chain_ok && is_active_blk(t, tb - 1) && ltb->term == TERM_CBRANCH && ltb->succ[1] == tb) {
            int merge = ltb->succ[0];
            if (merge > tb && (merge < hi || (merge == hi && hi == exit_blk) || merge == exit_blk)) {
                int else_hi = (merge <= hi) ? merge : hi;
                // Ensure each intermediate test block cur+1..tb-1 is only entered from its predecessor
                int entry_ok = 1;
                for (int j = cur + 1; j < tb && entry_ok; j++)
                    if (only_entered_from(t, j, j + 1, j - 1)) entry_ok = 0;
                int d1 = 0;
                if (entry_ok &&
                    !only_entered_at_head_from_range(t, tb, else_hi, cur, tb) &&
                    struct_check(t, tb, else_hi, merge, loop, 0, &d1)) {
                    plan->kind = CB_OR_CHAIN;
                    plan->merge = merge;
                    plan->else_hi = else_hi;
                    plan->lt_i = tb - 1;
                    if (has_loops && d1) *has_loops = 1;
                    return 1;
                }
            }
        }
    }

    // 3. GCN EXEC-flip if-else / 2-clause short-circuit ||:
    //    cur -> (tb, cur+1); [cur+1, lt_i) -> lt_i; lt_i -> (merge, tb); [tb, else_hi) -> merge
    if (t->struct_ext && lt_i >= 0 && t->blk[lt_i].term == TERM_CBRANCH &&
        (t->blk[lt_i].succ[1] == tb ||
         (t->blk[lt_i].succ[1] > lt_i && t->blk[lt_i].succ[1] < tb && !any_active(t, lt_i + 1, tb)))) {
        int merge = t->blk[lt_i].succ[0];
        if (merge > tb && (merge < hi || (merge == hi && hi == exit_blk) || merge == exit_blk)) {
            int else_hi = (merge <= hi) ? merge : hi;
            int d1 = 0, d2 = 0;
            if (!only_entered_from(t, cur + 1, tb, cur) &&
                !only_entered_at_head_from_range(t, tb, else_hi, cur, tb) &&
                (lt_i == cur + 1 || struct_check(t, cur + 1, lt_i, lt_i, loop, 0, &d1)) &&
                struct_check(t, tb, else_hi, merge, loop, 0, &d2)) {
                plan->kind = CB_EXEC_IFELSE;
                plan->merge = merge;
                plan->else_hi = else_hi;
                plan->lt_i = lt_i;
                if (has_loops && (d1 || d2)) *has_loops = 1;
                return 1;
            }
        }
    }

    // 4. Simple if: then=[cur+1, tb), merge=tb
    int d1 = 0;
    if (!only_entered_from(t, cur + 1, tb, cur) &&
        struct_check(t, cur + 1, tb, tb, loop, 0, &d1)) {
        plan->kind = CB_SIMPLE_IF;
        plan->merge = tb;
        plan->else_hi = tb;
        if (has_loops && d1) *has_loops = 1;
        return 1;
    }
    return 0;
}

static int struct_check(const T* t, int lo, int hi, int exit_blk, LoopCtx loop,
                        int in_loop_body, int* has_loops) {
    int cur = lo;
    while (cur < hi) {
        if (t->struct_ext && !t->blk[cur].reach) { cur++; continue; }
        if (is_inline_end(t, cur)) return !any_active(t, cur + 1, hi);
        if (!(cur == lo && in_loop_body)) {
            LoopPlan lp;
            if (classify_loop(t, cur, hi, exit_blk, loop, &lp, has_loops)) {
                cur = lp.next_cur;
                continue;
            }
        }
        const Block* bk = &t->blk[cur];
        switch (bk->term) {
        case TERM_END:
            return !any_active(t, cur + 1, hi);
        case TERM_FALL:
            if (cur + 1 == hi) return hi == exit_blk;
            cur++;
            break;
        case TERM_JUMP: {
            int tb = bk->succ[0];
            if (is_inline_end(t, tb)) return !any_active(t, cur + 1, hi);
            int cond_b, lexit;
            if (classify_unrotated_loop(t, cur, hi, exit_blk, &cond_b, &lexit, has_loops)) {
                cur = cond_b + 1;
                break;
            }
            if (tb == exit_blk || is_loop_target(&loop, tb))
                return !any_active(t, cur + 1, hi);
            if (tb > cur && tb < hi && (tb == cur + 1 || (t->struct_ext && !any_active(t, cur + 1, tb)))) {
                cur = tb;
                break;
            }
            return 0;
        }
        case TERM_CBRANCH: {
            int tb = bk->succ[0], fb = bk->succ[1];
            if (is_inline_end(t, tb) || is_loop_target(&loop, tb) || tb == exit_blk) {
                if (fb == hi) return hi == exit_blk;
                cur = fb;
                break;
            }
            CBranchPlan cb;
            if (classify_cbranch(t, cur, hi, exit_blk, loop, &cb, has_loops)) {
                cur = cb.else_hi;
                break;
            }
            return 0;
        }
        default: return 0;
        }
    }
    return 1;
}

static void emit_shader_return(T* t) {
    if (t->ps && t->emit_kill) {
        // pixels that never exported with their exec bit set are discarded, as on the GPU
        SpvId ex = reg_var(t, &t->exported, 0);
        SpvId kill = spv_id(&t->m), keep = spv_id(&t->m);
        SpvId dead = emit(t, SpvOpIEqual, t->t_bool, 2, ld(t, ex), t->c0);
        emitv(t, SpvOpSelectionMerge, 2, keep, 0);
        emitv(t, SpvOpBranchConditional, 3, dead, kill, keep);
        emitv(t, SpvOpLabel, 1, kill);
        emitv(t, SpvOpKill, 0);
        emitv(t, SpvOpLabel, 1, keep);
    }
    emitv(t, SpvOpReturn, 0);
}

static SpvId emit_branch_cond(T* t, const GcnInst* g) {
    // scc / vcc / exec: GCN branches once for the whole wave. Each lane here holds its own bit,
    // so a pixel shader would split its 2x2 quads (some pixels killed, others not) and break
    // texture derivatives and quad reads. Take the quad's OR, unless CFG-wide uniformity analysis
    // proves the tested scalar flag is already identical across all 4 pixels of every 2x2 quad.
    SpvId pos = bit0(t, g->op <= 5 ? scc_get(t) : sget(t, g->op <= 7 ? 106 : 126));
    int is_unif = 0;
    if (t->spv_opt) {
        if (g->op <= 5) is_unif = t->cur_unif.scc;
        else if (g->op <= 7) is_unif = unif_get(&t->cur_unif, 106);
        else is_unif = unif_get(&t->cur_unif, 126);
    }
    if (t->ps && !is_unif) pos = quad_any(t, pos);
    return (g->op & 1) ? pos : emit(t, SpvOpLogicalNot, t->t_bool, 1, pos);
}

// Only specialize the two directional shadow programs. Recognize their CB
// layouts and the arithmetic at the substitution points, never guest addresses.
// The draw must independently verify the actual fit/clear/resolve chain before
// it supplies a nonzero parameter. Other draws keep the original arithmetic.
static int cascade_op(const T* t, int i, const char* name) {
    if (i < 0 || i >= t->ninst) return 0;
    const GcnInst* g = &t->insts[i].in;
    const char* nm = gcn_op_name(g->enc, g->op);
    return nm && !strcmp(nm, name);
}

static void cascade_scan(T* t) {
    unsigned fit = 0, filter = 0, images = 0, loads = 0, shadow = 0;
    int log_floor = -1, uv = -1, sum = -1;
    for (int i = 0; i < t->ninst; ++i) {
        const GcnInst* g = &t->insts[i].in;
        if (g->enc == GCN_MIMG) {
            ++images;
            if (cascade_op(t, i, "image_load_mip") && ((g->w0 >> 8) & 15) == 1) {
                unsigned res = (g->w1 >> 16) & 31;
                if (images == 2) shadow = res;
                if (images == 1 || res == shadow) loads++;
            }
        }
        if (g->enc == GCN_SMRD && g->op >= 8 && (g->w0 & 256)) {
            unsigned base = ((g->w0 >> 9) & 63) * 2;
            unsigned off = (g->w0 & 255) * 4;
            if (base == 0) {
                if (off == 0x1e0) fit |= 1;
                if (off == 0x1f0) fit |= 2;
                if (off == 0x200) fit |= 4;
                if (off == 0x210) fit |= 8;
            }
            if (base == 12 && g->op == 10) {
                if (off == 0xf0) filter |= 1;
                if (off == 0x110) { filter |= 2; t->sun.slope = (g->w0 >> 15) & 127; }
            }
        }
        if (g->enc == GCN_VOP1 && cascade_op(t, i, "v_floor_f32") && cascade_op(t, i+1, "v_floor_f32")) {
            if (cascade_op(t, i-2, "v_log_f32") && cascade_op(t, i-1, "v_log_f32") &&
                cascade_op(t, i+2, "v_exp_f32") && cascade_op(t, i+3, "v_exp_f32")) log_floor = i;
            if (loads == 10 && cascade_op(t, i+2, "s_waitcnt") && cascade_op(t, i+3, "v_sub_f32")) uv = i;
        }
        if (g->enc == GCN_SOP1 && g->has_literal && g->literal == 0x3e800000 &&
            cascade_op(t, i, "s_mov_b32") && cascade_op(t, i-1, "v_add_f32") &&
            cascade_op(t, i-2, "v_add_f32")) sum = i - 1;
    }
    if ((t->in->cascade & GCN_CASCADE_FIT) && images == 4 && fit == 15 && log_floor >= 0) {
        t->out->cascade = GCN_CASCADE_FIT;
        t->sun.start = log_floor;
    } else if ((t->in->cascade & GCN_CASCADE_PCF) && !t->dispatch &&
               images == 10 && loads == 10 && filter == 3 && uv >= 0 && sum > uv) {
        t->out->cascade = GCN_CASCADE_PCF;
        t->sun.start = uv;
        t->sun.sum = sum;
    }
}

static SpvId cascade_param(T* t) {
    SpvId p = emit(t, SpvOpAccessChain, spv_ptr(&t->m, SpvStoragePushConstant, t->t_u32), 2, t->push_var, ku(t, 5));
    return F(t, emit(t, SpvOpLoad, t->t_u32, 1, p));
}

// Convolve the game's separable [1-f, 1, f] tent with [1, 2, 1].
// Each axis sums to 8 at every subtexel phase. Filter visibility after
// each depth comparison, never average unrelated caster depths.
static void cascade_axis(T* t, SpvId uv, SpvId size, SpvId coord[5], SpvId weight[5]) {
    SpvId base = ext(t, t->t_f32, GLSLFloor, 1, uv);
    SpvId f = emit(t, SpvOpFSub, t->t_f32, 2, uv, base);
    SpvId two_f = emit(t, SpvOpFAdd, t->t_f32, 2, f, f);
    weight[0] = emit(t, SpvOpFSub, t->t_f32, 2, t->cf1, f);
    weight[1] = emit(t, SpvOpFSub, t->t_f32, 2, kf(t, 3), two_f);
    weight[2] = kf(t, 3);
    weight[3] = emit(t, SpvOpFAdd, t->t_f32, 2, t->cf1, two_f);
    weight[4] = f;
    SpvId center = emit(t, SpvOpConvertFToS, t->t_i32, 1, base);
    SpvId last = emit(t, SpvOpISub, t->t_i32, 2, size, ki(t, 1));
    for (int i = 0; i < 5; ++i) {
        SpvId c = emit(t, SpvOpIAdd, t->t_i32, 2, center, ki(t, i-2));
        c = ext(t, t->t_i32, GLSLSMax, 2, c, ki(t, 0));
        coord[i] = ext(t, t->t_i32, GLSLSMin, 2, c, last);
    }
}

static void cascade_pcf(T* t, unsigned dst) {
    if (t->out->nimages != 2 || t->out->images[1].type != 9 || t->out->images[1].is_int ||
        !t->in_attr[0]) return;
    // attr0.zw is the fit's actual magnification, shared by the whole
    // cascade. Transition from the native tent over one octave.
    SpvId fit = emit(t, SpvOpLoad, t->t_v4f, 1, t->in_attr[0]);
    SpvId sx = emit(t, SpvOpCompositeExtract, t->t_f32, 2, fit, 2);
    SpvId sy = emit(t, SpvOpCompositeExtract, t->t_f32, 2, fit, 3);
    SpvId area = emit(t, SpvOpFMul, t->t_f32, 2, sx, sy);
    SpvId inv = ext(t, t->t_f32, GLSLInverseSqrt, 1, ext(t, t->t_f32, GLSLNMax, 2, area, t->cf1));
    SpvId ratio = emit(t, SpvOpFMul, t->t_f32, 2, cascade_param(t), inv);
    SpvId coarse = emit(t, SpvOpFOrdGreaterThan, t->t_bool, 2, ratio, t->cf1);
    SpvId wide = spv_id(&t->m), merge = spv_id(&t->m);
    emitv(t, SpvOpSelectionMerge, 2, merge, 0);
    emitv(t, SpvOpBranchConditional, 3, coarse, wide, merge);
    emitv(t, SpvOpLabel, 1, wide);
    SpvId x[5], y[5], wx[5], wy[5];
    SpvId img = emit(t, SpvOpLoad, t->img_type[1], 1, t->img_var[1]);
    SpvId size = emit(t, SpvOpImageQuerySizeLod, t->t_v2i, 2, img, ki(t, 0));
    cascade_axis(t, t->sun.u, emit(t, SpvOpCompositeExtract, t->t_i32, 2, size, 0), x, wx);
    cascade_axis(t, t->sun.v, emit(t, SpvOpCompositeExtract, t->t_i32, 2, size, 1), y, wy);
    SpvId slope = F(t, sget(t, t->sun.slope));
    SpvId total = t->cf0;
    for (int j = 0; j < 5; ++j) {
        SpvId row = t->cf0;
        for (int i = 0; i < 5; ++i) {
            SpvId coord = emit(t, SpvOpCompositeConstruct, t->t_v2i, 2, x[i], y[j]);
            SpvId tex = emit(t, SpvOpImageFetch, t->t_v4f, 4, img, coord, 2, ki(t, 0));
            SpvId z = emit(t, SpvOpCompositeExtract, t->t_f32, 2, tex, 0);
            SpvId dz = emit(t, SpvOpFSub, t->t_f32, 2, t->sun.z, z);
            SpvId occ = emit(t, SpvOpFMul, t->t_f32, 2, dz, slope);
            occ = ext(t, t->t_f32, GLSLFClamp, 3, occ, t->cf0, t->cf1);
            row = ext(t, t->t_f32, GLSLFma, 3, occ, wx[i], row);
        }
        total = ext(t, t->t_f32, GLSLFma, 3, row, wy[j], total);
    }
    // The original epilogue divides by four, applies contrast, squares
    // the red channel and blends between cascades. Keep it intact.
    SpvId sum = ext(t, t->t_f32, GLSLFma, 3, total, kf(t, -1.0f/16.0f), kf(t, 4));
    SpvId native = F(t, ld(t, vreg(t, dst)));
    SpvId strength = emit(t, SpvOpFSub, t->t_f32, 2, ratio, t->cf1);
    strength = ext(t, t->t_f32, GLSLNMin, 2, strength, t->cf1);
    SpvId delta = emit(t, SpvOpFSub, t->t_f32, 2, sum, native);
    st(t, vreg(t, dst), U(t, ext(t, t->t_f32, GLSLFma, 3, delta, strength, native)));
    emitv(t, SpvOpBranch, 1, merge);
    emitv(t, SpvOpLabel, 1, merge);
}

static void translate_inst(T* t, const Inst* x) {
    const GcnInst* g = &x->in;
    int swappc = 0;
    switch (g->enc) {
    case GCN_SOPP: {
        const char* nm = gcn_op_name(GCN_SOPP, g->op);
        if (!nm) unsupported(t, "sopp?");
        else if (t->cs && g->op == 10) {  // s_barrier
            emitv(t, SpvOpControlBarrier, 3, ku(t, SpvScopeWorkgroup), ku(t, SpvScopeWorkgroup),
                  ku(t, SpvMemorySemanticsAcquireRelease | SpvMemorySemanticsWorkgroupMemory));
        }
        break;  // s_nop, s_waitcnt, s_barrier, s_sendmsg ...
    }
    case GCN_SOP1: do_sop1(t, g, &swappc); break;
    case GCN_SOP2: do_sop2(t, g); break;
    case GCN_SOPK: do_sopk(t, g); break;
    case GCN_SOPC: do_sopc(t, g); break;
    case GCN_SMRD: do_smrd(t, g); break;
    case GCN_VOP1: case GCN_VOP2: case GCN_VOPC: case GCN_VOP3: {
        Valu v;
        decode_valu(g, &v);
        if (!v.nm) { unsupported(t, "valu?"); break; }
        if (t->out->cascade == GCN_CASCADE_FIT &&
            (t->cur_i == t->sun.start || t->cur_i == t->sun.start+1)) {
            // Only the log-scale floors, never the later texel-origin floors.
            SpvId steps = ext(t, t->t_f32, GLSLNMax, 2, cascade_param(t), t->cf1);
            SpvId scaled = emit(t, SpvOpFMul, t->t_f32, 2, fsrc(t, &v, 0), steps);
            SpvId snapped = ext(t, t->t_f32, GLSLFloor, 1, scaled);
            vset(t, v.dst, U(t, emit(t, SpvOpFDiv, t->t_f32, 2, snapped, steps)));
            break;
        }
        if (t->out->cascade == GCN_CASCADE_PCF && t->cur_i == t->sun.start) {
            // The consecutive floors consume continuous texel coordinates.
            // The first depth subtraction consumes the receiver's light-space Z.
            Valu next, compare;
            decode_valu(&t->insts[t->cur_i+1].in, &next);
            decode_valu(&t->insts[t->cur_i+3].in, &compare);
            t->sun.u = fsrc(t, &v, 0);
            t->sun.v = fsrc(t, &next, 0);
            t->sun.z = fsrc(t, &compare, 0);
        }
        do_valu(t, &v);
        if (t->out->cascade == GCN_CASCADE_PCF && t->cur_i == t->sun.sum) cascade_pcf(t, v.dst);
        break;
    }
    case GCN_VINTRP: do_vintrp(t, g); break;
    case GCN_MUBUF: case GCN_MTBUF: do_mubuf(t, g); break;
    case GCN_MIMG: do_mimg(t, g); break;
    case GCN_EXP: do_exp(t, g); break;
    case GCN_DS:
        if (g->op == 53) { do_ds_swizzle(t, g); break; }
        if (do_ds_lds(t, g)) break;
        /* fall through */
    default: {
        char nmb[24];
        snprintf(nmb, sizeof nmb, "%s_op%u", gcn_enc_name(g->enc), g->op);
        unsupported(t, nmb);
        break;
    }
    }
    if (swappc && !t->in->fetch) unsupported(t, "s_swappc(no fetch shader)");
    if (t->spv_opt) {
        exec_state_step(&t->cur_exec, g);
        t->cur_exec_dyn = !t->cur_exec.exec_wqm_ones;
        unif_state_step(&t->cur_unif, g);
    } else {
        int eff = inst_exec_effect(g);
        if (eff == 2) t->cur_exec_dyn = 1;
        else if (eff == 1) t->cur_exec_dyn = 0;
    }
}

static void emit_block_body(T* t, int b) {
    const Block* bk = &t->blk[b];
    if (t->spv_opt) {
        t->cur_exec = bk->exec_state_in;
        t->cur_exec_dyn = !t->cur_exec.exec_wqm_ones;
        t->cur_fclass = bk->fclass_in;
        t->cur_unif = bk->unif_in;
    } else {
        t->cur_exec_dyn = bk->exec_in;
        memset(&t->cur_fclass, 0, sizeof t->cur_fclass);
        memset(&t->cur_unif, 0, sizeof t->cur_unif);
    }
    t->crop.enabled = 0;  // an earlier emission may not dominate this one
    t->cur_user_live = bk->user_live_in;
    for (int i = bk->start; i < bk->end; i++) {
        if (i == bk->term_i) break;
        t->cur_i = i;
        translate_inst(t, &t->insts[i]);
    }
}

static void emit_exit(T* t, SpvId exit_lbl, int* exit_reached) {
    if (exit_lbl) {
        emitv(t, SpvOpBranch, 1, exit_lbl);
        if (exit_reached) *exit_reached = 1;
    } else {
        emit_shader_return(t);
    }
}

static void emit_loop_target(T* t, const LoopCtx* lp, int tb) {
    if (tb == lp->hdr) {
        emitv(t, SpvOpBranch, 1, lp->cont_lbl);
        if (lp->cont_reached) *lp->cont_reached = 1;
    } else if (lp->exit1 >= 0 && tb == lp->exit1) {
        st(t, lp->exit1_var, t->c1);
        emitv(t, SpvOpBranch, 1, lp->merge_lbl);
        if (lp->merge_reached) *lp->merge_reached = 1;
    } else {
        emitv(t, SpvOpBranch, 1, lp->merge_lbl);
        if (lp->merge_reached) *lp->merge_reached = 1;
    }
}

static void struct_emit(T* t, int lo, int hi, int exit_blk, SpvId exit_lbl, int* exit_reached,
                        LoopCtx loop, int in_loop_body) {
    Spv* m = &t->m;
    int cur = lo;
    while (cur < hi) {
        if (t->struct_ext && !t->blk[cur].reach) { cur++; continue; }
        if (is_inline_end(t, cur)) {
            emit_block_body(t, cur);
            emit_shader_return(t);
            return;
        }
        if (!(cur == lo && in_loop_body)) {
            LoopPlan lp;
            if (classify_loop(t, cur, hi, exit_blk, loop, &lp, NULL)) {
                SpvId exit1_var = 0;
                if (lp.exit1 >= 0) {
                    exit1_var = spv_id(m);
                    SPV_OP(&t->vars, SpvOpVariable, t->t_pc_u32, exit1_var, SpvStorageFunction, t->c0);
                    st(t, exit1_var, t->c0);
                }
                SpvId l_hdr = spv_id(m), l_body = spv_id(m), l_cont = spv_id(m), l_lmerge = spv_id(m);
                emitv(t, SpvOpBranch, 1, l_hdr);
                emitv(t, SpvOpLabel, 1, l_hdr);
                emitv(t, SpvOpLoopMerge, 3, l_lmerge, l_cont, 0);
                emitv(t, SpvOpBranch, 1, l_body);
                emitv(t, SpvOpLabel, 1, l_body);
                int lcont_r = 0, lmerge_r = 0;
                LoopCtx inner = {
                    .hdr = cur, .exit0 = lp.exit0, .exit1 = lp.exit1,
                    .cont_lbl = l_cont, .cont_reached = &lcont_r,
                    .merge_lbl = l_lmerge, .merge_reached = &lmerge_r,
                    .exit1_var = exit1_var,
                };
                struct_emit(t, cur, lp.ml + 1, lp.exit0, l_lmerge, &lmerge_r, inner, 1);
                emitv(t, SpvOpLabel, 1, l_cont);
                if (!lcont_r) {
                    emitv(t, SpvOpUnreachable, 0);
                } else {
                    SpvId it = emit(t, SpvOpIAdd, t->t_u32, 2, ld(t, t->itervar), ku(t, 1));
                    st(t, t->itervar, it);
                    SpvId cap = emit(t, SpvOpUGreaterThanEqual, t->t_bool, 2, it, ku(t, 1u << 16));
                    emitv(t, SpvOpBranchConditional, 3, cap, l_lmerge, l_hdr);
                    lmerge_r = 1;
                }
                emitv(t, SpvOpLabel, 1, l_lmerge);
                if (!lmerge_r) { emitv(t, SpvOpUnreachable, 0); return; }
                if (lp.kind == LOOP_EXIT_OUTER) {
                    emit_loop_target(t, &loop, lp.exit0);
                    return;
                }
                if (lp.kind == LOOP_DUAL_OUTER) {
                    SpvId took = emit(t, SpvOpINotEqual, t->t_bool, 2, ld(t, exit1_var), t->c0);
                    SpvId l_outer = spv_id(m), l_next = spv_id(m);
                    emitv(t, SpvOpSelectionMerge, 2, l_next, 0);
                    emitv(t, SpvOpBranchConditional, 3, took, l_outer, l_next);
                    emitv(t, SpvOpLabel, 1, l_outer);
                    emit_loop_target(t, &loop, lp.exit1);
                    emitv(t, SpvOpLabel, 1, l_next);
                } else if (lp.kind == LOOP_DUAL_EPI) {
                    SpvId took = emit(t, SpvOpINotEqual, t->t_bool, 2, ld(t, exit1_var), t->c0);
                    SpvId l_epi = spv_id(m), l_post = spv_id(m);
                    emitv(t, SpvOpSelectionMerge, 2, l_post, 0);
                    emitv(t, SpvOpBranchConditional, 3, took, l_post, l_epi);
                    emitv(t, SpvOpLabel, 1, l_epi);
                    int post_r = 1;
                    struct_emit(t, lp.ml + 1, lp.epi_hi, lp.exit1, l_post, &post_r, loop, 0);
                    emitv(t, SpvOpLabel, 1, l_post);
                }
                cur = lp.next_cur;
                if (cur == hi) { emit_exit(t, exit_lbl, exit_reached); return; }
                continue;
            }
        }
        const Block* bk = &t->blk[cur];
        emit_block_body(t, cur);
        switch (bk->term) {
        case TERM_END:
            emit_shader_return(t);
            return;
        case TERM_FALL:
            if (cur + 1 == hi) { emit_exit(t, exit_lbl, exit_reached); return; }
            cur++;
            break;
        case TERM_JUMP: {
            int tb = bk->succ[0];
            if (is_inline_end(t, tb)) {
                emit_block_body(t, tb);
                emit_shader_return(t);
                return;
            }
            int cond_b, lexit;
            if (classify_unrotated_loop(t, cur, hi, exit_blk, &cond_b, &lexit, NULL)) {
                SpvId l_hdr = spv_id(m), l_cond = spv_id(m), l_brk = spv_id(m);
                SpvId l_body = spv_id(m), l_cont = spv_id(m), l_lmerge = spv_id(m);
                emitv(t, SpvOpBranch, 1, l_hdr);
                emitv(t, SpvOpLabel, 1, l_hdr);
                emitv(t, SpvOpLoopMerge, 3, l_lmerge, l_cont, 0);
                emitv(t, SpvOpBranch, 1, l_cond);
                emitv(t, SpvOpLabel, 1, l_cond);
                emit_block_body(t, cond_b);
                SpvId cond = emit_branch_cond(t, &t->insts[t->blk[cond_b].term_i].in);
                emitv(t, SpvOpSelectionMerge, 2, l_body, 0);
                emitv(t, SpvOpBranchConditional, 3, cond, l_body, l_brk);
                emitv(t, SpvOpLabel, 1, l_brk);
                emitv(t, SpvOpBranch, 1, l_lmerge);
                emitv(t, SpvOpLabel, 1, l_body);
                int lcont_r = 0, lmerge_r = 1;
                LoopCtx inner = {
                    .hdr = cond_b, .exit0 = lexit, .exit1 = -1,
                    .cont_lbl = l_cont, .cont_reached = &lcont_r,
                    .merge_lbl = l_lmerge, .merge_reached = &lmerge_r,
                };
                struct_emit(t, cur + 1, cond_b, cond_b, l_cont, &lcont_r, inner, 0);
                emitv(t, SpvOpLabel, 1, l_cont);
                if (!lcont_r) {
                    emitv(t, SpvOpUnreachable, 0);
                } else {
                    SpvId it = emit(t, SpvOpIAdd, t->t_u32, 2, ld(t, t->itervar), ku(t, 1));
                    st(t, t->itervar, it);
                    SpvId cap = emit(t, SpvOpUGreaterThanEqual, t->t_bool, 2, it, ku(t, 1u << 16));
                    emitv(t, SpvOpBranchConditional, 3, cap, l_lmerge, l_hdr);
                }
                emitv(t, SpvOpLabel, 1, l_lmerge);
                cur = cond_b + 1;
                if (cur == hi) { emit_exit(t, exit_lbl, exit_reached); return; }
                break;
            }
            if (is_loop_target(&loop, tb)) { emit_loop_target(t, &loop, tb); return; }
            if (tb == exit_blk) { emit_exit(t, exit_lbl, exit_reached); return; }
            cur = tb;
            break;
        }
        case TERM_CBRANCH: {
            int tb = bk->succ[0], fb = bk->succ[1];
            SpvId cond = emit_branch_cond(t, &t->insts[bk->term_i].in);
            if (is_inline_end(t, tb)) {
                SpvId l_ret = spv_id(m), l_after = spv_id(m);
                emitv(t, SpvOpSelectionMerge, 2, l_after, 0);
                emitv(t, SpvOpBranchConditional, 3, cond, l_ret, l_after);
                emitv(t, SpvOpLabel, 1, l_ret);
                emit_block_body(t, tb);
                emit_shader_return(t);
                emitv(t, SpvOpLabel, 1, l_after);
                if (fb == hi) { emit_exit(t, exit_lbl, exit_reached); return; }
                cur = fb;
                break;
            }
            if (is_loop_target(&loop, tb)) {
                SpvId l_taken = spv_id(m), l_after = spv_id(m);
                emitv(t, SpvOpSelectionMerge, 2, l_after, 0);
                emitv(t, SpvOpBranchConditional, 3, cond, l_taken, l_after);
                emitv(t, SpvOpLabel, 1, l_taken);
                emit_loop_target(t, &loop, tb);
                emitv(t, SpvOpLabel, 1, l_after);
                if (fb == hi) { emit_exit(t, exit_lbl, exit_reached); return; }
                cur = fb;
                break;
            }
            if (tb == exit_blk) {
                if (fb == hi) { emit_exit(t, exit_lbl, exit_reached); return; }
                if (!exit_lbl) {
                    SpvId l_taken = spv_id(m), l_after = spv_id(m);
                    emitv(t, SpvOpSelectionMerge, 2, l_after, 0);
                    emitv(t, SpvOpBranchConditional, 3, cond, l_taken, l_after);
                    emitv(t, SpvOpLabel, 1, l_taken);
                    emit_shader_return(t);
                    emitv(t, SpvOpLabel, 1, l_after);
                    cur = fb;
                    break;
                }
                // Valid SPIR-V structured exit from inside an enclosing selection:
                // nest the remaining [fb, hi) inside the not-taken branch and branch to exit_lbl
                // from the selection's merge block l_after.
                SpvId l_fall = spv_id(m), l_after = spv_id(m);
                emitv(t, SpvOpSelectionMerge, 2, l_after, 0);
                emitv(t, SpvOpBranchConditional, 3, cond, l_after, l_fall);
                emitv(t, SpvOpLabel, 1, l_fall);
                int after_r = 1;
                struct_emit(t, fb, hi, exit_blk, l_after, &after_r, loop, 0);
                emitv(t, SpvOpLabel, 1, l_after);
                emit_exit(t, exit_lbl, exit_reached);
                return;
            }
            CBranchPlan cb;
            classify_cbranch(t, cur, hi, exit_blk, loop, &cb, NULL);
            if (cb.kind == CB_DIAMOND) {
                SpvId l_then = spv_id(m), l_else = spv_id(m), l_merge = spv_id(m);
                emitv(t, SpvOpSelectionMerge, 2, l_merge, 0);
                emitv(t, SpvOpBranchConditional, 3, cond, l_else, l_then);
                int m_reached = 0;
                emitv(t, SpvOpLabel, 1, l_then);
                struct_emit(t, cur + 1, tb, cb.merge, l_merge, &m_reached, loop, 0);
                emitv(t, SpvOpLabel, 1, l_else);
                struct_emit(t, tb, cb.else_hi, cb.merge, l_merge, &m_reached, loop, 0);
                emitv(t, SpvOpLabel, 1, l_merge);
                if (!m_reached) { emitv(t, SpvOpUnreachable, 0); return; }
                cur = cb.else_hi;
                if (cur == hi) { emit_exit(t, exit_lbl, exit_reached); return; }
            } else if (cb.kind == CB_OR_CHAIN) {
                int n = tb - cur - 1;
                SpvId g_lbl[MAX_OR_CHAIN], from_blk[MAX_OR_CHAIN];
                for (int k = 0; k < n; k++) {
                    SpvId ck = (k == 0) ? cond : emit_branch_cond(t, &t->insts[t->blk[cur + k].term_i].in);
                    from_blk[k] = t->cur_blk;
                    g_lbl[k] = spv_id(m);
                    SpvId l_next = spv_id(m);
                    emitv(t, SpvOpSelectionMerge, 2, g_lbl[k], 0);
                    emitv(t, SpvOpBranchConditional, 3, ck, g_lbl[k], l_next);
                    emitv(t, SpvOpLabel, 1, l_next);
                    if (k + 1 < n) emit_block_body(t, cur + k + 1);
                }
                emit_block_body(t, tb - 1);
                SpvId clt = emit_branch_cond(t, &t->insts[t->blk[tb - 1].term_i].in);
                SpvId cur_val = emit(t, SpvOpLogicalNot, t->t_bool, 1, clt);
                SpvId cur_from = t->cur_blk;
                emitv(t, SpvOpBranch, 1, g_lbl[n - 1]);
                for (int k = n - 1; k >= 0; k--) {
                    emitv(t, SpvOpLabel, 1, g_lbl[k]);
                    cur_val = emit(t, SpvOpPhi, t->t_bool, 4,
                                   spv_const_bool(m, 1), from_blk[k], cur_val, cur_from);
                    cur_from = g_lbl[k];
                    if (k > 0) emitv(t, SpvOpBranch, 1, g_lbl[k - 1]);
                }
                SpvId l_else = spv_id(m), l_merge = spv_id(m);
                emitv(t, SpvOpSelectionMerge, 2, l_merge, 0);
                emitv(t, SpvOpBranchConditional, 3, cur_val, l_else, l_merge);
                int m_reached = 1;
                emitv(t, SpvOpLabel, 1, l_else);
                struct_emit(t, tb, cb.else_hi, cb.merge, l_merge, &m_reached, loop, 0);
                emitv(t, SpvOpLabel, 1, l_merge);
                cur = cb.else_hi;
                if (cur == hi) { emit_exit(t, exit_lbl, exit_reached); return; }
            } else if (cb.kind == CB_EXEC_IFELSE) {
                SpvId from_cur = t->cur_blk;
                SpvId l_then = spv_id(m), l_gate = spv_id(m);
                emitv(t, SpvOpSelectionMerge, 2, l_gate, 0);
                emitv(t, SpvOpBranchConditional, 3, cond, l_gate, l_then);
                emitv(t, SpvOpLabel, 1, l_then);
                int lt_reached = 1;
                if (cb.lt_i > cur + 1) {
                    SpvId l_lt = spv_id(m);
                    lt_reached = 0;
                    struct_emit(t, cur + 1, cb.lt_i, cb.lt_i, l_lt, &lt_reached, loop, 0);
                    emitv(t, SpvOpLabel, 1, l_lt);
                }
                SpvId run_from_lt = 0, from_lt = 0;
                if (!lt_reached) {
                    emitv(t, SpvOpUnreachable, 0);
                } else {
                    emit_block_body(t, cb.lt_i);
                    SpvId clt = emit_branch_cond(t, &t->insts[t->blk[cb.lt_i].term_i].in);
                    run_from_lt = emit(t, SpvOpLogicalNot, t->t_bool, 1, clt);
                    from_lt = t->cur_blk;
                    emitv(t, SpvOpBranch, 1, l_gate);
                }
                emitv(t, SpvOpLabel, 1, l_gate);
                SpvId run_tb = lt_reached
                                   ? emit(t, SpvOpPhi, t->t_bool, 4,
                                          spv_const_bool(m, 1), from_cur, run_from_lt, from_lt)
                                   : spv_const_bool(m, 1);
                SpvId l_else = spv_id(m), l_merge = spv_id(m);
                emitv(t, SpvOpSelectionMerge, 2, l_merge, 0);
                emitv(t, SpvOpBranchConditional, 3, run_tb, l_else, l_merge);
                int m_reached = 1;
                emitv(t, SpvOpLabel, 1, l_else);
                struct_emit(t, tb, cb.else_hi, cb.merge, l_merge, &m_reached, loop, 0);
                emitv(t, SpvOpLabel, 1, l_merge);
                cur = cb.else_hi;
                if (cur == hi) { emit_exit(t, exit_lbl, exit_reached); return; }
            } else {
                SpvId l_then = spv_id(m), l_merge = spv_id(m);
                emitv(t, SpvOpSelectionMerge, 2, l_merge, 0);
                emitv(t, SpvOpBranchConditional, 3, cond, l_merge, l_then);
                int m_reached = 1;
                emitv(t, SpvOpLabel, 1, l_then);
                struct_emit(t, cur + 1, tb, tb, l_merge, &m_reached, loop, 0);
                emitv(t, SpvOpLabel, 1, l_merge);
                cur = tb;
            }
            break;
        }
        default: return;
        }
    }
    emit_exit(t, exit_lbl, exit_reached);
}

static void set_pc(T* t, uint32_t block) { st(t, t->pcvar, ku(t, block)); }

static void translate_body_dispatch(T* t) {
    for (int b = 0; b < t->nblocks; b++) {
        const Block* bk = &t->blk[b];
        if (t->dispatch) emitv(t, SpvOpLabel, 1, t->block_label[b]);
        emit_block_body(t, b);
        if (!t->dispatch) break;
        switch (bk->term) {
        case TERM_END:
            set_pc(t, (uint32_t)t->nblocks);
            break;
        case TERM_FALL:
            set_pc(t, (uint32_t)bk->succ[0]);
            break;
        case TERM_JUMP:
            set_pc(t, (uint32_t)bk->succ[0]);
            break;
        case TERM_CBRANCH: {
            SpvId cond = emit_branch_cond(t, &t->insts[bk->term_i].in);
            st(t, t->pcvar, sel(t, t->t_u32, cond, ku(t, (uint32_t)bk->succ[0]), ku(t, (uint32_t)bk->succ[1])));
            break;
        }
        }
        emitv(t, SpvOpBranch, 1, t->merge_label);
    }
}

// ------------------------------------------------------------------------------------------
void gcn_translate_discard(GcnTranslation* t) {
    if (!t) return;
    spv_free(&t->m);
    free(t->fi);
    free(t->vars.w);
    free(t->prolog.w);
    free(t->body.w);
    free(t->insts);
    free(t->block_of_pc);
    free(t->blk);
    free(t->lane_var);
    free(t->lane_prov);
    free(t);
}

GcnTranslation* gcn_translate_begin(const GcnShaderIn* in, GcnShaderOut* out) {
    memset(out, 0, sizeof *out);
    T* t = calloc(1, sizeof *t);
    if (!t) return NULL;
    // At least one word per instruction, and at most one inlined fetch.
    // collect() initializes each Inst before use. Avoid clearing MAX_INST on
    // every translation, especially for short shaders.
    size_t cap = in->code_dwords < MAX_INST ? in->code_dwords : MAX_INST;
    if (in->fetch) cap += in->fetch_dwords < MAX_INST - cap ? in->fetch_dwords : MAX_INST - cap;
    t->insts = malloc((cap ? cap : 1) * sizeof *t->insts);
    t->in = in;
    t->out = out;
    t->ps = in->stage == GCN_STAGE_PS;
    t->cs = in->stage == GCN_STAGE_CS;
    if (t->cs) {
        unsigned us = in->cs_pgm_rsrc2 ? ((in->cs_pgm_rsrc2 >> 1) & 0x1fu) : 16u;
        t->cs_user_sgprs = us > 16u ? 16u : us;
    } else {
        t->cs_user_sgprs = 16u;
    }
    t->no_subgroup = in->no_subgroup || getenv("D1_NO_SUBGROUP") != NULL;
    t->out_sec = &t->body;
    t->spv_opt = getenv("D1_NO_SPV_OPT") == NULL;
    t->crop.reuse = t->spv_opt && in->crop_uv && !getenv("D1_NO_CROP_REUSE");
    const char* no_ez = getenv("D1_NO_EARLYZ_OPT");
    t->earlyz_opt = t->spv_opt && !(no_ez && no_ez[0] && strcmp(no_ez, "0") != 0);
    t->struct_ext = t->spv_opt && getenv("D1_NO_STRUCT_EXT") == NULL;
    if (!t->insts || collect(t)) goto fail;
    if (t->ps && in->cascade_override && in->cascade) cascade_scan(t);
    out->emits_kill = (uint8_t)(t->ps && t->emit_kill);
    out->nblocks = (uint16_t)t->nblocks;

    // Inline sampler provenance also needs the flow proof when flattening is off.
    if (t->dispatch) {
        t->fi = malloc(sizeof *t->fi);
        if (!t->fi) goto fail;
        prescan_flow(t, t->fi);
    }
    const char* ifs = getenv("D1_SHADER_IFS");
    if (t->dispatch && !getenv("D1_NO_STRUCTURED_CFG") && !(ifs && !strcmp(ifs, "0"))) {
        int has_loops = 0;
        LoopCtx root_loop = {.hdr = -1, .exit0 = -1, .exit1 = -1};
        if (struct_check(t, 0, t->nblocks, t->nblocks, root_loop, 0, &has_loops)) {
            t->structured = 1;
            t->has_loops = has_loops;
        }
    }
    out->is_structured = (uint8_t)(!t->dispatch || t->structured);
    out->has_loops = (uint8_t)(t->cfg_has_loops || t->has_loops);

    Spv* m = &t->m;
    spv_init(m);
    t->t_void = spv_void(m);
    t->t_bool = spv_bool(m);
    t->t_u32 = spv_uint(m, 32);
    t->t_i32 = spv_int(m, 32);
    t->t_f32 = spv_float(m, 32);
    t->t_u64 = spv_uint(m, 64);
    t->t_v2f = spv_vec(m, t->t_f32, 2);
    t->t_v3f = spv_vec(m, t->t_f32, 3);
    t->t_v4f = spv_vec(m, t->t_f32, 4);
    t->t_v2u = spv_vec(m, t->t_u32, 2);
    t->t_v3u = spv_vec(m, t->t_u32, 3);
    t->t_v4u = spv_vec(m, t->t_u32, 4);
    t->t_v2i = spv_vec(m, t->t_i32, 2);
    t->t_v3i = spv_vec(m, t->t_i32, 3);
    t->t_v4i = spv_vec(m, t->t_i32, 4);
    t->t_pc_u32 = spv_ptr(m, SpvStorageFunction, t->t_u32);
    t->t_psb_u32 = spv_ptr(m, SpvStoragePhysicalStorageBuffer, t->t_u32);
    t->t_psb_v2u = spv_ptr(m, SpvStoragePhysicalStorageBuffer, t->t_v2u);
    t->t_psb_v4u = spv_ptr(m, SpvStoragePhysicalStorageBuffer, t->t_v4u);
    t->t_psb_u64 = spv_ptr(m, SpvStoragePhysicalStorageBuffer, t->t_u64);
    t->t_psb_v2f = spv_ptr(m, SpvStoragePhysicalStorageBuffer, t->t_v2f);
    t->t_psb_v4f = spv_ptr(m, SpvStoragePhysicalStorageBuffer, t->t_v4f);
    t->c0 = spv_const_u32(m, 0);
    t->c1 = spv_const_u32(m, 1);
    t->cf0 = spv_const_f32(m, 0.0f);
    t->cf1 = spv_const_f32(m, 1.0f);
    t->t_sampler = spv_id(m);
    SPV_OP(&m->globals, SpvOpTypeSampler, t->t_sampler);

    // push constants: { uint64 mem_offset; uint user_data[32]; uint64 vs_flat, ps_flat;
    //                   [uint32 crop_mask, cascade; uint64 crop_bda;] } (user data VS: 0..15, PS: 16..31)
    SpvId arr = spv_array(m, t->t_u32, 32);
    deco(t, arr, SpvDecorationArrayStride, 1, 4);
    SpvId pst = spv_id(m);
    if (in->crop_uv || out->cascade) {
        SPV_OP(&m->globals, SpvOpTypeStruct, pst, t->t_u64, arr, t->t_u64, t->t_u64, t->t_u32, t->t_u32, t->t_u64);
    } else {
        SPV_OP(&m->globals, SpvOpTypeStruct, pst, t->t_u64, arr, t->t_u64, t->t_u64);
    }
    deco(t, pst, SpvDecorationBlock, 0);
    SPV_OP(&m->decos, SpvOpMemberDecorate, pst, 0, SpvDecorationOffset, 0);
    SPV_OP(&m->decos, SpvOpMemberDecorate, pst, 1, SpvDecorationOffset, 8);
    SPV_OP(&m->decos, SpvOpMemberDecorate, pst, 2, SpvDecorationOffset, GCN_PUSH_VS_FLAT);
    SPV_OP(&m->decos, SpvOpMemberDecorate, pst, 3, SpvDecorationOffset, GCN_PUSH_PS_FLAT);
    if (in->crop_uv || out->cascade) {
        SPV_OP(&m->decos, SpvOpMemberDecorate, pst, 4, SpvDecorationOffset, GCN_PUSH_CROP_MASK);
        SPV_OP(&m->decos, SpvOpMemberDecorate, pst, 5, SpvDecorationOffset, GCN_PUSH_CROP_MASK + 4);
        SPV_OP(&m->decos, SpvOpMemberDecorate, pst, 6, SpvDecorationOffset, GCN_PUSH_CROP_BDA);
    }
    t->push_var = global_var(t, pst, SpvStoragePushConstant, 1);
    spv_name(m, t->push_var, "pc");

    // entry block: variables are collected in t->vars, code in t->body
    t->fn = spv_id(m);
    t->entry_label = spv_id(m);
    t->cur_blk = t->entry_label;
    if (t->dispatch && !t->structured) {
        t->pcvar = spv_id(m);
        SPV_OP(&t->vars, SpvOpVariable, t->t_pc_u32, t->pcvar, SpvStorageFunction, t->c0);
    }
    if (t->dispatch && (!t->structured || t->has_loops)) {
        t->itervar = spv_id(m);  // loop pass cap, so a mistranslated loop can't hang the GPU
        SPV_OP(&t->vars, SpvOpVariable, t->t_pc_u32, t->itervar, SpvStorageFunction, t->c0);
    }
    if (t->ps && t->emit_kill) reg_var(t, &t->exported, 0);

    // initial registers: user SGPRs from push constants.
    // With spv_opt, prologue loads for s[0..cs_user_sgprs-1] are deferred to t->prolog after
    // translate_body and emitted ONLY for bits in raw_user_mask that actually allocated an
    // OpVariable slot; exec_lo/exec_hi (s[126:127]) carry 0xffffffff initializers directly.
    for (unsigned i = 0; i < t->cs_user_sgprs; i++) {
        if (!t->spv_opt) {
            SpvId p = emit(t, SpvOpAccessChain, spv_ptr(m, SpvStoragePushConstant, t->t_u32), 3, t->push_var, ku(t, 1), ku(t, i + (t->ps ? 16 : 0)));
            st(t, sreg(t, i), emit(t, SpvOpLoad, t->t_u32, 1, p));
        }
        t->prov[i] = (Prov){PROV_USER, {.user = (int)i}, 0, 0};
    }
    if (!t->spv_opt) {
        st(t, sreg(t, 126), ku(t, 0xffffffff));
        st(t, sreg(t, 127), ku(t, 0xffffffff));
    }
    if (t->ps) {
        // VGPRs: barycentrics per enabled SPI_PS_INPUT_ENA bit (contents unused), then position
        uint32_t ena = in->ps_input_addr ? in->ps_input_addr : in->ps_input_ena;
        static const uint8_t cnt[16] = {2, 2, 2, 3, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1};
        unsigned v = 0;
        for (int b = 0; b < 8; b++) if (ena & (1u << b)) v += cnt[b];
        SpvId fc = 0;
        for (int b = 8; b < 12; b++) {
            if (!(ena & (1u << b))) continue;
            if (!fc) {
                t->in_fragcoord = global_var(t, t->t_v4f, SpvStorageInput, 1);
                deco(t, t->in_fragcoord, SpvDecorationBuiltIn, 1, SpvBuiltInFragCoord);
                fc = emit(t, SpvOpLoad, t->t_v4f, 1, t->in_fragcoord);
            }
            st(t, vreg(t, v++), U(t, emit(t, SpvOpCompositeExtract, t->t_f32, 2, fc, b - 8)));
        }
        if (ena & (1u << 12)) {
            t->in_frontface = global_var(t, t->t_bool, SpvStorageInput, 1);
            deco(t, t->in_frontface, SpvDecorationBuiltIn, 1, SpvBuiltInFrontFacing);
            SpvId ff = emit(t, SpvOpLoad, t->t_bool, 1, t->in_frontface);
            st(t, vreg(t, v++), b2u(t, ff));
        }
    } else if (t->cs) {
        // Compute built-ins per COMPUTE_PGM_RSRC2:
        //   bits 1..5: USER_SGPR, bit 7: TGID_X_EN, bit 8: TGID_Y_EN, bit 9: TGID_Z_EN,
        //   bit 10: TG_SIZE_EN, bits 11..12: TIDIG_COMP_CNT (0: x, 1: xy, 2/3: xyz).
        uint32_t r2 = in->cs_pgm_rsrc2;
        int tgid_x = r2 ? (int)((r2 >> 7) & 1u) : 1;
        int tgid_y = r2 ? (int)((r2 >> 8) & 1u) : 1;
        int tgid_z = r2 ? (int)((r2 >> 9) & 1u) : 1;
        int tg_size_en = r2 ? (int)((r2 >> 10) & 1u) : 0;
        unsigned tidig = r2 ? ((r2 >> 11) & 3u) : 2u;
        unsigned sg = t->cs_user_sgprs;
        if (tgid_x || tgid_y || tgid_z) {
            t->in_wgid = global_var(t, t->t_v3u, SpvStorageInput, 1);
            deco(t, t->in_wgid, SpvDecorationBuiltIn, 1, SpvBuiltInWorkgroupId);
            SpvId wg = emit(t, SpvOpLoad, t->t_v3u, 1, t->in_wgid);
            if (tgid_x) st(t, sreg(t, sg++), emit(t, SpvOpCompositeExtract, t->t_u32, 2, wg, 0));
            if (tgid_y) st(t, sreg(t, sg++), emit(t, SpvOpCompositeExtract, t->t_u32, 2, wg, 1));
            if (tgid_z) st(t, sreg(t, sg++), emit(t, SpvOpCompositeExtract, t->t_u32, 2, wg, 2));
        }
        if (tg_size_en) {
            uint32_t lx = in->cs_local_size[0] ? in->cs_local_size[0] : 1u;
            uint32_t ly = in->cs_local_size[1] ? in->cs_local_size[1] : 1u;
            uint32_t lz = in->cs_local_size[2] ? in->cs_local_size[2] : 1u;
            uint32_t waves = (lx * ly * lz + 63u) / 64u;
            st(t, sreg(t, sg++), ku(t, waves));
        }
        t->in_lid = global_var(t, t->t_v3u, SpvStorageInput, 1);
        deco(t, t->in_lid, SpvDecorationBuiltIn, 1, SpvBuiltInLocalInvocationId);
        SpvId lid = emit(t, SpvOpLoad, t->t_v3u, 1, t->in_lid);
        unsigned ntid = tidig + 1u;
        if (ntid > 3u) ntid = 3u;
        for (unsigned c = 0; c < ntid; c++)
            st(t, vreg(t, c), emit(t, SpvOpCompositeExtract, t->t_u32, 2, lid, c));
    } else {
        t->in_vertidx = global_var(t, t->t_i32, SpvStorageInput, 1);
        deco(t, t->in_vertidx, SpvDecorationBuiltIn, 1, SpvBuiltInVertexIndex);
        t->in_instidx = global_var(t, t->t_i32, SpvStorageInput, 1);
        deco(t, t->in_instidx, SpvDecorationBuiltIn, 1, SpvBuiltInInstanceIndex);
        st(t, vreg(t, 0), UI(t, emit(t, SpvOpLoad, t->t_i32, 1, t->in_vertidx)));
        st(t, vreg(t, 3), UI(t, emit(t, SpvOpLoad, t->t_i32, 1, t->in_instidx)));
    }

    return t;
fail:
    gcn_translate_discard(t);
    return NULL;
}

// Only do_smrd creates PROV_LOAD references. Include all MUBUF
// instructions conservatively, including those in an inlined fetch shader.
int gcn_translate_may_query_indirect(const GcnTranslation* t, int include_images) {
    int loaded = 0, resource = 0;
    for (int i = 0; i < t->ninst; i++) {
        const GcnInst* g = &t->insts[i].in;
        if (g->enc == GCN_SMRD && g->op < 8) loaded = 1;
        if (g->enc == GCN_MUBUF || (include_images && g->enc == GCN_MIMG)) resource = 1;
        if (loaded && resource) return 1;
    }
    return 0;
}

int gcn_translate_finish(GcnTranslation* t) {
    Spv* m = &t->m;
    SpvId fn = t->fn, entry_label = t->entry_label;
    GcnShaderOut* out = t->out;
    if (t->structured) {
        LoopCtx root_loop = {.hdr = -1, .exit0 = -1, .exit1 = -1};
        struct_emit(t, 0, t->nblocks, t->nblocks, 0, NULL, root_loop, 0);
    } else {
        SpvId header = 0, body = 0, cont = 0, done_label = 0, sw_merge = 0;
        if (t->dispatch) {
            header = spv_id(m); body = spv_id(m); cont = spv_id(m); done_label = spv_id(m); sw_merge = spv_id(m);
            t->merge_label = sw_merge;
            for (int b = 0; b < t->nblocks; b++) t->block_label[b] = spv_id(m);
            emitv(t, SpvOpBranch, 1, header);
            emitv(t, SpvOpLabel, 1, header);
            emitv(t, SpvOpLoopMerge, 3, done_label, cont, 0);
            emitv(t, SpvOpBranch, 1, body);
            emitv(t, SpvOpLabel, 1, body);
            SpvId pcv = ld(t, t->pcvar);
            emitv(t, SpvOpSelectionMerge, 2, sw_merge, 0);
            uint32_t w[2 + 2 * MAX_BLOCKS];
            int k = 0;
            w[k++] = pcv;
            w[k++] = sw_merge;  // default: done
            for (int b = 0; b < t->nblocks; b++) { w[k++] = b; w[k++] = t->block_label[b]; }
            spv_emit(&t->body, SpvOpSwitch, w, k);
        }
        translate_body_dispatch(t);
        if (t->dispatch) {
            emitv(t, SpvOpLabel, 1, sw_merge);
            emitv(t, SpvOpBranch, 1, cont);
            emitv(t, SpvOpLabel, 1, cont);
            SpvId it = emit(t, SpvOpIAdd, t->t_u32, 2, ld(t, t->itervar), ku(t, 1));
            st(t, t->itervar, it);
            SpvId fin = emit(t, SpvOpLogicalOr, t->t_bool, 2,
                             emit(t, SpvOpUGreaterThanEqual, t->t_bool, 2, ld(t, t->pcvar), ku(t, (uint32_t)t->nblocks)),
                             emit(t, SpvOpUGreaterThanEqual, t->t_bool, 2, it, ku(t, 1u << 16)));
            emitv(t, SpvOpBranchConditional, 3, fin, done_label, header);
            emitv(t, SpvOpLabel, 1, done_label);
        }
        emit_shader_return(t);
    }

    // Deferred entry prologue: emit push.user[i] loads ONLY for live user SGPRs actually used.
    if (t->spv_opt && out->raw_user_mask) {
        SpvWords* prev = t->out_sec;
        t->out_sec = &t->prolog;
        for (unsigned i = 0; i < t->cs_user_sgprs; i++) {
            if (!(out->raw_user_mask & (1u << i)) || !t->sgpr[i]) continue;
            SpvId p = emit(t, SpvOpAccessChain, spv_ptr(m, SpvStoragePushConstant, t->t_u32), 3,
                           t->push_var, ku(t, 1), ku(t, i + (t->ps ? 16 : 0)));
            st(t, t->sgpr[i], emit(t, SpvOpLoad, t->t_u32, 1, p));
        }
        t->out_sec = prev;
    }

    // vertex built-in output decorations
    if (t->out_pos) deco(t, t->out_pos, SpvDecorationBuiltIn, 1, SpvBuiltInPosition);
    if (t->out_ptsize) deco(t, t->out_ptsize, SpvDecorationBuiltIn, 1, SpvBuiltInPointSize);
    if (t->out_layer) deco(t, t->out_layer, SpvDecorationBuiltIn, 1, SpvBuiltInLayer);

    // header sections
    SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityShader);
    SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityInt64);
    SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityPhysicalStorageBufferAddresses);
    SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityImageGatherExtended);
    SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityImageQuery);
    if (t->use_1d) SPV_OP(&m->caps, SpvOpCapability, SpvCapabilitySampled1D);
    if (t->use_image_1d) SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityImage1D);
    if (t->use_storage_img_write) SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityStorageImageWriteWithoutFormat);
    if (t->use_clip) SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityClipDistance);
    if (t->use_layer) SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityShaderLayer);
    if (t->use_quad || t->use_ballot || t->use_shuffle)
        SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityGroupNonUniform);
    if (t->use_ballot) SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityGroupNonUniformBallot);
    if (t->use_shuffle) SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityGroupNonUniformShuffle);
    if (t->use_quad) SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityGroupNonUniformQuad);
    SPV_OP(&m->memmodel, SpvOpMemoryModel, 5348 /*PhysicalStorageBuffer64*/, 1 /*GLSL450*/);
    uint32_t exec_model = t->cs ? SpvExecutionModelGLCompute :
                          t->ps ? SpvExecutionModelFragment : SpvExecutionModelVertex;
    uint32_t pre[2] = {exec_model, fn};
    spv_string_op(&m->entries, SpvOpEntryPoint, pre, 2, "main", t->iface, t->niface);
    if (t->ps) {
        SPV_OP(&m->modes, SpvOpExecutionMode, fn, SpvExecutionModeOriginUpperLeft);
        if (out->writes_depth) SPV_OP(&m->modes, SpvOpExecutionMode, fn, SpvExecutionModeDepthReplacing);
    } else if (t->cs) {
        uint32_t lx = t->in->cs_local_size[0] ? t->in->cs_local_size[0] : 1u;
        uint32_t ly = t->in->cs_local_size[1] ? t->in->cs_local_size[1] : 1u;
        uint32_t lz = t->in->cs_local_size[2] ? t->in->cs_local_size[2] : 1u;
        SPV_OP(&m->modes, SpvOpExecutionMode, fn, SpvExecutionModeLocalSize, lx, ly, lz);
    }
    spv_name(m, fn, "main");

    // emit private helper functions before main (lazy: only if requested)
    emit_helper_funcs(t);

    // function: OpFunction, entry label, variables, prolog, body
    SpvWords* f = &m->funcs;
    SPV_OP(f, SpvOpFunction, t->t_void, fn, 0, spv_func_type0(m, t->t_void));
    SPV_OP(f, SpvOpLabel, entry_label);
    // append raw words
    if (t->vars.n + t->prolog.n + t->body.n > 0) {
        size_t need = f->n + t->vars.n + t->prolog.n + t->body.n + 1;
        if (need > f->cap) {
            f->cap = need;
            f->w = realloc(f->w, f->cap * 4);
        }
        if (t->vars.n) { memcpy(f->w + f->n, t->vars.w, t->vars.n * 4); f->n += t->vars.n; }
        if (t->prolog.n) { memcpy(f->w + f->n, t->prolog.w, t->prolog.n * 4); f->n += t->prolog.n; }
        if (t->body.n) { memcpy(f->w + f->n, t->body.w, t->body.n * 4); f->n += t->body.n; }
    }
    spv_emit0(f, SpvOpFunctionEnd);

    out->spirv = spv_finish(m, &out->spirv_words);
    gcn_translate_discard(t);
    return 0;
}

int gcn_translate(const GcnShaderIn* in, GcnShaderOut* out) {
    GcnTranslation* t = gcn_translate_begin(in, out);
    return t ? gcn_translate_finish(t) : -1;
}

void gcn_translate_free(GcnShaderOut* out) {
    free(out->spirv);
    out->spirv = NULL;
}
