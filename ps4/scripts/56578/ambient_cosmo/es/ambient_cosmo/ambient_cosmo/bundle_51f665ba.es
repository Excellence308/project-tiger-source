# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_51f665ba.es
#
# The Cosmodrome, slice set 16: ambient bundle 0x51f665ba, 7 groups, 8 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0x51f665ba)
ambient_cosmo_group_1 amb_smpl_ch4
ambient_cosmo_group_1 amb_smpl_pit01
ambient_cosmo_group_1 amb_smpl_pit02
ambient_cosmo_group_1 amb_smpl_refinery01
ambient_cosmo_group_1 amb_smpl_rocketyard01
ambient_cosmo_group_1 amb_smpl_rocketyard02
ambient_cosmo_group_2 amb_smpl_ship01

@startup()
script sc_ambient():
    amb_smpl_ch4.arm()
    amb_smpl_pit01.arm()
    amb_smpl_pit02.arm()
    amb_smpl_refinery01.arm()
    amb_smpl_rocketyard01.arm()
    amb_smpl_rocketyard02.arm()
    amb_smpl_ship01.arm()
    sc_amb_smpl_ch4.wake()
    sc_amb_smpl_pit01.wake()
    sc_amb_smpl_pit02.wake()
    sc_amb_smpl_refinery01.wake()
    sc_amb_smpl_rocketyard01.wake()
    sc_amb_smpl_rocketyard02.wake()
    sc_amb_smpl_ship01.wake()

script sc_amb_smpl_ch4():
    sleep_until_timeout(amb_smpl_ch4.reached(), 20)  # open value, ours
    amb_smpl_ch4.start()
    while true:
        sleep_until(amb_smpl_ch4.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_ch4.start()

script sc_amb_smpl_pit01():
    sleep_until_timeout(amb_smpl_pit01.reached(), 20)  # open value, ours
    amb_smpl_pit01.start()
    while true:
        sleep_until(amb_smpl_pit01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_pit01.start()

script sc_amb_smpl_pit02():
    sleep_until_timeout(amb_smpl_pit02.reached(), 20)  # open value, ours
    amb_smpl_pit02.start()
    while true:
        sleep_until(amb_smpl_pit02.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_pit02.start()

script sc_amb_smpl_refinery01():
    sleep_until_timeout(amb_smpl_refinery01.reached(), 20)  # open value, ours
    amb_smpl_refinery01.start()
    while true:
        sleep_until(amb_smpl_refinery01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_refinery01.start()

script sc_amb_smpl_rocketyard01():
    sleep_until_timeout(amb_smpl_rocketyard01.reached(), 20)  # open value, ours
    amb_smpl_rocketyard01.start()
    while true:
        sleep_until(amb_smpl_rocketyard01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_rocketyard01.start()

script sc_amb_smpl_rocketyard02():
    sleep_until_timeout(amb_smpl_rocketyard02.reached(), 20)  # open value, ours
    amb_smpl_rocketyard02.start()
    while true:
        sleep_until(amb_smpl_rocketyard02.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_rocketyard02.start()

script sc_amb_smpl_ship01():
    sleep_until_timeout(amb_smpl_ship01.reached(), 20)  # open value, ours
    amb_smpl_ship01.start()
    while true:
        sleep_until(amb_smpl_ship01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_ship01.start()
