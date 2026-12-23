// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Devils' Lair's refinery step, replayed on the content export (D1_BUNDLES_DIR; skips without it) with no lab assist, on the
// script clock: the waves wait for the console, no squad blocks the step, and Sepiks's adds stop with him. Offline: nothing here says the step works in game.
import assert from "node:assert/strict";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const W = "cosmo_portal_1";
const FOLDER = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578", W);
const file = bundlesPathFor(W);
const TRASH = ["sq_trash01_hive01", "sq_trash01_hive02", "sq_trash01_hive03", "sq_trash01_fallen01", "sq_playfight_fallen01", "sq_playfight_fallen02", "sq_playfight_hive01", "sq_playfight_hive02"];

async function start(phaseIndex = 2) {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(file);
  const { scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, FOLDER), bundles);
  const s = await ActivitySession.create({ activity: W, bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex, scripts });
  const logs = [];
  const updates = []; // the row changes of each handled message: one update to the client
  const take = (out) => {
    logs.push(...out.filter((m) => m.type === "log").map((m) => m.text));
    updates.push(out.filter((m) => m.type === "rows").flatMap((m) => m.changes));
  };
  take(s.handle({ type: "start" }));
  take(s.handle({ key: "0", type: "player_spawned" }));
  const advance = (seconds) => { for (let i = 0; i < seconds * s.tickHz; i++) take(s.handle({ now: s.ticks + 1, type: "tick" })); };
  advance(1);
  const report = (name, count) => {
    const o = s.runtime.objects.find((x) => x.row?.typeId === s.types.Squad && x.path?.endsWith(name));
    assert.ok(o, `squad ${name}`);
    take(s.handle({ bundle: o.row.bundle, count, type: "squad_alive", type_index: o.row.typeIndex }));
  };
  const use = () => {
    const rows = bundles.bundles.flatMap((b) => b.rows);
    take(s.handle({ names: [rows.find((r) => r.name === "sp_placement_array._object").importIdent], type: "interaction" }));
  };
  // a squad's wait writes a line when it starts, so these lines say which waits the step has reached
  const waiting = (name) => logs.some((t) => t.includes(`waiting for ${name} to be`));
  const now = () => s.runtime.now;
  // a named member's death edge, as the client's actor report says it
  const spend = (name) => {
    const o = s.runtime.objects.find((x) => x.path?.endsWith(name));
    assert.ok(o, `member ${name}`);
    take(s.handle({ bundle: o.row.bundle, flag7: true, flag8: false, type: "actor_bound", type_index: o.row.typeIndex }));
  };
  const rows = bundles.bundles.flatMap((b) => b.rows.map((r) => ({ ...r, bundle: b.bundle })));
  return { advance, rows, updates, logs, now, report, spend, use, waiting };
}

describe("The Devils' Lair's refinery console and waves", { skip: !file && `D1_BUNDLES_DIR is not set to the content export folder holding ${W}.json` }, () => {
  // wave 1 is out once the 15 s wait for 01a and 01b to be reported has ended and the threshold wait has begun
  const waveOne = (t) => t.waiting("sq_objective_fallen01a");

  it("holds the waves until the console's fallback, 180 s after the fight before it", async () => {
    const t = await start();
    const moved = () => t.logs.some((l) => l.includes("device position 0.1")); // the console's own answer to the release
    t.advance(30);
    for (const sq of TRASH) t.report(sq, 1);
    t.advance(100);
    assert.ok(!moved(), "nothing while the fight before the console stands");
    for (const sq of TRASH) t.report(sq, 0);
    while (!TRASH.every((sq) => t.logs.some((l) => l.includes(`${sq} fell`)))) {
      assert.ok(t.now() < 200, "the fight before the console ends");
      t.advance(1);
    }
    t.advance(177);
    assert.ok(!moved(), "not released just before 180 s");
    t.advance(6);
    assert.ok(moved(), "released just after 180 s");
    t.advance(30);
    assert.ok(waveOne(t), "the fallback starts the waves");
  });

  it("places 01c only once one of 01a and 01b's four has died", async () => {
    const t = await start();
    t.advance(30);
    t.use();
    t.advance(30);
    t.report("sq_objective_fallen01a", 2);
    t.report("sq_objective_fallen01b", 2);
    t.advance(20);
    assert.ok(!t.waiting("sq_objective_fallen01c"), "held with all four alive");
    t.report("sq_objective_fallen01a", 1);
    t.advance(5);
    assert.ok(t.waiting("sq_objective_fallen01c"));
  });

  it("starts the waves on a use", async () => {
    const t = await start();
    t.advance(30);
    assert.ok(!waveOne(t));
    t.use();
    t.advance(30);
    assert.ok(waveOne(t));
  });

  // D1_AH_SCRIPTS_NAMED_SQUADS=1, as the hosted sessions run: the squads' own place() sends their named members
  it("sends both Shank squads placed, their members one per squad per update, all eight, before the first web falls", async () => {
    process.env.D1_AH_SCRIPTS_NAMED_SQUADS = "1";
    let t;
    try {
      t = await start();
    } finally {
      delete process.env.D1_AH_SCRIPTS_NAMED_SQUADS;
    }
    t.advance(30);
    t.use();
    t.advance(30);
    for (const sq of ["a", "b", "c"]) t.report(`sq_objective_fallen01${sq}`, 2);
    for (const sq of ["a", "b", "c"]) t.report(`sq_objective_fallen01${sq}`, 0);
    t.advance(500);
    const members = t.rows.filter((r) => /^sq_objective_fallen01[de]__shank0\d$/.test(r.name));
    const squads = t.rows.filter((r) => /^sq_objective_fallen01[de]$/.test(r.name));
    const of = (list, c) => list.find((r) => r.bundle === c.item.bundle && r.typeIndex === c.item.typeIndex)?.name;
    const placed = new Set();
    const rowsSent = new Set();
    for (const changes of t.updates) {
      for (const c of changes) if (c.kind === "squad" && c.state.placedAt != null && of(squads, c)) rowsSent.add(of(squads, c));
      const now = changes.filter((c) => c.kind === "actor" && c.state.placed === true).map((c) => of(members, c)).filter(Boolean);
      assert.equal(new Set(now.map((n) => n.split("__")[0])).size, now.length, `one update places ${now}`);
      for (const n of now) {
        assert.ok(rowsSent.has(n.split("__")[0]), `${n} goes out after its squad's row`);
        placed.add(n);
      }
    }
    assert.equal(rowsSent.size, 2);
    assert.equal(placed.size, 8);
    assert.ok(t.waiting("sq_objective_fallen02a"), "the first web is down and the next wave is out");
  });

  it("releases at the cap on a squad that never dies", async () => {
    const t = await start();
    t.advance(30);
    t.use();
    t.advance(30);
    const stuck = "sq_objective_fallen01a";
    t.report(stuck, 2);
    assert.ok(!t.waiting("sq_objective_suppressors01"), "held on the standing squad");
    // 240 s for 01c's release, 240 s for 01a-c, then the Shanks and the suppressors
    t.advance(240 * 2 + 90 + 240 + 30);
    assert.ok(t.waiting("sq_objective_fallen02a"), "the first web is down and the next wave is out");
    assert.ok(!t.logs.some((l) => l.includes(`${stuck} fell`)), "with the survivor left");
  });

  it("places no further adds once Sepiks is dead", async () => {
    const t = await start(6);
    t.advance(30);
    assert.ok(t.waiting("sq_bossbattle_reinf01"), "the first adds are out");
    t.report("sq_bossbattle_boss01", 1);
    t.report("sq_bossbattle_boss01", 0);
    t.spend("sq_bossbattle_boss01__servitor");
    t.advance(600);
    assert.ok(t.logs.some((l) => l.includes("sq_bossbattle_boss01 fell")), "the boss is dead");
    assert.ok(!t.waiting("sq_bossbattle_reinf02"));
  });
});
