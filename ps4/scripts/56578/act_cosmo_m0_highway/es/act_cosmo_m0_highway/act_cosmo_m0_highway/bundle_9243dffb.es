# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_cosmo_m0_highway\act_cosmo_m0_highway\bundle_9243dffb.es
#
# The graveyard: the bundle 0x9243dffb (slice set 96; no name found for it). Written: the six
# squads one run of the live capture (Xbox 360, build 51539) shows change after the party enters
# slice 96, in that order: the first drop, the sniper, the second drop and its b squad, the
# upgrade squad and the exit shanks. Not written: the six squads that never change in that run
# (the four dropships, the tank dropship and the drop-down), the ketch objects, the signal flare,
# the gantry, the ten triggers, the skiff passenger, the objective and the cinematic: that run
# does not show them change or nothing says what places them.

@activity_bundle(0x9243dffb)
bool graveyard_done = false
squad sq_fallen_m0_drop_1
objective obj_fallen_m0
squad sq_fallen_m0_sniper
squad sq_fallen_m0_drop_2
squad sq_fallen_m0_drop_2_b
squad sq_fallen_m0_upgrade
squad sq_fallen_m0_exit_shanks
act_cosmo_m0_highway_squadwait cw_0
act_cosmo_m0_highway_squadwait cw_1
act_cosmo_m0_highway_squadwait cw_2
act_cosmo_m0_highway_squadwait cw_3
act_cosmo_m0_highway_squadwait cw_4
act_cosmo_m0_highway_squadwait cw_5

def arm_squad(sq):
    sq.set_objective(obj_fallen_m0)

# The wait on a squad (ours, see act_cosmo_m0_highway_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_fallen_m0_drop_1:
        cw_0.mark()
    if sq == sq_fallen_m0_sniper:
        cw_1.mark()
    if sq == sq_fallen_m0_drop_2:
        cw_2.mark()
    if sq == sq_fallen_m0_drop_2_b:
        cw_3.mark()
    if sq == sq_fallen_m0_upgrade:
        cw_4.mark()
    if sq == sq_fallen_m0_exit_shanks:
        cw_5.mark()
    pass

def squad_gone(sq):
    if sq == sq_fallen_m0_drop_1:
        return cw_0.gone(sq_fallen_m0_drop_1, "sq_fallen_m0_drop_1", false, "")
    if sq == sq_fallen_m0_sniper:
        return cw_1.gone(sq_fallen_m0_sniper, "sq_fallen_m0_sniper", false, "")
    if sq == sq_fallen_m0_drop_2:
        return cw_2.gone(sq_fallen_m0_drop_2, "sq_fallen_m0_drop_2", false, "")
    if sq == sq_fallen_m0_drop_2_b:
        return cw_3.gone(sq_fallen_m0_drop_2_b, "sq_fallen_m0_drop_2_b", false, "")
    if sq == sq_fallen_m0_upgrade:
        return cw_4.gone(sq_fallen_m0_upgrade, "sq_fallen_m0_upgrade", false, "")
    if sq == sq_fallen_m0_exit_shanks:
        return cw_5.gone(sq_fallen_m0_exit_shanks, "sq_fallen_m0_exit_shanks", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_fallen_m0_drop_1, "sq_fallen_m0_drop_1", false, "") or held
        held = cw_1.observe(sq_fallen_m0_sniper, "sq_fallen_m0_sniper", false, "") or held
        held = cw_2.observe(sq_fallen_m0_drop_2, "sq_fallen_m0_drop_2", false, "") or held
        held = cw_3.observe(sq_fallen_m0_drop_2_b, "sq_fallen_m0_drop_2_b", false, "") or held
        held = cw_4.observe(sq_fallen_m0_upgrade, "sq_fallen_m0_upgrade", false, "") or held
        held = cw_5.observe(sq_fallen_m0_exit_shanks, "sq_fallen_m0_exit_shanks", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_cosmo_m0_highway: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending():
            if idle_after([sq_fallen_m0_drop_1, sq_fallen_m0_sniper, sq_fallen_m0_drop_2, sq_fallen_m0_drop_2_b, sq_fallen_m0_upgrade, sq_fallen_m0_exit_shanks], []) > 0:
                cw_0.give_up("sq_fallen_m0_drop_1", sq_fallen_m0_drop_1, false)
                cw_1.give_up("sq_fallen_m0_sniper", sq_fallen_m0_sniper, false)
                cw_2.give_up("sq_fallen_m0_drop_2", sq_fallen_m0_drop_2, true)
                cw_3.give_up("sq_fallen_m0_drop_2_b", sq_fallen_m0_drop_2_b, true)
                cw_4.give_up("sq_fallen_m0_upgrade", sq_fallen_m0_upgrade, true)
                cw_5.give_up("sq_fallen_m0_exit_shanks", sq_fallen_m0_exit_shanks, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_fallen_m0_drop_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_m0_drop_2_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_m0_upgrade:
        return sq.was_reported_alive() and sq.alive_count() > 0
    return false

def lone_up(squads, groups):
    for sq in squads:
        if lone(sq):
            return true
    for group in groups:
        for sq in group:
            if lone(sq):
                return true
    return false

# Ours: a fight that had a clock before, or the last fight of the world (never its boss), also goes on once nothing in it has changed for
# 180 s (no loss, no new body, no new squad; 240 s with one body left) while the party was in the area with nobody down
def squad_still(sq):
    if sq == sq_fallen_m0_drop_1:
        return cw_0.still_for()
    if sq == sq_fallen_m0_sniper:
        return cw_1.still_for()
    if sq == sq_fallen_m0_drop_2:
        return cw_2.still_for()
    if sq == sq_fallen_m0_drop_2_b:
        return cw_3.still_for()
    if sq == sq_fallen_m0_upgrade:
        return cw_4.still_for()
    if sq == sq_fallen_m0_exit_shanks:
        return cw_5.still_for()
    return -1

# the seconds without a change after which this fight counts as idle, once it has had them; 0 before
def idle_after(squads, groups):
    least = -1
    left = 0
    for sq in squads:
        v = squad_still(sq)
        if v >= 0 and (least < 0 or v < least):
            least = v
        if v >= 0 and v < 180:
            return 0
        if v >= 0 and sq.was_reported_alive():
            left = left + sq.alive_count()
    for group in groups:
        for sq in group:
            v = squad_still(sq)
            if v >= 0 and (least < 0 or v < least):
                least = v
            if v >= 0 and v < 180:
                return 0
            if v >= 0 and sq.was_reported_alive():
                left = left + sq.alive_count()
    if left != 1 and least >= 180:
        return 180
    if least >= 240:
        return 240
    return 0

def place_group(squads):
    for sq in squads:
        arm_squad(sq)
        carry_mark(sq)
        sq.place()

def place_arrays(groups):
    for group in groups:
        for sq in group:
            arm_squad(sq)
            carry_mark(sq)
            sq.place()

def place_squads(squads, groups):
    place_group(squads)
    place_arrays(groups)

def group_dead(squads):
    ok = true
    for sq in squads:
        if not squad_gone(sq):
            ok = false
    return ok

def arrays_dead(groups):
    ok = true
    for group in groups:
        for sq in group:
            if not squad_gone(sq):
                ok = false
    return ok

def squads_dead(squads, groups):
    a = group_dead(squads)
    b = arrays_dead(groups)
    return a and b

# Place a group (single squads and arrays of squads) and wait for it to be dead.
def fight(squads, groups):
    place_squads(squads, groups)
    sleep_until(squads_dead(squads, groups))

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall.
def wait_fall(boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive())

def begin_graveyard():
    sc_graveyard.wake()

script sc_graveyard():
    place_squads([sq_fallen_m0_drop_1], [])
    place_squads([sq_fallen_m0_sniper], [])
    place_squads([sq_fallen_m0_drop_2, sq_fallen_m0_drop_2_b], [])
    place_squads([sq_fallen_m0_upgrade], [])
    place_squads([sq_fallen_m0_exit_shanks], [])
    sleep_until(squads_dead([sq_fallen_m0_drop_1, sq_fallen_m0_sniper, sq_fallen_m0_drop_2, sq_fallen_m0_drop_2_b, sq_fallen_m0_upgrade, sq_fallen_m0_exit_shanks], []))
    graveyard_done = true

def graveyard_cleared():
    return graveyard_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_fallen_m0_drop_1.area_entered()
