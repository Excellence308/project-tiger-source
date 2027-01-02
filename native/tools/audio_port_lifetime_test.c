// SPDX-License-Identifier: GPL-2.0-or-later
// Standalone synthetic test; no SDL library, device or guest is required.
#define _GNU_SOURCE
#ifdef NDEBUG
#error This standalone regression requires assertions; compile with -UNDEBUG.
#endif
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <unistd.h>

static _Thread_local int watching_close;
static atomic_int close_attempt;
static pthread_mutex_t* watched;
static int observed_lock(pthread_mutex_t* lock) {
    if (watching_close && lock == watched) atomic_store(&close_attempt, 1);
    return pthread_mutex_lock(lock);
}
#define pthread_mutex_lock observed_lock
#include "../src/hle_av.c"
void d1_play_sound(float* samples, u32 frames, int channels, u32 rate, int port) { (void)samples, (void)frames, (void)channels, (void)rate, (void)port; }
#undef pthread_mutex_lock

D1Settings g_set = {.volume = 100};
void d1_log(const char* fmt, ...) { (void)fmt; }

static int stream[3], opened, h1, h2;
static atomic_int entered, release_queue, other_done, destroyed, close_done;
static s16 pcm = 8192;

static void* fake_open(u32 device, const SdlSpec* spec, void* cb, void* ctx) {
    assert(opened < 3);
    return &stream[opened++];
}
static bool fake_put(void* s, const void* pcm_f, int bytes) {
    assert(bytes == sizeof(float));
    if (!*(const float*)pcm_f) return true;  // the silence ahead of the first buffer
    assert(*(const float*)pcm_f == (s == &stream[0] ? 0.125f : 0.25f));
    return true;
}
static int fake_queue(void* s) {
    if (s == &stream[0]) {
        atomic_store(&entered, 1);
        while (!atomic_load(&release_queue)) usleep(1000);
        assert(!atomic_load(&destroyed));
    }
    return 0;
}
static void fake_destroy(void* s) {
    if (s == &stream[0]) assert(atomic_load(&release_queue));
    atomic_fetch_add(&destroyed, 1);
}
static void* first(void* arg) { sceAudioOutOutput(h1, &pcm); return NULL; }
static void* second(void* arg) { sceAudioOutOutput(h2, &pcm); atomic_store(&other_done, 1); return NULL; }
static void* closer(void* arg) {
    watching_close = 1;
    sceAudioOutClose(h1);
    atomic_store(&close_done, 1);
    return NULL;
}
// A thread that outputs without a pause must not keep the others from the port.
static atomic_int stop_loop;
static int full_queue(void* s) { return 1 << 20; }
static void* loop(void* arg) { while (!atomic_load(&stop_loop)) sceAudioOutOutput(h1, &pcm); return NULL; }
static void* loop_silence(void* s) { while (!atomic_load(&stop_loop)) sceAudioOutOutput(h1, s); return NULL; }
static double volume_wait_ms(void) {
    struct timespec t0, t1;
    s32 gain[8] = {16384};
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (int i = 0; i < 20; i++) sceAudioOutSetVolume(h1, 0, gain);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    return (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6;
}
static bool any_put(void* s, const void* pcm_f, int bytes) { return true; }
static void starvation(void) {
    static s16 silence[4800];
    pthread_t t;
    aSDL_PutAudioStreamData = any_put;
    aSDL_GetAudioStreamQueued = full_queue;
    for (int device = 1; device >= 0; device--) {
        sdl_audio = device ? 1 : -1;
        opened = 0;
        h1 = sceAudioOutOpen(0, 0, 0, device ? 1 : 4800, 48000, 0);
        if (!device) ports[h1].tried = 1;  // no sound device: paced by the clock, 100 ms per buffer
        atomic_store(&stop_loop, 0);
        assert(!pthread_create(&t, NULL, device ? loop : loop_silence, silence));
        usleep(50000);
        assert(volume_wait_ms() < 50);
        atomic_store(&stop_loop, 1);
        sceAudioOutClose(h1);
        assert(!pthread_join(t, NULL));
    }
}
// The buffers go out one buffer's time apart, also when the device takes several at once, and two ports fed together
// take the time of one.
static int level, taken;
static bool count_put(void* s, const void* d, int bytes) { level += bytes; return true; }
static int device_level(void* s) {
    if (level > 8 * 1024) level -= 4 * 1024, taken++;
    return level;
}
static void steady_pace(void) {
    static s16 buffer[256];
    sdl_audio = 1;
    opened = 0;
    aSDL_PutAudioStreamData = count_put;
    aSDL_GetAudioStreamQueued = device_level;
    h1 = sceAudioOutOpen(0, 0, 0, 256, 48000, 0);
    h2 = sceAudioOutOpen(0, 1, 0, 256, 48000, 0);
    OutputParam both[2] = {{h1, 0, buffer}, {h2, 0, buffer}};
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (int i = 0; i < 60; i++) sceAudioOutOutputs(both, 2);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    double ms = (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6;
    assert(taken > 5 && ms > 290 && ms < 400);  // 320 ms of sound
    sceAudioOutClose(h1);
    sceAudioOutClose(h2);
}
int main(void) {
    alarm(8); // Bound every wait, including joins, if a lock regresses.
    sdl_audio = 1;
    aSDL_OpenAudioDeviceStream = fake_open;
    aSDL_PutAudioStreamData = fake_put;
    aSDL_GetAudioStreamQueued = fake_queue;
    aSDL_DestroyAudioStream = fake_destroy;
    h1 = sceAudioOutOpen(0, 0, 0, 1, 48000, 0);
    h2 = sceAudioOutOpen(0, 0, 0, 1, 48000, 0);
    assert(h1 > 0 && h2 > 0 && h1 != h2);
    watched = &ports_lock;
    s32 gain[8] = {16384};
    sceAudioOutSetVolume(h1, 1, gain);
    pthread_t a, b, c;
    assert(!pthread_create(&a, NULL, first, NULL));
    while (!atomic_load(&entered)) usleep(1000);
    assert(!pthread_create(&c, NULL, closer, NULL));
    while (!atomic_load(&close_attempt)) usleep(1000);
    assert(!pthread_create(&b, NULL, second, NULL));
    while (!atomic_load(&other_done)) usleep(1000);
    assert(!atomic_load(&close_done) && !atomic_load(&destroyed));
    atomic_store(&release_queue, 1);
    assert(!pthread_join(a, NULL) && !pthread_join(b, NULL) && !pthread_join(c, NULL));
    sceAudioOutClose(h1);
    assert(atomic_load(&destroyed) == 1);
    assert(sceAudioOutOpen(0, 0, 0, 1, 48000, 0) == h1);
    sceAudioOutOutput(h1, &pcm); // Reopened port must have the default gain.
    sceAudioOutClose(h1);
    sceAudioOutClose(h2);
    assert(opened == 3 && atomic_load(&destroyed) == 3);
    starvation();
    steady_pace();
    puts("audio_port_lifetime_test: PASS");
    return 0;
}
