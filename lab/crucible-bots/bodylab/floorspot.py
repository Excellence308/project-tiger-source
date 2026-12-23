# SPDX-License-Identifier: GPL-2.0-or-later
"""Where the bots are put beside you: only where there is floor (at the Oracles' start one of the five was put beside
the ledge you stand on, fell 26 m and died before the brains had begun). The floor is the world's walking map
(navmesh-<world>.json, made from your own game files); without one the ring stands as it is."""
import json, math, os, time

HERE = os.path.dirname(os.path.abspath(__file__))
EDGE, APART, OFF_YOU, STEP = 0.7, 2.0, 1.5, 1.6      # m: floor all round a spot; between two; from you; floor above/below yours (ours)


class Floor:
    def __init__(self, world):
        with open(os.path.join(HERE, f'navmesh-{world}.json'), encoding='utf-8') as f:
            tiles = json.load(f)['tiles']
        self.polys = []
        for t in tiles:
            for layer in t.get('layers', [])[:1]:              # (the first layer: a Guardian's size)
                self.polys += [[layer['verts'][i][:3] for i in p] for p in layer['polys']]

    def near(self, me, reach=9.0):
        return [p for p in self.polys if min(v[0] for v in p) < me[0] + reach and max(v[0] for v in p) > me[0] - reach
                and min(v[1] for v in p) < me[1] + reach and max(v[1] for v in p) > me[1] - reach
                and min(v[2] for v in p) < me[2] + 4 and max(v[2] for v in p) > me[2] - 5]


def height(poly, x, y):
    """The polygon's height over (x, y); None beside it (polygons are convex; either winding)."""
    sign = 0
    for (ax, ay, _), (bx, by, _) in zip(poly, poly[1:] + poly[:1]):
        c = (bx - ax) * (y - ay) - (by - ay) * (x - ax)
        if abs(c) > 1e-6:
            if sign and (c > 0) != (sign > 0):
                return None
            sign = 1 if c > 0 else -1
    a, b, c = poly[0], poly[1], poly[2]
    ux, uy, uz, vx, vy, vz = b[0] - a[0], b[1] - a[1], b[2] - a[2], c[0] - a[0], c[1] - a[1], c[2] - a[2]
    nz = ux * vy - uy * vx
    if abs(nz) < 1e-9:
        return a[2]
    return a[2] - ((uy * vz - uz * vy) * (x - a[0]) + (uz * vx - ux * vz) * (y - a[1])) / nz


def coming(world, n, seconds=90):
    """Tells the raid's sidecar (raid/sidecar.mjs, withBots) that bots are on their way: until the brains speak, a
    bot's death must not be taken for the whole party's (the Oracles began again 14 seconds in, and hung)."""
    p = os.path.join(os.path.dirname(HERE), 'content', 'generated', 'bots-coming.json')
    with open(p + '.tmp', 'w', encoding='utf-8') as f:
        json.dump({'t': time.time(), 'until': time.time() + seconds, 'world': world, 'n': n}, f)
    os.replace(p + '.tmp', p)


def ring(me, n, world, r=3.5):
    """n places round `me`, each with floor under and around it. Raises OSError without a walking map."""
    polys = Floor(world).near(me)

    def floor(x, y):
        z = [h for h in (height(p, x, y) for p in polys) if h is not None and abs(h - me[2]) <= STEP]
        return min(z, key=lambda h: abs(h - me[2])) if z else None

    def good(x, y):
        z = floor(x, y)
        return z if z is not None and all(floor(x + dx, y + dy) is not None for dx, dy in ((EDGE, 0), (-EDGE, 0), (0, EDGE), (0, -EDGE))) else None
    if floor(me[0], me[1]) is None:
        raise OSError('the walking map has no floor under you')
    grid = [(me[0] + q * math.cos(math.radians(a)), me[1] + q * math.sin(math.radians(a)), q) for q in (3.5, 3.0, 2.5, 4.0, 2.0, 4.5, 5.0, 1.6, 6.0, 7.0) for a in range(0, 360, 15)]
    out = []
    for i in range(1, n + 1):
        a = 2 * math.pi * i / n
        want = (me[0] + r * math.cos(a), me[1] + r * math.sin(a), r)
        for apart in (APART, 1.0, 0.0):
            c = [(math.dist(q[:2], want[:2]), q) for q in [want] + grid if math.dist(q[:2], me[:2]) >= OFF_YOU and all(math.dist(q[:2], o[:2]) >= apart for o in out)]
            c = [(d, q, good(*q[:2])) for d, q in sorted(c)]
            c = [(d, q, z) for d, q, z in c if z is not None]
            if c:
                _, q, z = c[0]
                out.append([q[0], q[1], max(z, me[2] - STEP) + 0.3])
                break
        else:
            out.append([me[0], me[1], me[2] + 0.3])       # no floor beside you at all: where you stand
    return out
