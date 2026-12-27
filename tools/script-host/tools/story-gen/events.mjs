// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The public events of the ambient worlds (ambient.mjs writes them beside the squad groups). An event is a prefab: the same
// rows below `pf_event_<kind>[n].` in every area that has it, so one script a kind does for all. Written so far: the
// extraction crews (`pf_event_dropship_multipoint_fallen`) and the Warsat (`pf_event_countdown_*`). What an event does is ours, from the names of its rows, what a
// recorded patrol shows of one (notes/d1-live-captures-patrol-tower-2026-11-06.md: how long after the area's start it comes,
// its first half minute, its tiers) and what players wrote down of it in 2014 (the crews, their clocks, the Warsat's bar).
import { HDR, comment } from "../strike-gen/lib.mjs";

export const FIRST = 465; // capture: an instance's first event was announced 463 and 472 s after the instance started
export const NEXT = 480; // open value (ours): from an event's end to the next one; no recording has a second event
export const COMING = 20; // capture: 13 and 31 s from the announcement to the start
export const MEET = 60; // players' notes: a minute to get to the first drill
export const CREWS = [90, 60, 60]; // players' notes: a minute and a half for the first crew, a minute for each after it
export const LATE = 15; // open value (ours): seconds left when the Ghost says that time is running out
export const BODIES = 7; // players' notes: 6 to 8 at a drill; the content has no count
export const SHOWN = 8; // open value (ours): seconds the result stays on the screen
export const LEAVE = 10; // open value (ours): seconds an object has for its way out before it is deleted
// Recorded (strike-gen/recorded_positions.mjs): what the event's objects are told. A drill is made at 0 and works at 0.2; it and
// its cover leave at 0.4, and at 0.3 from the event's last site. Which of the two a lost event has is ours, and so is the Ketch's
// one position being its way out. An object keeps its position when it is made again, so each goes back to 0 once it is deleted.
export const WORKS = 0.2;
export const PACKS_UP = 0.4;
export const LAST_PACKS_UP = 0.3;
export const BEACON_OUT = 1;
export const KETCH_OUT = 0.1;

// The Warsat.
export const FALLS = 13; // capture: from the announcement to the start (2731 to 2744 s)
export const DEPLOY = 60; // players' notes: a minute to deploy a Ghost
export const DEFEND = 240; // players' notes: four minutes; capture: a silver one was over 242 s after the player came
export const FULL = 100; // players' notes: the bar goes to 100
export const SECONDS_EACH = [1.8, 1.2, 0.9]; // open values (ours): seconds for one of the hundred with one, two, three or more players in the circle
export const OVERFULL = 125; // ours: by our own count this full, the bar counts as full without the game's word
export const SILVER = 66; // open value (ours): what the bar has to have for silver when the time is up
// What the original's scripts tell enemies who are to go (recorded in its raids; every kind of enemy here has it in its lists): they
// fade away. One raid goes on 4.8 s after it told them, and whoever is still there after FADING s is taken away.
export const FADES = "temper_despawn";
export const FADING = 6; // ours
export const WAVE = 6; // open value (ours): enemies in a wave; the content has two to four kinds in each and no count
export const GAP = 25; // open value (ours): the longest wait from a wave's arrival to the next one
export const SIDE_WAVE = 4; // open value (ours): the same of one of two factions, which come at the same time
export const CATCHES = 1; // ours: how long a ship that came in at its point is held back (flight())
export const RISES = 4; // ours: how long a Skiff that came in at its point flies to it before its doors open (flight())
export const STAYS = 20; // ours: the longest it is held there while its squad gets out
export const TURNS = 5; // ours: how long a Skiff has to turn the way its point faces (flight())
export const SINKS = 3; // ours: the longest a ship that came straight down flies on towards its point (LOWER); the game stops it some 10 m from it
export const GLIDES = 3; // ours, seen in the game: how long a ship glides on after it came in
// Recorded, as above: the Warsat falls at 0, lies at 0.1, sends at 0.2 and is taken up at 0.3; its cover has all but the third.
export const LIES = 0.1;
export const SENDS = 0.2;
export const GONE = 0.3;

// The extraction crews' sites by world, bundle and variation: the last marker of a site's way in and of its way out (content).
const three = [[1, 5], [1, 5], [1, 5]];
export const DRILLS = {
  ambient_cosmo: { "358ebae1": [three, three], ed3c5b0a: [three, three], "0eac8b67": [three, three] },
  ambient_moon: { "25211add": [[[1, 1], [1, 1], [2, 1]]], e95e66c4: [[[3, 1], [1, 1], [1, 1], [3, 1]]] },
  ambient_venus: { "5617fd19": [three] },
};
const PREFAB = "pf_event_dropship_multipoint_fallen";

// The Fallen Walker.
export const TIME = 300; // players' notes: five minutes to destroy it
export const NEARLY = 0.25; // open value (ours): with so much health left when the time is up it is silver ("almost"), with more bronze
export const SHANKS = [0.7, 0.35]; // open values (ours): the Walker lets its Shanks out with so much health left; the content has places for three
export const FODDER = [6, 4]; // open values (ours): enemies that a ship brings, of the light squad and of the one with a Captain or a Servitor
export const BETWEEN = 60; // open value (ours): the longest wait from one ship with enemies to the next
export const PAUSE = 15; // open value (ours): and the shortest, once the last ones are beaten
// by world and bundle: how many places it has for it
export const WALKERS = { ambient_cosmo: { "7c2845cf": 3 }, ambient_moon: { c37ff456: 1 }, ambient_venus: { "5617fd19": 1 } };
const WALKER = "pf_event_tank_drop";

// The Warsats by world and bundle: the prefab, how many of it, its ships and the order that has a wave come close (content).
// `only`: ships bring every wave; else every second one, and the others have a place of their own on the ground.
const [SKIFF, HARVESTER, TOMB_SHIP, CLOUD] = ["skiff", "harvester", "tomb_ship", "cloud"];
const [POINT, ABOVE, OVER, AWAY] = ["", "_above", "_over", "_away"]; // at its point; as far above it as a ship glides; some 10 m above it; at a place of its own (`lands`)
const [LOWER, AT, SHORT] = ["comes_lower", "comes_down_at", "comes_short"]; // `others`
const [IN, INNER] = ["0x4A8F6E4D", "inner"]; // the first by its hash: its name was not found
// `from`: where its ships begin (flight()). `waves`: how many of the content's waves come (ours). The last ones are left out where
// one of their enemies has some ten times the health of the others of his kind: he outlasts the event. `first`: the first of its points
// that a ship comes to.
const drops = (count, ship, ships, order, from = POINT, waves = 8) => ({ prefab: "pf_event_countdown_dropship", count, ship, ships, order, from, waves });
const only = (count, ship, ships, order, from = POINT, waves = 8) => ({ prefab: "pf_event_countdown_dropship_only", count, ship, ships, order, only: true, from, waves });
// `lands` (AWAY): the ships of each variation, one or two that take turns, as [its point, the row of a control point set, the marker of
// it that it begins at, whether it has to turn]. In footage of the original game the Skiffs hang in the air right at their points, and as
// they glide on here, each begins where its glide ends near its point: some 13 m from it. One that comes from another side is then turned
// the way its point faces. A way has two or three markers, not one for every place its curve goes through; there is none past the last.
// `others`: of each variation, the ships that come another way than the rest, by what was seen in the game, as [the ship, how, ..]:
// LOWER, straight down where it begins, and then a little closer to its point: a glide took it right over the Warsat, too low;
// AT, straight down at a marker of a row: its own glide took it so far off that its enemies landed on a wreck, and it has no place of
// its own that would do, so it takes one that the area's other public event has for a Skiff;
// SHORT, the shorter glide, from where it begins: the longer one took it nearly over the Warsat.
// Two factions: each side's transport, and the points it comes to. A Skiff that faces the Warsat from its point slides on over it, and
// from the side it stands too far off (both seen in the game): it has the point between the two, and the other side one across from it.
// `rest`: so many seconds more before a side's next transport. Whoever beats the waves fast had one of either side every ten seconds.
const factions = (a, b, waves = 4, rest = 0) => ({ prefab: "pf_event_countdown_2factions", count: 1, sides: { a, b }, waves, rest });
export const WARSATS = {
  ambient_cosmo: {
    "358ebae1": [{ ...only(2, SKIFF, 3, IN, ABOVE), others: [[], [[0, LOWER], [2, AT, `${PREFAB}[1].pf_point[0].cps_dropship_point_exit`, 0]]] }],
    "0eac8b67": [drops(1, SKIFF, 3, IN, OVER)],
    d2c22dcf: [factions([SKIFF, 0], [TOMB_SHIP, 3], 3, 12)],
  },
  ambient_moon: {
    "25211add": [{ ...drops(3, SKIFF, 3, INNER, AWAY, 6), lands: [
      [[1, "pf_event_countdown_dropship[2].pf_point[2].cps_dropship_point_enter", 0], [2, `${PREFAB}[0].pf_point[2].cps_dropship_point_exit`, 0, true]],
      [[1, `${PREFAB}[0].pf_point[0].cps_dropship_point_exit`, 0, true]], // it has no third point
      [[2, "pf_event_countdown_dropship[2].pf_point[2].cps_dropship_point_enter", 0]],
    ] }],
    c37ff456: [{ ...drops(1, SKIFF, 3, IN, OVER), first: 1 }, only(1, SKIFF, 3, IN, OVER)], // the first point is right beside the Warsat
    e95e66c4: [factions([SKIFF, 0], [TOMB_SHIP, 3, 1], 3)],
  },
  ambient_mars: {
    "9f5429a5": [{ ...drops(1, HARVESTER, 3, IN), others: [[[2, SHORT]]] }],
    a15f3eaf: [factions([HARVESTER, 2, 0], [CLOUD])],
    c46e75ef: [only(1, HARVESTER, 3, IN)],
  },
};
// How a ship comes to its one place and goes again: the "dropship" ability's names, as in ambient.mjs. A cloud only stands there.
const HOVERS = { [SKIFF]: ["enter_45_stop", "0x63C56F3B"], [HARVESTER]: ["enter_45_stop", "0x63C56F3B"], [TOMB_SHIP]: ["enter_1", "exit_1"] };

const head = (world, name) => `${HDR}#\n# es\\${world}\\${name}\n#\n`;
const OURS = "Generated (tools/script-host/tools/story-gen/events.mjs). Row: the names. The order of things is ours. Not Bungie's script.";

// Whether a group of a bundle's squads is an event written here (ambient.mjs says so in its README).
export function isWritten(world, hex, group) {
  const at = /^(\w+)\[(\d+)\]$/.exec(group);
  const count = at?.[1] === PREFAB ? DRILLS[world]?.[hex]?.length : at?.[1] === WALKER ? WALKERS[world]?.[hex] : WARSATS[world]?.[hex]?.find((w) => w.prefab === at?.[1])?.count;
  return Number(at?.[2]) < (count ?? 0);
}
const kind = (world, sites) => `${world}_event_crews_${sites.length}`;

function presetText(world) {
  return `${head(world, `${world}_event_crews_preset.esu`)}${comment(`What is said and shown of the extraction crews (rows <event>.pf_preset.*): the objective, the Ghost's lines and the music. ${OURS}`)}

player_objective po_event_dropship_multipoint
sequence seq_glimmer_announce
sequence seq_glimmer_engage
sequence seq_glimmer_update_wave_generic
sequence seq_glimmer_ending_time_generic
sequence seq_glimmer_complete_gold
sequence seq_glimmer_complete_silver
sequence seq_glimmer_complete_bronze
sequence seq_glimmer_complete_failure
sequence seq_glimmer_music1

def announce():
    po_event_dropship_multipoint.set_incoming()
    seq_glimmer_announce.start()

def clock(seconds):
    po_event_dropship_multipoint.timer_activate(seconds)
    po_event_dropship_multipoint.timer_start()

# The original's tiers: all of it gold, less of it silver and bronze (0 none, 1 bronze, 2 silver, 3 gold; the split is ours).
def result(crews):
    seq_glimmer_music1.stop()
    po_event_dropship_multipoint.set_public_event_tier(crews)
    if crews == 0:
        po_event_dropship_multipoint.set_failed()
        seq_glimmer_complete_failure.start()
    else:
        po_event_dropship_multipoint.set_complete()
        if crews == 3:
            seq_glimmer_complete_gold.start()
        elif crews == 2:
            seq_glimmer_complete_silver.start()
        else:
            seq_glimmer_complete_bronze.start()
`;
}

function siteText(world) {
  return `${head(world, `${world}_event_crews_site.esu`)}${comment(`One drill site of the extraction crews (rows <event>.pf_point[n].*): its crew, its drill, the beacon over it, the cover around it and the volume that tells who came. ${OURS}`)}

squad sq_event_dropship_troops
objective obj_event_dropship_pt
object o_event_dropship_beacon_pt
object o_event_fiction_device_temp
static_array<object, 7> o_dropship_cov
trigger_volume cv_event_dropship_pt
player_trigger pt_event_dropship bind(cv_event_dropship_pt)
control_point_set cps_dropship_point_enter
control_point_set cps_dropship_point_exit

bool leaving = false

def arm():
    sq_event_dropship_troops.set_objective(obj_event_dropship_pt)
    sc_gone.wake()

# The objective has two orders, by name (content): "task" holds the crew at its drill, "exit" sends it away.
def hold():
    sq_event_dropship_troops.set_task("task")

def mark():
    o_event_dropship_beacon_pt.create()
    pt_event_dropship.reset()

def set_up():
    o_event_fiction_device_temp.create()
    for cover in o_dropship_cov:
        cover.create()

def work():
    o_event_fiction_device_temp.set_device_position(${WORKS})

def met():
    return pt_event_dropship.is_triggered()

def beaten():
    return sq_event_dropship_troops.held_down(1)

# A crew that was not beaten leaves; the drill and the cover around it pack up at once (recorded: the positions).
def over(last):
    way = ${PACKS_UP}
    if last:
        way = ${LAST_PACKS_UP}
    if not beaten():
        sq_event_dropship_troops.set_task("exit")
    o_event_dropship_beacon_pt.set_device_position(${BEACON_OUT})
    o_event_fiction_device_temp.set_device_position(way)
    for cover in o_dropship_cov:
        cover.set_device_position(way)
    pt_event_dropship.disable()
    leaving = true

script sc_gone():
    while true:
        sleep_until(leaving)
        leaving = false
        sleep(${LEAVE})  # open value, ours
        o_event_dropship_beacon_pt.delete_object()
        o_event_dropship_beacon_pt.set_device_position(0)
        o_event_fiction_device_temp.delete_object()
        o_event_fiction_device_temp.set_device_position(0)
        for cover in o_dropship_cov:
            cover.delete_object()
            cover.set_device_position(0)

# The next event may use the place again: whoever is still there goes, and fades away.
def fades():
    sq_event_dropship_troops.activate_temperament("${FADES}")

def clear():
    sq_event_dropship_troops.remove()
    sq_event_dropship_troops.deactivate_temperament("${FADES}")
`;
}

function eventText(world, sites) {
  const name = kind(world, sites);
  const hops = (set, from, last, stop) => Array.from({ length: Math.max(0, last - from + 1) }, (_, i) => `    move_to(${set}, ${from + i}, ${stop && from + i === last})\n`).join("");
  const ways = sites.map(([enter, exit], i) => `command_script cs_comes_${i}():
    snap_to(pf_point[${i}].cps_dropship_point_enter, 0)
    ability("dropship", "enter_45")
${hops(`pf_point[${i}].cps_dropship_point_enter`, 1, enter, true)}    set_channel_scalar("doors", 1)

command_script cs_goes_${i}():
    set_channel_scalar("doors", 0)
${hops(`pf_point[${i}].cps_dropship_point_exit`, 0, exit, false)}    ability("dropship", "exit_25")
`).join("\n");
  const pick = (what) => sites.map((_, i) => `    ${i ? "elif" : "if"} site == ${i}:\n        sq_event_dropship_pilot__pilot.execute(${what}_${i}())`).join("\n");
  return `${head(world, `${name}.esu`)}${comment(`"Defeat the extraction crews" (rows <event>.*), ${sites.length} sites${sites.length > 3 ? ", three of them used, the first one a different one each time" : ""}. A Ketch passes and its Skiffs look for Glimmer; then a Skiff sets a crew down at one site after the other, and each crew has to be beaten before its clock runs out. Players' notes of 2014: a minute to get there, ${CREWS.join(", ")} s for the crews, ${BODIES - 1} to ${BODIES + 1} enemies each. Capture: about ${COMING} s from the announcement to the start, the tiers. The markers of the Skiffs' ways are the content's. ${OURS}`)}

${world}_event_crews_preset pf_preset
static_array<${world}_event_crews_site, ${sites.length}> pf_point
static_array<${world}_event_crews_skiff, 7> pf_skiffs
squad_member sq_event_dropship_pilot__pilot
object o_ketch_intro
sequence seq_intro

int site = 0
int turn = 0
bool passing = false
bool ship_here = false
bool ship_goes = false

def arm():
    for point in pf_point:
        point.arm()
    sc_ketch.wake()
    sc_ship.wake()

${ways}
def comes():
${pick("cs_comes")}

def goes():
${pick("cs_goes")}

def flying():
    return sq_event_dropship_pilot__pilot.get_command_script_state() == e_command_script_state.executing

script sc_ketch():
    while true:
        sleep_until(passing)
        passing = false
        o_ketch_intro.create()
        seq_intro.start()
        for skiff in pf_skiffs:
            skiff.seq_dropship_skiff.start()
            sleep(1)
        sleep(40)  # open value, ours
        o_ketch_intro.set_device_position(${KETCH_OUT})
        sleep(${LEAVE})
        o_ketch_intro.delete_object()
        o_ketch_intro.set_device_position(0)

script sc_ship():
    while true:
        sleep_until(ship_goes)
        ship_goes = false
        sleep(2)
        goes()
        sleep(2)
        sleep_until_timeout(not flying(), 40)
        sq_event_dropship_pilot__pilot.remove()
        ship_here = false

# The Skiff brings a site's crew. The longest waits (40 s for a flight, 12 s for the drop) are ours.
def land():
    sleep_until_timeout(not ship_here, 60)
    ship_here = true
    sq_event_dropship_pilot__pilot.place()
    comes()
    sleep(2)
    sleep_until_timeout(not flying(), 40)
    pf_point[site].hold()
    sq_event_dropship_pilot__pilot.drop_squad(pf_point[site].sq_event_dropship_troops, ${BODIES})
    pf_point[site].set_up()
    sleep(2)
    sleep_until_timeout(not sq_event_dropship_pilot__pilot.is_dropping(), 12)
    ship_goes = true

# A crew's own time: true when it was beaten in it.
def fight(seconds):
    pf_point[site].work()
    pf_preset.clock(seconds)
    sleep_until_timeout(pf_point[site].beaten(), seconds - ${LATE})
    if not pf_point[site].beaten():
        pf_preset.seq_glimmer_ending_time_generic.start()
        sleep_until_timeout(pf_point[site].beaten(), ${LATE})
    pf_preset.po_event_dropship_multipoint.timer_clear()
    return pf_point[site].beaten()

def run():
    crews = 0
    number = 0
    going = true
    site = turn
    pf_preset.announce()
    passing = true
    sleep(${COMING})
    while going and number < 3:
        pf_point[site].mark()
        sleep(1)  # the marker hangs on it, and the game has to have it first
        pf_preset.po_event_dropship_multipoint.nav_point_activate(pf_point[site].o_event_dropship_beacon_pt)
        land()
        if number == 0:
            pf_preset.po_event_dropship_multipoint.progress_activate(0, 3)
            pf_preset.po_event_dropship_multipoint.set_active()
            pf_preset.clock(${MEET})
            sleep_until_timeout(pf_point[site].met() or pf_point[site].beaten(), ${MEET})
            if pf_point[site].met() or pf_point[site].beaten():
                pf_preset.seq_glimmer_engage.start()
                pf_preset.seq_glimmer_music1.start()
                going = fight(${CREWS[0]})
            else:
                going = false
                number = -1
        else:
            pf_preset.seq_glimmer_update_wave_generic.start()
            going = fight(${CREWS[1]})
        pf_preset.po_event_dropship_multipoint.nav_point_clear()
        pf_point[site].over(not going or number == 2)
        if going:
            crews = crews + 1
            pf_preset.po_event_dropship_multipoint.progress_update(crews)
            number = number + 1
            if number < 3:
                site = site + 1
                if site == ${sites.length}:
                    site = 0
    if number < 0:  # nobody came: it goes as it came, with no result
        pf_preset.po_event_dropship_multipoint.timer_clear()
    else:
        pf_preset.result(crews)
        sleep(${SHOWN})
    pf_preset.po_event_dropship_multipoint.clear()
    sleep(30)  # open value, ours: whoever is left goes when the fight is long over
    for point in pf_point:
        point.fades()
    sleep(${FADING})
    for point in pf_point:
        point.clear()
    turn = turn + 1
    if turn == ${sites.length}:
        turn = 0
`;
}

const skiffText = (world) => `${head(world, `${world}_event_crews_skiff.esu`)}${comment(`One of the seven Skiffs that come out of the Ketch (row <event>.pf_skiffs[n].seq_dropship_skiff). ${OURS}`)}

sequence seq_dropship_skiff
`;

// ---- the Warsat ----

function warsatPreset(world) {
  return `${head(world, `${world}_event_warsat_preset.esu`)}${comment(`What is said and shown of the Warsat (rows <event>.pf_preset.*): the objective, the Ghost's lines and the music. Recorded: which lines there are at the announcement, as it lies there, as a Ghost is deployed and at the end. ${OURS}`)}

player_objective po_event_countdown
sequence seq_intro_behavior
sequence seq_warsat_announce
sequence seq_warsat_start
sequence seq_warsat_engage
sequence seq_warsat_update_time
sequence seq_warsat_update_progress
sequence seq_warsat_ending_time
sequence seq_warsat_ending_progress
sequence seq_warsat_complete_gold
sequence seq_warsat_complete_silver
sequence seq_warsat_complete_bronze
sequence seq_warsat_complete_failure
sequence seq_warsat_music1

def announce():
    po_event_countdown.set_incoming()
    seq_intro_behavior.start()
    seq_warsat_announce.start()

def lands():
    seq_intro_behavior.stop()
    seq_warsat_start.start()
    po_event_countdown.set_active()

def engage():
    seq_warsat_start.stop()
    seq_warsat_engage.start()
    seq_warsat_music1.start()

def clock(seconds):
    po_event_countdown.timer_activate(seconds)
    po_event_countdown.timer_start()

# The original's tiers: all of it gold, nearly all silver, else bronze (0 none, 1 bronze, 2 silver, 3 gold; the split is ours).
def result(filled):
    if filled == 0:
        po_event_countdown.set_public_event_tier(0)
        po_event_countdown.set_failed()
        seq_warsat_complete_failure.start()
    elif filled == ${FULL}:
        po_event_countdown.set_public_event_tier(3)
        po_event_countdown.set_complete()
        seq_warsat_complete_gold.start()
    elif filled >= ${SILVER}:
        po_event_countdown.set_public_event_tier(2)
        po_event_countdown.set_complete()
        seq_warsat_complete_silver.start()
    else:
        po_event_countdown.set_public_event_tier(1)
        po_event_countdown.set_complete()
        seq_warsat_complete_bronze.start()
`;
}

const IMPACTS = [1, 2, 3, 4, 5].map((n) => `seq_warsat_invis_impact${n}`);
const impactText = (world) => `${head(world, `${world}_event_warsat_impact.esu`)}${comment(`The Warsat's fall (rows <event>.pf_impact.*). Recorded: all five from the announcement on, until it lies there. ${OURS}`)}

${IMPACTS.map((n) => `sequence ${n}\n`).join("")}
def starts():
${IMPACTS.map((n) => `    ${n}.start()\n`).join("")}
def stops():
${IMPACTS.map((n) => `    ${n}.stop()\n`).join("")}`;

// What a transport does: comes(), goes() and flying() of the member `pilot`, over the point `at` ("" for its own rows).
// Its ability brings a Skiff or a Harvester down to where it began and leaves it on its way: it glides on for some 18 m, into the
// ground (seen in the game). An order to come to a stop at a place with a single marker does nothing, one to fly there does, and
// takes some three seconds to turn it round. The game takes that order as done some 10 m from the point, so a Skiff keeps it
// for RISES seconds and, by cs_stays(), until it goes. A Harvester is caught for CATCHES seconds, and brought back once it has
// glided out. Where a Skiff begins (`from`): ABOVE, its glide ends at the point; OVER, it comes straight down, right to it (the
// content has it begin 10 m above, the way it is to face); at the POINT
// itself it takes the shallower of its ways in, which carries it on for some 10 m and back; AWAY from it, it takes that one
// too and stays where it ends. An order to face a marker turns it the way the marker faces (seen in the game).
const holds = (ship, from) => ship === SKIFF && from === POINT;
function flight(pilot, ship, at, name = "", from = POINT) {
  if (ship === CLOUD) return "";
  const [comes, goes] = HOVERS[ship];
  const doors = (v) => (ship === SKIFF ? `    set_channel_scalar("doors", ${v})\n` : "");
  const held = holds(ship, from);
  const caught = held || ship === HARVESTER;
  const back = `    move_to(${at}cps_dropship_point_enter, 0, false)\n`;
  const way = ship !== SKIFF ? comes : from === OVER ? "enter_90" : from === POINT || from === AWAY ? "enter_25_stop" : comes;
  return `command_script cs_comes${name}(${from === AWAY ? "way, marker" : ""}):
${from === POINT ? `    snap_to(${at}cps_dropship_point_enter, 0)\n` : from === AWAY ? "    snap_to(way, marker)\n" : ""}    ability("dropship", "${way}")
${caught ? `${back}    terminate_delay(${held ? RISES : CATCHES})\n` : ""}${doors(1)}${caught && !held ? `    sleep(${GLIDES - 1})\n${back}` : ""}${held ? `
command_script cs_stays${name}():
${back}    terminate_delay(${STAYS})
` : ""}${from === AWAY ? `
command_script cs_comes_and_turns${name}(way, marker):
    snap_to(way, marker)
    ability("dropship", "${way}")
    sleep(${GLIDES})
    face(${at}cps_dropship_point_enter, 0)
    terminate_delay(${TURNS})
${doors(1)}` : ""}
command_script cs_goes${name}():
${doors(0)}${from === AWAY ? "" : `    move_to(${at}cps_dropship_point_exit, 0, false)\n`}    ability("dropship", "${goes}")
`;
}
const FLYING = (pilot) => `${pilot}.get_command_script_state() == e_command_script_state.executing`;

const shipClass = (world, from) => `${world}_event_warsat_ship${from}`;
const OTHERS = {
  [LOWER]: `
command_script cs_comes_lower():
    ability("dropship", "enter_90")
    move_to(cps_dropship_point_enter, 0, false)
    terminate_delay(${SINKS})
    set_channel_scalar("doors", 1)
`,
  [AT]: `
command_script cs_comes_down_at(way, marker):
    snap_to(way, marker)
    ability("dropship", "enter_90")
    set_channel_scalar("doors", 1)

command_script cs_leaves():
    set_channel_scalar("doors", 0)
    ability("dropship", "${HOVERS[SKIFF][1]}")
`,
  [SHORT]: `
command_script cs_comes_short():
    ability("dropship", "enter_25_stop")
`,
};
// `others`: which of these its ships need (WARSATS).
const warsatShip = (world, ship, from, others) => `${head(world, `${shipClass(world, from)}.esu`)}${comment(`One of the Warsat's ships (rows <event>.pf_point[n].*). The content has one place for it to come to${from === AWAY ? ", and here it begins where it will end up there (comes_from)" : ""}. The longest waits (40 s for a flight, 12 s for the drop) are ours. ${OURS}`)}

squad_member sq_event_dropship_pilot__pilot
control_point_set cps_dropship_point_enter
${from === AWAY ? "" : "control_point_set cps_dropship_point_exit\n"}bool busy = false
bool leaves = false
bool over = false
${from === AWAY ? "int way = 0  # comes_from()'s\nint marker = 0\nbool turns = false\n" : ""}${others.map((how) => `bool ${how.replace("comes_", "")} = false\n`).join("")}${others.includes(AT) ? "int way = 0  # comes_down_at()'s\nint marker = 0\n" : ""}
${flight("sq_event_dropship_pilot__pilot", ship, "", "", from)}${others.map((how) => OTHERS[how]).join("")}
def flying():
    return ${FLYING("sq_event_dropship_pilot__pilot")}

def arm():
    sc_leaves.wake()

def starts():
    over = false

# The event is over: a ship on its way comes and goes, and lets nobody out.
def stops():
    over = true

def is_free():
    return not busy

${from === AWAY ? `def comes_from(from_way, from_marker, has_to_turn):
    way = from_way
    marker = from_marker
    turns = has_to_turn

` : ""}${others.map((how) => (how === AT ? `# Straight down, at a marker of another way.
def comes_down_at(at_way, at_marker):
    way = at_way
    marker = at_marker
    down_at = true

` : `def ${how}():
    ${how.replace("comes_", "")} = true

`)).join("")}def bring(wave):
    busy = true
    sq_event_dropship_pilot__pilot.place()
${from === AWAY ? `    if turns:
        sq_event_dropship_pilot__pilot.execute(cs_comes_and_turns(way, marker))
    else:
        sq_event_dropship_pilot__pilot.execute(cs_comes(way, marker))` : others.length ? `${others.map((how, i) => `    ${i ? "elif" : "if"} ${how.replace("comes_", "")}:\n        sq_event_dropship_pilot__pilot.execute(cs_${how}(${how === AT ? "way, marker" : ""}))\n`).join("")}    else:
        sq_event_dropship_pilot__pilot.execute(cs_comes())` : "    sq_event_dropship_pilot__pilot.execute(cs_comes())"}
    sleep(2)
    sleep_until_timeout(not flying(), 40)
${holds(ship, from) ? "    sq_event_dropship_pilot__pilot.execute(cs_stays())\n    sleep(1)" : from === AWAY ? `    if not turns:
        sleep(${GLIDES})` : `    sleep(${GLIDES})`}
    if not over:
        sq_event_dropship_pilot__pilot.drop_squad(wave, ${WAVE})
        sleep(2)
        sleep_until_timeout(not sq_event_dropship_pilot__pilot.is_dropping(), 12)
    leaves = true

script sc_leaves():
    while true:
        sleep_until(leaves)
        leaves = false
        sleep(2)
${others.includes(AT) ? `        if down_at:  # its own way out is somewhere else
            sq_event_dropship_pilot__pilot.execute(cs_leaves())
        else:
            sq_event_dropship_pilot__pilot.execute(cs_goes())` : "        sq_event_dropship_pilot__pilot.execute(cs_goes())"}
        sleep(2)
        sleep_until_timeout(not flying(), 40)
        sq_event_dropship_pilot__pilot.remove()
        busy = false
`;

const warsatPoint = (world) => `${head(world, `${world}_event_warsat_point.esu`)}${comment(`A place for a ship to come to at a Warsat two factions fight over (rows <event>.pf_point[n].*). ${OURS}`)}

control_point_set cps_dropship_point_enter
control_point_set cps_dropship_point_exit
`;

const warsatKind = (world, w) => `${world}_event_warsat_${w.sides ? "2factions" : `${w.only ? "only" : "drop"}_${w.lands ? "one" : w.ships}`}`;

const NTH = { 3: "third", 4: "fourth", 6: "sixth", 8: "eighth" };

// The waves of one faction: rows, what readies them, sends them and sends them away.
function oneFaction(world, w) {
  const each = (text) => `    for sq in sq_event_countdown_wave:\n${text}`;
  const points = (call) => `    for point in pf_point:\n        point.${call}\n`;
  const ship = `        sleep_until_timeout(pf_point[ship].is_free(), 40)
        if fighting:
            pf_point[ship].bring(sq)
${w.lands ? `            ship = first + second - ship
` : `            ship = ship + 1
            if ship == ${w.ships}:
                ship = ${w.first ?? 0}
`}`;
  return {
    what: `${w.waves === 8 ? "eight" : "the first six of its eight"} waves, one after the other, ${w.only ? "by ship" : "every second one by ship, the others on foot from the place the content has for them"}`,
    rows: `static_array<${shipClass(world, w.from)}, ${w.ships}> pf_point
static_array<squad, 8> sq_event_countdown_wave
objective obj_event_enemy_enter
`,
    fields: `int ship = ${w.first ?? 0}\n${w.lands ? "int first = 0  # its ships, in turn\nint second = 0\n" : ""}`,
    arm: `${points("arm()")}    sc_waves.wake()\n`,
    more: w.lands ? "def ships(one, other):\n    first = one\n    second = other\n    ship = one\n\n" : "",
    ready: each("        sq.set_objective(obj_event_enemy_enter)\n        sq.set_task(\"" + w.order + "\")\n"),
    starts: points("starts()"),
    stops: points("stops()"),
    all: each,
    text: `def send(sq, by_ship):
    if by_ship:
${ship}    else:
        sq.place(${WAVE})
        sleep(10)

# A wave comes once the one before it is beaten, or after ${GAP} s; after the ${NTH[w.waves]} the first comes again, unless it still stands.
script sc_waves():
    while true:
        sleep_until(fighting)
        number = 0
        again = false
${w.only ? "" : "        by_ship = false\n"}        while fighting:
            if not again or sq_event_countdown_wave[number].held_down(1):
                if again:
                    sq_event_countdown_wave[number].remove()
                    sleep(1)
                if fighting:
                    send(sq_event_countdown_wave[number], ${w.only ? "true" : "by_ship"})
                sleep_until_timeout(not fighting or sq_event_countdown_wave[number].held_down(1), ${GAP})
            else:
                sleep(2)
            number = number + 1
${w.only ? "" : "            by_ship = not by_ship\n"}            if number == ${w.waves}:
                number = 0
                again = true
`,
  };
}

function twoFactions(world, w) {
  const sides = Object.entries(w.sides);
  const all = (text) => sides.map(([side]) => `    for sq in sq_side_${side}_wave:\n${text(side)}`).join("");
  return {
    what: `two factions, each with ${w.waves === 4 ? "four waves" : "three of its four waves"} that its own transport brings (${sides.map(([, [ship]]) => ship.replace("_", " ")).join(", ")}); they fight one another as well`,
    rows: `static_array<${world}_event_warsat_point, 4> pf_point
${sides.map(([side]) => `squad_member sq_dropship_${side}__pilot\nstatic_array<squad, 4> sq_side_${side}_wave\n`).join("")}objective obj_event
`,
    fields: "",
    arm: sides.map(([side]) => `    sc_side_${side}.wake()\n`).join(""),
    ready: all((side) => `        sq.set_objective(obj_event)\n        sq.set_task("tsk_center_${side}")\n`),
    more: "",
    starts: "",
    stops: "",
    all: (text) => all(() => text),
    text: sides.map(([side, [ship, ...points]], i) => {
      const pilot = `sq_dropship_${side}__pilot`;
      const go = (what) => (points.length === 1 ? `    ${pilot}.execute(cs_${what}_${side}0())\n` : points.length ? points.map((_, i) => `    ${i ? "else" : "if first"}:\n        ${pilot}.execute(cs_${what}_${side}${i}())\n`).join("") : "");
      const flies = ship === CLOUD ? "" : `    sleep(2)\n    sleep_until_timeout(not flying_${side}(), 40)\n`;
      return `${points.map((point, i) => `${flight(pilot, ship, `pf_point[${point}].`, `_${side}${i}`)}\n`).join("")}${ship === CLOUD ? "" : `def flying_${side}():\n    return ${FLYING(pilot)}\n\n`}def brings_${side}(wave${points.length > 1 ? ", first" : ""}):
    ${pilot}.place()
${go("comes")}${flies || "    sleep(1)\n"}${holds(ship, POINT) ? `${go("stays")}    sleep(1)\n` : ship === HARVESTER ? `    sleep(${GLIDES})\n` : ""}    if fighting:
        ${pilot}.drop_squad(wave, ${SIDE_WAVE})
        sleep(2)
        sleep_until_timeout(not ${pilot}.is_dropping(), 12)
        sleep(2)
${go("goes")}${flies}    ${pilot}.remove()

# Side ${side}: its transport comes with a wave, goes, and comes again with the next once that one is beaten, or after ${GAP} s${w.rest ? `, and ${w.rest} s more` : ""};
# after the ${NTH[w.waves]} with the first, unless it still stands.
script sc_side_${side}():
    while true:
        sleep_until(fighting)
${w.rest && i ? `        sleep(${w.rest})  # the two do not come at the same time\n` : ""}        number = 0
        again = false
${points.length > 1 ? "        first = true\n" : ""}        while fighting:
            sleep_until(not fighting or not again or sq_side_${side}_wave[number].held_down(1))
            if again:
                sq_side_${side}_wave[number].remove()
                sleep(1)
            if fighting:
                brings_${side}(sq_side_${side}_wave[number]${points.length > 1 ? ", first" : ""})
            sleep_until_timeout(not fighting or sq_side_${side}_wave[number].held_down(1), ${GAP})
${w.rest ? `            sleep_until_timeout(not fighting, ${w.rest})\n` : ""}${points.length > 1 ? "            first = not first\n" : ""}            number = number + 1
            if number == ${w.waves}:
                number = 0
                again = true
`;
    }).join("\n"),
  };
}

const inner = (text) => text.replace(/^(?=.)/gm, "    ").trimEnd();

function warsatText(world, w) {
  const name = warsatKind(world, w);
  const of = w.sides ? twoFactions(world, w) : oneFaction(world, w);
  const [one, two, more] = SECONDS_EACH;
  return `${head(world, `${name}.esu`)}${comment(`"Defend the Warsat" (rows <event>.*): it falls from the sky, a player has a minute to deploy his Ghost at it, and then the bar has to be filled in ${DEFEND / 60} minutes. It fills while somebody is inside the circle, faster with more of them, and stands while nobody is. ${of.what[0].toUpperCase()}${of.what.slice(1)}. Players' notes of 2014: the minute, the four minutes, the bar. Capture: ${FALLS} s from the announcement to the start, what the Warsat, its cover and its beacon are told, the tiers. ${OURS}`)}

${world}_event_warsat_preset pf_preset
${world}_event_warsat_impact pf_impact
${of.rows}static_array<object, 5> o_warsat_cover
object o_event_countdown_object_spawner
object o_event_countdown_beacon
object o_event_countdown_ghost
interactable _use
capturable _zone
player_monitor pm_event_countdown_sudden_death
trigger_volume tv_warsat_pre_engage
player_trigger pt_engagement_volume bind(tv_warsat_pre_engage)

${of.fields}bool fighting = false
bool leaving = false

def user_import():
    _use.import_only_bind(o_event_countdown_ghost)
    _zone.import_only_bind(o_event_countdown_object_spawner)

def arm():
    ready()
${of.arm}    sc_gone.wake()

def ready():
${of.ready}
def move(position):
    o_event_countdown_object_spawner.set_device_position(position)
    for cover in o_warsat_cover:
        cover.set_device_position(position)

${of.text}
script sc_gone():
    while true:
        sleep_until(leaving)
        leaving = false
        sleep(${LEAVE})  # open value, ours
        o_event_countdown_object_spawner.delete_object()
        for cover in o_warsat_cover:
            cover.delete_object()
        move(0)
        o_event_countdown_beacon.delete_object()
        o_event_countdown_beacon.set_device_position(0)

def falls():
    pf_preset.announce()
    pf_impact.starts()
    o_event_countdown_object_spawner.create()
    _zone.reset()
    _zone.lock()  # until a Ghost is deployed
    for cover in o_warsat_cover:
        cover.create()
    sleep(1)  # the marker hangs on the Warsat, and the game has to have it first
    pf_preset.po_event_countdown.nav_point_activate(o_event_countdown_object_spawner)
    sleep(${FALLS - 1})
    pf_impact.stops()
    move(${LIES})
    o_event_countdown_beacon.create()
    o_event_countdown_ghost.create()
    _use.enable_all_players()
    pt_engagement_volume.reset()
    pf_preset.lands()

# The bar is the game's own, and the game says when it is full (_zone). How far it is it does not say: \`filled\` is our count of
# the hundred, for the Ghost's lines and for silver and bronze. Should the word of a full bar never come, ${OVERFULL} by our count will do.
def defend():
    pf_preset.engage()
    _zone.unlock()
    o_event_countdown_object_spawner.set_device_position(${SENDS})
    pf_preset.po_event_countdown.progress_bind(o_event_countdown_object_spawner)
    pf_preset.clock(${DEFEND})
    fighting = true
    filled = 0
    spent = 0
    half = false
    last = false
    while not _zone.is_captured() and filled < ${OVERFULL} and spent < ${DEFEND}:
        players = pm_event_countdown_sudden_death.get_count()
        wait = 1
        if players == 1:
            wait = ${one}
        elif players == 2:
            wait = ${two}
        elif players > 2:
            wait = ${more}
        sleep_until_timeout(_zone.is_captured(), wait)
        spent = spent + wait
        if players > 0:
            filled = filled + 1
            if filled == 50:
                pf_preset.seq_warsat_update_progress.start()
            elif filled == 80:
                pf_preset.seq_warsat_ending_progress.start()
        if not half and spent > ${DEFEND / 2} and filled < 50:
            half = true
            pf_preset.seq_warsat_update_time.start()
        if not last and spent > ${DEFEND - 30} and filled < 80:
            last = true
            pf_preset.seq_warsat_ending_time.start()
    fighting = false
    if _zone.is_captured() or filled == ${OVERFULL}:
        return ${FULL}
    if filled >= ${FULL}:
        return ${FULL - 1}
    return filled

def over():
    pf_preset.po_event_countdown.nav_point_clear()
    move(${GONE})
    o_event_countdown_beacon.set_device_position(${BEACON_OUT})
    _use.disable_all_players()
    o_event_countdown_ghost.delete_object()
    pt_engagement_volume.disable()
    pf_preset.po_event_countdown.timer_clear()
    pf_preset.seq_warsat_start.stop()
    pf_preset.seq_warsat_engage.stop()
    pf_preset.seq_warsat_music1.stop()
    leaving = true

${of.more}def run():
    ready()
${of.starts}    falls()
    pf_preset.clock(${DEPLOY})
    sleep_until_timeout(_use.is_active(), ${DEPLOY})
    if _use.is_active():
        filled = defend()
        over()
        # Whoever is still standing goes with it (as in the original), and fades away.
${inner(of.stops + of.all(`        sq.activate_temperament("${FADES}")\n`))}
        pf_preset.result(filled)
        sleep(${FADING})
${inner(of.all(`        sq.remove()\n        sq.deactivate_temperament("${FADES}")\n`))}
        sleep(${SHOWN - FADING})
    else:  # nobody deployed a Ghost: it goes as it came, with no result
        over()
    pf_preset.po_event_countdown.clear()
`;
}

// ---- the Walker ----

function walkerPreset(world) {
  return `${head(world, `${world}_event_walker_preset.esu`)}${comment(`What is said and shown of the Fallen Walker (rows <event>.pf_preset.*): the objective, the Ghost's lines and the music. Recorded (one event, on Venus, won with gold): which lines there are at the announcement, as somebody comes, while it loses health and at the end. ${OURS}`)}

player_objective po_event_tank
sequence seq_intro_behavior
sequence seq_tank_announce_generic
sequence seq_tank_engage
sequence seq_tank_update_health
sequence seq_tank_ending_time
sequence seq_tank_ending_health
sequence seq_tank_complete_gold_generic
sequence seq_tank_complete_silver_generic
sequence seq_tank_complete_bronze_generic
sequence seq_tank_complete_failure_generic
sequence seq_tank_music1

def announce():
    po_event_tank.set_incoming()
    seq_intro_behavior.start()
    seq_tank_announce_generic.start()

# The content has no counter for it: the HUD shows the clock and "Engage at Will", as it did in the original.
def lands():
    seq_intro_behavior.stop()
    po_event_tank.set_active()
    po_event_tank.timer_activate(${TIME})
    po_event_tank.timer_start()

def engage():
    seq_tank_engage.start()
    seq_tank_music1.start()

# The original's tiers: destroyed in time gold, nearly silver, else bronze (0 none, 1 bronze, 2 silver, 3 gold; the split is ours).
def result(tier):
    seq_tank_music1.stop()
    po_event_tank.set_public_event_tier(tier)
    po_event_tank.set_complete()
    if tier == 3:
        seq_tank_complete_gold_generic.start()
    elif tier == 2:
        seq_tank_complete_silver_generic.start()
    else:
        seq_tank_complete_bronze_generic.start()

def over():
    seq_intro_behavior.stop()
    seq_tank_music1.stop()
    po_event_tank.clear()
`;
}

// A ship's way in and out: two markers each (content), as the crews' Skiffs fly theirs.
const wayIn = (name, set, doors) => `command_script ${name}():
    snap_to(${set}, 0)
    ability("dropship", "enter_45")
    move_to(${set}, 1, true)
${doors ? '    set_channel_scalar("doors", 1)\n' : ""}`;
const wayOut = (name, set, doors) => `command_script ${name}():
${doors ? '    set_channel_scalar("doors", 0)\n' : ""}    move_to(${set}, 0, false)
    move_to(${set}, 1, false)
    ability("dropship", "exit_25")
`;

function walkerText(world) {
  const everyone = ["sq_tank_fodder", "sq_tank_fodder_hard", "sq_tank_minions"];
  const each = (squads, text) => squads.map((sq) => `    ${sq}.${text}\n`).join("");
  return `${head(world, `${world}_event_walker.esu`)}${comment(`"Destroy the Fallen Walker" (rows <event>.*). A Ketch passes and its Skiffs look for Glimmer; then one Skiff brings a Walker to their drill, hanging from it, and another one its Fallen. The Walker has to be destroyed in ${TIME / 60} minutes; more Fallen come by ship, and Shanks out of the Walker. Players' notes of 2014: the minutes, a Walker at a drill, Shanks, Dregs, Vandals, Captains and Servitors with it. Content: the seat under the Skiff, the ships' ways, the three orders. Recorded: the lines, what the drill, its cover and the Ketch are told. ${OURS}`)}

${world}_event_walker_preset pf_preset
static_array<${world}_event_crews_skiff, 7> pf_skiffs
squad sq_tank
squad_member sq_tank__tank
squad_member sq_tank_dropship__pilot
passenger dropship_passenger
squad_member sq_fodder_dropship__pilot
squad sq_tank_minions
squad sq_tank_fodder
squad sq_tank_fodder_hard
objective obj_tank
object o_ketch_intro
static_array<object, 4> o_dropship_cov
object o_event_fiction_device_temp
object o_event_dropship_beacon_pt
trigger_volume tv_engagement
player_trigger pt_engagement bind(tv_engagement)
control_point_set ps_tank_dropship_enter
control_point_set ps_tank_dropship_exit
control_point_set ps_fodder_dropship_enter_initial
control_point_set ps_fodder_dropship_exit_initial
control_point_set ps_fodder_dropship_enter_reinforce
control_point_set ps_fodder_dropship_exit_reinforce

bool passing = false
bool comes = false
bool landed = false
bool fighting = false
bool leaving = false

def arm():
    ready()
    sc_ketch.wake()
    sc_walker.wake()
    sc_fodder.wake()
    sc_gone.wake()

# The objective has three orders, by name (content): the Walker's, the others' and one to retreat.
def ready():
    sq_tank.set_objective(obj_tank)
    sq_tank.set_task("tank_task")
    sq_tank_minions.set_objective(obj_tank)
    sq_tank_minions.set_task("tank_task")
    sq_tank_fodder.set_objective(obj_tank)
    sq_tank_fodder.set_task("fodder_task")
    sq_tank_fodder_hard.set_objective(obj_tank)
    sq_tank_fodder_hard.set_task("fodder_task")

script sc_ketch():
    while true:
        sleep_until(passing)
        passing = false
        o_ketch_intro.create()
        for skiff in pf_skiffs:
            skiff.seq_dropship_skiff.start()
            sleep(1)
        sleep(40)  # open value, ours
        o_ketch_intro.set_device_position(${KETCH_OUT})
        sleep(${LEAVE})
        o_ketch_intro.delete_object()
        o_ketch_intro.set_device_position(0)

${wayIn("cs_walker_comes", "ps_tank_dropship_enter")}
${wayOut("cs_walker_ship_goes", "ps_tank_dropship_exit")}
def walker_ship_flies():
    return ${FLYING("sq_tank_dropship__pilot")}

# The Walker sits in the Skiff's seat from the moment there are both, and falls when the seat lets go of it.
script sc_walker():
    while true:
        sleep_until(comes)
        comes = false
        sq_tank_dropship__pilot.place()
        sq_tank_dropship__pilot.execute(cs_walker_comes())
        dropship_passenger.seat(sq_tank__tank)
        sq_tank__tank.place()
        sleep(2)
        sleep_until_timeout(not walker_ship_flies(), 40)
        sleep(1)
        dropship_passenger.release()
        landed = true
        sleep(3)
        sq_tank_dropship__pilot.execute(cs_walker_ship_goes())
        sleep(2)
        sleep_until_timeout(not walker_ship_flies(), 40)
        sq_tank_dropship__pilot.remove()

${wayIn("cs_comes_first", "ps_fodder_dropship_enter_initial", true)}
${wayOut("cs_goes_first", "ps_fodder_dropship_exit_initial", true)}
${wayIn("cs_comes_again", "ps_fodder_dropship_enter_reinforce", true)}
${wayOut("cs_goes_again", "ps_fodder_dropship_exit_reinforce", true)}
def fodder_ship_flies():
    return ${FLYING("sq_fodder_dropship__pilot")}

# The first ones have a way of their own in the content. The longest waits (40 s for a flight, 12 s for the drop) are ours.
def brings(sq, enemies, first):
    sq_fodder_dropship__pilot.place()
    if first:
        sq_fodder_dropship__pilot.execute(cs_comes_first())
    else:
        sq_fodder_dropship__pilot.execute(cs_comes_again())
    sleep(2)
    sleep_until_timeout(not fodder_ship_flies(), 40)
    if fighting:
        sq_fodder_dropship__pilot.drop_squad(sq, enemies)
        sleep(2)
        sleep_until_timeout(not sq_fodder_dropship__pilot.is_dropping(), 12)
        sleep(2)
    if first:
        sq_fodder_dropship__pilot.execute(cs_goes_first())
    else:
        sq_fodder_dropship__pilot.execute(cs_goes_again())
    sleep(2)
    sleep_until_timeout(not fodder_ship_flies(), 40)
    sq_fodder_dropship__pilot.remove()

# The two squads in turn: the next one ${PAUSE} s after the last one is beaten or after ${BETWEEN} s, unless it still stands itself.
script sc_fodder():
    while true:
        sleep_until(fighting)
        first = true
        hard = false
        light_out = false
        hard_out = false
        while fighting:
            if hard:
                sleep_until(not fighting or not hard_out or sq_tank_fodder_hard.held_down(1))
                if hard_out:
                    sq_tank_fodder_hard.remove()
                    sleep(1)
                if fighting:
                    brings(sq_tank_fodder_hard, ${FODDER[1]}, first)
                    hard_out = true
                sleep_until_timeout(not fighting or sq_tank_fodder_hard.held_down(1), ${BETWEEN - PAUSE})
            else:
                sleep_until(not fighting or not light_out or sq_tank_fodder.held_down(1))
                if light_out:
                    sq_tank_fodder.remove()
                    sleep(1)
                if fighting:
                    brings(sq_tank_fodder, ${FODDER[0]}, first)
                    light_out = true
                sleep_until_timeout(not fighting or sq_tank_fodder.held_down(1), ${BETWEEN - PAUSE})
            sleep_until_timeout(not fighting, ${PAUSE})
            first = false
            hard = not hard

script sc_gone():
    while true:
        sleep_until(leaving)
        leaving = false
        sleep(${LEAVE})  # open value, ours
        o_event_dropship_beacon_pt.delete_object()
        o_event_dropship_beacon_pt.set_device_position(0)
        o_event_fiction_device_temp.delete_object()
        o_event_fiction_device_temp.set_device_position(0)
        for cover in o_dropship_cov:
            cover.delete_object()
            cover.set_device_position(0)

def drill_leaves():
    pf_preset.po_event_tank.nav_point_clear()
    o_event_dropship_beacon_pt.set_device_position(${BEACON_OUT})
    o_event_fiction_device_temp.set_device_position(${LAST_PACKS_UP})
    for cover in o_dropship_cov:
        cover.set_device_position(${LAST_PACKS_UP})
    pt_engagement.disable()
    leaving = true

# Until the Walker is destroyed or the time is up: its health at the end, 0 when it is destroyed, or 2 when nobody came. Its own
# health says so, not the count of its squad: in the game that blinked to 0 while it stood, and another time never came.
def fight():
    engaged = false
    shanks = 0
    half = false
    low = false
    late = false
    health = 1
    while health > 0 and not pf_preset.po_event_tank.timer_is_complete():
        sleep(1)
        health = sq_tank__tank.get_health_fraction()
        if not engaged and (pt_engagement.is_triggered() or health < 1):
            engaged = true
            pf_preset.engage()
        if health > 0:
            if shanks == 0 and health <= ${SHANKS[0]}:
                shanks = 1
                sq_tank__tank.drop_squad(sq_tank_minions, 3)
            elif shanks == 1 and health <= ${SHANKS[1]} and sq_tank_minions.held_down(1):
                shanks = 2
                sq_tank_minions.remove()
                sleep(1)
                sq_tank__tank.drop_squad(sq_tank_minions, 3)
            if not half and health <= 0.5:
                half = true
                pf_preset.seq_tank_update_health.start()
            elif not low and health <= 0.2:
                low = true
                pf_preset.seq_tank_ending_health.start()
            elif engaged and not late and not low and pf_preset.po_event_tank.timer_get_current() <= 60:
                late = true
                pf_preset.seq_tank_ending_time.start()
    if not engaged:
        return 2
    return health

def fades(sq):
    sq.activate_temperament("${FADES}")

def gone(sq):
    sq.remove()
    sq.deactivate_temperament("${FADES}")

def run():
    ready()
    landed = false
    pf_preset.announce()
    passing = true
    sleep(${COMING})
    o_event_fiction_device_temp.create()
    for cover in o_dropship_cov:
        cover.create()
    o_event_dropship_beacon_pt.create()
    comes = true
    sleep(1)  # the marker hangs on it, and the game has to have it first
    pf_preset.po_event_tank.nav_point_activate(o_event_dropship_beacon_pt)
    sleep(3)  # the two ships come nearly the same way
    fighting = true
    sleep_until_timeout(landed, 60)
    o_event_fiction_device_temp.set_device_position(${WORKS})
    pt_engagement.reset()
    if landed:
        pf_preset.lands()
        health = fight()
    else:  # its ship never got there
        health = 2
    fighting = false
    drill_leaves()
    if health <= 0:
        pf_preset.result(3)
    elif health <= ${NEARLY}:
        pf_preset.result(2)
    elif health <= 1:
        pf_preset.result(1)
    else:  # nobody came: it goes as it came, with no result
        pf_preset.over()
    if health > 0:
        sq_tank.set_task("retreat_task")
${each(everyone, 'set_task("retreat_task")').replace(/^/gm, "    ").trimEnd()}
        sleep(${LEAVE})
        fades(sq_tank)
${everyone.map((sq) => `    fades(${sq})
`).join("")}    sleep(${FADING})
    sq_tank__tank.remove()  # not its squad: the next Walker is a new one of the same
    sq_tank.deactivate_temperament("${FADES}")
${everyone.map((sq) => `    gone(${sq})
`).join("")}    if health <= 1:
        sleep(${SHOWN - FADING})
        pf_preset.over()
`;
}

// A bundle's events, the kinds in turn: [array, its class, how many].
function rotation(arrays) {
  const longest = Math.max(...arrays.map(([, , n]) => n));
  return Array.from({ length: longest }, (_, i) => arrays.filter(([, , n]) => i < n).map(([name]) => `${name}[${i}]`)).flat();
}

// `patrol`: the bundles of the same area that have its squad groups, which make room for an event (ambient.mjs).
function bundleText(world, place, hex, regions, patrol) {
  const drills = DRILLS[world]?.[hex] ?? [];
  const warsats = WARSATS[world]?.[hex] ?? [];
  const classes = [...new Set(drills.map((s) => kind(world, s)))];
  if (classes.length > 1) throw new Error(`${world} ${hex}: variations of different sizes`);
  const walkers = WALKERS[world]?.[hex] ?? 0;
  const arrays = [...warsats.map((w) => [w.prefab, warsatKind(world, w), w.count]), ...(drills.length ? [[PREFAB, classes[0], drills.length]] : []), ...(walkers ? [[WALKER, `${world}_event_walker`, walkers]] : [])];
  const lands = warsats.filter((w) => w.lands).flatMap((w) => w.lands.map((ships, i) => ships
    .map(([ship, way, marker, turns = false]) => `    ${w.prefab}[${i}].pf_point[${ship}].comes_from(${way}, ${marker}, ${turns})\n`).join("")
    + `    ${w.prefab}[${i}].ships(${ships[0][0]}, ${ships.at(-1)[0]})\n`)).join("");
  const others = warsats.filter((w) => w.others).flatMap((w) => w.others.flatMap((ships, i) => ships
    .map(([ship, how, ...at]) => `    ${w.prefab}[${i}].pf_point[${ship}].${how}(${at.join(", ")})\n`))).join("");
  const said = [...(warsats.length ? [`the Warsat, ${warsats.reduce((n, w) => n + w.count, 0)}`] : []), ...(drills.length ? [`the extraction crews, ${drills.length}`] : []), ...(walkers ? [`the Fallen Walker, ${walkers}`] : [])];
  const one = said.length === 1 && said[0].endsWith(" 1");
  return `${head(world, `${world}\\bundle_${hex}.es`)}${comment(`${place[0].toUpperCase()}${place.slice(1)}, slice set ${regions.join(", ")}: its public events (bundle 0x${hex}), one after the other: ${said.length > 1 ? `${said.slice(0, -1).join(", ")}, and ${said.at(-1)}` : said[0]} ${one ? "variation" : "variations"}. Capture: the first comes ${FIRST} s after the area's start. Ours: the order, and ${NEXT} s from one's end to the next. Not written: the bundle's other events. ${OURS}`)}

@activity_bundle(0x${hex})
${patrol.map((b) => `encounter_handle bundle_${b}\n`).join("")}${arrays.map(([name, cls, n]) => `static_array<${cls}, ${n}> ${name}\n`).join("")}int first_event = ${FIRST}
int next_event = ${NEXT}

@startup()
script sc_public_events():
${lands}${others}${arrays.map(([name]) => `    for event in ${name}:\n        event.arm()\n`).join("")}    sleep(first_event)
    while true:
${rotation(arrays).map((e) => `${patrol.map((b) => `        bundle_${b}.make_room()\n`).join("")}        ${e}.run()\n${patrol.map((b) => `        bundle_${b}.event_is_over()\n`).join("")}        sleep(next_event)\n`).join("")}`;
}

// The bundles of a world that have public events written here.
export const eventBundles = (world) => [...new Set([...Object.keys(DRILLS[world] ?? {}), ...Object.keys(WARSATS[world] ?? {}), ...Object.keys(WALKERS[world] ?? {})])];

// The files of a world's public events: [path below es/<world>, text]. `regions(hex)`: the slice sets a bundle is in; `patrol(hex)`: the
// bundles with squad groups that share one of them.
export function eventFiles(world, place, regions, patrol) {
  const drills = Object.values(DRILLS[world] ?? {}).flat();
  const warsats = Object.values(WARSATS[world] ?? {}).flat();
  const bundles = eventBundles(world);
  const classes = new Map([...drills.map((sites) => [kind(world, sites), eventText(world, sites)]), ...warsats.map((w) => [warsatKind(world, w), warsatText(world, w)])]);
  const ships = [...new Set(warsats.filter((w) => w.ship).map((w) => w.ship))];
  if (ships.length > 1) throw new Error(`${world}: one ship class, ${ships.join(" and ")}`);
  return [
    ...(drills.length ? [
      [`${world}_event_crews_preset.esu`, presetText(world)],
      [`${world}_event_crews_site.esu`, siteText(world)],
      [`${world}_event_crews_skiff.esu`, skiffText(world)],
    ] : []),
    ...(warsats.length ? [
      [`${world}_event_warsat_preset.esu`, warsatPreset(world)],
      [`${world}_event_warsat_impact.esu`, impactText(world)],
      ...[...new Set(warsats.filter((w) => w.ship).map((w) => w.from))].map((from) => [`${shipClass(world, from)}.esu`, warsatShip(world, ships[0], from, [LOWER, AT, SHORT].filter((how) => warsats.some((w) => w.from === from && w.others?.flat().some(([, h]) => h === how))))]),
      [`${world}_event_warsat_point.esu`, warsatPoint(world)],
    ] : []),
    ...(WALKERS[world] ? [
      [`${world}_event_walker_preset.esu`, walkerPreset(world)],
      [`${world}_event_walker.esu`, walkerText(world)],
    ] : []),
    ...[...classes].map(([name, text]) => [`${name}.esu`, text]),
    ...bundles.map((hex) => [`${world}/bundle_${hex}.es`, bundleText(world, place, hex, regions(hex), patrol(hex))]),
  ];
}
