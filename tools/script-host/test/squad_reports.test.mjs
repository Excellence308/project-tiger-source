// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later

import assert from "node:assert/strict";
import { describe, it } from "node:test";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { staticMissingNatives, unansweredByName } from "../src/natives56578.mjs";
import { ScriptSet } from "../src/scripts.mjs";
import { ActivitySession } from "../src/session.mjs";
import { Sidecar } from "../src/sidecar.mjs";
import { SYNTHETIC_FILES } from "./synthetic.mjs";

const skip = findBullshcript() ? false : "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)";
const phase = "es/testland/test_cine/test_cine_mission2.esp";
const files = SYNTHETIC_FILES.map((file) => file.path !== phase ? file : {
  path: phase,
  text: `@member_counts({grunt: 2})
squad sq_guard

script init():
    pass

script complete():
    pass

script main():
    sq_guard.place()
    sleep_until(sq_guard.has_report())
    sleep_until(sq_guard.was_reported_alive())
    sleep_until(sq_guard.count_at_firing_area() == 0)
    sq_guard.place()
    sleep_until(sq_guard.has_report())
`,
});

async function start({ files: from = files, ...options } = {}) {
  const bs = await loadBullshcript();
  const scripts = new ScriptSet(bs.api, from);
  const s = await ActivitySession.create({
    activity: "test_cine", bs, emit: () => undefined, incidents: new IncidentTable(), phaseIndex: 1, scripts, ...options,
  });
  assert.deepEqual(s.loaded().compile_errors, []);
  s.handle({ type: "start" });
  s.handle({ key: "1", type: "player_spawned" });
  const tick = () => s.handle({ now: s.ticks + 1, type: "tick" });
  const trace = [];
  const changes = [];
  const sidecar = new Sidecar({ env: { D1_SCRIPTS_TRACE_CALLS: "1" }, logLua: false, write: (m) => {
    if (m.type === "trace") trace.push(m.text);
  } });
  const advance = () => {
    for (let i = 0; i < 30; i++) for (const msg of tick()) { sidecar.send(msg); if (msg.type === "rows") changes.push(...msg.changes); }
  };
  advance();
  const guard = () => s.runtime.objects.find((o) => o.row?.typeId === s.types.Squad);
  assert.ok(guard(), JSON.stringify(trace));
  const { bundle, typeIndex } = guard().row;
  const call = (method) => guard().invoke({ args: [], method })[0];
  const flags = () => [call("has_report"), call("was_reported_alive")];
  const report = (count) => s.handle({ bundle, count, type: "squad_alive", type_index: typeIndex });
  return { advance, bs, bundle, call, changes, flags, report, s, scripts, trace, typeIndex };
}

describe("client squad reports per placement", { skip }, () => {
  it("set_spawn_squad() goes out with the squad, from a script", async () => {
    const sent = async (order) => {
      const { bundle, changes, s, typeIndex } = await start({ files: files.map((f) => f.path !== phase ? f : { ...f, text: f.text.replace("    sq_guard.place()", `    ${order}\n    sq_guard.place()`) }) });
      return { from: changes.findLast((c) => c.kind === "squad").state.spawnFrom, own: { bundle, typeId: s.types.Squad, typeIndex } };
    };
    assert.equal((await sent("pass")).from, undefined);
    const { from, own } = await sent("sq_guard.set_spawn_squad(sq_guard)");
    assert.deepEqual(from, own);
  });

  // Chamber of Night, hosted, 27 December 2026: the ogre's count read 0 for 12 s while it fought.
  it("a count of 0 waits for the squad's own state, and for no more than 30 s", async (t) => {
    process.env.D1_AH_SCRIPTS_SQUAD_COUNTS = "1";
    t.after(() => { delete process.env.D1_AH_SCRIPTS_SQUAD_COUNTS; });
    const { advance, bundle, call, report, s, typeIndex } = await start();
    const state = (value) => s.handle({ bundle, state: value, type: "squad_state", type_index: typeIndex });
    const seconds = (n) => { for (let i = 0; i < n * s.tickHz; i++) s.handle({ now: s.ticks + 1, type: "tick" }); };
    report(1);
    report(0); // in one message with the state, before it
    state(2);
    seconds(5);
    assert.equal(call("alive_count"), 1, "it fights on");
    state(3);
    seconds(7);
    assert.equal(call("alive_count"), 1);
    state(1);
    assert.equal(call("alive_count"), 0, "finished: at once");
    report(2);
    state(2);
    report(0);
    seconds(3);
    report(1); // one of two fell: the 0 between was none
    seconds(70);
    assert.equal(call("alive_count"), 1);
    report(0);
    seconds(25);
    report(0); // said again: the wait goes on from the first
    assert.equal(call("alive_count"), 1);
    seconds(10);
    assert.equal(call("alive_count"), 0, "a state that never comes holds nothing for ever");
    advance();
  });

  it("a waiting 0 keeps its kill and its time, and says nothing of the next wave", async (t) => {
    process.env.D1_AH_SCRIPTS_SQUAD_COUNTS = "1";
    t.after(() => { delete process.env.D1_AH_SCRIPTS_SQUAD_COUNTS; });
    const { bundle, call, report, s, typeIndex } = await start({ killsFromAlive: true, killsGate: { after: 1, before: 3 } });
    const guard = s.runtime.objects.find((o) => o.row?.typeId === s.types.Squad);
    const state = (value) => s.handle({ bundle, state: value, type: "squad_state", type_index: typeIndex });
    const seconds = (n) => { for (let i = 0; i < n * s.tickHz; i++) s.handle({ now: s.ticks + 1, type: "tick" }); };
    let kills = 0;
    const credit = s.kills.credit.bind(s.kills);
    s.kills.credit = (...args) => { kills += args[2]; return credit(...args); };
    report(1);
    state(3);
    seconds(1);
    s.kills.onKillIncident(s.now / s.tickHz);
    report(0);
    assert.equal(kills, 1);
    seconds(8);
    state(1);
    assert.equal(kills, 1, "once");
    assert.equal(guard.invoke({ args: [3], method: "held_down" })[0], true, "down since the 0 came");

    report(2);
    state(3);
    report(0);
    seconds(2);
    guard.invoke({ args: [], method: "place" });
    state(1);
    assert.notEqual(call("alive_count"), 0, "the old wave's end");

    report(2);
    state(3);
    s.handle({ bundle, tally: [2], type: "squad_tally", type_index: typeIndex });
    report(0);
    assert.equal(call("alive_count"), 0, "its tally says that all are lost");
  });

  it("drops an inferred zero when the squad state returns to standing", async () => {
    const { bundle, call, flags, report, s, typeIndex } = await start();
    const state = (value) => s.handle({ bundle, state: value, type: "squad_state", type_index: typeIndex });
    state(2);
    state(1);
    assert.equal(call("alive_count"), 0);
    assert.deepEqual(flags(), [true, true]);
    state(3);
    assert.equal(call("alive_count"), 2);
    assert.equal(call("count_at_firing_area"), 2);
    assert.deepEqual(flags(), [true, true]);
    assert.equal(s.squadDown.size, 0);
    state(1);
    assert.equal(call("alive_count"), 0);
    report(0);
    state(3);
    assert.equal(call("alive_count"), 0, "an actual count takes precedence over a state change");
  });

  it("requires a standing state from the new placement before inferring a fall", async () => {
    const { bundle, call, flags, s, typeIndex } = await start();
    const state = (value) => s.handle({ bundle, state: value, type: "squad_state", type_index: typeIndex });
    state(2);
    call("place");
    state(1);
    assert.deepEqual(flags(), [false, false]);
    assert.equal(call("alive_count"), 2);
    state(2);
    state(1);
    assert.deepEqual(flags(), [true, true]);
    assert.equal(call("alive_count"), 0);
  });

  it("keeps the roster fallback separate from a first zero and remembers a positive count between polls", async () => {
    const { bs, bundle, call, flags, report, s, scripts, typeIndex } = await start();
    assert.deepEqual(staticMissingNatives(bs, scripts, [phase]), []);
    assert.deepEqual(unansweredByName(bs, scripts, [phase]), []);
    assert.deepEqual(flags(), [false, false]);
    assert.equal(call("alive_count"), 2);
    assert.equal(call("count_at_firing_area"), 2);
    s.handle({ bundle: bundle + 1, count: 2, type: "squad_alive", type_index: typeIndex });
    s.handle({ bundle, count: 1, type: "squad_combat", type_index: typeIndex });
    assert.deepEqual(flags(), [false, false]);
    report(0);
    assert.deepEqual(flags(), [true, false]);
    report(2);
    report(0);
    assert.deepEqual(flags(), [true, true]);
    assert.equal(call("count_at_firing_area"), 0);
  });

  it("traces changes from script polls and forgets the first wave on a same-size place()", async () => {
    const { advance, flags, report, s, trace } = await start({ killsFromAlive: true });
    report(0);
    advance();
    report(2);
    advance();
    assert.deepEqual(flags(), [true, true]);
    report(0);
    advance();
    assert.deepEqual(flags(), [false, false]);
    assert.deepEqual(s.missingNatives(), []);
    const polls = trace.filter((line) => line.startsWith("trace: squad ") && line.includes("() -> "));
    assert.deepEqual(polls.map((line) => line.split(":").at(-1)), [
      "has_report() -> false", "has_report() -> true", "was_reported_alive() -> false",
      "was_reported_alive() -> true", "has_report() -> false",
    ]);
  });

  it("clears on a hard wipe before the phase places the squad again", async () => {
    const { advance, flags, report, s } = await start();
    report(2);
    assert.deepEqual(flags(), [true, true]);
    s.handle({ type: "hard_wipe" });
    assert.equal(s.squadReports.size, 0);
    advance();
    assert.deepEqual(flags(), [false, false]);
    report(0);
    assert.deepEqual(flags(), [true, false]);
  });

  it("keeps history on a full respawn and resets it when a respawn adds bodies", async () => {
    const { call, flags, report } = await start();
    report(2);
    call("respawn");
    assert.deepEqual(flags(), [true, true]);
    report(0);
    call("respawn");
    assert.deepEqual(flags(), [false, false]);
  });

  it("keeps sessions separate and ignores direct runtime reports like those made by assist", async () => {
    const first = await start();
    const other = await start();
    first.report(2);
    other.s.runtime.reportSquadAlive({ bundle: other.bundle, typeIndex: other.typeIndex }, 2);
    other.s.runtime.reportSquadAlive({ bundle: other.bundle, typeIndex: other.typeIndex }, 0);
    assert.deepEqual(first.flags(), [true, true]);
    assert.deepEqual(other.flags(), [false, false]);
  });
});
