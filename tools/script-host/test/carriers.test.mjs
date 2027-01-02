// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import assert from "node:assert/strict";
import { beforeEach, test } from "node:test";
import { Carriers, dropsRunOn } from "../src/carriers.mjs";
import { NamedMembers } from "../src/named_members.mjs";

const TYPES = { Squad: 1, Actor: 2 };
const B = 0x1000;
const CONTENT = [{ bundle: B, rows: [
  { typeId: 1, typeIndex: 0, name: "sq_cloud", cells: [1] },
  { typeId: 2, typeIndex: 0, name: "sq_cloud__pilot" },
  { typeId: 1, typeIndex: 1, name: "sq_many", cells: [3] },
  { typeId: 1, typeIndex: 2, name: "sq_leader", cells: [1] },
  { typeId: 2, typeIndex: 1, name: "sq_leader__him" },
] }];
const squad = (i, state) => ({ item: { bundle: B, typeId: 1, typeIndex: i }, kind: "squad", state });
const actor = (i, state) => ({ item: { bundle: B, typeId: 2, typeIndex: i }, kind: "actor", state });
const ref = (i) => ({ bundle: B, typeId: 1, typeIndex: i });

let named, resets, carriers;
beforeEach(() => {
  process.env.D1_AH_SCRIPTS_SQUAD_GENERATION = "1";
  named = new NamedMembers(CONTENT, TYPES);
  resets = [];
  carriers = new Carriers(TYPES, named, { reset: (item) => resets.push(item.typeIndex) });
});

test("a dropped squad is carried until the client says the drop is done, and then let go", () => {
  const out = carriers.apply([squad(1, { bodies: 3, roster: [3] }), actor(0, { placed: true, drop: { id: 1, squads: [ref(1)] } })], 10);
  assert.equal(out[0].state.spawnMode, 3);
  assert.deepEqual(carriers.ack(actor(0).item, 1, true), []);
  const [let_go] = carriers.ack(actor(0).item, 1, false);
  assert.equal(let_go.state.spawnMode, 2);
  assert.equal(let_go.state.bodies, 3);
  assert.deepEqual(carriers.ack(actor(0).item, 1, false), [], "once");
});

test("a carried squad of named members marks its members too", () => {
  const changes = [squad(2, { bodies: 1, roster: [1], placedAt: 5 }), actor(0, { placed: true, drop: { id: 1, squads: [ref(2)] } })];
  named.apply(changes);
  carriers.apply(changes, 0);
  assert.deepEqual(changes.map((c) => [c.kind, c.item.typeIndex, c.state.spawnMode]), [["squad", 2, 3], ["actor", 0, undefined], ["actor", 1, 3]]);
  assert.deepEqual(carriers.ack(actor(0).item, 1, false).map((c) => [c.kind, c.state.spawnMode]), [["squad", 2], ["actor", 2]]);
});

test("squads dropped at once are one drop, sent whole and once", () => {
  const drop = (squads) => actor(0, { placed: true, drop: { id: 1, squads } });
  const out = carriers.apply([squad(1, { bodies: 3 }), drop([ref(1)]), squad(2, { bodies: 1 }), drop([ref(1), ref(2)])], 0);
  assert.deepEqual(out.filter((c) => c.kind === "actor").map((c) => c.state.drop.squads.length), [2]);
});

test("each trip counts its drops from 1, and the reports come back as the scripts count", () => {
  const pilot = actor(0).item;
  const send = (state) => carriers.apply([actor(0, state)], 0)[0].state;
  assert.equal(send({ placed: true, drop: { id: 1, squads: [ref(1)] } }).drop.id, 1);
  assert.equal(send({ placed: true, drop: { id: 2, squads: [ref(1)] } }).drop.id, 2);
  carriers.ack(pilot, carriers.scriptsDrop(pilot, 2), false);
  assert.equal(send({ placed: false, drop: { id: 2, squads: [ref(1)] } }).drop, undefined, "gone, and its last drop with it");
  assert.equal(send({ placed: true, incarnation: 2, drop: { id: 2, squads: [ref(1)] } }).drop, undefined, "back, and not asked for one yet");
  assert.equal(send({ placed: true, incarnation: 2, drop: { id: 3, squads: [ref(1)] } }).drop.id, 1);
  assert.equal(carriers.scriptsDrop(pilot, 1), 3);
  assert.equal(carriers.ack(pilot, 3, false).length, 0, "the squad has no row here to let go of");
  assert.deepEqual(resets, []);
});

test("scripts that count from 1 again void the last report", () => {
  carriers.apply([actor(0, { placed: true, drop: { id: 1, squads: [ref(1)] } })], 0);
  carriers.ack(actor(0).item, 1, false);
  carriers.apply([actor(0, { placed: true, incarnation: 2 })], 1);
  carriers.apply([actor(0, { placed: true, incarnation: 2, drop: { id: 1, squads: [ref(1)] } })], 1);
  assert.deepEqual(resets, [0]);
});

test("a drop nobody finishes lets its squads go in the end", () => {
  carriers.apply([squad(1, { bodies: 3 }), actor(0, { placed: true, drop: { id: 1, squads: [ref(1)] } })], 10);
  assert.deepEqual(carriers.overdue(20), []);
  assert.deepEqual(carriers.overdue(23).map((c) => c.state.spawnMode), [2]);
});

test("respawn() of a squad with unnamed bodies says 2, place() nothing, and a removal ends either", () => {
  carriers.placed(ref(1), "respawn");
  assert.equal(carriers.apply([squad(1, { bodies: 3 })], 0)[0].state.spawnMode, 2);
  assert.equal(carriers.apply([squad(1, { bodies: 0 })], 1)[0].state.spawnMode, undefined);
  carriers.placed(ref(1), "place");
  assert.equal(carriers.apply([squad(1, { bodies: 3 })], 2)[0].state.spawnMode, undefined);
  carriers.placed(ref(2), "respawn");
  assert.equal(carriers.apply([squad(2, { bodies: 0, named: true })], 3)[0].state.spawnMode, undefined);
});

test("a drop asks for as many more bodies, in the same wave", () => {
  const calls = [];
  const writer = { bodies: (row, count, change) => calls.push([count, change]) };
  dropsRunOn({ writer, itemState: { bodiesFor: () => 4 } });
  writer.bodies(ref(1), 2, { carried: true, wave: 3 });
  writer.bodies(ref(1), 5, { carried: true });
  writer.bodies(ref(1), 2);
  assert.deepEqual(calls, [[6, { carried: true }], [5, { carried: true }], [2, undefined]]);
});

test("a cloud's next trip is a new pilot, also when his first drop comes with him", () => {
  const cloud = (state) => squad(0, { wave: 0, ...state });
  const step = (...changes) => { named.apply(changes); return changes.find((c) => c.kind === "actor" && c.item.typeIndex === 0)?.state; };
  assert.deepEqual([step(cloud({ bodies: 1, roster: [1], placedAt: 1 }), actor(0, { placed: true, drop: { id: 1, squads: [ref(1)] } }))].map((s) => [s.placed, s.incarnation]), [[true, undefined]]);
  assert.equal(step(cloud({ bodies: 0, placedAt: 1 })).placed, false);
  const again = step(cloud({ bodies: 1, roster: [1], placedAt: 9 }), actor(0, { placed: true, drop: { id: 2, squads: [ref(1)] } }));
  assert.deepEqual([again.placed, again.incarnation], [true, 2]);
});

test("a member its script takes away and places again is a new one", () => {
  const step = (state) => { const changes = [actor(0, state)]; named.apply(changes); return changes[0].state; };
  assert.equal(step({ placed: true }).incarnation, undefined);
  assert.equal(step({ placed: false }).placed, false);
  assert.deepEqual([step({ placed: true })].map((s) => [s.placed, s.incarnation]), [[true, 2]]);
});

test("an order that goes out before the bodies does not cost a dropped squad its mark", () => {
  const drop = actor(0, { placed: true, drop: { id: 1, squads: [ref(1)] } });
  const out = carriers.apply([squad(1, { task: 1 }), drop, squad(1, { bodies: 3, roster: [3] })], 0);
  assert.deepEqual(out.filter((c) => c.kind === "squad").map((c) => c.state.spawnMode), [undefined, 3]);
});

test("an order, or the remove() of the dead, ahead of a respawn() is not its end", () => {
  carriers.placed(ref(1), "respawn");
  const out = carriers.apply([squad(1, { task: 1 }), squad(1, { bodies: 3, roster: [3] })], 0);
  assert.deepEqual(out.map((c) => c.state.spawnMode), [undefined, 2]);
});
