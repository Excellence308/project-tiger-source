# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_mars\ambient_mars\bundle_c46e75ef.es
#
# Mars, slice set 192: its public events (bundle 0xc46e75ef): the Warsat, 1, and the target, 2
# variations. When one comes, and which, is the host's to say (event_times.rs). Ours: 60 s from
# its end until the patrol's enemies come back. Not written: the bundle's other events. Generated
# (tools/script-host/tools/story-gen/events.mjs). Row: the names. The order of things is ours. Not
# Bungie's script.

@activity_bundle(0xc46e75ef)
encounter_handle bundle_e41428a3
static_array<ambient_mars_event_warsat_only_3, 1> pf_event_countdown_dropship_only
static_array<ambient_mars_event_target, 2> pf_event_patrol

@startup()
script sc_public_events():
    pf_event_patrol[0].goes_to(5, false)
    pf_event_patrol[1].goes_to(8, false)
    for event in pf_event_countdown_dropship_only:
        event.arm()
    for event in pf_event_patrol:
        event.arm()
    while true:
        sleep(1)
        if pf_event_countdown_dropship_only[0].pf_preset.po_event_countdown.is_due():
            bundle_e41428a3.make_room()
            pf_event_countdown_dropship_only[0].run()
            sleep(60)
            bundle_e41428a3.event_is_over()
        if pf_event_patrol[0].pf_preset.po_event_patrol.is_due():
            bundle_e41428a3.make_room()
            pf_event_patrol[0].run()
            sleep(60)
            bundle_e41428a3.event_is_over()
        if pf_event_patrol[1].pf_preset.po_event_patrol.is_due():
            bundle_e41428a3.make_room()
            pf_event_patrol[1].run()
            sleep(60)
            bundle_e41428a3.event_is_over()
