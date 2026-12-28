# SPDX-License-Identifier: GPL-2.0-or-later
"""The guard for abilities that write to a record only the player has (lab/crucible-bots/bodylab/guard5f5.py). Its machine code runs here, in this
process, on two made-up functions that write as the game's do; no game."""
import ctypes
import mmap
import os
import platform
import struct
import sys
import tempfile
import types
import unittest
from pathlib import Path
from unittest import mock

BODYLAB = Path(__file__).resolve().parents[1] / 'lab' / 'crucible-bots' / 'bodylab'
with mock.patch.object(sys, 'path', [str(BODYLAB), *sys.path]):
    import guard5f5

SIZE = 0x18D5000


def memory(n):
    if os.name == 'nt':
        k = ctypes.windll.kernel32
        k.VirtualAlloc.restype, k.VirtualAlloc.argtypes = ctypes.c_void_p, [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32, ctypes.c_uint32]
        return k.VirtualAlloc(None, n, 0x3000, 0x40)
    libc = ctypes.CDLL(None)
    libc.mmap.restype, libc.mmap.argtypes = ctypes.c_void_p, [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_long]
    return libc.mmap(None, n, 7, mmap.MAP_PRIVATE | mmap.MAP_ANONYMOUS, -1, 0)


class Proc:
    def read(self, at, n):
        return ctypes.string_at(at, n)

    def write(self, at, data):
        ctypes.memmove(at, bytes(data), len(data))

    def alloc(self, n, code=False):
        return memory(n)


@unittest.skipUnless(platform.machine().lower() in ('amd64', 'x86_64'), 'x86-64 code')
class Guard(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.base = memory(SIZE)

    def setUp(self):
        self.p = Proc()
        ctypes.memset(self.base + 0x18D4780, 0, 0x20)
        self.game = types.SimpleNamespace(p=self.p, base=self.base, g={'patch_code': lambda p, at, code: p.write(at, code)})
        # rax is the first argument; what follows the site leaves its mark in the record's place (r8), and both end with 7
        first = b'\x48\x89\xC8' if os.name == 'nt' else b'\x48\x89\xF8'                       # mov rax, rcx / rdi
        end = b'\xB8\x07\0\0\0\xC3'                                                           # mov eax, 7; ret
        self.funcs = []
        for site, orig, cont, bail, _ in guard5f5.SITES:
            rest = b'\xC6\x80\x11\x05\0\0\x63' if bail != cont else b''                       # mov byte [rax+0x511], 0x63: only with a record
            self.p.write(self.base + site - 3, first + orig + rest)
            if bail != cont:
                self.p.write(self.base + cont + len(rest), b'\xEB' + bytes([bail - (cont + len(rest) + 2)]))      # jmp to the end
            self.p.write(self.base + bail, end)
            self.funcs.append(ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p)(self.base + site - 3))
        self.said = []
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        state = mock.patch.object(guard5f5, 'STATE', os.path.join(folder.name, 'state.json'))
        state.start()
        self.addCleanup(state.stop)

    def install(self):
        return guard5f5.install(self.game, self.said.append)

    def test_the_players_own_go_the_games_way(self):
        self.assertTrue(self.install())
        record = ctypes.create_string_buffer(b'\x55' * 0x600, 0x600)
        self.assertEqual(self.funcs[0](ctypes.addressof(record)), 7)
        self.assertEqual(record.raw[0x50F:0x513], b'\x55\x01\x63\x55')
        self.assertEqual(self.funcs[1](ctypes.addressof(record)), 7)
        self.assertEqual(record.raw[0x50F:0x513], b'\x55\x00\x63\x55')
        self.assertEqual(guard5f5.refusals(self.game), (0, 0))

    def test_a_bot_has_no_record(self):
        self.install()
        for times in (1, 2, 3):
            self.assertEqual([f(None) for f in self.funcs], [7, 7])        # without the guard this process would end here
            self.assertEqual(guard5f5.refusals(self.game), (times, times))
        self.assertEqual(self.funcs[1](None), 7)
        self.assertEqual(guard5f5.refusals(self.game), (3, 4))
        self.install()
        self.assertIn('already on (refusals 7)', self.said[-1])

    def test_it_is_put_in_once_and_taken_out(self):
        self.assertIsNone(guard5f5.refusals(self.game))
        self.assertFalse(guard5f5.remove(self.game))
        at = self.install()
        self.assertEqual(self.install(), at)
        self.assertTrue(guard5f5.remove(self.game))
        for site, orig, *_ in guard5f5.SITES:
            self.assertEqual(self.p.read(self.base + site, 7), orig)

    def test_other_code_stays_as_it_is(self):
        for change in (guard5f5.SITES[0][0], guard5f5.SITES[1][0] + 6):
            was = self.p.read(self.base + change, 1)
            self.p.write(self.base + change, b'\x90')
            self.assertIsNone(self.install())
            self.assertIn('not the expected code', self.said[-1])
            self.assertFalse(any(self.p.read(self.base + 0x18D4780, 0x20)))
            self.p.write(self.base + change, was)
        self.p.write(self.base + 0x18D4795, b'\x01')
        self.assertIsNone(self.install())
        self.assertIn('is not free', self.said[-1])
        self.assertEqual(self.p.read(self.base + guard5f5.SITES[1][0], 7), guard5f5.SITES[1][1])

    def test_it_goes_in_with_the_others(self):
        brain = (BODYLAB / 'brain.py').read_text(encoding='utf-8')
        self.assertIn('guard5f5.install(game, say)', brain)
        self.assertIn("'guard5f5'", (BODYLAB / 'together.py').read_text(encoding='utf-8'))


if __name__ == '__main__':
    unittest.main()
