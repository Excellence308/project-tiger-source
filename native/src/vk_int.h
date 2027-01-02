// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: Vulkan internals shared by vk.c (device, window, memory) and draw.c (draws).
#pragma once
#define VK_NO_PROTOTYPES
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>

#include "d1.h"

#define FUNCS(X)                                                                                  \
    X(vkCreateInstance) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties)            \
    X(vkGetPhysicalDeviceProperties2) X(vkGetPhysicalDeviceQueueFamilyProperties)                 \
    X(vkGetPhysicalDeviceSurfaceSupportKHR) X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR)          \
    X(vkGetPhysicalDeviceSurfaceFormatsKHR) X(vkGetPhysicalDeviceSurfacePresentModesKHR)          \
    X(vkGetPhysicalDeviceMemoryProperties) X(vkGetPhysicalDeviceMemoryProperties2) X(vkEnumerateDeviceExtensionProperties)                \
    X(vkGetPhysicalDeviceFeatures2) X(vkCreateDevice) X(vkGetDeviceQueue) X(vkCreateSwapchainKHR) \
    X(vkDestroySwapchainKHR) X(vkGetSwapchainImagesKHR) X(vkAcquireNextImageKHR)                  \
    X(vkQueuePresentKHR) X(vkCreateCommandPool) X(vkAllocateCommandBuffers)                       \
    X(vkBeginCommandBuffer) X(vkEndCommandBuffer) X(vkCmdPipelineBarrier)                         \
    X(vkCmdCopyBufferToImage) X(vkCmdBlitImage) X(vkCmdClearColorImage) X(vkQueueSubmit)          \
    X(vkCreateFence) X(vkWaitForFences) X(vkResetFences) X(vkCreateSemaphore)                     \
    X(vkDestroySemaphore) X(vkCreateImage) X(vkGetImageMemoryRequirements) X(vkGetImageMemoryRequirements2) X(vkAllocateMemory) \
    X(vkFreeMemory) X(vkBindImageMemory) X(vkCreateBuffer) X(vkDestroyBuffer)                     \
    X(vkGetBufferMemoryRequirements) X(vkBindBufferMemory) X(vkGetMemoryHostPointerPropertiesEXT) X(vkGetMemoryFdKHR) \
    X(vkGetBufferDeviceAddress) X(vkDeviceWaitIdle) X(vkResetCommandBuffer) X(vkMapMemory) X(vkUnmapMemory)        \
    X(vkCmdUpdateBuffer) X(vkCmdFillBuffer) X(vkCmdCopyBuffer) X(vkCmdBeginRendering) X(vkCmdEndRendering) X(vkCmdExecuteCommands) X(vkCreateGraphicsPipelines)    \
    X(vkCmdCopyImage) X(vkCreatePipelineCache) X(vkGetPipelineCacheData) X(vkCreatePipelineLayout) X(vkCreateDescriptorSetLayout) X(vkCreateDescriptorPool)           \
    X(vkAllocateDescriptorSets) X(vkResetDescriptorPool) X(vkUpdateDescriptorSets)               \
    X(vkCmdBindDescriptorSets) X(vkCmdBindPipeline) X(vkCmdBindIndexBuffer) X(vkCmdDraw)         \
    X(vkCmdDrawIndexed) X(vkCmdPushConstants) X(vkCmdSetViewport) X(vkCmdSetScissor)             \
    X(vkCmdSetCullMode) X(vkCmdSetFrontFace) X(vkCmdSetDepthTestEnable) X(vkCmdSetDepthWriteEnable) \
    X(vkCmdSetBlendConstants) X(vkCmdSetStencilTestEnable) X(vkCmdSetStencilOp) X(vkCmdSetStencilCompareMask) X(vkCmdSetStencilWriteMask) X(vkCmdSetStencilReference) X(vkCmdSetDepthBias) \
    X(vkCmdSetDepthCompareOp) X(vkCreateComputePipelines) X(vkCmdDispatch) X(vkCmdSetDepthBoundsTestEnable) X(vkCmdSetDepthBounds) X(vkCmdSetPrimitiveTopology) X(vkCmdSetPrimitiveRestartEnable) X(vkCreateShaderModule) X(vkDestroyShaderModule)              \
    X(vkCreateImageView) X(vkCreateSampler) X(vkDestroyImage) X(vkDestroyImageView)             \
    X(vkResetCommandPool) X(vkGetPhysicalDeviceFormatProperties) X(vkDestroyPipeline)            \
    X(vkCmdClearDepthStencilImage) X(vkCmdClearAttachments) X(vkCmdCopyImageToBuffer) X(vkCreateQueryPool) X(vkCmdResetQueryPool) X(vkResetQueryPool) X(vkCmdBeginQuery) X(vkCmdEndQuery) X(vkCmdWriteTimestamp) X(vkGetQueryPoolResults) X(vkWaitSemaphores) X(vkGetSemaphoreCounterValue)


#define X(n) extern PFN_##n n;
FUNCS(X)
#undef X

VkDevice d1vk_device(void);
int d1vk_has_timeline(void);
int d1vk_depth_bounds(void);  // the depth bounds test is available
int d1vk_sample_counts(void); // exact occlusion queries, reset by the CPU
int d1vk_depth_clamp(void);   // the depthClamp device feature is on
int d1vk_cache_control(void);  // pipelines can be asked for "only if already compiled"
int d1vk_depth_copy(void);
VkPhysicalDevice d1vk_physical(void);
VkQueue d1vk_queue(void);
u32 d1vk_queue_family(void);
pthread_mutex_t* d1vk_lock(void);  // held around every queue submission
u32 d1vk_find_mem(u32 bits, VkMemoryPropertyFlags want);
u32 d1vk_find_window(u32 bits);
u64 d1vk_mem_table(void);          // device address of the GPU page table
u64 d1vk_zero_page(void);          // device address of a page of zeros
void d1vk_sync_memory(void);       // import new game mappings, refresh the page table
// the geometry cache (vk.c)
void d1vk_geo_init(int timeline);
void d1vk_geo_use(u64 addr, u64 len);              // a draw reads vertices or constants here
void d1vk_geo_index(u64 addr, u64 len, VkBuffer* buf, u64* off);  // binds an index buffer from the copy
int d1vk_geo_index_again(u64 addr, u64 len, VkBuffer* buf, u64* off);  // the same, for one found lately
u32 d1vk_geo_record(VkCommandBuffer cb, u64 tl);   // end of batch tl: copy what is queued
void d1vk_geo_submit(u64 done, u64 tl);            // before batch tl is submitted
void d1vk_geo_stats(double secs);
#define D1VK_SLOTS 16                                 // batches that may be on the GPU at once (draw.c)
int d1vk_mirrored(u64 addr);                          // in the map kept in the GPU's own memory (PCs with little RAM)
u64 d1vk_mirror_size(void);
int d1vk_mirror_index(u64 addr, u64 len, VkBuffer* buf, u64* off);  // binds an index buffer from there; 0: not in it
VkCommandBuffer d1vk_mirror_record(u32 slot);         // after d1vk_geo_submit: what to submit right before the batch, or NULL
int d1_vk_guest_buffer(u64 addr, u64 len, VkBuffer* buf, u64* off);

// draw.c
int d1_draw_init(void);
// the finished image for a display buffer address, if the renderer drew one
// The display image lookup takes the draw lock and keeps it: release with d1_draw_unlock() after
// the work using the image is submitted. Lock order everywhere: draw lock, then the queue lock.
int d1_draw_display_image(u64 addr, VkImage* img, VkImageView* view, u32* w, u32* h);
void d1_draw_lock(void);
void d1vk_set_extra_map(u64 va, u64 len, u64 dev);
int d1vk_extra_ok(void);
int d1vk_bias_clamp(void);
int d1vk_min_lod(void);  // shaders can clamp a sample's LOD (shaderResourceMinLod)
int d1vk_dual_src_blend(void);  // the dualSrcBlend device feature is on
int d1vk_vs_features(void);      // GCN_VS_*: what vertex shaders may output besides position and parameters
int d1vk_storage_write(void);    // D1_COMPUTE=1 and shaderStorageImageWriteWithoutFormat
int d1vk_feedback_loop(void);    // D1_FEEDBACK_LOOP=1 and VK_EXT_attachment_feedback_loop_layout
int d1vk_eds3(void);             // VK_EXT_extended_dynamic_state3 (color blend + write mask)
int d1vk_gpl(void);              // VK_EXT_graphics_pipeline_library (fast linking + independent interp)
#ifdef VK_EXT_extended_dynamic_state3
typedef struct {
    PFN_vkCmdSetColorBlendEnableEXT color_blend_enable;
    PFN_vkCmdSetColorBlendEquationEXT color_blend_equation;
    PFN_vkCmdSetColorWriteMaskEXT color_write_mask;
} D1VkEds3Fns;
void d1vk_eds3_fns(D1VkEds3Fns* out);
#endif
// a switch that is off unless set: unset, empty and 0 are off
static inline int d1_switch(const char* name) {
    const char* e = getenv(name);
    return e && *e && strcmp(e, "0");
}
void d1_draw_unlock(void);
void d1_draw_stats(void);
