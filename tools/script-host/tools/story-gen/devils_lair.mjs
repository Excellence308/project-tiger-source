// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Devils' Lair (world cosmo_portal_1; activity 302, and the heroic, nightfall and playlist activities that name the same world),
// written from the rows of the content export with the region and trigger order of the live capture of activity 302. Names, types and
// the order of the capture's phase triggers are evidence; which squad belongs to which step, the order of the waves and every
// condition that ends a step without a trigger or volume row are stand-ins of ours.
import path from "node:path";
import { cappedWaits } from "../strike-gen/carry.mjs";
import { lairOrders } from "../strike-gen/lair_orders.mjs";
import { OUT, write } from "../strike-gen/lib.mjs";
import { INTERACT_CLASS } from "./common.mjs";

const W = "cosmo_portal_1";
const REF = "enc_refinery_portal1";
const BLAST = "enc_blast_portal1";
const SHIP = "enc_ship_portal1";

// Stand-in (ours): no squad blocks the strike for ever. Every wait on squads is capped (survivors stay); only the boss's death is not.
const capped = (e, ...pats) => `sleep_until_timeout(${e.D(...pats)}, 240)  # stand-in, ours: capped`;
const fight = (e, ...pats) => `${e.P(...pats)}\n    ${capped(e, ...pats)}`;

export const spec = {
  world: W,
  phaseBundle: "cosmo_portal1_activity",
  start: ["rocketyard", "phase00"],
  pad: 8,
  generic: true, // the console's device position below must not turn off the shared squad arming
  extraClasses: [[`${W}_interact`, INTERACT_CLASS(W, "Used by the refinery's console.")]],
  rootComment: `The Devils' Lair (world cosmo_portal_1; activity 302 and the heroic, nightfall and playlist activities that name the same world). The root starts nothing of its own: it declares the eight phase rows of its bundle in the order of the number in their names, and each phase is the mission file beside it. Authored for this project from the rows of the content export and the order of a live capture's triggers (Xbox 360, build 51539); it is not Bungie's script. STAND-INS (ours), all of them: which squads belong to which step and the order of the waves; squads placed directly in place of their dropships; the tank and the boss as the kill that ends their step; the two doors opened after the tank; the console's fallback (180 s after the fight before it); every wait on squads but the boss's capped at 240 s; no hard wipe.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: rocketyard is slice set 160, refinery 152, blast 16, ship 168), in the order the capture walks them. The start is the Rocket Yard (160), as the activity table says.`,
  phases: [
    {
      name: "phase00",
      region: "rocketyard",
      short: "the Rocket Yard: to the refinery",
      comment: `the walk from the Rocket Yard. Once the party is ready the activity goes live and the first objective points at the refinery; the phase ends in the objective's volume. The Rocket Yard's ambient squads are not this strike's.`,
      objectives: ["obj_s1_phase00_m1"],
      body: `sleep_until(c_player_script_utilities.all_players_are_ready())
c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.active)
obj_s1_phase00_m1.announce()
sleep_until(obj_s1_phase00_m1.reached())
obj_s1_phase00_m1.finish()`,
    },
    {
      name: "phase01",
      region: "refinery",
      short: "the refinery: in to the laser grid",
      comment: `the refinery. The laser grid stands. A goto objective, with the trash squads at their volume and the Fallen and Hive playfight at theirs (both also released by reaching the objective, so a skipped volume cannot hang the phase); then the second objective, which has no trigger of its own, ends at the central volume (pt_refinery_central01, the capture's order). The trash and playfight squads are placed and not waited on. Ending the second objective there is ours.`,
      objectives: ["obj_s1_phase01_m1", "obj_s1_phase01_m2"],
      trigs: ["pt_wake_trash01", "pt_wake_playfight01", "pt_refinery_central01"],
      encs: [REF],
      body: `pt_refinery_central01.reset()  # armed before the lines: a fast party may pass the volume during them
${REF}.raise_grid()
obj_s1_phase01_m1.announce()
sleep_until(pt_wake_trash01.is_triggered() or obj_s1_phase01_m1.reached())
${REF}.place_trash()
sleep_until(pt_wake_playfight01.is_triggered() or obj_s1_phase01_m1.reached())
${REF}.place_playfight()
sleep_until(obj_s1_phase01_m1.reached())
obj_s1_phase01_m1.finish()
obj_s1_phase01_m2.announce()
sleep_until(pt_refinery_central01.is_triggered())
obj_s1_phase01_m2.finish()`,
    },
    {
      name: "phase02",
      region: "refinery",
      short: "the refinery: use the console, then hold while the Ghost scans",
      comment: `the hack. The objective is announced and the console becomes usable (the encounter); the party uses it, the Ghost's scan starts and the Repel objective counts the three laser webs as they come down, one per wave. The order is the original's. The places of the lines (m02_x20 to m02_x60) and the alarm are ours.`,
      objectives: ["obj_s1_phase02_m1"],
      bare: ["po_repel_fallen01"],
      seqs: ["m02_alarm", "m02_x20", "m02_x30", "m02_x40", "m02_x50", "m02_x60"],
      encs: [REF],
      body: `obj_s1_phase02_m1.announce()
${REF}.begin_waves()
sleep_until(${REF}.scan_started())
m02_x20.start()
m02_alarm.start()
obj_s1_phase02_m1.finish()
po_repel_fallen01.set_incoming()
po_repel_fallen01.set_active()
po_repel_fallen01.progress_activate(0, 3)
sleep_until(${REF}.wave_count() >= 1)
po_repel_fallen01.progress_update(1)
m02_x30.start()
sleep_until(${REF}.wave_count() >= 2)
po_repel_fallen01.progress_update(2)
m02_x40.start()
sleep_until(${REF}.wave_count() >= 3)
po_repel_fallen01.progress_update(3)
po_repel_fallen01.set_complete()
m02_x50.start()
sleep_until_timeout(m02_x50.is_done(), 15)  # open value: ours
m02_x60.start()
po_repel_fallen01.clear()`,
    },
    {
      name: "phase03",
      region: "refinery",
      short: "the refinery: on to the tank",
      comment: `past the grid. A goto objective, done at its volume, with the second trash squads placed on the way (which phase they belong to is ours).`,
      objectives: ["obj_s1_phase03_m1"],
      encs: [REF],
      body: `obj_s1_phase03_m1.announce()
${REF}.place_exit_trash()
sleep_until(obj_s1_phase03_m1.reached())
obj_s1_phase03_m1.finish()`,
    },
    {
      name: "phase04",
      region: "blast",
      short: "the Devil Walker",
      comment: `the tank. One player objective; the fight starts at the phase's own volume (pt_play_s01_x100_s01_x110, the first trigger of the capture in this region) and the objective is done when the Devil Walker (sq_tank) is dead. The door of the phase is then opened (when it opens is ours).`,
      objectives: ["obj_s1_phase04_m1"],
      trigs: ["pt_play_s01_x100_s01_x110"],
      decls: [["object", "o_cosmo_strike01_door01"]],
      encs: [BLAST],
      body: `pt_play_s01_x100_s01_x110.reset()  # armed before the lines
obj_s1_phase04_m1.announce()
# the party can pass the volume during phase03's completion line, before this phase can arm it: the wait is bounded
sleep_until_timeout(pt_play_s01_x100_s01_x110.is_triggered(), 30)  # open value: ours
${BLAST}.begin_tank()
sleep_until(${BLAST}.tank_cleared())
obj_s1_phase04_m1.finish()
o_cosmo_strike01_door01.create()
o_cosmo_strike01_door01.set_device_position(1)`,
    },
    {
      name: "phase05",
      region: "ship",
      short: "into the Lair: to Sepiks and past its guards",
      comment: `into the Lair. The hangar door is opened (ours), a goto objective is done at its volume, then the second objective: the guards fight at the arena's entry volume (pt_arenaentry01) and the objective is done when they are dead. That the four sq_bossbattle_fallen squads are the guards is ours.`,
      objectives: ["obj_s1_phase05_m1", "obj_s1_phase05_m2"],
      decls: [["object", "o_cosmo_strike01_hangar_door01"]],
      encs: [SHIP],
      body: `o_cosmo_strike01_hangar_door01.create()
o_cosmo_strike01_hangar_door01.set_device_position(1)
${SHIP}.arm_entry()
obj_s1_phase05_m1.announce()
sleep_until(obj_s1_phase05_m1.reached())
obj_s1_phase05_m1.finish()
obj_s1_phase05_m2.announce()
${SHIP}.begin_guards()
sleep_until(${SHIP}.guards_cleared())
obj_s1_phase05_m2.finish()`,
    },
    {
      name: "phase06",
      region: "ship",
      short: "Sepiks Prime",
      comment: `Sepiks Prime. One player objective, done when the boss is dead.`,
      objectives: ["obj_s1_phase06_m1"],
      encs: [SHIP],
      body: `obj_s1_phase06_m1.announce()
${SHIP}.begin_boss()
sleep_until(${SHIP}.boss_cleared())
obj_s1_phase06_m1.finish()`,
    },
    {
      name: "phase07",
      region: "ship",
      short: "the end of the strike",
      outro: true,
      comment: `the end of the strike.`,
      objectives: ["obj_s1_phase07_m1"],
      body: `obj_s1_phase07_m1.announce()
sleep(3)
obj_s1_phase07_m1.finish()
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: REF,
      orders: lairOrders,
      header: `The refinery: the encounter of phase01 to phase03 (slice set 152). The trash squads, the Fallen and Hive playfight, the three laser webs with their nut blocks and behaviour objects, the console (sp_placement_array) with the Ghost's scan cage, and three waves: suppressors01-03 with fallen01a and 01b, then 01c once 3 or fewer of a and b are left, then the Shank squads fallen01d and 01e once a, b and c are down; then the fallen02 squads; then the Hive squads and the fallen03 with suppressors04 and 05 (their captain is in fallen03c). One web falls after each wave. The order of the console, the first wave and the webs is the original's. STAND-INS (ours): which squads make waves two and three; the web falls on the death of its whole wave, except that the two flying Shank squads are waited on for 90 s at most after their placement, so one that cannot be reached or is miscounted never blocks the strike; a wait on squads ends after 240 s with the survivors left; a console not used within 180 s of the fight before it ending (itself capped) starts the scan by itself, so the step is never a dead end. Also ours: which squad takes which task of the bundle's AI objectives (tools/strike-gen/lair_orders.mjs). Not written: the laser web's pusher, the squad groups and the firing areas.`,
      extraDecls: [`${W}_interact sp_placement_array`],
      body(e) {
        e.bools.push("scanning = false");
        const webs = [["0101", "0102"], ["0201", "0202", "0203"], ["0301", "0302"]].map((ids, i) => [
          `o_laserweb0${i + 1}`,
          ...ids.flatMap((id) => [`o_laserweb_nutblock${id}`, `o_laserweb_behavior${id}`]),
        ]);
        e.obj(...webs.flat(), "o_ghost_scan_cage_orb", "o_ghost_scan_cage_cyln");
        const drop = (i) => webs[i].map((n) => `    ${n}.delete_object()`).join("\n");
        return `int waves = 0

def raise_grid():
${webs.flat().map((n) => `    ${n}.create()`).join("\n")}

def place_trash():
    ${e.P(/^sq_trash01_/)}

def place_playfight():
    ${e.P(/^sq_playfight_/)}

def place_exit_trash():
    ${e.P(/^sq_trash02_/)}

def begin_waves():
    sc_waves.wake()

script sc_waves():
    sp_placement_array.arm()
    # stand-in, ours: never a dead end, and the countdown starts only once the fight before the console is over
    sleep_until_timeout(sp_placement_array.used() or ${e.D(/^sq_trash01_/, /^sq_playfight_/)}, 240)
    sleep_until_timeout(sp_placement_array.used(), 180)
    sp_placement_array.disarm()
    sp_placement_array._object.set_device_position(0.1)
    sleep(1)
    o_ghost_scan_cage_orb.create()
    o_ghost_scan_cage_cyln.create()
    scanning = true
    sleep(5)
    ${e.P(/^sq_objective_suppressors0[1-3]$/, /^sq_objective_fallen01[ab]$/)}
    # stand-in, ours: a 0 reported before a squad has spawned is not a loss
    sleep_until_timeout(sq_objective_fallen01a.was_reported_alive() and sq_objective_fallen01b.was_reported_alive(), 15)
    sleep_until_timeout(sq_objective_fallen01a.alive_count() + sq_objective_fallen01b.alive_count() <= 3 or ${e.D(/^sq_objective_fallen01[ab]$/)}, 240)
    ${e.P("sq_objective_fallen01c")}
    ${capped(e, /^sq_objective_fallen01[a-c]$/)}
    ${e.P(/^sq_objective_fallen01[de]$/)}
    sleep_until_timeout(${e.D(/^sq_objective_fallen01[de]$/)}, 90)  # stand-in, ours: flying squads, capped
    ${capped(e, /^sq_objective_suppressors0[1-3]$/)}
    sleep(3)
${drop(0)}
    waves = 1
    ${fight(e, /^sq_objective_fallen02[a-e]$/)}
    sleep(3)
${drop(1)}
    waves = 2
    ${fight(e, /^sq_objective_hive0[1-4]$/)}
    ${fight(e, /^sq_objective_(fallen03[a-c]|suppressors0[45])$/)}
    sleep(2)
    o_ghost_scan_cage_orb.delete_object()
    o_ghost_scan_cage_cyln.delete_object()
    sleep(1)
${drop(2)}
    waves = 3

def scan_started():
    return scanning

def wave_count():
    return waves`;
      },
    },
    {
      bundle: BLAST,
      orders: lairOrders,
      header: `The blast yard: the encounter of phase04 (slice set 16). The Devil Walker (sq_tank) with the Fallen of the left, right, middle, rear and door squads and the two shank squads. STAND-INS (ours): the tank is placed directly (the dropship that carries it, sq_dropship_tank, and its flight paths are not written); all the Fallen are placed with it, and only the tank's death ends the fight; which squad takes which task of the bundle's AI objectives (tools/strike-gen/lair_orders.mjs). Not written: the anti-cheese squad, monitor and volume, the squad groups and the firing areas.`,
      body(e) {
        e.bools.push("tank_done = false");
        return `def begin_tank():
    sc_tank.wake()

script sc_tank():
    ${e.P("sq_tank", /^sq_fallen_(left|right|mid|rear|door)\d+$/, /^sq_fallen_shanks0[12]$/)}
    ${capped(e, "sq_tank")}
    tank_done = true

def tank_cleared():
    return tank_done`;
      },
    },
    {
      bundle: SHIP,
      orders: lairOrders,
      header: `The Lair: the encounter of phase05 and phase06 (slice set 168). The guards (the four sq_bossbattle_fallen squads), Sepiks Prime (sq_bossbattle_boss01, member __servitor) and the Fallen that join the fight in three waves while it stands: reinforcements 1, reinforcements 2, then the drop squads and the sweeper, each with shanks. STAND-INS (ours): the waves come as the one before dies (no health thresholds), the drop squads are placed directly (sq_dropship_fallen01 and its paths are not written), and only the boss's death ends the fight; which squad takes which task of the bundle's AI objectives (tools/strike-gen/lair_orders.mjs). Not written: the boss's teleports, shields, invulnerability and soul effects, o_sepix_stim, the anti-cheese squads, the kill volumes, the squad groups and the firing areas.`,
      body(e) {
        e.bools.push("guards_done = false", "boss_done = false");
        e.trig("pt_arenaentry01");
        e.member("sq_bossbattle_boss01__servitor");
        return `# armed at the phase's start, before the lines: a fast party may pass the volume during them
def arm_entry():
    pt_arenaentry01.reset()

def begin_guards():
    sc_guards.wake()

script sc_guards():
    sleep_until(pt_arenaentry01.is_triggered())
    ${fight(e, /^sq_bossbattle_fallen0[1-4]$/)}
    guards_done = true

def guards_cleared():
    return guards_done

def begin_boss():
    sc_boss.wake()

script sc_boss():
    ${e.P("sq_bossbattle_boss01")}
    sc_adds.wake()
    wait_fall(sq_bossbattle_boss01__servitor)
    sleep_until(${e.D("sq_bossbattle_boss01")})
    boss_done = true

# no wave is placed once Sepiks is dead
script sc_adds():
    ${e.P("sq_bossbattle_reinf01", "sq_bossbattle_shanks01")}
    sleep_until_timeout(boss_done or ${e.D("sq_bossbattle_reinf01", "sq_bossbattle_shanks01")}, 240)  # stand-in, ours: capped
    if not boss_done:
        ${e.P("sq_bossbattle_reinf02", "sq_bossbattle_shanks02")}
        sleep_until_timeout(boss_done or ${e.D("sq_bossbattle_reinf02", "sq_bossbattle_shanks02")}, 240)  # stand-in, ours: capped
    if not boss_done:
        ${e.P(/^sq_bossbattle_(dropsquad0[12]|sweeper01|shanks0[34])$/)}

def boss_cleared():
    return boss_done`;
      },
    },
  ],
};

export function readme() {
  cappedWaits(W, {
    standing: "In this world a squad reported alive is still capped: the script stops waiting on it after 240 s (90 s for the two flying Shank squads of the refinery) and goes on, the survivors left. Only the boss's death has no cap.",
    clock: "In this world a clock can end a step: the caps above, and the console's 180 s fallback.",
  });
  write(path.join(OUT, W, "README.md"), `<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ${W}: the project's own The Devils' Lair script (build 56578)

BullShcript source for the strike The Devils' Lair (world \`${W}\`; activity 302 and the activities that name the same world). It is **ours**, written from the rows of the content export and the order of the triggers of a live capture (Xbox 360, build 51539) of activity 302; it is not Bungie's script. Generator: \`tools/script-host/tools/story-gen/devils_lair.mjs\`. The stand-ins are listed in the root script's comment and in each encounter's header. Load it with \`D1_SCRIPTS_DIR_FOR=${W}=<this folder>\`.

Offline results only: the replay in \`tools/script-host/test/four_strikes.test.mjs\` runs it on the content export with the lab assist. Nothing here says the strike works in game.
`);
}
