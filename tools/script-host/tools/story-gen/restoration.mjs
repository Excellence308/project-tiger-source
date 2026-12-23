// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY } from "../strike-gen/build.mjs";
import { buildBatch9 } from "./batch9_common.mjs";
import { INTERACT_CLASS } from "./common.mjs";

export const W = "act_cosmo_m0_5_hangar";

const PLACE = "bundle_d7f68da0";
const AMB = "bundle_7556a7bb";
const FALLEN = "bundle_b41e2f1d";
const LINES = "bundle_0de80b0d";

const AMBIENT_SQUADS = ["sq_amb_fallen_north_2", "sq_amb_fallen_south_1"];
const VANDALS = ["sq_amb_fallen_vandal_1", "sq_amb_fallen_vandal_2", "sq_amb_fallen_vandal_3"];
const ULTRA = "sq_amb_fallen_ultra";

// Open values (ours, not from the game). The shared objective classes use a 15-second stand-in limit for dialogue only; here each squad is
// tracked from its own placement so an early kill still counts if the next squad has yet to spawn. A squad's alive_count() and its raw count
// (count_at_firing_area()) both answer the roster a squad is seeded with at placement until a client report replaces it, so neither says the
// client ever reported the squad. The script asks the host instead: was_reported_alive() is true once the client has sent a count above 0 for
// this placement (and stays true when it falls to 0), has_report() once it has sent any count. A squad is fallen only after it was reported
// alive: credited kills took alive_count() to 0, or the client's raw count reads 0 for holdZero s. A squad the client never reports alive
// within neverReported s of its placement is carried on (a script line names it); once it has been reported alive there is no cap for good.
// The Ultra is a boss and is never carried on: the script says what it waits on every logEvery s.
const OV = {
  holdZero: 3, // s (open value, ours; the Sword of Crota ogre's pattern): a count at 0 must hold this long (a squad spawned in stages dips to 0)
  neverReported: 60, // s (open value, ours): how long after its placement a squad the client has not reported alive is waited on before the wait carries on
  watchStep: 5, // s (open value, ours): the step the never-reported watcher counts neverReported in (one-second steps drift by a tick each)
  logEvery: 60, // s (open value, ours): how often a wait on a squad writes a script line
};

const GONE = `# Stand-ins (ours; which actor/what completes this is not in our data). A squad is gone only after the client reported it alive
# (was_reported_alive(): a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill).
# Then it is gone when credited kills took alive_count() to 0, or when the client's own raw count reads 0, and either has held for ${OV.holdZero} s (a squad that
# spawns in stages dips to 0 on the way: a count above 0 in that time starts the hold again; the host's alive_count() also follows the client's report,
# so a 0 alone cannot be told from a kill and both wait out the hold). A squad the client reported alive has no cap, for good.
# A squad the client has not reported alive ${OV.neverReported} s after ITS placement is carried on: the wait ends with a script line naming it and returns 1;
# a squad reported 0 only (never above 0) counts as not reported alive. The ${OV.neverReported} s are counted by a watcher thread per squad that is tied to the
# placement (see below), so a hard wipe and a new placement start them again. A boss is never carried on: it holds the mission and the
# log script names what it waits on every ${OV.logEvery} s. sleep_until_gone_<squad>() returns 0 when the squad fell, 1 when it was carried on.
def squad_fell(sq):
    return sq.was_reported_alive() and (sq.alive_count() == 0 or sq.count_at_firing_area() == 0)`;

// The watcher of a squad that may be carried on. It never ends and a hard wipe does not stop it: reset_<group>() marks the squad not placed and
// moves its generation on, so the count stops (no carry-on for a squad that is not placed, and none for one placed again earlier than neverReported
// s ago) and starts from 0 at the next placement, whether the thread is still alive (the wake of the new placement only cuts its step short) or not.
const watcher = (squad) => `script watch_never_${squad}():
    while true:
        sleep_until(placed_${squad})
        mine = gen_${squad}
        waited = 0
        while placed_${squad} and gen_${squad} == mine and waited < ${OV.neverReported} and not ${squad}.was_reported_alive():
            sleep(${OV.watchStep})  # open value (ours): the step the ${OV.neverReported} s are counted in (a placement wakes the thread, so a step never delays a restart)
            waited = waited + ${OV.watchStep}
        if placed_${squad} and gen_${squad} == mine and waited >= ${OV.neverReported} and not ${squad}.was_reported_alive():
            never_${squad} = true
        sleep_until(gen_${squad} != mine)`;

// The wait on a squad is tied to its placement too: a hard wipe does not stop it, and a wake (the next placement of the squad) cuts a wait short, so
// every wait also ends when the generation moves on and then starts again from the top for the new placement (a squad reported alive before the
// wipe is waited on afresh: its history is gone, and it is carried on 60 s after the new placement if the client stays silent).
const waitFor = (squad, carry) => `def sleep_until_gone_${squad}():
    while true:
        mine = gen_${squad}
${carry ? `        while not (${squad}.was_reported_alive() or never_${squad}) and gen_${squad} == mine:
            sleep_until(${squad}.was_reported_alive() or never_${squad} or gen_${squad} != mine)` : `        while not ${squad}.was_reported_alive() and gen_${squad} == mine:
            sleep_until(${squad}.was_reported_alive() or gen_${squad} != mine)`}
        if gen_${squad} == mine:
${carry ? `            if not ${squad}.was_reported_alive():
                print("restoration: the client never reported ${squad} alive within ${OV.neverReported} s of placing it, carrying on")
                return 1
` : ""}            print("restoration: ${squad} was reported alive, waiting for it to fall")
            while gen_${squad} == mine:
                sleep_until(squad_fell(${squad}) or gen_${squad} != mine)
                if gen_${squad} == mine:
                    sleep_until_timeout(not squad_fell(${squad}) or gen_${squad} != mine, ${OV.holdZero})
                    if gen_${squad} == mine and squad_fell(${squad}):
                        if ${squad}.count_at_firing_area() > 0:
                            print("restoration: ${squad} fell (credited kills held its alive count at 0 for ${OV.holdZero} s)")
                        else:
                            print("restoration: ${squad} fell (its count held at 0 for ${OV.holdZero} s)")
                        return 0`;

const resetFor = (name, squads) => `def ${name}():
${squads.map((squad) => `    never_${squad} = false
    gen_${squad} = gen_${squad} + 1
    placed_${squad} = false`).join("\n")}`;

function trackClear(encounter, squads, carry) {
  encounter.sq(...squads);
  for (const squad of squads) {
    encounter.bools.push(`${squad}_cleared = false`, `never_${squad} = false`, `placed_${squad} = false`);
  }
  // watch_<squad> never ends (a finished thread is not restarted by a wake): each placement is served in turn. It waits for the squad to be placed,
  // waits for it to fall or be carried on, marks it cleared, then idles until the generation moves on (the squad was placed again or a wipe reset it).
  return squads.map((squad) => `script watch_${squad}():
    log_${squad}.wake()
    while true:
        while not placed_${squad}:
            sleep_until(placed_${squad})
        rc = sleep_until_gone_${squad}()
        ${squad}_cleared = true
        done = gen_${squad}
        while gen_${squad} == done:
            sleep_until(gen_${squad} != done)

${waitFor(squad, carry)}${carry ? `\n\n${watcher(squad)}` : ""}

script log_${squad}():
    while true:
        sleep(${OV.logEvery})
        if placed_${squad} and not ${squad}_cleared:
            if ${squad}.was_reported_alive():
                print("restoration: ${squad} was reported alive and has not fallen yet (no credited kills, no raw client count of 0 held for ${OV.holdZero} s)")
            else:
                print("restoration: ${squad} has not been reported alive yet${carry ? "" : " (a boss: no carry-on, the wait has no cap)"}")`).join("\n\n");
}

const gens = (squads) => squads.map((squad) => `int gen_${squad} = 0`);

function placeTracked(squad, objective, task, carry) {
  const command = task ? `    ${squad}.set_task("${task}")\n` : "";
  const mark = `    never_${squad} = false
    gen_${squad} = gen_${squad} + 1
    placed_${squad} = true\n`;
  return `    ${squad}_cleared = false
${mark}    ${squad}.set_objective(${objective})
${command}    ${squad}.place()
${carry ? `    watch_never_${squad}.wake()\n` : ""}    watch_${squad}.wake()`;
}

export const spec = {
  world: W,
  phaseBundle: W,
  start: ["delta_s", "cosmo_m0_5_phase00_delta_s"],
  pad: 30,
  extraClasses: [[`${W}_interact`, INTERACT_CLASS(W, "The two Restoration placements use the interaction flag recorded as their object import identifier. Ours: arming forgets a use that came before it (clear()), so a use of the second placement before it was armed cannot release its wait.").replace("def arm():\n    _object.create()", "def arm():\n    _use.clear()\n    _object.create()")]],
  encountersComment: "The slice-56 placement bundle, the two slice-104 encounter bundles and the dialogue bundle are bound by their 56578 export group ids.",
  rootComment: "Restoration, activity 166. Authored for the 56578 content rows. The 51539 live capture shows the opening interactions, the travel from the Steppes to the hangar and the squads served there. The 56578 Fukugen Daihon reference supplies the phase order, combat gates and the pacing of the waves and sequences. See the README for the loot stand-in.",
  regionsComment: "The capture starts in delta_s (slice set 56) and reaches hangar (104) during phase 1. The hangar phase declares its destination region and waits for the bound entry trigger before placing its squads.",
  phases: [
    {
      name: "cosmo_m0_5_phase00_delta_s",
      region: "delta_s",
      short: "use the two Ghost placements",
      comment: "Each objective ends on use of its own placement. The export supplies the object and filter rows and the import identifiers that match the activity flags in the live capture. The flare and the dialogue follow the 56578 reference. The marker remains with the first placement as in the preceding generator.",
      objectives: ["obj_m0_5_o1", "obj_m0_5_o2"],
      decls: [["object", "o_crashed_ship_flare"]],
      encs: [PLACE, LINES],
      body: `${READY}
o_crashed_ship_flare.create()
${LINES}.start_intro()
sleep(1.3)  # 56578 reference: pace the first objective
${LINES}.queue_opening_line()
obj_m0_5_o1.announce()
${PLACE}.arm_first()
sleep_until(${PLACE}.first_used())
${PLACE}.disarm_first()
o_crashed_ship_flare.delete_object()
obj_m0_5_o1.finish()
${LINES}.after_first_scan()
obj_m0_5_o2.announce()
${PLACE}.arm_second()
sleep_until(${PLACE}.second_used())
${PLACE}.disarm_second()
obj_m0_5_o2.finish()
${LINES}.after_second_scan()`,
    },
    {
      name: "cosmo_m0_5_phase01_hangar",
      region: "hangar",
      short: "reach the hangar and kill the Ultra",
      comment: "The hangar location trigger gates the opening encounter. Both placed ambient squads must be reported alive by the client and then clear before the Ultra arrives (a squad never reported alive is carried on 60 s after its placement, with a script line). The travel objective clears as the Ultra appears. Stand-in: the loot objective waits for the Ultra's death because the activity host has no Restoration pickup event for the sidecar. The reference requires the loot pickup.",
      objectives: ["obj_m0_5_goto_hangar", "obj_m0_5_loot"],
      areas: { obj_m0_5_goto_hangar: "hangar" },
      decls: [["location", "hangar"]],
      encs: [AMB, FALLEN, LINES],
      body: `${AMB}.reset_ambient_waits()
${FALLEN}.reset_vandal_waits()
${LINES}.start_hangar()
obj_m0_5_goto_hangar.announce()
sleep_until(obj_m0_5_goto_hangar.reached())
${LINES}.hangar_entered()
${AMB}.place_ambient()
sleep_until(${AMB}.ambient_cleared())
${FALLEN}.begin_reinforcements()
sleep_until(${FALLEN}.ultra_seen())
obj_m0_5_goto_hangar.finish()
${LINES}.announce_reinforcements()
obj_m0_5_loot.announce()
sleep_until(${FALLEN}.ultra_dead())  # stand-in: the Ultra kill takes the place of the unsupported pickup
obj_m0_5_loot.finish()`,
    },
    {
      name: "cosmo_m0_5_phase02_hangar",
      region: "hangar",
      short: "clear the three Vandals",
      comment: "The 56578 reference assigns the generic objective to the three Vandal squads. Each must have been reported alive and then fall (a Vandal never reported alive is carried on 60 s after its placement, with a script line). The 2.1 s after the clear and the 1.6 s between the closing cues are the reference's pacing.",
      objectives: ["obj_m0_5_generic"],
      encs: [FALLEN, LINES],
      body: `${LINES}.stop_hangar_music()
obj_m0_5_generic.announce()
sleep_until(${FALLEN}.vandals_cleared())
obj_m0_5_generic.finish()
${LINES}.before_results()
set_activity_complete()
${LINES}.play_outro()
c_lifetime_script_utilities.get_lifetime_sensor().end_game(30)  # 56578 reference: results duration`,
    },
  ],
  encounters: [
    {
      bundle: PLACE,
      id: 0xd7f68da0,
      header: "The crash and beacon interactions use the placements and filters served by the public Steppes instance. The mission arms each in turn.",
      extraDecls: [`${W}_interact obj_placement_m0_5_o1`, `${W}_interact obj_placement_m0_5_o2`],
      body(e) {
        e.obj("o_m0_5_map_marker");
        return `def arm_first():
    obj_placement_m0_5_o1.arm()

def first_used():
    return obj_placement_m0_5_o1.used()

def disarm_first():
    obj_placement_m0_5_o1.disarm()
    sc_first_console.wake()

# The console's own position ends its use: 1 releases the player's Ghost, without which the next console
# cannot be used. Positions and times after the use: the Restoration capture.
script sc_first_console():
    sleep(28.5)
    obj_placement_m0_5_o1._object.set_device_position(1)
    sleep(8)
    obj_placement_m0_5_o1._object.set_device_position(0)

def arm_second():
    obj_placement_m0_5_o2.arm()

def second_used():
    return obj_placement_m0_5_o2.used()

def disarm_second():
    obj_placement_m0_5_o2.disarm()
    # The live server sends the map marker only after the second scan (Restoration capture, 1 s after the use).
    o_m0_5_map_marker.create()
    sc_second_console.wake()

script sc_second_console():
    sleep(1.1)
    obj_placement_m0_5_o2._object.set_device_position(0.1)
    sleep(9.5)
    obj_placement_m0_5_o2._object.set_device_position(1)
    sleep(15)
    obj_placement_m0_5_o2._object.set_device_position(0)`;
      },
    },
    {
      bundle: AMB,
      id: 0x7556a7bb,
      extraDecls: gens(AMBIENT_SQUADS),
      header: "The two hangar ambient squads that change in the live capture. They use the bundle's own AI objective. The remaining ambient squads and fallback trigger are outside this encounter.",
      body(e) {
        const objective = e.decl("objective", "obj_hangar_amb_fallen");
        const trackers = trackClear(e, AMBIENT_SQUADS, true);
        return `def place_ambient():
${AMBIENT_SQUADS.map((squad) => placeTracked(squad, objective, undefined, true)).join("\n")}

# Called as the hangar phase starts (and again when a hard wipe starts it over): the squads are not placed any more, so no carry-on clock runs for them.
${resetFor("reset_ambient_waits", AMBIENT_SQUADS)}

def ambient_cleared():
    return ${AMBIENT_SQUADS.map((squad) => `${squad}_cleared`).join(" and ")}

${GONE}

${trackers}`;
      },
    },
    {
      bundle: FALLEN,
      id: 0xb41e2f1d,
      extraDecls: gens([ULTRA, ...VANDALS]),
      header: "The Ultra and the first three Vandal squads are the reinforcements seen in the live capture. The 56578 reference supplies the stagger and the task selections. The task hashes belong to this bundle's AI objective in the export.",
      body(e) {
        const objective = e.decl("objective", "obj_hangar_m0_5_fallen");
        e.obj("o_ultra_audio");
        e.bools.push("ultra_placed = false");
        const trackers = [trackClear(e, [ULTRA], false), trackClear(e, VANDALS, true)].join("\n\n");
        return `def begin_reinforcements():
    ultra_placed = false
    ${[ULTRA, ...VANDALS].map((squad) => `${squad}_cleared = false`).join("\n    ")}
    sc_reinforcements.wake()

${resetFor("reset_vandal_waits", [ULTRA, ...VANDALS])}

def ultra_seen():
    return ultra_placed and ${ULTRA}.was_reported_alive()

def ultra_dead():
    return ${ULTRA}_cleared

def vandals_cleared():
    return ${VANDALS.map((squad) => `${squad}_cleared`).join(" and ")}

script sc_reinforcements():
    o_ultra_audio.create()
    sleep(2.2)
${placeTracked(ULTRA, objective, "0x56A597B9", false)}
    ultra_placed = true
    o_ultra_audio.delete_object()
    sleep(5)
${placeTracked(VANDALS[0], objective, "0x1CFA66C9", true)}
    sleep(0.5)
${placeTracked(VANDALS[1], objective, "0x1CFA66C9", true)}
    sleep(1.3)
${placeTracked(VANDALS[2], objective, "0x1CFA66C9", true)}
    sleep(1.8)
    ${ULTRA}.set_task("0x56A597B8")
    sleep(0.1)
    ${ULTRA}.set_task("0x357DB49D")

${GONE}

${trackers}`;
      },
    },
    {
      bundle: LINES,
      id: 0x0de80b0d,
      header: "Dialogue and music rows from the 56578 export. All delays and cue masks here follow the 56578 Fukugen Daihon reference.",
      body(e) {
        for (const name of [
          "seq_m_intro", "seq_m_cue1", "seq_m_ascent", "seq_d_o1_s01", "seq_d_o1_s02",
          "seq_d_o2_s02", "seq_d_o2_s04", "seq_d_o2_s05", "seq_d_o2_s06",
          "seq_d_o4_s01", "seq_d_o4_s02", "seq_d_o4_s03", "seq_d_o4_s05",
        ]) e.decl("sequence", name);

        return `def start_intro():
    seq_m_intro.start()

def queue_opening_line():
    sc_opening_line.wake()

script sc_opening_line():
    sleep(1.3)
    seq_d_o1_s01.start()

def after_first_scan():
    seq_d_o1_s02.start()
    sleep(27.4)
    seq_d_o2_s02.start()
    seq_d_o2_s04.start()

def after_second_scan():
    seq_d_o2_s04.stop()
    seq_d_o2_s05.start()
    sleep(7.8)
    seq_d_o2_s06.start()
    sleep(2.9)

def start_hangar():
    seq_m_cue1.start()
    seq_m_cue1.set_switch_mask(3)
    seq_d_o4_s01.start()
    seq_d_o4_s02.start()

def hangar_entered():
    seq_m_cue1.set_switch_mask(7)

def announce_reinforcements():
    sleep(2.1)
    seq_m_cue1.set_switch_mask(15)
    seq_d_o4_s03.start()
    sleep(2.9)

def stop_hangar_music():
    seq_m_cue1.stop()

def before_results():
    seq_d_o4_s01.stop()
    seq_d_o4_s02.stop()
    sleep(2.1)

def play_outro():
    seq_m_ascent.start()
    sleep(1.6)
    seq_d_o4_s05.start()`;
      },
    },
  ],
};

if (process.argv[1]?.endsWith("restoration.mjs")) console.log(JSON.stringify(buildBatch9(spec)));
