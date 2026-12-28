# SPDX-License-Identifier: GPL-2.0-or-later
"""The destinations of the Tower travel mod (mods/tower-travel/main.js) are activities of 56578 under their own names, and
the missions and raids are the ones the launcher offers. Of a strike it has the version of its own, no playlist's and no lower difficulty's."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def rows(path):
    head = None
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("#"):
            continue
        cells = line.split("\t")
        if head is None:
            head = cells
        else:
            yield dict(zip(head, cells))


def places():
    """{tab: [(index, name)]} as main.js has them."""
    text = (ROOT / "mods/tower-travel/main.js").read_text(encoding="utf-8")
    block = text[text.index("const PLACES = ["):text.index("\n];")]
    out = {}
    for part in re.split(r"\n    \['", block)[1:]:
        tab, _, rest = part.partition("'")
        out[tab] = [(int(i), a or b) for i, a, b in re.findall(r"\[(\d+), (?:'([^']+)'|\"([^\"]+)\")\]", rest)]
    return out


class Destinations(unittest.TestCase):
    def setUp(self):
        self.places = places()
        self.activities = {int(r["index"]): r for r in rows(ROOT / "ps4/fixtures/56578/worlds/activities.tsv")}

    def test_each_once(self):
        self.assertEqual(list(self.places), ["Patrol", "Story", "Strikes", "Raids"])
        every = [i for tab in self.places.values() for i, _ in tab]
        self.assertEqual(len(every), len(set(every)))

    def test_missions_and_raids_are_the_launchers(self):
        for tab, kind in (("Story", "story"), ("Raids", "raid")):
            offered = [(int(r["index"]), r["name"]) for r in rows(ROOT / "tools/launcher/activities.tsv") if r["kind"] == kind]
            self.assertTrue(offered)
            self.assertEqual(self.places[tab], offered)

    def test_every_strike_once_in_each_of_its_worlds(self):
        first, theirs = {}, {}
        for i, r in sorted(self.activities.items()):          # the lowest of a world's own versions; the others are harder ones
            if r["type"] == "ACTIVITY_TYPE_STRIKE" and r["world"] != "-" and not r["world"].endswith(("_com01", "_redux")):  # (reworks, shut: 300, 456)
                first.setdefault((r["name"], r["world"]), i)
        for index, name in self.places["Strikes"]:
            r, plain = self.activities[index], name.replace(" (later version)", "")
            self.assertEqual((r["name"], r["type"]), (plain, "ACTIVITY_TYPE_STRIKE"))
            theirs[(plain, r["world"])] = index
        self.assertEqual({k: v for k, v in first.items() if k[0] in {n for n, _ in theirs}}, theirs)
        self.assertEqual({n for n, _ in first}, {n for n, _ in theirs})  # no strike is missing

    def test_patrols_are_the_ones_with_a_world(self):
        loaded = {(i, r["name"]) for i, r in self.activities.items() if r["type"] == "ACTIVITY_TYPE_EXPLORE" and r["world"] != "-"}
        self.assertTrue(set(self.places["Patrol"]) <= loaded, set(self.places["Patrol"]) - loaded)
        self.assertEqual({n for _, n in self.places["Patrol"]}, {n for _, n in loaded})  # no patrol is missing

    def test_every_place_has_a_world(self):
        for tab, entries in self.places.items():
            for index, name in entries:
                self.assertIn(index, self.activities, name)
                self.assertNotEqual(self.activities[index]["world"], "-", f"{tab}: {name}")


if __name__ == "__main__":
    unittest.main()
