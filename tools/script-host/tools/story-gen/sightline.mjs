// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY } from "../strike-gen/build.mjs";
import { plainObjective, sections } from "./batch14_common.mjs";
import { questWave } from "./lithium.mjs";

const world = "quest_sightline";
const note = "Kings of Decay (266, 267, 544). The way is destinypedia's (Kings of Decay): Tsugoth in the Rocketyard, then the King's Watch command centre and the Echo of Oryx. Which rows belong to which step and the order of the waves are ours, inferred from the names and the slice membership.";
const YARD = "bundle_3fdf251c"; // slice set 160, rocketyard
const COMMAND = "bundle_41a7d88d"; // slice set 32, command
const OBJECTIVE = plainObjective(world);
const obj = (name) => [OBJECTIVE.cls, name];
const [bossClass, bossText] = questWave(world, "public_boss", { boss_squad: 1, primary_squads: 4 });
// Tsugoth is a single row, and like every boss never given up.
const BOSS_CLASS = [bossClass, bossText
  .replace("static_array<squad, 1> boss_squad", "squad boss_squad")
  .replaceAll("boss_squad[0]", "boss_squad")
  .replaceAll(`"${bossClass}.boss_squad", false, ""`, `"${bossClass}.boss_squad", true, "a boss"`)];

export const spec = {
  world,
  extraClasses: [[OBJECTIVE.cls, OBJECTIVE.text], BOSS_CLASS],
  phaseBundle: world,
  start: ["rocketyard", "rocketyard_phase"],
  rootComment: note,
  encountersComment: note,
  regionsComment: "The region hashes and the start slice are the world table's: rocketyard is slice set 160, command 32.",
  phases: [
    {
      name: "rocketyard_phase",
      region: "rocketyard",
      short: "kill Tsugoth (the start)",
      comment: "Tsugoth, Gauntlet of Oryx, with four squads. Done when all are dead.",
      objectives: [],
      instances: [obj("rocketyard_kill_boss_objective")],
      encs: [YARD],
      body: `${READY}
rocketyard_kill_boss_objective.announce()
${YARD}.begin_boss()
sleep_until(${YARD}.boss_cleared())
rocketyard_kill_boss_objective.finish()`,
    },
    {
      name: "command_entrance_phase",
      region: "rocketyard",
      short: "track the Taken signal",
      comment: "the way into the King's Watch. Done when a player reaches the command centre, or the end volume of the phase in it.",
      objectives: [],
      instances: [obj("hunt_taken_objective")],
      decls: [["location", "command"], ["player_trigger", "command_trigger"], ["trigger_volume", "end_volume"], ["player_trigger", "end_trigger"]],
      userImport: ["command_trigger.import_only_bind(command)"],
      body: `hunt_taken_objective.announce()
sleep_until(command_trigger.is_triggered() or end_trigger.is_triggered())
hunt_taken_objective.finish()`,
    },
    {
      name: "command_lookout_phase",
      region: "command",
      short: "destroy the Taken and the Echo, the end",
      outro: true,
      comment: "the command centre: four waves, then the Echo of Oryx (boss_squad). The mission is done with it. Not written: the wall, the lure and the quarantine volume.",
      objectives: [],
      instances: [obj("kill_shade_objective")],
      encs: [COMMAND],
      body: `kill_shade_objective.announce()
${COMMAND}.begin_echo()
sleep_until(${COMMAND}.echo_cleared())
kill_shade_objective.finish()
sleep(3)  # ours, as in other quests
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: YARD,
      id: 0x3fdf251c,
      header: `${note} The Rocketyard (slice set 160): the prefab public_boss_encounter. Not written: the follow-up encounter and its turrets, the effect objects.`,
      extraDecls: [`${bossClass} public_boss_encounter`],
      body(e) {
        e.bools.push("boss_done = false");
        return `def begin_boss():
    sc_boss.wake()

script sc_boss():
    public_boss_encounter.place_all()
    sleep_until(public_boss_encounter.dead())
    boss_done = true

def boss_cleared():
    return boss_done`;
      },
    },
    {
      bundle: COMMAND,
      id: 0x41a7d88d,
      header: `${note} The command centre (slice set 32). The waves come one after the other, the Echo with the last (ours). Not written: its performance, shield and spawner, the reinforcement helpers, the effect object.`,
      body(e) {
        return sections(e, { echo: [{ pw: [/^wave_1_/] }, { pw: [/^wave_2_/] }, { pw: [/^wave_3_/] }, { p: ["boss_squad", /^wave_4_/] }, { w: ["boss_squad"] }] });
      },
    },
  ],
};
