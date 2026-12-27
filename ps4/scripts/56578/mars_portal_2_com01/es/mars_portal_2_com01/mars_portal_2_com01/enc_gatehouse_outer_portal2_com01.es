# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mars_portal_2_com01\mars_portal_2_com01\enc_gatehouse_outer_portal2_com01.es
#
# The outer gatehouse: the encounter of phase01 to phase03, in the bundle
# enc_gatehouse_outer_portal2_com01 (slice set 80). The garage squads, the outpost's squads
# (outer, centre, platform, the drop and the push; the phalanx members are the drop
# and push anchors) with the object the party uses, and the arena (a major goliath,
# a drop ship carrying a harvester, an anchor and three supports). Authored from
# the row names; the order, and which outpost squads go with which objective, are
# ours. Not written: the three vehicles, the two interceptor squads, the drop ship's
# flight (the harvester passenger and the enter and exit paths), the squad groups (the
# rows list no children), the placement's filter and the shared strike prefab.

@activity_bundle("enc_gatehouse_outer_portal2_com01")
mars_portal_2_com01_interact pf_obj_gatehouse_outer_outpost_placement
bool outpost_done = false
bool drop_done = false
bool push_done = false
bool arena_done = false
bool taken_outpost_done = false
bool scan_done = false
bool arena_boss_done = false
squad sq_taken_outpost_garage
squad sq_taken_outpost_tower
squad sq_taken_outpost_platform_front
squad sq_taken_outpost_platform_side
squad sq_taken_outpost_wave1_platform_major
squad sq_taken_outpost_wave1_platform_support
squad sq_taken_outpost_wave1_fork_right
squad sq_taken_outpost_wave1_fork_left
squad sq_taken_outpost_wave2_behind_major
squad sq_taken_outpost_wave2_behind_support1
squad sq_taken_outpost_wave2_behind_support2
squad sq_taken_outpost_wave2_garage_major
squad sq_taken_outpost_wave2_garage_major_named
squad sq_taken_outpost_wave2_garage_support1
squad sq_taken_outpost_wave2_garage_support2
squad sq_taken_outpost_wave2_center_major
squad sq_taken_outpost_wave2_center_support
squad sq_taken_outpost_sniper1
squad sq_taken_outpost_sniper3
static_array<squad, 4> sq_taken_gatehouse_arena_stage1
static_array<squad, 4> sq_taken_gatehouse_arena_stage2
static_array<squad, 4> sq_taken_gatehouse_arena_stage3
squad sq_taken_gatehouse_arena_boss
squad_member sq_taken_gatehouse_arena_boss__taken_gate_lord
squad sq_taken_arena_cliff_center
squad sq_taken_arena_cliff_left
squad sq_taken_arena_cliff_right
trigger_volume tv_lure_gatehouse_arena_1
player_trigger pt_lure_gatehouse_arena_1 bind(tv_lure_gatehouse_arena_1)
trigger_volume tv_lure_gatehouse_arena_2
player_trigger pt_lure_gatehouse_arena_2 bind(tv_lure_gatehouse_arena_2)
trigger_volume tv_lure_gatehouse_arena_3
player_trigger pt_lure_gatehouse_arena_3 bind(tv_lure_gatehouse_arena_3)
squad sq_garage_anchor
squad sq_garage_support1
squad sq_outpost_outer_support1
squad sq_outpost_outer_support2
squad sq_outpost_outer_support3
squad sq_outpost_center_anchor
squad sq_outpost_center_support1
squad sq_outpost_platform_anchor
squad sq_outpost_platform_support1
squad sq_outpost_drop_ship
squad sq_outpost_drop_anchor1
squad sq_outpost_drop_anchor2
squad sq_outpost_drop_support1
squad sq_outpost_drop_support2
squad sq_outpost_push_anchor1
squad sq_outpost_push_support1
squad_member sq_outpost_push_anchor2__major_phalanx
squad sq_outpost_push_anchor2
squad sq_outpost_push_support2
squad sq_arena_dropship
squad sq_arena_anchor
squad sq_arena_support1
squad sq_arena_support2
squad sq_arena_support3
squad sq_arena_major
squad_member sq_arena_major__goliath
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
mars_portal_2_com01_squadwait cw_38
mars_portal_2_com01_squadwait cw_39
mars_portal_2_com01_squadwait cw_40
mars_portal_2_com01_squadwait cw_41
mars_portal_2_com01_squadwait cw_42
mars_portal_2_com01_squadwait cw_43
mars_portal_2_com01_squadwait cw_44
mars_portal_2_com01_squadwait cw_45
mars_portal_2_com01_squadwait cw_46
mars_portal_2_com01_squadwait cw_47
mars_portal_2_com01_squadwait cw_48
mars_portal_2_com01_squadwait cw_49
mars_portal_2_com01_squadwait cw_50
mars_portal_2_com01_squadwait cw_51
mars_portal_2_com01_squadwait cw_52
mars_portal_2_com01_squadwait cw_53

# The wait on a squad (ours, see mars_portal_2_com01_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_outpost_drop_anchor1:
        cw_0.mark()
    if sq == sq_outpost_drop_anchor2:
        cw_1.mark()
    if sq == sq_outpost_outer_support1:
        cw_2.mark()
    if sq == sq_outpost_outer_support2:
        cw_3.mark()
    if sq == sq_outpost_outer_support3:
        cw_4.mark()
    if sq == sq_outpost_center_anchor:
        cw_5.mark()
    if sq == sq_outpost_center_support1:
        cw_6.mark()
    if sq == sq_outpost_platform_anchor:
        cw_7.mark()
    if sq == sq_outpost_platform_support1:
        cw_8.mark()
    if sq == sq_outpost_drop_support1:
        cw_9.mark()
    if sq == sq_outpost_drop_support2:
        cw_10.mark()
    if sq == sq_outpost_push_anchor1:
        cw_11.mark()
    if sq == sq_outpost_push_support1:
        cw_12.mark()
    if sq == sq_outpost_push_anchor2:
        cw_13.mark()
    if sq == sq_outpost_push_support2:
        cw_14.mark()
    if sq == sq_arena_dropship:
        cw_15.mark()
    if sq == sq_arena_anchor:
        cw_16.mark()
    if sq == sq_arena_support1:
        cw_17.mark()
    if sq == sq_arena_support2:
        cw_18.mark()
    if sq == sq_arena_support3:
        cw_19.mark()
    if sq == sq_taken_outpost_garage:
        cw_20.mark()
    if sq == sq_taken_outpost_tower:
        cw_21.mark()
    if sq == sq_taken_outpost_platform_front:
        cw_22.mark()
    if sq == sq_taken_outpost_platform_side:
        cw_23.mark()
    if sq == sq_taken_outpost_sniper1:
        cw_24.mark()
    if sq == sq_taken_outpost_sniper3:
        cw_25.mark()
    if sq == sq_taken_outpost_wave1_platform_major:
        cw_26.mark()
    if sq == sq_taken_outpost_wave1_platform_support:
        cw_27.mark()
    if sq == sq_taken_outpost_wave1_fork_right:
        cw_28.mark()
    if sq == sq_taken_outpost_wave1_fork_left:
        cw_29.mark()
    if sq == sq_taken_outpost_wave2_behind_major:
        cw_30.mark()
    if sq == sq_taken_outpost_wave2_behind_support1:
        cw_31.mark()
    if sq == sq_taken_outpost_wave2_behind_support2:
        cw_32.mark()
    if sq == sq_taken_outpost_wave2_center_major:
        cw_33.mark()
    if sq == sq_taken_outpost_wave2_center_support:
        cw_34.mark()
    if sq == sq_taken_outpost_wave2_garage_major:
        cw_35.mark()
    if sq == sq_taken_outpost_wave2_garage_major_named:
        cw_36.mark()
    if sq == sq_taken_outpost_wave2_garage_support1:
        cw_37.mark()
    if sq == sq_taken_outpost_wave2_garage_support2:
        cw_38.mark()
    if sq == sq_taken_gatehouse_arena_stage1[0]:
        cw_39.mark()
    if sq == sq_taken_gatehouse_arena_stage1[1]:
        cw_40.mark()
    if sq == sq_taken_gatehouse_arena_stage1[2]:
        cw_41.mark()
    if sq == sq_taken_gatehouse_arena_stage1[3]:
        cw_42.mark()
    if sq == sq_taken_gatehouse_arena_stage2[0]:
        cw_43.mark()
    if sq == sq_taken_gatehouse_arena_stage2[1]:
        cw_44.mark()
    if sq == sq_taken_gatehouse_arena_stage2[2]:
        cw_45.mark()
    if sq == sq_taken_gatehouse_arena_stage2[3]:
        cw_46.mark()
    if sq == sq_taken_gatehouse_arena_stage3[0]:
        cw_47.mark()
    if sq == sq_taken_gatehouse_arena_stage3[1]:
        cw_48.mark()
    if sq == sq_taken_gatehouse_arena_stage3[2]:
        cw_49.mark()
    if sq == sq_taken_gatehouse_arena_stage3[3]:
        cw_50.mark()
    if sq == sq_taken_arena_cliff_center:
        cw_51.mark()
    if sq == sq_taken_arena_cliff_left:
        cw_52.mark()
    if sq == sq_taken_arena_cliff_right:
        cw_53.mark()
    pass

def squad_gone(sq):
    if sq == sq_outpost_drop_anchor1:
        return cw_0.gone(sq_outpost_drop_anchor1, "sq_outpost_drop_anchor1", false, "")
    if sq == sq_outpost_drop_anchor2:
        return cw_1.gone(sq_outpost_drop_anchor2, "sq_outpost_drop_anchor2", false, "")
    if sq == sq_outpost_outer_support1:
        return cw_2.gone(sq_outpost_outer_support1, "sq_outpost_outer_support1", false, "")
    if sq == sq_outpost_outer_support2:
        return cw_3.gone(sq_outpost_outer_support2, "sq_outpost_outer_support2", false, "")
    if sq == sq_outpost_outer_support3:
        return cw_4.gone(sq_outpost_outer_support3, "sq_outpost_outer_support3", false, "")
    if sq == sq_outpost_center_anchor:
        return cw_5.gone(sq_outpost_center_anchor, "sq_outpost_center_anchor", false, "")
    if sq == sq_outpost_center_support1:
        return cw_6.gone(sq_outpost_center_support1, "sq_outpost_center_support1", false, "")
    if sq == sq_outpost_platform_anchor:
        return cw_7.gone(sq_outpost_platform_anchor, "sq_outpost_platform_anchor", false, "")
    if sq == sq_outpost_platform_support1:
        return cw_8.gone(sq_outpost_platform_support1, "sq_outpost_platform_support1", false, "")
    if sq == sq_outpost_drop_support1:
        return cw_9.gone(sq_outpost_drop_support1, "sq_outpost_drop_support1", false, "")
    if sq == sq_outpost_drop_support2:
        return cw_10.gone(sq_outpost_drop_support2, "sq_outpost_drop_support2", false, "")
    if sq == sq_outpost_push_anchor1:
        return cw_11.gone(sq_outpost_push_anchor1, "sq_outpost_push_anchor1", false, "")
    if sq == sq_outpost_push_support1:
        return cw_12.gone(sq_outpost_push_support1, "sq_outpost_push_support1", false, "")
    if sq == sq_outpost_push_anchor2:
        return cw_13.gone(sq_outpost_push_anchor2, "sq_outpost_push_anchor2", false, "")
    if sq == sq_outpost_push_support2:
        return cw_14.gone(sq_outpost_push_support2, "sq_outpost_push_support2", false, "")
    if sq == sq_arena_dropship:
        return cw_15.gone(sq_arena_dropship, "sq_arena_dropship", false, "")
    if sq == sq_arena_anchor:
        return cw_16.gone(sq_arena_anchor, "sq_arena_anchor", false, "")
    if sq == sq_arena_support1:
        return cw_17.gone(sq_arena_support1, "sq_arena_support1", false, "")
    if sq == sq_arena_support2:
        return cw_18.gone(sq_arena_support2, "sq_arena_support2", false, "")
    if sq == sq_arena_support3:
        return cw_19.gone(sq_arena_support3, "sq_arena_support3", false, "")
    if sq == sq_taken_outpost_garage:
        return cw_20.gone(sq_taken_outpost_garage, "sq_taken_outpost_garage", false, "")
    if sq == sq_taken_outpost_tower:
        return cw_21.gone(sq_taken_outpost_tower, "sq_taken_outpost_tower", false, "")
    if sq == sq_taken_outpost_platform_front:
        return cw_22.gone(sq_taken_outpost_platform_front, "sq_taken_outpost_platform_front", false, "")
    if sq == sq_taken_outpost_platform_side:
        return cw_23.gone(sq_taken_outpost_platform_side, "sq_taken_outpost_platform_side", false, "")
    if sq == sq_taken_outpost_sniper1:
        return cw_24.gone(sq_taken_outpost_sniper1, "sq_taken_outpost_sniper1", false, "")
    if sq == sq_taken_outpost_sniper3:
        return cw_25.gone(sq_taken_outpost_sniper3, "sq_taken_outpost_sniper3", false, "")
    if sq == sq_taken_outpost_wave1_platform_major:
        return cw_26.gone(sq_taken_outpost_wave1_platform_major, "sq_taken_outpost_wave1_platform_major", false, "")
    if sq == sq_taken_outpost_wave1_platform_support:
        return cw_27.gone(sq_taken_outpost_wave1_platform_support, "sq_taken_outpost_wave1_platform_support", false, "")
    if sq == sq_taken_outpost_wave1_fork_right:
        return cw_28.gone(sq_taken_outpost_wave1_fork_right, "sq_taken_outpost_wave1_fork_right", false, "")
    if sq == sq_taken_outpost_wave1_fork_left:
        return cw_29.gone(sq_taken_outpost_wave1_fork_left, "sq_taken_outpost_wave1_fork_left", false, "")
    if sq == sq_taken_outpost_wave2_behind_major:
        return cw_30.gone(sq_taken_outpost_wave2_behind_major, "sq_taken_outpost_wave2_behind_major", false, "")
    if sq == sq_taken_outpost_wave2_behind_support1:
        return cw_31.gone(sq_taken_outpost_wave2_behind_support1, "sq_taken_outpost_wave2_behind_support1", false, "")
    if sq == sq_taken_outpost_wave2_behind_support2:
        return cw_32.gone(sq_taken_outpost_wave2_behind_support2, "sq_taken_outpost_wave2_behind_support2", false, "")
    if sq == sq_taken_outpost_wave2_center_major:
        return cw_33.gone(sq_taken_outpost_wave2_center_major, "sq_taken_outpost_wave2_center_major", false, "")
    if sq == sq_taken_outpost_wave2_center_support:
        return cw_34.gone(sq_taken_outpost_wave2_center_support, "sq_taken_outpost_wave2_center_support", false, "")
    if sq == sq_taken_outpost_wave2_garage_major:
        return cw_35.gone(sq_taken_outpost_wave2_garage_major, "sq_taken_outpost_wave2_garage_major", false, "")
    if sq == sq_taken_outpost_wave2_garage_major_named:
        return cw_36.gone(sq_taken_outpost_wave2_garage_major_named, "sq_taken_outpost_wave2_garage_major_named", false, "")
    if sq == sq_taken_outpost_wave2_garage_support1:
        return cw_37.gone(sq_taken_outpost_wave2_garage_support1, "sq_taken_outpost_wave2_garage_support1", false, "")
    if sq == sq_taken_outpost_wave2_garage_support2:
        return cw_38.gone(sq_taken_outpost_wave2_garage_support2, "sq_taken_outpost_wave2_garage_support2", false, "")
    if sq == sq_taken_gatehouse_arena_stage1[0]:
        return cw_39.gone(sq_taken_gatehouse_arena_stage1[0], "sq_taken_gatehouse_arena_stage1[0]", false, "")
    if sq == sq_taken_gatehouse_arena_stage1[1]:
        return cw_40.gone(sq_taken_gatehouse_arena_stage1[1], "sq_taken_gatehouse_arena_stage1[1]", false, "")
    if sq == sq_taken_gatehouse_arena_stage1[2]:
        return cw_41.gone(sq_taken_gatehouse_arena_stage1[2], "sq_taken_gatehouse_arena_stage1[2]", false, "")
    if sq == sq_taken_gatehouse_arena_stage1[3]:
        return cw_42.gone(sq_taken_gatehouse_arena_stage1[3], "sq_taken_gatehouse_arena_stage1[3]", false, "")
    if sq == sq_taken_gatehouse_arena_stage2[0]:
        return cw_43.gone(sq_taken_gatehouse_arena_stage2[0], "sq_taken_gatehouse_arena_stage2[0]", false, "")
    if sq == sq_taken_gatehouse_arena_stage2[1]:
        return cw_44.gone(sq_taken_gatehouse_arena_stage2[1], "sq_taken_gatehouse_arena_stage2[1]", false, "")
    if sq == sq_taken_gatehouse_arena_stage2[2]:
        return cw_45.gone(sq_taken_gatehouse_arena_stage2[2], "sq_taken_gatehouse_arena_stage2[2]", false, "")
    if sq == sq_taken_gatehouse_arena_stage2[3]:
        return cw_46.gone(sq_taken_gatehouse_arena_stage2[3], "sq_taken_gatehouse_arena_stage2[3]", false, "")
    if sq == sq_taken_gatehouse_arena_stage3[0]:
        return cw_47.gone(sq_taken_gatehouse_arena_stage3[0], "sq_taken_gatehouse_arena_stage3[0]", false, "")
    if sq == sq_taken_gatehouse_arena_stage3[1]:
        return cw_48.gone(sq_taken_gatehouse_arena_stage3[1], "sq_taken_gatehouse_arena_stage3[1]", false, "")
    if sq == sq_taken_gatehouse_arena_stage3[2]:
        return cw_49.gone(sq_taken_gatehouse_arena_stage3[2], "sq_taken_gatehouse_arena_stage3[2]", false, "")
    if sq == sq_taken_gatehouse_arena_stage3[3]:
        return cw_50.gone(sq_taken_gatehouse_arena_stage3[3], "sq_taken_gatehouse_arena_stage3[3]", false, "")
    if sq == sq_taken_arena_cliff_center:
        return cw_51.gone(sq_taken_arena_cliff_center, "sq_taken_arena_cliff_center", false, "")
    if sq == sq_taken_arena_cliff_left:
        return cw_52.gone(sq_taken_arena_cliff_left, "sq_taken_arena_cliff_left", false, "")
    if sq == sq_taken_arena_cliff_right:
        return cw_53.gone(sq_taken_arena_cliff_right, "sq_taken_arena_cliff_right", false, "")
    return sq.alive_count() == 0

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_outpost_drop_anchor1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_outpost_drop_anchor2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_outpost_center_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_outpost_center_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_outpost_platform_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_outpost_drop_support2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_outpost_push_anchor1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_outpost_push_anchor2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena_dropship:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_outpost_platform_front:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_outpost_platform_side:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_outpost_wave1_platform_major:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_outpost_wave1_platform_support:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_outpost_wave1_fork_right:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_outpost_wave1_fork_left:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_outpost_wave2_behind_major:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_outpost_wave2_behind_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_outpost_wave2_behind_support2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_outpost_wave2_center_major:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_outpost_wave2_center_support:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_outpost_wave2_garage_major:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_outpost_wave2_garage_major_named:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_gatehouse_arena_stage1[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_gatehouse_arena_stage1[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_gatehouse_arena_stage2[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_gatehouse_arena_stage2[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_gatehouse_arena_stage2[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_gatehouse_arena_stage2[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_gatehouse_arena_stage3[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_gatehouse_arena_stage3[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_gatehouse_arena_stage3[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_gatehouse_arena_stage3[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_arena_cliff_center:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_arena_cliff_left:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_arena_cliff_right:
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
    if sq == sq_outpost_drop_anchor1:
        return cw_0.still_for()
    if sq == sq_outpost_drop_anchor2:
        return cw_1.still_for()
    if sq == sq_outpost_outer_support1:
        return cw_2.still_for()
    if sq == sq_outpost_outer_support2:
        return cw_3.still_for()
    if sq == sq_outpost_outer_support3:
        return cw_4.still_for()
    if sq == sq_outpost_center_anchor:
        return cw_5.still_for()
    if sq == sq_outpost_center_support1:
        return cw_6.still_for()
    if sq == sq_outpost_platform_anchor:
        return cw_7.still_for()
    if sq == sq_outpost_platform_support1:
        return cw_8.still_for()
    if sq == sq_outpost_drop_support1:
        return cw_9.still_for()
    if sq == sq_outpost_drop_support2:
        return cw_10.still_for()
    if sq == sq_outpost_push_anchor1:
        return cw_11.still_for()
    if sq == sq_outpost_push_support1:
        return cw_12.still_for()
    if sq == sq_outpost_push_anchor2:
        return cw_13.still_for()
    if sq == sq_outpost_push_support2:
        return cw_14.still_for()
    if sq == sq_arena_dropship:
        return cw_15.still_for()
    if sq == sq_arena_anchor:
        return cw_16.still_for()
    if sq == sq_arena_support1:
        return cw_17.still_for()
    if sq == sq_arena_support2:
        return cw_18.still_for()
    if sq == sq_arena_support3:
        return cw_19.still_for()
    if sq == sq_taken_outpost_garage:
        return cw_20.still_for()
    if sq == sq_taken_outpost_tower:
        return cw_21.still_for()
    if sq == sq_taken_outpost_platform_front:
        return cw_22.still_for()
    if sq == sq_taken_outpost_platform_side:
        return cw_23.still_for()
    if sq == sq_taken_outpost_sniper1:
        return cw_24.still_for()
    if sq == sq_taken_outpost_sniper3:
        return cw_25.still_for()
    if sq == sq_taken_outpost_wave1_platform_major:
        return cw_26.still_for()
    if sq == sq_taken_outpost_wave1_platform_support:
        return cw_27.still_for()
    if sq == sq_taken_outpost_wave1_fork_right:
        return cw_28.still_for()
    if sq == sq_taken_outpost_wave1_fork_left:
        return cw_29.still_for()
    if sq == sq_taken_outpost_wave2_behind_major:
        return cw_30.still_for()
    if sq == sq_taken_outpost_wave2_behind_support1:
        return cw_31.still_for()
    if sq == sq_taken_outpost_wave2_behind_support2:
        return cw_32.still_for()
    if sq == sq_taken_outpost_wave2_center_major:
        return cw_33.still_for()
    if sq == sq_taken_outpost_wave2_center_support:
        return cw_34.still_for()
    if sq == sq_taken_outpost_wave2_garage_major:
        return cw_35.still_for()
    if sq == sq_taken_outpost_wave2_garage_major_named:
        return cw_36.still_for()
    if sq == sq_taken_outpost_wave2_garage_support1:
        return cw_37.still_for()
    if sq == sq_taken_outpost_wave2_garage_support2:
        return cw_38.still_for()
    if sq == sq_taken_gatehouse_arena_stage1[0]:
        return cw_39.still_for()
    if sq == sq_taken_gatehouse_arena_stage1[1]:
        return cw_40.still_for()
    if sq == sq_taken_gatehouse_arena_stage1[2]:
        return cw_41.still_for()
    if sq == sq_taken_gatehouse_arena_stage1[3]:
        return cw_42.still_for()
    if sq == sq_taken_gatehouse_arena_stage2[0]:
        return cw_43.still_for()
    if sq == sq_taken_gatehouse_arena_stage2[1]:
        return cw_44.still_for()
    if sq == sq_taken_gatehouse_arena_stage2[2]:
        return cw_45.still_for()
    if sq == sq_taken_gatehouse_arena_stage2[3]:
        return cw_46.still_for()
    if sq == sq_taken_gatehouse_arena_stage3[0]:
        return cw_47.still_for()
    if sq == sq_taken_gatehouse_arena_stage3[1]:
        return cw_48.still_for()
    if sq == sq_taken_gatehouse_arena_stage3[2]:
        return cw_49.still_for()
    if sq == sq_taken_gatehouse_arena_stage3[3]:
        return cw_50.still_for()
    if sq == sq_taken_arena_cliff_center:
        return cw_51.still_for()
    if sq == sq_taken_arena_cliff_left:
        return cw_52.still_for()
    if sq == sq_taken_arena_cliff_right:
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
    if least >= 240:
        return 240
    return 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_outpost_drop_anchor1, "sq_outpost_drop_anchor1", false, "") or held
        held = cw_1.observe(sq_outpost_drop_anchor2, "sq_outpost_drop_anchor2", false, "") or held
        held = cw_2.observe(sq_outpost_outer_support1, "sq_outpost_outer_support1", false, "") or held
        held = cw_3.observe(sq_outpost_outer_support2, "sq_outpost_outer_support2", false, "") or held
        held = cw_4.observe(sq_outpost_outer_support3, "sq_outpost_outer_support3", false, "") or held
        held = cw_5.observe(sq_outpost_center_anchor, "sq_outpost_center_anchor", false, "") or held
        held = cw_6.observe(sq_outpost_center_support1, "sq_outpost_center_support1", false, "") or held
        held = cw_7.observe(sq_outpost_platform_anchor, "sq_outpost_platform_anchor", false, "") or held
        held = cw_8.observe(sq_outpost_platform_support1, "sq_outpost_platform_support1", false, "") or held
        held = cw_9.observe(sq_outpost_drop_support1, "sq_outpost_drop_support1", false, "") or held
        held = cw_10.observe(sq_outpost_drop_support2, "sq_outpost_drop_support2", false, "") or held
        held = cw_11.observe(sq_outpost_push_anchor1, "sq_outpost_push_anchor1", false, "") or held
        held = cw_12.observe(sq_outpost_push_support1, "sq_outpost_push_support1", false, "") or held
        held = cw_13.observe(sq_outpost_push_anchor2, "sq_outpost_push_anchor2", false, "") or held
        held = cw_14.observe(sq_outpost_push_support2, "sq_outpost_push_support2", false, "") or held
        held = cw_15.observe(sq_arena_dropship, "sq_arena_dropship", false, "") or held
        held = cw_16.observe(sq_arena_anchor, "sq_arena_anchor", false, "") or held
        held = cw_17.observe(sq_arena_support1, "sq_arena_support1", false, "") or held
        held = cw_18.observe(sq_arena_support2, "sq_arena_support2", false, "") or held
        held = cw_19.observe(sq_arena_support3, "sq_arena_support3", false, "") or held
        held = cw_20.observe(sq_taken_outpost_garage, "sq_taken_outpost_garage", false, "") or held
        held = cw_21.observe(sq_taken_outpost_tower, "sq_taken_outpost_tower", false, "") or held
        held = cw_22.observe(sq_taken_outpost_platform_front, "sq_taken_outpost_platform_front", false, "") or held
        held = cw_23.observe(sq_taken_outpost_platform_side, "sq_taken_outpost_platform_side", false, "") or held
        held = cw_24.observe(sq_taken_outpost_sniper1, "sq_taken_outpost_sniper1", false, "") or held
        held = cw_25.observe(sq_taken_outpost_sniper3, "sq_taken_outpost_sniper3", false, "") or held
        held = cw_26.observe(sq_taken_outpost_wave1_platform_major, "sq_taken_outpost_wave1_platform_major", false, "") or held
        held = cw_27.observe(sq_taken_outpost_wave1_platform_support, "sq_taken_outpost_wave1_platform_support", false, "") or held
        held = cw_28.observe(sq_taken_outpost_wave1_fork_right, "sq_taken_outpost_wave1_fork_right", false, "") or held
        held = cw_29.observe(sq_taken_outpost_wave1_fork_left, "sq_taken_outpost_wave1_fork_left", false, "") or held
        held = cw_30.observe(sq_taken_outpost_wave2_behind_major, "sq_taken_outpost_wave2_behind_major", false, "") or held
        held = cw_31.observe(sq_taken_outpost_wave2_behind_support1, "sq_taken_outpost_wave2_behind_support1", false, "") or held
        held = cw_32.observe(sq_taken_outpost_wave2_behind_support2, "sq_taken_outpost_wave2_behind_support2", false, "") or held
        held = cw_33.observe(sq_taken_outpost_wave2_center_major, "sq_taken_outpost_wave2_center_major", false, "") or held
        held = cw_34.observe(sq_taken_outpost_wave2_center_support, "sq_taken_outpost_wave2_center_support", false, "") or held
        held = cw_35.observe(sq_taken_outpost_wave2_garage_major, "sq_taken_outpost_wave2_garage_major", false, "") or held
        held = cw_36.observe(sq_taken_outpost_wave2_garage_major_named, "sq_taken_outpost_wave2_garage_major_named", false, "") or held
        held = cw_37.observe(sq_taken_outpost_wave2_garage_support1, "sq_taken_outpost_wave2_garage_support1", false, "") or held
        held = cw_38.observe(sq_taken_outpost_wave2_garage_support2, "sq_taken_outpost_wave2_garage_support2", false, "") or held
        held = cw_39.observe(sq_taken_gatehouse_arena_stage1[0], "sq_taken_gatehouse_arena_stage1[0]", false, "") or held
        held = cw_40.observe(sq_taken_gatehouse_arena_stage1[1], "sq_taken_gatehouse_arena_stage1[1]", false, "") or held
        held = cw_41.observe(sq_taken_gatehouse_arena_stage1[2], "sq_taken_gatehouse_arena_stage1[2]", false, "") or held
        held = cw_42.observe(sq_taken_gatehouse_arena_stage1[3], "sq_taken_gatehouse_arena_stage1[3]", false, "") or held
        held = cw_43.observe(sq_taken_gatehouse_arena_stage2[0], "sq_taken_gatehouse_arena_stage2[0]", false, "") or held
        held = cw_44.observe(sq_taken_gatehouse_arena_stage2[1], "sq_taken_gatehouse_arena_stage2[1]", false, "") or held
        held = cw_45.observe(sq_taken_gatehouse_arena_stage2[2], "sq_taken_gatehouse_arena_stage2[2]", false, "") or held
        held = cw_46.observe(sq_taken_gatehouse_arena_stage2[3], "sq_taken_gatehouse_arena_stage2[3]", false, "") or held
        held = cw_47.observe(sq_taken_gatehouse_arena_stage3[0], "sq_taken_gatehouse_arena_stage3[0]", false, "") or held
        held = cw_48.observe(sq_taken_gatehouse_arena_stage3[1], "sq_taken_gatehouse_arena_stage3[1]", false, "") or held
        held = cw_49.observe(sq_taken_gatehouse_arena_stage3[2], "sq_taken_gatehouse_arena_stage3[2]", false, "") or held
        held = cw_50.observe(sq_taken_gatehouse_arena_stage3[3], "sq_taken_gatehouse_arena_stage3[3]", false, "") or held
        held = cw_51.observe(sq_taken_arena_cliff_center, "sq_taken_arena_cliff_center", false, "") or held
        held = cw_52.observe(sq_taken_arena_cliff_left, "sq_taken_arena_cliff_left", false, "") or held
        held = cw_53.observe(sq_taken_arena_cliff_right, "sq_taken_arena_cliff_right", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mars_portal_2_com01: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_32.pending() or cw_33.pending() or cw_34.pending() or cw_35.pending() or cw_36.pending() or cw_37.pending() or cw_38.pending() or cw_39.pending() or cw_40.pending() or cw_41.pending() or cw_42.pending() or cw_43.pending() or cw_44.pending() or cw_45.pending() or cw_46.pending() or cw_47.pending() or cw_48.pending() or cw_49.pending() or cw_50.pending() or cw_51.pending() or cw_52.pending() or cw_53.pending():
            if idle_after([sq_outpost_drop_anchor1, sq_outpost_drop_anchor2, sq_outpost_outer_support1, sq_outpost_outer_support2, sq_outpost_outer_support3, sq_outpost_center_anchor, sq_outpost_center_support1, sq_outpost_platform_anchor, sq_outpost_platform_support1, sq_outpost_drop_support1, sq_outpost_drop_support2, sq_outpost_push_anchor1, sq_outpost_push_support1, sq_outpost_push_anchor2, sq_outpost_push_support2, sq_arena_dropship, sq_arena_anchor, sq_arena_support1, sq_arena_support2, sq_arena_support3, sq_taken_outpost_garage, sq_taken_outpost_tower, sq_taken_outpost_platform_front, sq_taken_outpost_platform_side, sq_taken_outpost_sniper1, sq_taken_outpost_sniper3, sq_taken_outpost_wave1_platform_major, sq_taken_outpost_wave1_platform_support, sq_taken_outpost_wave1_fork_right, sq_taken_outpost_wave1_fork_left, sq_taken_outpost_wave2_behind_major, sq_taken_outpost_wave2_behind_support1, sq_taken_outpost_wave2_behind_support2, sq_taken_outpost_wave2_center_major, sq_taken_outpost_wave2_center_support, sq_taken_outpost_wave2_garage_major, sq_taken_outpost_wave2_garage_major_named, sq_taken_outpost_wave2_garage_support1, sq_taken_outpost_wave2_garage_support2, sq_taken_gatehouse_arena_stage1[0], sq_taken_gatehouse_arena_stage1[1], sq_taken_gatehouse_arena_stage1[2], sq_taken_gatehouse_arena_stage1[3], sq_taken_gatehouse_arena_stage2[0], sq_taken_gatehouse_arena_stage2[1], sq_taken_gatehouse_arena_stage2[2], sq_taken_gatehouse_arena_stage2[3], sq_taken_gatehouse_arena_stage3[0], sq_taken_gatehouse_arena_stage3[1], sq_taken_gatehouse_arena_stage3[2], sq_taken_gatehouse_arena_stage3[3], sq_taken_arena_cliff_center, sq_taken_arena_cliff_left, sq_taken_arena_cliff_right], []) > 0:
                cw_0.give_up("sq_outpost_drop_anchor1", sq_outpost_drop_anchor1, true)
                cw_1.give_up("sq_outpost_drop_anchor2", sq_outpost_drop_anchor2, true)
                cw_2.give_up("sq_outpost_outer_support1", sq_outpost_outer_support1, false)
                cw_3.give_up("sq_outpost_outer_support2", sq_outpost_outer_support2, false)
                cw_4.give_up("sq_outpost_outer_support3", sq_outpost_outer_support3, false)
                cw_5.give_up("sq_outpost_center_anchor", sq_outpost_center_anchor, true)
                cw_6.give_up("sq_outpost_center_support1", sq_outpost_center_support1, true)
                cw_7.give_up("sq_outpost_platform_anchor", sq_outpost_platform_anchor, true)
                cw_8.give_up("sq_outpost_platform_support1", sq_outpost_platform_support1, false)
                cw_9.give_up("sq_outpost_drop_support1", sq_outpost_drop_support1, false)
                cw_10.give_up("sq_outpost_drop_support2", sq_outpost_drop_support2, true)
                cw_11.give_up("sq_outpost_push_anchor1", sq_outpost_push_anchor1, true)
                cw_12.give_up("sq_outpost_push_support1", sq_outpost_push_support1, false)
                cw_13.give_up("sq_outpost_push_anchor2", sq_outpost_push_anchor2, true)
                cw_14.give_up("sq_outpost_push_support2", sq_outpost_push_support2, false)
                cw_15.give_up("sq_arena_dropship", sq_arena_dropship, true)
                cw_16.give_up("sq_arena_anchor", sq_arena_anchor, true)
                cw_17.give_up("sq_arena_support1", sq_arena_support1, false)
                cw_18.give_up("sq_arena_support2", sq_arena_support2, false)
                cw_19.give_up("sq_arena_support3", sq_arena_support3, false)
                cw_20.give_up("sq_taken_outpost_garage", sq_taken_outpost_garage, false)
                cw_21.give_up("sq_taken_outpost_tower", sq_taken_outpost_tower, false)
                cw_22.give_up("sq_taken_outpost_platform_front", sq_taken_outpost_platform_front, true)
                cw_23.give_up("sq_taken_outpost_platform_side", sq_taken_outpost_platform_side, true)
                cw_24.give_up("sq_taken_outpost_sniper1", sq_taken_outpost_sniper1, false)
                cw_25.give_up("sq_taken_outpost_sniper3", sq_taken_outpost_sniper3, false)
                cw_26.give_up("sq_taken_outpost_wave1_platform_major", sq_taken_outpost_wave1_platform_major, true)
                cw_27.give_up("sq_taken_outpost_wave1_platform_support", sq_taken_outpost_wave1_platform_support, true)
                cw_28.give_up("sq_taken_outpost_wave1_fork_right", sq_taken_outpost_wave1_fork_right, true)
                cw_29.give_up("sq_taken_outpost_wave1_fork_left", sq_taken_outpost_wave1_fork_left, true)
                cw_30.give_up("sq_taken_outpost_wave2_behind_major", sq_taken_outpost_wave2_behind_major, true)
                cw_31.give_up("sq_taken_outpost_wave2_behind_support1", sq_taken_outpost_wave2_behind_support1, true)
                cw_32.give_up("sq_taken_outpost_wave2_behind_support2", sq_taken_outpost_wave2_behind_support2, true)
                cw_33.give_up("sq_taken_outpost_wave2_center_major", sq_taken_outpost_wave2_center_major, true)
                cw_34.give_up("sq_taken_outpost_wave2_center_support", sq_taken_outpost_wave2_center_support, true)
                cw_35.give_up("sq_taken_outpost_wave2_garage_major", sq_taken_outpost_wave2_garage_major, true)
                cw_36.give_up("sq_taken_outpost_wave2_garage_major_named", sq_taken_outpost_wave2_garage_major_named, true)
                cw_37.give_up("sq_taken_outpost_wave2_garage_support1", sq_taken_outpost_wave2_garage_support1, false)
                cw_38.give_up("sq_taken_outpost_wave2_garage_support2", sq_taken_outpost_wave2_garage_support2, false)
                cw_39.give_up("sq_taken_gatehouse_arena_stage1[0]", sq_taken_gatehouse_arena_stage1[0], false)
                cw_40.give_up("sq_taken_gatehouse_arena_stage1[1]", sq_taken_gatehouse_arena_stage1[1], false)
                cw_41.give_up("sq_taken_gatehouse_arena_stage1[2]", sq_taken_gatehouse_arena_stage1[2], true)
                cw_42.give_up("sq_taken_gatehouse_arena_stage1[3]", sq_taken_gatehouse_arena_stage1[3], true)
                cw_43.give_up("sq_taken_gatehouse_arena_stage2[0]", sq_taken_gatehouse_arena_stage2[0], true)
                cw_44.give_up("sq_taken_gatehouse_arena_stage2[1]", sq_taken_gatehouse_arena_stage2[1], true)
                cw_45.give_up("sq_taken_gatehouse_arena_stage2[2]", sq_taken_gatehouse_arena_stage2[2], true)
                cw_46.give_up("sq_taken_gatehouse_arena_stage2[3]", sq_taken_gatehouse_arena_stage2[3], true)
                cw_47.give_up("sq_taken_gatehouse_arena_stage3[0]", sq_taken_gatehouse_arena_stage3[0], true)
                cw_48.give_up("sq_taken_gatehouse_arena_stage3[1]", sq_taken_gatehouse_arena_stage3[1], true)
                cw_49.give_up("sq_taken_gatehouse_arena_stage3[2]", sq_taken_gatehouse_arena_stage3[2], true)
                cw_50.give_up("sq_taken_gatehouse_arena_stage3[3]", sq_taken_gatehouse_arena_stage3[3], true)
                cw_51.give_up("sq_taken_arena_cliff_center", sq_taken_arena_cliff_center, true)
                cw_52.give_up("sq_taken_arena_cliff_left", sq_taken_arena_cliff_left, true)
                cw_53.give_up("sq_taken_arena_cliff_right", sq_taken_arena_cliff_right, true)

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

def begin_garage():
    place_group([sq_garage_anchor, sq_garage_support1])

def begin_outpost():
    sc_outpost.wake()

script sc_outpost():
    fight([sq_outpost_outer_support1, sq_outpost_outer_support2, sq_outpost_outer_support3])
    fight([sq_outpost_center_anchor, sq_outpost_center_support1])
    fight([sq_outpost_platform_anchor, sq_outpost_platform_support1])
    outpost_done = true

def outpost_cleared():
    return outpost_done

def arm_placement():
    pf_obj_gatehouse_outer_outpost_placement.arm()

def disarm_placement():
    pf_obj_gatehouse_outer_outpost_placement.disarm()
    if pf_obj_gatehouse_outer_outpost_placement.used():
        pf_obj_gatehouse_outer_outpost_placement._object.set_device_position(1)  # the live capture has no part position for this one

def placement_used():
    return pf_obj_gatehouse_outer_outpost_placement.used()

def begin_drop():
    sc_drop.wake()

script sc_drop():
    place_group([sq_outpost_drop_ship, sq_outpost_drop_anchor1, sq_outpost_drop_anchor2])
    sleep_until(group_dead([sq_outpost_drop_anchor1, sq_outpost_drop_anchor2]))
    fight([sq_outpost_drop_support1, sq_outpost_drop_support2])
    drop_done = true

def drop_cleared():
    return drop_done

def begin_push():
    sc_push.wake()

script sc_push():
    fight([sq_outpost_push_anchor1, sq_outpost_push_support1])
    wait_fall(sq_outpost_push_anchor2__major_phalanx)
    fight([sq_outpost_push_anchor2, sq_outpost_push_support2])
    push_done = true

def push_cleared():
    return push_done

def begin_arena():
    sc_arena.wake()

script sc_arena():
    fight([sq_arena_dropship, sq_arena_anchor, sq_arena_support1])
    fight([sq_arena_support2, sq_arena_support3])
    place_group([sq_arena_major])
    wait_fall(sq_arena_major__goliath)
    arena_done = true

def arena_cleared():
    return arena_done

# The reworked world's own Taken squads (rows the base world does not have). The
# outpost's Taken majors (phase02's pf_obj_taken_outpost_kill_majors): the garage
# and tower squads, two waves with their majors (the names carry wave1 and wave2)
# and the snipers. The order inside is ours; which of the base's Cabal squads the
# rework dropped is not known, so both sets are played.
def begin_taken_outpost():
    sc_taken_outpost.wake()

script sc_taken_outpost():
    fight([sq_taken_outpost_garage, sq_taken_outpost_tower, sq_taken_outpost_platform_front, sq_taken_outpost_platform_side, sq_taken_outpost_sniper1, sq_taken_outpost_sniper3])
    place_group([sq_taken_outpost_wave1_platform_major, sq_taken_outpost_wave1_platform_support, sq_taken_outpost_wave1_fork_right, sq_taken_outpost_wave1_fork_left])
    place_group([sq_taken_outpost_wave2_behind_major, sq_taken_outpost_wave2_behind_support1])
    sleep_until(group_dead([sq_taken_outpost_wave1_platform_major, sq_taken_outpost_wave1_platform_support, sq_taken_outpost_wave1_fork_right, sq_taken_outpost_wave1_fork_left]))
    place_group([sq_taken_outpost_wave2_behind_support2, sq_taken_outpost_wave2_center_major, sq_taken_outpost_wave2_center_support])
    sleep_until(group_dead([sq_taken_outpost_wave2_behind_major, sq_taken_outpost_wave2_behind_support1, sq_taken_outpost_wave2_behind_support2, sq_taken_outpost_wave2_center_major, sq_taken_outpost_wave2_center_support]))
    fight([sq_taken_outpost_wave2_garage_major, sq_taken_outpost_wave2_garage_major_named, sq_taken_outpost_wave2_garage_support1, sq_taken_outpost_wave2_garage_support2])
    taken_outpost_done = true

def taken_outpost_cleared():
    return taken_outpost_done

# The arena's scan (phase03's pf_obj_gatehouse_arena_scan, with a nav point
# np_obj_lure_first and three lure triggers pt_lure_gatehouse_arena_1..3): reading
# of the names is that the party scans three lures and each brings a Taken stage
# (stage1..stage3, four squads each). Inferred; the cliff squads wait with them.
def begin_scan():
    sc_scan.wake()

script sc_scan():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from the tester's run
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_lure_gatehouse_arena_1.reset()
    pt_lure_gatehouse_arena_2.reset()
    pt_lure_gatehouse_arena_3.reset()
    sleep_until(pt_lure_gatehouse_arena_1.is_triggered())
    fight([sq_taken_gatehouse_arena_stage1[0], sq_taken_gatehouse_arena_stage1[1], sq_taken_gatehouse_arena_stage1[2], sq_taken_gatehouse_arena_stage1[3]])
    sleep_until(pt_lure_gatehouse_arena_2.is_triggered())
    fight([sq_taken_gatehouse_arena_stage2[0], sq_taken_gatehouse_arena_stage2[1], sq_taken_gatehouse_arena_stage2[2], sq_taken_gatehouse_arena_stage2[3]])
    sleep_until(pt_lure_gatehouse_arena_3.is_triggered())
    fight([sq_taken_gatehouse_arena_stage3[0], sq_taken_gatehouse_arena_stage3[1], sq_taken_gatehouse_arena_stage3[2], sq_taken_gatehouse_arena_stage3[3]])
    fight([sq_taken_arena_cliff_center, sq_taken_arena_cliff_left, sq_taken_arena_cliff_right])
    scan_done = true

def scan_cleared():
    return scan_done

# The arena boss (pf_obj_gatehouse_arena_boss): the Taken Gate Lord (the actor
# member of sq_taken_gatehouse_arena_boss). Waited on like the base arena's major.
def begin_arena_boss():
    sc_arena_boss.wake()

script sc_arena_boss():
    place_group([sq_taken_gatehouse_arena_boss])
    wait_fall(sq_taken_gatehouse_arena_boss__taken_gate_lord)
    arena_boss_done = true

def arena_boss_dead():
    return arena_boss_done

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_taken_outpost_garage.area_passed()
