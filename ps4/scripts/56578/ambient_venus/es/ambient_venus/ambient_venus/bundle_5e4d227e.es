# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_venus\ambient_venus\bundle_5e4d227e.es
#
# Venus, slice set 32: its public events (bundle 0x5e4d227e): the target, 2, and the Vex's
# sacrifices, 3 variations. When one comes, and which, is the host's to say (event_times.rs).
# Ours: 60 s from its end until the patrol's enemies come back. Not written: the bundle's other
# events. Generated (tools/script-host/tools/story-gen/events.mjs). Row: the names. The order of
# things is ours. Not Bungie's script.

@activity_bundle(0x5e4d227e)
encounter_handle bundle_e7880c24
static_array<ambient_venus_event_target, 2> pf_event_patrol
static_array<ambient_venus_event_vex, 3> pf_event_vex_block

@startup()
script sc_public_events():
    pf_event_patrol[0].goes_to(7, false)
    pf_event_patrol[1].goes_to(8, false)
    for event in pf_event_patrol:
        event.arm()
    for event in pf_event_vex_block:
        event.arm()
    while true:
        sleep(1)
        if pf_event_patrol[0].pf_preset.po_event_patrol.is_due():
            bundle_e7880c24.make_room()
            pf_event_patrol[0].run()
            sleep(60)
            bundle_e7880c24.event_is_over()
        if pf_event_patrol[1].pf_preset.po_event_patrol.is_due():
            bundle_e7880c24.make_room()
            pf_event_patrol[1].run()
            sleep(60)
            bundle_e7880c24.event_is_over()
        if pf_event_vex_block[0].pf_preset.po_event_vex_block.is_due():
            bundle_e7880c24.make_room()
            pf_event_vex_block[0].run()
            sleep(60)
            bundle_e7880c24.event_is_over()
        if pf_event_vex_block[1].pf_preset.po_event_vex_block.is_due():
            bundle_e7880c24.make_room()
            pf_event_vex_block[1].run()
            sleep(60)
            bundle_e7880c24.event_is_over()
        if pf_event_vex_block[2].pf_preset.po_event_vex_block.is_due():
            bundle_e7880c24.make_room()
            pf_event_vex_block[2].run()
            sleep(60)
            bundle_e7880c24.event_is_over()
