// SPDX-License-Identifier: GPL-2.0-or-later
// d1native loader: maps eboot.bin, libSceFios2.prx and libc.prx at the same addresses the
// Project Tiger emulator uses, binds imports to our HLE functions (or logging stubs), applies
// relocations, rewrites the TLS reads, and runs the game's entry point natively.
#define _GNU_SOURCE
#include <math.h>
#include <asm/prctl.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#ifndef _WIN32
#include <sys/uio.h>
#endif
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#include <x86intrin.h>

#include "d1.h"
#include "d1precomp.h"
#include "d1scene.h"
#include "settings.h"
#include "d1upscale.h"
#include "ui.h"
#ifdef __APPLE__
#include "mac_jit.h"
#endif

Module g_modules[MAX_MODULES];
int g_num_modules;
int g_verbose = 1;
const char* g_app0;
const char* g_base;
const char* g_userdir;
u64 g_procparam;
static FILE* g_report;

// ------------------------------------------------------------------------------------------
// logging
static pthread_mutex_t log_lock = PTHREAD_MUTEX_INITIALIZER;
static char log_ring[D1_LOG_RING][160];
static int log_head;
static struct { char at[12], text[160]; } log_errors[D1_LOG_ERRORS];  // the newest first
static void note_error(const char* line) {
    static const char* const words[] = {"error", "failed", "could not", "couldn't", "crash", "lost"};
    int is = 0, i = 0;
    for (size_t w = 0; !is && w < sizeof words / sizeof *words; w++) is = strstr(line, words[w]) != NULL;
    if (!is || !strncmp(line, "[mark]", 6)) return;
    while (i < D1_LOG_ERRORS - 1 && strcmp(log_errors[i].text, line)) i++;  // the same one again only moves up
    memmove(log_errors + 1, log_errors, sizeof *log_errors * (size_t)i);
    time_t now = time(NULL);
    struct tm tm;
    strftime(log_errors[0].at, sizeof log_errors[0].at, "%H:%M:%S", localtime_r(&now, &tm));
    snprintf(log_errors[0].text, sizeof log_errors[0].text, "%s", line);
}
int d1_log_error(int i, char* out, size_t n) {
    pthread_mutex_lock(&log_lock);
    int have = i >= 0 && i < D1_LOG_ERRORS && log_errors[i].text[0];
    if (have) snprintf(out, n, "%s %s", log_errors[i].at, log_errors[i].text);
    pthread_mutex_unlock(&log_lock);
    return have;
}
const char* d1_log_recent(int i) { return log_ring[(log_head + i) % D1_LOG_RING]; }
void d1_log(const char* fmt, ...) {
    va_list ap;
    pthread_mutex_lock(&log_lock);
    va_start(ap, fmt);
    vsnprintf(log_ring[log_head], sizeof log_ring[0], fmt, ap);
    va_end(ap);
    for (char* c = log_ring[log_head]; *c; c++) if (*c == '\n') *c = ' ';
    note_error(log_ring[log_head]);
    log_head = (log_head + 1) % D1_LOG_RING;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    if (g_report) {
        va_start(ap, fmt);
        vfprintf(g_report, fmt, ap);
        va_end(ap);
        fputc('\n', g_report);
        fflush(g_report);
    }
    pthread_mutex_unlock(&log_lock);
}

// Every way out ends here. On Windows _exit stops the other threads and then runs every DLL's own clean-up, which can wait for one
// of them for ever: the process is ended without it.
void d1_end_process(int code) {
#ifdef _WIN32
    d1w_end_process(code);
#endif
    _exit(code);
}

// What an ending asks (the renderer, the pads, the log) can wait for a thread that waits for the one that is ending the game: seen
// when the window was closed right after a change to windowed; 30 s later the game's own detector reported a crash. So one thread,
// there from the start, ends the process when an ending takes too long. Not in the profile-gathering build: writing takes longer.
static _Atomic long end_at;  // seconds, 0: the game is not ending
static atomic_int end_code, end_watched;
static long mono_s(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long)t.tv_sec;
}
static void end_within(int secs, int code) {  // the earliest end asked for counts
    long at = mono_s() + secs, was = atomic_load(&end_at);
    while (!was || at < was)
        if (atomic_compare_exchange_weak(&end_at, &was, at)) { atomic_store(&end_code, code); return; }
}
static void* end_watch(void* unused) {
    (void)unused;
    for (;;) {
        sleep(1);
        long at = atomic_load(&end_at);
        if (!at || mono_s() < at) continue;
        static const char said[] = "[run] the game's threads did not stop in time: ending the process\n";
        if (write(fileno(stderr), said, sizeof said - 1) < 0) {}  // no lock: a thread that never comes back may hold it
        d1_end_process(atomic_load(&end_code));
    }
}
static void end_watch_start(void) {
#ifndef D1_PGO_GEN
    pthread_t t;
    if (!pthread_create(&t, NULL, end_watch, NULL)) { pthread_detach(t); atomic_store(&end_watched, 1); }
#endif
}
static void __attribute__((noreturn)) ending_already(int code) {  // another thread is at it: let it finish
    if (!atomic_load(&end_watched)) d1_end_process(code);
    for (;;) sleep(1);
}

static void die(const char* fmt, ...) __attribute__((noreturn, format(printf, 1, 2)));
static void die(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fputs("d1native: fatal: ", stderr);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
    d1_end_process(1);
}

Module* d1_module_by_addr(u64 addr) {
    for (int i = 0; i < g_num_modules; i++)
        if (addr >= g_modules[i].base && addr < g_modules[i].base + g_modules[i].size)
            return &g_modules[i];
    return NULL;
}

// Code of ours that is no game module: a Windows module, or our own program on Linux (the linker's bounds, so no
// dladdr and its lock in the crash handler).
#ifdef _WIN32
#define host_where d1w_where
#elif defined(__APPLE__)
#define host_where d1m_host_where
#else
// shortcut: frames in Linux shared libraries (the driver's) stay unnamed; naming them needs the maps read at start
extern const char __executable_start[], etext[];
static int host_where(u64 addr, char* buf, size_t n) {
    if (addr < (u64)__executable_start || addr >= (u64)etext) return 0;
    snprintf(buf, n, "d1native+0x%lx", (unsigned long)(addr - (u64)__executable_start));
    return 1;
}
#endif

static const char* where(u64 addr, char* buf, size_t n) {
    Module* m = d1_module_by_addr(addr);
    if (m)
        snprintf(buf, n, "%s+0x%lx", m->name, (unsigned long)(addr - m->base));
    else if (!host_where(addr, buf, n))
        snprintf(buf, n, "0x%llx", (unsigned long long)addr);  // long is 32 bits on Windows
    return buf;
}

// ------------------------------------------------------------------------------------------
// NID names (optional, generated from the emulator's aerolib table)
extern const NidName g_nid_names[];
extern const size_t g_nid_names_count;

static int cmp_nidname(const void* k, const void* e) {
    return strcmp((const char*)k, ((const NidName*)e)->nid);
}
const char* d1_nid_name(const char* nid) {
    const NidName* r = bsearch(nid, g_nid_names, g_nid_names_count, sizeof(NidName), cmp_nidname);
    return r ? r->name : NULL;
}

// ------------------------------------------------------------------------------------------
// HLE table (generated)
extern HleEntry g_hle[];
extern const size_t g_hle_count;

// D1_HLE_TRACE=1: every implemented function is reached through a small trampoline that notes
// when it was last called and from where. d1_hle_trace_mark() (a Cross press) then reports, a few
// seconds later, the functions that started being called after the mark and had been quiet for
// the 10 s before it: what the game asked of the system in reaction to the press.
static int hle_trace_on;
static u8* hle_thunks;
void* g_hle_trace_target[4096];
static _Atomic u64 hle_last[4096], hle_count[4096], hle_caller[4096];
#ifndef __APPLE__
extern void d1_hle_trace_entry(void);
#else
#define d1_hle_trace_entry abort  // d1m_trace_bridge
#endif
PS4_SYSV_ABI void d1_hle_note(u64 idx, u64 ret) {
    hle_last[idx] = __rdtsc();
    hle_count[idx]++;
    hle_caller[idx] = ret;
}
static void* find_hle(const char* nid, const char* lib) {
    for (size_t i = 0; i < g_hle_count; i++)
        if (!strcmp(g_hle[i].nid, nid) && !strcmp(g_hle[i].lib, lib)) {
#ifdef __APPLE__
            if (g_hle[i].data) return g_hle[i].fn;
            if (!hle_trace_on || i >= 4096) return (void*)d1m_bridge(g_hle[i].fn, g_hle[i].name);
            static u64 traced[4096];
            g_hle_trace_target[i] = g_hle[i].fn;
            if (!traced[i]) traced[i] = d1m_trace_bridge(g_hle[i].fn, i);
            return (void*)traced[i];
#endif
            if (!hle_trace_on || g_hle[i].data || i >= 4096) return g_hle[i].fn;
            if (!hle_thunks) {
                hle_thunks = mmap(NULL, 4096 * 32, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
                if (hle_thunks == MAP_FAILED) die("trace thunks");
            }
            u8* p = hle_thunks + i * 32;
            if (!g_hle_trace_target[i]) {
                g_hle_trace_target[i] = g_hle[i].fn;
                u32 ii = (u32)i;
                p[0] = 0x41; p[1] = 0xBB; memcpy(p + 2, &ii, 4);          // mov r11d, i
                p[6] = 0x49; p[7] = 0xBA;                                 // movabs r10, entry
                u64 t = (u64)d1_hle_trace_entry; memcpy(p + 8, &t, 8);
                p[16] = 0x41; p[17] = 0xFF; p[18] = 0xE2;                 // jmp r10
                memset(p + 19, 0xCC, 13);
            }
            return p;
        }
    return NULL;
}

typedef struct { u64 at, before_q; u64 snap_last[4096]; u64 snap_count[4096]; char why[32]; } TraceMark;
static TraceMark* trace_marks[16];
static int trace_nmarks;
static pthread_mutex_t trace_lock = PTHREAD_MUTEX_INITIALIZER;
static void* trace_report(void* arg) {
    TraceMark* m = arg;
    struct timespec d = {6, 0};
    nanosleep(&d, NULL);
    u64 quiet = 10 * d1_tsc_freq();
    int n = 0;
    d1_log("[trace] HLE calls that began after the %s (quiet for 10 s before it), in the 6 s after:", m->why);
    for (size_t i = 0; i < g_hle_count && i < 4096; i++) {
        if (!g_hle_trace_target[i]) continue;
        u64 last = hle_last[i];
        if (last <= m->at) continue;
        if (m->snap_last[i] && m->snap_last[i] + quiet > m->at) continue;
        char w[96];
        d1_log("[trace]   %s::%s  %lu calls, last from %s", g_hle[i].lib, g_hle[i].name,
               (unsigned long)(hle_count[i] - m->snap_count[i]), where(hle_caller[i], w, sizeof w));
        n++;
    }
    d1_log("[trace] %d functions (end of the %s report)", n, m->why);
    return NULL;
}
void d1_hle_trace_mark(const char* why) {
    if (!hle_trace_on) return;
    pthread_mutex_lock(&trace_lock);
    if (trace_nmarks >= 16) { pthread_mutex_unlock(&trace_lock); return; }
    TraceMark* m = calloc(1, sizeof *m);
    m->at = __rdtsc();
    for (int i = 0; i < 4096; i++) { m->snap_last[i] = hle_last[i]; m->snap_count[i] = hle_count[i]; }
    snprintf(m->why, sizeof m->why, "%s", why);
    trace_marks[trace_nmarks++] = m;
    pthread_mutex_unlock(&trace_lock);
    pthread_t t;
    pthread_create(&t, NULL, trace_report, m);
    pthread_detach(t);
}

// ------------------------------------------------------------------------------------------
// export table: "nid#libname" -> address
typedef struct { char* key; u64 addr; } ExportEnt;
static ExportEnt* exports;
static size_t exports_cap, exports_count;

static u64 hash_str(const char* s) {
    u64 h = 1469598103934665603ull;
    while (*s) h = (h ^ (u8)*s++) * 1099511628211ull;
    return h;
}
static void export_add(const char* key, u64 addr) {
    if (exports_count * 2 >= exports_cap) {
        size_t ncap = exports_cap ? exports_cap * 2 : 8192;
        ExportEnt* n = calloc(ncap, sizeof(ExportEnt));
        for (size_t i = 0; i < exports_cap; i++)
            if (exports[i].key) {
                size_t j = hash_str(exports[i].key) & (ncap - 1);
                while (n[j].key) j = (j + 1) & (ncap - 1);
                n[j] = exports[i];
            }
        free(exports);
        exports = n;
        exports_cap = ncap;
    }
    size_t j = hash_str(key) & (exports_cap - 1);
    while (exports[j].key) {
        if (!strcmp(exports[j].key, key)) return; // first definition wins
        j = (j + 1) & (exports_cap - 1);
    }
    exports[j].key = strdup(key);
    exports[j].addr = addr;
    exports_count++;
}
static u64 export_find(const char* key) {
    if (!exports_cap) return 0;
    size_t j = hash_str(key) & (exports_cap - 1);
    while (exports[j].key) {
        if (!strcmp(exports[j].key, key)) return exports[j].addr;
        j = (j + 1) & (exports_cap - 1);
    }
    return 0;
}

// ------------------------------------------------------------------------------------------
// stubs for imports we do not implement: each gets a tiny trampoline that calls d1_unimpl.
typedef struct {
    char nid[16];
    char lib[48];
    const char* name;
    atomic_uint calls;
} StubInfo;
#define MAX_STUBS 2048
static StubInfo stubs[MAX_STUBS];
static int num_stubs;
static u8* stub_code;
#ifdef __APPLE__
#define d1_common_stub abort  // d1m_stub_bridge
#define d1_hle_trace_entry abort
#else
extern void d1_common_stub(void);
#endif

PS4_SYSV_ABI u64 d1_unimpl(u64 idx, u64 arg0, u64 ret_addr) {
    StubInfo* s = &stubs[idx];
    unsigned n = atomic_fetch_add(&s->calls, 1);
    if (n == 0 || g_verbose >= 2) {
        char w[96];
        d1_log("[stub] %s::%s (arg0=0x%lx, from %s)%s", s->lib, s->name ? s->name : s->nid,
               (unsigned long)arg0, where(ret_addr, w, sizeof w), n == 0 ? " <- first call" : "");
    }
    return 0;
}

#ifdef __APPLE__
static u64 stub_at[MAX_STUBS];
#endif
static u64 make_stub(const char* nid, const char* lib) {
    for (int i = 0; i < num_stubs; i++)
        if (!strcmp(stubs[i].nid, nid) && !strcmp(stubs[i].lib, lib))
#ifdef __APPLE__
            return stub_at[i];
#else
            return (u64)(stub_code + i * 32);
#endif
    if (num_stubs >= MAX_STUBS) die("too many stubs");
    int i = num_stubs++;
    snprintf(stubs[i].nid, sizeof stubs[i].nid, "%s", nid);
    snprintf(stubs[i].lib, sizeof stubs[i].lib, "%s", lib);
    stubs[i].name = d1_nid_name(nid);
#ifdef __APPLE__
    return stub_at[i] = d1m_stub_bridge((u64)i);
#endif
    u8* p = stub_code + i * 32;
    // mov r11d, imm32
    p[0] = 0x41; p[1] = 0xBB; memcpy(p + 2, &i, 4);
    // movabs rax, imm64
    p[6] = 0x48; p[7] = 0xB8;
    u64 target = (u64)d1_common_stub;
    memcpy(p + 8, &target, 8);
    // jmp rax
    p[16] = 0xFF; p[17] = 0xE0;
    memset(p + 18, 0xCC, 14);
    return (u64)p;
}

// ------------------------------------------------------------------------------------------
// ELF loading
static u8* read_file(const char* path, size_t* size) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8* buf = malloc(n);
    if (fread(buf, 1, n, f) != (size_t)n) die("short read on %s", path);
    fclose(f);
    *size = n;
    return buf;
}

// A decrypted SELF (magic 4F 15 3D 1D) wraps a plain ELF: the ELF header
// and program headers follow the SELF's segment table, and the segment data sits at the offsets
// the table gives (entries with bit 0x800 carry the data of program header (flags >> 20)). Rebuild
// the flat ELF image in memory so the rest of the loader sees what it always did.
static void self_unwrap(Module* m, const char* path) {
    const u8* f = m->file;
    if (m->file_size < 0x40 || memcmp(f, "\x4f\x15\x3d\x1d", 4)) return;
    u16 nseg = *(u16*)(f + 0x18);
    u64 elf = 0x20 + 32 * (u64)nseg;
    if (elf + 64 > m->file_size || memcmp(f + elf, "\x7f" "ELF", 4)) die("%s: SELF without an ELF inside", path);
    u64 phoff = *(u64*)(f + elf + 0x20);
    u16 phnum = *(u16*)(f + elf + 0x38);
    u64 total = elf + phoff + 56ull * phnum - elf;
    for (int i = 0; i < phnum; i++) {
        const u8* ph = f + elf + phoff + i * 56;
        u64 end = *(u64*)(ph + 8) + *(u64*)(ph + 32);
        if (end > total) total = end;
    }
    u8* flat = calloc(1, total);
    if (!flat) die("out of memory unwrapping %s", path);
    memcpy(flat, f + elf, phoff + 56ull * phnum);
    for (u16 i = 0; i < nseg; i++) {
        const u8* e = f + 0x20 + 32 * (u64)i;
        u64 fl = *(u64*)e, off = *(u64*)(e + 8), sz = *(u64*)(e + 16);
        u32 id = (u32)(fl >> 20) & 0xfff;
        if (!(fl & 0x800) || id >= phnum) continue;
        const u8* ph = f + elf + phoff + id * 56;
        u64 poff = *(u64*)(ph + 8), pfsz = *(u64*)(ph + 32);
        if (sz > pfsz) sz = pfsz;
        if (off + sz > m->file_size) die("%s: SELF segment %u runs past the file (compressed?)", path, id);
        memcpy(flat + poff, f + off, sz);
    }
    free(m->file);
    m->file = flat;
    m->file_size = total;
}

static const char ALPH[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+-";
static int dec_id(const char* s, size_t len) {
    int v = 0;
    for (size_t i = 0; i < len; i++) {
        const char* p = strchr(ALPH, s[i]);
        if (!p) return -1;
        v = v * 64 + (int)(p - ALPH);
    }
    return v;
}

#define PT_LOAD 1
#define PT_DYNAMIC 2
#define PT_TLS 7
#define PT_GNU_EH_FRAME 0x6474e550
#define PT_SCE_DYNLIBDATA 0x61000000
#define PT_SCE_PROCPARAM 0x61000001
#define PT_SCE_RELRO 0x61000010

static u64 align_up(u64 v, u64 a) { return (v + a - 1) & ~(a - 1); }

static void load_module(Module* m, const char* path, u64 base) {
    m->file = read_file(path, &m->file_size);
    if (!m->file) die("cannot read %s", path);
    self_unwrap(m, path);
    const u8* f = m->file;
    if (memcmp(f, "\x7f" "ELF", 4)) die("%s is not a decrypted ELF (encrypted SELF?)", path);
    const char* slash = strrchr(path, '/');
    snprintf(m->name, sizeof m->name, "%s", slash ? slash + 1 : path);
    m->base = base;
    u64 phoff = *(u64*)(f + 0x20);
    u16 phnum = *(u16*)(f + 0x38);
    u64 e_entry = *(u64*)(f + 0x18);

    u64 span = 0;
    for (int i = 0; i < phnum; i++) {
        const u8* ph = f + phoff + i * 56;
        u32 type = *(u32*)ph;
        u64 vaddr = *(u64*)(ph + 16), memsz = *(u64*)(ph + 40);
        if (type == PT_LOAD || type == PT_SCE_RELRO)
            if (vaddr + memsz > span) span = vaddr + memsz;
    }
    m->size = align_up(span, 0x4000);
#ifdef _WIN32
    if (base == D1_EBOOT) d1w_make_room(base, m->size);
#endif
    void* p = mmap((void*)base, m->size, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (p != (void*)base) die("cannot map %s at 0x%lx: %s", m->name, base, strerror(errno));

    u64 dyn_off = 0, dyn_size = 0, dynlib_off = 0;
    for (int i = 0; i < phnum; i++) {
        const u8* ph = f + phoff + i * 56;
        u32 type = *(u32*)ph, flags = *(u32*)(ph + 4);
        u64 off = *(u64*)(ph + 8), vaddr = *(u64*)(ph + 16), filesz = *(u64*)(ph + 32),
            memsz = *(u64*)(ph + 40), align = *(u64*)(ph + 48);
        switch (type) {
        case PT_LOAD:
        case PT_SCE_RELRO:
            memcpy((void*)(base + vaddr), f + off, filesz);
            if (m->nsegs < 4) {
                m->segs[m->nsegs].addr = base + vaddr;
                m->segs[m->nsegs].size = memsz;
                m->segs[m->nsegs].prot = flags;
                m->nsegs++;
            }
            break;
        case PT_DYNAMIC: dyn_off = off; dyn_size = filesz; break;
        case PT_SCE_DYNLIBDATA: dynlib_off = off; break;
        case PT_SCE_PROCPARAM: m->procparam = base + vaddr; break;
        case PT_TLS:
            m->tls_vaddr = vaddr; m->tls_filesz = filesz; m->tls_memsz = memsz; m->tls_align = align;
            break;
        case PT_GNU_EH_FRAME: m->eh_hdr = base + vaddr; m->eh_hdr_size = memsz; break;
        }
    }
    if (!dyn_off || !dynlib_off) die("%s: missing dynamic info", m->name);

    u64 strtab = 0, symtab = 0;
    for (u64 j = 0; j + 16 <= dyn_size; j += 16) {
        s64 tag = *(s64*)(f + dyn_off + j);
        u64 v = *(u64*)(f + dyn_off + j + 8);
        if (tag == 0) break;
        switch ((u64)tag) {
        case 0x61000035: strtab = v; break;
        case 0x61000039: symtab = v; break;
        case 0x6100003f: m->symtab_size = v; break;
        case 0x6100002f: m->rela = f + dynlib_off + v; break;
        case 0x61000031: m->rela_size = v; break;
        case 0x61000029: m->jmprel = f + dynlib_off + v; break;
        case 0x6100002d: m->jmprel_size = v; break;
        case 0xc: m->init_addr = base + v; break;
        case 0xd: m->fini_addr = base + v; break;
        }
    }
    m->strtab = (const char*)(f + dynlib_off + strtab);
    m->symtab = f + dynlib_off + symtab;
    for (u64 j = 0; j + 16 <= dyn_size; j += 16) {
        s64 tag = *(s64*)(f + dyn_off + j);
        u64 v = *(u64*)(f + dyn_off + j + 8);
        if (tag == 0) break;
        int id = (int)(v >> 48);
        const char* name = m->strtab + (u32)v;
        if ((u64)tag == 0x6100000f && id < 128) m->import_mods[id] = (char*)name;
        if ((u64)tag == 0x61000015 && id < 128) m->import_libs[id] = (char*)name;
        if ((u64)tag == 0x61000013 && id < 64) m->export_libs[id] = (char*)name;
    }
    m->entry = base + e_entry;
}

// register a module's exported symbols
static void collect_exports(Module* m) {
    u64 n = m->symtab_size / 24;
    for (u64 k = 0; k < n; k++) {
        const u8* s = m->symtab + k * 24;
        u32 st_name = *(u32*)s;
        u8 info = s[4];
        u16 shndx = *(u16*)(s + 6);
        u64 value = *(u64*)(s + 8);
        if (!st_name || !shndx) continue;
        if ((info >> 4) == 0) continue; // local
        const char* name = m->strtab + st_name;
        const char* h1 = strchr(name, '#');
        if (!h1) continue;
        const char* h2 = strchr(h1 + 1, '#');
        if (!h2) continue;
        int lid = dec_id(h1 + 1, h2 - h1 - 1);
        if (lid < 0 || lid >= 64 || !m->export_libs[lid]) continue;
        char key[128];
        snprintf(key, sizeof key, "%.*s#%s", (int)(h1 - name), name, m->export_libs[lid]);
        export_add(key, m->base + value);
    }
}

static int resolved_hle, resolved_export, resolved_stub, resolved_obj;

static u64 resolve_import(Module* m, u64 symidx) {
    const u8* s = m->symtab + symidx * 24;
    u8 info = s[4];
    u16 shndx = *(u16*)(s + 6);
    u64 value = *(u64*)(s + 8);
    const char* name = m->strtab + *(u32*)s;
    if ((info >> 4) == 0 || shndx != 0) return m->base + value; // local or defined here

    char nid[16] = {0}, lib[64] = "?";
    const char* h1 = strchr(name, '#');
    const char* h2 = h1 ? strchr(h1 + 1, '#') : NULL;
    if (!h1 || !h2) {
        d1_log("[link] %s: odd symbol name %s", m->name, name);
        return 0;
    }
    snprintf(nid, sizeof nid, "%.*s", (int)(h1 - name), name);
    int lid = dec_id(h1 + 1, h2 - h1 - 1);
    if (lid >= 0 && lid < 128 && m->import_libs[lid]) snprintf(lib, sizeof lib, "%s", m->import_libs[lid]);

    void* fn = find_hle(nid, lib);
    if (fn) { resolved_hle++; return (u64)fn; }
    char key[128];
    snprintf(key, sizeof key, "%s#%s", nid, lib);
    u64 a = export_find(key);
    if (a) { resolved_export++; return a; }

    u8 type = info & 0xf;
    if (type == 1 /*STT_OBJECT*/) {
        resolved_obj++;
        const char* nm = d1_nid_name(nid);
        d1_log("[link] %s: data import %s::%s has no provider, using a zeroed block", m->name, lib,
               nm ? nm : nid);
        return (u64)calloc(1, 0x1000);
    }
    resolved_stub++;
    return make_stub(nid, lib);
}

static void relocate_table(Module* m, const u8* tab, u64 size) {
    u64 n = size / 24;
    for (u64 k = 0; k < n; k++) {
        u64 off = *(u64*)(tab + k * 24);
        u64 info = *(u64*)(tab + k * 24 + 8);
        s64 addend = *(s64*)(tab + k * 24 + 16);
        u32 type = (u32)info;
        u64 sym = info >> 32;
        u64* where = (u64*)(m->base + off);
        switch (type) {
        case 8: *where = m->base + addend; break;                       // RELATIVE
        case 1: *where = resolve_import(m, sym) + addend; break;          // 64
        case 6: case 7: *where = resolve_import(m, sym); break;          // GLOB_DAT / JUMP_SLOT
        case 16: *where = (u64)m->tls_modid; break;                       // DTPMOD64
        case 17: *where = *(u64*)(m->symtab + sym * 24 + 8) + addend; break; // DTPOFF64
        default: d1_log("[link] %s: unhandled relocation type %u at +0x%lx", m->name, type, off);
        }
    }
}

// mov reg64, fs:[0]  ->  mov reg64, gs:[0]   (same length: just the segment prefix byte)
//
// Windows: gs is the TEB, so the thread block comes from a Win32 TLS slot instead. The slot's
// value sits in the TEB at gs:[0x1480 + slot*8] (slots 0-63) or in the expansion array behind
// gs:[0x1780] (slots 64+); this is how TlsGetValue reads it, and how the shadPS4 fork does it
// (src/core/cpu_patches.cpp RetrieveTcbPointer; SPDX-License-Identifier: GPL-2.0-or-later,
// Copyright shadPS4 Emulator Project). The nine-byte instruction becomes
//   slot < 64:  mov reg, gs:[0x1480 + slot*8]      (the same length, patched in place)
//   slot >= 64: jmp stub;  stub: mov reg, gs:[0x1780]; mov reg, [reg + (slot-64)*8]; jmp back
// with the stub in memory within rel32 of the eboot (d1_near_alloc).
#ifdef _WIN32
static void put32(u8* p, s64 v);
static int patch_tls_reads(Module* m) {
    u32 slot = d1w_tls_slot();
    int count = 0, stubs = 0, other = 0;
    for (int s = 0; s < m->nsegs; s++) {
        if (!(m->segs[s].prot & 1)) continue; // PF_X
        u8* p = (u8*)m->segs[s].addr;
        u64 n = m->segs[s].size;
        for (u64 i = 0; i + 9 <= n; i++) {
            if (p[i] != 0x64 || (p[i + 1] != 0x48 && p[i + 1] != 0x4c) || p[i + 2] != 0x8b ||
                (p[i + 3] & 0xC7) != 0x04 || p[i + 4] != 0x25) continue;
            if (memcmp(p + i + 5, "\0\0\0\0", 4)) { other++; continue; }   // fs:[disp != 0]: not rewritten
            if (slot < 64) {
                p[i] = 0x65;
                put32(p + i + 5, 0x1480 + slot * 8);
            } else {
                int reg = ((p[i + 1] & 4) << 1) | ((p[i + 3] >> 3) & 7);
                u8* t = d1_near_alloc((u64)p + i, 32);
                if (!t) die("no room near %s for the TLS stubs", m->name);
                u8* q = t;
                *q++ = 0x65; *q++ = 0x48 | (reg >> 3 ? 4 : 0); *q++ = 0x8b; *q++ = 0x04 | (reg & 7) << 3; *q++ = 0x25;
                put32(q, 0x1780); q += 4;                                     // mov reg, gs:[0x1780]
                *q++ = 0x48 | (reg >> 3 ? 5 : 0); *q++ = 0x8b; *q++ = 0x80 | (reg & 7) << 3 | (reg & 7);
                if ((reg & 7) == 4) *q++ = 0x24;                              // rsp/r12 base needs a SIB byte
                put32(q, (slot - 64) * 8); q += 4;                            // mov reg, [reg + (slot-64)*8]
                *q++ = 0xE9; put32(q, (s64)(u64)(p + i + 9) - (s64)(u64)(q + 4)); q += 4;
                p[i] = 0xE9;
                put32(p + i + 1, (s64)(u64)t - (s64)(u64)(p + i + 5));
                memset(p + i + 5, 0x90, 4);
                d1_detour_track_code((u64)(p + i), 9);
                stubs++;
            }
            count++;
            i += 8;
        }
    }
    if (other) d1_log("[link] %s: %d fs:[disp] reads with a non-zero offset were left alone", m->name, other);
    if (stubs) d1_log("[link] %s: TLS slot %u is past the TEB's inline slots: %d reads go through stubs", m->name, slot, stubs);
    return count;
}
#else
static int patch_tls_reads(Module* m) {
    int count = 0;
    for (int s = 0; s < m->nsegs; s++) {
        if (!(m->segs[s].prot & 1)) continue; // PF_X
        u8* p = (u8*)m->segs[s].addr;
        u64 n = m->segs[s].size;
        for (u64 i = 0; i + 9 <= n; i++) {
            if (p[i] == 0x64 && (p[i + 1] == 0x48 || p[i + 1] == 0x4c) && p[i + 2] == 0x8b &&
                (p[i + 3] & 0xC7) == 0x04 && p[i + 4] == 0x25 && !memcmp(p + i + 5, "\0\0\0\0", 4)) {
                p[i] = 0x65;
                count++;
            }
        }
    }
    return count;
}
#endif

// ------------------------------------------------------------------------------------------
// Game patches in the shadPS4 / Project Tiger XML format: every enabled <Metadata> block's
// <Line Type="bytes" Address="HEX" Value="HEX"/> entries are written over the loaded eboot
// (addresses include the 0x400000 base). D1_PATCHES lists the files, separated by ':'.
static int hexval(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }
static const char* attr(const char* tag, const char* end, const char* name, char* out, size_t cap) {
    char key[64];
    snprintf(key, sizeof key, " %s=\"", name);
    const char* p = strstr(tag, key);
    if (!p || p > end) { key[0] = '\n'; p = strstr(tag, key); }
    if (!p || p > end) { out[0] = 0; return NULL; }
    p += strlen(key);
    const char* q = strchr(p, '"');
    if (!q) { out[0] = 0; return NULL; }
    snprintf(out, cap, "%.*s", (int)(q - p), p);
    return out;
}
static void apply_patch_file(const char* path) {
    size_t n;
    char* x = (char*)read_file(path, &n);
    if (!x) { d1_log("[patch] cannot read %s", path); return; }
    x = realloc(x, n + 1);
    x[n] = 0;
    for (char* c = strstr(x, "<!--"); c; c = strstr(c, "<!--")) { // blank out comments
        char* e = strstr(c, "-->");
        if (!e) { *c = 0; break; }
        memset(c, ' ', e + 3 - c);
    }
    int blocks = 0, lines = 0, bad = 0;
    for (char* m = strstr(x, "<Metadata"); m; m = strstr(m + 1, "<Metadata")) {
        char* mend = strstr(m, "</Metadata>");
        if (!mend) break;
        char* tagend = strchr(m, '>');
        char name[200], en[16], val[4096], addr[32], type[16];
        attr(m, tagend, "Name", name, sizeof name);
        attr(m, tagend, "isEnabled", en, sizeof en);
        if (strcmp(en, "true")) continue;
        {   // D1_PATCH_SKIP=text1,text2: leave out patches whose name contains one of these
            const char* sk = getenv("D1_PATCH_SKIP");
            int skip = 0;
            while (sk && *sk && !skip) {
                const char* comma = strchr(sk, ',');
                size_t n = comma ? (size_t)(comma - sk) : strlen(sk);
                char w[100];
                if (n && n < sizeof w) { memcpy(w, sk, n); w[n] = 0; if (strstr(name, w)) skip = 1; }
                sk = comma ? comma + 1 : NULL;
            }
            if (skip) { d1_log("[patch] skipped (D1_PATCH_SKIP): %s", name); continue; }
        }
        blocks++;
        for (char* l = strstr(m, "<Line"); l && l < mend; l = strstr(l + 1, "<Line")) {
            char* le = strchr(l, '>');
            attr(l, le, "Type", type, sizeof type);
            attr(l, le, "Address", addr, sizeof addr);
            attr(l, le, "Value", val, sizeof val);
            if (strcmp(type, "bytes")) { d1_log("[patch] %s: line type %s not supported", name, type); bad++; continue; }
            u64 a = strtoull(addr, NULL, 16) + D1_IMAGE_SHIFT;
            size_t vl = strlen(val);
            Module* mod = d1_module_by_addr(a);
            if (!mod || vl % 2 || !d1_module_by_addr(a + vl / 2 - 1)) { d1_log("[patch] %s: bad line at %s", name, addr); bad++; continue; }
            for (size_t i = 0; i < vl / 2; i++) ((u8*)a)[i] = (u8)(hexval(val[2 * i]) << 4 | hexval(val[2 * i + 1]));
            lines++;
        }
        d1_log("[patch] applied: %s", name);
    }
    d1_log("[patch] %s: %d patches, %d lines written%s", path, blocks, lines, bad ? " (some lines skipped)" : "");
    free(x);
}
// ------------------------------------------------------------------------------------------
// Guards for crashes in the game's own code (found and documented by the Project Tiger /
// Project Tiger shadPS4 fork, d1_stability.cpp, build 56578). Each replaces one instruction with
// a jump to a few bytes of code near the eboot that check the pointer first.
static void put32(u8* p, s64 v) { s32 x = (s32)v; memcpy(p, &x, 4); }

// The Graphics Heartbeat thread reads a thread-local job-worker pointer that is null there and
// faults at eboot+0xFAAF4 (found with the shadPS4 fork's lab patch). The same fix as that patch's
// job-worker guard: the call at eboot+0xFAAE7 is redirected to a few bytes in padding that skip the
// access when the pointer is null. On unless D1_HEARTBEAT_GUARD=0; checks the original bytes first, so
// it does nothing when a D1_PATCHES file already carries the fix.
static void install_heartbeat_guard(void) {
    const char* e = getenv("D1_HEARTBEAT_GUARD");
    if (e && *e == '0') return;
    const u64 site = D1_IMAGE_SHIFT + 0x4FAAE7, cave = D1_IMAGE_SHIFT + 0x690992;
    static const u8 orig[13] = {0xE8, 0x34, 0x1A, 0x00, 0x00, 0x48, 0xC7, 0x45, 0xB0, 0xFF, 0xFF, 0xFF, 0xFF};
    static const u8 code[29] = {0xE8, 0x89, 0xBB, 0xE6, 0xFF, 0x48, 0x85, 0xC0, 0x74, 0x0D, 0x48, 0xC7, 0x45, 0xB0, 0xFF, 0xFF,
                                0xFF, 0xFF, 0xE9, 0x4B, 0xA1, 0xE6, 0xFF, 0xBB, 0x02, 0x00, 0x00, 0x00, 0xE9};
    static const u8 tail[4] = {0x43, 0xA3, 0xE6, 0xFF};
    static const u8 jmp[13] = {0xE9, 0xA6, 0x5E, 0x19, 0x00, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
    static const u8 pad[46] = {0x66, 0x66, 0x66, 0x66, 0x66, 0x2e, 0x0f, 0x1f, 0x84, 0, 0, 0, 0, 0, 0x90,
                               0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x2e, 0x0f, 0x1f, 0x84, 0, 0, 0, 0, 0, 0x90,
                               0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x2e, 0x0f, 0x1f, 0x84, 0, 0, 0, 0, 0};
    if (!d1_module_by_addr(site) || !d1_module_by_addr(cave + 45)) return;
    if (!memcmp((void*)site, jmp, 13)) return;  // already applied (by a patch file)
    if (memcmp((void*)site, orig, 13) || memcmp((void*)cave, pad, 46)) {
        d1_log("[guard] heartbeat guard not installed: the code at eboot+0xfaae7 (or the padding it jumps to) is not what build 56578 has");
        return;
    }
    memcpy((void*)cave, code, sizeof code);
    memcpy((void*)(cave + sizeof code), tail, sizeof tail);
    memcpy((void*)site, jmp, 13);
    d1_log("[guard] heartbeat guard installed at eboot+0xfaae7 (D1_HEARTBEAT_GUARD=0 to leave it out)");
}

// libc.prx's longjmp calls _sigprocmask(3, buf + 0x48, NULL) while its own two arguments are on the stack.
// Nothing here has signals, so the call does no work. In the #1393 crashes it came back with the stack 8 bytes
// off, and longjmp then returned to its value argument (address 1). The cause is not known; without the call it
// cannot happen. The font code uses longjmp for every glyph that needs more room.
static void install_longjmp_guard(void) {
    static const u8 before[] = {0x57, 0x56, 0x48, 0x89, 0xFA, 0x48, 0xC7, 0xC7, 0x03, 0x00, 0x00, 0x00,
                                0x48, 0x8D, 0x72, 0x48, 0x48, 0xC7, 0xC2, 0x00, 0x00, 0x00, 0x00, 0xE8};
    static const u8 nop5[] = {0x0F, 0x1F, 0x44, 0x00, 0x00}, after[] = {0x5E, 0x5F};
    u8* f = (u8*)export_find("lKEN2IebgJ0#libc");
    if (!f || memcmp(f, before, sizeof before) || memcmp(f + 28, after, sizeof after)) {
        d1_log("[guard] longjmp guard not installed: libc.prx's longjmp is not what build 56578 has");
        return;
    }
    memcpy(f + 23, nop5, sizeof nop5);
    d1_detour_track_code((u64)(f + 23), sizeof nop5);
}

static void install_guards(void) {
    const char* e = getenv("D1_SPARROW_GUARD");
    if (e && *e == '0') return;
    // eboot+0x7423DF `mov byte [r13+0xc],1` after the component lookup at 0x3090D0: summoning a
    // Sparrow can get r13 = 0 there. With a null r13 the byte goes to a scratch sink (r13 is not
    // read again before being overwritten), as the shadPS4 fork does.
    const u64 site = D1_EBOOT + 0x7423DF;
    static const u8 orig[5] = {0x41, 0xC6, 0x45, 0x0C, 0x01}, next[7] = {0x41, 0x8B, 0x87, 0xBC, 0x04, 0x00, 0x00};
    if (!d1_module_by_addr(site) || memcmp((void*)site, orig, 5) || memcmp((void*)(site + 5), next, 7)) {
        d1_log("[guard] Sparrow guard not installed: the code at eboot+0x7423df is not what build 56578 has");
        return;
    }
    u8* t = d1_near_alloc(site, 32);
    u8* sink = d1_near_rw_alloc(site, 32);
    if (!t || !sink) { d1_log("[guard] Sparrow guard not installed: no room near the eboot"); return; }
    memset(sink, 0, 32);
    u8 code[] = {0x4D, 0x85, 0xED,                    // test r13, r13
                 0x75, 0x07,                          // jnz +7
                 0x4C, 0x8D, 0x2D, 0, 0, 0, 0,        // lea r13, [rip + sink]
                 0x41, 0xC6, 0x45, 0x0C, 0x01,        // mov byte [r13+0xc], 1
                 0xE9, 0, 0, 0, 0};                   // jmp site + 5
    put32(code + 8, (s64)(sink - (t + 12)));
    put32(code + 18, (s64)(site + 5) - (s64)(u64)(t + 22));
    memcpy(t, code, sizeof code);
    u8 j[5] = {0xE9};
    put32(j + 1, (s64)(u64)t - (s64)(site + 5));
    memcpy((void*)site, j, 5);
    d1_detour_track_code(site, 5);
    d1_log("[guard] Sparrow guard installed at eboot+0x7423df (D1_SPARROW_GUARD=0 to leave it out)");
}

// ------------------------------------------------------------------------------------------
// The game's render resolution (F10 > Video, or D1_RESOLUTION from the launcher). Build 56578
// sizes its display buffers and full-screen render targets from a few constants; these are the
// places the Project Tiger shadPS4 fork changes (d1_video.cpp), with the memory pools grown to
// fit. Every place is checked for the shipped 1920x1080 value first; if any differs, nothing is
// changed. The game allocates these pools at boot, so the setting applies from the start.
static int res_put(u64 va, u64 want_old, u64 val, int bytes, int dry) {
    u8* p = (u8*)(D1_EBOOT + va);
    if (!d1_module_by_addr((u64)p) || !d1_module_by_addr((u64)p + bytes - 1)) return 0;
    u64 cur = 0;
    memcpy(&cur, p, bytes);
    if (cur != want_old) {
        if (dry) d1_log("[res] eboot+0x%lx holds 0x%lx, expected 0x%lx", va, cur, want_old);
        return 0;
    }
    if (!dry) memcpy(p, &val, bytes);
    return 1;
}
// The Director's map (found and fixed first in that fork, d1_video.cpp): most of it scales with the
// screen height, but the nodes for the Tower, the events and a few more are placed at plain 1080p
// pixels (eboot+0x9DEC60). x, then y, is in xmm0 on its way to the frame there.
static int g_render_w = 1920, g_render_h = 1080;
int d1_render_height(void) { return g_render_h; }
int d1_render_width(void) { return g_render_w; }
static void on_node(u64* r, float* x) { (void)r; x[0] = roundf(x[0] * (float)g_render_h / 1080.0f); }

static int res_all(u32 w, u32 h, u32 pool_mb, u32 arena_mb, int dry) {
    int ok = 1;
    // eboot+0x982310 takes the interface's 1080p layout for exactly 1920x1080 and the 720p one for
    // anything else: its four jumps (jne, jp, twice) go, so it is always the 1080p one
    ok &= res_put(0x982359, 0x1D75, 0x9090, 2, dry);
    ok &= res_put(0x98235B, 0x1B7A, 0x9090, 2, dry);
    ok &= res_put(0x98236A, 0x0C75, 0x9090, 2, dry);
    ok &= res_put(0x98236C, 0x0A7A, 0x9090, 2, dry);
    ok &= res_put(0x7ED1DC, 1920, w, 2, dry);  // clamp immediates
    ok &= res_put(0x7ED1E0, 1920, w, 2, dry);
    ok &= res_put(0x7ED202, 1080, h, 2, dry);
    ok &= res_put(0x7ED206, 1080, h, 2, dry);
    ok &= res_put(0x18DCC58, 1920, w, 2, dry);
    ok &= res_put(0x18DCC5C, 1080, h, 2, dry);
    ok &= res_put(0x7E40D6, 1920, w, 4, dry);  // display buffer allocation
    ok &= res_put(0x7E40E1, 1080, h, 4, dry);
    // a view is capped at 2048 a side ("cmp 2049; jb; mov 2048"): at 1440p the scene filled 80% of the width
    u32 vw = w > 2048 ? w : 2048, vh = h > 2048 ? h : 2048;
    ok &= res_put(0x82FBF5, 2049, vw + 1, 2, dry);
    ok &= res_put(0x82FBFC, 2048, vw, 2, dry);
    ok &= res_put(0x82FC03, 2049, vh + 1, 2, dry);
    ok &= res_put(0x82FC0A, 2048, vh, 2, dry);
    // the render-target size table: full, narrow (quarter width, full height), quarter and half
    // size entries; the shadow-map entries (9, 15..18) keep their sizes
    for (u32 slot = 0; slot < 20; slot++) {
        if (slot == 9 || (slot >= 15 && slot <= 18)) continue;
        int narrow = slot == 3 || slot == 4, quarter = slot == 5 || slot == 6 || slot == 14, half = slot == 7;
        u32 dx = narrow || quarter ? 4 : half ? 2 : 1, dy = quarter ? 4 : half ? 2 : 1;
        ok &= res_put(0x18DEA40 + slot * 0x1C + 0x14, 1920 / dx, w / dx, 4, dry);
        ok &= res_put(0x18DEA40 + slot * 0x1C + 0x18, 1080 / dy, h / dy, 4, dry);
    }
    ok &= res_put(0x81A8FA, (450u << 20) + 0x10000, ((u64)pool_mb << 20) + 0x10000, 4, dry);  // render-target pool
    ok &= res_put(0x81A921, 450u << 20, (u64)pool_mb << 20, 4, dry);
    ok &= res_put(0xB45A3, 2900ull << 20, (u64)arena_mb << 20, 4, dry);  // GPU memory arena
    // The shape of the picture the game's cameras are made for is a size of its own, 1280x720 (read by 0x7EDF80 alone, for 0x80F680, 0x80F730 and
    // 0x80FA46). From it the director widens the field of view itself: 0x8F0B32 takes the camera's as one for 16:9, keeps its height and works out the
    // width for the real shape, the weapon's too (0x8F0C98). So nothing else has to know.
    if (w * 9 != h * 16) {
        ok &= res_put(0x18DCC60, 1280, w, 4, dry);
        ok &= res_put(0x18DCC64, 720, h, 4, dry);
    }
    return ok;
}
#ifdef _WIN32
int d1_up_present(void);  // upscale.c: AMD's files are there
#endif
static void apply_resolution(void) {
    int fixed;
#ifdef _WIN32
    int sw, sh;
    if (d1w_screen(&sw, &sh) && d1_up_present()) d1_settings_screen(sw, sh);
#endif
    u32 h = (u32)d1_settings_display(), w = (u32)d1_settings_display_width();
    d1_settings_resolution(&fixed);
    if (w == 1920 && h == 1080) return;  // (a scene smaller than the display: d1scene.c)
    u32 pool = h > 1440 ? 1152 : 512, arena = h > 1440 ? 3600 : 2900;
    if (!res_all(w, h, pool, arena, 1)) {
        d1_log("[res] render resolution not changed: this eboot is not the one these places were found in (build 56578)");
        return;
    }
    res_all(w, h, pool, arena, 0);
    g_render_w = (int)w;
    g_render_h = (int)h;
    static const u8 store[] = {0xC5, 0xFA, 0x11, 0x85, 0x78, 0xFF, 0xFF, 0xFF};  // vmovss [rbp-0x88], xmm0
    int nodes = d1_detour(0x9DEDA3, store, sizeof store, on_node) && d1_detour(0x9DEE01, store, sizeof store, on_node);
    d1_log("[res] render resolution %ux%u from %s (render-target pool %u MB, GPU arena %u MB)%s", w, h, (int)h == d1_settings_resolution(&fixed) ? (fixed ? "the launcher (D1_RESOLUTION)" : "the settings") : "the settings or the screen's size",
           pool, arena, nodes ? "" : "; the Director's nodes keep their 1080p places");
}

// The game's physics (Havok) has 3 MB of its own (56578: eboot+0x211490), and stops the game when they are full: "havok out of memory
// and there's nothing to delete!" (0x211AC0). An area takes about 1.1 MB, the one next to it 1 MB more, and an area that is built again
// after a team wipe has been seen at 2.8 MB for a second, and past 3. What a PS4 has to save a PC has.
#define HAVOK_MB 8u
static void apply_physics_room(void) {
    int ok = 1;
    for (int dry = 1; dry >= 0 && ok; dry--) {
        ok &= res_put(0x2114A0, 3u << 20, HAVOK_MB << 20, 4, dry);  // what it is told it has
        ok &= res_put(0x2114BD, 3u << 20, HAVOK_MB << 20, 4, dry);  // what it is given
    }
    if (!ok) d1_log("[physics] its memory stays at 3 MB: this eboot is not the one these places were found in (build 56578)");
}

// The game holds the fireteam's privacy in its memory alone (56578: +0x838 of the object at eboot+0x274BFB0), sends it nowhere and makes it
// 1 as it builds that object (#1242). Its menu's choice (0x9EC244, in cl) is kept, and is put in right after that 1 (0x95421C).
static void on_privacy_chosen(u64* r, float* x) {
    (void)x;
    g_set.privacy = (u8)r[14];
    d1_settings_save();
}
static void on_privacy_made(u64* r, float* x) { (void)x; *(u32*)(r[1] + 0x838) = (u32)g_set.privacy; }
static void keep_privacy(void) {
    static const u8 chosen[] = {0x41, 0x88, 0x8F, 0x18, 0x01, 0x00, 0x00}, made[] = {0x66, 0x41, 0xC7, 0x87, 0x40, 0x08, 0x00, 0x00, 0xFF, 0xFF};
    if (!d1_detour(0x95421C, made, sizeof made, on_privacy_made) || !d1_detour(0x9EC244, chosen, sizeof chosen, on_privacy_chosen))
        d1_log("[settings] the fireteam's privacy is not kept: this eboot is not the one these places were found in (build 56578)");
}

#ifdef _WIN32
#define D1_PATH_SEP ";"   // drive letters contain a colon
#else
#define D1_PATH_SEP ":"
#endif
static void apply_patches(void) {
    const char* env = getenv("D1_PATCHES");
    if (!env || !*env) return;
    char* list = strdup(env);
    for (char* save = NULL, *p = strtok_r(list, D1_PATH_SEP, &save); p; p = strtok_r(NULL, D1_PATH_SEP, &save)) apply_patch_file(p);
    free(list);
}

static void protect_module(Module* m) {
    for (int s = 0; s < m->nsegs; s++) {
        int prot = 0;
        if (m->segs[s].prot & 4) prot |= PROT_READ;
        if (m->segs[s].prot & 2) prot |= PROT_WRITE;
        if (m->segs[s].prot & 1) prot |= PROT_EXEC | PROT_READ;
        u64 a = m->segs[s].addr & ~0xfffull;
        u64 e = align_up(m->segs[s].addr + m->segs[s].size, 0x1000);
        // keep the PS4 "write while loading" semantics simple: data segments stay RW
        if (mprotect((void*)a, e - a, prot)) d1_log("[link] mprotect failed for %s", m->name);
    }
}

// ------------------------------------------------------------------------------------------
// TLS
static u64 static_tls_size;
#define DTV_SLOTS (MAX_MODULES + 2)

Tcb* d1_tcb_create(void) {
    Module* main = &g_modules[0];
    u64 total = align_up(static_tls_size, 0x20) + 0x40;
    u8* a = aligned_alloc(64, align_up(total, 64));
    memset(a, 0, align_up(total, 64));
    Tcb* tcb = (Tcb*)(a + static_tls_size);
    tcb->self = tcb;
    tcb->canary = 0xDEADBEEF54321ABCull;
    u64* dtv = calloc(DTV_SLOTS + 2, sizeof(u64));
    dtv[0] = 1;
    dtv[1] = DTV_SLOTS;
    u8* dest = a + static_tls_size - main->tls_offset;
    if (main->tls_filesz) memcpy(dest, (void*)(main->base + main->tls_vaddr), main->tls_filesz);
    dtv[main->tls_modid + 1] = (u64)dest;
    tcb->dtv = dtv;
    return tcb;
}

#ifdef _WIN32
void d1_tcb_set(Tcb* tcb) { d1w_tcb_set(tcb); }
Tcb* d1_tcb_get(void) { return d1w_tcb_get(); }
#elif !defined(__APPLE__)  // there: mac/jit_glue.cpp
void d1_tcb_set(Tcb* tcb) {
    if (syscall(SYS_arch_prctl, ARCH_SET_GS, (unsigned long)tcb))
        die("arch_prctl(ARCH_SET_GS) failed: %s", strerror(errno));
}

Tcb* d1_tcb_get(void) {
    Tcb* t;
    __asm__ volatile("mov %%gs:0, %0" : "=r"(t));
    return t;
}
#endif

HLE(libkernel, __tls_get_addr)
void* hle___tls_get_addr(u64* idx) {
    Tcb* tcb = d1_tcb_get();
    u64 mod = idx[0], off = idx[1];
    if (mod + 1 >= DTV_SLOTS) die("__tls_get_addr: bad module %lu", mod);
    u8* p = (u8*)tcb->dtv[mod + 1];
    if (!p) {
        Module* m = NULL;
        for (int i = 0; i < g_num_modules; i++)
            if ((u64)g_modules[i].tls_modid == mod) m = &g_modules[i];
        if (!m) die("__tls_get_addr: no module with TLS id %lu", mod);
        p = aligned_alloc(64, align_up(m->tls_memsz ? m->tls_memsz : 64, 64));
        memset(p, 0, m->tls_memsz);
        if (m->tls_filesz) memcpy(p, (void*)(m->base + m->tls_vaddr), m->tls_filesz);
        tcb->dtv[mod + 1] = (u64)p;
    }
    return p + off;
}

// ------------------------------------------------------------------------------------------
// crash handler

// When the game stops itself, one thread writes the game's report (crash_info.txt: the reason) while the others trip over
// what is already taken down. Such a thread waits here, or it would end the process before the reason is written.
static _Atomic u64 game_reporter;  // 0: no report was begun
static _Atomic long game_report_at;
void d1_game_report_begun(void) { atomic_store(&game_report_at, mono_s()); atomic_store(&game_reporter, (u64)pthread_self()); }
static void wait_for_game_report(void) {
    u64 t = atomic_load(&game_reporter);
    if (!t || t == (u64)pthread_self() || mono_s() - atomic_load(&game_report_at) > 30) return;  // or it wrote one earlier and went on
    d1_log("thread \"%s\" fell while the game writes its own crash report: waiting up to 20 s for it", d1_thread_name());
    for (int i = 0; i < 20; i++) sleep(1);  // the game ends the process itself when its report is done
}
#ifdef _WIN32
int d1w_peek(u64 a, void* out, size_t n);  // win32.c: a read that cannot fault
int d1w_own(u64 addr);                     // win32.c: in d1native.exe itself
#define own_code(v) d1w_own(v)
static int stack_slot(const u64* p, int i, u64* v) {
    (void)i;
    u64 top;
    __asm__("movq %%gs:8, %0" : "=r"(top));   // NT_TIB.StackBase
    return (u64)(p + 1) <= top && d1w_peek((u64)p, v, 8);
}
#else
#define own_code(v) host_where(v, w, sizeof w)
// Any thread's stack, its top unknown: the kernel copies the slot, so an unmapped one ends the walk, not the process.
static int stack_slot(const u64* p, int i, u64* v) {
    struct iovec to = {v, 8}, from = {(void*)p, 8};
    if (process_vm_readv(getpid(), &to, 1, &from, 1, 0) == 8) return 1;
    if ((errno != EPERM && errno != ENOSYS) || i >= 512) return 0;
    *v = *p;  // the call is refused (a sandbox): read directly, 512 slots and no more
    return 1;
}
#endif
// A few frames, by scanning the stack for return addresses into code we can name. After 40, only the game's and our own,
// so a deep driver stack cannot hide who called it. Returns how many it printed.
static int print_stack(const u64* sp) {
    char w[96];
    u64 v;
    int shown = 0, read = 0;
    for (int i = 0; i < 2048; i++) {
        if (!stack_slot(sp + i, i, &v)) {
            if (read) break;
            // rsp itself is unreadable (a guard page): go on at the next page
            i = (int)(((((u64)(sp + i) | 0xfff) + 1) - (u64)sp + 7) / 8) - 1;
            continue;
        }
        read = 1;
        Module* m = d1_module_by_addr(v);
        if (m ? v > m->base + 0x10 : shown < 40 ? host_where(v, w, sizeof w) : own_code(v)) {
            d1_log("    stack[%d]: %s", i, where(v, w, sizeof w));
            shown++;
        }
    }
    return shown;
}
#ifdef _WIN32
int d1w_thread_desc(char* buf, int n);  // win32.c
void d1_crash_report(const char* what, u64 rip, u64 fault, u64 rsp, u64 rax, u64 rdi, u64 rsi, int code) {
    char w[96], w2[96];
    const char* note = "";
    end_within(30, 128 + code);
    wait_for_game_report();
    static atomic_int busy;   // a fault inside this handler must not start it again
    if (atomic_exchange(&busy, 1)) ending_already(128 + code);
    if (rip && d1_module_by_addr(rip) && *(u8*)rip == 0xCD && ((u8*)rip)[1] == 0x41)
        note = " (int 0x41: the game hit one of its own assert traps)";
    if (rip && d1_module_by_addr(rip) && *(u8*)rip == 0x0F && ((u8*)rip)[1] == 0x0B)
        note = " (ud2: the game stopped itself on purpose, see its crash report below)";
    d1_log("\n*** %s on thread \"%s\" at %s, fault address %s%s", what, d1_thread_name(),
           where(rip, w, sizeof w), where(fault, w2, sizeof w2), note);
    d1_log("    rsp=0x%llx rax=0x%llx rdi=0x%llx rsi=0x%llx", (unsigned long long)rsp, (unsigned long long)rax,
           (unsigned long long)rdi, (unsigned long long)rsi);
    print_stack((const u64*)rsp);
    // last: Windows allocates the string, which a broken heap may not survive, and the stack is already out by then
    char desc[64];
    if (d1w_thread_desc(desc, sizeof desc)) d1_log("    thread name: \"%s\"", desc);
    d1_exit_summary(128 + code);
}
void d1_install_altstack(void) {}
static void install_crash_handler(void) { d1w_install_crash_handler(); }
#else
#ifdef __APPLE__
static void crash_handler(int sig, siginfo_t* si, void* uctx) {
    if (d1m_fault(sig, uctx)) return;
    u64* r;
    u64 rip = d1m_fault_regs(uctx, &r), pc = ((ucontext_t*)uctx)->uc_mcontext->__ss.__pc;
    if (rip && (sig == SIGSEGV || sig == SIGBUS) && d1_guard_fault(rip, &r[0])) return;
    end_within(30, 128 + sig);
    wait_for_game_report();
    char w[96], w2[96];
    d1_log("\n*** %s in thread \"%s\" at %s, fault address %s", strsignal(sig), d1_thread_name(),
           where(rip ? rip : pc, w, sizeof w), where((u64)si->si_addr, w2, sizeof w2));
    d1m_fault_log(uctx);
    print_stack((const u64*)(rip ? r[4] : ((ucontext_t*)uctx)->uc_mcontext->__ss.__sp));
    d1_exit_summary(128 + sig);
}
#else
static void crash_handler(int sig, siginfo_t* si, void* uctx) {
    ucontext_t* uc = uctx;
    u64 rip = uc->uc_mcontext.gregs[REG_RIP];
    if ((sig == SIGSEGV || sig == SIGBUS) && d1_guard_fault(rip, (u64*)&uc->uc_mcontext.gregs[REG_RAX])) return;
    end_within(30, 128 + sig);
    wait_for_game_report();
    char w[96], w2[96];
    const char* what = "";
    if (sig == SIGSEGV && rip && *(u8*)rip == 0xCD && ((u8*)rip)[1] == 0x41)
        what = " (int 0x41: the game hit one of its own assert traps)";
    if (sig == SIGILL && rip && *(u8*)rip == 0x0F && ((u8*)rip)[1] == 0x0B)
        what = " (ud2: the game stopped itself on purpose, see its crash report below)";
    char tname[32] = "?";
    pthread_getname_np(pthread_self(), tname, sizeof tname);
    d1_log("\n*** %s in thread \"%s\" at %s, fault address %s%s", strsignal(sig), tname,
           where(rip, w, sizeof w), where((u64)si->si_addr, w2, sizeof w2), what);
    d1_log("    rsp=0x%llx rax=0x%llx rdi=0x%llx rsi=0x%llx", uc->uc_mcontext.gregs[REG_RSP],
           uc->uc_mcontext.gregs[REG_RAX], uc->uc_mcontext.gregs[REG_RDI], uc->uc_mcontext.gregs[REG_RSI]);
    print_stack((const u64*)uc->uc_mcontext.gregs[REG_RSP]);
    d1_exit_summary(128 + sig);
}

#endif
void d1_install_altstack(void) {
    stack_t ss = {.ss_sp = malloc(1 << 16), .ss_size = 1 << 16, .ss_flags = 0};
    sigaltstack(&ss, NULL);
}

static void install_crash_handler(void) {
    struct sigaction sa = {0};
    sa.sa_sigaction = crash_handler;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    int sigs[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP, SIGABRT};
    for (unsigned i = 0; i < sizeof sigs / sizeof *sigs; i++) sigaction(sigs[i], &sa, NULL);
    d1_install_altstack();
}
#endif

// ------------------------------------------------------------------------------------------
// summary
#include <dirent.h>
// Destiny writes its own crash report (with a "halt information" reason) to
// /temp0/temp/crash_folder/orbis/<folder>/crash_info.txt. Show the newest one.
static int show_game_crash_report(void) {  // 1: a damaged package ended the game
    const char* halt = (const char*)(D1_EBOOT + 0x274412C);  // build 56578: why the game halted itself, also when it wrote no report
    int package = 0;
    if (d1_module_by_addr((u64)halt) && *halt) {
        d1_log("the game halted itself: %.1023s", halt);
        package = strstr(halt, "package registration failed") && *d1_bad_package();
    }
    char dir[4200];
    snprintf(dir, sizeof dir, "%s/temp0/temp/crash_folder/orbis", g_userdir);
    DIR* d = opendir(dir);
    if (!d) return package;
    char best[256] = "";
    struct dirent* de;
    while ((de = readdir(d)))
        if (!strncmp(de->d_name, "crash_folder_", 13) && strcmp(de->d_name, best) > 0)
            snprintf(best, sizeof best, "%s", de->d_name);
    closedir(d);
    if (!best[0]) return package;
    char path[4600];
    snprintf(path, sizeof path, "%s/%s/crash_info.txt", dir, best);
    struct stat st;
    if (stat(path, &st) || time(NULL) - st.st_mtime > 600) return package; // only this run's report
    FILE* f = fopen(path, "r");
    if (!f) return package;
    char line[512];
    int in_halt = 0;
    d1_log("game crash report (%s), written %ld s ago:", best, (long)(time(NULL) - st.st_mtime));
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\n")] = 0;
        if (!strncmp(line, "halt", 4)) in_halt = 1;
        if (in_halt && line[0]) d1_log("  %s", line);
    }
    fclose(f);
    return package;
}

void d1_gpu_summary(void);
static int cmp_stub(const void* a, const void* b) {
    unsigned ca = atomic_load(&((const StubInfo*)a)->calls), cb = atomic_load(&((const StubInfo*)b)->calls);
    return ca < cb ? 1 : ca > cb ? -1 : 0;
}

#ifdef D1_PGO_GEN
// The profile-gathering build (build-win.ps1 -Pgo gen, make PGO=gen). The game is ended by _exit or from
// outside, so libgcov's at-exit write never happens: write on a timer and on a normal exit.
void __gcov_dump(void);
void __gcov_reset(void);
static void pgo_flush(void) {
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&lock);
    __gcov_dump();   // adds to the counts already in the files,
    __gcov_reset();  // so start the next interval from zero
    pthread_mutex_unlock(&lock);
}
static void* pgo_thread(void* a) {
    unsigned secs = (unsigned)(uintptr_t)a;
    for (;;) {
        sleep(secs);
        pgo_flush();
        d1_log("[pgo] profile written");
    }
    return NULL;
}
static void pgo_start(void) {
    const char* e = getenv("D1_PGO_FLUSH_SECS");  // default 20; 0 = only at exit
    int secs = e ? atoi(e) : 20;
    pthread_t t;
    if (secs > 0 && !pthread_create(&t, NULL, pgo_thread, (void*)(uintptr_t)secs)) pthread_detach(t);
}
#endif

void d1_exit_summary(int code) {
    static atomic_int once;
    if (atomic_exchange(&once, 1)) ending_already(code);
    end_within(5, code);
    int package = show_game_crash_report();  // first: the rest may wait for a lock the fallen thread holds
    if (code < 128) d1_input_rumble_stop();  // not from a crash handler
    if (code < 128) d1_discord_stop();
#ifdef __APPLE__
    { void d1m_translate_save(void); d1m_translate_save(); }
#endif
    d1_render_summary();
    if (code < 128) { void d1_draw_save_pipelines(void); d1_draw_save_pipelines(); }
    StubInfo* copy = malloc(sizeof(StubInfo) * (num_stubs ? num_stubs : 1));
    memcpy(copy, stubs, sizeof(StubInfo) * num_stubs);
    qsort(copy, num_stubs, sizeof(StubInfo), cmp_stub);
    int called = 0;
    for (int i = 0; i < num_stubs; i++) called += atomic_load(&copy[i].calls) > 0;
    d1_log("\n==== d1native summary (exit code %d) ====", code);
    d1_gpu_summary();
    d1_log("unimplemented functions called: %d of %d stubbed imports", called, num_stubs);
    for (int i = 0; i < num_stubs; i++) {
        unsigned c = atomic_load(&copy[i].calls);
        if (!c) break;
        d1_log("  %8u  %s::%s", c, copy[i].lib, copy[i].name ? copy[i].name : copy[i].nid);
    }
    if (package) {  // everything else is done: time to read it
        char text[400];
        snprintf(text, sizeof text, "Destiny had to close: the game file %s (in the packages folder) is damaged.\n\n"
                 "Copy this file again from your own copy of the game, then start Destiny again.", d1_bad_package());
        d1_log("[run] %s", text);
        atomic_store(&end_at, mono_s() + 120);
        d1_error_box(text);
    }
    if (g_report) fclose(g_report);
    g_report = NULL;
#ifdef D1_PGO_GEN
    if (code < 128) pgo_flush();  // not from a crash handler
#endif
    d1_end_process(code);
}

// ------------------------------------------------------------------------------------------
// TSC
static u64 tsc_freq;
u64 d1_tsc_freq(void) { return tsc_freq; }
static void measure_tsc(void) {
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC_RAW, &a);
    u64 t0 = __rdtsc();
    struct timespec d = {0, 100000000};
    nanosleep(&d, NULL);
    clock_gettime(CLOCK_MONOTONIC_RAW, &b);
    u64 t1 = __rdtsc();
    double secs = (b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) / 1e9;
    tsc_freq = (u64)((t1 - t0) / secs);
    // round to the nearest MHz to keep it stable between runs
    tsc_freq = (tsc_freq + 500000) / 1000000 * 1000000;
}

// ------------------------------------------------------------------------------------------
// entry
typedef struct {
    int argc;
    u32 pad;
    const char* argv[33];
    u64 entry_addr;
} EntryParams;
static EntryParams entry_params;

static PS4_SYSV_ABI void program_exit_func(void) { d1_log("[run] game called its exit function"); }

static u64 root_frame[2]; // {saved rbp 0, return address 0}: where the game's stack walks stop

__attribute__((noreturn)) static void run_main_entry(EntryParams* params) {
#ifdef __APPLE__
    (void)root_frame;
    d1m_run_main(params->entry_addr, params, program_exit_func);
#else
    __asm__ volatile("movq %3, %%rbp\n"
                     "andq $-16, %%rsp\n"
                     "subq $8, %%rsp\n"
                     "pushq 8(%1)\n"
                     "pushq 0(%1)\n"
                     "movq %1, %%rdi\n"
                     "movq %2, %%rsi\n"
                     "jmp *%0\n"
                     :
                     : "r"(params->entry_addr), "r"(params), "r"(program_exit_func), "r"(root_frame)
                     : "rax", "rsi", "rdi", "memory");
    __builtin_unreachable();
#endif
}


static volatile int g_game_running = 1;

static void* status_thread(void* a) {
    pthread_setname_np(pthread_self(), "d1:status");
    d1_status_line(); // prime the fps counter
    for (;;) {
        sleep(5);
        if (g_verbose >= 1) d1_log("[status] %s", d1_status_line() + strlen("Destiny (d1native) | "));
    }
    return NULL;
}

static void* game_main(void* arg) {
    (void)arg;
    d1_install_altstack();
    Tcb* tcb = d1_tcb_create();
    d1_tcb_set(tcb);
    d1_thread_adopt_main("Game:Main");
    d1_guest_fp();
    for (int i = 1; i < g_num_modules; i++) {
        Module* m = &g_modules[i];
        char w[96];
        d1_log("[run] starting %s (module_start at %s)", m->name, where(m->init_addr, w, sizeof w));
        s32 r = (s32)d1_call_guest((void*)m->init_addr, 0, 0, 0);
        d1_log("[run] %s module_start returned %d", m->name, r);
    }
    if (getenv("D1_STOP_AFTER_INIT")) {   // bring-up: stop once both module_start calls have returned
        d1_log("[run] D1_STOP_AFTER_INIT: not entering the game");
        d1_exit_summary(0);
    }
    entry_params.argc = 1;
    entry_params.argv[0] = "eboot.bin";
    entry_params.entry_addr = g_modules[0].entry;
    char w[96];
    d1_log("[run] jumping to the game's entry point %s", where(g_modules[0].entry, w, sizeof w));
    run_main_entry(&entry_params);
    g_game_running = 0;
}

// ------------------------------------------------------------------------------------------
static void usage(void) {
    fprintf(stderr,
            "usage: d1native <game-dir> [user-dir]\n"
            "  game-dir: the folder with eboot.bin, sce_module/ and the game's data (your own copy)\n"
            "            set D1_BASE=<dir> if the base game's files are in a separate folder\n"
            "  user-dir: writable folder for /data, /temp0, /download0, saves\n"
            "            (default ~/.local/share/d1native)\n"
            "env: D1_VERBOSE=2 logs every call, D1_TIMEOUT=<seconds> stops the run after that long\n");
    exit(2);
}

static void* watchdog(void* arg) {
    sleep((unsigned)(uintptr_t)arg);
    d1_log("[run] D1_TIMEOUT reached");
    d1_exit_summary(0);
}

void d1_hle_init(void);
void d1_gpu_summary(void);

#ifdef _WIN32
// Started in the emulator's place by Start-D1ContainedBoot.ps1 (the launcher's "Run without the emulator" option) as
// "<exe> [-p PATCH | -i] -g BASE\eboot.bin". The patch is D1_PATCHES; the game is the update beside the base (BASE-UPDATE,
// else BASE-patch, where the emulator finds it) with the base as D1_BASE. The log goes where the boot reads the emulator's
// (<exe folder>\user\log\shad_log.txt). D1_NET_CONTAINED (the relay's host side) becomes D1_NET_REDIRECT, and the boot's
// gate, the emulator's confirmation line, is written once that is so. Returns the game folder, or NULL when not started so.
static const char* emu_style_start(int argc, char** argv) {
    const char *patch = NULL, *game = NULL;
    for (int i = 1; i + 1 < argc; i++) {
        if (!strcmp(argv[i], "-p")) patch = argv[++i];
        else if (!strcmp(argv[i], "-g")) game = argv[++i];
    }
    if (!game) return NULL;
    static char base[4096], upd[4120], logf[4200];
    snprintf(base, sizeof base, "%s", game);
    char* cut = strrchr(base, '\\');
    char* cut2 = strrchr(base, '/');
    if (cut2 > cut) cut = cut2;
    if (cut) *cut = 0;
    const char* const names[] = {"-UPDATE", "-patch", ""};
    for (int i = 0; i < 3; i++) {
        snprintf(upd, sizeof upd, "%s%s/eboot.bin", base, names[i]);
        int found = access(upd, 0) == 0;
        snprintf(upd, sizeof upd, "%s%s", base, names[i]);
        if (found) break;
    }
    _putenv_s("D1_BASE", base);
    if (patch && !getenv("D1_PATCHES")) _putenv_s("D1_PATCHES", patch);
    snprintf(logf, sizeof logf, "%s", _pgmptr);
    cut = strrchr(logf, '\\');
    if (cut) *cut = 0;
    size_t n = strlen(logf);
    snprintf(logf + n, sizeof logf - n, "/user");
    mkdir(logf, 0755);
    n = strlen(logf);
    snprintf(logf + n, sizeof logf - n, "/log");
    mkdir(logf, 0755);
    n = strlen(logf);
    snprintf(logf + n, sizeof logf - n, "/shad_log.txt");
    if (freopen(logf, "w", stderr)) {
        _dup2(_fileno(stderr), _fileno(stdout));
        setvbuf(stdout, NULL, _IONBF, 0);
    }
    const char* host = getenv("D1_NET_CONTAINED");
    if (host && *host) {
        if (!getenv("D1_NET_REDIRECT")) _putenv_s("D1_NET_REDIRECT", host);
        if (d1_net_moved_init()) die("D1_NET_MOVED_PORTS is not P=Q[,P=Q...] (ports 1-65535, up to 16, none twice)");
        d1_log("D1 contained network: %s -> %s", getenv("D1_GUEST_IP") ? getenv("D1_GUEST_IP") : "10.77.0.2", host);
    }
    return upd;
}
#endif

int main(int argc, char** argv) {
#ifdef _WIN32
    const char* emu_game = emu_style_start(argc, argv);
    if (emu_game) { argc = 2; argv[1] = (char*)emu_game; }
    d1w_timer_init();
#endif
    if (argc < 2) usage();
    g_app0 = realpath(argv[1], NULL);
    if (!g_app0) die("cannot open %s", argv[1]);
    static char udir[4096];
    if (argc > 2) {
        snprintf(udir, sizeof udir, "%s", argv[2]);
    } else {
#ifdef _WIN32
        const char* home = getenv("LOCALAPPDATA");
        snprintf(udir, sizeof udir, "%s/d1native", home ? home : ".");
#else
        const char* home = getenv("HOME");
        snprintf(udir, sizeof udir, "%s/.local/share/d1native", home ? home : ".");
#endif
    }
    mkdir(udir, 0755);
    g_userdir = udir;
    if (getenv("D1_VERBOSE")) g_verbose = atoi(getenv("D1_VERBOSE"));
    if (getenv("D1_HLE_TRACE") && atoi(getenv("D1_HLE_TRACE"))) { hle_trace_on = 1; d1_log("[trace] HLE call tracing on: each X press reports the system calls it set off"); }
    if (getenv("D1_BASE")) g_base = realpath(getenv("D1_BASE"), NULL);
#ifdef _WIN32
    // the sources build paths with '/': make the host paths use it too
    for (char* c = (char*)g_app0; *c; c++) if (*c == '\\') *c = '/';
    for (char* c = (char*)g_base; c && *c; c++) if (*c == '\\') *c = '/';
    for (char* c = udir; *c; c++) if (*c == '\\') *c = '/';
    _set_fmode(_O_BINARY);
#endif
    char rpath[4200];
    snprintf(rpath, sizeof rpath, "%s/d1native-report.txt", udir);
    g_report = fopen(rpath, "w");

    stub_code = mmap(NULL, MAX_STUBS * 32, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    measure_tsc();
    d1_log("d1native: game dir %s, user dir %s, TSC %.3f GHz", g_app0, g_userdir, tsc_freq / 1e9);

    struct { const char* rel; u64 base; } plan[] = {
        {"eboot.bin", D1_EBOOT},
        {"sce_module/libSceFios2.prx", D1_FIOS},
        {"sce_module/libc.prx", D1_LIBC},
    };
    int next_tls = 1;
    for (unsigned i = 0; i < sizeof plan / sizeof *plan; i++) {
        char path[4200];
        snprintf(path, sizeof path, "%s/%s", g_app0, plan[i].rel);
        if (access(path, R_OK) && g_base) // an update folder often has no sce_module/
            snprintf(path, sizeof path, "%s/%s", g_base, plan[i].rel);
        Module* m = &g_modules[g_num_modules];
        m->id = g_num_modules++;
        load_module(m, path, plan[i].base);
        if (m->tls_memsz || i == 0) m->tls_modid = next_tls++;
        d1_log("[load] %-16s at 0x%09lx size 0x%lx, %lu relocations, TLS id %d", m->name, m->base,
               m->size, (m->rela_size + m->jmprel_size) / 24, m->tls_modid);
    }
    g_procparam = g_modules[0].procparam;
    g_modules[0].tls_offset = g_modules[0].tls_memsz;
    static_tls_size = g_modules[0].tls_offset;

    for (int i = 0; i < g_num_modules; i++) collect_exports(&g_modules[i]);
    d1_hle_init();
    for (int i = 0; i < g_num_modules; i++) {
        Module* m = &g_modules[i];
        relocate_table(m, m->rela, m->rela_size);
        relocate_table(m, m->jmprel, m->jmprel_size);
    }
    d1_log("[link] imports bound: %d to native HLE, %d to game modules, %d to logging stubs (%d unique), %d data blocks",
           resolved_hle, resolved_export, resolved_stub, num_stubs, resolved_obj);
#ifndef __APPLE__  // there the translator reads fs
    for (int i = 0; i < g_num_modules; i++) {
        int n = patch_tls_reads(&g_modules[i]);
        if (n) d1_log("[link] %s: %d TLS reads rewritten fs -> gs", g_modules[i].name, n);
    }
#endif
    apply_patches();
    install_heartbeat_guard();
    install_longjmp_guard();
    install_guards();
    d1_settings_load();
    apply_resolution();
    apply_physics_room();
    keep_privacy();
    d1_scene_boot();
    { int fixed; d1_scene_want(d1_settings_resolution(&fixed)); }
    d1_upscale_boot();
    d1_guards_install();
    d1_rate_boot();
#ifdef __APPLE__
    extern void d1m_gpu_awake_start(void);
    d1m_gpu_awake_start();  // mac/gpu_awake.m
    extern void d1m_hitch_start(void);
    d1m_hitch_start();  // mac/hitch.c
#endif
    d1_precomp_boot();
    d1_jobs_boot();
    d1_tele_install();
    d1_mouse_install();  // after it: which look path depends on whether interpolation came up
    d1_prompts_install();
    d1_ammo_install();
    d1_sparrow_install();
    d1_damage_install();
    d1_shadnet_start();
    d1_discord_start();
    if (stub_code) {
        __builtin___clear_cache((char*)stub_code, (char*)stub_code + (size_t)num_stubs * 32);
        if (mprotect(stub_code, MAX_STUBS * 32, PROT_READ | PROT_EXEC)) die("failed to seal stub page (W^X)");
    }
    if (hle_thunks) {
        __builtin___clear_cache((char*)hle_thunks, (char*)hle_thunks + 4096 * 32);
        if (mprotect(hle_thunks, 4096 * 32, PROT_READ | PROT_EXEC)) die("failed to seal trace thunk page (W^X)");
    }
    for (int i = 0; i < g_num_modules; i++) protect_module(&g_modules[i]);
    if (d1_detour_seal() != 0) die("failed to seal detour pages (W^X)");
    end_watch_start();
    install_crash_handler();
#ifdef D1_PGO_GEN
    pgo_start();
#endif
    if (getenv("D1_TIMEOUT")) {
        pthread_t wd;
        pthread_create(&wd, NULL, watchdog, (void*)(uintptr_t)atoi(getenv("D1_TIMEOUT")));
        pthread_detach(wd);
    }

    // run the game's main thread with the stack size it asks for (at least 8 MiB)
    u64 stack = 8u << 20;
    if (g_procparam) {
        u32* want = *(u32**)(g_procparam + 0x30);
        if (want && *want > stack) stack = *want;
    }
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, stack);
    d1_input_check();
#ifdef __APPLE__
    { void d1m_translate_ahead(const char*); d1m_translate_ahead(g_userdir); }
#endif
    pthread_t t;
    pthread_create(&t, &attr, game_main, NULL);
    pthread_t st;
    pthread_create(&st, NULL, status_thread, NULL);
    pthread_detach(st);
    // The main thread runs the window/input loop (SDL wants that); without SDL it just waits.
    if (!d1_input_loop(&g_game_running)) pthread_join(t, NULL);
    d1_exit_summary(0);
}
