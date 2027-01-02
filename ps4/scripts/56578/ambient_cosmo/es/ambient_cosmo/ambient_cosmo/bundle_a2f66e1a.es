# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_a2f66e1a.es
#
# The Cosmodrome, slice set 48: ambient bundle 0xa2f66e1a, 9 groups, 12 squads, 3 patrol beacons.
# Generated (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad
# counts. Inferred from the row names: a group's squads take its objective and its monitor opens
# it. Ours: placed as the area loads (a transport comes on a player or after 20 s), and back at
# its later places once the whole group has been dead 10 s, also with a player near. Open: both
# numbers. Not Bungie's script. The beacons are there from the start, as the original's were in
# recorded missions of these areas (act_mars_m01_valley). They are the posts alone: what a player
# uses at one is the patrol's own (patrol_*).

@activity_bundle(0xa2f66e1a)
ambient_cosmo_group_1 amb_smpl_cave_domea01
ambient_cosmo_group_1 amb_smpl_cave_drysea01
ambient_cosmo_group_1 amb_smpl_cave_entrance_domea01
ambient_cosmo_group_2 amb_smpl_cluster_mid01
ambient_cosmo_group_1 amb_smpl_cluster_mound01
ambient_cosmo_group_1 amb_smpl_cluster_north01
ambient_cosmo_group_2 amb_smpl_domea01
ambient_cosmo_group_2 amb_smpl_lonemid_deltas01
ambient_cosmo_group_1 amb_smpl_lonetail_drysea01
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
    groups = [amb_smpl_cave_domea01, amb_smpl_cave_drysea01, amb_smpl_cave_entrance_domea01, amb_smpl_cluster_mid01, amb_smpl_cluster_mound01, amb_smpl_cluster_north01, amb_smpl_domea01, amb_smpl_lonemid_deltas01, amb_smpl_lonetail_drysea01]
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
        for group in [amb_smpl_cave_domea01, amb_smpl_cave_drysea01, amb_smpl_cave_entrance_domea01, amb_smpl_cluster_mid01, amb_smpl_cluster_mound01, amb_smpl_cluster_north01, amb_smpl_domea01, amb_smpl_lonemid_deltas01, amb_smpl_lonetail_drysea01]:
            group.is_gone()

def event_is_over():
    held = false

@startup()
script sc_ambient():
    amb_smpl_cave_domea01.arm()
    amb_smpl_cave_drysea01.arm()
    amb_smpl_cave_entrance_domea01.arm()
    amb_smpl_cluster_mid01.arm()
    amb_smpl_cluster_mound01.arm()
    amb_smpl_cluster_north01.arm()
    amb_smpl_domea01.arm()
    amb_smpl_lonemid_deltas01.arm()
    amb_smpl_lonetail_drysea01.arm()
    sc_amb_smpl_cave_domea01.wake()
    sc_amb_smpl_cave_drysea01.wake()
    sc_amb_smpl_cave_entrance_domea01.wake()
    sc_amb_smpl_cluster_mid01.wake()
    sc_amb_smpl_cluster_mound01.wake()
    sc_amb_smpl_cluster_north01.wake()
    sc_amb_smpl_domea01.wake()
    sc_amb_smpl_lonemid_deltas01.wake()
    sc_amb_smpl_lonetail_drysea01.wake()
    sc_makes_room.wake()

script sc_amb_smpl_cave_domea01():
    later = out > 23 or held
    sleep_until(not held and (amb_smpl_cave_domea01.reached() or out <= 23))
    out = out + 3
    amb_smpl_cave_domea01.start(later)
    while true:
        sleep_until(not held and amb_smpl_cave_domea01.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (amb_smpl_cave_domea01.reached() or out <= 23))
        out = out + 3
        amb_smpl_cave_domea01.start(true)

script sc_amb_smpl_cave_drysea01():
    later = out > 23 or held
    sleep_until(not held and (amb_smpl_cave_drysea01.reached() or out <= 23))
    out = out + 3
    amb_smpl_cave_drysea01.start(later)
    while true:
        sleep_until(not held and amb_smpl_cave_drysea01.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (amb_smpl_cave_drysea01.reached() or out <= 23))
        out = out + 3
        amb_smpl_cave_drysea01.start(true)

script sc_amb_smpl_cave_entrance_domea01():
    later = out > 25 or held
    sleep_until(not held and (amb_smpl_cave_entrance_domea01.reached() or out <= 25))
    out = out + 1
    amb_smpl_cave_entrance_domea01.start(later)
    while true:
        sleep_until(not held and amb_smpl_cave_entrance_domea01.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (amb_smpl_cave_entrance_domea01.reached() or out <= 25))
        out = out + 1
        amb_smpl_cave_entrance_domea01.start(true)

script sc_amb_smpl_cluster_mid01():
    later = out > 22 or held
    sleep_until(not held and (amb_smpl_cluster_mid01.reached() or out <= 22))
    out = out + 4
    amb_smpl_cluster_mid01.start(later)
    while true:
        sleep_until(not held and amb_smpl_cluster_mid01.back())  # dead 10 s (open value, ours)
        out = out - 4
        sleep_until(not held and (amb_smpl_cluster_mid01.reached() or out <= 22))
        out = out + 4
        amb_smpl_cluster_mid01.start(true)

script sc_amb_smpl_cluster_mound01():
    later = out > 23 or held
    sleep_until(not held and (amb_smpl_cluster_mound01.reached() or out <= 23))
    out = out + 3
    amb_smpl_cluster_mound01.start(later)
    while true:
        sleep_until(not held and amb_smpl_cluster_mound01.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (amb_smpl_cluster_mound01.reached() or out <= 23))
        out = out + 3
        amb_smpl_cluster_mound01.start(true)

script sc_amb_smpl_cluster_north01():
    later = out > 23 or held
    sleep_until(not held and (amb_smpl_cluster_north01.reached() or out <= 23))
    out = out + 3
    amb_smpl_cluster_north01.start(later)
    while true:
        sleep_until(not held and amb_smpl_cluster_north01.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (amb_smpl_cluster_north01.reached() or out <= 23))
        out = out + 3
        amb_smpl_cluster_north01.start(true)

script sc_amb_smpl_domea01():
    later = out > 24 or held
    sleep_until(not held and (amb_smpl_domea01.reached() or out <= 24))
    out = out + 2
    amb_smpl_domea01.start(later)
    while true:
        sleep_until(not held and amb_smpl_domea01.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (amb_smpl_domea01.reached() or out <= 24))
        out = out + 2
        amb_smpl_domea01.start(true)

script sc_amb_smpl_lonemid_deltas01():
    later = out > 22 or held
    sleep_until(not held and (amb_smpl_lonemid_deltas01.reached() or out <= 22))
    out = out + 4
    amb_smpl_lonemid_deltas01.start(later)
    while true:
        sleep_until(not held and amb_smpl_lonemid_deltas01.back())  # dead 10 s (open value, ours)
        out = out - 4
        sleep_until(not held and (amb_smpl_lonemid_deltas01.reached() or out <= 22))
        out = out + 4
        amb_smpl_lonemid_deltas01.start(true)

script sc_amb_smpl_lonetail_drysea01():
    later = out > 20 or held
    sleep_until(not held and (amb_smpl_lonetail_drysea01.reached() or out <= 20))
    out = out + 6
    amb_smpl_lonetail_drysea01.start(later)
    while true:
        sleep_until(not held and amb_smpl_lonetail_drysea01.back())  # dead 10 s (open value, ours)
        out = out - 6
        sleep_until(not held and (amb_smpl_lonetail_drysea01.reached() or out <= 20))
        out = out + 6
        amb_smpl_lonetail_drysea01.start(true)
