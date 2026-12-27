# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_cosmo_m0_highway\act_cosmo_m0_highway\bundle_062dd95d.es
#
# The hangar: the bundle 0x062dd95d (slice set 104; no name found for it). Written: the eight
# squads one run of the live capture (Xbox 360, build 51539) shows change, in that order: the
# gating squad and the three playership squads (slice 104, while the first hangar objective is
# active), the first and second hangar Fallen squads (slice 104), and the two initial squads (the
# entry to slice 105); and the mission's placement (obj_placement_m0_m05), which that run shows
# change as the first hangar objective starts. Not written: the placement's filter, the hangar
# objective, the gating and exit objects, the four triggers: that run does not show them change or
# nothing says what places them. The ship over the arena and its wires (o_ship, o_ship_wires) are
# created with the gating squad (ours: that run does not show them change).

@activity_bundle(0x062dd95d)
bool fallen_done = false
object o_ship
object o_ship_wires
squad sq_m0_fallen_gating
objective obj_m0_hangar_fallen
squad sq_ch1_fallen_on_playership_1
squad sq_ch1_fallen_on_playership_2
squad sq_ch1_fallen_on_playership_3
squad sq_m0_fallen_1
squad sq_m0_fallen_2
squad sq_m0_fallen_init
squad sq_m0_fallen_init_b
act_cosmo_m0_highway_placement obj_placement_m0_m05
act_cosmo_m0_highway_squadwait cw_0
act_cosmo_m0_highway_squadwait cw_1

def arm_squad(sq):
    sq.set_objective(obj_m0_hangar_fallen)

# The wait on a squad (ours, see act_cosmo_m0_highway_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_m0_fallen_1:
        cw_0.mark()
    if sq == sq_m0_fallen_2:
        cw_1.mark()
    pass

def squad_gone(sq):
    if sq == sq_m0_fallen_1:
        return cw_0.gone(sq_m0_fallen_1, "sq_m0_fallen_1", true, "in the last fight of this world, before its end")
    if sq == sq_m0_fallen_2:
        return cw_1.gone(sq_m0_fallen_2, "sq_m0_fallen_2", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_m0_fallen_1, "sq_m0_fallen_1", true, "in the last fight of this world, before its end") or held
        held = cw_1.observe(sq_m0_fallen_2, "sq_m0_fallen_2", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_cosmo_m0_highway: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending():
            if idle_after([sq_m0_fallen_1, sq_m0_fallen_2], []) > 0:
                cw_0.give_up("sq_m0_fallen_1", sq_m0_fallen_1, true)
                cw_1.give_up("sq_m0_fallen_2", sq_m0_fallen_2, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_m0_fallen_1:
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
    if sq == sq_m0_fallen_1:
        return cw_0.still_for()
    if sq == sq_m0_fallen_2:
        return cw_1.still_for()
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

def begin_gating():
    obj_placement_m0_m05.place()
    o_ship.create()
    o_ship_wires.create()
    sc_gating.wake()

script sc_gating():
    place_squads([sq_m0_fallen_gating], [])
    place_squads([sq_ch1_fallen_on_playership_1, sq_ch1_fallen_on_playership_2, sq_ch1_fallen_on_playership_3], [])

def begin_fallen():
    sc_fallen.wake()

script sc_fallen():
    place_squads([sq_m0_fallen_1], [])
    place_squads([sq_m0_fallen_2], [])
    sleep_until(squads_dead([sq_m0_fallen_1, sq_m0_fallen_2], []))
    fallen_done = true

def fallen_cleared():
    return fallen_done

def begin_outro():
    sc_outro.wake()

script sc_outro():
    place_squads([sq_m0_fallen_init, sq_m0_fallen_init_b], [])

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_m0_fallen_gating.area_entered()

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_m0_fallen_gating.area_passed()
