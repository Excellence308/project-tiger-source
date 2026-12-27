# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_moon\ambient_moon\bundle_c37ff456.es
#
# The Moon, slice set 48: its public events (bundle 0xc37ff456), one after the other: the Warsat,
# 2, and the Fallen Walker, 1 variations. Capture: the first comes 465 s after the area's start.
# Ours: the order, and 480 s from one's end to the next. Not written: the bundle's other events.
# Generated (tools/script-host/tools/story-gen/events.mjs). Row: the names. The order of things is
# ours. Not Bungie's script.

@activity_bundle(0xc37ff456)
encounter_handle bundle_c4e501ec
static_array<ambient_moon_event_warsat_drop_3, 1> pf_event_countdown_dropship
static_array<ambient_moon_event_warsat_only_3, 1> pf_event_countdown_dropship_only
static_array<ambient_moon_event_walker, 1> pf_event_tank_drop
int first_event = 465
int next_event = 480

@startup()
script sc_public_events():
    for event in pf_event_countdown_dropship:
        event.arm()
    for event in pf_event_countdown_dropship_only:
        event.arm()
    for event in pf_event_tank_drop:
        event.arm()
    sleep(first_event)
    while true:
        bundle_c4e501ec.make_room()
        pf_event_countdown_dropship[0].run()
        bundle_c4e501ec.event_is_over()
        sleep(next_event)
        bundle_c4e501ec.make_room()
        pf_event_countdown_dropship_only[0].run()
        bundle_c4e501ec.event_is_over()
        sleep(next_event)
        bundle_c4e501ec.make_room()
        pf_event_tank_drop[0].run()
        bundle_c4e501ec.event_is_over()
        sleep(next_event)
