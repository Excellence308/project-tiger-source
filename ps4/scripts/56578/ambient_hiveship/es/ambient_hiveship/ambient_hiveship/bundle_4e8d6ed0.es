# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_hiveship\ambient_hiveship\bundle_4e8d6ed0.es
#
# The Dreadnaught, slice set 8: ambient bundle 0x4e8d6ed0, 25 groups, 38 squads, 3 patrol beacons.
# Generated (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad
# counts. Inferred from the row names: a group's squads take its objective and its monitor opens
# it. Ours: placed as the area loads (a transport comes on a player or after 20 s), and back at
# its later places once the whole group has been dead 10 s, also with a player near. Open: both
# numbers. Not Bungie's script. The beacons are there from the start, as the original's were in
# recorded missions of these areas (act_mars_m01_valley). They are the posts alone: what a player
# uses at one is the patrol's own (patrol_*).

@activity_bundle(0x4e8d6ed0)
ambient_hiveship_group_1 sp_enc_ca_champ_fill
ambient_hiveship_group_1 sp_enc_ca_champ_w_b
ambient_hiveship_group_3 sp_enc_ca_plateau_a
ambient_hiveship_group_1 sp_enc_ca_plateau_b
ambient_hiveship_group_2 sp_enc_ca_plateau_c
ambient_hiveship_group_1 sp_enc_ca_plateau_d
ambient_hiveship_group_1 sp_enc_ca_plateau_e
ambient_hiveship_group_1 sp_enc_ca_ribs_a
ambient_hiveship_group_2 sp_enc_ca_rift_a
ambient_hiveship_group_2 sp_enc_ca_rift_b
ambient_hiveship_group_1 sp_enc_ca_rift_c
ambient_hiveship_group_2 sp_enc_hi_bowl_a
ambient_hiveship_group_1 sp_enc_hi_champ_fill
ambient_hiveship_group_single sp_enc_hi_champ_main
ambient_hiveship_group_1 sp_enc_hi_champ_w_a
ambient_hiveship_group_1 sp_enc_hi_champ_w_b
ambient_hiveship_group_1 sp_enc_hi_harass_a
ambient_hiveship_group_1 sp_enc_hi_harass_b
ambient_hiveship_group_2 sp_enc_hi_harass_c
ambient_hiveship_group_4 sp_enc_hi_plateau_a
ambient_hiveship_group_2 sp_enc_hi_plateau_b
ambient_hiveship_group_1 sp_enc_hi_ribs_a
ambient_hiveship_group_1 sp_enc_hi_ribs_b
ambient_hiveship_group_2 sp_enc_hi_rift_a
ambient_hiveship_group_2 sp_enc_hi_rift_b
static_array<object, 3> patrol_beacons
object cabal_screen_a
object cabal_screen_b
object hive_console_a
object hive_console_b
device lz_device

@startup()
script sc_patrol_beacons():
    open_recorded()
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
    groups = [sp_enc_ca_champ_fill, sp_enc_ca_champ_w_b, sp_enc_ca_plateau_a, sp_enc_ca_plateau_b, sp_enc_ca_plateau_c, sp_enc_ca_plateau_d, sp_enc_ca_plateau_e, sp_enc_ca_ribs_a, sp_enc_ca_rift_a, sp_enc_ca_rift_b, sp_enc_ca_rift_c, sp_enc_hi_bowl_a, sp_enc_hi_champ_fill, sp_enc_hi_champ_main, sp_enc_hi_champ_w_a, sp_enc_hi_champ_w_b, sp_enc_hi_harass_a, sp_enc_hi_harass_b, sp_enc_hi_harass_c, sp_enc_hi_plateau_a, sp_enc_hi_plateau_b, sp_enc_hi_ribs_a, sp_enc_hi_ribs_b, sp_enc_hi_rift_a, sp_enc_hi_rift_b]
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
        for group in [sp_enc_ca_champ_fill, sp_enc_ca_champ_w_b, sp_enc_ca_plateau_a, sp_enc_ca_plateau_b, sp_enc_ca_plateau_c, sp_enc_ca_plateau_d, sp_enc_ca_plateau_e, sp_enc_ca_ribs_a, sp_enc_ca_rift_a, sp_enc_ca_rift_b, sp_enc_ca_rift_c, sp_enc_hi_bowl_a, sp_enc_hi_champ_fill, sp_enc_hi_champ_main, sp_enc_hi_champ_w_a, sp_enc_hi_champ_w_b, sp_enc_hi_harass_a, sp_enc_hi_harass_b, sp_enc_hi_harass_c, sp_enc_hi_plateau_a, sp_enc_hi_plateau_b, sp_enc_hi_ribs_a, sp_enc_hi_ribs_b, sp_enc_hi_rift_a, sp_enc_hi_rift_b]:
            group.is_gone()

def event_is_over():
    held = false

@startup()
script sc_ambient():
    sp_enc_ca_champ_fill.arm()
    sp_enc_ca_champ_w_b.arm()
    sp_enc_ca_plateau_a.arm()
    sp_enc_ca_plateau_b.arm()
    sp_enc_ca_plateau_c.arm()
    sp_enc_ca_plateau_d.arm()
    sp_enc_ca_plateau_e.arm()
    sp_enc_ca_ribs_a.arm()
    sp_enc_ca_rift_a.arm()
    sp_enc_ca_rift_b.arm()
    sp_enc_ca_rift_c.arm()
    sp_enc_hi_bowl_a.arm()
    sp_enc_hi_champ_fill.arm()
    sp_enc_hi_champ_main.arm()
    sp_enc_hi_champ_w_a.arm()
    sp_enc_hi_champ_w_b.arm()
    sp_enc_hi_harass_a.arm()
    sp_enc_hi_harass_b.arm()
    sp_enc_hi_harass_c.arm()
    sp_enc_hi_plateau_a.arm()
    sp_enc_hi_plateau_b.arm()
    sp_enc_hi_ribs_a.arm()
    sp_enc_hi_ribs_b.arm()
    sp_enc_hi_rift_a.arm()
    sp_enc_hi_rift_b.arm()
    sc_sp_enc_ca_champ_fill.wake()
    sc_sp_enc_ca_champ_w_b.wake()
    sc_sp_enc_ca_plateau_a.wake()
    sc_sp_enc_ca_plateau_b.wake()
    sc_sp_enc_ca_plateau_c.wake()
    sc_sp_enc_ca_plateau_d.wake()
    sc_sp_enc_ca_plateau_e.wake()
    sc_sp_enc_ca_ribs_a.wake()
    sc_sp_enc_ca_rift_a.wake()
    sc_sp_enc_ca_rift_b.wake()
    sc_sp_enc_ca_rift_c.wake()
    sc_sp_enc_hi_bowl_a.wake()
    sc_sp_enc_hi_champ_fill.wake()
    sc_sp_enc_hi_champ_main.wake()
    sc_sp_enc_hi_champ_w_a.wake()
    sc_sp_enc_hi_champ_w_b.wake()
    sc_sp_enc_hi_harass_a.wake()
    sc_sp_enc_hi_harass_b.wake()
    sc_sp_enc_hi_harass_c.wake()
    sc_sp_enc_hi_plateau_a.wake()
    sc_sp_enc_hi_plateau_b.wake()
    sc_sp_enc_hi_ribs_a.wake()
    sc_sp_enc_hi_ribs_b.wake()
    sc_sp_enc_hi_rift_a.wake()
    sc_sp_enc_hi_rift_b.wake()
    sc_makes_room.wake()

script sc_sp_enc_ca_champ_fill():
    later = out > 24 or held
    sleep_until(not held and (sp_enc_ca_champ_fill.reached() or out <= 24))
    out = out + 2
    sp_enc_ca_champ_fill.start(later)
    while true:
        sleep_until(not held and sp_enc_ca_champ_fill.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_enc_ca_champ_fill.reached() or out <= 24))
        out = out + 2
        sp_enc_ca_champ_fill.start(true)

script sc_sp_enc_ca_champ_w_b():
    later = out > 24 or held
    sleep_until(not held and (sp_enc_ca_champ_w_b.reached() or out <= 24))
    out = out + 2
    sp_enc_ca_champ_w_b.start(later)
    while true:
        sleep_until(not held and sp_enc_ca_champ_w_b.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_enc_ca_champ_w_b.reached() or out <= 24))
        out = out + 2
        sp_enc_ca_champ_w_b.start(true)

script sc_sp_enc_ca_plateau_a():
    later = out > 22 or held
    sleep_until(not held and (sp_enc_ca_plateau_a.reached() or out <= 22))
    out = out + 4
    sp_enc_ca_plateau_a.start(later)
    while true:
        sleep_until(not held and sp_enc_ca_plateau_a.back())  # dead 10 s (open value, ours)
        out = out - 4
        sleep_until(not held and (sp_enc_ca_plateau_a.reached() or out <= 22))
        out = out + 4
        sp_enc_ca_plateau_a.start(true)

script sc_sp_enc_ca_plateau_b():
    later = out > 21 or held
    sleep_until(not held and (sp_enc_ca_plateau_b.reached() or out <= 21))
    out = out + 5
    sp_enc_ca_plateau_b.start(later)
    while true:
        sleep_until(not held and sp_enc_ca_plateau_b.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (sp_enc_ca_plateau_b.reached() or out <= 21))
        out = out + 5
        sp_enc_ca_plateau_b.start(true)

script sc_sp_enc_ca_plateau_c():
    later = out > 24 or held
    sleep_until(not held and (sp_enc_ca_plateau_c.reached() or out <= 24))
    out = out + 2
    sp_enc_ca_plateau_c.start(later)
    while true:
        sleep_until(not held and sp_enc_ca_plateau_c.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_enc_ca_plateau_c.reached() or out <= 24))
        out = out + 2
        sp_enc_ca_plateau_c.start(true)

script sc_sp_enc_ca_plateau_d():
    later = out > 25 or held
    sleep_until(not held and (sp_enc_ca_plateau_d.reached() or out <= 25))
    out = out + 1
    sp_enc_ca_plateau_d.start(later)
    while true:
        sleep_until(not held and sp_enc_ca_plateau_d.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (sp_enc_ca_plateau_d.reached() or out <= 25))
        out = out + 1
        sp_enc_ca_plateau_d.start(true)

script sc_sp_enc_ca_plateau_e():
    later = out > 25 or held
    sleep_until(not held and (sp_enc_ca_plateau_e.reached() or out <= 25))
    out = out + 1
    sp_enc_ca_plateau_e.start(later)
    while true:
        sleep_until(not held and sp_enc_ca_plateau_e.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (sp_enc_ca_plateau_e.reached() or out <= 25))
        out = out + 1
        sp_enc_ca_plateau_e.start(true)

script sc_sp_enc_ca_ribs_a():
    later = out > 22 or held
    sleep_until(not held and (sp_enc_ca_ribs_a.reached() or out <= 22))
    out = out + 4
    sp_enc_ca_ribs_a.start(later)
    while true:
        sleep_until(not held and sp_enc_ca_ribs_a.back())  # dead 10 s (open value, ours)
        out = out - 4
        sleep_until(not held and (sp_enc_ca_ribs_a.reached() or out <= 22))
        out = out + 4
        sp_enc_ca_ribs_a.start(true)

script sc_sp_enc_ca_rift_a():
    later = out > 24 or held
    sleep_until(not held and (sp_enc_ca_rift_a.reached() or out <= 24))
    out = out + 2
    sp_enc_ca_rift_a.start(later)
    while true:
        sleep_until(not held and sp_enc_ca_rift_a.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_enc_ca_rift_a.reached() or out <= 24))
        out = out + 2
        sp_enc_ca_rift_a.start(true)

script sc_sp_enc_ca_rift_b():
    later = out > 24 or held
    sleep_until(not held and (sp_enc_ca_rift_b.reached() or out <= 24))
    out = out + 2
    sp_enc_ca_rift_b.start(later)
    while true:
        sleep_until(not held and sp_enc_ca_rift_b.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_enc_ca_rift_b.reached() or out <= 24))
        out = out + 2
        sp_enc_ca_rift_b.start(true)

script sc_sp_enc_ca_rift_c():
    later = out > 25 or held
    sleep_until(not held and (sp_enc_ca_rift_c.reached() or out <= 25))
    out = out + 1
    sp_enc_ca_rift_c.start(later)
    while true:
        sleep_until(not held and sp_enc_ca_rift_c.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (sp_enc_ca_rift_c.reached() or out <= 25))
        out = out + 1
        sp_enc_ca_rift_c.start(true)

script sc_sp_enc_hi_bowl_a():
    later = out > 24 or held
    sleep_until(not held and (sp_enc_hi_bowl_a.reached() or out <= 24))
    out = out + 2
    sp_enc_hi_bowl_a.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_bowl_a.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_enc_hi_bowl_a.reached() or out <= 24))
        out = out + 2
        sp_enc_hi_bowl_a.start(true)

script sc_sp_enc_hi_champ_fill():
    later = out > 24 or held
    sleep_until(not held and (sp_enc_hi_champ_fill.reached() or out <= 24))
    out = out + 2
    sp_enc_hi_champ_fill.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_champ_fill.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_enc_hi_champ_fill.reached() or out <= 24))
        out = out + 2
        sp_enc_hi_champ_fill.start(true)

script sc_sp_enc_hi_champ_main():
    later = out > 25 or held
    sleep_until(not held and (sp_enc_hi_champ_main.reached() or out <= 25))
    out = out + 1
    sp_enc_hi_champ_main.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_champ_main.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (sp_enc_hi_champ_main.reached() or out <= 25))
        out = out + 1
        sp_enc_hi_champ_main.start(true)

script sc_sp_enc_hi_champ_w_a():
    later = out > 24 or held
    sleep_until(not held and (sp_enc_hi_champ_w_a.reached() or out <= 24))
    out = out + 2
    sp_enc_hi_champ_w_a.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_champ_w_a.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_enc_hi_champ_w_a.reached() or out <= 24))
        out = out + 2
        sp_enc_hi_champ_w_a.start(true)

script sc_sp_enc_hi_champ_w_b():
    later = out > 24 or held
    sleep_until(not held and (sp_enc_hi_champ_w_b.reached() or out <= 24))
    out = out + 2
    sp_enc_hi_champ_w_b.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_champ_w_b.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_enc_hi_champ_w_b.reached() or out <= 24))
        out = out + 2
        sp_enc_hi_champ_w_b.start(true)

script sc_sp_enc_hi_harass_a():
    later = out > 25 or held
    sleep_until(not held and (sp_enc_hi_harass_a.reached() or out <= 25))
    out = out + 1
    sp_enc_hi_harass_a.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_harass_a.back())  # dead 10 s (open value, ours)
        out = out - 1
        sleep_until(not held and (sp_enc_hi_harass_a.reached() or out <= 25))
        out = out + 1
        sp_enc_hi_harass_a.start(true)

script sc_sp_enc_hi_harass_b():
    later = out > 24 or held
    sleep_until(not held and (sp_enc_hi_harass_b.reached() or out <= 24))
    out = out + 2
    sp_enc_hi_harass_b.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_harass_b.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_enc_hi_harass_b.reached() or out <= 24))
        out = out + 2
        sp_enc_hi_harass_b.start(true)

script sc_sp_enc_hi_harass_c():
    later = out > 24 or held
    sleep_until(not held and (sp_enc_hi_harass_c.reached() or out <= 24))
    out = out + 2
    sp_enc_hi_harass_c.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_harass_c.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_enc_hi_harass_c.reached() or out <= 24))
        out = out + 2
        sp_enc_hi_harass_c.start(true)

script sc_sp_enc_hi_plateau_a():
    later = out > 22 or held
    sleep_until(not held and (sp_enc_hi_plateau_a.reached() or out <= 22))
    out = out + 4
    sp_enc_hi_plateau_a.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_plateau_a.back())  # dead 10 s (open value, ours)
        out = out - 4
        sleep_until(not held and (sp_enc_hi_plateau_a.reached() or out <= 22))
        out = out + 4
        sp_enc_hi_plateau_a.start(true)

script sc_sp_enc_hi_plateau_b():
    later = out > 24 or held
    sleep_until(not held and (sp_enc_hi_plateau_b.reached() or out <= 24))
    out = out + 2
    sp_enc_hi_plateau_b.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_plateau_b.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_enc_hi_plateau_b.reached() or out <= 24))
        out = out + 2
        sp_enc_hi_plateau_b.start(true)

script sc_sp_enc_hi_ribs_a():
    later = out > 23 or held
    sleep_until(not held and (sp_enc_hi_ribs_a.reached() or out <= 23))
    out = out + 3
    sp_enc_hi_ribs_a.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_ribs_a.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (sp_enc_hi_ribs_a.reached() or out <= 23))
        out = out + 3
        sp_enc_hi_ribs_a.start(true)

script sc_sp_enc_hi_ribs_b():
    later = out > 21 or held
    sleep_until(not held and (sp_enc_hi_ribs_b.reached() or out <= 21))
    out = out + 5
    sp_enc_hi_ribs_b.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_ribs_b.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (sp_enc_hi_ribs_b.reached() or out <= 21))
        out = out + 5
        sp_enc_hi_ribs_b.start(true)

script sc_sp_enc_hi_rift_a():
    later = out > 24 or held
    sleep_until(not held and (sp_enc_hi_rift_a.reached() or out <= 24))
    out = out + 2
    sp_enc_hi_rift_a.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_rift_a.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_enc_hi_rift_a.reached() or out <= 24))
        out = out + 2
        sp_enc_hi_rift_a.start(true)

script sc_sp_enc_hi_rift_b():
    later = out > 24 or held
    sleep_until(not held and (sp_enc_hi_rift_b.reached() or out <= 24))
    out = out + 2
    sp_enc_hi_rift_b.start(later)
    while true:
        sleep_until(not held and sp_enc_hi_rift_b.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_enc_hi_rift_b.reached() or out <= 24))
        out = out + 2
        sp_enc_hi_rift_b.start(true)

# recorded opening orders: the rows and that the original opens them are recorded; the moment (this start) is ours
def open_recorded():
    cabal_screen_a.create()
    cabal_screen_a.set_device_position(1)
    cabal_screen_b.create()
    cabal_screen_b.set_device_position(1)
    hive_console_a.create()
    hive_console_a.set_device_position(1)
    hive_console_b.create()
    hive_console_b.set_device_position(1)
    lz_device.create()
    lz_device.set_device_position(1)
