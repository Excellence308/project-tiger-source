# SPDX-License-Identifier: GPL-2.0-or-later
"""The raid sense.

brain.py moves, aims and shoots; coach.py turns what a bot does into habits. This file knows what each part of the Vault
of Glass asks of a fireteam and gives every bot one job at a time. What stands where comes from the raid itself: the
raid's sidecar (raid/sidecar.mjs) writes it to content/generated/raid.json as it changes (raid/raid_state.mjs), and the places come from
YOUR game files (content/generated/bundles-export/venus_raid_1.places.json, raid/raid_places.py).

  part          what the bots do
  the opening   two to a plate, one fewer at yours. The plates are yours from the start; a Praetorian who stands on one takes
                it, so he is shot first, with heavy and super, from the moment he comes near. A plate he took: he dies, and
                they stay on it until it is yours again. The Spire stands: all to you.
  Confluxes     share the lit Conflux(es) out (one fewer where you stand), stand between it and the Vex, and shoot the Vex
                nearest to a Conflux first. One that was near a Fanatic when it blew steps through the well.
  Oracles       teams of two, each with a place of its own and its own Oracles in sight from there (eyes.py). An Oracle is up:
                its team shoots it, from where it stands, before anything else; nobody else walks for it. One missed:
                everybody through the well as soon as the round is over, before the Ritual.
  Templar       nothing until you take the relic. Shield up: Oracles; three wait where every ring is near, two stay with
                you. Shield down: two run to the ring that keeps him here, everybody on him with all they have.
  the walk      close to you, no shot at a Gorgon.
  Gorgons       no shot at all. They stand where nothing sees them (they know the Gorgons' rounds) and are beside you
                whenever you stop somewhere safe. One has seen somebody: all beside you, everything at that one.
  the jump      they wait at the edge; when you stand on the far side they are put beside you.
  Gatekeepers   the Hydra, then one on each lit pillar; two guard the past's pillar while its gate is open; the others go
                with you, wherever you go. From the first relic on the block in the middle is guarded: by three (four when
                it goes badly) while you are away for the other one, by all of them when you are back.
  Atheon        two on the pillar that opens the way home. You were sent: two are with you. You were not: three of them
                went. The ones away shoot the Oracles. Time's Vengeance: everybody at him from beside you.

Every choice of numbers here is ours. The coach hears how each job went (see give()).
The places are made from your game: keep them on your machine, never in the repository.
"""
import json
import math
import os
import time

import eyes as eyes_

WORLDS = ('venus_raid_1',)
POLL_S = 0.25
STALE_S = 15.0           # the sidecar writes at least every 2 s while the raid runs
NOTES = ('do', 're', 'mi', 'fa', 'so', 'la', 'ti')
GORGON_SEES_M = 24.0     # (without the walking map:) a Gorgon nearer than this with nothing between counts as able to see
SIDES = ('past', 'future')
BIG = ('hydra', 'harpy_patrol', 'ultra_minotaur')      # never walked into: the Hydras, a Gorgon, Atheon
COVER = os.environ.get('CB_RAID_COVER', '0') == '1'      # (take_cover: OFF, it costs lives; its comment says why)
CHEST_M, SHORT_M = 1.3, 4.0      # a ray goes from a bot's chest to this far before the Templar's middle (his own body is no wall)
SORE_HP, SORE_S = 60.0, 5.0      # (ours; five seconds without a hit bring a Guardian's health back)


def d2(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


class Raid:
    def __init__(self, brain_mod, say, world, state=None, places=None, names=None):
        """state: a function that returns the raid's state (tests); None reads raid.json."""
        self.B, self.say, self.world = brain_mod, say, world
        gen = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'content', 'generated')
        self.file = os.path.join(gen, 'raid.json')
        self.state = state
        if places is None:
            try:
                places = json.load(open(os.path.join(gen, 'bundles-export', world + '.places.json'), encoding='utf-8'))
            except (OSError, ValueError):
                places = {'objects': {}, 'volumes': {}}
        self.obj, self.vol = places['objects'], places['volumes']
        if names is None:
            names = {}
            try:
                for b in json.load(open(os.path.join(os.environ.get('CB_BUNDLES_DIR') or os.path.join(gen, 'bundles-export'), world + '.json'), encoding='utf-8'))['bundles']:
                    for r in b['rows']:
                        if r.get('typeId') == 1 and r.get('name'):
                            names[f"{b['bundle'] & 0xFFFFFFFF:x}/{r['typeIndex']}"] = r['name']
            except (OSError, ValueError, KeyError):
                pass
        self.names = names
        self.maze, self.rounds = None, {}
        try:
            self.rounds = json.load(open(os.path.join(gen, 'bundles-export', world + '.paths.json'), encoding='utf-8'))
        except (OSError, ValueError):
            pass
        self.st, self.st_t, self.mtime = {}, -99.0, None
        self.on = False
        self.orders = {}
        self.t = -99.0
        self.part = None         # (phase, wipes)
        self.mem = {}
        self.you, self.last = None, None         # where you are; where you were last (you are down)
        self.now = 0.0
        self.said = {}
        self.rooms, self.floors, self.ways = {}, {}, {}
        self.no_floor = []       # places where the walking map has floor and the game has none (fell_through)
        self.pose, self.lasts = {}, {}           # where the bots are; where each was last (it fell)
        self.watch, self.sight, self.asked, self.asking, self.places = None, None, {}, [], {}      # (take_cover)
        self.eyes = eyes_.Eyes(None if state is not None else os.path.join(os.path.dirname(os.path.abspath(__file__)), f'eyes-{world}.json'), say)
        self.seats, self.crew, self.near_eyes = {}, 5, []        # (watch: which place is whose; how many bots there are; the Oracles asked about)
        self.probe, self.looked = [], 0.0        # (alarm: rays not asked yet; when the state's file was looked at last)

    # ---- what stands where ---------------------------------------------------------------------------------------
    def read(self, now):
        if self.state is not None:
            self.st = self.state() or {}
            self.st_t = now
            return
        try:
            m = os.path.getmtime(self.file)
            if m != self.mtime:
                self.mtime = m
                self.st = json.load(open(self.file, encoding='utf-8'))
            self.st_t = now if time.time() - self.st.get('t', 0) < STALE_S else -99.0
        except (OSError, ValueError):
            pass

    def up(self, name):
        o = (self.st.get('objects') or {}).get(name)
        return o if o and not o.get('dead') else None

    def lit(self, name):
        """A device that waits or works: a Conflux to defend, a pillar to stand on."""
        o = self.up(name)
        return bool(o) and 0.05 <= (o.get('dev') or 0.0) < 0.15

    # ---- the floor: the game's own walking map of these rooms (navmesh-venus_raid_1.json) ---------------------------------
    def ground(self, p):
        """The pieces of floor of the walking map near a place, by how big they are: {piece: polygons}."""
        nm = getattr(self.B.NAV, 'nm', None)
        if nm is None:
            return None, {}
        cell = (int(p[0] // 16), int(p[1] // 16), int(p[2] // 12))
        hit = self.rooms.get(cell)
        if hit is None or hit[0] is not nm:
            n = {}
            for i, c in enumerate(nm.cent):
                if abs(c[0] - p[0]) < 40.0 and abs(c[1] - p[1]) < 40.0 and abs(c[2] - p[2]) < 16.0:
                    n[nm.islands[i]] = n.get(nm.islands[i], 0) + 1
            hit = self.rooms[cell] = (nm, n)
        return hit

    def floor(self, p, reach=16.0):
        """The nearest place a bot can stand and walk to; the place itself when there is no map of it."""
        return None if p is None else (self.on_floor(p, reach) or tuple(p[:3]))

    def on_floor(self, p, reach=16.0, any_piece=False, box=None):
        """The nearest place within reach on the biggest piece of floor around there (any_piece: on whichever is nearest),
        a step in from its edge; None when the walking map has none. box: only heights inside it."""
        nm, rooms = self.ground(p)
        if not rooms:
            return None
        key = (round(p[0], 1), round(p[1], 1), round(p[2]), reach, any_piece, box is not None)
        got = self.floors.get(key)
        if got is not None and got[0] is nm:
            return got[1]
        big = max(rooms, key=rooms.get)
        best = None
        for i in {i for gx in range(int((p[0] - reach) // 8), int((p[0] + reach) // 8) + 1)
                  for gy in range(int((p[1] - reach) // 8), int((p[1] + reach) // 8) + 1) for i in nm._grid.get((gx, gy), ())}:
            if (nm.islands[i] != big and not any_piece) or abs(nm.cent[i][2] - p[2]) > 12.0:
                continue
            poly = nm.polys[i]
            if nm._inside(poly, p[0], p[1]):
                d, x, y = 0.0, p[0], p[1]
            else:
                d, (x, y) = nm._nearest_on_edge(poly, p[0], p[1])
                cx, cy = nm.cent[i][0], nm.cent[i][1]
                n = math.hypot(cx - x, cy - y) or 1.0
                k = min(0.7, n * 0.5) / n                      # a step in: a bot does not stand on the edge
                x, y = x + (cx - x) * k, y + (cy - y) * k
            z = nm.poly_z(poly, x, y)
            far = d + 0.5 * abs(z - p[2])                      # (two floors above each other: the one at about its height)
            if d <= reach and (box is None or box[0][2] - 1.5 <= z <= box[1][2] + 0.5) and (best is None or far < best[0]):
                best = (far, (x, y, z))
        out = best[1] if best else None
        if len(self.floors) > 4000:
            self.floors.clear()
        self.floors[key] = (nm, out)
        return out

    def squad(self, name):
        return (self.st.get('squads') or {}).get(name) or {}

    def alive(self, name):
        return (self.squad(name).get('n') or 0) > 0

    def hop(self, name):
        return bool((self.st.get('hop') or {}).get(name))

    def name_of(self, e):
        return self.names.get(e.get('type'), '')

    def side(self, p):
        """Which time a place is in: the three rooms are the same room 1000 m apart."""
        for s in SIDES:
            v = self.vol.get(f'tv_{s}_dangerous')
            if v and v[0][0] - 50 <= p[0] <= v[1][0] + 50:
                return s
        return 'present'

    def enemies(self, test=None):
        return [(k, e, self.name_of(e)) for k, e in list(self.B.ENEMIES.items())
                if k[0] != 'o' and e.get('pos') and (test is None or test(self.name_of(e)))]

    def habit(self, i, key, default):
        c = getattr(self.B, 'COACH', None)
        return c.habit(i, key, default) if c is not None else default

    def give(self, i, good, key, delta, event, why):
        c = getattr(self.B, 'COACH', None)
        if c is not None and hasattr(c, 'raid'):
            c.raid(i, good, key, delta, self.now, self.B.POSES.get(i), event, why)

    # ---- the clock -----------------------------------------------------------------------------------------------
    def news(self, now):
        """Among the Gorgons the state's file is looked at twenty times a second: one that has seen somebody leaves ten."""
        if self.state is not None or not self.on or self.part[0] != 'pit_phase00' or now - self.looked < 0.05:
            return False
        self.looked = now
        try:
            return os.path.getmtime(self.file) != self.mtime
        except OSError:
            return False

    def tick(self, brains, poses, now):
        if now - self.t < POLL_S and not self.news(now):
            return
        self.t = self.now = now
        self.read(now)
        self.you = poses.get(0)
        if self.you is not None:
            self.last = tuple(self.you[:3])
        phase = self.st.get('phase')
        fn = PARTS.get(phase) if now - self.st_t < 1.0 else None
        if fn is None:
            if self.on:
                self.drop_targets(())
            self.on, self.orders, self.part = False, {}, None
            return
        part = (phase, self.st.get('wipes', 0))
        if part != self.part:
            if self.part is None or self.part[0] != phase:
                self.say(f'raid: {phase}: {fn.__doc__.strip().splitlines()[0]}')
            self.part, self.mem = part, {'t0': now}
        self.on = True
        self.crew = len(brains)
        self.live = [b for b in brains if poses.get(b.i)]
        self.pose = {b.i: poses[b.i] for b in self.live}
        self.lasts.update({i: tuple(p[:3]) for i, p in self.pose.items()})
        self.new = {}
        self.targets_up = {}
        self.open_eyes(phase)
        fn(self)
        self.take_cover()
        self.drop_targets(self.targets_up)
        for name, p in self.targets_up.items():
            old = self.B.ENEMIES.get(('o', name)) or {}
            self.B.ENEMIES[('o', name)] = {'pos': list(p), 'pos_t': now, 'vel': (0.0, 0.0, 0.0), 'seen': now, 'type': 'oracle', 'th': 0 if old.get('pa') else None,
                                           'hp': None, 'hp_off': None, 'hp_bad': True, 'pa': old.get('pa'), 'object': True, 'wanted': True}
        for i, o in self.new.items():
            was = self.orders.get(i)
            if was is None or (was['job'], was.get('why')) != (o['job'], o.get('why')):
                self.tell(i, o, now)
        self.orders = self.new

    def drop_targets(self, keep):
        for k in [k for k in self.B.ENEMIES if k[0] == 'o' and k[1] not in keep]:
            self.B.ENEMIES.pop(k, None)

    def tell(self, i, o, now):
        """A bot's new job goes to the log, each kind at most every 5 s."""
        key = (i, o['job'], o.get('why'))
        if now - self.said.get(key, -99.0) > 5.0:
            self.said[key] = now
            self.say(f"raid: bot {i}: {o['job']}" + (f" ({o['why']})" if o.get('why') else ''))

    # ---- giving jobs ---------------------------------------------------------------------------------------------
    def open_season(self, test):
        """These can be hurt now: what the brains learnt while they could not (25 shots and no scratch: left alone for
        20 s) is forgotten."""
        for k, e in list(self.B.ENEMIES.items()):
            if k[0] != 'o' and test(self.name_of(e)):
                self.B.INVULN.pop(k, None)
                e.pop('uw', None)

    def order(self, i, job, **more):
        self.new[i] = {'job': job, **more}

    def free(self):
        """The bots with no job yet that are not standing somewhere for the script nor picking somebody up."""
        holds = self.B.HOLD_JOB.get('spots', {})
        up = self.B.YOU_DOWN.get('reviver') if self.B.YOU_DOWN else None
        return [b for b in self.live if b.i not in self.new and b.i not in holds and b.i != up and not b.revive_job()]

    def share(self, slots, key, only=None):
        """slots: [(id, place, how many)]: the free bots (or just these) go to them, each keeping the one it had while it is
        still wanted. Returns {bot: id}."""
        had = self.mem.setdefault('share', {}).setdefault(key, {})
        free = [b for b in self.free() if only is None or b.i in only]
        out, left = {}, {s[0]: s[2] for s in slots}
        for b in free:
            if left.get(had.get(b.i), 0) > 0:
                out[b.i] = had[b.i]
                left[had[b.i]] -= 1
        for sid, place, _ in slots:
            while left[sid] > 0:
                rest = [b for b in free if b.i not in out]
                if not rest:
                    break
                b = min(rest, key=lambda b_: d2(self.pose[b_.i], place))
                out[b.i] = sid
                left[sid] -= 1
        self.mem['share'][key] = dict(out)
        return out

    def with_you(self, r=9.0, **more):
        for b in self.free():
            self.order(b.i, 'with you', r=r, **more)

    def off_map(self, p):
        """Is this a place the game has floor at and its walking map has none?"""
        nm = getattr(self.B.NAV, 'nm', None)
        return p is not None and nm is not None and not nm.locate_all(p[0], p[1], p[2], 2.0, 1)

    def follow(self, **more):
        """Where the walking map has no floor (the way down behind the Labyrinth, a ledge with the abyss beside it; the bots were put
        beside you every few seconds and two of them beside the ledge): in your own footsteps, one behind the other. A point of your way is
        floor for sure."""
        way = self.B.YOUR_STEPS
        for k, b in enumerate(sorted(self.free(), key=lambda b: b.i)):
            me, left, j = self.pose[b.i], 1.8 * (k + 1), len(way) - 1
            while j > 0 and left > 0.0:
                left -= math.dist(way[j], way[j - 1])
                j -= 1
            if j < 0:
                self.order(b.i, 'still', at=me, put=False, why='waits', **more)
                continue
            near = min(range(j + 1), key=lambda q: math.dist(way[q], me[:3]))
            togo = sum(math.dist(way[q], way[q + 1]) for q in range(near, j))
            if math.dist(way[near], me[:3]) > 3.0 or togo > 16.0:
                p = way[j]
                self.order(b.i, 'steps', at=p, r=0.8, put=(p[0], p[1], p[2], 0.0), why='in your footsteps', **more)
            else:
                self.order(b.i, 'steps', at=way[min(j, near + 3)], r=0.8, put=False, why='in your footsteps', **more)

    def around(self, at, k, n, dist, toward=None):
        """The k-th of n places dist m from a spot: a fan toward `toward`, else a ring."""
        if toward is not None and d2(at, toward) > 1.0:
            mid = math.atan2(toward[1] - at[1], toward[0] - at[0])
            a = mid + (k - (n - 1) / 2) * min(1.2, 2.4 / max(1, n))
        else:
            a = 2 * math.pi * k / max(1, n)
        return (at[0] + dist * math.cos(a), at[1] + dist * math.sin(a), at[2])

    def guard(self, at, bots, why, foes, r=None, reach=55.0, dist=5.0):
        """These bots stand around a thing that must not be reached, on the side the enemies come from."""
        near = [e['pos'] for _, e, _ in foes if d2(e['pos'], at) < 60.0]
        toward = [sum(p[k] for p in near) / len(near) for k in range(2)] if near else None
        for k, i in enumerate(sorted(bots)):
            self.order(i, 'guard', at=self.floor(self.around(at, k, len(bots), dist, toward)), thing=at, r=r or self.habit(i, 'guard_r', 8.0), reach=reach, why=why)

    def view(self, i, target, best=28.0, lo=14.0, hi=45.0):
        """Where this bot stands to shoot at something big: where it is when it can already see it from a fair way, else
        the nearest place that far off. Kept until the thing moves or walks out of sight."""
        me = self.pose[i]
        old = self.mem.setdefault('view', {}).get(i)
        if old and d2(old[1], target) < 12.0 and (d2(me, old[0]) > 10.0 or in_the_open(self, me, target)):
            return old[0]
        d = d2(me, target)
        if lo <= d <= hi and in_the_open(self, me, target):
            at = (me[0], me[1], me[2])
        else:
            a = math.atan2(me[1] - target[1], me[0] - target[0]) + (self.live.index(next(b for b in self.live if b.i == i)) - 2) * 0.25
            at = self.floor((target[0] + best * math.cos(a), target[1] + best * math.sin(a), me[2]))
        self.mem['view'][i] = (at, tuple(target))
        return at

    # ---- out of the Templar's sight ----------------------------------------------------------------------------------------
    # (measured at the Oracles: at each of his visits he hits somebody
    # twice a second for 15, and that was more than a third of what the Vex did in all): while nothing can hurt him, a bot that
    # guards or waits and has been hit steps out of his sight until its health is back.
    # OFF (CB_RAID_COVER=1 turns it on). The bench with him shooting (raidbots.mjs fire=, Confluxes to Templar): the fewer he sees,
    # the more each of them gets, and you do not hide. Only the one that was hit hides, four pairs of runs: 56 deaths, 23 of them
    # yours, against 46 and 11 with nobody hiding; all bots out of his sight, one pair: 37 and 17 against 16 and 7. Six in the
    # open share it, and five seconds without a hit bring the health back.
    # Which places he cannot see the game would say: a ray from there to him, twice, some seconds apart, and its own line of sight
    # for every place a bot stands on, kept for the next run (brain-memory.json, _sight).
    def sore(self, b):
        """It has been hit for a third of its health in the last five seconds, or was, and has not been left alone for five since."""
        hits = [(t, d) for t, d in getattr(b, 'dmg_taken', ()) if self.now - t < SORE_S and d > 0]
        was = self.mem.setdefault('sore', {})
        if sum(d for _, d in hits) >= SORE_HP or (hits and b.i in was):
            was[b.i] = max(t for t, _ in hits)
        if b.i in was and self.now - was[b.i] > SORE_S:
            del was[b.i]
        return b.i in was

    def watcher(self):
        """The Templar while nothing hurts him: (which enemy, where), or None."""
        if not (self.part[0] in ('bridge_phase01', 'bridge_phase02') or (self.part[0] == 'bridge_phase03' and self.hop('ho_ultra_hydra_shield'))):
            return None
        return next(((k, e['pos']) for k, e, _ in self.enemies(lambda n: 'ultra_hydra' in n)), None)

    def sight_of(self, him):
        """What is known of the places around him where he stands now: {'at': his place, 'cells': {cell: [walls, clear]}}."""
        c = getattr(self.B, 'COACH', None)
        book = (c.memory if c is not None and isinstance(getattr(c, 'memory', None), dict) else self.__dict__.setdefault('own', {})) \
            .setdefault('_sight', {}).setdefault(self.world, [])
        near = min(book, key=lambda s: math.dist(s['at'], him), default=None)
        if near is None or math.dist(near['at'], him) > 4.0:
            near = {'at': [round(v, 1) for v in him[:3]], 'cells': {}}
            book.append(near)
            del book[:-12]
        return near

    def spots(self, at, reach):
        """Every second metre of the floor around a place, on the same piece of floor: [(cell, (x, y, z))]."""
        nm, rooms = self.ground(at)
        if not rooms:
            return []
        key = (round(at[0]), round(at[1]), round(at[2]), reach)
        got = self.places.get(key)
        if got is None:
            big, got = max(rooms, key=rooms.get), []
            for i in range(math.ceil((at[0] - reach) / 2), math.floor((at[0] + reach) / 2) + 1):
                for j in range(math.ceil((at[1] - reach) / 2), math.floor((at[1] + reach) / 2) + 1):
                    if math.hypot(2 * i - at[0], 2 * j - at[1]) > reach:
                        continue
                    for poly, p in nm.locate_all(2.0 * i, 2.0 * j, None, 0.2, 4):
                        if nm.islands[poly] == big and abs(p[2] - at[2]) < 3.5:
                            got.append((f'{2 * i},{2 * j},{round(p[2])}', (2.0 * i, 2.0 * j, p[2])))
            if len(self.places) > 300:
                self.places.clear()
            self.places[key] = got
        return got

    @staticmethod
    def dark(c):
        """Two rays met a wall there and nothing ever saw through."""
        return c is not None and c[1] == 0 and c[0] >= 2

    def hidden(self, i, at, reach, taken):
        """The best place near `at` that he cannot see, or None; what is not known yet is asked for."""
        me, cells, best = self.pose[i], self.sight['cells'], None
        old = (self.orders.get(i) or {}).get('cover')
        for cell, p in self.spots(at, reach):
            c = cells.get(cell)
            if c is None or (c[1] == 0 and c[0] < 2):
                self.asking.append((cell, p))
            if not self.dark(c):
                continue
            far = d2(at, p) + 0.4 * d2(me, p) + (6.0 if any(d2(p, q) < 1.9 for q in taken) else 0.0) - (3.0 if old and d2(old, p) < 0.5 else 0.0)
            if best is None or far < best[0]:
                best = (far, p)
        return best[1] if best else None

    def take_cover(self):
        """A bot that guards or waits and was hit while he is there gets a place out of his sight beside its own."""
        him = self.watcher() if COVER else None
        self.watch, self.asking = him[0] if him else None, []
        if him is None:
            self.sight = None
            return
        self.sight = self.sight_of(him[1])
        for b in self.live:                                # what the game itself says of the place a bot stands on
            v = b.los_seen.get(self.watch)
            if v and v[0] and self.now - v[1] < 0.5:
                p = self.pose[b.i]
                x, y = 2 * round(p[0] / 2), 2 * round(p[1] / 2)
                if d2(p, (x, y)) < 0.7:
                    self.sight['cells'].setdefault(f'{x},{y},{round(p[2])}', [0, 0])[1] += 1
        taken, sore = [], {b.i for b in self.live if self.sore(b)}
        for i, o in self.new.items():
            if o['job'] == 'guard':
                at, reach = o['at'], 8.0
                if any(d2(e['pos'], o['thing']) < 14.0 for k, e, n in self.enemies(lambda n: n.startswith('sq_bridge_lvl')) if k != self.watch):
                    continue                               # a Vex is close to its Conflux: that comes first
            elif o['job'] == 'with you' and self.you is not None:
                at, reach = self.to_you(), 10.0
            else:
                continue
            p = self.hidden(i, at, reach, taken) if at else None      # (asked for everybody: known when it is needed)
            if p is not None and i in sore:
                o['cover'] = p
                taken.append(p)

    def sight_asks(self, n):
        """At most n rays the brain should have the game look along: [(question, from, to)]."""
        out = [(('post', q), a, z) for q, a, z in self.probe[:n]]      # (where to shoot a Gorgon from: these first)
        del self.probe[:n]
        out += [(('him', c), a, z) for c, a, z in self.him_asks(n - len(out))]
        if self.on and self.near_eyes and n > len(out):
            out += [(('eye', q), a, z) for q, a, z in self.eyes.asks(n - len(out), self.now)]
        return out

    def him_asks(self, n):
        """The Templar's part of them. Each place twice, 3 s apart."""
        if self.sight is None or n <= 0:
            return []
        him, out = self.sight['at'], []
        for cell, p in self.asking:
            if self.now - self.asked.get(cell, -99.0) < 3.0:
                continue
            a = (p[0], p[1], p[2] + CHEST_M)
            d = math.dist(a, him)
            if d < SHORT_M + 3.0:
                continue
            k = (d - SHORT_M) / d
            self.asked[cell] = self.now
            out.append((cell, a, tuple(a[c] + (him[c] - a[c]) * k for c in range(3))))
            if len(out) >= n:
                break
        return out

    def sight_answers(self, asks, walls):
        """walls: for each ray whether it met something."""
        for ((what, q), _, _), wall in zip(asks, walls):
            if what == 'post':
                if self.mem.get('posts'):
                    self.mem['posts']['said'][q] = wall
                    self.t = -99.0                          # (nothing waits a quarter of a second now)
            elif what == 'eye':
                self.eyes.answer(q, wall)
            elif self.sight is not None:
                self.sight['cells'].setdefault(q, [0, 0])[0 if wall else 1] += 1

    # ---- the Oracles: who sees which from where ------------------------------------------------------------------------------
    def open_eyes(self, phase):
        """The Oracles of this part, and what the game's rays have to say about them: only while somebody is in that room (where
        nothing is loaded a ray meets nothing)."""
        groups = EYES.get(phase)() if phase in EYES else []
        self.near_eyes, self.eyes.now = [], self.now
        for names in groups:
            ats = [self.obj[n] for n in names if self.obj.get(n)]
            if ats and any(min(d2(p, a) for a in ats) < 45.0 and abs(p[2] - ats[0][2]) < 25.0 for p in self.pose.values()):
                self.near_eyes = ats
                self.eyes.lay_out(getattr(self.B.NAV, 'nm', None), ats)
                break
        for b in self.live:                                # where a bot stands and what the game says of its line to its Oracle
            for k, v in b.los_seen.items():
                if isinstance(k, tuple) and k[0] == 'o' and self.now - v[1] < POLL_S and self.obj.get(k[1]):
                    self.eyes.stood(self.obj[k[1]], self.pose[b.i], v[0] == 0)
        self.eyes.save(self.now)

    def asks_much(self):
        """Is there a lot to ask the game's rays about (the first seconds in a room)?"""
        return self.on and (bool(self.probe) or bool(self.near_eyes) and len(self.eyes.queue) > 0)

    def in_sight(self, b, name):
        """Does this bot see this Oracle from where it is? The game's own word if it is fresh, else what is known of the place."""
        v = b.los_seen.get(('o', name))
        if v and self.now - v[1] < 0.7:
            return v[0] == 1
        return self.eyes.known(self.obj[name], self.pose[b.i])

    def must(self, i):
        """An Oracle is up and it is this bot's: nothing else counts (no cover, no other enemy, no way back)."""
        o = self.orders.get(i) or {}
        return self.on and (o.get('job') == 'shoot' or bool(o.get('full')))

    def full(self, i):
        """Ten seconds to kill a Gorgon: no reload in them (the bots' own cheat, only here)."""
        return self.on and bool((self.orders.get(i) or {}).get('full'))

    def soon(self, i):
        """It is put where it has to be at once, and as often as it takes."""
        return self.on and bool((self.orders.get(i) or {}).get('now'))

    def lull(self, i):
        """No Oracle is up: the moment to fill the magazine."""
        return self.on and bool((self.orders.get(i) or {}).get('lull'))

    def look_at(self, i):
        """What a bot with nothing to shoot at looks at: the place of the Oracle it waits for, one after the other."""
        w = (self.orders.get(i) or {}).get('eyes') if self.on else None
        return w[int(self.now / 2.0) % len(w)] if w else None

    def refuge(self, me, reach=14.0):
        """The nearest place out of his sight that is known, for a bot that has to get its health back."""
        if self.sight is None:
            return None
        got = [p for cell, p in self.spots(me, reach) if self.dark(self.sight['cells'].get(cell))]
        return min(got, key=lambda p: d2(me, p)) if got else None

    # ---- the well: who is marked steps through it --------------------------------------------------------------------
    def cleanse(self, who, well, volume):
        """Sends these bots into the well while it is there; the ones that stood in it are clean."""
        box = self.vol.get(volume)
        at = self.obj.get(well)
        if at is None:
            return
        clean = self.mem.setdefault('clean', {})
        wet = self.up(well) is not None
        for i in who:
            me = self.pose[i]
            if wet and ((box and box[0][0] <= me[0] <= box[1][0] and box[0][1] <= me[1] <= box[1][1]) or d2(me, at) < 2.0):
                clean[i] = self.now
                continue
            self.order(i, 'stand', at=self.floor(at), r=1.2 if wet else 7.0, rush=wet, why='into the well' if wet else 'waits for the well')

    # ---- what a bot shoots at ------------------------------------------------------------------------------------------
    def score(self, b, me, eid, e, d):
        """How far away this enemy feels to this bot (less is better); None: not one to shoot at."""
        o = self.orders.get(b.i) or {}
        if eid[0] == 'o':
            return -200.0 if o.get('key') == eid else None      # (whose each one is: shooters())
        name = self.name_of(e)
        fn = BIAS.get(self.part[0])
        bias = fn(self, b, o, name, e, me, d) if fn else 0.0
        if bias is None or (o.get('quiet') and bias > -60.0) or self.side(me) != self.side(e['pos']):
            return None
        if o.get('job') == 'shoot':
            return None                                   #
        hold = self.B.HOLD_JOB.get('spots', {}).get(b.i)
        c = getattr(self.B, 'COACH', None)
        if hold is not None:
            if bias > -30.0 and d2(e['pos'], hold) > (15.0 if c is not None and c.detained(b.i, self.now) else 60.0):
                return None
        elif o.get('job') == 'guard':
            if d2(e['pos'], o['thing']) > o.get('reach', 55.0) and not (SNIPER in name and d < SNIPER_M):
                return None
        elif bias > -30.0 and self.you is not None and d2(e['pos'], self.you) > self.habit(b.i, 'chase_m', 40.0) and d > 12.0:
            return None
        return d + bias

    # ---- where a bot is, for the brain -----------------------------------------------------------------------------------
    def goal(self, i, me):
        """Where a bot with nothing to shoot at goes: a place, None (stay), or False (the brain's own way)."""
        o = self.orders.get(i)
        if not self.on or not o:
            return False
        if o.get('cover'):
            return o['cover'] if d2(me, o['cover']) > 0.8 else None
        if o['job'] == 'with you':
            if self.you is None:
                return None
            return self.to_you() if d2(me, self.you) > max(5.0, o.get('r', 9.0) * 0.7) else None
        if o['job'] == 'hold':
            return False                                     # (its place is a hold: the brain takes it there)
        if o['job'] == 'still':
            return None
        if o['job'] == 'shoot':
            if o.get('at'):
                return o['at'] if d2(me, o['at']) > 0.6 else None
            return self.floor(self.obj.get(o['key'][1]))
        return o['at'] if d2(me, o['at']) > min(1.0, o.get('r', 1.0)) else None

    def to_you(self):
        """The floor under you: in a jump, or up on something, there is no way to where you are, and a straight run at you
        ends at the next edge."""
        return self.on_floor(self.you, 8.0, True) or self.you

    def quiet(self, i):
        return self.on and bool((self.orders.get(i) or {}).get('quiet'))

    def still(self, i, me):
        """True when the bot should stand where it is (no wandering, no hops)."""
        return self.on and i in self.orders and self.orders[i]['job'] in ('still', 'stand', 'trail', 'steps', 'with you', 'guard') and self.goal(i, me) is None

    def move(self, b, me, tgt, dist, hidden, fwd, strafe, toward):
        """The move for this step, or None for the brain's own."""
        o = self.orders.get(b.i) if self.on else None
        if not o or b.i in self.B.HOLD_JOB.get('spots', {}):
            return None
        mv = self.job_move(b, me, o, tgt, dist, hidden, fwd, strafe, toward)
        if mv is not None or not tgt or hidden or o['job'] not in ('with you', 'guard'):
            return mv
        # In a fight, where its job wants it: the brain's own dance, but no push away from a post, no step into a big one
        # (closer than that it is all legs and arms, and nothing can be aimed at) and none over an edge
        f, s, e = fwd, strafe, self.B.ENEMIES.get(tgt[0])
        big = e is not None and any(x in self.name_of(e) for x in BIG)
        if big and dist < 10.0:
            f = -0.8
        elif f > 0.0 and (o['job'] == 'guard' or (big and dist < 14.0)):
            f = 0.0
        if abs(f) < 0.2 and abs(s) < 0.2:
            s = 0.7 if int(self.now / 0.9 + b.i * 0.37) % 2 else -0.7
        return self.keep_on(b, me, f, s)

    def keep_on(self, b, me, f, s):
        """The move, cut where it leads off the floor (as far as the walking map knows)."""
        nm = getattr(self.B.NAV, 'nm', None)
        if nm is None or not nm.locate_all(me[0], me[1], me[2], 0.4, 1):
            return f, s
        yaw, sg = b.yaw, getattr(b, 'strafe_sign', 1.0)
        for f_, s_ in ((f, s), (0.0, s), (0.0, -s), (f, 0.0)):
            if abs(f_) + abs(s_) < 0.1:
                continue
            x = me[0] + (math.cos(yaw) * f_ - math.sin(yaw) * s_ * sg) * 0.8
            y = me[1] + (math.sin(yaw) * f_ + math.cos(yaw) * s_ * sg) * 0.8
            if nm.locate_all(x, y, me[2], 0.3, 1):
                return f_, s_
        return 0.0, 0.0

    def job_move(self, b, me, o, tgt, dist, hidden, fwd, strafe, toward):
        job = o['job']
        if job == 'still':
            return 0.0, 0.0
        if o.get('cover'):                                 # out of the Templar's sight: there, and no further than two metres from it
            d = d2(me, o['cover'])
            if d > 2.0 or (d > 0.8 and (not tgt or hidden)):
                f, s = toward(o['cover'])
                return (f * 0.6, s * 0.6) if d < 2.5 else (f, s)
            if not tgt or hidden:
                return 0.0, 0.0
            yaw, sg = b.yaw, getattr(b, 'strafe_sign', 1.0)
            nx = me[0] + (math.cos(yaw) * fwd - math.sin(yaw) * strafe * sg) * 0.6
            ny = me[1] + (math.sin(yaw) * fwd + math.cos(yaw) * strafe * sg) * 0.6
            if d2((nx, ny), o['cover']) > 1.5:
                f, s = toward(o['cover'])
                return f * 0.5, s * 0.5
            return None
        if job == 'steps':                                 # (straight at the next footstep: the walking map knows nothing here)
            d = d2(me, o['at'])
            if d <= o.get('r', 0.8):
                return 0.0, 0.0
            a = math.atan2(o['at'][1] - me[1], o['at'][0] - me[0]) - b.yaw
            k = 0.6 if d < 2.0 else 1.0
            return math.cos(a) * k, math.sin(a) * getattr(b, 'strafe_sign', 1.0) * k
        if job in ('stand', 'trail'):
            d = d2(me, o['at'])
            if d <= o.get('r', 1.0):
                return 0.0, 0.0
            f, s = toward(o['at'])
            return (f * 0.5, s * 0.5) if d < 2.5 else (f, s)
        if job == 'guard':
            d = d2(me, o['at'])
            if d > o['r']:
                return toward(o['at'])
            yaw, sg = b.yaw, b.strafe_sign if hasattr(b, 'strafe_sign') else 1.0
            nx = me[0] + (math.cos(yaw) * fwd - math.sin(yaw) * strafe * sg) * 0.6
            ny = me[1] + (math.sin(yaw) * fwd + math.cos(yaw) * strafe * sg) * 0.6
            if d2((nx, ny), o['at']) > o['r'] - 0.5:
                f, s = toward(o['at'])
                return f * 0.5, s * 0.5
            return None if tgt else (0.0, 0.0)
        if job == 'shoot':
            at = self.obj.get(o['key'][1])
            if at is None:
                return None
            p = o.get('at')
            if p is None and not o.get('here'):            # nothing is known of the walls: nearer to it, as somebody new here would
                return toward(self.floor(at)) if hidden or d2(me, at) > o.get('near', 26.0) else (0.0, 0.0)
            d = d2(me, p) if p else 0.0
            if d < 0.6 or not (hidden or o.get('walk')):
                return 0.0, 0.0                            # it sees it: it stands still and shoots until it is gone
            f, s = toward(p)
            return (f * 0.6, s * 0.6) if d < 1.5 else (f, s)
        if job == 'with you' and self.you is not None:
            d = d2(me, self.you)
            if d > o.get('r', 9.0) and (not tgt or hidden or d > max(20.0, 2.0 * o.get('r', 9.0))):
                return toward(self.to_you())
            if not tgt:
                return 0.0, 0.0
        return None

    def hurry(self, i, me):
        """It has a way to go: it runs (the brain's own rule keeps it from running while it shoots)."""
        g = self.goal(i, me)
        if self.on and (self.orders.get(i) or {}).get('job') in ('trail', 'steps', 'shoot'):
            return bool(g) and d2(me, g) > 2.5
        return bool(g) and d2(me, g) > 6.0 and not self.quiet(i)

    def rush(self, i, me):
        """It has seconds to get somewhere (the Templar's ring, the well before the Ritual): it runs and shoots afterwards."""
        if not self.on:
            return False
        s = self.B.HOLD_JOB.get('spots', {}).get(i)
        if s is not None:
            return s in self.B.HOLD_BOXES and self.B.HOLD_WAIT.get(s, 20.0) < 5.0 and d2(me, s) > 3.0 and self.part[0] == 'bridge_phase03'
        o = self.orders.get(i) or {}
        return bool(o.get('rush')) and d2(me, o['at']) > 3.0

    def way(self, a, b):
        """Metres to walk from a to b over the map; far when there is no way."""
        nav = self.B.NAV
        if getattr(nav, 'nm', None) is None:
            return d2(a, b)
        key = (round(a[0]), round(a[1]), round(b[0]), round(b[1]))
        got = self.ways.get(key)
        if got is None:
            pth = nav.path(a, b)
            got = sum(d2(pth[k], pth[k + 1]) for k in range(len(pth) - 1)) if pth else d2(a, b) + 60.0
            if len(self.ways) > 2000:
                self.ways.clear()
            self.ways[key] = got
        return got

    def burst(self, i):
        """Everything it has, now: heavy and super."""
        return self.on and bool((self.orders.get(i) or {}).get('burst'))

    def save(self, i):
        """Keep heavy and super for the moment that counts."""
        return self.on and bool((self.orders.get(i) or {}).get('save'))

    def can_reach(self, a, b):
        """Is there a way for a bot to walk to where you fell? Not into another time, and not into the abyss."""
        if not self.on:
            return True
        if self.side(a) != self.side(b) or d2(a, b) > 160.0:
            return False
        return self.part[0] != 'throne_phase00' or abs(a[2] - b[2]) < 8.0

    def comes_back(self, i, you):
        """Where a bot that fell gets its new body: beside you. But while you are in another time, one that fell outside comes back
        outside, at the pillar that opens your way home, and so does any when nobody is left out there (with all five beside
        you in the past nobody could open the gate again)."""
        if not self.on:
            return you
        # Atheon's Oracles still sing in the time it was sent to: back there (one bot alone does not get them all)
        cast, away = self.st.get('cast') or {}, self.mem.get('sent') or []
        s = cast.get('what')
        if self.part[0] == 'throne_phase02' and s in SIDES and i in away and not self.mem.get('back') and self.lasts.get(i) and self.side(self.lasts[i]) == s \
                and (you is None or self.side(you) != s):
            there = self.obj.get(f'vex_raid_time_gate_{s}_b._destination_a')
            return self.floor(there) if there else you
        if you is None or self.side(you) == 'present':
            return you
        fell, gate = self.lasts.get(i), self.obj.get(f'{self.side(you)}_pillar.o_altar')
        out = any(self.side(p) == 'present' for p in self.pose.values())
        return self.floor(gate) if gate and ((fell and self.side(fell) == 'present') or not out) else you

    def catchup(self, i, me, now):
        """None: the brain's own catch-up; False: leave it where it is; a place: put it beside that now."""
        if not self.on:
            return None
        o = self.orders.get(i) or {}
        if 'put' in o or o.get('job') not in ('guard', 'stand', 'shoot'):
            return o.get('put')
        # It has a place of its own to be: it is not pulled back to you, but one that finds no way there for 15 s is put there
        at = self.goal(i, me) or None
        way = self.mem.setdefault('way', {})
        w = way.get(i)
        d = d2(me, at) if at else 0.0
        if d > 90.0:                                      # another room: nobody walks that
            return at
        if d >= 14.0:                                     # (a way round leads away from the place at first)
            d = self.way(me, at)
        key = (o['job'], o.get('why'))
        if not at or d < 14.0 or w is None or w[0] != key or now - w[3] > 2.0 or d < w[1] - 2.0:
            way[i] = [key, d, now, now]
            return False
        w[3] = now
        if now - w[2] < (6.0 if o.get('rush') else 15.0):          # (the well before the Ritual, the Templar's ring: seconds)
            return False
        way.pop(i)
        return at

    def holds(self):
        """Places the script needs somebody to stand in: like holds.json's (box, how many)."""
        if not self.on:
            return []
        out = []
        for h in HOLDS[self.part[0]](self) if self.part[0] in HOLDS else ():
            if isinstance(h, dict):                          # (this part says itself which bot stands where)
                out.append(h)
                continue
            name, want, why = h
            v = self.vol.get(name)
            if v and want > 0:
                out.append({'name': name, 'box': v, 'want': want, 'world': None, 'why': why, 'spots': self.places_in(v, want), 'wait': 3.0})
        return out

    def fell_through(self, spot):
        """(the centre plate: bot 5 was put on 79,-395 five times in 36 s and was under it every time): the
        walking map has floor there and the game has none. Nobody is sent to that spot again."""
        if self.on and all(d2(spot, q) > 0.5 for q in self.no_floor):
            self.no_floor.append(tuple(spot[:3]))
            self.floors.clear()
            self.say(f'raid: no floor in the game at {[round(v, 1) for v in spot[:3]]}: nobody stands there any more')

    def places_in(self, box, n):
        """n places inside a box where a bot can stand: the middle of a pillar's box is the pillar itself, and one of the
        Templar's places is a ledge of its own (then: soon put there, see hold_update). [] when there is no map."""
        mid_ = mid(box)
        rx, ry = (box[1][0] - box[0][0]) / 2, (box[1][1] - box[0][1]) / 2
        if not self.ground(mid_)[1]:
            return []
        for any_piece in (False, True):
            out = []
            for k in (0.0, 0.45, 0.6, 0.3, 0.75):
                for a in range(8 if k else 1):
                    p = self.on_floor((mid_[0] + rx * k * math.cos(a * math.pi / 4), mid_[1] + ry * k * math.sin(a * math.pi / 4), mid_[2]), 1.0, any_piece, box)
                    if p and abs(p[0] - mid_[0]) < rx - 0.4 and abs(p[1] - mid_[1]) < ry - 0.4 and all(d2(p, q) > 1.4 for q in out) \
                            and all(d2(p, q) > 1.2 for q in self.no_floor):
                        out.append(p)
                        if len(out) == n:
                            return out
            if out:
                return out
        return []


# ---- the parts ------------------------------------------------------------------------------------------------------------
PLATES = ('left', 'right', 'center')
PLATE_BOX = '%s_switch_pillar._volume'
PRAETORIAN = 'sq_raid_phase00_%s_leader'
SPIRE = 'venus_raid_warp_ruins_tower.o_laser'
CLOUD = {'left': 'sq_raid_phase00_left_cloud', 'right': 'sq_raid_phase00_right_cloud', 'center': 'sq_raid_phase00_cloud'}
LEND_M = 140.0              # m of way a bot goes over to another plate to help
ASIDE_M = 3.5               # m a bot on a plate keeps from the Praetorian who stands on it


def plates(r):
    """two to a plate, the Praetorian who comes for it first; one the Vex took is won back"""
    at = {s: mid(r.vol[PLATE_BOX % s]) for s in PLATES if r.vol.get(PLATE_BOX % s)}
    if len(at) < 3 or ((r.up(SPIRE) or {}).get('dev') or 0.0) >= 0.5:
        r.mem['post'] = {}
        r.with_you(9.0)                                      # the Spire stands (or nothing is known of the plates)
        return
    st = r.st.get('plates') or {}
    begun = r.mem['begun'] = r.mem.get('begun') or any(v != 'dark' for v in st.values())
    is_ = {s: 'open' if begun and st.get(s, 'dark') == 'dark' else st.get(s, 'dark') for s in PLATES}
    lost = {s for s in PLATES if is_[s] in ('theirs', 'open', 'taking')}
    boss = {s: next((e['pos'] for _, e, _ in r.enemies(lambda n, s=s: n == PRAETORIAN % s)), None) for s in PLATES}
    seen = r.mem.setdefault('seen', {})
    seen.update({i: r.now for i in r.pose})                  # (a bot whose place is not known for a moment keeps its plate)
    post = r.mem['post'] = {i: s for i, s in (r.mem.get('post') or {}).items() if r.now - seen.get(i, -9.0) < 3.0}
    who = lambda s: [i for i in post if post[i] == s]
    # how it went, for the coach
    was, saw = r.mem.setdefault('was', {}), r.mem.setdefault('saw', {})
    for s in PLATES:
        if was.get(s) in ('ours', 'taking') and is_[s] in ('open', 'theirs') and boss[s] is not None and d2(boss[s], at[s]) < 15.0:
            for i in who(s):
                r.give(i, False, 'boss_m', 5.0, 'lost the plate', f'a Praetorian took the {s} plate')
        if was.get(s) == 'taking' and is_[s] == 'ours':
            for i in who(s):
                r.give(i, True, 'boss_m', 0.0, 'won it back', f'the {s} plate')
        was[s] = is_[s]
        if boss[s] is not None:
            saw[s] = saw.get(s) or d2(boss[s], at[s]) < 50.0
        else:
            if saw.pop(s, False) and is_[s] == 'ours':
                for i in who(s):
                    r.give(i, True, 'boss_m', -1.0, 'stopped him', f'the Praetorian of the {s} plate')
    # yours is the plate you stand at; the others want two, yours one
    if r.you is not None:
        s = min(PLATES, key=lambda s: d2(r.you, at[s]))
        if d2(r.you, at[s]) < 14.0:
            r.mem['yours'] = s
        elif r.mem.get('yours') and d2(r.you, at[r.mem['yours']]) > 40.0:
            r.mem['yours'] = None
    want = {s: 1 if s == r.mem.get('yours') else 2 for s in PLATES}
    # (offline: you did no damage, and one bot shot at one Praetorian for seven minutes): where only one bot is and the Vex
    # come (their cloud says so six seconds before), one comes over from the nearest plate where nothing is going on. Nobody has
    # to stand on a quiet plate; it goes back when its own turn comes
    r.mem['boss_at'] = boss
    hot = {s: boss[s] is not None or s in lost or bool(r.alive(CLOUD[s])) for s in PLATES}
    lent = r.mem.get('lent')                                 # (from, to)
    if lent and (not hot[lent[1]] or want[lent[0]] < 2 or want[lent[1]] > 1 or (hot[lent[0]] and boss[lent[1]] is None and lent[1] not in lost)):
        lent = None
    if not lent and begun:
        alone = [s for s in PLATES if hot[s] and want[s] == 1]
        quiet = [s for s in PLATES if not hot[s] and want[s] > 1]
        if alone and quiet:
            lent = min(((q, s) for s in alone for q in quiet), key=lambda x: r.way(at[x[0]], at[x[1]]))
            if r.way(at[lent[0]], at[lent[1]]) > LEND_M:
                lent = None
    r.mem['lent'] = lent
    if lent:
        want[lent[0]], want[lent[1]] = want[lent[0]] - 1, want[lent[1]] + 1
    up = r.B.YOU_DOWN.get('reviver') if r.B.YOU_DOWN else None
    for b in r.live:
        if b.i == up or b.revive_job():
            post.pop(b.i, None)
        elif b.i not in post:
            post[b.i] = min(PLATES, key=lambda s: (len(who(s)) >= want[s], len(who(s)) > 0, s not in lost, len(who(s)) - want[s],
                                                   r.way(r.pose[b.i], at[s])))
    for s in PLATES:                                         # nobody there: one from where there are two
        if not who(s):
            more = [i for i in post if len(who(post[i])) > 1 and i in r.pose]
            if more:
                post[min(more, key=lambda i: (post[i] in lost, r.way(r.pose[i], at[s])))] = s
    over = [s for s in PLATES if len(who(s)) > want[s]]
    under = [s for s in PLATES if len(who(s)) < want[s]]
    if over and under:                                       # you went to another plate and stayed
        if r.now - r.mem.setdefault('uneven', r.now) > (0.5 if lent or r.mem.get('was_lent') else 4.0):
            can = [(i, s) for i in who(over[0]) if i in r.pose for s in under]
            if can:
                i, s = min(can, key=lambda x: r.way(r.pose[x[0]], at[x[1]]))
                post[i] = s
            r.mem.pop('uneven')
    else:
        r.mem.pop('uneven', None)
    if lent:
        r.mem['was_lent'] = True
    elif not over and not under:
        r.mem['was_lent'] = False
    r.mem['at'] = at
    seat = r.mem['seat'] = {i: q for i, q in (r.mem.get('seat') or {}).items() if post.get(i) == q[0]}
    for i, s in post.items():
        if i not in seat:
            seat[i] = (s, next(k for k in range(9) if (s, k) not in seat.values()))
        if i not in r.pose:
            continue
        near = boss[s] is not None and d2(boss[s], at[s]) < r.habit(i, 'boss_m', 45.0)
        r.order(i, 'hold', burst=near, save=not near,
                why=f'the {s} plate' + ('' if s not in lost or not begun else ': wins it back') + (', his Praetorian' if near else ''))


def step_aside(r, s, v, spots):
    """The Praetorian stands on the plate, on the bots' own places (nothing can be aimed at there, and he hits hardest there): they
    stay on the plate, on the side away from him."""
    him = (r.mem.get('boss_at') or {}).get(s)
    kept = r.mem.setdefault('aside', {})
    if him is None or all(d2(p, him) > ASIDE_M for p in spots) or abs(him[2] - spots[0][2]) > 4.0:
        if him is None or d2(him, spots[0]) > 9.0:
            kept.pop(s, None)
        return kept.get(s) or spots
    old = kept.get(s)
    if old and len(old) == len(spots) and all(d2(p, him) > ASIDE_M - 0.7 for p in old):
        return old
    out = []
    for p in sorted(r.places_in(v, 14), key=lambda p: (d2(p, him) < ASIDE_M, d2(p, spots[0]) if d2(p, him) >= ASIDE_M else -d2(p, him))):
        if len(out) < len(spots) and all(d2(p, q) > 1.4 for q in out):
            out.append(p)
    kept[s] = out if len(out) == len(spots) else spots
    return kept[s]


def plates_holds(r):
    for s in PLATES:
        v, bots = r.vol.get(PLATE_BOX % s), {i: q[1] for i, q in (r.mem.get('seat') or {}).items() if q[0] == s}
        if v and bots and r.mem.get('post'):
            spots = r.places_in(v, max(bots.values()) + 1)
            if spots:
                spots = step_aside(r, s, v, spots)
                yield {'name': PLATE_BOX % s, 'box': v, 'want': len(bots), 'world': None, 'why': f'the {s} plate', 'wait': 8.0,    # (300 m around to the right one)
                       'bots': {i: spots[k % len(spots)] for i, k in bots.items()}}


def plates_bias(r, b, o, name, e, me, d):
    if name.endswith('_cloud'):
        return None                                          # what brings them is nothing to shoot at
    s, at = (r.mem.get('post') or {}).get(b.i), r.mem.get('at') or {}
    for side in PLATES:
        if name == PRAETORIAN % side:
            if side == s:
                return -80.0 if d < 70.0 else -10.0          # he has a long way to walk: from the first step of it
            return -10.0 if d < 35.0 else 5.0
    return -6.0 if s and name == f'sq_raid_phase00_{s}' else 0.0


def way_in(r):
    """close to you, on the way to the Well"""
    r.with_you(8.0)


CONFLUX = 'venus_raid_defense_%s.o_vex_block'


def confluxes(r):
    """share the lit Confluxes out and stop the Vex before they reach one"""
    lit = [s for s in ('center', 'left', 'right') if r.up(CONFLUX % s) and 0.05 <= (r.up(CONFLUX % s).get('dev') or 0.0) < 0.45]
    foes = r.enemies()
    marks(r, foes)
    for s in ('center', 'left', 'right'):
        kept(r, s, CONFLUX % s, f'{s} Conflux')
    r.mem['lit'] = {s: r.obj.get(CONFLUX % s) for s in lit}
    if not lit:
        r.with_you(12.0)                                     # between two stages the Fanatics come to where you are
        return
    want = r.mem['want_cf'] = spread(r, lit, foes)
    jobs = r.share([(s, r.obj[CONFLUX % s], want[s]) for s in lit], 'conflux')
    for s in lit:
        r.guard(r.obj[CONFLUX % s], [i for i, x in jobs.items() if x == s], f'{s} Conflux', foes)


def kept(r, s, name, why):
    """How a Conflux went, for the coach and for who goes where: its light says how many Vex got to it (0.1 more each; at the fourth
    everybody dies). Returns that number."""
    o = r.up(name) or {}
    dev, was = o.get('dev') or 0.0, r.mem.setdefault('dev', {}).get(s, 0.0)
    slips = r.mem.setdefault('slips', {})
    if was >= 0.05 and dev > was + 0.05 and dev < 0.45:
        slips[s] = slips.get(s, 0) + 1
        for i, x in r.orders.items():
            if x.get('why') == why:
                r.give(i, False, 'guard_r', -1.0, 'let one through', f'a Vex reached the {why}')
    if was >= 0.05 and (dev >= 0.45 or not o):
        for i, x in r.orders.items():
            if x.get('why') == why and was < 0.15:
                r.give(i, True, 'guard_r', 0.5, 'kept it clean', f'nothing reached the {why}')
    r.mem['dev'][s] = dev
    if dev < 0.05:
        slips.pop(s, None)                                   # a new stage, a new Conflux
    return slips.get(s, 0)


def goal_of(name, lit):
    """Which lit Conflux this Vex walks to: its lane's own; the ones from the middle go to the centre one when that is lit."""
    if not name.startswith('sq_bridge_lvl'):
        return None
    side = 'left' if '_left' in name else 'right' if '_right' in name else None
    s = 'center' if '_c_' in name and 'center' in lit else side
    return s if s in lit else (lit[0] if len(lit) == 1 else None)


def spread(r, lit, foes):
    """How many bots each lit Conflux gets : as many as its Vex are, the near ones counting more, and one at least.
    You count for one where you stand, until a Vex got through beside you. One that lost something before gets more: at the
    fourth Vex it is gone, and everybody with it."""
    n = len(r.free())
    load = r.mem.setdefault('load', {})
    # (one whose squad is not known: to the nearest)
    goal = [(e['pos'], goal_of(name, lit) if name else min(lit, key=lambda s: d2(e['pos'], r.obj[CONFLUX % s]))) for _, e, name in foes]
    for s in lit:
        at = r.obj[CONFLUX % s]
        l = sum(1.0 if d > 40.0 else 2.0 if d > 14.0 else 3.0 for d in (d2(p, at) for p, g in goal if g == s))
        l = (l + 1.0) * (1.0 + 0.35 * r.mem.get('slips', {}).get(s, 0))
        load[s] = load[s] + (l - load[s]) * min(1.0, POLL_S / 3.0) if s in load else l
    here = min(lit, key=lambda s: d2(r.you, r.obj[CONFLUX % s])) if r.you else None
    if here and (d2(r.you, r.obj[CONFLUX % here]) > 25.0 or r.mem.get('slips', {}).get(here)):
        here = None
    old = r.mem.get('want_cf') or {}
    want = {s: 1 for s in lit} if n >= len(lit) else {s: 0 for s in lit}
    for _ in range(n - sum(want.values())):
        # (1.25: who is there already stays, unless another one is clearly worse off)
        s = max(lit, key=lambda s: load[s] * (1.25 if want[s] < old.get(s, 0) else 1.0) / (want[s] + 0.5 + (0.75 if s == here else 0.0)))
        want[s] += 1
    return want


def marks(r, foes):
    """A Fanatic that blew up beside a bot leaves its stain on it: through the well when there is a moment for it."""
    was, r.mem['fan'] = r.mem.get('fan', {}), {k: e['pos'] for k, e, n in foes if n.startswith('sq_panic')}
    dirty = r.mem.setdefault('dirty', {})
    for k, p in was.items():
        if k not in r.mem['fan']:
            for b in r.live:
                if d2(r.pose[b.i], p) < 6.5:
                    dirty[b.i] = r.now
    clean = r.mem.setdefault('clean', {})
    for i, t in list(dirty.items()):
        if clean.get(i, -99.0) > t:
            del dirty[i]
    ritual = any(n.endswith('au_expulsion_cue') for n in (r.st.get('seq') or {})) or r.alive('venus_raid_expulsion.sq_ultra_hydra')
    lit = [r.obj[CONFLUX % s] for s in ('center', 'left', 'right') if r.lit(CONFLUX % s)]
    pressed = any(d2(e['pos'], at) < 14.0 for _, e, n in foes for at in lit if n.startswith('sq_bridge_lvl'))
    if dirty and r.up('venus_raid_pit_p1.o_well') and (ritual or not pressed):
        r.cleanse([b.i for b in r.free() if b.i in dirty], 'venus_raid_pit_p1.o_well', 'venus_raid_pit_p1.tv_small')


def confluxes_bias(r, b, o, name, e, me, d):
    if 'ultra_hydra' in name or 'cloud' in name:
        return None                                          # the Templar only visits: nothing hurts him yet
    lit = r.mem.get('lit') or {}
    db = min((d2(e['pos'], at) for at in lit.values() if at), default=99.0)
    if name.startswith('sq_bridge_lvl'):
        # the one nearest to a Conflux counts most, whoever is nearest to the bot
        return min(db, 60.0) * 0.8 - d * 0.5 - (45.0 if db < 12.0 else 0.0)
    if name.startswith('sq_panic'):
        return -12.0 if d > 9.0 else 0.0                     # a Fanatic is shot while it is still away from everybody
    return 0.0


# ---- the Oracles --------------------------------------------------------------------------------------------------------
# Somebody has eyes on each of them all the time, in teams; not every bot runs for every Oracle. Where everybody stands comes from what
# the game's own rays say (eyes.py). FIRST is for the seconds until they have said so.
# NOTE: FIRST is from ONE run (56578, one player with five bots): three places bots stood at when their shots hit Oracles, as the game's
# own damage events said, and the Oracles they hit from there. Somewhere to start, not a fact about the room: the rays' answers take
# its place. Everything else about the room is read from your places (raid_places.py) and your walking map (nav_from_packages.py).
FIRST = [((92.0, 48.0, -149.5), ('do', 're', 'mi', 'fa')), ((69.0, 79.5, -148.0), ('la', 'ti', 'fa')), ((118.0, 60.0, -146.0), ('so', 'mi'))]
EYES = {}                    # phase -> the groups of Oracles to know about (filled below)


def short(name):
    """vex_security_ti._destruct -> ti; oracle[3]._destruct -> oracle[3]"""
    return name.split('.')[0].replace('vex_security_', '').replace('ultra_minotaur_', '')


def place_for(r, b, name, taken=()):
    """Where this bot has to go to see this Oracle; the place it is on its way to stays, unless the game says it is none."""
    o, at = r.orders.get(b.i) or {}, r.obj[name]
    if o.get('job') == 'shoot' and o['key'][1] == name and o.get('at') and r.eyes.known(at, o['at']) is not False:
        return o['at']
    return r.eyes.stand(at, r.pose[b.i], r.way, taken)


def shooters(r, up, most=None, only=None, own=None):
    """Who shoots which Oracle. Each one that is up, the oldest first, gets the bot that has it down soonest: one of its own team, who sees
    it from where it stands or from a few steps away; the one that is on it stays on it until it is gone. Who is left over helps with
    its own team's, and with another's only when it sees that one from where it stands. Returns the bots that shoot.
    most: how many at most; only: just these bots; own: {bot: the Oracles of its team}."""
    free = [b for b in r.free() if only is None or b.i in only]
    up = sorted(up, key=lambda x: -(x[1].get('up_s') or 0.0))
    old = {i: x['key'][1] for i, x in r.orders.items() if x.get('job') == 'shoot'}
    got, memo = {}, {}

    def cost(b, name):
        """Seconds until it has its gun on it (ours: 5.5 m/s and a second to turn and aim)."""
        k = (b.i, name)
        if k not in memo:
            if r.in_sight(b, name):
                memo[k] = (0.0, None)
            else:
                p = place_for(r, b, name, [memo[(i, n)][1] for i, n in got.items() if memo[(i, n)][1]])
                memo[k] = (1.0 + (r.way(r.pose[b.i], p) / 5.5 if p else 4.0 + d2(r.pose[b.i], r.obj[name]) / 5.5), p)
        return memo[k][0] - (3.0 if old.get(b.i) == name else 0.0) + (0.0 if own is None or name in own.get(b.i, ()) else 4.0)

    for name, _ in up:
        rest = [b for b in free if b.i not in got]
        if rest and (most is None or len(got) < most):
            got[min(rest, key=lambda b: cost(b, name)).i] = name
    for b in free:
        if b.i in got or (most is not None and len(got) >= most):
            continue
        mine = [n for n, _ in up if own is None or n in own.get(b.i, ())]
        mine = [n for n in mine if cost(b, n) < 5.0] or [n for n, _ in up if r.in_sight(b, n)]
        if mine:
            got[b.i] = min(mine, key=lambda n: (sum(1 for x in got.values() if x == n), cost(b, n)))
    for i, name in got.items():
        p = memo[(i, name)][1] if (i, name) in memo else None
        far = p is not None and d2(r.pose[i], p) > 6.0
        r.order(i, 'shoot', key=('o', name), at=p, here=p is None and bool(r.in_sight(next(b for b in r.live if b.i == i), name)), walk=p is not None,
                rush=far, near=26.0, why=short(name))
    return got


def oracle_school(r, names, own=None):
    """Which Oracles went and how: shot (a star for who was on it), or sung to the end (a mark for its team, and more weight for it when
    the places are given out)."""
    was = r.mem.get('oracles', {})
    now_up = {}
    # (a wipe takes them all away: nobody shot them, and nobody missed them)
    if r.st.get('wiping') or (r.st.get('phase_s') is not None and r.st['phase_s'] < 3.0):
        was = {}
    gone = r.st.get('gone') or {}
    for name in names:
        o = (r.st.get('objects') or {}).get(name)
        if o and not o.get('dead') and r.obj.get(name):
            now_up[name] = o
            r.targets_up[name] = r.obj[name]
        elif name in was:
            took = was[name].get('up_s') or 0.0
            dead = bool(o and o.get('dead')) or bool((gone.get(name) or {}).get('shot'))
            if not dead and not was[name].get('left') and took < 2.6:
                continue                                     # the seven notes at the start come and go by themselves
            shot = dead or (name not in gone and took < 14.0)
            on = sorted(i for i, x in r.orders.items() if x.get('key') == ('o', name))
            its = on if shot else sorted(set(on) | {i for i, n in (own or {}).items() if name in n})
            r.say(f"raid: Oracle {short(name)}: {'shot' if shot else 'NOT SHOT'} after {took:.1f} s" + (f' (bots {on})' if on else ' (no bot on it)'))
            r.eyes.went(r.obj[name], shot)
            for i in its:
                r.give(i, shot, 'near_m', 0.0, 'Oracle down' if shot else 'Oracle missed', f'{short(name)} after {took:.0f} s')
    r.mem['oracles'] = now_up
    return list(now_up.items())


def seats(r, names):
    """{bot: (its place, the Oracles of its team)}. A bot keeps its place for the whole fight; when the places change everybody takes
    the nearest."""
    ats = [r.obj[n] for n in names]
    plan = r.eyes.teams(ats, r.crew)
    if plan is None:
        first = [(p, {n for n in names if any(d2(r.obj[n], r.obj[f'vex_security_{k}._destruct']) < 3.0 for k in ks)}) for p, ks in FIRST
                 if all(r.obj.get(f'vex_security_{k}._destruct') for k in ks)]
        plan = [{'at': r.floor((first[k % len(first)][0][0] + 2.5 * (k // len(first)),) + first[k % len(first)][0][1:]), 'own': [names.index(n) for n in names if n in first[k % len(first)][1]],
                 'team': k % len(first)} for k in range(r.crew)] if first else []
    if not plan:
        return {}
    key = tuple((round(q['at'][0]), round(q['at'][1])) for q in plan)
    if r.seats.get('key') != key:
        r.seats = {'key': key, 'who': {}}
        r.say('raid: the teams: ' + '; '.join(f"{[round(v) for v in plan[k]['at']]} watches {', '.join(short(names[o]) for o in plan[k]['own'])}"
                                                for k in range(len(plan)) if all(q['team'] != plan[k]['team'] for q in plan[:k])))
    who = r.seats['who']
    for b in r.live:
        if b.i not in who:
            left = [k for k in range(len(plan)) if k not in who.values()]
            if left:
                full = {plan[k]['team'] for k in who.values()}      # (a team with nobody first)
                who[b.i] = min(left, key=lambda k: (plan[k]['team'] in full, r.way(r.pose[b.i], plan[k]['at'])))
    return {i: (plan[k]['at'], tuple(names[o] for o in plan[k]['own'])) for i, k in who.items()}


def oracles(r):
    """teams of two, each with its place and its own Oracles in sight; one missed: everybody through the well before the Ritual"""
    names = [n for n in (f'vex_security_{k}._destruct' for k in NOTES) if r.obj.get(n)]
    seat = seats(r, names)
    own = {i: q[1] for i, q in seat.items()}
    up = oracle_school(r, names, own)
    marked = sorted(f"{n}{(r.up(f'vex_security_{n}._hop_on') or {}).get('inc')}" for n in NOTES if r.up(f'vex_security_{n}._hop_on'))
    if marked != r.mem.get('marked'):
        r.mem['marked'], r.mem['marked_t'] = marked, r.now
    visit = r.alive('venus_raid_expulsion.sq_ultra_hydra')
    if marked and (visit or not up):
        clean = r.mem.setdefault('clean', {})
        who = [b.i for b in r.free() if clean.get(b.i, -99.0) < r.mem['marked_t']]
        if who and (visit or r.now - r.mem['marked_t'] > 4.0):
            r.cleanse(who, 'venus_raid_pit_p2.o_well', 'venus_raid_pit_p2.tv_small')
    if up:
        shooters(r, up, own=own if seat else None)
    for b in r.free():
        q = seat.get(b.i)
        if q:
            r.order(b.i, 'guard', at=q[0], thing=q[0], r=2.0, reach=60.0, lull=not up, eyes=[r.obj[n] for n in q[1]] or None,
                    why='eyes on ' + ', '.join(short(n) for n in q[1]) if q[1] else 'at its place')
    r.with_you(9.0)


# (measured in one run: the Hobgoblins on the ledges around the arena did two fifths of all the damage the Vex did, and
# there are two more every 15 s until all eight ledges are taken): while no Oracle sings they come first, before a Goblin that is
# not close. From the side posts the near edge of every one of the eight ledges is 23 to 52 m away (their own boxes).
SNIPER, SNIPER_M, SNIPER_BIAS = 'bridge_sniper', 59.0, -38.0      # (59: brain.py fires at up to 60 m)


def oracles_bias(r, b, o, name, e, me, d):
    if 'ultra_hydra' in name or 'cloud' in name:
        return None
    if SNIPER in name:
        return SNIPER_BIAS if d < SNIPER_M else 0.0
    return 0.0


TELEPORT = 'venus_raid_ultra_hydra_teleport[%d]'
# Three places, so that one of them is at most 24 m of walking away from each of his five rings; a ring is up for ten seconds, and two lie
# on ledges with a long way round. NOTE: ours, worked out offline: where the rings are is the content's
# (venus_raid_ultra_hydra_teleport[0..4] in your places, raid_places.py), the ways are the game's own walking map
# (nav_from_packages.py; Raid.way() gives them again). No run or video showed anybody standing there.
RING_POSTS = {'by the right ledge': (104.3, 59.7, -143.0), 'by the left ledge': (62.4, 40.6, -147.5), 'by the front': (105.7, 32.2, -146.0)}


def templar(r):
    """three wait where every ring is near, two are with you; his shield down: two run to the ring, everybody at him"""
    held = 'bridge_phase03.venus_raid_relic_1.o_relic' in (r.st.get('held') or {})
    if held:
        r.mem['begun'] = True
    boss = r.alive('sq_ultra_hydra')
    if not (r.mem.get('begun') or boss):
        r.with_you(8.0)
        return
    up = oracle_school(r, [f'oracle[{k}]._destruct' for k in range(6)])
    shield = r.hop('ho_ultra_hydra_shield')
    if not shield:
        r.open_season(lambda n: n == 'sq_ultra_hydra')
    ring = next((k for k in range(5) if r.up(TELEPORT % k + '.no_teleport_indicator')), None)
    was = r.mem.get('ring')
    if was is not None and ring != was[0]:                     # how the ring went
        moved = (r.st.get('objects') or {}).get(TELEPORT % was[0] + '.no_teleport_indicator') is None and shield
        for i in was[1]:
            r.give(i, not moved, 'slow_m', 0.0 if not moved else -0.5, 'kept him here' if not moved else 'let him go', f'ring {was[0]}')
    r.mem['ring'] = (ring, [i for i in r.B.HOLD_JOB.get('spots', {})]) if ring is not None else None
    if up:
        shooters(r, up, most=max(len(up), 3) if shield else 1)
    at = next((e['pos'] for _, e, n in r.enemies(lambda n: n == 'sq_ultra_hydra')), None)
    for i, k in r.share([(k, p, 1) for k, p in RING_POSTS.items()], 'ring post').items():
        down = not shield and at is not None
        r.order(i, 'guard', at=r.floor(RING_POSTS[k]), thing=at if down else RING_POSTS[k], r=6.0, reach=60.0, put=False,
                burst=down, save=not down, why=('on him, ' if down else '') + k)
    if not shield and at is not None:
        for b in r.free():
            r.order(b.i, 'guard', at=r.view(b.i, at, best=22.0, hi=38.0), thing=at, r=7.0, reach=60.0, burst=True, put=False, why='on him')
    r.with_you(14.0, burst=not shield, save=shield, why='on him' if not shield else 'near you')


def templar_holds(r):
    for k in range(5):
        if r.up(TELEPORT % k + '.no_teleport_indicator'):
            v = r.vol.get(TELEPORT % k + '.tv_teleport_area')
            yours = r.you is not None and v and v[0][0] <= r.you[0] <= v[1][0] and v[0][1] <= r.you[1] <= v[1][1]
            yield TELEPORT % k + '.tv_teleport_area', 2 + (1 if yours else 0), 'keeps the Templar here'


def templar_bias(r, b, o, name, e, me, d):
    if name == 'sq_ultra_hydra':
        return None if r.hop('ho_ultra_hydra_shield') else -45.0
    if 'minotaur_adds' in name:
        return -8.0
    return 0.0


GORGON = 'harpy_patrol'


def in_the_open(r, a, b):
    """Nothing between two places, as far as the walking map knows; where it knows nothing, nothing counts as between."""
    nav = r.B.NAV
    knows = getattr(nav, 'covered', None)
    if getattr(nav, 'nm', None) is not None and knows is not None and not (knows(a) and knows(b)):
        return True
    return r.B.clear_shot(a, b)


def gorgon_near(r, p, m=GORGON_SEES_M):
    """The nearest Gorgon that could see a place."""
    best = None
    for _, e, n in r.enemies(lambda n: GORGON in n):
        d = math.dist(p[:3], e['pos'][:3])
        if d < m and (best is None or d < best) and in_the_open(r, p, e['pos']):
            best = d
    return best


def walk(r):
    """close to you, no shot at a Gorgon; down the shaft: beside you as soon as you stand somewhere"""
    if r.you is not None:
        z = r.mem.get('z')
        if z is None or abs(z[0] - r.you[2]) > 0.6:
            r.mem['z'] = z = (r.you[2], r.now)
    stands = r.you is not None and r.now - z[1] > 1.0
    if r.you is not None and r.off_map(r.you):
        # (on a ledge of the shaft the bots were put on places you had fallen through, again and again, and one
        # died): they stay where they are until you stand where there is floor to stand beside you
        for b in r.free():
            r.order(b.i, 'still', at=r.pose[b.i], quiet=True, put=False, why='until you are down')
        return
    far_t = r.mem.setdefault('far_t', {})
    for b in r.free():
        me = r.pose[b.i]
        behind = r.you is not None and (abs(me[2] - r.you[2]) >= 7.0 or d2(me, r.you) >= 28.0)
        since = far_t.setdefault(b.i, r.now) if behind else far_t.pop(b.i, None)
        far = behind and stands and r.now - since > 2.0
        r.order(b.i, 'with you', r=6.0, put=r.you if far else False, **({'why': 'down after you'} if far else {}))


def walk_bias(r, b, o, name, e, me, d):
    return None if GORGON in name else 0.0


class Maze:
    """The labyrinth as the bots know it: where there is floor (rocks are holes in it), and the rounds the Gorgons walk
    (venus_raid_1.paths.json, from YOUR game files). It says what a Gorgon sees now and in the next few seconds."""
    CELL = 0.5

    def __init__(self, nm, rounds):
        self.nm = nm
        self.rounds = {}
        xs, ys, zs = [], [], []
        for name, pts in rounds.items():
            loop = []
            for a, b in zip(pts, pts[1:] + pts[:1]):
                n = max(1, int(d2(a, b)))
                loop += [tuple(a[k] + (b[k] - a[k]) * j / n for k in range(3)) for j in range(n)]
            self.rounds[name.split('.')[0]] = loop
            xs += [p[0] for p in pts]; ys += [p[1] for p in pts]; zs += [p[2] for p in pts]
        self.x0, self.y0 = min(xs) - 45.0, min(ys) - 80.0
        self.w, self.h = int((max(xs) + 45.0 - self.x0) / self.CELL), int((max(ys) + 45.0 - self.y0) / self.CELL)
        z0, z1 = min(zs) - 12.0, max(zs) + 12.0
        self.low = min(zs)                                   # (how low the lowest of them flies)
        self.floor = bytearray(self.w * self.h)
        for i, poly in enumerate(nm.polys):
            if not z0 < nm.cent[i][2] < z1:
                continue
            px, py, c = [(v[0] - self.x0) / self.CELL for v in poly], [(v[1] - self.y0) / self.CELL for v in poly], self.CELL
            for cx in range(max(0, int(min(px))), min(self.w, int(max(px)) + 1)):
                for cy in range(max(0, int(min(py))), min(self.h, int(max(py)) + 1)):
                    if not self.floor[cy * self.w + cx] and nm._inside(poly, self.x0 + (cx + 0.5) * c, self.y0 + (cy + 0.5) * c):
                        self.floor[cy * self.w + cx] = 1
        self.at, self.speed = {}, {}

    def sees(self, a, b):
        """Could something at a see something at b? Yes, unless a rock stands well across: on the straight line and on the
        ones a step to either side of it. A gap wider than 15 m is the abyss: one sees across it."""
        d = d2(a, b) or 1.0
        ox, oy = -(b[1] - a[1]) / d * 0.8, (b[0] - a[0]) / d * 0.8
        return any(self.open(a, (b[0] + k * ox, b[1] + k * oy), d) for k in (0, 1, -1))

    def spots(self, g, to, p):
        """Would a Gorgon at g on its way to `to` see somebody at p?"""
        d = d2(g, p)
        if d > SPOTS_M:
            return False
        if d > BESIDE_M and d2(g, to) > 0.2:
            a = math.atan2(p[1] - g[1], p[0] - g[0]) - math.atan2(to[1] - g[1], to[0] - g[0])
            if abs((a + math.pi) % (2.0 * math.pi) - math.pi) > SPOTS_AT:
                return False
        return self.sees(g, p)

    def open(self, a, b, d):
        n = max(2, int(d / self.CELL))
        w, h, f = self.w, self.h, self.floor
        dx, dy, run = (b[0] - a[0]) / n / self.CELL, (b[1] - a[1]) / n / self.CELL, 0
        x, y = (a[0] - self.x0) / self.CELL, (a[1] - self.y0) / self.CELL
        for _ in range(n - 1):
            x += dx
            y += dy
            if 0 <= x < w and 0 <= y < h and f[int(y) * w + int(x)]:
                if 5 < run < 30:                             # 2.5 m to 15 m without floor: a rock
                    return False
                run = 0
            else:
                run += 1
        return True

    def follow(self, name, pos, now):
        """Keeps where on its round a Gorgon is and how fast it goes."""
        loop = self.rounds.get(name.split('.')[0])
        if not loop:
            return
        k = min(range(len(loop)), key=lambda i: d2(loop[i], pos))
        was = self.at.get(name)
        if was and now - was[1] > 0.9:
            step = (k - was[0]) % len(loop)
            if step < len(loop) / 2:
                v = step / (now - was[1])
                self.speed[name] = 0.7 * self.speed.get(name, 3.0) + 0.3 * min(8.0, v)
            self.at[name] = (k, now)
        elif not was:
            self.at[name] = (k, now)

    def soon(self, name, pos, s):
        """Where it is in s seconds, on its round; where it is now when its round is not known."""
        loop = self.rounds.get(name.split('.')[0])
        if not loop or len(loop) < 5:
            return pos
        k = min(range(len(loop)), key=lambda i: d2(loop[i], pos))
        if d2(loop[k], pos) > 8.0:
            return pos
        return loop[int(k + s * self.speed.get(name, 3.0)) % len(loop)]


# What a Gorgon sees, measured in one run (where everybody was, five times a second, against the client's own word that one had
# seen somebody): the first sighting of each of the eight came with somebody 11 to 15 m ahead of it, within 50 degrees of where it flew
# and nothing in between, half a second to a second after he had come that close. 13 m to its side it saw nobody, and neither did it
# behind. What counts here is a little more than that (ours); it was 42 m all around before, and the bots stayed at the door.
SPOTS_M, SPOTS_AT, BESIDE_M = 22.0, math.radians(75.0), 9.0
POSTS_M = (9.0, 13.0, 19.0)        # from how far the bots shoot the one that saw somebody (nearer than eight they use their hands: at 2 m
                                   # four rounds took a bot 2.5 s that a magazine of ten needs at 12 m)


def solo_parts():
    """The parts you do alone: mod.json "raid_solo" (["gorgons", "jump"] without it; [] = the bots come along, as before)."""
    names = {'gorgons': 'pit_phase00', 'jump': 'throne_phase00'}
    try:
        with open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'mod.json'), encoding='utf-8') as f:
            want = json.load(f).get('raid_solo')
    except (OSError, ValueError):
        want = None
    return set(names.values()) if want is None else {names[x] for x in want if x in names}


SOLO = solo_parts()


def wait_outside(r):
    """The bots stay where you came in: out of the Gorgons' sight, no shot, never put beside you. The Labyrinth is the player's
    alone (mod.json "raid_solo")."""
    if r.maze is None and r.rounds and getattr(r.B.NAV, 'nm', None) is not None:
        r.maze = Maze(r.B.NAV.nm, r.rounds)
    foes = [(n, e['pos']) for _, e, n in r.enemies(lambda n: GORGON in n)] if r.maze is not None else []
    for n, p in foes:
        r.maze.follow(n, p, r.now)
    home = r.mem.get('home')
    if home is None and r.you is not None:
        # where you came in; a bot already waiting there says it better when you are well inside (the brains began again)
        near = [p for p in r.pose.values() if math.dist(p[:3], r.you[:3]) > 25.0 and watched(r, p[:3], foes, 6.0) is None]
        home = r.mem['home'] = tuple((near[0] if near else r.you)[:3])
    seen = r.mem.setdefault('soon', {})
    taken = []
    for k, i in enumerate(sorted(b.i for b in r.free())):
        me = tuple(r.pose[i][:3])
        was = seen.get(i)
        if was is None or r.now - was[0] > 0.45:
            seen[i] = was = (r.now, watched(r, me, foes, 3.0))
        away = home is not None and (d2(me, home) > 12.0 or abs(me[2] - home[2]) > 5.0)
        if home is not None and (away or was[1] is not None) and r.now - r.mem.setdefault('put_t', {}).get(i, -9.0) > 3.2:
            spots = [r.floor(r.around(home, k + j, 6, m)) for m in (2.2, 4.0) for j in range(6)] + [home]
            to = next((p for p in spots if all(d2(p, q) > 1.2 for q in taken) and abs(p[2] - home[2]) < 2.5 and watched(r, p, foes, 6.0) is None), None)
            if to is not None and d2(me, to) > 1.5:
                r.mem['put_t'][i] = r.now
                seen.pop(i, None)
                taken.append(to)
                r.order(i, 'still', at=to, quiet=True, put=(to[0], to[1], to[2], 0.3), why='waits at the entrance')
                continue
        taken.append(me)
        r.order(i, 'still', at=me, quiet=True, put=False, why='waits at the entrance')


def gorgons(r):
    """yours alone: they wait at the entrance (mod.json "raid_solo")"""
    if 'pit_phase00' in SOLO:
        wait_outside(r)
    else:
        gorgons_together(r)


def gorgons_together(r):
    """no shot; they wait where nothing sees them and come to you whenever you stop somewhere safe; an alarm: all at it"""
    trail = r.mem.setdefault('trail', [])
    if r.you is not None and (not trail or math.dist(trail[-1], r.you[:3]) > 1.0):
        if trail and math.dist(trail[-1], r.you[:3]) > 12.0:
            trail.clear()                                    # you came back to life or were put somewhere: a new trail
        trail.append(tuple(r.you[:3]))
        del trail[:-400]
        r.mem['rest'] = r.now
    foes = [(n, e['pos']) for _, e, n in r.enemies(lambda n: GORGON in n)]
    awake = [n for n, q in (r.st.get('squads') or {}).items() if GORGON in n and q.get('engaged') and q.get('n')]
    was = r.mem.get('awake', [])
    r.mem['awake'] = awake
    for n in [n for n in awake if n not in was]:
        g = next((p for m, p in foes if m == n), None)
        if g and r.live:
            i = min(r.pose, key=lambda i_: math.dist(r.pose[i_][:3], g[:3]))
            if r.you is None or math.dist(r.pose[i][:3], g[:3]) < math.dist(r.you[:3], g[:3]):
                r.give(i, False, 'trail_m', -0.5, 'seen', 'a Gorgon saw it before it saw you')
    if awake:
        r.open_season(lambda n: n in awake)
        since = r.mem.setdefault('since', {})
        for n in awake:
            since.setdefault(n, r.now)
        n = min(awake, key=since.get)                       # (the one that saw somebody first: its ten seconds are over first)
        r.mem['first'] = n
        alarm(r, n, next((p for m, p in foes if m == n), None), [(m, p) for m, p in foes if m not in awake])
        return
    r.mem.pop('since', None)
    r.mem.pop('posts', None)
    if r.maze is None and r.rounds and getattr(r.B.NAV, 'nm', None) is not None:
        r.maze = Maze(r.B.NAV.nm, r.rounds)
    if r.maze is not None and r.you is not None and r.you[2] < r.maze.low - 1.3 and r.off_map(r.you) and len(r.B.YOUR_STEPS) > 3:
        r.follow(quiet=True)                                # (lower than any of them: the way down to the abyss, past the last one)
        return
    order = sorted(b.i for b in r.free())
    if r.maze is not None:
        for n, p in foes:
            r.maze.follow(n, p, r.now)
        hide(r, order, trail, foes)
    else:
        creep(r, order, trail)


def alarm(r, name, g, others):
    """A Gorgon has seen somebody: ten seconds later everybody is dead, unless it is. It has 9000 health and one bot does 330 a second
    with the gun in its hand, while it sees it and has rounds (measured in one run): five at once from the first second need seven, and
    the 15 it took then went into walls, teammates in the line and hands. So each gets a place of its own around it, 9 to 19 m off, with
    a clear line (the game's own rays say so; until they have answered, the walking map does), floor under it and no other Gorgon coming
    by, and is there at once."""
    posts = r.mem.get('posts')
    if g is not None and (posts is None or posts['n'] != name or math.dist(posts['at'], g) > 6.0):
        lo, best, hi = POSTS_M
        floor = [(c, p) for c, p in r.spots(r.floor(g), hi) if lo <= d2(p, g) <= hi and (r.maze is None or r.maze.open(p, g, d2(p, g)))]
        floor.sort(key=lambda f: abs(d2(f[1], g) - best) + (0.0 if r.you is None else 0.1 * d2(f[1], r.you)))
        seen = [f for f in floor[:48] if r.maze is not None and watched(r, f[1], others, 9.0) is not None]
        floor = [f for f in floor if f not in seen] or seen
        posts = r.mem['posts'] = {'n': name, 'at': tuple(g), 't': r.now, 'floor': floor[:32], 'said': {}, 'has': {}}
        r.probe = []
        for c, p in posts['floor']:
            a = (p[0], p[1], p[2] + 1.5)
            k = max(0.0, 1.0 - 2.5 / max(2.5, math.dist(a, g)))              # (up to its own body)
            r.probe.append(((c, 'line'), a, tuple(a[q] + (g[q] - a[q]) * k for q in range(3))))
            r.probe.append(((c, 'floor'), (p[0], p[1], p[2] + 1.0), (p[0], p[1], p[2] - 1.2)))
    bots = r.free()
    if posts is None or not posts['floor'] or g is None:
        for b in bots:
            far = r.you is not None and math.dist(r.pose[b.i][:3], r.you[:3]) > 15.0
            r.order(b.i, 'with you', r=12.0, burst=True, put=r.you if far else None, why='at the Gorgon that saw us')
        return
    said, has = posts['said'], posts['has']
    good = [p for c, p in posts['floor'] if said.get((c, 'line')) is False and said.get((c, 'floor')) is True]
    if not good and r.now - posts['t'] < 0.35:              # (the rays are on their way)
        for b in bots:
            r.order(b.i, 'still', at=r.pose[b.i], burst=True, put=False, why='a Gorgon saw us')
        return
    good = good or [p for c, p in posts['floor'] if said.get((c, 'line')) is not True and said.get((c, 'floor')) is not False]
    # what counts in the end is the game's own word for the one who stands there: half a second without sight of it, and he gets another place
    him = next((k for k, _, _ in r.enemies(lambda m: m == name)), None)
    blind = posts.setdefault('blind', {})
    for b in bots:
        p, v = has.get(b.i), b.los_seen.get(him)
        if p is None or d2(r.pose[b.i], p) > 2.5 or v is None or r.now - v[1] > 0.5 or v[0] != 0:
            blind.pop(b.i, None)
        elif r.now - blind.setdefault(b.i, r.now) >= 0.5:
            blind.pop(b.i)
            posts['bad'] = posts.get('bad', []) + [p]
    good = [p for p in good if p not in posts.get('bad', ())] or good
    for i in [i for i, p in has.items() if p not in good]:
        del has[i]
    at = posts['at']
    turn = lambda p: math.atan2(p[1] - at[1], p[0] - at[0])
    apart = lambda p, q: abs((turn(p) - turn(q) + math.pi) % (2.0 * math.pi) - math.pi)
    for b in sorted(bots, key=lambda b: d2(r.pose[b.i], at)):
        if b.i in has:
            continue
        others = [has[i] for i in has] + ([r.you[:3]] if r.you is not None and d2(r.you, at) < 30.0 else [])
        # in nobody's line, and away from the others; one's own place if it is as good
        cost = lambda p: 0.3 * abs(d2(p, at) - POSTS_M[1]) + 0.05 * d2(p, r.pose[b.i]) + sum(6.0 * max(0.0, 0.5 - apart(p, q)) for q in others)
        if good:
            has[b.i] = min(good, key=cost)
    for b in bots:
        p = has.get(b.i)
        if p is None:
            r.order(b.i, 'with you', r=12.0, burst=True, full=True, put=None, why='at the Gorgon that saw us')
            continue
        far = d2(r.pose[b.i], p) > 2.5
        r.order(b.i, 'stand', at=p, r=1.2, burst=True, full=True, now=True, put=(p[0], p[1], p[2], 0.0) if far else False, why='at the Gorgon that saw us')


def watched(r, p, foes, seconds):
    """In how many seconds a Gorgon sees this place (None: not within `seconds`), on the rounds they walk."""
    s = 0.0
    near = [(n, q) for n, q in foes if d2(q, p) < SPOTS_M + 9.0 * seconds]
    while s <= seconds and near:
        for n, q in near:
            if r.maze.spots(r.maze.soon(n, q, s), r.maze.soon(n, q, s + 0.8), p):
                return s
        s += 0.75 if s < 6.0 else 1.5
    return None


def hideout(r, i, trail, foes, seconds, taken):
    """A place by you, on floor, that nothing sees for that long: on your last steps, or right around you."""
    you = r.you
    spots = [p for p in reversed(trail[-16:]) if d2(p, you) > 1.2]
    spots += [r.floor(r.around(you, k, 6, 2.2)) for k in range(6)]
    for p in spots:
        if all(d2(p, q) > 1.3 for q in taken) and abs(p[2] - you[2]) < 2.5 and watched(r, p, foes, seconds) is None:
            return p
    return None


def hide(r, order, trail, foes):
    """One bot more is one more to be seen. So they do not walk through the labyrinth behind you: they stand where nothing
    sees them, and when you have stopped somewhere safe they are beside you. A place that is about to be seen is left."""
    if r.you is not None and 'home' not in r.mem:
        r.mem['home'] = tuple(r.you[:3])                      # where you came in
    home = r.mem.get('home')
    calm = r.you is not None and r.now - r.mem.get('rest', r.now) > 2.0
    look = r.now - r.mem.get('look', -9.0) > 0.9
    if look:
        r.mem['look'] = r.now
    begin = home is not None and r.you is not None and d2(r.you, home) < 22.0 and look and watched(r, r.you, foes, 6.0) is None
    if look:
        r.mem['begin'] = begin
    put_t = r.mem.setdefault('put_t', {})
    taken = [r.pose[i][:3] for i in order]
    for i in order:
        me = r.pose[i][:3]
        rest = [q for q in taken if q is not me]
        was = r.mem.setdefault('soon', {}).get(i)              # (looked at twice a second; it costs)
        if was is None or r.now - was[0] > 0.45:
            r.mem['soon'][i] = was = (r.now, watched(r, me, foes, 3.0))
        soon = was[1]
        by_you = r.you is not None and math.dist(me, r.you[:3]) < 14.0
        if r.now - put_t.get(i, -9.0) > 3.2 and home is not None and r.you is not None:
            to, why = None, ''
            if soon is not None:
                to, why = hideout(r, i, trail, foes, 5.0, rest) or home, 'out of its sight'
            elif not by_you and calm and look and r.now - put_t.get(i, -99.0) > 15.0:
                to, why = hideout(r, i, trail, foes, 14.0, rest), 'beside you, where nothing sees'
            if to is not None and d2(me, to) > 2.0:
                put_t[i] = r.now
                r.mem['soon'].pop(i, None)
                taken.append(to)
                r.order(i, 'still', at=to, quiet=True, put=(to[0], to[1], to[2], 0.3), why=why)
                continue
        if r.mem.get('begin') and not (r.you is not None and d2(me, r.you) < 5.0):
            r.order(i, 'with you', r=5.0, quiet=True, put=False, why='up to where they see')
        else:
            r.order(i, 'still', at=me, quiet=True, put=False, why='nothing sees it here')


def creep(r, order, trail):
    """The same without the walking map: by what a Gorgon could see from where it is now."""
    for k, i in enumerate(order):
        me = r.pose[i]
        back = r.habit(i, 'trail_m', 2.5) + 1.7 * k
        at, left = (trail[-1] if trail else me), back        # that far back along your own steps
        for a, b_ in zip(reversed(trail[1:]), reversed(trail[:-1])):
            step = math.dist(a, b_)
            left -= step
            at = b_
            if left <= 0:
                break
        near_me, near_at = gorgon_near(r, me), gorgon_near(r, at)
        if near_me is not None and near_me < 26.0 and trail:
            # one comes near: back along the way that was safe, away from it
            hide = max(trail[-40:], key=lambda p: gorgon_near(r, p) or 99.0)
            r.order(i, 'trail', at=hide, r=1.0, quiet=True, put=False, why='out of its sight')
        elif near_at is not None or d2(me, at) < 1.2:
            r.order(i, 'still', at=me, quiet=True, put=False, why='still' if near_at is None else 'a Gorgon could see the next step')
        else:
            far = d2(me, at) > 35.0
            r.order(i, 'trail', at=at, r=1.0, quiet=True, put=r.you if far and r.you is not None and gorgon_near(r, r.you) is None else False,
                    why='in your footsteps')


def gorgons_bias(r, b, o, name, e, me, d):
    if GORGON in name:
        return (-120.0 if name == r.mem.get('first') else -80.0) if name in (r.mem.get('awake') or ()) else None
    return 0.0 if o.get('burst') else None


def jump(r):
    """they wait where they are; you on the far side: beside you"""
    land = r.vol.get('throne_phase00.tv_chasm_end')
    over = r.you is not None and land and land[0][0] - 3 <= r.you[0] <= land[1][0] + 3 and land[0][1] - 3 <= r.you[1] <= land[1][1] + 3 \
        and land[0][2] - 3 <= r.you[2] <= land[1][2] + 3
    if over:
        r.mem.setdefault('over_t', r.now)
    else:
        r.mem.pop('over_t', None)
    for b in r.free():
        me = r.pose[b.i]
        there = land and land[0][1] - 5 <= me[1] and me[2] < land[1][2] + 5
        if over and not there and r.now - r.mem['over_t'] > 1.5:
            r.order(b.i, 'with you', r=6.0, put=r.you, why='you are over')
        elif 'throne_phase00' in SOLO and not there:
            r.order(b.i, 'still', at=me, quiet=True, put=False, why='waits until you are over')
        elif r.you is not None and r.you[1] < 575.0 and r.you[2] > -556.0 and math.dist(me[:3], r.you[:3]) > 30.0:
            r.order(b.i, 'with you', r=6.0, put=r.you, why='through the labyrinth')
        elif not there and r.off_map(r.you) and r.you[1] < 575.0 and len(r.B.YOUR_STEPS) > 3:
            r.follow()
            break
        elif there or (r.you is not None and me[1] < 560.0 and d2(me, r.you) < 40.0):
            r.order(b.i, 'with you', r=7.0, put=False)
        else:
            r.order(b.i, 'still', at=me, put=False, why='waits at the edge')


THRONE = {'past': 'vex_raid_time_gate_past_a', 'future': 'vex_raid_time_gate_future_a'}


def gate_open(r, side):
    return r.up(THRONE[side] + '._source_a') is not None


def follow_times(r, slow=1.5):
    """Who goes with you is where you are: past, present or future."""
    y = r.side(r.last) if r.last is not None else 'present'
    if y != r.mem.get('time'):
        r.mem['time'], r.mem['time_t'] = y, r.now
    return y, r.now - r.mem['time_t'] > slow


def opener(r, y):
    """You are in another time, the way home is shut and nobody is out there to open it: after 8 s one of us is. Which bot, or None."""
    at = r.obj.get(f'{y}_pillar.o_altar') if y != 'present' else None
    if at is None or gate_open(r, y) or any(r.side(p) == 'present' for p in r.pose.values()):
        r.mem.pop('shut_in', None)
        return None
    if r.now - r.mem.setdefault('shut_in', r.now) < 8.0 or not r.free():
        return None
    i = max(b.i for b in r.free())
    r.order(i, 'stand', at=r.floor(at), r=3.0, put=r.floor(at), why='opens the way home')
    return i


def block_lit(r):
    o = r.up('final_pillar.o_vex_block')
    return bool(o) and (o.get('dev') or 0.0) >= 0.05


def gatekeepers(r):
    """the Hydra, a bot on each lit pillar, two at the past's while it is open, the rest with you"""
    y, settled = follow_times(r)
    opener(r, y)
    foes = r.enemies()
    here = [b for b in r.free() if r.side(r.pose[b.i]) == 'present']
    past = r.obj.get('past_pillar.o_altar') or mid(r.vol.get('past_pillar._volume'))
    was_open, is_open = r.mem.get('past_open', False), gate_open(r, 'past')
    guards = [i for i, x in r.orders.items() if x.get('why') == "the past's pillar"]
    if was_open and not is_open and r.lit('past_pillar.o_altar'):
        for i in guards:
            r.give(i, False, 'guard_r', -1.0, 'lost the pillar', 'a Praetorian shut the way to the past')
    r.mem['past_open'] = is_open
    block = r.obj.get('final_pillar.o_vex_block')
    slips = kept(r, 'block', 'final_pillar.o_vex_block', 'block in the middle')
    jobs = []
    if is_open and r.lit('past_pillar.o_altar') and past:
        jobs.append(('past', past, 2))
    if block_lit(r) and block and y != 'present':
        # (bench: all five went into the future with you and four Vex walked into the block: everybody dead). From the first
        # relic on three stay out here while you are away, four once two Vex got through; the pillar takes its share of them
        team = min(4 if slips >= 2 else 3, len(r.free()))
        at_pillar = 0 if not jobs else 1 if team < 4 or not r.enemies(lambda n: n.startswith('sq_p_past')) else 2
        jobs = [(s, p, at_pillar) for s, p, _ in jobs] + [('block', block, team - at_pillar)]
    if jobs and (here or y != 'present'):
        got = r.share(jobs, 'present')
        for s, p, why, more in (('past', past, "the past's pillar", dict(r=6.0, reach=35.0, dist=3.0)), ('block', block, 'block in the middle', dict(r=9.0, reach=60.0, dist=6.0))):
            who = [i for i, x in got.items() if x == s]
            if who:
                r.guard(p, who, why, foes, **more)
    if r.alive('sq_present_hydra') and not is_open:
        # one near each pillar already: they light the moment the Hydra is dead, and turning one takes its time
        spots = [(s, r.obj[f'{s}_pillar.o_altar'], 1) for s in SIDES if r.obj.get(f'{s}_pillar.o_altar')]
        for i, s in r.share(spots, 'ready').items():
            at = r.obj[f'{s}_pillar.o_altar']
            r.order(i, 'guard', at=r.floor(at), thing=at, r=5.0, reach=70.0, put=False, why=f'ready at the pillar of the {s}')
    if block_lit(r) and y == 'present' and block:
        r.guard(block, [b.i for b in r.free()], 'block in the middle', foes, r=12.0, reach=60.0, dist=8.0)
    for b in r.free():
        apart = r.side(r.pose[b.i]) != y
        r.order(b.i, 'with you', r=10.0, put=(r.you if apart and settled and r.you is not None else None), why=f'with you, {y}')


def mid(v):
    return [(v[0][k] + v[1][k]) / 2 for k in range(3)] if v else None


def gatekeepers_holds(r):
    for side in SIDES:
        if r.lit(f'{side}_pillar.o_altar') and not gate_open(r, side):
            yield f'{side}_pillar._volume', 1, f'turns the pillar of the {side}'


def gatekeepers_bias(r, b, o, name, e, me, d):
    if 'cloud' in name or 'warpgate' in name:
        return None
    if name.startswith('sq_p_past'):
        return -50.0
    if 'hydra' in name:
        return -12.0
    if name.startswith('sq_final'):
        at = r.obj.get('final_pillar.o_vex_block')
        return (min(d2(e['pos'], at), 60.0) * 0.8 - 25.0 - d * 0.5) if at else -20.0
    return 0.0


def atheon(r):
    """two on the pillar that opens the way home, some of us away with you, everybody at him in Time's Vengeance"""
    cast = r.st.get('cast') or {}
    side = cast.get('what') if cast.get('what') in SIDES and (cast.get('ago') or 0) < 110 else None
    y, settled = follow_times(r, 1.0)
    opener(r, y)
    vengeance = r.hop('ho_paradox_boss')
    boss = next((e['pos'] for _, e, n in r.enemies(lambda n: n == 'sq_ultra_minotaur')), None)
    if vengeance:
        r.open_season(lambda n: n == 'sq_ultra_minotaur')
    else:
        r.mem['no_vengeance_t'] = r.now                      # so the last round's is not taken for this one's
    up = oracle_school(r, [f'ultra_minotaur_oracle_{s}[{k}]._destruct' for s in SIDES for k in range(7)])
    if side and cast.get('id') != r.mem.get('cast'):
        r.mem.update(cast=cast.get('id'), sent=None, cast_t=r.now, seen=set(), back=False)
    ours = [(n, o) for n, o in up if side and f'_{side}[' in n]
    seen = r.mem.setdefault('seen', set())
    seen.update(n for n, _ in ours)
    if side and not r.mem.get('back'):
        # the way home is for after the last Oracle: when every one of that time has been up and none is any more
        r.mem['back'] = (vengeance and r.mem.get('no_vengeance_t', -99.0) > r.mem['cast_t']) or (len(seen) >= len(choir(r, side)) > 0 and not ours)
    if side and r.mem.get('sent') is None and r.now - r.mem['cast_t'] > 1.5:
        away = [b.i for b in r.live if r.side(r.pose[b.i]) == side]
        n = max(0, (2 if y == side else 3) - len(away)) if (y == side or not away) else 0
        rest = [b.i for b in r.free() if b.i not in away]
        rest.sort(key=lambda i: d2(r.pose[i], r.you) if r.you is not None and y == side else -d2(r.pose[i], r.obj.get(f'{side}_pillar.o_altar') or r.pose[i]))
        r.mem['sent'] = away + rest[:n]
        r.say(f"raid: to the {side}: {'you and ' if y == side else ''}bots {r.mem['sent']}")
    sent = r.mem.get('sent') or [] if side else []
    back = r.mem.get('back') or not side
    here = [b.i for b in r.free() if r.side(r.pose[b.i]) == 'present']
    if ours and not back:
        shooters(r, ours, only=[b.i for b in r.free() if r.side(r.pose[b.i]) == side])
    for b in r.free():
        i, mine = b.i, r.side(r.pose[b.i])
        if mine != 'present':
            middle = centre(choir(r, mine))
            gate = r.obj.get(f'vex_raid_time_gate_{mine}_b._source_a')
            if (back or mine != side) and y == mine:
                r.order(i, 'with you', r=8.0, put=False, why='home')
            elif (back or mine != side) and gate:
                # through the gate; when it stands open and you are on the other side of it, it comes out beside you
                r.mem.setdefault('late', {}).setdefault(i, r.now)
                over = (gate_open(r, mine) and settled) or r.now - r.mem['late'][i] > 25.0
                r.order(i, 'stand', at=r.floor(gate), r=3.0, put=r.you if over and r.you is not None else False, why='home')
                continue
            elif middle:
                k = sent.index(i) if i in sent else 0
                r.order(i, 'guard', at=r.floor(r.around(middle, k, 3, 4.0)), thing=middle, r=7.0, reach=45.0, put=False, why=f'in the {mine}')
            r.mem.setdefault('late', {}).pop(i, None)
            continue
        r.mem.setdefault('late', {}).pop(i, None)
        if vengeance and back and boss is not None:
            r.order(i, 'guard', at=r.view(i, boss), thing=boss, r=8.0, reach=60.0, burst=True, put=False, why="Time's Vengeance")
        elif i in sent and not back:
            # where the way there comes out: the gate that stands in that time ("b"; the "a" ones stand in the present)
            there = r.obj.get(f'vex_raid_time_gate_{side}_b._destination_a') or r.obj.get(f'relic_instance_{side}.o_relic')
            r.order(i, 'with you', r=8.0, put=(r.you if y == side else there), why=f'sent to the {side}')
        else:
            at = r.obj.get(f'{side}_pillar.o_altar') if side and not back else None
            both = centre([r.obj.get(f'{s}_pillar.o_altar') for s in SIDES])
            if at:
                r.order(i, 'guard', at=r.floor(r.around(at, here.index(i) if i in here else 0, 3, 6.0)), thing=at, r=9.0, reach=50.0, put=False, save=True, why='at the pillar')
            elif both:
                # nobody knows which pillar is next: between the two
                r.order(i, 'guard', at=r.floor(r.around(both, i % 5, 5, 5.0)), thing=both, r=10.0, reach=60.0, put=False, save=True, why='between the pillars')
            else:
                r.order(i, 'with you', r=12.0, put=False if y != 'present' else None, save=True)


def choir(r, side):
    """Where the Oracles of a time stand."""
    return [v for n, v in r.obj.items() if n.startswith(f'ultra_minotaur_oracle_{side}[') and n.endswith('_destruct')]


def centre(points):
    points = [p for p in points if p]
    return tuple(sum(p[k] for p in points) / len(points) for k in range(3)) if points else None


def atheon_holds(r):
    cast = r.st.get('cast') or {}
    side = cast.get('what')
    if side in SIDES and r.lit(f'{side}_pillar.o_altar') and not gate_open(r, side):
        yield f'{side}_pillar._volume', 2, 'opens the way home'


def atheon_bias(r, b, o, name, e, me, d):
    if 'cloud' in name or 'stimulus' in name:
        return None
    if name == 'sq_ultra_minotaur':
        return -45.0 if r.hop('ho_paradox_boss') else 25.0
    if 'harpy' in name:
        return -6.0
    return 0.0


ARENA = ([f'vex_security_{n}._destruct' for n in NOTES],)
EYES.update({'bridge_phase01': lambda: ARENA, 'bridge_phase02': lambda: ARENA, 'bridge_phase03': lambda: ARENA,
             'throne_phase02': lambda: tuple([f'ultra_minotaur_oracle_{s}[{k}]._destruct' for k in range(7)] for s in SIDES)})
PARTS = {'landing_phase01': plates, 'bridge_phase00': way_in, 'bridge_phase01': confluxes, 'bridge_phase02': oracles, 'bridge_phase03': templar, 'pit_phase01': walk, 'pit_phase00': gorgons,
         'throne_phase00': jump, 'throne_phase01': gatekeepers, 'throne_phase02': atheon}
BIAS = {'landing_phase01': plates_bias, 'bridge_phase01': confluxes_bias, 'bridge_phase02': oracles_bias, 'bridge_phase03': templar_bias, 'pit_phase01': walk_bias,
        'pit_phase00': gorgons_bias, 'throne_phase01': gatekeepers_bias, 'throne_phase02': atheon_bias}
HOLDS = {'landing_phase01': plates_holds, 'bridge_phase03': templar_holds, 'throne_phase01': gatekeepers_holds, 'throne_phase02': atheon_holds}
