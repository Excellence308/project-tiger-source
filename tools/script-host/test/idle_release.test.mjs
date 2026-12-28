// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Every fight that a clock used to end, replayed on the content export (D1_BUNDLES_DIR; skips without it) with no lab assist: with a kill
// every 100 s the step does not end, and with survivors that nobody can kill it goes on 180 s after the last change. Offline: nothing here
// says how it plays in game.
import assert from "node:assert/strict";
import fs from "node:fs";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { loneSquad } from "../tools/strike-gen/carry.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";

const SCRIPTS = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578");
const MOON_THRONE = 0xb4046ff3; // bundle of the ketch's crews
const WORLDS = ["cosmo_portal_1", "mars_portal_3", "strike_vampire", "act_cosmo_m6_rasputin", "act_cosmo_m1_dome_a"];
const skip = WORLDS.some((w) => !bundlesPathFor(w)) && "D1_BUNDLES_DIR is not set to the content export folder";

// the squad lists of the waits that may end on an idle fight, in the world's scripts
function idleFights(world) {
  const dir = join(SCRIPTS, world, "es", world);
  return fs.readdirSync(dir, { recursive: true }).filter((f) => /\.es$/.test(String(f))).flatMap((f) =>
    [...fs.readFileSync(join(dir, String(f)), "utf8").matchAll(/^(?!def ).*\b(?:squads_spent|fight_idle)\(\[([^\]]*(?:\[\d+\][^\]]*)*?)\], \[([^\]]*)\]\)/gm)]
      .map((m) => ({ singles: m[1].split(", ").filter(Boolean), arrays: m[2].split(", ").filter(Boolean), alive: /alive_count\(\)/.test(m[0]) }))
      .filter((x) => x.singles[0] !== "squads"));
}

async function start(world, phaseIndex) {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesPathFor(world));
  const { scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, world)), bundles);
  const s = await ActivitySession.create({ activity: world, bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex, scripts });
  const rows = bundles.bundles.flatMap((b) => b.rows.map((r) => ({ ...r, bundle: b.bundle })));
  const squadRow = (name) => {
    const found = rows.find((r) => r.typeId === s.types.Squad && (r.name === name || r.name.endsWith(`.${name}`)));
    assert.ok(found, `squad ${name}`);
    return found;
  };
  const logs = [], placed = new Set();
  const take = (out) => {
    for (const m of out) {
      if (m.type === "log") logs.push(m.text);
      if (m.type !== "rows") continue;
      for (const c of m.changes) if (c.kind === "squad" && c.state.placedAt != null) placed.add(`${c.item.bundle}:${c.item.typeIndex}`);
    }
  };
  const send = (msg) => take(s.handle(msg));
  send({ type: "start" });
  send({ key: "0", type: "player_spawned" });
  const counts = new Map(), watch = new Set(), killed = new Set(); // a killed squad falls as soon as it is placed; // a watched squad reports ten bodies as soon as it is placed
  const report = (name, count) => { const r = squadRow(name); counts.set(name, count); send({ bundle: r.bundle, count, type: "squad_alive", type_index: r.typeIndex }); };
  const isPlaced = (name) => { const r = squadRow(name); return placed.has(`${r.bundle}:${r.typeIndex}`); };
  const advance = (seconds) => {
    for (let i = 0; i < seconds * s.tickHz; i++) {
      send({ now: s.ticks + 1, type: "tick" });
      for (const n of watch) if (!counts.has(n) && isPlaced(n)) report(n, 10);
      for (const n of killed) if (!counts.has(n) && isPlaced(n)) { report(n, 1); report(n, 0); }
    }
  };
  advance(1);
  const rowNamed = (name, bundle) => rows.find((r) => (!bundle || r.bundle === bundle) && (r.name === name || r.name.endsWith(`.${name}`)));
  const trigger = (name, bundle) => { const r = rowNamed(name, bundle); assert.ok(r, name); send({ type: "trigger", bundle: r.bundle, type_index: r.typeIndex }); };
  const use = (name) => send({ type: "interaction", names: [rows.find((r) => r.name === name).importIdent] });
  const fall = (member, squad) => { // a named member falls: his squad reported, then his death edge
    report(squad, 1);
    report(squad, 0);
    const o = s.runtime.objects.find((x) => x.path?.endsWith(member));
    assert.ok(o, member);
    send({ bundle: o.row.bundle, flag7: true, flag8: false, type: "actor_bound", type_index: o.row.typeIndex });
    advance(8);
  };
  const releases = () => logs.filter((l) => l.includes("nothing changed in this fight"));
  const released = () => releases().length;
  // the releases since `from`: some, and none of a squad outside `mine`
  const only = (mine, from = 0, what = mine[0]) => {
    const lines = releases().slice(from);
    assert.ok(lines.length > 0, `${what}: nothing was let go`);
    assert.deepEqual(lines.filter((l) => l.includes("going on without ") && !mine.some((n) => l.endsWith(`without ${n}`))), [], `${what}: let go outside the fight`);
  };
  // a squad of one member that was reported alive is never let go by idle time
  const lone = (n) => loneSquad(world, n);
  // an array of a fight: the rows <name>[i]
  const names = (fight) => [...fight.singles, ...fight.arrays.flatMap((a) => rows.filter((r) => r.typeId === s.types.Squad && new RegExp(`(^|\\.)${a}\\[\\d+\\]$`).test(r.name)).map((r) => r.name))];
  // every player in one slice set (168 is the Lair), as the host says it
  const at = (set) => send({ type: "active_bundles", bundles: bundles.slices.find((x) => x.slice_set === set).bundles });
  return { advance, report, isPlaced, trigger, use, fall, released, only, lone, names, logs, counts, watch, killed, at, send };
}

// One fight: placed squads alive, a kill every 100 s for ten minutes, then survivors that stay.
async function replay(t, fight, ends = 1) {
  const squads = t.names(fight);
  for (const n of squads) t.watch.add(n);
  for (let i = 0; i < 1500 && !squads.every((n) => t.counts.has(n)); i++) t.advance(1);
  assert.deepEqual(squads.filter((n) => !t.counts.has(n)), [], "never placed");
  for (const n of squads) t.report(n, 10);
  t.advance(100);
  const before = t.released();
  for (let kill = 0; kill < 6; kill++) {
    const n = squads[kill % squads.length];
    t.report(n, t.counts.get(n) - 1);
    t.advance(100);
    assert.equal(t.released(), before, `${squads[0]}: ended while being fought (${(kill + 1) * 100} s)`);
  }
  // the last change: one stuck survivor (a wait on a number of bodies keeps them all, so the number is never met)
  const stuck = squads.find((n) => !t.lone(n));
  if (fight.alive) t.report(stuck ?? squads[0], t.counts.get(stuck ?? squads[0]) - 1);
  else for (const n of squads) t.report(n, n === (stuck ?? squads[0]) ? 2 : 0); // two bodies: one alone gets longer
  t.advance(170);
  assert.equal(t.released(), before, `${squads[0]}: ended before 180 s without a change`);
  t.advance(35); // the count is in script seconds: the host stretches a sleep by up to a tick
if (stuck) t.only(squads, before);
  else assert.equal(t.released(), before, `${squads[0]}: a one-member squad seen alive was let go`);
}

const fightWith = (world, squad) => {
  const found = idleFights(world).find((f) => [...f.singles, ...f.arrays].includes(squad));
  assert.ok(found, `${world}: no idle fight with ${squad}`);
  return found;
};

describe("a fight that had a clock ends only when it falls or goes idle", { skip }, () => {
  it("counts the fights: a new one needs a replay here", () => {
    assert.deepEqual(Object.fromEntries(WORLDS.map((w) => [w, idleFights(w).length])),
      { cosmo_portal_1: 10, mars_portal_3: 2, strike_vampire: 5, act_cosmo_m6_rasputin: 2, act_cosmo_m1_dome_a: 1 });
  });

  it("The Devils' Lair: the fight before the console", async () => {
    const t = await start("cosmo_portal_1", 1);
    for (const name of ["pt_wake_trash01", "pt_wake_playfight01", "obj_s1_phase01_m1._player_trigger", "pt_refinery_central01"]) {
      t.advance(20);
      t.trigger(name);
    }
    t.advance(20);
    await replay(t, fightWith("cosmo_portal_1", "sq_trash01_hive01"));
  });

  it("The Devils' Lair: every wave of the refinery", async () => {
    const all = idleFights("cosmo_portal_1").filter((f) => f.singles[0]?.startsWith("sq_objective_"));
    // (a wait that only paces the next squad of a longer wait is not one of them)
    const waves = all.filter((f) => !all.some((o) => o.singles.length > f.singles.length && f.singles.every((n) => o.singles.includes(n))));
    for (const fight of waves) {
      // a session per wave, every other wave killed as it comes: one left standing would rightly go idle meanwhile
      const t = await start("cosmo_portal_1", 2);
      t.advance(30);
      t.use("sp_placement_array._object");
      const mine = t.names(fight);
      for (const n of waves.flatMap((f) => t.names(f))) if (!mine.includes(n)) t.killed.add(n);
      for (const n of mine) t.watch.add(n);
      // the last squad of a wave comes only once the first ones are thinned
      for (let k = 0; k < 150 && !mine.every((n) => t.counts.has(n)); k++) {
        t.advance(1);
        for (const n of mine) if (t.counts.get(n) > 1) t.report(n, 1);
      }
      await replay(t, fight);
    }
  });

  // phase05 with the guards out: they report as they are placed
  async function guards() {
    const t = await start("cosmo_portal_1", 5);
    const squads = [1, 2, 3, 4].map((i) => `sq_bossbattle_fallen0${i}`);
    for (const n of squads) t.watch.add(n);
    t.at(168);
    t.advance(30);
    t.trigger("obj_s1_phase05_m1._player_trigger");
    t.advance(40);
    t.trigger("pt_arenaentry01");
    t.advance(10);
    assert.deepEqual(squads.filter((n) => !t.counts.has(n)), [], "guards placed");
    return { t, squads, boss: () => t.isPlaced("sq_bossbattle_boss01") };
  }

  // the lab's run of 26 December: the guards all alive, the Guardian out of the ship but still in the Lair's slice set
  it("The Devils' Lair: no Sepiks while the guards live, wherever the party is; he comes when they are dead", async () => {
    const { t, squads, boss } = await guards();
    t.advance(600); // nobody touches them, in the same slice set
    t.at(16);
    t.advance(600); // everybody back in the blast yard
    t.at(168);
    t.advance(600);
    for (const n of squads.slice(1)) t.report(n, 0); // three squads down, one stands
    t.advance(600);
    assert.ok(!boss(), "no boss while a guard lives");
    assert.equal(t.released(), 0);
    t.report(squads[0], 0);
    t.advance(60);
    assert.ok(boss(), "the boss once they are dead");
  });

  // one wave of the refinery with a kill behind it, so only the idle time is left to count
  async function wave() {
    const t = await start("cosmo_portal_1", 2);
    const squads = ["sq_objective_fallen01a", "sq_objective_fallen01b"];
    for (const n of squads) t.watch.add(n);
    t.at(152);
    t.advance(30);
    t.use("sp_placement_array._object");
    t.advance(40);
    // they report 10 each as they are placed
    return { t, squads };
  }

  it("goes on 180 s after the start when everybody is stuck alive and a player is there", async () => {
    const { t, squads } = await wave();
    t.advance(130);
    assert.equal(t.released(), 0);
    t.advance(75);
    t.only(squads);
  });

  it("holds 240 s for a single body", async () => {
    const { t, squads } = await wave();
    t.watch.add("sq_objective_fallen01c"); // the wave's third squad, placed once the first two are thinned
    t.report(squads[0], 1);
    t.report(squads[1], 0);
    t.advance(15);
    t.report("sq_objective_fallen01c", 0);
    t.advance(215);
    assert.equal(t.released(), 0);
    t.advance(70);
    t.only(squads);
  });

  // A player's run, 27 December: two of three squads dead, a sniper on a ledge never found.
  it("The Undying Mind (Taken): a lone sniper does not hold the last room for good", async () => {
    const t = await start("venus_portal_2_redux", 5);
    t.at(176);
    t.advance(5);
    for (const n of ["sq_fallen_init", "sq_vex", "sq_ledge_sniper01"]) assert.ok(t.isPlaced(n), n);
    t.report("sq_fallen_init", 3);
    t.report("sq_vex", 2);
    t.report("sq_ledge_sniper01", 1);
    t.advance(30);
    t.report("sq_fallen_init", 0);
    t.report("sq_vex", 0);
    t.advance(215);
    assert.ok(!t.isPlaced("sq_shock_daggers01"), "the next wave waits");
    t.advance(60);
    assert.ok(t.isPlaced("sq_shock_daggers01"), "the next wave comes");
    t.only(["sq_ledge_sniper01"]);
  });

  it("does not count while a player is down, though another one lives", async () => {
    const { t } = await wave();
    t.send({ type: "players", players: [{ key: "0" }, { key: "1" }] });
    t.send({ type: "player_died", key: "0" });
    t.advance(900);
    assert.equal(t.released(), 0);
  });

  for (const [name, leave, back] of [
    ["everybody in another slice set", (t) => t.at(16), (t) => t.at(152)],
    ["everybody down", (t) => t.send({ type: "player_died", key: "0" }), (t) => t.send({ type: "player_spawned", key: "0" })],
  ]) {
    it(`the idle time stands still with ${name}, and starts over after`, async () => {
      const { t, squads } = await wave();
      t.advance(5);
      t.report(squads[0], 2); // a kill
      t.advance(150);
      leave(t);
      t.advance(600);
      assert.equal(t.released(), 0, "nothing while nobody is there");
      back(t);
      t.advance(170);
      assert.equal(t.released(), 0, "the 150 s from before are gone");
      t.advance(35);
      t.only(squads);
    });
  }

  it("The Devils' Lair: Sepiks's adds", async () => {
    const t = await start("cosmo_portal_1", 6);
    t.advance(30);
    t.report("sq_bossbattle_boss01", 1);
    await replay(t, fightWith("cosmo_portal_1", "sq_bossbattle_reinf01"));
    await replay(t, fightWith("cosmo_portal_1", "sq_bossbattle_reinf02"));
  });

  it("The Undying Mind: the lower garden's waves", async () => {
    const t = await start("mars_portal_3", 0);
    t.advance(30);
    for (const sq of ["sq_harpy_right", "sq_harpy_left", "sq_sniper_right", "sq_sniper_left"]) t.report(sq, 1);
    t.advance(5);
    for (const sq of ["sq_harpy_right", "sq_harpy_left", "sq_sniper_right", "sq_sniper_left"]) t.report(sq, 0);
    await replay(t, fightWith("mars_portal_3", "smp_lower1._squad[0]"));
  });

  it("The Undying Mind: the upper waves", async () => {
    const t = await start("mars_portal_3", 2);
    await replay(t, fightWith("mars_portal_3", "vexcloud_upper_a1._squad[0]"));
  });

  it("The Shadow Thief: the ketch, the ships' crews", async () => {
    const t = await start("strike_vampire", 1);
    t.advance(30);
    t.trigger("pt_to_moonthrone");
    const crews = fightWith("strike_vampire", "sq_captain");
    for (const n of t.names(crews)) t.watch.add(n);
    t.advance(30);
    t.trigger("pt_start", MOON_THRONE);
    t.advance(30);
    // idle crews end two waits at once: the guard's own and the ketch step's ketch_idle()
    await replay(t, crews, 2);
    t.trigger("pt_player_advanced", MOON_THRONE);
    await replay(t, fightWith("strike_vampire", "sq_ship_right_melee"));
  });

  it("The Shadow Thief: the boss's escorts", async () => {
    const t = await start("strike_vampire", 6);
    t.advance(200);
    t.fall("sq_boss_tank__boss", "sq_boss_tank");
    t.fall("sq_boss_final__boss", "sq_boss_final");
    await replay(t, fightWith("strike_vampire", "sq_boss_left_capt"));
  });

  it("The Shadow Thief: the last dregs, and the strike completes", async () => {
    const t = await start("strike_vampire", 7);
    await replay(t, fightWith("strike_vampire", "sq_end_dregs"));
  });

  it("Rasputin: both waves before the Ogre", async () => {
    const t = await start("act_cosmo_m6_rasputin", 2);
    await replay(t, fightWith("act_cosmo_m6_rasputin", "sq_minions_a3"));
    await replay(t, fightWith("act_cosmo_m6_rasputin", "sq_minions_a2"));
  });

  it("Dome A: the first wave before the wizard", async () => {
    const t = await start("act_cosmo_m1_dome_a", 1);
    t.advance(30);
    t.trigger("pt_thrall_unfreeze");
    await replay(t, fightWith("act_cosmo_m1_dome_a", "sq_hive_upper_front01"));
  });
});

// The Black Garden's softlock (26 December): the hobgoblins of the second wave never reported a live count, and as squads of the
// world's last kill wait they were never carried on, so no later wave came.
describe("an ordinary wave of the last fight goes on once idle, a boss never", { skip }, () => {
  it("The Black Garden: a wave that never reports alive, then the later waves", async () => {
    const t = await start("act_mars_m07_lowergarden", 5);
    const wave = (stem, ...ends) => ends.map((e) => `sq_minions_${stem}_${e}`);
    const fall = (squads) => {
      for (let i = 0; i < 400 && !squads.every((n) => t.isPlaced(n)); i++) t.advance(1);
      assert.deepEqual(squads.filter((n) => !t.isPlaced(n)), [], "never placed");
      for (const n of squads) t.report(n, 3);
      t.advance(5);
      for (const n of squads) t.report(n, 0);
      t.advance(10);
    };
    fall(wave("init_goblin", ..."abcdefghi"));
    const hobgoblins = wave("init_hobgoblin", ..."abc"), harpies = wave("a_harpy", ..."abcdef");
    assert.deepEqual(hobgoblins.filter((n) => !t.isPlaced(n)), [], "the second wave is out");
    t.advance(150);
    assert.ok(!harpies.some((n) => t.isPlaced(n)), "held while the fight is fresh");
    t.advance(60);
    fall(harpies);
    fall([...wave("b_hobgoblin", "a", "b"), ...wave("b_goblin", "a", "b")]);
    fall([...wave("c_minotaur", "a", "b"), ...wave("c_goblin", "a", "b")]);
  });
});

// mars_portal_1's last boss is one body under a squad name that says nothing: it was released after 610 s (review of 26 December).
describe("the last boss of mars_portal_1 is never released", { skip }, () => {
  for (const world of ["mars_portal_1", "mars_portal_1_com01"]) {
    it(`${world}: the flayer reported alive and left alone holds the strike`, async () => {
      const t = await start(world, 8);
      const before = ["boss01", "boss02", "boss03", "boss04", ...[1, 2].flatMap((i) => [`flayer${i}`, `flayer${i}_minions`, `flayer${i}_minions_1`, `flayer${i}_minions_2`])];
      const minions = ["flayer3_minions", "flayer3_minions_1", "flayer3_minions_2"];
      for (const n of [...before, ...minions, "flayer3"]) t.watch.add(`sq_gate04_${n}`);
      for (let i = 0; i < 600 && !t.counts.has("sq_gate04_flayer3"); i++) {
        t.advance(1);
        for (const n of [...before, ...minions]) if (t.counts.get(`sq_gate04_${n}`) > 0) t.report(`sq_gate04_${n}`, 0);
      }
      assert.ok(t.counts.has("sq_gate04_flayer3"), "the flayer is placed");
      t.report("sq_gate04_flayer3", 1);
      t.advance(1500);
      assert.deepEqual(t.logs.filter((l) => l.endsWith("going on without sq_gate04_flayer3")), []);
    });
  }
});
