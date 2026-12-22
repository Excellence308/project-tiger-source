# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo_plaguelands\ambient_cosmo_plaguelands\bundle_9a3a8426.es
#
# The Plaguelands, slice set 136: ambient bundle 0x9a3a8426, 13 groups, 17 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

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

script sc_amb_dropship_upper_dock_1():
    sleep_until_timeout(amb_dropship_upper_dock_1.reached(), 20)  # open value, ours
    amb_dropship_upper_dock_1.start()
    while true:
        sleep_until(amb_dropship_upper_dock_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_dropship_upper_dock_1.start()

script sc_amb_dropship_upper_dock_2():
    sleep_until_timeout(amb_dropship_upper_dock_2.reached(), 20)  # open value, ours
    amb_dropship_upper_dock_2.start()
    while true:
        sleep_until(amb_dropship_upper_dock_2.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_dropship_upper_dock_2.start()

script sc_amb_simple_ship_front_1():
    sleep_until_timeout(amb_simple_ship_front_1.reached(), 20)  # open value, ours
    amb_simple_ship_front_1.start()
    while true:
        sleep_until(amb_simple_ship_front_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_ship_front_1.start()

script sc_amb_simple_ship_frontyard_1():
    sleep_until_timeout(amb_simple_ship_frontyard_1.reached(), 20)  # open value, ours
    amb_simple_ship_frontyard_1.start()
    while true:
        sleep_until(amb_simple_ship_frontyard_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_ship_frontyard_1.start()

script sc_amb_simple_ship_frontyard_2():
    sleep_until_timeout(amb_simple_ship_frontyard_2.reached(), 20)  # open value, ours
    amb_simple_ship_frontyard_2.start()
    while true:
        sleep_until(amb_simple_ship_frontyard_2.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_ship_frontyard_2.start()

script sc_amb_simple_ship_side_1():
    sleep_until_timeout(amb_simple_ship_side_1.reached(), 20)  # open value, ours
    amb_simple_ship_side_1.start()
    while true:
        sleep_until(amb_simple_ship_side_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_ship_side_1.start()

script sc_amb_simple_under_dock_cliff_foot_1():
    sleep_until_timeout(amb_simple_under_dock_cliff_foot_1.reached(), 20)  # open value, ours
    amb_simple_under_dock_cliff_foot_1.start()
    while true:
        sleep_until(amb_simple_under_dock_cliff_foot_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_under_dock_cliff_foot_1.start()

script sc_amb_simple_under_dock_cliff_foot_2():
    sleep_until_timeout(amb_simple_under_dock_cliff_foot_2.reached(), 20)  # open value, ours
    amb_simple_under_dock_cliff_foot_2.start()
    while true:
        sleep_until(amb_simple_under_dock_cliff_foot_2.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_under_dock_cliff_foot_2.start()

script sc_amb_simple_under_dock_cliff_top_1():
    sleep_until_timeout(amb_simple_under_dock_cliff_top_1.reached(), 20)  # open value, ours
    amb_simple_under_dock_cliff_top_1.start()
    while true:
        sleep_until(amb_simple_under_dock_cliff_top_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_under_dock_cliff_top_1.start()

script sc_amb_simple_under_dock_large_cave_1():
    sleep_until_timeout(amb_simple_under_dock_large_cave_1.reached(), 20)  # open value, ours
    amb_simple_under_dock_large_cave_1.start()
    while true:
        sleep_until(amb_simple_under_dock_large_cave_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_under_dock_large_cave_1.start()

script sc_amb_simple_under_dock_tank_1():
    sleep_until_timeout(amb_simple_under_dock_tank_1.reached(), 20)  # open value, ours
    amb_simple_under_dock_tank_1.start()
    while true:
        sleep_until(amb_simple_under_dock_tank_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_under_dock_tank_1.start()

script sc_amb_simple_under_dock_tank_2():
    sleep_until_timeout(amb_simple_under_dock_tank_2.reached(), 20)  # open value, ours
    amb_simple_under_dock_tank_2.start()
    while true:
        sleep_until(amb_simple_under_dock_tank_2.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_under_dock_tank_2.start()

script sc_amb_simple_under_dock_water_front_1():
    sleep_until_timeout(amb_simple_under_dock_water_front_1.reached(), 20)  # open value, ours
    amb_simple_under_dock_water_front_1.start()
    while true:
        sleep_until(amb_simple_under_dock_water_front_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_under_dock_water_front_1.start()
