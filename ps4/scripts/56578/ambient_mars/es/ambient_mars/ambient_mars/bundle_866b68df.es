# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_mars\ambient_mars\bundle_866b68df.es
#
# Mars, slice set 208: ambient bundle 0x866b68df, 5 groups, 11 squads, 3 patrol beacons. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# placed as the area loads (a transport comes on a player or after 20 s), and back at its later
# places once the whole group has been dead 10 s, also with a player near. Open: both numbers. Not
# Bungie's script. The beacons are there from the start, as the original's were in recorded
# missions of these areas (act_mars_m01_valley). They are the posts alone: what a player uses at
# one is the patrol's own (patrol_*).

@activity_bundle(0x866b68df)
ambient_mars_group_1 scp_simple_outpost_back
ambient_mars_group_1 scp_simple_outpost_back2
ambient_mars_group_2 scp_simple_outpost_front
ambient_mars_group_1 scp_simple_outpost_left
ambient_mars_group_6_cloud scp_vexcloud_gate
static_array<object, 3> patrol_beacons

@startup()
script sc_patrol_beacons():
    patrol_beacons[0].create()
    patrol_beacons[1].create()
    patrol_beacons[2].create()

@startup()
script sc_ambient():
    scp_simple_outpost_back.arm()
    scp_simple_outpost_back2.arm()
    scp_simple_outpost_front.arm()
    scp_simple_outpost_left.arm()
    scp_vexcloud_gate.arm()
    sc_scp_simple_outpost_back.wake()
    sc_scp_simple_outpost_back2.wake()
    sc_scp_simple_outpost_front.wake()
    sc_scp_simple_outpost_left.wake()
    sc_scp_vexcloud_gate.wake()

script sc_scp_simple_outpost_back():
    later = false
    scp_simple_outpost_back.start(later)
    while true:
        sleep_until(scp_simple_outpost_back.back())  # dead 10 s (open value, ours)
        scp_simple_outpost_back.start(true)

script sc_scp_simple_outpost_back2():
    later = false
    scp_simple_outpost_back2.start(later)
    while true:
        sleep_until(scp_simple_outpost_back2.back())  # dead 10 s (open value, ours)
        scp_simple_outpost_back2.start(true)

script sc_scp_simple_outpost_front():
    later = false
    scp_simple_outpost_front.start(later)
    while true:
        sleep_until(scp_simple_outpost_front.back())  # dead 10 s (open value, ours)
        scp_simple_outpost_front.start(true)

script sc_scp_simple_outpost_left():
    later = false
    scp_simple_outpost_left.start(later)
    while true:
        sleep_until(scp_simple_outpost_left.back())  # dead 10 s (open value, ours)
        scp_simple_outpost_left.start(true)

script sc_scp_vexcloud_gate():
    sleep_until_timeout(scp_vexcloud_gate.reached(), 20)  # open value, ours
    scp_vexcloud_gate.start()
    while true:
        sleep_until(scp_vexcloud_gate.back())  # dead 10 s (open value, ours)
        scp_vexcloud_gate.start()
