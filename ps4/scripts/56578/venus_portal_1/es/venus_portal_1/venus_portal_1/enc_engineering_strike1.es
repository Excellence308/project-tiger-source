# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_portal_1\venus_portal_1\enc_engineering_strike1.es
#
# The engineering floor above: the second floor's Fallen, placed with the first floor's
# (engineering_phase).

@activity_bundle("enc_engineering_strike1")
squad sq_floor2_fallen01
squad sq_floor2_fallen02
squad sq_floor2_fallen03
squad sq_floor2_fallen04
squad sq_floor2_fallen05
objective obj_engineering_strike

def arm_squad(sq):
    sq.set_objective(obj_engineering_strike)

def place_group(squads):
    for sq in squads:
        arm_squad(sq)
        sq.place()

def place_arrays(groups):
    for group in groups:
        for sq in group:
            arm_squad(sq)
            sq.place()

def place_squads(squads, groups):
    place_group(squads)
    place_arrays(groups)

def group_dead(squads):
    for sq in squads:
        if sq.alive_count() > 0:
            return false
    return true

def arrays_dead(groups):
    for group in groups:
        for sq in group:
            if sq.alive_count() > 0:
                return false
    return true

def squads_dead(squads, groups):
    return group_dead(squads) and arrays_dead(groups)

# Place a group (single squads and arrays of squads) and wait for it to be dead.
def fight(squads, groups):
    place_squads(squads, groups)
    sleep_until(squads_dead(squads, groups))

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall.
def wait_fall(boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive())

def begin_floor2():
    place_squads([sq_floor2_fallen01, sq_floor2_fallen02, sq_floor2_fallen03, sq_floor2_fallen04, sq_floor2_fallen05], [])
