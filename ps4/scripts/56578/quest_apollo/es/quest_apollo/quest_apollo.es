# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_apollo\quest_apollo.es
#
# Tenebrous Tunnels (world quest_apollo; activity 225). The root starts nothing of its own: it
# declares the seven phase rows of its bundle (named quest_apollo: the FNV-1 of that name is the
# bundle's group id) in the order they are played, and each phase is the mission file beside it.
# Authored for this project from the rows of the content export. There is one live capture of this
# world (Xbox 360, build 51539); it backs only the world's identity and its start slice. No
# objective timeline was taken from it: the order of the phases, objectives and slices is inferred
# from the row names (the phase rows are transit, lobby_a, lobby_b, subway, catacombs, uppergarden
# and uppergarden_scan, and the regions of the encounter bundles carry the same names (transit,
# lobby, subway, catacombs, uppergarden); the export lists the phases in no order; which of the
# four objectives (track_taken, chase_shade, kill_taken, scan_gate) belongs to which phase is
# ours); the way to confirm it is a lab run. Every objective order and squad assignment here is
# ours or inferred.. It is not Bungie's script (see the README beside the scripts). There is no
# end phase row: the last phase completes the activity. The sequences and music and checkpoints
# are not written.
#
#   quest_apollo_mission1.esp  transit_phase                track the Taken in transit (the start)
#   quest_apollo_mission2.esp  lobby_a_phase                the lobby, first fight
#   quest_apollo_mission3.esp  lobby_b_phase                the lobby, second fight
#   quest_apollo_mission4.esp  subway_phase                 the subway
#   quest_apollo_mission5.esp  catacombs_phase              chase the Shade
#   quest_apollo_mission6.esp  uppergarden_phase            kill the Taken
#   quest_apollo_mission7.esp  uppergarden_scan_phase       scan the gate, the end (inferred last)
#
# The encounters are the mission's own bundles (one per region, each served in its own slice set
# only: transit 192, lobby 96, subway 176, catacombs 32 and uppergarden 200); no name was found
# for any, so each is a file named for its group id. Which phase a squad belongs to and the order
# of the groups is ours (inferred from the row names; see the README). The mission's dialogue
# sequences and music and the bundles the world's other slice sets serve (the public events) are
# not written.

@activity_bundle("quest_apollo")
# The regions are the slice sets' own (FNV-1 of the name equals the region hash: transit is slice
# set 192, lobby 96, subway 176, catacombs 32 and uppergarden 200). Slice set 192 is the start
# slice of the live capture (activity 225 starts there in the world table) and serves the transit
# bundle. The world has 29 slice sets: the others are served by none of the phases and are not
# written.
# slices: the start slice is the live capture's; the phases' regions are the names of their phase rows (inferred)
@activity("quest_apollo")
@start_slice("transit", "transit_phase")
@phase("transit_phase", "transit")
@phase("lobby_a_phase", "lobby")
@phase("lobby_b_phase", "lobby")
@phase("subway_phase", "subway")
@phase("catacombs_phase", "catacombs")
@phase("uppergarden_phase", "uppergarden")
@phase("uppergarden_scan_phase", "uppergarden")

quest_apollo_mission1 transit_phase
quest_apollo_mission2 lobby_a_phase
quest_apollo_mission3 lobby_b_phase
quest_apollo_mission4 subway_phase
quest_apollo_mission5 catacombs_phase
quest_apollo_mission6 uppergarden_phase
quest_apollo_mission7 uppergarden_scan_phase

# flags every player holds for the whole activity (recorded; no name found for them)
activity_flag player1_activity_flag
sequence dialog_20_10_sequence  # recorded sequences
sequence dialog_40_10_sequence  # recorded sequences

@startup()
script ss_quest_apollo():
    print("script startup")
    player1_activity_flag.import_only_bind("0x1364ECDD")
    player1_activity_flag.activate()
    c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.pregame)
