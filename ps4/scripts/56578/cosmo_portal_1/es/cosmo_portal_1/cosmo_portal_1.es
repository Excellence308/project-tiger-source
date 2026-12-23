# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\cosmo_portal_1\cosmo_portal_1.es
#
# The Devils' Lair (world cosmo_portal_1; activity 302 and the heroic, nightfall and playlist
# activities that name the same world). The root starts nothing of its own: it declares the eight
# phase rows of its bundle in the order of the number in their names, and each phase is the
# mission file beside it. Authored for this project from the rows of the content export and the
# order of a live capture's triggers (Xbox 360, build 51539); it is not Bungie's script. STAND-INS
# (ours), all of them: which squads belong to which step and the order of the waves; squads placed
# directly in place of their dropships; the tank and the boss as the kill that ends their step;
# the two doors opened after the tank; the console's fallback (180 s after the fight before it);
# every wait on squads but the boss's capped at 240 s; no hard wipe.
#
#   cosmo_portal_1_mission1.esp  phase00  the Rocket Yard: to the refinery
#   cosmo_portal_1_mission2.esp  phase01  the refinery: in to the laser grid
#   cosmo_portal_1_mission3.esp  phase02  the refinery: use the console, then hold while the Ghost scans
#   cosmo_portal_1_mission4.esp  phase03  the refinery: on to the tank
#   cosmo_portal_1_mission5.esp  phase04  the Devil Walker
#   cosmo_portal_1_mission6.esp  phase05  into the Lair: to Sepiks and past its guards
#   cosmo_portal_1_mission7.esp  phase06  Sepiks Prime
#   cosmo_portal_1_mission8.esp  phase07  the end of the strike
#
# The encounters are the strike's own bundles, each in the file named for its bundle (the FNV-1 of
# the file name is the bundle's group id; the export's bundle names were recovered that way).

@activity_bundle("cosmo_portal1_activity")
# The regions are the slice sets' own (FNV-1 of the names equals the region hashes: rocketyard is
# slice set 160, refinery 152, blast 16, ship 168), in the order the capture walks them. The start
# is the Rocket Yard (160), as the activity table says.
@activity("cosmo_portal_1")
@start_slice("rocketyard", "phase00")
@phase("phase00", "rocketyard")
@phase("phase01", "refinery")
@phase("phase02", "refinery")
@phase("phase03", "refinery")
@phase("phase04", "blast")
@phase("phase05", "ship")
@phase("phase06", "ship")
@phase("phase07", "ship")

cosmo_portal_1_mission1 phase00
cosmo_portal_1_mission2 phase01
cosmo_portal_1_mission3 phase02
cosmo_portal_1_mission4 phase03
cosmo_portal_1_mission5 phase04
cosmo_portal_1_mission6 phase05
cosmo_portal_1_mission7 phase06
cosmo_portal_1_mission8 phase07

@startup()
script ss_cosmo_portal_1():
    print("script startup")
    c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.pregame)
