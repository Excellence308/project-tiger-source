# SPDX-License-Identifier: GPL-2.0-or-later
"""A Guardian Rises' opening films: the step lists let each one play to its end, with its camera.

The step after a film waits for the client's own report (891 ended, 1726 skip asked). Its fallback is
for a client that reports neither. It counts from the step before, which for the first film goes out
while the area still loads, so it has to outlast that wait and the film together.
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MISSION = ROOT / 'ps4' / 'fixtures' / '56578' / 'mission'
# notes/ps4-56578-ghost-palm-f54-2026-11-12.md, run gh42: start (2681) to end (891), the longer of the lab's and the live host's.
FILMS = {'1': 99.3, '2': 47.4}
LOADING = 30  # seconds from the list to the film's start; about 11 were seen
STEP = re.compile(r'164\s+@891,1726\|(\d+)\s+\S+\s+(?:\{d\}/)?agr-step(\d)(?:-stop)?\.txt')


def playing(name):
    """The mission's film rows a list says are playing: value 0x8080254D, the byte at +8."""
    rows = (l.split() for l in (MISSION / name).read_text(encoding='utf-8').splitlines() if not l.startswith('#'))
    return {tuple(r[:3]): bytes.fromhex(r[6])[8] == 1 for r in rows if len(r) > 6 and r[1] == '0x6' and r[5].lower() == '0x8080254d'}


class OpeningFilms(unittest.TestCase):
    def check(self, path):
        text = path.read_text(encoding='utf-8').replace('{STORY_GROUP}', '0x4786c0e0')
        found = {film: int(wait) for wait, film in STEP.findall(text)}
        self.assertEqual(set(found), set(FILMS), path.name)
        for film, length in FILMS.items():
            self.assertGreaterEqual(found[film], length + LOADING, f'{path.name}: film {film} is cut short')

    def test_the_fallback_outlasts_the_film(self):
        lists = sorted(MISSION.glob('agr-steps-*.txt'))
        self.assertTrue(lists)
        for path in lists:
            with self.subTest(path=path.name):
                self.check(path)

    def test_the_generator_writes_the_same(self):
        self.check(ROOT / 'tools' / 'ps4_setup' / 'd1-agr-steps.py')

    def test_no_list_stops_one_film_and_starts_another(self):
        """In one list the game starts the new film first; the old one's end then takes the view off the film camera."""
        steps = [l.split() for l in (MISSION / 'agr-steps-hand-played.txt').read_text(encoding='utf-8').splitlines() if l.startswith('164')]
        before, played = {}, set()
        for step in steps:
            now = playing(step[3])
            started = {row for row, on in now.items() if on and not before.get(row)}
            still = {row for row, on in before.items() if on}
            self.assertFalse(started and still - started, f'{step[3]} starts {started} while {still} is on')
            played |= started
            before = {**before, **now}
        self.assertGreaterEqual(len(played), 2, 'both opening films play')


if __name__ == '__main__':
    unittest.main()
