# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_34e80eed.es
#
# The Cosmodrome, slice set 0: ambient bundle 0x34e80eed, 8 groups, 10 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0x34e80eed)
ambient_cosmo_group_1 amb_ambush_underpad
ambient_cosmo_group_2 amb_smpl_fallen_domec01
ambient_cosmo_group_2 amb_smpl_fallen_helipad01
ambient_cosmo_group_1 amb_smpl_fallen_valley01
ambient_cosmo_group_1 amb_smpl_hive_basement02
ambient_cosmo_group_1 amb_smpl_hive_domec01
ambient_cosmo_group_1 amb_smpl_hive_frontdoor01
ambient_cosmo_group_1 amb_smpl_hive_helipad01

@startup()
script sc_ambient():
    amb_ambush_underpad.arm()
    amb_smpl_fallen_domec01.arm()
    amb_smpl_fallen_helipad01.arm()
    amb_smpl_fallen_valley01.arm()
    amb_smpl_hive_basement02.arm()
    amb_smpl_hive_domec01.arm()
    amb_smpl_hive_frontdoor01.arm()
    amb_smpl_hive_helipad01.arm()
    sc_amb_ambush_underpad.wake()
    sc_amb_smpl_fallen_domec01.wake()
    sc_amb_smpl_fallen_helipad01.wake()
    sc_amb_smpl_fallen_valley01.wake()
    sc_amb_smpl_hive_basement02.wake()
    sc_amb_smpl_hive_domec01.wake()
    sc_amb_smpl_hive_frontdoor01.wake()
    sc_amb_smpl_hive_helipad01.wake()

script sc_amb_ambush_underpad():
    sleep_until_timeout(amb_ambush_underpad.reached(), 20)  # open value, ours
    amb_ambush_underpad.start()
    while true:
        sleep_until(amb_ambush_underpad.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_ambush_underpad.start()

script sc_amb_smpl_fallen_domec01():
    sleep_until_timeout(amb_smpl_fallen_domec01.reached(), 20)  # open value, ours
    amb_smpl_fallen_domec01.start()
    while true:
        sleep_until(amb_smpl_fallen_domec01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_fallen_domec01.start()

script sc_amb_smpl_fallen_helipad01():
    sleep_until_timeout(amb_smpl_fallen_helipad01.reached(), 20)  # open value, ours
    amb_smpl_fallen_helipad01.start()
    while true:
        sleep_until(amb_smpl_fallen_helipad01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_fallen_helipad01.start()

script sc_amb_smpl_fallen_valley01():
    sleep_until_timeout(amb_smpl_fallen_valley01.reached(), 20)  # open value, ours
    amb_smpl_fallen_valley01.start()
    while true:
        sleep_until(amb_smpl_fallen_valley01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_fallen_valley01.start()

script sc_amb_smpl_hive_basement02():
    sleep_until_timeout(amb_smpl_hive_basement02.reached(), 20)  # open value, ours
    amb_smpl_hive_basement02.start()
    while true:
        sleep_until(amb_smpl_hive_basement02.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_hive_basement02.start()

script sc_amb_smpl_hive_domec01():
    sleep_until_timeout(amb_smpl_hive_domec01.reached(), 20)  # open value, ours
    amb_smpl_hive_domec01.start()
    while true:
        sleep_until(amb_smpl_hive_domec01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_hive_domec01.start()

script sc_amb_smpl_hive_frontdoor01():
    sleep_until_timeout(amb_smpl_hive_frontdoor01.reached(), 20)  # open value, ours
    amb_smpl_hive_frontdoor01.start()
    while true:
        sleep_until(amb_smpl_hive_frontdoor01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_hive_frontdoor01.start()

script sc_amb_smpl_hive_helipad01():
    sleep_until_timeout(amb_smpl_hive_helipad01.reached(), 20)  # open value, ours
    amb_smpl_hive_helipad01.start()
    while true:
        sleep_until(amb_smpl_hive_helipad01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_hive_helipad01.start()
