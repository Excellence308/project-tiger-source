# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_hound\mission_hound\bundle_d8f569fa.es
#
# The bluff: the bundle 0xd8f569fa (slice set 8; no name found for it). Written: its five squads
# (two Vandal squads and three shank squads). Not written: the shield barrier, the enemy objective
# and the three triggers (their volumes carry other names).

@activity_bundle(0xd8f569fa)
bool bluff_done = false
squad hound_bluff_ext_vandal_2_squad
squad hound_bluff_ext_shank_1_squad
squad hound_bluff_ext_shank_3_squad
squad hound_bluff_ext_shank_3_squad_2
squad hound_bluff_ext_vandal_3_squad
objective hound_bluff_ext_enemy_obj
mission_hound_squadwait cw_0
mission_hound_squadwait cw_1
mission_hound_squadwait cw_2
mission_hound_squadwait cw_3
mission_hound_squadwait cw_4

def arm_squad(sq):
    sq.set_objective(hound_bluff_ext_enemy_obj)

# The wait on a squad (ours, see mission_hound_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == hound_bluff_ext_vandal_2_squad:
        cw_0.mark()
    if sq == hound_bluff_ext_shank_1_squad:
        cw_1.mark()
    if sq == hound_bluff_ext_shank_3_squad:
        cw_2.mark()
    if sq == hound_bluff_ext_shank_3_squad_2:
        cw_3.mark()
    if sq == hound_bluff_ext_vandal_3_squad:
        cw_4.mark()
    pass

def squad_gone(sq):
    if sq == hound_bluff_ext_vandal_2_squad:
        return cw_0.gone(hound_bluff_ext_vandal_2_squad, "hound_bluff_ext_vandal_2_squad", false, "")
    if sq == hound_bluff_ext_shank_1_squad:
        return cw_1.gone(hound_bluff_ext_shank_1_squad, "hound_bluff_ext_shank_1_squad", false, "")
    if sq == hound_bluff_ext_shank_3_squad:
        return cw_2.gone(hound_bluff_ext_shank_3_squad, "hound_bluff_ext_shank_3_squad", false, "")
    if sq == hound_bluff_ext_shank_3_squad_2:
        return cw_3.gone(hound_bluff_ext_shank_3_squad_2, "hound_bluff_ext_shank_3_squad_2", false, "")
    if sq == hound_bluff_ext_vandal_3_squad:
        return cw_4.gone(hound_bluff_ext_vandal_3_squad, "hound_bluff_ext_vandal_3_squad", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(hound_bluff_ext_vandal_2_squad, "hound_bluff_ext_vandal_2_squad", false, "") or held
        held = cw_1.observe(hound_bluff_ext_shank_1_squad, "hound_bluff_ext_shank_1_squad", false, "") or held
        held = cw_2.observe(hound_bluff_ext_shank_3_squad, "hound_bluff_ext_shank_3_squad", false, "") or held
        held = cw_3.observe(hound_bluff_ext_shank_3_squad_2, "hound_bluff_ext_shank_3_squad_2", false, "") or held
        held = cw_4.observe(hound_bluff_ext_vandal_3_squad, "hound_bluff_ext_vandal_3_squad", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_hound: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending():
            if idle_after([hound_bluff_ext_vandal_2_squad, hound_bluff_ext_shank_1_squad, hound_bluff_ext_shank_3_squad, hound_bluff_ext_shank_3_squad_2, hound_bluff_ext_vandal_3_squad], []) > 0:
                cw_0.give_up("hound_bluff_ext_vandal_2_squad", hound_bluff_ext_vandal_2_squad, true)
                cw_1.give_up("hound_bluff_ext_shank_1_squad", hound_bluff_ext_shank_1_squad, true)
                cw_2.give_up("hound_bluff_ext_shank_3_squad", hound_bluff_ext_shank_3_squad, true)
                cw_3.give_up("hound_bluff_ext_shank_3_squad_2", hound_bluff_ext_shank_3_squad_2, true)
                cw_4.give_up("hound_bluff_ext_vandal_3_squad", hound_bluff_ext_vandal_3_squad, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == hound_bluff_ext_vandal_2_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hound_bluff_ext_shank_1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hound_bluff_ext_shank_3_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hound_bluff_ext_shank_3_squad_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hound_bluff_ext_vandal_3_squad:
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
    if sq == hound_bluff_ext_vandal_2_squad:
        return cw_0.still_for()
    if sq == hound_bluff_ext_shank_1_squad:
        return cw_1.still_for()
    if sq == hound_bluff_ext_shank_3_squad:
        return cw_2.still_for()
    if sq == hound_bluff_ext_shank_3_squad_2:
        return cw_3.still_for()
    if sq == hound_bluff_ext_vandal_3_squad:
        return cw_4.still_for()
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

def begin_bluff():
    sc_bluff.wake()

script sc_bluff():
    place_squads([hound_bluff_ext_vandal_2_squad, hound_bluff_ext_shank_1_squad, hound_bluff_ext_shank_3_squad, hound_bluff_ext_shank_3_squad_2, hound_bluff_ext_vandal_3_squad], [])
    sleep_until(squads_dead([hound_bluff_ext_vandal_2_squad, hound_bluff_ext_shank_1_squad, hound_bluff_ext_shank_3_squad, hound_bluff_ext_shank_3_squad_2, hound_bluff_ext_vandal_3_squad], []))
    bluff_done = true

def bluff_cleared():
    return bluff_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return hound_bluff_ext_vandal_2_squad.area_entered()

# Every player of the party has been here (with one player: it has been here).
def passed():
    return hound_bluff_ext_vandal_2_squad.area_passed()
