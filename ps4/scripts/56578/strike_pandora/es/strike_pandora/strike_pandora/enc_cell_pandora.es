# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_pandora\strike_pandora\enc_cell_pandora.es
#
# The cell: the encounter of cell_intro and cell_boss, in the bundle whose group id is
# 0xc6b5b997 (slice set 24, region cell; its name was not found, so the file name is ours). The
# guards in three rounds at the guard volumes, the bridge and the blademasters at the bridge
# volumes, then the boss with its adds. Authored from the row names (the bundle lists three
# objectives: obj_cell_pandora, obj_cell_initial and obj_cell_bridge; that the guards come
# first, the bridge next and the boss last is our reading of the volumes' names and of the phase
# names cell_intro and cell_boss); the squads of each round are ours. The boss squad has no
# actor row: it is waited on as a squad. Not written: the ammo squads, the crow advance volume,
# the quarantine and no-stand volumes, the slippery hop-on and the wave announcement sequence.

@activity_bundle(0xC6B5B997)
bool guard_done = false
bool bridge_done = false
bool boss_done = false
squad sq_boss
squad sq_adds1
squad sq_inconcievable
squad sq_adds2
squad sq_adds3
squad sq_adds4
squad sq_adds5
squad sq_adds6
squad sq_shrieker_always1
squad sq_shrieker_always2
squad sq_shrieker_always3
squad sq_shrieker_left1
squad sq_shrieker_left2
squad sq_shrieker_left3
squad sq_shrieker_left4
squad sq_shrieker_right1
squad sq_shrieker_right2
squad sq_shrieker_right3
squad sq_shrieker_right4
squad sq_fodder_left1
squad sq_fodder_left2
squad sq_fodder_left3
squad sq_fodder_right1
squad sq_fodder_right2
squad sq_fodder_right3
squad sq_enforcers
squad sq_anchor_left
squad sq_anchor_right
squad sq_goalie_left
squad sq_goalie_right
squad sq_bridge01
squad sq_bridge03
squad sq_bridge02
squad sq_bridge04
squad sq_turret_left
squad sq_turret_right
squad sq_named_knight
squad sq_named_wizard
squad sq_blademaster0
squad sq_blademaster1
squad sq_blademaster2
trigger_volume tv_guard_enter
player_trigger pt_guard_enter bind(tv_guard_enter)
trigger_volume tv_guard_mid
player_trigger pt_guard_mid bind(tv_guard_mid)
trigger_volume tv_guard_hall
player_trigger pt_guard_hall bind(tv_guard_hall)
trigger_volume tv_bridge_center
player_trigger pt_bridge_center bind(tv_bridge_center)
trigger_volume tv_far_platform
player_trigger pt_far_platform bind(tv_far_platform)
strike_pandora_squadwait cw_0
strike_pandora_squadwait cw_1
strike_pandora_squadwait cw_2
strike_pandora_squadwait cw_3
strike_pandora_squadwait cw_4
strike_pandora_squadwait cw_5
strike_pandora_squadwait cw_6
strike_pandora_squadwait cw_7
strike_pandora_squadwait cw_8
strike_pandora_squadwait cw_9
strike_pandora_squadwait cw_10
strike_pandora_squadwait cw_11
strike_pandora_squadwait cw_12
strike_pandora_squadwait cw_13
strike_pandora_squadwait cw_14
strike_pandora_squadwait cw_15
strike_pandora_squadwait cw_16
strike_pandora_squadwait cw_17
strike_pandora_squadwait cw_18
strike_pandora_squadwait cw_19
strike_pandora_squadwait cw_20
strike_pandora_squadwait cw_21
strike_pandora_squadwait cw_22
strike_pandora_squadwait cw_23
strike_pandora_squadwait cw_24
strike_pandora_squadwait cw_25
strike_pandora_squadwait cw_26
strike_pandora_squadwait cw_27
strike_pandora_squadwait cw_28
strike_pandora_squadwait cw_29
strike_pandora_squadwait cw_30
strike_pandora_squadwait cw_31
strike_pandora_squadwait cw_32
strike_pandora_squadwait cw_33
strike_pandora_squadwait cw_34
strike_pandora_squadwait cw_35
strike_pandora_squadwait cw_36
strike_pandora_squadwait cw_37
strike_pandora_squadwait cw_38
strike_pandora_squadwait cw_39
strike_pandora_squadwait cw_40

# The wait on a squad (ours, see strike_pandora_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_fodder_left1:
        cw_0.mark()
    if sq == sq_fodder_left2:
        cw_1.mark()
    if sq == sq_fodder_left3:
        cw_2.mark()
    if sq == sq_fodder_right1:
        cw_3.mark()
    if sq == sq_fodder_right2:
        cw_4.mark()
    if sq == sq_fodder_right3:
        cw_5.mark()
    if sq == sq_enforcers:
        cw_6.mark()
    if sq == sq_shrieker_always1:
        cw_7.mark()
    if sq == sq_shrieker_always2:
        cw_8.mark()
    if sq == sq_shrieker_always3:
        cw_9.mark()
    if sq == sq_anchor_left:
        cw_10.mark()
    if sq == sq_anchor_right:
        cw_11.mark()
    if sq == sq_goalie_left:
        cw_12.mark()
    if sq == sq_goalie_right:
        cw_13.mark()
    if sq == sq_turret_left:
        cw_14.mark()
    if sq == sq_turret_right:
        cw_15.mark()
    if sq == sq_shrieker_left1:
        cw_16.mark()
    if sq == sq_shrieker_left2:
        cw_17.mark()
    if sq == sq_shrieker_left3:
        cw_18.mark()
    if sq == sq_shrieker_left4:
        cw_19.mark()
    if sq == sq_shrieker_right1:
        cw_20.mark()
    if sq == sq_shrieker_right2:
        cw_21.mark()
    if sq == sq_shrieker_right3:
        cw_22.mark()
    if sq == sq_shrieker_right4:
        cw_23.mark()
    if sq == sq_named_knight:
        cw_24.mark()
    if sq == sq_named_wizard:
        cw_25.mark()
    if sq == sq_bridge01:
        cw_26.mark()
    if sq == sq_bridge03:
        cw_27.mark()
    if sq == sq_bridge02:
        cw_28.mark()
    if sq == sq_bridge04:
        cw_29.mark()
    if sq == sq_blademaster0:
        cw_30.mark()
    if sq == sq_blademaster1:
        cw_31.mark()
    if sq == sq_blademaster2:
        cw_32.mark()
    if sq == sq_adds1:
        cw_33.mark()
    if sq == sq_inconcievable:
        cw_34.mark()
    if sq == sq_adds2:
        cw_35.mark()
    if sq == sq_boss:
        cw_36.mark()
    if sq == sq_adds3:
        cw_37.mark()
    if sq == sq_adds4:
        cw_38.mark()
    if sq == sq_adds5:
        cw_39.mark()
    if sq == sq_adds6:
        cw_40.mark()
    pass

def squad_gone(sq):
    if sq == sq_fodder_left1:
        return cw_0.gone(sq_fodder_left1, "sq_fodder_left1", false, "")
    if sq == sq_fodder_left2:
        return cw_1.gone(sq_fodder_left2, "sq_fodder_left2", false, "")
    if sq == sq_fodder_left3:
        return cw_2.gone(sq_fodder_left3, "sq_fodder_left3", false, "")
    if sq == sq_fodder_right1:
        return cw_3.gone(sq_fodder_right1, "sq_fodder_right1", false, "")
    if sq == sq_fodder_right2:
        return cw_4.gone(sq_fodder_right2, "sq_fodder_right2", false, "")
    if sq == sq_fodder_right3:
        return cw_5.gone(sq_fodder_right3, "sq_fodder_right3", false, "")
    if sq == sq_enforcers:
        return cw_6.gone(sq_enforcers, "sq_enforcers", false, "")
    if sq == sq_shrieker_always1:
        return cw_7.gone(sq_shrieker_always1, "sq_shrieker_always1", false, "")
    if sq == sq_shrieker_always2:
        return cw_8.gone(sq_shrieker_always2, "sq_shrieker_always2", false, "")
    if sq == sq_shrieker_always3:
        return cw_9.gone(sq_shrieker_always3, "sq_shrieker_always3", false, "")
    if sq == sq_anchor_left:
        return cw_10.gone(sq_anchor_left, "sq_anchor_left", false, "")
    if sq == sq_anchor_right:
        return cw_11.gone(sq_anchor_right, "sq_anchor_right", false, "")
    if sq == sq_goalie_left:
        return cw_12.gone(sq_goalie_left, "sq_goalie_left", false, "")
    if sq == sq_goalie_right:
        return cw_13.gone(sq_goalie_right, "sq_goalie_right", false, "")
    if sq == sq_turret_left:
        return cw_14.gone(sq_turret_left, "sq_turret_left", false, "")
    if sq == sq_turret_right:
        return cw_15.gone(sq_turret_right, "sq_turret_right", false, "")
    if sq == sq_shrieker_left1:
        return cw_16.gone(sq_shrieker_left1, "sq_shrieker_left1", false, "")
    if sq == sq_shrieker_left2:
        return cw_17.gone(sq_shrieker_left2, "sq_shrieker_left2", false, "")
    if sq == sq_shrieker_left3:
        return cw_18.gone(sq_shrieker_left3, "sq_shrieker_left3", false, "")
    if sq == sq_shrieker_left4:
        return cw_19.gone(sq_shrieker_left4, "sq_shrieker_left4", false, "")
    if sq == sq_shrieker_right1:
        return cw_20.gone(sq_shrieker_right1, "sq_shrieker_right1", false, "")
    if sq == sq_shrieker_right2:
        return cw_21.gone(sq_shrieker_right2, "sq_shrieker_right2", false, "")
    if sq == sq_shrieker_right3:
        return cw_22.gone(sq_shrieker_right3, "sq_shrieker_right3", false, "")
    if sq == sq_shrieker_right4:
        return cw_23.gone(sq_shrieker_right4, "sq_shrieker_right4", false, "")
    if sq == sq_named_knight:
        return cw_24.gone(sq_named_knight, "sq_named_knight", false, "")
    if sq == sq_named_wizard:
        return cw_25.gone(sq_named_wizard, "sq_named_wizard", false, "")
    if sq == sq_bridge01:
        return cw_26.gone(sq_bridge01, "sq_bridge01", false, "")
    if sq == sq_bridge03:
        return cw_27.gone(sq_bridge03, "sq_bridge03", false, "")
    if sq == sq_bridge02:
        return cw_28.gone(sq_bridge02, "sq_bridge02", false, "")
    if sq == sq_bridge04:
        return cw_29.gone(sq_bridge04, "sq_bridge04", false, "")
    if sq == sq_blademaster0:
        return cw_30.gone(sq_blademaster0, "sq_blademaster0", false, "")
    if sq == sq_blademaster1:
        return cw_31.gone(sq_blademaster1, "sq_blademaster1", false, "")
    if sq == sq_blademaster2:
        return cw_32.gone(sq_blademaster2, "sq_blademaster2", false, "")
    if sq == sq_adds1:
        return cw_33.gone(sq_adds1, "sq_adds1", true, "in the last fight of this world, before its end")
    if sq == sq_inconcievable:
        return cw_34.gone(sq_inconcievable, "sq_inconcievable", true, "in the last fight of this world, before its end")
    if sq == sq_adds2:
        return cw_35.gone(sq_adds2, "sq_adds2", true, "in the last fight of this world, before its end")
    if sq == sq_boss:
        return cw_36.gone(sq_boss, "sq_boss", true, "in the last fight of this world, before its end")
    if sq == sq_adds3:
        return cw_37.gone(sq_adds3, "sq_adds3", true, "in the last fight of this world, before its end")
    if sq == sq_adds4:
        return cw_38.gone(sq_adds4, "sq_adds4", true, "in the last fight of this world, before its end")
    if sq == sq_adds5:
        return cw_39.gone(sq_adds5, "sq_adds5", true, "in the last fight of this world, before its end")
    if sq == sq_adds6:
        return cw_40.gone(sq_adds6, "sq_adds6", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_fodder_left1, "sq_fodder_left1", false, "") or held
        held = cw_1.observe(sq_fodder_left2, "sq_fodder_left2", false, "") or held
        held = cw_2.observe(sq_fodder_left3, "sq_fodder_left3", false, "") or held
        held = cw_3.observe(sq_fodder_right1, "sq_fodder_right1", false, "") or held
        held = cw_4.observe(sq_fodder_right2, "sq_fodder_right2", false, "") or held
        held = cw_5.observe(sq_fodder_right3, "sq_fodder_right3", false, "") or held
        held = cw_6.observe(sq_enforcers, "sq_enforcers", false, "") or held
        held = cw_7.observe(sq_shrieker_always1, "sq_shrieker_always1", false, "") or held
        held = cw_8.observe(sq_shrieker_always2, "sq_shrieker_always2", false, "") or held
        held = cw_9.observe(sq_shrieker_always3, "sq_shrieker_always3", false, "") or held
        held = cw_10.observe(sq_anchor_left, "sq_anchor_left", false, "") or held
        held = cw_11.observe(sq_anchor_right, "sq_anchor_right", false, "") or held
        held = cw_12.observe(sq_goalie_left, "sq_goalie_left", false, "") or held
        held = cw_13.observe(sq_goalie_right, "sq_goalie_right", false, "") or held
        held = cw_14.observe(sq_turret_left, "sq_turret_left", false, "") or held
        held = cw_15.observe(sq_turret_right, "sq_turret_right", false, "") or held
        held = cw_16.observe(sq_shrieker_left1, "sq_shrieker_left1", false, "") or held
        held = cw_17.observe(sq_shrieker_left2, "sq_shrieker_left2", false, "") or held
        held = cw_18.observe(sq_shrieker_left3, "sq_shrieker_left3", false, "") or held
        held = cw_19.observe(sq_shrieker_left4, "sq_shrieker_left4", false, "") or held
        held = cw_20.observe(sq_shrieker_right1, "sq_shrieker_right1", false, "") or held
        held = cw_21.observe(sq_shrieker_right2, "sq_shrieker_right2", false, "") or held
        held = cw_22.observe(sq_shrieker_right3, "sq_shrieker_right3", false, "") or held
        held = cw_23.observe(sq_shrieker_right4, "sq_shrieker_right4", false, "") or held
        held = cw_24.observe(sq_named_knight, "sq_named_knight", false, "") or held
        held = cw_25.observe(sq_named_wizard, "sq_named_wizard", false, "") or held
        held = cw_26.observe(sq_bridge01, "sq_bridge01", false, "") or held
        held = cw_27.observe(sq_bridge03, "sq_bridge03", false, "") or held
        held = cw_28.observe(sq_bridge02, "sq_bridge02", false, "") or held
        held = cw_29.observe(sq_bridge04, "sq_bridge04", false, "") or held
        held = cw_30.observe(sq_blademaster0, "sq_blademaster0", false, "") or held
        held = cw_31.observe(sq_blademaster1, "sq_blademaster1", false, "") or held
        held = cw_32.observe(sq_blademaster2, "sq_blademaster2", false, "") or held
        held = cw_33.observe(sq_adds1, "sq_adds1", true, "in the last fight of this world, before its end") or held
        held = cw_34.observe(sq_inconcievable, "sq_inconcievable", true, "in the last fight of this world, before its end") or held
        held = cw_35.observe(sq_adds2, "sq_adds2", true, "in the last fight of this world, before its end") or held
        held = cw_36.observe(sq_boss, "sq_boss", true, "in the last fight of this world, before its end") or held
        held = cw_37.observe(sq_adds3, "sq_adds3", true, "in the last fight of this world, before its end") or held
        held = cw_38.observe(sq_adds4, "sq_adds4", true, "in the last fight of this world, before its end") or held
        held = cw_39.observe(sq_adds5, "sq_adds5", true, "in the last fight of this world, before its end") or held
        held = cw_40.observe(sq_adds6, "sq_adds6", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_pandora: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_32.pending() or cw_33.pending() or cw_35.pending() or cw_37.pending() or cw_38.pending() or cw_39.pending() or cw_40.pending():
            if idle_after([sq_fodder_left1, sq_fodder_left2, sq_fodder_left3, sq_fodder_right1, sq_fodder_right2, sq_fodder_right3, sq_enforcers, sq_shrieker_always1, sq_shrieker_always2, sq_shrieker_always3, sq_anchor_left, sq_anchor_right, sq_goalie_left, sq_goalie_right, sq_turret_left, sq_turret_right, sq_shrieker_left1, sq_shrieker_left2, sq_shrieker_left3, sq_shrieker_left4, sq_shrieker_right1, sq_shrieker_right2, sq_shrieker_right3, sq_shrieker_right4, sq_named_knight, sq_named_wizard, sq_bridge01, sq_bridge03, sq_bridge02, sq_bridge04, sq_blademaster0, sq_blademaster1, sq_blademaster2, sq_adds1, sq_inconcievable, sq_adds2, sq_boss, sq_adds3, sq_adds4, sq_adds5, sq_adds6], []) > 0:
                cw_0.give_up("sq_fodder_left1", sq_fodder_left1, true)
                cw_1.give_up("sq_fodder_left2", sq_fodder_left2, true)
                cw_2.give_up("sq_fodder_left3", sq_fodder_left3, false)
                cw_3.give_up("sq_fodder_right1", sq_fodder_right1, true)
                cw_4.give_up("sq_fodder_right2", sq_fodder_right2, true)
                cw_5.give_up("sq_fodder_right3", sq_fodder_right3, false)
                cw_6.give_up("sq_enforcers", sq_enforcers, false)
                cw_7.give_up("sq_shrieker_always1", sq_shrieker_always1, true)
                cw_8.give_up("sq_shrieker_always2", sq_shrieker_always2, true)
                cw_9.give_up("sq_shrieker_always3", sq_shrieker_always3, true)
                cw_10.give_up("sq_anchor_left", sq_anchor_left, false)
                cw_11.give_up("sq_anchor_right", sq_anchor_right, false)
                cw_12.give_up("sq_goalie_left", sq_goalie_left, false)
                cw_13.give_up("sq_goalie_right", sq_goalie_right, false)
                cw_14.give_up("sq_turret_left", sq_turret_left, true)
                cw_15.give_up("sq_turret_right", sq_turret_right, true)
                cw_16.give_up("sq_shrieker_left1", sq_shrieker_left1, true)
                cw_17.give_up("sq_shrieker_left2", sq_shrieker_left2, true)
                cw_18.give_up("sq_shrieker_left3", sq_shrieker_left3, true)
                cw_19.give_up("sq_shrieker_left4", sq_shrieker_left4, true)
                cw_20.give_up("sq_shrieker_right1", sq_shrieker_right1, true)
                cw_21.give_up("sq_shrieker_right2", sq_shrieker_right2, true)
                cw_22.give_up("sq_shrieker_right3", sq_shrieker_right3, true)
                cw_23.give_up("sq_shrieker_right4", sq_shrieker_right4, true)
                cw_24.give_up("sq_named_knight", sq_named_knight, true)
                cw_25.give_up("sq_named_wizard", sq_named_wizard, true)
                cw_26.give_up("sq_bridge01", sq_bridge01, true)
                cw_27.give_up("sq_bridge03", sq_bridge03, true)
                cw_28.give_up("sq_bridge02", sq_bridge02, true)
                cw_29.give_up("sq_bridge04", sq_bridge04, true)
                cw_30.give_up("sq_blademaster0", sq_blademaster0, true)
                cw_31.give_up("sq_blademaster1", sq_blademaster1, true)
                cw_32.give_up("sq_blademaster2", sq_blademaster2, true)
                cw_33.give_up("sq_adds1", sq_adds1, false)
                cw_35.give_up("sq_adds2", sq_adds2, true)
                cw_37.give_up("sq_adds3", sq_adds3, true)
                cw_38.give_up("sq_adds4", sq_adds4, false)
                cw_39.give_up("sq_adds5", sq_adds5, false)
                cw_40.give_up("sq_adds6", sq_adds6, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_fodder_left1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fodder_left2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fodder_right1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fodder_right2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shrieker_always1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shrieker_always2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shrieker_always3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_turret_left:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_turret_right:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shrieker_left1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shrieker_left2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shrieker_left3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shrieker_left4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shrieker_right1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shrieker_right2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shrieker_right3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shrieker_right4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_named_knight:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_named_wizard:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bridge01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bridge03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bridge02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bridge04:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_blademaster0:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_blademaster1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_blademaster2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_inconcievable:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_adds2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_adds3:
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
    if sq == sq_fodder_left1:
        return cw_0.still_for()
    if sq == sq_fodder_left2:
        return cw_1.still_for()
    if sq == sq_fodder_left3:
        return cw_2.still_for()
    if sq == sq_fodder_right1:
        return cw_3.still_for()
    if sq == sq_fodder_right2:
        return cw_4.still_for()
    if sq == sq_fodder_right3:
        return cw_5.still_for()
    if sq == sq_enforcers:
        return cw_6.still_for()
    if sq == sq_shrieker_always1:
        return cw_7.still_for()
    if sq == sq_shrieker_always2:
        return cw_8.still_for()
    if sq == sq_shrieker_always3:
        return cw_9.still_for()
    if sq == sq_anchor_left:
        return cw_10.still_for()
    if sq == sq_anchor_right:
        return cw_11.still_for()
    if sq == sq_goalie_left:
        return cw_12.still_for()
    if sq == sq_goalie_right:
        return cw_13.still_for()
    if sq == sq_turret_left:
        return cw_14.still_for()
    if sq == sq_turret_right:
        return cw_15.still_for()
    if sq == sq_shrieker_left1:
        return cw_16.still_for()
    if sq == sq_shrieker_left2:
        return cw_17.still_for()
    if sq == sq_shrieker_left3:
        return cw_18.still_for()
    if sq == sq_shrieker_left4:
        return cw_19.still_for()
    if sq == sq_shrieker_right1:
        return cw_20.still_for()
    if sq == sq_shrieker_right2:
        return cw_21.still_for()
    if sq == sq_shrieker_right3:
        return cw_22.still_for()
    if sq == sq_shrieker_right4:
        return cw_23.still_for()
    if sq == sq_named_knight:
        return cw_24.still_for()
    if sq == sq_named_wizard:
        return cw_25.still_for()
    if sq == sq_bridge01:
        return cw_26.still_for()
    if sq == sq_bridge03:
        return cw_27.still_for()
    if sq == sq_bridge02:
        return cw_28.still_for()
    if sq == sq_bridge04:
        return cw_29.still_for()
    if sq == sq_blademaster0:
        return cw_30.still_for()
    if sq == sq_blademaster1:
        return cw_31.still_for()
    if sq == sq_blademaster2:
        return cw_32.still_for()
    if sq == sq_adds1:
        return cw_33.still_for()
    if sq == sq_inconcievable:
        return cw_34.still_for()
    if sq == sq_adds2:
        return cw_35.still_for()
    if sq == sq_boss:
        return cw_36.still_for()
    if sq == sq_adds3:
        return cw_37.still_for()
    if sq == sq_adds4:
        return cw_38.still_for()
    if sq == sq_adds5:
        return cw_39.still_for()
    if sq == sq_adds6:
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

def begin_guard():
    sc_guard.wake()

script sc_guard():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from tester runs
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_guard_enter.reset()
    pt_guard_mid.reset()
    pt_guard_hall.reset()
    sleep_until(pt_guard_enter.is_triggered())
    fight([sq_fodder_left1, sq_fodder_left2, sq_fodder_left3, sq_fodder_right1, sq_fodder_right2, sq_fodder_right3, sq_enforcers])
    sleep_until(pt_guard_mid.is_triggered())
    fight([sq_shrieker_always1, sq_shrieker_always2, sq_shrieker_always3, sq_anchor_left, sq_anchor_right, sq_goalie_left, sq_goalie_right, sq_turret_left, sq_turret_right])
    sleep_until(pt_guard_hall.is_triggered())
    fight([sq_shrieker_left1, sq_shrieker_left2, sq_shrieker_left3, sq_shrieker_left4, sq_shrieker_right1, sq_shrieker_right2, sq_shrieker_right3, sq_shrieker_right4, sq_named_knight, sq_named_wizard])
    guard_done = true

def guard_cleared():
    return guard_done

def begin_bridge():
    sc_bridge.wake()

script sc_bridge():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from tester runs
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_bridge_center.reset()
    pt_far_platform.reset()
    sleep_until(pt_bridge_center.is_triggered())
    fight([sq_bridge01, sq_bridge03, sq_bridge02, sq_bridge04])
    sleep_until(pt_far_platform.is_triggered())
    fight([sq_blademaster0, sq_blademaster1, sq_blademaster2])
    bridge_done = true

def bridge_cleared():
    return bridge_done

def begin_boss():
    sc_boss.wake()

# The first adds, then the boss with the next ones; the last adds come when the boss is down.
script sc_boss():
    fight([sq_adds1, sq_inconcievable, sq_adds2])
    place_group([sq_boss, sq_adds3, sq_adds4])
    sleep_until(group_dead([sq_boss]))
    fight([sq_adds3, sq_adds4, sq_adds5, sq_adds6])
    boss_done = true

def boss_dead():
    return boss_done

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_boss.area_passed()
