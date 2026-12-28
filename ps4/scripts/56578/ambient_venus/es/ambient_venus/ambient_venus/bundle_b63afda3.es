# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_venus\ambient_venus\bundle_b63afda3.es
#
# Venus, slice set 72: ambient bundle 0xb63afda3, 6 groups, 8 squads, 2 patrol beacons. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.
# The beacons are there from the start, as the original's were in recorded missions of these areas
# (act_mars_m01_valley). They are the posts alone: what a player uses at one is the patrol's own
# (patrol_*).

@activity_bundle(0xb63afda3)
ambient_venus_group_1 simple_btm_ramp
ambient_venus_group_1 simple_entrance
ambient_venus_group_1 simple_pocket
ambient_venus_group_1 simple_tank_inf
ambient_venus_group_2 simple_thieves
ambient_venus_group_2 simple_thieves_hold
static_array<object, 2> patrol_beacons

@startup()
script sc_patrol_beacons():
    patrol_beacons[0].create()
    patrol_beacons[1].create()
bool held = false  # a public event is on: nobody comes back before it is over
bool making_room = false

# A public event is about to start here (its bundle's script). The game has 40 enemies out at a time in an area (seen in the game), and
# the groups ask for more than that between them: the event's would wait until one of the others falls. So the groups with a
# player near them stay, and of the rest as many as make 5 squads; the others go, and come back after it.
def make_room():
    held = true
    groups = [simple_btm_ramp, simple_entrance, simple_pocket, simple_tank_inf, simple_thieves, simple_thieves_hold]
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
        for group in [simple_btm_ramp, simple_entrance, simple_pocket, simple_tank_inf, simple_thieves, simple_thieves_hold]:
            group.is_gone()

def event_is_over():
    held = false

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
    sc_makes_room.wake()

script sc_simple_btm_ramp():
    sleep_until_timeout(simple_btm_ramp.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    simple_btm_ramp.start()
    while true:
        sleep_until(not held and simple_btm_ramp.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_btm_ramp.start()

script sc_simple_entrance():
    sleep_until_timeout(simple_entrance.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    simple_entrance.start()
    while true:
        sleep_until(not held and simple_entrance.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_entrance.start()

script sc_simple_pocket():
    sleep_until_timeout(simple_pocket.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    simple_pocket.start()
    while true:
        sleep_until(not held and simple_pocket.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_pocket.start()

script sc_simple_tank_inf():
    sleep_until_timeout(simple_tank_inf.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    simple_tank_inf.start()
    while true:
        sleep_until(not held and simple_tank_inf.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_tank_inf.start()

script sc_simple_thieves():
    sleep_until_timeout(simple_thieves.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    simple_thieves.start()
    while true:
        sleep_until(not held and simple_thieves.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_thieves.start()

script sc_simple_thieves_hold():
    sleep_until_timeout(simple_thieves_hold.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    simple_thieves_hold.start()
    while true:
        sleep_until(not held and simple_thieves_hold.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        simple_thieves_hold.start()
