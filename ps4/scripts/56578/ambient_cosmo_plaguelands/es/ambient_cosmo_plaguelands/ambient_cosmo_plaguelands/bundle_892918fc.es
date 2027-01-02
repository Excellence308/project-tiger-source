# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo_plaguelands\ambient_cosmo_plaguelands\bundle_892918fc.es
#
# The Plaguelands, slice set 56: ambient bundle 0x892918fc, 11 groups, 11 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# placed as the area loads (a transport comes on a player or after 20 s), and back at its later
# places once the whole group has been dead 10 s, also with a player near. Open: both numbers. Not
# Bungie's script.

@activity_bundle(0x892918fc)
ambient_cosmo_plaguelands_group_1 amb_dropship_hanger_1
ambient_cosmo_plaguelands_group_1 amb_dropship_tankyard_1
ambient_cosmo_plaguelands_group_1 amb_dropship_tankyard_2
ambient_cosmo_plaguelands_group_1 amb_simple_backyard_1
ambient_cosmo_plaguelands_group_1 amb_simple_backyard_2
ambient_cosmo_plaguelands_group_1 amb_simple_backyard_3
ambient_cosmo_plaguelands_group_1 amb_simple_building_center_1
ambient_cosmo_plaguelands_group_1 amb_simple_building_left_1
ambient_cosmo_plaguelands_group_1 amb_simple_building_right_1
ambient_cosmo_plaguelands_group_1 amb_simple_spideryard_1
ambient_cosmo_plaguelands_group_1 amb_simple_tankyard_1
bool held = false  # a public event is on: nobody comes back before it is over
bool making_room = false

# A public event is about to start here (its bundle's script). The game has 40 enemies out at a time in an area (seen in the game), and
# the groups ask for more than that between them: the event's would wait until one of the others falls. So the groups with a
# player near them stay, and of the rest as many as make 5 squads; the others go, and come back after it.
def make_room():
    held = true
    groups = [amb_dropship_hanger_1, amb_dropship_tankyard_1, amb_dropship_tankyard_2, amb_simple_backyard_1, amb_simple_backyard_2, amb_simple_backyard_3, amb_simple_building_center_1, amb_simple_building_left_1, amb_simple_building_right_1, amb_simple_spideryard_1, amb_simple_tankyard_1]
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
        for group in [amb_dropship_hanger_1, amb_dropship_tankyard_1, amb_dropship_tankyard_2, amb_simple_backyard_1, amb_simple_backyard_2, amb_simple_backyard_3, amb_simple_building_center_1, amb_simple_building_left_1, amb_simple_building_right_1, amb_simple_spideryard_1, amb_simple_tankyard_1]:
            group.is_gone()

def event_is_over():
    held = false

@startup()
script sc_ambient():
    amb_dropship_hanger_1.arm()
    amb_dropship_tankyard_1.arm()
    amb_dropship_tankyard_2.arm()
    amb_simple_backyard_1.arm()
    amb_simple_backyard_2.arm()
    amb_simple_backyard_3.arm()
    amb_simple_building_center_1.arm()
    amb_simple_building_left_1.arm()
    amb_simple_building_right_1.arm()
    amb_simple_spideryard_1.arm()
    amb_simple_tankyard_1.arm()
    sc_amb_dropship_hanger_1.wake()
    sc_amb_dropship_tankyard_1.wake()
    sc_amb_dropship_tankyard_2.wake()
    sc_amb_simple_backyard_1.wake()
    sc_amb_simple_backyard_2.wake()
    sc_amb_simple_backyard_3.wake()
    sc_amb_simple_building_center_1.wake()
    sc_amb_simple_building_left_1.wake()
    sc_amb_simple_building_right_1.wake()
    sc_amb_simple_spideryard_1.wake()
    sc_amb_simple_tankyard_1.wake()
    sc_makes_room.wake()

script sc_amb_dropship_hanger_1():
    later = held
    if held:
        sleep_until(not held)
    amb_dropship_hanger_1.start(later)
    while true:
        sleep_until(not held and amb_dropship_hanger_1.back())  # dead 10 s (open value, ours)
        amb_dropship_hanger_1.start(true)

script sc_amb_dropship_tankyard_1():
    later = held
    if held:
        sleep_until(not held)
    amb_dropship_tankyard_1.start(later)
    while true:
        sleep_until(not held and amb_dropship_tankyard_1.back())  # dead 10 s (open value, ours)
        amb_dropship_tankyard_1.start(true)

script sc_amb_dropship_tankyard_2():
    later = held
    if held:
        sleep_until(not held)
    amb_dropship_tankyard_2.start(later)
    while true:
        sleep_until(not held and amb_dropship_tankyard_2.back())  # dead 10 s (open value, ours)
        amb_dropship_tankyard_2.start(true)

script sc_amb_simple_backyard_1():
    later = held
    if held:
        sleep_until(not held)
    amb_simple_backyard_1.start(later)
    while true:
        sleep_until(not held and amb_simple_backyard_1.back())  # dead 10 s (open value, ours)
        amb_simple_backyard_1.start(true)

script sc_amb_simple_backyard_2():
    later = held
    if held:
        sleep_until(not held)
    amb_simple_backyard_2.start(later)
    while true:
        sleep_until(not held and amb_simple_backyard_2.back())  # dead 10 s (open value, ours)
        amb_simple_backyard_2.start(true)

script sc_amb_simple_backyard_3():
    later = held
    if held:
        sleep_until(not held)
    amb_simple_backyard_3.start(later)
    while true:
        sleep_until(not held and amb_simple_backyard_3.back())  # dead 10 s (open value, ours)
        amb_simple_backyard_3.start(true)

script sc_amb_simple_building_center_1():
    later = held
    if held:
        sleep_until(not held)
    amb_simple_building_center_1.start(later)
    while true:
        sleep_until(not held and amb_simple_building_center_1.back())  # dead 10 s (open value, ours)
        amb_simple_building_center_1.start(true)

script sc_amb_simple_building_left_1():
    later = held
    if held:
        sleep_until(not held)
    amb_simple_building_left_1.start(later)
    while true:
        sleep_until(not held and amb_simple_building_left_1.back())  # dead 10 s (open value, ours)
        amb_simple_building_left_1.start(true)

script sc_amb_simple_building_right_1():
    later = held
    if held:
        sleep_until(not held)
    amb_simple_building_right_1.start(later)
    while true:
        sleep_until(not held and amb_simple_building_right_1.back())  # dead 10 s (open value, ours)
        amb_simple_building_right_1.start(true)

script sc_amb_simple_spideryard_1():
    later = held
    if held:
        sleep_until(not held)
    amb_simple_spideryard_1.start(later)
    while true:
        sleep_until(not held and amb_simple_spideryard_1.back())  # dead 10 s (open value, ours)
        amb_simple_spideryard_1.start(true)

script sc_amb_simple_tankyard_1():
    later = held
    if held:
        sleep_until(not held)
    amb_simple_tankyard_1.start(later)
    while true:
        sleep_until(not held and amb_simple_tankyard_1.back())  # dead 10 s (open value, ours)
        amb_simple_tankyard_1.start(true)
