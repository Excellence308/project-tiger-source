# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_oyster\strike_oyster\bundle_f35bc347.es
#
# The moon bay: the encounter of the six moon-bay phases, in the bundle 0xf35bc347 (slice set 56;
# no name found for it). The eye (sword vandals, the bouncer captain, snipers, shock vandals,
# shanks, dagger dregs, exit dregs, bait and the eye's boss, member sq_eye_boss__boss); the bay's
# squads (front, mid and far, left and right, the balcony snipers, suicide shanks, panic vandals,
# exit dregs and shanks); the tank (sq_tank, pilot member __pilot, and sq_tank_drop with its
# holder); the chase (shanks, dregs, vandals); the boss fight (the boss's tank, sq_boss_tank, and
# the final boss, sq_boss_final, members __boss, with the right and left escorts, expedition
# shanks and dregs, the shanks' rain and the shriekers) and the end dregs. Every squad of the eye
# and of the bay also has an _alt copy (the plain set is placed, ours). Authored from the row
# names; the order, and which squad belongs to which phase, are ours (the rows say neither). The
# side door (o_side_door) is created and opened with the eye (stand-in, ours). Not written: the
# two door devices, the bubble shield, the 82 anti-cheese objects with their monitors and volumes
# and the teleport objects and hop-ons, the damage and invulnerability hop-ons, the spider tank's
# state, the dropship passengers, the 28 tendril clouds, the kill volumes, the spawn-override
# volume, the AI objectives and the control volume.

@activity_bundle(0xf35bc347)
bool eye_done = false
bool bay_done = false
bool tank_done = false
bool chase_done = false
bool boss_done = false
bool end_done = false
trigger_volume tv_eye_start
player_trigger pt_eye_start bind(tv_eye_start)
trigger_volume hall_trigger_volume
player_trigger hall_player_trigger bind(hall_trigger_volume)
trigger_volume overlook_trigger_volume
player_trigger overlook_player_trigger bind(overlook_trigger_volume)
trigger_volume bay_trigger_volume
player_trigger bay_player_trigger bind(bay_trigger_volume)
trigger_volume depot_trigger_volume
player_trigger depot_player_trigger bind(depot_trigger_volume)
trigger_volume tv_boss_trigger
player_trigger pt_boss_trigger bind(tv_boss_trigger)
object o_side_door
squad_member sq_eye_boss__boss
squad_member sq_tank__pilot
squad_member sq_boss_tank__boss
squad_member sq_boss_final__boss
static_array<squad, 2> sq_eye_sword_vandal
squad sq_eye_capt_bouncer
squad sq_eye_snipers
squad sq_eye_shock_vandals
squad sq_eye_shanks
squad sq_eye_dagger_dregs
squad sq_eye_shank_bait
static_array<squad, 3> sq_eye_exit_dregs
squad sq_eye_boss
squad sq_front_left_dreg
squad sq_captain_left_flank
squad sq_mid_left_dreg
squad sq_far_left_vandals
squad sq_maj_captain_left_flank
squad sq_left_flank_vandals
squad sq_front_left_captain
squad sq_front_left_vandals
squad sq_far_balcony_sniper_left
squad sq_far_balcony_sniper_center
squad sq_far_balcony_sniper_right
squad sq_near_balcony_snipers
squad sq_front_right_vandals
squad sq_far_right_dregs
squad sq_mid_right_vandals
squad sq_front_right_captain
squad sq_mid_right_captain
squad sq_far_suicide_shanks
squad sq_near_suicide_shanks
squad sq_panic_vandal_front
squad sq_panic_vandal_back
squad sq_exit_dregs
squad sq_exit_shanks
squad sq_tank
squad sq_tank_drop
squad sq_chase_shanks
squad sq_chase_dregs
squad sq_chase_vandals
static_array<squad, 2> sq_boss_right_vandal
static_array<squad, 5> sq_boss_right_shank
static_array<squad, 2> sq_boss_right_capt
static_array<squad, 4> sq_boss_left_dreg
static_array<squad, 7> sq_boss_left_sniper
static_array<squad, 2> sq_boss_left_maj_shank
static_array<squad, 4> sq_boss_third_exp_shanks
static_array<squad, 4> sq_boss_third_dreggs
squad sq_boss_left_capt
static_array<squad, 4> sq_boss_shanks_rain
squad sq_shrieker_left
squad sq_shrieker_center
squad sq_shrieker_right
squad sq_boss_tank
squad sq_boss_final
static_array<squad, 4> sq_end_dregs
strike_oyster_squadwait cw_0
strike_oyster_squadwait cw_1
strike_oyster_squadwait cw_2
strike_oyster_squadwait cw_3
strike_oyster_squadwait cw_4
strike_oyster_squadwait cw_5
strike_oyster_squadwait cw_6
strike_oyster_squadwait cw_7
strike_oyster_squadwait cw_8
strike_oyster_squadwait cw_9
strike_oyster_squadwait cw_10
strike_oyster_squadwait cw_11
strike_oyster_squadwait cw_12
strike_oyster_squadwait cw_13
strike_oyster_squadwait cw_14
strike_oyster_squadwait cw_15
strike_oyster_squadwait cw_16
strike_oyster_squadwait cw_17
strike_oyster_squadwait cw_18
strike_oyster_squadwait cw_19
strike_oyster_squadwait cw_20
strike_oyster_squadwait cw_21
strike_oyster_squadwait cw_22
strike_oyster_squadwait cw_23
strike_oyster_squadwait cw_24
strike_oyster_squadwait cw_25
strike_oyster_squadwait cw_26
strike_oyster_squadwait cw_27
strike_oyster_squadwait cw_28
strike_oyster_squadwait cw_29
strike_oyster_squadwait cw_30
strike_oyster_squadwait cw_31
strike_oyster_squadwait cw_32
strike_oyster_squadwait cw_33
strike_oyster_squadwait cw_34
strike_oyster_squadwait cw_35
strike_oyster_squadwait cw_36
strike_oyster_squadwait cw_37
strike_oyster_squadwait cw_38
strike_oyster_squadwait cw_39
strike_oyster_squadwait cw_40
strike_oyster_squadwait cw_41
strike_oyster_squadwait cw_42
strike_oyster_squadwait cw_43
strike_oyster_squadwait cw_44
strike_oyster_squadwait cw_45
strike_oyster_squadwait cw_46
strike_oyster_squadwait cw_47
strike_oyster_squadwait cw_48
strike_oyster_squadwait cw_49
strike_oyster_squadwait cw_50
strike_oyster_squadwait cw_51
strike_oyster_squadwait cw_52
strike_oyster_squadwait cw_53
strike_oyster_squadwait cw_54
strike_oyster_squadwait cw_55
strike_oyster_squadwait cw_56
strike_oyster_squadwait cw_57
strike_oyster_squadwait cw_58
strike_oyster_squadwait cw_59
strike_oyster_squadwait cw_60
strike_oyster_squadwait cw_61
strike_oyster_squadwait cw_62
strike_oyster_squadwait cw_63
strike_oyster_squadwait cw_64
strike_oyster_squadwait cw_65
strike_oyster_squadwait cw_66
strike_oyster_squadwait cw_67
strike_oyster_squadwait cw_68
strike_oyster_squadwait cw_69
strike_oyster_squadwait cw_70
strike_oyster_squadwait cw_71
strike_oyster_squadwait cw_72
strike_oyster_squadwait cw_73
strike_oyster_squadwait cw_74
strike_oyster_squadwait cw_75
strike_oyster_squadwait cw_76
strike_oyster_squadwait cw_77
strike_oyster_squadwait cw_78
strike_oyster_squadwait cw_79
strike_oyster_squadwait cw_80
strike_oyster_squadwait cw_81
strike_oyster_squadwait cw_82
strike_oyster_squadwait cw_83

# The wait on a squad (ours, see strike_oyster_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_eye_capt_bouncer:
        cw_0.mark()
    if sq == sq_eye_snipers:
        cw_1.mark()
    if sq == sq_eye_shock_vandals:
        cw_2.mark()
    if sq == sq_eye_shanks:
        cw_3.mark()
    if sq == sq_eye_dagger_dregs:
        cw_4.mark()
    if sq == sq_eye_shank_bait:
        cw_5.mark()
    if sq == sq_eye_sword_vandal[0]:
        cw_6.mark()
    if sq == sq_eye_sword_vandal[1]:
        cw_7.mark()
    if sq == sq_eye_exit_dregs[0]:
        cw_8.mark()
    if sq == sq_eye_exit_dregs[1]:
        cw_9.mark()
    if sq == sq_eye_exit_dregs[2]:
        cw_10.mark()
    if sq == sq_eye_boss:
        cw_11.mark()
    if sq == sq_front_left_dreg:
        cw_12.mark()
    if sq == sq_captain_left_flank:
        cw_13.mark()
    if sq == sq_mid_left_dreg:
        cw_14.mark()
    if sq == sq_far_left_vandals:
        cw_15.mark()
    if sq == sq_maj_captain_left_flank:
        cw_16.mark()
    if sq == sq_left_flank_vandals:
        cw_17.mark()
    if sq == sq_front_left_captain:
        cw_18.mark()
    if sq == sq_front_left_vandals:
        cw_19.mark()
    if sq == sq_far_balcony_sniper_left:
        cw_20.mark()
    if sq == sq_far_balcony_sniper_center:
        cw_21.mark()
    if sq == sq_far_balcony_sniper_right:
        cw_22.mark()
    if sq == sq_near_balcony_snipers:
        cw_23.mark()
    if sq == sq_front_right_vandals:
        cw_24.mark()
    if sq == sq_far_right_dregs:
        cw_25.mark()
    if sq == sq_mid_right_vandals:
        cw_26.mark()
    if sq == sq_front_right_captain:
        cw_27.mark()
    if sq == sq_mid_right_captain:
        cw_28.mark()
    if sq == sq_far_suicide_shanks:
        cw_29.mark()
    if sq == sq_near_suicide_shanks:
        cw_30.mark()
    if sq == sq_panic_vandal_front:
        cw_31.mark()
    if sq == sq_panic_vandal_back:
        cw_32.mark()
    if sq == sq_exit_dregs:
        cw_33.mark()
    if sq == sq_exit_shanks:
        cw_34.mark()
    if sq == sq_tank:
        cw_35.mark()
    if sq == sq_tank_drop:
        cw_36.mark()
    if sq == sq_chase_shanks:
        cw_37.mark()
    if sq == sq_chase_dregs:
        cw_38.mark()
    if sq == sq_chase_vandals:
        cw_39.mark()
    if sq == sq_boss_left_capt:
        cw_40.mark()
    if sq == sq_shrieker_left:
        cw_41.mark()
    if sq == sq_shrieker_center:
        cw_42.mark()
    if sq == sq_shrieker_right:
        cw_43.mark()
    if sq == sq_boss_tank:
        cw_44.mark()
    if sq == sq_boss_final:
        cw_45.mark()
    if sq == sq_boss_right_vandal[0]:
        cw_46.mark()
    if sq == sq_boss_right_vandal[1]:
        cw_47.mark()
    if sq == sq_boss_right_shank[0]:
        cw_48.mark()
    if sq == sq_boss_right_shank[1]:
        cw_49.mark()
    if sq == sq_boss_right_shank[2]:
        cw_50.mark()
    if sq == sq_boss_right_shank[3]:
        cw_51.mark()
    if sq == sq_boss_right_shank[4]:
        cw_52.mark()
    if sq == sq_boss_right_capt[0]:
        cw_53.mark()
    if sq == sq_boss_right_capt[1]:
        cw_54.mark()
    if sq == sq_boss_left_dreg[0]:
        cw_55.mark()
    if sq == sq_boss_left_dreg[1]:
        cw_56.mark()
    if sq == sq_boss_left_dreg[2]:
        cw_57.mark()
    if sq == sq_boss_left_dreg[3]:
        cw_58.mark()
    if sq == sq_boss_left_sniper[0]:
        cw_59.mark()
    if sq == sq_boss_left_sniper[1]:
        cw_60.mark()
    if sq == sq_boss_left_sniper[2]:
        cw_61.mark()
    if sq == sq_boss_left_sniper[3]:
        cw_62.mark()
    if sq == sq_boss_left_sniper[4]:
        cw_63.mark()
    if sq == sq_boss_left_sniper[5]:
        cw_64.mark()
    if sq == sq_boss_left_sniper[6]:
        cw_65.mark()
    if sq == sq_boss_left_maj_shank[0]:
        cw_66.mark()
    if sq == sq_boss_left_maj_shank[1]:
        cw_67.mark()
    if sq == sq_boss_third_exp_shanks[0]:
        cw_68.mark()
    if sq == sq_boss_third_exp_shanks[1]:
        cw_69.mark()
    if sq == sq_boss_third_exp_shanks[2]:
        cw_70.mark()
    if sq == sq_boss_third_exp_shanks[3]:
        cw_71.mark()
    if sq == sq_boss_third_dreggs[0]:
        cw_72.mark()
    if sq == sq_boss_third_dreggs[1]:
        cw_73.mark()
    if sq == sq_boss_third_dreggs[2]:
        cw_74.mark()
    if sq == sq_boss_third_dreggs[3]:
        cw_75.mark()
    if sq == sq_boss_shanks_rain[0]:
        cw_76.mark()
    if sq == sq_boss_shanks_rain[1]:
        cw_77.mark()
    if sq == sq_boss_shanks_rain[2]:
        cw_78.mark()
    if sq == sq_boss_shanks_rain[3]:
        cw_79.mark()
    if sq == sq_end_dregs[0]:
        cw_80.mark()
    if sq == sq_end_dregs[1]:
        cw_81.mark()
    if sq == sq_end_dregs[2]:
        cw_82.mark()
    if sq == sq_end_dregs[3]:
        cw_83.mark()
    pass

def squad_gone(sq):
    if sq == sq_eye_capt_bouncer:
        return cw_0.gone(sq_eye_capt_bouncer, "sq_eye_capt_bouncer", false, "")
    if sq == sq_eye_snipers:
        return cw_1.gone(sq_eye_snipers, "sq_eye_snipers", false, "")
    if sq == sq_eye_shock_vandals:
        return cw_2.gone(sq_eye_shock_vandals, "sq_eye_shock_vandals", false, "")
    if sq == sq_eye_shanks:
        return cw_3.gone(sq_eye_shanks, "sq_eye_shanks", false, "")
    if sq == sq_eye_dagger_dregs:
        return cw_4.gone(sq_eye_dagger_dregs, "sq_eye_dagger_dregs", false, "")
    if sq == sq_eye_shank_bait:
        return cw_5.gone(sq_eye_shank_bait, "sq_eye_shank_bait", false, "")
    if sq == sq_eye_sword_vandal[0]:
        return cw_6.gone(sq_eye_sword_vandal[0], "sq_eye_sword_vandal[0]", false, "")
    if sq == sq_eye_sword_vandal[1]:
        return cw_7.gone(sq_eye_sword_vandal[1], "sq_eye_sword_vandal[1]", false, "")
    if sq == sq_eye_exit_dregs[0]:
        return cw_8.gone(sq_eye_exit_dregs[0], "sq_eye_exit_dregs[0]", false, "")
    if sq == sq_eye_exit_dregs[1]:
        return cw_9.gone(sq_eye_exit_dregs[1], "sq_eye_exit_dregs[1]", false, "")
    if sq == sq_eye_exit_dregs[2]:
        return cw_10.gone(sq_eye_exit_dregs[2], "sq_eye_exit_dregs[2]", false, "")
    if sq == sq_eye_boss:
        return cw_11.gone(sq_eye_boss, "sq_eye_boss", true, "a boss")
    if sq == sq_front_left_dreg:
        return cw_12.gone(sq_front_left_dreg, "sq_front_left_dreg", false, "")
    if sq == sq_captain_left_flank:
        return cw_13.gone(sq_captain_left_flank, "sq_captain_left_flank", false, "")
    if sq == sq_mid_left_dreg:
        return cw_14.gone(sq_mid_left_dreg, "sq_mid_left_dreg", false, "")
    if sq == sq_far_left_vandals:
        return cw_15.gone(sq_far_left_vandals, "sq_far_left_vandals", false, "")
    if sq == sq_maj_captain_left_flank:
        return cw_16.gone(sq_maj_captain_left_flank, "sq_maj_captain_left_flank", false, "")
    if sq == sq_left_flank_vandals:
        return cw_17.gone(sq_left_flank_vandals, "sq_left_flank_vandals", false, "")
    if sq == sq_front_left_captain:
        return cw_18.gone(sq_front_left_captain, "sq_front_left_captain", false, "")
    if sq == sq_front_left_vandals:
        return cw_19.gone(sq_front_left_vandals, "sq_front_left_vandals", false, "")
    if sq == sq_far_balcony_sniper_left:
        return cw_20.gone(sq_far_balcony_sniper_left, "sq_far_balcony_sniper_left", false, "")
    if sq == sq_far_balcony_sniper_center:
        return cw_21.gone(sq_far_balcony_sniper_center, "sq_far_balcony_sniper_center", false, "")
    if sq == sq_far_balcony_sniper_right:
        return cw_22.gone(sq_far_balcony_sniper_right, "sq_far_balcony_sniper_right", false, "")
    if sq == sq_near_balcony_snipers:
        return cw_23.gone(sq_near_balcony_snipers, "sq_near_balcony_snipers", false, "")
    if sq == sq_front_right_vandals:
        return cw_24.gone(sq_front_right_vandals, "sq_front_right_vandals", false, "")
    if sq == sq_far_right_dregs:
        return cw_25.gone(sq_far_right_dregs, "sq_far_right_dregs", false, "")
    if sq == sq_mid_right_vandals:
        return cw_26.gone(sq_mid_right_vandals, "sq_mid_right_vandals", false, "")
    if sq == sq_front_right_captain:
        return cw_27.gone(sq_front_right_captain, "sq_front_right_captain", false, "")
    if sq == sq_mid_right_captain:
        return cw_28.gone(sq_mid_right_captain, "sq_mid_right_captain", false, "")
    if sq == sq_far_suicide_shanks:
        return cw_29.gone(sq_far_suicide_shanks, "sq_far_suicide_shanks", false, "")
    if sq == sq_near_suicide_shanks:
        return cw_30.gone(sq_near_suicide_shanks, "sq_near_suicide_shanks", false, "")
    if sq == sq_panic_vandal_front:
        return cw_31.gone(sq_panic_vandal_front, "sq_panic_vandal_front", false, "")
    if sq == sq_panic_vandal_back:
        return cw_32.gone(sq_panic_vandal_back, "sq_panic_vandal_back", false, "")
    if sq == sq_exit_dregs:
        return cw_33.gone(sq_exit_dregs, "sq_exit_dregs", false, "")
    if sq == sq_exit_shanks:
        return cw_34.gone(sq_exit_shanks, "sq_exit_shanks", false, "")
    if sq == sq_tank:
        return cw_35.gone(sq_tank, "sq_tank", false, "")
    if sq == sq_tank_drop:
        return cw_36.gone(sq_tank_drop, "sq_tank_drop", false, "")
    if sq == sq_chase_shanks:
        return cw_37.gone(sq_chase_shanks, "sq_chase_shanks", false, "")
    if sq == sq_chase_dregs:
        return cw_38.gone(sq_chase_dregs, "sq_chase_dregs", false, "")
    if sq == sq_chase_vandals:
        return cw_39.gone(sq_chase_vandals, "sq_chase_vandals", false, "")
    if sq == sq_boss_left_capt:
        return cw_40.gone(sq_boss_left_capt, "sq_boss_left_capt", false, "")
    if sq == sq_shrieker_left:
        return cw_41.gone(sq_shrieker_left, "sq_shrieker_left", false, "")
    if sq == sq_shrieker_center:
        return cw_42.gone(sq_shrieker_center, "sq_shrieker_center", false, "")
    if sq == sq_shrieker_right:
        return cw_43.gone(sq_shrieker_right, "sq_shrieker_right", false, "")
    if sq == sq_boss_tank:
        return cw_44.gone(sq_boss_tank, "sq_boss_tank", false, "")
    if sq == sq_boss_final:
        return cw_45.gone(sq_boss_final, "sq_boss_final", false, "")
    if sq == sq_boss_right_vandal[0]:
        return cw_46.gone(sq_boss_right_vandal[0], "sq_boss_right_vandal[0]", false, "")
    if sq == sq_boss_right_vandal[1]:
        return cw_47.gone(sq_boss_right_vandal[1], "sq_boss_right_vandal[1]", false, "")
    if sq == sq_boss_right_shank[0]:
        return cw_48.gone(sq_boss_right_shank[0], "sq_boss_right_shank[0]", false, "")
    if sq == sq_boss_right_shank[1]:
        return cw_49.gone(sq_boss_right_shank[1], "sq_boss_right_shank[1]", false, "")
    if sq == sq_boss_right_shank[2]:
        return cw_50.gone(sq_boss_right_shank[2], "sq_boss_right_shank[2]", false, "")
    if sq == sq_boss_right_shank[3]:
        return cw_51.gone(sq_boss_right_shank[3], "sq_boss_right_shank[3]", false, "")
    if sq == sq_boss_right_shank[4]:
        return cw_52.gone(sq_boss_right_shank[4], "sq_boss_right_shank[4]", false, "")
    if sq == sq_boss_right_capt[0]:
        return cw_53.gone(sq_boss_right_capt[0], "sq_boss_right_capt[0]", false, "")
    if sq == sq_boss_right_capt[1]:
        return cw_54.gone(sq_boss_right_capt[1], "sq_boss_right_capt[1]", false, "")
    if sq == sq_boss_left_dreg[0]:
        return cw_55.gone(sq_boss_left_dreg[0], "sq_boss_left_dreg[0]", false, "")
    if sq == sq_boss_left_dreg[1]:
        return cw_56.gone(sq_boss_left_dreg[1], "sq_boss_left_dreg[1]", false, "")
    if sq == sq_boss_left_dreg[2]:
        return cw_57.gone(sq_boss_left_dreg[2], "sq_boss_left_dreg[2]", false, "")
    if sq == sq_boss_left_dreg[3]:
        return cw_58.gone(sq_boss_left_dreg[3], "sq_boss_left_dreg[3]", false, "")
    if sq == sq_boss_left_sniper[0]:
        return cw_59.gone(sq_boss_left_sniper[0], "sq_boss_left_sniper[0]", false, "")
    if sq == sq_boss_left_sniper[1]:
        return cw_60.gone(sq_boss_left_sniper[1], "sq_boss_left_sniper[1]", false, "")
    if sq == sq_boss_left_sniper[2]:
        return cw_61.gone(sq_boss_left_sniper[2], "sq_boss_left_sniper[2]", false, "")
    if sq == sq_boss_left_sniper[3]:
        return cw_62.gone(sq_boss_left_sniper[3], "sq_boss_left_sniper[3]", false, "")
    if sq == sq_boss_left_sniper[4]:
        return cw_63.gone(sq_boss_left_sniper[4], "sq_boss_left_sniper[4]", false, "")
    if sq == sq_boss_left_sniper[5]:
        return cw_64.gone(sq_boss_left_sniper[5], "sq_boss_left_sniper[5]", false, "")
    if sq == sq_boss_left_sniper[6]:
        return cw_65.gone(sq_boss_left_sniper[6], "sq_boss_left_sniper[6]", false, "")
    if sq == sq_boss_left_maj_shank[0]:
        return cw_66.gone(sq_boss_left_maj_shank[0], "sq_boss_left_maj_shank[0]", false, "")
    if sq == sq_boss_left_maj_shank[1]:
        return cw_67.gone(sq_boss_left_maj_shank[1], "sq_boss_left_maj_shank[1]", false, "")
    if sq == sq_boss_third_exp_shanks[0]:
        return cw_68.gone(sq_boss_third_exp_shanks[0], "sq_boss_third_exp_shanks[0]", false, "")
    if sq == sq_boss_third_exp_shanks[1]:
        return cw_69.gone(sq_boss_third_exp_shanks[1], "sq_boss_third_exp_shanks[1]", false, "")
    if sq == sq_boss_third_exp_shanks[2]:
        return cw_70.gone(sq_boss_third_exp_shanks[2], "sq_boss_third_exp_shanks[2]", false, "")
    if sq == sq_boss_third_exp_shanks[3]:
        return cw_71.gone(sq_boss_third_exp_shanks[3], "sq_boss_third_exp_shanks[3]", false, "")
    if sq == sq_boss_third_dreggs[0]:
        return cw_72.gone(sq_boss_third_dreggs[0], "sq_boss_third_dreggs[0]", false, "")
    if sq == sq_boss_third_dreggs[1]:
        return cw_73.gone(sq_boss_third_dreggs[1], "sq_boss_third_dreggs[1]", false, "")
    if sq == sq_boss_third_dreggs[2]:
        return cw_74.gone(sq_boss_third_dreggs[2], "sq_boss_third_dreggs[2]", false, "")
    if sq == sq_boss_third_dreggs[3]:
        return cw_75.gone(sq_boss_third_dreggs[3], "sq_boss_third_dreggs[3]", false, "")
    if sq == sq_boss_shanks_rain[0]:
        return cw_76.gone(sq_boss_shanks_rain[0], "sq_boss_shanks_rain[0]", false, "")
    if sq == sq_boss_shanks_rain[1]:
        return cw_77.gone(sq_boss_shanks_rain[1], "sq_boss_shanks_rain[1]", false, "")
    if sq == sq_boss_shanks_rain[2]:
        return cw_78.gone(sq_boss_shanks_rain[2], "sq_boss_shanks_rain[2]", false, "")
    if sq == sq_boss_shanks_rain[3]:
        return cw_79.gone(sq_boss_shanks_rain[3], "sq_boss_shanks_rain[3]", false, "")
    if sq == sq_end_dregs[0]:
        return cw_80.gone(sq_end_dregs[0], "sq_end_dregs[0]", true, "in the last fight of this world, before its end")
    if sq == sq_end_dregs[1]:
        return cw_81.gone(sq_end_dregs[1], "sq_end_dregs[1]", true, "in the last fight of this world, before its end")
    if sq == sq_end_dregs[2]:
        return cw_82.gone(sq_end_dregs[2], "sq_end_dregs[2]", true, "in the last fight of this world, before its end")
    if sq == sq_end_dregs[3]:
        return cw_83.gone(sq_end_dregs[3], "sq_end_dregs[3]", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_eye_capt_bouncer, "sq_eye_capt_bouncer", false, "") or held
        held = cw_1.observe(sq_eye_snipers, "sq_eye_snipers", false, "") or held
        held = cw_2.observe(sq_eye_shock_vandals, "sq_eye_shock_vandals", false, "") or held
        held = cw_3.observe(sq_eye_shanks, "sq_eye_shanks", false, "") or held
        held = cw_4.observe(sq_eye_dagger_dregs, "sq_eye_dagger_dregs", false, "") or held
        held = cw_5.observe(sq_eye_shank_bait, "sq_eye_shank_bait", false, "") or held
        held = cw_6.observe(sq_eye_sword_vandal[0], "sq_eye_sword_vandal[0]", false, "") or held
        held = cw_7.observe(sq_eye_sword_vandal[1], "sq_eye_sword_vandal[1]", false, "") or held
        held = cw_8.observe(sq_eye_exit_dregs[0], "sq_eye_exit_dregs[0]", false, "") or held
        held = cw_9.observe(sq_eye_exit_dregs[1], "sq_eye_exit_dregs[1]", false, "") or held
        held = cw_10.observe(sq_eye_exit_dregs[2], "sq_eye_exit_dregs[2]", false, "") or held
        held = cw_11.observe(sq_eye_boss, "sq_eye_boss", true, "a boss") or held
        held = cw_12.observe(sq_front_left_dreg, "sq_front_left_dreg", false, "") or held
        held = cw_13.observe(sq_captain_left_flank, "sq_captain_left_flank", false, "") or held
        held = cw_14.observe(sq_mid_left_dreg, "sq_mid_left_dreg", false, "") or held
        held = cw_15.observe(sq_far_left_vandals, "sq_far_left_vandals", false, "") or held
        held = cw_16.observe(sq_maj_captain_left_flank, "sq_maj_captain_left_flank", false, "") or held
        held = cw_17.observe(sq_left_flank_vandals, "sq_left_flank_vandals", false, "") or held
        held = cw_18.observe(sq_front_left_captain, "sq_front_left_captain", false, "") or held
        held = cw_19.observe(sq_front_left_vandals, "sq_front_left_vandals", false, "") or held
        held = cw_20.observe(sq_far_balcony_sniper_left, "sq_far_balcony_sniper_left", false, "") or held
        held = cw_21.observe(sq_far_balcony_sniper_center, "sq_far_balcony_sniper_center", false, "") or held
        held = cw_22.observe(sq_far_balcony_sniper_right, "sq_far_balcony_sniper_right", false, "") or held
        held = cw_23.observe(sq_near_balcony_snipers, "sq_near_balcony_snipers", false, "") or held
        held = cw_24.observe(sq_front_right_vandals, "sq_front_right_vandals", false, "") or held
        held = cw_25.observe(sq_far_right_dregs, "sq_far_right_dregs", false, "") or held
        held = cw_26.observe(sq_mid_right_vandals, "sq_mid_right_vandals", false, "") or held
        held = cw_27.observe(sq_front_right_captain, "sq_front_right_captain", false, "") or held
        held = cw_28.observe(sq_mid_right_captain, "sq_mid_right_captain", false, "") or held
        held = cw_29.observe(sq_far_suicide_shanks, "sq_far_suicide_shanks", false, "") or held
        held = cw_30.observe(sq_near_suicide_shanks, "sq_near_suicide_shanks", false, "") or held
        held = cw_31.observe(sq_panic_vandal_front, "sq_panic_vandal_front", false, "") or held
        held = cw_32.observe(sq_panic_vandal_back, "sq_panic_vandal_back", false, "") or held
        held = cw_33.observe(sq_exit_dregs, "sq_exit_dregs", false, "") or held
        held = cw_34.observe(sq_exit_shanks, "sq_exit_shanks", false, "") or held
        held = cw_35.observe(sq_tank, "sq_tank", false, "") or held
        held = cw_36.observe(sq_tank_drop, "sq_tank_drop", false, "") or held
        held = cw_37.observe(sq_chase_shanks, "sq_chase_shanks", false, "") or held
        held = cw_38.observe(sq_chase_dregs, "sq_chase_dregs", false, "") or held
        held = cw_39.observe(sq_chase_vandals, "sq_chase_vandals", false, "") or held
        held = cw_40.observe(sq_boss_left_capt, "sq_boss_left_capt", false, "") or held
        held = cw_41.observe(sq_shrieker_left, "sq_shrieker_left", false, "") or held
        held = cw_42.observe(sq_shrieker_center, "sq_shrieker_center", false, "") or held
        held = cw_43.observe(sq_shrieker_right, "sq_shrieker_right", false, "") or held
        held = cw_44.observe(sq_boss_tank, "sq_boss_tank", false, "") or held
        held = cw_45.observe(sq_boss_final, "sq_boss_final", false, "") or held
        held = cw_46.observe(sq_boss_right_vandal[0], "sq_boss_right_vandal[0]", false, "") or held
        held = cw_47.observe(sq_boss_right_vandal[1], "sq_boss_right_vandal[1]", false, "") or held
        held = cw_48.observe(sq_boss_right_shank[0], "sq_boss_right_shank[0]", false, "") or held
        held = cw_49.observe(sq_boss_right_shank[1], "sq_boss_right_shank[1]", false, "") or held
        held = cw_50.observe(sq_boss_right_shank[2], "sq_boss_right_shank[2]", false, "") or held
        held = cw_51.observe(sq_boss_right_shank[3], "sq_boss_right_shank[3]", false, "") or held
        held = cw_52.observe(sq_boss_right_shank[4], "sq_boss_right_shank[4]", false, "") or held
        held = cw_53.observe(sq_boss_right_capt[0], "sq_boss_right_capt[0]", false, "") or held
        held = cw_54.observe(sq_boss_right_capt[1], "sq_boss_right_capt[1]", false, "") or held
        held = cw_55.observe(sq_boss_left_dreg[0], "sq_boss_left_dreg[0]", false, "") or held
        held = cw_56.observe(sq_boss_left_dreg[1], "sq_boss_left_dreg[1]", false, "") or held
        held = cw_57.observe(sq_boss_left_dreg[2], "sq_boss_left_dreg[2]", false, "") or held
        held = cw_58.observe(sq_boss_left_dreg[3], "sq_boss_left_dreg[3]", false, "") or held
        held = cw_59.observe(sq_boss_left_sniper[0], "sq_boss_left_sniper[0]", false, "") or held
        held = cw_60.observe(sq_boss_left_sniper[1], "sq_boss_left_sniper[1]", false, "") or held
        held = cw_61.observe(sq_boss_left_sniper[2], "sq_boss_left_sniper[2]", false, "") or held
        held = cw_62.observe(sq_boss_left_sniper[3], "sq_boss_left_sniper[3]", false, "") or held
        held = cw_63.observe(sq_boss_left_sniper[4], "sq_boss_left_sniper[4]", false, "") or held
        held = cw_64.observe(sq_boss_left_sniper[5], "sq_boss_left_sniper[5]", false, "") or held
        held = cw_65.observe(sq_boss_left_sniper[6], "sq_boss_left_sniper[6]", false, "") or held
        held = cw_66.observe(sq_boss_left_maj_shank[0], "sq_boss_left_maj_shank[0]", false, "") or held
        held = cw_67.observe(sq_boss_left_maj_shank[1], "sq_boss_left_maj_shank[1]", false, "") or held
        held = cw_68.observe(sq_boss_third_exp_shanks[0], "sq_boss_third_exp_shanks[0]", false, "") or held
        held = cw_69.observe(sq_boss_third_exp_shanks[1], "sq_boss_third_exp_shanks[1]", false, "") or held
        held = cw_70.observe(sq_boss_third_exp_shanks[2], "sq_boss_third_exp_shanks[2]", false, "") or held
        held = cw_71.observe(sq_boss_third_exp_shanks[3], "sq_boss_third_exp_shanks[3]", false, "") or held
        held = cw_72.observe(sq_boss_third_dreggs[0], "sq_boss_third_dreggs[0]", false, "") or held
        held = cw_73.observe(sq_boss_third_dreggs[1], "sq_boss_third_dreggs[1]", false, "") or held
        held = cw_74.observe(sq_boss_third_dreggs[2], "sq_boss_third_dreggs[2]", false, "") or held
        held = cw_75.observe(sq_boss_third_dreggs[3], "sq_boss_third_dreggs[3]", false, "") or held
        held = cw_76.observe(sq_boss_shanks_rain[0], "sq_boss_shanks_rain[0]", false, "") or held
        held = cw_77.observe(sq_boss_shanks_rain[1], "sq_boss_shanks_rain[1]", false, "") or held
        held = cw_78.observe(sq_boss_shanks_rain[2], "sq_boss_shanks_rain[2]", false, "") or held
        held = cw_79.observe(sq_boss_shanks_rain[3], "sq_boss_shanks_rain[3]", false, "") or held
        held = cw_80.observe(sq_end_dregs[0], "sq_end_dregs[0]", true, "in the last fight of this world, before its end") or held
        held = cw_81.observe(sq_end_dregs[1], "sq_end_dregs[1]", true, "in the last fight of this world, before its end") or held
        held = cw_82.observe(sq_end_dregs[2], "sq_end_dregs[2]", true, "in the last fight of this world, before its end") or held
        held = cw_83.observe(sq_end_dregs[3], "sq_end_dregs[3]", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_oyster: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_32.pending() or cw_33.pending() or cw_34.pending() or cw_36.pending() or cw_37.pending() or cw_38.pending() or cw_39.pending() or cw_40.pending() or cw_41.pending() or cw_42.pending() or cw_43.pending() or cw_44.pending() or cw_45.pending() or cw_46.pending() or cw_47.pending() or cw_48.pending() or cw_49.pending() or cw_50.pending() or cw_51.pending() or cw_52.pending() or cw_53.pending() or cw_54.pending() or cw_55.pending() or cw_56.pending() or cw_57.pending() or cw_58.pending() or cw_59.pending() or cw_60.pending() or cw_61.pending() or cw_62.pending() or cw_63.pending() or cw_64.pending() or cw_65.pending() or cw_66.pending() or cw_67.pending() or cw_68.pending() or cw_69.pending() or cw_70.pending() or cw_71.pending() or cw_72.pending() or cw_73.pending() or cw_74.pending() or cw_75.pending() or cw_76.pending() or cw_77.pending() or cw_78.pending() or cw_79.pending() or cw_80.pending() or cw_81.pending() or cw_82.pending() or cw_83.pending():
            if idle_after([sq_eye_capt_bouncer, sq_eye_snipers, sq_eye_shock_vandals, sq_eye_shanks, sq_eye_dagger_dregs, sq_eye_shank_bait, sq_eye_sword_vandal[0], sq_eye_sword_vandal[1], sq_eye_exit_dregs[0], sq_eye_exit_dregs[1], sq_eye_exit_dregs[2], sq_eye_boss, sq_front_left_dreg, sq_captain_left_flank, sq_mid_left_dreg, sq_far_left_vandals, sq_maj_captain_left_flank, sq_left_flank_vandals, sq_front_left_captain, sq_front_left_vandals, sq_far_balcony_sniper_left, sq_far_balcony_sniper_center, sq_far_balcony_sniper_right, sq_near_balcony_snipers, sq_front_right_vandals, sq_far_right_dregs, sq_mid_right_vandals, sq_front_right_captain, sq_mid_right_captain, sq_far_suicide_shanks, sq_near_suicide_shanks, sq_panic_vandal_front, sq_panic_vandal_back, sq_exit_dregs, sq_exit_shanks, sq_tank, sq_tank_drop, sq_chase_shanks, sq_chase_dregs, sq_chase_vandals, sq_boss_left_capt, sq_shrieker_left, sq_shrieker_center, sq_shrieker_right, sq_boss_tank, sq_boss_final, sq_boss_right_vandal[0], sq_boss_right_vandal[1], sq_boss_right_shank[0], sq_boss_right_shank[1], sq_boss_right_shank[2], sq_boss_right_shank[3], sq_boss_right_shank[4], sq_boss_right_capt[0], sq_boss_right_capt[1], sq_boss_left_dreg[0], sq_boss_left_dreg[1], sq_boss_left_dreg[2], sq_boss_left_dreg[3], sq_boss_left_sniper[0], sq_boss_left_sniper[1], sq_boss_left_sniper[2], sq_boss_left_sniper[3], sq_boss_left_sniper[4], sq_boss_left_sniper[5], sq_boss_left_sniper[6], sq_boss_left_maj_shank[0], sq_boss_left_maj_shank[1], sq_boss_third_exp_shanks[0], sq_boss_third_exp_shanks[1], sq_boss_third_exp_shanks[2], sq_boss_third_exp_shanks[3], sq_boss_third_dreggs[0], sq_boss_third_dreggs[1], sq_boss_third_dreggs[2], sq_boss_third_dreggs[3], sq_boss_shanks_rain[0], sq_boss_shanks_rain[1], sq_boss_shanks_rain[2], sq_boss_shanks_rain[3], sq_end_dregs[0], sq_end_dregs[1], sq_end_dregs[2], sq_end_dregs[3]], []) > 0:
                cw_0.give_up("sq_eye_capt_bouncer", sq_eye_capt_bouncer, true)
                cw_1.give_up("sq_eye_snipers", sq_eye_snipers, false)
                cw_2.give_up("sq_eye_shock_vandals", sq_eye_shock_vandals, false)
                cw_3.give_up("sq_eye_shanks", sq_eye_shanks, true)
                cw_4.give_up("sq_eye_dagger_dregs", sq_eye_dagger_dregs, true)
                cw_5.give_up("sq_eye_shank_bait", sq_eye_shank_bait, true)
                cw_6.give_up("sq_eye_sword_vandal[0]", sq_eye_sword_vandal[0], true)
                cw_7.give_up("sq_eye_sword_vandal[1]", sq_eye_sword_vandal[1], true)
                cw_8.give_up("sq_eye_exit_dregs[0]", sq_eye_exit_dregs[0], true)
                cw_9.give_up("sq_eye_exit_dregs[1]", sq_eye_exit_dregs[1], true)
                cw_10.give_up("sq_eye_exit_dregs[2]", sq_eye_exit_dregs[2], true)
                cw_12.give_up("sq_front_left_dreg", sq_front_left_dreg, true)
                cw_13.give_up("sq_captain_left_flank", sq_captain_left_flank, false)
                cw_14.give_up("sq_mid_left_dreg", sq_mid_left_dreg, true)
                cw_15.give_up("sq_far_left_vandals", sq_far_left_vandals, false)
                cw_16.give_up("sq_maj_captain_left_flank", sq_maj_captain_left_flank, true)
                cw_17.give_up("sq_left_flank_vandals", sq_left_flank_vandals, true)
                cw_18.give_up("sq_front_left_captain", sq_front_left_captain, true)
                cw_19.give_up("sq_front_left_vandals", sq_front_left_vandals, true)
                cw_20.give_up("sq_far_balcony_sniper_left", sq_far_balcony_sniper_left, false)
                cw_21.give_up("sq_far_balcony_sniper_center", sq_far_balcony_sniper_center, false)
                cw_22.give_up("sq_far_balcony_sniper_right", sq_far_balcony_sniper_right, false)
                cw_23.give_up("sq_near_balcony_snipers", sq_near_balcony_snipers, false)
                cw_24.give_up("sq_front_right_vandals", sq_front_right_vandals, true)
                cw_25.give_up("sq_far_right_dregs", sq_far_right_dregs, true)
                cw_26.give_up("sq_mid_right_vandals", sq_mid_right_vandals, true)
                cw_27.give_up("sq_front_right_captain", sq_front_right_captain, true)
                cw_28.give_up("sq_mid_right_captain", sq_mid_right_captain, true)
                cw_29.give_up("sq_far_suicide_shanks", sq_far_suicide_shanks, true)
                cw_30.give_up("sq_near_suicide_shanks", sq_near_suicide_shanks, true)
                cw_31.give_up("sq_panic_vandal_front", sq_panic_vandal_front, true)
                cw_32.give_up("sq_panic_vandal_back", sq_panic_vandal_back, true)
                cw_33.give_up("sq_exit_dregs", sq_exit_dregs, true)
                cw_34.give_up("sq_exit_shanks", sq_exit_shanks, true)
                cw_36.give_up("sq_tank_drop", sq_tank_drop, true)
                cw_37.give_up("sq_chase_shanks", sq_chase_shanks, true)
                cw_38.give_up("sq_chase_dregs", sq_chase_dregs, true)
                cw_39.give_up("sq_chase_vandals", sq_chase_vandals, true)
                cw_40.give_up("sq_boss_left_capt", sq_boss_left_capt, true)
                cw_41.give_up("sq_shrieker_left", sq_shrieker_left, true)
                cw_42.give_up("sq_shrieker_center", sq_shrieker_center, true)
                cw_43.give_up("sq_shrieker_right", sq_shrieker_right, true)
                cw_44.give_up("sq_boss_tank", sq_boss_tank, true)
                cw_45.give_up("sq_boss_final", sq_boss_final, true)
                cw_46.give_up("sq_boss_right_vandal[0]", sq_boss_right_vandal[0], false)
                cw_47.give_up("sq_boss_right_vandal[1]", sq_boss_right_vandal[1], false)
                cw_48.give_up("sq_boss_right_shank[0]", sq_boss_right_shank[0], true)
                cw_49.give_up("sq_boss_right_shank[1]", sq_boss_right_shank[1], true)
                cw_50.give_up("sq_boss_right_shank[2]", sq_boss_right_shank[2], true)
                cw_51.give_up("sq_boss_right_shank[3]", sq_boss_right_shank[3], true)
                cw_52.give_up("sq_boss_right_shank[4]", sq_boss_right_shank[4], true)
                cw_53.give_up("sq_boss_right_capt[0]", sq_boss_right_capt[0], true)
                cw_54.give_up("sq_boss_right_capt[1]", sq_boss_right_capt[1], true)
                cw_55.give_up("sq_boss_left_dreg[0]", sq_boss_left_dreg[0], false)
                cw_56.give_up("sq_boss_left_dreg[1]", sq_boss_left_dreg[1], false)
                cw_57.give_up("sq_boss_left_dreg[2]", sq_boss_left_dreg[2], false)
                cw_58.give_up("sq_boss_left_dreg[3]", sq_boss_left_dreg[3], false)
                cw_59.give_up("sq_boss_left_sniper[0]", sq_boss_left_sniper[0], false)
                cw_60.give_up("sq_boss_left_sniper[1]", sq_boss_left_sniper[1], false)
                cw_61.give_up("sq_boss_left_sniper[2]", sq_boss_left_sniper[2], false)
                cw_62.give_up("sq_boss_left_sniper[3]", sq_boss_left_sniper[3], false)
                cw_63.give_up("sq_boss_left_sniper[4]", sq_boss_left_sniper[4], false)
                cw_64.give_up("sq_boss_left_sniper[5]", sq_boss_left_sniper[5], false)
                cw_65.give_up("sq_boss_left_sniper[6]", sq_boss_left_sniper[6], false)
                cw_66.give_up("sq_boss_left_maj_shank[0]", sq_boss_left_maj_shank[0], true)
                cw_67.give_up("sq_boss_left_maj_shank[1]", sq_boss_left_maj_shank[1], true)
                cw_68.give_up("sq_boss_third_exp_shanks[0]", sq_boss_third_exp_shanks[0], true)
                cw_69.give_up("sq_boss_third_exp_shanks[1]", sq_boss_third_exp_shanks[1], true)
                cw_70.give_up("sq_boss_third_exp_shanks[2]", sq_boss_third_exp_shanks[2], true)
                cw_71.give_up("sq_boss_third_exp_shanks[3]", sq_boss_third_exp_shanks[3], true)
                cw_72.give_up("sq_boss_third_dreggs[0]", sq_boss_third_dreggs[0], true)
                cw_73.give_up("sq_boss_third_dreggs[1]", sq_boss_third_dreggs[1], true)
                cw_74.give_up("sq_boss_third_dreggs[2]", sq_boss_third_dreggs[2], true)
                cw_75.give_up("sq_boss_third_dreggs[3]", sq_boss_third_dreggs[3], true)
                cw_76.give_up("sq_boss_shanks_rain[0]", sq_boss_shanks_rain[0], true)
                cw_77.give_up("sq_boss_shanks_rain[1]", sq_boss_shanks_rain[1], true)
                cw_78.give_up("sq_boss_shanks_rain[2]", sq_boss_shanks_rain[2], true)
                cw_79.give_up("sq_boss_shanks_rain[3]", sq_boss_shanks_rain[3], true)
                cw_80.give_up("sq_end_dregs[0]", sq_end_dregs[0], true)
                cw_81.give_up("sq_end_dregs[1]", sq_end_dregs[1], true)
                cw_82.give_up("sq_end_dregs[2]", sq_end_dregs[2], true)
                cw_83.give_up("sq_end_dregs[3]", sq_end_dregs[3], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_eye_capt_bouncer:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_eye_shanks:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_eye_dagger_dregs:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_eye_shank_bait:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_eye_sword_vandal[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_eye_sword_vandal[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_eye_exit_dregs[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_eye_exit_dregs[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_eye_exit_dregs[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_eye_boss:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_front_left_dreg:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_mid_left_dreg:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_maj_captain_left_flank:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_left_flank_vandals:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_front_left_captain:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_front_left_vandals:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_front_right_vandals:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_far_right_dregs:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_mid_right_vandals:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_front_right_captain:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_mid_right_captain:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_far_suicide_shanks:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_near_suicide_shanks:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_panic_vandal_front:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_panic_vandal_back:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_exit_dregs:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_exit_shanks:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_tank:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_tank_drop:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chase_shanks:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chase_dregs:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chase_vandals:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_left_capt:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shrieker_left:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shrieker_center:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shrieker_right:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_tank:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_final:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_right_shank[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_right_shank[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_right_shank[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_right_shank[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_right_shank[4]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_right_capt[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_right_capt[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_left_maj_shank[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_left_maj_shank[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_third_exp_shanks[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_third_exp_shanks[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_third_exp_shanks[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_third_exp_shanks[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_third_dreggs[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_third_dreggs[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_third_dreggs[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_third_dreggs[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_shanks_rain[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_shanks_rain[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_shanks_rain[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_shanks_rain[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_end_dregs[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_end_dregs[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_end_dregs[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_end_dregs[3]:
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
    if sq == sq_eye_capt_bouncer:
        return cw_0.still_for()
    if sq == sq_eye_snipers:
        return cw_1.still_for()
    if sq == sq_eye_shock_vandals:
        return cw_2.still_for()
    if sq == sq_eye_shanks:
        return cw_3.still_for()
    if sq == sq_eye_dagger_dregs:
        return cw_4.still_for()
    if sq == sq_eye_shank_bait:
        return cw_5.still_for()
    if sq == sq_eye_sword_vandal[0]:
        return cw_6.still_for()
    if sq == sq_eye_sword_vandal[1]:
        return cw_7.still_for()
    if sq == sq_eye_exit_dregs[0]:
        return cw_8.still_for()
    if sq == sq_eye_exit_dregs[1]:
        return cw_9.still_for()
    if sq == sq_eye_exit_dregs[2]:
        return cw_10.still_for()
    if sq == sq_eye_boss:
        return cw_11.still_for()
    if sq == sq_front_left_dreg:
        return cw_12.still_for()
    if sq == sq_captain_left_flank:
        return cw_13.still_for()
    if sq == sq_mid_left_dreg:
        return cw_14.still_for()
    if sq == sq_far_left_vandals:
        return cw_15.still_for()
    if sq == sq_maj_captain_left_flank:
        return cw_16.still_for()
    if sq == sq_left_flank_vandals:
        return cw_17.still_for()
    if sq == sq_front_left_captain:
        return cw_18.still_for()
    if sq == sq_front_left_vandals:
        return cw_19.still_for()
    if sq == sq_far_balcony_sniper_left:
        return cw_20.still_for()
    if sq == sq_far_balcony_sniper_center:
        return cw_21.still_for()
    if sq == sq_far_balcony_sniper_right:
        return cw_22.still_for()
    if sq == sq_near_balcony_snipers:
        return cw_23.still_for()
    if sq == sq_front_right_vandals:
        return cw_24.still_for()
    if sq == sq_far_right_dregs:
        return cw_25.still_for()
    if sq == sq_mid_right_vandals:
        return cw_26.still_for()
    if sq == sq_front_right_captain:
        return cw_27.still_for()
    if sq == sq_mid_right_captain:
        return cw_28.still_for()
    if sq == sq_far_suicide_shanks:
        return cw_29.still_for()
    if sq == sq_near_suicide_shanks:
        return cw_30.still_for()
    if sq == sq_panic_vandal_front:
        return cw_31.still_for()
    if sq == sq_panic_vandal_back:
        return cw_32.still_for()
    if sq == sq_exit_dregs:
        return cw_33.still_for()
    if sq == sq_exit_shanks:
        return cw_34.still_for()
    if sq == sq_tank:
        return cw_35.still_for()
    if sq == sq_tank_drop:
        return cw_36.still_for()
    if sq == sq_chase_shanks:
        return cw_37.still_for()
    if sq == sq_chase_dregs:
        return cw_38.still_for()
    if sq == sq_chase_vandals:
        return cw_39.still_for()
    if sq == sq_boss_left_capt:
        return cw_40.still_for()
    if sq == sq_shrieker_left:
        return cw_41.still_for()
    if sq == sq_shrieker_center:
        return cw_42.still_for()
    if sq == sq_shrieker_right:
        return cw_43.still_for()
    if sq == sq_boss_tank:
        return cw_44.still_for()
    if sq == sq_boss_final:
        return cw_45.still_for()
    if sq == sq_boss_right_vandal[0]:
        return cw_46.still_for()
    if sq == sq_boss_right_vandal[1]:
        return cw_47.still_for()
    if sq == sq_boss_right_shank[0]:
        return cw_48.still_for()
    if sq == sq_boss_right_shank[1]:
        return cw_49.still_for()
    if sq == sq_boss_right_shank[2]:
        return cw_50.still_for()
    if sq == sq_boss_right_shank[3]:
        return cw_51.still_for()
    if sq == sq_boss_right_shank[4]:
        return cw_52.still_for()
    if sq == sq_boss_right_capt[0]:
        return cw_53.still_for()
    if sq == sq_boss_right_capt[1]:
        return cw_54.still_for()
    if sq == sq_boss_left_dreg[0]:
        return cw_55.still_for()
    if sq == sq_boss_left_dreg[1]:
        return cw_56.still_for()
    if sq == sq_boss_left_dreg[2]:
        return cw_57.still_for()
    if sq == sq_boss_left_dreg[3]:
        return cw_58.still_for()
    if sq == sq_boss_left_sniper[0]:
        return cw_59.still_for()
    if sq == sq_boss_left_sniper[1]:
        return cw_60.still_for()
    if sq == sq_boss_left_sniper[2]:
        return cw_61.still_for()
    if sq == sq_boss_left_sniper[3]:
        return cw_62.still_for()
    if sq == sq_boss_left_sniper[4]:
        return cw_63.still_for()
    if sq == sq_boss_left_sniper[5]:
        return cw_64.still_for()
    if sq == sq_boss_left_sniper[6]:
        return cw_65.still_for()
    if sq == sq_boss_left_maj_shank[0]:
        return cw_66.still_for()
    if sq == sq_boss_left_maj_shank[1]:
        return cw_67.still_for()
    if sq == sq_boss_third_exp_shanks[0]:
        return cw_68.still_for()
    if sq == sq_boss_third_exp_shanks[1]:
        return cw_69.still_for()
    if sq == sq_boss_third_exp_shanks[2]:
        return cw_70.still_for()
    if sq == sq_boss_third_exp_shanks[3]:
        return cw_71.still_for()
    if sq == sq_boss_third_dreggs[0]:
        return cw_72.still_for()
    if sq == sq_boss_third_dreggs[1]:
        return cw_73.still_for()
    if sq == sq_boss_third_dreggs[2]:
        return cw_74.still_for()
    if sq == sq_boss_third_dreggs[3]:
        return cw_75.still_for()
    if sq == sq_boss_shanks_rain[0]:
        return cw_76.still_for()
    if sq == sq_boss_shanks_rain[1]:
        return cw_77.still_for()
    if sq == sq_boss_shanks_rain[2]:
        return cw_78.still_for()
    if sq == sq_boss_shanks_rain[3]:
        return cw_79.still_for()
    if sq == sq_end_dregs[0]:
        return cw_80.still_for()
    if sq == sq_end_dregs[1]:
        return cw_81.still_for()
    if sq == sq_end_dregs[2]:
        return cw_82.still_for()
    if sq == sq_end_dregs[3]:
        return cw_83.still_for()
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
        carry_mark(sq)
        sq.place()

def place_arrays(groups):
    for group in groups:
        for sq in group:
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

def begin_eye():
    o_side_door.create()
    o_side_door.set_device_position(1)
    sc_eye.wake()

script sc_eye():
    pt_eye_start.reset()
    sleep_until(pt_eye_start.is_triggered())
    fight([sq_eye_capt_bouncer, sq_eye_snipers, sq_eye_shock_vandals, sq_eye_shanks, sq_eye_dagger_dregs, sq_eye_shank_bait], [sq_eye_sword_vandal])
    fight([], [sq_eye_exit_dregs])
    place_squads([sq_eye_boss], [])
    wait_fall(sq_eye_boss__boss)
    sleep_until(squads_dead([sq_eye_boss], []))
    eye_done = true

def eye_cleared():
    return eye_done

def begin_bay():
    sc_bay.wake()

# The hall at its volume, the overlook's snipers at theirs, the bay's squads at the bay's.
script sc_bay():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from tester runs
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    hall_player_trigger.reset()
    overlook_player_trigger.reset()
    bay_player_trigger.reset()
    sleep_until(hall_player_trigger.is_triggered())
    fight([sq_front_left_dreg, sq_captain_left_flank, sq_mid_left_dreg, sq_far_left_vandals, sq_maj_captain_left_flank, sq_left_flank_vandals, sq_front_left_captain, sq_front_left_vandals], [])
    sleep_until(overlook_player_trigger.is_triggered())
    fight([sq_far_balcony_sniper_left, sq_far_balcony_sniper_center, sq_far_balcony_sniper_right, sq_near_balcony_snipers], [])
    sleep_until(bay_player_trigger.is_triggered())
    fight([sq_front_right_vandals, sq_far_right_dregs, sq_mid_right_vandals, sq_front_right_captain, sq_mid_right_captain, sq_far_suicide_shanks, sq_near_suicide_shanks, sq_panic_vandal_front, sq_panic_vandal_back, sq_exit_dregs, sq_exit_shanks], [])
    bay_done = true

def bay_cleared():
    return bay_done

def begin_tank():
    sc_tank.wake()

script sc_tank():
    place_squads([sq_tank, sq_tank_drop], [])
    wait_fall(sq_tank__pilot)
    sleep_until(squads_dead([sq_tank, sq_tank_drop], []))
    tank_done = true

def tank_cleared():
    return tank_done

def begin_chase():
    sc_chase.wake()

script sc_chase():
    depot_player_trigger.reset()
    sleep_until(depot_player_trigger.is_triggered())
    fight([sq_chase_shanks, sq_chase_dregs, sq_chase_vandals], [])
    chase_done = true

def chase_cleared():
    return chase_done

def begin_boss():
    sc_boss.wake()

# The escorts, the boss's tank, then the final boss; the shanks' rain and the shriekers with the escorts.
script sc_boss():
    pt_boss_trigger.reset()
    sleep_until(pt_boss_trigger.is_triggered())
    place_squads([sq_boss_left_capt, sq_shrieker_left, sq_shrieker_center, sq_shrieker_right, sq_boss_tank], [sq_boss_right_vandal, sq_boss_right_shank, sq_boss_right_capt, sq_boss_left_dreg, sq_boss_left_sniper, sq_boss_left_maj_shank, sq_boss_third_exp_shanks, sq_boss_third_dreggs, sq_boss_shanks_rain])
    wait_fall(sq_boss_tank__boss)
    place_squads([sq_boss_final], [])
    wait_fall(sq_boss_final__boss)
    sleep_until(squads_dead([sq_boss_left_capt, sq_shrieker_left, sq_shrieker_center, sq_shrieker_right, sq_boss_tank, sq_boss_final], [sq_boss_right_vandal, sq_boss_right_shank, sq_boss_right_capt, sq_boss_left_dreg, sq_boss_left_sniper, sq_boss_left_maj_shank, sq_boss_third_exp_shanks, sq_boss_third_dreggs, sq_boss_shanks_rain]))
    boss_done = true

def boss_cleared():
    return boss_done

def begin_end():
    sc_end.wake()

script sc_end():
    fight([], [sq_end_dregs])
    end_done = true

def end_cleared():
    return end_done

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_eye_capt_bouncer.area_passed()
