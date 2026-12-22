// SPDX-License-Identifier: GPL-2.0-or-later
// Simulated Vulkan pipeline cache. No driver or game files needed.
#include "../src/draw.c"
#include <assert.h>

static int reads, incomplete, compile_during_read;
static unsigned char value;

static VkResult VKAPI_CALL get_data(VkDevice dev, VkPipelineCache cache, size_t* size, void* data) {
    assert(cache == D.pcache);
    if (!data) {
        reads++;
        *size = 1;
        return VK_SUCCESS;
    }
    assert(*size == 1);
    if (incomplete) return VK_INCOMPLETE;
    if (compile_during_read) pcache_note(0);
    *(unsigned char*)data = value;
    return VK_SUCCESS;
}
PFN_vkGetPipelineCacheData vkGetPipelineCacheData = get_data;

static void check_cache(int expected) {
    FILE* f = fopen(D.pcache_path, "rb");
    assert(f && fgetc(f) == expected && fgetc(f) == EOF);
    assert(!fclose(f));
}

int main(void) {
    char dir[] = "pcache-test-XXXXXX";
    assert(mkdtemp(dir));
    snprintf(D.pcache_path, sizeof D.pcache_path, "%s/cache", dir);
    D.pcache = (VkPipelineCache)(uintptr_t)1;
    for (int i = 0; i < 100; i++) {
        pcache_note(VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT);
        pcache_save(0);
    }
    assert(!reads);
    value = 42;
    pcache_note(0);
    pcache_save(0);
    check_cache(42);
    pcache_save(0);
    assert(reads == 1);

    incomplete = 1;
    pcache_note(0);
    pcache_save(0);
    check_cache(42);
    incomplete = 0;
    compile_during_read = 1;
    value = 53;
    pcache_save(0);
    check_cache(53);
    compile_during_read = 0;
    value = 64;
    pcache_save(0);
    check_cache(64);
    assert(reads == 4);

    pcache_note(VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT);
    pcache_save(0);
    assert(reads == 4);
    value = 75;
    pcache_save(1);
    pcache_save(1);
    assert(reads == 5);
    check_cache(75);
    // An inaccessible temporary path must preserve the last complete cache.
    char block[540];
    snprintf(block, sizeof block, "%s.tmp", D.pcache_path);
    assert(!mkdir(block, 0700));
    value = 86;
    pcache_note(0);
    pcache_save(0);
    check_cache(75);
    assert(!rmdir(block));
    pcache_save(0);
    assert(reads == 7);
    check_cache(86);
    assert(!remove(D.pcache_path));
    assert(!rmdir(dir));
    puts("pipeline cache save, retry, overlapping compile and exit OK");
}
