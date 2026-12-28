// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The waypoint of an objective whose export holds no row <objective>._nav_point: world -> "<phase row>/<objective>" -> the
// nav point row (NavPoint, type 0x2C) it shows. CAPTURE: the player objective row of a live capture (Xbox 360, build 51539)
// carries that reference. ANALOGY is ours: the row's name matches the objective's, or the capture shows it for the same
// objective of a sibling world or for another objective of the phase it is a variant of. Where neither settles it (two points,
// a point the objective moves between, names that do not match) there is no entry: test/objective_markers.test.mjs lists them.

import { readFileSync, writeFileSync } from "node:fs";

export const CAPTURE = {
  act_venus_m05_vault: {
    "phase_archive_objective01/pf_po_kill_fallen": "ap_kill_fallen",
    "phase_vault_objective02/pf_defend_terminal": "pf_po_vault_terminal._nav_point",
    "phase_vault_objective02/pf_po_kill": "pf_po_vault_terminal._nav_point",
  },
  act_cosmo_m0_highway: {
    "cosmo_m0_phase03_hangar/obj_m0_m04b": "ap_obj_m0_m04b",
  },
  act_cosmo_m2_dome_c: {
    "cosmo_m2_phase03_dome_c/obj_m2_o4a": "ap_m2_o4a",
  },
  act_cosmo_m4_dome_c: {
    "cosmo_m4_phase02_dome_c/obj_m4_o3a": "ap_mission05b",
  },
  act_mars_m01_valley: {
    "phase_plains_base/sp_objective_kill": "np_base",
  },
  act_mars_m03_penthouse: {
    "phase_m03_penthouse_darkness/pf_objective_penthouse_generic": "ap_penthouse_major",
  },
  act_mars_m05_warbase: {
    "phase_6_gatehouse/pf_gen_obj_ambush": "ap_gatehouse_wall",
    "phase_7_5_warbase/pf_gen_obj_clear": "ap_clear_obj",
  },
  act_mars_m06_subway: {
    "phase_m06_subway/pf_objective_generic_clear": "ap_subway_conflux",
  },
  act_mars_m07_lowergarden: {
    "phase_valley/sp_objective_kill": "np_gate",
    "phase_uppergarden/sp_objective_kill": "np_pit",
  },
  act_moon_m1_launchtubes: {
    "phase_1_accelerator/pf_gen_obj_explore": "ap_obj_1",
    "phase_1_accelerator/pf_gen_obj_defend": "ap_obj_2",
    "phase_3_launchtubes/pf_gen_obj_find_guardian": "ap_find_guardian",
    "phase_door_launchtubes/pf_gen_obj_kill_all": "ap_kill_all",
  },
  act_moon_m3_lowercitadel: {
    "phase_strength_b/pf_obj_strength_defend": "ap_defend",
  },
  act_moon_m4_uppercitadel: {
    "phase_m4_uppercitadel/pf_objective_uppercitadel_clear": "ap_uppercitadel_sword",
    "phase_m4_uppercitadel/pf_objective_uppercitadel_relic": "ap_uppercitadel_sword",
  },
  act_moon_m6_reactor: {
    "phase_uppercitadel/sp_objective_kill": "np_hall",
    "phase_reactor/sp_objective_kill": "np_chamber",
    "phase_reactor_darkness/sp_objective_boss": "np_chamber",
    "phase_reactor_final/sp_objective_destroy": "np_destroy",
  },
  act_moon_m7_selection: {
    "moon_m7_phase_selection_boss/sp_objective_kill": "np_arena",
  },
  act_venus_m01_engineering: {
    "phase_entrance_goto/pf_enter_academy": "ap_entrance",
    "phase_entrance_vex_conflux/pf_kill_vex": "ap_kill_vex",
    "phase_entrance_resist_vex/pf_resist_vex": "ap_resist_vex",
  },
  act_venus_m02_southern_tides: {
    "phase01/pf_po_secure": "ap_secure_a01",
    "phase02/pf_po_defend": "pf_po_analyze._nav_point",
  },
  act_venus_m06_ketch: {
    "phase_thieves_den_hunt_kell/pf_goto_thieves_den": "ap_thieves_den",
    "phase_thieves_den_hunt_kell/pf_kill_kell": "ap_thieves_den",
    "phase_ketch_infiltrate/pf_goto_dock": "ap_dock",
    "phase_ketch_infiltrate/pf_infiltrate_ketch": "ap_ketch",
    "phase_ketch_goto_throne/pf_goto_throne": "ap_throne",
    "phase_ketch_kill_captain/pf_kill_captain": "ap_boss",
  },
  act_venus_m07_northern_tides: {
    "phase_northern_tides_ascend_steps/pf_ascend_steps": "ap_northern_tides",
    "phase_northern_tides_boss/pf_summon_gatekeeper": "ap_boss",
  },
  cosmo_portal_1: {
    "phase01/obj_s1_phase01_m2": "ap_refinery_central01",
    "phase02/po_repel_fallen01": "ap_alarm01",
    "phase04/obj_s1_phase04_m1": "ap_eliminate_fallen01",
    "phase05/obj_s1_phase05_m2": "ap_kill_guards01",
  },
  mars_portal_3: {
    "phase_boss/pf_objective_kill_a": "np_kill",
  },
  mission_deja: {
    "goto_selection_phase/goto_selection_objective": "selection_nav_point",
    "selection_entrance_phase/goto_selection_objective": "selection_nav_point",
    "strength_escape_a_phase/pick_up_key_objective": "first_door_nav_point",
  },
  mission_destroyer: {
    "contain_block_phase/get_key": "get_key_point",
    "contain_block_phase/place_key": "place_key_point",
  },
  mission_elevator: {
    "gantry_ball_phase/gantry_objective": "circuit_box_nav_point",
  },
  mission_marathon_warlock: {
    "attune_arc_02_phase/pf_obj_attune_arc": "_nav_point",
    "unleash_arc_03_phase/pf_obj_unleash_arc": "_nav_point",
  },
  mission_microwave: {
    "airfield_phase/track_shade_objective": "track_shade_objective_nav_point",
    "base_entrance_phase/kill_taken_objective": "track_shade_objective_nav_point",
  },
  mission_omen: {
    "goto_hold_phase/_pf_obj_weaken_cabal": "_ap_weaken_cabal",
    "goto_hold_phase/_pf_obj_enter_ship": "_ap_front_ship_doors",
    "use_hold_computer_phase/_pf_obj_use_computer": "_ap_computer",
    "goto_wall_phase/_pf_obj_goto_wall": "_ap_wall",
    "activate_rupture_phase/pf_obj_scout_wall": "ap_rocksteady_fight",
    "activate_rupture_phase/pf_obj_scout_rupture": "ap_approach_gate",
    "activate_rupture_phase/pf_obj_scan_first_statue": "ap_statue",
    "contain_rupture_phase/pf_obj_approach_rupture": "ap_approach_gate",
    "contain_rupture_phase/pf_obj_contain_rupture": "ap_gate",
    "contain_rupture_phase/pf_obj_enter_rupture": "ap_gate",
  },
  mission_pact: {
    "phase_command_boss/kill_generic_objective": "ap_obj_m7_o4",
  },
  mission_paradox: {
    "goto_baby_ruins_phase/open_vault_objective": "gate_nav_point",
    "pit_scan_phase/scan_remains_objective": "destination_point",
  },
  mission_pursuit: {
    "phase_thieves_den_boss/kill_pit_generic_objective": "pit_nav_point",
  },
  mission_souvenir: {
    "abyss_phase/goto_lens_objective": "exit_nav_point",
    "lens_funeral_phase/coffin_ghost_link_objective": "coffin_nav_point",
  },
  mission_toaster: {
    "defend_deck_phase/defend_ghost": "defend_navpoint",
  },
  mission_topknot: {
    "phase_topknot_assault_wall/assault_gateway": "wall_point",
    "phase_topknot_assault_tower/kill_ai": "door_point",
    "phase_topknot_henchmen_tower/pursue_oryx_tower": "henchmen_point",
  },
  mission_touchdown: {
    "phase_touchdown_disable_core/goto_core": "breech_node_navpoint",
  },
  mission_traitor: {
    "phase_lower_tower_elevator/pf_eliminate_vanguard": "ap_kill_fallen",
  },
  mission_turing: {
    "clear_taken_mind_a_phase/clear_taken": "mind_a_nav_point",
  },
  quest_apollo: {
    "transit_phase/track_taken_objective": "catacombs_nav_point",
    "uppergarden_phase/kill_taken_objective": "boss_nav_point",
  },
  quest_bonzo_dlc01: {
    "kill_bonzo_phase01/po_approach": "ap_targ",
  },
  quest_hydrogen: {
    "hydrogen_gatehouse_main_phase/hydrogen_main_gatehouse_objective": "ap",
  },
  quest_infidel: {
    "phase_highway/kill_captain_generic_objective": "cliff_nav_point",
  },
  quest_lithium: {
    "lithium_mesa_main_phase/lithium_main_mesa_objective": "ap",
  },
  quest_nitrogen: {
    "nitrogen_lower_garden_main_phase/nitrogen_main_lower_garden_objective": "ap",
  },
  quest_oxygen: {
    "oxygen_gatehouse_main_phase/oxygen_main_gatehouse_objective": "ap",
  },
  quest_paper: {
    "goto_lobby_phase/pf_obj_goto_lobby": "ap_lobby",
    "goto_subway_phase/pf_obj_goto_subway": "ap_disciples",
    "subway_action_phase/pf_obj_find_vekron": "ap_subway",
    "subway_boss_phase/pf_obj_kill_vekron": "ap_vekron",
  },
  quest_peekaboo: {
    "interior_phase/kill_taken_objective": "tunnel_nav_point",
  },
  quest_radium: {
    "phase_radium_boss/sp_objective_kill": "ap",
  },
  strike_overlord: {
    "overlord_hold_tank_phase/pf_destroy_tank": "_nav_point",
    "overlord_crux_boss_phase/pf_disable_turrets": "_nav_point",
  },
  strike_pandora: {
    "pandora_cell_intro_phase/pf_generic_cell_intro": "_nav_point",
    "pandora_cell_boss_phase/pf_generic_pandora_boss": "_nav_point",
  },
  strike_reliquary: {
    "warsat_hiveshore_phase/generic_objective_hive_shore": "ap_hiveshore_warsat",
  },
  strike_tracker: {
    "boss_tracker_phase/pf_obj_enter_tracker": "ap_boss",
    "boss_tracker_phase/pf_obj_disrupt_power": "ap_pickup",
  },
  strike_vampire: {
    "phase_launchtubes_main/kill_bowl_generic_objective": "ap_intro",
  },
  venus_portal_1: {
    "engineering_trans_phase/obj_generic_engineering": "ap_dig_site",
  },
};

export const ANALOGY = {
  quest_catalyst: {
    "complex_phase/find_shade_objective": "lift_nav_point",
  },
  quest_sightline: {
    "rocketyard_phase/rocketyard_kill_boss_objective": "fallback_nav_point",
    "command_entrance_phase/hunt_taken_objective": "end_nav_point",
  },
  act_venus_m07_northern_tides: {
    "phase_northern_tides_boss/pf_kill_gatekeeper": "ap_boss",
  },
  mission_beagle: {
    "phase_siva_reveal/obj_sensor_grid": "nav_grid",
  },
  mission_destroyer: {
    "kraken_block_phase/kill_kraken": "kraken_point",
  },
  mission_fireworks: {
    "phase_approach/pobj_approach": "nav_approach",
    "phase_defend/pobj_locate": "nav_locate",
    "phase_finale/pobj_gjallarhorn": "nav_gjallarhorn",
  },
  mission_hound: {
    "phase_bluff_plaguelands/bluff_wait_until_guns_generic_objective": "bluff_guns_nav_point",
  },
  mission_marathon_titan: {
    "phase_solarforge_goto/pf_obj_goto_forge": "ap_forge",
  },
  mission_mutt: {
    "mission_mutt_tanker_goto_phase/mutt_tanker_goto_generic_objective": "mutt_tanker_goto_nav_point",
    "mission_mutt_fortress_goto_phase/mutt_fortress_goto_generic_objective": "mutt_fortress_goto_nav_point",
    "mission_mutt_tomb_find_elevator_phase/mutt_tomb_goto_generic_objective": "mutt_tomb_goto_nav_point",
    "mission_mutt_tomb_enter_chamber_phase/mutt_tomb_find_button_objective": "mutt_tomb_find_button_nav_point",
    "mission_mutt_tomb_boss_phase/mutt_tomb_pick_up_axe_objective": "mutt_tomb_pick_up_axe_nav_point",
    "mission_mutt_tomb_boss_phase/mutt_tomb_boss_generic_objective": "mutt_tomb_boss_nav_point",
    "mission_mutt_tomb_escape_phase/mutt_tomb_escape_objective": "tomb_escape_nav_point",
  },
  mission_pact: {
    "phase_hive_shore/obj_m7_o1b": "ap_m7_o1b",
    "phase_refinery/obj_m7_o2b": "ap_m7_o2",
  },
  mission_pitbull: {
    "pitbull_penthouse_goto_phase/pitbull_penthouse_goto_objective": "pitbull_penthouse_goto_nav_point",
  },
  mission_pug: {
    "phase_intro_to_gondola/obj_goto_gondola": "nav_gondola",
    "phase_mountain_top/obj_sepiks_kill": "nav_sepiks",
  },
  mission_pursuit: {
    "phase_dock_main/damage_skolas_generic_objective": "skolas_nav_point",
    "phase_dock_main/kill_summit_generic_objective": "summit_nav_point",
    "phase_thieves_den_boss/kill_mesa_generic_objective": "mesa_nav_point",
  },
  mission_research: {
    "phase_prep/pobj_console": "nav_console",
    "phase_prep/pobj_library": "nav_library",
    "phase_prep/pobj_workshop": "nav_workshop",
    "phase_prep/pobj_activate_turrets": "nav_activate_turrets",
    "phase_fight/pobj_defuse_bomb1": "nav_bomb1",
    "phase_fight2/pobj_defuse_bomb2": "nav_bomb2",
  },
  mission_toaster: {
    "assassinate_hold_phase/kill_ai": "kill_ai_point",
  },
  mission_topknot: {
    "phase_topknot_henchmen_tower/kill_henchmen": "henchmen_point",
  },
  mission_touchdown: {
    "phase_touchdown_secure_breech/eliminate_cabal": "eliminate_cabal_navpoint",
  },
  mission_word: {
    "phase_fortress_discovery/po_goto_fortress": "ap_goto_fortress",
  },
  quest_rock: {
    "phase_engineering_goto/pf_obj_travel_to_st": "ap_travel",
  },
  strike_dolphin_dlc03: {
    "phase06/obj_r1_s2_strike2_phase05_m2": "ap_kill_boss01",
  },
  strike_kingpin: {
    "scan_wormway_phase/pf_beacon_interact": "ap_plant_beacon",
  },
  strike_lobster: {
    "engineering_trans_phase/obj_generic_engineering": "ap_dig_site",
    "dig_site_phase/pad_objective": "ap_pad",
  },
  strike_oath: {
    "phase_gotobunker/pobj_gotobunker": "nav_bunker",
    "phase_midboss/pobj_midboss_fallen": "nav_midboss",
    "phase_gotosilo/pobj_gotosilo_fallen": "nav_silo",
    "phase_gotoboss/pobj_gotoboss": "nav_bossroom",
  },
  strike_oyster: {
    "phase_launchtubes_main/kill_bowl_generic_objective": "ap_intro",
  },
  strike_reliquary: {
    "access_minda_phase/generic_objective_contain1": "ap_contain_first",
  },
  strike_starfish: {
    "phase01/obj_s1_phase01_m2": "ap_refinery_central01",
    "phase02/po_repel_fallen01": "ap_alarm01",
    "phase04/obj_s1_phase04_m1": "ap_eliminate_fallen01",
    "phase05/obj_s1_phase05_m2": "ap_kill_guards01",
  },
  strike_tracker: {
    "boss_tracker_phase/pf_obj_kill_boss": "ap_boss",
  },
  strike_turtle_dlc03: {
    "phase04/pf_go_ogre": "ap_go_ogre",
  },
};

const NOTE = { capture: "  # waypoint: the live capture's", analogy: "  # waypoint: by analogy (ours)" };

// Appended to the generated README of a world with waypoints: its list of rows left out names nav and action points.
export function readmeNote(world) {
  if (!CAPTURE[world] && !ANALOGY[world]) return "";
  return `\n## Waypoints\n\nWhere an objective has no navigation point row of its own, the phase scripts set its waypoint from another point row of\nthe phase, as listed in \`tools/script-host/tools/strike-gen/markers.mjs\` (the live capture's, or ours by analogy). Those\nrows are written, whatever the text above says of nav and action points.\n`;
}

// Adds the call to a phase script's text that sets the waypoint once the objective is active (clearMarkers clears it). rows: the row names of the phase's bundle. An entry that does not fit the text throws.
export function mark(world, phase, text, rows) {
  for (const [how, table] of [["capture", CAPTURE], ["analogy", ANALOGY]]) {
    for (const [key, point] of Object.entries(table[world] ?? {})) {
      const [at, name] = key.split("/");
      if (at !== phase) continue;
      const bad = (why) => new Error(`${world} ${key}: ${why}`);
      const decl = new RegExp(`^(\\S+) ${name}$`, "m").exec(text);
      if (!decl) throw bad("the phase script declares no such objective");
      const bare = decl[1] === "player_objective";
      const target = bare ? name : `${name}._player_objective`;
      // another objective's own point is reached through its instance; any other row of the phase is declared here
      if (!point.includes("._nav_point")) {
        if (!rows.has(`${phase}.${point}`) && !rows.has(point)) throw bad(`no row ${point}`);
        if (!new RegExp(`^nav_point ${point}$`, "m").test(text)) text = text.replace(decl[0], `${decl[0]}\nnav_point ${point}`);
      }
      const calls = new RegExp(`^([ \\t]*)(?:${bare ? `${name}\\.set_active\\(|show\\(${name}\\)` : `${name}\\.announce\\(`}).*\\n`, "gm");
      let found = false;
      text = text.replace(calls, (m, ind) => {
        found = true;
        return `${m}${ind}${target}.nav_point_activate(${point})${NOTE[how]}\n`;
      });
      if (!found) throw bad("the phase script never announces it");
    }
  }
  return text;
}

// Clears each waypoint right before every place the world's phase scripts end its objective: the marking phase, another
// phase through get_outer().<phase>.<name>, and, for a row with no phase prefix, a phase that declares the same name.
// phases: [{ phase, file }], all written. An entry nothing ends throws.
export function clearMarkers(world, phases, rows) {
  const texts = phases.map((p) => ({ ...p, text: readFileSync(p.file, "utf8").replace(/\r/g, "") }));
  for (const [how, table] of [["capture", CAPTURE], ["analogy", ANALOGY]]) {
    for (const key of Object.keys(table[world] ?? {})) {
      const [at, name] = key.split("/");
      const own = texts.find((p) => p.phase === at);
      if (!own) continue;
      const bare = new RegExp(`^player_objective ${name}$`, "m").test(own.text);
      const shared = !rows.has(`${at}.${name}`) && !rows.has(`${at}.${name}._player_objective`);
      let found = false;
      for (const p of texts) {
        const refs = [];
        if (p === own || (shared && new RegExp(`^\\S+ ${name}$`, "m").test(p.text))) refs.push(name);
        if (p !== own) refs.push(`get_outer().${at}.${name}`);
        for (const ref of refs) {
          const lit = ref.replace(/[().]/g, "\\$&");
          const calls = new RegExp(`^([ \\t]*)(?:${bare ? `${lit}\\.set_complete\\(|done\\(${lit}\\)` : `${lit}\\.finish\\(`})`, "gm");
          p.text = p.text.replace(calls, (m, ind, offset, all) => {
            found = true;
            const line = `${ind}${ref}${bare ? "" : "._player_objective"}.nav_point_clear()`;
            // two entries of one shared row clear it once
            return all.slice(0, offset).trimEnd().split("\n").at(-1).startsWith(line) ? m : `${line}${NOTE[how]}\n${m}`;
          });
        }
      }
      if (!found) throw new Error(`${world} ${key}: no phase script ends it, so nothing clears its waypoint`);
    }
  }
  for (const p of texts) writeFileSync(p.file, p.text);
}
