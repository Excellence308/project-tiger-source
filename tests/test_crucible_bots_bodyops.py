# SPDX-License-Identifier: GPL-2.0-or-later
"""The code bodyops.py puts into the game does what bodyops.c says.

bodyops.py carries bodyops.c compiled. Here both run on the same made-up world, laid out the way the C file reads it (no game, no
emulator, no private input), and must leave it the same, byte for byte. Needs Linux on x86-64 and gcc, and skips without them."""
import ast, ctypes, platform, shutil, struct, subprocess, sys, tempfile, unittest
from pathlib import Path

LAB = Path(__file__).resolve().parents[1] / 'lab' / 'crucible-bots' / 'bodylab'
READY = sys.platform == 'linux' and platform.machine() == 'x86_64' and shutil.which('gcc')
SIZE = 0x2800000                      # up to the player pool's pointer, and room for what it points at
ROOM = 0x100000                       # where the made-up things lie, far from the tables' own addresses
PUT, SHIFT, SPEED_Z, RESERVE, MAGAZINE = 1, 2, 3, 4, 5


def constants():
    """CODE and ENTRY, read without importing the module (it wants Windows)."""
    out = {}
    for n in ast.parse((LAB / 'bodyops.py').read_text(encoding='utf-8')).body:
        if isinstance(n, ast.Assign) and getattr(n.targets[0], 'id', '') in ('CODE', 'ENTRY'):
            v = n.value
            out[n.targets[0].id] = bytes.fromhex(ast.literal_eval(v.args[0])) if isinstance(v, ast.Call) else ast.literal_eval(v)
    return out['CODE'], out['ENTRY']


@unittest.skipUnless(READY, 'needs Linux on x86-64 and gcc')
class BodyOps(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        libc = ctypes.CDLL(None, use_errno=True)
        libc.mmap.restype = ctypes.c_void_p
        libc.mmap.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_long]

        def pages(n, prot):
            at = libc.mmap(None, n, prot, 0x62, -1, 0)              # private, anonymous, below 4 GB (the base goes in as 32 bits)
            if at in (None, ctypes.c_void_p(-1).value):
                raise unittest.SkipTest('no memory below 4 GB to be had here')
            return at
        cls.base = pages(SIZE, 3)
        code, entry = constants()
        at = pages(0x1000, 7)
        ctypes.memmove(at, code, len(code))
        cls.tmp = tempfile.TemporaryDirectory()
        so = Path(cls.tmp.name) / 'bodyops.so'
        subprocess.run(['gcc', '-O2', '-fPIC', '-shared', '-fcf-protection=none', '-o', str(so), str(LAB / 'bodyops.c')], check=True)
        fn = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_int, ctypes.c_void_p, ctypes.c_uint32)
        cls.lib = ctypes.CDLL(str(so))
        cls.run_ = {'the game\'s': fn(at + entry), 'the C file\'s': fn(ctypes.cast(cls.lib.bodyops, ctypes.c_void_p).value)}

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def put(self, at, fmt, *v):
        ctypes.memmove(at, struct.pack('<' + fmt, *v), struct.calcsize('<' + fmt))

    def world(self, change=None):
        """Two players with a body and a gun each. The addresses are the C file's own; what lies there is made up."""
        b, put, src = self.base, self.put, (LAB / 'bodyops.c').read_text(encoding='utf-8')
        ctypes.memset(b, 0, SIZE)
        d = {n: int(v, 16) for _, n, v in (l.split() for l in src.splitlines() if l.startswith('#define') and len(l.split()) == 3)}
        room = b + ROOM
        pool, entries, things, transforms, handles, bodies = (room + 0x10000 * k for k in range(6))
        put(b + d['PLAYER_POOL'], 'Q', pool)
        put(pool + 8, 'Q', pool + 0x100)
        put(b + d['OBJECT_TABLE'] + 8, 'Q', entries)
        put(b + d['OBJECT_TABLE'] + 0x10, 'I', 32)
        put(b + d['OBJECT_TABLE'] + 0x28, 'i', -1)
        put(b + d['TRANSFORM_BASE'], 'Q', transforms)
        put(b + d['TRANSFORM_STRIDE'], 'I', 0x100)
        put(b + d['BODY_HANDLES'], 'Q', handles)
        at = {}
        for p in (0, 1):
            unit, gun, body = (0x20000 * (k + 1) + 10 * p + k + 1 for k in range(3))        # handles; the low 13 bits are the entry's
            for k, h in enumerate((unit, gun, body)):
                o, e = things + 0x3000 * (3 * p + k), entries + (h & 0x1FFF) * 32
                put(e + 8, 'q', e - o)
                put(o + 0x24, 'I', h)
                at[p, k] = o
            put(pool + 0x100 + p * d['PLAYER_STRIDE'] + 0x644, 'I', unit)
            th = 5 + p
            put(at[p, 0] + 0x2C, 'I', th)
            put(at[p, 0] + 0x83C, 'I', gun)
            put(at[p, 1] + 0x2490, '2i', 40 + p, 7 + p)
            put(handles + 4 * th, 'I', body)
            rb = at[p, 'rb'] = bodies + 0x1000 * p
            put(at[p, 2] + 0x2C, 'I', th)
            put(at[p, 2] + 0x180, 'Qi', rb + 0x800, 2)
            put(at[p, 2] + 0x1F0, 'i', 1)
            put(rb + 0x800 + 0x20 + 0x40, 'Q', rb)
            put(rb, 'Q', 0x1234)
            put(rb + 0x10, 'Q', 0x5678)
            put(rb + 0x1C0, '3f', 10.5 + p, -20.25, 3)
            put(rb + 0x230, '3f', 1, 2, 3)
            for off in (0xC0, 0xE0):
                put(transforms + th * 0x100 + off, '3f', 10.5 + p, -20.25, 3 + off / 256)
            at[p, 'T'] = transforms + th * 0x100
        if change:
            change(at)
        return room + 0x80000, at

    def play(self, asks, change=None):
        """The world and the slots after each of the two; equal, or the test fails. Returns [why not per ask], and what is where."""
        seen = {}
        for who, run in self.run_.items():
            page, at = self.world(change)
            for n, (what, player, v, gun) in enumerate(asks):
                self.put(page + 0x100 + 32 * n, 'IIIi3fI', 1, what, player, 0, *(list(v) + [0, 0, 0])[:3], gun)
            done = run(0, page, self.base)
            self.assertEqual(done, len(asks))
            self.put(page + 0x30, 'Q', 0)                          # its own stack's place, another each time
            seen[who] = ctypes.string_at(self.base, SIZE)
        a, b = seen.values()
        if a != b:
            first = next(i for i in range(SIZE) if a[i] != b[i])
            self.fail(f'{asks}: the two differ first at base+{first:#x}')
        slots = [struct.unpack_from('<IIIi', a, page - self.base + 0x100 + 32 * n) for n in range(len(asks))]
        for state, _, _, why in slots:
            self.assertEqual(state, 3 if why else 2)
        return [s[3] for s in slots], at, lambda p, fmt: struct.unpack_from('<' + fmt, a, p - self.base)

    def test_a_body_is_put_and_stands_still(self):
        why, at, read = self.play([(PUT, 1, (100, 50, 7), 0)])
        self.assertEqual(why, [0])
        self.assertEqual(read(at[1, 'rb'] + 0x1C0, '3f'), (100, 50, 7))
        self.assertEqual(read(at[1, 'rb'] + 0x230, '3f'), (0, 0, 0))
        self.assertEqual(read(at[1, 'T'] + 0xC0, '3f'), (100, 50, 7.75))
        self.assertEqual(read(at[0, 'rb'] + 0x1C0, '3f'), (10.5, -20.25, 3), 'the other one stays')

    def test_several_in_one_go(self):
        why, at, read = self.play([(SHIFT, 0, (1, 2, 3), 0), (SPEED_Z, 1, (4.5,), 0), (RESERVE, 0, (99, 120), 0), (MAGAZINE, 1, (30, 28), 0)])
        self.assertEqual(why, [0, 0, 0, 0])
        self.assertEqual(read(at[0, 'rb'] + 0x1C0, '3f'), (11.5, -18.25, 6))
        self.assertEqual(read(at[0, 'rb'] + 0x230, '3f'), (1, 2, 3), 'a shift leaves its speed')
        self.assertEqual(read(at[1, 'rb'] + 0x238, 'f'), (4.5,))
        self.assertEqual((read(at[0, 1] + 0x2490, '2i'), read(at[1, 1] + 0x2490, '2i')), ((120, 7), (41, 28)))

    def test_what_is_not_there_is_left_alone(self):
        for why, ask, change in [
            (1, (PUT, 16, (1, 1, 1), 0), None),
            (2, (PUT, 5, (1, 1, 1), 0), None),
            (4, (RESERVE, 0, (40, 120), 0), None),
            (11, (MAGAZINE, 0, (30, 28), 0x77), None),
            (5, (PUT, 0, (1, 1, 1), 0), lambda at: self.put(at[0, 0] + 0x2C, 'I', 0xFFFFFFFF)),
            (6, (PUT, 0, (1, 1, 1), 0), lambda at: self.put(at[0, 2] + 0x2C, 'I', 9)),
            (7, (PUT, 0, (1, 1, 1), 0), lambda at: self.put(at[0, 2] + 0x220, 'B', 1)),
            (8, (PUT, 0, (1, 1, 1), 0), lambda at: self.put(at[0, 2] + 0x1F0, 'i', 2)),
            (9, (PUT, 0, (1, 1, 1), 0), lambda at: self.put(at[0, 'rb'], 'Q', 0)),
            (10, (6, 0, (1, 1, 1), 0), None),
        ]:
            with self.subTest(why=why):
                got, at, read = self.play([ask], change)
                self.assertEqual(got, [why])
                self.assertEqual(read(at[0, 'rb'] + 0x1C0, '3f'), (10.5, -20.25, 3))
                self.assertEqual(read(at[0, 1] + 0x2490, '2i'), (40, 7))


if __name__ == '__main__':
    unittest.main()
