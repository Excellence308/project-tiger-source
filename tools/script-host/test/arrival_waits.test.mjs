// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// No activity (strike, raid, story, quest) waits only for a spot when the party may already be past it: the wait also takes entered() of
// an encounter whose bundle only a later area past the spot loads (tools/strike-gen/arrival.mjs). The walk (arrival_walk.mjs) finds every
// spot wait in the main() of every phase script (not the waits inside the encounter .es files), so a new one without a way on fails unless it is listed here with why. Offline: nothing here says it works
// in game.
//
// A wait whose trigger volume does not hold the waypoint its objective shows cannot wait for ever: it is bounded (sleep_until_timeout).
// That comparison was made by hand from the volume and waypoint positions; 160 bare spot waits had no volume it could resolve.

import assert from "node:assert/strict";
import { readdirSync, readFileSync } from "node:fs";
import { join } from "node:path";
import { describe, it } from "node:test";
import { findBullshcript, loadBullshcript } from "../src/bullshcript.mjs";
import { IncidentTable } from "../src/incidents.mjs";
import { ScriptSet, synthesiseLifetimeBinders } from "../src/scripts.mjs";
import { ActivitySession, bundlesPathFor, readBundlesFile } from "../src/session.mjs";
import { FIGHTS, SITES, SPOT_IN } from "../tools/strike-gen/arrival.mjs";
import { SCRIPTS, fightWaits, fnv, phasesOf, worlds } from "./arrival_walk.mjs";

const skip = !bundlesPathFor("moon_raid_1") ? "no content export (set D1_BUNDLES_DIR)" : false;
if (skip) console.log(`# arrival_waits skipped: ${skip}`);

// Left as they are: why, then per world "phase spot, phase spot". A spot is named by the trigger or predicate the wait asks.
const LEFT = [
  ["a fight, console or other step follows the wait in this phase: a later area must not stand in for the walk to it", {
    act_cosmo_m0_5_hangar: "2 obj_m0_5_goto_hangar",
    act_cosmo_m4_dome_c: "1 obj_m4_o1a",
    act_mars_m01_valley: "4 sp_objective_goto",
    act_mars_m03_penthouse: "7 pt_penthouse_major_spawn",
    act_mars_m05_warbase: "5 pf_trigger_wall, 7 pf_trigger_ascend",
    act_mars_m07_lowergarden: "2 sp_objective_goto, 5 sp_objective_goto, 5 sp_objective_heart_goto, 8 pt_boss",
    act_moon_m1_launchtubes: "2 bundle_2495f541.objective_volume_reached(), 2 bundle_2495f541.accelerator_entered(), 8 pf_trigger_ghost",
    act_moon_m3_lowercitadel: "2 pf_obj_ultra_trigger, 3 pf_objective_goto",
    act_moon_m4_uppercitadel: "2 pf_objective_hellmouth_henge_goto, 4 pf_objective_uppercitadel_trigger",
    act_moon_m6_reactor: "2 sp_objective_goto, 4 sp_objective_goto",
    act_moon_m7_selection: "4 pt_crota",
    act_venus_m02_southern_tides: "3 southern_tides_objective01, 4 pt_dome",
    act_venus_m06_ketch: "2 pt_goto_dock",
    arena_champion: "2 airlock_player_monitor",
    cosmo_portal_1: "6 obj_s1_phase05_m1",
    cosmo_portal_2: "2 pt_md_10_40, 2 pt_cue3_start, 2 pt_objective_start01, 3 pt_dialog_70, 6 enc_dome_hive_portal2.arrived(), 6 obj_r1_s2_strike2_phase05_m1, 7 pt_awaken_boss01",
    mars_portal_1: "4 pt_mars_portal1_dialogue07, 7 pt_courtyard_entrance01, 7 pt_courtyard_objectives",
    mars_portal_1_com01: "4 pt_mars_portal1_dialogue07, 7 pt_courtyard_entrance01, 7 pt_courtyard_objectives",
    mars_portal_2: "3 pt_phalanx_objective, 6 enc_tank_portal2.in_repair()",
    mars_portal_2_com01: "3 pt_phalanx_objective, 3 pt_cabal_outpost, 6 enc_tank_portal2_com01.in_repair()",
    mission_elevator: "2 goto_ball, 2 goto_bridge",
    mission_fireworks: "1 pt_approach, 2 pt_locate",
    mission_hound: "4 bunker_go_to_gun_obj, 5 trenches_go_to_exterior_obj",
    mission_marathon_warlock: "1 pm_meditate_volume_1, 1 pm_meditate_volume_2, 1 pm_meditate_volume_3",
    mission_memory: "3 pt_breach_room, 3 pt_breach_blood, 3 pt_breach_bosstrigger, 5 pt_rail",
    mission_microwave: "2 arena_trigger, 3 lure_trigger",
    mission_mutt: "6 mutt_tomb_enter_chamber_trigger_objective",
    mission_omen: "5 pt_gate",
    mission_pug: "2 pt_gondola_approach, 5 obj_sepiks_investigate",
    mission_pursuit: "1 pike_trigger_volume_objective, 1 pool_trigger_volume_objective, 2 skolas_trigger_volume_objective, 2 summit_trigger_volume_objective",
    mission_research: "1 pt_ambush, 2 pt_bomb1",
    mission_souvenir: "2 interior_trigger+bridge_trigger",
    mission_toaster: "2 goto_volume_hold",
    mission_word: "2 pt_tanker_skrimish, 3 pt_goto_dock, 4 pt_near_crate, 5 pt_fortress, 5 pt_near_lab",
    moon_portal_2: "1 pf_tv_uppercitadel_entrance, 1 pf_tv_objective_entrance",
    quest_bonzo_dlc01: "2 pt_grotto",
    quest_infidel: "3 cliff_trigger_volume_objective",
    quest_nightcrawler: "1 turret_trigger_volume_objective, 2 ledge_trigger_volume_objective",
    quest_peekaboo: "3 quarantine_trigger",
    quest_rock: "4 pm_apex",
    quest_safari: "3 vault_trigger_volume_objective+trough_trigger_volume_objective",
    raid_epiphany: "3 pm_door_to_control+pm_quarantine_control, 3 pm_quarantine_control, 8 pt_quarantine_traps",
    strike_dolphin_dlc03: "2 pt_md_10_40, 2 pt_cue3_start, 2 pt_objective_start01, 3 pt_dialog_70, 7 obj_r1_s2_strike2_phase05_m1, 8 pt_awaken_boss01",
    strike_kingpin: "3 pf_obj_goto_lowercitadel, 4 pf_obj_goto_wisdom",
    strike_lobster: "1 pt_engineering_entrance01, 4 trigger_volume_ruins",
    strike_overlord: "3 pt_tank, 6 pt_open_arena",
    strike_oyster: "2 pt_to_moonthrone",
    strike_pandora: "6 pt_bridge01, 7 pt_descended_into_pit01",
    strike_reliquary: "4 pt_dialog_roomentry",
    strike_starfish: "2 pt_wake_trash01, 6 obj_s1_phase05_m1",
    strike_tracker: "2 pf_find_charge, 5 strike_tracker_tracker.revealed()",
    strike_turtle_dlc03: "1 pf_tv_uppercitadel_entrance, 1 pt_spawn_gate_guards, 1 pf_tv_objective_entrance, 4 pf_tv_wormway_entrance, 5 pt_chamber_entrance01, 5 pt_loadboss01",
    strike_vampire: "2 pt_to_moonthrone+bundle_b4046ff3.ketch_reached(), 3 eye_trigger_volume_objective, 4 bay_trigger_volume_objective, 6 depot_trigger_volume_objective",
    venus_portal_1: "1 engineering_bubble_objective, 4 trigger_volume_ruins",
    venus_portal_2: "7 enc_technogod_portal2.at_coffin()",
    venus_portal_2_redux: "7 enc_technogod_portal2_redux.at_coffin()",
  }],
  ["no area past the spot (the last one of an activity included) loads a bundle that proves it: one no earlier phase loads and the party's scripts have not already reached", {
    act_cosmo_m4_dome_c: "4 obj_m4_finish",
    act_cosmo_m6_rasputin: "2 sp_objective_goto_terminal",
    act_mars_m03_penthouse: "5 pf_objective_penthouse_goto, 6 pf_objective_penthouse_trigger",
    act_mars_m05_warbase: "6 pf_objective_goto",
    act_moon_m1_launchtubes: "5 pt_guardian_down, 7 bundle_43f9e8c0.court_interior_reached()",
    act_moon_m4_uppercitadel: "3 pf_objective_uppercitadel_goto",
    act_moon_m5_strength: "5 pf_objective_goto, 6 pf_obj_ritual_trigger",
    act_moon_m7_selection: "2 sp_objective_goto, 3 sp_objective_goto",
    act_venus_m01_engineering: "3 pt_entrance",
    act_venus_m02_southern_tides: "2 southern_tides_objective, 4 pf_po_return",
    act_venus_m06_ketch: "3 pt_goto_throne",
    act_venus_m07_northern_tides: "3 pt_top_stairs",
    cosmo_portal_2: "6 enc_dome_hive_portal2.in_boss_arena()",
    mars_portal_2: "5 pf_obj_tank_goto",
    mars_portal_2_com01: "5 pf_obj_tank_goto",
    mission_darksnow: "5 goto_airfield_trigger_volume_objective, 6 ship_fly_in_trigger, 6 exfil_trigger_volume_objective",
    mission_deja: "7 destination_trigger, 8 launchtubes_trigger, 9 destination_trigger, 10 destination_trigger",
    mission_destroyer: "1 goto_bubble_block, 3 goto_carry",
    mission_elevator: "3 goto_boss_trigger_volume_objective",
    mission_marathon_titan: "1 pm_enter_forge",
    mission_marathon_warlock: "2 pm_cutscene_trigger",
    mission_microwave: "1 base_trigger",
    mission_mutt: "5 mutt_tomb_enter_elevator_trigger_objective",
    mission_omen: "4 bundle_14d44d70.retreat_started(), 5 pt_enter_gate",
    mission_pitbull: "3 pitbull_atrium_drop_down_objective",
    mission_pug: "3 obj_escape_gondola, 4 obj_ascend_mountain",
    mission_pursuit: "3 ledge_trigger_volume_objective",
    mission_rook: "1 objective_goto_block",
    mission_souvenir: "2 bridge_trigger, 2 end_trigger, 3 end_trigger",
    mission_toaster: "3 goto_volume_deck",
    mission_topknot: "7 goto_volume_orb",
    mission_touchdown: "4 investigate_cabal",
    mission_traitor: "3 pf_ascend_tower, 3 pf_cross_chasm, 4 pf_find_boss",
    mission_turing: "2 goto_mind_a, 3 goto_checkpoint, 4 goto_door_charge, 6 goto_elevator",
    mission_word: "5 bundle_7af7ed6c.hideout_reached()",
    moon_raid_1: "3 pt_raid1_lens_bridge_complete, 4 pt_raid1_lens_hall_complete",
    quest_bonzo_dlc01: "1 pf_goto_grotto",
    quest_scissors: "2 pf_obj_northerntides_goto, 3 pf_obj_northerntides_tvo",
    quest_screw_dlc01: "1 pf_goto_temple",
    raid_epiphany: "8 pm_door_to_scepter_complete",
    raid_promise: "9 pt_boss_start",
    strike_kingpin: "5 pf_obj_goto_reactor, 6 pf_obj_goto_boss",
    strike_oath: "4 pm_silo, 5 pt_oath_locked_boss",
    strike_pandora: "5 pf_goto_cell, 6 pt_enter_bosspit",
    strike_reliquary: "4 goto_mind_a",
    venus_raid_1: "7 enc_raid_blocks.at_the_edge(), 8 pm_chasm_end",
  }],
  ["the spot's name puts it at or inside the edge of the area that would prove arrival: not shown to lie before it", {
    quest_catalyst: "2 tower_trigger+bundle_c6348bb7.platform_reached()",
    quest_sightline: "2 command_trigger+end_trigger",
    moon_portal_2: "4 pf_tv_wormway_entrance",
    strike_overlord: "5 pf_enter_crux",
  }],
  ["a node capture that opens the way onward: a step to do, not a spot passed by", {
    mission_touchdown: "3 view_trigger+fallback_trigger",
  }],
  ["the tram leaves only with a passenger: arriving elsewhere must not send it off", { mission_pug: "2 pt_gondola" }],
];
const LEFT_OUT = new Set(LEFT.flatMap(([, list]) => Object.entries(list).flatMap(([world, keys]) => keys.split(", ").map((k) => `${world} ${k}`))));

// Waits on a fight, console or flag left as they are: why, then per world "phase what, phase what". Raids and the Prison of Elders are
// left out whole: their encounters are gates.
const GATED = ["raid_epiphany", "raid_promise", "moon_raid_1", "venus_raid_1", "arena_champion"];
const HELD = [
  ["a boss or named target: its death is a step of its own", {
    act_moon_m6_reactor: "2 baron_dead",
    cosmo_portal_1: "5 tank_cleared",
    mars_portal_1: "2 first_cleared, 4 second_cleared, 6 penthouse_cleared",
    mars_portal_1_com01: "2 first_cleared, 4 second_cleared, 6 penthouse_cleared",
    mars_portal_2: "4 arena_cleared",
    mars_portal_2_com01: "3 push_cleared, 4 arena_cleared, 4 arena_boss_dead",
    mars_portal_3: "3 cyclops_dead",
    mars_portal_3_com01: "1 taken_boss_cleared, 3 cyclops_dead, 3 interior_cleared",
    mission_darksnow: "4 knight_arrived, 4 knight_dead",
    mission_deja: "3 boss_cleared",
    mission_memory: "2 boss_cleared, 3 fake_cleared, 4 ambush_cleared",
    mission_pursuit: "1 is_tank_done",
    mission_word: "2 miniboss_cleared",
    quest_hydrogen: "2 attack_cleared",
    quest_oxygen: "2 attack_cleared",
    quest_sightline: "1 boss_cleared",
    strike_kingpin: "2 goliath_dead, 2 boss_dead",
    strike_oath: "3 midboss_cleared",
    strike_overlord: "3 tank_dead",
    strike_oyster: "2 boss_cleared",
    strike_starfish: "3 objective_cleared, 5 blast_cleared",
    strike_tracker: "3 approach_cleared",
    strike_turtle_dlc03: "2 boss_cleared, 3 lower_cleared",
  }],
  ["a hard-wipe room", { act_moon_m3_lowercitadel: "2 arena_cleared" }],
  ["way closed: the script opens a door, lift or barrier on the way only after this wait, or after a later one of the phase", {
    act_mars_m01_valley: "2 vent_used, 2 garage_opened",
    act_mars_m05_warbase: "5 waves_cleared, 5 used, 5 ambush_door_opened",
    act_mars_m07_lowergarden: "4 upper_cleared",
    act_venus_m05_vault: "2 cleared, 2 used",
    mars_portal_1_com01: "4 turrets_cleared",
    mars_portal_3: "1 lower_cleared",
    mission_pursuit: "2 is_skolas_fled, 2 is_summit_cleared",
    mission_topknot: "2 assault_cleared",
    mission_traitor: "2 is_vanguard_cleared, 2 elevator_used, 2 is_lift_up",
    moon_portal_2: "1 door_used",
    strike_kingpin: "2 used, 2 floor_cleared, 2 scan_cleared",
    strike_oyster: "2 throne_cleared",
    strike_pandora: "3 one_used, 3 used, 3 door_cleared",
    strike_reliquary: "3 door_used",
    strike_tracker: "2 charge_taken, 2 first_delivered, 2 delivered",
    venus_portal_2: "4 terminal_used, 4 defend_cleared",
    venus_portal_2_redux: "4 terminal_used, 4 defend_cleared",
  }],
];
const HELD_OUT = new Set(HELD.flatMap(([, list]) => Object.entries(list).flatMap(([world, keys]) => keys.split(", ").map((k) => `${world} ${k}`))));

// Seen in no recording and in none of our server logs, though the export gives them a volume.
const NEVER_FIRED = new Set(["cosmo_portal_2 pt_dialog_30", "cosmo_portal_2 pt_strike2_phase04",
  "strike_dolphin_dlc03 pt_dialog_30", "strike_dolphin_dlc03 pt_strike2_phase04"]);

describe("no phase waits only on a trigger nothing shows firing", { skip }, () => {
  it("a bare wait is on a player trigger with a volume or a location of its own, or a marker in a recording", () => {
    const sequences = join(SCRIPTS, "../../fixtures/56578/activities/sequences");
    const marked = new Set(readdirSync(sequences).filter((f) => f.endsWith(".json")).flatMap((f) => (JSON.parse(readFileSync(join(sequences, f), "utf8")).markers ?? []).map((m) => m.trigger)));
    const bad = [];
    for (const world of worlds.filter((w) => bundlesPathFor(w))) {
      const { bundles } = readBundlesFile(bundlesPathFor(world));
      const rows = bundles.flatMap((b) => b.rows.map((r) => ({ ...r, group: `0x${(Number(b.bundle) >>> 0).toString(16).padStart(8, "0")}` })));
      for (const { mission, phase } of phasesOf(world)) {
        for (const [, name] of mission.matchAll(/^\s*sleep_until\((\w+)\.is_triggered\(\)\)/gm)) {
          const declared = new RegExp(`^player_trigger ${name}(?: bind\\((\\w+)\\))?`, "m").exec(mission);
          if (!declared) continue;
          const named = (row, what) => row.name === what || row.name.endsWith(`.${what}`);
          const volume = declared[1] && rows.some((r) => r.typeId === 58 && named(r, declared[1]));
          const seen = rows.some((r) => r.typeId === 29 && named(r, name) && marked.has(`${r.group}/29/${r.typeIndex}`));
          if (NEVER_FIRED.has(`${world} ${name}`) || (!volume && !seen && !mission.includes(`${name}.import_only_bind(`))) bad.push(`${world} ${phase} ${name}`);
        }
      }
    }
    assert.deepEqual(bad, []);
  });

  it("The Will of Crota's last dome C phase also goes on once the party is in the Hive dome", () => {
    for (const [world, phase] of [["cosmo_portal_2", 5], ["strike_dolphin_dlc03", 6]]) {
      const { mission } = phasesOf(world).find((p) => p.phase === phase);
      const waits = mission.split(/\r?\n/).filter((l) => /^\s*sleep_until.*(pt_dialog_30|pt_strike2_phase04|end_cleared)/.test(l));
      assert.equal(waits.length, 3, world);
      for (const l of waits) assert.match(l, /dome_hive\w*\.entered\(\)/, `${world}: ${l.trim()}`);
    }
  });
});

describe("a party that left a fight behind is not held by it", { skip }, () => {
  it("every wait on a fight, console or flag of an area also ends once all have passed to a later area, or is listed with why not", () => {
    const missing = [];
    const used = new Set();
    let covered = 0;
    for (const world of worlds) {
      if (GATED.includes(world)) continue;
      for (const phase of phasesOf(world)) {
        for (const wait of fightWaits(phase)) {
          const key = `${world} ${phase.phase} ${wait.key}`;
          // a wait with a trigger of a later area of its own (strike_oyster) has its way on
          if (wait.areas.length) covered += 1;
          else if (HELD_OUT.has(key)) used.add(key);
          else missing.push(`${key}: ${wait.cond} (${wait.proof.join(", ")} would prove arrival)`);
        }
      }
    }
    assert.deepEqual(missing, []);
    assert.deepEqual([...HELD_OUT].filter((k) => !used.has(k)), [], "a place left out is gone or covered");
    assert.ok(covered > 100, `covered ${covered}`);
  });

  it("asks an encounter whose area is new at that wait, and answers by its bundle", () => {
    const phases = new Map();
    for (const [world, number, enc, , ...waits] of FIGHTS) {
      if (!phases.has(world)) phases.set(world, phasesOf(world));
      const phase = phases.get(world).find((p) => p.phase === number);
      for (const wait of waits) {
        const at = phase.lines.flatMap((l, k) => (l.startsWith("sleep_until(") && l.includes(wait) ? [k] : []));
        assert.ok(at.length, `${world} phase ${number}: ${wait}`);
        for (const k of at) assert.ok(phase.proofs[k].proof.includes(enc) && phase.lines[k].includes(`${enc}.passed()`), `${world} phase ${number}: ${enc} at ${phase.lines[k]}`);
      }
      assert.match(phase.own.get(enc).text, /def passed\(\):\r?\n {4}return [\w.[\]]+\.area_passed\(\)/, `${world} ${enc}`);
    }
  });
});

// A Strange Mind's bridge in a fireteam: the host's `bundles` are every player's area, its `passed` those all are in or beyond.
describe("a fight that one player of a fireteam ran past", { skip: skip || (!findBullshcript() && "no built BullShcript checkout") }, () => {
  async function paradox() {
    const bs = await loadBullshcript();
    const file = bundlesPathFor("mission_paradox");
    const bundles = readBundlesFile(file);
    const { slices } = JSON.parse(readFileSync(file, "utf8"));
    const { scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, "mission_paradox")), bundles);
    const session = await ActivitySession.create({ activity: "mission_paradox", bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex: 2, scripts });
    const phases = [];
    const send = (msg) => phases.push(...session.handle(msg).filter((m) => m.type === "phase").map((m) => m.name));
    const run = (seconds) => { for (let i = 0; i < seconds * 10; i++) send({ type: "tick", now: session.ticks + 1 }); };
    const of = (...sets) => [...new Set(sets.flatMap((set) => slices.find((s) => s.slice_set === set).bundles))];
    const at = (here, passed = here) => send({ type: "active_bundles", bundles: of(...here), passed: of(...passed) });
    at([128]);
    send({ type: "start" });
    send({ type: "player_spawned", key: "0" });
    run(10);
    assert.ok(!phases.includes("pit_chase_phase"), `the bridge does not hold: ${phases}`);
    return { at, run, phases };
  }

  it("goes on while one is still in it, and ends when all have passed", async () => {
    const { at, run, phases } = await paradox();
    at([136, 128], [128]); // one walks on, the other stays on the bridge
    run(30);
    assert.ok(!phases.includes("pit_chase_phase"), `the door shut on the fight: ${phases}`);
    at([136], [128, 136]); // the other follows
    run(20);
    assert.ok(phases.includes("pit_chase_phase"), `${phases}`);
  });

  // A looks into the pit and goes back, then B walks in: both have been there, and A still fights on the bridge.
  it("goes on after one has looked in and come back, though the other then walks in", async () => {
    const { at, run, phases } = await paradox();
    at([136, 128], [128]);
    run(2);
    at([128], [128]);
    run(2);
    at([136, 128], [128]); // the host's passed: A is not beyond the bridge
    run(30);
    assert.ok(!phases.includes("pit_chase_phase"), `the door shut on the fight: ${phases}`);
    at([136], [128, 136]); // A goes in again
    run(20);
    assert.ok(phases.includes("pit_chase_phase"), `${phases}`);
  });

  it("ends for the one ahead when the others leave the activity", async () => {
    const { at, run, phases } = await paradox();
    at([136, 128], [128]);
    run(10);
    at([136], [128, 136]); // the host's message once only the one ahead is present
    run(20);
    assert.ok(phases.includes("pit_chase_phase"), `${phases}`);
  });
});

// The Wretched Eye as a player met it: the bridge's last reinforcements are placed as the party walks on into the bunker.
describe("The Wretched Eye's bridge", { skip: skip || (!findBullshcript() && "no built BullShcript checkout") }, () => {
  async function bridge() {
    const bs = await loadBullshcript();
    const file = bundlesPathFor("strike_oath");
    const bundles = readBundlesFile(file);
    const { slices } = JSON.parse(readFileSync(file, "utf8"));
    const rows = bundles.bundles.flatMap((b) => b.rows.map((r) => ({ ...r, bundle: b.bundle })));
    const row = (name) => rows.find((r) => r.name === name) ?? rows.find((r) => r.name.endsWith(`.${name}`));
    const { scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, "strike_oath")), bundles);
    const session = await ActivitySession.create({ activity: "strike_oath", bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex: 0, scripts });
    const phases = [];
    const lines = [];
    const send = (msg) => {
      for (const m of session.handle(msg)) {
        if (m.type === "phase") phases.push(m.name);
        else if (m.type === "log") lines.push(m.message ?? m.text);
      }
    };
    const run = (seconds) => { for (let i = 0; i < seconds * 10; i++) send({ type: "tick", now: session.ticks + 1 }); };
    const at = (set) => send({ type: "active_bundles", bundles: slices.find((s) => s.slice_set === set).bundles });
    const item = (name) => ({ bundle: row(name).bundle, type_index: row(name).typeIndex });
    const kill = (...names) => {
      for (const name of names) send({ type: "squad_alive", ...item(name), count: 1 });
      run(2);
      for (const name of names) send({ type: "squad_alive", ...item(name), count: 0 });
      run(8);
    };
    at(24);
    send({ type: "start" });
    send({ type: "player_spawned", key: "0" });
    run(10);
    kill("sq_oath_bridge_land", ...[0, 1, 2, 3].map((i) => `sq_oath_bridgedef[${i}]`), "sq_oath_bridgeatk[0]", "sq_oath_bridgeatk[1]");
    send({ type: "trigger", ...item("pt_reinforce") });
    run(2);
    return { send, run, at, item, kill, phases };
  }
  const reinforcements = [0, 1, 2].map((i) => `sq_oath_bridgereinf[${i}]`);

  it("starts the bunker for a party that walked in before the reinforcements were reported", async () => {
    const { run, at, phases } = await bridge();
    assert.ok(!phases.includes("phase_hubbunker"), `${phases}`);
    at(32);
    run(15); // well short of the 60 s after which a squad never reported is carried on
    assert.ok(phases.includes("phase_hubbunker"), `${phases}`);
    assert.equal(phases.filter((p) => p === "phase_hubbunker").length, 1);
  });

  it("is unchanged for a party that stays and fights", async () => {
    const { send, run, item, kill, phases } = await bridge();
    run(30);
    assert.ok(!phases.includes("phase_hubbunker"), `${phases}`);
    kill(...reinforcements);
    send({ type: "trigger", ...item("pt_talkytalky") });
    run(15);
    assert.ok(phases.includes("phase_hubbunker"), `${phases}`);
  });

  it("counts the 60 s on for a party that comes back", async () => {
    const { send, run, at, item, phases } = await bridge();
    at(40); // away, and in no later area: the bridge's scripts stand still
    run(120);
    at(24);
    run(30);
    send({ type: "trigger", ...item("pt_talkytalky") });
    run(5);
    assert.ok(!phases.includes("phase_hubbunker"), `carried on too soon: ${phases}`);
    run(60);
    send({ type: "trigger", ...item("pt_talkytalky") });
    run(5);
    assert.ok(phases.includes("phase_hubbunker"), `${phases}`);
  });
});

describe("a party already past a spot is not held by it", { skip }, () => {
  it("every spot wait also takes a later area's arrival, or is listed with why not", () => {
    const missing = [];
    const used = new Set();
    let seen = 0;
    for (const world of worlds) {
      for (const phase of phasesOf(world)) {
        for (const wait of phase.waits) {
          seen += 1;
          const key = `${world} ${phase.phase} ${wait.key}`;
          const areas = [...wait.cond.matchAll(/(\w+)\.entered\(\)/g)].map((m) => m[1]);
          // an area that counts: one past the spot (phasesOf() reads SPOT_IN)
          for (const enc of areas) if (!phase.proof.includes(enc)) missing.push(`${key}: ${enc}.entered() is not an area past the spot`);
          if (areas.length === 0 && LEFT_OUT.has(key)) used.add(key);
          else if (areas.length === 0) missing.push(`${key}: ${wait.cond} (${phase.proof.join(", ") || "nothing"} would prove arrival)`);
        }
      }
    }
    assert.deepEqual(missing, []);
    assert.deepEqual([...LEFT_OUT].filter((k) => !used.has(k)), [], "a place left out is gone or covered");
    assert.ok(seen > 340, `found ${seen}`);
  });

  it("asks an encounter whose bundle only a later area past the spot loads", () => {
    const phases = new Map();
    for (const [world, phase, enc, squad] of SITES) {
      if (!phases.has(world)) phases.set(world, phasesOf(world));
      const found = phases.get(world).find((p) => p.phase === phase);
      assert.ok(found?.proof.includes(enc), `${world} phase ${phase}: ${enc}`);
      assert.match(found.own.get(enc).text, new RegExp(`def entered\\(\\):\\r?\\n    return ${squad.replace(/[.[\]]/g, "\\$&")}(\\[0\\])?\\.area_entered\\(\\)`), `${world} ${enc}`);
    }
    const sites = new Set(SITES.map(([world, phase]) => `${world} ${phase}`));
    for (const key of Object.keys(SPOT_IN)) {
      const [world, phase] = key.split(" ");
      assert.ok(sites.has(key) || phasesOf(world).some((p) => p.phase === Number(phase) && p.proof.length === 0), `${key}: unused`);
    }
  });

  it("ends Crota's End's first phase for a party that is in the Abyss, without either spot", { skip: !findBullshcript() && "no built BullShcript checkout" }, async () => {
    const bs = await loadBullshcript();
    const file = bundlesPathFor("moon_raid_1");
    const bundles = readBundlesFile(file);
    const { slices } = JSON.parse(readFileSync(file, "utf8"));
    const active = (set) => ({ type: "active_bundles", bundles: slices.find((s) => s.slice_set === set).bundles });
    const { scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, "moon_raid_1")), bundles);
    const session = await ActivitySession.create({ activity: "moon_raid_1", bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex: 0, scripts });
    const phases = [];
    const send = (msg) => phases.push(...session.handle(msg).filter((m) => m.type === "phase").map((m) => m.name));
    const run = (seconds) => { for (let i = 0; i < seconds * 10; i++) send({ type: "tick", now: session.ticks + 1 }); };
    // As the host does: the start slice set's bundles before start (region 16, which does not load the Abyss).
    send(active(16));
    send({ type: "start" });
    send({ type: "player_spawned", key: "0" });
    const trigger = bundles.bundles.flatMap((b) => b.rows.map((r) => ({ ...r, bundle: b.bundle }))).find((r) => r.name === "raid1_hellmouth_descent_phase.pt_raid1_hellmouth_descent");
    run(5);
    send({ type: "trigger", bundle: trigger.bundle, type_index: trigger.typeIndex });
    run(120);
    assert.ok(!phases.includes("raid1_abyss_maze_phase"), `held on the Hellmouth: ${phases}`);
    send(active(0));
    run(5);
    assert.ok(phases.includes("raid1_abyss_maze_phase"), `${phases}`);
    // after a hard wipe everyone respawns behind: an area counts again only when the host reports it
    send({ type: "hard_wipe" });
    assert.equal(session.areas.size, 0);
    assert.equal(session.passed.size, 0);
  });

  it("moves A Rising Tide on for a party already past the spot, and not in the area the spot lies in", { skip: !findBullshcript() && "no built BullShcript checkout" }, async () => {
    const bs = await loadBullshcript();
    const file = bundlesPathFor("act_mars_m06_subway");
    const bundles = readBundlesFile(file);
    const { slices } = JSON.parse(readFileSync(file, "utf8"));
    const root = readFileSync(join(SCRIPTS, "act_mars_m06_subway", "es", "act_mars_m06_subway", "act_mars_m06_subway.es"), "utf8");
    const regions = [...root.matchAll(/^@phase\("(\w+)",\s*"(\w+)"/gm)].map((m) => fnv(m[2]));
    const active = (i) => ({ type: "active_bundles", bundles: slices.find((s) => s.region_hash === regions[i]).bundles });
    const { scripts } = synthesiseLifetimeBinders(ScriptSet.fromDir(bs.api, join(SCRIPTS, "act_mars_m06_subway")), bundles);
    // [the phase, the area its spot lies in, the first area past it]: the start and the way to the lobby
    for (const [i, spot, past] of [[0, 1, 3], [2, 3, 6]]) {
      const session = await ActivitySession.create({ activity: "act_mars_m06_subway", bs, bundles, emit: () => undefined, incidents: IncidentTable.load(), phaseIndex: i, scripts });
      const phases = [];
      const send = (msg) => phases.push(...session.handle(msg).filter((m) => m.type === "phase").map((m) => m.name));
      const run = (seconds) => { for (let k = 0; k < seconds * 10; k++) send({ type: "tick", now: session.ticks + 1 }); };
      send(active(i));
      send({ type: "start" });
      send({ type: "player_spawned", key: "0" });
      run(90);
      const before = phases.length;
      send(active(spot));
      run(90);
      assert.equal(phases.length, before, `phase ${i + 1} ended short of its spot: ${phases}`);
      send(active(past));
      run(90);
      assert.ok(phases.length > before, `phase ${i + 1} held: ${phases}`);
    }
  });
});
