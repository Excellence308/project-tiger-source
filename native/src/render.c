// SPDX-License-Identifier: GPL-2.0-or-later
void d1_kernel_wait_stats(void);
void d1_gpu_frame_stats(void);
#include <sys/stat.h>
#include <dirent.h>
#include <stdio.h>
#include <unistd.h>
// d1native: the renderer's front end. For now: the GPU register file is tracked by hle_gpu.c,
// and at every draw the shaders are translated (GCN -> SPIR-V) and cached, so a play session
// shows whether every shader the game uses translates, not only those in a capture. It also
// logs what the next steps need: display buffer tiling and the texture formats in use.
#define _GNU_SOURCE
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "d1.h"
#include "gcn.h"
#include "render_int.h"
#include "vk_int.h"

#define CACHE (1 << 18)
#define CACHE_FULL (CACHE * 3 / 4)
static ShaderEnt* g_cache[CACHE];
static u64 g_variants, g_stale, g_cache_full, g_shared, g_swept;
static u32 g_frame;
#define CONTENT (1 << 17)
static struct { u64 h; ShaderEnt* e; } g_content[CONTENT];
static u32 g_ncontent;
static int g_ncache;
static u64 g_ms_x1000;  // translation time, microseconds
static u64 g_counts[3][3];
static char g_gaps[1024];
static u64 g_unflat_shaders, g_flat_shaders;
static u64 g_draws, g_drawable, g_frame_draws, g_frame_drawable, g_last_draws, g_last_drawable;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;

static int enabled(void) {
    static int e = -1;
    if (e < 0) e = d1_vk_enabled() && !getenv("D1_NO_XLATE");
    return e;
}

static u32 code_length(u64 addr, int fetch) {
    // decode up to s_endpgm (or s_setpc for a fetch shader)
    const u32* p = (const u32*)addr;
    u64 i = 0;
    for (; i < 1 << 16; ) {
        if (!d1_mem_valid(addr + i * 4, 16)) return 0;
        GcnInst in;
        if (gcn_decode(p + i, 4, &in)) return 0;
        i += in.dwords;
        if (!fetch && in.enc == GCN_SOPP && in.op == 1) return (u32)i;
        if (fetch && in.enc == GCN_SOP1 && in.op == 32) return (u32)i;
    }
    return 0;
}

// A descriptor's current value, following a GcnRef from the stage's user data.
#define desc_value d1_desc_value
int d1_desc_value(void* ctx, const GcnRef* r, int dwords, u32 out[8]) {
    const u32* user = ((DescCtx*)ctx)->user;
    if (r->user < 0) {  // constants from the shader
        for (int i = 0; i < dwords; i++) out[i] = i < 4 ? r->k[i] : 0;
        return 0;
    }
    if (!r->nlevels) {
        for (int i = 0; i < dwords; i++) out[i] = user[r->user + i];
        return 0;
    }
    u64 p = user[r->user] | (u64)(user[r->user + 1] & 0xff) << 32;
    for (int l = 0; l < r->nlevels; l++) {
        u64 a = p + r->offs[l];
        if (l == r->nlevels - 1) {
            if (!d1_mem_valid(a, dwords * 4ull)) return -1;
            d1_render_dma_read(a, out, dwords * 4ull);
            return 0;
        }
        if (!d1_mem_valid(a, 8)) return -1;
        u64 pv;
        d1_render_dma_read(a, &pv, 8);
        p = pv & 0xffffffffffull;
    }
    return -1;
}

static u64 shader_hash(u64 addr, u64 fetch, int stage, u64 key, u64 link) {
    u64 h = (addr * 0x9E3779B97F4A7C15ull) ^ (fetch * 0xC2B2AE3D27D4EB4Full) ^ (u64)stage ^ (key * 0xD6E8FEB86659FD93ull) ^ (link * 0x94D049BB133111EBull);
    // Program addresses are aligned; include high bits before indexing the power-of-two table.
    return h ^ h >> 32;
}
static ShaderEnt* lookup(u64 addr, u64 fetch, int stage, u64 key, u64 link) {
    u64 h = shader_hash(addr, fetch, stage, key, link);
    for (u32 i = 0; i < CACHE; i++) {
        ShaderEnt** slot = &g_cache[(h + i) & (CACHE - 1)];
        if (!*slot) {
            if (g_ncache >= CACHE_FULL) {
                if (!g_cache_full++) d1_log("[draw] the shader table is full (%u entries): new things are no longer drawn", (unsigned)CACHE_FULL);
                return NULL;
            }
            *slot = calloc(1, sizeof **slot);
            return *slot;
        }
        ShaderEnt* e = *slot;
        if (!e->dead && e->addr == addr && e->fetch == fetch && e->stage == stage && e->key == key && e->link == link) return e;
    }
    return NULL;
}

// The image types a shader is translated for come from the descriptors bound when it is first
// seen (GCN reads the dimension and numeric type from the T# at run time). Allocate 5 bits per
// image: 3 bits for (type - 8) and 2 bits for sampled numeric class (0 float, 1 UINT, 2 SINT),
// packing slots 0..11 directly in bits 0..59 and folding slots 12..31 cleanly into 64 bits.
static inline u64 mix_image_slot(u64 sig, int i, u32 type, u32 is_int) {
    u64 code5 = (u64)(((type - 8u) & 7u) | ((is_int & 3u) << 3));
    if (i < 12) return sig | (code5 << (5 * i));
    sig ^= (code5 + 0x9E3779B97F4A7C15ull + (u64)i) * 0xBF58476D1CE4E5B9ull;
    sig ^= sig >> 31;
    return sig == ~0ull ? ~1ull : sig;
}
static void read_images_n(const ShaderEnt* e, const u32* user, u32 t[][8], int max_res) {
    DescCtx dc = {user};
    for (int i = 0; i < e->nimages && i < max_res; i++) {
        memset(t[i], 0, sizeof t[i]);  // stays zero when the descriptor can't be read
        desc_value(&dc, &e->images[i].ref, 8, t[i]);
    }
}
static u64 image_sig(int n, u32 t[][8]) {
    u64 sig = 0;
    for (int i = 0; i < n && i < GCN_MAX_RES; i++) {
        u32 type = t[i][3] >> 28;
        u32 nfmt = (t[i][1] >> 26) & 0xF;
        u32 is_int = nfmt == 4 ? 1u : nfmt == 5 ? 2u : 0u;
        if (type < 8) type = 9;
        sig = mix_image_slot(sig, i, type, is_int);
    }
    return sig;
}
static u64 vbuf_sig(const GcnVbufFmt* vb, int n, const u32* user) {
    u64 h = 0xcbf29ce484222325ull;
    DescCtx dc = {user};
    for (int i = 0; i < n; i++) {
        u32 d[8];
        int rc = desc_value(&dc, &vb[i].ref, 4, d);
        u32 fmt = gcn_vbuf_format(rc ? NULL : d);
        h = (h ^ (u64)fmt) * 0x100000001b3ull;
    }
    return h;
}
static u64 combine_sig(u64 isig, u64 vsig, int has_vbuf) {
    if (!has_vbuf) return isig == ~0ull ? ~1ull : isig;
    u64 h = isig ^ ((vsig * 0x9E3779B97F4A7C15ull) ^ (vsig >> 27));
    h ^= h >> 33;
    h *= 0xff51afd7ed558ccdull;
    h ^= h >> 33;
    return h == ~0ull ? ~1ull : h;
}
static u64 res_img_sig(const ShaderEnt* e) {
    u64 sig = 0;
    for (int i = 0; i < e->nimages && i < GCN_MAX_RES; i++)
        sig = mix_image_slot(sig, i, e->images[i].type, (u32)e->images[i].is_int);
    return sig;
}
static u64 res_vbuf_sig(const ShaderEnt* e) {
    u64 h = 0xcbf29ce484222325ull;
    for (int i = 0; i < e->nvbuf_fmts; i++)
        h = (h ^ (u64)e->vbuf_fmts[i].fmt) * 0x100000001b3ull;
    return h;
}
static u64 res_sig(const ShaderEnt* e) {
    return combine_sig(res_img_sig(e), res_vbuf_sig(e), e->nvbuf_fmts > 0);
}

static ShaderEnt* translate_one_ex(u64 addr, u64 fetch, int stage, const u32* sh, const u32* user, u32 ps_ena, u32 ps_addr,
                                   const u32* ps_cntl, u32 colf, int dual, u32 vs_out, u64 key);
static inline ShaderEnt* translate_one(u64 addr, u64 fetch, int stage, const u32* user, u32 ps_ena, u32 ps_addr, const u32* ps_cntl, u32 colf, int dual, u64 key) {
    return translate_one_ex(addr, fetch, stage, NULL, user, ps_ena, ps_addr, ps_cntl, colf, dual, 0, key);
}
static void code_samples(u64 addr, u32 n, u32* out, int k) {
    const u32* c = (const u32*)addr;
    for (int i = 0; i < k; i++) out[i] = n ? c[(u64)i * (n - 1) / (k - 1)] : 0;
}
static int code_same(const ShaderEnt* e) {
    u32 s[16], f[4];
    if (!e->dwords) return 1;
    if (!d1_mem_valid(e->addr, e->dwords * 4ull) || (e->fetch && e->fdwords && !d1_mem_valid(e->fetch, e->fdwords * 4ull))) return 0;
    code_samples(e->addr, e->dwords, s, 16);
    if (memcmp(s, e->chk, sizeof s)) return 0;
    if (e->fetch && e->fdwords) {
        code_samples(e->fetch, e->fdwords, f, 4);
        if (memcmp(f, e->fchk, sizeof f)) return 0;
    }
    return 1;
}
static u64 vs_link(u32 vs_out_cntl) { return (u64)(vs_out_cntl & 0x00E500FFu); }
static u64 cs_link(u32 nx, u32 ny, u32 nz, u32 rsrc2) {
    u64 h = ((u64)(nx & 0xffffu)) | ((u64)(ny & 0xffffu) << 16) | ((u64)(nz & 0xffffu) << 32);
    h ^= (u64)rsrc2 * 0x9E3779B97F4A7C15ull;
    return h | 1ull;
}
// A pixel shader's translation depends on how the vertex shader's outputs feed it
// (SPI_PS_INPUT_CNTL), which inputs are enabled and whether it blends with two colours: part of its identity.
static u64 ps_link(u32 ps_ena, u32 ps_addr, const u32* ps_cntl, u32 colf, int dual) {
    if (!ps_cntl) return 0;
    u64 h = 0xcbf29ce484222325ull ^ ps_ena ^ ((u64)ps_addr << 32);
    for (int i = 0; i < 32; i++) h = (h ^ ps_cntl[i]) * 0x100000001b3ull;
    if (d1_colf_key(colf)) h = (h ^ d1_colf_key(colf)) * 0x100000001b3ull;
    if (dual) h = (h ^ (1ull << 32)) * 0x100000001b3ull;
    return h | 1;
}
static ShaderEnt* translate_one_ex(u64 addr, u64 fetch, int stage, const u32* sh, const u32* user, u32 ps_ena, u32 ps_addr,
                                   const u32* ps_cntl, u32 colf, int dual, u32 vs_out, u64 key) {
    u32 cs_nx = 1, cs_ny = 1, cs_nz = 1, cs_r2 = 0;
    if (stage == GCN_STAGE_CS && sh) {
        u32 nx = sh[0x207] & 0xffffu, ny = sh[0x208] & 0xffffu, nz = sh[0x209] & 0xffffu;
        cs_nx = nx ? nx : 1u;
        cs_ny = ny ? ny : 1u;
        cs_nz = nz ? nz : 1u;
        cs_r2 = sh[0x213];
    }
    u64 link = stage == GCN_STAGE_CS ? cs_link(cs_nx, cs_ny, cs_nz, cs_r2)
             : stage == GCN_STAGE_PS ? ps_link(ps_ena, ps_addr, ps_cntl, colf, dual)
                                     : vs_link(vs_out);
    int sidx = stage == GCN_STAGE_PS ? 1 : stage == GCN_STAGE_CS ? 2 : 0;
    ShaderEnt* e = lookup(addr, fetch, stage, key, link);
    if (!e) return NULL;
    if (e->addr && !code_same(e)) {
        // a different shader now sits at this address: retire this translation, make a new one
        e->dead = 1;
        g_stale++;
        e = lookup(addr, fetch, stage, key, link);
        if (!e) return NULL;
    }
    if (e->addr) return e;
    if (key != ~0ull) g_variants++;
    e->link = link;
    e->addr = addr;
    e->fetch = fetch;
    e->stage = stage;
    e->key = key;
    g_ncache++;
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    u32 n = code_length(addr, 0), fn = fetch ? code_length(fetch, 1) : 0;
    // The game streams shaders in and out, so the same code turns up at many addresses: reuse
    // its translation (and with it the shader module and the pipelines built from it).
    u64 ch = 0;
    if (n) {
        ch = 0xcbf29ce484222325ull ^ ((u64)stage << 56) ^ (key * 0x9E3779B97F4A7C15ull) ^ (link * 0xC2B2AE3D27D4EB4Full);
        const u32* c = (const u32*)addr;
        for (u32 i = 0; i < n; i++) ch = (ch ^ c[i]) * 0x100000001b3ull;
        ch ^= (u64)n << 40;
        if (fn) {
            const u32* f = (const u32*)fetch;
            for (u32 i = 0; i < fn; i++) ch = (ch ^ f[i]) * 0x100000001b3ull;
            ch ^= (u64)fn << 20;
        }
        for (u32 i = (u32)(ch >> 47) & (CONTENT - 1);; i = (i + 1) & (CONTENT - 1)) {
            if (!g_content[i].e) break;
            ShaderEnt* c0 = g_content[i].e;
            if (g_content[i].h == ch && c0->stage == stage && c0->key == key && c0->link == link && c0->dwords == n &&
                c0->fdwords == fn && c0->status != ST_FAIL) {
                ShaderEnt keep = *e;
                memcpy(e, c0, offsetof(ShaderEnt, module));
                e->addr = keep.addr; e->fetch = keep.fetch;
                e->dead = 0;
                e->canon = c0->canon ? c0->canon : c0;
                code_samples(addr, n, e->chk, 16);
                if (fn) code_samples(fetch, fn, e->fchk, 4);
                g_shared++;
                return e;
            }
        }
    }
    DescCtx dc = {user};
    int img_base = stage == GCN_STAGE_PS ? BIND_PS_IMG : stage == GCN_STAGE_CS ? BIND_CS_IMG : BIND_VS_IMG;
    int smp_base = stage == GCN_STAGE_PS ? BIND_PS_SMP : stage == GCN_STAGE_CS ? BIND_CS_SMP : BIND_VS_SMP;
    GcnShaderIn in = {.stage = stage, .code = (const u32*)addr, .code_dwords = n,
                      .fetch = fn ? (const u32*)fetch : NULL, .fetch_dwords = fn,
                      .ps_input_ena = ps_ena, .ps_input_addr = ps_addr, .vs_out_cntl = stage == GCN_STAGE_VS ? vs_out : 0,
                      .desc = desc_value, .desc_ctx = &dc,
                      .image_binding_base = img_base,
                      .sampler_binding_base = smp_base,
                      .flatten = stage != GCN_STAGE_CS && d1_draw_flatten(),
                      .col_format = stage == GCN_STAGE_PS ? d1_colf_key(colf) : 0,
                      .dual_src = dual, .no_min_lod = !d1vk_min_lod(), .no_subgroup = !d1vk_subgroup_ops()};
    if (stage == GCN_STAGE_CS) {
        in.cs_local_size[0] = cs_nx;
        in.cs_local_size[1] = cs_ny;
        in.cs_local_size[2] = cs_nz;
        in.cs_pgm_rsrc2 = cs_r2;
    }
    if (ps_cntl) memcpy(in.ps_input_cntl, ps_cntl, sizeof in.ps_input_cntl);
    GcnShaderOut out;
    const char* sn = stage == GCN_STAGE_PS ? "PS" : stage == GCN_STAGE_CS ? "CS" : "VS";
    if (!n) {
        e->status = ST_FAIL;
        d1_log("[render] %s 0x%010lx: could not find the end of the shader", sn, addr);
    } else if (gcn_translate(&in, &out)) {
        e->status = ST_FAIL;
        d1_log("[render] %s 0x%010lx: translation failed: %s", sn, addr, out.error);
    } else {
        e->status = out.unsupported ? ST_GAPS : ST_OK;
        int nsampled = 0, nstorage = 0;
        for (int k = 0; k < out.nimages; k++) {
            if (out.images[k].is_storage) nstorage++;
            else nsampled++;
        }
        int img_over = stage == GCN_STAGE_CS ? (nsampled > STAGE_MAX_RES || nstorage > STAGE_MAX_RES) : (out.nimages > STAGE_MAX_RES);
        if (img_over || out.nsamplers > STAGE_MAX_RES) {
            e->status = ST_GAPS;
            d1_log("[render] %s 0x%010lx: uses %d textures (max %d)", sn, addr, out.nimages, STAGE_MAX_RES);
        }
        e->spirv = out.spirv;
        e->spirv_words = out.spirv_words;
        out.spirv = NULL;
        memcpy(e->images, out.images, sizeof e->images);
        memcpy(e->samplers, out.samplers, sizeof e->samplers);
        e->nimages = out.nimages;
        e->nsamplers = out.nsamplers;
        e->outputs = out.outputs;
        e->writes_depth = out.writes_depth;
        e->kills = out.kills;
        if (out.nvbuf_fmts) {
            e->vbuf_fmts = malloc((size_t)out.nvbuf_fmts * sizeof *e->vbuf_fmts);
            if (e->vbuf_fmts) {
                memcpy(e->vbuf_fmts, out.vbuf_fmts, (size_t)out.nvbuf_fmts * sizeof *e->vbuf_fmts);
                e->nvbuf_fmts = out.nvbuf_fmts;
            } else {
                e->status = ST_FAIL;
            }
        }
        if (out.nflat) {
            e->flat = malloc(out.nflat * sizeof *e->flat);
            if (e->flat) { memcpy(e->flat, out.flat, out.nflat * sizeof *e->flat); e->nflat = out.nflat; }
            else e->status = ST_FAIL;
        }
        e->flat_dwords = out.flat_dwords;
        memcpy(e->vsh, out.flat_vsharp, sizeof e->vsh);
        e->nvsh = out.nflat_vsharp;
        e->unflat = out.unflat_loads;
        if (stage == GCN_STAGE_CS) memcpy(e->cs_local_size, in.cs_local_size, sizeof e->cs_local_size);
        g_unflat_shaders += out.unflat_loads > 0;
        g_flat_shaders += out.nflat > 0;
        // each kind is named the first time it is seen; the first 32 shaders with gaps also say their address
        if (out.unsupported) {
            static int shown;
            int said = shown++ < 32;
            if (said) d1_log("[render] %s 0x%010lx: not yet translated: %s", sn, addr, out.unsupported_list);
            for (char* tok = strtok(out.unsupported_list, " "); tok; tok = strtok(NULL, " "))
                if (gcn_list_add(g_gaps, sizeof g_gaps, tok) && !said)
                    d1_log("[render] %s 0x%010lx: not yet translated: %s", sn, addr, tok);
        }
        static char left_out[2048];
        for (char* tok = strtok(out.dropped_list, " "); tok; tok = strtok(NULL, " "))
            if (gcn_list_add(left_out, sizeof left_out, tok))
                d1_log("[render] %s 0x%010lx: left out (the draw still runs): %s", sn, addr, tok);
        gcn_translate_free(&out);
    }
    e->dwords = n;
    code_samples(addr, n, e->chk, 16);
    e->fdwords = fn;
    if (fn) code_samples(fetch, fn, e->fchk, 4);
    e->img_sig = res_img_sig(e);
    e->sig = res_sig(e);
    if (ch && e->status != ST_FAIL && g_ncontent < CONTENT * 3 / 4)
        for (u32 i = (u32)(ch >> 47) & (CONTENT - 1);; i = (i + 1) & (CONTENT - 1))
            if (!g_content[i].e) { g_content[i].e = e; g_content[i].h = ch; g_ncontent++; break; }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    g_ms_x1000 += (u64)((t1.tv_sec - t0.tv_sec) * 1000000 + (t1.tv_nsec - t0.tv_nsec) / 1000);
    g_counts[sidx][e->status]++;
    return e;
}

// The draw before's translations, per stage (VS, PS). With the same key and the same texture types,
// and the code still the same (checked at every draw), lookup() would find the same entries again.
// dual and vs_out are inputs of link that StageKey doesn't hold: compared next to it.
static struct { StageKey k; ShaderEnt *base, *var; u64 sig; int same_refs, dual; u32 vs_out; } g_prev[2];
static int reusable(const ShaderEnt* e) { return e && !e->dead && code_same(e); }
static void mark_used(ShaderEnt* e) { if (e->used != g_frame) e->used = g_frame; }

// Every load puts the game's shaders at new addresses, so in a few hours of play the table by address filled up and
// each new shader was refused: no world, no ship. Once a frame: when it has grown by SWEEP_AT, the entries not drawn
// for SWEEP_IDLE frames go. Their translations stay in g_content, where a shader that comes back finds its own.
#define SWEEP_AT (CACHE / 8)
#define SWEEP_IDLE 3600
static void sweep_shaders(void) {
    static int next = SWEEP_AT;
    static u32 last;
    g_frame++;
    if (g_ncache < next || g_frame - last < 600) return;  // a table full of live entries is not walked every frame
    last = g_frame;
    ShaderEnt** keep = malloc((size_t)g_ncache * sizeof *keep);
    if (!keep) return;
    int n = 0;
    for (u32 i = 0; i < CACHE; i++) {
        ShaderEnt* e = g_cache[i];
        if (!e) continue;
        if (g_frame - e->used < SWEEP_IDLE) keep[n++] = e;
        else if (e->canon || e->status == ST_FAIL) free(e);  // the rest are what the others were copied from
    }
    memset(g_cache, 0, sizeof g_cache);
    for (int i = 0; i < n; i++) {
        u64 h = shader_hash(keep[i]->addr, keep[i]->fetch, keep[i]->stage, keep[i]->key, keep[i]->link);
        while (g_cache[h & (CACHE - 1)]) h++;
        g_cache[h & (CACHE - 1)] = keep[i];
    }
    free(keep);
    memset(g_prev, 0, sizeof g_prev);
    g_swept += (u64)(g_ncache - n);
    g_ncache = n;
    next = n + SWEEP_AT < CACHE_FULL ? n + SWEEP_AT : CACHE_FULL;
}

// Compare the cached key against live registers in place. On a hit there is no
// reason to build a temporary StageKey and copy the entire PS input table.
static int same_stage_key(const StageKey* k, u64 addr, u64 fetch, u32 ena, u32 input, const u32* cntl, u32 colf) {
    static const u32 zero[32];
    return k->addr == addr && k->fetch == fetch && k->ps_ena == ena && k->ps_addr == input &&
           k->colf == d1_colf_key(colf) && !memcmp(k->cntl, cntl ? cntl : zero, sizeof k->cntl);
}

// Returns the stage's translation and leaves its image descriptors, as read now, in t.
static ShaderEnt* translate_ex(u64 addr, u64 fetch, int stage, const u32* user, u32 ps_ena, u32 ps_addr,
                               const u32* ps_cntl, u32 colf, int dual, u32 vs_out, u32 t[][8]) {
    __typeof__(g_prev[0])* p = &g_prev[stage == GCN_STAGE_PS];
    u32 vkey = stage == GCN_STAGE_VS ? (vs_out & 0x00E500FFu) : 0;
    if (!same_stage_key(&p->k, addr, fetch, ps_ena, ps_addr, ps_cntl, colf) || p->dual != dual ||
        p->vs_out != vkey || !reusable(p->base)) {
        p->dual = dual;
        p->vs_out = vkey;
        p->k = d1_stage_key(addr, fetch, ps_ena, ps_addr, ps_cntl, colf);
        p->base = translate_one_ex(addr, fetch, stage, NULL, user, ps_ena, ps_addr, ps_cntl, colf, dual, vs_out, ~0ull);
        p->var = NULL;
    }
    ShaderEnt* e = p->base;
    if (!e) return e;
    mark_used(e);
    if (e->status == ST_FAIL || (!e->nimages && !e->nvbuf_fmts)) return e;
    u64 isig = 0;
    if (e->nimages) {
        read_images_n(e, user, t, STAGE_MAX_RES);
        isig = image_sig(e->nimages, t);
    }
    u64 sig = e->nvbuf_fmts ? combine_sig(isig, vbuf_sig(e->vbuf_fmts, e->nvbuf_fmts, user), 1)
                            : combine_sig(isig, 0, 0);
    if (sig == e->sig) return e;
    if (sig != p->sig || !reusable(p->var)) {
        p->var = translate_one_ex(addr, fetch, stage, NULL, user, ps_ena, ps_addr, ps_cntl, colf, dual, vs_out, sig);
        p->sig = sig;
        p->same_refs = p->var && p->var->nimages == e->nimages;
        for (int i = 0; p->same_refs && i < e->nimages; i++)
            p->same_refs = !memcmp(&p->var->images[i].ref, &e->images[i].ref, sizeof e->images[i].ref);
    }
    if (!p->var) return e;
    mark_used(p->var);
    if (p->var->nimages && !p->same_refs) read_images_n(p->var, user, t, STAGE_MAX_RES);
    return p->var;
}
static inline ShaderEnt* translate(u64 addr, u64 fetch, int stage, const u32* user, u32 ps_ena, u32 ps_addr,
                                   const u32* ps_cntl, u32 colf, int dual, u32 t[][8]) {
    return translate_ex(addr, fetch, stage, user, ps_ena, ps_addr, ps_cntl, colf, dual, 0, t);
}

static ShaderEnt* translate_cs(u64 addr, const u32* sh) {
    const u32* user = &sh[0x240];
    ShaderEnt* e = translate_one_ex(addr, 0, GCN_STAGE_CS, sh, user, 0, 0, NULL, 0, 0, 0, ~0ull);
    if (!e) return NULL;
    mark_used(e);
    if (e->status == ST_FAIL || (!e->nimages && !e->nvbuf_fmts)) return e;
    u64 isig = 0;
    if (e->nimages) {
        u32 tmp_t[GCN_MAX_RES][8];
        read_images_n(e, user, tmp_t, GCN_MAX_RES);
        isig = image_sig(e->nimages, tmp_t);
    }
    u64 sig = e->nvbuf_fmts ? combine_sig(isig, vbuf_sig(e->vbuf_fmts, e->nvbuf_fmts, user), 1)
                            : combine_sig(isig, 0, 0);
    if (sig == e->sig) return e;
    ShaderEnt* v = translate_one_ex(addr, 0, GCN_STAGE_CS, sh, user, 0, 0, NULL, 0, 0, 0, sig);
    if (v) mark_used(v);
    return v ? v : e;
}

// texture formats in use: (type, data format, number format, tile mode) -> count
static u64 sh_addr(const u32* sh, u32 pgm) { return (u64)sh[pgm] << 8 | (u64)(sh[pgm + 1] & 0xff) << 40; }

// Called by the command processor at each draw, with the current register file.
void d1_render_draw(const u32* ctx, const u32* sh, const u32* uc, const void* drawinfo) {
    if (!enabled()) return;
    u64 t0 = d1_prof_now();
    pthread_mutex_lock(&g_lock);
    g_draws++;
    g_frame_draws++;
    u64 vs = sh_addr(sh, 0x48), ps = sh_addr(sh, 0x08);
    const u32* vs_user = &sh[0x4C];
    const u32* ps_user = &sh[0x0C];
    u32 vs_nuser = (sh[0x48 + 3] >> 1) & 0x1f;
    u64 fetch = 0;
    if (vs_nuser >= 2) fetch = vs_user[0] | (u64)(vs_user[1] & 0xff) << 32;
    if (fetch && !d1_mem_valid(fetch, 16)) fetch = 0;
    ShaderEnt *ve = NULL, *pe = NULL;
    int ok = 1;
    DrawImages img;  // filled for the stages that have textures
    if (vs) { ve = translate_ex(vs, fetch, GCN_STAGE_VS, vs_user, 0, 0, NULL, 0, 0, ctx[0x207], img.t[0]); ok &= ve && ve->status == ST_OK; }
    else ok = 0;
    int dual = d1vk_dual_src_blend() && gcn_dual_src(ctx);  // as draw.c decides it for the pipeline
    if (ps) { pe = translate(ps, 0, GCN_STAGE_PS, ps_user, ctx[0x1B3], ctx[0x1B4], &ctx[0x191], ctx[0x1C5], dual, img.t[1]); ok &= pe && pe->status == ST_OK; }
    if (ok) { g_drawable++; g_frame_drawable++; }
    pthread_mutex_unlock(&g_lock);
    if (t0) d1_prof_xlat_ns += d1_prof_now() - t0;
    if (ok && drawinfo) d1_draw_execute(ctx, sh, uc, ve, pe, drawinfo, &img);
    static int logged_display;
    if (logged_display) return;  // only the log below is left: don't take the lock again for it
    pthread_mutex_lock(&g_lock);

    // texture census: every 8-dword T# that user data points straight at is skipped here; we
    // look at the descriptor tables the PS reads through its first pointer (common layout)
    // Display buffer tiling: the first draw into a display buffer tells us
    if (!logged_display) {
        u64 rt0 = (u64)ctx[0x318] << 8;
        int di = d1_video_display_index(rt0);
        if (di >= 0 && (ctx[0x08E] & 0xf)) {
            logged_display = 1;
            u32 info = ctx[0x31C], attrib = ctx[0x31D];
            d1_log("[render] display buffer %d is drawn as: CB format %u, number type %u, tile mode index %u "
                   "(CB_COLOR0_INFO 0x%08x ATTRIB 0x%08x PITCH 0x%08x)",
                   di, (info >> 2) & 0x1f, (info >> 8) & 7, attrib & 0x1f, info, attrib, ctx[0x319]);
        }
    }
    pthread_mutex_unlock(&g_lock);
}

void d1_render_flush_why(int why) {
    if (enabled()) d1_draw_flush_why(why);
}
u64 d1_render_flush_async(void) { return enabled() ? d1_draw_flush_async() : 0; }
void d1_render_wait_done(u64 v) { if (enabled()) d1_draw_wait_done(v); }
int d1_render_dma(u64 dst, u64 src, u64 n, int fill, u32 val) { return enabled() ? d1_draw_dma(dst, src, n, fill, val) : 0; }
void d1_render_dma_read(u64 a, void* out, u64 len) {
    if (enabled()) d1_draw_dma_read(a, out, len);
    else memcpy(out, (const void*)(uintptr_t)a, len);
}
int d1_render_dma_overlap(u64 a, u64 len) { return enabled() ? d1_draw_dma_overlap(a, len) : 0; }
int d1_render_cp_write(u64 addr, const void* src, u64 len) {
    return enabled() ? d1_draw_cp_write(addr, src, len, 0) : 0;
}
int d1_render_ce_dump(u64 addr, const void* src, u64 len) {
    return enabled() ? d1_draw_ce_dump(addr, src, len) : 0;
}
int d1_render_label_write(u64 addr, const void* src, u64 len) {
    return enabled() ? d1_draw_cp_write(addr, src, len, 1) : 0;
}

// Compute dispatches: not executed yet. Counted, with each distinct compute shader logged once,
// so we know how much of the frame depends on them.
static struct { u64 addr; u32 nx, ny, nz; u64 uses; } g_cs[512];
static int g_ncs;
static u64 g_dispatches, g_dispatch_groups;
// Compute shaders aren't run yet. To support them, save each one the first time it's seen
// (its code, and the state and descriptor tables of its first dispatches) under
// <user dir>/compute, so they can be studied. These stay on this machine.
static void save_compute_shader(u64 pgm) {
    if (!g_userdir || !g_userdir[0]) return;
    char dir[1100], path[1200];
    snprintf(dir, sizeof dir, "%s/compute", g_userdir);
    mkdir(dir, 0755);
    u32 len = 0;
    for (u32 k = 0; k < (1u << 16); k++) {
        if (!d1_mem_valid(pgm + k * 4ull, 4)) break;
        if (((const u32*)pgm)[k] == 0xBF810000u) { len = (k + 1) * 4 + 0x100; break; }
    }
    if (!len || !d1_mem_valid(pgm, len)) return;
    snprintf(path, sizeof path, "%s/CS_%010lx.bin", dir, pgm);
    FILE* f = fopen(path, "wb");
    if (!f) return;
    fwrite((const void*)pgm, 1, len, f);
    fclose(f);
    d1_log("[compute] saved compute shader 0x%010lx (%u bytes) to %s", pgm, len, path);
}

static void save_dispatch(const u32* sh, u64 pgm, u32 gx, u32 gy, u32 gz, int indirect) {
    if (!g_userdir || !g_userdir[0]) return;
    static int saved;
    if (saved >= 12) return;
    saved++;
    char path[1200];
    snprintf(path, sizeof path, "%s/compute/dispatches.txt", g_userdir);
    FILE* f = fopen(path, "a");
    if (!f) return;
    fprintf(f, "dispatch %s %ux%ux%u groups, shader 0x%010lx, threads %ux%ux%u, rsrc1 %08x rsrc2 %08x\n  user data:",
            indirect ? "indirect" : "direct", gx, gy, gz, pgm, sh[0x207] & 0xffff, sh[0x208] & 0xffff, sh[0x209] & 0xffff,
            sh[0x212], sh[0x213]);
    for (int k = 0; k < 16; k++) fprintf(f, " %08x", sh[0x240 + k]);
    fprintf(f, "\n");
    // 64-bit pointers in the user data: show what they point at (descriptor tables, constants)
    for (int k = 0; k + 1 < 16; k++) {
        u64 p = (u64)sh[0x240 + k] | (u64)sh[0x241 + k] << 32;
        if (p < 0x100000000ull || p >= (1ull << 40) || !d1_mem_valid(p, 256)) continue;
        fprintf(f, "  user[%d..%d] -> 0x%010lx:", k, k + 1, p);
        for (int j = 0; j < 64; j++) fprintf(f, "%s%08x", j % 8 ? " " : "\n    ", ((const u32*)p)[j]);
        fprintf(f, "\n");
    }
    fclose(f);
}

// The SDK's rectangle copy between two images (load from one T#, store into another), which the
// menus use for the cursor and icons. Recognised by a hash of its 28 instruction words.
int d1_draw_copy_rect(const u32 src[8], const u32 dst[8], u32 sx, u32 sy, u32 dx, u32 dy, u32 w, u32 h);
static int is_copy_kernel(u64 pgm) {
    if (!d1_mem_valid(pgm, 28 * 4)) return 0;
    const u32* c = (const u32*)pgm;
    u64 h = 0xcbf29ce484222325ull;
    for (int i = 0; i < 28; i++) { h ^= c[i]; h *= 0x100000001b3ull; }
    return h == 0x67e19c9662cd42ddull;
}
static int run_copy_kernel(const u32* sh) {
    const u32* u = &sh[0x240];
    u64 dp = (u64)u[2] | (u64)(u[3] & 0xffff) << 32;
    u64 cb = (u64)u[12] | (u64)(u[13] & 0xffff) << 32;
    if (!d1_mem_valid(dp, 32) || !d1_mem_valid(cb, 24)) return -1;
    const u32* k = (const u32*)cb;  // dst x, dst y, src x, src y, width, height
    return d1_draw_copy_rect(&u[4], (const u32*)dp, k[2], k[3], k[0], k[1], k[4], k[5]);
}

void d1_render_dispatch(const u32* sh, u32 gx, u32 gy, u32 gz, int indirect) {
    if (!enabled()) return;
    u64 pgm = ((u64)sh[0x20C] | (u64)(sh[0x20D] & 0xff) << 32) << 8;
    u32 nx = sh[0x207] & 0xffff, ny = sh[0x208] & 0xffff, nz = sh[0x209] & 0xffff;
    ShaderEnt* ce = NULL;
    pthread_mutex_lock(&g_lock);
    g_dispatches++;
    if (!indirect) g_dispatch_groups += (u64)gx * gy * gz;
    if (pgm) ce = translate_cs(pgm, sh);
    int i;
    for (i = 0; i < g_ncs; i++) if (g_cs[i].addr == pgm) break;
    if (i == g_ncs && g_ncs < 512) {
        g_cs[g_ncs++] = (typeof(g_cs[0])){pgm, nx, ny, nz, 0};
        save_compute_shader(pgm);
        if (g_ncs <= 64)
            d1_log("[compute] new compute shader 0x%010lx, %ux%ux%u threads per group (translated: %s)",
                   pgm, nx, ny, nz,
                   !ce ? "failed" : ce->status == ST_OK ? "ok" : ce->status == ST_GAPS ? "gaps" : "fail");
    }
    if (i < 512 && i < g_ncs) g_cs[i].uses++;
    save_dispatch(sh, pgm, gx, gy, gz, indirect);
    pthread_mutex_unlock(&g_lock);
    if (ce && ce->status == ST_OK) {
        GcnResource cs_imgs[STAGE_MAX_RES], cs_stor[STAGE_MAX_RES];
        int ncs_img = 0, ncs_stor = 0;
        for (int k = 0; k < ce->nimages; k++) {
            if (ce->images[k].is_storage) {
                if (ncs_stor < STAGE_MAX_RES) cs_stor[ncs_stor++] = ce->images[k];
            } else {
                if (ncs_img < STAGE_MAX_RES) cs_imgs[ncs_img++] = ce->images[k];
            }
        }
        D1ComputeDispatch disp = {
            .spirv = ce->spirv,
            .spirv_words = ce->spirv_words,
            .shader_key = ce->addr ^ ce->link ^ ce->sig,
            .sh = sh,
            .user = &sh[0x240],
            .gx = gx,
            .gy = gy,
            .gz = gz,
            .indirect = indirect,
            .images = cs_imgs,
            .nimages = ncs_img,
            .storage = cs_stor,
            .nstorage = ncs_stor,
            .samplers = ce->samplers,
            .nsamplers = ce->nsamplers,
            .writes_guest_mem = 1,
        };
        if (!d1_draw_dispatch_compute(&disp)) return;
    }
    if (!indirect && is_copy_kernel(pgm)) {
        static int logged;
        int rc = run_copy_kernel(sh);
        if (!logged++) d1_log("[compute] 0x%010lx is the SDK image copy: fallback GPU copy%s", pgm, rc ? " (first one could not be done)" : "");
    }
}
void d1_draw_stats(void);

void d1_render_frame(void) {
    if (!enabled()) return;
    pthread_mutex_lock(&g_lock);
    g_last_draws = g_frame_draws;
    g_last_drawable = g_frame_drawable;
    g_frame_draws = g_frame_drawable = 0;
    sweep_shaders();
    static time_t last;
    time_t now = time(NULL);
    int report = now - last >= 10;
    if (report) last = now;
    pthread_mutex_unlock(&g_lock);
    if (!report) return;
    if (d1_split) d1_split_drain(DRAIN_STATS);  // most of what it prints belongs to the recorder
    d1_render_summary();
}


// Per-thread CPU use since the last call, from /proc/self/task: shows which thread limits the frame rate.
static void thread_cpu_stats(void) {
    enum { MAXT = 512 };
    static struct { int tid; unsigned long ticks; } prev[MAXT];
    static int nprev;
    static struct timespec tlast;
    struct timespec tn; clock_gettime(CLOCK_MONOTONIC, &tn);
    double secs = tlast.tv_sec ? (tn.tv_sec - tlast.tv_sec) + (tn.tv_nsec - tlast.tv_nsec) / 1e9 : 0;
    tlast = tn;
    struct { int tid; unsigned long ticks; char name[20]; double pct; } cur[MAXT];
    int n = 0;
#ifdef _WIN32
    long hz = 10000000;  // 100 ns units
    n = d1w_thread_times(MAXT, &cur[0].tid, sizeof cur[0], &cur[0].ticks, cur[0].name);
    for (int i = 0; i < n; i++) {
        unsigned long before = 0; int found = 0;
        for (int j = 0; j < nprev; j++) if (prev[j].tid == cur[i].tid) { before = prev[j].ticks; found = 1; break; }
        cur[i].pct = secs > 0 && found ? 100.0 * (double)(cur[i].ticks - before) / hz / secs : 0;
    }
#else
    long hz = sysconf(_SC_CLK_TCK);
    DIR* d = opendir("/proc/self/task");
    if (!d) return;
    struct dirent* e;
    while ((e = readdir(d)) && n < MAXT) {
        if (e->d_name[0] == '.') continue;
        char path[64], buf[512];
        snprintf(path, sizeof path, "/proc/self/task/%s/stat", e->d_name);
        FILE* f = fopen(path, "r");
        if (!f) continue;
        size_t len = fread(buf, 1, sizeof buf - 1, f);
        fclose(f);
        buf[len] = 0;
        char* lp = strchr(buf, '('), *rp = strrchr(buf, ')');
        if (!lp || !rp) continue;
        int nl = (int)(rp - lp - 1); if (nl > 19) nl = 19; if (nl < 0) nl = 0;
        memcpy(cur[n].name, lp + 1, nl); cur[n].name[nl] = 0;
        unsigned long ut = 0, st = 0;
        // after ")": state ppid pgrp session tty tpgid flags minflt cminflt majflt cmajflt utime stime
        if (sscanf(rp + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu", &ut, &st) != 2) continue;
        cur[n].tid = atoi(e->d_name);
        cur[n].ticks = ut + st;
        unsigned long before = 0; int found = 0;
        for (int i = 0; i < nprev; i++) if (prev[i].tid == cur[n].tid) { before = prev[i].ticks; found = 1; break; }
        cur[n].pct = secs > 0 && found ? 100.0 * (double)(cur[n].ticks - before) / hz / secs : 0;
        n++;
    }
    closedir(d);
#endif
    for (int i = 0; i < n; i++) { prev[i].tid = cur[i].tid; prev[i].ticks = cur[i].ticks; }
    nprev = n;
    if (secs <= 0) return;
    // merge threads with the same name (job workers, GuestThreads), then list the busiest
    double total = 0;
    for (int i = 0; i < n; i++) total += cur[i].pct;
    char out[600]; int o = 0;
    for (int shown = 0; shown < 10; shown++) {
        int best = -1; double bp = 0.5;
        for (int i = 0; i < n; i++) if (cur[i].pct > bp) { bp = cur[i].pct; best = i; }
        if (best < 0) break;
        o += snprintf(out + o, sizeof out - o, "%s%s %.0f%%", shown ? ", " : "", cur[best].name, cur[best].pct);
        cur[best].pct = 0;
        if (o > 520) break;
    }
    d1_log("[cpu] all threads %.0f%% of one core; busiest (100%% = one full core): %s", total, o ? out : "-");
}

void d1_render_summary(void) {
    if (!enabled()) return;
    pthread_mutex_lock(&g_lock);
    d1_log("[render] shaders translated: VS %lu ok / %lu with gaps / %lu failed, PS %lu / %lu / %lu "
           "(%.1f ms total); last frame %lu draws, %lu with both shaders translated",
           g_counts[0][0], g_counts[0][1], g_counts[0][2], g_counts[1][0], g_counts[1][1], g_counts[1][2],
           g_ms_x1000 / 1000.0, g_last_draws, g_last_drawable);
    d1_log("[render] shader cache: %d entries (%lu texture-type variants made); %lu reused the translation of the same code seen at another address; %lu replaced because a different shader was loaded at the same address, %lu dropped after long disuse, %lu not made (cache full)",
           g_ncache, g_variants, g_shared, g_stale, g_swept, g_cache_full);
    if (d1_draw_flatten())
        d1_log("[render] flattened descriptor loads: %lu shaders use them, %lu still read some tables from game memory", g_flat_shaders, g_unflat_shaders);
    if (g_gaps[0]) d1_log("[render] instructions not yet translated:%s", g_gaps);
    if (g_dispatches)
        d1_log("[compute] %lu dispatches so far (%lu thread groups in direct ones) from %d compute shaders "
               "(CS translated: %lu ok / %lu with gaps / %lu failed)",
               g_dispatches, g_dispatch_groups, g_ncs, g_counts[2][0], g_counts[2][1], g_counts[2][2]);
    pthread_mutex_unlock(&g_lock);
    d1_draw_stats();
    d1_kernel_wait_stats();
    d1_gpu_frame_stats();
    thread_cpu_stats();
    { void d1_vk_stats(void); d1_vk_stats(); }
}
