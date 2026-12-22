// SPDX-License-Identifier: GPL-2.0-or-later
// Build with make build/video_gamma_test. No game files or Vulkan device needed.
#include "../src/hle_gpu.c"
#include <assert.h>
#include <math.h>

void d1_log(const char* fmt, ...) {}

int main(void) {
    float a[4] = {0, 0, 0, 42}, b[4] = {0, 0, 0, 42};
    assert(d1_video_gamma() == 1);
    assert(!vo_set_gamma(a, 0.75f, 12));
    assert(a[0] == a[1] && a[1] == a[2] && a[2] == 0.75f && a[3] == 42);
    assert(!vo_set_gamma(b, 1.5f, 16));
    assert(b[0] == b[1] && b[1] == b[2] && b[2] == 1.5f && b[3] == 0);
    assert(d1_video_gamma() == 1);
    assert(!vo_adjust_color(1, b, 16) && d1_video_gamma() == 1.5f);
    assert(vo_set_gamma(a, NAN, 12) < 0 && vo_set_gamma(a, 0, 12) < 0);
    assert(vo_set_gamma(a, 2.1f, 12) < 0 && vo_set_gamma(a, 1, 8) < 0);
    assert(vo_set_gamma(NULL, 1, 16) < 0 && vo_adjust_color(1, NULL, 16) < 0);
    assert(vo_adjust_color(1, a, 8) < 0 && vo_adjust_color(0, a, 12) < 0);
    assert(d1_video_gamma() == 1.5f);
    assert(!vo_adjust_color(1, a, 12) && d1_video_gamma() == 0.75f);
    assert(!vo_set_gamma(a, 1, 16) && d1_video_gamma() == 0.75f);
    assert(!vo_adjust_color(1, a, 16) && d1_video_gamma() == 1);
    puts("VideoOut gamma OK");
}
