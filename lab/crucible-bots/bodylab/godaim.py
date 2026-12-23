# SPDX-License-Identifier: GPL-2.0-or-later
"""God aim (13 Dec 10:45): every bot's aim set INSIDE the game, every simulation tick.

The bot's facing (action +0x08 yaw, +0x0C pitch) and its aim origin (+0xA0..+0xAC, the eye point; player 0's action
carries his own there) are what the shot follows (STATUS 21:40: 0x9166C7 builds the unit control from them). Python
wrote them at ~15 Hz from outside, ~70-130 ms late. This cave runs in the sim tick itself, after the action cave
(actions.py) and its line-of-sight cave, right before the players update 0x914A80 applies the actions: for each
enabled slot it reads the target's and the shooter's live transform positions (T+0xE0), leads the target by its own
per-tick motion (velocity measured tick to tick; a jump of more than vmax per tick (respawn/teleport) is not
motion), and writes the exact yaw/pitch to the target's aim point plus the shooter's eye point. No reaction time, no
turn-rate limit. Python only picks the target (set/clear) and decides when to pull the trigger.

Slot k at data+0x40+k*0x40: +0 on, +4 player index, +8 &shooter pos, +0x10 &target pos, +0x18 eye height, +0x1C aim
height (above the target's feet), +0x20 lead (seconds), +0x24..+0x2C the target's velocity (m/s, from Python, smoothed:
11:00 the cave's own tick-to-tick difference was too noisy: t-erratic 0-40%), +0x30 unused,
+0x34 ticks aimed, +0x38 vmax^2 (m per tick), +0x3C scratch, +0x40 eye forward offset (m), +0x44 minimum
horizontal distance, +0x48 write the eye point (1) or leave it (0), +0x4C eye only (1: the yaw/pitch stay Python's;
jumping bots shot the ground: the eye point Python wrote per brain step went stale mid-jump), +0x50 address of the target's own velocity
(its rigid body +0x230, m/s; read every tick by the cave, instead of the Python velocity at +0x24, which lags
an erratic target by up to 0.4 s). Slots are 0x60 apart. data+0: on, +4: slot count.
A place that reads as no number (a target whose memory was just given back) leaves that bot's aim as it was for the
tick; before, the number went into its action, and brain.py took the lock-on away from that bot for the rest of the run.
10:50: with the eye point written exactly at the head (no forward offset) a still dummy took 0/12: the shot likely
starts inside the shooter's own head. brain.py has always put it 0.5 m ahead, as player 0's camera sits.
"""
import ctypes, math, struct
from ctypes import wintypes as wt
import actions, goto, phantom

CAVE = bytes.fromhex(
    '575652514150415153415448bb3333333333333333803b010f8594010000448b6304488d73404585e40f8483010000833e010f856e0100004c8b4608'
    '4c8b4e10f3410f1001f3410f104904f3410f105108488b56504885d2741ff30f101af30f106204f30f106a08f30f115e24f30f116628f30f116e2ceb'
    '0ff30f105e24f30f106628f30f106e2cf30f107620f30f59def30f59e6f30f59eef30f58c3f30f58ccf30f58d5f30f58561cf3410f1018f3410f1060'
    '04f3410f106808f30f586e18f30f5cc3f30f5cccf30f10f0f30f59f0f30f10f9f30f59f9f30f58f7f30f51f6f3440f104640f3440f10cef3440f5f4e'
    '44f3450f5ec1f3440f10d0f3450f59d0f3440f58d3f3440f10d9f3450f59d8f3440f58dcf30f5cd58b460469c0e0000000488d440720837e4c01744d'
    'f30f114e3cd9463cf30f11463cd9463cd9f3d95e3cf30f107e3cf30f11563cd9463cf30f11763cd9463cd9f3d9e0d95e3cf30f10763cf30f10dff30f'
    '58de0f2edb7a37f30f117808f30f11700c837e48017524f3440f1190a0000000f3440f1198a4000000f30f11a8a8000000c780ac0000000000803fff'
    '46344883c66041ffcce974feffff415c5b41594158595a5e5f48b81111111111111111ffe0')
SLOTS = 16


def pos_addr(game, index):
    """Address of players[index]'s body position (transform +0xE0), or None (no body)."""
    p, base = game.p, game.base
    r = phantom.player0(game) + index * phantom.STRIDE
    uh = p.u(r + 0x644, 'I')
    if uh in (0, 0xFFFFFFFF):
        return None
    unit = goto._object(p, base, uh)
    th = p.u(unit + 0x2C, 'I')
    return p.u(base + goto.TRANSFORM_BASE, 'Q') + (th & 0x1FFF) * p.u(base + goto.TRANSFORM_STRIDE, 'I') + 0xE0


def vel_addr(game, index):
    """Address of players[index]'s rigid-body velocity (rb +0x230, the vector firetest.teleport zeroes), or 0."""
    try:
        import firetest
        rb = firetest.body_of(game, index)[1]
        # 18:20: run 18:16 crashed in this cave reading 0x230 - a target with no rigid body gave 0 + 0x230
        return rb + 0x230 if rb and rb > 0x10000 else 0
    except (OSError, ImportError):
        return 0


def eye_height(game):
    """Player 0's own eye height above his feet, from his action's aim origin (+0xA8) and his body position."""
    p = game.p
    z_eye = struct.unpack('<f', p.read(game.base + actions.UPDATE + 0x20 + 0xA8, 4))[0]
    pz = actions.pose(game, 0)
    h = z_eye - pz[0][2] if pz else None
    return h if h is not None and 1.0 < h < 2.2 else 1.6


class GodAim:
    def __init__(self, game, act):
        self.g, self.p, self.act = game, game.p, act
        k32 = ctypes.WinDLL('kernel32', use_last_error=True)
        k32.VirtualAllocEx.restype = ctypes.c_void_p
        k32.VirtualAllocEx.argtypes = [wt.HANDLE, ctypes.c_void_p, ctypes.c_size_t, wt.DWORD, wt.DWORD]
        self.data = k32.VirtualAllocEx(self.p.h, None, 0x1000, 0x3000, 0x04)
        self.code = k32.VirtualAllocEx(self.p.h, None, 0x1000, 0x3000, 0x40)
        if not self.data or not self.code:
            raise OSError('VirtualAllocEx failed')
        self.p.write(self.data, struct.pack('<II', 0, SLOTS).ljust(0x40 + SLOTS * 0x60, b'\0'))
        self.slot_of = {}
        self.chained = None

    def install(self):
        """Chain after the action cave's line-of-sight cave (or the action cave itself): its final jump to the players
        update 0x914A80 now goes through this cave, which jumps there."""
        a, base = self.act, self.g.base
        target = struct.pack('<Q', base + actions.TARGET)
        # since the ray cave sits after the line-of-sight cave, the jump to the players update
        # is in the RAY cave; looking only in the line-of-sight cave failed ('no jump to 0x914A80'), so the lock-on was
        # off at the start of every match and the bots aimed with the slow Python aim (in sight but not firing 0.74).
        # The last cave of the chain that holds the jump is the one to chain after.
        host, i = None, -1
        for h_ in (getattr(a, 'ray_code', None), a.los_code, a.code):
            if h_:
                i = self.p.read(h_, 0x200).rfind(target)
                if i >= 0:
                    host = h_
                    break
        if host is None:
            raise OSError('no jump to 0x914A80 in the action caves')  # 56578, unverified
        c = bytearray(CAVE)
        for tag, v in ((b'\x33' * 8, self.data), (b'\x11' * 8, base + actions.TARGET)):
            j = c.index(tag); c[j:j + 8] = struct.pack('<Q', v)
        self.p.write(self.code, bytes(c))
        self.p.write(host + i, struct.pack('<Q', self.code))
        self.chained = (host + i, target)
        self.p.write(self.data, b'\x01')

    def uninstall(self):
        if self.chained:
            self.p.write(self.data, b'\x00')
            self.p.write(self.chained[0], self.chained[1])
            self.chained = None

    def _slot(self, i):
        if i not in self.slot_of:
            self.slot_of[i] = len(self.slot_of)
        return self.data + 0x40 + self.slot_of[i] * 0x60

    def aim(self, i, target_index, eye=1.6, aim_z=1.5, lead=0.15, vel=(0.0, 0.0, 0.0), fwd=0.5, set_eye=True, game_vel=True,
            origin_p0=False):
        """Bot i aims at players[target_index] every tick from now on, led by vel (m/s) x lead (s). False when either
        has no body."""
        s_, t_ = pos_addr(self.g, i), pos_addr(self.g, target_index)
        if s_ is None or t_ is None:
            self.clear(i)
            return False
        if origin_p0:
            # a LOCALIZED bot's shot may start at the local camera,
            # i.e. yours (player 0's action +0xA0 is your eye point). Aim from there instead of from the bot.
            s_, eye, set_eye = self.g.base + actions.UPDATE + 0x20 + 0xA0, 0.0, False
        return self.aim_at(i, s_, t_, eye, aim_z, lead, vel, fwd, set_eye,
                           vel_addr(self.g, target_index) if game_vel else 0)

    def aim_at(self, i, s_, t_, eye, aim_z, lead, vel, fwd=0.5, set_eye=True, vaddr=0):
        """Bot i (position address s_) aims at the position at address t_ (any transform +0xE0, e.g. an enemy's)."""
        a = self._slot(i)
        self.p.write(a + 4, struct.pack('<IQQfff3f', i, s_, t_, eye, aim_z, lead, *vel))
        self.p.write(a + 0x40, struct.pack('<ffIIQ', fwd, 0.05, 1 if set_eye else 0, 0, vaddr))
        self.p.write(a, struct.pack('<I', 1))
        return True

    def eye_only(self, i, eye=1.6):
        """Write only bot i's eye point (its own head, every tick); its yaw/pitch stay what Python commands."""
        s_ = pos_addr(self.g, i)
        if s_ is None:
            self.clear(i)
            return False
        a = self._slot(i)
        self.p.write(a + 4, struct.pack('<IQQfff3f', i, s_, s_, eye, 0.0, 0.0, 0.0, 0.0, 0.0))
        self.p.write(a + 0x40, struct.pack('<ffIIQ', 0.0, 0.05, 1, 1, 0))
        self.p.write(a, struct.pack('<I', 1))
        return True

    def game_velocity(self, i):
        """The target velocity the cave used last tick for bot i (when it reads the game's own)."""
        return struct.unpack('<3f', self.p.read(self._slot(i) + 0x24, 12)) if i in self.slot_of else None

    def clear(self, i):
        if i in self.slot_of:
            self.p.write(self._slot(i), struct.pack('<I', 0))

    def sane(self, i):
        """14 Dec 17:40: what the cave last wrote for bot i (action yaw +0x08, pitch +0x0C, eye +0xA0..+0xA8) is finite
        and in range. The two 13 Dec runs with the cave on dropped to orbit after 4-6 min, cause unknown; a NaN or huge
        value in a bot's action is the first suspect, so the brain clears the slot and turns the cave off for that bot
        when this is False."""
        try:
            a = self.p.read(self.g.base + actions.UPDATE + 0x20 + i * 0xE0, 0xB0)
        except OSError:
            return True
        yaw, pitch = struct.unpack_from('<2f', a, 0x08)
        eye = struct.unpack_from('<3f', a, 0xA0)
        ok = all(math.isfinite(v) for v in (yaw, pitch) + eye)
        return ok and abs(yaw) < 100.0 and abs(pitch) < 3.2 and all(abs(v) < 1e5 for v in eye)

    def ticks(self, i):
        return self.p.u(self._slot(i) + 0x34, 'I') if i in self.slot_of else 0
