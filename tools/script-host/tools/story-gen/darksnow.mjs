// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY } from "../strike-gen/build.mjs";
import { CUTSCENE_CLASS, buildBatch6 } from "./batch6_common.mjs";
import { PRELUDE, beats, lane } from "./beats.mjs";

export const W = "mission_darksnow";
// The phase bundle has no name found (0xc07cc82c): the root names it by its group id. The three encounter bundles have none either:
// each is a file named for its group id.
const PHASES = 0xc07cc82c;
const STRONGHOLD = "bundle_b38f4748";
const BASE = "bundle_0e747941";
const AIRFIELD = "bundle_15823806";

const GOTO = "enter_base_trigger_volume_objective";
const INVESTIGATE = "investigate_base_trigger_volume_objective";
const KILL = "kill_taken_objective";
const AIR = "goto_airfield_trigger_volume_objective";
const EXFIL = "exfil_trigger_volume_objective";

export const spec = {
  world: W,
  phaseBundle: PHASES,
  rootBundle: PHASES,
  start: ["stronghold", "intro_cine_stronghold_phase"],
  pad: 30,
  binds: { 3: [["reveal_trigger", "reveal_volume"]], 5: [["ship_fly_in_trigger", "ship_fly_in_volume"]] },
  extraClasses: [[`${W}_cutscene`, CUTSCENE_CLASS(W)]],
  encountersComment: `The encounters are the mission's own bundles; none has a name found, so each is a file named for its group id. Which phase and objective a squad belongs to is ours; that one run of the live capture serves it, and in which order, is capture (see the README). The dialogue and music bundle (0x1702136e) is not written.`,
  rootComment: `The Coming War (world ${W}; activity 235 and the activities that name the same world). The root starts nothing of its own: it declares the seven phase rows of its bundle (0xc07cc82c; no name was found for it, so the bundle is named by its group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export; the start slice, the objective order and the slice sequence come from one run of the live capture (Xbox 360, build 51539) of this same world (provenance label capture); the place of the outro phase (outro_cine_airfield_phase) is inferred; the flow inside a phase is read from row names and is ours or inferred wherever it says so. It is not Bungie's script (see the README beside the scripts). The bundle lists the phases in no order. The mission's dialogue and music sequences, its other cinematics and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: airfield is slice sets 0 and 1, which share one hash, base slice set 8, and stronghold slice sets 24 and 25, which share another). One run of the live capture (Xbox 360, build 51539; label capture) shows the party start in slice 25 (the activity table's start) and move 25, 24, 8, 0 and then, once the activity is complete, 1. A phase's region here is the slice its first objective is served in: the opening cinematic plays in slice 25 before the first objective, the first two objectives are served in 24 and 25, the reveal and the way to the airfield are served in 8, and the exfil in 0. The capture is of one run: it gives the order and the slices, not timings, and no timing is taken from it.`,
  sliceNote: "# slices: one run of the live capture (Xbox 360, build 51539); test targets, not constants",
  phases: [
    {
      name: "intro_cine_stronghold_phase",
      region: "stronghold",
      short: "the opening cinematic (the start)",
      comment: `the start, so once the party is ready the activity goes live here. The phase row holds only the cinematic bookend_154_cop_cinematic and no objective; one run of the live capture shows one cinematic in slice 25 before the first objective, and which cinematic it is is not observed, so that this one is the opening is inferred from the phase's name and its place in the type-60 order. It plays for the party and the phase ends when it is done (a player watching or skipping it). What it shows is not written; playback is never on the wire.`,
      objectives: [],
      instances: [[`${W}_cutscene`, "bookend_154_cop_cinematic"]],
      body: `${READY}
bookend_154_cop_cinematic.play()
sleep_until(bookend_154_cop_cinematic.done())`,
    },
    {
      name: "kill_cabal_stronghold_phase",
      region: "stronghold",
      short: "enter the base (the stronghold)",
      comment: `the stronghold. One objective, ${GOTO} (a volume with its own trigger; one run of the live capture shows it served in slice 24): that it is done when the party is in the volume is inferred from the row names. The stronghold's two squads that run shows change (back_anchor_squad, then running_cabal_squad; the bundle's other squads stay idle there) are placed as the objective starts (ours: that they belong to it is not observed). The phase's two ghost links, its other cinematic (ci_154a_sto) and the stronghold's objects, sequences and triggers are not written.`,
      objectives: [GOTO],
      encs: [STRONGHOLD],
      body: `${STRONGHOLD}.begin_stronghold()
sleep(2)  # the 56578 reference notes: 1 s, the takeoff, 1 s, then the objective
${GOTO}.announce()
sleep_until(${GOTO}.reached())
sleep(3)
${GOTO}.finish()`,
    },
    {
      name: "enter_base_phase",
      region: "stronghold",
      short: "investigate the base",
      comment: `the way into the base. One objective, ${INVESTIGATE} (a volume with its own trigger; one run of the live capture shows it active in slice 24 and then in slice 8): that it is done when the party is in the volume is inferred from the row names. The base's bundle (${BASE}) is served on the entry to slice 8, with its squads in the order that run shows them change; the first group (the visage squad and the first two psion squads) is placed as the objective starts (ours: which objective a squad belongs to is not observed).`,
      objectives: [INVESTIGATE],
      encs: [BASE],
      body: `${BASE}.begin_base()
sleep(2)
${INVESTIGATE}.announce()
sleep_until(${INVESTIGATE}.reached())
sleep(3)
${INVESTIGATE}.finish()`,
    },
    {
      name: "taken_reveal_base_phase",
      region: "base",
      short: "the reveal, kill the Taken",
      comment: `the Taken reveal. One run of the live capture shows the reveal trigger (reveal_trigger, with its volume reveal_volume) crossed just before the objective ${KILL} starts, so the objective starts once the trigger has fired (trigger firing is never on the wire: inferred from that order). The knight squad, the last two psion squads and the hall squads that run shows change next (taken_knight_squad, init_psion_squad03 and 04, door_phalanx_squad, hall_cabal_squad, hall_psion_squad, cabal_playfight_squad) are placed as the objective starts (ours), and it is done once the knight squad is dead (ours: what counts is not observed). The phase's other objective, trip_mine_objective, never activates in that run and is not scripted (open); its mine object, nav point and the reveal's music are not written.`,
      objectives: [KILL],
      decls: [["trigger_volume", "reveal_volume"], ["player_trigger", "reveal_trigger"]],
      encs: [BASE],
      body: `sleep_until_timeout(reveal_trigger.is_triggered(), 20)  # open value: ours; the spot lies close behind the door, and nobody should wait for it for ever
sleep(1)
${BASE}.begin_reveal()
sleep_until(${BASE}.knight_arrived())
sleep(2)
${KILL}.announce()
sleep_until(${BASE}.knight_dead())
sleep(2)
${KILL}.finish()`,
    },
    {
      name: "goto_airfield_phase",
      region: "base",
      short: "go to the airfield",
      comment: `the way to the airfield. One objective, ${AIR} (a volume with its own trigger; one run of the live capture shows it active in slice 8 and then in slice 0): that it is done when the party is in the volume is inferred from the row names. The hall squads that run shows change last in the base bundle (hall_phalanx_squad01 to 03, hall_anchor_squad01 and 02, hall_anchor_phalanx_squad01) are placed as the objective starts (ours). The phase's return-to-orbit override is not written.`,
      objectives: [AIR],
      encs: [BASE, AIRFIELD],
      body: `${AIRFIELD}.open_door()
sleep(0.4)
${BASE}.open_hall()
sleep(11.6)  # 0.9 s, then 8.7 s of dialogue, then 2 s: the 56578 reference notes
${AIR}.announce()
sleep_until(${AIR}.reached())
sleep(3)
${AIR}.finish()`,
    },
    {
      name: "exfil_airfield_phase",
      region: "airfield",
      short: "exfil from the airfield",
      comment: `the airfield. One objective, ${EXFIL} (a volume with its own trigger; one run of the live capture shows it active in slice 0). The airfield's bundle (${AIRFIELD}) is served on the entry to slice 0: its squads, in four groups in the order that run shows them change, are placed as the objective starts (ours: which objective they belong to is not observed). The ship's fly-in trigger (ship_fly_in_trigger, with its volume ship_fly_in_volume) is crossed before the exfil is done (inferred from the row names; trigger firing is never on the wire). The phase's wipe-players hop-on (never used in that run), its cinematic ci_159_sep_entry (unidentified), its return-to-orbit override and the airfield's other rows are not written.`,
      objectives: [EXFIL],
      decls: [["trigger_volume", "ship_fly_in_volume"], ["player_trigger", "ship_fly_in_trigger"]],
      encs: [AIRFIELD],
      body: `${AIRFIELD}.begin_airfield()
${AIRFIELD}.harvester_crash()
${AIRFIELD}.exfil()
sleep(2.8)
${EXFIL}.announce()
sleep_until(ship_fly_in_trigger.is_triggered())
sleep_until(${EXFIL}.reached())
${EXFIL}.finish()
${AIRFIELD}.ship_arrived()`,
    },
    {
      name: "outro_cine_airfield_phase",
      region: "airfield",
      short: "the outro cinematic (inferred last)",
      outro: true,
      comment: `the end of the mission. One run of the live capture shows the activity complete once the exfil is done and one cinematic playing after it (in slice 1, the airfield's second slice); which cinematic it is is not observed, so that this phase is that one is inferred from its name and the type-60 order, and it is scripted last. The activity is completed as the phase starts (that run shows the completion before the cinematic), then the fade-out sequence plays (its order against the cinematic is inferred from the names), then the cinematic bookend_159_sep_exit_cinematic. The lifetime then ends the game after the results (30 follows the #506 scripts' usage, unverified). What the cinematic shows is not written; playback is never on the wire.`,
      objectives: [],
      instances: [[`${W}_cutscene`, "bookend_159_sep_exit_cinematic"]],
      body: `sleep(3.9)
set_activity_complete()
sleep(0.5)
bookend_159_sep_exit_cinematic.play()
sleep_until(bookend_159_sep_exit_cinematic.done())`,
    },
  ],
  encounters: [
    {
      bundle: STRONGHOLD,
      id: 0xb38f4748,
      header: `The stronghold: the bundle 0xb38f4748 (slice set 24; no name found for it). Written: the two squads one run of the live capture shows change, in that order (back_anchor_squad, running_cabal_squad). Not written: the other squads (mid, anchor, ledge, below-ledge, dropship, scare-tactics and crawler squads, which stay idle in that run), the objects, the explosion and damage sequences, the triggers and their volumes, the command scripts, the firing areas and the squad groups: one run of the live capture does not show them change and what places them is not in the rows.`,
      body(e) {
        e.decl("objective", "mission_darksnow_impactsite_objective");
        e.sq("back_anchor_squad", "running_cabal_squad");
        e.obj("takeoff_object", "stronghold_strobelight_object", "buzzby_object");
        e.trig("flyover_trigger:flyover_volume", "mid_anchor_trigger:mid_anchor_volume", "buzzby_trigger:buzzby_volume", "pt_cabal_crawler3:tv_cabal_crawler3");
        return `${PRELUDE}

# The stronghold as lanes of beats (see beats.mjs; the 56578 reference notes' triggers, tasks and gaps): the strobe light and the takeoff pad stand at the
# start, the two squads come at the flyover trigger, the pad and the strobe change at the mid anchor trigger, and the buzzby ship comes and goes.
def begin_stronghold():
    back_anchor_squad.set_objective(mission_darksnow_impactsite_objective)
    running_cabal_squad.set_objective(mission_darksnow_impactsite_objective)
    ${beats(e, [
      ["prop", "stronghold_strobelight_object", "create"], ["prop", "stronghold_strobelight_object", 0], ["prop", "takeoff_object", "create"], ["prop", "takeoff_object", 0],
      ...["lane_flyover", "lane_anchor", "lane_buzzby"].map((n) => ["wake", n]),
    ])}

${lane(e, "lane_flyover", [["trig", "flyover_trigger"], 0.4, ["place", ["back_anchor_squad", "fallback"], ["running_cabal_squad", "fallback"]]])}

${lane(e, "lane_anchor", [["trig", "mid_anchor_trigger"], 1.1, ["prop", "takeoff_object", 1], 0.5, ["prop", "stronghold_strobelight_object", 1]])}

${lane(e, "lane_buzzby", [["trig", "buzzby_trigger"], 1.5, ["prop", "buzzby_object", "create"], ["trig", "pt_cabal_crawler3"], 1.4, ["prop", "buzzby_object", "delete"]])}`;
      },
    },
    {
      bundle: BASE,
      id: 0x0e747941,
      header: `The base: the bundle 0x0e747941 (slice set 8; no name found for it). Written: the squads one run of the live capture shows change after the party enters slice 8, in the order that run shows them: the visage squad and the four psion squads with the knight (visage_squad, init_psion_squad01, init_psion_squad02, taken_knight_squad, init_psion_squad03, init_psion_squad04), then door_phalanx_squad, hall_cabal_squad, hall_psion_squad and cabal_playfight_squad, then the hall phalanxes and anchors. Not written: the ambush, back-hall, portal and casualty squads, the lures and strobes, the objects, the triggers, the doors and the audio hop-on, the firing areas and the squad groups: one run of the live capture does not show them change and what places them is not in the rows. The split into the three groups the phases place is ours.`,
      body(e) {
        const psions = ["init_psion_squad01", "init_psion_squad02", "init_psion_squad03", "init_psion_squad04"];
        const hall = ["door_phalanx_squad", "hall_cabal_squad", "hall_psion_squad", "cabal_playfight_squad", "hall_phalanx_squad01", "hall_phalanx_squad02", "hall_phalanx_squad03", "hall_anchor_squad01", "hall_anchor_squad02", "hall_anchor_phalanx_squad01"];
        e.bools.push("knight_here = false");
        e.decl("objective", "mission_darksnow_base_objective");
        e.sq(...psions, "taken_knight_squad", ...hall, "taken_portal_squad01");
        e.member("taken_portal_squad01__centurion");
        e.decl("device", "taken_door_device");
        e.decl("device", "post_taken_door_device");
        e.trig("hall_spawn_trigger:hall_spawn_volume", "hall_phalanxes_trigger:hall_phalanxes_volume", "hall_anchor_trigger:hall_anchor_volume");
        const T = (task, ...ns) => ns.map((n) => [n, task]);
        return `${PRELUDE}

# The base as lanes of beats (see beats.mjs; the 56578 reference notes' tasks, triggers and gaps; its lures, strobes, elevator cinematic, portal
# performances and Taken effect are not written).
def begin_base():
    for sq in ${e.list([...psions, "taken_knight_squad", ...hall])}:
        sq.set_objective(mission_darksnow_base_objective)
    # 1 is open: the original has it so until the reveal; without an order it stands shut (hosted runs, 27 December 2026)
    ${beats(e, [["prop", "taken_door_device", 1], ["member", "taken_portal_squad01__centurion"]])}

# the reveal: the original shuts the door behind the party (not written, so nobody is shut out), 10 s later the psion squads and the knight come, and the psions fall back in turn
def begin_reveal():
    ${beats(e, [["wake", "lane_reveal"]])}

${lane(e, "lane_reveal", [
  10, ["place", ...T("psions", ...psions), ["taken_knight_squad", "0xBE3D4ABB"]], ["flag", "knight_here"], 3,
  ["tasks", ["init_psion_squad02", "psions_upper_back"]], 1, ["tasks", ["init_psion_squad04", "psions_upper_back"]], 3, ["tasks", ["init_psion_squad01", "psions_upper_back"]],
])}

def knight_arrived():
    return knight_here

def knight_dead():
    return ${e.D("taken_knight_squad")}

# the hall: the Cabal and the Taken fight on the way to the airfield; the phalanxes and the anchors come at their own triggers
def open_hall():
    ${beats(e, [["reset", "hall_spawn_trigger", "hall_phalanxes_trigger", "hall_anchor_trigger"], ...["lane_hall", "lane_hall_p", "lane_hall_a"].map((n) => ["wake", n])])}

${lane(e, "lane_hall", [
  ["trig", "hall_spawn_trigger"], 1.3,
  ["place", ["door_phalanx_squad", "playfight_psions"], ["hall_cabal_squad", "psions_upper"], ["hall_psion_squad", "hall_cabal"], ["cabal_playfight_squad", "psions_center"]],
  ["prop", "post_taken_door_device", 1],
])}

${lane(e, "lane_hall_p", [
  ["trig", "hall_phalanxes_trigger"], 0.4, ["place", ["hall_phalanx_squad01", "hall_psions"]], 0.4, ["place", ["hall_phalanx_squad02", "hall_psions"]], 0.4,
  ["place", ["hall_phalanx_squad03", "hall_psions"]],
])}

${lane(e, "lane_hall_a", [
  ["trig", "hall_anchor_trigger"], 1,
  ["place", ["hall_anchor_squad01", "hall_phalanxes"], ["hall_anchor_squad02", "hall_phalanxes"], ["hall_anchor_phalanx_squad01", "hall_psion_back"]],
])}`;
      },
    },
    {
      bundle: AIRFIELD,
      id: 0x15823806,
      header: `The airfield: the bundle 0x15823806 (slice set 0; no name found for it). Written: the squads one run of the live capture shows change after the party enters slice 0, in four groups in the order that run shows them: the playfight and upper phalanx squads, then the elevator phalanxes and psions, then the upper bridge psion, the two lower bridge phalanxes and the bridge anchor, then the two upper bridge phalanxes. Not written: the interior and the second bridge psion squads, the blight and carrier prefabs, the doors, the objects, the triggers, the firing areas and the squad groups: one run of the live capture does not show them change and what places them is not in the rows.`,
      body(e) {
        const PSI = ["elevator_psion_squad01", "elevator_psion_squad02", "elevator_psion_squad03"];
        const PHA = ["elevator_phalanx_squad01", "elevator_phalanx_squad02"];
        const ALL = ["cabal_playfight_squad", "taken_playfight_squad", "upper_phalanx_squad", ...PSI, ...PHA, "upper_bridge_psion_squad01", "upper_bridge_phalanx_squad01", "upper_bridge_phalanx_squad02", "lower_bridge_phalanx_squad01", "lower_bridge_phalanx_squad02", "bridge_anchor_squad"];
        e.decl("objective", "mission_darksnow_airfield_objective");
        e.sq(...ALL);
        e.decl("device", "airfield_door_device");
        e.trig("upper_blight_trigger:upper_blight_volume", "bridge_blight_trigger:bridge_blight_volume", "phalanx_exfil_spawn_trigger:phalanx_exfil_spawn_volume", "elevator_blight_trigger:elevator_blight_volume");
        const T = (task, ...ns) => ns.map((n) => [n, task]);
        return `${PRELUDE}

# The airfield as lanes of beats (see beats.mjs; the 56578 reference notes' tasks, triggers and gaps; its Taken effect, blights, schism objects and carrier
# panels are not written). The elevator squads come at the elevator blight's trigger 4.6 s in (ours: the carrier panel's own trigger is a prefab row).
# The last door, before the ship: 1 is open. A tester saw it open and shut again as it was ordered to 1 and then to 0 (hosted run,
# 27 December 2026). The original's 0 comes once the party is through; it is not written, so nobody is shut out.
def open_door():
    airfield_door_device.set_device_position(1)

def begin_airfield():
    for sq in ${e.list(ALL)}:
        sq.set_objective(mission_darksnow_airfield_objective)
    ${beats(e, [["place", ["cabal_playfight_squad", "cabal_playfight"]]])}

def harvester_crash():
    pass

def exfil():
    ${beats(e, [["place", ["taken_playfight_squad", "taken_playfight"]], ...["lane_upper", "lane_bridge", "lane_exfil", "lane_elevator"].map((n) => ["wake", n])])}

${lane(e, "lane_upper", [["trig", "upper_blight_trigger"], 5, ["place", ["upper_phalanx_squad", "upper_phalanx"]]])}

${lane(e, "lane_bridge", [
  ["trig", "bridge_blight_trigger"], 4.9,
  ["place", ["upper_bridge_psion_squad01", "upper_bridge_psion"], ["lower_bridge_phalanx_squad01", "lower_bridge_phalanx"], ["lower_bridge_phalanx_squad02", "lower_bridge_phalanx"], ["bridge_anchor_squad", "bridge_anchor"]],
])}

${lane(e, "lane_exfil", [["trig", "phalanx_exfil_spawn_trigger"], 0.6, ["place", ["upper_bridge_phalanx_squad01", "upper_bridge_phalanx"], ["upper_bridge_phalanx_squad02", "upper_bridge_phalanx"]]])}

${lane(e, "lane_elevator", [
  ["trig", "elevator_blight_trigger"], 4.6,
  ["place", ...T("elevator_psion", ...PSI), ...T("elevator_phalanx", ...PHA)],
])}

# the ship arrives: everything still standing falls
def ship_arrived():
    sleep(0.1)
    for sq in ${e.list(ALL)}:
        sq.kill()`;
      },
    },
  ],
};

if (process.argv[1]?.endsWith("darksnow.mjs")) console.log(JSON.stringify(buildBatch6(spec)));
