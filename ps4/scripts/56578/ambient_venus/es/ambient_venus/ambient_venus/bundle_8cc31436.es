# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_venus\ambient_venus\bundle_8cc31436.es
#
# Venus, slice set 120: ambient bundle 0x8cc31436, 6 groups, 7 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0x8cc31436)
ambient_venus_group_1 fallen_simple_encounter01
ambient_venus_group_2 fallen_simple_encounter02
ambient_venus_group_1 fallen_simple_encounter03
ambient_venus_group_1 vex_simple_encounter01
ambient_venus_group_1 vex_simple_encounter02
ambient_venus_group_1 vex_simple_encounter03

@startup()
script sc_ambient():
    fallen_simple_encounter01.arm()
    fallen_simple_encounter02.arm()
    fallen_simple_encounter03.arm()
    vex_simple_encounter01.arm()
    vex_simple_encounter02.arm()
    vex_simple_encounter03.arm()
    sc_fallen_simple_encounter01.wake()
    sc_fallen_simple_encounter02.wake()
    sc_fallen_simple_encounter03.wake()
    sc_vex_simple_encounter01.wake()
    sc_vex_simple_encounter02.wake()
    sc_vex_simple_encounter03.wake()

script sc_fallen_simple_encounter01():
    sleep_until_timeout(fallen_simple_encounter01.reached(), 20)  # open value, ours
    fallen_simple_encounter01.start()
    while true:
        sleep_until(fallen_simple_encounter01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        fallen_simple_encounter01.start()

script sc_fallen_simple_encounter02():
    sleep_until_timeout(fallen_simple_encounter02.reached(), 20)  # open value, ours
    fallen_simple_encounter02.start()
    while true:
        sleep_until(fallen_simple_encounter02.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        fallen_simple_encounter02.start()

script sc_fallen_simple_encounter03():
    sleep_until_timeout(fallen_simple_encounter03.reached(), 20)  # open value, ours
    fallen_simple_encounter03.start()
    while true:
        sleep_until(fallen_simple_encounter03.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        fallen_simple_encounter03.start()

script sc_vex_simple_encounter01():
    sleep_until_timeout(vex_simple_encounter01.reached(), 20)  # open value, ours
    vex_simple_encounter01.start()
    while true:
        sleep_until(vex_simple_encounter01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        vex_simple_encounter01.start()

script sc_vex_simple_encounter02():
    sleep_until_timeout(vex_simple_encounter02.reached(), 20)  # open value, ours
    vex_simple_encounter02.start()
    while true:
        sleep_until(vex_simple_encounter02.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        vex_simple_encounter02.start()

script sc_vex_simple_encounter03():
    sleep_until_timeout(vex_simple_encounter03.reached(), 20)  # open value, ours
    vex_simple_encounter03.start()
    while true:
        sleep_until(vex_simple_encounter03.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        vex_simple_encounter03.start()
