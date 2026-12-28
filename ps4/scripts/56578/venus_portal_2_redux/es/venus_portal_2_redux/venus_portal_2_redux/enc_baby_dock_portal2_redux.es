# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_portal_2_redux\venus_portal_2_redux\enc_baby_dock_portal2_redux.es
#
# The back of the dock: the encounter of phase_technogod_goto_redux, in the bundle
# enc_baby_dock_portal2_redux. Structure and flow are our base world's (venus_portal_2:
# the back at the ledge and the bottom, the mid squads); the rows differ: the
# reworked world has the back in Fallen and Taken variants (and no Vex here), the
# mid squads in plain and Taken variants, and six hover bikes (sq_pike[0..5]) the base
# lacks. The base's sq_center is gone. Both the plain (Fallen, as the base) and the
# Taken squads are played; the order is ours. Not written: the AI objective, the
# squad group (the row lists no children), the props, the pikes (the rows give no
# flow for them: placed with the mid squads).

@activity_bundle("enc_baby_dock_portal2_redux")
bool back_done = false
squad sq_back_anchor_ledge
squad sq_back_ledge
squad sq_back_anchor_bottom
squad sq_back_bottom
squad sq_mid_snipers
squad sq_mid01
squad sq_mid02
squad sq_mid_anchor
squad sq_back_taken_anchor_ledge
squad sq_back_taken_ledge
squad sq_back_taken_anchor_bottom
squad sq_back_taken_bottom
squad sq_back_fallen_anchor_ledge
squad sq_back_fallen_ledge
squad sq_back_fallen_anchor_bottom
squad sq_back_fallen_bottom
squad sq_mid_taken_snipers
squad sq_mid_taken01
squad sq_mid_taken02
squad sq_mid_taken_anchor
static_array<squad, 6> sq_pike
venus_portal_2_redux_squadwait cw_0
venus_portal_2_redux_squadwait cw_1
venus_portal_2_redux_squadwait cw_2
venus_portal_2_redux_squadwait cw_3
venus_portal_2_redux_squadwait cw_4
venus_portal_2_redux_squadwait cw_5
venus_portal_2_redux_squadwait cw_6
venus_portal_2_redux_squadwait cw_7
venus_portal_2_redux_squadwait cw_8
venus_portal_2_redux_squadwait cw_9
venus_portal_2_redux_squadwait cw_10
venus_portal_2_redux_squadwait cw_11
venus_portal_2_redux_squadwait cw_12
venus_portal_2_redux_squadwait cw_13
venus_portal_2_redux_squadwait cw_14
venus_portal_2_redux_squadwait cw_15
venus_portal_2_redux_squadwait cw_16
venus_portal_2_redux_squadwait cw_17
venus_portal_2_redux_squadwait cw_18
venus_portal_2_redux_squadwait cw_19

# The wait on a squad (ours, see venus_portal_2_redux_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_back_anchor_ledge:
        cw_0.mark()
    if sq == sq_back_ledge:
        cw_1.mark()
    if sq == sq_back_taken_anchor_ledge:
        cw_2.mark()
    if sq == sq_back_taken_ledge:
        cw_3.mark()
    if sq == sq_back_fallen_anchor_ledge:
        cw_4.mark()
    if sq == sq_back_fallen_ledge:
        cw_5.mark()
    if sq == sq_back_anchor_bottom:
        cw_6.mark()
    if sq == sq_back_bottom:
        cw_7.mark()
    if sq == sq_back_taken_anchor_bottom:
        cw_8.mark()
    if sq == sq_back_taken_bottom:
        cw_9.mark()
    if sq == sq_back_fallen_anchor_bottom:
        cw_10.mark()
    if sq == sq_back_fallen_bottom:
        cw_11.mark()
    if sq == sq_mid_snipers:
        cw_12.mark()
    if sq == sq_mid_taken_snipers:
        cw_13.mark()
    if sq == sq_mid01:
        cw_14.mark()
    if sq == sq_mid02:
        cw_15.mark()
    if sq == sq_mid_anchor:
        cw_16.mark()
    if sq == sq_mid_taken01:
        cw_17.mark()
    if sq == sq_mid_taken02:
        cw_18.mark()
    if sq == sq_mid_taken_anchor:
        cw_19.mark()
    pass

def squad_gone(sq):
    if sq == sq_back_anchor_ledge:
        return cw_0.gone(sq_back_anchor_ledge, "sq_back_anchor_ledge", false, "")
    if sq == sq_back_ledge:
        return cw_1.gone(sq_back_ledge, "sq_back_ledge", false, "")
    if sq == sq_back_taken_anchor_ledge:
        return cw_2.gone(sq_back_taken_anchor_ledge, "sq_back_taken_anchor_ledge", false, "")
    if sq == sq_back_taken_ledge:
        return cw_3.gone(sq_back_taken_ledge, "sq_back_taken_ledge", false, "")
    if sq == sq_back_fallen_anchor_ledge:
        return cw_4.gone(sq_back_fallen_anchor_ledge, "sq_back_fallen_anchor_ledge", false, "")
    if sq == sq_back_fallen_ledge:
        return cw_5.gone(sq_back_fallen_ledge, "sq_back_fallen_ledge", false, "")
    if sq == sq_back_anchor_bottom:
        return cw_6.gone(sq_back_anchor_bottom, "sq_back_anchor_bottom", false, "")
    if sq == sq_back_bottom:
        return cw_7.gone(sq_back_bottom, "sq_back_bottom", false, "")
    if sq == sq_back_taken_anchor_bottom:
        return cw_8.gone(sq_back_taken_anchor_bottom, "sq_back_taken_anchor_bottom", false, "")
    if sq == sq_back_taken_bottom:
        return cw_9.gone(sq_back_taken_bottom, "sq_back_taken_bottom", false, "")
    if sq == sq_back_fallen_anchor_bottom:
        return cw_10.gone(sq_back_fallen_anchor_bottom, "sq_back_fallen_anchor_bottom", false, "")
    if sq == sq_back_fallen_bottom:
        return cw_11.gone(sq_back_fallen_bottom, "sq_back_fallen_bottom", false, "")
    if sq == sq_mid_snipers:
        return cw_12.gone(sq_mid_snipers, "sq_mid_snipers", false, "")
    if sq == sq_mid_taken_snipers:
        return cw_13.gone(sq_mid_taken_snipers, "sq_mid_taken_snipers", false, "")
    if sq == sq_mid01:
        return cw_14.gone(sq_mid01, "sq_mid01", false, "")
    if sq == sq_mid02:
        return cw_15.gone(sq_mid02, "sq_mid02", false, "")
    if sq == sq_mid_anchor:
        return cw_16.gone(sq_mid_anchor, "sq_mid_anchor", false, "")
    if sq == sq_mid_taken01:
        return cw_17.gone(sq_mid_taken01, "sq_mid_taken01", false, "")
    if sq == sq_mid_taken02:
        return cw_18.gone(sq_mid_taken02, "sq_mid_taken02", false, "")
    if sq == sq_mid_taken_anchor:
        return cw_19.gone(sq_mid_taken_anchor, "sq_mid_taken_anchor", false, "")
    return sq.alive_count() == 0

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_back_anchor_ledge:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_back_taken_anchor_ledge:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_back_fallen_anchor_ledge:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_back_anchor_bottom:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_back_bottom:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_back_taken_anchor_bottom:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_back_taken_bottom:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_back_fallen_anchor_bottom:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_back_fallen_bottom:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_mid02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_mid_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_mid_taken02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_mid_taken_anchor:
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
    if sq == sq_back_anchor_ledge:
        return cw_0.still_for()
    if sq == sq_back_ledge:
        return cw_1.still_for()
    if sq == sq_back_taken_anchor_ledge:
        return cw_2.still_for()
    if sq == sq_back_taken_ledge:
        return cw_3.still_for()
    if sq == sq_back_fallen_anchor_ledge:
        return cw_4.still_for()
    if sq == sq_back_fallen_ledge:
        return cw_5.still_for()
    if sq == sq_back_anchor_bottom:
        return cw_6.still_for()
    if sq == sq_back_bottom:
        return cw_7.still_for()
    if sq == sq_back_taken_anchor_bottom:
        return cw_8.still_for()
    if sq == sq_back_taken_bottom:
        return cw_9.still_for()
    if sq == sq_back_fallen_anchor_bottom:
        return cw_10.still_for()
    if sq == sq_back_fallen_bottom:
        return cw_11.still_for()
    if sq == sq_mid_snipers:
        return cw_12.still_for()
    if sq == sq_mid_taken_snipers:
        return cw_13.still_for()
    if sq == sq_mid01:
        return cw_14.still_for()
    if sq == sq_mid02:
        return cw_15.still_for()
    if sq == sq_mid_anchor:
        return cw_16.still_for()
    if sq == sq_mid_taken01:
        return cw_17.still_for()
    if sq == sq_mid_taken02:
        return cw_18.still_for()
    if sq == sq_mid_taken_anchor:
        return cw_19.still_for()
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

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_back_anchor_ledge, "sq_back_anchor_ledge", false, "") or held
        held = cw_1.observe(sq_back_ledge, "sq_back_ledge", false, "") or held
        held = cw_2.observe(sq_back_taken_anchor_ledge, "sq_back_taken_anchor_ledge", false, "") or held
        held = cw_3.observe(sq_back_taken_ledge, "sq_back_taken_ledge", false, "") or held
        held = cw_4.observe(sq_back_fallen_anchor_ledge, "sq_back_fallen_anchor_ledge", false, "") or held
        held = cw_5.observe(sq_back_fallen_ledge, "sq_back_fallen_ledge", false, "") or held
        held = cw_6.observe(sq_back_anchor_bottom, "sq_back_anchor_bottom", false, "") or held
        held = cw_7.observe(sq_back_bottom, "sq_back_bottom", false, "") or held
        held = cw_8.observe(sq_back_taken_anchor_bottom, "sq_back_taken_anchor_bottom", false, "") or held
        held = cw_9.observe(sq_back_taken_bottom, "sq_back_taken_bottom", false, "") or held
        held = cw_10.observe(sq_back_fallen_anchor_bottom, "sq_back_fallen_anchor_bottom", false, "") or held
        held = cw_11.observe(sq_back_fallen_bottom, "sq_back_fallen_bottom", false, "") or held
        held = cw_12.observe(sq_mid_snipers, "sq_mid_snipers", false, "") or held
        held = cw_13.observe(sq_mid_taken_snipers, "sq_mid_taken_snipers", false, "") or held
        held = cw_14.observe(sq_mid01, "sq_mid01", false, "") or held
        held = cw_15.observe(sq_mid02, "sq_mid02", false, "") or held
        held = cw_16.observe(sq_mid_anchor, "sq_mid_anchor", false, "") or held
        held = cw_17.observe(sq_mid_taken01, "sq_mid_taken01", false, "") or held
        held = cw_18.observe(sq_mid_taken02, "sq_mid_taken02", false, "") or held
        held = cw_19.observe(sq_mid_taken_anchor, "sq_mid_taken_anchor", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("venus_portal_2_redux: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending():
            if idle_after([sq_back_anchor_ledge, sq_back_ledge, sq_back_taken_anchor_ledge, sq_back_taken_ledge, sq_back_fallen_anchor_ledge, sq_back_fallen_ledge, sq_back_anchor_bottom, sq_back_bottom, sq_back_taken_anchor_bottom, sq_back_taken_bottom, sq_back_fallen_anchor_bottom, sq_back_fallen_bottom, sq_mid_snipers, sq_mid_taken_snipers, sq_mid01, sq_mid02, sq_mid_anchor, sq_mid_taken01, sq_mid_taken02, sq_mid_taken_anchor], []) > 0:
                cw_0.give_up("sq_back_anchor_ledge", sq_back_anchor_ledge, true)
                cw_1.give_up("sq_back_ledge", sq_back_ledge, false)
                cw_2.give_up("sq_back_taken_anchor_ledge", sq_back_taken_anchor_ledge, true)
                cw_3.give_up("sq_back_taken_ledge", sq_back_taken_ledge, false)
                cw_4.give_up("sq_back_fallen_anchor_ledge", sq_back_fallen_anchor_ledge, true)
                cw_5.give_up("sq_back_fallen_ledge", sq_back_fallen_ledge, false)
                cw_6.give_up("sq_back_anchor_bottom", sq_back_anchor_bottom, true)
                cw_7.give_up("sq_back_bottom", sq_back_bottom, true)
                cw_8.give_up("sq_back_taken_anchor_bottom", sq_back_taken_anchor_bottom, true)
                cw_9.give_up("sq_back_taken_bottom", sq_back_taken_bottom, true)
                cw_10.give_up("sq_back_fallen_anchor_bottom", sq_back_fallen_anchor_bottom, true)
                cw_11.give_up("sq_back_fallen_bottom", sq_back_fallen_bottom, true)
                cw_12.give_up("sq_mid_snipers", sq_mid_snipers, false)
                cw_13.give_up("sq_mid_taken_snipers", sq_mid_taken_snipers, false)
                cw_14.give_up("sq_mid01", sq_mid01, false)
                cw_15.give_up("sq_mid02", sq_mid02, true)
                cw_16.give_up("sq_mid_anchor", sq_mid_anchor, true)
                cw_17.give_up("sq_mid_taken01", sq_mid_taken01, false)
                cw_18.give_up("sq_mid_taken02", sq_mid_taken02, true)
                cw_19.give_up("sq_mid_taken_anchor", sq_mid_taken_anchor, true)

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

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall.
def wait_fall(boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive())

def begin_back():
    sc_back.wake()

script sc_back():
    fight([sq_back_anchor_ledge, sq_back_ledge, sq_back_taken_anchor_ledge, sq_back_taken_ledge, sq_back_fallen_anchor_ledge, sq_back_fallen_ledge])
    fight([sq_back_anchor_bottom, sq_back_bottom, sq_back_taken_anchor_bottom, sq_back_taken_bottom, sq_back_fallen_anchor_bottom, sq_back_fallen_bottom])
    place_group([sq_mid_snipers, sq_mid_taken_snipers])
    place_group([sq_mid_taken01, sq_mid_taken02, sq_mid_taken_anchor])
    sleep_until(group_dead([sq_mid_snipers, sq_mid_taken_snipers]))
    place_group([sq_mid01, sq_mid02, sq_mid_anchor])
    sleep_until(group_dead([sq_mid01, sq_mid02, sq_mid_anchor, sq_mid_taken01, sq_mid_taken02, sq_mid_taken_anchor]))
    place_group([sq_pike[0], sq_pike[1], sq_pike[2], sq_pike[3], sq_pike[4], sq_pike[5]])
    back_done = true

def back_cleared():
    return back_done
