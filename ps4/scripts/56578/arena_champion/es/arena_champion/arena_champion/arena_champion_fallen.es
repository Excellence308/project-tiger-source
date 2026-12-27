# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\arena_champion\arena_champion\arena_champion_fallen.es
#
# The fallen encounter of Prison of Elders (level 28), in the bundle 0x983f4ca1 (slice set 8; no
# name found for it): the rounds that use it are round 4 (defend twist). The squads each wave
# places, the twist and the boss are the live captures' for this level (order and row identity;
# the offsets are ours, see the phase). Each squad's wait is the shared rule of carry.mjs
# (arena_champion_squadwait.esu): a squad counts as fallen once the client reported it alive and
# its count held at 0 for 3 s; one the client never reports is carried on after 60 s, except a
# boss and the last fight of the level, which are never carried on. Not written: the hop-ons
# (ho_teleport_fallen, ho_fallenarea), the performances (the machine cues of the bosses), the
# mines, the field doors and blocks, the warden's gift, the AI objectives and nav points of the
# vip twist, the squad groups and the firing areas. Ours: the exit teleports (teleport_2..5) are
# made when a round is cleared, as the capture shows them touched then; the door is opened a few
# seconds before the cue.

@activity_bundle(0x983f4ca1)
bool r4_twist_flag = false
object fallen_door
object field_1_door_object
object teleport_2
object teleport_3
object teleport_4
object teleport_5
object fallen_dome
static_array<squad, 4> dreg_squads
static_array<squad, 3> vandal_squads
static_array<squad, 2> vandal_blade_squads
static_array<squad, 3> servitor_squads
static_array<squad, 3> servitor_major_squads
static_array<squad, 3> captain_major_squads
sequence seq_roar
static_array<squad, 2> vandal_major_squads
objective main_objective
arena_champion_defend twist_disarm_fallen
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

def arm_squad(sq):
    sq.set_objective(main_objective)
    main_objective.add_squad(sq)
    order_squad(sq)

# The task of a squad (ours, by its name): without one it stays in the room it is placed in.
def order_squad(sq):
    sq.set_task("follow_player_task")

# The wait on a squad (ours, see arena_champion_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == dreg_squads[0]:
        cw_0.mark()
    if sq == dreg_squads[1]:
        cw_1.mark()
    if sq == dreg_squads[2]:
        cw_2.mark()
    if sq == vandal_squads[0]:
        cw_3.mark()
    if sq == vandal_squads[1]:
        cw_4.mark()
    if sq == vandal_blade_squads[0]:
        cw_5.mark()
    if sq == servitor_squads[0]:
        cw_6.mark()
    if sq == servitor_squads[1]:
        cw_7.mark()
    if sq == servitor_major_squads[0]:
        cw_8.mark()
    if sq == captain_major_squads[0]:
        cw_9.mark()
    if sq == vandal_blade_squads[1]:
        cw_10.mark()
    if sq == vandal_major_squads[0]:
        cw_11.mark()
    if sq == captain_major_squads[1]:
        cw_12.mark()
    if sq == servitor_major_squads[1]:
        cw_13.mark()
    if sq == captain_major_squads[2]:
        cw_14.mark()
    pass

def squad_gone(sq):
    if sq == dreg_squads[0]:
        return cw_0.gone(dreg_squads[0], "dreg_squads[0]", false, "")
    if sq == dreg_squads[1]:
        return cw_1.gone(dreg_squads[1], "dreg_squads[1]", false, "")
    if sq == dreg_squads[2]:
        return cw_2.gone(dreg_squads[2], "dreg_squads[2]", false, "")
    if sq == vandal_squads[0]:
        return cw_3.gone(vandal_squads[0], "vandal_squads[0]", false, "")
    if sq == vandal_squads[1]:
        return cw_4.gone(vandal_squads[1], "vandal_squads[1]", false, "")
    if sq == vandal_blade_squads[0]:
        return cw_5.gone(vandal_blade_squads[0], "vandal_blade_squads[0]", false, "")
    if sq == servitor_squads[0]:
        return cw_6.gone(servitor_squads[0], "servitor_squads[0]", false, "")
    if sq == servitor_squads[1]:
        return cw_7.gone(servitor_squads[1], "servitor_squads[1]", false, "")
    if sq == servitor_major_squads[0]:
        return cw_8.gone(servitor_major_squads[0], "servitor_major_squads[0]", false, "")
    if sq == captain_major_squads[0]:
        return cw_9.gone(captain_major_squads[0], "captain_major_squads[0]", false, "")
    if sq == vandal_blade_squads[1]:
        return cw_10.gone(vandal_blade_squads[1], "vandal_blade_squads[1]", false, "")
    if sq == vandal_major_squads[0]:
        return cw_11.gone(vandal_major_squads[0], "vandal_major_squads[0]", false, "")
    if sq == captain_major_squads[1]:
        return cw_12.gone(captain_major_squads[1], "captain_major_squads[1]", false, "")
    if sq == servitor_major_squads[1]:
        return cw_13.gone(servitor_major_squads[1], "servitor_major_squads[1]", false, "")
    if sq == captain_major_squads[2]:
        return cw_14.gone(captain_major_squads[2], "captain_major_squads[2]", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(dreg_squads[0], "dreg_squads[0]", false, "") or held
        held = cw_1.observe(dreg_squads[1], "dreg_squads[1]", false, "") or held
        held = cw_2.observe(dreg_squads[2], "dreg_squads[2]", false, "") or held
        held = cw_3.observe(vandal_squads[0], "vandal_squads[0]", false, "") or held
        held = cw_4.observe(vandal_squads[1], "vandal_squads[1]", false, "") or held
        held = cw_5.observe(vandal_blade_squads[0], "vandal_blade_squads[0]", false, "") or held
        held = cw_6.observe(servitor_squads[0], "servitor_squads[0]", false, "") or held
        held = cw_7.observe(servitor_squads[1], "servitor_squads[1]", false, "") or held
        held = cw_8.observe(servitor_major_squads[0], "servitor_major_squads[0]", false, "") or held
        held = cw_9.observe(captain_major_squads[0], "captain_major_squads[0]", false, "") or held
        held = cw_10.observe(vandal_blade_squads[1], "vandal_blade_squads[1]", false, "") or held
        held = cw_11.observe(vandal_major_squads[0], "vandal_major_squads[0]", false, "") or held
        held = cw_12.observe(captain_major_squads[1], "captain_major_squads[1]", false, "") or held
        held = cw_13.observe(servitor_major_squads[1], "servitor_major_squads[1]", false, "") or held
        held = cw_14.observe(captain_major_squads[2], "captain_major_squads[2]", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("arena_champion: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending():
            if idle_after([dreg_squads[0], dreg_squads[1], dreg_squads[2], vandal_squads[0], vandal_squads[1], vandal_blade_squads[0], servitor_squads[0], servitor_squads[1], servitor_major_squads[0], captain_major_squads[0], vandal_blade_squads[1], vandal_major_squads[0], captain_major_squads[1], servitor_major_squads[1], captain_major_squads[2]], []) > 0:
                cw_0.give_up("dreg_squads[0]", dreg_squads[0], true)
                cw_1.give_up("dreg_squads[1]", dreg_squads[1], true)
                cw_2.give_up("dreg_squads[2]", dreg_squads[2], true)
                cw_3.give_up("vandal_squads[0]", vandal_squads[0], true)
                cw_4.give_up("vandal_squads[1]", vandal_squads[1], true)
                cw_5.give_up("vandal_blade_squads[0]", vandal_blade_squads[0], true)
                cw_6.give_up("servitor_squads[0]", servitor_squads[0], true)
                cw_7.give_up("servitor_squads[1]", servitor_squads[1], true)
                cw_8.give_up("servitor_major_squads[0]", servitor_major_squads[0], true)
                cw_9.give_up("captain_major_squads[0]", captain_major_squads[0], true)
                cw_10.give_up("vandal_blade_squads[1]", vandal_blade_squads[1], true)
                cw_11.give_up("vandal_major_squads[0]", vandal_major_squads[0], true)
                cw_12.give_up("captain_major_squads[1]", captain_major_squads[1], true)
                cw_13.give_up("servitor_major_squads[1]", servitor_major_squads[1], true)
                cw_14.give_up("captain_major_squads[2]", captain_major_squads[2], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == dreg_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == dreg_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == dreg_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vandal_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vandal_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vandal_blade_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == servitor_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == servitor_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == servitor_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == captain_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vandal_blade_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vandal_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == captain_major_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == servitor_major_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == captain_major_squads[2]:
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
    if sq == dreg_squads[0]:
        return cw_0.still_for()
    if sq == dreg_squads[1]:
        return cw_1.still_for()
    if sq == dreg_squads[2]:
        return cw_2.still_for()
    if sq == vandal_squads[0]:
        return cw_3.still_for()
    if sq == vandal_squads[1]:
        return cw_4.still_for()
    if sq == vandal_blade_squads[0]:
        return cw_5.still_for()
    if sq == servitor_squads[0]:
        return cw_6.still_for()
    if sq == servitor_squads[1]:
        return cw_7.still_for()
    if sq == servitor_major_squads[0]:
        return cw_8.still_for()
    if sq == captain_major_squads[0]:
        return cw_9.still_for()
    if sq == vandal_blade_squads[1]:
        return cw_10.still_for()
    if sq == vandal_major_squads[0]:
        return cw_11.still_for()
    if sq == captain_major_squads[1]:
        return cw_12.still_for()
    if sq == servitor_major_squads[1]:
        return cw_13.still_for()
    if sq == captain_major_squads[2]:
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

def r4_door():
    field_1_door_object.set_device_position(1)
    r4_door_pulse.wake()

script r4_door_pulse():  # ours: the faction door 2 s after the door step, open 9 s
    sleep(2)
    fallen_door.set_device_position(1)
    sleep(9)
    fallen_door.set_device_position(0)

def r4_round_start():
    field_1_door_object.set_device_position(1)

def r4_round_end():
    fallen_door.set_device_position(1)

def r4_airlock_close():  # ours: the 1.8 s between the two
    fallen_door.set_device_position(0)
    sleep(1.8)
    field_1_door_object.set_device_position(0)

def r4_exit():
    teleport_2.create()
    teleport_3.create()
    teleport_4.create()
    teleport_5.create()

def r4_wave1():
    place_group([dreg_squads[0], dreg_squads[1], dreg_squads[2], vandal_squads[0], vandal_squads[1], vandal_blade_squads[0], servitor_squads[0], servitor_squads[1], servitor_major_squads[0], captain_major_squads[0]])

def r4_wave1_down():
    return squads_dead([dreg_squads[0], dreg_squads[1], dreg_squads[2], vandal_squads[0], vandal_squads[1], vandal_blade_squads[0], servitor_squads[0], servitor_squads[1], servitor_major_squads[0], captain_major_squads[0]], [])

def r4_wave2():
    seq_roar.start()
    place_group([vandal_blade_squads[1], vandal_major_squads[0], captain_major_squads[1]])

def r4_wave2_down():
    return squads_dead([vandal_blade_squads[1], vandal_major_squads[0], captain_major_squads[1]], [])

def r4_wave3():
    place_group([servitor_major_squads[1], captain_major_squads[2]])

def r4_wave3_down():
    return squads_dead([servitor_major_squads[1], captain_major_squads[2]], [])

def r4_twist_begin():
    r4_twist.wake()

def r4_twist_done():
    return r4_twist_flag

script r4_twist():
    twist_disarm_fallen.begin()
    twist_disarm_fallen.finish()
    r4_twist_flag = true

def world_up():
    if not field_1_door_object.is_alive():
        field_1_door_object.create()
    if not fallen_door.is_alive():
        fallen_door.create()
    if not fallen_dome.is_alive():
        fallen_dome.create()
    if not teleport_2.is_alive():
        teleport_2.create()
    if not teleport_3.is_alive():
        teleport_3.create()
    if not teleport_4.is_alive():
        teleport_4.create()
    if not teleport_5.is_alive():
        teleport_5.create()

def dome_down():
    fallen_dome.set_device_position(0)

def dome_up():
    fallen_dome.set_device_position(1)
