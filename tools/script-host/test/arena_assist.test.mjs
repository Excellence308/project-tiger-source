// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// src/arena_assist.mjs on a synthetic bundle (row names only, no content export needed).
import assert from "node:assert/strict";
import { describe, it } from "node:test";
import { ArenaAssist } from "../src/arena_assist.mjs";

const fnv1 = (s) => {
  let h = 0x811c9dc5;
  for (const c of Buffer.from(s, "utf8")) h = Math.imul(h, 0x01000193) ^ c;
  return h >>> 0;
};
const types = { Object: 4, Objective: 3, Squad: 1 };
const B = 0x1234;
const bundles = [{
  bundle: B,
  rows: [
    { typeId: 4, typeIndex: 10, name: "twist_disarm_vex.o_twist_disarm_a" },
    { typeId: 4, typeIndex: 11, name: "twist_disarm_vex.o_twist_disarm_b" },
    { typeId: 4, typeIndex: 20, name: "vex_destroy_objects_twist._objects[0]" },
    { typeId: 3, typeIndex: 5, name: "main_objective", tasks: [
      { name: fnv1("boss_task"), influencer: 1 }, { name: fnv1("thrall_task"), influencer: 2 }, { name: fnv1("follow_player_task"), influencer: 3 },
    ] },
    { typeId: 36, typeIndex: 7, name: "main_objective__follow_player_task" },
  ],
}];
const make = () => {
  const alive = [];
  const a = new ArenaAssist({ bundles, types, itemKey: (b, i) => `${b >>> 0}:${i}`, fnv1, reportObjectAlive: (it, v) => alive.push([it.typeIndex, v]) });
  return { a, alive };
};
const obj = (i, inc, present = true) => ({ item: { bundle: B, typeId: 4, typeIndex: i }, kind: "object", state: { incarnation: inc, present } });

describe("arena assist", () => {
  it("gives a new mine its countdown once per incarnation and counts it alive", () => {
    const { a, alive } = make();
    const [c] = a.apply([obj(10, 1)]);
    assert.deepEqual(c.state.countdown, { seconds: 30 });
    assert.deepEqual(alive, [[10, true]]);
    const [again] = a.apply([obj(10, 1)]);
    assert.equal(again.state.countdown, undefined, "the same incarnation: no second countdown");
  });

  it("marks the oldest mine up fallen on a capture, and a destroy object only on destructible_kill with no mine up", () => {
    const { a, alive } = make();
    a.tick(1); a.apply([obj(10, 1)]);
    a.tick(2); a.apply([obj(11, 1)]);
    a.tick(3); a.apply([obj(20, 1)]);
    alive.length = 0;
    a.incident("destructible_kill");
    assert.deepEqual(alive, [], "a mine is up: its own destructible_kill");
    a.incident("capture");
    assert.deepEqual(alive, [[10, false]], "the oldest mine");
    a.incident("capture");
    a.incident("destructible_kill");
    assert.deepEqual(alive, [[10, false], [11, false], [20, false]]);
    a.incident("kill");
    assert.equal(alive.length, 3, "other incidents change nothing");
  });

  it("switches a placed squad to the follow task after a while and counts the follow task up", () => {
    const { a } = make();
    const sq = { item: { bundle: B, typeId: 1, typeIndex: 30 }, kind: "squad", state: { placedAt: 100, objective: { bundle: B, typeId: 3, typeIndex: 5 }, task: 1, taskInfluencer: 2 } };
    a.tick(0);
    a.apply([sq]);
    assert.deepEqual(a.tick(10), [], "too soon");
    const [sw] = a.tick(25);
    assert.deepEqual([sw.state.task, sw.state.taskInfluencer], [2, 3]);
    assert.deepEqual(a.tick(54), []);
    const [count] = a.tick(55);
    assert.deepEqual(count, { item: { bundle: B, typeId: 36, typeIndex: 7 }, kind: "objectiveTask", state: { count: 1 } });
    a.squadAlive({ bundle: B, typeIndex: 30 }, 0);
    assert.deepEqual(a.tick(200), [], "no squad of the objective up: no count");
  });

  it("forgets what was up after a wipe", () => {
    const { a, alive } = make();
    a.apply([obj(10, 1)]);
    a.reset();
    alive.length = 0;
    a.incident("capture");
    assert.deepEqual(alive, []);
    assert.equal(a.apply([obj(10, 1)])[0].state.countdown.seconds, 30);
  });

  it("leaves a boss squad on boss_task", () => {
    const { a } = make();
    a.tick(0);
    a.apply([{ item: { bundle: B, typeId: 1, typeIndex: 31 }, kind: "squad", state: { placedAt: 1, objective: { bundle: B, typeId: 3, typeIndex: 5 }, task: 0 } }]);
    assert.deepEqual(a.tick(100), []);
  });
});
