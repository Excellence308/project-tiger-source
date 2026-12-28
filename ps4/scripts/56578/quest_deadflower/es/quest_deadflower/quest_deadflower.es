# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_deadflower\quest_deadflower.es
#
# Dread Patrol (237). The way is destinypedia's (Dread Patrol): a beacon in the Hull Breach and
# the lookout, a beacon in the Mausoleum and the race, a beacon in the Hall of Souls and the Taken
# hunt in the Trenchway. The steps work as the patrol missions of their kind do; the order of the
# blights is ours.
#
#   quest_deadflower_mission1.esp  plant0sight_breach_phase     the first beacon, the lookout (the start)
#   quest_deadflower_mission2.esp  plant1_wall_phase            the second beacon
#   quest_deadflower_mission3.esp  race_wall_phase              the race for data
#   quest_deadflower_mission4.esp  plant2_core_phase            the third beacon
#   quest_deadflower_mission5.esp  takenhunt_shroud_phase       the Taken hunt, the end
#
# Dread Patrol (237). The way is destinypedia's (Dread Patrol): a beacon in the Hull Breach and
# the lookout, a beacon in the Mausoleum and the race, a beacon in the Hall of Souls and the Taken
# hunt in the Trenchway. The steps work as the patrol missions of their kind do; the order of the
# blights is ours.

@activity_bundle("quest_deadflower")
# The region hashes and the start slice are the world table's: slice set 8 is the start, 152 the
# Mausoleum (wall), core 72, shroud 128.
@activity("quest_deadflower")
@start_slice(0x2c0a62ee, "plant0sight_breach_phase")
@phase("plant0sight_breach_phase", 0x2c0a62ee)
@phase("plant1_wall_phase", 0x7db16db9)
@phase("race_wall_phase", 0x7db16db9)
@phase("plant2_core_phase", "core")
@phase("takenhunt_shroud_phase", "shroud")

quest_deadflower_mission1 plant0sight_breach_phase
quest_deadflower_mission2 plant1_wall_phase
quest_deadflower_mission3 race_wall_phase
quest_deadflower_mission4 plant2_core_phase
quest_deadflower_mission5 takenhunt_shroud_phase

@startup()
script ss_quest_deadflower():
    print("script startup")
    c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.pregame)
