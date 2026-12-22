// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The shared wait on a squad (tools/strike-gen/carry.mjs) on the content export, in the pattern of real tester sessions that stopped early:
// the client reported none of the squads the script waited on (only sense-state lines reached the server, no counts). Offline and synthetic:
// the replay has no emulator and no client; its "client" sends nothing for a squad unless the test says it does. Triggers, interactions and
// cinematics are answered by the lab assist (seconds below, ours); the assist is NOT asked about squads, so what moves a mission past a squad
// wait is the wait's own rule: reported alive and fallen, or never reported and 60 s after the squad's own placement once the game has
// reported some squad in the world. Bosses, the last fight and transports follow their own rules.

import assert from "node:assert/strict";
import { join, resolve, dirname } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { existsSync, readdirSync, readFileSync } from "node:fs";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";
import { transportTest } from "../tools/strike-gen/carry.mjs";

const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");
// the squads of a world's last kill wait (never carried on): the labels in its generated scripts. opts.finalsDown reports each of them alive and, 30 s later, 0
function finalNames(world) {
  const out = new Set();
  const dir = join(SCRIPTS, world, "es", world);
  if (!existsSync(dir)) return out;
  for (const f of readdirSync(dir, { recursive: true })) {
    if (!/\.es$/.test(String(f))) continue;
    for (const m of readFileSync(join(dir, String(f)), "utf8").matchAll(/\.gone\([^,]+, "([^"]+)", true, "in the last fight/g)) out.add(m[1]);
  }
  return out;
}

const skip = !findBullshcript() ? "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)" : !bundlesPathFor("mission_traitor", process.env) ? "no content export (set D1_BUNDLES_DIR)" : false;
if (skip) console.log(`# squad_wait_worlds skipped: ${skip}`);

// Text only, no export needed. A placement that is not marked never starts its wait's clock, so after a wipe the wait can hang or be
// skipped: every generated script with a wait clock marks each placement of a waited squad, once.
describe("every placement of a waited squad is marked", () => {
  it("in every script folder", () => {
    const problems = [];
    let checked = 0;
    for (const f of readdirSync(SCRIPTS, { recursive: true })) {
      if (!/\.es$/.test(String(f))) continue;
      const lines = readFileSync(join(SCRIPTS, String(f)), "utf8").replace(/\r/g, "").split("\n");
      const waited = new Set(lines.flatMap((l) => [...l.matchAll(/\bcw_\d+\.observe\(([\w[\]]+),/g)].map((m) => m[1])));
      if (!waited.size) continue;
      lines.forEach((line, i) => {
        const ref = /^\s+([\w[\]]+)\.place\(\)$/.exec(line)?.[1];
        if (!ref || (ref !== "sq" && !waited.has(ref))) return;
        checked += 1;
        const mark = `carry_mark(${ref})`;
        if (lines[i - 1].trim() !== mark || lines[i - 2].trim() === mark) problems.push(`${f}:${i + 1} ${ref}`);
      });
    }
    assert.ok(checked > 100, `many placements checked (${checked})`);
    assert.deepEqual(problems, []);
  });
});

// opts.kinds: the assist's kinds (never "squad"); opts.fire: [[seconds, row name]] triggers the "client" sends; opts.health: [[seconds, row name, fraction]] the client's reading of an actor's health; opts.report: { squad name: [count at placement,
// then [after s, count] ...] }; opts.flowAny: names to leave out, then the first other squad placed is reported alive and falls 30 s later (the game's
// reports reach the host); opts.stop: stop once the mission completes
async function replay(world, seconds, opts = {}) {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesPathFor(world, process.env));
  const synth = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, world)), bundles);
  const kinds = opts.kinds ?? ["trigger", "interactable", "cinematic", "ready"];
  const session = await ActivitySession.create({
    activity: world, assist: { kinds: new Set(kinds), seconds: 20 }, bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex: 0, scripts: synth.scripts,
  });
  const isTransport = transportTest();
  const byKey = new Map();
  const byName = new Map();
  for (const b of bundles.bundles) for (const r of b.rows) { byKey.set(`${b.bundle >>> 0}:${r.typeIndex}`, { bundle: b.bundle, ...r }); if (!byName.has(r.name)) byName.set(r.name, { bundle: b.bundle, ...r }); }
  const logs = [];
  const phases = [];
  const placedAt = new Map();
  const finals = finalNames(world);
  const plans = new Map(); // squad key -> [{ at, count }] still to send
  let flowKey;
  let complete;
  const t = () => session.runtime.now;
  const take = (out) => {
    for (const m of out) {
      if (m.type === "log") logs.push({ t: t(), text: m.text });
      if (m.type === "phase") phases.push({ t: t(), name: m.name });
      if (m.type === "activity_complete" && complete === undefined) complete = t();
      if (m.type !== "rows") continue;
      for (const c of m.changes) {
        if (c.kind !== "squad" || !(c.state.bodies > 0)) continue;
        const key = `${c.item.bundle >>> 0}:${c.item.typeIndex}`;
        const row = byKey.get(key);
        if (!placedAt.has(row.name)) placedAt.set(row.name, t());
        let plan = opts.report?.[row.name];
        if (!plan && opts.finalsDown && finals.has(row.name)) plan = [1, [30, 0]];
        if (!plan && opts.flowAny && flowKey === undefined && !opts.flowAny.includes(row.name) && !isTransport(row) && (row.memberNames ?? []).length > 0) {
          flowKey = key;
          plan = [1, [30, 0]];
        }
        if (plan && !plans.has(key)) {
          plans.set(key, plan.slice(1).map(([after, count]) => ({ at: t() + after, count })));
          take(session.handle({ bundle: c.item.bundle, count: plan[0], type: "squad_alive", type_index: c.item.typeIndex }));
        }
      }
    }
  };
  take([...session.handle({ type: "start" }), ...session.handle({ key: "0", type: "player_spawned" })]);
  const fires = [...(opts.fire ?? [])];
  const healths = [...(opts.health ?? [])];
  for (let tick = 1; tick <= seconds * session.tickHz; tick++) {
    while (fires.length && fires[0][0] * session.tickHz <= tick) {
      const [, name] = fires.shift();
      const row = byName.get(name);
      assert.ok(row, `a row ${name}`);
      take(session.handle({ bundle: row.bundle, type: "trigger", type_index: row.typeIndex }));
    }
    while (healths.length && healths[0][0] * session.tickHz <= tick) {
      const [, name, fraction] = healths.shift();
      const row = byName.get(name);
      assert.ok(row, `a row ${name}`);
      take(session.handle({ bundle: row.bundle, fraction, type: "actor_health", type_index: row.typeIndex }));
    }
    take(session.handle({ now: tick, type: "tick" }));
    for (const [key, steps] of plans) {
      while (steps.length && steps[0].at <= t()) {
        const [bundle, typeIndex] = key.split(":").map(Number);
        take(session.handle({ bundle, count: steps.shift().count, type: "squad_alive", type_index: typeIndex }));
      }
    }
    if (complete !== undefined && opts.untilComplete) break;
  }
  const carried = (name) => logs.filter((l) => new RegExp(`: the client never reported ${name} alive within 60 s of placing it, carrying on$`).test(l.text));
  return { carried, complete, flowName: flowKey ? byKey.get(flowKey).name : undefined, logs, phases, placedAt, phaseNames: phases.map((p) => p.name), phaseAt: (n) => phases.find((p) => p.name === n)?.t };
}

// until: only lines before this time (a name can be a squad of two bundles of one world, the Pact's sq_fallen_servitor is)
const carriedOk = (r, ...names) => carriedBefore(r, Infinity, ...names);
const carriedBefore = (r, until, ...names) => {
  for (const name of names) {
    const lines = r.carried(name).filter((l) => l.t < until);
    assert.equal(lines.length, 1, `${name} is carried on once`);
    assert.ok(r.placedAt.has(name), `${name} was placed`);
    const after = lines[0].t - r.placedAt.get(name);
    assert.ok(after >= 60 && after < 70, `${name} carried ${after} s after its own placement`);
  }
};
const lines = (r, re) => r.logs.filter((l) => re.test(l.text));

describe("squad waits on the content export, no counts from the client (offline, synthetic)", { skip }, () => {
  it("Queen's Ransom (mission_traitor): a silent client moves nothing; once the game reports a squad the vanguard is carried on 60 s after its placement; the boss is not", async () => {
    const silent = await replay("mission_traitor", 700);
    assert.equal(lines(silent, /never reported/).length, 0, "no squad is carried on while the game reports none");
    assert.ok(lines(silent, /no squad report from the game yet in this world: waits hold/).length >= 3, "the hold says so every 60 s");
    assert.ok(!silent.phaseNames.includes("phase_tower_cross"), "the mission does not get past the vanguard by the clock");
    const r = await replay("mission_traitor", 2600, { flowAny: ["sq_boss"] });
    const names = r.phaseNames;
    assert.ok(names.includes("phase_lower_tower_elevator") && names.includes("phase_tower_cross"), `past the vanguard and the elevator: ${names}`);
    const vanguard = ["sq_major_captain", "sq_major_vandal_blade", "sq_fallen_sniper", "sq_fallen_reinf_left", "sq_fallen_reinf_right"].filter((n) => n !== r.flowName);
    carriedOk(r, ...vanguard);
    // sq_boss is the last fight: never carried on, so the last phase holds and says what it waits for every 60 s
    assert.equal(r.carried("sq_boss").length, 0);
    assert.equal(r.complete, undefined, "no clock completes the mission: the boss's health is waited on as long as the client sends none");
    // once the client reports it alive and then down to 0, the mission ends
    const done = await replay("mission_traitor", 3400, { flowAny: ["sq_boss"], report: { sq_boss: [1, [30, 0]] }, health: [[2000, "sq_boss__ultra_captain", 0.04]], untilComplete: true });
    assert.ok(done.complete !== undefined, "the mission completes once the boss's health read under 5 % and it was reported alive and fell");
  });

  it("Queen's Ransom captures a standing boss only below five percent when enabled", async () => {
    const old = process.env.D1_SCRIPTS_SKOLAS_CAPTURE;
    try {
      const opts = { flowAny: ["sq_boss"], report: { sq_boss: [1] }, untilComplete: true,
        health: [[500, "sq_boss__ultra_captain", 0.05], [600, "sq_boss__ultra_captain", 0.04]] };
      delete process.env.D1_SCRIPTS_SKOLAS_CAPTURE;
      assert.equal((await replay("mission_traitor", 700, opts)).complete, undefined);
      process.env.D1_SCRIPTS_SKOLAS_CAPTURE = "1";
      const r = await replay("mission_traitor", 700, opts);
      assert.ok(r.placedAt.get("sq_boss") < 500);
      const starts = lines(r, /boss_capture_performance t40#91 performance 0xef912b79/);
      assert.equal(starts.length, 1);
      assert.ok(starts[0].t >= 600 && starts[0].t < 601);
      const cue = lines(r, /boss_capture_performance t40#91 cue 0xb6622307/);
      assert.equal(cue.length, 1);
      assert.ok(Math.abs(cue[0].t - starts[0].t - 21) < 0.5);
      assert.ok(r.complete > cue[0].t);
    } finally {
      if (old === undefined) delete process.env.D1_SCRIPTS_SKOLAS_CAPTURE;
      else process.env.D1_SCRIPTS_SKOLAS_CAPTURE = old;
    }
  });

  it("Ishtar Collective (act_venus_m02_southern_tides): the dropships are not waited on, the unreported squads are carried on, then the mission completes; a reported squad holds it", async () => {
    const r = await replay("act_venus_m02_southern_tides", 1700, { flowAny: [], finalsDown: true, untilComplete: true });
    assert.ok(lines(r, /sq_fallen_dropship1 not waited on \(transport\)/).length >= 1, "a dropship is not waited on");
    assert.ok(lines(r, /sq_fallen_dropship2 not waited on \(transport\)/).length >= 1);
    assert.equal(r.carried("sq_fallen_dropship1").length, 0, "a dropship is never carried on (it is not waited on at all)");
    assert.ok(r.complete !== undefined, "the mission completes");
    carriedOk(r, ...["sq_fallen01", "sq_fallen02"].filter((n) => n !== r.flowName));
    // sq_fallen01 reported alive and left standing 400 s: no release at all, no carry-on
    const held = await replay("act_venus_m02_southern_tides", 1200, { report: { sq_fallen01: [2] } });
    assert.equal(held.carried("sq_fallen01").length, 0, "reported alive: never carried on");
    assert.equal(held.complete, undefined, "400 s and more of a standing squad does not release it");
    assert.ok(held.phaseNames.every((n) => n !== "phase_southern_tides_outro"));
    // reported alive, then 0 and held 3 s: it has fallen and the mission goes on
    const fell = await replay("act_venus_m02_southern_tides", 1700, { flowAny: [], finalsDown: true, report: { sq_fallen01: [2, [60, 0]] }, untilComplete: true });
    assert.ok(fell.logs.some((l) => /sq_fallen01 fell \(reported alive, its count held at 0 for 3 s\)/.test(l.text)));
    assert.ok(fell.complete !== undefined);
  });

  it("The Archive/Vault (act_venus_m05_vault): sq_wave0_f1 is carried on; the last Eliminate Fallen wave (sq_follow_f1..6, before the final terminal) is never carried on", async () => {
    const last = Object.fromEntries([1, 2, 3, 4, 5, 6].map((i) => [`sq_follow_f${i}`, [1, [30, 0]]]));
    const r = await replay("act_venus_m05_vault", 1700, { flowAny: ["sq_wave0_f1"], report: last, untilComplete: true });
    carriedOk(r, "sq_wave0_f1");
    assert.ok(r.complete !== undefined);
    const zero = await replay("act_venus_m05_vault", 1700, { flowAny: ["sq_wave0_f1"], report: { ...last, sq_wave0_f1: [0] }, untilComplete: true });
    carriedOk(zero, "sq_wave0_f1"); // a first 0 is not a spawn and not a kill
    assert.ok(zero.complete !== undefined);
    // the last wave unreported: held, never carried on, no completion
    const held = await replay("act_venus_m05_vault", 1700, { flowAny: ["sq_wave0_f1"] });
    assert.equal(held.carried("sq_follow_f1").length, 0);
    assert.equal(held.complete, undefined);
    assert.ok(lines(held, /sq_follow_f1 has not been reported alive yet \(never carried on: in the last fight/).length >= 1);
  });

  it("The Coming War (mission_darksnow): the Taken knight is a named boss (footage of the original): never carried on, the step ends when the client reports it fall; a trigger fired before its phase's arm is forgotten, one after it ends the phase", async () => {
    const down = { taken_knight_squad: [1, [30, 0]] };
    const r = await replay("mission_darksnow", 1700, { flowAny: [], report: down, untilComplete: true });
    assert.equal(r.carried("taken_knight_squad").length, 0, "never carried on");
    assert.ok(lines(r, /taken_knight_squad fell \(reported alive, its count held at 0 for 3 s\)/).length >= 1);
    assert.ok(r.complete !== undefined, "the mission goes on past the reveal once the knight fell");
    // not reported (or reported alive and left standing), it holds the step for ever and says so every 60 s
    const silentKnight = await replay("mission_darksnow", 900, { flowAny: ["taken_knight_squad"] });
    assert.equal(silentKnight.carried("taken_knight_squad").length, 0);
    assert.ok(lines(silentKnight, /taken_knight_squad has not been reported alive yet \(never carried on: /).length >= 2);
    assert.ok(!silentKnight.phaseNames.includes("goto_airfield_phase"));
    const held = await replay("mission_darksnow", 900, { report: { taken_knight_squad: [1] } });
    assert.equal(held.carried("taken_knight_squad").length, 0);
    assert.ok(!held.phaseNames.includes("goto_airfield_phase"));
    // The phase's trigger objective arms its trigger as it goes active (as the originals' do), and the client fires once per arm: a fire
    // from before the arm is forgotten, one after it ends the phase.
    const trig = "kill_cabal_stronghold_phase.enter_base_trigger_volume_objective._player_trigger";
    const stale = await replay("mission_darksnow", 120, { kinds: ["interactable", "cinematic", "ready"], fire: [[1, trig]] });
    assert.ok(stale.phaseAt("kill_cabal_stronghold_phase") !== undefined, "the phase starts");
    assert.equal(stale.phaseAt("enter_base_phase"), undefined, "a fire from before the arm does not end the phase");
    const early = await replay("mission_darksnow", 120, { kinds: ["interactable", "cinematic", "ready"], fire: [[1, trig], [40, trig]] });
    const start = early.phaseAt("kill_cabal_stronghold_phase");
    const next = early.phaseAt("enter_base_phase");
    // the fire is at 40 s and the phase starts at about 21 s: the step ends at the fire (about 19 s on), 25 s leaves a margin
    assert.ok(start !== undefined && next !== undefined && next > 40 && next - start < 25, `the fire after the arm ends the phase (${start} -> ${next})`);
  });

  it("The Coming War (mission_darksnow): the live capture crosses the exfil phase's fly-in trigger before the goto trigger: either order ends the mission, with no squad waited on at the end", async () => {
    const fly = "exfil_airfield_phase.ship_fly_in_trigger";
    // the order of the live capture (the next phase's fly-in trigger first, about 6 s before its phase: inside the arm grace of 10 s, so it still
    // counts when the phase arms it) and the other order (the assist crosses the goto trigger first, the fly-in trigger never comes)
    const last = await replay("mission_darksnow", 1700, { flowAny: [], finalsDown: true, report: { taken_knight_squad: [1, [30, 0]] }, untilComplete: true });
    const exfilAt = last.phaseAt("exfil_airfield_phase");
    assert.ok(exfilAt > 6, "the exfil phase starts");
    const first = await replay("mission_darksnow", 1700, { flowAny: [], finalsDown: true, report: { taken_knight_squad: [1, [30, 0]] }, fire: [[exfilAt - 6, fly]], untilComplete: true });
    assert.ok(first.phaseNames.includes("exfil_airfield_phase") && last.phaseNames.includes("exfil_airfield_phase"));
    assert.ok(first.complete !== undefined && last.complete !== undefined, "the mission ends in both orders");
    assert.ok(!lines(first, /not been reported alive yet \(never carried on/).length, "no squad holds the end of the mission");
  });

  it("Pact (mission_pact): the last two Fallen cave squads are placed with the others (no trigger gate), all are carried on, and the three bosses are never carried on", async () => {
    const o1a = "phase_hive_shore.obj_m7_o1a._player_trigger";
    const cave = ["sq_fallen_servitor", "sq_fallen_cave02", "sq_fallen_cave03", "sq_hive_cave_left01", "sq_hive_cave_right01", "sq_fallen_cave04a", "sq_fallen_cave04b"];
    const bosses = ["sq_boss_devils", "sq_boss_wolves", "sq_boss_kings"];
    const r = await replay("mission_pact", 900, { flowAny: ["sq_boss_devils", "sq_boss_wolves", "sq_boss_kings"], kinds: ["interactable", "cinematic", "ready"], fire: [[5, o1a]] });
    for (const n of cave) assert.ok(r.placedAt.has(n), `${n} is placed with the cave, with no trigger fired`);
    carriedBefore(r, r.phaseAt("phase_refinery"), ...cave.filter((n) => n !== r.flowName));
    assert.ok(r.phaseNames.includes("phase_refinery"), "the cave objective is done");
    // the three bosses of the last fight are never carried on: the mission does not end by the clock
    for (const b of bosses) assert.equal(r.carried(b).length, 0, `${b} is never carried on`);
    assert.ok(!r.phaseNames.includes("phase_command_end"));
    // a squad reported alive and standing holds the cave
    const stand = await replay("mission_pact", 500, { flowAny: [], kinds: ["interactable", "cinematic", "ready"], fire: [[5, o1a]], report: { sq_fallen_cave02: [2] } });
    assert.ok(!stand.phaseNames.includes("phase_refinery"), "a squad reported alive and standing holds the cave");
  });

  it("The Silent Fang (quest_infidel): the first drop's squads fall as the client reports and the dropship is not waited on", async () => {
    const drop = (i) => `enc_fa_drop_a._squad[${i}]`;
    const report = Object.fromEntries([0, 1, 2, 3].map((i) => [drop(i), [2, [8, 0]]]));
    const last = Object.fromEntries([...[0, 1, 2, 3, 4].map((i) => `enc_fa_drop_b._squad[${i}]`), ...[0, 1, 2].map((i) => `enc_fa_drop_c._squad[${i}]`)].map((n) => [n, [1, [30, 0]]]));
    const r = await replay("quest_infidel", 1500, { flowAny: [], report: { ...report, ...last } });
    assert.ok(lines(r, /prefab\d_ship\._dropship_squad not waited on \(transport\)/).length >= 1, "a dropship is not waited on");
    assert.ok(!lines(r, /_dropship_squad alive within 60 s/).length, "and so never carried on");
    assert.ok(lines(r, /prefab4_ship\._squad\[0\] fell \(reported alive, its count held at 0 for 3 s\)/).length >= 1, "the reported squads fell by their counts");
    assert.ok(!lines(r, /prefab4_ship\._squad\[\d\] alive within 60 s/).length, "a reported squad is not carried on");
    assert.ok(r.phaseNames.includes("phase_highway_end"), "the mission goes on past the drops");
  });

  it("Omen (mission_omen): with the game reporting a squad the others are carried on; the echo of the last fight never is, until the client reports it fall", async () => {
    const r = await replay("mission_omen", 2500, { flowAny: ["_sq_echo"] });
    const carried = lines(r, /: the client never reported \S+ alive within 60 s of placing it, carrying on$/);
    assert.ok(carried.length >= 10, `${carried.length} squads carried on`);
    for (const l of carried) {
      const name = /reported (\S+) alive/.exec(l.text)[1];
      const after = l.t - r.placedAt.get(name);
      assert.ok(after >= 60 && after < 70, `${name} carried ${after} s after its placement`);
    }
    assert.equal(r.carried("_sq_echo").length, 0, "the last fight's squad is never carried on");
    assert.ok(lines(r, /_sq_echo has not been reported alive yet \(never carried on: /).length >= 2, "it says what it waits for");
    assert.equal(r.complete, undefined, "no clock completes the mission");
    const done = await replay("mission_omen", 2500, { flowAny: ["_sq_echo"], report: { _sq_echo: [1, [30, 0]] }, untilComplete: true });
    assert.ok(done.complete !== undefined, "completes once the echo was reported alive and fell");
  });
  it("Paradox (mission_paradox): the waves are waited on by indexed elements (wave_1_skirmisher_squads[0]); some reported, some not, the bridge phase is left", async () => {
    // the game reports one squad and the rest are carried on 60 s after their own placement
    const r = await replay("mission_paradox", 1000, { flowAny: [] });
    assert.ok(r.phaseNames.includes("bridge_phase") && r.phaseAt("goto_pit_phase") !== undefined, "the bridge phase is left");
    assert.ok(lines(r, /wave_\d_\w+_squads\[\d\] alive within 60 s of placing it, carrying on$/).length >= 3, "unreported wave squads are carried on by their indexed elements");
    assert.equal(lines(r, /wave_1_boss_squad alive within 60 s of placing it, carrying on$/).length, 1, "wave_1_boss_squad is a wave (named so), not a boss: carried on");
    // the pit boss of the last fight is never carried on
    assert.equal(r.carried("boss_squad").length, 0);
    assert.ok(lines(r, /boss_squad has not been reported alive yet \(never carried on: /).length >= 1);
  });
});
