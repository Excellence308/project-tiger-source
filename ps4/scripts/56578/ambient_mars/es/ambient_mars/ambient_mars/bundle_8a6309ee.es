# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_mars\ambient_mars\bundle_8a6309ee.es
#
# Mars, slice set 128: ambient bundle 0x8a6309ee, 1 groups, 1 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# placed as the area loads (a transport comes on a player or after 20 s), and back at its later
# places once the whole group has been dead 10 s, also with a player near. Open: both numbers. Not
# Bungie's script.

@activity_bundle(0x8a6309ee)
ambient_mars_group_1 sp_enc_forest_crossroads

@startup()
script sc_ambient():
    sp_enc_forest_crossroads.arm()
    sc_sp_enc_forest_crossroads.wake()

script sc_sp_enc_forest_crossroads():
    later = false
    sp_enc_forest_crossroads.start(later)
    while true:
        sleep_until(sp_enc_forest_crossroads.back())  # dead 10 s (open value, ours)
        sp_enc_forest_crossroads.start(true)
