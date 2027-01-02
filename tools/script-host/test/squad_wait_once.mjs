// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A client that reports ONE squad alive once (the first squad with members that gets bodies, never a transport), takes it down to 0 30 s
// later and says nothing else: the world's reports flow, so every plain squad may be carried on 60 s after its placement, but the squads of
// the world's last kill wait are never carried on and no world may reach activity_complete by a squad's own age (only once its whole last fight is idle, its boss never given up). Offline, synthetic: every world is
// replayed for up to 7200 s with the lab assist answering triggers, interactions, cinematics and readiness (never squads).
//
// The worlds with no tracked final squads are listed here and nowhere else (NO_KILL_WAIT), each with the reason; a world that gains or loses
// final squads fails the first test, and every other world must not complete by the clock.

import assert from "node:assert/strict";
import { existsSync, readdirSync, readFileSync } from "node:fs";
import { join, resolve, dirname } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";
import { bossName, transportTest } from "../tools/strike-gen/carry.mjs";

const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");
const SECONDS = 7200;
// Worlds whose last kill wait has no squad the shared rule can hold:
//  - moon_portal_2: the last kill wait is boss_dead(), a flag the ogre's own flow sets, not a squads_dead() wait.
//  - mars_portal_2, mars_portal_3_com01, venus_portal_2, venus_portal_2_redux: the last kill wait is wait_fall() on the boss's own member, not a
//    squad wait.
//  - moon_raid_1, raid_promise: the last fight is the raid boss and what its mechanics count; no raid mechanic has a wait instance.
//  - act_moon_m7_selection, quest_deadflower: every wait of theirs is a plain one, no squad is named as the last fight.
//  - act_moon_m6_reactor, act_venus_m06_ketch, mars_portal_3, quest_oxygen, strike_dolphin_dlc03, strike_kingpin, strike_tracker: the last wait is the
//    boss's own death; mission_souvenir: the recording's clock.
const NO_KILL_WAIT = new Set(["act_mars_m06_subway", "act_moon_m6_reactor", "act_moon_m7_selection", "act_venus_m06_ketch", "mars_portal_2", "mars_portal_3", "mars_portal_3_com01", "mission_souvenir", "moon_portal_2", "moon_raid_1", "quest_deadflower", "quest_oxygen", "raid_promise", "strike_dolphin_dlc03", "strike_kingpin", "strike_tracker", "venus_portal_2", "venus_portal_2_redux"]);

// Worlds whose last step is no kill: mission_mutt ends once somebody is at the way out and act_mars_m06_subway with the player's scan, both of
// which the assist answers; mission_souvenir's last fight is survived on the recording's clock.
const LAST_STEP_IS_NO_KILL = new Set(["act_mars_m06_subway", "mission_mutt", "mission_souvenir"]);

// Worlds replayed without the assist for interactions, which would pick up what no client can have: The World's Grave's key, with its Knight
// unreported, and the loot of the boss of act_mars_m01_valley before he has come.
const NO_PICK_UP = new Set(["act_mars_m01_valley", "act_moon_m3_lowercitadel"]);

const walk = (dir) => readdirSync(dir, { recursive: true }).map((f) => join(dir, String(f))).filter((f) => /\.(es|esu|esp)$/.test(f));
const worlds = existsSync(SCRIPTS)
  ? readdirSync(SCRIPTS).filter((w) => existsSync(join(SCRIPTS, w, "es", w)) && walk(join(SCRIPTS, w, "es", w)).some((f) => f.endsWith("_squadwait.esu")))
  : [];
const skip = !findBullshcript() ? "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)" : !bundlesPathFor("mission_traitor", process.env) ? "no content export (set D1_BUNDLES_DIR)" : false;
if (skip) console.log(`# squad_wait_once skipped: ${skip}`);

// the labels of the squads a world never carries on because they are in its last kill wait: gone(<ref>, "<label>", true, "in the last fight ..."), and,
// for a prefab class whose instances the script closes on (<instance>.set_final()), the class's own squads
function finals(world) {
  const out = new Set();
  const files = walk(join(SCRIPTS, world, "es", world)).map((f) => readFileSync(f, "utf8"));
  const text = files.join("\n");
  const instances = new Map([...text.matchAll(/^(\w+_prefab\w*) (\w+)$/gm)].map((m) => [m[2], m[1]]));
  const finalClasses = new Set([...text.matchAll(/^\s*(\w+)\.set_final\(\)/gm)].map((m) => instances.get(m[1])).filter(Boolean));
  for (const t of files) {
    for (const m of t.matchAll(/\.gone\([^,]+, "([^"]+)", (true|last_fight), "in the last fight/g)) {
      if (m[2] === "true" || [...finalClasses].some((c) => m[1].startsWith(`${c}.`))) out.add(m[1]);
    }
  }
  return out;
}

async function once(bs, world) {
  const bundles = readBundlesFile(bundlesPathFor(world, process.env));
  const synth = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, world)), bundles);
  const session = await ActivitySession.create({
    activity: world,
    assist: { kinds: new Set(["trigger", ...(NO_PICK_UP.has(world) ? [] : ["interactable"]), "cinematic", "ready"]), seconds: 20 }, bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex: 0, scripts: synth.scripts,
  });
  const isTransport = transportTest();
  const rows = new Map();
  for (const b of bundles.bundles) for (const r of b.rows) if (r.typeId === 1) rows.set(`${b.bundle >>> 0}:${r.typeIndex}`, r);
  const carried = [], gaveUp = [];
  let complete;
  let key;
  let down;
  const send = (k, count) => { const [bundle, typeIndex] = k.split(":").map(Number); return session.handle({ bundle, count, type: "squad_alive", type_index: typeIndex }); };
  const take = (out) => {
    for (const m of out) {
      if (m.type === "log") { const c = /never reported (\S+) alive within 60 s of placing it, carrying on$/.exec(m.text); if (c) carried.push(c[1]); const g = /going on without (\S+)$/.exec(m.text); if (g) gaveUp.push(g[1]); }
      if (m.type === "activity_complete" && complete === undefined) complete = session.runtime.now;
      if (m.type !== "rows" || key !== undefined) continue;
      for (const c of m.changes) {
        if (c.kind !== "squad" || !(c.state.bodies > 0)) continue;
        const k = `${c.item.bundle >>> 0}:${c.item.typeIndex}`;
        const row = rows.get(k);
        if (!row || isTransport(row) || (row.memberNames ?? []).length === 0) continue;
        key = k;
        down = session.runtime.now + 30;
        take(send(k, 1));
        break;
      }
    }
  };
  take([...session.handle({ type: "start" }), ...session.handle({ key: "0", type: "player_spawned" })]);
  let sent = false;
  for (let tick = 1; tick <= SECONDS * session.tickHz && complete === undefined; tick++) {
    take(session.handle({ now: tick, type: "tick" }));
    if (!sent && key !== undefined && session.runtime.now >= down) { sent = true; take(send(key, 0)); }
  }
  return { carried, gaveUp, complete, reported: key !== undefined };
}

// Node schedules files independently. Keep the full per-tick simulation for each world.
export function register(part) {
  const shards = Array.from({ length: 4 }, () => []);
  worlds.sort().forEach((world, i) => shards[i % shards.length].push(world));
  describe("a client that reports one squad once: the last kill wait of every world holds", { skip }, () => {
    if (part === 0) it("the list of worlds without a kill wait is the one the rules produce", () => {
      const none = worlds.filter((w) => finals(w).size === 0).sort();
      if (process.env.D1_ONCE_PRINT) console.log(`# worlds with no final squads: ${none.join(" ")}`);
      assert.deepEqual(none, [...NO_KILL_WAIT].sort());
    });
    for (const world of shards[part]) {
      it(`${world}: no squad of the last kill wait is carried on, no completion`, async () => {
        const bs = await loadBullshcript();
        const r = await once(bs, world);
        const fin = finals(world);
        const bad = r.carried.filter((c) => fin.has(c));
        assert.deepEqual(bad, [], "a squad of the last kill wait was carried on");
        if (process.env.D1_ONCE_PRINT) console.log(`# ${world} complete=${r.complete === undefined ? "-" : Math.round(r.complete)} finals=${fin.size} carried=${r.carried.length}`);
        else assert.ok(r.complete === undefined || r.gaveUp.length > 0 || LAST_STEP_IS_NO_KILL.has(world), "activity_complete only by a fight that went idle, never by a squad's own age");
        assert.deepEqual(r.gaveUp.filter((c) => bossName(c)), [], "a boss was given up");
      });
    }
  });
}
