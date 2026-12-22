# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_mars\ambient_mars\bundle_77e0c26a.es
#
# Mars, slice set 112: ambient bundle 0x77e0c26a, 12 groups, 16 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0x77e0c26a)
ambient_mars_group_1 sp_dropship_grotto
ambient_mars_group_1 sp_dropship_lz_east
ambient_mars_group_2 sp_dropship_lz_path
ambient_mars_group_1 sp_dropship_lz_west
ambient_mars_group_1 sp_simple_carrot
ambient_mars_group_1 sp_simple_garage_ext
ambient_mars_group_1 sp_simple_garage_int
ambient_mars_group_1 sp_simple_garage_psions
ambient_mars_group_2 sp_simple_tower1
ambient_mars_group_2 sp_simple_tower2
ambient_mars_group_2 sp_simple_tunnel_front
ambient_mars_group_1 sp_simple_tunnel_rear

@startup()
script sc_ambient():
    sp_dropship_grotto.arm()
    sp_dropship_lz_east.arm()
    sp_dropship_lz_path.arm()
    sp_dropship_lz_west.arm()
    sp_simple_carrot.arm()
    sp_simple_garage_ext.arm()
    sp_simple_garage_int.arm()
    sp_simple_garage_psions.arm()
    sp_simple_tower1.arm()
    sp_simple_tower2.arm()
    sp_simple_tunnel_front.arm()
    sp_simple_tunnel_rear.arm()
    sc_sp_dropship_grotto.wake()
    sc_sp_dropship_lz_east.wake()
    sc_sp_dropship_lz_path.wake()
    sc_sp_dropship_lz_west.wake()
    sc_sp_simple_carrot.wake()
    sc_sp_simple_garage_ext.wake()
    sc_sp_simple_garage_int.wake()
    sc_sp_simple_garage_psions.wake()
    sc_sp_simple_tower1.wake()
    sc_sp_simple_tower2.wake()
    sc_sp_simple_tunnel_front.wake()
    sc_sp_simple_tunnel_rear.wake()

script sc_sp_dropship_grotto():
    sleep_until_timeout(sp_dropship_grotto.reached(), 20)  # open value, ours
    sp_dropship_grotto.start()
    while true:
        sleep_until(sp_dropship_grotto.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_dropship_grotto.start()

script sc_sp_dropship_lz_east():
    sleep_until_timeout(sp_dropship_lz_east.reached(), 20)  # open value, ours
    sp_dropship_lz_east.start()
    while true:
        sleep_until(sp_dropship_lz_east.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_dropship_lz_east.start()

script sc_sp_dropship_lz_path():
    sleep_until_timeout(sp_dropship_lz_path.reached(), 20)  # open value, ours
    sp_dropship_lz_path.start()
    while true:
        sleep_until(sp_dropship_lz_path.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_dropship_lz_path.start()

script sc_sp_dropship_lz_west():
    sleep_until_timeout(sp_dropship_lz_west.reached(), 20)  # open value, ours
    sp_dropship_lz_west.start()
    while true:
        sleep_until(sp_dropship_lz_west.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_dropship_lz_west.start()

script sc_sp_simple_carrot():
    sleep_until_timeout(sp_simple_carrot.reached(), 20)  # open value, ours
    sp_simple_carrot.start()
    while true:
        sleep_until(sp_simple_carrot.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_carrot.start()

script sc_sp_simple_garage_ext():
    sleep_until_timeout(sp_simple_garage_ext.reached(), 20)  # open value, ours
    sp_simple_garage_ext.start()
    while true:
        sleep_until(sp_simple_garage_ext.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_garage_ext.start()

script sc_sp_simple_garage_int():
    sleep_until_timeout(sp_simple_garage_int.reached(), 20)  # open value, ours
    sp_simple_garage_int.start()
    while true:
        sleep_until(sp_simple_garage_int.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_garage_int.start()

script sc_sp_simple_garage_psions():
    sleep_until_timeout(sp_simple_garage_psions.reached(), 20)  # open value, ours
    sp_simple_garage_psions.start()
    while true:
        sleep_until(sp_simple_garage_psions.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_garage_psions.start()

script sc_sp_simple_tower1():
    sleep_until_timeout(sp_simple_tower1.reached(), 20)  # open value, ours
    sp_simple_tower1.start()
    while true:
        sleep_until(sp_simple_tower1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_tower1.start()

script sc_sp_simple_tower2():
    sleep_until_timeout(sp_simple_tower2.reached(), 20)  # open value, ours
    sp_simple_tower2.start()
    while true:
        sleep_until(sp_simple_tower2.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_tower2.start()

script sc_sp_simple_tunnel_front():
    sleep_until_timeout(sp_simple_tunnel_front.reached(), 20)  # open value, ours
    sp_simple_tunnel_front.start()
    while true:
        sleep_until(sp_simple_tunnel_front.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_tunnel_front.start()

script sc_sp_simple_tunnel_rear():
    sleep_until_timeout(sp_simple_tunnel_rear.reached(), 20)  # open value, ours
    sp_simple_tunnel_rear.start()
    while true:
        sleep_until(sp_simple_tunnel_rear.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_simple_tunnel_rear.start()
