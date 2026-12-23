// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: frame capture.
//
// Records one frame of the game's GPU work: every command stream (graphics, constant engine and
// compute), every shader a draw or dispatch binds, and a per-draw list of the state a renderer
// needs (shaders, user data, render targets, depth, viewport, primitive and index setup).
//
// Trigger with F12 in the window, SIGUSR1 on Linux, or D1_CAPTURE_FRAME=N to capture the Nth frame.
// Output goes to D1_CAPTURE_DIR, else ~/.local/share/d1native/captures/<time>-f<frame>/:
//   summary.txt   what the frame did: packet counts, passes, render targets, shaders
//   draws.txt     one entry per draw / dispatch with its state
//   shaders.txt   one line per shader; the binaries are in shaders/
//   streams.bin   every command stream back to back; streams.txt indexes it
//   memory.bin    512 bytes at each pointer in a draw's user data (descriptor tables, constants)
//                 as the draw saw it; memory.txt indexes it
// The capture holds the game's own shader code: it is for your machine only.
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#ifndef _WIN32
#include <signal.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "d1.h"
#include "render_int.h"

enum { IDLE, ARMED, WARMING, RECORDING };
static int g_state = IDLE;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static u64 g_frame;            // frame boundaries seen
static u64 g_cap_frame;        // the frame being recorded
static s64 g_capture_at = -1;  // D1_CAPTURE_FRAME

// display buffers, to label render targets
static u64 g_display[16];
static u32 g_display_w, g_display_h, g_flip_idx;

// one register file per engine
typedef struct {
    u32 ctx[0x400];  // 0xA000..
    u32 sh[0x400];   // 0x2C00..
    u32 uc[0x400];   // 0xC000..
    u64 index_base, set_base;
    u32 index_size, index_type, num_instances;
} Regs;
static Regs g_gfx, g_cmp;

// output
static char g_dir[1024];
static FILE *f_draws, *f_streams, *f_streams_bin, *f_shaders, *f_mem, *f_mem_bin;
static u64 g_mem_off;
static u64 g_bin_off;
static u32 g_nstreams, g_ndraws, g_ndispatch, g_nmarkers;
static u64 g_hist[3][256];
static u64 g_dwords[3];

#define MAX_SHADERS 8192
static struct { u64 addr; u32 bytes; char stage[3]; u32 first; u32 uses; } g_sh[MAX_SHADERS];
static u32 g_nsh;

// render-target setups, in the order the frame used them: the frame's passes
#define MAX_PASSES 2048
typedef struct {
    u64 rt[8]; u32 rt_info[8]; u32 rt_w[8], rt_h[8];
    u64 z; u32 z_info, z_w, z_h;
    u32 first, draws;
    char marker[64];
} Pass;
static Pass g_pass[MAX_PASSES];
static u32 g_npass;
static char g_marker[64];
static char g_marker_stack[16][64];
static int g_marker_depth;

static const char* kind_name(int k) { return k == CAP_DCB ? "gfx" : k == CAP_CCB ? "ce" : "compute"; }

static const char* op_name(u32 op) {
    switch (op) {
    case 0x10: return "NOP";
    case 0x11: return "SET_BASE";
    case 0x12: return "CLEAR_STATE";
    case 0x13: return "INDEX_BUFFER_SIZE";
    case 0x15: return "DISPATCH_DIRECT";
    case 0x16: return "DISPATCH_INDIRECT";
    case 0x20: return "SET_PREDICATION";
    case 0x22: return "COND_EXEC";
    case 0x23: return "PRED_EXEC";
    case 0x24: return "DRAW_INDIRECT";
    case 0x25: return "DRAW_INDEX_INDIRECT";
    case 0x26: return "INDEX_BASE";
    case 0x27: return "DRAW_INDEX_2";
    case 0x28: return "CONTEXT_CONTROL";
    case 0x2a: return "INDEX_TYPE";
    case 0x2c: return "DRAW_INDIRECT_MULTI";
    case 0x2d: return "DRAW_INDEX_AUTO";
    case 0x2f: return "NUM_INSTANCES";
    case 0x30: return "DRAW_INDEX_MULTI_AUTO";
    case 0x33: return "INDIRECT_BUFFER_CONST";
    case 0x35: return "DRAW_INDEX_OFFSET_2";
    case 0x37: return "WRITE_DATA";
    case 0x38: return "DRAW_INDEX_INDIRECT_MULTI";
    case 0x3c: return "WAIT_REG_MEM";
    case 0x3f: return "INDIRECT_BUFFER";
    case 0x40: return "COPY_DATA";
    case 0x43: return "SURFACE_SYNC";
    case 0x46: return "EVENT_WRITE";
    case 0x47: return "EVENT_WRITE_EOP";
    case 0x48: return "EVENT_WRITE_EOS";
    case 0x49: return "RELEASE_MEM";
    case 0x50: return "DMA_DATA";
    case 0x58: return "ACQUIRE_MEM";
    case 0x68: return "SET_CONFIG_REG";
    case 0x69: return "SET_CONTEXT_REG";
    case 0x6a: return "SET_CONTEXT_REG_INDIRECT";
    case 0x76: return "SET_SH_REG";
    case 0x77: return "SET_SH_REG_OFFSET";
    case 0x79: return "SET_UCONFIG_REG";
    case 0x80: return "LOAD_CONST_RAM";
    case 0x81: return "WRITE_CONST_RAM";
    case 0x83: return "DUMP_CONST_RAM";
    case 0x84: return "INCREMENT_CE_COUNTER";
    case 0x85: return "INCREMENT_DE_COUNTER";
    case 0x86: return "WAIT_ON_CE_COUNTER";
    case 0x88: return "WAIT_ON_DE_COUNTER_DIFF";
    default: return "?";
    }
}

// ------------------------------------------------------------------------------------------
// shaders
static const struct { const char* name; u32 pgm, ud; } STAGES[] = {
    {"PS", 0x08, 0x0c}, {"VS", 0x48, 0x4c}, {"GS", 0x88, 0x8c},
    {"ES", 0xc8, 0xcc}, {"HS", 0x108, 0x10c}, {"LS", 0x148, 0x14c},
};
enum { ST_PS, ST_VS, ST_GS, ST_ES, ST_HS, ST_LS };

static u64 stage_addr(const Regs* r, u32 pgm) {
    return ((u64)r->sh[pgm] << 8) | ((u64)(r->sh[pgm + 1] & 0xff) << 40);
}
// user SGPR count from RSRC2 (bits 1..5)
static u32 stage_user_sgprs(const Regs* r, u32 pgm) { return (r->sh[pgm + 3] >> 1) & 0x1f; }

// Find a shader's length: GCN code ends at s_endpgm (0xBF810000). Sony's toolchain appends a
// block starting "OrbShdr" right after the code; keep it, it carries the shader's hash.
static u32 shader_length(u64 addr) {
    const u32 limit = 1u << 18;
    for (u32 i = 0; i < limit / 4; i++) {
        if (!d1_mem_valid(addr + i * 4ull, 4)) return 0;
        if (((const u32*)addr)[i] == 0xBF810000u) {
            u32 end = (i + 1) * 4;
            for (u32 j = end; j < end + 0x100; j += 4) {
                if (!d1_mem_valid(addr + j, 8)) break;
                if (!memcmp((const void*)(addr + j), "OrbShdr", 7)) return j + 0x40;
            }
            return end;
        }
    }
    return 0;
}

static int note_shader(u64 addr, const char* stage) {
    if (!addr) return -1;
    for (u32 i = 0; i < g_nsh; i++)
        if (g_sh[i].addr == addr) { g_sh[i].uses++; return (int)i; }
    if (g_nsh == MAX_SHADERS) return -1;
    u32 len = shader_length(addr);
    u32 i = g_nsh++;
    g_sh[i].addr = addr; g_sh[i].bytes = len; g_sh[i].first = g_ndraws + g_ndispatch; g_sh[i].uses = 1;
    snprintf(g_sh[i].stage, sizeof g_sh[i].stage, "%s", stage);
    char path[1200];
    snprintf(path, sizeof path, "%s/shaders/%s_%010lx.bin", g_dir, stage, addr);
    FILE* f = len ? fopen(path, "wb") : NULL;
    if (f) { fwrite((const void*)addr, 1, len, f); fclose(f); }
    if (f_shaders) {
        fprintf(f_shaders, "%s 0x%010lx %6u bytes", stage, addr, len);
        if (len >= 0x40 && !memcmp((const void*)(addr + len - 0x40), "OrbShdr", 7)) {
            const u8* h = (const u8*)(addr + len - 0x40 + 7);
            fprintf(f_shaders, "  OrbShdr");
            for (int k = 0; k < 25; k++) fprintf(f_shaders, "%s%02x", k % 4 ? "" : " ", h[k]);
        } else if (!len) {
            fprintf(f_shaders, "  (end not found or unreadable)");
        }
        fprintf(f_shaders, "\n");
    }
    return (int)i;
}

// ------------------------------------------------------------------------------------------
// render targets
static void rt_size(u32 pitch_reg, u32 slice_reg, u32* w, u32* h) {
    u32 pitch = ((pitch_reg & 0x7ff) + 1) * 8;
    u32 slice = ((slice_reg & 0x3fffff) + 1) * 64;
    *w = pitch;
    *h = pitch ? slice / pitch : 0;
}

static const char* cb_format(u32 f) {
    static const char* n[] = {"INVALID", "8", "16", "8_8", "32", "16_16", "10_11_11", "11_11_10",
                              "10_10_10_2", "2_10_10_10", "8_8_8_8", "32_32", "16_16_16_16", "?13",
                              "32_32_32_32", "?15", "5_6_5", "1_5_5_5", "5_5_5_1", "4_4_4_4", "8_24",
                              "24_8", "X24_8_32"};
    return f < sizeof n / sizeof *n ? n[f] : "?";
}
static const char* cb_number(u32 n) {
    static const char* s[] = {"UNORM", "SNORM", "USCALED", "SSCALED", "UINT", "SINT", "SRGB", "FLOAT"};
    return s[n & 7];
}

static int display_index(u64 addr) {
    for (int i = 0; i < 16; i++)
        if (g_display[i] && g_display[i] == addr) return i;
    return -1;
}

static void describe_rt(FILE* f, u64 base, u32 info, u32 w, u32 h) {
    fprintf(f, "0x%010lx %s_%s %ux%u", base, cb_format((info >> 2) & 0x1f), cb_number((info >> 8) & 7), w, h);
    int d = display_index(base);
    if (d >= 0) fprintf(f, " (display buffer %d)", d);
}

static void current_pass(const Regs* r, Pass* p) {
    memset(p, 0, sizeof *p);
    u32 mask = r->ctx[0x08e]; // CB_TARGET_MASK
    for (int i = 0; i < 8; i++) {
        const u32* c = &r->ctx[0x318 + i * 0xf];
        u32 info = c[4];
        if (!((mask >> (i * 4)) & 0xf) || !((info >> 2) & 0x1f)) continue;
        p->rt[i] = (u64)c[0] << 8;
        p->rt_info[i] = info;
        rt_size(c[1], c[2], &p->rt_w[i], &p->rt_h[i]);
    }
    u32 zinfo = r->ctx[0x010];
    if (zinfo & 3) { // a depth format is set
        p->z = (u64)r->ctx[0x012] << 8;
        p->z_info = zinfo;
        u32 sz = r->ctx[0x016];
        p->z_w = ((sz & 0x7ff) + 1) * 8;
        p->z_h = (((sz >> 11) & 0x7ff) + 1) * 8;
    }
}

static int same_targets(const Pass* a, const Pass* b) {
    return !memcmp(a->rt, b->rt, sizeof a->rt) && !memcmp(a->rt_info, b->rt_info, sizeof a->rt_info) &&
           a->z == b->z && a->z_info == b->z_info;
}

static float f32(u32 v) { float f; memcpy(&f, &v, 4); return f; }

// A vertex shader's fetch shader (the address in its first two user-data words) returns with
// s_setpc_b64; it holds the vertex-buffer loads.
static u32 fetch_shader_length(u64 addr) {
    for (u32 i = 0; i < 1024; i++) {
        if (!d1_mem_valid(addr + i * 4ull, 4)) return 0;
        u32 w = ((const u32*)addr)[i];
        if ((w & 0xFFFFFF00u) == 0xBE802000u) return (i + 1) * 4; // s_setpc_b64
        if (w == 0xBF810000u) return 0;                          // s_endpgm: not a fetch shader
    }
    return 0;
}

static int note_fetch_shader(u64 addr) {
    for (u32 i = 0; i < g_nsh; i++)
        if (g_sh[i].addr == addr) { g_sh[i].uses++; return 1; }
    u32 len = fetch_shader_length(addr);
    if (!len || g_nsh == MAX_SHADERS) return 0;
    u32 i = g_nsh++;
    g_sh[i].addr = addr; g_sh[i].bytes = len; g_sh[i].first = g_ndraws; g_sh[i].uses = 1;
    snprintf(g_sh[i].stage, sizeof g_sh[i].stage, "FS");
    char path[1200];
    snprintf(path, sizeof path, "%s/shaders/FS_%010lx.bin", g_dir, addr);
    FILE* f = fopen(path, "wb");
    if (f) { fwrite((const void*)addr, 1, len, f); fclose(f); }
    fprintf(f_shaders, "FS 0x%010lx %6u bytes  (fetch shader)\n", addr, len);
    return 1;
}

// Memory a user-data pointer refers to, as the draw sees it: descriptor tables the constant
// engine dumped, constant buffers. 512 bytes each, the size of the CE's table dumps.
#define MEM_SNAPSHOT 512
static void dump_range(u32 draw, const char* stage, u32 slot, u64 addr, u32 bytes) {
    fprintf(f_mem, "draw %u %s user %u addr 0x%010lx bytes %u file_offset %lu\n", draw, stage, slot, addr,
            bytes, g_mem_off);
    fwrite((const void*)addr, 1, bytes, f_mem_bin);
    g_mem_off += bytes;
}
// Buffer descriptors (V#) found in user data or a table: save what they point at too, so
// shader constants can be read back from a capture. Recognized by the usual xyzw dst_sel.
static void dump_vsharp(u32 draw, u32 slot, const u32* v) {
    if ((v[3] & 0xfff) != 0xfac || (v[3] >> 30)) return;
    u64 base = v[0] | (u64)(v[1] & 0xffff) << 32;
    u32 stride = (v[1] >> 16) & 0x3fff, n = v[2];
    u64 bytes = (u64)n * (stride ? stride : 1);
    if (!bytes || !base) return;
    if (bytes > 4096) bytes = 4096;
    bytes = (bytes + 15) & ~15ull;
    if (!d1_mem_valid(base, bytes)) return;
    dump_range(draw, "CB", slot, base, (u32)bytes);
}
static void dump_pointer(u32 draw, const char* stage, u32 slot, u64 addr) {
    if (!f_mem || !d1_mem_valid(addr, MEM_SNAPSHOT)) return;
    dump_range(draw, stage, slot, addr, MEM_SNAPSHOT);
    const u32* w = (const u32*)addr;
    for (u32 i = 0; i + 4 <= MEM_SNAPSHOT / 4; i += 4) dump_vsharp(draw, slot, w + i);
}

// Look through a stage's user data for 64-bit pointers (a low word then a high word of at most
// 8 bits: PS4 addresses are 40 bits). In a VS, the first pair is the fetch shader.
static void dump_user_pointers(const Regs* r, u32 draw, int stage_idx, u32 pgm, u32 ud) {
    u32 n = stage_user_sgprs(r, pgm);
    if (n > 16) n = 16;
    for (u32 i = 0; i + 1 < n; i++) {
        u32 lo = r->sh[ud + i], hi = r->sh[ud + i + 1];
        if (i + 3 < n && f_mem) dump_vsharp(draw, i, &r->sh[ud + i]);
        if (hi == 0 || hi > 0xff || (lo & 3)) continue;
        u64 addr = lo | ((u64)hi << 32);
        if (!d1_mem_valid(addr, 4)) continue;
        if (stage_idx == ST_VS && i == 0 && note_fetch_shader(addr)) {
            fprintf(f_draws, "    VS fetch shader 0x%010lx\n", addr);
        } else {
            dump_pointer(draw, STAGES[stage_idx].name, i, addr);
        }
        i++;
    }
}

// ------------------------------------------------------------------------------------------
// draws
static void print_user_data(const Regs* r, const char* name, u32 pgm, u32 ud) {
    u32 n = stage_user_sgprs(r, pgm);
    if (n > 16) n = 16;
    fprintf(f_draws, "    %s user data (%u):", name, n);
    for (u32 i = 0; i < n; i++) fprintf(f_draws, " %08x", r->sh[ud + i]);
    fprintf(f_draws, "\n");
}

static void record_draw(Regs* r, u32 op, u32 count, u64 index_addr, u32 extra) {
    u32 id = g_ndraws++;
    // which stages run (VGT_SHADER_STAGES_EN)
    u32 en = r->ctx[0x2d5];
    int use_ls = en & 3, use_hs = en & 4, use_es = en & 0x18, use_gs = en & 0x20;
    int st[6] = {1, 1, use_gs, use_es, use_hs, use_ls};

    Pass p;
    current_pass(r, &p);
    if (!g_npass || !same_targets(&g_pass[g_npass - 1], &p)) {
        if (g_npass < MAX_PASSES) {
            p.first = id;
            snprintf(p.marker, sizeof p.marker, "%s", g_marker);
            g_pass[g_npass++] = p;
        }
    }
    if (g_npass) g_pass[g_npass - 1].draws++;

    u32 prim = r->uc[0x242] & 0x3f;
    fprintf(f_draws, "draw %u: %s count %u instances %u prim %u", id, op_name(op), count,
            r->num_instances ? r->num_instances : 1, prim);
    if (index_addr || op == 0x27 || op == 0x35)
        fprintf(f_draws, " index %s @0x%010lx", (r->index_type & 3) == 1 ? "u32" : "u16",
                index_addr ? index_addr : r->index_base);
    if (extra) fprintf(f_draws, " (indirect args at base 0x%010lx + 0x%x)", r->set_base, extra);
    if (g_marker[0]) fprintf(f_draws, "  [%s]", g_marker);
    fprintf(f_draws, "\n");
    for (int s = 0; s < 6; s++) {
        if (!st[s]) continue;
        u64 a = stage_addr(r, STAGES[s].pgm);
        note_shader(a, STAGES[s].name);
        fprintf(f_draws, "  %s 0x%010lx", STAGES[s].name, a);
    }
    fprintf(f_draws, "\n");
    for (int s = 0; s < 6; s++)
        if (st[s]) {
            print_user_data(r, STAGES[s].name, STAGES[s].pgm, STAGES[s].ud);
            dump_user_pointers(r, id, s, STAGES[s].pgm, STAGES[s].ud);
        }
    for (int i = 0; i < 8; i++) {
        if (!p.rt[i]) continue;
        fprintf(f_draws, "    RT%d ", i);
        describe_rt(f_draws, p.rt[i], p.rt_info[i], p.rt_w[i], p.rt_h[i]);
        fprintf(f_draws, "\n");
    }
    if (p.z) fprintf(f_draws, "    depth 0x%010lx %ux%u format %u depth_control %08x\n", p.z, p.z_w, p.z_h,
                     p.z_info & 3, r->ctx[0x200]);
    fprintf(f_draws, "    viewport %.0fx%.0f at %.0f,%.0f  blend0 %08x  color_control %08x\n",
            2 * f32(r->ctx[0x10f]), 2 * f32(r->ctx[0x111]) * (f32(r->ctx[0x111]) < 0 ? -1 : 1),
            f32(r->ctx[0x110]) - f32(r->ctx[0x10f]), f32(r->ctx[0x112]) - f32(r->ctx[0x111]) *
            (f32(r->ctx[0x111]) < 0 ? -1 : 1), r->ctx[0x1e0], r->ctx[0x202]);
}

static void record_dispatch(Regs* r, int kind, u32 op, u32 x, u32 y, u32 z) {
    u32 id = g_ndispatch++;
    u64 a = ((u64)r->sh[0x20c] << 8) | ((u64)(r->sh[0x20d] & 0xff) << 40);
    note_shader(a, "CS");
    fprintf(f_draws, "dispatch %u (%s): %s %ux%ux%u groups of %ux%ux%u  CS 0x%010lx", id, kind_name(kind),
            op_name(op), x, y, z, r->sh[0x207] & 0xffff, r->sh[0x208] & 0xffff, r->sh[0x209] & 0xffff, a);
    if (g_marker[0]) fprintf(f_draws, "  [%s]", g_marker);
    fprintf(f_draws, "\n");
    u32 n = (r->sh[0x213] >> 1) & 0x1f;
    if (n > 16) n = 16;
    fprintf(f_draws, "    CS user data (%u):", n);
    for (u32 i = 0; i < n; i++) fprintf(f_draws, " %08x", r->sh[0x240 + i]);
    fprintf(f_draws, "\n");
}

// Our own marker helpers (hle_gpu.c) leave "D1MK" NOPs that carry the marker text.
static void marker(const u32* body, u32 n) {
    if (n < 2 || body[0] != 0x4B4D3144u) return;
    u32 kind = body[1];
    char text[64] = "";
    if (n > 2) {
        size_t max = (n - 2) * 4ull;
        if (max > sizeof text - 1) max = sizeof text - 1;
        memcpy(text, body + 2, max);
        text[max] = 0;
    }
    g_nmarkers++;
    if (kind == 1) { // push
        if (g_marker_depth < 16) snprintf(g_marker_stack[g_marker_depth], 64, "%s", g_marker);
        g_marker_depth++;
        snprintf(g_marker, sizeof g_marker, "%s", text);
    } else if (kind == 2) { // pop
        if (g_marker_depth > 0) g_marker_depth--;
        snprintf(g_marker, sizeof g_marker, "%s", g_marker_depth < 16 ? g_marker_stack[g_marker_depth] : "");
    } else {
        snprintf(g_marker, sizeof g_marker, "%s", text);
    }
    if (f_draws) fprintf(f_draws, "marker %s \"%s\"\n", kind == 1 ? "push" : kind == 2 ? "pop" : "set", text);
}

// ------------------------------------------------------------------------------------------
// packets, as the command processor executes them (hle_gpu.c)
static void save_stream(const u32* cb, u64 ndw, int kind, int depth) {
    u32 id = g_nstreams++;
    fprintf(f_streams, "%u %s depth %d addr 0x%010lx dwords %lu file_offset %lu\n", id, kind_name(kind), depth,
            (u64)cb, ndw, g_bin_off);
    fwrite(cb, 4, ndw, f_streams_bin);
    g_bin_off += ndw * 4;
    g_dwords[kind] += ndw;
}

static void on_packet(int kind, u32 op, const u32* b, u32 nb) {
    Regs* r = kind == CAP_COMPUTE ? &g_cmp : &g_gfx;
    if (op == 0x69 || op == 0x76 || op == 0x79) {
        u32* file = op == 0x69 ? r->ctx : op == 0x76 ? r->sh : r->uc;
        u32 reg = b[0] & 0xffff;
        for (u32 k = 1; k < nb && reg + k - 1 < 0x400; k++) file[reg + k - 1] = b[k];
    }
    if (g_state != RECORDING) return; // warm-up frame: only learn register state
    g_hist[kind][op]++;
    switch (op) {
    case 0x10: marker(b, nb); break;
    case 0x26: r->index_base = b[0] | ((u64)(b[1] & 0xffff) << 32); break;
    case 0x13: r->index_size = b[0]; break;
    case 0x2a: r->index_type = b[0]; break;
    case 0x2f: r->num_instances = b[0]; break;
    case 0x11: r->set_base = b[1] | ((u64)(b[2] & 0xffff) << 32); break;
    case 0x2d: record_draw(r, op, b[0], 0, 0); break;
    case 0x27: record_draw(r, op, b[3], b[1] | ((u64)(b[2] & 0xffff) << 32), 0); break;
    case 0x35: record_draw(r, op, b[2], r->index_base + (u64)b[1] * ((r->index_type & 3) == 1 ? 4 : 2), 0); break;
    case 0x24: case 0x25: case 0x2c: case 0x38: record_draw(r, op, 0, 0, b[0] ? b[0] : 1); break;
    case 0x15: record_dispatch(r, kind, op, b[0], b[1], b[2]); break;
    case 0x16: record_dispatch(r, kind, op, 0, 0, 0); break;
    default: break;
    }
}

// ------------------------------------------------------------------------------------------
// start / finish
static int mkdirs(const char* path) {
    char tmp[1200];
    snprintf(tmp, sizeof tmp, "%s", path);
    for (char* p = tmp + 1; *p; p++)
        if (*p == '/') { *p = 0; mkdir(tmp, 0755); *p = '/'; }
    return mkdir(tmp, 0755) && errno != EEXIST ? -1 : 0;
}

static FILE* open_out(const char* name, const char* mode) {
    char path[1200];
    snprintf(path, sizeof path, "%s/%s", g_dir, name);
    return fopen(path, mode);
}

static void start(void) {
    const char* d = getenv("D1_CAPTURE_DIR");
    char stamp[32];
    time_t t = time(NULL);
    strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", localtime(&t));
    if (d && *d) {
        snprintf(g_dir, sizeof g_dir, "%s/%s-f%lu", d, stamp, g_frame);
    } else {
        const char* home = getenv("HOME");
        snprintf(g_dir, sizeof g_dir, "%s/.local/share/d1native/captures/%s-f%lu", home ? home : ".", stamp, g_frame);
    }
    char sub[1100];
    snprintf(sub, sizeof sub, "%s/shaders", g_dir);
    if (mkdirs(sub)) { d1_log("[capture] cannot create %s", g_dir); g_state = IDLE; return; }
    f_draws = open_out("draws.txt", "w");
    f_streams = open_out("streams.txt", "w");
    f_streams_bin = open_out("streams.bin", "wb");
    f_shaders = open_out("shaders.txt", "w");
    f_mem = open_out("memory.txt", "w");
    f_mem_bin = open_out("memory.bin", "wb");
    g_mem_off = 0;
    if (!f_draws || !f_streams || !f_streams_bin || !f_shaders) {
        d1_log("[capture] cannot write to %s", g_dir);
        g_state = IDLE;
        return;
    }
    g_bin_off = 0;
    g_nstreams = g_ndraws = g_ndispatch = g_nsh = g_npass = g_nmarkers = 0;
    memset(g_hist, 0, sizeof g_hist);
    memset(g_dwords, 0, sizeof g_dwords);
    g_marker[0] = 0;
    g_marker_depth = 0;
    g_state = RECORDING;
    g_cap_frame = g_frame;
    d1_log("[capture] recording frame %lu", g_frame);
}

static void finish(void) {
    FILE* f = open_out("summary.txt", "w");
    if (f) {
        fprintf(f, "d1native frame capture, frame %lu\n", g_cap_frame);
        if (g_display_w) {
            fprintf(f, "display buffers %ux%u:", g_display_w, g_display_h);
            for (int i = 0; i < 16; i++)
                if (g_display[i]) fprintf(f, " [%d] 0x%010lx", i, g_display[i]);
            fprintf(f, "\n");
        }
        fprintf(f, "flipped buffer index %u\n", g_flip_idx);
        fprintf(f, "\n%u command streams: %lu dwords graphics, %lu constant engine, %lu compute\n", g_nstreams,
                g_dwords[CAP_DCB], g_dwords[CAP_CCB], g_dwords[CAP_COMPUTE]);
        fprintf(f, "%u draws, %u dispatches, %u unique shaders, %u markers\n", g_ndraws, g_ndispatch, g_nsh,
                g_nmarkers);
        for (int k = 0; k < 3; k++) {
            fprintf(f, "\npackets (%s):\n", kind_name(k));
            for (int op = 0; op < 256; op++)
                if (g_hist[k][op]) fprintf(f, "  0x%02x %-26s %8lu\n", op, op_name(op), g_hist[k][op]);
        }
        u32 per_stage[8] = {0};
        for (u32 i = 0; i < g_nsh; i++) {
            const char* names[] = {"PS", "VS", "GS", "ES", "HS", "LS", "CS", "FS"};
            for (int s = 0; s < 8; s++)
                if (!strcmp(g_sh[i].stage, names[s])) per_stage[s]++;
        }
        fprintf(f, "\nshaders: PS %u, VS %u, GS %u, ES %u, HS %u, LS %u, CS %u, fetch %u\n", per_stage[0],
                per_stage[1], per_stage[2], per_stage[3], per_stage[4], per_stage[5], per_stage[6], per_stage[7]);
        fprintf(f, "\npasses (render-target changes, in order): %u\n", g_npass);
        for (u32 i = 0; i < g_npass; i++) {
            Pass* p = &g_pass[i];
            fprintf(f, "  pass %u: draws %u..%u (%u)", i, p->first, p->first + p->draws - 1, p->draws);
            if (p->marker[0]) fprintf(f, " [%s]", p->marker);
            fprintf(f, "\n");
            for (int k = 0; k < 8; k++)
                if (p->rt[k]) { fprintf(f, "      RT%d ", k); describe_rt(f, p->rt[k], p->rt_info[k], p->rt_w[k], p->rt_h[k]); fprintf(f, "\n"); }
            if (p->z) fprintf(f, "      depth 0x%010lx %ux%u\n", p->z, p->z_w, p->z_h);
            if (!p->z && !p->rt[0] && !p->rt[1]) fprintf(f, "      (no targets known yet)\n");
        }
        fclose(f);
    }
    fclose(f_draws); fclose(f_streams); fclose(f_streams_bin); fclose(f_shaders);
    if (f_mem) fclose(f_mem);
    if (f_mem_bin) fclose(f_mem_bin);
    f_draws = f_streams = f_streams_bin = f_shaders = f_mem = f_mem_bin = NULL;
    d1_draw_capture_save(g_dir);
    g_state = IDLE;
    d1_log("[capture] frame %lu: %u draws, %u dispatches, %u shaders, %u passes -> %s", g_cap_frame, g_ndraws,
           g_ndispatch, g_nsh, g_npass, g_dir);
}

// ------------------------------------------------------------------------------------------
// interface
int d1_capture_active(void) {
    int s = __atomic_load_n(&g_state, __ATOMIC_RELAXED);
    return s == RECORDING || s == WARMING;
}

static int g_more;  // D1_CAPTURE_COUNT: further frames to record right after this one
#ifndef _WIN32
static volatile sig_atomic_t g_sig_req;

static void capture_sig_handler(int sig) {
    (void)sig;
    g_sig_req = 1;
}
#endif

void d1_capture_init(void) {
#ifndef _WIN32
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = capture_sig_handler;
    sa.sa_flags = SA_RESTART;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGUSR1, &sa, NULL);
#endif
}

static void arm_capture_locked(const char* why) {
    if (g_state != IDLE) return;
    g_state = ARMED;
    const char* e = getenv("D1_CAPTURE_COUNT");
    int n = e ? atoi(e) : 1;
    g_more = n > 1 ? (n > 16 ? 15 : n - 1) : 0;
    d1_log("[capture] %sthe next %d frame(s) will be captured", why ? why : "", g_more + 1);
}

void d1_capture_request(void) {
    pthread_mutex_lock(&g_lock);
    arm_capture_locked(NULL);
    d1_prompts_report();
    pthread_mutex_unlock(&g_lock);
}

void d1_capture_begin_stream(const u32* cb, u64 ndw, int kind, int depth) {
    pthread_mutex_lock(&g_lock);
    if (g_state == RECORDING) save_stream(cb, ndw, kind, depth);
    pthread_mutex_unlock(&g_lock);
}

void d1_capture_packet(int kind, u32 op, const u32* body, u32 nbody) {
    pthread_mutex_lock(&g_lock);
    if (g_state == RECORDING || g_state == WARMING) on_packet(kind, op, body, nbody);
    pthread_mutex_unlock(&g_lock);
}

void d1_capture_frame_boundary(u32 buf_idx) {
    pthread_mutex_lock(&g_lock);
    g_frame++;
    if (g_state == RECORDING) {
        g_flip_idx = buf_idx;
        finish();
        if (g_more > 0) { g_more--; g_state = WARMING; }  // the very next frame, register state kept
    }
#ifndef _WIN32
    if (g_sig_req) {
        g_sig_req = 0;
        arm_capture_locked("SIGUSR1: ");
    }
#endif
    if (g_capture_at < 0 && g_frame == 1) {
        const char* e = getenv("D1_CAPTURE_FRAME");
        g_capture_at = e && *e ? strtoll(e, NULL, 10) : 0;
    }
    if (g_capture_at > 0 && (s64)g_frame + 1 == g_capture_at && g_state == IDLE) g_state = ARMED;
    if (g_state == WARMING) {
        start();
    } else if (g_state == ARMED) {
        // One frame that only tracks register state, so state the game set in an earlier part of
        // the frame loop is known when recording starts. State set once at startup is still not
        // seen; the per-draw lists make that visible as zeros.
        memset(&g_gfx, 0, sizeof g_gfx);
        memset(&g_cmp, 0, sizeof g_cmp);
        g_state = WARMING;
    }
    pthread_mutex_unlock(&g_lock);
}

void d1_capture_note_display(s32 start_idx, void* const* addrs, s32 n, const void* attr) {
    for (int i = 0; i < n && start_idx + i < 16; i++) g_display[start_idx + i] = (u64)addrs[i];
    if (attr) { g_display_w = ((const u32*)attr)[3]; g_display_h = ((const u32*)attr)[4]; }
}
