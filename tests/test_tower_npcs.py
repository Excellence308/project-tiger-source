# SPDX-License-Identifier: GPL-2.0-or-later
# Synthetic inputs only: the record values, groups and bundle tags below are made up for the tests,
# not game values.
import importlib.util
import tempfile
import unittest
from pathlib import Path

TOOL = Path(__file__).parents[1] / 'tools/ps4_setup/d1-tower-npcs.py'
SPEC = importlib.util.spec_from_file_location('tower_npcs', TOOL)
M = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(M)

TAIL = '0x808022A5 ffff00aa'
HAND = f'''# header
0x8d3f1166 0x1 0 1 1 {TAIL}
0x8d3f1166 0x1 1 1 1 {TAIL}
0x8d3f1166 0x6 0 1 0
'''
TABLE = '''# GENERATED
bundle_tag\tgroup\tlookup_bubble\tclients
0x80c7a31a\t0x8CC31436\t5\t1:0:10 1:1:10 12:0:11
0x80c7a2ee\t0x19d43443\t6\t1:0:10
0x11111111\t0x22222222\t7\t1:0:10
'''
WT = '''# city_tower_default1 in a comment stays
0    city_tower_default1   0x40aebf90  sensor-clients-city_tower_default1-squads.txt  0
1    city_tower_default1   0x40aebf90  sensor-clients-city_tower_default1-squads.txt  0
165  other_world           0x40aebf90  other.txt  25
'''
ACTIVITIES = '''# GENERATED
index\tworld\tstart_region
0\tcity_tower_default1\t77
1\tcity_tower_default1\t77
2\tother_world\t5
'''


class TowerNpcs(unittest.TestCase):
    def test_build(self):
        lines, added, squads = M.build(HAND.split('\n')[:-1], TABLE.split('\n')[:-1])
        self.assertEqual((added, squads), (4, 3))
        self.assertIn(f'0x8cc31436 0x1 0 1 0 {TAIL}', lines)
        self.assertIn('0x8cc31436 0xc 0 1 1', lines)
        self.assertNotIn('0x22222222', ' '.join(lines))
        self.assertEqual(sum('DIAGNOSTIC STAND-IN' in l for l in lines), 2)

    def test_existing_not_duplicated(self):
        hand = HAND.split('\n')[:-1] + ['0x8cc31436 0x1 0 1 0']
        _, added, _ = M.build(hand, TABLE.split('\n')[:-1], ['0x80c7a31a'])
        self.assertEqual(added, 2)

    def test_no_tail(self):
        with self.assertRaises(ValueError):
            M.build(['0x8d3f1166 0x6 0 1 0'], [])

    def test_bad_record(self):
        with self.assertRaises(ValueError):
            M.build(HAND.split('\n')[:-1], ['0x80c7a31a\t0x1\t5\t1:0:1'])

    def test_cli(self):
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            fx = d / 'fx'
            (fx / 'mission').mkdir(parents=True)
            (fx / 'worlds').mkdir()
            (fx / M.HAND).write_text(HAND, newline='')
            (fx / M.TABLE).write_text(TABLE, newline='')
            (fx / M.WORLD_TABLE).write_text(WT, newline='')
            (fx / M.ORBIT_TABLE).write_text(WT + '# the orbit one\n', newline='')
            (fx / M.ACTIVITIES).write_text(ACTIVITIES, newline='')
            out = d / 'o' / 'all.txt'
            wt = d / 'o' / 'wt.txt'
            orbit = d / 'o' / 'orbit.txt'
            self.assertEqual(M.main(['--fixtures', str(fx), '--out', str(out), '--world-table', str(wt), '--orbit-table', str(orbit)]), 0)
            self.assertTrue(out.read_text().startswith(HAND))
            want = WT.replace('sensor-clients-city_tower_default1-squads.txt  0', 'all.txt  77')
            self.assertEqual(wt.read_text(), want)
            self.assertEqual(orbit.read_text(), want + '# the orbit one\n')

    def test_a_changed_table_or_no_single_start_is_an_error(self):
        with self.assertRaises(ValueError):
            M.retarget_world_table(WT.replace('1    city', '1    town'), 'all.txt', '77')
        with self.assertRaises(ValueError):
            M.tower_start(ACTIVITIES.replace('1\tcity_tower_default1\t77', '1\tcity_tower_default1\t78').splitlines())

    def test_the_repos_tables_start_on_the_plaza(self):
        fx = TOOL.parents[2] / 'ps4/fixtures/56578'
        start = M.tower_start(M.read_lines(fx / M.ACTIVITIES))
        # the plaza's bundle, whose characters the new list adds, is in the area the start slice set belongs to
        bubble = next(r.split('\t')[2] for r in M.read_lines(fx / M.TABLE) if r.startswith(M.DEFAULT_BUNDLES[0]))
        self.assertEqual(int(start) // 8, int(bubble))
        for table in (M.WORLD_TABLE, M.ORBIT_TABLE):
            text = M.retarget_world_table((fx / table).read_text(encoding='utf-8'), 'all.txt', start)
            self.assertEqual(text.count(f'  all.txt  {start}\n'), 2)


if __name__ == '__main__':
    unittest.main()
