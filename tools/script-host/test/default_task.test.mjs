// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The opt-in default task (D1_SCRIPTS_DEFAULT_TASK, src/default_task.mjs): each rule on synthetic rows (no export, no BullShcript),
// the knob off changing nothing, a script's own set_task winning, and an export-gated replay of Chamber of Night (act_moon_m5_strength)
// whose placed squads must all end with a task >= 0 with the knob on. Offline: nothing here says a squad moves in game.

import assert from "node:assert/strict";
import { describe, it } from "node:test";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import {
  DefaultTask,
  defaultTaskEnv,
  pickFirstTask,
  pickNameTask,
  pickNearestTask,
  squadStem,
  stemCandidates,
} from "../src/default_task.mjs";
import { bundlesPathFor } from "../src/session.mjs";
import { runWorld } from "../tools/task-report.mjs";

// A stand-in hash for the synthetic rules: the rules take the hash as a parameter (BullShcript's FNV-1 in the session).
const hash = (s) => [...s].reduce((h, c) => (Math.imul(h, 31) + c.charCodeAt(0)) >>> 0, 7);
const TYPES = { Objective: 3, Squad: 1 };
const area = (n) => ({ bundle: 1, index: n, type: 42 });
const task = (name, influencer, options) => ({ influencer, name: name === undefined ? 0 : hash(name), ...(options ? { options } : {}) });
const opt = (n, max = -1) => ({ death_limit: -1, firing_area: area(n), max_live: max, min_live: 0 });

function world(tasks, squadName = "sq_grunts") {
  return [
    {
      bundle: 9,
      rows: [
        { name: squadName, typeId: 1, typeIndex: 5 },
        { name: "obj", typeId: 3, typeIndex: 6, tasks },
      ],
    },
  ];
}
const OBJ = { bundle: 9, typeId: 3, typeIndex: 6 };
const squadChange = (state) => ({ initial: false, item: { bundle: 9, typeId: 1, typeIndex: 5 }, kind: "squad", state: { carried: false, wave: 0, ...state } });

function make(tasks, squadName, geometry) {
  const logs = [];
  const dt = new DefaultTask({ bundles: world(tasks, squadName), fnv1: hash, geometry, log: (l) => logs.push(l), types: TYPES });
  return { dt, logs };
}

describe("the knob", () => {
  it("is on only for 1", () => {
    assert.equal(defaultTaskEnv({}), false);
    assert.equal(defaultTaskEnv({ D1_SCRIPTS_DEFAULT_TASK: "" }), false);
    assert.equal(defaultTaskEnv({ D1_SCRIPTS_DEFAULT_TASK: "0" }), false);
    assert.equal(defaultTaskEnv({ D1_SCRIPTS_DEFAULT_TASK: "1" }), true);
  });
});

describe("rule name", () => {
  it("strips the prefix, the [i], and wave suffixes one step at a time", () => {
    assert.equal(squadStem("pf_x[0].sq_grunts[2]"), "grunts");
    assert.deepEqual(stemCandidates("knights_a1"), ["knights_a1", "knights_a", "knights"]);
    assert.deepEqual(stemCandidates("wave01"), ["wave01", "wave"]);
    assert.deepEqual(stemCandidates("hall"), ["hall"]);
  });
  it("matches a task by hash, exact name first, then the shorter ones", () => {
    const tasks = [task("other"), task("knights"), task("knights_a1")];
    assert.deepEqual(pickNameTask(tasks, "sq_knights_a1", hash), { index: 2, label: "knights_a1" });
    assert.deepEqual(pickNameTask(tasks.slice(0, 2), "sq_knights_a1", hash), { index: 1, label: "knights" });
    assert.equal(pickNameTask(tasks, "sq_nothing", hash), undefined);
  });
  it("tries the plural only when no exact name is there", () => {
    assert.deepEqual(pickNameTask([task("hall_troopers")], "sq_hall_trooper_c", hash), { index: 0, label: "hall_troopers" });
    assert.deepEqual(pickNameTask([task("hall_trooper_as"), task("hall_troopers"), task("hall_trooper")], "sq_hall_trooper_a", hash), { index: 2, label: "hall_trooper" });
  });
  it("gives the squad that task and logs it", () => {
    const { dt, logs } = make([task("a", 4, [opt(1)]), task("grunts", 7, [opt(2)])]);
    const out = dt.apply(squadChange({ bodies: 3, objective: OBJ }));
    assert.equal(out.state.task, 1);
    assert.equal(out.state.taskInfluencer, 7);
    assert.deepEqual(logs, [`default-task: sq_grunts -> task 1 "grunts" (name)`]);
  });
});

describe("rule nearest", () => {
  const geometry = { areaCentre: (ref) => [ref.index * 10, 0, 0], squadCentroid: () => [21, 0, 0] };
  it("picks the task whose areas are nearest the spawn centroid", () => {
    const tasks = [task("a", 1, [opt(0)]), task("b", 2, [opt(2)]), task("c", 3, [opt(9)])];
    assert.deepEqual(pickNearestTask(tasks, {}, 2, geometry), { index: 1 });
  });
  it("skips a task whose areas cannot hold the squad", () => {
    const tasks = [task("a", 1, [opt(0, 8)]), task("b", 2, [opt(2, 1), opt(3, 1)]), task("c", 3, [opt(9, 8)])];
    assert.deepEqual(pickNearestTask(tasks, {}, 4, geometry), { index: 0 });
  });
  it("treats a task with an unlimited option as able to hold anyone", () => {
    const tasks = [task("a", 1, [opt(2, 1), opt(3, -1)]), task("b", 2, [opt(4, 8)])];
    assert.deepEqual(pickNearestTask(tasks, {}, 6, geometry), { index: 0 });
  });
  it("does nothing without positions", () => {
    assert.equal(pickNearestTask([task("a", 1, [opt(0)])], {}, 1, undefined), undefined);
    assert.equal(pickNearestTask([task("a", 1, [opt(0)])], {}, 1, { areaCentre: () => undefined, squadCentroid: () => [0, 0, 0] }), undefined);
  });
  it("is used by the class when it has geometry, after name and before first", () => {
    const { dt, logs } = make([task("a", 1, [opt(0)]), task("b", 2, [opt(2)])], "sq_zzz", geometry);
    assert.equal(dt.apply(squadChange({ bodies: 1, objective: OBJ })).state.task, 1);
    assert.match(logs[0], /\(nearest\)$/);
  });
});

describe("rule first", () => {
  it("takes the lowest-index task with a firing area", () => {
    assert.deepEqual(pickFirstTask([task("a", 1, []), task("b", 2, [opt(1)]), task("c", 3, [opt(2)])]), { index: 1 });
  });
  it("takes task 0 and says so on an export without option data", () => {
    assert.deepEqual(pickFirstTask([task("a", 1), task("b", 2)]), { index: 0, noOptionData: true });
  });
  it("takes none when the options name no firing area", () => {
    assert.equal(pickFirstTask([task("a", 1, []), task("b", 2, [])]), undefined);
  });
  it("is the fallback and logs it", () => {
    const { dt, logs } = make([task("a", 5, [opt(1)]), task("b", 6, [opt(2)])]);
    const out = dt.apply(squadChange({ bodies: 2, objective: OBJ }));
    assert.deepEqual([out.state.task, out.state.taskInfluencer], [0, 5]);
    assert.match(logs[0], /^default-task: sq_grunts -> task 0 "0x[0-9A-F]{8}" \(first\)$/);
  });
});

describe("without rule first (the session's setting)", () => {
  const tasks = [task("a", 5, [opt(1)]), task("grunts", 6, [opt(2)])];
  const build = (squadName, extra) => {
    const logs = [];
    const dt = new DefaultTask({ bundles: world(tasks, squadName), first: false, fnv1: hash, log: (l) => logs.push(l), types: TYPES, ...extra });
    return { dt, logs };
  };
  it("a squad only that rule would settle goes out as the script placed it, logged once, with our objective dropped too", () => {
    for (const [extra, state] of [[{}, { bodies: 2, objective: OBJ }], [{ objectiveMode: "1" }, { bodies: 2 }]]) {
      const { dt, logs } = build("sq_wizard", extra);
      const change = squadChange(state);
      assert.equal(dt.apply(change), change);
      const later = squadChange({ ...state, carried: true });
      assert.equal(dt.apply(later), later, "a later change of the same placement too");
      assert.equal(logs.filter((l) => l === "default-task: sq_wizard left as placed (rule first is off in this world)").length, 1);
    }
  });
  it("the name rule still applies", () => {
    const { dt } = build("sq_grunts", { objectiveMode: "1" });
    const out = dt.apply(squadChange({ bodies: 2 }));
    assert.deepEqual([out.state.task, out.state.taskInfluencer, out.state.objective], [1, 6, OBJ]);
  });
});

describe("what it leaves alone", () => {
  const tasks = [task("a", 5, [opt(1)])];
  it("a script's own task wins, and is left untouched", () => {
    const { dt, logs } = make(tasks);
    const change = squadChange({ bodies: 2, objective: OBJ, task: 3, taskInfluencer: 9 });
    assert.equal(dt.apply(change), change);
    assert.deepEqual(logs, []);
    assert.equal(dt.summary().script, 1);
  });
  it("a squad with no objective, and one not placed", () => {
    const { dt, logs } = make(tasks);
    const bare = squadChange({ bodies: 2 });
    assert.equal(dt.apply(bare), bare);
    const unplaced = squadChange({ bodies: 0, objective: OBJ });
    assert.equal(dt.apply(unplaced), unplaced);
    assert.deepEqual(logs, []);
    assert.deepEqual(dt.summary().noObjective, ["sq_grunts"]);
  });
  it("other kinds of change pass through", () => {
    const { dt } = make(tasks);
    const other = { item: { bundle: 9, typeIndex: 5 }, kind: "lifetime", state: {} };
    assert.equal(dt.apply(other), other);
  });
  it("does not mutate the change it was given", () => {
    const { dt } = make(tasks);
    const change = squadChange({ bodies: 2, objective: OBJ });
    dt.apply(change);
    assert.equal(change.state.task, undefined);
  });
});

describe("once per placement", () => {
  it("logs once while the squad stays placed, keeps the task on later changes, and again after a re-placement", () => {
    const { dt, logs } = make([task("a", 5, [opt(1)])]);
    assert.equal(dt.apply(squadChange({ bodies: 3, objective: OBJ })).state.task, 0);
    assert.equal(dt.apply(squadChange({ bodies: 2, objective: OBJ })).state.task, 0);
    assert.equal(logs.length, 1);
    dt.apply(squadChange({ bodies: 0, objective: OBJ }));
    dt.apply(squadChange({ bodies: 3, objective: OBJ }));
    assert.equal(logs.length, 2);
    assert.equal(dt.summary().placements, 2);
    assert.equal(dt.summary().placed, 1);
  });
});

const skipBs = findBullshcript() ? false : "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)";
if (skipBs) console.log(`# skipped: ${skipBs}`);

describe("the session with the knob off", { skip: skipBs }, () => {
  it("builds no default task, so nothing can change", async () => {
    const { ActivitySession } = await import("../src/session.mjs");
    const { ScriptSet } = await import("../src/scripts.mjs");
    const { IncidentTable } = await import("../src/incidents.mjs");
    const { SYNTHETIC_FILES } = await import("./synthetic.mjs");
    const bs = await loadBullshcript();
    for (const defaultTask of [undefined, false]) {
      const s = await ActivitySession.create({
        activity: "test_cine",
        bs,
        defaultTask,
        emit: () => undefined,
        incidents: new IncidentTable(),
        scripts: new ScriptSet(bs.api, SYNTHETIC_FILES),
      });
      assert.equal(s.defaultTask, undefined);
    }
  });
});

const DW = "act_cosmo_m1_dome_a";
const skipDome = skipBs || (bundlesPathFor(DW, process.env) ? false : `no content export for ${DW} (set D1_BUNDLES_DIR)`);

describe("The Dark Within on the content export", { skip: skipDome }, () => {
  // #1081: the wizard ran to the player. The script now tasks the basement and upper squads itself; the knobs must never replace one of its tasks.
  it("with both knobs on, no squad the script tasked gets another task, and the wizard has its own", async () => {
    const bs = await loadBullshcript();
    const run = async (on) => {
      const r = await runWorld({ bs, bundlesDir: process.env.D1_BUNDLES_DIR, defaultObjective: on ? "1" : undefined, defaultTask: on, world: DW });
      assert.equal(r.error, undefined);
      const last = new Map();
      for (const c of r.messages.filter((m) => m.type === "rows").flatMap((m) => m.changes)) {
        if (c.kind === "squad" && c.item.bundle >>> 0 === 0x41d61614 && (c.state.bodies ?? 0) > 0) last.set(c.item.typeIndex, c.state.task);
      }
      return last;
    };
    const off = await run(false);
    const on = await run(true);
    assert.ok(off.get(43) >= 0, "the wizard was placed with the script's task");
    const tasked = [...off].filter(([, task]) => task >= 0);
    assert.ok(tasked.length >= 3, `the basement and upper squads carry the script's tasks (${tasked.length})`);
    for (const [squad, task] of tasked) assert.equal(on.get(squad), task, `squad ${squad} keeps its script task with the knobs on`);
  });
});

const CN = "act_moon_m5_strength";
const skipExport = skipBs || (bundlesPathFor(CN, process.env) ? false : `no content export for ${CN} (set D1_BUNDLES_DIR)`);
if (skipExport) console.log(`# skipped: ${skipExport}`);

describe("Chamber of Night on the content export", { skip: skipExport }, () => {
  const squads = (messages) => messages.filter((m) => m.type === "rows").flatMap((m) => m.changes).filter((c) => c.kind === "squad");

  it("with the knob on, squads get tasks by name only, never from rule first", async () => {
    const bs = await loadBullshcript();
    const r = await runWorld({ bs, bundlesDir: process.env.D1_BUNDLES_DIR, defaultTask: true, world: CN });
    assert.equal(r.error, undefined);
    const placed = squads(r.messages).filter((c) => (c.state.bodies ?? 0) > 0);
    assert.ok(placed.length > 10, `squads were placed (${placed.length} changes)`);
    assert.equal(r.summary.first, 0, "rule first is off in the session (it sent squads to the wrong room)");
    assert.deepEqual(r.summary.noObjective, []);
    assert.ok(r.logs.some((l) => l.startsWith("default-task: ")));
  });

  it("with the knob off, no change carries a task the script did not set and nothing is logged", async () => {
    const bs = await loadBullshcript();
    const on = await runWorld({ bs, bundlesDir: process.env.D1_BUNDLES_DIR, defaultTask: true, world: CN });
    const off = await runWorld({ bs, bundlesDir: process.env.D1_BUNDLES_DIR, defaultTask: false, world: CN });
    assert.equal(off.summary, undefined);
    assert.deepEqual(off.logs.filter((l) => l.startsWith("default-task:")), []);
    const a = squads(on.messages);
    const b = squads(off.messages);
    assert.equal(a.length, b.length, "the same changes either way");
    for (let i = 0; i < a.length; i++) {
      const { task, taskInfluencer, ...rest } = a[i].state;
      const { task: t2, taskInfluencer: i2, ...rest2 } = b[i].state;
      assert.deepEqual(rest, rest2, "only the task fields differ");
      if (t2 !== undefined) assert.equal(task, t2, "a script's task is never replaced");
    }
    assert.ok(b.every((c) => c.state.task === undefined || c.state.task === -1 || c.state.task >= 0));
  });
});
