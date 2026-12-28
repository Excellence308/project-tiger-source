# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_venus\ambient_venus\bundle_e7880c24.es
#
# Venus, slice set 32: ambient bundle 0xe7880c24, 9 groups, 9 squads, 3 patrol beacons. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.
# The beacons are there from the start, as the original's were in recorded missions of these areas
# (act_mars_m01_valley). They are the posts alone: what a player uses at one is the patrol's own
# (patrol_*).

@activity_bundle(0xe7880c24)
ambient_venus_group_1 simple_bridge_front
ambient_venus_group_1 simple_north_back_squad
ambient_venus_group_1 simple_north_hobs_and_gobs
ambient_venus_group_1 simple_north_snipers
ambient_venus_group_1 simple_south_goblins
ambient_venus_group_1 simple_south_minotaurs
ambient_venus_group_1_cloud vexcloud_bridge_ambient
ambient_venus_group_1_cloud vexcloud_bridge_guardians
ambient_venus_group_1_cloud vexcloud_hydra_bridge
static_array<object, 3> patrol_beacons
object o_vex_network_block_a

@startup()
script sc_patrol_beacons():
    patrol_beacons[0].create()
    patrol_beacons[1].create()
    patrol_beacons[2].create()
bool held = false  # a public event is on: nobody comes back before it is over
bool making_room = false

# A public event is about to start here (its bundle's script). The game has 40 enemies out at a time in an area (seen in the game), and
# the groups ask for more than that between them: the event's would wait until one of the others falls. So the groups with a
# player near them stay, and of the rest as many as make 5 squads; the others go, and come back after it.
def make_room():
    held = true
    groups = [simple_bridge_front, simple_north_back_squad, simple_north_hobs_and_gobs, simple_north_snipers, simple_south_goblins, simple_south_minotaurs, vexcloud_bridge_ambient, vexcloud_bridge_guardians, vexcloud_hydra_bridge]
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
        for group in [simple_bridge_front, simple_north_back_squad, simple_north_hobs_and_gobs, simple_north_snipers, simple_south_goblins, simple_south_minotaurs, vexcloud_bridge_ambient, vexcloud_bridge_guardians, vexcloud_hydra_bridge]:
            group.is_gone()

def event_is_over():
    held = false

@startup()
script sc_ambient():
    simple_bridge_front.arm()
    simple_north_back_squad.arm()
    simple_north_hobs_and_gobs.arm()
    simple_north_snipers.arm()
    simple_south_goblins.arm()
    simple_south_minotaurs.arm()
    vexcloud_bridge_ambient.arm()
    vexcloud_bridge_guardians.arm()
    vexcloud_hydra_bridge.arm()
    sc_simple_bridge_front.wake()
    sc_simple_north_back_squad.wake()
    sc_simple_north_hobs_and_gobs.wake()
    sc_simple_north_snipers.wake()
    sc_simple_south_goblins.wake()
    sc_simple_south_minotaurs.wake()
    sc_vexcloud_bridge_ambient.wake()
    sc_vexcloud_bridge_guardians.wake()
    sc_vexcloud_hydra_bridge.wake()
    sc_makes_room.wake()

script sc_simple_bridge_front():
    sleep_until_timeout(simple_bridge_front.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    simple_bridge_front.start()
    while true:
        sleep_until(not held and simple_bridge_front.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_bridge_front.start()

script sc_simple_north_back_squad():
    sleep_until_timeout(simple_north_back_squad.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    simple_north_back_squad.start()
    while true:
        sleep_until(not held and simple_north_back_squad.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_north_back_squad.start()

script sc_simple_north_hobs_and_gobs():
    sleep_until_timeout(simple_north_hobs_and_gobs.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    simple_north_hobs_and_gobs.start()
    while true:
        sleep_until(not held and simple_north_hobs_and_gobs.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_north_hobs_and_gobs.start()

script sc_simple_north_snipers():
    sleep_until_timeout(simple_north_snipers.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    simple_north_snipers.start()
    while true:
        sleep_until(not held and simple_north_snipers.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_north_snipers.start()

script sc_simple_south_goblins():
    sleep_until_timeout(simple_south_goblins.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    simple_south_goblins.start()
    while true:
        sleep_until(not held and simple_south_goblins.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_south_goblins.start()

script sc_simple_south_minotaurs():
    sleep_until_timeout(simple_south_minotaurs.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    simple_south_minotaurs.start()
    while true:
        sleep_until(not held and simple_south_minotaurs.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_south_minotaurs.start()

script sc_vexcloud_bridge_ambient():
    sleep_until_timeout(vexcloud_bridge_ambient.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    vexcloud_bridge_ambient.start()
    while true:
        sleep_until(not held and vexcloud_bridge_ambient.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        vexcloud_bridge_ambient.start()

script sc_vexcloud_bridge_guardians():
    sleep_until_timeout(vexcloud_bridge_guardians.reached(), 35)  # open value, ours
    if held:
        sleep_until(not held)
    vexcloud_bridge_guardians.start()
    while true:
        sleep_until(not held and vexcloud_bridge_guardians.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        vexcloud_bridge_guardians.start()

script sc_vexcloud_hydra_bridge():
    sleep_until_timeout(vexcloud_hydra_bridge.reached(), 50)  # open value, ours
    if held:
        sleep_until(not held)
    vexcloud_hydra_bridge.start()
    while true:
        sleep_until(not held and vexcloud_hydra_bridge.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        vexcloud_hydra_bridge.start()

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    o_vex_network_block_a.snap_device_position(1)
    o_vex_network_block_a.create()

@startup()
script sc_area():
    make_area()
