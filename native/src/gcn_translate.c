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
// dispatcher (a loop around a switch on the block index), which handles any CFG structurally, or as nested ifs.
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

enum { PROV_NONE, PROV_USER, PROV_LOAD, PROV_CONST };  // CONST: value in dword
typedef struct { int kind; GcnRef ref; int dword; int flat; } Prov;  // flat: block dword + 1, or 0

// Where SGPRs are written and where branches go, by instruction index (see stable()).
struct Flow {
    uint16_t nw[128], w[128][32];
    uint8_t over[128];
    int nedge, edge_over;
    uint16_t e[256][2];
};

typedef struct {
    uint8_t exec_all_ones;  // 1 if exec is guaranteed to retain all covered lanes
    uint64_t ones_lo;       // bit r (0..63): s[r:r+1] guaranteed all-ones
    uint64_t ones_hi;       // bit r-64 (64..107): s[r:r+1] guaranteed all-ones
} ExecState;

enum { TERM_FALL, TERM_END, TERM_JUMP, TERM_CBRANCH };
typedef struct {
    int start, end;           // instruction indices [start, end)
    int term;                 // TERM_*
    int term_i;               // instruction index of branch/endpgm, or -1
    int succ[2], nsucc;       // block indices (0..nblocks-1), or nblocks for shader exit
    ExecState exec_state_in;  // forward dataflow lattice on entry
    uint8_t exec_vis;         // visited flag for EXEC dataflow meet
    uint8_t any_exp_in;       // 1 if every path to this block ran any PS exp (tgt<=9)
    uint8_t reach;            // reachable from block 0
} Block;

typedef struct {
    Spv m;
    SpvWords vars, body;
    SpvWords* out_sec;  // active emission section (&t->body, or &t->m.funcs for helpers)
    const GcnShaderIn* in;
    GcnShaderOut* out;
    int ps, cs;
    SpvId out_clip, out_cull, out_psize, lds_var;
    uint32_t lds_dwords;
    int use_storage_write;
    int earlyz_opt;           // 1 unless D1_NO_EARLYZ_OPT is set (and non-zero)
    // types
    SpvId t_void, t_bool, t_u32, t_i32, t_f32, t_u64, t_v2f, t_v3f, t_v4f, t_v2u, t_v4u, t_v4i, t_v2i,
        t_v3i, t_fptr_u32, t_psb_u32, t_psb_v2u, t_psb_v4u, t_psb_u64, t_pc_u32, t_pc_u64;
    SpvId c0, c1, cf0, cf1;
    SpvId fn_vbuf_load_fmt;     // lazy SPIR-V helper for dynamic_vbuf_fmt=1
    SpvId fn_load_u32;  // lazy private leaf helper for cold page-table fallback
    // registers
    SpvId sgpr[128], vgpr[256], scc, pcvar;
    Prov prov[128];
    uint8_t vgpr_cube[256];     // bit 0: v_cubeid_f32; bit 1: v_cubesc/tc/ma_f32 (local to basic block)
    struct Flow* fo;            // first pass: where each SGPR is written, and the branches
    const struct Flow* fi;      // second pass: that information (NULL: no check)
    int cur_i;                  // index of the instruction being translated
    int exec_dynamic;           // 1 if any reachable instruction may set exec != all-ones
    int may_discard;            // 1 if PS may discard pixels (requires SpvOpKill)
    int unexported_exit;        // 1 if PS has a reachable exit path that never ran any PS exp
    int emit_kill;              // 1 if PS tracks t->exported and emits SpvOpKill
    int cfg_incomplete;         // 1 if instruction cap or indirect/unhandled control flow prevents exact proof
    // SGPR spills: v_writelane/v_readlane with a constant lane act as extra scalar registers
    struct Lane { SpvId var; Prov prov; } *lanes[256];  // 64 lanes only for registers with spills
    // interface
    SpvId push_var, iface[96];
    int niface;
    SpvId in_attr[32], out_param[32], out_mrt[8], out_pos, out_depth, in_fragcoord, in_vertidx,
        in_instidx, in_frontface, in_sglane;
    int use_quad, use_1d, use_min_lod;
    SpvId exported;  // pixel shaders that may discard: did this lane export while active?
    int has_exp;
    SpvId img_var[GCN_MAX_RES], img_type[GCN_MAX_RES], smp_var[GCN_MAX_RES], t_sampler;
    // block structure
    Inst* insts;
    int ninst;
    Block* blk;
    int* block_of_pc;         // main program pc/4 -> block index (+1), 0 none
    size_t block_of_pc_len;
    int nblocks;
    SpvId merge_label;  // switch merge, when dispatching
    SpvId cur_blk;      // label ID of the basic block currently being emitted (for OpPhi predecessors)
    int ended;          // current block already set pc / terminated
    int dispatch;
    int nested;         // its branches are plain nested ifs: no dispatcher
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
static SpvId sreg(T* t, unsigned i) { return reg_var(t, &t->sgpr[i & 127], 0); }
static SpvId vreg(T* t, unsigned i) { return reg_var(t, &t->vgpr[i & 255], 0); }
static SpvId ld(T* t, SpvId var) { return emit(t, SpvOpLoad, t->t_u32, 1, var); }
static void st(T* t, SpvId var, SpvId v) { emitv(t, SpvOpStore, 2, var, v); }

static SpvId sget(T* t, unsigned i) { return ld(t, sreg(t, i)); }
static void sset(T* t, unsigned i, SpvId v) {
    if (i < 128) {
        t->prov[i].kind = PROV_NONE;
        struct Flow* f = t->fo;
        if (f && !(f->nw[i] && f->w[i][f->nw[i] - 1] == t->cur_i)) {
            if (f->nw[i] < 32) f->w[i][f->nw[i]++] = (uint16_t)t->cur_i;
            else f->over[i] = 1;
        }
    }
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

static SpvId lane_active(T* t) {
    if (!t->exec_dynamic) return spv_const_bool(&t->m, 1);
    return bit0(t, sget(t, 126));
}
static void vset(T* t, unsigned i, SpvId v) {
    SpvId var = vreg(t, i);
    if (t->exec_dynamic) v = sel(t, t->t_u32, lane_active(t), v, ld(t, var));
    st(t, var, v);
    t->vgpr_cube[i & 255] = 0;
}
// a lane-mask result (v_cmp, carry): this lane's bit, 0 when inactive
static void mask_set(T* t, unsigned sd, SpvId b) {
    if (t->exec_dynamic) b = emit(t, SpvOpLogicalAnd, t->t_bool, 2, b, lane_active(t));
    sset(t, sd, b2u(t, b));
    sset(t, sd + 1, t->c0);
}

static const float FCONST[8] = {0.5f, -0.5f, 1.0f, -1.0f, 2.0f, -2.0f, 4.0f, -4.0f};

// a 9-bit source operand as u32
static SpvId src(T* t, unsigned s, uint32_t lit) {
    if (s >= 256) return ld(t, vreg(t, s - 256));
    if (s <= 107 || s == 124 || s == 126 || s == 127) return sget(t, s);
    if (s == 128) return t->c0;
    if (s >= 129 && s <= 192) return ku(t, s - 128);
    if (s >= 193 && s <= 208) return ku(t, (uint32_t)-(int)(s - 192));
    if (s >= 240 && s <= 247) return U(t, kf(t, FCONST[s - 240]));
    if (s == 251) return b2u(t, emit(t, SpvOpLogicalNot, t->t_bool, 1, bit0(t, sget(t, 106))));
    if (s == 252) return b2u(t, emit(t, SpvOpLogicalNot, t->t_bool, 1, bit0(t, sget(t, 126))));
    if (s == 253) return scc_get(t);
    if (s == 255) return ku(t, lit);
    return t->c0;
}

static void unsupported(T* t, const char* name) {
    t->out->unsupported++;
    gcn_list_add(t->out->unsupported_list, sizeof t->out->unsupported_list, name ? name : "?");
}
// left out, but the rest of the shader is right: named in the log, the draw still runs
static void dropped(T* t, const char* name) { gcn_list_add(t->out->dropped_list, sizeof t->out->dropped_list, name); }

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
    SpvId idx = emit(t, SpvOpBitwiseAnd, t->t_u64, 2, emit(t, SpvOpShiftRightLogical, t->t_u64, 2, g, ku(t, GCN_MEM_PAGE_SHIFT)),
                     spv_const_u64(&t->m, GCN_MEM_PAGES - 1));
    SpvId ea = emit(t, SpvOpIAdd, t->t_u64, 2, push_mem_table(t), emit(t, SpvOpShiftLeftLogical, t->t_u64, 2, idx, ku(t, 3)));
    SpvId off = psb_load(t, ea, t->t_u64, t->t_psb_u64, 8);
    return emit(t, SpvOpIAdd, t->t_u64, 2, g, off);
}
// Single leaf SPIR-V helper for cold page-table fallback in direct-V# loads (emitted once
// per module before main; keeps a single 1-return-register helper for low SM register pressure).
static SpvId get_fn_load_u32(T* t) {
    if (!t->fn_load_u32) t->fn_load_u32 = spv_id(&t->m);
    return t->fn_load_u32;
}
static void emit_mem_load_u32(T* t) {
    if (!t->fn_load_u32) return;
    SpvWords* prev = t->out_sec;
    t->out_sec = &t->m.funcs;
    SpvId ft = spv_func_type1(&t->m, t->t_u32, t->t_u64);
    SPV_OP(t->out_sec, SpvOpFunction, t->t_u32, t->fn_load_u32, SpvFunctionControlNone, ft);
    SpvId g = emit(t, SpvOpFunctionParameter, t->t_u64, 0);
    emitv(t, SpvOpLabel, 1, spv_id(&t->m));
    SpvId v = psb_load(t, mem_xlate(t, g), t->t_u32, t->t_psb_u32, 4);
    emitv(t, SpvOpReturnValue, 1, v);
    spv_emit0(t->out_sec, SpvOpFunctionEnd);
    spv_name(&t->m, t->fn_load_u32, "mem_load_u32");
    t->out_sec = prev;
}
static SpvId mem_addr_add_u32(T* t, SpvId base, SpvId byte_off) {
    if (byte_off == t->c0) return base;
    return emit(t, SpvOpIAdd, t->t_u64, 2, base, emit(t, SpvOpUConvert, t->t_u64, 1, byte_off));
}
static SpvId mem_addr_add_const(T* t, SpvId base, uint32_t const_off) {
    if (!const_off) return base;
    return emit(t, SpvOpIAdd, t->t_u64, 2, base, spv_const_u64(&t->m, const_off));
}
static SpvId addr64(T* t, SpvId lo, SpvId hi) {
    SpvId l = emit(t, SpvOpUConvert, t->t_u64, 1, lo);
    SpvId h = emit(t, SpvOpUConvert, t->t_u64, 1, hi);
    h = emit(t, SpvOpShiftLeftLogical, t->t_u64, 2, h, spv_const_u32(&t->m, 32));
    return emit(t, SpvOpBitwiseOr, t->t_u64, 2, l, h);
}
// vbuf_load_fmt shifts the bytes of a small format into place itself, so it needs whole dwords. The fixed-format path
// doesn't: there an address is used as it is, or an 8/16-bit attribute would read its neighbour's bytes.
static SpvId dword_addr(T* t, SpvId a) {
    return t->in->dynamic_vbuf_fmt ? emit(t, SpvOpBitwiseAnd, t->t_u64, 2, a, spv_const_u64(&t->m, ~3ull)) : a;
}
static SpvId mem_load(T* t, SpvId a64, SpvId byte_off) {  // u32 at a64 + byte_off (u32)
    SpvId a = emit(t, SpvOpIAdd, t->t_u64, 2, a64, emit(t, SpvOpUConvert, t->t_u64, 1, byte_off));
    a = dword_addr(t, a);
    SpvId p = emit(t, SpvOpConvertUToPtr, t->t_psb_u32, 1, mem_xlate(t, a));
    return emit(t, SpvOpLoad, t->t_u32, 3, p, SpvMemoryAccessAligned, 4);
}
static SpvId load4(T* t, SpvId p) {  // the u32 at device address p
    return emit(t, SpvOpLoad, t->t_u32, 3, emit(t, SpvOpConvertUToPtr, t->t_psb_u32, 1, p), SpvMemoryAccessAligned, 4);
}
static int one_lookup(void) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("D1_LOADS_ONE_LOOKUP"); on = !e || strcmp(e, "0"); }
    return on;
}
// n u32s in a row from a64 + byte_off (n <= 16, a page is 16 KiB). Nearly all such runs are on one page: the page
// table is read once and the words follow each other. A run that crosses into the next page reads it for the first
// and the last word, and picks one per word.
static void mem_loads(T* t, SpvId a64, SpvId byte_off, int n, SpvId* out) {
    if (n == 1) { out[0] = mem_load(t, a64, byte_off); return; }
    SpvId a = emit(t, SpvOpIAdd, t->t_u64, 2, a64, emit(t, SpvOpUConvert, t->t_u64, 1, byte_off));
    a = dword_addr(t, a);
    SpvId first = mem_xlate(t, a);
    SpvId in_page = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, emit(t, SpvOpUConvert, t->t_u32, 1, a), ku(t, (1u << GCN_MEM_PAGE_SHIFT) - 4));
    SpvId fast = 0, slow = 0, merge = 0, one[16], two[16];
    if (one_lookup()) {
        fast = spv_id(&t->m); slow = spv_id(&t->m); merge = spv_id(&t->m);
        SpvId crosses = emit(t, SpvOpUGreaterThan, t->t_bool, 2, in_page, ku(t, (1u << GCN_MEM_PAGE_SHIFT) - 4 * n));
        emitv(t, SpvOpSelectionMerge, 2, merge, 0);
        emitv(t, SpvOpBranchConditional, 3, crosses, slow, fast);
        emitv(t, SpvOpLabel, 1, fast);
        for (int i = 0; i < n; i++) one[i] = load4(t, i ? emit(t, SpvOpIAdd, t->t_u64, 2, first, spv_const_u64(&t->m, 4 * i)) : first);
        emitv(t, SpvOpBranch, 1, merge);
        emitv(t, SpvOpLabel, 1, slow);
    }
    SpvId last = mem_xlate(t, emit(t, SpvOpIAdd, t->t_u64, 2, a, spv_const_u64(&t->m, 4 * (n - 1))));
    SpvId back = emit(t, SpvOpISub, t->t_u64, 2, last, spv_const_u64(&t->m, 4 * (n - 1)));  // where the last page's run would start
    for (int i = 0; i < n; i++) {
        SpvId same = emit(t, SpvOpULessThan, t->t_bool, 2, in_page, ku(t, (1u << GCN_MEM_PAGE_SHIFT) - 4 * i));
        SpvId p = i ? sel(t, t->t_u64, same, first, back) : first;
        if (i) p = emit(t, SpvOpIAdd, t->t_u64, 2, p, spv_const_u64(&t->m, 4 * i));
        two[i] = load4(t, p);
    }
    if (!merge) { memcpy(out, two, n * sizeof *out); return; }
    emitv(t, SpvOpBranch, 1, merge);
    emitv(t, SpvOpLabel, 1, merge);
    for (int i = 0; i < n; i++) out[i] = emit(t, SpvOpPhi, t->t_u32, 4, one[i], fast, two[i], slow);
}
// Decode V# base address (w0, w1). When direct_vsharp=1, bit 47 (w1 & 0x8000) is a wavefront-uniform
// SGPR flag indicating that bits 46:0 already hold a direct Vulkan buffer device address.
// What a direct V# declares, for the bounds of its loads (the page table path needs none). is_direct 0: translated
// without the switch.
typedef struct { SpvId is_direct, records, stride, size; } VSharp;
// s: the V#'s first SGPR
static void vsharp_decode(T* t, unsigned s, SpvId w0, SpvId w1, SpvId* out_base, VSharp* v) {
    memset(v, 0, sizeof *v);
    if (!t->in->direct_vsharp) {
        *out_base = addr64(t, w0, emit(t, SpvOpBitwiseAnd, t->t_u32, 2, w1, ku(t, 0xffff)));
        return;
    }
    SpvId hi = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, w1, ku(t, 0x7fff));
    SpvId flag = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, w1, ku(t, 0x8000));
    *out_base = addr64(t, w0, hi);
    v->is_direct = emit(t, SpvOpINotEqual, t->t_bool, 2, flag, t->c0);
    v->stride = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, w1, ku(t, 16), ku(t, 14));
    v->records = sget(t, s + 2);
    SpvId elem = sel(t, t->t_u32, emit(t, SpvOpIEqual, t->t_bool, 2, v->stride, t->c0), ku(t, 1), v->stride);
    v->size = emit(t, SpvOpIMul, t->t_u32, 2, v->records, elem);  // encode_direct keeps size + 16 below 4 GB
}
// n dwords at byte_off. For a direct V#, nothing but the bounds here keeps the load inside the shared map. They follow
// the hardware's rule as we understand it (not proven against it): a fetch from an indexed buffer (stride > 0; index is
// given) is zeros when index >= num_records, and the last record may be read past its stride, up to the 16 bytes
// encode_direct keeps mapped; with stride 0, and for s_buffer_load (index 0), each dword past the declared size is zero.
static void mem_loads_vsharp(T* t, SpvId base, const VSharp* v, SpvId index, SpvId byte_off,
                             int has_const_off, uint32_t const_off, int n, SpvId* out) {
    if (!v->is_direct) { mem_loads(t, base, byte_off, n, out); return; }
    // Chunk into v4u/v2u/u32 so the in-bounds direct fast path issues coalesced vector loads
    // (LDG.E.128/64), l_tbl calls the single leaf mem_load_u32 helper (lowest SM register
    // pressure), and l_merge needs only 1 Phi per vector chunk.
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
    SpvId bo = has_const_off ? ku(t, const_off) : byte_off;
    SpvId g;
    if (has_const_off && (const_off & 3u) == 0) {
        g = emit(t, SpvOpBitwiseAnd, t->t_u64, 2, base, spv_const_u64(&t->m, ~3ull));
        g = mem_addr_add_const(t, g, const_off);
    } else {
        SpvId raw = has_const_off ? mem_addr_add_const(t, base, const_off) : mem_addr_add_u32(t, base, byte_off);
        g = emit(t, SpvOpBitwiseAnd, t->t_u64, 2, raw, spv_const_u64(&t->m, ~3ull));
    }
    SpvId l_dir = spv_id(&t->m), l_tbl = spv_id(&t->m), l_merge = spv_id(&t->m);
    emitv(t, SpvOpSelectionMerge, 2, l_merge, 0);
    emitv(t, SpvOpBranchConditional, 3, v->is_direct, l_dir, l_tbl);
    emitv(t, SpvOpLabel, 1, l_dir);
    SpvId indexed = 0, record = 0;
    if (index) {
        indexed = emit(t, SpvOpINotEqual, t->t_bool, 2, v->stride, t->c0);
        SpvId last = (n <= 4)
                         ? (n == 4 ? v->size : emit(t, SpvOpIAdd, t->t_u32, 2, v->size, ku(t, 16u - 4u * (uint32_t)n)))
                         : emit(t, SpvOpISub, t->t_u32, 2, emit(t, SpvOpIAdd, t->t_u32, 2, v->size, ku(t, 16)),
                                ku(t, 4u * (uint32_t)n));
        record = emit(t, SpvOpLogicalAnd, t->t_bool, 2,
                      emit(t, SpvOpULessThan, t->t_bool, 2, index, v->records),
                      emit(t, SpvOpULessThanEqual, t->t_bool, 2, bo, last));
    }
    SpvId dv[6];
    SpvId dir_end;
    if (n == 1) {
        SpvId in = emit(t, SpvOpULessThan, t->t_bool, 2, bo, v->size);
        if (index) in = sel(t, t->t_bool, indexed, record, in);
        SpvId a;
        if (has_const_off && const_off == 0) {
            a = g;
        } else {
            SpvId safe_off = sel(t, t->t_u32, in, bo, t->c0);
            a = emit(t, SpvOpBitwiseAnd, t->t_u64, 2, mem_addr_add_u32(t, base, safe_off), spv_const_u64(&t->m, ~3ull));
        }
        dv[0] = sel(t, t->t_u32, in, psb_load(t, a, t->t_u32, t->t_psb_u32, 4), t->c0);
        dir_end = l_dir;
    } else {
        SpvId starts = 0, left = 0, unidx_all;
        if (has_const_off) {
            uint64_t need = (uint64_t)const_off + 4ull * (uint64_t)(n - 1);
            unidx_all = need <= 0xffffffffull
                            ? emit(t, SpvOpULessThan, t->t_bool, 2, ku(t, (uint32_t)need), v->size)
                            : spv_const_bool(&t->m, 0);
        } else {
            starts = emit(t, SpvOpULessThan, t->t_bool, 2, bo, v->size);
            left = emit(t, SpvOpISub, t->t_u32, 2, v->size, bo);
            unidx_all = emit(t, SpvOpLogicalAnd, t->t_bool, 2, starts,
                             emit(t, SpvOpULessThan, t->t_bool, 2, ku(t, 4u * (uint32_t)(n - 1)), left));
        }
        SpvId all_in = index ? sel(t, t->t_bool, indexed, record, unidx_all) : unidx_all;
        SpvId l_dir_fast = spv_id(&t->m), l_dir_oob = spv_id(&t->m), l_dir_merge = spv_id(&t->m);
        emitv(t, SpvOpSelectionMerge, 2, l_dir_merge, 0);
        emitv(t, SpvOpBranchConditional, 3, all_in, l_dir_fast, l_dir_oob);

        emitv(t, SpvOpLabel, 1, l_dir_fast);
        SpvId df[6];
        for (int c = 0; c < nch; c++) {
            SpvId a = ch_off[c] ? emit(t, SpvOpIAdd, t->t_u64, 2, g, spv_const_u64(&t->m, (uint64_t)ch_off[c])) : g;
            SpvId pt = (ch_w[c] == 4) ? t->t_psb_v4u : (ch_w[c] == 2) ? t->t_psb_v2u : t->t_psb_u32;
            df[c] = psb_load(t, a, ch_t[c], pt, 4);
        }
        emitv(t, SpvOpBranch, 1, l_dir_merge);

        emitv(t, SpvOpLabel, 1, l_dir_oob);
        if (has_const_off) {
            starts = emit(t, SpvOpULessThan, t->t_bool, 2, bo, v->size);
            left = emit(t, SpvOpISub, t->t_u32, 2, v->size, bo);
        }
        SpvId oob_s[16];
        for (int i = 0; i < n; i++) {
            SpvId in = i ? emit(t, SpvOpLogicalAnd, t->t_bool, 2, starts,
                                emit(t, SpvOpULessThan, t->t_bool, 2, ku(t, 4u * (uint32_t)i), left))
                         : starts;
            if (index) in = sel(t, t->t_bool, indexed, record, in);
            // a dword that is out reads the buffer's first one, which is mapped, and drops it
            SpvId elem_off = i ? emit(t, SpvOpIAdd, t->t_u32, 2, bo, ku(t, 4u * (uint32_t)i)) : bo;
            SpvId safe_off = sel(t, t->t_u32, in, elem_off, t->c0);
            SpvId a = emit(t, SpvOpBitwiseAnd, t->t_u64, 2, mem_addr_add_u32(t, base, safe_off), spv_const_u64(&t->m, ~3ull));
            oob_s[i] = sel(t, t->t_u32, in, psb_load(t, a, t->t_u32, t->t_psb_u32, 4), t->c0);
        }
        SpvId doob[6];
        for (int c = 0, di = 0; c < nch; di += ch_w[c++]) {
            if (ch_w[c] == 1) doob[c] = oob_s[di];
            else if (ch_w[c] == 2) doob[c] = emit(t, SpvOpCompositeConstruct, t->t_v2u, 2, oob_s[di], oob_s[di + 1]);
            else doob[c] = emit(t, SpvOpCompositeConstruct, t->t_v4u, 4, oob_s[di], oob_s[di + 1], oob_s[di + 2], oob_s[di + 3]);
        }
        emitv(t, SpvOpBranch, 1, l_dir_merge);

        emitv(t, SpvOpLabel, 1, l_dir_merge);
        for (int c = 0; c < nch; c++)
            dv[c] = emit(t, SpvOpPhi, ch_t[c], 4, df[c], l_dir_fast, doob[c], l_dir_oob);
        dir_end = l_dir_merge;
    }
    emitv(t, SpvOpBranch, 1, l_merge);
    emitv(t, SpvOpLabel, 1, l_tbl);
    // Cold fallback when a V# is not direct-BDA: call the single leaf mem_load_u32 helper so the
    // shader keeps one 1-return-register helper (lowest SM register pressure).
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
        mv[c] = emit(t, SpvOpPhi, ch_t[c], 4, dv[c], dir_end, tv[c], l_tbl);
    int out_i = 0;
    for (int c = 0; c < nch; c++) {
        if (ch_w[c] == 1) out[out_i++] = mv[c];
        else {
            for (int k = 0; k < ch_w[c]; k++)
                out[out_i++] = emit(t, SpvOpCompositeExtract, t->t_u32, 2, mv[c], (uint32_t)k);
        }
    }
}

static SpvId get_fn_vbuf_load_fmt(T* t) {
    if (!t->fn_vbuf_load_fmt) t->fn_vbuf_load_fmt = spv_id(&t->m);
    return t->fn_vbuf_load_fmt;
}
static SpvId emit_phi_n(T* t, SpvId type, const SpvId* vals, const SpvId* blks, int n) {
    uint32_t w[2 + 2 * 16];
    SpvId id = spv_id(&t->m);
    w[0] = type;
    w[1] = id;
    for (int i = 0; i < n; i++) {
        w[2 + 2 * i] = vals[i];
        w[3 + 2 * i] = blks[i];
    }
    spv_emit(t->out_sec, SpvOpPhi, w, 2 + 2 * n);
    return id;
}
static SpvId v4f_const(T* t, float a, float b, float c, float d) {
    SpvId p[4] = {kf(t, a), kf(t, b), kf(t, c), kf(t, d)};
    return spv_const_composite(&t->m, t->t_v4f, p, 4);
}
// Shared SPIR-V helper for dynamic_vbuf_fmt=1: decodes V# word 3 (dfmt, nfmt, dsel[0..3]) at
// runtime while reusing mem_loads_vsharp for direct BDA / page-table & bounds parity.
// Signature: v4u vbuf_load_fmt(v4u rsrc, u32 byte_off, u32 index, u32 meta)
//   meta = ncomp (1..4) | (idxen << 4)
static void emit_helper_vbuf_load_fmt(T* t) {
    SpvWords* prev_sec = t->out_sec;
    SpvId prev_blk = t->cur_blk;
    t->out_sec = &t->m.funcs;

    SpvId ft = spv_type(&t->m, SpvOpTypeFunction,
                        (uint32_t[]){t->t_v4u, t->t_v4u, t->t_u32, t->t_u32, t->t_u32}, 5);
    SPV_OP(t->out_sec, SpvOpFunction, t->t_v4u, t->fn_vbuf_load_fmt, 0, ft);
    SpvId p_rsrc = emit(t, SpvOpFunctionParameter, t->t_v4u, 0);
    SpvId p_off  = emit(t, SpvOpFunctionParameter, t->t_u32, 0);
    SpvId p_idx  = emit(t, SpvOpFunctionParameter, t->t_u32, 0);
    SpvId p_meta = emit(t, SpvOpFunctionParameter, t->t_u32, 0);

    SpvId l_entry = spv_id(&t->m);
    emitv(t, SpvOpLabel, 1, l_entry);

    SpvId w0 = emit(t, SpvOpCompositeExtract, t->t_u32, 2, p_rsrc, 0);
    SpvId w1 = emit(t, SpvOpCompositeExtract, t->t_u32, 2, p_rsrc, 1);
    SpvId w2 = emit(t, SpvOpCompositeExtract, t->t_u32, 2, p_rsrc, 2);
    SpvId w3 = emit(t, SpvOpCompositeExtract, t->t_u32, 2, p_rsrc, 3);
    SpvId ncomp = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, p_meta, ku(t, 0xf));
    SpvId has_idx = emit(t, SpvOpINotEqual, t->t_bool, 2,
                         emit(t, SpvOpBitwiseAnd, t->t_u32, 2, p_meta, ku(t, 16)), t->c0);
    SpvId dfmt = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, w3, ku(t, 15), ku(t, 4));
    SpvId nfmt = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, w3, ku(t, 12), ku(t, 3));
    // dfmt in {0, 6, 7, 15}: raw dword fallback matching static do_mubuf
    SpvId raw_bit = emit(t, SpvOpBitwiseAnd, t->t_u32, 2,
                         emit(t, SpvOpShiftRightLogical, t->t_u32, 2, ku(t, 0x80C1u), dfmt), t->c1);
    SpvId is_raw = emit(t, SpvOpINotEqual, t->t_bool, 2, raw_bit, t->c0);

    // Decode V# address & direct-BDA bounds identically to vsharp_decode().
    // When !has_idx, zero v.stride so mem_loads_vsharp uses the unindexed bounds check.
    SpvId base;
    VSharp v = {0};
    SpvId real_stride = 0;
    if (!t->in->direct_vsharp) {
        base = addr64(t, w0, emit(t, SpvOpBitwiseAnd, t->t_u32, 2, w1, ku(t, 0xffff)));
        if (t->cs) real_stride = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, w1, ku(t, 16), ku(t, 14));
    } else {
        SpvId hi = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, w1, ku(t, 0x7fff));
        SpvId flag = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, w1, ku(t, 0x8000));
        base = addr64(t, w0, hi);
        v.is_direct = emit(t, SpvOpINotEqual, t->t_bool, 2, flag, t->c0);
        real_stride = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, w1, ku(t, 16), ku(t, 14));
        v.records = w2;
        SpvId elem = sel(t, t->t_u32, emit(t, SpvOpIEqual, t->t_bool, 2, real_stride, t->c0), t->c1, real_stride);
        v.size = emit(t, SpvOpIMul, t->t_u32, 2, v.records, elem);
        v.stride = sel(t, t->t_u32, has_idx, real_stride, t->c0);
    }

    // Compute CS V# bounds check identically to static do_mubuf when stage == CS.
    SpvId cs_inside = 0;
    if (t->cs) {
        SpvId n64 = emit(t, SpvOpUConvert, t->t_u64, 1, w2);
        SpvId s64 = emit(t, SpvOpUConvert, t->t_u64, 1, real_stride);
        SpvId bound = sel(t, t->t_u64, emit(t, SpvOpIEqual, t->t_bool, 2, real_stride, t->c0), n64,
                          emit(t, SpvOpIMul, t->t_u64, 2, n64, s64));
        SpvId d_inv = emit(t, SpvOpLogicalOr, t->t_bool, 2,
                           emit(t, SpvOpIEqual, t->t_bool, 2, dfmt, t->c0),
                           emit(t, SpvOpIEqual, t->t_bool, 2, dfmt, ku(t, 15)));
        SpvId sz_fmt = sel(t, t->t_u32, emit(t, SpvOpIEqual, t->t_bool, 2, dfmt, t->c1), t->c1,
                       sel(t, t->t_u32, emit(t, SpvOpULessThanEqual, t->t_bool, 2, dfmt, ku(t, 3)), ku(t, 2),
                       sel(t, t->t_u32, emit(t, SpvOpULessThanEqual, t->t_bool, 2, dfmt, ku(t, 10)), ku(t, 4),
                       sel(t, t->t_u32, emit(t, SpvOpULessThanEqual, t->t_bool, 2, dfmt, ku(t, 12)), ku(t, 8),
                       sel(t, t->t_u32, emit(t, SpvOpIEqual, t->t_bool, 2, dfmt, ku(t, 13)), ku(t, 12), ku(t, 16))))));
        SpvId sz = sel(t, t->t_u32, d_inv, emit(t, SpvOpShiftLeftLogical, t->t_u32, 2, ncomp, ku(t, 2)), sz_fmt);
        SpvId end = emit(t, SpvOpIAdd, t->t_u64, 2,
                         emit(t, SpvOpUConvert, t->t_u64, 1, p_off),
                         emit(t, SpvOpUConvert, t->t_u64, 1, sz));
        cs_inside = emit(t, SpvOpULessThanEqual, t->t_bool, 2, end, bound);
    }

    // 2-bit-per-dfmt LUTs for (nwords - 1) and (have - 1).
    uint32_t nwords_lut = (1u << 22) | (1u << 24) | (2u << 26) | (3u << 28);
    uint32_t have_lut = (1u << 6) | (1u << 10) | (3u << 16) | (3u << 18) |
                        (3u << 20) | (1u << 22) | (3u << 24) | (2u << 26) | (3u << 28);
    SpvId d2 = emit(t, SpvOpShiftLeftLogical, t->t_u32, 2, dfmt, t->c1);
    SpvId nw_fmt = emit(t, SpvOpIAdd, t->t_u32, 2,
                        emit(t, SpvOpBitwiseAnd, t->t_u32, 2,
                             emit(t, SpvOpShiftRightLogical, t->t_u32, 2, ku(t, nwords_lut), d2), ku(t, 3)),
                        t->c1);
    SpvId nwords = sel(t, t->t_u32, is_raw, ncomp, nw_fmt);
    SpvId have_fmt = emit(t, SpvOpIAdd, t->t_u32, 2,
                          emit(t, SpvOpBitwiseAnd, t->t_u32, 2,
                               emit(t, SpvOpShiftRightLogical, t->t_u32, 2, ku(t, have_lut), d2), ku(t, 3)),
                          t->c1);
    SpvId have = sel(t, t->t_u32, is_raw, ncomp, have_fmt);

    // Stage 1: load 1..4 dwords via mem_loads_vsharp (sub-dword alignment handled in case 1).
    SpvId l_nw[4], l_nw_merge = spv_id(&t->m);
    for (int k = 0; k < 4; k++) l_nw[k] = spv_id(&t->m);
    emitv(t, SpvOpSelectionMerge, 2, l_nw_merge, 0);
    uint32_t sw_nw[8] = {nwords, l_nw[0], 2, l_nw[1], 3, l_nw[2], 4, l_nw[3]};
    spv_emit(t->out_sec, SpvOpSwitch, sw_nw, 8);

    SpvId nw_val[4], nw_end[4];
    for (int k = 0; k < 4; k++) {
        emitv(t, SpvOpLabel, 1, l_nw[k]);
        SpvId rw[4] = {t->c0, t->c0, t->c0, t->c0};
        mem_loads_vsharp(t, base, &v, p_idx, p_off, 0, 0, k + 1, rw);
        if (k == 0) {
            // Sub-dword formats (dfmt 1=8, 2=16, 3=8_8) shift down by ((base+off)&3)*8, with
            // 16-bit boundary straddle load at off+1 when (raw & 3) == 3.
            SpvId sub_bit = emit(t, SpvOpBitwiseAnd, t->t_u32, 2,
                                 emit(t, SpvOpShiftRightLogical, t->t_u32, 2, ku(t, 0x000Eu), dfmt), t->c1);
            SpvId is_sub = emit(t, SpvOpINotEqual, t->t_bool, 2, sub_bit, t->c0);
            SpvId l_sub = spv_id(&t->m), l_nosub = spv_id(&t->m), l_sub_m = spv_id(&t->m);
            emitv(t, SpvOpSelectionMerge, 2, l_sub_m, 0);
            emitv(t, SpvOpBranchConditional, 3, is_sub, l_sub, l_nosub);

            emitv(t, SpvOpLabel, 1, l_sub);
            SpvId raw = emit(t, SpvOpIAdd, t->t_u64, 2, base, emit(t, SpvOpUConvert, t->t_u64, 1, p_off));
            SpvId rem = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, emit(t, SpvOpUConvert, t->t_u32, 1, raw), ku(t, 3));
            SpvId sh = emit(t, SpvOpShiftLeftLogical, t->t_u32, 2, rem, ku(t, 3));
            SpvId is_16b = emit(t, SpvOpINotEqual, t->t_bool, 2, dfmt, t->c1);
            SpvId straddle = emit(t, SpvOpLogicalAnd, t->t_bool, 2, is_16b,
                                  emit(t, SpvOpIEqual, t->t_bool, 2, rem, ku(t, 3)));
            SpvId l_str = spv_id(&t->m), l_ok = spv_id(&t->m), l_sm = spv_id(&t->m);
            emitv(t, SpvOpSelectionMerge, 2, l_sm, 0);
            emitv(t, SpvOpBranchConditional, 3, straddle, l_str, l_ok);

            emitv(t, SpvOpLabel, 1, l_str);
            SpvId rw1;
            SpvId off1 = emit(t, SpvOpIAdd, t->t_u32, 2, p_off, t->c1);
            mem_loads_vsharp(t, base, &v, p_idx, off1, 0, 0, 1, &rw1);
            SpvId lo8 = emit(t, SpvOpShiftRightLogical, t->t_u32, 2, rw[0], ku(t, 24));
            SpvId hi8 = emit(t, SpvOpShiftLeftLogical, t->t_u32, 2, rw1, ku(t, 8));
            SpvId w_str = emit(t, SpvOpBitwiseOr, t->t_u32, 2, lo8, hi8);
            SpvId str_end = t->cur_blk;
            emitv(t, SpvOpBranch, 1, l_sm);

            emitv(t, SpvOpLabel, 1, l_ok);
            SpvId w_ok = emit(t, SpvOpShiftRightLogical, t->t_u32, 2, rw[0], sh);
            emitv(t, SpvOpBranch, 1, l_sm);

            emitv(t, SpvOpLabel, 1, l_sm);
            SpvId w_sub = emit(t, SpvOpPhi, t->t_u32, 4, w_str, str_end, w_ok, l_ok);
            emitv(t, SpvOpBranch, 1, l_sub_m);

            emitv(t, SpvOpLabel, 1, l_nosub);
            emitv(t, SpvOpBranch, 1, l_sub_m);

            emitv(t, SpvOpLabel, 1, l_sub_m);
            rw[0] = emit(t, SpvOpPhi, t->t_u32, 4, w_sub, l_sm, rw[0], l_nosub);
        }
        nw_val[k] = emit(t, SpvOpCompositeConstruct, t->t_v4u, 4, rw[0], rw[1], rw[2], rw[3]);
        nw_end[k] = t->cur_blk;
        emitv(t, SpvOpBranch, 1, l_nw_merge);
    }

    emitv(t, SpvOpLabel, 1, l_nw_merge);
    SpvId loaded = emit_phi_n(t, t->t_v4u, nw_val, nw_end, 4);
    SpvId lw0 = emit(t, SpvOpCompositeExtract, t->t_u32, 2, loaded, 0);
    SpvId lw1 = emit(t, SpvOpCompositeExtract, t->t_u32, 2, loaded, 1);

    // Stage 2: unpack bitfields by dfmt into (raw_u, raw_s, inv_u, inv_s).
    SpvId l_df8 = spv_id(&t->m), l_df16 = spv_id(&t->m), l_df10_2 = spv_id(&t->m),
          l_df2_10 = spv_id(&t->m), l_df32 = spv_id(&t->m), l_df_merge = spv_id(&t->m);
    emitv(t, SpvOpSelectionMerge, 2, l_df_merge, 0);
    uint32_t sw_df[18] = {
        dfmt, l_df32,
        1, l_df8, 3, l_df8, 10, l_df8,
        2, l_df16, 5, l_df16, 12, l_df16,
        8, l_df10_2,
        9, l_df2_10,
    };
    spv_emit(t->out_sec, SpvOpSwitch, sw_df, 18);

    SpvId df_ru[5], df_rs[5], df_iu[5], df_is[5], df_blk[5] = {l_df8, l_df16, l_df10_2, l_df2_10, l_df32};

    // Case 0: 8-bit formats (dfmt 1, 3, 10)
    emitv(t, SpvOpLabel, 1, l_df8);
    {
        SpvId iw0 = I(t, lw0), u[4], s[4];
        for (uint32_t c = 0; c < 4; c++) {
            u[c] = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, lw0, ku(t, c * 8), ku(t, 8));
            s[c] = emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, iw0, ku(t, c * 8), ku(t, 8));
        }
        df_ru[0] = emit(t, SpvOpCompositeConstruct, t->t_v4u, 4, u[0], u[1], u[2], u[3]);
        df_rs[0] = emit(t, SpvOpCompositeConstruct, t->t_v4i, 4, s[0], s[1], s[2], s[3]);
        df_iu[0] = v4f_const(t, 1.0f / 255.0f, 1.0f / 255.0f, 1.0f / 255.0f, 1.0f / 255.0f);
        df_is[0] = v4f_const(t, 1.0f / 127.0f, 1.0f / 127.0f, 1.0f / 127.0f, 1.0f / 127.0f);
    }
    emitv(t, SpvOpBranch, 1, l_df_merge);

    // Case 1: 16-bit formats (dfmt 2, 5, 12)
    emitv(t, SpvOpLabel, 1, l_df16);
    {
        SpvId iw0 = I(t, lw0), iw1 = I(t, lw1);
        SpvId u0 = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, lw0, ku(t, 0), ku(t, 16));
        SpvId u1 = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, lw0, ku(t, 16), ku(t, 16));
        SpvId u2 = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, lw1, ku(t, 0), ku(t, 16));
        SpvId u3 = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, lw1, ku(t, 16), ku(t, 16));
        SpvId s0 = emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, iw0, ku(t, 0), ku(t, 16));
        SpvId s1 = emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, iw0, ku(t, 16), ku(t, 16));
        SpvId s2 = emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, iw1, ku(t, 0), ku(t, 16));
        SpvId s3 = emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, iw1, ku(t, 16), ku(t, 16));
        df_ru[1] = emit(t, SpvOpCompositeConstruct, t->t_v4u, 4, u0, u1, u2, u3);
        df_rs[1] = emit(t, SpvOpCompositeConstruct, t->t_v4i, 4, s0, s1, s2, s3);
        df_iu[1] = v4f_const(t, 1.0f / 65535.0f, 1.0f / 65535.0f, 1.0f / 65535.0f, 1.0f / 65535.0f);
        df_is[1] = v4f_const(t, 1.0f / 32767.0f, 1.0f / 32767.0f, 1.0f / 32767.0f, 1.0f / 32767.0f);
    }
    emitv(t, SpvOpBranch, 1, l_df_merge);

    // Case 2: 10_10_10_2 (dfmt 8)
    emitv(t, SpvOpLabel, 1, l_df10_2);
    {
        static const uint32_t bo[4] = {0, 10, 20, 30}, bw[4] = {10, 10, 10, 2};
        SpvId iw0 = I(t, lw0), u[4], s[4];
        for (int c = 0; c < 4; c++) {
            u[c] = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, lw0, ku(t, bo[c]), ku(t, bw[c]));
            s[c] = emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, iw0, ku(t, bo[c]), ku(t, bw[c]));
        }
        df_ru[2] = emit(t, SpvOpCompositeConstruct, t->t_v4u, 4, u[0], u[1], u[2], u[3]);
        df_rs[2] = emit(t, SpvOpCompositeConstruct, t->t_v4i, 4, s[0], s[1], s[2], s[3]);
        df_iu[2] = v4f_const(t, 1.0f / 1023.0f, 1.0f / 1023.0f, 1.0f / 1023.0f, 1.0f / 3.0f);
        df_is[2] = v4f_const(t, 1.0f / 511.0f, 1.0f / 511.0f, 1.0f / 511.0f, 1.0f);
    }
    emitv(t, SpvOpBranch, 1, l_df_merge);

    // Case 3: 2_10_10_10 (dfmt 9)
    emitv(t, SpvOpLabel, 1, l_df2_10);
    {
        static const uint32_t bo[4] = {0, 2, 12, 22}, bw[4] = {2, 10, 10, 10};
        SpvId iw0 = I(t, lw0), u[4], s[4];
        for (int c = 0; c < 4; c++) {
            u[c] = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, lw0, ku(t, bo[c]), ku(t, bw[c]));
            s[c] = emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, iw0, ku(t, bo[c]), ku(t, bw[c]));
        }
        df_ru[3] = emit(t, SpvOpCompositeConstruct, t->t_v4u, 4, u[0], u[1], u[2], u[3]);
        df_rs[3] = emit(t, SpvOpCompositeConstruct, t->t_v4i, 4, s[0], s[1], s[2], s[3]);
        df_iu[3] = v4f_const(t, 1.0f / 3.0f, 1.0f / 1023.0f, 1.0f / 1023.0f, 1.0f / 1023.0f);
        df_is[3] = v4f_const(t, 1.0f, 1.0f / 511.0f, 1.0f / 511.0f, 1.0f / 511.0f);
    }
    emitv(t, SpvOpBranch, 1, l_df_merge);

    // Case 4 (default): 32-bit formats (4, 11, 13, 14) & raw fallback (0, 6, 7, 15)
    emitv(t, SpvOpLabel, 1, l_df32);
    {
        float iu32 = 1.0f / (float)((1ull << 32) - 1);
        float is32 = 1.0f / (float)((1ull << 31) - 1);
        df_ru[4] = loaded;
        df_rs[4] = emit(t, SpvOpBitcast, t->t_v4i, 1, loaded);
        df_iu[4] = v4f_const(t, iu32, iu32, iu32, iu32);
        df_is[4] = v4f_const(t, is32, is32, is32, is32);
    }
    emitv(t, SpvOpBranch, 1, l_df_merge);

    emitv(t, SpvOpLabel, 1, l_df_merge);
    SpvId raw_u = emit_phi_n(t, t->t_v4u, df_ru, df_blk, 5);
    SpvId raw_s = emit_phi_n(t, t->t_v4i, df_rs, df_blk, 5);
    SpvId inv_u = emit_phi_n(t, t->t_v4f, df_iu, df_blk, 5);
    SpvId inv_s = emit_phi_n(t, t->t_v4f, df_is, df_blk, 5);

    // Stage 3: convert unpacked components by nfmt (skipped via nfmt_eff=4 when is_raw).
    SpvId nfmt_eff = sel(t, t->t_u32, is_raw, ku(t, 4), nfmt);
    SpvId l_nf[7], l_nf_merge = spv_id(&t->m);
    for (int k = 0; k < 7; k++) l_nf[k] = spv_id(&t->m);
    emitv(t, SpvOpSelectionMerge, 2, l_nf_merge, 0);
    uint32_t sw_nf[14] = {
        nfmt_eff, l_nf[6],
        0, l_nf[0], 1, l_nf[1], 2, l_nf[2], 3, l_nf[3], 5, l_nf[4], 7, l_nf[5],
    };
    spv_emit(t->out_sec, SpvOpSwitch, sw_nf, 14);

    SpvId nf_val[7], nf_end[7];
    // 0: UNORM
    emitv(t, SpvOpLabel, 1, l_nf[0]);
    nf_val[0] = emit(t, SpvOpBitcast, t->t_v4u, 1,
                     emit(t, SpvOpFMul, t->t_v4f, 2, emit(t, SpvOpConvertUToF, t->t_v4f, 1, raw_u), inv_u));
    nf_end[0] = t->cur_blk;
    emitv(t, SpvOpBranch, 1, l_nf_merge);

    // 1: SNORM
    emitv(t, SpvOpLabel, 1, l_nf[1]);
    {
        SpvId f = emit(t, SpvOpFMul, t->t_v4f, 2, emit(t, SpvOpConvertSToF, t->t_v4f, 1, raw_s), inv_s);
        f = ext(t, t->t_v4f, GLSLNMax, 2, f, v4f_const(t, -1.0f, -1.0f, -1.0f, -1.0f));
        nf_val[1] = emit(t, SpvOpBitcast, t->t_v4u, 1, f);
    }
    nf_end[1] = t->cur_blk;
    emitv(t, SpvOpBranch, 1, l_nf_merge);

    // 2: USCALED
    emitv(t, SpvOpLabel, 1, l_nf[2]);
    nf_val[2] = emit(t, SpvOpBitcast, t->t_v4u, 1, emit(t, SpvOpConvertUToF, t->t_v4f, 1, raw_u));
    nf_end[2] = t->cur_blk;
    emitv(t, SpvOpBranch, 1, l_nf_merge);

    // 3: SSCALED
    emitv(t, SpvOpLabel, 1, l_nf[3]);
    nf_val[3] = emit(t, SpvOpBitcast, t->t_v4u, 1, emit(t, SpvOpConvertSToF, t->t_v4f, 1, raw_s));
    nf_end[3] = t->cur_blk;
    emitv(t, SpvOpBranch, 1, l_nf_merge);

    // 5: SINT
    emitv(t, SpvOpLabel, 1, l_nf[4]);
    nf_val[4] = emit(t, SpvOpBitcast, t->t_v4u, 1, raw_s);
    nf_end[4] = t->cur_blk;
    emitv(t, SpvOpBranch, 1, l_nf_merge);

    // 7: FLOAT (16-bit half for dfmt 2/5/12, passthrough otherwise)
    emitv(t, SpvOpLabel, 1, l_nf[5]);
    {
        SpvId f16_bit = emit(t, SpvOpBitwiseAnd, t->t_u32, 2,
                             emit(t, SpvOpShiftRightLogical, t->t_u32, 2, ku(t, 0x1024u), dfmt), t->c1);
        SpvId is_f16 = emit(t, SpvOpINotEqual, t->t_bool, 2, f16_bit, t->c0);
        SpvId l_f16 = spv_id(&t->m), l_f32 = spv_id(&t->m), l_fm = spv_id(&t->m);
        emitv(t, SpvOpSelectionMerge, 2, l_fm, 0);
        emitv(t, SpvOpBranchConditional, 3, is_f16, l_f16, l_f32);

        emitv(t, SpvOpLabel, 1, l_f16);
        SpvId fh[4];
        for (uint32_t c = 0; c < 4; c++) {
            SpvId lane = emit(t, SpvOpCompositeExtract, t->t_u32, 2, raw_u, c);
            SpvId v2 = ext(t, t->t_v2f, GLSLUnpackHalf2x16, 1, lane);
            fh[c] = U(t, emit(t, SpvOpCompositeExtract, t->t_f32, 2, v2, 0));
        }
        SpvId v_f16 = emit(t, SpvOpCompositeConstruct, t->t_v4u, 4, fh[0], fh[1], fh[2], fh[3]);
        emitv(t, SpvOpBranch, 1, l_fm);

        emitv(t, SpvOpLabel, 1, l_f32);
        emitv(t, SpvOpBranch, 1, l_fm);

        emitv(t, SpvOpLabel, 1, l_fm);
        nf_val[5] = emit(t, SpvOpPhi, t->t_v4u, 4, v_f16, l_f16, raw_u, l_f32);
    }
    nf_end[5] = t->cur_blk;
    emitv(t, SpvOpBranch, 1, l_nf_merge);

    // default: 4 (UINT), 6 (reserved), or is_raw
    emitv(t, SpvOpLabel, 1, l_nf[6]);
    nf_val[6] = raw_u;
    nf_end[6] = t->cur_blk;
    emitv(t, SpvOpBranch, 1, l_nf_merge);

    emitv(t, SpvOpLabel, 1, l_nf_merge);
    SpvId conv = emit_phi_n(t, t->t_v4u, nf_val, nf_end, 7);

    // Stage 4: apply dsel[0..3] swizzle & default-channel fill (0,0,0,1.0/1), plus CS bounds mask.
    SpvId isint = emit(t, SpvOpLogicalOr, t->t_bool, 2,
                       emit(t, SpvOpIEqual, t->t_bool, 2, nfmt, ku(t, 4)),
                       emit(t, SpvOpIEqual, t->t_bool, 2, nfmt, ku(t, 5)));
    SpvId one_val = sel(t, t->t_u32, isint, t->c1, ku(t, 0x3f800000u));
    SpvId ch[4];
    for (uint32_t c = 0; c < 4; c++) {
        SpvId cv = emit(t, SpvOpCompositeExtract, t->t_u32, 2, conv, c);
        SpvId def_v = (c == 3) ? one_val : t->c0;
        ch[c] = (c == 0) ? cv
                         : sel(t, t->t_u32, emit(t, SpvOpULessThan, t->t_bool, 2, ku(t, c), have), cv, def_v);
    }
    SpvId out[4];
    for (uint32_t i = 0; i < 4; i++) {
        SpvId s = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, w3, ku(t, i * 3), ku(t, 3));
        SpvId lo = sel(t, t->t_u32, emit(t, SpvOpIEqual, t->t_bool, 2, s, t->c1), one_val, t->c0);
        SpvId b0 = emit(t, SpvOpINotEqual, t->t_bool, 2, emit(t, SpvOpBitwiseAnd, t->t_u32, 2, s, t->c1), t->c0);
        SpvId b1 = emit(t, SpvOpINotEqual, t->t_bool, 2, emit(t, SpvOpBitwiseAnd, t->t_u32, 2, s, ku(t, 2)), t->c0);
        SpvId b2 = emit(t, SpvOpINotEqual, t->t_bool, 2, emit(t, SpvOpBitwiseAnd, t->t_u32, 2, s, ku(t, 4)), t->c0);
        SpvId c01 = sel(t, t->t_u32, b0, ch[1], ch[0]);
        SpvId c23 = sel(t, t->t_u32, b0, ch[3], ch[2]);
        SpvId hi = sel(t, t->t_u32, b1, c23, c01);
        SpvId sw = sel(t, t->t_u32, b2, hi, lo);
        out[i] = sel(t, t->t_u32, is_raw, ch[i], sw);
        if (t->cs) out[i] = sel(t, t->t_u32, cs_inside, out[i], t->c0);
    }
    SpvId res = emit(t, SpvOpCompositeConstruct, t->t_v4u, 4, out[0], out[1], out[2], out[3]);
    emitv(t, SpvOpReturnValue, 1, res);
    spv_emit0(t->out_sec, SpvOpFunctionEnd);
    spv_name(&t->m, t->fn_vbuf_load_fmt, "vbuf_load_fmt");

    t->cur_blk = prev_blk;
    t->out_sec = prev_sec;
}

// compute only: a branch run when `cond` holds; end_if() closes it
static SpvId begin_if(T* t, SpvId cond) {
    SpvId in = spv_id(&t->m), done = spv_id(&t->m);
    emitv(t, SpvOpSelectionMerge, 2, done, 0);
    emitv(t, SpvOpBranchConditional, 3, cond, in, done);
    emitv(t, SpvOpLabel, 1, in);
    return done;
}
static void end_if(T* t, SpvId done) {
    emitv(t, SpvOpBranch, 1, done);
    emitv(t, SpvOpLabel, 1, done);
}
// compute only: a u32 store to guest memory, dropped where nothing is mapped. Such an address leads to the one zero page
// every unmapped read shares (its address is in the push constants' second block pointer, which compute has no use for).
static void mem_store(T* t, SpvId a64, SpvId byte_off, SpvId val) {
    SpvId a = emit(t, SpvOpIAdd, t->t_u64, 2, a64, emit(t, SpvOpUConvert, t->t_u64, 1, byte_off));
    a = emit(t, SpvOpBitwiseAnd, t->t_u64, 2, a, spv_const_u64(&t->m, ~3ull));
    SpvId dev = mem_xlate(t, a);
    SpvId zp = emit(t, SpvOpAccessChain, spv_ptr(&t->m, SpvStoragePushConstant, t->t_u64), 2, t->push_var, ku(t, 3));
    SpvId page = emit(t, SpvOpISub, t->t_u64, 2, dev, emit(t, SpvOpBitwiseAnd, t->t_u64, 2, a, spv_const_u64(&t->m, (1u << GCN_MEM_PAGE_SHIFT) - 4)));
    SpvId done = begin_if(t, emit(t, SpvOpINotEqual, t->t_bool, 2, page, emit(t, SpvOpLoad, t->t_u64, 1, zp)));
    emitv(t, SpvOpStore, 4, emit(t, SpvOpConvertUToPtr, t->t_psb_u32, 1, dev), val, SpvMemoryAccessAligned, 4);
    end_if(t, done);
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

static int find_res(GcnResource* list, int n, const GcnRef* r) {
    for (int i = 0; i < n; i++)
        if (!memcmp(&list[i].ref, r, sizeof *r)) return i;
    return -1;
}

static int find_ref(const GcnRef* list, int n, const GcnRef* r) {
    for (int i = 0; i < n; i++)
        if (!memcmp(&list[i], r, sizeof *r)) return i;
    return -1;
}

static uint32_t img_dim_count(uint32_t type) {  // coordinate count
    switch (type) {
    case 8: return 1;
    case 10: case 11: case 13: return 3;
    default: return 2;
    }
}

uint32_t gcn_vbuf_format(const uint32_t d[4]) {
    return d ? d[3] & 0x7FFFF : 4u | 5u << 3 | 6u << 6 | 7u << 9 | 7u << 12;  // unresolved: xyzw, float, raw dwords
}

// The format bits of the V# in s[srsrc..+4), recorded so the cache can tell variants apart.
static uint32_t vbuf_fmt_query(T* t, unsigned srsrc) {
    GcnRef r;
    memset(&r, 0, sizeof r);
    if (!ref_of(t, srsrc, 4, &r)) return gcn_vbuf_format(NULL);
    GcnShaderOut* o = t->out;
    for (int i = 0; i < o->nvbuf_fmts; i++)
        if (!memcmp(&o->vbuf_fmts[i].ref, &r, sizeof r)) return o->vbuf_fmts[i].fmt;
    uint32_t d[8];
    uint32_t fmt = gcn_vbuf_format(desc_query(t, &r, 4, d) ? NULL : d);
    if (o->nvbuf_fmts < GCN_MAX_VBUF_FMTS) o->vbuf_fmts[o->nvbuf_fmts++] = (GcnVbufFmt){.ref = r, .fmt = fmt};
    return fmt;
}

typedef struct {
    unsigned srsrc, da, vaddr, vdata, dmask;
    int is_load, gather, is_sample;
    const char* nm;
} MimgInferCtx;

static void infer_mimg_format(const T* t, unsigned srsrc, int is_load, int gather, int is_sample,
                              unsigned da, unsigned vaddr, unsigned vdata, unsigned dmask,
                              const char* nm, int* out_type, int* out_is_int);

// image resource for T# in s[srsrc..+8). load: a texel fetch, which Vulkan has no cube form of, so a cube is
// declared as the 2D array of its faces (next to the cube form if the shader also samples it).
// infer_type / mctx: static GCN provenance when no live T# descriptor is available.
static int image_res(T* t, unsigned srsrc, int load, int store, int infer_type, const MimgInferCtx* mctx) {
    GcnRef r;
    memset(&r, 0, sizeof r);
    if (!ref_of(t, srsrc, 8, &r) && !ref_of(t, srsrc, 4, &r)) return -1;
    GcnShaderOut* o = t->out;
    uint32_t d[8];
    uint32_t type = 9, is_int = 0;
    if (!desc_query(t, &r, 8, d)) {
        type = d[3] >> 28;
        uint32_t nfmt = (d[1] >> 26) & 0xF;
        is_int = nfmt == 4 ? 1 : nfmt == 5 ? 2 : 0;  // 1 = UINT, 2 = SINT: must match the view's format
        if (type < 8) type = 9;
    } else {
        int it = infer_type, ii_int = 0;
        if (mctx && !t->in->live && (!it || mctx->is_load))
            infer_mimg_format(t, mctx->srsrc, mctx->is_load, mctx->gather, mctx->is_sample,
                              mctx->da, mctx->vaddr, mctx->vdata, mctx->dmask, mctx->nm,
                              &it, &ii_int);
        if (it) type = (uint32_t)it;
        if (ii_int) is_int = (uint32_t)ii_int;
    }
    if (load && type == 11) type = 13;
    int i;
    for (i = 0; i < o->nimages; i++)
        if (o->images[i].is_storage == store && !memcmp(&o->images[i].ref, &r, sizeof r) && (o->images[i].type == 13) == (type == 13)) return i;
    if (o->nimages >= GCN_MAX_RES) return -1;
    i = o->nimages++;
    // compute keeps storage images in their own 16 bindings
    o->images[i] = (GcnResource){.binding = t->in->image_binding_base + i + (store ? 16 : 0), .ref = r, .type = type,
                                 .is_int = (int)is_int, .is_storage = store};
    uint32_t dim = type == 8 || type == 12 ? 0 : type == 10 ? 2 : type == 11 ? 3 : 1;
    if (dim == 0) t->use_1d = 1;
    uint32_t arrayed = type == 12 || type == 13;
    SpvId st_ = is_int == 1 ? t->t_u32 : is_int == 2 ? t->t_i32 : t->t_f32;
    t->img_type[i] = spv_type(&t->m, SpvOpTypeImage, (uint32_t[]){st_, dim, 0, arrayed, 0, store ? 2u : 1u, 0}, 7);
    t->img_var[i] = global_var(t, t->img_type[i], SpvStorageUniformConstant, 1);
    deco(t, t->img_var[i], SpvDecorationDescriptorSet, 1, 0);
    deco(t, t->img_var[i], SpvDecorationBinding, 1, o->images[i].binding);
    return i;
}
static int sampler_res(T* t, unsigned ssamp) {
    GcnRef r;
    memset(&r, 0, sizeof r);
    if (!ref_of(t, ssamp, 4, &r)) {
        // an S# the shader builds from constants
        if (ssamp + 4 > 104) return -1;
        for (int i = 0; i < 4; i++) {
            if (t->prov[ssamp + i].kind != PROV_CONST || !stable(t, ssamp + i)) return -1;
            r.k[i] = (uint32_t)t->prov[ssamp + i].dword;
        }
        r.user = -1;
    }
    GcnShaderOut* o = t->out;
    int i = find_res(o->samplers, o->nsamplers, &r);
    if (i >= 0) return i;
    if (o->nsamplers >= GCN_MAX_RES) return -1;
    i = o->nsamplers++;
    int sb = t->in->sampler_binding_base ? t->in->sampler_binding_base : GCN_MAX_RES;
    o->samplers[i] = (GcnResource){.binding = sb + i, .ref = r};
    t->smp_var[i] = global_var(t, t->t_sampler, SpvStorageUniformConstant, 1);
    deco(t, t->smp_var[i], SpvDecorationDescriptorSet, 1, 0);
    deco(t, t->smp_var[i], SpvDecorationBinding, 1, o->samplers[i].binding);
    return i;
}

// ------------------------------------------------------------------------------------------
// flattening (see GcnFlat)
static SpvId flat_base(T* t) {  // a device address: no page table in between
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
    if (getenv("GCNX_VSDEBUG")) fprintf(stderr, "V# use s[%u] prov kind %d flat %d\n", s, t->prov[s].kind, at);
    if (!at) return;
    for (int i = 1; i < 4; i++) if (t->prov[s + i].flat != at + i) return;
    GcnShaderOut* o = t->out;
    for (int i = 0; i < o->nflat_vsharp; i++) if (o->flat_vsharp[i] == at - 1) return;
    if (o->nflat_vsharp < GCN_MAX_FLAT_VSHARP) o->flat_vsharp[o->nflat_vsharp++] = (uint16_t)(at - 1);
}
static void mark_vsharp_src(T* t, unsigned s) {
    flat_mark_vsharp(t, s);
    GcnRef r;
    memset(&r, 0, sizeof r);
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
    SpvId byteoff;
    uint32_t const_off = 0;
    int is_const = 1;
    if (imm) const_off = off * 4;
    else if (off == 255) const_off = in->literal * 4;
    else { is_const = 0; }
    byteoff = is_const ? ku(t, const_off) : sget(t, off);
    SpvId base;
    VSharp v = {0};
    if (buffer) {  // V# in s[sbase..+4): base = d0 | (d1 & 0xffff) << 32 (bit 47 = direct BDA)
        SpvId lo = sget(t, sbase), w1 = sget(t, sbase + 1);
        vsharp_decode(t, sbase, lo, w1, &base, &v);
    } else {
        base = addr64(t, sget(t, sbase), emit(t, SpvOpBitwiseAnd, t->t_u32, 2, sget(t, sbase + 1), ku(t, 0xff)));
    }
    if (!nm || n > 16) { unsupported(t, nm); return; }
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
    SpvId fb = at >= 0 ? flat_base(t) : 0;
    if (at < 0) mem_loads_vsharp(t, base, &v, 0, byteoff, is_const, const_off, n, vals);
    else for (int i = 0; i < n; i++) {
        SpvId p = emit(t, SpvOpIAdd, t->t_u64, 2, fb, spv_const_u64(&t->m, (at + i) * 4));
        vals[i] = emit(t, SpvOpLoad, t->t_u32, 3, emit(t, SpvOpConvertUToPtr, t->t_psb_u32, 1, p), SpvMemoryAccessAligned, 4);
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
    if (!strcmp(nm, "s_lshl_b32")) {
        SpvId r0 = emit(t, SpvOpShiftLeftLogical, t->t_u32, 2, a[0], emit(t, SpvOpBitwiseAnd, t->t_u32, 2, b[0], ku(t, 31)));
        sset(t, sd, r0);
        scc_set(t, emit(t, SpvOpINotEqual, t->t_bool, 2, r0, t->c0));
        return;
    }
    if (!strcmp(nm, "s_lshr_b32")) {
        SpvId r0 = emit(t, SpvOpShiftRightLogical, t->t_u32, 2, a[0], emit(t, SpvOpBitwiseAnd, t->t_u32, 2, b[0], ku(t, 31)));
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
        SpvId off = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, b[0], ku(t, 31));
        SpvId w = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, emit(t, SpvOpShiftRightLogical, t->t_u32, 2, b[0], ku(t, 16)), ku(t, 0x7f));
        SpvId r0 = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, a[0], off, w);
        sset(t, sd, r0);
        scc_set(t, emit(t, SpvOpINotEqual, t->t_bool, 2, r0, t->c0));
        return;
    }
    unsupported(t, nm);
}

static void do_sop1(T* t, const GcnInst* in, int* swappc) {
    uint32_t d = in->w0;
    unsigned s0 = d & 0xff, sd = (d >> 16) & 0x7f;
    const char* nm = gcn_op_name(GCN_SOP1, in->op);
    if (!nm) { unsupported(t, "sop1?"); return; }
    if (!strcmp(nm, "s_mov_b32")) {
        Prov p = s0 < 104 && stable(t, s0) ? t->prov[s0] : (Prov){PROV_NONE};
        if (s0 == 255) p = (Prov){PROV_CONST, {0}, (int)in->literal, 0};
        else if (s0 >= 128 && s0 <= 192) p = (Prov){PROV_CONST, {0}, (int)(s0 - 128), 0};
        else if (s0 >= 193 && s0 <= 208) p = (Prov){PROV_CONST, {0}, -(int)(s0 - 192), 0};
        sset(t, sd, src(t, s0, in->literal));
        if (sd < 104) t->prov[sd] = p;
        return;
    }
    if (!strcmp(nm, "s_mov_b64")) {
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
        if (t->cs) { unsupported(t, nm); return; }
        // whole quad mode: every lane of a quad with a live lane runs. Per invocation, that means
        // helper invocations run too, which they already do in SPIR-V: the mask becomes all-ones.
        sset(t, sd, ku(t, 0xffffffff));
        sset(t, sd + 1, ku(t, 0xffffffff));
        scc_set(t, spv_const_bool(&t->m, 1));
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
        SpvId e0 = sget(t, 126), e1 = sget(t, 127);
        SpvId a0 = src(t, s0, in->literal), a1 = s0 < 128 ? src(t, s0 + 1, 0) : t->c0;
        uint32_t op = nm[2] == 'a' && nm[5] == '_' ? SpvOpBitwiseAnd : nm[2] == 'o' ? SpvOpBitwiseOr :
                      nm[2] == 'x' ? SpvOpBitwiseXor : SpvOpBitwiseAnd;
        SpvId x0 = e0, x1 = e1;
        if (!strncmp(nm, "s_andn2", 7)) { x0 = emit(t, SpvOpNot, t->t_u32, 1, e0); x1 = emit(t, SpvOpNot, t->t_u32, 1, e1); }
        SpvId n0 = emit(t, op, t->t_u32, 2, a0, x0), n1 = emit(t, op, t->t_u32, 2, a1, x1);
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
        if (sd < 104) t->prov[sd] = (Prov){PROV_CONST, {0}, (int)(int32_t)simm, 0};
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
    if (v->clamp) f = ext(t, t->t_f32, GLSLNClamp, 3, f, t->cf0, t->cf1);  // like GCN: NaN clamps to 0
    return U(t, f);
}

// legacy multiply: 0 * anything (inf, nan) = 0
static SpvId mul_legacy(T* t, SpvId a, SpvId b) {
    SpvId z = emit(t, SpvOpLogicalOr, t->t_bool, 2, emit(t, SpvOpFOrdEqual, t->t_bool, 2, a, t->cf0),
                   emit(t, SpvOpFOrdEqual, t->t_bool, 2, b, t->cf0));
    return sel(t, t->t_f32, z, t->cf0, emit(t, SpvOpFMul, t->t_f32, 2, a, b));
}

static SpvId fcmp(T* t, const char* c, SpvId a, SpvId b) {
    static const struct { const char* n; uint32_t op; int negate; } tab[] = {
        {"lt", SpvOpFOrdLessThan, 0}, {"eq", SpvOpFOrdEqual, 0}, {"le", SpvOpFOrdLessThanEqual, 0},
        {"gt", SpvOpFOrdGreaterThan, 0}, {"lg", SpvOpFOrdNotEqual, 0}, {"ge", SpvOpFOrdGreaterThanEqual, 0},
        {"nge", SpvOpFOrdGreaterThanEqual, 1}, {"nlg", SpvOpFOrdNotEqual, 1}, {"ngt", SpvOpFOrdGreaterThan, 1},
        {"nle", SpvOpFOrdLessThanEqual, 1}, {"neq", SpvOpFOrdEqual, 1}, {"nlt", SpvOpFOrdLessThan, 1},
    };
    if (!strcmp(c, "f")) return spv_const_bool(&t->m, 0);
    if (!strcmp(c, "tru")) return spv_const_bool(&t->m, 1);
    if (!strcmp(c, "o") || !strcmp(c, "u")) {
        SpvId n = emit(t, SpvOpLogicalOr, t->t_bool, 2, emit(t, SpvOpIsNan, t->t_bool, 1, a), emit(t, SpvOpIsNan, t->t_bool, 1, b));
        return c[0] == 'u' ? n : emit(t, SpvOpLogicalNot, t->t_bool, 1, n);
    }
    for (size_t i = 0; i < sizeof tab / sizeof *tab; i++)
        if (!strcmp(c, tab[i].n)) {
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
        if (!strcmp(cond, "class") && !strcmp(ty, "f32")) b = fclass(t, US(0), US(1));
        else if (!strcmp(ty, "f32")) b = fcmp(t, cond, FS(0), FS(1));
        else if (!strcmp(ty, "i32") || !strcmp(ty, "u32")) b = icmp(t, cond, ty[0] == 'u', US(0), US(1));
        if (!b) { unsupported(t, nm); return; }
        mask_set(t, v->sdst, b);
        if (x) { sset(t, 126, sget(t, v->sdst)); sset(t, 127, t->c0); }
        return;
    }
    if (!strcmp(nm, "v_cndmask_b32")) {
        SpvId m = v->vop3 ? src(t, v->src[2], 0) : sget(t, 106);
        r = sel(t, t->t_u32, bit0(t, m), US(1), US(0));
        if (v->vop3 && (v->abs || v->neg)) {  // VOP3 modifiers on a float select
            r = sel(t, t->t_u32, bit0(t, m), U(t, FS(1)), U(t, FS(0)));
        }
        vset(t, v->dst, r);
        return;
    }
    if (!strcmp(nm, "v_mov_b32")) {
        uint8_t cube_src = (v->src[0] >= 256 && v->src[0] < 512 && !v->abs && !v->neg && !v->clamp && !v->omod)
                               ? t->vgpr_cube[v->src[0] - 256]
                               : 0;
        vset(t, v->dst, US(0));
        t->vgpr_cube[v->dst & 255] = cube_src;
        return;
    }
    if (!strcmp(nm, "v_readlane_b32") || !strcmp(nm, "v_readfirstlane_b32")) {
        unsigned vs = v->src[0] - 256, ls = v->src[1];
        if (nm[6] == 'l' && vs < 256 && ls >= 128 && ls <= 191 && t->lanes[vs] && t->lanes[vs][ls - 128].var) {
            // a spilled scalar coming back
            sset(t, v->dst, ld(t, t->lanes[vs][ls - 128].var));
            if (v->dst < 128) t->prov[v->dst] = t->lanes[vs][ls - 128].prov;
            return;
        }
        // otherwise our own lane's value (exact when the value is uniform; a compute shader means other lanes)
        if (t->cs) { unsupported(t, nm); return; }
        sset(t, v->dst, US(0));
        return;
    }
    if (!strcmp(nm, "v_writelane_b32")) {
        unsigned ls = v->src[1];
        if (ls >= 128 && ls <= 191) {
            struct Lane* lanes = t->lanes[v->dst];
            if (!lanes) {
                lanes = t->lanes[v->dst] = calloc(64, sizeof *lanes);
                if (!lanes) {
                    snprintf(t->out->error, sizeof t->out->error, "out of memory for lane spills");
                    return;
                }
            }
            struct Lane* lane = &lanes[ls - 128];
            st(t, reg_var(t, &lane->var, 0), US(0));
            lane->prov = v->src[0] < 128 ? t->prov[v->src[0]] : (Prov){PROV_NONE};
            return;
        }
        st(t, vreg(t, v->dst), US(0));
        t->vgpr_cube[v->dst & 255] = 0;
        return;
    }
    uint8_t cube_dst = 0;
    if (!strcmp(nm, "v_add_f32")) FOP2(SpvOpFAdd);
    else if (!strcmp(nm, "v_sub_f32")) FOP2(SpvOpFSub);
    else if (!strcmp(nm, "v_subrev_f32")) r = emit(t, SpvOpFSub, t->t_f32, 2, FS(1), FS(0));
    else if (!strcmp(nm, "v_mul_f32")) FOP2(SpvOpFMul);
    else if (!strcmp(nm, "v_mul_legacy_f32")) r = mul_legacy(t, FS(0), FS(1));
    else if (!strcmp(nm, "v_mac_f32")) {
        r = emit(t, SpvOpFAdd, t->t_f32, 2, emit(t, SpvOpFMul, t->t_f32, 2, FS(0), FS(1)), F(t, ld(t, vreg(t, v->dst))));
    } else if (!strcmp(nm, "v_mac_legacy_f32")) {
        r = emit(t, SpvOpFAdd, t->t_f32, 2, mul_legacy(t, FS(0), FS(1)), F(t, ld(t, vreg(t, v->dst))));
    } else if (!strcmp(nm, "v_madmk_f32")) {
        r = emit(t, SpvOpFAdd, t->t_f32, 2, emit(t, SpvOpFMul, t->t_f32, 2, FS(0), F(t, ku(t, v->lit))), FS(1));
    } else if (!strcmp(nm, "v_madak_f32")) {
        r = emit(t, SpvOpFAdd, t->t_f32, 2, emit(t, SpvOpFMul, t->t_f32, 2, FS(0), FS(1)), F(t, ku(t, v->lit)));
    } else if (!strcmp(nm, "v_mad_f32")) {
        r = emit(t, SpvOpFAdd, t->t_f32, 2, emit(t, SpvOpFMul, t->t_f32, 2, FS(0), FS(1)), FS(2));
    } else if (!strcmp(nm, "v_fma_f32")) {
        r = ext(t, t->t_f32, GLSLFma, 3, FS(0), FS(1), FS(2));
    } else if (!strcmp(nm, "v_mad_legacy_f32")) {
        r = emit(t, SpvOpFAdd, t->t_f32, 2, mul_legacy(t, FS(0), FS(1)), FS(2));
    } else if (!strcmp(nm, "v_min_f32") || !strcmp(nm, "v_min_legacy_f32")) r = ext(t, t->t_f32, GLSLNMin, 2, FS(0), FS(1));
    else if (!strcmp(nm, "v_max_f32") || !strcmp(nm, "v_max_legacy_f32")) r = ext(t, t->t_f32, GLSLNMax, 2, FS(0), FS(1));
    else if (!strcmp(nm, "v_min3_f32")) r = ext(t, t->t_f32, GLSLNMin, 2, ext(t, t->t_f32, GLSLNMin, 2, FS(0), FS(1)), FS(2));
    else if (!strcmp(nm, "v_max3_f32")) r = ext(t, t->t_f32, GLSLNMax, 2, ext(t, t->t_f32, GLSLNMax, 2, FS(0), FS(1)), FS(2));
    else if (!strcmp(nm, "v_med3_f32")) {
        SpvId a = FS(0), b = FS(1), c = FS(2);
        r = ext(t, t->t_f32, GLSLNMax, 2, ext(t, t->t_f32, GLSLNMin, 2, a, b),
                ext(t, t->t_f32, GLSLNMin, 2, ext(t, t->t_f32, GLSLNMax, 2, a, b), c));
    } else if (!strcmp(nm, "v_fract_f32")) E1(GLSLFract);
    else if (!strcmp(nm, "v_trunc_f32")) E1(GLSLTrunc);
    else if (!strcmp(nm, "v_ceil_f32")) E1(GLSLCeil);
    else if (!strcmp(nm, "v_rndne_f32")) E1(GLSLRoundEven);
    else if (!strcmp(nm, "v_floor_f32")) E1(GLSLFloor);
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
    } else if (!strcmp(nm, "v_cvt_f32_i32")) r = emit(t, SpvOpConvertSToF, t->t_f32, 1, I(t, US(0)));
    else if (!strcmp(nm, "v_cvt_f32_u32")) r = emit(t, SpvOpConvertUToF, t->t_f32, 1, US(0));
    else if (!strncmp(nm, "v_cvt_f32_ubyte", 15)) {
        SpvId b = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, US(0), ku(t, (nm[15] - '0') * 8), ku(t, 8));
        r = emit(t, SpvOpConvertUToF, t->t_f32, 1, b);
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
        i = sel(t, t->t_i32, emit(t, SpvOpIsNan, t->t_bool, 1, f), ki(t, 0), i);
        vset(t, v->dst, UI(t, i));
        return;
    } else if (!strcmp(nm, "v_cvt_u32_f32")) {
        SpvId f = ext(t, t->t_f32, GLSLFClamp, 3, FS(0), t->cf0, kf(t, 4294967040.0f));
        vset(t, v->dst, emit(t, SpvOpConvertFToU, t->t_u32, 1, f));
        return;
    } else if (!strcmp(nm, "v_cvt_pkrtz_f16_f32")) {
        // round toward zero: a finite value past the half range becomes the largest half, not
        // infinity (the driver's pack rounds to nearest, and a bright HDR value would turn into
        // an infinity that blurs and bloom then spread into squares)
        SpvId h[2];
        for (int i = 0; i < 2; i++) {
            SpvId x = FS(i);
            SpvId big = emit(t, SpvOpLogicalAnd, t->t_bool, 2,
                             emit(t, SpvOpFOrdGreaterThan, t->t_bool, 2, ext(t, t->t_f32, GLSLFAbs, 1, x), kf(t, 65504.0f)),
                             emit(t, SpvOpLogicalNot, t->t_bool, 1, emit(t, SpvOpIsInf, t->t_bool, 1, x)));
            h[i] = sel(t, t->t_f32, big, sel(t, t->t_f32, flt0(t, x), kf(t, -65504.0f), kf(t, 65504.0f)), x);
        }
        SpvId v2 = emit(t, SpvOpCompositeConstruct, t->t_v2f, 2, h[0], h[1]);
        vset(t, v->dst, ext(t, t->t_u32, GLSLPackHalf2x16, 1, v2));
        return;
    } else if (!strcmp(nm, "v_cvt_pknorm_u16_f32") || !strcmp(nm, "v_cvt_pknorm_i16_f32")) {
        SpvId v2 = emit(t, SpvOpCompositeConstruct, t->t_v2f, 2, FS(0), FS(1));
        // #1420 The old discriminator always selected signed packing. Match the decoded opcode.
        const char* mode = getenv("D1_GCN_UNORM_PACK");
        int pack = mode && !strcmp(mode, "1") && !strcmp(nm, "v_cvt_pknorm_u16_f32")
                       ? GLSLPackUnorm2x16 : GLSLPackSnorm2x16;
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
            cube_dst = 1;
        } else if (k == 's') {
            SpvId sz = sel(t, t->t_f32, flt0(t, z), fneg(t, x), x);
            SpvId sx = sel(t, t->t_f32, flt0(t, x), z, fneg(t, z));
            r = sel(t, t->t_f32, zm, sz, sel(t, t->t_f32, ym, x, sx));
            cube_dst = 2;
        } else if (k == 't') {
            SpvId ty = sel(t, t->t_f32, flt0(t, y), fneg(t, z), z);
            r = sel(t, t->t_f32, zm, fneg(t, y), sel(t, t->t_f32, ym, ty, fneg(t, y)));
            cube_dst = 2;
        } else {
            SpvId m = sel(t, t->t_f32, zm, z, sel(t, t->t_f32, ym, y, x));
            r = emit(t, SpvOpFMul, t->t_f32, 2, kf(t, 2.0f), m);
            cube_dst = 2;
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
        SpvId val = rev ? US(1) : US(0), sh = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, rev ? US(0) : US(1), ku(t, 31));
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
        if (strstr(nm, "u24")) { a = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, a, ku(t, 0xffffff)); b = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, b, ku(t, 0xffffff)); }
        if (strstr(nm, "i24")) {
            a = UI(t, emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, I(t, a), ku(t, 0), ku(t, 24)));
            b = UI(t, emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, I(t, b), ku(t, 0), ku(t, 24)));
        }
        vset(t, v->dst, emit(t, SpvOpIMul, t->t_u32, 2, a, b));
        return;
    } else if (!strcmp(nm, "v_lshl_b64") || !strcmp(nm, "v_lshr_b64") || !strcmp(nm, "v_ashr_i64")) {
        // VOP3 only: D.u64 = S0.u64 shifted by S1[5:0]; S0 is a register pair (or a 64-bit constant)
        unsigned s0 = v->src[0];
        SpvId lo, hi;
        if (s0 >= 256) { lo = ld(t, vreg(t, s0 - 256)); hi = ld(t, vreg(t, s0 - 255)); }
        else if (s0 <= 105) { lo = sget(t, s0); hi = sget(t, s0 + 1); }
        else if (s0 == 106 || s0 == 126) { lo = sget(t, s0); hi = t->c0; } // vcc / exec: the lane bit only
        else if (s0 >= 193 && s0 <= 208) { lo = src(t, s0, v->lit); hi = ku(t, 0xffffffffu); }
        else { lo = src(t, s0, v->lit); hi = t->c0; }
        SpvId x = addr64(t, lo, hi);
        SpvId sh = emit(t, SpvOpUConvert, t->t_u64, 1, emit(t, SpvOpBitwiseAnd, t->t_u32, 2, US(1), ku(t, 63)));
        SpvId r = !strcmp(nm, "v_lshl_b64") ? emit(t, SpvOpShiftLeftLogical, t->t_u64, 2, x, sh)
                  : !strcmp(nm, "v_ashr_i64") ? emit(t, SpvOpShiftRightArithmetic, t->t_u64, 2, x, sh)
                                              : emit(t, SpvOpShiftRightLogical, t->t_u64, 2, x, sh);
        vset(t, v->dst, emit(t, SpvOpUConvert, t->t_u32, 1, r));
        vset(t, v->dst + 1, emit(t, SpvOpUConvert, t->t_u32, 1, emit(t, SpvOpShiftRightLogical, t->t_u64, 2, r, ku(t, 32))));
        return;
    } else if (!strcmp(nm, "v_mul_hi_u32") || !strcmp(nm, "v_mul_hi_i32")) {
        SpvId a = emit(t, nm[9] == 'u' ? SpvOpUConvert : SpvOpSConvert, t->t_u64, 1, nm[9] == 'u' ? US(0) : I(t, US(0)));
        SpvId b = emit(t, nm[9] == 'u' ? SpvOpUConvert : SpvOpSConvert, t->t_u64, 1, nm[9] == 'u' ? US(1) : I(t, US(1)));
        SpvId p = emit(t, SpvOpIMul, t->t_u64, 2, a, b);
        vset(t, v->dst, emit(t, SpvOpUConvert, t->t_u32, 1, emit(t, SpvOpShiftRightLogical, t->t_u64, 2, p, ku(t, 32))));
        return;
    } else if (!strcmp(nm, "v_mad_u32_u24")) {
        SpvId a = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, US(0), ku(t, 0xffffff)), b = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, US(1), ku(t, 0xffffff));
        vset(t, v->dst, emit(t, SpvOpIAdd, t->t_u32, 2, emit(t, SpvOpIMul, t->t_u32, 2, a, b), US(2)));
        return;
    } else if (!strcmp(nm, "v_bfe_u32") || !strcmp(nm, "v_bfe_i32")) {
        SpvId off = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, US(1), ku(t, 31)), w = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, US(2), ku(t, 31));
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
        SpvId w = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, US(0), ku(t, 31)), o = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, US(1), ku(t, 31));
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
        // count of lanes below this one in the mask: with per-lane masks, approximate as src1
        if (t->cs) { unsupported(t, nm); return; }  // it numbers the threads: a wrong answer writes to the wrong place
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
    if (cube_dst) t->vgpr_cube[v->dst & 255] = cube_dst;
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

// the low `bits` bits of a channel holding register value v in number format nfmt (buffer stores)
static SpvId pack_comp(T* t, SpvId v, uint32_t bits, uint32_t nfmt) {
    if (bits == 32) return v;
    uint32_t mask = (1u << bits) - 1, half = mask >> 1;
    if (nfmt == 4) return ext(t, t->t_u32, GLSLUMin, 2, v, ku(t, mask));
    if (nfmt == 7) {
        SpvId v2 = emit(t, SpvOpCompositeConstruct, t->t_v2f, 2, F(t, v), t->cf0);
        return emit(t, SpvOpBitwiseAnd, t->t_u32, 2, ext(t, t->t_u32, GLSLPackHalf2x16, 1, v2), ku(t, mask));
    }
    SpvId i;
    if (nfmt == 0) {
        SpvId f = ext(t, t->t_f32, GLSLFClamp, 3, F(t, v), t->cf0, t->cf1);
        return emit(t, SpvOpConvertFToU, t->t_u32, 1, ext(t, t->t_f32, GLSLRoundEven, 1, emit(t, SpvOpFMul, t->t_f32, 2, f, kf(t, (float)mask))));
    } else if (nfmt == 1) {
        SpvId f = ext(t, t->t_f32, GLSLFClamp, 3, F(t, v), kf(t, -1.0f), t->cf1);
        i = U(t, emit(t, SpvOpConvertFToS, t->t_i32, 1, ext(t, t->t_f32, GLSLRoundEven, 1, emit(t, SpvOpFMul, t->t_f32, 2, f, kf(t, (float)half)))));
    } else {  // sint
        i = ext(t, t->t_u32, GLSLSMax, 2, ext(t, t->t_u32, GLSLSMin, 2, v, ku(t, half)), ku(t, ~half));
    }
    return emit(t, SpvOpBitwiseAnd, t->t_u32, 2, i, ku(t, mask));
}

static void do_mubuf(T* t, const GcnInst* in) {
    uint32_t d = in->w0, e = in->w1;
    int tbuf = in->enc == GCN_MTBUF;
    const char* nm = gcn_op_name(in->enc, in->op);
    if (!nm) { unsupported(t, "mubuf?"); return; }
    if (tbuf) nm++;  // "tbuffer_load_format_*": the format comes from the instruction
    unsigned offset = d & 0xfff, offen = (d >> 12) & 1, idxen = (d >> 13) & 1;
    unsigned vaddr = e & 0xff, vdata = (e >> 8) & 0xff, srsrc = ((e >> 16) & 0x1f) * 4, soff = (e >> 24) & 0xff;
    int store = t->cs && !strncmp(nm, "buffer_store_", 13);
    const char* kind = nm + (store ? 13 : 12);  // "format_xy", "dwordx2"
    int fmt = !strncmp(nm, store ? "buffer_store_format_" : "buffer_load_format_", store ? 20 : 19);
    int dword = !strncmp(nm, store ? "buffer_store_dword" : "buffer_load_dword", store ? 18 : 17);
    if (!fmt && !dword) { unsupported(t, nm); return; }
    int ncomp = fmt ? (int)strlen(kind + 7) : (kind[5] == 'x' ? kind[6] - '0' : 1);
    if (ncomp < 1 || ncomp > 4) { unsupported(t, nm); return; }
    mark_vsharp_src(t, srsrc);
    int dyn_fmt = !tbuf && !store && fmt && t->in->dynamic_vbuf_fmt;
    // V#: base (48 bits, bit 47 = direct BDA when direct_vsharp=1), stride
    SpvId w0 = sget(t, srsrc), w1 = sget(t, srsrc + 1);
    SpvId base = 0;
    VSharp v = {0};
    if (!dyn_fmt) vsharp_decode(t, srsrc, w0, w1, &base, &v);
    SpvId index = t->c0;
    SpvId stride = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, w1, ku(t, 16), ku(t, 14));
    SpvId off = emit(t, SpvOpIAdd, t->t_u32, 2, ku(t, offset), src(t, soff, in->literal));
    unsigned va = vaddr;
    if (idxen) {
        index = ld(t, vreg(t, va++));
        off = emit(t, SpvOpIAdd, t->t_u32, 2, off, emit(t, SpvOpIMul, t->t_u32, 2, index, stride));
    }
    if (offen) off = emit(t, SpvOpIAdd, t->t_u32, 2, off, ld(t, vreg(t, va)));
    if (dyn_fmt) {
        SpvId w2 = sget(t, srsrc + 2), w3 = sget(t, srsrc + 3);
        SpvId rsrc = emit(t, SpvOpCompositeConstruct, t->t_v4u, 4, w0, w1, w2, w3);
        SpvId meta = ku(t, (uint32_t)ncomp | (idxen ? 16u : 0u));
        SpvId res = emit(t, SpvOpFunctionCall, t->t_v4u, 5, get_fn_vbuf_load_fmt(t), rsrc, off, index, meta);
        for (int i = 0; i < ncomp; i++)
            vset(t, vdata + i, emit(t, SpvOpCompositeExtract, t->t_u32, 2, res, (uint32_t)i));
        return;
    }
    // compute: the access has to lie inside the V#'s records (stride 0: num_records counts bytes)
    SpvId end = 0, bound = 0;
    if (t->cs) {
        SpvId n = emit(t, SpvOpUConvert, t->t_u64, 1, sget(t, srsrc + 2)), s = emit(t, SpvOpUConvert, t->t_u64, 1, stride);
        SpvId bytes = emit(t, SpvOpIEqual, t->t_bool, 2, stride, t->c0);
        bound = sel(t, t->t_u64, bytes, n, emit(t, SpvOpIMul, t->t_u64, 2, n, s));
        end = emit(t, SpvOpUConvert, t->t_u64, 1, off);
    }
    // the CPU reads the written V#s again when the dispatch is run, to say which memory changed
    if (store) {
        GcnShaderOut* o = t->out;
        GcnRef r;
        memset(&r, 0, sizeof r);
        if (!ref_of(t, srsrc, 4, &r)) { unsupported(t, "buffer_store(untraced-V#)"); return; }
        int k = find_ref(o->stores, o->nstores, &r);
        if (k < 0 && o->nstores >= GCN_MAX_STORES) { unsupported(t, "buffer_store(buffers)"); return; }
        if (k < 0) o->stores[o->nstores++] = r;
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
    if (t->cs) {
        uint32_t size = 4u * (uint32_t)ncomp;
        if (fmt && !dword && DF[dfmt].n) {
            size = 0;
            for (int i = 0; i < DF[dfmt].n; i++) size += DF[dfmt].bits[i];
            size /= 8;
        }
        end = emit(t, SpvOpIAdd, t->t_u64, 2, end, spv_const_u64(&t->m, size));
    }
    SpvId inside = t->cs ? emit(t, SpvOpULessThanEqual, t->t_bool, 2, end, bound) : 0;
    if (store) {
        SpvId word[4];
        int nw = 0;
        if (dword) {
            for (; nw < ncomp; nw++) word[nw] = ld(t, vreg(t, vdata + nw));
        } else {
            // whole words of a format whose channels are all given, converted as the V# says; anything else is refused
            uint32_t total = 0;
            for (int i = 0; i < DF[dfmt].n; i++) total += DF[dfmt].bits[i];
            int ok = DF[dfmt].n && dfmt != 6 && dfmt != 7 && total % 32 == 0 && ncomp >= DF[dfmt].n;
            for (int i = 0; ok && i < DF[dfmt].n; i++) {
                uint32_t b = DF[dfmt].bits[i];
                ok = dsel[i] == 4u + i && (b == 32 ? nfmt == 4 || nfmt == 5 || nfmt == 7 : nfmt == 0 || nfmt == 1 || nfmt == 4 || nfmt == 5 || (nfmt == 7 && b == 16));
            }
            if (!ok) { unsupported(t, "buffer_store_format(format)"); return; }
            for (uint32_t i = 0, bo = 0; i < DF[dfmt].n; bo += DF[dfmt].bits[i++]) {
                uint32_t b = DF[dfmt].bits[i];
                SpvId v = pack_comp(t, ld(t, vreg(t, vdata + i)), b, nfmt);
                if (bo % 32 == 0) word[nw++] = v;
                else word[nw - 1] = emit(t, SpvOpBitwiseOr, t->t_u32, 2, word[nw - 1], emit(t, SpvOpShiftLeftLogical, t->t_u32, 2, v, ku(t, bo % 32)));
            }
        }
        SpvId done = begin_if(t, emit(t, SpvOpLogicalAnd, t->t_bool, 2, inside, lane_active(t)));
        for (int i = 0; i < nw; i++) mem_store(t, base, i ? emit(t, SpvOpIAdd, t->t_u32, 2, off, ku(t, 4u * i)) : off, word[i]);
        end_if(t, done);
        return;
    }
    if (dword || dfmt == 0 || DF[dfmt].n == 0 || dfmt == 6 || dfmt == 7) {
        // raw dwords
        mem_loads_vsharp(t, base, &v, index, off, 0, 0, ncomp, comp);
        have = ncomp;
        if (fmt) for (int i = 0; i < 4; i++) dsel[i] = 4 + i;
    } else {
        uint32_t total = 0;
        for (int i = 0; i < DF[dfmt].n; i++) total += DF[dfmt].bits[i];
        SpvId words[4];
        mem_loads_vsharp(t, base, &v, index, off, 0, 0, (int)(total + 31) / 32, words);
        uint32_t bo = 0;
        for (int i = 0; i < DF[dfmt].n; i++) {
            uint32_t b = DF[dfmt].bits[i];
            comp[i] = unpack_comp(t, words[bo / 32], bo % 32, b, nfmt);
            bo += b;
        }
        have = DF[dfmt].n;
        // 8/16-bit loads need 4-byte alignment: buffer offsets of a smaller vertex aren't
        // 4-aligned only for formats under 4 bytes, which mem_load can't serve; rare in practice.
    }
    int isint = nfmt == 4 || nfmt == 5;
    for (int i = 0; i < ncomp; i++) {
        SpvId val;
        uint32_t s = dsel[i];
        if (s >= 4 && s - 4 < (uint32_t)have) val = comp[s - 4];
        else if (s == 1 || (s >= 4 && s - 4 == 3)) val = isint ? t->c1 : U(t, t->cf1);
        else val = t->c0;
        if (t->cs) val = sel(t, t->t_u32, inside, val, t->c0);
        vset(t, vdata + i, val);
    }
}

// ------------------------------------------------------------------------------------------
// images

// Texel offsets on samples must be constants in Vulkan; GCN takes them from a VGPR. Add them to
// the coordinates instead, scaled by the size of the level that is sampled.
static SpvId apply_offset(T* t, SpvId img, SpvId si, SpvId coord, uint32_t ncoord, uint32_t type, SpvId offset,
                          SpvId lod) {
    if (ncoord == 1 || type == 11) return coord;
    SpvId level;
    if (lod) level = emit(t, SpvOpConvertFToS, t->t_i32, 1, lod);
    else if (t->ps) {
        SpvId q = emit(t, SpvOpImageQueryLod, t->t_v2f, 2, si, emit(t, SpvOpVectorShuffle, t->t_v2f, 4, coord, coord, 0, 1));
        level = emit(t, SpvOpConvertFToS, t->t_i32, 1, emit(t, SpvOpCompositeExtract, t->t_f32, 2, q, 0));
    } else level = ki(t, 0);
    uint32_t dims = type == 10 ? 3 : type == 13 ? 3 : 2;  // size query width for this image type
    SpvId szt = dims == 3 ? t->t_v3i : t->t_v2i;
    SpvId size = emit(t, SpvOpImageQuerySizeLod, szt, 2, img, level);
    SpvId sx = emit(t, SpvOpConvertSToF, t->t_f32, 1, emit(t, SpvOpCompositeExtract, t->t_i32, 2, size, 0));
    SpvId sy = emit(t, SpvOpConvertSToF, t->t_f32, 1, emit(t, SpvOpCompositeExtract, t->t_i32, 2, size, 1));
    SpvId ox = emit(t, SpvOpConvertSToF, t->t_f32, 1, emit(t, SpvOpCompositeExtract, t->t_i32, 2, offset, 0));
    SpvId oy = emit(t, SpvOpConvertSToF, t->t_f32, 1, emit(t, SpvOpCompositeExtract, t->t_i32, 2, offset, 1));
    SpvId c[3];
    for (uint32_t i = 0; i < ncoord; i++) c[i] = emit(t, SpvOpCompositeExtract, t->t_f32, 2, coord, i);
    c[0] = emit(t, SpvOpFAdd, t->t_f32, 2, c[0], emit(t, SpvOpFDiv, t->t_f32, 2, ox, sx));
    if (type != 12)  // a 1D array's second coordinate is the slice
        c[1] = emit(t, SpvOpFAdd, t->t_f32, 2, c[1], emit(t, SpvOpFDiv, t->t_f32, 2, oy, sy));
    if (type == 10) {
        SpvId sz = emit(t, SpvOpConvertSToF, t->t_f32, 1, emit(t, SpvOpCompositeExtract, t->t_i32, 2, size, 2));
        SpvId oz = emit(t, SpvOpConvertSToF, t->t_f32, 1, emit(t, SpvOpCompositeExtract, t->t_i32, 2, offset, 2));
        c[2] = emit(t, SpvOpFAdd, t->t_f32, 2, c[2], emit(t, SpvOpFDiv, t->t_f32, 2, oz, sz));
    }
    return ncoord == 2 ? emit(t, SpvOpCompositeConstruct, t->t_v2f, 2, c[0], c[1])
                       : emit(t, SpvOpCompositeConstruct, t->t_v3f, 3, c[0], c[1], c[2]);
}
// (u, v) on cube face f, with the face's axis at +-major: a direction vector.
static void cube_dir(T* t, SpvId f, SpvId u, SpvId v, float major, SpvId out[3]) {
    SpvId nu = fneg(t, u), nv = fneg(t, v), p1 = kf(t, major), n1 = kf(t, -major);
    SpvId X[6] = {p1, n1, u, u, u, nu}, Y[6] = {nv, nv, p1, n1, nv, nv}, Z[6] = {nu, u, v, nv, p1, n1};
    out[0] = X[5]; out[1] = Y[5]; out[2] = Z[5];
    for (int k = 4; k >= 0; k--) {
        SpvId is = emit(t, SpvOpFOrdEqual, t->t_bool, 2, f, kf(t, (float)k));
        out[0] = sel(t, t->t_f32, is, X[k], out[0]);
        out[1] = sel(t, t->t_f32, is, Y[k], out[1]);
        out[2] = sel(t, t->t_f32, is, Z[k], out[2]);
    }
}
// The _c comparison: 1.0 where "ref FUNC texel" holds. The S#'s DEPTH_COMPARE_FUNC bits are exactly
// which of <, ==, > pass (0 never ... 7 always), as shadPS4 maps them to the Vulkan compare ops.
static SpvId depth_pass(T* t, SpvId func, SpvId ref, SpvId texel) {
    SpvId lt = b2u(t, emit(t, SpvOpFOrdLessThan, t->t_bool, 2, ref, texel));
    SpvId eq = b2u(t, emit(t, SpvOpFOrdEqual, t->t_bool, 2, ref, texel));
    SpvId gt = b2u(t, emit(t, SpvOpFOrdGreaterThan, t->t_bool, 2, ref, texel));
    SpvId bits = emit(t, SpvOpBitwiseOr, t->t_u32, 2, lt, emit(t, SpvOpShiftLeftLogical, t->t_u32, 2, eq, t->c1));
    bits = emit(t, SpvOpBitwiseOr, t->t_u32, 2, bits, emit(t, SpvOpShiftLeftLogical, t->t_u32, 2, gt, ku(t, 2)));
    SpvId hit = emit(t, SpvOpINotEqual, t->t_bool, 2, emit(t, SpvOpBitwiseAnd, t->t_u32, 2, bits, func), t->c0);
    return sel(t, t->t_f32, hit, t->cf1, t->cf0);
}

// Compared sample. The renderer's images are colour images, so the comparison is made here: a point filtered
// S# compares the texel `point` sampled; a bilinear one compares four texels and weighs the results.
// shortcut: the four texels are the base level's (core gather takes no LOD); matters only for mipped bilinear ones.
static SpvId shadow(T* t, unsigned ssamp, SpvId img, SpvId si, SpvId point, SpvId ref, SpvId coord, SpvId u, SpvId v, uint32_t type) {
    SpvId func = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, sget(t, ssamp), ku(t, 12), ku(t, 3));
    SpvId one = depth_pass(t, func, ref, emit(t, SpvOpCompositeExtract, t->t_f32, 2, point, 0));
    SpvId quad = emit(t, SpvOpImageGather, t->t_v4f, 3, si, coord, t->c0);
    SpvId p[4];
    for (int i = 0; i < 4; i++) p[i] = depth_pass(t, func, ref, emit(t, SpvOpCompositeExtract, t->t_f32, 2, quad, i));
    int arr = type == 13;
    SpvId size = emit(t, SpvOpImageQuerySizeLod, arr ? t->t_v3i : t->t_v2i, 2, img, ki(t, 0));
    SpvId w[2], c[2] = {u, v};
    for (int i = 0; i < 2; i++) {
        SpvId s = emit(t, SpvOpConvertSToF, t->t_f32, 1, emit(t, SpvOpCompositeExtract, t->t_i32, 2, size, i));
        w[i] = ext(t, t->t_f32, GLSLFract, 1, emit(t, SpvOpFSub, t->t_f32, 2, emit(t, SpvOpFMul, t->t_f32, 2, c[i], s), kf(t, 0.5f)));
    }
    // gather order: (i0,j1) (i1,j1) (i1,j0) (i0,j0)
#define MIX(a, b, f) emit(t, SpvOpFAdd, t->t_f32, 2, a, emit(t, SpvOpFMul, t->t_f32, 2, emit(t, SpvOpFSub, t->t_f32, 2, b, a), f))
    SpvId top = MIX(p[3], p[2], w[0]), bottom = MIX(p[0], p[1], w[0]), pcf = MIX(top, bottom, w[1]);
#undef MIX
    SpvId bilinear = emit(t, SpvOpBitwiseAnd, t->t_u32, 2, emit(t, SpvOpShiftRightLogical, t->t_u32, 2, sget(t, ssamp + 2), ku(t, 20)),
                          ku(t, 5));  // XY_MAG_FILTER or XY_MIN_FILTER says bilinear
    SpvId r = sel(t, t->t_f32, emit(t, SpvOpINotEqual, t->t_bool, 2, bilinear, t->c0), pcf, one);
    return emit(t, SpvOpCompositeConstruct, t->t_v4f, 4, r, r, r, t->cf1);
}

// image_get_resinfo: integer width, height, depth or layers, and mip levels of the LOD in the address register
static void do_resinfo(T* t, SpvId img, uint32_t type, unsigned dmask, unsigned va, unsigned vdata) {
    // what a 1D (array) or cube resource reports in the other fields is left unhandled
    int has_h = type != 8 && type != 12, has_d = type == 10 || type == 13;
    if (((dmask & 2) && !has_h) || ((dmask & 4) && !has_d)) { unsupported(t, "image_get_resinfo(dim)"); return; }
    uint32_t n = type == 8 ? 1 : type == 10 || type == 13 ? 3 : 2;
    SpvId szt = n == 1 ? t->t_i32 : n == 2 ? t->t_v2i : t->t_v3i;
    SpvId size = emit(t, SpvOpImageQuerySizeLod, szt, 2, img, I(t, ld(t, vreg(t, va))));
    unsigned k = 0;
    for (unsigned i = 0; i < 4; i++) {
        if (!(dmask & (1u << i))) continue;
        SpvId c = i == 3 ? emit(t, SpvOpImageQueryLevels, t->t_i32, 1, img)
                  : n == 1 ? size : emit(t, SpvOpCompositeExtract, t->t_i32, 2, size, i);
        vset(t, vdata + k++, UI(t, c));
    }
}

enum { VK_UNDEF = 0, VK_INT = 1, VK_FLOAT = 2, VK_OTHER = 3 };

static int str_ends_with(const char* s, const char* suf) {
    size_t ls = strlen(s), lf = strlen(suf);
    return ls >= lf && !strcmp(s + ls - lf, suf);
}

static int is_float_bitmask_lit(uint32_t lit) {
    return lit == 0x7fffffffu || lit == 0x80000000u || lit == 0x7f800000u;
}

static uint8_t valu_result_kind(const Valu* v, const uint8_t kind[256]) {
    const char* nm = v->nm;
    if (!nm) return VK_OTHER;
    if (!strcmp(nm, "v_mov_b32")) {
        if (v->abs || v->neg || v->clamp || v->omod) return VK_FLOAT;
        if (v->src[0] >= 256 && v->src[0] < 512) return kind[v->src[0] - 256];
        if (v->src[0] >= 129 && v->src[0] <= 208) return VK_INT;
        if (v->src[0] >= 240 && v->src[0] <= 248) return VK_FLOAT;
        if (v->src[0] == 255) {
            if ((v->lit & 0x7f800000u) == 0 && v->lit != 0) return VK_INT;
            uint32_t exp = (v->lit >> 23) & 0xffu;
            if (exp >= 0x60u && exp <= 0xa0u) return VK_FLOAT;
        }
        return VK_OTHER;
    }
    if (!strcmp(nm, "v_cndmask_b32")) {
        uint8_t k0 = (v->src[0] >= 256 && v->src[0] < 512) ? kind[v->src[0] - 256] : VK_OTHER;
        uint8_t k1 = (v->src[1] >= 256 && v->src[1] < 512) ? kind[v->src[1] - 256] : VK_OTHER;
        return (k0 == k1 && (k0 == VK_INT || k0 == VK_FLOAT)) ? k0 : VK_OTHER;
    }
    if (!strncmp(nm, "v_cvt_i32_", 10) || !strncmp(nm, "v_cvt_u32_", 10) ||
        !strncmp(nm, "v_cvt_rpi_i32", 13) || !strncmp(nm, "v_cvt_flr_i32", 13))
        return VK_INT;
    if (!strncmp(nm, "v_cvt_f32_", 10) || !strncmp(nm, "v_cvt_f16_", 10) ||
        !strncmp(nm, "v_cvt_pkrtz_f16", 15) || !strncmp(nm, "v_cube", 6))
        return VK_FLOAT;
    if (str_ends_with(nm, "_f32") || str_ends_with(nm, "_f16") ||
        !strncmp(nm, "v_rcp_", 6) || !strncmp(nm, "v_rsq_", 6) || !strncmp(nm, "v_sqrt_", 7) ||
        !strncmp(nm, "v_exp_", 6) || !strncmp(nm, "v_log_", 6) || !strncmp(nm, "v_sin_", 6) ||
        !strncmp(nm, "v_cos_", 6) || !strncmp(nm, "v_floor_", 8) || !strncmp(nm, "v_ceil_", 7) ||
        !strncmp(nm, "v_trunc_", 8) || !strncmp(nm, "v_fract_", 8) || !strncmp(nm, "v_rndne_", 8))
        return VK_FLOAT;
    if (!strcmp(nm, "v_and_b32") || !strcmp(nm, "v_or_b32") || !strcmp(nm, "v_xor_b32")) {
        if ((v->src[0] == 255 || v->src[1] == 255) && is_float_bitmask_lit(v->lit))
            return VK_FLOAT;
        return VK_INT;
    }
    if (str_ends_with(nm, "_i32") || str_ends_with(nm, "_u32") ||
        str_ends_with(nm, "_u24") || str_ends_with(nm, "_i24") ||
        !strncmp(nm, "v_bfe_", 6) || !strncmp(nm, "v_bfi_", 6) ||
        !strncmp(nm, "v_lshr", 6) || !strncmp(nm, "v_lshl", 6) || !strncmp(nm, "v_ashr", 6) ||
        !strncmp(nm, "v_mbcnt_", 8) || !strncmp(nm, "v_ffbh_", 7) || !strncmp(nm, "v_ffbl_", 7) ||
        !strncmp(nm, "v_bcnt_", 7) || !strcmp(nm, "v_not_b32") || !strcmp(nm, "v_bfrev_b32"))
        return VK_INT;
    return VK_OTHER;
}

static int valu_writes_vgpr(const GcnInst* g, const Valu* v) {
    if (g->enc == GCN_VOPC) return 0;
    if (g->enc == GCN_VOP3 && g->op < 256) return 0;
    if (v->nm && (!strcmp(v->nm, "v_readlane_b32") || !strcmp(v->nm, "v_readfirstlane_b32"))) return 0;
    return 1;
}

static int valu_reads_dst(const Valu* v) {
    return v->nm && (!strcmp(v->nm, "v_mac_f32") || !strcmp(v->nm, "v_mac_legacy_f32") ||
                     !strcmp(v->nm, "v_madmk_f32") || !strcmp(v->nm, "v_madak_f32"));
}

static int valu_nsrc(const GcnInst* g) {
    if (g->enc == GCN_VOP1) return 1;
    if (g->enc == GCN_VOP2 || g->enc == GCN_VOPC) return 2;
    return 3;
}

static int valu_consumer_is_int(const Valu* v) {
    const char* nm = v->nm;
    if (!nm) return -1;
    if (!strcmp(nm, "v_cvt_f32_i32") || !strcmp(nm, "v_bfe_i32") ||
        !strncmp(nm, "v_ashr", 6) || !strcmp(nm, "v_min_i32") || !strcmp(nm, "v_max_i32") ||
        !strcmp(nm, "v_min3_i32") || !strcmp(nm, "v_max3_i32") || !strcmp(nm, "v_med3_i32"))
        return 2;
    if ((!strncmp(nm, "v_cmp_", 6) || !strncmp(nm, "v_cmpx_", 7)) && str_ends_with(nm, "_i32"))
        return 2;
    if (!strcmp(nm, "v_cvt_f32_u32") || !strncmp(nm, "v_cvt_f32_ubyte", 15) ||
        !strcmp(nm, "v_bfe_u32") || !strcmp(nm, "v_bfi_b32") ||
        !strncmp(nm, "v_lshr", 6) || !strncmp(nm, "v_lshl", 6) ||
        !strcmp(nm, "v_min_u32") || !strcmp(nm, "v_max_u32") ||
        !strcmp(nm, "v_min3_u32") || !strcmp(nm, "v_max3_u32") || !strcmp(nm, "v_med3_u32") ||
        !strcmp(nm, "v_mul_lo_u32") || !strcmp(nm, "v_mul_u32_u24") || !strcmp(nm, "v_mad_u32_u24") ||
        !strcmp(nm, "v_add_i32") || !strcmp(nm, "v_sub_i32") || !strcmp(nm, "v_subrev_i32") ||
        !strcmp(nm, "v_not_b32") || !strcmp(nm, "v_bfrev_b32"))
        return 1;
    if ((!strncmp(nm, "v_cmp_", 6) || !strncmp(nm, "v_cmpx_", 7)) && str_ends_with(nm, "_u32"))
        return 1;
    if (!strcmp(nm, "v_and_b32") || !strcmp(nm, "v_or_b32") || !strcmp(nm, "v_xor_b32")) {
        if ((v->src[0] == 255 || v->src[1] == 255) && is_float_bitmask_lit(v->lit))
            return 0;
        return 1;
    }
    if (str_ends_with(nm, "_f32") || str_ends_with(nm, "_f16") ||
        !strncmp(nm, "v_cvt_u32_f32", 13) || !strncmp(nm, "v_cvt_i32_f32", 13) ||
        !strncmp(nm, "v_cvt_f16_f32", 13) || !strncmp(nm, "v_cvt_pkrtz_f16", 15))
        return 0;
    return -1;
}

static unsigned popcount4(unsigned m) {
    return ((m >> 0) & 1u) + ((m >> 1) & 1u) + ((m >> 2) & 1u) + ((m >> 3) & 1u);
}

static int inst_reads_vgpr(const GcnInst* g, unsigned reg) {
    switch (g->enc) {
    case GCN_VOP1: case GCN_VOP2: case GCN_VOP3: case GCN_VOPC: {
        Valu v;
        decode_valu(g, &v);
        if (v.nm && !strncmp(v.nm, "v_movrel", 8)) return 1;
        int is64 = v.nm && (str_ends_with(v.nm, "_f64") || str_ends_with(v.nm, "_b64") ||
                            str_ends_with(v.nm, "_u64") || str_ends_with(v.nm, "_i64"));
        int ns = valu_nsrc(g);
        for (int k = 0; k < ns; k++) {
            if (v.src[k] == 256u + reg) return 1;
            if (is64 && reg > 0u && v.src[k] == 256u + reg - 1u) return 1;
        }
        if (valu_reads_dst(&v) && v.dst == reg) return 1;
        return 0;
    }
    case GCN_VINTRP:
        return (g->w0 & 0xffu) == reg || (g->op == 1 && (((g->w0 >> 18) & 0xffu) == reg));
    case GCN_MUBUF: case GCN_MTBUF: {
        unsigned vaddr = g->w1 & 0xffu, vdata = (g->w1 >> 8) & 0xffu;
        int offen = (int)((g->w0 >> 12) & 1u), idxen = (int)((g->w0 >> 13) & 1u);
        if ((offen || idxen) && reg == vaddr) return 1;
        if (offen && idxen && reg == vaddr + 1u) return 1;
        const char* nm = gcn_op_name(g->enc, g->op);
        if (nm && (strstr(nm, "store") || strstr(nm, "atomic"))) {
            if (reg >= vdata && reg < vdata + 4u) return 1;
        }
        return 0;
    }
    case GCN_MIMG: {
        unsigned vaddr = g->w1 & 0xffu, vdata = (g->w1 >> 8) & 0xffu;
        if (reg >= vaddr && reg < vaddr + 10u) return 1;
        const char* nm = gcn_op_name(g->enc, g->op);
        if (nm && (!strncmp(nm, "image_store", 11) || !strncmp(nm, "image_atomic", 12))) {
            unsigned n = popcount4((g->w0 >> 8) & 15u);
            if (reg >= vdata && reg < vdata + (n ? n : 1u)) return 1;
        }
        return 0;
    }
    case GCN_EXP: {
        unsigned en = g->w0 & 0xfu;
        for (unsigned k = 0; k < 4u; k++)
            if ((en & (1u << k)) && (((g->w1 >> (k * 8u)) & 0xffu) == reg)) return 1;
        return 0;
    }
    case GCN_DS: {
        unsigned addr = g->w1 & 0xffu, d0 = (g->w1 >> 8) & 0xffu, d1 = (g->w1 >> 16) & 0xffu;
        if (reg == addr || reg == d0 || reg == d1) return 1;
        const char* nm = gcn_op_name(g->enc, g->op);
        if (nm && (strstr(nm, "b64") || strstr(nm, "b128") || strstr(nm, "2b32"))) {
            unsigned w = strstr(nm, "b128") ? 4u : 2u;
            if ((reg >= d0 && reg < d0 + w) || (reg >= d1 && reg < d1 + w)) return 1;
        }
        return 0;
    }
    default:
        return 0;
    }
}

static int inst_vgpr_writes(const GcnInst* g, const uint8_t kind[256],
                            unsigned* base_out, unsigned* count_out, uint8_t* wkind_out, int* single_out) {
    *base_out = 0; *count_out = 0; *wkind_out = VK_OTHER; *single_out = 0;
    switch (g->enc) {
    case GCN_VOP1: case GCN_VOP2: case GCN_VOP3: case GCN_VOPC: {
        Valu v;
        decode_valu(g, &v);
        if (!valu_writes_vgpr(g, &v)) return 0;
        *base_out = v.dst;
        *count_out = 1;
        *wkind_out = valu_result_kind(&v, kind);
        *single_out = 1;
        return 1;
    }
    case GCN_VINTRP:
        *base_out = (g->w0 >> 18) & 0xffu;
        *count_out = 1;
        *wkind_out = VK_FLOAT;
        *single_out = 1;
        return 1;
    case GCN_MUBUF: case GCN_MTBUF: {
        const char* nm = gcn_op_name(g->enc, g->op);
        if (!nm || !strstr(nm, "load")) return 0;
        unsigned vdata = (g->w1 >> 8) & 0xffu;
        unsigned n = strstr(nm, "xyzw") || strstr(nm, "x4") ? 4u
                   : strstr(nm, "xyz") || strstr(nm, "x3") ? 3u
                   : strstr(nm, "xy") || strstr(nm, "x2") ? 2u : 1u;
        *base_out = vdata;
        *count_out = n;
        *wkind_out = strstr(nm, "format") ? VK_FLOAT : VK_OTHER;
        *single_out = (n == 1u);
        return 1;
    }
    case GCN_MIMG: {
        const char* nm = gcn_op_name(g->enc, g->op);
        if (nm && !strncmp(nm, "image_store", 11)) return 0;
        unsigned vdata = (g->w1 >> 8) & 0xffu;
        unsigned n = popcount4((g->w0 >> 8) & 15u);
        if (!n) n = 1;
        *base_out = vdata;
        *count_out = n;
        *wkind_out = (nm && !strcmp(nm, "image_get_resinfo")) ? VK_INT : VK_FLOAT;
        *single_out = (n == 1u);
        return 1;
    }
    case GCN_DS: {
        const char* nm = gcn_op_name(g->enc, g->op);
        if (!nm || !strstr(nm, "read")) return 0;
        unsigned vdst = (g->w1 >> 24) & 0xffu;
        unsigned n = strstr(nm, "b128") ? 4u : (strstr(nm, "b64") || strstr(nm, "2b32")) ? 2u : 1u;
        *base_out = vdst;
        *count_out = n;
        *wkind_out = VK_OTHER;
        *single_out = (n == 1u);
        return 1;
    }
    default:
        return 0;
    }
}

static int inst_writes_sgpr_range(const GcnInst* g, unsigned lo, unsigned hi) {
    unsigned sd = 255, n = 0;
    switch (g->enc) {
    case GCN_SOP1: sd = (g->w0 >> 16) & 0x7fu; n = (g->op <= 3u || g->op == 5u) ? 2u : 1u; break;
    case GCN_SOP2: sd = (g->w0 >> 16) & 0x7fu; n = 2u; break;
    case GCN_SOPK: sd = (g->w0 >> 16) & 0x7fu; n = 1u; break;
    case GCN_SMRD:
        sd = (g->w0 >> 15) & 0x7fu;
        n = g->op == 0 ? 1u : g->op == 1 ? 2u : g->op == 2 ? 4u : g->op == 3 ? 8u : g->op == 4 ? 16u : 8u;
        break;
    default: return 0;
    }
    return sd < hi && sd + n > lo;
}

static int vgpr_dead_after_mimg(const T* t, int cur_blk, int blk_end, unsigned r_z,
                                const uint8_t kind[256]) {
    int exec_changed = 0;
    for (int j = t->cur_i + 1; j < blk_end; j++) {
        const GcnInst* g = &t->insts[j].in;
        if (inst_reads_vgpr(g, r_z)) return 0;
        if (inst_writes_sgpr_range(g, 126u, 128u)) exec_changed = 1;
        unsigned wb, wc; uint8_t wk; int ws;
        if (!exec_changed && inst_vgpr_writes(g, kind, &wb, &wc, &wk, &ws) && r_z >= wb && r_z < wb + wc)
            return 1;
    }
    if (cur_blk < 0 || cur_blk >= t->nblocks) return 0;
    if (t->blk[cur_blk].term == TERM_END) return 1;
    uint8_t vis[MAX_BLOCKS] = {0};
    int q[MAX_BLOCKS], qh = 0, qt = 0;
    for (int k = 0; k < t->blk[cur_blk].nsucc; k++) {
        int s = t->blk[cur_blk].succ[k];
        if (s >= 0 && s < t->nblocks && !vis[s]) { vis[s] = 1; q[qt++] = s; }
    }
    uint8_t dummy[256] = {0};
    while (qh < qt) {
        int sb = q[qh++];
        int sb_end = t->blk[sb].term_i >= 0 ? t->blk[sb].term_i : t->blk[sb].end;
        int exec_all = (int)t->blk[sb].exec_state_in.exec_all_ones;
        int killed = 0;
        for (int j = t->blk[sb].start; j < sb_end; j++) {
            if (j == t->cur_i) continue;
            const GcnInst* g = &t->insts[j].in;
            if (inst_reads_vgpr(g, r_z)) return 0;
            if (inst_writes_sgpr_range(g, 126u, 128u)) exec_all = 0;
            unsigned wb, wc; uint8_t wk; int ws;
            if (exec_all && inst_vgpr_writes(g, dummy, &wb, &wc, &wk, &ws) && r_z >= wb && r_z < wb + wc) {
                killed = 1;
                break;
            }
        }
        if (!killed) {
            for (int k = 0; k < t->blk[sb].nsucc; k++) {
                int s = t->blk[sb].succ[k];
                if (s >= 0 && s < t->nblocks && !vis[s]) { vis[s] = 1; q[qt++] = s; }
            }
        }
    }
    return 1;
}

// Static T# dimension (Dim1D/Dim3D) and numeric class (UINT/SINT) inference when no live T#
// descriptor is available during load-time precompilation. Never overrides live desc().
static void infer_mimg_format(const T* t, unsigned srsrc, int is_load, int gather, int is_sample,
                              unsigned da, unsigned vaddr, unsigned vdata, unsigned dmask,
                              const char* nm, int* out_type, int* out_is_int) {
    if (!t->insts || t->cur_i < 0 || t->cur_i >= t->ninst) return;
    int cur_blk = -1, blk_start = 0, blk_end = t->ninst;
    for (int b = 0; b < t->nblocks; b++) {
        if (t->cur_i >= t->blk[b].start && t->cur_i < t->blk[b].end) {
            cur_blk = b;
            blk_start = t->blk[b].start;
            blk_end = t->blk[b].term_i >= 0 ? t->blk[b].term_i : t->blk[b].end;
            break;
        }
    }

    unsigned ncomp = popcount4(dmask);
    if (!ncomp) ncomp = 1;

    // 1. Static UINT/SINT inference for image_load from its first non-copy consumer in this block.
    if (is_load && !*out_is_int) {
        uint8_t tracked[256] = {0};
        for (unsigned k = 0; k < ncomp && vdata + k < 256u; k++) tracked[vdata + k] = 1;
        for (int i = t->cur_i + 1; i < blk_end; i++) {
            const GcnInst* g = &t->insts[i].in;
            if (g->enc == GCN_VOP1 || g->enc == GCN_VOP2 || g->enc == GCN_VOP3 || g->enc == GCN_VOPC) {
                Valu v;
                decode_valu(g, &v);
                if (v.nm && !strcmp(v.nm, "v_mov_b32") && !v.abs && !v.neg && !v.clamp && !v.omod) {
                    uint8_t tr = (v.src[0] >= 256u && v.src[0] < 512u) ? tracked[v.src[0] - 256u] : 0;
                    tracked[v.dst & 255u] = tr;
                    continue;
                }
                int reads_tr = 0;
                int ns = valu_nsrc(g);
                for (int k = 0; k < ns; k++)
                    if (v.src[k] >= 256u && v.src[k] < 512u && tracked[v.src[k] - 256u]) reads_tr = 1;
                if (valu_reads_dst(&v) && tracked[v.dst & 255u]) reads_tr = 1;
                if (reads_tr) {
                    if (v.nm && !strcmp(v.nm, "v_cndmask_b32")) {
                        tracked[v.dst & 255u] = 1;
                        continue;
                    }
                    int cls = valu_consumer_is_int(&v);
                    if (cls >= 0) {
                        *out_is_int = cls;
                        break;
                    }
                }
                if (valu_writes_vgpr(g, &v)) tracked[v.dst & 255u] = 0;
            } else if (g->enc == GCN_EXP) {
                unsigned en = g->w0 & 0xfu;
                for (unsigned k = 0; k < 4u; k++) {
                    if ((en & (1u << k)) && tracked[(g->w1 >> (k * 8u)) & 0xffu]) {
                        *out_is_int = 0;
                        i = blk_end;
                        break;
                    }
                }
            } else {
                unsigned wb, wc; uint8_t wk; int ws;
                uint8_t dummy[256] = {0};
                if (inst_vgpr_writes(g, dummy, &wb, &wc, &wk, &ws)) {
                    for (unsigned k = 0; k < wc && wb + k < 256u; k++) tracked[wb + k] = 0;
                }
            }
        }
    }

    if (*out_type || da) return;

    // 2. Static Dim1D (type 8) / Dim3D (type 10) inference from coordinate VGPR liveness & types.
    unsigned n_prefix = 0;
    int has_d = 0, has_tail = 0;
    if (!is_load) {
        const char* mods = nm + (gather ? 13 : is_sample ? 12 : strlen(nm));
        int has_o = strstr(mods, "_o") != NULL && mods[strlen(mods) - 1] == 'o';
        const char* cpos = strstr(mods, "_c");
        int has_c = cpos && strncmp(cpos, "_cl", 3) != 0 && strncmp(cpos, "_cd", 3) != 0;
        int has_b = strstr(mods, "_b") != NULL;
        has_d = strstr(mods, "_d") != NULL || strstr(mods, "_cd") != NULL;
        int has_l = strstr(mods, "_l") != NULL && !strstr(mods, "_lz");
        int has_cl = strstr(mods, "_cl") != NULL;
        has_tail = has_l || has_cl;
        n_prefix = (unsigned)has_o + (unsigned)has_b + (unsigned)has_c + (has_d ? 4u : 0u);
    } else {
        has_tail = !strcmp(nm, "image_load_mip");
    }
    unsigned coord_va = vaddr + n_prefix;

    uint8_t ever_written[256] = {0};
    uint8_t entry_vgpr[256] = {0};
    uint8_t from_fetch[256] = {0};
    uint8_t kind[256] = {0};
    uint8_t is_zero[256] = {0};
    uint8_t s_is_zero[128] = {0};
    uint8_t def_vmov_vgpr[256] = {0};
    int single_def_idx[256];
    uint8_t used_since_def[256] = {0};
    for (int r = 0; r < 256; r++) single_def_idx[r] = -1;

    if (t->ps) {
        uint32_t ena = t->in->ps_input_addr ? t->in->ps_input_addr : t->in->ps_input_ena;
        static const uint8_t cnt[16] = {2, 2, 2, 3, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1};
        unsigned v = 0;
        for (int b = 0; b < 8; b++) if (ena & (1u << b)) v += cnt[b];
        for (unsigned r = 0; r < v && r < 256u; r++) { ever_written[r] = entry_vgpr[r] = 1; kind[r] = VK_FLOAT; }
        for (int b = 8; b < 12; b++) {
            if (!(ena & (1u << b))) continue;
            if (v < 256u) { ever_written[v] = entry_vgpr[v] = 1; kind[v] = VK_FLOAT; v++; }
        }
        if ((ena & (1u << 12)) && v < 256u) { ever_written[v] = entry_vgpr[v] = 1; kind[v] = VK_INT; }
    } else if (t->cs) {
        ever_written[0] = ever_written[1] = ever_written[2] = 1;
        entry_vgpr[0] = entry_vgpr[1] = entry_vgpr[2] = 1;
        kind[0] = kind[1] = kind[2] = VK_INT;
    } else {
        ever_written[0] = ever_written[3] = 1;
        entry_vgpr[0] = entry_vgpr[3] = 1;
        kind[0] = kind[3] = VK_INT;
    }

    if (blk_start > 0) {
        uint8_t dummy[256] = {0};
        for (int i = 0; i < t->ninst; i++) {
            if (i == t->cur_i) continue;
            unsigned wb, wc; uint8_t wk; int ws;
            if (inst_vgpr_writes(&t->insts[i].in, dummy, &wb, &wc, &wk, &ws)) {
                for (unsigned k = 0; k < wc && wb + k < 256u; k++) {
                    unsigned r = wb + k;
                    if (i < blk_start || i >= blk_end) {
                        ever_written[r] = 1;
                        kind[r] = VK_OTHER;
                        if (t->insts[i].fetch) from_fetch[r] = 1;
                        else from_fetch[r] = 0;
                    }
                }
            }
        }
    }
    for (int i = blk_start; i < t->cur_i; i++) {
        const GcnInst* g = &t->insts[i].in;
        for (unsigned r = coord_va; r < coord_va + 4u && r < 256u; r++)
            if (single_def_idx[r] >= blk_start && inst_reads_vgpr(g, r)) used_since_def[r] = 1;
        if (g->enc == GCN_SOP1 || g->enc == GCN_SOP2 || g->enc == GCN_SOPK || g->enc == GCN_SMRD) {
            unsigned sd = 255u, sn = 0;
            if (g->enc == GCN_SOP1) {
                sd = (g->w0 >> 16) & 0x7fu;
                sn = (g->op <= 3u || g->op == 5u) ? 2u : 1u;
                const char* snm = gcn_op_name(GCN_SOP1, g->op);
                if (snm && !strcmp(snm, "s_mov_b32") && sd < 128u) {
                    unsigned ss = g->w0 & 0xffu;
                    s_is_zero[sd] = (ss == 128u || (ss == 255u && g->literal == 0u)) ? 1u
                                  : (ss < 128u ? s_is_zero[ss] : 0u);
                    sn = 0;
                }
            } else if (g->enc == GCN_SOPK) {
                sd = (g->w0 >> 16) & 0x7fu;
                sn = 1u;
                const char* snm = gcn_op_name(GCN_SOPK, g->op);
                if (snm && !strcmp(snm, "s_movk_i32") && sd < 128u) {
                    s_is_zero[sd] = ((g->w0 & 0xffffu) == 0u) ? 1u : 0u;
                    sn = 0;
                }
            } else if (g->enc == GCN_SOP2) {
                sd = (g->w0 >> 16) & 0x7fu;
                sn = 2u;
            } else {
                sd = (g->w0 >> 15) & 0x7fu;
                sn = g->op == 0 ? 1u : g->op == 1 ? 2u : g->op == 2 ? 4u : g->op == 3 ? 8u : g->op == 4 ? 16u : 8u;
            }
            for (unsigned k = 0; k < sn && sd + k < 128u; k++) s_is_zero[sd + k] = 0;
        }
        unsigned wb, wc; uint8_t wk; int ws;
        if (inst_vgpr_writes(g, kind, &wb, &wc, &wk, &ws)) {
            uint8_t z = 0, mv_v = 0;
            if (ws && (g->enc == GCN_VOP1 || g->enc == GCN_VOP3)) {
                Valu v;
                decode_valu(g, &v);
                if (v.nm && !strcmp(v.nm, "v_mov_b32") && !v.abs && !v.neg && !v.clamp && !v.omod) {
                    if (v.src[0] == 128u || (v.src[0] == 255u && v.lit == 0u)) z = 1;
                    else if (v.src[0] < 128u) z = s_is_zero[v.src[0]];
                    else if (v.src[0] >= 256u && v.src[0] < 512u) {
                        z = is_zero[v.src[0] - 256u];
                        mv_v = !z;
                    }
                }
            }
            for (unsigned k = 0; k < wc && wb + k < 256u; k++) {
                unsigned r = wb + k;
                ever_written[r] = 1;
                from_fetch[r] = t->insts[i].fetch ? 1 : 0;
                kind[r] = wk;
                is_zero[r] = z;
                def_vmov_vgpr[r] = mv_v;
                single_def_idx[r] = ws ? i : -1;
                used_since_def[r] = 0;
            }
        }
    }

    // Sub-rule D1: Dim1D (type 8)
    unsigned r_need2d = has_tail ? (coord_va + 2u) : (coord_va + 1u);
    if ((!t->ps || t->in->ps_input_ena || t->in->ps_input_addr) &&
        coord_va < 256u && ever_written[coord_va] && (r_need2d >= 256u || !ever_written[r_need2d])) {
        *out_type = 8;
        return;
    }
    if (is_load && coord_va < 256u && r_need2d < 256u && kind[coord_va] != VK_FLOAT &&
        (kind[r_need2d] == VK_FLOAT || (!from_fetch[coord_va] && from_fetch[r_need2d]))) {
        *out_type = 8;
        return;
    }
    if (is_load && has_tail && !t->cs && coord_va + 2u < 256u && is_zero[coord_va + 1u] &&
        ((!t->ps && !is_zero[coord_va + 2u]) || (is_zero[coord_va] && is_zero[coord_va + 2u]))) {
        *out_type = 8;
        return;
    }
    if (!is_load && !has_tail && !has_d && coord_va + 1u < 256u &&
        kind[coord_va] == VK_FLOAT && kind[coord_va + 1u] == VK_INT) {
        *out_type = 8;
        return;
    }
    if (is_load) {
        unsigned max_step = has_tail ? 2u : 1u;
        uint8_t dummy[256] = {0};
        for (int dir = -1; dir <= 1; dir += 2) {
            uint8_t written[256] = {0};
            if (dir > 0) {
                for (unsigned k = 0; k < ncomp && vdata + k < 256u; k++) written[vdata + k] = 1;
            }
            for (int i = t->cur_i + dir; i >= blk_start && i < blk_end; i += dir) {
                const GcnInst* g = &t->insts[i].in;
                if (inst_writes_sgpr_range(g, srsrc, srsrc + 8u)) break;
                if (g->enc == GCN_MIMG) {
                    unsigned oda = (g->w0 >> 14) & 1u;
                    unsigned osr = ((g->w1 >> 16) & 0x1fu) * 4u;
                    const char* onm = gcn_op_name(GCN_MIMG, g->op);
                    if (!oda && osr == srsrc && onm) {
                        int o_load = !strcmp(onm, "image_load") || !strcmp(onm, "image_load_mip");
                        int o_tail = !strcmp(onm, "image_load_mip");
                        if (o_load && o_tail == has_tail) {
                            unsigned ova = g->w1 & 0xffu;
                            unsigned diff = ova > coord_va ? (ova - coord_va) : (coord_va - ova);
                            if (diff >= 1u && diff <= max_step) {
                                unsigned ov_lo = ova > coord_va ? ova : coord_va;
                                unsigned ov_hi = (ova < coord_va ? ova : coord_va) + (has_tail ? 2u : 1u);
                                int overlap_clean = !(has_tail && diff == 2u && ov_lo < 256u && is_zero[ov_lo]);
                                unsigned ovdata = (g->w1 >> 8) & 0xffu;
                                unsigned oncomp = popcount4((g->w0 >> 8) & 15u);
                                if (!oncomp) oncomp = 1;
                                for (unsigned r = ov_lo; r <= ov_hi && r < 256u && overlap_clean; r++) {
                                    if (written[r]) overlap_clean = 0;
                                    if (dir < 0 && r >= ovdata && r < ovdata + oncomp) overlap_clean = 0;
                                }
                                if (overlap_clean) {
                                    *out_type = 8;
                                    return;
                                }
                            }
                        }
                    }
                }
                unsigned wb, wc; uint8_t wk; int ws;
                if (inst_vgpr_writes(g, dummy, &wb, &wc, &wk, &ws)) {
                    for (unsigned k = 0; k < wc && wb + k < 256u; k++) written[wb + k] = 1;
                }
            }
        }
    }

    // Sub-rule D2: Dim3D (type 10) via CFG-wide dead-after-MIMG single-dst proof on coord_va + 2 (+3 if tail).
    if (!is_load && !has_d) {
        unsigned r_z = has_tail ? (coord_va + 3u) : (coord_va + 2u);
        if (r_z < 256u && ever_written[coord_va] && ever_written[coord_va + 1u]) {
            if (single_def_idx[r_z] >= blk_start && !used_since_def[r_z] &&
                (kind[r_z] == VK_FLOAT ||
                 (kind[r_z] == VK_OTHER && def_vmov_vgpr[r_z]) ||
                 (has_tail && is_zero[r_z]))) {
                if ((r_z >= vdata && r_z < vdata + ncomp) ||
                    vgpr_dead_after_mimg(t, cur_blk, blk_end, r_z, kind)) {
                    *out_type = 10;
                    return;
                }
            } else if (blk_start > 0 && !entry_vgpr[r_z] && !from_fetch[r_z] &&
                       single_def_idx[r_z] < 0 && !used_since_def[r_z]) {
                int n_sdef = 0, bad = 0;
                uint8_t dummy[256] = {0};
                for (int i = 0; i < t->ninst; i++) {
                    if (i == t->cur_i) continue;
                    const GcnInst* g = &t->insts[i].in;
                    if (inst_reads_vgpr(g, r_z)) { bad = 1; break; }
                    unsigned wb, wc; uint8_t wk; int ws;
                    if (inst_vgpr_writes(g, dummy, &wb, &wc, &wk, &ws) && r_z >= wb && r_z < wb + wc) {
                        if (!ws || wk == VK_INT) { bad = 1; break; }
                        n_sdef++;
                    }
                }
                if (!bad && n_sdef > 0) {
                    *out_type = 10;
                    return;
                }
            }
        }
    }
}

static void do_mimg(T* t, const GcnInst* in) {
    uint32_t d = in->w0, e = in->w1;
    const char* nm = gcn_op_name(GCN_MIMG, in->op);
    if (!nm) {
        char nmb[16];
        snprintf(nmb, sizeof nmb, "mimg_op%u", in->op);
        unsupported(t, nmb);
        return;
    }
    int is_load = !strcmp(nm, "image_load") || !strcmp(nm, "image_load_mip");
    int is_store = t->cs && !strcmp(nm, "image_store");
    int is_lod = !strcmp(nm, "image_get_lod"), is_info = !strcmp(nm, "image_get_resinfo");
    int gather = !strncmp(nm, "image_gather4", 13), is_sample = !strncmp(nm, "image_sample", 12);
    // stores, atomics and the packed loads are not translated (and must not be taken for samples)
    if (!is_load && !is_store && !is_lod && !is_info && !gather && !is_sample) {
        // nothing comes back from a store, or from an atomic without GLC: the rest of the shader is right
        if (!strncmp(nm, "image_store", 11) || (!strncmp(nm, "image_atomic", 12) && !(d & (1u << 13)))) dropped(t, nm);
        else unsupported(t, nm);
        return;
    }
    if (t->cs && is_lod) { unsupported(t, nm); return; }  // needs derivatives
    if (d & (3u << 16)) dropped(t, "image(tfe/lwe)");
    unsigned dmask = (d >> 8) & 15, unorm = (d >> 12) & 1, da = (d >> 14) & 1;
    unsigned vaddr = e & 0xff, vdata = (e >> 8) & 0xff, srsrc = ((e >> 16) & 0x1f) * 4, ssamp = ((e >> 21) & 0x1f) * 4;
    int infer_cube = 0;
    if (!is_load && !is_store && !is_info) {
        const char* mods = nm + (gather ? 13 : is_sample ? 12 : strlen(nm));
        int has_o = strstr(mods, "_o") != NULL && mods[strlen(mods) - 1] == 'o';
        const char* cpos = strstr(mods, "_c");
        int has_c = cpos && strncmp(cpos, "_cl", 3) != 0 && strncmp(cpos, "_cd", 3) != 0;
        int has_b = strstr(mods, "_b") != NULL;
        int has_d = strstr(mods, "_d") != NULL || strstr(mods, "_cd") != NULL;
        unsigned coord_va = vaddr + (unsigned)has_o + (unsigned)has_b + (unsigned)has_c + (has_d ? 4u : 0u);
        if (coord_va + 2u < 256u && (t->vgpr_cube[coord_va + 2u] & 1u))
            infer_cube = 1;
    }
    int infer_type = 0;
    if (infer_cube) infer_type = 11;
    else if (da && !is_info) infer_type = 13;
    MimgInferCtx mctx = {
        .srsrc = srsrc, .da = da, .vaddr = vaddr, .vdata = vdata, .dmask = dmask,
        .is_load = is_load, .gather = gather, .is_sample = is_sample, .nm = nm,
    };
    int ii = image_res(t, srsrc, is_load, is_store, infer_type, (!is_store && !is_info) ? &mctx : NULL);
    if (ii < 0) {
        if (getenv("GCNX_DEBUG")) fprintf(stderr, "untraced T# s[%u:%u] kinds %d %d\n", srsrc, srsrc + 7, t->prov[srsrc].kind, t->prov[srsrc + 4].kind);
        unsupported(t, "image(untraced-T#)");
        return;
    }
    GcnResource* res = &t->out->images[ii];
    if (is_load && res->type == 13) {  // a 2D array's T# is not strict, a cube's (read as one) is
        uint32_t tsharp[8];
        if (!desc_query(t, &res->ref, 8, tsharp) && tsharp[3] >> 28 == 11) res->strict = 1;
    }
    int is_int = res->is_int;
    SpvId comp_t = is_int == 1 ? t->t_u32 : is_int ? t->t_i32 : t->t_f32;
    SpvId vec4 = is_int == 1 ? t->t_v4u : is_int ? t->t_v4i : t->t_v4f;
    SpvId img = emit(t, SpvOpLoad, t->img_type[ii], 1, t->img_var[ii]);
    uint32_t ncoord = img_dim_count(res->type);
    if (res->type == 9 && da) ncoord = 3;
    unsigned va = vaddr;
    if (is_store) {  // one level of a 2D image; anything else is refused
        if (res->type != 9 || da) { unsupported(t, "image_store(type)"); return; }
        t->use_storage_write = 1;
        SpvId c[2], comp[4];
        for (int i = 0; i < 2; i++) c[i] = I(t, ld(t, vreg(t, va++)));
        SpvId coord = emit(t, SpvOpCompositeConstruct, t->t_v2i, 2, c[0], c[1]);
        for (unsigned i = 0, k = 0; i < 4; i++) {
            SpvId raw = dmask & (1u << i) ? ld(t, vreg(t, vdata + k++)) : t->c0;
            comp[i] = is_int == 1 ? raw : is_int ? I(t, raw) : F(t, raw);
        }
        SpvId texel = emit(t, SpvOpCompositeConstruct, vec4, 4, comp[0], comp[1], comp[2], comp[3]);
        SpvId done = begin_if(t, lane_active(t));
        emitv(t, SpvOpImageWrite, 3, img, coord, texel);
        end_if(t, done);
        return;
    }
    SpvId result = 0;
    if (is_info) {
        do_resinfo(t, img, res->type, dmask, va, vdata);
        return;
    }
    if (is_load) {
        SpvId c[3] = {0};
        for (uint32_t i = 0; i < ncoord; i++) c[i] = I(t, ld(t, vreg(t, va++)));
        SpvId lod = !strcmp(nm, "image_load_mip") ? I(t, ld(t, vreg(t, va++))) : ki(t, 0);
        SpvId ct = ncoord == 1 ? t->t_i32 : ncoord == 2 ? t->t_v2i : t->t_v3i;
        SpvId coord = ncoord == 1 ? c[0] : ncoord == 2 ? emit(t, SpvOpCompositeConstruct, ct, 2, c[0], c[1])
                                                         : emit(t, SpvOpCompositeConstruct, ct, 3, c[0], c[1], c[2]);
        result = emit(t, SpvOpImageFetch, vec4, 4, img, coord, 2 /*Lod*/, lod);
    } else {
        int si = sampler_res(t, ssamp);
        if (si < 0) { unsupported(t, "image(untraced-S#)"); return; }
        SpvId smp = emit(t, SpvOpLoad, t->t_sampler, 1, t->smp_var[si]);
        SpvId sit = spv_type(&t->m, SpvOpTypeSampledImage, (uint32_t[]){t->img_type[ii]}, 1);
        SpvId si_ = emit(t, SpvOpSampledImage, sit, 2, img, smp);
        const char* mods = nm + (gather ? 13 : is_sample ? 12 : strlen(nm));
        int has_o = strstr(mods, "_o") != NULL && mods[strlen(mods) - 1] == 'o';
        const char* cpos = strstr(mods, "_c");
        int has_c = cpos && strncmp(cpos, "_cl", 3) != 0 && strncmp(cpos, "_cd", 3) != 0;
        int has_cl = strstr(mods, "_cl") != NULL;
        int has_b = strstr(mods, "_b") != NULL;
        int has_l = strstr(mods, "_l") != NULL && strstr(mods, "_lz") == NULL;
        int has_lz = strstr(mods, "_lz") != NULL;
        int has_d = strstr(mods, "_d") != NULL || strstr(mods, "_cd") != NULL;
        // gather4 reads the base level: no explicit LOD, bias or LOD clamp there. Vulkan gathers from 2D, array and
        // cube images only, which is also where the comparison above works.
        int flat2d = res->type == 9 || res->type == 11 || res->type == 13;
        if ((has_d && (has_b || has_l || has_lz || gather || is_lod)) || (gather && (has_b || has_l || has_cl || !flat2d)) ||
            (has_cl && t->in->no_min_lod) || (has_c && (is_int || !flat2d))) { unsupported(t, nm); return; }
        if (has_c) res->strict = 1;
        // shadow() gathers the base level's texels: on a mipped texture a bilinear compare at another LOD is off
        if (has_c && is_sample && !has_lz) {
            char what[64];
            snprintf(what, sizeof what, "%s(bilinear:base-mip)", nm);
            dropped(t, what);
        }
        // address registers in order: offset, bias, compare value, gradients, coordinates, LOD or LOD clamp
        SpvId offset = 0, bias = 0, ref = 0, lod = 0, clamp = 0, gx = 0, gy = 0, g[6] = {0};
        if (has_o) {
            SpvId o = ld(t, vreg(t, va++));
            SpvId ox = emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, I(t, o), ku(t, 0), ku(t, 6));
            SpvId oy = emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, I(t, o), ku(t, 8), ku(t, 6));
            SpvId oz = emit(t, SpvOpBitFieldSExtract, t->t_i32, 3, I(t, o), ku(t, 16), ku(t, 6));
            offset = ncoord >= 3 && res->type == 10 ? emit(t, SpvOpCompositeConstruct, t->t_v3i, 3, ox, oy, oz)
                     : ncoord == 1 ? ox : emit(t, SpvOpCompositeConstruct, t->t_v2i, 2, ox, oy);
        }
        if (has_b) bias = F(t, ld(t, vreg(t, va++)));
        // not clamped to [0,1] as for a unorm depth format: the translation does not know the T#'s number format
        if (has_c) ref = F(t, ld(t, vreg(t, va++)));
        if (has_d) {
            // explicit gradients: d/dx for each dimension, then d/dy (array slices have none)
            unsigned nd = (res->type == 8 || res->type == 12) ? 1 : res->type == 10 ? 3 : 2;
            SpvId gt = nd == 1 ? t->t_f32 : nd == 2 ? t->t_v2f : t->t_v3f;
            for (unsigned i = 0; i < 2 * nd; i++) g[i] = F(t, ld(t, vreg(t, va++)));
            gx = nd == 1 ? g[0] : nd == 2 ? emit(t, SpvOpCompositeConstruct, gt, 2, g[0], g[1]) : emit(t, SpvOpCompositeConstruct, gt, 3, g[0], g[1], g[2]);
            gy = nd == 1 ? g[1] : nd == 2 ? emit(t, SpvOpCompositeConstruct, gt, 2, g[2], g[3]) : emit(t, SpvOpCompositeConstruct, gt, 3, g[3], g[4], g[5]);
        }
        SpvId c[3] = {0};
        for (uint32_t i = 0; i < ncoord; i++) c[i] = F(t, ld(t, vreg(t, va++)));
        if (unorm && res->type != 11) {  // the instruction's UNORM bit: texel units (array slices stay indices)
            uint32_t n = res->type == 8 || res->type == 12 ? 1 : res->type == 10 ? 3 : 2;
            uint32_t q = res->type == 8 ? 1 : res->type == 10 || res->type == 13 ? 3 : 2;
            SpvId size = emit(t, SpvOpImageQuerySizeLod, q == 1 ? t->t_i32 : q == 2 ? t->t_v2i : t->t_v3i, 2, img, ki(t, 0));
            for (uint32_t i = 0; i < n; i++) {
                SpvId s = q == 1 ? size : emit(t, SpvOpCompositeExtract, t->t_i32, 2, size, i);
                c[i] = emit(t, SpvOpFDiv, t->t_f32, 2, c[i], emit(t, SpvOpConvertSToF, t->t_f32, 1, s));
            }
        }
        if (has_l) lod = F(t, ld(t, vreg(t, va++)));
        if (has_cl) clamp = F(t, ld(t, vreg(t, va++)));
        if (has_lz || (!t->ps && !has_l)) lod = t->cf0;
        if (clamp && lod) { lod = ext(t, t->t_f32, GLSLNMax, 2, lod, clamp); clamp = 0; }
        SpvId face_u = 0, face_v = 0;  // where on the image (a cube: on its face) the compared texels are
        if (res->type == 11) {
            // GCN cube coordinates (s,t in [1,2] on face f) -> a direction vector
            if (has_c) {
                face_u = emit(t, SpvOpFSub, t->t_f32, 2, c[0], t->cf1);
                face_v = emit(t, SpvOpFSub, t->t_f32, 2, c[1], t->cf1);
            }
            SpvId u = emit(t, SpvOpFMul, t->t_f32, 2, emit(t, SpvOpFSub, t->t_f32, 2, c[0], kf(t, 1.5f)), kf(t, 2.0f));
            SpvId v = emit(t, SpvOpFMul, t->t_f32, 2, emit(t, SpvOpFSub, t->t_f32, 2, c[1], kf(t, 1.5f)), kf(t, 2.0f));
            SpvId f = ext(t, t->t_f32, GLSLRoundEven, 1, c[2]);
            cube_dir(t, f, u, v, 1.0f, c);
            if (has_d) {
                // the gradients are the face coordinates' (one face is 1 wide there, 2 here); the axis stays put
                SpvId d2[3], *dst[2] = {&gx, &gy};
                for (int i = 0; i < 2; i++) {
                    cube_dir(t, f, emit(t, SpvOpFMul, t->t_f32, 2, g[2 * i], kf(t, 2.0f)), emit(t, SpvOpFMul, t->t_f32, 2, g[2 * i + 1], kf(t, 2.0f)), 0.0f, d2);
                    *dst[i] = emit(t, SpvOpCompositeConstruct, t->t_v3f, 3, d2[0], d2[1], d2[2]);
                }
            }
            offset = 0;
        }
        SpvId ct = ncoord == 1 ? t->t_f32 : ncoord == 2 ? t->t_v2f : t->t_v3f;
        SpvId coord = ncoord == 1 ? c[0] : ncoord == 2 ? emit(t, SpvOpCompositeConstruct, ct, 2, c[0], c[1])
                                                         : emit(t, SpvOpCompositeConstruct, ct, 3, c[0], c[1], c[2]);
        if (is_lod) {
            if (!t->ps) { unsupported(t, nm); return; }
            SpvId q = emit(t, SpvOpImageQueryLod, t->t_v2f, 2, si_, coord);
            SpvId q0 = emit(t, SpvOpCompositeExtract, t->t_f32, 2, q, 0), q1 = emit(t, SpvOpCompositeExtract, t->t_f32, 2, q, 1);
            result = emit(t, SpvOpCompositeConstruct, t->t_v4f, 4, q0, q1, t->cf0, t->cf0);
            comp_t = t->t_f32;
            is_int = 0;
        } else if (gather) {
            uint32_t compi = has_c ? 0 : dmask & 1 ? 0 : dmask & 2 ? 1 : dmask & 4 ? 2 : 3;
            if (offset) result = emit(t, SpvOpImageGather, vec4, 5, si_, coord, ku(t, compi), 0x10 /*Offset*/, offset);
            else result = emit(t, SpvOpImageGather, vec4, 3, si_, coord, ku(t, compi));
            if (has_c) {
                SpvId func = emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, sget(t, ssamp), ku(t, 12), ku(t, 3)), p[4];
                for (int i = 0; i < 4; i++) p[i] = depth_pass(t, func, ref, emit(t, SpvOpCompositeExtract, t->t_f32, 2, result, i));
                result = emit(t, SpvOpCompositeConstruct, t->t_v4f, 4, p[0], p[1], p[2], p[3]);
            }
            dmask = 15;
        } else {
            if (offset) coord = apply_offset(t, img, si_, coord, ncoord, res->type, offset, lod);
            uint32_t mask = 0, x[3] = {0};
            int n = 0;
            if (gx) { mask = 0x4 /*Grad*/; x[n++] = gx; x[n++] = gy; }
            else if (lod) { mask = 0x2 /*Lod*/; x[n++] = lod; }
            else if (bias) { mask = 0x1 /*Bias*/; x[n++] = bias; }
            if (clamp) { mask |= 0x80 /*MinLod*/; x[n++] = clamp; t->use_min_lod = 1; }
            result = emit(t, gx || lod ? SpvOpImageSampleExplicitLod : SpvOpImageSampleImplicitLod, vec4, n ? 3 + n : 2, si_, coord,
                          mask, x[0], x[1], x[2]);
            if (has_c)
                result = shadow(t, ssamp, img, si_, result, ref, coord,
                                face_u ? face_u : emit(t, SpvOpCompositeExtract, t->t_f32, 2, coord, 0),
                                face_v ? face_v : emit(t, SpvOpCompositeExtract, t->t_f32, 2, coord, 1), res->type);
        }
    }
    unsigned k = 0;
    for (int i = 0; i < 4; i++) {
        if (!(dmask & (1u << i))) continue;
        SpvId c = emit(t, SpvOpCompositeExtract, comp_t, 2, result, i);
        vset(t, vdata + k++, is_int == 1 ? c : is_int ? UI(t, c) : U(t, c));
    }
}

// true if the condition holds for any pixel of this 2x2 quad (helper pixels included)
static SpvId quad_any(T* t, SpvId b) {
    t->use_quad = 1;
    SpvId u = b2u(t, b);
    u = emit(t, SpvOpBitwiseOr, t->t_u32, 2, u, emit(t, SpvOpGroupNonUniformQuadSwap, t->t_u32, 3, ku(t, 3), u, ku(t, 0)));
    u = emit(t, SpvOpBitwiseOr, t->t_u32, 2, u, emit(t, SpvOpGroupNonUniformQuadSwap, t->t_u32, 3, ku(t, 3), u, ku(t, 1)));
    return emit(t, SpvOpINotEqual, t->t_bool, 2, u, t->c0);
}

// ds_swizzle_b32: lanes trading values. Pixel shaders use the quad form to read their 2x2
// neighbours (hand-made screen-space gradients). Vulkan's quad broadcast numbers a quad's
// pixels the same way GCN does (0 top-left, 1 top-right, 2 bottom-left, 3 bottom-right).
// Group shared memory (compute): the dword DS loads and stores on a Workgroup array
static SpvId lds_ptr(T* t, SpvId addr, uint32_t byte_off) {
    if (byte_off) addr = emit(t, SpvOpIAdd, t->t_u32, 2, addr, ku(t, byte_off));
    SpvId i = emit(t, SpvOpShiftRightLogical, t->t_u32, 2, addr, ku(t, 2));
    i = ext(t, t->t_u32, GLSLUMin, 2, i, ku(t, t->lds_dwords - 1));
    return emit(t, SpvOpAccessChain, spv_ptr(&t->m, SpvStorageWorkgroup, t->t_u32), 2, t->lds_var, i);
}
static int do_ds_lds(T* t, const GcnInst* in) {
    if (!t->cs || ((in->w0 >> 17) & 1) || !t->lds_var) return 0;  // GDS, or no memory asked for
    uint32_t off0 = in->w0 & 0xff, off1 = (in->w0 >> 8) & 0xff, off16 = in->w0 & 0xffff;
    unsigned data0 = (in->w1 >> 8) & 0xff, data1 = (in->w1 >> 16) & 0xff, vdst = (in->w1 >> 24) & 0xff;
    int write, n = 1, pair = 0;  // n dwords in a row, or one at each of two offsets
    uint32_t scale = 4;
    switch (in->op) {
    case 13: write = 1; break;                           // ds_write_b32
    case 14: write = 1; pair = 1; break;                 // ds_write2_b32
    case 15: write = 1; pair = 1; scale = 256; break;    // ds_write2st64_b32
    case 77: write = 1; n = 2; break;                    // ds_write_b64
    case 54: write = 0; break;                           // ds_read_b32
    case 55: write = 0; pair = 1; break;                 // ds_read2_b32
    case 56: write = 0; pair = 1; scale = 256; break;    // ds_read2st64_b32
    case 118: write = 0; n = 2; break;                   // ds_read_b64
    default: return 0;
    }
    SpvId addr = ld(t, vreg(t, in->w1 & 0xff));
    SpvId done = write ? begin_if(t, lane_active(t)) : 0;
    for (int i = 0; i < (pair ? 2 : n); i++) {
        SpvId p = lds_ptr(t, addr, pair ? (i ? off1 : off0) * scale : off16 + 4u * i);
        if (write) emitv(t, SpvOpStore, 2, p, ld(t, vreg(t, (pair && i ? data1 : data0) + (pair ? 0 : i))));
        else vset(t, vdst + i, emit(t, SpvOpLoad, t->t_u32, 1, p));
    }
    if (write) end_if(t, done);
    return 1;
}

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
    t->use_quad = 1;
    SpvId v = ld(t, vreg(t, addr));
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
    // v_interp_mov reads one parameter (vsrc: 0 P10, 1 P20, 2 P0); only P0 of a flat input is what is loaded here
    if (in->op == 2 && ((d & 0xff) != 2 || !(t->in->ps_input_cntl[attr & 31] & (1u << 10))))
        dropped(t, (d & 0xff) == 2 ? "v_interp_mov(P0:not-flat)" : "v_interp_mov(P10/P20)");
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

enum { SpvDecorationIndex = 32 };
// the enabled clip and cull distances the device can take; a distance enabled as both only clips
static void vs_distances(const GcnShaderIn* in, uint32_t* clip, uint32_t* cull) {
    uint32_t c = in->vs_out_cntl, vec = (c & (1u << 22) ? 0x0fu : 0) | (c & (1u << 23) ? 0xf0u : 0);
    *clip = in->vs_features & GCN_VS_CLIP ? c & vec : 0;
    *cull = in->vs_features & GCN_VS_CULL ? (c >> 8) & vec & ~*clip : 0;
}
// a float stored to an output by the lanes that are on
static void put_active(T* t, SpvId ptr, SpvId v) {
    if (t->exec_dynamic) v = sel(t, t->t_f32, lane_active(t), v, emit(t, SpvOpLoad, t->t_f32, 1, ptr));
    emitv(t, SpvOpStore, 2, ptr, v);
}
static void do_exp(T* t, const GcnInst* in) {
    if (t->cs) { unsupported(t, "exp(compute)"); return; }
    uint32_t d = in->w0, e = in->w1;
    unsigned en = d & 15, tgt = (d >> 4) & 0x3f, compr = (d >> 10) & 1;
    SpvId val[4];
    for (int i = 0; i < 4; i++) val[i] = ld(t, vreg(t, (e >> (i * 8)) & 0xff));
    SpvId f[4];
    if (compr) {
        // two 16-bit values per register, packed the way the target's export format says
        // (SPI_SHADER_COL_FORMAT): 4 half floats (the usual), 5 unorm16, 6 snorm16, 7 uint16, 8 sint16.
        // Read as halves, a unorm16 0.5 (0x8000) became -0 and its neighbour 0x7fff a NaN: the
        // water's ripple normals (a 16_16 unorm target) came out as (1, 1) everywhere.
        unsigned fmt = t->ps && tgt < 8 ? (t->in->col_format >> (4 * tgt)) & 15 : 4;
        if (fmt == 5 || fmt == 6) {
            int op = fmt == 5 ? GLSLUnpackUnorm2x16 : GLSLUnpackSnorm2x16;
            SpvId a = ext(t, t->t_v2f, op, 1, val[0]), b = ext(t, t->t_v2f, op, 1, val[1]);
            f[0] = emit(t, SpvOpCompositeExtract, t->t_f32, 2, a, 0);
            f[1] = emit(t, SpvOpCompositeExtract, t->t_f32, 2, a, 1);
            f[2] = emit(t, SpvOpCompositeExtract, t->t_f32, 2, b, 0);
            f[3] = emit(t, SpvOpCompositeExtract, t->t_f32, 2, b, 1);
        } else if (fmt == 7 || fmt == 8) {
            // integer targets take the value's bits (as the 32-bit exports do)
            for (int i = 0; i < 4; i++) {
                SpvId w = val[i >> 1];
                SpvId x = fmt == 7 ? emit(t, SpvOpBitFieldUExtract, t->t_u32, 3, w, ku(t, (i & 1) * 16), ku(t, 16))
                                   : emit(t, SpvOpBitFieldSExtract, t->t_u32, 3, w, ku(t, (i & 1) * 16), ku(t, 16));
                f[i] = F(t, x);
            }
        } else {
            SpvId a = ext(t, t->t_v2f, GLSLUnpackHalf2x16, 1, val[0]), b = ext(t, t->t_v2f, GLSLUnpackHalf2x16, 1, val[1]);
            f[0] = emit(t, SpvOpCompositeExtract, t->t_f32, 2, a, 0);
            f[1] = emit(t, SpvOpCompositeExtract, t->t_f32, 2, a, 1);
            f[2] = emit(t, SpvOpCompositeExtract, t->t_f32, 2, b, 0);
            f[3] = emit(t, SpvOpCompositeExtract, t->t_f32, 2, b, 1);
        }
        // compressed: en bits 0-1 cover val[0], bits 2-3 val[1]
        en = (en & 1 ? 3 : 0) | (en & 4 ? 12 : 0);
    } else {
        for (int i = 0; i < 4; i++) f[i] = F(t, val[i]);
    }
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
    // with two colours blended into MRT0 there may be no other location (maxFragmentDualSrcAttachments is 1)
    if (t->ps && t->in->dual_src && tgt >= 2 && tgt < 8) { dropped(t, "exp(mrt2+:dual-source)"); return; }
    SpvId var = 0;
    char name[16];
    if (tgt < 8) {
        if (!t->ps) { dropped(t, "exp(mrt:vertex)"); return; }
        // dual source blending: MRT1's export is index 1 of location 0, not a second target
        int second = tgt == 1 && t->in->dual_src, created = !t->out_mrt[tgt];
        snprintf(name, sizeof name, "mrt%u", tgt);
        var = out_var(t, &t->out_mrt[tgt], t->t_v4f, second ? 0 : tgt, name);
        if (second && created) deco(t, var, SpvDecorationIndex, 1, 1);
        t->out->outputs |= 1u << tgt;
    } else if (tgt == 8) {
        if (!t->ps) { dropped(t, "exp(mrtz:vertex)"); return; }
        // only depth is written: the stencil value, sample mask and alpha-to-mask channels of MRTZ are not
        if ((d & 15) & (compr ? 0x4 : 0xe)) dropped(t, "exp(mrtz:stencil/mask)");
        var = out_var(t, &t->out_depth, t->t_f32, ~0u, "depth");
        if (t->out->writes_depth == 0) deco(t, var, SpvDecorationBuiltIn, 1, SpvBuiltInFragDepth);
        t->out->writes_depth = 1;
        if (en & 1) {
            SpvId v = f[0];
            if (t->exec_dynamic) v = sel(t, t->t_f32, lane_active(t), v, emit(t, SpvOpLoad, t->t_f32, 1, var));
            emitv(t, SpvOpStore, 2, var, v);
        }
        return;
    } else if (tgt >= 12 && tgt <= 15) {
        if (tgt != 12) {
            // PA_CL_VS_OUT_CNTL: pos1 on are the enabled ones of the misc vector (point size, layer, ...), clip/cull
            // distances 0..3 and 4..7, in that order. Layer and viewport need layered passes: left out.
            uint32_t cntl = t->in->vs_out_cntl, slot = 13, used = 0;
            int kind = -1;  // 0 misc, 1 distances 0..3, 2 distances 4..7
            for (int k = 0; k < 3; k++)
                if (cntl & (1u << (21 + k))) {
                    if (slot++ == tgt) kind = k;
                }
            if (kind == 0 && t->out_psize && (en & 1)) {
                put_active(t, t->out_psize, f[0]);
                used = 1;
            }
            for (int i = 0; kind > 0 && i < 4; i++) {
                uint32_t bit = (uint32_t)(kind - 1) * 4 + i, clip, cull;
                vs_distances(t->in, &clip, &cull);
                uint32_t mask = clip & (1u << bit) ? clip : cull & (1u << bit) ? cull : 0;
                if (!mask || !(en & (1u << i))) continue;
                SpvId at = ku(t, (uint32_t)__builtin_popcount(mask & ((1u << bit) - 1)));
                put_active(t, emit(t, SpvOpAccessChain, spv_ptr(&t->m, SpvStorageOutput, t->t_f32), 2,
                                   mask == clip ? t->out_clip : t->out_cull, at), f[i]);
                used = 1;
            }
            if (!used) {
                char nmb[12];
                snprintf(nmb, sizeof nmb, "exp(pos%u)", tgt - 12);
                dropped(t, nmb);
            }
            return;
        }
        var = out_var(t, &t->out_pos, t->t_v4f, ~0u, "pos");
        if (!t->out->outputs) {}  // builtin decoration added once at creation below
    } else if (tgt >= 32 && tgt < 64) {
        snprintf(name, sizeof name, "param%u", tgt - 32);
        var = out_var(t, &t->out_param[tgt - 32], t->t_v4f, tgt - 32, name);
        t->out->outputs |= 1u << (tgt - 32);
    } else { unsupported(t, "exp(target)"); return; }
    for (int i = 0; i < 4; i++) {
        if (!(en & (1u << i))) continue;
        SpvId p = emit(t, SpvOpAccessChain, spv_ptr(&t->m, SpvStorageOutput, t->t_f32), 2, var, ku(t, i));
        SpvId v = f[i];
        if (t->exec_dynamic) v = sel(t, t->t_f32, lane_active(t), v, emit(t, SpvOpLoad, t->t_f32, 1, p));
        emitv(t, SpvOpStore, 2, p, v);
    }
}

// ------------------------------------------------------------------------------------------
// program structure and block-scoped EXEC dataflow
static int is_branch(const GcnInst* in) {
    if (in->enc != GCN_SOPP) return 0;
    return in->op == 2 || (in->op >= 4 && in->op <= 9);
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

// Conservative forward transfer function on (exec_all_ones, ones[0..107]) for instruction g.
// Returns 1 if g may set EXEC to a non-all-ones mask.
static int exec_state_step(ExecState* st, const GcnInst* g, int fetch, int* cfg_incomplete) {
    const char* nm = gcn_op_name(g->enc, g->op);
    if (!nm) {
        if (g->enc == GCN_SOP1 || g->enc == GCN_SOP2 || g->enc == GCN_SOPK || g->enc == GCN_SMRD ||
            g->enc == GCN_VOPC || g->enc == GCN_VOP3 || g->enc == GCN_SOPP || g->enc == GCN_UNKNOWN) {
            st->ones_lo = st->ones_hi = 0;
            st->exec_all_ones = 0;
            *cfg_incomplete = 1;
            return 1;
        }
        return 0;
    }
    switch (g->enc) {
    case GCN_SOP1: {
        unsigned s0 = g->w0 & 0xff;
        unsigned sd = (g->w0 >> 16) & 0x7f;
        if (!strcmp(nm, "s_setpc_b64")) {
            if (fetch) return 0;
            st->ones_lo = st->ones_hi = 0;
            st->exec_all_ones = 0;
            *cfg_incomplete = 1;
            return 1;
        }
        if (!strcmp(nm, "s_swappc_b64")) {
            ones_clear_range(st, sd, 2);
            *cfg_incomplete = 1;
            if (sd <= 127 && sd + 2 > 126) {
                st->exec_all_ones = 0;
                return 1;
            }
            return 0;
        }
        if (!strcmp(nm, "s_rfe_b64") || !strcmp(nm, "s_cbranch_join")) {
            st->ones_lo = st->ones_hi = 0;
            st->exec_all_ones = 0;
            *cfg_incomplete = 1;
            return 1;
        }
        if (!strcmp(nm, "s_movreld_b32") || !strcmp(nm, "s_movreld_b64")) {
            st->ones_lo = st->ones_hi = 0;
            return 0;
        }
        if (strstr(nm, "saveexec")) {
            int saved_ones = st->exec_all_ones;
            int s0_ones = is_pair_all_ones(st, s0);
            int new_exec = 0;
            if (!strcmp(nm, "s_and_saveexec_b64")) new_exec = saved_ones && s0_ones;
            else if (!strcmp(nm, "s_or_saveexec_b64")) new_exec = saved_ones || s0_ones;
            else if (!strcmp(nm, "s_orn2_saveexec_b64")) new_exec = s0_ones;
            if (sd == 126 || sd == 127) {
                new_exec = 0;
            } else {
                ones_clear_range(st, sd, 2);
                if (saved_ones) ones_set(st, sd);
            }
            st->exec_all_ones = (uint8_t)new_exec;
            return !new_exec;
        }
        if (!strcmp(nm, "s_mov_b64") || !strcmp(nm, "s_wqm_b64") ||
            !strcmp(nm, "s_not_b64") || !strcmp(nm, "s_cmov_b64")) {
            // s_wqm_b64 widens any active lane in a 2x2 quad to all 4 lanes: it preserves
            // all covered pixels iff its input mask already retains all covered pixels.
            int r_ones = (!strcmp(nm, "s_mov_b64") || !strcmp(nm, "s_wqm_b64")) ? is_pair_all_ones(st, s0)
                         : !strcmp(nm, "s_not_b64") ? (s0 == 128)
                         : (is_pair_all_ones(st, sd) && is_pair_all_ones(st, s0));
            if (sd == 126) {
                st->exec_all_ones = (uint8_t)r_ones;
                return !r_ones;
            }
            ones_clear_range(st, sd, 2);
            if (r_ones) ones_set(st, sd);
            if (sd <= 127 && sd + 2 > 126) {
                st->exec_all_ones = 0;
                return 1;
            }
            return 0;
        }
        unsigned w = (strstr(nm, "_b64") || strstr(nm, "_i64") || strstr(nm, "_u64")) ? 2 : 1;
        ones_clear_range(st, sd, w);
        if (sd <= 127 && sd + w > 126) {
            st->exec_all_ones = 0;
            return 1;
        }
        return 0;
    }
    case GCN_SOP2: {
        if (!strcmp(nm, "s_cbranch_g_fork")) {
            st->ones_lo = st->ones_hi = 0;
            st->exec_all_ones = 0;
            *cfg_incomplete = 1;
            return 1;
        }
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
                return !r_ones;
            }
            ones_clear_range(st, sd, 2);
            if (r_ones) ones_set(st, sd);
            if (sd <= 127 && sd + 2 > 126) {
                st->exec_all_ones = 0;
                return 1;
            }
            return 0;
        }
        unsigned w = (strstr(nm, "_b64") || strstr(nm, "_u64") || strstr(nm, "_i64")) ? 2 : 1;
        ones_clear_range(st, sd, w);
        if (sd <= 127 && sd + w > 126) {
            st->exec_all_ones = 0;
            return 1;
        }
        return 0;
    }
    case GCN_SOPK: {
        if (!strcmp(nm, "s_cbranch_i_fork")) {
            st->ones_lo = st->ones_hi = 0;
            st->exec_all_ones = 0;
            *cfg_incomplete = 1;
            return 1;
        }
        if (!strncmp(nm, "s_cmpk_", 7) || !strncmp(nm, "s_setreg", 8)) return 0;
        unsigned sd = (g->w0 >> 16) & 0x7f;
        ones_clear_range(st, sd, 1);
        if (sd == 126 || sd == 127) {
            st->exec_all_ones = 0;
            return 1;
        }
        return 0;
    }
    case GCN_SOPP:
        if (g->op == 13 || g->op == 17 || g->op == 18 || (g->op >= 23 && g->op <= 26)) {
            st->exec_all_ones = 0;
            *cfg_incomplete = 1;
        }
        return 0;
    case GCN_SMRD: {
        if (g->op == 0x1d || g->op == 0x1f) return 0;
        unsigned sd = (g->w0 >> 15) & 0x7f;
        unsigned w = (g->op == 0x1e) ? 2u : (1u << (g->op & 7));
        ones_clear_range(st, sd, w);
        if (sd <= 127 && sd + w > 126) {
            st->exec_all_ones = 0;
            return 1;
        }
        return 0;
    }
    case GCN_VOP1:
        if (!strcmp(nm, "v_readfirstlane_b32")) {
            unsigned sd = (g->w0 >> 17) & 0xff;
            ones_clear_range(st, sd, 1);
            if (sd == 126 || sd == 127) { st->exec_all_ones = 0; return 1; }
        }
        return 0;
    case GCN_VOP2:
        if (!strcmp(nm, "v_readlane_b32")) {
            unsigned sd = (g->w0 >> 17) & 0xff;
            ones_clear_range(st, sd, 1);
            if (sd == 126 || sd == 127) { st->exec_all_ones = 0; return 1; }
        } else if (g->op >= 37 && g->op <= 42) {
            ones_clear_range(st, 106, 2);
        }
        return 0;
    case GCN_VOPC:
        ones_clear_range(st, 106, 2);
        if ((g->op & 0x10) || !strncmp(nm, "v_cmpx", 6) || !strncmp(nm, "v_cmpsx", 7)) {
            st->exec_all_ones = 0;
            return 1;
        }
        return 0;
    case GCN_VOP3: {
        if (g->op < 256) {
            unsigned sd = g->w0 & 0xff;
            ones_clear_range(st, sd, 2);
            if ((g->op & 0x10) || !strncmp(nm, "v_cmpx", 6) || !strncmp(nm, "v_cmpsx", 7) ||
                (sd <= 127 && sd + 2 > 126)) {
                st->exec_all_ones = 0;
                return 1;
            }
        } else if (g->op == 256 + 1 || g->op == 384 + 2) {
            unsigned sd = g->w0 & 0xff;
            ones_clear_range(st, sd, 1);
            if (sd == 126 || sd == 127) { st->exec_all_ones = 0; return 1; }
        } else if ((g->op >= 256 + 37 && g->op <= 256 + 42) || g->op == 365 || g->op == 366 ||
                   g->op == 374 || g->op == 375) {
            unsigned sd = (g->w0 >> 8) & 0x7f;
            ones_clear_range(st, sd, 2);
            if (sd <= 127 && sd + 2 > 126) { st->exec_all_ones = 0; return 1; }
        }
        return 0;
    }
    default:
        return 0;
    }
}

// Whether every branch only jumps forward over some code, one such stretch inside another or after it. Those become
// real ifs, which the driver compiles much better than the dispatcher's loop. D1_SHADER_IFS=0: always the dispatcher.
#define MAX_NEST 32
static int nested_ifs(const T* t) {
    static int on = -1;
    if (on < 0) { const char* e = getenv("D1_SHADER_IFS"); on = !e || strcmp(e, "0"); }
    int end[MAX_NEST], n = 0;
    for (int b = 0; b < t->nblocks; b++) {
        const Block* k = &t->blk[b];
        while (n && end[n - 1] <= b) n--;
        if (k->term == TERM_END && b + 1 < t->nblocks) return 0;
        if (k->term == TERM_JUMP && k->succ[0] != b + 1) return 0;
        if (k->term != TERM_CBRANCH) continue;
        if (k->succ[0] <= b || n == MAX_NEST || (n && k->succ[0] > end[n - 1])) return 0;
        end[n++] = k->succ[0];
    }
    return on && t->dispatch;
}

static void analyze_exec(T* t) {
    t->exec_dynamic = 0;
    t->may_discard = 0;
    t->unexported_exit = 0;
    t->has_exp = 0;

    t->blk[0].exec_vis = 1;
    t->blk[0].exec_state_in = (ExecState){.exec_all_ones = 1, .ones_lo = 0, .ones_hi = 0};
    t->blk[0].any_exp_in = 0;

    // Forward dataflow to a fixed point. A meet only clears bits, so what a walk flags on the way
    // is still true at the end, and the last round sees every block with its final state.
    int changed = 1;
    while (changed) {
        changed = 0;
        for (int b = 0; b < t->nblocks; b++) {
            if (!t->blk[b].reach || !t->blk[b].exec_vis) continue;
            ExecState st = t->blk[b].exec_state_in;
            uint8_t aexp = t->blk[b].any_exp_in;
            for (int i = t->blk[b].start; i < t->blk[b].end; i++) {
                if (i == t->blk[b].term_i) break;
                const GcnInst* g = &t->insts[i].in;
                if (t->ps && g->enc == GCN_EXP) {
                    unsigned tgt = (g->w0 >> 4) & 0x3f;
                    if (tgt <= 9) { t->has_exp = 1; aexp = 1; }
                    // exp null, or an export that not every covered pixel reaches
                    if (tgt == 9 || (tgt <= 8 && !st.exec_all_ones)) t->may_discard = 1;
                }
                if (exec_state_step(&st, g, t->insts[i].fetch, &t->cfg_incomplete)) t->exec_dynamic = 1;
            }
            int exits = t->blk[b].term == TERM_END;
            for (int k = 0; k < t->blk[b].nsucc; k++) {
                int s = t->blk[b].succ[k];
                if (s >= t->nblocks) exits = 1;
                if (s < 0 || s >= t->nblocks) continue;
                if (!t->blk[s].exec_vis) {
                    t->blk[s].exec_vis = 1;
                    t->blk[s].exec_state_in = st;
                    t->blk[s].any_exp_in = aexp;
                    changed = 1;
                } else {
                    ExecState prev = t->blk[s].exec_state_in;
                    uint8_t pa = t->blk[s].any_exp_in;
                    t->blk[s].exec_state_in.exec_all_ones &= st.exec_all_ones;
                    t->blk[s].exec_state_in.ones_lo &= st.ones_lo;
                    t->blk[s].exec_state_in.ones_hi &= st.ones_hi;
                    t->blk[s].any_exp_in &= aexp;
                    if (prev.exec_all_ones != t->blk[s].exec_state_in.exec_all_ones ||
                        prev.ones_lo != t->blk[s].exec_state_in.ones_lo ||
                        prev.ones_hi != t->blk[s].exec_state_in.ones_hi ||
                        pa != t->blk[s].any_exp_in)
                        changed = 1;
                }
            }
            if (t->ps && exits && !aexp) t->unexported_exit = 1;
        }
    }
    if (t->ps && t->cfg_incomplete) {
        t->may_discard = 1;
        t->exec_dynamic = 1;
    }

    if (!t->earlyz_opt) {
        t->may_discard = t->exec_dynamic;
        t->emit_kill = t->ps && t->has_exp && t->exec_dynamic;
    } else {
        t->emit_kill = t->ps && t->has_exp &&
                       ((t->exec_dynamic && t->may_discard) || t->unexported_exit);
    }
}

static int collect(T* t) {
    const GcnShaderIn* in = t->in;
    size_t pc = 0;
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
        if (gcn_is_end(&x->in) && x->in.enc == GCN_SOPP) break;
    }
    if (!t->ninst) { snprintf(t->out->error, sizeof t->out->error, "empty shader"); return -1; }
    if (pc < in->code_dwords && t->ninst >= MAX_INST) t->cfg_incomplete = 1;
    // blocks
    int any_branch = 0;
    for (int i = 0; i < t->ninst; i++)
        if (!t->insts[i].fetch && is_branch(&t->insts[i].in)) any_branch = 1;
    t->insts[0].leader = 1;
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
            int64_t tdw = (int64_t)(x->pc / 4) + 1 + (int16_t)(x->in.w0 & 0xffff);
            int found = (tdw >= 0 && (size_t)tdw < pc) ? t->block_of_pc[tdw] : 0;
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
            if (v >= 0 && v < t->nblocks && !t->blk[v].reach) {
                t->blk[v].reach = 1;
                q[qt++] = v;
            }
        }
    }
    analyze_exec(t);
    t->nested = nested_ifs(t);
    return 0;
}

static void set_pc(T* t, uint32_t block) { st(t, t->pcvar, ku(t, block)); }

static SpvId block_label[MAX_BLOCKS + 1];

static void translate_body(T* t) {
    int cur = -1;
    static int bstart[MAX_BLOCKS];
    int if_end[MAX_NEST], nif = 0, left = 0;  // the open ifs' last blocks + 1; the current block has its branch already
    SpvId if_merge[MAX_NEST];
    if (t->fo)
        for (int i = 0; i < t->ninst; i++)
            if (t->insts[i].leader && !t->insts[i].fetch) {
                int b = t->block_of_pc[t->insts[i].pc / 4] - 1;
                if (b >= 0 && b < MAX_BLOCKS) bstart[b] = i;
            }
    for (int i = 0; i < t->ninst; i++) {
        Inst* x = &t->insts[i];
        const GcnInst* g = &x->in;
        t->cur_i = i;
        if (t->dispatch && x->leader && !x->fetch) {
            int b = t->block_of_pc[x->pc / 4] - 1;
            if (t->nested) {
                for (; nif && if_end[nif - 1] == b; left = 0) {
                    SpvId m = if_merge[--nif];
                    if (!left) emitv(t, SpvOpBranch, 1, m);
                    emitv(t, SpvOpLabel, 1, m);
                }
                if (!left) emitv(t, SpvOpBranch, 1, block_label[b]);
                left = 0;
            } else if (cur >= 0) {
                if (!t->ended) set_pc(t, b);
                emitv(t, SpvOpBranch, 1, t->merge_label);
            }
            cur = b;
            emitv(t, SpvOpLabel, 1, block_label[b]);
            memset(t->vgpr_cube, 0, sizeof t->vgpr_cube);
            t->ended = 0;
        }
        if (t->ended) continue;  // unreachable remainder of a block
        int swappc = 0;
        switch (g->enc) {
        case GCN_SOPP: {
            const char* nm = gcn_op_name(GCN_SOPP, g->op);
            if (!nm) { unsupported(t, "sopp?"); break; }
            if (t->cs && !strcmp(nm, "s_barrier")) {
                // lanes branch each for itself here: one that skips the barrier would hang the others
                int branches = 0;
                for (int b = 0; b < t->nblocks; b++) branches |= t->blk[b].term == TERM_CBRANCH;
                if (branches) unsupported(t, "s_barrier(branches)");
                else emitv(t, SpvOpControlBarrier, 3, ku(t, 2 /*Workgroup*/), ku(t, 2), ku(t, 0x108 /*AcquireRelease|WorkgroupMemory*/));
                break;
            }
            if (!strcmp(nm, "s_endpgm")) {
                if (t->dispatch && !t->nested) set_pc(t, t->nblocks);
                t->ended = 1;
                break;
            }
            if (is_branch(g)) {
                uint32_t target = x->pc + 4 + (uint32_t)((int16_t)(g->w0 & 0xffff) * 4);
                uint32_t tb = t->block_of_pc[target / 4] - 1;
                uint32_t fb = cur + 1;
                if (t->fo && tb < MAX_BLOCKS) {
                    if (t->fo->nedge < 256) { t->fo->e[t->fo->nedge][0] = (uint16_t)i; t->fo->e[t->fo->nedge][1] = (uint16_t)bstart[tb]; t->fo->nedge++; }
                    else t->fo->edge_over = 1;
                }
                SpvId cond = 0;
                if (g->op != 2) {
                    // scc / vcc / exec: GCN branches once for the whole wave. Each lane here holds
                    // its own bit, so a pixel shader would split its 2x2 quads (some pixels killed,
                    // others not) and break texture derivatives and quad reads. Take the quad's OR,
                    // the same answer the wave would give for the pixels that matter together.
                    SpvId pos = bit0(t, g->op <= 5 ? scc_get(t) : sget(t, g->op <= 7 ? 106 : 126));
                    if (t->ps) pos = quad_any(t, pos);
                    cond = (g->op & 1) ? pos : emit(t, SpvOpLogicalNot, t->t_bool, 1, pos);
                }
                if (t->nested) {
                    if (cond && tb != fb) {
                        SpvId m = if_merge[nif] = spv_id(&t->m);
                        if_end[nif++] = (int)tb;
                        emitv(t, SpvOpSelectionMerge, 2, m, 0);
                        emitv(t, SpvOpBranchConditional, 3, cond, m, block_label[fb]);
                        left = 1;
                    }
                } else if (cond) st(t, t->pcvar, sel(t, t->t_u32, cond, ku(t, tb), ku(t, fb)));
                else set_pc(t, tb);
                t->ended = 1;
                break;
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
            do_valu(t, &v);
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
        if (swappc && !t->in->fetch) unsupported(t, "s_swappc(no-fetch-shader)");
    }
    if (t->dispatch && !t->nested && cur >= 0) {
        if (!t->ended) set_pc(t, t->nblocks);
        emitv(t, SpvOpBranch, 1, t->merge_label);
    }
}

// ------------------------------------------------------------------------------------------
static int translate_pass(const GcnShaderIn* in, GcnShaderOut* out, const struct Flow* fi, struct Flow** record);
int gcn_translate(const GcnShaderIn* in, GcnShaderOut* out) {
    struct Flow* flow = NULL;
    int rc = translate_pass(in, out, NULL, in->flatten ? &flow : NULL);
    if (!rc && flow) rc = translate_pass(in, out, flow, NULL);
    free(flow);
    return rc;
}
static int translate_pass(const GcnShaderIn* in, GcnShaderOut* out, const struct Flow* fi, struct Flow** record) {
    memset(out, 0, sizeof *out);
    T* t = calloc(1, sizeof *t);
    if (!t) return -1;
    t->out_sec = &t->body;
    // Each instruction consumes at least one word. collect() inlines the fetch program
    // at most once and initializes each Inst before use. Cap before adding the lengths.
    size_t cap = in->code_dwords < MAX_INST ? in->code_dwords : MAX_INST;
    if (in->fetch) cap += in->fetch_dwords < MAX_INST - cap ? in->fetch_dwords : MAX_INST - cap;
    t->insts = malloc((cap ? cap : 1) * sizeof *t->insts);
    t->fi = fi;
    t->in = in;
    t->out = out;
    t->out_sec = &t->body;
    t->ps = in->stage == GCN_STAGE_PS;
    t->cs = in->stage == GCN_STAGE_CS;
    const char* no_ez = getenv("D1_NO_EARLYZ_OPT");
    t->earlyz_opt = !(no_ez && no_ez[0] && strcmp(no_ez, "0") != 0);
    int rc = -1;
    if (!t->insts || collect(t)) goto done;
    // stable() only consults flow across blocks. A straight-line shader can emit
    // its final module immediately, even with scalar load flattening enabled.
    if (record && t->dispatch) {
        t->fo = *record = calloc(1, sizeof *t->fo);
        if (!t->fo) goto done;
    }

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
    t->t_v4u = spv_vec(m, t->t_u32, 4);
    t->t_v2i = spv_vec(m, t->t_i32, 2);
    t->t_v3i = spv_vec(m, t->t_i32, 3);
    t->t_v4i = spv_vec(m, t->t_i32, 4);
    t->t_pc_u32 = spv_ptr(m, SpvStorageFunction, t->t_u32);
    t->t_psb_u32 = spv_ptr(m, SpvStoragePhysicalStorageBuffer, t->t_u32);
    t->t_psb_v2u = spv_ptr(m, SpvStoragePhysicalStorageBuffer, t->t_v2u);
    t->t_psb_v4u = spv_ptr(m, SpvStoragePhysicalStorageBuffer, t->t_v4u);
    t->t_psb_u64 = spv_ptr(m, SpvStoragePhysicalStorageBuffer, t->t_u64);
    t->c0 = spv_const_u32(m, 0);
    t->c1 = spv_const_u32(m, 1);
    t->cf0 = spv_const_f32(m, 0.0f);
    t->cf1 = spv_const_f32(m, 1.0f);
    t->t_sampler = spv_id(m);
    SPV_OP(&m->globals, SpvOpTypeSampler, t->t_sampler);

    // push constants: { uint64 mem_offset; uint user_data[32]; uint64 vs_flat, ps_flat; } (user data VS: 0..15, PS: 16..31)
    SpvId arr = spv_array(m, t->t_u32, 32);
    deco(t, arr, SpvDecorationArrayStride, 1, 4);
    SpvId pst = spv_id(m);
    SPV_OP(&m->globals, SpvOpTypeStruct, pst, t->t_u64, arr, t->t_u64, t->t_u64);
    deco(t, pst, SpvDecorationBlock, 0);
    SPV_OP(&m->decos, SpvOpMemberDecorate, pst, 0, SpvDecorationOffset, 0);
    SPV_OP(&m->decos, SpvOpMemberDecorate, pst, 1, SpvDecorationOffset, 8);
    SPV_OP(&m->decos, SpvOpMemberDecorate, pst, 2, SpvDecorationOffset, GCN_PUSH_VS_FLAT);
    SPV_OP(&m->decos, SpvOpMemberDecorate, pst, 3, SpvDecorationOffset, GCN_PUSH_PS_FLAT);
    t->push_var = global_var(t, pst, SpvStoragePushConstant, 1);
    spv_name(m, t->push_var, "pc");

    // entry block: variables are collected in t->vars, code in t->body
    SpvId fn = spv_id(m), entry_label = spv_id(m);
    t->cur_blk = entry_label;
    t->pcvar = spv_id(m);
    SPV_OP(&t->vars, SpvOpVariable, t->t_pc_u32, t->pcvar, SpvStorageFunction, t->c0);
    SpvId itervar = spv_id(m);  // dispatcher passes: a cap, so a mistranslated loop can't hang the GPU
    SPV_OP(&t->vars, SpvOpVariable, t->t_pc_u32, itervar, SpvStorageFunction, t->c0);

    // initial registers: user SGPRs from push constants
    int nuser = t->cs ? (int)((in->cs_rsrc2 >> 1) & 31) : 16;
    if (nuser > 16) nuser = 16;
    for (int i = 0; i < nuser; i++) {
        SpvId p = emit(t, SpvOpAccessChain, spv_ptr(m, SpvStoragePushConstant, t->t_u32), 3, t->push_var, ku(t, 1), ku(t, i + (t->ps ? 16 : 0)));
        st(t, sreg(t, i), emit(t, SpvOpLoad, t->t_u32, 1, p));
        t->prov[i] = (Prov){PROV_USER, {.user = i}, 0, 0};
    }
    st(t, sreg(t, 126), ku(t, 0xffffffff));
    st(t, sreg(t, 127), ku(t, 0xffffffff));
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
        // COMPUTE_PGM_RSRC2: the group ids follow the user SGPRs (bits 7..9), v0.. the thread's ids (bits 11..12)
        uint32_t r2 = in->cs_rsrc2;
        SpvId v3u = spv_vec(m, t->t_u32, 3);
        SpvId wgid = global_var(t, v3u, SpvStorageInput, 1), lid = global_var(t, v3u, SpvStorageInput, 1);
        deco(t, wgid, SpvDecorationBuiltIn, 1, SpvBuiltInWorkgroupId);
        deco(t, lid, SpvDecorationBuiltIn, 1, SpvBuiltInLocalInvocationId);
        SpvId wg = emit(t, SpvOpLoad, v3u, 1, wgid), l = emit(t, SpvOpLoad, v3u, 1, lid);
        for (unsigned c = 0, s = nuser; c < 3; c++)
            if (r2 & (1u << (7 + c))) st(t, sreg(t, s++), emit(t, SpvOpCompositeExtract, t->t_u32, 2, wg, c));
        for (unsigned c = 0; c < 3 && c <= ((r2 >> 11) & 3); c++)
            st(t, vreg(t, c), emit(t, SpvOpCompositeExtract, t->t_u32, 2, l, c));
        if (r2 & (1u << 10)) unsupported(t, "compute(tg_size)");
        uint32_t lds = ((r2 >> 15) & 0x1ff) * 128;  // dwords
        if (lds > 4096) unsupported(t, "compute(lds_size)");  // Vulkan promises 16 KiB
        else if (lds) {
            t->lds_dwords = lds;
            t->lds_var = global_var(t, spv_array(m, t->t_u32, lds), SpvStorageWorkgroup, 1);
        }
    } else {
        // clip and cull distances and the point size, sized as PA_CL_VS_OUT_CNTL says and never left unset
        uint32_t clip, cull;
        vs_distances(in, &clip, &cull);
        for (int k = 0; k < 2; k++) {
            uint32_t n = (uint32_t)__builtin_popcount(k ? cull : clip);
            if (!n) continue;
            SpvId var = global_var(t, spv_array(m, t->t_f32, n), SpvStorageOutput, 1);
            deco(t, var, SpvDecorationBuiltIn, 1, k ? SpvBuiltInCullDistance : SpvBuiltInClipDistance);
            for (uint32_t i = 0; i < n; i++)
                st(t, emit(t, SpvOpAccessChain, spv_ptr(m, SpvStorageOutput, t->t_f32), 2, var, ku(t, i)), t->cf1);
            if (k) t->out_cull = var;
            else t->out_clip = var;
        }
        if ((in->vs_features & GCN_VS_PSIZE) && (in->vs_out_cntl & (1u << 16)) && (in->vs_out_cntl & (1u << 21))) {
            t->out_psize = global_var(t, t->t_f32, SpvStorageOutput, 1);
            deco(t, t->out_psize, SpvDecorationBuiltIn, 1, SpvBuiltInPointSize);
            st(t, t->out_psize, t->cf1);
        }
        t->in_vertidx = global_var(t, t->t_i32, SpvStorageInput, 1);
        deco(t, t->in_vertidx, SpvDecorationBuiltIn, 1, SpvBuiltInVertexIndex);
        t->in_instidx = global_var(t, t->t_i32, SpvStorageInput, 1);
        deco(t, t->in_instidx, SpvDecorationBuiltIn, 1, SpvBuiltInInstanceIndex);
        st(t, vreg(t, 0), UI(t, emit(t, SpvOpLoad, t->t_i32, 1, t->in_vertidx)));
        st(t, vreg(t, 3), UI(t, emit(t, SpvOpLoad, t->t_i32, 1, t->in_instidx)));
    }

    SpvId header = 0, body = 0, cont = 0, done_label = 0, sw_merge = 0;
    if (t->nested)
        for (int b = 0; b < t->nblocks; b++) block_label[b] = spv_id(m);
    else if (t->dispatch) {
        header = spv_id(m); body = spv_id(m); cont = spv_id(m); done_label = spv_id(m); sw_merge = spv_id(m);
        t->merge_label = sw_merge;
        for (int b = 0; b < t->nblocks; b++) block_label[b] = spv_id(m);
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
        for (int b = 0; b < t->nblocks; b++) { w[k++] = b; w[k++] = block_label[b]; }
        spv_emit(&t->body, SpvOpSwitch, w, k);
    }
    translate_body(t);
    if (out->error[0]) goto done;
    if (t->fo) { rc = 0; goto done; }  // the analysis pass only needs writes and edges
    if (t->dispatch && !t->nested) {
        emitv(t, SpvOpLabel, 1, sw_merge);
        emitv(t, SpvOpBranch, 1, cont);
        emitv(t, SpvOpLabel, 1, cont);
        SpvId it = emit(t, SpvOpIAdd, t->t_u32, 2, ld(t, itervar), ku(t, 1));
        st(t, itervar, it);
        SpvId fin = emit(t, SpvOpLogicalOr, t->t_bool, 2,
                         emit(t, SpvOpUGreaterThanEqual, t->t_bool, 2, ld(t, t->pcvar), ku(t, t->nblocks)),
                         emit(t, SpvOpUGreaterThanEqual, t->t_bool, 2, it, ku(t, 1u << 16)));
        emitv(t, SpvOpBranchConditional, 3, fin, done_label, header);
        emitv(t, SpvOpLabel, 1, done_label);
    }
    out->kills = t->ps && t->emit_kill && t->exported;
    if (out->kills) {
        // pixels that never exported with their exec bit set are discarded, as on the GPU
        SpvId kill = spv_id(m), keep = spv_id(m);
        SpvId dead = emit(t, SpvOpIEqual, t->t_bool, 2, ld(t, t->exported), t->c0);
        emitv(t, SpvOpSelectionMerge, 2, keep, 0);
        emitv(t, SpvOpBranchConditional, 3, dead, kill, keep);
        emitv(t, SpvOpLabel, 1, kill);
        emitv(t, SpvOpKill, 0);
        emitv(t, SpvOpLabel, 1, keep);
    }
    emitv(t, SpvOpReturn, 0);

    // vertex position needs the builtin decoration
    if (t->out_pos) deco(t, t->out_pos, SpvDecorationBuiltIn, 1, SpvBuiltInPosition);

    // header sections
    SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityShader);
    SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityInt64);
    SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityPhysicalStorageBufferAddresses);
    SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityImageGatherExtended);
    SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityImageQuery);
    if (t->use_1d) SPV_OP(&m->caps, SpvOpCapability, SpvCapabilitySampled1D);
    if (t->out_clip) SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityClipDistance);
    if (t->out_cull) SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityCullDistance);
    if (t->use_storage_write) SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityStorageImageWriteWithoutFormat);
    if (t->use_min_lod) SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityMinLod);
    if (t->use_quad) {
        SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityGroupNonUniform);
        SPV_OP(&m->caps, SpvOpCapability, SpvCapabilityGroupNonUniformQuad);
    }
    SPV_OP(&m->memmodel, SpvOpMemoryModel, 5348 /*PhysicalStorageBuffer64*/, 1 /*GLSL450*/);
    uint32_t pre[2] = {t->cs ? SpvExecutionModelGLCompute : t->ps ? SpvExecutionModelFragment : SpvExecutionModelVertex, fn};
    spv_string_op(&m->entries, SpvOpEntryPoint, pre, 2, "main", t->iface, t->niface);
    if (t->ps) {
        SPV_OP(&m->modes, SpvOpExecutionMode, fn, SpvExecutionModeOriginUpperLeft);
        if (out->writes_depth) SPV_OP(&m->modes, SpvOpExecutionMode, fn, SpvExecutionModeDepthReplacing);
    } else if (t->cs) {
        SPV_OP(&m->modes, SpvOpExecutionMode, fn, SpvExecutionModeLocalSize, in->cs_size[0], in->cs_size[1], in->cs_size[2]);
    }
    spv_name(m, fn, "main");

    // private helpers before main; vbuf_load_fmt may call mem_load_u32, so it comes first
    if (t->fn_vbuf_load_fmt) emit_helper_vbuf_load_fmt(t);
    emit_mem_load_u32(t);

    // function: OpFunction, entry label, variables, body
    SpvWords* f = &m->funcs;
    SPV_OP(f, SpvOpFunction, t->t_void, fn, 0, spv_func_type0(m, t->t_void));
    SPV_OP(f, SpvOpLabel, entry_label);
    spv_emit0(&t->body, SpvOpFunctionEnd);
    out->spirv = spv_finish_function(m, &out->spirv_words, &t->vars, &t->body);
    rc = 0;
done:
    spv_free(&t->m);
    free(t->vars.w);
    free(t->body.w);
    free(t->blk);
    free(t->block_of_pc);
    free(t->insts);
    for (unsigned i = 0; i < 256; i++) if (t->lanes[i]) free(t->lanes[i]);
    free(t);
    return rc;
}

void gcn_translate_free(GcnShaderOut* out) {
    free(out->spirv);
    out->spirv = NULL;
}
