# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_rock\quest_rock\bundle_ff87b71e.es
#
# The dig site: the bundle 0xff87b71e (slice set 40; no name found for it). Written: the nine
# squads (the hallways, staircase, downstairs, balcony and pit squads, the hydra and the three pit
# ambush squads), the three Vex clouds (static_array of quest_rock_cloud: rows
# vex_cloud[i]._cloud_squad), the dead Titan and its interaction (pf_placement_dead_titan, an
# object with an interactable) and the two spawn triggers with their volumes. The groups, their
# order and which trigger each waits for (the one of its own name) are ours (inferred from the
# names). Not written: the vex block and the dig site door objects, the enemy objective
# (obj_dig_site), the squad members (the hydra and the clouds' members), the teleport point set,
# the four squad groups (the rows list no children), the firing areas and influencer sets.

@activity_bundle(0xff87b71e)
bool approach_done = false
bool pit_done = false
trigger_volume tv_staircase_spawn
player_trigger pt_staircase_spawn bind(tv_staircase_spawn)
trigger_volume tv_downstairs_spawn
player_trigger pt_downstairs_spawn bind(tv_downstairs_spawn)
object o_dead_titan
squad sq_hallways01
squad sq_staircase01
squad sq_downstairs01
squad sq_balcony01
squad sq_pit01
squad sq_pit_hydra
squad sq_pit_ambush01a
squad sq_pit_ambush01b
squad sq_pit_ambush02
objective obj_dig_site
quest_rock_interact pf_placement_dead_titan
static_array<quest_rock_cloud, 3> vex_cloud
quest_rock_squadwait cw_0
quest_rock_squadwait cw_1
quest_rock_squadwait cw_2
quest_rock_squadwait cw_3
quest_rock_squadwait cw_4
quest_rock_squadwait cw_5
quest_rock_squadwait cw_6
quest_rock_squadwait cw_7
quest_rock_squadwait cw_8

def arm_squad(sq):
    sq.set_objective(obj_dig_site)

# The wait on a squad (ours, see quest_rock_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_hallways01:
        cw_0.mark()
    if sq == sq_staircase01:
        cw_1.mark()
    if sq == sq_downstairs01:
        cw_2.mark()
    if sq == sq_balcony01:
        cw_3.mark()
    if sq == sq_pit01:
        cw_4.mark()
    if sq == sq_pit_hydra:
        cw_5.mark()
    if sq == sq_pit_ambush01a:
        cw_6.mark()
    if sq == sq_pit_ambush01b:
        cw_7.mark()
    if sq == sq_pit_ambush02:
        cw_8.mark()
    pass

def squad_gone(sq):
    if sq == sq_hallways01:
        return cw_0.gone(sq_hallways01, "sq_hallways01", false, "")
    if sq == sq_staircase01:
        return cw_1.gone(sq_staircase01, "sq_staircase01", false, "")
    if sq == sq_downstairs01:
        return cw_2.gone(sq_downstairs01, "sq_downstairs01", false, "")
    if sq == sq_balcony01:
        return cw_3.gone(sq_balcony01, "sq_balcony01", false, "")
    if sq == sq_pit01:
        return cw_4.gone(sq_pit01, "sq_pit01", false, "")
    if sq == sq_pit_hydra:
        return cw_5.gone(sq_pit_hydra, "sq_pit_hydra", false, "")
    if sq == sq_pit_ambush01a:
        return cw_6.gone(sq_pit_ambush01a, "sq_pit_ambush01a", true, "in the last fight of this world, before its end")
    if sq == sq_pit_ambush01b:
        return cw_7.gone(sq_pit_ambush01b, "sq_pit_ambush01b", true, "in the last fight of this world, before its end")
    if sq == sq_pit_ambush02:
        return cw_8.gone(sq_pit_ambush02, "sq_pit_ambush02", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_hallways01, "sq_hallways01", false, "") or held
        held = cw_1.observe(sq_staircase01, "sq_staircase01", false, "") or held
        held = cw_2.observe(sq_downstairs01, "sq_downstairs01", false, "") or held
        held = cw_3.observe(sq_balcony01, "sq_balcony01", false, "") or held
        held = cw_4.observe(sq_pit01, "sq_pit01", false, "") or held
        held = cw_5.observe(sq_pit_hydra, "sq_pit_hydra", false, "") or held
        held = cw_6.observe(sq_pit_ambush01a, "sq_pit_ambush01a", true, "in the last fight of this world, before its end") or held
        held = cw_7.observe(sq_pit_ambush01b, "sq_pit_ambush01b", true, "in the last fight of this world, before its end") or held
        held = cw_8.observe(sq_pit_ambush02, "sq_pit_ambush02", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("quest_rock: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending():
            if idle_after([sq_hallways01, sq_staircase01, sq_downstairs01, sq_balcony01, sq_pit01, sq_pit_hydra, sq_pit_ambush01a, sq_pit_ambush01b, sq_pit_ambush02], []) > 0:
                cw_0.give_up("sq_hallways01", sq_hallways01, false)
                cw_1.give_up("sq_staircase01", sq_staircase01, false)
                cw_2.give_up("sq_downstairs01", sq_downstairs01, false)
                cw_3.give_up("sq_balcony01", sq_balcony01, true)
                cw_4.give_up("sq_pit01", sq_pit01, false)
                cw_5.give_up("sq_pit_hydra", sq_pit_hydra, true)
                cw_6.give_up("sq_pit_ambush01a", sq_pit_ambush01a, false)
                cw_7.give_up("sq_pit_ambush01b", sq_pit_ambush01b, false)
                cw_8.give_up("sq_pit_ambush02", sq_pit_ambush02, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_balcony01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_pit_hydra:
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
    if sq == sq_hallways01:
        return cw_0.still_for()
    if sq == sq_staircase01:
        return cw_1.still_for()
    if sq == sq_downstairs01:
        return cw_2.still_for()
    if sq == sq_balcony01:
        return cw_3.still_for()
    if sq == sq_pit01:
        return cw_4.still_for()
    if sq == sq_pit_hydra:
        return cw_5.still_for()
    if sq == sq_pit_ambush01a:
        return cw_6.still_for()
    if sq == sq_pit_ambush01b:
        return cw_7.still_for()
    if sq == sq_pit_ambush02:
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

def place_clouds():
    for cloud in vex_cloud:
        cloud.place_all()

def clouds_dead():
    for cloud in vex_cloud:
        if not cloud.dead():
            return false
    return true

def arm_titan():
    o_dead_titan.create()
    pf_placement_dead_titan.arm()

def titan_used():
    return pf_placement_dead_titan.used()

def titan_disarm():
    pf_placement_dead_titan.disarm()

def begin_approach():
    sc_approach.wake()

script sc_approach():
    place_squads([sq_hallways01], [])
    sleep_until(squads_dead([sq_hallways01], []))
    pt_staircase_spawn.reset()
    sleep_until(pt_staircase_spawn.is_triggered())
    place_squads([sq_staircase01], [])
    sleep_until(squads_dead([sq_staircase01], []))
    pt_downstairs_spawn.reset()
    sleep_until(pt_downstairs_spawn.is_triggered())
    place_squads([sq_downstairs01, sq_balcony01], [])
    sleep_until(squads_dead([sq_downstairs01, sq_balcony01], []))
    approach_done = true

def approach_cleared():
    return approach_done

def begin_pit():
    sc_pit.wake()

script sc_pit():
    place_squads([sq_pit01], [])
    sleep_until(squads_dead([sq_pit01], []))
    place_squads([sq_pit_hydra], [])
    sleep_until(squads_dead([sq_pit_hydra], []))
    place_squads([sq_pit_ambush01a, sq_pit_ambush01b], [])
    sleep_until(squads_dead([sq_pit_ambush01a, sq_pit_ambush01b], []))
    place_squads([sq_pit_ambush02], [])
    sleep_until(squads_dead([sq_pit_ambush02], []))
    pit_done = true

def pit_cleared():
    return pit_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_hallways01.area_entered()

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_hallways01.area_passed()
