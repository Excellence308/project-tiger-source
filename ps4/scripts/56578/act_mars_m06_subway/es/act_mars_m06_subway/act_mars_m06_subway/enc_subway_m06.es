# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_mars_m06_subway\act_mars_m06_subway\enc_subway_m06.es
#
# The subway: the bundle enc_subway_m06 (slice set 176). Written: the squads one run of the live
# capture shows activate on the entry to 176, in that order (the wide platform's supports and
# cloud, the thin platform's supports, the first gate's supports, the second gate's supports, the
# squads of gates 3 to 5, the second wave of 3 and 5, the second support of 4, and the infinite
# support of 5), and the triggers (pt_entry, pt_tracks_slope_enter, pt_plat_thin_despawn,
# pt_warpgate1, pt_warpgate2, pt_warpgate3and4and5resident, pt_warpgate3and4and5, each behind a
# volume; the entry, slope, gate 1, gate 2 and gates 3 to 5 triggers start groups, read from the
# names, ours; the others are declared and not waited on). Not written: the warp gate prefabs
# (pf_warp_gate1 to 5 with their squads), the warp gate hop-on (ho_warpgate_invincible) and
# filter, the objectives' rows and the squad groups.

@activity_bundle("enc_subway_m06")
bool placed_sq_plat_wide_support1 = false
bool placed_sq_plat_wide_support2 = false
bool placed_sq_plat_wide_support3 = false
bool placed_sq_plat_thin_support1 = false
bool placed_sq_plat_thin_support2 = false
bool placed_sq_plat_wide_cloud = false
bool placed_sq_plat_wide_support4 = false
bool placed_sq_warpgate1_support1 = false
bool placed_sq_warpgate1_support3 = false
bool placed_sq_warpgate1_support4 = false
bool placed_sq_warpgate2_support1 = false
bool placed_sq_warpgate2_support2 = false
bool placed_sq_warpgate2_support3 = false
bool placed_sq_warpgate2_support4 = false
bool placed_sq_warpgate3_support1 = false
bool placed_sq_warpgate4_major_anchor1 = false
bool placed_sq_warpgate4_support1 = false
bool placed_sq_warpgate5_support1 = false
bool placed_sq_warpgate3_support2 = false
bool placed_sq_warpgate4_support2 = false
bool placed_sq_warpgate5_support2 = false
bool gates_done = false
bool placed_sq_warpgate5_support_infinite = false
bool clear_done = false
object_filter of_warpgate
hop_on ho_warpgate_invincible
trigger_volume tv_entry
player_trigger pt_entry bind(tv_entry)
trigger_volume tv_tracks_slope_enter
player_trigger pt_tracks_slope_enter bind(tv_tracks_slope_enter)
trigger_volume tv_plat_thin_despawn
player_trigger pt_plat_thin_despawn bind(tv_plat_thin_despawn)
trigger_volume tv_warpgate1
player_trigger pt_warpgate1 bind(tv_warpgate1)
trigger_volume tv_warpgate2
player_trigger pt_warpgate2 bind(tv_warpgate2)
trigger_volume tv_warpgate3and4and5resident
player_trigger pt_warpgate3and4and5resident bind(tv_warpgate3and4and5resident)
trigger_volume tv_warpgate3and4and5
player_trigger pt_warpgate3and4and5 bind(tv_warpgate3and4and5)
objective obj_subway_m06_plat_wide
objective obj_subway_m06_plat_thin
objective obj_subway_m06_tracks_bend
objective obj_subway_m06_maint
squad sq_plat_wide_support1
squad sq_plat_wide_support2
squad sq_plat_wide_support3
squad sq_plat_wide_support4
squad sq_plat_wide_cloud
squad sq_plat_thin_support1
squad sq_plat_thin_support2
squad sq_warpgate1_support1
squad sq_warpgate1_support3
squad sq_warpgate1_support4
squad sq_warpgate2_support1
squad sq_warpgate2_support4
squad sq_warpgate2_support2
squad sq_warpgate2_support3
squad sq_warpgate3_support1
squad sq_warpgate4_major_anchor1
squad sq_warpgate4_support1
squad sq_warpgate5_support1
squad sq_warpgate3_support2
squad sq_warpgate5_support2
squad sq_warpgate4_support2
squad_member sq_plat_wide_cloud__vex_cloud
squad sq_warpgate5_support_infinite
act_mars_m06_subway_warp_gate pf_warp_gate1
act_mars_m06_subway_warp_gate pf_warp_gate2
act_mars_m06_subway_warp_gate pf_warp_gate3
act_mars_m06_subway_warp_gate pf_warp_gate4
act_mars_m06_subway_warp_gate pf_warp_gate5
act_mars_m06_subway_squadwait cw_0
act_mars_m06_subway_squadwait cw_1
act_mars_m06_subway_squadwait cw_2
act_mars_m06_subway_squadwait cw_3
act_mars_m06_subway_squadwait cw_4
act_mars_m06_subway_squadwait cw_5
act_mars_m06_subway_squadwait cw_6
act_mars_m06_subway_squadwait cw_7
act_mars_m06_subway_squadwait cw_8
act_mars_m06_subway_squadwait cw_9
act_mars_m06_subway_squadwait cw_10
act_mars_m06_subway_squadwait cw_11
act_mars_m06_subway_squadwait cw_12
act_mars_m06_subway_squadwait cw_13
act_mars_m06_subway_squadwait cw_14
act_mars_m06_subway_squadwait cw_15
act_mars_m06_subway_squadwait cw_16
act_mars_m06_subway_squadwait cw_17
act_mars_m06_subway_squadwait cw_18
act_mars_m06_subway_squadwait cw_19
act_mars_m06_subway_squadwait cw_20
act_mars_m06_subway_squadwait cw_21

# The wait on a squad (ours, see act_mars_m06_subway_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_plat_wide_support4:
        cw_0.mark()
    if sq == sq_plat_wide_support1:
        cw_1.mark()
    if sq == sq_plat_wide_support2:
        cw_2.mark()
    if sq == sq_plat_wide_support3:
        cw_3.mark()
    if sq == sq_plat_wide_cloud:
        cw_4.mark()
    if sq == sq_plat_thin_support1:
        cw_5.mark()
    if sq == sq_plat_thin_support2:
        cw_6.mark()
    if sq == sq_warpgate1_support1:
        cw_7.mark()
    if sq == sq_warpgate1_support3:
        cw_8.mark()
    if sq == sq_warpgate1_support4:
        cw_9.mark()
    if sq == sq_warpgate2_support1:
        cw_10.mark()
    if sq == sq_warpgate2_support4:
        cw_11.mark()
    if sq == sq_warpgate2_support2:
        cw_12.mark()
    if sq == sq_warpgate2_support3:
        cw_13.mark()
    if sq == sq_warpgate3_support1:
        cw_14.mark()
    if sq == sq_warpgate4_major_anchor1:
        cw_15.mark()
    if sq == sq_warpgate4_support1:
        cw_16.mark()
    if sq == sq_warpgate5_support1:
        cw_17.mark()
    if sq == sq_warpgate3_support2:
        cw_18.mark()
    if sq == sq_warpgate5_support2:
        cw_19.mark()
    if sq == sq_warpgate4_support2:
        cw_20.mark()
    if sq == sq_warpgate5_support_infinite:
        cw_21.mark()
    pass

def squad_gone(sq):
    if sq == sq_plat_wide_support4:
        return cw_0.gone(sq_plat_wide_support4, "sq_plat_wide_support4", false, "")
    if sq == sq_plat_wide_support1:
        return cw_1.gone(sq_plat_wide_support1, "sq_plat_wide_support1", false, "")
    if sq == sq_plat_wide_support2:
        return cw_2.gone(sq_plat_wide_support2, "sq_plat_wide_support2", false, "")
    if sq == sq_plat_wide_support3:
        return cw_3.gone(sq_plat_wide_support3, "sq_plat_wide_support3", false, "")
    if sq == sq_plat_wide_cloud:
        return cw_4.skip("sq_plat_wide_cloud")
    if sq == sq_plat_thin_support1:
        return cw_5.gone(sq_plat_thin_support1, "sq_plat_thin_support1", false, "")
    if sq == sq_plat_thin_support2:
        return cw_6.gone(sq_plat_thin_support2, "sq_plat_thin_support2", false, "")
    if sq == sq_warpgate1_support1:
        return cw_7.gone(sq_warpgate1_support1, "sq_warpgate1_support1", false, "")
    if sq == sq_warpgate1_support3:
        return cw_8.gone(sq_warpgate1_support3, "sq_warpgate1_support3", false, "")
    if sq == sq_warpgate1_support4:
        return cw_9.gone(sq_warpgate1_support4, "sq_warpgate1_support4", false, "")
    if sq == sq_warpgate2_support1:
        return cw_10.gone(sq_warpgate2_support1, "sq_warpgate2_support1", false, "")
    if sq == sq_warpgate2_support4:
        return cw_11.gone(sq_warpgate2_support4, "sq_warpgate2_support4", false, "")
    if sq == sq_warpgate2_support2:
        return cw_12.gone(sq_warpgate2_support2, "sq_warpgate2_support2", false, "")
    if sq == sq_warpgate2_support3:
        return cw_13.gone(sq_warpgate2_support3, "sq_warpgate2_support3", false, "")
    if sq == sq_warpgate3_support1:
        return cw_14.gone(sq_warpgate3_support1, "sq_warpgate3_support1", false, "")
    if sq == sq_warpgate4_major_anchor1:
        return cw_15.gone(sq_warpgate4_major_anchor1, "sq_warpgate4_major_anchor1", false, "")
    if sq == sq_warpgate4_support1:
        return cw_16.gone(sq_warpgate4_support1, "sq_warpgate4_support1", false, "")
    if sq == sq_warpgate5_support1:
        return cw_17.gone(sq_warpgate5_support1, "sq_warpgate5_support1", false, "")
    if sq == sq_warpgate3_support2:
        return cw_18.gone(sq_warpgate3_support2, "sq_warpgate3_support2", false, "")
    if sq == sq_warpgate5_support2:
        return cw_19.gone(sq_warpgate5_support2, "sq_warpgate5_support2", false, "")
    if sq == sq_warpgate4_support2:
        return cw_20.gone(sq_warpgate4_support2, "sq_warpgate4_support2", false, "")
    if sq == sq_warpgate5_support_infinite:
        return cw_21.gone(sq_warpgate5_support_infinite, "sq_warpgate5_support_infinite", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_plat_wide_support4, "sq_plat_wide_support4", false, "") or held
        held = cw_1.observe(sq_plat_wide_support1, "sq_plat_wide_support1", false, "") or held
        held = cw_2.observe(sq_plat_wide_support2, "sq_plat_wide_support2", false, "") or held
        held = cw_3.observe(sq_plat_wide_support3, "sq_plat_wide_support3", false, "") or held
        held = cw_5.observe(sq_plat_thin_support1, "sq_plat_thin_support1", false, "") or held
        held = cw_6.observe(sq_plat_thin_support2, "sq_plat_thin_support2", false, "") or held
        held = cw_7.observe(sq_warpgate1_support1, "sq_warpgate1_support1", false, "") or held
        held = cw_8.observe(sq_warpgate1_support3, "sq_warpgate1_support3", false, "") or held
        held = cw_9.observe(sq_warpgate1_support4, "sq_warpgate1_support4", false, "") or held
        held = cw_10.observe(sq_warpgate2_support1, "sq_warpgate2_support1", false, "") or held
        held = cw_11.observe(sq_warpgate2_support4, "sq_warpgate2_support4", false, "") or held
        held = cw_12.observe(sq_warpgate2_support2, "sq_warpgate2_support2", false, "") or held
        held = cw_13.observe(sq_warpgate2_support3, "sq_warpgate2_support3", false, "") or held
        held = cw_14.observe(sq_warpgate3_support1, "sq_warpgate3_support1", false, "") or held
        held = cw_15.observe(sq_warpgate4_major_anchor1, "sq_warpgate4_major_anchor1", false, "") or held
        held = cw_16.observe(sq_warpgate4_support1, "sq_warpgate4_support1", false, "") or held
        held = cw_17.observe(sq_warpgate5_support1, "sq_warpgate5_support1", false, "") or held
        held = cw_18.observe(sq_warpgate3_support2, "sq_warpgate3_support2", false, "") or held
        held = cw_19.observe(sq_warpgate5_support2, "sq_warpgate5_support2", false, "") or held
        held = cw_20.observe(sq_warpgate4_support2, "sq_warpgate4_support2", false, "") or held
        held = cw_21.observe(sq_warpgate5_support_infinite, "sq_warpgate5_support_infinite", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_mars_m06_subway: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending():
            if idle_after([sq_plat_wide_support4, sq_plat_wide_support1, sq_plat_wide_support2, sq_plat_wide_support3, sq_plat_thin_support1, sq_plat_thin_support2, sq_warpgate1_support1, sq_warpgate1_support3, sq_warpgate1_support4, sq_warpgate2_support1, sq_warpgate2_support4, sq_warpgate2_support2, sq_warpgate2_support3, sq_warpgate3_support1, sq_warpgate4_major_anchor1, sq_warpgate4_support1, sq_warpgate5_support1, sq_warpgate3_support2, sq_warpgate5_support2, sq_warpgate4_support2, sq_warpgate5_support_infinite], []) > 0:
                cw_0.give_up("sq_plat_wide_support4", sq_plat_wide_support4, true)
                cw_1.give_up("sq_plat_wide_support1", sq_plat_wide_support1, true)
                cw_2.give_up("sq_plat_wide_support2", sq_plat_wide_support2, true)
                cw_3.give_up("sq_plat_wide_support3", sq_plat_wide_support3, true)
                cw_5.give_up("sq_plat_thin_support1", sq_plat_thin_support1, true)
                cw_6.give_up("sq_plat_thin_support2", sq_plat_thin_support2, true)
                cw_7.give_up("sq_warpgate1_support1", sq_warpgate1_support1, true)
                cw_8.give_up("sq_warpgate1_support3", sq_warpgate1_support3, true)
                cw_9.give_up("sq_warpgate1_support4", sq_warpgate1_support4, true)
                cw_10.give_up("sq_warpgate2_support1", sq_warpgate2_support1, true)
                cw_11.give_up("sq_warpgate2_support4", sq_warpgate2_support4, true)
                cw_12.give_up("sq_warpgate2_support2", sq_warpgate2_support2, true)
                cw_13.give_up("sq_warpgate2_support3", sq_warpgate2_support3, true)
                cw_14.give_up("sq_warpgate3_support1", sq_warpgate3_support1, true)
                cw_15.give_up("sq_warpgate4_major_anchor1", sq_warpgate4_major_anchor1, true)
                cw_16.give_up("sq_warpgate4_support1", sq_warpgate4_support1, true)
                cw_17.give_up("sq_warpgate5_support1", sq_warpgate5_support1, true)
                cw_18.give_up("sq_warpgate3_support2", sq_warpgate3_support2, true)
                cw_19.give_up("sq_warpgate5_support2", sq_warpgate5_support2, true)
                cw_20.give_up("sq_warpgate4_support2", sq_warpgate4_support2, true)
                cw_21.give_up("sq_warpgate5_support_infinite", sq_warpgate5_support_infinite, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_plat_wide_support4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_plat_wide_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_plat_wide_support2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_plat_wide_support3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_plat_thin_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_plat_thin_support2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_warpgate1_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_warpgate1_support3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_warpgate1_support4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_warpgate2_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_warpgate2_support4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_warpgate2_support2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_warpgate2_support3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_warpgate3_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_warpgate4_major_anchor1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_warpgate4_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_warpgate5_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_warpgate3_support2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_warpgate5_support2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_warpgate4_support2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_warpgate5_support_infinite:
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
    if sq == sq_plat_wide_support4:
        return cw_0.still_for()
    if sq == sq_plat_wide_support1:
        return cw_1.still_for()
    if sq == sq_plat_wide_support2:
        return cw_2.still_for()
    if sq == sq_plat_wide_support3:
        return cw_3.still_for()
    if sq == sq_plat_thin_support1:
        return cw_5.still_for()
    if sq == sq_plat_thin_support2:
        return cw_6.still_for()
    if sq == sq_warpgate1_support1:
        return cw_7.still_for()
    if sq == sq_warpgate1_support3:
        return cw_8.still_for()
    if sq == sq_warpgate1_support4:
        return cw_9.still_for()
    if sq == sq_warpgate2_support1:
        return cw_10.still_for()
    if sq == sq_warpgate2_support4:
        return cw_11.still_for()
    if sq == sq_warpgate2_support2:
        return cw_12.still_for()
    if sq == sq_warpgate2_support3:
        return cw_13.still_for()
    if sq == sq_warpgate3_support1:
        return cw_14.still_for()
    if sq == sq_warpgate4_major_anchor1:
        return cw_15.still_for()
    if sq == sq_warpgate4_support1:
        return cw_16.still_for()
    if sq == sq_warpgate5_support1:
        return cw_17.still_for()
    if sq == sq_warpgate3_support2:
        return cw_18.still_for()
    if sq == sq_warpgate5_support2:
        return cw_19.still_for()
    if sq == sq_warpgate4_support2:
        return cw_20.still_for()
    if sq == sq_warpgate5_support_infinite:
        return cw_21.still_for()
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

def place_arrays(groups):
    for group in groups:
        for sq in group:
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

# A squad down by n of its size (ours: counted only once the client reported it alive).
def thinned(sq, size, n):
    return sq.was_reported_alive() and sq.alive_count() <= size - n

def begin_gates():
    for sq in [sq_plat_wide_support1, sq_plat_wide_support2, sq_plat_wide_support3, sq_plat_wide_support4]:
        sq.set_objective(obj_subway_m06_plat_wide)
    for sq in [sq_plat_thin_support1, sq_plat_thin_support2, sq_warpgate1_support1, sq_warpgate1_support3, sq_warpgate1_support4]:
        sq.set_objective(obj_subway_m06_plat_thin)
    for sq in [sq_warpgate2_support1, sq_warpgate2_support2, sq_warpgate2_support3, sq_warpgate2_support4]:
        sq.set_objective(obj_subway_m06_tracks_bend)
    for sq in [sq_warpgate3_support1, sq_warpgate3_support2, sq_warpgate4_major_anchor1, sq_warpgate4_support1, sq_warpgate4_support2, sq_warpgate5_support1, sq_warpgate5_support2, sq_warpgate5_support_infinite]:
        sq.set_objective(obj_subway_m06_maint)
    # the gates stand from the start and cannot be hurt until the first gate's trigger (the 56578 reference notes' order: the filter, then the five gates)
    of_warpgate.add_combatant_type("vex_warpgate")
    ho_warpgate_invincible.set_filter(of_warpgate)
    pf_warp_gate1.place_gate()
    pf_warp_gate2.place_gate()
    pf_warp_gate3.place_gate()
    pf_warp_gate4.place_gate()
    pf_warp_gate5.place_gate()
    lane_plat.wake()
    lane_g1.wake()
    lane_g2.wake()
    lane_resident.wake()
    lane_late.wake()
    lane_done.wake()

# The platforms and the gates as lanes of beats (see beats.mjs; the 56578 reference notes' tasks, triggers and gaps; the gates' own drops and the cloud's
# flight are not written).
script lane_plat():
    sq_plat_wide_support1.set_task("0x36C31FD1")
    carry_mark(sq_plat_wide_support1)
    sq_plat_wide_support1.place()
    placed_sq_plat_wide_support1 = true
    sq_plat_wide_support2.set_task("0x20A42AC5")
    carry_mark(sq_plat_wide_support2)
    sq_plat_wide_support2.place()
    placed_sq_plat_wide_support2 = true
    sq_plat_wide_support3.set_task("0xC32A1969")
    carry_mark(sq_plat_wide_support3)
    sq_plat_wide_support3.place()
    placed_sq_plat_wide_support3 = true
    sq_plat_thin_support1.set_task("0xDE52224B")
    carry_mark(sq_plat_thin_support1)
    sq_plat_thin_support1.place()
    placed_sq_plat_thin_support1 = true
    sq_plat_thin_support2.set_task("0x5B2A550F")
    carry_mark(sq_plat_thin_support2)
    sq_plat_thin_support2.place()
    placed_sq_plat_thin_support2 = true
    carry_mark(sq_plat_wide_cloud)
    sq_plat_wide_cloud.place()
    placed_sq_plat_wide_cloud = true
    sleep(1)
    sq_plat_wide_support4.set_task("0x6AC57B9F")
    sq_plat_wide_cloud__vex_cloud.drop_squad(sq_plat_wide_support4)
    sleep_until(not sq_plat_wide_cloud__vex_cloud.is_dropping())
    placed_sq_plat_wide_support4 = true
    sq_plat_wide_cloud.remove()
    sleep(2)
    sq_plat_wide_support1.set_task("0x3A8CE58F")
    sleep_until(placed_sq_plat_wide_support4 and squads_dead([sq_plat_wide_support4], []))
    sq_plat_wide_support1.set_task("0xAC2C587F")
    sleep_until(placed_sq_plat_wide_support3)
    sleep_until(thinned(sq_plat_wide_support3, 2, 1))
    sq_plat_wide_support3.set_task("0x3A8CE58F")
    sleep_until(placed_sq_plat_thin_support2)
    sleep_until(thinned(sq_plat_thin_support2, 2, 1))
    sq_plat_wide_support2.set_task("0x185D9E52")
    sq_plat_wide_support3.set_task("0x185D9E52")

script lane_g1():
    pt_warpgate1.reset()
    sleep_until(pt_warpgate1.is_triggered())
    sleep(1)
    of_warpgate.remove(pf_warp_gate1._squad)
    of_warpgate.remove(pf_warp_gate2._squad)
    of_warpgate.remove(pf_warp_gate3._squad)
    of_warpgate.remove(pf_warp_gate4._squad)
    of_warpgate.remove(pf_warp_gate5._squad)
    sq_warpgate1_support1.set_task("0xAC171CF7")
    carry_mark(sq_warpgate1_support1)
    sq_warpgate1_support1.place()
    placed_sq_warpgate1_support1 = true
    sq_warpgate1_support3.set_task("0xAC171CF7")
    carry_mark(sq_warpgate1_support3)
    sq_warpgate1_support3.place()
    placed_sq_warpgate1_support3 = true
    carry_mark(sq_warpgate1_support4)
    sq_warpgate1_support4.place()
    placed_sq_warpgate1_support4 = true
    sleep_until(placed_sq_warpgate1_support1)
    sleep_until(thinned(sq_warpgate1_support1, 3, 1))
    sq_warpgate1_support1.set_task("0x80C9B1F0")
    sq_warpgate1_support3.set_task("0x80C9B1F0")

script lane_g2():
    pt_warpgate2.reset()
    sleep_until(pt_warpgate2.is_triggered())
    sleep(1)
    sq_warpgate2_support1.set_task("0x64B8747A")
    carry_mark(sq_warpgate2_support1)
    sq_warpgate2_support1.place()
    placed_sq_warpgate2_support1 = true
    sq_warpgate2_support2.set_task("0x64B8747A")
    carry_mark(sq_warpgate2_support2)
    sq_warpgate2_support2.place()
    placed_sq_warpgate2_support2 = true
    carry_mark(sq_warpgate2_support3)
    sq_warpgate2_support3.place()
    placed_sq_warpgate2_support3 = true
    sq_warpgate2_support4.set_task("0xF23A76E1")
    carry_mark(sq_warpgate2_support4)
    sq_warpgate2_support4.place()
    placed_sq_warpgate2_support4 = true
    sleep_until(placed_sq_warpgate2_support4)
    sleep_until(thinned(sq_warpgate2_support4, 3, 1))
    sq_warpgate2_support1.set_task("0x7FC280D9")
    sq_warpgate2_support2.set_task("0x7FC280D9")
    sq_warpgate2_support4.set_task("0x4E9047FD")

script lane_resident():
    pt_warpgate3and4and5resident.reset()
    sleep_until(pt_warpgate3and4and5resident.is_triggered())
    sleep(1)
    sq_warpgate3_support1.set_task("0x3D02BDC8")
    carry_mark(sq_warpgate3_support1)
    sq_warpgate3_support1.place()
    placed_sq_warpgate3_support1 = true
    sq_warpgate4_major_anchor1.set_task("0x54F2200A")
    carry_mark(sq_warpgate4_major_anchor1)
    sq_warpgate4_major_anchor1.place()
    placed_sq_warpgate4_major_anchor1 = true
    sq_warpgate4_support1.set_task("0x0AA58791")
    carry_mark(sq_warpgate4_support1)
    sq_warpgate4_support1.place()
    placed_sq_warpgate4_support1 = true
    sq_warpgate5_support1.set_task("0x5CC353D6")
    carry_mark(sq_warpgate5_support1)
    sq_warpgate5_support1.place()
    placed_sq_warpgate5_support1 = true

script lane_late():
    pt_warpgate3and4and5.reset()
    sleep_until(pt_warpgate3and4and5.is_triggered())
    sleep(2)
    sq_warpgate3_support2.set_task("0x9D6DEEFC")
    carry_mark(sq_warpgate3_support2)
    sq_warpgate3_support2.place()
    placed_sq_warpgate3_support2 = true
    sleep(1)
    sq_warpgate4_support2.set_task("0x9D6DEEFC")
    carry_mark(sq_warpgate4_support2)
    sq_warpgate4_support2.place()
    placed_sq_warpgate4_support2 = true
    sq_warpgate5_support2.set_task("0x9D6DEEFC")
    carry_mark(sq_warpgate5_support2)
    sq_warpgate5_support2.place()
    placed_sq_warpgate5_support2 = true

# done once every squad the lanes placed is dead and the five gates are down (the objective counts the gates); the wait starts 5 s after the trigger, when the lanes above have placed theirs (ours)
script lane_done():
    sleep_until(pt_warpgate3and4and5.is_triggered())
    sleep(5)
    sleep_until((not placed_sq_plat_wide_support1 or squads_dead([sq_plat_wide_support1], [])) and (not placed_sq_plat_wide_support2 or squads_dead([sq_plat_wide_support2], [])) and (not placed_sq_plat_wide_support3 or squads_dead([sq_plat_wide_support3], [])) and (not placed_sq_plat_wide_support4 or squads_dead([sq_plat_wide_support4], [])) and (not placed_sq_plat_wide_cloud or squads_dead([sq_plat_wide_cloud], [])) and (not placed_sq_plat_thin_support1 or squads_dead([sq_plat_thin_support1], [])) and (not placed_sq_plat_thin_support2 or squads_dead([sq_plat_thin_support2], [])) and (not placed_sq_warpgate1_support1 or squads_dead([sq_warpgate1_support1], [])) and (not placed_sq_warpgate1_support3 or squads_dead([sq_warpgate1_support3], [])) and (not placed_sq_warpgate1_support4 or squads_dead([sq_warpgate1_support4], [])) and (not placed_sq_warpgate2_support1 or squads_dead([sq_warpgate2_support1], [])) and (not placed_sq_warpgate2_support4 or squads_dead([sq_warpgate2_support4], [])) and (not placed_sq_warpgate2_support2 or squads_dead([sq_warpgate2_support2], [])) and (not placed_sq_warpgate2_support3 or squads_dead([sq_warpgate2_support3], [])) and (not placed_sq_warpgate3_support1 or squads_dead([sq_warpgate3_support1], [])) and (not placed_sq_warpgate4_major_anchor1 or squads_dead([sq_warpgate4_major_anchor1], [])) and (not placed_sq_warpgate4_support1 or squads_dead([sq_warpgate4_support1], [])) and (not placed_sq_warpgate5_support1 or squads_dead([sq_warpgate5_support1], [])) and (not placed_sq_warpgate3_support2 or squads_dead([sq_warpgate3_support2], [])) and (not placed_sq_warpgate5_support2 or squads_dead([sq_warpgate5_support2], [])) and (not placed_sq_warpgate4_support2 or squads_dead([sq_warpgate4_support2], [])))
    sleep_until(pf_warp_gate1.destroyed() and pf_warp_gate2.destroyed() and pf_warp_gate3.destroyed() and pf_warp_gate4.destroyed() and pf_warp_gate5.destroyed())
    gates_done = true

def gates_cleared():
    return gates_done

def begin_clear():
    lane_clear.wake()

script lane_clear():
    carry_mark(sq_warpgate5_support_infinite)
    sq_warpgate5_support_infinite.place()
    placed_sq_warpgate5_support_infinite = true
    sleep_until_timeout(placed_sq_warpgate5_support_infinite and squads_dead([sq_warpgate5_support_infinite], []), 60)  # ours: it refills, so the clear does not wait for its end
    sleep(3)
    clear_done = true

def clear_cleared():
    return clear_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_plat_wide_support1.area_entered()
