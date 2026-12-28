# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_0eac8b67.es
#
# The Cosmodrome, slice set 88: its public events (bundle 0x0eac8b67): the Warsat, 1, the
# extraction crews, 2, the target, 2, and the band of Pikes, 1 variations. When one comes, and
# which, is the host's to say (event_times.rs). Ours: 60 s from its end until the patrol's enemies
# come back. Not written: the bundle's other events. Generated
# (tools/script-host/tools/story-gen/events.mjs). Row: the names. The order of things is ours. Not
# Bungie's script.

@activity_bundle(0x0eac8b67)
encounter_handle bundle_96268dc5
static_array<ambient_cosmo_event_warsat_drop_3, 1> pf_event_countdown_dropship
static_array<ambient_cosmo_event_crews_3, 2> pf_event_dropship_multipoint_fallen
static_array<ambient_cosmo_event_target, 2> pf_event_patrol
static_array<ambient_cosmo_event_pikes, 1> pf_event_pike_gang

@startup()
script sc_public_events():
    pf_event_patrol[0].goes_to(5, false)
    pf_event_patrol[1].goes_to(6, false)
    for event in pf_event_countdown_dropship:
        event.arm()
    for event in pf_event_dropship_multipoint_fallen:
        event.arm()
    for event in pf_event_patrol:
        event.arm()
    for event in pf_event_pike_gang:
        event.arm()
    while true:
        sleep(1)
        if pf_event_countdown_dropship[0].pf_preset.po_event_countdown.is_due():
            bundle_96268dc5.make_room()
            pf_event_countdown_dropship[0].run()
            sleep(60)
            bundle_96268dc5.event_is_over()
        if pf_event_dropship_multipoint_fallen[0].pf_preset.po_event_dropship_multipoint.is_due():
            bundle_96268dc5.make_room()
            pf_event_dropship_multipoint_fallen[0].run()
            sleep(60)
            bundle_96268dc5.event_is_over()
        if pf_event_dropship_multipoint_fallen[1].pf_preset.po_event_dropship_multipoint.is_due():
            bundle_96268dc5.make_room()
            pf_event_dropship_multipoint_fallen[1].run()
            sleep(60)
            bundle_96268dc5.event_is_over()
        if pf_event_patrol[0].pf_preset.po_event_patrol.is_due():
            bundle_96268dc5.make_room()
            pf_event_patrol[0].run()
            sleep(60)
            bundle_96268dc5.event_is_over()
        if pf_event_patrol[1].pf_preset.po_event_patrol.is_due():
            bundle_96268dc5.make_room()
            pf_event_patrol[1].run()
            sleep(60)
            bundle_96268dc5.event_is_over()
        if pf_event_pike_gang[0].sq_event_pike[0].is_due():
            pf_event_pike_gang[0].run()
            sleep(60)
