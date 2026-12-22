# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo_plaguelands\ambient_cosmo_plaguelands\bundle_bf91257c.es
#
# The Plaguelands, slice set 8: ambient bundle 0xbf91257c, 5 groups, 9 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0xbf91257c)
ambient_cosmo_plaguelands_group_3 sp_fa_dropship
ambient_cosmo_plaguelands_group_2 sp_fa_lookout_a
ambient_cosmo_plaguelands_group_1 sp_fa_lookout_b
ambient_cosmo_plaguelands_group_1 sp_fa_shack_a
ambient_cosmo_plaguelands_group_2 sp_fa_tube_a

@startup()
script sc_ambient():
    sp_fa_dropship.arm()
    sp_fa_lookout_a.arm()
    sp_fa_lookout_b.arm()
    sp_fa_shack_a.arm()
    sp_fa_tube_a.arm()
    sc_sp_fa_dropship.wake()
    sc_sp_fa_lookout_a.wake()
    sc_sp_fa_lookout_b.wake()
    sc_sp_fa_shack_a.wake()
    sc_sp_fa_tube_a.wake()

script sc_sp_fa_dropship():
    sleep_until_timeout(sp_fa_dropship.reached(), 20)  # open value, ours
    sp_fa_dropship.start()
    while true:
        sleep_until(sp_fa_dropship.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_dropship.start()

script sc_sp_fa_lookout_a():
    sleep_until_timeout(sp_fa_lookout_a.reached(), 20)  # open value, ours
    sp_fa_lookout_a.start()
    while true:
        sleep_until(sp_fa_lookout_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_lookout_a.start()

script sc_sp_fa_lookout_b():
    sleep_until_timeout(sp_fa_lookout_b.reached(), 20)  # open value, ours
    sp_fa_lookout_b.start()
    while true:
        sleep_until(sp_fa_lookout_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_lookout_b.start()

script sc_sp_fa_shack_a():
    sleep_until_timeout(sp_fa_shack_a.reached(), 20)  # open value, ours
    sp_fa_shack_a.start()
    while true:
        sleep_until(sp_fa_shack_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_shack_a.start()

script sc_sp_fa_tube_a():
    sleep_until_timeout(sp_fa_tube_a.reached(), 20)  # open value, ours
    sp_fa_tube_a.start()
    while true:
        sleep_until(sp_fa_tube_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_tube_a.start()
