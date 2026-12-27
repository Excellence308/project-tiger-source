# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mars_portal_3\mars_portal_3\enc_uppergarden_portal3.es
#
# The upper garden: the encounter of phase_uppergarden and phase_upper_uppergarden. The climb's
# squads, the upper waves (the first at once, then one at each trigger volume b to f, or after 30
# s) and the cyclops with its adds. Order, grouping and limits are stand-ins.

@activity_bundle("enc_uppergarden_portal3")
bool climb_done = false
bool waves_done = false
bool cyclops_done = false
trigger_volume tv_stair
player_trigger pt_stair bind(tv_stair)
trigger_volume tv_upper_stair
player_trigger pt_upper_stair bind(tv_upper_stair)
trigger_volume tv_trigger_b
player_trigger pt_trigger_b bind(tv_trigger_b)
trigger_volume tv_trigger_c
player_trigger pt_trigger_c bind(tv_trigger_c)
trigger_volume tv_trigger_d
player_trigger pt_trigger_d bind(tv_trigger_d)
trigger_volume tv_trigger_e
player_trigger pt_trigger_e bind(tv_trigger_e)
trigger_volume tv_trigger_f
player_trigger pt_trigger_f bind(tv_trigger_f)
squad_member sq_turret__cyclops
squad sq_hypo
squad sq_ledge
squad sq_pit
squad sq_annex
squad sq_stair_a
squad sq_stair_b
squad sq_stair_c
squad sq_stair_d
objective obj_uppergarden_portal3
squad sq_bottom
squad sq_bottom_1
squad sq_harpy1
squad sq_stair_upper
squad sq_turret_minions
squad sq_turret
object o_door_lowergarden
object o_door_hypogeum
object o_door_x1
object o_door_x2
object o_door_y1
object o_door_y2
mars_portal_3_wave vexcloud_upper_a1
mars_portal_3_wave vexcloud_upper_a2
mars_portal_3_wave vexcloud_upper_a3
mars_portal_3_wave vexcloud_upper_b1
mars_portal_3_wave vexcloud_upper_b2
mars_portal_3_wave vexcloud_upper_b3
mars_portal_3_wave vexcloud_upper_c1
mars_portal_3_wave vexcloud_upper_c2
mars_portal_3_wave vexcloud_upper_d1
mars_portal_3_wave vexcloud_upper_d2
mars_portal_3_wave vexcloud_upper_e1
mars_portal_3_wave vexcloud_upper_e2
mars_portal_3_wave vexcloud_upper_e3
mars_portal_3_wave vexcloud_upper_f1
mars_portal_3_wave vexcloud_upper_f2
mars_portal_3_wave vexcloud_upper_f3
mars_portal_3_wave vexcloud_adds_2a
mars_portal_3_wave vexcloud_adds_2b
mars_portal_3_wave vexcloud_adds_2c
mars_portal_3_wave vexcloud_adds_3a
mars_portal_3_wave vexcloud_adds_3b
mars_portal_3_squadwait cw_0
mars_portal_3_squadwait cw_1
mars_portal_3_squadwait cw_2
mars_portal_3_squadwait cw_3
mars_portal_3_squadwait cw_4
mars_portal_3_squadwait cw_5
mars_portal_3_squadwait cw_6
mars_portal_3_squadwait cw_7
mars_portal_3_squadwait cw_8
mars_portal_3_squadwait cw_9
mars_portal_3_squadwait cw_10
mars_portal_3_squadwait cw_11
mars_portal_3_squadwait cw_12
mars_portal_3_squadwait cw_13
mars_portal_3_squadwait cw_14
mars_portal_3_squadwait cw_15
mars_portal_3_squadwait cw_16
mars_portal_3_squadwait cw_17
mars_portal_3_squadwait cw_18
mars_portal_3_squadwait cw_19
mars_portal_3_squadwait cw_20
mars_portal_3_squadwait cw_21
mars_portal_3_squadwait cw_22
mars_portal_3_squadwait cw_23
mars_portal_3_squadwait cw_24
mars_portal_3_squadwait cw_25
mars_portal_3_squadwait cw_26
mars_portal_3_squadwait cw_27
mars_portal_3_squadwait cw_28

def arm_squad(sq):
    sq.set_objective(obj_uppergarden_portal3)

# The wait on a squad (ours, see mars_portal_3_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_hypo:
        cw_0.mark()
    if sq == sq_ledge:
        cw_1.mark()
    if sq == sq_pit:
        cw_2.mark()
    if sq == sq_annex:
        cw_3.mark()
    if sq == sq_stair_a:
        cw_4.mark()
    if sq == sq_stair_b:
        cw_5.mark()
    if sq == sq_stair_c:
        cw_6.mark()
    if sq == sq_stair_d:
        cw_7.mark()
    if sq == sq_bottom:
        cw_8.mark()
    if sq == sq_bottom_1:
        cw_9.mark()
    if sq == sq_harpy1:
        cw_10.mark()
    if sq == sq_stair_upper:
        cw_11.mark()
    if sq == vexcloud_upper_a1._squad[0]:
        cw_12.mark()
    if sq == vexcloud_upper_a2._squad[0]:
        cw_13.mark()
    if sq == vexcloud_upper_a3._squad[0]:
        cw_14.mark()
    if sq == vexcloud_upper_b1._squad[0]:
        cw_15.mark()
    if sq == vexcloud_upper_b2._squad[0]:
        cw_16.mark()
    if sq == vexcloud_upper_b3._squad[0]:
        cw_17.mark()
    if sq == vexcloud_upper_c1._squad[0]:
        cw_18.mark()
    if sq == vexcloud_upper_c2._squad[0]:
        cw_19.mark()
    if sq == vexcloud_upper_d1._squad[0]:
        cw_20.mark()
    if sq == vexcloud_upper_d2._squad[0]:
        cw_21.mark()
    if sq == vexcloud_upper_e1._squad[0]:
        cw_22.mark()
    if sq == vexcloud_upper_e2._squad[0]:
        cw_23.mark()
    if sq == vexcloud_upper_e3._squad[0]:
        cw_24.mark()
    if sq == vexcloud_upper_f1._squad[0]:
        cw_25.mark()
    if sq == vexcloud_upper_f2._squad[0]:
        cw_26.mark()
    if sq == vexcloud_upper_f3._squad[0]:
        cw_27.mark()
    if sq == sq_turret_minions:
        cw_28.mark()
    pass

def squad_gone(sq):
    if sq == sq_hypo:
        return cw_0.gone(sq_hypo, "sq_hypo", false, "")
    if sq == sq_ledge:
        return cw_1.gone(sq_ledge, "sq_ledge", false, "")
    if sq == sq_pit:
        return cw_2.gone(sq_pit, "sq_pit", false, "")
    if sq == sq_annex:
        return cw_3.gone(sq_annex, "sq_annex", false, "")
    if sq == sq_stair_a:
        return cw_4.gone(sq_stair_a, "sq_stair_a", false, "")
    if sq == sq_stair_b:
        return cw_5.gone(sq_stair_b, "sq_stair_b", false, "")
    if sq == sq_stair_c:
        return cw_6.gone(sq_stair_c, "sq_stair_c", false, "")
    if sq == sq_stair_d:
        return cw_7.gone(sq_stair_d, "sq_stair_d", false, "")
    if sq == sq_bottom:
        return cw_8.gone(sq_bottom, "sq_bottom", false, "")
    if sq == sq_bottom_1:
        return cw_9.gone(sq_bottom_1, "sq_bottom_1", false, "")
    if sq == sq_harpy1:
        return cw_10.gone(sq_harpy1, "sq_harpy1", false, "")
    if sq == sq_stair_upper:
        return cw_11.gone(sq_stair_upper, "sq_stair_upper", false, "")
    if sq == vexcloud_upper_a1._squad[0]:
        return cw_12.gone(vexcloud_upper_a1._squad[0], "vexcloud_upper_a1._squad[0]", false, "")
    if sq == vexcloud_upper_a2._squad[0]:
        return cw_13.gone(vexcloud_upper_a2._squad[0], "vexcloud_upper_a2._squad[0]", false, "")
    if sq == vexcloud_upper_a3._squad[0]:
        return cw_14.gone(vexcloud_upper_a3._squad[0], "vexcloud_upper_a3._squad[0]", false, "")
    if sq == vexcloud_upper_b1._squad[0]:
        return cw_15.gone(vexcloud_upper_b1._squad[0], "vexcloud_upper_b1._squad[0]", false, "")
    if sq == vexcloud_upper_b2._squad[0]:
        return cw_16.gone(vexcloud_upper_b2._squad[0], "vexcloud_upper_b2._squad[0]", false, "")
    if sq == vexcloud_upper_b3._squad[0]:
        return cw_17.gone(vexcloud_upper_b3._squad[0], "vexcloud_upper_b3._squad[0]", false, "")
    if sq == vexcloud_upper_c1._squad[0]:
        return cw_18.gone(vexcloud_upper_c1._squad[0], "vexcloud_upper_c1._squad[0]", false, "")
    if sq == vexcloud_upper_c2._squad[0]:
        return cw_19.gone(vexcloud_upper_c2._squad[0], "vexcloud_upper_c2._squad[0]", false, "")
    if sq == vexcloud_upper_d1._squad[0]:
        return cw_20.gone(vexcloud_upper_d1._squad[0], "vexcloud_upper_d1._squad[0]", false, "")
    if sq == vexcloud_upper_d2._squad[0]:
        return cw_21.gone(vexcloud_upper_d2._squad[0], "vexcloud_upper_d2._squad[0]", false, "")
    if sq == vexcloud_upper_e1._squad[0]:
        return cw_22.gone(vexcloud_upper_e1._squad[0], "vexcloud_upper_e1._squad[0]", false, "")
    if sq == vexcloud_upper_e2._squad[0]:
        return cw_23.gone(vexcloud_upper_e2._squad[0], "vexcloud_upper_e2._squad[0]", false, "")
    if sq == vexcloud_upper_e3._squad[0]:
        return cw_24.gone(vexcloud_upper_e3._squad[0], "vexcloud_upper_e3._squad[0]", false, "")
    if sq == vexcloud_upper_f1._squad[0]:
        return cw_25.gone(vexcloud_upper_f1._squad[0], "vexcloud_upper_f1._squad[0]", false, "")
    if sq == vexcloud_upper_f2._squad[0]:
        return cw_26.gone(vexcloud_upper_f2._squad[0], "vexcloud_upper_f2._squad[0]", false, "")
    if sq == vexcloud_upper_f3._squad[0]:
        return cw_27.gone(vexcloud_upper_f3._squad[0], "vexcloud_upper_f3._squad[0]", false, "")
    if sq == sq_turret_minions:
        return cw_28.gone(sq_turret_minions, "sq_turret_minions", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_hypo, "sq_hypo", false, "") or held
        held = cw_1.observe(sq_ledge, "sq_ledge", false, "") or held
        held = cw_2.observe(sq_pit, "sq_pit", false, "") or held
        held = cw_3.observe(sq_annex, "sq_annex", false, "") or held
        held = cw_4.observe(sq_stair_a, "sq_stair_a", false, "") or held
        held = cw_5.observe(sq_stair_b, "sq_stair_b", false, "") or held
        held = cw_6.observe(sq_stair_c, "sq_stair_c", false, "") or held
        held = cw_7.observe(sq_stair_d, "sq_stair_d", false, "") or held
        held = cw_8.observe(sq_bottom, "sq_bottom", false, "") or held
        held = cw_9.observe(sq_bottom_1, "sq_bottom_1", false, "") or held
        held = cw_10.observe(sq_harpy1, "sq_harpy1", false, "") or held
        held = cw_11.observe(sq_stair_upper, "sq_stair_upper", false, "") or held
        held = cw_12.observe(vexcloud_upper_a1._squad[0], "vexcloud_upper_a1._squad[0]", false, "") or held
        held = cw_13.observe(vexcloud_upper_a2._squad[0], "vexcloud_upper_a2._squad[0]", false, "") or held
        held = cw_14.observe(vexcloud_upper_a3._squad[0], "vexcloud_upper_a3._squad[0]", false, "") or held
        held = cw_15.observe(vexcloud_upper_b1._squad[0], "vexcloud_upper_b1._squad[0]", false, "") or held
        held = cw_16.observe(vexcloud_upper_b2._squad[0], "vexcloud_upper_b2._squad[0]", false, "") or held
        held = cw_17.observe(vexcloud_upper_b3._squad[0], "vexcloud_upper_b3._squad[0]", false, "") or held
        held = cw_18.observe(vexcloud_upper_c1._squad[0], "vexcloud_upper_c1._squad[0]", false, "") or held
        held = cw_19.observe(vexcloud_upper_c2._squad[0], "vexcloud_upper_c2._squad[0]", false, "") or held
        held = cw_20.observe(vexcloud_upper_d1._squad[0], "vexcloud_upper_d1._squad[0]", false, "") or held
        held = cw_21.observe(vexcloud_upper_d2._squad[0], "vexcloud_upper_d2._squad[0]", false, "") or held
        held = cw_22.observe(vexcloud_upper_e1._squad[0], "vexcloud_upper_e1._squad[0]", false, "") or held
        held = cw_23.observe(vexcloud_upper_e2._squad[0], "vexcloud_upper_e2._squad[0]", false, "") or held
        held = cw_24.observe(vexcloud_upper_e3._squad[0], "vexcloud_upper_e3._squad[0]", false, "") or held
        held = cw_25.observe(vexcloud_upper_f1._squad[0], "vexcloud_upper_f1._squad[0]", false, "") or held
        held = cw_26.observe(vexcloud_upper_f2._squad[0], "vexcloud_upper_f2._squad[0]", false, "") or held
        held = cw_27.observe(vexcloud_upper_f3._squad[0], "vexcloud_upper_f3._squad[0]", false, "") or held
        held = cw_28.observe(sq_turret_minions, "sq_turret_minions", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mars_portal_3: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending():
            if idle_after([sq_hypo, sq_ledge, sq_pit, sq_annex, sq_stair_a, sq_stair_b, sq_stair_c, sq_stair_d, sq_bottom, sq_bottom_1, sq_harpy1, sq_stair_upper, vexcloud_upper_a1._squad[0], vexcloud_upper_a2._squad[0], vexcloud_upper_a3._squad[0], vexcloud_upper_b1._squad[0], vexcloud_upper_b2._squad[0], vexcloud_upper_b3._squad[0], vexcloud_upper_c1._squad[0], vexcloud_upper_c2._squad[0], vexcloud_upper_d1._squad[0], vexcloud_upper_d2._squad[0], vexcloud_upper_e1._squad[0], vexcloud_upper_e2._squad[0], vexcloud_upper_e3._squad[0], vexcloud_upper_f1._squad[0], vexcloud_upper_f2._squad[0], vexcloud_upper_f3._squad[0], sq_turret_minions], []) > 0:
                cw_0.give_up("sq_hypo", sq_hypo, true)
                cw_1.give_up("sq_ledge", sq_ledge, true)
                cw_2.give_up("sq_pit", sq_pit, true)
                cw_3.give_up("sq_annex", sq_annex, true)
                cw_4.give_up("sq_stair_a", sq_stair_a, true)
                cw_5.give_up("sq_stair_b", sq_stair_b, true)
                cw_6.give_up("sq_stair_c", sq_stair_c, true)
                cw_7.give_up("sq_stair_d", sq_stair_d, true)
                cw_8.give_up("sq_bottom", sq_bottom, false)
                cw_9.give_up("sq_bottom_1", sq_bottom_1, true)
                cw_10.give_up("sq_harpy1", sq_harpy1, true)
                cw_11.give_up("sq_stair_upper", sq_stair_upper, true)
                cw_12.give_up("vexcloud_upper_a1._squad[0]", vexcloud_upper_a1._squad[0], false)
                cw_13.give_up("vexcloud_upper_a2._squad[0]", vexcloud_upper_a2._squad[0], false)
                cw_14.give_up("vexcloud_upper_a3._squad[0]", vexcloud_upper_a3._squad[0], false)
                cw_15.give_up("vexcloud_upper_b1._squad[0]", vexcloud_upper_b1._squad[0], false)
                cw_16.give_up("vexcloud_upper_b2._squad[0]", vexcloud_upper_b2._squad[0], false)
                cw_17.give_up("vexcloud_upper_b3._squad[0]", vexcloud_upper_b3._squad[0], true)
                cw_18.give_up("vexcloud_upper_c1._squad[0]", vexcloud_upper_c1._squad[0], true)
                cw_19.give_up("vexcloud_upper_c2._squad[0]", vexcloud_upper_c2._squad[0], false)
                cw_20.give_up("vexcloud_upper_d1._squad[0]", vexcloud_upper_d1._squad[0], true)
                cw_21.give_up("vexcloud_upper_d2._squad[0]", vexcloud_upper_d2._squad[0], true)
                cw_22.give_up("vexcloud_upper_e1._squad[0]", vexcloud_upper_e1._squad[0], false)
                cw_23.give_up("vexcloud_upper_e2._squad[0]", vexcloud_upper_e2._squad[0], false)
                cw_24.give_up("vexcloud_upper_e3._squad[0]", vexcloud_upper_e3._squad[0], true)
                cw_25.give_up("vexcloud_upper_f1._squad[0]", vexcloud_upper_f1._squad[0], false)
                cw_26.give_up("vexcloud_upper_f2._squad[0]", vexcloud_upper_f2._squad[0], true)
                cw_27.give_up("vexcloud_upper_f3._squad[0]", vexcloud_upper_f3._squad[0], false)
                cw_28.give_up("sq_turret_minions", sq_turret_minions, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_hypo:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ledge:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_pit:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_annex:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_stair_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_stair_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_stair_c:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_stair_d:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bottom_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_harpy1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_stair_upper:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vexcloud_upper_b3._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vexcloud_upper_c1._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vexcloud_upper_d1._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vexcloud_upper_d2._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vexcloud_upper_e3._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vexcloud_upper_f2._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_turret_minions:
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
    if sq == sq_hypo:
        return cw_0.still_for()
    if sq == sq_ledge:
        return cw_1.still_for()
    if sq == sq_pit:
        return cw_2.still_for()
    if sq == sq_annex:
        return cw_3.still_for()
    if sq == sq_stair_a:
        return cw_4.still_for()
    if sq == sq_stair_b:
        return cw_5.still_for()
    if sq == sq_stair_c:
        return cw_6.still_for()
    if sq == sq_stair_d:
        return cw_7.still_for()
    if sq == sq_bottom:
        return cw_8.still_for()
    if sq == sq_bottom_1:
        return cw_9.still_for()
    if sq == sq_harpy1:
        return cw_10.still_for()
    if sq == sq_stair_upper:
        return cw_11.still_for()
    if sq == vexcloud_upper_a1._squad[0]:
        return cw_12.still_for()
    if sq == vexcloud_upper_a2._squad[0]:
        return cw_13.still_for()
    if sq == vexcloud_upper_a3._squad[0]:
        return cw_14.still_for()
    if sq == vexcloud_upper_b1._squad[0]:
        return cw_15.still_for()
    if sq == vexcloud_upper_b2._squad[0]:
        return cw_16.still_for()
    if sq == vexcloud_upper_b3._squad[0]:
        return cw_17.still_for()
    if sq == vexcloud_upper_c1._squad[0]:
        return cw_18.still_for()
    if sq == vexcloud_upper_c2._squad[0]:
        return cw_19.still_for()
    if sq == vexcloud_upper_d1._squad[0]:
        return cw_20.still_for()
    if sq == vexcloud_upper_d2._squad[0]:
        return cw_21.still_for()
    if sq == vexcloud_upper_e1._squad[0]:
        return cw_22.still_for()
    if sq == vexcloud_upper_e2._squad[0]:
        return cw_23.still_for()
    if sq == vexcloud_upper_e3._squad[0]:
        return cw_24.still_for()
    if sq == vexcloud_upper_f1._squad[0]:
        return cw_25.still_for()
    if sq == vexcloud_upper_f2._squad[0]:
        return cw_26.still_for()
    if sq == vexcloud_upper_f3._squad[0]:
        return cw_27.still_for()
    if sq == sq_turret_minions:
        return cw_28.still_for()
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

def fight_idle(squads, groups):
    if lone_up(squads, groups):
        return false
    after = idle_after(squads, groups)
    if after == 180:
        print("mars_portal_3: nothing changed in this fight for 180 s, going on")
    if after == 240:
        print("mars_portal_3: nothing changed in this fight for 240 s with one body left, going on")
    return after > 0

def squads_spent(squads, groups):
    if squads_dead(squads, groups):
        return true
    return fight_idle(squads, groups)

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

# stand-in (ours): opened when the area's objective starts; the trigger is not in the rows
def open_doors():
    o_door_lowergarden.set_device_position(1)
    o_door_hypogeum.set_device_position(1)
    o_door_x1.create()
    o_door_x2.create()
    o_door_y1.create()
    o_door_y2.create()

def wave(squads):
    for sq in squads:
        carry_mark(sq)
        sq.place()
    sleep(8)
    sleep_until_timeout(group_dead(squads), 90)  # pacing, ours: it only brings the next wave

def begin_climb():
    sc_climb.wake()

script sc_climb():
    pt_stair.reset()
    sleep_until_timeout(pt_stair.is_triggered(), 60)  # open value: ours
    place_squads([sq_stair_a, sq_stair_b, sq_stair_c, sq_stair_d], [])
    arm_squad(sq_hypo)
    sq_hypo.set_task("0xC47DE2B3")  # ours (name match)
    carry_mark(sq_hypo)
    sq_hypo.place()
    arm_squad(sq_ledge)
    sq_ledge.set_task("0x83B112A0")  # ours (name match)
    carry_mark(sq_ledge)
    sq_ledge.place()
    arm_squad(sq_pit)
    sq_pit.set_task("0x42775CC8")  # ours (name match)
    carry_mark(sq_pit)
    sq_pit.place()
    arm_squad(sq_annex)
    sq_annex.set_task("0x5CD5B2D1")  # ours (name match)
    carry_mark(sq_annex)
    sq_annex.place()
    sleep_until(squads_dead([sq_hypo, sq_ledge, sq_pit, sq_annex, sq_stair_a, sq_stair_b, sq_stair_c, sq_stair_d], []))
    pt_upper_stair.reset()
    sleep_until_timeout(pt_upper_stair.is_triggered(), 60)  # open value: ours
    place_squads([sq_harpy1, sq_stair_upper], [])
    arm_squad(sq_bottom)
    sq_bottom.set_task("0xE864BA60")  # ours (name match)
    carry_mark(sq_bottom)
    sq_bottom.place()
    arm_squad(sq_bottom_1)
    sq_bottom_1.set_task("0x65E2C6DC")  # ours (name match)
    carry_mark(sq_bottom_1)
    sq_bottom_1.place()
    sleep_until(squads_dead([sq_bottom, sq_bottom_1, sq_harpy1, sq_stair_upper], []))
    climb_done = true

def climb_cleared():
    return climb_done

def begin_waves():
    sc_waves.wake()

script sc_waves():
    vexcloud_upper_a1.arm()
    vexcloud_upper_a2.arm()
    vexcloud_upper_a3.arm()
    wave([vexcloud_upper_a1._squad[0], vexcloud_upper_a2._squad[0], vexcloud_upper_a3._squad[0]])
    pt_trigger_b.reset()
    sleep_until_timeout(pt_trigger_b.is_triggered(), 30)  # open value: ours
    vexcloud_upper_b1.arm()
    vexcloud_upper_b2.arm()
    vexcloud_upper_b3.arm()
    wave([vexcloud_upper_b1._squad[0], vexcloud_upper_b2._squad[0], vexcloud_upper_b3._squad[0]])
    pt_trigger_c.reset()
    sleep_until_timeout(pt_trigger_c.is_triggered(), 30)  # open value: ours
    vexcloud_upper_c1.arm()
    vexcloud_upper_c2.arm()
    wave([vexcloud_upper_c1._squad[0], vexcloud_upper_c2._squad[0]])
    pt_trigger_d.reset()
    sleep_until_timeout(pt_trigger_d.is_triggered(), 30)  # open value: ours
    vexcloud_upper_d1.arm()
    vexcloud_upper_d2.arm()
    wave([vexcloud_upper_d1._squad[0], vexcloud_upper_d2._squad[0]])
    pt_trigger_e.reset()
    sleep_until_timeout(pt_trigger_e.is_triggered(), 30)  # open value: ours
    vexcloud_upper_e1.arm()
    vexcloud_upper_e2.arm()
    vexcloud_upper_e3.arm()
    wave([vexcloud_upper_e1._squad[0], vexcloud_upper_e2._squad[0], vexcloud_upper_e3._squad[0]])
    pt_trigger_f.reset()
    sleep_until_timeout(pt_trigger_f.is_triggered(), 30)  # open value: ours
    vexcloud_upper_f1.arm()
    vexcloud_upper_f2.arm()
    vexcloud_upper_f3.arm()
    wave([vexcloud_upper_f1._squad[0], vexcloud_upper_f2._squad[0], vexcloud_upper_f3._squad[0]])
    sleep_until(squads_spent([vexcloud_upper_a1._squad[0], vexcloud_upper_a2._squad[0], vexcloud_upper_a3._squad[0], vexcloud_upper_b1._squad[0], vexcloud_upper_b2._squad[0], vexcloud_upper_b3._squad[0], vexcloud_upper_c1._squad[0], vexcloud_upper_c2._squad[0], vexcloud_upper_d1._squad[0], vexcloud_upper_d2._squad[0], vexcloud_upper_e1._squad[0], vexcloud_upper_e2._squad[0], vexcloud_upper_e3._squad[0], vexcloud_upper_f1._squad[0], vexcloud_upper_f2._squad[0], vexcloud_upper_f3._squad[0]], []))
    waves_done = true

def waves_cleared():
    return waves_done

def begin_cyclops():
    sc_cyclops.wake()

script sc_cyclops():
    fight([sq_turret_minions], [])
    vexcloud_adds_2a.arm()
    vexcloud_adds_2b.arm()
    vexcloud_adds_2c.arm()
    wave([vexcloud_adds_2a._squad[0], vexcloud_adds_2b._squad[0], vexcloud_adds_2c._squad[0]])
    arm_squad(sq_turret)
    sq_turret.set_task("0x9F6DB313")  # ours (name match)
    sq_turret.place()
    vexcloud_adds_3a.arm()
    vexcloud_adds_3a._squad[0].place()
    vexcloud_adds_3b.arm()
    vexcloud_adds_3b._squad[0].place()
    wait_fall(sq_turret__cyclops)
    cyclops_done = true

def cyclops_dead():
    return cyclops_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_hypo.area_entered()

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    o_door_hypogeum.create()
    o_door_hypogeum.set_device_position(1)
    o_door_lowergarden.create()
    o_door_lowergarden.set_device_position(1)

@startup()
script sc_area():
    make_area()
