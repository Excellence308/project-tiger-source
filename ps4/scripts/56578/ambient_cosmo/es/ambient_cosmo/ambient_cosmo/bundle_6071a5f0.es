# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_6071a5f0.es
#
# The Cosmodrome, slice set 120: ambient bundle 0x6071a5f0, 1 groups, 1 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0x6071a5f0)
ambient_cosmo_group_1 amb_hive_small_cave01

@startup()
script sc_ambient():
    amb_hive_small_cave01.arm()
    sc_amb_hive_small_cave01.wake()

script sc_amb_hive_small_cave01():
    sleep_until_timeout(amb_hive_small_cave01.reached(), 20)  # open value, ours
    amb_hive_small_cave01.start()
    while true:
        sleep_until(amb_hive_small_cave01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_hive_small_cave01.start()
