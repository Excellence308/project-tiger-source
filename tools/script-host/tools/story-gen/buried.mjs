// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY, build } from "../strike-gen/build.mjs";
import { INTERACT_CLASS, consoleEncounter, consoleWait, listenerBind } from "./common.mjs";
import { PRELUDE, beats, lane } from "./beats.mjs";

export const W = "act_mars_m03_penthouse";
const AT = "enc_atrium_m03";
const PH = "enc_penthouse_m03";
const DT = "bundle_4b13d95c"; // the downtown bundle that holds the console (no name found for it)

export const spec = {
  world: W,
  phaseBundle: W,
  start: ["plains", "phase_m03_downtown_goto"],
  pad: 32,
  extraClasses: [[`${W}_interact`, INTERACT_CLASS(W, "Used by the downtown console and the penthouse's close interaction.", { listener: true })]],
  encountersComment: `The encounters are the mission's own bundles, each in the file named for its bundle (the FNV-1 of the file name is the bundle's group id; the names were recovered by hashing candidates against the export's group ids, see the README).`,
  rootComment: `The Buried City (world ${W}; activity 198 and the activities that name the same world). The root starts nothing of its own: it declares the eight phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export; the start slice, the objective order and the slice sequence come from the live capture (Xbox 360, build 51539) of this same world (provenance label capture); every phase row carries an objective in the capture's order, the last one (phase_m03_penthouse_close) ends the mission by our choice; the flow inside a phase is read from row names and is ours or inferred wherever it says so. It is not Bungie's script (see the README beside the scripts). The bundle lists the phases in no order. The mission's dialogue and music sequences, its cinematics and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: plains is slice set 144, downtown 48, atrium 0, penthouse 136). The live capture (Xbox 360, build 51539; label capture) shows the party start in slice 144 (agreeing with the activity table) and move 144, 48, then slice 0 for the atrium and office stretch (the capture reads 0; that this is the atrium is inferred from the region name matching slice set 0 and the encounter bundle ${AT} being in it) and 136. A phase's region here is the slice its own name carries, the first phase the start slice. The capture is of one run: it gives the order and the slices, not timings, and no timing is taken from it.`,
  sliceNote: "# slices: one run of the live capture (Xbox 360, build 51539); test targets, not constants",
  phases: [
    {
      name: "phase_m03_downtown_goto",
      region: "plains",
      short: "go to downtown",
      comment: `the walk out of the start slice; the first phase, so once the party is ready the activity goes live here. One objective whose trigger has no volume row and is bound to the phase's location row (downtown): done when the party enters downtown (slice 48).`,
      objectives: ["pf_objective_downtown_goto"],
      areas: { pf_objective_downtown_goto: "downtown" },
      decls: [["location", "downtown"]],
      body: `${READY}
pf_objective_downtown_goto.announce()
sleep_until(pf_objective_downtown_goto.reached())
pf_objective_downtown_goto.finish()`,
    },
    {
      name: "phase_m03_downtown",
      region: "downtown",
      short: "trigger, interact",
      comment: `downtown. Two objectives in the capture's order: trigger (a volume with its own trigger) and interact. Its console is pf_placement_m03_button in the bundle ${DT}: the objective is done once a player has used it, or after 180 s (ours). The overlook trigger, volume and monitor (pt_downtown_overlook) are not written.`,
      objectives: ["pf_objective_downtown_trigger", "pf_objective_downtown_interact"],
      encs: [DT],
      body: `pf_objective_downtown_trigger.announce()
sleep_until(pf_objective_downtown_trigger.reached())
pf_objective_downtown_trigger.finish()
pf_objective_downtown_interact.announce()
${consoleWait(DT)}
pf_objective_downtown_interact.finish()`,
    },
    {
      name: "phase_m03_atrium_goto",
      region: "atrium",
      short: "go to the atrium",
      comment: `the walk to the atrium. One objective whose trigger has no volume row and is bound to the phase's location row (atrium): active in slice 48 and done when the party enters the atrium. The office squads of the encounter are placed meanwhile (ours).`,
      objectives: ["pf_objective_atrium_goto"],
      areas: { pf_objective_atrium_goto: "atrium" },
      decls: [["location", "atrium"]],
      encs: [AT],
      body: `${AT}.begin_office()
pf_objective_atrium_goto.announce()
sleep_until(pf_objective_atrium_goto.reached())
pf_objective_atrium_goto.finish()`,
    },
    {
      name: "phase_m03_atrium",
      region: "atrium",
      short: "the atrium",
      comment: `the atrium. One objective, trigger (a volume with its own trigger); the atrium's squads of the encounter are placed meanwhile (ours). The penthouse bubble monitor and the phase's location row (penthouse) are not written.`,
      objectives: ["pf_objective_atrium_trigger"],
      encs: [AT],
      body: `pf_objective_atrium_trigger.announce()
${AT}.begin_atrium()
sleep_until(pf_objective_atrium_trigger.reached())
pf_objective_atrium_trigger.finish()`,
    },
    {
      name: "phase_m03_penthouse_goto",
      region: "penthouse",
      short: "go to the penthouse",
      comment: `the walk to the penthouse. One objective whose trigger has no volume row and is bound to the phase's location row (penthouse): done when the party enters slice 136.`,
      objectives: ["pf_objective_penthouse_goto"],
      areas: { pf_objective_penthouse_goto: "penthouse" },
      decls: [["location", "penthouse"]],
      body: `pf_objective_penthouse_goto.announce()
sleep_until(pf_objective_penthouse_goto.reached())
pf_objective_penthouse_goto.finish()`,
    },
    {
      name: "phase_m03_penthouse",
      region: "penthouse",
      short: "the penthouse's rooms",
      comment: `the penthouse. One objective, trigger (a volume with its own trigger); the penthouse's first three rooms are placed meanwhile (ours).`,
      objectives: ["pf_objective_penthouse_trigger"],
      encs: [PH],
      body: `pf_objective_penthouse_trigger.announce()
${PH}.begin_rooms()
sleep_until(pf_objective_penthouse_trigger.reached())
pf_objective_penthouse_trigger.finish()`,
    },
    {
      name: "phase_m03_penthouse_darkness",
      region: "penthouse",
      short: "the last room, the major",
      comment: `the last room. One objective, generic: the room's three waves, then the major once the party is at the phase's major spawn volume (ours). The major's action point is not written.`,
      objectives: ["pf_objective_penthouse_generic"],
      trigs: ["pt_penthouse_major_spawn"],
      encs: [PH],
      body: `pf_objective_penthouse_generic.announce()
${PH}.begin_far_rooms()
sleep_until(pt_penthouse_major_spawn.is_triggered())
${PH}.begin_last_room()
sleep_until(${PH}.rooms_cleared())
sleep(2)
pf_objective_penthouse_generic.finish()`,
    },
    {
      name: "phase_m03_penthouse_close",
      region: "penthouse",
      short: "interact, the end",
      outro: true,
      comment: `the close. One objective, interact (the placement's object with its filter, an interaction: an object with an interactable bound to it). The capture shows the close touch the rows o_penthouse_ai_dummy, o_ghost_bottom_cage, o_ghost_top_cage and the interaction's object: what that does is not written. The mission then ends, by our choice (nothing observed says how the close ends it): the lifetime ends the game after the results (30 follows the #506 scripts' usage, unverified).`,
      objectives: ["pf_objective_penthouse_interact"],
      instances: [[`${W}_interact`, "pf_placement_penthouse_interact"]],
      userImport: [listenerBind(W, W, "phase_m03_penthouse_close", "pf_placement_penthouse_interact", "pf_objective_penthouse_interact")].map((b) => b.line),
      decls: [["object", "o_penthouse_ai_dummy"], ["object", "o_ghost_bottom_cage"], ["object", "o_ghost_top_cage"]],
      body: `o_penthouse_ai_dummy.create()
pf_objective_penthouse_interact.announce()
pf_placement_penthouse_interact.arm()
sleep_until(pf_placement_penthouse_interact.used())
pf_placement_penthouse_interact.disarm()
# the node lights, the dummy and the Ghost's cages follow the use (the values, the order and the waits are the reference notes' of the 2014 build, v41375, not the 56578 build's)
sleep(0.8)
pf_placement_penthouse_interact._object.set_device_position(0.89)
sleep(0.9)
o_penthouse_ai_dummy.set_device_position(1)
o_ghost_bottom_cage.create()
o_ghost_bottom_cage.set_device_position(0)
sleep(6)
o_ghost_top_cage.create()
o_ghost_top_cage.set_device_position(0)
sleep(3.8)
o_ghost_bottom_cage.set_device_position(1)
o_ghost_top_cage.set_device_position(1)
pf_placement_penthouse_interact._object.set_device_position(1)
sleep(1)
o_ghost_bottom_cage.delete_object()
o_ghost_top_cage.delete_object()
sleep(3.4)
pf_objective_penthouse_interact.finish()
set_activity_complete()`,
    },
  ],
  encounters: [
    consoleEncounter(W, DT, 0x4b13d95c, "pf_placement_m03_button", `Downtown: the bundle 0x4b13d95c (slice set 48). Written: the console's placement only, an object with its filter. The script offers it and waits for its use, 180 s at most (ours), so an unreported use never stops the mission. That the console is this objective's is read from the identifier its object shares with the objective's own object (rows).`),
    {
      bundle: AT,
      header: `The office and atrium: the encounter of phase_m03_atrium_goto and phase_m03_atrium, in the bundle ${AT} (slice set 0). Six office Cabal squads, the atrium's lower Cabal and Vex squads (with the Vex clouds and a minotaur) and its upper Cabal squads (with a centurion). Authored from the row names; the order, and which squads come at which volume, are ours (the rows say neither). Not written: the dummy doors (objects), the squad groups (the rows list no children), the third office volume (pt_office_third), the atrium's landing, balcony and up volumes and the encounter's AI objectives.`,
      body(e) {
        e.bools.push("office_done = false", "atrium_done = false");
        e.trig("pt_office_entry", "pt_office_third", "pt_office_exit", "pt_atrium_entry", "pt_atrium_mid", "pt_atrium_up");
        e.decl("objective", "obj_atrium_m03_office");
        e.decl("objective", "obj_atrium_m03_atrium");
        const OFFICE = [1, 2, 3, 4, 5, 6].map((n) => `sq_office_cabal_support${n}`);
        const DN = ["sq_atrium_dn_cabal_support1", "sq_atrium_dn_cabal_support2", "sq_atrium_dn_cabal_support3", "sq_atrium_dn_cabal_support4", "sq_atrium_dn_vex_cloud1", "sq_atrium_dn_vex_cloud2", "sq_atrium_dn_vex_anchor1", "sq_atrium_dn_vex_support1", "sq_atrium_dn_vex_support2"];
        const UP = ["sq_atrium_up_cabal_anchor1", "sq_atrium_up_cabal_support1", "sq_atrium_up_cabal_support2", "sq_atrium_up_cabal_support3"];
        e.sq(...OFFICE, ...DN, ...UP);
        e.member("sq_atrium_dn_vex_cloud1__vex_cloud");
        e.member("sq_atrium_dn_vex_cloud2__vex_cloud");
        e.member("sq_atrium_up_cabal_anchor1__centurion");
        const doors = ["o_dummy_door_low", "o_dummy_up_ele_door_ne", "o_dummy_up_ele_door_nw", "o_dummy_up_ele_door_se", "o_dummy_up_ele_door_sw", "o_dummy_dn_ele_door_sw", "o_dummy_dn_ele_door_ne", "o_dummy_dn_ele_door_nw", "o_dummy_dn_ele_door_se", "o_dummy_door_atrium_to_dt_portal"];
        e.obj(...doors);
        const open = new Set(["o_dummy_door_low", "o_dummy_up_ele_door_se", "o_dummy_dn_ele_door_sw", "o_dummy_dn_ele_door_ne", "o_dummy_dn_ele_door_nw", "o_dummy_dn_ele_door_se"]);
        const O = (n) => `sq_office_cabal_support${n}`;
        const D = (n) => `sq_atrium_dn_${n}`;
        const U = (n) => `sq_atrium_up_${n}`;
        const c1 = D("vex_cloud1__vex_cloud"), c2 = D("vex_cloud2__vex_cloud");
        return `${PRELUDE}

# The office and the atrium as lanes of beats (see beats.mjs): the squads, tasks, triggers and gaps are the values of the reference notes of the 2014 build (v41375, not
# 56578: that build's folder holds only its header; the task hashes are rows of this build's objectives). The doors of the lift shafts and the portal start
# open or shut by the table below, the first two office squads are out at once, the others at their triggers.
def begin_office():
    for sq in ${e.list(OFFICE)}:
        sq.set_objective(obj_atrium_m03_office)
    ${beats(e, [
      ...doors.flatMap((d) => [["prop", d, "create"], ["prop", d, open.has(d) ? 1 : 0]]),
      ["place", [O(1), "0x2A038087"], [O(2), "0xA176E21B"]],
      ["wake", "lane_office_late"], ["wake", "lane_office_far"], ["wake", "lane_office_lead"], ["wake", "lane_office_trail"],
    ])}

${lane(e, "lane_office_late", [["trig", "pt_office_entry"], 1, ["place", [O(3), "0x2A038084"]], ["thin", O(3), 2, 1], ["tasks", [O(3), "0xF26797C2"]], ["down", O(3)], ["tasks", [O(3), "0x7A8A82D7"]]])}

${lane(e, "lane_office_far", [["trig", "pt_office_third"], 1, ["place", [O(5), "0x2A038085"]], ["thin", O(5), 2, 1], ["tasks", [O(5), "0xD4835EF0"]]])}

${lane(e, "lane_office_lead", [["thin", O(1), 2, 1], ["tasks", [O(1), "0x428AA904"]]])}

${lane(e, "lane_office_trail", [["thin", O(2), 2, 1], ["tasks", [O(1), "0xE11B49CF"], [O(2), "0xE11B49CF"]]])}

def begin_atrium():
    for sq in ${e.list([...DN, ...UP])}:
        sq.set_objective(obj_atrium_m03_atrium)
    ${beats(e, [["wake", "lane_atrium_down"], ["wake", "lane_atrium_up"]])}

${lane(e, "lane_atrium_down", [
  ["trig", "pt_office_exit"], 1.5, ["place", [D("cabal_support1"), "0x791843AC"]],
  ["trig", "pt_atrium_entry"], 1, ["tasks", [D("cabal_support1"), "0x12989F93"]],
  ["place", [D("cabal_support3"), "0xAC9556B9"], [D("cabal_support4"), "0xDA3FE181"]],
  ["wake", "lane_atrium_cabal"], ["wake", "lane_cloud_a"], 2, ["wake", "lane_cloud_b"],
])}

${lane(e, "lane_cloud_a", [
  ["place", D("vex_cloud1")], 0.8,
  ["dropin", c1, [D("vex_anchor1"), "0x754B10E3"], [D("vex_support2"), "0xC633272D"]], ["landed", c1],
  ["wake", "lane_atrium_vex"], 7, ["remove", D("vex_cloud1")],
])}

${lane(e, "lane_cloud_b", [
  ["place", D("vex_cloud2")], 0.8,
  ["dropin", c2, [D("vex_support1"), "0xDCB4F965"]], ["landed", c2], 6.3, ["remove", D("vex_cloud2")],
])}

${lane(e, "lane_atrium_cabal", [
  ["thin", D("cabal_support3"), 2, 1], ["tasks", [D("cabal_support3"), "0xFF6FAE77"]],
  ["down", D("cabal_support3")], ["tasks", [D("cabal_support3"), "0x077DFD1A"], [D("cabal_support4"), "0x077DFD1A"]],
])}

${lane(e, "lane_atrium_vex", [
  ["thin", D("vex_support1"), 3, 2], ["tasks", [D("vex_support1"), "0xE8D502DB"]],
  ["down", D("vex_support1")],
  ["tasks", [D("vex_anchor1"), "0xDC032616"], [D("vex_support1"), "0x1D2E4C56"], [D("vex_support2"), "0x1D2E4C56"]],
])}

${lane(e, "lane_atrium_up", [
  ["trig", "pt_atrium_mid"], 0.7,
  ["place", [U("cabal_support1"), "0x29AEF815"], [U("cabal_support2"), "0x29AEF816"], [U("cabal_support3"), "0x29AEF816"]],
  ["trig", "pt_atrium_up"], 1, ["tasks", [U("cabal_anchor1"), "0x96EC5FC0"]],
  ["member", U("cabal_anchor1__centurion")], ["flag", "placed_" + U("cabal_anchor1")],
  ["down", U("cabal_anchor1")], ["tasks", [U("cabal_anchor1"), "0x1AB5EF41"]],
])}`;
      },
    },
    {
      bundle: PH,
      header: `The penthouse: the encounter of phase_m03_penthouse and phase_m03_penthouse_darkness, in the bundle ${PH} (slice set 136). Room 0 to 3: the first room's support, the second room's anchor and six supports, two supports of the third, and the last room's three waves with a major centurion. Authored from the row names; the order, and which squads come at which volume, are ours (the rows say neither). Not written: the courtyard door (object), the squad groups (the rows list no children), the second room's exit volume (pt_room2_exit) and the encounter's AI objectives.`,
      body(e) {
        e.bools.push("rooms_done = false");
        e.trig("pt_room0_entry", "pt_room1_entry", "pt_room2and3", "pt_room3_whole");
        e.obj("o_courtyard_door_dummy");
        const R = ["sq_room0_support1", "sq_room1_anchor1", "sq_room1_support1", "sq_room1_support2", "sq_room1_support3", "sq_room1_support4", "sq_room1_support5", "sq_room1_support6"];
        const R2 = ["sq_room2_support1", "sq_room2_support2"];
        const R3 = ["sq_room3_wave1_support1", "sq_room3_wave1_support2", "sq_room3_wave1_support3", "sq_room3_wave2_support1", "sq_room3_wave2_support2", "sq_room3_wave2_support3", "sq_room3_wave3_major1", "sq_room3_wave3_support1", "sq_room3_wave3_support2", "sq_room3_wave3_support3"];
        e.decl("objective", "obj_penthouse_m03_room0and1");
        e.decl("objective", "obj_penthouse_m03_room2");
        e.decl("objective", "obj_penthouse_m03_room3");
        e.sq(...R, ...R2, ...R3);
        e.member("sq_room3_wave3_major1__major_centurion");
        const A = (n) => `sq_room${n}`;
        const W = (w, n) => `sq_room3_wave${w}_support${n}`;
        const major = "sq_room3_wave3_major1";
        return `${PRELUDE}

# The penthouse as lanes of beats (see beats.mjs), with the values, tasks and gaps of the reference notes of the 2014 build (v41375, not 56578: that build's folder holds
# only its header; the task hashes are rows of this build's objectives). The courtyard door stands shut until the second wave of the last room is down.
def begin_rooms():
    for sq in ${e.list(R)}:
        sq.set_objective(obj_penthouse_m03_room0and1)
    ${beats(e, [["prop", "o_courtyard_door_dummy", "create"], ["prop", "o_courtyard_door_dummy", 0], ["wake", "lane_room_a"], ["wake", "lane_room_b"]])}

${lane(e, "lane_room_a", [["trig", "pt_room0_entry"], 1, ["place", ["sq_room0_support1", "0x45AE8441"]]])}

${lane(e, "lane_room_b", [
  ["trig", "pt_room1_entry"], 0.6,
  ["place", ["sq_room1_anchor1", "0x305097EC"], ["sq_room1_support1", "0x83C22064"], ["sq_room1_support2", "0xEE1FD406"]],
  ["wake", "lane_room_b_front"], ["thin", "sq_room1_support1", 2, 1], ["tasks", ["sq_room1_support1", "0xC2985A44"]], 0.5,
  ["place", ["sq_room1_support3", "0x4C3EF83B"], ["sq_room1_support4", "0xB1A1D25B"]],
  ["thin", "sq_room1_support4", 2, 1], ["tasks", ["sq_room1_support4", "0x7B42698F"]],
  ["down", "sq_room1_support4"], ["tasks", ["sq_room1_support3", "0x7B42698C"], ["sq_room1_support4", "0x7B42698C"]], 0.7,
  ["tasks", ["sq_room1_anchor1", "0x3DC34355"]],
])}

${lane(e, "lane_room_b_front", [["thin", "sq_room1_support2", 2, 1], ["tasks", ["sq_room1_support1", "0xC2985A47"], ["sq_room1_support2", "0xC2985A47"]]])}

def begin_far_rooms():
    for sq in ${e.list([...R2, ...R3])}:
        sq.set_objective(obj_penthouse_m03_room2)
    for sq in ${e.list(R3)}:
        sq.set_objective(obj_penthouse_m03_room3)
    ${beats(e, [["wake", "lane_far"]])}

${lane(e, "lane_far", [["trig", "pt_room2and3"], 1, ["place", ["sq_room2_support1", "0x9579890B"], ["sq_room2_support2", "0x20385E0B"], [W(1, 2), "0x37CF0215"]]])}

def begin_last_room():
    ${beats(e, [["wake", "lane_last"]])}

${lane(e, "lane_last", [
  ["tasks", ["sq_room2_support1", "0x15E47969"]], ["place", [W(1, 1), "0xAF6E43E0"]], ["wake", "lane_room2_gone"],
  1, ["down", W(1, 1)], ["downOpt", W(1, 2)], 1.3,
  ["place", [W(2, 1), "0xF68C734C"], [W(2, 2), "0x3115532E"], [W(2, 3), "0x2F9462C3"]], ["wake", "lane_second"],
  0.9, ["down", W(2, 1), W(2, 2), W(2, 3)], 0.8,
  ["prop", "o_courtyard_door_dummy", 1], ["tasks", [major, "0xA95E207B"]], ["member", major + "__major_centurion"], ["flag", "placed_" + major],
  ["place", [W(3, 1), "0x45479DEC"], [W(3, 2), "0x47E3547A"], [W(3, 3), "0x47E3547A"]], ["wake", "lane_third"],
  6.4, ["down", major], 0.7,
  ["down", W(3, 1), W(3, 2), W(3, 3)], ["downOpt", "sq_room2_support1", "sq_room2_support2"], ["flag", "rooms_done"],
])}

${lane(e, "lane_room2_gone", [["down", "sq_room2_support1"], ["tasks", ["sq_room2_support1", "0x4E337FDC"], ["sq_room2_support2", "0x4E337FDC"]]])}

${lane(e, "lane_second", [
  ["thin", W(2, 1), 2, 1], ["tasks", [W(2, 1), "0x5D9BEDA8"]], ["down", W(2, 1)],
  ["tasks", [W(2, 1), "0xCFDE351F"], [W(2, 2), "0xCFDE351F"]],
])}

${lane(e, "lane_third", [["thin", W(3, 2), 2, 1], ["tasks", [W(3, 1), "0x94FE5D5B"]]])}

def rooms_cleared():
    return rooms_done`;
      },
    },
  ],
};

if (process.argv[1]?.endsWith("buried.mjs")) console.log(JSON.stringify(build(spec)));
