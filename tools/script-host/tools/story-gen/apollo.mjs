// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { SCAN, SCANNER } from "./common.mjs";
import { READY } from "../strike-gen/build.mjs";
import { CAPTURE_IDENTITY } from "./batch11_common.mjs";
import { buildBatch11, plainObjective, sections, squadSetClass } from "./batch14_common.mjs";

export const W = "quest_apollo";
// The mission's five encounter bundles, one per region (each served in its own slice set only): transit 192, lobby 96, subway 176, catacombs 32
// and uppergarden 200. No name was found for any: each is a file named for its group id (ours).
const TRANSIT = "bundle_4e9dfa65";
const LOBBY = "bundle_c9515940";
const SUBWAY = "bundle_d2857cbb";
const CATA = "bundle_19c643d9";
const UPPER = "bundle_fa1c069f";

const OBJECTIVE = plainObjective(W);
const obj = (name) => [OBJECTIVE.cls, name];
// The warp gate keeps its squad in the row warp_gate._squad. Our name for the class.
const GATE = squadSetClass(W, "gate", ["_squad"], "The warp gate as the bundle keeps it (row warp_gate._squad, with a member row of its own). The script places the squad and does not wait on it; the gate's own member is not written.", "def place_all():\n    _squad.place()");

export const spec = {
  world: W,
  phaseBundle: W,
  start: ["transit", "transit_phase"],
  pad: 28,
  binds: {
    1: [["end_trigger", "end_volume"]],
    3: [["catacombs_entrance_trigger", "catacombs_entrance_volume"]],
  },
  extraClasses: [[OBJECTIVE.cls, OBJECTIVE.text], GATE],
  encountersComment: `The encounters are the mission's own bundles (one per region, each served in its own slice set only: transit 192, lobby 96, subway 176, catacombs 32 and uppergarden 200); no name was found for any, so each is a file named for its group id. Which phase a squad belongs to and the order of the groups is ours (inferred from the row names; see the README). The mission's dialogue sequences and music and the bundles the world's other slice sets serve (the public events) are not written.`,
  rootComment: `Tenebrous Tunnels (world ${W}; activity 225). The root starts nothing of its own: it declares the seven phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export. ${CAPTURE_IDENTITY("the phase rows are transit, lobby_a, lobby_b, subway, catacombs, uppergarden and uppergarden_scan, and the regions of the encounter bundles carry the same names (transit, lobby, subway, catacombs, uppergarden); the export lists the phases in no order; which of the four objectives (track_taken, chase_shade, kill_taken, scan_gate) belongs to which phase is ours")}. It is not Bungie's script (see the README beside the scripts). There is no end phase row: the last phase completes the activity. The sequences and music and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the name equals the region hash: transit is slice set 192, lobby 96, subway 176, catacombs 32 and uppergarden 200). Slice set 192 is the start slice of the live capture (activity 225 starts there in the world table) and serves the transit bundle. The world has 29 slice sets: the others are served by none of the phases and are not written.`,
  sliceNote: "# slices: the start slice is the live capture's; the phases' regions are the names of their phase rows (inferred)",
  phases: [
    {
      name: "transit_phase",
      region: "transit",
      short: "track the Taken in transit (the start)",
      comment: `the start (the capture's start slice is transit), so once the party is ready the activity goes live here. One objective, track_taken_objective (its rows carry no phase prefix, so placing it here is ours; an incoming and a completion line). The transit bundle (${TRANSIT}) places its two forward squads and then the rear squad, each group after the one before is dead (ours). The objective is done when the phase's trigger lobby_trigger (bound to the phase's lobby location; inferred) has fired or the squads are dead, whichever is first (ours: so the wait cannot stall on a trigger that never fires).`,
      objectives: [],
      instances: [obj("track_taken_objective")],
      decls: [["location", "lobby"], ["player_trigger", "lobby_trigger"]],
      userImport: ["lobby_trigger.import_only_bind(lobby)"],
      encs: [TRANSIT],
      body: `${READY}
track_taken_objective.announce()
${TRANSIT}.begin_transit()
sleep_until(lobby_trigger.is_triggered() or ${TRANSIT}.transit_cleared())
track_taken_objective.finish()`,
    },
    {
      name: "lobby_a_phase",
      region: "lobby",
      short: "the lobby, first fight",
      comment: `the first fight in the lobby (inferred from the name). No objective of its own. The lobby bundle (${LOBBY}) places the first encounter (four primary squads, three anchors and the spawn owner squad). The phase is done when its end trigger (end_trigger, bound to end_volume; inferred) has fired or the squads are dead, whichever is first (ours).`,
      objectives: [],
      decls: [["trigger_volume", "end_volume"], ["player_trigger", "end_trigger"]],
      encs: [LOBBY],
      body: `${LOBBY}.begin_a()
sleep_until(end_trigger.is_triggered() or ${LOBBY}.a_cleared())`,
    },
    {
      name: "lobby_b_phase",
      region: "lobby",
      short: "the lobby, second fight",
      comment: `the second fight in the lobby (inferred from the name). No objective of its own. The lobby bundle places the second encounter (three primary squads, an anchor and two secondary squads). The phase is done when its subway trigger (subway_trigger, bound to the phase's subway location; inferred) has fired or the squads are dead, whichever is first (ours). The encounter's polyp (its squad and two objects) is not written.`,
      objectives: [],
      decls: [["location", "subway"], ["player_trigger", "subway_trigger"]],
      userImport: ["subway_trigger.import_only_bind(subway)"],
      encs: [LOBBY],
      body: `${LOBBY}.begin_b()
sleep_until(subway_trigger.is_triggered() or ${LOBBY}.b_cleared())`,
    },
    {
      name: "subway_phase",
      region: "subway",
      short: "the subway",
      comment: `the subway (inferred from the name). No objective of its own. The subway bundle (${SUBWAY}) places the two lead thrall squads, then the primary and anchor squads, then the four thrall squads, each group after the one before is dead (ours; the bundle's own thrall trigger is not waited on). The phase is done when either of its two triggers (catacombs_trigger, bound to the phase's catacombs location, and catacombs_entrance_trigger, bound to catacombs_entrance_volume; inferred) has fired or the squads are dead, whichever is first (ours).`,
      objectives: [],
      decls: [["location", "catacombs"], ["player_trigger", "catacombs_trigger"], ["trigger_volume", "catacombs_entrance_volume"], ["player_trigger", "catacombs_entrance_trigger"]],
      userImport: ["catacombs_trigger.import_only_bind(catacombs)"],
      encs: [SUBWAY],
      body: `${SUBWAY}.begin_subway()
sleep_until(catacombs_trigger.is_triggered() or catacombs_entrance_trigger.is_triggered() or ${SUBWAY}.subway_cleared())`,
    },
    {
      name: "catacombs_phase",
      region: "catacombs",
      short: "chase the Shade",
      comment: `the chase (inferred: the catacombs bundle holds the Shade, its teleport points and five groups of squads named chase_a to chase_e). One objective, chase_shade_objective (its rows carry no phase prefix, so placing it here is ours; an incoming and a completion line). The catacombs bundle (${CATA}) places the Shade (not waited on: it teleports, so whether it dies is not known) and the five chase groups in the order of their names, each after the one before is dead (ours; the chase triggers are not waited on). The objective is done when the last group is dead.`,
      objectives: [],
      instances: [obj("chase_shade_objective")],
      encs: [CATA],
      body: `chase_shade_objective.announce()
${CATA}.begin_chase()
sleep_until(${CATA}.chase_cleared())
chase_shade_objective.finish()`,
    },
    {
      name: "uppergarden_phase",
      region: "uppergarden",
      short: "kill the Taken",
      comment: `the upper garden fight (inferred from the name and the objective's). One objective, kill_taken_objective (its rows carry no phase prefix, so placing it here is ours; an incoming and a completion line). The uppergarden bundle (${UPPER}) places the Shade (not waited on) and the three turrets (not waited on), then three waves (primary, assault and sniper squads) and then the boss, each after the one before is dead (ours). The objective is done when the boss is dead.`,
      objectives: [],
      instances: [obj("kill_taken_objective")],
      encs: [UPPER],
      body: `kill_taken_objective.announce()
${UPPER}.begin_garden()
sleep_until(${UPPER}.garden_cleared())
kill_taken_objective.finish()`,
    },
    {
      name: "uppergarden_scan_phase",
      region: "uppergarden",
      short: "scan the gate, the end (inferred last)",
      outro: true,
      comment: `the gate scan and the end of the mission (inferred last: nothing follows it by name; the export has no end phase row). One objective, scan_gate_objective (its rows carry no phase prefix, so placing it here is ours; an incoming and a completion line). The warp gate's squad (warp_gate._squad) is placed. A Ghost's scan of the gate (warp_gate_ghost_link) completes it. The phase's nav point is not written. The activity is completed after it: the phase waits a short time and completes the activity, and the lifetime then ends the game after the results (30 follows the #506 scripts' usage, unverified).`,
      objectives: [],
      instances: [obj("scan_gate_objective"), SCANNER("il_scan")],
      encs: [UPPER],
      body: `scan_gate_objective.announce()
${UPPER}.place_gate()
${SCAN("il_scan", "0x1364ECDD", "uppergarden_scan_phase.warp_gate_ghost_link")}
scan_gate_objective.finish()
sleep(3)  # open value: ours
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: TRANSIT,
      id: 0x4e9dfa65,
      header: `The transit: the bundle 0x4e9dfa65 (slice set 192; no name found for it). Written: the three squads (forward_a_squad, forward_b_squad and rear_squad). The groups and their order are ours (inferred from the names). Not written: the Taken effect object, the AI objective's squad group.`,
      body(e) {
        return sections(e, { transit: [{ pw: ["forward_a_squad", "forward_b_squad"] }, { pw: ["rear_squad"] }] });
      },
    },
    {
      bundle: LOBBY,
      id: 0xc9515940,
      header: `The lobby: the bundle 0xc9515940 (slice set 96; no name found for it). Written: the 15 squads of its two encounters (a: four primary, three anchor and the spawn owner squad; b: three primary, one anchor and two secondary). The groups are ours (inferred from the names). Not written: the polyp (encounter_b_polyp: a squad and two objects), the two encounters' triggers with their volumes, the Taken effect object, the two AI objectives, the squad groups and the psion utility prefabs.`,
      body(e) {
        return sections(e, {
          a: [{ pw: ["encounter_a_primary_squads", "encounter_a_anchor_squads", "encounter_a_spawn_owner_squad"] }],
          b: [{ pw: ["encounter_b_primary_squads", "encounter_b_anchor_squads", "encounter_b_secondary_squads"] }],
        });
      },
    },
    {
      bundle: SUBWAY,
      id: 0xd2857cbb,
      header: `The subway: the bundle 0xd2857cbb (slice set 176; no name found for it). Written: the ten squads (two lead thrall squads, four thrall squads, two primary and two anchor squads). The groups and their order are ours (inferred from the names). Not written: the thrall trigger and its volume, the Taken effect object, the AI objective, the squad groups and the psion utility prefabs.`,
      body(e) {
        return sections(e, {
          subway: [{ pw: ["first_thrall_squad", "second_thrall_squad"] }, { pw: ["encounter_c_primary_squads", "encounter_c_anchor_squads"] }, { pw: ["encounter_c_thrall_squads"] }],
        });
      },
    },
    {
      bundle: CATA,
      id: 0x19c643d9,
      header: `The catacombs: the bundle 0x19c643d9 (slice set 32; no name found for it). Written: the Shade and the 12 chase squads (chase_a to chase_e). The order is ours (inferred from the names). Not written: the six chase triggers and volumes, the Shade's six teleport points, the Taken effect object, the AI objective, the squad groups and the utility prefabs.`,
      body(e) {
        return sections(e, {
          chase: [
            { p: ["shade_squad"] },
            { pw: ["chase_a_squad"] },
            { pw: ["chase_b_squad"] },
            { pw: ["chase_c_phalanx_squad", "chase_c_sniper_squad", "chase_c_minotaur_squads"] },
            { pw: ["chase_d_wizard_squad", "chase_d_shadow_squad"] },
            { pw: ["chase_e_psion_squads", "chase_e_knight_squads"] },
          ],
        });
      },
    },
    {
      bundle: UPPER,
      id: 0xfa1c069f,
      header: `The upper garden: the bundle 0xfa1c069f (slice set 200; no name found for it). Written: the Shade, the boss, the three turrets, the three waves (primary, assault and sniper squads) and the warp gate's squad (an instance of ${W}_gate). The groups and their order are ours (inferred from the names). Not written: the Shade's teleport trigger, point and volume, the three kill volumes, the background blights and their trigger, the Taken effect object, the AI objective, the squad groups and the trooper utility prefabs.`,
      extraDecls: [`${W}_gate warp_gate`],
      body(e) {
        const text = sections(e, {
          garden: [
            { p: ["shade_squad", "turret_squads"] },
            { pw: ["wave_1_primary_squads", "wave_1_assault_squads"] },
            { pw: ["wave_2_primary_squads", "wave_2_assault_squads", "wave_2_sniper_squads"] },
            { pw: ["wave_3_primary_squads", "wave_3_sniper_squads"] },
            { pw: ["boss_squad"] },
          ],
        });
        return `def place_gate():
    warp_gate.place_all()

${text}`;
      },
    },
  ],
};

if (process.argv[1]?.endsWith("apollo.mjs")) console.log(JSON.stringify(buildBatch11(spec)));
