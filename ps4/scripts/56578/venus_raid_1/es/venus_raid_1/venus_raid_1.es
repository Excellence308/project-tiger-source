# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_raid_1\venus_raid_1.es
#
# The Vault of Glass (world venus_raid_1; activities 12, 13, 14, 619 and 623).
# The root starts nothing of its own: it declares the ten phase rows of its
# bundle in the order the raid is played, and each phase is the mission file
# beside it. Authored for this project from the row names of the content
# export, the order of the encounters in the reference notes and the community's
# description of the D1 raid; it is not Bungie's script (see the README beside
# the scripts). The bundle lists the phases alphabetically; the order below is
# ours, read from the reference notes (the order of the triggers, the hard-wipe
# windows) and the bundle names.
#
# The phase bundle's own name is not known (it is not the FNV-1 of
# venus_raid_1 or of any name tried), so the root names it by its group id.
#
#   venus_raid_1_mission1.esp   landing_phase01  Opening the Vault (Waking Ruins)
#   venus_raid_1_mission2.esp   bridge_phase00   the corridor and the way to the bridge
#   venus_raid_1_mission3.esp   bridge_phase01   the Confluxes
#   venus_raid_1_mission4.esp   bridge_phase02   the Oracles
#   venus_raid_1_mission5.esp   bridge_phase03   the Templar
#   venus_raid_1_mission6.esp   pit_phase01      the walk to the Gorgons
#   venus_raid_1_mission7.esp   pit_phase00      the Gorgons' Labyrinth
#   venus_raid_1_mission8.esp   throne_phase00   the jump
#   venus_raid_1_mission9.esp   throne_phase01   the Gatekeepers
#   venus_raid_1_mission10.esp  throne_phase02   Atheon
#
# The encounters are enc_<region>_<kind>.es, each in the bundle whose group id
# is the FNV-1 of its own file name (the export's bundle names were recovered
# that way).

@activity_bundle(0x43E66B43)
# The regions are the slice sets' own (FNV-1 of the names equals the region
# hashes: warp_ruins is slice set 224, baby_ruins 16, raid_bridge 128,
# raid_pit 136, raid_throne 144). The content starts the raid in warp_ruins
# (224), as the reference notes have it, not in plaza (120).
@activity("venus_raid_1")
@start_slice("warp_ruins", "landing_phase01")
@phase("landing_phase01", "warp_ruins")
@phase("bridge_phase00", "baby_ruins")
@phase("bridge_phase01", "raid_bridge")
@phase("bridge_phase02", "raid_bridge")
@phase("bridge_phase03", "raid_bridge")
@phase("pit_phase01", "raid_pit")
@phase("pit_phase00", "raid_pit")
@phase("throne_phase00", "raid_throne")
@phase("throne_phase01", "raid_throne")
@phase("throne_phase02", "raid_throne")

venus_raid_1_mission1 landing_phase01
venus_raid_1_mission2 bridge_phase00
venus_raid_1_mission3 bridge_phase01
venus_raid_1_mission4 bridge_phase02
venus_raid_1_mission5 bridge_phase03
venus_raid_1_mission6 pit_phase01
venus_raid_1_mission7 pit_phase00
venus_raid_1_mission8 throne_phase00
venus_raid_1_mission9 throne_phase01
venus_raid_1_mission10 throne_phase02
# Two effects every Guardian carries in the raid's own zones, and nowhere before
# them: what a Gorgon's gaze does to him, and what a long fall does.
hop_on ho_gaze_bridge
hop_on ho_gaze_pit
hop_on ho_gaze_throne
hop_on ho_falling_bridge
hop_on ho_falling_pit
hop_on ho_falling_throne
encounter_handle enc_raid_bridge
encounter_handle enc_raid_cavern
int wait_seconds = 45      # open value: a party that leaves somebody behind goes on after this

@startup()
script ss_venus_raid_1():
    print("script startup")
    ho_gaze_bridge.keep_all_players()
    ho_gaze_pit.keep_all_players()
    ho_gaze_throne.keep_all_players()
    ho_falling_bridge.keep_all_players()
    ho_falling_pit.keep_all_players()
    ho_falling_throne.keep_all_players()
    pit_phase00.shut()
    c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.pregame)

# The opening cannot see who has gone through the Vault's door: who stands at the far
# end of the corridor has. The monitor there is a row of the next phase.
@startup()
script ss_vault_entered():
    sleep_until(bridge_phase00.somebody_there())
    landing_phase01.party_is_in = true

# After a wipe the Confluxes and the Oracles begin again when the party is back in the
# Well. The monitor over the Well is a row of the corridor's phase, which they cannot
# read: the root does.
@startup()
script ss_party_in_well():
    while true:
        enc_raid_bridge.party_is_here = bridge_phase00.somebody_there()
        sleep(0.5)

# The bridge's scenery and the door out of the Well are built in the corridor's phase, which
# a run that starts at a later one never sees. Not from the fights themselves: a hard wipe
# would take away what its own phase had built.
@startup()
script ss_well_is_built():
    sleep_until(bridge_phase00.somebody_there(), 0.5)
    enc_raid_bridge.begin()

# The Labyrinth's door waits for the whole party. The monitor over its landing is a
# row of the next phase, which the walk before it cannot read: the root does.
@startup()
script ss_labyrinth_door():
    sleep_until(pit_phase00.somebody_there())
    sleep_until_timeout(pit_phase00.everybody_there(), wait_seconds)
    enc_raid_cavern.party_is_down = true
