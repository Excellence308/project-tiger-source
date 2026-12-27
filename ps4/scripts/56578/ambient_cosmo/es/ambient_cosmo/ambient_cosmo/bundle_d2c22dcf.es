# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_d2c22dcf.es
#
# The Cosmodrome, slice set 0: its public events (bundle 0xd2c22dcf), one after the other: the
# Warsat, 1 variation. Capture: the first comes 465 s after the area's start. Ours: the order, and
# 480 s from one's end to the next. Not written: the bundle's other events. Generated
# (tools/script-host/tools/story-gen/events.mjs). Row: the names. The order of things is ours. Not
# Bungie's script.

@activity_bundle(0xd2c22dcf)
encounter_handle bundle_34e80eed
static_array<ambient_cosmo_event_warsat_2factions, 1> pf_event_countdown_2factions
int first_event = 465
int next_event = 480

@startup()
script sc_public_events():
    for event in pf_event_countdown_2factions:
        event.arm()
    sleep(first_event)
    while true:
        bundle_34e80eed.make_room()
        pf_event_countdown_2factions[0].run()
        bundle_34e80eed.event_is_over()
        sleep(next_event)
