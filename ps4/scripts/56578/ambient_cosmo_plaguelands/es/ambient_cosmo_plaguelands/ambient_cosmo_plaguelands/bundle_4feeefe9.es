# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo_plaguelands\ambient_cosmo_plaguelands\bundle_4feeefe9.es
#
# The Plaguelands, slice set 48: ambient bundle 0x4feeefe9, 15 groups, 20 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# placed as the area loads (a transport comes on a player or after 20 s), and back at its later
# places once the whole group has been dead 10 s, also with a player near. Open: both numbers. Not
# Bungie's script.

@activity_bundle(0x4feeefe9)
ambient_cosmo_plaguelands_group_1 sp_fa_arenaext_a
ambient_cosmo_plaguelands_group_2 sp_fa_arenalobby_a
ambient_cosmo_plaguelands_group_1 sp_fa_base_high_a
ambient_cosmo_plaguelands_group_1 sp_fa_base_low_a
ambient_cosmo_plaguelands_group_1 sp_fa_base_low_b
ambient_cosmo_plaguelands_group_1 sp_fa_base_mid_a
ambient_cosmo_plaguelands_group_1 sp_fa_base_mid_b
ambient_cosmo_plaguelands_group_1 sp_fa_cavewatch_a
ambient_cosmo_plaguelands_group_1 sp_fa_drop_arena_a
ambient_cosmo_plaguelands_group_2 sp_fa_drop_smelter_e_a
ambient_cosmo_plaguelands_group_2 sp_fa_drop_smelter_n_a
ambient_cosmo_plaguelands_group_2 sp_fa_drop_smelter_w_a
ambient_cosmo_plaguelands_group_1 sp_fa_hill_a
ambient_cosmo_plaguelands_group_2 sp_fa_plane_a
ambient_cosmo_plaguelands_group_1 sp_fa_plane_n_a
int out = 0  # enemies of the groups that stand: no more than 26, but for a group with a player near (Project Golden Age's number)
bool held = false  # a public event is on: nobody comes back before it is over
bool making_room = false

# A public event is about to start here (its bundle's script). The game has 40 enemies out at a time in an area (seen in the game), and
# the groups ask for more than that between them: the event's would wait until one of the others falls. So the groups with a
# player near them stay, and of the rest as many as make 5 squads; the others go, and come back after it.
def make_room():
    held = true
    groups = [sp_fa_arenaext_a, sp_fa_arenalobby_a, sp_fa_base_high_a, sp_fa_base_low_a, sp_fa_base_low_b, sp_fa_base_mid_a, sp_fa_base_mid_b, sp_fa_cavewatch_a, sp_fa_drop_arena_a, sp_fa_drop_smelter_e_a, sp_fa_drop_smelter_n_a, sp_fa_drop_smelter_w_a, sp_fa_hill_a, sp_fa_plane_a, sp_fa_plane_n_a]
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
        for group in [sp_fa_arenaext_a, sp_fa_arenalobby_a, sp_fa_base_high_a, sp_fa_base_low_a, sp_fa_base_low_b, sp_fa_base_mid_a, sp_fa_base_mid_b, sp_fa_cavewatch_a, sp_fa_drop_arena_a, sp_fa_drop_smelter_e_a, sp_fa_drop_smelter_n_a, sp_fa_drop_smelter_w_a, sp_fa_hill_a, sp_fa_plane_a, sp_fa_plane_n_a]:
            group.is_gone()

def event_is_over():
    held = false

@startup()
script sc_ambient():
    sp_fa_arenaext_a.arm()
    sp_fa_arenalobby_a.arm()
    sp_fa_base_high_a.arm()
    sp_fa_base_low_a.arm()
    sp_fa_base_low_b.arm()
    sp_fa_base_mid_a.arm()
    sp_fa_base_mid_b.arm()
    sp_fa_cavewatch_a.arm()
    sp_fa_drop_arena_a.arm()
    sp_fa_drop_smelter_e_a.arm()
    sp_fa_drop_smelter_n_a.arm()
    sp_fa_drop_smelter_w_a.arm()
    sp_fa_hill_a.arm()
    sp_fa_plane_a.arm()
    sp_fa_plane_n_a.arm()
    sc_sp_fa_arenaext_a.wake()
    sc_sp_fa_arenalobby_a.wake()
    sc_sp_fa_base_high_a.wake()
    sc_sp_fa_base_low_a.wake()
    sc_sp_fa_base_low_b.wake()
    sc_sp_fa_base_mid_a.wake()
    sc_sp_fa_base_mid_b.wake()
    sc_sp_fa_cavewatch_a.wake()
    sc_sp_fa_drop_arena_a.wake()
    sc_sp_fa_drop_smelter_e_a.wake()
    sc_sp_fa_drop_smelter_n_a.wake()
    sc_sp_fa_drop_smelter_w_a.wake()
    sc_sp_fa_hill_a.wake()
    sc_sp_fa_plane_a.wake()
    sc_sp_fa_plane_n_a.wake()
    sc_makes_room.wake()

script sc_sp_fa_arenaext_a():
    later = out > 24 or held
    sleep_until(not held and (sp_fa_arenaext_a.reached() or out <= 24))
    out = out + 2
    sp_fa_arenaext_a.start(later)
    while true:
        sleep_until(not held and sp_fa_arenaext_a.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_fa_arenaext_a.reached() or out <= 24))
        out = out + 2
        sp_fa_arenaext_a.start(true)

script sc_sp_fa_arenalobby_a():
    later = out > 23 or held
    sleep_until(not held and (sp_fa_arenalobby_a.reached() or out <= 23))
    out = out + 3
    sp_fa_arenalobby_a.start(later)
    while true:
        sleep_until(not held and sp_fa_arenalobby_a.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (sp_fa_arenalobby_a.reached() or out <= 23))
        out = out + 3
        sp_fa_arenalobby_a.start(true)

script sc_sp_fa_base_high_a():
    later = out > 25 or held
    sleep_until(not held and (sp_fa_base_high_a.reached() or out <= 25))
    out = out + 1
    sp_fa_base_high_a.start(later)
    while true:
        sleep_until(not held and sp_fa_base_high_a.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (sp_fa_base_high_a.reached() or out <= 25))
        out = out + 1
        sp_fa_base_high_a.start(true)

script sc_sp_fa_base_low_a():
    later = out > 23 or held
    sleep_until(not held and (sp_fa_base_low_a.reached() or out <= 23))
    out = out + 3
    sp_fa_base_low_a.start(later)
    while true:
        sleep_until(not held and sp_fa_base_low_a.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (sp_fa_base_low_a.reached() or out <= 23))
        out = out + 3
        sp_fa_base_low_a.start(true)

script sc_sp_fa_base_low_b():
    later = out > 24 or held
    sleep_until(not held and (sp_fa_base_low_b.reached() or out <= 24))
    out = out + 2
    sp_fa_base_low_b.start(later)
    while true:
        sleep_until(not held and sp_fa_base_low_b.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_fa_base_low_b.reached() or out <= 24))
        out = out + 2
        sp_fa_base_low_b.start(true)

script sc_sp_fa_base_mid_a():
    later = out > 24 or held
    sleep_until(not held and (sp_fa_base_mid_a.reached() or out <= 24))
    out = out + 2
    sp_fa_base_mid_a.start(later)
    while true:
        sleep_until(not held and sp_fa_base_mid_a.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_fa_base_mid_a.reached() or out <= 24))
        out = out + 2
        sp_fa_base_mid_a.start(true)

script sc_sp_fa_base_mid_b():
    later = out > 24 or held
    sleep_until(not held and (sp_fa_base_mid_b.reached() or out <= 24))
    out = out + 2
    sp_fa_base_mid_b.start(later)
    while true:
        sleep_until(not held and sp_fa_base_mid_b.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_fa_base_mid_b.reached() or out <= 24))
        out = out + 2
        sp_fa_base_mid_b.start(true)

script sc_sp_fa_cavewatch_a():
    later = out > 24 or held
    sleep_until(not held and (sp_fa_cavewatch_a.reached() or out <= 24))
    out = out + 2
    sp_fa_cavewatch_a.start(later)
    while true:
        sleep_until(not held and sp_fa_cavewatch_a.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_fa_cavewatch_a.reached() or out <= 24))
        out = out + 2
        sp_fa_cavewatch_a.start(true)

script sc_sp_fa_drop_arena_a():
    later = out > 22 or held
    sleep_until(not held and (sp_fa_drop_arena_a.reached() or out <= 22))
    out = out + 4
    sp_fa_drop_arena_a.start(later)
    while true:
        sleep_until(not held and sp_fa_drop_arena_a.back())  # dead 10 s (open value, ours)
        out = out - 4
        sleep_until(not held and (sp_fa_drop_arena_a.reached() or out <= 22))
        out = out + 4
        sp_fa_drop_arena_a.start(true)

script sc_sp_fa_drop_smelter_e_a():
    later = out > 23 or held
    sleep_until(not held and (sp_fa_drop_smelter_e_a.reached() or out <= 23))
    out = out + 3
    sp_fa_drop_smelter_e_a.start(later)
    while true:
        sleep_until(not held and sp_fa_drop_smelter_e_a.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (sp_fa_drop_smelter_e_a.reached() or out <= 23))
        out = out + 3
        sp_fa_drop_smelter_e_a.start(true)

script sc_sp_fa_drop_smelter_n_a():
    later = out > 23 or held
    sleep_until(not held and (sp_fa_drop_smelter_n_a.reached() or out <= 23))
    out = out + 3
    sp_fa_drop_smelter_n_a.start(later)
    while true:
        sleep_until(not held and sp_fa_drop_smelter_n_a.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (sp_fa_drop_smelter_n_a.reached() or out <= 23))
        out = out + 3
        sp_fa_drop_smelter_n_a.start(true)

script sc_sp_fa_drop_smelter_w_a():
    later = out > 23 or held
    sleep_until(not held and (sp_fa_drop_smelter_w_a.reached() or out <= 23))
    out = out + 3
    sp_fa_drop_smelter_w_a.start(later)
    while true:
        sleep_until(not held and sp_fa_drop_smelter_w_a.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (sp_fa_drop_smelter_w_a.reached() or out <= 23))
        out = out + 3
        sp_fa_drop_smelter_w_a.start(true)

script sc_sp_fa_hill_a():
    later = out > 22 or held
    sleep_until(not held and (sp_fa_hill_a.reached() or out <= 22))
    out = out + 4
    sp_fa_hill_a.start(later)
    while true:
        sleep_until(not held and sp_fa_hill_a.back())  # dead 10 s (open value, ours)
        out = out - 4
        sleep_until(not held and (sp_fa_hill_a.reached() or out <= 22))
        out = out + 4
        sp_fa_hill_a.start(true)

script sc_sp_fa_plane_a():
    later = out > 24 or held
    sleep_until(not held and (sp_fa_plane_a.reached() or out <= 24))
    out = out + 2
    sp_fa_plane_a.start(later)
    while true:
        sleep_until(not held and sp_fa_plane_a.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_fa_plane_a.reached() or out <= 24))
        out = out + 2
        sp_fa_plane_a.start(true)

script sc_sp_fa_plane_n_a():
    later = out > 23 or held
    sleep_until(not held and (sp_fa_plane_n_a.reached() or out <= 23))
    out = out + 3
    sp_fa_plane_n_a.start(later)
    while true:
        sleep_until(not held and sp_fa_plane_n_a.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (sp_fa_plane_n_a.reached() or out <= 23))
        out = out + 3
        sp_fa_plane_n_a.start(true)
