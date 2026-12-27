# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_portal_2\venus_portal_2\enc_technogod_portal2.es
#
# The Technogod: the encounter of phase_technogod_objective02 and
# phase_technogod_boss, in the bundle enc_technogod_portal2 (slice set 176). The first
# Fallen, the Vex and their snipers, three ledge squads and a lower one, two
# ledge snipers, two shock-dagger and two shock-shank squads, two skiffs and two drops;
# the Archon's squad (sq_boss, ultra captain member) with a servitor, a tier-two
# servitor, shanks above and below, invisible vandals above and below and two
# captain squads; the soul coffin (soul_coffin_prefab) and its summoning volume
# (pt_summon_boss) and the boss monitor. Authored from the row names; the order, and
# which squads belong to the first objective, are ours. Not written: the skiffs'
# flight (their members and enter and exit paths), the invincible hop-on, the boss
# monitor's use, the filters, the squad groups (the rows list no children), the AI
# objective and the props.

@activity_bundle("enc_technogod_portal2")
venus_portal_2_coffin soul_coffin_prefab
bool fallen_done = false
bool boss_done = false
squad sq_fallen_init
squad sq_vex
squad sq_vex_snipers
squad sq_ledge01
squad sq_ledge02
squad sq_ledge_sniper01
squad sq_ledge03
squad sq_lower01
squad sq_ledge_sniper02
squad sq_shock_daggers01
squad sq_shock_daggers02
squad sq_shock_shanks01
squad sq_shock_shanks02
squad sq_skiff01
squad sq_drop01
squad sq_skiff02
squad sq_drop02
trigger_volume tv_summon_boss
player_trigger pt_summon_boss bind(tv_summon_boss)
squad sq_boss_servitor
squad sq_boss_shanks_top01
squad sq_boss_shanks_top02
squad sq_boss_tier2_servitor
squad sq_boss_shanks_btm01
squad sq_boss_shanks_btm02
squad sq_boss_invis_vandals_top
squad sq_boss_invis_vandals_btm01
squad sq_boss_invis_vandals_btm02
squad sq_boss_tier2_captains01
squad sq_boss_tier2_captains02
squad sq_boss
squad_member sq_boss__ultra_captain
venus_portal_2_squadwait cw_0
venus_portal_2_squadwait cw_1
venus_portal_2_squadwait cw_2
venus_portal_2_squadwait cw_3
venus_portal_2_squadwait cw_4
venus_portal_2_squadwait cw_5
venus_portal_2_squadwait cw_6
venus_portal_2_squadwait cw_7
venus_portal_2_squadwait cw_8
venus_portal_2_squadwait cw_9
venus_portal_2_squadwait cw_10
venus_portal_2_squadwait cw_11
venus_portal_2_squadwait cw_12
venus_portal_2_squadwait cw_13
venus_portal_2_squadwait cw_14
venus_portal_2_squadwait cw_15
venus_portal_2_squadwait cw_16
venus_portal_2_squadwait cw_17
venus_portal_2_squadwait cw_18
venus_portal_2_squadwait cw_19
venus_portal_2_squadwait cw_20
venus_portal_2_squadwait cw_21
venus_portal_2_squadwait cw_22
venus_portal_2_squadwait cw_23
venus_portal_2_squadwait cw_24
venus_portal_2_squadwait cw_25

# The wait on a squad (ours, see venus_portal_2_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
static_array<object, 15> candy_dynamic_objects
encounter_handle bundle_989f44bc  # recorded sequences
def carry_mark(sq):
    if sq == sq_fallen_init:
        cw_0.mark()
    if sq == sq_vex:
        cw_1.mark()
    if sq == sq_vex_snipers:
        cw_2.mark()
    if sq == sq_ledge01:
        cw_3.mark()
    if sq == sq_ledge02:
        cw_4.mark()
    if sq == sq_ledge_sniper01:
        cw_5.mark()
    if sq == sq_ledge03:
        cw_6.mark()
    if sq == sq_lower01:
        cw_7.mark()
    if sq == sq_ledge_sniper02:
        cw_8.mark()
    if sq == sq_shock_daggers01:
        cw_9.mark()
    if sq == sq_shock_daggers02:
        cw_10.mark()
    if sq == sq_shock_shanks01:
        cw_11.mark()
    if sq == sq_shock_shanks02:
        cw_12.mark()
    if sq == sq_drop01:
        cw_13.mark()
    if sq == sq_drop02:
        cw_14.mark()
    if sq == sq_boss_servitor:
        cw_15.mark()
    if sq == sq_boss_shanks_top01:
        cw_16.mark()
    if sq == sq_boss_shanks_top02:
        cw_17.mark()
    if sq == sq_boss_tier2_servitor:
        cw_18.mark()
    if sq == sq_boss_shanks_btm01:
        cw_19.mark()
    if sq == sq_boss_shanks_btm02:
        cw_20.mark()
    if sq == sq_boss_invis_vandals_top:
        cw_21.mark()
    if sq == sq_boss_invis_vandals_btm01:
        cw_22.mark()
    if sq == sq_boss_invis_vandals_btm02:
        cw_23.mark()
    if sq == sq_boss_tier2_captains01:
        cw_24.mark()
    if sq == sq_boss_tier2_captains02:
        cw_25.mark()
    pass

def squad_gone(sq):
    if sq == sq_fallen_init:
        return cw_0.gone(sq_fallen_init, "sq_fallen_init", false, "")
    if sq == sq_vex:
        return cw_1.gone(sq_vex, "sq_vex", false, "")
    if sq == sq_vex_snipers:
        return cw_2.gone(sq_vex_snipers, "sq_vex_snipers", false, "")
    if sq == sq_ledge01:
        return cw_3.gone(sq_ledge01, "sq_ledge01", false, "")
    if sq == sq_ledge02:
        return cw_4.gone(sq_ledge02, "sq_ledge02", false, "")
    if sq == sq_ledge_sniper01:
        return cw_5.gone(sq_ledge_sniper01, "sq_ledge_sniper01", false, "")
    if sq == sq_ledge03:
        return cw_6.gone(sq_ledge03, "sq_ledge03", false, "")
    if sq == sq_lower01:
        return cw_7.gone(sq_lower01, "sq_lower01", false, "")
    if sq == sq_ledge_sniper02:
        return cw_8.gone(sq_ledge_sniper02, "sq_ledge_sniper02", false, "")
    if sq == sq_shock_daggers01:
        return cw_9.gone(sq_shock_daggers01, "sq_shock_daggers01", false, "")
    if sq == sq_shock_daggers02:
        return cw_10.gone(sq_shock_daggers02, "sq_shock_daggers02", false, "")
    if sq == sq_shock_shanks01:
        return cw_11.gone(sq_shock_shanks01, "sq_shock_shanks01", false, "")
    if sq == sq_shock_shanks02:
        return cw_12.gone(sq_shock_shanks02, "sq_shock_shanks02", false, "")
    if sq == sq_drop01:
        return cw_13.gone(sq_drop01, "sq_drop01", false, "")
    if sq == sq_drop02:
        return cw_14.gone(sq_drop02, "sq_drop02", false, "")
    if sq == sq_boss_servitor:
        return cw_15.gone(sq_boss_servitor, "sq_boss_servitor", false, "")
    if sq == sq_boss_shanks_top01:
        return cw_16.gone(sq_boss_shanks_top01, "sq_boss_shanks_top01", false, "")
    if sq == sq_boss_shanks_top02:
        return cw_17.gone(sq_boss_shanks_top02, "sq_boss_shanks_top02", false, "")
    if sq == sq_boss_tier2_servitor:
        return cw_18.gone(sq_boss_tier2_servitor, "sq_boss_tier2_servitor", false, "")
    if sq == sq_boss_shanks_btm01:
        return cw_19.gone(sq_boss_shanks_btm01, "sq_boss_shanks_btm01", false, "")
    if sq == sq_boss_shanks_btm02:
        return cw_20.gone(sq_boss_shanks_btm02, "sq_boss_shanks_btm02", false, "")
    if sq == sq_boss_invis_vandals_top:
        return cw_21.gone(sq_boss_invis_vandals_top, "sq_boss_invis_vandals_top", false, "")
    if sq == sq_boss_invis_vandals_btm01:
        return cw_22.gone(sq_boss_invis_vandals_btm01, "sq_boss_invis_vandals_btm01", false, "")
    if sq == sq_boss_invis_vandals_btm02:
        return cw_23.gone(sq_boss_invis_vandals_btm02, "sq_boss_invis_vandals_btm02", false, "")
    if sq == sq_boss_tier2_captains01:
        return cw_24.gone(sq_boss_tier2_captains01, "sq_boss_tier2_captains01", false, "")
    if sq == sq_boss_tier2_captains02:
        return cw_25.gone(sq_boss_tier2_captains02, "sq_boss_tier2_captains02", false, "")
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
    if sq == sq_boss_servitor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_shanks_top01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_shanks_top02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_tier2_servitor:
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
    if sq == sq_vex_snipers:
        return cw_2.still_for()
    if sq == sq_ledge01:
        return cw_3.still_for()
    if sq == sq_ledge02:
        return cw_4.still_for()
    if sq == sq_ledge_sniper01:
        return cw_5.still_for()
    if sq == sq_ledge03:
        return cw_6.still_for()
    if sq == sq_lower01:
        return cw_7.still_for()
    if sq == sq_ledge_sniper02:
        return cw_8.still_for()
    if sq == sq_shock_daggers01:
        return cw_9.still_for()
    if sq == sq_shock_daggers02:
        return cw_10.still_for()
    if sq == sq_shock_shanks01:
        return cw_11.still_for()
    if sq == sq_shock_shanks02:
        return cw_12.still_for()
    if sq == sq_drop01:
        return cw_13.still_for()
    if sq == sq_drop02:
        return cw_14.still_for()
    if sq == sq_boss_servitor:
        return cw_15.still_for()
    if sq == sq_boss_shanks_top01:
        return cw_16.still_for()
    if sq == sq_boss_shanks_top02:
        return cw_17.still_for()
    if sq == sq_boss_tier2_servitor:
        return cw_18.still_for()
    if sq == sq_boss_shanks_btm01:
        return cw_19.still_for()
    if sq == sq_boss_shanks_btm02:
        return cw_20.still_for()
    if sq == sq_boss_invis_vandals_top:
        return cw_21.still_for()
    if sq == sq_boss_invis_vandals_btm01:
        return cw_22.still_for()
    if sq == sq_boss_invis_vandals_btm02:
        return cw_23.still_for()
    if sq == sq_boss_tier2_captains01:
        return cw_24.still_for()
    if sq == sq_boss_tier2_captains02:
        return cw_25.still_for()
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
        held = cw_2.observe(sq_vex_snipers, "sq_vex_snipers", false, "") or held
        held = cw_3.observe(sq_ledge01, "sq_ledge01", false, "") or held
        held = cw_4.observe(sq_ledge02, "sq_ledge02", false, "") or held
        held = cw_5.observe(sq_ledge_sniper01, "sq_ledge_sniper01", false, "") or held
        held = cw_6.observe(sq_ledge03, "sq_ledge03", false, "") or held
        held = cw_7.observe(sq_lower01, "sq_lower01", false, "") or held
        held = cw_8.observe(sq_ledge_sniper02, "sq_ledge_sniper02", false, "") or held
        held = cw_9.observe(sq_shock_daggers01, "sq_shock_daggers01", false, "") or held
        held = cw_10.observe(sq_shock_daggers02, "sq_shock_daggers02", false, "") or held
        held = cw_11.observe(sq_shock_shanks01, "sq_shock_shanks01", false, "") or held
        held = cw_12.observe(sq_shock_shanks02, "sq_shock_shanks02", false, "") or held
        held = cw_13.observe(sq_drop01, "sq_drop01", false, "") or held
        held = cw_14.observe(sq_drop02, "sq_drop02", false, "") or held
        held = cw_15.observe(sq_boss_servitor, "sq_boss_servitor", false, "") or held
        held = cw_16.observe(sq_boss_shanks_top01, "sq_boss_shanks_top01", false, "") or held
        held = cw_17.observe(sq_boss_shanks_top02, "sq_boss_shanks_top02", false, "") or held
        held = cw_18.observe(sq_boss_tier2_servitor, "sq_boss_tier2_servitor", false, "") or held
        held = cw_19.observe(sq_boss_shanks_btm01, "sq_boss_shanks_btm01", false, "") or held
        held = cw_20.observe(sq_boss_shanks_btm02, "sq_boss_shanks_btm02", false, "") or held
        held = cw_21.observe(sq_boss_invis_vandals_top, "sq_boss_invis_vandals_top", false, "") or held
        held = cw_22.observe(sq_boss_invis_vandals_btm01, "sq_boss_invis_vandals_btm01", false, "") or held
        held = cw_23.observe(sq_boss_invis_vandals_btm02, "sq_boss_invis_vandals_btm02", false, "") or held
        held = cw_24.observe(sq_boss_tier2_captains01, "sq_boss_tier2_captains01", false, "") or held
        held = cw_25.observe(sq_boss_tier2_captains02, "sq_boss_tier2_captains02", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("venus_portal_2: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending():
            if idle_after([sq_fallen_init, sq_vex, sq_vex_snipers, sq_ledge01, sq_ledge02, sq_ledge_sniper01, sq_ledge03, sq_lower01, sq_ledge_sniper02, sq_shock_daggers01, sq_shock_daggers02, sq_shock_shanks01, sq_shock_shanks02, sq_drop01, sq_drop02, sq_boss_servitor, sq_boss_shanks_top01, sq_boss_shanks_top02, sq_boss_tier2_servitor, sq_boss_shanks_btm01, sq_boss_shanks_btm02, sq_boss_invis_vandals_top, sq_boss_invis_vandals_btm01, sq_boss_invis_vandals_btm02, sq_boss_tier2_captains01, sq_boss_tier2_captains02], []) > 0:
                cw_0.give_up("sq_fallen_init", sq_fallen_init, false)
                cw_1.give_up("sq_vex", sq_vex, false)
                cw_2.give_up("sq_vex_snipers", sq_vex_snipers, false)
                cw_3.give_up("sq_ledge01", sq_ledge01, false)
                cw_4.give_up("sq_ledge02", sq_ledge02, false)
                cw_5.give_up("sq_ledge_sniper01", sq_ledge_sniper01, false)
                cw_6.give_up("sq_ledge03", sq_ledge03, false)
                cw_7.give_up("sq_lower01", sq_lower01, false)
                cw_8.give_up("sq_ledge_sniper02", sq_ledge_sniper02, false)
                cw_9.give_up("sq_shock_daggers01", sq_shock_daggers01, true)
                cw_10.give_up("sq_shock_daggers02", sq_shock_daggers02, true)
                cw_11.give_up("sq_shock_shanks01", sq_shock_shanks01, true)
                cw_12.give_up("sq_shock_shanks02", sq_shock_shanks02, true)
                cw_13.give_up("sq_drop01", sq_drop01, false)
                cw_14.give_up("sq_drop02", sq_drop02, false)
                cw_15.give_up("sq_boss_servitor", sq_boss_servitor, true)
                cw_16.give_up("sq_boss_shanks_top01", sq_boss_shanks_top01, true)
                cw_17.give_up("sq_boss_shanks_top02", sq_boss_shanks_top02, true)
                cw_18.give_up("sq_boss_tier2_servitor", sq_boss_tier2_servitor, true)
                cw_19.give_up("sq_boss_shanks_btm01", sq_boss_shanks_btm01, true)
                cw_20.give_up("sq_boss_shanks_btm02", sq_boss_shanks_btm02, true)
                cw_21.give_up("sq_boss_invis_vandals_top", sq_boss_invis_vandals_top, true)
                cw_22.give_up("sq_boss_invis_vandals_btm01", sq_boss_invis_vandals_btm01, true)
                cw_23.give_up("sq_boss_invis_vandals_btm02", sq_boss_invis_vandals_btm02, true)
                cw_24.give_up("sq_boss_tier2_captains01", sq_boss_tier2_captains01, false)
                cw_25.give_up("sq_boss_tier2_captains02", sq_boss_tier2_captains02, false)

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
    fight([sq_fallen_init, sq_vex, sq_vex_snipers])
    place_group([sq_ledge01, sq_ledge02, sq_ledge_sniper01])
    place_group([sq_ledge03, sq_ledge_sniper02])
    sleep_until(group_dead([sq_ledge01, sq_ledge02, sq_ledge_sniper01]))
    place_group([sq_lower01])
    sleep_until(group_dead([sq_ledge03, sq_lower01, sq_ledge_sniper02]))
    place_group([sq_shock_daggers01, sq_shock_daggers02])
    place_group([sq_shock_shanks02])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([sq_shock_shanks01])
    sleep_until(group_dead([sq_shock_daggers01, sq_shock_daggers02]))
    sleep_until(group_dead([sq_shock_shanks01, sq_shock_shanks02]))
    place_group([sq_skiff01])  # ours: a transport squad is placed, not waited on (it may never die or be reported; same rule as carry.mjs transportTest)
    place_group([sq_drop01])
    place_group([sq_drop02])
    sleep_until(group_dead([sq_drop01]))
    sleep_until(group_dead([sq_drop02]))
    fallen_done = true

def fallen_cleared():
    return fallen_done

def raise_coffin():
    # Armed before anything waits on it: nothing else resets this trigger, and a trigger nobody armed is never reported (ours).
    pt_summon_boss.reset()
    soul_coffin_prefab.raise()

def at_coffin():
    return pt_summon_boss.is_triggered()

def begin_boss():
    sc_boss.wake()

# The Archon appears at the coffin release and fights beside his support waves, as in gameplay videos of the original.
# His death ends the fight, whatever is left of the waves; no new wave comes after it.
script sc_boss():
    place_group([sq_boss])
    sc_boss_waves.wake()
    wait_fall(sq_boss__ultra_captain)
    sc_boss_waves.kill()
    soul_coffin_prefab.drop()
    boss_done = true

script sc_boss_waves():
    place_group([sq_boss_servitor, sq_boss_shanks_top01, sq_boss_shanks_top02])
    place_group([sq_boss_shanks_btm01, sq_boss_shanks_btm02])
    sleep_until(group_dead([sq_boss_servitor, sq_boss_shanks_top01, sq_boss_shanks_top02]))
    place_group([sq_boss_tier2_servitor])
    sleep_until(group_dead([sq_boss_tier2_servitor, sq_boss_shanks_btm01, sq_boss_shanks_btm02]))
    fight([sq_boss_invis_vandals_top, sq_boss_invis_vandals_btm01, sq_boss_invis_vandals_btm02])
    fight([sq_boss_tier2_captains01, sq_boss_tier2_captains02])

def boss_dead():
    return boss_done

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_fallen_init.area_passed()

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    candy_dynamic_objects[0].create()
    candy_dynamic_objects[10].create()
    candy_dynamic_objects[11].create()
    candy_dynamic_objects[12].create()
    candy_dynamic_objects[13].create()
    candy_dynamic_objects[14].create()
    candy_dynamic_objects[1].create()
    candy_dynamic_objects[2].create()
    candy_dynamic_objects[3].create()
    candy_dynamic_objects[4].create()
    candy_dynamic_objects[5].create()
    candy_dynamic_objects[6].create()
    candy_dynamic_objects[7].create()
    candy_dynamic_objects[8].create()
    candy_dynamic_objects[9].create()

@startup()
script sc_area():
    make_area()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(sq_boss__ultra_captain.was_reported_alive())
    bundle_989f44bc.md_vns02_040_30.cue_start()
# end of recorded sequences
