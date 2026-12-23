# SPDX-License-Identifier: GPL-2.0-or-later
"""What the bots' tools change in a body, done by the game's own thread between two frames (bodyops.c, compiled below).

  ops = BodyOps(act)         act: the brains' hook (actions.Actions), whose chain runs our page once per tick when it is armed
  ops.put(player, xyz)       its body there, standing still      ops.shift(player, dxyz)   moved by that much
  ops.speed_z(player, v)     its upward speed                    ops.reserve(player, floor, fill)  the held weapon's rounds
  ops.magazine(player, floor, fill, gun)  the rounds in the magazine of that gun, while it holds it
  with ops.together(): ...   several in one tick, waited for once at the end

The game packs its memory while it runs, so a body can be somewhere else a
moment after its address was worked out, and its old place holds another one. Every put from outside took four writes; at the
Labyrinth's exit, with the next area loading, a body with no type (its first bytes 0) was taken out of the world and the game
ended at 0xCAC832. What is asked for here is looked up and written in one go by the thread that owns it."""
import contextlib, ctypes, struct, time
from ctypes import wintypes as wt
import phantom

PUT, SHIFT, SPEED_Z, RESERVE, MAGAZINE = 1, 2, 3, 4, 5
SLOTS, FIRST, PER_KIND = 80, 0x100, 16
WHY = {1: 'no such player', 2: 'no body', 3: 'no weapon', 4: 'enough rounds', 5: 'no transform', 6: 'its physics are another body\'s',
       7: 'out of the world for now', 8: 'no rigid body', 9: 'its rigid body has no type or no world', 10: 'unknown order', 11: 'another gun in its hands'}
CODE = bytes.fromhex(
    '8d56ff488b8ff897680231c083fafd77498b87009868024885c9743c83f820753789f04863971898680225ff1f000048c1e0054801c8488b48084821ca4829d074188b502439'
    'f2ba00000000480f45c2c30f1f800000000031c0c30f1f440000f30f1007f30f5806f30f1107f30f104704f30f584604f30f114704f30f104708f30f584608f30f114708c30f'
    '1f440000488b8780ea7302ba010000004885c00f848b020000488b48084885c90f847e0200008b46084989f083f80f0f876f0200004869c0f02a00005553488d840144060000'
    '4883ec108b30e823ffffffba020000004885c00f8439020000458b4804418d51fc83fa010f865c020000448b502c4183faff0f84ae020000488b8728226902ba050000004885'
    'c00f8405020000488b87887b64024885c00f84f5010000488b9f282269024489d5448b9f30226902488b87887b640281e5ff1f0000488d04a88b30e8a8feffffba0600000048'
    '85c00f84be0100008b482c4439d10f85b20100000fb68820020000ba0700000084c90f859e010000486388f0010000488bb0800100004885f60f842502000085c90f881d0200'
    '008b8088010000ba0800000039c80f8e6c01000048c1e106ba09000000488d440e20488b084885c90f8452010000488b014885c00f8446010000488b41104885c00f84390100'
    '004183f9030f84e1010000418d41ffba0a00000083f8010f871d0100004c89c6488d542404488db9cc010000488d81c00100004829ce4829caf30f10840650feffff4183f901'
    '7508f30f1008f30f5cc1f30f11840240feffff4883c0044839c775d7f30f105c2404f30f105424084489d8f30f1081c0010000f30f104c240c480fafc5f30f58c34801d8f30f'
    '1181c0010000f30f1081c4010000f30f58c2f30f1181c4010000f30f1081c8010000f30f58c1f30f1181c8010000f30f1080c0000000f30f58c3f30f1180c0000000f30f1080'
    'c4000000f30f58c2f30f1180c4000000f30f1080c8000000f30f58c1f30f1180c8000000f30f1080e0000000f30f58c3f30f1180e0000000f30f1080e4000000f30f58c2f30f'
    '1180e4000000f30f1080e8000000f30f58c1f30f1180e80000004183f901741131d24883c41089d05b5dc30f1f0089d0c3c781300200000000000031d2c78134020000000000'
    '00c7813802000000000000ebcf0f1f008bb03c080000e89dfcffffba030000004885c074b7418b481c39f17409ba0b00000085c975a631d24183f9040f95c2488d8c90902400'
    '008b0185c07837f3410f2c7010ba0400000039c67e80f3410f2c401431d28901e971ffffff0f1f440000ba05000000e962ffffffba08000000e958ffffffba04000000e94eff'
    'fffff3410f10401031d2f30f118138020000e939ffffff0f1f440000554889e541564189d641554531ed41544c8da6000b000053488d9e0001000048896e30eb0c0f1f004883'
    'c3204c39e3742e833b0175f24889de4c89f7e85ffcffff83f80189430cb80200000083d8ff4883c3204183c5018943e04c39e375d25b4489e8415c415d415e5dc3')
ENTRY = 0x3f0


class BodyOps:
    def __init__(self, game, target):
        """Code and a page in the game. `target`: where the hook's chain goes on (an address); the chain comes in at self.cave."""
        self.p, self.base = game.p, game.base
        k32 = ctypes.WinDLL('kernel32', use_last_error=True)
        k32.VirtualAllocEx.restype = ctypes.c_void_p
        k32.VirtualAllocEx.argtypes = [wt.HANDLE, ctypes.c_void_p, ctypes.c_size_t, wt.DWORD, wt.DWORD]
        self.data = k32.VirtualAllocEx(self.p.h, None, 0x1000, 0x3000, 0x04)
        code = k32.VirtualAllocEx(self.p.h, None, 0x1000, 0x3000, 0x40)
        if not self.data or not code:
            raise OSError(f'VirtualAllocEx failed ({ctypes.get_last_error()})')
        self.cave = code + 0x800
        self.p.write(code, CODE)
        self.p.write(self.cave, phantom._cave(self.data, target, 0))
        # once, when armed: bodyops(0, the page, the game's base)
        self.p.write(self.data, struct.pack('<BxxxIIxxxxQQI', 0, 0, 0, code + ENTRY, self.data, self.base & 0xFFFFFFFF))
        self.live, self.held, self.last, self.failed, self.done = False, None, {}, {}, 0

    def _arm(self):
        if self.p.read(self.data, 1)[0] in (0, 3):
            self.p.write(self.data, b'\x01')

    def post(self, what, player, *v, gun=0):
        """Asked for, not waited for. One of a kind per player: a newer one takes the place of one that has not run."""
        if not self.live or not 0 <= player < PER_KIND:
            raise OSError('the brains\' hook is not in')
        slot = (what - 1) * PER_KIND + player
        a = self.data + FIRST + 32 * slot
        self.p.write(a, b'\0' * 4)
        self.p.write(a + 4, struct.pack('<IIi3fI', what, player, 0, *(list(v) + [0.0] * 3)[:3], gun & 0xFFFFFFFF))
        self.p.write(a, b'\x01')
        self._arm()
        return slot

    def settle(self, slots, timeout=0.12):
        """{slot: why not (0 = done)}; what did not run in time is taken back."""
        out, end = {}, time.time() + timeout
        left = list(dict.fromkeys(slots))
        while left:
            for s in list(left):
                state, _, _, why = struct.unpack('<IIIi', self.p.read(self.data + FIRST + 32 * s, 16))
                if state in (2, 3):
                    out[s] = why
                    left.remove(s)
            if not left:
                break
            if time.time() > end:
                for s in left:
                    self.p.write(self.data + FIRST + 32 * s, b'\0' * 4)
                    out[s] = -1
                break
            self._arm()
            time.sleep(0.002)
        for s, why in out.items():
            if why:
                w = 'the game did not run it in time' if why < 0 else WHY.get(why, why)
                self.failed[w] = self.failed.get(w, 0) + 1
            else:
                self.done += 1
        return out

    @contextlib.contextmanager
    def together(self):
        self.held = []
        try:
            yield self
        finally:
            slots, self.held = self.held, None
            self.last = {s % PER_KIND: why for s, why in self.settle(slots).items()}        # {player: why not (0: done)}

    def _do(self, what, player, *v):
        s = self.post(what, player, *v)
        if self.held is not None:
            self.held.append(s)
            return True
        why = self.settle([s])[s]
        if why:
            raise OSError('the game did not run it in time' if why < 0 else WHY.get(why, str(why)))
        return True

    def put(self, player, at):
        return self._do(PUT, player, *[float(x) for x in at[:3]])

    def shift(self, player, by):
        return self._do(SHIFT, player, *[float(x) for x in by[:3]])

    def speed_z(self, player, v):
        self.post(SPEED_Z, player, float(v))              # (45 times a second for a moment: not waited for)

    def reserve(self, player, floor, fill):
        self.post(RESERVE, player, float(floor), float(fill))

    def magazine(self, player, floor, fill, gun):
        self.post(MAGAZINE, player, float(floor), float(fill), gun=gun)


def of(game):
    """The running hook's, or None (a tool used by hand, without the brains)."""
    ops = getattr(game, 'body_ops', None)
    return ops if ops is not None and ops.live else None
