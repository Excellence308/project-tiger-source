# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_venus\ambient_venus\bundle_6b779e60.es
#
# Venus, slice set 120: its public events (bundle 0x6b779e60): the fight of two factions, 1
# variation. When one comes, and which, is the host's to say (event_times.rs). Ours: 60 s from its
# end until the patrol's enemies come back. Not written: the bundle's other events. Generated
# (tools/script-host/tools/story-gen/events.mjs). Row: the names. The order of things is ours. Not
# Bungie's script.

@activity_bundle(0x6b779e60)
encounter_handle bundle_8cc31436
static_array<ambient_venus_event_skirmish, 1> pf_event_skirmish

@startup()
script sc_public_events():
    for event in pf_event_skirmish:
        event.arm()
    while true:
        sleep(1)
        if pf_event_skirmish[0].pf_preset.po_event_skirmish_intro.is_due():
            bundle_8cc31436.make_room()
            pf_event_skirmish[0].run()
            sleep(60)
            bundle_8cc31436.event_is_over()
