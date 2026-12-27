# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_venus_m06_ketch\act_venus_m06_ketch\bundle_3a9ab084.es
#
# The dock: the encounter of phase_ketch_infiltrate, in the bundle 0x3a9ab084 (slice set 48; no
# name found for it). The den's entrance squad, the dock's four squads, anchor and snipers, the
# bridge's squads and snipers, the bay's squads, captain, vandals and snipers, and the skiff (with
# its pilot). Authored from the row names; the order, and which squads come at which volume, are
# ours (the rows say neither). Not written: the candy objects (dynamic and explosive), the firing
# areas, the skiff's control-point sets, the kill volumes, the squad groups (the rows list no
# children) and the encounter's AI objective.

@activity_bundle(0x3a9ab084)
bool fight_done = false
trigger_volume tv_dock01
player_trigger pt_dock01 bind(tv_dock01)
trigger_volume tv_dock02
player_trigger pt_dock02 bind(tv_dock02)
trigger_volume tv_dock03
player_trigger pt_dock03 bind(tv_dock03)
trigger_volume tv_bay01
player_trigger pt_bay01 bind(tv_bay01)
trigger_volume tv_skiff
player_trigger pt_skiff bind(tv_skiff)
squad sq_den_entrance
objective obj_fallen_dock_m06
squad sq_dock01
squad sq_dock02
squad sq_dock_sniper01
squad sq_dock03
squad sq_dock04
squad sq_dock_anchor
squad sq_dock_sniper02
squad sq_bridge01
squad sq_bridge02
squad sq_bridge03
squad sq_bridge_sniper01
squad sq_bridge_sniper02
squad sq_bay01
squad sq_bay02
squad sq_bay_captain
squad sq_bay_vandals
squad sq_bay_sniper01
squad sq_bay_sniper02
squad sq_skiff
act_venus_m06_ketch_squadwait cw_0
act_venus_m06_ketch_squadwait cw_1
act_venus_m06_ketch_squadwait cw_2
act_venus_m06_ketch_squadwait cw_3
act_venus_m06_ketch_squadwait cw_5
act_venus_m06_ketch_squadwait cw_6
act_venus_m06_ketch_squadwait cw_7
act_venus_m06_ketch_squadwait cw_8
act_venus_m06_ketch_squadwait cw_9
act_venus_m06_ketch_squadwait cw_10
act_venus_m06_ketch_squadwait cw_11
act_venus_m06_ketch_squadwait cw_12
act_venus_m06_ketch_squadwait cw_13
act_venus_m06_ketch_squadwait cw_15
act_venus_m06_ketch_squadwait cw_16
act_venus_m06_ketch_squadwait cw_17
act_venus_m06_ketch_squadwait cw_18
act_venus_m06_ketch_squadwait cw_19
static_array<object, 15> candy_dynamic_objects

def arm_squad(sq):
    sq.set_objective(obj_fallen_dock_m06)

# The wait on a squad (ours, see act_venus_m06_ketch_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_den_entrance:
        cw_0.mark()
    if sq == sq_dock01:
        cw_1.mark()
    if sq == sq_dock02:
        cw_2.mark()
    if sq == sq_dock_sniper01:
        cw_3.mark()
    if sq == sq_dock04:
        cw_5.mark()
    if sq == sq_dock_anchor:
        cw_6.mark()
    if sq == sq_dock_sniper02:
        cw_7.mark()
    if sq == sq_bridge01:
        cw_8.mark()
    if sq == sq_bridge02:
        cw_9.mark()
    if sq == sq_bridge03:
        cw_10.mark()
    if sq == sq_bridge_sniper01:
        cw_11.mark()
    if sq == sq_bridge_sniper02:
        cw_12.mark()
    if sq == sq_bay01:
        cw_13.mark()
    if sq == sq_bay_captain:
        cw_15.mark()
    if sq == sq_bay_vandals:
        cw_16.mark()
    if sq == sq_bay_sniper01:
        cw_17.mark()
    if sq == sq_bay_sniper02:
        cw_18.mark()
    if sq == sq_skiff:
        cw_19.mark()
    pass

def squad_gone(sq):
    if sq == sq_den_entrance:
        return cw_0.gone(sq_den_entrance, "sq_den_entrance", false, "")
    if sq == sq_dock01:
        return cw_1.gone(sq_dock01, "sq_dock01", false, "")
    if sq == sq_dock02:
        return cw_2.gone(sq_dock02, "sq_dock02", false, "")
    if sq == sq_dock_sniper01:
        return cw_3.gone(sq_dock_sniper01, "sq_dock_sniper01", false, "")
    if sq == sq_dock04:
        return cw_5.gone(sq_dock04, "sq_dock04", false, "")
    if sq == sq_dock_anchor:
        return cw_6.gone(sq_dock_anchor, "sq_dock_anchor", false, "")
    if sq == sq_dock_sniper02:
        return cw_7.gone(sq_dock_sniper02, "sq_dock_sniper02", false, "")
    if sq == sq_bridge01:
        return cw_8.gone(sq_bridge01, "sq_bridge01", false, "")
    if sq == sq_bridge02:
        return cw_9.gone(sq_bridge02, "sq_bridge02", false, "")
    if sq == sq_bridge03:
        return cw_10.gone(sq_bridge03, "sq_bridge03", false, "")
    if sq == sq_bridge_sniper01:
        return cw_11.gone(sq_bridge_sniper01, "sq_bridge_sniper01", false, "")
    if sq == sq_bridge_sniper02:
        return cw_12.gone(sq_bridge_sniper02, "sq_bridge_sniper02", false, "")
    if sq == sq_bay01:
        return cw_13.gone(sq_bay01, "sq_bay01", false, "")
    if sq == sq_bay_captain:
        return cw_15.gone(sq_bay_captain, "sq_bay_captain", false, "")
    if sq == sq_bay_vandals:
        return cw_16.gone(sq_bay_vandals, "sq_bay_vandals", false, "")
    if sq == sq_bay_sniper01:
        return cw_17.gone(sq_bay_sniper01, "sq_bay_sniper01", false, "")
    if sq == sq_bay_sniper02:
        return cw_18.gone(sq_bay_sniper02, "sq_bay_sniper02", false, "")
    if sq == sq_skiff:
        return cw_19.skip("sq_skiff")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_den_entrance, "sq_den_entrance", false, "") or held
        held = cw_1.observe(sq_dock01, "sq_dock01", false, "") or held
        held = cw_2.observe(sq_dock02, "sq_dock02", false, "") or held
        held = cw_3.observe(sq_dock_sniper01, "sq_dock_sniper01", false, "") or held
        held = cw_5.observe(sq_dock04, "sq_dock04", false, "") or held
        held = cw_6.observe(sq_dock_anchor, "sq_dock_anchor", false, "") or held
        held = cw_7.observe(sq_dock_sniper02, "sq_dock_sniper02", false, "") or held
        held = cw_8.observe(sq_bridge01, "sq_bridge01", false, "") or held
        held = cw_9.observe(sq_bridge02, "sq_bridge02", false, "") or held
        held = cw_10.observe(sq_bridge03, "sq_bridge03", false, "") or held
        held = cw_11.observe(sq_bridge_sniper01, "sq_bridge_sniper01", false, "") or held
        held = cw_12.observe(sq_bridge_sniper02, "sq_bridge_sniper02", false, "") or held
        held = cw_13.observe(sq_bay01, "sq_bay01", false, "") or held
        held = cw_15.observe(sq_bay_captain, "sq_bay_captain", false, "") or held
        held = cw_16.observe(sq_bay_vandals, "sq_bay_vandals", false, "") or held
        held = cw_17.observe(sq_bay_sniper01, "sq_bay_sniper01", false, "") or held
        held = cw_18.observe(sq_bay_sniper02, "sq_bay_sniper02", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_venus_m06_ketch: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending():
            if idle_after([sq_den_entrance, sq_dock01, sq_dock02, sq_dock_sniper01, sq_dock04, sq_dock_anchor, sq_dock_sniper02, sq_bridge01, sq_bridge02, sq_bridge03, sq_bridge_sniper01, sq_bridge_sniper02, sq_bay01, sq_bay_captain, sq_bay_vandals, sq_bay_sniper01, sq_bay_sniper02], []) > 0:
                cw_0.give_up("sq_den_entrance", sq_den_entrance, false)
                cw_1.give_up("sq_dock01", sq_dock01, false)
                cw_2.give_up("sq_dock02", sq_dock02, false)
                cw_3.give_up("sq_dock_sniper01", sq_dock_sniper01, false)
                cw_5.give_up("sq_dock04", sq_dock04, true)
                cw_6.give_up("sq_dock_anchor", sq_dock_anchor, false)
                cw_7.give_up("sq_dock_sniper02", sq_dock_sniper02, false)
                cw_8.give_up("sq_bridge01", sq_bridge01, true)
                cw_9.give_up("sq_bridge02", sq_bridge02, false)
                cw_10.give_up("sq_bridge03", sq_bridge03, false)
                cw_11.give_up("sq_bridge_sniper01", sq_bridge_sniper01, false)
                cw_12.give_up("sq_bridge_sniper02", sq_bridge_sniper02, false)
                cw_13.give_up("sq_bay01", sq_bay01, true)
                cw_15.give_up("sq_bay_captain", sq_bay_captain, true)
                cw_16.give_up("sq_bay_vandals", sq_bay_vandals, true)
                cw_17.give_up("sq_bay_sniper01", sq_bay_sniper01, false)
                cw_18.give_up("sq_bay_sniper02", sq_bay_sniper02, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_dock04:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bridge01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bay01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bay_captain:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bay_vandals:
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
    if sq == sq_den_entrance:
        return cw_0.still_for()
    if sq == sq_dock01:
        return cw_1.still_for()
    if sq == sq_dock02:
        return cw_2.still_for()
    if sq == sq_dock_sniper01:
        return cw_3.still_for()
    if sq == sq_dock04:
        return cw_5.still_for()
    if sq == sq_dock_anchor:
        return cw_6.still_for()
    if sq == sq_dock_sniper02:
        return cw_7.still_for()
    if sq == sq_bridge01:
        return cw_8.still_for()
    if sq == sq_bridge02:
        return cw_9.still_for()
    if sq == sq_bridge03:
        return cw_10.still_for()
    if sq == sq_bridge_sniper01:
        return cw_11.still_for()
    if sq == sq_bridge_sniper02:
        return cw_12.still_for()
    if sq == sq_bay01:
        return cw_13.still_for()
    if sq == sq_bay_captain:
        return cw_15.still_for()
    if sq == sq_bay_vandals:
        return cw_16.still_for()
    if sq == sq_bay_sniper01:
        return cw_17.still_for()
    if sq == sq_bay_sniper02:
        return cw_18.still_for()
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

def begin_fight():
    sc_fight.wake()

script sc_fight():
    arm_squad(sq_den_entrance)
    sq_den_entrance.set_task("0xDB04BEEB")  # ours (name match)
    carry_mark(sq_den_entrance)
    sq_den_entrance.place()
    sleep_until(squads_dead([sq_den_entrance], []))
    pt_dock01.reset()
    sleep_until(pt_dock01.is_triggered())
    fight([sq_dock01, sq_dock02, sq_dock_sniper01], [])
    pt_dock02.reset()
    sleep_until(pt_dock02.is_triggered())
    place_squads([sq_dock04, sq_dock_sniper02], [])
    arm_squad(sq_dock_anchor)
    sq_dock_anchor.set_task("0x367DA784")  # ours (name match)
    carry_mark(sq_dock_anchor)
    sq_dock_anchor.place()
    sleep_until(squads_dead([sq_dock04, sq_dock_anchor, sq_dock_sniper02], []))
    pt_dock03.reset()
    sleep_until(pt_dock03.is_triggered())
    fight([sq_bridge01, sq_bridge02, sq_bridge03, sq_bridge_sniper01, sq_bridge_sniper02], [])
    pt_bay01.reset()
    sleep_until(pt_bay01.is_triggered())
    fight([sq_bay01, sq_bay_captain, sq_bay_vandals, sq_bay_sniper01, sq_bay_sniper02], [])
    pt_skiff.reset()
    sleep_until(pt_skiff.is_triggered())
    fight([sq_skiff], [])
    fight_done = true

def cleared():
    return fight_done

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_den_entrance.area_passed()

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
