# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\arena_champion_l35\arena_champion_l35\arena_champion_l35_vex.es
#
# The vex encounter of Skolas's Revenge (level 35), in the bundle 0xfbc128cc (slice set 8; no name
# found for it): the rounds that use it are round 2 (destroy twist). The squads each wave places,
# the twist and the boss are the live captures' for this level (order and row identity; the
# offsets are ours, see the phase). Each squad's wait is the shared rule of carry.mjs
# (arena_champion_l35_squadwait.esu): a squad counts as fallen once the client reported it alive
# and its count held at 0 for 3 s; one the client never reports is carried on after 60 s, except a
# boss and the last fight of the level, which are never carried on. Not written: the hop-ons
# (ho_teleport_vex, ho_vexarea), the performances (the machine cues of the bosses), the mines, the
# field doors and blocks, the warden's gift, the AI objectives and nav points of the vip twist,
# the squad groups and the firing areas. Ours: the exit teleports (teleport_2..5) are made when a
# round is cleared, as the capture shows them touched then; the door is opened a few seconds
# before the cue.

@activity_bundle(0xfbc128cc)
bool r2_twist_flag = false
object vex_door
object teleport_2
object teleport_3
object teleport_4
object teleport_5
static_array<squad, 4> hobgoblin_sniper_squads
static_array<squad, 6> goblin_squads
static_array<squad, 4> hobgoblin_squads
static_array<squad, 6> hobgoblin_major_squads
static_array<squad, 4> harpy_squads
static_array<squad, 4> minotaur_squads
squad cloud_center_squad
sequence seq_roar
objective main_objective
arena_champion_l35_destroy vex_destroy_objects_twist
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
    if sq == cloud_center_squad:
        return
    sq.set_task("follow_player_task")

# The wait on a squad (ours, see arena_champion_l35_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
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
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("arena_champion_l35: no squad report from the game yet in this world: waits hold")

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
    vex_door.create()
    vex_door.set_device_position(1)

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
    vex_destroy_objects_twist.begin()
    sleep_until_timeout(vex_destroy_objects_twist.gone(), 120)  # open value: ours
    vex_destroy_objects_twist.finish()
    r2_twist_flag = true
