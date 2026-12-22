# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline tests for PS4 Liverpool GB_TILE_MODE14 (Thin2DThin / ARRAY_2D_TILED_THIN1) layout and untiling."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NATIVE_SRC = ROOT / "native" / "src"

# Independent reference transcription of AMD GCN Sea Islands / PS4 Liverpool
# GB_TILE_MODE14 (Thin2DThin, ARRAY_2D_TILED_THIN1, PipeConfig::P8_32x32_16x16, 1x MSAA).
REF_PARAMS = {
    # bpe: (bank_w, bank_h, num_banks, aspect, macro_w, macro_h)
    1: (1, 4, 16, 4, 256, 128),
    2: (1, 2, 16, 2, 128, 128),
    4: (1, 1, 16, 2, 128, 64),
    8: (1, 1, 16, 2, 128, 64),
    16: (1, 1, 8, 1, 64, 64),
}


def ref_morton(x, y):
    return (
        (x & 1)
        | ((y & 1) << 1)
        | ((x & 2) << 1)
        | ((y & 2) << 2)
        | ((x & 4) << 2)
        | ((y & 4) << 3)
    )


def ref_tile14_addr_in_slice(x, y, slice_idx, pe, bpe):
    bank_w, bank_h, num_banks, aspect, macro_w, macro_h = REF_PARAMS[bpe]
    num_pipes = 8
    num_pipe_bits = 3
    num_bank_bits = num_banks.bit_length() - 1
    micro_tile_bytes = 64 * bpe
    elem_off = ref_morton(x & 7, y & 7) * bpe
    macro_tile_bytes = micro_tile_bytes * (macro_w // 8) * (macro_h // 8) // (num_pipes * num_banks)
    mt_per_row = pe // macro_w
    mt_off = ((y // macro_h) * mt_per_row + (x // macro_w)) * macro_tile_bytes
    tile_row = (y // 8) % bank_h
    tile_col = ((x // 8) // num_pipes) % bank_w
    tile_off = (tile_row * bank_w + tile_col) * micro_tile_bytes
    total_off = mt_off + tile_off + elem_off

    tx = x // 8
    ty = y // 8
    p0 = (tx & 1) ^ (ty & 1) ^ ((tx >> 1) & 1)
    p1 = ((tx >> 1) & 1) ^ ((ty >> 1) & 1)
    p2 = ((tx >> 2) & 1) ^ ((ty >> 2) & 1)
    pipe = p0 | (p1 << 1) | (p2 << 2)

    btx = tx // (bank_w * num_pipes)
    bty = ty // bank_h
    if num_banks == 16:
        b0 = (btx & 1) ^ ((bty >> 3) & 1)
        b1 = ((btx >> 1) & 1) ^ ((bty >> 2) & 1) ^ ((bty >> 3) & 1)
        b2 = ((btx >> 2) & 1) ^ ((bty >> 1) & 1)
        b3 = ((btx >> 3) & 1) ^ (bty & 1)
        bank = b0 | (b1 << 1) | (b2 << 2) | (b3 << 3)
    else:
        b0 = (btx & 1) ^ ((bty >> 2) & 1)
        b1 = ((btx >> 1) & 1) ^ ((bty >> 1) & 1) ^ ((bty >> 2) & 1)
        b2 = ((btx >> 2) & 1) ^ (bty & 1)
        bank = b0 | (b1 << 1) | (b2 << 2)
    bank = (bank ^ (((num_banks // 2) - 1) * slice_idx)) & (num_banks - 1)

    return (
        (total_off & 0xFF)
        | (pipe << 8)
        | (bank << (8 + num_pipe_bits))
        | ((total_off >> 8) << (8 + num_pipe_bits + num_bank_bits))
    )


C_HARNESS = r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gcn_tile.h"

static uint8_t morton[64];

static void init_morton(void) {
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
            morton[y * 8 + x] = (uint8_t)((x & 1) | ((y & 1) << 1) | ((x & 2) << 1) |
                                          ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3));
}

static uint32_t expected_word(uint32_t x, uint32_t y, uint32_t slice) {
    return ((slice & 0xffu) << 24) ^ (y * 0x9e3779b1u) ^ (x * 0x85ebca6bu) ^ 0x13579bdfu;
}

static void fill_elem(uint8_t* p, uint32_t bpe, uint32_t x, uint32_t y, uint32_t slice) {
    uint32_t v = expected_word(x, y, slice);
    for (uint32_t i = 0; i < bpe; i++) p[i] = (uint8_t)((v >> ((i & 3u) * 8u)) ^ (i * 0x3du));
}

static void check_case(uint32_t w, uint32_t h, uint32_t bpe, uint32_t slice) {
    GcnMacroTile mt;
    assert(gcn_tile14_params(bpe, &mt) == 1);
    uint32_t pe = 0, he = 0;
    gcn_tile14_slice_align(w, h, bpe, 1, &mt, &pe, &he);
    assert(pe >= w && he >= h);
    assert((pe % mt.macro_w) == 0 && (he % mt.macro_h) == 0);

    size_t slice_bytes = (size_t)pe * he * bpe;
    uint8_t* tiled = calloc(1, slice_bytes);
    uint8_t* seen = calloc(1, (size_t)pe * he);
    uint8_t* out = calloc(1, (size_t)w * h * bpe);
    assert(tiled && seen && out);

    /* Verify full-surface bijection across the entire aligned slice [0..pe) x [0..he). */
    for (uint32_t y = 0; y < he; y++) {
        for (uint32_t x = 0; x < pe; x++) {
            uint64_t off = gcn_tile14_addr_in_slice(x, y, slice, pe, bpe, &mt, morton);
            assert(off + bpe <= slice_bytes);
            assert((off % bpe) == 0);
            size_t slot = (size_t)(off / bpe);
            assert(seen[slot] == 0);
            seen[slot] = 1;
            fill_elem(tiled + off, bpe, x, y, slice);
        }
    }

    /* Verify fast micro-tile-batched untiler matches per-element addressing for every pixel. */
    gcn_untile_2d_thin(out, tiled, w, h, pe, bpe, slice, morton);
    uint8_t expect[16];
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            fill_elem(expect, bpe, x, y, slice);
            const uint8_t* got = out + ((size_t)y * w + x) * bpe;
            if (memcmp(got, expect, bpe) != 0) {
                fprintf(stderr, "mismatch w=%u h=%u bpe=%u slice=%u at (%u,%u)\n", w, h, bpe, slice, x, y);
                exit(1);
            }
        }
    }

    free(out);
    free(seen);
    free(tiled);
}

int main(void) {
    init_morton();

    /* Reject unsupported element sizes cleanly. */
    GcnMacroTile mt;
    assert(gcn_tile14_params(0, &mt) == 0);
    assert(gcn_tile14_params(3, &mt) == 0);
    assert(gcn_tile14_params(12, &mt) == 0);
    assert(gcn_tile14_params(32, &mt) == 0);

    /* Check bijection and untiling across all 5 Liverpool bpe modes, partial sizes, and slices. */
    const uint32_t bpes[] = {1, 2, 4, 8, 16};
    const uint32_t dims[][2] = {
        {1, 1}, {12, 18}, {32, 32}, {40, 1}, {63, 65}, {64, 64},
        {128, 64}, {137, 73}, {240, 135}, {256, 128}, {311, 259},
    };
    for (size_t bi = 0; bi < sizeof bpes / sizeof *bpes; bi++) {
        uint32_t bpe = bpes[bi];
        for (size_t di = 0; di < sizeof dims / sizeof *dims; di++) {
            check_case(dims[di][0], dims[di][1], bpe, 0);
        }
        /* Multi-slice bank rotation (e.g. cubemap faces / 2D arrays / 3D slices). */
        for (uint32_t s = 1; s < 8; s++) {
            check_case(137, 73, bpe, s);
        }
    }

    /* Check mip fallback transition (2D macro -> 1D micro) and 256-byte slice alignment. */
    for (size_t bi = 0; bi < sizeof bpes / sizeof *bpes; bi++) {
        uint32_t bpe = bpes[bi];
        assert(gcn_tile14_params(bpe, &mt) == 1);
        /* Mip 0 is always macro even when smaller than one macro-tile. */
        assert(gcn_tile14_is_macro_mip(0, 1, 1, &mt) == 1);
        assert(gcn_tile14_is_macro_mip(0, mt.macro_w - 1, mt.macro_h - 1, &mt) == 1);
        /* Mip >= 1 stays macro iff both dimensions >= macro-tile extents. */
        assert(gcn_tile14_is_macro_mip(1, mt.macro_w, mt.macro_h, &mt) == 1);
        assert(gcn_tile14_is_macro_mip(1, mt.macro_w - 1, mt.macro_h, &mt) == 0);
        assert(gcn_tile14_is_macro_mip(1, mt.macro_w, mt.macro_h - 1, &mt) == 0);
        /* Micro-tiled fallback aligns pitch so slice size is a multiple of 256 bytes. */
        uint32_t pe = 0, he = 0;
        gcn_tile14_slice_align(1, 1, bpe, 0, &mt, &pe, &he);
        assert(he == 8 && (pe % 8) == 0 && (((uint64_t)pe * he * bpe) % 256u) == 0);
        if (bpe == 1) assert(pe == 32);
        else if (bpe == 2) assert(pe == 16);
        else assert(pe == 8);
    }

    /* Print spot-checked addresses for cross-check against the Python reference. */
    const uint32_t pts[][3] = {
        {0, 0, 0}, {7, 7, 0}, {8, 0, 0}, {13, 29, 0}, {127, 63, 0},
        {128, 64, 0}, {255, 127, 0}, {311, 259, 0}, {137, 73, 3}, {200, 150, 5},
    };
    for (size_t bi = 0; bi < sizeof bpes / sizeof *bpes; bi++) {
        uint32_t bpe = bpes[bi];
        gcn_tile14_params(bpe, &mt);
        uint32_t pe = 0, he = 0;
        gcn_tile14_slice_align(320, 260, bpe, 1, &mt, &pe, &he);
        for (size_t pi = 0; pi < sizeof pts / sizeof *pts; pi++) {
            uint64_t off = gcn_tile14_addr_in_slice(pts[pi][0], pts[pi][1], pts[pi][2], pe, bpe, &mt, morton);
            printf("%u %u %u %u %u %llu\n", bpe, pe, pts[pi][0], pts[pi][1], pts[pi][2], (unsigned long long)off);
        }
    }
    return 0;
}
"""


class GcnTile14Tests(unittest.TestCase):
    def test_reference_bijection_single_macro_tile(self):
        for bpe, (_, _, _, _, mw, mh) in REF_PARAMS.items():
            total_bytes = mw * mh * bpe
            for slice_idx in (0, 1, 5):
                offsets = set()
                for y in range(mh):
                    for x in range(mw):
                        off = ref_tile14_addr_in_slice(x, y, slice_idx, mw, bpe)
                        self.assertEqual(off % bpe, 0)
                        self.assertLess(off, total_bytes)
                        offsets.add(off)
                self.assertEqual(len(offsets), mw * mh)

    def test_c_header_bijection_untile_and_reference_match(self):
        cc = shutil.which("gcc") or shutil.which("cc") or shutil.which("clang")
        if not cc:
            self.skipTest("no C compiler available on PATH to compile native/src/gcn_tile.h")
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / "test_tile14.c"
            exe = Path(td) / ("test_tile14.exe" if os.name == "nt" else "test_tile14")
            src.write_text(C_HARNESS, encoding="utf-8")
            comp = subprocess.run(
                [cc, "-O2", "-std=gnu11", "-Wall", "-Wextra", "-Werror", f"-I{NATIVE_SRC}", str(src), "-o", str(exe)],
                capture_output=True,
                text=True,
            )
            self.assertEqual(comp.returncode, 0, f"compile failed:\n{comp.stderr}")
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, f"C test failed:\n{run.stderr}")
            lines = [ln for ln in run.stdout.splitlines() if ln.strip()]
            self.assertEqual(len(lines), 50)
            for line in lines:
                bpe, pe, x, y, s, got = map(int, line.split())
                want = ref_tile14_addr_in_slice(x, y, s, pe, bpe)
                self.assertEqual(got, want, f"bpe={bpe} pe={pe} ({x},{y}) slice={s}: got {got}, want {want}")


if __name__ == "__main__":
    unittest.main()
