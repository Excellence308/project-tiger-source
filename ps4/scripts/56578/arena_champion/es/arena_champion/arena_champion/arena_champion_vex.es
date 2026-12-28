# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\arena_champion\arena_champion\arena_champion_vex.es
#
# The vex encounter of Prison of Elders (level 28), in the bundle 0xfbc128cc (slice set 8; no name
# found for it): the rounds that use it are round 2 (vip twist). The squads each wave places, the
# twist and the boss are the live captures' for this level (order and row identity; the offsets
# are ours, see the phase). Each squad's wait is the shared rule of carry.mjs
# (arena_champion_squadwait.esu): a squad counts as fallen once the client reported it alive and
# its count held at 0 for 3 s; one the client never reports is carried on after 60 s, except a
# boss and the last fight of the level, which are never carried on. Not written: the hop-ons
# (ho_teleport_vex, ho_vexarea), the performances (the machine cues of the bosses), the mines, the
# field doors and blocks, the warden's gift, the AI objectives and nav points of the vip twist,
# the squad groups and the firing areas. Ours: the exit teleports (teleport_2..5) are made when a
# round is cleared, as the capture shows them touched then; the door is opened a few seconds
# before the cue.

@activity_bundle(0xfbc128cc)
bool r2_twist_flag = false
object vex_door
object field_2_door_object
object teleport_2
object teleport_3
object teleport_4
object teleport_5
object vex_dome
static_array<squad, 4> hobgoblin_sniper_squads
static_array<squad, 6> goblin_squads
static_array<squad, 4> hobgoblin_squads
static_array<squad, 6> hobgoblin_major_squads
static_array<squad, 4> harpy_squads
static_array<squad, 4> minotaur_squads
squad cloud_center_squad
sequence seq_roar
squad vip_vex_major
squad vip_vex_cloud
objective main_objective
arena_champion_vip twist_vip_vex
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

def arm_squad(sq):
    sq.set_objective(main_objective)
    main_objective.add_squad(sq)
    order_squad(sq)

# The task of a squad (ours, by its name): without one it stays in the room it is placed in.
def order_squad(sq):
    if sq == cloud_center_squad:
        return
    if sq == vip_vex_cloud:
        return
    sq.set_task("follow_player_task")

# The wait on a squad (ours, see arena_champion_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == goblin_squads[0]:
        cw_0.mark()
    if sq == goblin_squads[1]:
        cw_1.mark()
    if sq == goblin_squads[2]:
        cw_2.mark()
    if sq == goblin_squads[3]:
        cw_3.mark()
    if sq == hobgoblin_squads[0]:
        cw_4.mark()
    if sq == hobgoblin_major_squads[0]:
        cw_5.mark()
    if sq == hobgoblin_major_squads[1]:
        cw_6.mark()
    if sq == harpy_squads[0]:
        cw_7.mark()
    if sq == minotaur_squads[0]:
        cw_8.mark()
    if sq == cloud_center_squad:
        cw_9.mark()
    if sq == hobgoblin_squads[1]:
        cw_10.mark()
    if sq == minotaur_squads[1]:
        cw_11.mark()
    if sq == vip_vex_major:
        cw_12.mark()
    if sq == vip_vex_cloud:
        cw_13.mark()
    pass

def squad_gone(sq):
    if sq == goblin_squads[0]:
        return cw_0.gone(goblin_squads[0], "goblin_squads[0]", false, "")
    if sq == goblin_squads[1]:
        return cw_1.gone(goblin_squads[1], "goblin_squads[1]", false, "")
    if sq == goblin_squads[2]:
        return cw_2.gone(goblin_squads[2], "goblin_squads[2]", false, "")
    if sq == goblin_squads[3]:
        return cw_3.gone(goblin_squads[3], "goblin_squads[3]", false, "")
    if sq == hobgoblin_squads[0]:
        return cw_4.gone(hobgoblin_squads[0], "hobgoblin_squads[0]", false, "")
    if sq == hobgoblin_major_squads[0]:
        return cw_5.gone(hobgoblin_major_squads[0], "hobgoblin_major_squads[0]", false, "")
    if sq == hobgoblin_major_squads[1]:
        return cw_6.gone(hobgoblin_major_squads[1], "hobgoblin_major_squads[1]", false, "")
    if sq == harpy_squads[0]:
        return cw_7.gone(harpy_squads[0], "harpy_squads[0]", false, "")
    if sq == minotaur_squads[0]:
        return cw_8.gone(minotaur_squads[0], "minotaur_squads[0]", false, "")
    if sq == cloud_center_squad:
        return cw_9.skip("cloud_center_squad")
    if sq == hobgoblin_squads[1]:
        return cw_10.gone(hobgoblin_squads[1], "hobgoblin_squads[1]", false, "")
    if sq == minotaur_squads[1]:
        return cw_11.gone(minotaur_squads[1], "minotaur_squads[1]", false, "")
    if sq == vip_vex_major:
        return cw_12.gone(vip_vex_major, "vip_vex_major", false, "")
    if sq == vip_vex_cloud:
        return cw_13.skip("vip_vex_cloud")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(goblin_squads[0], "goblin_squads[0]", false, "") or held
        held = cw_1.observe(goblin_squads[1], "goblin_squads[1]", false, "") or held
        held = cw_2.observe(goblin_squads[2], "goblin_squads[2]", false, "") or held
        held = cw_3.observe(goblin_squads[3], "goblin_squads[3]", false, "") or held
        held = cw_4.observe(hobgoblin_squads[0], "hobgoblin_squads[0]", false, "") or held
        held = cw_5.observe(hobgoblin_major_squads[0], "hobgoblin_major_squads[0]", false, "") or held
        held = cw_6.observe(hobgoblin_major_squads[1], "hobgoblin_major_squads[1]", false, "") or held
        held = cw_7.observe(harpy_squads[0], "harpy_squads[0]", false, "") or held
        held = cw_8.observe(minotaur_squads[0], "minotaur_squads[0]", false, "") or held
        held = cw_10.observe(hobgoblin_squads[1], "hobgoblin_squads[1]", false, "") or held
        held = cw_11.observe(minotaur_squads[1], "minotaur_squads[1]", false, "") or held
        held = cw_12.observe(vip_vex_major, "vip_vex_major", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("arena_champion: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending():
            if idle_after([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], hobgoblin_major_squads[0], hobgoblin_major_squads[1], harpy_squads[0], minotaur_squads[0], hobgoblin_squads[1], minotaur_squads[1], vip_vex_major], []) > 0:
                cw_0.give_up("goblin_squads[0]", goblin_squads[0], true)
                cw_1.give_up("goblin_squads[1]", goblin_squads[1], true)
                cw_2.give_up("goblin_squads[2]", goblin_squads[2], true)
                cw_3.give_up("goblin_squads[3]", goblin_squads[3], true)
                cw_4.give_up("hobgoblin_squads[0]", hobgoblin_squads[0], true)
                cw_5.give_up("hobgoblin_major_squads[0]", hobgoblin_major_squads[0], true)
                cw_6.give_up("hobgoblin_major_squads[1]", hobgoblin_major_squads[1], true)
                cw_7.give_up("harpy_squads[0]", harpy_squads[0], true)
                cw_8.give_up("minotaur_squads[0]", minotaur_squads[0], true)
                cw_10.give_up("hobgoblin_squads[1]", hobgoblin_squads[1], true)
                cw_11.give_up("minotaur_squads[1]", minotaur_squads[1], true)
                cw_12.give_up("vip_vex_major", vip_vex_major, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == goblin_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == goblin_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == goblin_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == goblin_squads[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hobgoblin_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hobgoblin_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hobgoblin_major_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == harpy_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == minotaur_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hobgoblin_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == minotaur_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vip_vex_major:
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
    if sq == goblin_squads[0]:
        return cw_0.still_for()
    if sq == goblin_squads[1]:
        return cw_1.still_for()
    if sq == goblin_squads[2]:
        return cw_2.still_for()
    if sq == goblin_squads[3]:
        return cw_3.still_for()
    if sq == hobgoblin_squads[0]:
        return cw_4.still_for()
    if sq == hobgoblin_major_squads[0]:
        return cw_5.still_for()
    if sq == hobgoblin_major_squads[1]:
        return cw_6.still_for()
    if sq == harpy_squads[0]:
        return cw_7.still_for()
    if sq == minotaur_squads[0]:
        return cw_8.still_for()
    if sq == hobgoblin_squads[1]:
        return cw_10.still_for()
    if sq == minotaur_squads[1]:
        return cw_11.still_for()
    if sq == vip_vex_major:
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

def r2_door():
    field_2_door_object.set_device_position(1)
    r2_door_pulse.wake()

script r2_door_pulse():  # ours: the faction door 2 s after the door step, open 9 s
    sleep(2)
    vex_door.set_device_position(1)
    sleep(9)
    vex_door.set_device_position(0)

def r2_round_start():
    field_2_door_object.set_device_position(1)

def r2_round_end():
    vex_door.set_device_position(1)

def r2_airlock_close():  # ours: the 1.8 s between the two
    vex_door.set_device_position(0)
    sleep(1.8)
    field_2_door_object.set_device_position(0)

def r2_exit():
    teleport_2.create()
    teleport_3.create()
    teleport_4.create()
    teleport_5.create()

def r2_pre():
    place_group([hobgoblin_sniper_squads[2]])

def r2_wave1():
    place_group([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], hobgoblin_major_squads[0], hobgoblin_major_squads[1], harpy_squads[0], minotaur_squads[0], cloud_center_squad])

def r2_wave1_down():
    return squads_dead([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], hobgoblin_major_squads[0], hobgoblin_major_squads[1], harpy_squads[0], minotaur_squads[0], cloud_center_squad], [])

def r2_wave2():
    seq_roar.start()
    place_group([hobgoblin_squads[1]])

def r2_wave2_down():
    return squads_dead([hobgoblin_squads[1]], [])

def r2_wave3():
    place_group([minotaur_squads[1]])

def r2_wave3_down():
    return squads_dead([minotaur_squads[1]], [])

def r2_twist_begin():
    r2_twist.wake()

def r2_twist_done():
    return r2_twist_flag

script r2_twist():
    twist_vip_vex.begin()
    place_group([vip_vex_major, vip_vex_cloud])
    twist_vip_vex.run(vip_vex_major)
    sleep_until(squads_dead([vip_vex_major, vip_vex_cloud], []))
    twist_vip_vex.finish()
    r2_twist_flag = true

def world_up():
    if not field_2_door_object.is_alive():
        field_2_door_object.create()
    if not vex_door.is_alive():
        vex_door.create()
    if not vex_dome.is_alive():
        vex_dome.create()
    if not teleport_2.is_alive():
        teleport_2.create()
    if not teleport_3.is_alive():
        teleport_3.create()
    if not teleport_4.is_alive():
        teleport_4.create()
    if not teleport_5.is_alive():
        teleport_5.create()

def dome_down():
    vex_dome.set_device_position(0)

def dome_up():
    vex_dome.set_device_position(1)
