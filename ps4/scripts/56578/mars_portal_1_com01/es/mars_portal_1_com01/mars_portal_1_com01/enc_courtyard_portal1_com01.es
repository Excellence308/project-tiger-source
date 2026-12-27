# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mars_portal_1_com01\mars_portal_1_com01\enc_courtyard_portal1_com01.es
#
# The courtyard: the encounter of phase06 to phase08, in the bundle
# enc_courtyard_portal1_com01. The courtyard Cabal, the fourth gate (Cabal, psions, four
# boss squads and three flayers, each with minions), a drop ship, four
# reinforcement squads, the psion AI the party destroys with its phase-in
# devices, and a door console the party uses (pf_io_door4). Authored from the row names
# (the flayers carry an arc, a thermal and a void member, and three minion squads
# each); which squads come with which objective, and the order, are ours. Not
# written: the drop ship's flight (its pilot and paths), the anti-camp squad and
# monitor, the music sequences, the AI objectives, the squad groups (the rows list
# no children) and the kill volumes.

@activity_bundle("enc_courtyard_portal1_com01")
mars_portal_1_com01_interact pf_io_door4
mars_portal_1_com01_target pf_destroy_psionai
bool preboss_done = false
bool courtyard_done = false
bool boss_done = false
squad sq_courtyard_cabal01a
squad sq_courtyard_cabal01b
squad sq_courtyard_cabal02
squad sq_gate04_cabal01
squad sq_gate04_cabal02
squad sq_gate04_psion03
squad sq_gate04_psion04
squad sq_gate04_ammo_psions
squad sq_dropship_cabal01
squad sq_reinf_cabal01
squad sq_reinf_cabal02
squad sq_reinf_cabal03
squad sq_reinf_cabal04
object o_psion_phase_in_device1
object o_psion_phase_in_device2
object o_psion_phase_in_device3
squad sq_gate04_boss01
squad sq_gate04_boss02
squad sq_gate04_boss03
squad sq_gate04_boss04
squad sq_gate04_flayer1
squad sq_gate04_flayer1_minions
squad sq_gate04_flayer1_minions_1
squad sq_gate04_flayer1_minions_2
squad sq_gate04_flayer2
squad sq_gate04_flayer2_minions
squad sq_gate04_flayer2_minions_1
squad sq_gate04_flayer2_minions_2
squad sq_gate04_flayer3
squad sq_gate04_flayer3_minions
squad sq_gate04_flayer3_minions_1
squad sq_gate04_flayer3_minions_2
squad sq_courtyard_faction_fight_taken
squad sq_courtyard_faction_fight_cabal
squad sq_courtyard_faction_fight_psions
squad sq_courtyard_taken_blockers
mars_portal_1_com01_squadwait cw_0
mars_portal_1_com01_squadwait cw_1
mars_portal_1_com01_squadwait cw_2
mars_portal_1_com01_squadwait cw_3
mars_portal_1_com01_squadwait cw_4
mars_portal_1_com01_squadwait cw_5
mars_portal_1_com01_squadwait cw_6
mars_portal_1_com01_squadwait cw_7
mars_portal_1_com01_squadwait cw_8
mars_portal_1_com01_squadwait cw_9
mars_portal_1_com01_squadwait cw_10
mars_portal_1_com01_squadwait cw_11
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
mars_portal_1_com01_squadwait cw_31
encounter_handle bundle_66ee139c  # recorded sequences

# The wait on a squad (ours, see mars_portal_1_com01_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_gate04_flayer3_minions:
        cw_0.mark()
    if sq == sq_gate04_flayer3_minions_1:
        cw_1.mark()
    if sq == sq_gate04_flayer3_minions_2:
        cw_2.mark()
    if sq == sq_gate04_flayer3:
        cw_3.mark()
    if sq == sq_courtyard_faction_fight_taken:
        cw_4.mark()
    if sq == sq_courtyard_faction_fight_cabal:
        cw_5.mark()
    if sq == sq_courtyard_faction_fight_psions:
        cw_6.mark()
    if sq == sq_courtyard_cabal01a:
        cw_7.mark()
    if sq == sq_courtyard_cabal01b:
        cw_8.mark()
    if sq == sq_courtyard_cabal02:
        cw_9.mark()
    if sq == sq_courtyard_taken_blockers:
        cw_10.mark()
    if sq == sq_gate04_cabal01:
        cw_11.mark()
    if sq == sq_gate04_cabal02:
        cw_12.mark()
    if sq == sq_gate04_psion03:
        cw_13.mark()
    if sq == sq_gate04_psion04:
        cw_14.mark()
    if sq == sq_gate04_ammo_psions:
        cw_15.mark()
    if sq == sq_reinf_cabal01:
        cw_16.mark()
    if sq == sq_reinf_cabal02:
        cw_17.mark()
    if sq == sq_reinf_cabal03:
        cw_18.mark()
    if sq == sq_reinf_cabal04:
        cw_19.mark()
    if sq == sq_gate04_boss01:
        cw_20.mark()
    if sq == sq_gate04_boss02:
        cw_21.mark()
    if sq == sq_gate04_boss03:
        cw_22.mark()
    if sq == sq_gate04_boss04:
        cw_23.mark()
    if sq == sq_gate04_flayer1:
        cw_24.mark()
    if sq == sq_gate04_flayer1_minions:
        cw_25.mark()
    if sq == sq_gate04_flayer1_minions_1:
        cw_26.mark()
    if sq == sq_gate04_flayer1_minions_2:
        cw_27.mark()
    if sq == sq_gate04_flayer2:
        cw_28.mark()
    if sq == sq_gate04_flayer2_minions:
        cw_29.mark()
    if sq == sq_gate04_flayer2_minions_2:
        cw_31.mark()
    pass

def squad_gone(sq):
    if sq == sq_gate04_flayer3_minions:
        return cw_0.gone(sq_gate04_flayer3_minions, "sq_gate04_flayer3_minions", true, "in the last fight of this world, before its end")
    if sq == sq_gate04_flayer3_minions_1:
        return cw_1.gone(sq_gate04_flayer3_minions_1, "sq_gate04_flayer3_minions_1", true, "in the last fight of this world, before its end")
    if sq == sq_gate04_flayer3_minions_2:
        return cw_2.gone(sq_gate04_flayer3_minions_2, "sq_gate04_flayer3_minions_2", true, "in the last fight of this world, before its end")
    if sq == sq_gate04_flayer3:
        return cw_3.gone(sq_gate04_flayer3, "sq_gate04_flayer3", true, "in the last fight of this world, before its end")
    if sq == sq_courtyard_faction_fight_taken:
        return cw_4.gone(sq_courtyard_faction_fight_taken, "sq_courtyard_faction_fight_taken", false, "")
    if sq == sq_courtyard_faction_fight_cabal:
        return cw_5.gone(sq_courtyard_faction_fight_cabal, "sq_courtyard_faction_fight_cabal", false, "")
    if sq == sq_courtyard_faction_fight_psions:
        return cw_6.gone(sq_courtyard_faction_fight_psions, "sq_courtyard_faction_fight_psions", false, "")
    if sq == sq_courtyard_cabal01a:
        return cw_7.gone(sq_courtyard_cabal01a, "sq_courtyard_cabal01a", false, "")
    if sq == sq_courtyard_cabal01b:
        return cw_8.gone(sq_courtyard_cabal01b, "sq_courtyard_cabal01b", false, "")
    if sq == sq_courtyard_cabal02:
        return cw_9.gone(sq_courtyard_cabal02, "sq_courtyard_cabal02", false, "")
    if sq == sq_courtyard_taken_blockers:
        return cw_10.gone(sq_courtyard_taken_blockers, "sq_courtyard_taken_blockers", false, "")
    if sq == sq_gate04_cabal01:
        return cw_11.gone(sq_gate04_cabal01, "sq_gate04_cabal01", false, "")
    if sq == sq_gate04_cabal02:
        return cw_12.gone(sq_gate04_cabal02, "sq_gate04_cabal02", false, "")
    if sq == sq_gate04_psion03:
        return cw_13.gone(sq_gate04_psion03, "sq_gate04_psion03", false, "")
    if sq == sq_gate04_psion04:
        return cw_14.gone(sq_gate04_psion04, "sq_gate04_psion04", false, "")
    if sq == sq_gate04_ammo_psions:
        return cw_15.gone(sq_gate04_ammo_psions, "sq_gate04_ammo_psions", false, "")
    if sq == sq_reinf_cabal01:
        return cw_16.gone(sq_reinf_cabal01, "sq_reinf_cabal01", false, "")
    if sq == sq_reinf_cabal02:
        return cw_17.gone(sq_reinf_cabal02, "sq_reinf_cabal02", false, "")
    if sq == sq_reinf_cabal03:
        return cw_18.gone(sq_reinf_cabal03, "sq_reinf_cabal03", false, "")
    if sq == sq_reinf_cabal04:
        return cw_19.gone(sq_reinf_cabal04, "sq_reinf_cabal04", false, "")
    if sq == sq_gate04_boss01:
        return cw_20.gone(sq_gate04_boss01, "sq_gate04_boss01", false, "")
    if sq == sq_gate04_boss02:
        return cw_21.gone(sq_gate04_boss02, "sq_gate04_boss02", false, "")
    if sq == sq_gate04_boss03:
        return cw_22.gone(sq_gate04_boss03, "sq_gate04_boss03", false, "")
    if sq == sq_gate04_boss04:
        return cw_23.gone(sq_gate04_boss04, "sq_gate04_boss04", false, "")
    if sq == sq_gate04_flayer1:
        return cw_24.gone(sq_gate04_flayer1, "sq_gate04_flayer1", false, "")
    if sq == sq_gate04_flayer1_minions:
        return cw_25.gone(sq_gate04_flayer1_minions, "sq_gate04_flayer1_minions", false, "")
    if sq == sq_gate04_flayer1_minions_1:
        return cw_26.gone(sq_gate04_flayer1_minions_1, "sq_gate04_flayer1_minions_1", false, "")
    if sq == sq_gate04_flayer1_minions_2:
        return cw_27.gone(sq_gate04_flayer1_minions_2, "sq_gate04_flayer1_minions_2", false, "")
    if sq == sq_gate04_flayer2:
        return cw_28.gone(sq_gate04_flayer2, "sq_gate04_flayer2", false, "")
    if sq == sq_gate04_flayer2_minions:
        return cw_29.gone(sq_gate04_flayer2_minions, "sq_gate04_flayer2_minions", false, "")
    if sq == sq_gate04_flayer2_minions_2:
        return cw_31.gone(sq_gate04_flayer2_minions_2, "sq_gate04_flayer2_minions_2", false, "")
    return sq.alive_count() == 0

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_gate04_flayer3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_courtyard_faction_fight_psions:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_gate04_ammo_psions:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_gate04_flayer1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_gate04_flayer2:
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
    if sq == sq_gate04_flayer3_minions:
        return cw_0.still_for()
    if sq == sq_gate04_flayer3_minions_1:
        return cw_1.still_for()
    if sq == sq_gate04_flayer3_minions_2:
        return cw_2.still_for()
    if sq == sq_gate04_flayer3:
        return cw_3.still_for()
    if sq == sq_courtyard_faction_fight_taken:
        return cw_4.still_for()
    if sq == sq_courtyard_faction_fight_cabal:
        return cw_5.still_for()
    if sq == sq_courtyard_faction_fight_psions:
        return cw_6.still_for()
    if sq == sq_courtyard_cabal01a:
        return cw_7.still_for()
    if sq == sq_courtyard_cabal01b:
        return cw_8.still_for()
    if sq == sq_courtyard_cabal02:
        return cw_9.still_for()
    if sq == sq_courtyard_taken_blockers:
        return cw_10.still_for()
    if sq == sq_gate04_cabal01:
        return cw_11.still_for()
    if sq == sq_gate04_cabal02:
        return cw_12.still_for()
    if sq == sq_gate04_psion03:
        return cw_13.still_for()
    if sq == sq_gate04_psion04:
        return cw_14.still_for()
    if sq == sq_gate04_ammo_psions:
        return cw_15.still_for()
    if sq == sq_reinf_cabal01:
        return cw_16.still_for()
    if sq == sq_reinf_cabal02:
        return cw_17.still_for()
    if sq == sq_reinf_cabal03:
        return cw_18.still_for()
    if sq == sq_reinf_cabal04:
        return cw_19.still_for()
    if sq == sq_gate04_boss01:
        return cw_20.still_for()
    if sq == sq_gate04_boss02:
        return cw_21.still_for()
    if sq == sq_gate04_boss03:
        return cw_22.still_for()
    if sq == sq_gate04_boss04:
        return cw_23.still_for()
    if sq == sq_gate04_flayer1:
        return cw_24.still_for()
    if sq == sq_gate04_flayer1_minions:
        return cw_25.still_for()
    if sq == sq_gate04_flayer1_minions_1:
        return cw_26.still_for()
    if sq == sq_gate04_flayer1_minions_2:
        return cw_27.still_for()
    if sq == sq_gate04_flayer2:
        return cw_28.still_for()
    if sq == sq_gate04_flayer2_minions:
        return cw_29.still_for()
    if sq == sq_gate04_flayer2_minions_2:
        return cw_31.still_for()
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
        held = cw_0.observe(sq_gate04_flayer3_minions, "sq_gate04_flayer3_minions", true, "in the last fight of this world, before its end") or held
        held = cw_1.observe(sq_gate04_flayer3_minions_1, "sq_gate04_flayer3_minions_1", true, "in the last fight of this world, before its end") or held
        held = cw_2.observe(sq_gate04_flayer3_minions_2, "sq_gate04_flayer3_minions_2", true, "in the last fight of this world, before its end") or held
        held = cw_3.observe(sq_gate04_flayer3, "sq_gate04_flayer3", true, "in the last fight of this world, before its end") or held
        held = cw_4.observe(sq_courtyard_faction_fight_taken, "sq_courtyard_faction_fight_taken", false, "") or held
        held = cw_5.observe(sq_courtyard_faction_fight_cabal, "sq_courtyard_faction_fight_cabal", false, "") or held
        held = cw_6.observe(sq_courtyard_faction_fight_psions, "sq_courtyard_faction_fight_psions", false, "") or held
        held = cw_7.observe(sq_courtyard_cabal01a, "sq_courtyard_cabal01a", false, "") or held
        held = cw_8.observe(sq_courtyard_cabal01b, "sq_courtyard_cabal01b", false, "") or held
        held = cw_9.observe(sq_courtyard_cabal02, "sq_courtyard_cabal02", false, "") or held
        held = cw_10.observe(sq_courtyard_taken_blockers, "sq_courtyard_taken_blockers", false, "") or held
        held = cw_11.observe(sq_gate04_cabal01, "sq_gate04_cabal01", false, "") or held
        held = cw_12.observe(sq_gate04_cabal02, "sq_gate04_cabal02", false, "") or held
        held = cw_13.observe(sq_gate04_psion03, "sq_gate04_psion03", false, "") or held
        held = cw_14.observe(sq_gate04_psion04, "sq_gate04_psion04", false, "") or held
        held = cw_15.observe(sq_gate04_ammo_psions, "sq_gate04_ammo_psions", false, "") or held
        held = cw_16.observe(sq_reinf_cabal01, "sq_reinf_cabal01", false, "") or held
        held = cw_17.observe(sq_reinf_cabal02, "sq_reinf_cabal02", false, "") or held
        held = cw_18.observe(sq_reinf_cabal03, "sq_reinf_cabal03", false, "") or held
        held = cw_19.observe(sq_reinf_cabal04, "sq_reinf_cabal04", false, "") or held
        held = cw_20.observe(sq_gate04_boss01, "sq_gate04_boss01", false, "") or held
        held = cw_21.observe(sq_gate04_boss02, "sq_gate04_boss02", false, "") or held
        held = cw_22.observe(sq_gate04_boss03, "sq_gate04_boss03", false, "") or held
        held = cw_23.observe(sq_gate04_boss04, "sq_gate04_boss04", false, "") or held
        held = cw_24.observe(sq_gate04_flayer1, "sq_gate04_flayer1", false, "") or held
        held = cw_25.observe(sq_gate04_flayer1_minions, "sq_gate04_flayer1_minions", false, "") or held
        held = cw_26.observe(sq_gate04_flayer1_minions_1, "sq_gate04_flayer1_minions_1", false, "") or held
        held = cw_27.observe(sq_gate04_flayer1_minions_2, "sq_gate04_flayer1_minions_2", false, "") or held
        held = cw_28.observe(sq_gate04_flayer2, "sq_gate04_flayer2", false, "") or held
        held = cw_29.observe(sq_gate04_flayer2_minions, "sq_gate04_flayer2_minions", false, "") or held
        held = cw_31.observe(sq_gate04_flayer2_minions_2, "sq_gate04_flayer2_minions_2", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mars_portal_1_com01: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_31.pending():
            if idle_after([sq_gate04_flayer3_minions, sq_gate04_flayer3_minions_1, sq_gate04_flayer3_minions_2, sq_gate04_flayer3, sq_courtyard_faction_fight_taken, sq_courtyard_faction_fight_cabal, sq_courtyard_faction_fight_psions, sq_courtyard_cabal01a, sq_courtyard_cabal01b, sq_courtyard_cabal02, sq_courtyard_taken_blockers, sq_gate04_cabal01, sq_gate04_cabal02, sq_gate04_psion03, sq_gate04_psion04, sq_gate04_ammo_psions, sq_reinf_cabal01, sq_reinf_cabal02, sq_reinf_cabal03, sq_reinf_cabal04, sq_gate04_boss01, sq_gate04_boss02, sq_gate04_boss03, sq_gate04_boss04, sq_gate04_flayer1, sq_gate04_flayer1_minions, sq_gate04_flayer1_minions_1, sq_gate04_flayer1_minions_2, sq_gate04_flayer2, sq_gate04_flayer2_minions, sq_gate04_flayer2_minions_2], []) > 0:
                cw_0.give_up("sq_gate04_flayer3_minions", sq_gate04_flayer3_minions, false)
                cw_1.give_up("sq_gate04_flayer3_minions_1", sq_gate04_flayer3_minions_1, false)
                cw_2.give_up("sq_gate04_flayer3_minions_2", sq_gate04_flayer3_minions_2, false)
                cw_4.give_up("sq_courtyard_faction_fight_taken", sq_courtyard_faction_fight_taken, false)
                cw_5.give_up("sq_courtyard_faction_fight_cabal", sq_courtyard_faction_fight_cabal, false)
                cw_6.give_up("sq_courtyard_faction_fight_psions", sq_courtyard_faction_fight_psions, true)
                cw_7.give_up("sq_courtyard_cabal01a", sq_courtyard_cabal01a, false)
                cw_8.give_up("sq_courtyard_cabal01b", sq_courtyard_cabal01b, false)
                cw_9.give_up("sq_courtyard_cabal02", sq_courtyard_cabal02, false)
                cw_10.give_up("sq_courtyard_taken_blockers", sq_courtyard_taken_blockers, false)
                cw_11.give_up("sq_gate04_cabal01", sq_gate04_cabal01, false)
                cw_12.give_up("sq_gate04_cabal02", sq_gate04_cabal02, false)
                cw_13.give_up("sq_gate04_psion03", sq_gate04_psion03, false)
                cw_14.give_up("sq_gate04_psion04", sq_gate04_psion04, false)
                cw_15.give_up("sq_gate04_ammo_psions", sq_gate04_ammo_psions, true)
                cw_16.give_up("sq_reinf_cabal01", sq_reinf_cabal01, false)
                cw_17.give_up("sq_reinf_cabal02", sq_reinf_cabal02, false)
                cw_18.give_up("sq_reinf_cabal03", sq_reinf_cabal03, false)
                cw_19.give_up("sq_reinf_cabal04", sq_reinf_cabal04, false)
                cw_24.give_up("sq_gate04_flayer1", sq_gate04_flayer1, true)
                cw_25.give_up("sq_gate04_flayer1_minions", sq_gate04_flayer1_minions, false)
                cw_26.give_up("sq_gate04_flayer1_minions_1", sq_gate04_flayer1_minions_1, false)
                cw_27.give_up("sq_gate04_flayer1_minions_2", sq_gate04_flayer1_minions_2, false)
                cw_28.give_up("sq_gate04_flayer2", sq_gate04_flayer2, true)
                cw_29.give_up("sq_gate04_flayer2_minions", sq_gate04_flayer2_minions, false)
                cw_31.give_up("sq_gate04_flayer2_minions_2", sq_gate04_flayer2_minions_2, false)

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

def begin_preboss():
    sc_preboss.wake()

script sc_preboss():
    fight([sq_courtyard_faction_fight_taken, sq_courtyard_faction_fight_cabal, sq_courtyard_faction_fight_psions])
    fight([sq_courtyard_cabal01a, sq_courtyard_cabal01b, sq_courtyard_cabal02])
    fight([sq_courtyard_taken_blockers])
    fight([sq_gate04_cabal01, sq_gate04_cabal02])
    preboss_done = true

def preboss_cleared():
    return preboss_done

def arm_door4():
    pf_io_door4.arm()

def door4_used():
    return pf_io_door4.used()

def disarm_door4():
    pf_io_door4.disarm()

# the Ghost's scan: a part position at the use and 1 when it is done (recordings of the original)
def scan_door4():
    if pf_io_door4.used():
        pf_io_door4._object.set_device_position(0.4)

def end_scan_door4():
    pf_io_door4._object.set_device_position(1)

def open_door4():
    pf_io_door4._object.delete_object()

def begin_courtyard():
    sc_courtyard.wake()

script sc_courtyard():
    fight([sq_gate04_psion03, sq_gate04_psion04, sq_gate04_ammo_psions])
    place_group([sq_dropship_cabal01])  # ours: a transport squad is placed, not waited on (it may never die or be reported; same rule as carry.mjs transportTest)
    fight([sq_reinf_cabal01, sq_reinf_cabal02])
    fight([sq_reinf_cabal03, sq_reinf_cabal04])
    courtyard_done = true

def courtyard_cleared():
    return courtyard_done

def begin_boss():
    sc_boss.wake()

# The phase-in devices stand, the boss squads come, then each flayer with its
# minions in turn, and the psion AI the party destroys is placed last. Its
# destruction is not waited on: the lab assist answers no destructible by default,
# and nothing in the rows says the strike waits for it.
script sc_boss():
    o_psion_phase_in_device1.create()
    o_psion_phase_in_device2.create()
    o_psion_phase_in_device3.create()
    fight([sq_gate04_boss01, sq_gate04_boss02])
    fight([sq_gate04_boss03, sq_gate04_boss04])
    fight([sq_gate04_flayer1, sq_gate04_flayer1_minions, sq_gate04_flayer1_minions_1, sq_gate04_flayer1_minions_2])
    fight([sq_gate04_flayer2, sq_gate04_flayer2_minions, sq_gate04_flayer2_minions_2])
    place_group([sq_gate04_flayer3, sq_gate04_flayer3_minions, sq_gate04_flayer3_minions_1, sq_gate04_flayer3_minions_2])
    sleep_until(group_dead([sq_gate04_flayer3_minions, sq_gate04_flayer3_minions_1, sq_gate04_flayer3_minions_2]))
    sleep_until(group_dead([sq_gate04_flayer3]))  # the last boss: its death ends the strike, no cap
    pf_destroy_psionai.raise()
    boss_done = true

def boss_dead():
    return boss_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_courtyard_cabal01a.area_entered()

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_courtyard_cabal01a.area_passed()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(sq_courtyard_cabal01a.was_reported_alive())
    sleep(2.5)
    bundle_66ee139c.mss01_040_010_trigger._dialog_sequence.cue_start()
# end of recorded sequences
