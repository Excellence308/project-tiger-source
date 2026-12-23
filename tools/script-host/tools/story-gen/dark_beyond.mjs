// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY, build } from "../strike-gen/build.mjs";
import { HDR, comment } from "../strike-gen/lib.mjs";
import { INTERACT_CLASS, consoleEncounter, consoleWait, listenerBind } from "./common.mjs";
import { DROP_FROM, SHIP_CAP, SHIP_RUNTIME, flyIn, flyOut } from "./moon_ship.mjs";

export const W = "act_moon_m1_launchtubes";
// No name was found for the mission's two encounter bundles: each is a file named for its group id (ours).
const ACC = "bundle_2495f541";
const LT = "bundle_43f9e8c0";
const TERM = "bundle_c4e501ec"; // the moonbase bundle that holds the terminal (no name found for it)

// ---- the reference's squads, tasks and ship paths, as tables (tasks are tasks of the bundle's objectives in the export) ---------------
const ALL = ["sq_interior_back", "sq_interior_melee", "sq_interior_front", "sq_drop_initial", "sq_drop_a", "sq_drop_c", "sq_drop_d"];
const ROOM = [["sq_interior_back", "0x437C398D"], ["sq_interior_melee", "0x89055BCC"]];
const FRONT = [["sq_interior_front", "0x437C398D"]];
const EAST_DROP = "0x6D32C3A5";
const DROP_AFTER_WAVE = "0xA66A1E64";
const PATROL = [
  ["sq_north_dome", "0xAA129FDF"], ["sq_north_ridge", "0xF27BDC30"], ["sq_east_left", "0x095E0E9E"], ["sq_east_right", "0x095E0E9E"],
  ["sq_pike", "0x407B9797"], ["sq_pike_b", "0xCFC8F72A"], ["sq_pike_a", "0xCFC8F72A"],
];
const LOCKS = ["o_gate_lock01", "o_gate_lock02", "o_gate_lock03"];
const COURT = [
  ["pt_spawn_court_turret", [["sq_court_low_a", "0x229BBEA8"]]],
  ["pt_spawn_court_interior", [["sq_court_high_a", "0x9F6DB313"], ["sq_court_high_a_b", "0x9F6DB313"]]],
];
// The dropships' trips (the reference's paths, abilities and hop counts) go through the shared ship helper (moon_ship.mjs): [pilot, in path, ability, hops, out path, ability].
const SHIPS = {
  west: ["sq_dropship_west__pilot", "cps_dropship_west_enter", "enter_45", 1, "cps_dropship_west_exit", "0x63C56F3B"],
  east_1: ["sq_dropship_east__pilot", "cps_dropship_east_1_enter", "enter_25", 2, "cps_dropship_east_1_exit", "exit_90"],
  east_2: ["sq_dropship_east__pilot", "cps_dropship_east_2_enter", "enter_45_stop", 0, "cps_dropship_east_2_exit", "0x63C56F3B"],
};
const arrive = (k) => { const [p, path, ab, hops] = SHIPS[k]; return flyIn(p, path, ab, hops, true); };
const leave = (k) => { const [p, , , , path, ab] = SHIPS[k]; return flyOut(p, path, ab, true); };

const CUTSCENE = `${HDR.trim()}
#
# es\\${W}\\${W}_cutscene.esu
#
${comment(`A cutscene as the bundle keeps it (row <group>._cinematic). Plays for the party and is done once every player has watched or skipped it. Our name for the class.`)}

cinematic _cinematic

def play():
    _cinematic.start()

def done():
    return _cinematic.is_done()
`;

export const spec = {
  world: W,
  phaseBundle: W,
  start: ["accelerator", "phase_intro_cin"],
  generic: true, // the bodies below set tasks themselves; the squads they do not name keep the generic arming and the doors stand-in
  pad: 28,
  extraClasses: [
    [`${W}_cutscene`, CUTSCENE],
    [`${W}_interact`, INTERACT_CLASS(W, "Used by the button placements (button_a, button_false and button_ghost) and the moonbase terminal.", { listener: true })],
  ],
  encountersComment: `The encounters are the mission's own bundles; none has a name found, so each is a file named for its group id. Which phase and objective a squad belongs to is ours; that one run of the live capture serves it, and from when, is capture (see the README). The sequence and audio bundles are not written.`,
  rootComment: `The Dark Beyond (world ${W}; activity 174 and the activities that name the same world). The root starts nothing of its own: it declares the nine phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export; the start slice, the objective order and the slice sequence come from one run of the live capture (Xbox 360, build 51539) of this same world (provenance label capture); the places of the first phase (phase_intro_cin, the introduction cinematic) and of phase_4_launchtubes (its cinematic, between the door and the fifth phase) are inferred, and phase_launchtubes_complete is the last by the capture; the flow inside a phase is read from row names and is ours or inferred wherever it says so. It is not Bungie's script (see the README beside the scripts). The bundle lists the phases in no order. The mission's dialogue and music sequences, its cinematics' contents and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: accelerator is slice sets 8 and 9, which share one hash, launchtubes 24 and 25, which share another, and moonbase 48). One run of the live capture (Xbox 360, build 51539; label capture) shows the party start in slice 9 (the activity table's start; its private start, 8, is seen afterwards) and move 9, 8, 48, 24, 25, 24. A phase's region here is the slice its first objective is active in: the introduction, the accelerator and the moonbase terminal phases in accelerator (the terminal objective is active in 8 until 48 is entered), the walk to the launch tubes in moonbase (48), and the rest in launchtubes. The capture is of one run: it gives the order and the slices, not timings, and no timing is taken from it.`,
  sliceNote: "# slices: one run of the live capture (Xbox 360, build 51539); test targets, not constants",
  phases: [
    {
      name: "phase_intro_cin",
      region: "accelerator",
      short: "the introduction cinematic (inferred first)",
      comment: `the start (inferred: the phase row holds only the cinematic pf_cine_109_mnr and has no objective; the capture's first objective is the next phase's). Once the party is ready the activity goes live and the cinematic plays; the phase ends when it is done (a player watching or skipping it). What the cinematic shows is not written; playback is never on the wire.`,
      objectives: [],
      instances: [[`${W}_cutscene`, "pf_cine_109_mnr"]],
      body: `${READY}
sleep(1)
pf_cine_109_mnr.play()
sleep_until(pf_cine_109_mnr.done())`,
    },
    {
      name: "phase_1_accelerator",
      region: "accelerator",
      short: "explore, the button, defend",
      comment: `the accelerator, in the order the 56578 reference notes have it. The explore objective (pf_gen_obj_explore) comes up two seconds after the party reaches the objective volume (pt_accel_obj) and is done a second after it enters the accelerator (pt_accel_enter); then the button objective (pf_objective_button_a). The first press is a false start: the encounter's false start runs from the press (the audio, the Fallen inside the room, the west dropship; see the bundle ${ACC}). The button objective is done once the west dropship is in (its pilot counts; the reference waits with no cap, and ours adds a safety net of 120 s that cannot release before the ship could have been seen, for a host that never reports it), two seconds on. Then the defend objective (pf_gen_obj_defend), the combat trigger group on, and it is done two seconds after every squad of the accelerator is dead, once the last dropship's troops (sq_drop_d) have been seen (the reference's wait; the dead wait is the shared one, which carries on a squad the client never reports); the combat group goes off two seconds before the objective is done, and the phase ends seven seconds after it. The reference's nav points (ap_obj_1, ap_obj_2) are not written: the objectives' own nav points are.`,
      objectives: ["pf_gen_obj_explore", "pf_objective_button_a", "pf_gen_obj_defend"],
      decls: [["trigger_group", "tg_m1_accel_combat"]],
      instances: [[`${W}_interact`, "pf_placement_button_a"]],
      encs: [ACC],
      body: `${ACC}.begin_accel()
sleep_until(${ACC}.objective_volume_reached())
sleep(2)
pf_gen_obj_explore.announce()
sleep_until(${ACC}.accelerator_entered())
sleep(1)
pf_gen_obj_explore.finish()
pf_objective_button_a.announce()
pf_placement_button_a.arm()
sleep_until(pf_placement_button_a.used())
pf_placement_button_a.disarm()
${ACC}.begin_false_start()
sleep_until_timeout(${ACC}.west_ship_in(), ${SHIP_CAP})  # open value (ours): a safety net on the reference's wait for the dropship, which has no cap there; the ship is placed 13 s after the press and needs well under the rest to be seen
sleep(2)
pf_objective_button_a.finish()
pf_gen_obj_defend.announce()
tg_m1_accel_combat.activate()
sleep_until(${ACC}.drop_d_seen())
sleep_until(${ACC}.defend_cleared())
sleep(2)
tg_m1_accel_combat.deactivate()
sleep(2)
pf_gen_obj_defend.finish()
sleep(7)`,
    },


    {
      name: "phase_moonbase",
      region: "accelerator",
      short: "the moonbase terminal",
      comment: `the moonbase terminal. One objective, pf_obj_moonbase_m1_terminal (no trigger of its own), active in slice 8 until slice 48 is entered (capture). Its console is pf_placement_m1_terminal in the bundle ${TERM}: the objective is done once a player has used it, or after 600 s (ours: the way there takes about six minutes in gameplay videos of the original), then a second, then two more for the Ghost's last line (the audio sequences are not written).`,
      objectives: ["pf_obj_moonbase_m1_terminal"],
      encs: [TERM],
      body: `pf_obj_moonbase_m1_terminal.announce()
${consoleWait(TERM, 600)}
sleep(1)
sleep(2)
pf_obj_moonbase_m1_terminal.finish()`,
    },


    {
      name: "phase_goto_launchtubes",
      region: "moonbase",
      short: "go to the launch tubes",
      comment: `the walk to the launch tubes. One objective whose trigger has no volume row and is bound to the phase's location row (launchtubes): active in slice 48 and done when the party enters the launch tubes (24). The phase's music trigger pt_music_lt_start and its volume are not written.`,
      objectives: ["pf_objective_goto"],
      areas: { pf_objective_goto: "launchtubes" },
      decls: [["location", "launchtubes"]],
      body: `pf_objective_goto.announce()
sleep_until(pf_objective_goto.reached())
pf_objective_goto.finish()`,
    },
    {
      name: "phase_3_launchtubes",
      region: "launchtubes",
      short: "find the Guardian, the button",
      comment: `the launch tubes. Two objectives in the order the 56578 reference notes have them: pf_gen_obj_find_guardian (done a second after the party reaches the fallen Guardian, pt_guardian_down) and pf_objective_button_false (the button does nothing; the phase ends seven seconds after the press: a second, then the music's switch, then six more; the reference's audio sequences are not written). The encounter bundle ${LT} wakes on entering slice 25 (capture); its helipad squads (sq_hp_*) are placed as the first objective starts (ours: the reference does not script them). The nav point ap_find_guardian is not written: the objective's own is.`,
      objectives: ["pf_gen_obj_find_guardian", "pf_objective_button_false"],
      trigs: ["pt_guardian_down"],
      instances: [[`${W}_interact`, "pf_placement_button_false"]],
      userImport: [listenerBind(W, W, "phase_3_launchtubes", "pf_placement_button_false", "pf_objective_button_false")].map((b) => b.line),
      encs: [LT],
      body: `pf_gen_obj_find_guardian.announce()
${LT}.begin_helipad()
sleep_until(pt_guardian_down.is_triggered())
sleep(1)
pf_gen_obj_find_guardian.finish()
pf_objective_button_false.announce()
pf_placement_button_false.arm()
sleep_until_timeout(pf_placement_button_false.used(), 180)  # stand-in, ours: an unreported use never stops the mission
pf_placement_button_false.disarm()
sleep(1)
sleep(6)
pf_objective_button_false.finish()`,
    },

    {
      name: "phase_4_launchtubes",
      region: "launchtubes",
      short: "the cinematic",
      comment: `the cinematic pf_cine_110_mst, between the button phase and the door phase as the 56578 reference notes order them (its mission file for it is the sixth): it plays for the party and the phase ends when it is done (a player watching or skipping it). The reference sets the lifetime sensor to active when it is done; the activity is live already here.`,
      objectives: [],
      instances: [[`${W}_cutscene`, "pf_cine_110_mst"]],
      body: `pf_cine_110_mst.play()
sleep_until(pf_cine_110_mst.done())`,
    },    {
      name: "phase_door_launchtubes",
      region: "launchtubes",
      short: "kill them all at the gate",
      comment: `the gate, once the cinematic has played. The gate locks come off and the gate's Knights and first thrall come out on their tasks (the bundle ${LT}, as the 56578 reference notes have it: the locks are deleted, not created); four seconds on the phase's combat trigger group goes on and the wave is announced (seq_wave_announce), three seconds on the objective pf_gen_obj_kill_all begins, and it is done two seconds after a player enters the court (pt_spawn_court_interior), not when the gate squads are dead; the trigger group goes off with it.`,
      objectives: ["pf_gen_obj_kill_all"],
      decls: [["trigger_group", "tg_moon_m1_door_so"]],
      seqs: ["seq_wave_announce"],
      encs: [LT],
      hardWipe: true,
      body: `${LT}.begin_gate()
sleep(4)
tg_moon_m1_door_so.activate()
seq_wave_announce.start()
sleep(3)
pf_gen_obj_kill_all.announce()
sleep_until(${LT}.court_interior_reached())
sleep(2)
pf_gen_obj_kill_all.finish()
tg_moon_m1_door_so.deactivate()`,
    },


    {
      name: "phase_5_launchtubes",
      region: "launchtubes",
      short: "the ghost trigger, the kill",
      hardWipe: true,
      comment: `the court, as the 56578 reference notes have it: the climax trigger group goes on, two seconds on pf_trigger_ghost begins and is done when the party is in its volume (a second after, it ends), then pf_objective_kill (the Knight that guards the Ghost, sq_court_high_b, placed on its task when the party reaches the Ghost; the reference's kill objective counts one death of it) and a second after the Knight is dead it ends and the trigger group goes off. The court's two groups come in at their own volumes (pt_spawn_court_turret, pt_spawn_court_interior) in the encounter ${LT}. The tubes and the end squads (the reference does not script them) are placed as the kill objective starts (ours, capture), and are not waited on.`,
      objectives: ["pf_trigger_ghost", "pf_objective_kill"],
      decls: [["trigger_group", "tg_moon_m1_climax_so"]],
      trigs: ["pt_wizard"],
      encs: [LT],
      body: `tg_moon_m1_climax_so.activate()
sleep(2)
pf_trigger_ghost.announce()
sleep_until(pf_trigger_ghost.reached())
sleep(1)
pf_trigger_ghost.finish()
pf_objective_kill.announce()
${LT}.begin_court()
sleep_until(${LT}.knight_dead())
sleep(1)
pf_objective_kill.finish()
tg_moon_m1_climax_so.deactivate()`,
    },

    {
      name: "phase_launchtubes_complete",
      region: "launchtubes",
      short: "the ghost button, the end",
      outro: true,
      comment: `the end. One objective, pf_objective_button_ghost (no trigger of its own; its phase-side object is not written): an interaction (the phase's pf_placement_button_ghost: an object with an interactable), done once used (ours). The mission then ends as the 56578 reference notes have it: the activity completes on the pickup and the lifetime ends the game 30 s after the results (the value the #506 scripts use).`,
      objectives: ["pf_objective_button_ghost"],
      instances: [[`${W}_interact`, "pf_placement_button_ghost"]],
      userImport: [listenerBind(W, W, "phase_launchtubes_complete", "pf_placement_button_ghost", "pf_objective_button_ghost")].map((b) => b.line),
      body: `pf_objective_button_ghost.announce()
pf_placement_button_ghost.arm()
sleep_until_timeout(pf_placement_button_ghost.used(), 180)  # stand-in, ours: an unreported use never stops the mission
pf_placement_button_ghost.disarm()
pf_objective_button_ghost.finish()
set_activity_complete()`,
    },
  ],
  encounters: [
    consoleEncounter(W, TERM, 0xc4e501ec, "pf_placement_m1_terminal", `The moonbase: the bundle 0xc4e501ec (slice set 48). Written: the console's placement only, an object with its filter. The script offers it and waits for its use, 600 s at most (ours), so an unreported use never stops the mission. That the console is this objective's is read from the identifier its object shares with the objective's own object (rows).`),
    {
      bundle: ACC,
      id: 0x2495f541,
      header: `The accelerator: in the bundle 0x2495f541 (no name found for it), active in slice 8 in the capture. The squads' tasks, the two dropships, the order and the delays are taken from the 56578 reference notes of it, written here from tables. begin_accel() is the bundle loading: every squad is set to its objective (the pike squads to the patrol objectives), the invisible devices are created and the true-start and patrol threads start. begin_false_start() is the first press of the button: six seconds on the room's audio plays, seven more and the Fallen of the room come in (back and melee, on their tasks) and the west dropship flies in; once a player has left the drop volume (pt_drop_exit, reset first) the front Fallen come in and two seconds on the west ship drops sq_drop_initial, leaving five seconds later. The true start follows that drop's death: a second on the audio, five more and the east dropship flies in; eight seconds on it drops sq_drop_a and sq_drop_c (the wave is announced), five seconds on it leaves, fifteen on it returns and, once a player has left the accelerator (pt_accel_exit), drops sq_drop_c again (the reference does) and sq_drop_d. Once sq_drop_d has fallen the drop squads are retasked, nine seconds on and after sq_drop_c is dead (plus seven) the lookouts and the pike squads are placed on their tasks (the reference only sets the tasks; gameplay videos of the original show them out there as the defence ends). The dropships fly command scripts through the shared ship helper (arrive at an entry path with the doors open, depart by an exit path with them shut). The waits are the reference's own and have no cap; the one wait on a dropship being seen has a safety net of ours (see the phase). Not written: the music and the Ghost's lines (another bundle), the pike squad's task changes while it fights.`,
      extraDecls: ["c_command_script __cs"],
      body(e) {
        e.sq(...ALL, "sq_north_dome", "sq_north_ridge", "sq_east_left", "sq_east_right", "sq_pike", "sq_pike_a", "sq_pike_b", "sq_dropship_west", "sq_dropship_east");
        e.member("sq_dropship_west__pilot");
        e.member("sq_dropship_east__pilot");
        for (const n of ["cps_dropship_west_enter", "cps_dropship_west_exit", "cps_dropship_east_1_enter", "cps_dropship_east_1_exit", "cps_dropship_east_2_enter", "cps_dropship_east_2_exit"]) e.decl("control_point_set", n);
        for (const n of ["obj_accelerator_ch1", "obj_patrol", "obj_patrol_exit"]) e.decl("objective", n);
        for (const n of ["seq_accel_audio_room_rear", "seq_accel_audio_room_front", "seq_accel_audio_false_start", "seq_accel_audio_true_start", "seq_wave_announce_drop1", "seq_wave_announce_drop2"]) e.decl("sequence", n);
        e.obj("o_device_invis_a", "o_device_invis_b");
        e.trig("pt_drop_exit", "pt_accel_exit", "pt_accel_obj", "pt_accel_enter");
        const retask = (list) => list.map(([n, t]) => `    field(${n}, "${t}")`).join("\n");
        return `def field(sq, task):
    sq.set_task(task)
    sq.place()

${SHIP_RUNTIME}

${DROP_FROM}

def begin_accel():
    for sq in [${ALL.join(", ")}, sq_north_dome, sq_north_ridge, sq_east_left, sq_east_right]:
        sq.set_objective(obj_accelerator_ch1)
    sq_pike.set_objective(obj_patrol)
    sq_pike_a.set_objective(obj_patrol_exit)
    sq_pike_b.set_objective(obj_patrol_exit)
    o_device_invis_a.create()
    o_device_invis_b.create()
    true_start.wake()
    patrol_handover.wake()

def objective_volume_reached():
    return pt_accel_obj.is_triggered()

def accelerator_entered():
    return pt_accel_enter.is_triggered()

def west_ship_in():
    return sq_dropship_west.alive_count() > 0

def drop_d_seen():
    return sq_drop_d.alive_count() > 0

def defend_cleared():
    return ${e.D(...ALL)}

def begin_false_start():
    false_start.wake()

script false_start():
    sleep(6)
    seq_accel_audio_room_rear.start()
    seq_accel_audio_room_front.start()
    seq_accel_audio_false_start.start()
    sleep(7)
${retask(ROOM)}
    ${arrive("west")}
    sleep(4)
    pt_drop_exit.reset()
    sleep_until(pt_drop_exit.is_triggered())
${retask(FRONT)}
    sleep(2)
    sq_drop_initial.set_task("0x81B1F773")
    drop_from(sq_dropship_west__pilot, sq_drop_initial)
    sleep(5)
    ${leave("west")}

script true_start():
    sleep_until(sq_drop_initial.alive_count() > 0)
    sleep_until(${e.D("sq_drop_initial")})
    sleep(1)
    seq_accel_audio_true_start.start()
    sleep(5)
    ${arrive("east_1")}
    sleep(8)
    sq_drop_a.set_task("${EAST_DROP}")
    sq_drop_c.set_task("${EAST_DROP}")
    drop_from(sq_dropship_east__pilot, sq_drop_a)
    drop_from(sq_dropship_east__pilot, sq_drop_c)
    seq_wave_announce_drop1.start()
    sleep(5)
    ${leave("east_1")}
    sleep(15)
    ${arrive("east_2")}
    sleep_until(pt_accel_exit.is_triggered())
    sq_drop_d.set_task("${EAST_DROP}")
    drop_from(sq_dropship_east__pilot, sq_drop_c)
    drop_from(sq_dropship_east__pilot, sq_drop_d)
    seq_wave_announce_drop2.start()
    sleep(5)
    ${leave("east_2")}

# Once the dropped troops are dead the patrols (the pike squads and the lookouts) take the accelerator.
script patrol_handover():
    sleep_until(sq_drop_d.alive_count() > 0)
    sleep_until(${e.D("sq_drop_d")})
    for sq in [sq_drop_a, sq_drop_c, sq_drop_d]:
        sq.set_task("${DROP_AFTER_WAVE}")
    sleep(9)
    sleep_until(${e.D("sq_drop_c")})
    sleep(7)
${PATROL.map(([n, t]) => `    ${n}.set_task("${t}")\n    ${n}.place()`).join("\n")}
    sleep(2)
    sq_pike_a.set_task("0x02BB4AA3")`;
      },
    },
    {
      bundle: LT,
      id: 0x43f9e8c0,
      header: `The launch tubes: in the bundle 0x43f9e8c0 (no name found for it), woken on entering slice 25 in the capture. The gate and the court take their tasks, delays and order from the 56578 reference notes of it, written here from tables. begin_gate() is the player back at the gate after the Hive cinematic: the three gate locks are deleted (the doors stand-in has made them with the other gate objects), two seconds on the gate's Knights and first thrall go in on their tasks, two on the thrall is retasked to the loiter task and the other three thralls come in on the objective a second apart (the reference only sets the objective; placing them there, on the first thrall's task, is ours: the original's gate fight has more thralls). The court: the turret group at pt_spawn_court_turret and the interior groups at pt_spawn_court_interior, each on its task, the volumes reset as the gate opens; the Knight (sq_court_high_b) goes in on its task when the party reaches the Ghost, its spawn performance started (place_knight(); the reference only sets the court groups' tasks; the original's Acolytes stand in the hall on arrival, so this places them at the same volumes). Written, ours: the helipad, tube and end squads, placed in the capture's order; the reference does not script them. The waits for a volume have no cap, as the reference has none. Not written: the gate's music, the Ghost's line and the tubes' ramps.`,
      body(e) {
        e.bools.push("helipad_done = false");
        e.obj("o_gate_lock01", "o_gate_lock02", "o_gate_lock03");
        e.sq("sq_gate_knights", "sq_gate_thrall_intro", "sq_gate_thrall_a", "sq_gate_thrall_c", "sq_gate_thrall_d", "sq_court_low_a", "sq_court_high_a", "sq_court_high_a_b", "sq_court_high_b");
        e.decl("performance", "sq_court_high_b_major_spawn_performance");
        e.trig("pt_spawn_court_turret", "pt_spawn_court_interior");
        const court = COURT.map(([pt, list]) => `script at_${pt.slice(3)}():
    sleep_until(${pt}.is_triggered())
${list.map(([n, t]) => `    arm_squad(${n})\n    ${n}.set_task("${t}")\n    ${n}.place()`).join("\n")}`).join("\n\n");
        return `def begin_helipad():
    helipad.wake()

script helipad():
    ${e.F(/^sq_hp_/)}
    helipad_done = true

def begin_gate():
    open_gate.wake()
${COURT.map(([pt]) => `    at_${pt.slice(3)}.wake()`).join("\n")}

script open_gate():
${LOCKS.map((n) => `    ${n}.delete_object()`).join("\n")}
    sleep(2)
    pt_spawn_court_turret.reset()
    pt_spawn_court_interior.reset()
    arm_squad(sq_gate_knights)
    arm_squad(sq_gate_thrall_intro)
    sq_gate_knights.set_task("0x08537110")
    sq_gate_knights.place()
    sq_gate_thrall_intro.set_task("0xEC99A71D")
    sq_gate_thrall_intro.place()
    sleep(2)
    arm_squad(sq_gate_thrall_c)
    sq_gate_thrall_c.set_task("0xA422EB12")  # ours: the intro thrall's task
    sq_gate_thrall_c.place()
    sq_gate_thrall_intro.set_task("0xA422EB12")
    sleep(1)
    arm_squad(sq_gate_thrall_d)
    sq_gate_thrall_d.set_task("0xA422EB12")  # ours: the intro thrall's task
    sq_gate_thrall_d.place()
    sleep(1)
    arm_squad(sq_gate_thrall_a)
    sq_gate_thrall_a.set_task("0xA422EB12")  # ours: the intro thrall's task
    sq_gate_thrall_a.place()

def court_interior_reached():
    return pt_spawn_court_interior.is_triggered()

${court}

# The Knight comes in when the player reaches the Ghost (the phase calls this once it has).
def place_knight():
    arm_squad(sq_court_high_b)
    sq_court_high_b.set_task("0x5DC1A5B7")
    sq_court_high_b.place()
    sq_court_high_b_major_spawn_performance.start_performance("0x567ACCC7")

def begin_court():
    place_knight()
    rest_of_court.wake()

# Placed only (ours, capture): nothing waits on them.
script rest_of_court():
    ${e.F(/^sq_tube_/)}
    ${e.F(/^sq_end_/)}

def knight_dead():
    return ${e.D("sq_court_high_b")}`;
      },
    },
  ],
};

if (process.argv[1]?.endsWith("dark_beyond.mjs")) console.log(JSON.stringify(build(spec)));
