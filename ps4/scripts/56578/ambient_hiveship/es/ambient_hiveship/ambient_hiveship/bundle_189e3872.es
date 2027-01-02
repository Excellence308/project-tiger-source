# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_hiveship\ambient_hiveship\bundle_189e3872.es
#
# The Dreadnaught, slice set 72: ambient bundle 0x189e3872, 18 groups, 22 squads, 3 patrol
# beacons. Generated (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and
# squad counts. Inferred from the row names: a group's squads take its objective and its monitor
# opens it. Ours: placed as the area loads (a transport comes on a player or after 20 s), and back
# at its later places once the whole group has been dead 10 s, also with a player near. Open: both
# numbers. Not Bungie's script. The beacons are there from the start, as the original's were in
# recorded missions of these areas (act_mars_m01_valley). They are the posts alone: what a player
# uses at one is the patrol's own (patrol_*).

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
static_array<object, 3> patrol_beacons

@startup()
script sc_patrol_beacons():
    patrol_beacons[0].create()
    patrol_beacons[1].create()
    patrol_beacons[2].create()
int out = 0  # enemies of the groups that stand: no more than 26, but for a group with a player near (Project Golden Age's number)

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
    later = out > 20
    sleep_until((sp_amb_chamber_a.reached() or out <= 20))
    out = out + 6
    sp_amb_chamber_a.start(later)
    while true:
        sleep_until(sp_amb_chamber_a.back())  # dead 10 s (open value, ours)
        out = out - 6
        sleep_until((sp_amb_chamber_a.reached() or out <= 20))
        out = out + 6
        sp_amb_chamber_a.start(true)

script sc_sp_amb_drop_e_w_a():
    later = out > 25
    sleep_until((sp_amb_drop_e_w_a.reached() or out <= 25))
    out = out + 1
    sp_amb_drop_e_w_a.start(later)
    while true:
        sleep_until(sp_amb_drop_e_w_a.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until((sp_amb_drop_e_w_a.reached() or out <= 25))
        out = out + 1
        sp_amb_drop_e_w_a.start(true)

script sc_sp_amb_drop_e_w_b():
    later = out > 25
    sleep_until((sp_amb_drop_e_w_b.reached() or out <= 25))
    out = out + 1
    sp_amb_drop_e_w_b.start(later)
    while true:
        sleep_until(sp_amb_drop_e_w_b.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until((sp_amb_drop_e_w_b.reached() or out <= 25))
        out = out + 1
        sp_amb_drop_e_w_b.start(true)

script sc_sp_amb_drop_n_s_a():
    later = out > 25
    sleep_until((sp_amb_drop_n_s_a.reached() or out <= 25))
    out = out + 1
    sp_amb_drop_n_s_a.start(later)
    while true:
        sleep_until(sp_amb_drop_n_s_a.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until((sp_amb_drop_n_s_a.reached() or out <= 25))
        out = out + 1
        sp_amb_drop_n_s_a.start(true)

script sc_sp_amb_drop_n_s_b():
    later = out > 25
    sleep_until((sp_amb_drop_n_s_b.reached() or out <= 25))
    out = out + 1
    sp_amb_drop_n_s_b.start(later)
    while true:
        sleep_until(sp_amb_drop_n_s_b.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until((sp_amb_drop_n_s_b.reached() or out <= 25))
        out = out + 1
        sp_amb_drop_n_s_b.start(true)

script sc_sp_amb_drop_s_n_a():
    later = out > 25
    sleep_until((sp_amb_drop_s_n_a.reached() or out <= 25))
    out = out + 1
    sp_amb_drop_s_n_a.start(later)
    while true:
        sleep_until(sp_amb_drop_s_n_a.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until((sp_amb_drop_s_n_a.reached() or out <= 25))
        out = out + 1
        sp_amb_drop_s_n_a.start(true)

script sc_sp_amb_drop_s_n_b():
    later = out > 25
    sleep_until((sp_amb_drop_s_n_b.reached() or out <= 25))
    out = out + 1
    sp_amb_drop_s_n_b.start(later)
    while true:
        sleep_until(sp_amb_drop_s_n_b.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until((sp_amb_drop_s_n_b.reached() or out <= 25))
        out = out + 1
        sp_amb_drop_s_n_b.start(true)

script sc_sp_amb_drop_w_e_a():
    later = out > 25
    sleep_until((sp_amb_drop_w_e_a.reached() or out <= 25))
    out = out + 1
    sp_amb_drop_w_e_a.start(later)
    while true:
        sleep_until(sp_amb_drop_w_e_a.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until((sp_amb_drop_w_e_a.reached() or out <= 25))
        out = out + 1
        sp_amb_drop_w_e_a.start(true)

script sc_sp_amb_drop_w_e_b():
    later = out > 25
    sleep_until((sp_amb_drop_w_e_b.reached() or out <= 25))
    out = out + 1
    sp_amb_drop_w_e_b.start(later)
    while true:
        sleep_until(sp_amb_drop_w_e_b.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until((sp_amb_drop_w_e_b.reached() or out <= 25))
        out = out + 1
        sp_amb_drop_w_e_b.start(true)

script sc_sp_amb_grub_a():
    later = out > 21
    sleep_until((sp_amb_grub_a.reached() or out <= 21))
    out = out + 5
    sp_amb_grub_a.start(later)
    while true:
        sleep_until(sp_amb_grub_a.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until((sp_amb_grub_a.reached() or out <= 21))
        out = out + 5
        sp_amb_grub_a.start(true)

script sc_sp_amb_moth_a():
    later = out > 22
    sleep_until((sp_amb_moth_a.reached() or out <= 22))
    out = out + 4
    sp_amb_moth_a.start(later)
    while true:
        sleep_until(sp_amb_moth_a.back())  # dead 10 s (open value, ours)
        out = out - 4
        sleep_until((sp_amb_moth_a.reached() or out <= 22))
        out = out + 4
        sp_amb_moth_a.start(true)

script sc_sp_amb_tb_bridge_a():
    later = out > 25
    sleep_until((sp_amb_tb_bridge_a.reached() or out <= 25))
    out = out + 1
    sp_amb_tb_bridge_a.start(later)
    while true:
        sleep_until(sp_amb_tb_bridge_a.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until((sp_amb_tb_bridge_a.reached() or out <= 25))
        out = out + 1
        sp_amb_tb_bridge_a.start(true)

script sc_sp_amb_tb_ent_a():
    later = out > 24
    sleep_until((sp_amb_tb_ent_a.reached() or out <= 24))
    out = out + 2
    sp_amb_tb_ent_a.start(later)
    while true:
        sleep_until(sp_amb_tb_ent_a.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until((sp_amb_tb_ent_a.reached() or out <= 24))
        out = out + 2
        sp_amb_tb_ent_a.start(true)

script sc_sp_amb_tb_ent_b():
    later = out > 24
    sleep_until((sp_amb_tb_ent_b.reached() or out <= 24))
    out = out + 2
    sp_amb_tb_ent_b.start(later)
    while true:
        sleep_until(sp_amb_tb_ent_b.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until((sp_amb_tb_ent_b.reached() or out <= 24))
        out = out + 2
        sp_amb_tb_ent_b.start(true)

script sc_sp_amb_tb_plat_a():
    later = out > 25
    sleep_until((sp_amb_tb_plat_a.reached() or out <= 25))
    out = out + 1
    sp_amb_tb_plat_a.start(later)
    while true:
        sleep_until(sp_amb_tb_plat_a.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until((sp_amb_tb_plat_a.reached() or out <= 25))
        out = out + 1
        sp_amb_tb_plat_a.start(true)

script sc_sp_amb_tw_bridge_a():
    later = out > 25
    sleep_until((sp_amb_tw_bridge_a.reached() or out <= 25))
    out = out + 1
    sp_amb_tw_bridge_a.start(later)
    while true:
        sleep_until(sp_amb_tw_bridge_a.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until((sp_amb_tw_bridge_a.reached() or out <= 25))
        out = out + 1
        sp_amb_tw_bridge_a.start(true)

script sc_sp_amb_tw_ent_a():
    later = out > 25
    sleep_until((sp_amb_tw_ent_a.reached() or out <= 25))
    out = out + 1
    sp_amb_tw_ent_a.start(later)
    while true:
        sleep_until(sp_amb_tw_ent_a.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until((sp_amb_tw_ent_a.reached() or out <= 25))
        out = out + 1
        sp_amb_tw_ent_a.start(true)

script sc_sp_amb_tw_ent_b():
    later = out > 24
    sleep_until((sp_amb_tw_ent_b.reached() or out <= 24))
    out = out + 2
    sp_amb_tw_ent_b.start(later)
    while true:
        sleep_until(sp_amb_tw_ent_b.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until((sp_amb_tw_ent_b.reached() or out <= 24))
        out = out + 2
        sp_amb_tw_ent_b.start(true)
