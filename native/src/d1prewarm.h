// SPDX-License-Identifier: GPL-2.0-or-later
// Included by draw.c after the pipeline workers. A driver cache alone cannot
// request a pipeline ahead of time. Remember the exact inputs to slow builds
// locally, then replay on one worker with the same layout and driver cache.
#pragma once
#ifdef __linux__
#include <fcntl.h>

#define WARM_MAX 32
#define WARM_WORDS (64u << 10)  // at most 256 KiB of translated code per pipeline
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
} WarmRecipe;
_Static_assert(sizeof(PipeState) == 76 && sizeof(WarmRecipe) == 88, "prewarm format changed");
typedef struct {
    WarmRecipe* recipe;
    struct PipeJob job;
    int started, claimed;  // g_pj_m
} WarmItem;
static struct {
    WarmHeader header;
    char path[528];
    WarmItem items[WARM_MAX];    // immutable recipes once published
    _Atomic int count;          // -1 while reading
    _Atomic u32 ready, late, hits, failed;
    pthread_mutex_t mutex;      // learned recipes and save only
    WarmRecipe* learned[WARM_MAX];
    u64 cost[WARM_MAX];
    int n, dirty;
} warm = {.mutex = PTHREAD_MUTEX_INITIALIZER};

static size_t warm_size(const WarmRecipe* r) {
    return sizeof *r + 4ull * ((u64)r->words[0] + r->words[1] + r->words[2]);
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
            if (mod == e->module) { code[i] = e->spirv; n = e->spirv_words; }
            else if (mod == e->crop_module) { code[i] = e->crop_spirv; n = e->crop_spirv_words; }
        }
        if (!n || n > left || !code[i]) return 0;
        words[i] = (u32)n;
        left -= n;
    }
    return words[0] != 0;
}

static int prewarm_claim(struct PipeEnt* slot, const ShaderEnt* vm, const ShaderEnt* pm) {
    // Never block demand behind disk I/O. If demand wins the startup race,
    // suppress replay rather than compiling already requested keys twice.
    int n = atomic_load(&warm.count);
    if (n < 0 && atomic_compare_exchange_strong(&warm.count, &n, 0)) return 0;
    if (!n) return 0;
    const u32* code[3];
    u32 words[3];
    if (!warm_sources(&slot->key, vm, pm, code, words)) return 0;
    for (int i = 0; i < n; i++) {
        WarmItem* w = &warm.items[i];
        const WarmRecipe* r = w->recipe;
        if (memcmp(&r->state, &slot->key.state, sizeof r->state) ||
            memcmp(r->words, words, sizeof r->words)) continue;
        const u32* p = r->data;
        int j = 0;
        for (; j < 3; p += words[j++])
            if (words[j] && memcmp(code[j], p, words[j] * 4)) break;
        if (j != 3) continue;
        pthread_mutex_lock(&g_pj_m);
        w->claimed = 1;
        if (w->started && (!w->job.done || w->job.p)) {
            slot->job = &w->job;
            if (w->job.done) warm.hits++;
            else warm.late++;
        }
        pthread_mutex_unlock(&g_pj_m);
        return slot->job != NULL;
    }
    return 0;
}

// Keep only this run's largest successful waits. Never block a draw on a
// journal write. The snapshot owns every byte before the next draw.
static void prewarm_learn(const PipeKey* k, const ShaderEnt* vm, const ShaderEnt* pm, u64 ns) {
    if (!warm.path[0] || ns < WARM_MIN_NS || pthread_mutex_trylock(&warm.mutex)) return;
    int pos = 0;
    while (pos < warm.n && warm.cost[pos] >= ns) pos++;
    const u32* code[3];
    u32 words[3];
    if (pos < WARM_MAX && warm_sources(k, vm, pm, code, words)) {
        WarmRecipe* r = malloc(sizeof *r + 4 * (words[0] + words[1] + words[2]));
        if (r) {
            r->state = k->state;
            memcpy(r->words, words, sizeof words);
            u32* p = r->data;
            for (int i = 0; i < 3; i++) if (words[i]) {
                memcpy(p, code[i], words[i] * 4);
                p += words[i];
            }
            if (warm.n == WARM_MAX) free(warm.learned[WARM_MAX - 1]);
            else warm.n++;
            for (int i = warm.n - 1; i > pos; i--) {
                warm.learned[i] = warm.learned[i - 1];
                warm.cost[i] = warm.cost[i - 1];
            }
            warm.learned[pos] = r;
            warm.cost[pos] = ns;
            warm.dirty = 1;
        }
    }
    pthread_mutex_unlock(&warm.mutex);
}

static void prewarm_save(void) {
    pthread_mutex_lock(&warm.mutex);
    if (warm.dirty) {
        char tmp[556];
        snprintf(tmp, sizeof tmp, "%s.XXXXXX", warm.path);
        int fd = mkstemp(tmp);
        if (fd >= 0) {
            FILE* f = fdopen(fd, "wb");
            int ok = f && fwrite(&warm.header, sizeof warm.header, 1, f) == 1;
            int old = atomic_load(&warm.count);
            // Prioritize this run, then retain prior recipes within the cap.
            WarmRecipe* saved[WARM_MAX];
            int n = 0;
            for (int i = 0; ok && i < warm.n + (old > 0 ? old : 0) && n < WARM_MAX; i++) {
                WarmRecipe* r = i < warm.n ? warm.learned[i] : warm.items[i - warm.n].recipe;
                size_t bytes = warm_size(r);
                int j = 0;
                while (j < n && (warm_size(saved[j]) != bytes || memcmp(saved[j], r, bytes))) j++;
                if (j < n) continue;
                saved[n++] = r;
                u64 meta[2] = {bytes, hash_bytes(r, bytes)};
                ok = fwrite(meta, sizeof meta, 1, f) == 1 && fwrite(r, bytes, 1, f) == 1;
            }
            if (f) ok &= fclose(f) == 0;
            else close(fd);
            if (ok && !rename(tmp, warm.path)) warm.dirty = 0;
            else unlink(tmp);
        }
    }
    pthread_mutex_unlock(&warm.mutex);
}

// This is a trusted per-user cache like pipelines.bin. Reject foreign files,
// stale layouts, corruption and malformed stage boundaries before Vulkan.
static int warm_valid(const WarmRecipe* r, size_t bytes) {
    const PipeState* s = &r->state;
    if (warm_size(r) != bytes || !r->words[0] || s->topo_class > 2 ||
        (r->words[1] && s->topo_class != 2) || s->depth_clamp > (u32)D.depth_clamp_ok ||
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
    const u32* p = r->data;
    for (int i = 0; i < 3; i++) {
        u32 n = r->words[i];
        if (!n) continue;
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
        p += n;
    }
    return 1;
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
    int n = 0;
    if (fread(&header, sizeof header, 1, f) && !memcmp(&header, &warm.header, sizeof header)) {
        u64 meta[2];
        while (n < WARM_MAX && fread(meta, sizeof meta, 1, f)) {
            if (meta[0] < sizeof(WarmRecipe) || meta[0] > sizeof(WarmRecipe) + WARM_WORDS * 4) break;
            WarmRecipe* r = malloc(meta[0]);
            if (!r || !fread(r, meta[0], 1, f) || hash_bytes(r, meta[0]) != meta[1] || !warm_valid(r, meta[0])) {
                free(r);
                break;
            }
            warm.items[n++].recipe = r;
        }
    }
    fclose(f);
    return n;
}

static VkPipeline warm_create(const WarmRecipe* r) {
    VkShaderModule m[3] = {0};
    VkPipeline p = VK_NULL_HANDLE;
    const u32* code = r->data;
    for (int i = 0; i < 3; i++) if (r->words[i]) {
        m[i] = make_module(code, r->words[i]);
        if (!m[i]) goto out;
        code += r->words[i];
    }
    PipeKey k = {.vs = m[0], .gs = m[1], .ps = m[2], .state = r->state};
    // The cache was created without EXTERNALLY_SYNCHRONIZED. The driver
    // synchronizes concurrent lookups/updates just as for demand compiles.
    if (!d1vk_cache_control() ||
        create_pipeline(&k, VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT, &p) == VK_PIPELINE_COMPILE_REQUIRED)
        create_pipeline(&k, 0, &p);
out:
    for (int i = 0; i < 3; i++) if (m[i]) vkDestroyShaderModule(D.dev, m[i], NULL);
    return p;
}

static void* prewarm_worker(void* arg) {
    int n = warm_load(), loading = -1;
    if (!atomic_compare_exchange_strong(&warm.count, &loading, n)) {
        for (int i = 0; i < n; i++) free(warm.items[i].recipe);
        return NULL;
    }
    for (int i = 0; i < n; i++) {
        WarmItem* w = &warm.items[i];
        pthread_mutex_lock(&g_pj_m);
        if (w->claimed) { pthread_mutex_unlock(&g_pj_m); continue; }
        w->started = w->job.prewarm = 1;
        pthread_mutex_unlock(&g_pj_m);
        VkPipeline p = warm_create(w->recipe);
        pipe_publish(&w->job, p);
        if (p) warm.ready++;
        else warm.failed++;
    }
    return NULL;
}

static void prewarm_start(void) {
    if (!D.pcache || !D.pcache_path[0] || getenv("D1_NO_PIPELINE_PREWARM") ||
        getenv("D1_SYNC_PIPELINES") || getenv("D1_NO_PIPELINE_CACHE")) return;
    VkPhysicalDeviceProperties pp;
    vkGetPhysicalDeviceProperties(d1vk_physical(), &pp);
    warm.header = (WarmHeader){1, pp.vendorID, pp.deviceID, pp.driverVersion,
                              D.crop_uv_on ? GCN_PUSH_CROP_SIZE : GCN_PUSH_SIZE,
                              D.depth_bounds_ok, D.depth_clamp_ok};
    memcpy(warm.header.uuid, pp.pipelineCacheUUID, VK_UUID_SIZE);
    snprintf(warm.path, sizeof warm.path, "%s.warm", D.pcache_path);
    pthread_t th;
    atomic_store(&warm.count, -1);
    if (pthread_create(&th, NULL, prewarm_worker, NULL)) { atomic_store(&warm.count, 0); return; }
    pthread_detach(th);
}

static void prewarm_stats(void) {
    if (warm.path[0])
        d1_log("[draw] pipeline prewarm: %u built, %u failed, %u ready on demand, %u in flight on demand",
               warm.ready, warm.failed, warm.hits, warm.late);
}
#else
static void prewarm_start(void) {}
static void prewarm_save(void) {}
static void prewarm_stats(void) {}
static int prewarm_claim(struct PipeEnt* slot, const ShaderEnt* vm, const ShaderEnt* pm) { return 0; }
static void prewarm_learn(const PipeKey* k, const ShaderEnt* vm, const ShaderEnt* pm, u64 ns) {}
#endif
