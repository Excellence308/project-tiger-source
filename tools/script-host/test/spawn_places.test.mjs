// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { describe, it } from "node:test";
import { bundlesPathFor } from "../src/session.mjs";
import { spawnPlaceRows, spawnPlaces } from "../src/spawn_places.mjs";

describe("spawn places", () => {
  const rows = spawnPlaceRows();
  it("gives a squad the place of its own wave", () => {
    const of = spawnPlaces((bundle, index) => `${bundle}:${index}`, 1);
    assert.equal(of.size, rows.length);
    const row = rows.find((r) => r.squadName === "quest_boss_wave02.boss_squad");
    assert.equal(row.placeName, "quest_boss_wave02_spawner.spawn_points");
    assert.deepEqual(of.get(`${row.bundle}:${row.squad}`), { bundle: row.bundle, typeId: 1, typeIndex: row.place });
  });

  const dir = bundlesPathFor("mission_paradox") && dirname(bundlesPathFor("mission_paradox"));
  it("names squads of the content, a place without members", { skip: !dir && "no content export (set D1_BUNDLES_DIR)" }, () => {
    const left = new Map(rows.map((r) => [`${r.bundle}:${r.squad}`, r]));
    for (const world of ["quest_peekaboo", "quest_radium", "quest_sightline", "quest_oxygen", "quest_lithium", "quest_hydrogen", "quest_apollo", "quest_nitrogen", "mars_portal_2_com01", "mission_deja", "mission_paradox", "mission_microwave"]) {
      for (const b of JSON.parse(readFileSync(join(dir, `${world}.json`), "utf8")).bundles) {
        for (const r of rows.filter((x) => x.bundle === b.bundle >>> 0)) {
          const at = (index) => b.rows.find((x) => x.typeId === 1 && x.typeIndex === index);
          assert.equal(at(r.squad)?.name, r.squadName);
          assert.equal(at(r.place)?.name, r.placeName);
          assert.equal(at(r.place).cells?.length ?? 0, 0, `${r.placeName} has no members`);
          left.delete(`${r.bundle}:${r.squad}`);
        }
      }
    }
    assert.deepEqual([...left.values()], []);
  });
});
