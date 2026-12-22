// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic pixel shader tests for block-scoped EXEC dataflow and Early-Z (OpKill elision).
// No device, window or game data.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/gcn_translate.h"
#include "../src/spirv.h"

typedef struct {
    uint32_t w[128];
    size_t n;
} Prog;

static void emit1(Prog* p, uint32_t x) {
    assert(p->n < sizeof p->w / sizeof *p->w);
    p->w[p->n++] = x;
}
static void SOP1(Prog* p, unsigned op, unsigned sd, unsigned s0) {
    emit1(p, 0xBE800000u | (sd << 16) | (op << 8) | s0);
}
static void SOP2(Prog* p, unsigned op, unsigned sd, unsigned s0, unsigned s1) {
    emit1(p, 0x80000000u | (op << 23) | (sd << 16) | (s1 << 8) | s0);
}
static void SOPC(Prog* p, unsigned op, unsigned s0, unsigned s1) {
    emit1(p, 0xBF000000u | (op << 16) | (s1 << 8) | s0);
}
static void SOPP(Prog* p, unsigned op, int simm) {
    emit1(p, 0xBF800000u | (op << 16) | ((uint32_t)simm & 0xffffu));
}
static void VOP1(Prog* p, unsigned op, unsigned vd, unsigned s0) {
    emit1(p, 0x7E000000u | (vd << 17) | (op << 9) | s0);
}
static void VOPC(Prog* p, unsigned op, unsigned s0, unsigned v1) {
    emit1(p, 0x7C000000u | (op << 17) | (v1 << 9) | s0);
}
static void EXP(Prog* p, unsigned en, unsigned tgt, unsigned done, unsigned vm,
                unsigned v0, unsigned v1, unsigned v2, unsigned v3) {
    emit1(p, 0xF8000000u | (vm << 12) | (done << 11) | (tgt << 4) | en);
    emit1(p, v0 | (v1 << 8) | (v2 << 16) | (v3 << 24));
}

enum {
    K0 = 128,
    F05 = 240,
    F1 = 242,
    F2 = 244,
    F4 = 246,
    VCC = 106,
    EXEC = 126,
    // SOP1 opcodes
    S_MOV_B32 = 3,
    S_MOV_B64 = 4,
    S_WQM_B64 = 10,
    S_SETPC_B64 = 32,
    S_AND_SAVEEXEC_B64 = 36,
    // SOP2 opcodes
    S_AND_B64 = 15,
    S_OR_B64 = 17,
    S_ANDN2_B64 = 21,
    // SOPC opcodes
    S_CMP_EQ_U32 = 6,
    // SOPP opcodes
    S_ENDPGM = 1,
    S_BRANCH = 2,
    S_CBRANCH_SCC1 = 5,
    S_CBRANCH_EXECZ = 8,
    S_CBRANCH_EXECNZ = 9,
    // VOP1 opcodes
    V_MOV_B32 = 1,
    // VOPC opcodes
    V_CMP_LT_F32 = 1,
    V_CMP_GT_F32 = 4,
    V_CMPX_LT_F32 = 0x11,
    V_CMPX_GT_F32 = 0x14,
    V_CMPSX_GT_F32 = 0x54,
};

static unsigned count_spv_op(const GcnShaderOut* out, uint32_t opcode) {
    unsigned n = 0;
    for (size_t i = 5; i < out->spirv_words;) {
        uint32_t len = out->spirv[i] >> 16;
        assert(len > 0 && i + len <= out->spirv_words);
        if ((out->spirv[i] & 0xffffu) == opcode) n++;
        i += len;
    }
    return n;
}

static const char* g_dump_dir;

static void check_ps(const char* name, const Prog* p, int want_kills, int want_select) {
    GcnShaderIn in = {.stage = GCN_STAGE_PS, .code = p->w, .code_dwords = p->n, .ps_input_ena = 0x302};
    GcnShaderOut out = {0};
    if (gcn_translate(&in, &out) != 0) {
        fprintf(stderr, "%s: gcn_translate failed: %s\n", name, out.error);
        exit(1);
    }
    if (out.unsupported) {
        fprintf(stderr, "%s: unexpected unsupported ops: %s\n", name, out.unsupported_list);
        exit(1);
    }
    unsigned kills = count_spv_op(&out, SpvOpKill);
    unsigned sels = count_spv_op(&out, SpvOpSelect);
    if (out.kills != want_kills || (kills > 0) != want_kills) {
        fprintf(stderr, "%s: kills=%d (want %d), SpvOpKill=%u\n", name, out.kills, want_kills, kills);
        exit(1);
    }
    if (want_select && sels == 0) {
        fprintf(stderr, "%s: expected SpvOpSelect for lane_active masking, got 0\n", name);
        exit(1);
    }
    if (g_dump_dir) {
        char path[512];
        snprintf(path, sizeof path, "%s/%s.spv", g_dump_dir, name);
        FILE* f = fopen(path, "wb");
        assert(f != NULL);
        assert(fwrite(out.spirv, 4, out.spirv_words, f) == out.spirv_words);
        fclose(f);
    }
    gcn_translate_free(&out);
}

int main(int argc, char** argv) {
    int no_earlyz = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "no-earlyz")) no_earlyz = 1;
        else if (!strcmp(argv[i], "--dump") && i + 1 < argc) g_dump_dir = argv[++i];
        else {
            fprintf(stderr, "usage: %s [no-earlyz] [--dump dir]\n", argv[0]);
            return 2;
        }
    }

    // 1a. Opaque PS with s_and_saveexec_b64 if/else restoring EXEC before exp mrt0 done vm.
    // Even with Early-Z restored (no OpKill), lane_active selects must stay intact for v_mov.
    {
        Prog p = {0};
        VOPC(&p, V_CMP_GT_F32, F1, 0);
        SOP1(&p, S_AND_SAVEEXEC_B64, 2, VCC);
        SOPP(&p, S_CBRANCH_EXECZ, 1);         // skip then (1 dword)
        VOP1(&p, V_MOV_B32, 1, F2);
        SOP2(&p, S_ANDN2_B64, EXEC, 2, EXEC);
        SOPP(&p, S_CBRANCH_EXECZ, 1);         // skip else (1 dword)
        VOP1(&p, V_MOV_B32, 1, F4);
        SOP1(&p, S_MOV_B64, EXEC, 2);         // restore EXEC
        EXP(&p, 15, 0, 1, 1, 0, 1, 2, 3);
        SOPP(&p, S_ENDPGM, 0);
        check_ps(no_earlyz ? "01a_if_else_no_opt" : "01a_if_else", &p, no_earlyz ? 1 : 0, 1);
    }

    // 1b. Opaque PS restoring EXEC via s_or_b64 exec, exec, saved.
    {
        Prog p = {0};
        VOPC(&p, V_CMP_GT_F32, F1, 0);
        SOP1(&p, S_AND_SAVEEXEC_B64, 2, VCC);
        SOPP(&p, S_CBRANCH_EXECZ, 1);
        VOP1(&p, V_MOV_B32, 1, F2);
        SOP2(&p, S_OR_B64, EXEC, EXEC, 2);
        EXP(&p, 15, 0, 1, 1, 0, 1, 2, 3);
        SOPP(&p, S_ENDPGM, 0);
        check_ps(no_earlyz ? "01b_or_restore_no_opt" : "01b_or_restore", &p, no_earlyz ? 1 : 0, 1);
    }

    // 2a. Alpha-test PS with exp null on kill path (single s_endpgm matching render.c code_length).
    {
        Prog p = {0};
        VOPC(&p, V_CMPX_GT_F32, F05, 0);
        SOPP(&p, S_CBRANCH_EXECZ, 3);         // jump past exp mrt0 (2 dw) + s_branch (1 dw)
        EXP(&p, 15, 0, 1, 1, 0, 1, 2, 3);
        SOPP(&p, S_BRANCH, 2);                // jump past exp null (2 dw) to s_endpgm
        EXP(&p, 0, 9, 1, 1, 0, 0, 0, 0);      // exp null done vm
        SOPP(&p, S_ENDPGM, 0);
        check_ps(no_earlyz ? "02a_exp_null_no_opt" : "02a_exp_null", &p, 1, 1);
    }

    // 2b. PS with exp null even after restoring EXEC (conservatively may_discard = 1).
    {
        Prog p = {0};
        VOPC(&p, V_CMP_GT_F32, F05, 0);
        SOP1(&p, S_AND_SAVEEXEC_B64, 2, VCC);
        SOP1(&p, S_MOV_B64, EXEC, 2);
        EXP(&p, 0, 9, 1, 1, 0, 0, 0, 0);      // exp null done vm
        SOPP(&p, S_ENDPGM, 0);
        check_ps(no_earlyz ? "02b_exp_null_restored_no_opt" : "02b_exp_null_restored", &p, 1, 0);
    }

    // 3a. PS exporting with narrowed EXEC (s_and_saveexec without restore).
    {
        Prog p = {0};
        VOPC(&p, V_CMP_GT_F32, F05, 0);
        SOP1(&p, S_AND_SAVEEXEC_B64, 2, VCC);
        EXP(&p, 15, 0, 1, 1, 0, 1, 2, 3);
        SOPP(&p, S_ENDPGM, 0);
        check_ps(no_earlyz ? "03a_narrow_saveexec_no_opt" : "03a_narrow_saveexec", &p, 1, 1);
    }

    // 3b. PS exporting after v_cmpx without restoring EXEC.
    {
        Prog p = {0};
        VOPC(&p, V_CMPX_GT_F32, F05, 0);
        EXP(&p, 15, 0, 1, 1, 0, 1, 2, 3);
        SOPP(&p, S_ENDPGM, 0);
        check_ps(no_earlyz ? "03b_narrow_vcmpx_no_opt" : "03b_narrow_vcmpx", &p, 1, 1);
    }

    // 3b2. PS exporting after signaling v_cmpsx without restoring EXEC.
    {
        Prog p = {0};
        VOPC(&p, V_CMPSX_GT_F32, F05, 0);
        EXP(&p, 15, 0, 1, 1, 0, 1, 2, 3);
        SOPP(&p, S_ENDPGM, 0);
        // v_cmpsx is decoded but not translated by do_valu; still must conservatively set kills=1.
        GcnShaderIn in = {.stage = GCN_STAGE_PS, .code = p.w, .code_dwords = p.n, .ps_input_ena = 0x302};
        GcnShaderOut out = {0};
        assert(gcn_translate(&in, &out) == 0);
        assert(out.kills == 1 && count_spv_op(&out, SpvOpKill) == 1);
        gcn_translate_free(&out);
    }

    // 3c. PS clobbering saved EXEC register before restoring EXEC.
    {
        Prog p = {0};
        VOPC(&p, V_CMP_GT_F32, F05, 0);
        SOP1(&p, S_AND_SAVEEXEC_B64, 2, VCC);
        SOP1(&p, S_MOV_B32, 2, K0);           // clobber s2 of s[2:3]
        SOP1(&p, S_MOV_B64, EXEC, 2);
        EXP(&p, 15, 0, 1, 1, 0, 1, 2, 3);
        SOPP(&p, S_ENDPGM, 0);
        check_ps(no_earlyz ? "03c_clobbered_save_no_opt" : "03c_clobbered_save", &p, 1, 1);
    }

    // 3d. PS restoring EXEC on only one branch of a merge before exp mrt0.
    {
        Prog p = {0};
        VOPC(&p, V_CMP_GT_F32, F05, 0);
        SOP1(&p, S_AND_SAVEEXEC_B64, 2, VCC);
        SOPP(&p, S_CBRANCH_EXECZ, 1);         // skip restore!
        SOP1(&p, S_MOV_B64, EXEC, 2);
        EXP(&p, 15, 0, 1, 1, 0, 1, 2, 3);
        SOPP(&p, S_ENDPGM, 0);
        check_ps(no_earlyz ? "03d_partial_restore_no_opt" : "03d_partial_restore", &p, 1, 1);
    }

    // 4a. PS with restored EXEC but an exit path to s_endpgm that skips exp.
    {
        Prog p = {0};
        VOPC(&p, V_CMP_GT_F32, F1, 0);
        SOP1(&p, S_AND_SAVEEXEC_B64, 2, VCC);
        VOP1(&p, V_MOV_B32, 1, F2);
        SOP1(&p, S_MOV_B64, EXEC, 2);
        SOPC(&p, S_CMP_EQ_U32, 0, K0);
        SOPP(&p, S_CBRANCH_SCC1, 2);          // jump past exp mrt0 (2 dw) to s_endpgm
        EXP(&p, 15, 0, 1, 1, 0, 1, 2, 3);
        SOPP(&p, S_ENDPGM, 0);
        check_ps(no_earlyz ? "04a_unexported_exit_dyn_no_opt" : "04a_unexported_exit_dyn", &p, 1, 1);
    }

    // 4b. PS with no EXEC mutation and a scalar branch to s_endpgm without exporting.
    if (!no_earlyz) {
        Prog p = {0};
        SOPC(&p, S_CMP_EQ_U32, 0, K0);
        SOPP(&p, S_CBRANCH_SCC1, 2);          // jump past exp mrt0 (2 dw) to s_endpgm
        EXP(&p, 15, 0, 1, 1, 0, 1, 2, 3);
        SOPP(&p, S_ENDPGM, 0);
        check_ps("04b_unexported_exit_scalar", &p, 1, 0);
    }

    // 5a. Opaque PS with s_wqm_b64 exec, exec at entry + if/else restoring EXEC before exp mrt0.
    {
        Prog p = {0};
        SOP1(&p, S_WQM_B64, EXEC, EXEC);
        VOPC(&p, V_CMP_GT_F32, F1, 0);
        SOP1(&p, S_AND_SAVEEXEC_B64, 2, VCC);
        SOPP(&p, S_CBRANCH_EXECZ, 1);
        VOP1(&p, V_MOV_B32, 1, F4);
        SOP1(&p, S_MOV_B64, EXEC, 2);
        EXP(&p, 15, 0, 1, 1, 0, 1, 2, 3);
        SOPP(&p, S_ENDPGM, 0);
        check_ps(no_earlyz ? "05a_wqm_opaque_no_opt" : "05a_wqm_opaque", &p, no_earlyz ? 1 : 0, 1);
    }

    // 5b. Kill then s_wqm_b64 exec, exec: WQM after narrowing EXEC must NOT clear may_discard.
    {
        Prog p = {0};
        VOPC(&p, V_CMPX_GT_F32, F05, 0);
        SOP1(&p, S_WQM_B64, EXEC, EXEC);
        EXP(&p, 15, 0, 1, 1, 0, 1, 2, 3);
        SOPP(&p, S_ENDPGM, 0);
        check_ps(no_earlyz ? "05b_wqm_after_kill_no_opt" : "05b_wqm_after_kill", &p, 1, 1);
    }

    // 5c. s_wqm_b64 exec, s[2:3] where s[2:3] was narrowed: must keep kills=1.
    {
        Prog p = {0};
        SOP1(&p, S_MOV_B64, 2, EXEC);
        SOP1(&p, S_WQM_B64, EXEC, EXEC);
        VOPC(&p, V_CMP_LT_F32, F05, 0);
        SOP2(&p, S_ANDN2_B64, 2, 2, VCC);
        SOP1(&p, S_WQM_B64, EXEC, 2);
        EXP(&p, 15, 0, 1, 1, 0, 1, 2, 3);
        SOPP(&p, S_ENDPGM, 0);
        check_ps(no_earlyz ? "05c_wqm_from_narrow_no_opt" : "05c_wqm_from_narrow", &p, 1, 1);
    }

    // 5d. Destiny-style alpha-test: intermediate WQM mrt1 export + narrowed final mrt0 export.
    {
        Prog p = {0};
        SOP1(&p, S_MOV_B64, 2, EXEC);
        VOPC(&p, V_CMP_LT_F32, F05, 0);
        SOP2(&p, S_ANDN2_B64, 2, 2, VCC);
        SOP2(&p, S_AND_B64, EXEC, EXEC, 2);
        SOP1(&p, S_WQM_B64, EXEC, EXEC);
        EXP(&p, 15, 1, 0, 0, 0, 1, 2, 3);
        SOP1(&p, S_MOV_B64, EXEC, 2);
        EXP(&p, 15, 0, 1, 1, 0, 1, 2, 3);
        SOPP(&p, S_ENDPGM, 0);
        check_ps(no_earlyz ? "05d_wqm_alpha_test_no_opt" : "05d_wqm_alpha_test", &p, 1, 1);
    }

    // 6. Indirect jump (s_setpc_b64 in PS): conservatively forces kills=1 even if EXEC looks restored.
    {
        Prog p = {0};
        VOPC(&p, V_CMP_GT_F32, F1, 0);
        SOP1(&p, S_AND_SAVEEXEC_B64, 2, VCC);
        SOP1(&p, S_MOV_B64, EXEC, 2);
        SOP1(&p, S_SETPC_B64, 0, 0);
        EXP(&p, 15, 0, 1, 1, 0, 1, 2, 3);
        SOPP(&p, S_ENDPGM, 0);
        check_ps(no_earlyz ? "06_indirect_jump_no_opt" : "06_indirect_jump", &p, 1, 1);
    }

    // 7. Loop narrowing EXEC per iteration, restoring saved all-ones EXEC after loop exit.
    {
        Prog p = {0};
        SOP1(&p, S_MOV_B64, 2, EXEC);
        VOPC(&p, V_CMPX_LT_F32, F1, 0);
        SOPP(&p, S_CBRANCH_EXECNZ, -2);       // loop back to v_cmpx
        SOP1(&p, S_MOV_B64, EXEC, 2);
        EXP(&p, 15, 0, 1, 1, 0, 1, 2, 3);
        SOPP(&p, S_ENDPGM, 0);
        check_ps(no_earlyz ? "07_loop_restore_no_opt" : "07_loop_restore", &p, no_earlyz ? 1 : 0, 1);
    }

    // 8. Pure depth-only opaque PS (exp null done vm, no EXEC mutation): stays kills=0.
    {
        Prog p = {0};
        EXP(&p, 0, 9, 1, 1, 0, 0, 0, 0);
        SOPP(&p, S_ENDPGM, 0);
        check_ps(no_earlyz ? "08_depth_only_null_no_opt" : "08_depth_only_null", &p, 0, 0);
    }

    printf("earlyz_test (%s): PASS\n", no_earlyz ? "no-earlyz" : "default");
    return 0;
}
