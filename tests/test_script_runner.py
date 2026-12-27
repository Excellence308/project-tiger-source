# SPDX-License-Identifier: GPL-2.0-or-later
"""lab/script-runner (d1script, the script sidecar without BullShcript): it reads every script in the repository, a
world folder overlays only its own files, and, with a content export (D1_BUNDLES_DIR, game data) and a port of
strike_starfish (D1_DEVILS_LAIR_SCRIPTS), Devil's Lair plays to its end against a simulated game. Nothing here says anything works in game."""
import json
import os
import re
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

REPO = Path(__file__).resolve().parents[1]
RUNNER = REPO / 'lab' / 'script-runner'
sys.path.insert(0, str(RUNNER))
from d1script import lang as L  # noqa: E402
from d1script.interp import Env, fnv1  # noqa: E402
from d1script.natives import Actor, Object, PlayerObjective, Row, Squad  # noqa: E402
from d1script.runtime import SCRIPT_EXT, Runtime  # noqa: E402


class ScriptRunnerTests(unittest.TestCase):
    def test_a_table_of_nav_points_gives_their_places(self):
        sys.path.insert(0, str(RUNNER / 'tools'))
        from navpoints import places
        import struct
        points = [(0x1111, 44, 7, (1.5, -2.25, 3.0)), (0x1111, 44, 9, (10.5, -20.25, 30.75))]
        d = bytearray(0x220) + struct.pack('<QQQQQ', 0, 2, 0x20, 2, 0x60)
        d = d.ljust(0x260, b'\0') + b''.join(struct.pack('<QIHhiI', 0, bundle, kind, index, 21, 0) for bundle, kind, index, _ in points)
        d = d.ljust(0x2B0, b'\0') + b''.join(struct.pack('<II8x4f4f', 0xAB, index, 0, 0, 0, 1, *at, 1) for _, _, index, at in points)
        self.assertEqual(places(bytes(d)), {(0x1111, 7): [1.5, -2.25, 3.0], (0x1111, 9): [10.5, -20.25, 30.75]})
        self.assertEqual(places(bytes(d[:-1])), {}, 'cut short')
        self.assertEqual(places(b''), {})

    def test_a_chests_definition_gives_the_places_it_can_stand_at(self):
        sys.path.insert(0, str(RUNNER / 'tools'))
        from lootplaces import kind_of, places
        import struct
        d = bytearray(0x4A0)
        struct.pack_into('<IBxh', d, 0x458, 0x1111, 4, 3)
        struct.pack_into('<QQ', d, 0x480, 2, 0x10)  # the list starts 0x10 further on than it says it is
        d = d.ljust(0x4A8, b'\0') + b''.join(struct.pack('<I28x4f3f4x', 0xAB, 0, 0, 0, 1, *at).ljust(0x90, b'\0') for at in ((1.5, -2.25, 3.0), (10.5, -20.25, 30.75)))
        self.assertEqual(places(bytes(d)), (0x1111, 3, [[1.5, -2.25, 3.0], [10.5, -20.25, 30.75]]))
        self.assertIsNone(places(bytes(d[:-1])), 'cut short')
        self.assertIsNone(places(b''))
        d[0x45C] = 1
        self.assertIsNone(places(bytes(d)), 'not an object')
        self.assertEqual([kind_of(n) for n in ('chest_mc_2', 'thorium_a', 'door_1', '', None)], ['chest', 'node', None, None, None])

    def test_every_script_in_the_repository_parses(self):
        files = [p for p in sorted((REPO / 'ps4' / 'scripts' / '56578').rglob('*')) if p.suffix in SCRIPT_EXT and p.is_file()]
        self.assertGreater(len(files), 1000, 'the project scripts')
        bad = []
        for p in files:
            try:
                L.parse(p.read_text(encoding='utf-8', errors='replace'), str(p))
            except L.ParseError as e:
                bad.append(f'{p.relative_to(REPO)}: {e}')
        self.assertEqual(bad, [])

    def test_a_declared_command_script_gives_its_orders(self):
        mod = L.parse('''@member_counts([{0x19C57E66: 2, 0x19C57E65: 1}, {}])
squad sq_a
command_script cs_go(times):
    for i in range(0, times):
        sleep(1 + i)
    scripted_sequence("wave")
    ability("teleport", "command_script")
    an_order_of_no_kind(1)
def go():
    return cs_go(2)
''', 'made up')
        self.assertEqual((mod.funcs['cs_go'].kind, [d.name for d in mod.decls]), ('command_script', ['sq_a']))
        said = []
        rt = Runtime(said.append, lambda line: None)
        env = Env(rt.instantiate(L.Module('made up', funcs=mod.funcs), '', 1, ''), {}, 'test')
        counts = rt.run_sync(rt.interp.ev(mod.decorators[0][1][0], env))
        self.assertEqual(counts, [{0x19C57E66: 2, 0x19C57E65: 1}, {}])
        orders = rt.run_sync(rt.interp.ev(L.Call(1, L.Name(1, 'go')), env))
        self.assertEqual([(a['atom'], a.get('seconds')) for a in orders.atoms], [('sleep', 1.0), ('sleep', 2.0), ('scripted_sequence', None), ('ability', None)])
        self.assertEqual((orders.atoms[-1]['name'], orders.atoms[-1]['argument']), (fnv1('teleport'), fnv1('command_script')))
        self.assertEqual([m['missing'] for m in said if 'missing' in m], ['command_script.an_order_of_no_kind'], 'an order the runner has no atom for is said, not lost')

    def test_a_ship_lets_its_squad_out_and_leaves_and_comes_again(self):
        """ambient_cosmo's own class of a Skiff's group, on made-up rows."""
        bundle, group, world = 0x1234, 'made_up_group', 'made_up'
        names = [('_squad[0]', 1), ('_dropship_squad', 1), ('_dropship_squad__pilot', 2), ('_objective', 3), ('_player_monitor', 28),
                 ('_dropship_entry_path', 56), ('_dropship_exit_path', 56), ('_trigger_volume', 58)]
        rows = [{'name': f'{group}.{n}', 'typeId': t, 'typeIndex': i} for i, (n, t) in enumerate(names)]
        tasks = [{'name': 1, 'influencer': 6}, {'name': 2, 'influencer': 2}]
        said, clock = [], [0]
        rt = Runtime(said.append, lambda line: None)
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            es = t / world / 'es' / world
            (es / world).mkdir(parents=True)
            skiff = 'ambient_cosmo_group_1_skiff_1_1'
            (es / f'{skiff}.esu').write_bytes((REPO / 'ps4/scripts/56578/ambient_cosmo/es/ambient_cosmo' / f'{skiff}.esu').read_bytes())
            (es / f'{world}.es').write_text(f'@activity("{world}")\n', encoding='utf-8')
            (es / world / 'area.es').write_text(f'''@activity_bundle({bundle:#x})
{skiff} {group}

@startup()
script sc_area():
    {group}.arm()
    {group}.start()
    {group}.start()
''', encoding='utf-8')
            (t / f'{world}.json').write_text(json.dumps({'world': world, 'bundles': [{'bundle': bundle, 'rows': rows}]}), encoding='utf-8')
            (t / f'{world}.orders.json').write_text(json.dumps(
                {str(bundle): [{'typeIndex': 3, 'name': f'{group}._objective', 'tasks': tasks}]}), encoding='utf-8')
            for m in ({'type': 'hello', 'activity': world, 'tick_hz': 10, 'bundles_path': str(t / f'{world}.json')},
                      {'type': 'active_bundles', 'bundles': [bundle]}, {'type': 'start'}):
                rt.handle(m, [t / world])

        def after(seconds, *messages):
            """What went out for the ship (2) and its squad (0) on `messages` and in the `seconds` after them."""
            for m in messages:
                rt.handle({'bundle': bundle, 'type_index': 2, **m}, [])
            for _ in range(int(seconds * 10)):
                clock[0] += 1
                rt.handle({'type': 'tick', 'now': clock[0]}, [])
            self.assertEqual([m for m in said if m['type'] == 'error' or 'missing' in m], [])
            out = [(c['item']['typeIndex'], c['state']) for m in said if m['type'] == 'rows' for c in m['changes'] if c['item']['typeIndex'] in (0, 2)]
            said.clear()
            return out

        out = after(0.2)
        for trip in (1, 2):
            state = out[-1][1]
            self.assertEqual((state['placed'], state['incarnation'], 'drop' in state), (True, trip, False))
            script = state['commandScript']
            self.assertEqual([a['atom'] for a in script['atoms']], ['snap_to', 'ability', 'move_to', 'set_channel'])
            self.assertEqual(after(5), [], 'it flies')
            here = {'type': 'actor_state', 'generation': trip, 'pc': 4, 'failed': False}
            out = after(0.2, {**here, 'cookie': script['cookie']})
            self.assertEqual([(s['spawnMode'], s['task'], s['taskInfluencer'], s['wave']) for i, s in out if i == 0], [(3, 0, 6, trip - 1)])
            self.assertEqual(out[-1][1]['drop'], {'id': 1, 'squads': [{'bundle': bundle, 'typeId': 1, 'typeIndex': 0}]})
            drop = {'type': 'actor_drop_ack', 'drop_id': 1}
            self.assertEqual(after(0, {**drop, 'in_progress': True}), [])
            # the second time the game never says that it is done
            out = after(5, {**drop, 'in_progress': False}) if trip == 1 else after(17)
            self.assertEqual([s['spawnMode'] for i, s in out if i == 0], [2])
            script = out[-1][1]['commandScript']
            self.assertEqual([a['atom'] for a in script['atoms']], ['set_channel', 'move_to', 'move_to', 'ability'])
            # the game takes the ship away as it warps out, before the last order is over
            out = after(2.5, {**here, 'cookie': script['cookie'], 'pc': 3, 'failed': True})
            self.assertIn((2, {'placed': False, 'incarnation': trip}), out)

    # The area's patrol, whose groups an event asks to make room.
    PATROL = '@activity_bundle(0x5678)\nbool held = false\n\ndef make_room():\n    pass\n\ndef event_is_over():\n    pass\n'

    def test_the_patrol_makes_room_for_a_public_event(self):
        # The game has 40 enemies out at a time in an area, and the groups ask for more than that: some go while an event is on.
        world, patrol, own = 'ambient_made_up', 0x1234, REPO / 'ps4/scripts/56578/ambient_cosmo/es/ambient_cosmo'
        text = (own / 'ambient_cosmo' / 'bundle_34e80eed.es').read_text(encoding='utf-8')
        groups = {g: int(n) for n, g in re.findall(r'^ambient_cosmo_group_(\d) (\w+)$', text, re.M)}
        first, second, *_, near = groups
        names = [(f'{g}.{n}', t) for g in groups for n, t in (*((f'_squad[{i}]', 1) for i in range(groups[g])), ('_objective', 3), ('_trigger_volume', 58), ('_player_monitor', 28))]
        rows = [{'name': n, 'typeId': t, 'typeIndex': i} for i, (n, t) in enumerate(names)]
        event = '@activity_bundle(0x5678)\nencounter_handle bundle_34e80eed\n\n@startup()\nscript sc_event():\n    sleep(30)\n' \
                '    bundle_34e80eed.make_room()\n    sleep(150)\n    bundle_34e80eed.event_is_over()\n'
        said, out = [], {}
        rt = Runtime(said.append, lambda line: None)
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            es = t / world / 'es' / world
            (es / world).mkdir(parents=True)
            for f in own.glob('*_group_*.esu'):
                (es / f.name).write_bytes(f.read_bytes())
            (es / world / 'bundle_34e80eed.es').write_text(text.replace('@activity_bundle(0x34e80eed)', f'@activity_bundle({patrol:#x})'), encoding='utf-8')
            (es / world / 'an_event.es').write_text(event, encoding='utf-8')
            (es / f'{world}.es').write_text(f'@activity("{world}")\n', encoding='utf-8')
            (t / f'{world}.json').write_text(json.dumps({'world': world, 'bundles': [{'bundle': patrol, 'rows': rows}]}), encoding='utf-8')
            for m in ({'type': 'hello', 'activity': world, 'tick_hz': 10, 'bundles_path': str(t / f'{world}.json')},
                      {'type': 'active_bundles', 'bundles': [0x5678, patrol]}, {'type': 'start'},
                      {'type': 'player_monitor', 'bundle': patrol, 'type_index': dict((n, i) for i, (n, _) in enumerate(names))[f'{near}._player_monitor'], 'count': 1}):
                rt.handle(m, [t / world])
        seen, faded = {}, set()
        for now in range(1, 2001):
            rt.handle({'type': 'tick', 'now': now}, [])
            for c in [c for m in said if m['type'] == 'rows' for c in m['changes']]:
                if c['kind'] == 'squad' and c['state'].get('placedAt') is not None:
                    group = names[c['item']['typeIndex']][0].split('.')[0]
                    out[group] = c['state']['bodies']
                    if c['state'].get('temperaments') == [fnv1('temper_despawn')] and out[group]:
                        faded.add(group)
            self.assertEqual([m for m in said if m['type'] == 'error' or 'missing' in m], [])
            said.clear()
            seen[now] = {g for g, n in out.items() if n}
        self.assertEqual(seen[250], set(groups), 'all of them before it')
        self.assertEqual(faded, {g for g in groups if g not in (first, second, near)}, 'the others are told to fade away first')
        self.assertEqual(seen[400], {first, second, near}, 'the one with a player near it stays, and of the rest no more than make five squads')
        self.assertEqual(seen[1700], seen[400], 'nobody comes back while it is on')
        self.assertEqual(seen[1900], set(groups), 'and all of them after it')

    def event(self, crews, player=True, wait='5'):
        """ambient_cosmo's own extraction crews on made-up rows: what the event's objective was told, the lines that were said and the
        objects that went, when a player beats `crews` of them. The game answers the ship's orders and drops at once."""
        world, bundle, prefab = 'ambient_made_up', 0x1234, 'pf_event_dropship_multipoint_fallen'
        preset = ['announce', 'engage', 'update_wave_generic', 'ending_time_generic', 'complete_gold', 'complete_silver', 'complete_bronze',
                  'complete_failure', 'music1']
        site = [('sq_event_dropship_troops', 1), ('obj_event_dropship_pt', 3), ('o_event_dropship_beacon_pt', 4), ('o_event_fiction_device_temp', 4),
                ('cv_event_dropship_pt', 58), ('pt_event_dropship', 29), ('cps_dropship_point_enter', 56), ('cps_dropship_point_exit', 56),
                *((f'o_dropship_cov[{i}]', 4) for i in range(7))]
        names = [('pf_preset.po_event_dropship_multipoint', 32), *((f'pf_preset.seq_glimmer_{n}', 5) for n in preset), ('sq_event_dropship_pilot__pilot', 2),
                 ('o_ketch_intro', 4), ('seq_intro', 5), *((f'pf_skiffs[{i}].seq_dropship_skiff', 5) for i in range(7)),
                 *((f'pf_point[{p}].{n}', t) for p in range(3) for n, t in site)]
        rows = [{'name': f'{prefab}[0].{n}', 'typeId': t, 'typeIndex': i} for i, (n, t) in enumerate(names)]
        named = {i: n.split('.', 1)[-1] for i, (n, _) in enumerate(names)}
        said, now, due, beaten = [], 0, [], 0
        rt = Runtime(said.append, lambda line: None)
        with tempfile.TemporaryDirectory() as t, mock.patch.dict(os.environ, D1_SCRIPTHOST_EVENT_WAIT=wait):
            t = Path(t)
            es = t / world / 'es' / world
            (es / world).mkdir(parents=True)
            own = REPO / 'ps4/scripts/56578/ambient_cosmo/es/ambient_cosmo'
            for f in own.glob('*_event_crews_*.esu'):
                (es / f.name).write_bytes(f.read_bytes())
            text = (own / 'ambient_cosmo' / 'bundle_ed3c5b0a.es').read_text(encoding='utf-8')
            (es / world / 'area.es').write_text(text.replace('0xed3c5b0a', f'{bundle:#x}').replace('crews_3, 2>', 'crews_3, 1>'), encoding='utf-8')
            (es / world / 'bundle_d7f68da0.es').write_text(self.PATROL, encoding='utf-8')
            (es / f'{world}.es').write_text(f'@activity("{world}")\n', encoding='utf-8')
            (t / f'{world}.json').write_text(json.dumps({'world': world, 'bundles': [{'bundle': bundle, 'rows': rows}]}), encoding='utf-8')
            tasks = [{'name': fnv1(n), 'influencer': i} for i, n in ((1, 'exit'), (2, 'task'))]
            (t / f'{world}.orders.json').write_text(json.dumps(
                {str(bundle): [{'name': r['name'], 'typeIndex': r['typeIndex'], 'tasks': tasks} for r in rows if r['typeId'] == 3]}), encoding='utf-8')
            for m in ({'type': 'hello', 'activity': world, 'tick_hz': 10, 'bundles_path': str(t / f'{world}.json')},
                      {'type': 'active_bundles', 'bundles': [bundle, 0x5678]}, {'type': 'start'}):
                rt.handle(m, [t / world])
        objective, lines, gone, self.orders, self.moves = [], [], [], [], {}
        end = 4000
        while now < end:
            now += 1
            if objective and objective[-1]['state'] == 0:
                end = min(end, now + 50)    # the last drill is still on its way out
            for m in [m for at, m in due if at == now]:
                rt.handle({'bundle': bundle, **m}, [])
            rt.handle({'type': 'tick', 'now': now}, [])
            for c in [c for m in said if m['type'] == 'rows' for c in m['changes']]:
                kind, index, state = c['kind'], c['item']['typeIndex'], c['state']
                if kind == 'playerObjective':
                    objective.append({'now': now, **state})
                elif kind == 'sequence' and state.get('playing') and 'glimmer' in named[index]:
                    lines.append(named[index].replace('seq_glimmer_', ''))
                elif kind == 'object':
                    if not state['present'] and state['device']['position']:
                        gone.append((named[index], state['incarnation']))
                    if 'device' in state:
                        moves = self.moves.setdefault(names[index][0], [])
                        moves += [state['device']['position']] * (moves[-1:] != [state['device']['position']])
                elif kind == 'playerTrigger' and state['enabled'] and player:
                    due.append((now + 200, {'type': 'trigger', 'type_index': index}))
                elif kind == 'actor' and state['placed']:
                    if 'commandScript' in state:
                        script = state['commandScript']
                        due.append((now + 30, {'type': 'actor_state', 'type_index': index, 'generation': state['incarnation'], 'cookie': script['cookie'],
                                               'pc': len(script['atoms']), 'failed': False}))
                    if 'drop' in state:
                        due.append((now + 20, {'type': 'actor_drop_ack', 'type_index': index, 'drop_id': state['drop']['id'], 'in_progress': False}))
                if kind == 'squad' and state.get('bodies') and (state['task'], state['taskInfluencer']) != (self.orders or [None])[-1]:
                    self.orders.append((state['task'], state['taskInfluencer']))
                if kind == 'squad' and state.get('spawnMode') == 3:
                    self.assertEqual((state['bodies'], state['task']), (7, 1), 'a crew comes with the order to stay at its drill')
                    beaten += 1
                    alive = [(now + 25, 3)] + [(now + 400, 0)] * (beaten <= crews)
                    due += [(at, {'type': 'squad_alive', 'type_index': index, 'count': n}) for at, n in alive]
            self.assertEqual([m for m in said if m['type'] == 'error' or 'missing' in m], [])
            said.clear()
        return objective, lines, gone

    def test_the_extraction_crews_are_beaten_one_after_the_other_against_a_clock(self):
        objective, lines, gone = self.event(3)
        self.assertEqual([o['state'] for o in objective if o['state'] != 2][-2:], [3, 0], 'done, then off the screen')
        self.assertEqual((objective[0]['now'], objective[0]['state']), (50, 1), 'announced after the wait')
        done = objective[-2]
        self.assertEqual((done['tier'], done['progress']), (3, {'current': 3, 'total': 3}))
        clocks = [o['countdown']['duration'] for o in objective if o.get('countdown', {}).get('running')]
        self.assertEqual(clocks, [60.0, 90.0, 60.0, 60.0], 'a minute to get there, then each crew its own')
        self.assertEqual(lines, ['announce', 'engage', 'music1', 'update_wave_generic', 'update_wave_generic', 'complete_gold'])
        self.assertEqual([g for g in gone if g[0].endswith('device_temp')], [('o_event_fiction_device_temp', 2)] * 3, 'a drill goes with its crew')
        site = ['o_event_dropship_beacon_pt', 'o_event_fiction_device_temp', *(f'o_dropship_cov[{i}]' for i in range(7))]
        self.assertEqual([n for n, _ in gone if n in site], site * 3, 'and so does the cover around it')
        for point, way in enumerate((0.4, 0.4, 0.3)):
            told = [self.moves[f'pf_point[{point}].{n}'] for n in ('o_event_fiction_device_temp', 'o_dropship_cov[6]', 'o_event_dropship_beacon_pt')]
            self.assertEqual(told, [[0.2, way, 0], [way, 0], [1, 0]], 'as recorded, and back to rest for the next event')
        self.assertEqual(self.moves['o_ketch_intro'], [0.1, 0])
        self.assertEqual(self.orders, [(1, 2)], 'no crew was sent away')

    def test_an_extraction_crew_left_standing_ends_the_event_with_what_was_done(self):
        for crews, tier, line in ((2, 2, 'complete_silver'), (1, 1, 'complete_bronze'), (0, 0, 'complete_failure')):
            objective, lines, _ = self.event(crews)
            self.assertEqual((objective[-2]['state'], objective[-2]['tier']), (3 if tier else 4, tier))
            self.assertEqual(lines[-2:], ['ending_time_generic', line])
            self.assertEqual(self.orders, [(1, 2), (0, 1)], 'the crew that was left goes away')

    def test_an_event_nobody_comes_to_ends_without_a_result(self):
        objective, lines, _ = self.event(0, player=False)
        self.assertEqual(({o['state'] for o in objective}, lines), ({0, 1, 2}, ['announce']))
        self.assertFalse([o for o in objective if 'tier' in o])

    # Each kind of Warsat: whose scripts, the area whose events are played, and the name of the event's rows.
    WARSATS = {'2factions': ('ambient_cosmo', 'd2c22dcf', '34e80eed', 'pf_event_countdown_2factions'),
               'only_3': ('ambient_mars', 'c46e75ef', 'e41428a3', 'pf_event_countdown_dropship_only'),
               'drop_3': ('ambient_mars', '9f5429a5', '75179c09', 'pf_event_countdown_dropship'),
               'drop_one': ('ambient_moon', '9f5429a5', '75179c09', 'pf_event_countdown_dropship')}

    def warsat(self, inside, deploys=True, full=None, kind='2factions'):
        """A Warsat of ours (the one two factions fight over, or one of WARSATS) on made-up rows: its objective, the lines that were said, what
        its Warsat was told and each wave's bodies, when `inside(seconds)` players are in the circle that long after the Ghost went out and the game says after `full` seconds that the bar is."""
        area, events, patrol, prefab = self.WARSATS[kind]
        world, bundle, ghost, two = 'ambient_made_up', 0x1234, 0x77, kind == '2factions'
        lines = ['announce', 'start', 'engage', 'update_time', 'update_progress', 'ending_time', 'ending_progress', 'complete_gold',
                 'complete_silver', 'complete_bronze', 'complete_failure', 'music1']
        names = [('pf_preset.po_event_countdown', 32), ('pf_preset.seq_intro_behavior', 5), *((f'pf_preset.seq_warsat_{n}', 5) for n in lines),
                 *((f'pf_impact.seq_warsat_invis_impact{n}', 5) for n in range(1, 6)),
                 *((f'pf_point[{p}].cps_dropship_point_{n}', 56) for p in range(4) for n in ('enter', 'exit')),
                 *(((f'sq_dropship_{s}__pilot', 2) for s in 'ab') if two else ((f'pf_point[{p}].sq_event_dropship_pilot__pilot', 2) for p in range(3))),
                 *(((f'sq_side_{s}_wave[{i}]', 1) for s in 'ab' for i in range(4)) if two else ((f'sq_event_countdown_wave[{i}]', 1) for i in range(8))),
                 ('obj_event' if two else 'obj_event_enemy_enter', 3),
                 *((f'o_warsat_cover[{i}]', 4) for i in range(5)), ('o_event_countdown_object_spawner', 4), ('o_event_countdown_beacon', 4),
                 ('o_event_countdown_ghost', 4), ('pm_event_countdown_sudden_death', 28), ('tv_warsat_pre_engage', 58), ('pt_engagement_volume', 29)]
        rows = [{'name': f'{prefab}[0].{n}', 'typeId': t, 'typeIndex': i} for i, (n, t) in enumerate(names)]
        at = {n: i for i, (n, _) in enumerate(names)}
        orders = 'obj_event' if two else 'obj_event_enemy_enter'
        said, now, due, out = [], 0, [], None
        rt = Runtime(said.append, lambda line: None)
        with tempfile.TemporaryDirectory() as t, mock.patch.dict(os.environ, D1_SCRIPTHOST_EVENT_WAIT='5'):
            t = Path(t)
            es = t / world / 'es' / world
            (es / world).mkdir(parents=True)
            scripts = REPO / 'ps4/scripts/56578'
            own = scripts / area / 'es' / area
            for f in own.glob('*_event_warsat_*.esu'):
                (es / f.name).write_bytes(f.read_bytes())
            home = 'ambient_mars' if kind == 'drop_one' else area
            text = (scripts / home / 'es' / home / home / f'bundle_{events}.es').read_text(encoding='utf-8')
            if kind == 'drop_one':      # its own area has the crews as well: it takes the place of the one on Mars, with a way for each of its ships
                point = f'{prefab}[0].pf_point'
                ways = ''.join(f'    {point}[{n}].comes_from({point}[{n}].cps_dropship_point_enter, 0, {turns})\n' for n, turns in ((1, 'false'), (2, 'true')))
                text = text.replace('ambient_mars_event_warsat_drop_3', 'ambient_moon_event_warsat_drop_one')
                text = text.replace(f'    {point}[2].comes_short()\n', f'{ways}    {prefab}[0].ships(1, 2)\n')
            (es / world / 'area.es').write_text(text.replace(f'0x{events}', f'{bundle:#x}'), encoding='utf-8')
            (es / world / f'bundle_{patrol}.es').write_text(self.PATROL, encoding='utf-8')
            (es / f'{world}.es').write_text(f'@activity("{world}")\n', encoding='utf-8')
            (t / f'{world}.json').write_text(json.dumps({'world': world, 'bundles': [{'bundle': bundle, 'rows': rows}]}), encoding='utf-8')
            names_of_tasks = [fnv1(n) for n in ('tsk_center_a', 'tsk_center_b', 'tsk_exit_a', 'tsk_exit_b')] if two else [0x4A8F6E4D, fnv1('inner')]
            tasks = [{'name': n, 'influencer': i} for i, n in enumerate(names_of_tasks)]
            (t / f'{world}.orders.json').write_text(json.dumps(
                {str(bundle): [{'name': rows[at[orders]]['name'], 'typeIndex': at[orders], 'tasks': tasks}]}), encoding='utf-8')
            (t / f'{world}.ids.json').write_text(json.dumps({f'{ghost:#x}': [[bundle, at['o_event_countdown_ghost']]]}), encoding='utf-8')
            for m in ({'type': 'hello', 'activity': world, 'tick_hz': 10, 'bundles_path': str(t / f'{world}.json')},
                      {'type': 'active_bundles', 'bundles': [bundle, 0x5678]}, {'type': 'start'}):
                rt.handle(m, [t / world])
        objective, lines, moves, waves, end = [], [], [], [], 6000
        self.squads, self.on_foot, came = [], [], set()
        while now < end:
            now += 1
            if objective and objective[-1]['state'] == 0:
                end = min(end, now + 45)        # its objects are gone, the next one has not come
            for m in [m for tick, m in due if tick == now]:
                rt.handle({'bundle': bundle, **m}, [])
            if out is not None:
                rt.handle({'type': 'player_monitor', 'bundle': bundle, 'type_index': at['pm_event_countdown_sudden_death'], 'count': inside((now - out) / 10)}, [])
            rt.handle({'type': 'tick', 'now': now}, [])
            for c in [c for m in said if m['type'] == 'rows' for c in m['changes']]:
                what, index, state = c['kind'], c['item']['typeIndex'], c['state']
                name = names[index][0]
                if what == 'playerObjective':
                    objective.append({'now': now, **state})
                elif what == 'sequence' and state.get('playing') and 'seq_warsat_' in name and 'impact' not in name:
                    lines.append(name.split('seq_warsat_')[1])
                elif name == 'o_event_countdown_object_spawner' and 'device' in state:
                    if (state['present'], state['device']['position']) not in moves:
                        self.assertEqual(state['capturable']['locked'], state['device']['position'] == 0.1 or not deploys, 'open once a Ghost is deployed')
                    if (state['present'], state['device']['position']) not in moves[-1:]:
                        moves.append((state['present'], state['device']['position']))
                    if state['device']['position'] == 0.2 and full is not None:
                        sense = {'locked': False, 'lockStamp': 0, 'owner': -1, 'progressTenths': 10}
                        due += [(now + 100, {'type': 'capturable', 'type_index': index, 'sense': {**sense, 'resetStamp': 0}}),      # of before the reset
                                (now + 10 * full, {'type': 'capturable', 'type_index': index, 'sense': {**sense, 'resetStamp': state['capturable']['resetStamp']}})]
                elif name == 'o_event_countdown_ghost' and (state.get('interactable') or {}).get('enabled') and state['present'] and deploys:
                    due += [(now + 50, {'type': 'interaction', 'names': [0x99]}), (now + 100, {'type': 'interaction', 'names': [ghost]})]    # a chest first
                    out = now + 100
                elif what == 'actor' and state['placed']:
                    script, drop = state.get('commandScript'), state.get('drop')
                    if script:
                        due.append((now + 30, {'type': 'actor_state', 'type_index': index, 'generation': state['incarnation'], 'cookie': script['cookie'],
                                               'pc': len(script['atoms']), 'failed': False}))
                    if drop:
                        due.append((now + 20, {'type': 'actor_drop_ack', 'type_index': index, 'drop_id': drop['id'], 'in_progress': False}))
                elif what == 'squad' and state.get('placedAt') is not None:
                    self.squads.append((now, name, state['bodies'], state.get('temperaments', [])))
                if what == 'squad' and state.get('bodies') and (name, state['placedAt']) not in came:
                    came.add((name, state['placedAt']))
                    if state.get('spawnMode') != 3:
                        self.on_foot.append(len(waves))
                    waves.append((now, name[8:].replace('_wave', '') if two else int(name[-2]), state['bodies'], state['task']))
                    due += [(now + 25, {'type': 'squad_alive', 'type_index': index, 'count': 6}), (now + 180, {'type': 'squad_alive', 'type_index': index, 'count': 0})]
            self.assertEqual([m for m in said if m['type'] == 'error' or 'missing' in m], [])
            said.clear()
        taken = [n for n in rt.natives.values() if getattr(n, 'taken_at', None) is not None]
        self.taken = {n.name.split('].', 1)[1]: n.m_held_down(1) for n in taken}
        return objective, lines, moves, waves

    def test_only_a_public_events_marker_goes_without_a_known_place(self):
        rt = Runtime(lambda m: None, lambda line: None)
        rt.nav_places = {(0x1234, 7): [1.5, -2.5, 3]}
        objective = PlayerObjective(rt, 0x1234, 'po', (32, 0))
        point, thing = Row(rt, 0x1234, 'ap', (44, 7)), Object(rt, 0x1234, 'o', (4, 7))
        placed = {}
        for rt.activity in ('mission_made_up', 'ambient_made_up'):
            for on in (point, thing):
                objective.m_nav_point_activate(on)
                self.assertEqual(objective.nav[0]['ref'], on.ref())
                placed[rt.activity[:7], on.name] = 'x' in objective.nav[0]
        self.assertEqual(placed, {('mission', 'ap'): True, ('mission', 'o'): True, ('ambient', 'ap'): True, ('ambient', 'o'): False})

    def test_a_warsat_is_defended_by_whoever_stands_in_its_circle(self):
        # Two players; nobody for 20 s in the middle. The game says when the bar is full, and that ends it.
        objective, lines, moves, waves = self.warsat(lambda s: 0 if 30 <= s < 50 else 2, full=138)
        clocks = [o['countdown']['duration'] for o in objective if o.get('countdown', {}).get('running')]
        self.assertEqual(sorted(set(clocks)), [60.0, 240.0], 'a minute to deploy the Ghost, then four')
        engaged = next(o['now'] for o in objective if o.get('progressItem', {}).get('typeId') == 4)
        self.assertEqual(next(o['now'] for o in objective if o['state'] == 3) - engaged, 1380)
        self.assertEqual((objective[-2]['state'], objective[-2]['tier'], objective[-1]['state']), (3, 3, 0))
        self.assertEqual(lines, ['announce', 'start', 'engage', 'music1', 'update_progress', 'ending_progress', 'complete_gold'])
        self.assertEqual(moves, [(True, 0.1), (True, 0.2), (True, 0.3), (False, 0.3), (False, 0.0)], 'as recorded, and back to rest for the next one')
        self.assertEqual([w[1:] for w in waves[:4]], [('a[0]', 4, 0), ('b[0]', 4, 1), ('a[1]', 4, 0), ('b[1]', 4, 1)], 'both sides, each to its own place')
        self.assertGreaterEqual(min(b[0] - a[0] for a, b in zip(waves, waves[1:])), 50, 'and never both at once')
        self.assertIn('a[0]', [w[1] for w in waves[4:]], 'after the third wave the first comes again')
        # What still stands when it is over goes with it: it is told to fade away, and then no one is asked for any more, by a row that says so.
        over, everyone = engaged + 1380, {f'sq_side_{s}_wave[{i}]' for s in 'ab' for i in range(3)}
        self.assertEqual({(name, bodies > 0) for now, name, bodies, told in self.squads if told == [0x1FFF4789] and now == over}, {(n, True) for n in everyone})
        self.assertEqual({name: bodies for _, name, bodies, _ in self.squads}, dict.fromkeys(everyone, 0))
        self.assertEqual({now for now, *_ in self.squads if now >= over}, {over, over + 60})
        self.assertEqual(self.taken, dict.fromkeys(everyone, True), 'and a script that waits for one it took away waits for nothing')

    def test_a_warsat_of_one_faction_brings_its_waves_by_ship_and_on_foot(self):
        for kind, count, foot in (('only_3', 8, False), ('drop_3', 8, True), ('drop_one', 6, True)):
            with self.subTest(kind):
                objective, lines, moves, waves = self.warsat(lambda s: 1, full=220, kind=kind)
                self.assertEqual((objective[-2]['state'], objective[-2]['tier'], objective[-1]['state'], lines[-1]), (3, 3, 0, 'complete_gold'))
                self.assertEqual(sorted({o['countdown']['duration'] for o in objective if o.get('countdown', {}).get('running')}), [60.0, 240.0])
                self.assertEqual(moves, [(True, 0.1), (True, 0.2), (True, 0.3), (False, 0.3), (False, 0.0)])
                self.assertGreater(len(waves), count, 'and the first comes again')
                self.assertEqual([w[1:3] for w in waves], [(i % count, 6) for i in range(len(waves))], 'one after the other')
                self.assertEqual({w[3] for w in waves}, {int(kind == 'drop_one')}, 'each to the place its orders name')
                self.assertEqual(self.on_foot, list(range(0, len(waves), 2)) if foot else [], 'every second one by ship, or all of them')
                self.assertEqual({name: bodies for _, name, bodies, _ in self.squads}, {f'sq_event_countdown_wave[{i}]': 0 for i in range(count)}, 'nobody stays')

    def test_a_warsat_whose_time_runs_out_pays_for_what_the_bar_has(self):
        for alone, tier, line in ((130, 2, 'complete_silver'), (60, 1, 'complete_bronze'), (0, 0, 'complete_failure')):
            objective, lines, _, _ = self.warsat(lambda s, alone=alone: int(s < alone))
            self.assertEqual((objective[-2]['state'], objective[-2]['tier']), (3 if tier else 4, tier))
            self.assertEqual((lines[-1], 'ending_time' in lines), (line, True))

    def test_a_warsat_whose_full_bar_is_never_reported_ends_by_our_own_count(self):
        objective, lines, _, _ = self.warsat(lambda s: 3)
        self.assertEqual((objective[-2]['state'], objective[-2]['tier'], lines[-1]), (3, 3, 'complete_gold'))

    def test_a_warsat_nobody_deploys_a_ghost_at_goes_without_a_result(self):
        objective, lines, moves, waves = self.warsat(lambda s: 1, deploys=False)
        self.assertEqual(({o['state'] for o in objective}, lines, waves), ({0, 1, 2}, ['announce', 'start'], []))
        self.assertEqual(moves[:2], [(True, 0.1), (True, 0.3)])

    def walker(self, health, came=True):
        """ambient_moon's own Walker on made-up rows: its objective, the lines that were said, what the seat was told and each squad's
        last orders, when the Walker's health goes to `health` in steps over two minutes (0: it falls)."""
        world, bundle, prefab = 'ambient_made_up', 0x1234, 'pf_event_tank_drop'
        lines = ['announce_generic', 'engage', 'update_health', 'ending_time', 'ending_health', 'complete_gold_generic', 'complete_silver_generic',
                 'complete_bronze_generic', 'complete_failure_generic', 'music1']
        squads = ['sq_tank', 'sq_tank_minions', 'sq_tank_fodder', 'sq_tank_fodder_hard']
        names = [('pf_preset.po_event_tank', 32), ('pf_preset.seq_intro_behavior', 5), *((f'pf_preset.seq_tank_{n}', 5) for n in lines),
                 *((f'pf_skiffs[{i}].seq_dropship_skiff', 5) for i in range(7)), *((n, 1) for n in squads), ('obj_tank', 3),
                 *((n, 2) for n in ('sq_tank__tank', 'sq_tank_dropship__pilot', 'sq_fodder_dropship__pilot')), ('dropship_passenger', 37),
                 *((n, 4) for n in ('o_ketch_intro', 'o_event_fiction_device_temp', 'o_event_dropship_beacon_pt', *(f'o_dropship_cov[{i}]' for i in range(4)))),
                 ('tv_engagement', 58), ('pt_engagement', 29),
                 *((f'ps_{n}', 56) for n in ('tank_dropship_enter', 'tank_dropship_exit', *(f'fodder_dropship_{w}_{k}' for w in ('enter', 'exit') for k in ('initial', 'reinforce'))))]
        rows = [{'name': f'{prefab}[0].{n}', 'typeId': t, 'typeIndex': i} for i, (n, t) in enumerate(names)]
        at = {n: i for i, (n, _) in enumerate(names)}
        said, now, due = [], 0, []
        rt = Runtime(said.append, lambda line: None)
        with tempfile.TemporaryDirectory() as t, mock.patch.dict(os.environ, D1_SCRIPTHOST_EVENT_WAIT='5'):
            t = Path(t)
            es = t / world / 'es' / world
            (es / world).mkdir(parents=True)
            own = REPO / 'ps4/scripts/56578/ambient_cosmo/es/ambient_cosmo'
            for f in (*own.glob('*_event_walker*.esu'), own / 'ambient_cosmo_event_crews_skiff.esu'):
                (es / f.name).write_bytes(f.read_bytes())
            text = (own / 'ambient_cosmo' / 'bundle_7c2845cf.es').read_text(encoding='utf-8')
            text = re.sub(r' +sleep\(next_event\)\n +bundle_\w+\.make_room\(\)\n +pf_event_tank_drop\[[12]\]\.run\(\)\n +bundle_\w+\.event_is_over\(\)\n', '', text)
            (es / world / 'area.es').write_text(text.replace('0x7c2845cf', f'{bundle:#x}').replace('walker, 3>', 'walker, 1>'), encoding='utf-8')
            (es / world / 'bundle_eb6a66ed.es').write_text(self.PATROL, encoding='utf-8')
            (es / f'{world}.es').write_text(f'@activity("{world}")\n', encoding='utf-8')
            (t / f'{world}.json').write_text(json.dumps({'world': world, 'bundles': [{'bundle': bundle, 'rows': rows}]}), encoding='utf-8')
            tasks = [{'name': fnv1(n), 'influencer': i + 1} for i, n in enumerate(('retreat_task', 'fodder_task', 'tank_task'))]
            (t / f'{world}.orders.json').write_text(json.dumps(
                {str(bundle): [{'name': f'{prefab}[0].obj_tank', 'typeIndex': at['obj_tank'], 'tasks': tasks}]}), encoding='utf-8')
            for m in ({'type': 'hello', 'activity': world, 'tick_hz': 10, 'bundles_path': str(t / f'{world}.json')},
                      {'type': 'active_bundles', 'bundles': [bundle, 0x5678]}, {'type': 'start'}):
                rt.handle(m, [t / world])
        objective, lines, seat, orders, drops = [], [], [], {}, []
        while now < 5000 and not (objective and objective[-1]['state'] == 0):
            now += 1
            for m in [m for tick, m in due if tick == now]:
                rt.handle({'bundle': bundle, **m}, [])
            rt.handle({'type': 'tick', 'now': now}, [])
            for c in [c for m in said if m['type'] == 'rows' for c in m['changes']]:
                kind, index, state = c['kind'], c['item']['typeIndex'], c['state']
                name = names[index][0]
                if kind == 'playerObjective':
                    objective.append({'now': now, **state})
                elif kind == 'sequence' and state.get('playing') and 'seq_tank_' in name:
                    lines.append(name.split('seq_tank_')[1])
                elif kind == 'passenger':
                    seat.append((now, state['passenger'] and names[state['passenger']['typeIndex']][0]))
                elif kind == 'playerTrigger' and state['enabled'] and came:
                    due.append((now + 100, {'type': 'trigger', 'type_index': index}))
                elif kind == 'actor' and state['placed']:
                    script, drop = state.get('commandScript'), state.get('drop')
                    if script:
                        due.append((now + 60, {'type': 'actor_state', 'type_index': index, 'generation': state['incarnation'], 'cookie': script['cookie'],
                                               'pc': len(script['atoms']), 'failed': False}))
                    if drop:
                        due.append((now + 20, {'type': 'actor_drop_ack', 'type_index': index, 'drop_id': drop['id'], 'in_progress': False}))
                    if name == 'sq_tank__tank' and not drop:
                        due.append((now + 10, {'type': 'squad_alive', 'type_index': at['sq_tank'], 'count': 1}))
                        steps = [1 - (1 - health) * k / 10 for k in range(1, 11)] if came else []
                        due += [(now + 200 + 100 * k, {'type': 'actor_health', 'type_index': index, 'fraction': f}) for k, f in enumerate(steps) if f > 0]
                        # its squad's count blinks while it stands, as it did in the game; its own health says when it falls
                        due += [(now + 300 + 5 * k, {'type': 'squad_alive', 'type_index': at['sq_tank'], 'count': k}) for k in (0, 1)]
                        due += [(now + 1100, {'type': 'actor_health', 'type_index': index, 'fraction': 0})] * (came and health == 0)
                elif kind == 'squad' and state.get('placedAt') is not None:
                    orders[name] = {k: state.get(k) for k in ('task', 'bodies', 'roster', 'temperaments')}
                if kind == 'squad' and state.get('spawnMode') == 3:
                    drops.append((name, state['bodies']))
                    due += [(now + 25, {'type': 'squad_alive', 'type_index': index, 'count': 3}), (now + 250, {'type': 'squad_alive', 'type_index': index, 'count': 0})]
            self.assertEqual([m for m in said if m['type'] == 'error' or 'missing' in m], [])
            said.clear()
        return objective, lines, seat, orders, drops

    def test_a_walker_comes_under_its_skiff_and_is_worth_gold_when_it_falls_in_time(self):
        objective, lines, seat, orders, drops = self.walker(0)
        self.assertEqual([who for _, who in seat], ['sq_tank__tank', None], 'it rides from the start, and is let go')
        self.assertGreaterEqual(seat[1][0] - seat[0][0], 60, 'once the Skiff is there')
        shown = next(o for o in objective if o['state'] == 2)
        self.assertFalse('progress' in shown or 'progressItem' in shown, 'no counter: its content has none')
        self.assertEqual([p['ref']['typeId'] for p in shown['navPoints']], [4], 'its marker hangs on the beacon at the drill')
        self.assertEqual(objective[-2]['navPoints'], [], 'until it is over')
        self.assertEqual({o['countdown']['duration'] for o in objective if 'countdown' in o}, {300.0})
        self.assertEqual((objective[-2]['state'], objective[-2]['tier'], objective[-1]['state']), (3, 3, 0))
        self.assertEqual(lines, ['announce_generic', 'engage', 'music1', 'update_health', 'ending_health', 'complete_gold_generic'], 'in the recorded order')
        self.assertEqual(drops[0], ('sq_tank_fodder', 6))
        self.assertEqual([n for n, _ in drops].count('sq_tank_minions'), 2, 'its Shanks come out of it twice')
        self.assertEqual({n: o['bodies'] for n, o in orders.items() if n != 'sq_tank'}, dict.fromkeys(('sq_tank_minions', 'sq_tank_fodder', 'sq_tank_fodder_hard'), 0))
        self.assertEqual(orders['sq_tank'], {'task': 2, 'bodies': None, 'roster': [0], 'temperaments': None}, 'the squad has no body but its member')

    def test_a_walker_that_is_not_beaten_in_time_leaves_and_pays_for_what_it_lost(self):
        for health, tier, line in ((0.1, 2, 'complete_silver_generic'), (0.8, 1, 'complete_bronze_generic')):
            objective, lines, _, orders, _ = self.walker(health)
            self.assertEqual((objective[-2]['state'], objective[-2]['tier']), (3, tier))
            self.assertEqual(lines[-1], line)
            self.assertEqual({o['task'] for o in orders.values()}, {0}, 'everybody is told to retreat')
        objective, lines, _, _, _ = self.walker(1, came=False)
        self.assertEqual((lines, [o for o in objective if 'tier' in o]), (['announce_generic'], []), 'nobody came: no result')

    def test_an_objectives_countdown_stands_until_it_is_started_and_can_be_paused(self):
        rt = Runtime(lambda m: None, lambda line: None)
        po = PlayerObjective(rt, 7, 'po', (32, 0))
        self.assertEqual((po.m_timer_get_current(), po.m_timer_is_complete()), (0, False), 'none yet')
        at = lambda now: (setattr(rt, 'now', now), po.m_timer_get_current())[1]
        po.m_timer_activate(10)
        self.assertEqual(at(50), 10)
        po.m_timer_start()
        self.assertEqual((at(80), po.m_timer_is_complete()), (7, False))
        po.m_timer_pause()
        self.assertEqual(at(900), 7)
        self.assertEqual(rt.changes[-1]['state']['countdown'], {'at': 80, 'duration': 10.0, 'remaining': 7.0, 'running': False})
        po.m_timer_start()
        self.assertEqual((at(1000), po.m_timer_is_complete()), (0, True))
        po.m_timer_clear()
        self.assertNotIn('countdown', rt.changes[-1]['state'])

    def test_a_patrols_squad_is_told_its_temperaments_while_it_is_out(self):
        rt = Runtime(lambda m: None, lambda line: None)
        rt.activity, squad = 'ambient_made_up', Squad(rt, 7, 'sq_a', (1, 0))
        told = lambda: [c['state'].get('temperaments') for c in rt.changes]
        squad.m_activate_temperament('temper_despawn')
        self.assertEqual(told(), [], 'nobody is out')
        squad.m_place()
        squad.m_activate_temperament('0x1FFF4789')     # the same one, by its hash
        self.assertEqual(told(), [[0x1FFF4789]])
        wave = squad.wave
        squad.m_deactivate_temperament('temper_despawn')
        self.assertEqual((told()[-1], squad.wave), (None, wave), 'and it is still the same wave')
        rt.activity = 'a_mission'
        squad.m_activate_temperament('temper_despawn')
        self.assertEqual(squad.temperaments, [], "a mission's are not sent")

    def test_a_ship_of_the_warsats_can_come_straight_down_at_another_place(self):
        text = (REPO / 'ps4/scripts/56578/ambient_cosmo/es/ambient_cosmo/ambient_cosmo_event_warsat_ship_above.esu').read_text(encoding='utf-8')
        elsewhere = text[text.index('command_script cs_comes_down_at'):text.index('command_script cs_leaves')]
        self.assertLess(elsewhere.index('snap_to(way, marker)'), elsewhere.index('enter_90'))
        self.assertNotIn('move_to', text[text.index('command_script cs_leaves'):text.index('def flying')], 'its own way out is somewhere else')

    def test_two_squads_let_out_at_once_are_one_drop(self):
        rt = Runtime(lambda m: None, lambda line: None)
        ship = Actor(rt, 7, 'sq_ship__pilot', (2, 3))
        a, b = (Squad(rt, 7, n, (1, i)) for i, n in enumerate(('sq_a', 'sq_b')))
        drops = lambda: [(c['state']['drop']['id'], len(c['state']['drop']['squads'])) for c in rt.changes if 'drop' in c['state']]
        ship.m_place()
        ship.m_drop_squad(a)
        ship.m_drop_squad(b)
        self.assertEqual(drops(), [(1, 2)], 'the client takes a drop by its number: never half of one')
        rt.changes = []
        rt.tick += 1
        ship.m_drop_squad(a)
        self.assertEqual(drops(), [(2, 1)])
        self.assertEqual([s.spawn_mode for s in (a, b)], [3, 2], 'the one before is over')

    def test_a_world_folder_overlays_only_its_own_files(self):
        with tempfile.TemporaryDirectory() as t:
            base, over = Path(t) / 'base', Path(t) / 'over' / 'w'
            for d, names in ((base / 'w' / 'es' / 'w', ('a.es', 'b.es')), (over / 'es' / 'w', ('b.es',))):
                d.mkdir(parents=True)
                for n in names:
                    (d / n).write_text('# empty\n', encoding='utf-8')
            rt = Runtime(lambda m: None, lambda line: None)
            rt.load([str(over), str(base)], 'w', None)
            loaded = sorted(Path(m.path).relative_to(t).as_posix() for m in rt.all_mods)
        self.assertEqual(loaded, ['base/w/es/w/a.es', 'over/w/es/w/b.es'])

    def test_only_a_patrols_scripts_have_their_user_import_run(self):
        for activity, bound in (('patrol_x', True), ('mission_x', False)):
            with tempfile.TemporaryDirectory() as t:
                (Path(t) / activity / 'es' / activity).mkdir(parents=True)
                (Path(t) / activity / 'es' / activity / f'{activity}.es').write_text(
                    f'@activity("{activity}")\n\n'
                    'bool bound = false\ndef user_import():\n    bound = true\n', encoding='utf-8')
                rt = Runtime(lambda m: None, lambda line: None)
                rt.handle({'type': 'hello', 'proto': 1, 'build': '56578', 'activity': activity, 'tick_hz': 10}, [str(Path(t) / activity)])
                rt.handle({'type': 'start'}, [])
                self.assertEqual(rt.root.fields['bound'], bound, activity)

    def test_devils_lair_plays_to_its_end_against_a_simulated_game(self):
        bundles = os.environ.get('D1_BUNDLES_DIR')
        port = os.environ.get('D1_DEVILS_LAIR_SCRIPTS')
        export = Path(bundles) / 'cosmo_portal_1.json' if bundles else None
        if export is None or not export.is_file() or not port or not Path(port).is_dir():
            self.skipTest('needs D1_BUNDLES_DIR with cosmo_portal_1.json (a content export made from your own game files) '
                          'and D1_DEVILS_LAIR_SCRIPTS (the strike_starfish port made with port.py, kept outside the repository)')
        import simgame
        rt, events, _ = simgame.run([port], 'cosmo_portal_1', str(export))
        phases = [e[2] for e in events if e[1] == 'phase']
        self.assertIn('phase07', ' '.join(map(str, phases)), phases)
        self.assertIn('activity_complete', [e[1] for e in events])
        self.assertTrue(any(e[1] == 'dropped' for e in events), 'the Walker is dropped from its skiff')


if __name__ == '__main__':
    unittest.main()
