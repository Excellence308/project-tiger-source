# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\arena_champion\arena_champion\arena_champion_cabal.es
#
# Level 28 cabal. r1 holds the waves, r2 through r4 the VIP, destroy and defend tasks, r5 the
# standard boss.

@activity_bundle(0xf937d0ec)
bool r2_twist_flag = false
bool r3_twist_flag = false
bool r4_twist_flag = false
bool r5_adds_due = false
object cabal_door
object field_4_door_object
static_array<squad, 1> centurion_sniper_squads
static_array<squad, 4> legionary_squads
static_array<squad, 6> psion_squads
static_array<squad, 2> phalanx_squads
static_array<squad, 2> phalanx_major_squads
static_array<squad, 3> centurion_squads
sequence seq_roar
static_array<squad, 1> psion_major_squads
static_array<squad, 3> centurion_major_squads
squad vip_cabal_major
squad sq_boss
sequence seq_fade_in
objective main_objective
arena_champion_vip twist_vip_cabal
arena_champion_destroy cabal_destroy_objects_twist
arena_champion_defend twist_disarm_cabal
arena_champion_cutscene cabal_intro
arena_champion_squadwait cw_0
arena_champion_squadwait cw_1
arena_champion_squadwait cw_2
arena_champion_squadwait cw_3
arena_champion_squadwait cw_4
arena_champion_squadwait cw_5
arena_champion_squadwait cw_6
arena_champion_squadwait cw_7
arena_champion_squadwait cw_8
arena_champion_squadwait cw_9
arena_champion_squadwait cw_10
arena_champion_squadwait cw_11
arena_champion_squadwait cw_12
arena_champion_squadwait cw_13
arena_champion_squadwait cw_14
arena_champion_squadwait cw_15
arena_champion_squadwait cw_16
arena_champion_squadwait cw_17

def arm_squad(sq):
    if sq.was_reported_alive() and sq.alive_count() == 0:
        sq.remove()  # dead since an earlier round: place() alone brings nobody a second time
    sq.set_objective(main_objective)
    main_objective.add_squad(sq)
    order_squad(sq)

# The task of a squad (ours, by its name): without one it stays in the room it is placed in.
def order_squad(sq):
    if sq == centurion_sniper_squads[0]:
        sq.set_task("snipers")
        return
    if sq == sq_boss:
        sq.set_task("boss_task")
        return
    sq.set_task("follow_player_task")

# The wait on a squad (ours, see arena_champion_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == legionary_squads[0]:
        cw_0.mark()
    if sq == legionary_squads[1]:
        cw_1.mark()
    if sq == legionary_squads[2]:
        cw_2.mark()
    if sq == legionary_squads[3]:
        cw_3.mark()
    if sq == psion_squads[0]:
        cw_4.mark()
    if sq == psion_squads[1]:
        cw_5.mark()
    if sq == phalanx_squads[0]:
        cw_6.mark()
    if sq == phalanx_major_squads[0]:
        cw_7.mark()
    if sq == centurion_squads[0]:
        cw_8.mark()
    if sq == phalanx_squads[1]:
        cw_9.mark()
    if sq == psion_major_squads[0]:
        cw_10.mark()
    if sq == phalanx_major_squads[1]:
        cw_11.mark()
    if sq == centurion_squads[1]:
        cw_12.mark()
    if sq == centurion_major_squads[0]:
        cw_13.mark()
    if sq == vip_cabal_major:
        cw_14.mark()
    if sq == sq_boss:
        cw_15.mark()
    if sq == centurion_squads[2]:
        cw_16.mark()
    if sq == centurion_major_squads[1]:
        cw_17.mark()
    pass

def squad_gone(sq):
    if sq == legionary_squads[0]:
        return cw_0.gone(legionary_squads[0], "legionary_squads[0]", true, "in the last fight of this world, before its end")
    if sq == legionary_squads[1]:
        return cw_1.gone(legionary_squads[1], "legionary_squads[1]", true, "in the last fight of this world, before its end")
    if sq == legionary_squads[2]:
        return cw_2.gone(legionary_squads[2], "legionary_squads[2]", false, "")
    if sq == legionary_squads[3]:
        return cw_3.gone(legionary_squads[3], "legionary_squads[3]", false, "")
    if sq == psion_squads[0]:
        return cw_4.gone(psion_squads[0], "psion_squads[0]", true, "in the last fight of this world, before its end")
    if sq == psion_squads[1]:
        return cw_5.gone(psion_squads[1], "psion_squads[1]", true, "in the last fight of this world, before its end")
    if sq == phalanx_squads[0]:
        return cw_6.gone(phalanx_squads[0], "phalanx_squads[0]", true, "in the last fight of this world, before its end")
    if sq == phalanx_major_squads[0]:
        return cw_7.gone(phalanx_major_squads[0], "phalanx_major_squads[0]", false, "")
    if sq == centurion_squads[0]:
        return cw_8.gone(centurion_squads[0], "centurion_squads[0]", true, "in the last fight of this world, before its end")
    if sq == phalanx_squads[1]:
        return cw_9.gone(phalanx_squads[1], "phalanx_squads[1]", true, "in the last fight of this world, before its end")
    if sq == psion_major_squads[0]:
        return cw_10.gone(psion_major_squads[0], "psion_major_squads[0]", false, "")
    if sq == phalanx_major_squads[1]:
        return cw_11.gone(phalanx_major_squads[1], "phalanx_major_squads[1]", false, "")
    if sq == centurion_squads[1]:
        return cw_12.gone(centurion_squads[1], "centurion_squads[1]", true, "in the last fight of this world, before its end")
    if sq == centurion_major_squads[0]:
        return cw_13.gone(centurion_major_squads[0], "centurion_major_squads[0]", true, "in the last fight of this world, before its end")
    if sq == vip_cabal_major:
        return cw_14.gone(vip_cabal_major, "vip_cabal_major", false, "")
    if sq == sq_boss:
        return cw_15.gone(sq_boss, "sq_boss", true, "in the last fight of this world, before its end")
    if sq == centurion_squads[2]:
        return cw_16.gone(centurion_squads[2], "centurion_squads[2]", true, "in the last fight of this world, before its end")
    if sq == centurion_major_squads[1]:
        return cw_17.gone(centurion_major_squads[1], "centurion_major_squads[1]", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(legionary_squads[0], "legionary_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_1.observe(legionary_squads[1], "legionary_squads[1]", true, "in the last fight of this world, before its end") or held
        held = cw_2.observe(legionary_squads[2], "legionary_squads[2]", false, "") or held
        held = cw_3.observe(legionary_squads[3], "legionary_squads[3]", false, "") or held
        held = cw_4.observe(psion_squads[0], "psion_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_5.observe(psion_squads[1], "psion_squads[1]", true, "in the last fight of this world, before its end") or held
        held = cw_6.observe(phalanx_squads[0], "phalanx_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_7.observe(phalanx_major_squads[0], "phalanx_major_squads[0]", false, "") or held
        held = cw_8.observe(centurion_squads[0], "centurion_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_9.observe(phalanx_squads[1], "phalanx_squads[1]", true, "in the last fight of this world, before its end") or held
        held = cw_10.observe(psion_major_squads[0], "psion_major_squads[0]", false, "") or held
        held = cw_11.observe(phalanx_major_squads[1], "phalanx_major_squads[1]", false, "") or held
        held = cw_12.observe(centurion_squads[1], "centurion_squads[1]", true, "in the last fight of this world, before its end") or held
        held = cw_13.observe(centurion_major_squads[0], "centurion_major_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_14.observe(vip_cabal_major, "vip_cabal_major", false, "") or held
        held = cw_15.observe(sq_boss, "sq_boss", true, "in the last fight of this world, before its end") or held
        held = cw_16.observe(centurion_squads[2], "centurion_squads[2]", true, "in the last fight of this world, before its end") or held
        held = cw_17.observe(centurion_major_squads[1], "centurion_major_squads[1]", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("arena_champion: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_16.pending() or cw_17.pending():
            if idle_after([legionary_squads[0], legionary_squads[1], legionary_squads[2], legionary_squads[3], psion_squads[0], psion_squads[1], phalanx_squads[0], phalanx_major_squads[0], centurion_squads[0], phalanx_squads[1], psion_major_squads[0], phalanx_major_squads[1], centurion_squads[1], centurion_major_squads[0], vip_cabal_major, sq_boss, centurion_squads[2], centurion_major_squads[1]], []) > 0:
                cw_0.give_up("legionary_squads[0]", legionary_squads[0], false)
                cw_1.give_up("legionary_squads[1]", legionary_squads[1], false)
                cw_2.give_up("legionary_squads[2]", legionary_squads[2], false)
                cw_3.give_up("legionary_squads[3]", legionary_squads[3], false)
                cw_4.give_up("psion_squads[0]", psion_squads[0], false)
                cw_5.give_up("psion_squads[1]", psion_squads[1], false)
                cw_6.give_up("phalanx_squads[0]", phalanx_squads[0], false)
                cw_7.give_up("phalanx_major_squads[0]", phalanx_major_squads[0], true)
                cw_8.give_up("centurion_squads[0]", centurion_squads[0], true)
                cw_9.give_up("phalanx_squads[1]", phalanx_squads[1], false)
                cw_10.give_up("psion_major_squads[0]", psion_major_squads[0], true)
                cw_11.give_up("phalanx_major_squads[1]", phalanx_major_squads[1], true)
                cw_12.give_up("centurion_squads[1]", centurion_squads[1], true)
                cw_13.give_up("centurion_major_squads[0]", centurion_major_squads[0], true)
                cw_14.give_up("vip_cabal_major", vip_cabal_major, true)
                cw_16.give_up("centurion_squads[2]", centurion_squads[2], true)
                cw_17.give_up("centurion_major_squads[1]", centurion_major_squads[1], true)
            elif (cw_0.met(legionary_squads[0]) or cw_1.met(legionary_squads[1]) or cw_2.met(legionary_squads[2]) or cw_3.met(legionary_squads[3]) or cw_4.met(psion_squads[0]) or cw_5.met(psion_squads[1]) or cw_6.met(phalanx_squads[0]) or cw_7.met(phalanx_major_squads[0]) or cw_8.met(centurion_squads[0]) or cw_9.met(phalanx_squads[1]) or cw_10.met(psion_major_squads[0]) or cw_11.met(phalanx_major_squads[1]) or cw_12.met(centurion_squads[1]) or cw_13.met(centurion_major_squads[0]) or cw_14.met(vip_cabal_major) or cw_16.met(centurion_squads[2]) or cw_17.met(centurion_major_squads[1])) and fight_quiet([legionary_squads[0], legionary_squads[1], legionary_squads[2], legionary_squads[3], psion_squads[0], psion_squads[1], phalanx_squads[0], phalanx_major_squads[0], centurion_squads[0], phalanx_squads[1], psion_major_squads[0], phalanx_major_squads[1], centurion_squads[1], centurion_major_squads[0], vip_cabal_major, sq_boss, centurion_squads[2], centurion_major_squads[1]]):
                cw_0.leave_out("legionary_squads[0]", legionary_squads[0])
                cw_1.leave_out("legionary_squads[1]", legionary_squads[1])
                cw_2.leave_out("legionary_squads[2]", legionary_squads[2])
                cw_3.leave_out("legionary_squads[3]", legionary_squads[3])
                cw_4.leave_out("psion_squads[0]", psion_squads[0])
                cw_5.leave_out("psion_squads[1]", psion_squads[1])
                cw_6.leave_out("phalanx_squads[0]", phalanx_squads[0])
                cw_7.leave_out("phalanx_major_squads[0]", phalanx_major_squads[0])
                cw_8.leave_out("centurion_squads[0]", centurion_squads[0])
                cw_9.leave_out("phalanx_squads[1]", phalanx_squads[1])
                cw_10.leave_out("psion_major_squads[0]", psion_major_squads[0])
                cw_11.leave_out("phalanx_major_squads[1]", phalanx_major_squads[1])
                cw_12.leave_out("centurion_squads[1]", centurion_squads[1])
                cw_13.leave_out("centurion_major_squads[0]", centurion_major_squads[0])
                cw_14.leave_out("vip_cabal_major", vip_cabal_major)
                cw_16.leave_out("centurion_squads[2]", centurion_squads[2])
                cw_17.leave_out("centurion_major_squads[1]", centurion_major_squads[1])

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == phalanx_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == centurion_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == psion_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == phalanx_major_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == centurion_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == centurion_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vip_cabal_major:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == centurion_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == centurion_major_squads[1]:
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
    if sq == legionary_squads[0]:
        return cw_0.still_for()
    if sq == legionary_squads[1]:
        return cw_1.still_for()
    if sq == legionary_squads[2]:
        return cw_2.still_for()
    if sq == legionary_squads[3]:
        return cw_3.still_for()
    if sq == psion_squads[0]:
        return cw_4.still_for()
    if sq == psion_squads[1]:
        return cw_5.still_for()
    if sq == phalanx_squads[0]:
        return cw_6.still_for()
    if sq == phalanx_major_squads[0]:
        return cw_7.still_for()
    if sq == centurion_squads[0]:
        return cw_8.still_for()
    if sq == phalanx_squads[1]:
        return cw_9.still_for()
    if sq == psion_major_squads[0]:
        return cw_10.still_for()
    if sq == phalanx_major_squads[1]:
        return cw_11.still_for()
    if sq == centurion_squads[1]:
        return cw_12.still_for()
    if sq == centurion_major_squads[0]:
        return cw_13.still_for()
    if sq == vip_cabal_major:
        return cw_14.still_for()
    if sq == sq_boss:
        return cw_15.still_for()
    if sq == centurion_squads[2]:
        return cw_16.still_for()
    if sq == centurion_major_squads[1]:
        return cw_17.still_for()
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

# the same with the shorter time a squad the client never reported gets
def fight_quiet(squads):
    for sq in squads:
        v = squad_still(sq)
        if v >= 0 and v < 60:
            return false
    return true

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

trigger_volume tv_cabal
player_monitor pm_cabal bind(tv_cabal)
object_filter of_teleport
hop_on ho_teleport_cabal
object teleport_2
object teleport_3
object teleport_4
object teleport_5
object cabal_dome
object o_warden  # Variks' Servitor, 3 m past the field door: in the way until he has spoken
object o_door_block  # with the next one: an invisible wall at him, across the tunnel (seen in the lab, 56578)
object o_door_block_1
arena_champion_gift wardens_gift

def world_up():
    if not field_4_door_object.is_alive():
        field_4_door_object.create()
    if not cabal_door.is_alive():
        cabal_door.create()
    if cabal_dome.is_alive():
        cabal_dome.delete_object()

def open_field(final):
    if final:
        cabal_dome.create()
        cabal_dome.set_device_position(0)
    else:
        o_warden.create()
        o_warden.set_device_position(0.05)  # recorded: in every round with waves, in no boss's
        o_door_block.create()
        o_door_block_1.create()
    field_4_door_object.set_device_position(1)
    teleport_2.create()
    teleport_3.create()
    teleport_4.create()
    teleport_5.create()

def give_gift():
    wardens_gift.give()

def clear_way():
    o_door_block.delete_object()
    o_door_block_1.delete_object()
    o_warden.set_device_position(1)  # recorded: 14.6 s after the field door, 8 s before the room's own

def enter_field():
    # ours: in footage of the original he is gone about 15 s after the field door opened; here he hovers at the end of the tunnel for good
    o_warden.delete_object()
    sleep(2)
    cabal_door.set_device_position(1)
    sleep_until_timeout(pm_cabal.test_any_inside() and pm_cabal.test_all_inside(), 30)
    if not pm_cabal.test_any_inside() or not pm_cabal.test_all_inside():
        of_teleport.clear()
        of_teleport.add_all_players()
        of_teleport.leave_out(tv_cabal)
        ho_teleport_cabal.set_filter_once(of_teleport)
        sleep(2)
        ho_teleport_cabal.clear_filter()
        sleep_until(pm_cabal.test_any_inside())
    cabal_door.set_device_position(0)

def open_hatch():
    cabal_dome.set_device_position(1)

def clear_hatch():
    cabal_dome.delete_object()

def return_door():
    cabal_door.set_device_position(1)

def close_field():
    wardens_gift.take_away()
    teleport_2.delete_object()
    teleport_3.delete_object()
    teleport_4.delete_object()
    teleport_5.delete_object()
    o_warden.delete_object()
    o_door_block.delete_object()
    o_door_block_1.delete_object()
    cabal_door.set_device_position(0)
    sleep(1.8)
    field_4_door_object.set_device_position(0)

def r1_pre():
    place_group([centurion_sniper_squads[0]])

def r1_wave1():
    place_group([legionary_squads[0], legionary_squads[1], legionary_squads[2], legionary_squads[3], psion_squads[0], psion_squads[1], phalanx_squads[0], phalanx_major_squads[0], centurion_squads[0]])

def r1_wave1_down():
    return squads_dead([legionary_squads[0], legionary_squads[1], legionary_squads[2], legionary_squads[3], psion_squads[0], psion_squads[1], phalanx_squads[0], phalanx_major_squads[0], centurion_squads[0]], [])

def r1_wave2():
    seq_roar.start()
    place_group([legionary_squads[0], legionary_squads[1], legionary_squads[2], legionary_squads[3], psion_squads[0], psion_squads[1], phalanx_squads[0], phalanx_squads[1]])

def r1_wave2_down():
    return squads_dead([legionary_squads[0], legionary_squads[1], legionary_squads[2], legionary_squads[3], psion_squads[0], psion_squads[1], phalanx_squads[0], phalanx_squads[1]], [])

def r1_wave3():
    place_group([legionary_squads[0], legionary_squads[1], legionary_squads[2], legionary_squads[3], psion_squads[0], psion_squads[1], phalanx_squads[0], psion_major_squads[0], phalanx_major_squads[1], centurion_squads[1], centurion_major_squads[0]])

def r1_wave3_down():
    return squads_dead([legionary_squads[0], legionary_squads[1], legionary_squads[2], legionary_squads[3], psion_squads[0], psion_squads[1], phalanx_squads[0], psion_major_squads[0], phalanx_major_squads[1], centurion_squads[1], centurion_major_squads[0]], [])

def r2_twist_begin():
    r2_twist_flag = false
    r2_twist.restart()

def r2_twist_done():
    return r2_twist_flag

script r2_twist():
    twist_vip_cabal.begin()
    place_group([vip_cabal_major])
    twist_vip_cabal.run(vip_cabal_major)
    sleep_until(squads_dead([vip_cabal_major], []))
    twist_vip_cabal.finish()
    r2_twist_flag = true

def r3_twist_begin():
    r3_twist_flag = false
    r3_twist.restart()

def r3_twist_done():
    return r3_twist_flag

script r3_twist():
    cabal_destroy_objects_twist.begin()
    cabal_destroy_objects_twist.finish()
    r3_twist_flag = true

def r4_twist_begin():
    r4_twist_flag = false
    r4_twist.restart()

def r4_twist_done():
    return r4_twist_flag

script r4_twist():
    twist_disarm_cabal.begin()
    twist_disarm_cabal.finish()
    r4_twist_flag = true

def r5_cinematic():
    r5_adds_due = false
    cabal_intro.play()
    r5_adds_timer.restart()

script r5_adds_timer():
    sleep(11)
    r5_adds_due = true

def r5_film_over():
    return cabal_intro.done()

def r5_adds_time():
    return r5_adds_due

def r5_boss():
    place_group([sq_boss])

def r5_boss_freeze():
    sq_boss.activate_temperament("temper_freeze")

def r5_boss_free():
    sq_boss.deactivate_temperament("temper_freeze")
    sq_boss.activate_temperament("0x9d133494")

def r5_boss_down():
    return squads_dead([sq_boss], [])

def r5_fade():
    seq_fade_in.start()

def r5_adds():
    place_group([legionary_squads[0], legionary_squads[1], psion_squads[0], psion_squads[1], phalanx_squads[0], phalanx_squads[1], centurion_squads[0], centurion_squads[1], centurion_squads[2], centurion_major_squads[0], centurion_major_squads[1]])

def r5_adds_down():
    return squads_dead([legionary_squads[0], legionary_squads[1], psion_squads[0], psion_squads[1], phalanx_squads[0], phalanx_squads[1], centurion_squads[0], centurion_squads[1], centurion_squads[2], centurion_major_squads[0], centurion_major_squads[1]], [])

def r5_adds_kill():
    legionary_squads[0].kill()
    legionary_squads[1].kill()
    psion_squads[0].kill()
    psion_squads[1].kill()
    phalanx_squads[0].kill()
    phalanx_squads[1].kill()
    centurion_squads[0].kill()
    centurion_squads[1].kill()
    centurion_squads[2].kill()
    centurion_major_squads[0].kill()
    centurion_major_squads[1].kill()
