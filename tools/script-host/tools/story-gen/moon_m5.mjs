// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY, build } from "../strike-gen/build.mjs";
import { HDR, World, comment } from "../strike-gen/lib.mjs";
import { CUTSCENE_CLASS } from "./batch4_common.mjs";
import { CUTTER_IN, CUTTER_OUT, SHIP_RUNTIME, awaitGone, flyIn, flyOut } from "./moon_ship.mjs";

export const W = "act_moon_m5_strength";
const STR = "enc_strength_m5";
// No name was found for these three bundles: each is a file named for its group id (ours).
const TUBES = "bundle_43f9e8c3";
const RITUAL = "bundle_d53aaa20";
const AUDIO = "bundle_f385d0ca";
const RITUAL_ID = 0xd53aaa20;

// The approach's squads and the tasks they go in on (tasks of obj_strength_m5 in the export).
const ENTRY = [["sq_cave_ledge", "0xD9AB9511"], ["sq_hall", "0xD8DFEE1D"], ["sq_annex_troopers", "0x5CD5B2D1"]];
const LATE = [["sq_tower", "0x0F2672E5"], ["sq_bridge", "0x5DDC569C"]];
const RUSH = [["sq_m5_thrall_a", "pt_thrall_rush"], ["sq_m5_thrall_b", "pt_thrall_rush_b"]];
const RUSH_TASK = "0x9156048B";

const TUBE_SQUADS = [
  "sq_court_low_b", "sq_court_high_b", "sq_tube_shuttle", "sq_tube_thrall_a", "sq_tube_front", "sq_tube_rear", "sq_tube_thrall_b",
  "sq_tube_rear_upper", "sq_tube_thrall_c", "sq_end_center_thrall", "sq_end_exit_thrall",
];

// ---- open values ------------------------------------------------------------------------------------------------------------
// Every number below is a timing or a choice read from ONE run of the project's own capture (Xbox 360 build 51539 for the slices; the
// timings and task choices of the chamber come from one capture-timed run, see the README). Each is an open value: a test target, not a
// constant. Where the rows allow it the script waits on a sequence's is_done() or a game condition and the number is only the pause
// that run shows after it.
const OV = {
  hellmouthLead: 10, // s from ready to the first objective going active
  hellmouthCap: 120, // s: the longest the Hellmouth objective waits for the Ghost's lines (ours; guards a bundle that never runs)
  hellmouthAfterLine: 2, // s between the last Hellmouth line ending and the objective clearing
  tubesLead: 3, // s before the cinematic trigger objective goes up, and before the cinematic starts
  rushGatePause: 1, // s between the rush trigger and the rush gate moving
  ritualLead: 6, // s from the ritual waking to the wizards being placed
  anomalyPause: 1, // s from the wizards placed to the anomaly objects created
  ritualToWave: 7, // s from the waves waking to the first exploders
  waveA2: 8, // s from the first exploders to the knights and troopers of wave a
  retaskA: 9, // s from wave a placed to its troopers being retasked
  afterA: 1, // s from wave a dead to the exploders of b
  b2: 5, // s between the two exploder squads of b
  b3: 5, // s from the second exploders to the knights and troopers of b
  roar: 9, // s from the troopers of b dead to the ogre's roar
  ogre: 1, // s from the roar to the ogre
  miniboss: 1, // s from the ogre to the thrall miniboss
  troopersC: 1, // s from the thrall miniboss to the last troopers
  afterOgre: 1, // s from the ogre dead to the leftover troopers being killed
  musicPause: [1, 2, 1, 1], // s: strength music after the gate trigger, the line after the music, the mask steps after the wizards and the anomaly
  pressToLine: 4, // s from the button press to the Ghost's line
  afterLine: 1, // s from that line to the music stopping, and from the music stopping to the objective clearing
  shardToLine: 6, // s from the objective clearing to the last Ghost line
  shardSteps: [1, 5, 7, 11], // s: the anomaly's rise after the clear, and the aura, shard and darkness being deleted after it
  neverReported: 60, // s (open value, ours): how long after its placement a wave squad the client has not reported alive is waited on before the wait carries on
  watchStep: 5, // s (open value, ours): the step the never-reported watcher counts neverReported in (one-second steps drift by a tick each)
  waveGone: 3, // s (open value, ours; the ogre's pattern): how long a wave squad's raw count must read 0 without a break, after it was reported alive, before it is taken as fallen
  retaskB: 9, // s (open value, ours: the first wave's pause, retaskA, reused) from wave b's knights and troopers placed to its troopers being retasked
  ogreGone: 3, // s (open value, ours): how long the ogre's count must read 0 without a break, after it was seen standing, before it is taken as fallen
  bossLog: 60, // s (open value, ours): how often the ogre's wait writes a script line while the ogre is not yet seen or not yet dead
  ascentPause: 0.5, // s from the last Ghost line ending to the ascent music
};
// Start offsets (s from ready) of the Ghost's Hellmouth lines in that run; the lines wait on each other's is_done() and pause the rest.
const HELLMOUTH_LINES = [["seq_d_o1_s02", 0], ["seq_d_o1_s04", 1], ["seq_d_o1_s01", 3], ["seq_d_o1_s075", 40], ["seq_d_o1_s078", 86], ["seq_d_o1_s08", 91]];
const LAUNCH_LINES = ["seq_d_o2_s01", "seq_d_o2_s012", "seq_d_o2_s014"];
// Which task of the ritual's one AI objective each squad is given: the objective's tasks are in the export; which squad takes which is
// one capture-timed run's reading (open). Each hash must be a task of the objective or the generator throws.
const TASK = {
  cast: 0xe3cc09ad, thrall: 0x8fc74ada, knightsA: 0xbb715615, troopersA: 0x7e57303c, troopersARetask: 0x263be300,
  troopersB: 0x6f64e317, troopersBRetask: 0xef8c8a0e, ogre: 0x9fb5090e, troopersC: 0xb0a871c3,
};
const MASKS = [1, 3, 7, 15, 31, 63, 127, 255]; // the strength music's switch-mask steps (each adds a bit)

const hex = (n) => `0x${(n >>> 0).toString(16).toUpperCase().padStart(8, "0")}`;

// What the export says about the ritual and the button (read when the generator runs, never copied from a brief).
let facts;
function exportFacts() {
  if (facts) return facts;
  const w = new World(W);
  const ritual = w.bundle(RITUAL_ID);
  const phase = w.bundle(W);
  const row = (b, name) => {
    const r = b.rows.find((x) => x.name === name);
    if (!r) throw new Error(`no row ${name}`);
    return r;
  };
  const wizards = row(ritual, "sq_dark_ritual");
  const killSquad = row(phase, "phase_4_strength.pf_objective_kill._squad");
  const button = row(phase, "phase_strength_complete.pf_objective_button_a._object");
  if (!wizards.importIdent || wizards.importIdent !== killSquad.importIdent) throw new Error("the kill objective's squad and sq_dark_ritual do not share an import identifier");
  if (!button.importIdent) throw new Error("the button's object has no import identifier");
  const tasks = new Set(row(ritual, "obj_strength_ch1").tasks.map((t) => t.name >>> 0));
  for (const [k, v] of Object.entries(TASK)) if (!tasks.has(v)) throw new Error(`task ${k} (${hex(v)}) is not a task of obj_strength_ch1`);
  const dur = (name) => {
    const r = row(w.bundle(0xf385d0ca), name);
    return r.sequenceDurationSeconds ?? 0;
  };
  facts = { wizardIdent: hex(wizards.importIdent), wizardCount: wizards.cells.length, buttonIdent: hex(button.importIdent), dur };
  return facts;
}

// The wait on a wave squad and the script lines it writes when it starts and when it ends (the lines name the squad and what released it:
// its count at 0, credited kills, or the client never having reported it alive). A squad is fallen only after the client reported it alive
// (was_reported_alive()); a squad that is not reported alive neverReported s after its placement is carried on; a squad reported alive is
// waited on for ever (stand-ins, ours). sleep_until_dead_<squad> returns 0 (count at 0 held), 1 (credited kills) or 2 (never reported).
const WAVE_SQUADS = ["sq_troopers_a", "sq_knights_b", "sq_troopers_b"];
// A wave squad's placement is three lines before place_on_task (the squad is marked placed, its generation moves on, its never-reported flag
// clears) and one after (the watcher is woken). The generation is what ties the 60 s to THIS placement: see the watcher below.
const MARK = (sq) => `    never_${sq} = false
    gen_${sq} = gen_${sq} + 1
    placed_${sq} = true`;
const WAKE = (sq) => `    watch_never_${sq}.wake()`;
const DEAD = (sq) => `print("chamber: waiting for ${sq} to be reported alive and then fall (credited kills, or its count at 0 for ${OV.waveGone} s); no cap once it is reported alive, carried on if the client has not reported it alive ${OV.neverReported} s after its placement")
    dead_${sq} = sleep_until_dead_${sq}()
    if dead_${sq} == 0:
        print("chamber: ${sq} released by its count at 0 (held for ${OV.waveGone} s)")
    if dead_${sq} == 1:
        print("chamber: ${sq} released by credited kills (its alive count held at 0 while the client's count was above 0)")
    if dead_${sq} == 2:
        print("chamber: the client never reported ${sq} alive within ${OV.neverReported} s of placing it, carrying on")`;
// The watcher never ends: it waits for the squad to be placed, counts neverReported in watchStep-second steps of its own against the placement it started
// on (gen_<sq> at entry), and sets never_<sq> only if the squad is still placed under that generation and was not reported alive. A hard wipe
// does not stop this thread: the phase's reset_waves() marks the squad not placed and moves the generation on, so the count stops (no carry-on for a
// squad that is not placed) and starts again from 0 at the next placement, whether the thread is still alive (a wake only cuts a step short) or not.
const WAVE_WAITS = WAVE_SQUADS.map((sq) => `script watch_never_${sq}():
    while true:
        sleep_until(placed_${sq})
        mine = gen_${sq}
        waited = 0
        while placed_${sq} and gen_${sq} == mine and waited < ${OV.neverReported} and not ${sq}.was_reported_alive():
            sleep(${OV.watchStep})  # open value (ours): the step the ${OV.neverReported} s are counted in (a re-placement wakes the thread, so a step never delays a restart)
            waited = waited + ${OV.watchStep}
        if placed_${sq} and gen_${sq} == mine and waited >= ${OV.neverReported} and not ${sq}.was_reported_alive():
            never_${sq} = true
        sleep_until(gen_${sq} != mine)

def sleep_until_dead_${sq}():
    while true:
        sleep_until(wave_fell(${sq}) or (never_${sq} and not ${sq}.was_reported_alive()))
        if not ${sq}.was_reported_alive():
            return 2
        sleep_until_timeout(not wave_fell(${sq}), ${OV.waveGone})
        if wave_fell(${sq}):
            if ${sq}.count_at_firing_area() > 0:
                return 1
            return 0`).join("\n\n");
const RESET_WAVES = WAVE_SQUADS.map((sq) => `    never_${sq} = false
    gen_${sq} = gen_${sq} + 1
    placed_${sq} = false`).join("\n");
const T = (k) => `"${hex(TASK[k])}"`;
const round = (n) => Math.round(n * 10) / 10;

// ---- classes ------------------------------------------------------------------------------------------------------------------
const ANOMALY = `${HDR.trim()}
#
# es\\${W}\\${W}_anomaly.esu
#
${comment(`The ritual's anomaly prefab as the bundle keeps it (rows specops_moon_anomaly.o_darkness, .o_traveler_shard and .o_wizard_aura, a wizard-cast hop-on and its object filter): the three objects the live capture shows change during the ritual, the filter naming the wizards casting and the hop-on that takes it. The device position the objects are moved to (0.5 when the first wizard falls, 1 when the shard is used) is extrapolated from another mission's reading of a device (the Breach tripwires and lights), not read from these objects: open value. Our name for the class.`)}

object o_darkness
object o_traveler_shard
object o_wizard_aura
object_filter ofi_anomaly_wizard_cast
hop_on ho_anomaly_wizard_cast

def arm():
    o_darkness.create()
    o_traveler_shard.create()
    o_wizard_aura.create()

def cast_by(sq):
    ofi_anomaly_wizard_cast.add(sq)
    ho_anomaly_wizard_cast.set_filter(ofi_anomaly_wizard_cast)

def break_cast():
    ofi_anomaly_wizard_cast.clear()

def set_position(position):
    o_darkness.set_device_position(position)
    o_traveler_shard.set_device_position(position)
    o_wizard_aura.set_device_position(position)
`;

const KILL_CLASS = `${HDR.trim()}
#
# es\\${W}\\${W}_kill_nav.esu
#
${comment(`A kill-count objective as the bundle keeps it (rows <phase>.<objective>._player_objective, ._incoming_sequence, ._completion_sequence, ._nav_point and ._squad): kill a number of the members of the squad the objective's binding row names by its import identifier, with a progress counter from 0. The count is the squad's own size in the export; the identifier is the export's. The listener counts the squad's deaths the client reports (see the script host's README: the activity host does not send them unless the kills are derived from the enemy status reports). Open values: how long the incoming line may hold the objective is not known; 15 s is our placeholder. Our name for the class.`)}

player_objective _player_objective
sequence _incoming_sequence
sequence _completion_sequence
nav_point _nav_point
encounter_binding _squad
kill_incident_listener _incident_listener
string_hash _identifier
int _count
string_hash _any_kill_hash = "any_kill"

def bind_kill(identifier, count):
    _identifier = identifier
    _count = count
    return _squad.import_only_bind_object(identifier)

def is_complete():
    return _incident_listener.get_count() >= _count

def announce():
    _incoming_sequence.start()
    _player_objective.set_incoming()
    sleep_until_timeout(_incoming_sequence.is_done(), 15)  # open value (see above)
    _player_objective.nav_point_activate_with_fallback(_squad, _nav_point)
    _player_objective.set_active()
    _player_objective.progress_activate(0, _count)
    _incident_listener.reset()
    _incident_listener.bind_squad_identifier(_identifier)
    _incident_listener.bind_incident_name_hash(_any_kill_hash)
    progress_watcher.restart()

script progress_watcher():
    while _player_objective.is_active() and not _player_objective.progress_is_complete():
        _player_objective.progress_update(_incident_listener.get_count())
        sleep(1)

def finish():
    _player_objective.set_complete()
    _player_objective.nav_point_clear()
    _completion_sequence.start()
    sleep_until_timeout(_completion_sequence.is_done(), 15)  # open value (see above)
    _player_objective.clear()
`;

const BUTTON_CLASS = `${HDR.trim()}
#
# es\\${W}\\${W}_button_nav.esu
#
${comment(`The button objective as the bundle keeps it (rows <phase>.<objective>._player_objective, ._incoming_sequence, ._completion_sequence, ._nav_point and ._object): done once a player has used the object. The object's binding row, the activity flag that lets the players use it and the interaction listener are all bound by the one import identifier the export gives that binding row, which is also the identifier of the placement object (see ${W}_interact). Open values: how long the incoming line may hold the objective is not known; 15 s is our placeholder. Our name for the class.`)}

player_objective _player_objective
sequence _incoming_sequence
sequence _completion_sequence
nav_point _nav_point
encounter_binding _object
activity_flag _activity_flag
interactable_incident_listener _incident_listener

def bind_button(identifier):
    _object.import_only_bind_object(identifier)
    _activity_flag.import_only_bind(identifier)
    _incident_listener.import_only_bind(identifier)

def is_complete():
    return _incident_listener.get_count() > 0

def announce():
    _incoming_sequence.start()
    _player_objective.set_incoming()
    sleep_until_timeout(_incoming_sequence.is_done(), 15)  # open value (see above)
    _player_objective.nav_point_activate_with_fallback(_object, _nav_point)
    _player_objective.set_active()
    _incident_listener.reset()
    _activity_flag.activate()

def finish():
    _activity_flag.clear()
    _player_objective.set_complete()
    _player_objective.nav_point_clear()
    _completion_sequence.start()
    sleep_until_timeout(_completion_sequence.is_done(), 15)  # open value (see above)
    _player_objective.clear()
`;

const INTERACT = `${HDR.trim()}
#
# es\\${W}\\${W}_interact.esu
#
${comment(`The button's placement as the bundle keeps it (rows <name>._object and <name>._object_filter): an object with an interactable bound to it, usable by the players holding the activity flag. The object and the flag are bound by the import identifier the export gives the button objective's binding row (the placement object row has none of its own). What using it does in the world is not written. Our name for the class.`)}

object _object
object_filter _object_filter
activity_flag _activity_flag
interactable _use

def user_import():
    _use.import_only_bind(_object)

def bind_button(identifier):
    _object.import_only_bind(identifier)
    _activity_flag.import_only_bind(identifier)

def arm():
    _object.create()
    _object_filter.add_players_with_activity_flag(_activity_flag)
    _use.set_enabled_player_filter(_object_filter)
    _activity_flag.activate()

def disarm():
    _activity_flag.clear()

def used():
    return _use.is_active()
`;

// ---- the audio bundle ---------------------------------------------------------------------------------------------------------
function audioBody(e) {
  const f = exportFacts();
  for (const [n] of HELLMOUTH_LINES) e.decl("sequence", n);
  for (const n of ["seq_music_intro", "seq_d_o2_s03", "seq_strength_music", "seq_d_o2_s05", "seq_d_o2_s06", "seq_d_o2_s07", "seq_music_ascent", ...LAUNCH_LINES]) e.decl("sequence", n);
  e.bools.push("hellmouth_done = false", "launch_stop = false");
  const steps = [];
  let prev = null;
  for (const [name, at] of HELLMOUTH_LINES) {
    if (prev) {
      const gap = at - prev[1], d = f.dur(prev[0]);
      if (gap >= d) steps.push(`    sleep_until(${prev[0]}.is_done())`, `    sleep(${round(gap - d)})  # open value: from one capture run`);
      else steps.push(`    sleep(${gap})  # open value: from one capture run`);
    }
    steps.push(`    ${name}.start()`);
    prev = [name, at];
  }
  return `def hellmouth_lines_done():
    return hellmouth_done

def cine_trigger_reached():
    launch_stop = true

def after_cinematic():
    seq_d_o2_s03.start()

def chamber_line_stop():
    seq_d_o2_s03.stop()

# The chamber's music and the ending's lines. They are rows of this bundle: the chamber and the last phase call these.
def strength_music_start():
    seq_strength_music.start()

def strength_music_mask(mask):
    seq_strength_music.set_switch_mask(mask)

def strength_music_stop():
    seq_strength_music.stop()

def strength_line():
    seq_d_o2_s05.start()

def ending_line():
    seq_d_o2_s06.start()

def ending_line_done():
    return seq_d_o2_s06.is_done()

def shard_line():
    seq_d_o2_s07.start()

def shard_line_done():
    return seq_d_o2_s07.is_done()

def ascent_music():
    seq_music_ascent.start()

# The Ghost's lines and the intro music, from the moment the party is ready. Each line waits for the one before to end (is_done) and then
# pauses the time one capture run shows between the two; those pauses are open values.
@startup()
script sc_audio_main():
    sleep_until(c_player_script_utilities.all_players_are_ready())
    seq_music_intro.start()
${steps.join("\n")}
    sleep_until(${prev[0]}.is_done())
    hellmouth_done = true
${LAUNCH_LINES.map((n) => `    ${n}.start()`).join("\n")}
    sleep_until(launch_stop)
${LAUNCH_LINES.map((n) => `    ${n}.stop()`).join("\n")}`;
}

// ---- the chamber bundle -------------------------------------------------------------------------------------------------------
function ritualBody(e) {
  const f = exportFacts();
  const gates = ["o_gate_rush", "o_gate_intro", "o_gate_selection", "o_gate_swords"];
  e.obj(...gates);
  e.decl("objective", "obj_strength_ch1");
  e.sq("sq_dark_ritual", "sq_thrall_exploders_a1", "sq_knights_a", "sq_troopers_a", "sq_thrall_exploders_b1", "sq_thrall_exploders_b2", "sq_knights_b", "sq_troopers_b", "sq_minibosses", "sq_thrall_miniboss", "sq_troopers_c");
  e.trig("pt_gate", "pt_gate_rush");
  for (const n of ["seq_wave_announce1", "seq_wave_announce3", "seq_ogreroar_close"]) e.decl("sequence", n);
  e.decl("hop_on", "ho_void_t01");
  e.bools.push(...WAVE_SQUADS.flatMap((sq) => [`never_${sq} = false`, `placed_${sq} = false`]), "first_wave_done = false", "waves_complete = false", "ritual_started = false", "wizards_gone = false");
  const m = (i) => `${AUDIO}.strength_music_mask(${MASKS[i]})`;
  const [m1, m2, m3, m4] = OV.musicPause;
  const [s1, s2, s3, s4] = OV.shardSteps;
  return `def begin_ritual():
    sc_ritual.wake()

# Called as the strength phase starts (and again when a hard wipe starts it over): no wave squad is placed any more, so no carry-on clock runs for it.
def reset_waves():
${RESET_WAVES}

def begin_waves():
    sc_waves.wake()

def begin_shard():
    sc_shard.wake()

def first_wave_cleared():
    return first_wave_done

def wizards_down():
    return wizards_gone

def all_waves_done():
    return waves_complete

def place_on_task(sq, task):
    sq.set_objective(obj_strength_ch1)
    sq.set_task(task)
    sq.place()

# A wave squad placed on its task is waited on until the client has reported it alive and it has fallen. A squad's alive_count() and its raw
# count (count_at_firing_area()) both answer the roster it was seeded with until a client report replaces it, so neither says the client ever
# reported it: was_reported_alive() does (a count above 0 for this placement; true for good once it was). A squad has fallen when credited kills
# took its alive_count() to 0, or when the client's raw count reads 0, and either has held for ${OV.waveGone} s (a squad that spawns in stages dips to 0;
# the host's alive_count() also follows the client's report, so a 0 alone cannot be told from a kill and both wait out the hold). A squad the
# client has not reported alive ${OV.neverReported} s after its placement (never reported, or reported only at 0) is carried on, with a script line naming it;
# once it was reported alive the wait has no cap. The watcher below is woken at the squad's placement and sets never_<squad>.
# sleep_until_dead_<squad>() returns 0 when its count held at 0, 1 when credited kills held alive_count() at 0 while the raw count was above 0, 2 when it was never reported alive in time;
# the caller writes the script line, so the line names the squad.
def wave_fell(sq):
    return sq.was_reported_alive() and (sq.alive_count() == 0 or sq.count_at_firing_area() == 0)

${WAVE_WAITS}

# The ogre squad is the wave's boss: the mission must not go on without it. It is waited on until the client has reported it alive
# (was_reported_alive(); no cap: a boss that is never reported is waited on for ever, and the log names it every ${OV.bossLog} s) and then until it has fallen (no cap either).
# It counts as fallen only once its count has read 0 for ${OV.ogreGone} s without a break after it was reported alive (stand-in, ours: a one-tick
# 0 between two readings above 0 is not a death, and no kill incident is waited on); a count above 0 in that time starts the wait again.
def sleep_until_boss_dead(sq):
    while not sq.was_reported_alive():
        sleep_until_timeout(sq.was_reported_alive(), ${OV.bossLog})
        if not sq.was_reported_alive():
            print("chamber: sq_minibosses (the ogre) has not been reported alive yet, waiting for it (no cap)")
    print("chamber: sq_minibosses (the ogre) was reported alive, waiting for it to fall")
    while true:
        sleep_until(sq.alive_count() == 0)
        print("chamber: sq_minibosses (the ogre) count reads 0, checking it stays at 0 for ${OV.ogreGone} s")
        sleep_until_timeout(sq.alive_count() > 0, ${OV.ogreGone})
        if sq.alive_count() == 0:
            break
        print("chamber: sq_minibosses (the ogre) count read above 0 again, still waiting for it to fall")
    print("chamber: sq_minibosses (the ogre) has fallen (count at 0 for ${OV.ogreGone} s)")

# The four gates exist from the start. The rush gate moves when its trigger fires, a pause later: the position value 1 is the one the
# other missions' gates are sent (read from a different mission's device, not from these rows). Stand-in (ours): if the trigger is never
# reported, the gate moves when the ritual starts, so a party is never shut out of the chamber.
@startup()
script sc_chamber_main():
${gates.map((g) => `    ${g}.create()`).join("\n")}
    sq_dark_ritual.set_objective(obj_strength_ch1)
    sleep_until(pt_gate_rush.is_triggered() or ritual_started)
    sleep(${OV.rushGatePause})  # open value: from one capture run
    o_gate_rush.set_device_position(1)

# The strength music starts when the party passes the gate and steps up with the ritual and the waves (the waves' steps are in sc_waves).
@startup()
script sc_strength_music():
    sleep_until(pt_gate.is_triggered())
    sleep(${m1})  # open value: from one capture run
    ${AUDIO}.strength_music_start()
    ${m(0)}
    sleep(${m2})  # open value: from one capture run
    ${AUDIO}.strength_line()
    sleep_until(sq_dark_ritual.alive_count() > 0)
    sleep(${m3})  # open value: from one capture run
    ${m(1)}
    sleep_until(specops_moon_anomaly.o_darkness.get_device_position() >= 0.5)
    sleep(${m4})  # open value: from one capture run
    ${m(2)}

# The three wizards cast on the shard; the first to fall breaks the casting. A squad's alive_count() is capped by the kill incidents the
# host credited (a count the client reports dropping does not lower it by itself), so with fewer incidents than members it never reaches 0:
# the wizards' fall is also read from the client's own raw count (count_at_firing_area(), the report alive_count() starts from). Stand-in
# (ours): the raw count at 0 after it was seen at the full number means the wizards are gone, whether or not enough kills were credited.
script sc_ritual():
    ritual_started = true
    wizards_gone = false  # a retry after a wipe starts the ritual again: the wizards must be seen and fall again
    sleep(${OV.ritualLead})  # open value: from one capture run
    place_on_task(sq_dark_ritual, ${T("cast")})  # which task is the wizards' is from one capture run
    sleep(${OV.anomalyPause})  # open value: from one capture run
    specops_moon_anomaly.arm()
    specops_moon_anomaly.cast_by(sq_dark_ritual)
    o_gate_intro.set_device_position(1)
    sleep_until(sq_dark_ritual.alive_count() >= ${f.wizardCount})
    sleep_until(sq_dark_ritual.alive_count() < ${f.wizardCount} or sq_dark_ritual.count_at_firing_area() < ${f.wizardCount})
    specops_moon_anomaly.set_position(0.5)  # extrapolated value (see the anomaly class)
    specops_moon_anomaly.break_cast()
    sleep_until(sq_dark_ritual.alive_count() == 0 or sq_dark_ritual.count_at_firing_area() == 0)  # nothing else waits on this: the phase takes the kill objective OR this flag
    wizards_gone = true
    print("chamber: the wizards were seen standing and are gone, the waves may start")

# The waves, in the order and with the gate moves one capture-timed run shows; the pauses are open values, the waits on a squad's death
# are not. Gate position 0 shuts a gate, 1 opens it (the same extrapolation as above).
script sc_waves():
    o_gate_intro.set_device_position(0)
    pt_gate.reset()
    sleep(${OV.ritualToWave})  # open value: from one capture run
    place_on_task(sq_thrall_exploders_a1, ${T("thrall")})
    o_gate_selection.set_device_position(1)
    seq_wave_announce1.start()
    ${m(3)}
    sleep(${OV.waveA2})  # open value: from one capture run
    place_on_task(sq_knights_a, ${T("knightsA")})
${MARK("sq_troopers_a")}
    place_on_task(sq_troopers_a, ${T("troopersA")})
${WAKE("sq_troopers_a")}
    sleep(${OV.retaskA})  # open value: from one capture run
    sq_troopers_a.set_task(${T("troopersARetask")})
    ${DEAD("sq_troopers_a")}
    first_wave_done = true
    sleep(${OV.afterA})  # open value: from one capture run
    place_on_task(sq_thrall_exploders_b1, ${T("thrall")})
    sleep(${OV.b2})  # open value: from one capture run
    place_on_task(sq_thrall_exploders_b2, ${T("thrall")})
    o_gate_intro.set_device_position(1)
    seq_wave_announce3.start()
    ${m(4)}
    sleep(${OV.b3})  # open value: from one capture run
${MARK("sq_knights_b")}
    place_on_task(sq_knights_b, ${T("thrall")})
${WAKE("sq_knights_b")}
${MARK("sq_troopers_b")}
    place_on_task(sq_troopers_b, ${T("troopersB")})
${WAKE("sq_troopers_b")}
    sleep(${OV.retaskB})  # open value: ours (wave a's pause)
    sq_troopers_b.set_task(${T("troopersBRetask")})  # the second wave is retasked as the first is, by the clock, so it enters the room without the party walking to it
    ${DEAD("sq_knights_b")}
    ${DEAD("sq_troopers_b")}
    sleep(${OV.roar})  # open value: from one capture run
    seq_ogreroar_close.start()
    sleep(${OV.ogre})  # open value: from one capture run
    place_on_task(sq_minibosses, ${T("ogre")})
    o_gate_swords.set_device_position(1)
    ${m(5)}
    sleep(${OV.miniboss})  # open value: from one capture run
    place_on_task(sq_thrall_miniboss, ${T("thrall")})
    sleep(${OV.troopersC})  # open value: from one capture run
    place_on_task(sq_troopers_c, ${T("troopersC")})
    sleep_until_boss_dead(sq_minibosses)
    sleep(${OV.afterOgre})  # open value: from one capture run
    sq_troopers_c.kill()
    ho_void_t01.clear_filter()
    ${m(6)}
    waves_complete = true

# The end of the ritual: the anomaly rises, then the aura, the shard and the darkness are taken away.
script sc_shard():
    sleep(${s1})  # open value: from one capture run
    specops_moon_anomaly.set_position(1)  # extrapolated value (see the anomaly class)
    sleep(${s2})  # open value: from one capture run
    specops_moon_anomaly.o_wizard_aura.delete_object()
    sleep(${s3})  # open value: from one capture run
    specops_moon_anomaly.o_traveler_shard.delete_object()
    sleep(${s4})  # open value: from one capture run
    specops_moon_anomaly.o_darkness.delete_object()`;
}

function phases() {
  const f = exportFacts();
  return [
    {
      name: "phase_2_hellmouth",
      region: "hellmouth",
      short: "the Hellmouth interactions (the start)",
      comment: `the start, so once the party is ready the activity goes live here. One objective, a multiple interaction (four binding rows of its own, not written; it has no trigger): active in slice 16 a pause after the party is ready, while the Ghost's lines run (the audio bundle ${AUDIO}). What the four interactions are and what completes the objective are not observed. The project's own capture-timed run clears it by the clock; this script does not copy that clock: it waits for the Ghost's last Hellmouth line (a game condition, the end of the audio bundle's chain) and then the pause that run shows, with a cap in case the audio bundle never runs. No player condition is known for this objective: that is open. The pauses are open values, from one capture run.`,
      objectives: ["obj_m5_multi_interact"],
      decls: [["location", "hellmouth"]],
      encs: [AUDIO],
      body: `${READY}
sleep(${OV.hellmouthLead})  # open value: from one capture run
obj_m5_multi_interact.announce()
sleep_until_timeout(${AUDIO}.hellmouth_lines_done(), ${OV.hellmouthCap})  # the cap is an open value, ours
sleep(${OV.hellmouthAfterLine})  # open value: from one capture run
obj_m5_multi_interact.finish()`,
    },
    {
      name: "phase_goto_launchtubes",
      region: "hellmouth",
      short: "goto the launch tubes",
      comment: `the walk to the launch tubes. One objective, goto (the trigger has no volume row and is bound to the phase's location row, launchtubes): one run of the live capture shows it served in slices 16, 48 and 24. The phase stays in region hellmouth (16) so the client walks 16, 48, 24 as that run does.`,
      objectives: ["pf_objective_goto"],
      areas: { pf_objective_goto: "launchtubes" },
      decls: [["location", "launchtubes"]],
      body: `pf_objective_goto.announce()
sleep_until(pf_objective_goto.reached())
pf_objective_goto.finish()`,
    },
    {
      name: "phase_3_launchtubes",
      region: "launchtubes",
      short: "the cinematic trigger",
      comment: `the launch tubes. One objective, the cinematic trigger (a volume with its own trigger), active in slice 24 a pause after the phase starts; the party then enters slice 25, the cinematic. The Ghost's launch tube lines (the audio bundle) stop when the trigger is reached. The pause is an open value, from one capture run.`,
      objectives: ["pf_obj_cine_trigger"],
      encs: [AUDIO],
      body: `sleep(${OV.tubesLead})  # open value: from one capture run
pf_obj_cine_trigger.announce()
sleep_until(pf_obj_cine_trigger.reached())
${AUDIO}.cine_trigger_reached()
pf_obj_cine_trigger.finish()`,
    },
    {
      name: "phase_cinematic",
      region: "launchtubes",
      short: "the cinematic (inferred)",
      comment: `the cinematic. Inferred: one run of the live capture shows the party in slice 25, a slice of the same region as 24 that holds the door device (o_door_device) changing and returns to 24; this phase row holds the door device and the cinematic (pf_cine_110a_mrt) and no objective, so it is placed here. The cinematic starts a pause into the phase (open value, from one capture run) and the phase ends when it is done (a player watching or skipping it). What the door device does is not written. The gates of the launch tubes open here (ours), so they are open in the list the client gets when it comes back to 24: opened after the cinematic, in front of a party that already stood there, the temple's door stayed shut (a tester's session, 23 Dec), while The Wakening's same gates, opened before the party arrives, are open.`,
      objectives: [],
      encs: [TUBES],
      decls: [["object", "o_door_device"]],
      instances: [[`${W}_cutscene`, "pf_cine_110a_mrt"]],
      body: `sleep(${OV.tubesLead})  # open value: from one capture run
pf_cine_110a_mrt.play()
sleep_until(pf_cine_110a_mrt.done())`,
    },
    {
      name: "phase_goto_strength",
      region: "launchtubes",
      short: "goto Strength",
      comment: `the way to Strength, back in slice 24 (not 88: a phase placed in 88 would move the client out of the cinematic's slice set across bubbles; the party walks to 88 as the live capture shows). It waits for the party to be ready after the cinematic, then starts the Ghost's line for the walk (the audio bundle). One objective, goto (the trigger has no volume row and is bound to the phase's location row, strength): active in 24 and done after the party enters 88. The line stops when the objective is reached. The launch tubes squads of ${TUBES} that one run of the live capture shows activate in slice 24 during it (the court, the tube and the end squads, in the order that run shows) are placed as the objective starts (ours: that they belong to it, and whether they must die, is not observed).`,
      objectives: ["pf_objective_goto"],
      areas: { pf_objective_goto: "strength" },
      decls: [["location", "strength"]],
      encs: [TUBES, AUDIO],
      body: `sleep_until(c_player_script_utilities.all_players_are_ready())
${AUDIO}.after_cinematic()
pf_objective_goto.announce()
${TUBES}.place_tubes()
sleep_until(pf_objective_goto.reached())
${AUDIO}.chamber_line_stop()
pf_objective_goto.finish()`,
    },
    {
      name: "phase_strength_start",
      region: "strength",
      short: "the ritual trigger",
      hardWipe: true,
      comment: `the entry to Strength. A hard wipe resets this phase (the annotation is the one the chamber phases carry). One objective, the ritual trigger (a volume with its own trigger), active in slice 88. The two squads of ${STR} that one run of the live capture serves on the entry to 88 (sq_cave_ledge and sq_hall) are placed as the objective starts (ours; whether they must die is not observed).`,
      objectives: ["pf_obj_ritual_trigger"],
      encs: [STR],
      body: `pf_obj_ritual_trigger.announce()
${STR}.place_entry()
sleep_until(pf_obj_ritual_trigger.reached())
pf_obj_ritual_trigger.finish()`,
    },
    {
      name: "phase_4_strength",
      region: "strength",
      short: "kill, the jammer",
      hardWipe: true,
      comment: `the ritual. A hard wipe resets this phase. The ritual wakes at the start of the phase (the chamber bundle ${RITUAL}: three wizards placed on their casting task, the anomaly objects created, the first wizard to fall moving the anomaly). The kill objective counts ${f.wizardCount} deaths of the squad whose import identifier the export gives (${f.wizardIdent}, the identifier of sq_dark_ritual and of the objective's binding row), with a progress counter from 0, and the climax trigger group is on while it counts. When it is complete the waves start and the jammer objective goes up (its nav point is the phase's damage action point); the jammer is done a pause after the last wave. The kill needs the client's kills, which the activity host does not send (see the script host's README), and fewer than ${f.wizardCount} credited kills never complete it: the phase also goes on once the wizards were seen standing and their raw count reads 0 (ours). The second wave's troopers are retasked by the clock like the first's (ours), and the waits on the wave squads (sq_troopers_a, sq_knights_b, sq_troopers_b) end only after the client reported the squad alive (was_reported_alive()): when credited kills took its alive count to 0, or its raw count read 0 for ${OV.waveGone} s (either held for that long). A squad reported alive has no cap; a squad the client has not reported alive ${OV.neverReported} s after its placement (neverReported: never reported, or reported only at 0) is carried on with a script line. The ogre's wait has no cap and no carry-on, so the mission does not complete without the ogre having been reported alive and fallen, and it counts as fallen once its count has read 0 for ${OV.ogreGone} s after it was reported alive (ours), and its script lines name it every minute while it waits. Each wait of the last fight writes a script line when it starts and when it ends, naming what released it (kill objective, wizards down, count at 0, credited kills, never reported). The wave pauses and the tasks of the waves' squads are open values from one capture-timed run; the gates move as the chamber script says.`,
      objectives: ["pf_gen_obj_jammer"],
      decls: [["trigger_group", "tg_moon_m5_climax_so"], ["nav_point", "ap_obj_4_damage"]],
      instances: [[`${W}_kill_nav`, "pf_objective_kill"]],
      userImport: [`pf_objective_kill.bind_kill("${f.wizardIdent}", ${f.wizardCount})`],
      encs: [STR, RITUAL],
      body: `${RITUAL}.reset_waves()
${RITUAL}.begin_ritual()
pf_objective_kill.announce()
tg_moon_m5_climax_so.activate()
print("chamber: waiting for the wizards: the kill objective complete or the wizards down")
sleep_until(pf_objective_kill.is_complete() or ${RITUAL}.wizards_down())
if pf_objective_kill.is_complete():
    print("chamber: the ritual wait released by the kill objective")
else:
    print("chamber: the ritual wait released by the wizards down (seen standing, count at 0)")
pf_objective_kill.finish()
${RITUAL}.begin_waves()
pf_gen_obj_jammer.announce()
pf_gen_obj_jammer._player_objective.nav_point_activate(ap_obj_4_damage)
print("chamber: waiting for the first wave (sq_troopers_a) to fall")
sleep_until(${RITUAL}.first_wave_cleared())
print("chamber: the first wave wait released (see the line for sq_troopers_a: count at 0, credited kills or never reported)")
print("chamber: waiting for the second wave, the ogre and the last troopers")
sleep_until(${RITUAL}.all_waves_done())
print("chamber: the last fight wait released, the ogre has fallen")
sleep(1)  # open value: from one capture run
pf_gen_obj_jammer._player_objective.nav_point_clear()
pf_gen_obj_jammer.finish()
tg_moon_m5_climax_so.deactivate()`,
    },
    {
      name: "phase_strength_complete",
      region: "strength",
      short: "the button (the end)",
      outro: true,
      comment: `the end. One objective, the button: the objective's binding row, the placement object (pf_placement_button_a), the activity flag and the interaction listener are all bound by the import identifier the export gives the objective's binding row (${f.buttonIdent}); it is done once a player has used it. Then the ending as one capture-timed run shows it: the Ghost's line, the strength music stopped and its mask stepped to its last value, the objective cleared, the shard sequence (the chamber bundle: the anomaly rises, the aura, shard and darkness are deleted), the last line, the ascent music, and the activity completes. Each pause is an open value from one capture run; the lines are waited on by their is_done(). The lifetime then ends the game after the results (30 is the 56578 reference's value, the one the #506 scripts use too). Using the button needs D1_AH_SCRIPTS_INTERACTABLE on the activity host.`,
      objectives: [],
      decls: [],
      instances: [
        [`${W}_button_nav`, "pf_objective_button_a"],
        [`${W}_interact`, "pf_placement_button_a"],
      ],
      userImport: [`pf_objective_button_a.bind_button("${f.buttonIdent}")`, `pf_placement_button_a.bind_button("${f.buttonIdent}")`],
      encs: [RITUAL, AUDIO],
      body: `pf_objective_button_a.announce()
pf_placement_button_a.arm()
sleep_until(pf_objective_button_a.is_complete())
sleep(${OV.pressToLine})  # open value: from one capture run
${AUDIO}.ending_line()
sleep_until(${AUDIO}.ending_line_done())
sleep(${OV.afterLine})  # open value: from one capture run
${AUDIO}.strength_music_stop()
${AUDIO}.strength_music_mask(${MASKS[7]})
sleep(${OV.afterLine})  # open value: from one capture run
pf_objective_button_a.finish()
${RITUAL}.begin_shard()
sleep(${OV.shardToLine})  # open value: from one capture run
${AUDIO}.shard_line()
sleep_until(${AUDIO}.shard_line_done())
sleep(${OV.ascentPause})  # open value: from one capture run
${AUDIO}.ascent_music()
set_activity_complete()`,
    },
  ];
}

let cached;
export const spec = {
  world: W,
  generic: true, // the gates driven in the chamber script are the only door code there: the generic door and squad rules apply to the rest
  phaseBundle: W,
  start: ["hellmouth", "phase_2_hellmouth"],
  pad: 26,
  extraClasses: [
    [`${W}_interact`, INTERACT],
    [`${W}_button_nav`, BUTTON_CLASS],
    [`${W}_kill_nav`, KILL_CLASS],
    [`${W}_cutscene`, CUTSCENE_CLASS(W)],
    [`${W}_anomaly`, ANOMALY],
  ],
  encountersComment: `The encounters are the mission's own bundles: ${STR} in the file named for its bundle (the FNV-1 of the file name is the bundle's group id; the name was recovered by hashing candidates against the export's group ids, see the README) and three without a name found, each a file named for its group id (the launch tubes, the chamber and the sequence bundle with the Ghost's lines and the music). Which phase and objective a squad belongs to is ours, except where the README says the order is capture-timed; every pause that comes from one run is marked open in the scripts.`,
  rootComment: `Chamber of Night (world ${W}; activity 180 and the activities that name the same world). The root starts nothing of its own: it declares the eight phase rows of its bundle (named ${W}: the FNV-1 of that name is the bundle's group id) in the order they are played, and each phase is the mission file beside it. Authored for this project from the rows of the content export; the start slice, the objective order and the slice sequence come from one run of the live capture (Xbox 360, build 51539) of this same world (provenance label capture); the chamber's flow, its waves, its gates, the Ghost's lines and the music follow one capture-timed run of the project's own (every timing from it is an open value, marked so); the place of the cinematic phase (phase_cinematic) is inferred from the slice that run shows. It is not Bungie's script (see the README beside the scripts). The bundle lists the phases in no order. Checkpoints are not written.`,
  regionsComment: `The regions are the slice sets' own (FNV-1 of the names equals the region hashes: accelerator is slice set 8, hellmouth 16, launchtubes 24 and 25 (one hash for both), strength 88). One run of the live capture (Xbox 360, build 51539; label capture) shows the party start in slice 16 and move 16, 48, 24, 25 (the cinematic), 24, 88. A phase's region here is the slice its first objective is served in in that run (the goto to Strength stays in launchtubes: the party walks on to 88 as that run shows). The capture is of one run: it gives the order and the slices, not timings.`,
  sliceNote: "# slices: one run of the live capture (Xbox 360, build 51539); test targets, not constants",
  get phases() {
    cached ??= phases();
    return cached;
  },
  encounters: [
    {
      bundle: TUBES,
      id: 0x43f9e8c3,
      header: `The launch tubes: the bundle 0x43f9e8c3 (slice set 24; no name found for it). Written: the eleven squads one run of the live capture shows activate in slice 24, in that order (the low and high court squads, the tube shuttle, front, rear and thralls, and the end squads). Not written: the other court, hold-point, gate and end squads, the triggers and the monitor, the squad groups (the rows list no children) and the ogre roar sequence: one run of the live capture does not show them change and what places them is not in the rows. The gate objects (o_gate_exit, o_gate_intro, o_gate_blocker) are opened by the generic stand-in in the first phase that lists the bundle, the cinematic.`,
      body(e) {
        return `def place_tubes():
${TUBE_SQUADS.map((n) => `    ${e.P(n)}`).join("\n")}`;
      },
    },
    {
      bundle: STR,
      header: `Strength: the bundle ${STR} (slice set 88). The squads, their tasks and the order of the approach are the 56578 reference notes' (every task is a task of obj_strength_m5 in the export), written here from tables. Entering the bubble: the ledge, the hall and the annex troopers go in on their tasks; a cutter flies in, the cave floor is tasked while it is there and dropped from it, the cutter leaves, and once it is gone the tower and the bridge go in and the wave is announced. Each thrall rush is a second after its own volume. The sequence starts as the entry phase does, not on the bubble volume: the host drops a report of a volume crossed before the phase started (ours). The cutter's and the drop's timings are the reference's; the wait for the cutter to be gone is the reference's own (it has no cap there) with a safety net of ours that cannot release before a cutter could have flown its exit path. The thrall rushes wait for their volumes with no cap. Not written: the cave thrall, the annex ogre and the intro and guard volumes (the reference places none of them). The gate objects (o_gate_rush, o_gate_intro, o_gate_selection, o_gate_selection_b) are opened by the generic stand-in; o_m3_doors is left closed (nothing in the rows or the script says what it is).`,
      extraDecls: ["c_command_script __cs"],
      body(e) {
        e.sq(...ENTRY.map(([n]) => n), ...LATE.map(([n]) => n), "sq_cave_floor", ...RUSH.map(([n]) => n), "sq_cutter");
        e.member("sq_cutter__pilot");
        e.decl("control_point_set", "cps_cutter_1_entry");
        e.decl("control_point_set", "cps_cutter_1_exit");
        e.decl("sequence", "seq_wave_announce1");
        e.trig(...RUSH.map(([, pt]) => pt));
        const field = (list) => list.map(([n, t]) => `    field(${n}, "${t}")`).join("\n");
        const rush = RUSH.map(([n, pt], i) => `script rush_${i}():
    sleep_until(${pt}.is_triggered())
    sleep(1)
    field(${n}, "${RUSH_TASK}")`).join("\n\n");
        return `def field(sq, task):
    arm_squad(sq)
    sq.set_task(task)
    sq.place()

${SHIP_RUNTIME}

def place_entry():
    approach.wake()
    rush_0.wake()
    rush_1.wake()

script approach():
${field(ENTRY)}
    ${flyIn("sq_cutter__pilot", "cps_cutter_1_entry", CUTTER_IN)}
    sleep(8)
    arm_squad(sq_cave_floor)
    sq_cave_floor.set_task("0x8231A2B3")
    sleep(2)
    sq_cutter__pilot.drop_squad(sq_cave_floor)
    sleep(3)
    ${flyOut("sq_cutter__pilot", "cps_cutter_1_exit", CUTTER_OUT)}
    ${awaitGone("sq_cutter")}
${field(LATE)}
    seq_wave_announce1.start()

${rush}`;
      },
    },
    {
      bundle: RITUAL,
      id: RITUAL_ID,
      header: `The chamber: the bundle 0xd53aaa20 (slice set 88; no name found for it). Written: the four gate objects (o_gate_rush, o_gate_intro, o_gate_selection, o_gate_swords) with their moves, the dark ritual squad (sq_dark_ritual) and the anomaly prefab (specops_moon_anomaly: o_darkness, o_traveler_shard, o_wizard_aura, its wizard-cast filter and hop-on), the waves (the exploders, knights and troopers of a and b, the minibosses, the thrall miniboss and the last troopers) with the announce sequences, the ogre's roar, the Void hop-on's filter clearing, the strength music and its switch masks, and the leftover troopers' kill. Every squad is placed on a task of the bundle's one AI objective: which task goes with which squad is one capture-timed run's reading (the tasks themselves are the export's; open). Device positions: 1 opens a gate, 0 shuts it; the value is the one other missions' devices are read with, not read from these rows. Not written: sq_thrall, sq_thrall_intro, sq_thrall_exploders_a2 and _b3, sq_minibosses_tier2, the lasers, ghosts and the damage void, the hazard filter, the action points and the squad groups: nothing says what places them. Which of the squads of the waves the client reports and how is not known here.`,
      extraDecls: [`${W}_anomaly specops_moon_anomaly`, `encounter_handle ${AUDIO}`, ...WAVE_SQUADS.map((sq) => `int gen_${sq} = 0`)],
      body: ritualBody,
    },
    {
      bundle: AUDIO,
      id: 0xf385d0ca,
      header: `The Ghost's lines and the music: the bundle 0xf385d0ca (no name found for it; 37 rows, 24 of them sequences). Written: the Hellmouth lines in order (each waits for the one before to end, then pauses the time one capture-timed run shows), the launch tubes lines (started together, stopped when the cinematic trigger is reached), the cinematic's after-line and the intro music. The strength music and the ending's lines are driven from the chamber bundle and the last phase (they name these sequence rows). Not written: seq_d_o1_s03, s05, s06, s07, s09, seq_d_o2_s02, s04, s052 and the nine volumes beside them (nothing says when they start). The lines are heard only if the client plays the sequence rows the host sends; the stop and switch-mask calls do not reach the client yet (the activity host drops them).`,
      body: audioBody,
    },
  ],
};

if (process.argv[1]?.endsWith("moon_m5.mjs")) console.log(JSON.stringify(build(spec)));
