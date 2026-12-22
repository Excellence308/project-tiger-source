// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY, build } from "../strike-gen/build.mjs";
import { fnv1 } from "../strike-gen/h.mjs";
import { INTERACT_CLASS } from "./common.mjs";

export const W = "act_cosmo_m4_dome_c";
const P = "cosmo_m4_phase";
const DOMEA = "enc_dome_a_m4";
const DOMEC = "enc_dome_c_m4";

// The choreography of the two Fallen/Hive encounters as tables (ours). A beat is a number (seconds to wait) or one of:
//   ["tasks", [squad, task]...]   retask; ["bring", [squad, task]...]  task, then place
//   ["entry", monitor...]         the party's own arrival: a plain wait (a cap would spawn the squads with nobody there)
//   ["wait", monitor...]          a wait for the party to be inside any of the monitors; "past" stands for the reference's past_corridor01() (the
//                                 party at the 01d or 02 monitors, or outside) and "outside" for its outside() (the two outdoor monitors)
//   ["clearOr", squad, monitor...] the same, also ending when the squad has been reported and has fallen
//   ["downTo", squad, n]          a squad (reported alive) is down to n bodies
//   ["down", squad...]            the squads have been reported and have fallen (the encounter's squad-wait pattern)
// A task is the name the 56578 reference script gives it, written as the export's hash of the name, or a hash literal; the gaps, the tasks and the
// squad-to-monitor relations are that script's.
const T = (name) => (name.startsWith("0x") ? name : `0x${(fnv1(name) >>> 0).toString(16).toUpperCase().padStart(8, "0")}`);
// the reference's two shortcuts for a party that skips a volume: outside() and past_corridor01() (which includes outside())
const OUTSIDE = ["pm_refresh_outdoor_enc01", "pm_outdoor_enc_start"];
const PAST = ["pm_corridor01d_spawn", "pm_refresh_corridor02", ...OUTSIDE];
// The party walks in: true once anyone has been at the monitor, even if they have run on since. pm_outdoor_enc_wave02 is also crossed
// on the way in, so there only who is at it now counts.
const here = (m) => (m === "pm_outdoor_enc_wave02" ? `${m}.test_any_inside()` : `${m}.was_entered()`);
const any = (ms) => ms.flatMap((m) => (m === "past" ? PAST : m === "outside" ? OUTSIDE : [m])).map(here).join(" or ");
const beats = (e, list) => list.map((b) => {
  if (typeof b === "number") return `sleep(${b})`;
  const [kind, ...a] = b;
  const set = () => a.map(([sq, t]) => `${sq}.set_task("${T(t)}")`).join("\n    ");
  switch (kind) {
    case "tasks": return set();
    case "bring": return `${set()}\n    ${a.map(([sq]) => `${sq}.place()`).join("\n    ")}`;
    case "entry": return `sleep_until(${any(a)})`;
    case "wait": return `sleep_until(${any(a)})`;
    case "clearOr": return `sleep_until((${a[0]}.was_reported_alive() and ${a[0]}.alive_count() == 0) or ${any(a.slice(1))})`;
    case "downTo": return `sleep_until(${a[0]}.was_reported_alive() and ${a[0]}.alive_count() <= ${a[1]})`;
    case "down": return `sleep_until(${e.D(...a)})`;
    case "raw": return "seq_hive_wave_announce.start()";
    default: throw new Error(kind);
  }
}).join("\n    ");
// the squads of one side that a flow moves, in the export's row order, written as a list for set_objective loops
const inRows = (e, test) => e.rows.rows.filter((r) => r.typeId === 1 && test(r.name)).map((r) => r.name);

// A fight whose group takes single squads and elements of an array of squads (the array is declared whole; the host binds
// the elements): fight([elements..., singles...], []).
const fightMixed = (e, singles, elements) => {
  e.sq(...singles);
  for (const el of elements) e.sq(el.replace(/\[\d+\]$/, ""));
  return `fight([${[...elements, ...singles].join(", ")}], [])`;
};

export const spec = {
  world: W,
  phaseBundle: W,
  start: ["delta_n", `${P}00_array`],
  pad: 28,
  extraClasses: [[`${W}_interact`, INTERACT_CLASS(W, "Used by the o2 and finish placements.", { disarm: true })]],
  encountersComment: `The encounters are the mission's own bundles, each in the file named for its bundle (the FNV-1 of the file name is the bundle's group id; the names were recovered by hashing candidates against the export's group ids, see the README). The sequence bundle (0xf9e600a7) is not written.`,
  rootComment: `The Last Array (world ${W}; activity 172 and the activities that name the same world). The root starts nothing of its own: it declares the four phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export; the start slice, the objective order and the slice sequence come from one run of the live capture (Xbox 360, build 51539) of this same world (provenance label capture); the flow inside a phase is read from row names and is ours or inferred wherever it says so. The third phase's second objective (obj_m4_o3b) is never seen in that run and is not scripted as reached (open). It is not Bungie's script (see the README beside the scripts). The bundle lists the phases in no order. The mission's dialogue and music sequences, its cinematics and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: array is slice set 0, delta_n 48, dome_a 64, dome_c 72). One run of the live capture (Xbox 360, build 51539; label capture) shows the party start in slice 48 (the activity table's start) and move 48, 64, 72. The first phase plays in the start slice (its first objective is active in 48, its second in the slices after it); the later phases play in dome_c (72), the slice their names carry, the second phase's objective being announced again on entering 72. The phase name's own region, array (slice set 0), is never seen in that run. The capture is of one run: it gives the order and the slices, not timings, and no timing is taken from it.`,
  sliceNote: "# slices: one run of the live capture (Xbox 360, build 51539); test targets, not constants",
  phases: [
    {
      name: `${P}00_array`,
      region: "delta_n",
      short: "the array, the dome's upper level",
      comment: `the start, so once the party is ready the activity goes live here. Two objectives in the order one run of the live capture shows them: obj_m4_o1a (a trigger with no volume row, bound to the phase's location row, array; active in the start slice 48; that it is done when the party enters the area is inferred from the row names) and obj_m4_o1b (no trigger of its own; the objective's loot row, type 35, and its squad row, type 61, are not written). The dome's upper level (the bundle ${DOMEA}, served once slice 64 is entered) belongs to obj_m4_o1b (ours): its Hive and Fallen squads are placed once the party is at the upper floor's monitor and the objective is done once they are dead (nothing observed says what completes it). The wait for the party is armed before obj_m4_o1a is announced, because the party can cross that monitor before obj_m4_o1a is done. The phase's monitor pm_array is declared.`,
      objectives: ["obj_m4_o1a", "obj_m4_o1b"],
      areas: { obj_m4_o1a: "array" },
      monitors: ["pm_array"],
      decls: [["location", "array"]],
      encs: [DOMEA, DOMEC],
      body: `${READY}
${DOMEA}.open_gate()
${DOMEC}.open_auto_door()
${DOMEA}.begin_upper()
obj_m4_o1a.announce()
sleep_until(obj_m4_o1a.reached())
obj_m4_o1a.finish()
obj_m4_o1b.announce()
sleep_until(${DOMEA}.upper_cleared())
obj_m4_o1b.finish()`,
    },
    {
      name: `${P}01_dome_c`,
      region: "dome_c",
      short: "the corridors, the control room",
      comment: `the dome's corridors. One objective, obj_m4_o2 (no trigger of its own; its phase-side object is not written), announced again on entering 72: the Fallen squads of the encounter bundle ${DOMEC} in the order one run of the live capture serves them (the corridor squads, the landing, flank and raised squads, the control entrance and the control ambush), then the encounter's placement (obj_placement_m4_o2, an object with an interactable) is armed and the objective is done once it has been used (ours: what completes it is not observed).`,
      objectives: ["obj_m4_o2"],
      encs: [DOMEC],
      body: `obj_m4_o2.announce()
${DOMEC}.begin_corridors()
${DOMEC}.arm_o2()
${DOMEC}.begin_console()
sleep_until(${DOMEC}.o2_used())
${DOMEC}.o2_disarm()
obj_m4_o2.finish()`,
    },
    {
      name: `${P}02_dome_c`,
      region: "dome_c",
      short: "the terminal, the assault",
      comment: `the terminal and the Hive assault. One objective, obj_m4_o3a (no trigger of its own): the satellite event objects and the terminal device (o_hei_satellite_event_a01, o_hei_satellite_event_a02, o_terminal_invis_device) are created as it starts, and the Hive assault squads of the encounter come in the three groups one run of the live capture serves them; the objective is done once the third group is dead (ours: nothing observed says what completes it). The second objective of the phase, obj_m4_o3b, is never seen in that run and is not scripted (open). The phase's monitor pm_assault_start and volume tv_assault_start are not used by the script (what they gate is not observed); the monitor is declared.`,
      objectives: ["obj_m4_o3a"],
      monitors: ["pm_assault_start"],
      encs: [DOMEC],
      body: `obj_m4_o3a.announce()
${DOMEC}.begin_assault()
sleep_until(${DOMEC}.assault_cleared())
obj_m4_o3a.finish()`,
    },
    {
      name: `${P}_end`,
      region: "dome_c",
      short: "the finish (inferred last)",
      outro: true,
      comment: `the finish. One objective, obj_m4_finish (a volume with its own trigger, active in 72; that it is done when the party is in the volume is inferred from the row names), with the finish placement (obj_placement_m4_finish, an object with an interactable) armed as it starts (ours; what it does is not written). The phase is last (inferred from its name). The mission then ends, by our choice (nothing observed says how it ends): the lifetime ends the game after the results (30 follows the #506 scripts' usage, unverified; the restored scripts were not read for this folder). The phase's monitor pm_trigger_volume is declared.`,
      objectives: ["obj_m4_finish"],
      monitors: ["pm_trigger_volume"],
      encs: [DOMEC],
      body: `obj_m4_finish.announce()
${DOMEC}.arm_finish()
sleep_until(obj_m4_finish.reached())
${DOMEC}.disarm_finish()
obj_m4_finish.finish()
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: DOMEA,
      header: `The dome's upper level: the bundle ${DOMEA} (slice set 64), served by one run of the live capture once slice 64 is entered. Written: the three Hive squads (sq_hive_upper01 to 03) and the Fallen front, back, sniper and anchor squads (sq_fallen_upper_front01, back01, sniper01, anchors01). Which objective they belong to is ours. Written besides: the gate (o_door01), created with device position 1 as the first phase starts (the 56578 reference script's value; the reference does it at startup). The squads wait for the party at pm_players_domea_upper02. Not written: the other player monitor (pm_players_domea_upper01), the squad groups and what places any of them (trigger firing is never on the wire).`,
      body(e) {
        e.bools.push("upper_done = false");
        e.obj("o_door01");
        e.mon("pm_players_domea_upper02");
        e.decl("objective", "obj_dome_a_hive_m4");
        e.decl("objective", "obj_dome_a_fallen_m4");
        e.sq("sq_hive_upper01", "sq_hive_upper02", "sq_hive_upper03", "sq_fallen_upper_front01", "sq_fallen_upper_back01", "sq_fallen_upper_sniper01", "sq_fallen_upper_anchors01");
        // one line a squad, by name: the side in the name picks the objective
        const sides = inRows(e, (n) => /^sq_(hive_upper0[1-3]|fallen_upper_(front01|back01|sniper01|anchors01))$/.test(n)).sort()
          .map((n) => `${n}.set_objective(obj_dome_a_${n.split("_")[1]}_m4)`).join("\n    ");
        return `# The gate opens as the mission starts, with nothing to wait for (the 56578 reference script's value, 1). Each side's squads are pointed at
# their own AI objective there and then; the upper floor's squads are tasked before they are placed (a placed squad without a task stands where
# it spawned).
def open_gate():
    ${sides}
    o_door01.create()
    o_door01.set_device_position(1)

def begin_upper():
    run_upper_floor.wake()

script run_upper_floor():
    ${beats(e, [
      ["entry", "pm_players_domea_upper02"],
      ["bring", ["sq_hive_upper01", "0x185D6C4D"], ["sq_hive_upper02", "task_4"], ["sq_fallen_upper_front01", "task"], ["sq_fallen_upper_back01", "task_1"],
        ["sq_fallen_upper_sniper01", "task_5"], ["sq_fallen_upper_anchors01", "0xE52F741B"]],
      ["tasks", ["sq_hive_upper03", "task_8"]],
      17, ["tasks", ["sq_fallen_upper_front01", "task_4"]], ["bring", ["sq_hive_upper03", "task_8"]],
      ["tasks", ["sq_hive_upper01", "task"], ["sq_hive_upper02", "task"], ["sq_hive_upper03", "task"]],
      21, ["tasks", ["sq_fallen_upper_front01", "0xE52F741B"], ["sq_fallen_upper_back01", "0xE52F741B"], ["sq_fallen_upper_sniper01", "0xE52F741B"]],
      ["down", /^sq_hive_upper0[1-3]$/, "sq_fallen_upper_front01", "sq_fallen_upper_back01", "sq_fallen_upper_sniper01", "sq_fallen_upper_anchors01"],
    ])}
    upper_done = true

def upper_cleared():
    return upper_done`;
      },
    },
    {
      bundle: DOMEC,
      header: `The dome's control level: the bundle ${DOMEC} (slice set 72), served by one run of the live capture once slice 72 is entered. Written, in the order that run serves them: the corridor squads (sq_fallen_corridor01a, 01c1, 01d, 02a, 02b), the landing, corridor 01b, flank and raised squads, the control entrance squads (sq_fallen_controlentrance01, controlentrance_shanks, controlentrance_guards), the control ambush (sq_fallen_ctrlambush01 to 03), the o2 placement (obj_placement_m4_o2), the satellite event objects and terminal device (o_hei_satellite_event_a01, a02, o_terminal_invis_device), the Hive assault in three groups (the first thrall squads with a heavy, then thrall[0] with troopers 02a and b and a heavy, then thrall[1] with troopers 03a to c and a heavy) and the finish placement (obj_placement_m4_finish). Which objective each belongs to is ours; the group order is capture. The auto door (o_auto_door02) is created open (device position 1) as the mission starts (the value is the reference's, the place ours), the two satellite objects go to 0 and then 1 (3 s apart) and the o2 console to 0.28 once used, all the 56578 reference script's values and order; the console's flicker is not written. Not written: the other thrall elements (thrall[2] to [4]), the other troopers and heavies, the second thrall and landing squads (sq_hive_assault_thrall_first3, sq_t2_*, sq_ds_*), the sniper squad, the other spawn monitors (pm_*), the wave announce sequence and action points, the squad groups and what places any of them (trigger firing is never on the wire).`,
      extraDecls: [`${W}_interact obj_placement_m4_o2`, `${W}_interact obj_placement_m4_finish`],
      body(e) {
        
        e.obj("o_auto_door02", "o_hei_satellite_event_a01", "o_hei_satellite_event_a02", "o_terminal_invis_device");
        e.mon("pm_refresh_corridor01", "pm_corridor01c_spawn", "pm_corridor01d_spawn", "pm_refresh_corridor02", "pm_refresh_outdoor_enc01", "pm_outdoor_enc_start", "pm_outdoor_enc_wave02", "pm_refresh_guards01");
        e.decl("objective", "obj_dome_c_m4_fallen");
        e.decl("objective", "obj_dome_c_m4_hive");
        e.decl("sequence", "seq_hive_wave_announce");
        const fallenRows = inRows(e, (n) => /^sq_fallen_(corridor|flank|raised|landing|controlentrance|ctrlambush)/.test(n));
        const hiveRows = inRows(e, (n) => /^sq_hive_assault_/.test(n) && !/\[([2-9]|\d\d)\]$/.test(n));
        e.sq(...fallenRows, ...hiveRows.filter((n) => !n.includes("[")), "sq_hive_assault_thrall");
        return `# Each side's squads are pointed at their own AI objective as the mission starts and tasked before they are placed or moved on; without a task a
# placed squad stands where it spawned. The control level is two scripts, one per phase, that walk the tables in the generator. Not written: the
# Fallen skiff and the Hive ships (command scripts), so a squad the reference drops from a ship is placed at that moment instead.
# The auto door opens as the mission starts, with nothing to wait for: the value 1 is the 56578 reference script's, the place is ours (the
# reference does it at the bundle's startup, and the party meets this door before the control level's phase).
def open_auto_door():
    o_auto_door02.create()
    o_auto_door02.set_device_position(1)
    for sq in [${fallenRows.join(", ")}]:
        sq.set_objective(obj_dome_c_m4_fallen)
    for sq in [${hiveRows.join(", ")}]:
        sq.set_objective(obj_dome_c_m4_hive)
    ${beats(e, [["bring", ["sq_fallen_corridor01a", "t_corridor01"], ["sq_fallen_corridor01b", "task_1"], ["sq_fallen_corridor02a", "task_2"], ["sq_fallen_corridor02b", "0x3C7C73C1"]]])}

def begin_corridors():
    run_corridors.wake()

# The Fallen of the corridors, the landing, the guards and the ambush. The landing squad is placed where the skiff would set it down.
script run_corridors():
    ${beats(e, [
      6, ["tasks", ["sq_fallen_corridor01a", "task_4"]],
      ["wait", "pm_refresh_corridor01", "past"],
      ["tasks", ["sq_fallen_corridor01a", "t_corridor01"]],
      ["wait", "pm_corridor01c_spawn", "past"], ["bring", ["sq_fallen_corridor01c1", "t_corridor01_1"], ["sq_fallen_corridor01d", "t_corridor01b"]],
      ["clearOr", "sq_fallen_corridor02a", "outside"], ["tasks", ["sq_fallen_corridor02a", "t_corridor02a"], ["sq_fallen_corridor02b", "t_corridor02a"]],
      ["wait", "outside"],
      ["tasks", ...["sq_fallen_corridor01a", "sq_fallen_corridor01b", "sq_fallen_corridor01c1", "sq_fallen_corridor01d", "sq_fallen_corridor02a", "sq_fallen_corridor02b"].map((n) => [n, "task_5"])],
      ["bring", ["sq_fallen_flank01", "t_raised01"], ["sq_fallen_raised01", "0x3FB06BC8"], ["sq_fallen_landing01", "task"]],
      5, ["downTo", "sq_fallen_flank01", 1], ["tasks", ["sq_fallen_landing01", "t_flank01"], ["sq_fallen_flank01", "t_flank01"]],
      ["down", "sq_fallen_flank01"], 6,
      ["tasks", ["sq_fallen_landing01", "t_landing01"], ["sq_fallen_flank01", "t_landing01"], ["sq_fallen_raised01", "t_landing01"]],
      ["bring", ["sq_fallen_controlentrance01", "t_controlentrance01_1"], ["sq_fallen_controlentrance_shanks", "t_controlentrance01b"], ["sq_fallen_controlentrance_guards", "t_controlentrance01"]],
      ["entry", "pm_refresh_guards01"], ["tasks", ["sq_fallen_controlentrance01", "task_3"]],
      ["bring", ["sq_fallen_ctrlambush01", "t_ctrlambush"], ["sq_fallen_ctrlambush03", "t_ctrlambush"], ["sq_fallen_ctrlambush02", "t_ctrlambush"]],
      5, ["tasks", ["sq_fallen_controlentrance01", "t_controlentrance01"]],
    ])}

def arm_o2():
    obj_placement_m4_o2.arm()

def o2_used():
    return obj_placement_m4_o2.used()

def o2_disarm():
    obj_placement_m4_o2.disarm()

# the console: device position 0.28 once it is used (the 56578 reference script's value; its flicker afterwards is not written)
def begin_console():
    sc_o2_console_state.wake()

script sc_o2_console_state():
    sleep_until(obj_placement_m4_o2.used())  # ours: the console shows its state once a player has used it
    obj_placement_m4_o2._object.set_device_position(0.28)

def begin_assault():
    o_hei_satellite_event_a01.create()
    o_hei_satellite_event_a02.create()
    o_terminal_invis_device.create()
    sc_satellites.wake()
    run_hive_waves.wake()

# the two satellite objects: device position 0 as they appear, then 1 and, 3 s later, 1 (the 56578 reference script's values and
# 3 s; the reference writes the first 1 once the terminal device exists, which is here)
script sc_satellites():
    o_hei_satellite_event_a01.set_device_position(0)
    o_hei_satellite_event_a02.set_device_position(0)
    o_hei_satellite_event_a01.set_device_position(1)
    sleep(3)  # the 56578 reference script's timing
    o_hei_satellite_event_a02.set_device_position(1)

# The three Hive waves, each squad placed where its ship would drop it, with the reference's gaps and tasks. The first step is the party's arrival at
# the second monitor; the later waits are on squads that have been reported alive and have fallen.
script run_hive_waves():
    ${beats(e, [
      ["entry", "pm_outdoor_enc_wave02"], 14,
      ["bring", ["sq_hive_assault_thrall_first1", "t_thrall_1"], ["sq_hive_assault_thrall_first2", "t_thrall_1"]],
      ["raw"],
      5, ["bring", ["sq_hive_assault_heavy01a", "0x56D7ABC2"]], 3,
      ["down", "sq_hive_assault_thrall_first2"], 21,
      ["bring", ["sq_hive_assault_thrall[0]", "t_thrall_1"]], 5, ["bring", ["sq_hive_assault_trooper02a", "t_anchors"]], 3, ["bring", ["sq_hive_assault_trooper02b", "t_anchors"]],
      4, ["bring", ["sq_hive_assault_heavy02a", "task_7"]], 3,
      ["down", "sq_hive_assault_trooper02a", "sq_hive_assault_trooper02b"], 1,
      ["bring", ["sq_hive_assault_thrall[1]", "t_thrall_1"]], ["tasks", ["sq_hive_assault_trooper02a", "task_4"], ["sq_hive_assault_trooper02b", "task_4"], ["sq_hive_assault_heavy01a", "task_4"]],
      12, ["bring", ["sq_hive_assault_trooper03a", "task"]], 3, ["bring", ["sq_hive_assault_trooper03b", "task"]], 3, ["bring", ["sq_hive_assault_trooper03c", "task"]],
      5, ["bring", ["sq_hive_assault_heavy03a", "task_6"]], 14,
      ["tasks", ["sq_hive_assault_trooper03a", "task_4"], ["sq_hive_assault_trooper03b", "task_4"], ["sq_hive_assault_trooper03c", "task_4"]],
    ])}

# the phase ends once the last wave (the Knight included) has been reported and has fallen
def assault_cleared():
    return ${e.D("sq_hive_assault_trooper03a", "sq_hive_assault_trooper03b", "sq_hive_assault_trooper03c", "sq_hive_assault_heavy03a")}

def arm_finish():
    obj_placement_m4_finish.arm()

# the finish is done by the area, not by a use: its flag goes with the objective
def disarm_finish():
    obj_placement_m4_finish.disarm()`;
      },
    },
  ],
};

if (process.argv[1]?.endsWith("last_array.mjs")) console.log(JSON.stringify(build(spec)));
