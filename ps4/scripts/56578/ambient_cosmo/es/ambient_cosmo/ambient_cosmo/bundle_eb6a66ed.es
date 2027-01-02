# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_eb6a66ed.es
#
# The Cosmodrome, slice set 96: ambient bundle 0xeb6a66ed, 8 groups, 8 squads, 2 patrol beacons.
# Generated (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad
# counts. Inferred from the row names: a group's squads take its objective and its monitor opens
# it. Ours: placed as the area loads (a transport comes on a player or after 20 s), and back at
# its later places once the whole group has been dead 10 s, also with a player near. Open: both
# numbers. Not Bungie's script. The beacons are there from the start, as the original's were in
# recorded missions of these areas (act_mars_m01_valley). They are the posts alone: what a player
# uses at one is the patrol's own (patrol_*).

@activity_bundle(0xeb6a66ed)
ambient_cosmo_group_1_skiff_2_1 amb_dropship_crossroads
ambient_cosmo_group_1_skiff_4_1 amb_dropship_patrol_tank_yard
ambient_cosmo_group_1 amb_simple_far_building
ambient_cosmo_group_1 amb_simple_far_building_hill
ambient_cosmo_group_1 amb_simple_near_building
ambient_cosmo_group_1 amb_simple_patrol_shanks_back_area
ambient_cosmo_group_1 amb_simple_sniper_roof
ambient_cosmo_group_1 amb_simple_tank_side
static_array<object, 2> patrol_beacons

@startup()
script sc_patrol_beacons():
    patrol_beacons[0].create()
    patrol_beacons[1].create()
int out = 0  # enemies of the groups that stand: no more than 26, but for a group with a player near (Project Golden Age's number)
bool held = false  # a public event is on: nobody comes back before it is over
bool making_room = false

# A public event is about to start here (its bundle's script). The game has 40 enemies out at a time in an area (seen in the game), and
# the groups ask for more than that between them: the event's would wait until one of the others falls. So the groups with a
# player near them stay, and of the rest as many as make 5 squads; the others go, and come back after it.
def make_room():
    held = true
    groups = [amb_dropship_crossroads, amb_dropship_patrol_tank_yard, amb_simple_far_building, amb_simple_far_building_hill, amb_simple_near_building, amb_simple_patrol_shanks_back_area, amb_simple_sniper_roof, amb_simple_tank_side]
    staying = 0
    for group in groups:
        if group.reached():
            staying = staying + group.size()
    for group in groups:
        if not group.reached():
            staying = staying + group.size()
            if staying > 5:
                group.leaves()
    making_room = true

# They fade away; whoever is still there then is taken away.
script sc_makes_room():
    while true:
        sleep_until(making_room)
        making_room = false
        sleep(6)
        for group in [amb_dropship_crossroads, amb_dropship_patrol_tank_yard, amb_simple_far_building, amb_simple_far_building_hill, amb_simple_near_building, amb_simple_patrol_shanks_back_area, amb_simple_sniper_roof, amb_simple_tank_side]:
            group.is_gone()

def event_is_over():
    held = false

@startup()
script sc_ambient():
    amb_dropship_crossroads.arm()
    amb_dropship_patrol_tank_yard.arm()
    amb_simple_far_building.arm()
    amb_simple_far_building_hill.arm()
    amb_simple_near_building.arm()
    amb_simple_patrol_shanks_back_area.arm()
    amb_simple_sniper_roof.arm()
    amb_simple_tank_side.arm()
    sc_amb_dropship_crossroads.wake()
    sc_amb_dropship_patrol_tank_yard.wake()
    sc_amb_simple_far_building.wake()
    sc_amb_simple_far_building_hill.wake()
    sc_amb_simple_near_building.wake()
    sc_amb_simple_patrol_shanks_back_area.wake()
    sc_amb_simple_sniper_roof.wake()
    sc_amb_simple_tank_side.wake()
    sc_makes_room.wake()

script sc_amb_dropship_crossroads():
    sleep_until_timeout(amb_dropship_crossroads.reached(), 20)  # open value, ours
    sleep_until(not held and (amb_dropship_crossroads.reached() or out <= 21))
    out = out + 5
    amb_dropship_crossroads.start()
    while true:
        sleep_until(not held and amb_dropship_crossroads.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (amb_dropship_crossroads.reached() or out <= 21))
        out = out + 5
        amb_dropship_crossroads.start()

script sc_amb_dropship_patrol_tank_yard():
    sleep_until_timeout(amb_dropship_patrol_tank_yard.reached(), 35)  # open value, ours
    sleep_until(not held and (amb_dropship_patrol_tank_yard.reached() or out <= 18))
    out = out + 8
    amb_dropship_patrol_tank_yard.start()
    while true:
        sleep_until(not held and amb_dropship_patrol_tank_yard.back())  # dead 10 s (open value, ours)
        out = out - 8
        sleep_until(not held and (amb_dropship_patrol_tank_yard.reached() or out <= 18))
        out = out + 8
        amb_dropship_patrol_tank_yard.start()

script sc_amb_simple_far_building():
    later = out > 23 or held
    sleep_until(not held and (amb_simple_far_building.reached() or out <= 23))
    out = out + 3
    amb_simple_far_building.start(later)
    while true:
        sleep_until(not held and amb_simple_far_building.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (amb_simple_far_building.reached() or out <= 23))
        out = out + 3
        amb_simple_far_building.start(true)

script sc_amb_simple_far_building_hill():
    later = out > 23 or held
    sleep_until(not held and (amb_simple_far_building_hill.reached() or out <= 23))
    out = out + 3
    amb_simple_far_building_hill.start(later)
    while true:
        sleep_until(not held and amb_simple_far_building_hill.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (amb_simple_far_building_hill.reached() or out <= 23))
        out = out + 3
        amb_simple_far_building_hill.start(true)

script sc_amb_simple_near_building():
    later = out > 24 or held
    sleep_until(not held and (amb_simple_near_building.reached() or out <= 24))
    out = out + 2
    amb_simple_near_building.start(later)
    while true:
        sleep_until(not held and amb_simple_near_building.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (amb_simple_near_building.reached() or out <= 24))
        out = out + 2
        amb_simple_near_building.start(true)

script sc_amb_simple_patrol_shanks_back_area():
    later = out > 20 or held
    sleep_until(not held and (amb_simple_patrol_shanks_back_area.reached() or out <= 20))
    out = out + 6
    amb_simple_patrol_shanks_back_area.start(later)
    while true:
        sleep_until(not held and amb_simple_patrol_shanks_back_area.back())  # dead 10 s (open value, ours)
        out = out - 6
        sleep_until(not held and (amb_simple_patrol_shanks_back_area.reached() or out <= 20))
        out = out + 6
        amb_simple_patrol_shanks_back_area.start(true)

script sc_amb_simple_sniper_roof():
    later = out > 24 or held
    sleep_until(not held and (amb_simple_sniper_roof.reached() or out <= 24))
    out = out + 2
    amb_simple_sniper_roof.start(later)
    while true:
        sleep_until(not held and amb_simple_sniper_roof.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (amb_simple_sniper_roof.reached() or out <= 24))
        out = out + 2
        amb_simple_sniper_roof.start(true)

script sc_amb_simple_tank_side():
    later = out > 25 or held
    sleep_until(not held and (amb_simple_tank_side.reached() or out <= 25))
    out = out + 1
    amb_simple_tank_side.start(later)
    while true:
        sleep_until(not held and amb_simple_tank_side.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (amb_simple_tank_side.reached() or out <= 25))
        out = out + 1
        amb_simple_tank_side.start(true)
