// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY } from "../strike-gen/build.mjs";
import { HDR, comment } from "../strike-gen/lib.mjs";
import { buildBatch7 } from "./batch7_common.mjs";
import { INTERACT_CLASS, listenerBind } from "./common.mjs";
import { flow, taskHash } from "./ref_flow.mjs";

export const W = "mission_traitor";
// The regions are slice sets' own names (warp_ruins 224, lower_tower 96, tower 192). No name was found for the mission's two script
// bundles, nor for the one of the chasm's platforms (0x4c527387, slice set 192): each is a file named for its group id (ours).
const START = "warp_ruins";
const LOWER = "bundle_253d3c66";
const TOWER = "bundle_8a595800";
const BLOCKS = "bundle_4c527387";
const BLOCK_CLASS = `${W}_timed_block`;

const blockClass = `${HDR.trim()}
#
# es\\${W}\\${BLOCK_CLASS}.esu
#
${comment("One of the platforms over the chasm, as the bundle keeps it (rows <name>.o_block): a placement that holds one object. Our name for the class.")}

object o_block
`;

// The platforms over the chasm: one thread per position along the crossing, each driving that block of both rows. The timing is from the
// 56578 reference notes, one source; stopping at the end of a cycle is ours.
const blockThread = (i) => {
  const both = (call) => [1, 2].map((row) => `        timed_blocks_${row}[${i}].o_block.${call}`).join("\n");
  return `script timed_block_${i}():
${i ? `    sleep(${5 * i})\n` : ""}    while not blocks_stopped:
${both("create()")}
        sleep(0.5)
${both("set_device_position(1)")}
        sleep(11)
${both("set_device_position(0)")}
        sleep(3)
${both("delete_object()")}
        sleep(10)`;
};

// The elevator's controls: the lower tower's bundle holds the object pf_tower_elevator._object with its filter, whose import identifier is
// the one of the elevator objective's listener (checked here, this throws if not). It is armed while the elevator objective runs and its
// flag is cleared when the objective ends (ours: what using it does, and whether the use completes the objective, is not observed; the
// objective still ends on the squads). The shared bundle's generic pf_ia_interact (0x8cc31436) is not armed: nothing in this world's rows
// pairs it with an objective.
listenerBind(W, W, "phase_lower_tower_elevator", "pf_tower_elevator", "pf_tower_elevator", 0x253d3c66);

const elevatorControls = `# The elevator's controls (ours: what using them does is not written): armed while the elevator objective runs, cleared when it ends.
def arm_elevator():
    pf_tower_elevator.arm()

def disarm_elevator():
    pf_tower_elevator.disarm()`;

const G = (o) => `${o}.announce()\nsleep_until(${o}.reached())\n${o}.finish()`;

export const spec = {
  world: W,
  phaseBundle: W,
  start: [START, "phase_lower_tower_main"],
  pad: 26,
  extraClasses: [[BLOCK_CLASS, blockClass], [`${W}_interact`, INTERACT_CLASS(W, "Used by the tower elevator's controls (pf_tower_elevator, in the lower tower's bundle).", { disarm: true })]],
  encountersComment: `The encounters are the mission's own bundles; none has a name found, so each is a file named for its group id. Which phase and objective a squad belongs to is ours; that one run of the live capture serves it, and in which order, is capture (see the README). The bundle served on the entry to slice 192 that holds the chasm's platforms (0x4c527387) is written too; its two volume rows are not.`,
  rootComment: `Queen's Ransom (world ${W}; activity 218 and the activities that name the same world). The root starts nothing of its own: it declares the six phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export; the start slice, the objective order and the slice sequence come from one run of the live capture (Xbox 360, build 51539) of this same world (provenance label capture); the flow inside a phase is read from row names and is ours or inferred wherever it says so. It is not Bungie's script (see the README beside the scripts). The bundle lists the phases in no order; the order here is the one that run shows them in, and the last phase (tower_outro) is inferred. The start slice and the slice after it (224 and 32) are served by public hosts and are not part of the mission script. The mission's dialogue and music sequences, its cinematics and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: warp_ruins is slice set 224, lower_tower 96 and tower 192). One run of the live capture (Xbox 360, build 51539; label capture) shows the party start in slice 224 and move 224, 32, 96, 192. A phase's region here is the slice its first objective is served in: the first phase in warp_ruins, the elevator and ascent phases in lower_tower and the rest in tower. The capture is of one run: it gives the order and the slices, not timings, and no timing is taken from it.`,
  sliceNote: "# slices: one run of the live capture (Xbox 360, build 51539); test targets, not constants",
  phases: [
    {
      name: "phase_lower_tower_main",
      region: START,
      short: "enter the lower tower (the start)",
      comment: `the start, so once the party is ready the activity goes live here. One objective, pf_enter_lower_tower (a goto: done once its own trigger has fired; trigger firing is never on the wire), active in the start slice. The phase's warp-ruins location and player monitor and the bundle's music-cue trigger (pt_venus_m09_cue1_alt2, with its volume; its row carries no phase prefix) are declared; what they gate is not observed. The bridge guardian filter and the dialogue and music sequences are not written.`,
      objectives: ["pf_enter_lower_tower"],
      decls: [["location", "warp_ruins"]],
      monitors: ["warp_ruins_player_monitor"],
      instances: [["trigger_volume", "tv_venus_m09_cue1_alt2"], ["player_trigger", "pt_venus_m09_cue1_alt2 bind(tv_venus_m09_cue1_alt2)"]],
      body: `${READY}
${G("pf_enter_lower_tower")}`,
    },
    {
      name: "phase_lower_tower_elevator",
      region: "lower_tower",
      short: "eliminate the vanguard, the tower elevator",
      comment: `the lower tower. Two objectives, in the order one run of the live capture shows them: pf_eliminate_vanguard, then pf_tower_elevator. The phase makes its invisible networked device at position 0, runs the vanguard fight (the squads of the lower tower's bundle) and ends the first objective when the table's last step has the vanguard dead. The second objective arms the lift console; the lift sequence starts once the console is used, or after 300 s (ours: a console nobody uses must not hold the objective), and the objective ends when the lift is up. The elevator's object and device are driven from the bundle's table.`,
      objectives: ["pf_eliminate_vanguard", "pf_tower_elevator"],
      decls: [["object", "invisible_device_networked"]],
      encs: [LOWER],
      body: `invisible_device_networked.create()
invisible_device_networked.set_device_position(0)
pf_eliminate_vanguard.announce()
${LOWER}.begin_vanguard()
sleep_until(${LOWER}.is_vanguard_cleared())
pf_eliminate_vanguard.finish()
pf_tower_elevator.announce()
${LOWER}.arm_elevator()
sleep_until(${LOWER}.elevator_used())
${LOWER}.disarm_elevator()
${LOWER}.begin_lift()
sleep_until(${LOWER}.is_lift_up())
pf_tower_elevator.finish()`,
    },
    {
      name: "phase_tower_cross",
      region: "lower_tower",
      short: "ascend the tower, cross the chasm",
      comment: `the ascent. Two objectives in the order one run of the live capture shows them: pf_ascend_tower (a goto, active in slice 96 and then 192) and pf_cross_chasm (a goto, active in slice 192). The chasm table of the tower's bundle is started at the first objective: it places the servitors and gives each of the three skiff volumes a Vex cloud and a pack. The chasm's platforms (the blocks bundle) start with it and keep running after the crossing objective (one player ends it; the others still have to cross); neither objective waits on them. The phase's lower-tower location and its monitor are declared; the monitor's use is not observed.`,
      objectives: ["pf_ascend_tower", "pf_cross_chasm"],
      decls: [["location", "lower_tower"]],
      monitors: ["pm_lower_tower"],
      encs: [TOWER, BLOCKS],
      body: `${TOWER}.begin_chasm()
${BLOCKS}.begin_blocks()
pf_ascend_tower.announce()
sleep_until(pf_ascend_tower.reached())
pf_ascend_tower.finish()
pf_cross_chasm.announce()
sleep_until(pf_cross_chasm.reached())
pf_cross_chasm.finish()`,
    },
    {
      name: "phase_tower_find",
      region: "tower",
      short: "find the boss",
      comment: `the top. One objective, pf_find_boss (a goto), active in slice 192; it is done once its trigger has fired (trigger firing is never on the wire). The phase begins the chasm's platforms again, which changes nothing while they run and brings them back after a hard wipe here.`,
      objectives: ["pf_find_boss"],
      encs: [TOWER, BLOCKS],
      body: `${BLOCKS}.begin_blocks()
pf_find_boss.announce()
sleep_until(pf_find_boss.reached())
pf_find_boss.finish()`,
    },
    {
      name: "phase_tower_kill",
      region: "tower",
      short: "kill the boss",
      comment: `the boss. One objective, pf_kill_boss (no trigger of its own), active in slice 192. After a short pause the phase starts the boss table of the tower's bundle (boss and escorts, the servitors' new task, the shanks) and ends the objective a little after the boss is counted as taken (under 5% health, also requiring squad defeat unless capture is enabled). The skiff triggers and the third spawn trigger of the bundle (pt_skiff01 to pt_skiff03, pt_spawn03) are declared; what they gate is not observed. The chasm's platforms are begun again as in the phase before, and stopped once the objective is done: the mission then only ends, so nobody has to cross any more.`,
      objectives: ["pf_kill_boss"],
      encs: [TOWER, BLOCKS],
      body: `${BLOCKS}.begin_blocks()
sleep(3)
${TOWER}.begin_boss()
pf_kill_boss.announce()
sleep_until(${TOWER}.is_boss_captured())
sleep(2)
pf_kill_boss.finish()
${BLOCKS}.stop_blocks()`,
    },
    {
      name: "phase_tower_outro",
      region: "tower",
      short: "the end (inferred last)",
      outro: true,
      comment: `the end of the mission. Inferred: the phase row has no objective and no other row, and nothing observable says what it does; it is placed last because its name says so. With capture enabled the tower dialogue runs before the four-second wait and completion (56578 timing). The lifetime then ends the game after the results (30 follows the #506 scripts' usage, unverified).`,
      objectives: [],
      instances: [["sequence", "tower_done_dialog"]],
      encs: [TOWER],
      body: `if ${TOWER}.uses_capture():
    tower_done_dialog.start()
    sleep_until(tower_done_dialog.is_done())
sleep(4)
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: LOWER,
      id: 0x253d3c66,
      extraDecls: [`${W}_interact pf_tower_elevator`],
      header: `The lower tower: the bundle 0x253d3c66 (slice set 96; no name found for it). begin_vanguard() runs the vanguard fight from one table: what is placed at once, what each of the three volumes adds, and the count of dead that ends the objective. begin_lift() runs the lift once the console has been used. The console's controls (pf_tower_elevator) are armed while the elevator objective runs. Not written: the cloud's fade, the candy objects, the shield controller beyond its device position.`,
      body(e) {
        const O = "obj_lower_tower_m09";
        e.decl("objective", O);
        e.sq("sq_fallen_btm01", "sq_fallen_sniper", "sq_fallen_reinf_left", "sq_fallen_reinf_right", "sq_major_captain", "sq_major_vandal_blade", "sq_fallen_entrance", "sq_vex_btm01", "sq_vex_btm02", "sq_vex_btm03", "sq_cloud");
        e.trig("pt_goblins_advance", "pt_cloud", "pt_blade_vandals");
        e.obj("o_bridge_lock_cage", "o_gravlift_shield_controller");
        const vanguard = ["sq_major_captain", "sq_major_vandal_blade", "sq_fallen_sniper", "sq_fallen_reinf_left", "sq_fallen_reinf_right"];
        const fight = flow(e, {
          entry: "begin_vanguard",
          objective: O,
          lanes: [
            // placed at once
            ["o_gravlift_shield_controller.create()", { put: ["sq_fallen_btm01"], task: 0xF9F77430 }, { put: ["sq_fallen_entrance"], task: "fallen_entrance" }, { put: ["sq_major_vandal_blade"], task: "anchor_back" },
              { put: ["sq_major_captain"], task: "major_captain" }, { put: ["sq_vex_btm01"], task: "harpies_goblins" }, { put: ["sq_vex_btm02"], task: "advance" }],
            // the reinforcements and the end of the fight: they come at their volume
            [{ on: "pt_cloud" }, { put: ["sq_vex_btm03"], task: 0x29F4E622 }, { put: ["sq_cloud", "sq_fallen_reinf_left", "sq_fallen_reinf_right"], task: "fallen_btm" },
              { put: ["sq_fallen_sniper"], task: 0x3E6545DC }, 1, { dead: vanguard }, { mark: "vanguard_cleared" }],
            // the two retasks, each at its volume
            [{ on: "pt_blade_vandals" }, { set: ["sq_major_vandal_blade"], task: "anchor_front" }],
            [{ on: "pt_goblins_advance" }, { set: ["sq_vex_btm02"], task: "goblins" }],
          ],
        });
        const lift = flow(e, {
          entry: "begin_lift",
          objective: O,
          lanes: [[2, "pf_tower_elevator._object.set_device_position(0.1)", "o_bridge_lock_cage.create()", 3, "pf_tower_elevator._object.set_device_position(1)",
            2, "o_bridge_lock_cage.set_device_position(1)", "o_gravlift_shield_controller.set_device_position(1)", 1, "o_bridge_lock_cage.delete_object()", { mark: "lift_up" }]],
        });
        return `${elevatorControls}

${fight}

def elevator_used():
    return pf_tower_elevator.used()

${lift}`;
      },
    },
    {
      bundle: TOWER,
      id: 0x8a595800,
      header: `The tower: the bundle 0x8a595800 (slice set 192; no name found for it). begin_chasm() puts the servitors on their task and gives each of the three skiff volumes a Vex cloud and a Fallen pack; begin_boss() runs the boss from one table (boss and cloud, the servitors' new task, the escorts, the shanks). The boss counts as taken once his health is under a twentieth and, unless D1_SCRIPTS_SKOLAS_CAPTURE is enabled, his squad has fallen. With capture enabled the 56578 performance starts at that health threshold. Not written: the boss's two stages, the stand-down after the capture, the mid platform's cloud, the skiffs' flights, the captain's squads.`,
      body(e) {
        const O = "obj_tower_m09";
        e.decl("objective", O);
        e.trig("pt_skiff01", "pt_skiff02", "pt_skiff03");
        e.sq("sq_top_front01", "sq_top_side01", "sq_back_platform", "sq_top_anchor", "sq_servitor01", "sq_servitor02", "sq_boss", "sq_boss_skiff01", "sq_boss_skiff02", "sq_boss_adds01", "sq_boss_adds02", "sq_shanks_top", "cloud_bridge_squad", "cloud_neck_squad", "cloud_bend_squad", "cloud_end_squad");
        e.member("sq_boss__ultra_captain");
        e.decl("performance", "boss_capture_performance");
        const chasm = flow(e, {
          entry: "begin_chasm",
          objective: O,
          lanes: [
            [{ put: ["sq_servitor01", "sq_servitor02"], task: "servitors" }],
            [{ on: "pt_skiff01" }, { put: ["cloud_bridge_squad"], task: null }, { put: ["sq_top_front01"], task: "follow" }],
            [{ on: "pt_skiff02" }, { put: ["cloud_neck_squad"], task: null }, { put: ["sq_top_side01"], task: "boss_adds" }, 3, { put: ["sq_top_anchor"], task: "shanks_btm" }],
            [{ on: "pt_skiff03" }, { put: ["cloud_bend_squad"], task: null }, { put: ["sq_back_platform"], task: "top_front" }],
          ],
        });
        const boss = flow(e, {
          entry: "begin_boss",
          objective: O,
          lanes: [
            [{ put: ["cloud_end_squad"], task: null }, { put: ["sq_boss"], task: 0x7C9DA825 }, 7, { set: ["sq_boss"], task: "boss_health_low" }, { set: ["sq_servitor01", "sq_servitor02"], task: "boss_back" },
              { put: ["sq_boss_skiff01", "sq_boss_skiff02"], task: "boss_adds" }, 7, { put: ["sq_shanks_top"], task: 0x3995B69E },
              "sleep_until(sq_boss__ultra_captain.get_health_fraction() < 0.05)", // The 5 %, the performance, the cue and the waits come from our notes on this mission, not from a 56578 capture. The kill gate stays the default.
              "if sq_boss.capture_enabled():",
              '    boss_capture_performance.start_performance("0xEF912B79")',
              "else:",
              "    sleep_until(squads_dead([sq_boss], []))",
              { mark: "boss_captured" },
              "if sq_boss.capture_enabled():",
              "    sleep(9)",
              '    sq_boss.set_task("' + taskHash(e, O, "boss") + '")',
              "    sleep(12)",
              '    boss_capture_performance.cue_performance("0xB6622307")'],
            [15, { put: ["sq_boss_adds01"], task: "shanks_mid" }],
            [14, { put: ["sq_boss_adds02"], task: "shanks_mid" }],
          ],
        });
        return `${chasm}\n\n${boss}\n\ndef uses_capture():\n    return sq_boss.capture_enabled()`;
      },
    },
    {
      bundle: BLOCKS,
      id: 0x4c527387,
      extraDecls: [1, 2].map((row) => `static_array<${BLOCK_CLASS}, 5> timed_blocks_${row}`),
      header: `The platforms over the chasm: the bundle 0x4c527387 (slice set 192; no name found for it), two rows of five. begin_blocks() runs them until stop_blocks(): the two rows run in step, block i starts 5*i s after block 0, and each cycle creates the block, sets its device position to 1 after 0.5 s, back to 0 after 11 s, deletes it 3 s later and waits 10 s. The timing is from the 56578 reference notes, one source; we have not observed it. That a block is solid at position 1 is an assumption. They run from the crossing phase to the end of the boss fight (the crossing objective is ended by one player, and the others still have to cross); stop_blocks() is called once the boss objective is done, after which the mission only ends. Then no block is created: one already up finishes its cycle (position 0, then deleted). A hard wipe starts this bundle again with the phase, and each phase from the crossing to the boss calls begin_blocks() (a no-op while they run), so the cycle runs again; a late joiner gets the rows as they are. Not written: the bundle's two volumes (spawnoverridevolume, dangerous_volume).`,
      body(e) {
        e.bools.push("blocks_running = false", "blocks_stopped = false");
        const wake = [0, 1, 2, 3, 4].map((i) => `    timed_block_${i}.wake()`).join("\n");
        // waking a running thread starts it over, so only the first call wakes them (the flag is fresh after a hard wipe rebuilds the bundle)
        return [`def begin_blocks():\n    if not blocks_running:\n        blocks_running = true\n${wake.replace(/^/gm, "    ")}`, "def stop_blocks():\n    blocks_stopped = true", ...[0, 1, 2, 3, 4].map(blockThread)].join("\n\n");
      },
    },
  ],
};

if (process.argv[1]?.endsWith("traitor.mjs")) console.log(JSON.stringify(buildBatch7(spec)));
