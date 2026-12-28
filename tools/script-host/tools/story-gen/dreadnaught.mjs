// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY, build } from "../strike-gen/build.mjs";
import { HDR, comment } from "../strike-gen/lib.mjs";
import { PRELUDE, beats, lane } from "./beats.mjs";
import { INTERACT_CLASS, listenerBind } from "./common.mjs";

export const W = "mission_touchdown";
const P = "phase_touchdown_";
// No name was found for the mission's encounter bundles: each is a file named for its group id (ours).
const CAVE = "bundle_9405a5b0";
const COURT = "bundle_9e35e180";
const GUARD = "bundle_45de78dc";
const DEF = "bundle_9e7d3c02";
const ASL = "bundle_0c6ea3a4";
const DECK = "bundle_02a9932b";
const GATE = "bundle_4612a11e";

// The ring floor is a prefab (rows ring_of_blood_aod_floor.*): a class of ours holds the devices the script orders.
const FLOOR = `${W}_floor`;
const FLOOR_CLASS = `${HDR.trim()}
#
# es\\${W}\\${FLOOR}.esu
#
# The floor of the core's ring as the bundle keeps it (rows <name>.aod_floor_base_device and .aod_floor_device[0..4]). Only these
# devices are ordered; the fence devices are not. Our name for the class.

device aod_floor_base_device
static_array<device, 5> aod_floor_device

def raise_floor():
    aod_floor_base_device.set_device_position(1)
    for part in aod_floor_device:
        part.set_device_position(1)
`;
const LINK = "deploy_link_placement";
const BIND = listenerBind(W, W, `${P}goto_breech`, LINK, "deploy_link");

const CUTSCENE = `${HDR.trim()}
#
# es\\${W}\\${W}_cutscene.esu
#
${comment(`A cutscene as the bundle keeps it (row <group>._cinematic). Plays for the party and is done once every player has watched or skipped it. Our name for the class.`)}

cinematic _cinematic

def play():
    _cinematic.start()

def done():
    return _cinematic.is_done()
`;

export const spec = {
  world: W,
  phaseBundle: W,
  start: ["shroud", `${P}cinematic_landing`],
  pad: 34,
  extraClasses: [[`${W}_cutscene`, CUTSCENE], [FLOOR, FLOOR_CLASS], [`${W}_interact`, INTERACT_CLASS(W, `Used by the deploy link placement of the breech (${LINK}).`, { listener: true })]],
  encountersComment: `The encounters are the mission's own bundles; none has a name found, so each is a file named for its group id. Which phase and objective a squad belongs to is ours; that one run of the live capture serves it, and from when to when, is capture (see the README).`,
  rootComment: `The Dreadnaught (world ${W}; activity 275 and the activities that name the same world). The root starts nothing of its own: it declares the six phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export; the start slice, the objective order and the slice sequence come from one run of the live capture (Xbox 360, build 51539) of this same world (provenance label capture); the places of the first phase (${P}cinematic_landing) and the last (${P}outro) are inferred; the flow inside a phase is read from row names and is ours or inferred wherever it says so. It is not Bungie's script (see the README beside the scripts). The bundle lists the phases in no order. The mission's dialogue and music sequences, its other cinematics and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: shroud is slice sets 128 and 129, which share one region hash, core is 72 and breech is 8). One run of the live capture (Xbox 360, build 51539; label capture) shows the party start in slice 129 (the landing cinematic) and move 129, 128, 72, 8. The first two phases play in shroud, the disable-core phase in core and the last three in breech. The capture is of one run: it gives the order and the slices, not timings, and no timing is taken from it.`,
  phases: [
    {
      name: `${P}cinematic_landing`,
      region: "shroud",
      short: "the landing cinematic (inferred first)",
      comment: `the start (inferred: the capture starts in slice 129, the landing cinematic, and the phase row holds only the cinematic and its objective row). Once the party is ready the activity goes live and the cinematic plays; the phase ends when it is done (a player watching or skipping it). What the cinematic shows is not written. One run of the live capture creates the wall door and the breech door of the deck open at the start (capture). They are device rows, sent only with D1_AH_SCRIPTS_DEVICE_ROWS=1, like every device row here.`,
      objectives: [],
      encs: [DECK],
      instances: [[`${W}_cutscene`, "pf_cinematic_bookend"]],
      body: `${READY}
${DECK}.open_deck_doors()
pf_cinematic_bookend.play()
sleep_until(pf_cinematic_bookend.done())`,
    },
    {
      name: `${P}infiltrate_shroud`,
      region: "shroud",
      short: "goto the core, find a path",
      comment: `the way into the shroud. The cave squads (cave1_h1_squad, cave2_h1_squad of bundle 0x9405a5b0, served from the start until slice 72 loads, capture) and the courtyard's door sentries and first summoner (bundle 0x9e35e180, served from the start until slice 8 loads, capture) are placed as the phase starts (ours). Four objective announcements in the order one run of the live capture shows: goto_core, find_path, goto_core again, then goto_core_fallback. What switches between them is not observed. Ours: find_path follows at once and is done at its own trigger; goto_core is announced again; and goto_core_fallback follows after a wait (one run of the live capture shows each fallback objective after its main one; what brings it is not observed, the phase's objective_fallback_trigger or a timer; the 60 s hold is an open value: ours) and is done at its own trigger. The phase's other trigger sets (platforms, caves, exploring, the ghost prompt) and nav points are not written. The caves' six bridges rise as the squads come (capture: as the party enters; ordered as the phase starts, inferred) One run of the live capture retracts them after the second cave squad; not written, so that nobody is shut out.`,
      objectives: ["goto_core", "find_path", "goto_core_fallback"],
      encs: [CAVE, COURT],
      decls: [["trigger_volume", "fallback_volume"]],
      instances: [["player_trigger", "objective_fallback_trigger bind(fallback_volume)"]],
      body: `goto_core.announce()
${CAVE}.place_caves()
${COURT}.place_courtyard()
find_path.announce()
sleep_until(find_path.reached())
find_path.finish()
goto_core.announce()
sleep_until(objective_fallback_trigger.is_triggered())
goto_core.finish()
goto_core_fallback.announce()
sleep_until(goto_core_fallback.reached())
goto_core_fallback.finish()`,
    },
    {
      name: `${P}disable_core`,
      region: "core",
      short: "goto the core, disable the shroud",
      comment: `the core. The three guard squads of bundle 0x45de78dc (guard01..03, the ambient guard-engaged task; served from the start until slice 8 loads, capture) are placed as the phase starts (ours). Three objectives in the order one run of the live capture shows: goto_core, goto_core_fallback and disable_shroud. None of the three has a trigger of its own (the rows hold none), so what completes them is ours, read from the phase's own trigger names: the view trigger (the party has the core in view) completes goto_core; one run of the live capture shows the fallback after its main one (the 60 s hold is an open value: ours), done at the view trigger or at the fallback trigger; disable_shroud is done once the shroud's three nodes have each had their capture trigger fire (inferred from the row names; one run of the live capture shows none of them). The three triggers are armed together as the objective goes up, so a node the party reaches early still counts. Each node's shell object is placed at the start of the phase and removed once its node is reached, in any order (the holds are the 56578 reference notes'). As one run of the live capture shows (capture): the three conduits are created up as the phase starts, and so is the ring's floor; each node's shell device moves to 1 when the node is begun (the trigger as the moment is inferred), then its light comes on and its conduit goes out as the shell goes; the breech door to the next area opens after the third. That run moves the third node's shell back and forth while it is contested; only the opening is ordered. The wall node's shell goes about 12 s after its device moves, as in that run. The ghost links (no script class reads them), turret squads, stun hop-on and look triggers are not written.`,
      objectives: ["goto_core", "goto_core_fallback", "disable_shroud"],
      decls: [
        ["trigger_volume", "view_volume"],
        ["trigger_volume", "fallback_volume"],
        ["trigger_volume", "breech_node_capture_volume"],
        ["trigger_volume", "passage_node_capture_volume"],
        ["trigger_volume", "wall_node_capture_volume"],
        ["object", "passage_shell"],
        ["object", "wall_shell"],
        ["object", "breech_shell"],
        ...["passage", "wall", "breech"].flatMap((n) => ["shell", "light", "conduit"].map((k) => ["device", `${n}_${k}_device`])),
      ],
      instances: [
        ["player_trigger", "view_trigger bind(view_volume)"],
        ["player_trigger", "fallback_trigger bind(fallback_volume)"],
        ["player_trigger", "breech_node_capture_trigger bind(breech_node_capture_volume)"],
        ["player_trigger", "passage_node_capture_trigger bind(passage_node_capture_volume)"],
        ["player_trigger", "wall_node_capture_trigger bind(wall_node_capture_volume)"],
      ],
      encs: [GUARD, DEF, GATE],
      defs: `bool passage_done = false
bool wall_done = false
bool breech_done = false

script sc_passage_node():
    sleep_until(passage_node_capture_trigger.is_triggered())
    ${DEF}.after_passage()
    passage_shell_device.set_device_position(1)
    sleep(18)
    passage_shell.delete_object()
    passage_light_device.set_device_position(1)
    passage_conduit_device.set_device_position(0)
    passage_done = true

script sc_wall_node():
    sleep_until(wall_node_capture_trigger.is_triggered())
    wall_shell_device.set_device_position(1)
    sleep(12)  # capture, one run
    wall_shell.delete_object()
    wall_light_device.set_device_position(1)
    wall_conduit_device.set_device_position(0)
    wall_done = true

script sc_breech_node():
    sleep_until(breech_node_capture_trigger.is_triggered())
    ${DEF}.after_breech_node()
    breech_shell_device.set_device_position(1)
    sleep(47)
    breech_shell.delete_object()
    breech_light_device.set_device_position(1)
    breech_conduit_device.set_device_position(0)
    breech_done = true`,
      body: `${GATE}.close_breech_door()
${["passage", "wall", "breech"].map((n) => `${n}_shell_device.set_device_position(0)\n${n}_light_device.set_device_position(0)\n${n}_conduit_device.set_device_position(1)`).join("\n")}
goto_core.announce()
passage_shell.create()
wall_shell.create()
breech_shell.create()
${GUARD}.place_guards()
${DEF}.begin_core()
goto_core_fallback.announce()
sleep_until(view_trigger.is_triggered() or fallback_trigger.is_triggered())
${DEF}.after_view()
goto_core.finish()
goto_core_fallback.finish()
disable_shroud.announce()
# armed together: a trigger stays fired until reset, so a node reached early still counts
passage_node_capture_trigger.reset()
wall_node_capture_trigger.reset()
breech_node_capture_trigger.reset()
# in any order, as the tester's notes on the original have it; each node's shell goes on its own once its node is reached, and the holds are the 56578 reference notes'
sc_passage_node.wake()
sc_wall_node.wake()
sc_breech_node.wake()
sleep_until(passage_done and wall_done and breech_done)
sleep(1)
${DEF}.core_falls()
sleep(3)
${GATE}.open_breech_door()
disable_shroud.finish()`,
    },
    {
      name: `${P}goto_breech`,
      region: "breech",
      short: "investigate the Cabal, deploy the link",
      comment: `the breech. The breech task's squads of bundle 0x9e7d3c02 (breech_d1_squad, both anchors, the first minion; served from the start until slice 8 loads, capture) are placed as the phase starts (ours). Two objectives in the order one run of the live capture shows: investigate_cabal (a volume with its own trigger, active in slice 8) and deploy_link (no trigger of its own). deploy_link is done when a player has used the phase's deploy_link_placement, or after 90 s (open value: ours; its prompt has not been seen in game), bound to the identifier of the objective's listener (ours: read from the row names); the interact zone is placed with it and removed after. That using the placement is what deploys the link is inferred, ours: the placement rows could also be a timed hold on the zone, which the script host cannot read.`,
      objectives: ["investigate_cabal", "deploy_link"],
      encs: [DEF, ASL],
      handles: [GATE],
      decls: [["location", "breech"], ["object", "interact_zone"]],
      instances: [[`${W}_interact`, LINK]],
      userImport: [BIND.line],
      body: `${GATE}.open_breech_door()  # again, for a start at this phase
investigate_cabal.announce()
${DEF}.place_breech()
${DEF}.begin_retreat()
${ASL}.begin_breech()
sleep_until(investigate_cabal.reached())
sleep(3)
investigate_cabal.finish()
${ASL}.begin_assault()
deploy_link.announce()
interact_zone.create()
${LINK}.arm()
sleep_until_timeout(${LINK}.used(), 90)  # open value: ours, the prompt has not been seen in game, so the mission goes on
${LINK}.disarm()
if ${LINK}.used():
    ${LINK}._object.set_device_position(1)  # the recording has no part position for this one
deploy_link.finish()
interact_zone.delete_object()
${ASL}.link_deployed()`,
    },
    {
      name: `${P}secure_breech`,
      region: "breech",
      short: "eliminate the Cabal",
      comment: `securing the breech. One objective, eliminate_cabal (no trigger of its own). The assault bundle's ten Cabal squads (cabal_w1s1..5, cabal_w2s1..5), which one run of the live capture serves to the end of the mission, are placed and the objective is done once they are dead (ours; which squads it counts is not observed). The heavy caches, the dustoff cinematic (lz_dustoff_cinematic) and the breech trigger are not written.`,
      objectives: ["eliminate_cabal"],
      encs: [ASL],
      decls: [["location", "breech"]],
      body: `${ASL}.begin_counterattack()
eliminate_cabal.announce()
sleep_until(${ASL}.assault_cleared())
eliminate_cabal.finish()`,
    },
    {
      name: `${P}outro`,
      region: "breech",
      short: "the end (inferred last)",
      outro: true,
      comment: `the end of the mission. Inferred: the phase row has no objective and no other row; it is placed last (one run of the live capture shows the activity completing after the last objective). The phase waits a short time and completes the activity. The lifetime then ends the game after the results (30 follows the #506 scripts' usage, unverified).`,
      objectives: [],
      body: `sleep(18)  # the 56578 reference notes' waits before the end (6 s and 12 s)
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: DECK,
      id: 0x02a9932b,
      header: `The deck: the bundle 0x02a9932b (no name found for it). Written: only the wall door and the breech door devices.`,
      body(e) {
        e.decl("device", "wall_door_device");
        e.decl("device", "breech_door_device");
        return `def open_deck_doors():
    wall_door_device.set_device_position(1)
    breech_door_device.set_device_position(1)`;
      },
    },
    {
      bundle: GATE,
      id: 0x4612a11e,
      header: `The gate of the core: the bundle 0x4612a11e (no name found for it). Written: only the breech door device (the way from the core to the breech).`,
      body(e) {
        e.decl("device", "breech_door_device");
        return `def close_breech_door():
    breech_door_device.set_device_position(0)

def open_breech_door():
    breech_door_device.set_device_position(1)`;
      },
    },
    {
      bundle: CAVE,
      id: 0x9405a5b0,
      extraDecls: ["player_trigger shroud_trigger", "player_trigger hall_kickoff_trigger", "player_trigger hall_fallback_trigger"],
      header: `The caves: the encounter of phase_touchdown_infiltrate_shroud, in the bundle 0x9405a5b0 (no name found for it). Written (the 56578 reference notes' values and order): the cave and hall squads that come at the shroud trigger, with their tasks, the two lures with their triggers, the lures' devices and the six bridges. Not written: the Taken effect, the other cave, exterior and hall squads, the monitors. Authored from the row names.`,
      body(e) {
        e.decl("objective", "infiltrate_objective");
        e.sq("cave2_h1_squad", "hall1_h1_squad");
        e.obj("hall_lure", "chasm_lure");
        const bridges = [0, 1, 2, 3, 4, 5].map((i) => e.decl("device", `bridge0${i}_device`));
        e.decl("device", "hall_lure_device");
        e.decl("device", "chasm_lure_device");
        const move = (x) => bridges.map((b) => `    ${b}.set_device_position(${x})`).join("\n");
        return `${PRELUDE}

# The cave and hall squads wait for the shroud trigger, each with its task, and the lures stand while the party crosses the hall (lanes of beats, see
# beats.mjs; the 56578 reference notes' values).
def place_caves():
${move(1)}
    cave2_h1_squad.set_objective(infiltrate_objective)
    hall1_h1_squad.set_objective(infiltrate_objective)
    ${beats(e, [["wake", "lane_shroud"], ["wake", "lane_lures"]])}

${lane(e, "lane_shroud", [["trig", "shroud_trigger"], ["place", ["cave2_h1_squad", "0x88697CA4"], ["hall1_h1_squad", "0xC73B9F5D"]]])}

${lane(e, "lane_lures", [
  ["prop", "hall_lure", "create"], ["trig", "hall_kickoff_trigger"], ["prop", "hall_lure_device", 1], ["prop", "chasm_lure", "create"], 2, ["prop", "hall_lure", "delete"],
  ["trig", "hall_fallback_trigger"], ["prop", "chasm_lure_device", 1], 4, ["prop", "chasm_lure", "delete"],
])}`;
      },
    },
    {
      bundle: COURT,
      id: 0x9e35e180,
      header: `The courtyard: the encounter of phase_touchdown_infiltrate_shroud, in the bundle 0x9e35e180 (no name found for it). Written: the three door sentries (the courtyard objective's door sentry task) and the first summoner, served by the capture from the start until slice 8 loads. Not written: the mezzanine, sentry, shard, blight and champion squads, the other summoners, the triggers and the objects. Authored from the row names.`,
      body(e) {
        return `def place_courtyard():
    ${e.P("door_sentry1_squad", "door_sentry2_squad", "door_sentry3_squad", "summoner1_squad")}`;
      },
    },
    {
      bundle: GUARD,
      id: 0x45de78dc,
      header: `The guards: the encounter of phase_touchdown_disable_core, in the bundle 0x45de78dc (no name found for it). Written: guard01_squad, guard02_squad and guard03_squad (the ambient objective's guard-engaged task), served by the capture from the start until slice 8 loads. Not written: the officers, hall and engine guards, the blight and champion squads, the triggers and the Taken effect objects. Authored from the row names.`,
      body(e) {
        return `def place_guards():
    ${e.P("guard01_squad", "guard02_squad", "guard03_squad")}`;
      },
    },
    {
      bundle: DEF,
      id: 0x9e7d3c02,
      extraDecls: ["player_trigger null_trigger", "player_trigger wall_trigger", "player_trigger breech_trigger", `${FLOOR} ring_of_blood_aod_floor`],
      header: `The core's defence: the encounter of phase_touchdown_disable_core and phase_touchdown_goto_breech, in the bundle 0x9e7d3c02 (no name found for it). Written (the 56578 reference notes' values, order and waits): the intro minion, the wall, breech, transept and gateway squads at the three nodes, the core's fall, and the retreat. Not written: the Taken effect, the ring of blood's fences and objects, the core gateway object, the dialogue sequences and the other triggers. Authored from the row names.`,
      body(e) {
        const sqs = ["intro_minion1_squad", "wall_minion1_squad", "wall_minion2_squad", "breech_minion1_squad", "breech_minion3_squad", "breech_anchor1_squad", "breech_anchor2_squad", "breech_summon1_squad", "breech_summon2_squad", "shroud_transept_minion0_squad", "shroud_transept_taken1_squad", "wall_transept_minion0_squad", "wall_transept_taken1_squad", "breech_transept_minion0_squad", "breech_transept_taken1_squad", "null_transept_minion0_squad", "null_transept_taken1_squad", "gateway_minion1_squad", "gateway_anchor1_squad", "transept_h1_squad"];
        e.decl("objective", "defend_objective");
        e.decl("objective", "transept_objective");
        e.sq(...sqs, "breech_d1_squad");
        const S = (...ns) => ns.map((n) => `${n}_squad`);
        const T = (task, ...ns) => ns.map((n) => [`${n}_squad`, task]);
        return `${PRELUDE}

# The core's nodes as lanes of beats (see beats.mjs): squads, tasks, triggers and gaps are the 56578 reference notes' values. ours: the squads are pointed at
# their objective as the core phase starts, and the node triggers are read by the phase.
def begin_core():
    ring_of_blood_aod_floor.raise_floor()
    for sq in ${e.list(sqs.slice(0, 9))}:
        sq.set_objective(defend_objective)
    for sq in ${e.list(sqs.slice(9))}:
        sq.set_objective(transept_objective)
    ${beats(e, [["place", ["intro_minion1_squad", "0xF5B47242"]]])}

def after_view():
    ${beats(e, [["wake", "lane_view"]])}

${lane(e, "lane_view", [1, ["tasks", ["intro_minion1_squad", "0x87B3B833"]]])}

def after_passage():
    ${beats(e, [["wake", "lane_passage"]])}

${lane(e, "lane_passage", [
  15, ["place", ...T("0x8035DEA7", "wall_minion1", "wall_minion2")], 1,
  ["place", ["breech_anchor1_squad", "0xEE61A05E"], ["breech_summon1_squad", "0x5C19FE06"]], 8,
  ["place", ["shroud_transept_minion0_squad", "0x1ACD0C25"], ["wall_transept_minion0_squad", "0x71FFF76C"], ["breech_transept_minion0_squad", "0x9CAB2474"], ["null_transept_minion0_squad", "0x27AD6437"]],
  ["reset", "null_trigger", "wall_trigger", "breech_trigger"], ["wake", "lane_null"], ["wake", "lane_wall"], ["wake", "lane_breech"],
])}

${lane(e, "lane_null", [["trig", "null_trigger"], 1, ["place", ["null_transept_taken1_squad", "0x01C718D9"]], 3, ["tasks", ["null_transept_minion0_squad", "0x01C718D9"]]])}

${lane(e, "lane_wall", [["trig", "wall_trigger"], 1, ["place", ["wall_transept_taken1_squad", "0x2C13E609"]], 3, ["tasks", ["breech_anchor1_squad", "0x23E66702"]]])}

${lane(e, "lane_breech", [["trig", "breech_trigger"], 1, ["place", ["breech_transept_taken1_squad", "0xC7CF30D1"]]])}

def after_breech_node():
    ${beats(e, [["wake", "lane_node"]])}

${lane(e, "lane_node", [
  3, ["place", ["shroud_transept_taken1_squad", "0x802903C0"]], 3, ["place", ["gateway_anchor1_squad", "0x3FD4E60E"]], 2, ["place", ["gateway_minion1_squad", "0x3FD4E60E"]], 7,
  ["place", ["breech_anchor2_squad", "0xEE61A05E"], ["breech_summon2_squad", "0x5C19FE06"]], 2, ["tasks", ["breech_anchor2_squad", "0x23E66702"]], 6,
  ["tasks", ["breech_anchor1_squad", "0xEE61A05E"], ["breech_anchor2_squad", "0xEE61A05E"]], 2, ["place", ["breech_minion1_squad", "0x31570B4C"]], 2,
  ["place", ["breech_minion3_squad", "0x31570B4C"]],
])}

def core_falls():
    ${beats(e, [2, ["tasks", ["gateway_minion1_squad", "0x5A26612F"], ["gateway_anchor1_squad", "0x5A26612F"]]])}

# the retreat: a squad comes 6 s into the breech phase, then the transept squads all fall back
def begin_retreat():
    ${beats(e, [["wake", "lane_retreat"]])}

${lane(e, "lane_retreat", [
  6, ["place", ["transept_h1_squad", "0xC1615B2C"]], 4,
  ["tasks", ...T("0x1AA01489", "wall_transept_minion0", "wall_transept_taken1", "breech_transept_minion0", "breech_transept_taken1", "null_transept_minion0")],
])}

def place_breech():
    pass`;
      },
    },
    {
      bundle: ASL,
      id: 0x0c6ea3a4,
      header: `The assault: the encounter of phase_touchdown_goto_breech and phase_touchdown_secure_breech, in the bundle 0x0c6ea3a4 (no name found for it). Written (the 56578 reference notes' values, order and waits): the Cabal and Hive squads of the breech, the assault, the link's flag, the counterattack with the goliath and the stern door. Not written: the cutters and the goliath's pilots, the kickoff and approach triggers, the dustoff cinematic and the heavy caches. Authored from the row names.`,
      body(e) {
        e.bools.push("assault_done = false");
        const cabal = ["cabal_w1s1_squad", "cabal_w1s2_squad", "cabal_w1s3_squad", "cabal_w1s4_squad", "cabal_w2s1_squad", "cabal_w2s2_squad", "cabal_w2s3_squad", "cabal_w2s4_squad"];
        const hive = ["hive_intro_squad", "hive_w1s1_squad", "hive_w1s2_squad", "hive_w2s1_squad", "hive_w3s2_squad", "hive_w3s3_squad", "hive_w3s4_squad"];
        e.decl("objective", "assault_objective");
        e.sq(...cabal, ...hive, "goliath_squad");
        e.obj("door_stern", "flag", "playership_target");
        const T = (task, ...ns) => ns.map((n) => [n, task]);
        return `${PRELUDE}

# The breech's squads as lanes of beats (see beats.mjs): tasks, gaps and the order are the 56578 reference notes' values. ours: every squad is pointed at the
# assault's objective here, and the cutters' flight, the goliath's own entry and the heavy caches are not written.
def begin_breech():
    for sq in ${e.list([...cabal, ...hive, "goliath_squad"])}:
        sq.set_objective(assault_objective)
    ${beats(e, [
      ["prop", "door_stern", "create"], ["prop", "door_stern", 0.4],
      ["place", ...T("0x44E90289", "hive_intro_squad", "hive_w1s1_squad", "hive_w1s2_squad"), ...T("0xE5135CA6", "cabal_w1s1_squad", "cabal_w1s2_squad", "cabal_w1s3_squad"), ["cabal_w1s4_squad", "0xF420502A"]],
    ])}

def begin_assault():
    ${beats(e, [["tasks", ...T("0x091F7F8C", "hive_intro_squad", "hive_w1s1_squad", "hive_w1s2_squad"), ...T("0x5AAD454A", "cabal_w1s1_squad", "cabal_w1s2_squad", "cabal_w1s3_squad")]])}

def link_deployed():
    ${beats(e, [["wake", "lane_flag"]])}

${lane(e, "lane_flag", [1, ["prop", "flag", "create"], 4, ["place", ["hive_w2s1_squad", "0xF42F359B"]]])}

# the counterattack: the first squads change task, the goliath comes in as the stern door opens, then the second Cabal wave, the playership's marker comes and
# goes, and the Hive's third wave arrives; the objective is done when the goliath is dead
def begin_counterattack():
    ${beats(e, [["wake", "lane_counter"]])}

${lane(e, "lane_counter", [
  ["tasks", ...T("0xFAAE66F7", "hive_w1s1_squad", "hive_w1s2_squad"), ...T("0xD09F3EB8", "cabal_w1s1_squad", "cabal_w1s2_squad", "cabal_w1s3_squad")],
  ["place", ["goliath_squad", "0x56BE3A40"]], ["prop", "door_stern", 1], 1,
  ["place", ...T("0xD09F3EB8", "cabal_w2s1_squad", "cabal_w2s2_squad", "cabal_w2s3_squad")], 8,
  ["prop", "playership_target", "create"], 5, ["prop", "playership_target", "delete"], 14,
  ["place", ["hive_w3s3_squad", "0x574867BF"], ["hive_w3s4_squad", "0x574867BF"], ["cabal_w2s4_squad", "0xF420502A"]], 19,
  ["place", ["hive_w3s2_squad", "0xFAAE66F7"]], 1, ["tasks", ["hive_w3s4_squad", "0xC6E18C7D"]],
  ["down", "goliath_squad"], ["flag", "assault_done"],
])}

def assault_cleared():
    return assault_done`;
      },
    },
  ],
};


if (process.argv[1]?.endsWith("dreadnaught.mjs")) console.log(JSON.stringify(build(spec)));
