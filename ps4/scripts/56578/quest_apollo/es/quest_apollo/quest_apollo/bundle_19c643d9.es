# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_apollo\quest_apollo\bundle_19c643d9.es
#
# The catacombs: the bundle 0x19c643d9 (slice set 32; no name found for it). Written: the Shade
# and the 12 chase squads (chase_a to chase_e). The order is ours (inferred from the names). Not
# written: the six chase triggers and volumes, the Shade's six teleport points, the Taken effect
# object, the AI objective, the squad groups and the utility prefabs.

@activity_bundle(0x19c643d9)
bool chase_done = false
squad shade_squad
squad chase_a_squad
squad chase_b_squad
squad chase_c_phalanx_squad
squad chase_c_sniper_squad
static_array<squad, 2> chase_c_minotaur_squads
squad chase_d_wizard_squad
squad chase_d_shadow_squad
static_array<squad, 2> chase_e_psion_squads
static_array<squad, 2> chase_e_knight_squads
objective ai_objective
quest_apollo_squadwait cw_0
quest_apollo_squadwait cw_1
quest_apollo_squadwait cw_2
quest_apollo_squadwait cw_3
quest_apollo_squadwait cw_4
quest_apollo_squadwait cw_5
quest_apollo_squadwait cw_6
quest_apollo_squadwait cw_7
quest_apollo_squadwait cw_8
quest_apollo_squadwait cw_9
quest_apollo_squadwait cw_10
quest_apollo_squadwait cw_11

def arm_squad(sq):
    sq.set_objective(ai_objective)

# The wait on a squad (ours, see quest_apollo_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == chase_a_squad:
        cw_0.mark()
    if sq == chase_b_squad:
        cw_1.mark()
    if sq == chase_c_phalanx_squad:
        cw_2.mark()
    if sq == chase_c_sniper_squad:
        cw_3.mark()
    if sq == chase_c_minotaur_squads[0]:
        cw_4.mark()
    if sq == chase_c_minotaur_squads[1]:
        cw_5.mark()
    if sq == chase_d_wizard_squad:
        cw_6.mark()
    if sq == chase_d_shadow_squad:
        cw_7.mark()
    if sq == chase_e_psion_squads[0]:
        cw_8.mark()
    if sq == chase_e_psion_squads[1]:
        cw_9.mark()
    if sq == chase_e_knight_squads[0]:
        cw_10.mark()
    if sq == chase_e_knight_squads[1]:
        cw_11.mark()
    pass

def squad_gone(sq):
    if sq == chase_a_squad:
        return cw_0.gone(chase_a_squad, "chase_a_squad", false, "")
    if sq == chase_b_squad:
        return cw_1.gone(chase_b_squad, "chase_b_squad", false, "")
    if sq == chase_c_phalanx_squad:
        return cw_2.gone(chase_c_phalanx_squad, "chase_c_phalanx_squad", false, "")
    if sq == chase_c_sniper_squad:
        return cw_3.gone(chase_c_sniper_squad, "chase_c_sniper_squad", false, "")
    if sq == chase_c_minotaur_squads[0]:
        return cw_4.gone(chase_c_minotaur_squads[0], "chase_c_minotaur_squads[0]", false, "")
    if sq == chase_c_minotaur_squads[1]:
        return cw_5.gone(chase_c_minotaur_squads[1], "chase_c_minotaur_squads[1]", false, "")
    if sq == chase_d_wizard_squad:
        return cw_6.gone(chase_d_wizard_squad, "chase_d_wizard_squad", false, "")
    if sq == chase_d_shadow_squad:
        return cw_7.gone(chase_d_shadow_squad, "chase_d_shadow_squad", false, "")
    if sq == chase_e_psion_squads[0]:
        return cw_8.gone(chase_e_psion_squads[0], "chase_e_psion_squads[0]", false, "")
    if sq == chase_e_psion_squads[1]:
        return cw_9.gone(chase_e_psion_squads[1], "chase_e_psion_squads[1]", false, "")
    if sq == chase_e_knight_squads[0]:
        return cw_10.gone(chase_e_knight_squads[0], "chase_e_knight_squads[0]", false, "")
    if sq == chase_e_knight_squads[1]:
        return cw_11.gone(chase_e_knight_squads[1], "chase_e_knight_squads[1]", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(chase_a_squad, "chase_a_squad", false, "") or held
        held = cw_1.observe(chase_b_squad, "chase_b_squad", false, "") or held
        held = cw_2.observe(chase_c_phalanx_squad, "chase_c_phalanx_squad", false, "") or held
        held = cw_3.observe(chase_c_sniper_squad, "chase_c_sniper_squad", false, "") or held
        held = cw_4.observe(chase_c_minotaur_squads[0], "chase_c_minotaur_squads[0]", false, "") or held
        held = cw_5.observe(chase_c_minotaur_squads[1], "chase_c_minotaur_squads[1]", false, "") or held
        held = cw_6.observe(chase_d_wizard_squad, "chase_d_wizard_squad", false, "") or held
        held = cw_7.observe(chase_d_shadow_squad, "chase_d_shadow_squad", false, "") or held
        held = cw_8.observe(chase_e_psion_squads[0], "chase_e_psion_squads[0]", false, "") or held
        held = cw_9.observe(chase_e_psion_squads[1], "chase_e_psion_squads[1]", false, "") or held
        held = cw_10.observe(chase_e_knight_squads[0], "chase_e_knight_squads[0]", false, "") or held
        held = cw_11.observe(chase_e_knight_squads[1], "chase_e_knight_squads[1]", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("quest_apollo: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending():
            if idle_after([chase_a_squad, chase_b_squad, chase_c_phalanx_squad, chase_c_sniper_squad, chase_c_minotaur_squads[0], chase_c_minotaur_squads[1], chase_d_wizard_squad, chase_d_shadow_squad, chase_e_psion_squads[0], chase_e_psion_squads[1], chase_e_knight_squads[0], chase_e_knight_squads[1]], []) > 0:
                cw_0.give_up("chase_a_squad", chase_a_squad, false)
                cw_1.give_up("chase_b_squad", chase_b_squad, false)
                cw_2.give_up("chase_c_phalanx_squad", chase_c_phalanx_squad, false)
                cw_3.give_up("chase_c_sniper_squad", chase_c_sniper_squad, false)
                cw_4.give_up("chase_c_minotaur_squads[0]", chase_c_minotaur_squads[0], true)
                cw_5.give_up("chase_c_minotaur_squads[1]", chase_c_minotaur_squads[1], true)
                cw_6.give_up("chase_d_wizard_squad", chase_d_wizard_squad, true)
                cw_7.give_up("chase_d_shadow_squad", chase_d_shadow_squad, true)
                cw_8.give_up("chase_e_psion_squads[0]", chase_e_psion_squads[0], false)
                cw_9.give_up("chase_e_psion_squads[1]", chase_e_psion_squads[1], false)
                cw_10.give_up("chase_e_knight_squads[0]", chase_e_knight_squads[0], true)
                cw_11.give_up("chase_e_knight_squads[1]", chase_e_knight_squads[1], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == chase_c_minotaur_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == chase_c_minotaur_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == chase_d_wizard_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == chase_d_shadow_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == chase_e_knight_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == chase_e_knight_squads[1]:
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
    if sq == chase_a_squad:
        return cw_0.still_for()
    if sq == chase_b_squad:
        return cw_1.still_for()
    if sq == chase_c_phalanx_squad:
        return cw_2.still_for()
    if sq == chase_c_sniper_squad:
        return cw_3.still_for()
    if sq == chase_c_minotaur_squads[0]:
        return cw_4.still_for()
    if sq == chase_c_minotaur_squads[1]:
        return cw_5.still_for()
    if sq == chase_d_wizard_squad:
        return cw_6.still_for()
    if sq == chase_d_shadow_squad:
        return cw_7.still_for()
    if sq == chase_e_psion_squads[0]:
        return cw_8.still_for()
    if sq == chase_e_psion_squads[1]:
        return cw_9.still_for()
    if sq == chase_e_knight_squads[0]:
        return cw_10.still_for()
    if sq == chase_e_knight_squads[1]:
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

def begin_chase():
    sc_chase.wake()

script sc_chase():
    place_squads([shade_squad], [])
    place_squads([chase_a_squad], [])
    sleep_until(squads_dead([chase_a_squad], []))
    place_squads([chase_b_squad], [])
    sleep_until(squads_dead([chase_b_squad], []))
    place_squads([chase_c_phalanx_squad, chase_c_sniper_squad], [chase_c_minotaur_squads])
    sleep_until(squads_dead([chase_c_phalanx_squad, chase_c_sniper_squad], [chase_c_minotaur_squads]))
    place_squads([chase_d_wizard_squad, chase_d_shadow_squad], [])
    sleep_until(squads_dead([chase_d_wizard_squad, chase_d_shadow_squad], []))
    place_squads([], [chase_e_psion_squads, chase_e_knight_squads])
    sleep_until(squads_dead([], [chase_e_psion_squads, chase_e_knight_squads]))
    chase_done = true

def chase_cleared():
    return chase_done

# Every player of the party has been here (with one player: it has been here).
def passed():
    return shade_squad.area_passed()
