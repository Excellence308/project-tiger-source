# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_venus\ambient_venus\bundle_726e51de.es
#
# Venus, slice set 224: ambient bundle 0x726e51de, 6 groups, 6 squads, 2 patrol beacons. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# placed as the area loads (a transport comes on a player or after 20 s), and back at its later
# places once the whole group has been dead 10 s, also with a player near. Open: both numbers. Not
# Bungie's script. The beacons are there from the start, as the original's were in recorded
# missions of these areas (act_mars_m01_valley). They are the posts alone: what a player uses at
# one is the patrol's own (patrol_*).

@activity_bundle(0x726e51de)
ambient_venus_group_1 simple_encounter_1
ambient_venus_group_1 simple_encounter_2
ambient_venus_group_1 simple_encounter_3
ambient_venus_group_1 simple_encounter_4
ambient_venus_group_1 simple_encounter_5
ambient_venus_group_1 simple_encounter_6
static_array<object, 2> patrol_beacons

@startup()
script sc_patrol_beacons():
    patrol_beacons[0].create()
    patrol_beacons[1].create()
int out = 0  # enemies of the groups that stand: no more than 26, but for a group with a player near (Project Golden Age's number)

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
    later = out > 25
    sleep_until((simple_encounter_1.reached() or out <= 25))
    out = out + 1
    simple_encounter_1.start(later)
    while true:
        sleep_until(simple_encounter_1.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until((simple_encounter_1.reached() or out <= 25))
        out = out + 1
        simple_encounter_1.start(true)

script sc_simple_encounter_2():
    later = out > 25
    sleep_until((simple_encounter_2.reached() or out <= 25))
    out = out + 1
    simple_encounter_2.start(later)
    while true:
        sleep_until(simple_encounter_2.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until((simple_encounter_2.reached() or out <= 25))
        out = out + 1
        simple_encounter_2.start(true)

script sc_simple_encounter_3():
    later = out > 25
    sleep_until((simple_encounter_3.reached() or out <= 25))
    out = out + 1
    simple_encounter_3.start(later)
    while true:
        sleep_until(simple_encounter_3.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until((simple_encounter_3.reached() or out <= 25))
        out = out + 1
        simple_encounter_3.start(true)

script sc_simple_encounter_4():
    later = out > 18
    sleep_until((simple_encounter_4.reached() or out <= 18))
    out = out + 8
    simple_encounter_4.start(later)
    while true:
        sleep_until(simple_encounter_4.back())  # dead 10 s (open value, ours)
        out = out - 8
        sleep_until((simple_encounter_4.reached() or out <= 18))
        out = out + 8
        simple_encounter_4.start(true)

script sc_simple_encounter_5():
    later = out > 18
    sleep_until((simple_encounter_5.reached() or out <= 18))
    out = out + 8
    simple_encounter_5.start(later)
    while true:
        sleep_until(simple_encounter_5.back())  # dead 10 s (open value, ours)
        out = out - 8
        sleep_until((simple_encounter_5.reached() or out <= 18))
        out = out + 8
        simple_encounter_5.start(true)

script sc_simple_encounter_6():
    later = out > 18
    sleep_until((simple_encounter_6.reached() or out <= 18))
    out = out + 8
    simple_encounter_6.start(later)
    while true:
        sleep_until(simple_encounter_6.back())  # dead 10 s (open value, ours)
        out = out - 8
        sleep_until((simple_encounter_6.reached() or out <= 18))
        out = out + 8
        simple_encounter_6.start(true)
