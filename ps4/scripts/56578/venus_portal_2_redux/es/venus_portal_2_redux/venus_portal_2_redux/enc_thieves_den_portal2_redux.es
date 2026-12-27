# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_portal_2_redux\venus_portal_2_redux\enc_thieves_den_portal2_redux.es
#
# The Thieves' Den: the encounter of phase_dock_goto_redux, in the bundle
# enc_thieves_den_portal2_redux. Structure and flow are our base world's
# (venus_portal_2: entrance, bottom, the bottom's cloud, ledge); the rows differ:
# the reworked world has each room in three faction variants (_fallen, _vex,
# _taken; the base's plain sq_bottom01, sq_snipers, sq_bottom_hydra, sq_ledge_hydra
# and sq_ledge_cloud are gone) and two new triggers (pt_big_bottom, pt_spawn_hall).
# The phase rows name only Fallen and Taken objectives (pf_kill_fallen and
# pf_kill_taken in the technogod phase), so the Fallen and the Taken variants are
# played and the Vex ones are not written (open: whether the variant is chosen per
# run). The order inside the room is ours. Not written: the AI objective, the squad
# groups (the rows list no children), the props.

@activity_bundle("enc_thieves_den_portal2_redux")
bool den_done = false
squad sq_entrance_fallen
squad sq_bottom_fallen
squad sq_ledge_fallen
squad sq_entrance_taken
squad sq_taken_bottom01
squad sq_taken_bottom02
squad sq_bottom_taken_big
squad sq_taken_snipers
squad sq_taken_hall
squad sq_ledge_taken
squad sq_ledge_taken_snipers
squad sq_bottom_cloud
squad_member sq_bottom_cloud__cloud
trigger_volume tv_big_bottom
player_trigger pt_big_bottom bind(tv_big_bottom)
trigger_volume tv_spawn_hall
player_trigger pt_spawn_hall bind(tv_spawn_hall)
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

# The wait on a squad (ours, see venus_portal_2_redux_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_entrance_fallen:
        cw_0.mark()
    if sq == sq_entrance_taken:
        cw_1.mark()
    if sq == sq_bottom_fallen:
        cw_2.mark()
    if sq == sq_taken_bottom01:
        cw_3.mark()
    if sq == sq_taken_bottom02:
        cw_4.mark()
    if sq == sq_taken_snipers:
        cw_5.mark()
    if sq == sq_bottom_taken_big:
        cw_6.mark()
    if sq == sq_taken_hall:
        cw_7.mark()
    if sq == sq_ledge_fallen:
        cw_8.mark()
    if sq == sq_ledge_taken:
        cw_9.mark()
    if sq == sq_ledge_taken_snipers:
        cw_10.mark()
    pass

def squad_gone(sq):
    if sq == sq_entrance_fallen:
        return cw_0.gone(sq_entrance_fallen, "sq_entrance_fallen", false, "")
    if sq == sq_entrance_taken:
        return cw_1.gone(sq_entrance_taken, "sq_entrance_taken", false, "")
    if sq == sq_bottom_fallen:
        return cw_2.gone(sq_bottom_fallen, "sq_bottom_fallen", false, "")
    if sq == sq_taken_bottom01:
        return cw_3.gone(sq_taken_bottom01, "sq_taken_bottom01", false, "")
    if sq == sq_taken_bottom02:
        return cw_4.gone(sq_taken_bottom02, "sq_taken_bottom02", false, "")
    if sq == sq_taken_snipers:
        return cw_5.gone(sq_taken_snipers, "sq_taken_snipers", false, "")
    if sq == sq_bottom_taken_big:
        return cw_6.gone(sq_bottom_taken_big, "sq_bottom_taken_big", false, "")
    if sq == sq_taken_hall:
        return cw_7.gone(sq_taken_hall, "sq_taken_hall", false, "")
    if sq == sq_ledge_fallen:
        return cw_8.gone(sq_ledge_fallen, "sq_ledge_fallen", false, "")
    if sq == sq_ledge_taken:
        return cw_9.gone(sq_ledge_taken, "sq_ledge_taken", false, "")
    if sq == sq_ledge_taken_snipers:
        return cw_10.gone(sq_ledge_taken_snipers, "sq_ledge_taken_snipers", false, "")
    return sq.alive_count() == 0

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_entrance_fallen:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_entrance_taken:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_bottom01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_bottom02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bottom_taken_big:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_hall:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ledge_taken:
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
    if sq == sq_entrance_fallen:
        return cw_0.still_for()
    if sq == sq_entrance_taken:
        return cw_1.still_for()
    if sq == sq_bottom_fallen:
        return cw_2.still_for()
    if sq == sq_taken_bottom01:
        return cw_3.still_for()
    if sq == sq_taken_bottom02:
        return cw_4.still_for()
    if sq == sq_taken_snipers:
        return cw_5.still_for()
    if sq == sq_bottom_taken_big:
        return cw_6.still_for()
    if sq == sq_taken_hall:
        return cw_7.still_for()
    if sq == sq_ledge_fallen:
        return cw_8.still_for()
    if sq == sq_ledge_taken:
        return cw_9.still_for()
    if sq == sq_ledge_taken_snipers:
        return cw_10.still_for()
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
        held = cw_0.observe(sq_entrance_fallen, "sq_entrance_fallen", false, "") or held
        held = cw_1.observe(sq_entrance_taken, "sq_entrance_taken", false, "") or held
        held = cw_2.observe(sq_bottom_fallen, "sq_bottom_fallen", false, "") or held
        held = cw_3.observe(sq_taken_bottom01, "sq_taken_bottom01", false, "") or held
        held = cw_4.observe(sq_taken_bottom02, "sq_taken_bottom02", false, "") or held
        held = cw_5.observe(sq_taken_snipers, "sq_taken_snipers", false, "") or held
        held = cw_6.observe(sq_bottom_taken_big, "sq_bottom_taken_big", false, "") or held
        held = cw_7.observe(sq_taken_hall, "sq_taken_hall", false, "") or held
        held = cw_8.observe(sq_ledge_fallen, "sq_ledge_fallen", false, "") or held
        held = cw_9.observe(sq_ledge_taken, "sq_ledge_taken", false, "") or held
        held = cw_10.observe(sq_ledge_taken_snipers, "sq_ledge_taken_snipers", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("venus_portal_2_redux: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending():
            if idle_after([sq_entrance_fallen, sq_entrance_taken, sq_bottom_fallen, sq_taken_bottom01, sq_taken_bottom02, sq_taken_snipers, sq_bottom_taken_big, sq_taken_hall, sq_ledge_fallen, sq_ledge_taken, sq_ledge_taken_snipers], []) > 0:
                cw_0.give_up("sq_entrance_fallen", sq_entrance_fallen, true)
                cw_1.give_up("sq_entrance_taken", sq_entrance_taken, true)
                cw_2.give_up("sq_bottom_fallen", sq_bottom_fallen, false)
                cw_3.give_up("sq_taken_bottom01", sq_taken_bottom01, true)
                cw_4.give_up("sq_taken_bottom02", sq_taken_bottom02, true)
                cw_5.give_up("sq_taken_snipers", sq_taken_snipers, false)
                cw_6.give_up("sq_bottom_taken_big", sq_bottom_taken_big, true)
                cw_7.give_up("sq_taken_hall", sq_taken_hall, true)
                cw_8.give_up("sq_ledge_fallen", sq_ledge_fallen, false)
                cw_9.give_up("sq_ledge_taken", sq_ledge_taken, true)
                cw_10.give_up("sq_ledge_taken_snipers", sq_ledge_taken_snipers, false)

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

def begin_den():
    sc_den.wake()

script sc_den():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from the tester's run
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_big_bottom.reset()
    pt_spawn_hall.reset()
    place_group([sq_entrance_fallen, sq_entrance_taken])
    place_group([sq_bottom_fallen, sq_taken_bottom01, sq_taken_bottom02, sq_taken_snipers])
    sleep_until(group_dead([sq_entrance_fallen, sq_entrance_taken]))
    sleep_until(group_dead([sq_bottom_fallen, sq_taken_bottom01, sq_taken_bottom02, sq_taken_snipers]))
    sleep_until(pt_big_bottom.is_triggered())
    fight([sq_bottom_taken_big])
    place_group([sq_bottom_cloud])
    # the cloud is placed and not waited on: the client never reports a transport fallen (ours)
    sleep_until(pt_spawn_hall.is_triggered())
    place_group([sq_taken_hall])
    place_group([sq_ledge_fallen, sq_ledge_taken, sq_ledge_taken_snipers])
    sleep_until(group_dead([sq_taken_hall]))
    sleep_until(group_dead([sq_ledge_fallen, sq_ledge_taken, sq_ledge_taken_snipers]))
    den_done = true

def den_cleared():
    return den_done
