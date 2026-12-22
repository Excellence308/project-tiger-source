# SPDX-License-Identifier: GPL-2.0-or-later
"""The crucible bots' PvE helpers (offline): which kind of activity a world is, and which recorded walk is a route.
Synthetic names and recordings only. No game, no emulator."""
import importlib.util
import sys
import tempfile
import unittest
from pathlib import Path

BODYLAB = Path(__file__).parents[1] / 'lab/crucible-bots/bodylab'
sys.path.insert(0, str(BODYLAB))


def load(name):
    spec = importlib.util.spec_from_file_location(f'cb_{name}', BODYLAB / f'{name}.py')
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


class KindTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.s = load('session')

    def test_activity_types(self):
        k = self.s.kind_of_type
        self.assertEqual(k('ACTIVITY_TYPE_STRIKE'), 'strike')
        self.assertEqual(k('ACTIVITY_TYPE_RAID'), 'raid')
        self.assertEqual(k('ACTIVITY_TYPE_ARENA'), 'arena')
        self.assertEqual(k('ACTIVITY_TYPE_PVP_MAYHEM_CLASH'), 'crucible')
        self.assertEqual(k('ACTIVITY_TYPE_SPARROW_RACING'), 'racing')
        self.assertIsNone(k('ACTIVITY_TYPE_SOCIAL'))
        self.assertIsNone(k(None))

    def test_unnamed_worlds_go_by_their_name(self):
        self.s.world_table = lambda: []
        self.s.launcher_rows = lambda: {}
        self.s.crucible_mode = lambda h: None
        self.assertEqual(self.s.kind_of('pvp_somewhere'), 'crucible')
        self.assertEqual(self.s.kind_of('made_up_portal_9'), 'strike')
        self.assertEqual(self.s.kind_of('made_up_raid_9'), 'raid')
        self.assertEqual(self.s.kind_of('arena_made_up'), 'arena')
        self.assertEqual(self.s.kind_of('mission_made_up'), 'story')
        self.assertIsNone(self.s.kind_of(''))


class WatcherTests(unittest.TestCase):
    def test_a_newer_watcher_makes_an_older_one_quit(self):
        m = load('matchbots')
        with tempfile.TemporaryDirectory() as d:
            m.WATCHER_FILE = str(Path(d) / 'matchbots.pid')
            self.assertTrue(m.newest_watcher(), 'no file yet: nobody else is known')
            self.assertTrue(m.newest_watcher(claim=True))
            self.assertTrue(m.newest_watcher())
            Path(m.WATCHER_FILE).write_text('1', encoding='utf-8')
            self.assertFalse(m.newest_watcher(), 'another process id is the newest')


class WalkTests(unittest.TestCase):
    def test_longest_unbroken_stretch_per_world(self):
        r = load('routes')
        with tempfile.TemporaryDirectory() as d:
            p = Path(d, 'track.csv')
            rows = ['t,world,x,y,z']
            rows += [f'{t},w1,{10 + t * 2},5,0' for t in range(0, 10)]       # 18 m along
            rows += ['10,w1,0,0,0']                                         # no body: the stretch ends
            rows += [f'{t},w1,{100 + (t - 11) * 3},5,0' for t in range(11, 21)]   # 27 m along
            rows += [f'{t},w2,{50 + (t - 21)},9,0' for t in range(21, 24)]   # another world
            p.write_text('\n'.join(rows) + '\n', encoding='utf-8')
            walks = r._walks(str(p))
        self.assertEqual(walks['w1'][:2], [11.0, 20.0])
        self.assertAlmostEqual(walks['w1'][2], 27.0)
        self.assertAlmostEqual(walks['w2'][2], 2.0)

    def test_unreadable_recording_has_no_walks(self):
        self.assertEqual(load('routes')._walks('no-such-track.csv'), {})


if __name__ == '__main__':
    unittest.main()
