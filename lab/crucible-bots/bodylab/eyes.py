# SPDX-License-Identifier: GPL-2.0-or-later
"""Where to stand to have an Oracle in sight (the Oracles spawn in fixed places, and a
coordinated fireteam would have someone with eyes on at least one the entire time ... they should work in teams").

Measured in one run, every shot read: an Oracle has 300 health and one bot has it down with four or five shots, 1.5 s
after its first hit. That first hit came 6 to 15 s after the Oracle, or never: the bots ran at it with a wall in between.

The places of the Oracles never change, and the walls do not either. So the game itself is asked, once, with its own rays: from
which places on the floor (every second metre of the walking map) is each of them in sight? What it says is kept in
eyes-<world>.json, so the next run knows it from the first second. Where a bot really stands counts too, every time.

  known(at, p)          True, False or None: can the Oracle at `at` be shot from p?
  stand(at, p)          the nearest place to p from which it can
  teams(spots, n)       n bots in teams of two: a place for every one, and which Oracles are its own

The answers are made from your game: keep them on your machine, never in the repository.
"""
import json
import math
import os

GRID = 2                          # m between the places asked about
NEAR_M, FAR_M = 5.0, 48.0         # ours: closer than this a bot looks up at it, further away its gun does much less
EYE_M, SHORT_M = 1.5, 1.8         # the ray goes from the eyes to just short of the Oracle, as brain.py's own does
TEAM_M = 5.0                      # m between the two of a team at most
SAVE_S = 300.0


def d2(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


class Eyes:
    def __init__(self, file=None, say=lambda m: None):
        self.file, self.say = file, say
        self.spots = {}           # 'x,y,z' of an Oracle -> {'at': [...], 'cells': {'x,y,z': [walls, clear]}}
        self.floor, self.map, self.around = [], None, None      # the places: [(cell, (x, y, z))]
        self.queue, self.asked = [], {}
        self.saved, self.dirty, self.told = None, False, False
        self.plans, self.stale, self.now = {}, True, 0.0      # (teams(): the places given out; something learned since; the clock)
        if file:
            try:
                got = json.load(open(file, encoding='utf-8'))
                self.spots, self.plans = got['spots'], {k: v for k, v in got.get('plans', {}).items()}
            except (OSError, ValueError, KeyError):
                pass

    # ---- the places -------------------------------------------------------------------------------------------------
    @staticmethod
    def name(at):
        return ','.join(str(round(v)) for v in at[:3])

    def spot(self, at):
        return self.spots.setdefault(self.name(at), {'at': [round(float(v), 2) for v in at[:3]], 'cells': {}})

    def lay_out(self, nm, ats):
        """The floor around these Oracles, once per map: every GRID m of the biggest piece of it."""
        key = (id(nm), tuple(sorted(self.name(a) for a in ats)))
        if self.map == key or nm is None or not ats:
            return
        self.map, self.floor = key, []
        lo = [min(a[k] for a in ats) - 30.0 for k in range(2)]
        hi = [max(a[k] for a in ats) + 30.0 for k in range(2)]
        mid = sum(a[2] for a in ats) / len(ats)
        size = {}
        for i, c in enumerate(nm.cent):
            if lo[0] < c[0] < hi[0] and lo[1] < c[1] < hi[1] and abs(c[2] - mid) < 14.0:
                size[nm.islands[i]] = size.get(nm.islands[i], 0) + 1
        if not size:
            return
        big = max(size, key=size.get)
        for i in range(math.ceil(lo[0] / GRID), math.floor(hi[0] / GRID) + 1):
            for j in range(math.ceil(lo[1] / GRID), math.floor(hi[1] / GRID) + 1):
                x, y = float(GRID * i), float(GRID * j)
                for poly, p in nm.locate_all(x, y, None, 0.2, 4):
                    if nm.islands[poly] == big and abs(p[2] - mid) < 14.0 and any(d2(p, a) <= FAR_M for a in ats):
                        self.floor.append((f'{round(x)},{round(y)},{round(p[2])}', (x, y, float(p[2]))))
        # the middle first: what the fireteam needs at once
        c = [sum(a[k] for a in ats) / len(ats) for k in range(2)]
        self.queue = [(cell, p, tuple(a[:3])) for cell, p in sorted(self.floor, key=lambda f: d2(f[1], c)) for a in ats
                      if NEAR_M <= math.dist(p, a) <= FAR_M and cell not in self.spot(a)['cells']]
        self.told = not self.queue
        self.stale = not self.told

    # ---- what the game says -------------------------------------------------------------------------------------------
    def asks(self, n, now):
        """At most n rays: [(question, from, to)]. One that got no answer within 3 s is asked again."""
        out, self.now = [], now
        while self.queue and len(out) < n:
            q = self.queue.pop(0)
            self.asked[(q[0], self.name(q[2]))] = (now, q)
            out.append(self.ray(q))
        for k in [k for k, (t, _) in self.asked.items() if now - t > 3.0][:max(0, n - len(out))]:
            q = self.asked[k][1]
            self.asked[k] = (now, q)
            out.append(self.ray(q))
        return out

    @staticmethod
    def ray(q):
        a, b = (q[1][0], q[1][1], q[1][2] + EYE_M), q[2]
        d = math.dist(a, b) or 1.0
        k = max(0.0, (d - SHORT_M) / d)
        return ((q[0], Eyes.name(b)), a, tuple(a[c] + (b[c] - a[c]) * k for c in range(3)))

    def answer(self, question, wall):
        got = self.asked.pop(question, None)
        if got is None:
            return
        self.count(got[1][2], question[0], wall, 2)
        if not self.queue and not self.asked and not self.told:
            self.told = self.stale = True
            clear = {k: sum(1 for c in s['cells'].values() if c[1] > c[0]) for k, s in self.spots.items()}
            self.say(f'eyes: the game has said from where each Oracle is in sight: {len(self.floor)} places on the floor; ' + ', '.join(f'{k}: {n}' for k, n in clear.items()))
            self.save(None)

    def count(self, at, cell, wall, n=1):
        c = self.spot(at)['cells'].setdefault(cell, [0, 0])
        was = c[1] > c[0]
        c[0 if wall else 1] += n
        if sum(c) > 60:
            c[0], c[1] = c[0] / 2, c[1] / 2
        if (c[1] > c[0]) != was:
            self.stale = True
        self.dirty = True

    def stood(self, at, p, wall):
        """A bot stands at p and the game says whether it sees the Oracle: that counts for the place it stands on."""
        x, y = GRID * round(p[0] / GRID), GRID * round(p[1] / GRID)
        if d2(p, (x, y)) < 0.6:
            self.count(at, f'{x},{y},{round(p[2])}', wall)

    def went(self, at, shot):
        """How one went: a place for an Oracle that was missed counts for more when the places are given out, until it is shot again."""
        s = self.spot(at)
        w = s.get('w', 1.0)
        s['w'] = round(max(1.0, w * 0.9) if shot else min(3.0, w * 1.35), 2)
        self.dirty = True

    def save(self, now):
        """Every SAVE_S seconds at most (None: now)."""
        if not self.file or not self.dirty or (now is not None and self.saved is not None and now - self.saved < SAVE_S):
            return
        self.saved, self.dirty = now if now is not None else self.saved, False
        try:
            tmp = self.file + '.tmp'
            with open(tmp, 'w', encoding='utf-8') as f:
                json.dump({'spots': self.spots, 'plans': self.plans}, f, separators=(',', ':'))
            os.replace(tmp, self.file)
        except OSError:
            pass

    # ---- what the bots ask --------------------------------------------------------------------------------------------
    def known(self, at, p):
        """Can the Oracle at `at` be shot from p? None when nothing is known of the places around p."""
        cells = self.spot(at)['cells']
        x, y = p[0] / GRID, p[1] / GRID
        w = c = 0.0
        for i in {math.floor(x), math.ceil(x)}:
            for j in {math.floor(y), math.ceil(y)}:
                for z in (round(p[2]), round(p[2]) - 1, round(p[2]) + 1):
                    v = cells.get(f'{GRID * i},{GRID * j},{z}')
                    if v is not None:
                        k = max(0.05, 1.5 - math.hypot(x - i, y - j))
                        w, c = (w + k, c) if v[0] >= v[1] else (w, c + k)
                        break
        return None if w + c == 0 else c > w

    def sees(self, cell, at):
        v = self.spot(at)['cells'].get(cell)
        return v is not None and v[1] > v[0]

    def stand(self, at, p, way=None, taken=()):
        """The nearest place to p from which the Oracle at `at` can be shot, or None. way(a, b): metres to walk."""
        near = sorted(((d2(p, q) + abs(p[2] - q[2]) + (4.0 if any(d2(q, t) < 1.2 for t in taken) else 0.0), q) for cell, q in self.floor
                       if NEAR_M <= math.dist(q, at) <= FAR_M and self.sees(cell, at)), key=lambda x: x[0])[:6 if way else 1]
        if not near:
            return None
        return min(near, key=lambda x: way(p, x[1]) + 0.01 * x[0])[1] if way else near[0][1]

    def teams(self, ats, n, size=2):
        """n bots in teams of `size`: [{'at': where it stands, 'own': the Oracles it watches (indices into ats), 'team': k}], or
        None while too little is known. The teams' places are the ones that have, together, the most Oracles in sight, every one of
        them seen by somebody; then each Oracle belongs to the team that is nearest and has fewest."""
        key = f"{n}/{size}: " + ' '.join(sorted(self.name(a) for a in ats))
        old = self.plans.get(key)
        if old and (0.0 <= self.now - old['t'] < 30.0 or (not self.stale and self.holds(old['team'], ats))):
            return old['team']
        if not self.told:
            return old['team'] if old else None              # (the game is still being asked)
        w = [round(2.0 * self.spot(a).get('w', 1.0)) / 2.0 for a in ats]
        can = []
        for cell, p in self.floor:
            s = {k: math.dist(p, a) for k, a in enumerate(ats) if self.sees(cell, a) and NEAR_M <= math.dist(p, a) <= FAR_M}
            if s and all(d2(p, a) > 4.0 for a in ats):
                # (somebody who takes a step to the side still has them in sight: only places with room around them)
                room = sum(1 for k in s if self.known(ats[k], (p[0] + 1.0, p[1], p[2])) and self.known(ats[k], (p[0] - 1.0, p[1], p[2]))
                           and self.known(ats[k], (p[0], p[1] + 1.0, p[2])) and self.known(ats[k], (p[0], p[1] - 1.0, p[2])))
                can.append((p, s, room))
        self.stale = False
        if not can or len({k for _, s, _ in can for k in s}) < len(ats):
            return old['team'] if old else None
        k = max(1, math.ceil(n / size))

        def worth(team):
            got = 0.0
            load = [0] * len(team)
            for o in range(len(ats)):
                see = sorted((t[1][o], i) for i, t in enumerate(team) if o in t[1])
                if not see:
                    continue
                got += 10.0 + w[o] * ((3.0 if len(see) > 1 else 0.0) - 0.08 * see[0][0])
                load[min(see, key=lambda x: (load[x[1]], x[0]))[1]] += 1
            apart = min((d2(a[0], b[0]) for x, a in enumerate(team) for b in team[:x]), default=20.0)
            return got + sum(0.4 * t[2] for t in team) - 1.5 * max(load) - (0.4 * (12.0 - apart) if apart < 12.0 else 0.0)

        can.sort(key=lambda c: -(10.0 * len(c[1]) + c[2]))
        few = can[:400]
        team = []
        for _ in range(k):
            team.append(max(few, key=lambda c: worth(team + [c])))
        for _ in range(4):                       # each in turn: is there a better place for it, now that the others are known?
            was = worth(team)
            for i in range(k):
                team[i] = max(few, key=lambda c: worth(team[:i] + [c] + team[i + 1:]))
            if worth(team) <= was + 1e-6:
                break
        own = [[] for _ in team]
        for o in sorted(range(len(ats)), key=lambda o: sum(1 for t in team if o in t[1])):
            see = [(len(own[i]), t[1][o], i) for i, t in enumerate(team) if o in t[1]]
            if see:
                own[min(see)[2]].append(o)
        out = []
        for m in range(n):
            t = m % k
            p, s, _ = team[t]
            if m >= k:                           # the second one of a team: a step away, with the same Oracles in sight
                here = [q['at'] for q in out]
                beside = [c for c in can if 1.8 <= d2(c[0], p) <= TEAM_M and all(d2(c[0], h) >= 1.8 for h in here)]
                if beside:
                    p = max(beside, key=lambda c: (sum(1 for o in own[t] if o in c[1]), c[2], len(c[1]), -d2(c[0], p)))[0]
            out.append({'at': list(p), 'own': sorted(own[t]), 'team': t})
        # (nobody changes places for a trifle)
        def of(plan):
            t = []
            for x in plan:
                if all(x['team'] != y[3] for y in t):
                    c = min(can, key=lambda c: d2(c[0], x['at']) + abs(c[0][2] - x['at'][2]))
                    t.append((c[0], c[1], c[2], x['team']))
            return [q[:3] for q in t]
        if old and self.holds(old['team'], ats) and worth(of(old['team'])) > worth(team) - 3.0:
            out = old['team']
        self.plans[key] = {'t': self.now, 'team': out}
        self.dirty = True
        return out

    def holds(self, plan, ats):
        """Is every Oracle still in sight from a place of its team (as far as is known)?"""
        return all(any(self.known(ats[o], q['at']) is not False for q in plan if q['team'] == t) for t, o in {(q['team'], o) for q in plan for o in q['own'] if o < len(ats)})
