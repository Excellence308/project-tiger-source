# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_dolphin_dlc03\strike_dolphin_dlc03\enc_dolphin_dome_hive_dlc03.es
#
# The Hive dome: the encounter of phase05 and phase06, in the bundle enc_dolphin_dome_hive_dlc03
# (slice set 80). Ground Hive (three squads and their reinforcements), the hillside (Hive,
# wizards, six exploder thralls, a boomer, cleavers), the Fallen of the hill (four initial squads,
# four hall ambushes, the ledge, four skirmish squads, two ogres, two Hive squads and a skiff with
# its pilot), the witch (sq_bossbattle_boss01, her member wizard01) with five doppelgangers
# (boss02 to boss06) and the squads that come with each round, the three waves of adds (with their
# anchors), the thralls and exploder thralls, and the last boss (sq_finalboss). Authored from the
# row names (a wizard member and members named doppleganger); which squads come with which round,
# and the order, are ours. Not written: the skiff's four commands, the reinforcement timer, the
# pheromone clouds, the Hive lock and arena door controller objects, the boss's heavy and special
# ammo drops, the invincibility and debuff-removal hop-ons, the Ghost prefab, the boss room's
# volume, the teleport, the AI objectives (the witch intro, battle and doppelganger objectives,
# the hill's, the adds' and the boss's), the debuff filter, the squad groups (the rows list no
# children). The tendril clouds are made by objects.mjs.

@activity_bundle("enc_dolphin_dome_hive_dlc03")
bool hillside_done = false
bool boss_done = false
trigger_volume tv_fallen_hill_spawn
player_trigger pt_fallen_hill_spawn bind(tv_fallen_hill_spawn)
trigger_volume tv_fallen_hill_start_skirmish
player_trigger pt_fallen_hill_start_skirmish bind(tv_fallen_hill_start_skirmish)
trigger_volume tv_fallen_hill_skiff_drop
player_trigger pt_fallen_hill_skiff_drop bind(tv_fallen_hill_skiff_drop)
trigger_volume tv_spawn_boss_init
player_trigger pt_spawn_boss_init bind(tv_spawn_boss_init)
trigger_volume tv_spawn_boss_attack01
player_trigger pt_spawn_boss_attack01 bind(tv_spawn_boss_attack01)
trigger_volume tv_hill01
player_trigger pt_hill01 bind(tv_hill01)
trigger_volume tv_final_hillside
player_trigger pt_final_hillside bind(tv_final_hillside)
trigger_volume tv_spawn_boss_attack02
player_trigger pt_spawn_boss_attack02 bind(tv_spawn_boss_attack02)
trigger_volume tv_boss_fight
player_trigger pt_boss_fight bind(tv_boss_fight)
squad_member sq_bossbattle_boss01__wizard01
squad_member sq_bossbattle_boss02__doppleganger
squad_member sq_bossbattle_boss03__doppleganger
squad_member sq_bossbattle_boss04__doppleganger
squad_member sq_bossbattle_boss05__doppleganger
squad_member sq_bossbattle_boss06__doppleganger
squad_member sq_finalboss__boss
squad sq_ground_hive01
squad sq_ground_hive02
squad sq_ground_hive03
squad sq_ground_reinforce
static_array<squad, 4> sq_hill_fallen_initial
static_array<squad, 4> sq_hill_fallen_hall_ambush
squad sq_hill_fallen_ledge
static_array<squad, 4> sq_hill_fallen_skirmish
static_array<squad, 2> sq_hill_fallen_hive
squad sq_hill_fallen_ogre
squad sq_hill_fallen_ogre_1
squad sq_hill_fallen_skiff
squad sq_hillside_hive01
squad sq_hillside_hive02
squad sq_hillside_hive03
squad sq_hillside_hive04
squad sq_hillside_thrall01
squad sq_hillside_thrall02
squad sq_hillside_thrall03
squad sq_hillside_cleavers
squad sq_hillside_wizards
squad sq_hillside_thrall04
squad sq_hillside_thrall05
squad sq_hillside_thrall06
squad sq_hillside_boomer01
squad sq_hillside_reinforce
squad sq_bossbattle_boss01
squad sq_bossbattle_knight01
squad sq_bossbattle_knight01x2
squad sq_bossbattle_hive01
squad sq_bossbattle_exploder1
squad sq_bossbattle_melee1
squad sq_bossbattle_boomer1
squad sq_bossbattle_boomer1_major
squad sq_bossbattle_wizard1
squad sq_boss_add_wave1
squad sq_boss_add_wave1_1
squad sq_boss_add_wave1_2
squad sq_boss_add_wave1_3
squad sq_boss_add_wave1_4
squad sq_boss_add_wave1_5
squad sq_boss_add_wave1_6
squad sq_boss_add_wave1_7
squad sq_boss_add_wave1_8
squad sq_boss_add_wave1_9
squad sq_boss_anchor_wave1
squad sq_boss_anchor_wave1_1
squad sq_boss_anchor_wave1_2
squad sq_boss_anchor_wave1_3
squad sq_boss_anchor_wave1_4
squad sq_bossbattle_boss02
squad sq_bossbattle_knight02
squad sq_bossbattle_knight02x2
squad sq_bossbattle_hive02
squad sq_bossbattle_exploder2
squad sq_bossbattle_melee2
squad sq_bossbattle_boomer2
squad sq_acolytes1
squad sq_bossbattle_boss03
squad sq_bossbattle_knight03
squad sq_bossbattle_knight03x2
squad sq_bossbattle_hive03
squad sq_bossbattle_exploder3
squad sq_bossbattle_melee3
squad sq_bossbattle_boomer3
squad sq_bossbattle_boomer4
squad sq_bossbattle_boomer4_major
squad sq_bossbattle_wizard1_major
squad sq_acolytes2
squad sq_boss_add_wave2
squad sq_boss_add_wave2_1
squad sq_boss_add_wave2_2
squad sq_boss_add_wave2_3
squad sq_boss_add_wave2_4
squad sq_boss_add_wave2_5
squad sq_boss_add_wave2_6
squad sq_boss_add_wave2_7
squad sq_boss_add_wave2_8
squad sq_boss_add_wave2_9
squad sq_boss_add_wave2_10
squad sq_boss_add_wave2_11
squad sq_boss_add_wave2_12
squad sq_boss_add_wave2_13
squad sq_boss_add_wave2_14
squad sq_boss_anchor_wave2
squad sq_boss_anchor_wave2_1
squad sq_boss_anchor_wave2_2
squad sq_bossbattle_boss04
squad sq_bossbattle_knight04
squad sq_bossbattle_knight04x2
squad sq_bossbattle_hive04
squad sq_bossbattle_exploder4
squad sq_bossbattle_boomer5
squad sq_bossbattle_boomer5_major
squad sq_bossbattle_wizard2
squad sq_acolytes3
squad sq_boss_thrall
squad sq_boss_thrall_1
squad sq_boss_thrall_2
squad sq_boss_thrall_3
squad sq_boss_thrall_4
squad sq_boss_thrall_5
squad sq_boss_thrall_6
squad sq_boss_thrall_7
squad sq_boss_thrall_8
squad sq_boss_thrall_9
squad sq_boss_thrall_10
squad sq_boss_expl_thrall
squad sq_boss_expl_thrall_1
squad sq_boss_expl_thrall_2
squad sq_boss_expl_thrall_3
squad sq_boss_expl_thrall_4
squad sq_boss_expl_thrall_5
squad sq_boss_expl_thrall_6
squad sq_boss_expl_thrall_7
squad sq_boss_expl_thrall_8
squad sq_boss_expl_thrall_9
squad sq_boss_expl_thrall_10
squad sq_bossbattle_boss05
squad sq_bossbattle_boomer6
squad sq_bossbattle_boomer7
squad sq_bossbattle_wizard2_major
static_array<squad, 6> sq_boss_add_wave3
static_array<squad, 3> sq_boss_anchor_wave3
squad sq_bossbattle_boss06
squad sq_finalboss
strike_dolphin_dlc03_interact pf_strike_ghost02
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
strike_dolphin_dlc03_squadwait cw_94
strike_dolphin_dlc03_squadwait cw_95
strike_dolphin_dlc03_squadwait cw_96
strike_dolphin_dlc03_squadwait cw_97
strike_dolphin_dlc03_squadwait cw_98
strike_dolphin_dlc03_squadwait cw_99
strike_dolphin_dlc03_squadwait cw_100
strike_dolphin_dlc03_squadwait cw_101
strike_dolphin_dlc03_squadwait cw_102
strike_dolphin_dlc03_squadwait cw_103
strike_dolphin_dlc03_squadwait cw_104
strike_dolphin_dlc03_squadwait cw_105
strike_dolphin_dlc03_squadwait cw_106
strike_dolphin_dlc03_squadwait cw_107
strike_dolphin_dlc03_squadwait cw_108
strike_dolphin_dlc03_squadwait cw_109
strike_dolphin_dlc03_squadwait cw_110
strike_dolphin_dlc03_squadwait cw_111
strike_dolphin_dlc03_squadwait cw_112
strike_dolphin_dlc03_squadwait cw_113
strike_dolphin_dlc03_squadwait cw_114
strike_dolphin_dlc03_squadwait cw_115
strike_dolphin_dlc03_squadwait cw_116
strike_dolphin_dlc03_squadwait cw_117
strike_dolphin_dlc03_squadwait cw_118
strike_dolphin_dlc03_squadwait cw_119
strike_dolphin_dlc03_squadwait cw_120
strike_dolphin_dlc03_squadwait cw_121
strike_dolphin_dlc03_squadwait cw_122
strike_dolphin_dlc03_squadwait cw_123
strike_dolphin_dlc03_squadwait cw_124
strike_dolphin_dlc03_squadwait cw_125
strike_dolphin_dlc03_squadwait cw_126
strike_dolphin_dlc03_squadwait cw_127
strike_dolphin_dlc03_squadwait cw_128
strike_dolphin_dlc03_squadwait cw_129
strike_dolphin_dlc03_squadwait cw_130
strike_dolphin_dlc03_squadwait cw_131
strike_dolphin_dlc03_squadwait cw_132
strike_dolphin_dlc03_squadwait cw_133
strike_dolphin_dlc03_squadwait cw_134
strike_dolphin_dlc03_squadwait cw_135
static_array<strike_dolphin_dlc03_area_o_siva_tendril_cloud, 7> pf_siva_tendril_cloud

def arm_squad(sq):
    pass

# The wait on a squad (ours, see strike_dolphin_dlc03_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_ground_hive01:
        cw_0.mark()
    if sq == sq_ground_hive02:
        cw_1.mark()
    if sq == sq_ground_hive03:
        cw_2.mark()
    if sq == sq_ground_reinforce:
        cw_3.mark()
    if sq == sq_hill_fallen_ledge:
        cw_4.mark()
    if sq == sq_hill_fallen_initial[0]:
        cw_5.mark()
    if sq == sq_hill_fallen_initial[1]:
        cw_6.mark()
    if sq == sq_hill_fallen_initial[2]:
        cw_7.mark()
    if sq == sq_hill_fallen_initial[3]:
        cw_8.mark()
    if sq == sq_hill_fallen_hall_ambush[0]:
        cw_9.mark()
    if sq == sq_hill_fallen_hall_ambush[1]:
        cw_10.mark()
    if sq == sq_hill_fallen_hall_ambush[2]:
        cw_11.mark()
    if sq == sq_hill_fallen_hall_ambush[3]:
        cw_12.mark()
    if sq == sq_hill_fallen_ogre:
        cw_13.mark()
    if sq == sq_hill_fallen_ogre_1:
        cw_14.mark()
    if sq == sq_hill_fallen_skirmish[0]:
        cw_15.mark()
    if sq == sq_hill_fallen_skirmish[1]:
        cw_16.mark()
    if sq == sq_hill_fallen_skirmish[2]:
        cw_17.mark()
    if sq == sq_hill_fallen_skirmish[3]:
        cw_18.mark()
    if sq == sq_hill_fallen_hive[0]:
        cw_19.mark()
    if sq == sq_hill_fallen_hive[1]:
        cw_20.mark()
    if sq == sq_hill_fallen_skiff:
        cw_21.mark()
    if sq == sq_hillside_hive01:
        cw_22.mark()
    if sq == sq_hillside_hive02:
        cw_23.mark()
    if sq == sq_hillside_hive03:
        cw_24.mark()
    if sq == sq_hillside_hive04:
        cw_25.mark()
    if sq == sq_hillside_thrall01:
        cw_26.mark()
    if sq == sq_hillside_thrall02:
        cw_27.mark()
    if sq == sq_hillside_thrall03:
        cw_28.mark()
    if sq == sq_hillside_cleavers:
        cw_29.mark()
    if sq == sq_hillside_wizards:
        cw_30.mark()
    if sq == sq_hillside_thrall04:
        cw_31.mark()
    if sq == sq_hillside_thrall05:
        cw_32.mark()
    if sq == sq_hillside_thrall06:
        cw_33.mark()
    if sq == sq_hillside_boomer01:
        cw_34.mark()
    if sq == sq_hillside_reinforce:
        cw_35.mark()
    if sq == sq_bossbattle_knight01:
        cw_36.mark()
    if sq == sq_bossbattle_knight01x2:
        cw_37.mark()
    if sq == sq_bossbattle_hive01:
        cw_38.mark()
    if sq == sq_bossbattle_exploder1:
        cw_39.mark()
    if sq == sq_bossbattle_melee1:
        cw_40.mark()
    if sq == sq_bossbattle_boomer1:
        cw_41.mark()
    if sq == sq_bossbattle_boomer1_major:
        cw_42.mark()
    if sq == sq_bossbattle_wizard1:
        cw_43.mark()
    if sq == sq_boss_add_wave1:
        cw_44.mark()
    if sq == sq_boss_add_wave1_1:
        cw_45.mark()
    if sq == sq_boss_add_wave1_2:
        cw_46.mark()
    if sq == sq_boss_add_wave1_3:
        cw_47.mark()
    if sq == sq_boss_add_wave1_4:
        cw_48.mark()
    if sq == sq_boss_add_wave1_5:
        cw_49.mark()
    if sq == sq_boss_add_wave1_6:
        cw_50.mark()
    if sq == sq_boss_add_wave1_7:
        cw_51.mark()
    if sq == sq_boss_add_wave1_8:
        cw_52.mark()
    if sq == sq_boss_add_wave1_9:
        cw_53.mark()
    if sq == sq_boss_anchor_wave1:
        cw_54.mark()
    if sq == sq_boss_anchor_wave1_1:
        cw_55.mark()
    if sq == sq_boss_anchor_wave1_2:
        cw_56.mark()
    if sq == sq_boss_anchor_wave1_3:
        cw_57.mark()
    if sq == sq_boss_anchor_wave1_4:
        cw_58.mark()
    if sq == sq_bossbattle_knight02:
        cw_59.mark()
    if sq == sq_bossbattle_knight02x2:
        cw_60.mark()
    if sq == sq_bossbattle_hive02:
        cw_61.mark()
    if sq == sq_bossbattle_exploder2:
        cw_62.mark()
    if sq == sq_bossbattle_melee2:
        cw_63.mark()
    if sq == sq_bossbattle_boomer2:
        cw_64.mark()
    if sq == sq_acolytes1:
        cw_65.mark()
    if sq == sq_bossbattle_knight03:
        cw_66.mark()
    if sq == sq_bossbattle_knight03x2:
        cw_67.mark()
    if sq == sq_bossbattle_hive03:
        cw_68.mark()
    if sq == sq_bossbattle_exploder3:
        cw_69.mark()
    if sq == sq_bossbattle_melee3:
        cw_70.mark()
    if sq == sq_bossbattle_boomer3:
        cw_71.mark()
    if sq == sq_bossbattle_boomer4:
        cw_72.mark()
    if sq == sq_bossbattle_boomer4_major:
        cw_73.mark()
    if sq == sq_bossbattle_wizard1_major:
        cw_74.mark()
    if sq == sq_acolytes2:
        cw_75.mark()
    if sq == sq_boss_add_wave2:
        cw_76.mark()
    if sq == sq_boss_add_wave2_1:
        cw_77.mark()
    if sq == sq_boss_add_wave2_2:
        cw_78.mark()
    if sq == sq_boss_add_wave2_3:
        cw_79.mark()
    if sq == sq_boss_add_wave2_4:
        cw_80.mark()
    if sq == sq_boss_add_wave2_5:
        cw_81.mark()
    if sq == sq_boss_add_wave2_6:
        cw_82.mark()
    if sq == sq_boss_add_wave2_7:
        cw_83.mark()
    if sq == sq_boss_add_wave2_8:
        cw_84.mark()
    if sq == sq_boss_add_wave2_9:
        cw_85.mark()
    if sq == sq_boss_add_wave2_10:
        cw_86.mark()
    if sq == sq_boss_add_wave2_11:
        cw_87.mark()
    if sq == sq_boss_add_wave2_12:
        cw_88.mark()
    if sq == sq_boss_add_wave2_13:
        cw_89.mark()
    if sq == sq_boss_add_wave2_14:
        cw_90.mark()
    if sq == sq_boss_anchor_wave2:
        cw_91.mark()
    if sq == sq_boss_anchor_wave2_1:
        cw_92.mark()
    if sq == sq_boss_anchor_wave2_2:
        cw_93.mark()
    if sq == sq_bossbattle_knight04:
        cw_94.mark()
    if sq == sq_bossbattle_knight04x2:
        cw_95.mark()
    if sq == sq_bossbattle_hive04:
        cw_96.mark()
    if sq == sq_bossbattle_exploder4:
        cw_97.mark()
    if sq == sq_bossbattle_boomer5:
        cw_98.mark()
    if sq == sq_bossbattle_boomer5_major:
        cw_99.mark()
    if sq == sq_bossbattle_wizard2:
        cw_100.mark()
    if sq == sq_acolytes3:
        cw_101.mark()
    if sq == sq_boss_thrall:
        cw_102.mark()
    if sq == sq_boss_thrall_1:
        cw_103.mark()
    if sq == sq_boss_thrall_2:
        cw_104.mark()
    if sq == sq_boss_thrall_3:
        cw_105.mark()
    if sq == sq_boss_thrall_4:
        cw_106.mark()
    if sq == sq_boss_thrall_5:
        cw_107.mark()
    if sq == sq_boss_thrall_6:
        cw_108.mark()
    if sq == sq_boss_thrall_7:
        cw_109.mark()
    if sq == sq_boss_thrall_8:
        cw_110.mark()
    if sq == sq_boss_thrall_9:
        cw_111.mark()
    if sq == sq_boss_thrall_10:
        cw_112.mark()
    if sq == sq_boss_expl_thrall:
        cw_113.mark()
    if sq == sq_boss_expl_thrall_1:
        cw_114.mark()
    if sq == sq_boss_expl_thrall_2:
        cw_115.mark()
    if sq == sq_boss_expl_thrall_3:
        cw_116.mark()
    if sq == sq_boss_expl_thrall_4:
        cw_117.mark()
    if sq == sq_boss_expl_thrall_5:
        cw_118.mark()
    if sq == sq_boss_expl_thrall_6:
        cw_119.mark()
    if sq == sq_boss_expl_thrall_7:
        cw_120.mark()
    if sq == sq_boss_expl_thrall_8:
        cw_121.mark()
    if sq == sq_boss_expl_thrall_9:
        cw_122.mark()
    if sq == sq_boss_expl_thrall_10:
        cw_123.mark()
    if sq == sq_bossbattle_boomer6:
        cw_124.mark()
    if sq == sq_bossbattle_boomer7:
        cw_125.mark()
    if sq == sq_bossbattle_wizard2_major:
        cw_126.mark()
    if sq == sq_boss_add_wave3[0]:
        cw_127.mark()
    if sq == sq_boss_add_wave3[1]:
        cw_128.mark()
    if sq == sq_boss_add_wave3[2]:
        cw_129.mark()
    if sq == sq_boss_add_wave3[3]:
        cw_130.mark()
    if sq == sq_boss_add_wave3[4]:
        cw_131.mark()
    if sq == sq_boss_add_wave3[5]:
        cw_132.mark()
    if sq == sq_boss_anchor_wave3[0]:
        cw_133.mark()
    if sq == sq_boss_anchor_wave3[1]:
        cw_134.mark()
    if sq == sq_boss_anchor_wave3[2]:
        cw_135.mark()
    pass

def squad_gone(sq):
    if sq == sq_ground_hive01:
        return cw_0.gone(sq_ground_hive01, "sq_ground_hive01", false, "")
    if sq == sq_ground_hive02:
        return cw_1.gone(sq_ground_hive02, "sq_ground_hive02", false, "")
    if sq == sq_ground_hive03:
        return cw_2.gone(sq_ground_hive03, "sq_ground_hive03", false, "")
    if sq == sq_ground_reinforce:
        return cw_3.gone(sq_ground_reinforce, "sq_ground_reinforce", false, "")
    if sq == sq_hill_fallen_ledge:
        return cw_4.gone(sq_hill_fallen_ledge, "sq_hill_fallen_ledge", false, "")
    if sq == sq_hill_fallen_initial[0]:
        return cw_5.gone(sq_hill_fallen_initial[0], "sq_hill_fallen_initial[0]", false, "")
    if sq == sq_hill_fallen_initial[1]:
        return cw_6.gone(sq_hill_fallen_initial[1], "sq_hill_fallen_initial[1]", false, "")
    if sq == sq_hill_fallen_initial[2]:
        return cw_7.gone(sq_hill_fallen_initial[2], "sq_hill_fallen_initial[2]", false, "")
    if sq == sq_hill_fallen_initial[3]:
        return cw_8.gone(sq_hill_fallen_initial[3], "sq_hill_fallen_initial[3]", false, "")
    if sq == sq_hill_fallen_hall_ambush[0]:
        return cw_9.gone(sq_hill_fallen_hall_ambush[0], "sq_hill_fallen_hall_ambush[0]", false, "")
    if sq == sq_hill_fallen_hall_ambush[1]:
        return cw_10.gone(sq_hill_fallen_hall_ambush[1], "sq_hill_fallen_hall_ambush[1]", false, "")
    if sq == sq_hill_fallen_hall_ambush[2]:
        return cw_11.gone(sq_hill_fallen_hall_ambush[2], "sq_hill_fallen_hall_ambush[2]", false, "")
    if sq == sq_hill_fallen_hall_ambush[3]:
        return cw_12.gone(sq_hill_fallen_hall_ambush[3], "sq_hill_fallen_hall_ambush[3]", false, "")
    if sq == sq_hill_fallen_ogre:
        return cw_13.gone(sq_hill_fallen_ogre, "sq_hill_fallen_ogre", false, "")
    if sq == sq_hill_fallen_ogre_1:
        return cw_14.gone(sq_hill_fallen_ogre_1, "sq_hill_fallen_ogre_1", false, "")
    if sq == sq_hill_fallen_skirmish[0]:
        return cw_15.gone(sq_hill_fallen_skirmish[0], "sq_hill_fallen_skirmish[0]", false, "")
    if sq == sq_hill_fallen_skirmish[1]:
        return cw_16.gone(sq_hill_fallen_skirmish[1], "sq_hill_fallen_skirmish[1]", false, "")
    if sq == sq_hill_fallen_skirmish[2]:
        return cw_17.gone(sq_hill_fallen_skirmish[2], "sq_hill_fallen_skirmish[2]", false, "")
    if sq == sq_hill_fallen_skirmish[3]:
        return cw_18.gone(sq_hill_fallen_skirmish[3], "sq_hill_fallen_skirmish[3]", false, "")
    if sq == sq_hill_fallen_hive[0]:
        return cw_19.gone(sq_hill_fallen_hive[0], "sq_hill_fallen_hive[0]", false, "")
    if sq == sq_hill_fallen_hive[1]:
        return cw_20.gone(sq_hill_fallen_hive[1], "sq_hill_fallen_hive[1]", false, "")
    if sq == sq_hill_fallen_skiff:
        return cw_21.skip("sq_hill_fallen_skiff")
    if sq == sq_hillside_hive01:
        return cw_22.gone(sq_hillside_hive01, "sq_hillside_hive01", false, "")
    if sq == sq_hillside_hive02:
        return cw_23.gone(sq_hillside_hive02, "sq_hillside_hive02", false, "")
    if sq == sq_hillside_hive03:
        return cw_24.gone(sq_hillside_hive03, "sq_hillside_hive03", false, "")
    if sq == sq_hillside_hive04:
        return cw_25.gone(sq_hillside_hive04, "sq_hillside_hive04", false, "")
    if sq == sq_hillside_thrall01:
        return cw_26.gone(sq_hillside_thrall01, "sq_hillside_thrall01", false, "")
    if sq == sq_hillside_thrall02:
        return cw_27.gone(sq_hillside_thrall02, "sq_hillside_thrall02", false, "")
    if sq == sq_hillside_thrall03:
        return cw_28.gone(sq_hillside_thrall03, "sq_hillside_thrall03", false, "")
    if sq == sq_hillside_cleavers:
        return cw_29.gone(sq_hillside_cleavers, "sq_hillside_cleavers", false, "")
    if sq == sq_hillside_wizards:
        return cw_30.gone(sq_hillside_wizards, "sq_hillside_wizards", false, "")
    if sq == sq_hillside_thrall04:
        return cw_31.gone(sq_hillside_thrall04, "sq_hillside_thrall04", false, "")
    if sq == sq_hillside_thrall05:
        return cw_32.gone(sq_hillside_thrall05, "sq_hillside_thrall05", false, "")
    if sq == sq_hillside_thrall06:
        return cw_33.gone(sq_hillside_thrall06, "sq_hillside_thrall06", false, "")
    if sq == sq_hillside_boomer01:
        return cw_34.gone(sq_hillside_boomer01, "sq_hillside_boomer01", false, "")
    if sq == sq_hillside_reinforce:
        return cw_35.gone(sq_hillside_reinforce, "sq_hillside_reinforce", false, "")
    if sq == sq_bossbattle_knight01:
        return cw_36.gone(sq_bossbattle_knight01, "sq_bossbattle_knight01", false, "")
    if sq == sq_bossbattle_knight01x2:
        return cw_37.gone(sq_bossbattle_knight01x2, "sq_bossbattle_knight01x2", false, "")
    if sq == sq_bossbattle_hive01:
        return cw_38.gone(sq_bossbattle_hive01, "sq_bossbattle_hive01", false, "")
    if sq == sq_bossbattle_exploder1:
        return cw_39.gone(sq_bossbattle_exploder1, "sq_bossbattle_exploder1", false, "")
    if sq == sq_bossbattle_melee1:
        return cw_40.gone(sq_bossbattle_melee1, "sq_bossbattle_melee1", false, "")
    if sq == sq_bossbattle_boomer1:
        return cw_41.gone(sq_bossbattle_boomer1, "sq_bossbattle_boomer1", false, "")
    if sq == sq_bossbattle_boomer1_major:
        return cw_42.gone(sq_bossbattle_boomer1_major, "sq_bossbattle_boomer1_major", false, "")
    if sq == sq_bossbattle_wizard1:
        return cw_43.gone(sq_bossbattle_wizard1, "sq_bossbattle_wizard1", false, "")
    if sq == sq_boss_add_wave1:
        return cw_44.gone(sq_boss_add_wave1, "sq_boss_add_wave1", false, "")
    if sq == sq_boss_add_wave1_1:
        return cw_45.gone(sq_boss_add_wave1_1, "sq_boss_add_wave1_1", false, "")
    if sq == sq_boss_add_wave1_2:
        return cw_46.gone(sq_boss_add_wave1_2, "sq_boss_add_wave1_2", false, "")
    if sq == sq_boss_add_wave1_3:
        return cw_47.gone(sq_boss_add_wave1_3, "sq_boss_add_wave1_3", false, "")
    if sq == sq_boss_add_wave1_4:
        return cw_48.gone(sq_boss_add_wave1_4, "sq_boss_add_wave1_4", false, "")
    if sq == sq_boss_add_wave1_5:
        return cw_49.gone(sq_boss_add_wave1_5, "sq_boss_add_wave1_5", false, "")
    if sq == sq_boss_add_wave1_6:
        return cw_50.gone(sq_boss_add_wave1_6, "sq_boss_add_wave1_6", false, "")
    if sq == sq_boss_add_wave1_7:
        return cw_51.gone(sq_boss_add_wave1_7, "sq_boss_add_wave1_7", false, "")
    if sq == sq_boss_add_wave1_8:
        return cw_52.gone(sq_boss_add_wave1_8, "sq_boss_add_wave1_8", false, "")
    if sq == sq_boss_add_wave1_9:
        return cw_53.gone(sq_boss_add_wave1_9, "sq_boss_add_wave1_9", false, "")
    if sq == sq_boss_anchor_wave1:
        return cw_54.gone(sq_boss_anchor_wave1, "sq_boss_anchor_wave1", false, "")
    if sq == sq_boss_anchor_wave1_1:
        return cw_55.gone(sq_boss_anchor_wave1_1, "sq_boss_anchor_wave1_1", false, "")
    if sq == sq_boss_anchor_wave1_2:
        return cw_56.gone(sq_boss_anchor_wave1_2, "sq_boss_anchor_wave1_2", false, "")
    if sq == sq_boss_anchor_wave1_3:
        return cw_57.gone(sq_boss_anchor_wave1_3, "sq_boss_anchor_wave1_3", false, "")
    if sq == sq_boss_anchor_wave1_4:
        return cw_58.gone(sq_boss_anchor_wave1_4, "sq_boss_anchor_wave1_4", false, "")
    if sq == sq_bossbattle_knight02:
        return cw_59.gone(sq_bossbattle_knight02, "sq_bossbattle_knight02", false, "")
    if sq == sq_bossbattle_knight02x2:
        return cw_60.gone(sq_bossbattle_knight02x2, "sq_bossbattle_knight02x2", false, "")
    if sq == sq_bossbattle_hive02:
        return cw_61.gone(sq_bossbattle_hive02, "sq_bossbattle_hive02", false, "")
    if sq == sq_bossbattle_exploder2:
        return cw_62.gone(sq_bossbattle_exploder2, "sq_bossbattle_exploder2", false, "")
    if sq == sq_bossbattle_melee2:
        return cw_63.gone(sq_bossbattle_melee2, "sq_bossbattle_melee2", false, "")
    if sq == sq_bossbattle_boomer2:
        return cw_64.gone(sq_bossbattle_boomer2, "sq_bossbattle_boomer2", false, "")
    if sq == sq_acolytes1:
        return cw_65.gone(sq_acolytes1, "sq_acolytes1", false, "")
    if sq == sq_bossbattle_knight03:
        return cw_66.gone(sq_bossbattle_knight03, "sq_bossbattle_knight03", false, "")
    if sq == sq_bossbattle_knight03x2:
        return cw_67.gone(sq_bossbattle_knight03x2, "sq_bossbattle_knight03x2", false, "")
    if sq == sq_bossbattle_hive03:
        return cw_68.gone(sq_bossbattle_hive03, "sq_bossbattle_hive03", false, "")
    if sq == sq_bossbattle_exploder3:
        return cw_69.gone(sq_bossbattle_exploder3, "sq_bossbattle_exploder3", false, "")
    if sq == sq_bossbattle_melee3:
        return cw_70.gone(sq_bossbattle_melee3, "sq_bossbattle_melee3", false, "")
    if sq == sq_bossbattle_boomer3:
        return cw_71.gone(sq_bossbattle_boomer3, "sq_bossbattle_boomer3", false, "")
    if sq == sq_bossbattle_boomer4:
        return cw_72.gone(sq_bossbattle_boomer4, "sq_bossbattle_boomer4", false, "")
    if sq == sq_bossbattle_boomer4_major:
        return cw_73.gone(sq_bossbattle_boomer4_major, "sq_bossbattle_boomer4_major", false, "")
    if sq == sq_bossbattle_wizard1_major:
        return cw_74.gone(sq_bossbattle_wizard1_major, "sq_bossbattle_wizard1_major", false, "")
    if sq == sq_acolytes2:
        return cw_75.gone(sq_acolytes2, "sq_acolytes2", false, "")
    if sq == sq_boss_add_wave2:
        return cw_76.gone(sq_boss_add_wave2, "sq_boss_add_wave2", false, "")
    if sq == sq_boss_add_wave2_1:
        return cw_77.gone(sq_boss_add_wave2_1, "sq_boss_add_wave2_1", false, "")
    if sq == sq_boss_add_wave2_2:
        return cw_78.gone(sq_boss_add_wave2_2, "sq_boss_add_wave2_2", false, "")
    if sq == sq_boss_add_wave2_3:
        return cw_79.gone(sq_boss_add_wave2_3, "sq_boss_add_wave2_3", false, "")
    if sq == sq_boss_add_wave2_4:
        return cw_80.gone(sq_boss_add_wave2_4, "sq_boss_add_wave2_4", false, "")
    if sq == sq_boss_add_wave2_5:
        return cw_81.gone(sq_boss_add_wave2_5, "sq_boss_add_wave2_5", false, "")
    if sq == sq_boss_add_wave2_6:
        return cw_82.gone(sq_boss_add_wave2_6, "sq_boss_add_wave2_6", false, "")
    if sq == sq_boss_add_wave2_7:
        return cw_83.gone(sq_boss_add_wave2_7, "sq_boss_add_wave2_7", false, "")
    if sq == sq_boss_add_wave2_8:
        return cw_84.gone(sq_boss_add_wave2_8, "sq_boss_add_wave2_8", false, "")
    if sq == sq_boss_add_wave2_9:
        return cw_85.gone(sq_boss_add_wave2_9, "sq_boss_add_wave2_9", false, "")
    if sq == sq_boss_add_wave2_10:
        return cw_86.gone(sq_boss_add_wave2_10, "sq_boss_add_wave2_10", false, "")
    if sq == sq_boss_add_wave2_11:
        return cw_87.gone(sq_boss_add_wave2_11, "sq_boss_add_wave2_11", false, "")
    if sq == sq_boss_add_wave2_12:
        return cw_88.gone(sq_boss_add_wave2_12, "sq_boss_add_wave2_12", false, "")
    if sq == sq_boss_add_wave2_13:
        return cw_89.gone(sq_boss_add_wave2_13, "sq_boss_add_wave2_13", false, "")
    if sq == sq_boss_add_wave2_14:
        return cw_90.gone(sq_boss_add_wave2_14, "sq_boss_add_wave2_14", false, "")
    if sq == sq_boss_anchor_wave2:
        return cw_91.gone(sq_boss_anchor_wave2, "sq_boss_anchor_wave2", false, "")
    if sq == sq_boss_anchor_wave2_1:
        return cw_92.gone(sq_boss_anchor_wave2_1, "sq_boss_anchor_wave2_1", false, "")
    if sq == sq_boss_anchor_wave2_2:
        return cw_93.gone(sq_boss_anchor_wave2_2, "sq_boss_anchor_wave2_2", false, "")
    if sq == sq_bossbattle_knight04:
        return cw_94.gone(sq_bossbattle_knight04, "sq_bossbattle_knight04", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_knight04x2:
        return cw_95.gone(sq_bossbattle_knight04x2, "sq_bossbattle_knight04x2", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_hive04:
        return cw_96.gone(sq_bossbattle_hive04, "sq_bossbattle_hive04", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_exploder4:
        return cw_97.gone(sq_bossbattle_exploder4, "sq_bossbattle_exploder4", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_boomer5:
        return cw_98.gone(sq_bossbattle_boomer5, "sq_bossbattle_boomer5", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_boomer5_major:
        return cw_99.gone(sq_bossbattle_boomer5_major, "sq_bossbattle_boomer5_major", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_wizard2:
        return cw_100.gone(sq_bossbattle_wizard2, "sq_bossbattle_wizard2", true, "in the last fight of this world, before its end")
    if sq == sq_acolytes3:
        return cw_101.gone(sq_acolytes3, "sq_acolytes3", true, "in the last fight of this world, before its end")
    if sq == sq_boss_thrall:
        return cw_102.gone(sq_boss_thrall, "sq_boss_thrall", true, "in the last fight of this world, before its end")
    if sq == sq_boss_thrall_1:
        return cw_103.gone(sq_boss_thrall_1, "sq_boss_thrall_1", true, "in the last fight of this world, before its end")
    if sq == sq_boss_thrall_2:
        return cw_104.gone(sq_boss_thrall_2, "sq_boss_thrall_2", true, "in the last fight of this world, before its end")
    if sq == sq_boss_thrall_3:
        return cw_105.gone(sq_boss_thrall_3, "sq_boss_thrall_3", true, "in the last fight of this world, before its end")
    if sq == sq_boss_thrall_4:
        return cw_106.gone(sq_boss_thrall_4, "sq_boss_thrall_4", true, "in the last fight of this world, before its end")
    if sq == sq_boss_thrall_5:
        return cw_107.gone(sq_boss_thrall_5, "sq_boss_thrall_5", true, "in the last fight of this world, before its end")
    if sq == sq_boss_thrall_6:
        return cw_108.gone(sq_boss_thrall_6, "sq_boss_thrall_6", true, "in the last fight of this world, before its end")
    if sq == sq_boss_thrall_7:
        return cw_109.gone(sq_boss_thrall_7, "sq_boss_thrall_7", true, "in the last fight of this world, before its end")
    if sq == sq_boss_thrall_8:
        return cw_110.gone(sq_boss_thrall_8, "sq_boss_thrall_8", true, "in the last fight of this world, before its end")
    if sq == sq_boss_thrall_9:
        return cw_111.gone(sq_boss_thrall_9, "sq_boss_thrall_9", true, "in the last fight of this world, before its end")
    if sq == sq_boss_thrall_10:
        return cw_112.gone(sq_boss_thrall_10, "sq_boss_thrall_10", true, "in the last fight of this world, before its end")
    if sq == sq_boss_expl_thrall:
        return cw_113.gone(sq_boss_expl_thrall, "sq_boss_expl_thrall", true, "in the last fight of this world, before its end")
    if sq == sq_boss_expl_thrall_1:
        return cw_114.gone(sq_boss_expl_thrall_1, "sq_boss_expl_thrall_1", true, "in the last fight of this world, before its end")
    if sq == sq_boss_expl_thrall_2:
        return cw_115.gone(sq_boss_expl_thrall_2, "sq_boss_expl_thrall_2", true, "in the last fight of this world, before its end")
    if sq == sq_boss_expl_thrall_3:
        return cw_116.gone(sq_boss_expl_thrall_3, "sq_boss_expl_thrall_3", true, "in the last fight of this world, before its end")
    if sq == sq_boss_expl_thrall_4:
        return cw_117.gone(sq_boss_expl_thrall_4, "sq_boss_expl_thrall_4", true, "in the last fight of this world, before its end")
    if sq == sq_boss_expl_thrall_5:
        return cw_118.gone(sq_boss_expl_thrall_5, "sq_boss_expl_thrall_5", true, "in the last fight of this world, before its end")
    if sq == sq_boss_expl_thrall_6:
        return cw_119.gone(sq_boss_expl_thrall_6, "sq_boss_expl_thrall_6", true, "in the last fight of this world, before its end")
    if sq == sq_boss_expl_thrall_7:
        return cw_120.gone(sq_boss_expl_thrall_7, "sq_boss_expl_thrall_7", true, "in the last fight of this world, before its end")
    if sq == sq_boss_expl_thrall_8:
        return cw_121.gone(sq_boss_expl_thrall_8, "sq_boss_expl_thrall_8", true, "in the last fight of this world, before its end")
    if sq == sq_boss_expl_thrall_9:
        return cw_122.gone(sq_boss_expl_thrall_9, "sq_boss_expl_thrall_9", true, "in the last fight of this world, before its end")
    if sq == sq_boss_expl_thrall_10:
        return cw_123.gone(sq_boss_expl_thrall_10, "sq_boss_expl_thrall_10", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_boomer6:
        return cw_124.gone(sq_bossbattle_boomer6, "sq_bossbattle_boomer6", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_boomer7:
        return cw_125.gone(sq_bossbattle_boomer7, "sq_bossbattle_boomer7", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_wizard2_major:
        return cw_126.gone(sq_bossbattle_wizard2_major, "sq_bossbattle_wizard2_major", true, "in the last fight of this world, before its end")
    if sq == sq_boss_add_wave3[0]:
        return cw_127.gone(sq_boss_add_wave3[0], "sq_boss_add_wave3[0]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_add_wave3[1]:
        return cw_128.gone(sq_boss_add_wave3[1], "sq_boss_add_wave3[1]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_add_wave3[2]:
        return cw_129.gone(sq_boss_add_wave3[2], "sq_boss_add_wave3[2]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_add_wave3[3]:
        return cw_130.gone(sq_boss_add_wave3[3], "sq_boss_add_wave3[3]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_add_wave3[4]:
        return cw_131.gone(sq_boss_add_wave3[4], "sq_boss_add_wave3[4]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_add_wave3[5]:
        return cw_132.gone(sq_boss_add_wave3[5], "sq_boss_add_wave3[5]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_anchor_wave3[0]:
        return cw_133.gone(sq_boss_anchor_wave3[0], "sq_boss_anchor_wave3[0]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_anchor_wave3[1]:
        return cw_134.gone(sq_boss_anchor_wave3[1], "sq_boss_anchor_wave3[1]", true, "in the last fight of this world, before its end")
    if sq == sq_boss_anchor_wave3[2]:
        return cw_135.gone(sq_boss_anchor_wave3[2], "sq_boss_anchor_wave3[2]", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_ground_hive01, "sq_ground_hive01", false, "") or held
        held = cw_1.observe(sq_ground_hive02, "sq_ground_hive02", false, "") or held
        held = cw_2.observe(sq_ground_hive03, "sq_ground_hive03", false, "") or held
        held = cw_3.observe(sq_ground_reinforce, "sq_ground_reinforce", false, "") or held
        held = cw_4.observe(sq_hill_fallen_ledge, "sq_hill_fallen_ledge", false, "") or held
        held = cw_5.observe(sq_hill_fallen_initial[0], "sq_hill_fallen_initial[0]", false, "") or held
        held = cw_6.observe(sq_hill_fallen_initial[1], "sq_hill_fallen_initial[1]", false, "") or held
        held = cw_7.observe(sq_hill_fallen_initial[2], "sq_hill_fallen_initial[2]", false, "") or held
        held = cw_8.observe(sq_hill_fallen_initial[3], "sq_hill_fallen_initial[3]", false, "") or held
        held = cw_9.observe(sq_hill_fallen_hall_ambush[0], "sq_hill_fallen_hall_ambush[0]", false, "") or held
        held = cw_10.observe(sq_hill_fallen_hall_ambush[1], "sq_hill_fallen_hall_ambush[1]", false, "") or held
        held = cw_11.observe(sq_hill_fallen_hall_ambush[2], "sq_hill_fallen_hall_ambush[2]", false, "") or held
        held = cw_12.observe(sq_hill_fallen_hall_ambush[3], "sq_hill_fallen_hall_ambush[3]", false, "") or held
        held = cw_13.observe(sq_hill_fallen_ogre, "sq_hill_fallen_ogre", false, "") or held
        held = cw_14.observe(sq_hill_fallen_ogre_1, "sq_hill_fallen_ogre_1", false, "") or held
        held = cw_15.observe(sq_hill_fallen_skirmish[0], "sq_hill_fallen_skirmish[0]", false, "") or held
        held = cw_16.observe(sq_hill_fallen_skirmish[1], "sq_hill_fallen_skirmish[1]", false, "") or held
        held = cw_17.observe(sq_hill_fallen_skirmish[2], "sq_hill_fallen_skirmish[2]", false, "") or held
        held = cw_18.observe(sq_hill_fallen_skirmish[3], "sq_hill_fallen_skirmish[3]", false, "") or held
        held = cw_19.observe(sq_hill_fallen_hive[0], "sq_hill_fallen_hive[0]", false, "") or held
        held = cw_20.observe(sq_hill_fallen_hive[1], "sq_hill_fallen_hive[1]", false, "") or held
        held = cw_22.observe(sq_hillside_hive01, "sq_hillside_hive01", false, "") or held
        held = cw_23.observe(sq_hillside_hive02, "sq_hillside_hive02", false, "") or held
        held = cw_24.observe(sq_hillside_hive03, "sq_hillside_hive03", false, "") or held
        held = cw_25.observe(sq_hillside_hive04, "sq_hillside_hive04", false, "") or held
        held = cw_26.observe(sq_hillside_thrall01, "sq_hillside_thrall01", false, "") or held
        held = cw_27.observe(sq_hillside_thrall02, "sq_hillside_thrall02", false, "") or held
        held = cw_28.observe(sq_hillside_thrall03, "sq_hillside_thrall03", false, "") or held
        held = cw_29.observe(sq_hillside_cleavers, "sq_hillside_cleavers", false, "") or held
        held = cw_30.observe(sq_hillside_wizards, "sq_hillside_wizards", false, "") or held
        held = cw_31.observe(sq_hillside_thrall04, "sq_hillside_thrall04", false, "") or held
        held = cw_32.observe(sq_hillside_thrall05, "sq_hillside_thrall05", false, "") or held
        held = cw_33.observe(sq_hillside_thrall06, "sq_hillside_thrall06", false, "") or held
        held = cw_34.observe(sq_hillside_boomer01, "sq_hillside_boomer01", false, "") or held
        held = cw_35.observe(sq_hillside_reinforce, "sq_hillside_reinforce", false, "") or held
        held = cw_36.observe(sq_bossbattle_knight01, "sq_bossbattle_knight01", false, "") or held
        held = cw_37.observe(sq_bossbattle_knight01x2, "sq_bossbattle_knight01x2", false, "") or held
        held = cw_38.observe(sq_bossbattle_hive01, "sq_bossbattle_hive01", false, "") or held
        held = cw_39.observe(sq_bossbattle_exploder1, "sq_bossbattle_exploder1", false, "") or held
        held = cw_40.observe(sq_bossbattle_melee1, "sq_bossbattle_melee1", false, "") or held
        held = cw_41.observe(sq_bossbattle_boomer1, "sq_bossbattle_boomer1", false, "") or held
        held = cw_42.observe(sq_bossbattle_boomer1_major, "sq_bossbattle_boomer1_major", false, "") or held
        held = cw_43.observe(sq_bossbattle_wizard1, "sq_bossbattle_wizard1", false, "") or held
        held = cw_44.observe(sq_boss_add_wave1, "sq_boss_add_wave1", false, "") or held
        held = cw_45.observe(sq_boss_add_wave1_1, "sq_boss_add_wave1_1", false, "") or held
        held = cw_46.observe(sq_boss_add_wave1_2, "sq_boss_add_wave1_2", false, "") or held
        held = cw_47.observe(sq_boss_add_wave1_3, "sq_boss_add_wave1_3", false, "") or held
        held = cw_48.observe(sq_boss_add_wave1_4, "sq_boss_add_wave1_4", false, "") or held
        held = cw_49.observe(sq_boss_add_wave1_5, "sq_boss_add_wave1_5", false, "") or held
        held = cw_50.observe(sq_boss_add_wave1_6, "sq_boss_add_wave1_6", false, "") or held
        held = cw_51.observe(sq_boss_add_wave1_7, "sq_boss_add_wave1_7", false, "") or held
        held = cw_52.observe(sq_boss_add_wave1_8, "sq_boss_add_wave1_8", false, "") or held
        held = cw_53.observe(sq_boss_add_wave1_9, "sq_boss_add_wave1_9", false, "") or held
        held = cw_54.observe(sq_boss_anchor_wave1, "sq_boss_anchor_wave1", false, "") or held
        held = cw_55.observe(sq_boss_anchor_wave1_1, "sq_boss_anchor_wave1_1", false, "") or held
        held = cw_56.observe(sq_boss_anchor_wave1_2, "sq_boss_anchor_wave1_2", false, "") or held
        held = cw_57.observe(sq_boss_anchor_wave1_3, "sq_boss_anchor_wave1_3", false, "") or held
        held = cw_58.observe(sq_boss_anchor_wave1_4, "sq_boss_anchor_wave1_4", false, "") or held
        held = cw_59.observe(sq_bossbattle_knight02, "sq_bossbattle_knight02", false, "") or held
        held = cw_60.observe(sq_bossbattle_knight02x2, "sq_bossbattle_knight02x2", false, "") or held
        held = cw_61.observe(sq_bossbattle_hive02, "sq_bossbattle_hive02", false, "") or held
        held = cw_62.observe(sq_bossbattle_exploder2, "sq_bossbattle_exploder2", false, "") or held
        held = cw_63.observe(sq_bossbattle_melee2, "sq_bossbattle_melee2", false, "") or held
        held = cw_64.observe(sq_bossbattle_boomer2, "sq_bossbattle_boomer2", false, "") or held
        held = cw_65.observe(sq_acolytes1, "sq_acolytes1", false, "") or held
        held = cw_66.observe(sq_bossbattle_knight03, "sq_bossbattle_knight03", false, "") or held
        held = cw_67.observe(sq_bossbattle_knight03x2, "sq_bossbattle_knight03x2", false, "") or held
        held = cw_68.observe(sq_bossbattle_hive03, "sq_bossbattle_hive03", false, "") or held
        held = cw_69.observe(sq_bossbattle_exploder3, "sq_bossbattle_exploder3", false, "") or held
        held = cw_70.observe(sq_bossbattle_melee3, "sq_bossbattle_melee3", false, "") or held
        held = cw_71.observe(sq_bossbattle_boomer3, "sq_bossbattle_boomer3", false, "") or held
        held = cw_72.observe(sq_bossbattle_boomer4, "sq_bossbattle_boomer4", false, "") or held
        held = cw_73.observe(sq_bossbattle_boomer4_major, "sq_bossbattle_boomer4_major", false, "") or held
        held = cw_74.observe(sq_bossbattle_wizard1_major, "sq_bossbattle_wizard1_major", false, "") or held
        held = cw_75.observe(sq_acolytes2, "sq_acolytes2", false, "") or held
        held = cw_76.observe(sq_boss_add_wave2, "sq_boss_add_wave2", false, "") or held
        held = cw_77.observe(sq_boss_add_wave2_1, "sq_boss_add_wave2_1", false, "") or held
        held = cw_78.observe(sq_boss_add_wave2_2, "sq_boss_add_wave2_2", false, "") or held
        held = cw_79.observe(sq_boss_add_wave2_3, "sq_boss_add_wave2_3", false, "") or held
        held = cw_80.observe(sq_boss_add_wave2_4, "sq_boss_add_wave2_4", false, "") or held
        held = cw_81.observe(sq_boss_add_wave2_5, "sq_boss_add_wave2_5", false, "") or held
        held = cw_82.observe(sq_boss_add_wave2_6, "sq_boss_add_wave2_6", false, "") or held
        held = cw_83.observe(sq_boss_add_wave2_7, "sq_boss_add_wave2_7", false, "") or held
        held = cw_84.observe(sq_boss_add_wave2_8, "sq_boss_add_wave2_8", false, "") or held
        held = cw_85.observe(sq_boss_add_wave2_9, "sq_boss_add_wave2_9", false, "") or held
        held = cw_86.observe(sq_boss_add_wave2_10, "sq_boss_add_wave2_10", false, "") or held
        held = cw_87.observe(sq_boss_add_wave2_11, "sq_boss_add_wave2_11", false, "") or held
        held = cw_88.observe(sq_boss_add_wave2_12, "sq_boss_add_wave2_12", false, "") or held
        held = cw_89.observe(sq_boss_add_wave2_13, "sq_boss_add_wave2_13", false, "") or held
        held = cw_90.observe(sq_boss_add_wave2_14, "sq_boss_add_wave2_14", false, "") or held
        held = cw_91.observe(sq_boss_anchor_wave2, "sq_boss_anchor_wave2", false, "") or held
        held = cw_92.observe(sq_boss_anchor_wave2_1, "sq_boss_anchor_wave2_1", false, "") or held
        held = cw_93.observe(sq_boss_anchor_wave2_2, "sq_boss_anchor_wave2_2", false, "") or held
        held = cw_94.observe(sq_bossbattle_knight04, "sq_bossbattle_knight04", true, "in the last fight of this world, before its end") or held
        held = cw_95.observe(sq_bossbattle_knight04x2, "sq_bossbattle_knight04x2", true, "in the last fight of this world, before its end") or held
        held = cw_96.observe(sq_bossbattle_hive04, "sq_bossbattle_hive04", true, "in the last fight of this world, before its end") or held
        held = cw_97.observe(sq_bossbattle_exploder4, "sq_bossbattle_exploder4", true, "in the last fight of this world, before its end") or held
        held = cw_98.observe(sq_bossbattle_boomer5, "sq_bossbattle_boomer5", true, "in the last fight of this world, before its end") or held
        held = cw_99.observe(sq_bossbattle_boomer5_major, "sq_bossbattle_boomer5_major", true, "in the last fight of this world, before its end") or held
        held = cw_100.observe(sq_bossbattle_wizard2, "sq_bossbattle_wizard2", true, "in the last fight of this world, before its end") or held
        held = cw_101.observe(sq_acolytes3, "sq_acolytes3", true, "in the last fight of this world, before its end") or held
        held = cw_102.observe(sq_boss_thrall, "sq_boss_thrall", true, "in the last fight of this world, before its end") or held
        held = cw_103.observe(sq_boss_thrall_1, "sq_boss_thrall_1", true, "in the last fight of this world, before its end") or held
        held = cw_104.observe(sq_boss_thrall_2, "sq_boss_thrall_2", true, "in the last fight of this world, before its end") or held
        held = cw_105.observe(sq_boss_thrall_3, "sq_boss_thrall_3", true, "in the last fight of this world, before its end") or held
        held = cw_106.observe(sq_boss_thrall_4, "sq_boss_thrall_4", true, "in the last fight of this world, before its end") or held
        held = cw_107.observe(sq_boss_thrall_5, "sq_boss_thrall_5", true, "in the last fight of this world, before its end") or held
        held = cw_108.observe(sq_boss_thrall_6, "sq_boss_thrall_6", true, "in the last fight of this world, before its end") or held
        held = cw_109.observe(sq_boss_thrall_7, "sq_boss_thrall_7", true, "in the last fight of this world, before its end") or held
        held = cw_110.observe(sq_boss_thrall_8, "sq_boss_thrall_8", true, "in the last fight of this world, before its end") or held
        held = cw_111.observe(sq_boss_thrall_9, "sq_boss_thrall_9", true, "in the last fight of this world, before its end") or held
        held = cw_112.observe(sq_boss_thrall_10, "sq_boss_thrall_10", true, "in the last fight of this world, before its end") or held
        held = cw_113.observe(sq_boss_expl_thrall, "sq_boss_expl_thrall", true, "in the last fight of this world, before its end") or held
        held = cw_114.observe(sq_boss_expl_thrall_1, "sq_boss_expl_thrall_1", true, "in the last fight of this world, before its end") or held
        held = cw_115.observe(sq_boss_expl_thrall_2, "sq_boss_expl_thrall_2", true, "in the last fight of this world, before its end") or held
        held = cw_116.observe(sq_boss_expl_thrall_3, "sq_boss_expl_thrall_3", true, "in the last fight of this world, before its end") or held
        held = cw_117.observe(sq_boss_expl_thrall_4, "sq_boss_expl_thrall_4", true, "in the last fight of this world, before its end") or held
        held = cw_118.observe(sq_boss_expl_thrall_5, "sq_boss_expl_thrall_5", true, "in the last fight of this world, before its end") or held
        held = cw_119.observe(sq_boss_expl_thrall_6, "sq_boss_expl_thrall_6", true, "in the last fight of this world, before its end") or held
        held = cw_120.observe(sq_boss_expl_thrall_7, "sq_boss_expl_thrall_7", true, "in the last fight of this world, before its end") or held
        held = cw_121.observe(sq_boss_expl_thrall_8, "sq_boss_expl_thrall_8", true, "in the last fight of this world, before its end") or held
        held = cw_122.observe(sq_boss_expl_thrall_9, "sq_boss_expl_thrall_9", true, "in the last fight of this world, before its end") or held
        held = cw_123.observe(sq_boss_expl_thrall_10, "sq_boss_expl_thrall_10", true, "in the last fight of this world, before its end") or held
        held = cw_124.observe(sq_bossbattle_boomer6, "sq_bossbattle_boomer6", true, "in the last fight of this world, before its end") or held
        held = cw_125.observe(sq_bossbattle_boomer7, "sq_bossbattle_boomer7", true, "in the last fight of this world, before its end") or held
        held = cw_126.observe(sq_bossbattle_wizard2_major, "sq_bossbattle_wizard2_major", true, "in the last fight of this world, before its end") or held
        held = cw_127.observe(sq_boss_add_wave3[0], "sq_boss_add_wave3[0]", true, "in the last fight of this world, before its end") or held
        held = cw_128.observe(sq_boss_add_wave3[1], "sq_boss_add_wave3[1]", true, "in the last fight of this world, before its end") or held
        held = cw_129.observe(sq_boss_add_wave3[2], "sq_boss_add_wave3[2]", true, "in the last fight of this world, before its end") or held
        held = cw_130.observe(sq_boss_add_wave3[3], "sq_boss_add_wave3[3]", true, "in the last fight of this world, before its end") or held
        held = cw_131.observe(sq_boss_add_wave3[4], "sq_boss_add_wave3[4]", true, "in the last fight of this world, before its end") or held
        held = cw_132.observe(sq_boss_add_wave3[5], "sq_boss_add_wave3[5]", true, "in the last fight of this world, before its end") or held
        held = cw_133.observe(sq_boss_anchor_wave3[0], "sq_boss_anchor_wave3[0]", true, "in the last fight of this world, before its end") or held
        held = cw_134.observe(sq_boss_anchor_wave3[1], "sq_boss_anchor_wave3[1]", true, "in the last fight of this world, before its end") or held
        held = cw_135.observe(sq_boss_anchor_wave3[2], "sq_boss_anchor_wave3[2]", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_dolphin_dlc03: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_32.pending() or cw_33.pending() or cw_34.pending() or cw_35.pending() or cw_36.pending() or cw_37.pending() or cw_38.pending() or cw_39.pending() or cw_40.pending() or cw_41.pending() or cw_42.pending() or cw_43.pending() or cw_44.pending() or cw_45.pending() or cw_46.pending() or cw_47.pending() or cw_48.pending() or cw_49.pending() or cw_50.pending() or cw_51.pending() or cw_52.pending() or cw_53.pending() or cw_54.pending() or cw_55.pending() or cw_56.pending() or cw_57.pending() or cw_58.pending() or cw_59.pending() or cw_60.pending() or cw_61.pending() or cw_62.pending() or cw_63.pending() or cw_64.pending() or cw_65.pending() or cw_66.pending() or cw_67.pending() or cw_68.pending() or cw_69.pending() or cw_70.pending() or cw_71.pending() or cw_72.pending() or cw_73.pending() or cw_74.pending() or cw_75.pending() or cw_76.pending() or cw_77.pending() or cw_78.pending() or cw_79.pending() or cw_80.pending() or cw_81.pending() or cw_82.pending() or cw_83.pending() or cw_84.pending() or cw_85.pending() or cw_86.pending() or cw_87.pending() or cw_88.pending() or cw_89.pending() or cw_90.pending() or cw_91.pending() or cw_92.pending() or cw_93.pending() or cw_94.pending() or cw_95.pending() or cw_96.pending() or cw_97.pending() or cw_98.pending() or cw_99.pending() or cw_100.pending() or cw_101.pending() or cw_102.pending() or cw_103.pending() or cw_104.pending() or cw_105.pending() or cw_106.pending() or cw_107.pending() or cw_108.pending() or cw_109.pending() or cw_110.pending() or cw_111.pending() or cw_112.pending() or cw_113.pending() or cw_114.pending() or cw_115.pending() or cw_116.pending() or cw_117.pending() or cw_118.pending() or cw_119.pending() or cw_120.pending() or cw_121.pending() or cw_122.pending() or cw_123.pending() or cw_124.pending() or cw_125.pending() or cw_126.pending() or cw_127.pending() or cw_128.pending() or cw_129.pending() or cw_130.pending() or cw_131.pending() or cw_132.pending() or cw_133.pending() or cw_134.pending() or cw_135.pending():
            if idle_after([sq_ground_hive01, sq_ground_hive02, sq_ground_hive03, sq_ground_reinforce, sq_hill_fallen_ledge, sq_hill_fallen_initial[0], sq_hill_fallen_initial[1], sq_hill_fallen_initial[2], sq_hill_fallen_initial[3], sq_hill_fallen_hall_ambush[0], sq_hill_fallen_hall_ambush[1], sq_hill_fallen_hall_ambush[2], sq_hill_fallen_hall_ambush[3], sq_hill_fallen_ogre, sq_hill_fallen_ogre_1, sq_hill_fallen_skirmish[0], sq_hill_fallen_skirmish[1], sq_hill_fallen_skirmish[2], sq_hill_fallen_skirmish[3], sq_hill_fallen_hive[0], sq_hill_fallen_hive[1], sq_hillside_hive01, sq_hillside_hive02, sq_hillside_hive03, sq_hillside_hive04, sq_hillside_thrall01, sq_hillside_thrall02, sq_hillside_thrall03, sq_hillside_cleavers, sq_hillside_wizards, sq_hillside_thrall04, sq_hillside_thrall05, sq_hillside_thrall06, sq_hillside_boomer01, sq_hillside_reinforce, sq_bossbattle_knight01, sq_bossbattle_knight01x2, sq_bossbattle_hive01, sq_bossbattle_exploder1, sq_bossbattle_melee1, sq_bossbattle_boomer1, sq_bossbattle_boomer1_major, sq_bossbattle_wizard1, sq_boss_add_wave1, sq_boss_add_wave1_1, sq_boss_add_wave1_2, sq_boss_add_wave1_3, sq_boss_add_wave1_4, sq_boss_add_wave1_5, sq_boss_add_wave1_6, sq_boss_add_wave1_7, sq_boss_add_wave1_8, sq_boss_add_wave1_9, sq_boss_anchor_wave1, sq_boss_anchor_wave1_1, sq_boss_anchor_wave1_2, sq_boss_anchor_wave1_3, sq_boss_anchor_wave1_4, sq_bossbattle_knight02, sq_bossbattle_knight02x2, sq_bossbattle_hive02, sq_bossbattle_exploder2, sq_bossbattle_melee2, sq_bossbattle_boomer2, sq_acolytes1, sq_bossbattle_knight03, sq_bossbattle_knight03x2, sq_bossbattle_hive03, sq_bossbattle_exploder3, sq_bossbattle_melee3, sq_bossbattle_boomer3, sq_bossbattle_boomer4, sq_bossbattle_boomer4_major, sq_bossbattle_wizard1_major, sq_acolytes2, sq_boss_add_wave2, sq_boss_add_wave2_1, sq_boss_add_wave2_2, sq_boss_add_wave2_3, sq_boss_add_wave2_4, sq_boss_add_wave2_5, sq_boss_add_wave2_6, sq_boss_add_wave2_7, sq_boss_add_wave2_8, sq_boss_add_wave2_9, sq_boss_add_wave2_10, sq_boss_add_wave2_11, sq_boss_add_wave2_12, sq_boss_add_wave2_13, sq_boss_add_wave2_14, sq_boss_anchor_wave2, sq_boss_anchor_wave2_1, sq_boss_anchor_wave2_2, sq_bossbattle_knight04, sq_bossbattle_knight04x2, sq_bossbattle_hive04, sq_bossbattle_exploder4, sq_bossbattle_boomer5, sq_bossbattle_boomer5_major, sq_bossbattle_wizard2, sq_acolytes3, sq_boss_thrall, sq_boss_thrall_1, sq_boss_thrall_2, sq_boss_thrall_3, sq_boss_thrall_4, sq_boss_thrall_5, sq_boss_thrall_6, sq_boss_thrall_7, sq_boss_thrall_8, sq_boss_thrall_9, sq_boss_thrall_10, sq_boss_expl_thrall, sq_boss_expl_thrall_1, sq_boss_expl_thrall_2, sq_boss_expl_thrall_3, sq_boss_expl_thrall_4, sq_boss_expl_thrall_5, sq_boss_expl_thrall_6, sq_boss_expl_thrall_7, sq_boss_expl_thrall_8, sq_boss_expl_thrall_9, sq_boss_expl_thrall_10, sq_bossbattle_boomer6, sq_bossbattle_boomer7, sq_bossbattle_wizard2_major, sq_boss_add_wave3[0], sq_boss_add_wave3[1], sq_boss_add_wave3[2], sq_boss_add_wave3[3], sq_boss_add_wave3[4], sq_boss_add_wave3[5], sq_boss_anchor_wave3[0], sq_boss_anchor_wave3[1], sq_boss_anchor_wave3[2]], []) > 0:
                cw_0.give_up("sq_ground_hive01", sq_ground_hive01, false)
                cw_1.give_up("sq_ground_hive02", sq_ground_hive02, false)
                cw_2.give_up("sq_ground_hive03", sq_ground_hive03, false)
                cw_3.give_up("sq_ground_reinforce", sq_ground_reinforce, false)
                cw_4.give_up("sq_hill_fallen_ledge", sq_hill_fallen_ledge, true)
                cw_5.give_up("sq_hill_fallen_initial[0]", sq_hill_fallen_initial[0], false)
                cw_6.give_up("sq_hill_fallen_initial[1]", sq_hill_fallen_initial[1], false)
                cw_7.give_up("sq_hill_fallen_initial[2]", sq_hill_fallen_initial[2], false)
                cw_8.give_up("sq_hill_fallen_initial[3]", sq_hill_fallen_initial[3], true)
                cw_9.give_up("sq_hill_fallen_hall_ambush[0]", sq_hill_fallen_hall_ambush[0], true)
                cw_10.give_up("sq_hill_fallen_hall_ambush[1]", sq_hill_fallen_hall_ambush[1], true)
                cw_11.give_up("sq_hill_fallen_hall_ambush[2]", sq_hill_fallen_hall_ambush[2], true)
                cw_12.give_up("sq_hill_fallen_hall_ambush[3]", sq_hill_fallen_hall_ambush[3], true)
                cw_13.give_up("sq_hill_fallen_ogre", sq_hill_fallen_ogre, true)
                cw_14.give_up("sq_hill_fallen_ogre_1", sq_hill_fallen_ogre_1, true)
                cw_15.give_up("sq_hill_fallen_skirmish[0]", sq_hill_fallen_skirmish[0], false)
                cw_16.give_up("sq_hill_fallen_skirmish[1]", sq_hill_fallen_skirmish[1], true)
                cw_17.give_up("sq_hill_fallen_skirmish[2]", sq_hill_fallen_skirmish[2], false)
                cw_18.give_up("sq_hill_fallen_skirmish[3]", sq_hill_fallen_skirmish[3], true)
                cw_19.give_up("sq_hill_fallen_hive[0]", sq_hill_fallen_hive[0], true)
                cw_20.give_up("sq_hill_fallen_hive[1]", sq_hill_fallen_hive[1], true)
                cw_22.give_up("sq_hillside_hive01", sq_hillside_hive01, true)
                cw_23.give_up("sq_hillside_hive02", sq_hillside_hive02, false)
                cw_24.give_up("sq_hillside_hive03", sq_hillside_hive03, false)
                cw_25.give_up("sq_hillside_hive04", sq_hillside_hive04, false)
                cw_26.give_up("sq_hillside_thrall01", sq_hillside_thrall01, true)
                cw_27.give_up("sq_hillside_thrall02", sq_hillside_thrall02, true)
                cw_28.give_up("sq_hillside_thrall03", sq_hillside_thrall03, true)
                cw_29.give_up("sq_hillside_cleavers", sq_hillside_cleavers, false)
                cw_30.give_up("sq_hillside_wizards", sq_hillside_wizards, false)
                cw_31.give_up("sq_hillside_thrall04", sq_hillside_thrall04, true)
                cw_32.give_up("sq_hillside_thrall05", sq_hillside_thrall05, true)
                cw_33.give_up("sq_hillside_thrall06", sq_hillside_thrall06, true)
                cw_34.give_up("sq_hillside_boomer01", sq_hillside_boomer01, true)
                cw_35.give_up("sq_hillside_reinforce", sq_hillside_reinforce, true)
                cw_36.give_up("sq_bossbattle_knight01", sq_bossbattle_knight01, true)
                cw_37.give_up("sq_bossbattle_knight01x2", sq_bossbattle_knight01x2, false)
                cw_38.give_up("sq_bossbattle_hive01", sq_bossbattle_hive01, true)
                cw_39.give_up("sq_bossbattle_exploder1", sq_bossbattle_exploder1, false)
                cw_40.give_up("sq_bossbattle_melee1", sq_bossbattle_melee1, false)
                cw_41.give_up("sq_bossbattle_boomer1", sq_bossbattle_boomer1, true)
                cw_42.give_up("sq_bossbattle_boomer1_major", sq_bossbattle_boomer1_major, true)
                cw_43.give_up("sq_bossbattle_wizard1", sq_bossbattle_wizard1, true)
                cw_44.give_up("sq_boss_add_wave1", sq_boss_add_wave1, true)
                cw_45.give_up("sq_boss_add_wave1_1", sq_boss_add_wave1_1, true)
                cw_46.give_up("sq_boss_add_wave1_2", sq_boss_add_wave1_2, true)
                cw_47.give_up("sq_boss_add_wave1_3", sq_boss_add_wave1_3, true)
                cw_48.give_up("sq_boss_add_wave1_4", sq_boss_add_wave1_4, true)
                cw_49.give_up("sq_boss_add_wave1_5", sq_boss_add_wave1_5, true)
                cw_50.give_up("sq_boss_add_wave1_6", sq_boss_add_wave1_6, true)
                cw_51.give_up("sq_boss_add_wave1_7", sq_boss_add_wave1_7, true)
                cw_52.give_up("sq_boss_add_wave1_8", sq_boss_add_wave1_8, true)
                cw_53.give_up("sq_boss_add_wave1_9", sq_boss_add_wave1_9, true)
                cw_54.give_up("sq_boss_anchor_wave1", sq_boss_anchor_wave1, true)
                cw_55.give_up("sq_boss_anchor_wave1_1", sq_boss_anchor_wave1_1, true)
                cw_56.give_up("sq_boss_anchor_wave1_2", sq_boss_anchor_wave1_2, true)
                cw_57.give_up("sq_boss_anchor_wave1_3", sq_boss_anchor_wave1_3, true)
                cw_58.give_up("sq_boss_anchor_wave1_4", sq_boss_anchor_wave1_4, true)
                cw_59.give_up("sq_bossbattle_knight02", sq_bossbattle_knight02, true)
                cw_60.give_up("sq_bossbattle_knight02x2", sq_bossbattle_knight02x2, false)
                cw_61.give_up("sq_bossbattle_hive02", sq_bossbattle_hive02, true)
                cw_62.give_up("sq_bossbattle_exploder2", sq_bossbattle_exploder2, false)
                cw_63.give_up("sq_bossbattle_melee2", sq_bossbattle_melee2, false)
                cw_64.give_up("sq_bossbattle_boomer2", sq_bossbattle_boomer2, true)
                cw_65.give_up("sq_acolytes1", sq_acolytes1, true)
                cw_66.give_up("sq_bossbattle_knight03", sq_bossbattle_knight03, true)
                cw_67.give_up("sq_bossbattle_knight03x2", sq_bossbattle_knight03x2, false)
                cw_68.give_up("sq_bossbattle_hive03", sq_bossbattle_hive03, true)
                cw_69.give_up("sq_bossbattle_exploder3", sq_bossbattle_exploder3, false)
                cw_70.give_up("sq_bossbattle_melee3", sq_bossbattle_melee3, false)
                cw_71.give_up("sq_bossbattle_boomer3", sq_bossbattle_boomer3, true)
                cw_72.give_up("sq_bossbattle_boomer4", sq_bossbattle_boomer4, true)
                cw_73.give_up("sq_bossbattle_boomer4_major", sq_bossbattle_boomer4_major, true)
                cw_74.give_up("sq_bossbattle_wizard1_major", sq_bossbattle_wizard1_major, true)
                cw_75.give_up("sq_acolytes2", sq_acolytes2, true)
                cw_76.give_up("sq_boss_add_wave2", sq_boss_add_wave2, true)
                cw_77.give_up("sq_boss_add_wave2_1", sq_boss_add_wave2_1, true)
                cw_78.give_up("sq_boss_add_wave2_2", sq_boss_add_wave2_2, true)
                cw_79.give_up("sq_boss_add_wave2_3", sq_boss_add_wave2_3, true)
                cw_80.give_up("sq_boss_add_wave2_4", sq_boss_add_wave2_4, true)
                cw_81.give_up("sq_boss_add_wave2_5", sq_boss_add_wave2_5, true)
                cw_82.give_up("sq_boss_add_wave2_6", sq_boss_add_wave2_6, true)
                cw_83.give_up("sq_boss_add_wave2_7", sq_boss_add_wave2_7, true)
                cw_84.give_up("sq_boss_add_wave2_8", sq_boss_add_wave2_8, true)
                cw_85.give_up("sq_boss_add_wave2_9", sq_boss_add_wave2_9, true)
                cw_86.give_up("sq_boss_add_wave2_10", sq_boss_add_wave2_10, true)
                cw_87.give_up("sq_boss_add_wave2_11", sq_boss_add_wave2_11, true)
                cw_88.give_up("sq_boss_add_wave2_12", sq_boss_add_wave2_12, true)
                cw_89.give_up("sq_boss_add_wave2_13", sq_boss_add_wave2_13, true)
                cw_90.give_up("sq_boss_add_wave2_14", sq_boss_add_wave2_14, true)
                cw_91.give_up("sq_boss_anchor_wave2", sq_boss_anchor_wave2, true)
                cw_92.give_up("sq_boss_anchor_wave2_1", sq_boss_anchor_wave2_1, true)
                cw_93.give_up("sq_boss_anchor_wave2_2", sq_boss_anchor_wave2_2, true)
                cw_94.give_up("sq_bossbattle_knight04", sq_bossbattle_knight04, true)
                cw_95.give_up("sq_bossbattle_knight04x2", sq_bossbattle_knight04x2, false)
                cw_96.give_up("sq_bossbattle_hive04", sq_bossbattle_hive04, true)
                cw_97.give_up("sq_bossbattle_exploder4", sq_bossbattle_exploder4, false)
                cw_98.give_up("sq_bossbattle_boomer5", sq_bossbattle_boomer5, true)
                cw_99.give_up("sq_bossbattle_boomer5_major", sq_bossbattle_boomer5_major, true)
                cw_100.give_up("sq_bossbattle_wizard2", sq_bossbattle_wizard2, true)
                cw_101.give_up("sq_acolytes3", sq_acolytes3, true)
                cw_102.give_up("sq_boss_thrall", sq_boss_thrall, true)
                cw_103.give_up("sq_boss_thrall_1", sq_boss_thrall_1, true)
                cw_104.give_up("sq_boss_thrall_2", sq_boss_thrall_2, true)
                cw_105.give_up("sq_boss_thrall_3", sq_boss_thrall_3, true)
                cw_106.give_up("sq_boss_thrall_4", sq_boss_thrall_4, true)
                cw_107.give_up("sq_boss_thrall_5", sq_boss_thrall_5, true)
                cw_108.give_up("sq_boss_thrall_6", sq_boss_thrall_6, true)
                cw_109.give_up("sq_boss_thrall_7", sq_boss_thrall_7, true)
                cw_110.give_up("sq_boss_thrall_8", sq_boss_thrall_8, true)
                cw_111.give_up("sq_boss_thrall_9", sq_boss_thrall_9, true)
                cw_112.give_up("sq_boss_thrall_10", sq_boss_thrall_10, true)
                cw_113.give_up("sq_boss_expl_thrall", sq_boss_expl_thrall, true)
                cw_114.give_up("sq_boss_expl_thrall_1", sq_boss_expl_thrall_1, true)
                cw_115.give_up("sq_boss_expl_thrall_2", sq_boss_expl_thrall_2, true)
                cw_116.give_up("sq_boss_expl_thrall_3", sq_boss_expl_thrall_3, true)
                cw_117.give_up("sq_boss_expl_thrall_4", sq_boss_expl_thrall_4, true)
                cw_118.give_up("sq_boss_expl_thrall_5", sq_boss_expl_thrall_5, true)
                cw_119.give_up("sq_boss_expl_thrall_6", sq_boss_expl_thrall_6, true)
                cw_120.give_up("sq_boss_expl_thrall_7", sq_boss_expl_thrall_7, true)
                cw_121.give_up("sq_boss_expl_thrall_8", sq_boss_expl_thrall_8, true)
                cw_122.give_up("sq_boss_expl_thrall_9", sq_boss_expl_thrall_9, true)
                cw_123.give_up("sq_boss_expl_thrall_10", sq_boss_expl_thrall_10, true)
                cw_124.give_up("sq_bossbattle_boomer6", sq_bossbattle_boomer6, true)
                cw_125.give_up("sq_bossbattle_boomer7", sq_bossbattle_boomer7, true)
                cw_126.give_up("sq_bossbattle_wizard2_major", sq_bossbattle_wizard2_major, true)
                cw_127.give_up("sq_boss_add_wave3[0]", sq_boss_add_wave3[0], true)
                cw_128.give_up("sq_boss_add_wave3[1]", sq_boss_add_wave3[1], true)
                cw_129.give_up("sq_boss_add_wave3[2]", sq_boss_add_wave3[2], true)
                cw_130.give_up("sq_boss_add_wave3[3]", sq_boss_add_wave3[3], true)
                cw_131.give_up("sq_boss_add_wave3[4]", sq_boss_add_wave3[4], true)
                cw_132.give_up("sq_boss_add_wave3[5]", sq_boss_add_wave3[5], true)
                cw_133.give_up("sq_boss_anchor_wave3[0]", sq_boss_anchor_wave3[0], true)
                cw_134.give_up("sq_boss_anchor_wave3[1]", sq_boss_anchor_wave3[1], true)
                cw_135.give_up("sq_boss_anchor_wave3[2]", sq_boss_anchor_wave3[2], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_hill_fallen_ledge:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hill_fallen_initial[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hill_fallen_hall_ambush[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hill_fallen_hall_ambush[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hill_fallen_hall_ambush[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hill_fallen_hall_ambush[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hill_fallen_ogre:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hill_fallen_ogre_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hill_fallen_skirmish[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hill_fallen_skirmish[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hill_fallen_hive[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hill_fallen_hive[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hillside_hive01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hillside_thrall01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hillside_thrall02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hillside_thrall03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hillside_thrall04:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hillside_thrall05:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hillside_thrall06:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hillside_boomer01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hillside_reinforce:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_knight01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_hive01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_boomer1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_boomer1_major:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_wizard1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave1_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave1_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave1_3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave1_4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave1_5:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave1_6:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave1_7:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave1_8:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave1_9:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_anchor_wave1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_anchor_wave1_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_anchor_wave1_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_anchor_wave1_3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_anchor_wave1_4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_knight02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_hive02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_boomer2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_acolytes1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_knight03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_hive03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_boomer3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_boomer4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_boomer4_major:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_wizard1_major:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_acolytes2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave2_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave2_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave2_3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave2_4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave2_5:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave2_6:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave2_7:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave2_8:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave2_9:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave2_10:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave2_11:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave2_12:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave2_13:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave2_14:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_anchor_wave2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_anchor_wave2_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_anchor_wave2_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_knight04:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_hive04:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_boomer5:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_boomer5_major:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_wizard2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_acolytes3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_thrall:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_thrall_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_thrall_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_thrall_3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_thrall_4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_thrall_5:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_thrall_6:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_thrall_7:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_thrall_8:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_thrall_9:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_thrall_10:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_expl_thrall:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_expl_thrall_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_expl_thrall_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_expl_thrall_3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_expl_thrall_4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_expl_thrall_5:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_expl_thrall_6:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_expl_thrall_7:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_expl_thrall_8:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_expl_thrall_9:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_expl_thrall_10:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_boomer6:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_boomer7:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_wizard2_major:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave3[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave3[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave3[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave3[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave3[4]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_add_wave3[5]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_anchor_wave3[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_anchor_wave3[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_anchor_wave3[2]:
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
    if sq == sq_ground_hive01:
        return cw_0.still_for()
    if sq == sq_ground_hive02:
        return cw_1.still_for()
    if sq == sq_ground_hive03:
        return cw_2.still_for()
    if sq == sq_ground_reinforce:
        return cw_3.still_for()
    if sq == sq_hill_fallen_ledge:
        return cw_4.still_for()
    if sq == sq_hill_fallen_initial[0]:
        return cw_5.still_for()
    if sq == sq_hill_fallen_initial[1]:
        return cw_6.still_for()
    if sq == sq_hill_fallen_initial[2]:
        return cw_7.still_for()
    if sq == sq_hill_fallen_initial[3]:
        return cw_8.still_for()
    if sq == sq_hill_fallen_hall_ambush[0]:
        return cw_9.still_for()
    if sq == sq_hill_fallen_hall_ambush[1]:
        return cw_10.still_for()
    if sq == sq_hill_fallen_hall_ambush[2]:
        return cw_11.still_for()
    if sq == sq_hill_fallen_hall_ambush[3]:
        return cw_12.still_for()
    if sq == sq_hill_fallen_ogre:
        return cw_13.still_for()
    if sq == sq_hill_fallen_ogre_1:
        return cw_14.still_for()
    if sq == sq_hill_fallen_skirmish[0]:
        return cw_15.still_for()
    if sq == sq_hill_fallen_skirmish[1]:
        return cw_16.still_for()
    if sq == sq_hill_fallen_skirmish[2]:
        return cw_17.still_for()
    if sq == sq_hill_fallen_skirmish[3]:
        return cw_18.still_for()
    if sq == sq_hill_fallen_hive[0]:
        return cw_19.still_for()
    if sq == sq_hill_fallen_hive[1]:
        return cw_20.still_for()
    if sq == sq_hillside_hive01:
        return cw_22.still_for()
    if sq == sq_hillside_hive02:
        return cw_23.still_for()
    if sq == sq_hillside_hive03:
        return cw_24.still_for()
    if sq == sq_hillside_hive04:
        return cw_25.still_for()
    if sq == sq_hillside_thrall01:
        return cw_26.still_for()
    if sq == sq_hillside_thrall02:
        return cw_27.still_for()
    if sq == sq_hillside_thrall03:
        return cw_28.still_for()
    if sq == sq_hillside_cleavers:
        return cw_29.still_for()
    if sq == sq_hillside_wizards:
        return cw_30.still_for()
    if sq == sq_hillside_thrall04:
        return cw_31.still_for()
    if sq == sq_hillside_thrall05:
        return cw_32.still_for()
    if sq == sq_hillside_thrall06:
        return cw_33.still_for()
    if sq == sq_hillside_boomer01:
        return cw_34.still_for()
    if sq == sq_hillside_reinforce:
        return cw_35.still_for()
    if sq == sq_bossbattle_knight01:
        return cw_36.still_for()
    if sq == sq_bossbattle_knight01x2:
        return cw_37.still_for()
    if sq == sq_bossbattle_hive01:
        return cw_38.still_for()
    if sq == sq_bossbattle_exploder1:
        return cw_39.still_for()
    if sq == sq_bossbattle_melee1:
        return cw_40.still_for()
    if sq == sq_bossbattle_boomer1:
        return cw_41.still_for()
    if sq == sq_bossbattle_boomer1_major:
        return cw_42.still_for()
    if sq == sq_bossbattle_wizard1:
        return cw_43.still_for()
    if sq == sq_boss_add_wave1:
        return cw_44.still_for()
    if sq == sq_boss_add_wave1_1:
        return cw_45.still_for()
    if sq == sq_boss_add_wave1_2:
        return cw_46.still_for()
    if sq == sq_boss_add_wave1_3:
        return cw_47.still_for()
    if sq == sq_boss_add_wave1_4:
        return cw_48.still_for()
    if sq == sq_boss_add_wave1_5:
        return cw_49.still_for()
    if sq == sq_boss_add_wave1_6:
        return cw_50.still_for()
    if sq == sq_boss_add_wave1_7:
        return cw_51.still_for()
    if sq == sq_boss_add_wave1_8:
        return cw_52.still_for()
    if sq == sq_boss_add_wave1_9:
        return cw_53.still_for()
    if sq == sq_boss_anchor_wave1:
        return cw_54.still_for()
    if sq == sq_boss_anchor_wave1_1:
        return cw_55.still_for()
    if sq == sq_boss_anchor_wave1_2:
        return cw_56.still_for()
    if sq == sq_boss_anchor_wave1_3:
        return cw_57.still_for()
    if sq == sq_boss_anchor_wave1_4:
        return cw_58.still_for()
    if sq == sq_bossbattle_knight02:
        return cw_59.still_for()
    if sq == sq_bossbattle_knight02x2:
        return cw_60.still_for()
    if sq == sq_bossbattle_hive02:
        return cw_61.still_for()
    if sq == sq_bossbattle_exploder2:
        return cw_62.still_for()
    if sq == sq_bossbattle_melee2:
        return cw_63.still_for()
    if sq == sq_bossbattle_boomer2:
        return cw_64.still_for()
    if sq == sq_acolytes1:
        return cw_65.still_for()
    if sq == sq_bossbattle_knight03:
        return cw_66.still_for()
    if sq == sq_bossbattle_knight03x2:
        return cw_67.still_for()
    if sq == sq_bossbattle_hive03:
        return cw_68.still_for()
    if sq == sq_bossbattle_exploder3:
        return cw_69.still_for()
    if sq == sq_bossbattle_melee3:
        return cw_70.still_for()
    if sq == sq_bossbattle_boomer3:
        return cw_71.still_for()
    if sq == sq_bossbattle_boomer4:
        return cw_72.still_for()
    if sq == sq_bossbattle_boomer4_major:
        return cw_73.still_for()
    if sq == sq_bossbattle_wizard1_major:
        return cw_74.still_for()
    if sq == sq_acolytes2:
        return cw_75.still_for()
    if sq == sq_boss_add_wave2:
        return cw_76.still_for()
    if sq == sq_boss_add_wave2_1:
        return cw_77.still_for()
    if sq == sq_boss_add_wave2_2:
        return cw_78.still_for()
    if sq == sq_boss_add_wave2_3:
        return cw_79.still_for()
    if sq == sq_boss_add_wave2_4:
        return cw_80.still_for()
    if sq == sq_boss_add_wave2_5:
        return cw_81.still_for()
    if sq == sq_boss_add_wave2_6:
        return cw_82.still_for()
    if sq == sq_boss_add_wave2_7:
        return cw_83.still_for()
    if sq == sq_boss_add_wave2_8:
        return cw_84.still_for()
    if sq == sq_boss_add_wave2_9:
        return cw_85.still_for()
    if sq == sq_boss_add_wave2_10:
        return cw_86.still_for()
    if sq == sq_boss_add_wave2_11:
        return cw_87.still_for()
    if sq == sq_boss_add_wave2_12:
        return cw_88.still_for()
    if sq == sq_boss_add_wave2_13:
        return cw_89.still_for()
    if sq == sq_boss_add_wave2_14:
        return cw_90.still_for()
    if sq == sq_boss_anchor_wave2:
        return cw_91.still_for()
    if sq == sq_boss_anchor_wave2_1:
        return cw_92.still_for()
    if sq == sq_boss_anchor_wave2_2:
        return cw_93.still_for()
    if sq == sq_bossbattle_knight04:
        return cw_94.still_for()
    if sq == sq_bossbattle_knight04x2:
        return cw_95.still_for()
    if sq == sq_bossbattle_hive04:
        return cw_96.still_for()
    if sq == sq_bossbattle_exploder4:
        return cw_97.still_for()
    if sq == sq_bossbattle_boomer5:
        return cw_98.still_for()
    if sq == sq_bossbattle_boomer5_major:
        return cw_99.still_for()
    if sq == sq_bossbattle_wizard2:
        return cw_100.still_for()
    if sq == sq_acolytes3:
        return cw_101.still_for()
    if sq == sq_boss_thrall:
        return cw_102.still_for()
    if sq == sq_boss_thrall_1:
        return cw_103.still_for()
    if sq == sq_boss_thrall_2:
        return cw_104.still_for()
    if sq == sq_boss_thrall_3:
        return cw_105.still_for()
    if sq == sq_boss_thrall_4:
        return cw_106.still_for()
    if sq == sq_boss_thrall_5:
        return cw_107.still_for()
    if sq == sq_boss_thrall_6:
        return cw_108.still_for()
    if sq == sq_boss_thrall_7:
        return cw_109.still_for()
    if sq == sq_boss_thrall_8:
        return cw_110.still_for()
    if sq == sq_boss_thrall_9:
        return cw_111.still_for()
    if sq == sq_boss_thrall_10:
        return cw_112.still_for()
    if sq == sq_boss_expl_thrall:
        return cw_113.still_for()
    if sq == sq_boss_expl_thrall_1:
        return cw_114.still_for()
    if sq == sq_boss_expl_thrall_2:
        return cw_115.still_for()
    if sq == sq_boss_expl_thrall_3:
        return cw_116.still_for()
    if sq == sq_boss_expl_thrall_4:
        return cw_117.still_for()
    if sq == sq_boss_expl_thrall_5:
        return cw_118.still_for()
    if sq == sq_boss_expl_thrall_6:
        return cw_119.still_for()
    if sq == sq_boss_expl_thrall_7:
        return cw_120.still_for()
    if sq == sq_boss_expl_thrall_8:
        return cw_121.still_for()
    if sq == sq_boss_expl_thrall_9:
        return cw_122.still_for()
    if sq == sq_boss_expl_thrall_10:
        return cw_123.still_for()
    if sq == sq_bossbattle_boomer6:
        return cw_124.still_for()
    if sq == sq_bossbattle_boomer7:
        return cw_125.still_for()
    if sq == sq_bossbattle_wizard2_major:
        return cw_126.still_for()
    if sq == sq_boss_add_wave3[0]:
        return cw_127.still_for()
    if sq == sq_boss_add_wave3[1]:
        return cw_128.still_for()
    if sq == sq_boss_add_wave3[2]:
        return cw_129.still_for()
    if sq == sq_boss_add_wave3[3]:
        return cw_130.still_for()
    if sq == sq_boss_add_wave3[4]:
        return cw_131.still_for()
    if sq == sq_boss_add_wave3[5]:
        return cw_132.still_for()
    if sq == sq_boss_anchor_wave3[0]:
        return cw_133.still_for()
    if sq == sq_boss_anchor_wave3[1]:
        return cw_134.still_for()
    if sq == sq_boss_anchor_wave3[2]:
        return cw_135.still_for()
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
    pf_strike_ghost02.arm()

def console_used():
    return pf_strike_ghost02.used()

def disarm_console():
    pf_strike_ghost02.disarm()

def begin_ground():
    sc_ground.wake()

script sc_ground():
    fight([sq_ground_hive01], [])
    fight([sq_ground_hive02, sq_ground_hive03], [])
    fight([sq_ground_reinforce], [])

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_ground_hive01.area_entered()

def begin_hillside():
    sc_hillside.wake()

# The Fallen of the hill at their volumes; the Hive of the hillside at the attack volumes in the order
# of their names (ours).
script sc_hillside():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. reset() forgets an earlier fire and
    # the party that has passed is not reported again: arm only what has not fired.
    if not pt_fallen_hill_spawn.is_triggered():
        pt_fallen_hill_spawn.reset()
    if not pt_fallen_hill_start_skirmish.is_triggered():
        pt_fallen_hill_start_skirmish.reset()
    if not pt_fallen_hill_skiff_drop.is_triggered():
        pt_fallen_hill_skiff_drop.reset()
    if not pt_spawn_boss_attack01.is_triggered():
        pt_spawn_boss_attack01.reset()
    if not pt_hill01.is_triggered():
        pt_hill01.reset()
    if not pt_spawn_boss_attack02.is_triggered():
        pt_spawn_boss_attack02.reset()
    if not pt_final_hillside.is_triggered():
        pt_final_hillside.reset()
    sleep_until(pt_fallen_hill_spawn.is_triggered())
    fight([sq_hill_fallen_ledge], [sq_hill_fallen_initial, sq_hill_fallen_hall_ambush])
    sleep_until(pt_fallen_hill_start_skirmish.is_triggered())
    fight([sq_hill_fallen_ogre, sq_hill_fallen_ogre_1], [sq_hill_fallen_skirmish, sq_hill_fallen_hive])
    sleep_until(pt_fallen_hill_skiff_drop.is_triggered())
    fight([sq_hill_fallen_skiff], [])
    sleep_until(pt_spawn_boss_attack01.is_triggered())
    fight([sq_hillside_hive01, sq_hillside_hive02], [])
    sleep_until(pt_hill01.is_triggered())
    fight([sq_hillside_hive03, sq_hillside_hive04, sq_hillside_thrall01, sq_hillside_thrall02, sq_hillside_thrall03, sq_hillside_cleavers], [])
    sleep_until(pt_spawn_boss_attack02.is_triggered())
    fight([sq_hillside_wizards, sq_hillside_thrall04, sq_hillside_thrall05, sq_hillside_thrall06, sq_hillside_boomer01, sq_hillside_reinforce], [])
    sleep_until(pt_final_hillside.is_triggered())
    hillside_done = true

def hillside_cleared():
    return hillside_done

def begin_boss():
    sc_boss.wake()

# The witch first, then the five doppelgangers in rounds, each with the squads that come with it, then
# the last boss.
script sc_boss():
    place_squads([sq_bossbattle_boss01], [])
    wait_fall(sq_bossbattle_boss01__wizard01)
    # round 1: the doppelganger sq_bossbattle_boss02 with its squads
    place_squads([sq_bossbattle_knight01, sq_bossbattle_knight01x2, sq_bossbattle_hive01, sq_bossbattle_exploder1, sq_bossbattle_melee1, sq_bossbattle_boomer1, sq_bossbattle_boomer1_major, sq_bossbattle_wizard1, sq_boss_add_wave1, sq_boss_add_wave1_1, sq_boss_add_wave1_2, sq_boss_add_wave1_3, sq_boss_add_wave1_4, sq_boss_add_wave1_5, sq_boss_add_wave1_6, sq_boss_add_wave1_7, sq_boss_add_wave1_8, sq_boss_add_wave1_9, sq_boss_anchor_wave1, sq_boss_anchor_wave1_1, sq_boss_anchor_wave1_2, sq_boss_anchor_wave1_3, sq_boss_anchor_wave1_4], [])
    place_squads([sq_bossbattle_boss02], [])
    wait_fall(sq_bossbattle_boss02__doppleganger)
    sleep_until(squads_dead([sq_bossbattle_knight01, sq_bossbattle_knight01x2, sq_bossbattle_hive01, sq_bossbattle_exploder1, sq_bossbattle_melee1, sq_bossbattle_boomer1, sq_bossbattle_boomer1_major, sq_bossbattle_wizard1, sq_boss_add_wave1, sq_boss_add_wave1_1, sq_boss_add_wave1_2, sq_boss_add_wave1_3, sq_boss_add_wave1_4, sq_boss_add_wave1_5, sq_boss_add_wave1_6, sq_boss_add_wave1_7, sq_boss_add_wave1_8, sq_boss_add_wave1_9, sq_boss_anchor_wave1, sq_boss_anchor_wave1_1, sq_boss_anchor_wave1_2, sq_boss_anchor_wave1_3, sq_boss_anchor_wave1_4], []))
    # round 2: the doppelganger sq_bossbattle_boss03 with its squads
    place_squads([sq_bossbattle_knight02, sq_bossbattle_knight02x2, sq_bossbattle_hive02, sq_bossbattle_exploder2, sq_bossbattle_melee2, sq_bossbattle_boomer2, sq_acolytes1], [])
    place_squads([sq_bossbattle_boss03], [])
    wait_fall(sq_bossbattle_boss03__doppleganger)
    sleep_until(squads_dead([sq_bossbattle_knight02, sq_bossbattle_knight02x2, sq_bossbattle_hive02, sq_bossbattle_exploder2, sq_bossbattle_melee2, sq_bossbattle_boomer2, sq_acolytes1], []))
    # round 3: the doppelganger sq_bossbattle_boss04 with its squads
    place_squads([sq_bossbattle_knight03, sq_bossbattle_knight03x2, sq_bossbattle_hive03, sq_bossbattle_exploder3, sq_bossbattle_melee3, sq_bossbattle_boomer3, sq_bossbattle_boomer4, sq_bossbattle_boomer4_major, sq_bossbattle_wizard1_major, sq_acolytes2, sq_boss_add_wave2, sq_boss_add_wave2_1, sq_boss_add_wave2_2, sq_boss_add_wave2_3, sq_boss_add_wave2_4, sq_boss_add_wave2_5, sq_boss_add_wave2_6, sq_boss_add_wave2_7, sq_boss_add_wave2_8, sq_boss_add_wave2_9, sq_boss_add_wave2_10, sq_boss_add_wave2_11, sq_boss_add_wave2_12, sq_boss_add_wave2_13, sq_boss_add_wave2_14, sq_boss_anchor_wave2, sq_boss_anchor_wave2_1, sq_boss_anchor_wave2_2], [])
    place_squads([sq_bossbattle_boss04], [])
    wait_fall(sq_bossbattle_boss04__doppleganger)
    sleep_until(squads_dead([sq_bossbattle_knight03, sq_bossbattle_knight03x2, sq_bossbattle_hive03, sq_bossbattle_exploder3, sq_bossbattle_melee3, sq_bossbattle_boomer3, sq_bossbattle_boomer4, sq_bossbattle_boomer4_major, sq_bossbattle_wizard1_major, sq_acolytes2, sq_boss_add_wave2, sq_boss_add_wave2_1, sq_boss_add_wave2_2, sq_boss_add_wave2_3, sq_boss_add_wave2_4, sq_boss_add_wave2_5, sq_boss_add_wave2_6, sq_boss_add_wave2_7, sq_boss_add_wave2_8, sq_boss_add_wave2_9, sq_boss_add_wave2_10, sq_boss_add_wave2_11, sq_boss_add_wave2_12, sq_boss_add_wave2_13, sq_boss_add_wave2_14, sq_boss_anchor_wave2, sq_boss_anchor_wave2_1, sq_boss_anchor_wave2_2], []))
    # round 4: the doppelganger sq_bossbattle_boss05 with its squads
    place_squads([sq_bossbattle_knight04, sq_bossbattle_knight04x2, sq_bossbattle_hive04, sq_bossbattle_exploder4, sq_bossbattle_boomer5, sq_bossbattle_boomer5_major, sq_bossbattle_wizard2, sq_acolytes3, sq_boss_thrall, sq_boss_thrall_1, sq_boss_thrall_2, sq_boss_thrall_3, sq_boss_thrall_4, sq_boss_thrall_5, sq_boss_thrall_6, sq_boss_thrall_7, sq_boss_thrall_8, sq_boss_thrall_9, sq_boss_thrall_10, sq_boss_expl_thrall, sq_boss_expl_thrall_1, sq_boss_expl_thrall_2, sq_boss_expl_thrall_3, sq_boss_expl_thrall_4, sq_boss_expl_thrall_5, sq_boss_expl_thrall_6, sq_boss_expl_thrall_7, sq_boss_expl_thrall_8, sq_boss_expl_thrall_9, sq_boss_expl_thrall_10], [])
    place_squads([sq_bossbattle_boss05], [])
    wait_fall(sq_bossbattle_boss05__doppleganger)
    sleep_until(squads_dead([sq_bossbattle_knight04, sq_bossbattle_knight04x2, sq_bossbattle_hive04, sq_bossbattle_exploder4, sq_bossbattle_boomer5, sq_bossbattle_boomer5_major, sq_bossbattle_wizard2, sq_acolytes3, sq_boss_thrall, sq_boss_thrall_1, sq_boss_thrall_2, sq_boss_thrall_3, sq_boss_thrall_4, sq_boss_thrall_5, sq_boss_thrall_6, sq_boss_thrall_7, sq_boss_thrall_8, sq_boss_thrall_9, sq_boss_thrall_10, sq_boss_expl_thrall, sq_boss_expl_thrall_1, sq_boss_expl_thrall_2, sq_boss_expl_thrall_3, sq_boss_expl_thrall_4, sq_boss_expl_thrall_5, sq_boss_expl_thrall_6, sq_boss_expl_thrall_7, sq_boss_expl_thrall_8, sq_boss_expl_thrall_9, sq_boss_expl_thrall_10], []))
    # round 5: the doppelganger sq_bossbattle_boss06 with its squads
    place_squads([sq_bossbattle_boomer6, sq_bossbattle_boomer7, sq_bossbattle_wizard2_major], [sq_boss_add_wave3, sq_boss_anchor_wave3])
    place_squads([sq_bossbattle_boss06], [])
    wait_fall(sq_bossbattle_boss06__doppleganger)
    sleep_until(squads_dead([sq_bossbattle_boomer6, sq_bossbattle_boomer7, sq_bossbattle_wizard2_major], [sq_boss_add_wave3, sq_boss_anchor_wave3]))
    place_squads([sq_finalboss], [])
    wait_fall(sq_finalboss__boss)
    boss_done = true

def boss_dead():
    return boss_done

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_ground_hive01.area_passed()

# objects of the area: the rows are the content's, the step they are placed in is ours
def place_area_7():
    pf_siva_tendril_cloud[0].o_siva_tendril_cloud.create()
    pf_siva_tendril_cloud[1].o_siva_tendril_cloud.create()
    pf_siva_tendril_cloud[2].o_siva_tendril_cloud.create()
    pf_siva_tendril_cloud[3].o_siva_tendril_cloud.create()
    pf_siva_tendril_cloud[4].o_siva_tendril_cloud.create()
    pf_siva_tendril_cloud[5].o_siva_tendril_cloud.create()
    pf_siva_tendril_cloud[6].o_siva_tendril_cloud.create()
