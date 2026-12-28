# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_mars\ambient_mars\bundle_ad076d44.es
#
# Mars, slice set 112: its public events (bundle 0xad076d44): the target, 2 variations. When one
# comes, and which, is the host's to say (event_times.rs). Ours: 60 s from its end until the
# patrol's enemies come back. Not written: the bundle's other events. Generated
# (tools/script-host/tools/story-gen/events.mjs). Row: the names. The order of things is ours. Not
# Bungie's script.

@activity_bundle(0xad076d44)
encounter_handle bundle_77e0c26a
static_array<ambient_mars_event_target, 2> pf_event_patrol

@startup()
script sc_public_events():
    pf_event_patrol[0].goes_to(7, false)
    pf_event_patrol[1].goes_to(8, false)
    for event in pf_event_patrol:
        event.arm()
    while true:
        sleep(1)
        if pf_event_patrol[0].pf_preset.po_event_patrol.is_due():
            bundle_77e0c26a.make_room()
            pf_event_patrol[0].run()
            sleep(60)
            bundle_77e0c26a.event_is_over()
        if pf_event_patrol[1].pf_preset.po_event_patrol.is_due():
            bundle_77e0c26a.make_room()
            pf_event_patrol[1].run()
            sleep(60)
            bundle_77e0c26a.event_is_over()
