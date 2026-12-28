# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_d2c22dcf.es
#
# The Cosmodrome, slice set 0: its public events (bundle 0xd2c22dcf): the Warsat, 1, and the fight
# of two factions, 1 variations. When one comes, and which, is the host's to say (event_times.rs).
# Ours: 60 s from its end until the patrol's enemies come back. Not written: the bundle's other
# events. Generated (tools/script-host/tools/story-gen/events.mjs). Row: the names. The order of
# things is ours. Not Bungie's script.

@activity_bundle(0xd2c22dcf)
encounter_handle bundle_34e80eed
static_array<ambient_cosmo_event_warsat_2factions, 1> pf_event_countdown_2factions
static_array<ambient_cosmo_event_skirmish, 1> pf_event_skirmish

@startup()
script sc_public_events():
    for event in pf_event_countdown_2factions:
        event.arm()
    for event in pf_event_skirmish:
        event.arm()
    while true:
        sleep(1)
        if pf_event_countdown_2factions[0].pf_preset.po_event_countdown.is_due():
            bundle_34e80eed.make_room()
            pf_event_countdown_2factions[0].run()
            sleep(60)
            bundle_34e80eed.event_is_over()
        if pf_event_skirmish[0].pf_preset.po_event_skirmish_intro.is_due():
            bundle_34e80eed.make_room()
            pf_event_skirmish[0].run()
            sleep(60)
            bundle_34e80eed.event_is_over()
