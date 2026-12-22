// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY } from "../strike-gen/build.mjs";
import { sections } from "./batch14_common.mjs";

const world = "quest_hydrogen";
const note = "The Prime's Path (244). Phase and wave order are ours, inferred from 56578 names and slice membership. Fight the gatehouse boss and the numbered warbase waves. Reinforcement flights are not scripted.";

export const spec = {
  world,
  phaseBundle: world,
  start: ["0xae6c430f","hydrogen_gatehouse_goto_phase"],
  rootComment: note,
  encountersComment: note,
  regionsComment: "The region hashes and the start slice are the world table's (the start from its live capture, batch 2026-11b).",
  phases: [
    {
      name: "hydrogen_gatehouse_goto_phase",
      region: "0xae6c430f",
      short: "hydrogen_goto_gatehouse_objective",
      comment: "Ours, inferred from the objective and encounter rows. Fight the gatehouse boss and the numbered warbase waves. Reinforcement flights are not scripted.",
      objectives: ["hydrogen_goto_gatehouse_objective"],
      body: `${READY}
hydrogen_goto_gatehouse_objective.announce()
sleep_until(hydrogen_goto_gatehouse_objective.reached())
hydrogen_goto_gatehouse_objective.finish()`,
    },
    {
      name: "hydrogen_gatehouse_main_phase",
      region: "0xae6c430f",
      short: "hydrogen_main_gatehouse_objective",
      comment: "Ours, inferred from the objective and encounter rows. Fight the gatehouse boss and the numbered warbase waves. Reinforcement flights are not scripted.",
      objectives: ["hydrogen_main_gatehouse_objective"],
      encs: ["bundle_844f6b71"],
      body: `hydrogen_main_gatehouse_objective.announce()
bundle_844f6b71.begin_attack()
sleep_until(bundle_844f6b71.attack_cleared())
hydrogen_main_gatehouse_objective.finish()`,
    },
    {
      name: "hydrogen_warbase_main_phase",
      region: "0xae6c430f",
      short: "hydrogen_main_warbase_objective",
      comment: "Ours, inferred from the objective and encounter rows. Fight the gatehouse boss and the numbered warbase waves. Reinforcement flights are not scripted.",
      objectives: ["hydrogen_main_warbase_objective"],
      body: `hydrogen_main_warbase_objective.announce()
sleep_until(hydrogen_main_warbase_objective.reached())
hydrogen_main_warbase_objective.finish()`,
    },
    {
      name: "hydrogen_warbase_boss_phase",
      region: "0x5300f932",
      short: "hydrogen_boss_warbase_objective",
      comment: "Ours, inferred from the objective and encounter rows. Fight the gatehouse boss and the numbered warbase waves. Reinforcement flights are not scripted.",
      objectives: ["hydrogen_boss_warbase_objective"],
      outro: true,
      encs: ["bundle_c16fc9ec"],
      body: `hydrogen_boss_warbase_objective.announce()
bundle_c16fc9ec.begin_attack()
sleep_until(bundle_c16fc9ec.attack_cleared())
hydrogen_boss_warbase_objective.finish()
sleep(3)  # ours, as in other quests
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: "bundle_844f6b71",
      id: 0x844f6b71,
      header: note,
      body(e) {
        const waves = [["boss"]];
        return sections(e, { attack: waves.map((pw) => ({ pw })) });
      },
    },
    {
      bundle: "bundle_c16fc9ec",
      id: 0xc16fc9ec,
      header: note,
      body(e) {
        const waves = [[/^wave00_/], [/^wave01_/], [/^wave02_/], [/^wave03_/], [/^wave04_/], [/^wave05_/]];
        return sections(e, { attack: waves.map((pw) => ({ pw })) });
      },
    },
  ],
};
