# SPDX-License-Identifier: GPL-2.0-or-later
# ADDRESS PROVENANCE: every eboot address, offset and code site in this file is for build 56578 (the 01.33 eboot).
# Source: unverified. Read from the client's code in live lab sessions (emulator a5784ec); no Ghidra export or
# capture backs them yet. Re-derive before trusting them (see README.md).
"""Player actions for the second Guardian (crucible-bots): the per-tick simulation update's player_actions.

Code (01.33 eboot): the sim tick 0x74BE60 calls the players update 0x914A80 at 0x74C092 with rdi = the tick's
update block (eboot 0x26C70E0). In it: +0x10 = valid-player mask, +0x20 + i*0xE0 = player i's action (0xDC bytes
copied at 0x9158FC; checked by 0x914550; flags at +4 and +0x78). 0x915820.. applies each valid player's action to
that player's unit (+0x644). Player 1 never gets one (no console sends it), so his body stands still.

Hook (persistent while on): 0x74C092 'call 0x914A80' -> trampoline in code padding 0x18D4300 -> cave in our own
memory: when data[0] == 1, copy player 0's action into slot data[4], set its mask bit, then apply up to 16
(offset, dword) overrides from data+0x20, count ticks at data+8; then jump to 0x914A80 as before.
"""
import struct, time
import goto, phantom

UPDATE = 0x26C70E0  # 56578 eboot address, unverified
SITE, TARGET = 0x74C092, 0x914A80  # 56578 eboot address, unverified
TRAMP = 0x18D4300  # 56578 eboot address, unverified
CAVE = bytes.fromhex('48b8000000000000a5a58038017562575341544989f8448b6010488d58404585e47447448b0b498d70204d69d1e00000004a8d3c164989fbb91c000000fcf348a5450fab4810488d73048b0e83f9ff740d8b56044189140b4883c608ebec4881c30001000041ffccebb4ff4008415c5b5f48b8804a910000005a5affe0')
# data: +0 on, +8 ticks, +0x10 N slots; slot k at +0x40 + k*0x100: u32 player index, then (u32 offset, u32 value)..., 0xFFFFFFFF


# 05:05: the game's own line-of-sight test, run for a request table every tick (chained after the action cave):
# 0x3F2680(_, entity a, entity b) -> al = 1 when a can see b (a Havok ray with the line-of-sight mask, both
# ignored; loscheck.py: you vs you 1, a bot 1 m away 1, across buildings 0).
LOS_FN = 0x3F2680  # 56578 eboot address, unverified
LOS_CAVE = bytes.fromhex('5756525141504151534154415548bb1111111111111111448b234183fc20760641bc200000004531ed4585e47428428b74eb10428b54eb1431ff48b82222222222222222ffd04288842b0008000041ffc54539e572d8ff4308415d415c5b41594158595a5e5f48b83333333333333333ffe0')
# los data: +0 count (<= 32), +8 ticks, +0x10 pairs (u32 a, u32 b), +0x800 one result byte per pair

# The game's ray query 0x20FAE0(rdi = query, rsi = result) -> al hit, run for a request table on the game's own thread,
# chained after the line-of-sight cave. Query (0x30 bytes, as 0x4D0163 and the LOS function 0x3F2680 build it):
# +0 from (x, y, z, 1.0), +0x10 to (x, y, z, 1.0), +0x20 byte 1, +0x24 u32 collision filter (LOS 0x20000080; the
# ground check: the unit's layer byte +0x18C | 0x80), +0x28 u32 bits 0-11 / 12-23 entity ids the ray ignores (0xFFF =
# none), bit 25 = the plain path (+0x2B & 6). Result: +0 point, +0x10 normal, +0x28 f32 fraction, +0x40 hit, +0x44
# collider. One-shot: the cave runs the queued rays once, then clears the count (ray data +0) and bumps +8.
# Addresses are build 56578 (eboot 01.33 here), read statically; the query/result layout is from those two callers.
RAY_FN = 0x20FAE0  # 56578 eboot address, unverified
RAY_CAVE = bytes.fromhex('5756525141504151534154415548bb1111111111111111448b234585e4744c4183fc40760641bc400000004531ed4489e8486bf830488dbc3b00010000486bf060488db4330010000048b82222222222222222ffd04288842b0028000041ffc54539e572c9c70300000000ff4308415d415c5b41594158595a5e5f48b83333333333333333ffe0')
# ray data: +0 count (<= 64), +8 ticks, +0x100 queries (0x30 each), +0x1000 results (0x60 each), +0x2800 hit bytes
RAY_LOS_FILTER = 0x20000080  # 56578 collision filter value, unverified
RAY_NOIGNORE = 0x02FFF000  # 56578 collision ignore value, unverified


def page_for(bodies):
    """Bytes for the data of that many: one page held 15, and the sixteenth's words went past its end."""
    return (0x40 + bodies * 0x100 + 0xFFF) & ~0xFFF


class Actions:
    def __init__(self, game, index):
        self.g, self.p, self.base, self.index = game, game.p, game.base, index
        self.data = self.p.alloc(page_for(len(index) if isinstance(index, (list, tuple)) else 1))
        self.code = self.p.alloc(0x1000, code=True)
        if not self.data or not self.code:
            raise OSError('no memory in the game')
        c = bytearray(CAVE)
        for i in range(len(c) - 7):
            tag = c[i + 6:i + 8]
            if tag == b'\xa5\xa5':
                c[i:i + 8] = struct.pack('<Q', self.data)
            elif tag == b'\x5a\x5a':
                c[i:i + 8] = struct.pack('<Q', self.base + (struct.unpack_from('<Q', c, i)[0] & 0xFFFFFFFFFFFF))
        # chain the line-of-sight cave between our action cave and the players update
        self.los_data = self.p.alloc(0x1000)
        self.los_code = self.p.alloc(0x1000, code=True)
        if self.los_data and self.los_code:
            # 16 Dec 08:45: the ray cave runs after the line-of-sight cave, then the players update as before
            self.ray_data = self.p.alloc(0x4000)
            self.ray_code = self.p.alloc(0x1000, code=True)
            nxt_ = self.base + TARGET
            # and last a single call of our own, when one is asked for (call()): while this hook is in, phantom.call_live has no
            # place of its own to run one (every body's damage team failed on it: "site 0x74c092 is not call 0x914a80")
            # and what the tools change in a body, looked up and written by the game's own thread (bodyops.py)
            self.ops = None
            try:
                import bodyops
                self.ops = bodyops.BodyOps(self.g, nxt_)
                nxt_ = self.ops.cave
            except OSError as exc:
                print(f'actions: no body page ({exc}); bodies are moved from outside, as before')
            self.call_data = self.p.alloc(0x1000)
            self.call_code = self.p.alloc(0x1000, code=True)
            if self.call_data and self.call_code:
                self.p.write(self.call_data, b'\0' * 0x30)
                self.p.write(self.call_code, phantom._cave(self.call_data, nxt_, 0))
                nxt_ = self.call_code
            if self.ray_data and self.ray_code:
                rc_ = bytearray(RAY_CAVE)
                for tag, val in ((b'\x11' * 8, self.ray_data), (b'\x22' * 8, self.base + RAY_FN), (b'\x33' * 8, nxt_)):
                    i = rc_.index(tag); rc_[i:i + 8] = struct.pack('<Q', val)
                self.p.write(self.ray_data, b'\0' * 0x10)
                self.p.write(self.ray_code, bytes(rc_))
                nxt_ = self.ray_code
            lc = bytearray(LOS_CAVE)
            for tag, val in ((b'\x11' * 8, self.los_data), (b'\x22' * 8, self.base + LOS_FN), (b'\x33' * 8, nxt_)):
                i = lc.index(tag); lc[i:i + 8] = struct.pack('<Q', val)
            self.p.write(self.los_data, b'\0' * 0x10)
            self.p.write(self.los_code, bytes(lc))
            tgt = struct.pack('<Q', self.base + TARGET)
            i = c.rindex(tgt)
            c[i:i + 8] = struct.pack('<Q', self.los_code)
        self.p.write(self.code, bytes(c))
        # in the order they run; the last one jumps to the players update, and that is where the next one is put in (godaim.py)
        self.chain = [h_ for h_ in (self.code, self.los_code, getattr(self, 'ray_code', None), getattr(self, 'call_code', None),
                                    self.ops.cave if getattr(self, 'ops', None) else None) if h_]
        self.indices = list(index) if isinstance(index, (list, tuple)) else [index]
        self.index = self.indices[0]
        hdr = struct.pack('<B7xIxxxxI', 0, 0, len(self.indices)).ljust(0x40, b'\0')
        self.p.write(self.data, hdr)
        for k, i in enumerate(self.indices):
            self.p.write(self.data + 0x40 + k * 0x100, struct.pack('<I', i) + b'\xff' * 8)
        self.orig = None

    def install(self):
        p, base, gw = self.p, self.base, self.g.g
        site = base + SITE
        orig = p.read(site, 5)
        # a brain run stopped without uninstalling (by force, to restart the brains mid-activity) leaves
        # the site calling our trampoline; it is taken over (the trampoline is pointed at this run's code below) and the
        # original call is what uninstall puts back
        if orig[0] == 0xE8 and site + 5 + struct.unpack('<i', orig[1:])[0] == base + TRAMP \
                and p.read(base + TRAMP, 2) == b'\xff\x25':
            orig = b'\xe8' + struct.pack('<i', base + TARGET - (site + 5))
        if orig[0] != 0xE8 or site + 5 + struct.unpack('<i', orig[1:])[0] != base + TARGET:
            raise OSError(f'0x74C092 is not "call 0x914A80" ({orig.hex()})')
        pad = p.read(base + TRAMP, 14)
        if any(pad) and not pad.startswith(b'\xff\x25'):
            raise OSError('code padding 0x18D4300 is not free')
        gw['patch_code'](p, base + TRAMP, b'\xff\x25\x00\x00\x00\x00' + struct.pack('<Q', self.code))
        gw['patch_code'](p, site, b'\xe8' + struct.pack('<i', base + TRAMP - (site + 5)))
        self.orig = orig
        if getattr(self, 'ops', None):
            self.ops.live, self.g.body_ops = True, self.ops

    def call(self, fn, rsi=0, edx=0, timeout=0.3):
        """fn(edi 0, rsi, edx) once, on the game's own thread between two frames, through the hook that is in already. Returns eax, or
        None when it did not run in time (it is taken back then)."""
        if not getattr(self, 'call_code', None) or self.orig is None:
            return None
        d = self.call_data
        self.p.write(d, struct.pack('<BxxxIIxxxxQQI', 0, 0, 0, fn, rsi & 0xFFFFFFFFFFFFFFFF, edx & 0xFFFFFFFF))
        self.p.write(d, b'\x01')
        end = time.time() + timeout
        while time.time() < end:
            if self.p.read(d, 1)[0] == 3:
                return self.p.u(d + 8, 'I')
            time.sleep(0.002)
        if self.p.read(d, 1)[0] == 1:
            self.p.write(d, b'\x00')
        return self.p.u(d + 8, 'I') if self.p.read(d, 1)[0] == 3 else None

    def uninstall(self):
        if self.orig:
            self.p.write(self.data, b'\x00')
            if getattr(self, 'ops', None):
                self.ops.live = False
            self.g.g['patch_code'](self.p, self.base + SITE, self.orig)
            self.orig = None

    def context(self, index=None):
        """(byte0, byte1) the action must start with for this player's unit: 1 and the unit record's +0xA58
        (0x916628 / 0x916644 skip the action otherwise; player 0's action carries HIS unit's value)."""
        u, _ = unit_record(self.g, self.index if index is None else index)
        return 1 | (self.p.read(u + 0xA58, 1)[0] << 8)

    def set(self, index, overrides=()):
        """Overrides for bot `index` (up to 30 (offset, float|int)); player 0's action is the template."""
        k = self.indices.index(index)
        try:
            w0 = self.context(index) | (struct.unpack('<I', self.action(0)[0:4])[0] & 0xFFFF0000)
            overrides = [(0, w0)] + [o for o in overrides if o[0] != 0]
        except OSError:
            pass
        blob = b''
        for off, val in list(overrides)[:30]:
            v = struct.pack('<f', val) if isinstance(val, float) else struct.pack('<I', val & 0xFFFFFFFF)
            blob += struct.pack('<I', off) + v
        self.p.write(self.data + 0x40 + k * 0x100 + 4, blob + b'\xff' * 8)

    def on(self, overrides=(), index=None):
        self.set(self.index if index is None else index, overrides)
        self.p.write(self.data, b'\x01')

    def off(self):
        self.p.write(self.data, b'\x00')

    def los_request(self, pairs):
        """Ask the game for line of sight between up to 32 (entity a, entity b) pairs, answered every tick."""
        if not self.los_data:
            return
        pairs = [(a & 0xFFFFFFFF, b & 0xFFFFFFFF) for a, b in pairs[:32]]
        blob = b''.join(struct.pack('<II', a, b) for a, b in pairs)
        self.p.write(self.los_data + 0x10, blob)
        self.p.write(self.los_data, struct.pack('<I', len(pairs)))

    def los_results(self, n):
        return list(self.p.read(self.los_data + 0x800, n)) if self.los_data and n else []

    def ray_request(self, rays, filt=RAY_LOS_FILTER, ignore=RAY_NOIGNORE):
        """16 Dec 08:45: queue up to 64 rays ((x, y, z) from, (x, y, z) to[, filter]) for the game's ray query; the
        next tick runs them once. Returns the tick count to wait past (ray_results)."""
        if not getattr(self, 'ray_data', None):
            return None
        blob = b''
        for r in rays[:64]:
            a, b = r[0], r[1]
            f = r[2] if len(r) > 2 and r[2] is not None else filt
            ig = r[3] if len(r) > 3 and r[3] is not None else ignore      # 11:05: per-ray ignored bodies (ray_ignore)
            blob += struct.pack('<4f4fB3xII', a[0], a[1], a[2], 1.0, b[0], b[1], b[2], 1.0, 1, f & 0xFFFFFFFF, ig & 0xFFFFFFFF).ljust(0x30, b'\0')
        t0 = self.p.u(self.ray_data + 8, 'I')
        self.p.write(self.ray_data + 0x100, blob)
        self.p.write(self.ray_data, struct.pack('<I', len(rays[:64])))
        return t0

    def ray_results(self, n, t0, timeout=0.5):
        """Wait until the cave has run the queued rays (count back to 0, tick past t0); [(hit, point, normal,
        fraction, collider)] or None on timeout."""
        end = time.time() + timeout
        while time.time() < end:
            if self.p.u(self.ray_data, 'I') == 0 and self.p.u(self.ray_data + 8, 'I') != t0:
                out = []
                hits = self.p.read(self.ray_data + 0x2800, n)
                res = self.p.read(self.ray_data + 0x1000, n * 0x60)
                for k in range(n):
                    r = res[k * 0x60:(k + 1) * 0x60]
                    pt = struct.unpack_from('<3f', r, 0); nm = struct.unpack_from('<3f', r, 0x10)
                    fr = struct.unpack_from('<f', r, 0x28)[0]; col = struct.unpack_from('<I', r, 0x44)[0]
                    out.append((bool(hits[k]), pt, nm, fr, col))
                return out
            time.sleep(0.005)
        return None

    def ray_poll(self, n, t0):
        """Non-blocking ray_results: the results if the cave has run the queued rays, else None."""
        if self.p.u(self.ray_data, 'I') != 0 or self.p.u(self.ray_data + 8, 'I') == t0:
            return None
        return self.ray_results(n, t0, timeout=0.05)

    def ray_ignore(self, th_a=None, th_b=None):
        """16 Dec 11:05: the query's +0x28 word for a ray that passes through up to two entities, as the LOS function
        0x3F2680 builds it: each entity's physics entry +0x1F4 (0x21E6C0: transform handle -> body handle table
        0x2647B88 -> object) low 12 bits, a in bits 0-11, b in bits 12-23; 0xFFF = none; plus bit 25 (plain path).
        Use it to ask 'is the line from the shooter's eye to the target's head clear?' with both bodies ignored."""
        import goto as _goto
        def coll(th):
            if th is None:
                return 0xFFF
            try:
                peh = self.p.u(self.p.u(self.base + _goto.BODY_HANDLES, 'Q') + (th & 0x1FFF) * 4, 'I')
                if peh == 0xFFFFFFFF:
                    return 0xFFF
                return self.p.u(_goto._object(self.p, self.base, peh) + 0x1F4, 'I') & 0xFFF
            except OSError:
                return 0xFFF
        return 0x02000000 | coll(th_a) | (coll(th_b) << 12)

    def los_ticks(self):
        return self.p.u(self.los_data + 8, 'I') if self.los_data else 0

    def ticks(self):
        return self.p.u(self.data + 8, 'I')

    def action(self, i):
        return self.p.read(self.base + UPDATE + 0x20 + i * 0xE0, 0xE0)

    def mask(self):
        return self.p.u(self.base + UPDATE + 0x10, 'I')


def pose(game, index):
    """(position xyz, rotation 4 floats at T+0xD0) of players[index]'s body, or None."""
    p, base = game.p, game.base
    r = phantom.player0(game) + index * phantom.STRIDE
    uh = p.u(r + 0x644, 'I')
    if uh in (0, 0xFFFFFFFF):
        return None
    unit = goto._object(p, base, uh)
    th = p.u(unit + 0x2C, 'I')
    T = p.u(base + goto.TRANSFORM_BASE, 'Q') + (th & 0x1FFF) * p.u(base + goto.TRANSFORM_STRIDE, 'I')
    return list(struct.unpack('<3f', p.read(T + 0xE0, 12))), list(struct.unpack('<4f', p.read(T + 0xD0, 16)))


def unit_record(game, index):
    """The unit record of players[index]'s body: object -> [+0x68] -> record (0xBD5C50's walk). -> (addr, handle)"""
    p, base = game.p, game.base
    r = phantom.player0(game) + index * phantom.STRIDE
    uh = p.u(r + 0x644, 'I')
    o = goto._object(p, base, uh)
    table = base + goto.OBJECT_TABLE
    entries, mask = p.u(table + 8, 'Q'), p.u(table + 0x28, 'i') & 0xFFFFFFFFFFFFFFFF
    e2 = entries + (p.u(o + 0x68, 'I') & 0x1FFF) * 32
    return (e2 - (mask & p.u(e2 + 8, 'Q'))) & 0xFFFFFFFFFFFFFFFF, uh


def control_state(game, index):
    p = game.p
    u, uh = unit_record(game, index)
    b, own1, own2 = p.read(u + 0x9D0, 1)[0], p.u(u + 0x9D4, 'I'), p.u(u + 0x9D8, 'I')
    return {'unit': hex(uh), 'flags_9d0': hex(b), 'owner_9d4': hex(own1), 'owner_9d8': hex(own2)}


SET_CONTROLLED = 0xBD5CA0   # (unit handle, 1): sets unit record +0x9D0 bits 0|1 (0xBD5C50 is the players update's gate) | 56578, unverified


def discover(game, index, say, hold=2.5, shots=True):
    """Which action fields move / turn player `index`: mirror player 0's (idle) action, then set each dword
    offset to 1.0 in turn and measure the body's movement and rotation."""
    import json, os, math
    a = Actions(game, index)
    out = {'slot0_idle': a.action(0).hex(), 'tests': []}
    for i in (0, index):
        try:
            out[f'control_p{i}'] = control_state(game, i)
        except OSError as exc:
            out[f'control_p{i}'] = str(exc)
        say(f'  actions: player {i} unit control state {out[f"control_p{i}"]}')
    try:
        if int(out[f'control_p{index}']['flags_9d0'], 16) & 1 == 0:
            uh = int(out[f'control_p{index}']['unit'], 16)
            phantom.call_live(game, SET_CONTROLLED, uh, say, rsi=1)
            out[f'control_p{index}_after'] = control_state(game, index)
            say(f'  actions: set controlled -> {out[f"control_p{index}_after"]}')
    except (OSError, TypeError, KeyError) as exc:
        say(f'  actions: set controlled failed: {exc}')
    a.install()
    try:
        nonlocal_hold = [hold]

        def measure(over):
            a.on(over)
            t0 = a.ticks()
            p0 = pose(game, index)
            time.sleep(nonlocal_hold[0] / 2)
            if shots:
                try:
                    import shot
                    tag = '-'.join(f'{o:x}_{v}' for o, v in over) or 'base'
                    shot.save(os.path.join(os.path.dirname(os.path.abspath(__file__)), f'shot-disc-{tag}.bmp'))
                except Exception:  # noqa: BLE001
                    pass
            time.sleep(nonlocal_hold[0] / 2)
            p1 = pose(game, index)
            if not p0 or not p1:
                return {'error': 'no body'}
            d = [round(p1[0][k] - p0[0][k], 3) for k in range(3)]
            q = [round(p1[1][k] - p0[1][k], 4) for k in range(4)]
            return {'ticks': a.ticks() - t0, 'move': d, 'dist': round(math.sqrt(sum(x * x for x in d)), 3),
                    'rot': q, 'pos': [round(x, 2) for x in p1[0]]}
        base_r = measure([])
        out['baseline'] = base_r
        out['slot1_mirrored'] = a.action(index).hex()
        out['mask'] = hex(a.mask())
        say(f'  actions: mirror on, {base_r.get("ticks")} ticks in {hold} s; baseline move {base_r.get("dist")}')
        if not base_r.get('ticks'):
            say('  actions: the hook never ran; stopping')
            return out
        plan_file = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'discover-plan.json')
        if os.path.exists(plan_file):   # [[hold_s, [[offset, value], ...]], ...]; value float or int
            plan = json.load(open(plan_file))
        else:
            plan = [[hold, [[off, 1.0]]] for off in list(range(0x08, 0x78, 4)) + list(range(0x7C, 0xDC, 4))]
        for h, over in plan:
            nonlocal_hold[0] = h
            over = [(int(o, 16) if isinstance(o, str) else o, v) for o, v in over]
            r = measure(over)
            off = over[0][0] if over else 0
            r['over'] = [[hex(o), v] for o, v in over]
            out['tests'].append(r)
            if r.get('dist', 0) > 0.3 or max(abs(x) for x in r.get('rot', [0])) > 0.02:
                say(f'  actions: {r["over"]} -> move {r.get("move")} rot {r.get("rot")} ({r.get("ticks")} ticks)')
            if r.get('error'):
                say(f'  actions: {r["over"]}: {r["error"]}; stopping')
                break
        a.on([])
        time.sleep(1)
    finally:
        a.off()
        a.uninstall()
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'actions-discovery.json'), 'w') as f:
            json.dump(out, f, indent=1)
    return out


def probe(game, index, say, over=((0x70, 1.0),), secs=6):
    """With the mirror + overrides on, sample what reaches player `index`: the unit record's control area
    (+0x9D0..+0xB50), the player record's +0x2930 action copy and +0x650..+0x660, and the pose. -> probe-act.json"""
    import json, os
    a = Actions(game, index)
    p = game.p
    r0 = phantom.player0(game)
    out = {'over': [[hex(o), v] for o, v in over], 'samples': []}
    try:
        g98 = p.u(game.base + 0x273EA98, 'Q')
        out['players_state_273ea98'] = p.read(g98, 0x10).hex()   # byte 0 != 0: 0x9158DE takes the stored-control path
    except OSError as exc:
        out['players_state_273ea98'] = str(exc)
    a.install()
    try:
        a.on(list(over))
        for k in range(secs):
            time.sleep(1)
            smp = {'t': k + 1, 'ticks': a.ticks(), 'mask': hex(a.mask())}
            for i in (0, index):
                try:
                    u, uh = unit_record(game, i)
                    smp[f'u{i}_9d0'] = p.read(u + 0x9D0, 0x180).hex()
                    if k in (0, secs - 1):
                        smp[f'o{i}_full'] = p.read(goto._object(p, game.base, uh), 0xA00).hex()
                        smp[f'u{i}_full'] = p.read(u, 0xC00).hex()
                except OSError as exc:
                    smp[f'u{i}_9d0'] = str(exc)
                r = r0 + i * phantom.STRIDE
                smp[f'p{i}_650'] = p.read(r + 0x650, 0x10).hex()
                smp[f'p{i}_2930'] = p.read(r + 0x2930, 0xE0).hex()
                smp[f'pose{i}'] = pose(game, i)
            smp['slot1'] = a.action(index).hex()
            out['samples'].append(smp)
        say(f'  probe-act: {a.ticks()} ticks; p1 pose {pose(game, index)}')
    finally:
        a.off()
        a.uninstall()
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'probe-act.json'), 'w') as f:
            json.dump(out, f, indent=1)
    return out
