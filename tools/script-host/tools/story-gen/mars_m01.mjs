// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY, build } from "../strike-gen/build.mjs";
import { CUTSCENE_CLASS } from "./batch4_common.mjs";
import { HDR, comment } from "../strike-gen/lib.mjs";
import { INTERACT_CLASS, consoleDefs, consoleWait } from "./common.mjs";
import { PRELUDE, beats, lane } from "./beats.mjs";

export const W = "act_mars_m01_valley";
const PL = "enc_plains_m01";
const CP = "enc_checkpoint_m01";
const VG = "bundle_866b68df"; // the valley's bundle (slice set 208, shared by the mars valley worlds; no name found for it)

const prop = (cls, row, what) => `${HDR.trim()}
#
# es\\${W}\\${W}_${cls}.esu
#
${comment(`${what} as the valley bundle keeps it (row ${row}). The valley's props put it out at rest (device position 0) as the bundle loads, as the 56578 reference notes do. Our name for the class.`)}

object ${row.split(".")[1]}

def stand():
    ${row.split(".")[1]}.create()
    ${row.split(".")[1]}.set_device_position(0)
`;
const GATE_PROP = prop("specopsgate", "scp_specops_gate.o_sunken_warpgate", "The sunken Vex gate");
const CABLE_PROP = prop("overload", "scp_specops_overload.o_valley_cable", "The valley's cable");

// The squads of the plains bundle, in the order one run of the live capture shows them activate (sq_anchor_phalanx never changed in that run).
const BASE = ["sq_base_legionary_a", "sq_base_legionary_b", "sq_base_legionary_c", "sq_base_phalanx"];
const BACKUP = ["sq_backup_legionary_a", "sq_backup_legionary_b"];
const SAND = ["sq_dropship_sand", "sq_anchor_centurion", "sq_sand_legionary_a", "sq_sand_legionary_b", "sq_sand_legionary_c"];
// The checkpoint bundle's squads, in that order.
const ROAD = ["sq_road_front_legionary", "sq_road_front_phalanx", "sq_road_overlook_legionary", "sq_road_overlook_phalanx"];
const BUNKER = [["sq_bunker_legionary_a", "sq_bunker_legionary_b"], ["sq_bunker_legionary_c", "sq_bunker_legionary_d"], ["sq_bunker_phalanx"]];
const BOSS_ADDS = [
  ["sq_boss_phalanx_a", "sq_boss_phalanx_b", "sq_boss_phalanx_c"],
  ["sq_boss_psion_a", "sq_boss_psion_b", "sq_boss_psion_c"],
];

export const spec = {
  world: W,
  phaseBundle: W,
  start: ["plains", "phase_plains_cinematic"],
  pad: 28,
  extraClasses: [
    [`${W}_interact`, INTERACT_CLASS(W, "Used by the vent, control, console and monitor placements.", { disarm: true })],
    [`${W}_specopsgate`, GATE_PROP],
    [`${W}_overload`, CABLE_PROP],
    [`${W}_cutscene`, CUTSCENE_CLASS(W).replace("es${world}${world}_cutscene.esu", "es\\" + W + "\\" + W + "_cutscene.esu")], // the shared class text names its own file with an unexpanded template; written out here
  ],
  encountersComment: `The encounters are the mission's own bundles, each in the file named for its bundle (the FNV-1 of the file name is the bundle's group id; the names were recovered by hashing candidates against the export's group ids, see the README). Which phase and objective a squad belongs to is ours; that one run of the live capture serves it, and in which order, is capture (see the README).`,
  rootComment: `Exclusion Zone (world ${W}; activity 196 and the activities that name the same world). The root starts nothing of its own: it declares the six phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export; the start slice, the objective order and the slice sequence come from one run of the live capture (Xbox 360, build 51539) of this same world (provenance label capture); the place of the first phase (phase_plains_cinematic) is inferred; the flow inside a phase is read from row names and is ours or inferred wherever it says so. It is not Bungie's script (see the README beside the scripts). The bundle lists the phases in no order. The mission's dialogue and music sequences, its cinematic playback and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: plains is slice sets 144 and 145 (one hash for both), cabal_checkpoint 24 and valley 208). One run of the live capture (Xbox 360, build 51539; label capture) shows the party start in slice 145 and move 144, 8, 24, 208. A phase's region here is the slice its first objective is served in in that run. The capture is of one run: it gives the order and the slices, not timings, and no timing is taken from it.`,
  sliceNote: "# slices: one run of the live capture (Xbox 360, build 51539); test targets, not constants",
  phases: [
    {
      name: "phase_plains_cinematic",
      region: "plains",
      short: "the opening cutscene (inferred first)",
      comment: `the start, so once the party is ready the activity goes live here. Inferred: the phase row holds one cutscene (sp_cinematic_bookend) and no objective, and one run of the live capture never shows type-60 rows or cinematic state; it is placed first because the first objective of that run belongs to the next phase. The cutscene plays for the party and the phase ends when it is done (a player watching or skipping it). What it shows is not written.`,
      objectives: [],
      instances: [[`${W}_cutscene`, "sp_cinematic_bookend"]],
      body: `${READY}
sp_cinematic_bookend.play()
sleep_until(sp_cinematic_bookend.done())`,
    },
    {
      name: "phase_plains_intro",
      region: "plains",
      short: "the vent, the control",
      comment: `the plains. Two objectives in the order one run of the live capture shows them, both served in slice 144: the vent and the control (neither has a trigger of its own; each has a placement, sp_placement_vent and sp_placement_control, an object with its filter in the plains bundle). The phase's triggers (pt_dunes, pt_control, pt_control_near, each with its volume) are read from the names (ours): the party reaching the dunes is what starts the plains' squads, and the party near the control is what places the control's object; pt_control is declared and not waited on. Each placement is placed as its objective starts and the objective is done once a player has used it (ours). What using them does in the world is not written.`,
      objectives: ["sp_objective_vent", "sp_objective_control"],
      trigs: ["pt_dunes", "pt_control", "pt_control_near"],
      encs: [PL],
      body: `sp_objective_vent.announce()
sleep_until(pt_dunes.is_triggered())
${PL}.begin_plains()
${PL}.place_garage()
${PL}.arm_vent()
sleep_until(${PL}.vent_used())
${PL}.vent_disarm()
sp_objective_vent.finish()
sp_objective_control.announce()
sleep_until(pt_control_near.is_triggered())
${PL}.arm_control()
${PL}.begin_garage_control()
sleep_until(${PL}.garage_opened())
sp_objective_control.finish()`,
    },
    {
      name: "phase_plains_base",
      region: "plains",
      short: "kill the base",
      comment: `the base, slice 144. One objective, kill (no trigger): one run of the live capture shows it served after the control. It is done once every squad of the plains bundle that run shows activate is dead (ours: what the objective counts is not written; the squads are placed by the intro phase, in the order that run shows).`,
      objectives: ["sp_objective_kill"],
      encs: [PL],
      body: `sp_objective_kill.announce()
${PL}.begin_base()
sleep_until(${PL}.plains_cleared())
sp_objective_kill.finish()
sleep(6)  # the 56578 reference notes' wait after the kill`,
    },
    {
      name: "phase_checkpoint",
      region: "plains",
      short: "goto the checkpoint, the console",
      comment: `the way to the Cabal checkpoint and the console. Two objectives in the order one run of the live capture shows them: goto (a volume with its own trigger; served in slices 144 and then 24) and the console (served in 24; its placement sp_placement_console is an object with its filter in the checkpoint bundle). The road, overlook and bunker squads of ${CP} (served on the entry to 24, in that order, behind the triggers pt_road, pt_front and pt_bunker; which trigger starts which group is read from the names, ours) are placed as the console objective starts; it is done once a player has used the placement (ours). The music trigger (pt_checkpoint_music_start) is a row of the phase bundle outside every phase and is not written.`,
      objectives: ["sp_objective_goto", "sp_objective_console"],
      encs: [CP],
      body: `sp_objective_goto.announce()
sleep_until(sp_objective_goto.reached())
sp_objective_goto.finish()
sp_objective_console.announce()
${CP}.begin_road()
${CP}.arm_console()
sleep_until(${CP}.console_used())
${CP}.console_disarm()
sp_objective_console.finish()`,
    },
    {
      name: "phase_checkpoint_boss",
      region: "cabal_checkpoint",
      short: "the boss, the loot",
      comment: `the checkpoint's boss, slice 24. One objective, loot (no trigger): the boss part of ${CP} is placed as it starts, in the order one run of the live capture shows it (the dropship, the phalanxes, the psions, the boss, the two legionaries), and the objective is done once the boss is dead (ours). The loot row and the squad binding of the objective are not written; what the loot is, is not observed.`,
      objectives: ["sp_objective_loot"],
      encs: [CP],
      body: `sp_objective_loot.announce()
${CP}.begin_boss()
sleep_until(${CP}.boss_cleared())
sp_objective_loot.finish()
sleep(3)  # the 56578 reference notes' wait after the loot`,
    },
    {
      name: "phase_valley",
      region: "cabal_checkpoint",
      short: "the monitor (the end)",
      outro: true,
      comment: `the valley and the end of the mission. One objective, the monitor (no trigger of its own): one run of the live capture shows it served in slices 24 and then 208, after which the activity completes. The objective's console is scp_placement_monitor in the valley's bundle ${VG}: it is done once a player has used it, or after 180 s (ours; in place of the reference's 75 s), and the activity completes 15 s later. The phase's own trigger (pt_overlook_near, volume tv_overlook_near) is the party near the overlook (ours, read from the names; not waited on). The lifetime then ends the game after the results (30 follows the #506 scripts' usage, unverified).`,
      objectives: ["sp_objective_monitor"],
      trigs: ["pt_overlook_near"],
      encs: [VG],
      body: `sp_objective_monitor.announce()
${consoleWait(VG)}
sp_objective_monitor.finish()
sleep(15)  # the reference's 4 s, 1 s and 10 s waits after it
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: PL,
      header: `The plains: the bundle ${PL} (slice set 144). Written: the squads one run of the live capture shows activate, in that order (the base dropship; the base's legionaries and phalanx; the backup legionaries; the sand dropship, the anchor centurion and the sand legionaries), the three triggers (pt_plains, pt_base_mid, pt_door, each behind a volume; pt_plains is read as watching tv_base, ours: it has no volume of its own name) and the vent and control placements. sq_anchor_phalanx never changed in that run and is not placed. The pilots, firing areas, squad groups, objects, sequences and nav points are not written. Which trigger starts which group is read from the names (ours). Written besides (the 56578 reference notes' values, order and timing): the garage door and lights (created shut once the party has reached the dunes, so before the control appears; device position 1 once the control has been used and its cage has been raised), the garage control (created 6 s after begin_garage_control, which runs after pt_control_near; position 1 14 s later) and the cage (created with it, position 1 3 s after).`,
      extraDecls: [`${W}_interact sp_placement_vent`, `${W}_interact sp_placement_control`],
      body(e) {
        e.bools.push("plains_done = false", "garage_done = false");
        e.obj("o_door", "o_lights", "o_garage_holo_control", "o_sparrow_terminal_cage");
        e.trig("pt_plains:tv_base", "pt_base_mid", "pt_door");
        const all = [...BASE, ...BACKUP, ...SAND, "sq_dropship_base"];
        e.decl("objective", "obj_plains_m01");
        e.sq(...all);
        const L = (sq, task) => [sq, task];
        return `${PRELUDE}

def begin_plains():
    for sq in ${e.list([...BASE, ...BACKUP, ...SAND])}:
        sq.set_objective(obj_plains_m01)

def begin_base():
    ${beats(e, [["wake", "lane_waves"]])}

# The base waves as a lane of beats (see beats.mjs): tasks, gaps and the trigger are the 56578 reference notes' values; the squads stand on the ground
# (ours: the dropships' flight is not written).
${lane(e, "lane_waves", [
  ["place", "sq_dropship_base"], 5,
  ["place", L("sq_base_legionary_a", "base_phalanx_fight"), L("sq_base_legionary_b", "base_phalanx_fight"), L("sq_base_legionary_c", "base_phalanx_fight")], 3,
  ["place", L("sq_base_phalanx", "base_phalanx")], 3,
  ["place", L("sq_backup_legionary_a", "backup"), L("sq_backup_legionary_b", "backup")],
  ["trig", "pt_base_mid"], ["place", "sq_dropship_sand"], 7, ["place", L("sq_anchor_centurion", "anchor")], 3,
  ["place", L("sq_sand_legionary_a", "backup_advance"), L("sq_sand_legionary_b", "backup_advance"), L("sq_sand_legionary_c", "backup_advance")],
  ["wake", "lane_charge"], ["down", ...all], ["flag", "plains_done"],
])}

${lane(e, "lane_charge", [["down", "sq_anchor_centurion"], ["tasks", L("sq_sand_legionary_a", "0x034BA9A5"), L("sq_sand_legionary_b", "0x034BA9A5"), L("sq_sand_legionary_c", "0x034BA9A5")]])}

def plains_cleared():
    return plains_done

# the garage's door and lights stand shut before the control appears (the 56578 reference notes create them at startup; ours: once the party has reached
# the dunes, because the plains bundle is served in slice 144 only)
def place_garage():
    o_door.create()
    o_lights.create()

def begin_garage_control():
    ${beats(e, [["wake", "lane_garage"]])}

# the garage control and its cage, then the door and the lights. The values, the order and the 6, 14 and 3 s are the 56578 reference notes'; the
# reference then waits for the cage to be destroyed before it opens the door, which nothing here does, so the door opens once the control placement has
# been used (ours: the party cannot go on without it)
${lane(e, "lane_garage", [
  6, ["prop", "o_garage_holo_control", "create"], 14, ["prop", "o_sparrow_terminal_cage", "create"], ["prop", "o_garage_holo_control", 1], 3,
  ["prop", "o_sparrow_terminal_cage", 1],
  ["raw", "sleep_until(sp_placement_control.used())"], ["raw", "sp_placement_control.disarm()"],
  ["prop", "o_door", 1], ["prop", "o_lights", 1], ["flag", "garage_done"],
])}

def garage_opened():
    return garage_done

def arm_vent():
    sp_placement_vent.arm()

def vent_used():
    return sp_placement_vent.used()

def vent_disarm():
    sp_placement_vent.disarm()

def arm_control():
    sp_placement_control.arm()

def control_used():
    return sp_placement_control.used()`;
      },
    },
    {
      bundle: CP,
      header: `The Cabal checkpoint: the bundle ${CP} (slice set 24). Written: the road, overlook and bunker squads in the order one run of the live capture shows them activate, behind pt_road, pt_front and pt_bunker (read from the names, ours); the boss part (the dropship, three phalanxes, three psions, the boss and two legionaries, in that order); and the console placement. Not written: the boss's member, the ghost cage, the dynamic objects, the squad groups, the firing areas, the sequence, the nav point and the location.`,
      extraDecls: [`${W}_interact sp_placement_console`],
      body(e) {
        e.bools.push("boss_done = false");
        e.obj("o_checkpoint_ghost_cage");
        e.trig("pt_road", "pt_front", "pt_bunker");
        e.decl("objective", "obj_checkpoint_m01");
        const all = [...ROAD, ...BUNKER.flat(), ...BOSS_ADDS.flat(), "sq_boss", "sq_boss_legionary_a", "sq_boss_legionary_b"];
        e.sq(...all, "sq_dropship_boss");
        const L = (sq, task) => [sq, task];
        return `${PRELUDE}

def begin_road():
    for sq in ${e.list(all)}:
        sq.set_objective(obj_checkpoint_m01)
    ${beats(e, [["wake", "lane_road"]])}

# The checkpoint's groups as a lane of beats (see beats.mjs; the 56578 reference notes' tasks, triggers and gaps).
${lane(e, "lane_road", [
  ["trig", "pt_road"],
  ["place", L("sq_road_front_legionary", "road_phalanx_retreat"), L("sq_road_front_phalanx", "road_phalanx"), L("sq_road_overlook_phalanx", "road_front_phalanx"),
    L("sq_road_overlook_legionary", "road_legionaries"), L("sq_bunker_legionary_a", "road_main"), L("sq_bunker_legionary_b", "road_overlook_legionary")],
  ["trig", "pt_front"], ["tasks", L("sq_road_overlook_phalanx", "road_overlook_phalanx")],
  ["trig", "pt_bunker"], ["place", L("sq_bunker_legionary_c", "road_main"), L("sq_bunker_legionary_d", "road_main")], 2,
  ["place", L("sq_bunker_phalanx", "road_main")],
])}

def arm_console():
    sp_placement_console.arm()

def console_used():
    return sp_placement_console.used()

def console_disarm():
    sp_placement_console.disarm()

def begin_boss():
    ${beats(e, [["wake", "lane_cage"], ["wake", "lane_boss"]])}

# the Ghost's cage comes 11 s after the console is used and is shut 4 s later (the 56578 reference notes' gaps; ours: timed from the console, since
# nothing here destroys the cage)
${lane(e, "lane_cage", [11, ["prop", "o_checkpoint_ghost_cage", "create"], 4, ["prop", "o_checkpoint_ghost_cage", 1]])}

# the boss's dropship, its escort, the psions and the boss (the 56578 reference notes' gaps; the squads stand on the ground, ours)
${lane(e, "lane_boss", [
  14, ["place", "sq_dropship_boss"], 13,
  ["place", L("sq_boss_phalanx_a", "boss_legionaries"), L("sq_boss_phalanx_b", "boss_legionaries"), L("sq_boss_phalanx_c", "boss_legionaries")],
  ["down", ...BOSS_ADDS[0]], 2,
  ["place", L("sq_boss_psion_a", "bunker_main"), L("sq_boss_psion_b", "bunker_main"), L("sq_boss_psion_c", "bunker_main")],
  ["raw", "sleep_until(psions_thinned())"], 3,
  ["place", L("sq_boss", "0x05F280F0")], ["down", "sq_boss"], ["flag", "boss_done"],
])}

# the psions are down to two once the client reported one of them and the count shows a loss
def psions_thinned():
    seen = sq_boss_psion_a.was_reported_alive() or sq_boss_psion_b.was_reported_alive() or sq_boss_psion_c.was_reported_alive()
    return seen and sq_boss_psion_a.alive_count() + sq_boss_psion_b.alive_count() + sq_boss_psion_c.alive_count() <= 2

def boss_cleared():
    return boss_done`;
      },
    },
    {
      bundle: VG,
      id: 0x866b68df,
      header: `The valley's props: the bundle ${VG} (group id 0x866b68df, slice set 208; no name found for it; it is shared by the mars valley worlds). Written: the props the 56578 reference notes put out as the bundle loads (the patrol beacons, the large gate teleport, the Taken haze, and the sunken gate and the cable at rest, device position 0), so the gate and the cable are in the world's first list. Also written: the monitor's console (scp_placement_monitor, offered by the last phase). Not written: the Vex gate's defenders and the gate's wake (this mission does not use them), the Cabal patterns, the Taken base and the other objects of the bundle.`,
      extraDecls: [`${W}_specopsgate scp_specops_gate`, `${W}_overload scp_specops_overload`, `${W}_interact scp_placement_monitor`],
      body(e) {
        e.obj("o_gate_teleport_large_start", "o_valley_taken_fx", "patrol_beacons");
        return `@startup()
script sc_valley_rest():
    for prop in [patrol_beacons[0], patrol_beacons[1], patrol_beacons[2], o_gate_teleport_large_start, o_valley_taken_fx]:
        prop.create()
    scp_specops_gate.stand()
    scp_specops_overload.stand()

${consoleDefs("scp_placement_monitor")}`;
      },
    },
  ],
};

// A placement line is written place(squad, task) in the bodies above and expands here to the task and the placement.
const expand = (text) => text.replace(/^( *)place\((\w+), ("[^"]*")\)$/gm, "$1$2.set_task($3)\n$1$2.place()");
for (const enc of spec.encounters) {
  const body = enc.body;
  enc.body = (e) => expand(body(e));
}

if (process.argv[1]?.endsWith("mars_m01.mjs")) console.log(JSON.stringify(build(spec)));
