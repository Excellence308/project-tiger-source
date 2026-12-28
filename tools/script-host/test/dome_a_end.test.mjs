// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Dark Within (act_cosmo_m1_dome_a): the upper-dome objective ends 0.8 s after the Hive wizard has appeared and died (not on every upper squad),
// and the activity completes 1.7 s after a player is in the trigger volume on the upper floor's far side, as the original mission script does (order and values only),
// or after 5 s without one (ours). The first upper wave is placed on arrival and the wizard once it has fallen. The replay needs the private content export
// (D1_BUNDLES_DIR) and skips without it. Offline: nothing here says the mission plays so in game.

import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
const world = "act_cosmo_m1_dome_a";
const dir = join(resolve(HERE, "../../../ps4/scripts/56578"), world, "es", world, world);
const text = (f) => readFileSync(join(dir, f), "utf8");
const inOrder = (body, steps) => {
  const at = steps.map((s) => {
    const i = body.indexOf(s);
    assert.ok(i >= 0, `has ${s}`);
    return i;
  });
  assert.deepEqual(at, [...at].sort((a, b) => a - b));
};

describe("The Dark Within's ending", () => {
  it("phase 2 waits for the wizard to appear, then die, then 0.8 s, then ends the objective", () => {
    const p = text(`${world}_mission2.esp`);
    inOrder(p, [
      "enc_dome_a_m1.begin_upper()", "sleep_until(enc_dome_a_m1.wizard_seen())", "sleep_until(enc_dome_a_m1.wizard_dead())", "sleep(0.8)", "obj_m1_o2.finish()",
    ]);
    assert.doesNotMatch(p, /upper_cleared/);
  });
  it("phase 3 waits at most 5 s for the far-side trigger, then 1.7 s, then completes the activity", () => {
    const p = text(`${world}_mission3.esp`);
    inOrder(p, ["sleep_until_timeout(enc_dome_a_m1.far_side_reached(), 5)", "sleep(1.7)", "set_activity_complete()"]);
    assert.doesNotMatch(p, /sleep\(3\)/);
  });
  it("the encounter declares the trigger with its volume and places the wizard after the first wave, with the last rush squads", () => {
    const e = text("enc_dome_a_m1.es");
    assert.match(e, /player_trigger pt_upper_rush02_spawn bind\(tv_upper_rush02_spawn\)/);
    const u = e.slice(e.indexOf("script run_upper():"), e.indexOf("def wizard_seen"));
    inOrder(u, [
      "place_squads([sq_hive_upper_front01, sq_hive_upper_front02, sq_hive_upper_front03, sq_hive_upper_back01], [])",
      "sleep_until(squads_spent([sq_hive_upper_front01, sq_hive_upper_front02, sq_hive_upper_front03], []))",
      "place_squads([sq_hive_upper_wizard01, sq_hive_upper_rush02, sq_hive_upper_back02], [])",
    ]);
    for (const n of ["front01", "front02", "front03", "back01"]) assert.match(e, new RegExp(`^squad sq_hive_upper_${n}\r?$`, "m"), `${n} is declared`);
    assert.match(e, /def wizard_seen\(\):\n {4}return sq_hive_upper_wizard01\.was_reported_alive\(\)/);
    assert.match(e, /def wizard_dead\(\):\n {4}return sq_hive_upper_wizard01\.alive_count\(\) == 0/);
  });
});

const skip = bundlesPathFor(world, process.env) ? false : "no content export (set D1_BUNDLES_DIR)";
if (skip) console.log(`# skipped: ${skip}`);

describe("The Dark Within's upper floor on the content export", { skip }, () => {
  it("places the first wave before the wizard and goes on to it 240 s after the last change if the last body of it never dies", async () => {
    const bs = await loadBullshcript();
    const bundles = readBundlesFile(bundlesPathFor(world, process.env));
    const synth = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, resolve(dir, "../../..")), bundles);
    const session = await ActivitySession.create({
      // no "squad" assist: the test is the client that reports the squads
      activity: world, assist: { kinds: new Set(["trigger", "interactable", "cinematic", "ready"]), seconds: 20 }, bs, bundles, emit: () => undefined,
      incidents: IncidentTable.load(), phaseIndex: 0, scripts: synth.scripts,
    });
    const HIVE = 0x41d61614;
    const rows = bundles.bundles.find((b) => b.bundle >>> 0 === HIVE).rows;
    const names = new Map(rows.filter((r) => r.typeId === 1).map((r) => [r.typeIndex, r.name]));
    const placed = new Map(); // squad name -> script seconds of its first bodies
    const dies = []; // [script seconds, type index]
    let complete;
    const report = (typeIndex, count) => session.handle({ bundle: HIVE, count, type: "squad_alive", type_index: typeIndex });
    const take = (out) => {
      for (const m of out) {
        if (m.type === "activity_complete") complete ??= session.runtime.now;
        if (m.type !== "rows") continue;
        for (const c of m.changes) {
          if (c.kind !== "squad" || c.item.bundle >>> 0 !== HIVE || !(c.state.bodies > 0)) continue;
          const name = names.get(c.item.typeIndex);
          if (placed.has(name)) continue;
          placed.set(name, session.runtime.now);
          // ours: every squad falls 10 s after it comes, but one of the first wave
          if (name !== "sq_hive_upper_front01") dies.push([session.runtime.now + 10, c.item.typeIndex]);
          take(report(c.item.typeIndex, 1));
        }
      }
    };
    take([...session.handle({ type: "start" }), ...session.handle({ key: "0", type: "player_spawned" })]);
    for (let tick = 1; tick <= 900 * session.tickHz && complete === undefined; tick++) {
      take(session.handle({ now: tick, type: "tick" }));
      while (dies.length && dies[0][0] <= session.runtime.now) {
        const [, typeIndex] = dies.shift();
        take(report(typeIndex, 0));
        // her count alone does not empty a squad whose kill is unaccounted: the tally says one cell died
        take(session.handle({ bundle: HIVE, tally: [1], type: "squad_tally", type_index: typeIndex }));
      }
    }
    const at = (n) => placed.get(`sq_hive_upper_${n}`);
    for (const n of ["front02", "front03", "back01"]) assert.equal(at(n), at("front01"), `${n} comes with front01`);
    // the others fall 10 s in; 240 one-second looks of the script (one body left), each up to a tick longer
    assert.ok(at("wizard01") - at("front01") >= 250 && at("wizard01") - at("front01") <= 290, `the wizard after the idle time (${at("wizard01") - at("front01")} s)`);
    for (const n of ["rush02", "back02"]) assert.equal(at(n), at("wizard01"), `${n} comes with the wizard`);
    assert.ok(complete > at("wizard01") + 10 && complete < at("wizard01") + 10 + 12, `complete shortly after the wizard dies (${complete - at("wizard01")} s after it came)`);
  });
});
