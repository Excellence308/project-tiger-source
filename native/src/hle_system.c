// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: small system libraries (libc-internal, user service, system service, pad, rwlocks).
#define _GNU_SOURCE
#include <pthread.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "d1.h"

// ==========================================================================================
// libSceLibcInternal: same x86-64 SysV ABI and struct tm layout as glibc, so forward directly
// The Guardian name the game signs in as. Project Tiger's servers key the account (and its progress, unlocks
// and what the Director lets you launch) on it, so it must be the same name the launcher gives the emulator:
// D1_USER_NAME (set by d1native-emu.sh from D1_PLAYER_NAME or the emulator's users.json), else D1Guardian,
// the launcher's own default. 3 to 16 letters, digits, _ or -.
const char* d1_user_name(void) {
    static char name[17];
    if (!name[0]) {
        const char* n = getenv("D1_USER_NAME");
        if (!n || !*n) n = getenv("D1_PLAYER_NAME");  // the launcher's own name for it (the contained boot passes it on)
        size_t len = n ? strlen(n) : 0;
        int ok = len >= 3 && len <= 16;
        for (size_t i = 0; ok && i < len; i++)
            ok = (n[i] >= 'a' && n[i] <= 'z') || (n[i] >= 'A' && n[i] <= 'Z') || (n[i] >= '0' && n[i] <= '9') || n[i] == '_' || n[i] == '-';
        snprintf(name, sizeof name, "%s", ok ? n : "D1Guardian");
    }
    return name;
}
HLE(libSceLibcInternal, memcpy)
void* li_memcpy(void* d, const void* s, size_t n) { return memcpy(d, s, n); }
HLE(libSceLibcInternal, memset)
void* li_memset(void* d, int c, size_t n) { return memset(d, c, n); }
HLE(libSceLibcInternal, malloc)
void* li_malloc(size_t n) { return malloc(n); }
HLE(libSceLibcInternal, free)
void li_free(void* p) { free(p); }
#ifdef _WIN32
// On Windows the guest passes SysV x86-64 LP64 variadic arguments (__builtin_sysv_va_list),
// which the Win64 CRT's vsnprintf cannot consume directly. Walk the format string, pull each
// argument via __builtin_va_arg on __builtin_sysv_va_list (mapping LP64 %l to LLP64 %ll), and
// format each conversion specifier with the host snprintf.
static void sysv_emit(char* dst, size_t cap, size_t* total, const char* s, size_t n) {
    if (dst && cap > 1 && *total < cap - 1) {
        size_t avail = (cap - 1) - *total;
        size_t take = n < avail ? n : avail;
        memcpy(dst + *total, s, take);
    }
    *total += n;
}

static int sysv_vsnprintf(char* dst, size_t cap, const char* fmt, __builtin_sysv_va_list ap) {
    if (!fmt) {
        if (dst && cap) dst[0] = 0;
        return 0;
    }
    size_t total = 0;
    const char* p = fmt;
    while (*p) {
        if (*p != '%') {
            const char* start = p;
            while (*p && *p != '%') p++;
            sysv_emit(dst, cap, &total, start, (size_t)(p - start));
            continue;
        }
        p++; // skip '%'
        if (*p == '%') {
            sysv_emit(dst, cap, &total, "%", 1);
            p++;
            continue;
        }
        char spec[64];
        size_t sp = 0;
        spec[sp++] = '%';
        // flags
        while (*p == '-' || *p == '+' || *p == ' ' || *p == '#' || *p == '0') {
            if (sp < sizeof spec - 16) spec[sp++] = *p;
            p++;
        }
        // width
        if (*p == '*') {
            int w = __builtin_va_arg(ap, int);
            if (w < 0) {
                if (sp < sizeof spec - 16) spec[sp++] = '-';
                w = -w;
            }
            sp += (size_t)snprintf(spec + sp, sizeof spec - sp - 12, "%d", w);
            p++;
        } else {
            while (*p >= '0' && *p <= '9') {
                if (sp < sizeof spec - 16) spec[sp++] = *p;
                p++;
            }
        }
        // precision
        if (*p == '.') {
            p++;
            if (*p == '*') {
                int pr = __builtin_va_arg(ap, int);
                if (pr >= 0) sp += (size_t)snprintf(spec + sp, sizeof spec - sp - 12, ".%d", pr);
                p++;
            } else {
                if (sp < sizeof spec - 16) spec[sp++] = '.';
                while (*p >= '0' && *p <= '9') {
                    if (sp < sizeof spec - 16) spec[sp++] = *p;
                    p++;
                }
            }
        }
        // length modifier (note: PS4 SysV LP64 has 64-bit long, Windows LLP64 has 32-bit long)
        enum { LEN_DEF, LEN_HH, LEN_H, LEN_LL, LEN_LD } len = LEN_DEF;
        if (p[0] == 'h' && p[1] == 'h') { len = LEN_HH; p += 2; }
        else if (p[0] == 'h') { len = LEN_H; p += 1; }
        else if (p[0] == 'l' && p[1] == 'l') { len = LEN_LL; p += 2; }
        else if (p[0] == 'l' || p[0] == 'z' || p[0] == 't' || p[0] == 'j') { len = LEN_LL; p += 1; }
        else if (p[0] == 'L') { len = LEN_LD; p += 1; }
        if (!*p) break;
        char conv = *p++;

        if (conv == 'n') {
            if (len == LEN_LL) { long long* np = __builtin_va_arg(ap, long long*); if (np) *np = (long long)total; }
            else if (len == LEN_H) { short* np = __builtin_va_arg(ap, short*); if (np) *np = (short)total; }
            else if (len == LEN_HH) { signed char* np = __builtin_va_arg(ap, signed char*); if (np) *np = (signed char)total; }
            else { int* np = __builtin_va_arg(ap, int*); if (np) *np = (int)total; }
            continue;
        }
        // Emit normalized length modifier for Win64 snprintf
        if (conv == 'd' || conv == 'i' || conv == 'u' || conv == 'o' || conv == 'x' || conv == 'X') {
            if (len == LEN_LL) { spec[sp++] = 'l'; spec[sp++] = 'l'; }
            else if (len == LEN_H) { spec[sp++] = 'h'; }
            else if (len == LEN_HH) { spec[sp++] = 'h'; spec[sp++] = 'h'; }
        } else if (len == LEN_LD) {
            spec[sp++] = 'L';
        }
        spec[sp++] = conv;
        spec[sp] = 0;

        char stack_buf[512];
        char* out_buf = stack_buf;
        int need = 0;
        switch (conv) {
        case 'd': case 'i':
            if (len == LEN_LL) {
                long long v = __builtin_va_arg(ap, long long);
                need = snprintf(stack_buf, sizeof stack_buf, spec, v);
                if (need >= (int)sizeof stack_buf) { out_buf = malloc((size_t)need + 1); if (out_buf) snprintf(out_buf, (size_t)need + 1, spec, v); }
            } else {
                int v = __builtin_va_arg(ap, int);
                need = snprintf(stack_buf, sizeof stack_buf, spec, v);
                if (need >= (int)sizeof stack_buf) { out_buf = malloc((size_t)need + 1); if (out_buf) snprintf(out_buf, (size_t)need + 1, spec, v); }
            }
            break;
        case 'u': case 'o': case 'x': case 'X':
            if (len == LEN_LL) {
                unsigned long long v = __builtin_va_arg(ap, unsigned long long);
                need = snprintf(stack_buf, sizeof stack_buf, spec, v);
                if (need >= (int)sizeof stack_buf) { out_buf = malloc((size_t)need + 1); if (out_buf) snprintf(out_buf, (size_t)need + 1, spec, v); }
            } else {
                unsigned int v = __builtin_va_arg(ap, unsigned int);
                need = snprintf(stack_buf, sizeof stack_buf, spec, v);
                if (need >= (int)sizeof stack_buf) { out_buf = malloc((size_t)need + 1); if (out_buf) snprintf(out_buf, (size_t)need + 1, spec, v); }
            }
            break;
        case 'f': case 'F': case 'e': case 'E': case 'g': case 'G': case 'a': case 'A':
            if (len == LEN_LD) {
                long double v = __builtin_va_arg(ap, long double);
                need = snprintf(stack_buf, sizeof stack_buf, spec, v);
                if (need >= (int)sizeof stack_buf) { out_buf = malloc((size_t)need + 1); if (out_buf) snprintf(out_buf, (size_t)need + 1, spec, v); }
            } else {
                double v = __builtin_va_arg(ap, double);
                need = snprintf(stack_buf, sizeof stack_buf, spec, v);
                if (need >= (int)sizeof stack_buf) { out_buf = malloc((size_t)need + 1); if (out_buf) snprintf(out_buf, (size_t)need + 1, spec, v); }
            }
            break;
        case 'c': {
            int v = __builtin_va_arg(ap, int);
            need = snprintf(stack_buf, sizeof stack_buf, spec, v);
            if (need >= (int)sizeof stack_buf) { out_buf = malloc((size_t)need + 1); if (out_buf) snprintf(out_buf, (size_t)need + 1, spec, v); }
            break;
        }
        case 's': {
            const char* v = __builtin_va_arg(ap, const char*);
            if (!v) v = "(null)";
            need = snprintf(stack_buf, sizeof stack_buf, spec, v);
            if (need >= (int)sizeof stack_buf) { out_buf = malloc((size_t)need + 1); if (out_buf) snprintf(out_buf, (size_t)need + 1, spec, v); }
            break;
        }
        case 'p': {
            void* v = __builtin_va_arg(ap, void*);
            need = snprintf(stack_buf, sizeof stack_buf, spec, v);
            if (need >= (int)sizeof stack_buf) { out_buf = malloc((size_t)need + 1); if (out_buf) snprintf(out_buf, (size_t)need + 1, spec, v); }
            break;
        }
        default:
            stack_buf[0] = conv;
            need = 1;
            break;
        }
        if (need > 0 && out_buf) sysv_emit(dst, cap, &total, out_buf, (size_t)need);
        if (out_buf && out_buf != stack_buf) free(out_buf);
    }
    if (dst && cap > 0) dst[total < cap - 1 ? total : cap - 1] = 0;
    return (int)total;
}

typedef __builtin_sysv_va_list GuestVaList;
#else
typedef va_list GuestVaList;
#endif

HLE(libSceLibcInternal, vsnprintf)
int li_vsnprintf(char* b, size_t n, const char* f, GuestVaList ap) {
#ifdef _WIN32
    return sysv_vsnprintf(b, n, f, ap);
#else
    return vsnprintf(b, n, f, ap);
#endif
}
HLE(libSceLibcInternal, vprintf)
int li_vprintf(const char* f, GuestVaList ap) {
#ifdef _WIN32
    char stack_buf[4096];
    __builtin_sysv_va_list ap2;
    __builtin_sysv_va_copy(ap2, ap);
    int need = sysv_vsnprintf(stack_buf, sizeof stack_buf, f, ap);
    if (need < (int)sizeof stack_buf) {
        __builtin_sysv_va_end(ap2);
        if (need > 0) fwrite(stack_buf, 1, (size_t)need, stderr);
        return need;
    }
    char* dyn = malloc((size_t)need + 1);
    if (!dyn) {
        __builtin_sysv_va_end(ap2);
        fwrite(stack_buf, 1, sizeof stack_buf - 1, stderr);
        return need;
    }
    sysv_vsnprintf(dyn, (size_t)need + 1, f, ap2);
    __builtin_sysv_va_end(ap2);
    fwrite(dyn, 1, (size_t)need, stderr);
    free(dyn);
    return need;
#else
    return vfprintf(stderr, f, ap);
#endif
}
HLE(libSceLibcInternal, printf)
int li_printf(const char* f, ...) {
#ifdef _WIN32
    __builtin_sysv_va_list ap;
    __builtin_sysv_va_start(ap, f);
    int r = li_vprintf(f, ap);
    __builtin_sysv_va_end(ap);
    return r;
#else
    va_list ap;
    va_start(ap, f);
    int r = vfprintf(stderr, f, ap);
    va_end(ap);
    return r;
#endif
}
HLE(libSceLibcInternal, fflush)
int li_fflush(void* f) { (void)f; fflush(stderr); return 0; }
HLE(libSceLibcInternal, time)
s64 li_time(s64* t) { s64 v = time(NULL); if (t) *t = v; return v; }
HLE(libSceLibcInternal, gmtime)
struct tm* li_gmtime(const s64* t) { time_t v = *t; return gmtime(&v); }
HLE(libSceLibcInternal, localtime)
struct tm* li_localtime(const s64* t) { time_t v = *t; return localtime(&v); }
HLE(libSceLibcInternal, gmtime_s)
struct tm* li_gmtime_s(const s64* t, struct tm* out) {
    time_t v = *t;
#ifdef _WIN32
    return gmtime_s(out, &v) ? NULL : out;   // shortcut: struct tm has no tm_gmtoff/tm_zone here, unlike the PS4's
#else
    return gmtime_r(&v, out);
#endif
}
HLE(libSceLibcInternal, mktime)
s64 li_mktime(struct tm* tm) { return mktime(tm); }
HLE(libSceLibcInternal, __cxa_finalize)
void li_cxa_finalize(void* d) { (void)d; }

// ==========================================================================================
// user service: one local user, id 1
#define USER_ID 1
HLE(libSceUserService)
s32 sceUserServiceInitialize(const void* p) { TRACE(); return 0; }
HLE(libSceUserService)
s32 sceUserServiceTerminate(void) { return 0; }
HLE(libSceUserService)
s32 sceUserServiceGetInitialUser(s32* id) { TRACE(); *id = USER_ID; return 0; }
HLE(libSceUserService)
s32 sceUserServiceGetLoginUserIdList(s32* list) {
    TRACE();
    list[0] = USER_ID;
    list[1] = list[2] = list[3] = -1;
    return 0;
}
HLE(libSceUserService)
s32 sceUserServiceGetUserName(s32 id, char* buf, size_t size) {
    TRACE();
    snprintf(buf, size, "%s", d1_user_name());
    return 0;
}

// ==========================================================================================
// system service
HLE(libSceSystemService)
s32 sceSystemServiceGetStatus(u8* st) {
    memset(st, 0, 12);
    st[6] = 1; // is_cpu_mode7_cpu_normal
    return 0;
}
// System service events (SceSystemServiceEvent: s32 type, then 8192 bytes of parameters): the fireteam
// invitation the player accepted (SESSION_INVITATION, from hle_net.c) is the only one we raise.
typedef struct SysEvent { struct SysEvent* next; u32 type; u32 n; u8 param[256]; } SysEvent;
static SysEvent *sysev_head, *sysev_tail;
static pthread_mutex_t sysev_lock = PTHREAD_MUTEX_INITIALIZER;
void d1_sysevent_push(u32 type, const void* param, size_t n) {
    SysEvent* e = calloc(1, sizeof *e);
    e->type = type;
    e->n = n < sizeof e->param ? (u32)n : (u32)sizeof e->param;
    memcpy(e->param, param, e->n);
    pthread_mutex_lock(&sysev_lock);
    if (sysev_tail) sysev_tail->next = e; else sysev_head = e;
    sysev_tail = e;
    pthread_mutex_unlock(&sysev_lock);
}
HLE(libSceSystemService)
s32 sceSystemServiceReceiveEvent(u8* ev) {
    if (!ev) return (s32)0x80A10003; // parameter
    pthread_mutex_lock(&sysev_lock);
    SysEvent* e = sysev_head;
    if (e) {
        sysev_head = e->next;
        if (!sysev_head) sysev_tail = NULL;
    }
    pthread_mutex_unlock(&sysev_lock);
    if (!e) return (s32)0x80A10004; // NO_EVENT
    memset(ev, 0, 4 + 8192);
    memcpy(ev, &e->type, 4);
    memcpy(ev + 4, e->param, e->n);
    d1_log("[system] event 0x%08x given to the game", e->type);
    free(e);
    return 0;
}
HLE(libSceSystemService)
s32 sceSystemServiceHideSplashScreen(void) { TRACE(); return 0; }
HLE(libSceSystemService)
s32 sceSystemServiceParamGetInt(int id, int* value) {
    TRACE();
    switch (id) {
    case 1: *value = 1; break;  // language: English (US)
    case 2: *value = 0; break;  // date format
    case 3: *value = 0; break;  // time format
    case 1000: *value = 1; break; // enter button: cross
    default: *value = 0; break;
    }
    return 0;
}

// ==========================================================================================
// pad: one connected controller, fed from the keyboard / an SDL gamepad (input.c)
#define PAD_HANDLE 1
static void fill_pad(u8* d) {
    PadState ps;
    d1_input_get(&ps);
    memset(d, 0, 120);
    memcpy(d, &ps.buttons, 4);
    d[4] = ps.lx; d[5] = ps.ly; d[6] = ps.rx; d[7] = ps.ry;
    d[8] = ps.l2; d[9] = ps.r2;
    float one = 1.0f;
    memcpy(d + 24, &one, 4);                // orientation quaternion w
    d[76] = 1;                              // connected
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    u64 us = t.tv_sec * 1000000ull + t.tv_nsec / 1000;
    memcpy(d + 80, &us, 8);                 // timestamp
    d[104] = 1;                             // connectedCount
}
HLE(libScePad)
s32 scePadInit(void) { TRACE(); return 0; }
HLE(libScePad)
s32 scePadOpen(s32 user, s32 type, s32 index, const void* param) {
    d1_log("[pad] scePadOpen(user %d, type %d, index %d) -> handle %d", user, type, index, PAD_HANDLE);
    return PAD_HANDLE;
}
HLE(libScePad)
s32 scePadClose(s32 h) { return 0; }
HLE(libScePad)
s32 scePadRead(s32 h, u8* data, s32 num) {
    if (num < 1) return 0;
    fill_pad(data);
    return 1;
}
HLE(libScePad)
s32 scePadReadState(s32 h, u8* data) { fill_pad(data); return 0; }
HLE(libScePad)
s32 scePadGetControllerInformation(s32 h, u8* info) {
    TRACE();
    memset(info, 0, 28);
    float density = 44.86f;
    memcpy(info, &density, 4);
    u16 rx = 1920, ry = 943;
    memcpy(info + 4, &rx, 2);
    memcpy(info + 6, &ry, 2);
    info[8] = info[9] = 0x0d; // dead zones
    info[11] = 1;             // connectedCount
    info[12] = 1;             // connected
    return 0;
}
HLE(libScePad)
s32 scePadSetLightBar(s32 h, const void* p) { return 0; }
HLE(libScePad)
s32 scePadSetVibration(s32 h, const void* p) { return 0; }

// ==========================================================================================
// reader/writer locks (libkernel)
typedef struct { pthread_rwlock_t l; } GRw;
static pthread_mutex_t rw_lazy = PTHREAD_MUTEX_INITIALIZER;
static GRw* rw_get(GRw** p) {
    GRw* g = __atomic_load_n(p, __ATOMIC_ACQUIRE);
    if (g) return g;
    pthread_mutex_lock(&rw_lazy);
    if (!*p) {
        GRw* n = calloc(1, sizeof *n);
        pthread_rwlock_init(&n->l, NULL);
        __atomic_store_n(p, n, __ATOMIC_RELEASE);
    }
    g = *p;
    pthread_mutex_unlock(&rw_lazy);
    return g;
}
HLE(libkernel)
s32 scePthreadRwlockInit(GRw** p, void* attr, const char* name) {
    GRw* n = calloc(1, sizeof *n);
    pthread_rwlock_init(&n->l, NULL);
    *p = n;
    return 0;
}
HLE(libkernel)
s32 scePthreadRwlockDestroy(GRw** p) {
    if (*p) { pthread_rwlock_destroy(&(*p)->l); free(*p); }
    *p = NULL;
    return 0;
}
HLE(libkernel)
s32 scePthreadRwlockRdlock(GRw** p) { int r = pthread_rwlock_rdlock(&rw_get(p)->l); return r ? KERR(d1_errno_to_bsd(r)) : 0; }
HLE(libkernel)
s32 scePthreadRwlockWrlock(GRw** p) { int r = pthread_rwlock_wrlock(&rw_get(p)->l); return r ? KERR(d1_errno_to_bsd(r)) : 0; }
HLE(libkernel)
s32 scePthreadRwlockTryrdlock(GRw** p) { int r = pthread_rwlock_tryrdlock(&rw_get(p)->l); return r ? KERR(d1_errno_to_bsd(r)) : 0; }
HLE(libkernel)
s32 scePthreadRwlockTrywrlock(GRw** p) { int r = pthread_rwlock_trywrlock(&rw_get(p)->l); return r ? KERR(d1_errno_to_bsd(r)) : 0; }
HLE(libkernel)
s32 scePthreadRwlockUnlock(GRw** p) { int r = pthread_rwlock_unlock(&rw_get(p)->l); return r ? KERR(d1_errno_to_bsd(r)) : 0; }

// ==========================================================================================
// app content: temporary data lives in <user-dir>/temp0 (see host_path)
HLE(libSceAppContent)
s32 sceAppContentInitialize(const void* init, u8* boot) {
    TRACE();
    if (boot) memset(boot, 0, 40);
    return 0;
}
HLE(libSceAppContent)
s32 sceAppContentTemporaryDataMount2(u32 option, char* mp) {
    TRACE();
    snprintf(mp, 16, "/temp0");
    return 0;
}
HLE(libSceAppContent)
s32 sceAppContentTemporaryDataUnmount(const char* mp) { return 0; }
HLE(libSceAppContent)
s32 sceAppContentTemporaryDataGetAvailableSpaceKb(const char* mp, u64* kb) { *kb = 4ull << 20; return 0; }
HLE(libSceAppContent)
s32 sceAppContentDownloadDataGetAvailableSpaceKb(const char* mp, u64* kb) { *kb = 4ull << 20; return 0; }
HLE(libSceAppContent)
s32 sceAppContentGetAddcontInfoList(u32 label, void* list, u32 num, u32* hit) {
    TRACE();
    if (hit) *hit = 0; // DLC not wired up yet
    return 0;
}
HLE(libSceAppContent)
s32 sceAppContentAppParamGetInt(int id, s32* v) {
    // id 0 is the SKU flag: full game (3), not trial (1). Anything else makes Destiny run in
    // TRIAL MODE, where most activities can't be launched. Ids 1-4 are the title's own values.
    TRACE();
    if (!v) return (s32)0x80D90002;
    *v = id == 0 ? 3 : 0;
    static int logged;
    if (!logged++) d1_log("[app] app parameter %d -> %d (%s)", id, *v, id == 0 ? "SKU flag: full game" : "title parameter");
    return 0;
}

// ==========================================================================================
// disc map: Fios2 asks whether data is on the HDD; "no bitmap info" makes it read files normally
HLE(libSceDiscMap)
s32 sceDiscMapIsRequestOnHDD(const char* path, s64 off, s64 n, int* ret) { return (s32)0x81100004; }
HLE(libSceDiscMap, "ioKMruft1ek")
s32 discmap_ioKMruft1ek(const char* path, s64 off, s64 n, int* f, int* r1, int* r2) { return (s32)0x81100004; }

// ==========================================================================================
// system dialogs. There is no UI to show them in, so each one is logged and "answered" at once
// (first button / OK). The log line is often the best clue to where the boot flow is.
enum { DLG_NONE, DLG_INITIALIZED, DLG_RUNNING, DLG_FINISHED };
static int msg_dlg, err_dlg, prof_dlg, inv_dlg;

HLE(libSceCommonDialog)
s32 sceCommonDialogInitialize(void) { TRACE(); return 0; }
HLE(libSceCommonDialog)
s32 sceCommonDialogIsUsed(void) { return msg_dlg == DLG_RUNNING || err_dlg == DLG_RUNNING; }

HLE(libSceMsgDialog)
s32 sceMsgDialogInitialize(void) { msg_dlg = DLG_INITIALIZED; return 0; }
HLE(libSceMsgDialog)
s32 sceMsgDialogOpen(const u8* param) {
    u32 mode = *(const u32*)(param + 56);
    const char* text = NULL;
    if (mode == 1) { const u8* u = *(const u8* const*)(param + 64); if (u) text = *(const char* const*)(u + 8); }
    if (mode == 2) { const u8* p = *(const u8* const*)(param + 72); if (p) text = *(const char* const*)(p + 8); }
    if (mode == 3) {
        const u8* sm = *(const u8* const*)(param + 80);
        d1_log("[dialog] system message dialog, type %u (answered OK)", sm ? *(const u32*)sm : 0);
    } else {
        d1_log("[dialog] message (%s): \"%s\" (answered OK)", mode == 2 ? "progress bar" : "user",
               text ? text : "");
    }
    msg_dlg = DLG_FINISHED;
    return 0;
}
HLE(libSceMsgDialog)
s32 sceMsgDialogUpdateStatus(void) { return msg_dlg; }
HLE(libSceMsgDialog)
s32 sceMsgDialogTerminate(void) { msg_dlg = DLG_NONE; return 0; }

HLE(libSceErrorDialog)
s32 sceErrorDialogInitialize(void) { err_dlg = DLG_INITIALIZED; return 0; }
HLE(libSceErrorDialog)
s32 sceErrorDialogOpen(const s32* param) {
    // { s32 size; s32 errorCode; s32 userId; ... }
    d1_log("[dialog] system error dialog, error code 0x%08x (closed at once)", param ? (u32)param[1] : 0);
    err_dlg = DLG_FINISHED;
    return 0;
}
HLE(libSceErrorDialog)
s32 sceErrorDialogUpdateStatus(void) { return err_dlg; }
HLE(libSceErrorDialog)
s32 sceErrorDialogTerminate(void) { err_dlg = DLG_NONE; return 0; }

HLE(libSceNpProfileDialog)
s32 sceNpProfileDialogInitialize(void) { prof_dlg = DLG_INITIALIZED; return 0; }
HLE(libSceNpProfileDialog)
s32 sceNpProfileDialogOpen(const void* p) { d1_log("[dialog] PSN profile dialog (closed at once)"); prof_dlg = DLG_FINISHED; return 0; }
HLE(libSceNpProfileDialog)
s32 sceNpProfileDialogUpdateStatus(void) { return prof_dlg; }
HLE(libSceNpProfileDialog)
s32 sceNpProfileDialogTerminate(void) { prof_dlg = DLG_NONE; return 0; }

// The invitation dialog. Sending (mode 1) with the people fixed by the game (address type 1: the roster's
// "Invite to fireteam") goes straight to the session web API, as the project's emulator does; with the people
// left to the player (type 2) there is no friend picker here, so it ends as cancelled. Receiving (mode 2) is
// the PS4's invitation list: the newest pending invitation is accepted (the corner notice does the same).
//
// SceInvitationDialogParam: base param (48 bytes), u32 size @48, s32 mode @52, s32 user @56, callback arg @64,
// data param @72. Data param (send): message @0, session id @8, s32 address type @16, online ids @24, u32 count @32.
// Result: callback arg @0, s32 error @8, s32 result @12, sent online ids @16 ({u32 count; online id[16] (20 each)}).
static struct { void* arg; s32 error, result; int nsent; char sent[16][17]; } inv_res;
typedef struct { int nto; char to[16][17]; char session[46]; char message[512]; } InvJob;
static void* invite_job(void* p) {
    InvJob* j = p;
    const char* to[16];
    for (int i = 0; i < j->nto; i++) to[i] = j->to[i];
    int ok = d1_invite_send(j->session, to, j->nto, j->message);
    inv_res.result = ok ? 0 : 1; // OK : USER_CANCELED
    inv_res.nsent = ok ? j->nto : 0;
    for (int i = 0; ok && i < j->nto; i++) memcpy(inv_res.sent[i], j->to[i], 17);
    free(j);
    __atomic_store_n(&inv_dlg, DLG_FINISHED, __ATOMIC_RELEASE);
    return NULL;
}
HLE(libSceInvitationDialog)
s32 sceInvitationDialogInitialize(void) { inv_dlg = DLG_INITIALIZED; return 0; }
HLE(libSceInvitationDialog)
s32 sceInvitationDialogOpen(const u8* p) {
    if (!p) return (s32)0x80B8000D; // arg null
    if (inv_dlg != DLG_INITIALIZED && inv_dlg != DLG_FINISHED) return (s32)0x80B80006; // invalid state
    s32 mode;
    memcpy(&mode, p + 52, 4);
    memset(&inv_res, 0, sizeof inv_res);
    memcpy(&inv_res.arg, p + 64, 8);
    inv_res.result = 1;
    const u8* data;
    memcpy(&data, p + 72, 8);
    if (mode == 1 && data) {
        const char *msg, *session, *ids;
        s32 type;
        u32 count = 0;
        memcpy(&msg, data, 8);
        memcpy(&session, data + 8, 8);
        memcpy(&type, data + 16, 4);
        memcpy(&ids, data + 24, 8);
        if (type == 1) memcpy(&count, data + 32, 4);
        if (type == 1 && session && ids && count) {
            InvJob* j = calloc(1, sizeof *j);
            j->nto = count < 16 ? (int)count : 16;
            for (int i = 0; i < j->nto; i++) snprintf(j->to[i], 17, "%.16s", ids + i * 20);
            snprintf(j->session, sizeof j->session, "%.45s", session);
            if (msg) snprintf(j->message, sizeof j->message, "%s", msg);
            d1_log("[dialog] invitation dialog: inviting %s%s to the fireteam", j->to[0], j->nto > 1 ? " and others" : "");
            inv_dlg = DLG_RUNNING;
            pthread_t t;
            if (pthread_create(&t, NULL, invite_job, j) == 0) { pthread_detach(t); return 0; }
            free(j);
        } else {
            d1_log("[dialog] invitation dialog: the player would pick whom to invite (no picker here: cancelled)");
        }
    } else if (mode == 2) {
        D1Invite inv[8];
        int n = d1_invites(inv, 8);
        if (n && d1_invite_accept(inv[n - 1].invitation)) inv_res.result = 0;
        else d1_log("[dialog] invitation list: no invitations");
    }
    inv_dlg = DLG_FINISHED;
    return 0;
}
HLE(libSceInvitationDialog)
s32 sceInvitationDialogUpdateStatus(void) { return __atomic_load_n(&inv_dlg, __ATOMIC_ACQUIRE); }
HLE(libSceInvitationDialog)
s32 sceInvitationDialogGetStatus(void) { return __atomic_load_n(&inv_dlg, __ATOMIC_ACQUIRE); }
HLE(libSceInvitationDialog)
s32 sceInvitationDialogGetResult(u8* r) {
    if (inv_dlg != DLG_FINISHED) return (s32)0x80B80005; // not finished
    if (!r) return (s32)0x80B8000D;
    memcpy(r, &inv_res.arg, 8);
    memcpy(r + 8, &inv_res.error, 4);
    memcpy(r + 12, &inv_res.result, 4);
    u8* list;
    memcpy(&list, r + 16, 8);
    if (list) {
        u32 n = (u32)inv_res.nsent;
        memcpy(list, &n, 4);
        for (u32 i = 0; i < n; i++) {
            memset(list + 4 + i * 20, 0, 20);
            memcpy(list + 4 + i * 20, inv_res.sent[i], strnlen(inv_res.sent[i], 16));
        }
    }
    return inv_res.result;
}
HLE(libSceInvitationDialog)
s32 sceInvitationDialogTerminate(void) { inv_dlg = DLG_NONE; return 0; }

// ==========================================================================================
// PSN identity (the rest of NP is still stubbed; see README)
static const char* online_id(void) { return d1_user_name(); }
HLE(libSceNpManager)
s32 sceNpGetOnlineId(s32 user, char* id) {
    TRACE();
    memset(id, 0, 20);
    snprintf(id, 16 + 1, "%s", online_id());
    return 0;
}
HLE(libSceNpManager)
s32 sceNpGetNpId(s32 user, char* npid) {
    TRACE();
    memset(npid, 0, 36);
    snprintf(npid, 16 + 1, "%s", online_id());
    return 0;
}
