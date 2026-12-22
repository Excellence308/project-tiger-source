# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_d7f68da0.es
#
# The Cosmodrome, slice set 56: ambient bundle 0xd7f68da0, 13 groups, 14 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0xd7f68da0)
ambient_cosmo_group_1 amb_ambush_cablehive01
ambient_cosmo_group_1 amb_ambush_comms01
ambient_cosmo_group_1 amb_dropship_crashedship_1
ambient_cosmo_group_1 amb_dropship_hangar_1
ambient_cosmo_group_1 amb_dropship_shack_1
ambient_cosmo_group_1 amb_ptrl_smpl_road01
ambient_cosmo_group_1 amb_ptrl_smpl_south01
ambient_cosmo_group_1 amb_smpl_cliffshack01
ambient_cosmo_group_1 amb_smpl_comms01
ambient_cosmo_group_1 amb_smpl_crashedship01
ambient_cosmo_group_1 amb_smpl_overpass01
ambient_cosmo_group_1 amb_smpl_shack01
ambient_cosmo_group_2 amb_smpl_transit01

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

script sc_amb_ambush_cablehive01():
    sleep_until_timeout(amb_ambush_cablehive01.reached(), 20)  # open value, ours
    amb_ambush_cablehive01.start()
    while true:
        sleep_until(amb_ambush_cablehive01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_ambush_cablehive01.start()

script sc_amb_ambush_comms01():
    sleep_until_timeout(amb_ambush_comms01.reached(), 20)  # open value, ours
    amb_ambush_comms01.start()
    while true:
        sleep_until(amb_ambush_comms01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_ambush_comms01.start()

script sc_amb_dropship_crashedship_1():
    sleep_until_timeout(amb_dropship_crashedship_1.reached(), 20)  # open value, ours
    amb_dropship_crashedship_1.start()
    while true:
        sleep_until(amb_dropship_crashedship_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_dropship_crashedship_1.start()

script sc_amb_dropship_hangar_1():
    sleep_until_timeout(amb_dropship_hangar_1.reached(), 20)  # open value, ours
    amb_dropship_hangar_1.start()
    while true:
        sleep_until(amb_dropship_hangar_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_dropship_hangar_1.start()

script sc_amb_dropship_shack_1():
    sleep_until_timeout(amb_dropship_shack_1.reached(), 20)  # open value, ours
    amb_dropship_shack_1.start()
    while true:
        sleep_until(amb_dropship_shack_1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_dropship_shack_1.start()

script sc_amb_ptrl_smpl_road01():
    sleep_until_timeout(amb_ptrl_smpl_road01.reached(), 20)  # open value, ours
    amb_ptrl_smpl_road01.start()
    while true:
        sleep_until(amb_ptrl_smpl_road01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_ptrl_smpl_road01.start()

script sc_amb_ptrl_smpl_south01():
    sleep_until_timeout(amb_ptrl_smpl_south01.reached(), 20)  # open value, ours
    amb_ptrl_smpl_south01.start()
    while true:
        sleep_until(amb_ptrl_smpl_south01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_ptrl_smpl_south01.start()

script sc_amb_smpl_cliffshack01():
    sleep_until_timeout(amb_smpl_cliffshack01.reached(), 20)  # open value, ours
    amb_smpl_cliffshack01.start()
    while true:
        sleep_until(amb_smpl_cliffshack01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_cliffshack01.start()

script sc_amb_smpl_comms01():
    sleep_until_timeout(amb_smpl_comms01.reached(), 20)  # open value, ours
    amb_smpl_comms01.start()
    while true:
        sleep_until(amb_smpl_comms01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_comms01.start()

script sc_amb_smpl_crashedship01():
    sleep_until_timeout(amb_smpl_crashedship01.reached(), 20)  # open value, ours
    amb_smpl_crashedship01.start()
    while true:
        sleep_until(amb_smpl_crashedship01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_crashedship01.start()

script sc_amb_smpl_overpass01():
    sleep_until_timeout(amb_smpl_overpass01.reached(), 20)  # open value, ours
    amb_smpl_overpass01.start()
    while true:
        sleep_until(amb_smpl_overpass01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_overpass01.start()

script sc_amb_smpl_shack01():
    sleep_until_timeout(amb_smpl_shack01.reached(), 20)  # open value, ours
    amb_smpl_shack01.start()
    while true:
        sleep_until(amb_smpl_shack01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_shack01.start()

script sc_amb_smpl_transit01():
    sleep_until_timeout(amb_smpl_transit01.reached(), 20)  # open value, ours
    amb_smpl_transit01.start()
    while true:
        sleep_until(amb_smpl_transit01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_transit01.start()
