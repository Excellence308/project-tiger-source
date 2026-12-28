# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_portal_2_redux\venus_portal_2_redux\enc_technogod_portal2_redux.es
#
# The Technogod: the encounter of phase_technogod_objective_redux and
# phase_technogod_boss_redux, in the bundle enc_technogod_portal2_redux. Structure and
# flow are our base world's (venus_portal_2: the first fight, the soul coffin, the
# Archon with servitors, shanks, vandals and captains); the rows differ. Gone from
# the base: sq_vex_snipers, sq_ledge01..03, sq_lower01, sq_drop01 and 02, and the
# tier-two names of the servitor and captains (now sq_boss_servitor_tier2 and
# sq_boss_captains_tier2). New: a Taken set (init, melee, ranged, snipers, fodder
# top and bottom, mid fodder, anchor and heavy, each with a tier two where the rows
# have one) for the new pf_kill_taken objective, and a Taken Archon (sq_boss_taken,
# ultra captain member) for pf_summon_taken_boss and pf_kill_taken_boss. The order,
# and which squads go with which objective, are ours. Not written: the skiffs'
# flight, the invincible hop-on, the boss monitor's use, the filters, the squad
# groups (the rows list no children), the AI objective, the props.

@activity_bundle("enc_technogod_portal2_redux")
venus_portal_2_redux_coffin soul_coffin_prefab
bool fallen_done = false
bool taken_done = false
bool boss_done = false
bool taken_boss_done = false
trigger_volume tv_summon_boss
player_trigger pt_summon_boss bind(tv_summon_boss)
squad_member sq_boss__ultra_captain
squad_member sq_boss_taken__ultra_captain
squad sq_boss
squad sq_boss_taken
squad sq_vex
squad sq_fallen_init
squad sq_ledge_sniper01
squad sq_ledge_sniper02
squad sq_shock_daggers01
squad sq_shock_daggers02
squad sq_shock_shanks01
squad sq_shock_shanks02
squad sq_boss_servitor
squad sq_boss_servitor_tier2
squad sq_boss_shanks_btm01
squad sq_boss_shanks_btm02
squad sq_boss_shanks_top01
squad sq_boss_shanks_top02
squad sq_boss_invis_vandals_top
squad sq_boss_invis_vandals_btm01
squad sq_boss_invis_vandals_btm02
squad sq_boss_captains
squad sq_boss_captains_tier2
squad sq_skiff01
squad sq_skiff02
squad sq_init_taken
squad sq_taken_melee01
squad sq_taken_melee02
squad sq_taken_ranged01
squad sq_taken_ranged02
squad sq_taken_sniper01
squad sq_taken_sniper02
squad sq_taken_fodder_btm01
squad sq_taken_fodder_btm02
squad sq_taken_fodder_top01
squad sq_taken_fodder_top02
squad sq_taken_mid_fodder_top
squad sq_taken_mid_fodder_btm01
squad sq_taken_mid_fodder_btm02
squad sq_taken_anchor
squad sq_taken_anchor_tier2
squad sq_taken_heavy
squad sq_taken_heavy_tier2
venus_portal_2_redux_squadwait cw_0
venus_portal_2_redux_squadwait cw_1
venus_portal_2_redux_squadwait cw_2
venus_portal_2_redux_squadwait cw_3
venus_portal_2_redux_squadwait cw_4
venus_portal_2_redux_squadwait cw_5
venus_portal_2_redux_squadwait cw_6
venus_portal_2_redux_squadwait cw_7
venus_portal_2_redux_squadwait cw_8
venus_portal_2_redux_squadwait cw_9
venus_portal_2_redux_squadwait cw_10
venus_portal_2_redux_squadwait cw_11
venus_portal_2_redux_squadwait cw_12
venus_portal_2_redux_squadwait cw_13
venus_portal_2_redux_squadwait cw_14
venus_portal_2_redux_squadwait cw_15
venus_portal_2_redux_squadwait cw_16
venus_portal_2_redux_squadwait cw_17
venus_portal_2_redux_squadwait cw_18
venus_portal_2_redux_squadwait cw_19
venus_portal_2_redux_squadwait cw_20
venus_portal_2_redux_squadwait cw_21
venus_portal_2_redux_squadwait cw_22
venus_portal_2_redux_squadwait cw_23
venus_portal_2_redux_squadwait cw_24
venus_portal_2_redux_squadwait cw_25
venus_portal_2_redux_squadwait cw_26
venus_portal_2_redux_squadwait cw_27
venus_portal_2_redux_squadwait cw_28
venus_portal_2_redux_squadwait cw_29
venus_portal_2_redux_squadwait cw_30
venus_portal_2_redux_squadwait cw_31
venus_portal_2_redux_squadwait cw_32
venus_portal_2_redux_squadwait cw_33
venus_portal_2_redux_squadwait cw_34
venus_portal_2_redux_squadwait cw_35
venus_portal_2_redux_squadwait cw_36

# The wait on a squad (ours, see venus_portal_2_redux_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
trigger_volume kv_sphere_top
trigger_group t_kv_sphere_top bind(kv_sphere_top)
trigger_volume kv_sphere_mid
trigger_group t_kv_sphere_mid bind(kv_sphere_mid)
trigger_volume kv_sphere_low
trigger_group t_kv_sphere_low bind(kv_sphere_low)
trigger_volume kv_sphere_bottom
trigger_group t_kv_sphere_bottom bind(kv_sphere_bottom)
def carry_mark(sq):
    if sq == sq_fallen_init:
        cw_0.mark()
    if sq == sq_vex:
        cw_1.mark()
    if sq == sq_ledge_sniper01:
        cw_2.mark()
    if sq == sq_ledge_sniper02:
        cw_3.mark()
    if sq == sq_shock_daggers01:
        cw_4.mark()
    if sq == sq_shock_daggers02:
        cw_5.mark()
    if sq == sq_shock_shanks01:
        cw_6.mark()
    if sq == sq_shock_shanks02:
        cw_7.mark()
    if sq == sq_init_taken:
        cw_8.mark()
    if sq == sq_taken_melee01:
        cw_9.mark()
    if sq == sq_taken_melee02:
        cw_10.mark()
    if sq == sq_taken_ranged01:
        cw_11.mark()
    if sq == sq_taken_ranged02:
        cw_12.mark()
    if sq == sq_taken_sniper01:
        cw_13.mark()
    if sq == sq_taken_sniper02:
        cw_14.mark()
    if sq == sq_taken_fodder_top01:
        cw_15.mark()
    if sq == sq_taken_fodder_top02:
        cw_16.mark()
    if sq == sq_taken_mid_fodder_top:
        cw_17.mark()
    if sq == sq_taken_fodder_btm01:
        cw_18.mark()
    if sq == sq_taken_fodder_btm02:
        cw_19.mark()
    if sq == sq_taken_mid_fodder_btm01:
        cw_20.mark()
    if sq == sq_taken_mid_fodder_btm02:
        cw_21.mark()
    if sq == sq_taken_anchor:
        cw_22.mark()
    if sq == sq_taken_anchor_tier2:
        cw_23.mark()
    if sq == sq_taken_heavy:
        cw_24.mark()
    if sq == sq_taken_heavy_tier2:
        cw_25.mark()
    if sq == sq_boss_servitor:
        cw_26.mark()
    if sq == sq_boss_shanks_top01:
        cw_27.mark()
    if sq == sq_boss_shanks_top02:
        cw_28.mark()
    if sq == sq_boss_servitor_tier2:
        cw_29.mark()
    if sq == sq_boss_shanks_btm01:
        cw_30.mark()
    if sq == sq_boss_shanks_btm02:
        cw_31.mark()
    if sq == sq_boss_invis_vandals_top:
        cw_32.mark()
    if sq == sq_boss_invis_vandals_btm01:
        cw_33.mark()
    if sq == sq_boss_invis_vandals_btm02:
        cw_34.mark()
    if sq == sq_boss_captains:
        cw_35.mark()
    if sq == sq_boss_captains_tier2:
        cw_36.mark()
    pass

def squad_gone(sq):
    if sq == sq_fallen_init:
        return cw_0.gone(sq_fallen_init, "sq_fallen_init", false, "")
    if sq == sq_vex:
        return cw_1.gone(sq_vex, "sq_vex", false, "")
    if sq == sq_ledge_sniper01:
        return cw_2.gone(sq_ledge_sniper01, "sq_ledge_sniper01", false, "")
    if sq == sq_ledge_sniper02:
        return cw_3.gone(sq_ledge_sniper02, "sq_ledge_sniper02", false, "")
    if sq == sq_shock_daggers01:
        return cw_4.gone(sq_shock_daggers01, "sq_shock_daggers01", false, "")
    if sq == sq_shock_daggers02:
        return cw_5.gone(sq_shock_daggers02, "sq_shock_daggers02", false, "")
    if sq == sq_shock_shanks01:
        return cw_6.gone(sq_shock_shanks01, "sq_shock_shanks01", false, "")
    if sq == sq_shock_shanks02:
        return cw_7.gone(sq_shock_shanks02, "sq_shock_shanks02", false, "")
    if sq == sq_init_taken:
        return cw_8.gone(sq_init_taken, "sq_init_taken", false, "")
    if sq == sq_taken_melee01:
        return cw_9.gone(sq_taken_melee01, "sq_taken_melee01", false, "")
    if sq == sq_taken_melee02:
        return cw_10.gone(sq_taken_melee02, "sq_taken_melee02", false, "")
    if sq == sq_taken_ranged01:
        return cw_11.gone(sq_taken_ranged01, "sq_taken_ranged01", false, "")
    if sq == sq_taken_ranged02:
        return cw_12.gone(sq_taken_ranged02, "sq_taken_ranged02", false, "")
    if sq == sq_taken_sniper01:
        return cw_13.gone(sq_taken_sniper01, "sq_taken_sniper01", false, "")
    if sq == sq_taken_sniper02:
        return cw_14.gone(sq_taken_sniper02, "sq_taken_sniper02", false, "")
    if sq == sq_taken_fodder_top01:
        return cw_15.gone(sq_taken_fodder_top01, "sq_taken_fodder_top01", false, "")
    if sq == sq_taken_fodder_top02:
        return cw_16.gone(sq_taken_fodder_top02, "sq_taken_fodder_top02", false, "")
    if sq == sq_taken_mid_fodder_top:
        return cw_17.gone(sq_taken_mid_fodder_top, "sq_taken_mid_fodder_top", false, "")
    if sq == sq_taken_fodder_btm01:
        return cw_18.gone(sq_taken_fodder_btm01, "sq_taken_fodder_btm01", false, "")
    if sq == sq_taken_fodder_btm02:
        return cw_19.gone(sq_taken_fodder_btm02, "sq_taken_fodder_btm02", false, "")
    if sq == sq_taken_mid_fodder_btm01:
        return cw_20.gone(sq_taken_mid_fodder_btm01, "sq_taken_mid_fodder_btm01", false, "")
    if sq == sq_taken_mid_fodder_btm02:
        return cw_21.gone(sq_taken_mid_fodder_btm02, "sq_taken_mid_fodder_btm02", false, "")
    if sq == sq_taken_anchor:
        return cw_22.gone(sq_taken_anchor, "sq_taken_anchor", false, "")
    if sq == sq_taken_anchor_tier2:
        return cw_23.gone(sq_taken_anchor_tier2, "sq_taken_anchor_tier2", false, "")
    if sq == sq_taken_heavy:
        return cw_24.gone(sq_taken_heavy, "sq_taken_heavy", false, "")
    if sq == sq_taken_heavy_tier2:
        return cw_25.gone(sq_taken_heavy_tier2, "sq_taken_heavy_tier2", false, "")
    if sq == sq_boss_servitor:
        return cw_26.gone(sq_boss_servitor, "sq_boss_servitor", false, "")
    if sq == sq_boss_shanks_top01:
        return cw_27.gone(sq_boss_shanks_top01, "sq_boss_shanks_top01", false, "")
    if sq == sq_boss_shanks_top02:
        return cw_28.gone(sq_boss_shanks_top02, "sq_boss_shanks_top02", false, "")
    if sq == sq_boss_servitor_tier2:
        return cw_29.gone(sq_boss_servitor_tier2, "sq_boss_servitor_tier2", false, "")
    if sq == sq_boss_shanks_btm01:
        return cw_30.gone(sq_boss_shanks_btm01, "sq_boss_shanks_btm01", false, "")
    if sq == sq_boss_shanks_btm02:
        return cw_31.gone(sq_boss_shanks_btm02, "sq_boss_shanks_btm02", false, "")
    if sq == sq_boss_invis_vandals_top:
        return cw_32.gone(sq_boss_invis_vandals_top, "sq_boss_invis_vandals_top", false, "")
    if sq == sq_boss_invis_vandals_btm01:
        return cw_33.gone(sq_boss_invis_vandals_btm01, "sq_boss_invis_vandals_btm01", false, "")
    if sq == sq_boss_invis_vandals_btm02:
        return cw_34.gone(sq_boss_invis_vandals_btm02, "sq_boss_invis_vandals_btm02", false, "")
    if sq == sq_boss_captains:
        return cw_35.gone(sq_boss_captains, "sq_boss_captains", false, "")
    if sq == sq_boss_captains_tier2:
        return cw_36.gone(sq_boss_captains_tier2, "sq_boss_captains_tier2", false, "")
    return sq.alive_count() == 0

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_shock_daggers01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shock_daggers02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shock_shanks01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shock_shanks02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_melee01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_melee02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_ranged01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_ranged02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_fodder_top01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_fodder_top02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_fodder_btm01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_fodder_btm02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_taken_anchor_tier2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_servitor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_shanks_top01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_shanks_top02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_servitor_tier2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_shanks_btm01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_shanks_btm02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_invis_vandals_top:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_invis_vandals_btm01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_invis_vandals_btm02:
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
    if sq == sq_fallen_init:
        return cw_0.still_for()
    if sq == sq_vex:
        return cw_1.still_for()
    if sq == sq_ledge_sniper01:
        return cw_2.still_for()
    if sq == sq_ledge_sniper02:
        return cw_3.still_for()
    if sq == sq_shock_daggers01:
        return cw_4.still_for()
    if sq == sq_shock_daggers02:
        return cw_5.still_for()
    if sq == sq_shock_shanks01:
        return cw_6.still_for()
    if sq == sq_shock_shanks02:
        return cw_7.still_for()
    if sq == sq_init_taken:
        return cw_8.still_for()
    if sq == sq_taken_melee01:
        return cw_9.still_for()
    if sq == sq_taken_melee02:
        return cw_10.still_for()
    if sq == sq_taken_ranged01:
        return cw_11.still_for()
    if sq == sq_taken_ranged02:
        return cw_12.still_for()
    if sq == sq_taken_sniper01:
        return cw_13.still_for()
    if sq == sq_taken_sniper02:
        return cw_14.still_for()
    if sq == sq_taken_fodder_top01:
        return cw_15.still_for()
    if sq == sq_taken_fodder_top02:
        return cw_16.still_for()
    if sq == sq_taken_mid_fodder_top:
        return cw_17.still_for()
    if sq == sq_taken_fodder_btm01:
        return cw_18.still_for()
    if sq == sq_taken_fodder_btm02:
        return cw_19.still_for()
    if sq == sq_taken_mid_fodder_btm01:
        return cw_20.still_for()
    if sq == sq_taken_mid_fodder_btm02:
        return cw_21.still_for()
    if sq == sq_taken_anchor:
        return cw_22.still_for()
    if sq == sq_taken_anchor_tier2:
        return cw_23.still_for()
    if sq == sq_taken_heavy:
        return cw_24.still_for()
    if sq == sq_taken_heavy_tier2:
        return cw_25.still_for()
    if sq == sq_boss_servitor:
        return cw_26.still_for()
    if sq == sq_boss_shanks_top01:
        return cw_27.still_for()
    if sq == sq_boss_shanks_top02:
        return cw_28.still_for()
    if sq == sq_boss_servitor_tier2:
        return cw_29.still_for()
    if sq == sq_boss_shanks_btm01:
        return cw_30.still_for()
    if sq == sq_boss_shanks_btm02:
        return cw_31.still_for()
    if sq == sq_boss_invis_vandals_top:
        return cw_32.still_for()
    if sq == sq_boss_invis_vandals_btm01:
        return cw_33.still_for()
    if sq == sq_boss_invis_vandals_btm02:
        return cw_34.still_for()
    if sq == sq_boss_captains:
        return cw_35.still_for()
    if sq == sq_boss_captains_tier2:
        return cw_36.still_for()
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
        held = cw_0.observe(sq_fallen_init, "sq_fallen_init", false, "") or held
        held = cw_1.observe(sq_vex, "sq_vex", false, "") or held
        held = cw_2.observe(sq_ledge_sniper01, "sq_ledge_sniper01", false, "") or held
        held = cw_3.observe(sq_ledge_sniper02, "sq_ledge_sniper02", false, "") or held
        held = cw_4.observe(sq_shock_daggers01, "sq_shock_daggers01", false, "") or held
        held = cw_5.observe(sq_shock_daggers02, "sq_shock_daggers02", false, "") or held
        held = cw_6.observe(sq_shock_shanks01, "sq_shock_shanks01", false, "") or held
        held = cw_7.observe(sq_shock_shanks02, "sq_shock_shanks02", false, "") or held
        held = cw_8.observe(sq_init_taken, "sq_init_taken", false, "") or held
        held = cw_9.observe(sq_taken_melee01, "sq_taken_melee01", false, "") or held
        held = cw_10.observe(sq_taken_melee02, "sq_taken_melee02", false, "") or held
        held = cw_11.observe(sq_taken_ranged01, "sq_taken_ranged01", false, "") or held
        held = cw_12.observe(sq_taken_ranged02, "sq_taken_ranged02", false, "") or held
        held = cw_13.observe(sq_taken_sniper01, "sq_taken_sniper01", false, "") or held
        held = cw_14.observe(sq_taken_sniper02, "sq_taken_sniper02", false, "") or held
        held = cw_15.observe(sq_taken_fodder_top01, "sq_taken_fodder_top01", false, "") or held
        held = cw_16.observe(sq_taken_fodder_top02, "sq_taken_fodder_top02", false, "") or held
        held = cw_17.observe(sq_taken_mid_fodder_top, "sq_taken_mid_fodder_top", false, "") or held
        held = cw_18.observe(sq_taken_fodder_btm01, "sq_taken_fodder_btm01", false, "") or held
        held = cw_19.observe(sq_taken_fodder_btm02, "sq_taken_fodder_btm02", false, "") or held
        held = cw_20.observe(sq_taken_mid_fodder_btm01, "sq_taken_mid_fodder_btm01", false, "") or held
        held = cw_21.observe(sq_taken_mid_fodder_btm02, "sq_taken_mid_fodder_btm02", false, "") or held
        held = cw_22.observe(sq_taken_anchor, "sq_taken_anchor", false, "") or held
        held = cw_23.observe(sq_taken_anchor_tier2, "sq_taken_anchor_tier2", false, "") or held
        held = cw_24.observe(sq_taken_heavy, "sq_taken_heavy", false, "") or held
        held = cw_25.observe(sq_taken_heavy_tier2, "sq_taken_heavy_tier2", false, "") or held
        held = cw_26.observe(sq_boss_servitor, "sq_boss_servitor", false, "") or held
        held = cw_27.observe(sq_boss_shanks_top01, "sq_boss_shanks_top01", false, "") or held
        held = cw_28.observe(sq_boss_shanks_top02, "sq_boss_shanks_top02", false, "") or held
        held = cw_29.observe(sq_boss_servitor_tier2, "sq_boss_servitor_tier2", false, "") or held
        held = cw_30.observe(sq_boss_shanks_btm01, "sq_boss_shanks_btm01", false, "") or held
        held = cw_31.observe(sq_boss_shanks_btm02, "sq_boss_shanks_btm02", false, "") or held
        held = cw_32.observe(sq_boss_invis_vandals_top, "sq_boss_invis_vandals_top", false, "") or held
        held = cw_33.observe(sq_boss_invis_vandals_btm01, "sq_boss_invis_vandals_btm01", false, "") or held
        held = cw_34.observe(sq_boss_invis_vandals_btm02, "sq_boss_invis_vandals_btm02", false, "") or held
        held = cw_35.observe(sq_boss_captains, "sq_boss_captains", false, "") or held
        held = cw_36.observe(sq_boss_captains_tier2, "sq_boss_captains_tier2", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("venus_portal_2_redux: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_32.pending() or cw_33.pending() or cw_34.pending() or cw_35.pending() or cw_36.pending():
            if idle_after([sq_fallen_init, sq_vex, sq_ledge_sniper01, sq_ledge_sniper02, sq_shock_daggers01, sq_shock_daggers02, sq_shock_shanks01, sq_shock_shanks02, sq_init_taken, sq_taken_melee01, sq_taken_melee02, sq_taken_ranged01, sq_taken_ranged02, sq_taken_sniper01, sq_taken_sniper02, sq_taken_fodder_top01, sq_taken_fodder_top02, sq_taken_mid_fodder_top, sq_taken_fodder_btm01, sq_taken_fodder_btm02, sq_taken_mid_fodder_btm01, sq_taken_mid_fodder_btm02, sq_taken_anchor, sq_taken_anchor_tier2, sq_taken_heavy, sq_taken_heavy_tier2, sq_boss_servitor, sq_boss_shanks_top01, sq_boss_shanks_top02, sq_boss_servitor_tier2, sq_boss_shanks_btm01, sq_boss_shanks_btm02, sq_boss_invis_vandals_top, sq_boss_invis_vandals_btm01, sq_boss_invis_vandals_btm02, sq_boss_captains, sq_boss_captains_tier2], []) > 0:
                cw_0.give_up("sq_fallen_init", sq_fallen_init, false)
                cw_1.give_up("sq_vex", sq_vex, false)
                cw_2.give_up("sq_ledge_sniper01", sq_ledge_sniper01, false)
                cw_3.give_up("sq_ledge_sniper02", sq_ledge_sniper02, false)
                cw_4.give_up("sq_shock_daggers01", sq_shock_daggers01, true)
                cw_5.give_up("sq_shock_daggers02", sq_shock_daggers02, true)
                cw_6.give_up("sq_shock_shanks01", sq_shock_shanks01, true)
                cw_7.give_up("sq_shock_shanks02", sq_shock_shanks02, true)
                cw_8.give_up("sq_init_taken", sq_init_taken, false)
                cw_9.give_up("sq_taken_melee01", sq_taken_melee01, true)
                cw_10.give_up("sq_taken_melee02", sq_taken_melee02, true)
                cw_11.give_up("sq_taken_ranged01", sq_taken_ranged01, true)
                cw_12.give_up("sq_taken_ranged02", sq_taken_ranged02, true)
                cw_13.give_up("sq_taken_sniper01", sq_taken_sniper01, false)
                cw_14.give_up("sq_taken_sniper02", sq_taken_sniper02, false)
                cw_15.give_up("sq_taken_fodder_top01", sq_taken_fodder_top01, true)
                cw_16.give_up("sq_taken_fodder_top02", sq_taken_fodder_top02, true)
                cw_17.give_up("sq_taken_mid_fodder_top", sq_taken_mid_fodder_top, false)
                cw_18.give_up("sq_taken_fodder_btm01", sq_taken_fodder_btm01, true)
                cw_19.give_up("sq_taken_fodder_btm02", sq_taken_fodder_btm02, true)
                cw_20.give_up("sq_taken_mid_fodder_btm01", sq_taken_mid_fodder_btm01, false)
                cw_21.give_up("sq_taken_mid_fodder_btm02", sq_taken_mid_fodder_btm02, false)
                cw_22.give_up("sq_taken_anchor", sq_taken_anchor, true)
                cw_23.give_up("sq_taken_anchor_tier2", sq_taken_anchor_tier2, true)
                cw_24.give_up("sq_taken_heavy", sq_taken_heavy, false)
                cw_25.give_up("sq_taken_heavy_tier2", sq_taken_heavy_tier2, false)
                cw_26.give_up("sq_boss_servitor", sq_boss_servitor, true)
                cw_27.give_up("sq_boss_shanks_top01", sq_boss_shanks_top01, true)
                cw_28.give_up("sq_boss_shanks_top02", sq_boss_shanks_top02, true)
                cw_29.give_up("sq_boss_servitor_tier2", sq_boss_servitor_tier2, true)
                cw_30.give_up("sq_boss_shanks_btm01", sq_boss_shanks_btm01, true)
                cw_31.give_up("sq_boss_shanks_btm02", sq_boss_shanks_btm02, true)
                cw_32.give_up("sq_boss_invis_vandals_top", sq_boss_invis_vandals_top, true)
                cw_33.give_up("sq_boss_invis_vandals_btm01", sq_boss_invis_vandals_btm01, true)
                cw_34.give_up("sq_boss_invis_vandals_btm02", sq_boss_invis_vandals_btm02, true)
                cw_35.give_up("sq_boss_captains", sq_boss_captains, false)
                cw_36.give_up("sq_boss_captains_tier2", sq_boss_captains_tier2, false)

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

def begin_fallen():
    sc_fallen.wake()

script sc_fallen():
    fight([sq_fallen_init, sq_vex, sq_ledge_sniper01])
    fight([sq_ledge_sniper02, sq_shock_daggers01, sq_shock_daggers02])
    fight([sq_shock_shanks01, sq_shock_shanks02])
    place_group([sq_skiff01])  # ours: a transport squad is placed, not waited on (it may never die or be reported; same rule as carry.mjs transportTest)
    place_group([sq_skiff02])  # ours: a transport squad is placed, not waited on (it may never die or be reported; same rule as carry.mjs transportTest)
    fallen_done = true

def fallen_cleared():
    return fallen_done

def begin_taken():
    sc_taken.wake()

script sc_taken():
    place_group([sq_init_taken, sq_taken_melee01, sq_taken_melee02])
    place_group([sq_taken_ranged01, sq_taken_ranged02])
    sleep_until(group_dead([sq_init_taken, sq_taken_melee01, sq_taken_melee02]))
    place_group([sq_taken_sniper01, sq_taken_sniper02])
    place_group([sq_taken_mid_fodder_top])
    sleep_until(group_dead([sq_taken_ranged01, sq_taken_ranged02, sq_taken_sniper01, sq_taken_sniper02]))
    place_group([sq_taken_fodder_top01, sq_taken_fodder_top02])
    place_group([sq_taken_fodder_btm01, sq_taken_fodder_btm02])
    sleep_until(group_dead([sq_taken_fodder_top01, sq_taken_fodder_top02, sq_taken_mid_fodder_top]))
    place_group([sq_taken_mid_fodder_btm01, sq_taken_mid_fodder_btm02])
    sleep_until(group_dead([sq_taken_fodder_btm01, sq_taken_fodder_btm02, sq_taken_mid_fodder_btm01, sq_taken_mid_fodder_btm02]))
    fight([sq_taken_anchor, sq_taken_anchor_tier2, sq_taken_heavy, sq_taken_heavy_tier2])
    taken_done = true

def taken_cleared():
    return taken_done

def raise_coffin():
    # Armed before anything waits on it: nothing else resets this trigger, and a trigger nobody armed is never reported (ours).
    pt_summon_boss.reset()
    soul_coffin_prefab.raise()

def at_coffin():
    return pt_summon_boss.is_triggered()

def begin_boss():
    sc_boss.wake()

# The servitors, shanks and vandals come first, the captains with them, then the Archon.
script sc_boss():
    fight([sq_boss_servitor, sq_boss_shanks_top01, sq_boss_shanks_top02])
    fight([sq_boss_servitor_tier2, sq_boss_shanks_btm01, sq_boss_shanks_btm02])
    fight([sq_boss_invis_vandals_top, sq_boss_invis_vandals_btm01, sq_boss_invis_vandals_btm02])
    fight([sq_boss_captains, sq_boss_captains_tier2])
    place_group([sq_boss])
    wait_fall(sq_boss__ultra_captain)
    soul_coffin_prefab.drop()
    boss_done = true

def boss_dead():
    return boss_done

# The Taken Archon (pf_kill_taken_boss): placed once the party has summoned it
# (pf_summon_taken_boss); the rows have one coffin, so the same volume answers.
def begin_taken_boss():
    sc_taken_boss.wake()

script sc_taken_boss():
    place_group([sq_boss_taken])
    wait_fall(sq_boss_taken__ultra_captain)
    taken_boss_done = true

def taken_boss_dead():
    return taken_boss_done

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_boss.area_passed()

# volume switches as a recording of the original does them
def zones_end():
    t_kv_sphere_top.deactivate()
    t_kv_sphere_mid.deactivate()
    t_kv_sphere_low.deactivate()
    t_kv_sphere_bottom.deactivate()
