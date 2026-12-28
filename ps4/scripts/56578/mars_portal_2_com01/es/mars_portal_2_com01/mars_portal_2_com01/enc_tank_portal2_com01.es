# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mars_portal_2_com01\mars_portal_2_com01\enc_tank_portal2_com01.es
#
# The tank: the encounter of phase05_tank_commander, in the bundle enc_tank_portal2_com01
# (slice set 184). Four staging squads, the repair bay's resident squads, an ultra
# gladiator (its member __ultra_gladiator) with supports and four waves of
# reinforcements, the tank door and the party-damage zones. Authored from the row
# names; the order is ours. Not written: the sixteen danger-zone objects, their
# volumes, hop-ons and filters, the stim and the smoke, the anti-camp squad and
# monitor, the AI objectives and the squad groups (the rows list no children).

@activity_bundle("enc_tank_portal2_com01")
bool staging_done = false
bool repair_done = false
squad sq_tank_taken_upper
squad sq_tank_taken_middle_right
squad sq_tank_taken_middle_center
squad sq_tank_taken_middle_left
squad sq_tank_taken_middle_back
squad sq_tank_taken_middle_back_right
squad sq_tank_taken_middle_center_hold
squad sq_tank_taken_middle_center_hold_named
squad sq_tank_taken_exit
squad sq_tank_taken_bossroom_anchor
squad sq_tank_taken_bossroom_fodder
squad sq_tank_cabal_bossroom_defenders
object o_tank_door
squad sq_staging_anchor1
squad sq_staging_support1
squad sq_staging_support2
squad sq_staging_support3
trigger_volume tv_staging_repair_trans
player_trigger pt_staging_repair_trans bind(tv_staging_repair_trans)
squad sq_repair_resident_anchor1
squad sq_repair_resident_support1
squad sq_repair_resident_support2
squad sq_repair_ultra_gladiator
squad sq_repair_ultra_support1
squad sq_repair_ultra_support1a
squad sq_repair_reinforce_support1
squad sq_repair_ultra_reinf_anchor1
squad sq_repair_ultra_reinf_support1
squad sq_repair_ultra_reinf_support1a
squad sq_repair_ultra_reinf_support2
squad sq_repair_ultra_reinf_support2a
squad sq_repair_ultra_reinf_support3
squad sq_repair_ultra_reinf_support3a
squad sq_repair_ultra_reinf_ammo
squad_member sq_repair_ultra_gladiator__ultra_gladiator
mars_portal_2_com01_squadwait cw_0
mars_portal_2_com01_squadwait cw_1
mars_portal_2_com01_squadwait cw_2
mars_portal_2_com01_squadwait cw_3
mars_portal_2_com01_squadwait cw_4
mars_portal_2_com01_squadwait cw_5
mars_portal_2_com01_squadwait cw_6
mars_portal_2_com01_squadwait cw_7
mars_portal_2_com01_squadwait cw_8
mars_portal_2_com01_squadwait cw_9
mars_portal_2_com01_squadwait cw_10
mars_portal_2_com01_squadwait cw_11
mars_portal_2_com01_squadwait cw_12
mars_portal_2_com01_squadwait cw_13
mars_portal_2_com01_squadwait cw_14
mars_portal_2_com01_squadwait cw_15
mars_portal_2_com01_squadwait cw_16
mars_portal_2_com01_squadwait cw_17
mars_portal_2_com01_squadwait cw_18
mars_portal_2_com01_squadwait cw_19
mars_portal_2_com01_squadwait cw_20
mars_portal_2_com01_squadwait cw_21
mars_portal_2_com01_squadwait cw_22
mars_portal_2_com01_squadwait cw_23
mars_portal_2_com01_squadwait cw_24
mars_portal_2_com01_squadwait cw_25
mars_portal_2_com01_squadwait cw_26
mars_portal_2_com01_squadwait cw_27
mars_portal_2_com01_squadwait cw_28
mars_portal_2_com01_squadwait cw_29

# The wait on a squad (ours, see mars_portal_2_com01_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_repair_ultra_support1:
        cw_0.mark()
    if sq == sq_repair_ultra_support1a:
        cw_1.mark()
    if sq == sq_repair_reinforce_support1:
        cw_2.mark()
    if sq == sq_staging_anchor1:
        cw_3.mark()
    if sq == sq_staging_support1:
        cw_4.mark()
    if sq == sq_staging_support2:
        cw_5.mark()
    if sq == sq_staging_support3:
        cw_6.mark()
    if sq == sq_tank_taken_upper:
        cw_7.mark()
    if sq == sq_tank_taken_middle_right:
        cw_8.mark()
    if sq == sq_tank_taken_middle_center:
        cw_9.mark()
    if sq == sq_tank_taken_middle_left:
        cw_10.mark()
    if sq == sq_tank_taken_middle_back:
        cw_11.mark()
    if sq == sq_tank_taken_middle_back_right:
        cw_12.mark()
    if sq == sq_repair_resident_anchor1:
        cw_13.mark()
    if sq == sq_repair_resident_support1:
        cw_14.mark()
    if sq == sq_repair_resident_support2:
        cw_15.mark()
    if sq == sq_repair_ultra_reinf_anchor1:
        cw_16.mark()
    if sq == sq_repair_ultra_reinf_support1:
        cw_17.mark()
    if sq == sq_repair_ultra_reinf_support1a:
        cw_18.mark()
    if sq == sq_repair_ultra_reinf_support2:
        cw_19.mark()
    if sq == sq_repair_ultra_reinf_support2a:
        cw_20.mark()
    if sq == sq_repair_ultra_reinf_support3:
        cw_21.mark()
    if sq == sq_repair_ultra_reinf_support3a:
        cw_22.mark()
    if sq == sq_repair_ultra_reinf_ammo:
        cw_23.mark()
    if sq == sq_tank_taken_middle_center_hold:
        cw_24.mark()
    if sq == sq_tank_taken_middle_center_hold_named:
        cw_25.mark()
    if sq == sq_tank_taken_exit:
        cw_26.mark()
    if sq == sq_tank_taken_bossroom_anchor:
        cw_27.mark()
    if sq == sq_tank_taken_bossroom_fodder:
        cw_28.mark()
    if sq == sq_tank_cabal_bossroom_defenders:
        cw_29.mark()
    pass

def squad_gone(sq):
    if sq == sq_repair_ultra_support1:
        return cw_0.gone(sq_repair_ultra_support1, "sq_repair_ultra_support1", false, "")
    if sq == sq_repair_ultra_support1a:
        return cw_1.gone(sq_repair_ultra_support1a, "sq_repair_ultra_support1a", false, "")
    if sq == sq_repair_reinforce_support1:
        return cw_2.gone(sq_repair_reinforce_support1, "sq_repair_reinforce_support1", false, "")
    if sq == sq_staging_anchor1:
        return cw_3.gone(sq_staging_anchor1, "sq_staging_anchor1", false, "")
    if sq == sq_staging_support1:
        return cw_4.gone(sq_staging_support1, "sq_staging_support1", false, "")
    if sq == sq_staging_support2:
        return cw_5.gone(sq_staging_support2, "sq_staging_support2", false, "")
    if sq == sq_staging_support3:
        return cw_6.gone(sq_staging_support3, "sq_staging_support3", false, "")
    if sq == sq_tank_taken_upper:
        return cw_7.gone(sq_tank_taken_upper, "sq_tank_taken_upper", false, "")
    if sq == sq_tank_taken_middle_right:
        return cw_8.gone(sq_tank_taken_middle_right, "sq_tank_taken_middle_right", false, "")
    if sq == sq_tank_taken_middle_center:
        return cw_9.gone(sq_tank_taken_middle_center, "sq_tank_taken_middle_center", false, "")
    if sq == sq_tank_taken_middle_left:
        return cw_10.gone(sq_tank_taken_middle_left, "sq_tank_taken_middle_left", false, "")
    if sq == sq_tank_taken_middle_back:
        return cw_11.gone(sq_tank_taken_middle_back, "sq_tank_taken_middle_back", false, "")
    if sq == sq_tank_taken_middle_back_right:
        return cw_12.gone(sq_tank_taken_middle_back_right, "sq_tank_taken_middle_back_right", false, "")
    if sq == sq_repair_resident_anchor1:
        return cw_13.gone(sq_repair_resident_anchor1, "sq_repair_resident_anchor1", false, "")
    if sq == sq_repair_resident_support1:
        return cw_14.gone(sq_repair_resident_support1, "sq_repair_resident_support1", false, "")
    if sq == sq_repair_resident_support2:
        return cw_15.gone(sq_repair_resident_support2, "sq_repair_resident_support2", false, "")
    if sq == sq_repair_ultra_reinf_anchor1:
        return cw_16.gone(sq_repair_ultra_reinf_anchor1, "sq_repair_ultra_reinf_anchor1", false, "")
    if sq == sq_repair_ultra_reinf_support1:
        return cw_17.gone(sq_repair_ultra_reinf_support1, "sq_repair_ultra_reinf_support1", false, "")
    if sq == sq_repair_ultra_reinf_support1a:
        return cw_18.gone(sq_repair_ultra_reinf_support1a, "sq_repair_ultra_reinf_support1a", false, "")
    if sq == sq_repair_ultra_reinf_support2:
        return cw_19.gone(sq_repair_ultra_reinf_support2, "sq_repair_ultra_reinf_support2", false, "")
    if sq == sq_repair_ultra_reinf_support2a:
        return cw_20.gone(sq_repair_ultra_reinf_support2a, "sq_repair_ultra_reinf_support2a", false, "")
    if sq == sq_repair_ultra_reinf_support3:
        return cw_21.gone(sq_repair_ultra_reinf_support3, "sq_repair_ultra_reinf_support3", false, "")
    if sq == sq_repair_ultra_reinf_support3a:
        return cw_22.gone(sq_repair_ultra_reinf_support3a, "sq_repair_ultra_reinf_support3a", false, "")
    if sq == sq_repair_ultra_reinf_ammo:
        return cw_23.gone(sq_repair_ultra_reinf_ammo, "sq_repair_ultra_reinf_ammo", false, "")
    if sq == sq_tank_taken_middle_center_hold:
        return cw_24.gone(sq_tank_taken_middle_center_hold, "sq_tank_taken_middle_center_hold", true, "in the last fight of this world, before its end")
    if sq == sq_tank_taken_middle_center_hold_named:
        return cw_25.gone(sq_tank_taken_middle_center_hold_named, "sq_tank_taken_middle_center_hold_named", true, "in the last fight of this world, before its end")
    if sq == sq_tank_taken_exit:
        return cw_26.gone(sq_tank_taken_exit, "sq_tank_taken_exit", true, "in the last fight of this world, before its end")
    if sq == sq_tank_taken_bossroom_anchor:
        return cw_27.gone(sq_tank_taken_bossroom_anchor, "sq_tank_taken_bossroom_anchor", true, "in the last fight of this world, before its end")
    if sq == sq_tank_taken_bossroom_fodder:
        return cw_28.gone(sq_tank_taken_bossroom_fodder, "sq_tank_taken_bossroom_fodder", true, "in the last fight of this world, before its end")
    if sq == sq_tank_cabal_bossroom_defenders:
        return cw_29.gone(sq_tank_cabal_bossroom_defenders, "sq_tank_cabal_bossroom_defenders", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_staging_anchor1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_tank_taken_upper:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_tank_taken_middle_right:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_repair_ultra_reinf_support3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_repair_ultra_reinf_support3a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_tank_taken_middle_center_hold:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_tank_taken_middle_center_hold_named:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_tank_taken_bossroom_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_tank_taken_bossroom_fodder:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_tank_cabal_bossroom_defenders:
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
    if sq == sq_repair_ultra_support1:
        return cw_0.still_for()
    if sq == sq_repair_ultra_support1a:
        return cw_1.still_for()
    if sq == sq_repair_reinforce_support1:
        return cw_2.still_for()
    if sq == sq_staging_anchor1:
        return cw_3.still_for()
    if sq == sq_staging_support1:
        return cw_4.still_for()
    if sq == sq_staging_support2:
        return cw_5.still_for()
    if sq == sq_staging_support3:
        return cw_6.still_for()
    if sq == sq_tank_taken_upper:
        return cw_7.still_for()
    if sq == sq_tank_taken_middle_right:
        return cw_8.still_for()
    if sq == sq_tank_taken_middle_center:
        return cw_9.still_for()
    if sq == sq_tank_taken_middle_left:
        return cw_10.still_for()
    if sq == sq_tank_taken_middle_back:
        return cw_11.still_for()
    if sq == sq_tank_taken_middle_back_right:
        return cw_12.still_for()
    if sq == sq_repair_resident_anchor1:
        return cw_13.still_for()
    if sq == sq_repair_resident_support1:
        return cw_14.still_for()
    if sq == sq_repair_resident_support2:
        return cw_15.still_for()
    if sq == sq_repair_ultra_reinf_anchor1:
        return cw_16.still_for()
    if sq == sq_repair_ultra_reinf_support1:
        return cw_17.still_for()
    if sq == sq_repair_ultra_reinf_support1a:
        return cw_18.still_for()
    if sq == sq_repair_ultra_reinf_support2:
        return cw_19.still_for()
    if sq == sq_repair_ultra_reinf_support2a:
        return cw_20.still_for()
    if sq == sq_repair_ultra_reinf_support3:
        return cw_21.still_for()
    if sq == sq_repair_ultra_reinf_support3a:
        return cw_22.still_for()
    if sq == sq_repair_ultra_reinf_ammo:
        return cw_23.still_for()
    if sq == sq_tank_taken_middle_center_hold:
        return cw_24.still_for()
    if sq == sq_tank_taken_middle_center_hold_named:
        return cw_25.still_for()
    if sq == sq_tank_taken_exit:
        return cw_26.still_for()
    if sq == sq_tank_taken_bossroom_anchor:
        return cw_27.still_for()
    if sq == sq_tank_taken_bossroom_fodder:
        return cw_28.still_for()
    if sq == sq_tank_cabal_bossroom_defenders:
        return cw_29.still_for()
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
        held = cw_0.observe(sq_repair_ultra_support1, "sq_repair_ultra_support1", false, "") or held
        held = cw_1.observe(sq_repair_ultra_support1a, "sq_repair_ultra_support1a", false, "") or held
        held = cw_2.observe(sq_repair_reinforce_support1, "sq_repair_reinforce_support1", false, "") or held
        held = cw_3.observe(sq_staging_anchor1, "sq_staging_anchor1", false, "") or held
        held = cw_4.observe(sq_staging_support1, "sq_staging_support1", false, "") or held
        held = cw_5.observe(sq_staging_support2, "sq_staging_support2", false, "") or held
        held = cw_6.observe(sq_staging_support3, "sq_staging_support3", false, "") or held
        held = cw_7.observe(sq_tank_taken_upper, "sq_tank_taken_upper", false, "") or held
        held = cw_8.observe(sq_tank_taken_middle_right, "sq_tank_taken_middle_right", false, "") or held
        held = cw_9.observe(sq_tank_taken_middle_center, "sq_tank_taken_middle_center", false, "") or held
        held = cw_10.observe(sq_tank_taken_middle_left, "sq_tank_taken_middle_left", false, "") or held
        held = cw_11.observe(sq_tank_taken_middle_back, "sq_tank_taken_middle_back", false, "") or held
        held = cw_12.observe(sq_tank_taken_middle_back_right, "sq_tank_taken_middle_back_right", false, "") or held
        held = cw_13.observe(sq_repair_resident_anchor1, "sq_repair_resident_anchor1", false, "") or held
        held = cw_14.observe(sq_repair_resident_support1, "sq_repair_resident_support1", false, "") or held
        held = cw_15.observe(sq_repair_resident_support2, "sq_repair_resident_support2", false, "") or held
        held = cw_16.observe(sq_repair_ultra_reinf_anchor1, "sq_repair_ultra_reinf_anchor1", false, "") or held
        held = cw_17.observe(sq_repair_ultra_reinf_support1, "sq_repair_ultra_reinf_support1", false, "") or held
        held = cw_18.observe(sq_repair_ultra_reinf_support1a, "sq_repair_ultra_reinf_support1a", false, "") or held
        held = cw_19.observe(sq_repair_ultra_reinf_support2, "sq_repair_ultra_reinf_support2", false, "") or held
        held = cw_20.observe(sq_repair_ultra_reinf_support2a, "sq_repair_ultra_reinf_support2a", false, "") or held
        held = cw_21.observe(sq_repair_ultra_reinf_support3, "sq_repair_ultra_reinf_support3", false, "") or held
        held = cw_22.observe(sq_repair_ultra_reinf_support3a, "sq_repair_ultra_reinf_support3a", false, "") or held
        held = cw_23.observe(sq_repair_ultra_reinf_ammo, "sq_repair_ultra_reinf_ammo", false, "") or held
        held = cw_24.observe(sq_tank_taken_middle_center_hold, "sq_tank_taken_middle_center_hold", true, "in the last fight of this world, before its end") or held
        held = cw_25.observe(sq_tank_taken_middle_center_hold_named, "sq_tank_taken_middle_center_hold_named", true, "in the last fight of this world, before its end") or held
        held = cw_26.observe(sq_tank_taken_exit, "sq_tank_taken_exit", true, "in the last fight of this world, before its end") or held
        held = cw_27.observe(sq_tank_taken_bossroom_anchor, "sq_tank_taken_bossroom_anchor", true, "in the last fight of this world, before its end") or held
        held = cw_28.observe(sq_tank_taken_bossroom_fodder, "sq_tank_taken_bossroom_fodder", true, "in the last fight of this world, before its end") or held
        held = cw_29.observe(sq_tank_cabal_bossroom_defenders, "sq_tank_cabal_bossroom_defenders", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mars_portal_2_com01: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending():
            if idle_after([sq_repair_ultra_support1, sq_repair_ultra_support1a, sq_repair_reinforce_support1, sq_staging_anchor1, sq_staging_support1, sq_staging_support2, sq_staging_support3, sq_tank_taken_upper, sq_tank_taken_middle_right, sq_tank_taken_middle_center, sq_tank_taken_middle_left, sq_tank_taken_middle_back, sq_tank_taken_middle_back_right, sq_repair_resident_anchor1, sq_repair_resident_support1, sq_repair_resident_support2, sq_repair_ultra_reinf_anchor1, sq_repair_ultra_reinf_support1, sq_repair_ultra_reinf_support1a, sq_repair_ultra_reinf_support2, sq_repair_ultra_reinf_support2a, sq_repair_ultra_reinf_support3, sq_repair_ultra_reinf_support3a, sq_repair_ultra_reinf_ammo, sq_tank_taken_middle_center_hold, sq_tank_taken_middle_center_hold_named, sq_tank_taken_exit, sq_tank_taken_bossroom_anchor, sq_tank_taken_bossroom_fodder, sq_tank_cabal_bossroom_defenders], []) > 0:
                cw_0.give_up("sq_repair_ultra_support1", sq_repair_ultra_support1, false)
                cw_1.give_up("sq_repair_ultra_support1a", sq_repair_ultra_support1a, false)
                cw_2.give_up("sq_repair_reinforce_support1", sq_repair_reinforce_support1, false)
                cw_3.give_up("sq_staging_anchor1", sq_staging_anchor1, true)
                cw_4.give_up("sq_staging_support1", sq_staging_support1, false)
                cw_5.give_up("sq_staging_support2", sq_staging_support2, false)
                cw_6.give_up("sq_staging_support3", sq_staging_support3, false)
                cw_7.give_up("sq_tank_taken_upper", sq_tank_taken_upper, true)
                cw_8.give_up("sq_tank_taken_middle_right", sq_tank_taken_middle_right, true)
                cw_9.give_up("sq_tank_taken_middle_center", sq_tank_taken_middle_center, false)
                cw_10.give_up("sq_tank_taken_middle_left", sq_tank_taken_middle_left, false)
                cw_11.give_up("sq_tank_taken_middle_back", sq_tank_taken_middle_back, false)
                cw_12.give_up("sq_tank_taken_middle_back_right", sq_tank_taken_middle_back_right, false)
                cw_13.give_up("sq_repair_resident_anchor1", sq_repair_resident_anchor1, false)
                cw_14.give_up("sq_repair_resident_support1", sq_repair_resident_support1, false)
                cw_15.give_up("sq_repair_resident_support2", sq_repair_resident_support2, false)
                cw_16.give_up("sq_repair_ultra_reinf_anchor1", sq_repair_ultra_reinf_anchor1, false)
                cw_17.give_up("sq_repair_ultra_reinf_support1", sq_repair_ultra_reinf_support1, false)
                cw_18.give_up("sq_repair_ultra_reinf_support1a", sq_repair_ultra_reinf_support1a, false)
                cw_19.give_up("sq_repair_ultra_reinf_support2", sq_repair_ultra_reinf_support2, false)
                cw_20.give_up("sq_repair_ultra_reinf_support2a", sq_repair_ultra_reinf_support2a, false)
                cw_21.give_up("sq_repair_ultra_reinf_support3", sq_repair_ultra_reinf_support3, true)
                cw_22.give_up("sq_repair_ultra_reinf_support3a", sq_repair_ultra_reinf_support3a, true)
                cw_23.give_up("sq_repair_ultra_reinf_ammo", sq_repair_ultra_reinf_ammo, false)
                cw_24.give_up("sq_tank_taken_middle_center_hold", sq_tank_taken_middle_center_hold, true)
                cw_26.give_up("sq_tank_taken_exit", sq_tank_taken_exit, false)
                cw_27.give_up("sq_tank_taken_bossroom_anchor", sq_tank_taken_bossroom_anchor, true)
                cw_28.give_up("sq_tank_taken_bossroom_fodder", sq_tank_taken_bossroom_fodder, true)
                cw_29.give_up("sq_tank_cabal_bossroom_defenders", sq_tank_cabal_bossroom_defenders, true)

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

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall.
def wait_fall(boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive())

def begin_staging():
    # Armed before anything waits on it: nothing else resets this trigger, and a trigger nobody armed is never reported (ours).
    pt_staging_repair_trans.reset()
    o_tank_door.create()
    sc_staging.wake()

script sc_staging():
    fight([sq_staging_anchor1, sq_staging_support1])
    fight([sq_staging_support2, sq_staging_support3])
    place_group([sq_tank_taken_upper, sq_tank_taken_middle_right, sq_tank_taken_middle_center])
    place_group([sq_tank_taken_middle_left, sq_tank_taken_middle_back, sq_tank_taken_middle_back_right])
    sleep_until(group_dead([sq_tank_taken_upper, sq_tank_taken_middle_right, sq_tank_taken_middle_center]))
    sleep_until(group_dead([sq_tank_taken_middle_left, sq_tank_taken_middle_back, sq_tank_taken_middle_back_right]))
    staging_done = true

def staging_cleared():
    return staging_done

def in_repair():
    return pt_staging_repair_trans.is_triggered()

def begin_repair():
    o_tank_door.delete_object()
    sc_repair.wake()

# The resident squads, the ultra gladiator with its supports, then the
# reinforcement waves in turn; the phase ends when the gladiator is down and the
# last wave is dead.
script sc_repair():
    fight([sq_repair_resident_anchor1, sq_repair_resident_support1, sq_repair_resident_support2])
    place_group([sq_repair_ultra_gladiator, sq_repair_ultra_support1, sq_repair_ultra_support1a, sq_repair_reinforce_support1])
    sleep_until(group_dead([sq_repair_ultra_support1, sq_repair_ultra_support1a, sq_repair_reinforce_support1]))
    fight([sq_repair_ultra_reinf_anchor1, sq_repair_ultra_reinf_support1, sq_repair_ultra_reinf_support1a])
    place_group([sq_repair_ultra_reinf_support2, sq_repair_ultra_reinf_support2a])
    place_group([sq_repair_ultra_reinf_support3])
    sleep_until(group_dead([sq_repair_ultra_reinf_support2, sq_repair_ultra_reinf_support2a]))
    place_group([sq_repair_ultra_reinf_support3a, sq_repair_ultra_reinf_ammo])
    sleep_until(group_dead([sq_repair_ultra_reinf_support3, sq_repair_ultra_reinf_support3a, sq_repair_ultra_reinf_ammo]))
    fight([sq_tank_taken_middle_center_hold, sq_tank_taken_middle_center_hold_named, sq_tank_taken_exit])
    fight([sq_tank_taken_bossroom_anchor, sq_tank_taken_bossroom_fodder, sq_tank_cabal_bossroom_defenders])
    wait_fall(sq_repair_ultra_gladiator__ultra_gladiator)
    repair_done = true

def repair_cleared():
    return repair_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_tank_taken_upper.area_entered()

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_tank_taken_upper.area_passed()
