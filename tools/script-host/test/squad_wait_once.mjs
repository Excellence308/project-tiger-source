// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A client that reports ONE squad alive once (the first squad with members that gets bodies, never a transport), takes it down to 0 30 s
// later and says nothing else: the world's reports flow, so every plain squad may be carried on 60 s after its placement, but the squads of
// the world's last kill wait are never carried on and no world may reach activity_complete by the clock. Offline, synthetic: every world is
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
import { transportTest } from "../tools/strike-gen/carry.mjs";

const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");
const SECONDS = 7200;
// Worlds whose last kill wait has no squad the shared rule can hold:
//  - act_cosmo_m1_dome_a: the last kill wait is wizard_dead(), a direct count read (alive_count() == 0) of one squad after wizard_seen(); it is not a
//    squads_dead()/fight() wait, so it has no wait instance (the count is read as it is).
//  - mission_pug: every squad of its last fight (sq_worshippers_final, sq_sepiks_final ...) has no member archetype in the export, so no body is ever
//    placed and nothing can be reported: the rule leaves them on the plain count (released at once, as before).
//  - moon_portal_2: the last kill wait is boss_dead(), a flag the ogre's own flow sets, not a squads_dead() wait.
const NO_KILL_WAIT = new Set(["act_cosmo_m1_dome_a", "mission_pug", "moon_portal_2"]);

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
    activity: world, // The World's Grave without "interactable": that assist would also pick up the Knight's key, which no client does with the Knight unreported.
    assist: { kinds: new Set(["trigger", ...(world === "act_moon_m3_lowercitadel" ? [] : ["interactable"]), "cinematic", "ready"]), seconds: 20 }, bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex: 0, scripts: synth.scripts,
  });
  const isTransport = transportTest();
  const rows = new Map();
  for (const b of bundles.bundles) for (const r of b.rows) if (r.typeId === 1) rows.set(`${b.bundle >>> 0}:${r.typeIndex}`, r);
  const carried = [];
  let complete;
  let key;
  let down;
  const send = (k, count) => { const [bundle, typeIndex] = k.split(":").map(Number); return session.handle({ bundle, count, type: "squad_alive", type_index: typeIndex }); };
  const take = (out) => {
    for (const m of out) {
      if (m.type === "log") { const c = /never reported (\S+) alive within 60 s of placing it, carrying on$/.exec(m.text); if (c) carried.push(c[1]); }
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
  return { carried, complete, reported: key !== undefined };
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
        else assert.equal(r.complete, undefined, "no activity_complete by the clock");
      });
    }
  });
}
