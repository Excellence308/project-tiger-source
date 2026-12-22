# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\arena_champion_l35\arena_champion_l35\arena_champion_l35_hive.es
#
# The hive encounter of Skolas's Revenge (level 35), in the bundle 0x328b8131 (slice set 8; no
# name found for it): the rounds that use it are round 1 (no twist). The squads each wave places,
# the twist and the boss are the live captures' for this level (order and row identity; the
# offsets are ours, see the phase). Each squad's wait is the shared rule of carry.mjs
# (arena_champion_l35_squadwait.esu): a squad counts as fallen once the client reported it alive
# and its count held at 0 for 3 s; one the client never reports is carried on after 60 s, except a
# boss and the last fight of the level, which are never carried on. Not written: the hop-ons
# (ho_teleport_hive, ho_hivearea), the performances (the machine cues of the bosses), the mines,
# the field doors and blocks, the warden's gift, the AI objectives and nav points of the vip
# twist, the squad groups and the firing areas. Ours: the exit teleports (teleport_2..5) are made
# when a round is cleared, as the capture shows them touched then; the door is opened a few
# seconds before the cue.

@activity_bundle(0x328b8131)
object hive_door
object teleport_2
object teleport_3
object teleport_4
object teleport_5
static_array<squad, 5> thrall_squads
static_array<squad, 5> acolyte_squads
squad ogre_squad_c
squad ogre_squad_d
sequence seq_roar
static_array<squad, 3> wizard_squads
static_array<squad, 3> knight_squads
static_array<squad, 2> wizard_major_squads
objective main_objective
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
    sq.set_task("follow_player_task")

# The wait on a squad (ours, see arena_champion_l35_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == thrall_squads[0]:
        cw_0.mark()
    if sq == thrall_squads[1]:
        cw_1.mark()
    if sq == thrall_squads[2]:
        cw_2.mark()
    if sq == acolyte_squads[0]:
        cw_3.mark()
    if sq == acolyte_squads[1]:
        cw_4.mark()
    if sq == acolyte_squads[2]:
        cw_5.mark()
    if sq == ogre_squad_c:
        cw_6.mark()
    if sq == ogre_squad_d:
        cw_7.mark()
    if sq == wizard_squads[0]:
        cw_8.mark()
    if sq == knight_squads[0]:
        cw_9.mark()
    if sq == wizard_major_squads[0]:
        cw_10.mark()
    if sq == knight_squads[1]:
        cw_11.mark()
    pass

def squad_gone(sq):
    if sq == thrall_squads[0]:
        return cw_0.gone(thrall_squads[0], "thrall_squads[0]", false, "")
    if sq == thrall_squads[1]:
        return cw_1.gone(thrall_squads[1], "thrall_squads[1]", false, "")
    if sq == thrall_squads[2]:
        return cw_2.gone(thrall_squads[2], "thrall_squads[2]", false, "")
    if sq == acolyte_squads[0]:
        return cw_3.gone(acolyte_squads[0], "acolyte_squads[0]", false, "")
    if sq == acolyte_squads[1]:
        return cw_4.gone(acolyte_squads[1], "acolyte_squads[1]", false, "")
    if sq == acolyte_squads[2]:
        return cw_5.gone(acolyte_squads[2], "acolyte_squads[2]", false, "")
    if sq == ogre_squad_c:
        return cw_6.gone(ogre_squad_c, "ogre_squad_c", false, "")
    if sq == ogre_squad_d:
        return cw_7.gone(ogre_squad_d, "ogre_squad_d", false, "")
    if sq == wizard_squads[0]:
        return cw_8.gone(wizard_squads[0], "wizard_squads[0]", false, "")
    if sq == knight_squads[0]:
        return cw_9.gone(knight_squads[0], "knight_squads[0]", false, "")
    if sq == wizard_major_squads[0]:
        return cw_10.gone(wizard_major_squads[0], "wizard_major_squads[0]", false, "")
    if sq == knight_squads[1]:
        return cw_11.gone(knight_squads[1], "knight_squads[1]", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(thrall_squads[0], "thrall_squads[0]", false, "") or held
        held = cw_1.observe(thrall_squads[1], "thrall_squads[1]", false, "") or held
        held = cw_2.observe(thrall_squads[2], "thrall_squads[2]", false, "") or held
        held = cw_3.observe(acolyte_squads[0], "acolyte_squads[0]", false, "") or held
        held = cw_4.observe(acolyte_squads[1], "acolyte_squads[1]", false, "") or held
        held = cw_5.observe(acolyte_squads[2], "acolyte_squads[2]", false, "") or held
        held = cw_6.observe(ogre_squad_c, "ogre_squad_c", false, "") or held
        held = cw_7.observe(ogre_squad_d, "ogre_squad_d", false, "") or held
        held = cw_8.observe(wizard_squads[0], "wizard_squads[0]", false, "") or held
        held = cw_9.observe(knight_squads[0], "knight_squads[0]", false, "") or held
        held = cw_10.observe(wizard_major_squads[0], "wizard_major_squads[0]", false, "") or held
        held = cw_11.observe(knight_squads[1], "knight_squads[1]", false, "") or held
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

def r1_door():
    hive_door.create()
    hive_door.set_device_position(1)

def r1_exit():
    teleport_2.create()
    teleport_3.create()
    teleport_4.create()
    teleport_5.create()

def r1_wave1():
    place_group([thrall_squads[0], thrall_squads[1], thrall_squads[2], acolyte_squads[0], acolyte_squads[1], acolyte_squads[2], ogre_squad_c, ogre_squad_d])

def r1_wave1_down():
    return squads_dead([thrall_squads[0], thrall_squads[1], thrall_squads[2], acolyte_squads[0], acolyte_squads[1], acolyte_squads[2], ogre_squad_c, ogre_squad_d], [])

def r1_wave2():
    seq_roar.start()
    place_group([wizard_squads[0], knight_squads[0]])

def r1_wave2_down():
    return squads_dead([wizard_squads[0], knight_squads[0]], [])

def r1_wave3():
    place_group([wizard_major_squads[0], knight_squads[1]])

def r1_wave3_down():
    return squads_dead([wizard_major_squads[0], knight_squads[1]], [])
