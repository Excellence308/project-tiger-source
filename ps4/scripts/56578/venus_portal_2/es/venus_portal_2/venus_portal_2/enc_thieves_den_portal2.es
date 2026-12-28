# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_portal_2\venus_portal_2\enc_thieves_den_portal2.es
#
# The Thieves' Den: the encounter of phase_dock_goto, in the bundle
# enc_thieves_den_portal2 (slice set 184). Fourteen squads: the entrance (Fallen and
# Vex), the bottom (Fallen, two squads, a hydra, a second anchor, a cloud), the
# snipers and the ledge (Fallen, Vex, snipers, hydra, a cloud), and the five
# explosive props. Authored from the row names; the order is ours. Not written: the
# AI objective, the squad groups (the rows list no children), the bottom monitor
# (pm_bottom) and the hydra volume (the hydra comes on its trigger, pt_bottom_hydra).

@activity_bundle("enc_thieves_den_portal2")
bool den_done = false
squad sq_entrance_fallen
squad sq_entrance_vex
squad sq_bottom_fallen
squad sq_bottom01
squad sq_bottom02
squad sq_snipers
trigger_volume tv_bottom_hydra
player_trigger pt_bottom_hydra bind(tv_bottom_hydra)
squad sq_bottom_hydra
squad sq_bottom_anchor02
squad_member sq_bottom_cloud__cloud
squad sq_ledge_fallen
squad sq_ledge_vex
squad sq_ledge_snipers
squad sq_ledge_hydra
squad sq_ledge_cloud
squad_member sq_ledge_cloud__cloud
venus_portal_2_squadwait cw_0
venus_portal_2_squadwait cw_1
venus_portal_2_squadwait cw_2
venus_portal_2_squadwait cw_3
venus_portal_2_squadwait cw_4
venus_portal_2_squadwait cw_5
venus_portal_2_squadwait cw_6
venus_portal_2_squadwait cw_7
venus_portal_2_squadwait cw_8
venus_portal_2_squadwait cw_9
venus_portal_2_squadwait cw_10
venus_portal_2_squadwait cw_11

# The wait on a squad (ours, see venus_portal_2_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_entrance_fallen:
        cw_0.mark()
    if sq == sq_entrance_vex:
        cw_1.mark()
    if sq == sq_bottom_fallen:
        cw_2.mark()
    if sq == sq_bottom01:
        cw_3.mark()
    if sq == sq_bottom02:
        cw_4.mark()
    if sq == sq_snipers:
        cw_5.mark()
    if sq == sq_bottom_hydra:
        cw_6.mark()
    if sq == sq_bottom_anchor02:
        cw_7.mark()
    if sq == sq_ledge_fallen:
        cw_8.mark()
    if sq == sq_ledge_vex:
        cw_9.mark()
    if sq == sq_ledge_snipers:
        cw_10.mark()
    if sq == sq_ledge_hydra:
        cw_11.mark()
    pass

def squad_gone(sq):
    if sq == sq_entrance_fallen:
        return cw_0.gone(sq_entrance_fallen, "sq_entrance_fallen", false, "")
    if sq == sq_entrance_vex:
        return cw_1.gone(sq_entrance_vex, "sq_entrance_vex", false, "")
    if sq == sq_bottom_fallen:
        return cw_2.gone(sq_bottom_fallen, "sq_bottom_fallen", false, "")
    if sq == sq_bottom01:
        return cw_3.gone(sq_bottom01, "sq_bottom01", false, "")
    if sq == sq_bottom02:
        return cw_4.gone(sq_bottom02, "sq_bottom02", false, "")
    if sq == sq_snipers:
        return cw_5.gone(sq_snipers, "sq_snipers", false, "")
    if sq == sq_bottom_hydra:
        return cw_6.gone(sq_bottom_hydra, "sq_bottom_hydra", false, "")
    if sq == sq_bottom_anchor02:
        return cw_7.gone(sq_bottom_anchor02, "sq_bottom_anchor02", false, "")
    if sq == sq_ledge_fallen:
        return cw_8.gone(sq_ledge_fallen, "sq_ledge_fallen", false, "")
    if sq == sq_ledge_vex:
        return cw_9.gone(sq_ledge_vex, "sq_ledge_vex", false, "")
    if sq == sq_ledge_snipers:
        return cw_10.gone(sq_ledge_snipers, "sq_ledge_snipers", false, "")
    if sq == sq_ledge_hydra:
        return cw_11.gone(sq_ledge_hydra, "sq_ledge_hydra", false, "")
    return sq.alive_count() == 0

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_entrance_fallen:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_entrance_vex:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bottom01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bottom02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bottom_hydra:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bottom_anchor02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ledge_vex:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ledge_hydra:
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
    if sq == sq_entrance_vex:
        return cw_1.still_for()
    if sq == sq_bottom_fallen:
        return cw_2.still_for()
    if sq == sq_bottom01:
        return cw_3.still_for()
    if sq == sq_bottom02:
        return cw_4.still_for()
    if sq == sq_snipers:
        return cw_5.still_for()
    if sq == sq_bottom_hydra:
        return cw_6.still_for()
    if sq == sq_bottom_anchor02:
        return cw_7.still_for()
    if sq == sq_ledge_fallen:
        return cw_8.still_for()
    if sq == sq_ledge_vex:
        return cw_9.still_for()
    if sq == sq_ledge_snipers:
        return cw_10.still_for()
    if sq == sq_ledge_hydra:
        return cw_11.still_for()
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
        held = cw_1.observe(sq_entrance_vex, "sq_entrance_vex", false, "") or held
        held = cw_2.observe(sq_bottom_fallen, "sq_bottom_fallen", false, "") or held
        held = cw_3.observe(sq_bottom01, "sq_bottom01", false, "") or held
        held = cw_4.observe(sq_bottom02, "sq_bottom02", false, "") or held
        held = cw_5.observe(sq_snipers, "sq_snipers", false, "") or held
        held = cw_6.observe(sq_bottom_hydra, "sq_bottom_hydra", false, "") or held
        held = cw_7.observe(sq_bottom_anchor02, "sq_bottom_anchor02", false, "") or held
        held = cw_8.observe(sq_ledge_fallen, "sq_ledge_fallen", false, "") or held
        held = cw_9.observe(sq_ledge_vex, "sq_ledge_vex", false, "") or held
        held = cw_10.observe(sq_ledge_snipers, "sq_ledge_snipers", false, "") or held
        held = cw_11.observe(sq_ledge_hydra, "sq_ledge_hydra", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("venus_portal_2: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending():
            if idle_after([sq_entrance_fallen, sq_entrance_vex, sq_bottom_fallen, sq_bottom01, sq_bottom02, sq_snipers, sq_bottom_hydra, sq_bottom_anchor02, sq_ledge_fallen, sq_ledge_vex, sq_ledge_snipers, sq_ledge_hydra], []) > 0:
                cw_0.give_up("sq_entrance_fallen", sq_entrance_fallen, true)
                cw_1.give_up("sq_entrance_vex", sq_entrance_vex, true)
                cw_2.give_up("sq_bottom_fallen", sq_bottom_fallen, false)
                cw_3.give_up("sq_bottom01", sq_bottom01, true)
                cw_4.give_up("sq_bottom02", sq_bottom02, true)
                cw_5.give_up("sq_snipers", sq_snipers, false)
                cw_6.give_up("sq_bottom_hydra", sq_bottom_hydra, true)
                cw_7.give_up("sq_bottom_anchor02", sq_bottom_anchor02, true)
                cw_8.give_up("sq_ledge_fallen", sq_ledge_fallen, false)
                cw_9.give_up("sq_ledge_vex", sq_ledge_vex, true)
                cw_10.give_up("sq_ledge_snipers", sq_ledge_snipers, false)
                cw_11.give_up("sq_ledge_hydra", sq_ledge_hydra, true)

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
    pt_bottom_hydra.reset()
    place_group([sq_entrance_fallen, sq_entrance_vex])
    place_group([sq_bottom_fallen, sq_bottom01, sq_bottom02, sq_snipers])
    sleep_until(group_dead([sq_entrance_fallen, sq_entrance_vex]))
    sleep_until(group_dead([sq_bottom_fallen, sq_bottom01, sq_bottom02, sq_snipers]))
    sleep_until(pt_bottom_hydra.is_triggered())
    place_group([sq_bottom_hydra, sq_bottom_anchor02])
    place_group([sq_ledge_fallen, sq_ledge_vex, sq_ledge_snipers])
    sleep_until(group_dead([sq_bottom_hydra, sq_bottom_anchor02]))
    # the cloud is placed and not waited on: the client never reports a transport fallen (ours)
    sleep_until(group_dead([sq_ledge_fallen, sq_ledge_vex, sq_ledge_snipers]))
    fight([sq_ledge_hydra])
    place_group([sq_ledge_cloud])
    # the cloud is placed and not waited on: the client never reports a transport fallen (ours)
    den_done = true

def den_cleared():
    return den_done
