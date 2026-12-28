# SPDX-License-Identifier: GPL-2.0-or-later
# ADDRESS PROVENANCE: build 56578 (the 01.33 eboot), read from the client's own code. The session's part is run against that code
# on made-up sessions (tests/test_crucible_bots_together.py); all of it was used in a running game by one person, without a second one.
"""Bots every player sees: they join the fireteam's session as players of the console that holds it.

  python together.py 3      three bots play along with the fireteam (in an activity, on the PC of whoever holds the session)
  python together.py 0      they leave
  python together.py look   who is on the session's list
  python together.py people how many people are in the session, and whether it is held here (matchbots.py asks)
  python together.py join   on a friend's PC, once in each start of the game: it lets the bots in

phantom.add_bot makes a player inside one game, whom no other game knows. Here two things happen instead:

1. The activity host lists the bots as members of the activity (`fireteam-bots N` in its control file). No game makes a
   player of somebody it does not list.
2. The console that holds the session puts them on the session's player list (together.c). The game sends the list to the
   others by itself, and every game makes the players; the responder tells them what the bots wear. Every game needs let_in for that.

The brains (brainsrun.py) drive them like the others: they are players of this game too, and their bodies move here."""
import os
import struct
import sys
import time

import phantom

MAKE = 0xB82FB0                                              # (the list, the list + 8, what the other has, the message)
SITES = (0xB71E29, 0xB71E6A)                                 # the two calls of it (0xB71C70 sends the message)
PUT = 0x90EE70                                               # puts a player into this game's world: (index, record, update)
PUT_SITES = (0xBA9E8F, 0x9067BD)                             # the calls of it: for a player on the list; and again from the game's own copy
# A game takes one player of a console and no more: "player control collision" if the machine and the seat, or the controller,
# are somebody's already (0xBA973A), and the watcher waits with one whose controller another of his console has (0xBA6EFB).
ONE_EACH = (0xBA96F1, '0f85de040000', 'e9df04000090'), (0xBA6EFB, '7414', '9090')
GUARDS = 'guard7d', 'guard829', 'guardbe10', 'guard65b', 'guard5f5', 'guard65c', 'guard7de', 'guard82b', 'guard2fa', 'guard13d', 'guardcac', 'yourprompts'
TRAMP = 0x18D4740                                            # code padding behind the guards' (guardcac.py has 0x18D4700)
ADD, OUT, LOOK, MOST = 1, 2, 3, 20
MANY = 11                                                    # bots of one console (together.c: BOTS)
WHY = {0: 'done', 1: 'there is no session: load into an activity first', 2: 'another console holds the session: run this on the PC of whoever does',
       3: 'you are not in the activity yet', 4: 'the activity is full'}
# together.c, compiled as it says; tell at 0, enter at ENTER, together at ENTRY.
CODE = bytes.fromhex(
    '41544989f94989f24989d3554989cc538bbf0c5d000083ff13775d4863c7498db1541c0000498d91641c00004869c068010000498d9c018c01000031c08b2b908b0e0fa3c173'
    '098b0a39f9750389039083c0014881c2e800000083f81475e14c89e14c89da4c89d64c89cf41ffd0892b5b5d415cc30f1f005b4c89cf5d415c41ffe066662e0f1f8400000000'
    '000f1f004c8b56284189f94989c8664183fa01740f4489cf41ffe0660f1f840000000000498d820000f9f4483dffff130077e24881ecf80000004989e3488dbc24e80000004c'
    '89d80f1f40000fb60e4883c0014883c6018848ff4839f875ed49c1ea1031c00fb77c24124c89de4488d0b44031c766897c24124489cf41ffd04881c4f8000000c366662e0f1f'
    '84000000000066904157415641554154554889f5534881ec18010000488b06488b901815800248894424084885d2743448638280b1050083f8ff74284869c058820100488d84'
    '02882a0100488b38488b442408480530f17500ffd04885c00f85200200004531ffc7451cffffffff660f76c04c8d6570488d453048c74514ffffffff0f1145200f11004883c0'
    '200f1140f04939c475f04d85ff0f84f1010000458b870c5d00004d8db7541c000044894518418b87541c0000894514498d87641c0000418b8f541c000048894424384889c231'
    'c0eb160f1f0083c0014881c2e800000083f8140f84cf0100000fa3c173e88b324139f075e1488b72f86683fe010f849c01000089451cc7451000000000418b972886000083fa'
    '057f1fba02000000b8020000008955104881c4180100005b5d415c415d415e415fc3418b972886000083fa097fd54183f81377cf83f8ff0f84cf0300004c63e8498d875c1c00'
    '00c74424280000000031db4d69ede800000048890424488d44245048894424184d01fd4c89ef4c29e848f7df488944242048897c24300f1f40004d8b0424418b1631f6488b04'
    '240f1f000fa3f2730c488b084939c80f840f01000083c6014805e800000083fe1475e14d85c0beffffffff0f94c2837d08010f843401000089749d204883c3014983c4184883'
    'fb1475aa48634518418b16488b4c24384889c64869c0680100004d8d84078c01000031c0eb1b0f1f84000000000083c0014881c1e800000083f8140f84ca0200000fa3c273e8'
    '8b3939fe75e2488b79f86683ff010f84980200008b542428418900498dbf24620000498d87245d000085d274190f1f00c700ffffffff4883e880c740c0ffffffff4839f875ea'
    '418b068945148b4510e9a4feffff4c8db820060000e9d7fdffffc7451001000000b801000000e987feffff4881ee0000070b4881feffff13000f8750feffffe91efeffffb8ff'
    'ffffffe941feffff0f1f40008b45084d85c00f94c283f801743a83f8030f94c008d00f85f8feffff83feff0f84effeffff488b4424084c89ff4805402ab800ffd0c744242801'
    '000000e9d6feffff660f1f440000395d0c760583fb0a7e07b801000000ebb583feff0f85a101000084d20f8599010000418b063dffff0f000f84d8010000488b742420498d85'
    'a01c0000498d8dd01c00000f1f440000488b104889940660e3ffff4883c0084839c875ec488b7c24304c8d9c2480000000498d85781c0000498db5081d0000498d0c3b0f1f44'
    '00000fb61088940188e3ffff4883c0014839f075ed498b4424084c895c24104c89e148898424e8000000498b44241048898424f0000000498b85301d00004889442440498b85'
    '381d0000450fb78dd01c00004889442448486345184869c068010000498d84078c0100008b38c700ffffffff410fb695701c0000488b442408897c242c8b75184c89ff524489'
    'ca48057026b80066c1ea0383e201524489ca66c1ea0283e201524489ca4183e10166c1ea0483e2015231d24c8b442438ffd04c8b5c24304883c42085c00f88a200000089dabf'
    'abaaaaaa4883ec0889d9480fafd7488b7c24104d89d9418bb5581c000041b8ff0100004983c4184c8d97602bb800bfffffffff48c1ea218d145229d1488d5424485283c10189'
    'f289c6574c89ff6a008944243041ffd28b4424304883c42089449d204883c301e9cdfcffff89749d204983c4184883c301e9bcfcffff4881ef0000070b4881ffffff13000f87'
    '54fdffffe923fdffffb8ffffffffe945fdffff486345188b7c242c4869c068010000498d84078c0100008938c7451004000000e9cafcffffba03000000b803000000e9f2fbff'
    'ff')
ENTER, ENTRY = 0x90, 0x120


def bot_ids(n):
    """(player, account, character) of bot n, as the servers have them (d1_mp::identity::bot_ids)."""
    return tuple(first + (n << 16) for first in (0x0B070001, 0xD1B0700000001001, 0xD1B0700000001501))


def order(base, what, count):
    """The page together.c works on: what to do, room for its answer, and the bots' ids."""
    return struct.pack('<QII', base, what, count) + struct.pack('<4i', 0, 0, -1, -1) + struct.pack(f'<{MOST}i', *[-1] * MOST) \
        + b''.join(struct.pack('<3Q', *bot_ids(n)) for n in range(MOST))


def answer(page):
    """{why, players (a bit each), console, me, bots: [player index]} out of the page."""
    why, there, console, me = struct.unpack_from('<iIii', page, 16)
    return {'why': why, 'players': there, 'console': console, 'me': me, 'bots': [i for i in struct.unpack_from(f'<{MOST}i', page, 32) if i >= 0]}


def call_to(site, target):
    return b'\xe8' + struct.pack('<i', target - (site + 5))


def way(ours, theirs, fifth):
    """What the patched calls reach: on to our function, with the game's own as its argument behind the others (r8, or rcx: the fourth)."""
    return (b'\x49\xb8' if fifth else b'\x48\xb9') + struct.pack('<Q', theirs) + b'\x48\xb8' + struct.pack('<Q', ours) + b'\xff\xe0'


def let_in(game):
    """This game takes several players of one console. Every game of the fireteam needs it, the friends' as well."""
    p, base = game.p, game.base
    for at, was, new in ONE_EACH:
        now = p.read(base + at, len(was) // 2).hex()
        if now == was:
            game.g['patch_code'](p, base + at, bytes.fromhex(new))
        elif now != new:
            raise OSError(f'the game\'s code at {at:#x} is not as expected ({now})')


def guards(game, say):
    """The crash guards that everything with a bot's body in it needs (brain.py puts in the same)."""
    import importlib
    for name in GUARDS:
        importlib.import_module(name).install(game, say)


class Together:
    def __init__(self, game, say=print):
        self.game, self.say, self.p, self.base = game, say, game.p, game.base
        self.code = self._installed() or self._install()

    def _installed(self):
        """Our code from an earlier call in this game: the two calls go to the padding, and that names it."""
        if any(self.p.read(self.base + s, 5) != call_to(s, TRAMP) for s in SITES) or \
                any(self.p.read(self.base + s, 5) != call_to(s, TRAMP + 0x20) for s in PUT_SITES):
            return 0
        code = struct.unpack('<Q', self.p.read(self.base + TRAMP, 22)[12:20])[0]
        return code if self.p.read(code, len(CODE)) == CODE else 0

    def _install(self):
        p, base = self.p, self.base
        theirs = {**dict.fromkeys(SITES, MAKE), **dict.fromkeys(PUT_SITES, PUT)}
        if any(p.read(base + s, 5) != call_to(s, f) for s, f in theirs.items()) or any(p.read(base + TRAMP, 0x40)):
            raise OSError('the game\'s code is not as expected (another version of this tool ran in this game?); nothing changed')
        code = p.alloc(0x1000, code=True)
        if not code:
            raise OSError('no memory in the game')
        p.write(code, CODE)
        patch = self.game.g['patch_code']
        patch(p, base + TRAMP, way(code, base + MAKE, True))
        patch(p, base + TRAMP + 0x20, way(code + ENTER, base + PUT, False))
        for s in theirs:
            patch(p, base + s, call_to(s, TRAMP + 0x20 * (s in PUT_SITES)))
        return code

    def ask(self, what, count=0):
        """Have the game do it, once, on the thread that owns the session."""
        page = self.p.alloc(0x1000)
        if not page:
            raise OSError('no memory in the game')
        blank = order(self.base, what, count)
        self.p.write(page, blank)
        phantom.call_live(self.game, self.code + ENTRY, 0, self.say, rsi=page, absolute=True)
        return answer(self.p.read(page, len(blank)))


def tell_host(control, seats, wait=60.0):
    """Has the server list them: `seats` in the fireteam in all, people and bots (0: no bots), so that a player who joins
    takes a bot's place. It takes the file when it gets to it (that can be many seconds), and a game puts nobody in its
    world whom the server does not list."""
    import session
    session.order(control, f'fireteam-bots {seats}\n')
    end = time.time() + wait
    while os.path.exists(control):
        if time.time() > end:
            raise OSError('the server did not take the order')
        time.sleep(0.2)
    time.sleep(3)                                        # and the games are told by it


def bodies(game, indices):
    """{player index: has a body} of those players."""
    there = {r['i']: r for r in phantom.players(game)['players']}
    return {i: i in there and there[i]['active'] and there[i]['unit_644'] not in (0, 0xFFFFFFFF) for i in indices}


def people(game, say=print):
    """(how many people the session has, does this console hold it)."""
    got = Together(game, say).ask(LOOK)
    if got['why'] not in (0, 2):
        raise OSError(WHY.get(got['why'], got['why']))
    return bin(got['players'] & 0xFFFFF).count('1') - len(got['bots']), got['why'] == 0


def play_along(game, control, count, say=print, wait=6.0, at=None):
    """`count` bots in the fireteam. Returns their player indices. The game makes them players of the world by itself, and here
    they get their bodies, like phantom's bots (at: {player index: a spot on the floor}); the others are sent them."""
    count = min(count, MANY)
    if not count:
        tell_host(control, 0)
    t = Together(game, say)
    now = t.ask(LOOK)
    if now['why']:
        raise OSError(WHY.get(now['why'], now['why']))
    if count:
        let_in(game)
        guards(game, say)
        tell_host(control, bin(now['players'] & 0xFFFFF).count('1') - len(now['bots']) + count)
    got = t.ask(ADD if count else OUT, count)
    say(f"{len(got['bots'])} bots on the session's list (players {got['players']:#b}, you are {got['me']}): {WHY.get(got['why'], got['why'])}")
    end = time.time() + wait
    while time.time() < end:
        there = {r['i'] for r in phantom.players(game)['players'] if r['active']}
        if there.issuperset(got['bots']):
            break
        time.sleep(0.5)
    has = bodies(game, got['bots'])
    for i in got['bots']:
        if has[i]:
            continue
        if i not in there:
            say(f'  player {i} did not come into the world')
            continue
        phantom.dress(game, i, say)
        phantom.spawn_body(game, i, say, at=(at or {}).get(i), offset=(2.0 + i % 3, (i - 3) * 1.2))
    return got['bots']


def main():
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'lab'))
    import lab
    what = sys.argv[1] if len(sys.argv) > 1 else 'look'
    if what not in ('look', 'join', 'people') and not (what.isdigit() and int(what) <= MANY):
        sys.exit(__doc__)
    try:
        game = lab.Game()
        if what == 'look':
            got = Together(game).ask(LOOK)
            print(WHY.get(got['why'], got['why']), got)
        elif what == 'people':
            print('people %d held %d' % people(game))
        elif what == 'join':
            let_in(game)
            print('this game lets the bots in')
        else:
            play_along(game, lab.run_folder()[1], int(what))
    except OSError as e:
        sys.exit(f'bots: {e}')


if __name__ == '__main__':
    main()
