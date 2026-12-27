# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es$W$W\enc_hypogeum_portal3_com01.es
#
# The Hypogeum: the encounter of phase_hypogeum and phase_boss, in the bundle
# enc_hypogeum_portal3_com01 (slice set 88). Authored from the row names alone (no
# capture, no script of ours for the base world): the entry squads, the warped-in
# Vex, the bouncers, the sacrifice squads, the Vex and Taken at the gate, the
# boss's intro and named knight, five polyp groups (each a Vex squad with a
# minotaur member and a Taken squad) and the boss with its hydra member. The
# order inside each phase is ours (the rows give none); the boss's triggers
# (pt_approach_boss_1 and 2, pt_start_boss) are waited on in the order of their
# names. Not written: the Vex clouds and warp gate (vexcloud_adds*, vex_warp_gate),
# the titan spawn-in, the hop-ons, the filters, the containment wall and Vex
# blocks, the turrets, the blight and polyp prefabs, the cheese test monitor,
# the AI objectives, the kill volumes and the props.

@activity_bundle("enc_hypogeum_portal3_com01")
bool entry_done = false
bool boss_done = false
squad sq_entry_probe
squad sq_entry_anchor
squad sq_entry_upper
squad sq_bouncer360
squad sq_initial_sac
squad sq_sac_1
squad sq_sac_2
squad sq_ammo
squad sq_ammo_1
squad sq_vex_warped
squad sq_vex_warped_1
squad sq_vex_warped_2
squad sq_vex_warped_3
squad sq_vex_warped_4
squad sq_vex_warped_5
squad sq_back_bouncer
squad sq_hypo_vex_intro
squad sq_hypo_vex_gate
squad sq_hypo_taken_mid
squad sq_hypo_taken_right
squad sq_hypo_taken_left
squad sq_hypo_taken_sniper
squad sq_boss_intro01
squad sq_boss_intro02
squad sq_named_knight
squad sq_boss
squad sq_polyp_hypo_vex_a
squad_member sq_polyp_hypo_vex_a__minotaur
squad sq_polyp_hypo_taken_a
squad sq_polyp_hypo_vex_b_1
squad_member sq_polyp_hypo_vex_b_1__minotaur
squad sq_polyp_hypo_taken_b_1
squad sq_polyp_hypo_vex_b_2
squad_member sq_polyp_hypo_vex_b_2__minotaur
squad sq_polyp_hypo_taken_b_2
squad sq_polyp_hypo_vex_c_1
squad_member sq_polyp_hypo_vex_c_1__minotaur
squad sq_polyp_hypo_taken_c_1
squad sq_polyp_hypo_vex_c_2
squad_member sq_polyp_hypo_vex_c_2__minotaur
squad sq_polyp_hypo_taken_c_2
squad sq_polyp_hypo_vex_d_1
squad_member sq_polyp_hypo_vex_d_1__minotaur
squad sq_polyp_hypo_taken_d_1
squad sq_polyp_hypo_vex_d_2
squad_member sq_polyp_hypo_vex_d_2__minotaur
squad sq_polyp_hypo_taken_d_2
squad sq_polyp_hypo_vex_e
squad_member sq_polyp_hypo_vex_e__minotaur
squad sq_polyp_hypo_taken_e
squad_member sq_boss__ultra_hydra
trigger_volume tv_start_boss
player_trigger pt_start_boss bind(tv_start_boss)
trigger_volume tv_approach_boss_1
player_trigger pt_approach_boss_1 bind(tv_approach_boss_1)
trigger_volume tv_approach_boss_2
player_trigger pt_approach_boss_2 bind(tv_approach_boss_2)
mars_portal_3_com01_squadwait cw_0
mars_portal_3_com01_squadwait cw_1
mars_portal_3_com01_squadwait cw_2
mars_portal_3_com01_squadwait cw_3
mars_portal_3_com01_squadwait cw_4
mars_portal_3_com01_squadwait cw_5
mars_portal_3_com01_squadwait cw_6
mars_portal_3_com01_squadwait cw_7
mars_portal_3_com01_squadwait cw_8
mars_portal_3_com01_squadwait cw_9
mars_portal_3_com01_squadwait cw_10
mars_portal_3_com01_squadwait cw_11
mars_portal_3_com01_squadwait cw_12
mars_portal_3_com01_squadwait cw_13
mars_portal_3_com01_squadwait cw_14
mars_portal_3_com01_squadwait cw_15
mars_portal_3_com01_squadwait cw_16
mars_portal_3_com01_squadwait cw_17
mars_portal_3_com01_squadwait cw_18
mars_portal_3_com01_squadwait cw_19
mars_portal_3_com01_squadwait cw_20
mars_portal_3_com01_squadwait cw_21
mars_portal_3_com01_squadwait cw_22
mars_portal_3_com01_squadwait cw_23
mars_portal_3_com01_squadwait cw_24
mars_portal_3_com01_squadwait cw_25
mars_portal_3_com01_squadwait cw_26
mars_portal_3_com01_squadwait cw_29
mars_portal_3_com01_squadwait cw_30
mars_portal_3_com01_squadwait cw_33
mars_portal_3_com01_squadwait cw_34
mars_portal_3_com01_squadwait cw_37
mars_portal_3_com01_squadwait cw_38
mars_portal_3_com01_squadwait cw_39
mars_portal_3_com01_squadwait cw_40

# The wait on a squad (ours, see mars_portal_3_com01_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
object vex_warp_gate_portal_a_1
encounter_handle bundle_9c8b7f92  # recorded sequences
def carry_mark(sq):
    if sq == sq_entry_probe:
        cw_0.mark()
    if sq == sq_entry_anchor:
        cw_1.mark()
    if sq == sq_entry_upper:
        cw_2.mark()
    if sq == sq_bouncer360:
        cw_3.mark()
    if sq == sq_initial_sac:
        cw_4.mark()
    if sq == sq_sac_1:
        cw_5.mark()
    if sq == sq_sac_2:
        cw_6.mark()
    if sq == sq_ammo:
        cw_7.mark()
    if sq == sq_ammo_1:
        cw_8.mark()
    if sq == sq_vex_warped:
        cw_9.mark()
    if sq == sq_vex_warped_1:
        cw_10.mark()
    if sq == sq_vex_warped_2:
        cw_11.mark()
    if sq == sq_vex_warped_3:
        cw_12.mark()
    if sq == sq_vex_warped_4:
        cw_13.mark()
    if sq == sq_vex_warped_5:
        cw_14.mark()
    if sq == sq_back_bouncer:
        cw_15.mark()
    if sq == sq_hypo_vex_intro:
        cw_16.mark()
    if sq == sq_hypo_vex_gate:
        cw_17.mark()
    if sq == sq_hypo_taken_mid:
        cw_18.mark()
    if sq == sq_hypo_taken_right:
        cw_19.mark()
    if sq == sq_hypo_taken_left:
        cw_20.mark()
    if sq == sq_hypo_taken_sniper:
        cw_21.mark()
    if sq == sq_boss_intro01:
        cw_22.mark()
    if sq == sq_boss_intro02:
        cw_23.mark()
    if sq == sq_named_knight:
        cw_24.mark()
    if sq == sq_polyp_hypo_vex_a:
        cw_25.mark()
    if sq == sq_polyp_hypo_taken_a:
        cw_26.mark()
    if sq == sq_polyp_hypo_vex_b_2:
        cw_29.mark()
    if sq == sq_polyp_hypo_taken_b_2:
        cw_30.mark()
    if sq == sq_polyp_hypo_vex_c_2:
        cw_33.mark()
    if sq == sq_polyp_hypo_taken_c_2:
        cw_34.mark()
    if sq == sq_polyp_hypo_vex_d_2:
        cw_37.mark()
    if sq == sq_polyp_hypo_taken_d_2:
        cw_38.mark()
    if sq == sq_polyp_hypo_vex_e:
        cw_39.mark()
    if sq == sq_polyp_hypo_taken_e:
        cw_40.mark()
    pass

def squad_gone(sq):
    if sq == sq_entry_probe:
        return cw_0.gone(sq_entry_probe, "sq_entry_probe", false, "")
    if sq == sq_entry_anchor:
        return cw_1.gone(sq_entry_anchor, "sq_entry_anchor", false, "")
    if sq == sq_entry_upper:
        return cw_2.gone(sq_entry_upper, "sq_entry_upper", false, "")
    if sq == sq_bouncer360:
        return cw_3.gone(sq_bouncer360, "sq_bouncer360", false, "")
    if sq == sq_initial_sac:
        return cw_4.gone(sq_initial_sac, "sq_initial_sac", false, "")
    if sq == sq_sac_1:
        return cw_5.gone(sq_sac_1, "sq_sac_1", false, "")
    if sq == sq_sac_2:
        return cw_6.gone(sq_sac_2, "sq_sac_2", false, "")
    if sq == sq_ammo:
        return cw_7.gone(sq_ammo, "sq_ammo", false, "")
    if sq == sq_ammo_1:
        return cw_8.gone(sq_ammo_1, "sq_ammo_1", false, "")
    if sq == sq_vex_warped:
        return cw_9.gone(sq_vex_warped, "sq_vex_warped", false, "")
    if sq == sq_vex_warped_1:
        return cw_10.gone(sq_vex_warped_1, "sq_vex_warped_1", false, "")
    if sq == sq_vex_warped_2:
        return cw_11.gone(sq_vex_warped_2, "sq_vex_warped_2", false, "")
    if sq == sq_vex_warped_3:
        return cw_12.gone(sq_vex_warped_3, "sq_vex_warped_3", false, "")
    if sq == sq_vex_warped_4:
        return cw_13.gone(sq_vex_warped_4, "sq_vex_warped_4", false, "")
    if sq == sq_vex_warped_5:
        return cw_14.gone(sq_vex_warped_5, "sq_vex_warped_5", false, "")
    if sq == sq_back_bouncer:
        return cw_15.gone(sq_back_bouncer, "sq_back_bouncer", false, "")
    if sq == sq_hypo_vex_intro:
        return cw_16.gone(sq_hypo_vex_intro, "sq_hypo_vex_intro", false, "")
    if sq == sq_hypo_vex_gate:
        return cw_17.gone(sq_hypo_vex_gate, "sq_hypo_vex_gate", false, "")
    if sq == sq_hypo_taken_mid:
        return cw_18.gone(sq_hypo_taken_mid, "sq_hypo_taken_mid", false, "")
    if sq == sq_hypo_taken_right:
        return cw_19.gone(sq_hypo_taken_right, "sq_hypo_taken_right", false, "")
    if sq == sq_hypo_taken_left:
        return cw_20.gone(sq_hypo_taken_left, "sq_hypo_taken_left", false, "")
    if sq == sq_hypo_taken_sniper:
        return cw_21.gone(sq_hypo_taken_sniper, "sq_hypo_taken_sniper", false, "")
    if sq == sq_boss_intro01:
        return cw_22.gone(sq_boss_intro01, "sq_boss_intro01", false, "")
    if sq == sq_boss_intro02:
        return cw_23.gone(sq_boss_intro02, "sq_boss_intro02", false, "")
    if sq == sq_named_knight:
        return cw_24.gone(sq_named_knight, "sq_named_knight", false, "")
    if sq == sq_polyp_hypo_vex_a:
        return cw_25.gone(sq_polyp_hypo_vex_a, "sq_polyp_hypo_vex_a", false, "")
    if sq == sq_polyp_hypo_taken_a:
        return cw_26.gone(sq_polyp_hypo_taken_a, "sq_polyp_hypo_taken_a", false, "")
    if sq == sq_polyp_hypo_vex_b_2:
        return cw_29.gone(sq_polyp_hypo_vex_b_2, "sq_polyp_hypo_vex_b_2", false, "")
    if sq == sq_polyp_hypo_taken_b_2:
        return cw_30.gone(sq_polyp_hypo_taken_b_2, "sq_polyp_hypo_taken_b_2", false, "")
    if sq == sq_polyp_hypo_vex_c_2:
        return cw_33.gone(sq_polyp_hypo_vex_c_2, "sq_polyp_hypo_vex_c_2", false, "")
    if sq == sq_polyp_hypo_taken_c_2:
        return cw_34.gone(sq_polyp_hypo_taken_c_2, "sq_polyp_hypo_taken_c_2", false, "")
    if sq == sq_polyp_hypo_vex_d_2:
        return cw_37.gone(sq_polyp_hypo_vex_d_2, "sq_polyp_hypo_vex_d_2", false, "")
    if sq == sq_polyp_hypo_taken_d_2:
        return cw_38.gone(sq_polyp_hypo_taken_d_2, "sq_polyp_hypo_taken_d_2", false, "")
    if sq == sq_polyp_hypo_vex_e:
        return cw_39.gone(sq_polyp_hypo_vex_e, "sq_polyp_hypo_vex_e", false, "")
    if sq == sq_polyp_hypo_taken_e:
        return cw_40.gone(sq_polyp_hypo_taken_e, "sq_polyp_hypo_taken_e", false, "")
    return sq.alive_count() == 0

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_entry_upper:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bouncer360:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_initial_sac:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ammo:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ammo_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_back_bouncer:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hypo_vex_gate:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hypo_taken_mid:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hypo_taken_right:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hypo_taken_left:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_intro01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_intro02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_named_knight:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_polyp_hypo_vex_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_polyp_hypo_taken_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_polyp_hypo_vex_b_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_polyp_hypo_taken_b_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_polyp_hypo_vex_c_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_polyp_hypo_taken_c_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_polyp_hypo_vex_d_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_polyp_hypo_taken_d_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_polyp_hypo_vex_e:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_polyp_hypo_taken_e:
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
    if sq == sq_entry_probe:
        return cw_0.still_for()
    if sq == sq_entry_anchor:
        return cw_1.still_for()
    if sq == sq_entry_upper:
        return cw_2.still_for()
    if sq == sq_bouncer360:
        return cw_3.still_for()
    if sq == sq_initial_sac:
        return cw_4.still_for()
    if sq == sq_sac_1:
        return cw_5.still_for()
    if sq == sq_sac_2:
        return cw_6.still_for()
    if sq == sq_ammo:
        return cw_7.still_for()
    if sq == sq_ammo_1:
        return cw_8.still_for()
    if sq == sq_vex_warped:
        return cw_9.still_for()
    if sq == sq_vex_warped_1:
        return cw_10.still_for()
    if sq == sq_vex_warped_2:
        return cw_11.still_for()
    if sq == sq_vex_warped_3:
        return cw_12.still_for()
    if sq == sq_vex_warped_4:
        return cw_13.still_for()
    if sq == sq_vex_warped_5:
        return cw_14.still_for()
    if sq == sq_back_bouncer:
        return cw_15.still_for()
    if sq == sq_hypo_vex_intro:
        return cw_16.still_for()
    if sq == sq_hypo_vex_gate:
        return cw_17.still_for()
    if sq == sq_hypo_taken_mid:
        return cw_18.still_for()
    if sq == sq_hypo_taken_right:
        return cw_19.still_for()
    if sq == sq_hypo_taken_left:
        return cw_20.still_for()
    if sq == sq_hypo_taken_sniper:
        return cw_21.still_for()
    if sq == sq_boss_intro01:
        return cw_22.still_for()
    if sq == sq_boss_intro02:
        return cw_23.still_for()
    if sq == sq_named_knight:
        return cw_24.still_for()
    if sq == sq_polyp_hypo_vex_a:
        return cw_25.still_for()
    if sq == sq_polyp_hypo_taken_a:
        return cw_26.still_for()
    if sq == sq_polyp_hypo_vex_b_2:
        return cw_29.still_for()
    if sq == sq_polyp_hypo_taken_b_2:
        return cw_30.still_for()
    if sq == sq_polyp_hypo_vex_c_2:
        return cw_33.still_for()
    if sq == sq_polyp_hypo_taken_c_2:
        return cw_34.still_for()
    if sq == sq_polyp_hypo_vex_d_2:
        return cw_37.still_for()
    if sq == sq_polyp_hypo_taken_d_2:
        return cw_38.still_for()
    if sq == sq_polyp_hypo_vex_e:
        return cw_39.still_for()
    if sq == sq_polyp_hypo_taken_e:
        return cw_40.still_for()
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
        held = cw_0.observe(sq_entry_probe, "sq_entry_probe", false, "") or held
        held = cw_1.observe(sq_entry_anchor, "sq_entry_anchor", false, "") or held
        held = cw_2.observe(sq_entry_upper, "sq_entry_upper", false, "") or held
        held = cw_3.observe(sq_bouncer360, "sq_bouncer360", false, "") or held
        held = cw_4.observe(sq_initial_sac, "sq_initial_sac", false, "") or held
        held = cw_5.observe(sq_sac_1, "sq_sac_1", false, "") or held
        held = cw_6.observe(sq_sac_2, "sq_sac_2", false, "") or held
        held = cw_7.observe(sq_ammo, "sq_ammo", false, "") or held
        held = cw_8.observe(sq_ammo_1, "sq_ammo_1", false, "") or held
        held = cw_9.observe(sq_vex_warped, "sq_vex_warped", false, "") or held
        held = cw_10.observe(sq_vex_warped_1, "sq_vex_warped_1", false, "") or held
        held = cw_11.observe(sq_vex_warped_2, "sq_vex_warped_2", false, "") or held
        held = cw_12.observe(sq_vex_warped_3, "sq_vex_warped_3", false, "") or held
        held = cw_13.observe(sq_vex_warped_4, "sq_vex_warped_4", false, "") or held
        held = cw_14.observe(sq_vex_warped_5, "sq_vex_warped_5", false, "") or held
        held = cw_15.observe(sq_back_bouncer, "sq_back_bouncer", false, "") or held
        held = cw_16.observe(sq_hypo_vex_intro, "sq_hypo_vex_intro", false, "") or held
        held = cw_17.observe(sq_hypo_vex_gate, "sq_hypo_vex_gate", false, "") or held
        held = cw_18.observe(sq_hypo_taken_mid, "sq_hypo_taken_mid", false, "") or held
        held = cw_19.observe(sq_hypo_taken_right, "sq_hypo_taken_right", false, "") or held
        held = cw_20.observe(sq_hypo_taken_left, "sq_hypo_taken_left", false, "") or held
        held = cw_21.observe(sq_hypo_taken_sniper, "sq_hypo_taken_sniper", false, "") or held
        held = cw_22.observe(sq_boss_intro01, "sq_boss_intro01", false, "") or held
        held = cw_23.observe(sq_boss_intro02, "sq_boss_intro02", false, "") or held
        held = cw_24.observe(sq_named_knight, "sq_named_knight", false, "") or held
        held = cw_25.observe(sq_polyp_hypo_vex_a, "sq_polyp_hypo_vex_a", false, "") or held
        held = cw_26.observe(sq_polyp_hypo_taken_a, "sq_polyp_hypo_taken_a", false, "") or held
        held = cw_29.observe(sq_polyp_hypo_vex_b_2, "sq_polyp_hypo_vex_b_2", false, "") or held
        held = cw_30.observe(sq_polyp_hypo_taken_b_2, "sq_polyp_hypo_taken_b_2", false, "") or held
        held = cw_33.observe(sq_polyp_hypo_vex_c_2, "sq_polyp_hypo_vex_c_2", false, "") or held
        held = cw_34.observe(sq_polyp_hypo_taken_c_2, "sq_polyp_hypo_taken_c_2", false, "") or held
        held = cw_37.observe(sq_polyp_hypo_vex_d_2, "sq_polyp_hypo_vex_d_2", false, "") or held
        held = cw_38.observe(sq_polyp_hypo_taken_d_2, "sq_polyp_hypo_taken_d_2", false, "") or held
        held = cw_39.observe(sq_polyp_hypo_vex_e, "sq_polyp_hypo_vex_e", false, "") or held
        held = cw_40.observe(sq_polyp_hypo_taken_e, "sq_polyp_hypo_taken_e", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mars_portal_3_com01: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_29.pending() or cw_30.pending() or cw_33.pending() or cw_34.pending() or cw_37.pending() or cw_38.pending() or cw_39.pending() or cw_40.pending():
            if idle_after([sq_entry_probe, sq_entry_anchor, sq_entry_upper, sq_bouncer360, sq_initial_sac, sq_sac_1, sq_sac_2, sq_ammo, sq_ammo_1, sq_vex_warped, sq_vex_warped_1, sq_vex_warped_2, sq_vex_warped_3, sq_vex_warped_4, sq_vex_warped_5, sq_back_bouncer, sq_hypo_vex_intro, sq_hypo_vex_gate, sq_hypo_taken_mid, sq_hypo_taken_right, sq_hypo_taken_left, sq_hypo_taken_sniper, sq_boss_intro01, sq_boss_intro02, sq_named_knight, sq_polyp_hypo_vex_a, sq_polyp_hypo_taken_a, sq_polyp_hypo_vex_b_2, sq_polyp_hypo_taken_b_2, sq_polyp_hypo_vex_c_2, sq_polyp_hypo_taken_c_2, sq_polyp_hypo_vex_d_2, sq_polyp_hypo_taken_d_2, sq_polyp_hypo_vex_e, sq_polyp_hypo_taken_e], []) > 0:
                cw_0.give_up("sq_entry_probe", sq_entry_probe, false)
                cw_1.give_up("sq_entry_anchor", sq_entry_anchor, false)
                cw_2.give_up("sq_entry_upper", sq_entry_upper, true)
                cw_3.give_up("sq_bouncer360", sq_bouncer360, true)
                cw_4.give_up("sq_initial_sac", sq_initial_sac, true)
                cw_5.give_up("sq_sac_1", sq_sac_1, false)
                cw_6.give_up("sq_sac_2", sq_sac_2, false)
                cw_7.give_up("sq_ammo", sq_ammo, true)
                cw_8.give_up("sq_ammo_1", sq_ammo_1, true)
                cw_9.give_up("sq_vex_warped", sq_vex_warped, false)
                cw_10.give_up("sq_vex_warped_1", sq_vex_warped_1, false)
                cw_11.give_up("sq_vex_warped_2", sq_vex_warped_2, false)
                cw_12.give_up("sq_vex_warped_3", sq_vex_warped_3, false)
                cw_13.give_up("sq_vex_warped_4", sq_vex_warped_4, false)
                cw_14.give_up("sq_vex_warped_5", sq_vex_warped_5, false)
                cw_15.give_up("sq_back_bouncer", sq_back_bouncer, true)
                cw_16.give_up("sq_hypo_vex_intro", sq_hypo_vex_intro, false)
                cw_17.give_up("sq_hypo_vex_gate", sq_hypo_vex_gate, true)
                cw_18.give_up("sq_hypo_taken_mid", sq_hypo_taken_mid, true)
                cw_19.give_up("sq_hypo_taken_right", sq_hypo_taken_right, true)
                cw_20.give_up("sq_hypo_taken_left", sq_hypo_taken_left, true)
                cw_21.give_up("sq_hypo_taken_sniper", sq_hypo_taken_sniper, false)
                cw_22.give_up("sq_boss_intro01", sq_boss_intro01, true)
                cw_23.give_up("sq_boss_intro02", sq_boss_intro02, true)
                cw_24.give_up("sq_named_knight", sq_named_knight, true)
                cw_25.give_up("sq_polyp_hypo_vex_a", sq_polyp_hypo_vex_a, true)
                cw_26.give_up("sq_polyp_hypo_taken_a", sq_polyp_hypo_taken_a, true)
                cw_29.give_up("sq_polyp_hypo_vex_b_2", sq_polyp_hypo_vex_b_2, true)
                cw_30.give_up("sq_polyp_hypo_taken_b_2", sq_polyp_hypo_taken_b_2, true)
                cw_33.give_up("sq_polyp_hypo_vex_c_2", sq_polyp_hypo_vex_c_2, true)
                cw_34.give_up("sq_polyp_hypo_taken_c_2", sq_polyp_hypo_taken_c_2, true)
                cw_37.give_up("sq_polyp_hypo_vex_d_2", sq_polyp_hypo_vex_d_2, true)
                cw_38.give_up("sq_polyp_hypo_taken_d_2", sq_polyp_hypo_taken_d_2, true)
                cw_39.give_up("sq_polyp_hypo_vex_e", sq_polyp_hypo_vex_e, true)
                cw_40.give_up("sq_polyp_hypo_taken_e", sq_polyp_hypo_taken_e, true)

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

def begin_entry():
    sc_entry.wake()

script sc_entry():
    fight([sq_entry_probe, sq_entry_anchor, sq_entry_upper])
    fight([sq_bouncer360, sq_initial_sac, sq_sac_1, sq_sac_2, sq_ammo, sq_ammo_1])
    fight([sq_vex_warped, sq_vex_warped_1, sq_vex_warped_2, sq_vex_warped_3, sq_vex_warped_4, sq_vex_warped_5])
    place_group([sq_back_bouncer, sq_hypo_vex_intro, sq_hypo_vex_gate])
    place_group([sq_hypo_taken_mid])
    sleep_until_timeout(group_dead([sq_hypo_vex_intro, sq_hypo_vex_gate]), 5)  # read from recordings of the original: the spacing of one recording
    place_group([sq_hypo_taken_right, sq_hypo_taken_left])
    sleep_until(group_dead([sq_back_bouncer, sq_hypo_vex_intro, sq_hypo_vex_gate]))
    place_group([sq_hypo_taken_sniper])
    sleep_until(group_dead([sq_hypo_taken_mid, sq_hypo_taken_right, sq_hypo_taken_left, sq_hypo_taken_sniper]))
    entry_done = true

def entry_cleared():
    return entry_done

def begin_boss():
    sc_boss.wake()

# The party approaches (two volumes), the intro squads and the named knight come,
# the polyp groups fall one after another, then the boss is placed on its start
# volume and waited on through its hydra member.
script sc_boss():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from the tester's run
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_approach_boss_1.reset()
    pt_approach_boss_2.reset()
    pt_start_boss.reset()
    sleep_until(pt_approach_boss_1.is_triggered())
    fight([sq_boss_intro01, sq_boss_intro02])
    sleep_until(pt_approach_boss_2.is_triggered())
    fight([sq_named_knight])
    place_group([sq_polyp_hypo_vex_a, sq_polyp_hypo_taken_a])
    place_group([sq_polyp_hypo_vex_b_2])
    place_group([sq_polyp_hypo_taken_b_2])
    sleep_until(group_dead([sq_polyp_hypo_vex_a, sq_polyp_hypo_taken_a]))
    sleep_until(group_dead([sq_polyp_hypo_vex_b_2, sq_polyp_hypo_taken_b_2]))
    fight([sq_polyp_hypo_vex_c_2, sq_polyp_hypo_taken_c_2])
    fight([sq_polyp_hypo_vex_d_2, sq_polyp_hypo_taken_d_2])
    fight([sq_polyp_hypo_vex_e, sq_polyp_hypo_taken_e])
    sleep_until(pt_start_boss.is_triggered())
    place_group([sq_boss])
    wait_fall(sq_boss__ultra_hydra)
    boss_done = true

def boss_dead():
    return boss_done

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    vex_warp_gate_portal_a_1.create()

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_entry_probe.area_passed()

@startup()
script sc_area():
    make_area()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(sq_hypo_taken_right.was_reported_alive())
    sleep_until(sq_hypo_taken_right.alive_count() == 0)
    sleep(1)
    bundle_9c8b7f92.seq_mars_portal3_cue2.cue_start()

@startup()
script seq_cue_2():
    sleep_until(sq_boss__ultra_hydra.was_reported_alive())
    bundle_9c8b7f92.seq_mars_portal3_cue2.cue_mask(2)
# end of recorded sequences
