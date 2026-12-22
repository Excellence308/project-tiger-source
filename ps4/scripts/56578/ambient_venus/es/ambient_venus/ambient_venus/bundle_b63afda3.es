# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_venus\ambient_venus\bundle_b63afda3.es
#
# Venus, slice set 72: ambient bundle 0xb63afda3, 6 groups, 8 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0xb63afda3)
ambient_venus_group_1 simple_btm_ramp
ambient_venus_group_1 simple_entrance
ambient_venus_group_1 simple_pocket
ambient_venus_group_1 simple_tank_inf
ambient_venus_group_2 simple_thieves
ambient_venus_group_2 simple_thieves_hold

@startup()
script sc_ambient():
    simple_btm_ramp.arm()
    simple_entrance.arm()
    simple_pocket.arm()
    simple_tank_inf.arm()
    simple_thieves.arm()
    simple_thieves_hold.arm()
    sc_simple_btm_ramp.wake()
    sc_simple_entrance.wake()
    sc_simple_pocket.wake()
    sc_simple_tank_inf.wake()
    sc_simple_thieves.wake()
    sc_simple_thieves_hold.wake()

script sc_simple_btm_ramp():
    sleep_until_timeout(simple_btm_ramp.reached(), 20)  # open value, ours
    simple_btm_ramp.start()
    while true:
        sleep_until(simple_btm_ramp.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_btm_ramp.start()

script sc_simple_entrance():
    sleep_until_timeout(simple_entrance.reached(), 20)  # open value, ours
    simple_entrance.start()
    while true:
        sleep_until(simple_entrance.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_entrance.start()

script sc_simple_pocket():
    sleep_until_timeout(simple_pocket.reached(), 20)  # open value, ours
    simple_pocket.start()
    while true:
        sleep_until(simple_pocket.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_pocket.start()

script sc_simple_tank_inf():
    sleep_until_timeout(simple_tank_inf.reached(), 20)  # open value, ours
    simple_tank_inf.start()
    while true:
        sleep_until(simple_tank_inf.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_tank_inf.start()

script sc_simple_thieves():
    sleep_until_timeout(simple_thieves.reached(), 20)  # open value, ours
    simple_thieves.start()
    while true:
        sleep_until(simple_thieves.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_thieves.start()

script sc_simple_thieves_hold():
    sleep_until_timeout(simple_thieves_hold.reached(), 20)  # open value, ours
    simple_thieves_hold.start()
    while true:
        sleep_until(simple_thieves_hold.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_thieves_hold.start()
