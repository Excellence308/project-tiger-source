// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY } from "../strike-gen/build.mjs";
import { HDR } from "../strike-gen/lib.mjs";
import { sections } from "./batch14_common.mjs";
import { questWave } from "./lithium.mjs";

const world = "quest_hydrogen";
const note = "The Prime's Path (244). Phase and wave order are ours, inferred from 56578 names and slice membership. Fight the gatehouse boss and the numbered warbase waves. Reinforcement flights are not scripted.";

// The gatehouse is slice set 72 (row: pt_hydrogen_gatehouse and gatehouse_encounter are in its bundle; capture: the original goes from the mesa,
// 112, by the point gatehouse_to_mesa into 72 and on to 224). The bundle 0x844f6b71 of slice set 112 is the House of Wolves quests' own.
const GATE = "bundle_e315b80a";
// The squads have members and no spawn place; the places are memberless rows of their own (<spawner>.spawn_points).
const wave = (suffix, arrays, empty) => {
  const [name, text] = questWave(world, suffix, arrays, empty);
  const refs = Object.entries(arrays).flatMap(([n, count]) => Array.from({ length: count }, (_, i) => `${n}[${i}]`));
  return [name, `${text}
def spawn_at(places):
${refs.map((r) => `    ${r}.set_spawn_squad(places)`).join("\n")}
`];
};
const SPAWNER = `${world}_gate_spawner`;
const [bossClass, bossText] = wave("gate_boss", { boss_squad: 1, primary_squads: 2, secondary_squads: 1 });
// The boss is a single row, and like every boss never given up.
const BOSS_CLASS = [bossClass, bossText
  .replace("static_array<squad, 1> boss_squad", "squad boss_squad")
  .replaceAll("boss_squad[0]", "boss_squad")
  .replaceAll(`"${bossClass}.boss_squad", false, ""`, `"${bossClass}.boss_squad", true, "a boss"`)];

export const spec = {
  world,
  extraClasses: [
    wave("gate_wave00", { primary_squads: 2, secondary_squads: 1, anchor_squads: 1 }),
    wave("gate_wave01", { primary_squads: 2, secondary_squads: 2, anchor_squads: 1 }, ["anchor_squads[0]"]),
    BOSS_CLASS,
    [SPAWNER, `${HDR.trim()}
#
# es\\${world}\\${SPAWNER}.esu
#
# A spawn place of the gatehouse as the bundle keeps it: a squad row without members. Our name for the class.

squad spawn_points
`],
  ],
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
      region: "0xe4f268a4",
      short: "hydrogen_main_gatehouse_objective",
      comment: "Ours, inferred from the objective and encounter rows. Fight the gatehouse boss and the numbered warbase waves. Reinforcement flights are not scripted.",
      objectives: ["hydrogen_main_gatehouse_objective"],
      decls: [["device", "hydrogen_gatehouse_device"], ["device", "hydrogen_left_gatehouse_device"], ["device", "hydrogen_right_gatehouse_device"]],
      encs: [GATE],
      body: `# The gatehouse doors (devices). One run of the live capture opens the left and right ones during this phase's fight and
# the middle one as the warbase objective is announced (capture). Ours: the side ones are open from the start of the phase,
# as the moment inside it is inferred, and the middle one opens when the objective is done.
hydrogen_gatehouse_device.set_device_position(0)
hydrogen_left_gatehouse_device.set_device_position(1)
hydrogen_right_gatehouse_device.set_device_position(1)
hydrogen_main_gatehouse_objective.announce()
${GATE}.begin_attack()
sleep_until(${GATE}.attack_cleared())
hydrogen_main_gatehouse_objective.finish()
hydrogen_gatehouse_device.set_device_position(1)`,
    },
    {
      name: "hydrogen_warbase_main_phase",
      region: "0xe4f268a4",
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
      bundle: GATE,
      id: 0xe315b80a,
      header: `${note} The gatehouse (slice set 72): the prefabs quest_encounter_wave00, wave01 and boss, one after the other (ours). Which wave uses which of the three spawn places is ours too. Not written: the trigger pt_hydrogen_gatehouse and the enemies' objective.`,
      extraDecls: [`${world}_gate_wave00 quest_encounter_wave00`, `${world}_gate_wave01 quest_encounter_wave01`, `${world}_gate_boss quest_encounter_boss`,
        `${SPAWNER} quest_encounter_init_spawner_a`, `${SPAWNER} quest_encounter_spawner_a`, `${SPAWNER} quest_encounter_spawner_b`],
      body(e) {
        e.bools.push("attack_done = false");
        return `def begin_attack():
    sc_attack.wake()

script sc_attack():
    quest_encounter_wave00.spawn_at(quest_encounter_init_spawner_a.spawn_points)
    quest_encounter_wave00.place_all()
    sleep_until(quest_encounter_wave00.dead())
    quest_encounter_wave01.spawn_at(quest_encounter_spawner_a.spawn_points)
    quest_encounter_wave01.place_all()
    sleep_until(quest_encounter_wave01.dead())
    quest_encounter_boss.spawn_at(quest_encounter_spawner_b.spawn_points)
    quest_encounter_boss.place_all()
    sleep_until(quest_encounter_boss.dead())
    attack_done = true

def attack_cleared():
    return attack_done`;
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
