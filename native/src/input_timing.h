// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdint.h>

// CLOCK_MONOTONIC at SDL event handling and the corresponding late MAIN_VIEW getter.
typedef struct {
    uint64_t motion_ns, view_ns;
} InputTiming;
