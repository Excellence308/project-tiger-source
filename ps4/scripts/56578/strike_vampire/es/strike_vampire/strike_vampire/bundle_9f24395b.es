# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_vampire\strike_vampire\bundle_9f24395b.es
#
# The moon bay: the encounter of the six moon-bay phases, bundle 0x9f24395b (no name found). The
# eye, the bay, the tank, the chase, the boss fight and the end dregs. The side door (o_side_door)
# is opened with the eye. The boss starts at its volume or after 120 s (ours), and the boss room's
# teleport of players (teleport_players_boss, ho_teleport_boss, of_teleport_boss) is armed then;
# when the game used it is not known. The order and which squad belongs to which phase are ours.
# Not written: the bubble shield, the anti-cheese objects and the tank's teleport.

@activity_bundle(0x9f24395b)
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
squad_member sq_eye_boss__boss
squad_member sq_tank__pilot
squad_member sq_boss_tank__boss
squad_member sq_boss_final__boss
object o_side_door
static_array<object, 4> teleport_players_boss
hop_on ho_teleport_boss
object_filter of_teleport_boss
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
squad sq_boss_left_capt
squad sq_boss_tank
squad sq_boss_final
static_array<squad, 4> sq_end_dregs
strike_vampire_squadwait cw_0
strike_vampire_squadwait cw_1
strike_vampire_squadwait cw_2
strike_vampire_squadwait cw_3
strike_vampire_squadwait cw_4
strike_vampire_squadwait cw_5
strike_vampire_squadwait cw_6
strike_vampire_squadwait cw_7
strike_vampire_squadwait cw_8
strike_vampire_squadwait cw_9
strike_vampire_squadwait cw_10
strike_vampire_squadwait cw_11
strike_vampire_squadwait cw_12
strike_vampire_squadwait cw_13
strike_vampire_squadwait cw_14
strike_vampire_squadwait cw_15
strike_vampire_squadwait cw_16
strike_vampire_squadwait cw_17
strike_vampire_squadwait cw_18
strike_vampire_squadwait cw_19
strike_vampire_squadwait cw_20
strike_vampire_squadwait cw_21
strike_vampire_squadwait cw_22
strike_vampire_squadwait cw_23
strike_vampire_squadwait cw_24
strike_vampire_squadwait cw_25
strike_vampire_squadwait cw_26
strike_vampire_squadwait cw_27
strike_vampire_squadwait cw_28
strike_vampire_squadwait cw_29
strike_vampire_squadwait cw_30
strike_vampire_squadwait cw_31
strike_vampire_squadwait cw_32
strike_vampire_squadwait cw_33
strike_vampire_squadwait cw_34
strike_vampire_squadwait cw_35
strike_vampire_squadwait cw_36
strike_vampire_squadwait cw_37
strike_vampire_squadwait cw_38
strike_vampire_squadwait cw_39
strike_vampire_squadwait cw_40
strike_vampire_squadwait cw_41
strike_vampire_squadwait cw_42
strike_vampire_squadwait cw_43
strike_vampire_squadwait cw_44
strike_vampire_squadwait cw_45
strike_vampire_squadwait cw_46
strike_vampire_squadwait cw_47
strike_vampire_squadwait cw_48
strike_vampire_squadwait cw_49
strike_vampire_squadwait cw_50
strike_vampire_squadwait cw_51
strike_vampire_squadwait cw_52
strike_vampire_squadwait cw_53
strike_vampire_squadwait cw_54
strike_vampire_squadwait cw_55
strike_vampire_squadwait cw_56
strike_vampire_squadwait cw_57
strike_vampire_squadwait cw_58
strike_vampire_squadwait cw_59
strike_vampire_squadwait cw_60
strike_vampire_squadwait cw_61
strike_vampire_squadwait cw_62
strike_vampire_squadwait cw_63

def arm_squad(sq):
    pass

# The wait on a squad (ours, see strike_vampire_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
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
    if sq == sq_front_left_dreg:
        cw_11.mark()
    if sq == sq_captain_left_flank:
        cw_12.mark()
    if sq == sq_mid_left_dreg:
        cw_13.mark()
    if sq == sq_far_left_vandals:
        cw_14.mark()
    if sq == sq_maj_captain_left_flank:
        cw_15.mark()
    if sq == sq_left_flank_vandals:
        cw_16.mark()
    if sq == sq_front_left_captain:
        cw_17.mark()
    if sq == sq_front_left_vandals:
        cw_18.mark()
    if sq == sq_far_balcony_sniper_left:
        cw_19.mark()
    if sq == sq_far_balcony_sniper_center:
        cw_20.mark()
    if sq == sq_far_balcony_sniper_right:
        cw_21.mark()
    if sq == sq_near_balcony_snipers:
        cw_22.mark()
    if sq == sq_front_right_vandals:
        cw_23.mark()
    if sq == sq_far_right_dregs:
        cw_24.mark()
    if sq == sq_mid_right_vandals:
        cw_25.mark()
    if sq == sq_front_right_captain:
        cw_26.mark()
    if sq == sq_mid_right_captain:
        cw_27.mark()
    if sq == sq_far_suicide_shanks:
        cw_28.mark()
    if sq == sq_near_suicide_shanks:
        cw_29.mark()
    if sq == sq_panic_vandal_front:
        cw_30.mark()
    if sq == sq_panic_vandal_back:
        cw_31.mark()
    if sq == sq_exit_dregs:
        cw_32.mark()
    if sq == sq_exit_shanks:
        cw_33.mark()
    if sq == sq_chase_shanks:
        cw_34.mark()
    if sq == sq_chase_dregs:
        cw_35.mark()
    if sq == sq_chase_vandals:
        cw_36.mark()
    if sq == sq_boss_left_capt:
        cw_37.mark()
    if sq == sq_boss_right_vandal[0]:
        cw_38.mark()
    if sq == sq_boss_right_vandal[1]:
        cw_39.mark()
    if sq == sq_boss_right_shank[0]:
        cw_40.mark()
    if sq == sq_boss_right_shank[1]:
        cw_41.mark()
    if sq == sq_boss_right_shank[2]:
        cw_42.mark()
    if sq == sq_boss_right_shank[3]:
        cw_43.mark()
    if sq == sq_boss_right_shank[4]:
        cw_44.mark()
    if sq == sq_boss_right_capt[0]:
        cw_45.mark()
    if sq == sq_boss_right_capt[1]:
        cw_46.mark()
    if sq == sq_boss_left_dreg[0]:
        cw_47.mark()
    if sq == sq_boss_left_dreg[1]:
        cw_48.mark()
    if sq == sq_boss_left_dreg[2]:
        cw_49.mark()
    if sq == sq_boss_left_dreg[3]:
        cw_50.mark()
    if sq == sq_boss_left_sniper[0]:
        cw_51.mark()
    if sq == sq_boss_left_sniper[1]:
        cw_52.mark()
    if sq == sq_boss_left_sniper[2]:
        cw_53.mark()
    if sq == sq_boss_left_sniper[3]:
        cw_54.mark()
    if sq == sq_boss_left_sniper[4]:
        cw_55.mark()
    if sq == sq_boss_left_sniper[5]:
        cw_56.mark()
    if sq == sq_boss_left_sniper[6]:
        cw_57.mark()
    if sq == sq_boss_left_maj_shank[0]:
        cw_58.mark()
    if sq == sq_boss_left_maj_shank[1]:
        cw_59.mark()
    if sq == sq_end_dregs[0]:
        cw_60.mark()
    if sq == sq_end_dregs[1]:
        cw_61.mark()
    if sq == sq_end_dregs[2]:
        cw_62.mark()
    if sq == sq_end_dregs[3]:
        cw_63.mark()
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
    if sq == sq_front_left_dreg:
        return cw_11.gone(sq_front_left_dreg, "sq_front_left_dreg", false, "")
    if sq == sq_captain_left_flank:
        return cw_12.gone(sq_captain_left_flank, "sq_captain_left_flank", false, "")
    if sq == sq_mid_left_dreg:
        return cw_13.gone(sq_mid_left_dreg, "sq_mid_left_dreg", false, "")
    if sq == sq_far_left_vandals:
        return cw_14.gone(sq_far_left_vandals, "sq_far_left_vandals", false, "")
    if sq == sq_maj_captain_left_flank:
        return cw_15.gone(sq_maj_captain_left_flank, "sq_maj_captain_left_flank", false, "")
    if sq == sq_left_flank_vandals:
        return cw_16.gone(sq_left_flank_vandals, "sq_left_flank_vandals", false, "")
    if sq == sq_front_left_captain:
        return cw_17.gone(sq_front_left_captain, "sq_front_left_captain", false, "")
    if sq == sq_front_left_vandals:
        return cw_18.gone(sq_front_left_vandals, "sq_front_left_vandals", false, "")
    if sq == sq_far_balcony_sniper_left:
        return cw_19.gone(sq_far_balcony_sniper_left, "sq_far_balcony_sniper_left", false, "")
    if sq == sq_far_balcony_sniper_center:
        return cw_20.gone(sq_far_balcony_sniper_center, "sq_far_balcony_sniper_center", false, "")
    if sq == sq_far_balcony_sniper_right:
        return cw_21.gone(sq_far_balcony_sniper_right, "sq_far_balcony_sniper_right", false, "")
    if sq == sq_near_balcony_snipers:
        return cw_22.gone(sq_near_balcony_snipers, "sq_near_balcony_snipers", false, "")
    if sq == sq_front_right_vandals:
        return cw_23.gone(sq_front_right_vandals, "sq_front_right_vandals", false, "")
    if sq == sq_far_right_dregs:
        return cw_24.gone(sq_far_right_dregs, "sq_far_right_dregs", false, "")
    if sq == sq_mid_right_vandals:
        return cw_25.gone(sq_mid_right_vandals, "sq_mid_right_vandals", false, "")
    if sq == sq_front_right_captain:
        return cw_26.gone(sq_front_right_captain, "sq_front_right_captain", false, "")
    if sq == sq_mid_right_captain:
        return cw_27.gone(sq_mid_right_captain, "sq_mid_right_captain", false, "")
    if sq == sq_far_suicide_shanks:
        return cw_28.gone(sq_far_suicide_shanks, "sq_far_suicide_shanks", false, "")
    if sq == sq_near_suicide_shanks:
        return cw_29.gone(sq_near_suicide_shanks, "sq_near_suicide_shanks", false, "")
    if sq == sq_panic_vandal_front:
        return cw_30.gone(sq_panic_vandal_front, "sq_panic_vandal_front", false, "")
    if sq == sq_panic_vandal_back:
        return cw_31.gone(sq_panic_vandal_back, "sq_panic_vandal_back", false, "")
    if sq == sq_exit_dregs:
        return cw_32.gone(sq_exit_dregs, "sq_exit_dregs", false, "")
    if sq == sq_exit_shanks:
        return cw_33.gone(sq_exit_shanks, "sq_exit_shanks", false, "")
    if sq == sq_chase_shanks:
        return cw_34.gone(sq_chase_shanks, "sq_chase_shanks", false, "")
    if sq == sq_chase_dregs:
        return cw_35.gone(sq_chase_dregs, "sq_chase_dregs", false, "")
    if sq == sq_chase_vandals:
        return cw_36.gone(sq_chase_vandals, "sq_chase_vandals", false, "")
    if sq == sq_boss_left_capt:
        return cw_37.gone(sq_boss_left_capt, "sq_boss_left_capt", true, "in the last fight of this world, before its end")
    if sq == sq_boss_right_vandal[0]:
        return cw_38.gone(sq_boss_right_vandal[0], "sq_boss_right_vandal[0]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_right_vandal[1]:
        return cw_39.gone(sq_boss_right_vandal[1], "sq_boss_right_vandal[1]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_right_shank[0]:
        return cw_40.gone(sq_boss_right_shank[0], "sq_boss_right_shank[0]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_right_shank[1]:
        return cw_41.gone(sq_boss_right_shank[1], "sq_boss_right_shank[1]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_right_shank[2]:
        return cw_42.gone(sq_boss_right_shank[2], "sq_boss_right_shank[2]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_right_shank[3]:
        return cw_43.gone(sq_boss_right_shank[3], "sq_boss_right_shank[3]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_right_shank[4]:
        return cw_44.gone(sq_boss_right_shank[4], "sq_boss_right_shank[4]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_right_capt[0]:
        return cw_45.gone(sq_boss_right_capt[0], "sq_boss_right_capt[0]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_right_capt[1]:
        return cw_46.gone(sq_boss_right_capt[1], "sq_boss_right_capt[1]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_left_dreg[0]:
        return cw_47.gone(sq_boss_left_dreg[0], "sq_boss_left_dreg[0]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_left_dreg[1]:
        return cw_48.gone(sq_boss_left_dreg[1], "sq_boss_left_dreg[1]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_left_dreg[2]:
        return cw_49.gone(sq_boss_left_dreg[2], "sq_boss_left_dreg[2]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_left_dreg[3]:
        return cw_50.gone(sq_boss_left_dreg[3], "sq_boss_left_dreg[3]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_left_sniper[0]:
        return cw_51.gone(sq_boss_left_sniper[0], "sq_boss_left_sniper[0]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_left_sniper[1]:
        return cw_52.gone(sq_boss_left_sniper[1], "sq_boss_left_sniper[1]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_left_sniper[2]:
        return cw_53.gone(sq_boss_left_sniper[2], "sq_boss_left_sniper[2]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_left_sniper[3]:
        return cw_54.gone(sq_boss_left_sniper[3], "sq_boss_left_sniper[3]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_left_sniper[4]:
        return cw_55.gone(sq_boss_left_sniper[4], "sq_boss_left_sniper[4]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_left_sniper[5]:
        return cw_56.gone(sq_boss_left_sniper[5], "sq_boss_left_sniper[5]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_left_sniper[6]:
        return cw_57.gone(sq_boss_left_sniper[6], "sq_boss_left_sniper[6]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_left_maj_shank[0]:
        return cw_58.gone(sq_boss_left_maj_shank[0], "sq_boss_left_maj_shank[0]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_left_maj_shank[1]:
        return cw_59.gone(sq_boss_left_maj_shank[1], "sq_boss_left_maj_shank[1]", true, "in the last fight of this world, before its end")
    if sq == sq_end_dregs[0]:
        return cw_60.gone(sq_end_dregs[0], "sq_end_dregs[0]", false, "")
    if sq == sq_end_dregs[1]:
        return cw_61.gone(sq_end_dregs[1], "sq_end_dregs[1]", false, "")
    if sq == sq_end_dregs[2]:
        return cw_62.gone(sq_end_dregs[2], "sq_end_dregs[2]", false, "")
    if sq == sq_end_dregs[3]:
        return cw_63.gone(sq_end_dregs[3], "sq_end_dregs[3]", false, "")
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
        held = cw_11.observe(sq_front_left_dreg, "sq_front_left_dreg", false, "") or held
        held = cw_12.observe(sq_captain_left_flank, "sq_captain_left_flank", false, "") or held
        held = cw_13.observe(sq_mid_left_dreg, "sq_mid_left_dreg", false, "") or held
        held = cw_14.observe(sq_far_left_vandals, "sq_far_left_vandals", false, "") or held
        held = cw_15.observe(sq_maj_captain_left_flank, "sq_maj_captain_left_flank", false, "") or held
        held = cw_16.observe(sq_left_flank_vandals, "sq_left_flank_vandals", false, "") or held
        held = cw_17.observe(sq_front_left_captain, "sq_front_left_captain", false, "") or held
        held = cw_18.observe(sq_front_left_vandals, "sq_front_left_vandals", false, "") or held
        held = cw_19.observe(sq_far_balcony_sniper_left, "sq_far_balcony_sniper_left", false, "") or held
        held = cw_20.observe(sq_far_balcony_sniper_center, "sq_far_balcony_sniper_center", false, "") or held
        held = cw_21.observe(sq_far_balcony_sniper_right, "sq_far_balcony_sniper_right", false, "") or held
        held = cw_22.observe(sq_near_balcony_snipers, "sq_near_balcony_snipers", false, "") or held
        held = cw_23.observe(sq_front_right_vandals, "sq_front_right_vandals", false, "") or held
        held = cw_24.observe(sq_far_right_dregs, "sq_far_right_dregs", false, "") or held
        held = cw_25.observe(sq_mid_right_vandals, "sq_mid_right_vandals", false, "") or held
        held = cw_26.observe(sq_front_right_captain, "sq_front_right_captain", false, "") or held
        held = cw_27.observe(sq_mid_right_captain, "sq_mid_right_captain", false, "") or held
        held = cw_28.observe(sq_far_suicide_shanks, "sq_far_suicide_shanks", false, "") or held
        held = cw_29.observe(sq_near_suicide_shanks, "sq_near_suicide_shanks", false, "") or held
        held = cw_30.observe(sq_panic_vandal_front, "sq_panic_vandal_front", false, "") or held
        held = cw_31.observe(sq_panic_vandal_back, "sq_panic_vandal_back", false, "") or held
        held = cw_32.observe(sq_exit_dregs, "sq_exit_dregs", false, "") or held
        held = cw_33.observe(sq_exit_shanks, "sq_exit_shanks", false, "") or held
        held = cw_34.observe(sq_chase_shanks, "sq_chase_shanks", false, "") or held
        held = cw_35.observe(sq_chase_dregs, "sq_chase_dregs", false, "") or held
        held = cw_36.observe(sq_chase_vandals, "sq_chase_vandals", false, "") or held
        held = cw_37.observe(sq_boss_left_capt, "sq_boss_left_capt", true, "in the last fight of this world, before its end") or held
        held = cw_38.observe(sq_boss_right_vandal[0], "sq_boss_right_vandal[0]", true, "in the last fight of this world, before its end") or held
        held = cw_39.observe(sq_boss_right_vandal[1], "sq_boss_right_vandal[1]", true, "in the last fight of this world, before its end") or held
        held = cw_40.observe(sq_boss_right_shank[0], "sq_boss_right_shank[0]", true, "in the last fight of this world, before its end") or held
        held = cw_41.observe(sq_boss_right_shank[1], "sq_boss_right_shank[1]", true, "in the last fight of this world, before its end") or held
        held = cw_42.observe(sq_boss_right_shank[2], "sq_boss_right_shank[2]", true, "in the last fight of this world, before its end") or held
        held = cw_43.observe(sq_boss_right_shank[3], "sq_boss_right_shank[3]", true, "in the last fight of this world, before its end") or held
        held = cw_44.observe(sq_boss_right_shank[4], "sq_boss_right_shank[4]", true, "in the last fight of this world, before its end") or held
        held = cw_45.observe(sq_boss_right_capt[0], "sq_boss_right_capt[0]", true, "in the last fight of this world, before its end") or held
        held = cw_46.observe(sq_boss_right_capt[1], "sq_boss_right_capt[1]", true, "in the last fight of this world, before its end") or held
        held = cw_47.observe(sq_boss_left_dreg[0], "sq_boss_left_dreg[0]", true, "in the last fight of this world, before its end") or held
        held = cw_48.observe(sq_boss_left_dreg[1], "sq_boss_left_dreg[1]", true, "in the last fight of this world, before its end") or held
        held = cw_49.observe(sq_boss_left_dreg[2], "sq_boss_left_dreg[2]", true, "in the last fight of this world, before its end") or held
        held = cw_50.observe(sq_boss_left_dreg[3], "sq_boss_left_dreg[3]", true, "in the last fight of this world, before its end") or held
        held = cw_51.observe(sq_boss_left_sniper[0], "sq_boss_left_sniper[0]", true, "in the last fight of this world, before its end") or held
        held = cw_52.observe(sq_boss_left_sniper[1], "sq_boss_left_sniper[1]", true, "in the last fight of this world, before its end") or held
        held = cw_53.observe(sq_boss_left_sniper[2], "sq_boss_left_sniper[2]", true, "in the last fight of this world, before its end") or held
        held = cw_54.observe(sq_boss_left_sniper[3], "sq_boss_left_sniper[3]", true, "in the last fight of this world, before its end") or held
        held = cw_55.observe(sq_boss_left_sniper[4], "sq_boss_left_sniper[4]", true, "in the last fight of this world, before its end") or held
        held = cw_56.observe(sq_boss_left_sniper[5], "sq_boss_left_sniper[5]", true, "in the last fight of this world, before its end") or held
        held = cw_57.observe(sq_boss_left_sniper[6], "sq_boss_left_sniper[6]", true, "in the last fight of this world, before its end") or held
        held = cw_58.observe(sq_boss_left_maj_shank[0], "sq_boss_left_maj_shank[0]", true, "in the last fight of this world, before its end") or held
        held = cw_59.observe(sq_boss_left_maj_shank[1], "sq_boss_left_maj_shank[1]", true, "in the last fight of this world, before its end") or held
        held = cw_60.observe(sq_end_dregs[0], "sq_end_dregs[0]", false, "") or held
        held = cw_61.observe(sq_end_dregs[1], "sq_end_dregs[1]", false, "") or held
        held = cw_62.observe(sq_end_dregs[2], "sq_end_dregs[2]", false, "") or held
        held = cw_63.observe(sq_end_dregs[3], "sq_end_dregs[3]", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_vampire: no squad report from the game yet in this world: waits hold")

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
    eye_done = true

def eye_cleared():
    return eye_done

def begin_bay():
    sc_bay.wake()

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

# the escorts and the boss's tank, then the final boss; the escorts left are given 60 s (ours)
script sc_boss():
    pt_boss_trigger.reset()
    sleep_until_timeout(pt_boss_trigger.is_triggered(), 120)  # open value: ours
    for teleport in teleport_players_boss:
        teleport.create()
    ho_teleport_boss.set_filter(of_teleport_boss)
    place_squads([sq_boss_left_capt, sq_boss_tank], [sq_boss_right_vandal, sq_boss_right_shank, sq_boss_right_capt, sq_boss_left_dreg, sq_boss_left_sniper, sq_boss_left_maj_shank])
    wait_fall(sq_boss_tank__boss)
    place_squads([sq_boss_final], [])
    wait_fall(sq_boss_final__boss)
    sleep_until_timeout(squads_dead([sq_boss_left_capt], [sq_boss_right_vandal, sq_boss_right_shank, sq_boss_right_capt, sq_boss_left_dreg, sq_boss_left_sniper, sq_boss_left_maj_shank]), 60)  # open value: ours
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
