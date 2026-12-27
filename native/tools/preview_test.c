// SPDX-License-Identifier: GPL-2.0-or-later
// cc -std=c11 tools/preview_test.c -lm -o preview_test
#include <assert.h>
#include <stdio.h>
#include "../src/d1preview.h"

static void test_layers(void) {
    _Alignas(16) uint8_t scene[0xf38] = {0};
    D1PreviewLayers layers;
    assert(d1_preview_layers(scene, &layers) && !layers.count);
    uint64_t n = 16, vertices = n * 4;
    memcpy(scene + 0xf30, &n, sizeof n);
    memcpy(scene + 0xdc0, &vertices, sizeof vertices);
    assert(!d1_preview_layers(scene, &layers));
    memcpy(scene + 0xee0, &n, sizeof n);
    assert(d1_preview_layers(scene, &layers) && layers.count == n);
    assert(layers.positions == scene + 0x9b0);
    assert(layers.tints == scene + 0xdd0);
    assert(layers.textures == scene + 0xef0);
    vertices--;
    memcpy(scene + 0xdc0, &vertices, sizeof vertices);
    assert(!d1_preview_layers(scene, &layers));
    n++;
    vertices = n * 4;
    memcpy(scene + 0xf30, &n, sizeof n);
    memcpy(scene + 0xdc0, &vertices, sizeof vertices);
    memcpy(scene + 0xee0, &n, sizeof n);
    assert(!d1_preview_layers(scene, &layers));

    // Snapshot copy isolates X6 from subsequent 0xACD2F0 writes and compares active quads only.
    D1PreviewLayerSnap a, b;
    memset(&a, 0xAA, sizeof a);
    memset(&b, 0x55, sizeof b);
    n = 2;
    vertices = n * 4;
    memcpy(scene + 0xf30, &n, sizeof n);
    memcpy(scene + 0xdc0, &vertices, sizeof vertices);
    memcpy(scene + 0xee0, &n, sizeof n);
    for (uint32_t i = 0; i < 2 * 4 * 16; i++) scene[0x9b0 + i] = (uint8_t)(i + 1);
    for (uint32_t i = 0; i < 2 * 16; i++) scene[0xdd0 + i] = (uint8_t)(0x80 + i);
    uint32_t tex[2] = {0x11223344u, 0x55667788u};
    memcpy(scene + 0xef0, tex, sizeof tex);
    assert(d1_preview_layers_copy(scene, &a) && a.count == 2);
    assert(d1_preview_layers_copy(scene, &b) && b.count == 2);
    assert(d1_preview_layers_same(&a, &b));

    // Mutating scene mid-copy does not alter an already-captured snapshot.
    memset(scene + 0x9b0, 0, 2 * 4 * 16);
    uint64_t zero = 0;
    memcpy(scene + 0xdc0, &zero, sizeof zero);
    assert(!d1_preview_layers_copy(scene, &b));
    assert(a.textures[0] == 0x11223344u && a.textures[1] == 0x55667788u && a.positions[0] == 1);

    // Changing any active field (position, tint, texture, or count) makes snapshots differ.
    b = a;
    b.positions[3] ^= 1;
    assert(!d1_preview_layers_same(&a, &b));
    b = a;
    b.tints[17] ^= 1;
    assert(!d1_preview_layers_same(&a, &b));
    b = a;
    b.textures[1] ^= 1;
    assert(!d1_preview_layers_same(&a, &b));
    b = a;
    b.count = 0;
    assert(!d1_preview_layers_same(&a, &b));
    a.count = 0;
    assert(d1_preview_layers_same(&a, &b));
}

int main(void) {
    test_layers();
    uint8_t scene[0x590] = {0};
    uint8_t* slot = scene + 7 * 0xb0;
    uint8_t* camera = slot + 0x10;
    const float gain[] = {0.25f, 0.5f};
    memcpy(camera + 0x7c, gain, sizeof gain);
    scene[0x580] = 7;
    slot[4] = 1;

    // Rotated camera, eye distance 5, aspect 2. Stale X/Y already include
    // parallax from the last simulation tick. Only those two may change.
    const float cached[52] = {
        0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 2, -1, 0, 1,
        [16] = 3, [21] = 6, [48] = 3, [49] = 4, [51] = 1
    };
    float view[52], expected[52];
    memcpy(expected, cached, sizeof cached);
    for (int frame = -2; frame <= 2; frame++) {
        float cursor[] = {frame * 0.5f, -frame * 0.25f};
        memcpy(camera + 0x84, cursor, sizeof cursor);
        memcpy(view, cached, sizeof view);
        d1_preview_parallax(view, scene, 0.2f);
        expected[12] = 4.0f - frame * 0.25f;
        expected[13] = -3.0f - frame * 0.125f;
        assert(!memcmp(view, expected, sizeof view));
        d1_preview_parallax(view, scene, 0.2f);
        assert(!memcmp(view, expected, sizeof view));
    }

    memcpy(view, cached, sizeof view);
    scene[0x580] = 8;
    d1_preview_parallax(view, scene, 0.2f);
    assert(!memcmp(view, cached, sizeof view));
    scene[0x580] = 7;
    slot[4] = 2;
    d1_preview_parallax(view, scene, 0.2f);
    assert(!memcmp(view, cached, sizeof view));
    slot[4] = 1;
    float invalid = NAN;
    memcpy(camera + 0x88, &invalid, sizeof invalid);
    d1_preview_parallax(view, scene, 0.2f);
    assert(!memcmp(view, cached, sizeof view));
    puts("preview_test: PASS");
}
