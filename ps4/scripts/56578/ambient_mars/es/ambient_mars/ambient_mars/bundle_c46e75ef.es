# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_mars\ambient_mars\bundle_c46e75ef.es
#
# Mars, slice set 192: its public events (bundle 0xc46e75ef), one after the other: the Warsat, 1
# variation. Capture: the first comes 465 s after the area's start. Ours: the order, and 480 s
# from one's end to the next. Not written: the bundle's other events. Generated
# (tools/script-host/tools/story-gen/events.mjs). Row: the names. The order of things is ours. Not
# Bungie's script.

@activity_bundle(0xc46e75ef)
encounter_handle bundle_e41428a3
static_array<ambient_mars_event_warsat_only_3, 1> pf_event_countdown_dropship_only
int first_event = 465
int next_event = 480

@startup()
script sc_public_events():
    for event in pf_event_countdown_dropship_only:
        event.arm()
    sleep(first_event)
    while true:
        bundle_e41428a3.make_room()
        pf_event_countdown_dropship_only[0].run()
        bundle_e41428a3.event_is_over()
        sleep(next_event)
