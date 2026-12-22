# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_vampire\strike_vampire\bundle_b4046ff3.es
#
# The moon throne: the encounter of phase_moonthrone_main, bundle 0xb4046ff3 (no name found). The
# captain's crew, the ships' crews and the boss. The teleporter's objects (o_teleporter_*) are
# created as the rows name them; whether that gets a player aboard the ketch is not known (issue
# #952). The non-combat boss and the dropship are not written.

@activity_bundle(0xb4046ff3)
bool guard_done = false
bool ships_done = false
bool boss_done = false
trigger_volume tv_start
player_trigger pt_start bind(tv_start)
trigger_volume tv_player_advanced
player_trigger pt_player_advanced bind(tv_player_advanced)
trigger_volume tv_ketch
player_trigger pt_ketch bind(tv_ketch)
squad_member sq_boss__boss
object o_teleporter_destination
object o_teleporter_destination_1
object o_teleporter_destination_2
object o_teleporter_gravlift
object o_teleporter_phantom
object o_teleporter_illum
squad sq_captain
squad sq_vandals_right
squad sq_sniper_rock
squad sq_sniper_back_left
squad sq_sniper_back_right
squad sq_sniper_teleporter_left
squad sq_sniper_teleporter_right
squad sq_sniper_far_right
squad sq_vandal_sword_left
squad sq_vandal_sword_right
squad sq_dreg_major_left
squad sq_dreg_major_right
squad sq_ship_right_melee
squad sq_ship_right_captain
squad sq_ship_left_captain
squad sq_ship_left_melee
squad sq_ship_left_snipers
squad sq_boss
strike_vampire_squadwait cw_0
strike_vampire_squadwait cw_1
strike_vampire_squadwait cw_2
strike_vampire_squadwait cw_3
strike_vampire_squadwait cw_4
strike_vampire_squadwait cw_5
strike_vampire_squadwait cw_6
strike_vampire_squadwait cw_7
strike_vampire_squadwait cw_8
strike_vampire_squadwait cw_9
strike_vampire_squadwait cw_10
strike_vampire_squadwait cw_11
strike_vampire_squadwait cw_12
strike_vampire_squadwait cw_13
strike_vampire_squadwait cw_14
strike_vampire_squadwait cw_15
strike_vampire_squadwait cw_16

def arm_squad(sq):
    pass

# The wait on a squad (ours, see strike_vampire_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_captain:
        cw_0.mark()
    if sq == sq_vandals_right:
        cw_1.mark()
    if sq == sq_sniper_rock:
        cw_2.mark()
    if sq == sq_sniper_back_left:
        cw_3.mark()
    if sq == sq_sniper_back_right:
        cw_4.mark()
    if sq == sq_sniper_teleporter_left:
        cw_5.mark()
    if sq == sq_sniper_teleporter_right:
        cw_6.mark()
    if sq == sq_sniper_far_right:
        cw_7.mark()
    if sq == sq_vandal_sword_left:
        cw_8.mark()
    if sq == sq_vandal_sword_right:
        cw_9.mark()
    if sq == sq_dreg_major_left:
        cw_10.mark()
    if sq == sq_dreg_major_right:
        cw_11.mark()
    if sq == sq_ship_right_melee:
        cw_12.mark()
    if sq == sq_ship_right_captain:
        cw_13.mark()
    if sq == sq_ship_left_captain:
        cw_14.mark()
    if sq == sq_ship_left_melee:
        cw_15.mark()
    if sq == sq_ship_left_snipers:
        cw_16.mark()
    pass

def squad_gone(sq):
    if sq == sq_captain:
        return cw_0.gone(sq_captain, "sq_captain", false, "")
    if sq == sq_vandals_right:
        return cw_1.gone(sq_vandals_right, "sq_vandals_right", false, "")
    if sq == sq_sniper_rock:
        return cw_2.gone(sq_sniper_rock, "sq_sniper_rock", false, "")
    if sq == sq_sniper_back_left:
        return cw_3.gone(sq_sniper_back_left, "sq_sniper_back_left", false, "")
    if sq == sq_sniper_back_right:
        return cw_4.gone(sq_sniper_back_right, "sq_sniper_back_right", false, "")
    if sq == sq_sniper_teleporter_left:
        return cw_5.gone(sq_sniper_teleporter_left, "sq_sniper_teleporter_left", false, "")
    if sq == sq_sniper_teleporter_right:
        return cw_6.gone(sq_sniper_teleporter_right, "sq_sniper_teleporter_right", false, "")
    if sq == sq_sniper_far_right:
        return cw_7.gone(sq_sniper_far_right, "sq_sniper_far_right", false, "")
    if sq == sq_vandal_sword_left:
        return cw_8.gone(sq_vandal_sword_left, "sq_vandal_sword_left", false, "")
    if sq == sq_vandal_sword_right:
        return cw_9.gone(sq_vandal_sword_right, "sq_vandal_sword_right", false, "")
    if sq == sq_dreg_major_left:
        return cw_10.gone(sq_dreg_major_left, "sq_dreg_major_left", false, "")
    if sq == sq_dreg_major_right:
        return cw_11.gone(sq_dreg_major_right, "sq_dreg_major_right", false, "")
    if sq == sq_ship_right_melee:
        return cw_12.gone(sq_ship_right_melee, "sq_ship_right_melee", false, "")
    if sq == sq_ship_right_captain:
        return cw_13.gone(sq_ship_right_captain, "sq_ship_right_captain", false, "")
    if sq == sq_ship_left_captain:
        return cw_14.gone(sq_ship_left_captain, "sq_ship_left_captain", false, "")
    if sq == sq_ship_left_melee:
        return cw_15.gone(sq_ship_left_melee, "sq_ship_left_melee", false, "")
    if sq == sq_ship_left_snipers:
        return cw_16.gone(sq_ship_left_snipers, "sq_ship_left_snipers", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_captain, "sq_captain", false, "") or held
        held = cw_1.observe(sq_vandals_right, "sq_vandals_right", false, "") or held
        held = cw_2.observe(sq_sniper_rock, "sq_sniper_rock", false, "") or held
        held = cw_3.observe(sq_sniper_back_left, "sq_sniper_back_left", false, "") or held
        held = cw_4.observe(sq_sniper_back_right, "sq_sniper_back_right", false, "") or held
        held = cw_5.observe(sq_sniper_teleporter_left, "sq_sniper_teleporter_left", false, "") or held
        held = cw_6.observe(sq_sniper_teleporter_right, "sq_sniper_teleporter_right", false, "") or held
        held = cw_7.observe(sq_sniper_far_right, "sq_sniper_far_right", false, "") or held
        held = cw_8.observe(sq_vandal_sword_left, "sq_vandal_sword_left", false, "") or held
        held = cw_9.observe(sq_vandal_sword_right, "sq_vandal_sword_right", false, "") or held
        held = cw_10.observe(sq_dreg_major_left, "sq_dreg_major_left", false, "") or held
        held = cw_11.observe(sq_dreg_major_right, "sq_dreg_major_right", false, "") or held
        held = cw_12.observe(sq_ship_right_melee, "sq_ship_right_melee", false, "") or held
        held = cw_13.observe(sq_ship_right_captain, "sq_ship_right_captain", false, "") or held
        held = cw_14.observe(sq_ship_left_captain, "sq_ship_left_captain", false, "") or held
        held = cw_15.observe(sq_ship_left_melee, "sq_ship_left_melee", false, "") or held
        held = cw_16.observe(sq_ship_left_snipers, "sq_ship_left_snipers", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_vampire: no squad report from the game yet in this world: waits hold")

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

def begin_guard():
    o_teleporter_destination.create()
    o_teleporter_destination_1.create()
    o_teleporter_destination_2.create()
    o_teleporter_gravlift.create()
    o_teleporter_phantom.create()
    o_teleporter_illum.create()
    sc_guard.wake()

script sc_guard():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from tester runs
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_start.reset()
    pt_player_advanced.reset()
    sleep_until(pt_start.is_triggered())
    fight([sq_captain, sq_vandals_right, sq_sniper_rock, sq_sniper_back_left, sq_sniper_back_right, sq_sniper_teleporter_left, sq_sniper_teleporter_right, sq_sniper_far_right, sq_vandal_sword_left, sq_vandal_sword_right, sq_dreg_major_left, sq_dreg_major_right], [])
    guard_done = true
    sleep_until(pt_player_advanced.is_triggered())
    fight([sq_ship_right_melee, sq_ship_right_captain, sq_ship_left_captain, sq_ship_left_melee, sq_ship_left_snipers], [])
    ships_done = true

def guard_cleared():
    return guard_done

def ships_cleared():
    return ships_done

def begin_boss():
    sc_boss.wake()

script sc_boss():
    pt_ketch.reset()
    sleep_until_timeout(pt_ketch.is_triggered(), 180)  # open value: ours
    place_squads([sq_boss], [])
    wait_fall(sq_boss__boss)
    boss_done = true

def boss_cleared():
    return boss_done
