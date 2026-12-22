# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_bdf3e29c.es
#
# The Cosmodrome, slice set 152: ambient bundle 0xbdf3e29c, 5 groups, 9 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0xbdf3e29c)
ambient_cosmo_group_2 amb_fallen_snowyhall01
ambient_cosmo_group_2 smpl_fallen_blast_transition_wave01
ambient_cosmo_group_1 smpl_fallen_blast_transition_wave02
ambient_cosmo_group_2 smpl_hive_crashed_pod01
ambient_cosmo_group_2 smpl_hive_shipping01

@startup()
script sc_ambient():
    amb_fallen_snowyhall01.arm()
    smpl_fallen_blast_transition_wave01.arm()
    smpl_fallen_blast_transition_wave02.arm()
    smpl_hive_crashed_pod01.arm()
    smpl_hive_shipping01.arm()
    sc_amb_fallen_snowyhall01.wake()
    sc_smpl_fallen_blast_transition_wave01.wake()
    sc_smpl_fallen_blast_transition_wave02.wake()
    sc_smpl_hive_crashed_pod01.wake()
    sc_smpl_hive_shipping01.wake()

script sc_amb_fallen_snowyhall01():
    sleep_until_timeout(amb_fallen_snowyhall01.reached(), 20)  # open value, ours
    amb_fallen_snowyhall01.start()
    while true:
        sleep_until(amb_fallen_snowyhall01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_fallen_snowyhall01.start()

script sc_smpl_fallen_blast_transition_wave01():
    sleep_until_timeout(smpl_fallen_blast_transition_wave01.reached(), 20)  # open value, ours
    smpl_fallen_blast_transition_wave01.start()
    while true:
        sleep_until(smpl_fallen_blast_transition_wave01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        smpl_fallen_blast_transition_wave01.start()

script sc_smpl_fallen_blast_transition_wave02():
    sleep_until_timeout(smpl_fallen_blast_transition_wave02.reached(), 20)  # open value, ours
    smpl_fallen_blast_transition_wave02.start()
    while true:
        sleep_until(smpl_fallen_blast_transition_wave02.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        smpl_fallen_blast_transition_wave02.start()

script sc_smpl_hive_crashed_pod01():
    sleep_until_timeout(smpl_hive_crashed_pod01.reached(), 20)  # open value, ours
    smpl_hive_crashed_pod01.start()
    while true:
        sleep_until(smpl_hive_crashed_pod01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        smpl_hive_crashed_pod01.start()

script sc_smpl_hive_shipping01():
    sleep_until_timeout(smpl_hive_shipping01.reached(), 20)  # open value, ours
    smpl_hive_shipping01.start()
    while true:
        sleep_until(smpl_hive_shipping01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        smpl_hive_shipping01.start()
