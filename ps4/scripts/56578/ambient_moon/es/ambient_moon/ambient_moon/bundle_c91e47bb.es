# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_moon\ambient_moon\bundle_c91e47bb.es
#
# The Moon, slice set 8: ambient bundle 0xc91e47bb, 12 groups, 13 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0xc91e47bb)
ambient_moon_group_1 pf_simple_accel_hco
ambient_moon_group_1 pf_simple_crater_ridge
ambient_moon_group_1 pf_simple_int_back_a
ambient_moon_group_1 pf_simple_int_back_b
ambient_moon_group_2 pf_simple_int_front
ambient_moon_group_1 pf_simple_loiter_left
ambient_moon_group_1 pf_simple_loiter_right
ambient_moon_group_1 pf_simple_loiter_stealth
ambient_moon_group_1 pf_simple_north_dome_a
ambient_moon_group_1 pf_simple_north_ridge
ambient_moon_group_1 pf_simple_west
ambient_moon_group_1 pf_simple_wisdom_bouncers

@startup()
script sc_ambient():
    pf_simple_accel_hco.arm()
    pf_simple_crater_ridge.arm()
    pf_simple_int_back_a.arm()
    pf_simple_int_back_b.arm()
    pf_simple_int_front.arm()
    pf_simple_loiter_left.arm()
    pf_simple_loiter_right.arm()
    pf_simple_loiter_stealth.arm()
    pf_simple_north_dome_a.arm()
    pf_simple_north_ridge.arm()
    pf_simple_west.arm()
    pf_simple_wisdom_bouncers.arm()
    sc_pf_simple_accel_hco.wake()
    sc_pf_simple_crater_ridge.wake()
    sc_pf_simple_int_back_a.wake()
    sc_pf_simple_int_back_b.wake()
    sc_pf_simple_int_front.wake()
    sc_pf_simple_loiter_left.wake()
    sc_pf_simple_loiter_right.wake()
    sc_pf_simple_loiter_stealth.wake()
    sc_pf_simple_north_dome_a.wake()
    sc_pf_simple_north_ridge.wake()
    sc_pf_simple_west.wake()
    sc_pf_simple_wisdom_bouncers.wake()

script sc_pf_simple_accel_hco():
    sleep_until_timeout(pf_simple_accel_hco.reached(), 20)  # open value, ours
    pf_simple_accel_hco.start()
    while true:
        sleep_until(pf_simple_accel_hco.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_accel_hco.start()

script sc_pf_simple_crater_ridge():
    sleep_until_timeout(pf_simple_crater_ridge.reached(), 20)  # open value, ours
    pf_simple_crater_ridge.start()
    while true:
        sleep_until(pf_simple_crater_ridge.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_crater_ridge.start()

script sc_pf_simple_int_back_a():
    sleep_until_timeout(pf_simple_int_back_a.reached(), 20)  # open value, ours
    pf_simple_int_back_a.start()
    while true:
        sleep_until(pf_simple_int_back_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_int_back_a.start()

script sc_pf_simple_int_back_b():
    sleep_until_timeout(pf_simple_int_back_b.reached(), 20)  # open value, ours
    pf_simple_int_back_b.start()
    while true:
        sleep_until(pf_simple_int_back_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_int_back_b.start()

script sc_pf_simple_int_front():
    sleep_until_timeout(pf_simple_int_front.reached(), 20)  # open value, ours
    pf_simple_int_front.start()
    while true:
        sleep_until(pf_simple_int_front.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_int_front.start()

script sc_pf_simple_loiter_left():
    sleep_until_timeout(pf_simple_loiter_left.reached(), 20)  # open value, ours
    pf_simple_loiter_left.start()
    while true:
        sleep_until(pf_simple_loiter_left.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_loiter_left.start()

script sc_pf_simple_loiter_right():
    sleep_until_timeout(pf_simple_loiter_right.reached(), 20)  # open value, ours
    pf_simple_loiter_right.start()
    while true:
        sleep_until(pf_simple_loiter_right.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_loiter_right.start()

script sc_pf_simple_loiter_stealth():
    sleep_until_timeout(pf_simple_loiter_stealth.reached(), 20)  # open value, ours
    pf_simple_loiter_stealth.start()
    while true:
        sleep_until(pf_simple_loiter_stealth.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_loiter_stealth.start()

script sc_pf_simple_north_dome_a():
    sleep_until_timeout(pf_simple_north_dome_a.reached(), 20)  # open value, ours
    pf_simple_north_dome_a.start()
    while true:
        sleep_until(pf_simple_north_dome_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_north_dome_a.start()

script sc_pf_simple_north_ridge():
    sleep_until_timeout(pf_simple_north_ridge.reached(), 20)  # open value, ours
    pf_simple_north_ridge.start()
    while true:
        sleep_until(pf_simple_north_ridge.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_north_ridge.start()

script sc_pf_simple_west():
    sleep_until_timeout(pf_simple_west.reached(), 20)  # open value, ours
    pf_simple_west.start()
    while true:
        sleep_until(pf_simple_west.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_west.start()

script sc_pf_simple_wisdom_bouncers():
    sleep_until_timeout(pf_simple_wisdom_bouncers.reached(), 20)  # open value, ours
    pf_simple_wisdom_bouncers.start()
    while true:
        sleep_until(pf_simple_wisdom_bouncers.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_wisdom_bouncers.start()
