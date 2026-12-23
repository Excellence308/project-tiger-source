// SPDX-License-Identifier: GPL-2.0-or-later
import assert from "node:assert/strict";
import { fileURLToPath } from "node:url";
import { test } from "node:test";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";
import { clientReporter } from "../tools/test-support/client_reports.mjs";

const world = "act_cosmo_m0_5_hangar";
const skip = !findBullshcript() ? "built compiler unavailable" : !bundlesPathFor(world) ? "content export unavailable" : false;
test("Restoration: placing the Ultra does not announce loot before a positive client report", { skip }, async () => {
  const bs = await loadBullshcript(), bundles = readBundlesFile(bundlesPathFor(world));
  const folder = fileURLToPath(new URL("../../../ps4/scripts/56578/act_cosmo_m0_5_hangar/", import.meta.url));
  const { scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, folder), bundles);
  const session = await ActivitySession.create({ activity: world, phaseIndex: 1, bs, scripts, bundles, incidents: IncidentTable.load(),
    emit: () => {}, assist: { kinds: new Set(["trigger", "cinematic", "ready"]), seconds: 2 } });
  assert.deepEqual(session.loaded().compile_errors, []);
  function named(name) {
    const b = bundles.bundles.find(b => b.rows.some(r => r.name === name));
    return { bundle: b.bundle >>> 0, index: b.rows.find(r => r.name === name).typeIndex };
  }
  const boss = named("sq_amb_fallen_ultra"), loot = named("cosmo_m0_5_phase01_hangar.obj_m0_5_loot._player_objective");
  const reporter = clientReporter(session, bundles, { fall: 2, only: row => row.name !== "sq_amb_fallen_ultra" });
  let now = 0, placed = false, announced = false;
  function deliver(msg) {
    const events = session.handle(msg);
    for (const event of events) if (event.type === "rows") for (const c of event.changes) {
      const match = x => (c.item.bundle >>> 0) === x.bundle && c.item.typeIndex === x.index;
      if (c.kind === "squad" && match(boss) && c.state.bodies > 0) placed = true;
      if (c.kind === "playerObjective" && match(loot) && c.state.state > 0) announced = true;
    }
    reporter.observe(events);
  }
  const tick = () => deliver({ type: "tick", now: ++now });
  deliver({ type: "start" }); deliver({ type: "player_spawned", key: "0" });
  while (!placed && now < 300 * session.tickHz) tick();
  assert.ok(placed, "the authored encounter placed its boss");
  for (let i = 0; i < 30 * session.tickHz; i++) tick();
  assert.equal(announced, false, "a seeded roster is not client evidence");
  deliver({ type: "squad_alive", bundle: boss.bundle, type_index: boss.index, count: 0 });
  for (let i = 0; i < 10 * session.tickHz; i++) tick();
  assert.equal(announced, false, "a zero-only report is not sighting evidence");
  deliver({ type: "squad_alive", bundle: boss.bundle, type_index: boss.index, count: 1 });
  for (let i = 0; i < 30 * session.tickHz && !announced; i++) tick();
  assert.ok(announced, "a positive report lets the loot objective begin");
});
