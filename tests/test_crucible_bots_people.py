# SPDX-License-Identifier: GPL-2.0-or-later
"""Who the bots are (lab/crucible-bots/bodylab/people.py), and that the brain waits for a person's reaction. Offline: no game, no private input."""
import ctypes
import json
import math
import mmap
import platform
import random
import statistics
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

BODYLAB = Path(__file__).resolve().parents[1] / 'lab' / 'crucible-bots' / 'bodylab'
sys.path.insert(0, str(BODYLAB))
try:
    import people
finally:
    sys.path.remove(str(BODYLAB))

SLOW_TO_FAST = ('casual', 'grinder', 'sherpa', 'sweat')


def average(kind, seed=1):
    """A player of the kind who is exactly what the kind is."""
    p = people.Person('A', kind)
    p.__dict__.update(zip(people.TRAITS, people.KINDS[kind]))
    return people.Player(p, random.Random(seed))


def two_teams(i):
    return i % 2


class Characters(unittest.TestCase):
    def test_the_names(self):
        names = [n for ns in people.NAMES.values() for n in ns]
        self.assertEqual(len(names), len({n.lower() for n in names}))
        for n in names:
            self.assertRegex(n, r'^[A-Za-z][A-Za-z0-9_-]{2,15}$')
        self.assertGreaterEqual(len(names), 1000)
        self.assertTrue(all(len(people.NAMES[kind]) >= 150 for kind in people.KINDS))

    def test_somebody_is_always_the_same(self):
        self.assertEqual(people.character('LanternLead', 'sherpa'), people.character('LanternLead', 'sherpa'))
        self.assertNotEqual(people.character('LanternLead', 'sherpa'), people.character('CalmCallouts', 'sherpa'))
        for kind in people.KINDS:
            for name in people.NAMES[kind]:
                self.assertTrue(all(0 < people.character(name, kind)[t] < 1 for t in people.TRAITS))


class Reaction(unittest.TestCase):
    def times(self, kind, expected=False, n=4000):
        p = average(kind)
        return [p.reaction(0.0, expected) for _ in range(n)]

    def test_each_kind_has_its_own(self):
        medians = [statistics.median(self.times(k)) for k in SLOW_TO_FAST]
        self.assertEqual(medians, sorted(medians, reverse=True))
        self.assertTrue(all(a - b > 0.04 for a, b in zip(medians, medians[1:])), medians)
        self.assertTrue(0.2 < medians[-1] < 0.3 and 0.4 < medians[0] < 0.6, medians)

    def test_human(self):
        for kind in SLOW_TO_FAST:
            t = self.times(kind)
            self.assertGreaterEqual(min(t), 0.14)                          # nobody is faster than people are
            self.assertGreater(len(set(t)), 3500)                          # never the same
            self.assertGreater(statistics.mean(t), statistics.median(t))   # the odd slow one
            self.assertLess(statistics.median(self.times(kind, True)), 0.75 * statistics.median(t))   # they knew where to look

    def test_a_bad_run_slows_down(self):
        p = average('sweat')
        fresh = statistics.median(p.reaction(0.0) for _ in range(2000))
        for _ in range(4):
            p.death(0.0)
        self.assertGreater(statistics.median(p.reaction(0.0) for _ in range(2000)), fresh * 1.05)
        self.assertAlmostEqual(p.skill(3600.0), p.p.skill, 3)              # and is forgotten


class Aim(unittest.TestCase):
    def settled(self, kind, hz):
        p = average(kind)
        p.new_target(0.0)
        p.head = False
        return statistics.pstdev(p.off_target(2 + k / hz, 20.0)[0] for k in range(20000))

    def test_better_players_are_closer_at_any_rate_of_the_brain(self):
        for hz in (15, 45):
            off = [self.settled(k, hz) for k in SLOW_TO_FAST]
            self.assertEqual(off, sorted(off, reverse=True))
            self.assertTrue(0.03 < off[-1] < 0.1 and 0.3 < off[0] < 0.6, off)

    def test_the_first_flick_is_worse(self):
        for kind in SLOW_TO_FAST:
            first, later = [], []
            for seed in range(400):
                p = average(kind, seed)
                p.new_target(0.0)
                p.head = False
                first.append(p.off_target(0.0, 20.0)[0])
                for k in range(1, 90):
                    x = p.off_target(k / 45, 20.0)[0]
                later.append(x)
            self.assertGreater(statistics.pstdev(first), 2.5 * statistics.pstdev(later))

    def test_only_the_good_ones_go_for_the_head(self):
        share = {}
        for kind in SLOW_TO_FAST:
            p, n = average(kind), 0
            for _ in range(500):
                p.new_target(0.0)
                n += p.head
            share[kind] = n / 500
        self.assertEqual(share['casual'], 0)
        self.assertGreater(share['sweat'], 0.7)
        self.assertLess(average('sweat').tolerance(0.0), average('casual').tolerance(0.0))


class Temper(unittest.TestCase):
    def test_dying_makes_most_careful_and_a_sweat_stubborn(self):
        for kind, sign in (('casual', -1), ('grinder', -1), ('sweat', 1)):
            p = average(kind)
            was = p.shield_break(140, 0.0)
            p.death(0.0), p.death(0.0)
            self.assertGreater(sign * (p.shield_break(140, 0.0) - was), 0, kind)

    def test_who_stays_with_you_and_who_helps(self):
        self.assertIsNone(average('sweat').side_m())
        self.assertLess(average('grinder').side_m(), average('sherpa').side_m())
        self.assertLess(average('grinder').follow_m(), average('sweat').follow_m())
        # a sherpa at 20 m goes before a sweat at 10 m
        self.assertLess(average('sherpa').way_to_help(20), average('sweat').way_to_help(10) * 1.01)


class Cast(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.file = str(Path(tmp.name) / 'bots' / 'people.json')

    def test_everybody_once_and_even_sides(self):
        for seed in range(30):
            who = people.Roster().cast(range(1, 12), two_teams, now=0, rng=random.Random(seed))
            self.assertEqual(sorted(who), list(range(1, 12)))
            self.assertEqual(len({p.p.name for p in who.values()}), 11)
            sides = [statistics.mean(p.p.skill for i, p in who.items() if i % 2 == side) for side in (0, 1)]
            self.assertLess(abs(sides[0] - sides[1]), 0.05)

    def test_other_sizes(self):
        self.assertEqual(people.Roster().cast([], two_teams), {})
        self.assertEqual(len(people.Roster().cast([1], two_teams)), 1)
        self.assertEqual(len(people.Roster().cast([1, 2, 3], lambda i: 0, 'pve')), 3)    # all on your side
        self.assertEqual(len(people.Roster().cast([1, 2, 3], lambda i: i)), 3)           # everybody alone

    def test_what_they_remember(self):
        r = people.Roster(self.file)
        who = r.cast([1, 2], two_teams, rng=random.Random(3))
        who[2].kill(0.0), who[2].death(0.0), who[2].death(0.0)
        r.remember(who, two_teams, now=1000)
        again = {p.name: p for p in people.Roster(self.file).people}
        mate, other = again[who[2].p.name].m, again[who[1].p.name].m
        self.assertEqual((mate['matches'], mate['with_you'], mate['against_you'], mate['kills'], mate['deaths'], mate['last']), (1, 1, 0, 1, 2, 1000))
        self.assertEqual((other['with_you'], other['against_you']), (0, 1))
        self.assertEqual(sum(p.m['matches'] for p in again.values()), 2)

    def test_a_friend_comes_more_often_sits_with_you_and_stays_closer(self):
        def seen(times):
            r = people.Roster()
            for p in r.people[:20]:                      # people you have come across
                p.m['matches'] = 1
            friend = next(p for p in r.people if p.name == 'PatrolPigeon')
            friend.m.update(with_you=times, matches=max(1, times))
            came = mine = 0
            for seed in range(400):
                for i, p in r.cast(range(1, 6), two_teams, now=0, rng=random.Random(seed)).items():
                    if p.p is friend:
                        came, mine = came + 1, mine + (i % 2 == 0)
            return came, mine / came, people.Player(friend).follow_m()
        self.assertIn('PatrolPigeon', [p.name for p in people.Roster().people[:20]])
        stranger, friend = seen(0), seen(20)
        self.assertGreater(friend[0], 1.5 * stranger[0])
        self.assertGreater(friend[1], stranger[1] + 0.2)
        self.assertLess(friend[2], stranger[2])

    def test_old_faces_and_new_ones(self):
        r, rng, met, share = people.Roster(), random.Random(4), set(), []
        for evening in range(80):
            who = r.cast(range(1, 9), lambda i: 0, 'pve', now=evening * 21600, rng=rng)
            here = {p.p.name for p in who.values()}
            self.assertEqual(len(here), 8)
            share.append(len(here & met) / 8)
            met |= here
            r.remember(who, lambda i: 0, now=1)
        self.assertEqual(share[0], 0)
        self.assertTrue(0.35 < statistics.mean(share[-40:]) < 0.65, 'about half of them you know')
        self.assertGreater(len(met), 150, 'and there is always somebody new')

    def test_when_you_know_everybody_or_only_a_few_are_left(self):
        r = people.Roster()
        for p in r.people:
            p.m['matches'] = 1
        self.assertEqual(len(r.cast(range(1, 12), two_teams, rng=random.Random(1))), 11)
        r.people = r.people[:3]
        self.assertEqual(len(r.cast(range(1, 12), lambda i: 0, 'pve', rng=random.Random(1))), 3)

    def test_a_file_nobody_can_read(self):
        Path(self.file).parent.mkdir()
        for text in ('', '[]', '{"people": 3}', '{"people": {"PatrolPigeon": 3}}', '{"people": {"PatrolPigeon": {"matches": "x", "with_you": null}}}', 'x'):
            Path(self.file).write_text(text)
            try:
                r = people.Roster(self.file)
            except Exception as e:  # noqa: BLE001
                self.fail(f'{text!r}: {e!r}')
            self.assertEqual(sum(p.m['matches'] for p in r.people), 0)


class Seats(unittest.TestCase):
    def test_who_was_asked(self):
        with mock.patch.dict('os.environ', {'CB_PEOPLE': 'PatrolPigeon,,LanternLead,Nobody'}):
            asked = people.seated()
        self.assertEqual(asked, {1: 'PatrolPigeon', 3: 'LanternLead', 4: 'Nobody'})
        who = people.Roster().seat(asked)
        self.assertEqual({i: p.p.kind for i, p in who.items()}, {1: 'grinder', 3: 'sherpa'})
        with mock.patch.dict('os.environ', {'CB_PEOPLE': ''}):
            self.assertEqual(people.seated(), {})

    def phantom(self):
        with mock.patch.object(sys, 'path', [str(BODYLAB), str(BODYLAB.parent / 'lab'), *sys.path]):
            try:
                import phantom
            except (ImportError, SystemExit) as missing:
                self.skipTest(f"the bots' modules do not load here: {missing}")
        return phantom

    def test_every_gun_is_in_the_game_and_in_its_place(self):
        phantom = self.phantom()
        for kind, sets in people.GUNS.items():
            for guns in sets:
                self.assertEqual([phantom.item(g)[0] for g in guns], [6, 7, 8], (kind, [hex(g) for g in guns]))
                self.assertTrue(all(11 in dict(phantom.item(g)[5]) and len(phantom.item(g)[5]) > 8 for g in guns), 'a gun without stats has three rounds')
        self.assertIsNone(phantom.item(1))
        for kind, names in people.NAMES.items():
            for name in names:
                self.assertIn(people.loadout(name), people.GUNS[kind])
        self.assertIsNone(people.loadout('Nobody'))

    def test_only_the_guns_change(self):
        phantom, start = self.phantom(), 0x850
        was = (bytes(range(256)) * 15)[:0x1660 - start]
        blob = bytearray(was)
        guns = people.loadout('TripMineTTV')
        for n in range(3):
            struct.pack_into('<BxxxI', blob, 0x14E0 - start + 128 * n + 8 * 5, 11, 200 + n)       # what the guns that were there hit for
        self.assertEqual(phantom.arm(blob, start, guns), 3)
        for entry, g in zip((6, 7, 8), guns):
            at = 0xE40 - start + 64 * entry
            _, content, weapon, model, dyes, stats = phantom.item(g)
            self.assertEqual(struct.unpack_from('<HHH', blob, at + 8), (content, weapon, model))
            self.assertEqual(blob[at:at + 8], was[at:at + 8], 'the item instance stays')
            self.assertEqual(struct.unpack_from('<BBH', blob, at + 0x28), (dyes[0][0], 0, dyes[0][1]))
            self.assertEqual(blob[at + 0x28 + 4 * len(dyes):at + 64], b'\xff\x00\xff\xff' * (6 - len(dyes)))
            table, perks = 0x14E0 - start + 128 * (entry - 6), 0x1400 - start + 32 * (entry - 6)
            got = [struct.unpack_from('<BxxxI', blob, table + 8 * k) for k in range(16)]
            self.assertEqual(got, [(s, 200 + entry - 6 if s == 11 else v) for s, v in stats] + [(0xFF, 0)] * (16 - len(stats)))
            self.assertEqual(struct.unpack_from('<16H', blob, perks), (256,) * 16)
            for lo, hi in ((at + 8, at + 14), (at + 0x28, at + 64), (table, table + 128), (perks, perks + 32)):
                blob[lo:hi] = was[lo:hi]
        self.assertEqual(bytes(blob), was, 'and nothing else')
        self.assertEqual(phantom.arm(blob, start, None), 0)
        self.assertEqual(phantom.arm(blob, start, (1,)), 0)

    def test_the_name_a_bot_joins_with(self):
        phantom = self.phantom()
        longest = max((n for ns in people.NAMES.values() for n in ns), key=len)
        for name in ('ShinyRockFan', longest, 'x' * 30):
            record = bytearray(b'\xaa' * 0xE8)
            phantom.write_name(record, name)
            shown = name[:16]
            self.assertEqual(len(record), 0xE8)
            for lo, hi, code in phantom.NAME_ROOM:
                got = bytes(record[0x30 + lo:0x30 + hi]).decode(code)
                self.assertEqual(got.rstrip('\0'), shown)
                self.assertTrue(got.endswith('\0'), 'it needs an end')
            kept = [k for k, b in enumerate(record) if b != 0xAA]
            self.assertTrue(all(any(lo <= k - 0x30 < hi for lo, hi, _ in phantom.NAME_ROOM) for k in kept), 'nothing else is touched')


class Dressing(unittest.TestCase):
    def test_the_stats_come_along_and_the_pointers_do_not(self):
        with mock.patch.object(sys, 'path', [str(BODYLAB), *sys.path]):
            import phantom
        memory = bytearray(phantom.STRIDE * 2)
        lo, hi = phantom.CHAR_DATA
        stat = lambda at, k, which, value: struct.pack_into('<BxxxI', memory, at + 8 * k, which, value)
        for k in range(6):
            stat(phantom.CARD_BLOCK + 8, k, k + 1, 100 + k)                    # the character's own
        for gun in range(3):
            stat(phantom.STATS_AT + 128 * gun, 0, phantom.ATTACK, 200)
        struct.pack_into('<Q', memory, lo + 0x20, 0x37F8E4040)                 # a pointer of the player's
        struct.pack_into('<Q', memory, phantom.STRIDE + lo + 0x20, 0x11111110000)     # and the bot's

        class Game:
            base = 0

            class p:
                read = staticmethod(lambda at, n: bytes(memory[at:at + n]))
                write = staticmethod(lambda at, data: memory.__setitem__(slice(at, at + len(data)), data))
                u = staticmethod(lambda at, f: struct.unpack_from('<' + f, memory, at)[0])
                frozen = staticmethod(mock.MagicMock())
        with mock.patch.object(phantom, 'player0', return_value=0), mock.patch.object(phantom, 'call_live', return_value=1), \
                mock.patch.object(phantom, 'build_own', return_value=None), mock.patch.dict('os.environ', {'CB_PEOPLE': 'PatrolPigeon'}):
            phantom.dress(Game, 1, lambda text: None)
        bot = memory[phantom.STRIDE:]
        self.assertEqual(bot[phantom.CARD_BLOCK:phantom.GEAR_AT], memory[phantom.CARD_BLOCK:phantom.GEAR_AT])
        self.assertEqual(struct.unpack_from('<Q', bot, lo + 0x20)[0], 0x11111110000)
        for gun in range(3):
            got = {bot[phantom.STATS_AT + 128 * gun + 8 * k]: struct.unpack_from('<I', bot, phantom.STATS_AT + 128 * gun + 8 * k + 4)[0] for k in range(16)}
            self.assertEqual(got[phantom.ATTACK], 200, 'a gun of their own, as strong as yours')


def run(code, second):
    """Machine code of ours run here, in this process, as f(0, second) with the game's (System V) calling convention: what it returns."""
    if sys.platform == 'win32':
        k = ctypes.WinDLL('kernel32')
        k.VirtualAlloc.restype, k.VirtualAlloc.argtypes = ctypes.c_void_p, [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32, ctypes.c_uint32]
        at = k.VirtualAlloc(None, 0x1000, 0x3000, 0x40)
        # push rdi; push rsi; sub rsp, 0x28; mov rsi, rdx; xor edi, edi; call +7 (the code); add rsp, 0x28; pop rsi; pop rdi; ret
        code = bytes.fromhex('5756' '4883ec28' '4889d6' '31ff' 'e807000000' '4883c428' '5e5f' 'c3') + code
    else:
        libc = ctypes.CDLL(None, use_errno=True)
        libc.mmap.restype, libc.mmap.argtypes = ctypes.c_void_p, [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_long]
        at = libc.mmap(None, 0x1000, 7, mmap.MAP_PRIVATE | mmap.MAP_ANONYMOUS, -1, 0)
    ctypes.memmove(at, code, len(code))
    return ctypes.CFUNCTYPE(ctypes.c_uint32, ctypes.c_uint64, ctypes.c_uint64)(at)(0, second)


@unittest.skipUnless(platform.machine().lower() in ('amd64', 'x86_64') and sys.platform in ('win32', 'linux'), 'the code is for x86-64 (Windows, Linux)')
class WithACharacter(unittest.TestCase):
    """The bit that says "has a character" stands only while the game's function runs."""

    def test_only_while_it_runs(self):
        phantom = Seats.phantom(self)
        for flags in (0x00, 0x04, 0x06):
            memory = ctypes.create_string_buffer(0x100)
            base = ctypes.addressof(memory)
            memory[0x80] = bytes([flags])
            # first a word of code that puts the function's address into the arguments: lea rax, [rip+0x39]; mov [rsi+0x20], rax
            code = b'\x48\x8D\x05\x39\0\0\0' b'\x48\x89\x46\x20' + phantom.WITH_CHARACTER.ljust(0x35, b'\xCC')
            see = b'\x8A\x06\xC1\xE7\x04\x01\xF8\xC3'                          # mov al, [rsi]; shl edi, 4; add eax, edi; ret
            memory[0:0x28] = struct.pack('<5Q', 0x3, base + 0x80, 0, base + 0x80, 0)
            self.assertEqual(run(code + see, base), 0x30 + (flags | 2), 'set while it runs, and both arguments arrive')
            self.assertEqual(memory[0x80], bytes([flags]), 'as before when it is done')
            self.assertEqual(memory[0x28], bytes([0x30 + (flags | 2)]))


class InTheBrain(unittest.TestCase):
    def setUp(self):
        with mock.patch.object(sys, 'path', [str(BODYLAB), str(BODYLAB.parent / 'lab'), str(BODYLAB.parent / 'director'), *sys.path]):
            try:
                import brain
            except (ImportError, SystemExit) as missing:
                self.skipTest(f"the bots' modules do not load here: {missing}")
        self.brain = brain
        b = self.b = brain.Brain.__new__(brain.Brain)
        b.i, b.who, b.sights, b.state, b.react_at = 1, mock.Mock(), {}, 'hunt', 0.0
        b.who.reaction.side_effect = lambda now, expected: 0.2 if expected else 0.3
        self.addCleanup(brain.SC.pop, 'person_react', None)

    def see(self, who, now):
        self.b.react_at = now                 # what step() does when the target changes
        self.b.catch_sight((who, (0, 0, 0)), now)
        return round(self.b.react_at, 3)

    def test_a_new_face_takes_its_time_and_the_same_one_does_not_twice(self):
        self.assertEqual(self.see(2, 10.0), 10.3)
        self.assertEqual(self.see(2, 10.1), 10.3)       # still waiting
        self.assertEqual(self.see(2, 10.5), 10.5)       # ready
        self.assertEqual(self.see(2, 13.0), 13.2)       # lost for 2.5 s: they knew where to look

    def test_looking_to_and_fro_is_no_way_round_it(self):
        self.assertEqual(self.see(2, 10.0), 10.3)
        self.assertEqual(self.see(3, 10.05), 10.35)
        self.assertEqual(self.see(2, 10.1), 10.3)

    def test_the_way_back_to_you(self):
        brain, b = self.brain, self.b
        b.team = 0
        with mock.patch.dict(brain.POSES, {0: (0.0, 0.0, 0.0)}, clear=True), mock.patch.object(brain, 'team_of', lambda i: 0):
            b.who.side_m.return_value = 20.0
            self.assertEqual(b.back_to_you((30.0, 0, 0)), (0.0, 0.0, 0.0))
            self.assertIsNone(b.back_to_you((10.0, 0, 0)))
            b.team = 1
            self.assertIsNone(b.back_to_you((30.0, 0, 0)))
            b.team = 0
            b.who.side_m.return_value = None
            self.assertIsNone(b.back_to_you((30.0, 0, 0)))

    def test_your_side_is_yours_whatever_the_game_calls_it(self):
        t = self.brain.game_team
        self.assertEqual([t(0, 16), t(1, 16)], [16, 17])      # Alpha, on a host that names teams
        self.assertEqual([t(0, 17), t(1, 17)], [17, 16])      # you are Bravo
        self.assertEqual([t(0, 0), t(1, 0)], [0, 1])          # a host that doesn't
        self.assertEqual([t(0, None), t(1, None)], [0, 1])    # not known yet
        everyone = [t(i, 18) for i in range(12)]              # everybody alone
        self.assertEqual((everyone[0], len(set(everyone))), (18, 12))

    def test_off_unless_asked_for(self):
        self.assertEqual(self.brain.WHO, {})


if __name__ == '__main__':
    unittest.main()
