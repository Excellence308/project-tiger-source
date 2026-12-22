# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_venus\ambient_venus\bundle_e7880c24.es
#
# Venus, slice set 32: ambient bundle 0xe7880c24, 9 groups, 9 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0xe7880c24)
ambient_venus_group_1 simple_bridge_front
ambient_venus_group_1 simple_north_back_squad
ambient_venus_group_1 simple_north_hobs_and_gobs
ambient_venus_group_1 simple_north_snipers
ambient_venus_group_1 simple_south_goblins
ambient_venus_group_1 simple_south_minotaurs
ambient_venus_group_1 vexcloud_bridge_ambient
ambient_venus_group_1 vexcloud_bridge_guardians
ambient_venus_group_1 vexcloud_hydra_bridge

@startup()
script sc_ambient():
    simple_bridge_front.arm()
    simple_north_back_squad.arm()
    simple_north_hobs_and_gobs.arm()
    simple_north_snipers.arm()
    simple_south_goblins.arm()
    simple_south_minotaurs.arm()
    vexcloud_bridge_ambient.arm()
    vexcloud_bridge_guardians.arm()
    vexcloud_hydra_bridge.arm()
    sc_simple_bridge_front.wake()
    sc_simple_north_back_squad.wake()
    sc_simple_north_hobs_and_gobs.wake()
    sc_simple_north_snipers.wake()
    sc_simple_south_goblins.wake()
    sc_simple_south_minotaurs.wake()
    sc_vexcloud_bridge_ambient.wake()
    sc_vexcloud_bridge_guardians.wake()
    sc_vexcloud_hydra_bridge.wake()

script sc_simple_bridge_front():
    sleep_until_timeout(simple_bridge_front.reached(), 20)  # open value, ours
    simple_bridge_front.start()
    while true:
        sleep_until(simple_bridge_front.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_bridge_front.start()

script sc_simple_north_back_squad():
    sleep_until_timeout(simple_north_back_squad.reached(), 20)  # open value, ours
    simple_north_back_squad.start()
    while true:
        sleep_until(simple_north_back_squad.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_north_back_squad.start()

script sc_simple_north_hobs_and_gobs():
    sleep_until_timeout(simple_north_hobs_and_gobs.reached(), 20)  # open value, ours
    simple_north_hobs_and_gobs.start()
    while true:
        sleep_until(simple_north_hobs_and_gobs.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_north_hobs_and_gobs.start()

script sc_simple_north_snipers():
    sleep_until_timeout(simple_north_snipers.reached(), 20)  # open value, ours
    simple_north_snipers.start()
    while true:
        sleep_until(simple_north_snipers.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_north_snipers.start()

script sc_simple_south_goblins():
    sleep_until_timeout(simple_south_goblins.reached(), 20)  # open value, ours
    simple_south_goblins.start()
    while true:
        sleep_until(simple_south_goblins.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_south_goblins.start()

script sc_simple_south_minotaurs():
    sleep_until_timeout(simple_south_minotaurs.reached(), 20)  # open value, ours
    simple_south_minotaurs.start()
    while true:
        sleep_until(simple_south_minotaurs.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_south_minotaurs.start()

script sc_vexcloud_bridge_ambient():
    sleep_until_timeout(vexcloud_bridge_ambient.reached(), 20)  # open value, ours
    vexcloud_bridge_ambient.start()
    while true:
        sleep_until(vexcloud_bridge_ambient.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        vexcloud_bridge_ambient.start()

script sc_vexcloud_bridge_guardians():
    sleep_until_timeout(vexcloud_bridge_guardians.reached(), 20)  # open value, ours
    vexcloud_bridge_guardians.start()
    while true:
        sleep_until(vexcloud_bridge_guardians.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        vexcloud_bridge_guardians.start()

script sc_vexcloud_hydra_bridge():
    sleep_until_timeout(vexcloud_hydra_bridge.reached(), 20)  # open value, ours
    vexcloud_hydra_bridge.start()
    while true:
        sleep_until(vexcloud_hydra_bridge.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        vexcloud_hydra_bridge.start()
