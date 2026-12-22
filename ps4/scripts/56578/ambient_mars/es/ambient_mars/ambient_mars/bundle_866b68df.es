# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_mars\ambient_mars\bundle_866b68df.es
#
# Mars, slice set 208: ambient bundle 0x866b68df, 5 groups, 11 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0x866b68df)
ambient_mars_group_1 scp_simple_outpost_back
ambient_mars_group_1 scp_simple_outpost_back2
ambient_mars_group_2 scp_simple_outpost_front
ambient_mars_group_1 scp_simple_outpost_left
ambient_mars_group_6 scp_vexcloud_gate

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
    sleep_until_timeout(scp_simple_outpost_back.reached(), 20)  # open value, ours
    scp_simple_outpost_back.start()
    while true:
        sleep_until(scp_simple_outpost_back.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        scp_simple_outpost_back.start()

script sc_scp_simple_outpost_back2():
    sleep_until_timeout(scp_simple_outpost_back2.reached(), 20)  # open value, ours
    scp_simple_outpost_back2.start()
    while true:
        sleep_until(scp_simple_outpost_back2.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        scp_simple_outpost_back2.start()

script sc_scp_simple_outpost_front():
    sleep_until_timeout(scp_simple_outpost_front.reached(), 20)  # open value, ours
    scp_simple_outpost_front.start()
    while true:
        sleep_until(scp_simple_outpost_front.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        scp_simple_outpost_front.start()

script sc_scp_simple_outpost_left():
    sleep_until_timeout(scp_simple_outpost_left.reached(), 20)  # open value, ours
    scp_simple_outpost_left.start()
    while true:
        sleep_until(scp_simple_outpost_left.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        scp_simple_outpost_left.start()

script sc_scp_vexcloud_gate():
    sleep_until_timeout(scp_vexcloud_gate.reached(), 20)  # open value, ours
    scp_vexcloud_gate.start()
    while true:
        sleep_until(scp_vexcloud_gate.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        scp_vexcloud_gate.start()
