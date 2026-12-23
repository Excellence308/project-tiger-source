// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Cerberus Vae III's console and fights, replayed on the content export (D1_BUNDLES_DIR; skips without it) with no lab assist, on
// the script clock: the prompt is offered, a use starts what follows, and the console does not block the strike.
// Offline: nothing here says a prompt shows or the strike works in game.
import assert from "node:assert/strict";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const W = "mars_portal_2";
const FOLDER = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578", W);
const file = bundlesPathFor(W);

async function start(phaseIndex = 0, assist) {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(file);
  const { scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, FOLDER), bundles);
  const s = await ActivitySession.create({ activity: W, bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex, scripts, assist });
  const sent = [];
  const take = (out) => sent.push(...out);
  take(s.handle({ type: "start" }));
  take(s.handle({ key: "0", type: "player_spawned" }));
  const advance = (seconds) => { for (let i = 0; i < seconds * s.tickHz; i++) take(s.handle({ now: s.ticks + 1, type: "tick" })); };
  advance(1);
  const rows = bundles.bundles.flatMap((b) => b.rows.map((r) => ({ ...r, bundle: b.bundle })));
  const row = (name) => {
    const r = rows.find((x) => x.name === name);
    assert.ok(r, `row ${name}`);
    return r;
  };
  const changes = (name) => sent.filter((m) => m.type === "rows").flatMap((m) => m.changes)
    .filter((c) => c.item.bundle === row(name).bundle && c.item.typeIndex === row(name).typeIndex);
  const placed = (squad) => changes(squad).some((c) => c.kind === "squad" && c.state.bodies > 0);
  const tell = (type, name, more) => take(s.handle({ type, bundle: row(name).bundle, type_index: row(name).typeIndex, ...more }));
  const use = (name) => take(s.handle({ names: [row(`${name}._object`).importIdent], type: "interaction" }));
  // the placement's activity flag, on and then cleared, is what the scan prompt is offered with
  const flags = () => sent.filter((m) => m.type === "activity_flag").map((m) => m.active);
  const phases = () => sent.filter((m) => m.type === "phase").map((m) => m.name);
  return { advance, changes, flags, phases, placed, tell, use };
}

const DOOR = "o_mesa_gatehouse_door";
const FIRST = "sq_cave_entry_left_anchor";
const LAST = "sq_cave_exit_back_anchor";

describe("Cerberus Vae III's console", { skip: !file && `D1_BUNDLES_DIR is not set to the content export folder holding ${W}.json` }, () => {
  it("offers the mesa garage's console under the objective's identifier and holds the cave until it is used", async () => {
    const t = await start();
    t.advance(30);
    assert.ok(t.changes("pf_obj_mesa_garage_placement._object").length > 0, "the console is created");
    assert.ok(t.changes("pf_obj_mesa_garage_placement._object_filter").length > 0, "with its player filter");
    assert.deepEqual(t.flags(), [true]);
    assert.ok(!t.placed(FIRST));
    const before = t.changes(DOOR).length;
    t.use("pf_obj_mesa_garage_placement");
    t.advance(5);
    assert.deepEqual(t.flags(), [true, false], "the scan ends");
    assert.ok(t.changes(DOOR).length > before, "the door goes");
    assert.ok(t.placed(FIRST), "the cave starts");
  });

  it("starts by itself 45 s after the party is at the garage", async () => {
    const t = await start();
    t.advance(30);
    t.tell("player_monitor", "pm_strike2_mesa_garage", { count: 1 });
    t.advance(42);
    assert.ok(!t.placed(FIRST), "not just before");
    t.advance(6);
    assert.ok(t.placed(FIRST), "just after");
  });

  it("starts 180 s after the announce when the garage's monitor never reports", async () => {
    const t = await start();
    t.advance(177);
    assert.ok(!t.placed(FIRST), "not just before");
    t.advance(6);
    assert.ok(t.placed(FIRST), "just after");
  });

  it("never starts the next wave on a live fight", async () => {
    const t = await start();
    t.advance(30);
    t.use("pf_obj_mesa_garage_placement");
    t.advance(5);
    t.tell("squad_alive", FIRST, { count: 1 });
    t.advance(1800);
    assert.ok(!t.placed(LAST));
  });
});

// The fights (ours, from videos of the original): who is placed when, and what each phase waits for.
describe("Cerberus Vae III's fights", { skip: !file && `D1_BUNDLES_DIR is not set to the content export folder holding ${W}.json` }, () => {
  const KILL = "phase02_gatehouse_outer_outpost.pf_obj_gatehouse_outer_kill_squad._player_objective";
  // A death as the client reports it: a dead cell in the squad's tally and a count of 0 (a count alone leaves a named member up).
  const fell = (t, squad) => {
    t.tell("squad_tally", squad, { tally: [1] });
    t.tell("squad_alive", squad, { count: 0 });
    t.advance(2);
  };
  const counts = (t) => [...new Set(t.changes(KILL).map((c) => JSON.stringify(c.state.progress)).filter(Boolean))].length;

  it("places the outpost's guards one after another, the first as the objective appears", async () => {
    const t = await start(2);
    t.tell("trigger", "phase02_gatehouse_outer_outpost.pt_phalanx_objective");
    t.advance(1);
    assert.ok(t.changes(KILL).length > 0, "the objective is announced");
    assert.ok(t.placed("sq_outpost_platform_anchor"), "with the first guard");
    t.advance(100);
    assert.ok(!t.placed("sq_outpost_drop_anchor1"), "not before he falls");
    fell(t, "sq_outpost_platform_anchor");
    assert.ok(t.placed("sq_outpost_drop_anchor1") && !t.placed("sq_outpost_push_anchor2"));
    fell(t, "sq_outpost_drop_anchor1");
    assert.ok(t.placed("sq_outpost_push_anchor2"));
    assert.ok(!t.phases().includes("phase03_gatehouse_outer_tank"));
    fell(t, "sq_outpost_push_anchor2");
    t.advance(40);
    assert.ok(t.phases().includes("phase03_gatehouse_outer_tank"), "the third guard ends the phase");
    assert.equal(counts(t), 4, "the counter shows 0 to 3");
  });

  it("waits for a guard who stands, with no limit, and takes his squad's count of 0 for his death", async () => {
    const t = await start(2);
    t.tell("trigger", "phase02_gatehouse_outer_outpost.pt_phalanx_objective");
    t.advance(600);
    assert.ok(!t.placed("sq_outpost_drop_anchor1"), "nothing advances with the first guard alive");
    assert.equal(counts(t), 1, "still 0 of 3");
    fell(t, "sq_outpost_platform_anchor");
    t.advance(35);
    t.tell("squad_alive", "sq_outpost_drop_anchor1", { count: 1 });
    t.advance(2);
    t.tell("squad_alive", "sq_outpost_drop_anchor1", { count: 0 });
    t.advance(2);
    assert.ok(t.placed("sq_outpost_push_anchor2"));
    assert.equal(counts(t), 3, "2 of 3");
  });

  it("has the Goliath in the arena from the start", async () => {
    const t = await start(3);
    t.advance(1);
    assert.ok(t.placed("sq_arena_major") && t.placed("sq_arena_support3"));
  });

  it("has Ta'aurc in the repair bay on entry and ends on his death with a wave alive", async () => {
    const t = await start(5);
    t.advance(20);
    for (const name of ["anchor1", "support1", "support2", "support3"]) fell(t, `sq_staging_${name}`);
    t.advance(20);
    assert.ok(!t.placed("sq_repair_ultra_gladiator"), "not before the party is in the bay");
    t.tell("trigger", "pt_staging_repair_trans");
    t.advance(2);
    assert.ok(t.placed("sq_repair_ultra_gladiator") && t.placed("sq_repair_resident_support2"));
    assert.ok(!t.placed("sq_repair_ultra_support1"));
    for (const name of ["anchor1", "support1", "support2"]) fell(t, `sq_repair_resident_${name}`);
    assert.ok(t.placed("sq_repair_ultra_support1"), "the next wave");
    fell(t, "sq_repair_ultra_gladiator");
    t.advance(40);
    assert.ok(t.phases().includes("phase06_postgame_wrapup"), "his death ends the phase");
    for (const name of ["ultra_support1", "ultra_support1a", "reinforce_support1"]) fell(t, `sq_repair_${name}`);
    assert.ok(!t.placed("sq_repair_ultra_reinf_anchor1"), "no further wave");
  });
});
