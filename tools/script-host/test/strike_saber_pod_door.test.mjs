// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Fallen S.A.B.E.R. (strike_reliquary, activity 288) with the lab assist OFF. The pod door (the strike's one interaction) is placed once the
// party is at its volume. The wait on that volume was a polled def, which the shared arming pass (tools/strike-gen/arm.mjs) cannot see, so the
// trigger was never armed, never fired and the door never spawned. wait_door() is a blocking def the pass arms.
// The script text test needs nothing private. The replay needs BullShcript and the private content export (D1_BUNDLES_DIR) and skips without
// them, saying so. The "client" is synthetic (client_reports.mjs for squads; triggers and uses are sent by the test). Offline: nothing here
// says the strike works in game.

import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";
import { FALL_AFTER, clientReporter } from "../tools/test-support/client_reports.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
const SCRIPTS = resolve(HERE, "../../../ps4/scripts/56578");
const SAB = "strike_reliquary";
const text = (w, f) => readFileSync(join(SCRIPTS, w, "es", w, w, f), "utf8");

describe("script text", () => {
  it("S.A.B.E.R. arms the pod door's volume in a blocking wait and places the door after it", () => {
    const e = text(SAB, "enc_hive_shore_reliquary.es");
    assert.match(e, /def wait_door\(\):\n {4}pt_door_entry\.reset\(\)\n {4}sleep_until\(pt_door_entry\.is_triggered\(\)\)/);
    assert.ok(!e.includes("def at_door"), "no polled wait on the volume");
    assert.match(text(SAB, `${SAB}_mission3.esp`), /announce\(\)\n(?: {4}enc_hive_shore_reliquary\.(?:open_shore_door|start_rumble|stop_rumble)\(\)\n| {4}sleep\(2\).*\n)+ {4}enc_hive_shore_reliquary\.wait_door\(\)\n {4}enc_hive_shore_reliquary\.arm_door\(\)\n {4}sleep_until\(enc_hive_shore_reliquary\.door_used\(\)\)/);
  });
});

const skip = !findBullshcript() ? "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)" : !bundlesPathFor(SAB, process.env) ? "no content export (set D1_BUNDLES_DIR)" : false;
if (skip) console.log(`# saber pod door replay skipped: ${skip}`);

// A replay with no assist. The client reports squads (client_reports.mjs), fires every armed trigger and uses every enabled interactable,
// except what `hold(name, now)` withholds. Returns what it saw.
async function run(world, { hold = () => false, until = () => false, seconds = 3000 }) {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesPathFor(world, process.env));
  const names = new Map();
  for (const b of bundles.bundles) for (const r of b.rows) names.set(`${b.bundle >>> 0}:${r.typeIndex}`, r.name);
  const synth = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, world)), bundles);
  const session = await ActivitySession.create({ activity: world, bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex: 0, scripts: synth.scripts });
  // Every squad is reported, transports too, and a named member (a boss) is reported spent below.
  const reporter = clientReporter(session, bundles, { skip: () => false });
  const seen = { phases: [], present: new Map(), open: new Map(), interactable: new Map(), complete: undefined, logs: [], armed: new Map(), assists: 0 };
  // A named member (a boss, row <squad>__<member>) is standing until the client reports its own death edge (actor_bound, flag7), whatever its squad's
  // count says, and a kill is on its squad's tally; the replay's client sends both FALL_AFTER + 2 s after it reported the squad.
  const members = new Map();
  for (const b of bundles.bundles) for (const r of b.rows) if (r.typeId === 2 && r.name.includes("__") && !members.has(r.name)) members.set(r.name, { bundle: b.bundle, type_index: r.typeIndex });
  const squadRows = new Map();
  for (const b of bundles.bundles) for (const r of b.rows) if (r.typeId === 1 && !squadRows.has(r.name)) squadRows.set(r.name, { bundle: b.bundle, type_index: r.typeIndex });
  const spent = new Set();
  const fired = new Set();
  const used = new Set();
  const pending = new Map(); // key -> message: reports the test is holding back, resent as soon as it stops holding
  const take = (out) => {
    const now = session.runtime.now;
    for (const m of out) {
      if (m.type === "phase") seen.phases.push(m.name);
      if (m.type === "activity_complete" && seen.complete === undefined) seen.complete = now;
      if (m.type === "log") seen.logs.push(m.text);
      if (m.type !== "rows") continue;
      for (const c of m.changes) {
        const key = `${c.item.bundle >>> 0}:${c.item.typeIndex}`;
        const name = names.get(key);
        if (c.kind === "playerTrigger" && c.state.enabled) {
          seen.armed.set(name, (seen.armed.get(name) ?? now));
          const id = `${key}:${c.state.armedAt}`;
          if (!fired.has(id)) {
            fired.add(id);
            pending.set(`t${id}`, { name, msg: { bundle: c.item.bundle, type: "trigger", type_index: c.item.typeIndex } });
          }
        } else if (c.kind === "object") {
          if (c.state.present && !seen.present.has(name)) seen.present.set(name, now);
          if (c.state.device?.position === 1 && !seen.open.has(name)) seen.open.set(name, now);
          if (c.state.interactable && c.state.interactable.disabled !== true) { // enabled for all, or for a filter
            if (!seen.interactable.has(name)) seen.interactable.set(name, now);
            if (!used.has(key)) {
              used.add(key);
              pending.set(`i${key}`, { name, msg: { bundle: c.item.bundle, type: "interactable", type_index: c.item.typeIndex, used: true, used_stamp: 1000 } });
            }
          }
        }
      }
    }
  };
  take(session.handle({ type: "start" }));
  take(session.handle({ key: "0", type: "player_spawned" }));
  for (let tick = 1; tick <= seconds * session.tickHz; tick++) {
    const out = session.handle({ now: tick, type: "tick" });
    reporter.observe(out);
    take(out);
    for (const { at, name } of reporter.reported) {
      if (spent.has(name) || session.runtime.now - at < FALL_AFTER + 2) continue;
      spent.add(name);
      if (squadRows.has(name)) take(session.handle({ ...squadRows.get(name), tally: [1], type: "squad_tally" }));
      for (const [member, row] of members) if (member.startsWith(`${name}__`)) take(session.handle({ ...row, flag7: true, flag8: false, type: "actor_bound" }));
    }
    for (const [k, { name, msg }] of pending) {
      if (hold(name, session.runtime.now)) continue;
      pending.delete(k);
      take(session.handle(msg));
    }
    if (out.some((m) => m.type === "ended") || until(seen, session.runtime.now)) break;
  }

  seen.assists = session.assistList().length;
  seen.now = session.runtime.now;
  return seen;
}

describe("Fallen S.A.B.E.R. with the assist off", { skip }, () => {
  it("arms the pod door's volume, holds without the client's report, places the door after it, holds for the use, then completes", async () => {
    const WITHHOLD = 700; // (the Warsat before it takes 240 s here: this client never reports its bar full) script seconds the report of the volume and of the use are held back (ours, a replay value)
    const held = await run(SAB, {
      hold: (name, now) => (name === "pt_door_entry" || name === "o_pod_door") && now < WITHHOLD,
      until: (_, now) => now >= WITHHOLD - 1,
    });
    assert.ok(held.armed.has("pt_door_entry"), "the volume's trigger is armed (the row is written armed)");
    assert.ok(held.armed.get("pt_door_entry") < WITHHOLD - 100, "armed well before the report");
    assert.ok(!held.present.has("o_pod_door"), "no door before the party is at its volume");
    assert.ok(!held.phases.includes("access_minda_phase"), "the strike holds at the door");

    const whole = await run(SAB, { hold: (name, now) => (name === "pt_door_entry" || name === "o_pod_door") && now < WITHHOLD });
    assert.ok(whole.present.get("o_pod_door") >= WITHHOLD, "the door is placed only after the client reports the volume");
    assert.ok(whole.interactable.get("o_pod_door") >= WITHHOLD, "enabled for the party");
    assert.deepEqual(whole.phases, ["goto_drysea_phase", "warsat_hiveshore_phase", "goto_hiveshore_phase_reliquary", "access_minda_phase", "fodder_crypt_phase", "kill_crypt_phase", "cleanup_crypt_phase"]);
    assert.ok(whole.complete !== undefined, "activity_complete with the assist off");
    assert.equal(whole.assists, 0);
    assert.deepEqual(whole.logs.filter((t) => /thread \S+ failed|is not a row/.test(t)), []);
  });
});
