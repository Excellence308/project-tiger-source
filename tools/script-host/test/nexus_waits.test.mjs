// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import assert from "node:assert/strict";
import { fileURLToPath } from "node:url";
import { test } from "node:test";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { finalSquads } from "../tools/strike-gen/carry.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const world = "venus_portal_1";
const folder = fileURLToPath(new URL("../../../ps4/scripts/56578/venus_portal_1/", import.meta.url));
const skip = !findBullshcript() ? "built compiler unavailable" : !bundlesPathFor(world) ? "world content export unavailable" : false;
async function run(phaseIndex) {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesPathFor(world));
  const { scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, folder), bundles);
  const session = await ActivitySession.create({ activity: world, phaseIndex, bs, scripts, bundles, emit: () => {}, incidents: IncidentTable.load() });
  assert.deepEqual(session.loaded().compile_errors, []);
  const phases = [];
  const deliver = msg => {
    for (const event of session.handle(msg)) if (event.type === "phase") phases.push(event.name);
  };
  deliver({ type: "start" });
  deliver({ type: "player_spawned", key: "0" });
  let now = 0;
  const advance = seconds => {
    const until = now + seconds * session.tickHz;
    while (now < until) deliver({ type: "tick", now: ++now });
  };
  function report(name, type, count, sibling = name) {
    const bundle = bundles.bundles.find(b => b.rows.some(r => r.name === sibling) && b.rows.some(r => r.name === name));
    assert.ok(bundle, name);
    const row = bundle.rows.find(r => r.name === name);
    deliver({ type, bundle: bundle.bundle, type_index: row.typeIndex, count });
  }
  return { advance, deliver, phases, report };
}

test("Nexus: a monitor that never reports holds the walk for 180 s, not for ever", { skip }, async () => {
  const { advance, phases } = await run(1);
  advance(150);
  assert.equal(phases.at(-1), "engineering_trans_phase");
  advance(50);
  assert.equal(phases.at(-1), "dig_site_phase");
});

test("Nexus: early entry and exit count, but not across a wipe", { skip }, async () => {
  const { advance, deliver, phases, report } = await run(1);
  const visit = n => report("engineering_trans_phase.pm_bubble_dig_site", "player_monitor", n);
  visit(1); visit(0); deliver({ type: "hard_wipe" });
  advance(100);
  assert.equal(phases.at(-1), "engineering_trans_phase");
  // A short visit between ticks is not current occupancy at the next poll.
  visit(1); visit(0);
  advance(20);
  assert.equal(phases.at(-1), "dig_site_phase");
});

test("Nexus: ruins carries unseen waves only after reports flow; never credits an unseen boss", { skip }, async () => {
  const { advance, phases, report } = await run(3);
  advance(25);
  report("ruins_phase.trigger_volume_ruins._player_trigger", "trigger");
  advance(200);
  const count = (s, n) => report("ruins_phase." + s, "squad_alive", n);
  count("sq_strike01_4", 1);
  advance(2); count("sq_strike01_4", 0);
  // The remaining wave squads are deliberately never reported. Their placements must carry.
  advance(450);
  assert.equal(phases.at(-1), "ruins_phase");
  count("sq_boss", 0); advance(60);
  assert.equal(phases.at(-1), "ruins_phase");
  count("sq_boss", 1); advance(70);
  assert.equal(phases.at(-1), "ruins_phase");
  count("sq_boss", 0); advance(25);
  assert.ok(phases.includes("end_phase"), phases.join(", "));
});

test("Nexus: engineering carries a missing objective squad, not a reported standing squad", { skip }, async () => {
  const { advance, phases, report } = await run(0);
  advance(95);
  report("engineering_phase.engineering_bubble_objective._player_trigger", "trigger");
  advance(50);
  const count = n => report("engineering_phase.sq_objective01", "squad_alive", n);
  count(1); advance(180);
  assert.equal(phases.at(-1), "engineering_phase");
  count(0); advance(30);
  assert.equal(phases.at(-1), "engineering_trans_phase");
});

test("Nexus: the dig site is not the final fight; unreported squads cannot strand the door", { skip }, async () => {
  const { advance, phases, report } = await run(2);
  advance(25);
  report("dig_site_phase.trigger_volume_dig_site._player_trigger", "trigger");
  const count = n => report("sq_strike01", "squad_alive", n, "strike_door_device");
  count(1); advance(5); count(0);
  // No further squad reports. The last four can carry just like the earlier waves.
  advance(750);
  assert.equal(phases.at(-1), "ruins_phase");
});

test("a later phase-owned last fight does not mark a preceding encounter as terminal", () => {
  const encounters = new Map([["room", { body: "def cleared():\n    return squads_dead([mid], [])", arrays: new Map() }]]);
  const room = { body: "sleep_until(room.cleared())" };
  assert.deepEqual(finalSquads([room], encounters).get("room"), new Set(["mid"]));
  assert.equal(finalSquads([room, { body: "sleep_until(squad_gone(final_boss))" }], encounters).size, 0);
});
