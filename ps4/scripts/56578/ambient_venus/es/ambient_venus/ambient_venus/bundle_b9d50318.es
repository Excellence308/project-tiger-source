# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_venus\ambient_venus\bundle_b9d50318.es
#
# Venus, slice set 80: ambient bundle 0xb9d50318, 8 groups, 8 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0xb9d50318)
ambient_venus_group_1 dropship_fallen_center_hill
ambient_venus_group_1 dropship_fallen_cliff_ruins
ambient_venus_group_1 simple_fallen_overhang_hill
ambient_venus_group_1 simple_fallen_overhang_island
ambient_venus_group_1 simple_vex_pillars_cave
ambient_venus_group_1 vex_dropship_cliff_support
ambient_venus_group_1 vex_dropship_gate_steps
ambient_venus_group_1 vex_dropship_middle_support

@startup()
script sc_ambient():
    dropship_fallen_center_hill.arm()
    dropship_fallen_cliff_ruins.arm()
    simple_fallen_overhang_hill.arm()
    simple_fallen_overhang_island.arm()
    simple_vex_pillars_cave.arm()
    vex_dropship_cliff_support.arm()
    vex_dropship_gate_steps.arm()
    vex_dropship_middle_support.arm()
    sc_dropship_fallen_center_hill.wake()
    sc_dropship_fallen_cliff_ruins.wake()
    sc_simple_fallen_overhang_hill.wake()
    sc_simple_fallen_overhang_island.wake()
    sc_simple_vex_pillars_cave.wake()
    sc_vex_dropship_cliff_support.wake()
    sc_vex_dropship_gate_steps.wake()
    sc_vex_dropship_middle_support.wake()

script sc_dropship_fallen_center_hill():
    sleep_until_timeout(dropship_fallen_center_hill.reached(), 20)  # open value, ours
    dropship_fallen_center_hill.start()
    while true:
        sleep_until(dropship_fallen_center_hill.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        dropship_fallen_center_hill.start()

script sc_dropship_fallen_cliff_ruins():
    sleep_until_timeout(dropship_fallen_cliff_ruins.reached(), 20)  # open value, ours
    dropship_fallen_cliff_ruins.start()
    while true:
        sleep_until(dropship_fallen_cliff_ruins.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        dropship_fallen_cliff_ruins.start()

script sc_simple_fallen_overhang_hill():
    sleep_until_timeout(simple_fallen_overhang_hill.reached(), 20)  # open value, ours
    simple_fallen_overhang_hill.start()
    while true:
        sleep_until(simple_fallen_overhang_hill.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_fallen_overhang_hill.start()

script sc_simple_fallen_overhang_island():
    sleep_until_timeout(simple_fallen_overhang_island.reached(), 20)  # open value, ours
    simple_fallen_overhang_island.start()
    while true:
        sleep_until(simple_fallen_overhang_island.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_fallen_overhang_island.start()

script sc_simple_vex_pillars_cave():
    sleep_until_timeout(simple_vex_pillars_cave.reached(), 20)  # open value, ours
    simple_vex_pillars_cave.start()
    while true:
        sleep_until(simple_vex_pillars_cave.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_vex_pillars_cave.start()

script sc_vex_dropship_cliff_support():
    sleep_until_timeout(vex_dropship_cliff_support.reached(), 20)  # open value, ours
    vex_dropship_cliff_support.start()
    while true:
        sleep_until(vex_dropship_cliff_support.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        vex_dropship_cliff_support.start()

script sc_vex_dropship_gate_steps():
    sleep_until_timeout(vex_dropship_gate_steps.reached(), 20)  # open value, ours
    vex_dropship_gate_steps.start()
    while true:
        sleep_until(vex_dropship_gate_steps.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        vex_dropship_gate_steps.start()

script sc_vex_dropship_middle_support():
    sleep_until_timeout(vex_dropship_middle_support.reached(), 20)  # open value, ours
    vex_dropship_middle_support.start()
    while true:
        sleep_until(vex_dropship_middle_support.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        vex_dropship_middle_support.start()
