// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The generated story missions open their route doors and gates (stand-ins, ours: the trigger is not in the rows): the
// Wakening (act_moon_m7_selection), Shrine of Oryx (act_moon_m6_reactor) and Chamber of Night (act_moon_m5_strength).
// Each encounter with doors has an open_doors() that creates every door and then sets device position 1 (never before the
// create), and the first phase that lists the encounter calls it right after its first announce(). The script text tests need
// nothing private; the replays need the content export (D1_BUNDLES_DIR) and skip without it. Offline: the host's object
// rows in a script replay with the lab assist. Nothing here says a door opens in game.

import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";
import { AT_AREA, AT_REST } from "../tools/strike-gen/recorded_data.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
const SCRIPTS = resolve(HERE, "../../../ps4/scripts/56578");
// made and opened as the mission starts (make_area), as a recording of the original has them from the area load
const openFromStart = (w, d) => AT_AREA.some(([world, , , open]) => world === w && open.split(" ").includes(d));
const esDir = (w) => join(SCRIPTS, w, "es", w, w);
const read = (w, f) => readFileSync(join(esDir(w), f), "utf8");

const WK = "act_moon_m7_selection";
const OR = "act_moon_m6_reactor";
const CN = "act_moon_m5_strength";

// world -> encounter -> [the doors it opens, the phase file that calls open_doors]
const EXPECT = [
  [WK, "enc_launchtubes_m7", ["o_gate_intro", "o_gate_blocker", "o_gate_exit"], `${WK}_mission1.esp`],
  [WK, "enc_strength_m7", ["o_gate_intro", "o_gate_selection", "o_gate_selection_b", "o_gate_rush"], `${WK}_mission2.esp`],
  [OR, "enc_uppercitadel_m6", ["o_door"], `${OR}_mission2.esp`],
  [CN, "enc_strength_m5", ["o_gate_rush", "o_gate_intro", "o_gate_selection", "o_gate_selection_b"], `${CN}_mission6.esp`],
];

describe("script text", () => {
  for (const [world, enc, doors, phase] of EXPECT) {
    it(`${enc} creates each door, then opens it, labelled a stand-in`, () => {
      const t = read(world, `${enc}.es`);
      assert.match(t, /# stand-in \(ours\): opened when the area's objective starts; the trigger is not in the rows\ndef open_doors\(\):/);
      const body = t.slice(t.indexOf("def open_doors():"));
      for (const d of doors) {
        const c = body.indexOf(`${d}.create()`), p = body.indexOf(`${d}.set_device_position(1)`);
        // a gate the recording of the original never moves is made only
        if (AT_REST[`${world}/${enc}`]?.split(" ").includes(d)) assert.ok(c >= 0 && p < 0, `${d}: created, never ordered`);
        else if (openFromStart(world, d) && t.includes("def make_area():")) assert.ok(p >= 0 && body.split(/\ndef |\nscript /)[0].indexOf(`${d}.create()`) < 0, `${d}: made at the start only`);
        else assert.ok(c >= 0 && p > c, `${d}: create, then position 1`);
        assert.match(t, new RegExp(`^object ${d}$`, "m"));
      }
    });
    it(`${phase} calls ${enc}.open_doors() right after the first announce()`, () => {
      const t = read(world, phase);
      assert.match(t, new RegExp(`\\.announce\\(\\)\\n    ${enc}\\.open_doors\\(\\)  # stand-in \\(ours\\)`));
      assert.equal(t.split(`${enc}.open_doors()`).length, 2, "called once");
    });
  }
  it("Chamber of Night creates its four gates at the start and moves each at a step of the chamber script (test/chamber_of_night.test.mjs has the steps)", () => {
    const t = read(CN, "bundle_d53aaa20.es");
    let at = -1;
    for (const g of ["rush", "intro", "selection", "swords"]) {
      const c = t.indexOf(`o_gate_${g}.create()`);
      assert.ok(c > at || g === "rush", `o_gate_${g} created`);
      assert.match(t, new RegExp(`o_gate_${g}\\.set_device_position\\(1\\)`));
      // the rush gate's move is a def of its own (open_rush_gate), written above the script that creates it
      assert.ok(g === "rush" || t.indexOf(`o_gate_${g}.set_device_position(1)`) > c, `${g}: created, then moved`);
    }
    assert.ok(!t.includes("def open_doors"), "the chamber's gates are not opened a second time by the generic stand-in");
    const s = read(CN, `${CN}_mission7.esp`);
    assert.ok(s.includes("sleep_until(bundle_d53aaa20.all_waves_done())"), "the jammer waits for the waves");
    assert.ok(!s.includes("later_cleared"));
  });
  it("no door is opened before it is created", () => {
    for (const [world, enc] of EXPECT) {
      const t = read(world, `${enc}.es`);
      for (const m of t.matchAll(/^ +(o_\w+)\.set_device_position\(1\)/gm)) {
        assert.ok(openFromStart(world, m[1]) || t.lastIndexOf(`${m[1]}.create()`, m.index) >= 0, `${m[1]} created first`);
      }
    }
  });
});

// Doors the recordings show standing shut: created as the phase starts, opened at the step of the recorded opening (a line of the
// phase or encounter script), and never shut again.
const LATE = [
  [OR, `${OR}_mission3.esp`, "enc_wisdom_m6.shut_doors()", "sp_objective_exit.announce()", "enc_wisdom_m6.open_doors()"],
  [OR, `${OR}_mission4.esp`, "enc_reactor_m6.shut_doors()"],
  [OR, `${OR}_mission5.esp`, "sp_objective_boss.announce()", "enc_reactor_m6.open_doors()"],
  ["act_moon_m3_lowercitadel", "act_moon_m3_lowercitadel_mission3.esp", "enc_strength_m3.shut_way()", "enc_strength_m3.begin_kill()"],
  ["cosmo_portal_2", "cosmo_portal_2_mission6.esp", "obj_r1_s2_strike2_phase05_m1.announce()", "dome_open = true"],
];

describe("doors that open later", () => {
  for (const [world, file, ...steps] of LATE) {
    it(`${file}: ${steps.join(", ")}`, () => {
      const t = read(world, file);
      const at = steps.map((s) => t.indexOf(`    ${s}`));
      assert.ok(at.every((i, n) => i >= 0 && (n === 0 || i > at[n - 1])), `in order: ${at}`);
    });
  }
  it("cosmo_portal_2's root creates its three doors shut and moves them only once phase05 or phase06 says so", () => {
    const t = readFileSync(join(SCRIPTS, "cosmo_portal_2/es/cosmo_portal_2/cosmo_portal_2.es"), "utf8");
    assert.equal(t.match(/\.create\(\)/g).length, 3);
    assert.ok(t.indexOf("set_device_position") > t.indexOf("sleep_until(phase05.dome_open or phase06.dome_open)"));
  });
});

// The bunker door of Siege of the Warmind: made shut and opened as the way to the hall starts.
describe("Siege of the Warmind's bunker door", () => {
  it("is created, then opened, in phase_rasputin_intro", () => {
    const W = "act_cosmo_m6_rasputin";
    assert.match(read(W, "bundle_bc9a36c7.es"), /def open_doors\(\):\n    o_door\.create\(\)\n    o_door\.set_device_position\(1\)/);
    assert.match(read(W, `${W}_mission2.esp`), /\.announce\(\)\n    bundle_bc9a36c7\.open_doors\(\)|bundle_bc9a36c7\.open_doors\(\)  # /);
  });
});

const skip = bundlesPathFor(WK, process.env) ? false : "no content export (set D1_BUNDLES_DIR)";
if (skip) console.log(`# skipped: ${skip}`);

async function deviceWrites(world, seconds) {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesPathFor(world, process.env));
  const synth = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, world)), bundles);
  const session = await ActivitySession.create({
    activity: world,
    assist: { kinds: new Set(["squad", "trigger", "interactable", "cinematic", "ready"]), seconds: 20 }, // ours
    bs,
    bundles,
    emit: () => undefined,
    incidents: IncidentTable.load(),
    phaseIndex: 0,
    scripts: synth.scripts,
  });
  const out = [...session.handle({ type: "start" }), ...session.handle({ key: "0", type: "player_spawned" })];
  // Chamber of Night's ogre is a boss: its wait needs the client to have reported it alive (was_reported_alive(), which no assist override
  // answers), so this replay sends that one report as the client would, once the ogre is placed.
  const ogre = world === CN ? bundles.bundles.flatMap(({ bundle, rows }) => rows.filter((r) => r.name === "sq_minibosses").map((r) => ({ bundle, typeIndex: r.typeIndex })))[0] : undefined;
  let ogreReported = ogre === undefined;
  for (let tick = 1; tick <= seconds * session.tickHz; tick++) {
    const got = session.handle({ now: tick, type: "tick" });
    out.push(...got);
    if (!ogreReported && got.some((m) => m.type === "rows" && m.changes.some((c) => c.kind === "squad" && c.item.bundle >>> 0 === ogre.bundle >>> 0 && c.item.typeIndex === ogre.typeIndex && c.state.bodies > 0))) {
      ogreReported = true;
      out.push(...session.handle({ type: "squad_alive", bundle: ogre.bundle, type_index: ogre.typeIndex, count: 1 }));
    }
  }
  const keys = new Set();
  for (const m of out) {
    if (m.type !== "rows") continue;
    for (const c of m.changes) if (c.kind === "object" && c.state?.device?.position === 1) keys.add(`${c.item.bundle}:${c.item.typeIndex}`);
  }
  return { keys, complete: out.some((m) => m.type === "activity_complete") };
}

describe("doors on the content export", { skip }, () => {
  for (const [world, n] of [[WK, 4], [OR, 3], [CN, 8]]) {
    it(`${world} sends device position 1 for at least ${n} distinct door objects and still completes`, async () => {
      const { keys, complete } = await deviceWrites(world, 1500);
      assert.ok(keys.size >= n, `${keys.size} door objects at position 1`);
      assert.ok(complete, "activity_complete");
    });
  }
});
