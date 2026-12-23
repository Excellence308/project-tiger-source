# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_raid_1\venus_raid_1\enc_warp_ruins_amb1.es
#
# The opening: the encounter of landing_phase01, in the bundle enc_warp_ruins_amb1
# (the FNV-1 of that name is its group id). Three plates, left, right and centre,
# raise the Spire: it grows while all three are the party's and goes back while the
# Vex have one (venus_raid_1_switch_pillar, venus_raid_1_tower). Waves come for the
# plates, one side at a time and the three sides in an order of chance, over and
# over until the Spire stands: a Praetorian (the squads named leader) and his
# escort, one after the other: the first out of a cloud, the second out of it too or
# by himself, and at the centre sometimes both without one. The first Praetorian of
# a side holds its ground until his wave is all there, then walks onto the plate;
# the ones after him go for it at once. When the Spire stands the plates go dark one
# by one, what is left at the two sides goes with them, and the door of the Vault
# opens. Six small encounters stand in the ruins before the party comes.
#
# From the rows: the squads, their counts (the packages' own; four in the escorts of
# the two sides are ours), the objectives and the tasks named for each squad. What
# the plates do and how the waves come is our reading of what the rows do in play;
# the seconds are ours: open values. Not written: the Praetorians' shields
# (ho_raid_praetorian_* and their filters) and the two patrol beacons.

@activity_bundle("enc_warp_ruins_amb1")
objective obj_raid_bridge_minotaur_phase00
venus_raid_1_switch_pillar left_switch_pillar
venus_raid_1_switch_pillar right_switch_pillar
venus_raid_1_switch_pillar center_switch_pillar
@member_counts({0x4F08DC2B: 4})
squad sq_raid_phase00_left
@member_counts({0x4F08DC2B: 4})
squad sq_raid_phase00_right
squad sq_raid_phase00_center
squad sq_raid_phase00_left_leader
squad sq_raid_phase00_right_leader
squad sq_raid_phase00_center_leader
squad_member sq_raid_phase00_cloud__pilot
squad_member sq_raid_phase00_left_cloud__pilot
squad_member sq_raid_phase00_right_cloud__pilot
venus_raid_1_simple_encounter simple_encounter_1
venus_raid_1_simple_encounter simple_encounter_2
venus_raid_1_simple_encounter simple_encounter_3
venus_raid_1_simple_encounter simple_encounter_4
venus_raid_1_simple_encounter simple_encounter_5
venus_raid_1_simple_encounter simple_encounter_6
sequence seq_ambient_music
object vex_infinity_portal_gate
venus_raid_1_tower venus_raid_warp_ruins_tower
static_array<object, 7> candy_dynamic_objects
static_array<object, 3> candy_explosive_objects
bool spire_stands = false
bool opening_done = false
# Open values.
int drop_seconds = 12      # a cloud lets a group out in about six; longer than this, and it will not
int door_seconds = 10      # from the last plate's going dark to the Vault's door
bool plates_by_foot = false    # true: a Guardian has to stand on each plate first (the raid's first year, by the community's account)

# The three sides: 0 the left, 1 the right, 2 the centre.
def plates():
    return [left_switch_pillar, right_switch_pillar, center_switch_pillar]

def leaders():
    return [sq_raid_phase00_left_leader, sq_raid_phase00_right_leader, sq_raid_phase00_center_leader]

def escorts():
    return [sq_raid_phase00_left, sq_raid_phase00_right, sq_raid_phase00_center]

# A cloud is its pilot: he comes, lets the groups out, and it goes with him.
def pilots():
    return [sq_raid_phase00_left_cloud__pilot, sq_raid_phase00_right_cloud__pilot, sq_raid_phase00_cloud__pilot]

def small_ones():
    return [simple_encounter_1, simple_encounter_2, simple_encounter_3, simple_encounter_4, simple_encounter_5, simple_encounter_6]

# What stands in the ruins before the party does.
def furnish():
    for i in range(0, 7):
        candy_dynamic_objects[i].create()
    for i in range(0, 3):
        candy_explosive_objects[i].create()
    for plate in plates():
        plate.make()
    vex_infinity_portal_gate.create()
    vex_infinity_portal_gate.set_device_position(0)
    for small in small_ones():
        small.place()
    seq_ambient_music.start()

def begin():
    sc_opening.wake()

def cleared():
    return opening_done

def all_ours():
    return left_switch_pillar.ours and right_switch_pillar.ours and center_switch_pillar.ours

def ground(sq, task):
    sq.set_objective(obj_raid_bridge_minotaur_phase00)
    sq.set_task(task)

script sc_opening():
    sleep(1)
    venus_raid_warp_ruins_tower.make()
    for small in small_ones():
        small.hush()
    sleep(4)
    venus_raid_warp_ruins_tower.light()
    sleep(2)
    for plate in plates():
        plate.by_foot = plates_by_foot
        plate.give()
    ground(sq_raid_phase00_left_leader, "left_leader")
    ground(sq_raid_phase00_left, "left")
    ground(sq_raid_phase00_right_leader, "right_leader")
    ground(sq_raid_phase00_right, "right")
    ground(sq_raid_phase00_center_leader, "center_leader")
    ground(sq_raid_phase00_center, "center")
    sleep(2)
    sc_waves.wake()
    sc_watch.wake()
    sleep(1)
    venus_raid_warp_ruins_tower.begin()
    for small in small_ones():
        small.rouse()
    while not venus_raid_warp_ruins_tower.stands():
        sleep_until(venus_raid_warp_ruins_tower.stands() or not all_ours(), 0.5)
        if not venus_raid_warp_ruins_tower.stands():
            venus_raid_warp_ruins_tower.go(-1)
            sleep_until(all_ours(), 0.5)
            sleep(1)
            venus_raid_warp_ruins_tower.go(1)
    spire_stands = true
    venus_raid_warp_ruins_tower.fire()
    sleep(2)
    right_switch_pillar.retire()
    left_switch_pillar.retire()
    center_switch_pillar.retire()
    sc_waves.kill()
    sc_watch.kill()
    for pilot in pilots():
        pilot.remove()
    for side in range(0, 2):
        leaders()[side].remove()
        escorts()[side].remove()
    sleep(door_seconds)
    vex_infinity_portal_gate.set_device_position(1)
    opening_done = true

# Who stands on which plate.
script sc_watch():
    while true:
        for side in range(0, 3):
            leader = leaders()[side]
            plate = plates()[side]
            plate.trodden = plate.stormed and leader.alive_count() > 0 and leader.count_at_firing_area() > 0
        sleep(0.5)

script sc_waves():
    sides = [0, 1, 2]
    while true:
        for i in range(0, 2):
            k = mathlib.random_int_never_highest_value(i, 3)
            held = sides[i]
            sides[i] = sides[k]
            sides[k] = held
        for side in sides:
            wave(side)
            sleep(1)

# One wave. Who still stands of the last one fights on: only the dead are replaced.
def wave(side):
    first = leaders()[side]
    second = escorts()[side]
    if mathlib.random_int_inclusive(0, 1) == 1:
        first = escorts()[side]
        second = leaders()[side]
    pilot = pilots()[side]
    clouded = side < 2 or mathlib.random_int_inclusive(0, 1) == 1
    alone = mathlib.random_int_inclusive(0, 1) == 1
    if clouded and (short(first) or (short(second) and not alone)):
        pilot.place()
        let_out(pilot, first)
        if not alone:
            let_out(pilot, second)
        pilot.remove()
        if alone:
            second.respawn()
    else:
        first.respawn()
        second.respawn()
    sleep(1)
    storm(side)

def short(sq):
    return sq.alive_count() < sq.max_count()

# Nobody comes out of a cloud for a group that is all there.
def let_out(pilot, sq):
    if not short(sq):
        return
    pilot.drop_squad(sq)
    sleep(1)
    sleep_until_timeout(not pilot.is_dropping(), drop_seconds)
    sleep(1)

# His wave is there: the Praetorian of this side goes for its plate, and so does
# every one after him. Two of the four temperaments have no known name.
def storm(side):
    leader = leaders()[side]
    plate = plates()[side]
    if plate.stormed or leader.alive_count() == 0:
        return
    for name in ["temper_combat_no_teleport_path", "0xE41EE95C", "0x61902440", "temper_always_move"]:
        leader.activate_temperament(name)
    sleep(1)
    plate.march(leader)
    sleep(2)        # until then his count may still be of the ground he held
    plate.stormed = true
