// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Last Array (act_cosmo_m4_dome_c): the party can cross the upper floor's monitor before obj_m4_o1a is done, so the
// wait for it has to be armed by then; the corridor monitors can be crossed before their waits start. The replay needs the content
// export (D1_BUNDLES_DIR). Offline: no emulator, no client.

import assert from "node:assert/strict";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const W = "act_cosmo_m4_dome_c";
const FOLDER = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578", W);
const skip = !findBullshcript() ? "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)" : !bundlesPathFor(W) ? "no content export (set D1_BUNDLES_DIR)" : false;
if (skip) console.log(`# ${W} upper floor replay skipped: ${skip}`);

// a placed squad has bodies; the rows sent before that only set it up
function assertPlaced(out, row, names) {
  const placed = new Set(out.filter((m) => m.type === "rows").flatMap((m) => m.changes).filter((c) => c.kind === "squad" && c.state.bodies > 0).map((c) => `${c.item.bundle >>> 0}:${c.item.typeIndex}`));
  for (const name of names) {
    const { bundle, type_index } = row(name);
    assert.ok(placed.has(`${bundle}:${type_index}`), `${name} is placed`);
  }
}

async function start() {
    const bs = await loadBullshcript();
    const bundles = readBundlesFile(bundlesPathFor(W));
    const session = await ActivitySession.create({
      activity: W,
      assist: { kinds: new Set(["ready"]), seconds: 2 }, // the party's monitor and trigger are sent below, not assisted
      bs,
      bundles,
      emit: () => undefined,
      incidents: IncidentTable.load(),
      phaseIndex: 0,
      scripts: synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, FOLDER), bundles).scripts,
    });
    const row = (end) => {
      for (const b of bundles.bundles) {
        const r = b.rows.find((x) => x.name.endsWith(end));
        if (r) return { bundle: b.bundle >>> 0, type_index: r.typeIndex };
      }
      assert.fail(`a row ${end}`);
    };
    const out = [...session.handle({ type: "start" }), ...session.handle({ key: "0", type: "player_spawned" })];
    let tick = 0;
    const run = (seconds) => {
      for (const last = tick + seconds * session.tickHz; tick < last; ) out.push(...session.handle({ now: ++tick, type: "tick" }));
    };
    return { session, row, out, run };
}

describe("The Last Array's upper floor and corridors on the content export", { skip }, () => {
  it("places the upper squads for a party that crosses the monitor before obj_m4_o1a is done", async () => {
    const { session, row, out, run } = await start();
    const monitor = row("pm_players_domea_upper02");
    run(5);
    out.push(...session.handle({ ...monitor, type: "player_monitor", count: 1 }));
    run(4);
    out.push(...session.handle({ ...monitor, type: "player_monitor", count: 0 }));
    run(15);
    out.push(...session.handle({ ...row("obj_m4_o1a._player_trigger"), type: "trigger" }));
    run(5);
    assertPlaced(out, row, ["sq_hive_upper01", "sq_fallen_upper_front01"]);
  });

  it("places the corridor squads for a party that ran through every corridor monitor during the first phase", async () => {
    const { session, row, out, run } = await start();
    const report = (name, count) => out.push(...session.handle({ ...row(name), type: "player_monitor", count }));
    const squad = (name, count) => out.push(...session.handle({ ...row(name), type: "squad_alive", count }));
    const fall = (names) => {
      for (const n of names) squad(n, 1);
      run(2);
      for (const n of names) squad(n, 0);
    };
    run(5);
    for (const m of ["pm_players_domea_upper02", "pm_refresh_corridor01", "pm_corridor01c_spawn", "pm_corridor01d_spawn", "pm_refresh_corridor02", "pm_refresh_outdoor_enc01", "pm_outdoor_enc_start", "pm_refresh_guards01"]) {
      report(m, 1);
      report(m, 0);
    }
    out.push(...session.handle({ ...row("obj_m4_o1a._player_trigger"), type: "trigger" }));
    run(45);
    fall(["sq_hive_upper01", "sq_hive_upper02", "sq_hive_upper03", "sq_fallen_upper_front01", "sq_fallen_upper_back01", "sq_fallen_upper_sniper01", "sq_fallen_upper_anchors01"]);
    run(30);
    assertPlaced(out, row, ["sq_fallen_corridor01c1", "sq_fallen_corridor01d", "sq_fallen_flank01", "sq_fallen_raised01", "sq_fallen_landing01"]);
    fall(["sq_fallen_flank01"]);
    run(30);
    assertPlaced(out, row, ["sq_fallen_controlentrance01", "sq_fallen_ctrlambush01"]);
  });
});
