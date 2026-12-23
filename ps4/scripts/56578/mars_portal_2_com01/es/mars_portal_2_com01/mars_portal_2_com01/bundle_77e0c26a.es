# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mars_portal_2_com01\mars_portal_2_com01\bundle_77e0c26a.es
#
# The mesa's own bundle (group id 0x77e0c26a, no name found for it; slice set 112, the start
# slice): only what phase00 uses of it, the garage's console (rows pf_obj_mesa_garage_placement,
# whose object carries the identifier of the phase objective's object) and the garage's player
# monitor (pm_strike2_mesa_garage). The phase script decides when they are used.

@activity_bundle(0x77e0c26a)
player_monitor pm_strike2_mesa_garage
mars_portal_2_com01_interact pf_obj_mesa_garage_placement

def arm_console():
    pf_obj_mesa_garage_placement.arm()

def console_used():
    return pf_obj_mesa_garage_placement.used()

def party_at_garage():
    return pm_strike2_mesa_garage.get_count() > 0

def disarm_console():
    pf_obj_mesa_garage_placement.disarm()
