# SPDX-License-Identifier: GPL-2.0-or-later
"""Read a subclass's talent grid from your own 56578 packages and derive what a character needs to have
its abilities: the default active nodes, the five ability rows with their option hashes, and the perk
indices. Served characters with these left empty have no sprint, grenade or melee (issue #134).

    d1-talent-grid.py GRID [--json] [--active I,J,...]   e.g. 132 (Striker); 130-135 and 888-890 are the subclasses
    d1-talent-grid.py GRID --sets                         each node's exclusive set and roll byte
    d1-talent-grid.py --export-nodes OUT                  every grid's option and multi-step nodes, as
                                                          ps4/fixtures/56578/items/talent-grid-nodes.tsv

The grid table is content tag 0x80A5E227: 24-byte rows after its header, the definition tag at row
+0x10. A definition holds its node count at +0x10 and, at +0x18, a self-relative offset to the nodes
(0x40 bytes each). A node's step data starts at node +0x20 + the u64 there; its exclusive set is the
u32 at node +0x38, where 0x811C9DC5 (the hash of nothing) means none. In the step data, a
0x808018E8 list carries ability entries of 16 bytes {u32 option hash, u32 whose low byte is the row
the option applies to, u32 with the slot's ability row in its top byte, u32 slot} and a 0x80804628
list the perk indices (u16; 256 is none).

A node's content step count is at +0x18 and its steps are 0x90 bytes each, 0x10 past the start above.
+0x28 is a self-relative pointer (0: none) to one signed byte: which of the element's 8 bytes at +0x7E
rolls this node (-1: none; nodes may share one). One step with N > 1 options at step +0: an option
node, option = byte % N, state byte exactly 1 (a higher one walks past the steps). More than one step
and a +0x28 pointer: a multi-step node, state byte = step + 1.

Content entries are extracted with `d1-oracle oodle entry` into STAGING/content-cache (never the
repository): set D1_ORACLE, D1_PKGDIR, D1_BUILDS and D1_BUILD as for the oracle.
"""
import argparse
import hashlib
import json
import os
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import d1paths  # noqa: E402

GRID_TABLE = 0x80A5E227
REQUIREMENT_TABLE = 0x80A5E242  # what a node step costs; the responder reads it from the same cache
NO_SET = 0x811C9DC5
ABILITY_LIST, PERK_LIST = 0x808018E8, 0x80804628
NODE_SIZE = 0x40
SLOTS = 5
# 56578: the defaults for 0x80805513 repeat 0x8080196C five times with byte 0 set
# to 0xFF. The client skips that row in all five option lookups (0x288BA4..0x288C59).
# Row zero is a real ability (Stormtrance).
NO_ABILITY = 0xFF


def entry(tag):
    cache = d1paths.staging() / 'content-cache'
    cache.mkdir(parents=True, exist_ok=True)
    out = cache / f'{tag:08x}.bin'
    if not out.exists():
        oracle = os.environ.get('D1_ORACLE') or str(d1paths.workspace() / 'd1-server' / 'target' / 'release' / 'd1-oracle.exe')
        r = subprocess.run([oracle, 'oodle', 'entry', '--tag', f'{tag:#010x}', '-o', str(out)], capture_output=True, text=True)
        if r.returncode or not out.exists():
            sys.exit(f'd1-oracle could not extract {tag:#010x}: {r.stdout[-300:]} {r.stderr[-300:]}')
    return out.read_bytes()


def u32(b, o):
    return struct.unpack_from('<I', b, o)[0]


def u64(b, o):
    return struct.unpack_from('<Q', b, o)[0]


def cache_requirements():
    """Keep the requirement table beside the grids. Best effort: a read-only cache must still give grids."""
    try:
        entry(REQUIREMENT_TABLE)
    except (SystemExit, OSError) as e:
        print(f'perk costs not cached: {e}', file=sys.stderr)


def definition_tag(grid):
    table = entry(GRID_TABLE)
    cache_requirements()
    rows = 8 + 0x18 + u64(table, 0x10)
    count = u64(table, 8)
    if not 0 <= grid < count:
        sys.exit(f'grid {grid} is outside the table ({count} rows)')
    return u32(table, rows + 0x18 * grid + 0x10)


def lists_in(blob, start, end):
    """Typed lists {u64 count, u32 tag, ...} in a node's step data: (tag, first element offset, count)."""
    found, o = [], start
    while o + 12 <= end:
        count, tag = u64(blob, o), u32(blob, o + 8)
        if tag >> 16 == 0x8080 and 0 < count < 64:
            found.append((tag, o + 16, count))
        o += 4
    return found


def node_roll(d, n):
    """(kind, roll byte index or -1, choices) of the node at `n`, or None for a node nothing rolls."""
    count, pointer = u64(d, n + 0x18), u64(d, n + 0x28)
    byte = struct.unpack_from('<b', d, n + 0x28 + pointer)[0] if pointer else -1
    if count == 1:
        options = u32(d, n + 0x20 + u64(d, n + 0x20) + 0x10)
        return ('option', byte, options) if options > 1 else None
    return ('multi', byte, count) if pointer else None


def export_nodes(out):
    """Write the roll table of every grid in the committed grid index."""
    items = Path(__file__).resolve().parents[2] / 'ps4' / 'fixtures' / '56578' / 'items'
    rows, digest = [], hashlib.sha256()
    for line in (items / 'talent-grid-index.tsv').read_text(encoding='utf-8').splitlines():
        if not line[:1].isdigit():
            continue
        index, grid_hash = (int(x) for x in line.split())
        _, d, nodes = read_grid(index)
        digest.update(d)
        rolled = [(n['index'], n['roll'][1], n['roll'][0]) for n in nodes if n['roll']]
        rows += [f'{grid_hash}\t{i}\t{byte}\t{kind}' for i, byte, kind in rolled] or [f'{grid_hash}\t-\t-\t-']
    head = ['# GENERATED by tools/ps4_setup/d1-talent-grid.py --export-nodes; build 56578.17.04.12.1251.evil',
            f'# source {GRID_TABLE:#010x} sha256 {hashlib.sha256(entry(GRID_TABLE)).hexdigest()}',
            f'# definitions in index order, concatenated: sha256 {digest.hexdigest()}',
            'grid\tnode\tbyte\tkind']
    Path(out).write_text('\n'.join(head + rows) + '\n', encoding='utf-8', newline='\n')
    return len(rows)


def read_grid(grid):
    tag = definition_tag(grid)
    d = entry(tag)
    count = u64(d, 0x10)
    first = 0x18 + u64(d, 0x18) + 0x10
    nodes = []
    for i in range(count):
        n = first + NODE_SIZE * i
        nodes.append({'index': i, 'steps': n + 0x20 + u64(d, n + 0x20), 'set': u32(d, n + 0x38), 'roll': node_roll(d, n)})
    starts = sorted(n['steps'] for n in nodes)
    for n in nodes:
        n['end'] = next((s for s in starts if s > n['steps']), len(d))
    return tag, d, nodes


def default_active(nodes):
    """The first node of each exclusive set, and every node outside a set."""
    seen, active = set(), []
    for n in nodes:
        if n['set'] == NO_SET or n['set'] not in seen:
            active.append(n['index'])
            seen.add(n['set'])
    return active


def parse_active(text):
    """Parse comma-separated active node indices from `--active`. Rejects empty or non-integer tokens."""
    if text is None or not text.strip():
        raise ValueError('--active requires at least one node index')
    indices = []
    for raw in text.split(','):
        tok = raw.strip()
        if not tok:
            raise ValueError(f'empty entry in --active: {text!r}')
        try:
            indices.append(int(tok))
        except ValueError as exc:
            raise ValueError(f'invalid --active node index: {tok!r}') from exc
    return indices


def abilities(grid, active=None):
    """The rows, options and perks of the ACTIVE nodes: the grid's defaults unless `active` names
    them (a subclass whose player picked other nodes)."""
    tag, d, nodes = read_grid(grid)
    if active is None:
        active = default_active(nodes)
    else:
        checked = []
        for i in active:
            if not (0 <= i < len(nodes)):
                raise ValueError(f'active node index {i} out of range for grid {grid} (0..{len(nodes) - 1})')
            checked.append(i)
        active = checked
    rows, options, perks = {}, [], []
    for i in active:
        n = nodes[i]
        for ltag, at, count in lists_in(d, n['steps'], n['end']):
            if ltag == ABILITY_LIST:
                for k in range(count):
                    e = at + 16 * k
                    option, target, row, slot = u32(d, e), d[e + 4], d[e + 0xB], u32(d, e + 0xC)
                    if row != NO_ABILITY and slot < SLOTS:
                        rows.setdefault(slot, row)
                    if option != NO_SET and target != NO_ABILITY:
                        options.append((option, target))   # an option names the row it applies to
            elif ltag == PERK_LIST:
                perks += [p for p in struct.unpack_from(f'<{count}H', d, at) if p != 256]
    slots = []
    for s in range(SLOTS):
        row = rows.get(s, NO_ABILITY)
        slots.append({'slot': s, 'row': row, 'options': [f'{o:#010x}' for o, r in options if r == row]})
    return {'grid': grid, 'definition': f'{tag:#010x}', 'nodes': len(nodes), 'active_nodes': active,
            'slots': slots, 'perks': perks}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('grid', type=int, nargs='?')
    ap.add_argument('--export-nodes', metavar='OUT', help='write the roll table of every grid')
    ap.add_argument('--json', action='store_true')
    ap.add_argument('--active', help='comma-separated active node indices (default: the grid defaults)')
    ap.add_argument('--sets', action='store_true', help='print the exclusive set of each node (JSON)')
    a = ap.parse_args()
    if a.export_nodes:
        print(f'{export_nodes(a.export_nodes)} rows')
        return 0
    if a.grid is None:
        ap.error('GRID is required')
    if a.sets:
        _, _, nodes = read_grid(a.grid)
        print(json.dumps({'grid': a.grid, 'sets': [n['set'] for n in nodes], 'no_set': NO_SET,
                          'rolls': {str(n['index']): n['roll'] for n in nodes if n['roll']}}))
        return 0
    if a.active is not None:
        try:
            active = parse_active(a.active)
        except ValueError as e:
            ap.error(str(e))
    else:
        active = None
    try:
        r = abilities(a.grid, active)
    except ValueError as e:
        ap.error(str(e))
    if a.json:
        print(json.dumps(r, indent=1))
        return 0
    print(f"grid {r['grid']} ({r['definition']}): {r['nodes']} nodes, active {r['active_nodes']}")
    for s in r['slots']:
        print(f"  slot {s['slot']}: row {s['row']:3}  {len(s['options'])} options  {' '.join(s['options'][:6])}{' ...' if len(s['options']) > 6 else ''}")
    print(f"  perks: {r['perks']}")
    return 0


if __name__ == '__main__':
    sys.exit(main())
