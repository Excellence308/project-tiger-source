// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The generated story missions point their squads at the AI objective of their encounter bundle (stand-in, ours): the Wakening
// (act_moon_m7_selection), Shrine of Oryx (act_moon_m6_reactor) and Chamber of Night (act_moon_m5_strength). A bundle with exactly
// one AI objective (kind 3, no '.', not a phase's pf_ row) declares it and arm_squad(sq) calls sq.set_objective(<it>); place_group
// and place_arrays call arm_squad(sq) before sq.place(). A bundle with none or several gets `pass`. A squad whose name (without
// sq_ and any [i]) is the FNV-1 of exactly one task name of that objective is given that task before it is placed (ours, name
// match). Script text tests need nothing private; the export checks need D1_BUNDLES_DIR and skip without it. Offline only.

import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { Enc, World } from "../tools/strike-gen/lib.mjs";
import { fnv1 } from "../tools/strike-gen/h.mjs";
import { bundlesPathFor } from "../src/session.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
const SCRIPTS = resolve(HERE, "../../../ps4/scripts/56578");
const read = (w, f) => readFileSync(join(SCRIPTS, w, "es", w, w, f), "utf8");

const WK = "act_moon_m7_selection";
const OR = "act_moon_m6_reactor";
const CN = "act_moon_m5_strength";

// world, encounter file, its one objective (null: none or several)
// The fourth column: the encounter's squads are tracked by the shared squad wait (carry.mjs), so each is marked for it before it is placed
// (carry_mark). `false`: none of the encounter's squads has a member archetype in the export (a drop or a prefab ship), the wait on them
// stays the plain count and nothing is marked.
const CASES = [
  [WK, "enc_launchtubes_m7.es", "obj_launchtubes_m7", false],
  [WK, "enc_strength_m7.es", "obj_strength_m7", false],
  [WK, "enc_selection_m7.es", null], // obj_selection_m7 and obj_selection_m7_boss
  [OR, "enc_uppercitadel_m6.es", "obj_uppercitadel_m6"],
  [OR, "enc_wisdom_m6.es", "obj_wisdom_m6", false], // no kill there is waited on
  [OR, "enc_reactor_m6.es", "obj_reactor_m6"],
  [OR, "enc_lowercitadel_amb1.es", "obj_lowercitadel_amb1"], // the Wisdom wave is waited on through the shared wait
  [CN, "enc_strength_m5.es", "obj_strength_m5", false], // the reference's own tasks and no kill waited on
];

describe("script text", () => {
  for (const [world, file, obj, kit = true] of CASES) {
    it(`${file} ${obj ? `points squads at ${obj}` : "arms nothing (no single objective)"}`, () => {
      const t = read(world, file);
      const mark = (n) => (kit ? `carry_mark\\(sq\\)\\n {${n}}` : "");
      assert.match(t, new RegExp(`def place_group\\(squads\\):\\n {4}for sq in squads:\\n {8}arm_squad\\(sq\\)\\n {8}${mark(8)}sq\\.place\\(\\)`));
      assert.match(t, new RegExp(`def place_arrays\\(groups\\):\\n {4}for group in groups:\\n {8}for sq in group:\\n {12}arm_squad\\(sq\\)\\n {12}${mark(12)}sq\\.place\\(\\)`));
      assert.equal(/carry_mark\(sq\)/.test(t), kit, kit ? "carry_mark is emitted" : "nothing is marked");
      if (obj) {
        assert.match(t, new RegExp(`^objective ${obj}$`, "m"));
        assert.match(t, new RegExp(`def arm_squad\\(sq\\):\\n {4}sq\\.set_objective\\(${obj}\\)\\n`));
      } else {
        assert.match(t, /def arm_squad\(sq\):\n {4}pass\n/);
        assert.ok(!/^objective /m.test(t));
      }
    });
  }
  it("the Wakening hangs the launch tubes encounter on the first phase (the goto to the launch tubes), not on the selection phase", () => {
    const p = read(WK, `${WK}_mission1.esp`);
    assert.match(p, /encounter_handle enc_launchtubes_m7/);
    assert.ok(p.indexOf("enc_launchtubes_m7.begin_tubes()") > 0);
    assert.ok(p.indexOf("enc_launchtubes_m7.begin_tubes()") < p.indexOf("sleep_until(sp_objective_goto.reached())"));
    assert.doesNotMatch(read(WK, `${WK}_mission2.esp`), /^(encounter_handle enc_launchtubes_m7|\s+enc_launchtubes_m7\.)/m);
    const t = read(WK, "enc_launchtubes_m7.es");
    assert.match(t, /@activity_bundle\(0x52f0f353\)/);
    assert.ok(t.indexOf("pt_bowl.is_triggered()") < t.indexOf("pt_tube.is_triggered()") && t.indexOf("pt_tube.is_triggered()") < t.indexOf("pt_floor.is_triggered()"));
    for (const g of ["bowl", "tube", "floor"]) assert.match(t, new RegExp(`place_squads\\(\\[sq_${g}_`));
  });
  it("Shrine of Oryx hangs the Lower Citadel ambush on the Wisdom phase (the capture has slice 40 there)", () => {
    const p = read(OR, `${OR}_mission3.esp`);
    assert.match(p, /encounter_handle enc_lowercitadel_amb1/);
    assert.match(p, /enc_lowercitadel_amb1\.begin_wisdom_side\(\)/);
  });
  it("a task is set after the objective and before the place, labelled ours (name match)", () => {
    const t = read(OR, "enc_reactor_m6.es");
    assert.match(t, /arm_squad\(sq_foyer_knight\)\n {4}sq_foyer_knight\.set_task\("0x[0-9A-F]{8}"\)  # ours \(name match\)\n {4}sq_foyer_knight\.place\(\)/);
  });
});

const skip = bundlesPathFor(WK, process.env) ? false : "no content export (set D1_BUNDLES_DIR)";
if (skip) console.log(`# skipped: ${skip}`);

describe("tasks against the content export", { skip }, () => {
  it("every set_task literal is a task name of the encounter's objective, and is the FNV-1 of the squad's stem", () => {
    let checked = 0;
    for (const [world, file, obj, kit = true] of CASES) {
      if (!obj) continue;
      const bundle = file.replace(/\.es$/, "");
      const w = new World(world);
      const enc = new Enc(w, bundle);
      const row = enc.rows.rows.find((r) => r.name === obj);
      assert.ok(row, `${obj} is a row of ${bundle}`);
      const names = new Set((row.tasks ?? []).map((t) => (t.name >>> 0).toString(16).toUpperCase().padStart(8, "0")));
      const t = read(world, file);
      for (const m of t.matchAll(/^ *(?:sq|(\w+))\.set_task\("0x([0-9A-F]{8})"\)(.*)$/gm)) {
        assert.ok(names.has(m[2]), `${file}: ${m[2]} is a task of ${obj}`);
        // only the stand-in's own choice is the name match; a task the 56578 reference names is the reference's
        if (m[1] && m[3].includes("name match")) {
          const stem = m[1].replace(/\[\d+\]$/, "").replace(/^sq_/, "");
          assert.equal((fnv1(stem) >>> 0).toString(16).toUpperCase().padStart(8, "0"), m[2], `${m[1]} matches by name`);
        }
        checked++;
      }
    }
    assert.ok(checked > 0, "at least one task is set");
  });
  it("an override that is not a task of the objective throws at build time", () => {
    const enc = new Enc(new World(OR), "enc_reactor_m6");
    enc.taskOverrides = { sq_foyer_knight: 0x12345678 };
    enc.sq("sq_foyer_knight");
    assert.throws(() => enc.F("sq_foyer_knight"), /not a task of obj_reactor_m6/);
  });
  it("an export without task data sets no task", () => {
    const enc = new Enc(new World(OR), "enc_reactor_m6");
    enc.sq("sq_foyer_knight");
    enc.objective();
    enc._objective = { ...enc._objective, tasks: undefined };
    assert.equal(enc.taskOf("sq_foyer_knight"), null);
  });
});
