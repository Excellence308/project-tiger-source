# SPDX-License-Identifier: GPL-2.0-or-later
"""tools/item_manager/talent_node.py, offline: the codec, the grid tool and the manifest are replaced
by small stand-ins, so what runs is the tool's own logic (node choice and exclusive sets, --grid,
the ornament slot, the non-subclass peer pass-through). Whether the game agrees is not tested here."""
import importlib.util
import io
import contextlib
import json
import os
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest import mock

REPO = Path(__file__).resolve().parents[1]
TOOL_DIR = REPO / "tools" / "item_manager"


def load():
    if str(TOOL_DIR) not in sys.path:
        sys.path.insert(0, str(TOOL_DIR))
    spec = importlib.util.spec_from_file_location("talent_node_under_test", TOOL_DIR / "talent_node.py")
    mod = importlib.util.module_from_spec(spec)
    # item_manager scans the lab's run folders for the oracle and the executable when it is imported;
    # naming them (nothing here runs either) keeps the import instant.
    with mock.patch.dict(os.environ, {"D1_ORACLE": os.environ.get("D1_ORACLE", "unused"), "D1_EBOOT": os.environ.get("D1_EBOOT", "unused")}):
        spec.loader.exec_module(mod)
    return mod


GRID = 7
NO_SET = 0x811C9DC5
# nodes 0 and 1 exclude each other (set 5); node 2 is alone; 3 and 4 exclude each other (set 6)
SETS = {"sets": [5, 5, NO_SET, 6, 6], "no_set": NO_SET, "rolls": {"3": ["multi", 1, 3], "4": ["option", 0, 5]}}


def element(grid=GRID, active=(0, 2), content=100, slot=0xFFFF):
    el = bytearray(0x5A + 36 + 8)
    struct.pack_into("<H", el, 0x24, content)
    struct.pack_into("<H", el, 0x26, slot)
    struct.pack_into("<H", el, 0x58, grid)
    for n in active:
        el[0x5A + n] = 1
    return el


class Run:
    """One run of main() with the element the stand-in codec returns; .result is the JSON line,
    .out_element the element written."""

    def __init__(self, tn, el, node, extra=(), subclass=False, ornaments=None, grid_tool=None, kept=None, store="store-a"):
        self.tn = tn
        self.dir = tempfile.TemporaryDirectory()
        d = Path(self.dir.name)
        (d / "el.bin").write_bytes(b"element")
        (d / "peer.bin").write_bytes(b"peer-bytes")
        written = {}
        patches = [
            mock.patch.object(tn, "decode", lambda tag, payload, name: bytearray(el) if tag == tn.m.ITEM_TAG else bytearray(b"PEER")),
            mock.patch.object(tn.m, "encode", lambda tag, payload, name: (written.__setitem__(tag, bytes(payload)) or bytes(payload))),
            mock.patch.object(tn, "sets_of", lambda grid: SETS),
            mock.patch.object(tn.m, "HOSTED", False),  # another test file may have imported the module in hosted mode
            mock.patch.object(tn.m, "WORK", str(d)),
            mock.patch.object(tn, "KEPT", kept or str(d / "kept")),
            mock.patch.object(tn.m, "_store_dir", lambda: store),
            mock.patch.object(tn.m, "ITEMS", {100: {"bucket": tn.m.SUBCLASS if subclass else -1}}),
            mock.patch.object(tn, "fixup", lambda: mock.Mock(fix=lambda kind, peer, grid, flag, active=None: b"FIXED:" + bytes(map(int, active)))),
            mock.patch.object(tn.grids, "_env", lambda: {}),
            mock.patch.dict(os.environ, {}),
        ]
        if ornaments is not None:
            patches.append(mock.patch.object(tn, "_ORNAMENTS", ornaments))
        if grid_tool is not None:
            patches.append(mock.patch.object(tn.grids, "_tool", lambda g: grid_tool))
        out = io.StringIO()
        with contextlib.ExitStack() as st:
            for p in patches:
                st.enter_context(p)
            with contextlib.redirect_stdout(out):
                self.code = tn.main(["--element", str(d / "el.bin"), "--peer", str(d / "peer.bin"), "--node", str(node),
                                     "--out-element", str(d / "el2.bin"), "--out-peer", str(d / "peer2.bin"), *extra])
        self.result = json.loads(out.getvalue().strip().splitlines()[-1])
        self.out_element = (d / "el2.bin").read_bytes() if (d / "el2.bin").exists() else None
        self.out_peer = (d / "peer2.bin").read_bytes() if (d / "peer2.bin").exists() else None

    def active(self):
        return [i for i in range(36) if self.out_element[0x5A + i] == 1]


class TalentNodeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tn = load()

    def test_a_node_replaces_the_one_in_its_exclusive_set(self):
        r = Run(self.tn, element(active=(0, 2)), 1)
        self.assertEqual(r.code, 0)
        self.assertEqual(r.active(), [1, 2])
        self.assertTrue(r.result["changed"])
        self.assertEqual(r.result["grid"], GRID)

    def test_switching_back_restores_a_rolled_step(self):
        with tempfile.TemporaryDirectory() as kept:
            el = element(active=(0,))
            el[0x5A] = 3
            away = Run(self.tn, el, 1, kept=kept)
            self.assertEqual(away.out_element[0x5A:0x5C], bytes([0, 1]))
            # Another store's item with the same instance has nothing kept.
            other = Run(self.tn, bytearray(away.out_element), 0, kept=kept, store="store-b")
            self.assertEqual(other.out_element[0x5A:0x5C], bytes([1, 0]))
            back = Run(self.tn, bytearray(away.out_element), 0, kept=kept)
            self.assertEqual(back.out_element[0x5A:0x5C], bytes([3, 0]))

    def test_a_rolled_node_takes_its_state_from_its_kind(self):
        el = element(active=())
        el[0x7E + 1] = 5
        self.assertEqual(Run(self.tn, el, 3).out_element[0x5A + 3], 3)  # multi-step: 5 % 3 + 1
        self.assertEqual(Run(self.tn, el, 4).out_element[0x5A + 4], 1)  # option: exactly 1

    def test_a_node_without_a_set_leaves_the_others(self):
        r = Run(self.tn, element(active=(0,)), 2)
        self.assertEqual(r.active(), [0, 2])

    def test_node_minus_one_changes_nothing(self):
        r = Run(self.tn, element(active=(0, 2)), -1)
        self.assertEqual(r.active(), [0, 2])
        self.assertFalse(r.result["changed"])

    def test_a_node_outside_the_grid_is_refused(self):
        r = Run(self.tn, element(), 5)
        self.assertEqual(r.code, 1)
        self.assertFalse(r.result["ok"])
        self.assertIn("outside grid", r.result["error"])

    def test_an_item_without_a_grid_is_refused(self):
        r = Run(self.tn, element(grid=0xFFFF), 1)
        self.assertEqual(r.code, 1)
        self.assertIn("no talent grid", r.result["error"])

    def test_a_weapon_node_leaves_the_peer_view_alone(self):
        r = Run(self.tn, element(), 1, subclass=False)
        self.assertFalse(r.result["subclass"])
        self.assertEqual(r.out_peer, b"peer-bytes")

    def test_a_subclass_node_rebuilds_the_peer_view_from_the_active_nodes(self):
        r = Run(self.tn, element(active=(0, 2)), 1, subclass=True)
        self.assertTrue(r.result["subclass"])
        self.assertEqual(r.out_peer, b"FIXED:" + bytes([1, 2]))

    def test_grid_gives_the_element_that_grid_and_its_default_nodes(self):
        r = Run(self.tn, element(grid=132, active=(0, 1, 2, 3)), -1, extra=("--grid", "9"),
                grid_tool={"nodes": 5, "active_nodes": [1, 4]})
        self.assertEqual(r.code, 0)
        self.assertEqual(r.result["grid"], 9)
        self.assertEqual(r.active(), [1, 4])
        self.assertEqual(struct.unpack_from("<H", r.out_element, 0x58)[0], 9)

    def test_grid_with_too_many_nodes_is_refused(self):
        r = Run(self.tn, element(), -1, extra=("--grid", "9"), grid_tool={"nodes": 40, "active_nodes": []})
        self.assertEqual(r.code, 1)
        self.assertIn("holds 36", r.result["error"])

    def slot(self, r):
        return struct.unpack_from("<H", r.out_element, 0x26)[0]

    # grid 7: node 3 plugs ornament item 900 (content 1500), node 4 plugs 901 (content 1501)
    ORN = ({GRID: {3: 900, 4: 901}}, {900: 1500, 901: 1501})

    def test_without_the_ornaments_flag_nothing_is_written_and_no_ornament_reported(self):
        r = Run(self.tn, element(active=(0,), slot=0xFFFF), 3, ornaments=self.ORN)
        self.assertEqual(self.slot(r), 0xFFFF)
        self.assertNotIn("ornament", r.result)

    def test_an_ornament_node_is_recorded_in_the_first_extra_slot(self):
        r = Run(self.tn, element(active=(0,), slot=0xFFFF), 3, extra=("--ornaments",), ornaments=self.ORN)
        self.assertEqual(self.slot(r), 1500)
        self.assertEqual(r.result["ornament"]["plug"], 1500)

    def test_another_of_the_grids_own_ornaments_is_replaced(self):
        r = Run(self.tn, element(active=(0, 3), slot=1500), 4, extra=("--ornaments",), ornaments=self.ORN)
        self.assertEqual(self.slot(r), 1501)

    def test_what_the_game_put_in_the_slot_is_never_overwritten(self):
        r = Run(self.tn, element(active=(0,), slot=777), 3, extra=("--ornaments",), ornaments=self.ORN)
        self.assertEqual(self.slot(r), 777)

    def test_a_grid_without_ornament_sockets_is_untouched(self):
        r = Run(self.tn, element(active=(0,), slot=0xFFFF), 1, extra=("--ornaments",), ornaments=({99: {0: 900}}, {900: 1500}))
        self.assertEqual(self.slot(r), 0xFFFF)
        self.assertFalse(r.result["ornament"]["has"])

    def test_ornament_of_names_the_active_plug_and_all_the_grids_plugs(self):
        with mock.patch.object(self.tn, "_ORNAMENTS", self.ORN):
            self.assertEqual(self.tn.ornament_of(GRID, [3]), {"has": True, "plug": 1500, "plugs": [1500, 1501]})
            self.assertEqual(self.tn.ornament_of(GRID, [0]), {"has": True, "plug": None, "plugs": [1500, 1501]})
            self.assertEqual(self.tn.ornament_of(55, [3]), {"has": False, "plug": None, "plugs": []})

    def test_the_manifest_missing_means_no_ornaments(self):
        with mock.patch.object(self.tn, "_ORNAMENTS", None), mock.patch.object(self.tn.m, "MANIFEST", tempfile.gettempdir() + "/no-such-manifest-dir"):
            self.assertEqual(self.tn._ornaments(), ({}, {}))
        self.tn._ORNAMENTS = None


if __name__ == "__main__":
    unittest.main()
