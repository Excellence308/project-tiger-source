# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo_plaguelands\ambient_cosmo_plaguelands\bundle_892918fc.es
#
# The Plaguelands, slice set 56: ambient bundle 0x892918fc, 11 groups, 11 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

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

script sc_amb_dropship_hanger_1():
    sleep_until_timeout(amb_dropship_hanger_1.reached(), 20)  # open value, ours
    amb_dropship_hanger_1.start()
    while true:
        sleep_until(amb_dropship_hanger_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_dropship_hanger_1.start()

script sc_amb_dropship_tankyard_1():
    sleep_until_timeout(amb_dropship_tankyard_1.reached(), 20)  # open value, ours
    amb_dropship_tankyard_1.start()
    while true:
        sleep_until(amb_dropship_tankyard_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_dropship_tankyard_1.start()

script sc_amb_dropship_tankyard_2():
    sleep_until_timeout(amb_dropship_tankyard_2.reached(), 20)  # open value, ours
    amb_dropship_tankyard_2.start()
    while true:
        sleep_until(amb_dropship_tankyard_2.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_dropship_tankyard_2.start()

script sc_amb_simple_backyard_1():
    sleep_until_timeout(amb_simple_backyard_1.reached(), 20)  # open value, ours
    amb_simple_backyard_1.start()
    while true:
        sleep_until(amb_simple_backyard_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_backyard_1.start()

script sc_amb_simple_backyard_2():
    sleep_until_timeout(amb_simple_backyard_2.reached(), 20)  # open value, ours
    amb_simple_backyard_2.start()
    while true:
        sleep_until(amb_simple_backyard_2.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_backyard_2.start()

script sc_amb_simple_backyard_3():
    sleep_until_timeout(amb_simple_backyard_3.reached(), 20)  # open value, ours
    amb_simple_backyard_3.start()
    while true:
        sleep_until(amb_simple_backyard_3.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_backyard_3.start()

script sc_amb_simple_building_center_1():
    sleep_until_timeout(amb_simple_building_center_1.reached(), 20)  # open value, ours
    amb_simple_building_center_1.start()
    while true:
        sleep_until(amb_simple_building_center_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_building_center_1.start()

script sc_amb_simple_building_left_1():
    sleep_until_timeout(amb_simple_building_left_1.reached(), 20)  # open value, ours
    amb_simple_building_left_1.start()
    while true:
        sleep_until(amb_simple_building_left_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_building_left_1.start()

script sc_amb_simple_building_right_1():
    sleep_until_timeout(amb_simple_building_right_1.reached(), 20)  # open value, ours
    amb_simple_building_right_1.start()
    while true:
        sleep_until(amb_simple_building_right_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_building_right_1.start()

script sc_amb_simple_spideryard_1():
    sleep_until_timeout(amb_simple_spideryard_1.reached(), 20)  # open value, ours
    amb_simple_spideryard_1.start()
    while true:
        sleep_until(amb_simple_spideryard_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_spideryard_1.start()

script sc_amb_simple_tankyard_1():
    sleep_until_timeout(amb_simple_tankyard_1.reached(), 20)  # open value, ours
    amb_simple_tankyard_1.start()
    while true:
        sleep_until(amb_simple_tankyard_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_tankyard_1.start()
