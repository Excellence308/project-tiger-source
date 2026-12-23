// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// kills_from_alive with the kill-incident gate (D1_SCRIPTS_KILLS_FROM_ALIVE_GATE=1): a drop is credited only with a kill incident
// ("kill" 1825) just before it or just after it. Offline: unit level only.

import assert from "node:assert/strict";
import { describe, it } from "node:test";
import { KILLS_GATE, KillsFromAlive, killsGateEnv } from "../src/kills_from_alive.mjs";

const make = (gate = KILLS_GATE) => {
  const calls = [];
  const k = new KillsFromAlive({ gate, identOf: () => 7, kill: () => calls.push("kill"), squadKill: (i) => calls.push(`squad ${i}`) });
  return { calls, k };
};

describe("kills_from_alive gate", () => {
  it("ages incident-only traffic without waiting for a count drop", () => {
    const { calls, k } = make({ before: 3, after: 1 });
    for (let t = 0; t < 256; t++) k.onKillIncident(t);
    assert.deepEqual(k.tokens, [252, 253, 254, 255]); // includes the three-second boundary
    assert.deepEqual(calls, []);
    k.onAlive("a:1", 8, 255); // first report, not itself a loss
    assert.equal(k.onAlive("a:1", 3, 255), 4);
    assert.equal(calls.length, 8); // one squad credit and one kill per matched incident
  });

  it("ages drop-only traffic without waiting for an incident", () => {
    const { calls, k } = make({ before: 3, after: 1 });
    k.onAlive("a:1", 257, 0);
    for (let t = 1; t <= 256; t++) k.onAlive("a:1", 257 - t, t);
    assert.deepEqual(k.owed.map(o => o.at), [255, 256]); // includes the one-second boundary
    assert.deepEqual(calls, []);
    assert.equal(k.onKillIncident(256), 1);
    assert.equal(k.onKillIncident(256), 1);
    assert.equal(k.onKillIncident(256), 0);
    assert.equal(calls.length, 4);
  });

  it("prunes both lists on an unchanged count, without credit just outside the windows", () => {
    const { calls, k } = make({ before: 3, after: 1 });
    k.onAlive("a:1", 1, 0);
    k.onAlive("a:1", 0, 1);
    k.onAlive("a:1", 0, 2.125);
    assert.equal(k.owed.length, 0);
    k.onKillIncident(3);
    k.onAlive("a:1", 0, 6.125);
    assert.equal(k.tokens.length, 0);
    assert.deepEqual(calls, []);
  });

  it("credits a drop that follows a kill incident", () => {
    const { calls, k } = make();
    k.onAlive("a:1", 1, 0);
    k.onKillIncident(10);
    assert.equal(k.onAlive("a:1", 0, 10.2), 1);
    assert.deepEqual(calls, ["squad 7", "kill"]);
  });
  it("credits a drop that a kill incident follows within the window", () => {
    const { calls, k } = make();
    k.onAlive("a:1", 1, 0);
    assert.equal(k.onAlive("a:1", 0, 10), 0);
    assert.equal(k.onKillIncident(10.4), 1);
    assert.deepEqual(calls, ["squad 7", "kill"]);
  });
  it("never credits a drop no kill incident goes with (unload, teleport)", () => {
    const { calls, k } = make();
    k.onAlive("a:1", 2, 0);
    k.onAlive("a:1", 0, 50);
    assert.equal(k.onKillIncident(60), 0); // too late
    assert.deepEqual(calls, []);
  });
  it("credits one member per kill incident", () => {
    const { calls, k } = make();
    k.onAlive("a:1", 3, 0);
    k.onKillIncident(5);
    assert.equal(k.onAlive("a:1", 1, 5.1), 1);
    assert.equal(calls.length, 2);
  });
  it("does nothing without the gate (the ungated behaviour is unchanged)", () => {
    const calls = [];
    const k = new KillsFromAlive({ identOf: () => 7, kill: () => calls.push("kill"), squadKill: () => calls.push("sk") });
    k.onAlive("a:1", 1);
    assert.equal(k.onKillIncident(1), 0);
    assert.equal(k.onAlive("a:1", 0), 1);
  });
  it("the gate is on whenever the derivation is, unless D1_SCRIPTS_KILLS_FROM_ALIVE_GATE=0", () => {
    assert.equal(killsGateEnv({}), true);
    assert.equal(killsGateEnv({ D1_SCRIPTS_KILLS_FROM_ALIVE_GATE: "" }), true);
    assert.equal(killsGateEnv({ D1_SCRIPTS_KILLS_FROM_ALIVE_GATE: "1" }), true);
    assert.equal(killsGateEnv({ D1_SCRIPTS_KILLS_FROM_ALIVE_GATE: "0" }), false);
  });
  it("a drop owed to a squad the script then removes is not credited by a late incident", () => {
    const { calls, k } = make();
    k.onAlive("1:1", 1, 0);
    k.onAlive("1:1", 0, 10);
    k.onChange({ item: { bundle: 1, typeIndex: 1 }, kind: "squad", state: { killed: 1 } }, undefined);
    assert.equal(k.onKillIncident(10.3), 0);
    assert.deepEqual(calls, []);
  });
});
