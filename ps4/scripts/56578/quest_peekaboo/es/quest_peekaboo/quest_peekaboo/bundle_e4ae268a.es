# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_peekaboo\quest_peekaboo\bundle_e4ae268a.es
#
# Blighted Coven (261). Phase and wave order are ours, inferred from 56578 names and slice
# membership. The exterior blights use their defenders as a stand-in. Destruction is not reported
# here. Inside, clear the numbered groups and reach quarantine before the wizards.

@activity_bundle(0xe4ae268a)
bool attack_done = false
squad l0_captain_squad
squad l0_thrall_squad
squad l1_front_ambush_squad
squad l1_front_thrall_squad
squad l1_rear_captain_squad
static_array<squad, 2> l1_rear_sniper_squads
squad l1_rear_trooper_squad
squad l1_turret_squad
static_array<squad, 3> l2_thrall_squads
static_array<squad, 3> l2_knight_squads
static_array<squad, 3> l2_turret_squads
squad l2_boss_squad
static_array<squad, 3> l2_minion_squads
quest_peekaboo_squadwait cw_0
quest_peekaboo_squadwait cw_1
quest_peekaboo_squadwait cw_2
quest_peekaboo_squadwait cw_3
quest_peekaboo_squadwait cw_4
quest_peekaboo_squadwait cw_5
quest_peekaboo_squadwait cw_6
quest_peekaboo_squadwait cw_7
quest_peekaboo_squadwait cw_8
quest_peekaboo_squadwait cw_9
quest_peekaboo_squadwait cw_10
quest_peekaboo_squadwait cw_11
quest_peekaboo_squadwait cw_12
quest_peekaboo_squadwait cw_13
quest_peekaboo_squadwait cw_14
quest_peekaboo_squadwait cw_15
quest_peekaboo_squadwait cw_16
quest_peekaboo_squadwait cw_17
quest_peekaboo_squadwait cw_18
quest_peekaboo_squadwait cw_19
quest_peekaboo_squadwait cw_20
quest_peekaboo_squadwait cw_21

def arm_squad(sq):
    pass

# The wait on a squad (ours, see quest_peekaboo_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == l0_captain_squad:
        cw_0.mark()
    if sq == l0_thrall_squad:
        cw_1.mark()
    if sq == l1_front_ambush_squad:
        cw_2.mark()
    if sq == l1_front_thrall_squad:
        cw_3.mark()
    if sq == l1_rear_captain_squad:
        cw_4.mark()
    if sq == l1_rear_trooper_squad:
        cw_5.mark()
    if sq == l1_turret_squad:
        cw_6.mark()
    if sq == l1_rear_sniper_squads[0]:
        cw_7.mark()
    if sq == l1_rear_sniper_squads[1]:
        cw_8.mark()
    if sq == l2_boss_squad:
        cw_9.mark()
    if sq == l2_thrall_squads[0]:
        cw_10.mark()
    if sq == l2_thrall_squads[1]:
        cw_11.mark()
    if sq == l2_thrall_squads[2]:
        cw_12.mark()
    if sq == l2_knight_squads[0]:
        cw_13.mark()
    if sq == l2_knight_squads[1]:
        cw_14.mark()
    if sq == l2_knight_squads[2]:
        cw_15.mark()
    if sq == l2_turret_squads[0]:
        cw_16.mark()
    if sq == l2_turret_squads[1]:
        cw_17.mark()
    if sq == l2_turret_squads[2]:
        cw_18.mark()
    if sq == l2_minion_squads[0]:
        cw_19.mark()
    if sq == l2_minion_squads[1]:
        cw_20.mark()
    if sq == l2_minion_squads[2]:
        cw_21.mark()
    pass

def squad_gone(sq):
    if sq == l0_captain_squad:
        return cw_0.gone(l0_captain_squad, "l0_captain_squad", false, "")
    if sq == l0_thrall_squad:
        return cw_1.gone(l0_thrall_squad, "l0_thrall_squad", false, "")
    if sq == l1_front_ambush_squad:
        return cw_2.gone(l1_front_ambush_squad, "l1_front_ambush_squad", false, "")
    if sq == l1_front_thrall_squad:
        return cw_3.gone(l1_front_thrall_squad, "l1_front_thrall_squad", false, "")
    if sq == l1_rear_captain_squad:
        return cw_4.gone(l1_rear_captain_squad, "l1_rear_captain_squad", false, "")
    if sq == l1_rear_trooper_squad:
        return cw_5.gone(l1_rear_trooper_squad, "l1_rear_trooper_squad", false, "")
    if sq == l1_turret_squad:
        return cw_6.gone(l1_turret_squad, "l1_turret_squad", false, "")
    if sq == l1_rear_sniper_squads[0]:
        return cw_7.gone(l1_rear_sniper_squads[0], "l1_rear_sniper_squads[0]", false, "")
    if sq == l1_rear_sniper_squads[1]:
        return cw_8.gone(l1_rear_sniper_squads[1], "l1_rear_sniper_squads[1]", false, "")
    if sq == l2_boss_squad:
        return cw_9.gone(l2_boss_squad, "l2_boss_squad", true, "a boss")
    if sq == l2_thrall_squads[0]:
        return cw_10.gone(l2_thrall_squads[0], "l2_thrall_squads[0]", false, "")
    if sq == l2_thrall_squads[1]:
        return cw_11.gone(l2_thrall_squads[1], "l2_thrall_squads[1]", false, "")
    if sq == l2_thrall_squads[2]:
        return cw_12.gone(l2_thrall_squads[2], "l2_thrall_squads[2]", false, "")
    if sq == l2_knight_squads[0]:
        return cw_13.gone(l2_knight_squads[0], "l2_knight_squads[0]", false, "")
    if sq == l2_knight_squads[1]:
        return cw_14.gone(l2_knight_squads[1], "l2_knight_squads[1]", false, "")
    if sq == l2_knight_squads[2]:
        return cw_15.gone(l2_knight_squads[2], "l2_knight_squads[2]", false, "")
    if sq == l2_turret_squads[0]:
        return cw_16.gone(l2_turret_squads[0], "l2_turret_squads[0]", false, "")
    if sq == l2_turret_squads[1]:
        return cw_17.gone(l2_turret_squads[1], "l2_turret_squads[1]", false, "")
    if sq == l2_turret_squads[2]:
        return cw_18.gone(l2_turret_squads[2], "l2_turret_squads[2]", false, "")
    if sq == l2_minion_squads[0]:
        return cw_19.gone(l2_minion_squads[0], "l2_minion_squads[0]", false, "")
    if sq == l2_minion_squads[1]:
        return cw_20.gone(l2_minion_squads[1], "l2_minion_squads[1]", false, "")
    if sq == l2_minion_squads[2]:
        return cw_21.gone(l2_minion_squads[2], "l2_minion_squads[2]", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(l0_captain_squad, "l0_captain_squad", false, "") or held
        held = cw_1.observe(l0_thrall_squad, "l0_thrall_squad", false, "") or held
        held = cw_2.observe(l1_front_ambush_squad, "l1_front_ambush_squad", false, "") or held
        held = cw_3.observe(l1_front_thrall_squad, "l1_front_thrall_squad", false, "") or held
        held = cw_4.observe(l1_rear_captain_squad, "l1_rear_captain_squad", false, "") or held
        held = cw_5.observe(l1_rear_trooper_squad, "l1_rear_trooper_squad", false, "") or held
        held = cw_6.observe(l1_turret_squad, "l1_turret_squad", false, "") or held
        held = cw_7.observe(l1_rear_sniper_squads[0], "l1_rear_sniper_squads[0]", false, "") or held
        held = cw_8.observe(l1_rear_sniper_squads[1], "l1_rear_sniper_squads[1]", false, "") or held
        held = cw_9.observe(l2_boss_squad, "l2_boss_squad", true, "a boss") or held
        held = cw_10.observe(l2_thrall_squads[0], "l2_thrall_squads[0]", false, "") or held
        held = cw_11.observe(l2_thrall_squads[1], "l2_thrall_squads[1]", false, "") or held
        held = cw_12.observe(l2_thrall_squads[2], "l2_thrall_squads[2]", false, "") or held
        held = cw_13.observe(l2_knight_squads[0], "l2_knight_squads[0]", false, "") or held
        held = cw_14.observe(l2_knight_squads[1], "l2_knight_squads[1]", false, "") or held
        held = cw_15.observe(l2_knight_squads[2], "l2_knight_squads[2]", false, "") or held
        held = cw_16.observe(l2_turret_squads[0], "l2_turret_squads[0]", false, "") or held
        held = cw_17.observe(l2_turret_squads[1], "l2_turret_squads[1]", false, "") or held
        held = cw_18.observe(l2_turret_squads[2], "l2_turret_squads[2]", false, "") or held
        held = cw_19.observe(l2_minion_squads[0], "l2_minion_squads[0]", false, "") or held
        held = cw_20.observe(l2_minion_squads[1], "l2_minion_squads[1]", false, "") or held
        held = cw_21.observe(l2_minion_squads[2], "l2_minion_squads[2]", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("quest_peekaboo: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending():
            if idle_after([l0_captain_squad, l0_thrall_squad, l1_front_ambush_squad, l1_front_thrall_squad, l1_rear_captain_squad, l1_rear_trooper_squad, l1_turret_squad, l1_rear_sniper_squads[0], l1_rear_sniper_squads[1], l2_boss_squad, l2_thrall_squads[0], l2_thrall_squads[1], l2_thrall_squads[2], l2_knight_squads[0], l2_knight_squads[1], l2_knight_squads[2], l2_turret_squads[0], l2_turret_squads[1], l2_turret_squads[2], l2_minion_squads[0], l2_minion_squads[1], l2_minion_squads[2]], []) > 0:
                cw_0.give_up("l0_captain_squad", l0_captain_squad, true)
                cw_1.give_up("l0_thrall_squad", l0_thrall_squad, true)
                cw_2.give_up("l1_front_ambush_squad", l1_front_ambush_squad, false)
                cw_3.give_up("l1_front_thrall_squad", l1_front_thrall_squad, true)
                cw_4.give_up("l1_rear_captain_squad", l1_rear_captain_squad, true)
                cw_5.give_up("l1_rear_trooper_squad", l1_rear_trooper_squad, true)
                cw_6.give_up("l1_turret_squad", l1_turret_squad, true)
                cw_7.give_up("l1_rear_sniper_squads[0]", l1_rear_sniper_squads[0], false)
                cw_8.give_up("l1_rear_sniper_squads[1]", l1_rear_sniper_squads[1], false)
                cw_10.give_up("l2_thrall_squads[0]", l2_thrall_squads[0], false)
                cw_11.give_up("l2_thrall_squads[1]", l2_thrall_squads[1], true)
                cw_12.give_up("l2_thrall_squads[2]", l2_thrall_squads[2], true)
                cw_13.give_up("l2_knight_squads[0]", l2_knight_squads[0], true)
                cw_14.give_up("l2_knight_squads[1]", l2_knight_squads[1], false)
                cw_15.give_up("l2_knight_squads[2]", l2_knight_squads[2], false)
                cw_16.give_up("l2_turret_squads[0]", l2_turret_squads[0], true)
                cw_17.give_up("l2_turret_squads[1]", l2_turret_squads[1], true)
                cw_18.give_up("l2_turret_squads[2]", l2_turret_squads[2], true)
                cw_19.give_up("l2_minion_squads[0]", l2_minion_squads[0], true)
                cw_20.give_up("l2_minion_squads[1]", l2_minion_squads[1], true)
                cw_21.give_up("l2_minion_squads[2]", l2_minion_squads[2], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == l0_captain_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == l0_thrall_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == l1_front_thrall_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == l1_rear_captain_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == l1_rear_trooper_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == l1_turret_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == l2_boss_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == l2_thrall_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == l2_thrall_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == l2_knight_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == l2_turret_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == l2_turret_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == l2_turret_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == l2_minion_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == l2_minion_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == l2_minion_squads[2]:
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
    if sq == l0_captain_squad:
        return cw_0.still_for()
    if sq == l0_thrall_squad:
        return cw_1.still_for()
    if sq == l1_front_ambush_squad:
        return cw_2.still_for()
    if sq == l1_front_thrall_squad:
        return cw_3.still_for()
    if sq == l1_rear_captain_squad:
        return cw_4.still_for()
    if sq == l1_rear_trooper_squad:
        return cw_5.still_for()
    if sq == l1_turret_squad:
        return cw_6.still_for()
    if sq == l1_rear_sniper_squads[0]:
        return cw_7.still_for()
    if sq == l1_rear_sniper_squads[1]:
        return cw_8.still_for()
    if sq == l2_boss_squad:
        return cw_9.still_for()
    if sq == l2_thrall_squads[0]:
        return cw_10.still_for()
    if sq == l2_thrall_squads[1]:
        return cw_11.still_for()
    if sq == l2_thrall_squads[2]:
        return cw_12.still_for()
    if sq == l2_knight_squads[0]:
        return cw_13.still_for()
    if sq == l2_knight_squads[1]:
        return cw_14.still_for()
    if sq == l2_knight_squads[2]:
        return cw_15.still_for()
    if sq == l2_turret_squads[0]:
        return cw_16.still_for()
    if sq == l2_turret_squads[1]:
        return cw_17.still_for()
    if sq == l2_turret_squads[2]:
        return cw_18.still_for()
    if sq == l2_minion_squads[0]:
        return cw_19.still_for()
    if sq == l2_minion_squads[1]:
        return cw_20.still_for()
    if sq == l2_minion_squads[2]:
        return cw_21.still_for()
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

def begin_attack():
    sc_attack.wake()

script sc_attack():
    place_squads([l0_captain_squad, l0_thrall_squad], [])
    sleep_until(squads_dead([l0_captain_squad, l0_thrall_squad], []))
    place_squads([l1_front_ambush_squad, l1_front_thrall_squad, l1_rear_captain_squad, l1_rear_trooper_squad, l1_turret_squad], [l1_rear_sniper_squads])
    sleep_until(squads_dead([l1_front_ambush_squad, l1_front_thrall_squad, l1_rear_captain_squad, l1_rear_trooper_squad, l1_turret_squad], [l1_rear_sniper_squads]))
    place_squads([l2_boss_squad], [l2_thrall_squads, l2_knight_squads, l2_turret_squads, l2_minion_squads])
    sleep_until(squads_dead([l2_boss_squad], [l2_thrall_squads, l2_knight_squads, l2_turret_squads, l2_minion_squads]))
    attack_done = true

def attack_cleared():
    return attack_done
