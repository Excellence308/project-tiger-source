# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_moon\ambient_moon\bundle_c4e501ec.es
#
# The Moon, slice set 48: ambient bundle 0xc4e501ec, 19 groups, 20 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0xc4e501ec)
ambient_moon_group_1 sp_dropship_tower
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

script sc_sp_dropship_tower():
    sleep_until_timeout(sp_dropship_tower.reached(), 20)  # open value, ours
    sp_dropship_tower.start()
    while true:
        sleep_until(sp_dropship_tower.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_dropship_tower.start()

script sc_sp_simple_commtower_main():
    sleep_until_timeout(sp_simple_commtower_main.reached(), 20)  # open value, ours
    sp_simple_commtower_main.start()
    while true:
        sleep_until(sp_simple_commtower_main.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_commtower_main.start()

script sc_sp_simple_crossroads_big():
    sleep_until_timeout(sp_simple_crossroads_big.reached(), 20)  # open value, ours
    sp_simple_crossroads_big.start()
    while true:
        sleep_until(sp_simple_crossroads_big.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_crossroads_big.start()

script sc_sp_simple_crossroads_small():
    sleep_until_timeout(sp_simple_crossroads_small.reached(), 20)  # open value, ours
    sp_simple_crossroads_small.start()
    while true:
        sleep_until(sp_simple_crossroads_small.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_crossroads_small.start()

script sc_sp_simple_defense_large():
    sleep_until_timeout(sp_simple_defense_large.reached(), 20)  # open value, ours
    sp_simple_defense_large.start()
    while true:
        sleep_until(sp_simple_defense_large.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_defense_large.start()

script sc_sp_simple_defense_small():
    sleep_until_timeout(sp_simple_defense_small.reached(), 20)  # open value, ours
    sp_simple_defense_small.start()
    while true:
        sleep_until(sp_simple_defense_small.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_defense_small.start()

script sc_sp_simple_dome():
    sleep_until_timeout(sp_simple_dome.reached(), 20)  # open value, ours
    sp_simple_dome.start()
    while true:
        sleep_until(sp_simple_dome.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_dome.start()

script sc_sp_simple_edge():
    sleep_until_timeout(sp_simple_edge.reached(), 20)  # open value, ours
    sp_simple_edge.start()
    while true:
        sleep_until(sp_simple_edge.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_edge.start()

script sc_sp_simple_hab_1f():
    sleep_until_timeout(sp_simple_hab_1f.reached(), 20)  # open value, ours
    sp_simple_hab_1f.start()
    while true:
        sleep_until(sp_simple_hab_1f.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_hab_1f.start()

script sc_sp_simple_hab_2f():
    sleep_until_timeout(sp_simple_hab_2f.reached(), 20)  # open value, ours
    sp_simple_hab_2f.start()
    while true:
        sleep_until(sp_simple_hab_2f.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_hab_2f.start()

script sc_sp_simple_hab_outer():
    sleep_until_timeout(sp_simple_hab_outer.reached(), 20)  # open value, ours
    sp_simple_hab_outer.start()
    while true:
        sleep_until(sp_simple_hab_outer.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_hab_outer.start()

script sc_sp_simple_hab_support():
    sleep_until_timeout(sp_simple_hab_support.reached(), 20)  # open value, ours
    sp_simple_hab_support.start()
    while true:
        sleep_until(sp_simple_hab_support.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_hab_support.start()

script sc_sp_simple_loot_hab():
    sleep_until_timeout(sp_simple_loot_hab.reached(), 20)  # open value, ours
    sp_simple_loot_hab.start()
    while true:
        sleep_until(sp_simple_loot_hab.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_loot_hab.start()

script sc_sp_simple_loot_tower():
    sleep_until_timeout(sp_simple_loot_tower.reached(), 20)  # open value, ours
    sp_simple_loot_tower.start()
    while true:
        sleep_until(sp_simple_loot_tower.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_loot_tower.start()

script sc_sp_simple_lz_lurkers():
    sleep_until_timeout(sp_simple_lz_lurkers.reached(), 20)  # open value, ours
    sp_simple_lz_lurkers.start()
    while true:
        sleep_until(sp_simple_lz_lurkers.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_lz_lurkers.start()

script sc_sp_simple_tower_hill():
    sleep_until_timeout(sp_simple_tower_hill.reached(), 20)  # open value, ours
    sp_simple_tower_hill.start()
    while true:
        sleep_until(sp_simple_tower_hill.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_tower_hill.start()

script sc_sp_simple_tower_large():
    sleep_until_timeout(sp_simple_tower_large.reached(), 20)  # open value, ours
    sp_simple_tower_large.start()
    while true:
        sleep_until(sp_simple_tower_large.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_tower_large.start()

script sc_sp_simple_tower_small():
    sleep_until_timeout(sp_simple_tower_small.reached(), 20)  # open value, ours
    sp_simple_tower_small.start()
    while true:
        sleep_until(sp_simple_tower_small.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_tower_small.start()

script sc_sp_simple_tower_sniper():
    sleep_until_timeout(sp_simple_tower_sniper.reached(), 20)  # open value, ours
    sp_simple_tower_sniper.start()
    while true:
        sleep_until(sp_simple_tower_sniper.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_tower_sniper.start()
