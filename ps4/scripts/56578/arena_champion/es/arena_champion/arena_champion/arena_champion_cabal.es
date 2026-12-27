# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\arena_champion\arena_champion\arena_champion_cabal.es
#
# The cabal encounter of Prison of Elders (level 28), in the bundle 0xf937d0ec (slice set 8; no
# name found for it): the rounds that use it are round 3 (destroy twist), round 5 (boss). The
# squads each wave places, the twist and the boss are the live captures' for this level (order and
# row identity; the offsets are ours, see the phase). Each squad's wait is the shared rule of
# carry.mjs (arena_champion_squadwait.esu): a squad counts as fallen once the client reported it
# alive and its count held at 0 for 3 s; one the client never reports is carried on after 60 s,
# except a boss and the last fight of the level, which are never carried on. Not written: the
# hop-ons (ho_teleport_cabal, ho_cabalarea), the performances (the machine cues of the bosses),
# the mines, the field doors and blocks, the warden's gift, the AI objectives and nav points of
# the vip twist, the squad groups and the firing areas. Ours: the exit teleports (teleport_2..5)
# are made when a round is cleared, as the capture shows them touched then; the door is opened a
# few seconds before the cue.

@activity_bundle(0xf937d0ec)
bool r3_twist_flag = false
bool r5_adds_due = false
object cabal_door
object field_4_door_object
object teleport_2
object teleport_3
object teleport_4
object teleport_5
object cabal_dome
static_array<squad, 1> centurion_sniper_squads
static_array<squad, 4> legionary_squads
static_array<squad, 6> psion_squads
static_array<squad, 2> phalanx_squads
static_array<squad, 2> phalanx_major_squads
static_array<squad, 3> centurion_squads
sequence seq_roar
static_array<squad, 1> psion_major_squads
static_array<squad, 3> centurion_major_squads
squad sq_boss
sequence seq_fade_in
objective main_objective
arena_champion_destroy cabal_destroy_objects_twist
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

def arm_squad(sq):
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
    if sq == sq_boss:
        cw_14.mark()
    if sq == centurion_squads[2]:
        cw_15.mark()
    if sq == centurion_major_squads[1]:
        cw_16.mark()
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
    if sq == sq_boss:
        return cw_14.gone(sq_boss, "sq_boss", true, "in the last fight of this world, before its end")
    if sq == centurion_squads[2]:
        return cw_15.gone(centurion_squads[2], "centurion_squads[2]", true, "in the last fight of this world, before its end")
    if sq == centurion_major_squads[1]:
        return cw_16.gone(centurion_major_squads[1], "centurion_major_squads[1]", true, "in the last fight of this world, before its end")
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
        held = cw_14.observe(sq_boss, "sq_boss", true, "in the last fight of this world, before its end") or held
        held = cw_15.observe(centurion_squads[2], "centurion_squads[2]", true, "in the last fight of this world, before its end") or held
        held = cw_16.observe(centurion_major_squads[1], "centurion_major_squads[1]", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("arena_champion: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_15.pending() or cw_16.pending():
            if idle_after([legionary_squads[0], legionary_squads[1], legionary_squads[2], legionary_squads[3], psion_squads[0], psion_squads[1], phalanx_squads[0], phalanx_major_squads[0], centurion_squads[0], phalanx_squads[1], psion_major_squads[0], phalanx_major_squads[1], centurion_squads[1], centurion_major_squads[0], sq_boss, centurion_squads[2], centurion_major_squads[1]], []) > 0:
                cw_0.give_up("legionary_squads[0]", legionary_squads[0], true)
                cw_1.give_up("legionary_squads[1]", legionary_squads[1], true)
                cw_2.give_up("legionary_squads[2]", legionary_squads[2], true)
                cw_3.give_up("legionary_squads[3]", legionary_squads[3], true)
                cw_4.give_up("psion_squads[0]", psion_squads[0], true)
                cw_5.give_up("psion_squads[1]", psion_squads[1], true)
                cw_6.give_up("phalanx_squads[0]", phalanx_squads[0], true)
                cw_7.give_up("phalanx_major_squads[0]", phalanx_major_squads[0], true)
                cw_8.give_up("centurion_squads[0]", centurion_squads[0], true)
                cw_9.give_up("phalanx_squads[1]", phalanx_squads[1], true)
                cw_10.give_up("psion_major_squads[0]", psion_major_squads[0], true)
                cw_11.give_up("phalanx_major_squads[1]", phalanx_major_squads[1], true)
                cw_12.give_up("centurion_squads[1]", centurion_squads[1], true)
                cw_13.give_up("centurion_major_squads[0]", centurion_major_squads[0], true)
                cw_15.give_up("centurion_squads[2]", centurion_squads[2], true)
                cw_16.give_up("centurion_major_squads[1]", centurion_major_squads[1], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == legionary_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == legionary_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == legionary_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == legionary_squads[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == psion_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == psion_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == phalanx_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == phalanx_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == centurion_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == phalanx_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == psion_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == phalanx_major_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == centurion_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == centurion_major_squads[0]:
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
    if sq == sq_boss:
        return cw_14.still_for()
    if sq == centurion_squads[2]:
        return cw_15.still_for()
    if sq == centurion_major_squads[1]:
        return cw_16.still_for()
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

def r3_door():
    field_4_door_object.set_device_position(1)
    r3_door_pulse.wake()

script r3_door_pulse():  # ours: the faction door 2 s after the door step, open 9 s
    sleep(2)
    cabal_door.set_device_position(1)
    sleep(9)
    cabal_door.set_device_position(0)

def r3_round_start():
    field_4_door_object.set_device_position(1)

def r3_round_end():
    cabal_door.set_device_position(1)

def r3_airlock_close():  # ours: the 1.8 s between the two
    cabal_door.set_device_position(0)
    sleep(1.8)
    field_4_door_object.set_device_position(0)

def r3_exit():
    teleport_2.create()
    teleport_3.create()
    teleport_4.create()
    teleport_5.create()

def r3_pre():
    place_group([centurion_sniper_squads[0]])

def r3_wave1():
    place_group([legionary_squads[0], legionary_squads[1], legionary_squads[2], legionary_squads[3], psion_squads[0], psion_squads[1], phalanx_squads[0], phalanx_major_squads[0], centurion_squads[0]])

def r3_wave1_down():
    return squads_dead([legionary_squads[0], legionary_squads[1], legionary_squads[2], legionary_squads[3], psion_squads[0], psion_squads[1], phalanx_squads[0], phalanx_major_squads[0], centurion_squads[0]], [])

def r3_wave2():
    seq_roar.start()
    place_group([phalanx_squads[1]])

def r3_wave2_down():
    return squads_dead([phalanx_squads[1]], [])

def r3_wave3():
    place_group([psion_major_squads[0], phalanx_major_squads[1], centurion_squads[1], centurion_major_squads[0]])

def r3_wave3_down():
    return squads_dead([psion_major_squads[0], phalanx_major_squads[1], centurion_squads[1], centurion_major_squads[0]], [])

def r3_twist_begin():
    r3_twist.wake()

def r3_twist_done():
    return r3_twist_flag

script r3_twist():
    cabal_destroy_objects_twist.begin()
    sleep_until_timeout(cabal_destroy_objects_twist.gone(), 120)  # open value: ours
    cabal_destroy_objects_twist.finish()
    r3_twist_flag = true

def r5_door():
    field_4_door_object.set_device_position(1)
    r5_door_pulse.wake()

script r5_door_pulse():  # ours: the faction door 2 s after the door step, open 23 s
    sleep(2)
    cabal_door.set_device_position(1)
    sleep(23)
    cabal_door.set_device_position(0)

def r5_round_start():
    field_4_door_object.set_device_position(1)

def r5_round_end():
    cabal_door.set_device_position(1)

def r5_airlock_close():  # ours: the 1.8 s between the two
    cabal_door.set_device_position(0)
    sleep(1.8)
    field_4_door_object.set_device_position(0)

def r5_exit():
    teleport_2.create()
    teleport_3.create()
    teleport_4.create()
    teleport_5.create()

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

def world_up():
    if not field_4_door_object.is_alive():
        field_4_door_object.create()
    if not cabal_door.is_alive():
        cabal_door.create()
    if not cabal_dome.is_alive():
        cabal_dome.create()
    if not teleport_2.is_alive():
        teleport_2.create()
    if not teleport_3.is_alive():
        teleport_3.create()
    if not teleport_4.is_alive():
        teleport_4.create()
    if not teleport_5.is_alive():
        teleport_5.create()

def dome_down():
    cabal_dome.set_device_position(0)

def dome_up():
    cabal_dome.set_device_position(1)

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
