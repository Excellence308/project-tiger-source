#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright 2026 D1 Reimagined contributors
"""Names the samples of a D1_PROF=2 run (prof.txt in the user folder).

    python prof_report.py prof.txt d1native.exe [--last N] [--lines] [--in FUNCTION]

By default the share of each function, with the code inlined into it counted where it was written.
--lines: by source line; --in: only samples inside that function (also when it is inlined);
--last: only the last N windows of 10 s. Needs addr2line (MinGW-w64) on PATH."""
import argparse
import collections
import os
import subprocess


def windows(path):
    out = []
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            if line.startswith("#"):
                out.append([])
            elif out:
                n, rest = line.split(" ", 1)
                at, caller = rest.rsplit(None, 1)  # a module name can hold spaces
                out[-1].append((int(n), at, caller))
    return out


def names(exe, addrs):
    """address -> [(function, file:line), ...], innermost first"""
    got = {}
    addrs = sorted(addrs)
    if not addrs:
        return got
    text = subprocess.run(["addr2line", "-a", "-f", "-i", "-e", exe], input="\n".join(addrs), capture_output=True, text=True, check=True).stdout
    cur, rows = None, []
    for line in text.splitlines():
        if line.startswith("0x"):
            cur = got.setdefault(hex(int(line, 16)), [])
            rows = []
        else:
            rows.append(line)
            if len(rows) == 2:
                where = rows[1].split(" (")[0]
                cur.append((rows[0], os.path.basename(where.replace("\\", "/"))))
                rows = []
    return got


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("samples")
    p.add_argument("exe")
    p.add_argument("--last", type=int, default=0)
    p.add_argument("--lines", action="store_true")
    p.add_argument("--in", dest="inside", default="")
    p.add_argument("--top", type=int, default=40)
    a = p.parse_args()
    rows = [r for w in windows(a.samples)[-a.last:] for r in w]
    known = names(a.exe, {x[4:] for _, at, c in rows for x in (at, c) if x.startswith("exe:")})

    def chain(x):
        return known.get(hex(int(x[4:], 16)), []) if x.startswith("exe:") else []

    total, share = 0, collections.Counter()
    for n, at, caller in rows:
        total += n
        c = chain(at)
        if a.inside and a.inside not in [f for f, _ in c + chain(caller)]:
            continue
        if c:
            key = c[0][1] + "  " + c[0][0] if a.lines else c[0][0]
        else:
            by = chain(caller)
            key = at.split("+")[0] + "  called from " + ((by[0][1] + "  " if a.lines else "") + by[0][0] if by else "?")
        share[key] += n
    print(f"{total} samples")
    for key, n in share.most_common(a.top):
        print(f"{100 * n / total:5.1f}%  {key}")


if __name__ == "__main__":
    main()
