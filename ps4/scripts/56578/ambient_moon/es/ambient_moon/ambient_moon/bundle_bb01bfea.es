# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_moon\ambient_moon\bundle_bb01bfea.es
#
# The Moon, slice set 16: ambient bundle 0xbb01bfea, 13 groups, 20 squads, 3 patrol beacons.
# Generated (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad
# counts. Inferred from the row names: a group's squads take its objective and its monitor opens
# it. Ours: place on a player or after 20 s, and again once the whole group has been dead 120 s (a
# group with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's
# script. The beacons are there from the start, as the original's were in recorded missions of
# these areas (act_mars_m01_valley). They are the posts alone: what a player uses at one is the
# patrol's own (patrol_*).

@activity_bundle(0xbb01bfea)
ambient_moon_group_1_tomb_ship_place pf_dropship_henge
ambient_moon_group_1_skiff_place pf_dropship_ledge
ambient_moon_group_1_skiff_1_2 pf_dropship_village
ambient_moon_group_2 pf_encounter_simple_henge_wave1_a
ambient_moon_group_2 pf_encounter_simple_henge_wave1_b
ambient_moon_group_2 pf_simple_bridge
ambient_moon_group_2 pf_simple_gate
ambient_moon_group_2 pf_simple_hall_bouncers
ambient_moon_group_2 pf_simple_maw
ambient_moon_group_2 pf_simple_ridge
ambient_moon_group_1 pf_simple_village_anchor_a
ambient_moon_group_1 pf_simple_village_deck_a
ambient_moon_group_1 pf_simple_village_sniper_rear
static_array<object, 3> patrol_beacons

@startup()
script sc_patrol_beacons():
    patrol_beacons[0].create()
    patrol_beacons[1].create()
    patrol_beacons[2].create()
bool held = false  # a public event is on: nobody comes back before it is over
bool making_room = false

# A public event is about to start here (its bundle's script). The game has 40 enemies out at a time in an area (seen in the game), and
# the groups ask for more than that between them: the event's would wait until one of the others falls. So the groups with a
# player near them stay, and of the rest as many as make 5 squads; the others go, and come back after it.
def make_room():
    held = true
    groups = [pf_dropship_henge, pf_dropship_ledge, pf_dropship_village, pf_encounter_simple_henge_wave1_a, pf_encounter_simple_henge_wave1_b, pf_simple_bridge, pf_simple_gate, pf_simple_hall_bouncers, pf_simple_maw, pf_simple_ridge, pf_simple_village_anchor_a, pf_simple_village_deck_a, pf_simple_village_sniper_rear]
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
        for group in [pf_dropship_henge, pf_dropship_ledge, pf_dropship_village, pf_encounter_simple_henge_wave1_a, pf_encounter_simple_henge_wave1_b, pf_simple_bridge, pf_simple_gate, pf_simple_hall_bouncers, pf_simple_maw, pf_simple_ridge, pf_simple_village_anchor_a, pf_simple_village_deck_a, pf_simple_village_sniper_rear]:
            group.is_gone()

def event_is_over():
    held = false

@startup()
script sc_ambient():
    pf_dropship_henge.arm()
    pf_dropship_ledge.arm()
    pf_dropship_village.arm()
    pf_encounter_simple_henge_wave1_a.arm()
    pf_encounter_simple_henge_wave1_b.arm()
    pf_simple_bridge.arm()
    pf_simple_gate.arm()
    pf_simple_hall_bouncers.arm()
    pf_simple_maw.arm()
    pf_simple_ridge.arm()
    pf_simple_village_anchor_a.arm()
    pf_simple_village_deck_a.arm()
    pf_simple_village_sniper_rear.arm()
    sc_pf_dropship_henge.wake()
    sc_pf_dropship_ledge.wake()
    sc_pf_dropship_village.wake()
    sc_pf_encounter_simple_henge_wave1_a.wake()
    sc_pf_encounter_simple_henge_wave1_b.wake()
    sc_pf_simple_bridge.wake()
    sc_pf_simple_gate.wake()
    sc_pf_simple_hall_bouncers.wake()
    sc_pf_simple_maw.wake()
    sc_pf_simple_ridge.wake()
    sc_pf_simple_village_anchor_a.wake()
    sc_pf_simple_village_deck_a.wake()
    sc_pf_simple_village_sniper_rear.wake()
    sc_makes_room.wake()

script sc_pf_dropship_henge():
    sleep_until_timeout(pf_dropship_henge.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    pf_dropship_henge.start()
    while true:
        sleep_until(not held and pf_dropship_henge.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_dropship_henge.start()

script sc_pf_dropship_ledge():
    sleep_until_timeout(pf_dropship_ledge.reached(), 35)  # open value, ours
    if held:
        sleep_until(not held)
    pf_dropship_ledge.start()
    while true:
        sleep_until(not held and pf_dropship_ledge.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_dropship_ledge.start()

script sc_pf_dropship_village():
    sleep_until_timeout(pf_dropship_village.reached(), 50)  # open value, ours
    if held:
        sleep_until(not held)
    pf_dropship_village.start()
    while true:
        sleep_until(not held and pf_dropship_village.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_dropship_village.start()

script sc_pf_encounter_simple_henge_wave1_a():
    sleep_until_timeout(pf_encounter_simple_henge_wave1_a.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    pf_encounter_simple_henge_wave1_a.start()
    while true:
        sleep_until(not held and pf_encounter_simple_henge_wave1_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_encounter_simple_henge_wave1_a.start()

script sc_pf_encounter_simple_henge_wave1_b():
    sleep_until_timeout(pf_encounter_simple_henge_wave1_b.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    pf_encounter_simple_henge_wave1_b.start()
    while true:
        sleep_until(not held and pf_encounter_simple_henge_wave1_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_encounter_simple_henge_wave1_b.start()

script sc_pf_simple_bridge():
    sleep_until_timeout(pf_simple_bridge.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    pf_simple_bridge.start()
    while true:
        sleep_until(not held and pf_simple_bridge.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_bridge.start()

script sc_pf_simple_gate():
    sleep_until_timeout(pf_simple_gate.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    pf_simple_gate.start()
    while true:
        sleep_until(not held and pf_simple_gate.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_gate.start()

script sc_pf_simple_hall_bouncers():
    sleep_until_timeout(pf_simple_hall_bouncers.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    pf_simple_hall_bouncers.start()
    while true:
        sleep_until(not held and pf_simple_hall_bouncers.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_hall_bouncers.start()

script sc_pf_simple_maw():
    sleep_until_timeout(pf_simple_maw.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    pf_simple_maw.start()
    while true:
        sleep_until(not held and pf_simple_maw.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_maw.start()

script sc_pf_simple_ridge():
    sleep_until_timeout(pf_simple_ridge.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    pf_simple_ridge.start()
    while true:
        sleep_until(not held and pf_simple_ridge.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_ridge.start()

script sc_pf_simple_village_anchor_a():
    sleep_until_timeout(pf_simple_village_anchor_a.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    pf_simple_village_anchor_a.start()
    while true:
        sleep_until(not held and pf_simple_village_anchor_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_village_anchor_a.start()

script sc_pf_simple_village_deck_a():
    sleep_until_timeout(pf_simple_village_deck_a.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    pf_simple_village_deck_a.start()
    while true:
        sleep_until(not held and pf_simple_village_deck_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_village_deck_a.start()

script sc_pf_simple_village_sniper_rear():
    sleep_until_timeout(pf_simple_village_sniper_rear.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    pf_simple_village_sniper_rear.start()
    while true:
        sleep_until(not held and pf_simple_village_sniper_rear.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_simple_village_sniper_rear.start()
