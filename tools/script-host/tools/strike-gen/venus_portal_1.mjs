// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Nexus (world venus_portal_1; activity 309 and the strike activities that name the same world). Names and types are the
// content export's. The phase order and the slice sets are those of the live capture of this strike (Xbox 360, build 51539;
// notes/d1-live-captures-2026-11-05.md). Which squad takes which step, every delay and every time limit are stand-ins, not seen
// in the game's data. Much of this world's squads sit in the phase rows themselves, so their phases place them.
import { bundleKit } from "./carry.mjs";
import { READY, build } from "./build.mjs";
import { ownReadme } from "./own.mjs";

const W = "venus_portal_1";
const DS = "enc_dig_site_strike1";
const EN = "enc_engineering_strike1";
const RU = "enc_ruins_strike1";

const nn = (stem, ...n) => n.map((x) => `${stem}${x}`);
const FLOOR1 = nn("sq_floor1_fallen", "01", "02", "03", "04", "04a", "05", "06", "06a", "07", "08", "08a");
const HOLD = nn("sq_objective", "01", "02", "03", "04", "05", "06", "07", "08");
const WAVES = ["4", "6", "8"].map((w) => nn("sq_strike0", `1_${w}`, `2_${w}`, `3_${w}`));
const GUARDS = [...nn("sq_boss_guard0", 1, 2, 3, 4, 5, 6), "sq_boss_enforcer"];

// a phase's own squads: pointed at the phase's objective, placed, waited on until cleared
function phaseWaits(objective, refs) {
  // These explicitly placed combat squads live on phase rows without member lists.
  const slots = refs.map(ref => ({ ref, mode: ref === "sq_boss" ? "never" : "plain", why: ref === "sq_boss" ? "in the last fight of this world, before its end" : "" }));
  const kit = bundleKit(W, slots);
  return {
    instances: slots.map((_, i) => [W + "_squadwait", "cw_" + i]),
    defs: `${kit.defs}

def place_all(squads):
    for sq in squads:
        sq.set_objective(${objective})
        carry_mark(sq)
        sq.place()

def all_dead(squads):
    for sq in squads:
        if not squad_gone(sq):
            return false
    return true

def fight(squads):
    place_all(squads)
    sleep(8)
    sleep_until(all_dead(squads))`,
  };
}
const list = (names) => `[${names.join(", ")}]`;
const squads = (...names) => names.map((n) => ["squad", n]);

const spec = {
  world: W,
  phaseBundle: "strike_1_activity",
  start: ["0x1AD5E415", "engineering_phase"], // the region hash of slice set 120 (its name was not found)
  pad: 24,
  generic: true,  // squads are pointed at their bundle's one objective though the encounters open a door
  rootComment: `The Nexus (world venus_portal_1; activity 309 and the strike activities that name the same world). The root starts nothing of its own: it declares the five phase rows of its bundle in the order they are played. The order and the slice sets are those of the live capture of this strike (Xbox 360, build 51539); the order inside a phase and every delay are stand-ins.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: dig_site is slice set 40, engineering 56, vex_ruins 216; slice set 120 has no name found and is written as its region hash). The capture starts in 120 and moves 120, 56, 40, 216.`,
  phases: [
    {
      name: "engineering_phase",
      region: "0x1AD5E415",
      short: "engineering: the floors and the squads to kill",
      comment: `engineering. Once the party is ready the activity goes live. The bubble objective (done at its trigger, bound to the phase's location) with the floors' Fallen, released at the entrance volume or after 60 s (ours); then kill the engineering squads, after which the portal's end door is opened (when they are dead). The door is also opened if the location is not reached within 120 s (ours). The doors door_a_object and door_b_object are not written: their bundle (0xdf991594) is only in slice set 16, off this strike's route as far as we know.`,
      objectives: ["engineering_bubble_objective", "kill_squad_engineering"],
      areas: { engineering_bubble_objective: "engineering" },
      decls: [["location", "engineering"], ["objective", "obj_engineering_strike_phase"], ["object", "o_portal_end_door"], ...squads(...FLOOR1, ...HOLD)],
      trigs: ["pt_engineering_entrance01"],
      encs: [EN],
      ...phaseWaits("obj_engineering_strike_phase", HOLD),
      body: `${READY}
engineering_bubble_objective.announce()
sleep_until_timeout(pt_engineering_entrance01.is_triggered(), 60)  # open value: ours
${EN}.begin_floor2()
place_all(${list(FLOOR1)})
sleep_until_timeout(engineering_bubble_objective.reached(), 120)  # open value: ours
if not engineering_bubble_objective.reached():
    # the door may stand before the volume
    o_portal_end_door.create()
    o_portal_end_door.set_device_position(1)
sleep_until(engineering_bubble_objective.reached())
engineering_bubble_objective.finish()
kill_squad_engineering.announce()
fight(${list(HOLD)})
kill_squad_engineering.finish()
o_portal_end_door.create()
o_portal_end_door.set_device_position(1)`,
    },
    {
      name: "engineering_trans_phase",
      region: "engineering",
      short: "the way on to the dig site",
      comment: `the walk to the dig site. Done when a player has entered the phase's monitor (pm_bubble_dig_site) since the last hard wipe, even if they left it again, or after 180 s (ours): the dig site itself waits for its own volume.`,
      objectives: ["obj_generic_engineering"],
      monitors: ["pm_bubble_dig_site"],
      body: `obj_generic_engineering.announce()
sleep_until_timeout(pm_bubble_dig_site.was_entered(), 180)  # open value: ours
obj_generic_engineering.finish()`,
    },
    {
      name: "dig_site_phase",
      region: "dig_site",
      short: "the dig site",
      comment: `the dig site. One objective, go to the dig site; its squads fight on the way, and the dig site's door (strike_door_device) opens after its squad waits release (a reported standing squad holds; a squad never reported can carry once other squad reports flow).`,
      objectives: ["trigger_volume_dig_site"],
      encs: [DS],
      body: `trigger_volume_dig_site.announce()
${DS}.begin()
sleep_until(trigger_volume_dig_site.reached())
trigger_volume_dig_site.finish()
sleep_until(${DS}.door_open())`,
    },
    {
      name: "ruins_phase",
      region: "vex_ruins",
      short: "the ruins: the waves and the boss",
      comment: `the ruins. Go to the ruins (the ledge's Vex at their volume), then kill: three waves, then the boss with its guards and the enforcer. The phase ends when the boss is dead. The warpstorms, the boss's invincibility hop-on and the volume monitors are not written.`,
      objectives: ["trigger_volume_ruins", "kill_squad_ruins"],
      decls: [["objective", "obj_ruins_strike"], ...squads(...WAVES.flat(), "sq_boss", ...GUARDS)],
      encs: [RU],
      ...phaseWaits("obj_ruins_strike", [...WAVES.flat(), "sq_boss"]),
      body: `trigger_volume_ruins.announce()
${RU}.begin_ledge()
sleep_until(trigger_volume_ruins.reached())
trigger_volume_ruins.finish()
kill_squad_ruins.announce()
${WAVES.map((w) => `fight(${list(w)})`).join("\n")}
place_all(${list(["sq_boss", ...GUARDS])})
# The final squad needs a live report and sustained fall; missing reports do not award the kill.
sleep_until(squad_gone(sq_boss))
kill_squad_ruins.finish()`,
    },
    {
      name: "end_phase",
      region: "vex_ruins",
      short: "the end of the strike",
      outro: true,
      comment: `the end of the strike. The phase row holds nothing but its utilities row.`,
      body: `sleep(9)
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: DS,
      header: `The dig site: the encounter of dig_site_phase. The first four squads at once, the next four at the suicide volume, the last four at the hydra volume (each volume or after 60 s, ours). Which squad belongs to which volume is ours.`,
      body(e) {
        e.bools.push("open = false");
        e.trig("pt_dig_site_suicide:tv_dig_site_suicide", "pt_dig_site_hydra:tv_dig_site_hydra");
        e.obj("strike_door_device");
        return `def begin():
    sc_dig.wake()

script sc_dig():
    ${e.F("sq_strike01", "sq_strike02", "sq_strike03", "sq_strike04")}
    sleep_until_timeout(pt_dig_site_suicide.is_triggered(), 60)  # open value: ours
    ${e.F("sq_strike05a", "sq_strike05b", "sq_strike05c", "sq_strike06")}
    sleep_until_timeout(pt_dig_site_hydra.is_triggered(), 60)  # open value: ours
    ${e.P("sq_strike07", "sq_strike08", "sq_strike09", "sq_strike10")}
    sleep_until(${e.D("sq_strike07", "sq_strike08", "sq_strike09", "sq_strike10")})
    strike_door_device.create()
    strike_door_device.set_device_position(1)
    open = true

def door_open():
    return open`;
      },
    },
    {
      bundle: EN,
      header: `The engineering floor above: the second floor's Fallen, placed with the first floor's (engineering_phase).`,
      body(e) {
        return `def begin_floor2():
    ${e.P(/^sq_floor2_fallen0[1-5]$/)}`;
      },
    },
    {
      bundle: RU,
      header: `The ruins' entrance: the Vex of the ledge, at its volume.`,
      body(e) {
        e.trig("pt_ledge:tv_ledge");
        return `def begin_ledge():
    sc_ledge.wake()

script sc_ledge():
    sleep_until(pt_ledge.is_triggered())
    ${e.P(/^sq_ruins_ledge0[1-4]$/)}`;
      },
    },
  ],
};

console.log(JSON.stringify(build(spec)));

ownReadme(W, "The Nexus", "activity 309", "venus_portal_1.mjs",
  "The phase order and slice sets are those of the\nlive capture of this strike (Xbox 360, build 51539). The order inside a phase, the doors' open times and every time limit are\nstand-ins until a run of ours confirms them. Not written: the dialogue, the warpstorms, the boss's invincibility, the ambient\nsquads, a hard wipe.");
