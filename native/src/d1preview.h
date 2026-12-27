// SPDX-License-Identifier: GPL-2.0-or-later
// Build 56578 UI scene camera. The tick builds the view (0xacd172), but the
// UI writes normalized cursor coordinates every frame (0x980373 -> 0xaca5b0).
#pragma once

#include <math.h>
#include <stdint.h>
#include <string.h>

// 0x980885 -> 0xacd2f0 stores four clip-space positions, one tint and one
// texture handle per backdrop quad. 0xacd1be..0xacd1df aligns the three
// arrays and passes them to the game's double-buffered publisher.
typedef struct {
    const void *positions, *tints, *textures;
    uint32_t count;
} D1PreviewLayers;

typedef struct {
    _Alignas(16) uint8_t positions[16 * 4 * 16];
    _Alignas(16) uint8_t tints[16 * 16];
    uint32_t textures[16];
    uint32_t count;
} D1PreviewLayerSnap;

static inline int d1_preview_layers(const uint8_t* scene, D1PreviewLayers* out) {
    uint64_t vertices, tints, count;
    memcpy(&vertices, scene + 0xdc0, sizeof vertices);
    memcpy(&tints, scene + 0xee0, sizeof tints);
    memcpy(&count, scene + 0xf30, sizeof count);
    // 0x981b01 limits the UI list to 16 quads. Never mix partial lists.
    if (count > 16 || vertices != 4 * count || tints != count) return 0;
    out->positions = scene + 0x9b0;
    out->tints = scene + 0xdd0;
    out->textures = scene + 0xef0;
    out->count = (uint32_t)count;
    return 1;
}

static inline int d1_preview_layers_copy(const uint8_t* scene, D1PreviewLayerSnap* out) {
    D1PreviewLayers layers;
    if (!d1_preview_layers(scene, &layers)) return 0;
    out->count = layers.count;
    if (layers.count) {
        memcpy(out->positions, layers.positions, (size_t)layers.count * 4 * 16);
        memcpy(out->tints, layers.tints, (size_t)layers.count * 16);
        memcpy(out->textures, layers.textures, (size_t)layers.count * 4);
    }
    return 1;
}

static inline int d1_preview_layers_same(const D1PreviewLayerSnap* a, const D1PreviewLayerSnap* b) {
    if (a->count != b->count) return 0;
    if (!a->count) return 1;
    return !memcmp(a->positions, b->positions, (size_t)a->count * 4 * 16) &&
           !memcmp(a->tints, b->tints, (size_t)a->count * 16) &&
           !memcmp(a->textures, b->textures, (size_t)a->count * 4);
}

// Only edit the extracted view. The scene's cached matrix must stay intact
// for the next copy, including frames where the simulation hasn't advanced.
static inline void d1_preview_parallax(float* view, const uint8_t* scene, float scale) {
    // 0xacd12b selects one of eight 0xb0-byte slots. 0xaca5b0 only writes
    // type 1, with the camera data aligned to 16 bytes after the slot header.
    uint32_t index, type;
    memcpy(&index, scene + 0x580, sizeof index);
    if (index >= 8) return;
    const uint8_t* slot = scene + index * 0xb0;
    memcpy(&type, slot + 4, sizeof type);
    if (type != 1) return;
    const uint8_t* camera = slot + 0x10;
    float gain[2], cursor[2];
    memcpy(gain, camera + 0x7c, sizeof gain);
    memcpy(cursor, camera + 0x84, sizeof cursor);
    if (gain[0] == 0 && gain[1] == 0) return;

    // 0xacbb04..0xacbd08 scales the cursor by camera distance and per-axis
    // gain, applying the aspect ratio to X. Recover aspect from the projection
    // (0xacbf8d..0xacbfe1) so the preview follows the game's viewport.
    const float* proj = view + 0x40 / sizeof(float);
    const float* eye = view + 0xc0 / sizeof(float);
    if (!(proj[0] > 0 && proj[5] > 0)) return;
    float aspect = proj[5] / proj[0];
    float distance = sqrtf(eye[0]*eye[0] + eye[1]*eye[1] + eye[2]*eye[2]);
    if (!(distance > 0)) return;
    float dx = -((scale * cursor[0]) * distance * gain[0]) * aspect;
    float dy =   (scale * cursor[1]) * distance * gain[1];

    // 0xacbd4f..0xacbef1 adds parallax only to the translation column.
    // Rebuild from the basis so the old tick's offset is never added twice.
    float x = dx - (eye[0]*view[0] + eye[1]*view[4] + eye[2]*view[8]);
    float y = dy - (eye[0]*view[1] + eye[1]*view[5] + eye[2]*view[9]);
    if (!isfinite(x) || !isfinite(y)) return;
    view[12] = x;
    view[13] = y;
}
