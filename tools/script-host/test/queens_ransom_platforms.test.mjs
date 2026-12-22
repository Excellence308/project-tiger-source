// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The platforms over the chasm in Queen's Ransom (mission_traitor, bundle 0x4c527387): offline, on the content export. Skips without
// D1_BUNDLES_DIR or a built BullShcript. Nothing here says the platforms work in game.
import assert from "node:assert/strict";
import { dirname, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";
import { clientReporter } from "../tools/test-support/client_reports.mjs";

const FOLDER = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578/mission_traitor");
const BLOCKS = 0x4c527387;
const bundlesFile = bundlesPathFor("mission_traitor");
const skip = !findBullshcript() ? "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)" : !bundlesFile ? "D1_BUNDLES_DIR is not set to the content export folder holding mission_traitor.json" : false;
if (skip) console.log(`# Queen's Ransom platforms skipped: ${skip}`);

// Plays the mission with the lab assist releasing the player waits (60 s here, ours, so the phases last several cycles) and returns,
// per object row of the blocks bundle, its changes as [script seconds, "create" | "up" | "down" | "delete"].
async function play({ wipeIn } = {}) {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesFile);
  const session = await ActivitySession.create({
    activity: "mission_traitor",
    assist: { kinds: new Set(["squad", "trigger", "interactable", "cinematic", "ready"]), seconds: 60 },
    bs,
    bundles,
    emit: () => undefined,
    incidents: IncidentTable.load(),
    phaseIndex: 0,
    scripts: synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, FOLDER), bundles).scripts,
  });
  const rows = Array.from({ length: 10 }, () => []);
  const last = [];
  const phases = {};
  const reporter = clientReporter(session, bundles);
  const take = (out) => {
    for (const m of out) {
      if (m.type === "phase") phases[m.name] = session.runtime.now;
      for (const c of m.type === "rows" ? m.changes : []) {
        if (c.kind !== "object" || c.item.bundle >>> 0 !== BLOCKS) continue;
        const i = c.item.typeIndex;
        const now = { present: c.state.present, position: c.state.device?.position ?? 0 };  // a new object has no device state until set: it stands at 0
        const was = last[i] ?? { present: false, position: 0 };
        const what = now.present !== was.present ? (now.present ? "create" : "delete") : now.position !== was.position ? (now.position === 1 ? "up" : "down") : undefined;
        if (what === "create") assert.ok(c.state.incarnation > (was.incarnation ?? 0), `block ${i}: a create with a new incarnation`);
        now.incarnation = c.state.incarnation;
        if (what) rows[i].push([session.runtime.now, what]);
        last[i] = now;
      }
    }
    reporter.observe(out);
  };
  take(session.handle({ type: "start" }));
  take(session.handle({ key: "0", type: "player_spawned" }));
  let wiped;
  let ended = false;
  for (let tick = 1; tick <= 1200 * session.tickHz && !ended; tick++) {
    const out = session.handle({ now: tick, type: "tick" });
    take(out);
    ended = out.some((m) => m.type === "ended");
    if (wipeIn !== undefined && wiped === undefined && session.runtime.now >= phases[wipeIn] + 30) {
      wiped = session.runtime.now;
      take(session.handle({ type: "hard_wipe" }));
    }
  }
  assert.ok(ended, "the mission ends");
  return { rows, phases, wiped };
}

const near = (a, b, what) => assert.ok(Math.abs(a - b) < 0.3, `${what}: ${a} is not ${b}`);

describe("the platforms over the chasm in Queen's Ransom", { skip }, () => {
  it("cycles the ten blocks from the crossing phase and stops after the boss fight", async () => {
    const { rows, phases } = await play();
    const start = phases.phase_tower_cross;
    const stopped = phases.phase_tower_outro; // the boss objective ends on the tick the last phase begins
    rows.forEach((changes, row) => {
      const i = row % 5;
      assert.ok(changes.length >= 8, `block ${row} cycles more than once (${changes.length} changes)`);
      assert.equal(changes.length % 4, 0, `block ${row} ends a whole cycle`);
      near(changes[0][0], start + 5 * i, `block ${row} starts`);
      changes.forEach(([at, what], n) => {
        assert.equal(what, ["create", "up", "down", "delete"][n % 4]);
        // each script sleep ends on the next tick, so the gaps are checked and not the absolute times
        if (n) near(at - changes[n - 1][0], [10, 0.5, 11, 3][n % 4], `block ${row} gap before ${what}`);
      });
      // the two rows run in step
      assert.deepEqual(changes, rows[i], `block ${row} is in step with the other row`);
      const created = changes.filter(([, what]) => what === "create").map(([at]) => at);
      assert.ok(created.every((at) => at <= stopped + 0.3), `block ${row} is not created after the boss fight`);
      assert.ok(created.at(-1) + 25 > stopped, `block ${row} ran until the end of the boss fight`);
    });
  });

  for (const phase of ["phase_tower_cross", "phase_tower_find", "phase_tower_kill"]) {
    it(`runs again after a hard wipe in ${phase}`, async () => {
      const { rows, wiped } = await play({ wipeIn: phase });
      assert.ok(wiped !== undefined);
      rows.forEach((changes, row) => {
        const again = changes.filter(([at, what]) => what === "create" && at > wiped + 0.05); // a create on the wipe tick is the old cycle
        assert.ok(again.length >= 1, `block ${row} cycles again`);
        near(again[0][0], wiped + 5 * (row % 5), `block ${row} restarts`);
      });
    });
  }
});
