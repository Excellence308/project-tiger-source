// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { HDR, comment } from "../strike-gen/lib.mjs";
import { READY, build } from "../strike-gen/build.mjs";
import { CUTSCENE_CLASS } from "./batch4_common.mjs";
import { INTERACT_CLASS } from "./common.mjs";

export const W = "act_venus_m01_engineering";
const ENT = "enc_entrance_m01";
const SENS = "bundle_22859cf8"; // slice set 160: pf_sensor01 and pf_sensor02 (an object and its filter each); no name found for it

// Placement order from one capture. The squad groups list no children or timing.
const MARCH_WAVES = [["sq_cloud01", "sq_march01"], ["sq_march02"], ["sq_march03"]];
const MID = ["sq_mid_snipers", "sq_mid_goblins", "sq_cloud05", "sq_anchor", "sq_center01", "sq_cloud02"];
const DEFENCE = [
  ["sq_def_center01", "sq_def_center02", "sq_right_ledge_sniper", "sq_cloud03", "sq_right_ledge_cloud"],
  ["sq_left_ledge_sniper", "sq_left_ledge_cloud"],
  ["sq_def_anchor01", "sq_def_anchor02", "sq_cloud04"],
];

const VOICE = "bundle_529d4bdc";
const CONFLUX = [...MARCH_WAVES, MID];
const waves = [...CONFLUX, ...DEFENCE];
const cloud = (name) => name.includes("cloud");
const fighters = (group) => group.filter((name) => !cloud(name));
const waveName = (group) => ["march1", "march2", "march3", "middle", "right", "left", "anchors"][waves.indexOf(group)];
const defenceFall = DEFENCE.flatMap(fighters).map((n) => `watch_${n}.fell`).join(" or ");

// Sequential gates are ours: the encounter's clearance rules are not in our data.
// One observation (session ending 0041): sq_cloud02 stayed positive at the middle wait.
// Excluding all clouds is therefore an open value. Ours: 3 s filters staged spawns,
// 60 s bounds silence or initial zeroes, and a completely silent defence cannot win.
const gates = `Sequential gates are ours: the encounter's clearance rules are not in our data. We use the captured order, with march and middle for conflux and three defence groups for entrance (ours). Open value, ours: clouds still spawn but never gate. In one observation (session ending 0041), sq_cloud02 stayed alive at the middle wait. Ours: require 3 s at zero after a positive report to filter brief dips. Allow 60 s per placement for the first positive, including zero-only reports. Require a real defence fall to finish (ours, so silence alone cannot win). The 15 s limits (ours) only bound objective lines.`;

// The activity host's script bridge and the offline session both tick at 10 Hz.
// Count once per poll from placement. A separate sleep(60) can finish a poll late.
// Each phase owns its polls and counters. Wipes discard both, and restart() always
// starts a fresh poll, even for a placement alongside dialogue. Never wake a sleeper.
const HZ = 10;
const WATCH = `${HDR}
${comment(gates)}

int age = 0
int zero_ticks = 0
bool carried = false
bool fell = false

# One call per script tick (10 Hz), beginning one tick after placement.
def ready(sq, name):
    if not sq.was_reported_alive():
        if carried:
            return true
        age = age + 1
        if age < ${60 * HZ}:
            return false
        if sq.has_report():
            print("venus: " + name + " reported only zero")
        print("venus: the client never reported " + name + " alive within 60 s of placing it, carrying on")
        carried = true
        return true
    if sq.count_at_firing_area() != 0:
        zero_ticks = 0
        fell = false
        return false
    if fell:
        return true
    zero_ticks = zero_ticks + 1
    # The first zero starts the hold. Require 30 more ticks at zero.
    if zero_ticks <= ${3 * HZ}:
        return false
    print("venus: " + name + " released by count at 0 for 3 s")
    fell = true
    return true
`;

function phaseGates(groups) {
  const names = groups.flatMap(fighters);
  const confirm = groups === DEFENCE ? `

# All three groups must be polled even when one has a late positive.
def confirmed_clear():
    right = cleared_right()
    left = cleared_left()
    anchors = cleared_anchors()
    return right and left and anchors and (${defenceFall})` : "";
  return {
    hardWipe: true,
    encs: [ENT, VOICE],
    instances: names.map((n) => [`${W}_watch`, `watch_${n}`]),
    // Poll every member on every tick, even when the first is still standing.
    defs: groups.map((group) => `def cleared_${waveName(group)}():
    ready = true
${fighters(group).map((n) => `    if not watch_${n}.ready(${ENT}.${n}, "${n}"):
        ready = false`).join("\n")}
    return ready

script wait_${waveName(group)}():
    sleep_until(cleared_${waveName(group)}(), 0)`).join("\n\n") + confirm,
  };
}

function place(group) {
  return `${ENT}.place_${waveName(group)}()
print("venus: waiting ${waveName(group)} for ${fighters(group).join(", ")}")
wait_${waveName(group)}.restart()`;
}

function wave(group) {
  const label = waveName(group);
  const names = fighters(group);
  const clouds = waves.slice(0, waves.indexOf(group) + 1).flat().filter(cloud);
  return `${group === CONFLUX[0] || group === DEFENCE[0] ? "" : place(group) + "\n"}${group === DEFENCE[2] ? `${VOICE}.music_step(15)\n` : ""}sleep_until(wait_${label}.is_finished(), 0)
print("venus: released ${label} after ${names.join(", ")}")
${clouds.map((n) => `if ${ENT}.${n}.has_report() and ${ENT}.${n}.count_at_firing_area() > 0:
    print("venus: ${label} released with ${n} still standing")`).join("\n")}`;
}

const line = (name, action, obj = name) => {
  const seq = action === "announce" ? "incoming" : "completion";
  return `print("venus: waiting ${name} ${seq} line")
${obj}.${action}()
if ${obj}._${seq}_sequence.is_done():
    print("venus: released ${name} ${seq} line done")
else:
    print("venus: released ${name} ${seq} line at 15 s limit")`;
};
const dialogue = (id, alongside = "") => `print("venus: waiting md_vn01_020_${id}")
${VOICE}.line_starts(${VOICE}.md_vn01_020_${id})
${alongside}${VOICE}.line_ends(${VOICE}.md_vn01_020_${id})
print("venus: released md_vn01_020_${id} done")`;

export const spec = {
  world: W,
  phaseBundle: W,
  start: ["shattered_coast", "phase_shattered_coast_intro"],
  pad: 32,
  extraClasses: [
    [`${W}_watch`, WATCH],
    [`${W}_cutscene`, CUTSCENE_CLASS(W)],
    [`${W}_interact`, INTERACT_CLASS(W, "Used by the Vex block (the conflux) of the entrance and by the two sensor terminals of the shattered coast.", { disarm: true })],
  ],
  encountersComment: `The encounters are the mission's own bundles: the entrance, in the file named for its bundle (the FNV-1 of the file name is the bundle's group id; the name was recovered by hashing candidates against the export's group ids, see the README), and the sensor and dialogue bundles, named here by group id. Which phase and objective a squad belongs to is ours; that one run of the live capture serves it, and in which order, is capture (see the README).`,
  rootComment: `A Stranger's Call (world ${W}; activity 184 and the activities that name the same world). The root starts nothing of its own: it declares the six phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export; the start slice, the objective order and the slice sequence come from one run of the live capture (Xbox 360, build 51539) of this same world (provenance label capture); the places of the intro phase (phase_shattered_coast_intro, the cinematic of the start slice) and the outro phase (phase_engineering_outro) are inferred; the flow inside a phase is read from row names and is ours or inferred wherever it says so. It is not Bungie's script (see the README beside the scripts). The bundle lists the phases in no order. Only the three entrance dialogue sequences are written. Music and checkpoints are open.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: shattered_coast is slice sets 160 and 161 (one hash for both) and entrance 64 and 65 (one hash for both); slice set 24 is written by its region hash). One run of the live capture (Xbox 360, build 51539; label capture) shows the party start in slice 161 (the intro cinematic) and move 161, 24, 160, 64, 65 (the outro). A phase's region here is the slice its first objective is served in in that run. The capture is of one run: it gives the order and the slices, not timings, and no timing is taken from it.`,
  sliceNote: "# slices: one run of the live capture (Xbox 360, build 51539); test targets, not constants",
  phases: [
    {
      name: "phase_shattered_coast_intro",
      region: "shattered_coast",
      short: "the intro cinematic (inferred first)",
      comment: `the start (inferred: one run of the live capture starts in slice 161, the intro cinematic, and the phase row holds only the cinematic, pf_112_vnr). Once the party is ready the activity goes live and the cinematic plays; the phase ends when it is done (a player watching or skipping it). What the cinematic shows is not written.`,
      objectives: [],
      instances: [[`${W}_cutscene`, "pf_112_vnr"]],
      body: `${READY}
sleep(10)  # ours: the cinematic starts ten seconds in
pf_112_vnr.play()
sleep_until(pf_112_vnr.done())`,
    },
    {
      name: "phase_shattered_coast_sensors",
      region: "0x8E80D8BE",
      short: "the two sensors",
      comment: `the shattered coast. Two objectives in the order one run of the live capture shows them: the first sensor (active in slice 24) and the second (active in slice 160). Neither has a trigger of its own. Each sensor's object, filter and interactable (pf_sensor01 and pf_sensor02 of the bundle ${SENS}, the same pair as the conflux) are armed as its objective is announced; the objective waits for a player to use the terminal (the interact prompt is shown), the use clears the flag, the Ghost's scan runs for 54 s (first) or 40 s (second) and the objective is done. STAND-IN: that the scan length follows the use, and whether the player must stay for the scan, are not observed (the scan times come from one source). Each scan wait starts once the objective's incoming line has finished (up to 15 s); each completion plays the objective's completion line and the phase waits for it. The first scan's line holds the second objective back, a nag line plays 20 s into the second objective unless its trigger fires first, and the second scan's line and the closing line are waited for.`,
      objectives: ["pf_sensor01", "pf_sensor02"],
      encs: [SENS, VOICE],
      defs: `script late_sensor_hint():
    sleep_until_timeout(${VOICE}.pt_vn01_010_70.is_triggered(), 20)
    ${VOICE}.md_vn01_010_70.start()`,
      body: `sleep(1)
pf_sensor01.announce()
${SENS}.arm_sensor01()
sleep_until(${SENS}.sensor01_used())
${SENS}.sensor01_disarm()
sleep(54)  # the Ghost's scan (stand-in: that it follows the use is not observed)
${VOICE}.line_starts(${VOICE}.md_vn01_010_60)
pf_sensor01.finish()
${VOICE}.line_ends(${VOICE}.md_vn01_010_60)
late_sensor_hint.wake()
pf_sensor02.announce()
${SENS}.arm_sensor02()
sleep_until(${SENS}.sensor02_used())
${SENS}.sensor02_disarm()
sleep(40)  # the Ghost's scan (stand-in: that it follows the use is not observed)
${VOICE}.line_starts(${VOICE}.md_vn01_010_80)
pf_sensor02.finish()
${VOICE}.line_ends(${VOICE}.md_vn01_010_80)
${VOICE}.line_starts(${VOICE}.md_vn01_010_90)
${VOICE}.line_ends(${VOICE}.md_vn01_010_90)`,
    },
    {
      name: "phase_entrance_goto",
      region: "shattered_coast",
      short: "enter the academy",
      comment: `the way into the academy. One objective (it has no trigger of its own): active in slice 160 and done after the party enters 64. The phase's own trigger (pt_entrance, volume tv_entrance) is what the script waits on (ours, read from the names: that the trigger completes the objective is not observed). The voice bundle's music helper sets the first cue to section 2 and moves it on to section 3 at its trigger or after 20 s; the Ghost's line plays at the entrance and is waited for.`,
      objectives: ["pf_enter_academy"],
      trigs: ["pt_entrance"],
      encs: [VOICE],
      defs: `script cue_one_arrives():
    sleep_until_timeout(${VOICE}.pt_venus_m01_cue1_start.is_triggered(), 20)
    ${VOICE}.venus_m01_music_cue1.start()
    ${VOICE}.music_step(3)`,
      body: `${VOICE}.music_step(2)
cue_one_arrives.wake()
pf_enter_academy.announce()
sleep_until(pt_entrance.is_triggered())
pf_enter_academy.finish()
${VOICE}.line_starts(${VOICE}.md_vn01_020_50)
${VOICE}.line_ends(${VOICE}.md_vn01_020_50)`,
    },
    {
      name: "phase_entrance_vex_conflux",
      region: "entrance",
      short: "scan the conflux and kill the Vex",
      comment: `The scan completes on interaction, two lines play, the fight starts with the second, and Kill the Vex is announced before the wait for conflux clearance. Ours: the activity-flag filter and model, dummies during the scan, no Vex until use. ${gates}`,
      objectives: ["pf_vex_block", "pf_kill_vex"],
      ...phaseGates(CONFLUX),
      body: `${line("pf_vex_block", "announce")}
${ENT}.arm_block()
${ENT}.begin_dummies()
print("venus: waiting for pf_vex_block interaction")
sleep_until(${ENT}.block_used())
${ENT}.block_disarm()
print("venus: released pf_vex_block by interaction")
${line("pf_vex_block", "finish")}
${dialogue(60)}
${dialogue(70, place(CONFLUX[0]) + "\n" + `${VOICE}.music_step(7)\n`)}
${line("pf_kill_vex", "announce")}
${CONFLUX.map(wave).join("\n")}`,
    },
    {
      name: "phase_entrance_resist_vex",
      region: "entrance",
      short: "resist the Vex",
      comment: `Defence starts with the encounter and Kill the Vex stays active until the entrance is cleared. Defence ends one second later, then the closing dialogue follows after one and five seconds. ${gates}`,
      objectives: ["pf_resist_vex"],
      ...phaseGates(DEFENCE),
      body: `${place(DEFENCE[0])}
${line("pf_resist_vex", "announce")}
${DEFENCE.map(wave).join("\n")}
if not (${defenceFall}):
    print("venus: waiting for a confirmed defence fall among ${DEFENCE.flatMap(fighters).join(", ")}")
    # All six carried. Keep polling for late reports without repeating carry lines.
    sleep_until(confirmed_clear(), 0)
print("venus: released entrance by confirmed defence fall")
${line("pf_kill_vex", "finish", "get_outer().phase_entrance_vex_conflux.pf_kill_vex")}
print("venus: waiting 1 s after entrance clearance")
sleep(1)
print("venus: released 1 s after entrance clearance")
${line("pf_resist_vex", "finish")}
print("venus: waiting 6 s for closing dialogue")
sleep(1)
${VOICE}.music_step(31)
sleep(5)
print("venus: released 6 s before closing dialogue")
${dialogue(100)}`,
    },
    {
      name: "phase_engineering_outro",
      region: "entrance",
      short: "the outro cinematic (inferred last)",
      outro: true,
      comment: `the end of the mission (inferred: the phase row holds only the cinematic, pf_113_str, and one run of the live capture shows the party in slice 65 before the activity completes). The entrance music stops, the activity completes four seconds later, then the cinematic plays and is waited for and the ascent music starts. The lifetime then ends the game after the results (30 follows the #506 scripts' usage, unverified).`,
      objectives: [],
      instances: [[`${W}_cutscene`, "pf_113_str"]],
      encs: [VOICE],
      body: `${VOICE}.entrance_music_off()
sleep(4)
set_activity_complete()
pf_113_str.play()
sleep_until(pf_113_str.done())
${VOICE}.ascent_music_on()`,
    },
  ],
  encounters: [
    {
      bundle: SENS,
      id: 0x22859cf8,
      header: `The shattered coast sensors: the bundle 0x22859cf8 (slice set 160; no name found for it). Written: the two sensor terminals (pf_sensor01 and pf_sensor02: an object and its filter each, the same pair as the conflux's pf_vex_block), armed as each sensor objective is announced and used by a player (ours: the activity-flag filter form the activity host can encode, bound as the conflux's is). Not written: the sensor cage objects, the patrol beacons, the simple_* and dropship_* rows and the rest: one run of the live capture does not show them change.`,
      extraDecls: [`${W}_interact pf_sensor01`, `${W}_interact pf_sensor02`],
      body() {
        return `def arm_sensor01():
    pf_sensor01.arm()

def sensor01_used():
    return pf_sensor01.used()

def sensor01_disarm():
    pf_sensor01.disarm()

def arm_sensor02():
    pf_sensor02.arm()

def sensor02_used():
    return pf_sensor02.used()

def sensor02_disarm():
    pf_sensor02.disarm()`;
      },
    },
    {
      bundle: VOICE,
      id: 0x529d4bdc,
      header: "The Ghost lines and the music, with their triggers, as helpers the phases call. The bundle name is ours.",
      body(e) {
        for (const id of [50, 60, 70, 100]) e.decl("sequence", `md_vn01_020_${id}`);
        for (const id of [60, 70, 80, 90]) e.decl("sequence", `md_vn01_010_${id}`);
        e.decl("sequence", "venus_m01_music_cue1");
        e.decl("sequence", "venus_m01_music_ascent");
        e.trig("pt_vn01_010_70", "pt_venus_m01_cue1_start");
        return `# A Ghost line is started, and later waited for.
def line_starts(s):
    s.start()

def line_ends(s):
    sleep_until(s.is_done())

def music_step(n):
    venus_m01_music_cue1.set_switch_mask(n)

def entrance_music_off():
    venus_m01_music_cue1.stop()

def ascent_music_on():
    venus_m01_music_ascent.start()`;
      },
    },
    {
      bundle: ENT,
// The task each squad is sent to (hashes from the 56578 reference notes; a cloud's own task is "mid", the FNV-1 of the name).
      tasks: {
        sq_cloud01: "0x467E1EA9", sq_cloud02: "0x467E1EA9", sq_cloud03: "0x467E1EA9", sq_cloud04: "0x467E1EA9", sq_cloud05: "0x467E1EA9",
        sq_left_ledge_cloud: "0x467E1EA9", sq_right_ledge_cloud: "0x467E1EA9",
        sq_march01: "0xE32043F4", sq_march02: "0xE32043F4", sq_march03: "0xE32043F4",
        sq_mid_snipers: "0x23AC25CE", sq_mid_goblins: "0x9ABA5A6D", sq_anchor: "0x92137622", sq_center01: "0x18E267F1",
        sq_def_center01: "0xCE91FA0C", sq_def_center02: "0xE19FB2F8", sq_right_ledge_sniper: "0x1C116117", sq_left_ledge_sniper: "0xE150238E",
        sq_def_anchor01: "0x2F6F76C2", sq_def_anchor02: "0x2F6F76C2",
      },
      header: `${gates}\nThe entrance: the bundle ${ENT} (slice set 64). Written: the Vex block prefab (pf_vex_block: an object and its filter), the target dummies and the squads one run of the live capture shows activate, in that order (the first cloud and the three marching squads, the middle snipers and goblins and the fifth cloud, the anchor, centre and second cloud, the defensive centre squads, the right and left ledge snipers and clouds, the defensive anchors and the fourth cloud), and the three monitors of the defensive front. The Vex block network object (o_vex_block_network_a) is created when the block is armed (ours: read from the name, so the conflux's model shows with its prompt). Not written: the door hack prefab, the minotaur, the tier 2 anchors, the squad members, the marchers' control point paths, the spawn volumes and the action point, the squad groups (the rows list no children), the candy objects and the loot: one run of the live capture does not show them change and what places them is not in the rows.`,
      extraDecls: [`${W}_interact pf_vex_block`],
      body(e) {
        e.mon("pm_spawn02", "pm_top_left", "pm_top_right");
        e.obj("o_vex_block_network_a");
        return `# The block's model (the bundle's first row, o_vex_block_network_a: ours, read from the names) is created with the block, before the interaction is armed; a tester saw the interact prompt (pf_vex_block's own object) with no model, and nothing else creates it.
def arm_block():
    o_vex_block_network_a.create()
    pf_vex_block.arm()

def block_used():
    return pf_vex_block.used()

def block_disarm():
    pf_vex_block.disarm()

def begin_dummies():
    ${e.P("sq_dummies")}

${waves.map((group) => `def place_${waveName(group)}():
    ${e.P(...group)}`).join("\n\n")}`;
      },
    },
  ],
};

if (process.argv[1]?.endsWith("venus_m01.mjs")) console.log(JSON.stringify(build(spec)));
