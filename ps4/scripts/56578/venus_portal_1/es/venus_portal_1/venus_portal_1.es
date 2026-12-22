# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_portal_1\venus_portal_1.es
#
# The Nexus (world venus_portal_1; activity 309 and the strike activities that name the same
# world). The root starts nothing of its own: it declares the five phase rows of its bundle in the
# order they are played. The order and the slice sets are those of the live capture of this strike
# (Xbox 360, build 51539); the order inside a phase and every delay are stand-ins.
#
#   venus_portal_1_mission1.esp  engineering_phase        engineering: the floors and the squads to kill
#   venus_portal_1_mission2.esp  engineering_trans_phase  the way on to the dig site
#   venus_portal_1_mission3.esp  dig_site_phase           the dig site
#   venus_portal_1_mission4.esp  ruins_phase              the ruins: the waves and the boss
#   venus_portal_1_mission5.esp  end_phase                the end of the strike
#
# The encounters are the strike's own bundles, each in the file named for its bundle (the FNV-1 of
# the file name is the bundle's group id; the export's bundle names were recovered that way).

@activity_bundle("strike_1_activity")
# The regions are the slice sets' own (FNV-1 of the names equals the region hashes: dig_site is
# slice set 40, engineering 56, vex_ruins 216; slice set 120 has no name found and is written as
# its region hash). The capture starts in 120 and moves 120, 56, 40, 216.
@activity("venus_portal_1")
@start_slice(0x1AD5E415, "engineering_phase")
@phase("engineering_phase", 0x1AD5E415)
@phase("engineering_trans_phase", "engineering")
@phase("dig_site_phase", "dig_site")
@phase("ruins_phase", "vex_ruins")
@phase("end_phase", "vex_ruins")

venus_portal_1_mission1 engineering_phase
venus_portal_1_mission2 engineering_trans_phase
venus_portal_1_mission3 dig_site_phase
venus_portal_1_mission4 ruins_phase
venus_portal_1_mission5 end_phase

@startup()
script ss_venus_portal_1():
    print("script startup")
    c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.pregame)
