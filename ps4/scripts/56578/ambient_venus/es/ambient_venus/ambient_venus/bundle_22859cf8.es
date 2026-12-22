# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_venus\ambient_venus\bundle_22859cf8.es
#
# Venus, slice set 160: ambient bundle 0x22859cf8, 7 groups, 8 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0x22859cf8)
ambient_venus_group_1 dropship_entrance
ambient_venus_group_1 dropship_outpost
ambient_venus_group_1 simple_entrance
ambient_venus_group_2 simple_headlands
ambient_venus_group_1 simple_outpost
ambient_venus_group_1 simple_street01
ambient_venus_group_1 simple_street02

@startup()
script sc_ambient():
    dropship_entrance.arm()
    dropship_outpost.arm()
    simple_entrance.arm()
    simple_headlands.arm()
    simple_outpost.arm()
    simple_street01.arm()
    simple_street02.arm()
    sc_dropship_entrance.wake()
    sc_dropship_outpost.wake()
    sc_simple_entrance.wake()
    sc_simple_headlands.wake()
    sc_simple_outpost.wake()
    sc_simple_street01.wake()
    sc_simple_street02.wake()

script sc_dropship_entrance():
    sleep_until_timeout(dropship_entrance.reached(), 20)  # open value, ours
    dropship_entrance.start()
    while true:
        sleep_until(dropship_entrance.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        dropship_entrance.start()

script sc_dropship_outpost():
    sleep_until_timeout(dropship_outpost.reached(), 20)  # open value, ours
    dropship_outpost.start()
    while true:
        sleep_until(dropship_outpost.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        dropship_outpost.start()

script sc_simple_entrance():
    sleep_until_timeout(simple_entrance.reached(), 20)  # open value, ours
    simple_entrance.start()
    while true:
        sleep_until(simple_entrance.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_entrance.start()

script sc_simple_headlands():
    sleep_until_timeout(simple_headlands.reached(), 20)  # open value, ours
    simple_headlands.start()
    while true:
        sleep_until(simple_headlands.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_headlands.start()

script sc_simple_outpost():
    sleep_until_timeout(simple_outpost.reached(), 20)  # open value, ours
    simple_outpost.start()
    while true:
        sleep_until(simple_outpost.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_outpost.start()

script sc_simple_street01():
    sleep_until_timeout(simple_street01.reached(), 20)  # open value, ours
    simple_street01.start()
    while true:
        sleep_until(simple_street01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_street01.start()

script sc_simple_street02():
    sleep_until_timeout(simple_street02.reached(), 20)  # open value, ours
    simple_street02.start()
    while true:
        sleep_until(simple_street02.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_street02.start()
