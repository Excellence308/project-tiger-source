# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_venus\ambient_venus\bundle_b9d50318.es
#
# Venus, slice set 80: ambient bundle 0xb9d50318, 8 groups, 8 squads, 3 patrol beacons. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# placed as the area loads (a transport comes on a player or after 20 s), and back at its later
# places once the whole group has been dead 10 s, also with a player near. Open: both numbers. Not
# Bungie's script. The beacons are there from the start, as the original's were in recorded
# missions of these areas (act_mars_m01_valley). They are the posts alone: what a player uses at
# one is the patrol's own (patrol_*).

@activity_bundle(0xb9d50318)
ambient_venus_group_1_skiff_7_2 dropship_fallen_center_hill
ambient_venus_group_1_skiff_6_2 dropship_fallen_cliff_ruins
ambient_venus_group_1 simple_fallen_overhang_hill
ambient_venus_group_1 simple_fallen_overhang_island
ambient_venus_group_1 simple_vex_pillars_cave
ambient_venus_group_1_cloud vex_dropship_cliff_support
ambient_venus_group_1_cloud vex_dropship_gate_steps
ambient_venus_group_1_cloud vex_dropship_middle_support
static_array<object, 3> patrol_beacons

@startup()
script sc_patrol_beacons():
    patrol_beacons[0].create()
    patrol_beacons[1].create()
    patrol_beacons[2].create()
int out = 0  # enemies of the groups that stand: no more than 26, but for a group with a player near (Project Golden Age's number)
bool held = false  # a public event is on: nobody comes back before it is over
bool making_room = false

# A public event is about to start here (its bundle's script). The game has 40 enemies out at a time in an area (seen in the game), and
# the groups ask for more than that between them: the event's would wait until one of the others falls. So the groups with a
# player near them stay, and of the rest as many as make 5 squads; the others go, and come back after it.
def make_room():
    held = true
    groups = [dropship_fallen_center_hill, dropship_fallen_cliff_ruins, simple_fallen_overhang_hill, simple_fallen_overhang_island, simple_vex_pillars_cave, vex_dropship_cliff_support, vex_dropship_gate_steps, vex_dropship_middle_support]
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
        for group in [dropship_fallen_center_hill, dropship_fallen_cliff_ruins, simple_fallen_overhang_hill, simple_fallen_overhang_island, simple_vex_pillars_cave, vex_dropship_cliff_support, vex_dropship_gate_steps, vex_dropship_middle_support]:
            group.is_gone()

def event_is_over():
    held = false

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
    sc_makes_room.wake()

script sc_dropship_fallen_center_hill():
    sleep_until_timeout(dropship_fallen_center_hill.reached(), 20)  # open value, ours
    sleep_until(not held and (dropship_fallen_center_hill.reached() or out <= 20))
    out = out + 6
    dropship_fallen_center_hill.start()
    while true:
        sleep_until(not held and dropship_fallen_center_hill.back())  # dead 10 s (open value, ours)
        out = out - 6
        sleep_until(not held and (dropship_fallen_center_hill.reached() or out <= 20))
        out = out + 6
        dropship_fallen_center_hill.start()

script sc_dropship_fallen_cliff_ruins():
    sleep_until_timeout(dropship_fallen_cliff_ruins.reached(), 35)  # open value, ours
    sleep_until(not held and (dropship_fallen_cliff_ruins.reached() or out <= 16))
    out = out + 10
    dropship_fallen_cliff_ruins.start()
    while true:
        sleep_until(not held and dropship_fallen_cliff_ruins.back())  # dead 10 s (open value, ours)
        out = out - 10
        sleep_until(not held and (dropship_fallen_cliff_ruins.reached() or out <= 16))
        out = out + 10
        dropship_fallen_cliff_ruins.start()

script sc_simple_fallen_overhang_hill():
    later = out > 19 or held
    sleep_until(not held and (simple_fallen_overhang_hill.reached() or out <= 19))
    out = out + 7
    simple_fallen_overhang_hill.start(later)
    while true:
        sleep_until(not held and simple_fallen_overhang_hill.back())  # dead 10 s (open value, ours)
        out = out - 7
        sleep_until(not held and (simple_fallen_overhang_hill.reached() or out <= 19))
        out = out + 7
        simple_fallen_overhang_hill.start(true)

script sc_simple_fallen_overhang_island():
    later = out > 19 or held
    sleep_until(not held and (simple_fallen_overhang_island.reached() or out <= 19))
    out = out + 7
    simple_fallen_overhang_island.start(later)
    while true:
        sleep_until(not held and simple_fallen_overhang_island.back())  # dead 10 s (open value, ours)
        out = out - 7
        sleep_until(not held and (simple_fallen_overhang_island.reached() or out <= 19))
        out = out + 7
        simple_fallen_overhang_island.start(true)

script sc_simple_vex_pillars_cave():
    later = out > 21 or held
    sleep_until(not held and (simple_vex_pillars_cave.reached() or out <= 21))
    out = out + 5
    simple_vex_pillars_cave.start(later)
    while true:
        sleep_until(not held and simple_vex_pillars_cave.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (simple_vex_pillars_cave.reached() or out <= 21))
        out = out + 5
        simple_vex_pillars_cave.start(true)

script sc_vex_dropship_cliff_support():
    sleep_until_timeout(vex_dropship_cliff_support.reached(), 50)  # open value, ours
    sleep_until(not held and (vex_dropship_cliff_support.reached() or out <= 20))
    out = out + 6
    vex_dropship_cliff_support.start()
    while true:
        sleep_until(not held and vex_dropship_cliff_support.back())  # dead 10 s (open value, ours)
        out = out - 6
        sleep_until(not held and (vex_dropship_cliff_support.reached() or out <= 20))
        out = out + 6
        vex_dropship_cliff_support.start()

script sc_vex_dropship_gate_steps():
    sleep_until_timeout(vex_dropship_gate_steps.reached(), 65)  # open value, ours
    sleep_until(not held and (vex_dropship_gate_steps.reached() or out <= 23))
    out = out + 3
    vex_dropship_gate_steps.start()
    while true:
        sleep_until(not held and vex_dropship_gate_steps.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (vex_dropship_gate_steps.reached() or out <= 23))
        out = out + 3
        vex_dropship_gate_steps.start()

script sc_vex_dropship_middle_support():
    sleep_until_timeout(vex_dropship_middle_support.reached(), 80)  # open value, ours
    sleep_until(not held and (vex_dropship_middle_support.reached() or out <= 20))
    out = out + 6
    vex_dropship_middle_support.start()
    while true:
        sleep_until(not held and vex_dropship_middle_support.back())  # dead 10 s (open value, ours)
        out = out - 6
        sleep_until(not held and (vex_dropship_middle_support.reached() or out <= 20))
        out = out + 6
        vex_dropship_middle_support.start()
