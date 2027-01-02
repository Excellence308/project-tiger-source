// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The project's own script for Prison of Elders: Taken (ps4/scripts/56578/arena_goldfish, written by tools/arena-gen/taken.mjs): it compiles
// on its own, and against the private content export a made-up party plays it through: the film, four rounds, one of each faction, three
// of them with a twist each, a Taken boss and the treasure room; also with a wipe in between, which starts the same round again. The
// compile tests need only BullShcript; the replays skip without D1_BUNDLES_DIR (the content export), saying so.
//
// Offline: no emulator, no client, no player. Nothing here says the activity works in game.

import assert from "node:assert/strict";
import { readdirSync, readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";
import { BOSS, BUNDLE, FACTIONS, PHASES, ROUNDS, WORLD } from "../tools/arena-gen/taken.mjs";

const FOLDER = resolve(dirname(fileURLToPath(import.meta.url)), "../../../ps4/scripts/56578", WORLD);
const skipCompile = findBullshcript() ? false : "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)";
const bundlesFile = bundlesPathFor(WORLD);
const skipReplay = skipCompile || (!bundlesFile ? `D1_BUNDLES_DIR is not set to the content export folder holding ${WORLD}.json` : false);
if (skipReplay) console.log(`# ${WORLD} replay skipped: ${skipReplay}`);

const factionOf = (bundle) => Object.values(FACTIONS).find((f) => BUNDLE[f] === bundle);
const isBoss = (e) => e.what === "squad" && factionOf(e.bundle) && e.row === BOSS[factionOf(e.bundle)];
const TWIST = [[/destroy/, "destroy"], [/disarm/, "defend"], [/twist_vip/, "vip"]];

// One run. The party goes through every door 5 s after it opens (late: it stays where it is until the script brings it in), watches every film for `film` seconds (Infinity: the client never says
// it is over), shoots what a twist puts up 4 s after it came, kills a boss 45 s and any other squad 6 s after the client has it alive.
// wipe: that many seconds into the round `wipeIn` everybody dies.
async function play({ seed = 1, film = 12, wipeIn, wipe = 40, late = false } = {}) {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesFile);
  const name = new Map(), at = new Map();
  for (const b of bundles.bundles) for (const r of b.rows) {
    name.set(`${b.bundle >>> 0}:${r.typeId}:${r.typeIndex}`, r.name);
    at.set(r.name, { bundle: b.bundle, type_index: r.typeIndex });
  }
  const { scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, FOLDER), bundles);
  const session = await ActivitySession.create({ activity: WORLD, bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex: 0, scripts, seed });
  assert.deepEqual(session.loaded().compile_errors, []);
  const AIRLOCK = `${PHASES[1]}.airlock_player_monitor`;
  const monitors = [AIRLOCK, `${PHASES[2]}.pm_treasure_room`, ...Object.values(FACTIONS).map((f) => `pm_${f}`)];
  const run = { phases: [], events: [], logs: [], paid: [], completeAt: undefined, ended: false, wipedAt: undefined };
  const due = [];
  const later = (s, msg, still) => due.push({ at: session.runtime.now + s, msg, still });
  const walk = (to, s = 5) => {
    for (const m of monitors) {
      later(s, { type: "player_monitor", ...at.get(m), count: Number(m === to) });
      later(s, { type: "monitor_all", ...at.get(m), all: m === to });
    }
  };
  let crossings = 0;
  const placement = new Map(), playing = new Map(), made = new Map();
  const take = (out) => {
    const now = session.runtime.now;
    for (const m of out) {
      if (m.type === "phase") run.phases.push(m.name);
      if (m.type === "ready") assert.deepEqual(m.unresolved, []);
      if (m.type === "log") run.logs.push(m.text);
      if (m.type === "activity_complete") run.completeAt ??= now;
      if (m.type === "ended") run.ended = true;
      if (m.type === "prison_round") run.paid.push(m.round);
      for (const c of m.type === "rows" ? m.changes : []) {
        const row = name.get(`${c.item.bundle >>> 0}:${c.item.typeId}:${c.item.typeIndex}`);
        const key = `${c.item.bundle}:${c.item.typeId}:${c.item.typeIndex}`;
        const item = { bundle: c.item.bundle, type_index: c.item.typeIndex };
        const say = (what, more) => run.events.push({ at: now, what, row, bundle: c.item.bundle >>> 0, ...more });
        if (c.kind === "cinematic" && c.state.playing) {
          say("film");
          if (film !== Infinity) later(film, { type: "cinematic_finished", ...item });
        } else if (c.kind === "sequence" && c.state.playing && playing.get(key) !== c.state.playing.id) {
          playing.set(key, c.state.playing.id);
          say("line");
        } else if (c.kind === "playerObjective") {
          const was = made.get(key);
          made.set(key, c.state.state);
          if (c.state.state !== 2 || was === 2) continue; // a count of it sends the active objective again
          say("objective");
          if (row.includes(".airlock_objective.") && !late) walk(AIRLOCK);
          if (row.includes(".treasure_room.")) walk(monitors[1]);
        } else if (c.kind === "object" && /^(fallen|vex|hive|cabal)_door$/.test(row)) {
          const open = c.state.device?.position === 1;
          if (open && !made.get(key)) {
            say("door");
            if (crossings++ % 2 === 0 && !late) walk(`pm_${row.split("_")[0]}`); // a round opens its door twice: in, and back out
          }
          made.set(key, open);
        } else if (c.kind === "hopOn" && c.state.once) {
          say("brought");
          walk(row.includes("ho_center") ? AIRLOCK : `pm_${row.split("_").at(-1)}`, 1);
        } else if (c.kind === "object" && /^(\w+_dome|teleport_\d|o_warden|o_door_block(_1)?|wardens_gift\.o_wardens_gift)$/.test(row)) {
          say("object", { present: c.state.present, position: c.state.device?.position });
        } else if (c.kind === "object" && /_objects\[\d\]$|o_twist_disarm_\w$/.test(row) && made.get(key) !== `${c.state.present}/${c.state.incarnation}`) {
          made.set(key, `${c.state.present}/${c.state.incarnation}`);
          if (!c.state.present) continue;
          say("target");
          const still = [made, key, made.get(key)];
          later(1, { type: "object_alive", ...item, alive: true }, still);
          later(4, { type: "object_alive", ...item, alive: false }, still);
        } else if (c.kind === "squad" && c.state.placedAt !== undefined && placement.get(key) !== `${c.state.placedAt}/${c.state.wave}`) {
          placement.set(key, `${c.state.placedAt}/${c.state.wave}`);
          say("squad", { objective: c.state.objective, task: c.state.task });
          const still = [placement, key, placement.get(key)];
          later(1, { type: "squad_alive", ...item, count: 1 }, still);
          later(row.startsWith("sq_boss") ? 46 : 7, { type: "squad_alive", ...item, count: 0 }, still);
        }
        if (c.kind === "squad" && c.state.temperaments) say("temper", { temperaments: c.state.temperaments.map((t) => t >>> 0) });
      }
    }
  };
  take(session.handle({ type: "start" }));
  take(session.handle({ key: "0", type: "player_spawned" }));
  for (let tick = 1; tick <= 2400 * session.tickHz && !run.ended; tick++) {
    const began = wipeIn && run.events.find((e) => e.what === "objective" && e.row.includes(`.round_${wipeIn}_objective.`));
    if (began && run.wipedAt === undefined && session.runtime.now >= began.at + wipe) {
      run.wipedAt = session.runtime.now;
      due.length = 0;
      for (const m of [placement, playing, made]) m.clear();
      crossings = 0;
      walk(undefined, 0);
      take(session.handle({ type: "hard_wipe" }));
    }
    for (const d of due.splice(0)) {
      if (d.at > session.runtime.now) due.push(d);
      else if (!d.still || d.still[0].get(d.still[1]) === d.still[2]) take(session.handle(d.msg));
    }
    take(session.handle({ now: tick, type: "tick" }));
  }
  const failed = run.logs.filter((t) => /failed|is not a row|attempt to/i.test(t));
  assert.deepEqual(failed, [], "no script thread failed and every member is a row");
  // The rounds as they were played: from each one's objective to the next one's.
  const starts = run.events.filter((e) => e.what === "objective" && /\.round_\d_objective\./.test(e.row));
  run.rounds = starts.map((s, i) => {
    const mine = run.events.filter((e) => e.at >= s.at && e.at < (starts[i + 1]?.at ?? Infinity) && factionOf(e.bundle));
    const squads = mine.filter((e) => e.what === "squad");
    const twists = new Set(mine.filter((e) => e.what === "objective").map((e) => TWIST.find(([re]) => re.test(e.row))?.[1]).filter(Boolean));
    return { n: Number(/round_(\d)/.exec(s.row)[1]), at: s.at, factions: [...new Set(squads.map((e) => factionOf(e.bundle)))], twists: [...twists], boss: squads.find(isBoss), squads };
  });
  return run;
}

describe("Prison of Elders: Taken (336): the script folder", () => {
  it("carries the licence header in every script", () => {
    const files = readdirSync(join(FOLDER, "es"), { recursive: true, withFileTypes: true }).filter((e) => e.isFile()).map((e) => join(e.parentPath, e.name));
    assert.equal(files.length, 17);
    for (const f of files) assert.match(readFileSync(f, "utf8"), /^# SPDX-FileCopyrightText: .*\n# SPDX-License-Identifier: GPL-2\.0-or-later\n/, f);
  });

  it("compiles and starts its activity with its three phases in order", { skip: skipCompile }, async () => {
    const bs = await loadBullshcript();
    const scripts = ScriptSet.fromDir(bs.api, FOLDER);
    assert.deepEqual([...scripts.errorsByPath], []);
    const activity = scripts.activity(WORLD);
    assert.deepEqual(activity.phases.map((p) => [p.name, p.slice]), PHASES.map((p) => [p, "prison"]));
    assert.equal(activity.start.startSlice, "prison");
    assert.equal(bs.api.fnv1(WORLD) >>> 0, 0xc53ecc7d, "its name is the group id of the phases' bundle");
  });
});

describe("Prison of Elders: Taken: a party plays it", { skip: skipReplay }, () => {
  it("from the film to the treasure room, each time with another draw", async () => {
    const draws = new Set(), bosses = new Set();
    for (const seed of [1, 7, 23, 99, 1234, 55555]) {
      const run = await play({ seed });
      assert.deepEqual(run.phases, PHASES);
      assert.ok(run.completeAt && run.ended, `seed ${seed}: it ends`);
      assert.deepEqual(run.paid, [1, 2, 3, 4, 5], `seed ${seed}: each round pays once`);
      assert.ok(!run.events.some((e) => e.what === "brought"), "nobody is moved who walks by himself");
      assert.deepEqual(run.rounds.map((r) => r.n), Array.from({ length: ROUNDS }, (_, i) => i + 1));
      const four = run.rounds.slice(0, 4);
      assert.deepEqual(four.flatMap((r) => r.factions).sort(), ["cabal", "fallen", "hive", "vex"], `seed ${seed}: each faction once`);
      assert.deepEqual(four[0].twists, [], "the first round has none");
      assert.deepEqual(four.slice(1).map((r) => r.twists.length), [1, 1, 1]);
      assert.deepEqual(four.flatMap((r) => r.twists).sort(), ["defend", "destroy", "vip"], `seed ${seed}: each twist once`);
      const last = run.rounds[4];
      assert.ok(last.boss && last.factions.length === 1 && !four.some((r) => r.boss), `seed ${seed}: the boss comes last`);
      draws.add(run.rounds.map((r) => `${r.factions}${r.twists}`).join(" "));
      bosses.add(last.factions[0]);
      for (const r of run.rounds) for (const s of r.squads) assert.ok(s.objective && s.task !== undefined && s.task !== -1, `${s.row} has orders`);
    }
    // A squad that was in an earlier round comes again.
    const run = await play({ seed: 1 });
    const last = run.rounds[4].factions[0];
    const adds = run.rounds[4].squads.filter((s) => s.row !== BOSS[last]).map((s) => s.row);
    const before = run.rounds.find((r) => r.factions[0] === last).squads.map((s) => s.row);
    assert.ok(adds.length > 6 && adds.some((s) => before.includes(s)), `${last}: ${adds}`);
    assert.ok(draws.size > 3 && bosses.size > 1, `${draws.size} draws, ${bosses.size} bosses`);
  });

  it("brings in who does not come, and shows the boss's film only then", async () => {
    const run = await play({ late: true });
    assert.ok(run.completeAt);
    const last = run.rounds[4].factions[0];
    const brought = run.events.filter((e) => e.what === "brought");
    assert.deepEqual(brought.map((e) => e.row), run.rounds.flatMap((r) => [`ho_teleport_${r.factions[0]}`, `${PHASES[1]}.ho_center_teleport`]));
    // The client brings people to any such object that stands: to the room's own four, and no other room's.
    for (const b of brought.filter((e) => e.row.startsWith("ho_teleport_"))) {
      const places = new Map(run.events.filter((e) => e.at <= b.at && /^teleport_\d$/.test(e.row)).map((e) => [`${e.bundle}/${e.row}`, e.present]));
      assert.deepEqual([...places].filter(([, stands]) => stands).map(([p]) => p).sort(), [2, 3, 4, 5].map((n) => `${b.bundle}/teleport_${n}`), b.row);
    }
    const film = run.events.findLast((e) => e.what === "film");
    assert.equal(film.row, `${last}_intro._cinematic`);
    assert.ok(film.at > brought[8].at && film.at < brought[9].at, `${brought[8].at} ${film.at}`);
    // The dome is there for the boss alone: shut before the film, open with it, gone after it.
    const domes = run.events.filter((e) => e.what === "object" && e.row.endsWith("_dome"));
    assert.deepEqual([...new Set(domes.map((e) => e.row))], [`${last}_dome`]);
    assert.ok(domes[0].at < film.at && domes.find((e) => e.position === 1).at === film.at && !domes.at(-1).present);
    // Variks' gift: once in each of the four rounds with waves.
    assert.equal(run.events.filter((e) => e.row === "wardens_gift.o_wardens_gift" && e.present).length, 4);
    // The wall at Variks' Servitor is up before the field door lets anybody near him, and gone when he moves aside.
    // None of the three is there in the boss's round: no recording orders him in one.
    for (const row of ["o_door_block", "o_door_block_1", "o_warden"]) assert.ok(!run.events.some((e) => e.row === row && e.present && e.at > brought[7].at), row);
    for (const row of ["o_door_block", "o_door_block_1"]) {
      const wall = run.events.filter((e) => e.row === row);
      const aside = run.events.filter((e) => e.row === "o_warden" && e.present && e.position === 1);
      assert.ok(wall.some((e) => e.present) && aside.length > 0, row);
      const he = run.events.filter((e) => e.row === "o_warden");
      for (const e of aside) assert.ok(he.some((x) => !x.present && x.at > e.at && x.at < e.at + 8), `he is gone before the room's door opens, after ${e.at}`);
      for (const e of aside) assert.equal(wall.filter((w) => w.at <= e.at).at(-1)?.present, false, `${row} at ${e.at}`);
    }
  });

  it("holds the boss still until his film is over, or 60 s if the client never says so", async () => {
    for (const [film, upTo] of [[12, 20], [Infinity, 70]]) {
      const run = await play({ film });
      const [boss] = run.events.filter(isBoss);
      const told = run.events.filter((e) => e.what === "temper" && e.row === boss.row && e.bundle === boss.bundle && e.at >= boss.at);
      const [held, free] = [told.find((e) => e.temperaments.length), told.find((e) => e.temperaments.includes(0x9d133494))];
      assert.ok(held.at - boss.at < 5 && free.at > held.at && free.at - boss.at < upTo, `${held?.at} ${free?.at} ${boss.at}`);
      assert.ok(run.completeAt);
    }
  });

  it("starts the round of a wipe again, with the same draw and without the airlock", async () => {
    const whole = await play({ seed: 7 });
    for (const wipeIn of [1, 3, 5]) {
      const run = await play({ seed: 7, wipeIn });
      assert.ok(run.wipedAt && run.completeAt, `round ${wipeIn}: it still ends`);
      assert.deepEqual(run.rounds.map((r) => r.n), [1, 2, 3, 4, 5].flatMap((n) => (n === wipeIn ? [n, n] : [n])));
      const again = run.rounds.filter((r) => r.n === wipeIn).at(-1);
      assert.deepEqual([again.factions, again.twists], [whole.rounds[wipeIn - 1].factions, whole.rounds[wipeIn - 1].twists]);
      assert.ok(!run.events.some((e) => e.at >= run.wipedAt && e.at <= again.at && /airlock/.test(e.row ?? "") && e.what === "objective"), "no airlock");
    }
  });
});
