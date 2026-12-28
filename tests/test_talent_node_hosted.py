# SPDX-License-Identifier: GPL-2.0-or-later
"""tools/item_manager/talent_node.py on a host with no DIM manifest and with several calls at once, offline:
subclass detection from the committed subclass-grid table, one scratch folder per call, and a grid-sets.json
that is written atomically and survives a truncated file. The codec and grid tool are stand-ins (see
test_talent_node.py); whether the game agrees is not tested here."""
import csv
import importlib.util
import json
import os
from pathlib import Path
import shutil
import tempfile
import threading
import unittest
from unittest import mock

HERE = Path(__file__).resolve().parent
_spec = importlib.util.spec_from_file_location("test_talent_node_base", HERE / "test_talent_node.py")
base = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(base)
TABLE = base.REPO / "ps4" / "fixtures" / "56578" / "items" / "subclass-grid.tsv"


def table_rows():
    with open(TABLE, encoding="utf-8", newline="") as f:
        lines = [l for l in f if not l.startswith("#")]
    return list(csv.DictReader(lines, delimiter="\t"))


class SubclassTableTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tn = base.load()

    def setUp(self):
        self.tn._SUBCLASS_GRIDS = None

    def test_the_table_is_read_and_has_every_subclass_item(self):
        rows = table_rows()
        self.assertTrue(rows)
        got = self.tn.subclass_grids()
        self.assertEqual(got, {int(r["content_index"]): int(r["grid_index"]) for r in rows})

    def run_with(self, content, extra=(), subclass=False):
        # Run() knows only content 100 in its item table, so any other content has no bucket: no manifest.
        return base.Run(self.tn, base.element(active=(0, 2), content=content), -1, extra=extra, subclass=subclass,
                        grid_tool={"nodes": 5, "active_nodes": [0, 2]})

    def test_every_listed_content_is_a_subclass_with_no_manifest(self):
        listed = self.tn.subclass_grids()
        self.assertTrue(listed)
        for content in listed:
            r = self.run_with(content)
            self.assertTrue(r.result["subclass"], content)
            self.assertEqual(r.out_peer, b"FIXED:" + bytes([0, 2]))

    def test_a_weapon_is_not_a_subclass(self):
        weapon = max(self.tn.subclass_grids()) + 1
        r = self.run_with(weapon)
        self.assertFalse(r.result["subclass"])
        self.assertEqual(r.out_peer, b"peer-bytes")

    def test_the_manifest_path_is_unchanged(self):
        with mock.patch.object(self.tn, "_SUBCLASS_GRIDS", {}):
            self.assertTrue(self.run_with(100, subclass=True).result["subclass"])
            self.assertFalse(self.run_with(100, subclass=False).result["subclass"])

    def test_a_missing_table_means_no_table_subclasses(self):
        with mock.patch.object(self.tn, "SUBCLASS_TABLE", str(HERE / "no-such-table.tsv")):
            self.assertEqual(self.tn.subclass_grids(), {})

    def test_a_different_grid_than_the_table_is_reported_not_refused(self):
        with mock.patch.object(self.tn, "_SUBCLASS_GRIDS", {100: 9}):
            r = self.run_with(100, extra=("--grid", "11"))
            self.assertEqual(r.code, 0)
            self.assertEqual(r.result["table_grid"], 9)
            self.assertEqual(r.result["grid"], 11)
            self.assertNotIn("table_grid", self.run_with(100, extra=("--grid", "9")).result)
            self.assertNotIn("table_grid", self.run_with(100).result)


class ScratchTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tn = base.load()

    def test_parallel_calls_get_distinct_folders_that_are_removed(self):
        with tempfile.TemporaryDirectory() as root, mock.patch.object(self.tn.m, "WORK", root):
            dirs, seen = [], []
            barrier = threading.Barrier(16)

            def call():
                barrier.wait()
                d = self.tn.scratch_dir()
                with open(os.path.join(d, "talent-el.bin"), "wb") as f:
                    f.write(d.encode())
                dirs.append(d)
                with open(os.path.join(d, "talent-el.bin"), "rb") as f:
                    seen.append(f.read().decode() == d)

            threads = [threading.Thread(target=call) for _ in range(16)]
            for t in threads:
                t.start()
            for t in threads:
                t.join()
            self.assertEqual(len(set(dirs)), 16)
            self.assertTrue(all(seen))
            for d in dirs:
                self.assertEqual(os.path.dirname(d), root)
                shutil.rmtree(d)

    def test_main_removes_its_folder_and_restores_work(self):
        with tempfile.TemporaryDirectory() as root:
            seen = []
            real = self.tn.scratch_dir

            def spy():
                d = real()
                seen.append(d)
                return d

            with mock.patch.object(self.tn.m, "WORK", root), mock.patch.object(self.tn, "scratch_dir", spy):
                el = base.element()
                with mock.patch.object(self.tn, "decode", lambda tag, p, n: bytearray(el)), \
                        mock.patch.object(self.tn.m, "encode", lambda tag, p, n: bytes(p)), \
                        mock.patch.object(self.tn, "sets_of", lambda g: base.SETS), \
                        mock.patch.object(self.tn.m, "ITEMS", {100: {"bucket": -1}}):
                    d = Path(root)
                    (d / "el.bin").write_bytes(b"e")
                    (d / "peer.bin").write_bytes(b"p")
                    code = self.tn.main(["--element", str(d / "el.bin"), "--peer", str(d / "peer.bin"), "--node", "-1",
                                         "--out-element", str(d / "o1"), "--out-peer", str(d / "o2")])
                self.assertEqual(code, 0)
                self.assertEqual(self.tn.m.WORK, root)
            self.assertEqual(len(seen), 1)
            self.assertFalse(os.path.exists(seen[0]))

    def test_main_removes_its_folder_when_the_call_fails(self):
        with tempfile.TemporaryDirectory() as root:
            with mock.patch.object(self.tn.m, "WORK", root):
                with self.assertRaises(OSError):
                    self.tn.main(["--element", os.path.join(root, "missing"), "--peer", "x", "--node", "-1",
                                  "--out-element", "y", "--out-peer", "z"])
                self.assertEqual(self.tn.m.WORK, root)
                self.assertEqual(os.listdir(root), [])


class GridSetsCacheTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tn = base.load()

    def run_tool(self, calls):
        def fake(cmd, **kw):
            calls.append(cmd[-2])
            return mock.Mock(stdout=json.dumps(base.SETS), returncode=0)
        return fake

    def grid_file(self, rows):
        root = self.enterContext(tempfile.TemporaryDirectory())
        path = Path(root) / "grid-sets.json"
        path.write_text(json.dumps(rows), encoding="utf-8")
        self.enterContext(mock.patch.object(self.tn, "SETS_CACHE", str(path)))
        self.enterContext(mock.patch.object(self.tn.grids, "_env", lambda: {}))
        self.calls = []
        self.enterContext(mock.patch.object(self.tn.subprocess, "run", self.run_tool(self.calls)))
        return path

    def test_hot_rows_are_independent_and_skip_full_reads(self):
        other = dict(base.SETS, sets=[1, 2])
        path = self.grid_file({"7": base.SETS, "8": other})
        with mock.patch.object(self.tn.json, "load", wraps=json.load) as load:
            for _ in range(3):
                row = self.tn.sets_of(7)
                self.assertEqual(row, base.SETS)
                row["sets"].clear()
                row["rolls"]["3"][1] = 99
                self.assertEqual(self.tn.sets_of(8), other)
            if os.name != "nt":  # there a fresh file's stat and fstat can differ, which only costs a read
                self.assertEqual(load.call_count, 2)
        self.assertEqual(self.calls, [])
        self.assertEqual(self.tn.sets_of(9), base.SETS)
        self.assertEqual(self.calls, ["9"])
        self.assertEqual(json.loads(path.read_text(encoding="utf-8")), {"7": base.SETS, "8": other, "9": base.SETS})

    def test_hot_rows_are_bounded_by_count_and_size(self):
        rows = {str(i): dict(base.SETS, grid=i) for i in range(4)}
        rows["3"]["extra"] = "x" * self.tn._MAX_ROW_BYTES
        self.grid_file(rows)
        with mock.patch.object(self.tn, "_HOT_ROWS", 2), mock.patch.object(self.tn.json, "load", wraps=json.load) as load:
            for i in (0, 1, 0, 2, 0, 1, 3, 3):
                self.assertEqual(self.tn.sets_of(i), rows[str(i)])
            if os.name != "nt":  # there a fresh file's stat and fstat can differ, which only costs a read
                self.assertEqual(load.call_count, 6)  # 0 stayed hot, 1 was evicted, 3 never fit
        self.assertEqual(self.calls, [])

    def test_replacement_during_read_cannot_label_an_old_row_as_new(self):
        path = self.grid_file({"7": base.SETS})
        other = dict(base.SETS, no_set=base.NO_SET + 1)
        replacement = path.with_suffix(".tmp")
        replacement.write_text(json.dumps({"7": other}), encoding="utf-8")
        stamp = path.stat().st_mtime_ns
        os.utime(replacement, ns=(stamp, stamp))
        self.assertEqual(path.stat().st_size, replacement.stat().st_size)
        load = json.load

        def replace_after_read(f):
            result = load(f)
            f.close()  # allow replacement on Windows too
            replacement.replace(path)
            return result

        with mock.patch.object(self.tn.json, "load", replace_after_read):
            self.assertEqual(self.tn.sets_of(7), base.SETS)
        self.assertEqual(self.tn.sets_of(7), other)
        self.assertEqual(self.calls, [])

    def test_in_place_edit_and_path_change_invalidate_hot_rows(self):
        path = self.grid_file({"7": base.SETS})
        self.assertEqual(self.tn.sets_of(7), base.SETS)
        stamp = path.stat().st_mtime_ns + 2_000_000_000
        other = dict(base.SETS, no_set=base.NO_SET + 1)
        path.write_text(json.dumps({"7": other}), encoding="utf-8")
        os.utime(path, ns=(stamp, stamp))
        self.assertEqual(self.tn.sets_of(7), other)
        self.grid_file({"7": base.SETS})
        self.assertEqual(self.tn.sets_of(7), base.SETS)

    def test_deletion_and_corruption_rebuild_even_after_a_hit(self):
        path = self.grid_file({"7": dict(base.SETS, sets=[])})
        self.assertEqual(self.tn.sets_of(7)["sets"], [])
        path.unlink()
        self.assertEqual(self.tn.sets_of(7), base.SETS)
        self.assertEqual(self.tn.sets_of(7), base.SETS)
        path.write_bytes(b'{"7":')
        self.assertEqual(self.tn.sets_of(7), base.SETS)
        self.assertEqual(self.calls, ["7", "7"])
        self.assertEqual(json.loads(path.read_text(encoding="utf-8")), {"7": base.SETS})

    def test_written_atomically_and_reused(self):
        with tempfile.TemporaryDirectory() as root:
            path = os.path.join(root, "grid-sets.json")
            calls = []
            with mock.patch.object(self.tn, "SETS_CACHE", path), mock.patch.object(self.tn.grids, "_env", lambda: {}), \
                    mock.patch.object(self.tn.subprocess, "run", self.run_tool(calls)), \
                    mock.patch.object(self.tn.os, "replace", wraps=os.replace) as rep:
                self.assertEqual(self.tn.sets_of(7), base.SETS)
                self.assertEqual(self.tn.sets_of(7), base.SETS)
            self.assertEqual(calls, ["7"])
            rep.assert_called_once()
            self.assertEqual(os.listdir(root), ["grid-sets.json"])
            with open(path, encoding="utf-8") as f:
                self.assertEqual(json.load(f), {"7": base.SETS})

    def test_a_failing_grid_tool_raises_with_its_error(self):
        failed = mock.Mock(stdout="", stderr="no package 0x0123", returncode=1)
        with tempfile.TemporaryDirectory() as root:
            path = os.path.join(root, "grid-sets.json")
            with mock.patch.object(self.tn, "SETS_CACHE", path), mock.patch.object(self.tn.grids, "_env", lambda: {}), \
                    mock.patch.object(self.tn.subprocess, "run", lambda *a, **kw: failed):
                with self.assertRaisesRegex(RuntimeError, "no package 0x0123"):
                    self.tn.sets_of(7)
            self.assertFalse(os.path.exists(path))

    def test_a_truncated_or_corrupt_file_is_rebuilt(self):
        for junk in (b'{"7": {"sets": [5, 5', b"", b"[1, 2]", b'{"7": 3}', b"\xff\xfe"):
            with tempfile.TemporaryDirectory() as root:
                path = os.path.join(root, "grid-sets.json")
                with open(path, "wb") as f:
                    f.write(junk)
                calls = []
                with mock.patch.object(self.tn, "SETS_CACHE", path), mock.patch.object(self.tn.grids, "_env", lambda: {}), \
                        mock.patch.object(self.tn.subprocess, "run", self.run_tool(calls)):
                    self.assertEqual(self.tn.sets_of(7), base.SETS, junk)
                self.assertEqual(calls, ["7"])
                with open(path, encoding="utf-8") as f:
                    self.assertEqual(json.load(f), {"7": base.SETS})

    def test_a_failed_write_leaves_no_partial_file(self):
        with tempfile.TemporaryDirectory() as root:
            path = os.path.join(root, "grid-sets.json")
            calls = []
            with mock.patch.object(self.tn, "SETS_CACHE", path), mock.patch.object(self.tn.grids, "_env", lambda: {}), \
                    mock.patch.object(self.tn.subprocess, "run", self.run_tool(calls)), \
                    mock.patch.object(self.tn.os, "replace", side_effect=PermissionError("busy")):
                self.assertEqual(self.tn.sets_of(7), base.SETS)
                self.assertEqual(self.tn.sets_of(7), base.SETS)
            self.assertEqual(calls, ["7", "7"])
            self.assertEqual(os.listdir(root), [])


if __name__ == "__main__":
    unittest.main()
