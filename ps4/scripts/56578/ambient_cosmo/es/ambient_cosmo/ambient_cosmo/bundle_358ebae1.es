# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_358ebae1.es
#
# The Cosmodrome, slice set 48: its public events (bundle 0x358ebae1): the Warsat, 2, the
# extraction crews, 2, and the target, 1 variations. When one comes, and which, is the host's to
# say (event_times.rs). Ours: 60 s from its end until the patrol's enemies come back. Not written:
# the bundle's other events. Generated (tools/script-host/tools/story-gen/events.mjs). Row: the
# names. The order of things is ours. Not Bungie's script.

@activity_bundle(0x358ebae1)
encounter_handle bundle_a2f66e1a
static_array<ambient_cosmo_event_warsat_only_3, 2> pf_event_countdown_dropship_only
static_array<ambient_cosmo_event_crews_3, 2> pf_event_dropship_multipoint_fallen
static_array<ambient_cosmo_event_target, 1> pf_event_patrol

@startup()
script sc_public_events():
    pf_event_countdown_dropship_only[1].pf_point[0].comes_lower()
    pf_event_countdown_dropship_only[1].pf_point[2].comes_down_at(pf_event_dropship_multipoint_fallen[1].pf_point[0].cps_dropship_point_exit, 0)
    pf_event_patrol[0].goes_to(5, false)
    for event in pf_event_countdown_dropship_only:
        event.arm()
    for event in pf_event_dropship_multipoint_fallen:
        event.arm()
    for event in pf_event_patrol:
        event.arm()
    while true:
        sleep(1)
        if pf_event_countdown_dropship_only[0].pf_preset.po_event_countdown.is_due():
            bundle_a2f66e1a.make_room()
            pf_event_countdown_dropship_only[0].run()
            sleep(60)
            bundle_a2f66e1a.event_is_over()
        if pf_event_countdown_dropship_only[1].pf_preset.po_event_countdown.is_due():
            bundle_a2f66e1a.make_room()
            pf_event_countdown_dropship_only[1].run()
            sleep(60)
            bundle_a2f66e1a.event_is_over()
        if pf_event_dropship_multipoint_fallen[0].pf_preset.po_event_dropship_multipoint.is_due():
            bundle_a2f66e1a.make_room()
            pf_event_dropship_multipoint_fallen[0].run()
            sleep(60)
            bundle_a2f66e1a.event_is_over()
        if pf_event_dropship_multipoint_fallen[1].pf_preset.po_event_dropship_multipoint.is_due():
            bundle_a2f66e1a.make_room()
            pf_event_dropship_multipoint_fallen[1].run()
            sleep(60)
            bundle_a2f66e1a.event_is_over()
        if pf_event_patrol[0].pf_preset.po_event_patrol.is_due():
            bundle_a2f66e1a.make_room()
            pf_event_patrol[0].run()
            sleep(60)
            bundle_a2f66e1a.event_is_over()
