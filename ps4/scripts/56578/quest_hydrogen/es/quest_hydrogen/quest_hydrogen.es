# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_hydrogen\quest_hydrogen.es
#
# The Prime's Path (244). Phase and wave order are ours, inferred from 56578 names and slice
# membership. Fight the gatehouse boss and the numbered warbase waves. Reinforcement flights are
# not scripted.
#
#   quest_hydrogen_mission1.esp  hydrogen_gatehouse_goto_phase hydrogen_goto_gatehouse_objective
#   quest_hydrogen_mission2.esp  hydrogen_gatehouse_main_phase hydrogen_main_gatehouse_objective
#   quest_hydrogen_mission3.esp  hydrogen_warbase_main_phase  hydrogen_main_warbase_objective
#   quest_hydrogen_mission4.esp  hydrogen_warbase_boss_phase  hydrogen_boss_warbase_objective
#
# The Prime's Path (244). Phase and wave order are ours, inferred from 56578 names and slice
# membership. Fight the gatehouse boss and the numbered warbase waves. Reinforcement flights are
# not scripted.

@activity_bundle("quest_hydrogen")
# The region hashes and the start slice are the world table's (the start from its live capture,
# batch 2026-11b).
@activity("quest_hydrogen")
@start_slice(0xae6c430f, "hydrogen_gatehouse_goto_phase")
@phase("hydrogen_gatehouse_goto_phase", 0xae6c430f)
@phase("hydrogen_gatehouse_main_phase", 0xae6c430f)
@phase("hydrogen_warbase_main_phase", 0xae6c430f)
@phase("hydrogen_warbase_boss_phase", 0x5300f932)

quest_hydrogen_mission1 hydrogen_gatehouse_goto_phase
quest_hydrogen_mission2 hydrogen_gatehouse_main_phase
quest_hydrogen_mission3 hydrogen_warbase_main_phase
quest_hydrogen_mission4 hydrogen_warbase_boss_phase

@startup()
script ss_quest_hydrogen():
    print("script startup")
    c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.pregame)
