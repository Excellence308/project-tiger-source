// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY } from "../strike-gen/build.mjs";
import { buildBatch7 } from "./batch7_common.mjs";
import { arr, flow } from "./ref_flow.mjs";

export const W = "mission_pursuit";
// The regions are slice sets' own names (baby_dock 8, dock 48, thieves_den 184). No name was found for the mission's three encounter
// bundles: each is a file named for its group id (ours).
const START = "baby_dock";
const POOL = "bundle_6d57825c";
const CLIFF = "bundle_53a9d3d7";
const DEN = "bundle_a4930efa";

const MAIN = "main_objective";
const G = (o) => `${o}.announce()\nsleep_until(${o}.reached())\n${o}.finish()`;

export const spec = {
  world: W,
  phaseBundle: W,
  start: [START, "phase_baby_dock_main"],
  pad: 24,
  encountersComment: `The encounters are the mission's own bundles; none has a name found, so each is a file named for its group id. Which phase and objective a squad belongs to is ours; that one run of the live capture serves it, and in which order, is capture (see the README). The bundles of the slices that run does not visit are not used.`,
  rootComment: `A Kell Rising (world ${W}; activity 214 and the activities that name the same world). The root starts nothing of its own: it declares the five phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export; the start slice, the objective order and the slice sequence come from one run of the live capture (Xbox 360, build 51539) of this same world (provenance label capture); the flow inside a phase is read from row names and is ours or inferred wherever it says so. It is not Bungie's script (see the README beside the scripts). The bundle lists the phases in no order; the order here is the one that run shows the phases' objectives in, and the last phase (thieves_den_end) is inferred. The mission's dialogue and music sequences, its cinematics and checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: baby_dock is slice set 8, dock 48 and thieves_den 184). One run of the live capture (Xbox 360, build 51539; label capture) shows the party start in slice 8 and move 8, 48, 184. A phase's region here is the slice its first objective is served in: the first two phases in baby_dock, the ledge phase in dock and the last two in thieves_den. The capture is of one run: it gives the order and the slices, not timings, and no timing is taken from it.`,
  sliceNote: "# slices: one run of the live capture (Xbox 360, build 51539); test targets, not constants",
  phases: [
    {
      name: "phase_baby_dock_main",
      region: START,
      short: "pike, pool, kill the tank (the start)",
      comment: `the start, so once the party is ready the activity goes live here. Three objectives in the order one run of the live capture shows them, all active in the start slice: pike_trigger_volume_objective and pool_trigger_volume_objective (goto objectives: each is done once its own trigger has fired; trigger firing is never on the wire) and kill_tank_generic_objective. The baby dock's bundle (${POOL}, served on the entry to slice 8) holds the fight: the squads in the order that run shows them change (the pool skiff, the two first-wave Dreg pairs, the two second-wave Shank pairs, the deck servitor and the two deck Shanks) are placed one step at a time as the kill-tank objective starts, each step once the one before is dead (ours: that the steps are sequential, and that this is what the objective counts, is not observed; the spider tank squad, the tunnel Dregs and the third pool wave never change in that run and are not written). The phase's other rows (the dialogue and music sequences, the block, tank, cove and baby-exit volumes, the nav points) are not written.`,
      objectives: ["pike_trigger_volume_objective", "pool_trigger_volume_objective", "kill_tank_generic_objective"],
      encs: [POOL],
      body: `${READY}
${G("pike_trigger_volume_objective")}
${G("pool_trigger_volume_objective")}
kill_tank_generic_objective.announce()
${POOL}.begin_pool()
sleep_until(${POOL}.is_tank_done())
kill_tank_generic_objective.finish()`,
    },
    {
      name: "phase_dock_main",
      region: START,
      short: "Skolas, the summit",
      comment: `the dock. Four objectives: the Skolas goto, damage Skolas, the summit goto and kill the summit. The phase makes its fallen door shut (device position 0) and starts the dock table of the cliff bundle (${CLIFF}); reaching Skolas opens the door (position 1) and starts the chase table, and once Skolas is counted as gone the summit objectives follow; kill-summit ends when the summit's captain is dead, which takes the laser web down. The Ghost's lines, the music and Skolas's performances are not written (the performance rows are declared only). Skolas counts as gone once his flee trigger fires or he is dead.`,
      objectives: ["skolas_trigger_volume_objective", "damage_skolas_generic_objective", "summit_trigger_volume_objective", "kill_summit_generic_objective"],
      decls: [["object", "fallen_door_object"]],
      encs: [CLIFF],
      body: `fallen_door_object.create()
${CLIFF}.begin_dock()
skolas_trigger_volume_objective.announce()
sleep_until(skolas_trigger_volume_objective.reached())
skolas_trigger_volume_objective.finish()
fallen_door_object.set_device_position(1)
damage_skolas_generic_objective.announce()
${CLIFF}.begin_skolas()
sleep_until(${CLIFF}.is_skolas_fled())
damage_skolas_generic_objective.finish()
${G("summit_trigger_volume_objective")}
kill_summit_generic_objective.announce()
sleep_until(${CLIFF}.is_summit_cleared())
kill_summit_generic_objective.finish()`,
    },
    {
      name: "phase_thieves_den_main",
      region: "dock",
      short: "the ledge, Skolas flees",
      comment: `the ledge. One objective, ledge_trigger_volume_objective (a goto), active in slice 48 and then 184. The den's bundle (${DEN}, served on the entry to slice 184) holds the ledge squads, in the order that run shows them: Skolas's squad, the ledge skiff and the first ledge Dreg. They are placed once the bundle's intro-spawn trigger has fired (inferred from the row name); the phase waits for the skiff and the Dreg to be dead (ours), then for the bundle's ledge trigger and Skolas's flee trigger (inferred from the row names; trigger firing is never on the wire). Skolas's squad is not waited on: Skolas flees (inferred from the trigger's name). The flee performance and the skiff's entry and exit points are not written.`,
      objectives: ["ledge_trigger_volume_objective"],
      encs: [DEN],
      body: `${DEN}.begin_den()
${G("ledge_trigger_volume_objective")}
`,
    },
    {
      name: "phase_thieves_den_boss",
      region: "thieves_den",
      short: "kill the mesa, kill the pit",
      comment: `the den. Two objectives, kill_mesa_generic_objective and kill_pit_generic_objective. One run of the live capture shows both active together in slice 184 and both staying active until the activity completes, the mesa first; here they run one after the other (sequential, in that order: ours; the overlap is not written). The den's bundle holds their squads. The mesa objective places the mesa captain and the two mesa Dregs and is done once they are dead (ours). The pit objective places the pit's three waves in the order that run shows them (the sniper, Dreg, Vandal and captain squads; then the exploder Shanks, the stealth Vandal and the servitor; then the turret Shanks, the major Vandals and the spear captain), each wave once the one before is dead (ours). In that run the pit's squads change before the mesa's; here the mesa's come first, following the objective order (open: which squads each objective counts is ours). The den trigger volume of the phase and its nav points are not written.`,
      objectives: ["kill_mesa_generic_objective", "kill_pit_generic_objective"],
      encs: [DEN],
      body: `kill_mesa_generic_objective.announce()
sleep_until(${DEN}.is_mesa_cleared())
kill_mesa_generic_objective.finish()
kill_pit_generic_objective.announce()
sleep_until(${DEN}.is_pit_cleared())
kill_pit_generic_objective.finish()`,
    },
    {
      name: "phase_thieves_den_end",
      region: "thieves_den",
      short: "the end (inferred last)",
      outro: true,
      comment: `the end of the mission. Inferred: the phase row has no objective and no other row, and nothing observable says what it does; it is placed last because its name says so. It waits five seconds and completes the activity. The lifetime then ends the game after the results (30 follows the #506 scripts' usage, unverified).`,
      objectives: [],
      body: `sleep(5)
set_activity_complete()`,
    },
  ],
  encounters: [
    {
      bundle: POOL,
      id: 0x6d57825c,
      header: `The baby dock: the bundle 0x6d57825c (slice set 8; no name found for it). begin_pool() runs two lanes from one table: the standing squads (tunnel dregs, the deck's servitor and turret shanks, the spider tank) and the two skiff runs at the pool (the skiff squad is placed, its flight is not written). The phase is done once the spider tank is dead. Not written: the deck's change of task when a turret pack loses a shank. The second-wave shank squads of one run of the live capture are not placed.`,
      body(e) {
        e.decl("objective", MAIN);
        const w1 = arr(e, "pool_wave1_dreg_squads");
        const vandals = arr(e, "pool_wave3_vandal_squads");
        const captains = arr(e, "pool_wave3_captain_squads");
        e.sq("pool_spider_tank_squad", "deck_servitor_major_squads", "pool_skiff_squad");
        return flow(e, {
          entry: "begin_pool",
          objective: MAIN,
          lanes: [
            [{ put: arr(e, "tunnel_dreg_squads"), task: "tunnel_dreg_task" }, { put: ["pool_spider_tank_squad"], task: "pool_spider_tank_task" },
              { put: ["deck_servitor_major_squads[0]"], task: 0xE94F0FDF }, { put: arr(e, "deck_shank_shock_turret_squads"), task: "deck_shank_shock_turret_task" },
              { dead: ["pool_spider_tank_squad"] }, { mark: "tank_done" }],
            [9, { put: ["pool_skiff_squad"], task: null }, 6, { put: w1.slice(0, 2), task: "pool_wave1_dreg_task" }, 5, { put: w1.slice(2), task: "pool_wave1_dreg_task" },
              5, 5.6, 6.3, { put: vandals.slice(0, 2), task: "pool_wave3_vandal_task" }, 3.9, { put: vandals.slice(2), task: "pool_wave3_vandal_task" }, 4.3, { put: [captains[1]], task: "pool_wave3_captain_task" }],
          ],
        });
      },
    },
    {
      bundle: CLIFF,
      id: 0x53a9d3d7,
      header: `The cliff: the bundle 0x53a9d3d7 (slice set 48; no name found for it). begin_dock() puts Skolas, the flat's dregs, the cliff snipers and the summit's vandals and captain on their tasks, makes the laser web and takes it down once the summit's captain is dead; the exploder volume and the skiff volume each have a lane of their own. The flee trigger is armed there too, so a party that crosses it early still counts. begin_skolas() is the chase: the pushers go, and once the flee trigger has fired (inferred from its name) or Skolas is dead, whichever is first, his squad is removed and he counts as gone. Unknown: the cue the flee performance is started with (the export holds only the row's name, so it is not driven), and whether the client takes a standing Skolas out of the world on the removal (not seen in game). Not written: the teleport point sequence, the skiff's flight.`,
      body(e) {
        e.trig(
          "cliff_shank_exploder_player_trigger:cliff_shank_exploder_trigger_volume",
          "cliff_skiff_player_trigger:cliff_skiff_trigger_volume",
          "skolas_flee_player_trigger:skolas_flee_trigger_volume"
        );
        e.decl("performance", "skolas_flee_performance");
        e.decl("objective", MAIN);
        const web = ["laserweb_object", "laserweb_pusher_1_object", "laserweb_pusher_2_object", ...[1, 2, 3, 4, 5, 6].map((n) => `laserweb_nutblock_${n}_object`)];
        e.obj(...web);
        const dregs = arr(e, "cliff_dreg_squads");
        e.sq("skolas_squad", "cliff_skiff_squad", "summit_captain_major_squads");
        const dock = flow(e, {
          entry: "begin_dock",
          objective: MAIN,
          lanes: [
            [...web.map((o) => `${o}.create()`),
              { put: ["skolas_squad"], task: null }, { put: arr(e, "flat_dreg_squads"), task: "flat_dreg_task" }, { put: arr(e, "cliff_shank_sniper_squads"), task: "cliff_shank_sniper_task" },
              { put: arr(e, "summit_vandal_squads"), task: "summit_vandal_task" }, { put: ["summit_captain_major_squads[0]"], task: "summit_captain_major_task" },
              { dead: ["summit_captain_major_squads[0]"] }, "laserweb_object.set_device_position(1)", ...web.slice(1).map((o) => `${o}.delete_object()`), { mark: "summit_cleared" }],
            [{ on: "skolas_flee_player_trigger" }, { mark: "skolas_flee_crossed" }],
            [{ on: "cliff_shank_exploder_player_trigger" }, { put: arr(e, "cliff_shank_exploder_squads"), task: "cliff_shank_exploder_task" }],
            [{ on: "cliff_skiff_player_trigger" }, { put: ["cliff_skiff_squad"], task: null }, 4.2, { put: [dregs[0]], task: "cliff_dreg_task" }, 5.2, { put: arr(e, "cliff_servitor_squads"), task: "cliff_servitor_task" },
              3.8, { put: [dregs[1]], task: "cliff_dreg_task" }, 5.2, { put: [dregs[2]], task: "cliff_dreg_task" }],
          ],
        });
        const chase = flow(e, {
          entry: "begin_skolas",
          objective: MAIN,
          lanes: [["laserweb_pusher_1_object.delete_object()", "laserweb_pusher_2_object.delete_object()", 
            "sleep_until(skolas_flee_crossed or squads_dead([skolas_squad], []))", "skolas_squad.remove()", { mark: "skolas_fled" }]],
        });
        return `${dock}\n\n${chase}`;
      },
    },
    {
      bundle: DEN,
      id: 0xa4930efa,
      header: `The thieves' den: the bundle 0xa4930efa (slice set 184; no name found for it). begin_den() runs three lanes: the mesa's standing squads, the ledge arrival (Skolas, the ledge skiff and dreg) at the intro trigger, and the pit, which opens in three rounds once the mesa's captain is dead. A round is sent as a group and the next one starts two seconds after the last of it is dead; the dregs and majors that come in more than one round are re-placed.`,
      body(e) {
        e.trig("intro_spawn_player_trigger:intro_spawn_trigger_volume");
        e.decl("objective", MAIN);
        e.sq("skolas_squad", "ledge_skiff_squad", "mesa_captain_spear_squad");
        const A = (b) => arr(e, b);
        const dregsP = A("pit_dreg_squads");
        const majors = A("pit_captain_major_squads");
        const servitor = A("pit_servitor_major_squads");
        const sniper = A("pit_shank_sniper_squads"), vandal = A("pit_vandal_squads"), blade = A("pit_captain_blade_squads");
        const exploder = A("pit_shank_exploder_squads"), stealth = A("pit_vandal_stealth_squads");
        const turret = A("pit_shank_turret_squads"), vmajor = A("pit_vandal_major_squads"), spear = A("pit_captain_spear_squads");
        return flow(e, {
          entry: "begin_den",
          objective: MAIN,
          lanes: [
            [{ put: ["mesa_captain_spear_squad"], task: "mesa_captain_spear_task" }, { put: A("mesa_dreg_squads"), task: "mesa_dreg_task" }],
            [{ on: "intro_spawn_player_trigger" }, { put: ["skolas_squad"], task: "skolas_task" }, { put: ["ledge_skiff_squad"], task: null }, { put: A("ledge_dreg_squads"), task: "ledge_dreg_task" }],
            [{ dead: ["mesa_captain_spear_squad"] }, { mark: "mesa_cleared" }, 2,
              { put: [...sniper, ...dregsP, ...vandal], task: "pit_fodder_task" }, { put: blade, task: "pit_melee_task" }, { put: majors, task: "pit_anchor_task" },
              { dead: [...sniper, ...dregsP, ...vandal, ...blade, ...majors] }, 2,
              { put: exploder, task: "pit_melee_task" }, { put: dregsP, task: "pit_fodder_task", verb: "respawn" }, { put: stealth, task: "pit_melee_task" }, { put: servitor, task: "pit_anchor_task" }, { put: majors, task: "pit_anchor_task", verb: "respawn" },
              { dead: [...exploder, ...dregsP, ...stealth, ...servitor, ...majors] }, 2,
              { put: [...turret, ...vmajor], task: "pit_fodder_task" }, { put: dregsP, task: "pit_fodder_task", verb: "respawn" }, { put: [...servitor, ...majors], task: "pit_anchor_task", verb: "respawn" }, { put: spear, task: "pit_anchor_task" },
              { dead: [...turret, ...dregsP, ...vmajor, ...servitor, ...majors, ...spear] }, { mark: "pit_cleared" }],
          ],
        });
      },
    },
  ],
};

if (process.argv[1]?.endsWith("pursuit.mjs")) console.log(JSON.stringify(buildBatch7(spec)));
