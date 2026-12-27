# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mars_portal_2_com01\mars_portal_2_com01\enc_gatehouse_portal2_com01.es
#
# The gatehouse cave: the encounter of phase00_mesa_garage, in the bundle
# enc_gatehouse_portal2_com01 (slice set 72). Fifteen Cabal squads in six areas (the entry's
# left and centre, the platform's centre and left, the exit's centre and back; one
# squad carries three legionary members) and the door of the Mesa gatehouse.
# Authored from the row names; the order is ours. Not written: the two reinforcement
# volumes (tv_cave_center_reinf, tv_cave_exit_reinf: no trigger or monitor row), the
# AI objective and the squad groups (the rows list no children).

@activity_bundle("enc_gatehouse_portal2_com01")
bool cave_done = false
squad sq_taken_cave_sniper1
squad sq_taken_cave_sniper2
squad sq_taken_cave_sniper3
squad sq_taken_cave_sniper4
squad sq_taken_cave_platform
squad sq_taken_cave_pit_defend
squad sq_taken_cave_pit_attack
squad sq_taken_cave_platform_support
squad sq_taken_cave_platform_anchor
squad sq_taken_cave_entrance_front
squad sq_taken_cave_entrance_back
squad sq_taken_cave_pit_skirmish
squad sq_taken_cave_bridge_left
squad sq_taken_cave_exit
squad sq_taken_cave_exit_vex
squad sq_taken_cave_exit_vex_named
squad sq_taken_cave_back_mid
squad sq_taken_cave_back_huts
squad sq_taken_cave_back_taken_left
squad sq_taken_cave_back_taken_right
squad sq_taken_cave_back_beast
squad sq_taken_cave_back_taken_left_reinf
squad sq_taken_cave_back_taken_right_reinf
object o_mesa_gatehouse_door
squad sq_cave_entry_left_anchor
squad sq_cave_entry_left_support1
squad sq_cave_entry_center_anchor
squad sq_cave_entry_center_support1
squad sq_cave_entry_center_support2
squad sq_cave_platform_center_anchor
squad sq_cave_platform_center_support1
squad sq_cave_platform_center_support2
squad sq_cave_platform_left_anchor
squad sq_cave_platform_left_support1
squad sq_cave_exit_center_anchor
squad sq_cave_exit_support1
squad sq_cave_exit_support2
squad sq_cave_exit_back_anchor
squad sq_cave_exit_back_support1
mars_portal_2_com01_squadwait cw_0
mars_portal_2_com01_squadwait cw_1
mars_portal_2_com01_squadwait cw_2
mars_portal_2_com01_squadwait cw_3
mars_portal_2_com01_squadwait cw_4
mars_portal_2_com01_squadwait cw_5
mars_portal_2_com01_squadwait cw_6
mars_portal_2_com01_squadwait cw_7
mars_portal_2_com01_squadwait cw_8
mars_portal_2_com01_squadwait cw_9
mars_portal_2_com01_squadwait cw_10
mars_portal_2_com01_squadwait cw_11
mars_portal_2_com01_squadwait cw_12
mars_portal_2_com01_squadwait cw_13
mars_portal_2_com01_squadwait cw_14
mars_portal_2_com01_squadwait cw_15
mars_portal_2_com01_squadwait cw_16
mars_portal_2_com01_squadwait cw_17
mars_portal_2_com01_squadwait cw_18
mars_portal_2_com01_squadwait cw_19
mars_portal_2_com01_squadwait cw_20
mars_portal_2_com01_squadwait cw_21
mars_portal_2_com01_squadwait cw_22
mars_portal_2_com01_squadwait cw_23
mars_portal_2_com01_squadwait cw_24
mars_portal_2_com01_squadwait cw_25
mars_portal_2_com01_squadwait cw_26
mars_portal_2_com01_squadwait cw_27
mars_portal_2_com01_squadwait cw_28
mars_portal_2_com01_squadwait cw_29
mars_portal_2_com01_squadwait cw_30
mars_portal_2_com01_squadwait cw_31
mars_portal_2_com01_squadwait cw_32
mars_portal_2_com01_squadwait cw_33
mars_portal_2_com01_squadwait cw_34
mars_portal_2_com01_squadwait cw_35
mars_portal_2_com01_squadwait cw_36
mars_portal_2_com01_squadwait cw_37

# The wait on a squad (ours, see mars_portal_2_com01_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_cave_entry_left_anchor:
        cw_0.mark()
    if sq == sq_cave_entry_left_support1:
        cw_1.mark()
    if sq == sq_cave_entry_center_anchor:
        cw_2.mark()
    if sq == sq_cave_entry_center_support1:
        cw_3.mark()
    if sq == sq_cave_entry_center_support2:
        cw_4.mark()
    if sq == sq_cave_platform_center_anchor:
        cw_5.mark()
    if sq == sq_cave_platform_center_support1:
        cw_6.mark()
    if sq == sq_cave_platform_center_support2:
        cw_7.mark()
    if sq == sq_cave_platform_left_anchor:
        cw_8.mark()
    if sq == sq_cave_platform_left_support1:
        cw_9.mark()
    if sq == sq_cave_exit_center_anchor:
        cw_10.mark()
    if sq == sq_cave_exit_support1:
        cw_11.mark()
    if sq == sq_cave_exit_support2:
        cw_12.mark()
    if sq == sq_cave_exit_back_anchor:
        cw_13.mark()
    if sq == sq_cave_exit_back_support1:
        cw_14.mark()
    if sq == sq_taken_cave_entrance_front:
        cw_15.mark()
    if sq == sq_taken_cave_entrance_back:
        cw_16.mark()
    if sq == sq_taken_cave_sniper1:
        cw_17.mark()
    if sq == sq_taken_cave_sniper2:
        cw_18.mark()
    if sq == sq_taken_cave_sniper3:
        cw_19.mark()
    if sq == sq_taken_cave_sniper4:
        cw_20.mark()
    if sq == sq_taken_cave_pit_defend:
        cw_21.mark()
    if sq == sq_taken_cave_pit_attack:
        cw_22.mark()
    if sq == sq_taken_cave_pit_skirmish:
        cw_23.mark()
    if sq == sq_taken_cave_bridge_left:
        cw_24.mark()
    if sq == sq_taken_cave_platform:
        cw_25.mark()
    if sq == sq_taken_cave_platform_support:
        cw_26.mark()
    if sq == sq_taken_cave_platform_anchor:
        cw_27.mark()
    if sq == sq_taken_cave_back_mid:
        cw_28.mark()
    if sq == sq_taken_cave_back_huts:
        cw_29.mark()
    if sq == sq_taken_cave_back_taken_left:
        cw_30.mark()
    if sq == sq_taken_cave_back_taken_right:
        cw_31.mark()
    if sq == sq_taken_cave_back_beast:
        cw_32.mark()
    if sq == sq_taken_cave_back_taken_left_reinf:
        cw_33.mark()
    if sq == sq_taken_cave_back_taken_right_reinf:
        cw_34.mark()
    if sq == sq_taken_cave_exit:
        cw_35.mark()
    if sq == sq_taken_cave_exit_vex:
        cw_36.mark()
    if sq == sq_taken_cave_exit_vex_named:
        cw_37.mark()
    pass

def squad_gone(sq):
    if sq == sq_cave_entry_left_anchor:
        return cw_0.gone(sq_cave_entry_left_anchor, "sq_cave_entry_left_anchor", false, "")
    if sq == sq_cave_entry_left_support1:
        return cw_1.gone(sq_cave_entry_left_support1, "sq_cave_entry_left_support1", false, "")
    if sq == sq_cave_entry_center_anchor:
        return cw_2.gone(sq_cave_entry_center_anchor, "sq_cave_entry_center_anchor", false, "")
    if sq == sq_cave_entry_center_support1:
        return cw_3.gone(sq_cave_entry_center_support1, "sq_cave_entry_center_support1", false, "")
    if sq == sq_cave_entry_center_support2:
        return cw_4.gone(sq_cave_entry_center_support2, "sq_cave_entry_center_support2", false, "")
    if sq == sq_cave_platform_center_anchor:
        return cw_5.gone(sq_cave_platform_center_anchor, "sq_cave_platform_center_anchor", false, "")
    if sq == sq_cave_platform_center_support1:
        return cw_6.gone(sq_cave_platform_center_support1, "sq_cave_platform_center_support1", false, "")
    if sq == sq_cave_platform_center_support2:
        return cw_7.gone(sq_cave_platform_center_support2, "sq_cave_platform_center_support2", false, "")
    if sq == sq_cave_platform_left_anchor:
        return cw_8.gone(sq_cave_platform_left_anchor, "sq_cave_platform_left_anchor", false, "")
    if sq == sq_cave_platform_left_support1:
        return cw_9.gone(sq_cave_platform_left_support1, "sq_cave_platform_left_support1", false, "")
    if sq == sq_cave_exit_center_anchor:
        return cw_10.gone(sq_cave_exit_center_anchor, "sq_cave_exit_center_anchor", false, "")
    if sq == sq_cave_exit_support1:
        return cw_11.gone(sq_cave_exit_support1, "sq_cave_exit_support1", false, "")
    if sq == sq_cave_exit_support2:
        return cw_12.gone(sq_cave_exit_support2, "sq_cave_exit_support2", false, "")
    if sq == sq_cave_exit_back_anchor:
        return cw_13.gone(sq_cave_exit_back_anchor, "sq_cave_exit_back_anchor", false, "")
    if sq == sq_cave_exit_back_support1:
        return cw_14.gone(sq_cave_exit_back_support1, "sq_cave_exit_back_support1", false, "")
    if sq == sq_taken_cave_entrance_front:
        return cw_15.gone(sq_taken_cave_entrance_front, "sq_taken_cave_entrance_front", false, "")
    if sq == sq_taken_cave_entrance_back:
        return cw_16.gone(sq_taken_cave_entrance_back, "sq_taken_cave_entrance_back", false, "")
    if sq == sq_taken_cave_sniper1:
        return cw_17.gone(sq_taken_cave_sniper1, "sq_taken_cave_sniper1", false, "")
    if sq == sq_taken_cave_sniper2:
        return cw_18.gone(sq_taken_cave_sniper2, "sq_taken_cave_sniper2", false, "")
    if sq == sq_taken_cave_sniper3:
        return cw_19.gone(sq_taken_cave_sniper3, "sq_taken_cave_sniper3", false, "")
    if sq == sq_taken_cave_sniper4:
        return cw_20.gone(sq_taken_cave_sniper4, "sq_taken_cave_sniper4", false, "")
    if sq == sq_taken_cave_pit_defend:
        return cw_21.gone(sq_taken_cave_pit_defend, "sq_taken_cave_pit_defend", false, "")
    if sq == sq_taken_cave_pit_attack:
        return cw_22.gone(sq_taken_cave_pit_attack, "sq_taken_cave_pit_attack", false, "")
    if sq == sq_taken_cave_pit_skirmish:
        return cw_23.gone(sq_taken_cave_pit_skirmish, "sq_taken_cave_pit_skirmish", false, "")
    if sq == sq_taken_cave_bridge_left:
        return cw_24.gone(sq_taken_cave_bridge_left, "sq_taken_cave_bridge_left", false, "")
    if sq == sq_taken_cave_platform:
        return cw_25.gone(sq_taken_cave_platform, "sq_taken_cave_platform", false, "")
    if sq == sq_taken_cave_platform_support:
        return cw_26.gone(sq_taken_cave_platform_support, "sq_taken_cave_platform_support", false, "")
    if sq == sq_taken_cave_platform_anchor:
        return cw_27.gone(sq_taken_cave_platform_anchor, "sq_taken_cave_platform_anchor", false, "")
    if sq == sq_taken_cave_back_mid:
        return cw_28.gone(sq_taken_cave_back_mid, "sq_taken_cave_back_mid", false, "")
    if sq == sq_taken_cave_back_huts:
        return cw_29.gone(sq_taken_cave_back_huts, "sq_taken_cave_back_huts", false, "")
    if sq == sq_taken_cave_back_taken_left:
        return cw_30.gone(sq_taken_cave_back_taken_left, "sq_taken_cave_back_taken_left", false, "")
    if sq == sq_taken_cave_back_taken_right:
        return cw_31.gone(sq_taken_cave_back_taken_right, "sq_taken_cave_back_taken_right", false, "")
    if sq == sq_taken_cave_back_beast:
        return cw_32.gone(sq_taken_cave_back_beast, "sq_taken_cave_back_beast", false, "")
    if sq == sq_taken_cave_back_taken_left_reinf:
        return cw_33.gone(sq_taken_cave_back_taken_left_reinf, "sq_taken_cave_back_taken_left_reinf", false, "")
    if sq == sq_taken_cave_back_taken_right_reinf:
        return cw_34.gone(sq_taken_cave_back_taken_right_reinf, "sq_taken_cave_back_taken_right_reinf", false, "")
    if sq == sq_taken_cave_exit:
        return cw_35.gone(sq_taken_cave_exit, "sq_taken_cave_exit", false, "")
    if sq == sq_taken_cave_exit_vex:
        return cw_36.gone(sq_taken_cave_exit_vex, "sq_taken_cave_exit_vex", false, "")
    if sq == sq_taken_cave_exit_vex_named:
        return cw_37.gone(sq_taken_cave_exit_vex_named, "sq_taken_cave_exit_vex_named", false, "")
    return sq.alive_count() == 0

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_cave_entry_left_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_entry_center_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_platform_center_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_platform_center_support2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_platform_left_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_platform_left_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_exit_center_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_exit_support2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_cave_exit_back_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_cave_entrance_front:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_cave_entrance_back:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_cave_pit_defend:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_cave_pit_attack:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_cave_pit_skirmish:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_cave_bridge_left:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_cave_platform:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_cave_platform_support:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_cave_platform_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_cave_back_mid:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_cave_back_huts:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_cave_back_taken_left:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_cave_back_taken_right:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_cave_back_beast:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_cave_back_taken_left_reinf:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_cave_back_taken_right_reinf:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_cave_exit:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_cave_exit_vex:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_cave_exit_vex_named:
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
    if sq == sq_cave_entry_left_anchor:
        return cw_0.still_for()
    if sq == sq_cave_entry_left_support1:
        return cw_1.still_for()
    if sq == sq_cave_entry_center_anchor:
        return cw_2.still_for()
    if sq == sq_cave_entry_center_support1:
        return cw_3.still_for()
    if sq == sq_cave_entry_center_support2:
        return cw_4.still_for()
    if sq == sq_cave_platform_center_anchor:
        return cw_5.still_for()
    if sq == sq_cave_platform_center_support1:
        return cw_6.still_for()
    if sq == sq_cave_platform_center_support2:
        return cw_7.still_for()
    if sq == sq_cave_platform_left_anchor:
        return cw_8.still_for()
    if sq == sq_cave_platform_left_support1:
        return cw_9.still_for()
    if sq == sq_cave_exit_center_anchor:
        return cw_10.still_for()
    if sq == sq_cave_exit_support1:
        return cw_11.still_for()
    if sq == sq_cave_exit_support2:
        return cw_12.still_for()
    if sq == sq_cave_exit_back_anchor:
        return cw_13.still_for()
    if sq == sq_cave_exit_back_support1:
        return cw_14.still_for()
    if sq == sq_taken_cave_entrance_front:
        return cw_15.still_for()
    if sq == sq_taken_cave_entrance_back:
        return cw_16.still_for()
    if sq == sq_taken_cave_sniper1:
        return cw_17.still_for()
    if sq == sq_taken_cave_sniper2:
        return cw_18.still_for()
    if sq == sq_taken_cave_sniper3:
        return cw_19.still_for()
    if sq == sq_taken_cave_sniper4:
        return cw_20.still_for()
    if sq == sq_taken_cave_pit_defend:
        return cw_21.still_for()
    if sq == sq_taken_cave_pit_attack:
        return cw_22.still_for()
    if sq == sq_taken_cave_pit_skirmish:
        return cw_23.still_for()
    if sq == sq_taken_cave_bridge_left:
        return cw_24.still_for()
    if sq == sq_taken_cave_platform:
        return cw_25.still_for()
    if sq == sq_taken_cave_platform_support:
        return cw_26.still_for()
    if sq == sq_taken_cave_platform_anchor:
        return cw_27.still_for()
    if sq == sq_taken_cave_back_mid:
        return cw_28.still_for()
    if sq == sq_taken_cave_back_huts:
        return cw_29.still_for()
    if sq == sq_taken_cave_back_taken_left:
        return cw_30.still_for()
    if sq == sq_taken_cave_back_taken_right:
        return cw_31.still_for()
    if sq == sq_taken_cave_back_beast:
        return cw_32.still_for()
    if sq == sq_taken_cave_back_taken_left_reinf:
        return cw_33.still_for()
    if sq == sq_taken_cave_back_taken_right_reinf:
        return cw_34.still_for()
    if sq == sq_taken_cave_exit:
        return cw_35.still_for()
    if sq == sq_taken_cave_exit_vex:
        return cw_36.still_for()
    if sq == sq_taken_cave_exit_vex_named:
        return cw_37.still_for()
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
        held = cw_0.observe(sq_cave_entry_left_anchor, "sq_cave_entry_left_anchor", false, "") or held
        held = cw_1.observe(sq_cave_entry_left_support1, "sq_cave_entry_left_support1", false, "") or held
        held = cw_2.observe(sq_cave_entry_center_anchor, "sq_cave_entry_center_anchor", false, "") or held
        held = cw_3.observe(sq_cave_entry_center_support1, "sq_cave_entry_center_support1", false, "") or held
        held = cw_4.observe(sq_cave_entry_center_support2, "sq_cave_entry_center_support2", false, "") or held
        held = cw_5.observe(sq_cave_platform_center_anchor, "sq_cave_platform_center_anchor", false, "") or held
        held = cw_6.observe(sq_cave_platform_center_support1, "sq_cave_platform_center_support1", false, "") or held
        held = cw_7.observe(sq_cave_platform_center_support2, "sq_cave_platform_center_support2", false, "") or held
        held = cw_8.observe(sq_cave_platform_left_anchor, "sq_cave_platform_left_anchor", false, "") or held
        held = cw_9.observe(sq_cave_platform_left_support1, "sq_cave_platform_left_support1", false, "") or held
        held = cw_10.observe(sq_cave_exit_center_anchor, "sq_cave_exit_center_anchor", false, "") or held
        held = cw_11.observe(sq_cave_exit_support1, "sq_cave_exit_support1", false, "") or held
        held = cw_12.observe(sq_cave_exit_support2, "sq_cave_exit_support2", false, "") or held
        held = cw_13.observe(sq_cave_exit_back_anchor, "sq_cave_exit_back_anchor", false, "") or held
        held = cw_14.observe(sq_cave_exit_back_support1, "sq_cave_exit_back_support1", false, "") or held
        held = cw_15.observe(sq_taken_cave_entrance_front, "sq_taken_cave_entrance_front", false, "") or held
        held = cw_16.observe(sq_taken_cave_entrance_back, "sq_taken_cave_entrance_back", false, "") or held
        held = cw_17.observe(sq_taken_cave_sniper1, "sq_taken_cave_sniper1", false, "") or held
        held = cw_18.observe(sq_taken_cave_sniper2, "sq_taken_cave_sniper2", false, "") or held
        held = cw_19.observe(sq_taken_cave_sniper3, "sq_taken_cave_sniper3", false, "") or held
        held = cw_20.observe(sq_taken_cave_sniper4, "sq_taken_cave_sniper4", false, "") or held
        held = cw_21.observe(sq_taken_cave_pit_defend, "sq_taken_cave_pit_defend", false, "") or held
        held = cw_22.observe(sq_taken_cave_pit_attack, "sq_taken_cave_pit_attack", false, "") or held
        held = cw_23.observe(sq_taken_cave_pit_skirmish, "sq_taken_cave_pit_skirmish", false, "") or held
        held = cw_24.observe(sq_taken_cave_bridge_left, "sq_taken_cave_bridge_left", false, "") or held
        held = cw_25.observe(sq_taken_cave_platform, "sq_taken_cave_platform", false, "") or held
        held = cw_26.observe(sq_taken_cave_platform_support, "sq_taken_cave_platform_support", false, "") or held
        held = cw_27.observe(sq_taken_cave_platform_anchor, "sq_taken_cave_platform_anchor", false, "") or held
        held = cw_28.observe(sq_taken_cave_back_mid, "sq_taken_cave_back_mid", false, "") or held
        held = cw_29.observe(sq_taken_cave_back_huts, "sq_taken_cave_back_huts", false, "") or held
        held = cw_30.observe(sq_taken_cave_back_taken_left, "sq_taken_cave_back_taken_left", false, "") or held
        held = cw_31.observe(sq_taken_cave_back_taken_right, "sq_taken_cave_back_taken_right", false, "") or held
        held = cw_32.observe(sq_taken_cave_back_beast, "sq_taken_cave_back_beast", false, "") or held
        held = cw_33.observe(sq_taken_cave_back_taken_left_reinf, "sq_taken_cave_back_taken_left_reinf", false, "") or held
        held = cw_34.observe(sq_taken_cave_back_taken_right_reinf, "sq_taken_cave_back_taken_right_reinf", false, "") or held
        held = cw_35.observe(sq_taken_cave_exit, "sq_taken_cave_exit", false, "") or held
        held = cw_36.observe(sq_taken_cave_exit_vex, "sq_taken_cave_exit_vex", false, "") or held
        held = cw_37.observe(sq_taken_cave_exit_vex_named, "sq_taken_cave_exit_vex_named", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mars_portal_2_com01: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_32.pending() or cw_33.pending() or cw_34.pending() or cw_35.pending() or cw_36.pending() or cw_37.pending():
            if idle_after([sq_cave_entry_left_anchor, sq_cave_entry_left_support1, sq_cave_entry_center_anchor, sq_cave_entry_center_support1, sq_cave_entry_center_support2, sq_cave_platform_center_anchor, sq_cave_platform_center_support1, sq_cave_platform_center_support2, sq_cave_platform_left_anchor, sq_cave_platform_left_support1, sq_cave_exit_center_anchor, sq_cave_exit_support1, sq_cave_exit_support2, sq_cave_exit_back_anchor, sq_cave_exit_back_support1, sq_taken_cave_entrance_front, sq_taken_cave_entrance_back, sq_taken_cave_sniper1, sq_taken_cave_sniper2, sq_taken_cave_sniper3, sq_taken_cave_sniper4, sq_taken_cave_pit_defend, sq_taken_cave_pit_attack, sq_taken_cave_pit_skirmish, sq_taken_cave_bridge_left, sq_taken_cave_platform, sq_taken_cave_platform_support, sq_taken_cave_platform_anchor, sq_taken_cave_back_mid, sq_taken_cave_back_huts, sq_taken_cave_back_taken_left, sq_taken_cave_back_taken_right, sq_taken_cave_back_beast, sq_taken_cave_back_taken_left_reinf, sq_taken_cave_back_taken_right_reinf, sq_taken_cave_exit, sq_taken_cave_exit_vex, sq_taken_cave_exit_vex_named], []) > 0:
                cw_0.give_up("sq_cave_entry_left_anchor", sq_cave_entry_left_anchor, true)
                cw_1.give_up("sq_cave_entry_left_support1", sq_cave_entry_left_support1, false)
                cw_2.give_up("sq_cave_entry_center_anchor", sq_cave_entry_center_anchor, true)
                cw_3.give_up("sq_cave_entry_center_support1", sq_cave_entry_center_support1, false)
                cw_4.give_up("sq_cave_entry_center_support2", sq_cave_entry_center_support2, false)
                cw_5.give_up("sq_cave_platform_center_anchor", sq_cave_platform_center_anchor, true)
                cw_6.give_up("sq_cave_platform_center_support1", sq_cave_platform_center_support1, false)
                cw_7.give_up("sq_cave_platform_center_support2", sq_cave_platform_center_support2, true)
                cw_8.give_up("sq_cave_platform_left_anchor", sq_cave_platform_left_anchor, true)
                cw_9.give_up("sq_cave_platform_left_support1", sq_cave_platform_left_support1, true)
                cw_10.give_up("sq_cave_exit_center_anchor", sq_cave_exit_center_anchor, true)
                cw_11.give_up("sq_cave_exit_support1", sq_cave_exit_support1, false)
                cw_12.give_up("sq_cave_exit_support2", sq_cave_exit_support2, true)
                cw_13.give_up("sq_cave_exit_back_anchor", sq_cave_exit_back_anchor, true)
                cw_14.give_up("sq_cave_exit_back_support1", sq_cave_exit_back_support1, false)
                cw_15.give_up("sq_taken_cave_entrance_front", sq_taken_cave_entrance_front, true)
                cw_16.give_up("sq_taken_cave_entrance_back", sq_taken_cave_entrance_back, true)
                cw_17.give_up("sq_taken_cave_sniper1", sq_taken_cave_sniper1, false)
                cw_18.give_up("sq_taken_cave_sniper2", sq_taken_cave_sniper2, false)
                cw_19.give_up("sq_taken_cave_sniper3", sq_taken_cave_sniper3, false)
                cw_20.give_up("sq_taken_cave_sniper4", sq_taken_cave_sniper4, false)
                cw_21.give_up("sq_taken_cave_pit_defend", sq_taken_cave_pit_defend, true)
                cw_22.give_up("sq_taken_cave_pit_attack", sq_taken_cave_pit_attack, true)
                cw_23.give_up("sq_taken_cave_pit_skirmish", sq_taken_cave_pit_skirmish, true)
                cw_24.give_up("sq_taken_cave_bridge_left", sq_taken_cave_bridge_left, true)
                cw_25.give_up("sq_taken_cave_platform", sq_taken_cave_platform, true)
                cw_26.give_up("sq_taken_cave_platform_support", sq_taken_cave_platform_support, true)
                cw_27.give_up("sq_taken_cave_platform_anchor", sq_taken_cave_platform_anchor, true)
                cw_28.give_up("sq_taken_cave_back_mid", sq_taken_cave_back_mid, true)
                cw_29.give_up("sq_taken_cave_back_huts", sq_taken_cave_back_huts, true)
                cw_30.give_up("sq_taken_cave_back_taken_left", sq_taken_cave_back_taken_left, true)
                cw_31.give_up("sq_taken_cave_back_taken_right", sq_taken_cave_back_taken_right, true)
                cw_32.give_up("sq_taken_cave_back_beast", sq_taken_cave_back_beast, true)
                cw_33.give_up("sq_taken_cave_back_taken_left_reinf", sq_taken_cave_back_taken_left_reinf, true)
                cw_34.give_up("sq_taken_cave_back_taken_right_reinf", sq_taken_cave_back_taken_right_reinf, true)
                cw_35.give_up("sq_taken_cave_exit", sq_taken_cave_exit, true)
                cw_36.give_up("sq_taken_cave_exit_vex", sq_taken_cave_exit_vex, true)
                cw_37.give_up("sq_taken_cave_exit_vex_named", sq_taken_cave_exit_vex_named, true)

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

def close_door():
    o_mesa_gatehouse_door.create()

def begin_cave():
    sc_cave.wake()

script sc_cave():
    fight([sq_cave_entry_left_anchor, sq_cave_entry_left_support1])
    fight([sq_cave_entry_center_anchor, sq_cave_entry_center_support1, sq_cave_entry_center_support2])
    fight([sq_cave_platform_center_anchor, sq_cave_platform_center_support1, sq_cave_platform_center_support2])
    fight([sq_cave_platform_left_anchor, sq_cave_platform_left_support1])
    fight([sq_cave_exit_center_anchor, sq_cave_exit_support1, sq_cave_exit_support2])
    fight([sq_cave_exit_back_anchor, sq_cave_exit_back_support1])
    fight([sq_taken_cave_entrance_front, sq_taken_cave_entrance_back, sq_taken_cave_sniper1, sq_taken_cave_sniper2, sq_taken_cave_sniper3, sq_taken_cave_sniper4])
    place_group([sq_taken_cave_pit_defend, sq_taken_cave_pit_attack, sq_taken_cave_pit_skirmish, sq_taken_cave_bridge_left])
    place_group([sq_taken_cave_platform])
    place_group([sq_taken_cave_platform_anchor])
    sleep_until(group_dead([sq_taken_cave_pit_defend, sq_taken_cave_pit_attack, sq_taken_cave_pit_skirmish, sq_taken_cave_bridge_left]))
    place_group([sq_taken_cave_platform_support])
    place_group([sq_taken_cave_back_mid, sq_taken_cave_back_taken_left])
    sleep(3)  # read from recordings of the original: the spacing of one recording
    place_group([sq_taken_cave_back_huts])
    sleep_until(group_dead([sq_taken_cave_platform, sq_taken_cave_platform_support, sq_taken_cave_platform_anchor]))
    place_group([sq_taken_cave_back_taken_right, sq_taken_cave_back_beast])
    sleep_until_timeout(group_dead([sq_taken_cave_back_mid, sq_taken_cave_back_huts, sq_taken_cave_back_taken_left, sq_taken_cave_back_taken_right, sq_taken_cave_back_beast]), 45)  # read from recordings of the original, one observation
    place_group([sq_taken_cave_exit])
    sleep_until(group_dead([sq_taken_cave_back_mid, sq_taken_cave_back_huts, sq_taken_cave_back_taken_left, sq_taken_cave_back_taken_right, sq_taken_cave_back_beast]))
    place_group([sq_taken_cave_back_taken_left_reinf, sq_taken_cave_back_taken_right_reinf, sq_taken_cave_exit_vex, sq_taken_cave_exit_vex_named])
    sleep_until(group_dead([sq_taken_cave_back_taken_left_reinf, sq_taken_cave_back_taken_right_reinf, sq_taken_cave_exit, sq_taken_cave_exit_vex, sq_taken_cave_exit_vex_named]))
    cave_done = true

def cave_cleared():
    return cave_done

def open_door():
    o_mesa_gatehouse_door.delete_object()
