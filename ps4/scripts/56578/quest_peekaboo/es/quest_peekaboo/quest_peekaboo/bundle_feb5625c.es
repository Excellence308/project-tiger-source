# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_peekaboo\quest_peekaboo\bundle_feb5625c.es
#
# Blighted Coven (261). Phase and wave order are ours, inferred from 56578 names and slice
# membership. The exterior blights use their defenders as a stand-in. Destruction is not reported
# here. Inside, clear the numbered groups and reach quarantine before the wizards.

@activity_bundle(0xfeb5625c)
bool attack_done = false
squad polyp_a_anchor_squad
squad polyp_a_reinforcement_squad
squad polyp_a_turret_squad
squad polyp_b_anchor_squad
squad polyp_b_reinforcement_squad
squad polyp_b_turret_squad
squad polyp_c_anchor_squad
squad polyp_c_reinforcement_squad
squad polyp_c_turret_squad
squad polyp_d_anchor_squad
squad polyp_d_reinforcement_squad
squad polyp_d_turret_squad
squad polyp_d_shadow_squad
static_array<squad, 4> sniper_squads
objective ai_objective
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

def arm_squad(sq):
    sq.set_objective(ai_objective)

# The wait on a squad (ours, see quest_peekaboo_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == polyp_a_anchor_squad:
        cw_0.mark()
    if sq == polyp_a_reinforcement_squad:
        cw_1.mark()
    if sq == polyp_a_turret_squad:
        cw_2.mark()
    if sq == polyp_b_anchor_squad:
        cw_3.mark()
    if sq == polyp_b_reinforcement_squad:
        cw_4.mark()
    if sq == polyp_b_turret_squad:
        cw_5.mark()
    if sq == polyp_c_anchor_squad:
        cw_6.mark()
    if sq == polyp_c_reinforcement_squad:
        cw_7.mark()
    if sq == polyp_c_turret_squad:
        cw_8.mark()
    if sq == polyp_d_anchor_squad:
        cw_9.mark()
    if sq == polyp_d_reinforcement_squad:
        cw_10.mark()
    if sq == polyp_d_turret_squad:
        cw_11.mark()
    if sq == polyp_d_shadow_squad:
        cw_12.mark()
    if sq == sniper_squads[0]:
        cw_13.mark()
    if sq == sniper_squads[1]:
        cw_14.mark()
    if sq == sniper_squads[2]:
        cw_15.mark()
    if sq == sniper_squads[3]:
        cw_16.mark()
    pass

def squad_gone(sq):
    if sq == polyp_a_anchor_squad:
        return cw_0.gone(polyp_a_anchor_squad, "polyp_a_anchor_squad", false, "")
    if sq == polyp_a_reinforcement_squad:
        return cw_1.gone(polyp_a_reinforcement_squad, "polyp_a_reinforcement_squad", false, "")
    if sq == polyp_a_turret_squad:
        return cw_2.gone(polyp_a_turret_squad, "polyp_a_turret_squad", false, "")
    if sq == polyp_b_anchor_squad:
        return cw_3.gone(polyp_b_anchor_squad, "polyp_b_anchor_squad", false, "")
    if sq == polyp_b_reinforcement_squad:
        return cw_4.gone(polyp_b_reinforcement_squad, "polyp_b_reinforcement_squad", false, "")
    if sq == polyp_b_turret_squad:
        return cw_5.gone(polyp_b_turret_squad, "polyp_b_turret_squad", false, "")
    if sq == polyp_c_anchor_squad:
        return cw_6.gone(polyp_c_anchor_squad, "polyp_c_anchor_squad", false, "")
    if sq == polyp_c_reinforcement_squad:
        return cw_7.gone(polyp_c_reinforcement_squad, "polyp_c_reinforcement_squad", false, "")
    if sq == polyp_c_turret_squad:
        return cw_8.gone(polyp_c_turret_squad, "polyp_c_turret_squad", false, "")
    if sq == polyp_d_anchor_squad:
        return cw_9.gone(polyp_d_anchor_squad, "polyp_d_anchor_squad", false, "")
    if sq == polyp_d_reinforcement_squad:
        return cw_10.gone(polyp_d_reinforcement_squad, "polyp_d_reinforcement_squad", false, "")
    if sq == polyp_d_turret_squad:
        return cw_11.gone(polyp_d_turret_squad, "polyp_d_turret_squad", false, "")
    if sq == polyp_d_shadow_squad:
        return cw_12.gone(polyp_d_shadow_squad, "polyp_d_shadow_squad", false, "")
    if sq == sniper_squads[0]:
        return cw_13.gone(sniper_squads[0], "sniper_squads[0]", false, "")
    if sq == sniper_squads[1]:
        return cw_14.gone(sniper_squads[1], "sniper_squads[1]", false, "")
    if sq == sniper_squads[2]:
        return cw_15.gone(sniper_squads[2], "sniper_squads[2]", false, "")
    if sq == sniper_squads[3]:
        return cw_16.gone(sniper_squads[3], "sniper_squads[3]", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(polyp_a_anchor_squad, "polyp_a_anchor_squad", false, "") or held
        held = cw_1.observe(polyp_a_reinforcement_squad, "polyp_a_reinforcement_squad", false, "") or held
        held = cw_2.observe(polyp_a_turret_squad, "polyp_a_turret_squad", false, "") or held
        held = cw_3.observe(polyp_b_anchor_squad, "polyp_b_anchor_squad", false, "") or held
        held = cw_4.observe(polyp_b_reinforcement_squad, "polyp_b_reinforcement_squad", false, "") or held
        held = cw_5.observe(polyp_b_turret_squad, "polyp_b_turret_squad", false, "") or held
        held = cw_6.observe(polyp_c_anchor_squad, "polyp_c_anchor_squad", false, "") or held
        held = cw_7.observe(polyp_c_reinforcement_squad, "polyp_c_reinforcement_squad", false, "") or held
        held = cw_8.observe(polyp_c_turret_squad, "polyp_c_turret_squad", false, "") or held
        held = cw_9.observe(polyp_d_anchor_squad, "polyp_d_anchor_squad", false, "") or held
        held = cw_10.observe(polyp_d_reinforcement_squad, "polyp_d_reinforcement_squad", false, "") or held
        held = cw_11.observe(polyp_d_turret_squad, "polyp_d_turret_squad", false, "") or held
        held = cw_12.observe(polyp_d_shadow_squad, "polyp_d_shadow_squad", false, "") or held
        held = cw_13.observe(sniper_squads[0], "sniper_squads[0]", false, "") or held
        held = cw_14.observe(sniper_squads[1], "sniper_squads[1]", false, "") or held
        held = cw_15.observe(sniper_squads[2], "sniper_squads[2]", false, "") or held
        held = cw_16.observe(sniper_squads[3], "sniper_squads[3]", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("quest_peekaboo: no squad report from the game yet in this world: waits hold")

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
    place_squads([polyp_a_anchor_squad, polyp_a_reinforcement_squad, polyp_a_turret_squad, polyp_b_anchor_squad, polyp_b_reinforcement_squad, polyp_b_turret_squad, polyp_c_anchor_squad, polyp_c_reinforcement_squad, polyp_c_turret_squad, polyp_d_anchor_squad, polyp_d_reinforcement_squad, polyp_d_turret_squad, polyp_d_shadow_squad], [sniper_squads])
    sleep_until(squads_dead([polyp_a_anchor_squad, polyp_a_reinforcement_squad, polyp_a_turret_squad, polyp_b_anchor_squad, polyp_b_reinforcement_squad, polyp_b_turret_squad, polyp_c_anchor_squad, polyp_c_reinforcement_squad, polyp_c_turret_squad, polyp_d_anchor_squad, polyp_d_reinforcement_squad, polyp_d_turret_squad, polyp_d_shadow_squad], [sniper_squads]))
    attack_done = true

def attack_cleared():
    return attack_done
