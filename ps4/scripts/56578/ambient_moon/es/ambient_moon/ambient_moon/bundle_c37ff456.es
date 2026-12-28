# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_moon\ambient_moon\bundle_c37ff456.es
#
# The Moon, slice set 48: its public events (bundle 0xc37ff456): the Warsat, 2, the Fallen Walker,
# 1, and the target, 1 variations. When one comes, and which, is the host's to say
# (event_times.rs). Ours: 60 s from its end until the patrol's enemies come back. Not written: the
# bundle's other events. Generated (tools/script-host/tools/story-gen/events.mjs). Row: the names.
# The order of things is ours. Not Bungie's script.

@activity_bundle(0xc37ff456)
encounter_handle bundle_c4e501ec
static_array<ambient_moon_event_warsat_drop_3, 1> pf_event_countdown_dropship
static_array<ambient_moon_event_warsat_only_3, 1> pf_event_countdown_dropship_only
static_array<ambient_moon_event_walker, 1> pf_event_tank_drop
static_array<ambient_moon_event_target, 1> pf_event_patrol

@startup()
script sc_public_events():
    pf_event_patrol[0].goes_to(4, false)
    for event in pf_event_countdown_dropship:
        event.arm()
    for event in pf_event_countdown_dropship_only:
        event.arm()
    for event in pf_event_tank_drop:
        event.arm()
    for event in pf_event_patrol:
        event.arm()
    while true:
        sleep(1)
        if pf_event_countdown_dropship[0].pf_preset.po_event_countdown.is_due():
            bundle_c4e501ec.make_room()
            pf_event_countdown_dropship[0].run()
            sleep(60)
            bundle_c4e501ec.event_is_over()
        if pf_event_countdown_dropship_only[0].pf_preset.po_event_countdown.is_due():
            bundle_c4e501ec.make_room()
            pf_event_countdown_dropship_only[0].run()
            sleep(60)
            bundle_c4e501ec.event_is_over()
        if pf_event_tank_drop[0].pf_preset.po_event_tank.is_due():
            bundle_c4e501ec.make_room()
            pf_event_tank_drop[0].run()
            sleep(60)
            bundle_c4e501ec.event_is_over()
        if pf_event_patrol[0].pf_preset.po_event_patrol.is_due():
            bundle_c4e501ec.make_room()
            pf_event_patrol[0].run()
            sleep(60)
            bundle_c4e501ec.event_is_over()
