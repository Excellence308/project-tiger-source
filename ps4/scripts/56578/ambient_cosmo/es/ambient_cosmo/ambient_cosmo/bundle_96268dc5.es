# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_96268dc5.es
#
# The Cosmodrome, slice set 88: ambient bundle 0x96268dc5, 11 groups, 13 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0x96268dc5)
ambient_cosmo_group_1 amb_smpl_bigcave01
ambient_cosmo_group_1 amb_smpl_caveopening01
ambient_cosmo_group_1 amb_smpl_domecshed01
ambient_cosmo_group_1 amb_smpl_fallen_deltan01
ambient_cosmo_group_1 amb_smpl_hiveshore01
ambient_cosmo_group_2 amb_smpl_mainship01
ambient_cosmo_group_1 amb_smpl_pikes01
ambient_cosmo_group_2 amb_smpl_raspisland01
ambient_cosmo_group_1 amb_smpl_rockplateau01
ambient_cosmo_group_1 amb_smpl_shipnose01
ambient_cosmo_group_1 amb_smpl_southshore

@startup()
script sc_ambient():
    amb_smpl_bigcave01.arm()
    amb_smpl_caveopening01.arm()
    amb_smpl_domecshed01.arm()
    amb_smpl_fallen_deltan01.arm()
    amb_smpl_hiveshore01.arm()
    amb_smpl_mainship01.arm()
    amb_smpl_pikes01.arm()
    amb_smpl_raspisland01.arm()
    amb_smpl_rockplateau01.arm()
    amb_smpl_shipnose01.arm()
    amb_smpl_southshore.arm()
    sc_amb_smpl_bigcave01.wake()
    sc_amb_smpl_caveopening01.wake()
    sc_amb_smpl_domecshed01.wake()
    sc_amb_smpl_fallen_deltan01.wake()
    sc_amb_smpl_hiveshore01.wake()
    sc_amb_smpl_mainship01.wake()
    sc_amb_smpl_pikes01.wake()
    sc_amb_smpl_raspisland01.wake()
    sc_amb_smpl_rockplateau01.wake()
    sc_amb_smpl_shipnose01.wake()
    sc_amb_smpl_southshore.wake()

script sc_amb_smpl_bigcave01():
    sleep_until_timeout(amb_smpl_bigcave01.reached(), 20)  # open value, ours
    amb_smpl_bigcave01.start()
    while true:
        sleep_until(amb_smpl_bigcave01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_bigcave01.start()

script sc_amb_smpl_caveopening01():
    sleep_until_timeout(amb_smpl_caveopening01.reached(), 20)  # open value, ours
    amb_smpl_caveopening01.start()
    while true:
        sleep_until(amb_smpl_caveopening01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_caveopening01.start()

script sc_amb_smpl_domecshed01():
    sleep_until_timeout(amb_smpl_domecshed01.reached(), 20)  # open value, ours
    amb_smpl_domecshed01.start()
    while true:
        sleep_until(amb_smpl_domecshed01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_domecshed01.start()

script sc_amb_smpl_fallen_deltan01():
    sleep_until_timeout(amb_smpl_fallen_deltan01.reached(), 20)  # open value, ours
    amb_smpl_fallen_deltan01.start()
    while true:
        sleep_until(amb_smpl_fallen_deltan01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_fallen_deltan01.start()

script sc_amb_smpl_hiveshore01():
    sleep_until_timeout(amb_smpl_hiveshore01.reached(), 20)  # open value, ours
    amb_smpl_hiveshore01.start()
    while true:
        sleep_until(amb_smpl_hiveshore01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_hiveshore01.start()

script sc_amb_smpl_mainship01():
    sleep_until_timeout(amb_smpl_mainship01.reached(), 20)  # open value, ours
    amb_smpl_mainship01.start()
    while true:
        sleep_until(amb_smpl_mainship01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_mainship01.start()

script sc_amb_smpl_pikes01():
    sleep_until_timeout(amb_smpl_pikes01.reached(), 20)  # open value, ours
    amb_smpl_pikes01.start()
    while true:
        sleep_until(amb_smpl_pikes01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_pikes01.start()

script sc_amb_smpl_raspisland01():
    sleep_until_timeout(amb_smpl_raspisland01.reached(), 20)  # open value, ours
    amb_smpl_raspisland01.start()
    while true:
        sleep_until(amb_smpl_raspisland01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_raspisland01.start()

script sc_amb_smpl_rockplateau01():
    sleep_until_timeout(amb_smpl_rockplateau01.reached(), 20)  # open value, ours
    amb_smpl_rockplateau01.start()
    while true:
        sleep_until(amb_smpl_rockplateau01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_rockplateau01.start()

script sc_amb_smpl_shipnose01():
    sleep_until_timeout(amb_smpl_shipnose01.reached(), 20)  # open value, ours
    amb_smpl_shipnose01.start()
    while true:
        sleep_until(amb_smpl_shipnose01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_shipnose01.start()

script sc_amb_smpl_southshore():
    sleep_until_timeout(amb_smpl_southshore.reached(), 20)  # open value, ours
    amb_smpl_southshore.start()
    while true:
        sleep_until(amb_smpl_southshore.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_southshore.start()
