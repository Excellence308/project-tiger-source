import importlib.util
import os
from pathlib import Path
import struct
import unittest
from unittest.mock import patch

REPO = Path(__file__).resolve().parents[1]


def load_talent_grid():
    path = REPO / "tools" / "ps4_setup" / "d1-talent-grid.py"
    spec = importlib.util.spec_from_file_location("d1_talent_grid", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def make_step_blob(tg, node_specs):
    """Build a synthetic definition blob + node list matching lists_in()."""
    blob = bytearray()
    nodes = []
    for idx, (excl_set, ab_entries, perks) in enumerate(node_specs):
        start = len(blob)
        if ab_entries:
            blob += struct.pack("<QII", len(ab_entries), tg.ABILITY_LIST, 0)
            for option, target, row, slot in ab_entries:
                entry = bytearray(16)
                struct.pack_into("<I", entry, 0, option)
                entry[4] = target
                entry[0xB] = row
                struct.pack_into("<I", entry, 0xC, slot)
                blob += entry
        if perks:
            blob += struct.pack("<QII", len(perks), tg.PERK_LIST, 0)
            blob += struct.pack(f"<{len(perks)}H", *perks)
        end = len(blob)
        nodes.append({"index": idx, "steps": start, "end": end, "set": excl_set})
    return bytes(blob), nodes


class TalentGridTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tg = load_talent_grid()

    def test_parse_active_valid_and_rejects_bad(self):
        self.assertEqual(self.tg.parse_active("0, 2,5"), [0, 2, 5])
        for bad in ("", "   ", "1,,2", ",1", "1,", "abc", "1,foo"):
            with self.subTest(bad=bad):
                with self.assertRaises(ValueError):
                    self.tg.parse_active(bad)

    def test_abilities_default_and_swap_synthetic(self):
        tg = self.tg
        # Node 0 (no set), Node 1 & Node 2 share exclusive set 10 -> default_active selects [0, 1]
        blob, nodes = make_step_blob(tg, [
            (tg.NO_SET, [(0x1001, 2, 2, 0)], [42]),
            (10, [(0x2001, 5, 5, 1)], [7]),
            (10, [(0x3002, 9, 9, 1)], [11]),
        ])
        with patch.object(tg, "read_grid", return_value=(0x12345678, blob, nodes)):
            self.assertEqual(tg.default_active(nodes), [0, 1])
            default_res = tg.abilities(132)
            explicit_default = tg.abilities(132, tg.default_active(nodes))
            self.assertEqual(default_res, explicit_default)
            self.assertEqual(default_res["slots"][1]["row"], 5)
            self.assertEqual(default_res["slots"][1]["options"], ["0x00002001"])
            self.assertEqual(default_res["perks"], [42, 7])

            swapped = tg.abilities(132, [0, 2])
            self.assertEqual(swapped["slots"][1]["row"], 9)
            self.assertEqual(swapped["slots"][1]["options"], ["0x00003002"])
            self.assertEqual(swapped["perks"], [42, 11])

            for bad_idx in (-1, 3, 99):
                with self.assertRaises(ValueError):
                    tg.abilities(132, [0, bad_idx])

    def test_missing_abilities_are_distinct_from_selected_row_zero(self):
        tg = self.tg
        blob, nodes = make_step_blob(tg, [
            # An option for row zero and a global option. Neither selects an ability.
            (tg.NO_SET, [(0x1001, 0, 0xFF, 1), (0x1002, 0xFF, 0xFF, 3)], [42]),
            (tg.NO_SET, [(tg.NO_SET, 0xFF, 0, 1)], []),  # Stormtrance
            (tg.NO_SET, [(0x1003, 7, 7, 3)], []),       # jump
        ])
        empty = [{"slot": i, "row": 0xFF, "options": []} for i in range(5)]
        with patch.object(tg, "read_grid", return_value=(0x12345678, blob, nodes)):
            self.assertEqual(tg.abilities(1, [])["slots"], empty)
            self.assertEqual(tg.abilities(1, [0])["slots"], empty)
            selected = tg.abilities(1, [0, 1])["slots"]
            self.assertEqual(selected[1], {"slot": 1, "row": 0, "options": ["0x00001001"]})
            self.assertEqual(selected[3], empty[3])
            jump = tg.abilities(1, [0, 2])["slots"]
            self.assertEqual(jump[1], empty[1])
            self.assertEqual(jump[3], {"slot": 3, "row": 7, "options": ["0x00001003"]})

    @unittest.skipUnless(
        os.environ.get("D1_EBOOT") and Path(os.environ["D1_EBOOT"]).is_file(),
        "D1_EBOOT not set; skipping live-package talent-grid test",
    )
    def test_real_grid_132_defaults_if_present(self):
        _, _, nodes = self.tg.read_grid(132)
        self.assertEqual(self.tg.abilities(132), self.tg.abilities(132, self.tg.default_active(nodes)))
