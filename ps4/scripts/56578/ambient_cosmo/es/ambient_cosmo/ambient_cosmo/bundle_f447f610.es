# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_f447f610.es
#
# The Cosmodrome, slice set 160: ambient bundle 0xf447f610, 8 groups, 15 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0xf447f610)
ambient_cosmo_group_2 amb_smpl_fallen_center01
ambient_cosmo_group_2 amb_smpl_fallen_command01
ambient_cosmo_group_2 amb_smpl_fallen_command02
ambient_cosmo_group_2 amb_smpl_fallen_front02
ambient_cosmo_group_2 amb_smpl_hive_center01
ambient_cosmo_group_2 amb_smpl_hive_front01
ambient_cosmo_group_1 amb_smpl_hive_platform01
ambient_cosmo_group_2 amb_smpl_hive_turntable01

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

script sc_amb_smpl_fallen_center01():
    sleep_until_timeout(amb_smpl_fallen_center01.reached(), 20)  # open value, ours
    amb_smpl_fallen_center01.start()
    while true:
        sleep_until(amb_smpl_fallen_center01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_fallen_center01.start()

script sc_amb_smpl_fallen_command01():
    sleep_until_timeout(amb_smpl_fallen_command01.reached(), 20)  # open value, ours
    amb_smpl_fallen_command01.start()
    while true:
        sleep_until(amb_smpl_fallen_command01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_fallen_command01.start()

script sc_amb_smpl_fallen_command02():
    sleep_until_timeout(amb_smpl_fallen_command02.reached(), 20)  # open value, ours
    amb_smpl_fallen_command02.start()
    while true:
        sleep_until(amb_smpl_fallen_command02.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_fallen_command02.start()

script sc_amb_smpl_fallen_front02():
    sleep_until_timeout(amb_smpl_fallen_front02.reached(), 20)  # open value, ours
    amb_smpl_fallen_front02.start()
    while true:
        sleep_until(amb_smpl_fallen_front02.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_fallen_front02.start()

script sc_amb_smpl_hive_center01():
    sleep_until_timeout(amb_smpl_hive_center01.reached(), 20)  # open value, ours
    amb_smpl_hive_center01.start()
    while true:
        sleep_until(amb_smpl_hive_center01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_hive_center01.start()

script sc_amb_smpl_hive_front01():
    sleep_until_timeout(amb_smpl_hive_front01.reached(), 20)  # open value, ours
    amb_smpl_hive_front01.start()
    while true:
        sleep_until(amb_smpl_hive_front01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_hive_front01.start()

script sc_amb_smpl_hive_platform01():
    sleep_until_timeout(amb_smpl_hive_platform01.reached(), 20)  # open value, ours
    amb_smpl_hive_platform01.start()
    while true:
        sleep_until(amb_smpl_hive_platform01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_hive_platform01.start()

script sc_amb_smpl_hive_turntable01():
    sleep_until_timeout(amb_smpl_hive_turntable01.reached(), 20)  # open value, ours
    amb_smpl_hive_turntable01.start()
    while true:
        sleep_until(amb_smpl_hive_turntable01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_hive_turntable01.start()
