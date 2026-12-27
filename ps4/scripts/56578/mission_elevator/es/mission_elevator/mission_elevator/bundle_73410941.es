# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_elevator\mission_elevator\bundle_73410941.es
#
# The ship: the bundle 0x73410941 (slice set 168; no name found for it). Written: the squads one
# run of the live capture shows change, in that order: the right psion squad, then the left. Not
# written: the snipers, the anchors, the psion spawn trigger and volume, the hangar door object
# (its device is ordered), the Taken fx object, the kill volumes, the firing areas and the squad
# group: one run of the live capture does not show them change and what places them is not in the
# rows.

@activity_bundle(0x73410941)
bool psions_done = false
device hangar_door_device_v2
squad psion_right_squad
squad psion_left_squad
objective mission_elevator_ship_objective
mission_elevator_squadwait cw_0
mission_elevator_squadwait cw_1

def arm_squad(sq):
    sq.set_objective(mission_elevator_ship_objective)

# The wait on a squad (ours, see mission_elevator_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == psion_right_squad:
        cw_0.mark()
    if sq == psion_left_squad:
        cw_1.mark()
    pass

def squad_gone(sq):
    if sq == psion_right_squad:
        return cw_0.gone(psion_right_squad, "psion_right_squad", false, "")
    if sq == psion_left_squad:
        return cw_1.gone(psion_left_squad, "psion_left_squad", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(psion_right_squad, "psion_right_squad", false, "") or held
        held = cw_1.observe(psion_left_squad, "psion_left_squad", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_elevator: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending():
            if idle_after([psion_right_squad, psion_left_squad], []) > 0:
                cw_0.give_up("psion_right_squad", psion_right_squad, true)
                cw_1.give_up("psion_left_squad", psion_left_squad, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == psion_right_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == psion_left_squad:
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
    if sq == psion_right_squad:
        return cw_0.still_for()
    if sq == psion_left_squad:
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

def open_hangar_door():
    hangar_door_device_v2.set_device_position(1)

def begin_psions():
    sc_psions.wake()

script sc_psions():
    place_squads([psion_right_squad], [])
    place_squads([psion_left_squad], [])
    sleep_until(squads_dead([psion_right_squad, psion_left_squad], []))
    psions_done = true

def psions_cleared():
    return psions_done
