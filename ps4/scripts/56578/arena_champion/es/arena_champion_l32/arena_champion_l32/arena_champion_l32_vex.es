# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\arena_champion_l32\arena_champion_l32\arena_champion_l32_vex.es
#
# The vex encounter of The Forever Eater (level 32), in the bundle 0xfbc128cc (slice set 8; no
# name found for it): the rounds that use it are round 1 (boss), round 2 (defend twist), round 4
# (vip twist), round 5 (boss). The squads each wave places, the twist and the boss are the live
# captures' for this level (order and row identity; the offsets are ours, see the phase). Each
# squad's wait is the shared rule of carry.mjs (arena_champion_l32_squadwait.esu): a squad counts
# as fallen once the client reported it alive and its count held at 0 for 3 s; one the client
# never reports is carried on after 60 s, except a boss and the last fight of the level, which are
# never carried on. Not written: the hop-ons (ho_teleport_vex, ho_vexarea), the performances (the
# machine cues of the bosses), the mines, the field doors and blocks, the warden's gift, the AI
# objectives and nav points of the vip twist, the squad groups and the firing areas. Ours: the
# exit teleports (teleport_2..5) are made when a round is cleared, as the capture shows them
# touched then; the door is opened a few seconds before the cue.

@activity_bundle(0xfbc128cc)
bool r1_adds_due = false
bool r2_twist_flag = false
bool r4_twist_flag = false
bool r5_adds_due = false
object vex_door
object teleport_2
object teleport_3
object teleport_4
object teleport_5
static_array<squad, 4> hobgoblin_sniper_squads
squad sq_boss_1
sequence seq_fade_in
static_array<squad, 6> goblin_squads
static_array<squad, 4> hobgoblin_squads
static_array<squad, 6> hobgoblin_major_squads
static_array<squad, 4> harpy_squads
static_array<squad, 4> goblin_major_squads
squad cloud_center_squad
sequence seq_roar
static_array<squad, 6> harpy_major_squads
static_array<squad, 4> minotaur_squads
static_array<squad, 6> minotaur_major_squads
squad vip_vex_major
squad vip_vex_cloud
squad sq_boss_qodron
static_array<squad, 1> add_boss_squads
objective main_objective
arena_champion_l32_cutscene vex_intro
arena_champion_l32_defend twist_disarm_vex
arena_champion_l32_vip twist_vip_vex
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
arena_champion_l32_squadwait cw_13
arena_champion_l32_squadwait cw_14
arena_champion_l32_squadwait cw_15
arena_champion_l32_squadwait cw_16
arena_champion_l32_squadwait cw_17
arena_champion_l32_squadwait cw_18
arena_champion_l32_squadwait cw_19
arena_champion_l32_squadwait cw_20
arena_champion_l32_squadwait cw_21
arena_champion_l32_squadwait cw_22
arena_champion_l32_squadwait cw_23
arena_champion_l32_squadwait cw_24
arena_champion_l32_squadwait cw_25
arena_champion_l32_squadwait cw_26

def arm_squad(sq):
    sq.set_objective(main_objective)
    order_squad(sq)

# The task of a squad (ours, by its name): without one it stays in the room it is placed in.
def order_squad(sq):
    if sq == sq_boss_1:
        sq.set_task("boss_task")
        return
    if sq == cloud_center_squad:
        return
    if sq == vip_vex_cloud:
        return
    if sq == sq_boss_qodron:
        sq.set_task("boss_task")
        return
    sq.set_task("follow_player_task")

# The wait on a squad (ours, see arena_champion_l32_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_boss_1:
        cw_0.mark()
    if sq == goblin_squads[0]:
        cw_1.mark()
    if sq == goblin_squads[1]:
        cw_2.mark()
    if sq == goblin_squads[2]:
        cw_3.mark()
    if sq == hobgoblin_squads[0]:
        cw_4.mark()
    if sq == hobgoblin_squads[1]:
        cw_5.mark()
    if sq == hobgoblin_major_squads[0]:
        cw_6.mark()
    if sq == hobgoblin_major_squads[1]:
        cw_7.mark()
    if sq == hobgoblin_major_squads[2]:
        cw_8.mark()
    if sq == harpy_squads[0]:
        cw_9.mark()
    if sq == goblin_squads[3]:
        cw_10.mark()
    if sq == goblin_major_squads[0]:
        cw_11.mark()
    if sq == harpy_squads[1]:
        cw_12.mark()
    if sq == cloud_center_squad:
        cw_13.mark()
    if sq == harpy_major_squads[0]:
        cw_14.mark()
    if sq == harpy_major_squads[1]:
        cw_15.mark()
    if sq == harpy_major_squads[2]:
        cw_16.mark()
    if sq == hobgoblin_sniper_squads[2]:
        cw_17.mark()
    if sq == minotaur_squads[0]:
        cw_18.mark()
    if sq == minotaur_squads[1]:
        cw_19.mark()
    if sq == minotaur_squads[2]:
        cw_20.mark()
    if sq == minotaur_major_squads[0]:
        cw_21.mark()
    if sq == minotaur_major_squads[1]:
        cw_22.mark()
    if sq == vip_vex_major:
        cw_23.mark()
    if sq == vip_vex_cloud:
        cw_24.mark()
    if sq == sq_boss_qodron:
        cw_25.mark()
    if sq == add_boss_squads[0]:
        cw_26.mark()
    pass

def squad_gone(sq):
    if sq == sq_boss_1:
        return cw_0.gone(sq_boss_1, "sq_boss_1", true, "a named boss with a kill step of its own")
    if sq == goblin_squads[0]:
        return cw_1.gone(goblin_squads[0], "goblin_squads[0]", true, "in the last fight of this world, before its end")
    if sq == goblin_squads[1]:
        return cw_2.gone(goblin_squads[1], "goblin_squads[1]", true, "in the last fight of this world, before its end")
    if sq == goblin_squads[2]:
        return cw_3.gone(goblin_squads[2], "goblin_squads[2]", true, "in the last fight of this world, before its end")
    if sq == hobgoblin_squads[0]:
        return cw_4.gone(hobgoblin_squads[0], "hobgoblin_squads[0]", true, "in the last fight of this world, before its end")
    if sq == hobgoblin_squads[1]:
        return cw_5.gone(hobgoblin_squads[1], "hobgoblin_squads[1]", true, "in the last fight of this world, before its end")
    if sq == hobgoblin_major_squads[0]:
        return cw_6.gone(hobgoblin_major_squads[0], "hobgoblin_major_squads[0]", true, "in the last fight of this world, before its end")
    if sq == hobgoblin_major_squads[1]:
        return cw_7.gone(hobgoblin_major_squads[1], "hobgoblin_major_squads[1]", true, "in the last fight of this world, before its end")
    if sq == hobgoblin_major_squads[2]:
        return cw_8.gone(hobgoblin_major_squads[2], "hobgoblin_major_squads[2]", true, "in the last fight of this world, before its end")
    if sq == harpy_squads[0]:
        return cw_9.gone(harpy_squads[0], "harpy_squads[0]", true, "in the last fight of this world, before its end")
    if sq == goblin_squads[3]:
        return cw_10.gone(goblin_squads[3], "goblin_squads[3]", false, "")
    if sq == goblin_major_squads[0]:
        return cw_11.gone(goblin_major_squads[0], "goblin_major_squads[0]", false, "")
    if sq == harpy_squads[1]:
        return cw_12.gone(harpy_squads[1], "harpy_squads[1]", false, "")
    if sq == cloud_center_squad:
        return cw_13.skip("cloud_center_squad")
    if sq == harpy_major_squads[0]:
        return cw_14.gone(harpy_major_squads[0], "harpy_major_squads[0]", false, "")
    if sq == harpy_major_squads[1]:
        return cw_15.gone(harpy_major_squads[1], "harpy_major_squads[1]", false, "")
    if sq == harpy_major_squads[2]:
        return cw_16.gone(harpy_major_squads[2], "harpy_major_squads[2]", false, "")
    if sq == hobgoblin_sniper_squads[2]:
        return cw_17.gone(hobgoblin_sniper_squads[2], "hobgoblin_sniper_squads[2]", false, "")
    if sq == minotaur_squads[0]:
        return cw_18.gone(minotaur_squads[0], "minotaur_squads[0]", false, "")
    if sq == minotaur_squads[1]:
        return cw_19.gone(minotaur_squads[1], "minotaur_squads[1]", false, "")
    if sq == minotaur_squads[2]:
        return cw_20.gone(minotaur_squads[2], "minotaur_squads[2]", false, "")
    if sq == minotaur_major_squads[0]:
        return cw_21.gone(minotaur_major_squads[0], "minotaur_major_squads[0]", false, "")
    if sq == minotaur_major_squads[1]:
        return cw_22.gone(minotaur_major_squads[1], "minotaur_major_squads[1]", false, "")
    if sq == vip_vex_major:
        return cw_23.gone(vip_vex_major, "vip_vex_major", false, "")
    if sq == vip_vex_cloud:
        return cw_24.skip("vip_vex_cloud")
    if sq == sq_boss_qodron:
        return cw_25.gone(sq_boss_qodron, "sq_boss_qodron", true, "in the last fight of this world, before its end")
    if sq == add_boss_squads[0]:
        return cw_26.gone(add_boss_squads[0], "add_boss_squads[0]", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_boss_1, "sq_boss_1", true, "a named boss with a kill step of its own") or held
        held = cw_1.observe(goblin_squads[0], "goblin_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_2.observe(goblin_squads[1], "goblin_squads[1]", true, "in the last fight of this world, before its end") or held
        held = cw_3.observe(goblin_squads[2], "goblin_squads[2]", true, "in the last fight of this world, before its end") or held
        held = cw_4.observe(hobgoblin_squads[0], "hobgoblin_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_5.observe(hobgoblin_squads[1], "hobgoblin_squads[1]", true, "in the last fight of this world, before its end") or held
        held = cw_6.observe(hobgoblin_major_squads[0], "hobgoblin_major_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_7.observe(hobgoblin_major_squads[1], "hobgoblin_major_squads[1]", true, "in the last fight of this world, before its end") or held
        held = cw_8.observe(hobgoblin_major_squads[2], "hobgoblin_major_squads[2]", true, "in the last fight of this world, before its end") or held
        held = cw_9.observe(harpy_squads[0], "harpy_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_10.observe(goblin_squads[3], "goblin_squads[3]", false, "") or held
        held = cw_11.observe(goblin_major_squads[0], "goblin_major_squads[0]", false, "") or held
        held = cw_12.observe(harpy_squads[1], "harpy_squads[1]", false, "") or held
        held = cw_14.observe(harpy_major_squads[0], "harpy_major_squads[0]", false, "") or held
        held = cw_15.observe(harpy_major_squads[1], "harpy_major_squads[1]", false, "") or held
        held = cw_16.observe(harpy_major_squads[2], "harpy_major_squads[2]", false, "") or held
        held = cw_17.observe(hobgoblin_sniper_squads[2], "hobgoblin_sniper_squads[2]", false, "") or held
        held = cw_18.observe(minotaur_squads[0], "minotaur_squads[0]", false, "") or held
        held = cw_19.observe(minotaur_squads[1], "minotaur_squads[1]", false, "") or held
        held = cw_20.observe(minotaur_squads[2], "minotaur_squads[2]", false, "") or held
        held = cw_21.observe(minotaur_major_squads[0], "minotaur_major_squads[0]", false, "") or held
        held = cw_22.observe(minotaur_major_squads[1], "minotaur_major_squads[1]", false, "") or held
        held = cw_23.observe(vip_vex_major, "vip_vex_major", false, "") or held
        held = cw_25.observe(sq_boss_qodron, "sq_boss_qodron", true, "in the last fight of this world, before its end") or held
        held = cw_26.observe(add_boss_squads[0], "add_boss_squads[0]", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("arena_champion_l32: no squad report from the game yet in this world: waits hold")
        if cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_26.pending():
            if idle_after([sq_boss_1, goblin_squads[0], goblin_squads[1], goblin_squads[2], hobgoblin_squads[0], hobgoblin_squads[1], hobgoblin_major_squads[0], hobgoblin_major_squads[1], hobgoblin_major_squads[2], harpy_squads[0], goblin_squads[3], goblin_major_squads[0], harpy_squads[1], harpy_major_squads[0], harpy_major_squads[1], harpy_major_squads[2], hobgoblin_sniper_squads[2], minotaur_squads[0], minotaur_squads[1], minotaur_squads[2], minotaur_major_squads[0], minotaur_major_squads[1], vip_vex_major, sq_boss_qodron, add_boss_squads[0]], []) > 0:
                cw_1.give_up("goblin_squads[0]", goblin_squads[0], true)
                cw_2.give_up("goblin_squads[1]", goblin_squads[1], true)
                cw_3.give_up("goblin_squads[2]", goblin_squads[2], true)
                cw_4.give_up("hobgoblin_squads[0]", hobgoblin_squads[0], true)
                cw_5.give_up("hobgoblin_squads[1]", hobgoblin_squads[1], true)
                cw_6.give_up("hobgoblin_major_squads[0]", hobgoblin_major_squads[0], true)
                cw_7.give_up("hobgoblin_major_squads[1]", hobgoblin_major_squads[1], true)
                cw_8.give_up("hobgoblin_major_squads[2]", hobgoblin_major_squads[2], true)
                cw_9.give_up("harpy_squads[0]", harpy_squads[0], true)
                cw_10.give_up("goblin_squads[3]", goblin_squads[3], true)
                cw_11.give_up("goblin_major_squads[0]", goblin_major_squads[0], true)
                cw_12.give_up("harpy_squads[1]", harpy_squads[1], true)
                cw_14.give_up("harpy_major_squads[0]", harpy_major_squads[0], true)
                cw_15.give_up("harpy_major_squads[1]", harpy_major_squads[1], true)
                cw_16.give_up("harpy_major_squads[2]", harpy_major_squads[2], true)
                cw_17.give_up("hobgoblin_sniper_squads[2]", hobgoblin_sniper_squads[2], false)
                cw_18.give_up("minotaur_squads[0]", minotaur_squads[0], true)
                cw_19.give_up("minotaur_squads[1]", minotaur_squads[1], true)
                cw_20.give_up("minotaur_squads[2]", minotaur_squads[2], true)
                cw_21.give_up("minotaur_major_squads[0]", minotaur_major_squads[0], true)
                cw_22.give_up("minotaur_major_squads[1]", minotaur_major_squads[1], true)
                cw_23.give_up("vip_vex_major", vip_vex_major, true)
                cw_26.give_up("add_boss_squads[0]", add_boss_squads[0], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_boss_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == goblin_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == goblin_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == goblin_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hobgoblin_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hobgoblin_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hobgoblin_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hobgoblin_major_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hobgoblin_major_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == harpy_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == goblin_squads[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == goblin_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == harpy_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == harpy_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == harpy_major_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == harpy_major_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == minotaur_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == minotaur_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == minotaur_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == minotaur_major_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == minotaur_major_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vip_vex_major:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_qodron:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == add_boss_squads[0]:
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
    if sq == sq_boss_1:
        return cw_0.still_for()
    if sq == goblin_squads[0]:
        return cw_1.still_for()
    if sq == goblin_squads[1]:
        return cw_2.still_for()
    if sq == goblin_squads[2]:
        return cw_3.still_for()
    if sq == hobgoblin_squads[0]:
        return cw_4.still_for()
    if sq == hobgoblin_squads[1]:
        return cw_5.still_for()
    if sq == hobgoblin_major_squads[0]:
        return cw_6.still_for()
    if sq == hobgoblin_major_squads[1]:
        return cw_7.still_for()
    if sq == hobgoblin_major_squads[2]:
        return cw_8.still_for()
    if sq == harpy_squads[0]:
        return cw_9.still_for()
    if sq == goblin_squads[3]:
        return cw_10.still_for()
    if sq == goblin_major_squads[0]:
        return cw_11.still_for()
    if sq == harpy_squads[1]:
        return cw_12.still_for()
    if sq == harpy_major_squads[0]:
        return cw_14.still_for()
    if sq == harpy_major_squads[1]:
        return cw_15.still_for()
    if sq == harpy_major_squads[2]:
        return cw_16.still_for()
    if sq == hobgoblin_sniper_squads[2]:
        return cw_17.still_for()
    if sq == minotaur_squads[0]:
        return cw_18.still_for()
    if sq == minotaur_squads[1]:
        return cw_19.still_for()
    if sq == minotaur_squads[2]:
        return cw_20.still_for()
    if sq == minotaur_major_squads[0]:
        return cw_21.still_for()
    if sq == minotaur_major_squads[1]:
        return cw_22.still_for()
    if sq == vip_vex_major:
        return cw_23.still_for()
    if sq == sq_boss_qodron:
        return cw_25.still_for()
    if sq == add_boss_squads[0]:
        return cw_26.still_for()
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
    vex_door.create()

def r1_door():
    vex_door.set_device_position(1)

def r1_exit():
    teleport_2.create()
    teleport_3.create()
    teleport_4.create()
    teleport_5.create()

def r1_pre():
    place_group([hobgoblin_sniper_squads[2]])

def r1_cinematic():
    r1_adds_due = false
    vex_intro.play()
    r1_adds_timer.restart()

script r1_adds_timer():
    sleep(11)
    r1_adds_due = true

def r1_film_over():
    return vex_intro.done()

def r1_adds_time():
    return r1_adds_due

def r1_boss():
    place_group([sq_boss_1])

def r1_boss_freeze():
    sq_boss_1.activate_temperament("temper_freeze")

def r1_boss_free():
    sq_boss_1.deactivate_temperament("temper_freeze")
    sq_boss_1.activate_temperament("0x9d133494")

def r1_boss_down():
    return squads_dead([sq_boss_1], [])

def r1_fade():
    seq_fade_in.start()

def r1_adds():
    place_group([goblin_squads[0], goblin_squads[1], goblin_squads[2], hobgoblin_squads[0], hobgoblin_squads[1], hobgoblin_major_squads[0], hobgoblin_major_squads[1], hobgoblin_major_squads[2], harpy_squads[0]])

def r1_adds_down():
    return squads_dead([goblin_squads[0], goblin_squads[1], goblin_squads[2], hobgoblin_squads[0], hobgoblin_squads[1], hobgoblin_major_squads[0], hobgoblin_major_squads[1], hobgoblin_major_squads[2], harpy_squads[0]], [])

def r2_door():
    vex_door.set_device_position(1)

def r2_exit():
    teleport_2.create()
    teleport_3.create()
    teleport_4.create()
    teleport_5.create()

def r2_wave1():
    place_group([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], goblin_major_squads[0], hobgoblin_squads[0], harpy_squads[0], harpy_squads[1], cloud_center_squad])

def r2_wave1_down():
    return squads_dead([goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], goblin_major_squads[0], hobgoblin_squads[0], harpy_squads[0], harpy_squads[1], cloud_center_squad], [])

def r2_wave2():
    seq_roar.start()
    place_group([hobgoblin_squads[1], hobgoblin_major_squads[0], hobgoblin_major_squads[1], hobgoblin_major_squads[2]])

def r2_wave2_down():
    return squads_dead([hobgoblin_squads[1], hobgoblin_major_squads[0], hobgoblin_major_squads[1], hobgoblin_major_squads[2]], [])

def r2_wave3():
    place_group([harpy_major_squads[0], harpy_major_squads[1], harpy_major_squads[2], hobgoblin_sniper_squads[2]])

def r2_wave3_down():
    return squads_dead([harpy_major_squads[0], harpy_major_squads[1], harpy_major_squads[2], hobgoblin_sniper_squads[2]], [])

def r2_twist_begin():
    r2_twist.wake()

def r2_twist_done():
    return r2_twist_flag

script r2_twist():
    twist_disarm_vex.begin()
    twist_disarm_vex.finish()
    r2_twist_flag = true

def r4_door():
    vex_door.set_device_position(1)

def r4_exit():
    teleport_2.create()
    teleport_3.create()
    teleport_4.create()
    teleport_5.create()

def r4_wave1():
    place_group([minotaur_squads[0], minotaur_squads[1], minotaur_squads[2], cloud_center_squad, goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], hobgoblin_squads[1]])

def r4_wave1_down():
    return squads_dead([minotaur_squads[0], minotaur_squads[1], minotaur_squads[2], cloud_center_squad, goblin_squads[0], goblin_squads[1], goblin_squads[2], goblin_squads[3], hobgoblin_squads[0], hobgoblin_squads[1]], [])

def r4_wave2():
    seq_roar.start()
    place_group([minotaur_major_squads[0]])

def r4_wave2_down():
    return squads_dead([minotaur_major_squads[0]], [])

def r4_wave3():
    place_group([minotaur_major_squads[1], harpy_squads[0]])

def r4_wave3_down():
    return squads_dead([minotaur_major_squads[1], harpy_squads[0]], [])

def r4_twist_begin():
    r4_twist.wake()

def r4_twist_done():
    return r4_twist_flag

script r4_twist():
    twist_vip_vex.begin()
    sleep(5.8)  # open value: ours (the capture shows about 6 s)
    place_group([vip_vex_major, vip_vex_cloud])
    sleep_until(squads_dead([vip_vex_major, vip_vex_cloud], []))
    twist_vip_vex.finish()
    r4_twist_flag = true

def r5_door():
    vex_door.set_device_position(1)

def r5_exit():
    teleport_2.create()
    teleport_3.create()
    teleport_4.create()
    teleport_5.create()

def r5_cinematic():
    r5_adds_due = false
    vex_intro.play()
    r5_adds_timer.restart()

script r5_adds_timer():
    sleep(11)
    r5_adds_due = true

def r5_film_over():
    return vex_intro.done()

def r5_adds_time():
    return r5_adds_due

def r5_boss():
    place_group([sq_boss_qodron])

def r5_boss_freeze():
    sq_boss_qodron.activate_temperament("temper_freeze")

def r5_boss_free():
    sq_boss_qodron.deactivate_temperament("temper_freeze")
    sq_boss_qodron.activate_temperament("0x8c07e8d4")
    sq_boss_qodron.activate_temperament("0x9d133494")

def r5_boss_down():
    return squads_dead([sq_boss_qodron], [])

def r5_fade():
    seq_fade_in.start()

def r5_adds():
    place_group([add_boss_squads[0], goblin_squads[0], goblin_squads[1], goblin_squads[2], hobgoblin_squads[0], hobgoblin_squads[1], hobgoblin_major_squads[0], hobgoblin_major_squads[1], hobgoblin_major_squads[2], harpy_squads[0]])

def r5_adds_down():
    return squads_dead([add_boss_squads[0], goblin_squads[0], goblin_squads[1], goblin_squads[2], hobgoblin_squads[0], hobgoblin_squads[1], hobgoblin_major_squads[0], hobgoblin_major_squads[1], hobgoblin_major_squads[2], harpy_squads[0]], [])
