// SPDX-License-Identifier: GPL-2.0-or-later
// A bounded queue of messages from one thread to one other, which runs them in the order they were put.
// Both sides sleep when they have nothing to do; no lock is taken per message.
#pragma once
#include "d1.h"
#include <pthread.h>

#define DQ_MAX 16384  // the largest message body
typedef struct { u32 kind, bytes; u64 pad; } DqMsg;  // the body follows; bytes: with this header, a multiple of 16
enum { DQ_SKIP, DQ_STOP, DQ_USER };                  // kinds from DQ_USER on are the caller's

typedef struct {
    u8* buf;
    u64 size;  // a power of two, at least 4 * DQ_MAX
    void (*run)(u32 kind, void* body);
    pthread_t thread;
    pthread_mutex_t m;
    pthread_cond_t more, room;
    // positions count bytes from the start and never wrap; each side's own on its own cache lines
    _Alignas(128) u64 put, sent, seen;       // the putting thread's: written up to, shown to the other side, its last look at `done`
    u64 waits;                               // times it waited because the queue was full
    _Alignas(128) _Atomic u64 head;          // messages up to here may be run
    _Alignas(128) _Atomic u64 done;          // messages up to here have been run
    _Alignas(128) _Atomic u64 want;          // the putting thread sleeps until `done` is here (~0: it doesn't sleep)
    _Atomic int idle;                        // the running thread sleeps
    u64 idle_ns;                             // how long it had nothing to run (its own: read it from `run`)
} DrawQ;

int dq_start(DrawQ* q, u64 size, void (*run)(u32 kind, void* body));  // 0, or -1: no memory or no thread
// These are for the one putting thread. dq_put gives room for a body, to be filled before the next call;
// the other thread sees it a little later, at the latest after dq_send, dq_drain or dq_stop.
void* dq_put(DrawQ* q, u32 kind, u32 bytes);
void dq_send(DrawQ* q);
void dq_drain(DrawQ* q);  // returns once everything put so far has been run
void dq_stop(DrawQ* q);   // the same, and ends the other thread
