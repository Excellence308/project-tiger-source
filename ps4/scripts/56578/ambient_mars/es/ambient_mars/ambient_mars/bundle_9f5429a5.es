# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_mars\ambient_mars\bundle_9f5429a5.es
#
# Mars, slice set 144: its public events (bundle 0x9f5429a5): the Warsat, 1, the target, 2, and
# the fight of two factions, 1 variations. When one comes, and which, is the host's to say
# (event_times.rs). Ours: 60 s from its end until the patrol's enemies come back. Not written: the
# bundle's other events. Generated (tools/script-host/tools/story-gen/events.mjs). Row: the names.
# The order of things is ours. Not Bungie's script.

@activity_bundle(0x9f5429a5)
encounter_handle bundle_75179c09
static_array<ambient_mars_event_warsat_drop_3, 1> pf_event_countdown_dropship
static_array<ambient_mars_event_target, 2> pf_event_patrol
static_array<ambient_mars_event_skirmish, 1> pf_event_skirmish

@startup()
script sc_public_events():
    pf_event_countdown_dropship[0].pf_point[2].comes_short()
    pf_event_patrol[0].goes_to(6, false)
    pf_event_patrol[1].goes_to(4, false)
    for event in pf_event_countdown_dropship:
        event.arm()
    for event in pf_event_patrol:
        event.arm()
    for event in pf_event_skirmish:
        event.arm()
    while true:
        sleep(1)
        if pf_event_countdown_dropship[0].pf_preset.po_event_countdown.is_due():
            bundle_75179c09.make_room()
            pf_event_countdown_dropship[0].run()
            sleep(60)
            bundle_75179c09.event_is_over()
        if pf_event_patrol[0].pf_preset.po_event_patrol.is_due():
            bundle_75179c09.make_room()
            pf_event_patrol[0].run()
            sleep(60)
            bundle_75179c09.event_is_over()
        if pf_event_patrol[1].pf_preset.po_event_patrol.is_due():
            bundle_75179c09.make_room()
            pf_event_patrol[1].run()
            sleep(60)
            bundle_75179c09.event_is_over()
        if pf_event_skirmish[0].pf_preset.po_event_skirmish_intro.is_due():
            bundle_75179c09.make_room()
            pf_event_skirmish[0].run()
            sleep(60)
            bundle_75179c09.event_is_over()
