# SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""The catalogue of mods is the one its generator makes, and every mod keeps the rules of the house."""
import importlib.util
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("catalogue", ROOT / "mods/catalogue.py")
catalogue = importlib.util.module_from_spec(spec)
spec.loader.exec_module(catalogue)
# what could give one player an advantage (the runtime refuses most of these on Our servers by itself: k_play in mods/runtime/d1mod.c)
PLAYS = re.compile(r"mod\.(player\.(push|place|gravity|ammo|damage|sprintCooldown|sparrowWait)|input\.(hold|block)|camera\.(zoom|free|behind|panorama)|travel\.go)\b")


class Catalogue(unittest.TestCase):
    def setUp(self):
        self.mods = {p.parent.name: json.loads(p.read_text(encoding="utf-8")) for p in (ROOT / "mods").glob("*/mod.json")}

    def test_up_to_date(self):
        for path, made in catalogue.FILES.items():
            self.assertEqual(path.read_text(encoding="utf-8"), made(catalogue.catalogue()), f"run python3 mods/catalogue.py ({path.name})")

    def test_no_advantage_on_our_servers(self):
        for name, m in self.mods.items():
            script = (ROOT / "mods" / name / m["main"]).read_text(encoding="utf-8")
            if PLAYS.search(script):
                self.assertNotIn("our", m["servers"], name)
            self.assertIn("this-pc", m["servers"], name)

    def test_keys_are_each_mods_own(self):
        keys = [s["default"] for m in self.mods.values() for s in m.get("settings", []) if s["type"] == "key"]
        self.assertEqual(len(keys), len(set(keys)))

    def test_every_mod_has_its_check(self):
        for name in self.mods:
            self.assertTrue((ROOT / "mods" / name / "events.txt").is_file(), name)


if __name__ == "__main__":
    unittest.main()
