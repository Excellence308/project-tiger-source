// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY, build } from "../strike-gen/build.mjs";
import { INTERACT_CLASS, listenerBind } from "./common.mjs";
import { CUTTER_IN, CUTTER_OUT, DROP_FROM, SHIP_RUNTIME, flyIn, flyOut, timeline } from "./moon_ship.mjs";

export const W = "act_moon_m3_lowercitadel";
const WIS = "enc_wisdom_amb1";
const LOW = "enc_lowercitadel_amb1";
const STR = "enc_strength_m3";

// The console's placement has no import identifier in the export: it is bound to the one of its objective's listener (read from the export).
const BIND = listenerBind(W, W, "phase_strength_b", "pf_obj_strength_interact_place", "pf_obj_strength_interact");

// ---- the reference's squads, tasks and delays, as tables (tasks are tasks of the bundle's objective in the export) ------------------
const HALL = [
  ["sq_landing_trooper", "0x97E383DA"], ["sq_landing_wizard", "0x97E383DA"], ["sq_hub_trooper", "0x268AB802"], ["sq_hub_wizard", "0xCEA4A494"], ["sq_bridge_trooper", "0x7B4421FA"],
];
const BRIDGE = "0x7B4421FA";
const BRIDGE_THRALL = "0x6F994D3E";
const DROP_AFTER = 10; // s from a cutter arriving to its drop (the older script's header: about nine and a half)
const WISDOM_DROP = "0x288BE48A";
// Stand-in (ours): the reference writes the name "deck" for this drop, and that name is not among the nine tasks of the bundle's objective in the
// export. This is the task the reference gives the strength side's waves and hall, the one the strength side's squads share.
const STRENGTH_DROP = "0xE60B0F71";
const STRENGTH_DECK = "0xE60B0F71";
const WISDOM_WAVE = "0xDE76F79F";
const GROUPS = [
  ["pt_strike_front", "sq_wisdom_trans", "0x3C18FBCE"], ["pt_strength_bouncers", "sq_strength_trans", "0xF25CEA8D"],
  ["pt_wisdom_hall", "sq_hall_wisdom", WISDOM_WAVE], ["pt_strength_hall", "sq_hall_strength", STRENGTH_DECK],
];
const STR_ALL = [
  "sq_m3_guard_front", "sq_m3_guard_rear", "sq_m3_thrall_intro", "sq_m3_guard_entry", "sq_m3_thrall_stairs", "sq_m3_trooper_stairs", "sq_m3_rear", "sq_m3_thrall_a",
  "sq_m3_push_a_a", "sq_m3_push_a_b", "sq_m3_push_a_c", "sq_m3_exploder1", "sq_m3_exploder2", "sq_m3_push_b_a", "sq_m3_push_b_b",
].map((n) => [n]);

export const FIELD = `def field(sq, task):
    arm_squad(sq)
    sq.set_task(task)
    sq.place()`;
// One cutter drop with the shared ship helper (moon_ship.mjs) and the cutter's ability names: the Knights are tasked, the cutter arrives, drops
// them (the Chamber of Night cutter's 8 s and 2 s before the drop and 3 s after it are the reference's; the reference's older Lower Citadel script
// waits on the flight itself, which the host cannot read) and leaves.
export const FERRY = (side, task) => `def ferry_${side}():
    arm_squad(sq_drop_${side})
    sq_drop_${side}.set_task("${task}")
    ${flyIn(`sq_drop_${side}_cutter__pilot`, `cps_drop_${side}_entry_path`, CUTTER_IN)}
    sleep(${DROP_AFTER})
    drop_from(sq_drop_${side}_cutter__pilot, sq_drop_${side})
    dropped_${side} = true
    sleep(3)
    ${flyOut(`sq_drop_${side}_cutter__pilot`, `cps_drop_${side}_exit_path`, CUTTER_OUT)}`;
// The body of a thread that waits for a volume (no cap: the reference's own wait) and then a second before it does its work.
export const atVolume = (pt, work) => `    sleep_until(${pt}.is_triggered())
    sleep(1)
${work.split("\n").map((l) => `    ${l}`).join("\n")}`;

export const spec = {
  world: W,
  phaseBundle: W,
  start: ["accelerator", "phase_wisdom"],
  pad: 26,
  // The body below moves a device (set_device_position) itself; build.mjs would read that as a hand-tuned world and drop the
  // generic route doors and squad objectives, which this world still uses.
  generic: true,
  extraClasses: [[`${W}_interact`, INTERACT_CLASS(W, "Used by the Strength interaction (the placement of the console). Ours: arming forgets a use that came before it (clear()), so a use before the arm cannot release the wait.", { listener: true }).replace("def arm():\n    _object.create()", "def arm():\n    _use.clear()\n    _object.create()")]],
  encountersComment: `The encounters are the mission's own bundles, each in the file named for its bundle (the FNV-1 of the file name is the bundle's group id; the names were recovered by hashing candidates against the export's group ids, see the README). Which phase and objective a squad belongs to is ours; that one run of the live capture serves it, and in which order, is capture (see the README).`,
  rootComment: `The World's Grave (world ${W}; activity 176 and the activities that name the same world). The root starts nothing of its own: it declares the five phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export; the start slice, the objective order and the slice sequence come from one run of the live capture (Xbox 360, build 51539) of this same world (provenance label capture); the place of the last phase (phase_strength_complete) is inferred; the flow inside a phase is read from row names and is ours or inferred wherever it says so. It is not Bungie's script (see the README beside the scripts). The bundle lists the phases in no order. The mission's dialogue and music sequences, its cinematics and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: accelerator is slice set 8, lowercitadel 40, strength 88, wisdom 104). One run of the live capture (Xbox 360, build 51539; label capture) shows the party start in slice 8 (the activity table's private_start of 24 is never seen) and move 8, 104, 40, 88. A phase's region here is the slice its first objective is served in in that run. The capture is of one run: it gives the order and the slices, not timings, and no timing is taken from it.`,
  sliceNote: "# slices: one run of the live capture (Xbox 360, build 51539); test targets, not constants",
  phases: [
    {
      name: "phase_wisdom",
      region: "accelerator",
      short: "goto the Lower Citadel (the start)",
      comment: `the walk out of the start slice; the first phase, so once the party is ready the activity goes live here. One objective, goto, whose trigger has no volume row and is bound to the phase's location row (lowercitadel): one run of the live capture shows it served in slices 8 and 104 and again in 40. The Hall of Wisdom's squads (${WIS}) are placed as the phase starts, the way the 56578 reference's older Wisdom script has them (that script is of build 41375: this bundle's squads are named alike in 56578, the tasks are checked against the export): the landing, hub and bridge troopers, wizards and the Nightmask on their tasks, and the bridge's thrall cutter and wizards at the bridge volume. The reference waits two seconds after the activity goes live before the goto objective.`,
      objectives: ["pf_objective_goto"],
      areas: { pf_objective_goto: "lowercitadel" },
      decls: [["location", "lowercitadel"]],
      encs: [WIS],
      body: `${READY}
${WIS}.begin_hall()
sleep(2)
pf_objective_goto.announce()
sleep_until(pf_objective_goto.reached())
pf_objective_goto.finish()`,
    },
    {
      name: "phase_lowercitadel",
      hardWipe: true,
      region: "lowercitadel",
      short: "the ultra trigger, the loot",
      comment: `the Lower Citadel. Two objectives in the order one run of the live capture shows them, both active in slice 40: the ultra trigger (a volume with its own trigger) and the loot. The objective's loot row is enabled as it starts (the Knight's key: what drops is the client's content) and it is done when the pickup is counted, as the reference's loot objective clears on the pickup. The pickup is not yet seen in game: ours, a stand-in, with the arena's ultra and its minions dead and no pickup reported it is done 30 s later. The encounter (${LOW}) is woken as the phase starts: the reference loads it with the bubble, and its drops, waves and halls each go in at their own trigger volume, on the tasks the reference names; the arena goes in as the loot objective starts (the reference waits for the loot flag).`,
      objectives: ["pf_obj_ultra_trigger", "pf_objective_loot"],
      encs: [LOW],
      loot: ["pf_objective_loot"],
      body: `${LOW}.begin_bubble()
pf_obj_ultra_trigger.announce()
sleep_until(pf_obj_ultra_trigger.reached())
pf_obj_ultra_trigger.finish()
pf_objective_loot.announce()
pf_objective_loot._loot.enable()  # before the arena goes in, so the Knight cannot die first
${LOW}.begin_citadel()
sleep_until(pf_objective_loot._loot.get_count() >= 1 or ${LOW}.arena_cleared())
# Stand-in (ours) until a lab run shows the pickup: with the arena cleared and no pickup reported, the objective finishes after 30 s.
sleep_until_timeout(pf_objective_loot._loot.get_count() >= 1, 30)
pf_objective_loot.finish()
sleep(2)`,
    },
    {
      name: "phase_strength",
      hardWipe: true,
      region: "lowercitadel",
      short: "goto Strength, kill",
      comment: `the way to Strength and the first fight. Two objectives in the order one run of the live capture shows them: goto (the trigger has no volume row and is bound to the phase's location row, strength; active in slice 40 and again in 88) and kill (active in 88). The two music triggers (pt_music_str_start, pt_music_str_alt) are declared; the music is not written. The Strength bundle (${STR}) follows the 56578 reference as the kill starts (the reference starts it on the bubble volume, which the party has crossed by then): the two guard squads go in on their task, the thrall and the entry guards at their own volumes, the stairs squads a few seconds after the stairs volume. The reference's kill objective counts eight deaths of the guards; here it is done once the two guard squads are dead OR a player has entered the objective volume (pt_obj with tv_obj), whichever comes first (stand-in, ours: a tester found the scan held back by enemies that stayed standing; the reference resets pt_obj as the guards are placed and does not read it). The reference's cave squads are not placed (the reference does not place them).`,
      objectives: ["pf_objective_goto", "pf_objective_kill"],
      areas: { pf_objective_goto: "strength" },
      decls: [["location", "strength"]],
      trigs: ["pt_music_str_start", "pt_music_str_alt"],
      encs: [STR],
      body: `pf_objective_goto.announce()
sleep_until(pf_objective_goto.reached())
pf_objective_goto.finish()
pf_objective_kill.announce()
${STR}.begin_kill()
sleep_until(${STR}.kill_gate_open())
pf_objective_kill.finish()`,
    },
    {
      name: "phase_strength_b",
      hardWipe: true,
      region: "strength",
      short: "interact, defend",
      comment: `the second half of Strength. Two objectives in the order one run of the live capture shows them, both in slice 88: the interaction and the defence. The placement object of the interaction (pf_obj_strength_interact_place, an object with its filter; one run of the live capture shows its row change while the kill objective runs) is placed as the interaction starts (ours) and the objective is done once a player has used it. The console, cage and spec-ops objects of ${STR} (o_m3_console_scan, o_m3_console_cage, o_m3_spec_ops) and its rear squad (sq_m3_rear) are placed with it (the doors are not: they are route doors, opened with the gates when the way to Strength starts), the rear squad being placed only (the defence does not wait on it). The placement's object has no import identifier in the export: it is bound to the identifier of the interaction's listener (pf_obj_strength_interact._object; ours: the pairing is read from the row names), so the flag and the interaction carry it, and the script clears the flag once it has seen the use (the Ghost's scan then ends). The defence follows the 56578 reference: it is a timed scan and ends when the console's device position reaches 1, not when a squad falls. The placement object goes to device position 0.3 when the interaction is done and to 1 a second after the activity completes (the reference's values). The scan is the reference's timeline (77 s after the console is used: the cage, the spec ops marker, then the reference's waves at 11, 20, 42, 45, 58 and 77 s, the console reaching 1 at the end); the wave announcement (seq_wave_announce1) is started a second after the spec ops marker is up, and the climax trigger group is on during the defence.`,
      objectives: ["pf_obj_strength_interact", "pf_obj_strength_defend"],
      decls: [["trigger_group", "tg_moon_m3_climax_so"]],
      instances: [[`${W}_interact`, "pf_obj_strength_interact_place"]],
      seqs: ["seq_wave_announce1"],
      userImport: [BIND.line],
      encs: [STR],
      body: `pf_obj_strength_interact.announce()
pf_obj_strength_interact_place.arm()
${STR}.begin_interact()
sleep_until(pf_obj_strength_interact_place.used())
pf_obj_strength_interact_place.disarm()
pf_obj_strength_interact.finish()
pf_obj_strength_interact_place._object.set_device_position(0.3)
${STR}.begin_defend()
pf_obj_strength_defend.announce()
tg_moon_m3_climax_so.activate()
sleep_until(${STR}.spec_ops_up())
sleep(1)
seq_wave_announce1.start()
sleep_until(${STR}.scan_done())
pf_obj_strength_defend.finish()
tg_moon_m3_climax_so.deactivate()
set_activity_complete()
sleep(1)
pf_obj_strength_interact_place._object.set_device_position(1)`,
    },
    {
      name: "phase_strength_complete",
      region: "strength",
      short: "the end (inferred last)",
      outro: true,
      comment: `the end of the mission. Inferred: the phase row has no objective and no other row; it is placed last. The activity is completed by the defence phase, the moment the scan is done (the 56578 reference), so this phase does nothing. The lifetime ends the game after the results (30 follows the #506 scripts' usage and the 56578 reference).`,
      objectives: [],
      body: `pass`,
    },
  ],
  encounters: [
    {
      bundle: WIS,
      header: `The Hall of Wisdom: the bundle ${WIS} (slice set 104). The squads, their tasks and the order are taken from the 56578 reference notes' Wisdom encounter (an older build's: 56578 has none; the squads are named alike in this export and every task named is a task of its objective), written here from tables. As the phase starts the landing, hub and bridge squads go in on their tasks and the Nightmask without one. The bridge thrall: once a player reaches pt_spawn_thrall (and not pt_dont_spawn_thrall first), a second later a cutter brings the two thrall squads in on the thrall task, the bridge wizards follow eight seconds after that, each thrall squad is topped up twice as it thins to one, and the cutter leaves. The cutter flies a command script: arrive at the entry path, drop, depart. Not written: the landing and hub thrall and the reactor squads (the reference places none).`,
      extraDecls: ["c_command_script __cs"],
      body(e) {
        e.sq(...HALL.map(([n]) => n), "sq_bridge_nightmask", "sq_bridge_thrall", "sq_bridge_thrall_b", "sq_bridge_wizard", "sq_cutter");
        e.member("sq_cutter__pilot");
        e.decl("control_point_set", "cps_cutter_1_entry");
        e.decl("control_point_set", "cps_cutter_1_exit");
        e.trig("pt_spawn_thrall", "pt_dont_spawn_thrall");
        return `${FIELD}

${SHIP_RUNTIME}

def begin_hall():
${HALL.map(([n, t]) => `    field(${n}, "${t}")`).join("\n")}
    arm_squad(sq_bridge_nightmask)
    sq_bridge_nightmask.place()
    bridge_party.wake()

script bridge_party():
    sleep_until(pt_spawn_thrall.is_triggered() or pt_dont_spawn_thrall.is_triggered())
    if pt_spawn_thrall.is_triggered():
        sleep(1)
        bridge_casters.wake()
        for sq in [sq_bridge_thrall, sq_bridge_thrall_b]:
            arm_squad(sq)
            sq.set_task("${BRIDGE_THRALL}")
        ${flyIn("sq_cutter__pilot", "cps_cutter_1_entry", CUTTER_IN)}
        sleep(${DROP_AFTER})
        sq_cutter__pilot.drop_squad(sq_bridge_thrall)
        sq_cutter__pilot.drop_squad(sq_bridge_thrall_b)
        top_up_a.wake()
        top_up_b.wake()
        sleep(3)
        ${flyOut("sq_cutter__pilot", "cps_cutter_1_exit", CUTTER_OUT)}

script bridge_casters():
    sleep(8)
    field(sq_bridge_wizard, "${BRIDGE}")

script top_up_a():
    top_up(sq_bridge_thrall)

script top_up_b():
    top_up(sq_bridge_thrall_b)

def top_up(sq):
    for i in range(2):
        sleep_until(sq.alive_count() > 1)  # the squad is up: a count of 0 before its first report is not a squad thinned to one
        sleep_until(sq.alive_count() <= 1)
        sq.respawn()`;
      },
    },
    {
      bundle: LOW,
      header: `The Lower Citadel: the bundle ${LOW} (slice set 40). The groups, their tasks and the order are taken from the 56578 reference notes' encounter of it (an older build's: 56578 has none; every task named is a task of its objective), written here from tables. begin_bubble() is the bubble loading: the dynamic props are created, the wormway Knights go in (no task), the strength side's first wave goes in and its second once the first is dead. Each other group goes in a second after its own volume (${GROUPS.map(([pt]) => pt).join(", ")}), the wisdom wave's second squad a second after its first is dead. The two cutter drops: the wisdom Knights at pt_dropship_wisdom, the strength Knights at pt_dropship_strength once the wisdom Knights are dead. Stand-in (ours): the strength drop's task. The reference writes the name deck for it, which is not one of the objective's nine tasks in this export; the drop takes the task the strength waves and hall are on. begin_citadel() is the arena: the ultra and its minions, the second minions once the first are dead, as the loot objective starts (the reference waits for the loot flag); the objective clears on the pickup of the key, or, as a stand-in (ours: the pickup is not yet seen in game), 30 s after the arena's death.`,
      extraDecls: ["c_command_script __cs"],
      body(e) {
        e.bools.push("arena_done = false", "dropped_wisdom = false", "dropped_strength = false");
        e.obj("dynamics");
        e.sq("sq_wormway", "sq_strength_wave1", "sq_strength_wave2", "sq_wisdom_wave1", "sq_wisdom_wave2", ...GROUPS.map(([, n]) => n), "sq_drop_wisdom_cutter", "sq_drop_wisdom", "sq_drop_strength_cutter", "sq_drop_strength", "sq_arena", "sq_arena_minions", "sq_arena_minions_2");
        e.member("sq_drop_wisdom_cutter__pilot");
        e.member("sq_drop_strength_cutter__pilot");
        for (const n of ["cps_drop_wisdom_entry_path", "cps_drop_wisdom_exit_path", "cps_drop_strength_entry_path", "cps_drop_strength_exit_path"]) e.decl("control_point_set", n);
        e.trig("pt_dropship_wisdom", "pt_dropship_strength", "pt_wisdom_wave", ...GROUPS.map(([pt]) => pt));
        const groups = GROUPS.map(([pt, n, t]) => `script at_${pt.slice(3)}():
${atVolume(pt, `field(${n}, "${t}")`)}`).join("\n\n");
        const wake = ["at_main", "at_wisdom_wave", "at_wisdom_drop", "at_strength_drop", ...GROUPS.map(([pt]) => `at_${pt.slice(3)}`)].map((n) => `    ${n}.wake()`).join("\n");
        return `${FIELD}

${SHIP_RUNTIME}

${DROP_FROM}

${FERRY("wisdom", WISDOM_DROP)}

${FERRY("strength", STRENGTH_DROP)}

def begin_bubble():
    for prop in dynamics:
        prop.create()
    arm_squad(sq_wormway)
    sq_wormway.place()
${wake}

script at_main():
    field(sq_strength_wave1, "${STRENGTH_DECK}")
    sleep_until(${e.D("sq_strength_wave1")})
    field(sq_strength_wave2, "${STRENGTH_DECK}")

script at_wisdom_wave():
${atVolume("pt_wisdom_wave", `field(sq_wisdom_wave1, "${WISDOM_WAVE}")
sleep_until(${e.D("sq_wisdom_wave1")})
sleep(1)
field(sq_wisdom_wave2, "${WISDOM_WAVE}")`)}

script at_wisdom_drop():
${atVolume("pt_dropship_wisdom", "ferry_wisdom()")}

script at_strength_drop():
    sleep_until(pt_dropship_strength.is_triggered())
    sleep_until(not dropped_wisdom or ${e.D("sq_drop_wisdom")})
    sleep(1)
    ferry_strength()

${groups}

def begin_citadel():
    arena.wake()

script arena():
    field(sq_arena, "0x91D0E73E")
    field(sq_arena_minions, "0xF071D9A4")
    sleep_until(${e.D("sq_arena_minions")})
    field(sq_arena_minions_2, "0xF071D9A4")
    sleep_until(${e.D("sq_arena", "sq_arena_minions", "sq_arena_minions_2")})
    arena_done = true

def arena_cleared():
    return arena_done`;
      },
    },
    {
      bundle: STR,
      // o_m3_doors is a route door by its row (the rows name no trigger for it): the body below creates it and sets it to 1.
      doors: ["o_m3_doors"],
      header: `Strength: the bundle ${STR} (slice set 88). The squads, tasks, delays and order are taken from the 56578 reference notes' encounter (every task named is a task of obj_strength_m3 in the export), written here from tables. begin_kill() is the bubble: a second on and again a second the console is created, the two guard squads go in on their task and the doors are created and set to 1; the thrall and the entry guards go in a second after pt_intro_thrall, the stairs squads three and six seconds after pt_guard_entry. The reference starts on the bubble volume; the party has crossed it when the kill starts, so this starts at once (ours). The kill is the two guards' deaths or pt_obj (the reference counts eight deaths). begin_interact() is the guards being dead: the volume reset, the console created and, a second on, the doors. begin_defend() is the console used, a table of waits and steps (the cage, the console at 0.3, the spec ops marker, the doors, the squads in waves, the console at 1 at 77 s after the use, the cage going a second later). The reference's cave squads are not placed.`,
      body(e) {
        e.bools.push("kill_done = false");
        e.sq(...STR_ALL.map(([n]) => n));
        e.trig("pt_bubble", "pt_intro_thrall", "pt_guard_entry", "pt_obj");
        e.decl("objective", "obj_strength_m3"); // the bundle has two objectives (the other is the ambient's): the build cannot pick one, so the body sets this one
        e.obj("o_m3_doors", "o_m3_console_scan", "o_m3_console_cage", "o_m3_spec_ops");
        const onTask = (list, t) => list.map((n) => `field(${n}, "${t}")`);
        const defend = [
          [0, ["o_m3_console_cage.create()"]],
          [1, ["o_m3_console_scan.set_device_position(0.3)"]],
          [5, ["o_m3_spec_ops.create()", "o_m3_spec_ops.set_device_position(1)"]],
          [1, ["pt_bubble.reset()"]],
          [2, ["o_m3_doors.create()"]],
          [2, [...onTask(["sq_m3_rear"], "0x4EA73E1E"), ...onTask(["sq_m3_thrall_a"], "0xF705539D")]],
          [9, onTask(["sq_m3_push_a_a", "sq_m3_push_a_b", "sq_m3_push_a_c"], "0x07FDAD6B")],
          [22, onTask(["sq_m3_exploder1"], "0xF705539D")],
          [3, onTask(["sq_m3_exploder2"], "0xF705539D")],
          [13, onTask(["sq_m3_push_b_a", "sq_m3_push_b_b"], "0x07FDAD6B")],
          [19, ["o_m3_console_scan.create()", "o_m3_console_scan.set_device_position(1)", "o_m3_console_cage.set_device_position(1)"]],
          [1, ["o_m3_console_cage.delete_object()"]],
        ];
        return `def field(sq, task):
    sq.set_objective(obj_strength_m3)
    sq.set_task(task)
    sq.place()

def begin_kill():
    open_fight.wake()

script open_fight():
    sleep(1)
    pt_bubble.reset()
    sleep(1)
    o_m3_console_scan.create()
    field(sq_m3_guard_front, "0xE44052CC")
    field(sq_m3_guard_rear, "0xE44052CC")
    pt_obj.reset()
    o_m3_doors.create()
    o_m3_doors.set_device_position(1)
    at_intro.wake()
    at_stairs.wake()
    sleep_until(${e.D("sq_m3_guard_front", "sq_m3_guard_rear")})
    kill_done = true

script at_intro():
    sleep_until(pt_intro_thrall.is_triggered())
    sleep(1)
    field(sq_m3_thrall_intro, "0x384EF6E2")
    field(sq_m3_guard_entry, "0x90642075")

script at_stairs():
    sleep_until(pt_guard_entry.is_triggered())
    sleep(3)
    field(sq_m3_thrall_stairs, "0xC951DCDD")
    sleep(3)
    field(sq_m3_trooper_stairs, "0x36135323")

def kill_cleared():
    return kill_done

# Stand-in (ours): the kill is over when the guards are dead or a player has reached the objective volume (pt_obj); a tester found the scan held back by enemies that stayed standing.
def kill_gate_open():
    return kill_done or pt_obj.is_triggered()

def begin_interact():
    wake_console.wake()

script wake_console():
    pt_bubble.reset()
    o_m3_console_scan.create()
    sleep(1)
    o_m3_doors.create()

def begin_defend():
    scan_run.wake()

script scan_run():
${timeline(defend)}

def spec_ops_up():
    return o_m3_spec_ops.is_alive()

def scan_done():
    return o_m3_console_scan.get_device_position() >= 1`;
      },
    },
  ],
};

if (process.argv[1]?.endsWith("moon_m3.mjs")) console.log(JSON.stringify(build(spec)));
