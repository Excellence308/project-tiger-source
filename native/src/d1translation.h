// SPDX-License-Identifier: GPL-2.0-or-later
// Private to gcn_translate.c. Cache the fixed-point passes between building the
// CFG and marking inline epilogues. No guest reads, pointers, instructions,
// branch targets, resource references or generated programs in the file.
#pragma once
#include <dlfcn.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdatomic.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

// Bump for changes to decoding, CFG construction, dataflow or this file format.
// Local Linux x86-64 ABI. XXH3 is optional, like the other dlopen dependencies.
enum { FLOW_VERSION = 3, FLOW_SLOTS = 8192, FLOW_LIMIT = 16 << 20 };
typedef struct { uint64_t lo, hi; } FlowHash;
typedef struct {
    FlowHash insts;
    uint64_t code_words, fetch_words;
    uint32_t version, nblocks, stage, input_ena, input_addr, spv_opt, earlyz_opt;
    uint32_t struct_ext;
} FlowKey;

// Only facts consumed after the fixed-point passes. Keep indices, allocation
// sizes, reachability, structuring decisions and descriptor provenance live.
typedef struct {
    FloatClassState fc;
    uint64_t ones_lo, ones_hi, unif_lo, unif_hi;
    uint16_t live;
    uint8_t exec, wqm, scc, dynamic;
    uint16_t reserved;
} FlowFacts;
typedef struct {
    FlowHash checksum;
    FlowKey key;
    uint32_t exec_dynamic, may_discard;
    FlowFacts facts[];
} FlowEntry;
_Static_assert(sizeof(FlowKey) == 64 && sizeof(FlowFacts) == 168 && sizeof(FlowEntry) == 88,
               "update the analysis cache format");

// One immutable generation loaded on a background thread, plus at most one
// new record per slot. Lifetime is the renderer's. A collision only costs a
// miss. No I/O or locks shared with a writer during compilation.
static struct {
    _Atomic int ready;
    int dir;
    FlowHash (*hash)(const void*, size_t);
    FlowEntry* loaded[FLOW_SLOTS];
    _Atomic(FlowEntry*) learned[FLOW_SLOTS];
    _Atomic unsigned bytes, hits, disk_hits, misses, rejected;
    _Atomic int dirty;
} flow_cache;

static size_t flow_size(unsigned n) { return sizeof(FlowEntry) + n * sizeof(FlowFacts); }
static unsigned flow_slot(const FlowKey* k) { return flow_cache.hash(k, sizeof *k).lo % FLOW_SLOTS; }
static FlowHash flow_checksum(const FlowEntry* e) {
    return flow_cache.hash((const char*)e + sizeof e->checksum, flow_size(e->key.nblocks) - sizeof e->checksum);
}

static int flow_directory(void) {
    const char* root = getenv("XDG_CACHE_HOME");
    char path[PATH_MAX];
    if (!root || *root != '/') {
        const char* home = getenv("HOME");
        if (!home || *home != '/' || snprintf(path, sizeof path, "%s/.cache", home) >= (int)sizeof path)
            return -1;
        root = path;
    }
    mkdir(root, 0700);
    int base = open(root, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (base < 0) return -1;
    // Separate from the older, possibly 0755 Vulkan pipeline cache.
    const char* name = "d1native-translation";
    mkdirat(base, name, 0700);
    int dir = openat(base, name, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    close(base);
    if (dir < 0) return -1;
    struct stat st;
    if (fstat(dir, &st) || st.st_uid != geteuid() || (st.st_mode & 077)) {
        close(dir);
        return -1;
    }
    return dir;
}

static const char flow_file[] = "analysis.bin";
static void flow_load(int dir) {
    int fd = openat(dir, flow_file, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return;
    struct stat st;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_uid != geteuid() ||
        (st.st_mode & 077) || st.st_nlink != 1 || st.st_size <= 0 || st.st_size > FLOW_LIMIT) {
        close(fd);
        flow_cache.rejected++;
        return;
    }
    FILE* f = fdopen(fd, "rb");
    if (!f) { close(fd); return; }
    size_t left = (size_t)st.st_size;
    for (int i = 0; left && i < FLOW_SLOTS; i++) {
        FlowEntry head;
        if (left < sizeof head || fread(&head, sizeof head, 1, f) != 1 ||
            head.key.version != FLOW_VERSION || !head.key.nblocks || head.key.nblocks > MAX_BLOCKS ||
            flow_size(head.key.nblocks) > left) break;
        size_t size = flow_size(head.key.nblocks);
        FlowEntry* e = malloc(size);
        if (!e) break;
        *e = head;
        if (fread(e->facts, size - sizeof head, 1, f) != 1) { free(e); break; }
        FlowHash sum = flow_checksum(e);
        if (memcmp(&sum, &e->checksum, sizeof sum) || e->exec_dynamic > 1 || e->may_discard > 1) {
            free(e);
            break;
        }
        unsigned slot = flow_slot(&e->key);
        if (!flow_cache.loaded[slot]) flow_cache.loaded[slot] = e;
        else free(e);
        left -= size;
    }
    if (left) flow_cache.rejected++;
    fclose(f);
}

static void* flow_open(void* unused) {
    (void)unused;
    void* lib = dlopen("libxxhash.so.0", RTLD_NOW | RTLD_LOCAL);
    if (!lib) return NULL;
    flow_cache.hash = dlsym(lib, "XXH3_128bits");
    if (!flow_cache.hash || (flow_cache.dir = flow_directory()) < 0) {
        dlclose(lib);
        return NULL;
    }
    flow_load(flow_cache.dir);
    atomic_store_explicit(&flow_cache.ready, 1, memory_order_release);
    return NULL;
}

static void flow_start(void) {
    pthread_t loader;
    if (!getenv("D1_NO_TRANSLATION_CACHE") && !pthread_create(&loader, NULL, flow_open, NULL))
        pthread_detach(loader);
}

void gcn_translation_cache_start(void) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, flow_start);
}

// Called by the serialized status/exit hook outside the render lock. Serialize
// processes too, so there is only one temporary file even across crashes.
// Any failure leaves the old generation intact. Last successful writer wins.
static int flow_save(int dir) {
    const char* tmp = "analysis.tmp";
    if (flock(dir, LOCK_EX | LOCK_NB)) return 0;
    unlinkat(dir, tmp, 0);
    int fd = openat(dir, tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    int ok = 0;
    if (fd >= 0) {
        FILE* f = fdopen(fd, "wb");
        if (f) {
            size_t left = FLOW_LIMIT;
            ok = 1;
            for (int pass = 0; pass < 2 && ok; pass++) {
                for (int i = 0; i < FLOW_SLOTS; i++) {
                    FlowEntry* e = atomic_load(&flow_cache.learned[i]);
                    if (pass) e = e ? NULL : flow_cache.loaded[i];
                    if (!e) continue;
                    size_t size = flow_size(e->key.nblocks);
                    if (size > left) continue;
                    if (fwrite(e, size, 1, f) != 1) { ok = 0; break; }
                    left -= size;
                }
            }
            if (fclose(f)) ok = 0;
            if (ok) ok = !renameat(dir, tmp, dir, flow_file);
        } else close(fd);
        if (!ok) unlinkat(dir, tmp, 0);
    }
    flock(dir, LOCK_UN);
    return ok;
}

int gcn_translation_cache_summary(GcnCacheStats* stats) {
    if (!atomic_load_explicit(&flow_cache.ready, memory_order_acquire)) return 0;
    if (atomic_exchange(&flow_cache.dirty, 0) && !flow_save(flow_cache.dir))
        atomic_store(&flow_cache.dirty, 1);
    *stats = (GcnCacheStats){flow_cache.hits, flow_cache.disk_hits, flow_cache.misses,
                             flow_cache.bytes, flow_cache.rejected};
    return 1;
}

static void analyze_cached(T* t) {
    // Decode first. Use only the translator-owned Inst array, including actual
    // literals, inlined fetches, PC, leaders and explicit input bounds. This
    // avoids re-reading guest code and hashing unused words past a terminator.
    // No descriptor, binding, export format, interpolation or push-layout
    // settings are consulted by analyze(). They remain live during emission.
    // Preserve the tiny-shader path and reserve space for costlier passes.
    if (t->ninst < 64 || !atomic_load_explicit(&flow_cache.ready, memory_order_acquire)) {
        analyze(t);
        return;
    }
    const GcnShaderIn* in = t->in;
    FlowKey key = {
        .insts = flow_cache.hash(t->insts, (size_t)t->ninst * sizeof *t->insts),
        .code_words = in->code_dwords, .fetch_words = in->fetch_dwords,
        .version = FLOW_VERSION, .nblocks = t->nblocks, .stage = in->stage,
        .input_ena = in->stage == GCN_STAGE_CS ? in->cs_pgm_rsrc2 : in->ps_input_ena,
        .input_addr = in->stage == GCN_STAGE_CS ? 0 : in->ps_input_addr,
        .spv_opt = t->spv_opt, .earlyz_opt = t->earlyz_opt, .struct_ext = t->struct_ext,
    };
    unsigned slot = flow_slot(&key);
    FlowEntry* learned = atomic_load(&flow_cache.learned[slot]);
    FlowEntry* e = learned && !memcmp(&key, &learned->key, sizeof key) ? learned : flow_cache.loaded[slot];
    if (e && !memcmp(&key, &e->key, sizeof key)) {
        flow_cache.hits++;
        if (e != learned) flow_cache.disk_hits++;
        t->exec_dynamic = e->exec_dynamic;
        t->may_discard = e->may_discard;
        for (int i = 0; i < t->nblocks; i++) {
            Block* b = t->blk + i;
            const FlowFacts* f = e->facts + i;
            b->fclass_in = f->fc;
            b->exec_state_in = (ExecState){f->exec, f->wqm, f->ones_lo, f->ones_hi};
            b->unif_in = (UnifState){f->unif_lo, f->unif_hi, f->scc};
            b->exec_in = f->dynamic;
            b->user_live_in = f->live;
        }
        return;
    }
    flow_cache.misses++;
    analyze(t);
    if (learned) return;
    unsigned size = (unsigned)flow_size(key.nblocks);
    if (atomic_fetch_add(&flow_cache.bytes, size) > FLOW_LIMIT - size) {
        atomic_fetch_sub(&flow_cache.bytes, size);
        return;
    }
    e = malloc(size);
    if (e) {
        e->key = key;
        e->exec_dynamic = t->exec_dynamic;
        e->may_discard = t->may_discard;
        for (int i = 0; i < t->nblocks; i++) {
            const Block* b = t->blk + i;
            const ExecState* s = &b->exec_state_in;
            e->facts[i] = (FlowFacts){b->fclass_in, s->ones_lo, s->ones_hi, b->unif_in.lo, b->unif_in.hi,
                                      b->user_live_in, s->exec_all_ones, s->exec_wqm_ones, b->unif_in.scc,
                                      b->exec_in, 0};
        }
        e->checksum = flow_checksum(e);
        if (atomic_compare_exchange_strong(&flow_cache.learned[slot], &learned, e)) {
            atomic_store(&flow_cache.dirty, 1);
            return;
        }
        free(e);
    }
    atomic_fetch_sub(&flow_cache.bytes, size);
}
