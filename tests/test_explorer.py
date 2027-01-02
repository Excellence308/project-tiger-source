# SPDX-License-Identifier: GPL-2.0-or-later
"""The Destiny explorer (lab/explorer), offline: its atlas against the project's own world tables, its folders, what it needs of a release. No game, no emulator."""
import importlib
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
CODE = ROOT / 'lab' / 'explorer' / 'explorer'
NAMES = ('client', 'overlay', 'packages', 'release', 'worlds', 'linux', 'overlay_x11', 'explore')


def load():
    """The explorer's modules, without leaving their short names behind for other tests."""
    before = {n: sys.modules.pop(n, None) for n in NAMES}
    path, bytecode = list(sys.path), sys.dont_write_bytecode
    try:
        sys.path.insert(0, str(CODE))
        return importlib.import_module('explore'), importlib.import_module('release')
    finally:
        sys.path[:], sys.dont_write_bytecode = path, bytecode
        for n, m in before.items():
            sys.modules.pop(n, None)
            if m:
                sys.modules[n] = m


@unittest.skipIf(sys.platform == 'darwin', 'the explorer has no macOS part yet')
class Offline(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.explore, cls.release = load()

    def places(self, folder, spots=None):
        env = {'D1_EXPLORER_SPOTS': os.path.join(folder, 'spots.json')}
        if spots is not None:
            Path(env['D1_EXPLORER_SPOTS']).write_text(json.dumps(spots))
        with mock.patch.dict(os.environ, env):
            atlas = self.explore.load_atlas()
        w = self.explore.worlds.Worlds(str(ROOT / 'ps4' / 'fixtures' / '56578' / 'worlds'))
        return atlas, {p.number: p for p in self.explore.places(atlas, w, [c['id'] for c in atlas['changes']])}

    def test_the_atlas_holds_no_positions(self):
        atlas = json.loads((CODE / 'atlas.json').read_text())
        for v in atlas['maps'].values():
            for z in v['zones']:
                self.assertEqual(set(z), {'i', 'name', 'points'})

    def test_places_come_from_the_projects_tables(self):
        with tempfile.TemporaryDirectory() as t:
            atlas, without = self.places(t)
            self.assertGreater(len(without), 100)
            self.assertTrue(all(p.zone['points'] for p in without.values()))
            self.assertNotIn(1, without)
            first = atlas['cut'][0]
            _, having = self.places(t, {first['map']: {str(first['zone']): {'spots': [[1, 2, 3, 0]]}}})
            self.assertIn(1, having)
            self.assertEqual(having[1].spots, [[1, 2, 3, 0]])
            self.assertEqual({n: p.title for n, p in having.items() if n in without}, {n: p.title for n, p in without.items()})

    @unittest.skipIf(os.name == 'nt', 'makes links')
    def test_the_data_folder_follows_the_table(self):
        lines = (ROOT / 'tests' / 'folder_states.txt').read_text().splitlines()
        for old, new, used in (x.split() for x in lines if x.strip() and not x.startswith('#')):
            with self.subTest(old=old, new=new), tempfile.TemporaryDirectory() as t:
                base = Path(t) / 'base'
                base.mkdir()
                (Path(t) / 'elsewhere').mkdir()
                for name, state in (('d1reimagined', old), ('ProjectTiger', new)):
                    p = base / name
                    if state == 'folder':
                        p.mkdir()
                    elif state == 'file':
                        p.write_text('')
                    elif state != 'absent':
                        p.symlink_to({'live': Path(t) / 'elsewhere', 'dead': Path(t) / 'gone', 'ours': base / 'ProjectTiger'}[state])
                self.assertEqual(Path(self.release.user_folder(str(base))).name, {'old': 'd1reimagined', 'new': 'ProjectTiger'}[used])

    def test_the_repository_is_what_it_expects_of_a_release(self):
        r = self.release.Release(str(ROOT))
        self.assertTrue(os.path.isfile(r.client_patch()))
        self.assertTrue(os.path.isfile(r.client_patch(fps60=True)))


if __name__ == '__main__':
    unittest.main()
