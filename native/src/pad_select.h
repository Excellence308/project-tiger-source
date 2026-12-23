// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef D1_PAD_SELECT_H
#define D1_PAD_SELECT_H
#include <stdint.h>
#include <string.h>

// Preserve the default first-device choice. Opt in to trying the rest in SDL order.
static inline void* d1_open_pad(const uint32_t* ids, int count, const char* fallback,
                                void* (*open_pad)(uint32_t)) {
    if (!ids || count <= 0) return 0;
    int limit = fallback && strcmp(fallback, "1") == 0 ? count : 1;
    for (int i = 0; i < limit; ++i) {
        void* pad = open_pad(ids[i]);
        if (pad) return pad;
    }
    return 0;
}
#endif
