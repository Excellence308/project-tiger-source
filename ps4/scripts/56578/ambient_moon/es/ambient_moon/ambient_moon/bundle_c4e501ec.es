# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_moon\ambient_moon\bundle_c4e501ec.es
#
# The Moon, slice set 48: ambient bundle 0xc4e501ec, 19 groups, 20 squads, 4 patrol beacons.
# Generated (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad
# counts. Inferred from the row names: a group's squads take its objective and its monitor opens
# it. Ours: placed as the area loads (a transport comes on a player or after 20 s), and back at
# its later places once the whole group has been dead 10 s, also with a player near. Open: both
# numbers. Not Bungie's script. The beacons are there from the start, as the original's were in
# recorded missions of these areas (act_mars_m01_valley). They are the posts alone: what a player
# uses at one is the patrol's own (patrol_*).

@activity_bundle(0xc4e501ec)
ambient_moon_group_1_skiff_1_1 sp_dropship_tower
ambient_moon_group_1 sp_simple_commtower_main
ambient_moon_group_1 sp_simple_crossroads_big
ambient_moon_group_1 sp_simple_crossroads_small
ambient_moon_group_1 sp_simple_defense_large
ambient_moon_group_1 sp_simple_defense_small
ambient_moon_group_1 sp_simple_dome
ambient_moon_group_1 sp_simple_edge
ambient_moon_group_1 sp_simple_hab_1f
ambient_moon_group_2 sp_simple_hab_2f
ambient_moon_group_1 sp_simple_hab_outer
ambient_moon_group_1 sp_simple_hab_support
ambient_moon_group_1 sp_simple_loot_hab
ambient_moon_group_1 sp_simple_loot_tower
ambient_moon_group_1 sp_simple_lz_lurkers
ambient_moon_group_1 sp_simple_tower_hill
ambient_moon_group_1 sp_simple_tower_large
ambient_moon_group_1 sp_simple_tower_small
ambient_moon_group_1 sp_simple_tower_sniper
static_array<object, 4> patrol_beacons

@startup()
script sc_patrol_beacons():
    patrol_beacons[0].create()
    patrol_beacons[1].create()
    patrol_beacons[2].create()
    patrol_beacons[3].create()
int out = 0  # enemies of the groups that stand: no more than 26, but for a group with a player near (Project Golden Age's number)
bool held = false  # a public event is on: nobody comes back before it is over
bool making_room = false

# A public event is about to start here (its bundle's script). The game has 40 enemies out at a time in an area (seen in the game), and
# the groups ask for more than that between them: the event's would wait until one of the others falls. So the groups with a
# player near them stay, and of the rest as many as make 5 squads; the others go, and come back after it.
def make_room():
    held = true
    groups = [sp_dropship_tower, sp_simple_commtower_main, sp_simple_crossroads_big, sp_simple_crossroads_small, sp_simple_defense_large, sp_simple_defense_small, sp_simple_dome, sp_simple_edge, sp_simple_hab_1f, sp_simple_hab_2f, sp_simple_hab_outer, sp_simple_hab_support, sp_simple_loot_hab, sp_simple_loot_tower, sp_simple_lz_lurkers, sp_simple_tower_hill, sp_simple_tower_large, sp_simple_tower_small, sp_simple_tower_sniper]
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
        for group in [sp_dropship_tower, sp_simple_commtower_main, sp_simple_crossroads_big, sp_simple_crossroads_small, sp_simple_defense_large, sp_simple_defense_small, sp_simple_dome, sp_simple_edge, sp_simple_hab_1f, sp_simple_hab_2f, sp_simple_hab_outer, sp_simple_hab_support, sp_simple_loot_hab, sp_simple_loot_tower, sp_simple_lz_lurkers, sp_simple_tower_hill, sp_simple_tower_large, sp_simple_tower_small, sp_simple_tower_sniper]:
            group.is_gone()

def event_is_over():
    held = false

@startup()
script sc_ambient():
    sp_dropship_tower.arm()
    sp_simple_commtower_main.arm()
    sp_simple_crossroads_big.arm()
    sp_simple_crossroads_small.arm()
    sp_simple_defense_large.arm()
    sp_simple_defense_small.arm()
    sp_simple_dome.arm()
    sp_simple_edge.arm()
    sp_simple_hab_1f.arm()
    sp_simple_hab_2f.arm()
    sp_simple_hab_outer.arm()
    sp_simple_hab_support.arm()
    sp_simple_loot_hab.arm()
    sp_simple_loot_tower.arm()
    sp_simple_lz_lurkers.arm()
    sp_simple_tower_hill.arm()
    sp_simple_tower_large.arm()
    sp_simple_tower_small.arm()
    sp_simple_tower_sniper.arm()
    sc_sp_dropship_tower.wake()
    sc_sp_simple_commtower_main.wake()
    sc_sp_simple_crossroads_big.wake()
    sc_sp_simple_crossroads_small.wake()
    sc_sp_simple_defense_large.wake()
    sc_sp_simple_defense_small.wake()
    sc_sp_simple_dome.wake()
    sc_sp_simple_edge.wake()
    sc_sp_simple_hab_1f.wake()
    sc_sp_simple_hab_2f.wake()
    sc_sp_simple_hab_outer.wake()
    sc_sp_simple_hab_support.wake()
    sc_sp_simple_loot_hab.wake()
    sc_sp_simple_loot_tower.wake()
    sc_sp_simple_lz_lurkers.wake()
    sc_sp_simple_tower_hill.wake()
    sc_sp_simple_tower_large.wake()
    sc_sp_simple_tower_small.wake()
    sc_sp_simple_tower_sniper.wake()
    sc_makes_room.wake()

script sc_sp_dropship_tower():
    sleep_until_timeout(sp_dropship_tower.reached(), 20)  # open value, ours
    sleep_until(not held and (sp_dropship_tower.reached() or out <= 22))
    out = out + 4
    sp_dropship_tower.start()
    while true:
        sleep_until(not held and sp_dropship_tower.back())  # dead 10 s (open value, ours)
        out = out - 4
        sleep_until(not held and (sp_dropship_tower.reached() or out <= 22))
        out = out + 4
        sp_dropship_tower.start()

script sc_sp_simple_commtower_main():
    later = out > 25 or held
    sleep_until(not held and (sp_simple_commtower_main.reached() or out <= 25))
    out = out + 1
    sp_simple_commtower_main.start(later)
    while true:
        sleep_until(not held and sp_simple_commtower_main.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (sp_simple_commtower_main.reached() or out <= 25))
        out = out + 1
        sp_simple_commtower_main.start(true)

script sc_sp_simple_crossroads_big():
    later = out > 23 or held
    sleep_until(not held and (sp_simple_crossroads_big.reached() or out <= 23))
    out = out + 3
    sp_simple_crossroads_big.start(later)
    while true:
        sleep_until(not held and sp_simple_crossroads_big.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (sp_simple_crossroads_big.reached() or out <= 23))
        out = out + 3
        sp_simple_crossroads_big.start(true)

script sc_sp_simple_crossroads_small():
    later = out > 23 or held
    sleep_until(not held and (sp_simple_crossroads_small.reached() or out <= 23))
    out = out + 3
    sp_simple_crossroads_small.start(later)
    while true:
        sleep_until(not held and sp_simple_crossroads_small.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (sp_simple_crossroads_small.reached() or out <= 23))
        out = out + 3
        sp_simple_crossroads_small.start(true)

script sc_sp_simple_defense_large():
    later = out > 23 or held
    sleep_until(not held and (sp_simple_defense_large.reached() or out <= 23))
    out = out + 3
    sp_simple_defense_large.start(later)
    while true:
        sleep_until(not held and sp_simple_defense_large.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (sp_simple_defense_large.reached() or out <= 23))
        out = out + 3
        sp_simple_defense_large.start(true)

script sc_sp_simple_defense_small():
    later = out > 24 or held
    sleep_until(not held and (sp_simple_defense_small.reached() or out <= 24))
    out = out + 2
    sp_simple_defense_small.start(later)
    while true:
        sleep_until(not held and sp_simple_defense_small.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_simple_defense_small.reached() or out <= 24))
        out = out + 2
        sp_simple_defense_small.start(true)

script sc_sp_simple_dome():
    later = out > 21 or held
    sleep_until(not held and (sp_simple_dome.reached() or out <= 21))
    out = out + 5
    sp_simple_dome.start(later)
    while true:
        sleep_until(not held and sp_simple_dome.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (sp_simple_dome.reached() or out <= 21))
        out = out + 5
        sp_simple_dome.start(true)

script sc_sp_simple_edge():
    later = out > 25 or held
    sleep_until(not held and (sp_simple_edge.reached() or out <= 25))
    out = out + 1
    sp_simple_edge.start(later)
    while true:
        sleep_until(not held and sp_simple_edge.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (sp_simple_edge.reached() or out <= 25))
        out = out + 1
        sp_simple_edge.start(true)

script sc_sp_simple_hab_1f():
    later = out > 23 or held
    sleep_until(not held and (sp_simple_hab_1f.reached() or out <= 23))
    out = out + 3
    sp_simple_hab_1f.start(later)
    while true:
        sleep_until(not held and sp_simple_hab_1f.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (sp_simple_hab_1f.reached() or out <= 23))
        out = out + 3
        sp_simple_hab_1f.start(true)

script sc_sp_simple_hab_2f():
    later = out > 20 or held
    sleep_until(not held and (sp_simple_hab_2f.reached() or out <= 20))
    out = out + 6
    sp_simple_hab_2f.start(later)
    while true:
        sleep_until(not held and sp_simple_hab_2f.back())  # dead 10 s (open value, ours)
        out = out - 6
        sleep_until(not held and (sp_simple_hab_2f.reached() or out <= 20))
        out = out + 6
        sp_simple_hab_2f.start(true)

script sc_sp_simple_hab_outer():
    later = out > 25 or held
    sleep_until(not held and (sp_simple_hab_outer.reached() or out <= 25))
    out = out + 1
    sp_simple_hab_outer.start(later)
    while true:
        sleep_until(not held and sp_simple_hab_outer.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (sp_simple_hab_outer.reached() or out <= 25))
        out = out + 1
        sp_simple_hab_outer.start(true)

script sc_sp_simple_hab_support():
    later = out > 23 or held
    sleep_until(not held and (sp_simple_hab_support.reached() or out <= 23))
    out = out + 3
    sp_simple_hab_support.start(later)
    while true:
        sleep_until(not held and sp_simple_hab_support.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (sp_simple_hab_support.reached() or out <= 23))
        out = out + 3
        sp_simple_hab_support.start(true)

script sc_sp_simple_loot_hab():
    later = out > 24 or held
    sleep_until(not held and (sp_simple_loot_hab.reached() or out <= 24))
    out = out + 2
    sp_simple_loot_hab.start(later)
    while true:
        sleep_until(not held and sp_simple_loot_hab.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_simple_loot_hab.reached() or out <= 24))
        out = out + 2
        sp_simple_loot_hab.start(true)

script sc_sp_simple_loot_tower():
    later = out > 25 or held
    sleep_until(not held and (sp_simple_loot_tower.reached() or out <= 25))
    out = out + 1
    sp_simple_loot_tower.start(later)
    while true:
        sleep_until(not held and sp_simple_loot_tower.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (sp_simple_loot_tower.reached() or out <= 25))
        out = out + 1
        sp_simple_loot_tower.start(true)

script sc_sp_simple_lz_lurkers():
    later = out > 24 or held
    sleep_until(not held and (sp_simple_lz_lurkers.reached() or out <= 24))
    out = out + 2
    sp_simple_lz_lurkers.start(later)
    while true:
        sleep_until(not held and sp_simple_lz_lurkers.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_simple_lz_lurkers.reached() or out <= 24))
        out = out + 2
        sp_simple_lz_lurkers.start(true)

script sc_sp_simple_tower_hill():
    later = out > 23 or held
    sleep_until(not held and (sp_simple_tower_hill.reached() or out <= 23))
    out = out + 3
    sp_simple_tower_hill.start(later)
    while true:
        sleep_until(not held and sp_simple_tower_hill.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (sp_simple_tower_hill.reached() or out <= 23))
        out = out + 3
        sp_simple_tower_hill.start(true)

script sc_sp_simple_tower_large():
    later = out > 23 or held
    sleep_until(not held and (sp_simple_tower_large.reached() or out <= 23))
    out = out + 3
    sp_simple_tower_large.start(later)
    while true:
        sleep_until(not held and sp_simple_tower_large.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (sp_simple_tower_large.reached() or out <= 23))
        out = out + 3
        sp_simple_tower_large.start(true)

script sc_sp_simple_tower_small():
    later = out > 23 or held
    sleep_until(not held and (sp_simple_tower_small.reached() or out <= 23))
    out = out + 3
    sp_simple_tower_small.start(later)
    while true:
        sleep_until(not held and sp_simple_tower_small.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (sp_simple_tower_small.reached() or out <= 23))
        out = out + 3
        sp_simple_tower_small.start(true)

script sc_sp_simple_tower_sniper():
    later = out > 25 or held
    sleep_until(not held and (sp_simple_tower_sniper.reached() or out <= 25))
    out = out + 1
    sp_simple_tower_sniper.start(later)
    while true:
        sleep_until(not held and sp_simple_tower_sniper.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (sp_simple_tower_sniper.reached() or out <= 25))
        out = out + 1
        sp_simple_tower_sniper.start(true)
