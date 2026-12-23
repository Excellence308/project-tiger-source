# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic storage tests only: no codec, game input, or server is used."""
import importlib.util
import os
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

TOOL = Path(__file__).resolve().parents[1] / 'tools/ps4_setup/d1-mission-gear.py'
spec = importlib.util.spec_from_file_location('mission_gear_storage', TOOL)
gear = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gear)


class MissionGearStorage(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.out = Path(directory.name) / 'characters'
        self.names = [gear.GRANT, *(Path(d) / 'element.bin' for d in gear.GEAR_DIRS)]
        for name in self.names:
            self.write(self.out / name, b'old')
        self.note = self.out / gear.GEAR_DIRS[0] / 'notes.txt'
        self.write(self.note, b'keep')

    @staticmethod
    def write(path, content):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(content)

    def simulate(self, fx, stage):
        self.assertNotEqual(stage, self.out)
        for name in self.names:
            self.write(stage / name, b'new')
        return {'example': (1, 2)}

    def test_generation_failure_preserves_all_existing_files(self):
        def fail(fx, stage):
            self.write(stage / self.names[0], b'partial')
            raise ValueError('synthetic failure')
        with patch.object(gear, 'generate', side_effect=fail), self.assertRaises(ValueError):
            gear.build(None, self.out)
        self.assertEqual([p.read_bytes() for p in map(self.out.joinpath, self.names)], [b'old'] * 3)
        self.assertEqual(self.note.read_bytes(), b'keep')
        self.assertFalse(list(self.out.glob('.mission-gear*')))

    def test_validation_rejects_stale_bin_without_deleting_it(self):
        stale = self.out / gear.GEAR_DIRS[1] / 'unknown.bin'
        self.write(stale, b'keep')
        with patch.object(gear, 'generate', side_effect=self.simulate):
            for check in (True, False):
                with self.subTest(check=check), self.assertRaisesRegex(ValueError, 'unexpected'):
                    gear.build(None, self.out, check=check)
        self.assertEqual(stale.read_bytes(), b'keep')
        self.assertEqual((self.out / self.names[0]).read_bytes(), b'old')

    def test_success_and_check_preserve_unrelated_files(self):
        with patch.object(gear, 'generate', side_effect=self.simulate):
            self.assertEqual(gear.build(None, self.out), {'example': (1, 2)})
            gear.build(None, self.out, check=True)
        self.assertEqual([p.read_bytes() for p in map(self.out.joinpath, self.names)], [b'new'] * 3)
        self.assertEqual(self.note.read_bytes(), b'keep')

    def test_incomplete_generation_leaves_absent_destination_absent(self):
        target = self.out.parent / 'absent' / 'characters'
        def partial(fx, stage):
            self.write(stage / gear.GRANT, b'partial')
        with patch.object(gear, 'generate', side_effect=partial), self.assertRaisesRegex(ValueError, 'incomplete'):
            gear.build(None, target)
        self.assertFalse(target.parent.exists())

    def test_linked_output_root(self):
        alias = self.out.parent / 'alias'
        if os.name == 'nt':
            made = subprocess.run(['powershell.exe', '-NoProfile', '-NonInteractive', '-Command',
                                   'New-Item -ItemType Junction -Path $env:GEAR_ALIAS -Target $env:GEAR_TARGET '
                                   '-ErrorAction Stop | Out-Null'],
                                  env={**os.environ, 'GEAR_ALIAS': str(alias), 'GEAR_TARGET': str(self.out)},
                                  capture_output=True)
            if made.returncode:
                self.skipTest('directory junctions unavailable')
            self.addCleanup(alias.rmdir)
        else:
            try:
                alias.symlink_to(self.out, target_is_directory=True)
            except OSError:
                self.skipTest('directory links unavailable')
            self.addCleanup(alias.unlink)
        with patch.object(gear, 'generate', side_effect=self.simulate):
            gear.build(None, alias)
            gear.build(None, alias, check=True)
        self.assertEqual((self.out / gear.GRANT).read_bytes(), b'new')
        self.assertEqual(self.note.read_bytes(), b'keep')
