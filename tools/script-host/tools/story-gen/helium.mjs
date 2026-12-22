// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY } from "../strike-gen/build.mjs";
import { CAPTURE_IDENTITY } from "./batch11_common.mjs";
import { buildBatch11, sections } from "./batch14_common.mjs";

export const W = "quest_helium";
// The mission's one encounter bundle is served in slice set 8 only (region 0x69f9e3f6, no name found; the live capture starts the activity
// there). No name was found for the bundle: it is a file named for its group id (ours).
const BALL = "bundle_45b25feb";
const REGION = "0x69f9e3f6";

export const spec = {
  world: W,
  phaseBundle: W,
  start: [REGION, "helium_ball_main_phase"],
  pad: 30,
  extraClasses: [],
  encountersComment: `The encounter is the mission's own bundle (0x45b25feb, served in slice set 8 only); no name was found for it, so it is a file named for its group id. Which squad belongs to which floor is ours (inferred from the row names; see the README). The mission's dialogue bundle (0xbe7daf71: three sequences cdm_hel_*) and music, and the bundles the world's other slice sets serve (the public events), are not written.`,
  rootComment: `Shadow Call (world ${W}; activity 243). The root starts nothing of its own: it declares the one phase row of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id), and that phase is the mission file beside it. Authored for this project from the rows of the content export. ${CAPTURE_IDENTITY("there is one phase row, helium_ball_main_phase, and one objective, helium_main_ball_objective; what happens inside the phase is ours")}. It is not Bungie's script (see the README beside the scripts). The phase is the whole mission: its last wait completes the activity. The dialogue and music sequences and checkpoints are not written.`,
  regionsComment: `The region is the slice set's own: slice set 8 (region hash 0x69f9e3f6; no name was found for it) serves the encounter bundle, and it is the start slice of the live capture (activity 243 starts there in the world table). The world has 22 slice sets: the others are public and are not written.`,
  sliceNote: "# slices: the start slice is the live capture's; the region has no name we found",
  phases: [
    {
      name: "helium_ball_main_phase",
      region: REGION,
      short: "the Taken and the Hive on the way up, the boss (the whole mission)",
      outro: true,
      comment: `the whole mission (the export has one phase row), so once the party is ready the activity goes live here. One objective, helium_main_ball_objective (an incoming and a completion line, no trigger of its own). The ball bundle (${BALL}, slice set 8) places the Taken and Hive squads in six groups in the order of their names (ours: which squad belongs to which floor, and the order, is not in our data), each group after the one before is dead; the last holds the two bosses (sq_taken_thrall_boss and sq_hive_major_wizard_boss, ours: inferred from the names). The objective is done when the last group is dead. None of the bundle's floor triggers (pt_floor*) is waited on, so no wait here depends on a trigger that may never fire; the squads are all that is waited on. The phase's object o_gantry_arm, its hop-on ho_marked_void and the bundle's chest are not written. The activity is completed after it: the phase waits a short time and completes the activity, and the lifetime then ends the game after the results (30 follows the #506 scripts' usage, unverified).`,
      objectives: ["helium_main_ball_objective"],
      encs: [BALL],
      body: `${READY}
helium_main_ball_objective.announce()
${BALL}.begin_ball()
sleep_until(${BALL}.ball_cleared())
helium_main_ball_objective.finish()
sleep(3)  # open value: ours
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: BALL,
      id: 0x45b25feb,
      header: `The ball: the bundle 0x45b25feb (slice set 8; no name found for it). Written: 19 squads (the Taken thrall, Taken and Hive wizard squads and the two bosses). The six groups and their order are ours (inferred from the names; the floors' triggers are not waited on). Not written: the bundle's chest and spawn objects, the Taken effect device, the Hive announce sequence, the floor triggers and their volumes, the boss cell member, the seven wizard prefabs, the four thrall squad groups, the firing areas, the action point, the kill volume, the ball location and the AI objective: nothing says what places them.`,
      body(e) {
        return sections(e, {
          ball: [
            { pw: ["sq_taken_thrall00", "sq_taken00"] },
            { pw: ["sq_taken01", "sq_taken01a", "sq_taken_thrall01", "sq_taken_thrall02"] },
            { pw: ["sq_taken_wizard00", "sq_hive_wizard00", "sq_taken_wizard01", "sq_hive_wizard01"] },
            { pw: ["sq_taken_thrall03", "sq_taken_thrall04", "sq_taken_wizard02", "sq_hive_wizard03"] },
            { pw: ["sq_taken_thrall05", "sq_taken_wizard04", "sq_taken_wizard05"] },
            { pw: ["sq_taken_thrall_boss", "sq_hive_major_wizard_boss"] },
          ],
        });
      },
    },
  ],
};

if (process.argv[1]?.endsWith("helium.mjs")) console.log(JSON.stringify(buildBatch11(spec)));
