// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { HDR, comment } from "../strike-gen/lib.mjs";
import { READY } from "../strike-gen/build.mjs";
import { buildBatch7, sections } from "./batch7_common.mjs";
import { INTERACT_CLASS } from "./common.mjs";

export const W = "mission_elevator";
// The regions are slice sets' own names (blast 16, ship 168, ball 8). No name was found for the mission's three encounter bundles: each
// is a file named for its group id (ours).
const START = "blast";
const BLAST = "bundle_4a0f2dd9";
const SHIP = "bundle_73410941";
const BALL = "bundle_9d6d5f70";
const ELEVATOR_DOOR_CLASS = `${HDR.trim()}
#
# es\\${W}\\${W}_elevator_door.esu
#
${comment("The lower door device of a ball elevator prefab (row <name>.d_door_bottom). Our name for the class.")}

device d_door_bottom

def open_bottom():
    d_door_bottom.set_device_position(1)
`;
const ELEVATOR_CLASS = `${HDR.trim()}
#
# es\\${W}\\${W}_elevator.esu
#
${comment("The ball elevator the party rides (rows <name>.d_door_bottom, .d_elevator, .d_door_top and the monitors .pm_bottom and .pm_top), ordered after one run of the live capture: the car goes up about 3 seconds after a player stands in the lower monitor (if somebody still does), the upper door opens a few seconds after an arrival, and the car comes back once the upper monitor is empty, ready for the next player. So that the car is never lost, it also comes back when nobody arrives within 90 seconds, or when the upper monitor has not emptied within 60 seconds of the door opening, and after it is sent down it is left 60 seconds before it is ordered up again. Those three limits are ours, not recorded (in that run the ride up takes about a minute). A hard wipe puts the car down and is not armed in this mission; every later phase asks for the ride again, which does nothing while it already runs. That run shuts both doors behind the party (and waits for all of it); the shutting is not written, so that nobody is shut out. Which report each order waits for is inferred from that order. The waits are in a thread of their own and hold no phase up. Our name for the class.")}

device d_door_bottom
device d_elevator
device d_door_top
player_monitor pm_bottom
player_monitor pm_top

def open_bottom():
    d_door_bottom.set_device_position(1)

def ride():
    if not sc_ride.is_running():
        sc_ride.wake()  # waking a running thread would cut its wait short

script sc_ride():
    while true:
        sleep_until(pm_bottom.get_count() > 0)
        sleep(3)  # the recorded wait
        if pm_bottom.get_count() > 0:
            d_elevator.set_device_position(1)
            sleep_until_timeout(pm_top.get_count() > 0, 90)  # limit: ours
            if pm_top.get_count() > 0:
                sleep(5)  # the recorded wait
                d_door_top.set_device_position(1)
                sleep_until_timeout(pm_top.get_count() == 0, 60)  # limit: ours
                sleep(3)  # the recorded wait
            d_elevator.set_device_position(0)
            sleep(60)  # travel time down: ours
`;

const G = (o) => `${o}.announce()\nsleep_until(${o}.reached())\n${o}.finish()`;

export const spec = {
  world: W,
  phaseBundle: W,
  start: [START, "goto_ship_phase"],
  pad: 20,
  generic: true, // the door devices are not a hand tuning of the squads: the other bundles keep their helpers
  extraClasses: [[`${W}_interact`, INTERACT_CLASS(W, "Used by the stash (pf_placement_button_loot).")], [`${W}_elevator`, ELEVATOR_CLASS], [`${W}_elevator_door`, ELEVATOR_DOOR_CLASS]],
  binds: { 1: [["skip_gantry_trigger", "skip_gantry_volume"]] },
  encountersComment: `The encounters are the mission's own bundles; none has a name found, so each is a file named for its group id. Which phase and objective a squad belongs to is ours; that one run of the live capture serves it, and in which order, is capture (see the README). The bundles of the slices that run does not visit are not used. Doors that are device rows (type 22) are sent only with D1_AH_SCRIPTS_DEVICE_ROWS=1.`,
  rootComment: `Cayde's Stash (world ${W}; activity 241 and the activities that name the same world). The root starts nothing of its own: it declares the five phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export; the start slice, the objective order and the slice sequence come from one run of the live capture (Xbox 360, build 51539) of this same world (provenance label capture); the flow inside a phase is read from row names and is ours or inferred wherever it says so. It is not Bungie's script (see the README beside the scripts). The bundle lists the phases in no order; the order here is the one that run shows them in. In that run the credits cinematic (activity 229) follows as a separate activity and is not part of this script. The mission's dialogue and music sequences, its cinematics and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: blast is slice set 16, ship 168 and ball 8). One run of the live capture (Xbox 360, build 51539; label capture) shows the party start in slice 16 and move 16, 168, 8. A phase's region here is the slice its first objective is served in: the first two phases in blast and the rest in ball. The capture is of one run: it gives the order and the slices, not timings, and no timing is taken from it.`,
  sliceNote: "# slices: one run of the live capture (Xbox 360, build 51539); test targets, not constants",
  phases: [
    {
      name: "goto_ship_phase",
      region: START,
      short: "go to the ship (the start)",
      comment: `the start, so once the party is ready the activity goes live here. One objective, goto_ship_trigger_volume_objective (a goto: done once its own trigger has fired; trigger firing is never on the wire), active in the start slice. The blast bundle's (${BLAST}, served on the entry to slice 16) first squads in the order one run of the live capture shows them change (the Fallen dropship squad, then the left and right Taken snipers) are placed as it starts and the objective waits for its trigger; they are not waited on (ours). The phase's door controller object is created and ordered as one run of the live capture orders it.`,
      objectives: ["goto_ship_trigger_volume_objective"],
      encs: [BLAST],
      instances: [["object", "door_controller_object"]],
      body: `door_controller_object.create()
door_controller_object.set_device_position(0)  # ours: at 0 before it is opened; the run shows it at 0 before
${READY}
goto_ship_trigger_volume_objective.announce()
door_controller_object.set_device_position(1)  # one run of the live capture shows it as this objective changes
${BLAST}.begin_start()
sleep_until(goto_ship_trigger_volume_objective.reached())
goto_ship_trigger_volume_objective.finish()`,
    },
    {
      name: "gantry_ball_phase",
      region: START,
      short: "the ball, the bridge, the gantry",
      comment: `the gantry. Three objectives in the order one run of the live capture shows them: goto_ball (a goto, active in slice 16, then 168, then 8), goto_bridge (a goto, slice 8) and gantry_objective (slice 8). The phase's elevator objective (elevator_objective) never appears in that run and is declared, never announced (open). The first objective places the blast bundle's next squads (the left and right Taken squads, then the centre anchor) and, once they are dead (ours), the ship bundle's (${SHIP}, served on the entry to slice 168) two psion squads, right then left; it is done once its trigger has fired. The ball's bundle (${BALL}, served on the entry to slice 8) holds the rest, in the order that run shows them: the elevator squad (placed once the bundle's elevator-spawn trigger has fired: inferred from the row name) and the two ambush groups (once the ambush trigger has fired: inferred), placed as the goto-bridge objective starts, which is done once its own trigger has fired; and the mid-section squads (once the mid-section spawn trigger has fired: inferred), placed as the gantry objective starts. That objective is the scan of the circuit box (gantry_ghost_link, on with start_scan()), and it is done after 120 s in any case or at the phase's skip-gantry trigger (inferred from its name). The ball monitor is declared; what it gates is not observed. The doors and the elevator are ordered in the ball's bundle. The pipes object and the phase's own elevator device are not written.`,
      objectives: ["goto_ball", "elevator_objective", "goto_bridge", "gantry_objective"],
      decls: [["trigger_volume", "skip_gantry_volume"], ["player_trigger", "skip_gantry_trigger"]],
      instances: [["interactable_incident_listener", "il_gantry"]],
      userImport: ['il_gantry.bind_scan("0x5BF0AA06", "gantry_ball_phase.gantry_ghost_link")'],
      monitors: ["ball_monitor"],
      encs: [BLAST, SHIP, BALL],
      body: `goto_ball.announce()
# one run of the live capture creates the hangar door and the three lower elevator doors at 1 during this objective (the elevator doors with nothing the party did just before)
${SHIP}.open_hangar_door()
${BALL}.open_elevator_doors()
${BALL}.rest_devices()  # ours: at 0 before the later phases move them
${BALL}.ride_elevator()
${BALL}.begin_bridge()  # waits for its triggers itself; the first lies ahead of this objective's end (a hosted run, 27 December 2026)
${BLAST}.begin_second()
# or the party ran past them (ours): who isn't killed stays behind, and the way goes on
sleep_until(${BLAST}.second_cleared() or goto_ball.reached())
${SHIP}.begin_psions()
sleep_until(${SHIP}.psions_cleared() or goto_ball.reached())
sleep_until(goto_ball.reached())
goto_ball.finish()
goto_bridge.announce()
sleep_until(goto_bridge.reached())
goto_bridge.finish()
gantry_objective.announce()
${BALL}.begin_gantry()
# the Ghost at the circuit box; the mid-section squads can't end it, they stand beyond the gantry this lowers (hosted runs, 27 December 2026)
il_gantry.start_scan()
sleep_until_timeout(il_gantry.is_scanned() or skip_gantry_trigger.is_triggered(), 120)  # open value: ours; the scan here is not seen yet
il_gantry.stop_scan()
gantry_objective.finish()`,
    },
    {
      name: "climb_ball_phase",
      region: "ball",
      short: "climb to the boss",
      comment: `the climb. One objective, goto_boss_trigger_volume_objective (a goto), active in slice 8. The phase's checkpoint objective (checkpoint_trigger_volume_objective) never appears in that run and is declared, never announced (open); the three gantry-fall triggers (pt_gantry_fall_a to pt_gantry_fall_c, with their volumes) are declared and what they gate is not observed. The ball's bundle's next squads, in the order one run of the live capture shows them change, are placed as the objective starts, each group once its trigger has fired (inferred from the row names: the ring spawn, the knight-ring spawn, the Taken-ring spawn and the lift spawn triggers): the two Fallen ring squads and the ring sniper; the first phalanx ring squad; the second phalanx ring squad; the lift sniper, lift squad, lift anchor and boss-kill squad. The objective is done once its own trigger has fired. The phase's two objects (the gantry arm and the elevator) are not written.`,
      objectives: ["goto_boss_trigger_volume_objective", "checkpoint_trigger_volume_objective"],
      trigs: ["pt_gantry_fall_a", "pt_gantry_fall_b", "pt_gantry_fall_c"],
      encs: [BALL],
      body: `goto_boss_trigger_volume_objective.announce()
# that run opens the lower door of the middle elevator again about a minute after the ride, with nothing the party did; here it comes with the objective (inferred)
${BALL}.ride_elevator()
${BALL}.begin_ring()
sleep_until(goto_boss_trigger_volume_objective.reached())
goto_boss_trigger_volume_objective.finish()`,
    },
    {
      name: "boss_ball_phase",
      region: "ball",
      short: "kill the boss",
      comment: `the boss. One objective, pf_gen_obj_boss (no trigger of its own), active in slice 8. The ball's bundle's last squads in the order one run of the live capture shows them change (the boss squad, the three psion boss squads, the three boss snipers) are placed once the bundle's boss trigger has fired (inferred from the row name) and the objective is done once the boss squad is dead (ours: that this is what it counts is inferred from the row names). The boss's shade performance is declared; what it does is not in the rows.`,
      objectives: ["pf_gen_obj_boss"],
      encs: [BALL],
      body: `pf_gen_obj_boss.announce()
${BALL}.ride_elevator()  # for a start at this phase
${BALL}.open_ball_panels()  # one run of the live capture shows it as this objective starts
${BALL}.begin_boss()
sleep_until(${BALL}.boss_cleared())
pf_gen_obj_boss.finish()`,
    },
    {
      name: "get_item_ball_phase",
      region: "ball",
      short: "take the stash (the end)",
      outro: true,
      comment: `the stash. One objective, pf_objective_button_loot (no trigger of its own), active in slice 8; the phase is the last of the run's type-60 order. Nothing observed says what completes the objective (the loot button is an object and filter pair the phase holds, not written): its wait is an open value of ours. The phase then waits a short time and completes the activity (in that run the credits cinematic, activity 229, follows as a separate activity: not part of this script). The lifetime then ends the game after the results (30 follows the #506 scripts' usage, unverified).`,
      objectives: ["pf_objective_button_loot"],
      instances: [[`${W}_interact`, "pf_placement_button_loot"]],
      handles: [BALL],
      body: `pf_objective_button_loot.announce()
pf_placement_button_loot.arm()
sleep_until_timeout(pf_placement_button_loot.used(), 180)  # stand-in, ours: an unreported use never stops the mission
pf_placement_button_loot.disarm()
${BALL}.ride_elevator()  # for a start at this phase
${BALL}.open_crate()  # one run of the live capture shows it once the loot button has been used
pf_objective_button_loot.finish()
sleep(3)  # open value: ours
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: BLAST,
      id: 0x4a0f2dd9,
      header: `The blast: the bundle 0x4a0f2dd9 (slice set 16; no name found for it). Written: the squads one run of the live capture shows change, in that order: the Fallen dropship squad; the left and right Taken snipers; the left and right Taken squads; the centre anchor. Not written: the initial Fallen and Taken squads, the mid snipers, the skiff, the blight prefabs, the schism loop objects, the Taken fx object, the blight trigger, the dropship's entry and exit paths, the firing areas and the squad groups: one run of the live capture does not show them change and what places them is not in the rows.`,
      body(e) {
        return sections(e, {
          start: [{ p: ["dropship_fallen_squad"] }, { p: ["taken_sniper_left_squad", "taken_sniper_right_squad"] }],
          second: [{ pw: ["taken_left_squad01", "taken_right_squad01"] }, { pw: ["center_anchor_squad"] }],
        });
      },
    },
    {
      bundle: SHIP,
      id: 0x73410941,
      header: `The ship: the bundle 0x73410941 (slice set 168; no name found for it). Written: the squads one run of the live capture shows change, in that order: the right psion squad, then the left. Not written: the snipers, the anchors, the psion spawn trigger and volume, the hangar door object (its device is ordered), the Taken fx object, the kill volumes, the firing areas and the squad group: one run of the live capture does not show them change and what places them is not in the rows.`,
      body(e) {
        e.decl("device", "hangar_door_device_v2");
        return `def open_hangar_door():
    hangar_door_device_v2.set_device_position(1)

` + sections(e, { psions: [{ p: ["psion_right_squad"] }, { p: ["psion_left_squad"] }, { w: ["psion_right_squad", "psion_left_squad"] }] });
      },
    },
    {
      bundle: BALL,
      id: 0x9d6d5f70,
      header: `The ball: the bundle 0x9d6d5f70 (slice set 8; no name found for it). Written: the squads one run of the live capture shows change, in that order: the elevator squad; the second ambush sniper with the lower ambush squad, then the third ambush sniper with the anchor ambush squad; the Taken mid squads 1 and 2, the mid snipers (lower, upper), the mid anchor and the Fallen mid squad; the two Fallen ring squads and the ring sniper; the first then the second phalanx ring squad; the lift sniper, lift squad, lift anchor and boss-kill squad; the boss squad; the three psion boss squads; the boss snipers (centre, left, right); the ten triggers with volumes it crosses (the elevator, ambush, mid-section, ring, lift, knight-ring, Taken-ring, remove-elevator-squad and boss triggers and pt_ketch_peace_out), declared; and the shade performance, declared and not driven (its verbs are not in the rows). Not written: the first ambush sniper, the elevator objects, the ball elevators' objects (their devices and the middle one's monitors are used), the outer elevators' other devices, the ultra invulnerability hop-on and filters, the Taken fx object, the teleport point, the ketch monitor, the spawn overrides and the squad groups: one run of the live capture does not show them change and what places them is not in the rows. That the squads of a group belong to the trigger named for them is inferred from the row names (open).`,
      extraDecls: [`${W}_elevator_door specops_ball_elevator_a`, `${W}_elevator specops_ball_elevator_b`, `${W}_elevator_door specops_ball_elevator_c`],
      body(e) {
        e.decl("device", "ball_panels_device");
        e.decl("device", "fallen_crate_device");
        e.trig(
          "elevator_spawn_trigger:elevator_spawn_volume",
          "ambush_trigger:ambush_volume",
          "midsecton_spawn_trigger:midsecton_spawn_volume",
          "spawn_ring_trigger:spawn_ring_volume",
          "knight_ring_spawn_trigger:knight_ring_spawn_volume",
          "taken_ring_spawn_trigger:taken_ring_spawn_volume",
          "lift_spawn_trigger:lift_spawn_volume",
          "remove_elevator_squad_trigger:remove_elevator_squad_volume",
          "boss_trigger:boss_volume",
          "pt_ketch_peace_out:tv_ketch_peace_out"
        );
        e.decl("performance", "shade_machine");
        return `def open_elevator_doors():
    specops_ball_elevator_a.open_bottom()
    specops_ball_elevator_b.open_bottom()
    specops_ball_elevator_c.open_bottom()

def ride_elevator():
    specops_ball_elevator_b.open_bottom()
    specops_ball_elevator_b.ride()

def rest_devices():
    ball_panels_device.set_device_position(0)
    fallen_crate_device.set_device_position(0)

def open_ball_panels():
    ball_panels_device.set_device_position(1)

def open_crate():
    fallen_crate_device.set_device_position(1)

` + sections(e, {
          bridge: [
            { g: "elevator_spawn_trigger" },
            { p: ["elevator_squad"] },
            { g: "ambush_trigger" },
            { p: ["sniper_ambush_squad02", "lower_ambush_squad"] },
            { p: ["sniper_ambush_squad03", "anchor_ambush_squad"] },
          ],
          gantry: [
            { g: "midsecton_spawn_trigger" },
            { pw: ["taken_mid_squad01", "taken_mid_squad02", "sniper_mid_lower_squad", "sniper_mid_upper_squad", "anchor_mid_squad", "fallen_mid_squad"] },
          ],
          ring: [
            { g: "spawn_ring_trigger" },
            { p: ["fallen_ring_squad01", "fallen_ring_squad02", "sniper_ring_squad"] },
            { g: "knight_ring_spawn_trigger" },
            { p: ["phalanx_ring_squad01"] },
            { g: "taken_ring_spawn_trigger" },
            { p: ["phalanx_ring_squad02"] },
            { g: "lift_spawn_trigger" },
            { p: ["lift_sniper_squad", "lift_squad", "lift_anchor_squad", "boss_kill_squad"] },
          ],
          boss: [
            { g: "boss_trigger" },
            { p: ["boss_squad"] },
            { p: ["psion_boss_squad01", "psion_boss_squad02", "psion_boss_squad03"] },
            { p: ["sniper_boss_center_squad", "sniper_boss_left_squad", "sniper_boss_right_squad"] },
            { w: ["boss_squad"] },
          ],
        });
      },
    },
  ],
};

if (process.argv[1]?.endsWith("elevator.mjs")) console.log(JSON.stringify(buildBatch7(spec)));
