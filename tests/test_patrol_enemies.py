# SPDX-License-Identifier: GPL-2.0-or-later
"""Patrol enemies without BullShcript: lab/script-runner exports a world's content (tools/worldexport.py) and runs the
project's ambient scripts on it. The content here is made up (the shapes the export tools read, with the row names of
the project's own scripts), so this says the pieces fit together, not that anything works in game."""
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

REPO = Path(__file__).resolve().parents[1]
RUNNER = REPO / 'lab' / 'script-runner'
FIXTURES = REPO / 'ps4' / 'fixtures' / '56578'
sys.path.insert(0, str(RUNNER))
from d1script.natives import Loot, Object, PlayerMonitor, PlayerTrigger, Squad  # noqa: E402
from d1script.runtime import Runtime, fnv1  # noqa: E402

WORLD, AREA = 'ambient_cosmo', 0xA2F66E1A      # the Cosmodrome; region 48's bundle: 9 groups, 12 squads
PATROL, PATROL_AREA = 'patrol_deltas_com01', 0x639C0B08      # the Cosmodrome patrol's own host; region 56's three terminals
HUNT_AREA = 0xC7F6C067     # its slice set 104, a private area: a Taken hunt
VIP_AREA = 0x0F3B7BFF      # its slice set 64, a private area: two targets of VIP missions
WORLDS = {WORLD: 0x80F00000, 'ambient_hiveship': 0x81F00000, PATROL: 0x80E00000}     # the Dreadnaught's tags start with 0x81
EXPORTED = ('json', 'squads.json', 'orders.json', 'ids.json', 'navs.json', 'places.json')      # a world's files
ISHTAR_COMMONS = 0x8CC31436     # Venus, region 120: in neither order table
ORACLE = '''import json, os, sys
here = os.path.dirname(os.path.abspath(__file__))
for line in sys.stdin:
    a = json.loads(line)['args']
    tag, size = int(a[a.index('--tag') + 1], 16), int(a[a.index('--size') + 1]) if '--size' in a else None
    with open(os.path.join(here, 'asked'), 'a') as f:
        print(f'{tag:08x}', file=f)
    if os.path.exists(os.path.join(here, 'ends-at')) and f'{tag:08x}'.startswith(open(os.path.join(here, 'ends-at')).read()):
        break
    src = os.path.join(here, 'tags', f'{tag:08x}')
    if os.path.exists(src) and any(os.path.exists(os.path.join(d, 'w_base_0.pkg')) for d in os.environ['D1_PKGDIR'].split(os.pathsep)):
        data = open(src, 'rb').read()
        if size in (None, len(data)):
            print(json.dumps({'size': len(data), 'head': data.hex()}))
    print('\\x01D1-ORACLE-END', flush=True)
'''


def rows_tsv(path):
    lines = [l.rstrip('\n').split('\t') for l in path.read_text(encoding='utf-8').splitlines() if not l.startswith('#')]
    return [dict(zip(lines[0], l)) for l in lines[1:]]


def use_of(bundle, index):
    """A made-up identifier for the object at row `index` of `bundle`, as its content has one."""
    return (bundle * 31 + index) & 0xFFFFFFFF


def make_tags(world, free):
    """Tags of `world`, new ones from `free` on, in the shapes the export tools read: every row its scripts name, at an
    index the world tables give that kind."""
    names = Runtime()
    names.load([str(REPO / 'ps4' / 'scripts' / '56578' / world)], world, None)
    names.start()
    want = {}
    for (bundle, name), row in names.by_name.items():
        kind = 1 if isinstance(row, Squad) else 4 if isinstance(row, Object) else 28 if isinstance(row, PlayerMonitor) else 35 if isinstance(row, Loot) else 29 if isinstance(row, PlayerTrigger) else 3 if name.endswith('_objective') or '.obj_' in name else 99
        want.setdefault(bundle, {}).setdefault(kind, []).append(name)
    listed = {}
    for r in rows_tsv(FIXTURES / 'worlds' / 'bundles.tsv'):
        listed.setdefault(int(r['bundle_tag'], 16), (int(r['group'], 16), {}))[1].update(
            {int(c.split(':')[1]): int(c.split(':')[0]) for c in r['clients'].split() if ':' in c})
    whole = {}      # a bundle's rows are the same in all its tags, also in one that has no objects
    for bundle, kinds in listed.values():
        whole.setdefault(bundle, {}).update(kinds)
    tags = {}

    def tag(data):
        at = free + len(tags)
        tags[at] = bytes(data)
        return at

    def wrapper(cls, target):
        w = bytearray(88)
        struct.pack_into('<I', w, 0x0C, target)
        struct.pack_into('<I', w, 0x20, cls)
        return tag(w)

    for r in rows_tsv(FIXTURES / 'worlds' / 'slice-sets.tsv'):
        if r['world'] != world:
            continue
        for t in {int(t, 16) for col in ('global', 'authoritative', 'private') for t in r[col].split(',') if t not in ('-', '')}:
            bundle, here = listed.get(t, (t, {}))
            kinds = whole.get(bundle, {})
            left = {k: list(v) for k, v in want.get(bundle, {}).items()}
            table = []
            for i in range(max(kinds, default=-1) + 1):
                k = kinds.get(i, 98)
                table.append((k, left[k].pop(0) if left.get(k) else f'row_{i}'))
            table += [(k, n) for k, ns in left.items() for n in ns]
            refs = []
            for i, (k, n) in enumerate(table):
                if k == 4 and n.endswith(('._terminal', '._placement._object', '_countdown_ghost', '.rune_object')) and here.get(i) == 4:       # an outline of the bundle has none
                    d = bytearray(0x470)
                    struct.pack_into('<IBxhxxxxxxxxI', d, 0x458, bundle, 4, i, use_of(bundle, i))
                    refs.append(wrapper(0x8080092E, tag(d)))
                elif k == 35:
                    d = bytearray(0x340)
                    struct.pack_into('<IBxh', d, 0x300, bundle, 35, i)
                    struct.pack_into('<I', d, 0x33C, use_of(bundle, i))
                    refs.append(wrapper(0x808026C1, tag(d)))
                elif k == 1:
                    roster = bytearray(0x28)
                    struct.pack_into('<Q', roster, 0x20, 2)
                    host = bytearray(0x550)
                    struct.pack_into('<I', host, 0x10, 0x811C9DC5)     # the empty name's hash, which looks like a tag
                    struct.pack_into('<I', host, 0x540, tag(roster))
                    refs.append(wrapper(0x808007BC, tag(host)))
                elif k == 3:
                    tasks = struct.pack('<QII', 20, 0x8080050B, 0) + b''.join(struct.pack('<3II24x', 0, 0, 0, n + 1) for n in range(20))
                    refs.append(wrapper(0x80800560, tag(tasks + struct.pack('<QII', 21, 0x80800070, 0) + struct.pack('<21I', *range(21)))))
            head = struct.pack('<8xII8xQQ', 0, bundle, len(table), 0x10 * (len(refs) // 4 + 1))
            head += struct.pack(f'<{len(refs)}I', *refs).ljust(0x10 * (len(refs) // 4 + 1), b'\0')
            first = 0x20 + 0x10 * (len(refs) // 4 + 1) + 0x10
            body, text = b'', b''
            for i, (k, n) in enumerate(table):
                at = first + 0x10 * i
                body += struct.pack('<Qq', k, first + 0x10 * len(table) + len(text) - (at + 8))
                text += n.encode() + b'\0'
            data = bytearray(head.ljust(first, b'\0'))
            struct.pack_into('<I', data, first - 8, 0x808007D3)
            tags[t] = bytes(data) + body + text
    return tags


def make_content(folder):
    (folder / 'tags').mkdir()
    for world, free in WORLDS.items():
        for t, d in make_tags(world, free).items():
            (folder / 'tags' / f'{t:08x}').write_bytes(d)
    (folder / 'oracle').write_text(f'#!{sys.executable}\n{ORACLE}', encoding='utf-8')
    (folder / 'oracle').chmod(0o755)
    (folder / 'eboot').write_bytes(b'made up')
    for d, p in (('base', 'w_base_0.pkg'), ('update', 'w_base_1.pkg')):
        (folder / d).mkdir()
        (folder / d / p).write_bytes(b'')


def export(folder, out):
    return subprocess.run([sys.executable, '-I', str(RUNNER / 'tools' / 'worldexport.py'), str(folder / 'oracle'), str(folder / 'eboot'), str(out),
                           os.pathsep.join([str(folder / 'base'), str(folder / 'update')]), *WORLDS], capture_output=True, text=True, encoding='utf-8')


class PatrolVipScripts(unittest.TestCase):
    def test_every_planets_vip_mission_is_the_one_played_above(self):
        def code(p):
            return [l for l in p.read_text(encoding='utf-8').splitlines() if l.strip() and not l.lstrip().startswith('#')]
        root = REPO / 'ps4' / 'scripts' / '56578'
        missions = sorted(root.glob('patrol_*/es/*/*_vip.esu'))
        self.assertEqual(len(missions), 4)
        self.assertEqual({tuple(code(p)) for p in missions}, {tuple(code(missions[0]))})
        self.assertIn('target.is_away()', ' '.join(code(missions[0])))
        for p in missions:
            target = p.with_name(p.stem + '_target.esu').read_text(encoding='utf-8')
            self.assertIn('def is_away():' + chr(10) + '    return _squad[0].is_away()', target, p.name)


@unittest.skipIf(os.name == 'nt', 'the made-up oracle is a script with a #! line')
class PatrolEnemies(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.dir = Path(cls.tmp.name)
        make_content(cls.dir)
        cls.out = cls.dir / 'export'
        cls.made = export(cls.dir, cls.out)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_the_export_has_every_squad_and_is_made_once(self):
        self.assertEqual(self.made.returncode, 0, self.made.stdout + self.made.stderr)
        first, *worlds = (self.out / 'export.txt').read_text(encoding='utf-8').splitlines()
        self.assertEqual(first, 'all of the worlds')
        self.assertEqual([l.split()[0] for l in worlds], list(WORLDS), 'nothing is missing')
        self.assertEqual(sum(int(l.split()[2]) for l in worlds), 438)
        self.assertEqual(sorted(p.name for p in self.out.iterdir()), sorted([f'{w}.{x}' for w in WORLDS for x in EXPORTED] + ['export.txt', 'export.lock']))
        self.assertIn('is up to date', export(self.dir, self.out).stdout)

    def test_a_run_that_is_cut_short_keeps_the_worlds_it_finished_and_the_next_goes_on(self):
        with tempfile.TemporaryDirectory() as t:
            here, out = Path(t), Path(t) / 'export'
            for name in ('tags', 'eboot', 'base', 'update'):
                (here / name).symlink_to(self.dir / name)
            shutil.copy(self.dir / 'oracle', here / 'oracle')
            # An earlier release's run that was ended: no export.txt, and half a file
            out.mkdir()
            (out / '_tags').mkdir()
            (out / 'ambient_hiveship.json').write_text('{"bundles": [', encoding='utf-8')
            (here / 'ends-at').write_text('81f', encoding='utf-8')     # with the second world
            r = export(here, out)
            self.assertEqual(r.returncode, 1, r.stdout)
            self.assertEqual((out / 'export.txt').read_text(encoding='utf-8').splitlines()[0], 'some of the worlds')
            self.assertEqual(sorted(p.name for p in out.glob('*.json')), sorted(f'{WORLD}.{x}' for x in EXPORTED), 'all of a world or nothing')
            (here / 'ends-at').unlink()
            (here / 'asked').unlink()
            r = export(here, out)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            asked = (here / 'asked').read_text(encoding='utf-8').splitlines()
            self.assertFalse([t for t in asked if t.startswith('80f')], 'the first is not read again')
            self.assertEqual(len(asked), len(set(asked)), 'a tag is unpacked once, not by every tool')
            self.assertFalse((out / '_tags').exists())
            for p in self.out.glob('*.json'):
                self.assertEqual(json.loads((out / p.name).read_text(encoding='utf-8')), json.loads(p.read_text(encoding='utf-8')), p.name)

    def test_an_earlier_releases_export_is_of_use_until_it_is_read_again(self):
        with tempfile.TemporaryDirectory() as t:
            out = Path(t) / 'export'
            shutil.copytree(self.out, out)
            (out / 'export.txt').write_text(f'0123abc {" ".join(WORLDS)}\n438 squads\n', encoding='utf-8')
            (self.dir / 'ends-at').write_text('8', encoding='utf-8')
            try:
                self.assertEqual(export(self.dir, out).returncode, 1)
            finally:
                (self.dir / 'ends-at').unlink()
            self.assertEqual(len(list(out.glob('*.json'))), len(WORLDS) * len(EXPORTED))
            r = export(self.dir, out)
            self.assertEqual(r.returncode, 0, r.stdout)
            self.assertIn('3 of 3 worlds', r.stdout)

    def test_it_ends_with_the_session_it_runs_beside(self):
        with tempfile.TemporaryDirectory() as t:
            (Path(t) / 'oracle').write_text(f'#!{sys.executable}\nimport sys\nsys.stdin.read()\n', encoding='utf-8')     # it never answers
            (Path(t) / 'oracle').chmod(0o755)
            session = subprocess.Popen([sys.executable, '-c', 'input()'], stdin=subprocess.PIPE)
            beside = subprocess.Popen([sys.executable, '-I', str(RUNNER / 'tools' / 'worldexport.py'), '--with', str(session.pid), str(Path(t) / 'oracle'),
                                       str(self.dir / 'eboot'), str(Path(t) / 'export'), str(self.dir / 'base'), WORLD])
            try:
                with self.assertRaises(subprocess.TimeoutExpired):
                    beside.wait(3)
                session.communicate(b'\n')
                self.assertEqual(beside.wait(20), 0)
            finally:
                beside.kill()
                session.kill()

    def test_an_export_that_reads_nothing_fails_and_is_not_kept(self):
        with tempfile.TemporaryDirectory() as t:
            empty = Path(t)
            for name in ('oracle', 'eboot', 'update'):
                (empty / name).symlink_to(self.dir / name)
            (empty / 'base').mkdir()
            r = export(empty, empty / 'export')
            self.assertEqual(r.returncode, 1, r.stdout)
            for world in WORLDS:
                self.assertIn(f'no squad can be placed in {world}', r.stdout)
            self.assertFalse((empty / 'export' / 'export.txt').exists())

    def test_a_patrols_own_host_has_a_terminal_at_every_beacon_and_knows_which_was_used(self):
        rt, out = Runtime(), []
        rt.out = out.append
        rt.handle({'type': 'hello', 'proto': 1, 'build': '56578', 'activity': PATROL, 'bundles_path': str(self.out / f'{PATROL}.json'), 'tick_hz': 10},
                  [str(REPO / 'ps4' / 'scripts' / '56578' / PATROL)])
        rt.handle({'type': 'start'}, [])

        def terminals():
            got = {(c['item']['bundle'], c['item']['typeIndex']): c['state'] for m in out for c in m.get('changes', []) if c['kind'] == 'object'}
            out.clear()
            return {k: s for k, s in got.items() if k[0] != 0x0EC11855}   # without the voices

        everyone = {'enabled': True, 'filter': None, 'used': {'stamp': 0, 'value': False}}
        first = terminals()
        door = first.pop((0x706F79F3, 0))
        self.assertEqual((door['present'], door['device']), (True, {'position': 1.0, 'revision': 1}),
                         'the way between the Mothyards and the Terrestrial Complex is open; no public instance runs that area')
        own = [n for k, n in rt.natives.items() if k[0] == 0x0EC11855 and k[1] == 4]
        self.assertEqual(len(own), 10 + 9 + 2 * 20, 'who can speak, what the scans are about, and the spikes of two races')
        self.assertFalse([n.name for n in own if n.present], 'none before a mission')
        self.assertEqual(len(first), 15, 'the public areas of the Cosmodrome have 15 beacons')
        self.assertEqual([(s['present'], s['interactable'], s['marker']) for s in first.values()], [(True, everyone, True)] * 15)
        area = [k for k in first if k[0] == PATROL_AREA]
        self.assertEqual(len(area), 3)
        rt.handle({'type': 'interaction', 'names': [use_of(*area[1])]}, [])
        rt.handle({'type': 'interaction', 'names': [12345]}, [])
        for now in range(60):
            rt.handle({'type': 'tick', 'now': now}, [])
        nobody = {'enabled': False, 'filter': None, 'used': {'stamp': 1, 'value': False}}
        self.assertEqual({k: (s['interactable'], s['marker']) for k, s in terminals().items()}, dict.fromkeys(first, (nobody, False)),
                         'one mission at a time: no beacon can be used now, nor has it a marker')
        self.assertFalse(rt.ended, 'a patrol does not end by itself')

    def test_a_beacon_gives_a_mission_that_counts_and_pays(self):
        rt, out, clock = Runtime(), [], iter(range(1, 10000))
        rt.out = out.append
        with mock.patch.dict(os.environ, D1S_OBJECTIVE_PROGRESS='1'):
            rt.handle({'type': 'hello', 'proto': 1, 'build': '56578', 'activity': PATROL, 'bundles_path': str(self.out / f'{PATROL}.json'), 'tick_hz': 10},
                      [str(REPO / 'ps4' / 'scripts' / '56578' / PATROL)])
            rt.handle({'type': 'start'}, [])
            self.assertEqual(rt.unresolved, [])
            rows = {name: (bundle, r) for bundle, named in rt.rows.items() for name, r in named.items()}

            def run(seconds, *said):
                for m in said:
                    rt.handle(m, [])
                out.clear()
                for _ in range(round(seconds * 10)):
                    rt.handle({'type': 'tick', 'now': next(clock)}, [])
                self.assertEqual([m for m in out if m['type'] == 'error'], [])
                return [m for m in out if m['type'] in ('announce', 'patrol_mission')]

            def objective(name):
                bundle, row = rows[f'{name}._player_objective']
                n = rt.natives[(bundle, *row)]
                return n.stage, n.progress

            def use(i, **who):
                bundle, row = rows_of[i]
                return {'type': 'interaction', 'names': [use_of(bundle, row[1])], **who}

            def speaking():
                return [n.name.split('announcer_')[-1] for n in rt.natives.values() if 'announcer_' in n.name and n.present]

            def paid(got):
                return [(m['reputation'], m['glimmer'], m['xp'], m['incident']) for m in got if m['type'] == 'patrol_mission']

            def native(name):
                bundle, row = rows[name]
                return rt.natives[(bundle, *row)]

            rows_of = [(PATROL_AREA, rt.rows[PATROL_AREA][f'patrol_terminal{n}._terminal']) for n in ('', '_1', '_2')]
            def icons():
                return [rt.natives[(b, *row)].markerNumber for b, row in rows_of]

            self.assertEqual(speaking(), [])
            run(1)
            self.assertEqual(icons(), [10, 4, 1], 'of the mission each gives next: Taken, collect, VIP')
            for i in range(3):      # a mission that is dropped was the beacon's turn too
                run(6, use(i))
                run(1, {'type': 'mission_dropped'})
            self.assertEqual(icons(), [4, 1, 5], 'collect, VIP, scan')

            # Collect: the row drops while the mission runs, and a pickup of it counts, of another's does not.
            taken = run(6, use(0, **{'class': 1}))
            self.assertEqual(speaking(), ['hunter'], "the mentor of the class that took it, alone")
            self.assertEqual([m['type'] for m in taken], ['announce'])
            self.assertIn(taken[0]['name_hash'], range(0xCDB445E0, 0xCDB445E4))
            loot = native('patrol_loot_fallen_all_armor_b._loot[0]')
            self.assertEqual((loot.enabled, objective('patrol_loot_fallen_all_armor_b')), (True, (2, [0, 5])))
            one = {'type': 'loot', 'materials': [use_of(loot.bundle, loot.row[1])]}
            other = native('patrol_loot_fallen_all_weapon._loot[0]')
            self.assertEqual(run(1, one, {'type': 'loot', 'materials': [use_of(other.bundle, other.row[1])]}, one, one, one), [])
            self.assertEqual(objective('patrol_loot_fallen_all_armor_b'), (2, [4, 5]))
            self.assertEqual(paid(run(4, one)), [(40, 250, 300, 0x03E95200)], 'paid once')
            self.assertEqual((loot.enabled, loot.epoch), (False, 1), 'what still lies about goes')
            self.assertEqual(objective('patrol_loot_fallen_all_armor_b'), (3, [5, 5]), 'shown as complete')
            self.assertEqual(run(3, use(1)), [], 'no beacon can be used yet')
            self.assertEqual(objective('patrol_loot_fallen_all_armor_b')[0], 0, 'and then off the screen')
            self.assertEqual(icons(), [1, 1, 5], 'the one that was used has its next mission')

            # VIP: one target and its guards. When its area unloads it is not dead, whatever else was just killed: it stays
            # pending and comes again when a member is near.
            self.assertIn(run(6, use(1, **{'class': 2}))[0]['name_hash'], range(0x00470974, 0x00470978))
            self.assertEqual(speaking(), ['warlock'])
            target, guards = (native(f'sq_patrol_vip_dreg._squad[{i}]') for i in (0, 1))
            self.assertEqual((target.bundle, target.placed, target.bodies, guards.placed, guards.bodies), (VIP_AREA, True, 1, True, 0))
            alive = lambda n: {'type': 'squad_alive', 'bundle': VIP_AREA, 'type_index': target.row[1], 'count': n}  # noqa: E731
            run(1, alive(1))
            self.assertEqual(run(4, {'type': 'kill', 'key': 'x', 'count': 1}, {'type': 'active_bundles', 'bundles': [PATROL_AREA]}), [], 'everybody left')
            self.assertEqual((target.wave, objective('patrol_kill_vip_dreg0')[0]), (0, 2), 'pending: not dead, not placed into nothing')
            run(1, {'type': 'active_bundles', 'bundles': [PATROL_AREA, VIP_AREA]})
            self.assertEqual(target.wave, 1, 'a member is near again')
            self.assertEqual(run(3, alive(1), {'type': 'kill', 'key': 'x', 'count': 1}), [], 'another enemy')
            self.assertEqual(paid(run(2, {'type': 'kill', 'key': 'x', 'count': 1}, alive(0))), [(50, 250, 500, 0x994CEB7E)])
            self.assertEqual((target.placed, target.taken_at is None), (False, False), 'its row asks for nobody: whoever gets the area next makes none')
            # The client keeps what it was asked for in a cell that is not counted: each one the squad had is.
            sent = []
            for cells in (2, 3):
                rt.squad_cells = {target.name: cells}
                with mock.patch.object(target, 'emit', sent.append):
                    target.m_place(1)
                    target.m_remove()
                self.assertEqual((sent[-2]['roster'], sent[-1]['roster'], sent[-1]['bodies']), ([1] * cells, [0] * cells, 0))
            rt.squad_cells = {}
            run(5)

            # Scan: its faction speaks; the object is there until it is used, and nothing else counts.
            self.assertIn(run(6, use(2, **{'class': 1}))[0]['name_hash'], range(0xCEDBCB38, 0xCEDBCB3C))
            self.assertEqual(speaking(), ['ship'])
            scanned = native('patrol_scan_ship._placement._object')
            self.assertEqual(run(1, {'type': 'interaction', 'names': [12345]}), [], 'a chest')
            self.assertTrue(scanned.present)
            self.assertEqual(paid(run(2, {'type': 'interaction', 'names': [use_of(scanned.bundle, scanned.row[1])]})), [(50, 250, 300, 0xFF9922D9)])
            run(5)
            self.assertFalse(scanned.present)

            # Kill: any enemy counts.
            self.assertEqual(icons(), [1, 5, 2])
            self.assertIn(run(6, use(2, **{'class': 0}))[0]['name_hash'], range(0xB3042D14, 0xB3042D18))
            self.assertEqual(speaking(), ['titan'])
            self.assertEqual(run(1, *[{'type': 'kill', 'key': 'x', 'count': 1}] * 19), [])
            self.assertEqual(objective('patrol_kill_enemy_1'), (2, [19, 20]))
            self.assertEqual(paid(run(4, {'type': 'kill', 'key': 'x', 'count': 3})), [(40, 250, 300, 0xB91E0757)])
            run(5)

            # A survey counts while somebody stands at its place. Another beacon does nothing meanwhile. Dropped, the mission is over
            # and unpaid.
            self.assertIn(run(6, use(2))[0]['name_hash'], range(0x69EDA96C, 0x69EDA970))
            self.assertEqual(speaking(), ['hunter'], 'a class the host does not know')
            inside = {'type': 'player_monitor', 'bundle': native('patrol_sighting_delta_s.pm_bubble').bundle,
                      'type_index': native('patrol_sighting_delta_s.pm_bubble').row[1]}
            self.assertEqual(objective('patrol_sighting_delta_s'), (2, [0, 100]))
            run(3, dict(inside, count=1))
            run(3, dict(inside, count=0))
            stage, (done, _) = objective('patrol_sighting_delta_s')
            self.assertEqual(stage, 2)
            self.assertTrue(25 <= done <= 32, done)
            run(6, use(0))
            self.assertFalse(native('sq_patrol_vip_vandal0._squad[0]').placed)
            self.assertEqual(run(1, {'type': 'mission_dropped'}), [])
            self.assertEqual(objective('patrol_sighting_delta_s')[0], 0)
            # Dropped, a VIP mission takes its target away.
            run(6, use(0))
            self.assertTrue(native('sq_patrol_vip_vandal0._squad[0]').placed)
            run(1, {'type': 'mission_dropped'})
            self.assertFalse(native('sq_patrol_vip_vandal0._squad[0]').placed)

    def test_a_race_charges_by_its_spikes_drains_and_offers_overcharge(self):
        rt, clock, name, area = Runtime(), iter(range(1, 100000)), 'com_patrol_race_delta_n', 0x8335501A      # region 48
        out = []
        rt.out = out.append
        with mock.patch.dict(os.environ, D1S_OBJECTIVE_PROGRESS='1'):
            rt.handle({'type': 'hello', 'proto': 1, 'build': '56578', 'activity': PATROL, 'bundles_path': str(self.out / f'{PATROL}.json'), 'tick_hz': 10},
                      [str(REPO / 'ps4' / 'scripts' / '56578' / PATROL)])
            rt.handle({'type': 'start'}, [])
            mine = {n.name[len(name) + 1:]: n for n in rt.natives.values() if n.name.startswith(name + '.')}
            objective = mine['_player_objective']
            spikes = [mine[f'_patrol_race_trigger[{i}]._player_trigger'] for i in range(17)]
            gold = [mine[f'_patrol_race_trigger_gold[{i}]._player_trigger'] for i in range(3)]

            def seen(of='_patrol_race_trigger['):
                return sum(n.present for k, n in mine.items() if k.startswith(of) and k.endswith('._checkpoint'))

            def run(seconds, through=None):
                if through:
                    rt.handle({'type': 'trigger', 'bundle': through.bundle, 'type_index': through.row[1]}, [])
                out.clear()
                for _ in range(round(seconds * 10)):
                    rt.handle({'type': 'tick', 'now': next(clock)}, [])
                self.assertEqual([m for m in out if m['type'] == 'error'], [])
                return [m for m in out if m['type'] in ('announce', 'patrol_mission')]

            def ride(every, until, limit=300):
                """Goes through the next spike that is there every so many seconds; how long until `until()`."""
                gone, i = 0, 0
                while not until():
                    self.assertLess(gone, limit)
                    ready = [s for s in spikes[i % 17:] + spikes[:i % 17] if s.enabled]
                    i = spikes.index(ready[0]) + 1
                    run(every, ready[0])
                    gone += every
                return gone

            def take():
                beacon = rt.natives[(area, *rt.rows[area]['patrol_terminal._terminal'])]
                while beacon.markerNumber != 8:         # its other missions come first the second time
                    beacon.used = True
                    run(6)
                    run(1)
                    rt.handle({'type': 'mission_dropped'}, [])
                    run(1)
                beacon.used = True
                return run(5)

            run(1, spikes[0])       # before any race
            self.assertEqual(seen(), 0)
            self.assertIn(take()[0]['name_hash'], range(0x70B0E788, 0x70B0E78F))
            self.assertEqual((seen(), seen('_patrol_race_trigger_gold['), objective.stage, objective.progress), (17, 0, 2, [0, 100]))
            run(1, spikes[3])
            self.assertEqual((seen(), objective.progress[0]), (16, 9), 'that one is gone, and gave its charge')
            run(5)
            self.assertLess(objective.progress[0], 6, 'it drains')
            run(20)
            self.assertEqual((seen(), objective.progress[0], objective.stage), (17, 0, 2), 'all back; at 0 the race itself goes on')
            # Fast enough, the ones still there and the gold ones offer more, on the screen.
            ride(2, lambda: objective.directive == 11)
            self.assertEqual((seen('_patrol_race_trigger_gold['), objective.stage), (3, 2))
            self.assertTrue(10 < seen() < 17, seen())
            run(1, gold[1])
            self.assertEqual((seen(), seen('_patrol_race_trigger_gold['), objective.directive), (17, 0, 1))
            ride(2, lambda: objective.directive == 3)
            said = run(60)          # nobody rides on: over at 0, and the second Overcharge was the last one done
            self.assertEqual([m.get('name_hash') for m in said[:2]], [0x25F89B13, 0x454A2B2C])
            self.assertEqual([(m['reputation'], m['glimmer'], m['xp'], m['incident']) for m in said[2:]], [(60, 250, 350, 0x955A8821)])
            self.assertEqual((objective.stage, objective.directive, seen()), (0, 7, 0))
            # One of the race's own takes it as well, and with nobody the race alone is paid.
            take()
            ride(2, lambda: objective.directive == 11)
            ride(2, lambda: objective.directive == 1, limit=2)
            run(1, spikes[0])
            rt.handle({'type': 'mission_dropped'}, [])
            run(1)
            take()
            ride(2, lambda: objective.directive == 11)
            self.assertEqual([m['reputation'] for m in run(40) if m['type'] == 'patrol_mission'], [40])
            # A slow one is done at 100%, with no offer.
            take()
            self.assertEqual((objective.directive, objective.progress), (0, [0, 100]))
            self.assertGreater(ride(5, lambda: objective.stage == 3), 90)
            self.assertEqual(seen('_patrol_race_trigger_gold['), 0)

    def test_a_taken_hunt_clears_its_groups_and_brings_the_boss_when_it_was_quick(self):
        rt, clock, name, out = Runtime(), iter(range(1, 100000)), 'com_patrol_taken_hunt_riksis', []
        rt.out = out.append
        with mock.patch.dict(os.environ, D1S_OBJECTIVE_PROGRESS='1'):
            rt.handle({'type': 'hello', 'proto': 1, 'build': '56578', 'activity': PATROL, 'bundles_path': str(self.out / f'{PATROL}.json'), 'tick_hz': 10},
                      [str(REPO / 'ps4' / 'scripts' / '56578' / PATROL)])
            rt.handle({'type': 'start'}, [])
            mine = {n.name: n for n in rt.natives.values() if n.bundle == HUNT_AREA}
            objective = next(n for n in rt.natives.values() if n.name == f'{name}._player_objective')
            beacon = rt.natives[(PATROL_AREA, *rt.rows[PATROL_AREA]['patrol_terminal._terminal'])]

            def run(seconds, *said):
                for m in said:
                    rt.handle(m, [])
                out.clear()
                for _ in range(round(seconds * 10)):
                    rt.handle({'type': 'tick', 'now': next(clock)}, [])
                self.assertEqual([m for m in out if m['type'] == 'error'], [])
                return [m for m in out if m['type'] in ('announce', 'patrol_mission')]

            def take():
                while beacon.markerNumber != 10:
                    beacon.used = True
                    run(6)
                    run(1, {'type': 'mission_dropped'})
                beacon.used = True
                return run(6)

            def alive(n, count):
                return {'type': 'squad_alive', 'bundle': HUNT_AREA, 'type_index': n.row[1], 'count': count}

            def here(group):
                return sorted(k for k, n in mine.items() if isinstance(n, Object) and n.present and k.startswith(group))

            def clear(group, count, each=2):
                these = [n for k, n in sorted(mine.items()) if isinstance(n, Squad) and k.startswith(group) and n.placed]
                self.assertEqual((len(these), len(here(group))), (count, 3))
                run(1, *[alive(n, n.bodies) for n in these])
                said = []
                for n in these:
                    said = run(each, {'type': 'kill', 'key': 'x', 'count': 1}, alive(n, 0))
                    self.assertEqual((n.placed, n.taken_at is None), (False, False), 'its row asks for nobody: whoever gets the area next makes none')
                self.assertEqual(here(group), [], 'a blight goes with its squads')
                return said

            one, two, boss = 'taken_hunt_hangar._blight_group[0]', 'taken_hunt_hangar._blight_group[1]', 'taken_hunt_hangar_ultra_group'
            kind, place = rt.rows[HUNT_AREA][f'{one}._navpoint']
            rt.nav_places = {(HUNT_AREA, place): [10, -20, 30.5]}
            self.assertIn(take()[0]['name_hash'], range(0xFAAAFD64, 0xFAAAFD68))
            self.assertEqual(objective.nav, [{'ref': {'bundle': HUNT_AREA, 'typeId': kind, 'typeIndex': place}, 'x': 10, 'y': -20, 'z': 30.5}])
            self.assertEqual((objective.stage, objective.directive), (2, 0))
            self.assertTrue(mine['taken_hunt_hangar._taken_area_fx'].present)
            self.assertEqual((here(two), here(boss)), ([], []))
            # Everybody leaves in the middle of it: nobody killed them, so they come again.
            first = [n for k, n in mine.items() if isinstance(n, Squad) and k.startswith(one)]
            run(5, *[alive(n, 2) for n in first])
            run(5, *[alive(n, 0) for n in first])
            self.assertEqual([n.wave for n in first], [1] * 6)
            # The same when the area streams out, whatever else is killed meanwhile.
            run(1, *[alive(n, 2) for n in first])
            run(4, {'type': 'kill', 'key': 'x', 'count': 1}, {'type': 'active_bundles', 'bundles': [PATROL_AREA]})
            self.assertEqual([n.wave for n in first], [1] * 6)
            run(1, {'type': 'active_bundles', 'bundles': [PATROL_AREA, HUNT_AREA]})
            self.assertEqual([n.wave for n in first], [2] * 6)
            clear(one, 6)
            self.assertEqual(clear(two, 6), [], 'the boss comes without a line')
            self.assertEqual(objective.directive, 1)
            self.assertEqual(mine[f'{boss}._blight[0]._sq_taken[0]'].bodies, 1)
            self.assertEqual([(m['reputation'], m['glimmer'], m['xp'], m['incident']) for m in clear(boss, 3)], [(75, 450, 500, 0xDE1E0531)])
            run(6)
            self.assertEqual((objective.stage, mine['taken_hunt_hangar._taken_area_fx'].present), (0, False))
            # A slow one is paid without the boss.
            take()
            clear(one, 6, 14)
            self.assertEqual([m['reputation'] for m in clear(two, 6, 14)], [50])
            self.assertEqual(here(boss), [])
            # One squad dead and everybody away for a while: back again, the others have to come before they can count as dead.
            run(6)
            take()
            first = [n for k, n in sorted(mine.items()) if isinstance(n, Squad) and k.startswith(one)]
            run(1, *[alive(n, 2) for n in first])
            run(2, {'type': 'kill', 'key': 'x', 'count': 1}, alive(first[0], 0))
            run(40, {'type': 'active_bundles', 'bundles': [PATROL_AREA]})
            run(5, {'type': 'active_bundles', 'bundles': [PATROL_AREA, HUNT_AREA]})
            self.assertEqual([n.placed for n in first], [False] + [True] * 5)
            # Dropped, nothing of it stays.
            self.assertTrue(here(one))
            run(1, {'type': 'mission_dropped'})
            self.assertEqual(here('taken_hunt'), [])
            self.assertFalse([k for k, n in mine.items() if isinstance(n, Squad) and k.startswith(one) and n.placed])

    def test_the_hidden_mission_starts_by_itself_and_has_three_steps(self):
        rt, clock, out = Runtime(), iter(range(1, 100000)), []
        rt.out = out.append
        with mock.patch.dict(os.environ, D1S_OBJECTIVE_PROGRESS='1'):
            rt.handle({'type': 'hello', 'proto': 1, 'build': '56578', 'activity': PATROL, 'bundles_path': str(self.out / f'{PATROL}.json'), 'tick_hz': 10},
                      [str(REPO / 'ps4' / 'scripts' / '56578' / PATROL)])
            rt.handle({'type': 'start'}, [])
            steps = {n.name.split('_objective_')[1]: n for n in rt.natives.values() if n.name.startswith('com_patrol_unknown._player_objective_')}
            self.assertEqual(sorted(steps), ['crit_kill', 'emote', 'kill', 'orbs'])
            beacon = rt.natives[(PATROL_AREA, *rt.rows[PATROL_AREA]['patrol_terminal._terminal'])]

            def run(seconds, *said):
                for m in said:
                    rt.handle(m, [])
                out.clear()
                for _ in range(round(seconds * 10)):
                    rt.handle({'type': 'tick', 'now': next(clock)}, [])
                self.assertEqual([m for m in out if m['type'] == 'error'], [])
                return [m for m in out if m['type'] in ('announce', 'patrol_mission')]

            def now():
                return [k for k, n in steps.items() if n.stage == 2]

            def kill_mission():
                """Drops the beacon's others until it gives one to kill enemies, and does that."""
                while True:
                    kills = beacon.markerNumber == 2
                    beacon.used = True
                    run(6)
                    if kills:
                        return run(12, {'type': 'kill', 'key': 'x', 'count': 20})
                    run(30, {'type': 'mission_dropped'})
                    self.assertEqual(now(), [], 'a dropped one brings nothing')

            def deed(step):
                return {'type': 'kill', 'key': 'x', 'count': 1} if step == 'kill' else {'type': 'deed', 'what': {'orbs': 'orb', 'crit_kill': 'precision'}.get(step, step), 'count': 1}

            missions = 0
            while not now():
                kill_mission()
                missions += 1
                self.assertLess(missions, 99)
                said = run(13)
            self.assertIn(said[0]['name_hash'], (0xAB739068, 0xAB739069))
            beacon.used = True
            run(5)
            done, lines = [], []
            while now():
                self.assertEqual(len(now()), 1, 'one at a time')
                step = steps[now()[0]]
                done.append(now()[0])
                self.assertEqual(step.directive, len(done), 'the text that says which of the three it is')
                if len(done) == 1:
                    run(60)
                    self.assertIn(step.directive, (4, 8), 'readable by itself, slowly')
                for i in range(step.progress[1]):
                    self.assertEqual(step.progress[0], i, 'only its own deeds count')
                    if i == 1:
                        run(1, *[deed(o) for o in steps if steps[o] is not step])
                        self.assertEqual(step.progress[0], i)
                    got = run(0.3, deed(done[-1]))
                    self.assertGreater(step.directive, 3, 'from the first deed on it is the name of the thing')
                self.assertIn(step.directive, (7, 11), 'done: one of its two names, readable')
                lines += got
            self.assertEqual(len(set(done)), 3)
            self.assertIn(lines[0]['name_hash'], (0x19C10B7C, 0x19C10B7D))
            self.assertIn(lines[1]['name_hash'], (0xD4F5C804, 0xD4F5C805))
            self.assertEqual([(m['reputation'], m['glimmer'], m['xp'], m['incident']) for m in lines[2:]], [(100, 500, 750, 0x38E1FD1C)])
            self.assertIn(lines[2]['coins'], (2, 3))
            self.assertEqual(steps['emote'].progress[1], 1, 'the game holds further ones back for up to 30 seconds')
            self.assertEqual(step.stage, 3)
            self.assertIn(run(6)[0]['name_hash'], range(0x01D5BA2C, 0x01D5BA2F))
            self.assertEqual([n.stage for n in steps.values()], [0] * 4)

    def test_an_area_places_its_own_enemies_with_orders_and_again_once_they_are_dead(self):
        env = dict(os.environ, D1_BUNDLES_DIR=str(self.out), D1_SCRIPTS_DIR=str(REPO / 'ps4' / 'scripts' / '56578' / WORLD),
                   D1_SCRIPTS_KNOWN_ORDERS='1', D1_SCRIPTS_NEAREST_ORDERS='1')
        p = subprocess.Popen([sys.executable, str(RUNNER / 'sidecar.py')], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, env=env)
        self.addCleanup(lambda: (p.stdin.close(), p.stdout.close(), p.wait()))
        now, objects = [0], []

        def send(**m):
            p.stdin.write(json.dumps(m) + '\n')
            p.stdin.flush()

        def until(kind):
            got = []
            while True:
                line = p.stdout.readline()
                self.assertTrue(line, 'the runner ended')
                got.append(json.loads(line))
                if got[-1]['type'] == kind:
                    return got

        def run(seconds):
            squads = []
            for _ in range(int(seconds * 10)):
                now[0] += 1
                send(type='tick', now=now[0])
                for m in until('tick_done'):
                    self.assertNotEqual(m['type'], 'error', m)
                    objects.extend(c for c in m.get('changes', []) if c['kind'] == 'object')
                    squads += [c for c in m.get('changes', []) if c['kind'] == 'squad' and c['state'].get('placedAt') is not None]
            return squads

        send(type='hello', proto=1, build='56578', activity=WORLD, tick_hz=10)
        self.assertEqual(until('loaded')[-1]['compile_errors'], [])
        send(type='active_bundles', bundles=[AREA])
        send(type='start')
        ready = until('ready')[-1]
        self.assertEqual((ready['script_tags'], ready['unresolved']), ([f'{AREA:#010x}'], []))
        first = run(19)
        self.assertTrue(first, 'who stands there as the area loads')
        last = {c['item']['typeIndex']: c['state'] for c in objects}
        self.assertEqual([(s['present'], 'interactable' in s) for s in last.values()], [(True, False)] * 3, 'the posts of the three patrol beacons stand')
        first += run(3)  # a transport comes on a player or after 20 s
        self.assertEqual({c['item']['bundle'] for c in first}, {AREA}, "another area's enemies are another instance's")
        self.assertEqual(len({c['item']['typeIndex'] for c in first}), 12)
        for c in first:
            self.assertEqual(c['state']['roster'], [1, 1])
            self.assertEqual(c['state']['objective']['bundle'], AREA)
        ordered = [c for c in first if c['state'].get('task') is not None]
        self.assertTrue(ordered)
        for c in ordered:
            self.assertEqual(c['state']['taskInfluencer'], c['state']['task'] + 1, 'as the made-up content says')
        for count in (2, 0):
            for c in first:
                send(type='squad_alive', bundle=AREA, type_index=c['item']['typeIndex'], count=count)
            self.assertEqual(run(1), [])
        self.assertEqual(run(7), [], 'not before they were dead for 10 s')
        again = run(5)
        self.assertEqual({(c['item']['typeIndex'], c['state']['wave']) for c in again}, {(c['item']['typeIndex'], 1) for c in first})

    def test_the_order_tables_name_the_task_and_the_content_its_influencer(self):
        saved = {k: os.environ.get(k) for k in ('D1_SCRIPTS_KNOWN_ORDERS', 'D1_SCRIPTS_NEAREST_ORDERS')}
        self.addCleanup(lambda: [os.environ.pop(k, None) if v is None else os.environ.__setitem__(k, v) for k, v in saved.items()])
        known = next(l.split() for l in (FIXTURES / 'scripts' / 'known-orders.tsv').read_text(encoding='utf-8').splitlines()
                     if l.lower().startswith(f'{AREA:#010x}') and not l.endswith('-1'))
        squad, objective, task = map(int, known[1:4])
        for on, want in (('1', (task, 7, 'known-orders.tsv')), ('', None)):
            os.environ.update(D1_SCRIPTS_KNOWN_ORDERS=on, D1_SCRIPTS_NEAREST_ORDERS='')
            rt = Runtime()
            rt.orders = {str(AREA): [{'typeIndex': objective, 'tasks': [{'influencer': 7}] * (task + 1)}]}
            self.assertEqual(rt.table_task(AREA, squad, objective), want)
            rt.orders[str(ISHTAR_COMMONS)] = [{'typeIndex': 3, 'tasks': [{'influencer': 5}, {'influencer': 6}]}]
            self.assertIsNone(rt.table_task(ISHTAR_COMMONS, 17, 3), 'no stand-in without the second table')
            rt.orders = {}
            self.assertIsNone(rt.table_task(AREA, squad, objective), 'no influencer without the content')

    def test_an_area_in_no_order_table_takes_the_first_task(self):
        with mock.patch.dict(os.environ, D1_SCRIPTS_KNOWN_ORDERS='1', D1_SCRIPTS_NEAREST_ORDERS='1'):
            rt = Runtime()
            tasks = [{'influencer': 5}, {'influencer': 6}]
            rt.orders = {str(b): [{'typeIndex': 3, 'tasks': tasks}, {'typeIndex': 4, 'tasks': []}] for b in (ISHTAR_COMMONS, AREA)}
            self.assertEqual(rt.table_task(ISHTAR_COMMONS, 17, 3)[:2], (0, 5))
            self.assertIsNone(rt.table_task(ISHTAR_COMMONS, 17, 4), 'an objective without tasks')
            self.assertIsNone(rt.table_task(AREA, 999, 3), 'a squad the tables of a listed area leave out holds where it is')
            rt.phases = [('phase01', None)]
            self.assertIsNone(rt.table_task(ISHTAR_COMMONS, 17, 3), 'never in a mission')


class ExportFolder(unittest.TestCase):
    def test_the_export_is_refused_inside_any_git_work_tree(self):
        sys.path.insert(0, str(RUNNER / 'tools'))
        import worldexport
        with tempfile.TemporaryDirectory() as t:
            for name, make in (('clone', Path.mkdir), ('worktree', Path.touch)):      # .git is a folder, or a file
                (Path(t) / name).mkdir()
                make(Path(t) / name / '.git')
                out = Path(t) / name / 'a' / 'export'
                with mock.patch('sys.stderr'):
                    self.assertEqual(worldexport.main(['oracle', 'eboot', str(out), 'pkgs', WORLD]), 2)
                self.assertFalse(out.exists())

    def test_the_default_folder_is_used_though_the_home_folder_is_a_checkout(self):
        sys.path.insert(0, str(RUNNER / 'tools'))
        import worldexport
        with tempfile.TemporaryDirectory() as t:
            home = Path(t).resolve()
            (home / '.git').mkdir()
            eboot = home / 'eboot'
            eboot.touch()
            out = home / '.local' / 'share' / 'ProjectTiger' / 'data' / 'content-56578'
            with mock.patch.dict(os.environ, XDG_DATA_HOME=''), mock.patch.object(Path, 'home', return_value=home), mock.patch('sys.stderr'):
                # past the folder check: it fails on the made-up packages folder instead
                self.assertEqual(worldexport.main(['oracle', str(eboot), str(out), str(home / 'pkgs'), WORLD]), 1)
                self.assertEqual(worldexport.main(['oracle', str(eboot), str(home / 'export'), str(home / 'pkgs'), WORLD]), 2)


if __name__ == '__main__':
    unittest.main()
