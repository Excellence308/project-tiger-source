# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_apollo\quest_apollo\bundle_4e9dfa65.es
#
# The transit: the bundle 0x4e9dfa65 (slice set 192; no name found for it). Written: the three
# squads (forward_a_squad, forward_b_squad and rear_squad). The groups and their order are ours
# (inferred from the names). Not written: the Taken effect object, the AI objective's squad group.

@activity_bundle(0x4e9dfa65)
bool transit_done = false
squad forward_a_squad
squad forward_b_squad
squad rear_squad
objective ai_objective
quest_apollo_squadwait cw_0
quest_apollo_squadwait cw_1
quest_apollo_squadwait cw_2

def arm_squad(sq):
    sq.set_objective(ai_objective)

# The wait on a squad (ours, see quest_apollo_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == forward_a_squad:
        cw_0.mark()
    if sq == forward_b_squad:
        cw_1.mark()
    if sq == rear_squad:
        cw_2.mark()
    pass

def squad_gone(sq):
    if sq == forward_a_squad:
        return cw_0.gone(forward_a_squad, "forward_a_squad", false, "")
    if sq == forward_b_squad:
        return cw_1.gone(forward_b_squad, "forward_b_squad", false, "")
    if sq == rear_squad:
        return cw_2.gone(rear_squad, "rear_squad", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(forward_a_squad, "forward_a_squad", false, "") or held
        held = cw_1.observe(forward_b_squad, "forward_b_squad", false, "") or held
        held = cw_2.observe(rear_squad, "rear_squad", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("quest_apollo: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending():
            if idle_after([forward_a_squad, forward_b_squad, rear_squad], []) > 0:
                cw_0.give_up("forward_a_squad", forward_a_squad, false)
                cw_1.give_up("forward_b_squad", forward_b_squad, false)
                cw_2.give_up("rear_squad", rear_squad, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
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
    if sq == forward_a_squad:
        return cw_0.still_for()
    if sq == forward_b_squad:
        return cw_1.still_for()
    if sq == rear_squad:
        return cw_2.still_for()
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

def begin_transit():
    sc_transit.wake()

script sc_transit():
    place_squads([forward_a_squad, forward_b_squad], [])
    place_group([rear_squad])
    sleep_until(squads_dead([forward_a_squad, forward_b_squad], []))
    sleep_until(squads_dead([rear_squad], []))
    transit_done = true

def transit_cleared():
    return transit_done
