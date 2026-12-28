# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mars_portal_3_com01\mars_portal_3_com01\enc_uppergarden_portal3_com01.es
#
# The upper garden: the encounter of phase_uppergarden and phase_upper_uppergarden,
# in the bundle enc_uppergarden_portal3_com01 (slice set 200). Authored from the row
# names alone (no capture, no script of ours for the base world): the climb (the
# first Taken and Vex, the hypo, ledge, pit, annex, stair and bottom squads, a
# harpy), the exterior (snipers with jester-major members, supports, turrets,
# polyps and beasts, the blight, two named majors), the turret with its cyclops member
# and minions, and the interior (the necromancer major, the shadows, snipers, exit
# squads and a named necromancer). Which squads go with which objective, and the
# order, are ours; the volumes are waited on in the order of their names. Not
# written: the doors (devices d_door_*, objects o_door_*), the polyp prefabs, the
# AI objectives, the squad groups (the rows list no children), the kill volumes and
# the props.

@activity_bundle("enc_uppergarden_portal3_com01")
bool climb_done = false
bool exterior_done = false
bool cyclops_done = false
bool interior_done = false
squad sq_turret_minions
squad sq_turret
squad sq_hypo
squad sq_ledge
squad sq_pit
squad sq_annex
squad sq_stair_a
squad sq_stair_b
squad sq_stair_c
squad sq_stair_d
squad sq_bottom
squad sq_harpy1
squad sq_stair_upper
squad sq_bottom_1
squad sq_initial_taken_1
squad sq_initial_taken_2
squad sq_initial_vex_1
squad sq_initial_vex_2
squad sq_ext_sniper_1
squad sq_ext_support_1
squad sq_ext_turret_1
squad sq_ext_sniper_2
squad sq_ext_support_2
squad sq_ext_turret_2
squad sq_ext_polyp_1
squad sq_ext_beast_1
squad sq_ext_polyp_2
squad sq_ext_beast_2
squad sq_ext_polyp_add
squad sq_ext_beast_add
squad sq_ext_blight_beast
squad sq_ext_blight_sniper
squad sq_int_necro
squad sq_int_shadow_summon
squad sq_int_shadow_1
squad sq_int_shadow_2
squad sq_int_shadow_3
squad sq_int_sniper_1
squad sq_int_sniper_2
squad sq_int_sniper_3
squad sq_int_exit_taken_1
squad sq_int_exit_taken_2
squad sq_int_exit_vex
squad sq_int_exit_blight
squad sq_ext_named_1
squad sq_ext_named_2
squad sq_int_named
squad_member sq_turret__cyclops
squad_member sq_int_necro__necromancer_major
trigger_volume tv_stair
player_trigger pt_stair bind(tv_stair)
trigger_volume tv_upper_stair
player_trigger pt_upper_stair bind(tv_upper_stair)
trigger_volume tv_trigger_b
player_trigger pt_trigger_b bind(tv_trigger_b)
trigger_volume tv_trigger_c
player_trigger pt_trigger_c bind(tv_trigger_c)
trigger_volume tv_trigger_d
player_trigger pt_trigger_d bind(tv_trigger_d)
trigger_volume tv_trigger_e
player_trigger pt_trigger_e bind(tv_trigger_e)
trigger_volume tv_trigger_f
player_trigger pt_trigger_f bind(tv_trigger_f)
trigger_volume tv_ext_stair_start
player_trigger pt_ext_stair_start bind(tv_ext_stair_start)
trigger_volume tv_ext_stair_a
player_trigger pt_ext_stair_a bind(tv_ext_stair_a)
trigger_volume tv_ext_stair_b
player_trigger pt_ext_stair_b bind(tv_ext_stair_b)
trigger_volume tv_ext_stair_c
player_trigger pt_ext_stair_c bind(tv_ext_stair_c)
trigger_volume tv_ext_stair_d
player_trigger pt_ext_stair_d bind(tv_ext_stair_d)
trigger_volume tv_ext_stair_e
player_trigger pt_ext_stair_e bind(tv_ext_stair_e)
trigger_volume tv_ext_stair_f
player_trigger pt_ext_stair_f bind(tv_ext_stair_f)
trigger_volume tv_int_stair_start
player_trigger pt_int_stair_start bind(tv_int_stair_start)
trigger_volume tv_int_stair_a
player_trigger pt_int_stair_a bind(tv_int_stair_a)
trigger_volume tv_int_stair_b
player_trigger pt_int_stair_b bind(tv_int_stair_b)
trigger_volume tv_int_stair_c
player_trigger pt_int_stair_c bind(tv_int_stair_c)
trigger_volume tv_int_stair_d
player_trigger pt_int_stair_d bind(tv_int_stair_d)
trigger_volume tv_int_stair_exit
player_trigger pt_int_stair_exit bind(tv_int_stair_exit)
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
mars_portal_3_com01_squadwait cw_27
mars_portal_3_com01_squadwait cw_28
mars_portal_3_com01_squadwait cw_29
mars_portal_3_com01_squadwait cw_30
mars_portal_3_com01_squadwait cw_31
mars_portal_3_com01_squadwait cw_32
mars_portal_3_com01_squadwait cw_33
mars_portal_3_com01_squadwait cw_34
mars_portal_3_com01_squadwait cw_35
mars_portal_3_com01_squadwait cw_36
mars_portal_3_com01_squadwait cw_37
mars_portal_3_com01_squadwait cw_38
mars_portal_3_com01_squadwait cw_39
mars_portal_3_com01_squadwait cw_40
mars_portal_3_com01_squadwait cw_41
mars_portal_3_com01_squadwait cw_42
mars_portal_3_com01_squadwait cw_43

# The wait on a squad (ours, see mars_portal_3_com01_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
device d_door_hypogeum
device d_door_lowergarden
def carry_mark(sq):
    if sq == sq_initial_taken_1:
        cw_0.mark()
    if sq == sq_initial_taken_2:
        cw_1.mark()
    if sq == sq_initial_vex_1:
        cw_2.mark()
    if sq == sq_initial_vex_2:
        cw_3.mark()
    if sq == sq_hypo:
        cw_4.mark()
    if sq == sq_ledge:
        cw_5.mark()
    if sq == sq_pit:
        cw_6.mark()
    if sq == sq_annex:
        cw_7.mark()
    if sq == sq_stair_a:
        cw_8.mark()
    if sq == sq_stair_b:
        cw_9.mark()
    if sq == sq_stair_c:
        cw_10.mark()
    if sq == sq_stair_d:
        cw_11.mark()
    if sq == sq_bottom:
        cw_12.mark()
    if sq == sq_bottom_1:
        cw_13.mark()
    if sq == sq_harpy1:
        cw_14.mark()
    if sq == sq_stair_upper:
        cw_15.mark()
    if sq == sq_ext_sniper_1:
        cw_16.mark()
    if sq == sq_ext_support_1:
        cw_17.mark()
    if sq == sq_ext_turret_1:
        cw_18.mark()
    if sq == sq_ext_sniper_2:
        cw_19.mark()
    if sq == sq_ext_support_2:
        cw_20.mark()
    if sq == sq_ext_turret_2:
        cw_21.mark()
    if sq == sq_ext_polyp_1:
        cw_22.mark()
    if sq == sq_ext_beast_1:
        cw_23.mark()
    if sq == sq_ext_polyp_2:
        cw_24.mark()
    if sq == sq_ext_beast_2:
        cw_25.mark()
    if sq == sq_ext_polyp_add:
        cw_26.mark()
    if sq == sq_ext_beast_add:
        cw_27.mark()
    if sq == sq_ext_blight_beast:
        cw_28.mark()
    if sq == sq_ext_blight_sniper:
        cw_29.mark()
    if sq == sq_ext_named_1:
        cw_30.mark()
    if sq == sq_ext_named_2:
        cw_31.mark()
    if sq == sq_turret_minions:
        cw_32.mark()
    if sq == sq_int_shadow_summon:
        cw_33.mark()
    if sq == sq_int_shadow_1:
        cw_34.mark()
    if sq == sq_int_shadow_2:
        cw_35.mark()
    if sq == sq_int_shadow_3:
        cw_36.mark()
    if sq == sq_int_sniper_1:
        cw_37.mark()
    if sq == sq_int_sniper_2:
        cw_38.mark()
    if sq == sq_int_sniper_3:
        cw_39.mark()
    if sq == sq_int_exit_taken_1:
        cw_40.mark()
    if sq == sq_int_exit_taken_2:
        cw_41.mark()
    if sq == sq_int_exit_vex:
        cw_42.mark()
    if sq == sq_int_exit_blight:
        cw_43.mark()
    pass

def squad_gone(sq):
    if sq == sq_initial_taken_1:
        return cw_0.gone(sq_initial_taken_1, "sq_initial_taken_1", false, "")
    if sq == sq_initial_taken_2:
        return cw_1.gone(sq_initial_taken_2, "sq_initial_taken_2", false, "")
    if sq == sq_initial_vex_1:
        return cw_2.gone(sq_initial_vex_1, "sq_initial_vex_1", false, "")
    if sq == sq_initial_vex_2:
        return cw_3.gone(sq_initial_vex_2, "sq_initial_vex_2", false, "")
    if sq == sq_hypo:
        return cw_4.gone(sq_hypo, "sq_hypo", false, "")
    if sq == sq_ledge:
        return cw_5.gone(sq_ledge, "sq_ledge", false, "")
    if sq == sq_pit:
        return cw_6.gone(sq_pit, "sq_pit", false, "")
    if sq == sq_annex:
        return cw_7.gone(sq_annex, "sq_annex", false, "")
    if sq == sq_stair_a:
        return cw_8.gone(sq_stair_a, "sq_stair_a", false, "")
    if sq == sq_stair_b:
        return cw_9.gone(sq_stair_b, "sq_stair_b", false, "")
    if sq == sq_stair_c:
        return cw_10.gone(sq_stair_c, "sq_stair_c", false, "")
    if sq == sq_stair_d:
        return cw_11.gone(sq_stair_d, "sq_stair_d", false, "")
    if sq == sq_bottom:
        return cw_12.gone(sq_bottom, "sq_bottom", false, "")
    if sq == sq_bottom_1:
        return cw_13.gone(sq_bottom_1, "sq_bottom_1", false, "")
    if sq == sq_harpy1:
        return cw_14.gone(sq_harpy1, "sq_harpy1", false, "")
    if sq == sq_stair_upper:
        return cw_15.gone(sq_stair_upper, "sq_stair_upper", false, "")
    if sq == sq_ext_sniper_1:
        return cw_16.gone(sq_ext_sniper_1, "sq_ext_sniper_1", false, "")
    if sq == sq_ext_support_1:
        return cw_17.gone(sq_ext_support_1, "sq_ext_support_1", false, "")
    if sq == sq_ext_turret_1:
        return cw_18.gone(sq_ext_turret_1, "sq_ext_turret_1", false, "")
    if sq == sq_ext_sniper_2:
        return cw_19.gone(sq_ext_sniper_2, "sq_ext_sniper_2", false, "")
    if sq == sq_ext_support_2:
        return cw_20.gone(sq_ext_support_2, "sq_ext_support_2", false, "")
    if sq == sq_ext_turret_2:
        return cw_21.gone(sq_ext_turret_2, "sq_ext_turret_2", false, "")
    if sq == sq_ext_polyp_1:
        return cw_22.gone(sq_ext_polyp_1, "sq_ext_polyp_1", false, "")
    if sq == sq_ext_beast_1:
        return cw_23.gone(sq_ext_beast_1, "sq_ext_beast_1", false, "")
    if sq == sq_ext_polyp_2:
        return cw_24.gone(sq_ext_polyp_2, "sq_ext_polyp_2", false, "")
    if sq == sq_ext_beast_2:
        return cw_25.gone(sq_ext_beast_2, "sq_ext_beast_2", false, "")
    if sq == sq_ext_polyp_add:
        return cw_26.gone(sq_ext_polyp_add, "sq_ext_polyp_add", false, "")
    if sq == sq_ext_beast_add:
        return cw_27.gone(sq_ext_beast_add, "sq_ext_beast_add", false, "")
    if sq == sq_ext_blight_beast:
        return cw_28.gone(sq_ext_blight_beast, "sq_ext_blight_beast", false, "")
    if sq == sq_ext_blight_sniper:
        return cw_29.gone(sq_ext_blight_sniper, "sq_ext_blight_sniper", false, "")
    if sq == sq_ext_named_1:
        return cw_30.gone(sq_ext_named_1, "sq_ext_named_1", false, "")
    if sq == sq_ext_named_2:
        return cw_31.gone(sq_ext_named_2, "sq_ext_named_2", false, "")
    if sq == sq_turret_minions:
        return cw_32.gone(sq_turret_minions, "sq_turret_minions", false, "")
    if sq == sq_int_shadow_summon:
        return cw_33.gone(sq_int_shadow_summon, "sq_int_shadow_summon", false, "")
    if sq == sq_int_shadow_1:
        return cw_34.gone(sq_int_shadow_1, "sq_int_shadow_1", false, "")
    if sq == sq_int_shadow_2:
        return cw_35.gone(sq_int_shadow_2, "sq_int_shadow_2", false, "")
    if sq == sq_int_shadow_3:
        return cw_36.gone(sq_int_shadow_3, "sq_int_shadow_3", false, "")
    if sq == sq_int_sniper_1:
        return cw_37.gone(sq_int_sniper_1, "sq_int_sniper_1", false, "")
    if sq == sq_int_sniper_2:
        return cw_38.gone(sq_int_sniper_2, "sq_int_sniper_2", false, "")
    if sq == sq_int_sniper_3:
        return cw_39.gone(sq_int_sniper_3, "sq_int_sniper_3", false, "")
    if sq == sq_int_exit_taken_1:
        return cw_40.gone(sq_int_exit_taken_1, "sq_int_exit_taken_1", false, "")
    if sq == sq_int_exit_taken_2:
        return cw_41.gone(sq_int_exit_taken_2, "sq_int_exit_taken_2", false, "")
    if sq == sq_int_exit_vex:
        return cw_42.gone(sq_int_exit_vex, "sq_int_exit_vex", false, "")
    if sq == sq_int_exit_blight:
        return cw_43.gone(sq_int_exit_blight, "sq_int_exit_blight", false, "")
    return sq.alive_count() == 0

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_initial_taken_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_initial_taken_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_initial_vex_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_initial_vex_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hypo:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ledge:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_pit:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_annex:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_stair_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_stair_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_stair_c:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_stair_d:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bottom_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_harpy1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_stair_upper:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ext_support_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ext_turret_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ext_support_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ext_turret_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ext_polyp_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ext_beast_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ext_polyp_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ext_beast_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ext_polyp_add:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ext_named_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ext_named_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_turret_minions:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_int_shadow_summon:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_int_shadow_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_int_shadow_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_int_shadow_3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_int_exit_taken_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_int_exit_taken_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_int_exit_vex:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_int_exit_blight:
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
    if sq == sq_initial_taken_1:
        return cw_0.still_for()
    if sq == sq_initial_taken_2:
        return cw_1.still_for()
    if sq == sq_initial_vex_1:
        return cw_2.still_for()
    if sq == sq_initial_vex_2:
        return cw_3.still_for()
    if sq == sq_hypo:
        return cw_4.still_for()
    if sq == sq_ledge:
        return cw_5.still_for()
    if sq == sq_pit:
        return cw_6.still_for()
    if sq == sq_annex:
        return cw_7.still_for()
    if sq == sq_stair_a:
        return cw_8.still_for()
    if sq == sq_stair_b:
        return cw_9.still_for()
    if sq == sq_stair_c:
        return cw_10.still_for()
    if sq == sq_stair_d:
        return cw_11.still_for()
    if sq == sq_bottom:
        return cw_12.still_for()
    if sq == sq_bottom_1:
        return cw_13.still_for()
    if sq == sq_harpy1:
        return cw_14.still_for()
    if sq == sq_stair_upper:
        return cw_15.still_for()
    if sq == sq_ext_sniper_1:
        return cw_16.still_for()
    if sq == sq_ext_support_1:
        return cw_17.still_for()
    if sq == sq_ext_turret_1:
        return cw_18.still_for()
    if sq == sq_ext_sniper_2:
        return cw_19.still_for()
    if sq == sq_ext_support_2:
        return cw_20.still_for()
    if sq == sq_ext_turret_2:
        return cw_21.still_for()
    if sq == sq_ext_polyp_1:
        return cw_22.still_for()
    if sq == sq_ext_beast_1:
        return cw_23.still_for()
    if sq == sq_ext_polyp_2:
        return cw_24.still_for()
    if sq == sq_ext_beast_2:
        return cw_25.still_for()
    if sq == sq_ext_polyp_add:
        return cw_26.still_for()
    if sq == sq_ext_beast_add:
        return cw_27.still_for()
    if sq == sq_ext_blight_beast:
        return cw_28.still_for()
    if sq == sq_ext_blight_sniper:
        return cw_29.still_for()
    if sq == sq_ext_named_1:
        return cw_30.still_for()
    if sq == sq_ext_named_2:
        return cw_31.still_for()
    if sq == sq_turret_minions:
        return cw_32.still_for()
    if sq == sq_int_shadow_summon:
        return cw_33.still_for()
    if sq == sq_int_shadow_1:
        return cw_34.still_for()
    if sq == sq_int_shadow_2:
        return cw_35.still_for()
    if sq == sq_int_shadow_3:
        return cw_36.still_for()
    if sq == sq_int_sniper_1:
        return cw_37.still_for()
    if sq == sq_int_sniper_2:
        return cw_38.still_for()
    if sq == sq_int_sniper_3:
        return cw_39.still_for()
    if sq == sq_int_exit_taken_1:
        return cw_40.still_for()
    if sq == sq_int_exit_taken_2:
        return cw_41.still_for()
    if sq == sq_int_exit_vex:
        return cw_42.still_for()
    if sq == sq_int_exit_blight:
        return cw_43.still_for()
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
        held = cw_0.observe(sq_initial_taken_1, "sq_initial_taken_1", false, "") or held
        held = cw_1.observe(sq_initial_taken_2, "sq_initial_taken_2", false, "") or held
        held = cw_2.observe(sq_initial_vex_1, "sq_initial_vex_1", false, "") or held
        held = cw_3.observe(sq_initial_vex_2, "sq_initial_vex_2", false, "") or held
        held = cw_4.observe(sq_hypo, "sq_hypo", false, "") or held
        held = cw_5.observe(sq_ledge, "sq_ledge", false, "") or held
        held = cw_6.observe(sq_pit, "sq_pit", false, "") or held
        held = cw_7.observe(sq_annex, "sq_annex", false, "") or held
        held = cw_8.observe(sq_stair_a, "sq_stair_a", false, "") or held
        held = cw_9.observe(sq_stair_b, "sq_stair_b", false, "") or held
        held = cw_10.observe(sq_stair_c, "sq_stair_c", false, "") or held
        held = cw_11.observe(sq_stair_d, "sq_stair_d", false, "") or held
        held = cw_12.observe(sq_bottom, "sq_bottom", false, "") or held
        held = cw_13.observe(sq_bottom_1, "sq_bottom_1", false, "") or held
        held = cw_14.observe(sq_harpy1, "sq_harpy1", false, "") or held
        held = cw_15.observe(sq_stair_upper, "sq_stair_upper", false, "") or held
        held = cw_16.observe(sq_ext_sniper_1, "sq_ext_sniper_1", false, "") or held
        held = cw_17.observe(sq_ext_support_1, "sq_ext_support_1", false, "") or held
        held = cw_18.observe(sq_ext_turret_1, "sq_ext_turret_1", false, "") or held
        held = cw_19.observe(sq_ext_sniper_2, "sq_ext_sniper_2", false, "") or held
        held = cw_20.observe(sq_ext_support_2, "sq_ext_support_2", false, "") or held
        held = cw_21.observe(sq_ext_turret_2, "sq_ext_turret_2", false, "") or held
        held = cw_22.observe(sq_ext_polyp_1, "sq_ext_polyp_1", false, "") or held
        held = cw_23.observe(sq_ext_beast_1, "sq_ext_beast_1", false, "") or held
        held = cw_24.observe(sq_ext_polyp_2, "sq_ext_polyp_2", false, "") or held
        held = cw_25.observe(sq_ext_beast_2, "sq_ext_beast_2", false, "") or held
        held = cw_26.observe(sq_ext_polyp_add, "sq_ext_polyp_add", false, "") or held
        held = cw_27.observe(sq_ext_beast_add, "sq_ext_beast_add", false, "") or held
        held = cw_28.observe(sq_ext_blight_beast, "sq_ext_blight_beast", false, "") or held
        held = cw_29.observe(sq_ext_blight_sniper, "sq_ext_blight_sniper", false, "") or held
        held = cw_30.observe(sq_ext_named_1, "sq_ext_named_1", false, "") or held
        held = cw_31.observe(sq_ext_named_2, "sq_ext_named_2", false, "") or held
        held = cw_32.observe(sq_turret_minions, "sq_turret_minions", false, "") or held
        held = cw_33.observe(sq_int_shadow_summon, "sq_int_shadow_summon", false, "") or held
        held = cw_34.observe(sq_int_shadow_1, "sq_int_shadow_1", false, "") or held
        held = cw_35.observe(sq_int_shadow_2, "sq_int_shadow_2", false, "") or held
        held = cw_36.observe(sq_int_shadow_3, "sq_int_shadow_3", false, "") or held
        held = cw_37.observe(sq_int_sniper_1, "sq_int_sniper_1", false, "") or held
        held = cw_38.observe(sq_int_sniper_2, "sq_int_sniper_2", false, "") or held
        held = cw_39.observe(sq_int_sniper_3, "sq_int_sniper_3", false, "") or held
        held = cw_40.observe(sq_int_exit_taken_1, "sq_int_exit_taken_1", false, "") or held
        held = cw_41.observe(sq_int_exit_taken_2, "sq_int_exit_taken_2", false, "") or held
        held = cw_42.observe(sq_int_exit_vex, "sq_int_exit_vex", false, "") or held
        held = cw_43.observe(sq_int_exit_blight, "sq_int_exit_blight", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mars_portal_3_com01: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_32.pending() or cw_33.pending() or cw_34.pending() or cw_35.pending() or cw_36.pending() or cw_37.pending() or cw_38.pending() or cw_39.pending() or cw_40.pending() or cw_41.pending() or cw_42.pending() or cw_43.pending():
            if idle_after([sq_initial_taken_1, sq_initial_taken_2, sq_initial_vex_1, sq_initial_vex_2, sq_hypo, sq_ledge, sq_pit, sq_annex, sq_stair_a, sq_stair_b, sq_stair_c, sq_stair_d, sq_bottom, sq_bottom_1, sq_harpy1, sq_stair_upper, sq_ext_sniper_1, sq_ext_support_1, sq_ext_turret_1, sq_ext_sniper_2, sq_ext_support_2, sq_ext_turret_2, sq_ext_polyp_1, sq_ext_beast_1, sq_ext_polyp_2, sq_ext_beast_2, sq_ext_polyp_add, sq_ext_beast_add, sq_ext_blight_beast, sq_ext_blight_sniper, sq_ext_named_1, sq_ext_named_2, sq_turret_minions, sq_int_shadow_summon, sq_int_shadow_1, sq_int_shadow_2, sq_int_shadow_3, sq_int_sniper_1, sq_int_sniper_2, sq_int_sniper_3, sq_int_exit_taken_1, sq_int_exit_taken_2, sq_int_exit_vex, sq_int_exit_blight], []) > 0:
                cw_0.give_up("sq_initial_taken_1", sq_initial_taken_1, true)
                cw_1.give_up("sq_initial_taken_2", sq_initial_taken_2, true)
                cw_2.give_up("sq_initial_vex_1", sq_initial_vex_1, true)
                cw_3.give_up("sq_initial_vex_2", sq_initial_vex_2, true)
                cw_4.give_up("sq_hypo", sq_hypo, true)
                cw_5.give_up("sq_ledge", sq_ledge, true)
                cw_6.give_up("sq_pit", sq_pit, true)
                cw_7.give_up("sq_annex", sq_annex, true)
                cw_8.give_up("sq_stair_a", sq_stair_a, true)
                cw_9.give_up("sq_stair_b", sq_stair_b, true)
                cw_10.give_up("sq_stair_c", sq_stair_c, true)
                cw_11.give_up("sq_stair_d", sq_stair_d, true)
                cw_12.give_up("sq_bottom", sq_bottom, false)
                cw_13.give_up("sq_bottom_1", sq_bottom_1, true)
                cw_14.give_up("sq_harpy1", sq_harpy1, true)
                cw_15.give_up("sq_stair_upper", sq_stair_upper, true)
                cw_16.give_up("sq_ext_sniper_1", sq_ext_sniper_1, false)
                cw_17.give_up("sq_ext_support_1", sq_ext_support_1, true)
                cw_18.give_up("sq_ext_turret_1", sq_ext_turret_1, true)
                cw_19.give_up("sq_ext_sniper_2", sq_ext_sniper_2, false)
                cw_20.give_up("sq_ext_support_2", sq_ext_support_2, true)
                cw_21.give_up("sq_ext_turret_2", sq_ext_turret_2, true)
                cw_22.give_up("sq_ext_polyp_1", sq_ext_polyp_1, true)
                cw_23.give_up("sq_ext_beast_1", sq_ext_beast_1, true)
                cw_24.give_up("sq_ext_polyp_2", sq_ext_polyp_2, true)
                cw_25.give_up("sq_ext_beast_2", sq_ext_beast_2, true)
                cw_26.give_up("sq_ext_polyp_add", sq_ext_polyp_add, true)
                cw_27.give_up("sq_ext_beast_add", sq_ext_beast_add, false)
                cw_28.give_up("sq_ext_blight_beast", sq_ext_blight_beast, false)
                cw_29.give_up("sq_ext_blight_sniper", sq_ext_blight_sniper, false)
                cw_30.give_up("sq_ext_named_1", sq_ext_named_1, true)
                cw_31.give_up("sq_ext_named_2", sq_ext_named_2, true)
                cw_32.give_up("sq_turret_minions", sq_turret_minions, true)
                cw_33.give_up("sq_int_shadow_summon", sq_int_shadow_summon, true)
                cw_34.give_up("sq_int_shadow_1", sq_int_shadow_1, true)
                cw_35.give_up("sq_int_shadow_2", sq_int_shadow_2, true)
                cw_36.give_up("sq_int_shadow_3", sq_int_shadow_3, true)
                cw_37.give_up("sq_int_sniper_1", sq_int_sniper_1, false)
                cw_38.give_up("sq_int_sniper_2", sq_int_sniper_2, false)
                cw_39.give_up("sq_int_sniper_3", sq_int_sniper_3, false)
                cw_40.give_up("sq_int_exit_taken_1", sq_int_exit_taken_1, true)
                cw_41.give_up("sq_int_exit_taken_2", sq_int_exit_taken_2, true)
                cw_42.give_up("sq_int_exit_vex", sq_int_exit_vex, true)
                cw_43.give_up("sq_int_exit_blight", sq_int_exit_blight, true)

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

object o_door_lowergarden
object o_door_hypogeum
object o_door_x1
object o_door_y1

# The way up and on stands open. Stand-in: when the original opened each door is not in the game's data, so two are
# opened as this encounter loads and never shut. o_door_x1 and o_door_y1 are walls that 1 raises across the way: they
# are only made. A recording of the non-Taken twin (mars_portal_3, the same door names) has them at 0 only.
@startup()
script sc_doors():
    o_door_lowergarden.create()
    o_door_lowergarden.set_device_position(1)
    o_door_hypogeum.create()
    o_door_hypogeum.set_device_position(1)
    o_door_x1.create()
    o_door_y1.create()

def begin_climb():
    sc_climb.wake()

script sc_climb():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from the tester's run
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_stair.reset()
    pt_upper_stair.reset()
    fight([sq_initial_taken_1, sq_initial_taken_2, sq_initial_vex_1, sq_initial_vex_2])
    sleep_until(pt_stair.is_triggered())
    fight([sq_hypo, sq_ledge, sq_pit, sq_annex])
    fight([sq_stair_a, sq_stair_b, sq_stair_c, sq_stair_d])
    sleep_until(pt_upper_stair.is_triggered())
    fight([sq_bottom, sq_bottom_1, sq_harpy1, sq_stair_upper])
    climb_done = true

def climb_cleared():
    return climb_done

def begin_exterior():
    sc_exterior.wake()

script sc_exterior():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from the tester's run
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_ext_stair_start.reset()
    pt_ext_stair_a.reset()
    sleep_until(pt_ext_stair_start.is_triggered())
    fight([sq_ext_sniper_1, sq_ext_support_1, sq_ext_turret_1])
    sleep_until(pt_ext_stair_a.is_triggered())
    fight([sq_ext_sniper_2, sq_ext_support_2, sq_ext_turret_2])
    fight([sq_ext_polyp_1, sq_ext_beast_1, sq_ext_polyp_2, sq_ext_beast_2])
    fight([sq_ext_polyp_add, sq_ext_beast_add, sq_ext_blight_beast, sq_ext_blight_sniper])
    fight([sq_ext_named_1, sq_ext_named_2])
    exterior_done = true

def exterior_cleared():
    return exterior_done

def begin_cyclops():
    sc_cyclops.wake()

script sc_cyclops():
    fight([sq_turret_minions])
    place_group([sq_turret])
    wait_fall(sq_turret__cyclops)
    cyclops_done = true

def cyclops_dead():
    return cyclops_done

def begin_interior():
    sc_interior.wake()

script sc_interior():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from the tester's run
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_int_stair_start.reset()
    pt_int_stair_exit.reset()
    sleep_until(pt_int_stair_start.is_triggered())
    fight([sq_int_shadow_summon, sq_int_shadow_1, sq_int_shadow_2, sq_int_shadow_3])
    fight([sq_int_sniper_1, sq_int_sniper_2, sq_int_sniper_3])
    sleep_until(pt_int_stair_exit.is_triggered())
    fight([sq_int_exit_taken_1, sq_int_exit_taken_2, sq_int_exit_vex, sq_int_exit_blight])
    place_group([sq_int_necro, sq_int_named])
    wait_fall(sq_int_necro__necromancer_major)
    interior_done = true

def interior_cleared():
    return interior_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_hypo.area_entered()

# recorded opening orders: the rows and that the original opens them are recorded; the moment (this step) is ours
def open_recorded_1():
    d_door_hypogeum.create()
    d_door_hypogeum.set_device_position(1)
    d_door_lowergarden.create()
    d_door_lowergarden.set_device_position(1)

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_hypo.area_passed()
