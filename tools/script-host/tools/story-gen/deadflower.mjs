// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
import { READY } from "../strike-gen/build.mjs";
import { HDR } from "../strike-gen/lib.mjs";
import { questWave } from "./lithium.mjs";
import { door } from "./rook.mjs";

const world = "quest_deadflower";
const note = "Dread Patrol (237). The way is destinypedia's (Dread Patrol): a beacon in the Hull Breach and the lookout, a beacon in the Mausoleum and the race, a beacon in the Hall of Souls and the Taken hunt in the Trenchway. The steps work as the patrol missions of their kind do; the order of the blights is ours.";
const SHROUD = "bundle_9eb9d975"; // slice set 128, shroud
const LZ = "bundle_4e8d6ed0", STERN = "bundle_6c4aec54"; // slice set 8, the start
const BOW = "bundle_3fb99687"; // slice set 152
const OUTER = "bundle_e617722b"; // slice set 128

const cls = (suffix, what, text) => [`${world}_${suffix}`, `${HDR.trim()}
#
# es\\${world}\\${world}_${suffix}.esu
#
# ${what}

${text}
`];
// A blight with its Taken: the wait class of the squads, and the blight object.
const blight = (suffix, count, boss = false) => {
  let [name, text] = questWave(world, suffix, { _sq_taken: count });
  if (boss) text = text.replaceAll(', false, "")', ', true, "")'); // never given up on
  return [name, `${text}
object _blight

def begin():
    _blight.create()
    place_all()

def finish():
    _blight.delete_object()
`];
};
const place = "def place_of():\n    return _blight[0]._blight";

// One step with a beacon: the object with its ring, a use of it, and the objective's own lines.
const plant = (objective) => `${objective}.announce()
${objective}._player_objective.nav_point_activate(_object)
_generic_ring.create()
_object.create()
_use.enable_all_players()
sleep_until(_use.is_active())
_use.disable_all_players()
_generic_ring.delete_object()
${objective}._player_objective.nav_point_clear()
${objective}.finish()`;
const PLANT = { decls: [["object", "_object"], ["object", "_generic_ring"]], instances: [["interactable", "_use"]], userImport: ["_use.import_only_bind(_object)"] };

export const spec = {
  world,
  extraClasses: [
    cls("spike", "An energy spike of the race: gone once somebody runs through it, back after eight seconds, as on patrol.", `object _checkpoint
player_trigger _player_trigger
bool there = false
int wait = 0  # half seconds until it is back

def put_out():
    if not there:
        _player_trigger.reset()
        _checkpoint.create()
    there = true
    wait = 0

def take_away():
    if there:
        _checkpoint.delete_object()
    there = false
    wait = 0

# Half a second of the race (the shortest sleep there is here): true when somebody went through it.
def step():
    if there and _player_trigger.is_triggered():
        take_away()
        wait = 16
        return true
    if wait > 0:
        wait = wait - 1
        if wait == 0:
            put_out()
    return false`),
    cls("race", "The race for data: each spike gives 10% of the charge, which runs out by 1% a second, as on patrol. The overcharges after it and the golden spikes are not written.", `player_objective _player_objective
nav_point _nav_pt
static_array<${world}_spike, 17> _patrol_race_trigger

def run():
    charge = 0  # hundredths of a percent
    _player_objective.nav_point_activate(_nav_pt)
    _player_objective.progress_activate(0, 100)
    _player_objective.set_incoming()
    for spike in _patrol_race_trigger:
        spike.put_out()
    sleep(2)
    _player_objective.set_active()
    left = 600  # half seconds; stand-in, ours: unreported spikes never stop the mission
    while charge < 10000 and left > 0:
        sleep(0.5)
        left = left - 1
        charge = charge - 50
        for spike in _patrol_race_trigger:
            if spike.step():
                charge = charge + 1000
        if charge < 0:
            charge = 0
        _player_objective.progress_update(charge / 100)
    for spike in _patrol_race_trigger:
        spike.take_away()
    _player_objective.nav_point_clear()
    _player_objective.show_complete()
    sleep(5)  # as long as the game keeps it on the screen
    _player_objective.clear()`),
    cls("sighting", "The lookout: the count goes up for as long as somebody stands there, ten seconds in all, as on patrol.", `player_objective _player_objective
nav_point _nav_point
player_monitor pm_bubble

def run():
    done = 0
    _player_objective.nav_point_activate(_nav_point)
    _player_objective.progress_activate(0, 100)
    _player_objective.set_incoming()
    sleep(2)
    _player_objective.set_active()
    sleep_until(pm_bubble.test_any_inside())
    left = 240  # half seconds; stand-in, ours: once there, an unreported stay never stops the mission
    while done < 100 and left > 0:
        sleep(0.5)
        left = left - 1
        if pm_bubble.test_any_inside():
            done = done + 5
            _player_objective.progress_update(done)
    _player_objective.nav_point_clear()
    _player_objective.show_complete()
    sleep(5)  # as long as the game keeps it on the screen
    _player_objective.clear()`),
    blight("blight", 2),
    blight("blight_champion", 1, true),
    cls("group", "Three blights of the Taken hunt.", `static_array<${world}_blight, 3> _blight

def begin():
    for b in _blight:
        b.begin()

def dead():
    return _blight[0].dead() and _blight[1].dead() and _blight[2].dead()

def finish():
    for b in _blight:
        b.finish()

${place}`),
    cls("ultra", "The champion's group: three blights, one squad each, none given up on. Not written, as on patrol: the second squad of two of them.", `static_array<${world}_blight_champion, 3> _blight

def begin():
    for b in _blight:
        b.begin()

def dead():
    return _blight[0].dead() and _blight[1].dead() and _blight[2].dead()

def finish():
    for b in _blight:
        b.finish()`),
    cls("hunt", "The two groups of the Taken hunt.", `static_array<${world}_group, 2> _blight_group
object _taken_area_fx`),
  ],
  phaseBundle: world,
  start: ["0x2c0a62ee", "plant0sight_breach_phase"],
  rootComment: note,
  encountersComment: note,
  regionsComment: "The region hashes and the start slice are the world table's: slice set 8 is the start, 152 the Mausoleum (wall), core 72, shroud 128.",
  phases: [
    {
      name: "plant0sight_breach_phase",
      region: "0x2c0a62ee",
      short: "the first beacon, the lookout (the start)",
      comment: "the first beacon, then the lookout over the battle.",
      objectives: ["plant_beacon0"],
      ...PLANT,
      instances: [...PLANT.instances, [`${world}_sighting`, "patrol_sighting0"]],
      handles: [LZ, STERN],
      body: `${READY}
${LZ}.open_door()
${STERN}.open_door()
${plant("plant_beacon0")}
patrol_sighting0.run()`,
    },
    {
      name: "plant1_wall_phase",
      region: "0x7db16db9",
      short: "the second beacon",
      comment: "the beacon in the Mausoleum.",
      objectives: ["plant_beacon1"],
      ...PLANT,
      body: plant("plant_beacon1"),
    },
    {
      name: "race_wall_phase",
      region: "0x7db16db9",
      short: "the race for data",
      comment: "the run through the energy spikes.",
      objectives: [],
      instances: [[`${world}_race`, "quest_deadflower_race"]],
      body: "quest_deadflower_race.run()",
    },
    {
      name: "plant2_core_phase",
      region: "core",
      short: "the third beacon",
      comment: "the beacon in the Hall of Souls.",
      objectives: ["plant_beacon2"],
      ...PLANT,
      handles: [BOW, OUTER],
      body: `${BOW}.open_door()
${OUTER}.open_door()
${plant("plant_beacon2")}`,
    },
    {
      name: "takenhunt_shroud_phase",
      region: "shroud",
      short: "the Taken hunt, the end",
      outro: true,
      comment: "the Taken hunt in the Trenchway: two groups of blights, then the champion's. The mission is done with it.",
      objectives: ["patrol_taken_hunt_shroud"],
      encs: [SHROUD],
      body: `patrol_taken_hunt_shroud.announce()
patrol_taken_hunt_shroud._player_objective.nav_point_activate(${SHROUD}.place_of(0))
${SHROUD}.begin_hunt()
sleep_until(${SHROUD}.first_cleared())
patrol_taken_hunt_shroud._player_objective.nav_point_activate(${SHROUD}.place_of(1))
sleep_until(${SHROUD}.hunt_cleared())
patrol_taken_hunt_shroud._player_objective.nav_point_clear()
patrol_taken_hunt_shroud.finish()
sleep(3)  # ours, as in other quests
set_activity_complete()`,
    },
  ],
  encounters: [
    door(LZ, 0x4e8d6ed0, "lz_device", "The landing zone."),
    door(STERN, 0x6c4aec54, "stern_door_device", "The stern door, out of the Hull Breach."),
    door(BOW, 0x3fb99687, "bow_door_device", "The bow door, out of the Mausoleum."),
    door(OUTER, 0xe617722b, "orb_outter_door_device", "The outer door of the Trenchway."),
    {
      bundle: SHROUD,
      id: 0x9eb9d975,
      header: `${note} The Trenchway (slice set 128): the prefabs taken_hunt_shroud and taken_hunt_shroud_ultra_group. That the single squad of the second is the champion is ours. Not written: the summoned troopers and wizards, the objectives of the enemies.`,
      extraDecls: [`${world}_hunt taken_hunt_shroud`, `${world}_ultra taken_hunt_shroud_ultra_group`],
      body(e) {
        e.bools.push("first_done = false", "hunt_done = false");
        return `def place_of(n):
    return taken_hunt_shroud._blight_group[n].place_of()

def begin_hunt():
    sc_hunt.wake()

script sc_hunt():
    taken_hunt_shroud._taken_area_fx.create()
    taken_hunt_shroud._blight_group[0].begin()
    sleep_until(taken_hunt_shroud._blight_group[0].dead())
    taken_hunt_shroud._blight_group[0].finish()
    first_done = true
    taken_hunt_shroud._blight_group[1].begin()
    sleep_until(taken_hunt_shroud._blight_group[1].dead())
    taken_hunt_shroud._blight_group[1].finish()
    taken_hunt_shroud_ultra_group.begin()
    sleep_until(taken_hunt_shroud_ultra_group.dead())
    taken_hunt_shroud_ultra_group.finish()
    taken_hunt_shroud._taken_area_fx.delete_object()
    hunt_done = true

def first_cleared():
    return first_done

def hunt_cleared():
    return hunt_done`;
      },
    },
  ],
};
