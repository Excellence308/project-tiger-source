# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mars_portal_1_com01\mars_portal_1_com01\enc_atrium_portal1_com01.es
#
# The atrium: the encounter of phase00 to phase03, in the bundle enc_atrium_portal1_com01.
# Four office squads, two gates each with Cabal squads and a mini-boss (a psion
# major with two helper squads), the lower and upper atrium squads, two doors the party
# hacks (pf_io_door1 and pf_io_door2) and the atrium's trigger. Authored from the
# row names; which squads belong to which kill objective, and the order inside it,
# are ours. Not written: the scenery doors (o_dummy_*, nine), the Cabal drop path (cps),
# the AI objectives, the squad groups (the rows list no children), the firing areas
# and the kill volume.

@activity_bundle("enc_atrium_portal1_com01")
mars_portal_1_com01_interact pf_io_door1
mars_portal_1_com01_interact pf_io_door2
bool first_done = false
bool second_done = false
squad sq_office_cabal01
squad sq_office_cabal02
squad sq_office_cabal03
squad sq_office_cabal04
squad sq_gate01_cabal01a
squad sq_gate01_cabal01b
squad sq_gate01_cabal02
squad sq_gate01_cabal03a
squad sq_gate01_cabal03b
squad sq_gate01_miniboss
squad sq_gate01_miniboss_helper01
squad sq_gate01_miniboss_helper02
squad sq_atriumlower_cabal01a
squad sq_atriumlower_cabal01b
squad sq_atriumlower_cabal02a
squad sq_atriumlower_cabal02b
squad sq_atriumupper_cabal01
squad sq_atriumupper_cabal02
squad sq_gate02_cabal01
squad sq_gate02_cabal02a
squad sq_gate02_cabal02b
squad sq_gate02_cabal03
squad sq_gate02_cabal04
squad sq_gate02_miniboss
squad sq_gate02_miniboss_helper01
squad sq_gate02_miniboss_helper02
squad sq_office_intro_faction_fight_taken
squad sq_office_intro_faction_fight_cabal
squad sq_office_intro_named_major
squad sq_office_post_faction_fight_taken
squad sq_office_gate_rusher_taken_1
squad sq_office_gate_rusher_taken_2
squad sq_office_gate_mini_boss_taken
squad sq_atrium_door_blocker_taken
squad sq_atrium_snipers_taken
squad sq_atrium_intro_cabal
squad sq_atrium_upstairs_guards_taken_1
squad sq_atrium_upstairs_guards_taken_2
squad sq_atrium_upstairs_fodder_taken
squad sq_atrium_upstairs_rusher_taken_1
squad sq_atrium_upstairs_rusher_taken_2
squad sq_atrium_downstairs_snipers_taken
squad sq_atrium_named_major
squad sq_atrium_downstairs_rusher_taken_1
squad sq_atrium_downstairs_rusher_taken_2
squad sq_atrium_upstairs_snipers_taken
squad sq_atrium_miniboss_taken
static_array<squad, 2> sq_atrium_miniboss_support_taken
squad sq_atrium_turret_vex
bool turrets_done = false
mars_portal_1_com01_squadwait cw_0
mars_portal_1_com01_squadwait cw_1
mars_portal_1_com01_squadwait cw_2
mars_portal_1_com01_squadwait cw_3
mars_portal_1_com01_squadwait cw_4
mars_portal_1_com01_squadwait cw_5
mars_portal_1_com01_squadwait cw_6
mars_portal_1_com01_squadwait cw_8
mars_portal_1_com01_squadwait cw_9
mars_portal_1_com01_squadwait cw_10
mars_portal_1_com01_squadwait cw_12
mars_portal_1_com01_squadwait cw_13
mars_portal_1_com01_squadwait cw_14
mars_portal_1_com01_squadwait cw_15
mars_portal_1_com01_squadwait cw_16
mars_portal_1_com01_squadwait cw_17
mars_portal_1_com01_squadwait cw_18
mars_portal_1_com01_squadwait cw_19
mars_portal_1_com01_squadwait cw_20
mars_portal_1_com01_squadwait cw_21
mars_portal_1_com01_squadwait cw_22
mars_portal_1_com01_squadwait cw_23
mars_portal_1_com01_squadwait cw_24
mars_portal_1_com01_squadwait cw_25
mars_portal_1_com01_squadwait cw_26
mars_portal_1_com01_squadwait cw_27
mars_portal_1_com01_squadwait cw_28
mars_portal_1_com01_squadwait cw_29
mars_portal_1_com01_squadwait cw_30
mars_portal_1_com01_squadwait cw_31
mars_portal_1_com01_squadwait cw_32
mars_portal_1_com01_squadwait cw_33
mars_portal_1_com01_squadwait cw_34
mars_portal_1_com01_squadwait cw_35
mars_portal_1_com01_squadwait cw_36
mars_portal_1_com01_squadwait cw_37
mars_portal_1_com01_squadwait cw_38
mars_portal_1_com01_squadwait cw_40
mars_portal_1_com01_squadwait cw_42
mars_portal_1_com01_squadwait cw_43
mars_portal_1_com01_squadwait cw_45
mars_portal_1_com01_squadwait cw_46
mars_portal_1_com01_squadwait cw_47
mars_portal_1_com01_squadwait cw_48
mars_portal_1_com01_squadwait cw_49

# The wait on a squad (ours, see mars_portal_1_com01_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
object o_dummy_dn_ele_door_nw
object o_dummy_dn_ele_door_se
object o_dummy_door_atrium_to_dt_portal
object o_dummy_up_ele_door_sw
object o_dummy_door1
object o_dummy_door2
encounter_handle bundle_66ee139c  # recorded sequences
def carry_mark(sq):
    if sq == sq_office_intro_faction_fight_taken:
        cw_0.mark()
    if sq == sq_office_intro_faction_fight_cabal:
        cw_1.mark()
    if sq == sq_office_intro_named_major:
        cw_2.mark()
    if sq == sq_office_cabal01:
        cw_3.mark()
    if sq == sq_office_cabal02:
        cw_4.mark()
    if sq == sq_office_cabal03:
        cw_5.mark()
    if sq == sq_office_cabal04:
        cw_6.mark()
    if sq == sq_gate01_cabal01b:
        cw_8.mark()
    if sq == sq_gate01_cabal02:
        cw_9.mark()
    if sq == sq_gate01_cabal03a:
        cw_10.mark()
    if sq == sq_gate01_miniboss:
        cw_12.mark()
    if sq == sq_gate01_miniboss_helper01:
        cw_13.mark()
    if sq == sq_gate01_miniboss_helper02:
        cw_14.mark()
    if sq == sq_office_post_faction_fight_taken:
        cw_15.mark()
    if sq == sq_office_gate_rusher_taken_1:
        cw_16.mark()
    if sq == sq_office_gate_rusher_taken_2:
        cw_17.mark()
    if sq == sq_office_gate_mini_boss_taken:
        cw_18.mark()
    if sq == sq_atriumlower_cabal01a:
        cw_19.mark()
    if sq == sq_atriumlower_cabal01b:
        cw_20.mark()
    if sq == sq_atrium_intro_cabal:
        cw_21.mark()
    if sq == sq_atrium_snipers_taken:
        cw_22.mark()
    if sq == sq_atrium_door_blocker_taken:
        cw_23.mark()
    if sq == sq_atrium_downstairs_snipers_taken:
        cw_24.mark()
    if sq == sq_atrium_downstairs_rusher_taken_1:
        cw_25.mark()
    if sq == sq_atrium_downstairs_rusher_taken_2:
        cw_26.mark()
    if sq == sq_atriumlower_cabal02a:
        cw_27.mark()
    if sq == sq_atriumlower_cabal02b:
        cw_28.mark()
    if sq == sq_atriumupper_cabal01:
        cw_29.mark()
    if sq == sq_atriumupper_cabal02:
        cw_30.mark()
    if sq == sq_atrium_upstairs_guards_taken_1:
        cw_31.mark()
    if sq == sq_atrium_upstairs_guards_taken_2:
        cw_32.mark()
    if sq == sq_atrium_upstairs_fodder_taken:
        cw_33.mark()
    if sq == sq_atrium_upstairs_rusher_taken_1:
        cw_34.mark()
    if sq == sq_atrium_upstairs_rusher_taken_2:
        cw_35.mark()
    if sq == sq_atrium_upstairs_snipers_taken:
        cw_36.mark()
    if sq == sq_gate02_cabal01:
        cw_37.mark()
    if sq == sq_gate02_cabal02a:
        cw_38.mark()
    if sq == sq_gate02_cabal03:
        cw_40.mark()
    if sq == sq_gate02_miniboss:
        cw_42.mark()
    if sq == sq_gate02_miniboss_helper01:
        cw_43.mark()
    if sq == sq_atrium_named_major:
        cw_45.mark()
    if sq == sq_atrium_miniboss_taken:
        cw_46.mark()
    if sq == sq_atrium_miniboss_support_taken[0]:
        cw_47.mark()
    if sq == sq_atrium_miniboss_support_taken[1]:
        cw_48.mark()
    if sq == sq_atrium_turret_vex:
        cw_49.mark()
    pass

def squad_gone(sq):
    if sq == sq_office_intro_faction_fight_taken:
        return cw_0.gone(sq_office_intro_faction_fight_taken, "sq_office_intro_faction_fight_taken", false, "")
    if sq == sq_office_intro_faction_fight_cabal:
        return cw_1.gone(sq_office_intro_faction_fight_cabal, "sq_office_intro_faction_fight_cabal", false, "")
    if sq == sq_office_intro_named_major:
        return cw_2.gone(sq_office_intro_named_major, "sq_office_intro_named_major", false, "")
    if sq == sq_office_cabal01:
        return cw_3.gone(sq_office_cabal01, "sq_office_cabal01", false, "")
    if sq == sq_office_cabal02:
        return cw_4.gone(sq_office_cabal02, "sq_office_cabal02", false, "")
    if sq == sq_office_cabal03:
        return cw_5.gone(sq_office_cabal03, "sq_office_cabal03", false, "")
    if sq == sq_office_cabal04:
        return cw_6.gone(sq_office_cabal04, "sq_office_cabal04", false, "")
    if sq == sq_gate01_cabal01b:
        return cw_8.gone(sq_gate01_cabal01b, "sq_gate01_cabal01b", false, "")
    if sq == sq_gate01_cabal02:
        return cw_9.gone(sq_gate01_cabal02, "sq_gate01_cabal02", false, "")
    if sq == sq_gate01_cabal03a:
        return cw_10.gone(sq_gate01_cabal03a, "sq_gate01_cabal03a", false, "")
    if sq == sq_gate01_miniboss:
        return cw_12.gone(sq_gate01_miniboss, "sq_gate01_miniboss", true, "a boss")
    if sq == sq_gate01_miniboss_helper01:
        return cw_13.gone(sq_gate01_miniboss_helper01, "sq_gate01_miniboss_helper01", false, "")
    if sq == sq_gate01_miniboss_helper02:
        return cw_14.gone(sq_gate01_miniboss_helper02, "sq_gate01_miniboss_helper02", false, "")
    if sq == sq_office_post_faction_fight_taken:
        return cw_15.gone(sq_office_post_faction_fight_taken, "sq_office_post_faction_fight_taken", false, "")
    if sq == sq_office_gate_rusher_taken_1:
        return cw_16.gone(sq_office_gate_rusher_taken_1, "sq_office_gate_rusher_taken_1", false, "")
    if sq == sq_office_gate_rusher_taken_2:
        return cw_17.gone(sq_office_gate_rusher_taken_2, "sq_office_gate_rusher_taken_2", false, "")
    if sq == sq_office_gate_mini_boss_taken:
        return cw_18.gone(sq_office_gate_mini_boss_taken, "sq_office_gate_mini_boss_taken", false, "")
    if sq == sq_atriumlower_cabal01a:
        return cw_19.gone(sq_atriumlower_cabal01a, "sq_atriumlower_cabal01a", false, "")
    if sq == sq_atriumlower_cabal01b:
        return cw_20.gone(sq_atriumlower_cabal01b, "sq_atriumlower_cabal01b", false, "")
    if sq == sq_atrium_intro_cabal:
        return cw_21.gone(sq_atrium_intro_cabal, "sq_atrium_intro_cabal", false, "")
    if sq == sq_atrium_snipers_taken:
        return cw_22.gone(sq_atrium_snipers_taken, "sq_atrium_snipers_taken", false, "")
    if sq == sq_atrium_door_blocker_taken:
        return cw_23.gone(sq_atrium_door_blocker_taken, "sq_atrium_door_blocker_taken", false, "")
    if sq == sq_atrium_downstairs_snipers_taken:
        return cw_24.gone(sq_atrium_downstairs_snipers_taken, "sq_atrium_downstairs_snipers_taken", false, "")
    if sq == sq_atrium_downstairs_rusher_taken_1:
        return cw_25.gone(sq_atrium_downstairs_rusher_taken_1, "sq_atrium_downstairs_rusher_taken_1", false, "")
    if sq == sq_atrium_downstairs_rusher_taken_2:
        return cw_26.gone(sq_atrium_downstairs_rusher_taken_2, "sq_atrium_downstairs_rusher_taken_2", false, "")
    if sq == sq_atriumlower_cabal02a:
        return cw_27.gone(sq_atriumlower_cabal02a, "sq_atriumlower_cabal02a", false, "")
    if sq == sq_atriumlower_cabal02b:
        return cw_28.gone(sq_atriumlower_cabal02b, "sq_atriumlower_cabal02b", false, "")
    if sq == sq_atriumupper_cabal01:
        return cw_29.gone(sq_atriumupper_cabal01, "sq_atriumupper_cabal01", false, "")
    if sq == sq_atriumupper_cabal02:
        return cw_30.gone(sq_atriumupper_cabal02, "sq_atriumupper_cabal02", false, "")
    if sq == sq_atrium_upstairs_guards_taken_1:
        return cw_31.gone(sq_atrium_upstairs_guards_taken_1, "sq_atrium_upstairs_guards_taken_1", false, "")
    if sq == sq_atrium_upstairs_guards_taken_2:
        return cw_32.gone(sq_atrium_upstairs_guards_taken_2, "sq_atrium_upstairs_guards_taken_2", false, "")
    if sq == sq_atrium_upstairs_fodder_taken:
        return cw_33.gone(sq_atrium_upstairs_fodder_taken, "sq_atrium_upstairs_fodder_taken", false, "")
    if sq == sq_atrium_upstairs_rusher_taken_1:
        return cw_34.gone(sq_atrium_upstairs_rusher_taken_1, "sq_atrium_upstairs_rusher_taken_1", false, "")
    if sq == sq_atrium_upstairs_rusher_taken_2:
        return cw_35.gone(sq_atrium_upstairs_rusher_taken_2, "sq_atrium_upstairs_rusher_taken_2", false, "")
    if sq == sq_atrium_upstairs_snipers_taken:
        return cw_36.gone(sq_atrium_upstairs_snipers_taken, "sq_atrium_upstairs_snipers_taken", false, "")
    if sq == sq_gate02_cabal01:
        return cw_37.gone(sq_gate02_cabal01, "sq_gate02_cabal01", false, "")
    if sq == sq_gate02_cabal02a:
        return cw_38.gone(sq_gate02_cabal02a, "sq_gate02_cabal02a", false, "")
    if sq == sq_gate02_cabal03:
        return cw_40.gone(sq_gate02_cabal03, "sq_gate02_cabal03", false, "")
    if sq == sq_gate02_miniboss:
        return cw_42.gone(sq_gate02_miniboss, "sq_gate02_miniboss", true, "a boss")
    if sq == sq_gate02_miniboss_helper01:
        return cw_43.gone(sq_gate02_miniboss_helper01, "sq_gate02_miniboss_helper01", false, "")
    if sq == sq_atrium_named_major:
        return cw_45.gone(sq_atrium_named_major, "sq_atrium_named_major", false, "")
    if sq == sq_atrium_miniboss_taken:
        return cw_46.gone(sq_atrium_miniboss_taken, "sq_atrium_miniboss_taken", false, "")
    if sq == sq_atrium_miniboss_support_taken[0]:
        return cw_47.gone(sq_atrium_miniboss_support_taken[0], "sq_atrium_miniboss_support_taken[0]", false, "")
    if sq == sq_atrium_miniboss_support_taken[1]:
        return cw_48.gone(sq_atrium_miniboss_support_taken[1], "sq_atrium_miniboss_support_taken[1]", false, "")
    if sq == sq_atrium_turret_vex:
        return cw_49.gone(sq_atrium_turret_vex, "sq_atrium_turret_vex", false, "")
    return sq.alive_count() == 0

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_office_intro_faction_fight_taken:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_office_intro_faction_fight_cabal:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_office_intro_named_major:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_gate01_cabal01b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_gate01_miniboss:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_gate01_miniboss_helper01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_gate01_miniboss_helper02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_office_gate_rusher_taken_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_office_gate_rusher_taken_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_atriumlower_cabal01a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_atrium_door_blocker_taken:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_atriumlower_cabal02b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_atrium_upstairs_guards_taken_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_atrium_upstairs_fodder_taken:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_atrium_upstairs_rusher_taken_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_atrium_upstairs_rusher_taken_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_gate02_miniboss:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_gate02_miniboss_helper01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_atrium_miniboss_support_taken[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_atrium_miniboss_support_taken[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_atrium_turret_vex:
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
    if sq == sq_office_intro_faction_fight_taken:
        return cw_0.still_for()
    if sq == sq_office_intro_faction_fight_cabal:
        return cw_1.still_for()
    if sq == sq_office_intro_named_major:
        return cw_2.still_for()
    if sq == sq_office_cabal01:
        return cw_3.still_for()
    if sq == sq_office_cabal02:
        return cw_4.still_for()
    if sq == sq_office_cabal03:
        return cw_5.still_for()
    if sq == sq_office_cabal04:
        return cw_6.still_for()
    if sq == sq_gate01_cabal01b:
        return cw_8.still_for()
    if sq == sq_gate01_cabal02:
        return cw_9.still_for()
    if sq == sq_gate01_cabal03a:
        return cw_10.still_for()
    if sq == sq_gate01_miniboss:
        return cw_12.still_for()
    if sq == sq_gate01_miniboss_helper01:
        return cw_13.still_for()
    if sq == sq_gate01_miniboss_helper02:
        return cw_14.still_for()
    if sq == sq_office_post_faction_fight_taken:
        return cw_15.still_for()
    if sq == sq_office_gate_rusher_taken_1:
        return cw_16.still_for()
    if sq == sq_office_gate_rusher_taken_2:
        return cw_17.still_for()
    if sq == sq_office_gate_mini_boss_taken:
        return cw_18.still_for()
    if sq == sq_atriumlower_cabal01a:
        return cw_19.still_for()
    if sq == sq_atriumlower_cabal01b:
        return cw_20.still_for()
    if sq == sq_atrium_intro_cabal:
        return cw_21.still_for()
    if sq == sq_atrium_snipers_taken:
        return cw_22.still_for()
    if sq == sq_atrium_door_blocker_taken:
        return cw_23.still_for()
    if sq == sq_atrium_downstairs_snipers_taken:
        return cw_24.still_for()
    if sq == sq_atrium_downstairs_rusher_taken_1:
        return cw_25.still_for()
    if sq == sq_atrium_downstairs_rusher_taken_2:
        return cw_26.still_for()
    if sq == sq_atriumlower_cabal02a:
        return cw_27.still_for()
    if sq == sq_atriumlower_cabal02b:
        return cw_28.still_for()
    if sq == sq_atriumupper_cabal01:
        return cw_29.still_for()
    if sq == sq_atriumupper_cabal02:
        return cw_30.still_for()
    if sq == sq_atrium_upstairs_guards_taken_1:
        return cw_31.still_for()
    if sq == sq_atrium_upstairs_guards_taken_2:
        return cw_32.still_for()
    if sq == sq_atrium_upstairs_fodder_taken:
        return cw_33.still_for()
    if sq == sq_atrium_upstairs_rusher_taken_1:
        return cw_34.still_for()
    if sq == sq_atrium_upstairs_rusher_taken_2:
        return cw_35.still_for()
    if sq == sq_atrium_upstairs_snipers_taken:
        return cw_36.still_for()
    if sq == sq_gate02_cabal01:
        return cw_37.still_for()
    if sq == sq_gate02_cabal02a:
        return cw_38.still_for()
    if sq == sq_gate02_cabal03:
        return cw_40.still_for()
    if sq == sq_gate02_miniboss:
        return cw_42.still_for()
    if sq == sq_gate02_miniboss_helper01:
        return cw_43.still_for()
    if sq == sq_atrium_named_major:
        return cw_45.still_for()
    if sq == sq_atrium_miniboss_taken:
        return cw_46.still_for()
    if sq == sq_atrium_miniboss_support_taken[0]:
        return cw_47.still_for()
    if sq == sq_atrium_miniboss_support_taken[1]:
        return cw_48.still_for()
    if sq == sq_atrium_turret_vex:
        return cw_49.still_for()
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

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_office_intro_faction_fight_taken, "sq_office_intro_faction_fight_taken", false, "") or held
        held = cw_1.observe(sq_office_intro_faction_fight_cabal, "sq_office_intro_faction_fight_cabal", false, "") or held
        held = cw_2.observe(sq_office_intro_named_major, "sq_office_intro_named_major", false, "") or held
        held = cw_3.observe(sq_office_cabal01, "sq_office_cabal01", false, "") or held
        held = cw_4.observe(sq_office_cabal02, "sq_office_cabal02", false, "") or held
        held = cw_5.observe(sq_office_cabal03, "sq_office_cabal03", false, "") or held
        held = cw_6.observe(sq_office_cabal04, "sq_office_cabal04", false, "") or held
        held = cw_8.observe(sq_gate01_cabal01b, "sq_gate01_cabal01b", false, "") or held
        held = cw_9.observe(sq_gate01_cabal02, "sq_gate01_cabal02", false, "") or held
        held = cw_10.observe(sq_gate01_cabal03a, "sq_gate01_cabal03a", false, "") or held
        held = cw_12.observe(sq_gate01_miniboss, "sq_gate01_miniboss", true, "a boss") or held
        held = cw_13.observe(sq_gate01_miniboss_helper01, "sq_gate01_miniboss_helper01", false, "") or held
        held = cw_14.observe(sq_gate01_miniboss_helper02, "sq_gate01_miniboss_helper02", false, "") or held
        held = cw_15.observe(sq_office_post_faction_fight_taken, "sq_office_post_faction_fight_taken", false, "") or held
        held = cw_16.observe(sq_office_gate_rusher_taken_1, "sq_office_gate_rusher_taken_1", false, "") or held
        held = cw_17.observe(sq_office_gate_rusher_taken_2, "sq_office_gate_rusher_taken_2", false, "") or held
        held = cw_18.observe(sq_office_gate_mini_boss_taken, "sq_office_gate_mini_boss_taken", false, "") or held
        held = cw_19.observe(sq_atriumlower_cabal01a, "sq_atriumlower_cabal01a", false, "") or held
        held = cw_20.observe(sq_atriumlower_cabal01b, "sq_atriumlower_cabal01b", false, "") or held
        held = cw_21.observe(sq_atrium_intro_cabal, "sq_atrium_intro_cabal", false, "") or held
        held = cw_22.observe(sq_atrium_snipers_taken, "sq_atrium_snipers_taken", false, "") or held
        held = cw_23.observe(sq_atrium_door_blocker_taken, "sq_atrium_door_blocker_taken", false, "") or held
        held = cw_24.observe(sq_atrium_downstairs_snipers_taken, "sq_atrium_downstairs_snipers_taken", false, "") or held
        held = cw_25.observe(sq_atrium_downstairs_rusher_taken_1, "sq_atrium_downstairs_rusher_taken_1", false, "") or held
        held = cw_26.observe(sq_atrium_downstairs_rusher_taken_2, "sq_atrium_downstairs_rusher_taken_2", false, "") or held
        held = cw_27.observe(sq_atriumlower_cabal02a, "sq_atriumlower_cabal02a", false, "") or held
        held = cw_28.observe(sq_atriumlower_cabal02b, "sq_atriumlower_cabal02b", false, "") or held
        held = cw_29.observe(sq_atriumupper_cabal01, "sq_atriumupper_cabal01", false, "") or held
        held = cw_30.observe(sq_atriumupper_cabal02, "sq_atriumupper_cabal02", false, "") or held
        held = cw_31.observe(sq_atrium_upstairs_guards_taken_1, "sq_atrium_upstairs_guards_taken_1", false, "") or held
        held = cw_32.observe(sq_atrium_upstairs_guards_taken_2, "sq_atrium_upstairs_guards_taken_2", false, "") or held
        held = cw_33.observe(sq_atrium_upstairs_fodder_taken, "sq_atrium_upstairs_fodder_taken", false, "") or held
        held = cw_34.observe(sq_atrium_upstairs_rusher_taken_1, "sq_atrium_upstairs_rusher_taken_1", false, "") or held
        held = cw_35.observe(sq_atrium_upstairs_rusher_taken_2, "sq_atrium_upstairs_rusher_taken_2", false, "") or held
        held = cw_36.observe(sq_atrium_upstairs_snipers_taken, "sq_atrium_upstairs_snipers_taken", false, "") or held
        held = cw_37.observe(sq_gate02_cabal01, "sq_gate02_cabal01", false, "") or held
        held = cw_38.observe(sq_gate02_cabal02a, "sq_gate02_cabal02a", false, "") or held
        held = cw_40.observe(sq_gate02_cabal03, "sq_gate02_cabal03", false, "") or held
        held = cw_42.observe(sq_gate02_miniboss, "sq_gate02_miniboss", true, "a boss") or held
        held = cw_43.observe(sq_gate02_miniboss_helper01, "sq_gate02_miniboss_helper01", false, "") or held
        held = cw_45.observe(sq_atrium_named_major, "sq_atrium_named_major", false, "") or held
        held = cw_46.observe(sq_atrium_miniboss_taken, "sq_atrium_miniboss_taken", false, "") or held
        held = cw_47.observe(sq_atrium_miniboss_support_taken[0], "sq_atrium_miniboss_support_taken[0]", false, "") or held
        held = cw_48.observe(sq_atrium_miniboss_support_taken[1], "sq_atrium_miniboss_support_taken[1]", false, "") or held
        held = cw_49.observe(sq_atrium_turret_vex, "sq_atrium_turret_vex", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mars_portal_1_com01: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_32.pending() or cw_33.pending() or cw_34.pending() or cw_35.pending() or cw_36.pending() or cw_37.pending() or cw_38.pending() or cw_40.pending() or cw_43.pending() or cw_47.pending() or cw_48.pending() or cw_49.pending():
            if idle_after([sq_office_intro_faction_fight_taken, sq_office_intro_faction_fight_cabal, sq_office_intro_named_major, sq_office_cabal01, sq_office_cabal02, sq_office_cabal03, sq_office_cabal04, sq_gate01_cabal01b, sq_gate01_cabal02, sq_gate01_cabal03a, sq_gate01_miniboss, sq_gate01_miniboss_helper01, sq_gate01_miniboss_helper02, sq_office_post_faction_fight_taken, sq_office_gate_rusher_taken_1, sq_office_gate_rusher_taken_2, sq_office_gate_mini_boss_taken, sq_atriumlower_cabal01a, sq_atriumlower_cabal01b, sq_atrium_intro_cabal, sq_atrium_snipers_taken, sq_atrium_door_blocker_taken, sq_atrium_downstairs_snipers_taken, sq_atrium_downstairs_rusher_taken_1, sq_atrium_downstairs_rusher_taken_2, sq_atriumlower_cabal02a, sq_atriumlower_cabal02b, sq_atriumupper_cabal01, sq_atriumupper_cabal02, sq_atrium_upstairs_guards_taken_1, sq_atrium_upstairs_guards_taken_2, sq_atrium_upstairs_fodder_taken, sq_atrium_upstairs_rusher_taken_1, sq_atrium_upstairs_rusher_taken_2, sq_atrium_upstairs_snipers_taken, sq_gate02_cabal01, sq_gate02_cabal02a, sq_gate02_cabal03, sq_gate02_miniboss, sq_gate02_miniboss_helper01, sq_atrium_named_major, sq_atrium_miniboss_taken, sq_atrium_miniboss_support_taken[0], sq_atrium_miniboss_support_taken[1], sq_atrium_turret_vex], []) > 0:
                cw_0.give_up("sq_office_intro_faction_fight_taken", sq_office_intro_faction_fight_taken, true)
                cw_1.give_up("sq_office_intro_faction_fight_cabal", sq_office_intro_faction_fight_cabal, true)
                cw_2.give_up("sq_office_intro_named_major", sq_office_intro_named_major, true)
                cw_3.give_up("sq_office_cabal01", sq_office_cabal01, false)
                cw_4.give_up("sq_office_cabal02", sq_office_cabal02, false)
                cw_5.give_up("sq_office_cabal03", sq_office_cabal03, false)
                cw_6.give_up("sq_office_cabal04", sq_office_cabal04, false)
                cw_8.give_up("sq_gate01_cabal01b", sq_gate01_cabal01b, true)
                cw_9.give_up("sq_gate01_cabal02", sq_gate01_cabal02, false)
                cw_10.give_up("sq_gate01_cabal03a", sq_gate01_cabal03a, false)
                cw_13.give_up("sq_gate01_miniboss_helper01", sq_gate01_miniboss_helper01, true)
                cw_14.give_up("sq_gate01_miniboss_helper02", sq_gate01_miniboss_helper02, true)
                cw_15.give_up("sq_office_post_faction_fight_taken", sq_office_post_faction_fight_taken, false)
                cw_16.give_up("sq_office_gate_rusher_taken_1", sq_office_gate_rusher_taken_1, true)
                cw_17.give_up("sq_office_gate_rusher_taken_2", sq_office_gate_rusher_taken_2, true)
                cw_19.give_up("sq_atriumlower_cabal01a", sq_atriumlower_cabal01a, true)
                cw_20.give_up("sq_atriumlower_cabal01b", sq_atriumlower_cabal01b, false)
                cw_21.give_up("sq_atrium_intro_cabal", sq_atrium_intro_cabal, false)
                cw_22.give_up("sq_atrium_snipers_taken", sq_atrium_snipers_taken, false)
                cw_23.give_up("sq_atrium_door_blocker_taken", sq_atrium_door_blocker_taken, true)
                cw_24.give_up("sq_atrium_downstairs_snipers_taken", sq_atrium_downstairs_snipers_taken, false)
                cw_25.give_up("sq_atrium_downstairs_rusher_taken_1", sq_atrium_downstairs_rusher_taken_1, false)
                cw_26.give_up("sq_atrium_downstairs_rusher_taken_2", sq_atrium_downstairs_rusher_taken_2, false)
                cw_27.give_up("sq_atriumlower_cabal02a", sq_atriumlower_cabal02a, false)
                cw_28.give_up("sq_atriumlower_cabal02b", sq_atriumlower_cabal02b, true)
                cw_29.give_up("sq_atriumupper_cabal01", sq_atriumupper_cabal01, false)
                cw_30.give_up("sq_atriumupper_cabal02", sq_atriumupper_cabal02, false)
                cw_31.give_up("sq_atrium_upstairs_guards_taken_1", sq_atrium_upstairs_guards_taken_1, false)
                cw_32.give_up("sq_atrium_upstairs_guards_taken_2", sq_atrium_upstairs_guards_taken_2, true)
                cw_33.give_up("sq_atrium_upstairs_fodder_taken", sq_atrium_upstairs_fodder_taken, true)
                cw_34.give_up("sq_atrium_upstairs_rusher_taken_1", sq_atrium_upstairs_rusher_taken_1, true)
                cw_35.give_up("sq_atrium_upstairs_rusher_taken_2", sq_atrium_upstairs_rusher_taken_2, true)
                cw_36.give_up("sq_atrium_upstairs_snipers_taken", sq_atrium_upstairs_snipers_taken, false)
                cw_37.give_up("sq_gate02_cabal01", sq_gate02_cabal01, false)
                cw_38.give_up("sq_gate02_cabal02a", sq_gate02_cabal02a, false)
                cw_40.give_up("sq_gate02_cabal03", sq_gate02_cabal03, false)
                cw_43.give_up("sq_gate02_miniboss_helper01", sq_gate02_miniboss_helper01, true)
                cw_47.give_up("sq_atrium_miniboss_support_taken[0]", sq_atrium_miniboss_support_taken[0], true)
                cw_48.give_up("sq_atrium_miniboss_support_taken[1]", sq_atrium_miniboss_support_taken[1], true)
                cw_49.give_up("sq_atrium_turret_vex", sq_atrium_turret_vex, true)

def place_group(squads):
    for sq in squads:
        carry_mark(sq)
        sq.place()

def group_dead(squads):
    ok = true
    for sq in squads:
        if not squad_gone(sq):
            ok = false
    return ok

# Place a group and wait for it to be dead.
def fight(squads):
    place_group(squads)
    sleep_until(group_dead(squads))

def begin_first():
    sc_first.wake()

# The office, then the first gate and its mini-boss, then the first lower squads.
script sc_first():
    fight([sq_office_intro_faction_fight_taken, sq_office_intro_faction_fight_cabal, sq_office_intro_named_major])
    fight([sq_office_cabal01, sq_office_cabal02])
    fight([sq_office_cabal03, sq_office_cabal04])
    place_group([sq_gate01_cabal01b, sq_gate01_cabal02])
    place_group([sq_gate01_cabal03a])
    sleep_until(group_dead([sq_gate01_cabal01b, sq_gate01_cabal02]))
    place_group([sq_gate01_miniboss, sq_gate01_miniboss_helper01, sq_gate01_miniboss_helper02])
    sleep_until(group_dead([sq_gate01_cabal03a, sq_gate01_miniboss, sq_gate01_miniboss_helper01, sq_gate01_miniboss_helper02]))
    fight([sq_office_post_faction_fight_taken, sq_office_gate_rusher_taken_1, sq_office_gate_rusher_taken_2, sq_office_gate_mini_boss_taken])
    fight([sq_atriumlower_cabal01a, sq_atriumlower_cabal01b])
    first_done = true

def first_cleared():
    return first_done

def arm_door1():
    pf_io_door1.arm()

def door1_used():
    return pf_io_door1.used()

def disarm_door1():
    pf_io_door1.disarm()

# the Ghost's scan: a part position at the use and 1 when it is done (recordings of the original)
def scan_door1():
    if pf_io_door1.used():
        pf_io_door1._object.set_device_position(0.2)

def end_scan_door1():
    pf_io_door1._object.set_device_position(1)

def open_door1():
    pf_io_door1._object.delete_object()
    o_dummy_door1.set_device_position(1)
    o_dummy_door2.set_device_position(1)

def begin_second():
    sc_second.wake()

# The second lower pair, the upper atrium, then the second gate and its mini-boss.
script sc_second():
    fight([sq_atrium_intro_cabal, sq_atrium_snipers_taken, sq_atrium_door_blocker_taken])
    fight([sq_atrium_downstairs_snipers_taken, sq_atrium_downstairs_rusher_taken_1, sq_atrium_downstairs_rusher_taken_2])
    fight([sq_atriumlower_cabal02a, sq_atriumlower_cabal02b])
    fight([sq_atriumupper_cabal01, sq_atriumupper_cabal02])
    fight([sq_atrium_upstairs_guards_taken_1, sq_atrium_upstairs_guards_taken_2, sq_atrium_upstairs_fodder_taken, sq_atrium_upstairs_rusher_taken_1, sq_atrium_upstairs_rusher_taken_2, sq_atrium_upstairs_snipers_taken])
    place_group([sq_gate02_cabal01, sq_gate02_cabal02a])
    sleep_until_timeout(group_dead([sq_gate02_cabal01, sq_gate02_cabal02a]), 10)  # read from recordings of the original, one observation
    place_group([sq_gate02_cabal03])
    sleep_until(group_dead([sq_gate02_cabal01, sq_gate02_cabal02a]))
    place_group([sq_gate02_miniboss, sq_gate02_miniboss_helper01])
    sleep_until(group_dead([sq_gate02_cabal03, sq_gate02_miniboss, sq_gate02_miniboss_helper01]))
    fight([sq_atrium_named_major, sq_atrium_miniboss_taken, sq_atrium_miniboss_support_taken[0], sq_atrium_miniboss_support_taken[1]])
    second_done = true

def second_cleared():
    return second_done

def arm_door2():
    pf_io_door2.arm()

def door2_used():
    return pf_io_door2.used()

def disarm_door2():
    pf_io_door2.disarm()

# the Ghost's scan: a part position at the use and 1 when it is done (recordings of the original)
def scan_door2():
    if pf_io_door2.used():
        pf_io_door2._object.set_device_position(0.2)

def end_scan_door2():
    pf_io_door2._object.set_device_position(1)

def open_door2():
    pf_io_door2._object.delete_object()
    o_dummy_door2.set_device_position(0)  # recorded: back to 0 right after this console, as the party goes on

# The second kill objective's own extra (pf_atrium_kill_vex_turrets, a row the
# reworked phase03 adds): the Vex turret squad. Which squad its encounter binding
# (_squad) names is inferred from the squad's name.
def begin_turrets():
    sc_turrets.wake()

script sc_turrets():
    fight([sq_atrium_turret_vex])
    turrets_done = true

def turrets_cleared():
    return turrets_done

# recorded opening orders: the rows and that the original opens them are recorded; the moment (this start) is ours
def open_recorded_1():
    o_dummy_dn_ele_door_nw.create()
    o_dummy_dn_ele_door_nw.set_device_position(1)
    o_dummy_dn_ele_door_se.create()
    o_dummy_dn_ele_door_se.set_device_position(1)
    o_dummy_door_atrium_to_dt_portal.create()
    o_dummy_door_atrium_to_dt_portal.set_device_position(1)
    o_dummy_up_ele_door_sw.create()
    o_dummy_up_ele_door_sw.set_device_position(1)

# recorded: both stand at 0 until the first console and its fight are done (open_door1), then go to 1
def open_recorded_2():
    o_dummy_door1.create()
    o_dummy_door1.set_device_position(0)
    o_dummy_door2.create()
    o_dummy_door2.set_device_position(0)

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(sq_gate01_cabal01b.was_reported_alive())
    sleep(1)
    bundle_66ee139c.mss01_020_020_trigger._dialog_sequence.cue_start()

@startup()
script seq_cue_2():
    sleep_until(pf_io_door1.used())
    sleep(0.9)
    bundle_66ee139c.mss01_020_030_trigger._dialog_sequence.cue_start()

@startup()
script seq_cue_3():
    sleep_until(pf_io_door2.used())
    sleep(0.9)
    bundle_66ee139c.mss01_020_050_trigger._dialog_sequence.cue_start()

@startup()
script seq_cue_4():
    sleep_until(bundle_66ee139c.mss01_020_050_trigger._dialog_sequence.is_done())
    bundle_66ee139c.mss01_020_060_trigger._dialog_sequence.cue_start()

@startup()
script seq_cue_5():
    sleep_until(bundle_66ee139c.mss01_020_060_trigger._dialog_sequence.is_done())
    bundle_66ee139c.mss01_020_040_trigger._dialog_sequence.cue_start()
# end of recorded sequences
