# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\arena_champion_l32\arena_champion_l32\arena_champion_l32_fallen.es
#
# The fallen encounter of The Forever Eater (level 32), in the bundle 0x983f4ca1 (slice set 8; no
# name found for it): the rounds that use it are round 3 (boss). The squads each wave places, the
# twist and the boss are the live captures' for this level (order and row identity; the offsets
# are ours, see the phase). Each squad's wait is the shared rule of carry.mjs
# (arena_champion_l32_squadwait.esu): a squad counts as fallen once the client reported it alive
# and its count held at 0 for 3 s; one the client never reports is carried on after 60 s, except a
# boss and the last fight of the level, which are never carried on. Not written: the hop-ons
# (ho_teleport_fallen, ho_fallenarea), the performances (the machine cues of the bosses), the
# mines, the field doors and blocks, the warden's gift, the AI objectives and nav points of the
# vip twist, the squad groups and the firing areas. Ours: the exit teleports (teleport_2..5) are
# made when a round is cleared, as the capture shows them touched then; the door is opened a few
# seconds before the cue.

@activity_bundle(0x983f4ca1)
bool r3_adds_due = false
object fallen_door
object teleport_2
object teleport_3
object teleport_4
object teleport_5
squad sq_boss
sequence seq_fade_in
static_array<squad, 4> dreg_squads
static_array<squad, 2> shank_squads
static_array<squad, 3> vandal_squads
static_array<squad, 3> servitor_major_squads
static_array<squad, 3> captain_squads
static_array<squad, 2> captain_blade_squads
objective main_objective
arena_champion_l32_cutscene fallen_intro
arena_champion_l32_squadwait cw_0
arena_champion_l32_squadwait cw_1
arena_champion_l32_squadwait cw_2
arena_champion_l32_squadwait cw_3
arena_champion_l32_squadwait cw_4
arena_champion_l32_squadwait cw_5
arena_champion_l32_squadwait cw_6
arena_champion_l32_squadwait cw_7
arena_champion_l32_squadwait cw_8
arena_champion_l32_squadwait cw_9
arena_champion_l32_squadwait cw_10
arena_champion_l32_squadwait cw_11
arena_champion_l32_squadwait cw_12

def arm_squad(sq):
    sq.set_objective(main_objective)
    order_squad(sq)

# The task of a squad (ours, by its name): without one it stays in the room it is placed in.
def order_squad(sq):
    if sq == sq_boss:
        sq.set_task("boss_task")
        return
    sq.set_task("follow_player_task")

# The wait on a squad (ours, see arena_champion_l32_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_boss:
        cw_0.mark()
    if sq == dreg_squads[0]:
        cw_1.mark()
    if sq == dreg_squads[1]:
        cw_2.mark()
    if sq == shank_squads[0]:
        cw_3.mark()
    if sq == vandal_squads[0]:
        cw_4.mark()
    if sq == vandal_squads[1]:
        cw_5.mark()
    if sq == servitor_major_squads[0]:
        cw_6.mark()
    if sq == servitor_major_squads[1]:
        cw_7.mark()
    if sq == servitor_major_squads[2]:
        cw_8.mark()
    if sq == captain_squads[0]:
        cw_9.mark()
    if sq == captain_squads[1]:
        cw_10.mark()
    if sq == captain_blade_squads[0]:
        cw_11.mark()
    if sq == captain_blade_squads[1]:
        cw_12.mark()
    pass

def squad_gone(sq):
    if sq == sq_boss:
        return cw_0.gone(sq_boss, "sq_boss", true, "a boss")
    if sq == dreg_squads[0]:
        return cw_1.gone(dreg_squads[0], "dreg_squads[0]", false, "")
    if sq == dreg_squads[1]:
        return cw_2.gone(dreg_squads[1], "dreg_squads[1]", false, "")
    if sq == shank_squads[0]:
        return cw_3.gone(shank_squads[0], "shank_squads[0]", false, "")
    if sq == vandal_squads[0]:
        return cw_4.gone(vandal_squads[0], "vandal_squads[0]", false, "")
    if sq == vandal_squads[1]:
        return cw_5.gone(vandal_squads[1], "vandal_squads[1]", false, "")
    if sq == servitor_major_squads[0]:
        return cw_6.gone(servitor_major_squads[0], "servitor_major_squads[0]", false, "")
    if sq == servitor_major_squads[1]:
        return cw_7.gone(servitor_major_squads[1], "servitor_major_squads[1]", false, "")
    if sq == servitor_major_squads[2]:
        return cw_8.gone(servitor_major_squads[2], "servitor_major_squads[2]", false, "")
    if sq == captain_squads[0]:
        return cw_9.gone(captain_squads[0], "captain_squads[0]", false, "")
    if sq == captain_squads[1]:
        return cw_10.gone(captain_squads[1], "captain_squads[1]", false, "")
    if sq == captain_blade_squads[0]:
        return cw_11.gone(captain_blade_squads[0], "captain_blade_squads[0]", false, "")
    if sq == captain_blade_squads[1]:
        return cw_12.gone(captain_blade_squads[1], "captain_blade_squads[1]", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_boss, "sq_boss", true, "a boss") or held
        held = cw_1.observe(dreg_squads[0], "dreg_squads[0]", false, "") or held
        held = cw_2.observe(dreg_squads[1], "dreg_squads[1]", false, "") or held
        held = cw_3.observe(shank_squads[0], "shank_squads[0]", false, "") or held
        held = cw_4.observe(vandal_squads[0], "vandal_squads[0]", false, "") or held
        held = cw_5.observe(vandal_squads[1], "vandal_squads[1]", false, "") or held
        held = cw_6.observe(servitor_major_squads[0], "servitor_major_squads[0]", false, "") or held
        held = cw_7.observe(servitor_major_squads[1], "servitor_major_squads[1]", false, "") or held
        held = cw_8.observe(servitor_major_squads[2], "servitor_major_squads[2]", false, "") or held
        held = cw_9.observe(captain_squads[0], "captain_squads[0]", false, "") or held
        held = cw_10.observe(captain_squads[1], "captain_squads[1]", false, "") or held
        held = cw_11.observe(captain_blade_squads[0], "captain_blade_squads[0]", false, "") or held
        held = cw_12.observe(captain_blade_squads[1], "captain_blade_squads[1]", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("arena_champion_l32: no squad report from the game yet in this world: waits hold")
        if cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending():
            if idle_after([sq_boss, dreg_squads[0], dreg_squads[1], shank_squads[0], vandal_squads[0], vandal_squads[1], servitor_major_squads[0], servitor_major_squads[1], servitor_major_squads[2], captain_squads[0], captain_squads[1], captain_blade_squads[0], captain_blade_squads[1]], []) > 0:
                cw_1.give_up("dreg_squads[0]", dreg_squads[0], true)
                cw_2.give_up("dreg_squads[1]", dreg_squads[1], true)
                cw_3.give_up("shank_squads[0]", shank_squads[0], true)
                cw_4.give_up("vandal_squads[0]", vandal_squads[0], true)
                cw_5.give_up("vandal_squads[1]", vandal_squads[1], true)
                cw_6.give_up("servitor_major_squads[0]", servitor_major_squads[0], true)
                cw_7.give_up("servitor_major_squads[1]", servitor_major_squads[1], true)
                cw_8.give_up("servitor_major_squads[2]", servitor_major_squads[2], true)
                cw_9.give_up("captain_squads[0]", captain_squads[0], true)
                cw_10.give_up("captain_squads[1]", captain_squads[1], true)
                cw_11.give_up("captain_blade_squads[0]", captain_blade_squads[0], true)
                cw_12.give_up("captain_blade_squads[1]", captain_blade_squads[1], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_boss:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == dreg_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == dreg_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == shank_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vandal_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vandal_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == servitor_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == servitor_major_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == servitor_major_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == captain_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == captain_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == captain_blade_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == captain_blade_squads[1]:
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
    if sq == sq_boss:
        return cw_0.still_for()
    if sq == dreg_squads[0]:
        return cw_1.still_for()
    if sq == dreg_squads[1]:
        return cw_2.still_for()
    if sq == shank_squads[0]:
        return cw_3.still_for()
    if sq == vandal_squads[0]:
        return cw_4.still_for()
    if sq == vandal_squads[1]:
        return cw_5.still_for()
    if sq == servitor_major_squads[0]:
        return cw_6.still_for()
    if sq == servitor_major_squads[1]:
        return cw_7.still_for()
    if sq == servitor_major_squads[2]:
        return cw_8.still_for()
    if sq == captain_squads[0]:
        return cw_9.still_for()
    if sq == captain_squads[1]:
        return cw_10.still_for()
    if sq == captain_blade_squads[0]:
        return cw_11.still_for()
    if sq == captain_blade_squads[1]:
        return cw_12.still_for()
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
    fallen_door.create()

def r3_door():
    fallen_door.set_device_position(1)

def r3_exit():
    teleport_2.create()
    teleport_3.create()
    teleport_4.create()
    teleport_5.create()

def r3_cinematic():
    r3_adds_due = false
    fallen_intro.play()
    r3_adds_timer.restart()

script r3_adds_timer():
    sleep(11)
    r3_adds_due = true

def r3_film_over():
    return fallen_intro.done()

def r3_adds_time():
    return r3_adds_due

def r3_boss():
    place_group([sq_boss])

def r3_boss_freeze():
    sq_boss.activate_temperament("temper_freeze")

def r3_boss_free():
    sq_boss.deactivate_temperament("temper_freeze")
    sq_boss.activate_temperament("0x9d133494")

def r3_boss_down():
    return squads_dead([sq_boss], [])

def r3_fade():
    seq_fade_in.start()

def r3_adds():
    place_group([dreg_squads[0], dreg_squads[1], shank_squads[0], vandal_squads[0], vandal_squads[1], servitor_major_squads[0], servitor_major_squads[1], servitor_major_squads[2], captain_squads[0], captain_squads[1], captain_blade_squads[0], captain_blade_squads[1]])

def r3_adds_down():
    return squads_dead([dreg_squads[0], dreg_squads[1], shank_squads[0], vandal_squads[0], vandal_squads[1], servitor_major_squads[0], servitor_major_squads[1], servitor_major_squads[2], captain_squads[0], captain_squads[1], captain_blade_squads[0], captain_blade_squads[1]], [])
