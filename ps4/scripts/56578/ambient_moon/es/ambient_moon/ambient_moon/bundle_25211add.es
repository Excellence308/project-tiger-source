# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_moon\ambient_moon\bundle_25211add.es
#
# The Moon, slice set 8: its public events (bundle 0x25211add), one after the other: the Warsat,
# 3, and the extraction crews, 1 variations. Capture: the first comes 465 s after the area's
# start. Ours: the order, and 480 s from one's end to the next. Not written: the bundle's other
# events. Generated (tools/script-host/tools/story-gen/events.mjs). Row: the names. The order of
# things is ours. Not Bungie's script.

@activity_bundle(0x25211add)
encounter_handle bundle_c91e47bb
static_array<ambient_moon_event_warsat_drop_one, 3> pf_event_countdown_dropship
static_array<ambient_moon_event_crews_3, 1> pf_event_dropship_multipoint_fallen
int first_event = 465
int next_event = 480

@startup()
script sc_public_events():
    pf_event_countdown_dropship[0].pf_point[1].comes_from(pf_event_countdown_dropship[2].pf_point[2].cps_dropship_point_enter, 0, false)
    pf_event_countdown_dropship[0].pf_point[2].comes_from(pf_event_dropship_multipoint_fallen[0].pf_point[2].cps_dropship_point_exit, 0, true)
    pf_event_countdown_dropship[0].ships(1, 2)
    pf_event_countdown_dropship[1].pf_point[1].comes_from(pf_event_dropship_multipoint_fallen[0].pf_point[0].cps_dropship_point_exit, 0, true)
    pf_event_countdown_dropship[1].ships(1, 1)
    pf_event_countdown_dropship[2].pf_point[2].comes_from(pf_event_countdown_dropship[2].pf_point[2].cps_dropship_point_enter, 0, false)
    pf_event_countdown_dropship[2].ships(2, 2)
    for event in pf_event_countdown_dropship:
        event.arm()
    for event in pf_event_dropship_multipoint_fallen:
        event.arm()
    sleep(first_event)
    while true:
        bundle_c91e47bb.make_room()
        pf_event_countdown_dropship[0].run()
        bundle_c91e47bb.event_is_over()
        sleep(next_event)
        bundle_c91e47bb.make_room()
        pf_event_dropship_multipoint_fallen[0].run()
        bundle_c91e47bb.event_is_over()
        sleep(next_event)
        bundle_c91e47bb.make_room()
        pf_event_countdown_dropship[1].run()
        bundle_c91e47bb.event_is_over()
        sleep(next_event)
        bundle_c91e47bb.make_room()
        pf_event_countdown_dropship[2].run()
        bundle_c91e47bb.event_is_over()
        sleep(next_event)
