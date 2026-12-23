// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY, build } from "../strike-gen/build.mjs";
import { INTERACT_CLASS, listenerBind, consoleEncounter, consoleWait } from "./common.mjs";
import { PRELUDE, beats, lane } from "./beats.mjs";
import { squadSetClass } from "./batch9_common.mjs";

export const W = "act_mars_m06_subway";
const LOB = "enc_lobby_m06";
const SUB = "enc_subway_m06";
const GA = "enc_gatehouse_amb1";

// The squads of the lobby bundle, in the order one run of the live capture shows them activate on the entry to slice 96.
const SOUTH_FIRST = ["sq_s_cloud1", "sq_s_cloud2_support2"];
const SOUTH_STEPS = [["sq_s_cloud1_support1"], ["sq_s_cloud2"], ["sq_s_cloud2_support1"]];
const SOUTH_BACK = ["sq_s_back_support1", "sq_s_back_support2"];
const NORTH_STEPS = [["sq_n_plat_support1"], ["sq_n_mezz_support1"]];
const NORTH_PIT = [["sq_n_pit_turret"], ["sq_n_cloud1", "sq_n_cloud1_support1", "sq_n_cloud1_support2", "sq_n_cloud1_support3"], ["sq_n_cloud2", "sq_n_cloud2_support3", "sq_n_cloud2_support4"]];
// The subway's squads, in that order (slice 176).
const PLAT_WIDE = ["sq_plat_wide_support1", "sq_plat_wide_support2", "sq_plat_wide_support3", "sq_plat_wide_support4", "sq_plat_wide_cloud"];
const PLAT_THIN = ["sq_plat_thin_support1", "sq_plat_thin_support2"];
const GATE1 = ["sq_warpgate1_support1", "sq_warpgate1_support3", "sq_warpgate1_support4"];
const GATE2 = [["sq_warpgate2_support1", "sq_warpgate2_support4"], ["sq_warpgate2_support2", "sq_warpgate2_support3"]];
const GATES345 = [
  ["sq_warpgate3_support1", "sq_warpgate4_major_anchor1", "sq_warpgate4_support1", "sq_warpgate5_support1"],
  ["sq_warpgate3_support2", "sq_warpgate5_support2"],
  ["sq_warpgate4_support2"],
];
const BG = "bundle_61f2c2cd"; // the battleground bundle that holds the console (no name found for it)
const INFINITE = "sq_warpgate5_support_infinite";
// The five warp gates keep their squad in rows pf_warp_gateN._squad. Our name for the class.
const GATE = squadSetClass(
  W,
  "warp_gate",
  ["_squad"],
  "A Vex warp gate as the bundle keeps it (row <name>._squad; its gate member is not written). The script places the gate's squad as the subway starts and waits for it to fall.",
  "def place_gate():\n    _squad.place()\n\ndef destroyed():\n    return _squad.was_reported_alive() and _squad.alive_count() == 0"
);

export const spec = {
  world: W,
  phaseBundle: W,
  start: ["plains", "phase_m06_battleground_goto"],
  pad: 32,
  extraClasses: [[`${W}_interact`, INTERACT_CLASS(W, "Used by the battleground console and the subway's closing interaction.", { listener: true })], GATE],
  encountersComment: `The encounters are the mission's own bundles, each in the file named for its bundle (the FNV-1 of the file name is the bundle's group id; the names were recovered by hashing candidates against the export's group ids, see the README). Which phase and objective a squad belongs to is ours; that one run of the live capture serves it, and in which order, is capture (see the README).`,
  rootComment: `A Rising Tide (world ${W}; activity 202 and the activities that name the same world). The root starts nothing of its own: it declares the eight phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export; the start slice, the objective order and the slice sequence come from one run of the live capture (Xbox 360, build 51539) of this same world (provenance label capture); the two lobby objectives overlap in that run and are run one after the other here; the flow inside a phase is read from row names and is ours or inferred wherever it says so. It is not Bungie's script (see the README beside the scripts). The bundle lists the phases in no order. The mission's dialogue and music sequences and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: plains is slice set 144, battleground 8, lobby 96 and subway 176; slices 16 (bg_ruin) and 192 (transit) are passed through and are no phase's region). One run of the live capture (Xbox 360, build 51539; label capture) shows the party start in slice 144 and move 144, 8, 16, 192, 96, 176. A phase's region here is the slice its first objective is served in in that run. The capture is of one run: it gives the order and the slices, not timings, and no timing is taken from it.`,
  sliceNote: "# slices: one run of the live capture (Xbox 360, build 51539); test targets, not constants",
  phases: [
    {
      name: "phase_m06_battleground_goto",
      region: "plains",
      short: "goto the battleground (the start)",
      comment: `the start, so once the party is ready the activity goes live here. One objective, goto the battleground, whose trigger has no volume row and is bound to the phase's location row (battleground): one run of the live capture shows it served in slice 144 and then 8.`,
      objectives: ["pf_objective_battleground_goto"],
      areas: { pf_objective_battleground_goto: "battleground" },
      decls: [["location", "battleground"]],
      body: `${READY}
pf_objective_battleground_goto.announce()
sleep_until(pf_objective_battleground_goto.reached())
pf_objective_battleground_goto.finish()`,
    },
    {
      name: "phase_m06_battleground",
      region: "battleground",
      short: "the battleground interaction",
      comment: `the battleground. One objective, an interaction (no trigger, and no placement row of its own in the phase): one run of the live capture shows it served in slice 8. Its console is pf_placement_m06_interact in the bundle ${BG}: the objective is done once a player has used it, or after 180 s (ours).`,
      objectives: ["pf_objective_battleground_interact"],
      encs: [BG],
      body: `pf_objective_battleground_interact.announce()
${consoleWait(BG)}
pf_objective_battleground_interact.finish()
sleep(8)  # the 56578 reference notes' wait after the interaction`,
    },
    {
      name: "phase_m06_lobby_goto",
      region: "battleground",
      short: "goto the lobby",
      comment: `the way to the lobby. One objective, goto (the trigger has no volume row and is bound to the phase's location row, lobby): one run of the live capture shows it served in slice 8 and then 96. The gatehouse ambush bundle's lights trigger (pt_lights, ${GA}) never changed a squad in that run and which phase it belongs to is not observed: it is declared here and not waited on (ours).`,
      objectives: ["pf_objective_lobby_goto"],
      areas: { pf_objective_lobby_goto: "lobby" },
      decls: [["location", "lobby"]],
      encs: [GA],
      body: `pf_objective_lobby_goto.announce()
sleep_until(pf_objective_lobby_goto.reached())
pf_objective_lobby_goto.finish()`,
    },
    {
      name: "phase_m06_lobby_s",
      region: "lobby",
      short: "the south trigger",
      comment: `the lobby's south side. One objective (a volume with its own trigger). In one run of the live capture this objective and the north one (the next phase) are active at once in slice 96; here they run one after the other, south first (ours). The south squads of ${LOB} (served on the entry to 96, in the order that run shows) are placed as it starts, behind the south triggers (read from the names, ours).`,
      objectives: ["pf_objective_lobby_s_trigger"],
      encs: [LOB],
      body: `pf_objective_lobby_s_trigger.announce()
${LOB}.begin_south()
sleep_until(pf_objective_lobby_s_trigger.reached())
pf_objective_lobby_s_trigger.finish()`,
    },
    {
      name: "phase_m06_lobby_n",
      region: "lobby",
      short: "the north trigger",
      comment: `the lobby's north side. One objective (a volume with its own trigger), active together with the south one in one run of the live capture and run after it here (ours). The north squads of ${LOB} (the platform, the mezzanine, the pit turret and the two clouds with their supports, in the order that run shows) are placed as it starts, behind the north triggers (read from the names, ours).`,
      objectives: ["pf_objective_lobby_n_trigger"],
      encs: [LOB],
      body: `pf_objective_lobby_n_trigger.announce()
${LOB}.begin_north()
sleep_until(pf_objective_lobby_n_trigger.reached())
pf_objective_lobby_n_trigger.finish()`,
    },
    {
      name: "phase_m06_subway_goto",
      region: "lobby",
      short: "goto the subway",
      comment: `the way to the subway. One objective, goto (a volume with its own trigger): one run of the live capture shows it served in slices 96 and then 176. The phase's bubble monitor (pm_subway_bubble) is declared and not waited on.`,
      objectives: ["pf_objective_subway_goto"],
      monitors: ["pm_subway_bubble"],
      body: `pf_objective_subway_goto.announce()
sleep_until(pf_objective_subway_goto.reached())
pf_objective_subway_goto.finish()`,
    },
    {
      name: "phase_m06_subway",
      region: "subway",
      short: "the warp gates, the clear",
      comment: `the subway, slice 176. Two objectives in the order one run of the live capture shows them: kill the warp gates and a generic clear (neither has a trigger of its own). The platform and warp gate squads of ${SUB} (served in that run on the entry to 176, in that order) are placed as the first starts, behind the bundle's triggers (read from the names, ours); the objective is done once they are dead (ours: the gates' own squads, pf_warp_gate1 to 5, never changed in that run and are not written). The last squad that run shows (sq_warpgate5_support_infinite) is placed as the clear starts and the clear is done once it is dead (ours).`,
      objectives: ["pf_objective_kill_warp_gates", "pf_objective_generic_clear"],
      encs: [SUB],
      body: `pf_objective_kill_warp_gates.announce()
${SUB}.begin_gates()
sleep_until(${SUB}.gates_cleared())
pf_objective_kill_warp_gates.finish()
pf_objective_generic_clear.announce()
${SUB}.begin_clear()
sleep_until(${SUB}.clear_cleared())
pf_objective_generic_clear.finish()`,
    },
    {
      name: "phase_m06_subway_close",
      region: "subway",
      short: "the subway interaction (the end)",
      outro: true,
      comment: `the end of the mission. One objective, an interaction (no trigger): its placement (pf_placement_subway_interact, an object with its filter in this phase) is placed as it starts and the objective is done once a player has used it (ours); one run of the live capture shows it served in slice 176, after which the activity completes.. The lifetime then ends the game after the results (30 follows the #506 scripts' usage, unverified).`,
      objectives: ["pf_objective_subway_interact"],
      instances: [[`${W}_interact`, "pf_placement_subway_interact"]],
      userImport: [listenerBind(W, W, "phase_m06_subway_close", "pf_placement_subway_interact", "pf_objective_subway_interact")].map((b) => b.line),
      decls: [["object", "m06_subway_ghost_pulse"]],
      body: `sleep(5)  # the 56578 reference notes' wait before the Ghost's pulse
m06_subway_ghost_pulse.create()
pf_objective_subway_interact.announce()
pf_placement_subway_interact.arm()
sleep_until(pf_placement_subway_interact.used())
pf_placement_subway_interact.disarm()
# the scan: the conflux opens a little, then settles (the reference's values and wait)
pf_placement_subway_interact._object.set_device_position(0.1)
sleep(3)
pf_placement_subway_interact._object.set_device_position(1)
pf_objective_subway_interact.finish()
set_activity_complete()`,
    },
  ],
  encounters: [
    consoleEncounter(W, BG, 0x61f2c2cd, "pf_placement_m06_interact", `The battleground: the bundle 0x61f2c2cd (slice set 8). Written: the console's placement only, an object with its filter. The script offers it and waits for its use, 180 s at most (ours), so an unreported use never stops the mission. That the console is this objective's is read from the identifier its object shares with the objective's own object (rows).`),
    {
      bundle: LOB,
      header: `The lobby: the bundle ${LOB} (slice set 96). Written: the south and north squads one run of the live capture shows activate on the entry to 96, in that order, and the seven triggers (pt_s_cloud_spawn, pt_s_mid_spawn, pt_s_back_spawn, pt_n_plat_spawn, pt_n_plat_entered, pt_n_pit_approach, pt_n_pit_mid, each behind a volume; the cloud, back, platform and pit-approach triggers start groups, read from the names, ours; the rest are declared and not waited on). Not written: the squads that never changed in that run (sq_s_cloud3 and its support), the clouds' members, the squad groups, the firing areas and the lobby objectives' encounter rows.`,
      body(e) {
        e.trig("pt_s_cloud_spawn", "pt_s_mid_spawn", "pt_s_back_spawn", "pt_n_plat_spawn", "pt_n_plat_entered", "pt_n_pit_approach", "pt_n_pit_mid");
        const S = ["sq_s_cloud1_support1", "sq_s_cloud1_support2", "sq_s_cloud2_support1", "sq_s_cloud2_support2", "sq_s_cloud3_support1", "sq_s_back_support1", "sq_s_back_support2", "sq_s_back_support3"];
        const N = ["sq_n_plat_support1", "sq_n_mezz_support1", "sq_n_cloud1_support1", "sq_n_cloud1_support2", "sq_n_cloud1_support3", "sq_n_cloud2_support1", "sq_n_cloud2_support2", "sq_n_cloud2_support3", "sq_n_cloud2_support4", "sq_n_pit_turret_support1"];
        e.decl("objective", "obj_lobby_m06_s");
        e.decl("objective", "obj_lobby_m06_n");
        e.sq(...S, ...N, "sq_s_cloud1", "sq_s_cloud2", "sq_n_pit_turret", "sq_n_cloud1", "sq_n_cloud2");
        ["sq_s_cloud1__vex_cloud", "sq_s_cloud2__vex_cloud", "sq_n_cloud1__vex_cloud", "sq_n_cloud2__vex_cloud"].forEach((m) => e.member(m));
        const C = (n) => `sq_${n}`;
        const cl = (n) => `sq_${n}__vex_cloud`;
        const sp = (tag, tasks) => tasks.map(([n, t]) => [`sq_${tag}_support${n}`, t]);
        return `${PRELUDE}

# The lobby as lanes of beats (see beats.mjs): tasks, triggers and gaps are the 56578 reference notes' values. A cloud is placed, a second later lowers its
# squads (the drop is a squad's placement) and leaves;
def begin_south():
    for sq in ${e.list(S)}:
        sq.set_objective(obj_lobby_m06_s)
    ${beats(e, [["wake", "lane_s_one"], ["wake", "lane_s_two"], ["wake", "lane_s_press"], ["wake", "lane_s_rear"]])}

${lane(e, "lane_s_one", [
  ["trig", "pt_s_cloud_spawn"], 1, ["place", ["sq_s_cloud2_support2", "0x7860D8AB"], "sq_s_cloud1"], 1,
  ["dropin", cl("s_cloud1"), ["sq_s_cloud1_support1", "0x2257CE64"]], ["remove", "sq_s_cloud1"],
])}

${lane(e, "lane_s_two", [
  ["trig", "pt_s_cloud_spawn"], 3, ["place", "sq_s_cloud2"], 1,
  ["dropin", cl("s_cloud2"), ["sq_s_cloud2_support1", "0xBCF82E06"]], ["remove", "sq_s_cloud2"],
])}

${lane(e, "lane_s_press", [
  ["thin", "sq_s_cloud1_support1", 2, 1], ["tasks", ["sq_s_cloud1_support1", "0xE312E136"]], 1,
  ["tasks", ["sq_s_cloud1_support1", "0xFD1E9768"], ["sq_s_cloud2_support1", "0xFD1E9768"]],
  ["thin", "sq_s_cloud2_support2", 2, 1], ["tasks", ["sq_s_cloud2_support2", "0x9D29E053"]],
  ["trig", "pt_s_mid_spawn"], ["tasks", ["sq_s_cloud2_support2", "0xB357694F"]],
])}

${lane(e, "lane_s_rear", [
  ["trig", "pt_s_back_spawn"], 1, ["place", ["sq_s_back_support1", "0xD1A64DC8"], ["sq_s_back_support2", "0xD1A64DC8"]],
  ["trig", "pt_n_plat_spawn"], ["tasks", ["sq_s_back_support1", "0x2B95E7DD"], ["sq_s_back_support2", "0x2B95E7DD"]],
])}

def begin_north():
    for sq in ${e.list(N)}:
        sq.set_objective(obj_lobby_m06_n)
    ${beats(e, [["wake", "lane_n_plat"], ["wake", "lane_n_one"], ["wake", "lane_n_two"], ["wake", "lane_n_press"]])}

${lane(e, "lane_n_plat", [
  ["trig", "pt_n_plat_spawn"], 2, ["place", ["sq_n_plat_support1", "0xED68DC31"], ["sq_n_mezz_support1", "0xED68DC31"], "sq_n_pit_turret"],
  ["down", "sq_s_back_support1", "sq_s_back_support2"],
  ["tasks", ["sq_n_plat_support1", "0x2305F0E6"], ["sq_n_mezz_support1", "0x2305F0E6"]],
])}

${lane(e, "lane_n_one", [
  ["trig", "pt_n_pit_approach"], 1, ["place", "sq_n_cloud1"], 1,
  ["dropin", cl("n_cloud1"), ["sq_n_cloud1_support1", "0x473E6AE2"], ["sq_n_cloud1_support2", "0xFCE82AE8"], ["sq_n_cloud1_support3", "0x8680E5C4"]],
  ["remove", "sq_n_cloud1"],
])}

${lane(e, "lane_n_two", [
  ["trig", "pt_n_pit_approach"], 6, ["place", "sq_n_cloud2"], 1,
  ["dropin", cl("n_cloud2"), ["sq_n_cloud2_support3", "0x63D77DA2"], ["sq_n_cloud2_support4", "0x63D77DA2"]],
  ["remove", "sq_n_cloud2"],
])}

${lane(e, "lane_n_press", [
  ["down", "sq_n_cloud2"], 2, ["tasks", ["sq_n_cloud1_support1", "0x29B58723"]],
  ["thin", "sq_n_cloud1_support1", 2, 1],
  ["tasks", ["sq_n_cloud1_support1", "0x04E91DB2"], ["sq_n_cloud1_support2", "0x04E91DB2"], ["sq_n_cloud1_support3", "0x04E91DB2"]], 10,
  ["tasks", ["sq_n_cloud2_support3", "0x6D75A9E7"], ["sq_n_cloud2_support4", "0x6D75A9E7"]],
])}`;
      },
    },
    {
      bundle: SUB,
      header: `The subway: the bundle ${SUB} (slice set 176). Written: the squads one run of the live capture shows activate on the entry to 176, in that order (the wide platform's supports and cloud, the thin platform's supports, the first gate's supports, the second gate's supports, the squads of gates 3 to 5, the second wave of 3 and 5, the second support of 4, and the infinite support of 5), and the triggers (pt_entry, pt_tracks_slope_enter, pt_plat_thin_despawn, pt_warpgate1, pt_warpgate2, pt_warpgate3and4and5resident, pt_warpgate3and4and5, each behind a volume; the entry, slope, gate 1, gate 2 and gates 3 to 5 triggers start groups, read from the names, ours; the others are declared and not waited on). Not written: the warp gate prefabs (pf_warp_gate1 to 5 with their squads), the warp gate hop-on (ho_warpgate_invincible) and filter, the objectives' rows and the squad groups.`,
      extraDecls: [1, 2, 3, 4, 5].map((n) => `${W}_warp_gate pf_warp_gate${n}`),
      body(e) {
        e.decl("object_filter", "of_warpgate");
        e.decl("hop_on", "ho_warpgate_invincible");
        e.trig("pt_entry", "pt_tracks_slope_enter", "pt_plat_thin_despawn", "pt_warpgate1", "pt_warpgate2", "pt_warpgate3and4and5resident", "pt_warpgate3and4and5");
        const placed = [...PLAT_WIDE, ...PLAT_THIN, ...GATE1, ...GATE2.flat(), ...GATES345.flat()];
        const groups = [
          ["obj_subway_m06_plat_wide", ["sq_plat_wide_support1", "sq_plat_wide_support2", "sq_plat_wide_support3", "sq_plat_wide_support4"]],
          ["obj_subway_m06_plat_thin", ["sq_plat_thin_support1", "sq_plat_thin_support2", "sq_warpgate1_support1", "sq_warpgate1_support3", "sq_warpgate1_support4"]],
          ["obj_subway_m06_tracks_bend", ["sq_warpgate2_support1", "sq_warpgate2_support2", "sq_warpgate2_support3", "sq_warpgate2_support4"]],
          ["obj_subway_m06_maint", ["sq_warpgate3_support1", "sq_warpgate3_support2", "sq_warpgate4_major_anchor1", "sq_warpgate4_support1", "sq_warpgate4_support2", "sq_warpgate5_support1", "sq_warpgate5_support2", INFINITE]],
        ];
        groups.forEach(([o]) => e.decl("objective", o));
        e.sq(...placed);
        e.member("sq_plat_wide_cloud__vex_cloud");
        const pointAt = groups.map(([o, sqs]) => `    for sq in ${e.list(sqs)}:\n        sq.set_objective(${o})`).join("\n");
        const T = (n, t) => [`sq_${n}`, t];
        return `${PRELUDE}

def begin_gates():
${pointAt}
    # the gates stand from the start and cannot be hurt until the first gate's trigger (the 56578 reference notes' order: the filter, then the five gates)
    of_warpgate.add_combatant_type("vex_warpgate")
    ho_warpgate_invincible.set_filter(of_warpgate)
${[1, 2, 3, 4, 5].map((n) => `    pf_warp_gate${n}.place_gate()`).join("\n")}
    ${beats(e, ["lane_plat", "lane_g1", "lane_g2", "lane_resident", "lane_late", "lane_done"].map((n) => ["wake", n]))}

# The platforms and the gates as lanes of beats (see beats.mjs; the 56578 reference notes' tasks, triggers and gaps; the gates' own drops and the cloud's
# flight are not written).
${lane(e, "lane_plat", [
  ["place", T("plat_wide_support1", "0x36C31FD1"), T("plat_wide_support2", "0x20A42AC5"), T("plat_wide_support3", "0xC32A1969"), T("plat_thin_support1", "0xDE52224B"), T("plat_thin_support2", "0x5B2A550F")],
  ["place", "sq_plat_wide_cloud"], 1, ["dropin", "sq_plat_wide_cloud__vex_cloud", T("plat_wide_support4", "0x6AC57B9F")], ["remove", "sq_plat_wide_cloud"], 2,
  ["tasks", T("plat_wide_support1", "0x3A8CE58F")], ["down", "sq_plat_wide_support4"], ["tasks", T("plat_wide_support1", "0xAC2C587F")],
  ["thin", "sq_plat_wide_support3", 2, 1], ["tasks", T("plat_wide_support3", "0x3A8CE58F")],
  ["thin", "sq_plat_thin_support2", 2, 1], ["tasks", T("plat_wide_support2", "0x185D9E52"), T("plat_wide_support3", "0x185D9E52")],
])}

${lane(e, "lane_g1", [
  ["trig", "pt_warpgate1"], 1,
  ["raw", [1, 2, 3, 4, 5].map((n) => `of_warpgate.remove(pf_warp_gate${n}._squad)`).join("\n")],
  ["place", T("warpgate1_support1", "0xAC171CF7"), T("warpgate1_support3", "0xAC171CF7"), "sq_warpgate1_support4"],
  ["thin", "sq_warpgate1_support1", 3, 1], ["tasks", T("warpgate1_support1", "0x80C9B1F0"), T("warpgate1_support3", "0x80C9B1F0")],
])}

${lane(e, "lane_g2", [
  ["trig", "pt_warpgate2"], 1, ["place", T("warpgate2_support1", "0x64B8747A"), T("warpgate2_support2", "0x64B8747A"), T("warpgate2_support4", "0xF23A76E1"), "sq_warpgate2_support3"],
  ["thin", "sq_warpgate2_support4", 3, 1],
  ["tasks", T("warpgate2_support1", "0x7FC280D9"), T("warpgate2_support2", "0x7FC280D9"), T("warpgate2_support4", "0x4E9047FD")],
])}

${lane(e, "lane_resident", [
  ["trig", "pt_warpgate3and4and5resident"], 1,
  ["place", T("warpgate3_support1", "0x3D02BDC8"), T("warpgate4_major_anchor1", "0x54F2200A"), T("warpgate4_support1", "0x0AA58791"), T("warpgate5_support1", "0x5CC353D6")],
])}

${lane(e, "lane_late", [
  ["trig", "pt_warpgate3and4and5"], 2, ["place", T("warpgate3_support2", "0x9D6DEEFC")], 1,
  ["place", T("warpgate4_support2", "0x9D6DEEFC"), T("warpgate5_support2", "0x9D6DEEFC")],
])}

# done once every squad the lanes placed is dead and the five gates are down (the objective counts the gates); the wait starts 5 s after the trigger, when the lanes above have placed theirs (ours)
${lane(e, "lane_done", [["trig", "pt_warpgate3and4and5"], 5, ["downOpt", ...placed], ["raw", `sleep_until(${[1, 2, 3, 4, 5].map((n) => `pf_warp_gate${n}.destroyed()`).join(" and ")})`], ["flag", "gates_done"]])}

def gates_cleared():
    return gates_done

def begin_clear():
    ${beats(e, [["wake", "lane_clear"]])}

${lane(e, "lane_clear", [["place", INFINITE], ["down", INFINITE], 3, ["flag", "clear_done"]])}

def clear_cleared():
    return clear_done`;
      },
    },
    {
      bundle: GA,
      header: `The gatehouse ambush bundle: ${GA} (71 rows). Written: the lights trigger (pt_lights, behind tv_lights), which one run of the live capture lists; none of its squads changed in that run and none is written. pt_bubble has no volume of its own name in this bundle and is not written. The doors, the lights device, the dynamics, the monitor and the location are not written.`,
      body(e) {
        e.trig("pt_lights");
        return `def lights_on():
    return pt_lights.is_triggered()`;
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

if (process.argv[1]?.endsWith("mars_m06.mjs")) console.log(JSON.stringify(build(spec)));
