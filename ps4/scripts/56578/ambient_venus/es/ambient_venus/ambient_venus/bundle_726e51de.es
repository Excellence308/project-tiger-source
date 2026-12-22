# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_venus\ambient_venus\bundle_726e51de.es
#
# Venus, slice set 224: ambient bundle 0x726e51de, 6 groups, 6 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0x726e51de)
ambient_venus_group_1 simple_encounter_1
ambient_venus_group_1 simple_encounter_2
ambient_venus_group_1 simple_encounter_3
ambient_venus_group_1 simple_encounter_4
ambient_venus_group_1 simple_encounter_5
ambient_venus_group_1 simple_encounter_6

@startup()
script sc_ambient():
    simple_encounter_1.arm()
    simple_encounter_2.arm()
    simple_encounter_3.arm()
    simple_encounter_4.arm()
    simple_encounter_5.arm()
    simple_encounter_6.arm()
    sc_simple_encounter_1.wake()
    sc_simple_encounter_2.wake()
    sc_simple_encounter_3.wake()
    sc_simple_encounter_4.wake()
    sc_simple_encounter_5.wake()
    sc_simple_encounter_6.wake()

script sc_simple_encounter_1():
    sleep_until_timeout(simple_encounter_1.reached(), 20)  # open value, ours
    simple_encounter_1.start()
    while true:
        sleep_until(simple_encounter_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_encounter_1.start()

script sc_simple_encounter_2():
    sleep_until_timeout(simple_encounter_2.reached(), 20)  # open value, ours
    simple_encounter_2.start()
    while true:
        sleep_until(simple_encounter_2.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_encounter_2.start()

script sc_simple_encounter_3():
    sleep_until_timeout(simple_encounter_3.reached(), 20)  # open value, ours
    simple_encounter_3.start()
    while true:
        sleep_until(simple_encounter_3.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_encounter_3.start()

script sc_simple_encounter_4():
    sleep_until_timeout(simple_encounter_4.reached(), 20)  # open value, ours
    simple_encounter_4.start()
    while true:
        sleep_until(simple_encounter_4.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_encounter_4.start()

script sc_simple_encounter_5():
    sleep_until_timeout(simple_encounter_5.reached(), 20)  # open value, ours
    simple_encounter_5.start()
    while true:
        sleep_until(simple_encounter_5.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_encounter_5.start()

script sc_simple_encounter_6():
    sleep_until_timeout(simple_encounter_6.reached(), 20)  # open value, ours
    simple_encounter_6.start()
    while true:
        sleep_until(simple_encounter_6.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_encounter_6.start()
