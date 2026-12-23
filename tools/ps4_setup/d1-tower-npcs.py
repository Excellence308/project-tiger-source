#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build a Tower record list that places the characters of all three Tower areas (56578).

DIAGNOSTIC STAND-IN, not the original servers' values.

The hand list `mission/sensor-clients-city_tower_default1-squads.txt` gives a member count to the 15
squads of Tower North only (record group 0x8d3f1166), so the Gunsmith, Cryptarch, Postmaster,
Vanguard and the other vendors and civilians (each a squad the server has to place) never appear.
The generated world table `worlds/bundles.tsv` lists the records of the other two areas: bundle
0x80c7a31a (group 0x8cc31436, plaza and underwatch, 18 squads) and bundle 0x80c7a2ee (group
0x19d43443, hangar, 16 squads). This tool appends those records to the hand list and gives every
new squad the record tail the Tower North squads have: one member wanted in the first two variants,
generation 2, no encounter. Which variant of a vendor stands where is a guess. The values should come
from a live Tower capture; until then this is the stand-in.

--world-table OUT also writes a copy of `mission/world-table-tower.txt` whose Tower rows name the new
list (the list's file name, so keep both files in one folder) and start on the plaza, the start slice
set `worlds/activities.tsv` has for the Tower. (The hand tables start in Tower North, the only area
their own list has characters for.) --orbit-table OUT does the same for the orbit sessions'
`mission/world-table-cine-live.txt`. Serve them with D1_AH_SENSOR_AUTHORITY=3,1,0.

Ported from New-TowerNpcList.ps1 by xpbeats00-sudo (Platinum Banner), used with the owner's approval;
the list is the same.

  d1-tower-npcs.py --out LIST [--world-table OUT] [--orbit-table OUT] [--fixtures DIR] [--bundles 0x80c7a31a,0x80c7a2ee]
"""
import argparse
import os
import re
import sys
from pathlib import Path

HAND = 'mission/sensor-clients-city_tower_default1-squads.txt'
TABLE = 'worlds/bundles.tsv'
WORLD_TABLE = 'mission/world-table-tower.txt'
ORBIT_TABLE = 'mission/world-table-cine-live.txt'
ACTIVITIES = 'worlds/activities.tsv'
TOWER = 'city_tower_default1'
DEFAULT_BUNDLES = ('0x80c7a31a', '0x80c7a2ee')
NORTH_GROUP = '0x8d3f1166'
HEX = r'0x[0-9a-fA-F]+'
RECORD = re.compile(rf'^({HEX}) ({HEX}) (\d+) ', re.I)
TAIL = re.compile(rf'^{NORTH_GROUP} 0x1 \d+ 1 1 ({HEX} [0-9a-f]+)$', re.I)


def read_lines(path):
    lines = Path(path).read_text(encoding='utf-8').replace('\r\n', '\n').split('\n')
    if lines and lines[-1] == '':
        lines.pop()
    return lines


def build(hand_lines, table_lines, bundles=DEFAULT_BUNDLES):
    """Return (lines, records added, squads added, source name for errors is the caller's)."""
    wanted = {b.lower() for b in bundles}
    lines = []
    have = set()
    tail = None
    for l in hand_lines:
        lines.append(l)
        m = RECORD.match(l)
        if m:
            have.add(f'{m.group(1).lower()} {int(m.group(2), 16)} {m.group(3)}')
            if tail is None:
                t = TAIL.match(l)
                if t:
                    tail = t.group(1)
    if tail is None:
        raise ValueError("No Tower North squad record was found in the hand list (the list changed?)")
    added = squads = 0
    for row in table_lines:
        f = row.split('\t')
        if len(f) < 4 or f[0].lower() not in wanted:
            continue
        group = f[1].lower()
        lines.append(f'# Platinum Banner: bundle {f[0]} (group {group}, bubble {f[2]}) from worlds/bundles.tsv; '
                     "squads given upstream's Tower North record (DIAGNOSTIC STAND-IN, not the original servers' values)")
        for rec in (r for r in f[3].split(' ') if r):
            p = rec.split(':')
            if len(p) != 3 or len(p[2]) != 2:
                raise ValueError(f"Unexpected record '{rec}' in the world table")
            key = f'{group} {p[0]} {p[1]}'
            if key in have:
                continue
            have.add(key)
            line = f'{group} 0x{int(p[0]):x} {p[1]} {p[2][0]} {p[2][1]}'
            if int(p[0]) == 1:
                line += f' {tail}'
                squads += 1
            lines.append(line)
            added += 1
    return lines, added, squads


def tower_start(activity_lines):
    """The Tower's start slice set in the generated activity table."""
    head = next(l for l in activity_lines if l.startswith('index\t')).split('\t')
    rows = [dict(zip(head, l.split('\t'))) for l in activity_lines]
    starts = {r['start_region'] for r in rows if r.get('world') == TOWER}
    if len(starts) != 1 or not min(starts).isdigit():
        raise ValueError(f'No single start for {TOWER} in {ACTIVITIES}: {sorted(starts)}')
    return min(starts)


def retarget_world_table(text, new_name, start):
    """Point the table's two Tower rows (list, start slice set) at the new list and start."""
    row = re.compile(rf'^(\d+\s+{TOWER}\s+{HEX}\s+){re.escape(Path(HAND).name)}([ \t]+)\d+[ \t]*$', re.M)
    text, n = row.subn(lambda m: f'{m.group(1)}{new_name}{m.group(2)}{start}', text)
    if n != 2:
        raise ValueError(f'Expected two Tower rows in the world table, found {n} (the table changed?)')
    return text


def write_text(path, text):
    """In one step: a session that starts meanwhile reads the old file or the new one."""
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    new = path.with_name(path.name + '.new')
    new.write_text(text, encoding='utf-8', newline='')
    os.replace(new, path)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--out', required=True, help='the extended Tower list to write')
    ap.add_argument('--world-table', metavar='OUT', help='also write world-table-tower.txt naming the new list')
    ap.add_argument('--orbit-table', metavar='OUT', help='also write world-table-cine-live.txt naming the new list')
    ap.add_argument('--fixtures', default=str(Path(__file__).resolve().parents[2] / 'ps4/fixtures/56578'))
    ap.add_argument('--bundles', default=','.join(DEFAULT_BUNDLES), help='bundle tags to append, comma separated')
    a = ap.parse_args(argv)
    fx = Path(a.fixtures)
    hand = read_lines(fx / HAND)
    bundles = [b for b in a.bundles.split(',') if b and b != 'none']
    lines, added, squads = build(hand, read_lines(fx / TABLE), bundles)
    write_text(a.out, ''.join(l + '\n' for l in lines))
    n = sum(1 for l in hand if not l.startswith('#'))
    print(f'Tower list: {added} records added ({squads} squads) to the hand list of {n}; written to {a.out}')
    for source, out in ((WORLD_TABLE, a.world_table), (ORBIT_TABLE, a.orbit_table)):
        if not out:
            continue
        start = tower_start(read_lines(fx / ACTIVITIES))
        text = retarget_world_table((fx / source).read_text(encoding='utf-8'), Path(a.out).name, start)
        write_text(out, text)
        print(f'World table: Tower rows name {Path(a.out).name} and start at {start}; written to {out}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
