// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The doors the original server opened, ordered by the story scripts as device rows (D1_AH_SCRIPTS_DEVICE_ROWS=1): each order
// is in its phase, on its row, at the capture's value. Needs the private content export (D1_BUNDLES_DIR) and skips without it.
// Offline: says nothing about a door in game.

import assert from "node:assert/strict";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";
import { recordedRows } from "./recorded_rows.mjs";

const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");

// per world: [phase, bundle, row index, position], in the order ordered
const WORLDS = (() => {
  const at = (phase, bundle, rows, value) => rows.map((i) => [phase, bundle, i, value]);
  const turing = () => [
    ...at("goto_rasputin_phase", 0xa21381dc, [3, 4], 0), ...at("goto_rasputin_phase", 0xa21381dc, [3, 4], 1),
    ...at("goto_mind_a_phase", 0x8c776dc2, [3, 4], 1),
    ...at("chase_echo_checkpoint_mind_a_phase", 0x5e50029c, [30], 0), ...at("chase_echo_checkpoint_mind_a_phase", 0x5e50029c, [30], 1),
    ...at("clear_taken_mind_a_phase", 0x5e50029c, [30], 1),
  ];
  const paradox = () => [
    ...at("goto_baby_ruins_phase", 0x795379bc, [19], 1),
    ...at("goto_bridge_phase", 0xf93d2241, [34], 1),
    ...at("bridge_phase", 0xf93d2241, [34], 1), ...at("bridge_phase", 0xf93d2241, [35], 0.9), ...at("bridge_phase", 0xf93d2241, [35], 0),
    ...at("pit_chase_phase", 0xf9440ab9, [30], 0), ...at("pit_scan_phase", 0xf9440ab9, [30], 1),
  ];
  const deja = () => {
    const strength = (phase) => at(phase, 0xff0bf112, [0, 1, 2, 3, 4], 1);
    // the first door's lock and door, then the second's two locks and door
    const inTurn = (phase) => at(phase, 0x63e75cfa, [45, 40, 50, 55, 41], 1);
    return [
      ...strength("goto_selection_phase"),
      // The original orders 1 (shut) in selection_boss_phase. Ours leaves it open: no order opens it again and the way out is behind it.
      ...at("selection_entrance_phase", 0x72133705, [0], 0),
      ...strength("selection_escape_phase"), ...at("selection_escape_phase", 0x63e75cfa, [45, 50, 55], 0.1),
      ...strength("strength_escape_a_phase"), ...inTurn("strength_escape_a_phase"), ...at("strength_escape_a_phase", 0xff0bf112, [5], 1),
      ...inTurn("strength_escape_b_phase"), ...at("strength_escape_b_phase", 0xff0bf112, [5], 1),
      ...at("strength_escape_b_phase", 0xf3b33635, [47, 52, 57], 0.1), ...at("strength_escape_b_phase", 0xf3b33635, [43], 0.5),
      ...at("goto_launchtubes_phase", 0xff0bf112, [5], 1),
      ...at("launchtubes_escape_a_phase", 0xf3b33635, [47, 52, 57, 42], 1),
    ];
  };
  const touchdown = () => {
    const p = (phase) => `phase_touchdown_${phase}`;
    const core = (rows, value) => at(p("disable_core"), 0x368a1501, rows, value);
    const nodes = [[22, 25, 28], [23, 26, 29], [21, 24, 27]]; // shell, light, conduit: passage, wall, breech
    return [
      ...at(p("cinematic_landing"), 0x02a9932b, [3, 4], 1),
      ...at(p("infiltrate_shroud"), 0x9405a5b0, [15, 16, 17, 18, 19, 20], 1), // the bridges, never retracted
      ...at(p("infiltrate_shroud"), 0x9405a5b0, [13, 14], 1), // the hall and chasm lures
      ...at(p("disable_core"), 0x4612a11e, [0], 0),
      ...nodes.flatMap(([s, l, c]) => [...core([s, l], 0), ...core([c], 1)]),
      ...at(p("disable_core"), 0x9e7d3c02, [75, 76, 77, 78, 79, 80], 1), // the ring's floor
      // all three reached at once: the shells move together, then each light and conduit after its own hold (wall 12 s, passage 18, breech 47)
      ...nodes.flatMap(([s]) => core([s], 1)),
      ...[nodes[1], nodes[0], nodes[2]].flatMap(([, l, c]) => [...core([l], 1), ...core([c], 0)]),
      ...at(p("disable_core"), 0x4612a11e, [0], 1),
      ...at(p("goto_breech"), 0x4612a11e, [0], 1),
      // the stern door, ordered by this script before: 0.4, then 1
      ...at(p("goto_breech"), 0x0c6ea3a4, [0], 0.4),
      ...at(p("secure_breech"), 0x0c6ea3a4, [0], 1),
    ];
  };
  return { mission_turing: turing(), mission_paradox: paradox(), mission_deja: deja(), mission_touchdown: touchdown() };
})();

async function orders(world) {
  process.env.D1_AH_SCRIPTS_DEVICE_ROWS = "1";
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesPathFor(world, process.env));
  const session = await ActivitySession.create({
    activity: world,
    assist: { kinds: new Set(["squad", "trigger", "interactable", "cinematic", "ready"]), seconds: 20 },
    bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex: 0,
    scripts: synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, world)), bundles).scripts,
  });
  const recorded = recordedRows(world, bundles);
  let phase;
  // a Vex conflux is no door: it is made at its recorded position (recorded_area.mjs CREATE_POSITIONS)
  for (const b of bundles.bundles) for (const r of b.rows) if (/^o_vex_(network_block|block_network)_a$/.test(r.name)) recorded.add(`${b.bundle >>> 0}:${r.typeIndex}`);
  const seen = [];
  const take = (out) => {
    for (const m of out) {
      if (m.type === "phase") phase = m.name;
      if (m.type !== "rows") continue;
      for (const c of m.changes) {
        if (recorded.has(`${c.item.bundle >>> 0}:${c.item.typeIndex}`)) continue;
        const position = (c.kind === "device" ? c.state : c.state.device)?.position; // a device row, or a placed object's device
        if (position !== undefined) seen.push([phase, c.item.bundle >>> 0, c.item.typeIndex, Math.round(position * 100) / 100]);
      }
    }
    return out.some((m) => m.type === "ended");
  };
  take([...session.handle({ type: "start" }), ...session.handle({ key: "0", type: "player_spawned" })]);
  for (let tick = 1; tick <= 7200 * session.tickHz; tick++) if (take(session.handle({ now: tick, type: "tick" }))) break;
  return seen;
}

for (const [world, expected] of Object.entries(WORLDS)) {
  const skip = !findBullshcript() ? "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)" : !bundlesPathFor(world, process.env) ? "no content export (set D1_BUNDLES_DIR)" : false;
  if (skip) console.log(`# doors_b ${world} skipped: ${skip}`);
  describe(`${world}: the doors open as in the original`, { skip }, () => {
    it("orders each device row in its phase", async () => {
      assert.deepEqual(await orders(world), expected);
    });
  });
}
