// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { HELPERS } from "../strike-gen/lib.mjs";
import { READY } from "../strike-gen/build.mjs";
import { CUTSCENE_CLASS, NO_CAPTURE, buildBatch11, plainObjective, sections, squadSetClass } from "./batch14_common.mjs";

export const W = "quest_paper";
// The mission's two encounter bundles: the lobby's (slice set 96) and the subway's (176); no name was found for either: each is a file named
// for its group id (ours). The boss's squads are rows of the phase bundle itself (named <phase>.<squad>).
const LOBBY = "bundle_65f8d907";
const SUBWAY = "bundle_d1806916";

const sq = (...names) => names.map((n) => ["squad", n]);
const OBJECTIVE = plainObjective(W);
// The subway's warp gate keeps its squad in the row pf_enc_2_warp_gate._squad. Our name for the class.
const GATE = squadSetClass(W, "gate", ["_squad"], "A warp gate as the bundle keeps it (row <name>._squad, with a member row of its own). The script places the squad and does not wait on it; the gate's own member is not written.", "def place_all():\n    _squad.place()");
const BOSS = ["_sq_boss", "_sq_boss_left_fodder", "_sq_boss_center_fodder", "_sq_boss_right_fodder", "_sq_boss_exploit_minotaur"];
const CLOUDS = ["_sq_cloud_squad_exploit_minotaur", "_sq_cloud_squad_boss_reinforcement", "_sq_cloud_squad_boss"];

export const spec = {
  world: W,
  phaseBundle: W,
  start: ["lobby", "opening_cri_phase"],
  pad: 24,
  binds: { 3: [["pt_complete_subway_action_phase", "_tr_complete_subway_action_phase"]] },
  extraClasses: [[`${W}_cutscene`, CUTSCENE_CLASS(W)], GATE],
  encountersComment: `The encounters are the mission's own bundles (the lobby's is served in slice set 96 and the subway's in 176; no other world serves either); no name was found for either, so each is a file named for its group id. The boss's squads are rows of the phase bundle. Which phase a squad belongs to and the order of the groups is ours (inferred from the row names; see the README). The mission's music and the bundles the world's other slice sets serve (the public events) are not written.`,
  rootComment: `A Spark in Shadow (world ${W}; activity 258). The root starts nothing of its own: it declares the five phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export. ${NO_CAPTURE("the phase rows are opening_cri, goto_lobby, goto_subway, subway_action and subway_boss, and their objectives are named goto_lobby, goto_subway, find_vekron and kill_vekron; the export lists the phases in the order opening, goto_lobby, subway_action, goto_subway, boss, so the order is read from the names and is ours")}. It is not Bungie's script (see the README beside the scripts). There is no end phase row: the last phase completes the activity. The music and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the name equals the region hash: lobby is slice sets 96 and 97, subway 176 and transit 192). The first phase starts in lobby, the region of slice set 97, whose state hash is the FNV-1 of opening_cri_phase (inferred: a state belongs to the mission phase it is named for). The world has 30 slice sets: the others are served by none of the phases and are not written.`,
  sliceNote: "# slices: inferred from the row names and the slice state hashes (no capture); test targets, not constants",
  phases: [
    {
      name: "opening_cri_phase",
      region: "lobby",
      short: "the opening cinematic (the start)",
      comment: `the start (inferred: its name has no goto, and its state hash names slice set 97), so once the party is ready the activity goes live here. The phase holds only the cinematic pf_135c_mag and no objective. The cinematic is played and waited on; what it shows is not written (the playback is not observable).`,
      objectives: [],
      instances: [[`${W}_cutscene`, "pf_135c_mag"]],
      body: `${READY}
pf_135c_mag.play()
sleep_until(pf_135c_mag.done())`,
    },
    {
      name: "goto_lobby_phase",
      region: "lobby",
      short: "go to the lobby",
      comment: `the way into the lobby (inferred from its name, goto). One objective, pf_obj_goto_lobby (an incoming and a completion line, no trigger of its own). The lobby bundle (${LOBBY}, slice set 96) places the front fodder squads and then the front punish minotaur, each group after the one before is dead (ours). The objective is done when the phase's trigger pt_lobby (bound to the phase's lobby location; inferred) has fired or the front squads are dead, whichever is first (ours: so the wait cannot stall on a trigger that never fires). The phase's action point and its first-enter sequence are not written.`,
      objectives: ["pf_obj_goto_lobby"],
      decls: [["location", "lobby"], ["player_trigger", "pt_lobby"]],
      userImport: ["pt_lobby.import_only_bind(lobby)"],
      encs: [LOBBY],
      body: `pf_obj_goto_lobby.announce()
${LOBBY}.begin_front()
sleep_until(pt_lobby.is_triggered() or ${LOBBY}.front_cleared())
pf_obj_goto_lobby.finish()`,
    },
    {
      name: "goto_subway_phase",
      region: "lobby",
      short: "the lobby fight, go to the subway",
      comment: `the lobby fight and the way to the subway (inferred from its name, goto, and its sequence _seq_disciples_spawn: the lobby's disciples are placed here, ours). One objective, pf_obj_goto_subway (an incoming and a completion line, no trigger of its own). The lobby bundle places the main fight in groups: the snipers and phalanxes, then the assault, the minotaur and goblin cores, the centurion and the psions, then the disciples, then the punish squads, each after the one before is dead (ours); the two dropship squads are placed with the first group and not waited on. The objective is done when the phase's trigger pt_subway (bound to the phase's subway location; inferred) has fired or the squads are dead, whichever is first (ours). The phase's disciples sequence and action point are not written.`,
      objectives: ["pf_obj_goto_subway"],
      decls: [["location", "subway"], ["player_trigger", "pt_subway"]],
      userImport: ["pt_subway.import_only_bind(subway)"],
      encs: [LOBBY],
      body: `pf_obj_goto_subway.announce()
${LOBBY}.begin_main()
sleep_until(pt_subway.is_triggered() or ${LOBBY}.main_cleared())
pf_obj_goto_subway.finish()`,
    },
    {
      name: "subway_action_phase",
      region: "subway",
      short: "the subway fights, find Vekron",
      comment: `the subway (inferred from its name). One objective, pf_obj_find_vekron (an incoming and a completion line, no trigger of its own). The subway bundle (${SUBWAY}, slice set 176) places its first encounter (the hydra, the goblins, the hobgoblins and the rear minotaur) and then the second (the warp gate, the front hobgoblins, the goblins and the fodder, with their three dropship squads placed and not waited on), each group after the one before is dead (ours). The objective is done when the phase's trigger pt_complete_subway_action_phase (bound to its volume _tr_complete_subway_action_phase; inferred) has fired or the squads are dead, whichever is first (ours). The phase's sequence, action point and the bundle's three monitors are not written.`,
      objectives: ["pf_obj_find_vekron"],
      decls: [["trigger_volume", "_tr_complete_subway_action_phase"], ["player_trigger", "pt_complete_subway_action_phase"]],
      encs: [SUBWAY],
      body: `pf_obj_find_vekron.announce()
${SUBWAY}.begin_action()
sleep_until(pt_complete_subway_action_phase.is_triggered() or ${SUBWAY}.action_cleared())
pf_obj_find_vekron.finish()`,
    },
    {
      name: "subway_boss_phase",
      region: "subway",
      short: "kill Vekron, the end (inferred last)",
      outro: true,
      comment: `the boss and the end of the mission (inferred last: nothing follows it by name; the export has no end phase row). One objective, pf_obj_kill_vekron (an incoming and a completion line, no trigger of its own). The boss's squads are rows of this phase: Vekron (_sq_boss), his three fodder squads and the exploit minotaur are placed together with the three cloud squads (not waited on), and the objective is done when the boss has fallen (its member is waited on: it is waited for briefly to stand, then to fall) and the other squads are dead (ours: nothing starts the fight in the rows but the trigger pt_boss_encounter_start_trigger, which is not waited on, so the squads are placed as the phase starts). The activity is completed after it: the phase waits a short time and completes the activity, and the lifetime then ends the game after the results (30 follows the #506 scripts' usage, unverified). The phase's arc objects, teleport checks, sequence and the AI sequence are not written.`,
      objectives: ["pf_obj_kill_vekron"],
      decls: [...sq(...BOSS, ...CLOUDS), ["squad_member", "_sq_boss__boss"]],
      defs: HELPERS,
      body: `pf_obj_kill_vekron.announce()
place_group([${[...BOSS, ...CLOUDS].join(", ")}])
wait_fall(_sq_boss__boss)
sleep_until(squads_dead([${BOSS.slice(1).join(", ")}], []))
pf_obj_kill_vekron.finish()
sleep(3)  # open value: ours
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: LOBBY,
      id: 0x65f8d907,
      header: `The lobby: the bundle 0x65f8d907 (slice set 96; no name found for it). Written: the 21 squads of the front and the main fight (the two dropship squads among them). The groups and their order are ours (inferred from the names). Not written: the vex gate object and the 12 arc effect objects, the two AI objectives, the five monitors' triggers and volumes (the cabal spawn, the goblin assault start, the stairs and main punish and the front minotaur punish), the squad groups, the disciple cloud groups and the pilots, the firing areas and influencer sets.`,
      body(e) {
        return sections(e, {
          front: [{ pw: ["_sq_front_back_fodder", "_sq_front_central_fodder", "_sq_front_pit_fodder", "_sq_front_side_heavy_fodder"] }, { pw: ["_sq_front_punish_minotaur"] }],
          main: [
            { p: ["_sq_dropship_squad_1", "_sq_dropship_squad_2"] },
            { pw: ["_sq_main_early_hobgoblin_snipers", "_sq_main_hobgoblin_sniper_left", "_sq_main_early_stair_base_phalanx", "_sq_main_front_pit_phalanx"] },
            { pw: ["_sq_main_goblin_assault_left", "_sq_main_goblin_assault_right", "_sq_main_goblin_core", "_sq_main_minotaur_core", "_sq_main_center_centurion", "_sq_main_side_psions"] },
            { pw: ["_sq_main_disciple", "_sq_main_disciple_fodder_left", "_sq_main_disciple_fodder_right"] },
            { pw: ["_sq_main_punish_goblins", "_sq_main_punish_upstairs_hobgoblins"] },
          ],
        });
      },
    },
    {
      bundle: SUBWAY,
      id: 0xd1806916,
      header: `The subway: the bundle 0xd1806916 (slice set 176; no name found for it). Written: the 15 squads of its two encounters (the three fodder dropship squads and the warp gate's squad among them: pf_enc_2_warp_gate, an instance of ${W}_gate). The groups and their order are ours (inferred from the names). Not written: the invincible warp gate object and its filter, the two AI objectives, the three monitors and volumes, the squad groups and the pilots, the firing areas and influencer sets.`,
      extraDecls: [`${W}_gate pf_enc_2_warp_gate`],
      body(e) {
        const text = sections(e, {
          action: [
            { pw: ["_sq_enc_1_hydra", "_sq_enc_1_goblins_left", "_sq_enc_1_goblins_right", "_sq_enc_1_hobgoblins_left", "_sq_enc_1_goblins_rear", "_sq_enc_1_minotaur_rear"] },
            { p: ["_sq_enc_2_goblin_fodder_dropship_1", "_sq_enc_2_goblin_fodder_dropship_2", "_sq_enc_2_goblin_fodder_dropship_3"] },
            { pw: ["_sq_enc_2_hobgoblins_front_train", "_sq_enc_2_goblins_front", "_sq_enc_2_goblins_mid", "_sq_enc_2_goblin_fodder"] },
          ],
        });
        // the warp gate is placed as the encounter starts (ours)
        return text.replace("def begin_action():\n", "def begin_action():\n    pf_enc_2_warp_gate.place_all()\n");
      },
    },
  ],
};

if (process.argv[1]?.endsWith("paper.mjs")) console.log(JSON.stringify(buildBatch11(spec)));
