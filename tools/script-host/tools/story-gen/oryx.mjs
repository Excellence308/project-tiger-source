// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY, build } from "../strike-gen/build.mjs";
import { HDR, comment } from "../strike-gen/lib.mjs";
import { INTERACT_CLASS } from "./common.mjs";
import { FERRY, FIELD, atVolume } from "./moon_m3.mjs";
import { DROP_FROM, SHIP_RUNTIME } from "./moon_ship.mjs";


export const W = "act_moon_m6_reactor";
const UC = "enc_uppercitadel_m6";
const WI = "enc_wisdom_m6";
const RE = "enc_reactor_m6";
const LOW = "enc_lowercitadel_amb1";

const BOSS_LATE = ["sq_minions_c_trooper_a", "sq_minions_c_trooper_b", "sq_minions_c_knight_a"];
const SPECOPS = `${HDR.trim()}
#
# es\\${W}\\${W}_specops.esu
#
${comment(`The reactor's own prefab as the bundle keeps it (rows sp_specops_reactor.o_reactor_core, .o_reactor_core_destruction and .o_reactor_machine, with a hop-on and an object filter that keep the core invulnerable). The script places the core and the machine without that protection, and shows the destruction once the players have broken the core. Our name for the class.`)}

object o_reactor_core
object o_reactor_core_destruction
object o_reactor_machine

def arm():
    o_reactor_core.create()
    o_reactor_machine.create()

def is_destroyed():
    return not o_reactor_core.is_alive()

def break_core():
    o_reactor_core.delete_object()
    o_reactor_core_destruction.create()
`;

export const spec = {
  world: W,
  phaseBundle: W,
  start: ["hellmouth", "phase_hellmouth"],
  generic: true, // the Lower Citadel body sets tasks itself; the other bundles keep the generic door and squad rules
  pad: 28,
  extraClasses: [[`${W}_interact`, INTERACT_CLASS(W, "Used by the reactor's button.")], [`${W}_specops`, SPECOPS]],
  encountersComment: `The encounters are the mission's own bundles, each in the file named for its bundle (the FNV-1 of the file name is the bundle's group id; the names were recovered by hashing candidates against the export's group ids, see the README).`,
  rootComment: `Shrine of Oryx (world ${W}; activity 182 and the activities that name the same world). The root starts nothing of its own: it declares the six phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export; the start slice, the objective order and the slice sequence come from the live capture (Xbox 360, build 51539) of this same world (provenance label capture); the order of the first phase (phase_hellmouth) is inferred; the flow inside a phase is read from row names and is ours or inferred wherever it says so. It is not Bungie's script (see the README beside the scripts). The bundle lists the phases in no order. The mission's dialogue and music sequences, its cinematics and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: hellmouth is slice set 16, uppercitadel 96, lowercitadel 40, wisdom 104, reactor 72). The live capture (Xbox 360, build 51539; label capture) shows the party start in slice 16 (the activity table's private_start of 24 is never seen) and move 16, 96, 40, 104, 72. A phase's region here is the slice its own name carries; a goto objective is active in the slice before its destination (the first goto is active in 16 and is done after the party enters 96, the wisdom goto is active in 40 and then 104). The capture is of one run: it gives the order and the slices, not timings, and no timing is taken from it.`,
  phases: [
    {
      name: "phase_hellmouth",
      region: "hellmouth",
      short: "the start (inferred: the intro)",
      comment: `the first phase, so once the party is ready the activity goes live here. It holds no objective row; its order (first) is inferred from that and from the intro dialogue rows of the audio bundle (seq_dialog_hellmouth_intro and the transition into the Upper Citadel), which are not written. What the phase does beyond starting the mission is not in the rows and not observed: it ends at once.`,
      objectives: [],
      body: READY,
    },
    {
      name: "phase_uppercitadel",
      region: "uppercitadel",
      short: "goto the Upper Citadel, kill",
      comment: `the Upper Citadel. Two objectives in the capture's order: goto (a volume with its own trigger, active in slice 16 and done after the party enters slice 96) and kill. The party's presence is read by the phase's monitor pm_uppercitadel and the skiff trigger (declared; the skiff's own dialogue is not written). The hall, ledge, temple and dropship squads of the encounter are ours to order; when the kill is done is not observed.`,
      objectives: ["sp_objective_goto", "sp_objective_kill"],
      decls: [["location", "uppercitadel"]],
      monitors: ["pm_uppercitadel"],
      trigs: ["pt_skiff"],
      encs: [UC],
      body: `${UC}.begin_fight()  # before the goto: the party passes the entry, ledge and temple volumes on the way to it
sp_objective_goto.announce()
sleep_until(sp_objective_goto.reached())
sp_objective_goto.finish()
sp_objective_kill.announce()
sleep_until(${UC}.baron_dead())
sp_objective_kill.finish()`,
    },
    {
      name: "phase_wisdom",
      region: "wisdom",
      short: "goto Wisdom, exit",
      comment: `the Hall of Wisdom. Two objectives in the capture's order: goto (its trigger has no volume row and is bound to the phase's location row, wisdom; active in slice 40 and then 104) and exit (a volume with its own trigger). The Wisdom side of the Lower Citadel's ambush (the bundle enc_lowercitadel_amb1, slice set 40: the Wisdom transport, hall, waves and drop) is woken as the goto starts, in slice 40 where the capture has the party (ours: that these squads belong here is not observed): each group goes in at its own volume on the task the 56578 reference names, not together. The Fallen of the way (hub, ledge, bridge anchor and neck) are placed once the party has gone to Wisdom; the slope's dregs and the reactor's squads, which the capture serves only between Wisdom and the reactor, are placed after the exit is done. The phase's monitor pm_wisdom is declared; its fallen trigger (pt_wisdom_fallen) is a row outside any phase and is not written.`,
      objectives: ["sp_objective_goto", "sp_objective_exit"],
      areas: { sp_objective_goto: "wisdom" },
      decls: [["location", "wisdom"]],
      monitors: ["pm_wisdom"],
      encs: [WI, LOW],
      body: `sp_objective_goto.announce()
${LOW}.begin_wisdom_side()
${WI}.watch_way()
sleep_until(sp_objective_goto.reached())
sp_objective_goto.finish()
sp_objective_exit.announce()
${WI}.open_doors()
${WI}.begin_way()
sleep_until(sp_objective_exit.reached())  # a place to reach: no kill is waited on
sp_objective_exit.finish()`,
    },
    {
      name: "phase_reactor",
      region: "reactor",
      short: "goto the reactor, kill, button",
      comment: `the reactor. Three objectives in the capture's order: goto (a volume with its own trigger, active in slice 72), kill (no trigger rows) and the button (no trigger rows; the button is the encounter's sp_placement_button, an object with an interactable bound to it). The chamber's troopers are the kill (ours; gameplay videos of the original show the party fighting in the chamber before it deploys its Ghost there). The entry, foyer and storage squads are on the way: a party that runs past them is not held up. The button's phase-side object (row type 61) is not written.`,
      objectives: ["sp_objective_goto", "sp_objective_kill", "sp_objective_button"],
      encs: [RE],
      body: `${RE}.begin_kill()  # before the goto: the party passes the entry, storage and foyer volumes on the way to it
sp_objective_goto.announce()
sleep_until(sp_objective_goto.reached())
sp_objective_goto.finish()
${RE}.reactor_reached()
sp_objective_kill.announce()
sleep_until(${RE}.kill_cleared())
sp_objective_kill.finish()
sp_objective_button.announce()
${RE}.arm_button()
sleep_until(${RE}.button_used())
${RE}.button_scan()
sp_objective_button.finish()`,
    },
    {
      name: "phase_reactor_darkness",
      region: "reactor",
      short: "the boss",
      comment: `the chamber. One objective, the boss (no trigger rows): the knight ultra (squad sq_boss, member __knight_ultra) with the three minion groups. The capture shows the knight's intro performance (per_knight_ultra_intro) turn on at the start of the boss: it plays as the boss is placed (the encounter's sc_boss). The invincible hop-on (ho_invincible_boss), which turns on shortly after, is left out: nothing proves when it ends. The phase's chamber volume (tv_chamber) is not written.`,
      objectives: ["sp_objective_boss"],
      encs: [RE],
      body: `sp_objective_boss.announce()
${RE}.open_doors()
${RE}.begin_boss()
sleep_until(${RE}.boss_cleared())
${RE}.button_scanned()
sp_objective_boss.finish()`,
    },
    {
      name: "phase_reactor_final",
      region: "reactor",
      short: "destroy the reactor, the end",
      outro: true,
      comment: `the end of the mission. One objective, destroy (no trigger rows): the reactor's core and machine are placed (the encounter's sp_specops_reactor prefab) and the objective is done once the players have broken the core, or after three minutes (ours). The mission then ends: the lifetime ends the game after the results (30 follows the #506 scripts' usage, unverified).`,
      objectives: ["sp_objective_destroy"],
      encs: [RE],
      body: `sp_objective_destroy.announce()
${RE}.arm_reactor()
sleep(3)
sleep_until_timeout(${RE}.core_destroyed(), 180)  # ours: the mission ends even if the core never reports its end
${RE}.break_core()
sp_objective_destroy.finish()
sleep(7)
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: LOW,
      id: 0x651ac41f,
      header: `The Lower Citadel's ambush: the bundle ${LOW} (slice set 40; the FNV-1 of the name is the group id 0x651ac41f; act_moon_m3_lowercitadel scripts the same bundle in full). The squads of its Wisdom side take their tasks, volumes and order from the 56578 reference notes' encounter of it (an older build's: 56578 has none; every task named is a task of the export): the Wisdom transport (pt_strike_front), the two Wisdom waves (pt_wisdom_wave, the second a second after the first is dead), the Wisdom hall (pt_wisdom_hall), and the Wisdom cutter with its Knights (pt_dropship_wisdom), each a second after its volume. The volumes are read from the phase start (the reference loads the bundle with the bubble). Not written: the Strength side, the wormway, the arena and its minions, the dynamic objects and the squad groups.`,
      extraDecls: ["c_command_script __cs"],
      body(e) {
        e.bools.push("dropped_wisdom = false");
        e.sq("sq_wormway", "sq_strength_wave1", "sq_strength_trans", "sq_wisdom_trans", "sq_hall_wisdom", "sq_wisdom_wave1", "sq_wisdom_wave2", "sq_drop_wisdom", "sq_drop_wisdom_cutter");
        e.member("sq_drop_wisdom_cutter__pilot");
        e.decl("control_point_set", "cps_drop_wisdom_entry_path");
        e.decl("control_point_set", "cps_drop_wisdom_exit_path");
        e.trig("pt_dropship_wisdom", "pt_strike_front", "pt_strength_bouncers", "pt_wisdom_hall");
        return `${FIELD}

${SHIP_RUNTIME}

${DROP_FROM}

${FERRY("wisdom", "0xBE170175")}

def begin_wisdom_side():
    at_drop.wake()
    at_front.wake()
    at_bouncers.wake()
    at_hall.wake()
    field(sq_wormway, "0xF25CEA8D")
    field(sq_strength_wave1, "0x3C18FBCE")

script at_drop():
${atVolume("pt_dropship_wisdom", "ferry_wisdom()")}

script at_front():
${atVolume("pt_strike_front", 'field(sq_wisdom_trans, "0xDE76F79F")')}

script at_bouncers():
${atVolume("pt_strength_bouncers", 'field(sq_strength_trans, "0xE60B0F71")')}

script at_hall():
${atVolume("pt_wisdom_hall", `field(sq_hall_wisdom, "0xF071D9A4")
field(sq_wisdom_wave1, "0xF071D9A4")
sleep_until(${e.D("sq_wisdom_wave1")})
field(sq_wisdom_wave2, "0xF071D9A4")`)}`;
      },
    },
    {
      bundle: UC,
      header: `The Upper Citadel: the encounter of phase_uppercitadel, in the bundle ${UC} (slice set 96). The entry troopers, the hall's captain, dregs and vandals, the ledge's dregs, vandals and servitor, the temple's shanks and vandals and the chain wizard, and the two dropships with their pilots. Authored from the row names; the order, and which squads come at which volume, are ours (the rows say neither). Opened, stand-in (ours): the door (o_door), as the first phase that lists the encounter starts its objective; the squads are pointed at the encounter's AI objective (obj_uppercitadel_m6). Not written: the fallen announce sequence, the kill volumes, the control-point sets of the dropships' flights, the squad groups (the rows list no children) and the nav points.`,
      body(e) {
        e.bools.push("baron_done = false");
        e.trig("pt_hall", "pt_ledge", "pt_window", "pt_temple", "pt_dropship_ledge", "pt_dropship_window");
        return `def begin_fight():
    ${e.P(/^sq_entry_/)}
    sc_hall.wake()
    sc_ledge.wake()
    sc_dropship_ledge.wake()
    sc_dropship_window.wake()
    sc_temple.wake()

# The entry troopers at once; every other group at its own volume, each on its own thread. A
# tester's session passes the volumes in another order than the one first written here, and runs
# past enemies, so no group waits for another group's volume or deaths (ours).
script sc_hall():
    sleep_until(pt_hall.is_triggered())
    ${e.P(/^sq_hall_/)}
    sleep_until(${e.D("sq_hall_captain")})
    baron_done = true

script sc_ledge():
    sleep_until(pt_ledge.is_triggered())
    ${e.P(/^sq_ledge_/)}

script sc_dropship_ledge():
    sleep_until(pt_dropship_ledge.is_triggered())
    ${e.P("sq_dropship_ledge")}

script sc_dropship_window():
    sleep_until(pt_dropship_window.is_triggered())
    ${e.P("sq_dropship_window")}

script sc_temple():
    sleep_until(pt_temple.is_triggered())
    ${e.P(/^sq_temple_/, "sq_chain_wizard")}

# The kill is the baron: the hall's captain, the only captain of the encounter (inferred: no row
# says which squad the kill counts).
def baron_dead():
    return baron_done`;
      },
    },
    {
      bundle: WI,
      lateDoors: "the door stands shut from the start of the phase; one run of the live capture shows it opening as the exit objective is announced",
      header: `The Hall of Wisdom: the encounter of phase_wisdom, in the bundle ${WI} (slice set 104). The hub's and ledge's dregs, the bridge anchor (with its knight), the neck's knight and troopers, the slope's dregs and the reactor's anchor, knight and troopers. Authored from the row names; the order is ours. The capture serves the slope's squads only during the stretch from Wisdom to the reactor, so the slope and the reactor squads are placed after the exit. The door (o_door) stands shut until the exit objective, as in one recording; the squads are pointed at the encounter's AI objective (obj_wisdom_m6). Not written: the kill volumes, the squad groups (the rows list no children) and the pt_wisdom trigger (no volume row).`,
      body(e) {
        e.trig("pt_bridge", "pt_neck", "pt_reactor");
        e.member("sq_bridge_anchor__knight");
        return `def begin_way():
    ${e.P("sq_hub_dreg", /^sq_ledge_/)}

# Each group at its own volume, on its own thread: no group waits for another's deaths, and
# nothing the mission waits on does either (ours; a party that runs on leaves them behind).
def watch_way():
    sc_bridge.wake()
    sc_neck.wake()
    sc_reactor.wake()

script sc_bridge():
    sleep_until(pt_bridge.is_triggered())
    ${e.P("sq_bridge_anchor")}

script sc_neck():
    sleep_until(pt_neck.is_triggered())
    ${e.P(/^sq_neck_/, /^sq_slope_/)}

script sc_reactor():
    sleep_until(pt_reactor.is_triggered())
    ${e.P(/^sq_reactor_/)}`;
      },
    },
    {
      bundle: RE,
      lateDoors: "the door stands shut until the boss: one run of the live capture shows it opening as the boss objective is announced",
      header: `The reactor: the encounter of phase_reactor, phase_reactor_darkness and phase_reactor_final, in the bundle ${RE} (slice set 72). The entry, foyer and storage squads (the foyer's knight and thralls, the storage's ogre, thralls and troopers), the ledge's dregs, the three minion groups, the chamber's troopers and the boss (squad sq_boss, member __knight_ultra), the button (sp_placement_button) and the reactor prefab (sp_specops_reactor). Authored from the row names; the order is ours. The door (o_door) stands shut until the boss objective, as in one recording; the squads are pointed at the encounter's AI objective (obj_reactor_m6). The knight ultra's entrance (per_knight_ultra_intro) plays as the boss is placed: the capture shows it turn on at the start of the boss, the performance key 0x4873A8E5 (combat_rifle_any_ultra_intro, the only entrance in sq_boss's table) is the content's, that this row plays it is inferred from the names, and "complete" is what every boss's entrance has: without it the scene never releases the boss (#2519). Not written: the capacitors, the invincible hop-ons (ho_invincible_boss, sp_specops_reactor.ho_invincible) and their filters (nothing proves when the boss's ends), the three minion attack objectives (they are rows of the prefab, not of the encounter's AI objective), the boss and clear filters, the action points, the kill volume, the announce sequences and the squad groups (the rows list no children).`,
      extraDecls: [`${W}_interact sp_placement_button`, `${W}_specops sp_specops_reactor`],
      body(e) {
        e.bools.push("at_reactor = false", "chamber_done = false", "boss_done = false");
        e.trig("pt_entry", "pt_foyer", "pt_storage", "pt_chamber_approach", "pt_chamber");
        e.member("sq_boss__knight_ultra");
        e.decl("performance", "per_knight_ultra_intro");
        return `def begin_kill():
    sc_entry.wake()
    sc_foyer.wake()
    sc_storage.wake()
    sc_chamber.wake()

# The entry at the start, the others each at its own volume, on its own thread: a tester's session passes the storage before
# the foyer. The kill is the chamber's troopers only (ours): another tester's session left two enemies alive in the storage
# and stood in the chamber with nothing to do.
script sc_entry():
    # At once, not at pt_entry: the party can pass that volume before this phase starts, and the host drops an old report.
    ${e.P(/^sq_entry_/, /^sq_ledge_/)}

script sc_foyer():
    sleep_until(pt_foyer.is_triggered())
    ${e.P(/^sq_foyer_/)}

script sc_storage():
    sleep_until(pt_storage.is_triggered())
    ${e.P(/^sq_storage_/)}

# The phase's goto is over: the chamber's troopers stand even when neither chamber volume was ever reported.
def reactor_reached():
    at_reactor = true

script sc_chamber():
    sleep_until(at_reactor or pt_chamber_approach.is_triggered() or pt_chamber.is_triggered())
    ${e.P(/^sq_chamber_/)}
    sleep_until(${e.D(/^sq_chamber_/)})
    chamber_done = true

def kill_cleared():
    return chamber_done

def arm_button():
    sp_placement_button.arm()

def button_used():
    return sp_placement_button.used()

# the button's scan lasts until the boss: the part position at the use, 1 as the boss objective is done
def button_scan():
    sp_placement_button._object.set_device_position(0.1)

def button_scanned():
    sp_placement_button._object.set_device_position(1)

def begin_boss():
    sc_boss.wake()

script sc_boss():
    ${e.P(/^sq_minions_a_(trooper_[ab]|thrall_a)$/, "sq_boss")}
    # The knight ultra's entrance: the content's (combat_rifle_any_ultra_intro, key 0x4873A8E5, the only entrance in
    # sq_boss's table; sq_foyer_knight's has the same key and the row is for the ultra). That this row plays it is
    # inferred from the names; the capture shows it turn on at the start of the boss. "complete" is what every
    # boss's entrance has: without it the scene never releases the boss (#2519).
    per_knight_ultra_intro.start_performance("0x4873A8E5", "complete")
    sc_boss_waves.wake()
    wait_fall(sq_boss__knight_ultra)
    boss_done = true
    for sq in ${e.list([...BOSS_LATE])}:
        sq.kill()

# The boss's helpers: Project Golden Age's recording of the original has the first three groups made up again at his first wound
# and the last three when he is nearly down. Not in it: thrall_b, the b groups and knight_b.
script sc_boss_waves():
    sleep_until(boss_done or sq_boss__knight_ultra.get_health_fraction() < 1)
    if boss_done:
        return
    for sq in [sq_minions_a_trooper_a, sq_minions_a_trooper_b, sq_minions_a_thrall_a]:
        sq.respawn()
    sleep_until(boss_done or sq_boss__knight_ultra.get_health_fraction() <= 0.1)
    if boss_done:
        return
    ${e.P(...BOSS_LATE)}

def boss_cleared():
    return boss_done

def arm_reactor():
    sp_specops_reactor.arm()

def core_destroyed():
    return sp_specops_reactor.is_destroyed()

def break_core():
    sp_specops_reactor.break_core()`;
      },
    },
  ],
};

if (process.argv[1]?.endsWith("oryx.mjs")) console.log(JSON.stringify(build(spec)));
