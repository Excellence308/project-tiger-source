# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_dolphin_dlc03\strike_dolphin_dlc03\enc_dolphin_dome_c_dlc03.es
#
# Dome C: the encounter of phase01 to phase04, in the bundle enc_dolphin_dome_c_dlc03 (slice set
# 72). Fallen squads on the ground floor (initials, captains, shanks, stealth and snipers), the
# phase-two squads and the two majors, the three Fallen dropships and their drop squads, the Hive
# of the array (initial, trickle, boomers, drops, melee, shriekers, the final drops and fodder,
# the ship) with the Fallen initial squads, the last squad, the Hive and Fallen trash that come at
# the two trash volumes and the Hive of the basement (ogres, base and anchor squads). Authored
# from the row names; which squad belongs to which phase, and the order inside a phase, are ours
# (the rows say neither), set by analogy with the cosmo_portal_2 script of this project. Not
# written: the dropships' flight (their pilots, enter and exit paths), the lasers' and blocking
# grids' behaviour and their nutblocks, the shrieker spawn objects, the pheromone clouds, the
# heavy and special ammo drops, the Ghost prefab, the squad groups (the rows list no children),
# the AI objectives, the firing areas, the kill volume and the upstairs volume. The tendril clouds
# are made by objects.mjs.

@activity_bundle("enc_dolphin_dome_c_dlc03")
bool ground_done = false
bool majors_done = false
bool array_done = false
bool end_done = false
object o_basement_door01
trigger_volume tv_hivetrash01
player_trigger pt_hivetrash01 bind(tv_hivetrash01)
trigger_volume tv_hivetrash02
player_trigger pt_hivetrash02 bind(tv_hivetrash02)
trigger_volume tv_hive_array
player_trigger pt_hive_array bind(tv_hive_array)
squad sq_fallen_initial01
squad sq_fallen_captain01
squad sq_fallen_sniper01
squad sq_fallen_sniper02
squad sq_fallen_initial02
squad sq_fallen_initial02_major
squad sq_fallen_captain02
squad sq_fallen_sniper03
squad sq_fallen_sniper04
squad sq_fallen_initial03
squad sq_fallen_initial03_major
squad sq_fallen_captain03
squad sq_fallen_captain03_major
squad sq_fallen_sniper05
squad sq_fallen_sniper06
squad sq_fallen_captain05
squad sq_fallen_shanks
squad sq_fallen_shanks_1
squad sq_fallen_stealth
squad sq_fallen_stealth_1
squad sq_phase02_initial01
squad sq_phase02_initial02
squad sq_phase02_initial03
squad sq_phase02_initial04
squad sq_objective_major00
squad sq_objective_major00_adds
squad sq_phase02_reinforce01
squad sq_phase02_reinforce01_1
squad sq_objective_major01
squad sq_objective_major01_adds
squad sq_phase02_reinforce02
squad sq_phase02_reinforce02_1
squad sq_dropship_fallen01
squad sq_objective_dropsquad01
squad sq_objective_dropsquad02
squad sq_dropship_fallen02
squad sq_objective_dropsquad03
squad sq_objective_dropsquad04
squad sq_dropship_fallen03
squad sq_objective_dropsquad05
squad sq_objective_dropsquad06
squad sq_array_hive_initial
squad sq_array_hive_initial_1
squad sq_array_hive_initial_2
squad sq_array_fallen_initial
squad sq_array_fallen_initial_1
squad sq_array_hive_trickle
squad sq_array_hive_trickle_1
squad sq_array_hive_boomer
squad sq_array_hive_boomer_1
squad sq_array_hive_dropsquad
squad sq_array_hive_dropsquad_1
squad sq_array_hive_dropsquad_melee
squad sq_array_hive_dropsquad_melee_1
squad sq_array_hive_shrieker
squad sq_array_hive_shrieker_1
squad sq_array_hive_dropsquad_final
squad sq_array_hive_dropsquad_final_1
squad sq_array_hive_dropsquad_final_2
squad sq_array_hive_dropsquad_final_fodder
squad sq_array_hive_dropsquad_final_fodder_1
squad sq_array_hive_ship
squad sq_objective_endsquad
squad sq_hive_trash00
squad sq_hive_trash01
squad sq_hive_trash02
squad sq_hive_trash03
squad sq_hive_trash04
squad sq_hive_trash05
squad sq_hive_trash06
squad sq_fallen_trash05
squad sq_fallen_trash06
squad sq_fallen_trash_boss01
squad sq_fallen_trash_boss02
squad sq_fallen_trash_door
squad sq_hive_initial
squad sq_hive_initial_1
squad sq_hive_initial_2
squad sq_hive_initial_ogre
squad sq_hive_initial_ogre_1
squad sq_hive_initial_ogre_2
squad sq_hive_initial_reinforce
squad sq_hive_initial_reinforce_1
squad sq_base_fallen
squad sq_base_fallen_1
squad sq_base_fallen_2
squad sq_base_anchor
squad sq_base_anchor_1
squad sq_base_hive
squad sq_base_hive_1
squad sq_base_final_hive
squad sq_base_final_hive_1
squad sq_base_final_hive_2
squad sq_base_final_hive_3
strike_dolphin_dlc03_interact pf_strike_ghost01
strike_dolphin_dlc03_squadwait cw_0
strike_dolphin_dlc03_squadwait cw_1
strike_dolphin_dlc03_squadwait cw_2
strike_dolphin_dlc03_squadwait cw_3
strike_dolphin_dlc03_squadwait cw_4
strike_dolphin_dlc03_squadwait cw_5
strike_dolphin_dlc03_squadwait cw_6
strike_dolphin_dlc03_squadwait cw_7
strike_dolphin_dlc03_squadwait cw_8
strike_dolphin_dlc03_squadwait cw_9
strike_dolphin_dlc03_squadwait cw_10
strike_dolphin_dlc03_squadwait cw_11
strike_dolphin_dlc03_squadwait cw_12
strike_dolphin_dlc03_squadwait cw_13
strike_dolphin_dlc03_squadwait cw_14
strike_dolphin_dlc03_squadwait cw_15
strike_dolphin_dlc03_squadwait cw_16
strike_dolphin_dlc03_squadwait cw_17
strike_dolphin_dlc03_squadwait cw_18
strike_dolphin_dlc03_squadwait cw_19
strike_dolphin_dlc03_squadwait cw_20
strike_dolphin_dlc03_squadwait cw_21
strike_dolphin_dlc03_squadwait cw_22
strike_dolphin_dlc03_squadwait cw_23
strike_dolphin_dlc03_squadwait cw_24
strike_dolphin_dlc03_squadwait cw_25
strike_dolphin_dlc03_squadwait cw_26
strike_dolphin_dlc03_squadwait cw_27
strike_dolphin_dlc03_squadwait cw_28
strike_dolphin_dlc03_squadwait cw_29
strike_dolphin_dlc03_squadwait cw_30
strike_dolphin_dlc03_squadwait cw_31
strike_dolphin_dlc03_squadwait cw_32
strike_dolphin_dlc03_squadwait cw_33
strike_dolphin_dlc03_squadwait cw_34
strike_dolphin_dlc03_squadwait cw_35
strike_dolphin_dlc03_squadwait cw_36
strike_dolphin_dlc03_squadwait cw_37
strike_dolphin_dlc03_squadwait cw_38
strike_dolphin_dlc03_squadwait cw_39
strike_dolphin_dlc03_squadwait cw_40
strike_dolphin_dlc03_squadwait cw_41
strike_dolphin_dlc03_squadwait cw_42
strike_dolphin_dlc03_squadwait cw_43
strike_dolphin_dlc03_squadwait cw_44
strike_dolphin_dlc03_squadwait cw_45
strike_dolphin_dlc03_squadwait cw_46
strike_dolphin_dlc03_squadwait cw_47
strike_dolphin_dlc03_squadwait cw_48
strike_dolphin_dlc03_squadwait cw_49
strike_dolphin_dlc03_squadwait cw_50
strike_dolphin_dlc03_squadwait cw_51
strike_dolphin_dlc03_squadwait cw_52
strike_dolphin_dlc03_squadwait cw_53
strike_dolphin_dlc03_squadwait cw_54
strike_dolphin_dlc03_squadwait cw_55
strike_dolphin_dlc03_squadwait cw_56
strike_dolphin_dlc03_squadwait cw_57
strike_dolphin_dlc03_squadwait cw_58
strike_dolphin_dlc03_squadwait cw_59
strike_dolphin_dlc03_squadwait cw_60
strike_dolphin_dlc03_squadwait cw_61
strike_dolphin_dlc03_squadwait cw_62
strike_dolphin_dlc03_squadwait cw_63
strike_dolphin_dlc03_squadwait cw_64
strike_dolphin_dlc03_squadwait cw_65
strike_dolphin_dlc03_squadwait cw_66
strike_dolphin_dlc03_squadwait cw_67
strike_dolphin_dlc03_squadwait cw_68
strike_dolphin_dlc03_squadwait cw_69
strike_dolphin_dlc03_squadwait cw_70
strike_dolphin_dlc03_squadwait cw_71
strike_dolphin_dlc03_squadwait cw_72
strike_dolphin_dlc03_squadwait cw_73
strike_dolphin_dlc03_squadwait cw_74
strike_dolphin_dlc03_squadwait cw_75
strike_dolphin_dlc03_squadwait cw_76
strike_dolphin_dlc03_squadwait cw_77
strike_dolphin_dlc03_squadwait cw_78
strike_dolphin_dlc03_squadwait cw_79
strike_dolphin_dlc03_squadwait cw_80
strike_dolphin_dlc03_squadwait cw_81
strike_dolphin_dlc03_squadwait cw_82
strike_dolphin_dlc03_squadwait cw_83
strike_dolphin_dlc03_squadwait cw_84
strike_dolphin_dlc03_squadwait cw_85
strike_dolphin_dlc03_squadwait cw_86
strike_dolphin_dlc03_squadwait cw_87
strike_dolphin_dlc03_squadwait cw_88
strike_dolphin_dlc03_squadwait cw_89
strike_dolphin_dlc03_squadwait cw_90
strike_dolphin_dlc03_squadwait cw_91
strike_dolphin_dlc03_squadwait cw_92
strike_dolphin_dlc03_squadwait cw_93
static_array<strike_dolphin_dlc03_area_o_siva_tendril_cloud, 10> pf_base_siva_tendril_cloud
static_array<strike_dolphin_dlc03_area_o_siva_tendril_cloud, 9> pf_array_siva_tendril_cloud

def arm_squad(sq):
    pass

# The wait on a squad (ours, see strike_dolphin_dlc03_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_fallen_initial01:
        cw_0.mark()
    if sq == sq_fallen_captain01:
        cw_1.mark()
    if sq == sq_fallen_sniper01:
        cw_2.mark()
    if sq == sq_fallen_sniper02:
        cw_3.mark()
    if sq == sq_fallen_initial02:
        cw_4.mark()
    if sq == sq_fallen_initial02_major:
        cw_5.mark()
    if sq == sq_fallen_captain02:
        cw_6.mark()
    if sq == sq_fallen_sniper03:
        cw_7.mark()
    if sq == sq_fallen_sniper04:
        cw_8.mark()
    if sq == sq_fallen_initial03:
        cw_9.mark()
    if sq == sq_fallen_initial03_major:
        cw_10.mark()
    if sq == sq_fallen_captain03:
        cw_11.mark()
    if sq == sq_fallen_captain03_major:
        cw_12.mark()
    if sq == sq_fallen_sniper05:
        cw_13.mark()
    if sq == sq_fallen_sniper06:
        cw_14.mark()
    if sq == sq_fallen_captain05:
        cw_15.mark()
    if sq == sq_fallen_shanks:
        cw_16.mark()
    if sq == sq_fallen_shanks_1:
        cw_17.mark()
    if sq == sq_fallen_stealth:
        cw_18.mark()
    if sq == sq_fallen_stealth_1:
        cw_19.mark()
    if sq == sq_phase02_initial01:
        cw_20.mark()
    if sq == sq_phase02_initial02:
        cw_21.mark()
    if sq == sq_phase02_initial03:
        cw_22.mark()
    if sq == sq_phase02_initial04:
        cw_23.mark()
    if sq == sq_objective_major00:
        cw_24.mark()
    if sq == sq_objective_major00_adds:
        cw_25.mark()
    if sq == sq_phase02_reinforce01:
        cw_26.mark()
    if sq == sq_phase02_reinforce01_1:
        cw_27.mark()
    if sq == sq_objective_major01:
        cw_28.mark()
    if sq == sq_objective_major01_adds:
        cw_29.mark()
    if sq == sq_phase02_reinforce02:
        cw_30.mark()
    if sq == sq_phase02_reinforce02_1:
        cw_31.mark()
    if sq == sq_dropship_fallen01:
        cw_32.mark()
    if sq == sq_objective_dropsquad01:
        cw_33.mark()
    if sq == sq_objective_dropsquad02:
        cw_34.mark()
    if sq == sq_dropship_fallen02:
        cw_35.mark()
    if sq == sq_objective_dropsquad03:
        cw_36.mark()
    if sq == sq_objective_dropsquad04:
        cw_37.mark()
    if sq == sq_dropship_fallen03:
        cw_38.mark()
    if sq == sq_objective_dropsquad05:
        cw_39.mark()
    if sq == sq_objective_dropsquad06:
        cw_40.mark()
    if sq == sq_array_hive_initial:
        cw_41.mark()
    if sq == sq_array_hive_initial_1:
        cw_42.mark()
    if sq == sq_array_hive_initial_2:
        cw_43.mark()
    if sq == sq_array_fallen_initial:
        cw_44.mark()
    if sq == sq_array_fallen_initial_1:
        cw_45.mark()
    if sq == sq_array_hive_trickle:
        cw_46.mark()
    if sq == sq_array_hive_trickle_1:
        cw_47.mark()
    if sq == sq_array_hive_boomer:
        cw_48.mark()
    if sq == sq_array_hive_boomer_1:
        cw_49.mark()
    if sq == sq_array_hive_dropsquad:
        cw_50.mark()
    if sq == sq_array_hive_dropsquad_1:
        cw_51.mark()
    if sq == sq_array_hive_dropsquad_melee:
        cw_52.mark()
    if sq == sq_array_hive_dropsquad_melee_1:
        cw_53.mark()
    if sq == sq_array_hive_shrieker:
        cw_54.mark()
    if sq == sq_array_hive_shrieker_1:
        cw_55.mark()
    if sq == sq_array_hive_dropsquad_final:
        cw_56.mark()
    if sq == sq_array_hive_dropsquad_final_1:
        cw_57.mark()
    if sq == sq_array_hive_dropsquad_final_2:
        cw_58.mark()
    if sq == sq_array_hive_dropsquad_final_fodder:
        cw_59.mark()
    if sq == sq_array_hive_dropsquad_final_fodder_1:
        cw_60.mark()
    if sq == sq_array_hive_ship:
        cw_61.mark()
    if sq == sq_objective_endsquad:
        cw_62.mark()
    if sq == sq_hive_trash00:
        cw_63.mark()
    if sq == sq_hive_trash01:
        cw_64.mark()
    if sq == sq_hive_trash02:
        cw_65.mark()
    if sq == sq_hive_trash03:
        cw_66.mark()
    if sq == sq_hive_trash04:
        cw_67.mark()
    if sq == sq_hive_trash05:
        cw_68.mark()
    if sq == sq_hive_trash06:
        cw_69.mark()
    if sq == sq_fallen_trash05:
        cw_70.mark()
    if sq == sq_fallen_trash06:
        cw_71.mark()
    if sq == sq_fallen_trash_boss01:
        cw_72.mark()
    if sq == sq_fallen_trash_boss02:
        cw_73.mark()
    if sq == sq_fallen_trash_door:
        cw_74.mark()
    if sq == sq_hive_initial:
        cw_75.mark()
    if sq == sq_hive_initial_1:
        cw_76.mark()
    if sq == sq_hive_initial_2:
        cw_77.mark()
    if sq == sq_hive_initial_ogre:
        cw_78.mark()
    if sq == sq_hive_initial_ogre_1:
        cw_79.mark()
    if sq == sq_hive_initial_ogre_2:
        cw_80.mark()
    if sq == sq_hive_initial_reinforce:
        cw_81.mark()
    if sq == sq_hive_initial_reinforce_1:
        cw_82.mark()
    if sq == sq_base_fallen:
        cw_83.mark()
    if sq == sq_base_fallen_1:
        cw_84.mark()
    if sq == sq_base_fallen_2:
        cw_85.mark()
    if sq == sq_base_anchor:
        cw_86.mark()
    if sq == sq_base_anchor_1:
        cw_87.mark()
    if sq == sq_base_hive:
        cw_88.mark()
    if sq == sq_base_hive_1:
        cw_89.mark()
    if sq == sq_base_final_hive:
        cw_90.mark()
    if sq == sq_base_final_hive_1:
        cw_91.mark()
    if sq == sq_base_final_hive_2:
        cw_92.mark()
    if sq == sq_base_final_hive_3:
        cw_93.mark()
    pass

def squad_gone(sq):
    if sq == sq_fallen_initial01:
        return cw_0.gone(sq_fallen_initial01, "sq_fallen_initial01", false, "")
    if sq == sq_fallen_captain01:
        return cw_1.gone(sq_fallen_captain01, "sq_fallen_captain01", false, "")
    if sq == sq_fallen_sniper01:
        return cw_2.gone(sq_fallen_sniper01, "sq_fallen_sniper01", false, "")
    if sq == sq_fallen_sniper02:
        return cw_3.gone(sq_fallen_sniper02, "sq_fallen_sniper02", false, "")
    if sq == sq_fallen_initial02:
        return cw_4.gone(sq_fallen_initial02, "sq_fallen_initial02", false, "")
    if sq == sq_fallen_initial02_major:
        return cw_5.gone(sq_fallen_initial02_major, "sq_fallen_initial02_major", false, "")
    if sq == sq_fallen_captain02:
        return cw_6.gone(sq_fallen_captain02, "sq_fallen_captain02", false, "")
    if sq == sq_fallen_sniper03:
        return cw_7.gone(sq_fallen_sniper03, "sq_fallen_sniper03", false, "")
    if sq == sq_fallen_sniper04:
        return cw_8.gone(sq_fallen_sniper04, "sq_fallen_sniper04", false, "")
    if sq == sq_fallen_initial03:
        return cw_9.gone(sq_fallen_initial03, "sq_fallen_initial03", false, "")
    if sq == sq_fallen_initial03_major:
        return cw_10.gone(sq_fallen_initial03_major, "sq_fallen_initial03_major", false, "")
    if sq == sq_fallen_captain03:
        return cw_11.gone(sq_fallen_captain03, "sq_fallen_captain03", false, "")
    if sq == sq_fallen_captain03_major:
        return cw_12.gone(sq_fallen_captain03_major, "sq_fallen_captain03_major", false, "")
    if sq == sq_fallen_sniper05:
        return cw_13.gone(sq_fallen_sniper05, "sq_fallen_sniper05", false, "")
    if sq == sq_fallen_sniper06:
        return cw_14.gone(sq_fallen_sniper06, "sq_fallen_sniper06", false, "")
    if sq == sq_fallen_captain05:
        return cw_15.gone(sq_fallen_captain05, "sq_fallen_captain05", false, "")
    if sq == sq_fallen_shanks:
        return cw_16.gone(sq_fallen_shanks, "sq_fallen_shanks", false, "")
    if sq == sq_fallen_shanks_1:
        return cw_17.gone(sq_fallen_shanks_1, "sq_fallen_shanks_1", false, "")
    if sq == sq_fallen_stealth:
        return cw_18.gone(sq_fallen_stealth, "sq_fallen_stealth", false, "")
    if sq == sq_fallen_stealth_1:
        return cw_19.gone(sq_fallen_stealth_1, "sq_fallen_stealth_1", false, "")
    if sq == sq_phase02_initial01:
        return cw_20.gone(sq_phase02_initial01, "sq_phase02_initial01", false, "")
    if sq == sq_phase02_initial02:
        return cw_21.gone(sq_phase02_initial02, "sq_phase02_initial02", false, "")
    if sq == sq_phase02_initial03:
        return cw_22.gone(sq_phase02_initial03, "sq_phase02_initial03", false, "")
    if sq == sq_phase02_initial04:
        return cw_23.gone(sq_phase02_initial04, "sq_phase02_initial04", false, "")
    if sq == sq_objective_major00:
        return cw_24.gone(sq_objective_major00, "sq_objective_major00", false, "")
    if sq == sq_objective_major00_adds:
        return cw_25.gone(sq_objective_major00_adds, "sq_objective_major00_adds", false, "")
    if sq == sq_phase02_reinforce01:
        return cw_26.gone(sq_phase02_reinforce01, "sq_phase02_reinforce01", false, "")
    if sq == sq_phase02_reinforce01_1:
        return cw_27.gone(sq_phase02_reinforce01_1, "sq_phase02_reinforce01_1", false, "")
    if sq == sq_objective_major01:
        return cw_28.gone(sq_objective_major01, "sq_objective_major01", false, "")
    if sq == sq_objective_major01_adds:
        return cw_29.gone(sq_objective_major01_adds, "sq_objective_major01_adds", false, "")
    if sq == sq_phase02_reinforce02:
        return cw_30.gone(sq_phase02_reinforce02, "sq_phase02_reinforce02", false, "")
    if sq == sq_phase02_reinforce02_1:
        return cw_31.gone(sq_phase02_reinforce02_1, "sq_phase02_reinforce02_1", false, "")
    if sq == sq_dropship_fallen01:
        return cw_32.skip("sq_dropship_fallen01")
    if sq == sq_objective_dropsquad01:
        return cw_33.gone(sq_objective_dropsquad01, "sq_objective_dropsquad01", false, "")
    if sq == sq_objective_dropsquad02:
        return cw_34.gone(sq_objective_dropsquad02, "sq_objective_dropsquad02", false, "")
    if sq == sq_dropship_fallen02:
        return cw_35.skip("sq_dropship_fallen02")
    if sq == sq_objective_dropsquad03:
        return cw_36.gone(sq_objective_dropsquad03, "sq_objective_dropsquad03", false, "")
    if sq == sq_objective_dropsquad04:
        return cw_37.gone(sq_objective_dropsquad04, "sq_objective_dropsquad04", false, "")
    if sq == sq_dropship_fallen03:
        return cw_38.skip("sq_dropship_fallen03")
    if sq == sq_objective_dropsquad05:
        return cw_39.gone(sq_objective_dropsquad05, "sq_objective_dropsquad05", false, "")
    if sq == sq_objective_dropsquad06:
        return cw_40.gone(sq_objective_dropsquad06, "sq_objective_dropsquad06", false, "")
    if sq == sq_array_hive_initial:
        return cw_41.gone(sq_array_hive_initial, "sq_array_hive_initial", false, "")
    if sq == sq_array_hive_initial_1:
        return cw_42.gone(sq_array_hive_initial_1, "sq_array_hive_initial_1", false, "")
    if sq == sq_array_hive_initial_2:
        return cw_43.gone(sq_array_hive_initial_2, "sq_array_hive_initial_2", false, "")
    if sq == sq_array_fallen_initial:
        return cw_44.gone(sq_array_fallen_initial, "sq_array_fallen_initial", false, "")
    if sq == sq_array_fallen_initial_1:
        return cw_45.gone(sq_array_fallen_initial_1, "sq_array_fallen_initial_1", false, "")
    if sq == sq_array_hive_trickle:
        return cw_46.gone(sq_array_hive_trickle, "sq_array_hive_trickle", false, "")
    if sq == sq_array_hive_trickle_1:
        return cw_47.gone(sq_array_hive_trickle_1, "sq_array_hive_trickle_1", false, "")
    if sq == sq_array_hive_boomer:
        return cw_48.gone(sq_array_hive_boomer, "sq_array_hive_boomer", false, "")
    if sq == sq_array_hive_boomer_1:
        return cw_49.gone(sq_array_hive_boomer_1, "sq_array_hive_boomer_1", false, "")
    if sq == sq_array_hive_dropsquad:
        return cw_50.gone(sq_array_hive_dropsquad, "sq_array_hive_dropsquad", false, "")
    if sq == sq_array_hive_dropsquad_1:
        return cw_51.gone(sq_array_hive_dropsquad_1, "sq_array_hive_dropsquad_1", false, "")
    if sq == sq_array_hive_dropsquad_melee:
        return cw_52.gone(sq_array_hive_dropsquad_melee, "sq_array_hive_dropsquad_melee", false, "")
    if sq == sq_array_hive_dropsquad_melee_1:
        return cw_53.gone(sq_array_hive_dropsquad_melee_1, "sq_array_hive_dropsquad_melee_1", false, "")
    if sq == sq_array_hive_shrieker:
        return cw_54.gone(sq_array_hive_shrieker, "sq_array_hive_shrieker", false, "")
    if sq == sq_array_hive_shrieker_1:
        return cw_55.gone(sq_array_hive_shrieker_1, "sq_array_hive_shrieker_1", false, "")
    if sq == sq_array_hive_dropsquad_final:
        return cw_56.gone(sq_array_hive_dropsquad_final, "sq_array_hive_dropsquad_final", false, "")
    if sq == sq_array_hive_dropsquad_final_1:
        return cw_57.gone(sq_array_hive_dropsquad_final_1, "sq_array_hive_dropsquad_final_1", false, "")
    if sq == sq_array_hive_dropsquad_final_2:
        return cw_58.gone(sq_array_hive_dropsquad_final_2, "sq_array_hive_dropsquad_final_2", false, "")
    if sq == sq_array_hive_dropsquad_final_fodder:
        return cw_59.gone(sq_array_hive_dropsquad_final_fodder, "sq_array_hive_dropsquad_final_fodder", false, "")
    if sq == sq_array_hive_dropsquad_final_fodder_1:
        return cw_60.gone(sq_array_hive_dropsquad_final_fodder_1, "sq_array_hive_dropsquad_final_fodder_1", false, "")
    if sq == sq_array_hive_ship:
        return cw_61.gone(sq_array_hive_ship, "sq_array_hive_ship", false, "")
    if sq == sq_objective_endsquad:
        return cw_62.gone(sq_objective_endsquad, "sq_objective_endsquad", false, "")
    if sq == sq_hive_trash00:
        return cw_63.gone(sq_hive_trash00, "sq_hive_trash00", false, "")
    if sq == sq_hive_trash01:
        return cw_64.gone(sq_hive_trash01, "sq_hive_trash01", false, "")
    if sq == sq_hive_trash02:
        return cw_65.gone(sq_hive_trash02, "sq_hive_trash02", false, "")
    if sq == sq_hive_trash03:
        return cw_66.gone(sq_hive_trash03, "sq_hive_trash03", false, "")
    if sq == sq_hive_trash04:
        return cw_67.gone(sq_hive_trash04, "sq_hive_trash04", false, "")
    if sq == sq_hive_trash05:
        return cw_68.gone(sq_hive_trash05, "sq_hive_trash05", false, "")
    if sq == sq_hive_trash06:
        return cw_69.gone(sq_hive_trash06, "sq_hive_trash06", false, "")
    if sq == sq_fallen_trash05:
        return cw_70.gone(sq_fallen_trash05, "sq_fallen_trash05", false, "")
    if sq == sq_fallen_trash06:
        return cw_71.gone(sq_fallen_trash06, "sq_fallen_trash06", false, "")
    if sq == sq_fallen_trash_boss01:
        return cw_72.gone(sq_fallen_trash_boss01, "sq_fallen_trash_boss01", false, "")
    if sq == sq_fallen_trash_boss02:
        return cw_73.gone(sq_fallen_trash_boss02, "sq_fallen_trash_boss02", false, "")
    if sq == sq_fallen_trash_door:
        return cw_74.gone(sq_fallen_trash_door, "sq_fallen_trash_door", false, "")
    if sq == sq_hive_initial:
        return cw_75.gone(sq_hive_initial, "sq_hive_initial", false, "")
    if sq == sq_hive_initial_1:
        return cw_76.gone(sq_hive_initial_1, "sq_hive_initial_1", false, "")
    if sq == sq_hive_initial_2:
        return cw_77.gone(sq_hive_initial_2, "sq_hive_initial_2", false, "")
    if sq == sq_hive_initial_ogre:
        return cw_78.gone(sq_hive_initial_ogre, "sq_hive_initial_ogre", false, "")
    if sq == sq_hive_initial_ogre_1:
        return cw_79.gone(sq_hive_initial_ogre_1, "sq_hive_initial_ogre_1", false, "")
    if sq == sq_hive_initial_ogre_2:
        return cw_80.gone(sq_hive_initial_ogre_2, "sq_hive_initial_ogre_2", false, "")
    if sq == sq_hive_initial_reinforce:
        return cw_81.gone(sq_hive_initial_reinforce, "sq_hive_initial_reinforce", false, "")
    if sq == sq_hive_initial_reinforce_1:
        return cw_82.gone(sq_hive_initial_reinforce_1, "sq_hive_initial_reinforce_1", false, "")
    if sq == sq_base_fallen:
        return cw_83.gone(sq_base_fallen, "sq_base_fallen", false, "")
    if sq == sq_base_fallen_1:
        return cw_84.gone(sq_base_fallen_1, "sq_base_fallen_1", false, "")
    if sq == sq_base_fallen_2:
        return cw_85.gone(sq_base_fallen_2, "sq_base_fallen_2", false, "")
    if sq == sq_base_anchor:
        return cw_86.gone(sq_base_anchor, "sq_base_anchor", false, "")
    if sq == sq_base_anchor_1:
        return cw_87.gone(sq_base_anchor_1, "sq_base_anchor_1", false, "")
    if sq == sq_base_hive:
        return cw_88.gone(sq_base_hive, "sq_base_hive", false, "")
    if sq == sq_base_hive_1:
        return cw_89.gone(sq_base_hive_1, "sq_base_hive_1", false, "")
    if sq == sq_base_final_hive:
        return cw_90.gone(sq_base_final_hive, "sq_base_final_hive", false, "")
    if sq == sq_base_final_hive_1:
        return cw_91.gone(sq_base_final_hive_1, "sq_base_final_hive_1", false, "")
    if sq == sq_base_final_hive_2:
        return cw_92.gone(sq_base_final_hive_2, "sq_base_final_hive_2", false, "")
    if sq == sq_base_final_hive_3:
        return cw_93.gone(sq_base_final_hive_3, "sq_base_final_hive_3", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_fallen_initial01, "sq_fallen_initial01", false, "") or held
        held = cw_1.observe(sq_fallen_captain01, "sq_fallen_captain01", false, "") or held
        held = cw_2.observe(sq_fallen_sniper01, "sq_fallen_sniper01", false, "") or held
        held = cw_3.observe(sq_fallen_sniper02, "sq_fallen_sniper02", false, "") or held
        held = cw_4.observe(sq_fallen_initial02, "sq_fallen_initial02", false, "") or held
        held = cw_5.observe(sq_fallen_initial02_major, "sq_fallen_initial02_major", false, "") or held
        held = cw_6.observe(sq_fallen_captain02, "sq_fallen_captain02", false, "") or held
        held = cw_7.observe(sq_fallen_sniper03, "sq_fallen_sniper03", false, "") or held
        held = cw_8.observe(sq_fallen_sniper04, "sq_fallen_sniper04", false, "") or held
        held = cw_9.observe(sq_fallen_initial03, "sq_fallen_initial03", false, "") or held
        held = cw_10.observe(sq_fallen_initial03_major, "sq_fallen_initial03_major", false, "") or held
        held = cw_11.observe(sq_fallen_captain03, "sq_fallen_captain03", false, "") or held
        held = cw_12.observe(sq_fallen_captain03_major, "sq_fallen_captain03_major", false, "") or held
        held = cw_13.observe(sq_fallen_sniper05, "sq_fallen_sniper05", false, "") or held
        held = cw_14.observe(sq_fallen_sniper06, "sq_fallen_sniper06", false, "") or held
        held = cw_15.observe(sq_fallen_captain05, "sq_fallen_captain05", false, "") or held
        held = cw_16.observe(sq_fallen_shanks, "sq_fallen_shanks", false, "") or held
        held = cw_17.observe(sq_fallen_shanks_1, "sq_fallen_shanks_1", false, "") or held
        held = cw_18.observe(sq_fallen_stealth, "sq_fallen_stealth", false, "") or held
        held = cw_19.observe(sq_fallen_stealth_1, "sq_fallen_stealth_1", false, "") or held
        held = cw_20.observe(sq_phase02_initial01, "sq_phase02_initial01", false, "") or held
        held = cw_21.observe(sq_phase02_initial02, "sq_phase02_initial02", false, "") or held
        held = cw_22.observe(sq_phase02_initial03, "sq_phase02_initial03", false, "") or held
        held = cw_23.observe(sq_phase02_initial04, "sq_phase02_initial04", false, "") or held
        held = cw_24.observe(sq_objective_major00, "sq_objective_major00", false, "") or held
        held = cw_25.observe(sq_objective_major00_adds, "sq_objective_major00_adds", false, "") or held
        held = cw_26.observe(sq_phase02_reinforce01, "sq_phase02_reinforce01", false, "") or held
        held = cw_27.observe(sq_phase02_reinforce01_1, "sq_phase02_reinforce01_1", false, "") or held
        held = cw_28.observe(sq_objective_major01, "sq_objective_major01", false, "") or held
        held = cw_29.observe(sq_objective_major01_adds, "sq_objective_major01_adds", false, "") or held
        held = cw_30.observe(sq_phase02_reinforce02, "sq_phase02_reinforce02", false, "") or held
        held = cw_31.observe(sq_phase02_reinforce02_1, "sq_phase02_reinforce02_1", false, "") or held
        held = cw_33.observe(sq_objective_dropsquad01, "sq_objective_dropsquad01", false, "") or held
        held = cw_34.observe(sq_objective_dropsquad02, "sq_objective_dropsquad02", false, "") or held
        held = cw_36.observe(sq_objective_dropsquad03, "sq_objective_dropsquad03", false, "") or held
        held = cw_37.observe(sq_objective_dropsquad04, "sq_objective_dropsquad04", false, "") or held
        held = cw_39.observe(sq_objective_dropsquad05, "sq_objective_dropsquad05", false, "") or held
        held = cw_40.observe(sq_objective_dropsquad06, "sq_objective_dropsquad06", false, "") or held
        held = cw_41.observe(sq_array_hive_initial, "sq_array_hive_initial", false, "") or held
        held = cw_42.observe(sq_array_hive_initial_1, "sq_array_hive_initial_1", false, "") or held
        held = cw_43.observe(sq_array_hive_initial_2, "sq_array_hive_initial_2", false, "") or held
        held = cw_44.observe(sq_array_fallen_initial, "sq_array_fallen_initial", false, "") or held
        held = cw_45.observe(sq_array_fallen_initial_1, "sq_array_fallen_initial_1", false, "") or held
        held = cw_46.observe(sq_array_hive_trickle, "sq_array_hive_trickle", false, "") or held
        held = cw_47.observe(sq_array_hive_trickle_1, "sq_array_hive_trickle_1", false, "") or held
        held = cw_48.observe(sq_array_hive_boomer, "sq_array_hive_boomer", false, "") or held
        held = cw_49.observe(sq_array_hive_boomer_1, "sq_array_hive_boomer_1", false, "") or held
        held = cw_50.observe(sq_array_hive_dropsquad, "sq_array_hive_dropsquad", false, "") or held
        held = cw_51.observe(sq_array_hive_dropsquad_1, "sq_array_hive_dropsquad_1", false, "") or held
        held = cw_52.observe(sq_array_hive_dropsquad_melee, "sq_array_hive_dropsquad_melee", false, "") or held
        held = cw_53.observe(sq_array_hive_dropsquad_melee_1, "sq_array_hive_dropsquad_melee_1", false, "") or held
        held = cw_54.observe(sq_array_hive_shrieker, "sq_array_hive_shrieker", false, "") or held
        held = cw_55.observe(sq_array_hive_shrieker_1, "sq_array_hive_shrieker_1", false, "") or held
        held = cw_56.observe(sq_array_hive_dropsquad_final, "sq_array_hive_dropsquad_final", false, "") or held
        held = cw_57.observe(sq_array_hive_dropsquad_final_1, "sq_array_hive_dropsquad_final_1", false, "") or held
        held = cw_58.observe(sq_array_hive_dropsquad_final_2, "sq_array_hive_dropsquad_final_2", false, "") or held
        held = cw_59.observe(sq_array_hive_dropsquad_final_fodder, "sq_array_hive_dropsquad_final_fodder", false, "") or held
        held = cw_60.observe(sq_array_hive_dropsquad_final_fodder_1, "sq_array_hive_dropsquad_final_fodder_1", false, "") or held
        held = cw_61.observe(sq_array_hive_ship, "sq_array_hive_ship", false, "") or held
        held = cw_62.observe(sq_objective_endsquad, "sq_objective_endsquad", false, "") or held
        held = cw_63.observe(sq_hive_trash00, "sq_hive_trash00", false, "") or held
        held = cw_64.observe(sq_hive_trash01, "sq_hive_trash01", false, "") or held
        held = cw_65.observe(sq_hive_trash02, "sq_hive_trash02", false, "") or held
        held = cw_66.observe(sq_hive_trash03, "sq_hive_trash03", false, "") or held
        held = cw_67.observe(sq_hive_trash04, "sq_hive_trash04", false, "") or held
        held = cw_68.observe(sq_hive_trash05, "sq_hive_trash05", false, "") or held
        held = cw_69.observe(sq_hive_trash06, "sq_hive_trash06", false, "") or held
        held = cw_70.observe(sq_fallen_trash05, "sq_fallen_trash05", false, "") or held
        held = cw_71.observe(sq_fallen_trash06, "sq_fallen_trash06", false, "") or held
        held = cw_72.observe(sq_fallen_trash_boss01, "sq_fallen_trash_boss01", false, "") or held
        held = cw_73.observe(sq_fallen_trash_boss02, "sq_fallen_trash_boss02", false, "") or held
        held = cw_74.observe(sq_fallen_trash_door, "sq_fallen_trash_door", false, "") or held
        held = cw_75.observe(sq_hive_initial, "sq_hive_initial", false, "") or held
        held = cw_76.observe(sq_hive_initial_1, "sq_hive_initial_1", false, "") or held
        held = cw_77.observe(sq_hive_initial_2, "sq_hive_initial_2", false, "") or held
        held = cw_78.observe(sq_hive_initial_ogre, "sq_hive_initial_ogre", false, "") or held
        held = cw_79.observe(sq_hive_initial_ogre_1, "sq_hive_initial_ogre_1", false, "") or held
        held = cw_80.observe(sq_hive_initial_ogre_2, "sq_hive_initial_ogre_2", false, "") or held
        held = cw_81.observe(sq_hive_initial_reinforce, "sq_hive_initial_reinforce", false, "") or held
        held = cw_82.observe(sq_hive_initial_reinforce_1, "sq_hive_initial_reinforce_1", false, "") or held
        held = cw_83.observe(sq_base_fallen, "sq_base_fallen", false, "") or held
        held = cw_84.observe(sq_base_fallen_1, "sq_base_fallen_1", false, "") or held
        held = cw_85.observe(sq_base_fallen_2, "sq_base_fallen_2", false, "") or held
        held = cw_86.observe(sq_base_anchor, "sq_base_anchor", false, "") or held
        held = cw_87.observe(sq_base_anchor_1, "sq_base_anchor_1", false, "") or held
        held = cw_88.observe(sq_base_hive, "sq_base_hive", false, "") or held
        held = cw_89.observe(sq_base_hive_1, "sq_base_hive_1", false, "") or held
        held = cw_90.observe(sq_base_final_hive, "sq_base_final_hive", false, "") or held
        held = cw_91.observe(sq_base_final_hive_1, "sq_base_final_hive_1", false, "") or held
        held = cw_92.observe(sq_base_final_hive_2, "sq_base_final_hive_2", false, "") or held
        held = cw_93.observe(sq_base_final_hive_3, "sq_base_final_hive_3", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_dolphin_dlc03: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_33.pending() or cw_34.pending() or cw_36.pending() or cw_37.pending() or cw_39.pending() or cw_40.pending() or cw_41.pending() or cw_42.pending() or cw_43.pending() or cw_44.pending() or cw_45.pending() or cw_46.pending() or cw_47.pending() or cw_48.pending() or cw_49.pending() or cw_50.pending() or cw_51.pending() or cw_52.pending() or cw_53.pending() or cw_54.pending() or cw_55.pending() or cw_56.pending() or cw_57.pending() or cw_58.pending() or cw_59.pending() or cw_60.pending() or cw_61.pending() or cw_62.pending() or cw_63.pending() or cw_64.pending() or cw_65.pending() or cw_66.pending() or cw_67.pending() or cw_68.pending() or cw_69.pending() or cw_70.pending() or cw_71.pending() or cw_72.pending() or cw_73.pending() or cw_74.pending() or cw_75.pending() or cw_76.pending() or cw_77.pending() or cw_78.pending() or cw_79.pending() or cw_80.pending() or cw_81.pending() or cw_82.pending() or cw_83.pending() or cw_84.pending() or cw_85.pending() or cw_86.pending() or cw_87.pending() or cw_88.pending() or cw_89.pending() or cw_90.pending() or cw_91.pending() or cw_92.pending() or cw_93.pending():
            if idle_after([sq_fallen_initial01, sq_fallen_captain01, sq_fallen_sniper01, sq_fallen_sniper02, sq_fallen_initial02, sq_fallen_initial02_major, sq_fallen_captain02, sq_fallen_sniper03, sq_fallen_sniper04, sq_fallen_initial03, sq_fallen_initial03_major, sq_fallen_captain03, sq_fallen_captain03_major, sq_fallen_sniper05, sq_fallen_sniper06, sq_fallen_captain05, sq_fallen_shanks, sq_fallen_shanks_1, sq_fallen_stealth, sq_fallen_stealth_1, sq_phase02_initial01, sq_phase02_initial02, sq_phase02_initial03, sq_phase02_initial04, sq_objective_major00, sq_objective_major00_adds, sq_phase02_reinforce01, sq_phase02_reinforce01_1, sq_objective_major01, sq_objective_major01_adds, sq_phase02_reinforce02, sq_phase02_reinforce02_1, sq_objective_dropsquad01, sq_objective_dropsquad02, sq_objective_dropsquad03, sq_objective_dropsquad04, sq_objective_dropsquad05, sq_objective_dropsquad06, sq_array_hive_initial, sq_array_hive_initial_1, sq_array_hive_initial_2, sq_array_fallen_initial, sq_array_fallen_initial_1, sq_array_hive_trickle, sq_array_hive_trickle_1, sq_array_hive_boomer, sq_array_hive_boomer_1, sq_array_hive_dropsquad, sq_array_hive_dropsquad_1, sq_array_hive_dropsquad_melee, sq_array_hive_dropsquad_melee_1, sq_array_hive_shrieker, sq_array_hive_shrieker_1, sq_array_hive_dropsquad_final, sq_array_hive_dropsquad_final_1, sq_array_hive_dropsquad_final_2, sq_array_hive_dropsquad_final_fodder, sq_array_hive_dropsquad_final_fodder_1, sq_array_hive_ship, sq_objective_endsquad, sq_hive_trash00, sq_hive_trash01, sq_hive_trash02, sq_hive_trash03, sq_hive_trash04, sq_hive_trash05, sq_hive_trash06, sq_fallen_trash05, sq_fallen_trash06, sq_fallen_trash_boss01, sq_fallen_trash_boss02, sq_fallen_trash_door, sq_hive_initial, sq_hive_initial_1, sq_hive_initial_2, sq_hive_initial_ogre, sq_hive_initial_ogre_1, sq_hive_initial_ogre_2, sq_hive_initial_reinforce, sq_hive_initial_reinforce_1, sq_base_fallen, sq_base_fallen_1, sq_base_fallen_2, sq_base_anchor, sq_base_anchor_1, sq_base_hive, sq_base_hive_1, sq_base_final_hive, sq_base_final_hive_1, sq_base_final_hive_2, sq_base_final_hive_3], []) > 0:
                cw_0.give_up("sq_fallen_initial01", sq_fallen_initial01, false)
                cw_1.give_up("sq_fallen_captain01", sq_fallen_captain01, true)
                cw_2.give_up("sq_fallen_sniper01", sq_fallen_sniper01, false)
                cw_3.give_up("sq_fallen_sniper02", sq_fallen_sniper02, false)
                cw_4.give_up("sq_fallen_initial02", sq_fallen_initial02, false)
                cw_5.give_up("sq_fallen_initial02_major", sq_fallen_initial02_major, false)
                cw_6.give_up("sq_fallen_captain02", sq_fallen_captain02, true)
                cw_7.give_up("sq_fallen_sniper03", sq_fallen_sniper03, false)
                cw_8.give_up("sq_fallen_sniper04", sq_fallen_sniper04, false)
                cw_9.give_up("sq_fallen_initial03", sq_fallen_initial03, false)
                cw_10.give_up("sq_fallen_initial03_major", sq_fallen_initial03_major, false)
                cw_11.give_up("sq_fallen_captain03", sq_fallen_captain03, true)
                cw_12.give_up("sq_fallen_captain03_major", sq_fallen_captain03_major, true)
                cw_13.give_up("sq_fallen_sniper05", sq_fallen_sniper05, false)
                cw_14.give_up("sq_fallen_sniper06", sq_fallen_sniper06, false)
                cw_15.give_up("sq_fallen_captain05", sq_fallen_captain05, true)
                cw_16.give_up("sq_fallen_shanks", sq_fallen_shanks, true)
                cw_17.give_up("sq_fallen_shanks_1", sq_fallen_shanks_1, true)
                cw_18.give_up("sq_fallen_stealth", sq_fallen_stealth, true)
                cw_19.give_up("sq_fallen_stealth_1", sq_fallen_stealth_1, true)
                cw_20.give_up("sq_phase02_initial01", sq_phase02_initial01, false)
                cw_21.give_up("sq_phase02_initial02", sq_phase02_initial02, false)
                cw_22.give_up("sq_phase02_initial03", sq_phase02_initial03, false)
                cw_23.give_up("sq_phase02_initial04", sq_phase02_initial04, false)
                cw_24.give_up("sq_objective_major00", sq_objective_major00, false)
                cw_25.give_up("sq_objective_major00_adds", sq_objective_major00_adds, true)
                cw_26.give_up("sq_phase02_reinforce01", sq_phase02_reinforce01, true)
                cw_27.give_up("sq_phase02_reinforce01_1", sq_phase02_reinforce01_1, true)
                cw_28.give_up("sq_objective_major01", sq_objective_major01, true)
                cw_29.give_up("sq_objective_major01_adds", sq_objective_major01_adds, true)
                cw_30.give_up("sq_phase02_reinforce02", sq_phase02_reinforce02, true)
                cw_31.give_up("sq_phase02_reinforce02_1", sq_phase02_reinforce02_1, true)
                cw_33.give_up("sq_objective_dropsquad01", sq_objective_dropsquad01, true)
                cw_34.give_up("sq_objective_dropsquad02", sq_objective_dropsquad02, true)
                cw_36.give_up("sq_objective_dropsquad03", sq_objective_dropsquad03, true)
                cw_37.give_up("sq_objective_dropsquad04", sq_objective_dropsquad04, true)
                cw_39.give_up("sq_objective_dropsquad05", sq_objective_dropsquad05, true)
                cw_40.give_up("sq_objective_dropsquad06", sq_objective_dropsquad06, true)
                cw_41.give_up("sq_array_hive_initial", sq_array_hive_initial, false)
                cw_42.give_up("sq_array_hive_initial_1", sq_array_hive_initial_1, false)
                cw_43.give_up("sq_array_hive_initial_2", sq_array_hive_initial_2, false)
                cw_44.give_up("sq_array_fallen_initial", sq_array_fallen_initial, false)
                cw_45.give_up("sq_array_fallen_initial_1", sq_array_fallen_initial_1, false)
                cw_46.give_up("sq_array_hive_trickle", sq_array_hive_trickle, true)
                cw_47.give_up("sq_array_hive_trickle_1", sq_array_hive_trickle_1, true)
                cw_48.give_up("sq_array_hive_boomer", sq_array_hive_boomer, true)
                cw_49.give_up("sq_array_hive_boomer_1", sq_array_hive_boomer_1, true)
                cw_50.give_up("sq_array_hive_dropsquad", sq_array_hive_dropsquad, false)
                cw_51.give_up("sq_array_hive_dropsquad_1", sq_array_hive_dropsquad_1, false)
                cw_52.give_up("sq_array_hive_dropsquad_melee", sq_array_hive_dropsquad_melee, false)
                cw_53.give_up("sq_array_hive_dropsquad_melee_1", sq_array_hive_dropsquad_melee_1, false)
                cw_54.give_up("sq_array_hive_shrieker", sq_array_hive_shrieker, true)
                cw_55.give_up("sq_array_hive_shrieker_1", sq_array_hive_shrieker_1, true)
                cw_56.give_up("sq_array_hive_dropsquad_final", sq_array_hive_dropsquad_final, true)
                cw_57.give_up("sq_array_hive_dropsquad_final_1", sq_array_hive_dropsquad_final_1, true)
                cw_58.give_up("sq_array_hive_dropsquad_final_2", sq_array_hive_dropsquad_final_2, true)
                cw_59.give_up("sq_array_hive_dropsquad_final_fodder", sq_array_hive_dropsquad_final_fodder, true)
                cw_60.give_up("sq_array_hive_dropsquad_final_fodder_1", sq_array_hive_dropsquad_final_fodder_1, true)
                cw_61.give_up("sq_array_hive_ship", sq_array_hive_ship, true)
                cw_62.give_up("sq_objective_endsquad", sq_objective_endsquad, true)
                cw_63.give_up("sq_hive_trash00", sq_hive_trash00, true)
                cw_64.give_up("sq_hive_trash01", sq_hive_trash01, true)
                cw_65.give_up("sq_hive_trash02", sq_hive_trash02, true)
                cw_66.give_up("sq_hive_trash03", sq_hive_trash03, true)
                cw_67.give_up("sq_hive_trash04", sq_hive_trash04, true)
                cw_68.give_up("sq_hive_trash05", sq_hive_trash05, true)
                cw_69.give_up("sq_hive_trash06", sq_hive_trash06, true)
                cw_70.give_up("sq_fallen_trash05", sq_fallen_trash05, false)
                cw_71.give_up("sq_fallen_trash06", sq_fallen_trash06, false)
                cw_72.give_up("sq_fallen_trash_boss01", sq_fallen_trash_boss01, false)
                cw_73.give_up("sq_fallen_trash_boss02", sq_fallen_trash_boss02, true)
                cw_74.give_up("sq_fallen_trash_door", sq_fallen_trash_door, false)
                cw_75.give_up("sq_hive_initial", sq_hive_initial, true)
                cw_76.give_up("sq_hive_initial_1", sq_hive_initial_1, true)
                cw_77.give_up("sq_hive_initial_2", sq_hive_initial_2, true)
                cw_78.give_up("sq_hive_initial_ogre", sq_hive_initial_ogre, true)
                cw_79.give_up("sq_hive_initial_ogre_1", sq_hive_initial_ogre_1, true)
                cw_80.give_up("sq_hive_initial_ogre_2", sq_hive_initial_ogre_2, true)
                cw_81.give_up("sq_hive_initial_reinforce", sq_hive_initial_reinforce, false)
                cw_82.give_up("sq_hive_initial_reinforce_1", sq_hive_initial_reinforce_1, false)
                cw_83.give_up("sq_base_fallen", sq_base_fallen, false)
                cw_84.give_up("sq_base_fallen_1", sq_base_fallen_1, false)
                cw_85.give_up("sq_base_fallen_2", sq_base_fallen_2, false)
                cw_86.give_up("sq_base_anchor", sq_base_anchor, false)
                cw_87.give_up("sq_base_anchor_1", sq_base_anchor_1, false)
                cw_88.give_up("sq_base_hive", sq_base_hive, false)
                cw_89.give_up("sq_base_hive_1", sq_base_hive_1, false)
                cw_90.give_up("sq_base_final_hive", sq_base_final_hive, true)
                cw_91.give_up("sq_base_final_hive_1", sq_base_final_hive_1, true)
                cw_92.give_up("sq_base_final_hive_2", sq_base_final_hive_2, true)
                cw_93.give_up("sq_base_final_hive_3", sq_base_final_hive_3, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_fallen_captain01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_captain02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_captain03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_captain03_major:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_captain05:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_shanks:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_shanks_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_stealth:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_stealth_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_major00_adds:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_phase02_reinforce01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_phase02_reinforce01_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_major01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_major01_adds:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_phase02_reinforce02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_phase02_reinforce02_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_dropsquad01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_dropsquad02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_dropsquad03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_dropsquad04:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_dropsquad05:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_dropsquad06:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_array_hive_trickle:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_array_hive_trickle_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_array_hive_boomer:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_array_hive_boomer_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_array_hive_shrieker:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_array_hive_shrieker_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_array_hive_dropsquad_final:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_array_hive_dropsquad_final_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_array_hive_dropsquad_final_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_array_hive_dropsquad_final_fodder:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_array_hive_dropsquad_final_fodder_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_array_hive_ship:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_objective_endsquad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hive_trash00:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hive_trash01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hive_trash02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hive_trash03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hive_trash04:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hive_trash05:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hive_trash06:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_trash_boss02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hive_initial:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hive_initial_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hive_initial_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hive_initial_ogre:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hive_initial_ogre_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hive_initial_ogre_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_base_final_hive:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_base_final_hive_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_base_final_hive_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_base_final_hive_3:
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
    if sq == sq_fallen_initial01:
        return cw_0.still_for()
    if sq == sq_fallen_captain01:
        return cw_1.still_for()
    if sq == sq_fallen_sniper01:
        return cw_2.still_for()
    if sq == sq_fallen_sniper02:
        return cw_3.still_for()
    if sq == sq_fallen_initial02:
        return cw_4.still_for()
    if sq == sq_fallen_initial02_major:
        return cw_5.still_for()
    if sq == sq_fallen_captain02:
        return cw_6.still_for()
    if sq == sq_fallen_sniper03:
        return cw_7.still_for()
    if sq == sq_fallen_sniper04:
        return cw_8.still_for()
    if sq == sq_fallen_initial03:
        return cw_9.still_for()
    if sq == sq_fallen_initial03_major:
        return cw_10.still_for()
    if sq == sq_fallen_captain03:
        return cw_11.still_for()
    if sq == sq_fallen_captain03_major:
        return cw_12.still_for()
    if sq == sq_fallen_sniper05:
        return cw_13.still_for()
    if sq == sq_fallen_sniper06:
        return cw_14.still_for()
    if sq == sq_fallen_captain05:
        return cw_15.still_for()
    if sq == sq_fallen_shanks:
        return cw_16.still_for()
    if sq == sq_fallen_shanks_1:
        return cw_17.still_for()
    if sq == sq_fallen_stealth:
        return cw_18.still_for()
    if sq == sq_fallen_stealth_1:
        return cw_19.still_for()
    if sq == sq_phase02_initial01:
        return cw_20.still_for()
    if sq == sq_phase02_initial02:
        return cw_21.still_for()
    if sq == sq_phase02_initial03:
        return cw_22.still_for()
    if sq == sq_phase02_initial04:
        return cw_23.still_for()
    if sq == sq_objective_major00:
        return cw_24.still_for()
    if sq == sq_objective_major00_adds:
        return cw_25.still_for()
    if sq == sq_phase02_reinforce01:
        return cw_26.still_for()
    if sq == sq_phase02_reinforce01_1:
        return cw_27.still_for()
    if sq == sq_objective_major01:
        return cw_28.still_for()
    if sq == sq_objective_major01_adds:
        return cw_29.still_for()
    if sq == sq_phase02_reinforce02:
        return cw_30.still_for()
    if sq == sq_phase02_reinforce02_1:
        return cw_31.still_for()
    if sq == sq_objective_dropsquad01:
        return cw_33.still_for()
    if sq == sq_objective_dropsquad02:
        return cw_34.still_for()
    if sq == sq_objective_dropsquad03:
        return cw_36.still_for()
    if sq == sq_objective_dropsquad04:
        return cw_37.still_for()
    if sq == sq_objective_dropsquad05:
        return cw_39.still_for()
    if sq == sq_objective_dropsquad06:
        return cw_40.still_for()
    if sq == sq_array_hive_initial:
        return cw_41.still_for()
    if sq == sq_array_hive_initial_1:
        return cw_42.still_for()
    if sq == sq_array_hive_initial_2:
        return cw_43.still_for()
    if sq == sq_array_fallen_initial:
        return cw_44.still_for()
    if sq == sq_array_fallen_initial_1:
        return cw_45.still_for()
    if sq == sq_array_hive_trickle:
        return cw_46.still_for()
    if sq == sq_array_hive_trickle_1:
        return cw_47.still_for()
    if sq == sq_array_hive_boomer:
        return cw_48.still_for()
    if sq == sq_array_hive_boomer_1:
        return cw_49.still_for()
    if sq == sq_array_hive_dropsquad:
        return cw_50.still_for()
    if sq == sq_array_hive_dropsquad_1:
        return cw_51.still_for()
    if sq == sq_array_hive_dropsquad_melee:
        return cw_52.still_for()
    if sq == sq_array_hive_dropsquad_melee_1:
        return cw_53.still_for()
    if sq == sq_array_hive_shrieker:
        return cw_54.still_for()
    if sq == sq_array_hive_shrieker_1:
        return cw_55.still_for()
    if sq == sq_array_hive_dropsquad_final:
        return cw_56.still_for()
    if sq == sq_array_hive_dropsquad_final_1:
        return cw_57.still_for()
    if sq == sq_array_hive_dropsquad_final_2:
        return cw_58.still_for()
    if sq == sq_array_hive_dropsquad_final_fodder:
        return cw_59.still_for()
    if sq == sq_array_hive_dropsquad_final_fodder_1:
        return cw_60.still_for()
    if sq == sq_array_hive_ship:
        return cw_61.still_for()
    if sq == sq_objective_endsquad:
        return cw_62.still_for()
    if sq == sq_hive_trash00:
        return cw_63.still_for()
    if sq == sq_hive_trash01:
        return cw_64.still_for()
    if sq == sq_hive_trash02:
        return cw_65.still_for()
    if sq == sq_hive_trash03:
        return cw_66.still_for()
    if sq == sq_hive_trash04:
        return cw_67.still_for()
    if sq == sq_hive_trash05:
        return cw_68.still_for()
    if sq == sq_hive_trash06:
        return cw_69.still_for()
    if sq == sq_fallen_trash05:
        return cw_70.still_for()
    if sq == sq_fallen_trash06:
        return cw_71.still_for()
    if sq == sq_fallen_trash_boss01:
        return cw_72.still_for()
    if sq == sq_fallen_trash_boss02:
        return cw_73.still_for()
    if sq == sq_fallen_trash_door:
        return cw_74.still_for()
    if sq == sq_hive_initial:
        return cw_75.still_for()
    if sq == sq_hive_initial_1:
        return cw_76.still_for()
    if sq == sq_hive_initial_2:
        return cw_77.still_for()
    if sq == sq_hive_initial_ogre:
        return cw_78.still_for()
    if sq == sq_hive_initial_ogre_1:
        return cw_79.still_for()
    if sq == sq_hive_initial_ogre_2:
        return cw_80.still_for()
    if sq == sq_hive_initial_reinforce:
        return cw_81.still_for()
    if sq == sq_hive_initial_reinforce_1:
        return cw_82.still_for()
    if sq == sq_base_fallen:
        return cw_83.still_for()
    if sq == sq_base_fallen_1:
        return cw_84.still_for()
    if sq == sq_base_fallen_2:
        return cw_85.still_for()
    if sq == sq_base_anchor:
        return cw_86.still_for()
    if sq == sq_base_anchor_1:
        return cw_87.still_for()
    if sq == sq_base_hive:
        return cw_88.still_for()
    if sq == sq_base_hive_1:
        return cw_89.still_for()
    if sq == sq_base_final_hive:
        return cw_90.still_for()
    if sq == sq_base_final_hive_1:
        return cw_91.still_for()
    if sq == sq_base_final_hive_2:
        return cw_92.still_for()
    if sq == sq_base_final_hive_3:
        return cw_93.still_for()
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

def arm_console():
    pf_strike_ghost01.arm()

def console_used():
    return pf_strike_ghost01.used()

def disarm_console():
    pf_strike_ghost01.disarm()

def begin_ground():
    sc_ground.wake()

# Four rounds: the initial squads, then the captains, then the stealth squads and
# shanks; the snipers come two at a time with the first three rounds.
script sc_ground():
    fight([sq_fallen_initial01, sq_fallen_captain01, sq_fallen_sniper01, sq_fallen_sniper02], [])
    fight([sq_fallen_initial02, sq_fallen_initial02_major, sq_fallen_captain02, sq_fallen_sniper03, sq_fallen_sniper04], [])
    fight([sq_fallen_initial03, sq_fallen_initial03_major, sq_fallen_captain03, sq_fallen_captain03_major, sq_fallen_sniper05, sq_fallen_sniper06], [])
    fight([sq_fallen_captain05, sq_fallen_shanks, sq_fallen_shanks_1, sq_fallen_stealth, sq_fallen_stealth_1], [])
    ground_done = true

def ground_cleared():
    return ground_done

def begin_majors():
    sc_majors.wake()

script sc_majors():
    fight([sq_phase02_initial01, sq_phase02_initial02, sq_phase02_initial03, sq_phase02_initial04], [])
    fight([sq_objective_major00, sq_objective_major00_adds, sq_phase02_reinforce01, sq_phase02_reinforce01_1], [])
    fight([sq_objective_major01, sq_objective_major01_adds, sq_phase02_reinforce02, sq_phase02_reinforce02_1], [])
    majors_done = true

def majors_cleared():
    return majors_done

def begin_array():
    sc_array.wake()

# The six drop squads in pairs behind their dropships; then the Hive of the array at its volume.
script sc_array():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from tester runs
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_hive_array.reset()
    fight([sq_dropship_fallen01, sq_objective_dropsquad01, sq_objective_dropsquad02], [])
    fight([sq_dropship_fallen02, sq_objective_dropsquad03, sq_objective_dropsquad04], [])
    fight([sq_dropship_fallen03, sq_objective_dropsquad05, sq_objective_dropsquad06], [])
    sleep_until(pt_hive_array.is_triggered())
    fight([sq_array_hive_initial, sq_array_hive_initial_1, sq_array_hive_initial_2, sq_array_fallen_initial, sq_array_fallen_initial_1, sq_array_hive_trickle, sq_array_hive_trickle_1], [])
    fight([sq_array_hive_boomer, sq_array_hive_boomer_1, sq_array_hive_dropsquad, sq_array_hive_dropsquad_1, sq_array_hive_dropsquad_melee, sq_array_hive_dropsquad_melee_1, sq_array_hive_shrieker, sq_array_hive_shrieker_1], [])
    fight([sq_array_hive_dropsquad_final, sq_array_hive_dropsquad_final_1, sq_array_hive_dropsquad_final_2, sq_array_hive_dropsquad_final_fodder, sq_array_hive_dropsquad_final_fodder_1, sq_array_hive_ship], [])
    array_done = true

def array_cleared():
    return array_done

def begin_end():
    o_basement_door01.create()  # stands shut until the last squad is down
    sc_end.wake()

# The last Fallen squad, then the Hive trash at the first trash volume and the rest,
# with the Fallen trash and its two bosses, at the second; then the basement's Hive.
script sc_end():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. reset() forgets an earlier fire and
    # the party that has passed is not reported again: arm only what has not fired.
    if not pt_hivetrash01.is_triggered():
        pt_hivetrash01.reset()
    if not pt_hivetrash02.is_triggered():
        pt_hivetrash02.reset()
    place_squads([sq_objective_endsquad], [])
    # the way on opens before the fights that wait on a volume (stand-in: the moment and the 180 s are ours)
    sleep_until_timeout(squads_dead([sq_objective_endsquad], []), 180)
    o_basement_door01.set_device_position(1)
    sleep_until(squads_dead([sq_objective_endsquad], []))
    sleep_until(pt_hivetrash01.is_triggered())
    fight([sq_hive_trash00, sq_hive_trash01, sq_hive_trash02], [])
    sleep_until(pt_hivetrash02.is_triggered())
    fight([sq_hive_trash03, sq_hive_trash04, sq_hive_trash05, sq_hive_trash06, sq_fallen_trash05, sq_fallen_trash06, sq_fallen_trash_boss01, sq_fallen_trash_boss02, sq_fallen_trash_door], [])
    fight([sq_hive_initial, sq_hive_initial_1, sq_hive_initial_2, sq_hive_initial_ogre, sq_hive_initial_ogre_1, sq_hive_initial_ogre_2, sq_hive_initial_reinforce, sq_hive_initial_reinforce_1], [])
    fight([sq_base_fallen, sq_base_fallen_1, sq_base_fallen_2, sq_base_anchor, sq_base_anchor_1, sq_base_hive, sq_base_hive_1, sq_base_final_hive, sq_base_final_hive_1, sq_base_final_hive_2, sq_base_final_hive_3], [])
    end_done = true

def end_cleared():
    return end_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_fallen_initial01.area_entered()

# objects of the area: the rows are the content's, the step they are placed in is ours
def place_area_2():
    pf_base_siva_tendril_cloud[0].o_siva_tendril_cloud.create()
    pf_base_siva_tendril_cloud[1].o_siva_tendril_cloud.create()
    pf_base_siva_tendril_cloud[2].o_siva_tendril_cloud.create()
    pf_base_siva_tendril_cloud[3].o_siva_tendril_cloud.create()
    pf_base_siva_tendril_cloud[4].o_siva_tendril_cloud.create()
    pf_base_siva_tendril_cloud[5].o_siva_tendril_cloud.create()
    pf_base_siva_tendril_cloud[6].o_siva_tendril_cloud.create()
    pf_base_siva_tendril_cloud[7].o_siva_tendril_cloud.create()
    pf_base_siva_tendril_cloud[8].o_siva_tendril_cloud.create()
    pf_base_siva_tendril_cloud[9].o_siva_tendril_cloud.create()

# objects of the area: the rows are the content's, the step they are placed in is ours
def place_area_4():
    pf_array_siva_tendril_cloud[0].o_siva_tendril_cloud.create()
    pf_array_siva_tendril_cloud[1].o_siva_tendril_cloud.create()
    pf_array_siva_tendril_cloud[2].o_siva_tendril_cloud.create()
    pf_array_siva_tendril_cloud[3].o_siva_tendril_cloud.create()
    pf_array_siva_tendril_cloud[4].o_siva_tendril_cloud.create()
    pf_array_siva_tendril_cloud[5].o_siva_tendril_cloud.create()
    pf_array_siva_tendril_cloud[6].o_siva_tendril_cloud.create()
    pf_array_siva_tendril_cloud[7].o_siva_tendril_cloud.create()
    pf_array_siva_tendril_cloud[8].o_siva_tendril_cloud.create()
