// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY } from "../strike-gen/build.mjs";
import { buildBatch9, prefabClass } from "./batch9_common.mjs";
import { flow, taskHash } from "./ref_flow.mjs";

export const W = "quest_safari";
// No name was found for the mission's encounter bundle: it is a file named for its group id (ours).
const BRIDGE = "bundle_f300fb1f"; // slice 128 (raid_bridge)

// The two ambush prefabs get an objective row of their own and an arm(i, task) that sends squad i to a task once it is placed.
const withArm = ([name, text]) => [name, `${text.replace("bool last_fight = false", "objective _objective\nbool last_fight = false").trimEnd()}\n\ndef arm(i, task):\n    _squad[i].set_objective(_objective)\n    _squad[i].set_task(task)\n`];
const P2 = withArm(prefabClass(W, 2, false));
const P6 = withArm(prefabClass(W, 6, false));

const MAIN = "main_objective";
const FINALE = "objective_finale";

export const spec = {
  world: W,
  phaseBundle: W,
  start: ["headlands", "phase_headlands"],
  pad: 26,
  extraClasses: [P2, P6],
  encountersComment: `The encounters are the mission's own bundle; it has no name found, so it is a file named for its group id. Which phase and objective a squad belongs to is ours; that one run of the live capture serves it, and in which order, is capture (see the README). The slice-80 content (headlands) is another player's public instance's in that run, not ours, and is not written; the other slice bundles, among them the group 0x726e51de (its squads never change in that run, and it holds rows the 56578 export lacks), are not written.`,
  rootComment: `Wolves' Gambit (world ${W}; activity 223 and the activities that name the same world). The root starts nothing of its own: it declares the five phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export; the start slice, the objective order and the slice sequence come from one run of the live capture (Xbox 360, build 51539) of this same world (provenance label capture); the place of the first and the last phase (phase_headlands and phase_raid_bridge_end) is inferred; the flow inside a phase is read from row names and is ours or inferred wherever it says so. It is not Bungie's script (see the README beside the scripts). The bundle lists the phases in no order. The mission's dialogue and music sequences, its cinematics and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: headlands is slice set 80, warp_ruins 224, baby_ruins 16 and raid_bridge 128). One run of the live capture (Xbox 360, build 51539; label capture) shows the party start in slice 80 (public, the fixture's) and move 80, 224, 16, 128. A phase's region here is the slice set named like its phase: the first phase in headlands (80), the baby ruins phase in baby_ruins (16) and the bridge phases in raid_bridge (128); slice 224 (warp_ruins) is passed through and has no phase of its own. The capture is of one run: it gives the order and the slices, not timings, and no timing is taken from it.`,
  sliceNote: "# slices: one run of the live capture (Xbox 360, build 51539); test targets, not constants",
  phases: [
    {
      name: "phase_headlands",
      region: "headlands",
      short: "the headlands (the start, inferred)",
      comment: `the start, so once the party is ready the activity goes live here. Inferred: the phase has no objective or other row group of its own and one run of the live capture shows no objective of it; it is placed first because its name says so and it ends at once. The dialogue and music sequences and the headlands exit volume are not written.`,
      objectives: [],
      body: READY,
    },
    {
      name: "phase_baby_ruins",
      region: "baby_ruins",
      short: "the trough in the baby ruins",
      comment: `the baby ruins. One objective, trough_trigger_volume_objective (a volume with its own trigger). That it is done when its trigger has fired is inferred from the row names; trigger firing is never on the wire, so in game this wait would stall if the trigger never fires. The warp ruins' enter and exit volumes and dialogue are not written.`,
      objectives: ["trough_trigger_volume_objective"],
      body: `trough_trigger_volume_objective.announce()
sleep_until(trough_trigger_volume_objective.reached())
trough_trigger_volume_objective.finish()`,
    },
    {
      name: "phase_raid_bridge",
      region: "raid_bridge",
      short: "the vault, the trough, kill the captain",
      comment: `the bridge. Three objectives: the vault goto, the trough goto and kill_captain_generic_objective (volumes with their own triggers: done when the trigger has fired is inferred from the row names, and trigger firing is never on the wire, so in game these waits stall if a trigger never fires; the trough wait also ends when the intro wave and snipe are dead (ours: a hosted run on 21 Dec reported the vault trigger and never the bridge's trough trigger, so the trigger alone stalled the phase)). The bridge bundle's intro table (${BRIDGE}) is started first: it places the ambush a second after the outer volume is crossed. The kill-captain objective runs the guard table: the oracle nodes are not written, so the objective is done once the guards are dead (ours), and the captains are the next phase's.`,
      objectives: ["vault_trigger_volume_objective", "trough_trigger_volume_objective", "kill_captain_generic_objective"],
      encs: [BRIDGE],
      body: `${BRIDGE}.begin_intro()
vault_trigger_volume_objective.announce()
sleep_until(vault_trigger_volume_objective.reached() or trough_trigger_volume_objective.reached())
vault_trigger_volume_objective.finish()
trough_trigger_volume_objective.announce()
sleep_until(trough_trigger_volume_objective.reached() or ${BRIDGE}.is_intro_cleared())
trough_trigger_volume_objective.finish()
kill_captain_generic_objective.announce()
${BRIDGE}.begin_oracles()
sleep_until(${BRIDGE}.is_oracles_cleared())
kill_captain_generic_objective.finish()`,
    },
    {
      name: "phase_raid_bridge_boss",
      region: "raid_bridge",
      short: "kill them all",
      comment: `the end of the bridge. One objective, kill_all_generic_objective (no trigger of its own), active in slice 128. It starts the captain table of the bridge bundle after a short pause and ends a few seconds after the last captain is down. The last three squads the bridge bundle shows change in that run are placed from that table.`,
      objectives: ["kill_all_generic_objective"],
      encs: [BRIDGE],
      body: `sleep(5)
kill_all_generic_objective.announce()
${BRIDGE}.begin_captains()
sleep_until(${BRIDGE}.is_captains_cleared())
sleep(5)
kill_all_generic_objective.finish()`,
    },
    {
      name: "phase_raid_bridge_end",
      region: "raid_bridge",
      short: "the end (inferred last)",
      outro: true,
      comment: `the end of the mission. Inferred: the phase row has no objective and no other row, and one run of the live capture shows the activity complete after the kill-all objective; it is placed last. It waits two seconds and completes the activity. The lifetime then ends the game after the results (30 follows the #506 scripts' usage, unverified).`,
      objectives: [],
      body: `sleep(2)
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: BRIDGE,
      id: 0xf300fb1f,
      header: `The bridge: the bundle 0xf300fb1f (slice set 128; no name found for it). Written: the squads one run of the live capture shows change after the party enters slice 128, in that order: the intro wave prefab's six squads and the intro snipe prefab's two; the guards of the first, second and third outposts (a and b), the fourth outpost's guard a; the spear captain and his second squad; the three captains' add squads (a and b); the left captain with the first rush squad, the right captain with the second, the intro captain with the third; and the second squads of the intro, left and right captains; and the outer trigger with its volume (pt_outer), declared and not waited on (what it gates is not observed). Which objective each belongs to is ours. Not written: the dreg squads and the captain squad, the finale objective, the six vex security prefabs (destruct objects, sounds, hop-ons and filters), the damage hop-on, the two filters, the main trigger and the kill volumes, the prefabs' objectives and monitors: one run of the live capture does not show them change and what places them is not in the rows.`,
      extraDecls: [`${W}_prefab6 enc_intro_wave`, `${W}_prefab2 enc_intro_snipe`],
      body(e) {
        e.trig("pt_outer");
        e.decl("objective", MAIN);
        e.decl("objective", FINALE);
        const guards = [...[1, 2, 3, 4].map((n) => `sq_or_${n}_guard_a`), ...[1, 2, 3].map((n) => `sq_or_${n}_guard_b`)];
        e.sq(...guards, "sq_spear_cap", "sq_spear_cap_a", "sq_cap_left", "sq_cap_right", "sq_intro_cap", "sq_cap_add_1_a", "sq_cap_add_1_b", "sq_cap_add_2_a", "sq_cap_add_2_b", "sq_cap_add_3_a", "sq_cap_add_3_b", "sq_cap_add_1_rush", "sq_cap_add_2_rush", "sq_cap_add_3_rush");
        const armAmbush = (ambush, tasks) => tasks.map((t, i) => `${ambush}.arm(${i}, "${taskHash(e, MAIN, t)}")`).join("\n    ");
        const M = (sq, task) => ({ put: [sq], task });
        const F = (sq, task) => ({ put: [sq], task, objective: FINALE });
        const guardTasks = ["task_3", "task_4", "task_5", "task_6", "task_7", "task_8", "task_9"];
        const intro = flow(e, {
          entry: "begin_intro",
          objective: MAIN,
          lanes: [[{ on: "pt_outer" }, 1, "enc_intro_wave.place_all()", "enc_intro_snipe.place_all()",
            armAmbush("enc_intro_wave", ["task_1", "task_3", "task_5", "task_7", "task_9", "task_11"]), armAmbush("enc_intro_snipe", ["task", "task_2"]),
            "sleep_until(enc_intro_wave.dead() and enc_intro_snipe.dead())", { mark: "intro_cleared" }]],
        });
        // the guards land in pairs: the gaps are the ones the oracle nodes would give (the nodes are not written)
        const oracles = flow(e, {
          entry: "begin_oracles",
          objective: MAIN,
          lanes: [[M(guards[0], guardTasks[0]), 5, M(guards[1], guardTasks[1]), M(guards[2], guardTasks[2]), 5, M(guards[3], guardTasks[3]), M(guards[4], guardTasks[4]), 4,
            M(guards[5], guardTasks[5]), 4, M(guards[6], guardTasks[6]), { dead: guards }, { mark: "oracles_cleared" }]],
        });
        // the captains: one table, each captain's add pair (and the next captain's rush) sent once the one before is down; the add pairs run on a lane of their own
        const captains = flow(e, {
          entry: "begin_captains",
          objective: MAIN,
          lanes: [
            [F("sq_spear_cap", "task_5"), F("sq_spear_cap_a", "task_11"), F("sq_cap_add_1_a", "task"), F("sq_cap_add_1_b", "task_6"),
              { dead: ["sq_spear_cap"] }, F("sq_cap_add_1_rush", "task_16"), M("sq_cap_left", "task"),
              { dead: ["sq_cap_left"] }, F("sq_cap_add_2_rush", "task_16"), M("sq_cap_right", "task_1"),
              { dead: ["sq_cap_right"] }, 3.5, F("sq_cap_add_3_rush", "task_16"), M("sq_intro_cap", "task_2"),
              { dead: ["sq_intro_cap"] }, 1, { mark: "captains_cleared" }],
            [{ dead: ["sq_cap_add_1_a", "sq_cap_add_1_b"] }, F("sq_cap_add_2_a", "task_7"), F("sq_cap_add_2_b", "task_14"),
              { dead: ["sq_cap_add_2_a", "sq_cap_add_2_b"] }, F("sq_cap_add_3_a", "task_13"), F("sq_cap_add_3_b", "task_15")],
          ],
        });
        return `${intro}\n\n${oracles}\n\n${captains}`;
      },
    },
  ],
};

if (process.argv[1]?.endsWith("safari.mjs")) console.log(JSON.stringify(buildBatch9(spec)));
