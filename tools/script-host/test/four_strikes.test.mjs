// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The project's own scripts for five Destiny 1 strikes (ps4/scripts/56578/cosmo_portal_1, cosmo_portal_2,
// mars_portal_1, mars_portal_2, venus_portal_2): each compiles on its own, its bundle
// names are the ones the content's group ids are the FNV-1 of, and, against the private
// content export, it runs offline from phase 0 to activity_complete with the lab assist
// releasing the player-only waits. The compile tests need only BullShcript; the replays
// skip without D1_BUNDLES_DIR (the content export), saying so.
//
// The world's binder (the world group 0x4786c0e0) is not in the folders: the script host
// writes it in memory from the content's rows (synthesiseLifetimeBinders).
// Offline: no emulator, no client, no player. Nothing here says a strike works in game.

import assert from "node:assert/strict";
import { existsSync, readdirSync, readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { describe, it } from "node:test";
import { fileURLToPath } from "node:url";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, scriptsDirFromEnv, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";
import { NATIVE_ROW_TYPE, STAND_IN_ROW_TYPE, types56578 } from "../src/types56578.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
const SCRIPTS = resolve(HERE, "../../../ps4/scripts/56578");

// For each strike: its world, the bundle that holds its phase rows, the phase rows in the
// order the strike plays them with the region each plays in, the encounter bundles (the
// file name of each is its bundle name) and the slice set each region name must be.
const STRIKES = [
  {
    world: "cosmo_portal_1",
    title: "The Devils' Lair",
    phaseBundle: "cosmo_portal1_activity",
    start: ["rocketyard", "phase00"],
    phases: [
      ["phase00", "rocketyard"],
      ["phase01", "refinery"],
      ["phase02", "refinery"],
      ["phase03", "refinery"],
      ["phase04", "blast"],
      ["phase05", "ship"],
      ["phase06", "ship"],
      ["phase07", "ship"],
    ],
    encounters: { enc_refinery_portal1: 0x4c63792c, enc_blast_portal1: 0x634863c2, enc_ship_portal1: 0xfe8501fa },
    regions: { rocketyard: 160, refinery: 152, blast: 16, ship: 168 },
    minMembers: 80,
  },
  {
    world: "cosmo_portal_2",
    title: "The Will of Crota",
    phaseBundle: "cosmo_portal2_activity",
    start: ["dry_sea", "phase00"],
    phases: [
      ["phase00", "dry_sea"],
      ["phase01", "dome_c"],
      ["phase02", "dome_c"],
      ["phase03", "dome_c"],
      ["phase04", "dome_c"],
      ["phase05", "dome_hive"],
      ["phase06", "dome_hive"],
      ["phase07", "dome_hive"],
    ],
    encounters: { enc_dome_c_portal2: 0x5485bb38, enc_dome_hive_portal2: 0x74d68dd5 },
    regions: { dry_sea: 88, dome_c: 72, dome_hive: 80 },
    minMembers: 100,
    // every door on the way has to be opened by the time the strike completes
    doors: ["o_auto_door02", "o_basement_door01", "o_dome_hive_gate01", "o_arena_door01", "o_arena_door02"],
  },
  {
    world: "moon_portal_2",
    title: "The Summoning Pits",
    phaseBundle: "moon_portal_2",
    start: ["hellmouth"],  // the party spawns there; no phase plays in it
    phases: [
      ["phase00", "0x447E4EB5"],
      ["phase01", "0x447E4EB5"],
      ["phase02", "0x447E4EB5"],
      ["phase03", "lowercitadel"],
      ["phase04", "0xF25CEA8D"],
      ["phase05", "0xF25CEA8D"],
    ],
    encounters: { enc_uppercitadel_portal2: 0xc592553b, enc_wormway_portal2: 0x7ae7a451 },
    regions: { hellmouth: 16, lowercitadel: 40 },
    minMembers: 60,
    // the gate locks and the hall exit must be open by the end; the chamber has an object of the same name, so the
    // exit is named with its row (object 4 of the hall bundle)
    doors: ["o_gate_lock01", "o_gate_lock02", "o_gate_lock03", "o_door_dummy t4#4"],
  },
  {
    world: "mars_portal_1",
    title: "Dust Palace",
    phaseBundle: "mars_portal1_activity",
    start: ["downtown", "phase00"],
    phases: [
      ["phase00", "downtown"],
      ["phase01", "downtown"],
      ["phase02", "downtown"],
      ["phase03", "downtown"],
      ["phase04", "penthouse"],
      ["phase05", "penthouse"],
      ["phase06", "courtyard"],
      ["phase07", "courtyard"],
      ["phase08", "courtyard"],
    ],
    encounters: { enc_atrium_portal1: 0xaa6b799a, enc_penthouse_portal1: 0xb9bf56f5, enc_courtyard_portal1: 0x156b66c9 },
    regions: { downtown: 48, penthouse: 136, courtyard: 40 },
    minMembers: 100,
  },
  {
    world: "mars_portal_2",
    title: "Cerberus Vae III",
    phaseBundle: "mars_portal2_activity",
    start: ["mesa", "phase00_mesa_garage"],
    phases: [
      ["phase00_mesa_garage", "mesa"],
      ["phase01_gatehouse_outer_goto", "gatehouse_outer"],
      ["phase02_gatehouse_outer_outpost", "gatehouse_outer"],
      ["phase03_gatehouse_outer_tank", "gatehouse_outer"],
      ["phase04_tank_goto", "tank"],
      ["phase05_tank_commander", "tank"],
      ["phase06_postgame_wrapup", "tank"],
    ],
    encounters: { enc_gatehouse_portal2: 0x8f0e5f60, enc_gatehouse_outer_portal2: 0x70def2b4, enc_tank_portal2: 0xa27c9787 },
    regions: { mesa: 112, gatehouse_outer: 80, tank: 184 },
    minMembers: 100,
  },
  {
    world: "venus_portal_2",
    title: "Winter's Run",
    phaseBundle: "portal_2_activity",
    start: ["baby_shat", "phase_thieves_den_goto"],
    phases: [
      ["phase_thieves_den_goto", "baby_shat"],
      ["phase_dock_goto", "dock"],
      ["phase_dock_objective01", "dock"],
      ["phase_dock_defend", "dock"],
      ["phase_technogod_goto", "technogod"],
      ["phase_technogod_objective02", "technogod"],
      ["phase_technogod_boss", "technogod"],
      ["phase_technogod_outro", "technogod"],
    ],
    encounters: {
      enc_thieves_den_portal2: 0x53061783,
      enc_fallen_dock_portal2: 0x95ea1a17,
      enc_baby_dock_portal2: 0x27ae5a6d,
      enc_technogod_portal2: 0xb51c3dae,
    },
    regions: { baby_shat: 24, dock: 48, technogod: 176 },
    minMembers: 100,
  },
  {
    world: "strike_vampire",
    title: "The Shadow Thief",
    phaseBundle: "strike_vampire",
    start: ["launchtubes", "phase_launchtubes_main"],
    phases: [
      ["phase_launchtubes_main", "launchtubes"],
      ["phase_moonthrone_main", "moonthrone"],
      ...["eye", "pretank", "tank", "chase", "boss", "end"].map((n) => [`phase_moonbay_${n}`, "moonbay"]),
    ],
    encounters: { bundle_d733da5c: 0xd733da5c, bundle_b4046ff3: 0xb4046ff3, bundle_9f24395b: 0x9f24395b },
    unnamed: true,  // no name was found for these bundles: each file is named for its group id
    binder: "0xf29221f5",
    regions: { launchtubes: 24, moonthrone: 64, moonbay: 56 },
    minMembers: 100,
    doors: ["o_gate_intro", "o_gate_exit", "o_gate_exit_ketch", "bay_exit_door_object", "depot_entrance_door_object"],  // o_side_door is made, never ordered, as recorded
  },
  {
    world: "mars_portal_3",
    title: "The Undying Mind",
    phaseBundle: "mars_portal3_activity",
    start: ["lowergarden", "phase_lowergarden"],
    phases: [
      ["phase_lowergarden", "lowergarden"],
      ["phase_uppergarden", "uppergarden"],
      ["phase_upper_uppergarden", "uppergarden"],
      ["phase_hypogeum", "hypogeum"],
      ["phase_boss", "hypogeum"],
      ["phase_end", "hypogeum"],
    ],
    encounters: { enc_lowergarden_portal3: 0x4cdabefe, enc_uppergarden_portal3: 0x66dc83e1, enc_hypogeum_portal3: 0x8ea7860a },
    binder: "0xf29221f5",
    regions: { lowergarden: 104, uppergarden: 200, hypogeum: 88 },
    minMembers: 90,
    doors: ["o_lowergarden_door", "o_door_lowergarden", "o_door_hypogeum"],  // the x and y walls are made, never raised, as recorded
  },
  {
    world: "venus_portal_1",
    title: "The Nexus",
    phaseBundle: "strike_1_activity",
    start: ["0x1AD5E415", "engineering_phase"],
    phases: [
      ["engineering_phase", "0x1AD5E415"],
      ["engineering_trans_phase", "engineering"],
      ["dig_site_phase", "dig_site"],
      ["ruins_phase", "vex_ruins"],
      ["end_phase", "vex_ruins"],
    ],
    encounters: { enc_dig_site_strike1: 0x5de7d8e2, enc_engineering_strike1: 0x97438d09, enc_ruins_strike1: 0x9cf47ad5 },
    binder: "0xf29221f5",
    regions: { dig_site: 40, engineering: 56, vex_ruins: 216 },
    minMembers: 80,
    doors: ["o_portal_end_door", "strike_door_device"],
  },
];

const ASSIST_SECONDS = 20; // the lab's usual delay (D1_AH_SCRIPTS_ASSIST), ours
const LIMIT_SECONDS = 7200; // ours: a generous replay budget in script seconds

const skipCompile = findBullshcript() ? false : "no built BullShcript checkout (set D1_BULLSHCRIPT_DIR)";

function sourceFiles(dir) {
  const out = [];
  for (const entry of readdirSync(dir, { withFileTypes: true })) {
    const path = join(dir, entry.name);
    if (entry.isDirectory()) out.push(...sourceFiles(path));
    else if (/\.(es|esp|esu|bs)$/.test(entry.name)) out.push(path);
  }
  return out;
}

// Every row-typed member the folder declares, with the names the host looks them up
// by (a phase's members under the phase row's name, a class instance's under its
// own name, an array element as name[i]), must be a row of its bundle with the row
// type of its native type. The replay's own check (unresolved bindings) only sees
// the members a run touches.
function declaredMembersProblems(bs, scripts, activity, content, phaseBundle) {
  const types = types56578(bs.api.ActivityBundleItemType);
  const byGroup = new Map(content.bundles.map((b) => [b.bundle >>> 0, b]));
  const classByName = new Map();
  for (const f of scripts.files) {
    const decl = scripts.schemaOf(f.path);
    if (decl?.name) classByName.set(decl.name, f.path);
  }
  const problems = [];
  let checked = 0;
  const expand = (path, prefix, rows, where) => {
    for (const m of scripts.schemaOf(path).members ?? []) {
      if (["method", "thread", "int", "bool", "real", "handle"].includes(m.kind)) continue;
      const arr = /^static_array<\s*(\w+)\s*,\s*(\d+)\s*>$/.exec(m.type);
      const type = arr ? arr[1] : m.type;
      for (let i = 0; i < (arr ? Number(arr[2]) : 1); i++) {
        const name = `${prefix}${m.name}${arr ? `[${i}]` : ""}`;
        if (classByName.has(type)) {
          expand(classByName.get(type), `${name}.`, rows, where);
          continue;
        }
        // an interactable (or device, capturable) is a host-side handle bound to an object row by the script
        if (STAND_IN_ROW_TYPE[type]) continue;
        // an activity flag is on the players, bound by identifier: no row
        if (type === "activity_flag") continue;
        if (/^(c_)?command_script$/.test(type)) continue; // the scripts' own, no row
        const want = NATIVE_ROW_TYPE[type] ? types[NATIVE_ROW_TYPE[type]] : undefined;
        if (want === undefined) {
          problems.push(`${where}: ${name} has the type ${type}, which has no row type`);
          continue;
        }
        checked += 1;
        const row = rows.get(name);
        if (!row) problems.push(`${where}: ${name} (${type}) is not a row`);
        else if (row.typeId !== want) problems.push(`${where}: ${name} is a ${type} but the row's type is ${row.typeId}`);
      }
    }
  };
  const root = byGroup.get(bs.api.fnv1(phaseBundle) >>> 0);
  const rootRows = new Map(root.rows.map((r) => [r.name, r]));
  for (const m of scripts.schemaOf(activity.root).members.filter((x) => x.kind === "class_instance")) {
    expand(classByName.get(m.type), `${m.name}.`, rootRows, `phase ${m.name}`);
  }
  for (const f of scripts.files) {
    const decl = scripts.schemaOf(f.path);
    if (decl?.activityBundleName === undefined || f.path === activity.root) continue;
    const bundle = byGroup.get(decl.activityBundleName >>> 0);
    if (!bundle) {
      problems.push(`${f.path}: its bundle is not in the content`);
      continue;
    }
    expand(f.path, "", new Map(bundle.rows.map((r) => [r.name, r])), f.path.split("/").pop());
  }
  return { checked, problems };
}

for (const strike of STRIKES) {
  const { world } = strike;
  const FOLDER = join(SCRIPTS, world);
  const bundlesFile = bundlesPathFor(world);
  const skipReplay = skipCompile
    ? skipCompile
    : !bundlesFile
      ? `D1_BUNDLES_DIR is not set to the content export folder holding ${world}.json`
      : false;
  if (skipReplay) {
    console.log(`# ${world} replay skipped: ${skipReplay}`);
  }

  describe(`${strike.title} script folder (${world})`, () => {
    it("carries the licence header in every script", () => {
      const files = sourceFiles(FOLDER);
      assert.ok(files.length >= 10, "the folder has its scripts");
      for (const path of files) {
        const head = readFileSync(path, "utf8").split("\n", 2);
        assert.match(head[0], /^# SPDX-FileCopyrightText: /, path);
        assert.equal(head[1], "# SPDX-License-Identifier: GPL-2.0-or-later", path);
      }
    });

    it(`is what D1_SCRIPTS_DIR_FOR=${world}=<folder> names`, () => {
      assert.equal(scriptsDirFromEnv({ D1_SCRIPTS_DIR_FOR: `${world}=${FOLDER}` }, world), FOLDER);
      assert.ok(existsSync(join(FOLDER, `es/${world}/${world}.es`)));
    });

    it(`compiles with no errors and starts activity ${world} with its phases in order`, { skip: skipCompile }, async () => {
      const bs = await loadBullshcript();
      const scripts = ScriptSet.fromDir(bs.api, FOLDER);
      const activity = scripts.activity(world);
      assert.ok(activity, `a script starts ${world}`);
      assert.deepEqual(activity.phases.map((p) => [p.name, p.slice]), strike.phases);
      assert.equal(activity.start.startSlice, strike.start[0], "the strike starts in the region the activity table names");
      assert.equal(activity.missions.length, strike.phases.length);
      const errors = [...scripts.errorsByPath].flatMap(([path, list]) => list.map((e) => `${path}:${e}`));
      assert.deepEqual(errors, []);
      for (const [name, group] of Object.entries(strike.encounters)) {
        if (!strike.unnamed) assert.equal(bs.api.fnv1(name) >>> 0, group, `${name} is fnv1 of its bundle's group id`);
        assert.ok(existsSync(join(FOLDER, `es/${world}/${world}/${name}.es`)), `${name}.es is the encounter's script`);
      }
    });
  });

  describe(`the ${strike.title} replay on the content export`, { skip: skipReplay }, () => {
    it("binds every declared member to a row of its bundle, with the row's type", async () => {
      const bs = await loadBullshcript();
      const scripts = ScriptSet.fromDir(bs.api, FOLDER);
      const { checked, problems } = declaredMembersProblems(bs, scripts, scripts.activity(world), readBundlesFile(bundlesFile), strike.phaseBundle);
      console.log(`# ${world}: ${checked} declared members checked against their rows`);
      assert.ok(checked > strike.minMembers, `the folder declares many members (${checked})`);
      assert.deepEqual(problems, []);
    });

    it(`runs from phase 0 to activity_complete through the ${strike.phases.length} phases in order, every assist logged`, async () => {
      const bs = await loadBullshcript();
      const bundles = readBundlesFile(bundlesFile);
      const hashOf = new Map((bundles.slices ?? []).map((s) => [s.region_hash >>> 0, s.slice_set]));
      for (const [name, set] of Object.entries(strike.regions)) {
        assert.equal(hashOf.get(bs.api.fnv1(name) >>> 0), set, `${name} is the region of slice set ${set}`);
      }
      const synth = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, FOLDER), bundles);
      assert.deepEqual(synth.notes, [`synthesised a lifetime binder for bundle ${strike.binder ?? "0x4786c0e0"}`], "only the world's group needs one");
      const session = await ActivitySession.create({
        activity: world,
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
      const take = (out) => messages.push(...out);
      take(session.handle({ type: "start" }));
      take(session.handle({ key: "0", type: "player_spawned" }));
      const ready = messages.find((m) => m.type === "ready");
      assert.deepEqual(ready.unresolved, [], "every member binds to a row of the content");

      let completeAt;
      const phaseAt = [];
      for (let tick = 1; tick <= LIMIT_SECONDS * session.tickHz; tick++) {
        const out = session.handle({ now: tick, type: "tick" });
        take(out);
        for (const m of out) if (m.type === "phase") phaseAt.push(`${m.name} ${Math.round(session.runtime.now)}`);
        if (completeAt === undefined && out.some((m) => m.type === "activity_complete")) {
          completeAt = session.runtime.now;
        }
        if (messages.some((m) => m.type === "ended")) break;
      }

      assert.deepEqual(
        messages.filter((m) => m.type === "phase").map((m) => m.name),
        strike.phases.map(([name]) => name),
        "the phases, once each, in order"
      );
      assert.ok(completeAt !== undefined, "activity_complete");
      assert.ok(completeAt <= LIMIT_SECONDS, `activity_complete within ${LIMIT_SECONDS} script seconds (at ${completeAt})`);
      assert.ok(messages.some((m) => m.type === "ended"), "the lifetime ends the game");
      console.log(`# ${world}: phases began at (script s) ${phaseAt.join(", ")}; activity_complete at ${Math.round(completeAt)} s, ${session.assistList().length} assists`);

      const logs = messages.filter((m) => m.type === "log").map((m) => m.text);
      assert.deepEqual(logs.filter((t) => /thread \S+ failed|is not a row/.test(t)), [], "no script thread failed and no member is an inert handle");
      for (const door of strike.doors ?? []) {
        assert.ok(logs.some((t) => t.includes(door) && /device position (1|0\.69999\d*) /.test(t)), `${door} is opened`);  // 0.7: the arena doors' recorded value
      }
      const assists = session.assistList();
      assert.ok(assists.length > 0, "the lab assist released the player-only waits");
      assert.equal(
        logs.filter((t) => t.includes("ASSIST (lab, synthetic)")).length,
        assists.length,
        "every assist is logged"
      );
    });
  });
}

const crota = bundlesPathFor("cosmo_portal_2", process.env);
const noCrota = !findBullshcript() ? "no built BullShcript checkout" : !crota ? "no content export (set D1_BUNDLES_DIR)" : false;
if (noCrota) console.log(`# Omnigul's first appearance skipped: ${noCrota}`);
describe("The Will of Crota: Omnigul's first appearance (replay, assist off)", { skip: noCrota }, () => {
  it("she stays above half health, leaves at it, and the rounds follow with the orders of her room", async () => {
    const W = "cosmo_portal_2";
    const bs = await loadBullshcript();
    const bundles = readBundlesFile(crota);
    const { scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, W)), bundles);
    const session = await ActivitySession.create({ activity: W, bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex: 6, scripts });
    const rows = bundles.bundles.flatMap((b) => b.rows.map((r) => ({ ...r, bundle: b.bundle })));
    const bodies = new Map();
    const orders = new Map();
    const take = (out) => {
      for (const c of out.filter((m) => m.type === "rows").flatMap((m) => m.changes)) {
        const row = rows.find((r) => r.bundle === c.item.bundle && r.typeIndex === c.item.typeIndex);
        if (c.kind === "squad") bodies.set(row.name, c.state.bodies ?? 0);
        if (c.kind === "squad" && c.state.objective) orders.set(row.name, rows.find((r) => r.bundle === c.state.objective.bundle && r.typeId === c.state.objective.typeId && r.typeIndex === c.state.objective.typeIndex).name);
        if (c.kind === "playerTrigger" && c.state.enabled) take(session.handle({ type: "trigger", bundle: c.item.bundle, type_index: c.item.typeIndex }));
      }
    };
    const tell = (type, name, more) => {
      const r = rows.find((x) => x.name === name);
      take(session.handle({ type, bundle: r.bundle, type_index: r.typeIndex, ...more }));
    };
    const wait = (seconds) => { for (let i = 0; i < seconds * session.tickHz; i++) take(session.handle({ now: session.ticks + 1, type: "tick" })); };
    take(session.handle({ type: "start" }));
    take(session.handle({ key: "0", type: "player_spawned" }));
    wait(5);
    tell("squad_alive", "sq_bossbattle_boss01", { count: 1 });
    tell("actor_alive", "sq_bossbattle_boss01__wizard01", { alive: true });
    wait(25);
    tell("actor_health", "sq_bossbattle_boss01__wizard01", { fraction: 0.6 });
    wait(60);
    assert.equal(bodies.get("sq_bossbattle_boss01"), 1, "still there at 0.6");
    assert.ok(!bodies.get("sq_bossbattle_boss02"), "no round yet");
    tell("actor_health", "sq_bossbattle_boss01__wizard01", { fraction: 0.45 });
    wait(3);
    assert.equal(bodies.get("sq_bossbattle_boss01"), 0, "gone below half");
    assert.equal(bodies.get("sq_bossbattle_boss02"), 1, "the first round");
    const first = [...bodies].filter(([name, n]) => n > 0 && name.startsWith("sq_bossbattle_"));
    for (const [name] of first) tell("squad_alive", name, { count: 1 });
    tell("actor_alive", "sq_bossbattle_boss02__doppleganger", { alive: true });
    wait(3);
    tell("actor_alive", "sq_bossbattle_boss02__doppleganger", { alive: false });
    for (const [name, n] of first) {
      tell("squad_tally", name, { tally: [n] });
      tell("squad_alive", name, { count: 0 });
    }
    wait(10);
    for (const name of ["sq_bossbattle_knight02", "sq_bossbattle_knight02x2", "sq_bossbattle_hive02"]) {
      assert.ok(bodies.get(name) > 0, `${name} comes with the second round`);
      assert.equal(orders.get(name), "obj_witch_battle", name);
    }
  });
});
