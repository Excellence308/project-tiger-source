# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_marathon_hunter\mission_marathon_hunter\bundle_df881839.es
#
# The final: the bundle 0xdf881839 (slice set 0; no name found for it). Written: the 17 squads of
# the final (Tevis's five ambush squads, the six anchor squads and the six cloud squads) and the
# three spawn monitors with their volumes. The order, the groups and which group waits for which
# monitor (the one of its own name) are ours (inferred from the names). Not written: the final
# objective (obj_final and its trigger), the three ambush announcement sequences and their action
# points, the restrict monitors and volumes, the squad groups, the firing areas and influencer
# sets, the kill volume and the globals: nothing says what places them.

@activity_bundle(0xdf881839)
bool final_done = false
squad sq_final_tevis_ambush01a
squad sq_final_tevis_ambush01b
squad sq_final_cloud01a
squad sq_final_cloud01b
objective obj_final
squad sq_final_anchors01
squad sq_final_anchors02
squad sq_final_anchor_cloud01
squad sq_final_tevis_ambush02a
squad sq_final_tevis_ambush02b
squad sq_final_cloud02a
squad sq_final_cloud02b
squad sq_final_tevis_ambush03
squad sq_final_anchors03_right
squad sq_final_anchors03_mid
squad sq_final_anchors03_left
squad sq_final_anchors04
squad sq_final_cloud03
hop_on ho_infinite_super
trigger_volume tv_final_anchors01_spawn
player_monitor pm_final_anchors01_spawn bind(tv_final_anchors01_spawn)
trigger_volume tv_final_ambush02_spawn
player_monitor pm_final_ambush02_spawn bind(tv_final_ambush02_spawn)
trigger_volume tv_final_ambush03_spawn
player_monitor pm_final_ambush03_spawn bind(tv_final_ambush03_spawn)
mission_marathon_hunter_squadwait cw_0
mission_marathon_hunter_squadwait cw_1
mission_marathon_hunter_squadwait cw_2
mission_marathon_hunter_squadwait cw_3
mission_marathon_hunter_squadwait cw_4
mission_marathon_hunter_squadwait cw_5
mission_marathon_hunter_squadwait cw_6
mission_marathon_hunter_squadwait cw_7
mission_marathon_hunter_squadwait cw_8
mission_marathon_hunter_squadwait cw_9
mission_marathon_hunter_squadwait cw_10
mission_marathon_hunter_squadwait cw_11
mission_marathon_hunter_squadwait cw_12
mission_marathon_hunter_squadwait cw_13
mission_marathon_hunter_squadwait cw_14
mission_marathon_hunter_squadwait cw_15
mission_marathon_hunter_squadwait cw_16

def arm_squad(sq):
    sq.set_objective(obj_final)

# The wait on a squad (ours, see mission_marathon_hunter_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_final_tevis_ambush01a:
        cw_0.mark()
    if sq == sq_final_tevis_ambush01b:
        cw_1.mark()
    if sq == sq_final_cloud01a:
        cw_2.mark()
    if sq == sq_final_cloud01b:
        cw_3.mark()
    if sq == sq_final_anchors01:
        cw_4.mark()
    if sq == sq_final_anchors02:
        cw_5.mark()
    if sq == sq_final_anchor_cloud01:
        cw_6.mark()
    if sq == sq_final_tevis_ambush02a:
        cw_7.mark()
    if sq == sq_final_tevis_ambush02b:
        cw_8.mark()
    if sq == sq_final_cloud02a:
        cw_9.mark()
    if sq == sq_final_cloud02b:
        cw_10.mark()
    if sq == sq_final_tevis_ambush03:
        cw_11.mark()
    if sq == sq_final_anchors03_right:
        cw_12.mark()
    if sq == sq_final_anchors03_mid:
        cw_13.mark()
    if sq == sq_final_anchors03_left:
        cw_14.mark()
    if sq == sq_final_anchors04:
        cw_15.mark()
    if sq == sq_final_cloud03:
        cw_16.mark()
    pass

def squad_gone(sq):
    if sq == sq_final_tevis_ambush01a:
        return cw_0.gone(sq_final_tevis_ambush01a, "sq_final_tevis_ambush01a", false, "")
    if sq == sq_final_tevis_ambush01b:
        return cw_1.gone(sq_final_tevis_ambush01b, "sq_final_tevis_ambush01b", false, "")
    if sq == sq_final_cloud01a:
        return cw_2.skip("sq_final_cloud01a")
    if sq == sq_final_cloud01b:
        return cw_3.skip("sq_final_cloud01b")
    if sq == sq_final_anchors01:
        return cw_4.gone(sq_final_anchors01, "sq_final_anchors01", false, "")
    if sq == sq_final_anchors02:
        return cw_5.gone(sq_final_anchors02, "sq_final_anchors02", false, "")
    if sq == sq_final_anchor_cloud01:
        return cw_6.skip("sq_final_anchor_cloud01")
    if sq == sq_final_tevis_ambush02a:
        return cw_7.gone(sq_final_tevis_ambush02a, "sq_final_tevis_ambush02a", false, "")
    if sq == sq_final_tevis_ambush02b:
        return cw_8.gone(sq_final_tevis_ambush02b, "sq_final_tevis_ambush02b", false, "")
    if sq == sq_final_cloud02a:
        return cw_9.skip("sq_final_cloud02a")
    if sq == sq_final_cloud02b:
        return cw_10.skip("sq_final_cloud02b")
    if sq == sq_final_tevis_ambush03:
        return cw_11.gone(sq_final_tevis_ambush03, "sq_final_tevis_ambush03", true, "in the last fight of this world, before its end")
    if sq == sq_final_anchors03_right:
        return cw_12.gone(sq_final_anchors03_right, "sq_final_anchors03_right", true, "in the last fight of this world, before its end")
    if sq == sq_final_anchors03_mid:
        return cw_13.gone(sq_final_anchors03_mid, "sq_final_anchors03_mid", true, "in the last fight of this world, before its end")
    if sq == sq_final_anchors03_left:
        return cw_14.gone(sq_final_anchors03_left, "sq_final_anchors03_left", true, "in the last fight of this world, before its end")
    if sq == sq_final_anchors04:
        return cw_15.gone(sq_final_anchors04, "sq_final_anchors04", true, "in the last fight of this world, before its end")
    if sq == sq_final_cloud03:
        return cw_16.skip("sq_final_cloud03")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_final_tevis_ambush01a, "sq_final_tevis_ambush01a", false, "") or held
        held = cw_1.observe(sq_final_tevis_ambush01b, "sq_final_tevis_ambush01b", false, "") or held
        held = cw_4.observe(sq_final_anchors01, "sq_final_anchors01", false, "") or held
        held = cw_5.observe(sq_final_anchors02, "sq_final_anchors02", false, "") or held
        held = cw_7.observe(sq_final_tevis_ambush02a, "sq_final_tevis_ambush02a", false, "") or held
        held = cw_8.observe(sq_final_tevis_ambush02b, "sq_final_tevis_ambush02b", false, "") or held
        held = cw_11.observe(sq_final_tevis_ambush03, "sq_final_tevis_ambush03", true, "in the last fight of this world, before its end") or held
        held = cw_12.observe(sq_final_anchors03_right, "sq_final_anchors03_right", true, "in the last fight of this world, before its end") or held
        held = cw_13.observe(sq_final_anchors03_mid, "sq_final_anchors03_mid", true, "in the last fight of this world, before its end") or held
        held = cw_14.observe(sq_final_anchors03_left, "sq_final_anchors03_left", true, "in the last fight of this world, before its end") or held
        held = cw_15.observe(sq_final_anchors04, "sq_final_anchors04", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_marathon_hunter: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_4.pending() or cw_5.pending() or cw_7.pending() or cw_8.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending():
            if idle_after([sq_final_tevis_ambush01a, sq_final_tevis_ambush01b, sq_final_anchors01, sq_final_anchors02, sq_final_tevis_ambush02a, sq_final_tevis_ambush02b, sq_final_tevis_ambush03, sq_final_anchors03_right, sq_final_anchors03_mid, sq_final_anchors03_left, sq_final_anchors04], []) > 0:
                cw_0.give_up("sq_final_tevis_ambush01a", sq_final_tevis_ambush01a, false)
                cw_1.give_up("sq_final_tevis_ambush01b", sq_final_tevis_ambush01b, false)
                cw_4.give_up("sq_final_anchors01", sq_final_anchors01, false)
                cw_5.give_up("sq_final_anchors02", sq_final_anchors02, false)
                cw_7.give_up("sq_final_tevis_ambush02a", sq_final_tevis_ambush02a, true)
                cw_8.give_up("sq_final_tevis_ambush02b", sq_final_tevis_ambush02b, false)
                cw_11.give_up("sq_final_tevis_ambush03", sq_final_tevis_ambush03, false)
                cw_12.give_up("sq_final_anchors03_right", sq_final_anchors03_right, false)
                cw_13.give_up("sq_final_anchors03_mid", sq_final_anchors03_mid, false)
                cw_14.give_up("sq_final_anchors03_left", sq_final_anchors03_left, false)
                cw_15.give_up("sq_final_anchors04", sq_final_anchors04, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_final_tevis_ambush02a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_final_anchors04:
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
    if sq == sq_final_tevis_ambush01a:
        return cw_0.still_for()
    if sq == sq_final_tevis_ambush01b:
        return cw_1.still_for()
    if sq == sq_final_anchors01:
        return cw_4.still_for()
    if sq == sq_final_anchors02:
        return cw_5.still_for()
    if sq == sq_final_tevis_ambush02a:
        return cw_7.still_for()
    if sq == sq_final_tevis_ambush02b:
        return cw_8.still_for()
    if sq == sq_final_tevis_ambush03:
        return cw_11.still_for()
    if sq == sq_final_anchors03_right:
        return cw_12.still_for()
    if sq == sq_final_anchors03_mid:
        return cw_13.still_for()
    if sq == sq_final_anchors03_left:
        return cw_14.still_for()
    if sq == sq_final_anchors04:
        return cw_15.still_for()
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

def begin_final():
    sc_final.wake()

script sc_final():
    ho_infinite_super.keep_all_players()
    fight([sq_final_tevis_ambush01a, sq_final_tevis_ambush01b, sq_final_cloud01a, sq_final_cloud01b], [])
    sleep_until(pm_final_anchors01_spawn.test_any_inside())
    fight([sq_final_anchors01, sq_final_anchors02, sq_final_anchor_cloud01], [])
    sleep_until(pm_final_ambush02_spawn.test_any_inside())
    fight([sq_final_tevis_ambush02a, sq_final_tevis_ambush02b, sq_final_cloud02a, sq_final_cloud02b], [])
    sleep_until(pm_final_ambush03_spawn.test_any_inside())
    fight([sq_final_tevis_ambush03, sq_final_anchors03_right, sq_final_anchors03_mid, sq_final_anchors03_left, sq_final_anchors04, sq_final_cloud03], [])
    ho_infinite_super.clear_filter()
    final_done = true

def final_cleared():
    return final_done
