// SPDX-License-Identifier: GPL-2.0-or-later
// Simulated Vulkan pipeline cache. No driver or game files needed.
#include "../src/draw.c"
#include <assert.h>

static int reads, incomplete, compile_during_read, reject, bad_header;
static size_t supplied, payload = 2;
static unsigned char value;

void d1_log(const char* fmt, ...) {}
VkPhysicalDevice d1vk_physical(void) { return (VkPhysicalDevice)(uintptr_t)1; }
static void VKAPI_CALL properties(VkPhysicalDevice dev, VkPhysicalDeviceProperties* pp) {
    *pp = (VkPhysicalDeviceProperties){.vendorID = 1, .deviceID = 2, .pipelineCacheUUID = {3}};
}
static VkResult VKAPI_CALL create(VkDevice dev, const VkPipelineCacheCreateInfo* ci,
                                  const VkAllocationCallbacks* a, VkPipelineCache* out) {
    supplied = ci->initialDataSize;
    if (supplied) {
        assert(pcache_valid(ci->pInitialData, supplied));
        if (reject) { reject = 0; return VK_ERROR_UNKNOWN; }
        assert(((const u8*)ci->pInitialData)[supplied - 1] == value);
    } else assert(!ci->pInitialData);
    *out = (VkPipelineCache)(uintptr_t)1;
    return VK_SUCCESS;
}
static VkResult VKAPI_CALL get_data(VkDevice dev, VkPipelineCache cache, size_t* size, void* data) {
    assert(cache == D.pcache);
    if (!data) {
        reads++;
        *size = sizeof pcache_header + payload;
        return VK_SUCCESS;
    }
    assert(*size == sizeof pcache_header + payload);
    if (incomplete) { incomplete--; return VK_INCOMPLETE; }
    if (compile_during_read) pcache_note(0);
    memcpy(data, &pcache_header, sizeof pcache_header);
    if (bad_header) ((VkPipelineCacheHeaderVersionOne*)data)->deviceID++;
    memset((u8*)data + sizeof pcache_header, value, payload);
    return VK_SUCCESS;
}
PFN_vkGetPhysicalDeviceProperties vkGetPhysicalDeviceProperties = properties;
PFN_vkCreatePipelineCache vkCreatePipelineCache = create;
PFN_vkGetPipelineCacheData vkGetPipelineCacheData = get_data;

static void check_cache(const char* path, int expected, size_t bytes) {
    struct stat st;
    assert(!stat(path, &st) && !(st.st_mode & 077));
    FILE* f = fopen(path, "rb");
    VkPipelineCacheHeaderVersionOne h;
    assert(f && fread(&h, sizeof h, 1, f) && pcache_valid(&h, sizeof h));
    while (bytes--) assert(fgetc(f) == expected);
    assert(fgetc(f) == EOF && !fclose(f));
}
static void reopen(size_t expected) {
    if (pcache_owner >= 0) assert(!close(pcache_owner));
    D.pcache = VK_NULL_HANDLE;
    D.pcache_readonly = 0;
    D.pcache_pending = 0;
    pcache_open();
    assert(D.pcache && supplied == expected);
}

int main(void) {
    char dir[] = "pcache-test-XXXXXX";
    assert(mkdtemp(dir) && !setenv("XDG_CACHE_HOME", dir, 1));
    reopen(0);
    assert(pcache_owner >= 0 && !D.pcache_readonly);
    reads = 0;
    for (int i = 0; i < 100; i++) {
        pcache_note(VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT);
        pcache_save(0);
    }
    assert(!reads);
    value = 42;
    pcache_note(0);
    pcache_save(0);
    check_cache(D.pcache_path, 42, 2);
    pcache_save(0);
    assert(reads == 1);

    incomplete = 2;
    pcache_note(0);
    pcache_save(0);
    check_cache(D.pcache_path, 42, 2);
    compile_during_read = 1;
    value = 53;
    pcache_save(0);
    check_cache(D.pcache_path, 53, 2);
    compile_during_read = 0;
    value = 64;
    pcache_save(0);
    check_cache(D.pcache_path, 64, 2);
    assert(reads == 5);

    pcache_note(VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT);
    pcache_save(0);
    assert(reads == 5);
    incomplete = 1;
    value = 75;
    pcache_save(1);
    pcache_save(1);
    assert(reads == 7);
    check_cache(D.pcache_path, 75, 2);
    size_t n = sizeof pcache_header + payload;
    reopen(n);
    // A second independently opened directory cannot overwrite this session.
    int owner = pcache_owner;
    pcache_open();
    assert(D.pcache_readonly && supplied == n);
    value = 86;
    pcache_note(0);
    pcache_save(1);
    check_cache(D.pcache_path, 75, 2);
    assert(!close(owner));
    value = 75;
    reject = 1;
    reopen(0);
    assert(!reject);
    // A failed serialization cannot replace the original. A smaller valid
    // fallback must preserve it, including when the backup path is blocked.
    char prev[540];
    snprintf(prev, sizeof prev, "%s.previous", D.pcache_path);
    value = 86;
    bad_header = 1;
    pcache_note(0);
    pcache_save(0);
    check_cache(D.pcache_path, 75, 2);
    bad_header = 0;
    payload = 1;
    assert(!mkdir(prev, 0700));
    pcache_save(0);
    check_cache(D.pcache_path, 75, 2);
    assert(!rmdir(prev));
    pcache_save(0);
    check_cache(prev, 75, 2);
    check_cache(D.pcache_path, 86, 1);

    // Check payload corruption when the filesystem supports user xattrs.
    int fd = open(D.pcache_path, O_RDWR);
    assert(fd >= 0);
    int tagged = fgetxattr(fd, pcache_attr, NULL, 0) > 0;
    if (tagged) {
        assert(pwrite(fd, "!", 1, sizeof pcache_header) == 1);
        reopen(0);
        assert(!fremovexattr(fd, pcache_attr));
        value = '!';
    }
    // A raw legacy payload is still accepted, with all header fields checked.
    reopen(sizeof pcache_header + 1);
    for (int i = 0; i < 5; i++) {
        VkPipelineCacheHeaderVersionOne h = pcache_header;
        ((u8*)&h)[i * 4]++;
        assert(pwrite(fd, &h, sizeof h, 0) == sizeof h);
        reopen(0);
    }
    assert(!ftruncate(fd, 4) && !close(fd));
    reopen(0);
    assert(!close(pcache_owner));
    assert(!unlink(prev) && !unlink(D.pcache_path));
    char folder[128];
    snprintf(folder, sizeof folder, "%s/d1native", dir);
    assert(!rmdir(folder) && !rmdir(dir));
    puts("pipeline cache import, integrity, overlapping compile, retry and recovery OK");
}
