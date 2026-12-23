# SPDX-License-Identifier: GPL-2.0-or-later
"""The game's own walking map (nav mesh) of a place, read from YOUR packages: all of it at once, also the parts you have not
been to yet (navscan.py finds only what is loaded).
   nav_from_packages.py ORACLE PKGDIR EBOOT TAG_CACHE D1_NAVMESH_PY OUT_JSON NAME_PART [NAME_PART ...]
   NAME_PART: part of a package's name (ps4_venus_destination). Writes {"tiles": [...]} like navmesh-<map>.json, first layer
   only. GAME DATA: OUT_JSON and TAG_CACHE stay outside any repository."""
import glob, importlib.util, json, os, re, struct, sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'script-runner', 'tools'))
from bundlexport import Oracle      # tags out of YOUR packages through d1-oracle: Oracle(EXE, PKGDIR, EBOOT, CACHE).tag(TAG)
exe, pkg, eboot, cache, dec, out, *parts = sys.argv[1:]
sys.path.insert(0, os.path.dirname(dec))
spec = importlib.util.spec_from_file_location('d1nav', dec)
nav = importlib.util.module_from_spec(spec); spec.loader.exec_module(nav)
best = {}
for p in glob.glob(os.path.join(pkg, 'ps4_*_????_?.pkg')):
    m = re.match(r'(ps4_.*)_([0-9a-f]{4})_(\d)\.pkg$', os.path.basename(p))
    if m and any(x in m.group(1) for x in parts):
        key, n = (m.group(1), m.group(2)), int(m.group(3))
        if key not in best or n > best[key][0]:
            best[key] = (n, p)
tags = []
for (name, pid), (n, p) in sorted(best.items()):
    with open(p, 'rb') as f:
        hdr = f.read(0x110)
        cnt, off = struct.unpack_from('<II', hdr, 0xB4)
        f.seek(off)
        table = f.read(cnt * 16)
    for i in range(cnt):
        ref, eb, _ = struct.unpack_from('<IIQ', table, i * 16)
        if (eb & 0xFF) == 16 and ref == nav.NAV_CLASS:
            tags.append(0x80800000 + int(pid, 16) * 0x2000 + i)
print(len(tags), 'nav tags', flush=True)
os.makedirs(cache, exist_ok=True)
orc = Oracle(exe, pkg, eboot, cache)
tiles = []
for t in tags:
    d = orc.tag(t)
    if not d:
        print('%08x not read' % t, flush=True)
        continue
    layers = nav.decode_tag(d)
    if not layers:
        print('%08x no layer' % t, flush=True)
        continue
    L = layers[0]
    v = L['verts']
    lo = [round(min(q[k] for q in v)) for k in range(3)]
    hi = [round(max(q[k] for q in v)) for k in range(3)]
    print('%08x polys %5d links %4d  x %5d..%5d  y %5d..%5d  z %5d..%5d' % (t, len(L['polys']), len(L.get('links') or ()), lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]), flush=True)
    tiles.append({'tag': '%08x' % t, 'layers': [{'origin': L['origin'], 'max': L['max'], 'verts': v, 'polys': L['polys'],
                  'links': [{'src': l['src'], 'dst': l['dst'], 'a': l['a'], 'b': l['b']} for l in (L.get('links') or [])]}]})
json.dump({'tiles': tiles}, open(out, 'w'))
print('wrote', out, os.path.getsize(out), flush=True)
