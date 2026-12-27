# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_7c2845cf.es
#
# The Cosmodrome, slice set 96: its public events (bundle 0x7c2845cf), one after the other: the
# Fallen Walker, 3 variations. Capture: the first comes 465 s after the area's start. Ours: the
# order, and 480 s from one's end to the next. Not written: the bundle's other events. Generated
# (tools/script-host/tools/story-gen/events.mjs). Row: the names. The order of things is ours. Not
# Bungie's script.

@activity_bundle(0x7c2845cf)
encounter_handle bundle_eb6a66ed
static_array<ambient_cosmo_event_walker, 3> pf_event_tank_drop
int first_event = 465
int next_event = 480

@startup()
script sc_public_events():
    for event in pf_event_tank_drop:
        event.arm()
    sleep(first_event)
    while true:
        bundle_eb6a66ed.make_room()
        pf_event_tank_drop[0].run()
        bundle_eb6a66ed.event_is_over()
        sleep(next_event)
        bundle_eb6a66ed.make_room()
        pf_event_tank_drop[1].run()
        bundle_eb6a66ed.event_is_over()
        sleep(next_event)
        bundle_eb6a66ed.make_room()
        pf_event_tank_drop[2].run()
        bundle_eb6a66ed.event_is_over()
        sleep(next_event)
