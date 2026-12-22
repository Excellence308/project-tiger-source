// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic descriptor recording. No Vulkan driver or guest input required.
#include "../src/draw.c"
#include <assert.h>

static int fail_alloc, allocations, updates;
static const DsBinding* expected;
static int expected_n;

static VkResult VKAPI_CALL allocate_sets(VkDevice dev, const VkDescriptorSetAllocateInfo* info,
                                         VkDescriptorSet* set) {
    assert(info->descriptorPool == D.slot[D.cur].dpool);
    assert(info->descriptorSetCount == 1 && *info->pSetLayouts == D.dsl);
    if (fail_alloc) return VK_ERROR_OUT_OF_POOL_MEMORY;
    *set = (VkDescriptorSet)(uintptr_t)++allocations;
    return VK_SUCCESS;
}

static void VKAPI_CALL update_sets(VkDevice dev, u32 n, const VkWriteDescriptorSet* wr,
                                    u32 nc, const VkCopyDescriptorSet* cp) {
    assert(!nc && n && n == (u32)expected_n);
    for (u32 i = 0; i < n; i++) {
        const DsBinding* b = &expected[i];
        const VkDescriptorImageInfo* ii = wr[i].pImageInfo;
        assert(wr[i].dstSet == (VkDescriptorSet)(uintptr_t)allocations);
        assert(wr[i].dstBinding == b->binding && !wr[i].dstArrayElement && wr[i].descriptorCount == 1);
        assert(wr[i].descriptorType == b->type && ii->imageLayout == b->layout);
        if (b->type == VK_DESCRIPTOR_TYPE_SAMPLER)
            assert(ii->sampler == b->sampler && !ii->imageView);
        else
            assert(ii->imageView == b->view && !ii->sampler);
    }
    updates++;
}
PFN_vkAllocateDescriptorSets vkAllocateDescriptorSets = allocate_sets;
PFN_vkUpdateDescriptorSets vkUpdateDescriptorSets = update_sets;

static VkDescriptorSet record(int n, const DsBinding* bindings) {
    expected_n = n;
    expected = bindings;
    return descriptor_set(n, bindings);
}

static void next_batch(int slot) {
    D.flushes++;
    D.cur = slot;
    D.slot[slot].dpool = (VkDescriptorPool)(uintptr_t)(slot + 1);
    D.slot[slot].ds_used = 0; // first use or fence-retired and reset
}

int main(void) {
    DsBinding b[BIND_COUNT];
    for (int i = 0; i < BIND_COUNT; i++) {
        if (i < BIND_VS_SMP)
            b[i] = (DsBinding){.view = (VkImageView)(uintptr_t)((i + 1) * 128),
                              .layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                              .binding = i, .type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE};
        else
            b[i] = (DsBinding){.sampler = (VkSampler)(uintptr_t)((i + 1) * 128),
                              .binding = i, .type = VK_DESCRIPTOR_TYPE_SAMPLER};
    }
    next_batch(0);
    VkDescriptorSet empty = record(0, b);
    assert(empty && record(0, b) == empty && !updates);
    VkDescriptorSet original = record(BIND_COUNT, b);
    assert(original && record(BIND_COUNT, b) == original && updates == 1);
    b[0].layout = VK_IMAGE_LAYOUT_GENERAL;
    assert(record(BIND_COUNT, b) != original);
    b[0].layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    b[BIND_COUNT - 1].sampler = (VkSampler)(uintptr_t)17;
    assert(record(BIND_COUNT, b) != original);
    b[0].binding = 1;
    VkDescriptorSet changed = record(1, b);
    b[0].binding = 0;
    assert(record(1, b) != changed);

    // Force a full hash collision and verify the chain still compares keys.
    next_batch(1);
    VkDescriptorSet first = record(1, b);
    b[0].view = (VkImageView)(uintptr_t)256;
    u64 h = hash_desc_set(1, b);
    g_ds.head[h & (DS_BUCKETS - 1)] = 1;
    g_ds.entries[0].hash = h;
    fail_alloc = 1;
    assert(!record(1, b) && D.slot[D.cur].ds_used == 1 && g_ds.used == 1);
    fail_alloc = 0;
    VkDescriptorSet second = record(1, b);
    assert(second && second != first && record(1, b) == second);

    next_batch(0);
    assert(record(1, b) != second);
    next_batch(1);
    int before = updates;
    VkDescriptorSet sets[MAX_SETS];
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < MAX_SETS; i++) {
            b[0].view = (VkImageView)(uintptr_t)((i + 1) * 128);
            VkDescriptorSet set = record(BIND_COUNT, b);
            assert(set);
            if (!pass) sets[i] = set;
            else assert(set == sets[i]);
        }
    }
    assert(updates - before == MAX_SETS && g_ds.used == MAX_SETS * BIND_COUNT);
    assert(!record(0, b));
    assert(record(BIND_COUNT, b) == sets[MAX_SETS - 1]);
    assert(D.ds_new == (u64)allocations);
    puts("descriptor_set_test passed");
    return 0;
}
