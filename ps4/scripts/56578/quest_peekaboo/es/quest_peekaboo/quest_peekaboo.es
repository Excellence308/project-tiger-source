# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_peekaboo\quest_peekaboo.es
#
# Blighted Coven (261). Phase and wave order are ours, inferred from 56578 names and slice
# membership. The exterior blights use their defenders as a stand-in. Destruction is not reported
# here. Inside, clear the numbered groups and reach quarantine before the wizards.
#
#   quest_peekaboo_mission1.esp  exterior_phase               destroy_blights_objective
#   quest_peekaboo_mission2.esp  interior_phase               kill_taken_objective
#   quest_peekaboo_mission3.esp  blackout_phase               kill_wizards_objective
#
# Blighted Coven (261). Phase and wave order are ours, inferred from 56578 names and slice
# membership. The exterior blights use their defenders as a stand-in. Destruction is not reported
# here. Inside, clear the numbered groups and reach quarantine before the wizards.

@activity_bundle("quest_peekaboo")
# The region hashes and the start slice are the world table's (the start from its live capture,
# batch 2026-11b).
@activity("quest_peekaboo")
@start_slice(0x6aa103db, "exterior_phase")
@phase("exterior_phase", 0x6aa103db)
@phase("interior_phase", 0x6aa103db)
@phase("blackout_phase", 0x6aa103db)

quest_peekaboo_mission1 exterior_phase
quest_peekaboo_mission2 interior_phase
quest_peekaboo_mission3 blackout_phase
sequence dialog_20_10_sequence  # recorded sequences
sequence dialog_20_13_sequence  # recorded sequences
sequence dialog_30_10_sequence  # recorded sequences

@startup()
script ss_quest_peekaboo():
    print("script startup")
    c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.pregame)
