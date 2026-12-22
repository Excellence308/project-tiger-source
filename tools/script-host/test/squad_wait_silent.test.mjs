// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A client that reports no squad at all (what the tester sessions that stopped early looked like: only sense-state lines reached the server):
// no world with the shared squad wait (tools/strike-gen/carry.mjs) may carry a squad on or complete by the clock. Offline, synthetic: every
// world is replayed for 400 s with the lab assist answering triggers, interactions, cinematics and readiness (never squads).

import assert from "node:assert/strict";
import { existsSync, readdirSync } from "node:fs";
import { join, resolve, dirname } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");
const worlds = existsSync(SCRIPTS)
  ? readdirSync(SCRIPTS).filter((w) => {
      const root = join(SCRIPTS, w, "es", w);
      return existsSync(root) && readdirSync(root, { recursive: true }).some((f) => String(f).endsWith("_squadwait.esu"));
    })
  : [];
const skip = !findBullshcript() ? "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)" : !bundlesPathFor("mission_traitor", process.env) ? "no content export (set D1_BUNDLES_DIR)" : false;
if (skip) console.log(`# squad_wait_silent skipped: ${skip}`);

async function silent(bs, world, seconds) {
  const bundles = readBundlesFile(bundlesPathFor(world, process.env));
  const synth = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, world)), bundles);
  const session = await ActivitySession.create({
    activity: world, // The World's Grave without "interactable": that assist would also pick up the Knight's key, which no client does with the Knight unreported.
    assist: { kinds: new Set(["trigger", ...(world === "act_moon_m3_lowercitadel" ? [] : ["interactable"]), "cinematic", "ready"]), seconds: 20 }, bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex: 0, scripts: synth.scripts,
  });
  const logs = [];
  let complete;
  const take = (out) => {
    for (const m of out) {
      if (m.type === "log") logs.push(m.text);
      if (m.type === "activity_complete" && complete === undefined) complete = session.runtime.now;
    }
  };
  take([...session.handle({ type: "start" }), ...session.handle({ key: "0", type: "player_spawned" })]);
  for (let tick = 1; tick <= seconds * session.tickHz; tick++) take(session.handle({ now: tick, type: "tick" }));
  return { logs, complete };
}

describe("a client that reports no squad: no world is carried on or completed by the squad wait", { skip }, () => {
  it("the export has the 65 worlds of the shared wait", () => {
    assert.ok(worlds.length >= 65, `${worlds.length} worlds`);
  });
  for (const world of worlds) {
    it(`${world}: nothing carried on, no completion`, async () => {
      const bs = await loadBullshcript();
      const r = await silent(bs, world, 400);
      const carried = r.logs.filter((l) => /the client never reported .* alive within 60 s of placing it, carrying on$/.test(l));
      assert.deepEqual(carried, [], "no squad is carried on while the game reports none");
      assert.equal(r.complete, undefined, "no activity_complete");
    });
  }
});
