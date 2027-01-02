# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_mars\ambient_mars\bundle_4b13d95c.es
#
# Mars, slice set 48: ambient bundle 0x4b13d95c, 12 groups, 15 squads, 2 patrol beacons. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# placed as the area loads (a transport comes on a player or after 20 s), and back at its later
# places once the whole group has been dead 10 s, also with a player near. Open: both numbers. Not
# Bungie's script. The beacons are there from the start, as the original's were in recorded
# missions of these areas (act_mars_m01_valley). They are the posts alone: what a player uses at
# one is the patrol's own (patrol_*).

@activity_bundle(0x4b13d95c)
ambient_mars_group_1_harvester_2_3 pf_encounter_dropship_bunker
ambient_mars_group_2 pf_encounter_simple_crossroad
ambient_mars_group_1 pf_encounter_simple_deck_a
ambient_mars_group_1 pf_encounter_simple_deck_b
ambient_mars_group_1 pf_encounter_simple_overlook
ambient_mars_group_1 pf_encounter_simple_path
ambient_mars_group_1 pf_encounter_simple_perch
ambient_mars_group_1 pf_encounter_simple_pit
ambient_mars_group_2 pf_encounter_simple_roof
ambient_mars_group_2 pf_encounter_simple_skybridge
ambient_mars_group_1 pf_encounter_simple_tower_anchor
ambient_mars_group_1 pf_encounter_simple_tower_support
static_array<object, 2> patrol_beacons

@startup()
script sc_patrol_beacons():
    patrol_beacons[0].create()
    patrol_beacons[1].create()
int out = 0  # enemies of the groups that stand: no more than 26, but for a group with a player near (Project Golden Age's number)
bool held = false  # a public event is on: nobody comes back before it is over
bool making_room = false

# A public event is about to start here (its bundle's script). The game has 40 enemies out at a time in an area (seen in the game), and
# the groups ask for more than that between them: the event's would wait until one of the others falls. So the groups with a
# player near them stay, and of the rest as many as make 5 squads; the others go, and come back after it.
def make_room():
    held = true
    groups = [pf_encounter_dropship_bunker, pf_encounter_simple_crossroad, pf_encounter_simple_deck_a, pf_encounter_simple_deck_b, pf_encounter_simple_overlook, pf_encounter_simple_path, pf_encounter_simple_perch, pf_encounter_simple_pit, pf_encounter_simple_roof, pf_encounter_simple_skybridge, pf_encounter_simple_tower_anchor, pf_encounter_simple_tower_support]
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
        for group in [pf_encounter_dropship_bunker, pf_encounter_simple_crossroad, pf_encounter_simple_deck_a, pf_encounter_simple_deck_b, pf_encounter_simple_overlook, pf_encounter_simple_path, pf_encounter_simple_perch, pf_encounter_simple_pit, pf_encounter_simple_roof, pf_encounter_simple_skybridge, pf_encounter_simple_tower_anchor, pf_encounter_simple_tower_support]:
            group.is_gone()

def event_is_over():
    held = false

@startup()
script sc_ambient():
    pf_encounter_dropship_bunker.arm()
    pf_encounter_simple_crossroad.arm()
    pf_encounter_simple_deck_a.arm()
    pf_encounter_simple_deck_b.arm()
    pf_encounter_simple_overlook.arm()
    pf_encounter_simple_path.arm()
    pf_encounter_simple_perch.arm()
    pf_encounter_simple_pit.arm()
    pf_encounter_simple_roof.arm()
    pf_encounter_simple_skybridge.arm()
    pf_encounter_simple_tower_anchor.arm()
    pf_encounter_simple_tower_support.arm()
    sc_pf_encounter_dropship_bunker.wake()
    sc_pf_encounter_simple_crossroad.wake()
    sc_pf_encounter_simple_deck_a.wake()
    sc_pf_encounter_simple_deck_b.wake()
    sc_pf_encounter_simple_overlook.wake()
    sc_pf_encounter_simple_path.wake()
    sc_pf_encounter_simple_perch.wake()
    sc_pf_encounter_simple_pit.wake()
    sc_pf_encounter_simple_roof.wake()
    sc_pf_encounter_simple_skybridge.wake()
    sc_pf_encounter_simple_tower_anchor.wake()
    sc_pf_encounter_simple_tower_support.wake()
    sc_makes_room.wake()

script sc_pf_encounter_dropship_bunker():
    sleep_until_timeout(pf_encounter_dropship_bunker.reached(), 20)  # open value, ours
    sleep_until(not held and (pf_encounter_dropship_bunker.reached() or out <= 21))
    out = out + 5
    pf_encounter_dropship_bunker.start()
    while true:
        sleep_until(not held and pf_encounter_dropship_bunker.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (pf_encounter_dropship_bunker.reached() or out <= 21))
        out = out + 5
        pf_encounter_dropship_bunker.start()

script sc_pf_encounter_simple_crossroad():
    later = out > 21 or held
    sleep_until(not held and (pf_encounter_simple_crossroad.reached() or out <= 21))
    out = out + 5
    pf_encounter_simple_crossroad.start(later)
    while true:
        sleep_until(not held and pf_encounter_simple_crossroad.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (pf_encounter_simple_crossroad.reached() or out <= 21))
        out = out + 5
        pf_encounter_simple_crossroad.start(true)

script sc_pf_encounter_simple_deck_a():
    later = out > 21 or held
    sleep_until(not held and (pf_encounter_simple_deck_a.reached() or out <= 21))
    out = out + 5
    pf_encounter_simple_deck_a.start(later)
    while true:
        sleep_until(not held and pf_encounter_simple_deck_a.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (pf_encounter_simple_deck_a.reached() or out <= 21))
        out = out + 5
        pf_encounter_simple_deck_a.start(true)

script sc_pf_encounter_simple_deck_b():
    later = out > 22 or held
    sleep_until(not held and (pf_encounter_simple_deck_b.reached() or out <= 22))
    out = out + 4
    pf_encounter_simple_deck_b.start(later)
    while true:
        sleep_until(not held and pf_encounter_simple_deck_b.back())  # dead 10 s (open value, ours)
        out = out - 4
        sleep_until(not held and (pf_encounter_simple_deck_b.reached() or out <= 22))
        out = out + 4
        pf_encounter_simple_deck_b.start(true)

script sc_pf_encounter_simple_overlook():
    later = out > 24 or held
    sleep_until(not held and (pf_encounter_simple_overlook.reached() or out <= 24))
    out = out + 2
    pf_encounter_simple_overlook.start(later)
    while true:
        sleep_until(not held and pf_encounter_simple_overlook.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (pf_encounter_simple_overlook.reached() or out <= 24))
        out = out + 2
        pf_encounter_simple_overlook.start(true)

script sc_pf_encounter_simple_path():
    later = out > 23 or held
    sleep_until(not held and (pf_encounter_simple_path.reached() or out <= 23))
    out = out + 3
    pf_encounter_simple_path.start(later)
    while true:
        sleep_until(not held and pf_encounter_simple_path.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (pf_encounter_simple_path.reached() or out <= 23))
        out = out + 3
        pf_encounter_simple_path.start(true)

script sc_pf_encounter_simple_perch():
    later = out > 21 or held
    sleep_until(not held and (pf_encounter_simple_perch.reached() or out <= 21))
    out = out + 5
    pf_encounter_simple_perch.start(later)
    while true:
        sleep_until(not held and pf_encounter_simple_perch.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (pf_encounter_simple_perch.reached() or out <= 21))
        out = out + 5
        pf_encounter_simple_perch.start(true)

script sc_pf_encounter_simple_pit():
    later = out > 23 or held
    sleep_until(not held and (pf_encounter_simple_pit.reached() or out <= 23))
    out = out + 3
    pf_encounter_simple_pit.start(later)
    while true:
        sleep_until(not held and pf_encounter_simple_pit.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (pf_encounter_simple_pit.reached() or out <= 23))
        out = out + 3
        pf_encounter_simple_pit.start(true)

script sc_pf_encounter_simple_roof():
    later = out > 21 or held
    sleep_until(not held and (pf_encounter_simple_roof.reached() or out <= 21))
    out = out + 5
    pf_encounter_simple_roof.start(later)
    while true:
        sleep_until(not held and pf_encounter_simple_roof.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (pf_encounter_simple_roof.reached() or out <= 21))
        out = out + 5
        pf_encounter_simple_roof.start(true)

script sc_pf_encounter_simple_skybridge():
    later = out > 20 or held
    sleep_until(not held and (pf_encounter_simple_skybridge.reached() or out <= 20))
    out = out + 6
    pf_encounter_simple_skybridge.start(later)
    while true:
        sleep_until(not held and pf_encounter_simple_skybridge.back())  # dead 10 s (open value, ours)
        out = out - 6
        sleep_until(not held and (pf_encounter_simple_skybridge.reached() or out <= 20))
        out = out + 6
        pf_encounter_simple_skybridge.start(true)

script sc_pf_encounter_simple_tower_anchor():
    later = out > 21 or held
    sleep_until(not held and (pf_encounter_simple_tower_anchor.reached() or out <= 21))
    out = out + 5
    pf_encounter_simple_tower_anchor.start(later)
    while true:
        sleep_until(not held and pf_encounter_simple_tower_anchor.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (pf_encounter_simple_tower_anchor.reached() or out <= 21))
        out = out + 5
        pf_encounter_simple_tower_anchor.start(true)

script sc_pf_encounter_simple_tower_support():
    later = out > 24 or held
    sleep_until(not held and (pf_encounter_simple_tower_support.reached() or out <= 24))
    out = out + 2
    pf_encounter_simple_tower_support.start(later)
    while true:
        sleep_until(not held and pf_encounter_simple_tower_support.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (pf_encounter_simple_tower_support.reached() or out <= 24))
        out = out + 2
        pf_encounter_simple_tower_support.start(true)
