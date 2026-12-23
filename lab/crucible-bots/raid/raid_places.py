# SPDX-License-Identifier: GPL-2.0-or-later
"""Where a raid's named things stand, for the bots' raid sense (bodylab/raid.py).
   raid_places.py TAGS_DIR EXPORT.json OUT.json [VOLUMES.json]
   TAGS_DIR: the tags bundletags.py copied out of YOUR game files (class 0x8080092E: an object row's host, its
   place at +0x510 as x, y, z, scale, its turn before that; class 0x80800937: a bundle's volumes, bundle_volumes.py). VOLUMES.json: the export's own list of
   volumes (<world>.volumes.json), for those whose tag is not in TAGS_DIR (the opening's plates). GAME DATA: the output stays
   on this machine (content/generated/bundles-export/<world>.places.json), never in a repository."""
import glob, json, os, re, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bundle_volumes import volumes

tags, export, out = sys.argv[1:4]
more = json.load(open(sys.argv[4], encoding='utf-8')) if len(sys.argv) > 4 else {}
known = {r['name'] for b in json.load(open(export, encoding='utf-8'))['bundles'] for r in b['rows'] if r['typeId'] == 4}
objects, boxes = {}, {}
for f in sorted(glob.glob(os.path.join(tags, '*.bin'))):
    d = open(f, 'rb').read()
    if struct.pack('<I', 0x80800937) in d[:0x80]:
        for v in volumes(f):
            if v['corners'] and v['hi'][0] > v['lo'][0]:
                boxes[v['name']] = [[round(x, 2) for x in v['lo']], [round(x, 2) for x in v['hi']]]
        continue
    if len(d) < 0x520 or struct.pack('<I', 0x8080092E) not in d:
        continue
    names = [m.decode() for m in re.findall(rb'[a-z_][A-Za-z0-9_.\[\]]{4,}', d) if m.decode() in known]
    if not names or 'candy' in names[0]:
        continue
    turn, (x, y, z, w) = struct.unpack_from('<4f', d, 0x500), struct.unpack_from('<4f', d, 0x510)
    if 0.05 < w < 20.0 and abs(sum(v * v for v in turn) - 1.0) < 0.01 and abs(x) + abs(y) + abs(z) > 1 and max(abs(x), abs(y), abs(z)) < 1e5:
        objects[names[0]] = [round(x, 2), round(y, 2), round(z, 2)]
for name, v in more.items():
    boxes.setdefault(name, [[round(x, 2) for x in v['min']], [round(x, 2) for x in v['max']]])
json.dump({'objects': objects, 'volumes': boxes}, open(out, 'w', encoding='utf-8'), indent=1, sort_keys=True)
print(len(objects), 'objects,', len(boxes), 'volumes ->', out)
