# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_turtle_dlc03\strike_turtle_dlc03\enc_turtle_wormway_dlc03.es
#
# The wormway: the encounter of phase03 and phase04, in the bundle enc_turtle_wormway_dlc03 (slice
# set 112). The Fallen start squads, two reinforcement waves and a skiff (the _d squads are the
# dark variants of the first two reinforcements and are placed with them), and the boss fight: the
# ogre (squad sq_bossbattle_boss01, member __ogre) with the Hive, snipers and their
# reinforcements, ground squads, sword knights, shriekers (members __shrieker), a dropship (with
# its enter and exit points) and the third-bounty reinforcement. Authored from the row names; the
# order is ours. Not written: the anti-camp squads and monitors, the stealth test squad, the
# damage-the-player hop-on, the upper-floor damage volume, the phogoth proximity trigger, the test
# trigger, the boss room's quarantine volume, the kill volumes, the AI objectives and the squad
# groups (the rows list no children).

@activity_bundle("enc_turtle_wormway_dlc03")
bool fallen_done = false
bool boss_done = false
trigger_volume tv_start_fighting
player_trigger pt_start_figthing bind(tv_start_fighting)
squad_member sq_bossbattle_boss01__ogre
squad sq_fallen_start
squad sq_fallen_skiff
squad sq_fallen_reinf01_d
squad sq_fallen_reinf01_1_d
squad sq_fallen_reinf01_2
squad sq_fallen_reinf01_3
squad sq_fallen_reinf02_d
squad sq_fallen_reinf02_1_d
squad sq_fallen_reinf02_2
squad sq_fallen_reinf02_3
squad sq_bossbattle_boss01
squad sq_bossbattle_hive01
squad sq_bossbattle_hive02
squad sq_bossbattle_hive03
squad sq_bossbattle_hive04
squad sq_bossbattle_snipers01
squad sq_bossbattle_snipers01_1
squad sq_bossbattle_snipers02
squad sq_bossbattle_snipers03
squad sq_bossbattle_ground01
squad sq_bossbattle_ground01_1
squad sq_bossbattle_ground02
squad sq_bossbattle_ground02_1
squad sq_bossbattle_sword_knight
squad sq_bossbattle_sword_knight_1
squad sq_dropship_hive01
squad sq_bossbattle_shrieker
squad sq_bossbattle_shrieker_1
squad sq_bossbattle_shrieker_2
squad sq_bossbattle_shrieker_3
squad sq_bossbattle_snipers_reinf01
squad sq_bossbattle_snipers_reinf01_1
squad sq_bossbattle_snipers_reinf02
squad sq_bossbattle_snipers_reinf02_1
squad sq_bossbattle_reinf01_3rd
squad sq_bossbattle_reinf01_4th
squad sq_bossbattle_reinf01_2nd
squad sq_bossbattle_reinf02_1st
squad sq_bossbattle_reinf02_3rd
squad sq_bossbattle_reinf02_4th
squad sq_bossbattle_reinf03_bounty
squad sq_bossbattle_reinf03_4th
squad sq_bossbattle_reinf03_1st
squad sq_bossbattle_reinf03_3rd
strike_turtle_dlc03_squadwait cw_0
strike_turtle_dlc03_squadwait cw_1
strike_turtle_dlc03_squadwait cw_2
strike_turtle_dlc03_squadwait cw_3
strike_turtle_dlc03_squadwait cw_4
strike_turtle_dlc03_squadwait cw_5
strike_turtle_dlc03_squadwait cw_6
strike_turtle_dlc03_squadwait cw_7
strike_turtle_dlc03_squadwait cw_8
strike_turtle_dlc03_squadwait cw_9
strike_turtle_dlc03_squadwait cw_10
strike_turtle_dlc03_squadwait cw_11
strike_turtle_dlc03_squadwait cw_12
strike_turtle_dlc03_squadwait cw_13
strike_turtle_dlc03_squadwait cw_14
strike_turtle_dlc03_squadwait cw_15
strike_turtle_dlc03_squadwait cw_16
strike_turtle_dlc03_squadwait cw_17
strike_turtle_dlc03_squadwait cw_18
strike_turtle_dlc03_squadwait cw_19
strike_turtle_dlc03_squadwait cw_20
strike_turtle_dlc03_squadwait cw_21
strike_turtle_dlc03_squadwait cw_22
strike_turtle_dlc03_squadwait cw_23
strike_turtle_dlc03_squadwait cw_24
strike_turtle_dlc03_squadwait cw_25
strike_turtle_dlc03_squadwait cw_26
strike_turtle_dlc03_squadwait cw_27
strike_turtle_dlc03_squadwait cw_28
strike_turtle_dlc03_squadwait cw_29
strike_turtle_dlc03_squadwait cw_30
strike_turtle_dlc03_squadwait cw_31
strike_turtle_dlc03_squadwait cw_32
strike_turtle_dlc03_squadwait cw_33
strike_turtle_dlc03_squadwait cw_34
strike_turtle_dlc03_squadwait cw_35
strike_turtle_dlc03_squadwait cw_36
strike_turtle_dlc03_squadwait cw_37
strike_turtle_dlc03_squadwait cw_38
strike_turtle_dlc03_squadwait cw_39
strike_turtle_dlc03_squadwait cw_40
strike_turtle_dlc03_squadwait cw_41
strike_turtle_dlc03_squadwait cw_42
strike_turtle_dlc03_squadwait cw_43

def arm_squad(sq):
    pass

# The wait on a squad (ours, see strike_turtle_dlc03_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_fallen_start:
        cw_0.mark()
    if sq == sq_fallen_skiff:
        cw_1.mark()
    if sq == sq_fallen_reinf01_d:
        cw_2.mark()
    if sq == sq_fallen_reinf01_1_d:
        cw_3.mark()
    if sq == sq_fallen_reinf01_2:
        cw_4.mark()
    if sq == sq_fallen_reinf01_3:
        cw_5.mark()
    if sq == sq_fallen_reinf02_d:
        cw_6.mark()
    if sq == sq_fallen_reinf02_1_d:
        cw_7.mark()
    if sq == sq_fallen_reinf02_2:
        cw_8.mark()
    if sq == sq_fallen_reinf02_3:
        cw_9.mark()
    if sq == sq_bossbattle_shrieker:
        cw_10.mark()
    if sq == sq_bossbattle_shrieker_1:
        cw_11.mark()
    if sq == sq_bossbattle_shrieker_2:
        cw_12.mark()
    if sq == sq_bossbattle_shrieker_3:
        cw_13.mark()
    if sq == sq_bossbattle_snipers_reinf01:
        cw_14.mark()
    if sq == sq_bossbattle_snipers_reinf01_1:
        cw_15.mark()
    if sq == sq_bossbattle_snipers_reinf02:
        cw_16.mark()
    if sq == sq_bossbattle_snipers_reinf02_1:
        cw_17.mark()
    if sq == sq_bossbattle_reinf01_3rd:
        cw_18.mark()
    if sq == sq_bossbattle_reinf01_4th:
        cw_19.mark()
    if sq == sq_bossbattle_reinf01_2nd:
        cw_20.mark()
    if sq == sq_bossbattle_reinf02_1st:
        cw_21.mark()
    if sq == sq_bossbattle_reinf02_3rd:
        cw_22.mark()
    if sq == sq_bossbattle_reinf02_4th:
        cw_23.mark()
    if sq == sq_bossbattle_reinf03_bounty:
        cw_24.mark()
    if sq == sq_bossbattle_reinf03_4th:
        cw_25.mark()
    if sq == sq_bossbattle_reinf03_1st:
        cw_26.mark()
    if sq == sq_bossbattle_reinf03_3rd:
        cw_27.mark()
    if sq == sq_bossbattle_boss01:
        cw_28.mark()
    if sq == sq_bossbattle_hive01:
        cw_29.mark()
    if sq == sq_bossbattle_hive02:
        cw_30.mark()
    if sq == sq_bossbattle_hive03:
        cw_31.mark()
    if sq == sq_bossbattle_hive04:
        cw_32.mark()
    if sq == sq_bossbattle_snipers01:
        cw_33.mark()
    if sq == sq_bossbattle_snipers01_1:
        cw_34.mark()
    if sq == sq_bossbattle_snipers02:
        cw_35.mark()
    if sq == sq_bossbattle_snipers03:
        cw_36.mark()
    if sq == sq_bossbattle_ground01:
        cw_37.mark()
    if sq == sq_bossbattle_ground01_1:
        cw_38.mark()
    if sq == sq_bossbattle_ground02:
        cw_39.mark()
    if sq == sq_bossbattle_ground02_1:
        cw_40.mark()
    if sq == sq_bossbattle_sword_knight:
        cw_41.mark()
    if sq == sq_bossbattle_sword_knight_1:
        cw_42.mark()
    if sq == sq_dropship_hive01:
        cw_43.mark()
    pass

def squad_gone(sq):
    if sq == sq_fallen_start:
        return cw_0.gone(sq_fallen_start, "sq_fallen_start", false, "")
    if sq == sq_fallen_skiff:
        return cw_1.skip("sq_fallen_skiff")
    if sq == sq_fallen_reinf01_d:
        return cw_2.gone(sq_fallen_reinf01_d, "sq_fallen_reinf01_d", false, "")
    if sq == sq_fallen_reinf01_1_d:
        return cw_3.gone(sq_fallen_reinf01_1_d, "sq_fallen_reinf01_1_d", false, "")
    if sq == sq_fallen_reinf01_2:
        return cw_4.gone(sq_fallen_reinf01_2, "sq_fallen_reinf01_2", false, "")
    if sq == sq_fallen_reinf01_3:
        return cw_5.gone(sq_fallen_reinf01_3, "sq_fallen_reinf01_3", false, "")
    if sq == sq_fallen_reinf02_d:
        return cw_6.gone(sq_fallen_reinf02_d, "sq_fallen_reinf02_d", false, "")
    if sq == sq_fallen_reinf02_1_d:
        return cw_7.gone(sq_fallen_reinf02_1_d, "sq_fallen_reinf02_1_d", false, "")
    if sq == sq_fallen_reinf02_2:
        return cw_8.gone(sq_fallen_reinf02_2, "sq_fallen_reinf02_2", false, "")
    if sq == sq_fallen_reinf02_3:
        return cw_9.gone(sq_fallen_reinf02_3, "sq_fallen_reinf02_3", false, "")
    if sq == sq_bossbattle_shrieker:
        return cw_10.gone(sq_bossbattle_shrieker, "sq_bossbattle_shrieker", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_shrieker_1:
        return cw_11.gone(sq_bossbattle_shrieker_1, "sq_bossbattle_shrieker_1", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_shrieker_2:
        return cw_12.gone(sq_bossbattle_shrieker_2, "sq_bossbattle_shrieker_2", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_shrieker_3:
        return cw_13.gone(sq_bossbattle_shrieker_3, "sq_bossbattle_shrieker_3", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_snipers_reinf01:
        return cw_14.gone(sq_bossbattle_snipers_reinf01, "sq_bossbattle_snipers_reinf01", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_snipers_reinf01_1:
        return cw_15.gone(sq_bossbattle_snipers_reinf01_1, "sq_bossbattle_snipers_reinf01_1", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_snipers_reinf02:
        return cw_16.gone(sq_bossbattle_snipers_reinf02, "sq_bossbattle_snipers_reinf02", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_snipers_reinf02_1:
        return cw_17.gone(sq_bossbattle_snipers_reinf02_1, "sq_bossbattle_snipers_reinf02_1", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_reinf01_3rd:
        return cw_18.gone(sq_bossbattle_reinf01_3rd, "sq_bossbattle_reinf01_3rd", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_reinf01_4th:
        return cw_19.gone(sq_bossbattle_reinf01_4th, "sq_bossbattle_reinf01_4th", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_reinf01_2nd:
        return cw_20.gone(sq_bossbattle_reinf01_2nd, "sq_bossbattle_reinf01_2nd", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_reinf02_1st:
        return cw_21.gone(sq_bossbattle_reinf02_1st, "sq_bossbattle_reinf02_1st", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_reinf02_3rd:
        return cw_22.gone(sq_bossbattle_reinf02_3rd, "sq_bossbattle_reinf02_3rd", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_reinf02_4th:
        return cw_23.gone(sq_bossbattle_reinf02_4th, "sq_bossbattle_reinf02_4th", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_reinf03_bounty:
        return cw_24.gone(sq_bossbattle_reinf03_bounty, "sq_bossbattle_reinf03_bounty", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_reinf03_4th:
        return cw_25.gone(sq_bossbattle_reinf03_4th, "sq_bossbattle_reinf03_4th", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_reinf03_1st:
        return cw_26.gone(sq_bossbattle_reinf03_1st, "sq_bossbattle_reinf03_1st", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_reinf03_3rd:
        return cw_27.gone(sq_bossbattle_reinf03_3rd, "sq_bossbattle_reinf03_3rd", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_boss01:
        return cw_28.gone(sq_bossbattle_boss01, "sq_bossbattle_boss01", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_hive01:
        return cw_29.gone(sq_bossbattle_hive01, "sq_bossbattle_hive01", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_hive02:
        return cw_30.gone(sq_bossbattle_hive02, "sq_bossbattle_hive02", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_hive03:
        return cw_31.gone(sq_bossbattle_hive03, "sq_bossbattle_hive03", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_hive04:
        return cw_32.gone(sq_bossbattle_hive04, "sq_bossbattle_hive04", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_snipers01:
        return cw_33.gone(sq_bossbattle_snipers01, "sq_bossbattle_snipers01", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_snipers01_1:
        return cw_34.gone(sq_bossbattle_snipers01_1, "sq_bossbattle_snipers01_1", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_snipers02:
        return cw_35.gone(sq_bossbattle_snipers02, "sq_bossbattle_snipers02", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_snipers03:
        return cw_36.gone(sq_bossbattle_snipers03, "sq_bossbattle_snipers03", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_ground01:
        return cw_37.gone(sq_bossbattle_ground01, "sq_bossbattle_ground01", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_ground01_1:
        return cw_38.gone(sq_bossbattle_ground01_1, "sq_bossbattle_ground01_1", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_ground02:
        return cw_39.gone(sq_bossbattle_ground02, "sq_bossbattle_ground02", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_ground02_1:
        return cw_40.gone(sq_bossbattle_ground02_1, "sq_bossbattle_ground02_1", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_sword_knight:
        return cw_41.gone(sq_bossbattle_sword_knight, "sq_bossbattle_sword_knight", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_sword_knight_1:
        return cw_42.gone(sq_bossbattle_sword_knight_1, "sq_bossbattle_sword_knight_1", true, "in the last fight of this world, before its end")
    if sq == sq_dropship_hive01:
        return cw_43.skip("sq_dropship_hive01")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_fallen_start, "sq_fallen_start", false, "") or held
        held = cw_2.observe(sq_fallen_reinf01_d, "sq_fallen_reinf01_d", false, "") or held
        held = cw_3.observe(sq_fallen_reinf01_1_d, "sq_fallen_reinf01_1_d", false, "") or held
        held = cw_4.observe(sq_fallen_reinf01_2, "sq_fallen_reinf01_2", false, "") or held
        held = cw_5.observe(sq_fallen_reinf01_3, "sq_fallen_reinf01_3", false, "") or held
        held = cw_6.observe(sq_fallen_reinf02_d, "sq_fallen_reinf02_d", false, "") or held
        held = cw_7.observe(sq_fallen_reinf02_1_d, "sq_fallen_reinf02_1_d", false, "") or held
        held = cw_8.observe(sq_fallen_reinf02_2, "sq_fallen_reinf02_2", false, "") or held
        held = cw_9.observe(sq_fallen_reinf02_3, "sq_fallen_reinf02_3", false, "") or held
        held = cw_10.observe(sq_bossbattle_shrieker, "sq_bossbattle_shrieker", true, "in the last fight of this world, before its end") or held
        held = cw_11.observe(sq_bossbattle_shrieker_1, "sq_bossbattle_shrieker_1", true, "in the last fight of this world, before its end") or held
        held = cw_12.observe(sq_bossbattle_shrieker_2, "sq_bossbattle_shrieker_2", true, "in the last fight of this world, before its end") or held
        held = cw_13.observe(sq_bossbattle_shrieker_3, "sq_bossbattle_shrieker_3", true, "in the last fight of this world, before its end") or held
        held = cw_14.observe(sq_bossbattle_snipers_reinf01, "sq_bossbattle_snipers_reinf01", true, "in the last fight of this world, before its end") or held
        held = cw_15.observe(sq_bossbattle_snipers_reinf01_1, "sq_bossbattle_snipers_reinf01_1", true, "in the last fight of this world, before its end") or held
        held = cw_16.observe(sq_bossbattle_snipers_reinf02, "sq_bossbattle_snipers_reinf02", true, "in the last fight of this world, before its end") or held
        held = cw_17.observe(sq_bossbattle_snipers_reinf02_1, "sq_bossbattle_snipers_reinf02_1", true, "in the last fight of this world, before its end") or held
        held = cw_18.observe(sq_bossbattle_reinf01_3rd, "sq_bossbattle_reinf01_3rd", true, "in the last fight of this world, before its end") or held
        held = cw_19.observe(sq_bossbattle_reinf01_4th, "sq_bossbattle_reinf01_4th", true, "in the last fight of this world, before its end") or held
        held = cw_20.observe(sq_bossbattle_reinf01_2nd, "sq_bossbattle_reinf01_2nd", true, "in the last fight of this world, before its end") or held
        held = cw_21.observe(sq_bossbattle_reinf02_1st, "sq_bossbattle_reinf02_1st", true, "in the last fight of this world, before its end") or held
        held = cw_22.observe(sq_bossbattle_reinf02_3rd, "sq_bossbattle_reinf02_3rd", true, "in the last fight of this world, before its end") or held
        held = cw_23.observe(sq_bossbattle_reinf02_4th, "sq_bossbattle_reinf02_4th", true, "in the last fight of this world, before its end") or held
        held = cw_24.observe(sq_bossbattle_reinf03_bounty, "sq_bossbattle_reinf03_bounty", true, "in the last fight of this world, before its end") or held
        held = cw_25.observe(sq_bossbattle_reinf03_4th, "sq_bossbattle_reinf03_4th", true, "in the last fight of this world, before its end") or held
        held = cw_26.observe(sq_bossbattle_reinf03_1st, "sq_bossbattle_reinf03_1st", true, "in the last fight of this world, before its end") or held
        held = cw_27.observe(sq_bossbattle_reinf03_3rd, "sq_bossbattle_reinf03_3rd", true, "in the last fight of this world, before its end") or held
        held = cw_28.observe(sq_bossbattle_boss01, "sq_bossbattle_boss01", true, "in the last fight of this world, before its end") or held
        held = cw_29.observe(sq_bossbattle_hive01, "sq_bossbattle_hive01", true, "in the last fight of this world, before its end") or held
        held = cw_30.observe(sq_bossbattle_hive02, "sq_bossbattle_hive02", true, "in the last fight of this world, before its end") or held
        held = cw_31.observe(sq_bossbattle_hive03, "sq_bossbattle_hive03", true, "in the last fight of this world, before its end") or held
        held = cw_32.observe(sq_bossbattle_hive04, "sq_bossbattle_hive04", true, "in the last fight of this world, before its end") or held
        held = cw_33.observe(sq_bossbattle_snipers01, "sq_bossbattle_snipers01", true, "in the last fight of this world, before its end") or held
        held = cw_34.observe(sq_bossbattle_snipers01_1, "sq_bossbattle_snipers01_1", true, "in the last fight of this world, before its end") or held
        held = cw_35.observe(sq_bossbattle_snipers02, "sq_bossbattle_snipers02", true, "in the last fight of this world, before its end") or held
        held = cw_36.observe(sq_bossbattle_snipers03, "sq_bossbattle_snipers03", true, "in the last fight of this world, before its end") or held
        held = cw_37.observe(sq_bossbattle_ground01, "sq_bossbattle_ground01", true, "in the last fight of this world, before its end") or held
        held = cw_38.observe(sq_bossbattle_ground01_1, "sq_bossbattle_ground01_1", true, "in the last fight of this world, before its end") or held
        held = cw_39.observe(sq_bossbattle_ground02, "sq_bossbattle_ground02", true, "in the last fight of this world, before its end") or held
        held = cw_40.observe(sq_bossbattle_ground02_1, "sq_bossbattle_ground02_1", true, "in the last fight of this world, before its end") or held
        held = cw_41.observe(sq_bossbattle_sword_knight, "sq_bossbattle_sword_knight", true, "in the last fight of this world, before its end") or held
        held = cw_42.observe(sq_bossbattle_sword_knight_1, "sq_bossbattle_sword_knight_1", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_turtle_dlc03: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_32.pending() or cw_33.pending() or cw_34.pending() or cw_35.pending() or cw_36.pending() or cw_37.pending() or cw_38.pending() or cw_39.pending() or cw_40.pending() or cw_41.pending() or cw_42.pending():
            if idle_after([sq_fallen_start, sq_fallen_reinf01_d, sq_fallen_reinf01_1_d, sq_fallen_reinf01_2, sq_fallen_reinf01_3, sq_fallen_reinf02_d, sq_fallen_reinf02_1_d, sq_fallen_reinf02_2, sq_fallen_reinf02_3, sq_bossbattle_shrieker, sq_bossbattle_shrieker_1, sq_bossbattle_shrieker_2, sq_bossbattle_shrieker_3, sq_bossbattle_snipers_reinf01, sq_bossbattle_snipers_reinf01_1, sq_bossbattle_snipers_reinf02, sq_bossbattle_snipers_reinf02_1, sq_bossbattle_reinf01_3rd, sq_bossbattle_reinf01_4th, sq_bossbattle_reinf01_2nd, sq_bossbattle_reinf02_1st, sq_bossbattle_reinf02_3rd, sq_bossbattle_reinf02_4th, sq_bossbattle_reinf03_bounty, sq_bossbattle_reinf03_4th, sq_bossbattle_reinf03_1st, sq_bossbattle_reinf03_3rd, sq_bossbattle_boss01, sq_bossbattle_hive01, sq_bossbattle_hive02, sq_bossbattle_hive03, sq_bossbattle_hive04, sq_bossbattle_snipers01, sq_bossbattle_snipers01_1, sq_bossbattle_snipers02, sq_bossbattle_snipers03, sq_bossbattle_ground01, sq_bossbattle_ground01_1, sq_bossbattle_ground02, sq_bossbattle_ground02_1, sq_bossbattle_sword_knight, sq_bossbattle_sword_knight_1], []) > 0:
                cw_0.give_up("sq_fallen_start", sq_fallen_start, false)
                cw_2.give_up("sq_fallen_reinf01_d", sq_fallen_reinf01_d, false)
                cw_3.give_up("sq_fallen_reinf01_1_d", sq_fallen_reinf01_1_d, true)
                cw_4.give_up("sq_fallen_reinf01_2", sq_fallen_reinf01_2, true)
                cw_5.give_up("sq_fallen_reinf01_3", sq_fallen_reinf01_3, false)
                cw_6.give_up("sq_fallen_reinf02_d", sq_fallen_reinf02_d, false)
                cw_7.give_up("sq_fallen_reinf02_1_d", sq_fallen_reinf02_1_d, true)
                cw_8.give_up("sq_fallen_reinf02_2", sq_fallen_reinf02_2, false)
                cw_9.give_up("sq_fallen_reinf02_3", sq_fallen_reinf02_3, true)
                cw_10.give_up("sq_bossbattle_shrieker", sq_bossbattle_shrieker, true)
                cw_11.give_up("sq_bossbattle_shrieker_1", sq_bossbattle_shrieker_1, true)
                cw_12.give_up("sq_bossbattle_shrieker_2", sq_bossbattle_shrieker_2, true)
                cw_13.give_up("sq_bossbattle_shrieker_3", sq_bossbattle_shrieker_3, true)
                cw_14.give_up("sq_bossbattle_snipers_reinf01", sq_bossbattle_snipers_reinf01, false)
                cw_15.give_up("sq_bossbattle_snipers_reinf01_1", sq_bossbattle_snipers_reinf01_1, false)
                cw_16.give_up("sq_bossbattle_snipers_reinf02", sq_bossbattle_snipers_reinf02, false)
                cw_17.give_up("sq_bossbattle_snipers_reinf02_1", sq_bossbattle_snipers_reinf02_1, false)
                cw_18.give_up("sq_bossbattle_reinf01_3rd", sq_bossbattle_reinf01_3rd, false)
                cw_19.give_up("sq_bossbattle_reinf01_4th", sq_bossbattle_reinf01_4th, false)
                cw_20.give_up("sq_bossbattle_reinf01_2nd", sq_bossbattle_reinf01_2nd, false)
                cw_21.give_up("sq_bossbattle_reinf02_1st", sq_bossbattle_reinf02_1st, false)
                cw_22.give_up("sq_bossbattle_reinf02_3rd", sq_bossbattle_reinf02_3rd, false)
                cw_23.give_up("sq_bossbattle_reinf02_4th", sq_bossbattle_reinf02_4th, false)
                cw_24.give_up("sq_bossbattle_reinf03_bounty", sq_bossbattle_reinf03_bounty, true)
                cw_25.give_up("sq_bossbattle_reinf03_4th", sq_bossbattle_reinf03_4th, false)
                cw_26.give_up("sq_bossbattle_reinf03_1st", sq_bossbattle_reinf03_1st, false)
                cw_27.give_up("sq_bossbattle_reinf03_3rd", sq_bossbattle_reinf03_3rd, false)
                cw_29.give_up("sq_bossbattle_hive01", sq_bossbattle_hive01, true)
                cw_30.give_up("sq_bossbattle_hive02", sq_bossbattle_hive02, true)
                cw_31.give_up("sq_bossbattle_hive03", sq_bossbattle_hive03, false)
                cw_32.give_up("sq_bossbattle_hive04", sq_bossbattle_hive04, false)
                cw_33.give_up("sq_bossbattle_snipers01", sq_bossbattle_snipers01, false)
                cw_34.give_up("sq_bossbattle_snipers01_1", sq_bossbattle_snipers01_1, false)
                cw_35.give_up("sq_bossbattle_snipers02", sq_bossbattle_snipers02, false)
                cw_36.give_up("sq_bossbattle_snipers03", sq_bossbattle_snipers03, false)
                cw_37.give_up("sq_bossbattle_ground01", sq_bossbattle_ground01, true)
                cw_38.give_up("sq_bossbattle_ground01_1", sq_bossbattle_ground01_1, true)
                cw_39.give_up("sq_bossbattle_ground02", sq_bossbattle_ground02, false)
                cw_40.give_up("sq_bossbattle_ground02_1", sq_bossbattle_ground02_1, false)
                cw_41.give_up("sq_bossbattle_sword_knight", sq_bossbattle_sword_knight, true)
                cw_42.give_up("sq_bossbattle_sword_knight_1", sq_bossbattle_sword_knight_1, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_fallen_reinf01_1_d:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_reinf01_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_reinf02_1_d:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_reinf02_3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_shrieker:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_shrieker_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_shrieker_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_shrieker_3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_reinf03_bounty:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_boss01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_hive01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_hive02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_ground01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_ground01_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_sword_knight:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_sword_knight_1:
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
    if sq == sq_fallen_start:
        return cw_0.still_for()
    if sq == sq_fallen_reinf01_d:
        return cw_2.still_for()
    if sq == sq_fallen_reinf01_1_d:
        return cw_3.still_for()
    if sq == sq_fallen_reinf01_2:
        return cw_4.still_for()
    if sq == sq_fallen_reinf01_3:
        return cw_5.still_for()
    if sq == sq_fallen_reinf02_d:
        return cw_6.still_for()
    if sq == sq_fallen_reinf02_1_d:
        return cw_7.still_for()
    if sq == sq_fallen_reinf02_2:
        return cw_8.still_for()
    if sq == sq_fallen_reinf02_3:
        return cw_9.still_for()
    if sq == sq_bossbattle_shrieker:
        return cw_10.still_for()
    if sq == sq_bossbattle_shrieker_1:
        return cw_11.still_for()
    if sq == sq_bossbattle_shrieker_2:
        return cw_12.still_for()
    if sq == sq_bossbattle_shrieker_3:
        return cw_13.still_for()
    if sq == sq_bossbattle_snipers_reinf01:
        return cw_14.still_for()
    if sq == sq_bossbattle_snipers_reinf01_1:
        return cw_15.still_for()
    if sq == sq_bossbattle_snipers_reinf02:
        return cw_16.still_for()
    if sq == sq_bossbattle_snipers_reinf02_1:
        return cw_17.still_for()
    if sq == sq_bossbattle_reinf01_3rd:
        return cw_18.still_for()
    if sq == sq_bossbattle_reinf01_4th:
        return cw_19.still_for()
    if sq == sq_bossbattle_reinf01_2nd:
        return cw_20.still_for()
    if sq == sq_bossbattle_reinf02_1st:
        return cw_21.still_for()
    if sq == sq_bossbattle_reinf02_3rd:
        return cw_22.still_for()
    if sq == sq_bossbattle_reinf02_4th:
        return cw_23.still_for()
    if sq == sq_bossbattle_reinf03_bounty:
        return cw_24.still_for()
    if sq == sq_bossbattle_reinf03_4th:
        return cw_25.still_for()
    if sq == sq_bossbattle_reinf03_1st:
        return cw_26.still_for()
    if sq == sq_bossbattle_reinf03_3rd:
        return cw_27.still_for()
    if sq == sq_bossbattle_boss01:
        return cw_28.still_for()
    if sq == sq_bossbattle_hive01:
        return cw_29.still_for()
    if sq == sq_bossbattle_hive02:
        return cw_30.still_for()
    if sq == sq_bossbattle_hive03:
        return cw_31.still_for()
    if sq == sq_bossbattle_hive04:
        return cw_32.still_for()
    if sq == sq_bossbattle_snipers01:
        return cw_33.still_for()
    if sq == sq_bossbattle_snipers01_1:
        return cw_34.still_for()
    if sq == sq_bossbattle_snipers02:
        return cw_35.still_for()
    if sq == sq_bossbattle_snipers03:
        return cw_36.still_for()
    if sq == sq_bossbattle_ground01:
        return cw_37.still_for()
    if sq == sq_bossbattle_ground01_1:
        return cw_38.still_for()
    if sq == sq_bossbattle_ground02:
        return cw_39.still_for()
    if sq == sq_bossbattle_ground02_1:
        return cw_40.still_for()
    if sq == sq_bossbattle_sword_knight:
        return cw_41.still_for()
    if sq == sq_bossbattle_sword_knight_1:
        return cw_42.still_for()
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

def begin_fallen():
    sc_fallen.wake()

script sc_fallen():
    pt_start_figthing.reset()
    sleep_until(pt_start_figthing.is_triggered())
    fight([sq_fallen_start, sq_fallen_skiff], [])
    fight([sq_fallen_reinf01_d, sq_fallen_reinf01_1_d, sq_fallen_reinf01_2, sq_fallen_reinf01_3], [])
    fight([sq_fallen_reinf02_d, sq_fallen_reinf02_1_d, sq_fallen_reinf02_2, sq_fallen_reinf02_3], [])
    fallen_done = true

def fallen_cleared():
    return fallen_done

def begin_boss():
    sc_boss.wake()

# The ogre with the Hive, snipers and ground squads; then the reinforcement waves
# one after the other; the boss is down when the ogre falls and the rest is dead.
script sc_boss():
    place_squads([sq_bossbattle_boss01, sq_bossbattle_hive01, sq_bossbattle_hive02, sq_bossbattle_hive03, sq_bossbattle_hive04, sq_bossbattle_snipers01, sq_bossbattle_snipers01_1, sq_bossbattle_snipers02, sq_bossbattle_snipers03, sq_bossbattle_ground01, sq_bossbattle_ground01_1, sq_bossbattle_ground02, sq_bossbattle_ground02_1, sq_bossbattle_sword_knight, sq_bossbattle_sword_knight_1, sq_dropship_hive01], [])
    fight([sq_bossbattle_shrieker, sq_bossbattle_shrieker_1, sq_bossbattle_shrieker_2, sq_bossbattle_shrieker_3, sq_bossbattle_snipers_reinf01, sq_bossbattle_snipers_reinf01_1, sq_bossbattle_snipers_reinf02, sq_bossbattle_snipers_reinf02_1], [])
    fight([sq_bossbattle_reinf01_3rd, sq_bossbattle_reinf01_4th, sq_bossbattle_reinf01_2nd], [])
    fight([sq_bossbattle_reinf02_1st, sq_bossbattle_reinf02_3rd, sq_bossbattle_reinf02_4th], [])
    fight([sq_bossbattle_reinf03_bounty, sq_bossbattle_reinf03_4th, sq_bossbattle_reinf03_1st, sq_bossbattle_reinf03_3rd], [])
    wait_fall(sq_bossbattle_boss01__ogre)
    sleep_until(squads_dead([sq_bossbattle_boss01, sq_bossbattle_hive01, sq_bossbattle_hive02, sq_bossbattle_hive03, sq_bossbattle_hive04, sq_bossbattle_snipers01, sq_bossbattle_snipers01_1, sq_bossbattle_snipers02, sq_bossbattle_snipers03, sq_bossbattle_ground01, sq_bossbattle_ground01_1, sq_bossbattle_ground02, sq_bossbattle_ground02_1, sq_bossbattle_sword_knight, sq_bossbattle_sword_knight_1, sq_dropship_hive01], []))
    boss_done = true

def boss_cleared():
    return boss_done
