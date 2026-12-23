// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY, build } from "../strike-gen/build.mjs";
import { fnv1 } from "../strike-gen/h.mjs";
import { INTERACT_CLASS } from "./common.mjs";
import { SHIP_RUNTIME, flyIn, flyOut } from "./moon_ship.mjs";

export const W = "act_cosmo_m4_dome_c";
const P = "cosmo_m4_phase";
const DOMEA = "enc_dome_a_m4";
const DOMEC = "enc_dome_c_m4";
// The sequence bundle (group id 0xf9e600a7; no name found for it): the Ghost's lines and the music.
const LINES = "bundle_f9e600a7";
const SKIFF = "sq_ds_fallen_landing01__dropship";
const SHIP = (n) => `sq_ds_hive_assault0${n}__dropship`;
const PASS = "0xE06C034F"; // the ability the Hive ships are given on the way in (the 56578 reference notes')

// The choreography of the two Fallen/Hive encounters as tables (ours). A beat is a number (seconds to wait) or one of:
//   ["tasks", [squad, task]...]   retask; ["bring", [squad, task]...]  task, then place
//   ["entry", monitor...]         the party's own arrival: a plain wait (a cap would spawn the squads with nobody there)
//   ["wait", monitor...]          a wait for the party to be inside any of the monitors; "past" stands for the reference's past_corridor01() (the
//                                 party at the 01d or 02 monitors, or outside) and "outside" for its outside() (the two outdoor monitors)
//   ["clearOr", squad, monitor...] the same, also ending when the squad has been reported and has fallen
//   ["downTo", squad, n]          a squad (reported alive) is down to n bodies, or the shared squad wait gives it up
//   ["down", squad...]            the squads have been reported and have fallen (the encounter's squad-wait pattern)
//   ["raw", line]                 a line written as it is
// A task is the name the 56578 reference notes give it, written as the export's hash of the name, or a hash literal; the gaps, the tasks and the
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
    case "downTo": return `sleep_until((${a[0]}.was_reported_alive() and ${a[0]}.alive_count() <= ${a[1]}) or squad_gone(${a[0]}))`;
    case "down": return `sleep_until(${e.D(...a)})`;
    case "raw": return a[0];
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
  rootComment: `The Last Array (world ${W}; activity 172 and the activities that name the same world). The root starts nothing of its own: it declares the four phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export; the start slice, the objective order and the slice sequence come from one run of the live capture (Xbox 360, build 51539) of this same world (provenance label capture); the flow inside a phase is read from row names and is ours or inferred wherever it says so. The third phase's second objective (obj_m4_o3b) is never seen in that run and is not scripted as reached (open). It is not Bungie's script (see the README beside the scripts). The bundle lists the phases in no order. The Ghost's lines and the music are written (the sequence bundle); cinematics and checkpoints are not.`,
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
      encs: [DOMEA, DOMEC, LINES],
      body: `${READY}
${LINES}.begin_lines()
${DOMEA}.open_gate()
${DOMEC}.open_auto_door()
${DOMEA}.begin_upper()
obj_m4_o1a.announce()
sleep_until(obj_m4_o1a.reached())
obj_m4_o1a.finish()
obj_m4_o1b.announce()
sleep_until(${DOMEA}.fallen_cleared())
${LINES}.array_line()
sleep_until(${DOMEA}.upper_cleared())
${LINES}.codes_lines()
obj_m4_o1b.finish()
sleep(3)  # the 56578 reference notes' timing`,
    },
    {
      name: `${P}01_dome_c`,
      region: "dome_c",
      short: "the corridors, the control room",
      comment: `the dome's corridors. One objective, obj_m4_o2 (no trigger of its own; its phase-side object is not written), announced again on entering 72: the Fallen squads of the encounter bundle ${DOMEC} in the order one run of the live capture serves them (the corridor squads, the landing, flank and raised squads, the control entrance and the control ambush), then the encounter's placement (obj_placement_m4_o2, an object with an interactable) is armed and the objective is done once it has been used (ours: what completes it is not observed).`,
      objectives: ["obj_m4_o2"],
      encs: [DOMEC, LINES],
      body: `${LINES}.corridor_lines()
obj_m4_o2.announce()
${DOMEC}.begin_corridors()
${DOMEC}.arm_o2()
${DOMEC}.begin_console()
sleep_until(${DOMEC}.o2_used())
${DOMEC}.o2_disarm()
${LINES}.console_lines()
obj_m4_o2.finish()
sleep(6)  # the 56578 reference notes' timing`,
    },
    {
      name: `${P}02_dome_c`,
      region: "dome_c",
      short: "the terminal, the assault",
      comment: `the terminal and the Hive assault. One objective, obj_m4_o3a (no trigger of its own): the terminal device (o_terminal_invis_device) is created as it starts and the objective is announced 5 s later (the 56578 reference notes' gap), the two satellite event objects turn, and the Hive assault squads of the encounter come in the three groups one run of the live capture serves them; the objective is done once the third group is dead (ours: nothing observed says what completes it). The second objective of the phase, obj_m4_o3b, is never seen in that run and is not scripted (open). The Ghost's lines of this phase are called here. The phase's monitor pm_assault_start and volume tv_assault_start are not used by the script (what they gate is not observed); the monitor is declared.`,
      objectives: ["obj_m4_o3a"],
      monitors: ["pm_assault_start"],
      encs: [DOMEC, LINES],
      defs: `# the Ghost's two lines of the assault: the party outside, then the third ship in (the 56578 reference notes' steps)
script sc_assault_lines():
    sleep_until(${DOMEC}.party_at_exit())
    ${LINES}.assault_line()
    sleep_until(${DOMEC}.third_ship_seen())
    ${LINES}.ship_line()`,
      body: `${DOMEC}.begin_assault()
${LINES}.terminal_line()
sc_assault_lines.wake()
sleep(5)  # the 56578 reference notes' timing: the terminal appears, then the objective
obj_m4_o3a.announce()
${LINES}.music(31)
sleep_until(${DOMEC}.assault_cleared())
${LINES}.music(63)
sleep(2)  # the 56578 reference notes' timing
${LINES}.defended_lines()
sleep(2)  # the 56578 reference notes' timing
obj_m4_o3a.finish()`,
    },
    {
      name: `${P}_end`,
      region: "dome_c",
      short: "the finish (inferred last)",
      outro: true,
      comment: `the finish. One objective, obj_m4_finish (a volume with its own trigger, active in 72; that it is done when the party is in the volume is inferred from the row names), with the finish placement (obj_placement_m4_finish, an object with an interactable) armed as it starts (ours; what it does is not written). The phase is last (inferred from its name). The mission then ends, by our choice (nothing observed says how it ends): the lifetime ends the game after the results (30 follows the #506 scripts' usage, unverified). The phase's monitor pm_trigger_volume is declared.`,
      objectives: ["obj_m4_finish"],
      monitors: ["pm_trigger_volume"],
      encs: [DOMEC, LINES],
      defs: `# back in the control room: once the party has been out of it and is in again, two seconds, the Ghost, then Rasputin
# twelve seconds on (the 56578 reference notes' steps and timing; nothing here holds the mission)
script sc_return():
    sleep_until(not pm_trigger_volume.test_any_inside())
    sleep_until(pm_trigger_volume.test_any_inside())
    sleep(2)
    ${LINES}.return_line()
    sleep(12)
    ${LINES}.broadcast()`,
      body: `${LINES}.way_back_line()
sc_return.wake()
obj_m4_finish.announce()
${DOMEC}.arm_finish()
sleep_until(obj_m4_finish.reached())
${LINES}.outro_lines()
${DOMEC}.disarm_finish()
obj_m4_finish.finish()
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: DOMEA,
      header: `The dome's upper level: the bundle ${DOMEA} (slice set 64), served by one run of the live capture once slice 64 is entered. Written: the three Hive squads (sq_hive_upper01 to 03) and the Fallen front, back, sniper and anchor squads (sq_fallen_upper_front01, back01, sniper01, anchors01). Which objective they belong to is ours. Written besides: the gate (o_door01), created with device position 1 as the first phase starts (the 56578 reference notes' value; the reference does it at startup). The squads wait for the party at pm_players_domea_upper02. Not written: the other player monitor (pm_players_domea_upper01), the squad groups and what places any of them (trigger firing is never on the wire).`,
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
        return `# The gate opens as the mission starts, with nothing to wait for (the 56578 reference notes' value, 1). Each side's squads are pointed at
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
    return upper_done

# the four Fallen squads alone: the Ghost speaks once they are down
def fallen_cleared():
    return ${e.D("sq_fallen_upper_front01", "sq_fallen_upper_back01", "sq_fallen_upper_sniper01", "sq_fallen_upper_anchors01")}`;
      },
    },
    {
      bundle: DOMEC,
      header: `The dome's control level: the bundle ${DOMEC} (slice set 72), served by one run of the live capture once slice 72 is entered. Written, in the order that run serves them: the corridor squads (sq_fallen_corridor01a, 01c1, 01d, 02a, 02b), the landing, corridor 01b, flank and raised squads, the control entrance squads (sq_fallen_controlentrance01, controlentrance_shanks, controlentrance_guards), the control ambush (sq_fallen_ctrlambush01 to 03), the o2 placement (obj_placement_m4_o2), the satellite event objects and terminal device (o_hei_satellite_event_a01, a02, o_terminal_invis_device), the Hive assault in three groups (the first thrall squads with a heavy, then thrall[0] with troopers 02a and b and a heavy, then thrall[1] with troopers 03a to c and a heavy) and the finish placement (obj_placement_m4_finish). Which objective each belongs to is ours; the group order is capture. The Fallen skiff (sq_ds_fallen_landing01) comes in as the corridors start and leaves after the landing squad is placed; two Hive ships (sq_ds_hive_assault02, 03) cross the dome and a third (01) comes and goes with each wave. Their paths, abilities, order and gaps are the 56578 reference notes'; they fly through the shared ship helpers, which leave out the flag and facing steps. They are scenery: the drop from a ship is not sent yet (the activity host has no encoding for it), so nothing is lowered and every squad is placed and appears at its own spawn points. The auto door (o_auto_door02) is created open (device position 1) and the two satellite objects at 0 as the mission starts (the values are the reference's, the place of the door ours); the satellites go to 1 (3 s apart) once the terminal is made and the o2 console to 0.28 once used; the console's and terminal's flicker is not written. Not written, since neither the rows nor the reference notes say what places them: the other thrall elements (thrall[2] to [4]), sq_hive_assault_thrall_first3, the other troopers and heavies (02c, 03d, heavy01b, 02b, 03b), the sq_t2_* squads, the sniper squad (sq_fallen_sniper01), corridor01c2, the other spawn and pressure monitors (pm_spawn_guards01, pm_hive_anchors_*), the action points, the kill volume and the squad groups (trigger firing is never on the wire).`,
      extraDecls: ["c_command_script __cs", `${W}_interact obj_placement_m4_o2`, `${W}_interact obj_placement_m4_finish`],
      body(e) {
        
        e.obj("o_auto_door02", "o_hei_satellite_event_a01", "o_hei_satellite_event_a02", "o_terminal_invis_device");
        e.mon("pm_refresh_corridor01", "pm_corridor01c_spawn", "pm_corridor01d_spawn", "pm_refresh_corridor02", "pm_refresh_outdoor_enc01", "pm_outdoor_enc_start", "pm_outdoor_enc_wave02", "pm_refresh_guards01");
        e.decl("objective", "obj_dome_c_m4_fallen");
        e.decl("objective", "obj_dome_c_m4_hive");
        e.decl("sequence", "seq_hive_wave_announce");
        const fallenRows = inRows(e, (n) => /^sq_fallen_(corridor|flank|raised|landing|controlentrance|ctrlambush)/.test(n));
        const hiveRows = inRows(e, (n) => /^sq_hive_assault_/.test(n) && !/\[([2-9]|\d\d)\]$/.test(n));
        e.sq(...fallenRows, ...hiveRows.filter((n) => !n.includes("[")), "sq_hive_assault_thrall");
        e.sq("sq_ds_fallen_landing01", "sq_ds_hive_assault01", "sq_ds_hive_assault02", "sq_ds_hive_assault03");
        for (const n of [SKIFF, SHIP(1), SHIP(2), SHIP(3)]) e.member(n);
        for (const n of ["fallen_landing01_enter", "fallen_landing01", "hive_assault01_enter", "hive_assault01_exit", "hive_assault02", "hive_assault03", "hive_assault03_enter", "hive_assault03_exit"]) e.decl("control_point_set", `cps_ds_${n}`);
        return `# Each side's squads are pointed at their own AI objective as the mission starts and tasked before they are placed or moved on; without a task a
# placed squad stands where it spawned. The control level is two scripts, one per phase, that walk the tables in the generator. The ships are
# scenery: the drop from a ship is not sent yet, so every squad is placed and appears at its own spawn points.
# The auto door opens as the mission starts, with nothing to wait for: the value 1 is the 56578 reference notes', the place is ours (the
# reference does it at the bundle's startup, and the party meets this door before the control level's phase).
def open_auto_door():
    o_auto_door02.create()
    o_auto_door02.set_device_position(1)
    for satellite in [o_hei_satellite_event_a01, o_hei_satellite_event_a02]:
        satellite.create()
        satellite.set_device_position(0)
    for sq in [${fallenRows.join(", ")}]:
        sq.set_objective(obj_dome_c_m4_fallen)
    for sq in [${hiveRows.join(", ")}]:
        sq.set_objective(obj_dome_c_m4_hive)
    ${beats(e, [["bring", ["sq_fallen_corridor01a", "t_corridor01"], ["sq_fallen_corridor01b", "task_1"], ["sq_fallen_corridor02a", "task_2"], ["sq_fallen_corridor02b", "0x3C7C73C1"]]])}

${SHIP_RUNTIME}

# the skiff leaves over the two points of the landing's path (the 56578 reference notes' steps)
def skiff_out(pilot, path):
    __cs.clear()
    __cs.move_to(path, 0, false)
    __cs.move_to(path, 1, false)
    __cs.ability("dropship", "exit_25")
    pilot.execute(__cs)

def begin_corridors():
    run_corridors.wake()

# The Fallen of the corridors, the landing, the guards and the ambush. The landing squad is placed as the skiff is over the landing (the skiff does not carry it: drops are not sent yet).
script run_corridors():
    ${beats(e, [
      3, ["raw", flyIn(SKIFF, "cps_ds_fallen_landing01_enter", "enter_90", 0, true)], 3, ["tasks", ["sq_fallen_corridor01a", "task_4"]],
      ["wait", "pm_refresh_corridor01", "past"],
      ["tasks", ["sq_fallen_corridor01a", "t_corridor01"]],
      ["wait", "pm_corridor01c_spawn", "past"], ["bring", ["sq_fallen_corridor01c1", "t_corridor01_1"], ["sq_fallen_corridor01d", "t_corridor01b"]],
      ["clearOr", "sq_fallen_corridor02a", "outside"], ["tasks", ["sq_fallen_corridor02a", "t_corridor02a"], ["sq_fallen_corridor02b", "t_corridor02a"]],
      ["wait", "outside"],
      ["tasks", ...["sq_fallen_corridor01a", "sq_fallen_corridor01b", "sq_fallen_corridor01c1", "sq_fallen_corridor01d", "sq_fallen_corridor02a", "sq_fallen_corridor02b"].map((n) => [n, "task_5"])],
      ["bring", ["sq_fallen_flank01", "t_raised01"], ["sq_fallen_raised01", "0x3FB06BC8"], ["sq_fallen_landing01", "task"]],
      5, ["raw", `skiff_out(${SKIFF}, cps_ds_fallen_landing01)`], ["downTo", "sq_fallen_flank01", 1], ["tasks", ["sq_fallen_landing01", "t_flank01"], ["sq_fallen_flank01", "t_flank01"]],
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

# the console: device position 0.28 once it is used (the 56578 reference notes' value; its flicker afterwards is not written)
def begin_console():
    sc_o2_console_state.wake()

script sc_o2_console_state():
    sleep_until(obj_placement_m4_o2.used())  # ours: the console shows its state once a player has used it
    obj_placement_m4_o2._object.set_device_position(0.28)

def begin_assault():
    o_terminal_invis_device.create()
    sc_satellites.wake()
    run_hive_waves.wake()

# the two satellite objects: 1 and, 3 s later, 1, once the terminal device exists (the 56578 reference notes' values and 3 s)
script sc_satellites():
    o_hei_satellite_event_a01.set_device_position(1)
    sleep(3)  # the 56578 reference notes' timing
    o_hei_satellite_event_a02.set_device_position(1)

# The three Hive waves with the reference's gaps and tasks. Its ships fly as scenery on their timing (two cross the dome, a third comes and goes
# with each wave); the drop from a ship is not sent yet, so every squad is placed and appears at its own spawn points. The first step is the party's arrival at the second monitor; the later waits are on squads that have been reported alive and
# have fallen.
script run_hive_waves():
    ${beats(e, [
      ["entry", "pm_outdoor_enc_wave02"],
      ["raw", flyIn(SHIP(2), "cps_ds_hive_assault02", PASS, 1)], 1,
      ["raw", flyIn(SHIP(3), "cps_ds_hive_assault03", PASS, 1)], 1,
      ["raw", flyIn(SHIP(1), "cps_ds_hive_assault01_enter", PASS)], 12,
      ["bring", ["sq_hive_assault_thrall_first1", "t_thrall_1"], ["sq_hive_assault_thrall_first2", "t_thrall_1"]],
      ["raw", "seq_hive_wave_announce.start()"],
      5, ["bring", ["sq_hive_assault_heavy01a", "0x56D7ABC2"]], 3,
      ["raw", flyOut(SHIP(1), "cps_ds_hive_assault01_exit", "exit_1")],
      ["down", "sq_hive_assault_thrall_first2"], 13,
      ["raw", flyIn(SHIP(1), "cps_ds_hive_assault01_enter", PASS)], 8,
      ["bring", ["sq_hive_assault_thrall[0]", "t_thrall_1"]], 5, ["bring", ["sq_hive_assault_trooper02a", "t_anchors"]], 3, ["bring", ["sq_hive_assault_trooper02b", "t_anchors"]],
      4, ["bring", ["sq_hive_assault_heavy02a", "task_7"]], 3,
      ["raw", flyOut(SHIP(1), "cps_ds_hive_assault01_exit", "exit_1")],
      ["down", "sq_hive_assault_trooper02a", "sq_hive_assault_trooper02b"],
      ["raw", flyIn(SHIP(1), "cps_ds_hive_assault03_enter", PASS)], 1,
      ["bring", ["sq_hive_assault_thrall[1]", "t_thrall_1"]], ["tasks", ["sq_hive_assault_trooper02a", "task_4"], ["sq_hive_assault_trooper02b", "task_4"], ["sq_hive_assault_heavy01a", "task_4"]],
      12, ["bring", ["sq_hive_assault_trooper03a", "task"]], 3, ["bring", ["sq_hive_assault_trooper03b", "task"]], 3, ["bring", ["sq_hive_assault_trooper03c", "task"]],
      5, ["bring", ["sq_hive_assault_heavy03a", "task_6"]], 3,
      ["raw", flyOut(SHIP(1), "cps_ds_hive_assault03_exit", "exit_1")], 11,
      ["tasks", ["sq_hive_assault_trooper03a", "task_4"], ["sq_hive_assault_trooper03b", "task_4"], ["sq_hive_assault_trooper03c", "task_4"]],
    ])}

# what the Ghost's lines of the assault wait for
def party_at_exit():
    return pm_outdoor_enc_start.test_any_inside()

def third_ship_seen():
    return sq_ds_hive_assault03.alive_count() > 0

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
    {
      bundle: LINES,
      id: 0xf9e600a7,
      header: `The sequence bundle 0xf9e600a7 (no name found for it): the Ghost's lines and the music. The phase files call these at the steps the 56578 reference notes play them, in their order and with their gaps. The one line our objective o1b cannot time as they do (they play it as the codes are all picked up) is played once the upper floor is cleared (ours). Not written: the music mask 15 as a player first reaches the control room (its monitor is a row of the last phase, which the second cannot declare), seq_d_o1_s045 and s047 (they belong to the first and second code picked up, which the script does not count), seq_d_o2_s03 and the point triggers and volumes of this bundle (nothing says what they start). The lines are heard only if the client plays the sequence rows the host sends; the stop and switch-mask calls do not reach the client yet (the activity host drops them).`,
      body(e) {
        for (const n of ["seq_m_intro", "seq_m_cue1", "seq_m_outro", "seq_cosmo4_rasputin", "seq_d_o1_s01", "seq_d_o1_s02", "seq_d_o1_s03", "seq_d_o1_s04", "seq_d_o1_s05", "seq_d_o2_s01", "seq_d_o2_s014", "seq_d_o2_s016", "seq_d_o2_s02", "seq_d_o2_s023", "seq_d_o2_s032", "seq_d_o3_s01", "seq_d_o3_s03", "seq_d_o3_s04", "seq_d_o3_s08"]) e.decl("sequence", n);
        const start = (...ns) => ns.map((n) => `    ${n}.start()`).join("\n");
        const def = (name, lines) => `def ${name}():\n${lines}`;
        return [
          def("begin_lines", "    sc_intro.wake()"),
          `script sc_intro():\n${start("seq_m_intro", "seq_d_o1_s02", "seq_d_o1_s04")}\n    sleep(3)  # the 56578 reference notes' timing\n${start("seq_d_o1_s01")}`,
          def("array_line", start("seq_d_o1_s03")),
          def("codes_lines", `    seq_d_o1_s03.stop()\n    seq_d_o1_s04.stop()\n${start("seq_d_o1_s05")}`),
          def("corridor_lines", `${start("seq_m_cue1")}\n    seq_m_cue1.set_switch_mask(7)\n${start("seq_d_o2_s01", "seq_d_o2_s014", "seq_d_o2_s016")}`),
          def("music", "    seq_m_cue1.set_switch_mask(mask)").replace("():", "(mask):"),
          def("console_lines", `    seq_d_o2_s01.stop()\n    seq_d_o2_s014.stop()\n    seq_d_o2_s016.stop()\n${start("seq_d_o2_s02")}`),
          def("terminal_line", "    sc_terminal_line.wake()"),
          `script sc_terminal_line():\n    sleep(3)  # the 56578 reference notes' timing\n${start("seq_d_o2_s023")}`,
          def("assault_line", start("seq_d_o3_s01")),
          def("ship_line", start("seq_d_o2_s032")),
          def("defended_lines", `    seq_m_cue1.stop()\n${start("seq_d_o3_s03")}`),
          def("way_back_line", start("seq_d_o3_s04")),
          def("outro_lines", start("seq_m_outro", "seq_cosmo4_rasputin")),
          def("return_line", start("seq_d_o3_s08")),
          def("broadcast", start("seq_cosmo4_rasputin")),
        ].join("\n\n");
      },
    },
  ],
};

if (process.argv[1]?.endsWith("last_array.mjs")) console.log(JSON.stringify(build(spec)));
