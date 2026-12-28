# SPDX-License-Identifier: GPL-2.0-or-later
"""Who begins where, and who gets the next body (lab/crucible-bots/bodylab/brain.py): the two rules alone, without a game."""
import math
import random
import sys
import unittest
from pathlib import Path
from unittest import mock

BODYLAB = Path(__file__).resolve().parents[1] / 'lab' / 'crucible-bots' / 'bodylab'
with mock.patch.object(sys, 'path', [str(BODYLAB), *sys.path]):
    import brain


def sides(i):
    return i % 2


class InTheWay(unittest.TestCase):
    def test_at_spawn_points_of_their_own_everybody_stays(self):
        places = {i: (40.0 * i, 0.0, 0.0) for i in range(12)}
        self.assertEqual(brain.in_the_way(places, sides), [])

    def test_a_team_may_begin_together(self):
        places = {0: (0, 0, 0), 2: (2, 0, 0), 4: (0, 2, 0), 1: (90, 0, 0), 3: (92, 0, 0)}
        self.assertEqual(brain.in_the_way(places, sides), [])

    def test_not_beside_an_enemy_and_not_in_a_teammate(self):
        places = {0: (0, 0, 0), 1: (14, 0, 0), 2: (1, 0, 0), 3: (90, 0, 0), 4: (100, 0, 0), 5: (16, 0, 0)}
        self.assertEqual(brain.in_the_way(places, sides), [1, 2, 4])

    def test_all_in_one_spot(self):
        """What the drop was made for: every bot built on you."""
        self.assertEqual(brain.in_the_way({i: (5.0, 5.0, 0.0) for i in range(12)}, sides), list(range(1, 12)))

    def test_you_stay_and_who_has_no_body_is_in_nobodys_way(self):
        self.assertEqual(brain.in_the_way({0: (0, 0, 0), 1: None, 3: (1, 0, 0)}, sides), [3])
        self.assertEqual(brain.in_the_way({0: None, 1: (0, 0, 0), 2: (0, 0, 0)}, sides), [2])

    def test_who_stays_is_never_in_the_way(self):
        rng = random.Random(6)
        for _ in range(300):
            places = {i: (rng.uniform(0, 80), rng.uniform(0, 80), 0.0) for i in range(12)}
            go = brain.in_the_way(places, sides)
            stay = [i for i in places if i not in go]
            self.assertIn(0, stay)
            for a in stay:
                for b in stay:
                    if a < b:
                        self.assertGreaterEqual(math.dist(places[a], places[b]), brain.MATE_NEAR if sides(a) == sides(b) else brain.ENEMY_NEAR)


class NextBack(unittest.TestCase):
    def test_whoever_waits_longest(self):
        self.assertEqual(brain.next_back({3: 5.0, 9: 1.0, 1: 5.0}), 9)
        self.assertEqual(brain.next_back({3: 5.0, 1: 5.0}), 1)
        self.assertIsNone(brain.next_back({}))

    def test_more_bots_come_back_faster(self):
        with mock.patch.object(brain, 'REBUILD_GAP', 0.0):
            self.assertEqual([brain.rebuild_gap(n) for n in (1, 5, 6, 7, 11)], [10.0, 10.0, 10.0, 5.0, 5.0])
        with mock.patch.object(brain, 'REBUILD_GAP', 8.0):
            self.assertEqual(brain.rebuild_gap(11), 8.0)

    def test_nobody_is_left_out(self):
        """A match of eleven who all begin without a body and live 25 s, one new body every 10 s: in the order of their numbers the last ones never came."""
        def match(whose):
            down, came, last = {i: 0.0 for i in range(1, 12)}, {i: 0 for i in range(1, 12)}, 0.0
            up = {}
            for t in range(1, 600):
                for i in [i for i, since in up.items() if t - since > 25]:
                    del up[i]
                    down[i] = float(t)
                ready = {i: since for i, since in down.items() if t - since > 6}
                if ready and t - last >= 10:
                    i = whose(ready)
                    del down[i]
                    up[i], came[i], last = t, came[i] + 1, t
            return came
        self.assertEqual(min(match(min).values()), 0)
        came = match(brain.next_back)
        self.assertGreaterEqual(min(came.values()), 4)
        self.assertLessEqual(max(came.values()) - min(came.values()), 1)


if __name__ == '__main__':
    unittest.main()
