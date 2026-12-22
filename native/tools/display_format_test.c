// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic surface negotiation, overlay packing and scanout timing.
#include <assert.h>
#include <stdio.h>
#include "../src/d1display.h"
#include "../src/d1pacer.h"

int main(void) {
    assert(d1_timestamp_ticks(100, 120, 64) == 20);
    assert(d1_timestamp_ticks(UINT64_MAX - 2, 3, 64) == 6);
    assert(d1_timestamp_ticks((1ull << 36) - 2, 4, 36) == 6);
    assert(d1_swapchain_count(2, 8, 1) == 2);
    assert(d1_swapchain_count(2, 8, 0) == 3);
    assert(d1_swapchain_count(2, 0, 1) == 2);
    assert(d1_swapchain_count(3, 0, 1) == 4);
    assert(d1_swapchain_count(3, 3, 1) == 3);
    assert(d1_swapchain_count(1, 1, 1) == 1);
    const VkSurfaceFormatKHR formats[] = {
        {VK_FORMAT_A2B10G10R10_UNORM_PACK32, VK_COLOR_SPACE_HDR10_ST2084_EXT},
        {VK_FORMAT_R8G8B8A8_UNORM, VK_COLOR_SPACE_DISPLAY_P3_NONLINEAR_EXT},
        {VK_FORMAT_R8G8B8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR},
        {VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR},
        {VK_FORMAT_A2B10G10R10_UNORM_PACK32, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR},
    };
    assert(d1_sdr_format(formats, 2, 1) == VK_FORMAT_UNDEFINED);
    assert(d1_sdr_format(formats, 3, 1) == VK_FORMAT_R8G8B8A8_UNORM);
    assert(d1_sdr_format(formats, 4, 1) == VK_FORMAT_B8G8R8A8_UNORM);
    assert(d1_sdr_format(formats, 5, 0) == VK_FORMAT_B8G8R8A8_UNORM);
    assert(d1_sdr_format(formats, 5, 1) == VK_FORMAT_A2B10G10R10_UNORM_PACK32);
    assert(d1_sdr_format(formats + 4, 1, 0) == VK_FORMAT_UNDEFINED);
    for (unsigned c = 0; c < 256; c++) {
        unsigned code = (unsigned)(c * 1023.0 / 255 + 0.5);
        for (unsigned k = 0; k < 3; k++)
            assert(d1_sdr_overlay10(c << (8 * k)) == ((3u << 30) | (code << (10 * k))));
    }
    assert(d1_sdr_overlay10(0xffffffffu) == 0xffffffffu);
    assert(scanout_period_ns(0, 1, 1) == 0);
    assert(scanout_period_ns(240, 0, 0) == 0);
    assert(scanout_period_ns(240, 0, 1) == 0);
    assert(scanout_period_ns(240, 1, 1) == 4166667);
    assert(scanout_period_ns(240, 1, 0) == 8333333);
    assert(scanout_period_ns(59.94, 1, 1) == 16683350);
    assert(scanout_delay(42, 0, 100) == 0);
    assert(scanout_delay(42, 41, 0) == 0);
    assert(scanout_delay(42, 43, 10) == 0);
    assert(scanout_delay(42, 39, 10) == 7);
    assert(scanout_delay(49, 39, 10) == 0);
    assert(scanout_delay(100, 39, 10) == 0);
    puts("SDR format, overlay and scanout timing passed");
}
