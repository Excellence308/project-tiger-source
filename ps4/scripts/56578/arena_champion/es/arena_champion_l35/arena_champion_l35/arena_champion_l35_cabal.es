# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\arena_champion_l35\arena_champion_l35\arena_champion_l35_cabal.es
#
# The cabal encounter of Skolas's Revenge (level 35), in the bundle 0xf937d0ec (slice set 8; no
# name found for it): the rounds that use it are round 3 (defend twist). The squads each wave
# places, the twist and the boss are the live captures' for this level (order and row identity;
# the offsets are ours, see the phase). Each squad's wait is the shared rule of carry.mjs
# (arena_champion_l35_squadwait.esu): a squad counts as fallen once the client reported it alive
# and its count held at 0 for 3 s; one the client never reports is carried on after 60 s, except a
# boss and the last fight of the level, which are never carried on. Not written: the hop-ons
# (ho_teleport_cabal, ho_cabalarea), the performances (the machine cues of the bosses), the mines,
# the field doors and blocks, the warden's gift, the AI objectives and nav points of the vip
# twist, the squad groups and the firing areas. Ours: the exit teleports (teleport_2..5) are made
# when a round is cleared, as the capture shows them touched then; the door is opened a few
# seconds before the cue.

@activity_bundle(0xf937d0ec)
bool r3_twist_flag = false
object cabal_door
object teleport_2
object teleport_3
object teleport_4
object teleport_5
static_array<squad, 1> centurion_sniper_squads
static_array<squad, 4> legionary_squads
static_array<squad, 6> psion_squads
static_array<squad, 2> phalanx_squads
static_array<squad, 2> phalanx_major_squads
static_array<squad, 3> centurion_squads
static_array<squad, 3> centurion_major_squads
sequence seq_roar
static_array<squad, 1> psion_major_squads
objective main_objective
arena_champion_l35_defend twist_disarm_cabal
arena_champion_l35_squadwait cw_0
arena_champion_l35_squadwait cw_1
arena_champion_l35_squadwait cw_2
arena_champion_l35_squadwait cw_3
arena_champion_l35_squadwait cw_4
arena_champion_l35_squadwait cw_5
arena_champion_l35_squadwait cw_6
arena_champion_l35_squadwait cw_7
arena_champion_l35_squadwait cw_8
arena_champion_l35_squadwait cw_9
arena_champion_l35_squadwait cw_10
arena_champion_l35_squadwait cw_11

def arm_squad(sq):
    sq.set_objective(main_objective)
    order_squad(sq)

# The task of a squad (ours, by its name): without one it stays in the room it is placed in.
def order_squad(sq):
    if sq == centurion_sniper_squads[0]:
        sq.set_task("snipers")
        return
    sq.set_task("follow_player_task")

# The wait on a squad (ours, see arena_champion_l35_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == legionary_squads[0]:
        cw_0.mark()
    if sq == legionary_squads[1]:
        cw_1.mark()
    if sq == legionary_squads[2]:
        cw_2.mark()
    if sq == psion_squads[0]:
        cw_3.mark()
    if sq == psion_squads[1]:
        cw_4.mark()
    if sq == phalanx_squads[0]:
        cw_5.mark()
    if sq == phalanx_major_squads[0]:
        cw_6.mark()
    if sq == centurion_squads[0]:
        cw_7.mark()
    if sq == centurion_major_squads[0]:
        cw_8.mark()
    if sq == psion_major_squads[0]:
        cw_9.mark()
    if sq == centurion_squads[1]:
        cw_10.mark()
    if sq == phalanx_major_squads[1]:
        cw_11.mark()
    pass

def squad_gone(sq):
    if sq == legionary_squads[0]:
        return cw_0.gone(legionary_squads[0], "legionary_squads[0]", false, "")
    if sq == legionary_squads[1]:
        return cw_1.gone(legionary_squads[1], "legionary_squads[1]", false, "")
    if sq == legionary_squads[2]:
        return cw_2.gone(legionary_squads[2], "legionary_squads[2]", false, "")
    if sq == psion_squads[0]:
        return cw_3.gone(psion_squads[0], "psion_squads[0]", false, "")
    if sq == psion_squads[1]:
        return cw_4.gone(psion_squads[1], "psion_squads[1]", false, "")
    if sq == phalanx_squads[0]:
        return cw_5.gone(phalanx_squads[0], "phalanx_squads[0]", false, "")
    if sq == phalanx_major_squads[0]:
        return cw_6.gone(phalanx_major_squads[0], "phalanx_major_squads[0]", false, "")
    if sq == centurion_squads[0]:
        return cw_7.gone(centurion_squads[0], "centurion_squads[0]", false, "")
    if sq == centurion_major_squads[0]:
        return cw_8.gone(centurion_major_squads[0], "centurion_major_squads[0]", false, "")
    if sq == psion_major_squads[0]:
        return cw_9.gone(psion_major_squads[0], "psion_major_squads[0]", false, "")
    if sq == centurion_squads[1]:
        return cw_10.gone(centurion_squads[1], "centurion_squads[1]", false, "")
    if sq == phalanx_major_squads[1]:
        return cw_11.gone(phalanx_major_squads[1], "phalanx_major_squads[1]", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(legionary_squads[0], "legionary_squads[0]", false, "") or held
        held = cw_1.observe(legionary_squads[1], "legionary_squads[1]", false, "") or held
        held = cw_2.observe(legionary_squads[2], "legionary_squads[2]", false, "") or held
        held = cw_3.observe(psion_squads[0], "psion_squads[0]", false, "") or held
        held = cw_4.observe(psion_squads[1], "psion_squads[1]", false, "") or held
        held = cw_5.observe(phalanx_squads[0], "phalanx_squads[0]", false, "") or held
        held = cw_6.observe(phalanx_major_squads[0], "phalanx_major_squads[0]", false, "") or held
        held = cw_7.observe(centurion_squads[0], "centurion_squads[0]", false, "") or held
        held = cw_8.observe(centurion_major_squads[0], "centurion_major_squads[0]", false, "") or held
        held = cw_9.observe(psion_major_squads[0], "psion_major_squads[0]", false, "") or held
        held = cw_10.observe(centurion_squads[1], "centurion_squads[1]", false, "") or held
        held = cw_11.observe(phalanx_major_squads[1], "phalanx_major_squads[1]", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("arena_champion_l35: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending():
            if idle_after([legionary_squads[0], legionary_squads[1], legionary_squads[2], psion_squads[0], psion_squads[1], phalanx_squads[0], phalanx_major_squads[0], centurion_squads[0], centurion_major_squads[0], psion_major_squads[0], centurion_squads[1], phalanx_major_squads[1]], []) > 0:
                cw_0.give_up("legionary_squads[0]", legionary_squads[0], true)
                cw_1.give_up("legionary_squads[1]", legionary_squads[1], true)
                cw_2.give_up("legionary_squads[2]", legionary_squads[2], true)
                cw_3.give_up("psion_squads[0]", psion_squads[0], true)
                cw_4.give_up("psion_squads[1]", psion_squads[1], true)
                cw_5.give_up("phalanx_squads[0]", phalanx_squads[0], true)
                cw_6.give_up("phalanx_major_squads[0]", phalanx_major_squads[0], true)
                cw_7.give_up("centurion_squads[0]", centurion_squads[0], true)
                cw_8.give_up("centurion_major_squads[0]", centurion_major_squads[0], true)
                cw_9.give_up("psion_major_squads[0]", psion_major_squads[0], true)
                cw_10.give_up("centurion_squads[1]", centurion_squads[1], true)
                cw_11.give_up("phalanx_major_squads[1]", phalanx_major_squads[1], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == legionary_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == legionary_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == legionary_squads[2]:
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
    if sq == centurion_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == psion_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == centurion_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == phalanx_major_squads[1]:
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
    if sq == psion_squads[0]:
        return cw_3.still_for()
    if sq == psion_squads[1]:
        return cw_4.still_for()
    if sq == phalanx_squads[0]:
        return cw_5.still_for()
    if sq == phalanx_major_squads[0]:
        return cw_6.still_for()
    if sq == centurion_squads[0]:
        return cw_7.still_for()
    if sq == centurion_major_squads[0]:
        return cw_8.still_for()
    if sq == psion_major_squads[0]:
        return cw_9.still_for()
    if sq == centurion_squads[1]:
        return cw_10.still_for()
    if sq == phalanx_major_squads[1]:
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

def shut_doors():
    cabal_door.create()

def r3_door():
    cabal_door.set_device_position(1)

def r3_exit():
    teleport_2.create()
    teleport_3.create()
    teleport_4.create()
    teleport_5.create()

def r3_pre():
    place_group([centurion_sniper_squads[0]])

def r3_wave1():
    place_group([legionary_squads[0], legionary_squads[1], legionary_squads[2], psion_squads[0], psion_squads[1], phalanx_squads[0], phalanx_major_squads[0], centurion_squads[0], centurion_major_squads[0]])

def r3_wave1_down():
    return squads_dead([legionary_squads[0], legionary_squads[1], legionary_squads[2], psion_squads[0], psion_squads[1], phalanx_squads[0], phalanx_major_squads[0], centurion_squads[0], centurion_major_squads[0]], [])

def r3_wave2():
    seq_roar.start()
    place_group([psion_major_squads[0], centurion_squads[1]])

def r3_wave2_down():
    return squads_dead([psion_major_squads[0], centurion_squads[1]], [])

def r3_wave3():
    place_group([phalanx_major_squads[1]])

def r3_wave3_down():
    return squads_dead([phalanx_major_squads[1]], [])

def r3_twist_begin():
    r3_twist.wake()

def r3_twist_done():
    return r3_twist_flag

script r3_twist():
    twist_disarm_cabal.begin()
    twist_disarm_cabal.finish()
    r3_twist_flag = true
