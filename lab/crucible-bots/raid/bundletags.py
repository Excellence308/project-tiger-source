# SPDX-License-Identifier: GPL-2.0-or-later
"""Copies the tags a bundle's wrappers name (all but the big ones) into a private folder, with a list by class.
   bundletags.py ORACLE PKGDIR EBOOT TAG_CACHE EXPORT_JSON OUT_DIR BUNDLE [BUNDLE ...]
   GAME DATA: OUT_DIR and TAG_CACHE stay outside any repository."""
import json, os, shutil, struct, sys

u32 = lambda d, o: struct.unpack_from('<I', d, o)[0]
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'script-runner', 'tools'))
from bundlexport import Oracle      # tags out of YOUR packages through d1-oracle: Oracle(EXE, PKGDIR, EBOOT, CACHE).tag(TAG)
exe, pkg, eboot, cache, exj, out = sys.argv[1:7]
ex = json.load(open(exj, encoding='utf-8'))
os.makedirs(out, exist_ok=True)
os.makedirs(cache, exist_ok=True)
orc = Oracle(exe, pkg, eboot, cache)
path = lambda t: os.path.join(cache, '%08x.bin' % t)
rd = orc.tag
doc = {}
for want in sys.argv[7:]:
    b = [x for x in ex['bundles'] if x['bundle'] == int(want, 16)][0]
    d = rd(b['tag'])
    refs = [u32(d, i) for i in range(0, len(d) - 3, 4)]
    refs = list(dict.fromkeys(v for v in refs if v >> 24 == 0x80 and v >> 16 != 0x8080 and v != b['tag']))
    cl, miss = {}, 0
    for t in refs:
        w = rd(t)
        if w is None:
            miss += 1
            continue
        if len(w) == 88:
            cl.setdefault('%08x' % u32(w, 0x20), []).append(['%08x' % t, '%08x' % u32(w, 0x0C)])
        else:
            cl.setdefault('direct', []).append(['%08x' % t, str(len(w))])
    doc[want] = {'tag': '%08x' % b['tag'], 'classes': cl, 'missing': miss}
    shutil.copy(path(b['tag']), out)
    print(want, '%08x' % b['tag'], 'refs', len(refs), 'missing', miss)
    for c, v in sorted(cl.items()):
        got = 0
        for w, t in v:
            if c != 'direct' and rd(int(t, 16)) and os.path.getsize(path(int(t, 16))) < 2000000:
                shutil.copy(path(int(t, 16)), out); got += 1
        print('  ', c, len(v), 'copied', got, v[:2], flush=True)
json.dump(doc, open(os.path.join(out, 'classes.json'), 'w'), indent=1)
