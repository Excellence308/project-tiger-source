# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_mars\ambient_mars\bundle_61f2c2cd.es
#
# Mars, slice set 8: ambient bundle 0x61f2c2cd, 14 groups, 17 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0x61f2c2cd)
ambient_mars_group_1 cloud_d_dropship_encounter
ambient_mars_group_1 pf_cloud_dunes_vex
ambient_mars_group_1 pf_cloud_pressure_a
ambient_mars_group_1 pf_cloud_pressure_b
ambient_mars_group_1 pf_cloud_pressure_c
ambient_mars_group_1 pf_dropship_cmd_a
ambient_mars_group_1 pf_dropship_cmd_c
ambient_mars_group_1 pf_dropship_dunes_cabal
ambient_mars_group_2 pf_dropship_trenchmid
ambient_mars_group_1 pf_simple_cmd_b
ambient_mars_group_1 pf_simple_gate_bridge
ambient_mars_group_1 pf_simple_gate_low
ambient_mars_group_2 pf_simple_trenchleft1
ambient_mars_group_2 pf_simple_trenchright1

@startup()
script sc_ambient():
    cloud_d_dropship_encounter.arm()
    pf_cloud_dunes_vex.arm()
    pf_cloud_pressure_a.arm()
    pf_cloud_pressure_b.arm()
    pf_cloud_pressure_c.arm()
    pf_dropship_cmd_a.arm()
    pf_dropship_cmd_c.arm()
    pf_dropship_dunes_cabal.arm()
    pf_dropship_trenchmid.arm()
    pf_simple_cmd_b.arm()
    pf_simple_gate_bridge.arm()
    pf_simple_gate_low.arm()
    pf_simple_trenchleft1.arm()
    pf_simple_trenchright1.arm()
    sc_cloud_d_dropship_encounter.wake()
    sc_pf_cloud_dunes_vex.wake()
    sc_pf_cloud_pressure_a.wake()
    sc_pf_cloud_pressure_b.wake()
    sc_pf_cloud_pressure_c.wake()
    sc_pf_dropship_cmd_a.wake()
    sc_pf_dropship_cmd_c.wake()
    sc_pf_dropship_dunes_cabal.wake()
    sc_pf_dropship_trenchmid.wake()
    sc_pf_simple_cmd_b.wake()
    sc_pf_simple_gate_bridge.wake()
    sc_pf_simple_gate_low.wake()
    sc_pf_simple_trenchleft1.wake()
    sc_pf_simple_trenchright1.wake()

script sc_cloud_d_dropship_encounter():
    sleep_until_timeout(cloud_d_dropship_encounter.reached(), 20)  # open value, ours
    cloud_d_dropship_encounter.start()
    while true:
        sleep_until(cloud_d_dropship_encounter.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        cloud_d_dropship_encounter.start()

script sc_pf_cloud_dunes_vex():
    sleep_until_timeout(pf_cloud_dunes_vex.reached(), 20)  # open value, ours
    pf_cloud_dunes_vex.start()
    while true:
        sleep_until(pf_cloud_dunes_vex.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_cloud_dunes_vex.start()

script sc_pf_cloud_pressure_a():
    sleep_until_timeout(pf_cloud_pressure_a.reached(), 20)  # open value, ours
    pf_cloud_pressure_a.start()
    while true:
        sleep_until(pf_cloud_pressure_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_cloud_pressure_a.start()

script sc_pf_cloud_pressure_b():
    sleep_until_timeout(pf_cloud_pressure_b.reached(), 20)  # open value, ours
    pf_cloud_pressure_b.start()
    while true:
        sleep_until(pf_cloud_pressure_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_cloud_pressure_b.start()

script sc_pf_cloud_pressure_c():
    sleep_until_timeout(pf_cloud_pressure_c.reached(), 20)  # open value, ours
    pf_cloud_pressure_c.start()
    while true:
        sleep_until(pf_cloud_pressure_c.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_cloud_pressure_c.start()

script sc_pf_dropship_cmd_a():
    sleep_until_timeout(pf_dropship_cmd_a.reached(), 20)  # open value, ours
    pf_dropship_cmd_a.start()
    while true:
        sleep_until(pf_dropship_cmd_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_dropship_cmd_a.start()

script sc_pf_dropship_cmd_c():
    sleep_until_timeout(pf_dropship_cmd_c.reached(), 20)  # open value, ours
    pf_dropship_cmd_c.start()
    while true:
        sleep_until(pf_dropship_cmd_c.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_dropship_cmd_c.start()

script sc_pf_dropship_dunes_cabal():
    sleep_until_timeout(pf_dropship_dunes_cabal.reached(), 20)  # open value, ours
    pf_dropship_dunes_cabal.start()
    while true:
        sleep_until(pf_dropship_dunes_cabal.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_dropship_dunes_cabal.start()

script sc_pf_dropship_trenchmid():
    sleep_until_timeout(pf_dropship_trenchmid.reached(), 20)  # open value, ours
    pf_dropship_trenchmid.start()
    while true:
        sleep_until(pf_dropship_trenchmid.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_dropship_trenchmid.start()

script sc_pf_simple_cmd_b():
    sleep_until_timeout(pf_simple_cmd_b.reached(), 20)  # open value, ours
    pf_simple_cmd_b.start()
    while true:
        sleep_until(pf_simple_cmd_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_cmd_b.start()

script sc_pf_simple_gate_bridge():
    sleep_until_timeout(pf_simple_gate_bridge.reached(), 20)  # open value, ours
    pf_simple_gate_bridge.start()
    while true:
        sleep_until(pf_simple_gate_bridge.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_gate_bridge.start()

script sc_pf_simple_gate_low():
    sleep_until_timeout(pf_simple_gate_low.reached(), 20)  # open value, ours
    pf_simple_gate_low.start()
    while true:
        sleep_until(pf_simple_gate_low.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_gate_low.start()

script sc_pf_simple_trenchleft1():
    sleep_until_timeout(pf_simple_trenchleft1.reached(), 20)  # open value, ours
    pf_simple_trenchleft1.start()
    while true:
        sleep_until(pf_simple_trenchleft1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_trenchleft1.start()

script sc_pf_simple_trenchright1():
    sleep_until_timeout(pf_simple_trenchright1.reached(), 20)  # open value, ours
    pf_simple_trenchright1.start()
    while true:
        sleep_until(pf_simple_trenchright1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_trenchright1.start()
