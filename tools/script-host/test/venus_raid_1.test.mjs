// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The project's own Vault of Glass script (ps4/scripts/56578/venus_raid_1): it
// compiles on its own, its bundle names are the ones the content's group ids
// are the FNV-1 of, and, against the private content export, a made-up client
// and party play it offline from phase 0 to activity_complete. The compile test
// needs only BullShcript; the replay skips without D1_BUNDLES_DIR (the content
// export), saying so.
//
// The world's binder (the world group 0x4786c0e0) is not in the folder: the script
// host writes it in memory from the content's rows (synthesiseLifetimeBinders).
// Offline: no emulator, no client, no player. Nothing here says
// the raid works in game.

import assert from "node:assert/strict";
import { existsSync, readdirSync, readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, scriptsDirFromEnv, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";
import { NATIVE_ROW_TYPE, types56578 } from "../src/types56578.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
const FOLDER = resolve(HERE, "../../../ps4/scripts/56578/venus_raid_1");

// The phase rows in the order the raid plays them, each with the slice set's region.
const PHASES = [
  ["landing_phase01", "warp_ruins"],
  ["bridge_phase00", "baby_ruins"],
  ["bridge_phase01", "raid_bridge"],
  ["bridge_phase02", "raid_bridge"],
  ["bridge_phase03", "raid_bridge"],
  ["pit_phase01", "raid_pit"],
  ["pit_phase00", "raid_pit"],
  ["throne_phase00", "raid_throne"],
  ["throne_phase01", "raid_throne"],
  ["throne_phase02", "raid_throne"],
];

// The encounter bundles and the group ids the content gives them (FNV-1 of the name).
const ENCOUNTERS = {
  enc_warp_ruins_amb1: 0x726e51de,
  enc_raid_bridge: 0xef7f392e,
  enc_raid_bridge_defense: 0x13dfffbf,
  enc_raid_bridge_oracle: 0xeca3f46f,
  enc_raid_bridge_boss: 0xc2611d12,
  enc_raid_cavern: 0xdaff45ea,
  enc_raid_blocks: 0x40735c1f,
  enc_raid_throne: 0xe815dc7f,
  enc_raid_throne_boss: 0xe9b6f45d,
  enc_raid_throne_relic: 0x51804887,
};

// The slice sets' regions (FNV-1 of the name is the region hash of the export).
const REGIONS = { baby_ruins: 16, raid_bridge: 128, raid_pit: 136, raid_throne: 144, warp_ruins: 224 };

const LIMIT_SECONDS = 7200; // ours: a generous replay budget in script seconds

const skipCompile = findBullshcript() ? false : "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)";
const bundlesFile = bundlesPathFor("venus_raid_1");
const skipReplay = skipCompile
  ? skipCompile
  : !bundlesFile
    ? "D1_BUNDLES_DIR is not set to the content export folder holding venus_raid_1.json"
    : false;
if (skipReplay) {
  console.log(`# venus_raid_1 replay skipped: ${skipReplay}`);
}

function sourceFiles(dir) {
  const out = [];
  for (const entry of readdirSync(dir, { withFileTypes: true })) {
    const path = join(dir, entry.name);
    if (entry.isDirectory()) out.push(...sourceFiles(path));
    else if (/\.(es|esp|esu|bs)$/.test(entry.name)) out.push(path);
  }
  return out;
}

describe("the Vault of Glass script folder", () => {
  it("carries the licence header in every script", () => {
    const files = sourceFiles(FOLDER);
    assert.ok(files.length >= 25, "the folder has its scripts");
    for (const path of files) {
      const head = readFileSync(path, "utf8").split("\n", 2);
      assert.match(head[0], /^# SPDX-FileCopyrightText: /, path);
      assert.equal(head[1], "# SPDX-License-Identifier: GPL-2.0-or-later", path);
    }
  });

  it("is what D1_SCRIPTS_DIR_FOR=venus_raid_1=<folder> names", () => {
    assert.equal(scriptsDirFromEnv({ D1_SCRIPTS_DIR_FOR: `venus_raid_1=${FOLDER}` }, "venus_raid_1"), FOLDER);
    assert.ok(existsSync(join(FOLDER, "es/venus_raid_1/venus_raid_1.es")));
  });

  it("compiles with no errors and starts activity venus_raid_1 with ten phases in order", { skip: skipCompile }, async () => {
    const bs = await loadBullshcript();
    const scripts = ScriptSet.fromDir(bs.api, FOLDER);
    const activity = scripts.activity("venus_raid_1");
    assert.ok(activity, "a script starts venus_raid_1");
    assert.deepEqual(activity.phases.map((p) => [p.name, p.slice]), PHASES);
    assert.equal(activity.start.startSlice, "warp_ruins", "the raid starts in warp_ruins (slice set 224), as the content and the capture say");
    assert.equal(activity.missions.length, 10);
    const errors = [...scripts.errorsByPath].flatMap(([path, list]) => list.map((e) => `${path}:${e}`));
    assert.deepEqual(errors, []);
    for (const [name, group] of Object.entries(ENCOUNTERS)) {
      assert.equal(bs.api.fnv1(name) >>> 0, group, `${name} is fnv1 of its bundle's group id`);
      assert.ok(existsSync(join(FOLDER, `es/venus_raid_1/venus_raid_1/${name}.es`)), `${name}.es is the encounter's script`);
    }
  });
});


// Every row-typed member the folder declares, with the names the host looks them up
// by (a phase's members under the phase row's name, a class instance's under its
// own name, an array element as name[i]), must be a row of its bundle with the row
// type of its native type. The replay's own check (unresolved bindings) only sees
// the members a run touches.
function declaredMembersProblems(bs, scripts, activity, content) {
  const types = types56578(bs.api.ActivityBundleItemType);
  const byGroup = new Map(content.bundles.map((b) => [b.bundle >>> 0, b]));
  const classByName = new Map();
  for (const f of scripts.files) {
    const decl = scripts.schemaOf(f.path);
    if (decl?.name) classByName.set(decl.name, f.path);
  }
  const problems = [];
  let checked = 0;
  const expand = (path, prefix, rows, where) => {
    for (const m of scripts.schemaOf(path).members ?? []) {
      if (["method", "thread", "int", "bool", "real", "handle"].includes(m.kind)) continue;
      if (/^(objective_timer|command_script|c_command_script|incident_listener)$/.test(m.type)) continue; // the scripts' own, no row
      const arr = /^static_array<\s*(\w+)\s*,\s*(\d+)\s*>$/.exec(m.type);
      const type = arr ? arr[1] : m.type;
      for (let i = 0; i < (arr ? Number(arr[2]) : 1); i++) {
        const name = `${prefix}${m.name}${arr ? `[${i}]` : ""}`;
        if (classByName.has(type)) {
          expand(classByName.get(type), `${name}.`, rows, where);
          continue;
        }
        const want = NATIVE_ROW_TYPE[type] ? types[NATIVE_ROW_TYPE[type]] : undefined;
        if (want === undefined) {
          problems.push(`${where}: ${name} has the type ${type}, which has no row type`);
          continue;
        }
        checked += 1;
        const row = rows.get(name);
        if (!row) problems.push(`${where}: ${name} (${type}) is not a row`);
        else if (row.typeId !== want) problems.push(`${where}: ${name} is a ${type} but the row's type is ${row.typeId}`);
      }
    }
  };
  const root = byGroup.get(0x43e66b43);
  const rootRows = new Map(root.rows.map((r) => [r.name, r]));
  for (const m of scripts.schemaOf(activity.root).members.filter((x) => x.kind === "class_instance")) {
    expand(classByName.get(m.type), `${m.name}.`, rootRows, `phase ${m.name}`);
  }
  for (const f of scripts.files) {
    const decl = scripts.schemaOf(f.path);
    if (decl?.activityBundleName === undefined || f.path === activity.root) continue;
    const bundle = byGroup.get(decl.activityBundleName >>> 0);
    if (!bundle) {
      problems.push(`${f.path}: its bundle is not in the content`);
      continue;
    }
    expand(f.path, "", new Map(bundle.rows.map((r) => [r.name, r])), f.path.split("/").pop());
  }
  return { checked, problems };
}

describe("the Vault of Glass replay on the content export", { skip: skipReplay }, () => {
  it("binds every declared member to a row of its bundle, with the row's type", async () => {
    const bs = await loadBullshcript();
    const scripts = ScriptSet.fromDir(bs.api, FOLDER);
    const { checked, problems } = declaredMembersProblems(bs, scripts, scripts.activity("venus_raid_1"), readBundlesFile(bundlesFile));
    assert.ok(checked > 500, `the folder declares many members (${checked})`);
    assert.deepEqual(problems, []);
  });

  it("binds to the content's rows, and only the world's group needs a binder", async () => {
    const bs = await loadBullshcript();
    const bundles = readBundlesFile(bundlesFile);
    const hashOf = new Map((bundles.slices ?? []).map((s) => [s.region_hash >>> 0, s.slice_set]));
    for (const [name, set] of Object.entries(REGIONS)) {
      assert.equal(hashOf.get(bs.api.fnv1(name) >>> 0), set, `${name} is the region of slice set ${set}`);
    }
    const { notes, scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, FOLDER), bundles);
    assert.deepEqual(notes, ["synthesised a lifetime binder for bundle 0x4786c0e0"]);
    const session = await ActivitySession.create({
      activity: "venus_raid_1", bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex: 0, scripts,
    });
    const loaded = session.loaded();
    assert.equal(loaded.stand_in, false, "on the content's own rows");
    assert.deepEqual(loaded.compile_errors, []);
    const messages = [...session.handle({ type: "start" }), ...session.handle({ key: "0", type: "player_spawned" })];
    assert.deepEqual(messages.find((m) => m.type === "ready").unresolved, [], "every member binds to a row of the content");
  });

  // The lab assist cannot play it any more (somebody has to win a plate back, break a shield, carry a relic home), so a made-up client
  // and party do (venus_raid_1_client.mjs, venus_raid_1_parties.mjs). The party is dead once in the Oracles.
  it("is played to its end by a made-up party, through a wipe", async () => {
    const { World } = await import("./venus_raid_1_client.mjs");
    const P = await import("./venus_raid_1_parties.mjs");
    const w = new World({ file: bundlesFile, seed: 1 });
    const stats = {};
    const parts = [
      P.opening({ stats }), P.corridor(), P.conflux({ kps: 0.9 }), P.oracles(), P.templar(), P.gorgons({ how: "kill" }), P.jump(),
      P.gatekeepers(), P.atheon({ miss: 0.05 }),
    ];
    const phases = [];
    let since = 0;
    let dead = false;
    const party = (world) => {
      if (world.phase !== phases.at(-1)) { phases.push(world.phase); since = world.now; }
      if (!dead && world.phase === "bridge_phase02" && world.now - since === 600) dead = world.dead = true;
      for (const part of parts) part(world);
      world.openChests();
    };
    await w.start(0);
    await w.run(LIMIT_SECONDS, party, (world) => world.complete || world.errors.length > 0 || world.wiped > 9);
    assert.deepEqual(w.errors, [], "no script thread failed");
    assert.ok(w.complete, `activity_complete (phase ${w.phase}, ${w.wiped} wipes, at ${w.now / 10} s)`);
    assert.deepEqual(phases, PHASES.map(([name]) => name), "the ten phases, once each, in order");
    assert.ok(w.wiped >= 1, "the wipe was played through");
    assert.ok(stats.lost >= 1, "the Vex took a plate, and it was won back");
    const line = (what, text) => w.lines.findIndex((l) => l.includes(` ${what} `) && l.includes(text));
    const laser = line("venus_raid_warp_ruins_tower.o_laser", "DEV 1.00");
    const gate = line("vex_infinity_portal_gate", "DEV 1.00");
    assert.ok(laser >= 0 && laser < gate, `the laser first, then the gate opens (${laser}, ${gate})`);
  });

  // A lost Conflux is the party's death. Where no hard wipe follows (D1_AH_HARD_WIPE empty: the dead respawn by themselves) its fight must
  // begin again, not stand still, and not go on as if it had been held.
  for (const [who, phase, party, block] of [
    ["a Conflux of the Well", "bridge_phase01", (P, stats) => P.conflux({ kps: 0.9, lose: true, stats }), "venus_raid_defense_center.o_vex_block"],
    ["the Gatekeepers' Conflux", "throne_phase01", (P, stats) => P.gatekeepers({ lose: true, stats }), "final_pillar.o_vex_block"],
  ]) {
    it(`goes on after ${who} was lost and nothing wiped the party`, async () => {
      const { World } = await import("./venus_raid_1_client.mjs");
      const P = await import("./venus_raid_1_parties.mjs");
      const w = new World({ file: bundlesFile, seed: 1 });
      w.wipeOff = true;
      const stats = {};
      const part = party(P, stats);
      let started;
      await w.start(PHASES.findIndex(([name]) => name === phase));
      const done = await w.run(1500, (world) => { if (world.phase === phase) started ??= world.now; part(world); }, (world) => (started !== undefined && world.phase !== phase) || world.errors.length > 0);
      assert.deepEqual(w.errors, []);
      assert.ok(done, `the fight was won in the end (phase ${w.phase}, at ${w.now / 10} s)`);
      assert.deepEqual([w.wiped, stats.lost], [0, 1]);
      const at = (what, text, from = 0) => w.lines.findIndex((l, i) => i >= from && l.includes(` ${what} `) && l.includes(text));
      const blast = at("ho_blast", "every player");
      assert.ok(blast > 0 && at(block, "DEV 0.10", blast) > blast, "the Conflux is to be held again after the blast");
    });
  }

  // A boss the game takes 45 s to put there: his row has no unit yet, and the fight must not go on as if he were beaten.
  for (const [who, member, phase, party, after] of [
    ["the Templar", "sq_ultra_hydra__boss", "bridge_phase03", (P) => P.templar({ need: 20 }), (w) => w.phase !== "bridge_phase03"],
    ["the first Gatekeeper", "sq_present_hydra__hydra", "throne_phase01", (P) => P.gatekeepers(), (w) => (w.up("past_pillar.o_altar")?.dev ?? 0) > 0.05],
    ["Atheon", "sq_ultra_minotaur__boss", "throne_phase02", (P) => P.atheon({ need: 20 }), (w) => w.complete],
  ]) {
    it(`does not take ${who} for dead when he is slow to appear`, async () => {
      const { World } = await import("./venus_raid_1_client.mjs");
      const P = await import("./venus_raid_1_parties.mjs");
      const w = new World({ file: bundlesFile, seed: 1 });
      w.late = { [member]: 45 };
      const part = party(P);
      let started;
      await w.start(PHASES.findIndex(([name]) => name === phase));
      const done = await w.run(1500, (world) => { if (world.phase === phase) started ??= world.now; part(world); }, (world) => (started !== undefined && after(world)) || world.errors.length > 0 || world.wiped > 2);
      assert.deepEqual(w.errors, []);
      assert.ok(done && after(w), `the fight went on (phase ${w.phase}, ${w.wiped} wipes, at ${w.now / 10} s)`);
      const at = (text) => w.lines.findIndex((l) => l.includes(` ${member} `) && l.includes(text));
      assert.ok(at("(appears)") > 0 && at("(dead)") > at("(appears)"), `only after he came and was killed (line ${at("(appears)")}, ${at("(dead)")})`);
    });
  }
});
