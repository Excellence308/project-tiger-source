# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_mars\ambient_mars\bundle_4b13d95c.es
#
# Mars, slice set 48: ambient bundle 0x4b13d95c, 12 groups, 15 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0x4b13d95c)
ambient_mars_group_1 pf_encounter_dropship_bunker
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

script sc_pf_encounter_dropship_bunker():
    sleep_until_timeout(pf_encounter_dropship_bunker.reached(), 20)  # open value, ours
    pf_encounter_dropship_bunker.start()
    while true:
        sleep_until(pf_encounter_dropship_bunker.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_encounter_dropship_bunker.start()

script sc_pf_encounter_simple_crossroad():
    sleep_until_timeout(pf_encounter_simple_crossroad.reached(), 20)  # open value, ours
    pf_encounter_simple_crossroad.start()
    while true:
        sleep_until(pf_encounter_simple_crossroad.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_encounter_simple_crossroad.start()

script sc_pf_encounter_simple_deck_a():
    sleep_until_timeout(pf_encounter_simple_deck_a.reached(), 20)  # open value, ours
    pf_encounter_simple_deck_a.start()
    while true:
        sleep_until(pf_encounter_simple_deck_a.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_encounter_simple_deck_a.start()

script sc_pf_encounter_simple_deck_b():
    sleep_until_timeout(pf_encounter_simple_deck_b.reached(), 20)  # open value, ours
    pf_encounter_simple_deck_b.start()
    while true:
        sleep_until(pf_encounter_simple_deck_b.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_encounter_simple_deck_b.start()

script sc_pf_encounter_simple_overlook():
    sleep_until_timeout(pf_encounter_simple_overlook.reached(), 20)  # open value, ours
    pf_encounter_simple_overlook.start()
    while true:
        sleep_until(pf_encounter_simple_overlook.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_encounter_simple_overlook.start()

script sc_pf_encounter_simple_path():
    sleep_until_timeout(pf_encounter_simple_path.reached(), 20)  # open value, ours
    pf_encounter_simple_path.start()
    while true:
        sleep_until(pf_encounter_simple_path.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_encounter_simple_path.start()

script sc_pf_encounter_simple_perch():
    sleep_until_timeout(pf_encounter_simple_perch.reached(), 20)  # open value, ours
    pf_encounter_simple_perch.start()
    while true:
        sleep_until(pf_encounter_simple_perch.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_encounter_simple_perch.start()

script sc_pf_encounter_simple_pit():
    sleep_until_timeout(pf_encounter_simple_pit.reached(), 20)  # open value, ours
    pf_encounter_simple_pit.start()
    while true:
        sleep_until(pf_encounter_simple_pit.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_encounter_simple_pit.start()

script sc_pf_encounter_simple_roof():
    sleep_until_timeout(pf_encounter_simple_roof.reached(), 20)  # open value, ours
    pf_encounter_simple_roof.start()
    while true:
        sleep_until(pf_encounter_simple_roof.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_encounter_simple_roof.start()

script sc_pf_encounter_simple_skybridge():
    sleep_until_timeout(pf_encounter_simple_skybridge.reached(), 20)  # open value, ours
    pf_encounter_simple_skybridge.start()
    while true:
        sleep_until(pf_encounter_simple_skybridge.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_encounter_simple_skybridge.start()

script sc_pf_encounter_simple_tower_anchor():
    sleep_until_timeout(pf_encounter_simple_tower_anchor.reached(), 20)  # open value, ours
    pf_encounter_simple_tower_anchor.start()
    while true:
        sleep_until(pf_encounter_simple_tower_anchor.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_encounter_simple_tower_anchor.start()

script sc_pf_encounter_simple_tower_support():
    sleep_until_timeout(pf_encounter_simple_tower_support.reached(), 20)  # open value, ours
    pf_encounter_simple_tower_support.start()
    while true:
        sleep_until(pf_encounter_simple_tower_support.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        pf_encounter_simple_tower_support.start()
