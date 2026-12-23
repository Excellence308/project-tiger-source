// SPDX-License-Identifier: GPL-2.0-or-later
// Included by draw.c after the pipeline workers. A driver cache alone cannot
// request a pipeline ahead of time. Remember the exact inputs to slow builds
// locally, then replay off-thread with the same layout and driver cache.
#pragma once
#ifdef __linux__
#include <fcntl.h>

#define WARM_MAX 2048
#define WARM_WORDS (256u << 10)  // at most 1 MiB of translated code per pipeline
#define WARM_BYTES (96u << 20)   // per set, counting shared shader code once
#define WARM_VERSION 2
#define WARM_REF (1u << 31)      // v2: same stage of an earlier record, zero-based
#define WARM_MIN_NS 1000000ull

// Bump the version for changes to shader ABI, pipeline state or file layout.
// No addresses, Vulkan handles, guest instructions or resource data on disk.
typedef struct {
    u32 version, vendor, device, driver, push_bytes, depth_bounds, depth_clamp;
    u8 uuid[VK_UUID_SIZE];
} WarmHeader;
typedef struct {
    PipeState state;
    u32 words[3];  // VS, GS, PS
    u32 data[];
} WarmRecord;
_Static_assert(sizeof(PipeState) == 76 && sizeof(WarmRecord) == 88, "prewarm format changed");

// Stages are immutable except for their lifetime bookkeeping under warm.mutex.
// A pinned recipe can outlive its removal from the learned byte budget.
typedef struct {
    u64 hash;
    int refs, active;
    u32 data[];
} WarmStage;
typedef struct {
    PipeState state;
    u32 words[3];
    WarmStage* stage[3];
} WarmRecipe;
typedef struct {
    WarmRecipe* recipe;
    struct PipeJob job;
    int link;                   // 1-based index in the immutable lookup chain
    int started, claimed, used;  // g_pj_m
} WarmItem;
typedef struct {
    WarmRecipe* recipe;
    u64 cost;
    int pinned;                 // borrowed by the current file snapshot
} WarmBuild;
static struct {
    WarmHeader header;
    char path[528];
    WarmItem items[WARM_MAX];    // immutable recipes once published
    int buckets[WARM_MAX];
    _Atomic int count;          // -1 while reading
    _Atomic u32 ready, late, hits, failed, pauses;
    _Atomic u32 skipped, compiled, retained, hidden, rejected;
    _Atomic u32 saved, saved_kib, shared_kib, budget_skips;
    int next;                   // g_pj_m
    u64 early[1024];            // g_pj_m until publication, immutable thereafter
    int have_early;
    pthread_mutex_t mutex;      // learned recipes and save only
    pthread_mutex_t save_mutex; // serialize writers, never taken by the renderer
    WarmBuild learned[WARM_MAX];
    WarmRecipe* retired[WARM_MAX]; // displaced while a snapshot was being written
    int nretired, nwait;
    size_t bytes;
    int n, dirty;
    _Atomic int usage_changed;
} warm = {.mutex = PTHREAD_MUTEX_INITIALIZER, .save_mutex = PTHREAD_MUTEX_INITIALIZER};

static WarmStage* warm_copy(const u32* code, u32 words, u64 hash) {
    WarmStage* s = malloc(sizeof *s + 4ull * words);
    if (s) {
        s->hash = hash;
        s->refs = 1;
        s->active = 0;
        memcpy(s->data, code, 4ull * words);
    }
    return s;
}

static void warm_free(WarmRecipe* r) {
    for (int i = 0; i < 3; i++)
        if (r->stage[i] && !--r->stage[i]->refs) free(r->stage[i]);
    free(r);
}

// Charge the first live reference and refund the last. This also lets us
// trial an eviction without freeing anything until the new recipe fits.
static size_t warm_charge(WarmRecipe* r, int add) {
    size_t bytes = sizeof *r;
    for (int i = 0; i < 3; i++) if (r->stage[i]) {
        WarmStage* s = r->stage[i];
        int before = s->active;
        s->active += add;
        if (!before || !s->active) bytes += sizeof *s + 4ull * r->words[i];
    }
    return bytes;
}

// Only used on new pipeline keys. Follow the actual base/crop module choice,
// including shared translations. No shader lookup by guest address.
static int warm_sources(const PipeKey* k, const ShaderEnt* vm, const ShaderEnt* pm,
                        const u32* code[3], u32 words[3]) {
    size_t left = WARM_WORDS;
    for (int i = 0; i < 3; i++) {
        void* mod = i == 0 ? k->vs : i == 1 ? k->gs : k->ps;
        words[i] = 0;
        if (!mod) continue;
        size_t n = 0;
        if (i == 1) {
            for (int j = 0; j < D.ngs; j++) if (D.gs[j].m == mod) {
                code[i] = D.gs[j].code;
                n = D.gs[j].words;
                break;
            }
        } else {
            const ShaderEnt* e = i ? pm : vm;
            if (!e) return 0;
            if (mod == e->module) { code[i] = e->spirv; n = e->spirv_words; }
            else if (mod == e->crop_module) { code[i] = e->crop_spirv; n = e->crop_spirv_words; }
        }
        if (!n || n > left || !code[i]) return 0;
        words[i] = (u32)n;
        left -= n;
    }
    return words[0] != 0;
}

// A draw during file I/O must neither wait for disk nor cancel unrelated
// replay. A collision in this filter can only suppress a speculative build.
// Reusing a pipeline below still requires an exact byte comparison.
static u16 warm_tag(const PipeState* state, const u32* code[3], const u32 words[3], const WarmRecipe* loaded) {
    u64 h = hash_bytes(state, sizeof *state);
    for (int i = 0; i < 3; i++) if (words[i]) {
        u64 hash = loaded ? loaded->stage[i]->hash : hash_bytes(code[i], 4ull * words[i]);
        h = h * 0x100000001b3ull ^ hash;
    }
    return (u16)(h ^ (h >> 32));
}

// Index just the fixed-size metadata. Even with many recipes, a miss does
// not need to hash shader code or walk the entire journal on the draw thread.
static unsigned warm_bucket(const PipeState* state, const u32 words[3]) {
    return (hash_bytes(state, sizeof *state) ^ hash_bytes(words, 3 * sizeof *words)) % WARM_MAX;
}

static u32 warm_dc_mask(void) {
    u32 mask = D.depth_clamp_ok ? 1u : 0u;
#ifdef VK_EXT_attachment_feedback_loop_layout
    if (D.feedback_loop_ok) mask |= 6u;
#endif
    return mask;
}

// Reader-side speculative pipeline lookahead (used under d1_split so the reader
// thread can kick compiles for upcoming passes ahead of the recorder thread).
// job must stay at offset 0: once adopted in-flight by prewarm_hint_claim(),
// pipe_join() owns and frees (struct PipeJob*)h upon completion.
#define HINT_BUCKETS 512
#define HINT_SEEN_SETS 2048
#define HINT_SEEN_WAYS 4
#define HINT_MAX_INFLIGHT 64
#define HINT_MAX_READY 256

typedef struct HintItem {
    struct PipeJob job;
    PipeState state;
    const u32* spirv[3];
    u32 words[3];
    unsigned bucket;
    struct HintItem* bnext;
    struct HintItem* qnext;
    struct HintItem *rprev, *rnext;
    u8 queued, urgent, ready, adopted;
} HintItem;
_Static_assert(offsetof(HintItem, job) == 0, "HintItem.job must be at offset 0");

static struct {
    const ShaderEnt *last_vm, *last_pm;
    PipeState last_state;
    u64 seen[HINT_SEEN_SETS][HINT_SEEN_WAYS];
    HintItem* buckets[HINT_BUCKETS];
    HintItem *q_head, *q_tail;
    HintItem *urgent_head, *urgent_tail;
    HintItem *ready_head, *ready_tail;
    int inflight, nready;
    _Atomic int live;
    _Atomic u32 queued, hits, late, compiled, evicted;
} hint;

static unsigned hint_bucket(const PipeState* state, const u32 words[3]) {
    return (unsigned)((hash_bytes(state, sizeof *state) ^ hash_bytes(words, 3 * sizeof *words)) % HINT_BUCKETS);
}

static void hint_unlink_bucket_locked(HintItem* h) {
    HintItem** pp = &hint.buckets[h->bucket];
    while (*pp && *pp != h) pp = &(*pp)->bnext;
    if (*pp == h) {
        *pp = h->bnext;
        h->bnext = NULL;
        atomic_fetch_sub_explicit(&hint.live, 1, memory_order_release);
    }
}

static void hint_unlink_ready_locked(HintItem* h) {
    if (!h->ready) return;
    if (h->rprev) h->rprev->rnext = h->rnext;
    else hint.ready_head = h->rnext;
    if (h->rnext) h->rnext->rprev = h->rprev;
    else hint.ready_tail = h->rprev;
    h->rprev = h->rnext = NULL;
    h->ready = 0;
    hint.nready--;
}

static int hint_remove_queue_locked(HintItem** head, HintItem** tail, HintItem* h) {
    HintItem *prev = NULL, *cur = *head;
    while (cur && cur != h) { prev = cur; cur = cur->qnext; }
    if (!cur) return 0;
    if (prev) prev->qnext = cur->qnext;
    else *head = cur->qnext;
    if (*tail == cur) *tail = prev;
    cur->qnext = NULL;
    return 1;
}

static int hint_warm_has(const PipeState* state, const u32* code[3], const u32 words[3]) {
    if (atomic_load_explicit(&warm.count, memory_order_acquire) <= 0) return 0;
    const WarmStage *matched[3] = {0}, *mismatch[3] = {0};
    for (int i = warm.buckets[warm_bucket(state, words)]; i; i = warm.items[i - 1].link) {
        const WarmRecipe* r = warm.items[i - 1].recipe;
        if (memcmp(&r->state, state, sizeof r->state) ||
            memcmp(r->words, words, sizeof r->words)) continue;
        int j = 0;
        for (; j < 3; j++) {
            if (!words[j] || matched[j] == r->stage[j]) continue;
            if (mismatch[j] == r->stage[j] || memcmp(code[j], r->stage[j]->data, 4ull * words[j])) {
                mismatch[j] = r->stage[j];
                break;
            }
            matched[j] = r->stage[j];
        }
        if (j == 3) return 1;
    }
    return 0;
}

static void prewarm_learn(const PipeKey* k, const ShaderEnt* vm, const ShaderEnt* pm, u64 wait_ns, u64 build_ns);

static int prewarm_hint_claim(struct PipeEnt* slot, const ShaderEnt* vm, const ShaderEnt* pm,
                              const u32* code[3], const u32 words[3]) {
    unsigned b = hint_bucket(&slot->key.state, words);
    pthread_mutex_lock(&g_pj_m);
    HintItem* h = hint.buckets[b];
    for (; h; h = h->bnext) {
        if (memcmp(&h->state, &slot->key.state, sizeof h->state) ||
            memcmp(h->words, words, sizeof h->words)) continue;
        int j = 0;
        for (; j < 3; j++) {
            if (!words[j]) continue;
            if (h->spirv[j] != code[j] && memcmp(h->spirv[j], code[j], 4ull * words[j])) break;
        }
        if (j == 3) break;
    }
    if (!h) {
        pthread_mutex_unlock(&g_pj_m);
        return 0;
    }
    hint_unlink_bucket_locked(h);
    int done = atomic_load_explicit(&h->job.done, memory_order_relaxed);
    if (done) {
        hint_unlink_ready_locked(h);
        VkPipeline p = h->job.p;
        u64 build_ns = h->job.build_ns;
        pthread_mutex_unlock(&g_pj_m);
        free(h);
        if (!p) return 0;
        slot->p = p;
        hint.hits++;
        if (build_ns >= WARM_MIN_NS) prewarm_learn(&slot->key, vm, pm, 0, build_ns);
        return 1;
    }
    h->adopted = 1;
    if (h->queued && hint_remove_queue_locked(&hint.q_head, &hint.q_tail, h)) {
        h->queued = 0;
        h->urgent = 1;
        h->qnext = NULL;
        if (hint.urgent_tail) hint.urgent_tail->qnext = h;
        else hint.urgent_head = h;
        hint.urgent_tail = h;
        pthread_cond_signal(&g_pj_c);
    }
    slot->job = &h->job;
    hint.late++;
    pthread_mutex_unlock(&g_pj_m);
    return 1;
}

__attribute__((unused)) static void prewarm_hint(const PipeState* state, const ShaderEnt* vm, const ShaderEnt* pm) {
    if (!state || !vm || !vm->spirv || !vm->spirv_words) return;
    if (pm && (!pm->spirv || !pm->spirv_words)) return;
    static int off = -1;
    if (__builtin_expect(off < 0, 0))
        off = getenv("D1_SYNC_PIPELINES") != NULL || getenv("D1_NO_PIPELINE_LOOKAHEAD") != NULL;
    if (__builtin_expect(off, 0)) return;
    if (__builtin_expect(vm == hint.last_vm && pm == hint.last_pm &&
                         !memcmp(state, &hint.last_state, sizeof *state), 1))
        return;
    hint.last_vm = vm;
    hint.last_pm = pm;
    hint.last_state = *state;
    u64 sh = hash_bytes(state, sizeof *state);
    u64 ptrs[2] = {(uintptr_t)vm, (uintptr_t)pm};
    u64 tag = (sh ^ hash_bytes(ptrs, sizeof ptrs)) | 1ull;
    u64* set = hint.seen[(unsigned)(tag ^ (tag >> 32)) & (HINT_SEEN_SETS - 1)];
    for (int w = 0; w < HINT_SEEN_WAYS; w++) {
        if (set[w] == tag) {
            if (w) {
                u64 t = set[w];
                memmove(&set[1], &set[0], (size_t)w * sizeof t);
                set[0] = t;
            }
            return;
        }
    }
    memmove(&set[1], &set[0], (HINT_SEEN_WAYS - 1) * sizeof *set);
    set[0] = tag;
    if (vm->spirv_words > WARM_WORDS || (pm && pm->spirv_words > WARM_WORDS - vm->spirv_words))
        return;
    const u32* code[3] = {vm->spirv, NULL, pm ? pm->spirv : NULL};
    u32 words[3] = {(u32)vm->spirv_words, 0, pm ? (u32)pm->spirv_words : 0};
    if (hint_warm_has(state, code, words)) return;
    HintItem* h = calloc(1, sizeof *h);
    if (!h) return;
    unsigned b = hint_bucket(state, words);
    h->state = *state;
    memcpy(h->spirv, code, sizeof code);
    memcpy(h->words, words, sizeof words);
    h->bucket = b;
    HintItem* ev = NULL;
    pthread_mutex_lock(&g_pj_m);
    if (hint.inflight >= HINT_MAX_INFLIGHT) {
        pthread_mutex_unlock(&g_pj_m);
        free(h);
        return;
    }
    for (HintItem* c = hint.buckets[b]; c; c = c->bnext) {
        if (memcmp(&c->state, state, sizeof c->state) || memcmp(c->words, words, sizeof c->words)) continue;
        int j = 0;
        for (; j < 3; j++) {
            if (!words[j]) continue;
            if (c->spirv[j] != code[j] && memcmp(c->spirv[j], code[j], 4ull * words[j])) break;
        }
        if (j == 3) {
            pthread_mutex_unlock(&g_pj_m);
            free(h);
            return;
        }
    }
    if (hint.nready >= HINT_MAX_READY && hint.ready_head) {
        ev = hint.ready_head;
        hint_unlink_bucket_locked(ev);
        hint_unlink_ready_locked(ev);
        hint.evicted++;
    }
    h->bnext = hint.buckets[b];
    hint.buckets[b] = h;
    h->queued = 1;
    if (hint.q_tail) hint.q_tail->qnext = h;
    else hint.q_head = h;
    hint.q_tail = h;
    hint.inflight++;
    atomic_fetch_add_explicit(&hint.live, 1, memory_order_release);
    hint.queued++;
    pthread_cond_signal(&g_pj_c);
    pthread_mutex_unlock(&g_pj_m);
    if (ev) {
        if (ev->job.p && vkDestroyPipeline) vkDestroyPipeline(D.dev, ev->job.p, NULL);
        free(ev);
    }
}

__attribute__((unused)) static struct PipeJob* prewarm_hint_pop_locked(void) {
    HintItem* h = hint.urgent_head;
    if (h) {
        hint.urgent_head = h->qnext;
        if (!hint.urgent_head) hint.urgent_tail = NULL;
        h->urgent = 0;
    } else if ((h = hint.q_head) != NULL) {
        hint.q_head = h->qnext;
        if (!hint.q_head) hint.q_tail = NULL;
        h->queued = 0;
    } else {
        return NULL;
    }
    h->qnext = NULL;
    return &h->job;
}

__attribute__((unused)) static void prewarm_hint_run(struct PipeJob* j) {
    HintItem* h = (HintItem*)j;
    VkShaderModule m[3] = {0};
    VkPipeline p = VK_NULL_HANDLE;
    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);
    for (int i = 0; i < 3; i++) if (h->words[i]) {
        m[i] = make_module(h->spirv[i], h->words[i]);
        if (!m[i]) goto out;
    }
    PipeKey k = {.vs = m[0], .gs = m[1], .ps = m[2], .state = h->state};
    if (!d1vk_cache_control() ||
        create_pipeline(&k, VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT, &p) == VK_PIPELINE_COMPILE_REQUIRED) {
        hint.compiled++;
        create_pipeline(&k, 0, &p);
    }
out:
    for (int i = 0; i < 3; i++) if (m[i]) vkDestroyShaderModule(D.dev, m[i], NULL);
    clock_gettime(CLOCK_MONOTONIC, &end);
    j->build_ns = (u64)((end.tv_sec - start.tv_sec) * 1000000000ll + end.tv_nsec - start.tv_nsec);
    pthread_mutex_lock(&g_pj_m);
    hint.inflight--;
    j->p = p;
    atomic_store_explicit(&j->done, 1, memory_order_relaxed);
    if (!h->adopted) {
        h->rprev = hint.ready_tail;
        h->rnext = NULL;
        if (hint.ready_tail) hint.ready_tail->rnext = h;
        else hint.ready_head = h;
        hint.ready_tail = h;
        h->ready = 1;
        hint.nready++;
    }
    pthread_cond_broadcast(&g_pj_done);
    pthread_mutex_unlock(&g_pj_m);
}

__attribute__((unused)) static void prewarm_hint_reset(void) {
    pthread_mutex_lock(&g_pj_m);
    for (int i = 0; i < HINT_BUCKETS; i++) {
        HintItem* h = hint.buckets[i];
        hint.buckets[i] = NULL;
        while (h) {
            HintItem* next = h->bnext;
            if (h->job.p && vkDestroyPipeline) vkDestroyPipeline(D.dev, h->job.p, NULL);
            free(h);
            h = next;
        }
    }
    hint.q_head = hint.q_tail = NULL;
    hint.urgent_head = hint.urgent_tail = NULL;
    hint.ready_head = hint.ready_tail = NULL;
    hint.inflight = hint.nready = 0;
    atomic_store_explicit(&hint.live, 0, memory_order_release);
    hint.queued = hint.hits = hint.late = hint.compiled = hint.evicted = 0;
    pthread_mutex_unlock(&g_pj_m);
    hint.last_vm = hint.last_pm = NULL;
    memset(&hint.last_state, 0, sizeof hint.last_state);
    memset(hint.seen, 0, sizeof hint.seen);
}

static int prewarm_claim(struct PipeEnt* slot, const ShaderEnt* vm, const ShaderEnt* pm) {
    int n = atomic_load(&warm.count);
    int have_hint = atomic_load_explicit(&hint.live, memory_order_acquire) != 0;
    if (!n && !have_hint) return 0;
    const u32* code[3];
    u32 words[3];
    if (!warm_sources(&slot->key, vm, pm, code, words)) return 0;
    if (n < 0) {
        u16 tag = warm_tag(&slot->key.state, code, words, NULL);
        pthread_mutex_lock(&g_pj_m);
        n = atomic_load(&warm.count);
        if (n < 0) {
            warm.early[tag >> 6] |= 1ull << (tag & 63);
            warm.have_early = 1;
        }
        pthread_mutex_unlock(&g_pj_m);
    }
    if (n > 0) {
        // Same-sized variants can share a large VS. Compare that immutable
        // stage once per lookup even when many pixel shaders share the bucket.
        const WarmStage* matched[3] = {0}, *mismatch[3] = {0};
        for (int i = warm.buckets[warm_bucket(&slot->key.state, words)]; i; i = warm.items[i - 1].link) {
            WarmItem* w = &warm.items[i - 1];
            const WarmRecipe* r = w->recipe;
            if (memcmp(&r->state, &slot->key.state, sizeof r->state) ||
                memcmp(r->words, words, sizeof r->words)) continue;
            int j = 0;
            for (; j < 3; j++) {
                if (matched[j] == r->stage[j]) continue;
                if (mismatch[j] == r->stage[j] || memcmp(code[j], r->stage[j]->data, words[j] * 4)) {
                    mismatch[j] = r->stage[j];
                    break;
                }
                matched[j] = r->stage[j];
            }
            if (j != 3) continue;
            pthread_mutex_lock(&g_pj_m);
            w->claimed = 1;
            int found = w->started && (!w->job.done || w->job.p);
            // Demand can beat replay while the workers yield to other builds.
            // A fast driver hit then bypasses prewarm_learn entirely. Preserve
            // the exact match in the next snapshot without reporting a replay hit.
            if (!w->used && (!w->started || found)) {
                w->used = 1;
                warm.usage_changed = 1;
            }
            if (found) {
                // A completed replay is already a cache hit. No deferred draw
                // group or second acquisition of the job mutex is needed.
                if (w->job.done) {
                    slot->p = w->job.p;
                    warm.hits++;
                } else {
                    slot->job = &w->job;
                    warm.late++;
                }
            }
            pthread_mutex_unlock(&g_pj_m);
            if (found) return 1;
            break;
        }
    }
    if (have_hint) return prewarm_hint_claim(slot, vm, pm, code, words);
    return 0;
}

// New slow builds only. Match by content across module handles. Neither
// the hash nor the module handle alone establishes shader identity.
static WarmStage* warm_share(const u32* code, u32 words, int stage) {
    u64 hash = hash_bytes(code, 4ull * words);
    for (int j = 0; j < warm.n; j++) {
        WarmRecipe* r = warm.learned[j].recipe;
        WarmStage* s = r->stage[stage];
        if (r->words[stage] == words && s->hash == hash && !memcmp(s->data, code, 4ull * words)) {
            s->refs++;
            return s;
        }
    }
    return warm_copy(code, words, hash);
}

// Rank visible waits ahead of expensive builds hidden by other work. A
// different pass order on the next launch can expose the latter as stalls.
static void prewarm_learn(const PipeKey* k, const ShaderEnt* vm, const ShaderEnt* pm, u64 wait_ns, u64 build_ns) {
    int waited = wait_ns >= WARM_MIN_NS;
    u64 ns = waited ? wait_ns : build_ns;
    if (!warm.path[0] || D.pcache_readonly || ns < WARM_MIN_NS) return;
    const u32* code[3];
    u32 words[3];
    if (!warm_sources(k, vm, pm, code, words) || pthread_mutex_trylock(&warm.mutex)) {
        warm.rejected++;
        return;
    }
    int pos = waited ? 0 : warm.nwait;
    int end = waited ? warm.nwait : warm.n;
    while (pos < end && warm.learned[pos].cost >= ns) pos++;
    if (pos == WARM_MAX) goto reject;
    WarmRecipe* r = calloc(1, sizeof *r);
    if (!r) goto reject;
    r->state = k->state;
    memcpy(r->words, words, sizeof words);
    for (int i = 0; i < 3; i++) if (words[i]) {
        r->stage[i] = warm_share(code[i], words[i], i);
        if (!r->stage[i]) { warm_free(r); goto reject; }
    }
    // Aliased handles must not evict another key before the save deduplicates
    // it. Keep the strongest observation, promoting hidden work to a wait.
    for (int j = 0; j < warm.n; j++) {
        WarmBuild b = warm.learned[j];
        if (memcmp(b.recipe->stage, r->stage, sizeof r->stage) ||
            memcmp(&b.recipe->state, &r->state, sizeof r->state)) continue;
        warm_free(r);
        if (j >= pos) {
            memmove(&warm.learned[pos + 1], &warm.learned[pos], (j - pos) * sizeof b);
            b.cost = ns;
            warm.learned[pos] = b;
            if (waited && j >= warm.nwait) warm.nwait++;
            goto changed;
        }
        goto out;
    }
    int keep = warm.n;
    size_t total = warm.bytes + warm_charge(r, 1);
    while (keep > pos && (keep == WARM_MAX || total > WARM_BYTES))
        total -= warm_charge(warm.learned[--keep].recipe, -1);
    if (total > WARM_BYTES) {
        while (keep < warm.n) warm_charge(warm.learned[keep++].recipe, 1);
        warm_charge(r, -1);
        warm_free(r);
        goto reject;
    }
    warm.rejected += warm.n - keep;
    while (warm.n > keep) {
        WarmBuild* b = &warm.learned[--warm.n];
        if (b->pinned) warm.retired[warm.nretired++] = b->recipe;
        else warm_free(b->recipe);
    }
    if (warm.nwait > keep) warm.nwait = keep;
    memmove(&warm.learned[pos + 1], &warm.learned[pos], (keep - pos) * sizeof(WarmBuild));
    warm.learned[pos] = (WarmBuild){.recipe = r, .cost = ns};
    warm.bytes = total;
    warm.n++;
    warm.nwait += waited;
changed:
    warm.retained = warm.nwait;
    warm.hidden = warm.n - warm.nwait;
    warm.dirty = 1;
    goto out;
reject:
    warm.rejected++;
out:
    pthread_mutex_unlock(&warm.mutex);
}

// A full set of new waits used to evict every successful replay, precisely
// because a ready pipeline no longer incurs a wait. Alternate new waits and
// reused recipes in rank order, then overlapped builds and unused entries.
static void warm_candidates(WarmRecipe** order, int old) {
    int next = 0;
    for (int i = 0; i < warm.n; i++) warm.learned[i].pinned = 1;
    pthread_mutex_lock(&g_pj_m);
    for (int i = 0; i < old; i++)
        if (warm.items[i].used) {
            if (next < warm.nwait) *order++ = warm.learned[next++].recipe;
            *order++ = warm.items[i].recipe;
        }
    while (next < warm.n) *order++ = warm.learned[next++].recipe;
    for (int i = 0; i < old; i++)
        if (!warm.items[i].used) *order++ = warm.items[i].recipe;
    pthread_mutex_unlock(&g_pj_m);
}

// Encode against the accepted prefix only. A skipped or evicted recipe
// can never be the target of a reference. The two generations have separate
// stage allocations, so compare the bytes on a hash match across generations.
static int warm_same_stage(const WarmRecipe* a, const WarmRecipe* b, int i) {
    WarmStage *x = a->stage[i], *y = b->stage[i];
    return x == y || (a->words[i] == b->words[i] && x->hash == y->hash &&
                      !memcmp(x->data, y->data, 4ull * a->words[i]));
}

typedef struct {
    WarmRecipe* recipe;
    u16 stage[3]; // first record with these exact bytes, one-based, zero if absent
} WarmStored;
typedef struct { u32 count, kib, shared_kib, budget_skips; } WarmStats;

static int warm_write(FILE* f, WarmRecipe** order, int count, WarmStats* stats) {
    WarmRecord* rec = malloc(sizeof *rec + WARM_WORDS * 4);
    if (!rec) return 0;
    WarmStored saved[WARM_MAX];
    size_t left = WARM_BYTES, shared = 0, written = sizeof warm.header;
    int n = 0, skipped = 0;
    int ok = fwrite(&warm.header, sizeof warm.header, 1, f) == 1;
    for (int i = 0; ok && i < count; i++) {
        if (n == WARM_MAX) { skipped += count - i; break; }
        WarmRecipe* r = order[i];
        WarmStored entry = {.recipe = r};
        rec->state = r->state;
        size_t charge = sizeof *r, reuse = 0;
        u32* data = rec->data;
        for (int k = 0; k < 3; k++) {
            rec->words[k] = r->words[k];
            if (!r->words[k]) continue;
            int j = 0;
            for (; j < n; j++)
                if (saved[j].stage[k] == j + 1 && warm_same_stage(saved[j].recipe, r, k)) break;
            entry.stage[k] = j + 1;
            if (j < n) {
                rec->words[k] = WARM_REF | (u32)j;
                reuse += 4ull * r->words[k];
            } else {
                charge += sizeof(WarmStage) + 4ull * r->words[k];
                memcpy(data, r->stage[k]->data, 4ull * r->words[k]);
                data += r->words[k];
            }
        }
        if (charge > left) { skipped++; continue; }
        // Comparing canonical stage indices avoids repeatedly comparing a
        // large shared shader against every pipeline with the same state.
        int j = 0;
        for (; j < n; j++)
            if (!memcmp(saved[j].stage, entry.stage, sizeof entry.stage) &&
                !memcmp(&saved[j].recipe->state, &r->state, sizeof r->state)) break;
        if (j < n) continue;
        size_t bytes = sizeof *rec + (data - rec->data) * 4;
        u64 meta[2] = {bytes, hash_bytes(rec, bytes)};
        ok = fwrite(meta, sizeof meta, 1, f) == 1 && fwrite(rec, bytes, 1, f) == 1;
        left -= charge;
        shared += reuse;
        written += sizeof meta + bytes;
        saved[n++] = entry;
    }
    free(rec);
    *stats = (WarmStats){n, written / 1024, shared / 1024, skipped};
    return ok;
}

static void prewarm_save(void) {
    if (D.pcache_readonly) return;
    pthread_mutex_lock(&warm.save_mutex);
    pthread_mutex_lock(&warm.mutex);
    int old = atomic_load(&warm.count);
    if (warm.n && atomic_exchange(&warm.usage_changed, 0)) warm.dirty = 1;
    // Never replace a journal still being read with a partial snapshot.
    if (warm.dirty && old >= 0) {
        // Borrow immutable recipes only. Learning can continue during checksum,
        // deduplication and disk I/O, even if it evicts every borrowed entry.
        int count = warm.n + old;
        WarmRecipe* order[2 * WARM_MAX];
        warm_candidates(order, old);
        warm.dirty = 0;
        pthread_mutex_unlock(&warm.mutex);
        char tmp[556];
        snprintf(tmp, sizeof tmp, "%s.XXXXXX", warm.path);
        int fd = mkstemp(tmp);
        if (fd >= 0) {
            FILE* f = fdopen(fd, "wb");
            WarmStats stats;
            int ok = f && warm_write(f, order, count, &stats);
            if (f) ok &= fclose(f) == 0;
            else close(fd);
            if (!ok || rename(tmp, warm.path)) { unlink(tmp); fd = -1; }
            else {
                warm.saved = stats.count;
                warm.saved_kib = stats.kib;
                warm.shared_kib = stats.shared_kib;
                warm.budget_skips = stats.budget_skips;
            }
        }
        pthread_mutex_lock(&warm.mutex);
        if (fd < 0) warm.dirty = 1;
        for (int i = 0; i < warm.n; i++) warm.learned[i].pinned = 0;
        while (warm.nretired) warm_free(warm.retired[--warm.nretired]);
    }
    pthread_mutex_unlock(&warm.mutex);
    pthread_mutex_unlock(&warm.save_mutex);
}

// This is a trusted per-user cache like pipelines.bin. Reject foreign files,
// stale layouts, corruption and malformed stage boundaries before Vulkan.
static int warm_valid(const WarmRecipe* r, u32 refs) {
    const PipeState* s = &r->state;
    if (!r->words[0] || s->topo_class > 2 ||
        (r->words[1] && s->topo_class != 2) || (s->depth_clamp & ~warm_dc_mask()) ||
        (s->depth && s->depth != (D.dfmt ? D.dfmt : VK_FORMAT_D32_SFLOAT))) return 0;
    for (int i = 0; i < 8; i++) {
        if (s->blend[i] != pipeline_blend(s->blend[i])) return 0;
        if (!s->color[i]) {
            if (s->blend[i] || ((s->target_mask >> (4 * i)) & 15)) return 0;
            continue;
        }
        int ok = 0;
        for (u32 fmt = 1; !ok && fmt <= 19; fmt++)
            for (u32 num = 0; num < 8; num++) if (cb_format(fmt, num) == s->color[i]) ok = 1;
        if (!ok) return 0;
    }
    for (int i = 0; i < 3; i++) {
        u32 n = r->words[i];
        if (!n || (refs & (1u << i))) continue; // earlier, already validated in the same stage
        const u32* p = r->stage[i]->data;
        if (n < 5 || p[0] != 0x07230203 || p[1] != 0x00010500 || p[2] != 0x00D1D100 ||
            !p[3] || p[3] > 0x3fffff || p[4]) return 0;
        int entry = 0;
        for (u32 j = 5; j < n;) {
            u32 len = p[j] >> 16;
            if (!len || len > n - j) return 0;
            if ((p[j] & 0xffff) == SpvOpEntryPoint) {
                if (len < 5 || p[j+1] != (i == 0 ? 0u : i == 1 ? 3u : 4u) ||
                    memcmp(p + j + 3, "main", 5)) return 0;
                entry++;
            }
            j += len;
        }
        if (entry != 1) return 0;
    }
    return 1;
}

static WarmRecipe* warm_decode(const WarmRecord* rec, size_t bytes, int prefix, size_t* left) {
    if (bytes < sizeof *rec || bytes > *left) return NULL;
    WarmRecipe* r = calloc(1, sizeof *r);
    if (!r) return NULL;
    r->state = rec->state;
    size_t charge = sizeof *r, remain = bytes - sizeof *rec;
    u32 refs = 0, words = WARM_WORDS;
    const u32* data = rec->data;
    for (int i = 0; i < 3; i++) {
        u32 n = rec->words[i];
        if (!n) continue;
        if (n & WARM_REF) {
            u32 j = n & ~WARM_REF;
            if (j >= (u32)prefix) goto invalid;
            WarmRecipe* prev = warm.items[j].recipe;
            n = prev->words[i];
            if (!n || n > words) goto invalid;
            r->stage[i] = prev->stage[i];
            r->stage[i]->refs++;
            refs |= 1u << i;
        } else {
            if (n > words || n * 4 > remain) goto invalid;
            charge += sizeof(WarmStage) + n * 4;
            if (charge > *left) goto invalid;
            r->stage[i] = warm_copy(data, n, hash_bytes(data, 4ull * n));
            if (!r->stage[i]) goto invalid;
            data += n;
            remain -= n * 4;
        }
        r->words[i] = n;
        words -= n;
    }
    if (remain || charge > *left || !warm_valid(r, refs)) goto invalid;
    *left -= charge;
    return r;
invalid:
    warm_free(r);
    return NULL;
}

static int warm_load(void) {
    int fd = open(warm.path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return 0;
    struct stat st;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_uid != geteuid() || (st.st_mode & 077)) {
        close(fd);
        return 0;
    }
    FILE* f = fdopen(fd, "rb");
    if (!f) { close(fd); return 0; }
    WarmHeader header;
    memset(warm.buckets, 0, sizeof warm.buckets);
    int n = 0;
    WarmHeader legacy = warm.header;
    legacy.version = 1;
    if (fread(&header, sizeof header, 1, f)) {
        if (!memcmp(&header, &warm.header, sizeof header) || !memcmp(&header, &legacy, sizeof header)) {
            u64 meta[2];
            size_t left = WARM_BYTES;
            const char* stop = NULL;
            WarmRecord* rec = malloc(sizeof *rec + WARM_WORDS * 4);
            while (rec && n < WARM_MAX && fread(meta, sizeof meta, 1, f)) {
                if (meta[0] > left || meta[0] < sizeof *rec || meta[0] > sizeof *rec + WARM_WORDS * 4) {
                    stop = "bad record size";
                    break;
                }
                if (!fread(rec, meta[0], 1, f)) {
                    stop = "truncated record";
                    break;
                }
                if (hash_bytes(rec, meta[0]) != meta[1]) {
                    stop = "checksum mismatch";
                    break;
                }
                WarmRecipe* r = warm_decode(rec, meta[0], header.version == 1 ? 0 : n, &left);
                if (!r) {
                    stop = "invalid or unsupported recipe";
                    break;
                }
                unsigned bucket = warm_bucket(&r->state, r->words);
                warm.items[n].recipe = r;
                warm.items[n].link = warm.buckets[bucket];
                warm.buckets[bucket] = ++n;
            }
            if (stop)
                d1_log("[draw] pipeline prewarm: stopped reading %s at record %d (%s)", warm.path, n, stop);
            free(rec);
        } else {
            d1_log("[draw] pipeline prewarm: ignoring %s (header mismatch: v%u vs v%u, driver %#x vs %#x, push %u vs %u)",
                   warm.path, header.version, warm.header.version, header.driver, warm.header.driver,
                   header.push_bytes, warm.header.push_bytes);
        }
    }
    fclose(f);
    return n;
}

static VkPipeline warm_create(const WarmRecipe* r) {
    VkShaderModule m[3] = {0};
    VkPipeline p = VK_NULL_HANDLE;
    for (int i = 0; i < 3; i++) if (r->words[i]) {
        m[i] = make_module(r->stage[i]->data, r->words[i]);
        if (!m[i]) goto out;
    }
    PipeKey k = {.vs = m[0], .gs = m[1], .ps = m[2], .state = r->state};
    // The cache was created without EXTERNALLY_SYNCHRONIZED. The driver
    // synchronizes concurrent lookups/updates just as for demand compiles.
    if (!d1vk_cache_control() ||
        create_pipeline(&k, VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT, &p) == VK_PIPELINE_COMPILE_REQUIRED) {
        warm.compiled++;
        create_pipeline(&k, 0, &p);
    }
out:
    for (int i = 0; i < 3; i++) if (m[i]) vkDestroyShaderModule(D.dev, m[i], NULL);
    return p;
}

static void* warm_replay(void* helper) {
    int n = atomic_load(&warm.count);
    for (;;) {
        pthread_mutex_lock(&g_pj_m);
        // Retire the helper and pause new speculation when real compiles
        // back up. Only the replay thread waits. No job is claimed until
        // demand workers have caught up, so draws can still take any key.
        if (!helper && warm.next < n && g_pj_head) {
            warm.pauses++;
            do pthread_cond_wait(&g_pj_done, &g_pj_m); while (g_pj_head);
        }
        if (warm.next == n || (helper && g_pj_head)) {
            pthread_mutex_unlock(&g_pj_m);
            break;
        }
        WarmItem* w = &warm.items[warm.next++];
        pthread_mutex_unlock(&g_pj_m);
        int early = 0;
        if (warm.have_early) {
            const WarmRecipe* r = w->recipe;
            u16 tag = warm_tag(&r->state, NULL, r->words, r);
            early = (warm.early[tag >> 6] >> (tag & 63)) & 1;
        }
        pthread_mutex_lock(&g_pj_m);
        if (early || w->claimed) {
            pthread_mutex_unlock(&g_pj_m);
            warm.skipped++;
            continue;
        }
        w->started = w->job.prewarm = 1;
        pthread_mutex_unlock(&g_pj_m);
        VkPipeline p = warm_create(w->recipe);
        pipe_publish(&w->job, p);
        if (p) warm.ready++;
        else warm.failed++;
    }
    return NULL;
}

static void* prewarm_worker(void* arg) {
    int n = warm_load();
    pthread_mutex_lock(&g_pj_m);
    warm.next = 0;
    atomic_store(&warm.count, n);
    pthread_mutex_unlock(&g_pj_m);
    if (n) {
        // A long driver compile at the head must not strand cheap probes.
        // Only the background loader waits for its helper, never startup.
        pthread_t th;
        int extra = n > 1 && sysconf(_SC_NPROCESSORS_ONLN) >= 8 &&
                    !pthread_create(&th, NULL, warm_replay, &warm);
        if (extra) pthread_setname_np(th, "d1 prewarm");
        warm_replay(NULL);
        if (extra) pthread_join(th, NULL);
    }
    return NULL;
}

static void prewarm_start(void) {
    if (!D.pcache || !D.pcache_path[0] || getenv("D1_NO_PIPELINE_PREWARM") ||
        getenv("D1_SYNC_PIPELINES") || getenv("D1_NO_PIPELINE_CACHE")) return;
    VkPhysicalDeviceProperties pp;
    vkGetPhysicalDeviceProperties(d1vk_physical(), &pp);
    warm.header = (WarmHeader){WARM_VERSION, pp.vendorID, pp.deviceID, pp.driverVersion,
                              D.crop_uv_on ? GCN_PUSH_CROP_SIZE : GCN_PUSH_SIZE,
                              D.depth_bounds_ok, D.depth_clamp_ok};
    memcpy(warm.header.uuid, pp.pipelineCacheUUID, VK_UUID_SIZE);
    snprintf(warm.path, sizeof warm.path, "%s.warm", D.pcache_path);
    pthread_t th;
    atomic_store(&warm.count, -1);
    if (pthread_create(&th, NULL, prewarm_worker, NULL)) { atomic_store(&warm.count, 0); return; }
    pthread_setname_np(th, "d1 prewarm");
    pthread_detach(th);
}

static void prewarm_stats(void) {
    if (warm.path[0])
        d1_log("[draw] pipeline prewarm: %u built, %u failed, %u ready on demand, %u in flight on demand, "
               "%lu replay waits (%.2f ms), %u compile attempts, %u skipped, %u waits retained, "
               "%u overlapped builds retained, %u not retained, %u pauses for demand, "
               "last save %u recipes (%u KiB, %u KiB shared), %u candidates skipped for space",
               warm.ready, warm.failed, warm.hits, warm.late,
               D.replay_waits, D.replay_wait_ns / 1e6,
               warm.compiled, warm.skipped, warm.retained, warm.hidden, warm.rejected, warm.pauses,
               warm.saved, warm.saved_kib, warm.shared_kib, warm.budget_skips);
    if (hint.queued)
        d1_log("[draw] pipeline lookahead (reader): %u queued, %u ready on demand, %u in flight on demand, "
               "%u compile attempts, %u evicted unused",
               hint.queued, hint.hits, hint.late, hint.compiled, hint.evicted);
}
#else
static void prewarm_start(void) {}
static void prewarm_save(void) {}
static void prewarm_stats(void) {}
static int prewarm_claim(struct PipeEnt* slot, const ShaderEnt* vm, const ShaderEnt* pm) { return 0; }
static void prewarm_learn(const PipeKey* k, const ShaderEnt* vm, const ShaderEnt* pm, u64 wait_ns, u64 build_ns) {}
__attribute__((unused)) static void prewarm_hint(const PipeState* state, const ShaderEnt* vm, const ShaderEnt* pm) { (void)state; (void)vm; (void)pm; }
__attribute__((unused)) static struct PipeJob* prewarm_hint_pop_locked(void) { return NULL; }
__attribute__((unused)) static void prewarm_hint_run(struct PipeJob* j) { (void)j; }
__attribute__((unused)) static void prewarm_hint_reset(void) {}
#endif
