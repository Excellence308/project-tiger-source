// SPDX-License-Identifier: GPL-2.0-or-later
// SDR output. The game supplies encoded values, so the blit must not encode them again.
#pragma once
#include <vulkan/vulkan.h>

// Queue families can expose fewer than 64 timestamp bits.
static inline uint64_t d1_timestamp_ticks(uint64_t start, uint64_t end, uint32_t bits) {
    return (end - start) & (UINT64_MAX >> (64 - bits));  // 1..64 valid bits
}

// With two images, a display holding one current and one pending buffer
// supplies its own backpressure. minImageCount is a request, not a guarantee.
static inline uint32_t d1_swapchain_count(uint32_t min, uint32_t max, int scanout) {
    if (scanout && min <= 2 && (!max || max >= 2)) return 2;
    return max && min >= max ? min : min + 1;
}

static inline VkFormat d1_sdr_format(const VkSurfaceFormatKHR* formats, uint32_t n, int ten_bit) {
    VkFormat fallback = VK_FORMAT_UNDEFINED;
    for (uint32_t i = 0; i < n; i++) {
        if (formats[i].colorSpace != VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) continue;
        VkFormat f = formats[i].format;
        if (ten_bit && f == VK_FORMAT_A2B10G10R10_UNORM_PACK32) return f;
        if (f == VK_FORMAT_B8G8R8A8_UNORM || (f == VK_FORMAT_R8G8B8A8_UNORM && !fallback)) fallback = f;
    }
    return fallback;
}

// ui.c blends in RGBA8. Pack only its finished rectangles, rounding to nearest.
static inline uint32_t d1_sdr_overlay10(uint32_t rgba) {
    uint32_t r = ((rgba & 255) * 1023 + 127) / 255;
    uint32_t g = (((rgba >> 8) & 255) * 1023 + 127) / 255;
    uint32_t b = (((rgba >> 16) & 255) * 1023 + 127) / 255;
    return r | (g << 10) | (b << 20) | (3u << 30);
}
