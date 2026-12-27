# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_venus\ambient_venus\bundle_5617fd19.es
#
# Venus, slice set 72: its public events (bundle 0x5617fd19), one after the other: the extraction
# crews, 1, and the Fallen Walker, 1 variations. Capture: the first comes 465 s after the area's
# start. Ours: the order, and 480 s from one's end to the next. Not written: the bundle's other
# events. Generated (tools/script-host/tools/story-gen/events.mjs). Row: the names. The order of
# things is ours. Not Bungie's script.

@activity_bundle(0x5617fd19)
encounter_handle bundle_b63afda3
static_array<ambient_venus_event_crews_3, 1> pf_event_dropship_multipoint_fallen
static_array<ambient_venus_event_walker, 1> pf_event_tank_drop
int first_event = 465
int next_event = 480

@startup()
script sc_public_events():
    for event in pf_event_dropship_multipoint_fallen:
        event.arm()
    for event in pf_event_tank_drop:
        event.arm()
    sleep(first_event)
    while true:
        bundle_b63afda3.make_room()
        pf_event_dropship_multipoint_fallen[0].run()
        bundle_b63afda3.event_is_over()
        sleep(next_event)
        bundle_b63afda3.make_room()
        pf_event_tank_drop[0].run()
        bundle_b63afda3.event_is_over()
        sleep(next_event)
