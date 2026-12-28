# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_3d2fa81a.es
#
# The Cosmodrome, slice set 160: its public events (bundle 0x3d2fa81a): the target, 2, and the
# fight of two factions, 1 variations. When one comes, and which, is the host's to say
# (event_times.rs). Ours: 60 s from its end until the patrol's enemies come back. Not written: the
# bundle's other events. Generated (tools/script-host/tools/story-gen/events.mjs). Row: the names.
# The order of things is ours. Not Bungie's script.

@activity_bundle(0x3d2fa81a)
encounter_handle bundle_f447f610
static_array<ambient_cosmo_event_target, 2> pf_event_patrol
static_array<ambient_cosmo_event_skirmish, 1> pf_event_skirmish

@startup()
script sc_public_events():
    pf_event_patrol[0].goes_to(5, true)
    pf_event_patrol[1].goes_to(4, false)
    for event in pf_event_patrol:
        event.arm()
    for event in pf_event_skirmish:
        event.arm()
    while true:
        sleep(1)
        if pf_event_patrol[0].pf_preset.po_event_patrol.is_due():
            bundle_f447f610.make_room()
            pf_event_patrol[0].run()
            sleep(60)
            bundle_f447f610.event_is_over()
        if pf_event_patrol[1].pf_preset.po_event_patrol.is_due():
            bundle_f447f610.make_room()
            pf_event_patrol[1].run()
            sleep(60)
            bundle_f447f610.event_is_over()
        if pf_event_skirmish[0].pf_preset.po_event_skirmish_intro.is_due():
            bundle_f447f610.make_room()
            pf_event_skirmish[0].run()
            sleep(60)
            bundle_f447f610.event_is_over()
