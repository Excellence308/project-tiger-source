# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_moon\ambient_moon\bundle_c91e47bb.es
#
# The Moon, slice set 8: ambient bundle 0xc91e47bb, 12 groups, 13 squads, 3 patrol beacons.
# Generated (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad
# counts. Inferred from the row names: a group's squads take its objective and its monitor opens
# it. Ours: placed as the area loads (a transport comes on a player or after 20 s), and back at
# its later places once the whole group has been dead 10 s, also with a player near. Open: both
# numbers. Not Bungie's script. The beacons are there from the start, as the original's were in
# recorded missions of these areas (act_mars_m01_valley). They are the posts alone: what a player
# uses at one is the patrol's own (patrol_*).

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
static_array<object, 3> patrol_beacons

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
    groups = [pf_simple_accel_hco, pf_simple_crater_ridge, pf_simple_int_back_a, pf_simple_int_back_b, pf_simple_int_front, pf_simple_loiter_left, pf_simple_loiter_right, pf_simple_loiter_stealth, pf_simple_north_dome_a, pf_simple_north_ridge, pf_simple_west, pf_simple_wisdom_bouncers]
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
        for group in [pf_simple_accel_hco, pf_simple_crater_ridge, pf_simple_int_back_a, pf_simple_int_back_b, pf_simple_int_front, pf_simple_loiter_left, pf_simple_loiter_right, pf_simple_loiter_stealth, pf_simple_north_dome_a, pf_simple_north_ridge, pf_simple_west, pf_simple_wisdom_bouncers]:
            group.is_gone()

def event_is_over():
    held = false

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
    sc_makes_room.wake()

script sc_pf_simple_accel_hco():
    later = out > 18 or held
    sleep_until(not held and (pf_simple_accel_hco.reached() or out <= 18))
    out = out + 8
    pf_simple_accel_hco.start(later)
    while true:
        sleep_until(not held and pf_simple_accel_hco.back())  # dead 10 s (open value, ours)
        out = out - 8
        sleep_until(not held and (pf_simple_accel_hco.reached() or out <= 18))
        out = out + 8
        pf_simple_accel_hco.start(true)

script sc_pf_simple_crater_ridge():
    later = out > 18 or held
    sleep_until(not held and (pf_simple_crater_ridge.reached() or out <= 18))
    out = out + 8
    pf_simple_crater_ridge.start(later)
    while true:
        sleep_until(not held and pf_simple_crater_ridge.back())  # dead 10 s (open value, ours)
        out = out - 8
        sleep_until(not held and (pf_simple_crater_ridge.reached() or out <= 18))
        out = out + 8
        pf_simple_crater_ridge.start(true)

script sc_pf_simple_int_back_a():
    later = out > 16 or held
    sleep_until(not held and (pf_simple_int_back_a.reached() or out <= 16))
    out = out + 10
    pf_simple_int_back_a.start(later)
    while true:
        sleep_until(not held and pf_simple_int_back_a.back())  # dead 10 s (open value, ours)
        out = out - 10
        sleep_until(not held and (pf_simple_int_back_a.reached() or out <= 16))
        out = out + 10
        pf_simple_int_back_a.start(true)

script sc_pf_simple_int_back_b():
    later = out > 17 or held
    sleep_until(not held and (pf_simple_int_back_b.reached() or out <= 17))
    out = out + 9
    pf_simple_int_back_b.start(later)
    while true:
        sleep_until(not held and pf_simple_int_back_b.back())  # dead 10 s (open value, ours)
        out = out - 9
        sleep_until(not held and (pf_simple_int_back_b.reached() or out <= 17))
        out = out + 9
        pf_simple_int_back_b.start(true)

script sc_pf_simple_int_front():
    later = out > 13 or held
    sleep_until(not held and (pf_simple_int_front.reached() or out <= 13))
    out = out + 13
    pf_simple_int_front.start(later)
    while true:
        sleep_until(not held and pf_simple_int_front.back())  # dead 10 s (open value, ours)
        out = out - 13
        sleep_until(not held and (pf_simple_int_front.reached() or out <= 13))
        out = out + 13
        pf_simple_int_front.start(true)

script sc_pf_simple_loiter_left():
    later = out > 20 or held
    sleep_until(not held and (pf_simple_loiter_left.reached() or out <= 20))
    out = out + 6
    pf_simple_loiter_left.start(later)
    while true:
        sleep_until(not held and pf_simple_loiter_left.back())  # dead 10 s (open value, ours)
        out = out - 6
        sleep_until(not held and (pf_simple_loiter_left.reached() or out <= 20))
        out = out + 6
        pf_simple_loiter_left.start(true)

script sc_pf_simple_loiter_right():
    later = out > 20 or held
    sleep_until(not held and (pf_simple_loiter_right.reached() or out <= 20))
    out = out + 6
    pf_simple_loiter_right.start(later)
    while true:
        sleep_until(not held and pf_simple_loiter_right.back())  # dead 10 s (open value, ours)
        out = out - 6
        sleep_until(not held and (pf_simple_loiter_right.reached() or out <= 20))
        out = out + 6
        pf_simple_loiter_right.start(true)

script sc_pf_simple_loiter_stealth():
    later = out > 21 or held
    sleep_until(not held and (pf_simple_loiter_stealth.reached() or out <= 21))
    out = out + 5
    pf_simple_loiter_stealth.start(later)
    while true:
        sleep_until(not held and pf_simple_loiter_stealth.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (pf_simple_loiter_stealth.reached() or out <= 21))
        out = out + 5
        pf_simple_loiter_stealth.start(true)

script sc_pf_simple_north_dome_a():
    later = out > 17 or held
    sleep_until(not held and (pf_simple_north_dome_a.reached() or out <= 17))
    out = out + 9
    pf_simple_north_dome_a.start(later)
    while true:
        sleep_until(not held and pf_simple_north_dome_a.back())  # dead 10 s (open value, ours)
        out = out - 9
        sleep_until(not held and (pf_simple_north_dome_a.reached() or out <= 17))
        out = out + 9
        pf_simple_north_dome_a.start(true)

script sc_pf_simple_north_ridge():
    later = out > 18 or held
    sleep_until(not held and (pf_simple_north_ridge.reached() or out <= 18))
    out = out + 8
    pf_simple_north_ridge.start(later)
    while true:
        sleep_until(not held and pf_simple_north_ridge.back())  # dead 10 s (open value, ours)
        out = out - 8
        sleep_until(not held and (pf_simple_north_ridge.reached() or out <= 18))
        out = out + 8
        pf_simple_north_ridge.start(true)

script sc_pf_simple_west():
    later = out > 21 or held
    sleep_until(not held and (pf_simple_west.reached() or out <= 21))
    out = out + 5
    pf_simple_west.start(later)
    while true:
        sleep_until(not held and pf_simple_west.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (pf_simple_west.reached() or out <= 21))
        out = out + 5
        pf_simple_west.start(true)

script sc_pf_simple_wisdom_bouncers():
    later = out > 24 or held
    sleep_until(not held and (pf_simple_wisdom_bouncers.reached() or out <= 24))
    out = out + 2
    pf_simple_wisdom_bouncers.start(later)
    while true:
        sleep_until(not held and pf_simple_wisdom_bouncers.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (pf_simple_wisdom_bouncers.reached() or out <= 24))
        out = out + 2
        pf_simple_wisdom_bouncers.start(true)
