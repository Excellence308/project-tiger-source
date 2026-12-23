# SPDX-License-Identifier: GPL-2.0-or-later
"""The bots' raid sense (lab/crucible-bots/bodylab/raid.py) and the raid's way in (lab/crucible-bots/raid), offline: made-up places and
states, no game, no emulator, no private input. The two tests of the .mjs files need node and skip without it."""
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import types
import unittest
from unittest import mock

REPO = Path(__file__).resolve().parents[1]
BOTS = REPO / 'lab' / 'crucible-bots'
sys.path.insert(0, str(BOTS / 'bodylab'))
import raid  # noqa: E402

NODE = shutil.which('node')
SCRIPT = REPO / 'ps4' / 'scripts' / '56578' / 'venus_raid_1' / 'es' / 'venus_raid_1' / 'venus_raid_1.es'


def make(state, objects):
    brain = types.SimpleNamespace(NAV=None, ENEMIES={}, YOU_DOWN={}, YOUR_STEPS=[], HOLD_JOB={}, HOLD_WAIT={}, HOLD_BOXES={}, POSES={}, INVULN=set())
    return raid.Raid(brain, lambda text: None, 'venus_raid_1', state=lambda: state, places={'objects': objects, 'volumes': {}}, names={})


def bots(n):
    return [types.SimpleNamespace(i=i, los_seen={}, revive_job=lambda: None) for i in range(1, n + 1)]


class RaidSense(unittest.TestCase):
    def test_it_knows_the_phases_of_the_raids_own_script(self):
        phases = re.findall(r'^@phase\("(\w+)"', SCRIPT.read_text(encoding='utf-8'), re.M)
        self.assertEqual(len(phases), 10)
        self.assertEqual(set(raid.PARTS), set(phases))

    def test_the_confluxes_every_bot_guards_a_lit_one(self):
        at = {s: [x, 0.0, 0.0] for s, x in (('center', 0.0), ('left', 60.0), ('right', -60.0))}
        state = {'phase': 'bridge_phase01', 'wipes': 0, 'objects': {raid.CONFLUX % s: {'inc': 1, 'dev': 0.1} for s in ('left', 'right')}}
        r = make(state, {raid.CONFLUX % s: p for s, p in at.items()})
        poses = {i: (5.0 * i, 10.0, 0.0) for i in range(0, 6)}
        r.tick(bots(5), poses, 100.0)
        self.assertTrue(r.on)
        self.assertEqual(sorted(r.orders), [1, 2, 3, 4, 5])
        near = [min(('left', 'right'), key=lambda s: raid.d2(o['at'], at[s])) for o in r.orders.values()]
        self.assertEqual(set(near), {'left', 'right'}, 'both are guarded')
        for o in r.orders.values():
            self.assertLess(min(raid.d2(o['at'], at[s]) for s in ('left', 'right')), 15.0, 'beside a lit one, not the dark one')

    def test_the_labyrinth_is_the_players_alone(self):
        r = make({'phase': 'pit_phase00', 'wipes': 0}, {})
        start = {i: (0.0, float(i), 0.0) for i in range(0, 4)}
        r.tick(bots(3), start, 100.0)
        r.tick(bots(3), {**start, 0: (40.0, 0.0, 0.0)}, 101.0)
        for i, o in r.orders.items():
            self.assertEqual(o['job'], 'still')
            self.assertTrue(o['quiet'], 'no shot')
            self.assertLess(raid.d2(o['at'], (0.0, 0.0)), 5.0, 'where the player came in')

    def test_a_raid_it_does_not_know_gives_no_orders(self):
        r = make({'phase': 'some_other_phase', 'wipes': 0}, {})
        r.tick(bots(2), {0: (0.0, 0.0, 0.0), 1: (1.0, 0.0, 0.0), 2: (2.0, 0.0, 0.0)}, 100.0)
        self.assertFalse(r.on)
        self.assertEqual(r.orders, {})


class WithoutTheWayIn(unittest.TestCase):
    """raid.py gives nobody a job before its sidecar has said what stands where, or without your places: the plates are holds.py's then."""

    def setUp(self):
        try:
            import brain  # actions.py loads ctypes.wintypes at import time
        except (ImportError, ValueError, OSError) as exc:
            self.skipTest(f'brain.py does not import here: {exc}')
        self.brain, folder, self.ticks = brain, tempfile.TemporaryDirectory(), []
        self.addCleanup(folder.cleanup)
        out = Path(folder.name) / 'holds.json'

        def tick(now):
            self.ticks.append(now)
            out.write_text(json.dumps({'holds': [{'name': 'a plate', 'world': 'venus_raid_1', 'box': [[0, 0, 0], [2, 2, 2]], 'want': 2}]}), encoding='utf-8')
        for name, value in (('MAP_KEY', 'venus_raid_1'), ('_gen_path', lambda f: str(out)), ('_HD', {'t': 0.0, 'holds': types.SimpleNamespace(tick=tick)})):
            p = mock.patch.object(brain, name, value)
            p.start()
            self.addCleanup(p.stop)

    def who_holds(self, state, volumes, phase='landing_phase01'):
        r = make({'phase': phase, 'wipes': 0} if state else {}, {})
        r.vol = volumes
        r.tick(bots(4), {i: (float(i), 0.0, 0.0) for i in range(5)}, 100.0)
        with mock.patch.object(self.brain, 'RAID', r):
            return [h['name'] for h in self.brain.holds_now(lambda text: None, 100.0)]

    def test_the_plates_are_held_as_before(self):
        plates = {raid.PLATE_BOX % side: [[k * 50.0, 0.0, 0.0], [k * 50.0 + 4.0, 4.0, 4.0]] for k, side in enumerate(raid.PLATES)}
        for state, volumes in ((False, plates), (True, {}), (False, {})):
            with self.subTest(sidecar=state, places=bool(volumes)):
                self.assertEqual(self.who_holds(state, volumes), ['a plate'])
        self.assertEqual(len(self.ticks), 3)
        self.assertNotIn('a plate', self.who_holds(True, plates), 'with both, raid.py says who stands where')
        self.assertEqual(len(self.ticks), 3, 'and holds.py rests')

    def test_a_damage_team_is_the_raids_unless_you_say_so(self):
        for setting, in_raid, on in (('', False, False), ('', True, True), ('1', False, True), ('0', True, False)):
            with self.subTest(setting=setting, in_raid=in_raid), mock.patch.object(self.brain, 'DAMAGE_TEAMS', setting), \
                    mock.patch.object(self.brain, 'RAID', object() if in_raid else None):
                self.assertEqual(self.brain.damage_teams(), on)


@unittest.skipUnless(NODE, 'node is not installed')
class RaidWayIn(unittest.TestCase):
    def run_node(self, code):
        out = subprocess.run([NODE, '--input-type=module', '-e', code], capture_output=True, text=True, timeout=60, cwd=BOTS / 'raid')
        self.assertEqual(out.returncode, 0, out.stderr)
        return json.loads(out.stdout)

    def test_when_the_party_is_dead(self):
        got = self.run_node('''
            const { partyDead } = await import("./sidecar.mjs");
            const p = (o) => partyDead({ poses: { 1: [0, 0, 0] }, you: null, down: 0, ...o });
            console.log(JSON.stringify([partyDead(undefined) ?? null, p({ you: [0, 0, 0] }), p({ down: 5 }), p({ down: 31 }), p({ down: 31, help: true }),
                p({ down: 5, poses: {} }), p({ down: 40, away: true })]));''')
        self.assertEqual(got, [None, False, False, True, False, True, False])

    def test_a_monitor_counts_everybody_in_its_volume(self):
        got = self.run_node('''
            import { mkdtempSync, writeFileSync } from "node:fs"; import { tmpdir } from "node:os"; import { join } from "node:path";
            const { makePeople } = await import("./raid_people.mjs");
            const dir = mkdtempSync(join(tmpdir(), "raid-")), f = join(dir, "w.json"), g = join(dir, "p.json");
            writeFileSync(f, JSON.stringify({ bundles: [{ bundle: 7, rows: [{ typeId: 28, typeIndex: 3, name: "pm_here" }] }] }));
            writeFileSync(g, JSON.stringify({ volumes: { tv_here: [[0, 0, 0], [10, 10, 5]] } }));
            const people = makePeople(); people.load("w", f, g);
            const poses = { world: "w", you: [1, 1, 1], poses: { 1: [2, 2, 1], 2: [50, 50, 1] } };
            console.log(JSON.stringify([people.report({ bundle: 7, type_index: 3, count: 1 }, poses), people.report({ bundle: 7, type_index: 3, count: 3 }, poses),
                people.report({ bundle: 7, type_index: 3, count: 1 }, undefined), people.report({ bundle: 8, type_index: 3, count: 4 }, poses)]));''')
        self.assertEqual(got, [2, 3, 1, 4])


if __name__ == '__main__':
    unittest.main()
