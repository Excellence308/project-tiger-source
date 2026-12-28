# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_venus\ambient_venus\bundle_8cc31436.es
#
# Venus, slice set 120: ambient bundle 0x8cc31436, 6 groups, 7 squads, 2 patrol beacons. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.
# The beacons are there from the start, as the original's were in recorded missions of these areas
# (act_mars_m01_valley). They are the posts alone: what a player uses at one is the patrol's own
# (patrol_*).

@activity_bundle(0x8cc31436)
ambient_venus_group_1 fallen_simple_encounter01
ambient_venus_group_2 fallen_simple_encounter02
ambient_venus_group_1 fallen_simple_encounter03
ambient_venus_group_1 vex_simple_encounter01
ambient_venus_group_1 vex_simple_encounter02
ambient_venus_group_1 vex_simple_encounter03
static_array<object, 2> patrol_beacons

@startup()
script sc_patrol_beacons():
    patrol_beacons[0].create()
    patrol_beacons[1].create()
bool held = false  # a public event is on: nobody comes back before it is over
bool making_room = false

# A public event is about to start here (its bundle's script). The game has 40 enemies out at a time in an area (seen in the game), and
# the groups ask for more than that between them: the event's would wait until one of the others falls. So the groups with a
# player near them stay, and of the rest as many as make 5 squads; the others go, and come back after it.
def make_room():
    held = true
    groups = [fallen_simple_encounter01, fallen_simple_encounter02, fallen_simple_encounter03, vex_simple_encounter01, vex_simple_encounter02, vex_simple_encounter03]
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
        for group in [fallen_simple_encounter01, fallen_simple_encounter02, fallen_simple_encounter03, vex_simple_encounter01, vex_simple_encounter02, vex_simple_encounter03]:
            group.is_gone()

def event_is_over():
    held = false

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
    sc_makes_room.wake()

script sc_fallen_simple_encounter01():
    sleep_until_timeout(fallen_simple_encounter01.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    fallen_simple_encounter01.start()
    while true:
        sleep_until(not held and fallen_simple_encounter01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        fallen_simple_encounter01.start()

script sc_fallen_simple_encounter02():
    sleep_until_timeout(fallen_simple_encounter02.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    fallen_simple_encounter02.start()
    while true:
        sleep_until(not held and fallen_simple_encounter02.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        fallen_simple_encounter02.start()

script sc_fallen_simple_encounter03():
    sleep_until_timeout(fallen_simple_encounter03.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    fallen_simple_encounter03.start()
    while true:
        sleep_until(not held and fallen_simple_encounter03.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        fallen_simple_encounter03.start()

script sc_vex_simple_encounter01():
    sleep_until_timeout(vex_simple_encounter01.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    vex_simple_encounter01.start()
    while true:
        sleep_until(not held and vex_simple_encounter01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        vex_simple_encounter01.start()

script sc_vex_simple_encounter02():
    sleep_until_timeout(vex_simple_encounter02.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    vex_simple_encounter02.start()
    while true:
        sleep_until(not held and vex_simple_encounter02.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        vex_simple_encounter02.start()

script sc_vex_simple_encounter03():
    sleep_until_timeout(vex_simple_encounter03.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    vex_simple_encounter03.start()
    while true:
        sleep_until(not held and vex_simple_encounter03.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        vex_simple_encounter03.start()
