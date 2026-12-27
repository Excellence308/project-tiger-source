# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_mars\ambient_mars\bundle_9f5429a5.es
#
# Mars, slice set 144: its public events (bundle 0x9f5429a5), one after the other: the Warsat, 1
# variation. Capture: the first comes 465 s after the area's start. Ours: the order, and 480 s
# from one's end to the next. Not written: the bundle's other events. Generated
# (tools/script-host/tools/story-gen/events.mjs). Row: the names. The order of things is ours. Not
# Bungie's script.

@activity_bundle(0x9f5429a5)
encounter_handle bundle_75179c09
static_array<ambient_mars_event_warsat_drop_3, 1> pf_event_countdown_dropship
int first_event = 465
int next_event = 480

@startup()
script sc_public_events():
    pf_event_countdown_dropship[0].pf_point[2].comes_short()
    for event in pf_event_countdown_dropship:
        event.arm()
    sleep(first_event)
    while true:
        bundle_75179c09.make_room()
        pf_event_countdown_dropship[0].run()
        bundle_75179c09.event_is_over()
        sleep(next_event)
