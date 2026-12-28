# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_venus\ambient_venus\bundle_5617fd19.es
#
# Venus, slice set 72: its public events (bundle 0x5617fd19): the extraction crews, 1, the Fallen
# Walker, 1, and the band of Pikes, 1 variations. When one comes, and which, is the host's to say
# (event_times.rs). Ours: 60 s from its end until the patrol's enemies come back. Not written: the
# bundle's other events. Generated (tools/script-host/tools/story-gen/events.mjs). Row: the names.
# The order of things is ours. Not Bungie's script.

@activity_bundle(0x5617fd19)
encounter_handle bundle_b63afda3
static_array<ambient_venus_event_crews_3, 1> pf_event_dropship_multipoint_fallen
static_array<ambient_venus_event_walker, 1> pf_event_tank_drop
static_array<ambient_venus_event_pikes, 1> pf_event_pike_gang

@startup()
script sc_public_events():
    for event in pf_event_dropship_multipoint_fallen:
        event.arm()
    for event in pf_event_tank_drop:
        event.arm()
    for event in pf_event_pike_gang:
        event.arm()
    while true:
        sleep(1)
        if pf_event_dropship_multipoint_fallen[0].pf_preset.po_event_dropship_multipoint.is_due():
            bundle_b63afda3.make_room()
            pf_event_dropship_multipoint_fallen[0].run()
            sleep(60)
            bundle_b63afda3.event_is_over()
        if pf_event_tank_drop[0].pf_preset.po_event_tank.is_due():
            bundle_b63afda3.make_room()
            pf_event_tank_drop[0].run()
            sleep(60)
            bundle_b63afda3.event_is_over()
        if pf_event_pike_gang[0].sq_event_pike[0].is_due():
            pf_event_pike_gang[0].run()
            sleep(60)
