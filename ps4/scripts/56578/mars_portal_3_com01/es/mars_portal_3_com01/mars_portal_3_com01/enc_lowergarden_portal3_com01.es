# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mars_portal_3_com01\mars_portal_3_com01\enc_lowergarden_portal3_com01.es
#
# The lower garden: the encounter of phase_lowergarden, in the bundle
# enc_lowergarden_portal3_com01 (slice set 104). Authored from the row names alone (no
# capture, no script of ours for the base world): the first Vex (four squads and a
# sniper), the harpies and snipers, the Taken (base, sniper, centre, left, right and
# their turrets), the polyps (a, and b with turrets, stealth squads and snipers),
# the two blight bosses, the exits c, d and e (d_1 has a minotaur member) and the two
# named blight squads, and the seven volumes (the gate, the approach, two
# entrances, the centre and two exits). Which squads go with which of the phase's
# objectives, and the order, are ours; the volumes are waited on in the order of
# their names. Not written: the doors (devices d_original_door and d_taken_door,
# objects o_lowergarden_door*), the blight and polyp prefabs, the AI objectives,
# the squad groups (the rows list no children), the kill volumes and the props.

@activity_bundle("enc_lowergarden_portal3_com01")
bool lower_done = false
bool taken_kill_done = false
bool taken_polyps_done = false
bool taken_boss_done = false
squad sq_harpy_right
squad sq_harpy_left
squad sq_sniper_right
squad sq_sniper_left
squad sq_initial_vex_left_1
squad sq_initial_vex_left_2
squad sq_initial_vex_right_1
squad sq_initial_vex_right_2
squad sq_initial_vex_sniper
squad sq_initial_taken_base
squad sq_initial_taken_sniper
squad sq_initial_taken_center
squad sq_taken_turret_center
squad sq_initial_taken_left
squad sq_taken_turret_left
squad sq_initial_taken_right
squad sq_taken_turret_right
squad sq_taken_polyp_a_1
squad sq_taken_polyp_b_1
squad sq_taken_turret_b_1
squad sq_taken_polyp_b_2
squad sq_taken_turret_b_2
squad sq_taken_polyp_b_3
squad sq_taken_turret_b_3
squad sq_taken_stealth_b_1
squad sq_taken_stealth_b_2
squad sq_taken_stealth_b_3
squad sq_taken_sniper_b_1
squad sq_taken_sniper_b_2
squad sq_taken_sniper_b_3
squad sq_taken_blight_boss_1
squad sq_taken_blight_boss_2
squad sq_taken_exit_c_1
squad sq_taken_exit_c_2
squad sq_taken_exit_c_3
squad sq_taken_exit_d_1
squad sq_taken_exit_d_2
squad sq_taken_exit_e_1
squad sq_taken_exit_e_2
squad sq_taken_blight_named_1
squad sq_taken_blight_named_2
squad_member sq_taken_exit_d_1__minotaur
trigger_volume tv_gate
player_trigger pt_gate bind(tv_gate)
trigger_volume tv_lower_approach
player_trigger pt_lower_approach bind(tv_lower_approach)
trigger_volume tv_lower_entrance_1
player_trigger pt_lower_entrance_1 bind(tv_lower_entrance_1)
trigger_volume tv_lower_entrance_2
player_trigger pt_lower_entrance_2 bind(tv_lower_entrance_2)
trigger_volume tv_lower_center
player_trigger pt_lower_center bind(tv_lower_center)
trigger_volume tv_lower_exit_1
player_trigger pt_lower_exit_1 bind(tv_lower_exit_1)
trigger_volume tv_lower_exit_2
player_trigger pt_lower_exit_2 bind(tv_lower_exit_2)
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
mars_portal_3_com01_squadwait cw_26
mars_portal_3_com01_squadwait cw_29
mars_portal_3_com01_squadwait cw_30
mars_portal_3_com01_squadwait cw_32
mars_portal_3_com01_squadwait cw_33
mars_portal_3_com01_squadwait cw_34
mars_portal_3_com01_squadwait cw_35
mars_portal_3_com01_squadwait cw_36
mars_portal_3_com01_squadwait cw_37
mars_portal_3_com01_squadwait cw_38
mars_portal_3_com01_squadwait cw_39
mars_portal_3_com01_squadwait cw_40

# The wait on a squad (ours, see mars_portal_3_com01_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
device d_original_door
device d_taken_door
object o_lowergarden_door
def carry_mark(sq):
    if sq == sq_initial_vex_left_2:
        cw_1.mark()
    if sq == sq_initial_vex_right_1:
        cw_2.mark()
    if sq == sq_initial_vex_right_2:
        cw_3.mark()
    if sq == sq_initial_vex_sniper:
        cw_4.mark()
    if sq == sq_harpy_right:
        cw_5.mark()
    if sq == sq_harpy_left:
        cw_6.mark()
    if sq == sq_sniper_right:
        cw_7.mark()
    if sq == sq_sniper_left:
        cw_8.mark()
    if sq == sq_initial_taken_base:
        cw_9.mark()
    if sq == sq_initial_taken_sniper:
        cw_10.mark()
    if sq == sq_initial_taken_center:
        cw_11.mark()
    if sq == sq_taken_turret_center:
        cw_12.mark()
    if sq == sq_initial_taken_left:
        cw_13.mark()
    if sq == sq_taken_turret_left:
        cw_14.mark()
    if sq == sq_initial_taken_right:
        cw_15.mark()
    if sq == sq_taken_turret_right:
        cw_16.mark()
    if sq == sq_taken_polyp_a_1:
        cw_17.mark()
    if sq == sq_taken_polyp_b_1:
        cw_18.mark()
    if sq == sq_taken_turret_b_1:
        cw_19.mark()
    if sq == sq_taken_polyp_b_2:
        cw_20.mark()
    if sq == sq_taken_turret_b_2:
        cw_21.mark()
    if sq == sq_taken_polyp_b_3:
        cw_22.mark()
    if sq == sq_taken_turret_b_3:
        cw_23.mark()
    if sq == sq_taken_stealth_b_1:
        cw_24.mark()
    if sq == sq_taken_stealth_b_3:
        cw_26.mark()
    if sq == sq_taken_sniper_b_3:
        cw_29.mark()
    if sq == sq_taken_blight_boss_1:
        cw_30.mark()
    if sq == sq_taken_exit_c_1:
        cw_32.mark()
    if sq == sq_taken_exit_c_2:
        cw_33.mark()
    if sq == sq_taken_exit_c_3:
        cw_34.mark()
    if sq == sq_taken_exit_d_1:
        cw_35.mark()
    if sq == sq_taken_exit_d_2:
        cw_36.mark()
    if sq == sq_taken_exit_e_1:
        cw_37.mark()
    if sq == sq_taken_exit_e_2:
        cw_38.mark()
    if sq == sq_taken_blight_named_1:
        cw_39.mark()
    if sq == sq_taken_blight_named_2:
        cw_40.mark()
    pass

def squad_gone(sq):
    if sq == sq_initial_vex_left_2:
        return cw_1.gone(sq_initial_vex_left_2, "sq_initial_vex_left_2", false, "")
    if sq == sq_initial_vex_right_1:
        return cw_2.gone(sq_initial_vex_right_1, "sq_initial_vex_right_1", false, "")
    if sq == sq_initial_vex_right_2:
        return cw_3.gone(sq_initial_vex_right_2, "sq_initial_vex_right_2", false, "")
    if sq == sq_initial_vex_sniper:
        return cw_4.gone(sq_initial_vex_sniper, "sq_initial_vex_sniper", false, "")
    if sq == sq_harpy_right:
        return cw_5.gone(sq_harpy_right, "sq_harpy_right", false, "")
    if sq == sq_harpy_left:
        return cw_6.gone(sq_harpy_left, "sq_harpy_left", false, "")
    if sq == sq_sniper_right:
        return cw_7.gone(sq_sniper_right, "sq_sniper_right", false, "")
    if sq == sq_sniper_left:
        return cw_8.gone(sq_sniper_left, "sq_sniper_left", false, "")
    if sq == sq_initial_taken_base:
        return cw_9.gone(sq_initial_taken_base, "sq_initial_taken_base", false, "")
    if sq == sq_initial_taken_sniper:
        return cw_10.gone(sq_initial_taken_sniper, "sq_initial_taken_sniper", false, "")
    if sq == sq_initial_taken_center:
        return cw_11.gone(sq_initial_taken_center, "sq_initial_taken_center", false, "")
    if sq == sq_taken_turret_center:
        return cw_12.gone(sq_taken_turret_center, "sq_taken_turret_center", false, "")
    if sq == sq_initial_taken_left:
        return cw_13.gone(sq_initial_taken_left, "sq_initial_taken_left", false, "")
    if sq == sq_taken_turret_left:
        return cw_14.gone(sq_taken_turret_left, "sq_taken_turret_left", false, "")
    if sq == sq_initial_taken_right:
        return cw_15.gone(sq_initial_taken_right, "sq_initial_taken_right", false, "")
    if sq == sq_taken_turret_right:
        return cw_16.gone(sq_taken_turret_right, "sq_taken_turret_right", false, "")
    if sq == sq_taken_polyp_a_1:
        return cw_17.gone(sq_taken_polyp_a_1, "sq_taken_polyp_a_1", false, "")
    if sq == sq_taken_polyp_b_1:
        return cw_18.gone(sq_taken_polyp_b_1, "sq_taken_polyp_b_1", false, "")
    if sq == sq_taken_turret_b_1:
        return cw_19.gone(sq_taken_turret_b_1, "sq_taken_turret_b_1", false, "")
    if sq == sq_taken_polyp_b_2:
        return cw_20.gone(sq_taken_polyp_b_2, "sq_taken_polyp_b_2", false, "")
    if sq == sq_taken_turret_b_2:
        return cw_21.gone(sq_taken_turret_b_2, "sq_taken_turret_b_2", false, "")
    if sq == sq_taken_polyp_b_3:
        return cw_22.gone(sq_taken_polyp_b_3, "sq_taken_polyp_b_3", false, "")
    if sq == sq_taken_turret_b_3:
        return cw_23.gone(sq_taken_turret_b_3, "sq_taken_turret_b_3", false, "")
    if sq == sq_taken_stealth_b_1:
        return cw_24.gone(sq_taken_stealth_b_1, "sq_taken_stealth_b_1", false, "")
    if sq == sq_taken_stealth_b_3:
        return cw_26.gone(sq_taken_stealth_b_3, "sq_taken_stealth_b_3", false, "")
    if sq == sq_taken_sniper_b_3:
        return cw_29.gone(sq_taken_sniper_b_3, "sq_taken_sniper_b_3", false, "")
    if sq == sq_taken_blight_boss_1:
        return cw_30.gone(sq_taken_blight_boss_1, "sq_taken_blight_boss_1", false, "")
    if sq == sq_taken_exit_c_1:
        return cw_32.gone(sq_taken_exit_c_1, "sq_taken_exit_c_1", false, "")
    if sq == sq_taken_exit_c_2:
        return cw_33.gone(sq_taken_exit_c_2, "sq_taken_exit_c_2", false, "")
    if sq == sq_taken_exit_c_3:
        return cw_34.gone(sq_taken_exit_c_3, "sq_taken_exit_c_3", false, "")
    if sq == sq_taken_exit_d_1:
        return cw_35.gone(sq_taken_exit_d_1, "sq_taken_exit_d_1", false, "")
    if sq == sq_taken_exit_d_2:
        return cw_36.gone(sq_taken_exit_d_2, "sq_taken_exit_d_2", false, "")
    if sq == sq_taken_exit_e_1:
        return cw_37.gone(sq_taken_exit_e_1, "sq_taken_exit_e_1", false, "")
    if sq == sq_taken_exit_e_2:
        return cw_38.gone(sq_taken_exit_e_2, "sq_taken_exit_e_2", false, "")
    if sq == sq_taken_blight_named_1:
        return cw_39.gone(sq_taken_blight_named_1, "sq_taken_blight_named_1", false, "")
    if sq == sq_taken_blight_named_2:
        return cw_40.gone(sq_taken_blight_named_2, "sq_taken_blight_named_2", false, "")
    return sq.alive_count() == 0

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_initial_vex_right_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_harpy_right:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_harpy_left:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_initial_taken_base:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_initial_taken_center:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_turret_center:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_initial_taken_left:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_turret_left:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_initial_taken_right:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_turret_right:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_polyp_a_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_polyp_b_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_turret_b_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_polyp_b_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_turret_b_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_polyp_b_3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_turret_b_3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_stealth_b_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_blight_boss_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_exit_c_3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_exit_d_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_exit_e_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_exit_e_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_blight_named_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_blight_named_2:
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
    if sq == sq_initial_vex_left_2:
        return cw_1.still_for()
    if sq == sq_initial_vex_right_1:
        return cw_2.still_for()
    if sq == sq_initial_vex_right_2:
        return cw_3.still_for()
    if sq == sq_initial_vex_sniper:
        return cw_4.still_for()
    if sq == sq_harpy_right:
        return cw_5.still_for()
    if sq == sq_harpy_left:
        return cw_6.still_for()
    if sq == sq_sniper_right:
        return cw_7.still_for()
    if sq == sq_sniper_left:
        return cw_8.still_for()
    if sq == sq_initial_taken_base:
        return cw_9.still_for()
    if sq == sq_initial_taken_sniper:
        return cw_10.still_for()
    if sq == sq_initial_taken_center:
        return cw_11.still_for()
    if sq == sq_taken_turret_center:
        return cw_12.still_for()
    if sq == sq_initial_taken_left:
        return cw_13.still_for()
    if sq == sq_taken_turret_left:
        return cw_14.still_for()
    if sq == sq_initial_taken_right:
        return cw_15.still_for()
    if sq == sq_taken_turret_right:
        return cw_16.still_for()
    if sq == sq_taken_polyp_a_1:
        return cw_17.still_for()
    if sq == sq_taken_polyp_b_1:
        return cw_18.still_for()
    if sq == sq_taken_turret_b_1:
        return cw_19.still_for()
    if sq == sq_taken_polyp_b_2:
        return cw_20.still_for()
    if sq == sq_taken_turret_b_2:
        return cw_21.still_for()
    if sq == sq_taken_polyp_b_3:
        return cw_22.still_for()
    if sq == sq_taken_turret_b_3:
        return cw_23.still_for()
    if sq == sq_taken_stealth_b_1:
        return cw_24.still_for()
    if sq == sq_taken_stealth_b_3:
        return cw_26.still_for()
    if sq == sq_taken_sniper_b_3:
        return cw_29.still_for()
    if sq == sq_taken_blight_boss_1:
        return cw_30.still_for()
    if sq == sq_taken_exit_c_1:
        return cw_32.still_for()
    if sq == sq_taken_exit_c_2:
        return cw_33.still_for()
    if sq == sq_taken_exit_c_3:
        return cw_34.still_for()
    if sq == sq_taken_exit_d_1:
        return cw_35.still_for()
    if sq == sq_taken_exit_d_2:
        return cw_36.still_for()
    if sq == sq_taken_exit_e_1:
        return cw_37.still_for()
    if sq == sq_taken_exit_e_2:
        return cw_38.still_for()
    if sq == sq_taken_blight_named_1:
        return cw_39.still_for()
    if sq == sq_taken_blight_named_2:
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
        held = cw_1.observe(sq_initial_vex_left_2, "sq_initial_vex_left_2", false, "") or held
        held = cw_2.observe(sq_initial_vex_right_1, "sq_initial_vex_right_1", false, "") or held
        held = cw_3.observe(sq_initial_vex_right_2, "sq_initial_vex_right_2", false, "") or held
        held = cw_4.observe(sq_initial_vex_sniper, "sq_initial_vex_sniper", false, "") or held
        held = cw_5.observe(sq_harpy_right, "sq_harpy_right", false, "") or held
        held = cw_6.observe(sq_harpy_left, "sq_harpy_left", false, "") or held
        held = cw_7.observe(sq_sniper_right, "sq_sniper_right", false, "") or held
        held = cw_8.observe(sq_sniper_left, "sq_sniper_left", false, "") or held
        held = cw_9.observe(sq_initial_taken_base, "sq_initial_taken_base", false, "") or held
        held = cw_10.observe(sq_initial_taken_sniper, "sq_initial_taken_sniper", false, "") or held
        held = cw_11.observe(sq_initial_taken_center, "sq_initial_taken_center", false, "") or held
        held = cw_12.observe(sq_taken_turret_center, "sq_taken_turret_center", false, "") or held
        held = cw_13.observe(sq_initial_taken_left, "sq_initial_taken_left", false, "") or held
        held = cw_14.observe(sq_taken_turret_left, "sq_taken_turret_left", false, "") or held
        held = cw_15.observe(sq_initial_taken_right, "sq_initial_taken_right", false, "") or held
        held = cw_16.observe(sq_taken_turret_right, "sq_taken_turret_right", false, "") or held
        held = cw_17.observe(sq_taken_polyp_a_1, "sq_taken_polyp_a_1", false, "") or held
        held = cw_18.observe(sq_taken_polyp_b_1, "sq_taken_polyp_b_1", false, "") or held
        held = cw_19.observe(sq_taken_turret_b_1, "sq_taken_turret_b_1", false, "") or held
        held = cw_20.observe(sq_taken_polyp_b_2, "sq_taken_polyp_b_2", false, "") or held
        held = cw_21.observe(sq_taken_turret_b_2, "sq_taken_turret_b_2", false, "") or held
        held = cw_22.observe(sq_taken_polyp_b_3, "sq_taken_polyp_b_3", false, "") or held
        held = cw_23.observe(sq_taken_turret_b_3, "sq_taken_turret_b_3", false, "") or held
        held = cw_24.observe(sq_taken_stealth_b_1, "sq_taken_stealth_b_1", false, "") or held
        held = cw_26.observe(sq_taken_stealth_b_3, "sq_taken_stealth_b_3", false, "") or held
        held = cw_29.observe(sq_taken_sniper_b_3, "sq_taken_sniper_b_3", false, "") or held
        held = cw_30.observe(sq_taken_blight_boss_1, "sq_taken_blight_boss_1", false, "") or held
        held = cw_32.observe(sq_taken_exit_c_1, "sq_taken_exit_c_1", false, "") or held
        held = cw_33.observe(sq_taken_exit_c_2, "sq_taken_exit_c_2", false, "") or held
        held = cw_34.observe(sq_taken_exit_c_3, "sq_taken_exit_c_3", false, "") or held
        held = cw_35.observe(sq_taken_exit_d_1, "sq_taken_exit_d_1", false, "") or held
        held = cw_36.observe(sq_taken_exit_d_2, "sq_taken_exit_d_2", false, "") or held
        held = cw_37.observe(sq_taken_exit_e_1, "sq_taken_exit_e_1", false, "") or held
        held = cw_38.observe(sq_taken_exit_e_2, "sq_taken_exit_e_2", false, "") or held
        held = cw_39.observe(sq_taken_blight_named_1, "sq_taken_blight_named_1", false, "") or held
        held = cw_40.observe(sq_taken_blight_named_2, "sq_taken_blight_named_2", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mars_portal_3_com01: no squad report from the game yet in this world: waits hold")
        if cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_26.pending() or cw_29.pending() or cw_32.pending() or cw_33.pending() or cw_34.pending() or cw_35.pending() or cw_36.pending() or cw_37.pending() or cw_38.pending() or cw_39.pending() or cw_40.pending():
            if idle_after([sq_initial_vex_left_2, sq_initial_vex_right_1, sq_initial_vex_right_2, sq_initial_vex_sniper, sq_harpy_right, sq_harpy_left, sq_sniper_right, sq_sniper_left, sq_initial_taken_base, sq_initial_taken_sniper, sq_initial_taken_center, sq_taken_turret_center, sq_initial_taken_left, sq_taken_turret_left, sq_initial_taken_right, sq_taken_turret_right, sq_taken_polyp_a_1, sq_taken_polyp_b_1, sq_taken_turret_b_1, sq_taken_polyp_b_2, sq_taken_turret_b_2, sq_taken_polyp_b_3, sq_taken_turret_b_3, sq_taken_stealth_b_1, sq_taken_stealth_b_3, sq_taken_sniper_b_3, sq_taken_blight_boss_1, sq_taken_exit_c_1, sq_taken_exit_c_2, sq_taken_exit_c_3, sq_taken_exit_d_1, sq_taken_exit_d_2, sq_taken_exit_e_1, sq_taken_exit_e_2, sq_taken_blight_named_1, sq_taken_blight_named_2], []) > 0:
                cw_1.give_up("sq_initial_vex_left_2", sq_initial_vex_left_2, false)
                cw_2.give_up("sq_initial_vex_right_1", sq_initial_vex_right_1, true)
                cw_3.give_up("sq_initial_vex_right_2", sq_initial_vex_right_2, false)
                cw_4.give_up("sq_initial_vex_sniper", sq_initial_vex_sniper, false)
                cw_5.give_up("sq_harpy_right", sq_harpy_right, true)
                cw_6.give_up("sq_harpy_left", sq_harpy_left, true)
                cw_7.give_up("sq_sniper_right", sq_sniper_right, false)
                cw_8.give_up("sq_sniper_left", sq_sniper_left, false)
                cw_9.give_up("sq_initial_taken_base", sq_initial_taken_base, true)
                cw_10.give_up("sq_initial_taken_sniper", sq_initial_taken_sniper, false)
                cw_11.give_up("sq_initial_taken_center", sq_initial_taken_center, true)
                cw_12.give_up("sq_taken_turret_center", sq_taken_turret_center, true)
                cw_13.give_up("sq_initial_taken_left", sq_initial_taken_left, true)
                cw_14.give_up("sq_taken_turret_left", sq_taken_turret_left, true)
                cw_15.give_up("sq_initial_taken_right", sq_initial_taken_right, true)
                cw_16.give_up("sq_taken_turret_right", sq_taken_turret_right, true)
                cw_17.give_up("sq_taken_polyp_a_1", sq_taken_polyp_a_1, true)
                cw_18.give_up("sq_taken_polyp_b_1", sq_taken_polyp_b_1, true)
                cw_19.give_up("sq_taken_turret_b_1", sq_taken_turret_b_1, true)
                cw_20.give_up("sq_taken_polyp_b_2", sq_taken_polyp_b_2, true)
                cw_21.give_up("sq_taken_turret_b_2", sq_taken_turret_b_2, true)
                cw_22.give_up("sq_taken_polyp_b_3", sq_taken_polyp_b_3, true)
                cw_23.give_up("sq_taken_turret_b_3", sq_taken_turret_b_3, true)
                cw_24.give_up("sq_taken_stealth_b_1", sq_taken_stealth_b_1, true)
                cw_26.give_up("sq_taken_stealth_b_3", sq_taken_stealth_b_3, false)
                cw_29.give_up("sq_taken_sniper_b_3", sq_taken_sniper_b_3, false)
                cw_32.give_up("sq_taken_exit_c_1", sq_taken_exit_c_1, false)
                cw_33.give_up("sq_taken_exit_c_2", sq_taken_exit_c_2, false)
                cw_34.give_up("sq_taken_exit_c_3", sq_taken_exit_c_3, true)
                cw_35.give_up("sq_taken_exit_d_1", sq_taken_exit_d_1, true)
                cw_36.give_up("sq_taken_exit_d_2", sq_taken_exit_d_2, false)
                cw_37.give_up("sq_taken_exit_e_1", sq_taken_exit_e_1, true)
                cw_38.give_up("sq_taken_exit_e_2", sq_taken_exit_e_2, true)
                cw_39.give_up("sq_taken_blight_named_1", sq_taken_blight_named_1, true)
                cw_40.give_up("sq_taken_blight_named_2", sq_taken_blight_named_2, true)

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

def begin_lower():
    # Armed before anything waits on it: nothing else resets this trigger, and a trigger nobody armed is never reported (ours).
    pt_gate.reset()
    sc_lower.wake()

script sc_lower():
    pt_lower_approach.reset()
    sleep_until(pt_lower_approach.is_triggered())
    fight([sq_initial_vex_left_2, sq_initial_vex_right_1, sq_initial_vex_right_2, sq_initial_vex_sniper])
    fight([sq_harpy_right, sq_harpy_left, sq_sniper_right, sq_sniper_left])
    lower_done = true

def lower_cleared():
    return lower_done

# The gate objective ends where the party reaches the gate's volume.
def at_gate():
    return pt_gate.is_triggered()

def begin_taken_kill():
    sc_taken_kill.wake()

script sc_taken_kill():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from the tester's run
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_lower_entrance_1.reset()
    pt_lower_entrance_2.reset()
    sleep_until(pt_lower_entrance_1.is_triggered())
    fight([sq_initial_taken_base, sq_initial_taken_sniper, sq_initial_taken_center, sq_taken_turret_center])
    sleep_until(pt_lower_entrance_2.is_triggered())
    fight([sq_initial_taken_left, sq_taken_turret_left, sq_initial_taken_right, sq_taken_turret_right])
    taken_kill_done = true

def taken_kill_cleared():
    return taken_kill_done

def begin_taken_polyps():
    sc_taken_polyps.wake()

script sc_taken_polyps():
    pt_lower_center.reset()
    sleep_until(pt_lower_center.is_triggered())
    fight([sq_taken_polyp_a_1])
    fight([sq_taken_polyp_b_1, sq_taken_turret_b_1, sq_taken_polyp_b_2, sq_taken_turret_b_2, sq_taken_polyp_b_3, sq_taken_turret_b_3])
    fight([sq_taken_stealth_b_1, sq_taken_stealth_b_3, sq_taken_sniper_b_3])
    taken_polyps_done = true

def taken_polyps_cleared():
    return taken_polyps_done

def begin_taken_boss():
    sc_taken_boss.wake()

script sc_taken_boss():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from the tester's run
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_lower_exit_1.reset()
    pt_lower_exit_2.reset()
    sleep_until(pt_lower_exit_1.is_triggered())
    fight([sq_taken_blight_boss_1])
    fight([sq_taken_exit_c_1, sq_taken_exit_c_2, sq_taken_exit_c_3])
    sleep_until(pt_lower_exit_2.is_triggered())
    fight([sq_taken_exit_d_1, sq_taken_exit_d_2, sq_taken_exit_e_1, sq_taken_exit_e_2])
    fight([sq_taken_blight_named_1, sq_taken_blight_named_2])
    taken_boss_done = true

def taken_boss_cleared():
    return taken_boss_done

# recorded opening orders: made as the phase starts, opened at the step below
def make_recorded_1():
    d_original_door.create()
    d_taken_door.create()
    o_lowergarden_door.create()

# recorded opening orders: the rows and that the original opens them are recorded; the moment (this step) is ours
def open_recorded_1():
    d_original_door.set_device_position(1)
    d_taken_door.set_device_position(1)
    o_lowergarden_door.set_device_position(1)
