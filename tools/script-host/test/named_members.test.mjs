// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// named_members.mjs on synthetic content (made-up names and indices, no game data).

import assert from "node:assert/strict";
import { after, before, describe, it } from "node:test";
import { NamedMembers } from "../src/named_members.mjs";

const types = { Actor: 2, Squad: 1 };
const B = 0x1234;
const content = [{
  bundle: B,
  rows: [
    { name: "sq_walker", typeId: 1, typeIndex: 1, cells: [1] },
    { name: "sq_walker__walker", typeId: 2, typeIndex: 2 },
    { name: "sq_drones", typeId: 1, typeIndex: 3, cells: [1, 1] },
    { name: "sq_drones__drone01", typeId: 2, typeIndex: 4 },
    { name: "sq_drones__drone02", typeId: 2, typeIndex: 5 },
    { name: "sq_boss", typeId: 1, typeIndex: 6, cells: [1] },
    { name: "sq_boss__boss", typeId: 2, typeIndex: 7 },
    { name: "sq_mixed", typeId: 1, typeIndex: 8, cells: [1, 1, 1] },
    { name: "sq_mixed__captain", typeId: 2, typeIndex: 9 },
    { name: "sq_plain", typeId: 1, typeIndex: 10, cells: [3] },
  ],
}];
const squad = (typeIndex, state) => ({ item: { bundle: B, typeId: 1, typeIndex }, kind: "squad", state });
const actor = (typeIndex, state) => ({ item: { bundle: B, typeId: 2, typeIndex }, kind: "actor", state });
const objective = { bundle: B, typeId: 3, typeIndex: 0 };

describe("named members", () => {
  it("indexes members by their squad's name", () => {
    assert.equal(new NamedMembers(content, types).size, 5);
  });

  it("places a squad of named members as its members, not as unnamed bodies", () => {
    const n = new NamedMembers(content, types);
    const changes = [squad(1, { bodies: 1, objective, task: 0, taskInfluencer: 1, wave: 0 })];
    n.apply(changes);
    assert.equal(changes[0].state.bodies, 0);
    assert.notEqual(changes[0].state.placedAt ?? null, null);
    assert.equal(changes[0].state.task, 0);
    assert.deepEqual(changes.filter((c) => c.kind === "actor").map((c) => [c.item.typeIndex, c.state.placed]), [[2, true]]);
    const again = [squad(1, { bodies: 1, objective, task: 0, taskInfluencer: 1, wave: 0 })];
    n.apply(again);
    assert.equal(again.filter((c) => c.kind === "actor").length, 0, "a member is placed once");
  });

  describe("with D1_AH_SCRIPTS_SQUAD_GENERATION", () => {
    const was = process.env.D1_AH_SCRIPTS_SQUAD_GENERATION;
    before(() => { process.env.D1_AH_SCRIPTS_SQUAD_GENERATION = "1"; });
    after(() => { if (was === undefined) delete process.env.D1_AH_SCRIPTS_SQUAD_GENERATION; else process.env.D1_AH_SCRIPTS_SQUAD_GENERATION = was; });
    // what goes out about members, as [row, placed, incarnation]
    const out = (n, ...changes) => {
      n.apply(changes);
      return changes.filter((c) => c.kind === "actor").map((c) => [c.item.typeIndex, c.state.placed, c.state.incarnation ?? 1]);
    };
    const placed = (at, more) => squad(1, { bodies: 1, killed: 0, objective, placedAt: at, wave: 0, ...more });
    const two = { bundle: B, typeIndex: 2 };

    it("takes a squad's member away with it and brings a new one with its next placement", () => {
      const n = new NamedMembers(content, types);
      assert.deepEqual(out(n, placed(5)), [[2, true, 1]]);
      assert.deepEqual(out(n, placed(5, { task: 3 })), [], "a task is no placement");
      assert.deepEqual(out(n, placed(5, { bodies: 0 })), [[2, false, 1]]);
      assert.deepEqual(out(n, placed(9)), [[2, true, 2]]);
      assert.equal(n.scriptsOwn(two, 2), 1, "the scripts know it as their first");
      assert.equal(n.scriptsOwn(two, 1), 0, "a late report of the one before");
    });

    it("brings the member back after a hard wipe", () => {
      const n = new NamedMembers(content, types);
      out(n, placed(5));
      n.reportMember(two, true);
      n.wiped();
      assert.deepEqual(out(n, squad(1, { carried: false, wave: 1 })), [[2, false, 1]]);
      assert.deepEqual(out(n, placed(80, { wave: 1 })), [[2, true, 2]]);
    });

    it("brings a member the scripts placed back after a hard wipe, and with its squad", () => {
      const n = new NamedMembers(content, types);
      assert.deepEqual(out(n, placed(5), actor(2, { placed: true })), [[2, true, 1]]);
      assert.deepEqual(out(n, actor(2, { incarnation: 2, placed: true })), [[2, true, 2]]);
      n.wiped();
      assert.deepEqual(out(n, squad(1, { carried: false, wave: 1 }), actor(2, { incarnation: 2, placed: false })), [[2, false, 2]]);
      assert.deepEqual(out(n, placed(80, { wave: 1 })), [[2, true, 3]]);
      assert.equal(n.scriptsOwn(two, 3), 1);
    });

    it("brings a dead member back with respawn() and with its own first place(), not with an order", () => {
      const n = new NamedMembers(content, types);
      const dies = () => { n.reportMember(two, true); n.reportMember(two, false); };
      out(n, placed(5));
      dies();
      assert.deepEqual(out(n, placed(5, { task: 1 })), []);
      assert.deepEqual(out(n, placed(9, { bodies: 2 })), [[2, true, 2]]);
      dies();
      assert.deepEqual(out(n, actor(2, { commandScript: { atoms: [], cookie: 1 }, placed: true })), [[2, true, 2]]);
      assert.deepEqual(out(n, actor(2, { commandScript: { atoms: [], cookie: 1 }, placed: true })), [[2, true, 3]]);
    });

    it("sends orders to a member whose squad is gone without bringing it back", () => {
      const n = new NamedMembers(content, types);
      out(n, placed(5), actor(2, { placed: true }));
      assert.deepEqual(out(n, placed(5, { bodies: 0 })), [[2, false, 1]]);
      assert.deepEqual(out(n, actor(2, { commandScript: { atoms: [], cookie: 1 }, placed: true })), [[2, false, 1]]);
      assert.deepEqual(out(n, actor(2, { commandScript: { atoms: [], cookie: 1 }, incarnation: 2, placed: true })), [[2, true, 2]]);
    });

    it("leaves a killed squad's member to the squad's own kill", () => {
      const n = new NamedMembers(content, types);
      out(n, placed(5));
      assert.deepEqual(out(n, placed(5, { killed: 1 })), []);
      assert.deepEqual(out(n, placed(9, { bodies: 2, killed: 1 })), [[2, true, 2]]);
    });
  });

  it("leaves a member the script holds back for its own place()", () => {
    const n = new NamedMembers(content, types);
    const changes = [actor(7, { placed: false }), squad(6, { bodies: 1, objective, wave: 0 })];
    n.apply(changes);
    assert.equal(changes.find((c) => c.kind === "squad").state.bodies, 0);
    assert.equal(changes.filter((c) => c.kind === "actor").length, 1, "only the script's own placed: false");
  });

  it("sends a squad placed once its script places one of its members", () => {
    const n = new NamedMembers(content, types);
    n.apply([squad(3, { objective, task: 2, taskInfluencer: 3, wave: 0 })]);
    const changes = [actor(4, { placed: true })];
    n.apply(changes);
    const sq = changes.find((c) => c.kind === "squad");
    assert.ok(sq, "the squad goes out again");
    assert.notEqual(sq.state.placedAt ?? null, null);
    assert.deepEqual([sq.state.task, sq.state.taskInfluencer], [2, 3]);
    const later = [squad(3, { objective, task: 2, taskInfluencer: 3, wave: 0 })];
    n.apply(later);
    assert.notEqual(later[0].state.placedAt ?? null, null, "and stays placed in later changes");
  });

  it("leaves squads with unnamed cells, and squads without members, as the script placed them", () => {
    const n = new NamedMembers(content, types);
    const changes = [squad(8, { bodies: 3, wave: 0 }), squad(10, { bodies: 3, wave: 0 })];
    n.apply(changes);
    assert.deepEqual(changes.map((c) => c.state.bodies), [3, 3]);
    assert.equal(changes.length, 2);
  });

  it("keeps a squad counted while its named member reports alive", () => {
    const n = new NamedMembers(content, types);
    const sq = { bundle: B, typeIndex: 6 };
    assert.equal(n.squadCount(sq, 0), 0, "no member report: 0 holds");
    n.reportMember({ bundle: B, typeIndex: 7 }, true);
    assert.equal(n.squadCount(sq, 0), 1, "the boss reports alive: the squad is not empty");
    assert.equal(n.squadCount(sq, 2), 2, "a count above 0 is the client's");
    n.reportMember({ bundle: B, typeIndex: 7 }, false);
    assert.equal(n.squadCount(sq, 0), 0, "the boss is down: 0 holds");
    assert.equal(n.squadCount({ bundle: B, typeIndex: 10 }, 0), 0, "a squad without members is as reported");
  });

  it("names the squad whose 0 came before its member's own death report", () => {
    const n = new NamedMembers(content, types);
    const sq = { bundle: B, typeIndex: 6 };
    const boss = { bundle: B, typeIndex: 7 };
    n.reportMember(boss, true);
    assert.equal(n.squadCount(sq, 0), 1, "the client's 0 while the boss stands is held");
    assert.deepEqual(n.reportMember(boss, false), { bundle: B, typeIndex: 6 }, "the boss goes down after it: counted again");
    assert.equal(n.squadCount(sq, 0), 0, "and now 0 holds");
    assert.equal(n.reportMember(boss, false), undefined, "a second down report changes nothing");
    n.reportMember(boss, true);
    n.squadCount(sq, 1);
    assert.equal(n.reportMember(boss, false), undefined, "the client's last count was 1: its own 0 will follow");
    n.reportMember(boss, true);
    n.squadCount(sq, 0);
    n.placed(sq);
    assert.equal(n.reportMember(boss, false), undefined, "a new placement forgets the wave before's 0");
  });

  it("a new placement drops the wave before's alive reports", () => {
    const n = new NamedMembers(content, types);
    const sq = { bundle: B, typeIndex: 6 };
    n.reportMember({ bundle: B, typeIndex: 7 }, true);
    n.placed(sq);
    assert.equal(n.squadCount(sq, 0), 0, "a stale alive report does not hold the 0");
  });

  it("does nothing without row names", () => {
    const n = new NamedMembers([{ bundle: B, rows: [{ typeId: 1, typeIndex: 1 }] }], types);
    const changes = [squad(1, { bodies: 1, wave: 0 })];
    n.apply(changes);
    assert.equal(changes[0].state.bodies, 1);
  });
});
