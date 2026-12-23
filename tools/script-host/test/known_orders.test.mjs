// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The known-orders table (D1_SCRIPTS_KNOWN_ORDERS): the session hook's precedence on synthetic rows, and the committed table's
// indices against an export (D1_BUNDLES_DIR). Offline: nothing here says a squad moves in game.

import assert from "node:assert/strict";
import { existsSync, readdirSync, readFileSync } from "node:fs";
import { join } from "node:path";
import { describe, it } from "node:test";
import { DefaultTask, KNOWN_ORDERS_TABLE, knownOrdersEnv, parseOrders, readOrders } from "../src/default_task.mjs";
import { Sidecar } from "../src/sidecar.mjs";

const TYPES = { Objective: 3, Squad: 1 };
const hash = (s) => [...s].reduce((h, c) => (Math.imul(h, 31) + c.charCodeAt(0)) >>> 0, 7);
// Both objectives have a task named for sq_grunts' stem at index 0, so the name rule would answer.
const tasks = () => [{ name: hash("grunts"), influencer: 10 }, { name: hash("y"), influencer: 11 }];
const BUNDLES = [{
  bundle: 9,
  rows: [
    { name: "sq_grunts", typeId: 1, typeIndex: 5 },
    { name: "obj_a", typeId: 3, typeIndex: 6, tasks: tasks() },
    { name: "obj_b", typeId: 3, typeIndex: 7, tasks: tasks() },
  ],
}];
const ref = (typeIndex) => ({ bundle: 9, typeId: 3, typeIndex });
const squad = (state) => ({ item: { bundle: 9, typeId: 1, typeIndex: 5 }, kind: "squad", state: { wave: 0, bodies: 2, ...state } });
const table = (objective, task) => parseOrders(`0x00000009\t5\t${objective}\t${task}\n`);
// Every other rule on: name, objective, nearest table.
const all = (known) => new DefaultTask({ bundles: BUNDLES, fnv1: hash, types: TYPES, first: false, objectiveMode: "1", orders: parseOrders("0x9\t5\t6\t0\n"), known });
const sent = (dt, change) => {
  const { objective, task, taskInfluencer } = dt.apply(change).state;
  return { objective, task, taskInfluencer };
};

describe("known orders", () => {
  it("is off unless set to 1", () => {
    assert.equal(knownOrdersEnv({}), undefined);
    assert.equal(knownOrdersEnv({ D1_SCRIPTS_KNOWN_ORDERS: "0" }), undefined);
    assert.equal(knownOrdersEnv({ D1_SCRIPTS_KNOWN_ORDERS: "1" }), KNOWN_ORDERS_TABLE);
  });

  it("beats the name and nearest rules, and needs no other knob", () => {
    const want = { objective: ref(7), task: 1, taskInfluencer: 11 };
    assert.deepEqual(sent(all(table(7, 1)), squad()), want);
    assert.deepEqual(sent(all(table(7, 1)), squad({ objective: ref(7) })), want);
    const alone = new DefaultTask({ bundles: BUNDLES, fnv1: hash, types: TYPES, tasks: false, first: false, known: table(7, 1) });
    assert.deepEqual(sent(alone, squad()), want);
  });

  it("gives nothing for -1 and stops every later rule", () => {
    const bare = squad();
    assert.equal(all(table(-1, -1)).apply(bare), bare);
    // Placed with no orders, then given an objective by the script: the rules below choose the task on it.
    assert.deepEqual(sent(all(table(-1, -1)), squad({ objective: ref(6) })), { objective: ref(6), task: 0, taskInfluencer: 10 });
    assert.deepEqual(sent(all(table(7, -1)), squad()), { objective: ref(7), task: undefined, taskInfluencer: undefined });
    const change = squad({ objective: ref(7) });
    assert.equal(all(table(7, -1)).apply(change), change);
  });

  it("never changes a script's own orders", () => {
    const change = squad({ objective: ref(6), task: 1 });
    assert.equal(all(table(-1, -1)).apply(change), change);
    // Another objective than the table's: the script's stays and the rules below choose on it.
    assert.deepEqual(sent(all(table(7, 1)), squad({ objective: ref(6) })), { objective: ref(6), task: 0, taskInfluencer: 10 });
    const dt = all(table(7, 1));
    dt.apply(squad());
    assert.deepEqual(sent(dt, squad({ objective: ref(6) })), { objective: ref(6), task: 0, taskInfluencer: 10 });
  });

  it("changes nothing for a squad the table does not list, or with the knob off", () => {
    for (const state of [{}, { objective: ref(6) }]) {
      assert.deepEqual(all(parseOrders("0x9\t8\t-1\t-1\n")).apply(squad(state)), all(undefined).apply(squad(state)));
    }
  });
});

const exports = process.env.D1_BUNDLES_DIR;
describe("the orders' log lines", () => {
  it("reach the server log when other script notes do not", () => {
    const sent = [];
    const sidecar = new Sidecar({ write: (m) => sent.push(m.text), env: {}, logLua: false });
    for (const text of ["default-task: sq_a -> no task (known)", "default-objective: sq_a left open (none)", "a script's note"]) {
      sidecar.send({ text, type: "log" });
    }
    assert.deepEqual(sent, ["default-task: sq_a -> no task (known)", "default-objective: sq_a left open (none)"]);
  });
});

describe("the committed known-orders table against an export", () => {
  it("names only rows that exist", { skip: !(exports && existsSync(exports)) && "set D1_BUNDLES_DIR to the 56578 export" }, () => {
    const table = readOrders(KNOWN_ORDERS_TABLE);
    const seen = new Set();
    for (const file of readdirSync(exports).filter((f) => f.endsWith(".json") && f !== "index.json")) {
      for (const b of JSON.parse(readFileSync(join(exports, file))).bundles) {
        const rows = new Map(b.rows.map((r) => [`${r.typeId}:${r.typeIndex}`, r]));
        for (const row of b.rows) {
          const key = `${b.bundle >>> 0}:${row.typeIndex}`;
          if (row.typeId !== TYPES.Squad || !table.has(key)) continue;
          seen.add(key);
          assert.equal(table.get(key).size, 1, `${key} has one line`);
          const [objective, task] = table.get(key).entries().next().value;
          if (objective === -1) assert.equal(task, -1, `${file} ${key}`);
          else {
            const obj = rows.get(`${TYPES.Objective}:${objective}`);
            assert.ok(obj, `${file} ${key} objective ${objective}`);
            if (task !== -1) assert.ok(obj.tasks?.[task], `${file} ${key} task ${task}`);
          }
        }
      }
    }
    assert.equal(seen.size, table.size, "a line names a squad no export has");
  });
});
