# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_358ebae1.es
#
# The Cosmodrome, slice set 48: its public events (bundle 0x358ebae1), one after the other: the
# Warsat, 2, and the extraction crews, 2 variations. Capture: the first comes 465 s after the
# area's start. Ours: the order, and 480 s from one's end to the next. Not written: the bundle's
# other events. Generated (tools/script-host/tools/story-gen/events.mjs). Row: the names. The
# order of things is ours. Not Bungie's script.

@activity_bundle(0x358ebae1)
encounter_handle bundle_a2f66e1a
static_array<ambient_cosmo_event_warsat_only_3, 2> pf_event_countdown_dropship_only
static_array<ambient_cosmo_event_crews_3, 2> pf_event_dropship_multipoint_fallen
int first_event = 465
int next_event = 480

@startup()
script sc_public_events():
    pf_event_countdown_dropship_only[1].pf_point[0].comes_lower()
    pf_event_countdown_dropship_only[1].pf_point[2].comes_down_at(pf_event_dropship_multipoint_fallen[1].pf_point[0].cps_dropship_point_exit, 0)
    for event in pf_event_countdown_dropship_only:
        event.arm()
    for event in pf_event_dropship_multipoint_fallen:
        event.arm()
    sleep(first_event)
    while true:
        bundle_a2f66e1a.make_room()
        pf_event_countdown_dropship_only[0].run()
        bundle_a2f66e1a.event_is_over()
        sleep(next_event)
        bundle_a2f66e1a.make_room()
        pf_event_dropship_multipoint_fallen[0].run()
        bundle_a2f66e1a.event_is_over()
        sleep(next_event)
        bundle_a2f66e1a.make_room()
        pf_event_countdown_dropship_only[1].run()
        bundle_a2f66e1a.event_is_over()
        sleep(next_event)
        bundle_a2f66e1a.make_room()
        pf_event_dropship_multipoint_fallen[1].run()
        bundle_a2f66e1a.event_is_over()
        sleep(next_event)
