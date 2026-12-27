# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_mars\ambient_mars\bundle_a15f3eaf.es
#
# Mars, slice set 8: its public events (bundle 0xa15f3eaf), one after the other: the Warsat, 1
# variation. Capture: the first comes 465 s after the area's start. Ours: the order, and 480 s
# from one's end to the next. Not written: the bundle's other events. Generated
# (tools/script-host/tools/story-gen/events.mjs). Row: the names. The order of things is ours. Not
# Bungie's script.

@activity_bundle(0xa15f3eaf)
encounter_handle bundle_61f2c2cd
static_array<ambient_mars_event_warsat_2factions, 1> pf_event_countdown_2factions
int first_event = 465
int next_event = 480

@startup()
script sc_public_events():
    for event in pf_event_countdown_2factions:
        event.arm()
    sleep(first_event)
    while true:
        bundle_61f2c2cd.make_room()
        pf_event_countdown_2factions[0].run()
        bundle_61f2c2cd.event_is_over()
        sleep(next_event)
