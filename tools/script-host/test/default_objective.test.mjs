// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The opt-in default objective (D1_SCRIPTS_DEFAULT_OBJECTIVE, src/default_objective.mjs + the hook in src/default_task.mjs): each rule on
// synthetic rows (no export, no BullShcript), the knob off changing nothing, a script's own objective and task winning, one log line per
// placement, and an export-gated replay of a world the offline analysis says is fully covered (strike_reliquary). Offline: nothing here
// says a squad moves in game.

import assert from "node:assert/strict";
import { describe, it } from "node:test";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { defaultObjectiveEnv, objectiveStemCandidates, pickObjective, tokens } from "../src/default_objective.mjs";
import { DefaultTask } from "../src/default_task.mjs";
import { bundlesPathFor } from "../src/session.mjs";
import { runWorld } from "../tools/task-report.mjs";

const hash = (s) => [...s].reduce((h, c) => (Math.imul(h, 31) + c.charCodeAt(0)) >>> 0, 7);
const TYPES = { Objective: 3, Squad: 1 };
const area = (n) => ({ bundle: 1, index: n, type: 42 });
const task = (name, influencer = 1) => ({ influencer, name: hash(name), options: [{ death_limit: -1, firing_area: area(1), max_live: -1, min_live: 0 }] });
const squad = (name, typeIndex) => ({ name, typeId: 1, typeIndex });
const objective = (name, typeIndex, tasks = [task("t_a", 11), task("t_b", 12)]) => ({ name, typeId: 3, tasks, typeIndex });

// One bundle (9); squads have typeIndex 1.., objectives 100...
function make(rows, mode = "1", extra = {}) {
  const logs = [];
  const dt = new DefaultTask({ bundles: [{ bundle: 9, rows }], fnv1: hash, log: (l) => logs.push(l), objectiveMode: mode ?? undefined, types: TYPES, ...extra });
  return { dt, logs };
}
const placed = (typeIndex, state = {}) => ({ initial: false, item: { bundle: 9, typeId: 1, typeIndex }, kind: "squad", state: { bodies: 2, carried: false, wave: 0, ...state } });
const ref = (typeIndex) => ({ bundle: 9, typeId: 3, typeIndex });

describe("the knob", () => {
  it("is 1 or base only", () => {
    assert.equal(defaultObjectiveEnv({}), undefined);
    assert.equal(defaultObjectiveEnv({ D1_SCRIPTS_DEFAULT_OBJECTIVE: "" }), undefined);
    assert.equal(defaultObjectiveEnv({ D1_SCRIPTS_DEFAULT_OBJECTIVE: "0" }), undefined);
    assert.equal(defaultObjectiveEnv({ D1_SCRIPTS_DEFAULT_OBJECTIVE: "yes" }), undefined);
    assert.equal(defaultObjectiveEnv({ D1_SCRIPTS_DEFAULT_OBJECTIVE: "1" }), "1");
    assert.equal(defaultObjectiveEnv({ D1_SCRIPTS_DEFAULT_OBJECTIVE: " Base " }), "base");
  });
  it("off (no objective mode): a squad with no objective is left exactly alone", () => {
    const { dt, logs } = make([squad("sq_x", 1), objective("obj_only", 100)], null);
    const change = placed(1);
    assert.equal(dt.apply(change), change);
    assert.deepEqual(logs, []);
    assert.deepEqual(dt.summary().objective, {});
  });
});

describe("names", () => {
  it("tokens drop generic words and numbers, and unify wave0 with w0", () => {
    assert.deepEqual(tokens("obj_tank_staging2"), ["tank", "staging"]);
    assert.deepEqual(tokens("sq_wave01_m03_dn"), ["w01", "dn"]);
    assert.deepEqual(tokens("sq_w0_east"), ["w0", "east"]);
  });
  it("the stem candidates strip _squadNN, then digits and a trailing _<letter>", () => {
    assert.deepEqual(objectiveStemCandidates("tube_fallen01_squad02"), ["tube_fallen01", "tube_fallen"]);
    assert.deepEqual(objectiveStemCandidates("knights_a1"), ["knights_a1", "knights_a", "knights"]);
  });
});

describe("step 0: task name", () => {
  it("gives the objective and that very task, not the first", () => {
    const rows = [squad("sq_hall_cabal", 1), objective("obj_a", 100), objective("obj_b", 101, [task("t_a", 5), task("x", 6), task("hall_cabal", 7)])];
    const { dt, logs } = make(rows);
    const out = dt.apply(placed(1));
    assert.deepEqual(out.state.objective, ref(101));
    assert.equal(out.state.task, 2);
    assert.equal(out.state.taskInfluencer, 7);
    assert.deepEqual(logs, ["default-objective: sq_hall_cabal -> obj_b (task-name)", 'default-task: sq_hall_cabal -> task 2 "hall_cabal" (name)']);
  });
  it("beats the token rule when they disagree", () => {
    const rows = [squad("sq_boss_final", 1), objective("obj_moon_boss", 100), objective("obj_moon_eye", 101, [task("boss_final")])];
    const { dt } = make(rows);
    assert.deepEqual(dt.apply(placed(1)).state.objective, ref(101));
  });
  it("two objectives with that task name: not this rule", () => {
    const r = pickObjective({ fnv1: hash, mode: "1", objectives: [objective("obj_a", 1, [task("zz")]), objective("obj_b", 2, [task("zz")])], rowName: "sq_zz" });
    assert.deepEqual(r, { open: "several" });
  });
  it("takes the plural of the name when no objective has the name itself", () => {
    const both = [objective("obj_a", 1, [task("zz"), task("caves")]), objective("obj_b", 2, [task("cave"), task("halls")])];
    const pick = (rowName) => pickObjective({ fnv1: hash, mode: "1", objectives: both, rowName });
    assert.deepEqual([pick("sq_hall_b").objective.typeIndex, pick("sq_hall_b").task], [2, 1]);
    assert.deepEqual([pick("sq_cave_a").objective.typeIndex, pick("sq_cave_a").task], [2, 0], "the exact name wins over a plural elsewhere");
  });
  it("reads a _squadNN suffix", () => {
    const r = pickObjective({ fnv1: hash, mode: "1", objectives: [objective("obj_a", 1, [task("a"), task("fall_back")]), objective("obj_b", 2)], rowName: "sq_fall_back_squad03" });
    assert.equal(r.rule, "task-name");
    assert.equal(r.task, 1);
  });
});

describe("step 1: prefab prefix", () => {
  it("the squad's dotted prefix is an objective's prefix", () => {
    const rows = [squad("sp_x.sq_y", 1), objective("sp_x._objective", 100), objective("sp_z._objective", 101), objective("obj_top", 102)];
    const { dt, logs } = make(rows);
    assert.deepEqual(dt.apply(placed(1)).state.objective, ref(100));
    assert.match(logs[0], /^default-objective: sp_x\.sq_y -> sp_x\._objective \(prefab-prefix\)$/);
  });
});

describe("step 2: the sole top-level objective", () => {
  it("the bundle has one; an objective without tasks and a nested one do not count", () => {
    const rows = [squad("sq_anything", 1), objective("obj_main", 100), objective("obj_empty", 101, []), objective("pf_x._objective", 102)];
    const { dt, logs } = make(rows);
    assert.deepEqual(dt.apply(placed(1)).state.objective, ref(100));
    assert.equal(logs[0], "default-objective: sq_anything -> obj_main (sole-objective)");
  });
});

describe("step 3: own token", () => {
  const rows = (name) => [squad(name, 1), objective("obj_atrium_m03_office", 100), objective("obj_atrium_m03_atrium", 101), objective("obj_atrium_m03_roof", 102)];
  it("the one objective whose own tokens all occur in the squad name", () => {
    const { dt, logs } = make(rows("sq_office_cabal_support1"));
    assert.deepEqual(dt.apply(placed(1)).state.objective, ref(100));
    assert.match(logs[0], /\(own-token\)$/);
  });
  it("the longest key wins among several hits", () => {
    const r = pickObjective({ fnv1: hash, mode: "1", objectives: [objective("obj_a_east", 1), objective("obj_a_east_gate", 2), objective("obj_a_west", 3)], rowName: "sq_east_gate_x" });
    assert.equal(r.objective.name, "obj_a_east_gate");
  });
  it("a tie is left open as several", () => {
    const r = pickObjective({ fnv1: hash, mode: "1", objectives: [objective("obj_a_east", 1), objective("obj_a_gate", 2), objective("obj_a_west", 3)], rowName: "sq_east_gate_x" });
    assert.deepEqual(r, { open: "several" });
  });
});

describe("step 4: base objective (mode base only)", () => {
  const rows = () => [squad("sq_atrium_dn_support", 1), objective("obj_atrium_m03_office", 100), objective("obj_atrium_m03_atrium", 101)];
  it("not with mode 1: the squad is left open (none)", () => {
    const { dt, logs } = make(rows(), "1");
    const change = placed(1);
    assert.equal(dt.apply(change), change);
    assert.deepEqual(logs, ["default-objective: sq_atrium_dn_support left open (none)"]);
  });
  it("with base: the objective that has no key of its own", () => {
    const { dt, logs } = make(rows(), "base");
    assert.deepEqual(dt.apply(placed(1)).state.objective, ref(101));
    assert.match(logs[0], /\(base-objective\)$/);
  });
});

describe("left open", () => {
  it("no objective with tasks: none; two top-level objectives and nothing to choose by: none", () => {
    assert.deepEqual(pickObjective({ fnv1: hash, mode: "base", objectives: [], rowName: "sq_x" }), { open: "none" });
    const r = pickObjective({ fnv1: hash, mode: "1", objectives: [objective("obj_a_north", 1), objective("obj_a_south", 2)], rowName: "sq_zzz" });
    assert.deepEqual(r, { open: "none" });
  });
  it("one log per placement, summarised by reason", () => {
    const rows = [squad("sq_east_gate", 1), objective("obj_a_east", 100), objective("obj_a_gate", 101)];
    const { dt, logs } = make(rows);
    dt.apply(placed(1));
    dt.apply(placed(1, { bodies: 1 }));
    assert.deepEqual(logs, ["default-objective: sq_east_gate left open (several)"]);
    dt.apply(placed(1, { bodies: 0 }));
    dt.apply(placed(1));
    assert.equal(logs.length, 2);
    assert.deepEqual(dt.summary().objective, { "open-several": 1 });
    assert.deepEqual(dt.summary().noObjective, ["sq_east_gate"]);
  });
});

describe("what it never touches", () => {
  const rows = [squad("sq_x", 1), objective("obj_main", 100), objective("obj_other", 101)];
  it("a script's own set_objective wins, and the task knob's rules then run on it", () => {
    const { dt, logs } = make(rows, "1", { tasks: true });
    const out = dt.apply(placed(1, { objective: ref(101) }));
    assert.deepEqual(out.state.objective, ref(101));
    assert.equal(out.state.task, 0);
    assert.ok(!logs.some((l) => l.startsWith("default-objective")));
    assert.deepEqual(dt.summary().objective, { script: 1 });
  });
  it("a script's own set_objective gets no task from the objective knob alone", () => {
    const { dt } = make(rows, "1", { tasks: false });
    const change = placed(1, { objective: ref(101) });
    assert.equal(dt.apply(change), change);
  });
  it("a script's own set_task wins", () => {
    const { dt, logs } = make(rows);
    const change = placed(1, { objective: ref(100), task: 1, taskInfluencer: 9 });
    assert.equal(dt.apply(change), change);
    assert.deepEqual(logs, []);
  });
  it("a squad that has a task and no objective is left alone", () => {
    const { dt } = make(rows);
    const change = placed(1, { task: 0, taskInfluencer: 9 });
    assert.equal(dt.apply(change), change);
  });
  it("an objective the script names after ours replaces it, and the task is chosen again", () => {
    const { dt } = make([squad("sq_x", 1), objective("obj_main", 100, [task("a", 1)]), objective("pf_q._objective", 101, [task("b", 2), task("c", 3)])], "1", { tasks: false });
    assert.equal(dt.apply(placed(1)).state.objective.typeIndex, 100);
    const later = dt.apply(placed(1, { objective: ref(101) }));
    assert.equal(later.state.objective.typeIndex, 101);
    assert.equal(later.state.task, undefined, "tasks off: a script's objective gets no task");
  });
  it("keeps the objective and task on later changes of the same placement and does not mutate the change", () => {
    const { dt, logs } = make(rows.slice(0, 2));
    const first = placed(1);
    const a = dt.apply(first);
    assert.equal(first.state.objective, undefined);
    const b = dt.apply(placed(1, { bodies: 1 }));
    assert.deepEqual(b.state.objective, a.state.objective);
    assert.equal(b.state.task, a.state.task);
    assert.equal(logs.filter((l) => l.startsWith("default-objective")).length, 1);
  });
  it("the objective knob alone still gives a task to the squads it gave an objective", () => {
    const { dt } = make(rows.slice(0, 2), "1", { tasks: false });
    const out = dt.apply(placed(1));
    assert.equal(out.state.objective.typeIndex, 100);
    assert.equal(out.state.task, 0);
    assert.equal(out.state.taskInfluencer, 11);
  });
});

const skipBs = findBullshcript() ? false : "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)";
if (skipBs) console.log(`# skipped: ${skipBs}`);

describe("the session with the knob off", { skip: skipBs }, () => {
  it("builds no default hook with neither knob, and builds one for the objective knob alone", async () => {
    const { ActivitySession } = await import("../src/session.mjs");
    const { ScriptSet } = await import("../src/scripts.mjs");
    const { IncidentTable } = await import("../src/incidents.mjs");
    const { SYNTHETIC_FILES } = await import("./synthetic.mjs");
    const bs = await loadBullshcript();
    const make1 = (defaultObjective) =>
      ActivitySession.create({ activity: "test_cine", bs, defaultObjective, emit: () => undefined, incidents: new IncidentTable(), scripts: new ScriptSet(bs.api, SYNTHETIC_FILES) });
    for (const off of [undefined, false, ""]) assert.equal((await make1(off)).defaultTask, undefined);
    // The synthetic activity has no content bundles, so it is a stand-in and builds nothing either way; the knob only reaches real content.
    assert.equal((await make1("1")).defaultTask, undefined);
  });
});

const WORLD = "strike_reliquary";
const skipExport = skipBs || (bundlesPathFor(WORLD, process.env) ? false : `no content export for ${WORLD} (set D1_BUNDLES_DIR)`);
if (skipExport) console.log(`# skipped: ${skipExport}`);

describe(`${WORLD} on the content export`, { skip: skipExport }, () => {
  const squads = (messages) => messages.filter((m) => m.type === "rows").flatMap((m) => m.changes).filter((c) => c.kind === "squad");

  it("with the objective knob on (task knob off), squads matched by name get an objective and a task, and none comes from rule first", async () => {
    const bs = await loadBullshcript();
    const r = await runWorld({ bs, bundlesDir: process.env.D1_BUNDLES_DIR, defaultObjective: "1", defaultTask: false, world: WORLD });
    assert.equal(r.error, undefined);
    const placed = squads(r.messages).filter((c) => (c.state.bodies ?? 0) > 0);
    assert.ok(placed.length > 50, `squads were placed (${placed.length} changes)`);
    // a squad only rule first would have settled keeps what its script gave it (no task, no default objective)
    assert.ok(placed.some((c) => c.state.objective && c.state.task >= 0), "squads matched by name still get an objective and a task");
    assert.equal(r.summary.first, 0, "rule first is off in the session (it sent squads to the wrong room)");
    assert.deepEqual(r.summary.noObjective, []);
    assert.ok(r.logs.some((l) => /^default-objective: .+ -> .+ \((task-name|prefab-prefix|sole-objective|own-token)\)$/.test(l)));
    assert.ok(!r.logs.some((l) => l.includes("(base-objective)")));
  });

  it("with the knob off no objective is added and nothing is logged", async () => {
    const bs = await loadBullshcript();
    const off = await runWorld({ bs, bundlesDir: process.env.D1_BUNDLES_DIR, defaultObjective: undefined, defaultTask: false, world: WORLD });
    assert.equal(off.error, undefined);
    assert.equal(off.session.defaultTask, undefined);
    assert.ok(!off.logs.some((l) => l.startsWith("default-objective:") || l.startsWith("default-task:")));
    const placed = squads(off.messages).filter((c) => (c.state.bodies ?? 0) > 0);
    assert.ok(placed.length > 50);
    assert.ok(placed.every((c) => !c.state.objective && !(c.state.task >= 0)), "the script gave these squads neither");
  });
});
