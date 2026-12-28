# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_kingpin\strike_kingpin\strike_kingpin_lowercitadel.es
#
# The lower citadel: the encounter of goto_lowercitadel, in the bundle
# strike_kingpin_lowercitadel (group id 0x6795a4ee, slice set 40, region lowercitadel). The
# Taken landing squad and the four Taken squads, at the volume the party enters by
# (pt_lc_enter). The bundle holds a Hive twin of the squads (sq_hive, sq_hive_landing) and a
# second objective for it (obj_hive_lowercitadel): only the Taken ones are placed, which of the
# two the strike plays is open. Authored from the row names; the order of the squads is ours.
# Not written: the two Fallen dropship prefabs (their pilots and objectives), the five blight
# prefabs, the Taken effect object and the kill volumes.

@activity_bundle("strike_kingpin_lowercitadel")
bool fight_done = false
static_array<squad, 4> sq_taken
squad sq_landing
trigger_volume tv_lc_enter
player_trigger pt_lc_enter bind(tv_lc_enter)
strike_kingpin_squadwait cw_0
strike_kingpin_squadwait cw_1
strike_kingpin_squadwait cw_2
strike_kingpin_squadwait cw_3
strike_kingpin_squadwait cw_4

# The wait on a squad (ours, see strike_kingpin_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_landing:
        cw_0.mark()
    if sq == sq_taken[0]:
        cw_1.mark()
    if sq == sq_taken[1]:
        cw_2.mark()
    if sq == sq_taken[2]:
        cw_3.mark()
    if sq == sq_taken[3]:
        cw_4.mark()
    pass

def squad_gone(sq):
    if sq == sq_landing:
        return cw_0.gone(sq_landing, "sq_landing", false, "")
    if sq == sq_taken[0]:
        return cw_1.gone(sq_taken[0], "sq_taken[0]", false, "")
    if sq == sq_taken[1]:
        return cw_2.gone(sq_taken[1], "sq_taken[1]", false, "")
    if sq == sq_taken[2]:
        return cw_3.gone(sq_taken[2], "sq_taken[2]", false, "")
    if sq == sq_taken[3]:
        return cw_4.gone(sq_taken[3], "sq_taken[3]", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_landing, "sq_landing", false, "") or held
        held = cw_1.observe(sq_taken[0], "sq_taken[0]", false, "") or held
        held = cw_2.observe(sq_taken[1], "sq_taken[1]", false, "") or held
        held = cw_3.observe(sq_taken[2], "sq_taken[2]", false, "") or held
        held = cw_4.observe(sq_taken[3], "sq_taken[3]", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_kingpin: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending():
            if idle_after([sq_landing, sq_taken[0], sq_taken[1], sq_taken[2], sq_taken[3]], []) > 0:
                cw_0.give_up("sq_landing", sq_landing, true)
                cw_1.give_up("sq_taken[0]", sq_taken[0], true)
                cw_2.give_up("sq_taken[1]", sq_taken[1], false)
                cw_3.give_up("sq_taken[2]", sq_taken[2], true)
                cw_4.give_up("sq_taken[3]", sq_taken[3], false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_landing:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken[2]:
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
    if sq == sq_landing:
        return cw_0.still_for()
    if sq == sq_taken[0]:
        return cw_1.still_for()
    if sq == sq_taken[1]:
        return cw_2.still_for()
    if sq == sq_taken[2]:
        return cw_3.still_for()
    if sq == sq_taken[3]:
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
        carry_mark(sq)
        sq.place()

def group_dead(squads):
    ok = true
    for sq in squads:
        if not squad_gone(sq):
            ok = false
    return ok

# Place a group and wait for it to be dead.
def fight(squads):
    place_group(squads)
    sleep_until(group_dead(squads))

def begin_fight():
    sc_fight.wake()

script sc_fight():
    pt_lc_enter.reset()
    sleep_until(pt_lc_enter.is_triggered())
    place_group([sq_landing])
    place_group([sq_taken[1]])
    sleep_until(group_dead([sq_landing]))
    place_group([sq_taken[0]])
    sleep_until(group_dead([sq_taken[0], sq_taken[1]]))
    fight([sq_taken[2], sq_taken[3]])
    fight_done = true

def fight_cleared():
    return fight_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_taken[0].area_entered()

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_taken[0].area_passed()
