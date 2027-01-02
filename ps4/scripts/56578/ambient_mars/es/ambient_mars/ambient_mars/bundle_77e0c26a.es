# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_mars\ambient_mars\bundle_77e0c26a.es
#
# Mars, slice set 112: ambient bundle 0x77e0c26a, 12 groups, 16 squads, 2 patrol beacons.
# Generated (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad
# counts. Inferred from the row names: a group's squads take its objective and its monitor opens
# it. Ours: placed as the area loads (a transport comes on a player or after 20 s), and back at
# its later places once the whole group has been dead 10 s, also with a player near. Open: both
# numbers. Not Bungie's script. The beacons are there from the start, as the original's were in
# recorded missions of these areas (act_mars_m01_valley). They are the posts alone: what a player
# uses at one is the patrol's own (patrol_*).

@activity_bundle(0x77e0c26a)
ambient_mars_group_1_harvester_place sp_dropship_grotto
ambient_mars_group_1_harvester_place sp_dropship_lz_east
ambient_mars_group_2_harvester_place sp_dropship_lz_path
ambient_mars_group_1_harvester_place sp_dropship_lz_west
ambient_mars_group_1 sp_simple_carrot
ambient_mars_group_1 sp_simple_garage_ext
ambient_mars_group_1 sp_simple_garage_int
ambient_mars_group_1 sp_simple_garage_psions
ambient_mars_group_2 sp_simple_tower1
ambient_mars_group_2 sp_simple_tower2
ambient_mars_group_2 sp_simple_tunnel_front
ambient_mars_group_1 sp_simple_tunnel_rear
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
    groups = [sp_dropship_grotto, sp_dropship_lz_east, sp_dropship_lz_path, sp_dropship_lz_west, sp_simple_carrot, sp_simple_garage_ext, sp_simple_garage_int, sp_simple_garage_psions, sp_simple_tower1, sp_simple_tower2, sp_simple_tunnel_front, sp_simple_tunnel_rear]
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
        for group in [sp_dropship_grotto, sp_dropship_lz_east, sp_dropship_lz_path, sp_dropship_lz_west, sp_simple_carrot, sp_simple_garage_ext, sp_simple_garage_int, sp_simple_garage_psions, sp_simple_tower1, sp_simple_tower2, sp_simple_tunnel_front, sp_simple_tunnel_rear]:
            group.is_gone()

def event_is_over():
    held = false

@startup()
script sc_ambient():
    sp_dropship_grotto.arm()
    sp_dropship_lz_east.arm()
    sp_dropship_lz_path.arm()
    sp_dropship_lz_west.arm()
    sp_simple_carrot.arm()
    sp_simple_garage_ext.arm()
    sp_simple_garage_int.arm()
    sp_simple_garage_psions.arm()
    sp_simple_tower1.arm()
    sp_simple_tower2.arm()
    sp_simple_tunnel_front.arm()
    sp_simple_tunnel_rear.arm()
    sc_sp_dropship_grotto.wake()
    sc_sp_dropship_lz_east.wake()
    sc_sp_dropship_lz_path.wake()
    sc_sp_dropship_lz_west.wake()
    sc_sp_simple_carrot.wake()
    sc_sp_simple_garage_ext.wake()
    sc_sp_simple_garage_int.wake()
    sc_sp_simple_garage_psions.wake()
    sc_sp_simple_tower1.wake()
    sc_sp_simple_tower2.wake()
    sc_sp_simple_tunnel_front.wake()
    sc_sp_simple_tunnel_rear.wake()
    sc_makes_room.wake()

script sc_sp_dropship_grotto():
    sleep_until_timeout(sp_dropship_grotto.reached(), 20)  # open value, ours
    sleep_until(not held and (sp_dropship_grotto.reached() or out <= 22))
    out = out + 4
    sp_dropship_grotto.start()
    while true:
        sleep_until(not held and sp_dropship_grotto.back())  # dead 10 s (open value, ours)
        out = out - 4
        sleep_until(not held and (sp_dropship_grotto.reached() or out <= 22))
        out = out + 4
        sp_dropship_grotto.start()

script sc_sp_dropship_lz_east():
    sleep_until_timeout(sp_dropship_lz_east.reached(), 35)  # open value, ours
    sleep_until(not held and (sp_dropship_lz_east.reached() or out <= 22))
    out = out + 4
    sp_dropship_lz_east.start()
    while true:
        sleep_until(not held and sp_dropship_lz_east.back())  # dead 10 s (open value, ours)
        out = out - 4
        sleep_until(not held and (sp_dropship_lz_east.reached() or out <= 22))
        out = out + 4
        sp_dropship_lz_east.start()

script sc_sp_dropship_lz_path():
    sleep_until_timeout(sp_dropship_lz_path.reached(), 50)  # open value, ours
    sleep_until(not held and (sp_dropship_lz_path.reached() or out <= 18))
    out = out + 8
    sp_dropship_lz_path.start()
    while true:
        sleep_until(not held and sp_dropship_lz_path.back())  # dead 10 s (open value, ours)
        out = out - 8
        sleep_until(not held and (sp_dropship_lz_path.reached() or out <= 18))
        out = out + 8
        sp_dropship_lz_path.start()

script sc_sp_dropship_lz_west():
    sleep_until_timeout(sp_dropship_lz_west.reached(), 65)  # open value, ours
    sleep_until(not held and (sp_dropship_lz_west.reached() or out <= 22))
    out = out + 4
    sp_dropship_lz_west.start()
    while true:
        sleep_until(not held and sp_dropship_lz_west.back())  # dead 10 s (open value, ours)
        out = out - 4
        sleep_until(not held and (sp_dropship_lz_west.reached() or out <= 22))
        out = out + 4
        sp_dropship_lz_west.start()

script sc_sp_simple_carrot():
    later = out > 24 or held
    sleep_until(not held and (sp_simple_carrot.reached() or out <= 24))
    out = out + 2
    sp_simple_carrot.start(later)
    while true:
        sleep_until(not held and sp_simple_carrot.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_simple_carrot.reached() or out <= 24))
        out = out + 2
        sp_simple_carrot.start(true)

script sc_sp_simple_garage_ext():
    later = out > 24 or held
    sleep_until(not held and (sp_simple_garage_ext.reached() or out <= 24))
    out = out + 2
    sp_simple_garage_ext.start(later)
    while true:
        sleep_until(not held and sp_simple_garage_ext.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_simple_garage_ext.reached() or out <= 24))
        out = out + 2
        sp_simple_garage_ext.start(true)

script sc_sp_simple_garage_int():
    later = out > 21 or held
    sleep_until(not held and (sp_simple_garage_int.reached() or out <= 21))
    out = out + 5
    sp_simple_garage_int.start(later)
    while true:
        sleep_until(not held and sp_simple_garage_int.back())  # dead 10 s (open value, ours)
        out = out - 5
        sleep_until(not held and (sp_simple_garage_int.reached() or out <= 21))
        out = out + 5
        sp_simple_garage_int.start(true)

script sc_sp_simple_garage_psions():
    later = out > 24 or held
    sleep_until(not held and (sp_simple_garage_psions.reached() or out <= 24))
    out = out + 2
    sp_simple_garage_psions.start(later)
    while true:
        sleep_until(not held and sp_simple_garage_psions.back())  # dead 10 s (open value, ours)
        out = out - 2
        sleep_until(not held and (sp_simple_garage_psions.reached() or out <= 24))
        out = out + 2
        sp_simple_garage_psions.start(true)

script sc_sp_simple_tower1():
    later = out > 23 or held
    sleep_until(not held and (sp_simple_tower1.reached() or out <= 23))
    out = out + 3
    sp_simple_tower1.start(later)
    while true:
        sleep_until(not held and sp_simple_tower1.back())  # dead 10 s (open value, ours)
        out = out - 3
        sleep_until(not held and (sp_simple_tower1.reached() or out <= 23))
        out = out + 3
        sp_simple_tower1.start(true)

script sc_sp_simple_tower2():
    later = out > 20 or held
    sleep_until(not held and (sp_simple_tower2.reached() or out <= 20))
    out = out + 6
    sp_simple_tower2.start(later)
    while true:
        sleep_until(not held and sp_simple_tower2.back())  # dead 10 s (open value, ours)
        out = out - 6
        sleep_until(not held and (sp_simple_tower2.reached() or out <= 20))
        out = out + 6
        sp_simple_tower2.start(true)

script sc_sp_simple_tunnel_front():
    later = out > 19 or held
    sleep_until(not held and (sp_simple_tunnel_front.reached() or out <= 19))
    out = out + 7
    sp_simple_tunnel_front.start(later)
    while true:
        sleep_until(not held and sp_simple_tunnel_front.back())  # dead 10 s (open value, ours)
        out = out - 7
        sleep_until(not held and (sp_simple_tunnel_front.reached() or out <= 19))
        out = out + 7
        sp_simple_tunnel_front.start(true)

script sc_sp_simple_tunnel_rear():
    later = out > 20 or held
    sleep_until(not held and (sp_simple_tunnel_rear.reached() or out <= 20))
    out = out + 6
    sp_simple_tunnel_rear.start(later)
    while true:
        sleep_until(not held and sp_simple_tunnel_rear.back())  # dead 10 s (open value, ours)
        out = out - 6
        sleep_until(not held and (sp_simple_tunnel_rear.reached() or out <= 20))
        out = out + 6
        sp_simple_tunnel_rear.start(true)
