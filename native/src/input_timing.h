// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdint.h>

// CLOCK_MONOTONIC at SDL event handling and the corresponding late MAIN_VIEW getter.
typedef struct {
    uint64_t motion_ns, view_ns;
} InputTiming;

// Times on the same clock, attached to the matching submit-and-flip record.
typedef struct {
    InputTiming input;
    uint64_t gnm_ns;
} FlipTiming;

// Pre-present timing passed from VideoOut to Vulkan for capped present pacing.
typedef struct {
    uint64_t gnm_ns, video_ns;
    int backlog;
} D1PresentTiming;
