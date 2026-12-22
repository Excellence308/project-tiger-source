// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY, build } from "../strike-gen/build.mjs";
import { HDR, comment } from "../strike-gen/lib.mjs";
import { INTERACT_CLASS, listenerBind } from "./common.mjs";

// The Fallen's choreography as tables (ours). A beat is a number (seconds to wait) or ["tasks", [squad, hash]...] (retask), ["bring", [squad, hash]...]
// (task, then place together), ["place", squad...], ["entry", trigger] (a wait for the party at a trigger; no cap, the squads must not come with nobody there), ["down", squad...] (the squads were reported alive and have fallen: the encounter's squad-wait pattern), ["raw", text]. The hashes, the
// gaps and the trigger-to-squad relations are the 56578 reference script's; its squads that get no task there (the pipe room's first pair) get none here.
const beats = (e, list) => list.map((b) => {
  if (typeof b === "number") return `sleep(${b})`;
  const [kind, ...a] = b;
  const set = () => a.map(([sq, h]) => `${sq}.set_task("${h}")`).join("\n    ");
  switch (kind) {
    case "tasks": return set();
    case "bring": return `${set()}\n    ${e.P(...a.map(([sq]) => sq))}`;
    case "place": return e.P(...a);
    case "entry": return `sleep_until(${a[0]}.is_triggered())`;
    case "down": return `sleep_until(${e.D(...a)})`;
    case "raw": return a[0];
    default: throw new Error(kind);
  }
}).join("\n    ");

export const W = "act_cosmo_m2_dome_c";
const P = "cosmo_m2_phase";
const DOME = "enc_dome_c_m2";
// No name was found for these three bundles: each is a file named for its group id (ours).
const TANK = "bundle_51f665ba";
const ROAD = "bundle_6071a5f0";
const SEA = "bundle_96268dc5";
const AMBIENT = "bundle_a2f66e1a";

// The o4b placement has an object and no filter row of its own (bundle row obj_placement_m2_o4b._object): the Fallen tap the player
// destroys. The 56578 reference ends obj_m2_o4b on the destructible objective's completion, so ours waits on the object's destruction,
// not on a use (a destroyed tap is never "used"; the host also has no encoding for that interactable).
const INTERACT_PLAIN = `${HDR.trim()}
#
# es\\${W}\\${W}_interact_plain.esu
#
${comment(`A world object the player destroys, as the bundle keeps it when it has no filter row (row <name>._object). Used by the o4b placement (the Fallen tap). Our name for the class.`)}

object _object

def arm():
    _object.create()

def destroyed():
    return not _object.is_alive()
`;

// Both placements carry an import identifier of their own in the export, the same as their objective's listener (checked here, and this
// throws if not), so no listener binding is written.
listenerBind(W, W, `${P}00_delta_n`, "obj_placement_m2_o1", "obj_m2_o1", 0xa2f66e1a);
listenerBind(W, W, `${P}02_dome_c`, "obj_placement_m2_o3a", "obj_m2_o3", DOME);

export const spec = {
  world: W,
  phaseBundle: W,
  start: ["delta_s", `${P}00_delta_n`],
  pad: 28,
  extraClasses: [
    [`${W}_interact`, INTERACT_CLASS(W, "Used by the o1 and o3a placements.", { disarm: true })],
    [`${W}_interact_plain`, INTERACT_PLAIN],
  ],
  encountersComment: `The encounters are the mission's own bundles. One has a name (the FNV-1 of the file name is the bundle's group id; the name was recovered by hashing candidates against the export's group ids, see the README); the road and dry sea bundles have none and are files named for their group id. The sequence bundle (0x82945a01) is not written.`,
  rootComment: `The Warmind (world ${W}; activity 170 and the activities that name the same world). The root starts nothing of its own: it declares the five phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export; the start slice, the objective order and the slice sequence come from one run of the live capture (Xbox 360, build 51539) of this same world (provenance label capture); every phase row carries an objective in that run's order, and the last one (${P}04_dome_c) ends the mission by our choice; the flow inside a phase is read from row names and is ours or inferred wherever it says so. It is not Bungie's script (see the README beside the scripts). The bundle lists the phases in no order. The mission's dialogue and music sequences, its cinematics and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: delta_n is slice set 48, delta_s 56, dome_c 72, dry_sea 88). One run of the live capture (Xbox 360, build 51539; label capture) shows the party start in slice 56 (the activity table's start) and move 56, 48, 88, 72. The first phase plays in the start slice, the dry sea phase in dry_sea (88) and the later three in dome_c (72), the slices their names carry; the second phase's two objectives are active in 48 and then 88, and the third objective is announced again after 72 is entered. The capture is of one run: it gives the order and the slices, not timings, and no timing is taken from it.`,
  sliceNote: "# slices: one run of the live capture (Xbox 360, build 51539); test targets, not constants",
  phases: [
    {
      name: `${P}00_delta_n`,
      region: "delta_s",
      short: "delta north (the start)",
      comment: `the start, so once the party is ready the activity goes live here. One objective, obj_m2_o1 (no trigger of its own), active from the start slice 56 and done once a player has used the vehicle grid's placement (obj_placement_m2_o1, in the shared public bundle 0xa2f66e1a) or is in the phase's monitor volume pm_delta_n, whichever comes first. The area fallback is ours, kept so the mission cannot stall while the grid prompt is unverified in game. Arming that placement is inferred: the original mission script declares the objective and the placement against one flag but does not itself begin the objective or arm the placement, and the capture never moves this objective.  The tank and road bundles are served by the capture from the start until slice 72 is entered; the script places their squads as the objective starts (ours; whether they must die is not observed). Once the grid is used (or the area reached) the script clears the grid's flag (disarm), so the prompt's scan ends.`,
      objectives: ["obj_m2_o1"],
      monitors: ["pm_delta_n"],
      decls: [["location", "delta_n"]],
      encs: [AMBIENT, TANK, ROAD],
      body: `${READY}
obj_m2_o1.announce()
${AMBIENT}.arm_grid()
${TANK}.place_tank()
${ROAD}.place_road()
sleep_until(${AMBIENT}.grid_used() or pm_delta_n.test_any_inside())
${AMBIENT}.disarm_grid()
obj_m2_o1.finish()`,
    },
    {
      name: `${P}01_dry_sea`,
      region: "dry_sea",
      short: "the dry sea, the antennas",
      comment: `the dry sea. Two objectives in the order one run of the live capture shows them: obj_m2_o2a (a volume with its own trigger, active in 48 and then 88) and obj_m2_o2b (no trigger of its own, active in 48 and then 88). The two antenna cages of the dry sea bundle (o_m02_antenna1_cage, o_m02_antenna2_cage) are created as obj_m2_o2b starts (ours); what completes it is not observed: it ends 70 s after it starts, the 56578 reference script's timing. The phase's monitor pm_dry_sea is declared; its volume tv_obj_m2_o2b and its placement objects (obj_m2_o2b._objects) are not written.`,
      objectives: ["obj_m2_o2a", "obj_m2_o2b"],
      monitors: ["pm_dry_sea"],
      decls: [["location", "dry_sea"]],
      encs: [SEA],
      body: `obj_m2_o2a.announce()
sleep_until(obj_m2_o2a.reached())
obj_m2_o2a.finish()
obj_m2_o2b.announce()
${SEA}.place_cages()
sleep(69.6)  # the 56578 reference script's timing: the objective ends 70 s after it starts
sleep(0.4)  # the 56578 reference script's timing
obj_m2_o2b.finish()`,
    },
    {
      name: `${P}02_dome_c`,
      region: "dome_c",
      short: "the pipe room, the guards",
      comment: `the dome, the first objective, obj_m2_o3 (no trigger of its own; its phase-side object is not written). The encounter's first placement (obj_placement_m2_o3a, an object with an interactable) is armed, the pipe room and guard squads are placed in the order one run of the live capture serves them, and the objective is done once the placement has been used (ours: what completes it is not observed); the script then clears the placement's flag (disarm), so the scan ends.`,
      objectives: ["obj_m2_o3"],
      encs: [DOME],
      body: `obj_m2_o3.announce()
${DOME}.begin_pipe_room()
sleep_until(${DOME}.o3a_used())
${DOME}.disarm_o3a()
obj_m2_o3.finish()`,
    },
    {
      name: `${P}03_dome_c`,
      region: "dome_c",
      short: "the first waves",
      comment: `the first waves. One objective, obj_m2_o4a (no trigger of its own; the phase's volume tv_obj_m2_04a and action point ap_m2_o4a are not written): the three Fallen waves of the encounter, in the order one run of the live capture serves them (the first wave with this objective), and the objective is done once they are dead (ours: nothing observed says what completes it). The phase's location row (dome_c) is declared.`,
      objectives: ["obj_m2_o4a"],
      decls: [["location", "dome_c"]],
      encs: [DOME],
      body: `obj_m2_o4a.announce()
${DOME}.begin_waves()
sleep_until(${DOME}.waves_cleared())
obj_m2_o4a.finish()`,
    },
    {
      name: `${P}04_dome_c`,
      region: "dome_c",
      short: "the placement, the end",
      outro: true,
      comment: `the last objective, obj_m2_o4b (no trigger of its own; the phase's volume tv_obj_m2_04b is not written): the encounter's second placement (obj_placement_m2_o4b, an object with an interactable) is armed and the objective is done once it has been destroyed, or 30 s after the objective starts (ours). The mission then ends, by our choice (nothing observed says how it ends): the lifetime ends the game after the results (30 follows the #506 scripts' usage, unverified; the restored scripts were not read for this folder).`,
      objectives: ["obj_m2_o4b"],
      encs: [DOME],
      body: `obj_m2_o4b.announce()
${DOME}.arm_o4b()
sleep_until_timeout(${DOME}.o4b_destroyed(), 30)  # shortcut: a stand-in of ours, until object destruction is reported
sleep(0.4)  # the 56578 reference script's timing
obj_m2_o4b.finish()
sleep(1.2)  # the 56578 reference script's timing
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: AMBIENT,
      id: 0xa2f66e1a,
      header: `The shared public bundle 0xa2f66e1a (no name found for it; the public Earth activities listed in the public bubbles fixture, bubbles.tsv, name it as a shared group, and it is not in this mission's phase bundle). Written: the vehicle grid's placement (obj_placement_m2_o1, an object with an interactable and a filter), armed as obj_m2_o1 starts and used to end that objective (or the area fallback, ours, ends it first). That arming is inferred: the original mission script declares the placement but does not arm it. Not written: the Sparrow pod cage (o_sparrow_pod_cage, which the original script never uses), what using the grid does in the world, and the rest of the bundle. Authored from the row names.`,
      extraDecls: [`${W}_interact obj_placement_m2_o1`],
      body() {
        return `def arm_grid():
    obj_placement_m2_o1.arm()

def grid_used():
    return obj_placement_m2_o1.used()

# the flag goes once the grid is used or the party has reached the volume (it is only raised by arm_grid)
def disarm_grid():
    obj_placement_m2_o1.disarm()`;
      },
    },
    {
      bundle: DOME,
      header: `The dome's Fallen: the bundle ${DOME} (slice set 72), served by one run of the live capture once slice 72 is entered. Written, in the order that run serves them: the first placement (obj_placement_m2_o3a), the pipe room squads (sq_fallen_piperoom01a and b, then the basement door o_basement_door01, created 1.3 s after both 01a and 01b are dead (the reference waits for 01b alone; ours is the pair) with device position 1, 3 s before the next pair (the 56578 reference script's value and timings); sq_fallen_piperoom02a and b, then the reinforcement sq_fallen_piperoom_reinf01), the guards (sq_fallen_guards01 with the early wave 2 squads sq_t2_fallen_wave02a, sq_t2_fallen_wave02b and sq_fallen_wave02c to e and wave 3 squad sq_fallen_wave03c, then sq_fallen_guards02a to d), the waves (sq_fallen_wave01a to c; sq_fallen_wave02a and b; sq_fallen_wave03a and b) and the second placement (obj_placement_m2_o4b). Which objective each belongs to is ours; the group order is capture. How the early wave 2 squads of the capture map to the rows is read from the row names (the tier-2 rows are only a and b). The first placement's console (obj_placement_m2_o3a) goes to device position 1 13.3 s after the last wave's squads (sq_fallen_wave03a and b) are dead (the 56578 reference script's value and timing; the squads it tracks are ours to match). Not written: the other tier-2 squads, the stairs ambush squad, the spawn monitors and triggers (pm_*, pt_*), the wave announce sequence and action points, the squad groups, the firing areas and what places any of them (trigger firing is never on the wire).`,
      extraDecls: [`${W}_interact obj_placement_m2_o3a`, `${W}_interact_plain obj_placement_m2_o4b`],
      body(e) {
        e.bools.push("pipe_done = false", "waves_done = false");
        e.obj("o_basement_door01");
        e.trig("pt_fallen_guards_spawn01", "pt_fallen_guards_spawn02");
        e.decl("sequence", "seq_fallen_wave_announce");
        e.decl("objective", "obj_fallen_dome_c_m2_piperoom");
        e.decl("objective", "obj_fallen_dome_c_m2_guards");
        const pipe = e.rows.rows.filter((r) => r.typeId === 1 && /^sq_fallen_piperoom/.test(r.name) && !r.name.startsWith("sq_t2_")).map((r) => r.name);
        const guards = e.rows.rows.filter((r) => r.typeId === 1 && (/^sq_fallen_(guards|wave)/.test(r.name) || /^sq_t2_fallen_wave02[ab]$/.test(r.name))).map((r) => r.name);
        e.sq(...pipe, ...guards);
        return `# The pipe room's squads are pointed at the pipe-room objective and the guards and waves at the guards objective, and each squad that moves is
# tasked before it is placed or moved on (a placed squad without a task stands where it spawned). The pipe room and the guards are one script
# and the waves another, each walking a table in the generator. The live capture places sq_t2_fallen_wave02a and b with the second-wave squads, so they are placed there. The reference script never names them: inferred (ours), the tier-2 twin of wave02a follows wave02a's tasks. The reference gives wave02b, its twin and wave03c no task either; untasked, they stayed in their spawn rooms and the final fight never ended (seen on our servers, 21 Dec), so ours sends wave02b and its twin to wave 2's root task and wave03c to wave 3's.
def begin_pipe_room():
    obj_placement_m2_o3a.arm()
    for sq in [${pipe.join(", ")}]:
        sq.set_objective(obj_fallen_dome_c_m2_piperoom)
    for sq in [${guards.join(", ")}]:
        sq.set_objective(obj_fallen_dome_c_m2_guards)
    run_pipe_room.wake()
    sc_guards_trigger01.wake()
    sc_guards_trigger02.wake()
    sc_guards.wake()

def o3a_used():
    return obj_placement_m2_o3a.used()

def disarm_o3a():
    obj_placement_m2_o3a.disarm()

script run_pipe_room():
    ${beats(e, [
      ["place", "sq_fallen_piperoom01a", "sq_fallen_piperoom01b"], ["down", "sq_fallen_piperoom01b"],
      ["tasks", ["sq_fallen_piperoom01a", "0x2B7C851E"], ["sq_fallen_piperoom01b", "0x2B7C851E"]], 1.3,
    ])}
    o_basement_door01.create()
    o_basement_door01.set_device_position(1)
    ${beats(e, [
      3, ["bring", ["sq_fallen_piperoom02a", "0x8F0587D9"], ["sq_fallen_piperoom02b", "0x2B7C851E"]],
      ["down", "sq_fallen_piperoom02a"], ["bring", ["sq_fallen_piperoom_reinf01", "0xA422EB12"]], 5.3, ["tasks", ["sq_fallen_piperoom_reinf01", "0x2B7C851D"]],
      ["place", "sq_t2_fallen_wave02a", "sq_t2_fallen_wave02b", "sq_fallen_wave02c", "sq_fallen_wave02d", "sq_fallen_wave02e", "sq_fallen_wave03c"],
    ])}

# the guards' hall wakes as the party reaches each trigger, whatever the pipe room is doing
script sc_guards_trigger01():
    ${beats(e, [["entry", "pt_fallen_guards_spawn01"], ["bring", ["sq_fallen_guards01", "0x2B7C8518"]]])}

script sc_guards_trigger02():
    ${beats(e, [
      ["entry", "pt_fallen_guards_spawn02"], ["bring", ["sq_fallen_guards02a", "0x8F0587DD"], ["sq_fallen_guards02b", "0x8F0587DD"]], 0.5, ["bring", ["sq_fallen_guards02c", "0x8F0587DD"]],
      0.8, ["bring", ["sq_fallen_guards02d", "0x8F0587DD"]],
    ])}

# the first group charges once the last of the hall is in
script sc_guards():
    sleep_until(sq_fallen_guards02d.alive_count() > 0)
    ${beats(e, [
      1, ["tasks", ["sq_fallen_guards01", "0x92058C9E"]],
      ["down", "sq_fallen_guards02b"], 8.9, ["raw", "seq_fallen_wave_announce.start()"],
    ])}
    pipe_done = true

def begin_waves():
    run_waves.wake()

script run_waves():
    ${beats(e, [
      ["place", "sq_fallen_wave01a", "sq_fallen_wave01b", "sq_fallen_wave01c", "sq_fallen_wave02a", "sq_fallen_wave02b"],
      ["down", "sq_fallen_wave01a"], 0.7,
      ["tasks", ["sq_fallen_wave01a", "0x043EEF51"], ["sq_fallen_wave01b", "0x043EEF51"], ["sq_fallen_wave01c", "0x043EEF51"]], 4.5,
      ["tasks", ["sq_fallen_wave01a", "0x043EEF52"], ["sq_fallen_wave01b", "0x043EEF52"], ["sq_fallen_wave01c", "0x043EEF52"]], 1.8,
      ["tasks", ["sq_fallen_wave02a", "0x043EEF53"], ["sq_t2_fallen_wave02a", "0x043EEF53"]], 6.1, ["tasks", ["sq_fallen_wave02c", "0xB4CD5448"]], 2.7, ["tasks", ["sq_fallen_wave02a", "0x52670312"], ["sq_t2_fallen_wave02a", "0x52670312"], ["sq_fallen_wave02b", "0x52670312"], ["sq_t2_fallen_wave02b", "0x52670312"]],
      0.2, ["tasks", ["sq_fallen_wave02d", "0xB4CD5448"]], 0.3, ["tasks", ["sq_fallen_wave02a", "0x92058C93"], ["sq_t2_fallen_wave02a", "0x92058C93"]], 2.8, ["tasks", ["sq_fallen_wave02e", "0xB4CD5448"]],
      ["down", "sq_fallen_wave02b"], 0.9, ["bring", ["sq_fallen_wave03a", "0x91058B21"]], 2.7, ["bring", ["sq_fallen_wave03b", "0x2C9B98FD"]], ["tasks", ["sq_fallen_wave03c", "0x2C9B98FD"]],
      ["down", "sq_fallen_wave03a"], ["tasks", ["sq_fallen_wave03a", "0x91058B27"], ["sq_fallen_wave03b", "0x91058B27"]],
      ["down", "sq_fallen_wave03b"],
    ])}
    waves_done = true
    sleep(13.3)  # the 56578 reference script's timing, from the last wave's death; objectives do not wait for it
    obj_placement_m2_o3a._object.set_device_position(1)

def waves_cleared():
    return waves_done

def arm_o4b():
    obj_placement_m2_o4b.arm()

def o4b_destroyed():
    return obj_placement_m2_o4b.destroyed()`;
      },
    },
    {
      bundle: TANK,
      id: 0x51f665ba,
      header: `The road's tank: in the bundle 0x51f665ba (no name found for it), served by one run of the live capture from the start until slice 72 is entered. Written: the tank (sq_tank) and the dropship tank (sq_dropship_tank). Not written: the ambient squad prefabs (amb_smpl_*, each a squad, an objective, a monitor and a volume), the skiff passenger, the placed object and its filter. Authored from the row names.`,
      body(e) {
        return `def place_tank():
    ${e.P("sq_tank", "sq_dropship_tank")}`;
      },
    },
    {
      bundle: ROAD,
      id: 0x6071a5f0,
      header: `The road's Fallen and Hive: in the bundle 0x6071a5f0 (no name found for it), served by one run of the live capture from the start until slice 72 is entered. Written: the Fallen and Hive road squads (sq_fallen_road01, sq_hive_road01), the Hive sea surface squads (sq_hive_sea_surface01 to 03) and the first three sea cave squads (sq_hive_sea_cave01 to 03). Not written: the fourth cave squad and the exploratory squad, which that run does not serve, the small cave ambient, the shore door device and the monitors. Authored from the row names.`,
      body(e) {
        return `def place_road():
    ${e.P("sq_fallen_road01", "sq_hive_road01", /^sq_hive_sea_surface0[1-3]$/, /^sq_hive_sea_cave0[1-3]$/)}`;
      },
    },
    {
      bundle: SEA,
      id: 0x96268dc5,
      header: `The dry sea: in the bundle 0x96268dc5 (no name found for it; the capture serves it from an area host, and the bundle is in this world's export). Written: the two antenna cages (o_m02_antenna1_cage, o_m02_antenna2_cage), created as obj_m2_o2b starts (ours). Not written: the o2b placement (obj_m2_o2b_placement, its objects and filters) and the rest of the bundle, which the capture does not tie to this mission's phases. Authored from the row names.`,
      body(e) {
        e.obj("o_m02_antenna1_cage", "o_m02_antenna2_cage");
        return `def place_cages():
    o_m02_antenna1_cage.create()
    o_m02_antenna2_cage.create()`;
      },
    },
  ],
};

if (process.argv[1]?.endsWith("warmind.mjs")) console.log(JSON.stringify(build(spec)));
