# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_hiveship\ambient_hiveship\bundle_40d0d5a7.es
#
# The Dreadnaught, slice set 152: ambient bundle 0x40d0d5a7, 14 groups, 20 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0x40d0d5a7)
ambient_hiveship_group_1_unwatched sp_enc_ca_hilltop_l_a
ambient_hiveship_group_1_unwatched sp_enc_ca_hilltop_mid_a
ambient_hiveship_group_1_unwatched sp_enc_ca_hilltop_r_a
ambient_hiveship_group_1_unwatched sp_enc_ca_hilltop_roam_a
ambient_hiveship_group_1_unwatched sp_enc_ca_hilltop_snipe_a
ambient_hiveship_group_1_unwatched sp_enc_ca_hilltop_snipe_b
ambient_hiveship_group_1 sp_enc_ca_pat_a
ambient_hiveship_group_1_unwatched sp_enc_ca_pat_b
ambient_hiveship_group_2 sp_enc_hi_b_ent_a
ambient_hiveship_group_4 sp_enc_hi_guard_a
ambient_hiveship_group_2_unwatched sp_enc_hi_hill_a
ambient_hiveship_group_1_unwatched sp_enc_hi_hill_l_a
ambient_hiveship_group_2_unwatched sp_enc_hi_rampart_a
ambient_hiveship_group_1_unwatched sp_enc_hi_stairs_a

@startup()
script sc_ambient():
    sp_enc_ca_hilltop_l_a.arm()
    sp_enc_ca_hilltop_mid_a.arm()
    sp_enc_ca_hilltop_r_a.arm()
    sp_enc_ca_hilltop_roam_a.arm()
    sp_enc_ca_hilltop_snipe_a.arm()
    sp_enc_ca_hilltop_snipe_b.arm()
    sp_enc_ca_pat_a.arm()
    sp_enc_ca_pat_b.arm()
    sp_enc_hi_b_ent_a.arm()
    sp_enc_hi_guard_a.arm()
    sp_enc_hi_hill_a.arm()
    sp_enc_hi_hill_l_a.arm()
    sp_enc_hi_rampart_a.arm()
    sp_enc_hi_stairs_a.arm()
    sc_sp_enc_ca_hilltop_l_a.wake()
    sc_sp_enc_ca_hilltop_mid_a.wake()
    sc_sp_enc_ca_hilltop_r_a.wake()
    sc_sp_enc_ca_hilltop_roam_a.wake()
    sc_sp_enc_ca_hilltop_snipe_a.wake()
    sc_sp_enc_ca_hilltop_snipe_b.wake()
    sc_sp_enc_ca_pat_a.wake()
    sc_sp_enc_ca_pat_b.wake()
    sc_sp_enc_hi_b_ent_a.wake()
    sc_sp_enc_hi_guard_a.wake()
    sc_sp_enc_hi_hill_a.wake()
    sc_sp_enc_hi_hill_l_a.wake()
    sc_sp_enc_hi_rampart_a.wake()
    sc_sp_enc_hi_stairs_a.wake()

script sc_sp_enc_ca_hilltop_l_a():
    sleep_until_timeout(sp_enc_ca_hilltop_l_a.reached(), 20)  # open value, ours
    sp_enc_ca_hilltop_l_a.start()
    while true:
        sleep_until(sp_enc_ca_hilltop_l_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_ca_hilltop_l_a.start()

script sc_sp_enc_ca_hilltop_mid_a():
    sleep_until_timeout(sp_enc_ca_hilltop_mid_a.reached(), 20)  # open value, ours
    sp_enc_ca_hilltop_mid_a.start()
    while true:
        sleep_until(sp_enc_ca_hilltop_mid_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_ca_hilltop_mid_a.start()

script sc_sp_enc_ca_hilltop_r_a():
    sleep_until_timeout(sp_enc_ca_hilltop_r_a.reached(), 20)  # open value, ours
    sp_enc_ca_hilltop_r_a.start()
    while true:
        sleep_until(sp_enc_ca_hilltop_r_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_ca_hilltop_r_a.start()

script sc_sp_enc_ca_hilltop_roam_a():
    sleep_until_timeout(sp_enc_ca_hilltop_roam_a.reached(), 20)  # open value, ours
    sp_enc_ca_hilltop_roam_a.start()
    while true:
        sleep_until(sp_enc_ca_hilltop_roam_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_ca_hilltop_roam_a.start()

script sc_sp_enc_ca_hilltop_snipe_a():
    sleep_until_timeout(sp_enc_ca_hilltop_snipe_a.reached(), 20)  # open value, ours
    sp_enc_ca_hilltop_snipe_a.start()
    while true:
        sleep_until(sp_enc_ca_hilltop_snipe_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_ca_hilltop_snipe_a.start()

script sc_sp_enc_ca_hilltop_snipe_b():
    sleep_until_timeout(sp_enc_ca_hilltop_snipe_b.reached(), 20)  # open value, ours
    sp_enc_ca_hilltop_snipe_b.start()
    while true:
        sleep_until(sp_enc_ca_hilltop_snipe_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_ca_hilltop_snipe_b.start()

script sc_sp_enc_ca_pat_a():
    sleep_until_timeout(sp_enc_ca_pat_a.reached(), 20)  # open value, ours
    sp_enc_ca_pat_a.start()
    while true:
        sleep_until(sp_enc_ca_pat_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_ca_pat_a.start()

script sc_sp_enc_ca_pat_b():
    sleep_until_timeout(sp_enc_ca_pat_b.reached(), 20)  # open value, ours
    sp_enc_ca_pat_b.start()
    while true:
        sleep_until(sp_enc_ca_pat_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_ca_pat_b.start()

script sc_sp_enc_hi_b_ent_a():
    sleep_until_timeout(sp_enc_hi_b_ent_a.reached(), 20)  # open value, ours
    sp_enc_hi_b_ent_a.start()
    while true:
        sleep_until(sp_enc_hi_b_ent_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_b_ent_a.start()

script sc_sp_enc_hi_guard_a():
    sleep_until_timeout(sp_enc_hi_guard_a.reached(), 20)  # open value, ours
    sp_enc_hi_guard_a.start()
    while true:
        sleep_until(sp_enc_hi_guard_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_guard_a.start()

script sc_sp_enc_hi_hill_a():
    sleep_until_timeout(sp_enc_hi_hill_a.reached(), 20)  # open value, ours
    sp_enc_hi_hill_a.start()
    while true:
        sleep_until(sp_enc_hi_hill_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_hill_a.start()

script sc_sp_enc_hi_hill_l_a():
    sleep_until_timeout(sp_enc_hi_hill_l_a.reached(), 20)  # open value, ours
    sp_enc_hi_hill_l_a.start()
    while true:
        sleep_until(sp_enc_hi_hill_l_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_hill_l_a.start()

script sc_sp_enc_hi_rampart_a():
    sleep_until_timeout(sp_enc_hi_rampart_a.reached(), 20)  # open value, ours
    sp_enc_hi_rampart_a.start()
    while true:
        sleep_until(sp_enc_hi_rampart_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_rampart_a.start()

script sc_sp_enc_hi_stairs_a():
    sleep_until_timeout(sp_enc_hi_stairs_a.reached(), 20)  # open value, ours
    sp_enc_hi_stairs_a.start()
    while true:
        sleep_until(sp_enc_hi_stairs_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_stairs_a.start()
