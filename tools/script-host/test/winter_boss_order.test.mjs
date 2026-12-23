// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import assert from "node:assert/strict";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const world = "venus_portal_2";
const folder = fileURLToPath(new URL("../../../ps4/scripts/56578/venus_portal_2/", import.meta.url));
const skip = !findBullshcript() ? "built compiler unavailable" : !bundlesPathFor(world) ? "world content export unavailable" : false;

// Operate the real encounter with only the named coffin trigger as input; no simulated kills or assist.
async function encounter(phaseIndex) {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesPathFor(world));
  const { scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, folder), bundles);
  const session = await ActivitySession.create({ activity: world, phaseIndex, bs, scripts, bundles, emit: () => {}, incidents: IncidentTable.load() });
  assert.deepEqual(session.loaded().compile_errors, []);
  const site = bundles.bundles.find(b => b.rows.some(r => r.name === "pt_summon_boss"));
  assert.ok(site);
  const trigger = site.rows.find(r => r.name === "pt_summon_boss");
  const names = new Map(site.rows.filter(r => r.typeId === session.types.Squad).map(r => [r.typeIndex, r.name]));
  const phases = [], placements = new Map();
  function send(msg) {
    for (const m of session.handle(msg)) {
      if (m.type === "phase") phases.push(m.name);
      if (m.type !== "rows") continue;
      for (const c of m.changes) {
        if (c.kind !== "squad" || c.item.bundle !== site.bundle || c.state.placedAt === undefined || c.state.placed === false) continue;
        const name = names.get(c.item.typeIndex);
        if (!placements.has(name)) placements.set(name, new Set());
        placements.get(name).add(c.state.placedAt + ":" + c.state.wave);
      }
    }
  }
  send({ type: "start" });
  send({ type: "player_spawned", key: "0" });
  let now = 0;
  const tick = seconds => { for (let i = 0; i < seconds * session.tickHz; i++) send({ type: "tick", now: ++now }); };
  const release = () => send({ type: "trigger", bundle: site.bundle, type_index: trigger.typeIndex });
  const squad = (name, type, rest) => send({ type, bundle: site.bundle, type_index: site.rows.find(r => r.name === name).typeIndex, ...rest });
  const stand = name => squad(name, "squad_alive", { count: 1 });
  const fall = name => { squad(name, "squad_tally", { tally: [1] }); squad(name, "squad_alive", { count: 0 }); };
  return { placements, phases, tick, release, stand, fall };
}

test("Winter's Run keeps the preceding Fallen encounter before the coffin", { skip }, async () => {
  const { placements, phases, tick } = await encounter(5);
  tick(60);
  assert.ok(placements.has("sq_fallen_init"), "the arena encounter has started");
  assert.equal(phases.at(-1), "phase_technogod_objective02");
  assert.ok(!placements.has("sq_boss"), "the arena opening does not release the Archon");
});

test("Winter's Run releases one Archon without waiting for the support squads to die", { skip }, async () => {
  const { placements, phases, tick, release } = await encounter(6);
  tick(20);
  assert.equal(phases.at(-1), "phase_technogod_boss");
  assert.ok(!placements.has("sq_boss"), "wait for the coffin trigger");
  release();
  tick(30);
  assert.ok(placements.has("sq_boss_servitor"), "first support group remains");
  assert.ok(!placements.has("sq_boss_tier2_servitor"), "the next group still waits for the first");
  assert.equal(placements.get("sq_boss")?.size, 1, "one Archon placed before any support deaths");
  assert.equal(phases.at(-1), "phase_technogod_boss");
});

test("Winter's Run ends when the Archon falls, with his support still standing", { skip }, async () => {
  const { placements, phases, tick, release, stand, fall } = await encounter(6);
  tick(20);
  release();
  tick(5);
  for (const s of ["sq_boss", "sq_boss_servitor", "sq_boss_shanks_top01", "sq_boss_shanks_top02"]) stand(s);
  tick(60);
  assert.equal(phases.at(-1), "phase_technogod_boss", "a standing Archon holds the fight");
  fall("sq_boss");
  tick(5);
  assert.equal(phases.at(-1), "phase_technogod_outro");
  for (const s of ["sq_boss_servitor", "sq_boss_shanks_top01", "sq_boss_shanks_top02"]) fall(s);
  tick(10);
  assert.ok(!placements.has("sq_boss_tier2_servitor"), "no new wave after the end");
});
