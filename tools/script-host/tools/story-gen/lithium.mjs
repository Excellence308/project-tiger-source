// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY } from "../strike-gen/build.mjs";
import { className } from "../strike-gen/carry.mjs";
import { HDR, comment } from "../strike-gen/lib.mjs";
import { CAPTURE_IDENTITY } from "./batch11_common.mjs";
import { buildBatch11, sections } from "./batch14_common.mjs";

export const W = "quest_lithium";
// The mesa encounter bundle is served in slice set 112 only (region mesa); no name was found for the bundle: it is a file named for its group
// id (ours). The live capture starts the activity in slice set 8 (region 0x6d64aa42, no name found), where the first two phases are played.
const MESA = "bundle_75bb76f0";
const START = "0x6d64aa42";

// A prefab of the quest encounter as the bundle keeps it: rows <name>.<array>[i], squads. Our name for the class. place_all() places every
// squad; dead() waits on each through the world's shared wait (carry.mjs), so a squad the client never reports cannot hold the mission.
// empty: the rows the export gives no member archetype. They are placed but not waited for, as carry.mjs does (nothing to kill).
export const questWave = (W, suffix, arrays, empty = []) => {
  const names = Object.keys(arrays);
  const name = `${W}_${suffix}`;
  const refs = names.flatMap((n) => Array.from({ length: arrays[n] }, (_, i) => `${n}[${i}]`));
  const live = refs.filter((r) => !empty.includes(r));
  return [name, `${HDR.trim()}
#
# es\\${W}\\${name}.esu
#
${comment(`A quest encounter prefab as the bundle keeps it (rows <name>.${names.map((n) => `${n}[i]`).join(", <name>.")}): squads of the wave. The script places them and waits for them; the prefab's spawner squads, dropships, firing areas and objective are not written. Our name for the class.`)}

${names.map((n) => `static_array<squad, ${arrays[n]}> ${n}`).join("\n")}
${live.map((_, k) => `${className(W)} cw_${k}`).join("\n")}

def place_all():
${refs.map((r) => `${live.includes(r) ? `    cw_${live.indexOf(r)}.mark()\n` : ""}    ${r}.place()`).join("\n")}

@startup()
script carry_clock():
    while true:
        sleep(1)
${live.map((r, k) => `        cw_${k}.observe(${r}, "${name}.${r}", false, "")`).join("\n")}

def dead():
    ok = true
${live.map((r, k) => `    if not cw_${k}.gone(${r}, "${name}.${r}", false, ""):\n        ok = false`).join("\n")}
    return ok
`];
};

const wave = (suffix, arrays) => questWave(W, suffix, arrays, ["anchor_squads[0]", "anchor_squads_b[0]"]);  // no member in the export

export const spec = {
  world: W,
  phaseBundle: W,
  start: [START, "lithium_rubicon_goto_phase"],
  pad: 30,
  extraClasses: [
    wave("wave", { primary_squads: 1, secondary_squads: 1, anchor_squads: 1 }),
    wave("wave_b", { primary_squads: 2, secondary_squads: 1, anchor_squads: 1 }),
    wave("skirmish", { primary_squads: 1, secondary_squads: 1, anchor_squads: 1, primary_squads_b: 1, secondary_squads_b: 1, anchor_squads_b: 1 }),
  ],
  encountersComment: `The encounter is the mission's own bundle (0x75bb76f0, served in slice set 112 only); no name was found for it, so it is a file named for its group id. Which phase a squad belongs to and the order of the waves is ours (inferred from the row names; see the README). The mission's sequences bundle (0x525631ef: msm_lit_*) and music, the rubicon bundle (0xf1e9b7f2, slice set 160, whose encounter and boss no phase row names) and the bundles the world's other slice sets serve (the public events) are not written.`,
  rootComment: `Knock Knock (world ${W}; activity 246). The root starts nothing of its own: it declares the three phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export. ${CAPTURE_IDENTITY("the phase rows are lithium_rubicon_goto_phase, lithium_mesa_goto_phase and lithium_mesa_main_phase; the export lists them in the order main, mesa goto, rubicon goto, so their order is read from the names (go to Rubicon, go to the mesa, the mesa's main fight) and is ours")}. It is not Bungie's script (see the README beside the scripts). The bundle lists the phases in no order. There is no end phase row: the last phase completes the activity. The sequences and music and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the name equals the region hash: mesa is slice set 112). The first two phases are played in slice set 8, the start slice of the live capture (activity 246 starts there in the world table; its region hash 0x6d64aa42 has no name we found, so it is written as the hash): that is where the party is while it goes to Rubicon and then to the mesa (ours: no phase row says where a goto phase is played). The world has 29 slice sets: the others are served by none of the phases and are not written.`,
  sliceNote: "# slices: the start slice is the live capture's; the phases' regions are ours (inferred from the row names)",
  phases: [
    {
      name: "lithium_rubicon_goto_phase",
      region: START,
      short: "go to Rubicon (the start)",
      comment: `the start (inferred from its name: goto, rubicon; the capture's start slice is 8), so once the party is ready the activity goes live here. One objective, lithium_goto_rubicon_objective (an incoming and a completion line, a trigger with its volume and a nav point): done when its trigger has fired (inferred from the names; trigger firing is never on the wire, so in game this wait would stall if the trigger never fires). The rubicon bundle's encounter and boss are not placed: no phase row names them (ours).`,
      objectives: ["lithium_goto_rubicon_objective"],
      body: `${READY}
lithium_goto_rubicon_objective.announce()
sleep_until(lithium_goto_rubicon_objective.reached())
lithium_goto_rubicon_objective.finish()`,
    },
    {
      name: "lithium_mesa_goto_phase",
      region: START,
      short: "go to the mesa",
      comment: `the way to the mesa (inferred from its name, goto, mesa). One objective, lithium_goto_mesa_objective (an incoming and a completion line, a trigger with its volume and a nav point): done when its trigger has fired (inferred; in game this wait would stall if the trigger never fires).`,
      objectives: ["lithium_goto_mesa_objective"],
      body: `lithium_goto_mesa_objective.announce()
sleep_until(lithium_goto_mesa_objective.reached())
lithium_goto_mesa_objective.finish()`,
    },
    {
      name: "lithium_mesa_main_phase",
      region: "mesa",
      short: "the mesa fight and the boss, the end (inferred last)",
      outro: true,
      comment: `the fight on the mesa and the end of the mission (inferred last: nothing follows it by name; the export has no end phase row). One objective, lithium_main_mesa_objective (an incoming and a completion line, no trigger of its own). The mesa bundle (${MESA}, slice set 112) places the four waves of the quest encounter (wave00, wave01, skirmish00, wave02), each once the one before is dead, and then the boss sq_spider_boss (ours: the names; which actor is the boss of the mission is not in our data). The boss is placed once the phase's boss trigger (pt_boss_trig_phase, bound to tv_boss_trig_phase) has fired or the waves are dead, whichever is first (ours: so the phase cannot stall on a trigger that never fires). The objective is done when the boss is dead. The phase's monitor pm_mesa, its location, its action point and the door lock (pt_lock_door, mesa_prox_door) are not written. The activity is completed after it: the phase waits a short time and completes the activity, and the lifetime then ends the game after the results (30 follows the #506 scripts' usage, unverified).`,
      objectives: ["lithium_main_mesa_objective"],
      trigs: ["pt_boss_trig_phase"],
      encs: [MESA],
      body: `lithium_main_mesa_objective.announce()
${MESA}.begin_waves()
sleep_until(pt_boss_trig_phase.is_triggered() or ${MESA}.waves_cleared())
${MESA}.begin_boss()
sleep_until(${MESA}.boss_cleared())
lithium_main_mesa_objective.finish()
sleep(3)  # open value: ours
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: MESA,
      id: 0x75bb76f0,
      header: `The mesa: the bundle 0x75bb76f0 (slice set 112; no name found for it). Written: the boss squad sq_spider_boss and the four waves of the quest encounter (quest_encounter_wave00, wave01, skirmish00 and wave02: their primary, secondary and anchor squads). The waves' order is ours (inferred from the names). Not written: the waves' spawner squads, the three dropship spawners (their dropship, pilot and fallback squads and paths), the door lock (pt_lock_door, tv_lock_door and mesa_prox_door), the enemy objective (mesa_encounter.ai_objective), the prefab and squad group rows, the firing areas and influencer sets: nothing says what places them.`,
      extraDecls: [`${W}_wave quest_encounter_wave00`, `${W}_wave quest_encounter_wave01`, `${W}_skirmish quest_encounter_skirmish00`, `${W}_wave_b quest_encounter_wave02`],
      body(e) {
        e.bools.push("waves_done = false");
        return `def begin_waves():
    sc_waves.wake()

script sc_waves():
    quest_encounter_wave00.place_all()
    sleep_until(quest_encounter_wave00.dead())
    quest_encounter_wave01.place_all()
    sleep_until(quest_encounter_wave01.dead())
    quest_encounter_skirmish00.place_all()
    sleep_until(quest_encounter_skirmish00.dead())
    quest_encounter_wave02.place_all()
    sleep_until(quest_encounter_wave02.dead())
    waves_done = true

def waves_cleared():
    return waves_done

${sections(e, { boss: [{ pw: ["sq_spider_boss"] }] })}`;
      },
    },
  ],
};

if (process.argv[1]?.endsWith("lithium.mjs")) console.log(JSON.stringify(buildBatch11(spec)));
