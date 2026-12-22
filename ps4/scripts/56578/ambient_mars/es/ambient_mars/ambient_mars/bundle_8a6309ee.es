# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_mars\ambient_mars\bundle_8a6309ee.es
#
# Mars, slice set 128: ambient bundle 0x8a6309ee, 1 groups, 1 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0x8a6309ee)
ambient_mars_group_1 sp_enc_forest_crossroads

@startup()
script sc_ambient():
    sp_enc_forest_crossroads.arm()
    sc_sp_enc_forest_crossroads.wake()

script sc_sp_enc_forest_crossroads():
    sleep_until_timeout(sp_enc_forest_crossroads.reached(), 20)  # open value, ours
    sp_enc_forest_crossroads.start()
    while true:
        sleep_until(sp_enc_forest_crossroads.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        sp_enc_forest_crossroads.start()
