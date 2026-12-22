# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_hiveship\ambient_hiveship\bundle_4e8d6ed0.es
#
# The Dreadnaught, slice set 8: ambient bundle 0x4e8d6ed0, 25 groups, 38 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0x4e8d6ed0)
ambient_hiveship_group_1 sp_enc_ca_champ_fill
ambient_hiveship_group_1 sp_enc_ca_champ_w_b
ambient_hiveship_group_3 sp_enc_ca_plateau_a
ambient_hiveship_group_1 sp_enc_ca_plateau_b
ambient_hiveship_group_2 sp_enc_ca_plateau_c
ambient_hiveship_group_1 sp_enc_ca_plateau_d
ambient_hiveship_group_1 sp_enc_ca_plateau_e
ambient_hiveship_group_1 sp_enc_ca_ribs_a
ambient_hiveship_group_2 sp_enc_ca_rift_a
ambient_hiveship_group_2 sp_enc_ca_rift_b
ambient_hiveship_group_1 sp_enc_ca_rift_c
ambient_hiveship_group_2 sp_enc_hi_bowl_a
ambient_hiveship_group_1 sp_enc_hi_champ_fill
ambient_hiveship_group_single sp_enc_hi_champ_main
ambient_hiveship_group_1 sp_enc_hi_champ_w_a
ambient_hiveship_group_1 sp_enc_hi_champ_w_b
ambient_hiveship_group_1 sp_enc_hi_harass_a
ambient_hiveship_group_1 sp_enc_hi_harass_b
ambient_hiveship_group_2 sp_enc_hi_harass_c
ambient_hiveship_group_4 sp_enc_hi_plateau_a
ambient_hiveship_group_2 sp_enc_hi_plateau_b
ambient_hiveship_group_1 sp_enc_hi_ribs_a
ambient_hiveship_group_1 sp_enc_hi_ribs_b
ambient_hiveship_group_2 sp_enc_hi_rift_a
ambient_hiveship_group_2 sp_enc_hi_rift_b

@startup()
script sc_ambient():
    sp_enc_ca_champ_fill.arm()
    sp_enc_ca_champ_w_b.arm()
    sp_enc_ca_plateau_a.arm()
    sp_enc_ca_plateau_b.arm()
    sp_enc_ca_plateau_c.arm()
    sp_enc_ca_plateau_d.arm()
    sp_enc_ca_plateau_e.arm()
    sp_enc_ca_ribs_a.arm()
    sp_enc_ca_rift_a.arm()
    sp_enc_ca_rift_b.arm()
    sp_enc_ca_rift_c.arm()
    sp_enc_hi_bowl_a.arm()
    sp_enc_hi_champ_fill.arm()
    sp_enc_hi_champ_main.arm()
    sp_enc_hi_champ_w_a.arm()
    sp_enc_hi_champ_w_b.arm()
    sp_enc_hi_harass_a.arm()
    sp_enc_hi_harass_b.arm()
    sp_enc_hi_harass_c.arm()
    sp_enc_hi_plateau_a.arm()
    sp_enc_hi_plateau_b.arm()
    sp_enc_hi_ribs_a.arm()
    sp_enc_hi_ribs_b.arm()
    sp_enc_hi_rift_a.arm()
    sp_enc_hi_rift_b.arm()
    sc_sp_enc_ca_champ_fill.wake()
    sc_sp_enc_ca_champ_w_b.wake()
    sc_sp_enc_ca_plateau_a.wake()
    sc_sp_enc_ca_plateau_b.wake()
    sc_sp_enc_ca_plateau_c.wake()
    sc_sp_enc_ca_plateau_d.wake()
    sc_sp_enc_ca_plateau_e.wake()
    sc_sp_enc_ca_ribs_a.wake()
    sc_sp_enc_ca_rift_a.wake()
    sc_sp_enc_ca_rift_b.wake()
    sc_sp_enc_ca_rift_c.wake()
    sc_sp_enc_hi_bowl_a.wake()
    sc_sp_enc_hi_champ_fill.wake()
    sc_sp_enc_hi_champ_main.wake()
    sc_sp_enc_hi_champ_w_a.wake()
    sc_sp_enc_hi_champ_w_b.wake()
    sc_sp_enc_hi_harass_a.wake()
    sc_sp_enc_hi_harass_b.wake()
    sc_sp_enc_hi_harass_c.wake()
    sc_sp_enc_hi_plateau_a.wake()
    sc_sp_enc_hi_plateau_b.wake()
    sc_sp_enc_hi_ribs_a.wake()
    sc_sp_enc_hi_ribs_b.wake()
    sc_sp_enc_hi_rift_a.wake()
    sc_sp_enc_hi_rift_b.wake()

script sc_sp_enc_ca_champ_fill():
    sleep_until_timeout(sp_enc_ca_champ_fill.reached(), 20)  # open value, ours
    sp_enc_ca_champ_fill.start()
    while true:
        sleep_until(sp_enc_ca_champ_fill.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_ca_champ_fill.start()

script sc_sp_enc_ca_champ_w_b():
    sleep_until_timeout(sp_enc_ca_champ_w_b.reached(), 20)  # open value, ours
    sp_enc_ca_champ_w_b.start()
    while true:
        sleep_until(sp_enc_ca_champ_w_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_ca_champ_w_b.start()

script sc_sp_enc_ca_plateau_a():
    sleep_until_timeout(sp_enc_ca_plateau_a.reached(), 20)  # open value, ours
    sp_enc_ca_plateau_a.start()
    while true:
        sleep_until(sp_enc_ca_plateau_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_ca_plateau_a.start()

script sc_sp_enc_ca_plateau_b():
    sleep_until_timeout(sp_enc_ca_plateau_b.reached(), 20)  # open value, ours
    sp_enc_ca_plateau_b.start()
    while true:
        sleep_until(sp_enc_ca_plateau_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_ca_plateau_b.start()

script sc_sp_enc_ca_plateau_c():
    sleep_until_timeout(sp_enc_ca_plateau_c.reached(), 20)  # open value, ours
    sp_enc_ca_plateau_c.start()
    while true:
        sleep_until(sp_enc_ca_plateau_c.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_ca_plateau_c.start()

script sc_sp_enc_ca_plateau_d():
    sleep_until_timeout(sp_enc_ca_plateau_d.reached(), 20)  # open value, ours
    sp_enc_ca_plateau_d.start()
    while true:
        sleep_until(sp_enc_ca_plateau_d.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_ca_plateau_d.start()

script sc_sp_enc_ca_plateau_e():
    sleep_until_timeout(sp_enc_ca_plateau_e.reached(), 20)  # open value, ours
    sp_enc_ca_plateau_e.start()
    while true:
        sleep_until(sp_enc_ca_plateau_e.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_ca_plateau_e.start()

script sc_sp_enc_ca_ribs_a():
    sleep_until_timeout(sp_enc_ca_ribs_a.reached(), 20)  # open value, ours
    sp_enc_ca_ribs_a.start()
    while true:
        sleep_until(sp_enc_ca_ribs_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_ca_ribs_a.start()

script sc_sp_enc_ca_rift_a():
    sleep_until_timeout(sp_enc_ca_rift_a.reached(), 20)  # open value, ours
    sp_enc_ca_rift_a.start()
    while true:
        sleep_until(sp_enc_ca_rift_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_ca_rift_a.start()

script sc_sp_enc_ca_rift_b():
    sleep_until_timeout(sp_enc_ca_rift_b.reached(), 20)  # open value, ours
    sp_enc_ca_rift_b.start()
    while true:
        sleep_until(sp_enc_ca_rift_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_ca_rift_b.start()

script sc_sp_enc_ca_rift_c():
    sleep_until_timeout(sp_enc_ca_rift_c.reached(), 20)  # open value, ours
    sp_enc_ca_rift_c.start()
    while true:
        sleep_until(sp_enc_ca_rift_c.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_ca_rift_c.start()

script sc_sp_enc_hi_bowl_a():
    sleep_until_timeout(sp_enc_hi_bowl_a.reached(), 20)  # open value, ours
    sp_enc_hi_bowl_a.start()
    while true:
        sleep_until(sp_enc_hi_bowl_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_bowl_a.start()

script sc_sp_enc_hi_champ_fill():
    sleep_until_timeout(sp_enc_hi_champ_fill.reached(), 20)  # open value, ours
    sp_enc_hi_champ_fill.start()
    while true:
        sleep_until(sp_enc_hi_champ_fill.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_champ_fill.start()

script sc_sp_enc_hi_champ_main():
    sleep_until_timeout(sp_enc_hi_champ_main.reached(), 20)  # open value, ours
    sp_enc_hi_champ_main.start()
    while true:
        sleep_until(sp_enc_hi_champ_main.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_champ_main.start()

script sc_sp_enc_hi_champ_w_a():
    sleep_until_timeout(sp_enc_hi_champ_w_a.reached(), 20)  # open value, ours
    sp_enc_hi_champ_w_a.start()
    while true:
        sleep_until(sp_enc_hi_champ_w_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_champ_w_a.start()

script sc_sp_enc_hi_champ_w_b():
    sleep_until_timeout(sp_enc_hi_champ_w_b.reached(), 20)  # open value, ours
    sp_enc_hi_champ_w_b.start()
    while true:
        sleep_until(sp_enc_hi_champ_w_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_champ_w_b.start()

script sc_sp_enc_hi_harass_a():
    sleep_until_timeout(sp_enc_hi_harass_a.reached(), 20)  # open value, ours
    sp_enc_hi_harass_a.start()
    while true:
        sleep_until(sp_enc_hi_harass_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_harass_a.start()

script sc_sp_enc_hi_harass_b():
    sleep_until_timeout(sp_enc_hi_harass_b.reached(), 20)  # open value, ours
    sp_enc_hi_harass_b.start()
    while true:
        sleep_until(sp_enc_hi_harass_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_harass_b.start()

script sc_sp_enc_hi_harass_c():
    sleep_until_timeout(sp_enc_hi_harass_c.reached(), 20)  # open value, ours
    sp_enc_hi_harass_c.start()
    while true:
        sleep_until(sp_enc_hi_harass_c.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_harass_c.start()

script sc_sp_enc_hi_plateau_a():
    sleep_until_timeout(sp_enc_hi_plateau_a.reached(), 20)  # open value, ours
    sp_enc_hi_plateau_a.start()
    while true:
        sleep_until(sp_enc_hi_plateau_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_plateau_a.start()

script sc_sp_enc_hi_plateau_b():
    sleep_until_timeout(sp_enc_hi_plateau_b.reached(), 20)  # open value, ours
    sp_enc_hi_plateau_b.start()
    while true:
        sleep_until(sp_enc_hi_plateau_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_plateau_b.start()

script sc_sp_enc_hi_ribs_a():
    sleep_until_timeout(sp_enc_hi_ribs_a.reached(), 20)  # open value, ours
    sp_enc_hi_ribs_a.start()
    while true:
        sleep_until(sp_enc_hi_ribs_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_ribs_a.start()

script sc_sp_enc_hi_ribs_b():
    sleep_until_timeout(sp_enc_hi_ribs_b.reached(), 20)  # open value, ours
    sp_enc_hi_ribs_b.start()
    while true:
        sleep_until(sp_enc_hi_ribs_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_ribs_b.start()

script sc_sp_enc_hi_rift_a():
    sleep_until_timeout(sp_enc_hi_rift_a.reached(), 20)  # open value, ours
    sp_enc_hi_rift_a.start()
    while true:
        sleep_until(sp_enc_hi_rift_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_rift_a.start()

script sc_sp_enc_hi_rift_b():
    sleep_until_timeout(sp_enc_hi_rift_b.reached(), 20)  # open value, ours
    sp_enc_hi_rift_b.start()
    while true:
        sleep_until(sp_enc_hi_rift_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_hi_rift_b.start()
