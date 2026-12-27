// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// #945 (D1_AH_SCRIPTS_DEVICE_ROWS): content's device rows (type 22) take set_device_position as their own change. The replay
// needs the private content export (D1_BUNDLES_DIR) and skips without it. Offline: says nothing about a door in game.

import assert from "node:assert/strict";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const WORLD = "mission_darksnow";
const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578", WORLD);
const skip = !findBullshcript() ? "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)" : !bundlesPathFor(WORLD, process.env) ? "no content export (set D1_BUNDLES_DIR)" : false;
if (skip) console.log(`# device_rows skipped: ${skip}`);

async function newSession(knob) {
  process.env.D1_AH_SCRIPTS_DEVICE_ROWS = knob;
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesPathFor(WORLD, process.env));
  const synth = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, SCRIPTS), bundles);
  const session = await ActivitySession.create({
    activity: WORLD,
    assist: { kinds: new Set(["squad", "trigger", "interactable", "cinematic", "ready"]), seconds: 20 },
    bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex: 0, scripts: synth.scripts,
  });
  return { bs, session };
}

async function changes(knob, seconds) {
  const { session } = await newSession(knob);
  const out = [];
  const take = (list) => {
    for (const m of list) if (m.type === "rows") out.push(...m.changes);
  };
  take([...session.handle({ type: "start" }), ...session.handle({ key: "0", type: "player_spawned" })]);
  for (let tick = 1; tick <= seconds * session.tickHz; tick++) take(session.handle({ now: tick, type: "tick" }));
  return out;
}

describe("the Coming War's Taken doors are device rows", { skip }, () => {
  it("commands both on their type-22 rows with the knob on, and changes nothing else", async () => {
    const off = await changes("", 3000);
    const on = await changes("1", 3000);
    assert.equal(off.filter((c) => c.kind === "device").length, 0);
    const doors = on.filter((c) => c.kind === "device" && c.item.bundle >>> 0 === 0x0e747941);
    assert.deepEqual(
      doors.map((c) => [c.item.typeId, c.item.typeIndex, c.state.position, c.state.revision]),
      [[22, 35, 1, 1], [22, 36, 1, 1]] // 1 is open
    );
    assert.deepEqual(on.filter((c) => c.kind !== "device"), off);
  });

  it("a hard wipe sends the position before the phase, one stamp past the newest, and the script holds it", async () => {
    const { bs, session } = await newSession("1");
    session.handle({ type: "start" });
    session.handle({ key: "0", type: "player_spawned" });
    const r = session.runtime;
    const self = (typeIndex) => ({
      context: r.context, writer: r.writer, types: session.types,
      row: { bundle: 0x0e747941, typeId: 22, typeIndex, name: `device${typeIndex}` },
    });
    const verb = (typeIndex, method, ...args) => bs.nativeRegistry.rowAnswer(self(typeIndex), method, args)
      ?? bs.nativeRegistry.lookup(method)(self(typeIndex), args, method);
    const stateOf = (typeIndex) => r.journal.last("device", self(typeIndex).row).state;

    verb(35, "set_device_position", 1);
    r.journal.begin(r.context); // the phase starts here
    verb(35, "set_device_position", 0.5);
    assert.deepEqual(stateOf(35), { position: 0.5, revision: 2 });
    verb(36, "set_device_position", 1); // first commanded inside the phase

    const wiped = session.handle({ type: "hard_wipe" }).filter((m) => m.type === "rows").flatMap((m) => m.changes)
      .filter((c) => c.kind === "device");
    const last = new Map(wiped.map((c) => [c.item.typeIndex, c.state]));
    assert.deepEqual(last.get(35), { position: 1, revision: 3 });
    assert.deepEqual(last.get(36), { position: 0, revision: 2 });
    assert.equal(verb(35, "get_device_position"), 1);
    assert.equal(verb(36, "get_device_position"), 0);
    verb(36, "set_device_position", 1);
    assert.deepEqual(stateOf(36), { position: 1, revision: 3 });
    // Snapped: the same change, and it says so; the next command moves there again.
    verb(36, "snap_device_position", 0.3);
    assert.deepEqual(stateOf(36), { position: 0.3, revision: 4, snap: true });
    verb(36, "set_device_position", 1);
    assert.deepEqual(stateOf(36), { position: 1, revision: 5 });
  });
});
