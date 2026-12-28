// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The nearest-orders table (D1_SCRIPTS_NEAREST_ORDERS): the generator's rule on synthetic geometry, the session hook's
// precedence (script, name rule, table), the committed table's indices against an export (D1_BUNDLES_DIR), and its
// regeneration from the packages (D1_PACKAGES and D1_TIGER). Offline: nothing here says a squad moves in game.

import assert from "node:assert/strict";
import { existsSync, readdirSync, readFileSync } from "node:fs";
import { join } from "node:path";
import { describe, it } from "node:test";
import { DefaultTask, NEAREST_ORDERS_TABLE, nearestOrdersEnv, parseOrders, readOrders } from "../src/default_task.mjs";
import { areaDistance, build, nearestTask, readContent, scriptBundles, squadClass, squadOrders } from "../tools/nearest-orders.mjs";
import { fnv1, loadGibbon } from "../../ps4_setup/d1-worlds.mjs";

const TYPES = { Objective: 3, Squad: 1 };
const square = (x) => ({ min: [x, 0, 0], max: [x + 2, 2, 0], points: [[x, 0, 0], [x + 2, 0, 0], [x + 2, 2, 0], [x, 2, 0]], centre: [x + 1, 1, 0] });
const areasOf = (task) => task.at.map(square);

describe("the generator's rule", () => {
  it("measures to the polygon, with 2 m of height tolerance", () => {
    assert.equal(areaDistance([1, 1, 2], square(0)), 0);
    assert.equal(areaDistance([5, 1, 0], square(0)), 3);
    assert.equal(areaDistance([1, 1, 5], square(0)), 3);
  });

  it("takes the nearest task, ties by the area centre nearest the spawn", () => {
    assert.equal(nearestTask([{ at: [20] }, { at: [4] }], [[1, 1, 0]], areasOf).index, 1);
    assert.equal(nearestTask([{ at: [-10, 0] }, { at: [0] }], [[1, 1, 0]], areasOf).index, 1);
    assert.equal(nearestTask([{ at: [] }], [[1, 1, 0]], areasOf), undefined);
  });

  it("lists the squad's own objective first, ties to the base one, and refuses what is too far", () => {
    const obj = (typeIndex, name, x) => ({ typeIndex, name, tasks: [{ name: 0, at: [x] }] });
    const row = { name: "sq_grunts" };
    const two = [obj(1, "obj_east", 4), obj(2, "obj", 5)];
    assert.deepEqual(squadOrders(row, two, [[1, 1, 0]], areasOf), { lines: [[2, 0], [1, 0]], tie: true });
    // its only objective (a name rule): 60 m; one no name rule gave: 25 m
    assert.deepEqual(squadOrders(row, [obj(1, "obj", 40)], [[1, 1, 0]], areasOf), { lines: [[1, 0]], tie: false });
    assert.equal(squadOrders(row, [obj(1, "obj", 100)], [[1, 1, 0]], areasOf).no, "nearest area over 60 m");
    assert.equal(squadOrders(row, [obj(1, "obj_east", 40), obj(2, "obj_west", 50)], [[1, 1, 0]], areasOf).no, "nearest area over 25 m");
    // the name's objective is far and another is near: the near one stays first
    const far = [obj(1, "obj_grunts", 40), obj(2, "obj_west", 5)];
    assert.deepEqual(squadOrders(row, far, [[1, 1, 0]], areasOf).lines, [[2, 0], [1, 0]]);
    assert.equal(squadOrders(row, two, [], areasOf).no, "no spawn position");
  });

  it("leaves turrets, snipers and ships out, holds a boss to 5 m, and skips A Guardian Rises", () => {
    const of = (name, ...members) => squadClass({ name, cells: [1], memberNames: members });
    for (const name of ["sq_after_door_turret", "sq_pocket_snipers", "sq_dropship_hive01", "sp_x.sq_skiff"]) assert.ok(of(name).no, name);
    assert.ok(of("cloud_sniper5._squad[0]").no);
    for (const name of ["sq_boss", "sq_taken_blight_boss_1", "sp_boss01._squad[0]"]) assert.deepEqual(of(name, 1), { tooFar: 5 }, name);
    assert.deepEqual(of("sq_bossbattle_ground1", 1), { tooFar: 25 });
    assert.deepEqual(of("sq_grunts", 1), { tooFar: 25 });
    const far = [{ typeIndex: 1, name: "obj", tasks: [{ name: 0, at: [12] }] }];
    assert.equal(squadOrders({ name: "sq_boss" }, far, [[1, 1, 0]], areasOf, 5).no, "nearest area over 5 m");
    assert.ok(scriptBundles("act_cosmo_m0_highway").has(0x9243dffb));
  });
});

describe("boundary and multi-spawn order geometry", () => {
  const origin = [[0, 1, 0]];
  const obj = (typeIndex, name, x) => ({ typeIndex, name, tasks: [{ name: 0, at: [x] }] });
  const order = (objectives) => squadOrders({ name: "sq_grunts" }, objectives, origin, areasOf);

  it("distinguishes a polygon from its bounding box and measures below its floor", () => {
    const triangle = { ...square(0), points: [[0, 0, 0], [2, 0, 0], [0, 2, 0]] };
    assert.ok(Math.abs(areaDistance([2, 2, 0], triangle) - Math.SQRT2) < 1e-10);
    assert.equal(areaDistance([1, 1, -5], square(0)), 3);
  });

  it("uses every spawn and the nearest area for each spawn", () => {
    const tasks = [{ at: [0] }, { at: [0, 10] }], spawns = [[1, 1, 0], [11, 1, 0], [11, 1, 0]];
    assert.deepEqual(nearestTask(tasks, spawns, areasOf), { index: 1, score: 0 });
    assert.equal(nearestTask([tasks[0]], spawns, areasOf).score, 6);
  });

  it("includes an exactly half-unit task tie and breaks exact ties by declaration index", () => {
    // The two-area task touches the spawn but its mean centre is further away.
    assert.deepEqual(nearestTask([{ at: [0, 20] }, { at: [0.5] }], origin, areasOf), { index: 1, score: 0 });
    assert.deepEqual(nearestTask([{ at: [2] }, { at: [2] }], origin, areasOf), { index: 0, score: 2 });
  });

  it("prefers the base only within an inclusive three-unit objective tie", () => {
    const east = obj(1, "obj_east", 4);
    assert.deepEqual(order([east, obj(2, "obj", 7)]), { lines: [[2, 0], [1, 0]], tie: true });
    assert.deepEqual(order([east, obj(2, "obj", 8)]), { lines: [[1, 0], [2, 0]], tie: false });
  });

  it("includes an objective exactly at the cap and sorts remaining candidates by row", () => {
    assert.deepEqual(order([obj(9, "obj", 25)]), { lines: [[9, 0]], tie: false });
    assert.deepEqual(order([obj(5, "obj_west", 9), obj(8, "obj", 4), obj(2, "obj_east", 12)]),
      { lines: [[8, 0], [2, 0], [5, 0]], tie: false });
  });

  it("distinguishes missing objectives and areas, mixed members and transport squads", () => {
    assert.equal(order([]).no, "no tasked objective");
    assert.equal(order([{ typeIndex: 0, name: "obj", tasks: [{ name: 0, at: [] }] }]).no, "no task areas");
    assert.deepEqual(squadClass({ name: "sq_group", cells: [0, 0] }), { no: "named actors only" });
    assert.deepEqual(squadClass({ name: "sq_group", cells: [0, 1] }), { tooFar: 25 });
    assert.deepEqual(squadClass({ name: "sq_transport", cells: [1], memberNames: [fnv1("cloud")] }), { no: "ship" });
  });
});

// Two objectives, neither settled by a name rule, each with a task named for the squad's stem at index 0 of the second.
const hash = (s) => [...s].reduce((h, c) => (Math.imul(h, 31) + c.charCodeAt(0)) >>> 0, 7);
const tasks = () => [{ name: hash("x"), influencer: 10 }, { name: hash("y"), influencer: 11 }];
const BUNDLES = [{
  bundle: 9,
  rows: [
    { name: "sq_grunts", typeId: 1, typeIndex: 5 },
    { name: "obj_a", typeId: 3, typeIndex: 6, tasks: tasks() },
    { name: "obj_b", typeId: 3, typeIndex: 7, tasks: tasks() },
    { name: "sq_x", typeId: 1, typeIndex: 8 },
  ],
}];
const ref = (typeIndex) => ({ bundle: 9, typeId: 3, typeIndex });
const squad = (typeIndex, state) => ({ item: { bundle: 9, typeId: 1, typeIndex }, kind: "squad", state: { wave: 0, bodies: 2, ...state } });
const orders = parseOrders("# c\nbundle\tsquad\tobjective\ttask\n0x00000009\t5\t7\t1\n0x00000009\t5\t6\t1\n");
const hook = (options) => new DefaultTask({ bundles: BUNDLES, fnv1: hash, types: TYPES, first: false, tasks: false, ...options });
const sent = (dt, change) => {
  const { objective, task, taskInfluencer } = dt.apply(change).state;
  return { objective, task, taskInfluencer };
};

describe("the session hook", () => {
  it("gives a public area's squad the first task only when neither table names its bundle", () => {
    const task = (options) => sent(hook({ tasks: true, ...options }), squad(5, { objective: ref(6) })).task;
    const other = parseOrders("0x0000000A\t5\t7\t1\n");
    const here = parseOrders("0x00000009\t8\t7\t1\n");
    assert.equal(task({ orders: other, publicArea: true }), 0);
    assert.equal(task({ orders: other }), undefined, "a mission");
    assert.equal(task({ orders: here, publicArea: true }), undefined, "a table names its bundle");
    assert.equal(task({ known: here, orders: other, publicArea: true }), undefined, "the other one does");
    assert.equal(task({ publicArea: true }), undefined, "no table on");
  });

  it("is off unless set", () => {
    assert.equal(nearestOrdersEnv({}), undefined);
    assert.equal(nearestOrdersEnv({ D1_SCRIPTS_NEAREST_ORDERS: "0" }), undefined);
    assert.equal(nearestOrdersEnv({ D1_SCRIPTS_NEAREST_ORDERS: "1" }), NEAREST_ORDERS_TABLE);
    assert.equal(nearestOrdersEnv({ D1_SCRIPTS_NEAREST_ORDERS: "t.tsv" }), "t.tsv");
  });

  it("gives a squad without orders the table's first objective and task", () => {
    assert.deepEqual(sent(hook({ orders }), squad(5)), { objective: ref(7), task: 1, taskInfluencer: 11 });
  });

  it("changes nothing for a squad the name rule already tasks", () => {
    const table = parseOrders("0x9\t8\t6\t1\n");
    for (const options of [{ tasks: true }, { tasks: true, objectiveMode: "1" }]) {
      const change = squad(8, { objective: ref(6) });
      assert.deepEqual(hook({ ...options, orders: table }).apply(change), hook(options).apply(change));
      assert.equal(sent(hook({ ...options, orders: table }), change).task, 0);
    }
  });

  it("fills the table's task on an objective only the table chose, whatever its task names", () => {
    const table = parseOrders("0x9\t8\t6\t1\n");
    assert.equal(sent(hook({ orders: table, tasks: true, objectiveMode: "1" }), squad(8)).task, 1);
  });

  it("fills a task the name rule does not give", () => {
    const got = sent(hook({ orders, tasks: true }), squad(5, { objective: ref(6) }));
    assert.deepEqual(got, { objective: ref(6), task: 1, taskInfluencer: 11 });
  });

  it("never changes a script's own set_task, and follows its later set_objective", () => {
    const change = squad(5, { objective: ref(6), task: 0 });
    assert.equal(hook({ orders }).apply(change), change);
    const dt = hook({ orders });
    dt.apply(squad(5));
    assert.deepEqual(sent(dt, squad(5, { objective: ref(6) })), { objective: ref(6), task: 1, taskInfluencer: 11 });
  });

  it("chooses again when the script moves a squad to another objective", () => {
    const dt = hook({ orders: parseOrders("0x9\t5\t6\t1\n0x9\t5\t7\t0\n"), tasks: true });
    assert.deepEqual(sent(dt, squad(5, { objective: ref(6) })), { objective: ref(6), task: 1, taskInfluencer: 11 });
    assert.deepEqual(sent(dt, squad(5, { objective: ref(7) })), { objective: ref(7), task: 0, taskInfluencer: 10 });
  });

  it("leaves a squad without a line, and every squad with the knob off, as before", () => {
    for (const options of [{ orders }, {}]) {
      const change = squad(8);
      assert.equal(hook(options).apply(change), change);
    }
    const change = squad(5);
    assert.equal(hook({}).apply(change), change);
  });
});

const exports = process.env.D1_BUNDLES_DIR;
describe("the committed table against an export", () => {
  it("names only rows that exist", { skip: !(exports && existsSync(exports)) && "set D1_BUNDLES_DIR to the 56578 export" }, () => {
    const table = readOrders(NEAREST_ORDERS_TABLE);
    const seen = new Set();
    for (const file of readdirSync(exports).filter((f) => f.endsWith(".json") && f !== "index.json")) {
      for (const b of JSON.parse(readFileSync(join(exports, file))).bundles) {
        const rows = new Map(b.rows.map((r) => [r.typeIndex, r]));
        for (const row of b.rows) {
          const key = `${b.bundle >>> 0}:${row.typeIndex}`;
          if (row.typeId !== TYPES.Squad || !table.has(key)) continue;
          seen.add(key);
          for (const [objective, task] of table.get(key)) {
            assert.equal(rows.get(objective)?.typeId, TYPES.Objective, `${file} ${key} objective ${objective}`);
            assert.ok(rows.get(objective).tasks?.[task], `${file} ${key} task ${task}`);
          }
        }
      }
    }
    assert.equal(seen.size, table.size, "a line names a squad no export has");
  });
});

const { D1_PACKAGES: packages, D1_TIGER: tiger } = process.env;
describe("the generator", () => {
  it("reproduces the committed table from the packages", { skip: !(packages && tiger) && "set D1_PACKAGES and D1_TIGER" }, () => {
    const g = loadGibbon(tiger);
    const { text } = build(readContent(g, g.c_package_set.open_directory(packages)));
    assert.equal(text, readFileSync(NEAREST_ORDERS_TABLE, "utf8").replace(/\r\n/g, "\n"));
  });
});
