// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Offline unit and end-to-end tests for native/src/d1precomp.c (load-time shader precompiler).
// No game files, no Vulkan device, no window.
#ifdef NDEBUG
#error This standalone regression requires assertions; compile with -UNDEBUG.
#endif
#define _GNU_SOURCE
#include <assert.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include "../src/d1.h"
#include "../src/d1precomp.h"
#include "../src/gcn_translate.h"
#include "../src/render_int.h"
#include "../src/spirv.h"

// ---- Host stubs required by d1precomp.c when linked standalone ----

int g_verbose = 0;

void d1_log(const char* fmt, ...) {
    (void)fmt;
}

static u8* g_arena;
static size_t g_arena_size;
static Module g_fake_mod;
static int g_fake_mod_on;
static int g_detour_calls;
static int g_detour_fail_at = -1;

int d1_mem_valid(u64 addr, u64 len) {
    if (!g_arena || !addr || !len) return 0;
    u64 base = (u64)(uintptr_t)g_arena;
    u64 end = addr + len;
    if (end < addr) return 0;
    return addr >= base && end <= base + g_arena_size;
}

Module* d1_module_by_addr(u64 addr) {
    if (g_fake_mod_on && addr >= g_fake_mod.base && addr < g_fake_mod.base + g_fake_mod.size)
        return &g_fake_mod;
    return NULL;
}

int d1_detour(u64 va, const u8* span, u32 len, void (*cb)(u64* regs, float* xmm)) {
    (void)cb;
    int idx = g_detour_calls++;
    if (!g_arena || (g_detour_fail_at >= 0 && idx == g_detour_fail_at)) return 0;
    u8* site = g_arena + va;
    if (memcmp(site, span, len) != 0) return 0;
    // Simulate detour patching the site with a jmp + nops.
    memset(site, 0x90, len);
    site[0] = 0xE9;
    return 1;
}

int d1_draw_flatten(void)       { return 1; }
int d1_draw_direct_vsharp(void) { return 1; }
int d1_draw_dynamic_vbuf_fmt(void) { return 0; }
int d1vk_min_lod(void)          { return 1; }
int d1vk_vs_features(void)      { return GCN_VS_CLIP | GCN_VS_CULL | GCN_VS_PSIZE; }

// ---- Mock draw.c GPL receiver ----

static _Atomic int g_mock_gpl_ready;

typedef struct {
    int stage;
    int tier; // 0 = primary (d1_draw_precomp_spirv), 1 = secondary (d1_draw_precomp_spirv_lo)
    u32* spirv;
    size_t words;
} SubmittedSpirv;

static pthread_mutex_t g_sub_lock = PTHREAD_MUTEX_INITIALIZER;
static SubmittedSpirv g_sub[64];
static int g_n_sub;

int d1_draw_gpl_ready(void) {
    return atomic_load_explicit(&g_mock_gpl_ready, memory_order_acquire);
}

static void record_submitted(int stage, int tier, u32* spirv, size_t words) {
    assert(spirv != NULL);
    assert(words >= 5);
    assert(spirv[0] == 0x07230203u); // SPIR-V magic
    pthread_mutex_lock(&g_sub_lock);
    if (g_n_sub < (int)(sizeof(g_sub) / sizeof(g_sub[0]))) {
        g_sub[g_n_sub++] = (SubmittedSpirv){stage, tier, spirv, words};
    } else {
        free(spirv);
    }
    pthread_mutex_unlock(&g_sub_lock);
}

void d1_draw_precomp_spirv(int stage, u32* spirv, size_t words) {
    record_submitted(stage, 0, spirv, words);
}

void d1_draw_precomp_spirv_lo(int stage, u32* spirv, size_t words) {
    record_submitted(stage, 1, spirv, words);
}

static void clear_submitted(void) {
    pthread_mutex_lock(&g_sub_lock);
    for (int i = 0; i < g_n_sub; i++) free(g_sub[i].spirv);
    g_n_sub = 0;
    pthread_mutex_unlock(&g_sub_lock);
}

enum { SPV_DIM_3D = 2u, SPV_DIM_CUBE = 3u };

static int spirv_has_type_image_dim(const u32* spv, size_t words, u32 want_dim) {
    for (size_t i = 5; i < words; ) {
        u32 w = spv[i];
        u32 wc = w >> 16;
        u32 op = w & 0xffffu;
        if (!wc || i + wc > words) break;
        // OpTypeImage: word[0]=op, word[1]=result_id, word[2]=sampled_type, word[3]=Dim
        if (op == SpvOpTypeImage && wc >= 4 && spv[i + 3] == want_dim) return 1;
        i += wc;
    }
    return 0;
}

static int spirv_has_input_location(const u32* spv, size_t words, u32 want_loc) {
    for (size_t i = 5; i < words; ) {
        u32 w = spv[i];
        u32 wc = w >> 16;
        u32 op = w & 0xffffu;
        if (!wc || i + wc > words) break;
        // OpDecorate %id Location want_loc
        if (op == SpvOpDecorate && wc == 4 && spv[i + 2] == SpvDecorationLocation &&
            spv[i + 3] == want_loc)
            return 1;
        i += wc;
    }
    return 0;
}

// ---- Test 1: Bit-exact Gnm::generatePsShaderUsageTable (0xf82f30) ----

static void test_usage_table(void) {
    // ExportSemantic: low byte = semantic, high byte = outIndex
    // PixelInputSemantic: bits[7:0]=semantic, bits[9:8]=defaultVal, bit10=flat, bit12=isCustom
    const u16 vs_exp[] = {
        (u16)(0x00u | (0u << 8)),  // sem 0 -> outIndex 0
        (u16)(0x05u | (2u << 8)),  // sem 5 -> outIndex 2
        (u16)(0x09u | (7u << 8)),  // sem 9 -> outIndex 7
        (u16)(0x12u | (15u << 8)), // sem 0x12 -> outIndex 15
    };
    const u16 ps_in[] = {
        // 0: identity match (sem 0 -> offset 0, defaultVal=0, smooth)
        (u16)(0x00u),
        // 1: non-identity remap + flat bit 10 (sem 9 -> offset 7, defaultVal=2, flat=1)
        (u16)(0x09u | (2u << 8) | (1u << 10)),
        // 2: unmatched semantic -> fallback offset 0x20, defaultVal=3, smooth
        (u16)(0x44u | (3u << 8)),
        // 3: custom semantic bit 12 (sem 5 -> offset 2 | 0x20 = 0x22, defaultVal=1, flat forced by bit 12!)
        (u16)(0x05u | (1u << 8) | (1u << 12)),
        // 4: non-identity high index (sem 0x12 -> offset 15, defaultVal=0, flat=0)
        (u16)(0x12u),
    };

    u32 cntl[32];
    memset(cntl, 0xAA, sizeof cntl);
    d1_precomp_gen_ps_usage_table(cntl, vs_exp, 4, ps_in, 5);

    assert(cntl[0] == 0u);
    assert(cntl[1] == (7u | (2u << 8) | (1u << 10)));
    assert(cntl[2] == (0x20u | (3u << 8)));
    assert(cntl[3] == ((2u | 0x20u) | (1u << 8) | (1u << 10)));
    assert(cntl[4] == 15u);
    for (int i = 5; i < 32; i++) assert(cntl[i] == 0u);

    // Identity fallback preserves defaultVal, flat bit 10, and custom bit 12
    u32 id_cntl[32];
    d1_precomp_gen_identity_cntl(id_cntl, ps_in, 5);
    assert(id_cntl[0] == 0u);
    assert(id_cntl[1] == (1u | (2u << 8) | (1u << 10)));
    assert(id_cntl[2] == (2u | (3u << 8)));
    assert(id_cntl[3] == ((3u | 0x20u) | (1u << 8) | (1u << 10)));
    assert(id_cntl[4] == 4u);
    for (int i = 5; i < 32; i++) assert(id_cntl[i] == 0u);

    // Zero inputs clears entire table
    memset(cntl, 0xFF, sizeof cntl);
    d1_precomp_gen_ps_usage_table(cntl, vs_exp, 4, ps_in, 0);
    for (int i = 0; i < 32; i++) assert(cntl[i] == 0u);
}

// ---- Test 2: Gnmx::InputUsageSlot parsing & static T# GcnDescFn lookup ----

static void test_usage_slots_and_desc(void) {
    // Slots:
    //  [0] PtrExtendedUserData (0x1b): startReg=s2
    //  [1] ImmResource V# (0x00, regCount=0): apiSlot=0, startReg=s4 (must NOT match 8-dword T#)
    //  [2] ImmResource T# (0x00, regCount=1): apiSlot=3, startReg=s8 (direct user SGPR)
    //  [3] ImmResource T# (0x00, regCount=1): apiSlot=5, startReg=24 (EUD dword 8 = byte 32)
    //  [4] PtrResourceTable (0x13): chunk=0, startReg=s0 (direct SGPR resource table)
    //  [5] PtrResourceTable (0x13): chunk=1, startReg=32 (EUD dword 16 = byte 64, slots 128..255)
    const u8 slots[6 * 4] = {
        0x1b, 0,  2, 0,
        0x00, 0,  4, 0,
        0x00, 3,  8, 1,
        0x00, 5, 24, 1,
        0x13, 0,  0, 0,
        0x13, 1, 32, 0,
    };

    D1PrecompSlotMap map;
    d1_precomp_parse_usage_slots(slots, 6, &map);
    assert(map.eud_reg == 2);
    assert(map.n_imm == 3);
    assert(map.n_res_tbl == 2);

    D1PrecompStaticTex tex[4] = {
        {.slot = 3,   .tsharp = {0x11, 0, 0, 11u << 28, 0, 0, 0, 0}}, // Cube (type 11)
        {.slot = 5,   .tsharp = {0x22, 0, 0, 10u << 28, 0, 0, 0, 0}}, // 3D   (type 10)
        {.slot = 7,   .tsharp = {0x33, 0, 0, 13u << 28, 0, 0, 0, 0}}, // 2D array (type 13)
        {.slot = 130, .tsharp = {0x44, 0, 0,  9u << 28, 0, 0, 0, 0}}, // 2D in chunk 1 (slot 128+2)
    };

    u32 out[8];
    // 1. Direct SGPR immediate T# (s8 -> apiSlot 3 -> Cube)
    GcnRef r_imm_dir = {.user = 8, .nlevels = 0};
    assert(d1_precomp_desc_lookup(&map, tex, 4, &r_imm_dir, 8, out) == 0);
    assert(out[0] == 0x11 && (out[3] >> 28) == 11u);

    // 2. Direct SGPR immediate V# (s4, regCount=0) must NOT match T#
    GcnRef r_vsharp = {.user = 4, .nlevels = 0};
    assert(d1_precomp_desc_lookup(&map, tex, 4, &r_vsharp, 8, out) == -1);
    assert(d1_precomp_desc_lookup(&map, tex, 4, &r_imm_dir, 4, out) == -1);

    // 3. EUD immediate T# (s2 + 32 -> apiSlot 5 -> 3D)
    GcnRef r_imm_eud = {.user = 2, .nlevels = 1, .offs = {32, 0, 0}};
    assert(d1_precomp_desc_lookup(&map, tex, 4, &r_imm_eud, 8, out) == 0);
    assert(out[0] == 0x22 && (out[3] >> 28) == 10u);

    // 4. Direct ResourceTable (s0 + 7*32 -> apiSlot 7 -> 2D array)
    GcnRef r_rt_dir = {.user = 0, .nlevels = 1, .offs = {7 * 32, 0, 0}};
    assert(d1_precomp_desc_lookup(&map, tex, 4, &r_rt_dir, 8, out) == 0);
    assert(out[0] == 0x33 && (out[3] >> 28) == 13u);

    // 5. EUD-indirect ResourceTable chunk 1 (s2 + 64 -> + 2*32 -> apiSlot 130 -> 2D)
    GcnRef r_rt_eud = {.user = 2, .nlevels = 2, .offs = {64, 2 * 32, 0}};
    assert(d1_precomp_desc_lookup(&map, tex, 4, &r_rt_eud, 8, out) == 0);
    assert(out[0] == 0x44 && (out[3] >> 28) == 9u);

    // 6. Unbound slot falls back (-1)
    GcnRef r_miss = {.user = 0, .nlevels = 1, .offs = {15 * 32, 0, 0}};
    assert(d1_precomp_desc_lookup(&map, tex, 4, &r_miss, 8, out) == -1);
}

// ---- Synthetic guest arena builder (eboot globals + Tiger tag table + shaders + techniques) ----

static void write_u32(u8* p, u32 v) { memcpy(p, &v, 4); }
static void write_u64(u8* p, u64 v) { memcpy(p, &v, 8); }
static void write_s64(u8* p, s64 v) { memcpy(p, &v, 8); }
static void write_u16(u8* p, u16 v) { memcpy(p, &v, 2); }

typedef struct {
    u8* base;
    size_t cursor;
    // Tag table layout in arena:
    u64 tag_p0_va;
    u64 tag_table_va;
    u64 bucket0_entries_va;
} GuestArena;

static u64 arena_alloc(GuestArena* a, size_t bytes, size_t align) {
    a->cursor = (a->cursor + align - 1u) & ~(align - 1u);
    assert(a->cursor + bytes <= g_arena_size);
    u64 va = (u64)(uintptr_t)(a->base + a->cursor);
    memset(a->base + a->cursor, 0, bytes);
    a->cursor += bytes;
    return va;
}

static void arena_init(GuestArena* a) {
    // Map a single 48 MiB arena so eboot_base + 0x2708600 fits cleanly inside valid guest RAM.
    g_arena_size = 48u << 20;
    g_arena = mmap(NULL, g_arena_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(g_arena != MAP_FAILED);
    a->base = g_arena;
    // Reserve [0 .. 0x2800000) for synthetic eboot globals (0x1a238a0, 0x2707ed1, 0x2707f50).
    a->cursor = 0x2800000u;

    // Set up Tiger tag table at eboot + 0x1a238a0 -> p0 -> table (bucket 0: 64 entries, stride 0x20).
    a->tag_p0_va = arena_alloc(a, 16, 16);
    a->tag_table_va = arena_alloc(a, 0x40 * 16, 64);
    a->bucket0_entries_va = arena_alloc(a, 0x20 * 64, 64);

    u64 eboot = (u64)(uintptr_t)g_arena;
    write_u64(g_arena + 0x1a238a0, a->tag_p0_va);
    write_u64((u8*)(uintptr_t)a->tag_p0_va, a->tag_table_va);
    // Bucket 0 descriptor (0x40 bytes): +0x10 entries, +0x30 stride=0x20, +0x34 off_mask=-1 (0xffffffff).
    write_u64((u8*)(uintptr_t)(a->tag_table_va + 0x10), a->bucket0_entries_va);
    write_u32((u8*)(uintptr_t)(a->tag_table_va + 0x30), 0x20u);
    write_u32((u8*)(uintptr_t)(a->tag_table_va + 0x34), 0xffffffffu);

    // Initialize core technique table to 0xffffffff (empty) and ready=0.
    memset(g_arena + 0x2707f50, 0xff, 416u * 4u);
    g_arena[0x2707ed1] = 0;

    d1_precomp_set_guest_base(eboot, 25); // 25 ms defer window for fast tests
}

static void arena_destroy(void) {
    if (g_arena) {
        munmap(g_arena, g_arena_size);
        g_arena = NULL;
        g_arena_size = 0;
    }
    g_fake_mod_on = 0;
}

static void arena_register_tag(GuestArena* a, u32 idx, u16 flags, u32 ref_id, u64 data_va) {
    assert(idx < 64u);
    u64 entry_va = a->bucket0_entries_va + (u64)idx * 0x20ull;
    u8* e = (u8*)(uintptr_t)entry_va;
    write_u16(e + 0x04, flags);
    write_u64(e + 0x08, entry_va - data_va); // exact inverse of entry_va - rel
    write_u32(e + 0x10, ref_id);
}

static void write_pgm(u8* hdr, u64 code_va) {
    write_u32(hdr + 0x08, (u32)(code_va >> 8));
    write_u32(hdr + 0x0c, (u32)(code_va >> 40));
}

// Synthetic GCN shader snippets (256-byte aligned for PGM_LO/HI encoding).
static u64 alloc_code(GuestArena* a, const u32* words, size_t n) {
    u64 va = arena_alloc(a, n * 4u, 256);
    memcpy((void*)(uintptr_t)va, words, n * 4u);
    return va;
}

// Minimal VS: export pos0 (target 12) + param0 (target 32), s_endpgm.
static const u32 k_vs_code[] = {
    0xF80008CFu, 0x00000000u, // exp pos0, v0, v0, v0, v0 done
    0xF800020Fu, 0x00000000u, // exp param0, v0, v0, v0, v0
    0xBF810000u,              // s_endpgm
};
// Minimal fetch shader: s_setpc_b64 s[0:1] (SOP1 op=32 -> 0xBE802000).
static const u32 k_fetch_code[] = {
    0xBE802000u,              // s_setpc_b64 s[0:1]
};
// Minimal PS with v_interp_p1/p2 on attr 0 + MIMG sample from s[0:7] + s[8:11] + exp mrt0 + s_endpgm.
static const u32 k_ps_sample_code[] = {
    0xC8000000u,              // v_interp_p1_f32 v0, v0, attr0.x
    0xC8010001u,              // v_interp_p2_f32 v0, v1, attr0.x
    0xF0800100u, 0x00400004u, // image_sample v0, v4, s[0:7], s[8:11] dmask:0x1
    0xF800080Fu, 0x00000000u, // exp mrt0, v0, v0, v0, v0 done
    0xBF810000u,              // s_endpgm
};
// Pure no-input PS: exp mrt0 + s_endpgm.
static const u32 k_ps_solo_code[] = {
    0x7E000280u,              // v_mov_b32 v0, 0
    0xF800080Fu, 0x00000000u, // exp mrt0, v0, v0, v0, v0 done
    0xBF810000u,              // s_endpgm
};

// ---- Test 3: End-to-end Order A, Order B, standalone fallback, core table, dedup, GPL gate, invalid mem ----

static void test_end_to_end(void) {
    GuestArena a;
    arena_init(&a);
    d1_precomp_reset_for_test();
    clear_submitted();

    // Gate GPL off initially to verify workers wait for d1_draw_gpl_ready().
    atomic_store_explicit(&g_mock_gpl_ready, 0, memory_order_release);
    assert(d1_precomp_start_workers(2) == 2);

    // 1. Build synthetic VS resource (tag 1): exports sem 7 at outIndex 3!
    u64 vs_code_va = alloc_code(&a, k_vs_code, sizeof(k_vs_code) / 4);
    u64 fetch_va = alloc_code(&a, k_fetch_code, sizeof(k_fetch_code) / 4);
    u64 vs_res_va = arena_alloc(&a, 0x80, 16);
    u8* vs_res = (u8*)(uintptr_t)vs_res_va;
    write_u64(vs_res + 0x08, fetch_va);
    write_u32(vs_res + 0x10, 0u); // flags != 2 -> has fetch shader
    u8* vs_hdr = vs_res + 0x14;
    vs_hdr[0x03] = 0; // nUsage
    write_pgm(vs_hdr, vs_code_va);
    write_u32(vs_hdr + 0x20, 0u); // PA_CL_VS_OUT_CNTL
    vs_hdr[0x24] = 0; // nIn
    vs_hdr[0x25] = 1; // nExp = 1
    write_u16(vs_hdr + 0x28, (u16)(0x07u | (3u << 8))); // sem 7 -> outIndex 3!
    arena_register_tag(&a, 1, 0x0001u, 0, vs_res_va);

    // 2. Build static Cube texture tag (tag 2) and static 3D texture tag (tag 3).
    u64 tex_cube_va = arena_alloc(&a, 32, 16);
    write_u32((u8*)(uintptr_t)(tex_cube_va + 12), 11u << 28); // type 11 = Cube
    arena_register_tag(&a, 2, 0x0001u, 0, tex_cube_va);

    u64 tex_3d_va = arena_alloc(&a, 32, 16);
    write_u32((u8*)(uintptr_t)(tex_3d_va + 12), 10u << 28); // type 10 = 3D
    arena_register_tag(&a, 3, 0x0001u, 0, tex_3d_va);

    // 3. Build Order A PS (tag 4): already patched, uses ImmResource T# apiSlot=0 at s0, input sem 7.
    u64 ps_a_code_va = alloc_code(&a, k_ps_sample_code, sizeof(k_ps_sample_code) / 4);
    u64 ps_a_va = arena_alloc(&a, 0x80, 16);
    u8* ps_a = (u8*)(uintptr_t)ps_a_va;
    ps_a[0x03] = 1; // 1 InputUsageSlot
    write_pgm(ps_a, ps_a_code_va);
    write_u32(ps_a + 0x1c, 0x4u);       // SPI_SHADER_COL_FORMAT
    write_u32(ps_a + 0x20, 0x00000002u); // SPI_PS_INPUT_ENA (persp_center)
    write_u32(ps_a + 0x24, 0x00000002u); // SPI_PS_INPUT_ADDR
    write_u32(ps_a + 0x28, 1u);         // n_interp = 1
    ps_a[0x38] = 1;                     // m_numInputSemantics = 1
    // InputUsageSlot[0]: ImmResource (0x00), apiSlot=0, startReg=0, regCount=1 (8 dwords T#)
    ps_a[0x3c + 0] = 0x00; ps_a[0x3c + 1] = 0; ps_a[0x3c + 2] = 0; ps_a[0x3c + 3] = 1;
    // PixelInputSemantic[0] at +0x40: sem 7
    write_u16(ps_a + 0x40, 0x0007u);
    arena_register_tag(&a, 4, 0x0001u, 0, ps_a_va);

    // 4. Build Technique A (tag 5): pairs VS (1) + PS A (4) + static Cube texture (2) at slot 0.
    u64 tech_a_va = arena_alloc(&a, 0x340, 16);
    u8* tech_a = (u8*)(uintptr_t)tech_a_va;
    tech_a[0x08] = 1; // kind = VS+PS
    write_u32(tech_a + 0x28, 1u);  // vs_tag_id = 1
    write_u32(tech_a + 0x2a8, 4u); // ps_tag_id = 4
    // ps_stage at +0x2b8: count=1, rel_off -> array at (stage+8) + rel_off + 0x10
    u64 stex_a_blk = arena_alloc(&a, 0x20, 16);
    write_s64(tech_a + 0x2b8 + 0x00, 1);
    write_s64(tech_a + 0x2b8 + 0x08, (s64)(stex_a_blk - (tech_a_va + 0x2b8 + 0x08)));
    write_u32((u8*)(uintptr_t)(stex_a_blk + 0x10), 0u); // slot 0
    write_u32((u8*)(uintptr_t)(stex_a_blk + 0x14), 2u); // tex_tag_id = 2 (Cube)
    arena_register_tag(&a, 5, 0x0010u, 0x8080beefu, tech_a_va);

    // Order A firing: VS patched -> PS patched (deferred!) -> Technique A claims PS A!
    d1_precomp_on_vs(vs_res_va);
    d1_precomp_on_ps(ps_a_va, 0);
    d1_precomp_on_technique(tech_a_va);

    // Verify nothing translated yet while GPL is not ready!
    usleep(15000);
    pthread_mutex_lock(&g_sub_lock);
    assert(g_n_sub == 0);
    pthread_mutex_unlock(&g_sub_lock);

    // Flip GPL ready and drain!
    atomic_store_explicit(&g_mock_gpl_ready, 1, memory_order_release);
    d1_precomp_drain();

    // Expect exactly 2 shaders: 1 VS + 1 paired PS (Cube + remapped Location 3!), zero fallback!
    D1PrecompStats st;
    d1_precomp_get_stats(&st);
    assert(st.vs_queued == 1);
    assert(st.ps_paired == 1);
    assert(st.ps_fallback == 0);
    assert(st.xlat_ok == 2);
    assert(st.xlat_fail == 0);
    assert(st.xlat_gaps == 0);

    pthread_mutex_lock(&g_sub_lock);
    assert(g_n_sub == 2);
    int saw_vs = 0, saw_ps_cube_loc3 = 0;
    for (int i = 0; i < g_n_sub; i++) {
        if (g_sub[i].stage == GCN_STAGE_VS) saw_vs = 1;
        if (g_sub[i].stage == GCN_STAGE_PS) {
            // SPV_DIM_CUBE == 3, and VS exported sem 7 at outIndex 3 -> Location 3!
            assert(spirv_has_type_image_dim(g_sub[i].spirv, g_sub[i].words, SPV_DIM_CUBE));
            assert(spirv_has_input_location(g_sub[i].spirv, g_sub[i].words, 3u));
            saw_ps_cube_loc3 = 1;
        }
    }
    pthread_mutex_unlock(&g_sub_lock);
    assert(saw_vs && saw_ps_cube_loc3);

    // 5. Deduplication check: re-firing identical VS and Technique A produces 0 new translations!
    d1_precomp_on_vs(vs_res_va);
    d1_precomp_on_technique(tech_a_va);
    d1_precomp_drain();
    d1_precomp_get_stats(&st);
    assert(st.xlat_ok == 2);
    assert(st.dedup >= 2);

    // 6. Order B firing: Technique B arrives BEFORE PS B's PGM_LO/HI is patched!
    u64 ps_b_code_va = alloc_code(&a, k_ps_sample_code, sizeof(k_ps_sample_code) / 4);
    u64 ps_b_va = arena_alloc(&a, 0x80, 16);
    u8* ps_b = (u8*)(uintptr_t)ps_b_va;
    ps_b[0x03] = 1;
    write_u32(ps_b + 0x08, 0u);
    write_u32(ps_b + 0x0c, 0xffffffffu); // UNPATCHED sentinel!
    write_u32(ps_b + 0x1c, 0x4u);
    write_u32(ps_b + 0x20, 0x00000002u);
    write_u32(ps_b + 0x24, 0x00000002u);
    write_u32(ps_b + 0x28, 1u);
    ps_b[0x38] = 1;
    ps_b[0x3c + 0] = 0x00; ps_b[0x3c + 1] = 0; ps_b[0x3c + 2] = 0; ps_b[0x3c + 3] = 1;
    write_u16(ps_b + 0x40, 0x0007u);
    arena_register_tag(&a, 6, 0x0001u, 0, ps_b_va);

    u64 tech_b_va = arena_alloc(&a, 0x340, 16);
    u8* tech_b = (u8*)(uintptr_t)tech_b_va;
    tech_b[0x08] = 1;
    write_u32(tech_b + 0x28, 1u);  // vs_tag_id = 1
    write_u32(tech_b + 0x2a8, 6u); // ps_tag_id = 6
    u64 stex_b_blk = arena_alloc(&a, 0x20, 16);
    write_s64(tech_b + 0x2b8 + 0x00, 1);
    write_s64(tech_b + 0x2b8 + 0x08, (s64)(stex_b_blk - (tech_b_va + 0x2b8 + 0x08)));
    write_u32((u8*)(uintptr_t)(stex_b_blk + 0x10), 0u); // slot 0
    write_u32((u8*)(uintptr_t)(stex_b_blk + 0x14), 3u); // tex_tag_id = 3 (3D!)
    arena_register_tag(&a, 7, 0x0010u, 0x8080beefu, tech_b_va);

    clear_submitted();
    // Technique B arrives first while PS B is unpatched:
    d1_precomp_on_technique(tech_b_va);
    d1_precomp_drain();
    // PS B shouldn't be translated yet (VS was already dedup'd):
    pthread_mutex_lock(&g_sub_lock);
    assert(g_n_sub == 0);
    pthread_mutex_unlock(&g_sub_lock);

    // Now patch PS B's PGM_LO/HI and fire pkg PS hook!
    write_pgm(ps_b, ps_b_code_va);
    d1_precomp_on_ps(ps_b_va, 0);
    d1_precomp_drain();

    // Must translate PS B with 3D texture (SpvDim3D == 2) — NOT deduplicated against Cube!
    pthread_mutex_lock(&g_sub_lock);
    assert(g_n_sub == 1);
    assert(g_sub[0].stage == GCN_STAGE_PS);
    assert(spirv_has_type_image_dim(g_sub[0].spirv, g_sub[0].words, SPV_DIM_3D));
    assert(spirv_has_input_location(g_sub[0].spirv, g_sub[0].words, 3u));
    pthread_mutex_unlock(&g_sub_lock);

    // 7. Package PS with inputs and no technique must NOT waste a ps_solo fallback;
    //    builtin PS with inputs and no technique DOES fall back after defer_ms.
    clear_submitted();
    u64 ps_solo_code_va = alloc_code(&a, k_ps_solo_code, sizeof(k_ps_solo_code) / 4);
    u64 ps_solo_va = arena_alloc(&a, 0x80, 16);
    u8* ps_solo = (u8*)(uintptr_t)ps_solo_va;
    ps_solo[0x03] = 0;
    write_pgm(ps_solo, ps_solo_code_va);
    write_u32(ps_solo + 0x1c, 0x4u);
    ps_solo[0x38] = 1; // has 1 input semantic
    write_u16(ps_solo + 0x3c, 0x0001u);

    d1_precomp_on_ps(ps_solo_va, 0); // package PS -> skipped until owning technique arrives
    d1_precomp_drain();
    d1_precomp_get_stats(&st);
    assert(st.ps_fallback == 0);
    pthread_mutex_lock(&g_sub_lock);
    assert(g_n_sub == 0);
    pthread_mutex_unlock(&g_sub_lock);

    d1_precomp_on_ps(ps_solo_va, 1); // builtin PS -> deferred fallback translates with identity cntl
    d1_precomp_drain();
    d1_precomp_get_stats(&st);
    assert(st.ps_fallback == 1);
    pthread_mutex_lock(&g_sub_lock);
    assert(g_n_sub == 1 && g_sub[0].stage == GCN_STAGE_PS);
    pthread_mutex_unlock(&g_sub_lock);

    // 8. Core technique table scan discovers s_tfx_technique class ID (0x8080beef)!
    write_u32(g_arena + 0x2707f50 + 0 * 4, 5u); // tag 5 (Technique A, class 0x8080beef)
    g_arena[0x2707ed1] = 1;                     // ready flag
    d1_precomp_scan_core_techniques();
    d1_precomp_drain();
    d1_precomp_get_stats(&st);
    assert(st.tech_class_id == 0x8080beefu);
    assert(st.core_tech == 1);

    // 9. Invalid memory & truncated bytecode rejection (must never crash or produce SPIR-V).
    clear_submitted();
    u64 inv_before = st.invalid;
    d1_precomp_on_vs(0xdeadbeef0000ull);
    d1_precomp_on_ps(0xdeadbeef0000ull, 0);
    d1_precomp_on_technique(0xdeadbeef0000ull);

    // Truncated shader (unmapped before s_endpgm)
    u64 bad_ps_va = arena_alloc(&a, 0x80, 16);
    u8* bad_ps = (u8*)(uintptr_t)bad_ps_va;
    write_pgm(bad_ps, 0x12340000ull); // unmapped code_va
    d1_precomp_on_ps(bad_ps_va, 1);

    d1_precomp_drain();
    d1_precomp_get_stats(&st);
    assert(st.invalid >= inv_before + 4);
    pthread_mutex_lock(&g_sub_lock);
    assert(g_n_sub == 0);
    pthread_mutex_unlock(&g_sub_lock);

    d1_precomp_stats();
    d1_precomp_shutdown();
    clear_submitted();
    arena_destroy();
}

// ---- Test 4: Multi-technique Order-B pairing, Order-B VS static textures, and builtin shader table ----

static void test_multi_order_b_and_builtin_table(void) {
    GuestArena a;
    arena_init(&a);
    d1_precomp_reset_for_test();
    clear_submitted();

    atomic_store_explicit(&g_mock_gpl_ready, 1, memory_order_release);
    assert(d1_precomp_start_workers(2) == 2);

    // Two VSs exporting sem 7 at DIFFERENT outIndex (2 vs 5), plus static Cube (tag 2) and 3D (tag 3).
    u64 vs_code_va = alloc_code(&a, k_vs_code, sizeof(k_vs_code) / 4);
    u64 fetch_va = alloc_code(&a, k_fetch_code, sizeof(k_fetch_code) / 4);

    u64 vs1_va = arena_alloc(&a, 0x80, 16);
    u8* vs1 = (u8*)(uintptr_t)vs1_va;
    write_u64(vs1 + 0x08, fetch_va);
    write_u32(vs1 + 0x10, 0u);
    write_pgm(vs1 + 0x14, vs_code_va);
    vs1[0x14 + 0x25] = 1;
    write_u16(vs1 + 0x14 + 0x28, (u16)(0x07u | (2u << 8))); // sem 7 -> outIndex 2
    arena_register_tag(&a, 10, 0x0001u, 0, vs1_va);

    u64 vs2_va = arena_alloc(&a, 0x80, 16);
    u8* vs2 = (u8*)(uintptr_t)vs2_va;
    write_u64(vs2 + 0x08, fetch_va);
    write_u32(vs2 + 0x10, 0u);
    write_pgm(vs2 + 0x14, vs_code_va);
    vs2[0x14 + 0x25] = 1;
    write_u16(vs2 + 0x14 + 0x28, (u16)(0x07u | (5u << 8))); // sem 7 -> outIndex 5
    arena_register_tag(&a, 11, 0x0001u, 0, vs2_va);

    u64 tex_cube_va = arena_alloc(&a, 32, 16);
    write_u32((u8*)(uintptr_t)(tex_cube_va + 12), 11u << 28);
    arena_register_tag(&a, 12, 0x0001u, 0, tex_cube_va);

    u64 tex_3d_va = arena_alloc(&a, 32, 16);
    write_u32((u8*)(uintptr_t)(tex_3d_va + 12), 10u << 28);
    arena_register_tag(&a, 13, 0x0001u, 0, tex_3d_va);

    // Unpatched PS shared by TWO techniques (different VS exports + different static textures)!
    u64 ps_code_va = alloc_code(&a, k_ps_sample_code, sizeof(k_ps_sample_code) / 4);
    u64 ps_va = arena_alloc(&a, 0x80, 16);
    u8* ps = (u8*)(uintptr_t)ps_va;
    ps[0x03] = 1;
    write_u32(ps + 0x0c, 0xffffffffu); // unpatched
    write_u32(ps + 0x1c, 0x4u);
    write_u32(ps + 0x20, 0x00000002u);
    write_u32(ps + 0x24, 0x00000002u);
    write_u32(ps + 0x28, 1u);
    ps[0x38] = 1;
    ps[0x3c + 0] = 0x00; ps[0x3c + 1] = 0; ps[0x3c + 2] = 0; ps[0x3c + 3] = 1;
    write_u16(ps + 0x40, 0x0007u);
    arena_register_tag(&a, 14, 0x0001u, 0, ps_va);

    u64 t1_va = arena_alloc(&a, 0x340, 16);
    u8* t1 = (u8*)(uintptr_t)t1_va;
    t1[0x08] = 1;
    write_u32(t1 + 0x28, 10u);
    write_u32(t1 + 0x2a8, 14u);
    u64 st1 = arena_alloc(&a, 0x20, 16);
    write_s64(t1 + 0x2b8 + 0x00, 1);
    write_s64(t1 + 0x2b8 + 0x08, (s64)(st1 - (t1_va + 0x2b8 + 0x08)));
    write_u32((u8*)(uintptr_t)(st1 + 0x10), 0u);
    write_u32((u8*)(uintptr_t)(st1 + 0x14), 12u); // Cube

    u64 t2_va = arena_alloc(&a, 0x340, 16);
    u8* t2 = (u8*)(uintptr_t)t2_va;
    t2[0x08] = 1;
    write_u32(t2 + 0x28, 11u);
    write_u32(t2 + 0x2a8, 14u);
    u64 st2 = arena_alloc(&a, 0x20, 16);
    write_s64(t2 + 0x2b8 + 0x00, 1);
    write_s64(t2 + 0x2b8 + 0x08, (s64)(st2 - (t2_va + 0x2b8 + 0x08)));
    write_u32((u8*)(uintptr_t)(st2 + 0x10), 0u);
    write_u32((u8*)(uintptr_t)(st2 + 0x14), 13u); // 3D

    // Both techniques arrive BEFORE PS is patched:
    d1_precomp_on_technique(t1_va);
    d1_precomp_on_technique(t2_va);
    d1_precomp_drain();
    clear_submitted();

    // Now patch PS and trigger pkg PS hook -> BOTH pairings must be preserved and translated!
    write_pgm(ps, ps_code_va);
    d1_precomp_on_ps(ps_va, 0);
    d1_precomp_drain();

    pthread_mutex_lock(&g_sub_lock);
    assert(g_n_sub == 2);
    int saw_cube_loc2 = 0, saw_3d_loc5 = 0;
    int n_tier0 = 0, n_tier1 = 0;
    for (int i = 0; i < g_n_sub; i++) {
        assert(g_sub[i].stage == GCN_STAGE_PS);
        if (g_sub[i].tier == 0) n_tier0++;
        else n_tier1++;
        if (spirv_has_type_image_dim(g_sub[i].spirv, g_sub[i].words, SPV_DIM_CUBE) &&
            spirv_has_input_location(g_sub[i].spirv, g_sub[i].words, 2u))
            saw_cube_loc2 = 1;
        if (spirv_has_type_image_dim(g_sub[i].spirv, g_sub[i].words, SPV_DIM_3D) &&
            spirv_has_input_location(g_sub[i].spirv, g_sub[i].words, 5u))
            saw_3d_loc5 = 1;
    }
    pthread_mutex_unlock(&g_sub_lock);
    assert(saw_cube_loc2 && saw_3d_loc5);
    assert(n_tier0 == 1 && n_tier1 == 1); // first (stage, code) variant primary, second routed to _lo!

    // Package PS with n_in == 0 and n_usage > 0 defers briefly for technique pairing, then falls
    // back if no technique claims it (so standalone fullscreen/resolve shaders are still precompiled).
    clear_submitted();
    D1PrecompStats st_u0, st_u1;
    d1_precomp_get_stats(&st_u0);
    static const u32 k_ps_u_code[] = {
        0x7E000281u,              // v_mov_b32 v0, 1 (distinct bytecode from k_ps_solo_code)
        0xF800080Fu, 0x00000000u, // exp mrt0, v0, v0, v0, v0 done
        0xBF810000u,              // s_endpgm
    };
    u64 ps_u_code_va = alloc_code(&a, k_ps_u_code, sizeof(k_ps_u_code) / 4);
    u64 ps_u_va = arena_alloc(&a, 0x80, 16);
    u8* ps_u = (u8*)(uintptr_t)ps_u_va;
    ps_u[0x03] = 1; // n_usage = 1, n_in = 0
    write_pgm(ps_u, ps_u_code_va);
    write_u32(ps_u + 0x1c, 0x4u);
    ps_u[0x3c + 0] = 0x00; ps_u[0x3c + 1] = 0; ps_u[0x3c + 2] = 0; ps_u[0x3c + 3] = 1;
    d1_precomp_on_ps(ps_u_va, 0);
    d1_precomp_drain();
    d1_precomp_get_stats(&st_u1);
    assert(st_u1.ps_fallback == st_u0.ps_fallback + 1);
    pthread_mutex_lock(&g_sub_lock);
    assert(g_n_sub == 1 && g_sub[0].stage == GCN_STAGE_PS && g_sub[0].tier == 0);
    pthread_mutex_unlock(&g_sub_lock);

    // Test builtin shader table hook (0x7e4fb6): [tbl+0x20]=vs1 paired with PS at [tbl+0x28].
    clear_submitted();
    u64 ps_b_code_va = alloc_code(&a, k_ps_solo_code, sizeof(k_ps_solo_code) / 4);
    u64 ps_b_va = arena_alloc(&a, 0x80, 16);
    u8* ps_b = (u8*)(uintptr_t)ps_b_va;
    write_pgm(ps_b, ps_b_code_va);
    write_u32(ps_b + 0x1c, 0x4u);
    u64 tbl_va = arena_alloc(&a, 0x90, 16);
    write_u64((u8*)(uintptr_t)(tbl_va + 0x20), vs1_va);
    write_u64((u8*)(uintptr_t)(tbl_va + 0x28), ps_b_va);
    d1_precomp_on_builtin_table(tbl_va);
    d1_precomp_drain();

    D1PrecompStats st;
    d1_precomp_get_stats(&st);
    assert(st.builtin_tbl == 1);
    assert(st.pend_evict == 0);
    pthread_mutex_lock(&g_sub_lock);
    assert(g_n_sub == 1 && g_sub[0].stage == GCN_STAGE_PS);
    pthread_mutex_unlock(&g_sub_lock);

    d1_precomp_shutdown();
    clear_submitted();
    arena_destroy();
}

// ---- Test 5: Boot byte-pinning, D1_LOAD_PRECOMP opt-in, and partial detour rollback ----

static void test_boot_validation_and_rollback(void) {
    static const struct { u64 va; u32 len; u8 bytes[8]; } sites[7] = {
        {0x7d4955, 5, {0x5B, 0x41, 0x5E, 0x5D, 0xC3}},
        {0x7e5104, 5, {0x48, 0x83, 0xC4, 0x38, 0x5B}},
        {0x7d4c09, 5, {0x5B, 0x41, 0x5E, 0x5D, 0xC3}},
        {0x7e51ef, 5, {0x48, 0x83, 0xC4, 0x28, 0x5B}},
        {0x7e4fb6, 7, {0x48, 0x81, 0xC4, 0xD8, 0x00, 0x00, 0x00}},
        {0x0d2660, 6, {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57}},
        {0x821bc1, 5, {0x5B, 0x41, 0x5E, 0x5D, 0xC3}},
    };

    GuestArena a;
    arena_init(&a);
    d1_precomp_reset_for_test();
    g_fake_mod = (Module){.base = (u64)(uintptr_t)g_arena, .size = 0x2800000u};
    g_fake_mod_on = 1;

    for (int i = 0; i < 7; i++) memcpy(g_arena + sites[i].va, sites[i].bytes, sites[i].len);

    // 1. Without D1_LOAD_PRECOMP=1, boot touches no site.
    unsetenv("D1_LOAD_PRECOMP");
    g_detour_calls = 0;
    g_detour_fail_at = -1;
    assert(d1_precomp_boot() == 0);
    assert(g_detour_calls == 0);
    setenv("D1_LOAD_PRECOMP", "1", 1);

    // 2. One mismatched byte disables boot all-or-nothing without installing any detour.
    g_arena[sites[5].va + 2] ^= 0xffu;
    g_detour_calls = 0;
    assert(d1_precomp_boot() == 0);
    assert(g_detour_calls == 0);
    g_arena[sites[5].va + 2] ^= 0xffu;

    // 3. Partial detour failure on hook #3 rolls back hooks #0..#2 to exact original bytes.
    g_detour_calls = 0;
    g_detour_fail_at = 3;
    assert(d1_precomp_boot() == 0);
    assert(g_detour_calls == 4);
    for (int i = 0; i < 7; i++)
        assert(memcmp(g_arena + sites[i].va, sites[i].bytes, sites[i].len) == 0);

    // 4. Clean boot installs all 7 hooks and starts workers.
    g_detour_calls = 0;
    g_detour_fail_at = -1;
    atomic_store_explicit(&g_mock_gpl_ready, 1, memory_order_release);
    assert(d1_precomp_boot() == 1);
    assert(g_detour_calls == 7);
    for (int i = 0; i < 7; i++) assert(g_arena[sites[i].va] == 0xE9);

    d1_precomp_shutdown();
    arena_destroy();
}

int main(void) {
    alarm(15);
    test_usage_table();
    test_usage_slots_and_desc();
    test_end_to_end();
    test_multi_order_b_and_builtin_table();
    test_boot_validation_and_rollback();
    puts("precomp_test: PASS");
    return 0;
}
