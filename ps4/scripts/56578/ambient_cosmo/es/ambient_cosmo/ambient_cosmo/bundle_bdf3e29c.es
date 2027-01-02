# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_bdf3e29c.es
#
# The Cosmodrome, slice set 152: ambient bundle 0xbdf3e29c, 5 groups, 9 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# placed as the area loads (a transport comes on a player or after 20 s), and back at its later
# places once the whole group has been dead 10 s, also with a player near. Open: both numbers. Not
# Bungie's script.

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
    later = false
    amb_fallen_snowyhall01.start(later)
    while true:
        sleep_until(amb_fallen_snowyhall01.back())  # dead 10 s (open value, ours)
        amb_fallen_snowyhall01.start(true)

script sc_smpl_fallen_blast_transition_wave01():
    later = false
    smpl_fallen_blast_transition_wave01.start(later)
    while true:
        sleep_until(smpl_fallen_blast_transition_wave01.back())  # dead 10 s (open value, ours)
        smpl_fallen_blast_transition_wave01.start(true)

script sc_smpl_fallen_blast_transition_wave02():
    later = false
    smpl_fallen_blast_transition_wave02.start(later)
    while true:
        sleep_until(smpl_fallen_blast_transition_wave02.back())  # dead 10 s (open value, ours)
        smpl_fallen_blast_transition_wave02.start(true)

script sc_smpl_hive_crashed_pod01():
    later = false
    smpl_hive_crashed_pod01.start(later)
    while true:
        sleep_until(smpl_hive_crashed_pod01.back())  # dead 10 s (open value, ours)
        smpl_hive_crashed_pod01.start(true)

script sc_smpl_hive_shipping01():
    later = false
    smpl_hive_shipping01.start(later)
    while true:
        sleep_until(smpl_hive_shipping01.back())  # dead 10 s (open value, ours)
        smpl_hive_shipping01.start(true)
