# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_omen\mission_omen\bundle_66bd8c9f.es
#
# The Cabal ship: the bundle 0x66bd8c9f (slice set 8; no name found for it). Written: the squads
# one run of the live capture shows change, in that order: the initial Cabal squads (center,
# center deep, left, right), the initial Hive squads (center left, center right, left, right, rear
# anchor), the Hive thralls (left, center, right), the drop troops, the Cabal dropship, the Hive
# center reinforcements, and the miniboss with the two advance fodder squads. Not written: the
# second-tier squads (_t2), the rearguard phalanx, the invulnerability and half-damage hop-ons and
# filters, the two objective rows, the dropship's entry and exit command scripts and the firing
# areas and squad groups: one run of the live capture does not show them change and what places
# them is not in the rows.

@activity_bundle(0x66bd8c9f)
bool fight_done = false
squad sq_cabal_initial_center
squad sq_cabal_initial_center_deep
squad sq_cabal_initial_left
squad sq_cabal_initial_right
squad sq_hive_initial_center_left
squad sq_hive_initial_center_right
squad sq_hive_initial_left
squad sq_hive_initial_right
squad sq_hive_initial_rear_anchor
squad sq_hive_thrall_left
squad sq_hive_thrall_center
squad sq_hive_thrall_right
squad sq_cabal_drop_troops
squad sq_cabal_dropship
squad sq_hive_center_reinforcements
squad sq_cabal_miniboss
squad sq_cabal_advance_fodder_left
squad sq_cabal_advance_fodder_right
mission_omen_squadwait cw_0
mission_omen_squadwait cw_1
mission_omen_squadwait cw_2
mission_omen_squadwait cw_3
mission_omen_squadwait cw_4
mission_omen_squadwait cw_5
mission_omen_squadwait cw_6
mission_omen_squadwait cw_7
mission_omen_squadwait cw_8
mission_omen_squadwait cw_9
mission_omen_squadwait cw_10
mission_omen_squadwait cw_11
mission_omen_squadwait cw_12
mission_omen_squadwait cw_13
mission_omen_squadwait cw_14

def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_omen_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_cabal_initial_center:
        cw_0.mark()
    if sq == sq_cabal_initial_center_deep:
        cw_1.mark()
    if sq == sq_cabal_initial_left:
        cw_2.mark()
    if sq == sq_cabal_initial_right:
        cw_3.mark()
    if sq == sq_hive_initial_center_left:
        cw_4.mark()
    if sq == sq_hive_initial_center_right:
        cw_5.mark()
    if sq == sq_hive_initial_left:
        cw_6.mark()
    if sq == sq_hive_initial_right:
        cw_7.mark()
    if sq == sq_hive_initial_rear_anchor:
        cw_8.mark()
    if sq == sq_hive_thrall_left:
        cw_9.mark()
    if sq == sq_hive_thrall_center:
        cw_10.mark()
    if sq == sq_hive_thrall_right:
        cw_11.mark()
    if sq == sq_cabal_drop_troops:
        cw_12.mark()
    if sq == sq_cabal_dropship:
        cw_13.mark()
    if sq == sq_hive_center_reinforcements:
        cw_14.mark()
    pass

def squad_gone(sq):
    if sq == sq_cabal_initial_center:
        return cw_0.gone(sq_cabal_initial_center, "sq_cabal_initial_center", false, "")
    if sq == sq_cabal_initial_center_deep:
        return cw_1.gone(sq_cabal_initial_center_deep, "sq_cabal_initial_center_deep", false, "")
    if sq == sq_cabal_initial_left:
        return cw_2.gone(sq_cabal_initial_left, "sq_cabal_initial_left", false, "")
    if sq == sq_cabal_initial_right:
        return cw_3.gone(sq_cabal_initial_right, "sq_cabal_initial_right", false, "")
    if sq == sq_hive_initial_center_left:
        return cw_4.gone(sq_hive_initial_center_left, "sq_hive_initial_center_left", false, "")
    if sq == sq_hive_initial_center_right:
        return cw_5.gone(sq_hive_initial_center_right, "sq_hive_initial_center_right", false, "")
    if sq == sq_hive_initial_left:
        return cw_6.gone(sq_hive_initial_left, "sq_hive_initial_left", false, "")
    if sq == sq_hive_initial_right:
        return cw_7.gone(sq_hive_initial_right, "sq_hive_initial_right", false, "")
    if sq == sq_hive_initial_rear_anchor:
        return cw_8.gone(sq_hive_initial_rear_anchor, "sq_hive_initial_rear_anchor", false, "")
    if sq == sq_hive_thrall_left:
        return cw_9.gone(sq_hive_thrall_left, "sq_hive_thrall_left", false, "")
    if sq == sq_hive_thrall_center:
        return cw_10.gone(sq_hive_thrall_center, "sq_hive_thrall_center", false, "")
    if sq == sq_hive_thrall_right:
        return cw_11.gone(sq_hive_thrall_right, "sq_hive_thrall_right", false, "")
    if sq == sq_cabal_drop_troops:
        return cw_12.gone(sq_cabal_drop_troops, "sq_cabal_drop_troops", false, "")
    if sq == sq_cabal_dropship:
        return cw_13.skip("sq_cabal_dropship")
    if sq == sq_hive_center_reinforcements:
        return cw_14.gone(sq_hive_center_reinforcements, "sq_hive_center_reinforcements", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_cabal_initial_center, "sq_cabal_initial_center", false, "") or held
        held = cw_1.observe(sq_cabal_initial_center_deep, "sq_cabal_initial_center_deep", false, "") or held
        held = cw_2.observe(sq_cabal_initial_left, "sq_cabal_initial_left", false, "") or held
        held = cw_3.observe(sq_cabal_initial_right, "sq_cabal_initial_right", false, "") or held
        held = cw_4.observe(sq_hive_initial_center_left, "sq_hive_initial_center_left", false, "") or held
        held = cw_5.observe(sq_hive_initial_center_right, "sq_hive_initial_center_right", false, "") or held
        held = cw_6.observe(sq_hive_initial_left, "sq_hive_initial_left", false, "") or held
        held = cw_7.observe(sq_hive_initial_right, "sq_hive_initial_right", false, "") or held
        held = cw_8.observe(sq_hive_initial_rear_anchor, "sq_hive_initial_rear_anchor", false, "") or held
        held = cw_9.observe(sq_hive_thrall_left, "sq_hive_thrall_left", false, "") or held
        held = cw_10.observe(sq_hive_thrall_center, "sq_hive_thrall_center", false, "") or held
        held = cw_11.observe(sq_hive_thrall_right, "sq_hive_thrall_right", false, "") or held
        held = cw_12.observe(sq_cabal_drop_troops, "sq_cabal_drop_troops", false, "") or held
        held = cw_14.observe(sq_hive_center_reinforcements, "sq_hive_center_reinforcements", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_omen: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_14.pending():
            if idle_after([sq_cabal_initial_center, sq_cabal_initial_center_deep, sq_cabal_initial_left, sq_cabal_initial_right, sq_hive_initial_center_left, sq_hive_initial_center_right, sq_hive_initial_left, sq_hive_initial_right, sq_hive_initial_rear_anchor, sq_hive_thrall_left, sq_hive_thrall_center, sq_hive_thrall_right, sq_cabal_drop_troops, sq_hive_center_reinforcements], []) > 0:
                cw_0.give_up("sq_cabal_initial_center", sq_cabal_initial_center, false)
                cw_1.give_up("sq_cabal_initial_center_deep", sq_cabal_initial_center_deep, true)
                cw_2.give_up("sq_cabal_initial_left", sq_cabal_initial_left, false)
                cw_3.give_up("sq_cabal_initial_right", sq_cabal_initial_right, false)
                cw_4.give_up("sq_hive_initial_center_left", sq_hive_initial_center_left, true)
                cw_5.give_up("sq_hive_initial_center_right", sq_hive_initial_center_right, false)
                cw_6.give_up("sq_hive_initial_left", sq_hive_initial_left, false)
                cw_7.give_up("sq_hive_initial_right", sq_hive_initial_right, false)
                cw_8.give_up("sq_hive_initial_rear_anchor", sq_hive_initial_rear_anchor, false)
                cw_9.give_up("sq_hive_thrall_left", sq_hive_thrall_left, true)
                cw_10.give_up("sq_hive_thrall_center", sq_hive_thrall_center, true)
                cw_11.give_up("sq_hive_thrall_right", sq_hive_thrall_right, true)
                cw_12.give_up("sq_cabal_drop_troops", sq_cabal_drop_troops, true)
                cw_14.give_up("sq_hive_center_reinforcements", sq_hive_center_reinforcements, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_cabal_initial_center_deep:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hive_initial_center_left:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hive_thrall_left:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hive_thrall_center:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hive_thrall_right:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cabal_drop_troops:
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
    if sq == sq_cabal_initial_center:
        return cw_0.still_for()
    if sq == sq_cabal_initial_center_deep:
        return cw_1.still_for()
    if sq == sq_cabal_initial_left:
        return cw_2.still_for()
    if sq == sq_cabal_initial_right:
        return cw_3.still_for()
    if sq == sq_hive_initial_center_left:
        return cw_4.still_for()
    if sq == sq_hive_initial_center_right:
        return cw_5.still_for()
    if sq == sq_hive_initial_left:
        return cw_6.still_for()
    if sq == sq_hive_initial_right:
        return cw_7.still_for()
    if sq == sq_hive_initial_rear_anchor:
        return cw_8.still_for()
    if sq == sq_hive_thrall_left:
        return cw_9.still_for()
    if sq == sq_hive_thrall_center:
        return cw_10.still_for()
    if sq == sq_hive_thrall_right:
        return cw_11.still_for()
    if sq == sq_cabal_drop_troops:
        return cw_12.still_for()
    if sq == sq_hive_center_reinforcements:
        return cw_14.still_for()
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

def begin_fight():
    sc_fight.wake()

# The squads in the order one run of the live capture shows them change; the placement is ours, the order is capture.
script sc_fight():
    place_squads([sq_cabal_initial_center], [])
    place_squads([sq_cabal_initial_center_deep], [])
    place_squads([sq_cabal_initial_left], [])
    place_squads([sq_cabal_initial_right], [])
    place_squads([sq_hive_initial_center_left], [])
    place_squads([sq_hive_initial_center_right], [])
    place_squads([sq_hive_initial_left], [])
    place_squads([sq_hive_initial_right], [])
    place_squads([sq_hive_initial_rear_anchor], [])
    place_squads([sq_hive_thrall_left], [])
    place_squads([sq_hive_thrall_center], [])
    place_squads([sq_hive_thrall_right], [])
    place_squads([sq_cabal_drop_troops], [])
    place_squads([sq_cabal_dropship], [])
    place_squads([sq_hive_center_reinforcements], [])
    sleep_until(squads_dead([sq_cabal_initial_center, sq_cabal_initial_center_deep, sq_cabal_initial_left, sq_cabal_initial_right, sq_hive_initial_center_left, sq_hive_initial_center_right, sq_hive_initial_left, sq_hive_initial_right, sq_hive_initial_rear_anchor, sq_hive_thrall_left, sq_hive_thrall_center, sq_hive_thrall_right, sq_cabal_drop_troops, sq_cabal_dropship, sq_hive_center_reinforcements], []))
    fight_done = true


def fight_cleared():
    return fight_done

def place_advance():
    place_squads([sq_cabal_miniboss], [])
    place_squads([sq_cabal_advance_fodder_left], [])
    place_squads([sq_cabal_advance_fodder_right], [])
