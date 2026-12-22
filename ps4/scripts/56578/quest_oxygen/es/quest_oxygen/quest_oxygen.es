# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_oxygen\quest_oxygen.es
#
# A New Den (256). Phase and wave order are ours, inferred from 56578 names and slice membership.
# Fight the outer boss and then the gatehouse boss. The dropships and reinforcement prefabs are
# not scripted.
#
#   quest_oxygen_mission1.esp  oxygen_gatehouse_outer_goto_phase oxygen_goto_gatehouse_outer_objective
#   quest_oxygen_mission2.esp  oxygen_gatehouse_outer_main_phase oxygen_main_gatehouse_outer_objective
#   quest_oxygen_mission3.esp  oxygen_gatehouse_goto_phase  oxygen_goto_gatehouse_objective
#   quest_oxygen_mission4.esp  oxygen_gatehouse_main_phase  oxygen_main_gatehouse_objective
#
# A New Den (256). Phase and wave order are ours, inferred from 56578 names and slice membership.
# Fight the outer boss and then the gatehouse boss. The dropships and reinforcement prefabs are
# not scripted.

@activity_bundle("quest_oxygen")
# The region hashes and the start slice are the world table's (the start from its live capture,
# batch 2026-11b).
@activity("quest_oxygen")
@start_slice(0x2dec5fa8, "oxygen_gatehouse_outer_goto_phase")
@phase("oxygen_gatehouse_outer_goto_phase", 0x2dec5fa8)
@phase("oxygen_gatehouse_outer_main_phase", 0x47b101e0)
@phase("oxygen_gatehouse_goto_phase", 0x47b101e0)
@phase("oxygen_gatehouse_main_phase", 0xae6c430f)

quest_oxygen_mission1 oxygen_gatehouse_outer_goto_phase
quest_oxygen_mission2 oxygen_gatehouse_outer_main_phase
quest_oxygen_mission3 oxygen_gatehouse_goto_phase
quest_oxygen_mission4 oxygen_gatehouse_main_phase

@startup()
script ss_quest_oxygen():
    print("script startup")
    c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.pregame)
