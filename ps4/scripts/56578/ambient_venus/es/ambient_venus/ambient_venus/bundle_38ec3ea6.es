# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_venus\ambient_venus\bundle_38ec3ea6.es
#
# Venus, slice set 40: ambient bundle 0x38ec3ea6, 3 groups, 5 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# placed as the area loads (a transport comes on a player or after 20 s), and back at its later
# places once the whole group has been dead 10 s, also with a player near. Open: both numbers. Not
# Bungie's script.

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
    later = false
    dig_site_ambush_encounter01.start(later)
    while true:
        sleep_until(dig_site_ambush_encounter01.back())  # dead 10 s (open value, ours)
        dig_site_ambush_encounter01.start(true)

script sc_dig_site_ambush_encounter02():
    later = false
    dig_site_ambush_encounter02.start(later)
    while true:
        sleep_until(dig_site_ambush_encounter02.back())  # dead 10 s (open value, ours)
        dig_site_ambush_encounter02.start(true)

script sc_dig_site_simple_encounter01():
    later = false
    dig_site_simple_encounter01.start(later)
    while true:
        sleep_until(dig_site_simple_encounter01.back())  # dead 10 s (open value, ours)
        dig_site_simple_encounter01.start(true)
