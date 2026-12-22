// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY } from "../strike-gen/build.mjs";
import { sections } from "./batch14_common.mjs";

import { questWave } from "./lithium.mjs";

const world = "quest_oxygen";
const note = "A New Den (256). Phase and wave order are ours, inferred from 56578 names and slice membership. Fight the outer boss and then the gatehouse boss. The dropships and reinforcement prefabs are not scripted.";

// The three sets of primary, secondary and anchor rows in the outer gatehouse.
// The last entry: the rows with no member in the export.
const waves = [["00", 1, 3, ["primary_squads[0]"]], ["01", 5, 1, ["secondary_squads[0]"]], ["03", 2, 2, []]];
export const spec = {
  extraClasses: waves.map(([id, primary, secondary, empty]) => questWave(world, "wave" + id,
    { primary_squads: primary, secondary_squads: secondary, anchor_squads: 1 }, [...empty, "anchor_squads[0]"])),
  world,
  phaseBundle: world,
  start: ["0x2dec5fa8","oxygen_gatehouse_outer_goto_phase"],
  rootComment: note,
  encountersComment: note,
  regionsComment: "The region hashes and the start slice are the world table's (the start from its live capture, batch 2026-11b).",
  phases: [
    {
      name: "oxygen_gatehouse_outer_goto_phase",
      region: "0x2dec5fa8",
      short: "oxygen_goto_gatehouse_outer_objective",
      comment: "Ours, inferred from the objective and encounter rows. Fight the outer boss and then the gatehouse boss. The dropships and reinforcement prefabs are not scripted.",
      objectives: ["oxygen_goto_gatehouse_outer_objective"],
      body: `${READY}
oxygen_goto_gatehouse_outer_objective.announce()
sleep_until(oxygen_goto_gatehouse_outer_objective.reached())
oxygen_goto_gatehouse_outer_objective.finish()`,
    },
    {
      name: "oxygen_gatehouse_outer_main_phase",
      region: "0x47b101e0",
      short: "oxygen_main_gatehouse_outer_objective",
      comment: "Ours, inferred from the objective and encounter rows. Fight the outer boss and then the gatehouse boss. The dropships and reinforcement prefabs are not scripted.",
      objectives: ["oxygen_main_gatehouse_outer_objective"],
      encs: ["bundle_5b08155e"],
      body: `oxygen_main_gatehouse_outer_objective.announce()
bundle_5b08155e.begin_attack()
sleep_until(bundle_5b08155e.attack_cleared())
oxygen_main_gatehouse_outer_objective.finish()`,
    },
    {
      name: "oxygen_gatehouse_goto_phase",
      region: "0x47b101e0",
      short: "oxygen_goto_gatehouse_objective",
      comment: "Ours, inferred from the objective and encounter rows. Fight the outer boss and then the gatehouse boss. The dropships and reinforcement prefabs are not scripted.",
      objectives: ["oxygen_goto_gatehouse_objective"],
      body: `oxygen_goto_gatehouse_objective.announce()
sleep_until(oxygen_goto_gatehouse_objective.reached())
oxygen_goto_gatehouse_objective.finish()`,
    },
    {
      name: "oxygen_gatehouse_main_phase",
      region: "0xae6c430f",
      short: "oxygen_main_gatehouse_objective",
      comment: "Ours, inferred from the objective and encounter rows. Fight the outer boss and then the gatehouse boss. The dropships and reinforcement prefabs are not scripted.",
      objectives: ["oxygen_main_gatehouse_objective"],
      outro: true,
      encs: ["bundle_844f6b71"],
      body: `oxygen_main_gatehouse_objective.announce()
bundle_844f6b71.begin_attack()
sleep_until(bundle_844f6b71.attack_cleared())
oxygen_main_gatehouse_objective.finish()
sleep(3)  # ours, as in other quests
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: "bundle_5b08155e",
      id: 0x5b08155e,
      extraDecls: waves.map(([id]) => world + "_wave" + id + " quest_encounter_wave" + id),
      header: note,
      body(e) {
        e.bools.push("attack_done = false");
        const steps = waves.map(([id]) => {
          const row = "quest_encounter_wave" + id;
          return row + ".place_all()\n    sleep_until(" + row + ".dead())";
        });
        return `def begin_attack():
    sc_attack.wake()

script sc_attack():
    ${steps.join("\n    ")}
    ${e.F("boss")}
    attack_done = true

def attack_cleared():
    return attack_done`;
      },
    },
    {
      bundle: "bundle_844f6b71",
      id: 0x844f6b71,
      header: note,
      body(e) {
        const waves = [["boss"]];
        return sections(e, { attack: waves.map((pw) => ({ pw })) });
      },
    },
  ],
};
