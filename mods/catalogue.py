#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""The catalogue of mods, from every mod.json: mods/catalogue.json (which the website's /mods is built from) and docs/MODS.md.

    python3 mods/catalogue.py          after adding or changing a mod (tests/test_mods_catalogue.py fails when you forget)
"""
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
GROUPS = json.loads((HERE / "schema/mod.schema.json").read_text(encoding="utf-8"))["properties"]["group"]["enum"]
KEYS = {"left_alt": "Left Alt", "delete": "Delete", "enter": "Enter"}


def value(s):
    v = s["default"]
    if s["type"] == "key":
        return KEYS.get(v, v.upper())
    return ("on" if v else "off") if s["type"] == "bool" else str(v)


def catalogue():
    mods = []
    for path in HERE.glob("*/mod.json"):
        m = json.loads(path.read_text(encoding="utf-8"))
        mods.append({
            "id": m["id"], "name": m["name"], "sentence": m["description"], "group": m["group"], "author": m["author"],
            "runs": "On Our servers and This PC" if "our" in m["servers"] else "This PC only",
            "native": True, "emulator": False,
            "settings": [{"label": s["label"], "default": value(s), "key": s["type"] == "key"} for s in m.get("settings", [])],
            "note": " ".join(filter(None, [m.get("note"), "New, not tried in the game yet." if m.get("untried") else ""])),
        })
    return sorted(mods, key=lambda m: (GROUPS.index(m["group"]), m["name"]))


def as_json(mods):
    return json.dumps({"groups": GROUPS, "mods": mods}, indent=1, ensure_ascii=False) + "\n"


def as_markdown(mods):
    out = ["<!-- Made by mods/catalogue.py from every mods/*/mod.json. Change those, not this. -->", "# Mods you can switch on", "",
           f"{len(mods)} mods come with the game. Each is **off until you switch it on**: press **F10** in the game, open **Mods**, click its switch.",
           "Its keys and settings are below the switch, and a change applies at once.", "",
           "- They work the same on Windows, Linux and Mac, in the native version of the game. The emulator has no mods yet.",
           "- Every mod runs on This PC. On Our servers, where everybody plays together, only those run that give nobody an advantage.",
           "- How each works, and how to write one: [mods/README.md](../mods/README.md).", ""]
    for group in GROUPS:
        out += [f"## {group}", "", "| Mod | What it does | Keys | Where |", "|---|---|---|---|"]
        for m in (m for m in mods if m["group"] == group):
            keys = ", ".join(f"{s['default']} ({s['label'][0].lower() + s['label'][1:]})" for s in m["settings"] if s["key"])
            out.append(f"| **{m['name']}** | {m['sentence']}{' ' + m['note'] if m['note'] else ''} | {keys} | {m['runs']} |")
        out.append("")
    return "\n".join(out)


FILES = {HERE / "catalogue.json": as_json, HERE.parent / "docs/MODS.md": as_markdown}

if __name__ == "__main__":
    mods = catalogue()
    for path, made in FILES.items():
        path.write_text(made(mods), encoding="utf-8", newline="\n")
    print(f"{len(mods)} mods")
