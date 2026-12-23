// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: Vulkan internals shared by vk.c (device, window, memory) and draw.c (draws).
#pragma once
#define VK_NO_PROTOTYPES
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>

#include "d1.h"

// Only full profiling can enable executable statistics on the Vulkan device.
// Select the same mode before device creation and when setting up draw queries.
enum { GPU_PROF_OFF, GPU_PROF_ALL, GPU_PROF_SHADOW, GPU_PROF_TIMING, GPU_PROF_SAMPLE };
static inline int d1vk_profile_mode(void) {
    const char* e = getenv("D1_GPU_PROF");
    if (e && !strcmp(e, "sample")) return GPU_PROF_SAMPLE;
    if (e && !strcmp(e, "timing")) return GPU_PROF_TIMING;
    if (e && atoi(e)) return GPU_PROF_ALL;
    const char* s = getenv("D1_SHADOW_PROF");
    return s && atoi(s) ? GPU_PROF_SHADOW : GPU_PROF_OFF;
}

#define FUNCS(X)                                                                                  \
    X(vkCreateInstance) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties)            \
    X(vkGetPhysicalDeviceProperties2) X(vkGetPhysicalDeviceQueueFamilyProperties)                 \
    X(vkGetPhysicalDeviceSurfaceSupportKHR) X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR)          \
    X(vkGetPhysicalDeviceSurfaceFormatsKHR) X(vkGetPhysicalDeviceSurfacePresentModesKHR)          \
    X(vkGetPhysicalDeviceMemoryProperties) X(vkGetPhysicalDeviceMemoryProperties2) X(vkEnumerateDeviceExtensionProperties)                \
    X(vkGetPhysicalDeviceFeatures2) X(vkCreateDevice) X(vkGetDeviceQueue) X(vkCreateSwapchainKHR) \
    X(vkDestroySwapchainKHR) X(vkGetSwapchainImagesKHR) X(vkAcquireNextImageKHR)                  \
    X(vkQueuePresentKHR) X(vkCreateCommandPool) X(vkAllocateCommandBuffers)                       \
    X(vkBeginCommandBuffer) X(vkEndCommandBuffer) X(vkCmdPipelineBarrier) X(vkCmdPipelineBarrier2) \
    X(vkCmdCopyBufferToImage) X(vkCmdBlitImage) X(vkCmdClearColorImage) X(vkQueueSubmit)          \
    X(vkCreateFence) X(vkWaitForFences) X(vkResetFences) X(vkCreateSemaphore)                     \
    X(vkDestroySemaphore) X(vkCreateImage) X(vkGetImageMemoryRequirements) X(vkAllocateMemory)    \
    X(vkFreeMemory) X(vkBindImageMemory) X(vkCreateBuffer) X(vkDestroyBuffer)                     \
    X(vkGetBufferMemoryRequirements) X(vkBindBufferMemory) X(vkGetMemoryHostPointerPropertiesEXT) X(vkGetMemoryFdKHR) \
    X(vkGetBufferDeviceAddress) X(vkDeviceWaitIdle) X(vkResetCommandBuffer) X(vkMapMemory) X(vkUnmapMemory)        \
    X(vkCmdUpdateBuffer) X(vkCmdFillBuffer) X(vkCmdCopyBuffer) X(vkCmdBeginRendering) X(vkCmdEndRendering) X(vkCreateGraphicsPipelines)    \
    X(vkCmdCopyImage) X(vkCreatePipelineCache) X(vkGetPipelineCacheData) X(vkCreatePipelineLayout) X(vkCreateDescriptorSetLayout) X(vkCreateDescriptorPool)           \
    X(vkAllocateDescriptorSets) X(vkResetDescriptorPool) X(vkUpdateDescriptorSets)               \
    X(vkCmdBindDescriptorSets) X(vkCmdBindPipeline) X(vkCmdBindIndexBuffer) X(vkCmdDraw)         \
    X(vkCmdDrawIndexed) X(vkCmdPushConstants) X(vkCmdSetViewport) X(vkCmdSetScissor)             \
    X(vkCmdSetCullMode) X(vkCmdSetFrontFace) X(vkCmdSetDepthTestEnable) X(vkCmdSetDepthWriteEnable) \
    X(vkCmdSetStencilTestEnable) X(vkCmdSetStencilOp) X(vkCmdSetStencilCompareMask) X(vkCmdSetStencilWriteMask) X(vkCmdSetStencilReference) X(vkCmdSetDepthBias) X(vkCmdSetBlendConstants) \
    X(vkCmdSetDepthCompareOp) X(vkCreateComputePipelines) X(vkCmdDispatch) X(vkCmdDispatchIndirect) X(vkCmdSetDepthBoundsTestEnable) X(vkCmdSetDepthBounds) X(vkCmdSetPrimitiveTopology) X(vkCmdSetPrimitiveRestartEnable) X(vkCreateShaderModule) X(vkDestroyShaderModule)              \
    X(vkCreateImageView) X(vkCreateSampler) X(vkDestroyImage) X(vkDestroyImageView)             \
    X(vkResetCommandPool) X(vkGetPhysicalDeviceFormatProperties) X(vkGetPhysicalDeviceImageFormatProperties) X(vkDestroyPipeline)            \
    X(vkCmdClearDepthStencilImage) X(vkCmdClearAttachments) X(vkCmdCopyImageToBuffer) X(vkCreateQueryPool) X(vkCmdResetQueryPool) X(vkCmdWriteTimestamp) X(vkGetQueryPoolResults) X(vkWaitSemaphores) X(vkGetSemaphoreCounterValue)


#define X(n) extern PFN_##n n;
FUNCS(X)
#undef X

VkDevice d1vk_device(void);
int d1vk_has_timeline(void);
int d1vk_depth_bounds(void);  // the depth bounds test is available
int d1vk_cache_control(void);  // pipelines can be asked for "only if already compiled"
int d1vk_depth_copy(void);
VkPhysicalDevice d1vk_physical(void);
VkQueue d1vk_queue(void);
u32 d1vk_queue_family(void);
pthread_mutex_t* d1vk_lock(void);  // held around every queue submission
u32 d1vk_find_mem(u32 bits, VkMemoryPropertyFlags want);
u64 d1vk_mem_table(void);          // device address of the GPU page table
void d1vk_sync_memory(void);       // import new game mappings, refresh the page table
void d1vk_sync_memory_cb(VkCommandBuffer cb);  // same, recording VRAM upload into an active CB
int d1_vk_guest_buffer(u64 addr, u64 len, VkBuffer* buf, u64* off);

// draw.c
int d1_draw_init(void);
// the finished image for a display buffer address, if the renderer drew one
// The display image lookup takes the draw lock and keeps it: release with d1_draw_unlock() after
// the work using the image is submitted. Lock order everywhere: draw lock, then the queue lock.
int d1_draw_display_image(u64 addr, VkImage* img, VkImageView* view, u32* w, u32* h);
// Called with draw lock and queue lock held: flushes D.cb if needed and transitions the display
// target into SHADER_READ_ONLY_OPTIMAL (for_compute=1) or TRANSFER_SRC_OPTIMAL (for_compute=0),
// updating its tracked ImgState and returning the layout to use.
VkImageLayout d1_draw_transition_display(VkCommandBuffer cb, u64 addr, int for_compute);
void d1_draw_lock(void);
void d1_render_present_lock(void);  // returns with the draw lock held, release with d1_draw_unlock()
void d1vk_set_extra_map(u64 va, u64 len, u64 dev);
void d1vk_set_extra_map2(u64 va, u64 len, u64 dev);
int d1vk_extra_ok(void);
int d1vk_extra2_ok(void);
int d1vk_bias_clamp(void);
int d1vk_depth_clamp(void);
int d1vk_sep_ds_layout(void);
int d1vk_direct_ds_copy(void);  // maintenance8 depth/stencil <-> colour copies
int d1vk_feedback_loop(void);   // VK_EXT_attachment_feedback_loop_layout
int d1vk_dual_src_blend(void);  // dualSrcBlend device feature
int d1vk_present_wait(void);    // VK_KHR_present_wait
void d1_draw_unlock(void);
void d1_draw_stats(int exiting);
