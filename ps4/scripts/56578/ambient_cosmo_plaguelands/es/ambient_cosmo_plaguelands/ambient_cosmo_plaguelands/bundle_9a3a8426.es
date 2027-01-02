# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo_plaguelands\ambient_cosmo_plaguelands\bundle_9a3a8426.es
#
# The Plaguelands, slice set 136: ambient bundle 0x9a3a8426, 13 groups, 17 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# placed as the area loads (a transport comes on a player or after 20 s), and back at its later
# places once the whole group has been dead 10 s, also with a player near. Open: both numbers. Not
# Bungie's script.

@activity_bundle(0x9a3a8426)
ambient_cosmo_plaguelands_group_1 amb_dropship_upper_dock_1
ambient_cosmo_plaguelands_group_1 amb_dropship_upper_dock_2
ambient_cosmo_plaguelands_group_2 amb_simple_ship_front_1
ambient_cosmo_plaguelands_group_1 amb_simple_ship_frontyard_1
ambient_cosmo_plaguelands_group_1 amb_simple_ship_frontyard_2
ambient_cosmo_plaguelands_group_2 amb_simple_ship_side_1
ambient_cosmo_plaguelands_group_1 amb_simple_under_dock_cliff_foot_1
ambient_cosmo_plaguelands_group_1 amb_simple_under_dock_cliff_foot_2
ambient_cosmo_plaguelands_group_1 amb_simple_under_dock_cliff_top_1
ambient_cosmo_plaguelands_group_1 amb_simple_under_dock_large_cave_1
ambient_cosmo_plaguelands_group_2 amb_simple_under_dock_tank_1
ambient_cosmo_plaguelands_group_2 amb_simple_under_dock_tank_2
ambient_cosmo_plaguelands_group_1 amb_simple_under_dock_water_front_1
int out = 0  # enemies of the groups that stand: no more than 26, but for a group with a player near (Project Golden Age's number)
bool held = false  # a public event is on: nobody comes back before it is over
bool making_room = false

# A public event is about to start here (its bundle's script). The game has 40 enemies out at a time in an area (seen in the game), and
# the groups ask for more than that between them: the event's would wait until one of the others falls. So the groups with a
# player near them stay, and of the rest as many as make 5 squads; the others go, and come back after it.
def make_room():
    held = true
    groups = [amb_dropship_upper_dock_1, amb_dropship_upper_dock_2, amb_simple_ship_front_1, amb_simple_ship_frontyard_1, amb_simple_ship_frontyard_2, amb_simple_ship_side_1, amb_simple_under_dock_cliff_foot_1, amb_simple_under_dock_cliff_foot_2, amb_simple_under_dock_cliff_top_1, amb_simple_under_dock_large_cave_1, amb_simple_under_dock_tank_1, amb_simple_under_dock_tank_2, amb_simple_under_dock_water_front_1]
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
        for group in [amb_dropship_upper_dock_1, amb_dropship_upper_dock_2, amb_simple_ship_front_1, amb_simple_ship_frontyard_1, amb_simple_ship_frontyard_2, amb_simple_ship_side_1, amb_simple_under_dock_cliff_foot_1, amb_simple_under_dock_cliff_foot_2, amb_simple_under_dock_cliff_top_1, amb_simple_under_dock_large_cave_1, amb_simple_under_dock_tank_1, amb_simple_under_dock_tank_2, amb_simple_under_dock_water_front_1]:
            group.is_gone()

def event_is_over():
    held = false

@startup()
script sc_ambient():
    amb_dropship_upper_dock_1.arm()
    amb_dropship_upper_dock_2.arm()
    amb_simple_ship_front_1.arm()
    amb_simple_ship_frontyard_1.arm()
    amb_simple_ship_frontyard_2.arm()
    amb_simple_ship_side_1.arm()
    amb_simple_under_dock_cliff_foot_1.arm()
    amb_simple_under_dock_cliff_foot_2.arm()
    amb_simple_under_dock_cliff_top_1.arm()
    amb_simple_under_dock_large_cave_1.arm()
    amb_simple_under_dock_tank_1.arm()
    amb_simple_under_dock_tank_2.arm()
    amb_simple_under_dock_water_front_1.arm()
    sc_amb_dropship_upper_dock_1.wake()
    sc_amb_dropship_upper_dock_2.wake()
    sc_amb_simple_ship_front_1.wake()
    sc_amb_simple_ship_frontyard_1.wake()
    sc_amb_simple_ship_frontyard_2.wake()
    sc_amb_simple_ship_side_1.wake()
    sc_amb_simple_under_dock_cliff_foot_1.wake()
    sc_amb_simple_under_dock_cliff_foot_2.wake()
    sc_amb_simple_under_dock_cliff_top_1.wake()
    sc_amb_simple_under_dock_large_cave_1.wake()
    sc_amb_simple_under_dock_tank_1.wake()
    sc_amb_simple_under_dock_tank_2.wake()
    sc_amb_simple_under_dock_water_front_1.wake()
    sc_makes_room.wake()

script sc_amb_dropship_upper_dock_1():
    later = out > 24 or held
    sleep_until(not held and (amb_dropship_upper_dock_1.reached() or out <= 24))
    out = out + 2
    amb_dropship_upper_dock_1.start(later)
    while true:
        sleep_until(not held and amb_dropship_upper_dock_1.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (amb_dropship_upper_dock_1.reached() or out <= 24))
        out = out + 2
        amb_dropship_upper_dock_1.start(true)

script sc_amb_dropship_upper_dock_2():
    later = out > 23 or held
    sleep_until(not held and (amb_dropship_upper_dock_2.reached() or out <= 23))
    out = out + 3
    amb_dropship_upper_dock_2.start(later)
    while true:
        sleep_until(not held and amb_dropship_upper_dock_2.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (amb_dropship_upper_dock_2.reached() or out <= 23))
        out = out + 3
        amb_dropship_upper_dock_2.start(true)

script sc_amb_simple_ship_front_1():
    later = out > 24 or held
    sleep_until(not held and (amb_simple_ship_front_1.reached() or out <= 24))
    out = out + 2
    amb_simple_ship_front_1.start(later)
    while true:
        sleep_until(not held and amb_simple_ship_front_1.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (amb_simple_ship_front_1.reached() or out <= 24))
        out = out + 2
        amb_simple_ship_front_1.start(true)

script sc_amb_simple_ship_frontyard_1():
    later = out > 24 or held
    sleep_until(not held and (amb_simple_ship_frontyard_1.reached() or out <= 24))
    out = out + 2
    amb_simple_ship_frontyard_1.start(later)
    while true:
        sleep_until(not held and amb_simple_ship_frontyard_1.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (amb_simple_ship_frontyard_1.reached() or out <= 24))
        out = out + 2
        amb_simple_ship_frontyard_1.start(true)

script sc_amb_simple_ship_frontyard_2():
    later = out > 25 or held
    sleep_until(not held and (amb_simple_ship_frontyard_2.reached() or out <= 25))
    out = out + 1
    amb_simple_ship_frontyard_2.start(later)
    while true:
        sleep_until(not held and amb_simple_ship_frontyard_2.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (amb_simple_ship_frontyard_2.reached() or out <= 25))
        out = out + 1
        amb_simple_ship_frontyard_2.start(true)

script sc_amb_simple_ship_side_1():
    later = out > 24 or held
    sleep_until(not held and (amb_simple_ship_side_1.reached() or out <= 24))
    out = out + 2
    amb_simple_ship_side_1.start(later)
    while true:
        sleep_until(not held and amb_simple_ship_side_1.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (amb_simple_ship_side_1.reached() or out <= 24))
        out = out + 2
        amb_simple_ship_side_1.start(true)

script sc_amb_simple_under_dock_cliff_foot_1():
    later = out > 24 or held
    sleep_until(not held and (amb_simple_under_dock_cliff_foot_1.reached() or out <= 24))
    out = out + 2
    amb_simple_under_dock_cliff_foot_1.start(later)
    while true:
        sleep_until(not held and amb_simple_under_dock_cliff_foot_1.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (amb_simple_under_dock_cliff_foot_1.reached() or out <= 24))
        out = out + 2
        amb_simple_under_dock_cliff_foot_1.start(true)

script sc_amb_simple_under_dock_cliff_foot_2():
    later = out > 24 or held
    sleep_until(not held and (amb_simple_under_dock_cliff_foot_2.reached() or out <= 24))
    out = out + 2
    amb_simple_under_dock_cliff_foot_2.start(later)
    while true:
        sleep_until(not held and amb_simple_under_dock_cliff_foot_2.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (amb_simple_under_dock_cliff_foot_2.reached() or out <= 24))
        out = out + 2
        amb_simple_under_dock_cliff_foot_2.start(true)

script sc_amb_simple_under_dock_cliff_top_1():
    later = out > 24 or held
    sleep_until(not held and (amb_simple_under_dock_cliff_top_1.reached() or out <= 24))
    out = out + 2
    amb_simple_under_dock_cliff_top_1.start(later)
    while true:
        sleep_until(not held and amb_simple_under_dock_cliff_top_1.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (amb_simple_under_dock_cliff_top_1.reached() or out <= 24))
        out = out + 2
        amb_simple_under_dock_cliff_top_1.start(true)

script sc_amb_simple_under_dock_large_cave_1():
    later = out > 24 or held
    sleep_until(not held and (amb_simple_under_dock_large_cave_1.reached() or out <= 24))
    out = out + 2
    amb_simple_under_dock_large_cave_1.start(later)
    while true:
        sleep_until(not held and amb_simple_under_dock_large_cave_1.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (amb_simple_under_dock_large_cave_1.reached() or out <= 24))
        out = out + 2
        amb_simple_under_dock_large_cave_1.start(true)

script sc_amb_simple_under_dock_tank_1():
    later = out > 22 or held
    sleep_until(not held and (amb_simple_under_dock_tank_1.reached() or out <= 22))
    out = out + 4
    amb_simple_under_dock_tank_1.start(later)
    while true:
        sleep_until(not held and amb_simple_under_dock_tank_1.back())  # dead 10 s (open value, ours)
        out = out - 4
        sleep_until(not held and (amb_simple_under_dock_tank_1.reached() or out <= 22))
        out = out + 4
        amb_simple_under_dock_tank_1.start(true)

script sc_amb_simple_under_dock_tank_2():
    later = out > 22 or held
    sleep_until(not held and (amb_simple_under_dock_tank_2.reached() or out <= 22))
    out = out + 4
    amb_simple_under_dock_tank_2.start(later)
    while true:
        sleep_until(not held and amb_simple_under_dock_tank_2.back())  # dead 10 s (open value, ours)
        out = out - 4
        sleep_until(not held and (amb_simple_under_dock_tank_2.reached() or out <= 22))
        out = out + 4
        amb_simple_under_dock_tank_2.start(true)

script sc_amb_simple_under_dock_water_front_1():
    later = out > 24 or held
    sleep_until(not held and (amb_simple_under_dock_water_front_1.reached() or out <= 24))
    out = out + 2
    amb_simple_under_dock_water_front_1.start(later)
    while true:
        sleep_until(not held and amb_simple_under_dock_water_front_1.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (amb_simple_under_dock_water_front_1.reached() or out <= 24))
        out = out + 2
        amb_simple_under_dock_water_front_1.start(true)
