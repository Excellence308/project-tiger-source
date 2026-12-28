# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_venus\ambient_venus\bundle_900b8f02.es
#
# Venus, slice set 80: its public events (bundle 0x900b8f02): the Vex's sacrifices, 3 variations.
# When one comes, and which, is the host's to say (event_times.rs). Ours: 60 s from its end until
# the patrol's enemies come back. Not written: the bundle's other events. Generated
# (tools/script-host/tools/story-gen/events.mjs). Row: the names. The order of things is ours. Not
# Bungie's script.

@activity_bundle(0x900b8f02)
encounter_handle bundle_b9d50318
static_array<ambient_venus_event_vex, 3> pf_event_vex_block

@startup()
script sc_public_events():
    for event in pf_event_vex_block:
        event.arm()
    while true:
        sleep(1)
        if pf_event_vex_block[0].pf_preset.po_event_vex_block.is_due():
            bundle_b9d50318.make_room()
            pf_event_vex_block[0].run()
            sleep(60)
            bundle_b9d50318.event_is_over()
        if pf_event_vex_block[1].pf_preset.po_event_vex_block.is_due():
            bundle_b9d50318.make_room()
            pf_event_vex_block[1].run()
            sleep(60)
            bundle_b9d50318.event_is_over()
        if pf_event_vex_block[2].pf_preset.po_event_vex_block.is_due():
            bundle_b9d50318.make_room()
            pf_event_vex_block[2].run()
            sleep(60)
            bundle_b9d50318.event_is_over()
