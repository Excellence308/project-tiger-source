# SPDX-License-Identifier: GPL-2.0-or-later
"""What the bots wear (lab/crucible-bots/bodylab/looks.py), and how it gets into the character data (phantom.py). Offline: the project's own item
tables, and a game's memory that is made up."""
import contextlib
import ctypes
import itertools
import mmap
import os
import platform
import random
import struct
import sys
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
BODYLAB = ROOT / 'lab' / 'crucible-bots' / 'bodylab'
with mock.patch.object(sys, 'path', [str(BODYLAB), *sys.path]):
    import looks
    import people

SWEAT = people.NAMES['sweat'][0]
CLASSES = (looks.TITAN, looks.HUNTER, looks.WARLOCK)
START, END = 0x850, 0x1660
EXOTIC, BUCKETS = 6, {1: 7, 2: 8, 3: 9, 4: 10, 5: 11, 13: None}       # tier and bucket in the servers' item table: 7 BUCKET_HEAD to 11 BUCKET_CLASS_ITEMS


def cast(n=1000):
    """So many made-up people, {kind: names}, as unevenly spread over the kinds as the real cast."""
    share = {'grinder': 0.32, 'sherpa': 0.18, 'sweat': 0.22, 'casual': 0.28}
    return {kind: [f'{kind}{i}' for i in range(round(n * part))] for kind, part in share.items()}


def phantom_or_skip(test):
    with mock.patch.object(sys, 'path', [str(BODYLAB), str(BODYLAB.parent / 'lab'), *sys.path]):
        try:
            import phantom
        except (ImportError, SystemExit) as missing:
            test.skipTest(f"the bots' modules do not load here: {missing}")
    return phantom


def model_names(model):
    """What the made-up game has for a model."""
    return struct.pack('<8I', 0x80A00000 + model, *[0xFFFFFFFF] * 7)


class Pools(unittest.TestCase):
    def setUp(self):
        self.phantom = phantom_or_skip(self)
        with open(ROOT / 'ps4' / 'd1-server' / 'crates' / 'd1-responder' / 'data' / 'social' / 'items.tsv', encoding='utf-8') as lines:
            self.items = {int(f[0]): tuple(map(int, f[1:4])) for f in (line.split('\t') for line in lines) if f[0].isdigit()}   # bucket, tier, class

    def pieces(self, cls):
        """[(place, piece, is it one of the exotics)] of everything in a class's pools."""
        out = [(place, piece, False) for pool in looks.SETS[cls].values() for one in pool for place, piece in zip(looks.PLACES, one)]
        out += [(place, piece, True) for pool in looks.EXOTICS[cls].values() for place, piece in pool]
        return out + [(place, piece, False) for place, piece in looks.ODD[cls]]

    def test_every_piece_is_what_the_pools_say(self):
        for cls in CLASSES:
            for place, piece, exotic in self.pieces(cls):
                with self.subTest(cls=cls, piece=hex(piece)):
                    entry, content, model, dyes, _ = self.phantom.piece(piece)
                    self.assertEqual(entry, place)
                    self.assertNotEqual(model[cls], 0xFFFF, 'it has no model')
                    self.assertEqual(sorted(channel for channel, _ in dyes), [0, 1, 2])
                    bucket, tier, its_class = self.items[content]
                    self.assertEqual((bucket, its_class), (BUCKETS[place], cls))
                    self.assertEqual(tier == EXOTIC, exotic)

    def test_an_entry_of_the_list_is_one_kind_of_piece(self):
        """The tables of the game's own definitions agree about every item in them, not just ours."""
        self.phantom.piece(0)
        seen = {}
        for entry, content, *_ in self.phantom._WORN.values():
            if content in self.items:
                seen.setdefault(entry, set()).add(self.items[content][0])
        for place in looks.PLACES:
            self.assertEqual(seen[place], {BUCKETS[place]})
        self.assertEqual(len(seen[13]), 1)
        self.assertFalse(seen[13] & set(BUCKETS.values()))

    def test_other_pieces_are_other_models(self):
        for cls in CLASSES:
            for place in looks.PLACES:
                pieces = {piece for where, piece, _ in self.pieces(cls) if where == place}
                self.assertEqual(len({self.phantom.piece(piece)[2][cls] for piece in pieces}), len(pieces))

    def test_the_shaders(self):
        every = [shader for pool in looks.SHADERS.values() for shader in pool]
        self.assertEqual(len(every), len(set(every)))
        colours = [tuple(sorted(self.phantom.piece(shader)[3])) for shader in every]
        self.assertEqual(len(set(colours)), len(every))
        for shader, dyes in zip(every, colours):
            self.assertEqual(self.phantom.piece(shader)[0], 13)
            self.assertEqual([channel for channel, _ in dyes], [0, 1, 2], hex(shader))

    def test_every_kind_has_all_it_draws_from(self):
        for cls in CLASSES:
            for kind in people.KINDS:
                self.assertGreaterEqual(len(looks.SETS[cls][kind]), looks.TASTE[kind][1])
                self.assertTrue(looks.EXOTICS[cls][kind] and looks.SHADERS[kind])
            self.assertEqual({place for place, _ in looks.ODD[cls]}, {looks.HELMET, looks.CLASS_ITEM})


class Looks(unittest.TestCase):
    def test_somebody_always_wears_the_same(self):
        for cls in CLASSES:
            first = looks.look('LanternLead', 'sherpa', cls)
            random.seed(1)
            self.assertEqual(looks.look('LanternLead', 'sherpa', cls), first)
            self.assertNotEqual(looks.look('CalmCallouts', 'sherpa', cls), first)
        self.assertEqual(len({looks.look('LanternLead', 'sherpa', cls) for cls in CLASSES}), 3)

    def test_at_most_one_exotic(self):
        for cls in CLASSES:
            for kind, names in cast().items():
                count = [sum(piece in looks.AN_EXOTIC for piece in looks.look(name, kind, cls)[0]) for name in names]
                self.assertLessEqual(max(count), 1)
                if kind == 'sweat':
                    self.assertEqual(min(count), 1)

    def test_a_thousand_people_hardly_ever_look_the_same(self):
        for cls in CLASSES:
            for names in (cast(), people.NAMES):
                every = [looks.look(name, kind, cls) for kind, some in names.items() for name in some]
                self.assertGreaterEqual(len(set(every)), 0.98 * len(every))

    def test_no_two_alike_in_one_place(self):
        names = cast()
        rng = random.Random(7)
        everybody = [name for some in names.values() for name in some]
        with mock.patch.object(people, 'NAMES', names):
            for n in range(150):
                cls = CLASSES[n % 3]
                here = dict(enumerate(rng.sample(names['sweat'] if n % 5 == 0 else everybody, 16), 1))
                yours = looks.look(rng.choice(everybody), 'sweat', cls)
                out = looks.outfits(here, cls, [yours])
                self.assertEqual(list(out), list(here))
                for one, other in itertools.combinations([yours, *out.values()], 2):
                    self.assertFalse(looks.alike(one, other))
                self.assertEqual(looks.outfits(here, cls, [yours]), out, 'and the next bot is told the same')

    def test_who_has_to_change(self):
        kind, cls = 'sweat', looks.HUNTER
        a, b = people.NAMES[kind][:2]
        own = looks.look(a, kind, cls)
        self.assertEqual(looks.outfits({3: a}, cls), {3: own}, 'nobody, on their own')
        out = looks.outfits({1: a, 2: b}, cls, [own])
        self.assertNotEqual(out[1], own)                         # the player wears just that
        self.assertFalse(looks.alike(out[1], own))
        self.assertEqual(looks.outfits({1: a, 2: 'Nobody'}, cls), {1: own})
        self.assertEqual(looks.outfits({1: a}, 3), {})
        self.assertEqual(looks.outfits({}, cls), {})

    def test_alike(self):
        exotic, (one, other, *_) = looks.EXOTICS[0]['sweat'][0], looks.SETS[0]['sweat']
        wears = lambda base, shader, place=None, piece=None: (tuple(piece if at == place else p for at, p in zip(looks.PLACES, base)), shader)
        self.assertTrue(looks.alike(wears(one, 1), wears(one, 2)))
        self.assertFalse(looks.alike(wears(one, 1), wears(other, 1)))
        self.assertFalse(looks.alike(wears(one, 1, *exotic), wears(other, 2, *exotic)), 'two may have the same exotic')
        self.assertTrue(looks.alike(wears(one, 1, *exotic), wears(other, 1, *exotic)), 'but not in the same colours')

    def test_how_many(self):
        """The formula against every look there is, with pools small enough to write them all down."""
        sets = {0: {'x': tuple(tuple(10 * s + place for place in looks.PLACES) for s in range(4))}}
        odd, exotics, shaders = {0: ((1, 91), (1, 92), (5, 95))}, {0: {'x': ((3, 83), (5, 85))}}, {'x': (1, 2, 3)}
        for mixed, chance, plain, some_odd in itertools.product((1, 2, 3, 4), (0.5, 1.0), (0.0, 0.5), (0.0, 0.5)):
            every = set()
            for pool in itertools.combinations(sets[0]['x'], mixed):
                for base in itertools.product(*zip(*pool)):
                    for helmet, item in itertools.product((None, 91, 92), (None, 95)) if some_odd else ((None, None),):
                        for exotic in [*exotics[0]['x']] + [None] * (chance < 1):
                            pieces = [helmet or base[0], *base[1:4], item or base[4]]
                            if exotic:
                                pieces[exotic[0] - 1] = exotic[1]
                            every.add(tuple(pieces))
            with mock.patch.multiple(looks, SETS=sets, ODD=odd, EXOTICS=exotics, SHADERS=shaders, TASTE={'x': (chance, mixed, 0.5, some_odd, plain)}):
                self.assertEqual(looks.how_many(0, 'x'), len(every) * (3 + (plain > 0)))
        self.assertGreater(min(looks.how_many(cls, kind) for cls in CLASSES for kind in people.KINDS), 1000000)


class InTheData(unittest.TestCase):
    def setUp(self):
        self.phantom = phantom_or_skip(self)
        self.was = bytes(random.Random(3).randbytes(END - START))

    def dressed(self, cls, look, without=()):
        blob = bytearray(self.was)
        models = {self.phantom.piece(piece)[2][cls]: model_names(self.phantom.piece(piece)[2][cls]) for piece in look[0] if piece not in without}
        return blob, self.phantom.wear(blob, START, look, cls, models)

    def test_only_the_armour_changes(self):
        ph = self.phantom
        for cls in CLASSES:
            for kind in people.KINDS:
                look = looks.look('TripMineTTV', kind, cls)
                blob, done = self.dressed(cls, look)
                self.assertEqual(done, 5)
                shader = ph.piece(look[1])[3] if look[1] else []
                for place, piece in zip(looks.PLACES, look[0]):
                    entry, content, model, dyes, locked = ph.piece(piece)
                    at, second = 0xE40 - START + 64 * place, 0x9C8 - START + 32 * place
                    self.assertEqual(blob[at:at + 8], self.was[at:at + 8], 'the item instance stays')
                    self.assertEqual(struct.unpack_from('<H', blob, at + 8)[0], content)
                    self.assertEqual(struct.unpack_from('<9H', blob, at + 0xC), (model[cls], *[0xFFFF] * 8), 'and no ornament of yours')
                    self.assertEqual(struct.unpack_from('<II', blob, at + 0x20), (0x811C9DC5, 0))
                    got = [struct.unpack_from('<BBH', blob, at + 0x28 + 4 * k) for k in range(6)]
                    keep = dict(locked)
                    self.assertEqual({channel: dye for channel, _, dye in got if channel != 0xFF}, {**dict(dyes), **dict(shader), **keep})
                    self.assertEqual(bytes(blob[second:second + 32]), model_names(model[cls]))
                    for lo, hi in ((at + 8, at + 10), (at + 12, at + 64), (second, second + 32)):
                        blob[lo:hi] = self.was[lo:hi]
                at = 0xE40 - START + 64 * 13
                self.assertEqual(struct.unpack_from('<H', blob, at + 8)[0], ph.piece(look[1])[1] if look[1] else 0xFFFF)
                blob[at + 8:at + 10], blob[at + 12:at + 64] = self.was[at + 8:at + 10], self.was[at + 12:at + 64]
                self.assertEqual(bytes(blob), self.was, 'and nothing else')

    def test_a_piece_the_game_has_no_model_for_stays_yours(self):
        look = looks.look('PatrolPigeon', 'grinder', looks.WARLOCK)
        blob, done = self.dressed(looks.WARLOCK, look, without=look[0][:1])
        self.assertEqual(done, 4)
        for lo, hi in ((0xE40 - START + 64, 0xE40 - START + 128), (0x9C8 - START + 32, 0x9C8 - START + 64)):
            self.assertEqual(bytes(blob[lo:hi]), self.was[lo:hi])
        blob, done = self.dressed(looks.WARLOCK, look, without=look[0])
        self.assertEqual((bytes(blob), done), (self.was, 0))

    def test_what_somebody_wears_can_be_read_again(self):
        for cls in CLASSES:
            look = looks.look('SnackBreakSue', 'casual', cls)
            self.assertEqual(self.phantom.worn(self.dressed(cls, look)[0], START), look)
        self.assertEqual(self.phantom.worn(bytes([0xFF]) * (END - START), START), ((None,) * 5, None))

    def test_a_card_takes_the_same_clothes(self):
        ph, look = self.phantom, looks.look('HardlightHex', 'sweat', looks.TITAN)
        card = bytearray(random.Random(4).randbytes(0xA48))
        was = bytes(card)
        entries = ph.clothes(look, looks.TITAN)
        self.assertEqual([entry for entry, *_ in entries], [1, 2, 3, 4, 5, 13])
        ph.put_on(card, ph.CARD_GEAR_AT, entries)
        blob = self.dressed(looks.TITAN, look)[0]
        for entry in range(20):
            at, there = 0x218 + 64 * entry, 0xE40 - START + 64 * entry
            if entry in (1, 2, 3, 4, 5, 13):
                for lo, hi in ((8, 10), (0xC, 0x1E), (0x20, 0x40)):
                    self.assertEqual(card[at + lo:at + hi], blob[there + lo:there + hi])
                card[at + 8:at + 10], card[at + 12:at + 64] = was[at + 8:at + 10], was[at + 12:at + 64]
        self.assertEqual(bytes(card), was)

    def test_a_shader_colours_as_the_servers_have_it(self):
        """The cases of d1-responder's an_equipped_shader_colours_the_worn_armour."""
        colours = self.phantom.colours
        self.assertEqual(colours([(0, 549), (1, 550), (2, 551)], [], [(0, 5386), (1, 5387), (2, 5388)]), [(0, 5386), (1, 5387), (2, 5388)])
        self.assertEqual(colours([(1, 3125), (0, 3124), (2, 3126)], [(1, 3125)], [(0, 5386), (1, 5387), (2, 5388)]), [(1, 3125), (0, 5386), (2, 5388)])
        self.assertEqual(colours([(15, 2493)], [], [(5, 6036), (6, 6037)]), [(15, 2493), (5, 6036), (6, 6037)])
        self.assertEqual(colours([(0, 1), (1, 2)], [], []), [(0, 1), (1, 2)])


class Memory:
    """Two players' records and whatever is asked for."""
    AT = 0x10000

    def __init__(self, stride, cls, ready):
        self.bytes, self.pages = bytearray(random.Random(9).randbytes(2 * stride)), []
        self.bytes[0x850:0x853] = bytes((cls, 0, 0))
        self.bytes[0x613] = 2 if ready else 0

    def read(self, at, n):
        return bytes(self.bytes[at - self.AT:at - self.AT + n])

    def write(self, at, data):
        self.bytes[at - self.AT:at - self.AT + len(data)] = data

    def u(self, at, fmt):
        return struct.unpack('<' + fmt, self.read(at, struct.calcsize(fmt)))[0]

    def alloc(self, n, code=False):
        self.pages.append(self.AT + len(self.bytes))
        self.bytes += bytes(n)
        return self.pages[-1]

    def frozen(self):
        return contextlib.nullcontext()


class Dressing(unittest.TestCase):
    """phantom.dress from end to end, with a game that answers as the code says the real one does."""

    def setUp(self):
        self.phantom = phantom_or_skip(self)

    def dress(self, cls=looks.HUNTER, name=SWEAT, ready=True, answers=True, tables=None, **env):
        ph = self.phantom
        p = Memory(ph.STRIDE, cls, ready)
        asked, calls, said = {}, [], []

        def models_code(base, models, gender, out):
            asked.update(models=models, gender=gender, out=out)
            return b'code'

        def call_live(game, fn, edi, say, rsi=None, absolute=False, **_):
            calls.append(fn)
            if rsi and p.read(rsi + 0x20, 8) == struct.pack('<Q', ph.BUILD_CONFIGURATION):      # (called by phantom.WITH_CHARACTER)
                calls[-1] = ph.BUILD_CONFIGURATION
            elif absolute:
                if not answers:
                    raise OSError('no hook site ran the call')
                p.write(asked['out'], b''.join(map(model_names, asked['models'])))
            return 1
        env = {'CB_PEOPLE': name, 'CB_PEOPLE_GUNS': '0', 'CB_PEOPLE_LOOKS': '1', **env}
        fresh = {'_ITEMS': {}, '_WORN': {}} if tables else {}
        with mock.patch.dict('os.environ', env), mock.patch.multiple(
                ph, player0=lambda game: p.AT, models_code=models_code, call_live=call_live, ITEMS=tables or ph.ITEMS, **fresh):
            ph.dress(mock.Mock(p=p, base=0), 1, said.append)
        return p.bytes[ph.STRIDE:2 * ph.STRIDE], calls, ' '.join(said)

    def test_a_bot_gets_its_own_armour(self):
        ph = self.phantom
        for cls in CLASSES:
            record, calls, said = self.dress(cls)
            self.assertEqual(ph.worn(bytes(record[START:END]), START), looks.look(SWEAT, 'sweat', cls))
            for piece in looks.look(SWEAT, 'sweat', cls)[0]:
                place, _, model, *_ = ph.piece(piece)
                self.assertEqual(bytes(record[0x9C8 + 32 * place:0x9C8 + 32 * place + 32]), model_names(model[cls]))
            self.assertEqual(calls[1:], [ph.BUILD_CONFIGURATION, ph.SET_DEFINITION])
            self.assertIn(f'{SWEAT}: 0 guns and 5 pieces of armour of their own', said)

    def test_otherwise_it_stays_as_it_was(self):
        ph = self.phantom
        for cls in (*CLASSES, 3, 0xFF):
            off, calls, _ = self.dress(cls, CB_PEOPLE_LOOKS='0')
            self.assertEqual(calls, [ph.SET_DEFINITION])
            for why, how in {'a name nobody has': {'name': 'Nobody'}, 'no tables': {'tables': os.devnull + '-not-here'}, 'the game does not answer': {'answers': False},
                             'your own character is not there yet': {'ready': False}}.items():
                same = self.dress(cls, CB_PEOPLE_LOOKS='0', **{k: v for k, v in how.items() if k == 'ready'})[0]
                got, calls, _ = self.dress(cls, **how)
                self.assertEqual(got, same, (cls, why))
                self.assertEqual(calls[-1:], [ph.SET_DEFINITION])
                self.assertNotIn(ph.BUILD_CONFIGURATION, calls)
            if cls not in CLASSES:
                self.assertEqual(self.dress(cls)[:2], (off, [ph.SET_DEFINITION]), 'a class nobody knows')
            self.assertNotEqual(off, self.dress(cls)[0]) if cls in CLASSES else None

    def test_guns_without_the_tables(self):
        with mock.patch.multiple(self.phantom, ITEMS=os.devnull + '-not-here', _ITEMS={}, _WORN={}):
            self.assertIsNone(self.phantom.item(people.loadout(SWEAT)[0]))
            self.assertEqual(self.phantom.arm(bytearray(16), START, people.loadout(SWEAT)), 0)


@unittest.skipUnless(platform.machine().lower() in ('x86_64', 'amd64') and sys.platform in ('linux', 'win32') and sys.maxsize > 1 << 32, 'needs x86-64')
class TheCode(unittest.TestCase):
    """models_code runs here on the real processor. Where the game's four functions are stand ours, which write down what they were given."""
    SIZE, CODE, OUT, TABLE = 0x560000, 0x1000, 0x2000, 0x3000

    def setUp(self):
        self.phantom = phantom_or_skip(self)
        if sys.platform == 'win32':
            k = ctypes.WinDLL('kernel32')
            k.VirtualAlloc.restype, k.VirtualAlloc.argtypes = ctypes.c_void_p, [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32, ctypes.c_uint32]
            k.VirtualFree.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32]
            self.base = k.VirtualAlloc(None, self.SIZE, 0x3000, 0x40)
            self.addCleanup(k.VirtualFree, self.base, 0, 0x8000)
        else:
            try:
                room = mmap.mmap(-1, self.SIZE, prot=mmap.PROT_READ | mmap.PROT_WRITE | mmap.PROT_EXEC)
            except OSError as exc:
                self.skipTest(f'no memory to run code in: {exc}')
            self.room = (ctypes.c_char * self.SIZE).from_buffer(room)
            self.base = ctypes.addressof(self.room)

    def ask(self, models, gender, ready=True):
        ph, base = self.phantom, self.base
        table = struct.pack('<Q', base + self.TABLE)
        code = {
            ph.READY: b'\xB0' + bytes([ready]) + b'\xC3',
            ph.TABLES: b'\x48\xB8' + table + b'\xC3',
            # the record of model n is 16 * n into the table, and there are 5000: xor eax, eax; cmp esi, 5000; jae out; eax = esi; shl rax, 4; add rax, rdi; out: ret
            ph.ARRANGEMENT: b'\x31\xC0\x81\xFE' + struct.pack('<I', 5000) + b'\x73\x09\x89\xF0\x48\xC1\xE0\x04\x48\x01\xF8\xC3',
            # out = {the record's number, gender, object, (gun | perks | further models), the stack's alignment}
            ph.MODEL_NAMES: bytes.fromhex('4C8B542410' '4829FA' '48C1EA04' '418912' '41897204' '41894A08' '4509C8' '440B442408' '4589420C' '89E0' '83E00F' '41894210' 'C3'),
            # called as this system calls: push rdi; push rsi; sub rsp, 8; call it; and back
            0: b'\x57\x56\x48\x83\xEC\x08\x48\xB8' + struct.pack('<Q', base + self.CODE) + b'\xFF\xD0\x48\x83\xC4\x08\x5E\x5F\xC3',
            self.CODE: ph.models_code(base, models, gender, base + self.OUT),
            self.OUT: b'\xFF' * 32 * 8}
        for at, b in code.items():
            ctypes.memmove(base + at, b, len(b))
        self.assertEqual(ctypes.CFUNCTYPE(ctypes.c_uint32)(base)(), 0)
        return [struct.unpack('<8I', ctypes.string_at(base + self.OUT + 32 * k, 32)) for k in range(8)]

    def test_what_the_game_is_asked(self):
        none = (0xFFFFFFFF,) * 8
        for gender in (0, 1):
            got = self.ask([7, 4999, 5000, 12, 1], gender)
            given = lambda model: (model, gender, 0xFFFF, 0, 8, *none[:3])           # 8: a call has just been made from an aligned stack
            self.assertEqual(got, [given(7), given(4999), none, given(12), given(1), none, none, none])

    def test_not_before_the_tables_are_loaded(self):
        self.assertEqual(self.ask([7, 12], 0, ready=False), [(0xFFFFFFFF,) * 8] * 8)


if __name__ == '__main__':
    unittest.main()
