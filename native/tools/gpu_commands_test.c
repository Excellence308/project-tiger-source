// SPDX-License-Identifier: GPL-2.0-or-later
// Offline PM4 walker checks and optional CPU benchmark. No guest or GPU.
#include "../src/hle_gpu.c"
#include <assert.h>
#include <stdio.h>

int g_verbose, d1_draw_ndma, d1_render_enabled_flag = 1;
_Atomic u64 d1_valid_bitmap[D1_GPU_PAGES / 64];
static int capture, checking;
static unsigned draws, dumps;
static u64 checksum;
static u32 table[64], indices[256];
// Keep the synthetic renderer boundary opaque for timing runs.
#if defined(__GNUC__) && !defined(__clang__)
#define STUB __attribute__((noipa))
#else
#define STUB __attribute__((noinline))
#endif

STUB int d1_mem_valid(u64 addr, u64 len) { return addr && len; }
STUB int d1_capture_active(void) { return capture; }
void d1_capture_begin_stream(const u32* cb, u64 n, int kind, int depth) {}
void d1_capture_packet(int kind, u32 op, const u32* body, u32 n) {}
void d1_draw_note_stream(u64 addr, u64 len) {}
void d1_render_batch_begin(void) {}
void d1_render_batch_end(void) {}
STUB int d1_draw_has_waiters(void) { return 0; }
void d1_render_batch_yield(void) { abort(); }
void d1_render_flush_why(int why) { abort(); }
STUB int d1_render_dma_overlap(u64 addr, u64 len) { return 0; }
STUB int d1_draw_ce_dump(u64 addr, const void* src, u64 len) { dumps++; return 1; }
STUB int d1_render_ce_dump(u64 addr, const void* src, u64 len) { abort(); }
STUB int d1_render_cp_write(u64 addr, const void* src, u64 len) { abort(); }
void d1_render_tex_census(const u32* sh) { abort(); }
void d1_log(const char* fmt, ...) { abort(); }
void d1_submit_eop(u64 gnm, u64 addr, u32 value) { abort(); }
void d1_render_bump_code_epoch_range(u64 addr, u64 len) { abort(); }
int d1_render_dma(u64 dst, u64 src, u64 n, int fill, u32 val) { abort(); }
void d1_render_dma_read(u64 a, void* out, u64 len) { abort(); }
void d1_render_dispatch(const u32* sh, u32 x, u32 y, u32 z, int indirect) { abort(); }
int d1_render_label_write(u64 addr, const void* src, u64 len) { abort(); }
u64 d1_render_flush_async(void) { abort(); }
int d1_render_batch_pause(void) { abort(); }
void d1_render_batch_resume(void) { abort(); }
void d1_render_wait_done(u64 v) { abort(); }
void d1_submit_irq(u64 gnm, u64 dispatch) { abort(); }
void d1_eq_trigger(u64 ident, s16 filter, u64 data, int display) { abort(); }
int d1_render_has_pending(void) { return 0; }
void d1_capture_frame_boundary(u32 idx) { (void)idx; }
u64 d1_render_frame(FrameWork* work) { (void)work; return 0; }

STUB void d1_render_draw(const u32* ctx, const u32* sh, const u32* uc, const void* drawinfo) {
    const DrawInfo* di = drawinfo;
    draws++;
    if (checking) {
        assert(dumps == draws && table[0] == draws * 11 && table[1] == 77);
        assert(ctx[0x203] == 55 && sh[0x48] == table[0] && di->count == table[0]);
    }
    checksum = 31 * checksum + table[0] + ctx[0x203] + sh[0x48] + di->count + d1_ps_link_gen;
}

#define PK(op, count) (0xc0000000u | ((count) << 16) | ((op) << 8))
#define LO(a) ((u32)(uintptr_t)(a))
#define HI(a) ((u32)((uintptr_t)(a) >> 32))
enum { N = 6144 };
static u32 dcb[N * 208], ccb[N * 32];
static u32 seed;
static unsigned rnd(void) { seed = seed * 1664525 + 1013904223; return seed >> 16; }

// Check the entire register file after each write, including repeated values,
// clipping, ignored high offset bits and writes straddling the PS inputs.
static void test_regs(void) {
    static const unsigned starts[] = {0, 0x18f, 0x190, 0x191, 0x1b0, 0x1b1,
                                      0x3fe, 0x3ff, 0x400, 0xfff, 0x1000, 0xffff};
    static const unsigned ops[] = {0x69, 0x76, 0x79};
    u32 expected[0x1000], packet[35];
    for (unsigned k = 0; k < 3; ++k) {
        u32* file = k == 0 ? g_ctx : k == 1 ? g_sh : g_uc;
        unsigned limit = k == 2 ? 0x1000 : 0x400;
        memcpy(expected, file, limit * 4);
        for (unsigned i = 0; i < sizeof(starts) / sizeof(starts[0]); ++i) {
            unsigned off = starts[i];
            for (unsigned n = 0; n <= 33; ++n) {
                packet[0] = PK(ops[k], n) | 3;
                packet[1] = off | 0x80000000u;
                for (unsigned j = 0; j < n; ++j) packet[2 + j] = rnd() + 1;
                unsigned copied = off >= limit ? 0 : n < limit - off ? n : limit - off;
                u64 gen = d1_ps_link_gen;
                if (copied) {
                    if (!k && off <= 0x1b0 && off + copied > 0x191 &&
                        memcmp(expected + off, packet + 2, copied * 4))
                        gen++;
                    memcpy(expected + off, packet + 2, copied * 4);
                }
                for (int repeat = 0; repeat < 2; repeat++) {
                    process(packet, n + 2, 0, 0x40);
                    assert(!memcmp(expected, file, limit * 4) && gen == d1_ps_link_gen);
                }
            }
        }
    }
}

// Check all short copy sizes at unaligned byte offsets with sentinels
// on both sides, including copies ending exactly at the CE RAM limit.
static void test_constants(void) {
    u32 packet[40];
    for (unsigned n = 1; n <= 33; n++) {
        unsigned off = CE_RAM_BYTES - 4 * n - (n % 4);
        u32* p = packet;
        *p++ = PK(OP_WRITE_CONST_RAM, n);
        *p++ = off;
        for (unsigned j = 0; j < n; j++) *p++ = rnd();
        *p++ = PK(OP_DUMP_CONST_RAM, 3);
        *p++ = off;
        *p++ = n;
        *p++ = LO(table + 1);
        *p++ = HI(table + 1);
        memset(g_ce_ram, 0xaa, sizeof(g_ce_ram));
        memset(table, 0xbb, sizeof(table));
        process_pair(NULL, 0, packet, p - packet);
        assert(g_ce_ram[off - 1] == 0xaa);
        if (off + 4 * n < CE_RAM_BYTES) assert(g_ce_ram[off + 4 * n] == 0xaa);
        assert(table[0] == 0xbbbbbbbb && table[1 + n] == 0xbbbbbbbb);
        assert(!memcmp(table + 1, packet + 2, 4 * n));
    }
}

// The CE rewrites one table across an indirect buffer. Each draw must see
// exactly its own table. Incomplete packets at both IB tails are discarded.
static void test_pair(void) {
    u32 ci[] = {PK(OP_WAIT_ON_DE_DIFF, 0), 1, PK(OP_WRITE_CONST_RAM, 1), 0, 22,
                PK(OP_DUMP_CONST_RAM, 3), 0, 2, LO(table), HI(table),
                PK(OP_INC_CE, 0), 0, PK(OP_WRITE_CONST_RAM, 2), 4, 99};
    u32 di[] = {PK(OP_WAIT_ON_CE, 0), 0, PK(0x76, 2), 0x48, 22, 0,
                PK(0x2d, 1), 22, 0, PK(OP_INC_DE, 0), 0, PK(0x69, 2), 0x203, 99};
    u32 c[] = {PK(OP_WRITE_CONST_RAM, 2), 0, 11, 77,
               PK(OP_DUMP_CONST_RAM, 3), 0, 2, LO(table), HI(table),
               PK(OP_INC_CE, 0), 0, PK(OP_IB_CONST, 2), LO(ci), HI(ci), sizeof(ci) / 4,
               PK(OP_WRITE_CONST_RAM, 1), 0, 33,
               PK(OP_DUMP_CONST_RAM, 3), 0, 2, LO(table), HI(table), PK(OP_INC_CE, 0), 0};
    u32 d[] = {0x80000000, PK(OP_WAIT_ON_CE, 0), 0, PK(0x69, 1), 0x203, 55,
               PK(0x76, 1), 0x48, 11, PK(0x2d, 1), 11, 0, PK(OP_INC_DE, 0), 0,
               PK(OP_IB, 2), LO(di), HI(di), sizeof(di) / 4,
               PK(OP_WAIT_ON_CE, 0), 0, PK(0x76, 1), 0x48, 33, PK(0x2d, 1), 33, 0,
               PK(OP_INC_DE, 0), 0};
    checking = 1;
    for (int path = 1; path >= 0; path--) {
        capture = path;
        g_ctx[0x203] = 0;
        memset(table, 0, sizeof(table));
        draws = dumps = 0;
        process_pair(d, sizeof(d) / 4, c, sizeof(c) / 4);
        assert(draws == 3 && dumps == 3);
    }
    checking = capture = 0;
    assert(g_ctx[0x203] == 55);
    // Largest possible type 3 packet, both exactly fitting and truncated.
    static u32 large[0x4001];
    large[0] = PK(0x76, 0x3fff);
    large[2] = 456;
    g_sh[0] = 123;
    process(large, 0x4000, 0, 0x40);
    assert(g_sh[0] == 123);
    process(large, 0x4001, 0, 0x40);
    assert(g_sh[0] == 456);
}

// Run with --bench to compare builds. The mix is synthetic and uses the
// production GNM emitters. Times exclude construction and GPU execution.
enum { MIXED, SHADERS, REGS, CONSTANTS };
static void bench(unsigned mode, unsigned reps) {
    seed = 1;
    checksum = 0;
    memset(table, 0, sizeof(table));
    memset(g_ce_ram, 0, sizeof(g_ce_ram));
    u32 *d = dcb, *c = ccb;
    for (unsigned i = 0; i < N; ++i) {
        u32 r[16];
        for (int j = 0; j < 16; j++) r[j] = rnd();
        if (mode != REGS) {
            *c++ = PK(OP_WAIT_ON_DE_DIFF, 0); *c++ = 1;
            unsigned n = mode == CONSTANTS ? (rnd() % 15 + 1) : 4;
            *c++ = PK(OP_WRITE_CONST_RAM, n); *c++ = 0;
            for (unsigned j = 0; j < n; j++) *c++ = r[j];
            *c++ = PK(OP_DUMP_CONST_RAM, 3); *c++ = 0; *c++ = mode == CONSTANTS ? rnd() % 64 + 1 : 16;
            *c++ = LO(table); *c++ = HI(table);
            *c++ = PK(OP_INC_CE, 0); *c++ = 0;
            *d++ = PK(OP_WAIT_ON_CE, 0); *d++ = 0;
        }
        if (mode != CONSTANTS) {
            if (mode == SHADERS || (mode == MIXED && !(rnd() % 4))) {
                assert(!sceGnmSetVsShader(d, 20, r, 0)); d += 20;
                assert(!sceGnmSetPsShader(d, 32, r)); d += 32;
            }
            if (mode == MIXED || mode == REGS) {
                unsigned m = rnd() % 10;
                for (unsigned j = 0; j < m; ++j) {
                    unsigned n = (rnd() % 4 == 0) ? 1 + rnd() % 12 : 1 + rnd() % 2;
                    if (rnd() & 1) d = pk_sh(d, rnd() % 128, n, r);
                    else d = pk_ctx(d, rnd() % 768, n, r);
                }
            }
            d = SH2(d, 0x4c, i, i + 1);
            d = SH2(d, 0xc, i, i + 1);
            *d++ = PK(0x2f, 0); *d++ = 1;
            *d++ = PK(0x27, 4); *d++ = 256; *d++ = LO(indices);
            *d++ = HI(indices); *d++ = 128; *d++ = 0;
        }
        if (mode != REGS) { *d++ = PK(OP_INC_DE, 0); *d++ = 0; }
    }
    for (unsigned i = 0; i < 8; i++) process_pair(dcb, d - dcb, ccb, c - ccb);
    draws = dumps = 0;
    struct timespec s, e;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &s);
    for (unsigned i = 0; i < reps; i++) process_pair(dcb, d - dcb, ccb, c - ccb);
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &e);
    assert(draws == (mode == CONSTANTS ? 0 : reps * N) && dumps == (mode == REGS ? 0 : reps * N));
    for (unsigned i = 0; i < 64; ++i) checksum = checksum * 31 + table[i];
    const char* names[] = {"mixed", "shaders", "registers", "constants"};
    double elapsed = (e.tv_sec - s.tv_sec) * 1e9 + e.tv_nsec - s.tv_nsec;
    printf("%s %.3f ns/iteration checksum=%lx\n", names[mode], elapsed / (N * reps), checksum);
}

static void test_default_hw_state(void) {
    u32 cmd[0x100];
    // Dirty graphics context regs, then execute sceGnmDrawInitDefaultHardwareState packets.
    g_ctx[0x200] = 0xdeadbeefu;
    g_ctx[0x202] = 0;
    g_ctx[0x206] = 0;
    g_ctx[0x105] = 0x3f800000u;
    g_ctx[0x1E0] = 0x40001234u;
    g_ctx[0x08E] = 0;
    assert(sceGnmDrawInitDefaultHardwareState(cmd, 0x100) == 0x100);
    process(cmd, 0x100, 0, 0x40);
    assert(g_ctx[0x200] == 0);
    assert(g_ctx[0x202] == 0x00cc0010u);
    assert(g_ctx[0x206] == 0x0000043fu);
    assert(g_ctx[0x105] == 0);
    assert(g_ctx[0x1E0] == 0);
    assert(g_ctx[0x08E] == 0xffffffffu);

    // Dirty compute SH regs, then execute sceGnmDispatchInitDefaultHardwareState packets.
    g_sh[0x207] = 64;
    g_sh[0x20c] = 0x12345678u;
    g_sh[0x240] = 0xabcdef01u;
    assert(sceGnmDispatchInitDefaultHardwareState(cmd, 0x100) == 0x100);
    process(cmd, 0x100, 0, 0x40);
    assert(g_sh[0x207] == 1 && g_sh[0x208] == 1 && g_sh[0x209] == 1);
    assert(g_sh[0x20c] == 0 && g_sh[0x240] == 0);
}

// Verify split-thread mode forwards every SET_CONTEXT_REG packet (including the 1- and
// 2-register fast paths for CB_BLEND0_CONTROL, PA_SC_SCREEN_SCISSOR, etc.) to g_rctx.
static void test_split_ctx(void) {
    DrawQ q;
    assert(dq_start(&q, 1u << 20, recorder_run) == 0);
    memcpy(g_rctx, g_ctx, sizeof g_rctx);
    d1_split = &q;

    // 1-reg (CB_BLEND0_CONTROL), 2-reg (PA_SC_SCREEN_SCISSOR_TL/BR), PS-input overlap,
    // multi-reg, and clipped tail write.
    u32 pkt[] = {
        PK(0x69, 1), 0x1E0, 0x40010504u,
        PK(0x69, 2), 0x00C, 0x00000000u, 0x04380780u,
        PK(0x69, 1), 0x202, 0x00CC0010u,
        PK(0x69, 2), 0x191, 0x11112222u, 0x33334444u,
        PK(0x69, 4), 0x080, 0xAAAAAAAAu, 0xBBBBBBBBu, 0xCCCCCCCCu, 0xDDDDDDDDu,
        PK(0x69, 2), 0x3FF, 0xCAFEBABEu, 0xDEADBEEFu,
    };
    process(pkt, sizeof(pkt) / 4, 0, 0x40);
    dq_drain(&q);
    assert(g_rctx[0x1E0] == 0x40010504u);
    assert(g_rctx[0x00C] == 0x00000000u && g_rctx[0x00D] == 0x04380780u);
    assert(g_rctx[0x202] == 0x00CC0010u);
    assert(g_rctx[0x191] == 0x11112222u && g_rctx[0x192] == 0x33334444u);
    assert(g_rctx[0x080] == 0xAAAAAAAAu && g_rctx[0x083] == 0xDDDDDDDDu);
    assert(g_rctx[0x3FF] == 0xCAFEBABEu);
    assert(memcmp(g_rctx, g_ctx, sizeof g_rctx) == 0);

    d1_split = NULL;
    dq_stop(&q);
}

int main(int argc, char** argv) {
    unsetenv("D1_TEX_CENSUS");
    memset(d1_valid_bitmap, 0xff, sizeof(d1_valid_bitmap));
    default_state();
    test_regs();
    test_constants();
    test_pair();
    test_default_hw_state();
    test_split_ctx();
    puts("gpu command streams passed");
    if (argc == 2 && !strcmp(argv[1], "--bench"))
        for (int i = MIXED; i <= CONSTANTS; i++) bench(i, 120);
}
