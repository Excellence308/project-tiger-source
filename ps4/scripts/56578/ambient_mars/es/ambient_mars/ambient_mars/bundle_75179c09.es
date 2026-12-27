# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_mars\ambient_mars\bundle_75179c09.es
#
# Mars, slice set 144: ambient bundle 0x75179c09, 9 groups, 18 squads, 3 patrol beacons. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.
# The beacons are there from the start, as the original's were in recorded missions of these areas
# (act_mars_m01_valley). They are the posts alone: what a player uses at one is the patrol's own
# (patrol_*).

@activity_bundle(0x75179c09)
ambient_mars_group_2 sp_encounter_simple_base_rear
ambient_mars_group_2 sp_encounter_simple_base_trench
ambient_mars_group_2 sp_encounter_simple_central
ambient_mars_group_2 sp_encounter_simple_crater_flat
ambient_mars_group_2 sp_encounter_simple_crater_outpost
ambient_mars_group_2 sp_encounter_simple_dune
ambient_mars_group_2 sp_encounter_simple_s_bunker_wave1
ambient_mars_group_2 sp_encounter_simple_s_bunker_wave2
ambient_mars_group_2 sp_encounter_simple_vex_lower
static_array<object, 3> patrol_beacons
object o_door

@startup()
script sc_patrol_beacons():
    open_recorded()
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
    groups = [sp_encounter_simple_base_rear, sp_encounter_simple_base_trench, sp_encounter_simple_central, sp_encounter_simple_crater_flat, sp_encounter_simple_crater_outpost, sp_encounter_simple_dune, sp_encounter_simple_s_bunker_wave1, sp_encounter_simple_s_bunker_wave2, sp_encounter_simple_vex_lower]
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
        for group in [sp_encounter_simple_base_rear, sp_encounter_simple_base_trench, sp_encounter_simple_central, sp_encounter_simple_crater_flat, sp_encounter_simple_crater_outpost, sp_encounter_simple_dune, sp_encounter_simple_s_bunker_wave1, sp_encounter_simple_s_bunker_wave2, sp_encounter_simple_vex_lower]:
            group.is_gone()

def event_is_over():
    held = false

@startup()
script sc_ambient():
    sp_encounter_simple_base_rear.arm()
    sp_encounter_simple_base_trench.arm()
    sp_encounter_simple_central.arm()
    sp_encounter_simple_crater_flat.arm()
    sp_encounter_simple_crater_outpost.arm()
    sp_encounter_simple_dune.arm()
    sp_encounter_simple_s_bunker_wave1.arm()
    sp_encounter_simple_s_bunker_wave2.arm()
    sp_encounter_simple_vex_lower.arm()
    sc_sp_encounter_simple_base_rear.wake()
    sc_sp_encounter_simple_base_trench.wake()
    sc_sp_encounter_simple_central.wake()
    sc_sp_encounter_simple_crater_flat.wake()
    sc_sp_encounter_simple_crater_outpost.wake()
    sc_sp_encounter_simple_dune.wake()
    sc_sp_encounter_simple_s_bunker_wave1.wake()
    sc_sp_encounter_simple_s_bunker_wave2.wake()
    sc_sp_encounter_simple_vex_lower.wake()
    sc_makes_room.wake()

script sc_sp_encounter_simple_base_rear():
    sleep_until_timeout(sp_encounter_simple_base_rear.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    sp_encounter_simple_base_rear.start()
    while true:
        sleep_until(not held and sp_encounter_simple_base_rear.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_encounter_simple_base_rear.start()

script sc_sp_encounter_simple_base_trench():
    sleep_until_timeout(sp_encounter_simple_base_trench.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    sp_encounter_simple_base_trench.start()
    while true:
        sleep_until(not held and sp_encounter_simple_base_trench.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_encounter_simple_base_trench.start()

script sc_sp_encounter_simple_central():
    sleep_until_timeout(sp_encounter_simple_central.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    sp_encounter_simple_central.start()
    while true:
        sleep_until(not held and sp_encounter_simple_central.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_encounter_simple_central.start()

script sc_sp_encounter_simple_crater_flat():
    sleep_until_timeout(sp_encounter_simple_crater_flat.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    sp_encounter_simple_crater_flat.start()
    while true:
        sleep_until(not held and sp_encounter_simple_crater_flat.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_encounter_simple_crater_flat.start()

script sc_sp_encounter_simple_crater_outpost():
    sleep_until_timeout(sp_encounter_simple_crater_outpost.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    sp_encounter_simple_crater_outpost.start()
    while true:
        sleep_until(not held and sp_encounter_simple_crater_outpost.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_encounter_simple_crater_outpost.start()

script sc_sp_encounter_simple_dune():
    sleep_until_timeout(sp_encounter_simple_dune.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    sp_encounter_simple_dune.start()
    while true:
        sleep_until(not held and sp_encounter_simple_dune.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_encounter_simple_dune.start()

script sc_sp_encounter_simple_s_bunker_wave1():
    sleep_until_timeout(sp_encounter_simple_s_bunker_wave1.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    sp_encounter_simple_s_bunker_wave1.start()
    while true:
        sleep_until(not held and sp_encounter_simple_s_bunker_wave1.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_encounter_simple_s_bunker_wave1.start()

script sc_sp_encounter_simple_s_bunker_wave2():
    sleep_until_timeout(sp_encounter_simple_s_bunker_wave2.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    sp_encounter_simple_s_bunker_wave2.start()
    while true:
        sleep_until(not held and sp_encounter_simple_s_bunker_wave2.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_encounter_simple_s_bunker_wave2.start()

script sc_sp_encounter_simple_vex_lower():
    sleep_until_timeout(sp_encounter_simple_vex_lower.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    sp_encounter_simple_vex_lower.start()
    while true:
        sleep_until(not held and sp_encounter_simple_vex_lower.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_encounter_simple_vex_lower.start()

# recorded opening orders: the rows and that the original opens them are recorded; the moment (this start) is ours
def open_recorded():
    o_door.create()
    o_door.set_device_position(1)
