# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_f447f610.es
#
# The Cosmodrome, slice set 160: ambient bundle 0xf447f610, 8 groups, 15 squads, 3 patrol beacons.
# Generated (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad
# counts. Inferred from the row names: a group's squads take its objective and its monitor opens
# it. Ours: place on a player or after 20 s, and again once the whole group has been dead 120 s (a
# group with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's
# script. The beacons are there from the start, as the original's were in recorded missions of
# these areas (act_mars_m01_valley). They are the posts alone: what a player uses at one is the
# patrol's own (patrol_*).

@activity_bundle(0xf447f610)
ambient_cosmo_group_2 amb_smpl_fallen_center01
ambient_cosmo_group_2 amb_smpl_fallen_command01
ambient_cosmo_group_2 amb_smpl_fallen_command02
ambient_cosmo_group_2 amb_smpl_fallen_front02
ambient_cosmo_group_2 amb_smpl_hive_center01
ambient_cosmo_group_2 amb_smpl_hive_front01
ambient_cosmo_group_1 amb_smpl_hive_platform01
ambient_cosmo_group_2 amb_smpl_hive_turntable01
static_array<object, 3> patrol_beacons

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
    groups = [amb_smpl_fallen_center01, amb_smpl_fallen_command01, amb_smpl_fallen_command02, amb_smpl_fallen_front02, amb_smpl_hive_center01, amb_smpl_hive_front01, amb_smpl_hive_platform01, amb_smpl_hive_turntable01]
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
        for group in [amb_smpl_fallen_center01, amb_smpl_fallen_command01, amb_smpl_fallen_command02, amb_smpl_fallen_front02, amb_smpl_hive_center01, amb_smpl_hive_front01, amb_smpl_hive_platform01, amb_smpl_hive_turntable01]:
            group.is_gone()

def event_is_over():
    held = false

@startup()
script sc_ambient():
    amb_smpl_fallen_center01.arm()
    amb_smpl_fallen_command01.arm()
    amb_smpl_fallen_command02.arm()
    amb_smpl_fallen_front02.arm()
    amb_smpl_hive_center01.arm()
    amb_smpl_hive_front01.arm()
    amb_smpl_hive_platform01.arm()
    amb_smpl_hive_turntable01.arm()
    sc_amb_smpl_fallen_center01.wake()
    sc_amb_smpl_fallen_command01.wake()
    sc_amb_smpl_fallen_command02.wake()
    sc_amb_smpl_fallen_front02.wake()
    sc_amb_smpl_hive_center01.wake()
    sc_amb_smpl_hive_front01.wake()
    sc_amb_smpl_hive_platform01.wake()
    sc_amb_smpl_hive_turntable01.wake()
    sc_makes_room.wake()

script sc_amb_smpl_fallen_center01():
    sleep_until_timeout(amb_smpl_fallen_center01.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    amb_smpl_fallen_center01.start()
    while true:
        sleep_until(not held and amb_smpl_fallen_center01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_fallen_center01.start()

script sc_amb_smpl_fallen_command01():
    sleep_until_timeout(amb_smpl_fallen_command01.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    amb_smpl_fallen_command01.start()
    while true:
        sleep_until(not held and amb_smpl_fallen_command01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_fallen_command01.start()

script sc_amb_smpl_fallen_command02():
    sleep_until_timeout(amb_smpl_fallen_command02.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    amb_smpl_fallen_command02.start()
    while true:
        sleep_until(not held and amb_smpl_fallen_command02.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_fallen_command02.start()

script sc_amb_smpl_fallen_front02():
    sleep_until_timeout(amb_smpl_fallen_front02.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    amb_smpl_fallen_front02.start()
    while true:
        sleep_until(not held and amb_smpl_fallen_front02.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_fallen_front02.start()

script sc_amb_smpl_hive_center01():
    sleep_until_timeout(amb_smpl_hive_center01.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    amb_smpl_hive_center01.start()
    while true:
        sleep_until(not held and amb_smpl_hive_center01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_hive_center01.start()

script sc_amb_smpl_hive_front01():
    sleep_until_timeout(amb_smpl_hive_front01.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    amb_smpl_hive_front01.start()
    while true:
        sleep_until(not held and amb_smpl_hive_front01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_hive_front01.start()

script sc_amb_smpl_hive_platform01():
    sleep_until_timeout(amb_smpl_hive_platform01.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    amb_smpl_hive_platform01.start()
    while true:
        sleep_until(not held and amb_smpl_hive_platform01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_hive_platform01.start()

script sc_amb_smpl_hive_turntable01():
    sleep_until_timeout(amb_smpl_hive_turntable01.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    amb_smpl_hive_turntable01.start()
    while true:
        sleep_until(not held and amb_smpl_hive_turntable01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_hive_turntable01.start()
