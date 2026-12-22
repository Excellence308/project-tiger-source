# SPDX-License-Identifier: GPL-2.0-or-later
"""The lab bots' coach (lab/crucible-bots/bodylab/coach.py): marks and stars become habits. No game, no emulator."""
import importlib.util
import struct
import types
import unittest
from pathlib import Path

LAB = Path(__file__).resolve().parents[1] / 'lab/crucible-bots'
SPEC = importlib.util.spec_from_file_location('crucible_bots_coach', LAB / 'bodylab/coach.py')
C = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(C)
SPOT, BOX = (0.0, 0.0, 14.0), ((-4.0, -4.0, 11.0), (4.0, 4.0, 23.0))


class CoachTests(unittest.TestCase):
    def setUp(self):
        brain = types.SimpleNamespace(HOLD_JOB={'spots': {1: SPOT}}, HOLD_BOXES={SPOT: BOX}, ENEMIES={}, current_phase=lambda: 0)
        self.memory, self.t = {}, 1000.0
        self.bot = types.SimpleNamespace(i=1, reviving=False, revive_job=lambda: None)
        self.coach = C.Coach(brain, lambda m: None, self.memory, 'test', leash=40)
        if self.coach.f:
            self.coach.f.close()
            Path(self.coach.path).unlink()
        self.coach.f = None

    def stay(self, pos, seconds):
        for _ in range(int(seconds * 2)):
            self.t += 0.5
            self.coach.tick([self.bot], {0: (0, 0, 0), 1: pos}, self.t)

    def test_a_bot_off_its_plate_is_marked_and_kept_close_until_it_is_back(self):
        self.stay(SPOT, 5)
        self.stay((10.0, 0.0, 14.0), 12)
        self.assertEqual(self.coach.tally(1)['truant'], 2)
        self.assertLess(self.memory['_habits']['test']['1']['chase_m'], 40)
        self.assertTrue(self.coach.detained(1, self.t))
        self.stay(SPOT, 60)
        self.assertFalse(self.coach.detained(1, self.t))

    def test_reviving_and_death_are_excused(self):
        self.stay(SPOT, 5)
        self.bot.reviving = True
        self.stay((10.0, 0.0, 14.0), 12)
        self.bot.reviving = False
        self.stay(None, 6)
        self.stay((30.0, 0.0, 14.0), 6)
        self.assertEqual(self.coach.tally(1)['truant'], 0)

    def test_holding_eases_the_approach_back(self):
        self.coach.habits(1)['slow_m'] = 5.0
        self.stay(SPOT, 40)
        self.assertLess(self.coach.habit(1, 'slow_m'), 5.0)
        self.assertGreaterEqual(self.coach.tally(1)['stars'], 1)


class StaleHookTests(unittest.TestCase):
    def test_the_rebuilt_call_is_the_length_the_hook_replaces(self):
        # dmghook rebuilds a stale hook's original as prologue + call rel32: only true if that is what was replaced.
        spec = importlib.util.spec_from_file_location('crucible_bots_dmghook', LAB / 'bodylab/dmghook.py')
        try:
            import ctypes.wintypes  # noqa: F401
            hook = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(hook)
        except (ImportError, ValueError) as exc:
            self.skipTest(f'dmghook needs ctypes.wintypes: {exc}')
        for fn, n, ret, prologue, _ in hook.HOOKS:
            self.assertEqual(len(prologue) + 5, n)
            self.assertEqual(fn + n, ret)
            struct.pack('<i', hook.EVENT_OF - ret)


if __name__ == '__main__':
    unittest.main()
