#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
"""Lists every quest step and bounty of 56578 with what the server's own tables do for it.

    python3 tools/rewards_tables/quest_audit.py d1-manifest-base.json.gz d1-manifest-strings-en.json.gz [--all]

One TSV row an item: kind, content, name, objective text, who offers it, what ends it. `OPEN` = nothing counts an objective
or ends a step, `-` under offered = no vendor's sale or interaction and no start in starter_quest.rs hands it out. Without
--all only the rows with a gap. It reads the tables, not the game: a row that exists may still name the wrong thing.
"""
import csv
import gzip
import json
import pathlib
import re
import sys
from collections import defaultdict

PS4 = pathlib.Path(__file__).resolve().parents[2] / "ps4"
VENDOR = PS4 / "fixtures/56578/vendor"
RESPONDER = PS4 / "d1-server/crates/d1-responder"

CODE_ENDED = {
    0xA97C7CB0: (0, 3, 5), 0x10C9E3B4: (0, 3, 5), 0x787D6BB1: (0, 3, 5),  # A Titan, Hunter, Warlock Rises: fly to the Tower, wear what was given
    **{line: (5,) for line in (0xE8234878, 0xE13B35D2, 0x9ECF24A9, 0xD15F114E, 0xFC265F1F, 0x36C41BA0)},  # the six Paths: the full grid
    0x786AC5BA: (2, 5, 8),  # Channeling the Corruption: the SIVA Engines (siva.rs)
    0xE1DB58B6: (0,), 0x2D640E92: (0,),  # The Crux of Darkness (husk.rs), The Sleeper Stirs (sleeper.rs)
}


def rows(path):
    lines = [l for l in path.read_text(encoding="utf-8").splitlines() if l and not l.startswith("#")]
    return csv.DictReader(lines, delimiter="\t", quoting=csv.QUOTE_NONE)


def main(base, strings, everything=False):
    load = lambda p: json.load(gzip.open(p))
    base, names = load(base), load(strings)
    items, goals = base["DestinyInventoryItemDefinition"], names["DestinyObjectiveDefinition"]
    label = lambda h: names["DestinyInventoryItemDefinition"].get(str(h), {})
    index = {int(r["item_hash"], 0): int(r["content_index"]) for r in rows(PS4 / "fixtures/56578/items/item-content-index.tsv")}
    counted = defaultdict(list)
    for r in rows(RESPONDER / "data/social/objective-counts.tsv"):
        counted[int(r["objective"])].append(f"{r['event']}@{r['where'][:40]}")
    sold = defaultdict(set)
    for r in rows(VENDOR / "vendor-sales.tsv"):
        sold[int(r["content_index"])].add(int(r["vendor"]))
    offers, turnins, missions = defaultdict(set), defaultdict(set), {}
    for r in rows(VENDOR / "vendor-quests.tsv"):
        offers[int(r["questline_hash"], 16)].add(int(r["vendor"]))
    values = {int(r["questline_hash"], 16): int(r["value_index"]) for r in rows(VENDOR / "quest-lines.tsv")}
    for r in rows(VENDOR / "quest-turnins.tsv"):
        line, step = int(r["questline_hash"], 16), int(r["step"])
        # As starter_quest.rs `objective_step`: five lines skip a number, the objective the condition names says which step it is.
        if (at := re.match(r"v(\d+)=0", r["conditions"])) and line in values and str(line) in items:
            steps = [n for n, s in enumerate(items[str(line)]["setItemHashes"]) for _ in items[str(s)]["objectiveHashes"] or [0]]
            left = int(at[1]) - values[line] - 1
            step = steps[left] if 0 <= left < len(steps) else step
        turnins[line, step].add(int(r["vendor"]))
    for r in rows(VENDOR / "quest-missions.tsv"):
        missions[int(r["questline_hash"], 16), int(r["step"])] = r["name"]
    code = "".join((RESPONDER / "src/investment" / f).read_text(encoding="utf-8") for f in ("starter_quest.rs", "sleeper.rs"))
    code = code.split("#[cfg(test)]")[0].replace("_", "").lower()
    for name, value in re.findall(r"const (\w+): (?:u32|\(u32, \[u32; 3\]\)) = \(?(0x[0-9a-f]{8})", code):
        code = re.sub(rf"\b{name}(?:\.0)?, (?=\d)", value + ", ", code)
    by_code = {(int(a, 0), int(b)) for a, b in re.findall(r"\((0x[0-9a-f]{8}), (\d+)[,)]", code.replace("riseofiron.0", "0x18546b24"))}
    named = {int(n, 0) for n in re.findall(r"\b(?:0x[0-9a-f]{6,8}|\d{8,10})\b", code)}

    # Ended by code whose tables name no step: the first subclass quests, the sixth step of the six others, two first steps.
    by_code |= {(line, step) for line, steps in CODE_ENDED.items() for step in steps}

    out = csv.writer(sys.stdout, delimiter="\t", lineterminator="\n")
    out.writerow(["kind", "content", "name", "objectives", "offered", "ends"])
    totals = defaultdict(int)
    for item in sorted(items.values(), key=lambda i: index.get(i["itemHash"], 0)):
        h, kind = item["itemHash"], item.get("itemType")
        content = index.get(h)
        if kind not in (4, 12) or content is None or not item.get("objectiveHashes"):
            continue
        asked = [f"{goals.get(str(o), {}).get('displayDescription', '')}[{o}]: {'|'.join(counted[o]) or 'OPEN'}" for o in item["objectiveHashes"]]
        gap = any(a.endswith("OPEN") for a in asked)
        line, step, ends = item.get("questlineItemHash"), None, ""
        if line and str(line) in items and h in items[str(line)].get("setItemHashes", []):
            step = items[str(line)]["setItemHashes"].index(h)
            by = [f"vendor {v}" for v in sorted(turnins[line, step])] + [n for n in [missions.get((line, step))] if n]
            by += ["code"] * ((line, step) in by_code or line in named and label(h).get("itemDescription", "").startswith("Reach Level"))
            ends = "; ".join(by) or ("OPEN" if gap else "counted")
            gap = ends == "OPEN"
            start = [str(v) for v in sorted(offers[line])] + ["code"] * (line in named)
            what = f"{label(line).get('itemName', hex(line))} {step}: {label(h).get('itemName', '')}"
        else:
            start = [str(v) for v in sorted(sold[content])] + ["code"] * (8052 <= content <= 8067)  # the Court of Oryx (runes.rs)
            what = label(h).get("itemName", "")
        row = [("bounty", "quest")[kind == 12], content, what, "; ".join(asked) + f" // {label(h).get('itemDescription', '')}".replace("\n", " "), ",".join(start) or "-", ends]
        totals[row[0], "gap" if gap else "ok", "offered" if start else "not offered"] += 1
        if everything or gap or not start:
            out.writerow(row)
    print(dict(totals), file=sys.stderr)


if __name__ == "__main__":
    main(*[a for a in sys.argv[1:] if a != "--all"], everything="--all" in sys.argv)
