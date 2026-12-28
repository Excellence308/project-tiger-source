# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_portal_2\venus_portal_2\enc_baby_dock_portal2.es
#
# The back of the dock: the encounter of phase_technogod_goto, in the bundle
# enc_baby_dock_portal2 (slice set 8). Nine squads (the back at the ledge and at the
# bottom, the centre, the mid snipers and the mid squads with an anchor) and the
# props. Authored from the row names; the order is ours. Not written: the AI
# objective, the squad group (the row lists no children) and the props.

@activity_bundle("enc_baby_dock_portal2")
bool back_done = false
squad sq_back_anchor_ledge
squad sq_back_ledge
squad sq_back_anchor_bottom
squad sq_back_bottom
squad sq_center
squad sq_mid_snipers
squad sq_mid01
squad sq_mid02
squad sq_mid_anchor
venus_portal_2_squadwait cw_0
venus_portal_2_squadwait cw_1
venus_portal_2_squadwait cw_2
venus_portal_2_squadwait cw_3
venus_portal_2_squadwait cw_4
venus_portal_2_squadwait cw_5
venus_portal_2_squadwait cw_6
venus_portal_2_squadwait cw_7
venus_portal_2_squadwait cw_8

# The wait on a squad (ours, see venus_portal_2_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
static_array<object, 15> candy_dynamic_objects
def carry_mark(sq):
    if sq == sq_back_anchor_ledge:
        cw_0.mark()
    if sq == sq_back_ledge:
        cw_1.mark()
    if sq == sq_back_anchor_bottom:
        cw_2.mark()
    if sq == sq_back_bottom:
        cw_3.mark()
    if sq == sq_center:
        cw_4.mark()
    if sq == sq_mid_snipers:
        cw_5.mark()
    if sq == sq_mid01:
        cw_6.mark()
    if sq == sq_mid02:
        cw_7.mark()
    if sq == sq_mid_anchor:
        cw_8.mark()
    pass

def squad_gone(sq):
    if sq == sq_back_anchor_ledge:
        return cw_0.gone(sq_back_anchor_ledge, "sq_back_anchor_ledge", false, "")
    if sq == sq_back_ledge:
        return cw_1.gone(sq_back_ledge, "sq_back_ledge", false, "")
    if sq == sq_back_anchor_bottom:
        return cw_2.gone(sq_back_anchor_bottom, "sq_back_anchor_bottom", false, "")
    if sq == sq_back_bottom:
        return cw_3.gone(sq_back_bottom, "sq_back_bottom", false, "")
    if sq == sq_center:
        return cw_4.gone(sq_center, "sq_center", false, "")
    if sq == sq_mid_snipers:
        return cw_5.gone(sq_mid_snipers, "sq_mid_snipers", false, "")
    if sq == sq_mid01:
        return cw_6.gone(sq_mid01, "sq_mid01", false, "")
    if sq == sq_mid02:
        return cw_7.gone(sq_mid02, "sq_mid02", false, "")
    if sq == sq_mid_anchor:
        return cw_8.gone(sq_mid_anchor, "sq_mid_anchor", false, "")
    return sq.alive_count() == 0

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_back_anchor_ledge:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_back_anchor_bottom:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_back_bottom:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_mid02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_mid_anchor:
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
    if sq == sq_back_anchor_bottom:
        return cw_2.still_for()
    if sq == sq_back_bottom:
        return cw_3.still_for()
    if sq == sq_center:
        return cw_4.still_for()
    if sq == sq_mid_snipers:
        return cw_5.still_for()
    if sq == sq_mid01:
        return cw_6.still_for()
    if sq == sq_mid02:
        return cw_7.still_for()
    if sq == sq_mid_anchor:
        return cw_8.still_for()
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
        held = cw_2.observe(sq_back_anchor_bottom, "sq_back_anchor_bottom", false, "") or held
        held = cw_3.observe(sq_back_bottom, "sq_back_bottom", false, "") or held
        held = cw_4.observe(sq_center, "sq_center", false, "") or held
        held = cw_5.observe(sq_mid_snipers, "sq_mid_snipers", false, "") or held
        held = cw_6.observe(sq_mid01, "sq_mid01", false, "") or held
        held = cw_7.observe(sq_mid02, "sq_mid02", false, "") or held
        held = cw_8.observe(sq_mid_anchor, "sq_mid_anchor", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("venus_portal_2: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending():
            if idle_after([sq_back_anchor_ledge, sq_back_ledge, sq_back_anchor_bottom, sq_back_bottom, sq_center, sq_mid_snipers, sq_mid01, sq_mid02, sq_mid_anchor], []) > 0:
                cw_0.give_up("sq_back_anchor_ledge", sq_back_anchor_ledge, true)
                cw_1.give_up("sq_back_ledge", sq_back_ledge, false)
                cw_2.give_up("sq_back_anchor_bottom", sq_back_anchor_bottom, true)
                cw_3.give_up("sq_back_bottom", sq_back_bottom, true)
                cw_4.give_up("sq_center", sq_center, false)
                cw_5.give_up("sq_mid_snipers", sq_mid_snipers, false)
                cw_6.give_up("sq_mid01", sq_mid01, false)
                cw_7.give_up("sq_mid02", sq_mid02, true)
                cw_8.give_up("sq_mid_anchor", sq_mid_anchor, true)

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
    place_group([sq_back_anchor_ledge, sq_back_ledge])
    place_group([sq_back_anchor_bottom, sq_back_bottom])
    sleep_until(group_dead([sq_back_anchor_ledge, sq_back_ledge]))
    sleep_until(group_dead([sq_back_anchor_bottom, sq_back_bottom]))
    place_group([sq_center, sq_mid_snipers])
    place_group([sq_mid01, sq_mid02])
    sleep_until(group_dead([sq_center, sq_mid_snipers]))
    place_group([sq_mid_anchor])
    sleep_until(group_dead([sq_mid01, sq_mid02, sq_mid_anchor]))
    back_done = true

def back_cleared():
    return back_done

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    candy_dynamic_objects[0].create()
    candy_dynamic_objects[10].create()
    candy_dynamic_objects[11].create()
    candy_dynamic_objects[12].create()
    candy_dynamic_objects[13].create()
    candy_dynamic_objects[14].create()
    candy_dynamic_objects[1].create()
    candy_dynamic_objects[2].create()
    candy_dynamic_objects[3].create()
    candy_dynamic_objects[4].create()
    candy_dynamic_objects[5].create()
    candy_dynamic_objects[6].create()
    candy_dynamic_objects[7].create()
    candy_dynamic_objects[8].create()
    candy_dynamic_objects[9].create()

@startup()
script sc_area():
    make_area()
