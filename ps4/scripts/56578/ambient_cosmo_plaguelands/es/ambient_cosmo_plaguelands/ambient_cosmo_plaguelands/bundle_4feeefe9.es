# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo_plaguelands\ambient_cosmo_plaguelands\bundle_4feeefe9.es
#
# The Plaguelands, slice set 48: ambient bundle 0x4feeefe9, 15 groups, 20 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0x4feeefe9)
ambient_cosmo_plaguelands_group_1 sp_fa_arenaext_a
ambient_cosmo_plaguelands_group_2 sp_fa_arenalobby_a
ambient_cosmo_plaguelands_group_1 sp_fa_base_high_a
ambient_cosmo_plaguelands_group_1 sp_fa_base_low_a
ambient_cosmo_plaguelands_group_1 sp_fa_base_low_b
ambient_cosmo_plaguelands_group_1 sp_fa_base_mid_a
ambient_cosmo_plaguelands_group_1 sp_fa_base_mid_b
ambient_cosmo_plaguelands_group_1 sp_fa_cavewatch_a
ambient_cosmo_plaguelands_group_1 sp_fa_drop_arena_a
ambient_cosmo_plaguelands_group_2 sp_fa_drop_smelter_e_a
ambient_cosmo_plaguelands_group_2 sp_fa_drop_smelter_n_a
ambient_cosmo_plaguelands_group_2 sp_fa_drop_smelter_w_a
ambient_cosmo_plaguelands_group_1 sp_fa_hill_a
ambient_cosmo_plaguelands_group_2 sp_fa_plane_a
ambient_cosmo_plaguelands_group_1 sp_fa_plane_n_a

@startup()
script sc_ambient():
    sp_fa_arenaext_a.arm()
    sp_fa_arenalobby_a.arm()
    sp_fa_base_high_a.arm()
    sp_fa_base_low_a.arm()
    sp_fa_base_low_b.arm()
    sp_fa_base_mid_a.arm()
    sp_fa_base_mid_b.arm()
    sp_fa_cavewatch_a.arm()
    sp_fa_drop_arena_a.arm()
    sp_fa_drop_smelter_e_a.arm()
    sp_fa_drop_smelter_n_a.arm()
    sp_fa_drop_smelter_w_a.arm()
    sp_fa_hill_a.arm()
    sp_fa_plane_a.arm()
    sp_fa_plane_n_a.arm()
    sc_sp_fa_arenaext_a.wake()
    sc_sp_fa_arenalobby_a.wake()
    sc_sp_fa_base_high_a.wake()
    sc_sp_fa_base_low_a.wake()
    sc_sp_fa_base_low_b.wake()
    sc_sp_fa_base_mid_a.wake()
    sc_sp_fa_base_mid_b.wake()
    sc_sp_fa_cavewatch_a.wake()
    sc_sp_fa_drop_arena_a.wake()
    sc_sp_fa_drop_smelter_e_a.wake()
    sc_sp_fa_drop_smelter_n_a.wake()
    sc_sp_fa_drop_smelter_w_a.wake()
    sc_sp_fa_hill_a.wake()
    sc_sp_fa_plane_a.wake()
    sc_sp_fa_plane_n_a.wake()

script sc_sp_fa_arenaext_a():
    sleep_until_timeout(sp_fa_arenaext_a.reached(), 20)  # open value, ours
    sp_fa_arenaext_a.start()
    while true:
        sleep_until(sp_fa_arenaext_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_arenaext_a.start()

script sc_sp_fa_arenalobby_a():
    sleep_until_timeout(sp_fa_arenalobby_a.reached(), 20)  # open value, ours
    sp_fa_arenalobby_a.start()
    while true:
        sleep_until(sp_fa_arenalobby_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_arenalobby_a.start()

script sc_sp_fa_base_high_a():
    sleep_until_timeout(sp_fa_base_high_a.reached(), 20)  # open value, ours
    sp_fa_base_high_a.start()
    while true:
        sleep_until(sp_fa_base_high_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_base_high_a.start()

script sc_sp_fa_base_low_a():
    sleep_until_timeout(sp_fa_base_low_a.reached(), 20)  # open value, ours
    sp_fa_base_low_a.start()
    while true:
        sleep_until(sp_fa_base_low_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_base_low_a.start()

script sc_sp_fa_base_low_b():
    sleep_until_timeout(sp_fa_base_low_b.reached(), 20)  # open value, ours
    sp_fa_base_low_b.start()
    while true:
        sleep_until(sp_fa_base_low_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_base_low_b.start()

script sc_sp_fa_base_mid_a():
    sleep_until_timeout(sp_fa_base_mid_a.reached(), 20)  # open value, ours
    sp_fa_base_mid_a.start()
    while true:
        sleep_until(sp_fa_base_mid_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_base_mid_a.start()

script sc_sp_fa_base_mid_b():
    sleep_until_timeout(sp_fa_base_mid_b.reached(), 20)  # open value, ours
    sp_fa_base_mid_b.start()
    while true:
        sleep_until(sp_fa_base_mid_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_base_mid_b.start()

script sc_sp_fa_cavewatch_a():
    sleep_until_timeout(sp_fa_cavewatch_a.reached(), 20)  # open value, ours
    sp_fa_cavewatch_a.start()
    while true:
        sleep_until(sp_fa_cavewatch_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_cavewatch_a.start()

script sc_sp_fa_drop_arena_a():
    sleep_until_timeout(sp_fa_drop_arena_a.reached(), 20)  # open value, ours
    sp_fa_drop_arena_a.start()
    while true:
        sleep_until(sp_fa_drop_arena_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_drop_arena_a.start()

script sc_sp_fa_drop_smelter_e_a():
    sleep_until_timeout(sp_fa_drop_smelter_e_a.reached(), 20)  # open value, ours
    sp_fa_drop_smelter_e_a.start()
    while true:
        sleep_until(sp_fa_drop_smelter_e_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_drop_smelter_e_a.start()

script sc_sp_fa_drop_smelter_n_a():
    sleep_until_timeout(sp_fa_drop_smelter_n_a.reached(), 20)  # open value, ours
    sp_fa_drop_smelter_n_a.start()
    while true:
        sleep_until(sp_fa_drop_smelter_n_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_drop_smelter_n_a.start()

script sc_sp_fa_drop_smelter_w_a():
    sleep_until_timeout(sp_fa_drop_smelter_w_a.reached(), 20)  # open value, ours
    sp_fa_drop_smelter_w_a.start()
    while true:
        sleep_until(sp_fa_drop_smelter_w_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_drop_smelter_w_a.start()

script sc_sp_fa_hill_a():
    sleep_until_timeout(sp_fa_hill_a.reached(), 20)  # open value, ours
    sp_fa_hill_a.start()
    while true:
        sleep_until(sp_fa_hill_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_hill_a.start()

script sc_sp_fa_plane_a():
    sleep_until_timeout(sp_fa_plane_a.reached(), 20)  # open value, ours
    sp_fa_plane_a.start()
    while true:
        sleep_until(sp_fa_plane_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_plane_a.start()

script sc_sp_fa_plane_n_a():
    sleep_until_timeout(sp_fa_plane_n_a.reached(), 20)  # open value, ours
    sp_fa_plane_n_a.start()
    while true:
        sleep_until(sp_fa_plane_n_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_fa_plane_n_a.start()
