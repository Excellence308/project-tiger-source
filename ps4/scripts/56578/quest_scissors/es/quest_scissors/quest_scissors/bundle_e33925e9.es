# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_scissors\quest_scissors\bundle_e33925e9.es
#
# The Northern Tides: the bundle 0xe33925e9 (slice set 104; no name found for it). Written: the 4
# steps squads, the six ambush squads with their six cloud squads, the dead Ghost and its
# interaction (pf_placement_gate_ghost, an object with an interactable) and the monitor
# pm_ambush06_spawn with its volume. The groups, their order and which monitor the last waits for
# (the one of its own name) are ours (inferred from the names). Not written: the enemy objective
# (obj_main and its side gate), the two squads of the Vex warpgate prefab (vex_mega_warpgate; its
# animated object is written), the guards fallback volume, the kill volumes, the clouds' members,
# the firing areas and influencer sets.

@activity_bundle(0xe33925e9)
bool ambush_done = false
bool steps_done = false
object o_dead_ghost
squad sq_steps_alt01
squad sq_steps_alt02
squad sq_steps_fork01
squad sq_steps_choke01
squad sq_ambush01
squad sq_ambush02
squad sq_ambush03
squad sq_ambush04
squad sq_ambush_cloud01
squad sq_ambush_cloud02
squad sq_ambush_cloud03
squad sq_ambush_cloud04
objective obj_main
squad sq_ambush05
squad sq_ambush_cloud05
squad sq_ambush06
squad sq_ambush_cloud06
quest_scissors_interact pf_placement_gate_ghost
quest_scissors_warpgate vex_mega_warpgate
trigger_volume tv_ambush06_spawn
player_monitor pm_ambush06_spawn bind(tv_ambush06_spawn)
quest_scissors_squadwait cw_0
quest_scissors_squadwait cw_1
quest_scissors_squadwait cw_2
quest_scissors_squadwait cw_3
quest_scissors_squadwait cw_4
quest_scissors_squadwait cw_5
quest_scissors_squadwait cw_6
quest_scissors_squadwait cw_7
quest_scissors_squadwait cw_8
quest_scissors_squadwait cw_9
quest_scissors_squadwait cw_10
quest_scissors_squadwait cw_11
quest_scissors_squadwait cw_12
quest_scissors_squadwait cw_13
quest_scissors_squadwait cw_14
quest_scissors_squadwait cw_15

def arm_squad(sq):
    sq.set_objective(obj_main)

# The wait on a squad (ours, see quest_scissors_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_steps_alt01:
        cw_0.mark()
    if sq == sq_steps_alt02:
        cw_1.mark()
    if sq == sq_steps_fork01:
        cw_2.mark()
    if sq == sq_steps_choke01:
        cw_3.mark()
    if sq == sq_ambush01:
        cw_4.mark()
    if sq == sq_ambush02:
        cw_5.mark()
    if sq == sq_ambush03:
        cw_6.mark()
    if sq == sq_ambush04:
        cw_7.mark()
    if sq == sq_ambush_cloud01:
        cw_8.mark()
    if sq == sq_ambush_cloud02:
        cw_9.mark()
    if sq == sq_ambush_cloud03:
        cw_10.mark()
    if sq == sq_ambush_cloud04:
        cw_11.mark()
    if sq == sq_ambush05:
        cw_12.mark()
    if sq == sq_ambush_cloud05:
        cw_13.mark()
    if sq == sq_ambush06:
        cw_14.mark()
    if sq == sq_ambush_cloud06:
        cw_15.mark()
    pass

def squad_gone(sq):
    if sq == sq_steps_alt01:
        return cw_0.gone(sq_steps_alt01, "sq_steps_alt01", false, "")
    if sq == sq_steps_alt02:
        return cw_1.gone(sq_steps_alt02, "sq_steps_alt02", false, "")
    if sq == sq_steps_fork01:
        return cw_2.gone(sq_steps_fork01, "sq_steps_fork01", false, "")
    if sq == sq_steps_choke01:
        return cw_3.gone(sq_steps_choke01, "sq_steps_choke01", false, "")
    if sq == sq_ambush01:
        return cw_4.gone(sq_ambush01, "sq_ambush01", false, "")
    if sq == sq_ambush02:
        return cw_5.gone(sq_ambush02, "sq_ambush02", false, "")
    if sq == sq_ambush03:
        return cw_6.gone(sq_ambush03, "sq_ambush03", false, "")
    if sq == sq_ambush04:
        return cw_7.gone(sq_ambush04, "sq_ambush04", false, "")
    if sq == sq_ambush_cloud01:
        return cw_8.skip("sq_ambush_cloud01")
    if sq == sq_ambush_cloud02:
        return cw_9.skip("sq_ambush_cloud02")
    if sq == sq_ambush_cloud03:
        return cw_10.skip("sq_ambush_cloud03")
    if sq == sq_ambush_cloud04:
        return cw_11.skip("sq_ambush_cloud04")
    if sq == sq_ambush05:
        return cw_12.gone(sq_ambush05, "sq_ambush05", false, "")
    if sq == sq_ambush_cloud05:
        return cw_13.skip("sq_ambush_cloud05")
    if sq == sq_ambush06:
        return cw_14.gone(sq_ambush06, "sq_ambush06", true, "in the last fight of this world, before its end")
    if sq == sq_ambush_cloud06:
        return cw_15.skip("sq_ambush_cloud06")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_steps_alt01, "sq_steps_alt01", false, "") or held
        held = cw_1.observe(sq_steps_alt02, "sq_steps_alt02", false, "") or held
        held = cw_2.observe(sq_steps_fork01, "sq_steps_fork01", false, "") or held
        held = cw_3.observe(sq_steps_choke01, "sq_steps_choke01", false, "") or held
        held = cw_4.observe(sq_ambush01, "sq_ambush01", false, "") or held
        held = cw_5.observe(sq_ambush02, "sq_ambush02", false, "") or held
        held = cw_6.observe(sq_ambush03, "sq_ambush03", false, "") or held
        held = cw_7.observe(sq_ambush04, "sq_ambush04", false, "") or held
        held = cw_12.observe(sq_ambush05, "sq_ambush05", false, "") or held
        held = cw_14.observe(sq_ambush06, "sq_ambush06", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("quest_scissors: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_12.pending() or cw_14.pending():
            if idle_after([sq_steps_alt01, sq_steps_alt02, sq_steps_fork01, sq_steps_choke01, sq_ambush01, sq_ambush02, sq_ambush03, sq_ambush04, sq_ambush05, sq_ambush06], []) > 0:
                cw_0.give_up("sq_steps_alt01", sq_steps_alt01, true)
                cw_1.give_up("sq_steps_alt02", sq_steps_alt02, true)
                cw_2.give_up("sq_steps_fork01", sq_steps_fork01, true)
                cw_3.give_up("sq_steps_choke01", sq_steps_choke01, false)
                cw_4.give_up("sq_ambush01", sq_ambush01, true)
                cw_5.give_up("sq_ambush02", sq_ambush02, false)
                cw_6.give_up("sq_ambush03", sq_ambush03, false)
                cw_7.give_up("sq_ambush04", sq_ambush04, true)
                cw_12.give_up("sq_ambush05", sq_ambush05, false)
                cw_14.give_up("sq_ambush06", sq_ambush06, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_steps_alt01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_steps_alt02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_steps_fork01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ambush01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ambush04:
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
    if sq == sq_steps_alt01:
        return cw_0.still_for()
    if sq == sq_steps_alt02:
        return cw_1.still_for()
    if sq == sq_steps_fork01:
        return cw_2.still_for()
    if sq == sq_steps_choke01:
        return cw_3.still_for()
    if sq == sq_ambush01:
        return cw_4.still_for()
    if sq == sq_ambush02:
        return cw_5.still_for()
    if sq == sq_ambush03:
        return cw_6.still_for()
    if sq == sq_ambush04:
        return cw_7.still_for()
    if sq == sq_ambush05:
        return cw_12.still_for()
    if sq == sq_ambush06:
        return cw_14.still_for()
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

# the gate stands from the start (ours: when it came in the original is not known)
@startup()
script ss_gate():
    vex_mega_warpgate.place()

def arm_ghost():
    o_dead_ghost.create()
    pf_placement_gate_ghost.arm()

def ghost_used():
    return pf_placement_gate_ghost.used()

def ghost_disarm():
    pf_placement_gate_ghost.disarm()

def begin_steps():
    sc_steps.wake()

script sc_steps():
    place_squads([sq_steps_alt01, sq_steps_alt02], [])
    sleep_until(squads_dead([sq_steps_alt01, sq_steps_alt02], []))
    place_squads([sq_steps_fork01, sq_steps_choke01], [])
    sleep_until(squads_dead([sq_steps_fork01, sq_steps_choke01], []))
    steps_done = true

def steps_cleared():
    return steps_done

def begin_ambush():
    sc_ambush.wake()

script sc_ambush():
    fight([sq_ambush01, sq_ambush02, sq_ambush03, sq_ambush04, sq_ambush_cloud01, sq_ambush_cloud02, sq_ambush_cloud03, sq_ambush_cloud04], [])
    fight([sq_ambush05, sq_ambush_cloud05], [])
    sleep_until(pm_ambush06_spawn.test_any_inside())
    fight([sq_ambush06, sq_ambush_cloud06], [])
    ambush_done = true

def ambush_cleared():
    return ambush_done
