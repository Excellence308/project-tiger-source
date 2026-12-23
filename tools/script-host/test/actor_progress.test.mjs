// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

import assert from "node:assert/strict";
import { it } from "node:test";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet } from "../src/scripts.mjs";
import { ActivitySession } from "../src/session.mjs";
import { SYNTHETIC_FILES } from "./synthetic.mjs";

// Both behaviours are off unless their knob is set; these tests turn them on (the last line checks off).
process.env.D1_AH_SCRIPTS_MEMBER_STATES = "1";
process.env.D1_AH_SCRIPTS_PROGRESS = "1";

it("advances only the actor command named by a current, successful report", {
  skip: findBullshcript() ? false : "no built BullShcript checkout",
}, async () => {
  const bs = await loadBullshcript();
  const s = await ActivitySession.create({
    activity: "test_cine", bs, emit: () => undefined, incidents: new IncidentTable(),
    scripts: new ScriptSet(bs.api, SYNTHETIC_FILES),
  });
  s.handle({ type: "start" });
  const item = { bundle: 7, typeIndex: 2 };
  const key = bs.api.itemKey(item.bundle, item.typeIndex);
  const send = (overrides = {}) => s.handle({
    type: "actor_state", bundle: item.bundle, type_index: item.typeIndex,
    generation: 2, cookie: 8, failed: false, pc: 1, ...overrides,
  });
  const progress = () => s.runtime.world.at(key)?.actorCommandScript;
  const write = (state) => s.runtime.options.onItemChange({ kind: "actor", item, state });
  send();
  assert.equal(progress(), undefined);
  write({ placed: true, incarnation: 2, commandScript: { cookie: 8, atoms: [{}, {}] } });
  for (const override of [{ generation: 1 }, { cookie: 7 }, { failed: true }, { pc: -1 }, { pc: 3 }]) {
    send(override);
    assert.equal(progress(), undefined);
  }
  send();
  assert.equal(progress()?.cookieRunning, 8);
  assert.equal(progress()?.pcReached, 1);
  assert.equal(progress()?.heartbeat, undefined, "a host that sends no heartbeat leaves it unset");
  send({ pc: 2, heartbeat: 4 });
  assert.equal(progress()?.pcReached, 2);
  assert.equal(progress()?.heartbeat, 4);
  write({ placed: true, incarnation: 2, commandScript: { cookie: 8, atoms: [{}, {}] } });
  send({ pc: 1 });
  assert.equal(progress()?.pcReached, 2, "a repeated write and delayed report cannot rewind progress");
  write({ placed: false });
  send({ pc: 0 });
  assert.equal(progress()?.pcReached, 2, "a removed actor ignores late reports");
  write({ placed: true, incarnation: 3, commandScript: { cookie: 0x80000009, atoms: [{}] } });
  send({ generation: 3, cookie: 9 });
  assert.equal(progress()?.cookieRunning, 0x80000009, "wire cookie is compared after masking");
  s.handle({ type: "hard_wipe" });
  send({ generation: 3, cookie: 9, pc: 0 });
  assert.notEqual(progress()?.pcReached, 0, "a wipe invalidates an issued command");
  const out = s.handle({ type: "passenger_state", bundle: 7, type_index: 3, generation: 2, passenger: null });
  assert.equal(out.some((message) => message.type === "error"), false);
  const seat = { bundle: 7, typeIndex: 3 };
  const rider = { bundle: 7, typeId: s.types.Actor, typeIndex: 2 };
  const changeSeat = (state) => {
    s.runtime.options.onItemChange({ kind: "passenger", item: seat, state });
    return s.handle({ type: "tick", now: s.ticks + 1 }).flatMap((m) => m.changes ?? [])
      .find((change) => change.kind === "passenger")?.state;
  };
  const acknowledge = (generation, passenger) => s.handle({
    type: "passenger_state", bundle: seat.bundle, type_index: seat.typeIndex, generation, passenger,
  }).some((m) => m.type === "log" && m.text.includes(" reported "));
  assert.deepEqual(changeSeat({ state: 1, passenger: rider }), { generation: 1, passenger: rider });
  assert.equal(acknowledge(1, null), false);
  assert.equal(acknowledge(1, rider), true);
  assert.equal(acknowledge(1, rider), false);
  assert.deepEqual(changeSeat({ state: 2 }), { generation: 2, passenger: null });
  assert.equal(acknowledge(1, rider), false);
  assert.equal(acknowledge(2, null), true);
});

it("forwards valid direct objective counters in the 56578 encoder's shape", {
  skip: findBullshcript() ? false : "no built BullShcript checkout",
}, async () => {
  const bs = await loadBullshcript();
  const s = await ActivitySession.create({
    activity: "test_cine", bs, emit: () => undefined, incidents: new IncidentTable(),
    scripts: new ScriptSet(bs.api, SYNTHETIC_FILES),
  });
  s.handle({ type: "start" });
  const item = { bundle: 7, typeIndex: 2 };
  const send = (state) => {
    s.runtime.options.onItemChange({ kind: "playerObjective", item, state });
    return s.handle({ type: "tick", now: s.ticks + 1 }).flatMap((m) => m.changes ?? [])
      .find((c) => c.kind === "playerObjective" && c.item.bundle === item.bundle).state;
  };
  assert.deepEqual(send({ state: 2, progress: { min: 1, max: 3 } }), { state: 2, progress: { current: 1, total: 3 } });
  const source = { bundle: 7, typeId: s.types.Squad, typeIndex: 2 };
  assert.deepEqual(send({ state: 2, progress: { min: 1, max: 3 }, progressItem: source }), { state: 2, progressItem: source });
  assert.deepEqual(send({ state: 2, progress: { min: 1, max: -1 } }), { state: 2 });
  process.env.D1_AH_SCRIPTS_PROGRESS = "";
  assert.deepEqual(send({ state: 2, progress: { min: 1, max: 3 } }), { state: 2, progress: { min: 1, max: 3 } }, "knob off: sent as before");
  process.env.D1_AH_SCRIPTS_PROGRESS = "1";
});

it("gives is_bound() a named member's own state report", {
  skip: findBullshcript() ? false : "no built BullShcript checkout",
}, async () => {
  const bs = await loadBullshcript();
  const s = await ActivitySession.create({
    activity: "test_cine", bs, emit: () => undefined, incidents: new IncidentTable(),
    scripts: new ScriptSet(bs.api, SYNTHETIC_FILES),
  });
  s.handle({ type: "start" });
  const item = { bundle: 7, typeIndex: 4 };
  const bound = () => s.runtime.world.at(bs.api.itemKey(item.bundle, item.typeIndex))?.actorBound;
  const send = (generation, failed) => s.handle({
    type: "actor_state", bundle: item.bundle, type_index: item.typeIndex, generation, cookie: 0, failed, pc: 0,
  });
  send(0, false);
  assert.equal(bound(), undefined, "generation 0: the member was never placed");
  send(1, false);
  assert.deepEqual(bound(), { flag7: false, flag8: true });
  send(1, true);
  assert.deepEqual(bound(), { flag7: true, flag8: false });
});

it("takes a state 1 after 2 or 3 as a count of 0 when the placement had no count (D1_AH_SCRIPTS_SQUAD_COUNTS)", {
  skip: findBullshcript() ? false : "no built BullShcript checkout",
}, async () => {
  process.env.D1_AH_SCRIPTS_SQUAD_COUNTS = "1";
  try {
    const bs = await loadBullshcript();
    const s = await ActivitySession.create({
      activity: "test_cine", bs, emit: () => undefined, incidents: new IncidentTable(),
      scripts: new ScriptSet(bs.api, SYNTHETIC_FILES),
    });
    s.handle({ type: "start" });
    const sq = { bundle: 7, typeIndex: 9 };
    const key = bs.api.itemKey(sq.bundle, sq.typeIndex);
    const alive = () => s.runtime.world.at(key)?.squadAlive;
    const state = (st) => s.handle({ type: "squad_state", bundle: sq.bundle, type_index: sq.typeIndex, state: st });
    // a squad placed again after counting down in the wave before (its record still holds that 0)
    s.handle({ type: "squad_alive", bundle: sq.bundle, type_index: sq.typeIndex, count: 0 });
    s.sincePlaced.set(key, { placedAt: 2, up: false, counted: false });
    s.runtime.world.at(key).squadAlive = 4;
    state(1);
    assert.equal(alive(), 4, "a state 1 before any 2 or 3 says nothing");
    state(2);
    state(3);
    state(1);
    assert.equal(alive(), 0, "up, then state 1, no count this placement: 0");
    // with a count this placement, the counts decide
    s.sincePlaced.set(key, { placedAt: 3, up: false, counted: false });
    s.handle({ type: "squad_alive", bundle: sq.bundle, type_index: sq.typeIndex, count: 2 });
    state(2);
    state(1);
    assert.equal(alive(), 2, "a counted placement ignores the state");
  } finally {
    delete process.env.D1_AH_SCRIPTS_SQUAD_COUNTS;
  }
});
