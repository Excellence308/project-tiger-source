// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Rows a recording of the original orders to a position other than 0 (world, bundle group id, row names; nothing else is taken from it).
// SITES are the ones recorded.mjs writes into the scripts: world, phase, bundle, rows and, where the recorded moment is a step
// of our script, the line of that phase's main() the order follows. Without one the rows are ordered first in the phase (0: as a
// patrol world, or the activity, starts). Which phase or step that is, is ours; a row is never ordered in a phase before the one
// its recorded order falls into. VALUES holds the recorded position where it is not 1. LEFT_OUT is why a row is not ordered.
//
// RECORDED is a hand-made list from the recordings, not generated from them: a row missing from it is not checked. Known to be
// missing are recorded rows whose names the world's content export does not have: venus_raid_1's o_raid_bridge_door, its timed
// blocks and vog_hard_mode_push*, and quest_peekaboo's command_lookout_phase.lure_object, shade_spawner_object and
// taken_fx_object. test/recorded_orders.test.mjs walks the list.

export const SITES = [
  ["act_cosmo_m0_highway", 3, 0xfc0e45a3, "o_breach_control o_breach_gating_lights", "obj_investigate_wall.finish()"],
  ["act_cosmo_m6_rasputin", 3, 0x60aa1f18, "o_core_lights", "sp_objective_kill.finish()"],
  ["act_mars_m01_valley", 6, 0x866b68df, "o_m01_monitor_cage", "sp_objective_monitor.finish()"],
  ["act_mars_m03_penthouse", 1, 0x75179c09, "o_door"],
  ["act_mars_m05_warbase", 8, 0x33ccb0f0, "phase_8_warbase.o_minoeye_cage"],
  ["act_mars_m05_warbase", 1, 0x75179c09, "o_door"],
  ["act_mars_m05_warbase", 8, 0xf305afe6, "specops_warbase_key.o_minotaur_eye"],
  ["act_mars_m06_subway", 1, 0x75179c09, "o_door"],
  ["act_moon_m1_launchtubes", 3, 0xc4e501ec, "o_m01_guardian_cage", "pf_obj_moonbase_m1_terminal.finish()"],
  ["act_moon_m3_lowercitadel", 1, 0x43f9e8c3, "o_gate_blocker o_gate_exit o_gate_intro"],
  ["act_moon_m6_reactor", 1, 0x26f3186d, "o_gate_rush"],
  ["act_moon_m6_reactor", 4, 0x879f48fa, "o_capacitor_a"],
  ["act_venus_m02_southern_tides", 4, 0x6d4a34f4, "phase02.o_m02_terminal_cage", "pf_po_defend.finish()"],
  ["act_venus_m02_southern_tides", 1, 0x22859cf8, "o_m1_sensor_cage_a"],
  ["act_venus_m05_vault", 2, 0xfca39099, "light_seq_event1", "pf_po_open_door.announce()"],
  ["act_venus_m06_ketch", 2, 0x21d6e12f, "phase_ketch_infiltrate.o_door"],
  ["act_venus_m06_ketch", 4, 0x21d6e12f, "phase_ketch_kill_captain.o_door"],
  ["ambient_cosmo", 0, 0x4e11ec55, "o_breach_control o_breach_gating_lights"],
  ["ambient_cosmo", 0, 0x6071a5f0, "device_hive_shore_door"],
  ["ambient_cosmo", 0, 0x706f79f3, "o_door01"],
  ["ambient_hiveship", 0, 0x02a9932b, "breech_door_device wall_door_device"],
  ["ambient_hiveship", 0, 0x3fb99687, "bow_door_device"],
  ["ambient_hiveship", 0, 0x4e8d6ed0, "cabal_screen_a cabal_screen_b hive_console_a hive_console_b lz_device"],
  ["ambient_hiveship", 0, 0x6c4aec54, "stern_door_device"],
  ["ambient_hiveship", 0, 0xc0b675d3, "gateway.gateway_device"],
  ["ambient_hiveship", 0, 0xf5e6b957, "hull_door_device"],
  ["ambient_mars", 0, 0x75179c09, "o_door"],
  ["ambient_moon", 0, 0x43f9e8c3, "o_gate_blocker o_gate_exit o_gate_intro"],
  ["arena_champion", 3, 0x31c6d538, "phase_prison_treasure_room.lighting_controller phase_prison_treasure_room.o_chest_controller"],
  ["cosmo_portal_2", 5, 0x74d68dd5, "o_device_control_invisible", "obj_r1_s2_strike2_phase04_m2.announce()"],
  ["mars_portal_1", 1, 0xaa6b799a, "o_dummy_dn_ele_door_nw o_dummy_dn_ele_door_se o_dummy_door_atrium_to_dt_portal o_dummy_up_ele_door_sw"],
  ["mars_portal_1", 2, 0xaa6b799a, "o_dummy_door1 o_dummy_door2"],
  ["mars_portal_1_com01", 1, 0x1fc59631, "o_dummy_dn_ele_door_nw o_dummy_dn_ele_door_se o_dummy_door_atrium_to_dt_portal o_dummy_up_ele_door_sw"],
  ["mars_portal_1_com01", 2, 0x1fc59631, "o_dummy_door1 o_dummy_door2"],
  ["mars_portal_3_com01", 0, 0x0423ef61, "lower_garden_door"],
  ["mars_portal_3_com01", 1, 0x0a9e846d, "d_original_door d_taken_door o_lowergarden_door", "pf_objective_lower_taken_kill.announce()"],
  ["mars_portal_3_com01", 1, 0xf61961aa, "d_door_hypogeum d_door_lowergarden", "pf_objective_lower_taken_boss.announce()"],
  ["mission_deja", 7, 0xff0bf112, "secret_door_device"],
  ["mission_deja", 1, 0x78a23570, "o_door_dummy"],
  ["mission_destroyer", 1, 0x4e8d6ed0, "cabal_screen_a cabal_screen_b hive_console_a hive_console_b"],
  ["mission_elevator", 3, 0x5bf0aa06, "climb_ball_phase.o_gantry_arm"],
  ["mission_souvenir", 2, 0xb6cb0732, "bridge_device", "lens_summon_bridge_objective.finish()"],
  ["mission_souvenir", 3, 0xb6cb0732, "door_device"],
  ["mission_souvenir", 4, 0x04c4619a, "battleship_device"],
  ["mission_toaster", 1, 0x4e8d6ed0, "cabal_screen_a cabal_screen_b hive_console_a hive_console_b"],
  ["mission_topknot", 1, 0x4e8d6ed0, "cabal_screen_a cabal_screen_b hive_console_a hive_console_b"],
  ["mission_topknot", 2, 0x9e35e180, "shard_terminal_a", "enter_gateway.announce()"],
  ["quest_helium", 1, 0x683d842a, "helium_ball_main_phase.o_gantry_arm"],
  ["quest_infidel", 2, 0x4e11ec55, "o_breach_control o_breach_gating_lights"],
  ["quest_nitrogen", 0, 0x12face9e, "o_door_lowergarden"],
  ["quest_radium", 3, 0xc2348fd9, "o_core_lights"],
  ["quest_safari", 2, 0x726e51de, "vex_infinity_portal_gate"],
  ["strike_kingpin", 1, 0x43f9e8c3, "o_gate_blocker o_gate_exit o_gate_intro"],
  ["strike_overlord", 6, 0xfe74a4d7, "o_generator", "pf_disable_turrets.finish()"],
  ["venus_portal_2_redux", 7, 0x430a25d3, "d_zerog", "pf_kill_taken_boss.announce()"],
];

// the recorded position, where it is not 1
export const VALUES = {
  "act_mars_m05_warbase:specops_warbase_key.o_minotaur_eye": 0.9,
  "quest_radium:o_core_lights": 0.5,
  // Dust Palace's first two shutters (#1939): held at 0 until the first console's fight is done, which open_door1() does by hand
  "mars_portal_1:o_dummy_door1": 0,
  "mars_portal_1:o_dummy_door2": 0,
  "mars_portal_1_com01:o_dummy_door1": 0,
  "mars_portal_1_com01:o_dummy_door2": 0,
};

// The recorded rows a recording has at position 0 before their order, read from the raw captures (the command list leaves
// out rows made at 0). Only these may be made ahead of a step that opens them; the others are first seen already open.
export const AT_ZERO = {
  "act_cosmo_m0_5_hangar": {
    "0xd7f68da0": "obj_placement_m0_5_o1._object obj_placement_m0_5_o2._object",
  },
  "act_cosmo_m0_highway": {
    "0xfc0e45a3": "o_breach_control o_breach_gating_lights o_fallen_tripwire_1 o_fallen_tripwire_2 o_fallen_tripwire_3 o_fallen_tripwire_4 o_fallen_tripwire_5 o_fallen_tripwire_6 o_fallen_tripwire_7 o_floor_grate_2a o_floor_grate_2b",
  },
  "act_cosmo_m1_dome_a": {
    "0x358ebae1": "pf_event_countdown_dropship_only[0].o_event_countdown_beacon pf_event_countdown_dropship_only[0].o_event_countdown_object_spawner pf_event_countdown_dropship_only[0].o_warsat_cover[0] pf_event_countdown_dropship_only[0].o_warsat_cover[1] pf_event_countdown_dropship_only[0].o_warsat_cover[2] pf_event_countdown_dropship_only[0].o_warsat_cover[3] pf_event_countdown_dropship_only[0].o_warsat_cover[4]",
    "0x41d61614": "o_door01 obj_placement_m1_o1b._object",
  },
  "act_cosmo_m2_dome_c": {
    "0x85639451": "o_basement_door01 obj_placement_m2_o3a._object obj_placement_m2_o4b._object",
    "0x96268dc5": "o_m02_antenna1_cage o_m02_antenna2_cage obj_m2_o2b_placement._objects[0] obj_m2_o2b_placement._objects[1]",
    "0xa2f66e1a": "o_sparrow_pod_cage obj_placement_m2_o1._object",
  },
  "act_cosmo_m4_dome_c": {
    "0x85639457": "o_hei_satellite_event_a01 o_hei_satellite_event_a02 o_terminal_invis_device obj_placement_m4_o2._object",
    "0xee6dd1f3": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object",
  },
  "act_cosmo_m6_rasputin": {
    "0x60aa1f18": "o_core_lights o_ogre_right o_rasputin_controls o_spawn2 o_spawn3 o_spawn4 o_spawn_boss o_wizard_spawn sp_placement_console._object vestige.pf_vestige[12].o_vestige vestige.pf_vestige[17].o_vestige vestige.pf_vestige[23].o_vestige vestige.pf_vestige[5].o_vestige vestige.pf_vestige[7].o_vestige vestige.pf_vestige[9].o_vestige",
    "0x698062d6": "o_door_core",
    "0xbc9a36c7": "o_door",
  },
  "act_mars_m01_valley": {
    "0x20e6676d": "o_checkpoint_ghost_cage sp_placement_console._object",
    "0x420903e4": "o_door o_garage_holo_control o_lights o_sparrow_terminal_cage sp_placement_control._object sp_placement_vent._object",
    "0x866b68df": "o_m01_monitor_cage scp_placement_monitor._object scp_specops_overload.o_valley_cable",
  },
  "act_mars_m03_penthouse": {
    "0x4b13d95c": "pf_placement_m03_button._object",
    "0xc473ae50": "o_courtyard_door_dummy",
    "0xd3b45b3e": "phase_m03_penthouse_close.o_ghost_bottom_cage phase_m03_penthouse_close.o_ghost_top_cage phase_m03_penthouse_close.o_penthouse_ai_dummy phase_m03_penthouse_close.pf_placement_penthouse_interact._object",
  },
  "act_mars_m05_warbase": {
    "0x33ccb0f0": "phase_6_gatehouse.pf_placement_button_door._object phase_8_warbase.o_minoeye_cage phase_8_warbase.pf_placement_button_b._object phase_8_warbase.pf_placement_button_c._object",
    "0x77e0c26a": "pf_placement_button._object",
    "0x8cd866f0": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
    "0xa56f41a7": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
    "0xdb9e22b4": "ambush_door mc_door_left mc_door_right o_device_invis_ambush",
    "0xf305afe6": "specops_warbase_key.o_cable specops_warbase_key.o_laser specops_warbase_key.o_minotaur_eye",
  },
  "act_mars_m06_subway": {
    "0x0c4fdbf5": "phase_m06_subway_close.pf_placement_subway_interact._object",
    "0x2ab11093": "mini_taken_invasion_core.taken_area_fx_object",
    "0x61f2c2cd": "pf_placement_m06_interact._object",
  },
  "act_mars_m07_lowergarden": {
    "0x369a44dd": "o_block o_device_control_east o_device_control_west o_east_ghost_cage o_west_ghost_cage sp_placement_glyphs._objects[0] sp_placement_glyphs._objects[1] sp_placement_kiosk._object sp_specops_door.o_door sp_specops_door.o_scaffolding sp_specops_heart.o_collar_illum sp_specops_heart.o_dumpling_control sp_specops_heart.o_dumpling_control_notrans sp_specops_heart.o_heart sp_specops_heart.o_spectacle sp_specops_heart.o_statue_a sp_specops_heart.o_statue_b sp_specops_heart.o_statue_c",
    "0x866b68df": "scp_specops_gate.o_sunken_warpgate",
    "0x975aff36": "o_door_lowergarden",
    "0xf937a69b": "phase_lowergarden_cinematic.sp_specops_heart.o_dumpling_control_notrans",
  },
  "act_moon_m1_launchtubes": {
    "0x2495f541": "o_device_invis_a o_device_invis_b pf_placement_button_a._object pf_placement_button_b._object",
    "0x43f9e8c0": "o_gate_intro",
    "0x7029bd3d": "phase_1_accelerator.pf_placement_button_a._object phase_3_launchtubes.pf_placement_button_false._object",
    "0xc4e501ec": "o_m01_guardian_cage pf_placement_m1_terminal._object",
  },
  "act_moon_m3_lowercitadel": {
    "0x7da1d578": "o_m3_console_cage o_m3_console_scan o_m3_doors o_m3_spec_ops",
    "0x952f313e": "phase_strength_b.pf_obj_strength_interact_place._object",
  },
  "act_moon_m5_strength": {
    "0x43f9e8c3": "o_gate_intro",
    "0x916e81ae": "phase_cinematic.o_door_device phase_strength_complete.pf_placement_button_a._object",
    "0xbb01bfea": "obj_m5_multi_placement._objects[0] obj_m5_multi_placement._objects[1]",
    "0xd53aaa20": "o_gate_intro o_gate_rush o_gate_selection o_gate_swords specops_moon_anomaly.o_darkness specops_moon_anomaly.o_traveler_shard specops_moon_anomaly.o_wizard_aura",
  },
  "act_moon_m6_reactor": {
    "0x502ef694": "o_door",
    "0x879f48fa": "o_capacitor_a o_capacitor_b o_door sp_placement_button._object sp_specops_reactor.o_reactor_core sp_specops_reactor.o_reactor_machine",
    "0xfea07b4b": "o_door",
  },
  "act_moon_m7_selection": {
    "0x1bf75a33": "hive_crota_thrall_spawn_1.o_fx hive_crota_thrall_spawn_2.o_fx hive_crota_thrall_spawn_3.o_fx o_dumpling_control pf_vestige[13].o_vestige",
    "0x25211add": "pf_event_countdown_dropship[2].o_event_countdown_object_spawner pf_event_countdown_dropship[2].o_warsat_cover[0] pf_event_countdown_dropship[2].o_warsat_cover[1] pf_event_countdown_dropship[2].o_warsat_cover[2] pf_event_countdown_dropship[2].o_warsat_cover[3] pf_event_countdown_dropship[2].o_warsat_cover[4]",
    "0x52f0f353": "o_gate_exit",
    "0x995fbd7f": "o_crota_chant",
  },
  "act_venus_m01_engineering": {
    "0x22859cf8": "o_m1_sensor_cage_a o_m1_sensor_cage_b pf_sensor01._object pf_sensor02._object",
    "0x416e3453": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
  },
  "act_venus_m02_southern_tides": {
    "0x22859cf8": "o_m1_sensor_cage_a",
    "0x6d4a34f4": "phase02.o_m02_terminal_cage phase02.pf_ia_analyze._object",
  },
  "act_venus_m05_vault": {
    "0x3b2db6dc": "mini_taken_invasion_core.taken_area_fx_object",
    "0xfca39099": "light_seq_event1 phase_archive_objective01.o_vault_door phase_archive_objective01.pf_ia_open_door._object phase_goto_vault.pf_ia_vault_core._object phase_vault_objective02.pf_ia_vault_repair1._object phase_vault_objective02.pf_ia_vault_repair2._object phase_vault_objective02.pf_ia_vault_terminal._object",
  },
  "act_venus_m06_ketch": {
    "0x21d6e12f": "phase_ketch_infiltrate.o_door phase_ketch_kill_captain.o_door",
  },
  "act_venus_m07_northern_tides": {
    "0xd6817c89": "phase_northern_tides_boss.pf_boss_pillar.o_altar",
    "0xe2e79d8e": "vex_mega_warpgate.warpgate_large_animated",
    "0xe7880c24": "pf_vex_node01._object",
  },
  "ambient_cosmo": {
    "0x4e11ec55": "o_breach_control o_breach_gating_lights",
    "0xc5394763": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
    "0xd2c22dcf": "pf_event_countdown_2factions[0].o_event_countdown_beacon pf_event_countdown_2factions[0].o_event_countdown_object_spawner pf_event_countdown_2factions[0].o_warsat_cover[0] pf_event_countdown_2factions[0].o_warsat_cover[1] pf_event_countdown_2factions[0].o_warsat_cover[2] pf_event_countdown_2factions[0].o_warsat_cover[3] pf_event_countdown_2factions[0].o_warsat_cover[4]",
    "0xdc9b54a6": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
    "0xed3c5b0a": "pf_event_dropship_multipoint_fallen[2].o_ketch_intro pf_event_dropship_multipoint_fallen[2].pf_point[0].o_dropship_cov[0] pf_event_dropship_multipoint_fallen[2].pf_point[0].o_dropship_cov[1] pf_event_dropship_multipoint_fallen[2].pf_point[0].o_dropship_cov[2] pf_event_dropship_multipoint_fallen[2].pf_point[0].o_dropship_cov[3] pf_event_dropship_multipoint_fallen[2].pf_point[0].o_dropship_cov[4] pf_event_dropship_multipoint_fallen[2].pf_point[0].o_dropship_cov[5] pf_event_dropship_multipoint_fallen[2].pf_point[0].o_dropship_cov[6] pf_event_dropship_multipoint_fallen[2].pf_point[0].o_event_dropship_beacon_pt pf_event_dropship_multipoint_fallen[2].pf_point[0].o_event_fiction_device_temp pf_event_dropship_multipoint_fallen[2].pf_point[1].o_dropship_cov[0] pf_event_dropship_multipoint_fallen[2].pf_point[1].o_dropship_cov[1] pf_event_dropship_multipoint_fallen[2].pf_point[1].o_dropship_cov[2] pf_event_dropship_multipoint_fallen[2].pf_point[1].o_dropship_cov[3] pf_event_dropship_multipoint_fallen[2].pf_point[1].o_dropship_cov[4] pf_event_dropship_multipoint_fallen[2].pf_point[1].o_dropship_cov[5] pf_event_dropship_multipoint_fallen[2].pf_point[1].o_dropship_cov[6] pf_event_dropship_multipoint_fallen[2].pf_point[1].o_event_dropship_beacon_pt pf_event_dropship_multipoint_fallen[2].pf_point[1].o_event_fiction_device_temp",
    "0xee6dd1f3": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object",
  },
  "ambient_hiveship": {
    "0x3fb99687": "bow_door_device",
    "0x40d0d5a7": "ba_mid_a._taken_fx",
    "0x4c9bb7a3": "core_blight_enc[0]._taken_fx core_blight_enc[2]._taken_fx",
    "0x4e8d6ed0": "ba_intro_a._taken_fx cabal_screen_a cabal_screen_b hive_console_a hive_console_b",
    "0xc0b675d3": "gateway.gateway_device ring_of_blood_core.chest_device ring_of_blood_core.chest_fx_device ring_of_blood_core.fence_border_device ring_of_blood_core.rob_forcefield.o_barrier statue_a.statue_device",
    "0xf5e6b957": "hull_door_device",
  },
  "ambient_mars": {
    "0x2ab11093": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object taken_invasion_party[4].taken_area_fx_object taken_invasion_party[5].taken_area_fx_object",
    "0x8cd866f0": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object taken_invasion_party[4].taken_area_fx_object",
    "0x9f5429a5": "pf_event_countdown_dropship[0].o_event_countdown_beacon pf_event_countdown_dropship[0].o_event_countdown_object_spawner pf_event_countdown_dropship[0].o_warsat_cover[0] pf_event_countdown_dropship[0].o_warsat_cover[1] pf_event_countdown_dropship[0].o_warsat_cover[2] pf_event_countdown_dropship[0].o_warsat_cover[3] pf_event_countdown_dropship[0].o_warsat_cover[4]",
    "0xa56f41a7": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
  },
  "ambient_moon": {
    "0x25211add": "pf_event_countdown_dropship[2].o_event_countdown_beacon pf_event_countdown_dropship[2].o_event_countdown_object_spawner pf_event_countdown_dropship[2].o_warsat_cover[0] pf_event_countdown_dropship[2].o_warsat_cover[1] pf_event_countdown_dropship[2].o_warsat_cover[2] pf_event_countdown_dropship[2].o_warsat_cover[3] pf_event_countdown_dropship[2].o_warsat_cover[4]",
  },
  "ambient_venus": {
    "0x278551ae": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
    "0x5617fd19": "pf_event_dropship_multipoint_fallen[0].o_ketch_intro pf_event_dropship_multipoint_fallen[0].pf_point[0].o_dropship_cov[0] pf_event_dropship_multipoint_fallen[0].pf_point[0].o_dropship_cov[1] pf_event_dropship_multipoint_fallen[0].pf_point[0].o_dropship_cov[2] pf_event_dropship_multipoint_fallen[0].pf_point[0].o_dropship_cov[3] pf_event_dropship_multipoint_fallen[0].pf_point[0].o_dropship_cov[4] pf_event_dropship_multipoint_fallen[0].pf_point[0].o_dropship_cov[5] pf_event_dropship_multipoint_fallen[0].pf_point[0].o_dropship_cov[6] pf_event_dropship_multipoint_fallen[0].pf_point[0].o_event_dropship_beacon_pt pf_event_dropship_multipoint_fallen[0].pf_point[0].o_event_fiction_device_temp pf_event_dropship_multipoint_fallen[0].pf_point[1].o_dropship_cov[0] pf_event_dropship_multipoint_fallen[0].pf_point[1].o_dropship_cov[1] pf_event_dropship_multipoint_fallen[0].pf_point[1].o_dropship_cov[2] pf_event_dropship_multipoint_fallen[0].pf_point[1].o_dropship_cov[3] pf_event_dropship_multipoint_fallen[0].pf_point[1].o_dropship_cov[4] pf_event_dropship_multipoint_fallen[0].pf_point[1].o_dropship_cov[5] pf_event_dropship_multipoint_fallen[0].pf_point[1].o_dropship_cov[6] pf_event_dropship_multipoint_fallen[0].pf_point[1].o_event_dropship_beacon_pt pf_event_dropship_multipoint_fallen[0].pf_point[1].o_event_fiction_device_temp pf_event_dropship_multipoint_fallen[0].pf_point[2].o_dropship_cov[0] pf_event_dropship_multipoint_fallen[0].pf_point[2].o_dropship_cov[1] pf_event_dropship_multipoint_fallen[0].pf_point[2].o_dropship_cov[2] pf_event_dropship_multipoint_fallen[0].pf_point[2].o_dropship_cov[3] pf_event_dropship_multipoint_fallen[0].pf_point[2].o_dropship_cov[4] pf_event_dropship_multipoint_fallen[0].pf_point[2].o_dropship_cov[5] pf_event_dropship_multipoint_fallen[0].pf_point[2].o_dropship_cov[6] pf_event_dropship_multipoint_fallen[0].pf_point[2].o_event_dropship_beacon_pt pf_event_dropship_multipoint_fallen[0].pf_point[2].o_event_fiction_device_temp pf_event_tank_drop[0].o_dropship_cov[0] pf_event_tank_drop[0].o_dropship_cov[1] pf_event_tank_drop[0].o_dropship_cov[2] pf_event_tank_drop[0].o_dropship_cov[3] pf_event_tank_drop[0].o_event_dropship_beacon_pt pf_event_tank_drop[0].o_event_fiction_device_temp pf_event_tank_drop[0].o_ketch_intro",
    "0x5e4d227e": "pf_event_vex_block[2].o_event_beacon pf_event_vex_block[2].o_vex_block pf_event_vex_block[2].o_vex_cov[0] pf_event_vex_block[2].o_vex_cov[1] pf_event_vex_block[2].o_vex_cov[2] pf_event_vex_block[2].o_vex_cov[3] pf_event_vex_block[2].o_vex_cov[4] pf_event_vex_block[2].o_vex_cov[5]",
    "0x9d12f3f2": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
    "0xf800f659": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
  },
  "arena_champion": {
    "0x31c6d538": "phase_prison_treasure_room.floor_door_object phase_prison_treasure_room.lighting_controller phase_prison_treasure_room.o_chest_controller",
    "0x328b8131": "field_3_door_object hive_door o_warden",
    "0x983f4ca1": "fallen_dome fallen_door field_1_door_object o_warden twist_vip_fallen.o_vip_target_a twist_vip_fallen.o_vip_target_b twist_vip_fallen.o_vip_target_c",
    "0xf937d0ec": "cabal_dome cabal_door field_4_door_object o_warden",
    "0xfbc128cc": "field_2_door_object o_warden twist_vip_vex.o_vip_target_a twist_vip_vex.o_vip_target_b twist_vip_vex.o_vip_target_c vex_dome vex_door",
  },
  "cosmo_portal_1": {
    "0x3c3ec728": "phase04.o_cosmo_strike01_door01 phase05.o_cosmo_strike01_hangar_door01",
    "0x4c63792c": "o_ghost_scan_cage_cyln o_ghost_scan_cage_orb sp_placement_array._object",
  },
  "cosmo_portal_2": {
    "0x74d68dd5": "pf_strike_ghost02._object",
    "0x7edbc161": "o_arena_door01 o_arena_door02 o_dome_hive_gate01 phase02.o_auto_door02",
  },
  "mars_portal_1": {
    "0x156b66c9": "o_psion_phase_in_device1 o_psion_phase_in_device2 o_psion_phase_in_device3 pf_io_door4._object",
    "0xaa6b799a": "o_dummy_door1 o_dummy_door2 pf_io_door1._object pf_io_door2._object",
    "0xb9bf56f5": "o_dummy_door3",
  },
  "mars_portal_1_com01": {
    "0x1fc59631": "o_dummy_door1 o_dummy_door2 pf_io_door1._object pf_io_door2._object",
    "0xb3175896": "o_dummy_door3",
    "0xe577a382": "o_psion_phase_in_device1 o_psion_phase_in_device2 o_psion_phase_in_device3 pf_io_door4._object",
  },
  "mars_portal_2": {
    "0x70def2b4": "pf_obj_gatehouse_outer_outpost_placement._object",
    "0x77e0c26a": "o_taken_fx_mesa_garage pf_obj_mesa_garage_placement._object",
    "0x866b68df": "o_valley_taken_fx",
    "0x8f0e5f60": "o_mesa_gatehouse_door",
    "0xa27c9787": "o_tank_door",
  },
  "mars_portal_2_com01": {
    "0x0d4148af": "o_lure_gatehouse_arena_1 o_taken_area_fx_outpost pf_obj_gatehouse_outer_outpost_placement._object",
    "0x5abf636c": "o_taken_fx_tank o_tank_door",
    "0xe27c54a3": "o_mesa_gatehouse_door",
  },
  "mars_portal_3": {
    "0x2762ddea": "o_lowergarden_door",
    "0x4cdabefe": "o_lowergarden_door",
    "0x8ea7860a": "o_containment_wall o_ultra_titan_spawn_in o_vex_block_audio_1 o_vex_block_audio_2",
  },
  "mars_portal_3_com01": {
    "0x0a9e846d": "d_original_door d_taken_door o_lowergarden_door o_lowergarden_taken_area_fx",
    "0xd50aa1c1": "o_containment_wall o_ultra_titan_spawn_in o_vex_block_audio_1 o_vex_block_audio_2",
    "0xf61961aa": "d_door_x1",
  },
  "mission_darksnow": {
    "0x0e747941": "post_taken_door_device specops_base_lures.o_lure_first taken_fx_controller_base.taken_area_fx_object",
    "0x15823806": "specops_airfield_carrier.tower_object taken_fx_controller_airfield.taken_area_fx_object",
    "0xb38f4748": "stronghold_strobelight_object takeoff_object",
  },
  "mission_deja": {
    "0x63e75cfa": "first_door_device first_door_locks[0].interact_object first_door_locks[0].lock_device first_door_locks[0].receptacle_object second_door_device second_door_locks[0].interact_object second_door_locks[0].lock_device second_door_locks[0].receptacle_object second_door_locks[1].interact_object second_door_locks[1].lock_device second_door_locks[1].receptacle_object taken_fx_object",
    "0x72133705": "boss_door_object taken_fx_object",
    "0xc1381be8": "taken_fx_object",
    "0xd1250fdc": "entrance_door_device",
    "0xd502800f": "entrance_door_device exit_door_device",
    "0xdb4495ea": "taken_fx_object",
    "0xf3b33635": "taken_fx_object third_door_device third_door_locks[0].interact_object third_door_locks[1].interact_object third_door_locks[2].interact_object",
  },
  "mission_destroyer": {
    "0x3fb99687": "bow_door_device",
    "0x4e8d6ed0": "cabal_screen_a cabal_screen_b hive_console_a hive_console_b",
    "0xb3cdc348": "specops_carry_hive.o_receptacle_end specops_carry_hive.o_receptacle_start",
  },
  "mission_elevator": {
    "0x5bf0aa06": "climb_ball_phase.o_gantry_arm get_item_ball_phase.pf_placement_button_loot._object goto_ship_phase.door_controller_object",
    "0x9d6d5f70": "ball_panels_device elevator_shade_spawn_in_object fallen_crate_device specops_ball_elevator_b.d_door_top specops_ball_elevator_b.d_elevator taken_fx_controller_ball.taken_area_fx_object",
  },
  "mission_microwave": {
    "0x0eaa3407": "arena_door_device base_boss_phase.lure_object",
    "0x6bb0c6e1": "shade_spawner_object thermal_vent_objects[0] thermal_vent_objects[10] thermal_vent_objects[11] thermal_vent_objects[1] thermal_vent_objects[2] thermal_vent_objects[3] thermal_vent_objects[4] thermal_vent_objects[5] thermal_vent_objects[6] thermal_vent_objects[7] thermal_vent_objects[8] thermal_vent_objects[9]",
  },
  "mission_omen": {
    "0x14d44d70": "_taken_area_fx pf_gateway.gateway_device",
    "0x3fb99687": "bow_door_device",
    "0xc4a08a41": "goto_hold_phase.o_door_stern goto_hold_phase.stern_door_device use_hold_computer_phase.wall_door_device",
  },
  "mission_paradox": {
    "0x36f21793": "throne_chest_phase.door_device",
    "0x795379bc": "warp_ruins_gate_device",
    "0xed748528": "blocks[0].o_block blocks[1].o_block blocks[2].o_block blocks[3].o_block blocks[4].o_block blocks[5].o_block blocks[6].o_block blocks[7].o_block fake_blocks[0].o_block fake_blocks[1].o_block fake_blocks[2].o_block taken_fx_device timegate_device",
    "0xf93d2241": "alt_wall_object taken_area_fx_device wall_object",
    "0xf9440ab9": "door_a_device taken_fx_object",
  },
  "mission_pursuit": {
    "0x53a9d3d7": "laserweb_object",
    "0x77151182": "phase_dock_main.fallen_door_object",
  },
  "mission_souvenir": {
    "0x04c4619a": "battleship_device taken_fx_controller_lens.taken_area_fx_object",
    "0x23064a8e": "bridge_device door_device",
    "0x6828d1a7": "lens_bridge_phase.carry_hive.o_receptacle_end lens_bridge_phase.carry_hive.o_receptacle_start",
    "0xb6cb0732": "bridge_device door_device",
  },
  "mission_toaster": {
    "0x02a9932b": "bay1_door_device deck_door_device hanger1_door_device",
    "0x14ea3af7": "taken_fx.taken_area_fx_object",
    "0x4e8d6ed0": "cabal_screen_a cabal_screen_b hive_console_a hive_console_b",
    "0xf5e6b957": "hull_door_device",
  },
  "mission_topknot": {
    "0x0e42addb": "orb_flame_door_device",
    "0x4e8d6ed0": "cabal_screen_a cabal_screen_b hive_console_a hive_console_b",
    "0x71a2d9c5": "taken_fx.taken_area_fx_object",
    "0x9caeadd0": "encounter_lure_device entrance_lure_device taken_fx.taken_area_fx_object",
    "0xd07a6888": "specops_deadking_intro.o_curtain_base specops_deadking_intro.o_curtain_blade specops_deadking_intro.o_dumpling_control_lights_off specops_deadking_intro.o_dumpling_control_lights_on taken_fx.taken_area_fx_object veil",
    "0xe57d6be6": "tower_arena_door_device tower_gateway.gateway_device",
    "0xe617722b": "orb_outter_door_device",
    "0xefe9269e": "bridge00 bridge01 bridge02 bridge03 bridge04",
  },
  "mission_touchdown": {
    "0x02a9932b": "breech_door_device",
    "0x368a1501": "phase_touchdown_disable_core.breech_light_device phase_touchdown_disable_core.breech_shell_device phase_touchdown_disable_core.passage_light_device phase_touchdown_disable_core.passage_shell_device phase_touchdown_disable_core.wall_light_device phase_touchdown_disable_core.wall_shell_device phase_touchdown_goto_breech.deploy_link_placement._object",
    "0x4612a11e": "breech_door_device",
    "0x9405a5b0": "bridge00_device bridge01_device bridge02_device bridge03_device bridge04_device bridge05_device chasm_lure_device hall_lure_device",
    "0x9e7d3c02": "taken_fx.taken_area_fx_object",
  },
  "mission_traitor": {
    "0x253d3c66": "o_bridge_lock_cage o_gravlift_shield_controller pf_tower_elevator._object",
    "0x4c527387": "timed_blocks_1[0].o_block timed_blocks_1[1].o_block timed_blocks_1[2].o_block timed_blocks_2[0].o_block timed_blocks_2[1].o_block timed_blocks_2[2].o_block",
    "0x8a595800": "awoken_escort_prefab.o_escort_c awoken_escort_prefab.o_scanline",
  },
  "mission_turing": {
    "0x5e50029c": "taken_fx_controller_mind_a.taken_area_fx_object turing_strikedoor_device",
    "0x8c776dc2": "taken_fx_controller_crypt.taken_area_fx_object",
    "0xa21381dc": "left_door_device right_door_device",
    "0xd6312be4": "taken_fx_controller_rasputin.taken_area_fx_object",
  },
  "moon_portal_2": {
    "0x7ae7a451": "o_door_dummy",
    "0xc592553b": "o_door_dummy o_gate_lock01 o_gate_lock02 o_gate_lock03 o_scan_sphere_1 pf_i_door_placement._object",
  },
  "quest_apollo": {
    "0x19c643d9": "taken_fx_object",
    "0x4e9dfa65": "taken_fx_object",
    "0x73f53631": "mini_taken_invasion_core.taken_area_fx_object",
    "0xc9515940": "taken_fx_object",
    "0xd2857cbb": "taken_fx_object",
    "0xfa1c069f": "taken_fx_object",
  },
  "quest_bonzo_dlc01": {
    "0x478ee338": "ritual_spawn_of_crota_prefab.spawner_object",
    "0xb94fb2d7": "hive_crota_thrall_spawn.o_fx hive_crota_thrall_spawn_1.o_fx hive_crota_thrall_spawn_2.o_fx hive_crota_thrall_spawn_3.o_fx",
  },
  "quest_helium": {
    "0x45b25feb": "device_taken_fx o_spawn0",
    "0x683d842a": "helium_ball_main_phase.o_gantry_arm",
  },
  "quest_hydrogen": {
    "0xc1b68494": "hydrogen_gatehouse_main_phase.hydrogen_gatehouse_device hydrogen_gatehouse_main_phase.hydrogen_left_gatehouse_device hydrogen_gatehouse_main_phase.hydrogen_right_gatehouse_device",
  },
  "quest_infidel": {
    "0x4e11ec55": "o_breach_control o_breach_gating_lights",
  },
  "quest_oxygen": {
    "0x5b08155e": "gate_outer_prox_door",
  },
  "quest_paper": {
    "0x73f53631": "mini_taken_invasion_core.taken_area_fx_object",
  },
  "quest_peekaboo": {
    "0x3fdf251c": "taken_fx_objects[0] taken_fx_objects[1]",
    "0x95839a41": "lures[0].lure_object lures[1].lure_object lures[2].lure_object lures[3].lure_object lures[4].lure_object lures[5].lure_object lures[6].lure_object",
    "0xdc9b54a6": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
  },
  "quest_radium": {
    "0xbc9a36c7": "o_door",
    "0xc2348fd9": "o_core_lights o_rasputin_controls o_spawn0 o_spawn13 o_spawn14 o_spawn2 o_spawn3 o_spawn4 o_spawn6 o_spawn7 sp_placement_console._object",
  },
  "quest_safari": {
    "0x278551ae": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
    "0x726e51de": "vex_infinity_portal_gate",
  },
  "strike_kingpin": {
    "0x41a5545b": "d_capacitor[0] d_capacitor[1] d_centerpiece d_darkness_door pf_miasma.o_blight_floor_center pf_miasma.o_blight_floor_center_fence pf_miasma.o_blight_floor_door pf_miasma.o_blight_floor_door_fence pf_miasma.o_blight_floor_left pf_miasma.o_blight_floor_left_fence pf_miasma.o_blight_floor_outer_tunnel pf_miasma.o_blight_floor_outer_tunnel_fence pf_miasma.o_blight_floor_reactor pf_miasma.o_blight_floor_reactor_fence pf_miasma.o_blight_floor_right pf_miasma.o_blight_floor_right_fence",
    "0xa773c623": "d_inner_door lock[0].interact_object lock[0].lock_device lock[0].receptacle_object lock[1].interact_object lock[1].lock_device lock[1].receptacle_object lock[2].interact_object lock[2].lock_device lock[2].receptacle_object",
  },
  "strike_overlord": {
    "0x02a9932b": "bay1_door_device deck_door_device hanger1_door_device",
    "0x3fb99687": "bow_door_device",
    "0x74c2d39e": "arena1_door_device boss1_door_device",
    "0xce021118": "o_taken_fx_deck02",
    "0xeff1b0c8": "d_vent01 d_vent02 d_vent03 d_vent04 d_vent05 d_vent06 o_taken_fx_hold02",
    "0xf5e6b957": "crux_door_device hull_door_device",
    "0xfe74a4d7": "o_generator",
  },
  "strike_pandora": {
    "0x36befb56": "d_glow_left d_glow_right d_scan_left d_scan_right o_taken_fx_tower01 pandora_cell_door_device pandora_tower_arena_door_device pf_transmat_countdown_left.d_countdown_device pf_transmat_countdown_right.d_countdown_device",
    "0x3fb99687": "bow_door_device",
    "0x916a0d4f": "cell_left_door_device",
    "0x92fe2532": "tower_door_device",
    "0xc6b5b997": "o_taken_fx_cell01",
  },
  "strike_reliquary": {
    "0x31978f1d": "device_mind_a_arc_lightning_1 device_mind_a_exit_1 device_mind_a_exit_2 device_mind_a_jeffriestubes_door device_mind_a_mainroom_cores_1 device_mind_a_mainroom_cores_2 device_mind_a_mainroom_cores_3 device_mind_a_mainroom_lowertubes_1 device_mind_a_mainroom_lowertubes_2 device_mind_a_mainroom_lowertubes_3 device_mind_a_mainroom_uppertubes_1 device_mind_a_mainroom_uppertubes_2 device_mind_a_mainroom_uppertubes_3 device_mind_a_strikeroom_cores device_mind_a_strikeroom_cores_rear device_mind_a_strikeroom_grenade_blocker device_mind_a_strikeroom_lowertubes device_mind_a_strikeroom_lowertubes_rear device_mind_a_strikeroom_specialtube device_mind_a_strikeroom_specialtube_upper device_mind_a_strikeroom_uppertubes device_mind_a_strikeroom_uppertubes_rear specops_carry_seraph.o_receptacle_end specops_carry_seraph.o_receptacle_start",
    "0x3e36929d": "device_door_rumble pf_private_countdown_hive_shore.o_event_countdown_beacon pf_private_countdown_hive_shore.o_event_countdown_object_spawner pf_private_countdown_hive_shore.o_warsat_cover[0] pf_private_countdown_hive_shore.o_warsat_cover[1] pf_private_countdown_hive_shore.o_warsat_cover[2] pf_private_countdown_hive_shore.o_warsat_cover[3] pf_private_countdown_hive_shore.o_warsat_cover[4]",
    "0xd420fc29": "device_crypt_lights_arenacenter device_crypt_lights_arenaleft_ceiling device_crypt_lights_arenaleft_floor device_crypt_lights_arenaleft_pillar device_crypt_lights_arenaleft_pillar_1 device_crypt_lights_arenaleft_stairs device_crypt_pillar_left device_crypt_pillar_right o_cover_blind o_cover_stage1 o_cover_stage2 o_cover_stage3 o_shankdoor_boss o_shankdoor_coversniper o_shankdoor_floor o_shankdoor_trapsniper",
  },
  "strike_tracker": {
    "0x14d36b1a": "boss_tracker_phase.pf_carry_initial.o_receptacle_end boss_tracker_phase.pf_carry_initial.o_receptacle_start",
    "0x8e24a7e8": "d_door[0] d_door[1] d_door[2] pf_carry_object0.o_receptacle_end pf_carry_object0.o_receptacle_start pf_carry_object1[1].o_receptacle_end pf_carry_object1[1].o_receptacle_start pf_carry_object2[1].o_receptacle_end pf_carry_object2[1].o_receptacle_start",
    "0x9a907e17": "d_center[0] d_wall[0] pf_carry_180_270.o_receptacle_end pf_carry_180_270.o_receptacle_start pf_carry_180_90.o_receptacle_end pf_carry_180_90.o_receptacle_start pf_carry_270_90.o_receptacle_end pf_carry_270_90.o_receptacle_start pf_carry_90_180.o_receptacle_end pf_carry_90_180.o_receptacle_start pf_carry_90_270.o_receptacle_end pf_carry_90_270.o_receptacle_start",
    "0xebdaafc6": "pf_carry_object.o_receptacle_end pf_carry_object.o_receptacle_start",
  },
  "strike_vampire": {
    "0xb4046ff3": "o_teleporter_illum",
    "0xc33d6bb8": "phase_launchtubes_main.o_gate_blocker phase_launchtubes_main.o_gate_exit phase_launchtubes_main.o_gate_exit_ketch phase_launchtubes_main.o_gate_intro phase_moonbay_boss.depot_entrance_door_object phase_moonbay_chase.depot_entrance_door_object phase_moonbay_pretank.bay_entrance_door_object phase_moonbay_tank.bay_entrance_door_object phase_moonbay_tank.bay_exit_door_object",
  },
  "venus_portal_1": {
    "0x0a302429": "engineering_phase.o_portal_end_door",
    "0x9cf47ad5": "o_aperture o_rings o_steps",
  },
  "venus_portal_2": {
    "0x8f025a50": "phase_dock_defend.o_fallen_door",
    "0x95ea1a17": "pf_door_terminal._object",
    "0xb51c3dae": "soul_coffin_prefab.o_soul_coffin",
    "0xf800f659": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
  },
  "venus_portal_2_redux": {
    "0x430a25d3": "d_centerpiece d_zerog",
    "0xbe11abb8": "pf_door_terminal._object",
    "0xcdf2d9b1": "phase_dock_defend_redux.o_fallen_door",
  },
  "venus_raid_1": {
    "0x13dfffbf": "venus_raid_defense_center.o_vex_block venus_raid_defense_left.o_vex_block venus_raid_defense_right.o_vex_block venus_raid_pit_p1.o_well",
    "0x51804887": "final_pillar.o_vex_block",
    "0x726e51de": "center_switch_pillar.o_altar left_switch_pillar.o_altar right_switch_pillar.o_altar venus_raid_warp_ruins_tower.o_laser venus_raid_warp_ruins_tower.o_tower vex_infinity_portal_gate",
    "0xe815dc7f": "future_pillar.o_altar glass_throne_plane glass_throne_present o_raid_throne_door o_ultra_minotaur_fx past_pillar.o_altar vex_raid_time_gate_future_a._time_gate vex_raid_time_gate_future_b._time_gate vex_raid_time_gate_past_a._time_gate vex_raid_time_gate_past_b._time_gate",
    "0xeca3f46f": "venus_raid_pit_p2.o_well",
  },
};

export const RECORDED = {
  act_cosmo_m0_5_hangar: {
    "0xd7f68da0": "obj_placement_m0_5_o1._object obj_placement_m0_5_o2._object",
  },
  act_cosmo_m0_highway: {
    "0xfc0e45a3": "o_breach_control o_breach_gating_lights o_fallen_tripwire_1 o_fallen_tripwire_2 o_fallen_tripwire_3 o_fallen_tripwire_4 o_fallen_tripwire_5 o_fallen_tripwire_6 o_fallen_tripwire_7 o_floor_grate_2a o_floor_grate_2b",
  },
  act_cosmo_m1_dome_a: {
    "0x358ebae1": "pf_event_countdown_dropship_only[0].o_event_countdown_beacon pf_event_countdown_dropship_only[0].o_event_countdown_object_spawner pf_event_countdown_dropship_only[0].o_warsat_cover[0] pf_event_countdown_dropship_only[0].o_warsat_cover[1] pf_event_countdown_dropship_only[0].o_warsat_cover[2] pf_event_countdown_dropship_only[0].o_warsat_cover[3] pf_event_countdown_dropship_only[0].o_warsat_cover[4]",
    "0x41d61614": "o_door01 obj_placement_m1_o1b._object",
  },
  act_cosmo_m2_dome_c: {
    "0x85639451": "o_basement_door01 obj_placement_m2_o3a._object obj_placement_m2_o4b._object",
    "0x96268dc5": "o_m02_antenna1_cage o_m02_antenna2_cage obj_m2_o2b_placement._objects[0] obj_m2_o2b_placement._objects[1]",
    "0xa2f66e1a": "o_sparrow_pod_cage obj_placement_m2_o1._object",
  },
  act_cosmo_m4_dome_c: {
    "0x41d61611": "o_door01",
    "0x85639457": "o_auto_door02 o_hei_satellite_event_a01 o_hei_satellite_event_a02 o_terminal_invis_device obj_placement_m4_o2._object",
    "0xee6dd1f3": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object",
  },
  act_cosmo_m6_rasputin: {
    "0x60aa1f18": "o_core_lights o_door_minions01 o_door_minions02 o_ogre_right o_rasputin_controls o_spawn2 o_spawn3 o_spawn4 o_spawn_boss o_wizard_spawn sp_placement_console._object vestige.pf_vestige[12].o_vestige vestige.pf_vestige[17].o_vestige vestige.pf_vestige[23].o_vestige vestige.pf_vestige[5].o_vestige vestige.pf_vestige[7].o_vestige vestige.pf_vestige[9].o_vestige",
    "0x698062d6": "o_door_core",
    "0xbc9a36c7": "o_door",
  },
  act_mars_m01_valley: {
    "0x20e6676d": "o_checkpoint_ghost_cage sp_placement_console._object",
    "0x420903e4": "o_door o_garage_holo_control o_lights o_sparrow_terminal_cage sp_placement_control._object sp_placement_vent._object",
    "0x61f2c2cd": "o_vex_block_network_a",
    "0x866b68df": "o_m01_monitor_cage scp_placement_monitor._object scp_specops_overload.o_valley_cable",
  },
  act_mars_m03_penthouse: {
    "0x338ed9cb": "o_dummy_dn_ele_door_ne o_dummy_dn_ele_door_nw o_dummy_dn_ele_door_se o_dummy_dn_ele_door_sw o_dummy_door_low o_dummy_up_ele_door_se",
    "0x4b13d95c": "pf_placement_m03_button._object",
    "0x75179c09": "o_door",
    "0xc473ae50": "o_courtyard_door_dummy",
    "0xd3b45b3e": "phase_m03_penthouse_close.o_ghost_bottom_cage phase_m03_penthouse_close.o_ghost_top_cage phase_m03_penthouse_close.o_penthouse_ai_dummy phase_m03_penthouse_close.pf_placement_penthouse_interact._object",
  },
  act_mars_m05_warbase: {
    "0x33ccb0f0": "phase_6_gatehouse.pf_placement_button_door._object phase_8_warbase.o_minoeye_cage phase_8_warbase.pf_placement_button_b._object phase_8_warbase.pf_placement_button_c._object",
    "0x61f2c2cd": "o_vex_block_network_a",
    "0x75179c09": "o_door",
    "0x77e0c26a": "pf_placement_button._object",
    "0x8cd866f0": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
    "0xa56f41a7": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
    "0xdb9e22b4": "ambush_door mc_door_left mc_door_right o_device_invis_ambush",
    "0xf305afe6": "specops_warbase_key.o_cable specops_warbase_key.o_laser specops_warbase_key.o_minotaur_eye",
  },
  act_mars_m06_subway: {
    "0x0c4fdbf5": "o_m06_subway_vexblock_a phase_m06_subway_close.pf_placement_subway_interact._object",
    "0x2ab11093": "mini_taken_invasion_core.taken_area_fx_object",
    "0x61f2c2cd": "o_vex_block_network_a pf_placement_m06_interact._object",
    "0x75179c09": "o_door",
  },
  act_mars_m07_lowergarden: {
    "0x369a44dd": "o_block o_device_control_east o_device_control_west o_east_ghost_cage o_west_ghost_cage sp_placement_glyphs._objects[0] sp_placement_glyphs._objects[1] sp_placement_kiosk._object sp_specops_door.o_door sp_specops_door.o_scaffolding sp_specops_heart.o_collar_illum sp_specops_heart.o_dumpling_control sp_specops_heart.o_dumpling_control_notrans sp_specops_heart.o_heart sp_specops_heart.o_spectacle sp_specops_heart.o_statue_a sp_specops_heart.o_statue_b sp_specops_heart.o_statue_c",
    "0x61f2c2cd": "o_vex_block_network_a",
    "0x75179c09": "o_door",
    "0x866b68df": "scp_specops_gate.o_sunken_warpgate",
    "0x975aff36": "o_door_lowergarden",
    "0xf937a69b": "phase_lowergarden_cinematic.sp_specops_heart.o_dumpling_control_notrans",
  },
  act_moon_m1_launchtubes: {
    "0x2495f541": "o_device_invis_a o_device_invis_b pf_placement_button_a._object pf_placement_button_b._object",
    "0x43f9e8c0": "o_gate_intro",
    "0x7029bd3d": "phase_1_accelerator.pf_placement_button_a._object phase_3_launchtubes.pf_placement_button_false._object",
    "0xc4e501ec": "o_m01_guardian_cage pf_placement_m1_terminal._object",
  },
  act_moon_m3_lowercitadel: {
    "0x43f9e8c3": "o_gate_blocker o_gate_exit o_gate_intro",
    "0x7da1d578": "o_m3_console_cage o_m3_console_scan o_m3_doors o_m3_spec_ops",
    "0x952f313e": "phase_strength_b.pf_obj_strength_interact_place._object",
  },
  act_moon_m4_uppercitadel: {
    "0x43f9e8c3": "o_gate_blocker o_gate_exit o_gate_intro",
  },
  act_moon_m5_strength: {
    "0x43f9e8c3": "o_gate_blocker o_gate_exit o_gate_intro",
    "0x916e81ae": "phase_cinematic.o_door_device phase_strength_complete.pf_placement_button_a._object",
    "0xbb01bfea": "obj_m5_multi_placement._objects[0] obj_m5_multi_placement._objects[1]",
    "0xd53aaa20": "o_gate_intro o_gate_rush o_gate_selection o_gate_swords specops_moon_anomaly.o_darkness specops_moon_anomaly.o_traveler_shard specops_moon_anomaly.o_wizard_aura",
  },
  act_moon_m6_reactor: {
    "0x26f3186d": "o_gate_rush",
    "0x502ef694": "o_door",
    "0x879f48fa": "o_capacitor_a o_capacitor_b o_door sp_placement_button._object sp_specops_reactor.o_reactor_core sp_specops_reactor.o_reactor_machine",
    "0xfea07b4b": "o_door",
  },
  act_moon_m7_selection: {
    "0x1bf75a33": "hive_crota_thrall_spawn_1.o_fx hive_crota_thrall_spawn_2.o_fx hive_crota_thrall_spawn_3.o_fx o_dumpling_control pf_vestige[0].o_vestige pf_vestige[10].o_vestige pf_vestige[11].o_vestige pf_vestige[12].o_vestige pf_vestige[13].o_vestige pf_vestige[1].o_vestige pf_vestige[2].o_vestige pf_vestige[3].o_vestige pf_vestige[4].o_vestige pf_vestige[5].o_vestige pf_vestige[6].o_vestige pf_vestige[7].o_vestige pf_vestige[8].o_vestige pf_vestige[9].o_vestige",
    "0x25211add": "pf_event_countdown_dropship[2].o_event_countdown_object_spawner pf_event_countdown_dropship[2].o_warsat_cover[0] pf_event_countdown_dropship[2].o_warsat_cover[1] pf_event_countdown_dropship[2].o_warsat_cover[2] pf_event_countdown_dropship[2].o_warsat_cover[3] pf_event_countdown_dropship[2].o_warsat_cover[4]",
    "0x52f0f353": "o_gate_blocker o_gate_exit o_gate_intro",
    "0x7da1d57c": "o_gate_intro o_gate_rush o_gate_selection o_gate_selection_b",
    "0x995fbd7f": "o_crota_chant",
  },
  act_venus_m01_engineering: {
    "0x22859cf8": "o_m1_sensor_cage_a o_m1_sensor_cage_b pf_sensor01._object pf_sensor02._object",
    "0x288128f1": "o_vex_block_network_a pf_vex_block._object",
    "0x416e3453": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
  },
  act_venus_m02_southern_tides: {
    "0x22859cf8": "o_m1_sensor_cage_a",
    "0x6d4a34f4": "phase02.o_m02_terminal_cage phase02.pf_ia_analyze._object",
  },
  act_venus_m05_vault: {
    "0x3b2db6dc": "mini_taken_invasion_core.taken_area_fx_object",
    "0xfca39099": "light_seq_event1 phase_archive_objective01.o_vault_door phase_archive_objective01.pf_ia_open_door._object phase_goto_vault.pf_ia_vault_core._object phase_vault_objective02.pf_ia_vault_repair1._object phase_vault_objective02.pf_ia_vault_repair2._object phase_vault_objective02.pf_ia_vault_terminal._object",
  },
  act_venus_m06_ketch: {
    "0x21d6e12f": "phase_ketch_infiltrate.o_door phase_ketch_kill_captain.o_door",
  },
  act_venus_m07_northern_tides: {
    "0x2b7394fe": "d_tracker_door",
    "0xd6817c89": "phase_northern_tides_boss.pf_boss_pillar.o_altar",
    "0xe2e79d8e": "vex_mega_warpgate.warpgate_large_animated",
    "0xe7880c24": "o_vex_network_block_a pf_vex_node01._object",
  },
  ambient_cosmo: {
    "0x4e11ec55": "o_breach_control o_breach_gating_lights",
    "0x6071a5f0": "device_hive_shore_door",
    "0x706f79f3": "o_door01",
    "0xc5394763": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
    "0xd2c22dcf": "pf_event_countdown_2factions[0].o_event_countdown_beacon pf_event_countdown_2factions[0].o_event_countdown_object_spawner pf_event_countdown_2factions[0].o_warsat_cover[0] pf_event_countdown_2factions[0].o_warsat_cover[1] pf_event_countdown_2factions[0].o_warsat_cover[2] pf_event_countdown_2factions[0].o_warsat_cover[3] pf_event_countdown_2factions[0].o_warsat_cover[4]",
    "0xdc9b54a6": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
    "0xed3c5b0a": "pf_event_dropship_multipoint_fallen[2].o_ketch_intro pf_event_dropship_multipoint_fallen[2].pf_point[0].o_dropship_cov[0] pf_event_dropship_multipoint_fallen[2].pf_point[0].o_dropship_cov[1] pf_event_dropship_multipoint_fallen[2].pf_point[0].o_dropship_cov[2] pf_event_dropship_multipoint_fallen[2].pf_point[0].o_dropship_cov[3] pf_event_dropship_multipoint_fallen[2].pf_point[0].o_dropship_cov[4] pf_event_dropship_multipoint_fallen[2].pf_point[0].o_dropship_cov[5] pf_event_dropship_multipoint_fallen[2].pf_point[0].o_dropship_cov[6] pf_event_dropship_multipoint_fallen[2].pf_point[0].o_event_dropship_beacon_pt pf_event_dropship_multipoint_fallen[2].pf_point[0].o_event_fiction_device_temp pf_event_dropship_multipoint_fallen[2].pf_point[1].o_dropship_cov[0] pf_event_dropship_multipoint_fallen[2].pf_point[1].o_dropship_cov[1] pf_event_dropship_multipoint_fallen[2].pf_point[1].o_dropship_cov[2] pf_event_dropship_multipoint_fallen[2].pf_point[1].o_dropship_cov[3] pf_event_dropship_multipoint_fallen[2].pf_point[1].o_dropship_cov[4] pf_event_dropship_multipoint_fallen[2].pf_point[1].o_dropship_cov[5] pf_event_dropship_multipoint_fallen[2].pf_point[1].o_dropship_cov[6] pf_event_dropship_multipoint_fallen[2].pf_point[1].o_event_dropship_beacon_pt pf_event_dropship_multipoint_fallen[2].pf_point[1].o_event_fiction_device_temp",
    "0xee6dd1f3": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object",
  },
  ambient_hiveship: {
    "0x02a9932b": "breech_door_device wall_door_device",
    "0x3fb99687": "bow_door_device",
    "0x40d0d5a7": "ba_mid_a._taken_fx",
    "0x4c9bb7a3": "core_blight_enc[0]._taken_fx core_blight_enc[2]._taken_fx",
    "0x4e8d6ed0": "ba_intro_a._taken_fx cabal_screen_a cabal_screen_b hive_console_a hive_console_b lz_device",
    "0x6c4aec54": "stern_door_device",
    "0xc0b675d3": "gateway.gateway_device ring_of_blood_aod_floor.aod_floor_base_device ring_of_blood_aod_floor.aod_floor_device[0] ring_of_blood_aod_floor.aod_floor_device[1] ring_of_blood_aod_floor.aod_floor_device[2] ring_of_blood_aod_floor.aod_floor_device[3] ring_of_blood_aod_floor.aod_floor_device[4] ring_of_blood_core.chest_device ring_of_blood_core.chest_fx_device ring_of_blood_core.fence_border_device ring_of_blood_core.rob_forcefield.o_barrier statue_a.statue_device",
    "0xf5e6b957": "hull_door_device",
  },
  ambient_mars: {
    "0x2ab11093": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object taken_invasion_party[4].taken_area_fx_object taken_invasion_party[5].taken_area_fx_object",
    "0x61f2c2cd": "o_vex_block_network_a",
    "0x75179c09": "o_door",
    "0x8cd866f0": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object taken_invasion_party[4].taken_area_fx_object",
    "0x9f5429a5": "pf_event_countdown_dropship[0].o_event_countdown_beacon pf_event_countdown_dropship[0].o_event_countdown_object_spawner pf_event_countdown_dropship[0].o_warsat_cover[0] pf_event_countdown_dropship[0].o_warsat_cover[1] pf_event_countdown_dropship[0].o_warsat_cover[2] pf_event_countdown_dropship[0].o_warsat_cover[3] pf_event_countdown_dropship[0].o_warsat_cover[4]",
    "0xa56f41a7": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
  },
  ambient_moon: {
    "0x25211add": "pf_event_countdown_dropship[2].o_event_countdown_beacon pf_event_countdown_dropship[2].o_event_countdown_object_spawner pf_event_countdown_dropship[2].o_warsat_cover[0] pf_event_countdown_dropship[2].o_warsat_cover[1] pf_event_countdown_dropship[2].o_warsat_cover[2] pf_event_countdown_dropship[2].o_warsat_cover[3] pf_event_countdown_dropship[2].o_warsat_cover[4]",
    "0x43f9e8c3": "o_gate_blocker o_gate_exit o_gate_intro",
  },
  ambient_venus: {
    "0x278551ae": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
    "0x5617fd19": "pf_event_dropship_multipoint_fallen[0].o_ketch_intro pf_event_dropship_multipoint_fallen[0].pf_point[0].o_dropship_cov[0] pf_event_dropship_multipoint_fallen[0].pf_point[0].o_dropship_cov[1] pf_event_dropship_multipoint_fallen[0].pf_point[0].o_dropship_cov[2] pf_event_dropship_multipoint_fallen[0].pf_point[0].o_dropship_cov[3] pf_event_dropship_multipoint_fallen[0].pf_point[0].o_dropship_cov[4] pf_event_dropship_multipoint_fallen[0].pf_point[0].o_dropship_cov[5] pf_event_dropship_multipoint_fallen[0].pf_point[0].o_dropship_cov[6] pf_event_dropship_multipoint_fallen[0].pf_point[0].o_event_dropship_beacon_pt pf_event_dropship_multipoint_fallen[0].pf_point[0].o_event_fiction_device_temp pf_event_dropship_multipoint_fallen[0].pf_point[1].o_dropship_cov[0] pf_event_dropship_multipoint_fallen[0].pf_point[1].o_dropship_cov[1] pf_event_dropship_multipoint_fallen[0].pf_point[1].o_dropship_cov[2] pf_event_dropship_multipoint_fallen[0].pf_point[1].o_dropship_cov[3] pf_event_dropship_multipoint_fallen[0].pf_point[1].o_dropship_cov[4] pf_event_dropship_multipoint_fallen[0].pf_point[1].o_dropship_cov[5] pf_event_dropship_multipoint_fallen[0].pf_point[1].o_dropship_cov[6] pf_event_dropship_multipoint_fallen[0].pf_point[1].o_event_dropship_beacon_pt pf_event_dropship_multipoint_fallen[0].pf_point[1].o_event_fiction_device_temp pf_event_dropship_multipoint_fallen[0].pf_point[2].o_dropship_cov[0] pf_event_dropship_multipoint_fallen[0].pf_point[2].o_dropship_cov[1] pf_event_dropship_multipoint_fallen[0].pf_point[2].o_dropship_cov[2] pf_event_dropship_multipoint_fallen[0].pf_point[2].o_dropship_cov[3] pf_event_dropship_multipoint_fallen[0].pf_point[2].o_dropship_cov[4] pf_event_dropship_multipoint_fallen[0].pf_point[2].o_dropship_cov[5] pf_event_dropship_multipoint_fallen[0].pf_point[2].o_dropship_cov[6] pf_event_dropship_multipoint_fallen[0].pf_point[2].o_event_dropship_beacon_pt pf_event_dropship_multipoint_fallen[0].pf_point[2].o_event_fiction_device_temp pf_event_tank_drop[0].o_dropship_cov[0] pf_event_tank_drop[0].o_dropship_cov[1] pf_event_tank_drop[0].o_dropship_cov[2] pf_event_tank_drop[0].o_dropship_cov[3] pf_event_tank_drop[0].o_event_dropship_beacon_pt pf_event_tank_drop[0].o_event_fiction_device_temp pf_event_tank_drop[0].o_ketch_intro",
    "0x5e4d227e": "pf_event_vex_block[2].o_event_beacon pf_event_vex_block[2].o_vex_block pf_event_vex_block[2].o_vex_cov[0] pf_event_vex_block[2].o_vex_cov[1] pf_event_vex_block[2].o_vex_cov[2] pf_event_vex_block[2].o_vex_cov[3] pf_event_vex_block[2].o_vex_cov[4] pf_event_vex_block[2].o_vex_cov[5]",
    "0x9d12f3f2": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
    "0xe7880c24": "o_vex_network_block_a",
    "0xf800f659": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
  },
  arena_champion: {
    "0x31c6d538": "phase_prison_treasure_room.floor_door_object phase_prison_treasure_room.lighting_controller phase_prison_treasure_room.o_chest_controller",
    "0x328b8131": "field_3_door_object hive_door o_warden",
    "0x983f4ca1": "fallen_dome fallen_door field_1_door_object o_warden twist_vip_fallen.o_vip_target_a twist_vip_fallen.o_vip_target_b twist_vip_fallen.o_vip_target_c",
    "0xf937d0ec": "cabal_dome cabal_door field_4_door_object o_warden",
    "0xfbc128cc": "field_2_door_object o_warden twist_vip_vex.o_vip_target_a twist_vip_vex.o_vip_target_b twist_vip_vex.o_vip_target_c vex_dome vex_door",
  },
  cosmo_portal_1: {
    "0x3c3ec728": "phase04.o_cosmo_strike01_door01 phase05.o_cosmo_strike01_hangar_door01",
    "0x4c63792c": "o_ghost_scan_cage_cyln o_ghost_scan_cage_orb sp_placement_array._object",
  },
  cosmo_portal_2: {
    "0x5485bb38": "o_basement_door01",
    "0x74d68dd5": "o_device_control_invisible pf_strike_ghost02._object",
    "0x7edbc161": "o_arena_door01 o_arena_door02 o_dome_hive_gate01 phase02.o_auto_door02",
  },
  mars_portal_1: {
    "0x156b66c9": "o_psion_phase_in_device1 o_psion_phase_in_device2 o_psion_phase_in_device3 pf_io_door4._object",
    "0xaa6b799a": "o_dummy_dn_ele_door_nw o_dummy_dn_ele_door_se o_dummy_door1 o_dummy_door2 o_dummy_door_atrium_to_dt_portal o_dummy_up_ele_door_sw pf_io_door1._object pf_io_door2._object",
    "0xb9bf56f5": "o_dummy_door3 pf_io_door3._object",
  },
  mars_portal_1_com01: {
    "0x1fc59631": "o_dummy_dn_ele_door_nw o_dummy_dn_ele_door_se o_dummy_door1 o_dummy_door2 o_dummy_door_atrium_to_dt_portal o_dummy_up_ele_door_sw pf_io_door1._object pf_io_door2._object",
    "0xb3175896": "o_dummy_door3 pf_io_door3._object",
    "0xe577a382": "o_psion_phase_in_device1 o_psion_phase_in_device2 o_psion_phase_in_device3 pf_io_door4._object",
  },
  mars_portal_2: {
    "0x70def2b4": "pf_obj_gatehouse_outer_outpost_placement._object",
    "0x77e0c26a": "o_taken_fx_mesa_garage pf_obj_mesa_garage_placement._object",
    "0x866b68df": "o_valley_taken_fx",
    "0x8f0e5f60": "o_mesa_gatehouse_door",
    "0xa27c9787": "o_tank_door",
  },
  mars_portal_2_com01: {
    "0x0d4148af": "o_lure_gatehouse_arena_1 o_taken_area_fx_outpost pf_obj_gatehouse_outer_outpost_placement._object",
    "0x5abf636c": "o_taken_fx_tank o_tank_door",
    "0xe27c54a3": "o_mesa_gatehouse_door o_taken_area_fx_cave",
  },
  mars_portal_3: {
    "0x2762ddea": "o_lowergarden_door",
    "0x4cdabefe": "o_lowergarden_door",
    "0x66dc83e1": "o_door_hypogeum o_door_lowergarden",
    "0x8ea7860a": "o_containment_wall o_ultra_titan_spawn_in o_vex_block o_vex_block_1 o_vex_block_audio_1 o_vex_block_audio_2",
  },
  mars_portal_3_com01: {
    "0x0423ef61": "lower_garden_door",
    "0x0a9e846d": "d_original_door d_taken_door o_lowergarden_door o_lowergarden_taken_area_fx",
    "0xd50aa1c1": "o_containment_wall o_hypogeum_taken_area_fx o_ultra_titan_spawn_in o_vex_block o_vex_block_1 o_vex_block_audio_1 o_vex_block_audio_2",
    "0xf61961aa": "d_door_hypogeum d_door_lowergarden d_door_x1",
  },
  mission_darksnow: {
    "0x0e747941": "post_taken_door_device specops_base_lures.o_lure_first taken_door_device taken_fx_controller_base.taken_area_fx_object",
    "0x15823806": "airfield_door_device specops_airfield_carrier.tower_object taken_fx_controller_airfield.taken_area_fx_object",
    "0xb38f4748": "stronghold_strobelight_object takeoff_object",
  },
  mission_deja: {
    "0x63e75cfa": "first_door_device first_door_locks[0].interact_object first_door_locks[0].lock_device first_door_locks[0].receptacle_object second_door_device second_door_locks[0].interact_object second_door_locks[0].lock_device second_door_locks[0].receptacle_object second_door_locks[1].interact_object second_door_locks[1].lock_device second_door_locks[1].receptacle_object taken_fx_object",
    "0x72133705": "boss_door_object taken_fx_object",
    "0x78a23570": "o_door_dummy",
    "0xc1381be8": "taken_fx_object",
    "0xd1250fdc": "entrance_door_device",
    "0xd502800f": "entrance_door_device exit_door_device",
    "0xdb4495ea": "taken_fx_object",
    "0xf3b33635": "fourth_door_device taken_fx_object third_door_device third_door_locks[0].interact_object third_door_locks[0].lock_device third_door_locks[0].receptacle_object third_door_locks[1].interact_object third_door_locks[1].lock_device third_door_locks[1].receptacle_object third_door_locks[2].interact_object third_door_locks[2].lock_device third_door_locks[2].receptacle_object",
    "0xff0bf112": "launchtubes_door_a_device secret_door_device strength_door_a_device strength_door_b_device strength_door_c_device strength_door_d_device strength_door_e_device",
  },
  mission_destroyer: {
    "0x3fb99687": "bow_door_device",
    "0x4e8d6ed0": "cabal_screen_a cabal_screen_b hive_console_a hive_console_b lz_device",
    "0x6c4aec54": "stern_door_device",
    "0x92fe2532": "catacomb_gate_device",
    "0xb3cdc348": "specops_carry_hive.o_receptacle_end specops_carry_hive.o_receptacle_start",
  },
  mission_elevator: {
    "0x4a0f2dd9": "taken_fx_controller_blast.taken_area_fx_object",
    "0x5bf0aa06": "climb_ball_phase.o_gantry_arm get_item_ball_phase.pf_placement_button_loot._object goto_ship_phase.door_controller_object",
    "0x73410941": "hangar_door_device_v2 taken_fx_controller_ship.taken_area_fx_object",
    "0x9d6d5f70": "ball_panels_device elevator_shade_spawn_in_object fallen_crate_device specops_ball_elevator_a.d_door_bottom specops_ball_elevator_b.d_door_bottom specops_ball_elevator_b.d_door_top specops_ball_elevator_b.d_elevator specops_ball_elevator_c.d_door_bottom taken_fx_controller_ball.taken_area_fx_object",
  },
  mission_microwave: {
    "0x0eaa3407": "arena_door_device base_boss_phase.lure_object base_door_device base_transition_door_device",
    "0x6bb0c6e1": "shade_spawner_object taken_fx_object thermal_vent_objects[0] thermal_vent_objects[10] thermal_vent_objects[11] thermal_vent_objects[1] thermal_vent_objects[2] thermal_vent_objects[3] thermal_vent_objects[4] thermal_vent_objects[5] thermal_vent_objects[6] thermal_vent_objects[7] thermal_vent_objects[8] thermal_vent_objects[9]",
    "0xd46e0aaa": "taken_fx_object",
  },
  mission_omen: {
    "0x14d44d70": "_taken_area_fx pf_gateway.gateway_device",
    "0x3fb99687": "bow_door_device",
    "0xc4a08a41": "breech_door_device goto_hold_phase.o_door_stern goto_hold_phase.stern_door_device use_hold_computer_phase.wall_door_device",
  },
  mission_paradox: {
    "0x36f21793": "throne_chest_phase.door_device",
    "0x795379bc": "warp_ruins_gate_device",
    "0xed748528": "blocks[0].o_block blocks[1].o_block blocks[2].o_block blocks[3].o_block blocks[4].o_block blocks[5].o_block blocks[6].o_block blocks[7].o_block fake_blocks[0].o_block fake_blocks[1].o_block fake_blocks[2].o_block taken_fx_device timegate_device",
    "0xf93d2241": "alt_wall_object bridge_door_device taken_area_fx_device wall_object",
    "0xf9440ab9": "door_a_device taken_fx_object",
  },
  mission_pursuit: {
    "0x53a9d3d7": "laserweb_object",
    "0x77151182": "phase_dock_main.fallen_door_object",
  },
  mission_souvenir: {
    "0x04c4619a": "battleship_device taken_fx_controller_lens.taken_area_fx_object",
    "0x23064a8e": "bridge_device door_device",
    "0x6828d1a7": "lens_bridge_phase.carry_hive.o_receptacle_end lens_bridge_phase.carry_hive.o_receptacle_start",
    "0xb6cb0732": "bridge_device door_device",
  },
  mission_toaster: {
    "0x02a9932b": "bay1_door_device breech_door_device deck_door_device hanger1_door_device hanger2_door_device",
    "0x14ea3af7": "taken_fx.taken_area_fx_object",
    "0x4e8d6ed0": "cabal_screen_a cabal_screen_b hive_console_a hive_console_b lz_device",
    "0x6c4aec54": "stern_door_device",
    "0xf5e6b957": "command_door_device hull_door_device",
  },
  mission_topknot: {
    "0x0e42addb": "orb_flame_door_device",
    "0x4e8d6ed0": "cabal_screen_a cabal_screen_b hive_console_a hive_console_b lz_device",
    "0x6c4aec54": "stern_door_device",
    "0x71a2d9c5": "taken_fx.taken_area_fx_object",
    "0x92fe2532": "catacomb_gate_device",
    "0x9caeadd0": "encounter_lure_device entrance_lure_device taken_fx.taken_area_fx_object",
    "0x9e35e180": "shard_terminal_a",
    "0xd07a6888": "orb_inner_door_device specops_deadking_intro.o_curtain_base specops_deadking_intro.o_curtain_blade specops_deadking_intro.o_dumpling_control_lights_off specops_deadking_intro.o_dumpling_control_lights_on taken_fx.taken_area_fx_object veil",
    "0xe57d6be6": "tower_arena_door_device tower_gateway.gateway_device",
    "0xe617722b": "orb_outter_door_device",
    "0xefe9269e": "bridge00 bridge01 bridge02 bridge03 bridge04",
  },
  mission_touchdown: {
    "0x02a9932b": "breech_door_device wall_door_device",
    "0x0c6ea3a4": "door_stern",
    "0x368a1501": "phase_touchdown_disable_core.breech_conduit_device phase_touchdown_disable_core.breech_light_device phase_touchdown_disable_core.breech_shell_device phase_touchdown_disable_core.passage_conduit_device phase_touchdown_disable_core.passage_light_device phase_touchdown_disable_core.passage_shell_device phase_touchdown_disable_core.wall_conduit_device phase_touchdown_disable_core.wall_light_device phase_touchdown_disable_core.wall_shell_device phase_touchdown_goto_breech.deploy_link_placement._object",
    "0x4612a11e": "breech_door_device",
    "0x9405a5b0": "bridge00_device bridge01_device bridge02_device bridge03_device bridge04_device bridge05_device chasm_lure_device hall_lure_device",
    "0x9e7d3c02": "ring_of_blood_aod_floor.aod_floor_base_device ring_of_blood_aod_floor.aod_floor_device[0] ring_of_blood_aod_floor.aod_floor_device[1] ring_of_blood_aod_floor.aod_floor_device[2] ring_of_blood_aod_floor.aod_floor_device[3] ring_of_blood_aod_floor.aod_floor_device[4] taken_fx.taken_area_fx_object",
  },
  mission_traitor: {
    "0x253d3c66": "o_bridge_lock_cage o_gravlift_shield_controller pf_tower_elevator._object",
    "0x4c527387": "timed_blocks_1[0].o_block timed_blocks_1[1].o_block timed_blocks_1[2].o_block timed_blocks_1[3].o_block timed_blocks_1[4].o_block timed_blocks_2[0].o_block timed_blocks_2[1].o_block timed_blocks_2[2].o_block timed_blocks_2[3].o_block timed_blocks_2[4].o_block",
    "0x8a595800": "awoken_escort_prefab.o_escort_c awoken_escort_prefab.o_scanline",
    "0xe7880c24": "o_vex_network_block_a",
  },
  mission_turing: {
    "0x5e50029c": "taken_fx_controller_mind_a.taken_area_fx_object turing_strikedoor_device",
    "0x8c776dc2": "device_turing_strikedoor_left device_turing_strikedoor_right taken_fx_controller_crypt.taken_area_fx_object",
    "0xa21381dc": "left_door_device right_door_device",
    "0xd6312be4": "taken_fx_controller_rasputin.taken_area_fx_object",
  },
  moon_portal_2: {
    "0x7ae7a451": "o_door_dummy",
    "0xc592553b": "o_door_dummy o_gate_lock01 o_gate_lock02 o_gate_lock03 o_scan_sphere_1 pf_i_door_placement._object",
  },
  pvp_city_defense_carbon: {
    "0x542fad1e": "device_taken_fx quest_well_of_light00.o_well quest_well_of_light01.o_well quest_well_of_light02.o_well quest_well_of_light03.o_well quest_well_of_light04.o_well quest_well_of_light05.o_well quest_well_of_light06.o_well quest_well_of_light07.o_well",
  },
  quest_apollo: {
    "0x19c643d9": "taken_fx_object",
    "0x4e9dfa65": "taken_fx_object",
    "0x73f53631": "mini_taken_invasion_core.taken_area_fx_object",
    "0xc9515940": "taken_fx_object",
    "0xd2857cbb": "taken_fx_object",
    "0xfa1c069f": "taken_fx_object",
  },
  quest_bonzo_dlc01: {
    "0x02136f70": "o_wizard_spawn",
    "0x478ee338": "ritual_spawn_of_crota_prefab.spawner_object",
    "0xb94fb2d7": "hive_crota_thrall_spawn.o_fx hive_crota_thrall_spawn_1.o_fx hive_crota_thrall_spawn_2.o_fx hive_crota_thrall_spawn_3.o_fx",
  },
  quest_helium: {
    "0x45b25feb": "device_taken_fx o_spawn0",
    "0x683d842a": "helium_ball_main_phase.o_gantry_arm",
  },
  quest_hydrogen: {
    "0xc1b68494": "hydrogen_gatehouse_main_phase.hydrogen_gatehouse_device hydrogen_gatehouse_main_phase.hydrogen_left_gatehouse_device hydrogen_gatehouse_main_phase.hydrogen_right_gatehouse_device",
  },
  quest_infidel: {
    "0x4e11ec55": "o_breach_control o_breach_gating_lights",
  },
  quest_lithium: {
    "0x61f2c2cd": "o_vex_block_network_a",
  },
  quest_nitrogen: {
    "0x12face9e": "o_door_lowergarden",
  },
  quest_oxygen: {
    "0x5b08155e": "gate_outer_prox_door",
  },
  quest_paper: {
    "0x65f8d907": "_object_vex_gate_lobby_main",
    "0x73f53631": "mini_taken_invasion_core.taken_area_fx_object",
  },
  quest_peekaboo: {
    "0x047e61e7": "taken_fx_device",
    "0x3fdf251c": "taken_fx_objects[0] taken_fx_objects[1]",
    "0x95839a41": "lures[0].lure_object lures[1].lure_object lures[2].lure_object lures[3].lure_object lures[4].lure_object lures[5].lure_object lures[6].lure_object",
    "0xdc9b54a6": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
  },
  quest_radium: {
    "0xbc9a36c7": "o_door",
    "0xc2348fd9": "o_core_lights o_door_core o_door_minions01 o_door_minions02 o_rasputin_controls o_spawn0 o_spawn13 o_spawn14 o_spawn2 o_spawn3 o_spawn4 o_spawn6 o_spawn7 sp_placement_console._object",
  },
  quest_safari: {
    "0x278551ae": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
    "0x726e51de": "vex_infinity_portal_gate",
  },
  strike_kingpin: {
    "0x41a5545b": "d_capacitor[0] d_capacitor[1] d_centerpiece d_darkness_door o_taken_effect_reactor pf_miasma.o_blight_floor_center pf_miasma.o_blight_floor_center_fence pf_miasma.o_blight_floor_door pf_miasma.o_blight_floor_door_fence pf_miasma.o_blight_floor_left pf_miasma.o_blight_floor_left_fence pf_miasma.o_blight_floor_outer_tunnel pf_miasma.o_blight_floor_outer_tunnel_fence pf_miasma.o_blight_floor_reactor pf_miasma.o_blight_floor_reactor_fence pf_miasma.o_blight_floor_right pf_miasma.o_blight_floor_right_fence",
    "0x43f9e8c3": "o_gate_blocker o_gate_exit o_gate_intro",
    "0x6795a4ee": "o_lowercitadel_taken_effect",
    "0xa773c623": "d_door_lock[0] d_door_lock[1] d_door_lock[2] d_door_lock[3] d_inner_door d_outer_door lock[0].interact_object lock[0].lock_device lock[0].receptacle_object lock[1].interact_object lock[1].lock_device lock[1].receptacle_object lock[2].interact_object lock[2].lock_device lock[2].receptacle_object o_taken_effect_reactor",
    "0xfd4a8ee2": "d_reactor_door o_taken_effect_wisdom",
  },
  strike_overlord: {
    "0x02a9932b": "bay1_door_device deck_door_device hanger1_door_device wall_door_device",
    "0x3fb99687": "bow_door_device",
    "0x74c2d39e": "arena1_door_device boss1_door_device",
    "0xce021118": "o_taken_fx_deck02",
    "0xeff1b0c8": "d_vent01 d_vent02 d_vent03 d_vent04 d_vent05 d_vent06 o_taken_fx_hold02",
    "0xf5e6b957": "crux_door_device hull_door_device",
    "0xfe74a4d7": "o_device_control_1 o_device_control_2 o_device_control_3 o_device_control_4 o_device_control_5 o_device_control_6 o_generator",
  },
  strike_oyster: {
    "0x26f3186d": "o_gate_rush",
  },
  strike_pandora: {
    "0x36befb56": "d_cutter_1 d_cutter_2 d_cutter_3 d_cutter_4 d_glow_left d_glow_right d_scan_left d_scan_right o_taken_fx_tower01 pandora_cell_door_device pandora_tower_arena_door_device pf_transmat_countdown_left.d_countdown_device pf_transmat_countdown_right.d_countdown_device",
    "0x3fb99687": "bow_door_device",
    "0x916a0d4f": "cell_left_door_device",
    "0x92fe2532": "catacomb_gate_device tower_door_device",
    "0xc6b5b997": "o_taken_fx_cell01",
  },
  strike_reliquary: {
    "0x31978f1d": "device_mind_a_arc_lightning_1 device_mind_a_exit_1 device_mind_a_exit_2 device_mind_a_jeffriestubes_door device_mind_a_mainroom_cores_1 device_mind_a_mainroom_cores_2 device_mind_a_mainroom_cores_3 device_mind_a_mainroom_lowertubes_1 device_mind_a_mainroom_lowertubes_2 device_mind_a_mainroom_lowertubes_3 device_mind_a_mainroom_uppertubes_1 device_mind_a_mainroom_uppertubes_2 device_mind_a_mainroom_uppertubes_3 device_mind_a_story_door device_mind_a_strikeroom_cores device_mind_a_strikeroom_cores_rear device_mind_a_strikeroom_grenade_blocker device_mind_a_strikeroom_lowertubes device_mind_a_strikeroom_lowertubes_rear device_mind_a_strikeroom_specialtube device_mind_a_strikeroom_specialtube_upper device_mind_a_strikeroom_uppertubes device_mind_a_strikeroom_uppertubes_rear specops_carry_seraph.o_receptacle_end specops_carry_seraph.o_receptacle_start",
    "0x3e36929d": "device_door_rumble device_hive_shore_door pf_private_countdown_hive_shore.o_event_countdown_beacon pf_private_countdown_hive_shore.o_event_countdown_object_spawner pf_private_countdown_hive_shore.o_warsat_cover[0] pf_private_countdown_hive_shore.o_warsat_cover[1] pf_private_countdown_hive_shore.o_warsat_cover[2] pf_private_countdown_hive_shore.o_warsat_cover[3] pf_private_countdown_hive_shore.o_warsat_cover[4]",
    "0xd420fc29": "device_crypt_lights_arenacenter device_crypt_lights_arenaleft_ceiling device_crypt_lights_arenaleft_floor device_crypt_lights_arenaleft_pillar device_crypt_lights_arenaleft_pillar_1 device_crypt_lights_arenaleft_stairs device_crypt_lights_arenaright_ceiling device_crypt_lights_arenaright_floor device_crypt_lights_arenaright_hall device_crypt_lights_arenaright_stairs device_crypt_pillar_left device_crypt_pillar_right device_crypt_transition_door o_capacitor_1 o_capacitor_2 o_capacitor_3 o_cover_blind o_cover_sliding o_cover_stage1 o_cover_stage2 o_cover_stage3 o_crypt_entrance_door o_shankdoor_boss o_shankdoor_coverside o_shankdoor_coversniper o_shankdoor_floor o_shankdoor_trapside o_shankdoor_trapsniper",
  },
  strike_tracker: {
    "0x14d36b1a": "boss_tracker_phase.pf_carry_initial.o_receptacle_end boss_tracker_phase.pf_carry_initial.o_receptacle_start",
    "0x2b7394fe": "d_tracker_door",
    "0x8e24a7e8": "d_door[0] d_door[1] d_door[2] pf_carry_object0.o_receptacle_end pf_carry_object0.o_receptacle_start pf_carry_object1[1].o_receptacle_end pf_carry_object1[1].o_receptacle_start pf_carry_object2[1].o_receptacle_end pf_carry_object2[1].o_receptacle_start",
    "0x9a907e17": "d_beam d_center[0] d_center[1] d_pit_floor d_wall[0] d_wall[1] pf_carry_180_270.o_receptacle_end pf_carry_180_270.o_receptacle_start pf_carry_180_90.o_receptacle_end pf_carry_180_90.o_receptacle_start pf_carry_270_90.o_receptacle_end pf_carry_270_90.o_receptacle_start pf_carry_90_180.o_receptacle_end pf_carry_90_180.o_receptacle_start pf_carry_90_270.o_receptacle_end pf_carry_90_270.o_receptacle_start",
    "0xebdaafc6": "pf_carry_object.o_receptacle_end pf_carry_object.o_receptacle_start",
  },
  strike_vampire: {
    "0xb4046ff3": "o_teleporter_illum",
    "0xc33d6bb8": "phase_launchtubes_main.o_gate_blocker phase_launchtubes_main.o_gate_exit phase_launchtubes_main.o_gate_exit_ketch phase_launchtubes_main.o_gate_intro phase_moonbay_boss.depot_entrance_door_object phase_moonbay_chase.depot_entrance_door_object phase_moonbay_pretank.bay_entrance_door_object phase_moonbay_tank.bay_entrance_door_object phase_moonbay_tank.bay_exit_door_object",
  },
  venus_portal_1: {
    "0x0a302429": "engineering_phase.o_portal_end_door",
    "0x5de7d8e2": "strike_door_device",
    "0x9cf47ad5": "o_aperture o_rings o_steps",
  },
  venus_portal_2: {
    "0x8f025a50": "phase_dock_defend.o_fallen_door",
    "0x95ea1a17": "pf_door_terminal._object",
    "0xb51c3dae": "soul_coffin_prefab.o_soul_coffin",
    "0xf800f659": "mini_taken_invasion_core.taken_area_fx_object taken_invasion_party[0].taken_area_fx_object taken_invasion_party[1].taken_area_fx_object taken_invasion_party[2].taken_area_fx_object taken_invasion_party[3].taken_area_fx_object",
  },
  venus_portal_2_redux: {
    "0x303a4fc4": "o_taken_area_effect",
    "0x430a25d3": "d_centerpiece d_zerog",
    "0xbe11abb8": "pf_door_terminal._object",
    "0xbf405526": "o_taken_area_effect",
    "0xcdf2d9b1": "phase_dock_defend_redux.o_fallen_door",
    "0xd2503051": "o_taken_area_effect",
  },
  venus_raid_1: {
    "0x13dfffbf": "venus_raid_defense_center.o_vex_block venus_raid_defense_left.o_vex_block venus_raid_defense_right.o_vex_block venus_raid_pit_p1.o_well",
    "0x51804887": "final_pillar.o_vex_block",
    "0x726e51de": "center_switch_pillar.o_altar left_switch_pillar.o_altar right_switch_pillar.o_altar venus_raid_warp_ruins_tower.o_laser venus_raid_warp_ruins_tower.o_tower vex_infinity_portal_gate",
    "0xdaff45ea": "o_obvious_door o_vault_door",
    "0xe815dc7f": "future_pillar.o_altar glass_throne_plane glass_throne_present o_raid_throne_door o_ultra_minotaur_fx past_pillar.o_altar vex_raid_time_gate_future_a._time_gate vex_raid_time_gate_future_b._time_gate vex_raid_time_gate_past_a._time_gate vex_raid_time_gate_past_b._time_gate",
    "0xeca3f46f": "venus_raid_pit_p2.o_well",
  },
};

// Passage objects (teleporters, lifts, warp gates, portals, bridges) and doors the original has at position 1 only, which
// a recording of the original has from the moment the area loads: made when it first does (recorded.mjs). Each row is
// [world, bundle, rows made, rows made and set to position 1].
export const AT_AREA = [
  ["act_cosmo_m6_rasputin", 0x60aa1f18, "", "o_door_minions01 o_door_minions02"],
  ["act_mars_m03_penthouse", 0x338ed9cb, "", "o_dummy_dn_ele_door_ne o_dummy_dn_ele_door_nw o_dummy_dn_ele_door_se o_dummy_dn_ele_door_sw o_dummy_door_low o_dummy_up_ele_door_se"],
  ["act_moon_m5_strength", 0x43f9e8c3, "", "o_gate_blocker o_gate_exit o_gate_intro"],
  ["act_moon_m7_selection", 0x7da1d57c, "", "o_gate_intro o_gate_rush o_gate_selection o_gate_selection_b"],
  ["cosmo_portal_2", 0x5485bb38, "", "o_basement_door01"],
  ["mars_portal_3", 0x66dc83e1, "", "o_door_hypogeum o_door_lowergarden"],
  ["mars_portal_3", 0x8ea7860a, "vex_warp_gate_portal_a_1", ""],
  ["mars_portal_3_com01", 0xd50aa1c1, "vex_warp_gate_portal_a_1", ""],
  ["mission_deja", 0xc1381be8, "teleporter_object", ""],
  ["mission_elevator", 0x9d6d5f70, "specops_ball_elevator_a.o_elevator specops_ball_elevator_b.o_elevator specops_ball_elevator_c.o_elevator", ""],
  ["mission_omen", 0x14d44d70, "pf_gateway.gateway_object", ""],
  ["mission_paradox", 0xed748528, "teleporter_destination_objects[0] teleporter_destination_objects[1] teleporter_destination_objects[2] teleporter_source_object", ""],
  ["mission_topknot", 0x71a2d9c5, "wall_gateway.gateway_object", ""],
  ["mission_topknot", 0xe57d6be6, "tower_gateway.gateway_object tower_gateway1_destination tower_gateway2_destination tower_gateway3_destination tower_gateway_source", ""],
  ["mission_topknot", 0xefe9269e, "bridge00 bridge01 bridge02 bridge03 bridge04", ""],
  ["mission_touchdown", 0x9e7d3c02, "core_gateway.o_core_gateway", ""],
  ["quest_hydrogen", 0xc16fc9ec, "teleporter_object", ""],
  ["strike_reliquary", 0xd420fc29, "", "o_crypt_entrance_door"],
  ["strike_tracker", 0xebdaafc6, "vex_mega_warpgate.warpgate_large_animated", ""],
  ["strike_vampire", 0x26f3186d, "", "o_gate_rush"],
  ["strike_vampire", 0xb4046ff3, "o_teleporter_destination o_teleporter_destination_1 o_teleporter_destination_2 o_teleporter_gravlift o_teleporter_illum o_teleporter_phantom", ""],
  ["venus_portal_1", 0x5de7d8e2, "", "strike_door_device"],
];

// Door rows a script makes and never orders: a recording of the original that runs past the step has them at position 0 only.
// On some of them 1 raises a wall across the way.
export const AT_REST = {
  "act_moon_m1_launchtubes/bundle_43f9e8c0": "o_gate_exit_ketch o_gate_exit o_gate_blocker o_gate_lock01 o_gate_lock02 o_gate_lock03",
  "act_moon_m3_lowercitadel/enc_strength_m3": "o_gate_rush o_gate_intro o_gate_selection o_gate_selection_b",
  "act_moon_m5_strength/enc_strength_m5": "o_gate_rush o_gate_intro o_gate_selection o_gate_selection_b",
  // The recording raises this one (1) at the gate's objective and takes it down again (0) later, at a step nobody knows: raised, it
  // shut the party in (tester's clip, 56578, 27 December 2026).
  "mars_portal_3/enc_lowergarden_portal3": "o_lowergarden_door",
  "mars_portal_3/enc_uppergarden_portal3": "o_door_x1 o_door_x2 o_door_y1 o_door_y2",
};

export const LEFT_OUT = {
  // whole worlds
  worlds: {
    moon_raid_1: "Crota's End is being changed on its own branch",
  },
  // kinds of rows, by name
  names: [
    [/taken.*(fx|effect)|taken_area|_taken_area/, "taken effect that follows a Taken fight; its level is the fight's"],
    [/o_spawn|spawner|wizard_spawn|\.o_fx$|o_ogre_right|spawn_in|shade_spawn|psion_phase_in/, "spawn effect of an enemy wave"],
    [/^pf_event|pf_private_countdown|ring_of_blood|core_blight|^ba_(intro|mid)|^statue_a\./, "public or countdown event our patrol does not run"],
    [/receptacle|interact_object|tower_object/, "carry or lock mechanic, its own script's"],
    [/vestige/, "collectible"],
    [/blight_floor|d_cutter|fire_floor|thermal_vent/, "a hazard the original turns off again"],
    [/_placement[\w\[\]]*\._objects?(\[\d+\])?$|_placement_button\w*\._object/, "state of a console or scan point after a player uses it"],
    [/specops_heart|o_dumpling|^phase_cinematic|lowergarden_cinematic|specops_deadking|^veil$|awoken_escort|o_crota_chant/, "set piece of a film or performance"],
    [/o_vip_target|o_warden/, "arena target or warden object, placed by the arena"],
    [/lure/, "AI lure"],
    [/countdown_device/, "countdown timer"],
  ],
  // single rows
  rows: {
    "on only during one step; whether it then blocks the way is not known": "act_mars_m05_warbase:specops_warbase_key.o_laser",
    "its name says it blocks": "strike_reliquary:device_mind_a_strikeroom_grenade_blocker",
    "a wall raised for one fight and lowered again": "mars_portal_3:o_lowergarden_door mission_paradox:alt_wall_object mission_paradox:wall_object",
    "boss arena mechanism that the original cycles with the fight": "strike_reliquary:o_capacitor_1 strike_reliquary:o_capacitor_2 strike_reliquary:o_capacitor_3 strike_reliquary:o_cover_blind strike_reliquary:o_cover_sliding strike_reliquary:o_cover_stage1 strike_reliquary:o_cover_stage2 strike_reliquary:o_cover_stage3 strike_reliquary:o_shankdoor_boss strike_reliquary:o_shankdoor_coverside strike_reliquary:o_shankdoor_coversniper strike_reliquary:o_shankdoor_floor strike_reliquary:o_shankdoor_trapside strike_reliquary:o_shankdoor_trapsniper",
    "puzzle blocks that cycle on a timer": "mission_paradox:blocks[0].o_block mission_paradox:blocks[1].o_block mission_paradox:blocks[2].o_block mission_paradox:blocks[3].o_block mission_paradox:blocks[4].o_block mission_paradox:blocks[5].o_block mission_paradox:blocks[6].o_block mission_paradox:blocks[7].o_block mission_paradox:fake_blocks[0].o_block mission_paradox:fake_blocks[1].o_block mission_paradox:fake_blocks[2].o_block",
    "ordered as the boss appears; whether on opens it or shuts the party in is not known": "mars_portal_3:o_containment_wall mars_portal_3_com01:o_containment_wall",
    "the script already opens it another way (it deletes it, or opens it through its own helper)": "cosmo_portal_1:o_ghost_scan_cage_cyln cosmo_portal_1:o_ghost_scan_cage_orb mars_portal_1:o_dummy_door3 mars_portal_1_com01:o_dummy_door3 mars_portal_2:o_mesa_gatehouse_door mars_portal_2:o_tank_door mars_portal_2_com01:o_mesa_gatehouse_door mars_portal_2_com01:o_tank_door moon_portal_2:o_gate_lock01 moon_portal_2:o_gate_lock02 moon_portal_2:o_gate_lock03",
    "its own prefab script drives it": "act_mars_m01_valley:scp_specops_overload.o_valley_cable",
    "made at 1 and switched to 0 later: 0 may be the open state, so an order of 1 could shut the way": "act_mars_m06_subway:o_vex_block_network_a act_venus_m01_engineering:o_vex_block_network_a ambient_mars:o_vex_block_network_a mission_darksnow:airfield_door_device mission_darksnow:taken_door_device quest_paper:_object_vex_gate_lobby_main",
    "a vex block recorded at 1 and at 0 in no recording; whether 1 raises it across the way or clears it is not known": "act_venus_m07_northern_tides:o_vex_network_block_a ambient_venus:o_vex_network_block_a mission_traitor:o_vex_network_block_a",
    "a vex block with no 0 in its own recording, but the same block goes back to 0 in other missions, so whether 1 blocks or clears is not known": "act_mars_m01_valley:o_vex_block_network_a act_mars_m05_warbase:o_vex_block_network_a act_mars_m07_lowergarden:o_vex_block_network_a quest_lithium:o_vex_block_network_a",
    "raised one after another as a fight starts and read as armed, a trap": "act_cosmo_m0_highway:o_fallen_tripwire_1 act_cosmo_m0_highway:o_fallen_tripwire_2 act_cosmo_m0_highway:o_fallen_tripwire_3 act_cosmo_m0_highway:o_fallen_tripwire_4 act_cosmo_m0_highway:o_fallen_tripwire_5 act_cosmo_m0_highway:o_fallen_tripwire_6 act_cosmo_m0_highway:o_fallen_tripwire_7",
    "ordered in the same chain as the tripwires, mid-fight; what it does is not known": "act_cosmo_m0_highway:o_floor_grate_2a act_cosmo_m0_highway:o_floor_grate_2b",
    "the throne room's door at the secret chest objective, a reward we do not script": "mission_paradox:throne_chest_phase.door_device",
    "the boss room's centre piece, moved as the boss fight comes; no step of ours is that moment": "venus_portal_2_redux:d_centerpiece",
    "the state of a console while it is used, switched back afterwards": "act_moon_m1_launchtubes:o_device_invis_a act_moon_m1_launchtubes:o_device_invis_b",
    "raised in the fight and lowered about two minutes later; no step of ours is either moment": "strike_reliquary:device_crypt_lights_arenacenter strike_reliquary:device_crypt_pillar_left strike_reliquary:device_crypt_pillar_right",
    "raised between two objectives and set back to 0 at the next one; no step of ours is the first moment": "venus_portal_1:o_aperture venus_portal_1:o_rings venus_portal_1:o_steps",
    "a console's state, set back to 0 later in the fight": "act_cosmo_m6_rasputin:o_rasputin_controls quest_radium:o_rasputin_controls",
    "switched on and back to 0 some five minutes later": "act_mars_m05_warbase:specops_warbase_key.o_cable",
    "switched on mid-fight and off again 84 seconds later": "act_moon_m6_reactor:o_capacitor_b",
    "on it raises a wall across the way, lowered again 84 seconds later; no step of ours is either moment": "mars_portal_3_com01:d_door_x1",
    "shut by the original for the boss; left open, as no order opens it again and the way out is behind it": "mission_deja:boss_door_object",
    "ordered in the secret branch's clear-ketch objective, which we do not script": "mission_deja:entrance_door_device mission_deja:exit_door_device",
    "a console the script runs; a position written before its use is not known to be harmless": "strike_overlord:o_device_control_1 strike_overlord:o_device_control_2 strike_overlord:o_device_control_3 strike_overlord:o_device_control_4 strike_overlord:o_device_control_5 strike_overlord:o_device_control_6",
    "the progress of a scan, driven through partial positions": "act_cosmo_m4_dome_c:o_terminal_invis_device",
    "its script and test keep it uncreated: the reference notes never use it": "act_cosmo_m2_dome_c:o_sparrow_pod_cage",
    "a moving part driven through partial positions": "act_moon_m6_reactor:sp_specops_reactor.o_reactor_core act_moon_m6_reactor:sp_specops_reactor.o_reactor_machine act_venus_m07_northern_tides:phase_northern_tides_boss.pf_boss_pillar.o_altar mars_portal_3:o_vex_block mars_portal_3:o_vex_block_1 mars_portal_3:o_vex_block_audio_1 mars_portal_3:o_vex_block_audio_2 mars_portal_3_com01:o_vex_block mars_portal_3_com01:o_vex_block_1 mars_portal_3_com01:o_vex_block_audio_1 mars_portal_3_com01:o_vex_block_audio_2 mission_paradox:timegate_device pvp_city_defense_carbon:quest_well_of_light00.o_well pvp_city_defense_carbon:quest_well_of_light01.o_well pvp_city_defense_carbon:quest_well_of_light02.o_well pvp_city_defense_carbon:quest_well_of_light03.o_well pvp_city_defense_carbon:quest_well_of_light04.o_well pvp_city_defense_carbon:quest_well_of_light05.o_well pvp_city_defense_carbon:quest_well_of_light06.o_well pvp_city_defense_carbon:quest_well_of_light07.o_well strike_tracker:d_center[0] strike_tracker:d_center[1] strike_tracker:d_wall[0] strike_tracker:d_wall[1] strike_vampire:o_teleporter_illum venus_portal_2:soul_coffin_prefab.o_soul_coffin",
  },
};

// The volume switches of a recording of the original (kill, damage and respawn zones, row kind 30): world, bundle, then
// "row=volume:states" (the volume is beside the row, under the same prefix; states: 1 it was switched on, 0 off). A hand-made
// list like RECORDED: a row missing from it is not checked. Vault of Glass's second group has no name in the content export.
export const ZONES = {
  act_cosmo_m0_highway: {
    "0x992bb471": "cosmo_m0_phase01_breach.tg_m0_gating=sv_m0_gating:10",
  },
  act_moon_m1_launchtubes: {
    "0x7029bd3d": "phase_door_launchtubes.tg_moon_m1_door_so=sv_moon_m1_door_so:10 phase_5_launchtubes.tg_moon_m1_climax_so=sv_moon_m1_climax_so:10 phase_1_accelerator.tg_m1_accel_combat=sv_m1_accel_combat:10",
  },
  act_moon_m3_lowercitadel: {
    "0x952f313e": "phase_strength_b.tg_moon_m3_climax_so=sv_moon_m3_climax_so:10",
  },
  act_moon_m5_strength: {
    "0x916e81ae": "phase_4_strength.tg_moon_m5_climax_so=sv_moon_m5_climax_so:10",
  },
  act_venus_m07_northern_tides: {
    "0xd6817c89": "phase_northern_tides_boss.tg_boss_fight_respawn=sv_boss_fight_respawn:1",
  },
  act_mars_m05_warbase: {
    "0x33ccb0f0": "phase_6_gatehouse.tg_mars_m5_gatehouse_climax_so=sv_mars_m5_gatehouse_climax_so:10 phase_7_5_warbase.tg_mars_m5_climax_1_so=sv_mars_m5_climax_1_so:10 phase_8_warbase.tg_mars_m5_climax_2_so=sv_mars_m5_climax_2_so:10",
  },
  act_venus_m06_ketch: {
    "0x21d6e12f": "phase_ketch_kill_captain.tg_boss_fight_respawn=sv_boss_fight_respawn:1",
  },
  mission_touchdown: {
    "0x9e7d3c02": "ring_of_blood_aod_floor.remove_fire_debuff_toggle=remove_fire_debuff_volume:0 ring_of_blood_aod_floor.fire_floor_back_toggle=fire_floor_back_volume:1 ring_of_blood_aod_floor.fire_floor_left_toggle=fire_floor_left_volume:1 ring_of_blood_aod_floor.fire_floor_right_toggle=fire_floor_right_volume:1 ring_of_blood_aod_floor.fire_floor_middle_toggle=fire_floor_middle_volume:1 ring_of_blood_aod_floor.fire_floor_bottom_toggle=fire_floor_bottom_volume:1 ring_of_blood_aod_floor.safe_area_back_toggle=safe_area_back_volume:0 ring_of_blood_aod_floor.safe_area_left_toggle=safe_area_left_volume:0 ring_of_blood_aod_floor.safe_area_right_toggle=safe_area_right_volume:0 ring_of_blood_aod_floor.safe_area_middle_toggle=safe_area_middle_volume:0 ring_of_blood_aod_floor.safe_area_bottom_toggle=safe_area_bottom_volume:0 ring_of_blood_aod_floor.center_left_toggle=fire_floor_center_left_volume:1 ring_of_blood_aod_floor.center_right_toggle=fire_floor_center_right_volume:1 ring_of_blood_aod_floor.bottom_left_toggle=fire_floor_bottom_left_volume:1 ring_of_blood_aod_floor.bottom_right_toggle=fire_floor_bottom_right_volume:1 ring_of_blood_aod_floor.stairs_left_toggle=fire_floor_stairs_left_volume:1 ring_of_blood_aod_floor.stairs_right_toggle=fire_floor_stairs_right_volume:1 ring_of_blood_aod_floor.top_volume_toggle=fire_floor_top_volume:1",
  },
  moon_raid_1: {
    "0xf8b8a075": "raid1_hellmouth_descent_phase.t_kill_volume=kv_toggleable:10",
  },
  venus_portal_1: {
    "0x9cf47ad5": "tg_strike_boss=sv_strike_boss:1",
  },
  venus_portal_2: {
    "0x8f025a50": "phase_technogod_boss.tg_boss_fight_respawn=sv_boss_fight_respawn:1",
  },
  cosmo_portal_2: {
    "0x74d68dd5": "tg_strike_boss=sv_strike_boss:1",
  },
  strike_vampire: {
    "0xd733da5c": "tg_ketch_lt2=sv_ketch_lt2:10",
  },
  mission_microwave: {
    "0x6bb0c6e1": "floor_low_toggle=floor_low_volume:10 floor_high_toggle=floor_high_volume:10",
  },
  ambient_hiveship: {
    "0xc0b675d3": "ring_of_blood_aod_floor.remove_fire_debuff_toggle=remove_fire_debuff_volume:10 ring_of_blood_aod_floor.fire_floor_back_toggle=fire_floor_back_volume:10 ring_of_blood_aod_floor.fire_floor_left_toggle=fire_floor_left_volume:10 ring_of_blood_aod_floor.fire_floor_right_toggle=fire_floor_right_volume:10 ring_of_blood_aod_floor.fire_floor_middle_toggle=fire_floor_middle_volume:10 ring_of_blood_aod_floor.fire_floor_bottom_toggle=fire_floor_bottom_volume:10 ring_of_blood_aod_floor.safe_area_back_toggle=safe_area_back_volume:0 ring_of_blood_aod_floor.safe_area_left_toggle=safe_area_left_volume:0 ring_of_blood_aod_floor.safe_area_right_toggle=safe_area_right_volume:0 ring_of_blood_aod_floor.safe_area_middle_toggle=safe_area_middle_volume:0 ring_of_blood_aod_floor.safe_area_bottom_toggle=safe_area_bottom_volume:0 ring_of_blood_aod_floor.center_left_toggle=fire_floor_center_left_volume:10 ring_of_blood_aod_floor.center_right_toggle=fire_floor_center_right_volume:10 ring_of_blood_aod_floor.bottom_left_toggle=fire_floor_bottom_left_volume:10 ring_of_blood_aod_floor.bottom_right_toggle=fire_floor_bottom_right_volume:10 ring_of_blood_aod_floor.stairs_left_toggle=fire_floor_stairs_left_volume:10 ring_of_blood_aod_floor.stairs_right_toggle=fire_floor_stairs_right_volume:10 ring_of_blood_aod_floor.top_volume_toggle=fire_floor_top_volume:10 arena_spawn_override_toggle=arena_spawn_override_volume:10 pit_high_spawn_override_toggle=pit_high_spawn_override_volume:10 pit_low_spawn_override_toggle=pit_low_spawn_override_volume:10 dangerous_marked_trigger_toggle=dangerous_marked_trigger_volume:10",
  },
  strike_tracker: {
    "0x9a907e17": "t_kv_stairs=kv_stairs:10 t_kv_10=kv_10:10 t_kv_20=kv_20:10 t_kv_30=kv_30:10 t_kv_40=kv_40:10 t_kv_50=kv_50:10 t_kv_60=kv_60:10 t_kv_70=kv_70:10 t_kv_80=kv_80:10 t_kv_90=kv_90:10 t_kv_100=kv_100:10 t_kv_110=kv_110:10 t_kv_120=kv_120:10 t_kv_130=kv_130:10 t_kv_140=kv_140:10 t_kv_150=kv_150:10 t_kv_160=kv_160:10 t_kv_170=kv_170:10 t_kv_180=kv_180:10 t_kv_190=kv_190:10 t_kv_200=kv_200:10 t_kv_210=kv_210:10 t_kv_220=kv_220:10 t_kv_230=kv_230:10 t_kv_240=kv_240:10 t_kv_250=kv_250:10 t_kv_260=kv_260:10 t_kv_270=kv_270:10 t_kv_center=kv_center:10",
  },
  arena_champion: {
    "0x31c6d538": "phase_prison_main.field_spawn_override_volume_toggle=field_spawn_override_volume:0 phase_prison_treasure_room.ending_volume_toggle=sv_end:1",
  },
  venus_raid_1: {
    "0xdaff45ea": "t_kill_obvious=kill_obvious:10",
  },
  venus_portal_2_redux: {
    "0xcdf2d9b1": "phase_technogod_boss_redux.tg_boss_fight_respawn=sv_boss_fight_respawn:1",
    "0xd2503051": "t_kv_sphere_top=kv_sphere_top:10 t_kv_sphere_mid=kv_sphere_mid:10 t_kv_sphere_low=kv_sphere_low:10 t_kv_sphere_bottom=kv_sphere_bottom:10",
  },
  raid_epiphany: {
    "0x567c32f0": "fire_floor.remove_fire_debuff_toggle=remove_fire_debuff_volume:10 fire_floor.fire_floor_back_toggle=fire_floor_back_volume:10 fire_floor.fire_floor_left_toggle=fire_floor_left_volume:10 fire_floor.fire_floor_right_toggle=fire_floor_right_volume:10 fire_floor.fire_floor_middle_toggle=fire_floor_middle_volume:10 fire_floor.fire_floor_bottom_toggle=fire_floor_bottom_volume:10 fire_floor.safe_area_back_toggle=safe_area_back_volume:0 fire_floor.safe_area_left_toggle=safe_area_left_volume:0 fire_floor.safe_area_right_toggle=safe_area_right_volume:0 fire_floor.safe_area_middle_toggle=safe_area_middle_volume:0 fire_floor.safe_area_bottom_toggle=safe_area_bottom_volume:0 fire_floor.center_left_toggle=fire_floor_center_left_volume:10 fire_floor.center_right_toggle=fire_floor_center_right_volume:10 fire_floor.bottom_left_toggle=fire_floor_bottom_left_volume:10 fire_floor.bottom_right_toggle=fire_floor_bottom_right_volume:10 fire_floor.stairs_left_toggle=fire_floor_stairs_left_volume:10 fire_floor.stairs_right_toggle=fire_floor_stairs_right_volume:10 fire_floor.top_volume_toggle=fire_floor_top_volume:10",
    "0xacae59ea": "control_phase.t_damage_dark=tv_damage_dark:10 control_phase.t_damage_light=tv_damage_light:10",
    "0x3efcf2fc": "toggle_apply_dark=tv_trigger_dark:10 toggle_apply_light=tv_trigger_light:10",
    "0xf8df2296": "t_phylactery_kill_volume=kv_phylactery:10",
  },
};

// What recorded.mjs writes for them, one moment each: world, the file (a number: that phase's mission file; else a bundle's
// script file), the script or method, the line of it the orders follow (none: first), the rows switched on, the rows
// switched off, and, for a method of its own, the phase and line it is called after. A row is bound to its volume where it is
// declared; an order the script already has is not written twice. The moment of ours that stands for the recorded one is ours.
const kv = (from, to) => Array.from({ length: (to - from) / 10 + 1 }, (_, i) => `t_kv_${from + i * 10}`).join(" ");
const under = (prefix, names) => names.split(" ").map((n) => `${prefix}.${n}`).join(" ");
const toggles = (prefix, names) => under(prefix, names.split(" ").map((n) => `${n}_toggle`).join(" "));
const FLOORS = "fire_floor_back fire_floor_left fire_floor_right fire_floor_middle fire_floor_bottom center_left center_right bottom_left bottom_right stairs_left stairs_right top_volume";
const SAFE = "safe_area_back safe_area_left safe_area_right safe_area_middle safe_area_bottom";
const PRISON = "phase_prison_treasure_room.ending_volume_toggle";

export const ZONE_SITES = [
  ["act_cosmo_m0_highway", 3, "main", "obj_investigate_wall.finish()", "cosmo_m0_phase01_breach.tg_m0_gating", ""],
  ["act_cosmo_m0_highway", 3, "main", "obj_get_weapon.finish()", "", "cosmo_m0_phase01_breach.tg_m0_gating"],
  ["act_moon_m1_launchtubes", 2, "main", undefined, "phase_1_accelerator.tg_m1_accel_combat", ""],
  ["act_moon_m1_launchtubes", 7, "main", undefined, "phase_door_launchtubes.tg_moon_m1_door_so", ""],
  ["act_moon_m1_launchtubes", 8, "main", undefined, "phase_5_launchtubes.tg_moon_m1_climax_so", ""],
  ["act_moon_m3_lowercitadel", 4, "main", undefined, "phase_strength_b.tg_moon_m3_climax_so", ""],
  ["act_moon_m5_strength", 7, "main", undefined, "phase_4_strength.tg_moon_m5_climax_so", ""],
  ["act_venus_m07_northern_tides", 4, "main", "enc_north_tides_m07.begin_boss()", "phase_northern_tides_boss.tg_boss_fight_respawn", ""],
  ["act_mars_m05_warbase", 5, "main", undefined, "phase_6_gatehouse.tg_mars_m5_gatehouse_climax_so", ""],
  ["act_mars_m05_warbase", 5, "main", "pf_objective_button_door.finish()", "", "phase_6_gatehouse.tg_mars_m5_gatehouse_climax_so"],
  ["act_mars_m05_warbase", 7, "main", undefined, "phase_7_5_warbase.tg_mars_m5_climax_1_so", ""],
  ["act_mars_m05_warbase", 7, "main", "pf_gen_obj_clear.finish()", "", "phase_7_5_warbase.tg_mars_m5_climax_1_so"],
  ["act_mars_m05_warbase", 8, "main", undefined, "phase_8_warbase.tg_mars_m5_climax_2_so", ""],
  ["act_mars_m05_warbase", 8, "main", "pf_objective_button_c.finish()", "", "phase_8_warbase.tg_mars_m5_climax_2_so"],
  ["act_venus_m06_ketch", 4, "main", "sleep_until(enc_ketch_m06.captain_placed())", "phase_ketch_kill_captain.tg_boss_fight_respawn", ""],
  ["venus_portal_1", "enc_ruins_strike1", "zones_boss", undefined, "tg_strike_boss", "", [4, "enc_ruins_strike1.begin_ledge()"]],
  ["venus_portal_2", 7, "main", undefined, "phase_technogod_boss.tg_boss_fight_respawn", ""],
  ["cosmo_portal_2", "enc_dome_hive_portal2", "zones_boss", undefined, "tg_strike_boss", "", [7, "enc_dome_hive_portal2.begin_boss()"]],
  ["strike_vampire", "bundle_d733da5c", "sc_bowl", undefined, "", "tg_ketch_lt2"],
  ["strike_vampire", "bundle_d733da5c", "sc_bowl", "sleep_until(pt_tube.is_triggered())", "tg_ketch_lt2", ""],
  ["strike_tracker", "strike_tracker_tracker", "zones_arena", undefined, "", kv(10, 270), [5, "strike_tracker_tracker.show_arena()"]],
  ["strike_tracker", "strike_tracker_tracker", "zones_pickup", undefined, "", "t_kv_center", [5, "sleep_until(pf_carry_initial.used())"]],
  ["strike_tracker", "strike_tracker_tracker", "zones_end", undefined, "", "t_kv_stairs", [5, "sleep_until(strike_tracker_tracker.boss_cleared())"]],
  ["arena_champion", 2, "main", undefined, "", "phase_prison_main.field_spawn_override_volume_toggle"],
  ["arena_champion", 3, "main", undefined, PRISON, ""],
  ["venus_portal_2_redux", 7, "main", undefined, "phase_technogod_boss_redux.tg_boss_fight_respawn", ""],
  ["venus_portal_2_redux", "enc_technogod_portal2_redux", "zones_end", undefined, "", "t_kv_sphere_top t_kv_sphere_mid t_kv_sphere_low t_kv_sphere_bottom", [7, "sleep_until(enc_technogod_portal2_redux.taken_boss_dead())"]],
  ["mission_touchdown", "bundle_9e7d3c02", "begin_core", "ring_of_blood_aod_floor.raise_floor()", "", toggles("ring_of_blood_aod_floor", `remove_fire_debuff ${SAFE}`)],
  ["ambient_hiveship", "bundle_c0b675d3", "sc_recorded", undefined, "", `${toggles("ring_of_blood_aod_floor", `remove_fire_debuff ${SAFE}`)} arena_spawn_override_toggle pit_high_spawn_override_toggle pit_low_spawn_override_toggle`],
];

// A boss's entrance: the one-step command (scripted_sequence) a recording of the original gives him once he is there.
// [world, script file, script, our step after which he is there, member, sequence, seconds after that step]
export const ENTRANCES = [
  // the original orders it when the fight begins (two runs, 111 and 173 s after it made him); ours makes him then
  ["act_venus_m06_ketch", "enc_ketch_m06", "sc_throne", "place_squads([sq_throne_captain, sq_captain_dreg01, sq_captain_dreg02, sq_captain_shanks01, sq_captain_shanks02, sq_captain_vandals], [])", "sq_throne_captain__captain", "0xAC48BEB4", 0.5],
  // one run: 6.75 s after she is placed, with her laugh
  ["cosmo_portal_2", "enc_dome_hive_portal2", "sc_boss", "place_group([sq_bossbattle_boss01])", "sq_bossbattle_boss01__wizard01", "0xC1D2964B", 6.75],
];

// Why a recorded switch is not ordered: reason -> "world:row:state".
const at = (world, names, state) => names.split(" ").map((n) => `${world}:${n}:${state}`).join(" ");
export const ZONE_LEFT_OUT = {
  "moving kill zones, swept in time with the lasers: a mechanic our script does not run": at("strike_tracker", kv(10, 270), 1),
  "on when the party arrives, but whether somebody can then stand in it is not known": [
    at("strike_tracker", "t_kv_stairs t_kv_center", 1),
    at("venus_portal_2_redux", "t_kv_sphere_top t_kv_sphere_mid t_kv_sphere_low t_kv_sphere_bottom", 1),
  ].join(" "),
  "a fire floor the party walks on, whose cycle no script of ours runs": [
    at("mission_touchdown", toggles("ring_of_blood_aod_floor", FLOORS), 1),
    at("ambient_hiveship", toggles("ring_of_blood_aod_floor", FLOORS), 1),
    at("ambient_hiveship", toggles("ring_of_blood_aod_floor", FLOORS), 0),
  ].join(" "),
  "cycles with the thermal vents, which our script does not run, and is not ordered when the party arrives": [
    at("mission_microwave", "floor_low_toggle floor_high_toggle", 1),
    at("mission_microwave", "floor_low_toggle floor_high_toggle", 0),
  ].join(" "),
  "switched by the original's public event, which our patrol does not run": [
    at("ambient_hiveship", "ring_of_blood_aod_floor.remove_fire_debuff_toggle arena_spawn_override_toggle pit_high_spawn_override_toggle pit_low_spawn_override_toggle", 1),
    at("ambient_hiveship", "dangerous_marked_trigger_toggle", 1),
    at("ambient_hiveship", "dangerous_marked_trigger_toggle", 0),
  ].join(" "),
};
