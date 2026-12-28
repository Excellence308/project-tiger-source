# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_rook\mission_rook.es
#
# Pretender to the Throne (339). The way is destinypedia's (Pretender to the Throne): from the
# Mausoleum to the Founts, the Taken there, then Malok, who gets away. Which rows belong to which
# step and the order of the waves are ours, inferred from the names and the slice membership.
#
#   mission_rook_mission1.esp  phase_rook_goto_block        investigate the Taken threat (the start)
#   mission_rook_mission2.esp  phase_block_malok            eliminate the Taken, subdue Malok
#   mission_rook_mission3.esp  phase_block_post_boss        Malok is gone, the end
#
# Pretender to the Throne (339). The way is destinypedia's (Pretender to the Throne): from the
# Mausoleum to the Founts, the Taken there, then Malok, who gets away. Which rows belong to which
# step and the order of the waves are ours, inferred from the names and the slice membership.

@activity_bundle("mission_rook")
# The region hashes and the start slice are the world table's: slice set 152 is the start, block
# is 0.
@activity("mission_rook")
@start_slice(0x7db16db9, "phase_rook_goto_block")
@phase("phase_rook_goto_block", 0x7db16db9)
@phase("phase_block_malok", "block")
@phase("phase_block_post_boss", "block")

mission_rook_mission1 phase_rook_goto_block
mission_rook_mission2 phase_block_malok
mission_rook_mission3 phase_block_post_boss

@startup()
script ss_mission_rook():
    print("script startup")
    c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.pregame)
