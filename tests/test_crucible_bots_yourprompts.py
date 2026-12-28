# SPDX-License-Identifier: GPL-2.0-or-later
"""Bots' prompts stay off your screen (lab/crucible-bots/bodylab/yourprompts.py): the change goes in only over the code it was made for. Offline."""
import importlib.util
import os
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BODYLAB = ROOT / 'lab' / 'crucible-bots' / 'bodylab'
sys.path.insert(0, str(BODYLAB))
try:
    import yourprompts as yp
finally:
    sys.path.remove(str(BODYLAB))


class Game:
    """Memory with the game's code round the place, and nothing else."""

    def __init__(self, base=0x400000):
        self.base, self.p, self.code = base, self, {}
        for at, code in {**yp.AROUND, yp.SITE: yp.WAS}.items():
            self.patch(base + at, code)
        self.patched = 0

    def read(self, at, n):
        return bytes(self.code.get(at + k, 0) for k in range(n))

    def patch(self, at, data):
        self.code.update({at + k: b for k, b in enumerate(data)})
        self.patched = getattr(self, 'patched', 0) + 1


class YourPrompts(unittest.TestCase):
    def test_in_once_and_out_again(self):
        game, said = Game(), []
        before = dict(game.code)
        self.assertTrue(yp.install(game, said.append))
        self.assertTrue(yp.install(game, said.append))
        self.assertEqual((game.patched, len(said)), (1, 1), 'the second bot finds it there')
        yp.remove(game)
        self.assertEqual(game.code, before)

    def test_never_over_other_code(self):
        for at in (*yp.AROUND, yp.SITE):
            game, said = Game(), []
            game.patch(game.base + at + 3, b'\x90')
            before = dict(game.code)
            self.assertFalse(yp.install(game, said.append))
            yp.remove(game)
            self.assertEqual(game.code, before)
            self.assertIn(f'{at:#x}', said[0])

    def test_it_fits_and_goes_where_it_should(self):
        self.assertEqual(len(yp.NOW), len(yp.WAS))
        self.assertIn(yp.SITE + len(yp.WAS), yp.AROUND, 'what comes after it is looked at')
        goes = lambda code, at: yp.SITE + at + 4 + struct.unpack_from('<i', code, at)[0]
        self.assertEqual(goes(yp.NOW, 7), yp.OWNER)
        self.assertEqual(goes(yp.NOW, 19), yp.NO)
        self.assertEqual(goes(yp.WAS, 31), yp.NO, 'the way out that was there')

    def test_the_games_own_code(self):
        eboot = os.environ.get('D1_EBOOT')
        if not eboot:
            self.skipTest('D1_EBOOT (the owned 56578 executable) is not set')
        spec = importlib.util.spec_from_file_location('d1_eboot_ps4', ROOT / 'scripts' / 'd1_eboot_ps4.py')
        reader = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(reader)
        try:
            program = reader.Eboot(eboot)
        except ImportError as exc:
            self.skipTest(f'the reader of the executable needs {exc.name}')
        for at, code in {**yp.AROUND, yp.SITE: yp.WAS}.items():
            self.assertEqual(bytes(program.read(at, len(code))), code, hex(at))


if __name__ == '__main__':
    unittest.main()
