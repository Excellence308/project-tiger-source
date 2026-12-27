# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_rock\quest_rock\bundle_7e4ce41d.es
#
# The engineering: the bundle 0x7e4ce41d (slice set 56; no name found for it). Written: the eight
# squads (the antenna's three, the upstairs three and the two that leave), the antenna and its
# light and the antenna's interaction (pf_placement_find_antenna, an object with an interactable),
# and the two spawn triggers with their volumes. The groups, their order and which trigger each
# waits for (the one of its own name) are ours (inferred from the names). Not written: the
# engineering door and its monitor, the leaving despawn trigger, the enemy objective
# (obj_engineering_main), the goblin actor row, the squad members, the 15 dynamic and five
# explosive objects, the cover point set, the firing areas and influencer sets: nothing says what
# places them.

@activity_bundle(0x7e4ce41d)
bool antenna_done = false
bool upstairs_done = false
bool leaving_done = false
trigger_volume tv_eng_upstairs_spawn
player_trigger pt_eng_upstairs_spawn bind(tv_eng_upstairs_spawn)
trigger_volume tv_eng_leaving_spawn
player_trigger pt_eng_leaving_spawn bind(tv_eng_leaving_spawn)
object o_antenna
object o_antenna_light
squad sq_eng_antenna_anchor01
squad sq_eng_antenna_back01
squad sq_eng_antenna_left01
squad sq_eng_upstairs_main
squad sq_eng_upstairs_balcony
squad sq_eng_upstairs_flank
squad sq_eng_leaving01
squad sq_eng_leaving02
objective obj_engineering_main
quest_rock_interact pf_placement_find_antenna
quest_rock_squadwait cw_0
quest_rock_squadwait cw_1
quest_rock_squadwait cw_2
quest_rock_squadwait cw_3
quest_rock_squadwait cw_4
quest_rock_squadwait cw_5
quest_rock_squadwait cw_6
quest_rock_squadwait cw_7

def arm_squad(sq):
    sq.set_objective(obj_engineering_main)

# The wait on a squad (ours, see quest_rock_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_eng_antenna_anchor01:
        cw_0.mark()
    if sq == sq_eng_antenna_back01:
        cw_1.mark()
    if sq == sq_eng_antenna_left01:
        cw_2.mark()
    if sq == sq_eng_upstairs_main:
        cw_3.mark()
    if sq == sq_eng_upstairs_balcony:
        cw_4.mark()
    if sq == sq_eng_upstairs_flank:
        cw_5.mark()
    if sq == sq_eng_leaving01:
        cw_6.mark()
    if sq == sq_eng_leaving02:
        cw_7.mark()
    pass

def squad_gone(sq):
    if sq == sq_eng_antenna_anchor01:
        return cw_0.gone(sq_eng_antenna_anchor01, "sq_eng_antenna_anchor01", false, "")
    if sq == sq_eng_antenna_back01:
        return cw_1.gone(sq_eng_antenna_back01, "sq_eng_antenna_back01", false, "")
    if sq == sq_eng_antenna_left01:
        return cw_2.gone(sq_eng_antenna_left01, "sq_eng_antenna_left01", false, "")
    if sq == sq_eng_upstairs_main:
        return cw_3.gone(sq_eng_upstairs_main, "sq_eng_upstairs_main", false, "")
    if sq == sq_eng_upstairs_balcony:
        return cw_4.gone(sq_eng_upstairs_balcony, "sq_eng_upstairs_balcony", false, "")
    if sq == sq_eng_upstairs_flank:
        return cw_5.gone(sq_eng_upstairs_flank, "sq_eng_upstairs_flank", false, "")
    if sq == sq_eng_leaving01:
        return cw_6.gone(sq_eng_leaving01, "sq_eng_leaving01", false, "")
    if sq == sq_eng_leaving02:
        return cw_7.gone(sq_eng_leaving02, "sq_eng_leaving02", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_eng_antenna_anchor01, "sq_eng_antenna_anchor01", false, "") or held
        held = cw_1.observe(sq_eng_antenna_back01, "sq_eng_antenna_back01", false, "") or held
        held = cw_2.observe(sq_eng_antenna_left01, "sq_eng_antenna_left01", false, "") or held
        held = cw_3.observe(sq_eng_upstairs_main, "sq_eng_upstairs_main", false, "") or held
        held = cw_4.observe(sq_eng_upstairs_balcony, "sq_eng_upstairs_balcony", false, "") or held
        held = cw_5.observe(sq_eng_upstairs_flank, "sq_eng_upstairs_flank", false, "") or held
        held = cw_6.observe(sq_eng_leaving01, "sq_eng_leaving01", false, "") or held
        held = cw_7.observe(sq_eng_leaving02, "sq_eng_leaving02", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("quest_rock: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending():
            if idle_after([sq_eng_antenna_anchor01, sq_eng_antenna_back01, sq_eng_antenna_left01, sq_eng_upstairs_main, sq_eng_upstairs_balcony, sq_eng_upstairs_flank, sq_eng_leaving01, sq_eng_leaving02], []) > 0:
                cw_0.give_up("sq_eng_antenna_anchor01", sq_eng_antenna_anchor01, true)
                cw_1.give_up("sq_eng_antenna_back01", sq_eng_antenna_back01, true)
                cw_2.give_up("sq_eng_antenna_left01", sq_eng_antenna_left01, true)
                cw_3.give_up("sq_eng_upstairs_main", sq_eng_upstairs_main, true)
                cw_4.give_up("sq_eng_upstairs_balcony", sq_eng_upstairs_balcony, false)
                cw_5.give_up("sq_eng_upstairs_flank", sq_eng_upstairs_flank, false)
                cw_6.give_up("sq_eng_leaving01", sq_eng_leaving01, false)
                cw_7.give_up("sq_eng_leaving02", sq_eng_leaving02, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_eng_antenna_anchor01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_eng_antenna_back01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_eng_antenna_left01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_eng_upstairs_main:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_eng_leaving02:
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
    if sq == sq_eng_antenna_anchor01:
        return cw_0.still_for()
    if sq == sq_eng_antenna_back01:
        return cw_1.still_for()
    if sq == sq_eng_antenna_left01:
        return cw_2.still_for()
    if sq == sq_eng_upstairs_main:
        return cw_3.still_for()
    if sq == sq_eng_upstairs_balcony:
        return cw_4.still_for()
    if sq == sq_eng_upstairs_flank:
        return cw_5.still_for()
    if sq == sq_eng_leaving01:
        return cw_6.still_for()
    if sq == sq_eng_leaving02:
        return cw_7.still_for()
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

def raise_antenna():
    o_antenna.create()
    o_antenna_light.create()

def arm_antenna():
    pf_placement_find_antenna.arm()

def antenna_used():
    return pf_placement_find_antenna.used()

def antenna_disarm():
    pf_placement_find_antenna.disarm()

def begin_antenna():
    sc_antenna.wake()

script sc_antenna():
    place_squads([sq_eng_antenna_anchor01, sq_eng_antenna_back01, sq_eng_antenna_left01], [])
    sleep_until(squads_dead([sq_eng_antenna_anchor01, sq_eng_antenna_back01, sq_eng_antenna_left01], []))
    antenna_done = true

def antenna_cleared():
    return antenna_done

def begin_upstairs():
    sc_upstairs.wake()

script sc_upstairs():
    pt_eng_upstairs_spawn.reset()
    sleep_until(pt_eng_upstairs_spawn.is_triggered())
    place_squads([sq_eng_upstairs_main, sq_eng_upstairs_balcony, sq_eng_upstairs_flank], [])
    sleep_until(squads_dead([sq_eng_upstairs_main, sq_eng_upstairs_balcony, sq_eng_upstairs_flank], []))
    upstairs_done = true

def upstairs_cleared():
    return upstairs_done

def begin_leaving():
    sc_leaving.wake()

script sc_leaving():
    pt_eng_leaving_spawn.reset()
    sleep_until(pt_eng_leaving_spawn.is_triggered())
    place_squads([sq_eng_leaving01, sq_eng_leaving02], [])
    sleep_until(squads_dead([sq_eng_leaving01, sq_eng_leaving02], []))
    leaving_done = true

def leaving_cleared():
    return leaving_done
