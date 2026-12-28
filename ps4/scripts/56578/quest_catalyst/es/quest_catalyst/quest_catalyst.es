# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_catalyst\quest_catalyst.es
#
# Entropy's Pinnacle (227, 228, 535). The way is destinypedia's (Entropy's Pinnacle): the juncture
# with its lift, the spire, the Echo of Oryx. Which rows belong to which step and the order of the
# waves are ours, inferred from the names and the slice membership.
#
#   quest_catalyst_mission1.esp  complex_phase                the way to the juncture (the start)
#   quest_catalyst_mission2.esp  lower_tower_phase            the juncture: the Taken hold the lift
#   quest_catalyst_mission3.esp  tower_blocks_phase           the climb over the vanishing platforms
#   quest_catalyst_mission4.esp  tower_platform_phase         destroy the Taken on the platforms
#   quest_catalyst_mission5.esp  tower_boss_phase             destroy the Echo, the end
#
# Entropy's Pinnacle (227, 228, 535). The way is destinypedia's (Entropy's Pinnacle): the juncture
# with its lift, the spire, the Echo of Oryx. Which rows belong to which step and the order of the
# waves are ours, inferred from the names and the slice membership.

@activity_bundle("quest_catalyst")
# The region hashes and the start slice are the world table's: slice set 24 is the start,
# lower_tower is 96 and tower 192.
@activity("quest_catalyst")
@start_slice(0x8e80d8be, "complex_phase")
@phase("complex_phase", 0x8e80d8be)
@phase("lower_tower_phase", "lower_tower")
@phase("tower_blocks_phase", "tower")
@phase("tower_platform_phase", "tower")
@phase("tower_boss_phase", "tower")

quest_catalyst_mission1 complex_phase
quest_catalyst_mission2 lower_tower_phase
quest_catalyst_mission3 tower_blocks_phase
quest_catalyst_mission4 tower_platform_phase
quest_catalyst_mission5 tower_boss_phase

@startup()
script ss_quest_catalyst():
    print("script startup")
    c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.pregame)
