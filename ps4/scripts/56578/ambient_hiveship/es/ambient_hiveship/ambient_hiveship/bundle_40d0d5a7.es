# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_hiveship\ambient_hiveship\bundle_40d0d5a7.es
#
# The Dreadnaught, slice set 152: ambient bundle 0x40d0d5a7, 14 groups, 20 squads, 3 patrol
# beacons. Generated (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and
# squad counts. Inferred from the row names: a group's squads take its objective and its monitor
# opens it. Ours: placed as the area loads (a transport comes on a player or after 20 s), and back
# at its later places once the whole group has been dead 10 s, also with a player near. Open: both
# numbers. Not Bungie's script. The beacons are there from the start, as the original's were in
# recorded missions of these areas (act_mars_m01_valley). They are the posts alone: what a player
# uses at one is the patrol's own (patrol_*).

@activity_bundle(0x40d0d5a7)
ambient_hiveship_group_1_unwatched sp_enc_ca_hilltop_l_a
ambient_hiveship_group_1_unwatched sp_enc_ca_hilltop_mid_a
ambient_hiveship_group_1_unwatched sp_enc_ca_hilltop_r_a
ambient_hiveship_group_1_unwatched sp_enc_ca_hilltop_roam_a
ambient_hiveship_group_1_unwatched sp_enc_ca_hilltop_snipe_a
ambient_hiveship_group_1_unwatched sp_enc_ca_hilltop_snipe_b
ambient_hiveship_group_1 sp_enc_ca_pat_a
ambient_hiveship_group_1_unwatched sp_enc_ca_pat_b
ambient_hiveship_group_2 sp_enc_hi_b_ent_a
ambient_hiveship_group_4 sp_enc_hi_guard_a
ambient_hiveship_group_2_unwatched sp_enc_hi_hill_a
ambient_hiveship_group_1_unwatched sp_enc_hi_hill_l_a
ambient_hiveship_group_2_unwatched sp_enc_hi_rampart_a
ambient_hiveship_group_1_unwatched sp_enc_hi_stairs_a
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
    groups = [sp_enc_ca_hilltop_l_a, sp_enc_ca_hilltop_mid_a, sp_enc_ca_hilltop_r_a, sp_enc_ca_hilltop_roam_a, sp_enc_ca_hilltop_snipe_a, sp_enc_ca_hilltop_snipe_b, sp_enc_ca_pat_a, sp_enc_ca_pat_b, sp_enc_hi_b_ent_a, sp_enc_hi_guard_a, sp_enc_hi_hill_a, sp_enc_hi_hill_l_a, sp_enc_hi_rampart_a, sp_enc_hi_stairs_a]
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
        for group in [sp_enc_ca_hilltop_l_a, sp_enc_ca_hilltop_mid_a, sp_enc_ca_hilltop_r_a, sp_enc_ca_hilltop_roam_a, sp_enc_ca_hilltop_snipe_a, sp_enc_ca_hilltop_snipe_b, sp_enc_ca_pat_a, sp_enc_ca_pat_b, sp_enc_hi_b_ent_a, sp_enc_hi_guard_a, sp_enc_hi_hill_a, sp_enc_hi_hill_l_a, sp_enc_hi_rampart_a, sp_enc_hi_stairs_a]:
            group.is_gone()

def event_is_over():
    held = false

@startup()
script sc_ambient():
    sp_enc_ca_hilltop_l_a.arm()
    sp_enc_ca_hilltop_mid_a.arm()
    sp_enc_ca_hilltop_r_a.arm()
    sp_enc_ca_hilltop_roam_a.arm()
    sp_enc_ca_hilltop_snipe_a.arm()
    sp_enc_ca_hilltop_snipe_b.arm()
    sp_enc_ca_pat_a.arm()
    sp_enc_ca_pat_b.arm()
    sp_enc_hi_b_ent_a.arm()
    sp_enc_hi_guard_a.arm()
    sp_enc_hi_hill_a.arm()
    sp_enc_hi_hill_l_a.arm()
    sp_enc_hi_rampart_a.arm()
    sp_enc_hi_stairs_a.arm()
    sc_sp_enc_ca_hilltop_l_a.wake()
    sc_sp_enc_ca_hilltop_mid_a.wake()
    sc_sp_enc_ca_hilltop_r_a.wake()
    sc_sp_enc_ca_hilltop_roam_a.wake()
    sc_sp_enc_ca_hilltop_snipe_a.wake()
    sc_sp_enc_ca_hilltop_snipe_b.wake()
    sc_sp_enc_ca_pat_a.wake()
    sc_sp_enc_ca_pat_b.wake()
    sc_sp_enc_hi_b_ent_a.wake()
    sc_sp_enc_hi_guard_a.wake()
    sc_sp_enc_hi_hill_a.wake()
    sc_sp_enc_hi_hill_l_a.wake()
    sc_sp_enc_hi_rampart_a.wake()
    sc_sp_enc_hi_stairs_a.wake()
    sc_makes_room.wake()

script sc_sp_enc_ca_hilltop_l_a():
    later = out > 25 or held
    sleep_until(not held and (sp_enc_ca_hilltop_l_a.reached() or out <= 25))
    out = out + 1
    sp_enc_ca_hilltop_l_a.start(later)
    while true:
        sleep_until(not held and sp_enc_ca_hilltop_l_a.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (sp_enc_ca_hilltop_l_a.reached() or out <= 25))
        out = out + 1
        sp_enc_ca_hilltop_l_a.start(true)

script sc_sp_enc_ca_hilltop_mid_a():
    later = out > 25 or held
    sleep_until(not held and (sp_enc_ca_hilltop_mid_a.reached() or out <= 25))
    out = out + 1
    sp_enc_ca_hilltop_mid_a.start(later)
    while true:
        sleep_until(not held and sp_enc_ca_hilltop_mid_a.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (sp_enc_ca_hilltop_mid_a.reached() or out <= 25))
        out = out + 1
        sp_enc_ca_hilltop_mid_a.start(true)

script sc_sp_enc_ca_hilltop_r_a():
    later = out > 25 or held
    sleep_until(not held and (sp_enc_ca_hilltop_r_a.reached() or out <= 25))
    out = out + 1
    sp_enc_ca_hilltop_r_a.start(later)
    while true:
        sleep_until(not held and sp_enc_ca_hilltop_r_a.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (sp_enc_ca_hilltop_r_a.reached() or out <= 25))
        out = out + 1
        sp_enc_ca_hilltop_r_a.start(true)

script sc_sp_enc_ca_hilltop_roam_a():
    later = out > 25 or held
    sleep_until(not held and (sp_enc_ca_hilltop_roam_a.reached() or out <= 25))
    out = out + 1
    sp_enc_ca_hilltop_roam_a.start(later)
    while true:
        sleep_until(not held and sp_enc_ca_hilltop_roam_a.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (sp_enc_ca_hilltop_roam_a.reached() or out <= 25))
        out = out + 1
        sp_enc_ca_hilltop_roam_a.start(true)

script sc_sp_enc_ca_hilltop_snipe_a():
    later = out > 25 or held
    sleep_until(not held and (sp_enc_ca_hilltop_snipe_a.reached() or out <= 25))
    out = out + 1
    sp_enc_ca_hilltop_snipe_a.start(later)
    while true:
        sleep_until(not held and sp_enc_ca_hilltop_snipe_a.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (sp_enc_ca_hilltop_snipe_a.reached() or out <= 25))
        out = out + 1
        sp_enc_ca_hilltop_snipe_a.start(true)

script sc_sp_enc_ca_hilltop_snipe_b():
    later = out > 25 or held
    sleep_until(not held and (sp_enc_ca_hilltop_snipe_b.reached() or out <= 25))
    out = out + 1
    sp_enc_ca_hilltop_snipe_b.start(later)
    while true:
        sleep_until(not held and sp_enc_ca_hilltop_snipe_b.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (sp_enc_ca_hilltop_snipe_b.reached() or out <= 25))
        out = out + 1
        sp_enc_ca_hilltop_snipe_b.start(true)

script sc_sp_enc_ca_pat_a():
    later = out > 25 or held
    sleep_until(not held and (sp_enc_ca_pat_a.reached() or out <= 25))
    out = out + 1
    sp_enc_ca_pat_a.start(later)
    while true:
        sleep_until(not held and sp_enc_ca_pat_a.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (sp_enc_ca_pat_a.reached() or out <= 25))
        out = out + 1
        sp_enc_ca_pat_a.start(true)

script sc_sp_enc_ca_pat_b():
    later = out > 24 or held
    sleep_until(not held and (sp_enc_ca_pat_b.reached() or out <= 24))
    out = out + 2
    sp_enc_ca_pat_b.start(later)
    while true:
        sleep_until(not held and sp_enc_ca_pat_b.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_enc_ca_pat_b.reached() or out <= 24))
        out = out + 2
        sp_enc_ca_pat_b.start(true)

script sc_sp_enc_hi_b_ent_a():
    later = out > 24 or held
    sleep_until(not held and (sp_enc_hi_b_ent_a.reached() or out <= 24))
    out = out + 2
    sp_enc_hi_b_ent_a.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_b_ent_a.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_enc_hi_b_ent_a.reached() or out <= 24))
        out = out + 2
        sp_enc_hi_b_ent_a.start(true)

script sc_sp_enc_hi_guard_a():
    later = out > 20 or held
    sleep_until(not held and (sp_enc_hi_guard_a.reached() or out <= 20))
    out = out + 6
    sp_enc_hi_guard_a.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_guard_a.back())  # dead 10 s (open value, ours)
        out = out - 6
        sleep_until(not held and (sp_enc_hi_guard_a.reached() or out <= 20))
        out = out + 6
        sp_enc_hi_guard_a.start(true)

script sc_sp_enc_hi_hill_a():
    later = out > 23 or held
    sleep_until(not held and (sp_enc_hi_hill_a.reached() or out <= 23))
    out = out + 3
    sp_enc_hi_hill_a.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_hill_a.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (sp_enc_hi_hill_a.reached() or out <= 23))
        out = out + 3
        sp_enc_hi_hill_a.start(true)

script sc_sp_enc_hi_hill_l_a():
    later = out > 24 or held
    sleep_until(not held and (sp_enc_hi_hill_l_a.reached() or out <= 24))
    out = out + 2
    sp_enc_hi_hill_l_a.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_hill_l_a.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_enc_hi_hill_l_a.reached() or out <= 24))
        out = out + 2
        sp_enc_hi_hill_l_a.start(true)

script sc_sp_enc_hi_rampart_a():
    later = out > 23 or held
    sleep_until(not held and (sp_enc_hi_rampart_a.reached() or out <= 23))
    out = out + 3
    sp_enc_hi_rampart_a.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_rampart_a.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (sp_enc_hi_rampart_a.reached() or out <= 23))
        out = out + 3
        sp_enc_hi_rampart_a.start(true)

script sc_sp_enc_hi_stairs_a():
    later = out > 24 or held
    sleep_until(not held and (sp_enc_hi_stairs_a.reached() or out <= 24))
    out = out + 2
    sp_enc_hi_stairs_a.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_stairs_a.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_enc_hi_stairs_a.reached() or out <= 24))
        out = out + 2
        sp_enc_hi_stairs_a.start(true)
