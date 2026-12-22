# SPDX-License-Identifier: GPL-2.0-or-later
"""The lab bots' places to hold (lab/crucible-bots/bodylab/holds.py), on a made-up world. No game, no emulator."""
import importlib.util
import json
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LAB = ROOT / 'lab/crucible-bots'


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


H = load('crucible_bots_holds', LAB / 'bodylab/holds.py')
OBJECTS = load('mission_objects_for_holds', ROOT / 'tools/ps4_setup/d1-mission-objects.py')
SPEC = {'holds': {'w': [{'names': ['a', 'b'], 'volume': '{p}._volume', 'while': '{p}.o', 'until': 'gate', 'want': 2}]}}


class HoldsTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.dir = Path(tmp.name)
        (self.dir / 'mod.json').write_text(json.dumps(SPEC), encoding='utf-8')
        # the table exactly as d1-mission-objects.py writes it
        rows = [{'typeId': 58, 'name': 'a._volume'}, {'typeId': 58, 'name': 'b._volume'}, {'typeId': 4, 'name': 'a.o'}]
        keys = {(7, 58, 0): {'box': ([1.0, 2.0, 3.0], [4.0, 4.0, 6.0])}, (7, 58, 1): {'box': ([50.0, 0.0, 0.0], [1.0, 1.0, 1.0])}}
        tsv, _ = OBJECTS.make_tables({7: (0, rows)}, keys)
        (self.dir / 'tables').mkdir()
        (self.dir / 'tables/w__0x00000007.tsv').write_text(tsv[7], encoding='utf-8')
        self.log, self.out, self.said, self.t = self.dir / 'host.log', self.dir / 'content/generated/holds.json', [], 0.0
        self.log.write_text('', encoding='utf-8')
        self.holds = H.Holds('w', self.said.append, str(self.out), mod=str(self.dir), folder=str(self.dir), log=str(self.log))

    def after(self, *lines, end='\n'):
        with open(self.log, 'a', encoding='utf-8') as f:
            f.write('\n'.join(lines) + end)
        self.t += 0.5
        self.holds.tick(self.t)
        return [h['name'] for h in json.loads(self.out.read_text(encoding='utf-8'))['holds']]

    def trace(self, row, what):
        return f'INFO sidecar: script-host: trace: {row} t4#3 object {what} gen 1'

    def test_a_place_is_held_while_its_object_is_there_and_until_the_gate(self):
        self.assertEqual(self.after('INFO something else'), [])
        self.assertEqual(self.after(self.trace('a.o', 'present'), self.trace('b.o', 'present')), ['a._volume', 'b._volume'])
        self.assertEqual(self.after(self.trace('b.o', 'absent')), ['a._volume'])
        self.assertEqual(self.after(self.trace('gate', 'present')), [])
        self.assertEqual(self.after(self.trace('gate', 'absent')), ['a._volume'])
        self.assertEqual(self.after('INFO script bridge: w scripts loaded (0 compile errors)'), [])

    def test_the_box_and_the_number_of_bots(self):
        self.after(self.trace('a.o', 'present'))
        got = json.loads(self.out.read_text(encoding='utf-8'))
        self.assertEqual(got['world'], 'w')
        self.assertEqual(got['holds'][0]['box'], [[-3.0, -2.0, -3.0], [5.0, 6.0, 9.0]])
        self.assertEqual(got['holds'][0]['want'], 2)

    def test_a_line_still_being_written_is_read_once_it_is_whole(self):
        half = self.trace('a.o', 'present')
        self.assertEqual(self.after(half[:-20], end=''), [])
        self.assertEqual(self.after(half[-20:]), ['a._volume'])

    def test_without_boxes_nothing_is_held_and_it_says_what_to_run(self):
        out = self.dir / 'none.json'
        holds = H.Holds('w', self.said.append, str(out), mod=str(self.dir), folder=str(self.dir / 'empty'), log=str(self.log))
        holds.tick(1.0)
        self.assertFalse(out.exists())
        self.assertIn('d1-mission-objects.py w', self.said[-1])

    def test_a_world_nobody_named_has_no_places(self):
        self.assertEqual(H.specs('another', str(self.dir)), [])
        self.assertEqual(len(H.specs('venus_raid_1')), 3)


if __name__ == '__main__':
    unittest.main()
