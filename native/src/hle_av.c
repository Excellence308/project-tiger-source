// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: audio and video output.
// Audio: each port becomes an SDL3 audio stream on the default playback device. The game's
// audio thread is paced by how much is still queued there (about three buffers, ~60 ms), the way
// the console's audio output blocks it. Without SDL3 (or with D1_NO_AUDIO=1) the port is a
// silent sink paced by the clock.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "d1.h"
#include "settings.h"

// ==========================================================================================
// audio out
#define MAX_PORTS 32
typedef struct {
    int used;
    int closing;
    int refs;
    int init_once;
    pthread_mutex_t io_lock;
    pthread_mutex_t pace_lock;
    pthread_cond_t pace_cond;
    pthread_cond_t drain_cond;
    u64 cb_gen;
    int waiting;
    int has_cb;
    u32 len, freq, param;
    struct timespec next;
    void* stream;  // SDL_AudioStream*, NULL = silent
    int tried, ch;
    float vol[8];
    float* buf;
} Port;
static Port ports[MAX_PORTS];
static pthread_mutex_t ports_lock = PTHREAD_MUTEX_INITIALIZER;

// SDL3 audio, loaded on first use
typedef struct { int format, channels, freq; } SdlSpec;
typedef void (*SdlAudioStreamCb)(void* userdata, void* stream, int additional_amount, int total_amount);
static bool (*aSDL_InitSubSystem)(u32);
static void* (*aSDL_OpenAudioDeviceStream)(u32, const SdlSpec*, void*, void*);
static bool (*aSDL_ResumeAudioStreamDevice)(void*);
static bool (*aSDL_PutAudioStreamData)(void*, const void*, int);
static int (*aSDL_GetAudioStreamQueued)(void*);
static bool (*aSDL_SetAudioStreamGetCallback)(void*, SdlAudioStreamCb, void*);
static void (*aSDL_DestroyAudioStream)(void*);
static const char* (*aSDL_GetError)(void);
static const char* (*aSDL_GetCurrentAudioDriver)(void);
static int sdl_audio = -1;  // -1 not tried, 0 unavailable, 1 ready
static pthread_mutex_t sdl_lock = PTHREAD_MUTEX_INITIALIZER;

static int audio_init(void) {
    pthread_mutex_lock(&sdl_lock);
    if (sdl_audio < 0) {
        sdl_audio = 0;
        void* h = NULL;
        if (getenv("D1_NO_AUDIO")) d1_log("[audio] sound off (D1_NO_AUDIO)");
        else {
            const char* names[] = {"libSDL3.so.0", "libSDL3.so", NULL};
            for (int i = 0; names[i] && !h; i++) h = dlopen(names[i], RTLD_NOW);
            if (!h) d1_log("[audio] SDL3 not found (sudo dnf install SDL3): no sound");
        }
        if (h) {
#define A(n) a##n = dlsym(h, #n);
            A(SDL_InitSubSystem) A(SDL_OpenAudioDeviceStream) A(SDL_ResumeAudioStreamDevice) A(SDL_PutAudioStreamData)
            A(SDL_GetAudioStreamQueued) A(SDL_SetAudioStreamGetCallback) A(SDL_DestroyAudioStream) A(SDL_GetError)
            A(SDL_GetCurrentAudioDriver)
#undef A
            if (!aSDL_InitSubSystem || !aSDL_OpenAudioDeviceStream || !aSDL_PutAudioStreamData || !aSDL_GetAudioStreamQueued)
                d1_log("[audio] this SDL3 lacks the audio stream functions: no sound");
            else if (!aSDL_InitSubSystem(0x10))  // SDL_INIT_AUDIO
                d1_log("[audio] SDL audio init failed: %s; no sound", aSDL_GetError ? aSDL_GetError() : "?");
            else {
                sdl_audio = 1;
                d1_log("[audio] sound through SDL3 (%s)", aSDL_GetCurrentAudioDriver ? aSDL_GetCurrentAudioDriver() : "?");
            }
        }
    }
    int r = sdl_audio;
    pthread_mutex_unlock(&sdl_lock);
    return r;
}

// Invoked from SDL3's audio device thread whenever the playback device pulls samples from the
// stream. Never take ports_lock or io_lock here to avoid lock inversion with SDL's stream lock.
static void audio_get_cb(void* userdata, void* stream, int additional_amount, int total_amount) {
    (void)stream; (void)additional_amount; (void)total_amount;
    Port* p = userdata;
    pthread_mutex_lock(&p->pace_lock);
    p->cb_gen++;
    if (p->waiting) pthread_cond_broadcast(&p->pace_cond);
    pthread_mutex_unlock(&p->pace_lock);
}

// PS4 sample formats: 0 s16 mono, 1 s16 stereo, 2 s16 8ch, 3 float mono, 4 float stereo,
// 5 float 8ch, 6 s16 8ch "std", 7 float 8ch "std" (side and back pairs swapped vs SDL's 7.1)
static int fmt_channels(u32 f) { return f == 0 || f == 3 ? 1 : f == 1 || f == 4 ? 2 : 8; }

static void port_open_stream(Port* p) {
    p->tried = 1;
    p->ch = fmt_channels(p->param & 0xff);
    if (audio_init() != 1) return;
    SdlSpec spec = {0x8120 /* SDL_AUDIO_F32 */, p->ch, (int)p->freq};
    p->stream = aSDL_OpenAudioDeviceStream(0xFFFFFFFFu /* default playback */, &spec, NULL, NULL);
    if (!p->stream) { d1_log("[audio] could not open the audio device: %s", aSDL_GetError()); return; }
    p->buf = malloc((size_t)p->len * p->ch * sizeof(float));
    if (!p->buf) {
        if (aSDL_DestroyAudioStream) aSDL_DestroyAudioStream(p->stream);
        p->stream = NULL;
        return;
    }
    if (aSDL_SetAudioStreamGetCallback && aSDL_SetAudioStreamGetCallback(p->stream, audio_get_cb, p))
        p->has_cb = 1;
    if (aSDL_ResumeAudioStreamDevice) aSDL_ResumeAudioStreamDevice(p->stream);
    d1_log("[audio] port %ld playing: %u Hz, %d channel%s%s", (long)(p - ports), p->freq, p->ch,
           p->ch > 1 ? "s" : "", p->has_cb ? " (callback paced)" : "");
}

static Port* port_acquire(int h) {
    if (h <= 0 || h >= MAX_PORTS) return NULL;
    pthread_mutex_lock(&ports_lock);
    Port* p = &ports[h];
    if (!p->used || p->closing) {
        pthread_mutex_unlock(&ports_lock);
        return NULL;
    }
    p->refs++;
    pthread_mutex_unlock(&ports_lock);
    return p;
}

static void port_release(Port* p) {
    pthread_mutex_lock(&ports_lock);
    if (--p->refs == 0 && p->closing)
        pthread_cond_broadcast(&p->drain_cond);
    pthread_mutex_unlock(&ports_lock);
}

HLE(libSceAudioOut)
s32 sceAudioOutInit(void) { TRACE(); return 0; }

HLE(libSceAudioOut)
s32 sceAudioOutOpen(s32 user, s32 type, s32 index, u32 len, u32 freq, u32 param) {
    pthread_mutex_lock(&ports_lock);
    int h = 0;
    for (int i = 1; i < MAX_PORTS; i++)
        if (!ports[i].used && !ports[i].closing) { h = i; break; }
    if (h) {
        Port* p = &ports[h];
        if (!p->init_once) {
            pthread_mutex_init(&p->io_lock, NULL);
            pthread_mutex_init(&p->pace_lock, NULL);
            pthread_condattr_t ca;
            pthread_condattr_init(&ca);
            pthread_condattr_setclock(&ca, CLOCK_MONOTONIC);
            pthread_cond_init(&p->pace_cond, &ca);
            pthread_condattr_destroy(&ca);
            pthread_cond_init(&p->drain_cond, NULL);
            p->init_once = 1;
        }
        p->used = 1;
        p->closing = 0;
        p->refs = 0;
        p->cb_gen = 0;
        p->waiting = 0;
        p->has_cb = 0;
        p->len = len;
        p->freq = freq ? freq : 48000;
        p->param = param;
        p->stream = NULL;
        p->tried = 0;
        p->ch = 0;
        p->buf = NULL;
        for (int c = 0; c < 8; c++) p->vol[c] = 1.0f;
        clock_gettime(CLOCK_MONOTONIC, &p->next);
    }
    pthread_mutex_unlock(&ports_lock);
    d1_log("[audio] sceAudioOutOpen(type %d, %u samples @ %u Hz, format 0x%x) -> port %d", type, len, freq, param & 0xff, h);
    return h ? h : (s32)0x8026000A; // PORT_FULL
}

// When this buffer has been played, for a port without a sound device.
static struct timespec pace_clock(Port* p) {
    u64 ns = (u64)p->len * 1000000000ull / p->freq;
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    s64 behind = (now.tv_sec - p->next.tv_sec) * 1000000000ll + (now.tv_nsec - p->next.tv_nsec);
    if (behind > 100000000) p->next = now; // more than 100 ms late: resync instead of bursting
    p->next.tv_nsec += ns;
    while (p->next.tv_nsec >= 1000000000) { p->next.tv_nsec -= 1000000000; p->next.tv_sec++; }
    return p->next;
}

static void output(int h, const void* data) {
    Port* p = port_acquire(h);
    if (!p) return;

    pthread_mutex_lock(&p->io_lock);
    if (!p->tried) port_open_stream(p);
    if (!p->stream || !p->buf) {
        struct timespec until = data ? pace_clock(p) : (struct timespec){0};
        pthread_mutex_unlock(&p->io_lock);
        if (until.tv_sec) {
            pthread_mutex_lock(&p->pace_lock);
            while (!__atomic_load_n(&p->closing, __ATOMIC_ACQUIRE)) {
                p->waiting++;
                int wr = pthread_cond_timedwait(&p->pace_cond, &p->pace_lock, &until);
                p->waiting--;
                if (wr == ETIMEDOUT) break;
            }
            pthread_mutex_unlock(&p->pace_lock);
        }
        port_release(p);
        return;
    }
    u32 f = p->param & 0xff, n = p->len * p->ch;
    if (!data) memset(p->buf, 0, n * sizeof(float));
    else if (f <= 2 || f == 6) {
        const s16* s = data;
        for (u32 i = 0; i < n; i++) p->buf[i] = s[i] * (1.0f / 32768.0f);
    } else memcpy(p->buf, data, n * sizeof(float));
    if (p->ch == 8 && (f == 6 || f == 7))
        for (u32 i = 0; i < p->len; i++) {
            float* fr = p->buf + i * 8, a = fr[4], b = fr[5];
            fr[4] = fr[6]; fr[5] = fr[7]; fr[6] = a; fr[7] = b;
        }
    float master = g_set.volume / 100.0f;  // the F10 panel's volume
    for (u32 i = 0; i < n; i++) p->buf[i] *= p->vol[i % p->ch] * master;
    aSDL_PutAudioStreamData(p->stream, p->buf, (int)(n * sizeof(float)));
    void* stream = p->stream;
    int has_cb = p->has_cb;
    pthread_mutex_unlock(&p->io_lock);

    // Block while more than ~3 buffers wait to be played: the audio device sets the pace.
    // p->stream stays alive until port_release(p) drops p->refs to 0.
    int limit = (int)(n * sizeof(float)) * 3;
    if (has_cb) {
        struct timespec deadline;
        clock_gettime(CLOCK_MONOTONIC, &deadline);
        deadline.tv_nsec += 300000000L; // 300 ms safety bound
        if (deadline.tv_nsec >= 1000000000L) { deadline.tv_sec++; deadline.tv_nsec -= 1000000000L; }
        for (;;) {
            pthread_mutex_lock(&p->pace_lock);
            u64 gen = p->cb_gen;
            int closing = __atomic_load_n(&p->closing, __ATOMIC_ACQUIRE);
            pthread_mutex_unlock(&p->pace_lock);
            if (closing || aSDL_GetAudioStreamQueued(stream) <= limit) break;
            pthread_mutex_lock(&p->pace_lock);
            if (__atomic_load_n(&p->closing, __ATOMIC_ACQUIRE)) {
                pthread_mutex_unlock(&p->pace_lock);
                break;
            }
            if (p->cb_gen == gen) {
                p->waiting++;
                int wr = pthread_cond_timedwait(&p->pace_cond, &p->pace_lock, &deadline);
                p->waiting--;
                pthread_mutex_unlock(&p->pace_lock);
                if (wr == ETIMEDOUT) break;
            } else {
                pthread_mutex_unlock(&p->pace_lock);
            }
        }
    } else {
        for (int i = 0; i < 300 && !__atomic_load_n(&p->closing, __ATOMIC_ACQUIRE) &&
                        aSDL_GetAudioStreamQueued(stream) > limit; i++) {
            struct timespec ts = {0, 1000000};
            nanosleep(&ts, NULL);
        }
    }
    port_release(p);
}

HLE(libSceAudioOut)
s32 sceAudioOutOutput(s32 h, const void* data) {
    output(h, data);
    return 0;
}
typedef struct { s32 handle; u32 pad; const void* ptr; } OutputParam;
HLE(libSceAudioOut)
s32 sceAudioOutOutputs(const OutputParam* p, u32 num) {
    for (u32 i = 0; i < num; i++) output(p[i].handle, p[i].ptr);
    return 0;
}
HLE(libSceAudioOut)
s32 sceAudioOutSetVolume(s32 h, s32 flag, const s32* vol) {
    if (!vol) return 0;
    Port* p = port_acquire(h);
    if (!p) return 0;
    pthread_mutex_lock(&p->io_lock);
    for (int c = 0; c < 8; c++)
        if (flag & (1 << c)) p->vol[c] = vol[c] < 0 ? 0 : vol[c] > 32768 ? 1.0f : vol[c] / 32768.0f;
    pthread_mutex_unlock(&p->io_lock);
    port_release(p);
    return 0;
}
HLE(libSceAudioOut)
s32 sceAudioOutClose(s32 h) {
    if (h <= 0 || h >= MAX_PORTS) return 0;
    pthread_mutex_lock(&ports_lock);
    Port* p = &ports[h];
    if (!p->used || p->closing) {
        pthread_mutex_unlock(&ports_lock);
        return 0;
    }
    __atomic_store_n(&p->closing, 1, __ATOMIC_RELEASE);
    pthread_mutex_lock(&p->pace_lock);
    pthread_cond_broadcast(&p->pace_cond);
    pthread_mutex_unlock(&p->pace_lock);
    while (p->refs > 0)
        pthread_cond_wait(&p->drain_cond, &ports_lock);
    void* stream = p->stream;
    float* buf = p->buf;
    p->stream = NULL;
    p->buf = NULL;
    pthread_mutex_unlock(&ports_lock);

    if (stream) {
        if (aSDL_SetAudioStreamGetCallback) aSDL_SetAudioStreamGetCallback(stream, NULL, NULL);
        if (aSDL_DestroyAudioStream) aSDL_DestroyAudioStream(stream);
    }
    free(buf);

    pthread_mutex_lock(&ports_lock);
    __atomic_store_n(&p->closing, 0, __ATOMIC_RELEASE);
    p->used = 0;
    pthread_mutex_unlock(&ports_lock);
    return 0;
}

// ==========================================================================================
// Ajm (audio decoding): contexts and instances only, no decoding yet
HLE(libSceAjm)
s32 sceAjmInitialize(s64 reserved, u32* ctx) { TRACE(); *ctx = 1; return 0; }
HLE(libSceAjm)
s32 sceAjmFinalize(u32 ctx) { TRACE(); return 0; }
HLE(libSceAjm)
s32 sceAjmModuleRegister(u32 ctx, u32 codec, s64 reserved) {
    d1_log("[ajm] register codec %u", codec);
    return 0;
}
HLE(libSceAjm)
s32 sceAjmModuleUnregister(u32 ctx, u32 codec) { return 0; }
HLE(libSceAjm)
s32 sceAjmInstanceCreate(u32 ctx, u32 codec, u64 flags, u32* instance) {
    static atomic_uint next = 1;
    *instance = (codec << 14) | (atomic_fetch_add(&next, 1) & 0x3fff);
    return 0;
}
HLE(libSceAjm)
s32 sceAjmInstanceDestroy(u32 ctx, u32 instance) { return 0; }

