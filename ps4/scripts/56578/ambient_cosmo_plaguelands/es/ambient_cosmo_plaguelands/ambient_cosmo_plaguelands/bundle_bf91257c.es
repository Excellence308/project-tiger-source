# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo_plaguelands\ambient_cosmo_plaguelands\bundle_bf91257c.es
#
# The Plaguelands, slice set 8: ambient bundle 0xbf91257c, 5 groups, 9 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# placed as the area loads (a transport comes on a player or after 20 s), and back at its later
# places once the whole group has been dead 10 s, also with a player near. Open: both numbers. Not
# Bungie's script.

@activity_bundle(0xbf91257c)
ambient_cosmo_plaguelands_group_3 sp_fa_dropship
ambient_cosmo_plaguelands_group_2 sp_fa_lookout_a
ambient_cosmo_plaguelands_group_1 sp_fa_lookout_b
ambient_cosmo_plaguelands_group_1 sp_fa_shack_a
ambient_cosmo_plaguelands_group_2 sp_fa_tube_a
bool held = false  # a public event is on: nobody comes back before it is over
bool making_room = false

# A public event is about to start here (its bundle's script). The game has 40 enemies out at a time in an area (seen in the game), and
# the groups ask for more than that between them: the event's would wait until one of the others falls. So the groups with a
# player near them stay, and of the rest as many as make 5 squads; the others go, and come back after it.
def make_room():
    held = true
    groups = [sp_fa_dropship, sp_fa_lookout_a, sp_fa_lookout_b, sp_fa_shack_a, sp_fa_tube_a]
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
        for group in [sp_fa_dropship, sp_fa_lookout_a, sp_fa_lookout_b, sp_fa_shack_a, sp_fa_tube_a]:
            group.is_gone()

def event_is_over():
    held = false

@startup()
script sc_ambient():
    sp_fa_dropship.arm()
    sp_fa_lookout_a.arm()
    sp_fa_lookout_b.arm()
    sp_fa_shack_a.arm()
    sp_fa_tube_a.arm()
    sc_sp_fa_dropship.wake()
    sc_sp_fa_lookout_a.wake()
    sc_sp_fa_lookout_b.wake()
    sc_sp_fa_shack_a.wake()
    sc_sp_fa_tube_a.wake()
    sc_makes_room.wake()

script sc_sp_fa_dropship():
    later = held
    if held:
        sleep_until(not held)
    sp_fa_dropship.start(later)
    while true:
        sleep_until(not held and sp_fa_dropship.back())  # dead 10 s (open value, ours)
        sp_fa_dropship.start(true)

script sc_sp_fa_lookout_a():
    later = held
    if held:
        sleep_until(not held)
    sp_fa_lookout_a.start(later)
    while true:
        sleep_until(not held and sp_fa_lookout_a.back())  # dead 10 s (open value, ours)
        sp_fa_lookout_a.start(true)

script sc_sp_fa_lookout_b():
    later = held
    if held:
        sleep_until(not held)
    sp_fa_lookout_b.start(later)
    while true:
        sleep_until(not held and sp_fa_lookout_b.back())  # dead 10 s (open value, ours)
        sp_fa_lookout_b.start(true)

script sc_sp_fa_shack_a():
    later = held
    if held:
        sleep_until(not held)
    sp_fa_shack_a.start(later)
    while true:
        sleep_until(not held and sp_fa_shack_a.back())  # dead 10 s (open value, ours)
        sp_fa_shack_a.start(true)

script sc_sp_fa_tube_a():
    later = held
    if held:
        sleep_until(not held)
    sp_fa_tube_a.start(later)
    while true:
        sleep_until(not held and sp_fa_tube_a.back())  # dead 10 s (open value, ours)
        sp_fa_tube_a.start(true)
