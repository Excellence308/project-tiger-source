# SPDX-License-Identifier: GPL-2.0-or-later
"""ps4/hosting/d1-status-push: what it tells about missions. Totals only, no group under 3 players, and an update that made a mission harder."""
import importlib.machinery
import importlib.util
import json
from pathlib import Path
import sys
import unittest

HOSTING = Path(__file__).resolve().parents[1] / 'ps4' / 'hosting'
DAY = 86400
T0 = 1798200000   # some second in December 2026


def load():
    sys.path.insert(0, str(HOSTING))
    dont, sys.dont_write_bytecode = sys.dont_write_bytecode, True
    try:
        loader = importlib.machinery.SourceFileLoader('d1_status_push', str(HOSTING / 'd1-status-push'))
        mod = importlib.util.module_from_spec(importlib.util.spec_from_loader('d1_status_push', loader))
        loader.exec_module(mod)
        return mod
    finally:
        sys.dont_write_bytecode = dont
        sys.path.remove(str(HOSTING))


push = load()


def run(who, outcome='finished', session='s1', **more):
    return {'group': 'together', 'session': session, 'player': f'Name{who}', 'account': f'0xd1{who}', 'lab': False, 'activity': 1, 'world': 'act_one',
            'start': T0 + 777, 'end': T0 + 1777, 'phase': 2, 'phase_name': 'boss', 'in_step': 300, 'outcome': outcome, 'waits': '', **more}


def rows(runs, releases=None, built=None, current='aaaaaaa', now=T0 + DAY):
    return push.missions(runs, {1: 'One', 2: 'Two'}, releases or {('together', 's1'): ('aaaaaaa', T0)}, built or {}, now, current)


class Totals(unittest.TestCase):
    def test_nothing_about_a_player_or_a_single_run_leaves(self):
        text = json.dumps(rows([run(n) for n in range(4)] + [run(n, 'stuck') for n in range(4)]))
        for private in ('Name', '0xd1', 'together', 's1', str(T0 + 777), str(T0 + 1777)):
            self.assertNotIn(private, text)

    def test_a_group_under_three_players_is_not_counted_out_loud(self):
        self.assertEqual(rows([run(1)] * 9 + [run(2)] * 9), [], 'two players: no row at all')
        one, = rows([run(1), run(2), run(3, 'stuck'), run(3, 'stuck'), run(4, 'left', in_step=5)])
        self.assertEqual([one[k] for k in ('started', 'finished', 'stopped', 'step', 'proven')], [5, None, None, None, None])
        one, = rows([run(n, 'stuck') for n in range(3)])
        self.assertEqual([one[k] for k in ('started', 'finished', 'stopped')], [3, 0, 3], 'nobody is not a small group')
        self.assertEqual(one['step'], {'n': 2, 'name': 'boss', 'stopped': 3})

    def test_the_running_version_only_when_the_rest_hides_nobody(self):
        sets = {('together', 's1'): ('aaaaaaa', T0), ('together', 's2'): ('bbbbbbb', T0 + 50)}
        new = [run(n, session='s2') for n in range(3)]
        self.assertEqual(rows(new + [run(n) for n in range(3)], sets, current='bbbbbbb')[0]['live']['finished'], 3)
        self.assertNotIn('live', rows(new + [run(1)], sets, current='bbbbbbb')[0])

    def test_lab_running_and_unknown_runs_do_not_count(self):
        self.assertEqual(rows([run(n, lab=True) for n in range(5)] + [run(n, 'running') for n in range(5)] + [run(n, activity=99) for n in range(5)]), [])

    def test_proven_is_the_day_three_players_finished_builds_from(self):
        sets = {('together', s): (s * 7, T0 + i * DAY) for i, s in enumerate('abc')}
        runs = [run(1, session='c'), run(1, session='c'), run(2, session='b'), run(3, session='a')]
        built = {'aaaaaaa': '2026-12-01', 'bbbbbbb': '2026-12-02', 'ccccccc': '2026-12-03'}
        self.assertEqual(rows(runs, sets, built)[0]['proven'], '2026-12-01', 'one player twice is one player')
        self.assertEqual(rows(runs, sets)[0]['proven'], push.utc(T0 - DAY)[:10], 'a build no longer kept: the day before it ran')


class Drop(unittest.TestCase):
    SETS = {('together', s): (s * 7, T0 + i * DAY) for i, s in enumerate('abc')}

    def drop(self, *parts, now=T0 + 3 * DAY):
        runs = [run(i % 5, 'finished' if i < good else 'stuck', s, start=T0 + k * DAY + i) for k, (s, good, n) in enumerate(parts) for i in range(n)]
        return rows(runs, self.SETS, now=now)[0]['drop']

    def test_names_the_update_and_the_step(self):
        self.assertEqual(self.drop(('a', 9, 10), ('b', 9, 10), ('c', 1, 9)), {'sha': 'ccccccc', 'before': 90, 'after': 11, 'step': {'n': 2, 'name': 'boss', 'stopped': 8}})
        self.assertEqual(self.drop(('a', 20, 20), ('b', 5, 5), ('c', 1, 9))['sha'], 'ccccccc', 'not the update before it')

    def test_quiet_without_a_clear_drop(self):
        for why, parts in {'a few unlucky runs': (('a', 9, 10), ('c', 2, 4)), 'hard before too': (('a', 3, 10), ('c', 0, 9)), 'too few before': (('a', 5, 5), ('c', 0, 9)),
                           'put right by the next update': (('a', 10, 10), ('b', 0, 9), ('c', 5, 5))}.items():
            self.assertIsNone(self.drop(*parts), why)
        self.assertIsNone(self.drop(('a', 10, 10), ('b', 0, 9), now=T0 + 9 * DAY), 'an old update')


if __name__ == '__main__':
    unittest.main()
