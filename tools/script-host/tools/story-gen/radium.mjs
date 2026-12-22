// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY } from "../strike-gen/build.mjs";
import { CAPTURE_IDENTITY } from "./batch11_common.mjs";
import { buildBatch11, sections } from "./batch14_common.mjs";

export const W = "quest_radium";
// The mission's two encounter bundles: the ball's (slice set 8, region ball) and Rasputin's (slice set 136, region rasputin). No name was found
// for either: each is a file named for its group id (ours). The live capture starts the activity in slice set 88 (region 0xe9d33edc, no name found).
const BALL = "bundle_8cde803a";
const RASPUTIN = "bundle_c2348fd9";
const START = "0xe9d33edc";
// The phase bundle: no name was found for it either (the root names it by its group id).
const PHASES = 0x869be095;

const wave = (letter) => new RegExp(`^sq_minions_${letter}\\d+$`);

export const spec = {
  world: W,
  phaseBundle: PHASES,
  rootBundle: PHASES,
  start: [START, "phase_radium_intro"],
  pad: 24,
  extraClasses: [],
  encountersComment: `The encounters are the mission's own bundles (the ball's is served in slice set 8 and Rasputin's in 136; no other slice set of the world serves either); no name was found for either, so each is a file named for its group id. Which phase a squad belongs to and the order of the waves is ours (inferred from the row names; see the README). The mission's second bundle (0x1a6154a3: three music and light sequences, Rasputin's hall trigger and four volumes), the door bundle of slice set 144 (0xbc9a36c7), the action point of slice set 80 (0xe30bffb4) and the bundles the world's other slice sets serve (the public events) are not written.`,
  rootComment: `The First Firewall (world ${W}; activity 263). The root starts nothing of its own: it declares the three phase rows of its bundle (the group 0x869be095, no name found for it) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export. ${CAPTURE_IDENTITY("the phase rows are phase_radium_intro, phase_radium_main and phase_radium_boss; the export lists them main, boss, intro, so their order is read from the names and the objectives' (go to the terminal, go, kill) and is ours")}. It is not Bungie's script (see the README beside the scripts). There is no end phase row: the last phase completes the activity. The music and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the name equals the region hash: ball is slice set 8 and rasputin 136). The first phase is played in slice set 88, the start slice of the live capture (activity 263 starts there in the world table; its region hash 0xe9d33edc has no name we found, so it is written as the hash). The world has 22 slice sets: the others are served by none of the phases and are not written.`,
  sliceNote: "# slices: the start slice is the live capture's; the phases' regions are inferred from the row names",
  phases: [
    {
      name: "phase_radium_intro",
      region: START,
      short: "go to the terminal (the start)",
      comment: `the start (inferred from its name, intro, and the objective's, goto_terminal; the capture's start slice is 88), so once the party is ready the activity goes live here. One objective, sp_objective_goto_terminal (an incoming and a completion line, a trigger with its volume and a nav point): done when its trigger has fired (inferred from the names; trigger firing is never on the wire, so in game this wait would stall if the trigger never fires). There is no squad or other evidence in this phase to wait on besides the trigger. The phase's volume tv_hive and nav point np_core are not written.`,
      objectives: ["sp_objective_goto_terminal"],
      body: `${READY}
sp_objective_goto_terminal.announce()
sleep_until(sp_objective_goto_terminal.reached())
sp_objective_goto_terminal.finish()`,
    },
    {
      name: "phase_radium_main",
      region: "ball",
      short: "go through the ball",
      comment: `the way to Rasputin through the ball (inferred from its name and its objective's, goto). One objective, sp_objective_goto (an incoming and a completion line, a trigger with its volume and a nav point). The ball bundle (${BALL}, slice set 8) places the gantry and staging squads and then the ball's anchor and support squads, each group after the one before is dead (ours). The objective is done when its trigger has fired or the squads are dead, whichever is first (ours: so the wait cannot stall on a trigger that never fires).`,
      objectives: ["sp_objective_goto"],
      encs: [BALL],
      body: `sp_objective_goto.announce()
${BALL}.begin_ball()
sleep_until(sp_objective_goto.reached() or ${BALL}.ball_cleared())
sp_objective_goto.finish()`,
    },
    {
      name: "phase_radium_boss",
      region: "rasputin",
      short: "kill the minions, the end (inferred last)",
      outro: true,
      comment: `Rasputin and the end of the mission (inferred last: nothing follows it by name; the export has no end phase row). One objective, sp_objective_kill (an incoming and a completion line, no trigger of its own). The Rasputin bundle (${RASPUTIN}, slice set 136) places the minion squads in five waves (a, b, c, d and e, in the order of their letters, ours), each after the one before is dead. The objective is done when the last wave is dead. The phase's volume tv_core, nav point, action point and the Rasputin location are not written. The activity is completed after it: the phase waits a short time and completes the activity, and the lifetime then ends the game after the results (30 follows the #506 scripts' usage, unverified).`,
      objectives: ["sp_objective_kill"],
      encs: [RASPUTIN],
      body: `sp_objective_kill.announce()
${RASPUTIN}.begin_minions()
sleep_until(${RASPUTIN}.minions_cleared())
sp_objective_kill.finish()
sleep(3)  # open value: ours
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: BALL,
      id: 0x8cde803a,
      header: `The ball: the bundle 0x8cde803a (slice set 8; no name found for it). Written: the six squads (two gantry, one staging, one anchor and two support squads). The two groups and their order are ours (inferred from the names). Not written: the ambient AI objective, the ball monitor (pm_ball) and location, the utility prefab, the firing areas and influencer sets.`,
      body(e) {
        return sections(e, { ball: [{ pw: ["sq_gantry_support1", "sq_gantry_support2", "sq_staging_support1"] }, { pw: ["sq_ball_anchor1", "sq_ball_support1", "sq_ball_support2"] }] });
      },
    },
    {
      bundle: RASPUTIN,
      id: 0xc2348fd9,
      header: `Rasputin: the bundle 0xc2348fd9 (slice set 136; no name found for it). Written: the 36 minion squads (waves a to e) and the doors o_door_minions01, o_door_minions02 and o_door_core (opened as the phase starts: a stand-in, ours). The waves and their order are ours (inferred from the names). Not written: the squad members, the 14 spawner squads (spawner00 to spawner14), the 15 spawn objects, the console (sp_placement_console, an object with its filter), the core lights, Rasputin's controls, the wizard and boss spawn objects, the ogre objects, the Hive announce sequence, the control entrance and core door monitors, triggers and volumes, the 14 nav points, the kill volumes, the AI objective and the squad groups.`,
      body(e) {
        return sections(e, { minions: ["a", "b", "c", "d", "e"].map((l) => ({ pw: [wave(l)] })) });
      },
    },
  ],
};

if (process.argv[1]?.endsWith("radium.mjs")) console.log(JSON.stringify(buildBatch11(spec)));
