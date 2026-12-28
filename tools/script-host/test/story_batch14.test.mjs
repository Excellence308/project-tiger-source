// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The project's own scripts for five quest worlds that had only the start-only stub: A March of Fire (ps4/scripts/56578/quest_rock),
// A Ranger Lost (quest_scissors), A Khvostov Rising (mission_memory), Shadow Call (quest_helium) and Knock Knock (quest_lithium): each compiles on its own, its bundle names are the ones the
// content's group ids are the FNV-1 of (a bundle no name was found for is a file named for its group id), and, against the private content
// export, it runs offline from phase 0 to activity_complete with the lab assist releasing the player-only waits, through its phases in
// order. None of the three has a live capture: the order of the phases and objectives, the start slice and every wait are inferred from the
// row names (the READMEs say how). The compile tests need only BullShcript; the replays skip without D1_BUNDLES_DIR (the content export),
// saying so. Modelled on story_batch12.test.mjs.
//
// The world's binder (the world group, 0x4786c0e0) is not in the folders: the script host writes it in memory from
// the content's rows (synthesiseLifetimeBinders).
// Offline: no emulator, no client, no player. Nothing here says a mission works in game.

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
import { neverPlacedIn } from "../tools/strike-gen/never_placed.mjs";
import { clientReporter } from "../tools/test-support/client_reports.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
const SCRIPTS = resolve(HERE, "../../../ps4/scripts/56578");

// For each mission: its world, the bundle that holds its phase rows (a group id when no name was found), the phase rows in the order the
// mission plays them with the region each plays in, the objectives each phase announces in order, the encounter bundles (the file name of
// each is its bundle name) and the slice sets each region name must be. There is no capture of any of the three: the start slices, slice
// sets, regions and orders below are inferred from the row names and the world table: test targets, not constants.
const SOURCE = (what) => `the ${what} the world table and the row names give (no live capture exists for these worlds)`;

const STRIKES = [
  {
    "world": "quest_hydrogen",
    "title": "The Prime's Path",
    "binder": 1200013536,
    "phaseBundle": "quest_hydrogen",
    "start": [
      "0xae6c430f",
      "hydrogen_gatehouse_goto_phase"
    ],
    "startSlice": 112,
    "phases": [
      [
        "hydrogen_gatehouse_goto_phase",
        "0xae6c430f"
      ],
      [
        "hydrogen_gatehouse_main_phase",
        "0xe4f268a4"
      ],
      [
        "hydrogen_warbase_main_phase",
        "0xe4f268a4"
      ],
      [
        "hydrogen_warbase_boss_phase",
        "0x5300f932"
      ]
    ],
    "objectives": [
      "hydrogen_gatehouse_goto_phase.hydrogen_goto_gatehouse_objective",
      "hydrogen_gatehouse_main_phase.hydrogen_main_gatehouse_objective",
      "hydrogen_warbase_main_phase.hydrogen_main_warbase_objective",
      "hydrogen_warbase_boss_phase.hydrogen_boss_warbase_objective"
    ],
    "encounters": {
      "bundle_e315b80a": 3809851402,
      "bundle_c16fc9ec": 3245328876
    },
    "regions": {
      "0xae6c430f": [
        112
      ],
      "0xe4f268a4": [
        72
      ],
      "0x5300f932": [
        224
      ]
    },
    "minMembers": 8
  },
  {
    "world": "quest_oxygen",
    "title": "A New Den",
    "binder": 1200013536,
    "phaseBundle": "quest_oxygen",
    "start": [
      "0x2dec5fa8",
      "oxygen_gatehouse_outer_goto_phase"
    ],
    "startSlice": 208,
    "phases": [
      [
        "oxygen_gatehouse_outer_goto_phase",
        "0x2dec5fa8"
      ],
      [
        "oxygen_gatehouse_outer_main_phase",
        "0x47b101e0"
      ],
      [
        "oxygen_gatehouse_goto_phase",
        "0x47b101e0"
      ],
      [
        "oxygen_gatehouse_main_phase",
        "0xae6c430f"
      ]
    ],
    "objectives": [
      "oxygen_gatehouse_outer_goto_phase.oxygen_goto_gatehouse_outer_objective",
      "oxygen_gatehouse_outer_main_phase.oxygen_main_gatehouse_outer_objective",
      "oxygen_gatehouse_goto_phase.oxygen_goto_gatehouse_objective",
      "oxygen_gatehouse_main_phase.oxygen_main_gatehouse_objective"
    ],
    "encounters": {
      "bundle_5b08155e": 1527256414,
      "bundle_844f6b71": 2219797361
    },
    "regions": {
      "0x2dec5fa8": [
        208
      ],
      "0x47b101e0": [
        80
      ],
      "0xae6c430f": [
        112
      ]
    },
    "minMembers": 8
  },
  {
    "world": "quest_peekaboo",
    "title": "Blighted Coven",
    "binder": 1200013536,
    "phaseBundle": "quest_peekaboo",
    "start": [
      "0x6aa103db",
      "exterior_phase"
    ],
    "startSlice": 56,
    "phases": [
      [
        "exterior_phase",
        "0x6aa103db"
      ],
      [
        "interior_phase",
        "0x6aa103db"
      ],
      [
        "blackout_phase",
        "0x6aa103db"
      ]
    ],
    "objectives": [
      "exterior_phase.destroy_blights_objective",
      "interior_phase.kill_taken_objective",
      "blackout_phase.kill_wizards_objective"
    ],
    "encounters": {
      "bundle_feb5625c": 4273300060,
      "bundle_e4ae268a": 3836618378,
      "bundle_95839a41": 2508429889
    },
    "regions": {
      "0x6aa103db": [
        56
      ]
    },
    "minMembers": 8,
    "bare": [
      "destroy_blights_objective",
      "kill_taken_objective",
      "kill_wizards_objective",
      "tunnel_nav_point"
    ]
  },
  {
    world: "quest_rock",
    binder: 0x4786c0e0,
    title: "A March of Fire",
    phaseBundle: "quest_rock",
    start: ["plaza", "phase_opening_cri"],
    startSlice: 121,
    startState: "phase_opening_cri",
    phases: [
      ["phase_opening_cri", "plaza"],
      ["phase_engineering_goto", "engineering"],
      ["phase_engineering_get_cache", "engineering"],
      ["phase_dig_site_goto", "dig_site"],
      ["phase_dig_site_kill_vex", "dig_site"],
      ["phase_dig_site_scan", "dig_site"],
    ],
    objectives: [
      "phase_engineering_goto.pf_obj_travel_to_st",
      "phase_engineering_get_cache.pf_obj_find_antenna",
      "phase_dig_site_goto.pf_obj_find_sunbreakers",
      "phase_dig_site_kill_vex.pf_obj_kill_vex",
      "phase_dig_site_scan.pf_obj_scan_titan",
    ],
    encounters: { bundle_7e4ce41d: 0x7e4ce41d, bundle_ff87b71e: 0xff87b71e },
    regions: { plaza: [120, 121], engineering: [56], dig_site: [40] },
    minMembers: 10,
  },
  {
    world: "quest_scissors",
    binder: 0x4786c0e0,
    title: "A Ranger Lost",
    phaseBundle: "quest_scissors",
    start: ["southern_tides", "phase_opening_cri"],
    startSlice: 169,
    startState: "phase_opening_cri",
    phases: [
      ["phase_opening_cri", "southern_tides"],
      ["phase_northerntides_goto", "northern_tides"],
      ["phase_northerntides_track", "northern_tides"],
      ["phase_northerntides_kill", "northern_tides"],
      ["phase_northerntides_gate", "northern_tides"],
    ],
    objectives: [
      "phase_northerntides_goto.pf_obj_northerntides_goto",
      "phase_northerntides_track.pf_obj_northerntides_tvo",
      "phase_northerntides_kill.pf_obj_northerntides_kill",
      "phase_northerntides_gate.pf_obj_northerntides_ghost",
    ],
    encounters: { bundle_e33925e9: 0xe33925e9 },
    regions: { southern_tides: [168, 169], northern_tides: [104] },
    minMembers: 10,
  },
  {
    world: "mission_memory",
    binder: 0x4786c0e0,
    title: "A Khvostov Rising",
    phaseBundle: "mission_memory",
    start: ["hangar", "phase_hinthangar"],
    startSlice: 80,
    phases: [
      ["phase_hinthangar", "hangar"],
      ["phase_hintgraveyard", "graveyard"],
      ["phase_hintbreach", "breach"],
      ["phase_combatbreach", "breach"],
      ["phase_hinthighway", "highway"],
    ],
    objectives: [
      "phase_hinthangar.pobj_hinthangar",
      "phase_hintgraveyard.pobj_gotograveyard",
      "phase_hintgraveyard.pobj_chasecaptain",
      "phase_hintbreach.pobj_goto_breach",
      "phase_hintbreach.pobj_hintbreach",
      "phase_combatbreach.pobj_combatbreach",
      "phase_combatbreach.pobj_stashbreach",
      "phase_hinthighway.pobj_gotorail",
      "phase_hinthighway.pobj_storm_ketch",
    ],
    encounters: { bundle_82e0ce44: 0x82e0ce44, bundle_dc87362c: 0xdc87362c, bundle_d04b35d2: 0xd04b35d2, bundle_3d46de1e: 0x3d46de1e },
    regions: { hangar: [80], graveyard: [56], breach: [16], highway: [88] },
    minMembers: 10,
  },
  {
    world: "quest_helium",
    binder: 0x4786c0e0,
    title: "Shadow Call",
    phaseBundle: "quest_helium",
    start: ["0x69f9e3f6", "helium_ball_main_phase"],
    startSlice: 8,
    phases: [["helium_ball_main_phase", "0x69f9e3f6"]],
    objectives: ["helium_ball_main_phase.helium_main_ball_objective"],
    encounters: { bundle_45b25feb: 0x45b25feb },
    regions: { "0x69f9e3f6": [8] },
    minMembers: 10,
  },
  {
    world: "quest_lithium",
    binder: 0x4786c0e0,
    title: "Knock Knock",
    phaseBundle: "quest_lithium",
    start: ["0x6d64aa42", "lithium_rubicon_goto_phase"],
    startSlice: 8,
    phases: [
      ["lithium_rubicon_goto_phase", "0x6d64aa42"],
      ["lithium_mesa_goto_phase", "0x6d64aa42"],
      ["lithium_mesa_main_phase", "mesa"],
    ],
    objectives: [
      "lithium_rubicon_goto_phase.lithium_goto_rubicon_objective",
      "lithium_mesa_goto_phase.lithium_goto_mesa_objective",
      "lithium_mesa_main_phase.lithium_main_mesa_objective",
    ],
    encounters: { bundle_75bb76f0: 0x75bb76f0 },
    regions: { "0x6d64aa42": [8], mesa: [112] },
    minMembers: 10,
  },
  {
    world: "quest_catalyst",
    binder: 0x4786c0e0,
    title: "Entropy's Pinnacle",
    phaseBundle: "quest_catalyst",
    start: ["0x8e80d8be", "complex_phase"],
    startSlice: 24,
    phases: [["complex_phase", "0x8e80d8be"], ["lower_tower_phase", "lower_tower"], ["tower_blocks_phase", "tower"], ["tower_platform_phase", "tower"], ["tower_boss_phase", "tower"]],
    objectives: ["complex_phase.find_shade_objective", "tower_platform_phase.destroy_taken_objective", "tower_boss_phase.kill_shade_objective"],
    bare: ["find_shade_objective", "destroy_taken_objective", "kill_shade_objective", "lift_nav_point"],
    encounters: { bundle_588daa41: 0x588daa41, bundle_c6348bb7: 0xc6348bb7 },
    regions: { "0x8e80d8be": [24], lower_tower: [96], tower: [192] },
    whileBoss: /^minion_wave_[2-6]_/,
    minMembers: 10,
  },
  {
    world: "quest_sightline",
    binder: 0x4786c0e0,
    title: "Kings of Decay",
    phaseBundle: "quest_sightline",
    start: ["rocketyard", "rocketyard_phase"],
    startSlice: 160,
    phases: [["rocketyard_phase", "rocketyard"], ["command_entrance_phase", "rocketyard"], ["command_lookout_phase", "command"]],
    objectives: ["rocketyard_phase.rocketyard_kill_boss_objective", "command_entrance_phase.hunt_taken_objective", "command_lookout_phase.kill_shade_objective"],
    bare: ["rocketyard_kill_boss_objective", "hunt_taken_objective", "kill_shade_objective"],
    encounters: { bundle_3fdf251c: 0x3fdf251c, bundle_41a7d88d: 0x41a7d88d },
    regions: { rocketyard: [160], command: [32] },
    minMembers: 10,
  },
  {
    world: "mission_rook",
    binder: 0x4786c0e0,
    title: "Pretender to the Throne",
    phaseBundle: "mission_rook",
    start: ["0x7db16db9", "phase_rook_goto_block"],
    startSlice: 152,
    phases: [["phase_rook_goto_block", "0x7db16db9"], ["phase_block_malok", "block"], ["phase_block_post_boss", "block"]],
    objectives: ["phase_rook_goto_block.objective_goto_block", "phase_block_malok.objective_empty_block", "phase_block_malok.objective_destroy_malok"],
    encounters: { bundle_3fb99687: 0x3fb99687, bundle_92fe2532: 0x92fe2532, bundle_bdff5892: 0xbdff5892 },
    regions: { "0x7db16db9": [152], block: [0] },
    minMembers: 10,
  },
  {
    world: "quest_deadflower",
    binder: 0x4786c0e0,
    title: "Dread Patrol",
    phaseBundle: "quest_deadflower",
    start: ["0x2c0a62ee", "plant0sight_breach_phase"],
    startSlice: 8,
    phases: [["plant0sight_breach_phase", "0x2c0a62ee"], ["plant1_wall_phase", "0x7db16db9"], ["race_wall_phase", "0x7db16db9"], ["plant2_core_phase", "core"], ["takenhunt_shroud_phase", "shroud"]],
    objectives: ["plant0sight_breach_phase.plant_beacon0", "plant1_wall_phase.plant_beacon1", "plant2_core_phase.plant_beacon2", "takenhunt_shroud_phase.patrol_taken_hunt_shroud"],
    encounters: { bundle_4e8d6ed0: 0x4e8d6ed0, bundle_6c4aec54: 0x6c4aec54, bundle_3fb99687: 0x3fb99687, bundle_e617722b: 0xe617722b, bundle_9eb9d975: 0x9eb9d975 },
    regions: { "0x2c0a62ee": [8], "0x7db16db9": [152], core: [72], shroud: [128] },
    minMembers: 10,
  },
  {
    world: "quest_apollo",
    binder: 0x4786c0e0,
    title: "Tenebrous Tunnels",
    phaseBundle: "quest_apollo",
    start: ["transit", "transit_phase"],
    startSlice: 192,
    phases: [
      ["transit_phase", "transit"],
      ["lobby_a_phase", "lobby"],
      ["lobby_b_phase", "lobby"],
      ["subway_phase", "subway"],
      ["catacombs_phase", "catacombs"],
      ["uppergarden_phase", "uppergarden"],
      ["uppergarden_scan_phase", "uppergarden"],
    ],
    objectives: [
      "transit_phase.track_taken_objective",
      "catacombs_phase.chase_shade_objective",
      "uppergarden_phase.kill_taken_objective",
      "uppergarden_scan_phase.scan_gate_objective",
    ],
    bare: ["track_taken_objective", "chase_shade_objective", "kill_taken_objective", "scan_gate_objective", "catacombs_nav_point", "boss_nav_point"],
    encounters: { bundle_4e9dfa65: 0x4e9dfa65, bundle_c9515940: 0xc9515940, bundle_d2857cbb: 0xd2857cbb, bundle_19c643d9: 0x19c643d9, bundle_fa1c069f: 0xfa1c069f },
    regions: { transit: [192], lobby: [96], subway: [176], catacombs: [32], uppergarden: [200] },
    minMembers: 10,
  },
  {
    world: "quest_nitrogen",
    binder: 0x4786c0e0,
    title: "Blood in the Garden",
    phaseBundle: "quest_nitrogen",
    start: ["uppergarden", "nitrogen_lower_garden_goto_phase"],
    startSlice: 200,
    phases: [
      ["nitrogen_lower_garden_goto_phase", "uppergarden"],
      ["nitrogen_lower_garden_main_phase", "lowergarden"],
    ],
    objectives: [
      "nitrogen_lower_garden_goto_phase.nitrogen_goto_lower_garden_objective",
      "nitrogen_lower_garden_main_phase.nitrogen_main_lower_garden_objective",
    ],
    encounters: { bundle_1e92ac86: 0x1e92ac86 },
    regions: { uppergarden: [200], lowergarden: [104] },
    minMembers: 10,
  },
  {
    world: "quest_paper",
    binder: 0x4786c0e0,
    title: "A Spark in Shadow",
    phaseBundle: "quest_paper",
    start: ["lobby", "opening_cri_phase"],
    startSlice: 97,
    startState: "opening_cri_phase",
    phases: [
      ["opening_cri_phase", "lobby"],
      ["goto_lobby_phase", "lobby"],
      ["goto_subway_phase", "lobby"],
      ["subway_action_phase", "subway"],
      ["subway_boss_phase", "subway"],
    ],
    objectives: [
      "goto_lobby_phase.pf_obj_goto_lobby",
      "goto_subway_phase.pf_obj_goto_subway",
      "subway_action_phase.pf_obj_find_vekron",
      "subway_boss_phase.pf_obj_kill_vekron",
    ],
    encounters: { bundle_65f8d907: 0x65f8d907, bundle_d1806916: 0xd1806916 },
    regions: { lobby: [96, 97], subway: [176] },
    minMembers: 10,
  },
  {
    world: "quest_radium",
    binder: 0x4786c0e0,
    title: "The First Firewall",
    phaseBundle: 0x869be095,
    start: ["0xe9d33edc", "phase_radium_intro"],
    startSlice: 88,
    phases: [
      ["phase_radium_intro", "0xe9d33edc"],
      ["phase_radium_main", "ball"],
      ["phase_radium_boss", "rasputin"],
    ],
    objectives: [
      "phase_radium_intro.sp_objective_goto_terminal",
      "phase_radium_main.sp_objective_goto",
      "phase_radium_boss.sp_objective_kill",
    ],
    encounters: { bundle_8cde803a: 0x8cde803a, bundle_c2348fd9: 0xc2348fd9 },
    regions: { "0xe9d33edc": [88], ball: [8], rasputin: [136] },
    minMembers: 10,
  },
];



const ASSIST_SECONDS = 20; // this test's replay value: the lab assist's delay used in these offline replays, ours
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
function declaredMembersProblems(bs, scripts, activity, content, phaseBundle, bare = []) {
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
        // a listener is the script's own; a scan gives it its ghost link by bundle and name (src/ghost_scans.mjs)
        if (type === "interactable_incident_listener") continue;
        const want = NATIVE_ROW_TYPE[type] ? types[NATIVE_ROW_TYPE[type]] : undefined;
        if (want === undefined) {
          problems.push(`${where}: ${name} has the type ${type}, which has no row type`);
          continue;
        }
        checked += 1;
        // a row that carries no phase prefix (Paradox's five story objectives) is the phase member's row by its bare name: the host looks a
        // phase member up under the phase's name and then bare
        const bareName = name.replace(/^[^.]+\./, "");
        const row = rows.get(name) ?? (bare.some((b) => bareName === b || bareName.startsWith(`${b}.`)) ? rows.get(bareName) : undefined);
        if (!row) problems.push(`${where}: ${name} (${type}) is not a row`);
        else if (row.typeId !== want) problems.push(`${where}: ${name} is a ${type} but the row's type is ${row.typeId}`);
      }
    }
  };
  const root = byGroup.get(typeof phaseBundle === "number" ? phaseBundle >>> 0 : bs.api.fnv1(phaseBundle) >>> 0);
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
      assert.ok(files.length >= 4, "the folder has its scripts");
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
      assert.equal(activity.start.startSlice, strike.start[0], `the mission starts in ${SOURCE("region")}`);
      assert.equal(activity.missions.length, strike.phases.length);
      // the objectives each phase runs, in the order of the phase files (inferred from the row names: no capture exists): the announce() calls of the phase files, in file order
      const announced = [];
      strike.phases.forEach(([phase], i) => {
        const text = readFileSync(join(FOLDER, `es/${world}/${world}/${world}_mission${i + 1}.esp`), "utf8");
        for (const m of text.matchAll(/^\s+(\w+)\.announce\(\)$/gm)) announced.push(`${phase}.${m[1]}`);
      });
      assert.deepEqual(announced, strike.objectives, "the objectives, in the order of the phase files");
      const errors = [...scripts.errorsByPath].flatMap(([path, list]) => list.map((e) => `${path}:${e}`));
      assert.deepEqual(errors, []);
      for (const [name, group] of Object.entries(strike.encounters)) {
        // a bundle no name was found for is a file named for its group id and its script names the id in hex
        if (name.startsWith("bundle_")) {
          assert.equal(name, `bundle_${group.toString(16).padStart(8, "0")}`, "the file is named for the group id");
          const text = readFileSync(join(FOLDER, `es/${world}/${world}/${name}.es`), "utf8");
          assert.ok(text.split(/\r?\n/).includes(`@activity_bundle(0x${group.toString(16).padStart(8, "0")})`), "the script names its bundle by the group id");
        } else assert.equal(bs.api.fnv1(name) >>> 0, group, `${name} is fnv1 of its bundle's group id`);
        assert.ok(existsSync(join(FOLDER, `es/${world}/${world}/${name}.es`)), `${name}.es is the encounter's script`);
      }
    });
  });

  describe(`the offline, synthetic replay of ${strike.title} on the content export`, { skip: skipReplay }, () => {
    it("binds every declared member to a row of its bundle, with the row's type", async () => {
      const bs = await loadBullshcript();
      const scripts = ScriptSet.fromDir(bs.api, FOLDER);
      const { checked, problems } = declaredMembersProblems(bs, scripts, scripts.activity(world), readBundlesFile(bundlesFile), strike.phaseBundle, strike.bare);
      console.log(`# ${world}: ${checked} declared members checked against their rows`);
      assert.ok(checked > strike.minMembers, `the folder declares many members (${checked})`);
      assert.deepEqual(problems, []);
    });

    it(`runs from phase 0 to activity_complete through the ${strike.phases.length} phases in order, every assist logged (offline, synthetic)`, async () => {
      const bs = await loadBullshcript();
      const bundles = readBundlesFile(bundlesFile);
      const setsOf = new Map();
      for (const s of bundles.slices ?? []) {
        const hash = s.region_hash >>> 0;
        setsOf.set(hash, [...(setsOf.get(hash) ?? []), s.slice_set].sort((x, y) => x - y));
      }
      const hashOfName = (name) => (/^0x/i.test(name) ? Number(name) >>> 0 : bs.api.fnv1(name) >>> 0); // a public slice set whose name was not found is its region hash
      for (const [name, sets] of Object.entries(strike.regions)) {
        assert.deepEqual(setsOf.get(hashOfName(name)), sets, `${name} is the region of slice set(s) ${sets}`);
      }
      assert.ok(setsOf.get(hashOfName(strike.start[0]))?.includes(strike.startSlice), `the start region holds the ${SOURCE("start slice")}`);
      if (strike.startState) {
        // the start slice's state is named for the start phase: its state hash is the FNV-1 of the phase's name (a reading of ours, not a capture)
        const slice = (bundles.slices ?? []).find((s) => s.slice_set === strike.startSlice);
        assert.equal(slice?.state_hash >>> 0, bs.api.fnv1(strike.startState) >>> 0, `slice set ${strike.startSlice}'s state hash is the FNV-1 of ${strike.startState}`);
      }
      const synth = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, FOLDER), bundles);
      assert.deepEqual(synth.notes, [`synthesised a lifetime binder for bundle 0x${strike.binder.toString(16)}`], "only the world's group needs one");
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
      const reporter = clientReporter(session, bundles);
      for (let tick = 1; tick <= LIMIT_SECONDS * session.tickHz; tick++) {
        const out = session.handle({ now: tick, type: "tick" });
        take(out);
        reporter.observe(out);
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

      // every squad and object a phase file declares (a squad or object row of the phase bundle) is placed: its rows change in the replay
      const phaseGroup = typeof strike.phaseBundle === "number" ? strike.phaseBundle >>> 0 : bs.api.fnv1(strike.phaseBundle) >>> 0;
      const phaseRows = bundles.bundles.find((b) => b.bundle >>> 0 === phaseGroup).rows;
      const phaseChanged = new Set();
      for (const m of messages) {
        if (m.type !== "rows") continue;
        for (const c of m.changes) if (c.item.bundle >>> 0 === phaseGroup) phaseChanged.add(c.item.typeIndex);
      }
      let phaseDeclared = 0;
      strike.phases.forEach(([phase], i) => {
        const text = readFileSync(join(FOLDER, `es/${world}/${world}/${world}_mission${i + 1}.esp`), "utf8");
        const declared = [];
        for (const m of text.matchAll(/^(?:squad|object) (\w+)$/gm)) declared.push(m[1]);
        // an array is placed whole: every element changes
        for (const m of text.matchAll(/^static_array<(?:squad|object), (\d+)> (\w+)$/gm)) for (let n = 0; n < Number(m[1]); n++) declared.push(`${m[2]}[${n}]`);
        const left = neverPlacedIn(`${world}/${world}_mission${i + 1}.esp`, text);
        for (const name of declared.filter((n) => !left.includes(n))) {
          const row = phaseRows.find((r) => r.name === `${phase}.${name}`);
          assert.ok(row, `${phase}.${name} is a row of the phase bundle`);
          assert.ok(phaseChanged.has(row.typeIndex), `${phase}: ${name} is placed`);
          phaseDeclared += 1;
        }
      });
      console.log(`# ${world}: ${phaseDeclared} squads and objects declared by the phase files, all placed`);

      // every squad and object an encounter script declares (and every prefab instance) is placed: its rows change in the replay, so no
      // placement is vacuous
      const changed = new Set();
      for (const m of messages) {
        if (m.type !== "rows") continue;
        for (const c of m.changes) {
          const row = bundles.bundles.find((b) => b.bundle >>> 0 === c.item.bundle >>> 0)?.rows.find((r) => r.typeIndex === c.item.typeIndex);
          if (row) changed.add(`${c.item.bundle >>> 0}:${row.name}`);
        }
      }
      for (const name of Object.keys(strike.encounters)) {
        const group = strike.encounters[name] >>> 0;
        const text = readFileSync(join(FOLDER, `es/${world}/${world}/${name}.es`), "utf8");
        const head = text.slice(text.indexOf("@activity_bundle"), text.indexOf("def place_group"));
        const rows = [...changed].filter((k) => k.startsWith(`${group}:`)).map((k) => k.slice(String(group).length + 1));
        // an instance of a class of ours: every squad or object the class declares (every array element) changes as <instance>.<member>
        const instance = (kind, inst) => {
          const cls = readFileSync(join(FOLDER, `es/${world}/${world}_${kind}.esu`), "utf8");
          let members = 0;
          for (const l of cls.split(/\r?\n/)) {
            const m1 = /^(?:squad|object) (\w+)$/.exec(l);
            const m2 = /^static_array<(?:squad|object), (\d+)> (\w+)$/.exec(l);
            // a memberless spawner is only a place: another squad is given it, nobody places it
            if (m1?.[1] === "spawn_points") { members += 1; assert.ok(text.includes(`.spawn_at(${inst}.spawn_points)`), `${name}: ${inst} is used`); }
            else if (m1) { members += 1; assert.ok(rows.includes(`${inst}.${m1[1]}`), `${name}: ${inst}.${m1[1]} is placed`); }
            else if (m2) for (let i = 0; i < Number(m2[1]); i++) { members += 1; assert.ok(rows.includes(`${inst}.${m2[2]}[${i}]`), `${name}: ${inst}.${m2[2]}[${i}] is placed`); }
          }
          // a class of prefab instances only is checked through its instances' own classes
          assert.ok(members > 0 || new RegExp(`^static_array<${world}_`, "m").test(cls), `${name}: the class of ${inst} declares members`);
        };
        const left = neverPlacedIn(`${name}.es`, text);  // never placed by the original
        const whileBoss = (row) => strike.whileBoss?.test(row);  // waves that stop with the boss, whom the stand-in player kills at once
        for (const line of head.split(/\r?\n/)) {
          const one = /^(?:squad|object) (\S+)$/.exec(line);
          const many = /^static_array<(?:squad|object), (\d+)> (\S+)$/.exec(line);
          const prefab = new RegExp(`^${world}_(?!squadwait )(\\w+) (\\S+)$`).exec(line);
          const prefabs = new RegExp(`^static_array<${world}_(\\w+), (\\d+)> (\\S+)$`).exec(line);
          if (one && !left.includes(one[1])) assert.ok(rows.includes(one[1]), `${name}: ${one[1]} is placed`);
          // an array is placed whole: every element changes (a class instance is checked member by member)
          else if (one) continue;
          else if (many && whileBoss(many[2])) continue;
          else if (many) for (let i = 0; i < Number(many[1]); i++) assert.ok(rows.includes(`${many[2]}[${i}]`), `${name}: ${many[2]}[${i}] is placed`);
          else if (prefab) instance(prefab[1], prefab[2]);
          else if (prefabs) for (let i = 0; i < Number(prefabs[2]); i++) instance(prefabs[1], `${prefabs[3]}[${i}]`);
        }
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

// A wave row the export gives no member has nothing to kill: it is placed, and the wave does not wait for it.
it("quest waves place their empty rows but do not wait for them", () => {
  const cases = {
    "quest_oxygen/es/quest_oxygen/quest_oxygen_wave00.esu": [["primary_squads[0]", "anchor_squads[0]"], ["secondary_squads[0]", "secondary_squads[2]"]],
    "quest_oxygen/es/quest_oxygen/quest_oxygen_wave01.esu": [["secondary_squads[0]", "anchor_squads[0]"], ["primary_squads[0]", "primary_squads[4]"]],
    "quest_lithium/es/quest_lithium/quest_lithium_skirmish.esu": [["anchor_squads[0]", "anchor_squads_b[0]"], ["primary_squads[0]", "primary_squads_b[0]"]],
  };
  for (const [file, [empty, held]] of Object.entries(cases)) {
    const [head, dead] = readFileSync(join(SCRIPTS, file), "utf8").split("def dead():");
    for (const row of [...empty, ...held]) assert.ok(head.includes(`${row}.place()`), `${file}: ${row} placed`);
    for (const row of empty) assert.ok(!dead.includes(`(${row},`), `${file}: ${row} not waited for`);
    for (const row of held) assert.ok(dead.includes(`(${row},`), `${file}: ${row} waited for`);
  }
});
