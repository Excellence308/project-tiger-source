# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\cosmo_portal_2\cosmo_portal_2\enc_dome_hive_portal2.es
#
# The Hive dome: the encounter of phase05 and phase06, in the bundle
# enc_dome_hive_portal2 (slice set 80). Ground Hive (three squads and their
# reinforcements), the hillside (Hive, wizards, six exploder thralls, a boomer,
# cleavers), the witch (sq_bossbattle_boss01, her member wizard01) with five
# doppelgangers (boss02 to boss06) and the squads that come with each round,
# and the last boss (sq_finalboss). Authored from the row names (a wizard
# member and members named doppleganger). Our arrangement: which squads
# come with which round, and the order. Not written: the flame sequences and
# their nav points (the rows name twenty-seven), the fog horn and laugh cues,
# the reinforcement timer, the Ghost prefab, the squad groups (the rows list no
# children), the AI objectives but the rounds' (obj_witch_battle), the firing
# areas. The witch leaves at half health at her first appearance (ours).

@activity_bundle("enc_dome_hive_portal2")
cosmo_portal_2_interact pf_strike_ghost02
bool boss_done = false
bool hillside_done = false
trigger_volume tv_spawn_boss_init
player_trigger pt_spawn_boss_init bind(tv_spawn_boss_init)
trigger_volume tv_boss_fight
player_trigger pt_boss_fight bind(tv_boss_fight)
squad sq_ground_hive01
squad sq_ground_hive02
squad sq_ground_hive03
squad sq_ground_reinforce
trigger_volume tv_spawn_boss_attack01
player_trigger pt_spawn_boss_attack01 bind(tv_spawn_boss_attack01)
squad sq_hillside_hive01
squad sq_hillside_hive02
trigger_volume tv_hill01
player_trigger pt_hill01 bind(tv_hill01)
squad sq_hillside_hive03
squad sq_hillside_hive04
squad sq_hillside_thrall01
squad sq_hillside_thrall02
squad sq_hillside_thrall03
squad sq_hillside_cleavers
trigger_volume tv_spawn_boss_attack02
player_trigger pt_spawn_boss_attack02 bind(tv_spawn_boss_attack02)
squad sq_hillside_wizards
squad sq_hillside_thrall04
squad sq_hillside_thrall05
squad sq_hillside_thrall06
squad sq_hillside_boomer01
squad sq_hillside_reinforce
trigger_volume tv_final_hillside
player_trigger pt_final_hillside bind(tv_final_hillside)
squad sq_bossbattle_knight01
squad sq_bossbattle_knight01x2
squad sq_bossbattle_hive01
squad sq_bossbattle_exploder1
squad sq_bossbattle_melee1
squad sq_bossbattle_boomer1
squad sq_bossbattle_boomer1_major
squad sq_bossbattle_wizard1
squad sq_bossbattle_knight02
squad sq_bossbattle_knight02x2
squad sq_bossbattle_hive02
squad sq_bossbattle_exploder2
squad sq_bossbattle_melee2
squad sq_bossbattle_boomer2
squad sq_acolytes1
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
squad sq_bossbattle_knight04
squad sq_bossbattle_knight04x2
squad sq_bossbattle_hive04
squad sq_bossbattle_exploder4
squad sq_bossbattle_boomer5
squad sq_bossbattle_boomer5_major
squad sq_bossbattle_wizard2
squad sq_acolytes3
squad sq_bossbattle_boomer6
squad sq_bossbattle_boomer7
squad sq_bossbattle_wizard2_major
squad_member sq_bossbattle_boss02__doppleganger
squad_member sq_bossbattle_boss03__doppleganger
squad_member sq_bossbattle_boss04__doppleganger
squad_member sq_bossbattle_boss05__doppleganger
squad_member sq_bossbattle_boss06__doppleganger
sequence seq_wizard_laugh
squad sq_bossbattle_boss01
objective obj_witch_battle
squad_member sq_bossbattle_boss01__wizard01
squad sq_finalboss
squad_member sq_finalboss__boss
squad sq_bossbattle_boss02
squad sq_bossbattle_boss03
squad sq_bossbattle_boss04
squad sq_bossbattle_boss05
squad sq_bossbattle_boss06
cosmo_portal_2_squadwait cw_0
cosmo_portal_2_squadwait cw_1
cosmo_portal_2_squadwait cw_2
cosmo_portal_2_squadwait cw_3
cosmo_portal_2_squadwait cw_4
cosmo_portal_2_squadwait cw_5
cosmo_portal_2_squadwait cw_6
cosmo_portal_2_squadwait cw_7
cosmo_portal_2_squadwait cw_8
cosmo_portal_2_squadwait cw_9
cosmo_portal_2_squadwait cw_10
cosmo_portal_2_squadwait cw_11
cosmo_portal_2_squadwait cw_12
cosmo_portal_2_squadwait cw_13
cosmo_portal_2_squadwait cw_14
cosmo_portal_2_squadwait cw_15
cosmo_portal_2_squadwait cw_16
cosmo_portal_2_squadwait cw_17
cosmo_portal_2_squadwait cw_18
cosmo_portal_2_squadwait cw_19
cosmo_portal_2_squadwait cw_20
cosmo_portal_2_squadwait cw_21
cosmo_portal_2_squadwait cw_22
cosmo_portal_2_squadwait cw_23
cosmo_portal_2_squadwait cw_24
cosmo_portal_2_squadwait cw_25
cosmo_portal_2_squadwait cw_26
cosmo_portal_2_squadwait cw_27
cosmo_portal_2_squadwait cw_28
cosmo_portal_2_squadwait cw_29
cosmo_portal_2_squadwait cw_30
cosmo_portal_2_squadwait cw_31
cosmo_portal_2_squadwait cw_32
cosmo_portal_2_squadwait cw_33
cosmo_portal_2_squadwait cw_34
cosmo_portal_2_squadwait cw_35
cosmo_portal_2_squadwait cw_36
cosmo_portal_2_squadwait cw_37
cosmo_portal_2_squadwait cw_38
cosmo_portal_2_squadwait cw_39
cosmo_portal_2_squadwait cw_42
cosmo_portal_2_squadwait cw_43
cosmo_portal_2_squadwait cw_44
cosmo_portal_2_squadwait cw_45
cosmo_portal_2_squadwait cw_47
cosmo_portal_2_squadwait cw_48
cosmo_portal_2_squadwait cw_49
cosmo_portal_2_squadwait cw_50
cosmo_portal_2_squadwait cw_51
cosmo_portal_2_squadwait cw_52
cosmo_portal_2_squadwait cw_53

# The wait on a squad (ours, see cosmo_portal_2_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
object o_device_control_invisible
# Ours: the next group comes when 2 or fewer of this one are left (see tools/strike-gen/waves.mjs). A squad counts once reported.
trigger_volume sv_strike_boss
trigger_group tg_strike_boss bind(sv_strike_boss)
encounter_handle bundle_63a7c9c8  # recorded sequences

# his entrance, as a recording of the original orders it
command_script cs_entrance_wizard01():
    scripted_sequence("0xC1D2964B")
def squads_low(squads, groups, n):
    ok = true
    left = 0
    for sq in squads:
        if not squad_gone(sq):
            if not sq.was_reported_alive():
                ok = false
            left = left + sq.alive_count()
    for group in groups:
        for sq in group:
            if not squad_gone(sq):
                if not sq.was_reported_alive():
                    ok = false
                left = left + sq.alive_count()
    return ok and left <= n

def carry_mark(sq):
    if sq == sq_ground_hive01:
        cw_0.mark()
    if sq == sq_ground_hive02:
        cw_1.mark()
    if sq == sq_ground_hive03:
        cw_2.mark()
    if sq == sq_ground_reinforce:
        cw_3.mark()
    if sq == sq_hillside_hive01:
        cw_4.mark()
    if sq == sq_hillside_hive02:
        cw_5.mark()
    if sq == sq_hillside_hive03:
        cw_6.mark()
    if sq == sq_hillside_hive04:
        cw_7.mark()
    if sq == sq_hillside_thrall01:
        cw_8.mark()
    if sq == sq_hillside_thrall02:
        cw_9.mark()
    if sq == sq_hillside_thrall03:
        cw_10.mark()
    if sq == sq_hillside_cleavers:
        cw_11.mark()
    if sq == sq_hillside_wizards:
        cw_12.mark()
    if sq == sq_hillside_thrall04:
        cw_13.mark()
    if sq == sq_hillside_thrall05:
        cw_14.mark()
    if sq == sq_hillside_thrall06:
        cw_15.mark()
    if sq == sq_hillside_boomer01:
        cw_16.mark()
    if sq == sq_hillside_reinforce:
        cw_17.mark()
    if sq == sq_bossbattle_knight01:
        cw_18.mark()
    if sq == sq_bossbattle_knight01x2:
        cw_19.mark()
    if sq == sq_bossbattle_hive01:
        cw_20.mark()
    if sq == sq_bossbattle_exploder1:
        cw_21.mark()
    if sq == sq_bossbattle_melee1:
        cw_22.mark()
    if sq == sq_bossbattle_boomer1:
        cw_23.mark()
    if sq == sq_bossbattle_boomer1_major:
        cw_24.mark()
    if sq == sq_bossbattle_wizard1:
        cw_25.mark()
    if sq == sq_bossbattle_knight02:
        cw_26.mark()
    if sq == sq_bossbattle_knight02x2:
        cw_27.mark()
    if sq == sq_bossbattle_hive02:
        cw_28.mark()
    if sq == sq_bossbattle_exploder2:
        cw_29.mark()
    if sq == sq_bossbattle_melee2:
        cw_30.mark()
    if sq == sq_bossbattle_boomer2:
        cw_31.mark()
    if sq == sq_acolytes1:
        cw_32.mark()
    if sq == sq_bossbattle_knight03:
        cw_33.mark()
    if sq == sq_bossbattle_knight03x2:
        cw_34.mark()
    if sq == sq_bossbattle_hive03:
        cw_35.mark()
    if sq == sq_bossbattle_exploder3:
        cw_36.mark()
    if sq == sq_bossbattle_melee3:
        cw_37.mark()
    if sq == sq_bossbattle_boomer3:
        cw_38.mark()
    if sq == sq_bossbattle_boomer4:
        cw_39.mark()
    if sq == sq_acolytes2:
        cw_42.mark()
    if sq == sq_bossbattle_knight04:
        cw_43.mark()
    if sq == sq_bossbattle_knight04x2:
        cw_44.mark()
    if sq == sq_bossbattle_hive04:
        cw_45.mark()
    if sq == sq_bossbattle_boomer5:
        cw_47.mark()
    if sq == sq_bossbattle_boomer5_major:
        cw_48.mark()
    if sq == sq_bossbattle_wizard2:
        cw_49.mark()
    if sq == sq_acolytes3:
        cw_50.mark()
    if sq == sq_bossbattle_boomer6:
        cw_51.mark()
    if sq == sq_bossbattle_boomer7:
        cw_52.mark()
    if sq == sq_bossbattle_wizard2_major:
        cw_53.mark()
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
    if sq == sq_hillside_hive01:
        return cw_4.gone(sq_hillside_hive01, "sq_hillside_hive01", false, "")
    if sq == sq_hillside_hive02:
        return cw_5.gone(sq_hillside_hive02, "sq_hillside_hive02", false, "")
    if sq == sq_hillside_hive03:
        return cw_6.gone(sq_hillside_hive03, "sq_hillside_hive03", false, "")
    if sq == sq_hillside_hive04:
        return cw_7.gone(sq_hillside_hive04, "sq_hillside_hive04", false, "")
    if sq == sq_hillside_thrall01:
        return cw_8.gone(sq_hillside_thrall01, "sq_hillside_thrall01", false, "")
    if sq == sq_hillside_thrall02:
        return cw_9.gone(sq_hillside_thrall02, "sq_hillside_thrall02", false, "")
    if sq == sq_hillside_thrall03:
        return cw_10.gone(sq_hillside_thrall03, "sq_hillside_thrall03", false, "")
    if sq == sq_hillside_cleavers:
        return cw_11.gone(sq_hillside_cleavers, "sq_hillside_cleavers", false, "")
    if sq == sq_hillside_wizards:
        return cw_12.gone(sq_hillside_wizards, "sq_hillside_wizards", false, "")
    if sq == sq_hillside_thrall04:
        return cw_13.gone(sq_hillside_thrall04, "sq_hillside_thrall04", false, "")
    if sq == sq_hillside_thrall05:
        return cw_14.gone(sq_hillside_thrall05, "sq_hillside_thrall05", false, "")
    if sq == sq_hillside_thrall06:
        return cw_15.gone(sq_hillside_thrall06, "sq_hillside_thrall06", false, "")
    if sq == sq_hillside_boomer01:
        return cw_16.gone(sq_hillside_boomer01, "sq_hillside_boomer01", false, "")
    if sq == sq_hillside_reinforce:
        return cw_17.gone(sq_hillside_reinforce, "sq_hillside_reinforce", false, "")
    if sq == sq_bossbattle_knight01:
        return cw_18.gone(sq_bossbattle_knight01, "sq_bossbattle_knight01", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_knight01x2:
        return cw_19.gone(sq_bossbattle_knight01x2, "sq_bossbattle_knight01x2", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_hive01:
        return cw_20.gone(sq_bossbattle_hive01, "sq_bossbattle_hive01", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_exploder1:
        return cw_21.gone(sq_bossbattle_exploder1, "sq_bossbattle_exploder1", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_melee1:
        return cw_22.gone(sq_bossbattle_melee1, "sq_bossbattle_melee1", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_boomer1:
        return cw_23.gone(sq_bossbattle_boomer1, "sq_bossbattle_boomer1", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_boomer1_major:
        return cw_24.gone(sq_bossbattle_boomer1_major, "sq_bossbattle_boomer1_major", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_wizard1:
        return cw_25.gone(sq_bossbattle_wizard1, "sq_bossbattle_wizard1", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_knight02:
        return cw_26.gone(sq_bossbattle_knight02, "sq_bossbattle_knight02", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_knight02x2:
        return cw_27.gone(sq_bossbattle_knight02x2, "sq_bossbattle_knight02x2", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_hive02:
        return cw_28.gone(sq_bossbattle_hive02, "sq_bossbattle_hive02", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_exploder2:
        return cw_29.gone(sq_bossbattle_exploder2, "sq_bossbattle_exploder2", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_melee2:
        return cw_30.gone(sq_bossbattle_melee2, "sq_bossbattle_melee2", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_boomer2:
        return cw_31.gone(sq_bossbattle_boomer2, "sq_bossbattle_boomer2", true, "in the last fight of this world, before its end")
    if sq == sq_acolytes1:
        return cw_32.gone(sq_acolytes1, "sq_acolytes1", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_knight03:
        return cw_33.gone(sq_bossbattle_knight03, "sq_bossbattle_knight03", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_knight03x2:
        return cw_34.gone(sq_bossbattle_knight03x2, "sq_bossbattle_knight03x2", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_hive03:
        return cw_35.gone(sq_bossbattle_hive03, "sq_bossbattle_hive03", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_exploder3:
        return cw_36.gone(sq_bossbattle_exploder3, "sq_bossbattle_exploder3", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_melee3:
        return cw_37.gone(sq_bossbattle_melee3, "sq_bossbattle_melee3", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_boomer3:
        return cw_38.gone(sq_bossbattle_boomer3, "sq_bossbattle_boomer3", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_boomer4:
        return cw_39.gone(sq_bossbattle_boomer4, "sq_bossbattle_boomer4", true, "in the last fight of this world, before its end")
    if sq == sq_acolytes2:
        return cw_42.gone(sq_acolytes2, "sq_acolytes2", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_knight04:
        return cw_43.gone(sq_bossbattle_knight04, "sq_bossbattle_knight04", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_knight04x2:
        return cw_44.gone(sq_bossbattle_knight04x2, "sq_bossbattle_knight04x2", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_hive04:
        return cw_45.gone(sq_bossbattle_hive04, "sq_bossbattle_hive04", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_boomer5:
        return cw_47.gone(sq_bossbattle_boomer5, "sq_bossbattle_boomer5", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_boomer5_major:
        return cw_48.gone(sq_bossbattle_boomer5_major, "sq_bossbattle_boomer5_major", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_wizard2:
        return cw_49.gone(sq_bossbattle_wizard2, "sq_bossbattle_wizard2", true, "in the last fight of this world, before its end")
    if sq == sq_acolytes3:
        return cw_50.gone(sq_acolytes3, "sq_acolytes3", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_boomer6:
        return cw_51.gone(sq_bossbattle_boomer6, "sq_bossbattle_boomer6", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_boomer7:
        return cw_52.gone(sq_bossbattle_boomer7, "sq_bossbattle_boomer7", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_wizard2_major:
        return cw_53.gone(sq_bossbattle_wizard2_major, "sq_bossbattle_wizard2_major", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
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
    if sq == sq_acolytes2:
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
    if sq == sq_bossbattle_boomer6:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_boomer7:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_wizard2_major:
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
# 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party was in the area with nobody down
def squad_still(sq):
    if sq == sq_ground_hive01:
        return cw_0.still_for()
    if sq == sq_ground_hive02:
        return cw_1.still_for()
    if sq == sq_ground_hive03:
        return cw_2.still_for()
    if sq == sq_ground_reinforce:
        return cw_3.still_for()
    if sq == sq_hillside_hive01:
        return cw_4.still_for()
    if sq == sq_hillside_hive02:
        return cw_5.still_for()
    if sq == sq_hillside_hive03:
        return cw_6.still_for()
    if sq == sq_hillside_hive04:
        return cw_7.still_for()
    if sq == sq_hillside_thrall01:
        return cw_8.still_for()
    if sq == sq_hillside_thrall02:
        return cw_9.still_for()
    if sq == sq_hillside_thrall03:
        return cw_10.still_for()
    if sq == sq_hillside_cleavers:
        return cw_11.still_for()
    if sq == sq_hillside_wizards:
        return cw_12.still_for()
    if sq == sq_hillside_thrall04:
        return cw_13.still_for()
    if sq == sq_hillside_thrall05:
        return cw_14.still_for()
    if sq == sq_hillside_thrall06:
        return cw_15.still_for()
    if sq == sq_hillside_boomer01:
        return cw_16.still_for()
    if sq == sq_hillside_reinforce:
        return cw_17.still_for()
    if sq == sq_bossbattle_knight01:
        return cw_18.still_for()
    if sq == sq_bossbattle_knight01x2:
        return cw_19.still_for()
    if sq == sq_bossbattle_hive01:
        return cw_20.still_for()
    if sq == sq_bossbattle_exploder1:
        return cw_21.still_for()
    if sq == sq_bossbattle_melee1:
        return cw_22.still_for()
    if sq == sq_bossbattle_boomer1:
        return cw_23.still_for()
    if sq == sq_bossbattle_boomer1_major:
        return cw_24.still_for()
    if sq == sq_bossbattle_wizard1:
        return cw_25.still_for()
    if sq == sq_bossbattle_knight02:
        return cw_26.still_for()
    if sq == sq_bossbattle_knight02x2:
        return cw_27.still_for()
    if sq == sq_bossbattle_hive02:
        return cw_28.still_for()
    if sq == sq_bossbattle_exploder2:
        return cw_29.still_for()
    if sq == sq_bossbattle_melee2:
        return cw_30.still_for()
    if sq == sq_bossbattle_boomer2:
        return cw_31.still_for()
    if sq == sq_acolytes1:
        return cw_32.still_for()
    if sq == sq_bossbattle_knight03:
        return cw_33.still_for()
    if sq == sq_bossbattle_knight03x2:
        return cw_34.still_for()
    if sq == sq_bossbattle_hive03:
        return cw_35.still_for()
    if sq == sq_bossbattle_exploder3:
        return cw_36.still_for()
    if sq == sq_bossbattle_melee3:
        return cw_37.still_for()
    if sq == sq_bossbattle_boomer3:
        return cw_38.still_for()
    if sq == sq_bossbattle_boomer4:
        return cw_39.still_for()
    if sq == sq_acolytes2:
        return cw_42.still_for()
    if sq == sq_bossbattle_knight04:
        return cw_43.still_for()
    if sq == sq_bossbattle_knight04x2:
        return cw_44.still_for()
    if sq == sq_bossbattle_hive04:
        return cw_45.still_for()
    if sq == sq_bossbattle_boomer5:
        return cw_47.still_for()
    if sq == sq_bossbattle_boomer5_major:
        return cw_48.still_for()
    if sq == sq_bossbattle_wizard2:
        return cw_49.still_for()
    if sq == sq_acolytes3:
        return cw_50.still_for()
    if sq == sq_bossbattle_boomer6:
        return cw_51.still_for()
    if sq == sq_bossbattle_boomer7:
        return cw_52.still_for()
    if sq == sq_bossbattle_wizard2_major:
        return cw_53.still_for()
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
    if least >= 600:
        return 600
    return 0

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
        held = cw_4.observe(sq_hillside_hive01, "sq_hillside_hive01", false, "") or held
        held = cw_5.observe(sq_hillside_hive02, "sq_hillside_hive02", false, "") or held
        held = cw_6.observe(sq_hillside_hive03, "sq_hillside_hive03", false, "") or held
        held = cw_7.observe(sq_hillside_hive04, "sq_hillside_hive04", false, "") or held
        held = cw_8.observe(sq_hillside_thrall01, "sq_hillside_thrall01", false, "") or held
        held = cw_9.observe(sq_hillside_thrall02, "sq_hillside_thrall02", false, "") or held
        held = cw_10.observe(sq_hillside_thrall03, "sq_hillside_thrall03", false, "") or held
        held = cw_11.observe(sq_hillside_cleavers, "sq_hillside_cleavers", false, "") or held
        held = cw_12.observe(sq_hillside_wizards, "sq_hillside_wizards", false, "") or held
        held = cw_13.observe(sq_hillside_thrall04, "sq_hillside_thrall04", false, "") or held
        held = cw_14.observe(sq_hillside_thrall05, "sq_hillside_thrall05", false, "") or held
        held = cw_15.observe(sq_hillside_thrall06, "sq_hillside_thrall06", false, "") or held
        held = cw_16.observe(sq_hillside_boomer01, "sq_hillside_boomer01", false, "") or held
        held = cw_17.observe(sq_hillside_reinforce, "sq_hillside_reinforce", false, "") or held
        held = cw_18.observe(sq_bossbattle_knight01, "sq_bossbattle_knight01", true, "in the last fight of this world, before its end") or held
        held = cw_19.observe(sq_bossbattle_knight01x2, "sq_bossbattle_knight01x2", true, "in the last fight of this world, before its end") or held
        held = cw_20.observe(sq_bossbattle_hive01, "sq_bossbattle_hive01", true, "in the last fight of this world, before its end") or held
        held = cw_21.observe(sq_bossbattle_exploder1, "sq_bossbattle_exploder1", true, "in the last fight of this world, before its end") or held
        held = cw_22.observe(sq_bossbattle_melee1, "sq_bossbattle_melee1", true, "in the last fight of this world, before its end") or held
        held = cw_23.observe(sq_bossbattle_boomer1, "sq_bossbattle_boomer1", true, "in the last fight of this world, before its end") or held
        held = cw_24.observe(sq_bossbattle_boomer1_major, "sq_bossbattle_boomer1_major", true, "in the last fight of this world, before its end") or held
        held = cw_25.observe(sq_bossbattle_wizard1, "sq_bossbattle_wizard1", true, "in the last fight of this world, before its end") or held
        held = cw_26.observe(sq_bossbattle_knight02, "sq_bossbattle_knight02", true, "in the last fight of this world, before its end") or held
        held = cw_27.observe(sq_bossbattle_knight02x2, "sq_bossbattle_knight02x2", true, "in the last fight of this world, before its end") or held
        held = cw_28.observe(sq_bossbattle_hive02, "sq_bossbattle_hive02", true, "in the last fight of this world, before its end") or held
        held = cw_29.observe(sq_bossbattle_exploder2, "sq_bossbattle_exploder2", true, "in the last fight of this world, before its end") or held
        held = cw_30.observe(sq_bossbattle_melee2, "sq_bossbattle_melee2", true, "in the last fight of this world, before its end") or held
        held = cw_31.observe(sq_bossbattle_boomer2, "sq_bossbattle_boomer2", true, "in the last fight of this world, before its end") or held
        held = cw_32.observe(sq_acolytes1, "sq_acolytes1", true, "in the last fight of this world, before its end") or held
        held = cw_33.observe(sq_bossbattle_knight03, "sq_bossbattle_knight03", true, "in the last fight of this world, before its end") or held
        held = cw_34.observe(sq_bossbattle_knight03x2, "sq_bossbattle_knight03x2", true, "in the last fight of this world, before its end") or held
        held = cw_35.observe(sq_bossbattle_hive03, "sq_bossbattle_hive03", true, "in the last fight of this world, before its end") or held
        held = cw_36.observe(sq_bossbattle_exploder3, "sq_bossbattle_exploder3", true, "in the last fight of this world, before its end") or held
        held = cw_37.observe(sq_bossbattle_melee3, "sq_bossbattle_melee3", true, "in the last fight of this world, before its end") or held
        held = cw_38.observe(sq_bossbattle_boomer3, "sq_bossbattle_boomer3", true, "in the last fight of this world, before its end") or held
        held = cw_39.observe(sq_bossbattle_boomer4, "sq_bossbattle_boomer4", true, "in the last fight of this world, before its end") or held
        held = cw_42.observe(sq_acolytes2, "sq_acolytes2", true, "in the last fight of this world, before its end") or held
        held = cw_43.observe(sq_bossbattle_knight04, "sq_bossbattle_knight04", true, "in the last fight of this world, before its end") or held
        held = cw_44.observe(sq_bossbattle_knight04x2, "sq_bossbattle_knight04x2", true, "in the last fight of this world, before its end") or held
        held = cw_45.observe(sq_bossbattle_hive04, "sq_bossbattle_hive04", true, "in the last fight of this world, before its end") or held
        held = cw_47.observe(sq_bossbattle_boomer5, "sq_bossbattle_boomer5", true, "in the last fight of this world, before its end") or held
        held = cw_48.observe(sq_bossbattle_boomer5_major, "sq_bossbattle_boomer5_major", true, "in the last fight of this world, before its end") or held
        held = cw_49.observe(sq_bossbattle_wizard2, "sq_bossbattle_wizard2", true, "in the last fight of this world, before its end") or held
        held = cw_50.observe(sq_acolytes3, "sq_acolytes3", true, "in the last fight of this world, before its end") or held
        held = cw_51.observe(sq_bossbattle_boomer6, "sq_bossbattle_boomer6", true, "in the last fight of this world, before its end") or held
        held = cw_52.observe(sq_bossbattle_boomer7, "sq_bossbattle_boomer7", true, "in the last fight of this world, before its end") or held
        held = cw_53.observe(sq_bossbattle_wizard2_major, "sq_bossbattle_wizard2_major", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("cosmo_portal_2: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_32.pending() or cw_33.pending() or cw_34.pending() or cw_35.pending() or cw_36.pending() or cw_37.pending() or cw_38.pending() or cw_39.pending() or cw_42.pending() or cw_43.pending() or cw_44.pending() or cw_45.pending() or cw_47.pending() or cw_48.pending() or cw_49.pending() or cw_50.pending() or cw_51.pending() or cw_52.pending() or cw_53.pending():
            if idle_after([sq_ground_hive01, sq_ground_hive02, sq_ground_hive03, sq_ground_reinforce, sq_hillside_hive01, sq_hillside_hive02, sq_hillside_hive03, sq_hillside_hive04, sq_hillside_thrall01, sq_hillside_thrall02, sq_hillside_thrall03, sq_hillside_cleavers, sq_hillside_wizards, sq_hillside_thrall04, sq_hillside_thrall05, sq_hillside_thrall06, sq_hillside_boomer01, sq_hillside_reinforce, sq_bossbattle_knight01, sq_bossbattle_knight01x2, sq_bossbattle_hive01, sq_bossbattle_exploder1, sq_bossbattle_melee1, sq_bossbattle_boomer1, sq_bossbattle_boomer1_major, sq_bossbattle_wizard1, sq_bossbattle_knight02, sq_bossbattle_knight02x2, sq_bossbattle_hive02, sq_bossbattle_exploder2, sq_bossbattle_melee2, sq_bossbattle_boomer2, sq_acolytes1, sq_bossbattle_knight03, sq_bossbattle_knight03x2, sq_bossbattle_hive03, sq_bossbattle_exploder3, sq_bossbattle_melee3, sq_bossbattle_boomer3, sq_bossbattle_boomer4, sq_acolytes2, sq_bossbattle_knight04, sq_bossbattle_knight04x2, sq_bossbattle_hive04, sq_bossbattle_boomer5, sq_bossbattle_boomer5_major, sq_bossbattle_wizard2, sq_acolytes3, sq_bossbattle_boomer6, sq_bossbattle_boomer7, sq_bossbattle_wizard2_major], []) > 0:
                cw_0.give_up("sq_ground_hive01", sq_ground_hive01, false)
                cw_1.give_up("sq_ground_hive02", sq_ground_hive02, false)
                cw_2.give_up("sq_ground_hive03", sq_ground_hive03, false)
                cw_3.give_up("sq_ground_reinforce", sq_ground_reinforce, false)
                cw_4.give_up("sq_hillside_hive01", sq_hillside_hive01, true)
                cw_5.give_up("sq_hillside_hive02", sq_hillside_hive02, false)
                cw_6.give_up("sq_hillside_hive03", sq_hillside_hive03, false)
                cw_7.give_up("sq_hillside_hive04", sq_hillside_hive04, false)
                cw_8.give_up("sq_hillside_thrall01", sq_hillside_thrall01, true)
                cw_9.give_up("sq_hillside_thrall02", sq_hillside_thrall02, true)
                cw_10.give_up("sq_hillside_thrall03", sq_hillside_thrall03, true)
                cw_11.give_up("sq_hillside_cleavers", sq_hillside_cleavers, false)
                cw_12.give_up("sq_hillside_wizards", sq_hillside_wizards, false)
                cw_13.give_up("sq_hillside_thrall04", sq_hillside_thrall04, true)
                cw_14.give_up("sq_hillside_thrall05", sq_hillside_thrall05, true)
                cw_15.give_up("sq_hillside_thrall06", sq_hillside_thrall06, true)
                cw_16.give_up("sq_hillside_boomer01", sq_hillside_boomer01, true)
                cw_17.give_up("sq_hillside_reinforce", sq_hillside_reinforce, true)
                cw_18.give_up("sq_bossbattle_knight01", sq_bossbattle_knight01, true)
                cw_19.give_up("sq_bossbattle_knight01x2", sq_bossbattle_knight01x2, false)
                cw_20.give_up("sq_bossbattle_hive01", sq_bossbattle_hive01, true)
                cw_21.give_up("sq_bossbattle_exploder1", sq_bossbattle_exploder1, false)
                cw_22.give_up("sq_bossbattle_melee1", sq_bossbattle_melee1, false)
                cw_23.give_up("sq_bossbattle_boomer1", sq_bossbattle_boomer1, true)
                cw_24.give_up("sq_bossbattle_boomer1_major", sq_bossbattle_boomer1_major, true)
                cw_25.give_up("sq_bossbattle_wizard1", sq_bossbattle_wizard1, true)
                cw_26.give_up("sq_bossbattle_knight02", sq_bossbattle_knight02, true)
                cw_27.give_up("sq_bossbattle_knight02x2", sq_bossbattle_knight02x2, false)
                cw_28.give_up("sq_bossbattle_hive02", sq_bossbattle_hive02, true)
                cw_29.give_up("sq_bossbattle_exploder2", sq_bossbattle_exploder2, false)
                cw_30.give_up("sq_bossbattle_melee2", sq_bossbattle_melee2, false)
                cw_31.give_up("sq_bossbattle_boomer2", sq_bossbattle_boomer2, true)
                cw_32.give_up("sq_acolytes1", sq_acolytes1, true)
                cw_33.give_up("sq_bossbattle_knight03", sq_bossbattle_knight03, true)
                cw_34.give_up("sq_bossbattle_knight03x2", sq_bossbattle_knight03x2, false)
                cw_35.give_up("sq_bossbattle_hive03", sq_bossbattle_hive03, true)
                cw_36.give_up("sq_bossbattle_exploder3", sq_bossbattle_exploder3, false)
                cw_37.give_up("sq_bossbattle_melee3", sq_bossbattle_melee3, false)
                cw_38.give_up("sq_bossbattle_boomer3", sq_bossbattle_boomer3, true)
                cw_39.give_up("sq_bossbattle_boomer4", sq_bossbattle_boomer4, true)
                cw_42.give_up("sq_acolytes2", sq_acolytes2, true)
                cw_43.give_up("sq_bossbattle_knight04", sq_bossbattle_knight04, true)
                cw_44.give_up("sq_bossbattle_knight04x2", sq_bossbattle_knight04x2, false)
                cw_45.give_up("sq_bossbattle_hive04", sq_bossbattle_hive04, true)
                cw_47.give_up("sq_bossbattle_boomer5", sq_bossbattle_boomer5, true)
                cw_48.give_up("sq_bossbattle_boomer5_major", sq_bossbattle_boomer5_major, true)
                cw_49.give_up("sq_bossbattle_wizard2", sq_bossbattle_wizard2, true)
                cw_50.give_up("sq_acolytes3", sq_acolytes3, true)
                cw_51.give_up("sq_bossbattle_boomer6", sq_bossbattle_boomer6, true)
                cw_52.give_up("sq_bossbattle_boomer7", sq_bossbattle_boomer7, true)
                cw_53.give_up("sq_bossbattle_wizard2_major", sq_bossbattle_wizard2_major, true)

def arm_console():
    pf_strike_ghost02.arm()

def console_used():
    return pf_strike_ghost02.used()

def disarm_console():
    pf_strike_ghost02.disarm()
    if pf_strike_ghost02.used():
        # the Ghost's scan: the values and the time between them are one run of the live capture's
        pf_strike_ghost02._object.set_device_position(0.1)
        sleep(0.6)
        pf_strike_ghost02._object.set_device_position(1)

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

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall.
def wait_fall(boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive())

def arm_arrival():
    # Armed before anything waits on it: nothing else resets this trigger, and a trigger nobody armed is never reported (ours).
    if not pt_spawn_boss_init.is_triggered():
        pt_spawn_boss_init.reset()
    if not pt_boss_fight.is_triggered():
        pt_boss_fight.reset()

def arrived():
    return pt_spawn_boss_init.is_triggered()

def in_boss_arena():
    return pt_boss_fight.is_triggered()

def begin_ground():
    sc_ground.wake()

script sc_ground():
    place_group([sq_ground_hive01])
    sleep(3)  # read from recordings of the original: the spacing of one recording
    place_group([sq_ground_hive02])
    sleep_until(squads_low([sq_ground_hive01], [], 2))
    place_group([sq_ground_hive03])
    sleep_until(group_dead([sq_ground_hive01]))
    sleep_until(group_dead([sq_ground_hive02, sq_ground_hive03]))
    place_group([sq_ground_reinforce])
    sleep_until(group_dead([sq_ground_reinforce]))

def begin_hillside():
    sc_hillside.wake()

script sc_hillside():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from the tester's run
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    # reset() forgets an earlier fire and the party that has passed is not reported again: arm only what has not fired.
    if not pt_spawn_boss_attack01.is_triggered():
        pt_spawn_boss_attack01.reset()
    if not pt_hill01.is_triggered():
        pt_hill01.reset()
    if not pt_spawn_boss_attack02.is_triggered():
        pt_spawn_boss_attack02.reset()
    if not pt_final_hillside.is_triggered():
        pt_final_hillside.reset()
    sleep_until(pt_spawn_boss_attack01.is_triggered())
    place_group([sq_hillside_hive01, sq_hillside_hive02])
    sleep_until(group_dead([sq_hillside_hive01, sq_hillside_hive02]))
    sleep_until(pt_hill01.is_triggered())
    place_group([sq_hillside_hive03, sq_hillside_hive04, sq_hillside_thrall01, sq_hillside_thrall02, sq_hillside_thrall03, sq_hillside_cleavers])
    sleep_until(group_dead([sq_hillside_hive03, sq_hillside_hive04, sq_hillside_thrall01, sq_hillside_thrall02, sq_hillside_thrall03, sq_hillside_cleavers]))
    sleep_until(pt_spawn_boss_attack02.is_triggered())
    place_group([sq_hillside_wizards, sq_hillside_thrall04, sq_hillside_thrall05, sq_hillside_thrall06, sq_hillside_boomer01, sq_hillside_reinforce])
    sleep_until(group_dead([sq_hillside_wizards, sq_hillside_thrall04, sq_hillside_thrall05, sq_hillside_thrall06, sq_hillside_boomer01, sq_hillside_reinforce]))
    sleep_until(pt_final_hillside.is_triggered())
    hillside_done = true

def hillside_cleared():
    return hillside_done

def begin_boss():
    sc_boss.wake()

# One round: the squads that come with it, then the doppelganger; the round ends
# when the doppelganger is down.
def round_squads(n):
    if n == 1:
        return [sq_bossbattle_knight01, sq_bossbattle_knight01x2, sq_bossbattle_hive01, sq_bossbattle_exploder1, sq_bossbattle_melee1, sq_bossbattle_boomer1, sq_bossbattle_boomer1_major, sq_bossbattle_wizard1]
    elif n == 2:
        return [sq_bossbattle_knight02, sq_bossbattle_knight02x2, sq_bossbattle_hive02, sq_bossbattle_exploder2, sq_bossbattle_melee2, sq_bossbattle_boomer2, sq_acolytes1]
    elif n == 3:
        return [sq_bossbattle_knight03, sq_bossbattle_knight03x2, sq_bossbattle_hive03, sq_bossbattle_exploder3, sq_bossbattle_melee3, sq_bossbattle_boomer3, sq_bossbattle_boomer4, sq_acolytes2]
    elif n == 4:
        return [sq_bossbattle_knight04, sq_bossbattle_knight04x2, sq_bossbattle_hive04, sq_bossbattle_boomer5, sq_bossbattle_boomer5_major, sq_bossbattle_wizard2, sq_acolytes3]
    return [sq_bossbattle_boomer6, sq_bossbattle_boomer7, sq_bossbattle_wizard2_major]

def round_boss(n):
    if n == 1:
        return sq_bossbattle_boss02__doppleganger
    elif n == 2:
        return sq_bossbattle_boss03__doppleganger
    elif n == 3:
        return sq_bossbattle_boss04__doppleganger
    elif n == 4:
        return sq_bossbattle_boss05__doppleganger
    return sq_bossbattle_boss06__doppleganger

script sc_boss():
    seq_wizard_laugh.start()
    place_group([sq_bossbattle_boss01])
    sleep(6.75)
    sq_bossbattle_boss01__wizard01.execute(cs_entrance_wizard01())
    # she leaves at half health (ours, as in act_cosmo_m6_rasputin, but with no clock; that she flees is a tester's account of the original); killed first, the fight goes on the same
    sleep_until_timeout(sq_bossbattle_boss01__wizard01.is_alive(), 30)
    sleep_until(not sq_bossbattle_boss01__wizard01.is_alive() or sq_bossbattle_boss01__wizard01.get_health_fraction() <= 0.5)
    sq_bossbattle_boss01.remove()
    for n in range(1, 6):
        # the objective every recorded squad of these rounds has; left to the host, the Knights and Acolytes of rounds 2 to 4 took the one of the room before (nearest)
        for sq in round_squads(n):
            sq.set_objective(obj_witch_battle)
        place_group(round_squads(n))
        place_group([round_boss_squad(n)])
        wait_fall(round_boss(n))
        sleep_until(group_dead(round_squads(n)))
    place_group([sq_finalboss])
    wait_fall(sq_finalboss__boss)
    boss_done = true

def round_boss_squad(n):
    if n == 1:
        return sq_bossbattle_boss02
    elif n == 2:
        return sq_bossbattle_boss03
    elif n == 3:
        return sq_bossbattle_boss04
    elif n == 4:
        return sq_bossbattle_boss05
    return sq_bossbattle_boss06

def boss_dead():
    return boss_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_ground_hive01.area_entered()

# recorded opening orders: the rows and that the original opens them are recorded; the moment (this step) is ours
def open_recorded_5():
    o_device_control_invisible.create()
    o_device_control_invisible.set_device_position(1)

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_ground_hive01.area_passed()

# volume switches as a recording of the original does them
def zones_boss():
    tg_strike_boss.activate()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(pf_strike_ghost02.used())
    sleep(1)
    bundle_63a7c9c8.md_020_40.cue_start()
# end of recorded sequences
