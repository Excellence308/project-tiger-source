// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Shrine of Oryx (act_moon_m6_reactor, activity 182): a party that runs past enemies. A tester's session (16 December 2026) passed the volumes in
// another order than our script waited for them, left two enemies alive behind it, and "find the shrine" never ended. Here the client reports the
// volumes in that session's order, reports each placed squad alive, and kills only the hall's captain (the baron, inferred). In the reactor the party
// passes the entry, storage and foyer and leaves every enemy there alive; from the chamber on, every squad dies 10 s after it was placed. The mission must reach its end. Offline and synthetic: nothing here says the mission works in game. Needs BullShcript and the private content export.

import assert from "node:assert/strict";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");
const W = "act_moon_m6_reactor";
const skip = !findBullshcript() ? "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)" : !bundlesPathFor(W, process.env) ? "no content export (set D1_BUNDLES_DIR)" : false;
if (skip) console.log(`# shrine run-past replay skipped: ${skip}`);

// Seconds from the start, as the tester's session reported them (shortened where the party stood still): [time, bundle, row].
const ROUTE = [
  [8, 0x502ef694, "pt_ledge"],
  [11, 0x502ef694, "pt_dropship_ledge"],
  [17, 0x502ef694, "pt_temple"],
  [35, 0x502ef694, "pt_hall"],
  [35.1, 0x32f2a74a, "phase_uppercitadel.sp_objective_goto._player_trigger"],
  [41, 0x502ef694, "pt_window"],
  [60, 0x502ef694, "pt_dropship_window"],
  [80, "captain"],
  [120, 0x32f2a74a, "phase_wisdom.sp_objective_goto._player_trigger"],
  [126, 0xfea07b4b, "pt_bridge"],
  [129, 0xfea07b4b, "pt_neck"],
  [141, 0xfea07b4b, "pt_reactor"],
  [147, 0x879f48fa, "pt_entry"], // ours, earlier than the session: over 10 s before the phase starts, where the host drops the report
  [158, 0x32f2a74a, "phase_wisdom.sp_objective_exit._player_trigger"],
  [185, 0x879f48fa, "pt_storage"],
  [200, 0x879f48fa, "pt_foyer"],
  [208, 0x879f48fa, "pt_chamber"],
  [209, 0x32f2a74a, "phase_reactor.sp_objective_goto._player_trigger"],
];

const BUTTON = 4070320160; // sp_placement_button._object, its importIdent in the content rows

describe("Shrine of Oryx, a party that runs past enemies (replay, assist off)", { skip }, () => {
  for (const [how, way] of [["", ROUTE], [", also when the chamber's volume is never reported", ROUTE.filter((r) => r[2] !== "pt_chamber")]]) it(`ends with only the baron killed before the reactor, and every group on the way was placed${how}`, async () => {
    const bs = await loadBullshcript();
    const bundles = readBundlesFile(bundlesPathFor(W, process.env));
    const synth = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, W)), bundles);
    const session = await ActivitySession.create({ activity: W, bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), killsFromAlive: true, killsGate: false, phaseIndex: 0, scripts: synth.scripts });
    // Kills come from the count drops, as on the server; the client's own kill reports are not replayed, so the gate on them is off.
    const index = new Map();
    const names = new Map();
    for (const b of bundles.bundles) for (const r of b.rows) {
      index.set(`${b.bundle >>> 0}:${r.name}`, r.typeIndex);
      names.set(`${b.bundle >>> 0}:${r.typeIndex}`, r.name);
    }
    const phases = [];
    const logs = [];
    const placed = new Set();
    const dying = [];
    let pressed = false;
    const report = (bundle, name, count) => take(session.handle({ bundle, count, type: "squad_alive", type_index: index.get(`${bundle}:${name}`) }));
    const take = (out) => {
      const fresh = [];
      for (const m of out) {
        if (m.type === "phase") phases.push(m.name);
        if (m.type === "log") logs.push(m.text);
        if (m.type !== "rows") continue;
        for (const c of m.changes) {
          if (c.kind !== "squad" || !(c.state.bodies > 0)) continue;
          const key = `${c.item.bundle >>> 0}:${c.item.typeIndex}`;
          if (placed.has(key)) continue;
          placed.add(key);
          fresh.push([c.item.bundle >>> 0, names.get(key), c.state.bodies]);
          if (c.item.bundle >>> 0 === 0x879f48fa && !/^sq_(entry|ledge|storage|foyer)_/.test(names.get(key))) dying.push([session.runtime.now + 10, names.get(key)]);
        }
      }
      for (const [b, n, count] of fresh) report(b, n, count);
    };
    take(session.handle({ type: "start" }));
    take(session.handle({ key: "0", type: "player_spawned" }));
    const route = [...way];
    for (let tick = 1; tick <= 600 * session.tickHz && !phases.includes("phase_reactor_final"); tick++) {
      take(session.handle({ now: tick, type: "tick" }));
      while (dying.length && session.runtime.now >= dying[0][0]) report(0x879f48fa, dying.shift()[1], 0);
      if (!pressed && session.runtime.now > 260 && phases.includes("phase_reactor")) {
        pressed = true;
        assert.ok(!phases.includes("phase_reactor_darkness"), "the button is waited on");
        take(session.handle({ names: [BUTTON], type: "interaction" }));
      }
      while (route.length && tick >= route[0][0] * session.tickHz) {
        const [, bundle, name] = route.shift();
        if (bundle === "captain") report(0x502ef694, "sq_hall_captain", 0);
        else take(session.handle({ bundle, type: "trigger", type_index: index.get(`${bundle}:${name}`) }));
      }
    }
    assert.ok(phases.includes("phase_reactor_final"), `the mission went on to its last phase (${phases.join(", ")})`);
    for (const [bundle, name] of [[0x502ef694, "sq_hall_captain"], [0x502ef694, "sq_temple_vandal_a"], [0x502ef694, "sq_ledge_servitor"], [0xfea07b4b, "sq_bridge_anchor"], [0xfea07b4b, "sq_neck_knight"], [0xfea07b4b, "sq_reactor_knight"]])
      assert.ok(placed.has(`${bundle}:${index.get(`${bundle}:${name}`)}`), `${name} was placed`);
    assert.deepEqual(logs.filter((t) => /thread \S+ failed|is not a row/.test(t)), []);
  });
});
