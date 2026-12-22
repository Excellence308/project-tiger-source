// SPDX-License-Identifier: GPL-2.0-or-later
// Linux, synthetic input only. Link with $(XLATE) -pthread -ldl -lm.
#include "../src/gcn_translate.h"

#include <assert.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

enum { N = 128 };
static uint32_t code[N + 1], fetch[] = {0x7e0002f2, 0xbe802000, 0};
static int calls, format;

static int descriptor(void* ctx, const GcnRef* r, int n, uint32_t out[8]) {
    assert(ctx == &calls && r->user == 0 && r->nlevels == 1 && !r->offs[0] && n == 8);
    calls++;
    out[3] = 10u << 28;
    out[1] = (uint32_t)format << 26;
    return 0;
}

static GcnShaderIn shader(void) {
    for (int i = 0; i < N; i++) code[i] = 0x06000100; // v_add_f32
    code[0] = 0xc0c20100; // s_load_dwordx8
    code[1] = 0xf0000f00; // image_load
    code[2] = 1u << 16;
    code[8] = 0xbf860001; // s_cbranch_vccz
    code[20] = 0x7e0002ff; // v_mov literal
    code[21] = 0x3f800000;
    code[N-3] = 0xf800180f;
    code[N-2] = 0;
    code[N-1] = 0xbf810000;
    return (GcnShaderIn){.code = code, .code_dwords = N, .stage = GCN_STAGE_PS,
                         .flatten = 1, .desc = descriptor, .desc_ctx = &calls};
}

static GcnShaderOut translate(const GcnShaderIn* in) {
    GcnShaderOut out;
    int before = calls;
    GcnTranslation* t = gcn_translate_begin(in, &out);
    assert(t && calls == before);
    assert(!gcn_translate_finish(t) && !out.unsupported && out.spirv && out.spirv_words);
    if (in->desc) assert(calls == before + 1 && out.nimages == 1);
    return out;
}

static void equal(const GcnShaderOut* a, GcnShaderOut* b) {
    assert(a->spirv_words == b->spirv_words && !memcmp(a->spirv, b->spirv, a->spirv_words * 4));
    gcn_translate_free(b);
    size_t off = offsetof(GcnShaderOut, spirv_words);
    assert(!memcmp((char*)a + off, (char*)b + off, sizeof *b - off));
}

static GcnCacheStats stats(void) {
    GcnCacheStats s;
    assert(gcn_translation_cache_summary(&s));
    return s;
}

static void start(void) {
    gcn_translation_cache_start();
    GcnCacheStats s;
    for (int i = 0; i < 5000; i++) {
        if (gcn_translation_cache_summary(&s)) return;
        usleep(1000);
    }
    assert(0 && "analysis cache did not start");
}

static void miss(GcnShaderIn in) {
    unsigned before = stats().misses;
    GcnShaderOut out = translate(&in);
    gcn_translate_free(&out);
    assert(stats().misses == before + 1);
}

static void variants(GcnShaderIn in) {
    // The unused tail and changed input length are distinct. No spare words
    // are needed or hashed, even next to an unreadable page.
    size_t page = (size_t)sysconf(_SC_PAGESIZE);
    char* p = mmap(NULL, page * 2, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(p != MAP_FAILED && !mprotect(p + page, page, PROT_NONE));
    in.code = memcpy(p + page - N * 4, code, N * 4);
    unsigned before = stats().hits;
    GcnShaderOut out = translate(&in);
    gcn_translate_free(&out);
    assert(stats().hits == before + 1);
    assert(!munmap(p, page * 2));
    in.code = code;
    in.code_dwords++;
    miss(in);
    in.code_dwords--;
    code[21] ^= 1;
    miss(in);
    code[21] ^= 1;
    in.ps_input_ena = 1;
    miss(in);
    in.ps_input_addr = 2;
    miss(in);
    in.stage = GCN_STAGE_VS;
    miss(in);
    code[4] = 0xbe802100; // s_swappc
    in.fetch = fetch;
    in.fetch_dwords = 2;
    miss(in);
    fetch[0] ^= 1;
    miss(in);
    in.fetch_dwords++;
    miss(in);

    // A literal is never a valid branch target, even on a warm cache.
    code[8] = 0xbf86000c;
    assert(gcn_translate(&in, &out) && strstr(out.error, "outside the program"));
    code[8] = 0xbf860001;
    in.fetch_dwords = 1;
    fetch[0] = 0x7e0002ff;
    assert(gcn_translate(&in, &out) && strstr(out.error, "undecodable fetch"));
}

static void* worker(void* arg) {
    const GcnShaderOut* ref = arg;
    GcnShaderIn in = {.code = code, .code_dwords = N, .stage = GCN_STAGE_PS, .flatten = 1};
    for (int i = 0; i < 32; i++) {
        GcnShaderOut out = translate(&in);
        equal(ref, &out);
    }
    return NULL;
}

enum Run { COLD, WARM, REJECT, DISABLED, RACE, OPTIONS };
static void run(enum Run mode) {
    GcnShaderIn in = shader();
    if (mode == DISABLED) setenv("D1_NO_TRANSLATION_CACHE", "1", 1);
    if (mode == OPTIONS) setenv("D1_NO_SPV_OPT", "1", 1);
    if (mode == RACE) {
        code[21] ^= 2;
        in.desc = NULL;
    }
    GcnShaderOut ref = translate(&in);
    if (mode == DISABLED) {
        GcnCacheStats s;
        gcn_translation_cache_start();
        assert(!gcn_translation_cache_summary(&s));
    } else start();
    if (mode == RACE) {
        pthread_t threads[4];
        for (int i = 0; i < 4; i++) assert(!pthread_create(threads+i, NULL, worker, &ref));
        for (int i = 0; i < 4; i++) {
            stats();
            assert(!pthread_join(threads[i], NULL));
        }
        GcnCacheStats s = stats();
        assert(s.hits + s.misses == 128 && s.hits >= 124 && !s.rejected);
    } else {
        GcnShaderOut out = translate(&in);
        equal(&ref, &out);
        if (mode != DISABLED) {
            GcnCacheStats s = stats();
            assert(s.hits == (mode == WARM) && s.disk_hits == s.hits && s.misses == (mode != WARM));
            assert(s.rejected == (mode == REJECT));
        }
        if (mode == WARM) {
            // Same analysis, different live specialization, including signed vs unsigned.
            for (format = 4; format <= 5; format++) {
                in.image_binding_base = 16;
                in.direct_flat = in.crop_uv = 1;
                out = translate(&in);
                assert(out.images[0].is_int == format - 3 && out.images[0].binding == 16);
                assert(out.spirv_words != ref.spirv_words || memcmp(ref.spirv, out.spirv, ref.spirv_words * 4));
                gcn_translate_free(&out);
            }
            assert(stats().hits == 3);
            variants(in);
        }
    }
    gcn_translate_free(&ref);
}

// Parent never initializes the cache. Each child starts from disk alone.
static void children(enum Run mode, int count) {
    for (int i = 0; i < count; i++) {
        pid_t p = fork();
        assert(p >= 0);
        if (!p) { run(mode); _exit(0); }
    }
    for (int i = 0; i < count; i++) {
        int status;
        assert(wait(&status) > 0 && WIFEXITED(status) && !WEXITSTATUS(status));
    }
}

int main(void) {
    void* lib = dlopen("libxxhash.so.0", RTLD_NOW);
    if (!lib || !dlsym(lib, "XXH3_128bits")) {
        puts("SKIP translation cache requires optional libxxhash with XXH3");
        return 0;
    }
    dlclose(lib);
    unsetenv("D1_NO_TRANSLATION_CACHE");
    unsetenv("D1_NO_SPV_OPT");
    char path[PATH_MAX];
    const char* tmp = getenv("TMPDIR");
    assert(snprintf(path, sizeof path, "%s/d1translation-XXXXXX", tmp && *tmp == '/' ? tmp : P_tmpdir) < (int)sizeof path);
    assert(mkdtemp(path) && !setenv("XDG_CACHE_HOME", path, 1) && !chdir(path));
    const char *dir = "d1native-translation", *file = "d1native-translation/analysis.bin";
    children(DISABLED, 1);
    assert(access(dir, F_OK));
    children(COLD, 1);
    struct stat st;
    assert(!stat(dir, &st) && (st.st_mode & 0777) == 0700);
    assert(!stat(file, &st) && (st.st_mode & 0777) == 0600 && st.st_size > 1);
    int fd = open(file, O_RDWR);
    unsigned char byte;
    assert(fd >= 0 && pread(fd, &byte, 1, st.st_size-1) == 1);
    byte ^= 1;
    assert(pwrite(fd, &byte, 1, st.st_size-1) == 1);
    close(fd);
    children(REJECT, 1);
    assert(!truncate(file, 5));
    children(REJECT, 1);
    assert(!truncate(file, (16 << 20) + 1));
    children(REJECT, 1);
    assert(!chmod(file, 0644));
    children(REJECT, 1);
    // No following links on read or write. Publishing replaces only the link.
    assert(!rename(file, "original") && !symlink("../original", file));
    children(COLD, 1);
    assert(!lstat(file, &st) && S_ISREG(st.st_mode) && !unlink("original"));
    children(OPTIONS, 1);
    children(RACE, 2);
    children(WARM, 1);
    assert(!unlink(file) && !rmdir(dir) && !chdir("/") && !rmdir(path));
    puts("PASS persistent translation analysis, live descriptors, bounds, corruption, opt-out and concurrency");
}
