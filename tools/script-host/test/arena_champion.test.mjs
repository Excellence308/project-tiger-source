// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The project's own scripts for four captured levels of Prison of Elders (ps4/scripts/56578/arena_champion, one destination folder per
// level, written by tools/arena-gen): each compiles on its own, starts the activity named for its level with the three phases of the
// arena's bundle in order, and, against the private content export, runs offline from phase 0 to activity_complete with the lab assist
// releasing the player-only waits, its rounds in the captured order (the faction, the twist, the boss), the squads of each round placed
// in the order the capture's waves give, and a hard wipe resuming the round it hit. The compile tests need only BullShcript; the replays
// skip without D1_BUNDLES_DIR (the content export), saying so.
//
// Offline: no emulator, no client, no player. The rounds' order is the live captures' (Xbox 360, build 51539, read for order and row
// identity only); the waits and offsets between them are ours. Nothing here says Prison of Elders works in game.

import assert from "node:assert/strict";
import { existsSync, readdirSync, readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, scriptsDirFromEnv, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";
import { squadTask } from "../tools/arena-gen/build.mjs";
import { LEVELS as SPECS } from "../tools/arena-gen/levels.mjs";
import { fnv1 } from "../tools/strike-gen/h.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
const WORLD = "arena_champion";
const FOLDER = resolve(HERE, "../../../ps4/scripts/56578", WORLD);
const ASSIST_SECONDS = 20; // the lab's usual delay (D1_AH_SCRIPTS_ASSIST), ours
const LIMIT_SECONDS = 7200; // ours: a generous replay budget in script seconds
const PHASES = ["phase_prison_intro", "phase_prison_main", "phase_prison_treasure_room"];
const TWIST_INSTANCE = {
  destroy: { hive: "hive_destroy", vex: "vex_destroy_objects_twist", cabal: "cabal_destroy_objects_twist", fallen: "fallen_destroy_objects" },
  defend: { hive: "twist_disarm_hive", vex: "twist_disarm_vex", cabal: "twist_disarm_cabal", fallen: "twist_disarm_fallen" },
  vip: { hive: "twist_vip_hive", vex: "twist_vip_vex", cabal: "twist_vip_cabal", fallen: "twist_vip_fallen" },
};
const TWIST_SEQ = { destroy: "seq_destroy_twist", defend: "seq_defend_twist", vip: "seq_vip_twist" };

// The four levels, as the contract names them. The rounds are written out here, independent of the generator's spec: f is the faction,
// twist the twist, boss the boss round with its intro cinematic and line, final that the round opens with seq_round_final. A round with
// a boss and a twist (boss.twist) has the twist late in the fight.
const LEVELS = [
  {
    dest: "arena_champion", title: "Prison of Elders", row: 27, level: 28,
    rounds: [
      { f: "hive" },
      { f: "vex", twist: "vip" },
      { f: "cabal", twist: "destroy" },
      { f: "fallen", twist: "defend" },
      { f: "cabal", final: true, boss: { cin: "cabal_intro", seq: "seq_cabal_boss" } },
    ],
  },
  {
    dest: "arena_champion_l32", title: "The Forever Eater", row: 28, level: 32,
    rounds: [
      { f: "vex", boss: { cin: "vex_intro", seq: "seq_vex_boss" } },
      { f: "vex", twist: "defend" },
      { f: "fallen", boss: { cin: "fallen_intro", seq: "seq_fallen_boss" } },
      { f: "vex", twist: "vip" },
      { f: "vex", final: true, boss: { cin: "vex_intro", seq: "seq_minotaur_boss" } },
    ],
  },
  {
    dest: "arena_champion_l34", title: "Machine Wrath", row: 33, level: 34,
    rounds: [
      { f: "cabal" },
      { f: "fallen", twist: "destroy" },
      { f: "fallen" },
      { f: "fallen", twist: "defend" },
      { f: "fallen", final: true, boss: { cin: "fallen_intro", seq: "seq_servitor_boss", twist: "vip" } },
    ],
  },
  {
    dest: "arena_champion_l35", title: "Skolas's Revenge", row: 38, level: 35,
    rounds: [
      { f: "hive" },
      { f: "vex", twist: "destroy" },
      { f: "cabal", twist: "defend" },
      { f: "fallen", twist: "vip" },
      { f: "fallen", final: true, boss: { cin: "fallen_intro", seq: "seq_fallen_boss" } },
      { f: "fallen", bare: true, boss: { cin: "skolas_intro", seq: "seq_skolas", twist: "defend" } },
    ],
  },
];

// The tokens one level's replay must show, in order: the player objectives that go active, the sequences and the cinematics that play.
function expectedTokens(level) {
  const t = ["cin:intro"];
  level.rounds.forEach((r, i) => {
    const n = i + 1;
    if (n >= 2) t.push("obj:airlock_objective", "seq:seq_airlock");
    t.push(`obj:round_${n}_objective`);
    if (!r.bare) t.push(`seq:${r.final ? "seq_round_final" : `seq_round_${n}`}`);
    if (!r.final && !r.bare) t.push(`seq:seq_${r.f}`, "seq:seq_salutation");
    t.push("seq:music_cue");
    const twist = (name) => t.push(`seq:${TWIST_SEQ[name]}`, `obj:${TWIST_INSTANCE[name][r.f]}`, "seq:seq_success");
    if (r.boss) {
      t.push(`cin:${r.boss.cin}`, `seq:${r.boss.seq}`, "seq:seq_fade_in");
      if (r.boss.twist) twist(r.boss.twist);
    } else {
      t.push(`seq:seq_wave_start_${r.f}`, "seq:seq_roar");
      if (r.twist) twist(r.twist);
    }
    t.push("seq:seq_round_end");
  });
  t.push("obj:airlock_objective", "seq:seq_airlock", "seq:seq_victory", "obj:treasure_room", "seq:music_cue", "seq:seq_treasure_room");
  return t;
}

const skipCompile = findBullshcript() ? false : "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)";
const bundlesFile = bundlesPathFor(WORLD);
const skipReplay = skipCompile || (!bundlesFile ? `D1_BUNDLES_DIR is not set to the content export folder holding ${WORLD}.json` : false);
if (skipReplay) console.log(`# ${WORLD} replay skipped: ${skipReplay}`);

function sourceFiles(dir) {
  const out = [];
  for (const entry of readdirSync(dir, { withFileTypes: true })) {
    const path = join(dir, entry.name);
    if (entry.isDirectory()) out.push(...sourceFiles(path));
    else if (/\.(es|esp|esu|bs)$/.test(entry.name)) out.push(path);
  }
  return out;
}

// One replay of a level: its messages, the tokens it shows (with the script second of each), the squads it places per round window.
async function replay(level, { wipeAt } = {}) {
  const bs = await loadBullshcript();
  const bundles = readBundlesFile(bundlesFile);
  const names = new Map();
  for (const b of bundles.bundles) for (const r of b.rows) names.set(`${b.bundle >>> 0}:${r.typeId}:${r.typeIndex}`, r.name);
  const synth = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, FOLDER), bundles);
  assert.deepEqual(synth.notes, ["synthesised a lifetime binder for bundle 0x24c67333"], "only the world's group needs one");
  const session = await ActivitySession.create({
    activity: level.dest,
    assist: { kinds: new Set(["squad", "trigger", "interactable", "cinematic", "ready"]), seconds: ASSIST_SECONDS },
    bs,
    bundles,
    emit: () => undefined,
    incidents: IncidentTable.load(),
    phaseIndex: 0,
    scripts: synth.scripts,
  });
  const loaded = session.loaded();
  assert.equal(loaded.stand_in, false, "on the content's own rows");
  assert.deepEqual(loaded.compile_errors, []);

  const messages = [];
  const tokens = []; // { at, token }
  const placed = []; // { at, name, objective, task }
  const standIn = []; // { at, bundle, type_index, done? }: the stand-in player's disarms (see take)
  const take = (out) => {
    messages.push(...out);
    for (const m of out) {
      if (m.type !== "rows") continue;
      for (const c of m.changes) {
        const name = names.get(`${c.item.bundle >>> 0}:${c.item.typeId}:${c.item.typeIndex}`) ?? "?";
        const at = session.runtime.now;
        if (c.kind === "sequence" && c.state.playing) tokens.push({ at, token: `seq:${name}` });
        else if (c.kind === "cinematic" && c.state.playing) tokens.push({ at, token: `cin:${name.replace(/\.?_cinematic$/, "").replace(/^phase_prison_intro\./, "")}` });
        else if (c.kind === "playerObjective" && c.state.state === 2) {
          // A twist's progress update sends its active objective again: one token per objective step.
          const token = `obj:${name.replace(/^phase_prison_(main|treasure_room)\./, "").replace(/\._player_objective(_vip)?$/, "")}`;
          if (tokens.at(-1)?.token !== token) tokens.push({ at, token });
        } else if (c.kind === "squad" && c.state.placedAt !== undefined) placed.push({ at, name, objective: c.state.objective, task: c.state.task });
        else if (c.kind === "object" && c.state.present === true && (/\.o_twist_disarm_[a-z]$/.test(name) || /destroy[a-z_]*\._objects\[\d+\]$/.test(name))) {
          // The stand-in player: a twist's mine or object it is shown is disarmed or destroyed 10 s later, which the client
          // reports as the object no longer alive.
          standIn.push({ at: at + 10, bundle: c.item.bundle, type_index: c.item.typeIndex });
        }
      }
    }
  };
  take(session.handle({ type: "start" }));
  take(session.handle({ key: "0", type: "player_spawned" }));
  const ready = messages.find((m) => m.type === "ready");
  assert.deepEqual(ready.unresolved, [], "every member binds to a row of the content");

  let completeAt;
  let wiped = false;
  const wipe = { at: undefined, tokens: 0, placed: 0 };
  for (let tick = 1; tick <= LIMIT_SECONDS * session.tickHz; tick++) {
    if (wipeAt !== undefined && !wiped && session.runtime.now >= wipeAt) {
      wiped = true;
      wipe.at = session.runtime.now;
      wipe.tokens = tokens.length;
      wipe.placed = placed.length;
      take(session.handle({ type: "hard_wipe" }));
    }
    for (const s of standIn.filter((x) => !x.done && session.runtime.now >= x.at)) {
      s.done = true;
      take(session.handle({ type: "object_alive", bundle: s.bundle, type_index: s.type_index, alive: false }));
    }
    const out = session.handle({ now: tick, type: "tick" });
    take(out);
    if (completeAt === undefined && out.some((m) => m.type === "activity_complete")) completeAt = session.runtime.now;
    if (messages.some((m) => m.type === "ended")) break;
  }
  return { messages, tokens, placed, completeAt, session, wipe };
}

// The squads each round places, in order, from the spec (the generator's own spec: the capture's waves).
function expectedPlacements(spec) {
  return spec.rounds.map((r) => {
    if (r.boss) return [...(r.boss.first ?? []), ...(r.pre ?? []), r.boss.squad, ...r.boss.adds, ...(r.boss.twistSquads ?? [])];
    return [...(r.pre ?? []), ...r.waves[0], ...r.waves[1], ...(r.twistSquads ?? []), ...r.waves[2]];
  });
}

for (const level of LEVELS) {
  const { dest } = level;
  const spec = SPECS.find((s) => s.dest === dest);
  const tokens = expectedTokens(level);

  describe(`${level.title} (level ${level.level}, activity row ${level.row}): the script folder ${dest}`, () => {
    it("is the generator's spec for this level", () => {
      assert.ok(spec, "a spec");
      assert.equal(spec.row, level.row);
      assert.equal(spec.level, level.level);
      assert.equal(spec.rounds.length, level.rounds.length);
      spec.rounds.forEach((r, i) => {
        const want = level.rounds[i];
        assert.equal(r.faction, want.f, `round ${i + 1} faction`);
        assert.equal(r.twist ?? r.boss?.twist, want.twist ?? want.boss?.twist, `round ${i + 1} twist`);
        assert.equal(r.boss?.seq, want.boss?.seq, `round ${i + 1} boss line`);
      });
    });

    it("carries the licence header in every script", () => {
      const files = sourceFiles(join(FOLDER, "es", dest));
      assert.ok(files.length >= 12, "the folder has its scripts");
      for (const path of files) {
        const head = readFileSync(path, "utf8").split("\n", 2);
        assert.match(head[0], /^# SPDX-FileCopyrightText: /, path);
        assert.equal(head[1], "# SPDX-License-Identifier: GPL-2.0-or-later", path);
      }
    });

    it("is what D1_SCRIPTS_DIR_FOR names for its world", () => {
      assert.equal(scriptsDirFromEnv({ D1_SCRIPTS_DIR_FOR: `${WORLD}=${FOLDER}` }, WORLD), FOLDER);
      assert.ok(existsSync(join(FOLDER, `es/${dest}/${dest}.es`)));
    });

    it("compiles with no errors and starts its activity with the intro, the rounds and the treasure room in order", { skip: skipCompile }, async () => {
      const bs = await loadBullshcript();
      const scripts = ScriptSet.fromDir(bs.api, FOLDER);
      const errors = [...scripts.errorsByPath].flatMap(([path, list]) => list.map((e) => `${path}:${e}`));
      assert.deepEqual(errors, []);
      const activity = scripts.activity(dest);
      assert.ok(activity, `a script starts ${dest}`);
      assert.deepEqual(activity.phases.map((p) => [p.name, p.slice]), PHASES.map((p) => [p, "prison"]));
      assert.equal(activity.start.startSlice, "prison", "the start is the prison region, slice set 8");
      assert.equal(activity.destination, dest);
      assert.equal(activity.missions.length, PHASES.length);
      assert.equal(bs.api.fnv1(WORLD) >>> 0, 0x31c6d538, "arena_champion is the group id of the arena's bundle");
    });
  });

  describe(`${level.title}: the replay on the content export`, { skip: skipReplay }, () => {
    it(`runs from phase 0 to activity_complete through ${level.rounds.length} rounds in the captured order, every assist logged`, async () => {
      const { messages, tokens: seen, completeAt, session } = await replay(level);
      assert.deepEqual(messages.filter((m) => m.type === "phase").map((m) => m.name), PHASES, "the phases, once each, in order");
      assert.ok(completeAt !== undefined, "activity_complete");
      assert.ok(completeAt <= LIMIT_SECONDS, `activity_complete within ${LIMIT_SECONDS} script seconds (at ${completeAt})`);
      assert.ok(messages.some((m) => m.type === "ended"), "the lifetime ends the game");
      const got = seen.map((s) => s.token);
      assert.deepEqual(got, tokens, "the rounds, their lines, twists and bosses, in the captured order");
      const starts = seen.filter((s) => /^obj:round_\d+_objective$/.test(s.token)).map((s) => Math.round(s.at));
      console.log(`# ${dest}: round objectives at (script s) ${starts.join(", ")}; activity_complete at ${Math.round(completeAt)} s, ${session.assistList().length} assists`);

      const logs = messages.filter((m) => m.type === "log").map((m) => m.text);
      assert.deepEqual(logs.filter((t) => /thread \S+ failed|is not a row/.test(t)), [], "no script thread failed and no member is an inert handle");
      const assists = session.assistList();
      assert.ok(assists.length > 0, "the lab assist released the player-only waits");
      assert.equal(logs.filter((t) => t.includes("ASSIST (lab, synthetic)")).length, assists.length, "every assist is logged");
    });

    it("places each round's squads in the order of the capture's waves, the twist's after wave 2", async () => {
      const { tokens: seen, placed } = await replay(level);
      const marks = seen.filter((s) => /^obj:round_\d+_objective$/.test(s.token)).map((s) => s.at);
      assert.equal(marks.length, level.rounds.length);
      const want = expectedPlacements(spec);
      level.rounds.forEach((_, i) => {
        const end = i + 1 < marks.length ? seen.find((s) => s.token === "seq:seq_round_end" && s.at > marks[i]).at : Infinity;
        const got = placed.filter((p) => p.at >= marks[i] && p.at <= end).map((p) => p.name);
        // a squad shows one change for its placement; one placed again in the same round would show twice
        assert.deepEqual([...new Set(got)], [...new Set(want[i])], `round ${i + 1}: the squads, in the order they are placed`);
      });
    });
  });
}

describe("the orders of Prison of Elders' squads", () => {
  it("are the objective's own tasks, by the squads' names", () => {
    const tasks = (...names) => names.map((name) => ({ name: fnv1(name) }));
    const cabal = tasks("boss_task", "snipers", "follow_player_task");
    assert.equal(squadTask("legionary_squads[0]", cabal), "follow_player_task");
    assert.equal(squadTask("sq_boss", cabal), "boss_task");
    assert.equal(squadTask("sq_skolas", cabal), "boss_task");
    assert.equal(squadTask("centurion_sniper_squads[0]", cabal), "snipers");
    assert.equal(squadTask("vandal_sniper_squads[0]", tasks("boss_task", "follow_player_task")), "follow_player_task", "a faction with no task for them");
    assert.equal(squadTask("vip_vex_cloud", cabal), undefined, "a cloud carries the others in");
    assert.equal(squadTask("legionary_squads[0]", tasks("boss_task")), undefined);
    assert.equal(squadTask("sq_boss", undefined), undefined, "an export with no task data");
  });

  it("go out with every squad a round places, a cloud apart", { skip: skipReplay }, async () => {
    for (const level of LEVELS) {
      const { placed } = await replay(level);
      assert.ok(placed.length > 0);
      for (const { name, objective, task } of placed) {
        const has = objective !== undefined && Number.isInteger(task) && task >= 0;
        assert.equal(has, !/cloud/.test(name), `${level.dest}: ${name} task ${task}`);
      }
    }
  });
});

describe("a hard wipe in Prison of Elders", { skip: skipReplay }, () => {
  it("restarts the round it hit, with the same faction and twist, and the level still completes in order", async () => {
    const level = LEVELS.find((l) => l.level === 35);
    const base = await replay(level);
    const at3 = base.tokens.find((s) => s.token === "obj:round_3_objective").at;
    const at4 = base.tokens.find((s) => s.token === "obj:round_4_objective").at;
    const wipeAt = (at3 + at4) / 2 - 20; // in the middle of round 3 (cabal, defend twist)
    const run = await replay(level, { wipeAt });
    assert.ok(run.wipe.at !== undefined && run.wipe.at >= at3, "the wipe fell in round 3");
    assert.ok(run.completeAt !== undefined, "the level completes after the wipe");
    const before = run.tokens.slice(0, run.wipe.tokens).map((s) => s.token);
    const after = run.tokens.slice(run.wipe.tokens).map((s) => s.token);
    assert.equal(before.at(-1) !== "obj:round_4_objective", true, "the wipe came before round 4");
    // after the wipe: round 3 again from its own objective (no airlock), then the rest in order
    const all = expectedTokens(level);
    const from = all.indexOf("obj:round_3_objective");
    assert.deepEqual(after, all.slice(from), "round 3 starts again at its objective with its faction and twist, then rounds 4 to the end");
    // its squads are placed again, from the first wave
    const again = run.placed.slice(run.wipe.placed).map((p) => p.name);
    const first = expectedPlacements(SPECS.find((s) => s.dest === level.dest))[2];
    assert.deepEqual(again.slice(0, first.length), first, "round 3's squads are placed again in the same order");
  });
});
