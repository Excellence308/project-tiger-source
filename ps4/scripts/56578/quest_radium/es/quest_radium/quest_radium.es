# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_radium\quest_radium.es
#
# The First Firewall (world quest_radium; activity 263). The root starts nothing of its own: it
# declares the three phase rows of its bundle (the group 0x869be095, no name found for it) in the
# order they are played, and each phase is the mission file beside it. Authored for this project
# from the rows of the content export. There is one live capture of this world (Xbox 360, build
# 51539); it backs only the world's identity and its start slice. No objective timeline was taken
# from it: the order of the phases, objectives and slices is inferred from the row names (the
# phase rows are phase_radium_intro, phase_radium_main and phase_radium_boss; the export lists
# them main, boss, intro, so their order is read from the names and the objectives' (go to the
# terminal, go, kill) and is ours); the way to confirm it is a lab run. Every objective order and
# squad assignment here is ours or inferred.. It is not Bungie's script (see the README beside the
# scripts). There is no end phase row: the last phase completes the activity. The music and
# checkpoints are not written.
#
#   quest_radium_mission1.esp  phase_radium_intro       go to the terminal (the start)
#   quest_radium_mission2.esp  phase_radium_main        go through the ball
#   quest_radium_mission3.esp  phase_radium_boss        kill the minions, the end (inferred last)
#
# The encounters are the mission's own bundles (the ball's is served in slice set 8 and Rasputin's
# in 136; no other slice set of the world serves either); no name was found for either, so each is
# a file named for its group id. Which phase a squad belongs to and the order of the waves is ours
# (inferred from the row names; see the README). The mission's second bundle (0x1a6154a3: three
# music and light sequences, Rasputin's hall trigger and four volumes), the placement console of
# the door bundle of slice set 144 (0xbc9a36c7; its door is written), the action point of slice
# set 80 (0xe30bffb4) and the bundles the world's other slice sets serve (the public events) are
# not written.

@activity_bundle(0x869be095)
# The regions are the slice sets' own (FNV-1 of the name equals the region hash: ball is slice set
# 8 and rasputin 136). The first phase is played in slice set 88, the start slice of the live
# capture (activity 263 starts there in the world table; its region hash 0xe9d33edc has no name we
# found, so it is written as the hash). The world has 22 slice sets: the others are served by none
# of the phases and are not written.
# slices: the start slice is the live capture's; the phases' regions are inferred from the row names
@activity("quest_radium")
@start_slice(0xe9d33edc, "phase_radium_intro")
@phase("phase_radium_intro", 0xe9d33edc)
@phase("phase_radium_main", "ball")
@phase("phase_radium_boss", "rasputin")

quest_radium_mission1 phase_radium_intro
quest_radium_mission2 phase_radium_main
quest_radium_mission3 phase_radium_boss
encounter_handle bundle_1a6154a3  # recorded sequences

@startup()
script ss_quest_radium():
    print("script startup")
    c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.pregame)

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(c_lifetime_script_utilities.get_lifetime_sensor().is_over())
    bundle_1a6154a3.seq_music_outro.cue_start()
# end of recorded sequences
