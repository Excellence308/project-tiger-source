// SPDX-FileCopyrightText: Copyright 2027 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Shrine of Oryx's knight ultra: he is placed with his own entrance (per_knight_ultra_intro, the content's
// key 0x4873A8E5 and "complete" so the scene releases him), and the invincible hop-on (ho_invincible_boss)
// never goes on: nothing proves when it ends. Played with a stand-in client from the boss phase on.
// Offline: nothing here says how it looks in game.

import assert from "node:assert/strict";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";
import { clientReporter } from "../tools/test-support/client_reports.mjs";

const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");
const W = { world: "act_moon_m6_reactor", bundle: 0x879f48fa, phaseIndex: 4, squad: "sq_boss", performance: "per_knight_ultra_intro", hopOn: "ho_invincible_boss" };
const ENTRANCE = 0x4873a8e5;
const skip = !findBullshcript() ? "no built BullShcript checkout" : !bundlesPathFor(W.world, process.env) ? "no content export (set D1_BUNDLES_DIR)" : false;

// [second, what]: "comes" (the boss is placed), "entrance" (his performance), "on" (the hop-on).
async function play({ seconds = 600 } = {}) {
  process.env.D1_AH_SCRIPTS_HOP_ONS = "1"; // as on our servers: without the row settings a performance's second name does not go out
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesPathFor(W.world, process.env));
  const rows = bundles.bundles.find((b) => b.bundle >>> 0 === W.bundle).rows;
  const { scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, W.world)), bundles);
  const session = await ActivitySession.create({
    activity: W.world, assist: { kinds: new Set(["squad", "trigger", "interactable", "cinematic", "ready"]), seconds: 20 }, bs, bundles, emit: () => undefined,
    incidents: IncidentTable.load(), phaseIndex: W.phaseIndex, scripts,
  });
  assert.deepEqual(session.loaded().compile_errors, []);
  const client = clientReporter(session, bundles, { fall: 30 });
  const events = [];
  let now = 0, placed, scene;
  const typeId = { hopOn: 24, machine: 40, squad: 1 };
  const take = (out) => {
    for (const m of out) {
      for (const c of m.type === "rows" ? m.changes : []) {
        if (c.item.bundle >>> 0 !== W.bundle) continue;
        const name = rows.find((r) => r.typeId === typeId[c.kind] && r.typeIndex === c.item.typeIndex)?.name;
        if (name === W.hopOn && c.state.filter) events.push([now, "on"]);
        if (name === W.performance && c.state.performance?.generation !== scene) {
          scene = c.state.performance.generation;
          events.push([now, c.state.performance.name >>> 0 === ENTRANCE && c.state.performance.override >>> 0 === bs.api.fnv1("complete") >>> 0 ? "entrance" : "another scene"]);
        }
        if (name === W.squad && c.state.bodies > 0 && c.state.placedAt !== placed) {
          placed = c.state.placedAt;
          events.push([now, "comes"]);
        }
      }
    }
    client.observe(out);
  };
  take(session.handle({ type: "start" }));
  take(session.handle({ key: "0", type: "player_spawned" }));
  for (let i = 1; i <= seconds * session.tickHz; i++) {
    now = i / session.tickHz;
    take(session.handle({ now: i, type: "tick" }));
  }
  return { at: (what) => events.filter((e) => e[1] === what).map((e) => e[0]) };
}

describe("the Shrine of Oryx's knight ultra comes in", { skip }, () => {
  it("act_moon_m6_reactor: his entrance as he is placed, and no invincibility without a proven end", async () => {
    const run = await play();
    const [comes] = run.at("comes");
    assert.equal(run.at("comes").length, 1, "he is placed");
    assert.deepEqual(run.at("another scene"), [], "his entrance, not another performance");
    assert.equal(run.at("entrance").length, 1, "the entrance once");
    assert.ok(run.at("entrance")[0] - comes < 0.5, "as he is placed");
    assert.deepEqual(run.at("on"), [], "the invincible hop-on never goes on");
  });
});
