# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_d7f68da0.es
#
# The Cosmodrome, slice set 56: ambient bundle 0xd7f68da0, 13 groups, 14 squads, 3 patrol beacons.
# Generated (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad
# counts. Inferred from the row names: a group's squads take its objective and its monitor opens
# it. Ours: placed as the area loads (a transport comes on a player or after 20 s), and back at
# its later places once the whole group has been dead 10 s, also with a player near. Open: both
# numbers. Not Bungie's script. The beacons are there from the start, as the original's were in
# recorded missions of these areas (act_mars_m01_valley). They are the posts alone: what a player
# uses at one is the patrol's own (patrol_*).

@activity_bundle(0xd7f68da0)
ambient_cosmo_group_1 amb_ambush_cablehive01
ambient_cosmo_group_1 amb_ambush_comms01
ambient_cosmo_group_1_skiff_1_1 amb_dropship_crashedship_1
ambient_cosmo_group_1_skiff_1_1 amb_dropship_hangar_1
ambient_cosmo_group_1_skiff_1_1 amb_dropship_shack_1
ambient_cosmo_group_1 amb_ptrl_smpl_road01
ambient_cosmo_group_1 amb_ptrl_smpl_south01
ambient_cosmo_group_1 amb_smpl_cliffshack01
ambient_cosmo_group_1 amb_smpl_comms01
ambient_cosmo_group_1 amb_smpl_crashedship01
ambient_cosmo_group_1 amb_smpl_overpass01
ambient_cosmo_group_1 amb_smpl_shack01
ambient_cosmo_group_2 amb_smpl_transit01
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
    groups = [amb_ambush_cablehive01, amb_ambush_comms01, amb_dropship_crashedship_1, amb_dropship_hangar_1, amb_dropship_shack_1, amb_ptrl_smpl_road01, amb_ptrl_smpl_south01, amb_smpl_cliffshack01, amb_smpl_comms01, amb_smpl_crashedship01, amb_smpl_overpass01, amb_smpl_shack01, amb_smpl_transit01]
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
        for group in [amb_ambush_cablehive01, amb_ambush_comms01, amb_dropship_crashedship_1, amb_dropship_hangar_1, amb_dropship_shack_1, amb_ptrl_smpl_road01, amb_ptrl_smpl_south01, amb_smpl_cliffshack01, amb_smpl_comms01, amb_smpl_crashedship01, amb_smpl_overpass01, amb_smpl_shack01, amb_smpl_transit01]:
            group.is_gone()

def event_is_over():
    held = false

@startup()
script sc_ambient():
    amb_ambush_cablehive01.arm()
    amb_ambush_comms01.arm()
    amb_dropship_crashedship_1.arm()
    amb_dropship_hangar_1.arm()
    amb_dropship_shack_1.arm()
    amb_ptrl_smpl_road01.arm()
    amb_ptrl_smpl_south01.arm()
    amb_smpl_cliffshack01.arm()
    amb_smpl_comms01.arm()
    amb_smpl_crashedship01.arm()
    amb_smpl_overpass01.arm()
    amb_smpl_shack01.arm()
    amb_smpl_transit01.arm()
    sc_amb_ambush_cablehive01.wake()
    sc_amb_ambush_comms01.wake()
    sc_amb_dropship_crashedship_1.wake()
    sc_amb_dropship_hangar_1.wake()
    sc_amb_dropship_shack_1.wake()
    sc_amb_ptrl_smpl_road01.wake()
    sc_amb_ptrl_smpl_south01.wake()
    sc_amb_smpl_cliffshack01.wake()
    sc_amb_smpl_comms01.wake()
    sc_amb_smpl_crashedship01.wake()
    sc_amb_smpl_overpass01.wake()
    sc_amb_smpl_shack01.wake()
    sc_amb_smpl_transit01.wake()
    sc_makes_room.wake()

script sc_amb_ambush_cablehive01():
    later = out > 24 or held
    sleep_until(not held and (amb_ambush_cablehive01.reached() or out <= 24))
    out = out + 2
    amb_ambush_cablehive01.start(later)
    while true:
        sleep_until(not held and amb_ambush_cablehive01.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (amb_ambush_cablehive01.reached() or out <= 24))
        out = out + 2
        amb_ambush_cablehive01.start(true)

script sc_amb_ambush_comms01():
    later = out > 23 or held
    sleep_until(not held and (amb_ambush_comms01.reached() or out <= 23))
    out = out + 3
    amb_ambush_comms01.start(later)
    while true:
        sleep_until(not held and amb_ambush_comms01.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (amb_ambush_comms01.reached() or out <= 23))
        out = out + 3
        amb_ambush_comms01.start(true)

script sc_amb_dropship_crashedship_1():
    sleep_until_timeout(amb_dropship_crashedship_1.reached(), 20)  # open value, ours
    sleep_until(not held and (amb_dropship_crashedship_1.reached() or out <= 21))
    out = out + 5
    amb_dropship_crashedship_1.start()
    while true:
        sleep_until(not held and amb_dropship_crashedship_1.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (amb_dropship_crashedship_1.reached() or out <= 21))
        out = out + 5
        amb_dropship_crashedship_1.start()

script sc_amb_dropship_hangar_1():
    sleep_until_timeout(amb_dropship_hangar_1.reached(), 35)  # open value, ours
    sleep_until(not held and (amb_dropship_hangar_1.reached() or out <= 19))
    out = out + 7
    amb_dropship_hangar_1.start()
    while true:
        sleep_until(not held and amb_dropship_hangar_1.back())  # dead 10 s (open value, ours)
        out = out - 7
        sleep_until(not held and (amb_dropship_hangar_1.reached() or out <= 19))
        out = out + 7
        amb_dropship_hangar_1.start()

script sc_amb_dropship_shack_1():
    sleep_until_timeout(amb_dropship_shack_1.reached(), 50)  # open value, ours
    sleep_until(not held and (amb_dropship_shack_1.reached() or out <= 21))
    out = out + 5
    amb_dropship_shack_1.start()
    while true:
        sleep_until(not held and amb_dropship_shack_1.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (amb_dropship_shack_1.reached() or out <= 21))
        out = out + 5
        amb_dropship_shack_1.start()

script sc_amb_ptrl_smpl_road01():
    later = out > 23 or held
    sleep_until(not held and (amb_ptrl_smpl_road01.reached() or out <= 23))
    out = out + 3
    amb_ptrl_smpl_road01.start(later)
    while true:
        sleep_until(not held and amb_ptrl_smpl_road01.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (amb_ptrl_smpl_road01.reached() or out <= 23))
        out = out + 3
        amb_ptrl_smpl_road01.start(true)

script sc_amb_ptrl_smpl_south01():
    later = out > 23 or held
    sleep_until(not held and (amb_ptrl_smpl_south01.reached() or out <= 23))
    out = out + 3
    amb_ptrl_smpl_south01.start(later)
    while true:
        sleep_until(not held and amb_ptrl_smpl_south01.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (amb_ptrl_smpl_south01.reached() or out <= 23))
        out = out + 3
        amb_ptrl_smpl_south01.start(true)

script sc_amb_smpl_cliffshack01():
    later = out > 23 or held
    sleep_until(not held and (amb_smpl_cliffshack01.reached() or out <= 23))
    out = out + 3
    amb_smpl_cliffshack01.start(later)
    while true:
        sleep_until(not held and amb_smpl_cliffshack01.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (amb_smpl_cliffshack01.reached() or out <= 23))
        out = out + 3
        amb_smpl_cliffshack01.start(true)

script sc_amb_smpl_comms01():
    later = out > 23 or held
    sleep_until(not held and (amb_smpl_comms01.reached() or out <= 23))
    out = out + 3
    amb_smpl_comms01.start(later)
    while true:
        sleep_until(not held and amb_smpl_comms01.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (amb_smpl_comms01.reached() or out <= 23))
        out = out + 3
        amb_smpl_comms01.start(true)

script sc_amb_smpl_crashedship01():
    later = out > 23 or held
    sleep_until(not held and (amb_smpl_crashedship01.reached() or out <= 23))
    out = out + 3
    amb_smpl_crashedship01.start(later)
    while true:
        sleep_until(not held and amb_smpl_crashedship01.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (amb_smpl_crashedship01.reached() or out <= 23))
        out = out + 3
        amb_smpl_crashedship01.start(true)

script sc_amb_smpl_overpass01():
    later = out > 24 or held
    sleep_until(not held and (amb_smpl_overpass01.reached() or out <= 24))
    out = out + 2
    amb_smpl_overpass01.start(later)
    while true:
        sleep_until(not held and amb_smpl_overpass01.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (amb_smpl_overpass01.reached() or out <= 24))
        out = out + 2
        amb_smpl_overpass01.start(true)

script sc_amb_smpl_shack01():
    later = out > 21 or held
    sleep_until(not held and (amb_smpl_shack01.reached() or out <= 21))
    out = out + 5
    amb_smpl_shack01.start(later)
    while true:
        sleep_until(not held and amb_smpl_shack01.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (amb_smpl_shack01.reached() or out <= 21))
        out = out + 5
        amb_smpl_shack01.start(true)

script sc_amb_smpl_transit01():
    later = out > 24 or held
    sleep_until(not held and (amb_smpl_transit01.reached() or out <= 24))
    out = out + 2
    amb_smpl_transit01.start(later)
    while true:
        sleep_until(not held and amb_smpl_transit01.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (amb_smpl_transit01.reached() or out <= 24))
        out = out + 2
        amb_smpl_transit01.start(true)
