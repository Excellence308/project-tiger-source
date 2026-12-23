// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY, build } from "../strike-gen/build.mjs";
import { INTERACT_CLASS, consoleEncounter, consoleWait, listenerBind } from "./common.mjs";
import { PRELUDE, beats, lane } from "./beats.mjs";

export const W = "act_mars_m05_warbase";
const RUB = "enc_rubicon_amb1";
const GATE = "enc_gatehouse_m05";
const WAR = "enc_warbase_m05";
const MESA = "bundle_77e0c26a"; // the mesa's bundle (shared by the mars worlds; no name found for it)

// The squads of the Rubicon bundle, in the order one run of the live capture shows them activate on the entry to slice 160.
const SECOND_FLOOR = ["sq_second_floor_rear", "sq_second_floor_cover"];
const COUNTDOWN = ["sq_countdown_1_a", "sq_countdown_1_b", "sq_countdown_1_c"];
// The gatehouse waves, in that order.
const WAVES = [["sq_wave_1_a", "sq_wave_1_b"], ["sq_wave_2_a", "sq_wave_2_b"], ["sq_wave_3_a", "sq_wave_3_b"], ["sq_miniboss", "sq_miniboss_backup"]];
// The warbase's squads, in that order.
const BRIDGE_FIRST = ["sq_bridge_a_a", "sq_bridge_b_a", "sq_lastline", "sq_dropship"];
const BRIDGE_LATER = ["sq_lastline_top_a", "sq_bridge_a_b", "sq_bridge_b_b", "sq_bridge_b_c"];
const BOSS_STEPS = [
  ["sq_preboss1", "sq_preboss2"], ["sq_boss_intro"], ["sq_boss"], ["sq_boss_reinforce"], ["sq_dropship_c2"], ["sq_boss_wave_a"], ["sq_dropship_c1"], ["sq_boss_wave_b"],
];

export const spec = {
  world: W,
  phaseBundle: W,
  start: ["plains", "phase_1_rubicon_goto"],
  pad: 28,
  extraClasses: [[`${W}_interact`, INTERACT_CLASS(W, "Used by the mesa console, the gatehouse door button and the two warbase buttons.", { listener: true })]],
  encountersComment: `The encounters are the mission's own bundles, each in the file named for its bundle (the FNV-1 of the file name is the bundle's group id; the names were recovered by hashing candidates against the export's group ids, see the README). Which phase and objective a squad belongs to is ours; that one run of the live capture serves it, and in which order, is capture (see the README).`,
  rootComment: `The Garden's Spire (world ${W}; activity 200 and the activities that name the same world). The root starts nothing of its own: it declares the nine phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export; the start slice, the objective order and the slice sequence come from one run of the live capture (Xbox 360, build 51539) of this same world (provenance label capture); the place of the last phase (phase_warbase_complete) is inferred; the flow inside a phase is read from row names and is ours or inferred wherever it says so. It is not Bungie's script (see the README beside the scripts). The bundle lists the phases in no order. The mission's dialogue and music sequences and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: plains is slice set 144, rubicon 160, mesa 112, gatehouse 72 and warbase 224). One run of the live capture (Xbox 360, build 51539; label capture) shows the party start in slice 144 and move 144, 8, 160, 112, 72, 224 (slice 8 is passed through). A phase's region here is the slice its first objective is served in in that run. The capture is of one run: it gives the order and the slices, not timings, and no timing is taken from it.`,
  sliceNote: "# slices: one run of the live capture (Xbox 360, build 51539); test targets, not constants",
  phases: [
    {
      name: "phase_1_rubicon_goto",
      region: "plains",
      short: "goto the Rubicon (the start)",
      comment: `the start, so once the party is ready the activity goes live here. One objective, goto the Rubicon, whose trigger has no volume row and is bound to the phase's location row (rubicon): one run of the live capture shows it served in slice 144.`,
      objectives: ["pf_objective_goto"],
      areas: { pf_objective_goto: "rubicon" },
      decls: [["location", "rubicon"]],
      body: `${READY}
pf_objective_goto.announce()
sleep_until(pf_objective_goto.reached())
pf_objective_goto.finish()`,
    },
    {
      name: "phase_3_mesa_goto",
      region: "rubicon",
      short: "goto the mesa",
      comment: `the Rubicon. One objective, goto the mesa (the trigger has no volume row and is bound to the phase's location row, mesa): one run of the live capture shows it served in slice 160. The Rubicon's squads of ${RUB} (served on the entry to 160, in the order that run shows: the second floor's rear and cover squads, then the three countdown squads) are placed as the objective starts. The phase of the hellmouth (2) that the numbering suggests is not a row of the export and is not written.`,
      objectives: ["pf_objective_goto"],
      areas: { pf_objective_goto: "mesa" },
      decls: [["location", "mesa"]],
      encs: [RUB],
      body: `pf_objective_goto.announce()
${RUB}.begin_rubicon()
sleep_until(pf_objective_goto.reached())
pf_objective_goto.finish()`,
    },
    {
      name: "phase_4_mesa",
      region: "mesa",
      short: "the mesa button",
      comment: `the mesa. One objective, the button (no trigger, and no placement row of its own in the phase): one run of the live capture shows it served in slice 112. Its console is pf_placement_button in the mesa's bundle ${MESA}: the objective is done once a player has used it, or after 180 s (ours).`,
      objectives: ["pf_objective_button"],
      encs: [MESA],
      body: `pf_objective_button.announce()
${consoleWait(MESA)}
pf_objective_button.finish()`,
    },
    {
      name: "phase_5_gatehouse_goto",
      region: "mesa",
      short: "goto the gatehouse",
      comment: `the way to the gatehouse. One objective, goto (the trigger has no volume row and is bound to the phase's location row, gatehouse): one run of the live capture shows it served in slices 112 and then 72.`,
      objectives: ["pf_objective_goto"],
      areas: { pf_objective_goto: "gatehouse" },
      decls: [["location", "gatehouse"]],
      body: `pf_objective_goto.announce()
sleep_until(pf_objective_goto.reached())
pf_objective_goto.finish()`,
    },
    {
      name: "phase_6_gatehouse",
      region: "gatehouse",
      short: "the wall, the ambush, the door button",
      comment: `the gatehouse, slice 72. Three objectives in the order one run of the live capture shows them: the wall (a volume with its own trigger), the ambush and the door button (its placement, pf_placement_button_door, is an object with its filter in this phase). The three waves and the mini-boss of ${GATE} (served in that run on the entry to 72, in that order) are placed as the ambush starts, each once the one before is dead (ours), and the ambush is done once they are dead; the button's placement is placed as it starts and the objective is done once a player has used it (ours). What using it does in the world is not written.`,
      objectives: ["pf_trigger_wall", "pf_gen_obj_ambush", "pf_objective_button_door"],
      instances: [[`${W}_interact`, "pf_placement_button_door"]],
      userImport: [listenerBind(W, W, "phase_6_gatehouse", "pf_placement_button_door", "pf_objective_button_door")].map((b) => b.line),
      encs: [GATE],
      body: `${GATE}.place_doors()
pf_trigger_wall.announce()
sleep_until(pf_trigger_wall.reached())
pf_trigger_wall.finish()
pf_gen_obj_ambush.announce()
${GATE}.begin_waves()
sleep_until(${GATE}.waves_cleared())
pf_gen_obj_ambush.finish()
pf_objective_button_door.announce()
pf_placement_button_door.arm()
sleep_until(pf_placement_button_door.used())
pf_placement_button_door.disarm()
${GATE}.begin_ambush_door()
sleep_until(${GATE}.ambush_door_opened())
pf_objective_button_door.finish()`,
    },
    {
      name: "phase_7_warbase_goto",
      region: "gatehouse",
      short: "goto the warbase",
      comment: `the way to the warbase. One objective, goto (the trigger has no volume row and is bound to the phase's location row, warbase): one run of the live capture shows it served in slices 72 and then 224.`,
      objectives: ["pf_objective_goto"],
      areas: { pf_objective_goto: "warbase" },
      decls: [["location", "warbase"]],
      body: `pf_objective_goto.announce()
sleep_until(pf_objective_goto.reached())
pf_objective_goto.finish()`,
    },
    {
      name: "phase_7_5_warbase",
      region: "warbase",
      short: "ascend, clear the bridge",
      comment: `the warbase's approach, slice 224. Two objectives: ascend (a volume with its own trigger) and clear. One run of the live capture activates ascend (the row of index 29) before clear (index 26); the script follows that activation order. The bridge squads of ${WAR} (served in that run, in that order: the first bridge, last line and dropship squads, then the last line's top squad and the second bridge squads) are placed as ascend starts, behind pt_bridge_spawn and pt_bridge_approach (read from the names, ours); clear is done once they are dead (ours). The other triggers of the bundle are declared and not waited on.`,
      objectives: ["pf_trigger_ascend", "pf_gen_obj_clear"],
      encs: [WAR],
      body: `pf_trigger_ascend.announce()
${WAR}.begin_bridge()
sleep_until(pf_trigger_ascend.reached())
pf_trigger_ascend.finish()
pf_gen_obj_clear.announce()
sleep_until(${WAR}.bridge_cleared())
pf_gen_obj_clear.finish()`,
    },
    {
      name: "phase_8_warbase",
      region: "warbase",
      short: "button, kill the boss, button",
      comment: `the warbase's top. Three objectives in the order one run of the live capture shows them: button b (placement pf_placement_button_b), kill the boss and button c (placement pf_placement_button_c); the placements are objects with their filters in this phase. Each button's placement is placed as its objective starts and the objective is done once a player has used it (ours). The boss steps of ${WAR} (served in that run, in that order: the two pre-boss squads, the boss intro, the boss, its reinforcement, the second dropship, the first boss wave, the first dropship and the second boss wave) are placed as the kill starts, behind pt_preboss and pt_boss (read from the names, ours); the kill is done once the boss is dead (ours). The invulnerability hop-on (ho_ultra_invuln) is not written: no verb of its type is known.`,
      objectives: ["pf_objective_button_b", "pf_kill_boss", "pf_objective_button_c"],
      instances: [[`${W}_interact`, "pf_placement_button_b"], [`${W}_interact`, "pf_placement_button_c"]],
      userImport: [["pf_placement_button_b", "pf_objective_button_b"], ["pf_placement_button_c", "pf_objective_button_c"]].map(([p, l]) => listenerBind(W, W, "phase_8_warbase", p, l)).map((b) => b.line),
      encs: [WAR],
      body: `pf_objective_button_b.announce()
pf_placement_button_b.arm()
sleep_until(pf_placement_button_b.used())
pf_placement_button_b.disarm()
pf_objective_button_b.finish()
pf_kill_boss.announce()
${WAR}.begin_boss()
sleep_until(${WAR}.boss_cleared())
pf_kill_boss.finish()
pf_objective_button_c.announce()
pf_placement_button_c.arm()
sleep_until(pf_placement_button_c.used())
pf_placement_button_c.disarm()
pf_objective_button_c.finish()`,
    },
    {
      name: "phase_warbase_complete",
      region: "warbase",
      short: "the end (inferred last)",
      outro: true,
      comment: `the end of the mission. Inferred: the phase row has no objective and no other row; it is placed last (one run of the live capture shows the activity completing after the last button). The phase completes the activity at once (the last mission in the 56578 reference notes does). The lifetime then ends the game after the results (30 follows the #506 scripts' usage, unverified).`,
      objectives: [],
      body: `set_activity_complete()`,
    },
  ],
  encounters: [
    consoleEncounter(W, MESA, 0x77e0c26a, "pf_placement_button", `The mesa: the bundle 0x77e0c26a (slice set 112). Written: the console's placement only, an object with its filter. The script offers it and waits for its use, 180 s at most (ours), so an unreported use never stops the mission. That the console is this objective's is read from the identifier its object shares with the objective's own object (rows).`),
    {
      bundle: RUB,
      header: `The Rubicon: the bundle ${RUB} (slice set 160). Written: the squads one run of the live capture shows activate on the entry to 160, in that order (the second floor's rear and cover squads, then the three countdown squads), and the three triggers (pt_bubble, pt_countdown, pt_psions, each behind a volume; the countdown trigger starts the countdown squads, read from the name, ours; the other two are declared and not waited on). The other squads of the bundle never changed in that run and are not placed; the dynamics, sequences, firing areas, drop assault paths and squad groups are not written.`,
      body(e) {
        e.trig("pt_bubble", "pt_countdown", "pt_psions");
        return `def begin_rubicon():
    sc_rubicon.wake()

# The squads in the order one run of the live capture shows them activate; the countdown trigger is read from the name (ours).
script sc_rubicon():
    ${e.P(...SECOND_FLOOR)}
    sleep_until(pt_countdown.is_triggered())
    ${e.P(...COUNTDOWN)}`;
      },
    },
    {
      bundle: GATE,
      header: `The gatehouse: the bundle ${GATE} (slice set 72). Written: the three waves and the mini-boss with its backup, the squads one run of the live capture shows activate on the entry to 72, in that order, and the bubble trigger (declared and not waited on). The exit squads, the doors, the dynamics, the wave announcement sequences and nav points are not written. Each group is placed once the one before is dead (ours). Written besides (the 56578 reference notes' values and order): the side doors (mc_door_left and mc_door_right) and the invisible ambush device start at device position 0; the side doors and the device go to 1 and two more doors (mc_door_a, mc_door_b) are created as the first wave is placed; the side doors go back to 0 as the second is placed; the ambush door goes to 1 0.7 s after the door button is used (the reference does it as the mini-boss is placed after the button) and the two extra doors are deleted. The mini-boss's eye cage (o_minoeye_cage) and the warbase's cable, laser and eye key animation are cosmetic and not written.`,
      body(e) {
        e.bools.push("waves_done = false", "ambush_door_done = false");
        e.obj("o_device_invis_ambush", "ambush_door", "mc_door_left", "mc_door_right", "mc_door_a", "mc_door_b");
        e.trig("pt_bubble");
        e.decl("objective", "obj_gatehouse_m05");
        e.sq(...WAVES.flat());
        return `${PRELUDE}

# every squad of the bundle is pointed at its objective as the doors are made
def place_doors():
    for sq in ${e.list(WAVES.flat())}:
        sq.set_objective(obj_gatehouse_m05)
    mc_door_left.create()
    mc_door_left.set_device_position(0)
    mc_door_right.create()
    mc_door_right.set_device_position(0)
    ambush_door.create()
    ambush_door.set_device_position(0)
    o_device_invis_ambush.create()
    o_device_invis_ambush.set_device_position(0)

def begin_waves():
    ${beats(e, [["wake", "lane_waves"]])}

# Three waves as a lane of beats (see beats.mjs): each is placed once the one before is down, with the side doors and the gaps between them (the 56578
# reference notes' tasks, values and order). The first squad of the first two waves is told to press on once it is down to one member.
${lane(e, "lane_waves", [
  ["place", ["sq_wave_1_a", "0xD15FEA85"], ["sq_wave_1_b", "0xD15FEA85"]],
  ["prop", "mc_door_left", 1], ["prop", "mc_door_right", 1], ["prop", "mc_door_a", "create"], ["prop", "mc_door_b", "create"], ["prop", "o_device_invis_ambush", 1], 2,
  ["thin", "sq_wave_1_a", 2, 1], ["tasks", ["sq_wave_1_a", "0xFD3EEAFD"]], ["down", ...WAVES[0]], 5,
  ["place", ["sq_wave_2_a", "0xFD3EEAFE"], ["sq_wave_2_b", "0xFD3EEAFE"]], ["prop", "mc_door_left", 0], ["prop", "mc_door_right", 0], 2,
  ["thin", "sq_wave_2_a", 2, 1], ["tasks", ["sq_wave_2_a", "0x73A5C503"]], ["down", ...WAVES[1]], 4,
  ["place", ["sq_wave_3_a", "0x73A5C500"], ["sq_wave_3_b", "0x73A5C500"]], 18,
  ["tasks", ["sq_wave_3_a", "0xB9BB1408"], ["sq_wave_3_b", "0xB9BB1408"]], ["down", ...WAVES[2]], 4, ["flag", "waves_done"],
])}

# The door button opens the way: the mini-boss and its backup come 0.7 s later and the ambush door goes to 1, with the two doors the first wave made removed.
def begin_ambush_door():
    ${beats(e, [["wake", "lane_ambush"]])}

${lane(e, "lane_ambush", [
  0.7, ["place", ["sq_miniboss", "0xFD3EEAFF"], ["sq_miniboss_backup", "0xFD3EEAFF"]],
  ["prop", "ambush_door", 1], ["prop", "mc_door_a", "delete"], ["prop", "mc_door_b", "delete"], ["flag", "ambush_door_done"],
])}

def ambush_door_opened():
    return ambush_door_done

def waves_cleared():
    return waves_done`;
      },
    },
    {
      bundle: WAR,
      header: `The warbase: the bundle ${WAR} (slice set 224). Written: the squads one run of the live capture shows activate, in that order (the bridge, the last line and the dropship; the last line's top squad and the second bridge squads; the two pre-boss squads; the boss intro, the boss, its reinforcement, the second dropship, the first boss wave, the first dropship and the second boss wave) and the triggers (pt_hardpoint, pt_bridge_spawn, pt_bridge_spawn_close, pt_preboss, pt_boss, pt_bridge_approach, pt_legionary_sq2, pt_phalanx_trench, each behind a volume; the others are declared and not waited on; pt_bubble has no volume of its own name in this bundle and is not written). Which trigger starts which group is read from the names (ours). Not written: the invulnerability hop-on (ho_ultra_invuln), the squads that never changed in that run, the key prefab's objects, the boss arena volume, the squad groups, the control points and the sequences.`,
      body(e) {
        e.bools.push("bridge_done = false", "boss_done = false");
        e.trig("pt_hardpoint", "pt_bridge_spawn", "pt_bridge_spawn_close", "pt_preboss", "pt_boss", "pt_bridge_approach", "pt_legionary_sq2", "pt_phalanx_trench");
        const bridge = [...BRIDGE_FIRST, ...BRIDGE_LATER];
        e.decl("objective", "obj_warbase_ch3");
        e.sq(...bridge, ...BOSS_STEPS.flat());
        return `${PRELUDE}

# the squads of the bundle are pointed at its objective; the bridge's front squads come when the party is close to the bridge
def begin_bridge():
    for sq in ${e.list([...bridge, ...BOSS_STEPS.flat()])}:
        sq.set_objective(obj_warbase_ch3)
    ${beats(e, [["wake", "lane_front"], ["wake", "lane_rear"], ["wake", "lane_preboss"]])}

# The bridge as lanes of beats (see beats.mjs; the 56578 reference notes' tasks, triggers and gaps; the dropship is only placed, its flight is not written).
${lane(e, "lane_front", [
  ["trig", "pt_bridge_spawn_close"], 1,
  ["place", ["sq_bridge_a_a", "0xAA177D62"], ["sq_bridge_b_a", "0xAA177D61"], ["sq_lastline", "0x14D4C3BE"], "sq_dropship"], 2,
  ["down", "sq_bridge_a_a"], 2, ["place", ["sq_bridge_a_b", "0xAA177D62"]], 1, ["place", ["sq_lastline_top_a", "0x4970B3CA"]],
  ["down", ...bridge], ["flag", "bridge_done"],
])}

${lane(e, "lane_rear", [
  ["trig", "pt_bridge_spawn_close"], 3, ["down", "sq_bridge_b_a"], ["place", ["sq_bridge_b_b", "0xAA177D61"]], 2,
  ["down", "sq_bridge_b_b"], 1, ["place", ["sq_bridge_b_c", "0xAA177D61"]],
])}

${lane(e, "lane_preboss", [["trig", "pt_preboss"], 1.4, ["place", ["sq_preboss1", "0x9AFB7BE3"], ["sq_preboss2", "0x9AFB7BE3"]]])}

def bridge_cleared():
    return bridge_done

# The boss comes about 40 s after the first button, once the key's own show has run (its objects are not written, so the wait stands for them); the intro
# squad, the boss and its reinforcement 5 s later, then the two dropships with the waves they carry (the waves and the reinforcement are the capture's).
def begin_boss():
    ${beats(e, [["wake", "lane_boss"]])}

${lane(e, "lane_boss", [
  39.7, ["place", "sq_boss_intro"], 5, ["place", "sq_boss", "sq_boss_reinforce"], 10, ["place", "sq_dropship_c2", "sq_boss_wave_a"], 3,
  ["place", "sq_dropship_c1", "sq_boss_wave_b"], ["down", "sq_boss"], ["flag", "boss_done"],
])}

def boss_cleared():
    return boss_done`;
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

if (process.argv[1]?.endsWith("mars_m05.mjs")) console.log(JSON.stringify(build(spec)));
