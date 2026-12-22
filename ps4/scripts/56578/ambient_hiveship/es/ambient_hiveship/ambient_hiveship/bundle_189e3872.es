# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_hiveship\ambient_hiveship\bundle_189e3872.es
#
# The Dreadnaught, slice set 72: ambient bundle 0x189e3872, 18 groups, 22 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0x189e3872)
ambient_hiveship_group_3 sp_amb_chamber_a
ambient_hiveship_group_1 sp_amb_drop_e_w_a
ambient_hiveship_group_1 sp_amb_drop_e_w_b
ambient_hiveship_group_1 sp_amb_drop_n_s_a
ambient_hiveship_group_1 sp_amb_drop_n_s_b
ambient_hiveship_group_1 sp_amb_drop_s_n_a
ambient_hiveship_group_1 sp_amb_drop_s_n_b
ambient_hiveship_group_1 sp_amb_drop_w_e_a
ambient_hiveship_group_1 sp_amb_drop_w_e_b
ambient_hiveship_group_2 sp_amb_grub_a
ambient_hiveship_group_2 sp_amb_moth_a
ambient_hiveship_group_1 sp_amb_tb_bridge_a
ambient_hiveship_group_1 sp_amb_tb_ent_a
ambient_hiveship_group_1 sp_amb_tb_ent_b
ambient_hiveship_group_1 sp_amb_tb_plat_a
ambient_hiveship_group_1 sp_amb_tw_bridge_a
ambient_hiveship_group_1 sp_amb_tw_ent_a
ambient_hiveship_group_1 sp_amb_tw_ent_b

@startup()
script sc_ambient():
    sp_amb_chamber_a.arm()
    sp_amb_drop_e_w_a.arm()
    sp_amb_drop_e_w_b.arm()
    sp_amb_drop_n_s_a.arm()
    sp_amb_drop_n_s_b.arm()
    sp_amb_drop_s_n_a.arm()
    sp_amb_drop_s_n_b.arm()
    sp_amb_drop_w_e_a.arm()
    sp_amb_drop_w_e_b.arm()
    sp_amb_grub_a.arm()
    sp_amb_moth_a.arm()
    sp_amb_tb_bridge_a.arm()
    sp_amb_tb_ent_a.arm()
    sp_amb_tb_ent_b.arm()
    sp_amb_tb_plat_a.arm()
    sp_amb_tw_bridge_a.arm()
    sp_amb_tw_ent_a.arm()
    sp_amb_tw_ent_b.arm()
    sc_sp_amb_chamber_a.wake()
    sc_sp_amb_drop_e_w_a.wake()
    sc_sp_amb_drop_e_w_b.wake()
    sc_sp_amb_drop_n_s_a.wake()
    sc_sp_amb_drop_n_s_b.wake()
    sc_sp_amb_drop_s_n_a.wake()
    sc_sp_amb_drop_s_n_b.wake()
    sc_sp_amb_drop_w_e_a.wake()
    sc_sp_amb_drop_w_e_b.wake()
    sc_sp_amb_grub_a.wake()
    sc_sp_amb_moth_a.wake()
    sc_sp_amb_tb_bridge_a.wake()
    sc_sp_amb_tb_ent_a.wake()
    sc_sp_amb_tb_ent_b.wake()
    sc_sp_amb_tb_plat_a.wake()
    sc_sp_amb_tw_bridge_a.wake()
    sc_sp_amb_tw_ent_a.wake()
    sc_sp_amb_tw_ent_b.wake()

script sc_sp_amb_chamber_a():
    sleep_until_timeout(sp_amb_chamber_a.reached(), 20)  # open value, ours
    sp_amb_chamber_a.start()
    while true:
        sleep_until(sp_amb_chamber_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_amb_chamber_a.start()

script sc_sp_amb_drop_e_w_a():
    sleep_until_timeout(sp_amb_drop_e_w_a.reached(), 20)  # open value, ours
    sp_amb_drop_e_w_a.start()
    while true:
        sleep_until(sp_amb_drop_e_w_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_amb_drop_e_w_a.start()

script sc_sp_amb_drop_e_w_b():
    sleep_until_timeout(sp_amb_drop_e_w_b.reached(), 20)  # open value, ours
    sp_amb_drop_e_w_b.start()
    while true:
        sleep_until(sp_amb_drop_e_w_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_amb_drop_e_w_b.start()

script sc_sp_amb_drop_n_s_a():
    sleep_until_timeout(sp_amb_drop_n_s_a.reached(), 20)  # open value, ours
    sp_amb_drop_n_s_a.start()
    while true:
        sleep_until(sp_amb_drop_n_s_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_amb_drop_n_s_a.start()

script sc_sp_amb_drop_n_s_b():
    sleep_until_timeout(sp_amb_drop_n_s_b.reached(), 20)  # open value, ours
    sp_amb_drop_n_s_b.start()
    while true:
        sleep_until(sp_amb_drop_n_s_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_amb_drop_n_s_b.start()

script sc_sp_amb_drop_s_n_a():
    sleep_until_timeout(sp_amb_drop_s_n_a.reached(), 20)  # open value, ours
    sp_amb_drop_s_n_a.start()
    while true:
        sleep_until(sp_amb_drop_s_n_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_amb_drop_s_n_a.start()

script sc_sp_amb_drop_s_n_b():
    sleep_until_timeout(sp_amb_drop_s_n_b.reached(), 20)  # open value, ours
    sp_amb_drop_s_n_b.start()
    while true:
        sleep_until(sp_amb_drop_s_n_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_amb_drop_s_n_b.start()

script sc_sp_amb_drop_w_e_a():
    sleep_until_timeout(sp_amb_drop_w_e_a.reached(), 20)  # open value, ours
    sp_amb_drop_w_e_a.start()
    while true:
        sleep_until(sp_amb_drop_w_e_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_amb_drop_w_e_a.start()

script sc_sp_amb_drop_w_e_b():
    sleep_until_timeout(sp_amb_drop_w_e_b.reached(), 20)  # open value, ours
    sp_amb_drop_w_e_b.start()
    while true:
        sleep_until(sp_amb_drop_w_e_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_amb_drop_w_e_b.start()

script sc_sp_amb_grub_a():
    sleep_until_timeout(sp_amb_grub_a.reached(), 20)  # open value, ours
    sp_amb_grub_a.start()
    while true:
        sleep_until(sp_amb_grub_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_amb_grub_a.start()

script sc_sp_amb_moth_a():
    sleep_until_timeout(sp_amb_moth_a.reached(), 20)  # open value, ours
    sp_amb_moth_a.start()
    while true:
        sleep_until(sp_amb_moth_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_amb_moth_a.start()

script sc_sp_amb_tb_bridge_a():
    sleep_until_timeout(sp_amb_tb_bridge_a.reached(), 20)  # open value, ours
    sp_amb_tb_bridge_a.start()
    while true:
        sleep_until(sp_amb_tb_bridge_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_amb_tb_bridge_a.start()

script sc_sp_amb_tb_ent_a():
    sleep_until_timeout(sp_amb_tb_ent_a.reached(), 20)  # open value, ours
    sp_amb_tb_ent_a.start()
    while true:
        sleep_until(sp_amb_tb_ent_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_amb_tb_ent_a.start()

script sc_sp_amb_tb_ent_b():
    sleep_until_timeout(sp_amb_tb_ent_b.reached(), 20)  # open value, ours
    sp_amb_tb_ent_b.start()
    while true:
        sleep_until(sp_amb_tb_ent_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_amb_tb_ent_b.start()

script sc_sp_amb_tb_plat_a():
    sleep_until_timeout(sp_amb_tb_plat_a.reached(), 20)  # open value, ours
    sp_amb_tb_plat_a.start()
    while true:
        sleep_until(sp_amb_tb_plat_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_amb_tb_plat_a.start()

script sc_sp_amb_tw_bridge_a():
    sleep_until_timeout(sp_amb_tw_bridge_a.reached(), 20)  # open value, ours
    sp_amb_tw_bridge_a.start()
    while true:
        sleep_until(sp_amb_tw_bridge_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_amb_tw_bridge_a.start()

script sc_sp_amb_tw_ent_a():
    sleep_until_timeout(sp_amb_tw_ent_a.reached(), 20)  # open value, ours
    sp_amb_tw_ent_a.start()
    while true:
        sleep_until(sp_amb_tw_ent_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_amb_tw_ent_a.start()

script sc_sp_amb_tw_ent_b():
    sleep_until_timeout(sp_amb_tw_ent_b.reached(), 20)  # open value, ours
    sp_amb_tw_ent_b.start()
    while true:
        sleep_until(sp_amb_tw_ent_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_amb_tw_ent_b.start()
