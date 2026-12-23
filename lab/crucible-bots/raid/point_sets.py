# SPDX-License-Identifier: GPL-2.0-or-later
"""The point sets of a bundle ("ps_...": the ways a patrol walks), read from YOUR game files. For the Gorgons.
   point_sets.py TAG_DIR OUT_JSON WRAPPED_TAG [...]      (WRAPPED_TAG: the 80800962 entry of classes.json, bundletags.py)
   A set: its row's name hash and index, a list of places (x, y, z, 1) and when each is reached (0..5, meaning not known).
   GAME DATA: OUT_JSON stays outside any repository."""
import json, os, struct, sys

tagdir, out, *tags = sys.argv[1:]
sets = {}
for t in tags:
    d = open(os.path.join(tagdir, t + '.bin'), 'rb').read()
    u = lambda o: struct.unpack_from('<I', d, o)[0]
    q = lambda o: struct.unpack_from('<q', d, o)[0]
    names = {}
    # the list of names: records {ptr, bundle, kind | row << 16, -1, 0}; the list of sets: class 0x808013aa
    for o in range(0, len(d) - 24, 8):
        if u(o + 12) & 0xFFFF == 45 and u(o + 16) == 0xFFFFFFFF:
            s = o + q(o)
            if 0 < s < len(d):
                names[u(o + 12) >> 16] = d[s:d.index(b'\0', s)].decode('utf-8', 'replace')
    at = next(o for o in range(8, len(d) - 8, 4) if u(o) == 0x808013AA)
    n, base = q(at - 8), at + 8
    for e in range(n):
        o = base + 0x50 * e
        cnt, p = q(o + 0x10), o + 0x18 + q(o + 0x18)
        pts = [[round(v, 2) for v in struct.unpack_from('<3f', d, p + 0x10 + 16 * k)] for k in range(cnt)]
        sets[names.get(u(o + 4), f'row {u(o + 4)}')] = pts
json.dump(sets, open(out, 'w'))
for k, v in sorted(sets.items()):
    print(k, len(v), v[:2])
