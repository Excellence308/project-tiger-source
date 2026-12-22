# SPDX-License-Identifier: GPL-2.0-or-later
"""navmerge.py <map key> - scan the loaded world's nav mesh again (navscan.py) and add the tiles that are new to
navmesh-<key>.json (a raid's later regions load their nav tags only when you get there, and the mesh
kept at the start covered the opening alone). A tile counts as known when its first layer has the same vertex and
polygon counts and the same extent (to 1 m): the scan also finds each tag twice (the game's copy and the emulator's
mirror). Started by the brain (nav_watch) when you are off the mesh; the brain reloads the file when this ends."""
import json, os, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
key = sys.argv[1] if len(sys.argv) > 1 else 'default'
mesh = os.path.join(HERE, 'navmesh-factory.json' if key == 'default' else f'navmesh-{key}.json')
live = os.path.join(HERE, 'navmesh-live.json')
LOG = os.path.join(HERE, 'navscan.txt')


def say(m):
    line = time.strftime('%H:%M:%S ') + 'navmerge: ' + m
    print(line, flush=True)
    try:
        open(LOG, 'a', encoding='utf-8').write(line + '\n')
    except OSError:
        pass


def sig(t):
    l_ = t['layers'][0]
    vs = l_['verts']
    if not vs:
        return None
    return (len(vs), len(l_['polys']), round(min(v[0] for v in vs)), round(max(v[0] for v in vs)),
            round(min(v[1] for v in vs)), round(max(v[1] for v in vs)), round(min(v[2] for v in vs)))


def dedupe(tiles):
    seen, out = set(), []
    for t in tiles:
        if not t.get('layers'):
            continue
        s = sig(t)
        if s is None or s in seen:
            continue
        seen.add(s)
        out.append(t)
    return out


before = os.path.getmtime(live) if os.path.exists(live) else 0.0
rc = subprocess.run([sys.executable, os.path.join(HERE, 'navscan.py')], timeout=900, capture_output=True, text=True).returncode
if rc != 0 or not os.path.exists(live) or os.path.getmtime(live) <= before:
    say(f'the scan did not finish ({rc}); the mesh is unchanged')
    sys.exit(1)
d = json.load(open(live))
new = dedupe(d if isinstance(d, list) else d.get('tiles', [d]))
old = dedupe(json.load(open(mesh))['tiles']) if os.path.exists(mesh) else []
have = {sig(t) for t in old}
add = [t for t in new if sig(t) not in have]
if add or len(old) != len(json.load(open(mesh))['tiles'] if os.path.exists(mesh) else []):
    tmp = mesh + '.tmp'
    json.dump({'tiles': old + add}, open(tmp, 'w'))
    os.replace(tmp, mesh)
say(f'{key}: {len(add)} new tile(s) ({len(new)} loaded now), {len(old) + len(add)} in the mesh')
