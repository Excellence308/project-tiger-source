// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: null GPU and video out.
//
// Nothing is drawn. Submitted command buffers are walked so the GPU's side effects that the CPU
// waits on still happen: end-of-pipe / release-mem label writes and interrupts, WRITE_DATA,
// DMA_DATA fills and copies, and flips (completed on a 60 Hz "vblank" thread). That lets the
// game's frame loop run without a renderer.
#define _GNU_SOURCE
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <x86intrin.h>

#include "d1.h"
#include "render_int.h"

static atomic_ullong g_submits, g_eops, g_flips, g_flip_wait_ns;
static int d1_flip_ahead_cfg(void) {
    static int ahead = -1;
    if (ahead < 0) { const char* e = getenv("D1_FLIP_AHEAD"); ahead = e && *e ? atoi(e) : 1; if (ahead < 0) ahead = 0; if (ahead > 7) ahead = 7; }
    return ahead;
}
static u64 now_mono(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (u64)t.tv_sec * 1000000000ull + t.tv_nsec; }
static int g_gpu_log_once[256];

static u64 gpu_clock(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000ull + t.tv_nsec;
}

// ==========================================================================================
// D1_FRAME_TIMELINE=1: one record per flip (ns, QueryPerformanceCounter), summarised every 5 s.
//   sub: the game calls submit-and-flip      rs/re: the GPU thread starts / finishes the frame's work
//   busy/idle: the GPU thread working / waiting for the game's submits within that span
//   qs: last vkQueueSubmit of the frame      gd: the interrupt thread sees the GPU finished it
//   ps/pe: the vblank thread starts / ends the present
#define FTL_N 2048
//   split/draws: with the split, whether it was on (2) or off (1), and the recording thread working
typedef struct { u64 sub, rs, re, busy, idle, qs, qs0, tv, tv0, gd, gpu, ps, pe, split, draws; } FtlFrame;
static FtlFrame g_ftl[FTL_N];
static u64 g_ftl_cur_n;  // the frame the GPU thread is on: g_ftl_rec_n, or later with the split
static u64 g_ftl_sub_n, g_ftl_rec_n, g_ftl_pres_n, g_ftl_read_n, g_ftl_subst_n, g_ftl_last_sum;
static int g_ftl_on = -1;
static int g_split_ab;
static pthread_mutex_t g_ftl_m = PTHREAD_MUTEX_INITIALIZER;
u64 d1_ftl_now(void) {
    if (g_ftl_on < 0) { const char* e = getenv("D1_FRAME_TIMELINE"); g_ftl_on = e && *e == '1'; }
    if (!g_ftl_on) return 0;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC_RAW, &t);
    return (u64)t.tv_sec * 1000000000ull + t.tv_nsec;
}
#define FTL(n) g_ftl[(n) % FTL_N]
static void ftl_busy(u64 t0) {  // the GPU thread worked from t0 until now, on the frame it is recording
    if (!t0) return;
    u64 t1 = d1_ftl_now();
    pthread_mutex_lock(&g_ftl_m);
    FtlFrame* f = &FTL(g_ftl_cur_n);
    if (!f->rs) f->rs = t0;
    f->busy += t1 - t0;
    f->split |= d1_split ? 2 : 1;
    if (!d1_split) g_ftl_subst_n = g_ftl_rec_n;
    pthread_mutex_unlock(&g_ftl_m);
}
static void ftl_idle(u64 t0) {  // ... waited for work from t0 until now
    if (!t0) return;
    u64 t1 = d1_ftl_now();
    pthread_mutex_lock(&g_ftl_m);
    FTL(g_ftl_cur_n).idle += t1 - t0;
    pthread_mutex_unlock(&g_ftl_m);
}
static void ftl_recorded(u64 draws) {  // the flip's work and the submit after it are done: next frame
    u64 t = d1_ftl_now();
    if (!t) return;
    pthread_mutex_lock(&g_ftl_m);
    FTL(g_ftl_rec_n).re = t;
    FTL(g_ftl_rec_n).draws = draws;
    g_ftl_rec_n++;
    if (draws) g_ftl_subst_n = g_ftl_rec_n;
    pthread_mutex_unlock(&g_ftl_m);
}
void d1_ftl_qsubmit(u64 tl) {  // draw.c: a batch went to the queue (any thread); it belongs to the frame being recorded
    u64 t = d1_ftl_now();
    if (!t) return;
    pthread_mutex_lock(&g_ftl_m);
    FtlFrame* f = &FTL(g_ftl_subst_n);
    f->qs = t;
    f->tv = tl;
    if (!f->tv0) { f->tv0 = tl; f->qs0 = t; }
    pthread_mutex_unlock(&g_ftl_m);
}
void d1_ftl_gpu_time(u64 tv, u64 ns) {  // draw.c: a batch (timeline value tv) took ns on the GPU
    if (!g_ftl_on) return;
    pthread_mutex_lock(&g_ftl_m);
    for (u64 n = g_ftl_rec_n > 64 ? g_ftl_rec_n - 64 : 0; n <= g_ftl_rec_n; n++)
        if (FTL(n).tv0 && tv >= FTL(n).tv0 && tv <= FTL(n).tv) { FTL(n).gpu += ns; break; }
    pthread_mutex_unlock(&g_ftl_m);
}
static void ftl_gpu_done(u64 tv) {  // the interrupt thread saw the timeline reach tv
    u64 t = d1_ftl_now();
    if (!t || !tv) return;
    pthread_mutex_lock(&g_ftl_m);
    for (u64 n = g_ftl_rec_n > 16 ? g_ftl_rec_n - 16 : 0; n <= g_ftl_rec_n; n++)
        if (FTL(n).tv && FTL(n).tv <= tv && !FTL(n).gd) FTL(n).gd = t;
    pthread_mutex_unlock(&g_ftl_m);
}
static void ftl_guest_flip(void) {  // the game's submit-and-flip call
    u64 t = d1_ftl_now();
    if (!t) return;
    pthread_mutex_lock(&g_ftl_m);
    FTL(g_ftl_sub_n++).sub = t;
    pthread_mutex_unlock(&g_ftl_m);
}
static int u64cmp(const void* a, const void* b) { u64 x = *(const u64*)a, y = *(const u64*)b; return x < y ? -1 : x > y; }
static void ftl_summary(u64 from, u64 to) {  // frames [from, to), all presented; called with g_ftl_m held
    enum { M = 11 };
    static const char* nm[M] = {"interval", "game-flips", "gpu-thread-busy", "gpu-thread-idle", "flip-to-recorded", "submit-to-gpu-done",
                                "flip-to-present", "present-call", "gpu-exec", "first-submit-to-done", "draw-thread-busy"};
    static u64 v[M][FTL_N];
    int c[M] = {0};
    u64 split = 0;
    for (u64 k = from; k < to; k++) {
        FtlFrame *a = &FTL(k), *b = &FTL(k - 1);
        if (!a->pe || !b->pe || !a->sub || !b->sub || !a->re) continue;
        split |= a->split;
        v[0][c[0]++] = a->pe - b->pe;
        v[1][c[1]++] = a->sub - b->sub;
        v[2][c[2]++] = a->busy;
        v[3][c[3]++] = a->idle;
        v[4][c[4]++] = a->re > a->sub ? a->re - a->sub : 0;
        if (a->qs && a->gd > a->qs) v[5][c[5]++] = a->gd - a->qs;
        v[6][c[6]++] = a->ps > a->sub ? a->ps - a->sub : 0;
        v[7][c[7]++] = a->pe - a->ps;
        if (a->gpu) v[8][c[8]++] = a->gpu;
        if (a->qs0 && a->gd > a->qs0) v[9][c[9]++] = a->gd - a->qs0;
        if (a->draws) v[10][c[10]++] = a->draws;
    }
    if (c[0] < 20) return;
    char o[600]; int oo = 0;
    double med[M] = {0};
    for (int i = 0; i < M; i++) {
        if (!c[i]) continue;
        qsort(v[i], c[i], sizeof(u64), u64cmp);
        med[i] = v[i][c[i] / 2] / 1e6;
        oo += snprintf(o + oo, sizeof o - oo, " %s %.2f/%.2f", nm[i], med[i], v[i][c[i] * 95 / 100] / 1e6);
    }
    const char* why = med[10] >= 0.7 * med[0] && med[10] >= med[2] ? "the split's second thread (busy >= 70% of the interval)"
                      : med[2] >= 0.7 * med[0] ? "GPU thread recording draws (busy >= 70% of the interval)"
                      : med[3] >= 0.3 * med[0] ? "the game (GPU thread idle >= 30% of the interval, waiting for submits)"
                      : med[5] >= 0.7 * med[0] ? "GPU execution" : med[7] >= 0.5 * med[0] ? "the present call" : "none clear";
    d1_log("[timeline] %d frames%s, ms median/p95:%s", c[0], split == 2 ? ", split on" : split == 3 ? ", split changed" : g_split_ab ? ", split off" : "", o);
    d1_log("[timeline] limiting stage: %s", why);
}
static void ftl_present(u64 ps, u64 k) {  // the vblank thread presented frame k, from ps until now
    if (!ps) return;
    u64 pe = d1_ftl_now();
    pthread_mutex_lock(&g_ftl_m);
    if (k + 1 > g_ftl_pres_n) g_ftl_pres_n = k + 1;
    FtlFrame* f = &FTL(k);
    f->ps = ps; f->pe = pe;
    memset(&FTL(k + FTL_N / 2), 0, sizeof(FtlFrame));  // a slot well ahead of everything in flight, ready for its frame
    if (pe - g_ftl_last_sum > 5000000000ull) {
        if (g_ftl_last_sum) ftl_summary(g_ftl_pres_n - g_ftl_read_n > FTL_N / 2 ? g_ftl_pres_n - FTL_N / 2 : g_ftl_read_n + 1, g_ftl_pres_n);
        g_ftl_last_sum = pe;
        g_ftl_read_n = g_ftl_pres_n - 1;
    }
    pthread_mutex_unlock(&g_ftl_m);
}


static void irq_now(u64 id) {
    atomic_fetch_add(&g_eops, 1);
    d1_eq_trigger(id, FILTER_GRAPHICS, id, 0);
}

// Interrupts are raised in order by one thread, each once the GPU has finished the work before it
// (value tv of the renderer's timeline; 0 = nothing to wait for). The GPU thread doesn't wait:
// it records the next frame while the GPU runs this one, as the console's command processor does.
u64 d1_render_flush_async(void);
void d1_render_wait_done(u64 v);
#define IRQQ 256
static struct { u64 tv, id; } g_iq[IRQQ];
static u32 g_iqh, g_iqt;
static pthread_mutex_t g_iqm = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_iqc = PTHREAD_COND_INITIALIZER, g_iqspace = PTHREAD_COND_INITIALIZER;
static int g_iq_started;
static void* irq_thread(void* a) {
    (void)a;
    pthread_setname_np(pthread_self(), "d1 GPU irq");
    for (;;) {
        pthread_mutex_lock(&g_iqm);
        while (g_iqh == g_iqt) pthread_cond_wait(&g_iqc, &g_iqm);
        u64 tv = g_iq[g_iqh % IRQQ].tv, id = g_iq[g_iqh % IRQQ].id;
        pthread_mutex_unlock(&g_iqm);
        if (tv) { d1_render_wait_done(tv); ftl_gpu_done(tv); }
        irq_now(id);
        pthread_mutex_lock(&g_iqm);
        g_iqh++;
        pthread_cond_broadcast(&g_iqspace);
        pthread_mutex_unlock(&g_iqm);
    }
    return NULL;
}
static void irq_after(u64 tv, u64 id) {
    d1_split_signal();
    pthread_mutex_lock(&g_iqm);
    if (!tv && g_iqh == g_iqt) { pthread_mutex_unlock(&g_iqm); irq_now(id); return; }
    if (!g_iq_started) {
        pthread_t t;
        if (pthread_create(&t, NULL, irq_thread, NULL)) {
            pthread_mutex_unlock(&g_iqm);
            if (tv) d1_render_wait_done(tv);
            irq_now(id);
            return;
        }
        pthread_detach(t);
        g_iq_started = 1;
    }
    while (g_iqt - g_iqh >= IRQQ) pthread_cond_wait(&g_iqspace, &g_iqm);
    g_iq[g_iqt % IRQQ].tv = tv;
    g_iq[g_iqt % IRQQ].id = id;
    g_iqt++;
    pthread_cond_signal(&g_iqc);
    pthread_mutex_unlock(&g_iqm);
}
static void irq(u64 id) { irq_after(0, id); }

static u32 g_frame_subs;
static atomic_ulong g_cp_ns;
static atomic_ulong g_subs_hist[16];
static void write_mem(u64 addr, u64 value, int bytes) {
    if (!d1_mem_valid(addr, bytes)) {
        static atomic_int warned;
        if (atomic_fetch_add(&warned, 1) < 8) d1_log("[gpu] skipped a write to unmapped 0x%lx", addr);
        return;
    }
    d1_geo_drop(addr, bytes);
    d1_split_signal();
    if (bytes == 4) __atomic_store_n((u32*)addr, (u32)value, __ATOMIC_RELEASE);
    else __atomic_store_n((u64*)addr, value, __ATOMIC_RELEASE);
}

// A label write plus an interrupt, both after the work recorded so far. The label goes into the
// GPU batch (so it lands right after the draws), the batch is submitted without waiting, and the
// interrupt follows once the GPU is done. D1_SYNC_IRQ=1: the GPU thread waits instead, as before.
static void signal_after_gpu(u64 addr, u64 v, int n, u64 irq_id) {
    int taken = n && d1_mem_valid(addr, n) && d1_render_label_write(addr, &v, n);
    u64 tv = d1_render_flush_async();
    if (!tv) {  // the waiting way
        d1_render_flush_why(1);
        if (n && !taken) write_mem(addr, v, n);
        irq(irq_id);
        return;
    }
    if (n && !taken) {  // couldn't go into the batch: wait here, so the write stays in order
        d1_render_wait_done(tv);
        write_mem(addr, v, n);
        tv = 0;
    }
    irq_after(tv, irq_id);
}

// data_sel: 0 none, 1 32-bit, 2 64-bit, 3 GPU clock, 4 perf counter
// End-of-pipe / end-of-shader events. With an interrupt the CPU side reacts right away, so the
// draws before it must have run: run the batch, then write. Without one, the label write is put in
// the GPU queue behind those draws, as on hardware, and nothing has to wait.
static void signal_fence(u64 addr, u32 data_sel, u32 int_sel, u64 data, u64 irq_id) {
    u64 v = 0; int n = 0;
    switch (data_sel) {
    case 1: v = (u32)data; n = 4; break;
    case 2: v = data; n = 8; break;
    case 3: case 4: v = gpu_clock(); n = 8; break;
    default: break;
    }
    if (int_sel) {
        signal_after_gpu(addr, v, n, irq_id);
        return;
    }
    if (n && !(d1_mem_valid(addr, n) && d1_render_label_write(addr, &v, n))) write_mem(addr, v, n);
}
typedef struct { u64 addr, data, irq_id; u32 data_sel, int_sel; } Fence;
static void fence(u64 addr, u32 data_sel, u32 int_sel, u64 data, u64 irq_id) {
    if (!d1_split) { signal_fence(addr, data_sel, int_sel, data, irq_id); return; }
    *(Fence*)dq_put(d1_split, DM_FENCE, sizeof(Fence)) = (Fence){addr, data, irq_id, data_sel, int_sel};
    if (int_sel) dq_send(d1_split);
}

#define OP_NOP 0x10
#define OP_IB_CONST 0x33
#define OP_WRITE_DATA 0x37
#define OP_IB 0x3F
#define OP_EOP 0x47
#define OP_EOS 0x48
#define OP_RELEASE_MEM 0x49
#define OP_DMA_DATA 0x50
#define OP_LOAD_CONST_RAM 0x80
#define OP_WRITE_CONST_RAM 0x81
#define OP_DUMP_CONST_RAM 0x83
#define OP_INC_CE 0x84
#define OP_INC_DE 0x85
#define OP_WAIT_ON_CE 0x86
#define OP_WAIT_ON_DE_DIFF 0x88

// The constant engine's on-chip RAM. The game writes part of it per draw and dumps ranges to
// memory as descriptor tables, relying on the rest carrying over, so it persists across frames.
#define CE_RAM_BYTES 0xC000
static u8 g_ce_ram[CE_RAM_BYTES];

// The graphics register file, as the command stream sets it (the renderer reads it at draws).
static u32 g_ctx[0x400], g_sh[0x400], g_uc[0x1000];
// Power-on state the system sets before the game runs (Gnm's default hardware state): colour
// output on (CB_COLOR_CONTROL normal, copy ROP), viewport transform on, full-size scissors.
static void default_state(void) {
    static int done;
    if (done++) return;
    g_ctx[0x202] = 0x00cc0010;  // CB_COLOR_CONTROL
    g_ctx[0x206] = 0x0000043f;  // PA_CL_VTE_CNTL
    g_ctx[0x081] = 0x80000000;  // PA_SC_WINDOW_SCISSOR_TL (window offset disable)
    g_ctx[0x082] = 0x40004000;  // PA_SC_WINDOW_SCISSOR_BR
    g_ctx[0x00D] = 0x40004000;  // PA_SC_SCREEN_SCISSOR_BR
    g_ctx[0x091] = 0x40004000;  // PA_SC_GENERIC_SCISSOR_BR
    g_ctx[0x08F] = 0xffffffff;  // CB_SHADER_MASK
}
static u64 g_index_base;
static u32 g_index_size = 2, g_instances = 1;
static void set_regs(u32* file, u32 nfile, u32 base, const u32* b, u32 count) {
    u32 off = b[0] & 0xffff;
    for (u32 i = 0; i < count; i++) // count = body dwords - 1 = register values
        if (off + i < nfile) file[off + i] = b[1 + i];
    (void)base;
}

static void set_ctx(const u32* b, u32 count) {
    set_regs(g_ctx, 0x400, 0xA000, b, count);
    u32 off = b[0] & 0xffff;
    if (!d1_split || off >= 0x400) return;
    if (count > 0x400 - off) count = 0x400 - off;
    u32* m = dq_put(d1_split, DM_CTX, 8 + count * 4);
    m[0] = off; m[1] = count;
    memcpy(m + 2, b + 1, count * 4);
}

// DMA_DATA to memory
static void dma_data(const u32* b) {
    u32 src_sel = (b[0] >> 29) & 3;
    u64 src = b[1] | ((u64)b[2] << 32), dst = b[3] | ((u64)b[4] << 32);
    u32 nbytes = b[5] & 0x1fffff;
    if (nbytes && d1_mem_valid(dst, nbytes)) {
        // into the batch as a GPU copy, in order with the draws (no stop)
        if (src_sel == 2 && d1_render_dma(dst, 0, nbytes, 1, b[1])) return;
        if ((src_sel == 0 || src_sel == 3) && d1_mem_valid(src, nbytes) && d1_render_dma(dst, src, nbytes, 0, 0)) return;
    }
    d1_render_flush_why(3);  // copies may read what draws wrote
    if (src_sel == 2 && d1_mem_valid(dst, nbytes)) { // fill with a constant dword
        for (u32 k = 0; k + 4 <= nbytes; k += 4) *(u32*)(dst + k) = b[1];
    } else if ((src_sel == 0 || src_sel == 3) && d1_mem_valid(dst, nbytes) && d1_mem_valid(src, nbytes)) {
        memmove((void*)dst, (void*)src, nbytes);
    }
}

// One packet's side effects. Returns the number of dwords consumed by a nested indirect buffer
// to enter (via *ib, *ib_n), or 0.
static void exec_packet(u32 op, u32 count, const u32* b, u64 irq_id, const u32** ib, u64* ib_n) {
    default_state();
    u64 ce0 = op == OP_WRITE_CONST_RAM || op == OP_DUMP_CONST_RAM || op == OP_LOAD_CONST_RAM ? d1_prof_now() : 0;
    switch (op) {  // SURFACE_SYNC, EVENT_WRITE(_EOP, _EOS), RELEASE_MEM, ACQUIRE_MEM, WAIT_REG_MEM, PFP_SYNC_ME
    case 0x43: case 0x46: case OP_EOP: case OP_EOS: case 0x49: case 0x58: case 0x3C: case 0x42:
        if (d1_split) dq_put(d1_split, DM_SYNC, 0);
        else d1_draw_note_sync();
    }
    switch (op) {
    case OP_EOP: {
        u64 addr = b[1] | ((u64)(b[2] & 0xffff) << 32);
        fence(addr, (b[2] >> 29) & 7, (b[2] >> 24) & 3, b[3] | ((u64)b[4] << 32), irq_id);
        break;
    }
    case OP_RELEASE_MEM: {
        u64 addr = b[2] | ((u64)b[3] << 32);
        fence(addr, (b[1] >> 29) & 7, (b[1] >> 24) & 7, b[4] | ((u64)b[5] << 32), irq_id);
        break;
    }
    case OP_EOS: {
        u64 addr = b[1] | ((u64)(b[2] & 0xffff) << 32);
        if (((b[2] >> 29) & 7) == 2) fence(addr, 1, 0, b[3], irq_id); // SignalFence
        break;
    }
    case OP_WRITE_DATA: {
        u32 dst_sel = (b[0] >> 8) & 0xf;
        u64 addr = b[1] | ((u64)b[2] << 32);
        u32 n = count >= 2 ? count - 2 : 0;
        if ((dst_sel == 5 || dst_sel == 2) && d1_mem_valid(addr, n * 4ull) && !d1_render_cp_write(addr, b + 3, n * 4ull))
            memcpy((void*)addr, b + 3, n * 4ull);
        break;
    }
    case OP_DMA_DATA: {
        u32 dst_sel = (b[0] >> 20) & 3;
        if (dst_sel != 0 && dst_sel != 3) break;
        if (d1_split && d1_split_dma(b[3] | ((u64)b[4] << 32), ((b[0] >> 29) & 3) == 2 ? 0 : b[1] | ((u64)b[2] << 32), b[5] & 0x1fffff))
            memcpy(dq_put(d1_split, DM_DMA, 24), b, 24);
        else dma_data(b);
        break;
    }
    case OP_WRITE_CONST_RAM: {
        u32 off = b[0] & 0xffff, n = count; // count = body dwords - 1 = data dwords
        if (off + n * 4ull <= CE_RAM_BYTES) memcpy(g_ce_ram + off, b + 1, n * 4ull);
        break;
    }
    case OP_DUMP_CONST_RAM: {
        u32 off = b[0] & 0xffff, n = b[1] & 0x7fff;
        u64 addr = b[2] | ((u64)b[3] << 32);
        if (off + n * 4ull <= CE_RAM_BYTES && d1_mem_valid(addr, n * 4ull)) {
            if (d1_render_dma_overlap(addr, n * 4ull)) d1_render_flush_why(3);  // a GPU copy would land on top later
            if (d1_render_ce_dump(addr, g_ce_ram + off, n * 4ull) || !d1_render_cp_write(addr, g_ce_ram + off, n * 4ull))
                memcpy((void*)addr, g_ce_ram + off, n * 4ull);
            if (d1_split) memcpy(dq_put(d1_split, DM_DROP, 16), (u64[2]){addr, n * 4ull}, 16);
        }
        break;
    }
    case OP_LOAD_CONST_RAM: {
        u64 addr = b[0] | ((u64)b[1] << 32);
        u32 n = b[2] & 0x7fff, off = b[3] & 0xffff;
        if (off + n * 4ull <= CE_RAM_BYTES && d1_mem_valid(addr, n * 4ull)) d1_render_dma_read(addr, g_ce_ram + off, n * 4ull);
        break;
    }
    case 0x69: set_ctx(b, count); break;                          // SET_CONTEXT_REG
    case 0x76: set_regs(g_sh, 0x400, 0x2C00, b, count); break;    // SET_SH_REG
    case 0x79: set_regs(g_uc, 0x1000, 0xC000, b, count); break;   // SET_UCONFIG_REG
    case 0x26: g_index_base = b[0] | ((u64)(b[1] & 0xffff) << 32); break;  // INDEX_BASE
    case 0x2A: g_index_size = (b[0] & 3) == 1 ? 4 : 2; break;                 // INDEX_TYPE
    case 0x2F: g_instances = b[0] ? b[0] : 1; break;                          // NUM_INSTANCES
    case 0x27: case 0x2D: case 0x35: {                                       // draws
        DrawInfo di = {.op = op, .index_size = g_index_size, .instances = g_instances};
        if (op == 0x2D) di.count = b[0];
        else if (op == 0x27) { di.index_addr = b[1] | ((u64)(b[2] & 0xffff) << 32); di.count = b[3]; }
        else { di.index_addr = g_index_base + (u64)b[1] * g_index_size; di.count = b[2]; }
        if (di.index_addr && !d1_mem_valid(di.index_addr, (u64)di.count * di.index_size)) di.index_addr = 0, di.count = 0;
        if (di.count) d1_render_draw(g_ctx, g_sh, g_uc, &di);
        break;
    }
    case 0x15: d1_render_dispatch(g_sh, b[0], b[1], b[2], 0); break;  // DISPATCH_DIRECT
    case 0x16: d1_render_dispatch(g_sh, 0, 0, 0, 1); break;           // DISPATCH_INDIRECT
    case OP_IB:
    case OP_IB_CONST:
        *ib = (const u32*)(b[0] | ((u64)(b[1] & 0xffff) << 32));
        *ib_n = b[2] & 0xfffff;
        break;
    default:
        if (op != OP_NOP && op < 256 && !g_gpu_log_once[op] && g_verbose >= 2) {
            g_gpu_log_once[op] = 1;
            d1_log("[gpu] first packet 0x%02x (ignored by the null GPU)", op);
        }
        break;
    }
    if (ce0) d1_prof_ce_ns += d1_prof_now() - ce0;
}

// A command stream being executed: a small stack for indirect buffers.
typedef struct {
    struct { const u32* cb; u64 n, i; } f[5];
    int depth, kind;
    u64 irq_id;
} Stream;

static void stream_init(Stream* s, const u32* cb, u64 n, int kind, u64 irq_id) {
    s->depth = 0; s->kind = kind; s->irq_id = irq_id;
    s->f[0].cb = cb; s->f[0].n = (cb && d1_mem_valid((u64)cb, n * 4)) ? n : 0; s->f[0].i = 0;
    if (cb && n && !s->f[0].n) {
        static int told;
        if (told < 5) { told++; d1_log("[gpu] a command buffer of %lu words at 0x%lx is not all in mapped memory: its draws are left out", n, (u64)cb); }
    }
    if (s->f[0].n) d1_draw_note_stream((u64)cb, n * 4);
    if (s->f[0].n && d1_capture_active()) d1_capture_begin_stream(cb, n, kind, 0);
}

// Counters that keep the draw engine (DE) and constant engine (CE) in step.
typedef struct { u64 ce, de; int ce_done; } Sync;

enum { RUN_DONE, RUN_BLOCKED, RUN_YIELD };

// Execute packets until the stream ends or must wait for the other engine.
static int stream_run(Stream* s, Sync* y) {
    while (s->depth >= 0) {
        typeof(s->f[0])* f = &s->f[s->depth];
        if (f->i >= f->n) { s->depth--; continue; }
        u32 h = f->cb[f->i];
        u32 type = h >> 30;
        if (type == 2) { f->i++; continue; }
        u32 count = (h >> 16) & 0x3fff;
        u64 len = (u64)count + 2;
        if (type != 3) { f->i += len; continue; }
        if (f->i + len > f->n) { f->i = f->n; continue; }
        const u32* b = f->cb + f->i + 1;
        u32 op = (h >> 8) & 0xff;
        if (y) {
            if (op == OP_WAIT_ON_CE && !y->ce_done && y->ce <= y->de) return RUN_BLOCKED;
            if (op == OP_WAIT_ON_DE_DIFF && y->ce - y->de >= (b[0] ? b[0] : 1)) return RUN_BLOCKED;
            if (op == OP_INC_CE) y->ce++;
            if (op == OP_INC_DE) y->de++;
        }
        f->i += len;
        const u32* ib = NULL; u64 ib_n = 0;
        exec_packet(op, count, b, s->irq_id, &ib, &ib_n);
        if (d1_capture_active()) d1_capture_packet(s->kind, op, b, count + 1);
        // The CE runs at most one draw ahead of the DE: a valid hardware schedule, and the one in
        // which a table it dumps is never overwritten before the draw that reads it.
        if (y && op == OP_INC_CE && s->kind == CAP_CCB && y->ce > y->de) return RUN_YIELD;
        if (ib && s->depth < 4 && d1_mem_valid((u64)ib, ib_n * 4)) {
            s->depth++;
            s->f[s->depth].cb = ib; s->f[s->depth].n = ib_n; s->f[s->depth].i = 0;
            d1_draw_note_stream((u64)ib, ib_n * 4);
            if (d1_capture_active()) d1_capture_begin_stream(ib, ib_n, s->kind, s->depth);
        }
    }
    return RUN_DONE;
}

// A graphics submission: the DE stream with its optional CE stream, interleaved by counters.
static void process_pair(const u32* dcb, u64 dn, const u32* ccb, u64 cn) {
    Stream de, ce;
    Sync y = {0, 0, 0};
    stream_init(&ce, ccb, cn, CAP_CCB, 0x40);
    stream_init(&de, dcb, dn, CAP_DCB, 0x40);
    if (!ce.f[0].n) y.ce_done = 1;
    for (int guard = 0; guard < 1 << 22; guard++) {
        int c = y.ce_done ? RUN_DONE : stream_run(&ce, &y);
        if (c == RUN_DONE) y.ce_done = 1;
        int d = stream_run(&de, &y);
        if (d == RUN_DONE) {
            if (!y.ce_done) stream_run(&ce, NULL); // let the CE finish its side effects
            return;
        }
        if (c == RUN_BLOCKED && d == RUN_BLOCKED) { // both truly waiting on each other
            static atomic_int warned;
            if (atomic_fetch_add(&warned, 1) < 4) d1_log("[gpu] DE and CE both waiting (ce %lu de %lu); releasing", y.ce, y.de);
            stream_run(&ce, NULL);
            y.ce_done = 1;
        }
    }
}

// A stream with no partner engine (compute rings, single command buffers).
static void process(const u32* cb, u64 ndw, int depth, u64 irq_id) {
    Stream s;
    stream_init(&s, cb, ndw, irq_id == 0x40 ? CAP_DCB : CAP_COMPUTE, irq_id);
    stream_run(&s, NULL);
}

// Fill a reserved command-buffer region with one NOP packet so the stream stays parseable.
static void write_nop(u32* cmd, u32 size) {
    if (!cmd || !size) return;
    if (size == 1) { cmd[0] = 0x80000000u; return; } // type-2 filler
    cmd[0] = 0xC0000000u | ((size - 2) << 16) | (OP_NOP << 8);
    memset(cmd + 1, 0, (size - 1) * 4ull);
}

// ==========================================================================================
// video out
#define NUM_LABELS 16
typedef struct {
    u64 count, process_time, tsc;
    s64 flip_arg;
    u64 submit_tsc, reserved0;
    s32 gc_queue_num, flip_pending_num, current_buffer;
    u32 reserved1;
} FlipStatus;

static struct {
    pthread_mutex_t m;
    pthread_cond_t cv;
    u64 labels[NUM_LABELS];
    FlipStatus st;
    int prev;
    // pending flips, completed at vblank
    struct { int idx; s64 arg; u64 tv, ftl; } q[32];  // tv: GPU batch value that finishes the frame; ftl: the timeline frame
    int qh, qt;
    int open;
    // registered display buffers
    u64 buf[NUM_LABELS];
    u32 w, h, pitch, fmt, tmode;
} vo = {.m = PTHREAD_MUTEX_INITIALIZER, .cv = PTHREAD_COND_INITIALIZER, .prev = -1};

static void* vblank_thread(void* a) {
    pthread_setname_np(pthread_self(), "d1:vblank");
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    // D1_FLIP_IMMEDIATE (default): each flip is presented as it arrives, so the game's own
    // cadence paces the screen (a 60.00 Hz timer against the game's 59.94 dropped a frame every
    // ~17 s, and it capped any rate at 60). Otherwise one flip per 60 Hz tick, as before.
    int immediate = d1_flip_immediate();
    for (;;) {
        if (immediate) {
            pthread_mutex_lock(&vo.m);
            while (vo.qh == vo.qt) {
                struct timespec to;
                clock_gettime(CLOCK_REALTIME, &to);
                to.tv_nsec += 100000000;
                if (to.tv_nsec >= 1000000000) { to.tv_nsec -= 1000000000; to.tv_sec++; }
                pthread_cond_timedwait(&vo.cv, &vo.m, &to);
            }
        } else {
            next.tv_nsec += 16666667;
            if (next.tv_nsec >= 1000000000) { next.tv_nsec -= 1000000000; next.tv_sec++; }
            clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
            pthread_mutex_lock(&vo.m);
            if (vo.qh == vo.qt) { pthread_mutex_unlock(&vo.m); continue; }
        }
        int idx = vo.q[vo.qh].idx;
        s64 arg = vo.q[vo.qh].arg;
        u64 tv = vo.q[vo.qh].tv;
        u64 ftl_n = vo.q[vo.qh].ftl;
        vo.qh = (vo.qh + 1) % 32;
        u64 shown = idx >= 0 && idx < NUM_LABELS ? vo.buf[idx] : 0;
        u32 w = vo.w, h = vo.h, pitch = vo.pitch;
        pthread_mutex_unlock(&vo.m);
        // the present goes into the GPU queue behind the frame's work, so it needn't wait
        if (d1_vk_ready()) {
            u64 ftl0 = d1_ftl_now();
            d1_vk_present(shown, w, h, pitch);
            ftl_present(ftl0, ftl_n);
        }
        // On the PS4 a flip completes after the GPU has finished the frame, and the game takes
        // the flip as leave to reuse that frame's memory (constants, dynamic buffers). Telling it
        // before our GPU is done let it overwrite data the frame was still being drawn with:
        // single wrong frames (dark, smeared sky, stray triangles). So wait for the frame first.
        // The wait is for the frame D1_FLIP_AHEAD flips back (default 1): the game may build one
        // frame while the GPU draws the one before, as on the PS4 (where the GPU keeps a frame
        // queued), instead of the GPU going idle while the game starts each frame.
        {
            static u64 hist[8];
            static unsigned nh;
            int ahead = d1_flip_ahead_cfg();
            hist[nh++ & 7] = tv;
            u64 wv = nh > (unsigned)ahead ? hist[(nh - 1 - ahead) & 7] : 0;
            if (wv) { u64 t0 = now_mono(); d1_render_wait_done(wv); atomic_fetch_add(&g_flip_wait_ns, now_mono() - t0); }
        }
        pthread_mutex_lock(&vo.m);
        vo.st.count++;
        vo.st.process_time = 0;
        vo.st.tsc = __rdtsc();
        vo.st.flip_arg = arg;
        vo.st.current_buffer = idx;
        if (vo.st.gc_queue_num > 0) vo.st.gc_queue_num--;
        if (vo.st.flip_pending_num > 0) vo.st.flip_pending_num--;
        if (vo.prev >= 0 && vo.prev < NUM_LABELS && vo.prev != idx) vo.labels[vo.prev] = 0;
        vo.prev = idx;
        pthread_mutex_unlock(&vo.m);
        atomic_fetch_add(&g_flips, 1);
        d1_eq_trigger(6 /*flip*/, FILTER_VIDEO_OUT, 6 | ((u64)arg << 16), 1);
    }
    return NULL;
}


int d1_video_display_index(u64 addr) {
    if (!addr) return -1;
    for (int i = 0; i < NUM_LABELS; i++)
        if (vo.buf[i] == addr) return i;
    return -1;
}

static void queue_flip(int idx, s64 arg) {
    d1_split_signal();
    // submit what is left of the frame; the vblank thread completes the flip once it has run
    // (D1_FLIP_EARLY=1: complete it at once, as before)
    static int early = -1;
    if (early < 0) { const char* e = getenv("D1_FLIP_EARLY"); early = e && *e == '1'; }
    u64 tv = early ? 0 : d1_render_flush_async();
    pthread_mutex_lock(&vo.m);
    if (idx >= 0 && idx < NUM_LABELS) vo.labels[idx] = 1; // buffer is in use until replaced
    vo.st.flip_pending_num++;
    vo.st.gc_queue_num++;
    vo.st.submit_tsc = __rdtsc();
    int nt = (vo.qt + 1) % 32;
    if (nt != vo.qh) { vo.q[vo.qt].idx = idx; vo.q[vo.qt].arg = arg; vo.q[vo.qt].tv = tv; vo.q[vo.qt].ftl = g_ftl_rec_n; vo.qt = nt; }
    pthread_cond_signal(&vo.cv);
    pthread_mutex_unlock(&vo.m);
}

HLE(libSceVideoOut)
s32 sceVideoOutOpen(s32 user, s32 bus, s32 index, const void* param) {
    pthread_mutex_lock(&vo.m);
    int first = !vo.open;
    vo.open = 1;
    vo.st.flip_arg = -1;
    vo.st.current_buffer = -1;
    pthread_mutex_unlock(&vo.m);
    if (first) {
        pthread_t t;
        pthread_create(&t, NULL, vblank_thread, NULL);
        pthread_detach(t);
    }
    d1_log("[video] sceVideoOutOpen(bus %d) -> handle 1 (flips %s)", bus, d1_flip_immediate() ? "presented as they arrive" : "at 60 Hz");
    return 1;
}
HLE(libSceVideoOut)
s32 sceVideoOutClose(s32 h) { return 0; }
HLE(libSceVideoOut)
s32 sceVideoOutSetFlipRate(s32 h, s32 rate) { TRACE(); return 0; }
HLE(libSceVideoOut)
s32 sceVideoOutRegisterBuffers(s32 h, s32 start, void* const* addrs, s32 n, const void* attr) {
    pthread_mutex_lock(&vo.m);
    for (int i = 0; i < n && start + i < NUM_LABELS; i++) vo.labels[start + i] = 0;
    pthread_mutex_unlock(&vo.m);
    d1_log("[video] %d display buffers registered", n);
    for (int i = 0; i < n; i++) d1_log("[video]   buffer %d at 0x%010lx", start + i, (u64)addrs[i]);
    const u32* at = attr;
    pthread_mutex_lock(&vo.m);
    for (int i = 0; i < n && start + i < NUM_LABELS; i++) vo.buf[start + i] = (u64)addrs[i];
    if (at) { vo.fmt = at[0]; vo.tmode = at[1]; vo.w = at[3]; vo.h = at[4]; vo.pitch = at[5] ? at[5] : at[3]; }
    pthread_mutex_unlock(&vo.m);
    if (at) d1_log("[video]   %ux%u pitch %u, format 0x%x, %s", at[3], at[4], at[5], at[0], at[1] == 1 ? "linear" : "tiled");
    d1_capture_note_display(start, addrs, n, attr);
    return start;
}
HLE(libSceVideoOut)
s32 sceVideoOutSetBufferAttribute(void* attr, u32 fmt, u32 tmode, u32 aspect, u32 w, u32 h, u32 pitch) {
    d1_log("[video] display buffers %ux%u, format 0x%x", w, h, fmt);
    memset(attr, 0, 0x28); // SceVideoOutBufferAttribute is 40 bytes; the game keeps data right after it
    ((u32*)attr)[0] = fmt; ((u32*)attr)[1] = tmode; ((u32*)attr)[2] = aspect;
    ((u32*)attr)[3] = w; ((u32*)attr)[4] = h; ((u32*)attr)[5] = pitch;
    return 0;
}
HLE(libSceVideoOut)
s32 sceVideoOutAddFlipEvent(GEqueue* eq, s32 h, void* udata) {
    TRACE();
    return d1_eq_add(eq, 6, FILTER_VIDEO_OUT, udata, 0) ? (s32)0x80290007 : 0;
}
HLE(libSceVideoOut)
s32 sceVideoOutGetFlipStatus(s32 h, FlipStatus* st) {
    pthread_mutex_lock(&vo.m);
    *st = vo.st;
    pthread_mutex_unlock(&vo.m);
    return 0;
}
HLE(libSceVideoOut)
s32 sceVideoOutIsFlipPending(s32 h) {
    pthread_mutex_lock(&vo.m);
    int n = vo.st.flip_pending_num;
    pthread_mutex_unlock(&vo.m);
    return n;
}
// VideoOut stages a uniform RGB gamma in caller memory. Only AdjustColor changes
// scanout. Build 56578 passes the extended (16-byte) form to both calls.
static _Atomic float video_gamma = 1.0f;

float d1_video_gamma(void) {
    return atomic_load_explicit(&video_gamma, memory_order_relaxed);
}

static int valid_gamma(float g) { return g >= 0.1f && g <= 2.0f; }

HLE(libSceVideoOut, sceVideoOutColorSettingsSetGamma_)
s32 vo_set_gamma(void* settings, float g, u32 size) {
    if (!settings || (size != 12 && size != 16) || !valid_gamma(g)) return (s32)0x80290001;
    float rgb[4] = {g, g, g, 0};
    memcpy(settings, rgb, size);
    return 0;
}

HLE(libSceVideoOut, sceVideoOutAdjustColor_)
s32 vo_adjust_color(s32 handle, const void* settings, u32 size) {
    if (handle != 1) return (s32)0x8029000b;
    if (!settings || (size != 12 && size != 16)) return (s32)0x80290001;
    float rgb[3];
    memcpy(rgb, settings, sizeof rgb);
    if (!valid_gamma(rgb[0]) || rgb[1] != rgb[0] || rgb[2] != rgb[0]) return (s32)0x80290001;
    if (atomic_exchange_explicit(&video_gamma, rgb[0], memory_order_relaxed) != rgb[0])
        d1_log("[video] display gamma %.4f", rgb[0]);
    return 0;
}

// ==========================================================================================
// GNM: submission
static void do_flip_marker(u32* cmd, u32 ndw) {
    // The game reserves the last 64 dwords for a "prepare flip" NOP the driver would patch.
    if (ndw < 64) return;
    u32* p = cmd + ndw - 64;
    if (p[0] != 0xC03E1000u) return;
    u32 kind = p[1];
    u64 addr = (p[2] & ~3u) | ((u64)p[3] << 32);
    int lab = kind == 0x68750778u || kind == 0x68750781u, in = kind == 0x68750780u || kind == 0x68750781u;
    if (in) signal_after_gpu(addr, p[4], lab ? 4 : 0, 0x40);  // label (if any) and interrupt after the frame
    else if (lab) write_mem(addr, p[4], 4);
}

// ------------------------------------------------------------------------------------------
// The GPU thread. As on the console, submitting only queues the work: the game's thread returns
// at once, and one thread executes everything in submission order (graphics, flips, compute
// rings). It hands the recorded work to Vulkan when its queue runs dry, so a burst of
// submissions becomes one Vulkan submit. Labels and interrupts are signalled from here, in order.
enum { W_GFX, W_FLIP, W_RFLIP, W_RING };
typedef struct {
    int kind;
    const u32* dcb; u64 dn;   // W_GFX: one DE/CE pair; W_RFLIP: the flip command; W_RING: range
    const u32* ccb; u64 cn;
    int idx; s64 arg;         // flips
    u32* marker; u32 mn;      // flips: the command buffer whose tail holds the flip marker
    int q; u32 next;          // W_RING
    u64 seq;  // its number among all submissions queued, from 1
} Work;
#define WQ 4096
static Work g_wq[WQ];
static u32 g_wh, g_wt;  // head (next to run), tail (next free)
static pthread_mutex_t g_wm = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_wc = PTHREAD_COND_INITIALIZER, g_wspace = PTHREAD_COND_INITIALIZER;
static int g_wstarted, g_wsync;
static void ring_run(int q, u32 next);

static atomic_ullong g_work_running;
u64 d1_gpu_work_current(void) { return atomic_load_explicit(&g_work_running, memory_order_relaxed); }
static void flip_marker(const Work* w) {
    if (w->kind == W_RFLIP) { if (w->dcb) do_flip_marker((u32*)w->dcb, 0x40); }
    else if (w->marker) do_flip_marker(w->marker, w->mn);
}

#ifdef _WIN32
void d1w_own_core(void);  // win32.c
void d1w_prof_start(void);
#endif
// On the thread that records the draws from now on: it gets the core of its own, and the profiler looks at it.
static void recorder_setup(void) {
#ifdef _WIN32
    d1w_prof_start();
    d1w_own_core();
#endif
}
// The split's second thread: what the GPU thread found in the command streams, in order.
static DrawQ g_dq;
static u32 g_rctx[0x400];  // its own copy of g_ctx
static void recorder_run(u32 kind, void* body) {
    switch (kind) {
    case DM_DRAW: d1_draw_run(g_rctx, body); break;
    case DM_CTX: { const u32* m = body; memcpy(g_rctx + m[0], m + 2, m[1] * 4); break; }
    case DM_SYNC: d1_draw_note_sync(); break;
    case DM_CORE: recorder_setup(); break;
    case DM_DROP: d1_geo_drop(((u64*)body)[0], ((u64*)body)[1]); break;
    case DM_FENCE: { const Fence* f = body; signal_fence(f->addr, f->data_sel, f->int_sel, f->data, f->irq_id); break; }
    case DM_DMA: dma_data(body); break;
    case DM_FLUSH: d1_render_flush_why(*(int*)body); break;
    case DM_REGION: d1_draw_region(*(u32*)body); break;
    case DM_WORK: atomic_store_explicit(&g_work_running, *(u64*)body, memory_order_relaxed); break;
    case DM_FLIP: { const Work* w = body; flip_marker(w); queue_flip(w->idx, w->arg); break; }
    case DM_RECORDED: {
        static u64 t0, idle0;
        u64 t = d1_ftl_now(), idle = g_dq.idle_ns;
        ftl_recorded(t0 && t - t0 > idle - idle0 ? t - t0 - (idle - idle0) : 1);
        t0 = t; idle0 = idle;
        break;
    }
    }
}
// Whether the next submission is handled by both threads: unless D1_DRAW_SPLIT=0, and D1_DRAW_SPLIT_AB=1 turns it on and
// off every 20 s to compare. Not while a frame is captured.
static void split_mode(void) {
    static int asked = -1, on = 1;
    static u64 t0, f0;
    if (asked < 0) {
        const char *e = getenv("D1_DRAW_SPLIT"), *ab = getenv("D1_DRAW_SPLIT_AB");
        g_split_ab = ab && *ab == '1';
        asked = g_split_ab || !e || strcmp(e, "0");
    }
    if (!asked) return;
    if (g_split_ab && t0 && now_mono() - t0 >= 20000000000ull) on = !d1_split;
    int want = on && !d1_capture_active();
    if (want == (d1_split != NULL)) return;
    if (want && !g_dq.buf && dq_start(&g_dq, 4u << 20, recorder_run)) {
        asked = 0;
        d1_log("[split] off: no memory or no thread for it");
        return;
    }
    if (!d1_draw_split(want ? &g_dq : NULL)) return;  // nothing to draw with yet
    default_state();
    memcpy(g_rctx, g_ctx, sizeof g_rctx);
    u64 t = now_mono(), f = atomic_load(&g_flips);
    if (want) dq_put(&g_dq, DM_CORE, 0);
    else recorder_setup();
    if (t0) d1_log("[split] %s now; the last %.1f s with it %s: %.1f fps", want ? "on" : "off", (t - t0) / 1e9, want ? "off" : "on", (f - f0) * 1e9 / (t - t0));
    else d1_log("[split] on: one thread reads the command streams, a second one records the draws");
    t0 = t; f0 = f;
}

static void work_run(const Work* w) {
    if (!g_wsync) split_mode();
    if (d1_split) *(u64*)dq_put(d1_split, DM_WORK, 8) = w->seq;
    else atomic_store_explicit(&g_work_running, w->seq, memory_order_relaxed);
    switch (w->kind) {
    case W_GFX: {
        struct timespec a, b;
        clock_gettime(CLOCK_MONOTONIC, &a);
        process_pair(w->dcb, w->dn, w->ccb, w->cn);
        clock_gettime(CLOCK_MONOTONIC, &b);
        atomic_fetch_add(&g_cp_ns, (u64)((b.tv_sec - a.tv_sec) * 1000000000ll + (b.tv_nsec - a.tv_nsec)));
        g_frame_subs++;
        break;
    }
    case W_FLIP: case W_RFLIP:
        atomic_fetch_add(&g_subs_hist[g_frame_subs < 15 ? g_frame_subs : 15], 1);
        g_frame_subs = 0;
        if (w->kind == W_RFLIP && w->dcb) process((u32*)w->dcb, w->dn, 0, 0x40);
        if (!d1_split) flip_marker(w);
        d1_capture_frame_boundary(w->idx);
        d1_render_frame();
        if (d1_split) *(Work*)dq_put(d1_split, DM_FLIP, sizeof *w) = *w;
        else queue_flip(w->idx, w->arg);
        break;
    case W_RING: ring_run(w->q, w->next); break;
    }
}

static struct timespec g_cp_t0;
void d1_gpu_frame_stats(void) {
    if (g_dq.buf) {
        static u64 was[DRAIN_N], waits;
        u64 d[DRAIN_N];
        for (int i = 0; i < DRAIN_N; i++) { d[i] = d1_split_drains[i] - was[i]; was[i] += d[i]; }
        d1_log("[split] %s; the reader waited for the recorder: %lu for memory writes, %lu image copies, %lu DMA copies, %lu room, %lu these statistics, %lu turned on or off; %lu times the queue was full",
               d1_split ? "on" : "off", d[DRAIN_WRITE], d[DRAIN_COPY], d[DRAIN_DMA], d[DRAIN_ROOM], d[DRAIN_STATS], d[DRAIN_SWITCH], g_dq.waits - waits);
        waits = g_dq.waits;
    }
    struct timespec now; clock_gettime(CLOCK_MONOTONIC, &now);
    if (g_cp_t0.tv_sec) {
        double span = (now.tv_sec - g_cp_t0.tv_sec) + (now.tv_nsec - g_cp_t0.tv_nsec) / 1e9;
        if (span > 0) d1_log("[gpu] running the game's command buffers: %.0f%% of the time (draw recording %s)", atomic_exchange(&g_cp_ns, 0) / 1e9 / span * 100, d1_split ? "not included" : "included");
    }
    g_cp_t0 = now;
    char b[256]; int o = 0;
    for (int i = 0; i < 16; i++) {
        unsigned long n = atomic_exchange(&g_subs_hist[i], 0);
        if (n && o < 200) o += snprintf(b + o, sizeof b - o, " %d:%lu", i, n);
    }
    if (o) d1_log("[gpu] frames by command buffers submitted (count:frames):%s", b);
    {
        static u64 last_f;
        u64 f = atomic_load(&g_flips), ns = atomic_exchange(&g_flip_wait_ns, 0);
        if (f > last_f) d1_log("[gpu] flips held for the GPU (to at most %d frame ahead): %.2f ms each on average", d1_flip_ahead_cfg(), ns / 1e6 / (double)(f - last_f));
        last_f = f;
    }
}
static void* gpu_thread(void* arg) {
    (void)arg;
    pthread_setname_np(pthread_self(), "d1 GPU");
    recorder_setup();
    for (;;) {
        pthread_mutex_lock(&g_wm);
        u64 ti = d1_ftl_now();
        while (g_wh == g_wt) pthread_cond_wait(&g_wc, &g_wm);
        Work w = g_wq[g_wh % WQ];
        pthread_mutex_unlock(&g_wm);
        ftl_idle(ti);
        u64 tw = d1_ftl_now();
        work_run(&w);
        ftl_busy(tw);
        pthread_mutex_lock(&g_wm);
        g_wh++;
        int idle = g_wh == g_wt;
        pthread_cond_broadcast(&g_wspace);
        pthread_mutex_unlock(&g_wm);
        if (idle) {
            u64 tf = d1_ftl_now();
            if (d1_split) *(int*)dq_put(d1_split, DM_FLUSH, 4) = 2;
            else d1_render_flush_why(2);  // nothing more queued: let the GPU run what we have
            ftl_busy(tf);
        }
        int flip = w.kind == W_FLIP || w.kind == W_RFLIP;
        if (flip) {
            if (d1_split) dq_put(d1_split, DM_RECORDED, 0);
            else ftl_recorded(0);
            g_ftl_cur_n++;
        }
        if (d1_split && (idle || flip)) dq_send(d1_split);
    }
    return NULL;
}

static atomic_ullong g_work_pushed;
u64 d1_gpu_work_count(void) { return atomic_load(&g_work_pushed); }
static void work_push(const Work* from) {
    Work item = *from;
    const Work* w = &item;
    item.seq = atomic_fetch_add(&g_work_pushed, 1) + 1;  // after the game's writes for it
    if (g_wsync) { work_run(w); if (w->kind != W_RING) d1_render_flush_why(2); return; }
    pthread_mutex_lock(&g_wm);
    if (!g_wstarted) {
        g_wstarted = 1;
        d1_log("[gpu] GPU thread started: submissions are queued and executed in order");
        pthread_t t;
        if (pthread_create(&t, NULL, gpu_thread, NULL)) {
            g_wsync = 1;
            pthread_mutex_unlock(&g_wm);
            d1_log("[gpu] could not start the GPU thread; executing on the caller's thread");
            work_push(w);
            return;
        }
        pthread_detach(t);
    }
    u64 ws0 = d1_ws_now();
    while (g_wt - g_wh >= WQ) pthread_cond_wait(&g_wspace, &g_wm);
    d1_ws_add("gpu work queue full", (u64)__builtin_return_address(0), ws0);
    g_wq[g_wt % WQ] = *w;
    g_wt++;
    pthread_cond_signal(&g_wc);
    pthread_mutex_unlock(&g_wm);
}

static s32 submit(u32 count, u32** dcb, const u32* dsz, u32** ccb, const u32* csz) {
    atomic_fetch_add(&g_submits, 1);
    for (u32 i = 0; i < count; i++) {
        const u32* c = ccb && csz && csz[i] ? ccb[i] : NULL;
        Work w = {W_GFX, dcb && dsz ? dcb[i] : NULL, dcb && dsz ? dsz[i] / 4 : 0, c, c ? csz[i] / 4 : 0};
        work_push(&w);
    }
    return 0;
}

HLE(libSceGnmDriver)
s32 sceGnmSubmitCommandBuffers(u32 count, u32** dcb, const u32* dsz, u32** ccb, const u32* csz) {
    return submit(count, dcb, dsz, ccb, csz);
}
HLE(libSceGnmDriver)
s32 sceGnmSubmitAndFlipCommandBuffers(u32 count, u32** dcb, const u32* dsz, u32** ccb, const u32* csz,
                                      u32 vo_handle, u32 buf_idx, u32 flip_mode, s64 flip_arg) {
    ftl_guest_flip();
    submit(count, dcb, dsz, ccb, csz);
    Work w = {W_FLIP};
    w.idx = (int)buf_idx; w.arg = flip_arg;
    if (count && dcb && dsz) { w.marker = dcb[count - 1]; w.mn = dsz[count - 1] / 4; }
    work_push(&w);
    return 0;
}
HLE(libSceGnmDriver)
s32 sceGnmRequestFlipAndSubmitDone(u32* cmd, u32 bytes, u32 vo_handle, u32 buf_idx, u32 flip_mode, s64 flip_arg) {
    ftl_guest_flip();
    Work w = {W_RFLIP, cmd, cmd ? bytes / 4 : 0};
    w.idx = (int)buf_idx; w.arg = flip_arg;
    work_push(&w);
    return 0;
}
HLE(libSceGnmDriver)
s32 sceGnmSubmitDone(void) { return 0; }
HLE(libSceGnmDriver)
s32 sceGnmAreSubmitsAllowed(void) { return 1; }
HLE(libSceGnmDriver)
s32 sceGnmAddEqEvent(GEqueue* eq, u64 id, void* udata) {
    d1_log("[gpu] event %lu registered on a queue", id);
    return d1_eq_add(eq, id, FILTER_GRAPHICS, udata, id) ? KERR(BSD_EBADF) : 0;
}
HLE(libSceGnmDriver)
s32 sceGnmDeleteEqEvent(GEqueue* eq, u64 id) { return 0; }
HLE(libSceGnmDriver)
s32 sceGnmGetEqEventType(const u64* ev) { return (s32)ev[2]; }
HLE(libSceGnmDriver)
u64 sceGnmGetEqTimeStamp(void) { return 0; }
HLE(libSceGnmDriver)
s32 sceGnmIsUserPaEnabled(void) { return 0; }
HLE(libSceGnmDriver)
s32 sceGnmFlushGarlic(void) { return 0; }
HLE(libSceGnmDriver)
s32 sceGnmDebugHardwareStatus(u32 f) { return 0; }
HLE(libSceGnmDriver)
s32 sceGnmDriverCaptureInProgress(void) { return 0; }
HLE(libSceGnmDriver)
s32 sceGnmDriverTriggerCapture(const char* f) { return 0; }
HLE(libSceGnmDriver)
s32 sceGnmValidateCommandBuffers(void) { return 0; }
HLE(libSceGnmDriver)
u64 sceGnmGetTheTessellationFactorRingBufferBaseAddress(void) { return 0xff0000000ull; }
HLE(libSceGnmDriver)
s32 sceGnmSetGsRingSizes(u32 esgs, u32 gsvs) { return 0; }
HLE(libSceGnmDriver)
u32 sceGnmLogicalCuIndexToPhysicalCuIndex(u32 i) { return i; }
HLE(libSceGnmDriver)
u32 sceGnmLogicalCuMaskToPhysicalCuMask(u32 m) { return m; }
HLE(libSceGnmDriver)
s32 sceGnmDisableMipStatsReport(void) { return 0; }
HLE(libSceGnmDriver)
s32 sceGnmSetupMipStatsReport(void* a, u32 b, u8 c, u8 d) { return 0; }
HLE(libSceGnmDriver)
s32 sceGnmRequestMipStatsReportAndReset(void* a, u32 b) { return 0; }
HLE(libSceGnmDriver)
s32 sceRazorIsLoaded(void) { return 0; }
HLE(libSceGnmDriver)
s32 sceRazorCaptureImmediate(void) { return 0; }
HLE(libSceGnmDriver)
s32 sceRazorCaptureSinceLastFlip(void) { return 0; }
HLE(libSceGnmDriver)
s32 sceRazorCaptureCommandBuffersOnlyImmediate(void) { return 0; }
HLE(libSceGnmDriver)
s32 sceRazorCaptureCommandBuffersOnlySinceLastFlip(void) { return 0; }

// ==========================================================================================
// GNM: helpers that write PM4 packets into the game's command buffers.
// Shader/state setup writes real SET_SH_REG / SET_CONTEXT_REG packets and pads the reserved
// space with a NOP so the command stream stays parseable and matches PS4 hardware defaults.
static u32* pk_sh(u32* p, u32 reg, int n, const u32* v) {
    p[0] = 0xC0000000u | ((u32)n << 16) | (0x76u << 8);
    p[1] = reg;
    for (int i = 0; i < n; i++) p[2 + i] = v[i];
    return p + 2 + n;
}
static u32* pk_ctx(u32* p, u32 reg, int n, const u32* v) {
    p[0] = 0xC0000000u | ((u32)n << 16) | (0x69u << 8);
    p[1] = reg;
    for (int i = 0; i < n; i++) p[2 + i] = v[i];
    return p + 2 + n;
}
#define SH2(p, r, a, b) pk_sh(p, r, 2, (u32[]){a, b})
#define SH3(p, r, a, b, c) pk_sh(p, r, 3, (u32[]){a, b, c})
#define SH1(p, r, a) pk_sh(p, r, 1, (u32[]){a})
#define CTX1(p, r, a) pk_ctx(p, r, 1, (u32[]){a})
#define CTX2(p, r, a, b) pk_ctx(p, r, 2, (u32[]){a, b})
// Packets are built in a local buffer and copied only if they fit the space the game reserved.
static s32 pad_to(u32* cmd, const u32* tmp, const u32* p, u32 size) {
    u32 used = (u32)(p - tmp);
    if (used > size) {
        static atomic_int warned;
        if (atomic_fetch_add(&warned, 1) < 4) d1_log("[gpu] shader setup needs %u dwords, has %u", used, size);
        write_nop(cmd, size);
        return -1;
    }
    memcpy(cmd, tmp, used * 4ull);
    if (used < size) write_nop(cmd + used, size - used);
    return 0;
}

HLE(libSceGnmDriver)
u32 sceGnmDrawInitDefaultHardwareState(u32* cmd, u32 size) {
    if (!cmd || size < 0x100) return 0;
    u32 tmp[0x100], *p = tmp;
    static const u32 db_ctl[2] = {0, 0};  // DB_RENDER_CONTROL, DB_COUNT_CONTROL
    static const u32 db_bounds_scr[6] = {
        0x00000000u, 0x3f800000u,  // DB_DEPTH_BOUNDS_MIN (0.0f), DB_DEPTH_BOUNDS_MAX (1.0f)
        0x00000000u, 0x00000000u,  // DB_STENCIL_CLEAR, DB_DEPTH_CLEAR
        0x00000000u, 0x40004000u,  // PA_SC_SCREEN_SCISSOR_TL, PA_SC_SCREEN_SCISSOR_BR
    };
    static const u32 win_sc[2] = {0x80000000u, 0x40004000u};  // PA_SC_WINDOW_SCISSOR_TL/BR
    static const u32 cb_mask_sc[4] = {
        0xffffffffu, 0xffffffffu,  // CB_TARGET_MASK, CB_SHADER_MASK
        0x00000000u, 0x40004000u,  // PA_SC_GENERIC_SCISSOR_TL/BR
    };
    static const u32 blend_const[4] = {0, 0, 0, 0};  // CB_BLEND_RED/GREEN/BLUE/ALPHA
    static const u32 stencil_def[3] = {0, 0x00ffff00u, 0x00ffff00u};  // DB_STENCIL_CONTROL, STENCILREFMASK(_BF)
    static const u32 spi_fmt[3] = {0, 0, 0};  // SPI_SHADER_POS/Z/COL_FORMAT
    static const u32 cb_blends[8] = {0, 0, 0, 0, 0, 0, 0, 0};  // CB_BLEND0..7_CONTROL
    static const u32 core_ctl[6] = {
        0x00cc0010u,  // CB_COLOR_CONTROL (normal, copy ROP)
        0x00000000u,  // DB_SHADER_CONTROL
        0x00010000u,  // PA_CL_CLIP_CNTL (DX_CLIP_SPACE_DEF)
        0x00000000u,  // PA_SU_SC_MODE_CNTL
        0x0000043fu,  // PA_CL_VTE_CNTL (viewport transform enabled)
        0x00000000u,  // PA_CL_VS_OUT_CNTL
    };
    static const u32 poly_off[5] = {0, 0, 0, 0, 0};  // PA_SU_POLY_OFFSET_CLAMP..BACK_OFFSET
    p = pk_ctx(p, 0x000, 2, db_ctl);
    p = pk_ctx(p, 0x008, 6, db_bounds_scr);
    p = pk_ctx(p, 0x081, 2, win_sc);
    p = pk_ctx(p, 0x08E, 4, cb_mask_sc);
    p = CTX1(p, 0x103, 0x0000ffffu);  // VGT_MULTI_PRIM_IB_RESET_INDX
    p = pk_ctx(p, 0x105, 4, blend_const);
    p = pk_ctx(p, 0x10B, 3, stencil_def);
    p = CTX1(p, 0x1b1, 0);            // SPI_VS_OUT_CONFIG
    p = CTX2(p, 0x1b3, 0, 0);         // SPI_PS_INPUT_ENA, SPI_PS_INPUT_ADDR
    p = pk_ctx(p, 0x1c3, 3, spi_fmt);
    p = pk_ctx(p, 0x1E0, 8, cb_blends);
    p = CTX1(p, 0x200, 0);            // DB_DEPTH_CONTROL
    p = pk_ctx(p, 0x202, 6, core_ctl);
    p = CTX1(p, 0x2A5, 0);            // VGT_MULTI_PRIM_IB_RESET_EN
    p = pk_ctx(p, 0x2DF, 5, poly_off);
    pad_to(cmd, tmp, p, 0x100);
    return 0x100;
}
HLE(libSceGnmDriver)
u32 sceGnmDispatchInitDefaultHardwareState(u32* cmd, u32 size) {
    if (!cmd || size < 0x100) return 0;
    u32 tmp[0x100], *p = tmp;
    static const u32 num_threads[3] = {1, 1, 1};       // COMPUTE_NUM_THREAD_X/Y/Z
    static const u32 zero2[2] = {0, 0};                // COMPUTE_PGM_LO/HI, RSRC1/2
    static const u32 limits[3] = {0, 0xffffffffu, 0xffffffffu};  // RESOURCE_LIMITS, STATIC_THREAD_MGMT_SE0/1
    static const u32 user_zero[16] = {0};              // COMPUTE_USER_DATA_0..15
    p = pk_sh(p, 0x207, 3, num_threads);
    p = pk_sh(p, 0x20c, 2, zero2);
    p = pk_sh(p, 0x212, 2, zero2);
    p = pk_sh(p, 0x215, 3, limits);
    p = pk_sh(p, 0x240, 16, user_zero);
    pad_to(cmd, tmp, p, 0x100);
    return 0x100;
}
HLE(libSceGnmDriver)
s32 sceGnmInsertWaitFlipDone(u32* cmd, u32 size, s32 vo_handle, u32 buf_idx) {
    if (size != 7) return -1;
    write_nop(cmd, 7);
    return 0;
}
static u32 modify(u32 rsrc1, u32 mod) { return mod ? (rsrc1 & 0xfcfffc3fu) | mod : rsrc1; }

HLE(libSceGnmDriver)
s32 sceGnmSetVsShader(u32* cmd, u32 size, const u32* r, u32 mod) {
    if (!cmd || !r) return -1;
    u32 tmp[64], *p = tmp;
    p = SH2(p, 0x48, r[0], 0);               // SPI_SHADER_PGM_LO/HI_VS
    p = SH2(p, 0x4a, modify(r[2], mod), r[3]); // SPI_SHADER_PGM_RSRC1/2_VS
    p = CTX1(p, 0x207, r[6]);                // PA_CL_VS_OUT_CNTL
    p = CTX1(p, 0x1b1, r[4]);                // SPI_VS_OUT_CONFIG
    p = CTX1(p, 0x1c3, r[5]);                // SPI_SHADER_POS_FORMAT
    return pad_to(cmd, tmp, p, size);
}
HLE(libSceGnmDriver)
s32 sceGnmSetPsShader(u32* cmd, u32 size, const u32* r) {
    if (!cmd) return -1;
    u32 tmp[64], *p = tmp;
    if (!r) {
        p = SH2(p, 0x08, 0, 0);
        p = CTX1(p, 0x203, 0);
        return pad_to(cmd, tmp, p, size);
    }
    p = SH2(p, 0x08, r[0], 0);      // SPI_SHADER_PGM_LO/HI_PS
    p = SH2(p, 0x0a, r[2], r[3]);   // SPI_SHADER_PGM_RSRC1/2_PS
    p = CTX2(p, 0x1c4, r[4], r[5]); // SPI_SHADER_Z_FORMAT, SPI_SHADER_COL_FORMAT
    p = CTX2(p, 0x1b3, r[6], r[7]); // SPI_PS_INPUT_ENA, SPI_PS_INPUT_ADDR
    p = CTX1(p, 0x1b6, r[8]);       // SPI_PS_IN_CONTROL
    p = CTX1(p, 0x1b8, r[9]);       // SPI_BARYC_CNTL
    p = CTX1(p, 0x203, r[10]);      // DB_SHADER_CONTROL
    p = CTX1(p, 0x08f, r[11]);      // CB_SHADER_MASK
    return pad_to(cmd, tmp, p, size);
}
HLE(libSceGnmDriver)
s32 sceGnmSetCsShader(u32* cmd, u32 size, const u32* r) {
    if (!cmd || !r) return -1;
    u32 tmp[64], *p = tmp;
    p = SH2(p, 0x20c, r[0], 0);          // COMPUTE_PGM_LO/HI
    p = SH2(p, 0x212, r[2], r[3]);       // COMPUTE_PGM_RSRC1/2
    p = SH3(p, 0x207, r[4], r[5], r[6]); // COMPUTE_NUM_THREAD_X/Y/Z
    return pad_to(cmd, tmp, p, size);
}
HLE(libSceGnmDriver)
s32 sceGnmSetEsShader(u32* cmd, u32 size, const u32* r, u32 mod) {
    if (!cmd || !r) return -1;
    u32 tmp[64], *p = tmp;
    p = SH2(p, 0xc8, r[0], 0);
    p = SH2(p, 0xca, modify(r[2], mod), r[3]);
    return pad_to(cmd, tmp, p, size);
}
HLE(libSceGnmDriver)
s32 sceGnmSetGsShader(u32* cmd, u32 size, const u32* r) {
    if (!cmd || !r) return -1;
    u32 tmp[64], *p = tmp;
    p = SH2(p, 0x88, r[0], 0);
    p = SH2(p, 0x8a, r[2], r[3]);
    p = CTX1(p, 0x2e5, r[4]); // VGT_STRMOUT_CONFIG
    p = CTX1(p, 0x29b, r[5]); // VGT_GS_OUT_PRIM_TYPE
    p = CTX1(p, 0x2e4, r[6]); // VGT_GS_INSTANCE_CNT
    return pad_to(cmd, tmp, p, size);
}
HLE(libSceGnmDriver)
s32 sceGnmSetHsShader(u32* cmd, u32 size, const u32* r, u32 tess) {
    if (!cmd || !r) return -1;
    u32 tmp[64], *p = tmp;
    p = SH2(p, 0x108, r[0], 0);
    p = SH2(p, 0x10a, r[2], r[3]);
    p = CTX2(p, 0x286, r[5], r[6]); // VGT_HOS_MAX/MIN_TESS_LEVEL
    p = CTX1(p, 0x2db, r[4]);       // VGT_TF_PARAM
    p = CTX1(p, 0x2d6, tess);       // VGT_LS_HS_CONFIG
    return pad_to(cmd, tmp, p, size);
}
HLE(libSceGnmDriver)
s32 sceGnmSetLsShader(u32* cmd, u32 size, const u32* r, u32 mod) {
    if (!cmd || !r) return -1;
    u32 tmp[64], *p = tmp;
    u32 mask = (mod & 0xfffffc3fu) == 0 ? 0xfffffc3fu : 0xfcfffc3fu;
    u32 rsrc1 = mod ? (r[2] & mask) | mod : r[2];
    p = SH2(p, 0x148, r[0], 0);
    p = SH1(p, 0x14b, r[3]);
    p = SH2(p, 0x14a, rsrc1, r[3]);
    return pad_to(cmd, tmp, p, size);
}
// Markers: a NOP whose body is "D1MK", the kind (1 push, 2 pop, 3 set) and the text, so a frame
// capture can show the game's own names for its passes.
static s32 marker_nop(u32* cmd, u32 size, u32 kind, const char* s) {
    write_nop(cmd, size);
    if (!cmd || size < 3) return 0;
    cmd[1] = 0x4B4D3144u;
    cmd[2] = kind;
    if (s && size > 3) {
        size_t max = (size - 3) * 4ull - 1;
        size_t n = strnlen(s, max);
        memcpy(cmd + 3, s, n);
    }
    return 0;
}
HLE(libSceGnmDriver)
s32 sceGnmInsertPushMarker(u32* cmd, u32 size, const char* s) { return marker_nop(cmd, size, 1, s); }
HLE(libSceGnmDriver)
s32 sceGnmInsertPushColorMarker(u32* cmd, u32 size, const char* s, u32 c) { return marker_nop(cmd, size, 1, s); }
HLE(libSceGnmDriver)
s32 sceGnmInsertPopMarker(u32* cmd, u32 size) { return marker_nop(cmd, size, 2, NULL); }
HLE(libSceGnmDriver)
s32 sceGnmInsertSetMarker(u32* cmd, u32 size, const char* s) { return marker_nop(cmd, size, 3, s); }
HLE(libSceGnmDriver)
s32 sceGnmInsertSetColorMarker(u32* cmd, u32 size, const char* s, u32 c) { return marker_nop(cmd, size, 3, s); }

// ==========================================================================================
// GNM: compute queues. The ring is walked on each doorbell like the graphics ring.
#define MAX_CQ 64
static struct { int used; u32* ring; u32 size_dw; u32* rptr; u32 pipe; u32 offs; } cq[MAX_CQ];
static pthread_mutex_t cq_lock = PTHREAD_MUTEX_INITIALIZER;

HLE(libSceGnmDriver)
s32 sceGnmMapComputeQueue(u32 pipe, u32 queue, u32* ring, u32 size_dw, u32* rptr) {
    pthread_mutex_lock(&cq_lock);
    int id = 0;
    for (int i = 0; i < MAX_CQ; i++)
        if (!cq[i].used) { id = i + 1; break; }
    if (id) {
        cq[id - 1] = (typeof(cq[0])){1, ring, size_dw, rptr, pipe, 0};
        if (rptr) *rptr = 0;
    }
    pthread_mutex_unlock(&cq_lock);
    d1_log("[gpu] compute queue %d mapped (pipe %u, %u dwords)", id, pipe, size_dw);
    return id ? id : (s32)0x80d11000;
}
HLE(libSceGnmDriver)
s32 sceGnmUnmapComputeQueue(u32 id) {
    if (id >= 1 && id <= MAX_CQ) cq[id - 1].used = 0;
    return 0;
}
static void ring_run(int id, u32 next) {
    pthread_mutex_lock(&cq_lock);
    if (id < 1 || id > MAX_CQ || !cq[id - 1].used) { pthread_mutex_unlock(&cq_lock); return; }
    typeof(cq[0])* q = &cq[id - 1];
    if (next != q->offs) {
        if (next < q->offs) { // wrapped
            process(q->ring + q->offs, q->size_dw - q->offs, 0, q->pipe);
            q->offs = 0;
        }
        process(q->ring + q->offs, next - q->offs, 0, q->pipe);
        q->offs = next % q->size_dw;
        if (q->rptr) *q->rptr = q->offs;
    }
    pthread_mutex_unlock(&cq_lock);
}
HLE(libSceGnmDriver)
void sceGnmDingDong(u32 id, u32 next) {
    if (id < 1 || id > MAX_CQ || !cq[id - 1].used) return;
    Work w = {W_RING};
    w.q = (int)id; w.next = next;
    work_push(&w);
}

u64 d1_flip_count(void) { return atomic_load(&g_flips); }

// a status line in the exit summary
void d1_gpu_summary(void) {
    d1_log("null GPU: %llu submits, %llu end-of-pipe interrupts, %llu flips completed",
           (unsigned long long)atomic_load(&g_submits), (unsigned long long)atomic_load(&g_eops),
           (unsigned long long)atomic_load(&g_flips));
}
