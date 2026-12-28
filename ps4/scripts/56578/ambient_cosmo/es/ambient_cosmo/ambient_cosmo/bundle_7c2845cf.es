# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_7c2845cf.es
#
# The Cosmodrome, slice set 96: its public events (bundle 0x7c2845cf): the Fallen Walker, 3
# variations. When one comes, and which, is the host's to say (event_times.rs). Ours: 60 s from
# its end until the patrol's enemies come back. Not written: the bundle's other events. Generated
# (tools/script-host/tools/story-gen/events.mjs). Row: the names. The order of things is ours. Not
# Bungie's script.

@activity_bundle(0x7c2845cf)
encounter_handle bundle_eb6a66ed
static_array<ambient_cosmo_event_walker, 3> pf_event_tank_drop

@startup()
script sc_public_events():
    for event in pf_event_tank_drop:
        event.arm()
    while true:
        sleep(1)
        if pf_event_tank_drop[0].pf_preset.po_event_tank.is_due():
            bundle_eb6a66ed.make_room()
            pf_event_tank_drop[0].run()
            sleep(60)
            bundle_eb6a66ed.event_is_over()
        if pf_event_tank_drop[1].pf_preset.po_event_tank.is_due():
            bundle_eb6a66ed.make_room()
            pf_event_tank_drop[1].run()
            sleep(60)
            bundle_eb6a66ed.event_is_over()
        if pf_event_tank_drop[2].pf_preset.po_event_tank.is_due():
            bundle_eb6a66ed.make_room()
            pf_event_tank_drop[2].run()
            sleep(60)
            bundle_eb6a66ed.event_is_over()
