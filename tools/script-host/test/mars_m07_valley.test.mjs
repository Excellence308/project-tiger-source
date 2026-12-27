// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Black Garden (act_mars_m07_lowergarden, activity 204), phase 2, the valley. The kill is the Vex gate's defenders (scp_vexcloud_gate._squad[0..5] of the
// valley bundle 0x866b68df, picked by name, ours), placed once the goto's trigger has fired; the two psions of the checkpoint stay ambient. A client that loads
// no enemies there never reports them, so the kill is let go 90 s after placing them (ours). The text test needs
// nothing private; the replay needs BullShcript and the private content export (D1_BUNDLES_DIR) and skips without them, saying so. The replay is offline
// and synthetic: its client reports no squad at all and fires every armed trigger. Nothing here says the mission works in game.

import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { flagDecls, flagStartup, PLAYER_FLAGS } from "../tools/strike-gen/player_flags.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");
const W = "act_mars_m07_lowergarden";
// without the waypoint lines (test/objective_markers.test.mjs), which follow an announce()
const phase2 = readFileSync(join(SCRIPTS, W, "es", W, W, `${W}_mission2.esp`), "utf8").replace(/^.*\.nav_point_(?:activate|clear)\(.*\n/gm, "");

describe("The Black Garden, the valley (script text)", () => {
  it("the kill waits on the gate's defenders, not on the psions", () => {
    assert.match(phase2, /sleep_until\(sp_objective_goto\.reached\(\)\)\n {4}bundle_866b68df\.begin_gate\(\)/);
    assert.match(phase2, /sp_objective_kill\.announce\(\)\n(?: {4}#.*\n)? {4}sleep_until\(bundle_866b68df\.gate_cleared\(\) or enc_catacombs_m07\.passed\(\)\)/);
    assert.doesNotMatch(phase2, /bunker_cleared/);
    assert.match(phase2, /enc_checkpoint_amb1\.begin_bunker\(\)/);
  });
});

const skip = !findBullshcript() ? "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)" : !bundlesPathFor(W, process.env) ? "no content export (set D1_BUNDLES_DIR)" : false;
if (skip) console.log(`# black garden valley replay skipped: ${skip}`);

describe("The Black Garden, the valley (replay, assist off)", { skip }, () => {
  // One synthetic client. Every armed player trigger fires; the squads the host places are answered by `answer(name, row, session)` when it is
  // given (squad_alive messages, as the game's own reports would be), and by nothing otherwise. Returns what the script did, by script second.
  async function replay(answer) {
    const bs = await loadBullshcript();
    const bundles = readBundlesFile(bundlesPathFor(W, process.env));
    const synth = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, W)), bundles);
    const session = await ActivitySession.create({ activity: W, bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex: 0, scripts: synth.scripts });
    const names = new Map();
    for (const b of bundles.bundles) for (const r of b.rows) names.set(`${b.bundle >>> 0}:${r.typeIndex}`, r.name);
    const phases = [];
    const logs = [];
    const flags = [];
    const fired = new Set();
    const placed = new Map(); // name -> second placed
    const seen = { gateAt: undefined, killAt: undefined };
    const take = (out) => {
      for (const m of out) {
        if (m.type === "activity_flag") flags.push([m.hash, m.active]);
        if (m.type === "phase") phases.push(m.name);
        if (m.type === "log") logs.push(m.text);
        if (m.type !== "rows") continue;
        for (const c of m.changes) {
          if (c.kind === "squad" && c.state.placedAt !== undefined) {
            const name = names.get(`${c.item.bundle}:${c.item.typeIndex}`);
            if (!placed.has(name)) {
              placed.set(name, session.runtime.now);
              answer?.(name, c.item, session, take);
            }
          }
          if (c.kind !== "playerTrigger" || !c.state.enabled) continue;
          const id = `${c.item.bundle}:${c.item.typeIndex}:${c.state.armedAt}`;
          if (fired.has(id)) continue;
          fired.add(id);
          take(session.handle({ bundle: c.item.bundle, type: "trigger", type_index: c.item.typeIndex }));
        }
      }
    };
    take(session.handle({ type: "start" }));
    take(session.handle({ key: "0", type: "player_spawned" }));
    const tickOnce = (tick) => {
      take(session.handle({ now: tick, type: "tick" }));
      if (seen.killAt === undefined && logs.some((t) => /sp_objective_kill.*player objective (incoming|active)/.test(t))) seen.killAt = session.runtime.now;
      if (seen.gateAt === undefined && logs.some((t) => /sp_objective_gate.*player objective incoming/.test(t))) seen.gateAt = session.runtime.now;
    };
    return { flags, logs, names, phases, placed, seen, session, take, tickOnce };
  }

  const GATE = /^scp_vexcloud_gate\._squad\[\d\]$/;
  const sixGate = (placed) => [...placed.keys()].filter((n) => GATE.test(n));

  it("places the six gate squads at the trigger, ends the kill when they are reported alive and then dead, and the gate objective follows", async () => {
    const counts = new Map(); // the six rows, by name
    // reply to a placement with a count of 1 (reported alive) and remember the row; the test kills them later
    const answer = (name, item, session, take) => {
      if (GATE.test(name)) {
        counts.set(name, item);
        take(session.handle({ bundle: item.bundle, count: 1, type: "squad_alive", type_index: item.typeIndex }));
      }
    };
    const rr = await replay(answer);
    let killedAt;
    for (let tick = 1; tick <= 300 * rr.session.tickHz && !rr.phases.includes("phase_catacombs"); tick++) {
      rr.tickOnce(tick);
      // the party kills them 20 s after the six are all reported
      if (killedAt === undefined && counts.size === 6) killedAt = rr.session.runtime.now;
      if (killedAt !== undefined && rr.session.runtime.now >= killedAt + 20 && counts.size === 6) {
        for (const item of counts.values()) rr.take(rr.session.handle({ bundle: item.bundle, count: 0, type: "squad_alive", type_index: item.typeIndex }));
        counts.clear();
        killedAt = Infinity;
      }
    }
    assert.equal(sixGate(rr.placed).length, 6, `placed: ${[...rr.placed.keys()].join(", ")}`);
    assert.ok(![...rr.placed.keys()].some((n) => /dropship/.test(n)), "the dropship squad is not placed");
    assert.ok(rr.placed.has("sq_bunker_psion_a") && rr.placed.has("sq_bunker_psion_b"), "the psions are still placed as ambient enemies");
    assert.ok(rr.seen.gateAt !== undefined, "the gate objective began");
    const lastPlaced = Math.max(...sixGate(rr.placed).map((n) => rr.placed.get(n)));
    assert.ok(rr.seen.gateAt > lastPlaced + 20, `the gate objective began after the defenders were dead (placed ${lastPlaced}, gate ${rr.seen.gateAt})`);
    assert.ok(rr.seen.gateAt < lastPlaced + 80, "and not on the 90 s limit");
    // the gate lets only players through who hold this flag
    assert.deepEqual(rr.flags, [[0x530db6cc, true]], "every player holds the gate's flag from the start, and keeps it");
    assert.ok(rr.phases.includes("phase_catacombs"));
    assert.deepEqual(rr.logs.filter((t) => /thread \S+ failed|is not a row/.test(t)), []);
  });

  it("does not count the psions: with the psions reported alive and never dead, the kill still ends once the defenders are dead", async () => {
    const counts = new Map();
    const answer = (name, item, session, take) => {
      if (GATE.test(name) || /^sq_bunker_psion/.test(name)) {
        if (GATE.test(name)) counts.set(name, item);
        take(session.handle({ bundle: item.bundle, count: 1, type: "squad_alive", type_index: item.typeIndex }));
      }
    };
    const rr = await replay(answer);
    let killedAt;
    for (let tick = 1; tick <= 300 * rr.session.tickHz && !rr.phases.includes("phase_catacombs"); tick++) {
      rr.tickOnce(tick);
      if (killedAt === undefined && counts.size === 6) killedAt = rr.session.runtime.now + 10;
      if (killedAt !== undefined && rr.session.runtime.now >= killedAt && counts.size === 6) {
        for (const item of counts.values()) rr.take(rr.session.handle({ bundle: item.bundle, count: 0, type: "squad_alive", type_index: item.typeIndex }));
        counts.clear();
      }
    }
    assert.ok(rr.seen.gateAt !== undefined, "the gate objective began while the psions were alive");
    assert.ok(rr.phases.includes("phase_catacombs"));
  });

  it("holds the kill while no squad is reported: no clock of ours ends it", async () => {
    const rr = await replay();
    for (let tick = 1; tick <= 400 * rr.session.tickHz && !rr.phases.includes("phase_catacombs"); tick++) rr.tickOnce(tick);
    assert.equal(sixGate(rr.placed).length, 6, "the defenders were placed");
    assert.equal(rr.seen.gateAt, undefined, "the gate objective did not begin: no squad was ever reported");
    assert.ok(!rr.phases.includes("phase_catacombs"));
    assert.deepEqual(rr.logs.filter((t) => /thread \S+ failed|is not a row/.test(t)), []);
  });
});

describe("Flags every player holds for the whole activity (script text)", () => {
  for (const world of Object.keys(PLAYER_FLAGS)) {
    it(world, () => {
      const text = readFileSync(join(SCRIPTS, world, "es", world, `${world}.es`), "utf8").replaceAll("\r\n", "\n");
      assert.ok(text.includes(flagDecls(world).trimEnd()) && text.includes(`print("script startup")\n${flagStartup(world)}`));
    });
  }
});

describe("The Black Garden, the catacombs (script text)", () => {
  it("the objective and the squads do not wait on a trigger of the next bubble", () => {
    const phase4 = readFileSync(join(SCRIPTS, W, "es", W, W, `${W}_mission4.esp`), "utf8");
    assert.match(phase4, /script main\(\):\n {4}#[^\n]*\n {4}catacombs_activity_flag\.import_only_bind\("0xE80A9810"\)\n {4}catacombs_activity_flag\.activate\(\)\n {4}sp_objective_pit\.announce\(\)\n {4}enc_catacombs_m07\.begin_catacombs\(\)/);
  });
});

// Hosted run of 27 December 2026: the second wave's Vex cloud was reported standing and never gone, and the heart never lit a statue.
describe("The Black Garden, the heart's waves (replay, assist off)", { skip }, () => {
  it("goes on once the second wave's enemies are dead, with its cloud still standing", async () => {
    const bs = await loadBullshcript();
    const bundles = readBundlesFile(bundlesPathFor(W, process.env));
    const { scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, W)), bundles);
    const session = await ActivitySession.create({ activity: W, bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex: 5, scripts });
    const rows = new Map(bundles.bundles.flatMap((b) => b.rows.filter((r) => r.typeId === 1).map((r) => [`${b.bundle}:${r.typeIndex}`, { bundle: b.bundle, ...r }])));
    const placed = new Set();
    const waiting = [];
    const take = (out) => {
      for (const m of out) for (const c of m.type === "rows" ? m.changes : []) {
        const r = c.kind === "squad" && c.state.bodies > 0 ? rows.get(`${c.item.bundle}:${c.item.typeIndex}`) : undefined;
        if (r && !placed.has(r.name)) { placed.add(r.name); waiting.push(r); }
      }
    };
    const tell = (type, r, more) => take(session.handle({ type, bundle: r.bundle, type_index: r.typeIndex, ...more }));
    take(session.handle({ type: "start" }));
    take(session.handle({ key: "0", type: "player_spawned" }));
    for (let s = 0; s < 120 && !placed.has("sq_minions_a_harpy_a"); s++) {
      for (const r of waiting.splice(0)) {
        tell("squad_alive", r, { count: 1 });
        if (r.name === "sq_cloud_minions") continue;
        tell("squad_tally", r, { tally: [1] });
        tell("squad_alive", r, { count: 0 });
      }
      for (let i = 0; i < session.tickHz; i++) take(session.handle({ now: session.ticks + 1, type: "tick" }));
    }
    assert.ok(placed.has("sq_cloud_minions"), "the cloud comes with the second wave");
    assert.ok(placed.has("sq_minions_a_harpy_a"), "the third wave doesn't wait for it");
  });
});
