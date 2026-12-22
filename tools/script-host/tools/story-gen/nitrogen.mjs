// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY } from "../strike-gen/build.mjs";
import { CAPTURE_IDENTITY } from "./batch11_common.mjs";
import { buildBatch11, sections } from "./batch14_common.mjs";

export const W = "quest_nitrogen";
// The mission's one encounter bundle is served in slice set 104 only (region lowergarden). No name was found for it: it is a file named for its
// group id (ours). The live capture starts the activity in slice set 200 (region uppergarden).
const GARDEN = "bundle_1e92ac86";
const N = 5; // five waves of five squads of each kind: ours (the bundle has five goblin squad groups and five reinforce spawners)
const wave = (k) => {
  const at = (base) => Array.from({ length: N }, (_, i) => `${base}[${k * N + i}]`);
  return { pw: [...at("sq_praetorians"), ...at("sq_vip"), ...Array.from({ length: N }, (_, i) => `sq_goblin${k * N + i}`), `reinforce_spawners0${k + 1}`] };
};

export const spec = {
  world: W,
  phaseBundle: W,
  start: ["uppergarden", "nitrogen_lower_garden_goto_phase"],
  pad: 34,
  extraClasses: [],
  encountersComment: `The encounter is the mission's own bundle (0x1e92ac86, served in slice set 104 only); no name was found for it, so it is a file named for its group id. Which squad belongs to which wave is ours (inferred from the row names; see the README). The mission's music and the bundles the world's other slice sets serve (the public events) are not written.`,
  rootComment: `Blood in the Garden (world ${W}; activity 253). The root starts nothing of its own: it declares the two phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export. ${CAPTURE_IDENTITY("the phase rows are nitrogen_lower_garden_goto_phase and nitrogen_lower_garden_main_phase; the export lists them main first, so their order is read from the names (go to the lower garden, then the fight there) and is ours")}. It is not Bungie's script (see the README beside the scripts). There is no end phase row: the last phase completes the activity. The music and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the name equals the region hash: uppergarden is slice set 200 and lowergarden 104). Slice set 200 is the start slice of the live capture (activity 253 starts there in the world table): the goto phase is played there, the main phase in lowergarden, which serves the encounter bundle. The world has 29 slice sets: the others are served by none of the phases and are not written.`,
  sliceNote: "# slices: the start slice is the live capture's; the phases' regions are inferred from the row names",
  phases: [
    {
      name: "nitrogen_lower_garden_goto_phase",
      region: "uppergarden",
      short: "go to the lower garden (the start)",
      comment: `the start (the capture's start slice is uppergarden; inferred from the name: goto), so once the party is ready the activity goes live here. One objective, nitrogen_goto_lower_garden_objective (an incoming and a completion line, a trigger with its volume and a nav point): done when its trigger has fired (inferred from the names; trigger firing is never on the wire, so in game this wait would stall if the trigger never fires). There is no squad or other evidence in this phase to wait on besides the trigger.`,
      objectives: ["nitrogen_goto_lower_garden_objective"],
      body: `${READY}
nitrogen_goto_lower_garden_objective.announce()
sleep_until(nitrogen_goto_lower_garden_objective.reached())
nitrogen_goto_lower_garden_objective.finish()`,
    },
    {
      name: "nitrogen_lower_garden_main_phase",
      region: "lowergarden",
      short: "the lower garden fight and the boss, the end (inferred last)",
      outro: true,
      comment: `the fight in the lower garden and the end of the mission (inferred last: nothing follows it by name; the export has no end phase row). One objective, nitrogen_main_lower_garden_objective (an incoming and a completion line, no trigger of its own). The garden bundle (${GARDEN}, slice set 104) places five waves (each five praetorian, five vip and five goblin squads and a reinforce spawner squad) each after the one before is dead, and then the final boss (ours: the waves' size and order are inferred from the names; whether the vip squads are enemies is not in our data). The objective is done when the boss is dead. The activity is completed after it: the phase waits a short time and completes the activity, and the lifetime then ends the game after the results (30 follows the #506 scripts' usage, unverified).`,
      objectives: ["nitrogen_main_lower_garden_objective"],
      encs: [GARDEN],
      body: `nitrogen_main_lower_garden_objective.announce()
${GARDEN}.begin_garden()
sleep_until(${GARDEN}.garden_cleared())
nitrogen_main_lower_garden_objective.finish()
sleep(3)  # open value: ours
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: GARDEN,
      id: 0x1e92ac86,
      header: `The lower garden: the bundle 0x1e92ac86 (slice set 104; no name found for it). Written: the 25 praetorian, 25 vip and 25 goblin squads, the five reinforce spawner squads and the final boss, and the door o_door_uppergarden_taken (opened as the phase starts: a stand-in, ours). The five waves and their order are ours (inferred from the names). Not written: the squads' member rows, the monitor pm_lowergarden, the teleport point, the lowergarden location, the AI objective and the squad groups (the rows list no children), the firing areas and influencer sets.`,
      body(e) {
        return sections(e, { garden: [0, 1, 2, 3, 4].map(wave).concat([{ pw: ["sq_final_boss"] }]) });
      },
    },
  ],
};

if (process.argv[1]?.endsWith("nitrogen.mjs")) console.log(JSON.stringify(buildBatch11(spec)));
