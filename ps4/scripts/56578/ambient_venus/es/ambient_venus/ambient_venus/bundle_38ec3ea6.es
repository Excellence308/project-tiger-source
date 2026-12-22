# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_venus\ambient_venus\bundle_38ec3ea6.es
#
# Venus, slice set 40: ambient bundle 0x38ec3ea6, 3 groups, 5 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0x38ec3ea6)
ambient_venus_group_2 dig_site_ambush_encounter01
ambient_venus_group_2 dig_site_ambush_encounter02
ambient_venus_group_1 dig_site_simple_encounter01

@startup()
script sc_ambient():
    dig_site_ambush_encounter01.arm()
    dig_site_ambush_encounter02.arm()
    dig_site_simple_encounter01.arm()
    sc_dig_site_ambush_encounter01.wake()
    sc_dig_site_ambush_encounter02.wake()
    sc_dig_site_simple_encounter01.wake()

script sc_dig_site_ambush_encounter01():
    sleep_until_timeout(dig_site_ambush_encounter01.reached(), 20)  # open value, ours
    dig_site_ambush_encounter01.start()
    while true:
        sleep_until(dig_site_ambush_encounter01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        dig_site_ambush_encounter01.start()

script sc_dig_site_ambush_encounter02():
    sleep_until_timeout(dig_site_ambush_encounter02.reached(), 20)  # open value, ours
    dig_site_ambush_encounter02.start()
    while true:
        sleep_until(dig_site_ambush_encounter02.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        dig_site_ambush_encounter02.start()

script sc_dig_site_simple_encounter01():
    sleep_until_timeout(dig_site_simple_encounter01.reached(), 20)  # open value, ours
    dig_site_simple_encounter01.start()
    while true:
        sleep_until(dig_site_simple_encounter01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        dig_site_simple_encounter01.start()
