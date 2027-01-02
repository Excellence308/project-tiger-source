# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_mars\ambient_mars\bundle_61f2c2cd.es
#
# Mars, slice set 8: ambient bundle 0x61f2c2cd, 14 groups, 17 squads, 3 patrol beacons. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# placed as the area loads (a transport comes on a player or after 20 s), and back at its later
# places once the whole group has been dead 10 s, also with a player near. Open: both numbers. Not
# Bungie's script. The beacons are there from the start, as the original's were in recorded
# missions of these areas (act_mars_m01_valley). They are the posts alone: what a player uses at
# one is the patrol's own (patrol_*).

@activity_bundle(0x61f2c2cd)
ambient_mars_group_1_cloud cloud_d_dropship_encounter
ambient_mars_group_1_cloud pf_cloud_dunes_vex
ambient_mars_group_1_cloud pf_cloud_pressure_a
ambient_mars_group_1_cloud pf_cloud_pressure_b
ambient_mars_group_1_cloud pf_cloud_pressure_c
ambient_mars_group_1_harvester_place pf_dropship_cmd_a
ambient_mars_group_1_harvester_place pf_dropship_cmd_c
ambient_mars_group_1_harvester_place pf_dropship_dunes_cabal
ambient_mars_group_2_harvester_place pf_dropship_trenchmid
ambient_mars_group_1 pf_simple_cmd_b
ambient_mars_group_1 pf_simple_gate_bridge
ambient_mars_group_1 pf_simple_gate_low
ambient_mars_group_2 pf_simple_trenchleft1
ambient_mars_group_2 pf_simple_trenchright1
static_array<object, 3> patrol_beacons
object o_vex_block_network_a

@startup()
script sc_patrol_beacons():
    patrol_beacons[0].create()
    patrol_beacons[1].create()
    patrol_beacons[2].create()
int out = 0  # enemies of the groups that stand: no more than 26, but for a group with a player near (Project Golden Age's number)
bool held = false  # a public event is on: nobody comes back before it is over
bool making_room = false

# A public event is about to start here (its bundle's script). The game has 40 enemies out at a time in an area (seen in the game), and
# the groups ask for more than that between them: the event's would wait until one of the others falls. So the groups with a
# player near them stay, and of the rest as many as make 5 squads; the others go, and come back after it.
def make_room():
    held = true
    groups = [cloud_d_dropship_encounter, pf_cloud_dunes_vex, pf_cloud_pressure_a, pf_cloud_pressure_b, pf_cloud_pressure_c, pf_dropship_cmd_a, pf_dropship_cmd_c, pf_dropship_dunes_cabal, pf_dropship_trenchmid, pf_simple_cmd_b, pf_simple_gate_bridge, pf_simple_gate_low, pf_simple_trenchleft1, pf_simple_trenchright1]
    staying = 0
    for group in groups:
        if group.reached():
            staying = staying + group.size()
    for group in groups:
        if not group.reached():
            staying = staying + group.size()
            if staying > 5:
                group.leaves()
    making_room = true

# They fade away; whoever is still there then is taken away.
script sc_makes_room():
    while true:
        sleep_until(making_room)
        making_room = false
        sleep(6)
        for group in [cloud_d_dropship_encounter, pf_cloud_dunes_vex, pf_cloud_pressure_a, pf_cloud_pressure_b, pf_cloud_pressure_c, pf_dropship_cmd_a, pf_dropship_cmd_c, pf_dropship_dunes_cabal, pf_dropship_trenchmid, pf_simple_cmd_b, pf_simple_gate_bridge, pf_simple_gate_low, pf_simple_trenchleft1, pf_simple_trenchright1]:
            group.is_gone()

def event_is_over():
    held = false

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
    sc_makes_room.wake()

script sc_cloud_d_dropship_encounter():
    sleep_until_timeout(cloud_d_dropship_encounter.reached(), 20)  # open value, ours
    sleep_until(not held and (cloud_d_dropship_encounter.reached() or out <= 24))
    out = out + 2
    cloud_d_dropship_encounter.start()
    while true:
        sleep_until(not held and cloud_d_dropship_encounter.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (cloud_d_dropship_encounter.reached() or out <= 24))
        out = out + 2
        cloud_d_dropship_encounter.start()

script sc_pf_cloud_dunes_vex():
    sleep_until_timeout(pf_cloud_dunes_vex.reached(), 35)  # open value, ours
    sleep_until(not held and (pf_cloud_dunes_vex.reached() or out <= 17))
    out = out + 9
    pf_cloud_dunes_vex.start()
    while true:
        sleep_until(not held and pf_cloud_dunes_vex.back())  # dead 10 s (open value, ours)
        out = out - 9
        sleep_until(not held and (pf_cloud_dunes_vex.reached() or out <= 17))
        out = out + 9
        pf_cloud_dunes_vex.start()

script sc_pf_cloud_pressure_a():
    sleep_until_timeout(pf_cloud_pressure_a.reached(), 50)  # open value, ours
    sleep_until(not held and (pf_cloud_pressure_a.reached() or out <= 24))
    out = out + 2
    pf_cloud_pressure_a.start()
    while true:
        sleep_until(not held and pf_cloud_pressure_a.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (pf_cloud_pressure_a.reached() or out <= 24))
        out = out + 2
        pf_cloud_pressure_a.start()

script sc_pf_cloud_pressure_b():
    sleep_until_timeout(pf_cloud_pressure_b.reached(), 65)  # open value, ours
    sleep_until(not held and (pf_cloud_pressure_b.reached() or out <= 24))
    out = out + 2
    pf_cloud_pressure_b.start()
    while true:
        sleep_until(not held and pf_cloud_pressure_b.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (pf_cloud_pressure_b.reached() or out <= 24))
        out = out + 2
        pf_cloud_pressure_b.start()

script sc_pf_cloud_pressure_c():
    sleep_until_timeout(pf_cloud_pressure_c.reached(), 80)  # open value, ours
    sleep_until(not held and (pf_cloud_pressure_c.reached() or out <= 24))
    out = out + 2
    pf_cloud_pressure_c.start()
    while true:
        sleep_until(not held and pf_cloud_pressure_c.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (pf_cloud_pressure_c.reached() or out <= 24))
        out = out + 2
        pf_cloud_pressure_c.start()

script sc_pf_dropship_cmd_a():
    sleep_until_timeout(pf_dropship_cmd_a.reached(), 95)  # open value, ours
    sleep_until(not held and (pf_dropship_cmd_a.reached() or out <= 21))
    out = out + 5
    pf_dropship_cmd_a.start()
    while true:
        sleep_until(not held and pf_dropship_cmd_a.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (pf_dropship_cmd_a.reached() or out <= 21))
        out = out + 5
        pf_dropship_cmd_a.start()

script sc_pf_dropship_cmd_c():
    sleep_until_timeout(pf_dropship_cmd_c.reached(), 110)  # open value, ours
    sleep_until(not held and (pf_dropship_cmd_c.reached() or out <= 21))
    out = out + 5
    pf_dropship_cmd_c.start()
    while true:
        sleep_until(not held and pf_dropship_cmd_c.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (pf_dropship_cmd_c.reached() or out <= 21))
        out = out + 5
        pf_dropship_cmd_c.start()

script sc_pf_dropship_dunes_cabal():
    sleep_until_timeout(pf_dropship_dunes_cabal.reached(), 125)  # open value, ours
    sleep_until(not held and (pf_dropship_dunes_cabal.reached() or out <= 17))
    out = out + 9
    pf_dropship_dunes_cabal.start()
    while true:
        sleep_until(not held and pf_dropship_dunes_cabal.back())  # dead 10 s (open value, ours)
        out = out - 9
        sleep_until(not held and (pf_dropship_dunes_cabal.reached() or out <= 17))
        out = out + 9
        pf_dropship_dunes_cabal.start()

script sc_pf_dropship_trenchmid():
    sleep_until_timeout(pf_dropship_trenchmid.reached(), 140)  # open value, ours
    sleep_until(not held and (pf_dropship_trenchmid.reached() or out <= 16))
    out = out + 10
    pf_dropship_trenchmid.start()
    while true:
        sleep_until(not held and pf_dropship_trenchmid.back())  # dead 10 s (open value, ours)
        out = out - 10
        sleep_until(not held and (pf_dropship_trenchmid.reached() or out <= 16))
        out = out + 10
        pf_dropship_trenchmid.start()

script sc_pf_simple_cmd_b():
    later = out > 21 or held
    sleep_until(not held and (pf_simple_cmd_b.reached() or out <= 21))
    out = out + 5
    pf_simple_cmd_b.start(later)
    while true:
        sleep_until(not held and pf_simple_cmd_b.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (pf_simple_cmd_b.reached() or out <= 21))
        out = out + 5
        pf_simple_cmd_b.start(true)

script sc_pf_simple_gate_bridge():
    later = out > 23 or held
    sleep_until(not held and (pf_simple_gate_bridge.reached() or out <= 23))
    out = out + 3
    pf_simple_gate_bridge.start(later)
    while true:
        sleep_until(not held and pf_simple_gate_bridge.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (pf_simple_gate_bridge.reached() or out <= 23))
        out = out + 3
        pf_simple_gate_bridge.start(true)

script sc_pf_simple_gate_low():
    later = out > 21 or held
    sleep_until(not held and (pf_simple_gate_low.reached() or out <= 21))
    out = out + 5
    pf_simple_gate_low.start(later)
    while true:
        sleep_until(not held and pf_simple_gate_low.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (pf_simple_gate_low.reached() or out <= 21))
        out = out + 5
        pf_simple_gate_low.start(true)

script sc_pf_simple_trenchleft1():
    later = out > 16 or held
    sleep_until(not held and (pf_simple_trenchleft1.reached() or out <= 16))
    out = out + 10
    pf_simple_trenchleft1.start(later)
    while true:
        sleep_until(not held and pf_simple_trenchleft1.back())  # dead 10 s (open value, ours)
        out = out - 10
        sleep_until(not held and (pf_simple_trenchleft1.reached() or out <= 16))
        out = out + 10
        pf_simple_trenchleft1.start(true)

script sc_pf_simple_trenchright1():
    later = out > 16 or held
    sleep_until(not held and (pf_simple_trenchright1.reached() or out <= 16))
    out = out + 10
    pf_simple_trenchright1.start(later)
    while true:
        sleep_until(not held and pf_simple_trenchright1.back())  # dead 10 s (open value, ours)
        out = out - 10
        sleep_until(not held and (pf_simple_trenchright1.reached() or out <= 16))
        out = out + 10
        pf_simple_trenchright1.start(true)

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    o_vex_block_network_a.snap_device_position(1)
    o_vex_block_network_a.create()

@startup()
script sc_area():
    make_area()
