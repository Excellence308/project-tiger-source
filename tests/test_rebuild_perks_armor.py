import importlib.util
import io
import json
from pathlib import Path
import struct
import sys
import unittest
from contextlib import redirect_stdout
from unittest.mock import patch

REPO = Path(__file__).resolve().parents[1]


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


class ArmourAbilityOptions(unittest.TestCase):
    def setUp(self):
        self.rp = load("rebuild_perks", REPO / "tools" / "item_manager" / "rebuild_perks.py")
        self.tg = self.rp.load_talent_grid()

    def grid(self, entries):
        """One node holding an ability list of (option, target) entries, read back as grid 7."""
        blob = bytearray(struct.pack("<QII", len(entries), self.tg.ABILITY_LIST, 0))
        for option, target in entries:
            e = bytearray(16)
            struct.pack_into("<I", e, 0, option)
            e[4], e[0xB] = target, 0xFF
            blob += e
        nodes = [{"index": 0, "steps": 0, "end": len(blob), "set": self.tg.NO_SET}]
        self.tg.read_grid = lambda g: (0, bytes(blob), nodes)

    def test_an_exotic_option_joins_the_row_it_targets(self):
        # Celestial Nighthawk's two options target the Golden Gun row (5) of a Gunslinger.
        self.grid([(0x0DED366D, 5), (0x43111BFD, 5), (0x25AD7BA9, 0xFF), (self.tg.NO_SET, 5)])
        pairs = self.rp.ability_options_for_spec(self.tg, "7:0")
        self.assertEqual(pairs, [(0x0DED366D, 5), (0x43111BFD, 5)])
        slots = [{"slot": 1, "row": 5, "options": ["0x29ff1dc5", "0x686a9475"]},
                 {"slot": 2, "row": 3, "options": []}]
        self.rp.merge_item_options(slots, pairs + pairs)
        self.assertEqual(slots[0]["options"], ["0x29ff1dc5", "0x686a9475", "0x0ded366d", "0x43111bfd"])
        self.assertEqual(slots[1]["options"], [])

    def test_subclass_stats_count_active_nodes_only(self):
        # Three nodes each carry a key-2 entry (roll_slot 255, 1.0); node 2 is inactive, so Armor is 2
        # and Agility/Recovery, absent from the active nodes, stay 0.
        blob = struct.pack("<QII", 1, self.rp.TAG_STAT_LIST, 0) + struct.pack("<IffI", 0, 1.0, 1.0, 2 | 255 << 8)
        nodes = [{"index": i, "steps": i * len(blob), "end": (i + 1) * len(blob)} for i in range(3)]
        self.tg.read_grid = lambda g: (0, blob * 3, nodes)
        self.assertEqual(self.rp.subclass_stats(self.tg, "7:0,1"), {2: 2, 3: 0, 4: 0})

    def test_an_active_random_node_uses_the_step_in_its_state_byte(self):
        # Three choices with a perk each (a damage node: Void 40, Solar 30, Arc 20), rolled by byte 2.
        blob = bytearray()
        for perk in (40, 30, 20):
            blob += struct.pack("<QIIH6x", 1, self.rp.TAG_PERK_LIST, 0, perk)

        def node(kind, byte):
            self.tg.read_grid = lambda g: (0, bytes(blob), [{"index": 0, "steps": 0, "end": len(blob), "roll": (kind, byte, 3)}])

        def perks(spec):
            return self.rp.perks_for_spec(self.tg, spec, 16)

        # A multi-step node: the state byte says the step; without one (the older spec), the roll byte.
        node("multi", 2)
        for state, perk in ((1, 40), (2, 30), (3, 20)):
            self.assertEqual(perks(f"7:0={state}:0000010000000000"), [perk])
        self.assertEqual(perks("7:0:0000010000000000"), [30])
        # An option node: its roll byte, whatever the state; with none, the last option.
        node("option", 2)
        self.assertEqual(perks("7:0=1:0000050000000000"), [20])
        node("option", -1)
        self.assertEqual(perks("7:0=1:0000000000000000"), [20])

    def test_a_multi_step_stat_node_gives_the_stats_of_its_state_bytes_step(self):
        # Three steps of 1, 2 and 3 times the Intellect budget (roll_slot 255: fmin); no roll byte.
        blob = bytearray()
        for weight in (1.0, 2.0, 3.0):
            blob += struct.pack("<QIIIffI", 1, self.rp.TAG_STAT_LIST, 0, 0, weight, weight, 5 | 255 << 8)
        nodes = [{"index": 0, "steps": 0, "end": len(blob), "roll": ("multi", -1, 3)}]
        self.tg.read_grid = lambda g: (0, bytes(blob), nodes)
        curves = {1: [[0, 100]], 5: [[0, 100]]}

        def intellect(active):
            return self.rp.derive_item_stats(self.tg, curves, {5: {1: 1.0}}, f"1:7:{active}:0000000000000000:40:0")[5]

        self.assertEqual(intellect("0=3"), 300)
        self.assertEqual(intellect("0"), 100)  # the older spec, without state bytes

    def test_inactive_nodes_add_nothing(self):
        self.grid([(0x0DED366D, 5)])
        self.assertEqual(self.rp.ability_options_for_spec(self.tg, "7"), [])

    def rebuild_slots(self, subclass, *args):
        output = io.StringIO()
        argv = ["rebuild_perks.py", "--subclass", subclass, *args]
        with (
            patch.object(self.rp, "load_talent_grid", return_value=self.tg),
            patch.object(sys, "argv", argv),
            redirect_stdout(output),
        ):
            self.assertEqual(self.rp.main(), 0)
        return json.loads(output.getvalue())["slots"]

    def test_all_nodes_off_clears_old_abilities_but_a_missing_grid_leaves_them_alone(self):
        self.grid([])
        self.assertIsNone(self.rebuild_slots("0xFFFF:"))
        self.assertEqual(self.rebuild_slots("7:"), [{"slot": i, "row": 0xFF, "options": []} for i in range(5)])

    def test_rebuild_merges_only_equipped_armor_options_when_enabled(self):
        self.grid([(1, 3)])
        with patch.object(self.tg, "abilities", side_effect=lambda *_: {
            "slots": [{"slot": 3, "row": 3, "options": ["0x00000002"]}]
        }):
            def rebuild(*args):
                return self.rebuild_slots("0:0", *args)[0]["options"]

            option = "--armor-ability-options"
            boots = ("--item", "7:0")
            default_options = ["0x00000002"]
            self.assertEqual(rebuild(*boots), default_options)
            self.assertEqual(rebuild(option, *boots), [*default_options, "0x00000001"])
            self.assertEqual(rebuild(option, "--item", "7"), default_options)
            self.assertEqual(rebuild(option), default_options)


if __name__ == "__main__":
    unittest.main()
