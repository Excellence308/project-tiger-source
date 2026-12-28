// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Doors no script orders (src/door_opens.mjs): the rule on made-up rows (needs nothing private) and, with the content export
// (skipped without it), every door of every mission: ordered by a script, opened by the table, or left shut for a reason here.

import assert from "node:assert/strict";
import { existsSync, readdirSync, readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { DOOR_TYPE, DoorOpens, doorRows } from "../src/door_opens.mjs";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";
import { clientReporter } from "../tools/test-support/client_reports.mjs";

const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");
const types = { Object: 4 };
const ROWS = [
  { typeId: 22, typeIndex: 5, name: "d_a" }, { typeId: 22, typeIndex: 6, name: "d_b" },
  { typeId: 4, typeIndex: 1, name: "node[0].cloud" }, { typeId: 4, typeIndex: 2, name: "node[1].cloud" },
];
const TABLE = [
  { world: "w", bundle: 7, phase: "one", doors: [{ typeIndex: 5, name: "d_a" }], after: [], within: 0 },
  { world: "w", bundle: 7, phase: "two", doors: [{ typeIndex: 6, name: "d_b" }], after: ["node[].cloud"], within: 100 },
];

function world() {
  const opened = [];
  const objects = [1, 2].map((typeIndex) => ({ row: { bundle: 7, typeId: 4, typeIndex }, alive: true, objectRow: {} }));
  const runtime = {
    now: 0, objects, writer: { set: (row, change) => opened.push([row.typeIndex, change.state.position, change.state.revision]) },
    context: { objectStates: new Map() },
  };
  const bs = { nativeRegistry: { lookup: () => (o) => o.alive } };
  const doors = new DoorOpens(bs, runtime, [{ bundle: 7, rows: ROWS }], types, "w", () => undefined, TABLE);
  const place = () => objects.forEach((o) => runtime.context.objectStates.set(`7:4:${o.row.typeIndex}`, { present: true }));
  return { doors, runtime, opened, objects, place };
}

describe("doors no script orders", () => {
  it("opens one as its step starts, once, and again when the step starts again", () => {
    const w = world();
    w.doors.tick();
    assert.deepEqual(w.opened, []);
    w.doors.phase("one");
    w.doors.tick(); // the step's own tick
    assert.deepEqual(w.opened, []);
    w.runtime.now = 1;
    w.doors.tick();
    w.doors.tick();
    assert.deepEqual(w.opened, [[5, 1, 1]]);
    w.doors.phase("one");
    w.runtime.now = 2;
    w.doors.tick();
    assert.deepEqual(w.opened, [[5, 1, 1], [5, 1, 2]]);
  });
  it("waits until every object is destroyed; one that isn't placed yet is not destroyed", () => {
    const w = world();
    w.doors.phase("two");
    w.runtime.now = 1;
    w.objects.forEach((o) => { o.alive = false; });
    w.doors.tick();
    assert.deepEqual(w.opened, []);
    w.place();
    w.objects[1].alive = true;
    w.doors.tick();
    assert.deepEqual(w.opened, []);
    w.objects[1].alive = false;
    w.doors.tick();
    assert.deepEqual(w.opened, [[6, 1, 1]]);
  });
  it("opens after its time when nothing is reported", () => {
    const w = world();
    w.place();
    w.doors.phase("two");
    w.runtime.now = 99;
    w.doors.tick();
    assert.deepEqual(w.opened, []);
    w.runtime.now = 100;
    w.doors.tick();
    assert.equal(w.opened.length, 1);
  });
});

// --- every mission ----------------------------------------------------------------------------------------------------------

const PLAYED = "testers finished it with these shut";
const RECORDED = "a recorded run of the original orders others and not these";
const LEFT_SHUT = {
  act_cosmo_m1_dome_a: [/^device_hive_shore_door$/, PLAYED],
  act_cosmo_m2_dome_c: [/^device_hive_shore_door$/, PLAYED],
  act_cosmo_m6_rasputin: [/^device_hive_shore_door$/, PLAYED],
  ambient_hiveship: [/_door_device$/, RECORDED],
  mars_portal_3_com01: [/^d_door_(x1|y1|taken)$/, RECORDED],
  mission_beagle: [/^d_ketch_door$/, PLAYED],
  mission_deja: [/_device$|^door_device$/, RECORDED],
  mission_destroyer: [/^tower_door_device$/, RECORDED],
  mission_rook: [/^tower_door_device$/, RECORDED],
  mission_elevator: [/^gantry_ball_phase\.elevator_device$/, PLAYED],
  mission_memory: [/^d_ketch_door$/, "the same ketch as mission_beagle's"],
  mission_omen: [/^hold_to_(breach|wall)_door_device$|^(breech|wall)_door_device$/, PLAYED],
  mission_paradox: [/^throne_chest_phase\.door_device$|^timegate_device$/, RECORDED],
  mission_pitbull: [/^dummy_door3_device$/, "a dummy by its name"],
  mission_pug: [/^d_iron_tower_gate$/, PLAYED],
  mission_toaster: [/_door_device$/, RECORDED],
  mission_topknot: [/_door_device$/, PLAYED],
  mission_touchdown: [/_door_device$/, PLAYED],
  mission_turing: [/^open_door_mind_a_phase\.door_device$|^device_turing_elevator$/, PLAYED],
  mission_word: [/^d_container_door\[\d\]$/, "containers beside the way"],
  patrol_accel_com01: [/^d_wisdom_to_reactor_door$/, "patrol: not a mission's way"],
  patrol_plains_com01: [/^d_ambush_door$/, "patrol: not a mission's way"],
  quest_lithium: [/^mesa_prox_door$/, "opens by itself, by its name"],
  raid_epiphany: [/^d_door_plate_|^(breech|wall)_door_device$/, RECORDED],
  raid_promise: [/^d_guard_meta_door$|\.d_force_field$/, "a side puzzle; the safe houses' fields are objects of the script"],
  strike_lobster: [/^d_relic_vex_block/, "beside the way; the relics behind them are not written"],
  strike_overlord: [/_door_device$/, RECORDED],
  strike_oyster: [/^d_door_boss_moonbay$|^d_side_door$/, RECORDED],
  strike_pandora: [/^cell_right_door_device$/, RECORDED],
  strike_reliquary: [/^device_mind_a_/, RECORDED],
  strike_tracker: [/^d_exit_door$/, RECORDED],
};
const DOOR = /door|gate|barrier|shutter|hatch|bulkhead|air_?lock|force_?field|lift|elevator|lock/i;
const SHARED = /^pf_(event|infest|siva_door)/; // public events and patrol
const filesOf = (dir) => readdirSync(dir, { withFileTypes: true }).flatMap((e) =>
  e.isDirectory() ? filesOf(join(dir, e.name)) : /\.(es|esp|esu)$/.test(e.name) ? [readFileSync(join(dir, e.name), "utf8")] : []);
const fnv = (s) => [...Buffer.from(s)].reduce((h, c) => (Math.imul(h, 0x01000193) ^ c) >>> 0, 0x811c9dc5) >>> 0;
const ordered = (text, name) => {
  const leaf = name.replace(/\[\d+\]/g, "").split(".").pop();
  return new RegExp(`\\b${leaf}(\\[[^\\]]*\\])?\\s*\\.\\s*\\w+\\(|for \\w+ in ${leaf}\\b`).test(text);
};

const skip = bundlesPathFor("strike_oath", process.env) ? false : "no content export (set D1_BUNDLES_DIR)";

describe("every door of every mission", { skip }, () => {
  it("is ordered by a script, opened by the table or left shut for a reason", () => {
    const table = doorRows();
    const open = [];
    for (const world of readdirSync(SCRIPTS).filter((w) => existsSync(join(SCRIPTS, w, "es")))) {
      const path = bundlesPathFor(world, process.env);
      if (!path) continue;
      const text = filesOf(join(SCRIPTS, world, "es")).join("\n").replace(/#.*/g, "");
      const own = new Set([...text.matchAll(/@activity_bundle\(\s*"?([^")]+)"?/g)].map((m) => (m[1].startsWith("0x") ? Number(m[1]) >>> 0 : fnv(m[1]))));
      const { bundles } = readBundlesFile(path);
      for (const row of table.filter((r) => r.world === world)) {
        const doors = new DoorOpens(undefined, {}, bundles, types, world, () => undefined, [row]).rows[0];
        assert.equal(doors?.doors.length, row.doors.length, `${world}: a door of the table is not in the content`);
        assert.ok(doors.keys.length >= row.after.length, `${world}: ${row.after} is not in the content`);
        assert.match(text, new RegExp(`@phase\\("${row.phase}"`), `${world}: no phase ${row.phase}`);
        for (const d of row.doors) assert.ok(!ordered(text, d.name), `${world}: ${d.name} is ordered by a script too`);
      }
      const opened = new Set(table.filter((r) => r.world === world).flatMap((r) => r.doors.map((d) => `${r.bundle}:${d.typeIndex}`)));
      for (const b of bundles.filter((x) => own.has(x.bundle >>> 0))) {
        for (const r of b.rows) {
          if (r.typeId !== DOOR_TYPE || !DOOR.test(r.name) || SHARED.test(r.name)) continue;
          if (ordered(text, r.name) || opened.has(`${b.bundle >>> 0}:${r.typeIndex}`) || LEFT_SHUT[world]?.[0].test(r.name)) continue;
          open.push(`${world} ${(b.bundle >>> 0).toString(16)} ${r.typeIndex}:${r.name}`);
        }
      }
    }
    assert.deepEqual(open, []);
  });
});

async function replay(world, seconds, react = () => []) {
  process.env.D1_AH_SCRIPTS_DEVICE_ROWS = "1";
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesPathFor(world, process.env));
  const names = new Map(bundles.bundles.flatMap((b) => b.rows.map((r) => [`${b.bundle >>> 0}:${r.typeId}:${r.typeIndex}`, r.name])));
  const synth = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, world)), bundles);
  const session = await ActivitySession.create({
    activity: world, assist: { kinds: new Set(["squad", "trigger", "interactable", "cinematic", "ready"]), seconds: 20 },
    bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex: 0, scripts: synth.scripts,
  });
  const opened = new Map(); // door -> [phase, second]
  let phase = session.loaded().phase;
  let done = false;
  let tick = 0;
  const reporter = clientReporter(session, bundles);
  const take = (messages) => {
    for (const m of messages) {
      if (m.type === "phase") phase = m.name;
      if (m.type === "activity_complete") done = true;
      for (const c of m.type === "rows" ? m.changes : []) {
        const name = names.get(`${c.item.bundle >>> 0}:${c.item.typeId}:${c.item.typeIndex}`);
        if (c.kind === "device" && c.state.position === 1 && !opened.has(name)) opened.set(name, [phase, tick / session.tickHz]);
      }
    }
  };
  take(session.handle({ type: "start" }));
  take(session.handle({ key: "0", type: "player_spawned" }));
  for (tick = 1; !done && tick <= seconds * session.tickHz; tick++) {
    const messages = session.handle({ now: tick, type: "tick" });
    take(messages);
    reporter.observe(messages);
    for (const m of react(phase, tick / session.tickHz)) take(session.handle(m));
  }
  return opened;
}

const noReplay = skip || (findBullshcript() ? false : "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)");
describe("the doors in a replay", { skip: noReplay }, () => {
  for (const [world, rows] of Map.groupBy(doorRows().filter((r) => !r.after.length), (r) => r.world)) {
    it(`${world}: open in their steps`, async () => {
      const opened = await replay(world, 7200);
      for (const r of rows) for (const d of r.doors) assert.equal(opened.get(d.name)?.[0], r.phase, d.name);
    });
  }
  it("strike_oath: the bunker's doors open when their nodes are destroyed, not before", async () => {
    let from;
    const gone = (first, last) => Array.from({ length: last - first + 1 }, (_, i) => ({ type: "object_alive", bundle: 0xf71dac2a, type_index: first + i, alive: false }));
    const sent = new Set();
    const opened = await replay("strike_oath", 400, (phase, now) => {
      if (phase === "phase_hubbunker") from ??= now;
      const out = [];
      for (const [at, first, last] of [[30, 107, 109], [60, 110, 112], [90, 113, 115]]) {
        if (from !== undefined && now >= from + at && !sent.has(at)) out.push(...gone(first, last)), sent.add(at);
      }
      return out;
    });
    const after = (name) => Math.round(opened.get(name)?.[1] - from);
    assert.equal(after("d_bunker_door_outer"), 30);
    assert.equal(after("d_bunker_door_inner"), 90);
  });
});
