# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_6071a5f0.es
#
# The Cosmodrome, slice set 120: ambient bundle 0x6071a5f0, 1 groups, 1 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# placed as the area loads (a transport comes on a player or after 20 s), and back at its later
# places once the whole group has been dead 10 s, also with a player near. Open: both numbers. Not
# Bungie's script.

@activity_bundle(0x6071a5f0)
ambient_cosmo_group_1 amb_hive_small_cave01
device device_hive_shore_door

@startup()
script sc_ambient():
    open_recorded()
    amb_hive_small_cave01.arm()
    sc_amb_hive_small_cave01.wake()

script sc_amb_hive_small_cave01():
    later = false
    amb_hive_small_cave01.start(later)
    while true:
        sleep_until(amb_hive_small_cave01.back())  # dead 10 s (open value, ours)
        amb_hive_small_cave01.start(true)

# recorded opening orders: the rows and that the original opens them are recorded; the moment (this start) is ours
def open_recorded():
    device_hive_shore_door.create()
    device_hive_shore_door.set_device_position(1)
