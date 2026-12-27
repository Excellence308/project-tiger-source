# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_deja\mission_deja\bundle_f3b33635.es
#
# The launch tubes: the bundle 0xf3b33635 (slice set 24; no name found for it). Written: the
# squads one run of the live capture shows change, in that order: the D ambush's first-wave
# anchors 0 and 2, then 1; the second wave's anchors and skirmishers; the third wave's Hive
# anchors 0 and 1 with Hive assault 0; Hive assault 1; the first-wave snipers, the third wave's
# Fallen anchor and snipers, Hive assault 2; the E ambush's snipers, skirmishers and turret squad;
# the F ambush's wizard 0 with hunter 0; the third and fourth door devices and the third door's
# lock devices. Not written: the F ambush's suppressor, the E ambush's suppressors, the E and F
# triggers and volumes, the Taken fx object, the kill volumes, the trooper utility objects and the
# squad groups: one run of the live capture does not show them change and what places them is not
# in the rows.

@activity_bundle(0xf3b33635)
bool d_done = false
bool e_done = false
bool f_done = false
device third_door_device
device fourth_door_device
static_array<squad, 3> ambush_d_wave_1_anchor_squads
static_array<squad, 2> ambush_d_wave_2_anchor_squads
static_array<squad, 4> ambush_d_wave_2_skirmisher_squads
static_array<squad, 2> ambush_d_wave_3_hive_anchor_squads
static_array<squad, 3> ambush_d_wave_3_hive_assault_squads
static_array<squad, 4> ambush_d_wave_1_sniper_squads
static_array<squad, 1> ambush_d_wave_3_fallen_anchor_squads
static_array<squad, 6> ambush_d_wave_3_fallen_sniper_squads
static_array<squad, 3> ambush_e_sniper_squads
static_array<squad, 3> ambush_e_skirmisher_squads
static_array<squad, 1> ambush_f_wizard_squads
static_array<squad, 1> ambush_f_hunter_squads
squad ambush_e_turret_squad
static_array<mission_deja_lock, 3> third_door_locks
mission_deja_squadwait cw_0
mission_deja_squadwait cw_1
mission_deja_squadwait cw_2
mission_deja_squadwait cw_3
mission_deja_squadwait cw_4
mission_deja_squadwait cw_5
mission_deja_squadwait cw_6
mission_deja_squadwait cw_7
mission_deja_squadwait cw_8
mission_deja_squadwait cw_9
mission_deja_squadwait cw_10
mission_deja_squadwait cw_11
mission_deja_squadwait cw_12
mission_deja_squadwait cw_13
mission_deja_squadwait cw_14
mission_deja_squadwait cw_15
mission_deja_squadwait cw_16
mission_deja_squadwait cw_17
mission_deja_squadwait cw_18
mission_deja_squadwait cw_19
mission_deja_squadwait cw_20
mission_deja_squadwait cw_21
mission_deja_squadwait cw_22
mission_deja_squadwait cw_23
mission_deja_squadwait cw_24
mission_deja_squadwait cw_25
mission_deja_squadwait cw_26
mission_deja_squadwait cw_27
mission_deja_squadwait cw_28
mission_deja_squadwait cw_29
mission_deja_squadwait cw_30
mission_deja_squadwait cw_31
mission_deja_squadwait cw_32
mission_deja_squadwait cw_33

def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_deja_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == ambush_d_wave_1_anchor_squads[0]:
        cw_0.mark()
    if sq == ambush_d_wave_1_anchor_squads[2]:
        cw_1.mark()
    if sq == ambush_d_wave_1_anchor_squads[1]:
        cw_2.mark()
    if sq == ambush_d_wave_2_anchor_squads[0]:
        cw_3.mark()
    if sq == ambush_d_wave_2_anchor_squads[1]:
        cw_4.mark()
    if sq == ambush_d_wave_2_skirmisher_squads[0]:
        cw_5.mark()
    if sq == ambush_d_wave_2_skirmisher_squads[1]:
        cw_6.mark()
    if sq == ambush_d_wave_2_skirmisher_squads[2]:
        cw_7.mark()
    if sq == ambush_d_wave_2_skirmisher_squads[3]:
        cw_8.mark()
    if sq == ambush_d_wave_3_hive_anchor_squads[0]:
        cw_9.mark()
    if sq == ambush_d_wave_3_hive_anchor_squads[1]:
        cw_10.mark()
    if sq == ambush_d_wave_3_hive_assault_squads[0]:
        cw_11.mark()
    if sq == ambush_d_wave_3_hive_assault_squads[1]:
        cw_12.mark()
    if sq == ambush_d_wave_1_sniper_squads[0]:
        cw_13.mark()
    if sq == ambush_d_wave_1_sniper_squads[1]:
        cw_14.mark()
    if sq == ambush_d_wave_1_sniper_squads[2]:
        cw_15.mark()
    if sq == ambush_d_wave_1_sniper_squads[3]:
        cw_16.mark()
    if sq == ambush_d_wave_3_fallen_anchor_squads[0]:
        cw_17.mark()
    if sq == ambush_d_wave_3_fallen_sniper_squads[0]:
        cw_18.mark()
    if sq == ambush_d_wave_3_fallen_sniper_squads[1]:
        cw_19.mark()
    if sq == ambush_d_wave_3_fallen_sniper_squads[2]:
        cw_20.mark()
    if sq == ambush_d_wave_3_fallen_sniper_squads[3]:
        cw_21.mark()
    if sq == ambush_d_wave_3_fallen_sniper_squads[4]:
        cw_22.mark()
    if sq == ambush_d_wave_3_fallen_sniper_squads[5]:
        cw_23.mark()
    if sq == ambush_d_wave_3_hive_assault_squads[2]:
        cw_24.mark()
    if sq == ambush_e_sniper_squads[0]:
        cw_25.mark()
    if sq == ambush_e_sniper_squads[1]:
        cw_26.mark()
    if sq == ambush_e_sniper_squads[2]:
        cw_27.mark()
    if sq == ambush_e_skirmisher_squads[0]:
        cw_28.mark()
    if sq == ambush_e_skirmisher_squads[1]:
        cw_29.mark()
    if sq == ambush_e_skirmisher_squads[2]:
        cw_30.mark()
    if sq == ambush_e_turret_squad:
        cw_31.mark()
    if sq == ambush_f_wizard_squads[0]:
        cw_32.mark()
    if sq == ambush_f_hunter_squads[0]:
        cw_33.mark()
    pass

def squad_gone(sq):
    if sq == ambush_d_wave_1_anchor_squads[0]:
        return cw_0.gone(ambush_d_wave_1_anchor_squads[0], "ambush_d_wave_1_anchor_squads[0]", false, "")
    if sq == ambush_d_wave_1_anchor_squads[2]:
        return cw_1.gone(ambush_d_wave_1_anchor_squads[2], "ambush_d_wave_1_anchor_squads[2]", false, "")
    if sq == ambush_d_wave_1_anchor_squads[1]:
        return cw_2.gone(ambush_d_wave_1_anchor_squads[1], "ambush_d_wave_1_anchor_squads[1]", false, "")
    if sq == ambush_d_wave_2_anchor_squads[0]:
        return cw_3.gone(ambush_d_wave_2_anchor_squads[0], "ambush_d_wave_2_anchor_squads[0]", false, "")
    if sq == ambush_d_wave_2_anchor_squads[1]:
        return cw_4.gone(ambush_d_wave_2_anchor_squads[1], "ambush_d_wave_2_anchor_squads[1]", false, "")
    if sq == ambush_d_wave_2_skirmisher_squads[0]:
        return cw_5.gone(ambush_d_wave_2_skirmisher_squads[0], "ambush_d_wave_2_skirmisher_squads[0]", false, "")
    if sq == ambush_d_wave_2_skirmisher_squads[1]:
        return cw_6.gone(ambush_d_wave_2_skirmisher_squads[1], "ambush_d_wave_2_skirmisher_squads[1]", false, "")
    if sq == ambush_d_wave_2_skirmisher_squads[2]:
        return cw_7.gone(ambush_d_wave_2_skirmisher_squads[2], "ambush_d_wave_2_skirmisher_squads[2]", false, "")
    if sq == ambush_d_wave_2_skirmisher_squads[3]:
        return cw_8.gone(ambush_d_wave_2_skirmisher_squads[3], "ambush_d_wave_2_skirmisher_squads[3]", false, "")
    if sq == ambush_d_wave_3_hive_anchor_squads[0]:
        return cw_9.gone(ambush_d_wave_3_hive_anchor_squads[0], "ambush_d_wave_3_hive_anchor_squads[0]", false, "")
    if sq == ambush_d_wave_3_hive_anchor_squads[1]:
        return cw_10.gone(ambush_d_wave_3_hive_anchor_squads[1], "ambush_d_wave_3_hive_anchor_squads[1]", false, "")
    if sq == ambush_d_wave_3_hive_assault_squads[0]:
        return cw_11.gone(ambush_d_wave_3_hive_assault_squads[0], "ambush_d_wave_3_hive_assault_squads[0]", false, "")
    if sq == ambush_d_wave_3_hive_assault_squads[1]:
        return cw_12.gone(ambush_d_wave_3_hive_assault_squads[1], "ambush_d_wave_3_hive_assault_squads[1]", false, "")
    if sq == ambush_d_wave_1_sniper_squads[0]:
        return cw_13.gone(ambush_d_wave_1_sniper_squads[0], "ambush_d_wave_1_sniper_squads[0]", false, "")
    if sq == ambush_d_wave_1_sniper_squads[1]:
        return cw_14.gone(ambush_d_wave_1_sniper_squads[1], "ambush_d_wave_1_sniper_squads[1]", false, "")
    if sq == ambush_d_wave_1_sniper_squads[2]:
        return cw_15.gone(ambush_d_wave_1_sniper_squads[2], "ambush_d_wave_1_sniper_squads[2]", false, "")
    if sq == ambush_d_wave_1_sniper_squads[3]:
        return cw_16.gone(ambush_d_wave_1_sniper_squads[3], "ambush_d_wave_1_sniper_squads[3]", false, "")
    if sq == ambush_d_wave_3_fallen_anchor_squads[0]:
        return cw_17.gone(ambush_d_wave_3_fallen_anchor_squads[0], "ambush_d_wave_3_fallen_anchor_squads[0]", false, "")
    if sq == ambush_d_wave_3_fallen_sniper_squads[0]:
        return cw_18.gone(ambush_d_wave_3_fallen_sniper_squads[0], "ambush_d_wave_3_fallen_sniper_squads[0]", false, "")
    if sq == ambush_d_wave_3_fallen_sniper_squads[1]:
        return cw_19.gone(ambush_d_wave_3_fallen_sniper_squads[1], "ambush_d_wave_3_fallen_sniper_squads[1]", false, "")
    if sq == ambush_d_wave_3_fallen_sniper_squads[2]:
        return cw_20.gone(ambush_d_wave_3_fallen_sniper_squads[2], "ambush_d_wave_3_fallen_sniper_squads[2]", false, "")
    if sq == ambush_d_wave_3_fallen_sniper_squads[3]:
        return cw_21.gone(ambush_d_wave_3_fallen_sniper_squads[3], "ambush_d_wave_3_fallen_sniper_squads[3]", false, "")
    if sq == ambush_d_wave_3_fallen_sniper_squads[4]:
        return cw_22.gone(ambush_d_wave_3_fallen_sniper_squads[4], "ambush_d_wave_3_fallen_sniper_squads[4]", false, "")
    if sq == ambush_d_wave_3_fallen_sniper_squads[5]:
        return cw_23.gone(ambush_d_wave_3_fallen_sniper_squads[5], "ambush_d_wave_3_fallen_sniper_squads[5]", false, "")
    if sq == ambush_d_wave_3_hive_assault_squads[2]:
        return cw_24.gone(ambush_d_wave_3_hive_assault_squads[2], "ambush_d_wave_3_hive_assault_squads[2]", false, "")
    if sq == ambush_e_sniper_squads[0]:
        return cw_25.gone(ambush_e_sniper_squads[0], "ambush_e_sniper_squads[0]", false, "")
    if sq == ambush_e_sniper_squads[1]:
        return cw_26.gone(ambush_e_sniper_squads[1], "ambush_e_sniper_squads[1]", false, "")
    if sq == ambush_e_sniper_squads[2]:
        return cw_27.gone(ambush_e_sniper_squads[2], "ambush_e_sniper_squads[2]", false, "")
    if sq == ambush_e_skirmisher_squads[0]:
        return cw_28.gone(ambush_e_skirmisher_squads[0], "ambush_e_skirmisher_squads[0]", false, "")
    if sq == ambush_e_skirmisher_squads[1]:
        return cw_29.gone(ambush_e_skirmisher_squads[1], "ambush_e_skirmisher_squads[1]", false, "")
    if sq == ambush_e_skirmisher_squads[2]:
        return cw_30.gone(ambush_e_skirmisher_squads[2], "ambush_e_skirmisher_squads[2]", false, "")
    if sq == ambush_e_turret_squad:
        return cw_31.gone(ambush_e_turret_squad, "ambush_e_turret_squad", false, "")
    if sq == ambush_f_wizard_squads[0]:
        return cw_32.gone(ambush_f_wizard_squads[0], "ambush_f_wizard_squads[0]", true, "in the last fight of this world, before its end")
    if sq == ambush_f_hunter_squads[0]:
        return cw_33.gone(ambush_f_hunter_squads[0], "ambush_f_hunter_squads[0]", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(ambush_d_wave_1_anchor_squads[0], "ambush_d_wave_1_anchor_squads[0]", false, "") or held
        held = cw_1.observe(ambush_d_wave_1_anchor_squads[2], "ambush_d_wave_1_anchor_squads[2]", false, "") or held
        held = cw_2.observe(ambush_d_wave_1_anchor_squads[1], "ambush_d_wave_1_anchor_squads[1]", false, "") or held
        held = cw_3.observe(ambush_d_wave_2_anchor_squads[0], "ambush_d_wave_2_anchor_squads[0]", false, "") or held
        held = cw_4.observe(ambush_d_wave_2_anchor_squads[1], "ambush_d_wave_2_anchor_squads[1]", false, "") or held
        held = cw_5.observe(ambush_d_wave_2_skirmisher_squads[0], "ambush_d_wave_2_skirmisher_squads[0]", false, "") or held
        held = cw_6.observe(ambush_d_wave_2_skirmisher_squads[1], "ambush_d_wave_2_skirmisher_squads[1]", false, "") or held
        held = cw_7.observe(ambush_d_wave_2_skirmisher_squads[2], "ambush_d_wave_2_skirmisher_squads[2]", false, "") or held
        held = cw_8.observe(ambush_d_wave_2_skirmisher_squads[3], "ambush_d_wave_2_skirmisher_squads[3]", false, "") or held
        held = cw_9.observe(ambush_d_wave_3_hive_anchor_squads[0], "ambush_d_wave_3_hive_anchor_squads[0]", false, "") or held
        held = cw_10.observe(ambush_d_wave_3_hive_anchor_squads[1], "ambush_d_wave_3_hive_anchor_squads[1]", false, "") or held
        held = cw_11.observe(ambush_d_wave_3_hive_assault_squads[0], "ambush_d_wave_3_hive_assault_squads[0]", false, "") or held
        held = cw_12.observe(ambush_d_wave_3_hive_assault_squads[1], "ambush_d_wave_3_hive_assault_squads[1]", false, "") or held
        held = cw_13.observe(ambush_d_wave_1_sniper_squads[0], "ambush_d_wave_1_sniper_squads[0]", false, "") or held
        held = cw_14.observe(ambush_d_wave_1_sniper_squads[1], "ambush_d_wave_1_sniper_squads[1]", false, "") or held
        held = cw_15.observe(ambush_d_wave_1_sniper_squads[2], "ambush_d_wave_1_sniper_squads[2]", false, "") or held
        held = cw_16.observe(ambush_d_wave_1_sniper_squads[3], "ambush_d_wave_1_sniper_squads[3]", false, "") or held
        held = cw_17.observe(ambush_d_wave_3_fallen_anchor_squads[0], "ambush_d_wave_3_fallen_anchor_squads[0]", false, "") or held
        held = cw_18.observe(ambush_d_wave_3_fallen_sniper_squads[0], "ambush_d_wave_3_fallen_sniper_squads[0]", false, "") or held
        held = cw_19.observe(ambush_d_wave_3_fallen_sniper_squads[1], "ambush_d_wave_3_fallen_sniper_squads[1]", false, "") or held
        held = cw_20.observe(ambush_d_wave_3_fallen_sniper_squads[2], "ambush_d_wave_3_fallen_sniper_squads[2]", false, "") or held
        held = cw_21.observe(ambush_d_wave_3_fallen_sniper_squads[3], "ambush_d_wave_3_fallen_sniper_squads[3]", false, "") or held
        held = cw_22.observe(ambush_d_wave_3_fallen_sniper_squads[4], "ambush_d_wave_3_fallen_sniper_squads[4]", false, "") or held
        held = cw_23.observe(ambush_d_wave_3_fallen_sniper_squads[5], "ambush_d_wave_3_fallen_sniper_squads[5]", false, "") or held
        held = cw_24.observe(ambush_d_wave_3_hive_assault_squads[2], "ambush_d_wave_3_hive_assault_squads[2]", false, "") or held
        held = cw_25.observe(ambush_e_sniper_squads[0], "ambush_e_sniper_squads[0]", false, "") or held
        held = cw_26.observe(ambush_e_sniper_squads[1], "ambush_e_sniper_squads[1]", false, "") or held
        held = cw_27.observe(ambush_e_sniper_squads[2], "ambush_e_sniper_squads[2]", false, "") or held
        held = cw_28.observe(ambush_e_skirmisher_squads[0], "ambush_e_skirmisher_squads[0]", false, "") or held
        held = cw_29.observe(ambush_e_skirmisher_squads[1], "ambush_e_skirmisher_squads[1]", false, "") or held
        held = cw_30.observe(ambush_e_skirmisher_squads[2], "ambush_e_skirmisher_squads[2]", false, "") or held
        held = cw_31.observe(ambush_e_turret_squad, "ambush_e_turret_squad", false, "") or held
        held = cw_32.observe(ambush_f_wizard_squads[0], "ambush_f_wizard_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_33.observe(ambush_f_hunter_squads[0], "ambush_f_hunter_squads[0]", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_deja: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_32.pending() or cw_33.pending():
            if idle_after([ambush_d_wave_1_anchor_squads[0], ambush_d_wave_1_anchor_squads[2], ambush_d_wave_1_anchor_squads[1], ambush_d_wave_2_anchor_squads[0], ambush_d_wave_2_anchor_squads[1], ambush_d_wave_2_skirmisher_squads[0], ambush_d_wave_2_skirmisher_squads[1], ambush_d_wave_2_skirmisher_squads[2], ambush_d_wave_2_skirmisher_squads[3], ambush_d_wave_3_hive_anchor_squads[0], ambush_d_wave_3_hive_anchor_squads[1], ambush_d_wave_3_hive_assault_squads[0], ambush_d_wave_3_hive_assault_squads[1], ambush_d_wave_1_sniper_squads[0], ambush_d_wave_1_sniper_squads[1], ambush_d_wave_1_sniper_squads[2], ambush_d_wave_1_sniper_squads[3], ambush_d_wave_3_fallen_anchor_squads[0], ambush_d_wave_3_fallen_sniper_squads[0], ambush_d_wave_3_fallen_sniper_squads[1], ambush_d_wave_3_fallen_sniper_squads[2], ambush_d_wave_3_fallen_sniper_squads[3], ambush_d_wave_3_fallen_sniper_squads[4], ambush_d_wave_3_fallen_sniper_squads[5], ambush_d_wave_3_hive_assault_squads[2], ambush_e_sniper_squads[0], ambush_e_sniper_squads[1], ambush_e_sniper_squads[2], ambush_e_skirmisher_squads[0], ambush_e_skirmisher_squads[1], ambush_e_skirmisher_squads[2], ambush_e_turret_squad, ambush_f_wizard_squads[0], ambush_f_hunter_squads[0]], []) > 0:
                cw_0.give_up("ambush_d_wave_1_anchor_squads[0]", ambush_d_wave_1_anchor_squads[0], true)
                cw_1.give_up("ambush_d_wave_1_anchor_squads[2]", ambush_d_wave_1_anchor_squads[2], true)
                cw_2.give_up("ambush_d_wave_1_anchor_squads[1]", ambush_d_wave_1_anchor_squads[1], true)
                cw_3.give_up("ambush_d_wave_2_anchor_squads[0]", ambush_d_wave_2_anchor_squads[0], true)
                cw_4.give_up("ambush_d_wave_2_anchor_squads[1]", ambush_d_wave_2_anchor_squads[1], true)
                cw_5.give_up("ambush_d_wave_2_skirmisher_squads[0]", ambush_d_wave_2_skirmisher_squads[0], true)
                cw_6.give_up("ambush_d_wave_2_skirmisher_squads[1]", ambush_d_wave_2_skirmisher_squads[1], true)
                cw_7.give_up("ambush_d_wave_2_skirmisher_squads[2]", ambush_d_wave_2_skirmisher_squads[2], true)
                cw_8.give_up("ambush_d_wave_2_skirmisher_squads[3]", ambush_d_wave_2_skirmisher_squads[3], true)
                cw_9.give_up("ambush_d_wave_3_hive_anchor_squads[0]", ambush_d_wave_3_hive_anchor_squads[0], true)
                cw_10.give_up("ambush_d_wave_3_hive_anchor_squads[1]", ambush_d_wave_3_hive_anchor_squads[1], true)
                cw_11.give_up("ambush_d_wave_3_hive_assault_squads[0]", ambush_d_wave_3_hive_assault_squads[0], true)
                cw_12.give_up("ambush_d_wave_3_hive_assault_squads[1]", ambush_d_wave_3_hive_assault_squads[1], true)
                cw_13.give_up("ambush_d_wave_1_sniper_squads[0]", ambush_d_wave_1_sniper_squads[0], false)
                cw_14.give_up("ambush_d_wave_1_sniper_squads[1]", ambush_d_wave_1_sniper_squads[1], false)
                cw_15.give_up("ambush_d_wave_1_sniper_squads[2]", ambush_d_wave_1_sniper_squads[2], false)
                cw_16.give_up("ambush_d_wave_1_sniper_squads[3]", ambush_d_wave_1_sniper_squads[3], false)
                cw_17.give_up("ambush_d_wave_3_fallen_anchor_squads[0]", ambush_d_wave_3_fallen_anchor_squads[0], true)
                cw_18.give_up("ambush_d_wave_3_fallen_sniper_squads[0]", ambush_d_wave_3_fallen_sniper_squads[0], false)
                cw_19.give_up("ambush_d_wave_3_fallen_sniper_squads[1]", ambush_d_wave_3_fallen_sniper_squads[1], false)
                cw_20.give_up("ambush_d_wave_3_fallen_sniper_squads[2]", ambush_d_wave_3_fallen_sniper_squads[2], false)
                cw_21.give_up("ambush_d_wave_3_fallen_sniper_squads[3]", ambush_d_wave_3_fallen_sniper_squads[3], false)
                cw_22.give_up("ambush_d_wave_3_fallen_sniper_squads[4]", ambush_d_wave_3_fallen_sniper_squads[4], false)
                cw_23.give_up("ambush_d_wave_3_fallen_sniper_squads[5]", ambush_d_wave_3_fallen_sniper_squads[5], false)
                cw_24.give_up("ambush_d_wave_3_hive_assault_squads[2]", ambush_d_wave_3_hive_assault_squads[2], true)
                cw_25.give_up("ambush_e_sniper_squads[0]", ambush_e_sniper_squads[0], false)
                cw_26.give_up("ambush_e_sniper_squads[1]", ambush_e_sniper_squads[1], false)
                cw_27.give_up("ambush_e_sniper_squads[2]", ambush_e_sniper_squads[2], false)
                cw_28.give_up("ambush_e_skirmisher_squads[0]", ambush_e_skirmisher_squads[0], true)
                cw_29.give_up("ambush_e_skirmisher_squads[1]", ambush_e_skirmisher_squads[1], true)
                cw_30.give_up("ambush_e_skirmisher_squads[2]", ambush_e_skirmisher_squads[2], true)
                cw_31.give_up("ambush_e_turret_squad", ambush_e_turret_squad, true)
                cw_32.give_up("ambush_f_wizard_squads[0]", ambush_f_wizard_squads[0], true)
                cw_33.give_up("ambush_f_hunter_squads[0]", ambush_f_hunter_squads[0], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == ambush_d_wave_1_anchor_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_d_wave_1_anchor_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_d_wave_1_anchor_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_d_wave_2_anchor_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_d_wave_2_anchor_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_d_wave_2_skirmisher_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_d_wave_2_skirmisher_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_d_wave_2_skirmisher_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_d_wave_2_skirmisher_squads[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_d_wave_3_hive_anchor_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_d_wave_3_hive_anchor_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_d_wave_3_hive_assault_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_d_wave_3_hive_assault_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_d_wave_3_fallen_anchor_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_d_wave_3_hive_assault_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_e_skirmisher_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_e_skirmisher_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_e_skirmisher_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_e_turret_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_f_wizard_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == ambush_f_hunter_squads[0]:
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
    if sq == ambush_d_wave_1_anchor_squads[0]:
        return cw_0.still_for()
    if sq == ambush_d_wave_1_anchor_squads[2]:
        return cw_1.still_for()
    if sq == ambush_d_wave_1_anchor_squads[1]:
        return cw_2.still_for()
    if sq == ambush_d_wave_2_anchor_squads[0]:
        return cw_3.still_for()
    if sq == ambush_d_wave_2_anchor_squads[1]:
        return cw_4.still_for()
    if sq == ambush_d_wave_2_skirmisher_squads[0]:
        return cw_5.still_for()
    if sq == ambush_d_wave_2_skirmisher_squads[1]:
        return cw_6.still_for()
    if sq == ambush_d_wave_2_skirmisher_squads[2]:
        return cw_7.still_for()
    if sq == ambush_d_wave_2_skirmisher_squads[3]:
        return cw_8.still_for()
    if sq == ambush_d_wave_3_hive_anchor_squads[0]:
        return cw_9.still_for()
    if sq == ambush_d_wave_3_hive_anchor_squads[1]:
        return cw_10.still_for()
    if sq == ambush_d_wave_3_hive_assault_squads[0]:
        return cw_11.still_for()
    if sq == ambush_d_wave_3_hive_assault_squads[1]:
        return cw_12.still_for()
    if sq == ambush_d_wave_1_sniper_squads[0]:
        return cw_13.still_for()
    if sq == ambush_d_wave_1_sniper_squads[1]:
        return cw_14.still_for()
    if sq == ambush_d_wave_1_sniper_squads[2]:
        return cw_15.still_for()
    if sq == ambush_d_wave_1_sniper_squads[3]:
        return cw_16.still_for()
    if sq == ambush_d_wave_3_fallen_anchor_squads[0]:
        return cw_17.still_for()
    if sq == ambush_d_wave_3_fallen_sniper_squads[0]:
        return cw_18.still_for()
    if sq == ambush_d_wave_3_fallen_sniper_squads[1]:
        return cw_19.still_for()
    if sq == ambush_d_wave_3_fallen_sniper_squads[2]:
        return cw_20.still_for()
    if sq == ambush_d_wave_3_fallen_sniper_squads[3]:
        return cw_21.still_for()
    if sq == ambush_d_wave_3_fallen_sniper_squads[4]:
        return cw_22.still_for()
    if sq == ambush_d_wave_3_fallen_sniper_squads[5]:
        return cw_23.still_for()
    if sq == ambush_d_wave_3_hive_assault_squads[2]:
        return cw_24.still_for()
    if sq == ambush_e_sniper_squads[0]:
        return cw_25.still_for()
    if sq == ambush_e_sniper_squads[1]:
        return cw_26.still_for()
    if sq == ambush_e_sniper_squads[2]:
        return cw_27.still_for()
    if sq == ambush_e_skirmisher_squads[0]:
        return cw_28.still_for()
    if sq == ambush_e_skirmisher_squads[1]:
        return cw_29.still_for()
    if sq == ambush_e_skirmisher_squads[2]:
        return cw_30.still_for()
    if sq == ambush_e_turret_squad:
        return cw_31.still_for()
    if sq == ambush_f_wizard_squads[0]:
        return cw_32.still_for()
    if sq == ambush_f_hunter_squads[0]:
        return cw_33.still_for()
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

def lock_doors():
    third_door_locks[0].set_position(0.1)
    third_door_locks[1].set_position(0.1)
    third_door_locks[2].set_position(0.1)
    fourth_door_device.set_device_position(0.5)

def open_third_door():
    third_door_locks[0].set_position(1)
    third_door_locks[1].set_position(1)
    third_door_locks[2].set_position(1)
    third_door_device.set_device_position(1)

def begin_d():
    sc_d.wake()

script sc_d():
    place_squads([ambush_d_wave_1_anchor_squads[0], ambush_d_wave_1_anchor_squads[2]], [])
    place_group([ambush_d_wave_1_anchor_squads[1]])
    sleep_until(squads_dead([ambush_d_wave_1_anchor_squads[0], ambush_d_wave_1_anchor_squads[2]], []))
    sleep_until(squads_dead([ambush_d_wave_1_anchor_squads[1]], []))
    place_squads([ambush_d_wave_2_anchor_squads[0], ambush_d_wave_2_anchor_squads[1], ambush_d_wave_2_skirmisher_squads[0], ambush_d_wave_2_skirmisher_squads[1], ambush_d_wave_2_skirmisher_squads[2], ambush_d_wave_2_skirmisher_squads[3]], [])
    sleep_until(squads_dead([ambush_d_wave_2_anchor_squads[0], ambush_d_wave_2_anchor_squads[1], ambush_d_wave_2_skirmisher_squads[0], ambush_d_wave_2_skirmisher_squads[1], ambush_d_wave_2_skirmisher_squads[2], ambush_d_wave_2_skirmisher_squads[3]], []))
    place_squads([ambush_d_wave_3_hive_anchor_squads[0], ambush_d_wave_3_hive_anchor_squads[1], ambush_d_wave_3_hive_assault_squads[0]], [])
    sleep_until_timeout(squads_dead([ambush_d_wave_3_hive_assault_squads[0]], [ambush_d_wave_3_hive_anchor_squads]), 10)  # read from recordings of the original, one observation
    place_group([ambush_d_wave_3_hive_assault_squads[1]])
    sleep_until(squads_dead([ambush_d_wave_3_hive_anchor_squads[0], ambush_d_wave_3_hive_anchor_squads[1], ambush_d_wave_3_hive_assault_squads[0]], []))
    sleep_until(squads_dead([ambush_d_wave_3_hive_assault_squads[1]], []))
    d_done = true

def d_cleared():
    return d_done

def begin_e():
    sc_e.wake()

script sc_e():
    place_squads([ambush_d_wave_1_sniper_squads[0], ambush_d_wave_1_sniper_squads[1], ambush_d_wave_1_sniper_squads[2], ambush_d_wave_1_sniper_squads[3]], [])
    sleep_until(squads_dead([ambush_d_wave_1_sniper_squads[0], ambush_d_wave_1_sniper_squads[1], ambush_d_wave_1_sniper_squads[2], ambush_d_wave_1_sniper_squads[3]], []))
    place_squads([ambush_d_wave_3_fallen_anchor_squads[0], ambush_d_wave_3_fallen_sniper_squads[0], ambush_d_wave_3_fallen_sniper_squads[1], ambush_d_wave_3_fallen_sniper_squads[2], ambush_d_wave_3_fallen_sniper_squads[3], ambush_d_wave_3_fallen_sniper_squads[4], ambush_d_wave_3_fallen_sniper_squads[5]], [])
    sleep_until(squads_dead([ambush_d_wave_3_fallen_anchor_squads[0], ambush_d_wave_3_fallen_sniper_squads[0], ambush_d_wave_3_fallen_sniper_squads[1], ambush_d_wave_3_fallen_sniper_squads[2], ambush_d_wave_3_fallen_sniper_squads[3], ambush_d_wave_3_fallen_sniper_squads[4], ambush_d_wave_3_fallen_sniper_squads[5]], []))
    place_squads([ambush_d_wave_3_hive_assault_squads[2]], [])
    sleep_until(squads_dead([ambush_d_wave_3_hive_assault_squads[2]], []))
    place_squads([ambush_e_sniper_squads[0], ambush_e_sniper_squads[1], ambush_e_sniper_squads[2]], [])
    place_squads([], [ambush_e_skirmisher_squads])
    sleep_until(squads_dead([ambush_e_sniper_squads[0], ambush_e_sniper_squads[1], ambush_e_sniper_squads[2]], []))
    sleep_until(squads_dead([ambush_e_skirmisher_squads[0], ambush_e_skirmisher_squads[1], ambush_e_skirmisher_squads[2]], []))
    place_squads([ambush_e_turret_squad], [])
    sleep_until(squads_dead([ambush_e_turret_squad], []))
    e_done = true

def e_cleared():
    return e_done

def begin_f():
    sc_f.wake()

script sc_f():
    place_squads([ambush_f_wizard_squads[0], ambush_f_hunter_squads[0]], [])
    sleep_until(squads_dead([ambush_f_wizard_squads[0], ambush_f_hunter_squads[0]], []))
    f_done = true

def f_cleared():
    return f_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return ambush_d_wave_1_anchor_squads[0].area_entered()
