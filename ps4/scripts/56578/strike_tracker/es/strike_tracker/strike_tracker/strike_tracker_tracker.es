# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_tracker\strike_tracker\strike_tracker_tracker.es
#
# The Tracker: the encounter of boss_tracker_phase, in the bundle strike_tracker_tracker (slice
# set 200). The two initial harpies, the pickup guards and adds, three snipers, the pickup,
# third-stage and delivery adds, the ultra harpy (squad sq_boss, member __ultra_harpy), the six
# relay carries (pf_carry_90_270 and its five siblings) and the reveal volume. Authored from the
# row names; the order is ours. Not written: the pickup, delivery and Vex clouds, the walls and
# centre avoidance object, the walls and centre pieces that move in the fight (devices: they can
# block the way), the exit door (no order for it is seen), the boss's invulnerability hop-on, the
# sweeps of the kill volumes (their resting state is switched as a recording does it), the firing
# areas and squad groups (the rows list no children), the machine and the sniper influencer.

@activity_bundle("strike_tracker_tracker")
bool pickup_done = false
bool deliver_done = false
bool boss_done = false
device d_beam
device d_pit_floor
trigger_volume tv_reveal_boss
player_trigger pt_reveal_boss bind(tv_reveal_boss)
squad_member sq_boss__ultra_harpy
static_array<squad, 2> sq_initial_harpies
squad sq_initial_pickup_adds
squad sq_sniper0
squad sq_sniper1
squad sq_sniper2
static_array<squad, 12> sq_pickup_adds
static_array<squad, 12> sq_deliver_adds
static_array<squad, 5> sq_third_stage_adds
squad sq_boss
strike_tracker_carry pf_carry_90_270
strike_tracker_carry pf_carry_90_180
strike_tracker_carry pf_carry_180_90
strike_tracker_carry pf_carry_180_270
strike_tracker_carry pf_carry_270_90
strike_tracker_carry pf_carry_270_180
strike_tracker_squadwait cw_0
strike_tracker_squadwait cw_1
strike_tracker_squadwait cw_4
strike_tracker_squadwait cw_5
strike_tracker_squadwait cw_6
strike_tracker_squadwait cw_7
strike_tracker_squadwait cw_8
strike_tracker_squadwait cw_9
strike_tracker_squadwait cw_10
strike_tracker_squadwait cw_11
strike_tracker_squadwait cw_12
strike_tracker_squadwait cw_13
strike_tracker_squadwait cw_14
strike_tracker_squadwait cw_15
strike_tracker_squadwait cw_16
strike_tracker_squadwait cw_17
strike_tracker_squadwait cw_18
strike_tracker_squadwait cw_19
strike_tracker_squadwait cw_20
strike_tracker_squadwait cw_21
strike_tracker_squadwait cw_22
strike_tracker_squadwait cw_23
strike_tracker_squadwait cw_24
strike_tracker_squadwait cw_25
strike_tracker_squadwait cw_26
strike_tracker_squadwait cw_27
strike_tracker_squadwait cw_28
strike_tracker_squadwait cw_29
strike_tracker_squadwait cw_30
strike_tracker_squadwait cw_31
strike_tracker_squadwait cw_32
strike_tracker_squadwait cw_33
strike_tracker_squadwait cw_34
trigger_volume kv_10
trigger_group t_kv_10 bind(kv_10)
trigger_volume kv_20
trigger_group t_kv_20 bind(kv_20)
trigger_volume kv_30
trigger_group t_kv_30 bind(kv_30)
trigger_volume kv_40
trigger_group t_kv_40 bind(kv_40)
trigger_volume kv_50
trigger_group t_kv_50 bind(kv_50)
trigger_volume kv_60
trigger_group t_kv_60 bind(kv_60)
trigger_volume kv_70
trigger_group t_kv_70 bind(kv_70)
trigger_volume kv_80
trigger_group t_kv_80 bind(kv_80)
trigger_volume kv_90
trigger_group t_kv_90 bind(kv_90)
trigger_volume kv_100
trigger_group t_kv_100 bind(kv_100)
trigger_volume kv_110
trigger_group t_kv_110 bind(kv_110)
trigger_volume kv_120
trigger_group t_kv_120 bind(kv_120)
trigger_volume kv_130
trigger_group t_kv_130 bind(kv_130)
trigger_volume kv_140
trigger_group t_kv_140 bind(kv_140)
trigger_volume kv_150
trigger_group t_kv_150 bind(kv_150)
trigger_volume kv_160
trigger_group t_kv_160 bind(kv_160)
trigger_volume kv_170
trigger_group t_kv_170 bind(kv_170)
trigger_volume kv_180
trigger_group t_kv_180 bind(kv_180)
trigger_volume kv_190
trigger_group t_kv_190 bind(kv_190)
trigger_volume kv_200
trigger_group t_kv_200 bind(kv_200)
trigger_volume kv_210
trigger_group t_kv_210 bind(kv_210)
trigger_volume kv_220
trigger_group t_kv_220 bind(kv_220)
trigger_volume kv_230
trigger_group t_kv_230 bind(kv_230)
trigger_volume kv_240
trigger_group t_kv_240 bind(kv_240)
trigger_volume kv_250
trigger_group t_kv_250 bind(kv_250)
trigger_volume kv_260
trigger_group t_kv_260 bind(kv_260)
trigger_volume kv_270
trigger_group t_kv_270 bind(kv_270)
trigger_volume kv_center
trigger_group t_kv_center bind(kv_center)
trigger_volume kv_stairs
trigger_group t_kv_stairs bind(kv_stairs)

def arm_squad(sq):
    pass

# The wait on a squad (ours, see strike_tracker_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_initial_pickup_adds:
        cw_0.mark()
    if sq == sq_sniper0:
        cw_1.mark()
    if sq == sq_initial_harpies[0]:
        cw_4.mark()
    if sq == sq_initial_harpies[1]:
        cw_5.mark()
    if sq == sq_pickup_adds[0]:
        cw_6.mark()
    if sq == sq_pickup_adds[1]:
        cw_7.mark()
    if sq == sq_pickup_adds[2]:
        cw_8.mark()
    if sq == sq_pickup_adds[3]:
        cw_9.mark()
    if sq == sq_pickup_adds[4]:
        cw_10.mark()
    if sq == sq_pickup_adds[5]:
        cw_11.mark()
    if sq == sq_pickup_adds[6]:
        cw_12.mark()
    if sq == sq_pickup_adds[7]:
        cw_13.mark()
    if sq == sq_pickup_adds[8]:
        cw_14.mark()
    if sq == sq_pickup_adds[9]:
        cw_15.mark()
    if sq == sq_pickup_adds[10]:
        cw_16.mark()
    if sq == sq_pickup_adds[11]:
        cw_17.mark()
    if sq == sq_deliver_adds[0]:
        cw_18.mark()
    if sq == sq_deliver_adds[1]:
        cw_19.mark()
    if sq == sq_deliver_adds[2]:
        cw_20.mark()
    if sq == sq_deliver_adds[3]:
        cw_21.mark()
    if sq == sq_deliver_adds[4]:
        cw_22.mark()
    if sq == sq_deliver_adds[5]:
        cw_23.mark()
    if sq == sq_deliver_adds[6]:
        cw_24.mark()
    if sq == sq_deliver_adds[7]:
        cw_25.mark()
    if sq == sq_deliver_adds[8]:
        cw_26.mark()
    if sq == sq_deliver_adds[9]:
        cw_27.mark()
    if sq == sq_deliver_adds[10]:
        cw_28.mark()
    if sq == sq_deliver_adds[11]:
        cw_29.mark()
    if sq == sq_third_stage_adds[0]:
        cw_30.mark()
    if sq == sq_third_stage_adds[1]:
        cw_31.mark()
    if sq == sq_third_stage_adds[2]:
        cw_32.mark()
    if sq == sq_third_stage_adds[3]:
        cw_33.mark()
    if sq == sq_third_stage_adds[4]:
        cw_34.mark()
    pass

def squad_gone(sq):
    if sq == sq_initial_pickup_adds:
        return cw_0.gone(sq_initial_pickup_adds, "sq_initial_pickup_adds", false, "")
    if sq == sq_sniper0:
        return cw_1.gone(sq_sniper0, "sq_sniper0", false, "")
    if sq == sq_initial_harpies[0]:
        return cw_4.gone(sq_initial_harpies[0], "sq_initial_harpies[0]", false, "")
    if sq == sq_initial_harpies[1]:
        return cw_5.gone(sq_initial_harpies[1], "sq_initial_harpies[1]", false, "")
    if sq == sq_pickup_adds[0]:
        return cw_6.gone(sq_pickup_adds[0], "sq_pickup_adds[0]", false, "")
    if sq == sq_pickup_adds[1]:
        return cw_7.gone(sq_pickup_adds[1], "sq_pickup_adds[1]", false, "")
    if sq == sq_pickup_adds[2]:
        return cw_8.gone(sq_pickup_adds[2], "sq_pickup_adds[2]", false, "")
    if sq == sq_pickup_adds[3]:
        return cw_9.gone(sq_pickup_adds[3], "sq_pickup_adds[3]", false, "")
    if sq == sq_pickup_adds[4]:
        return cw_10.gone(sq_pickup_adds[4], "sq_pickup_adds[4]", false, "")
    if sq == sq_pickup_adds[5]:
        return cw_11.gone(sq_pickup_adds[5], "sq_pickup_adds[5]", false, "")
    if sq == sq_pickup_adds[6]:
        return cw_12.gone(sq_pickup_adds[6], "sq_pickup_adds[6]", false, "")
    if sq == sq_pickup_adds[7]:
        return cw_13.gone(sq_pickup_adds[7], "sq_pickup_adds[7]", false, "")
    if sq == sq_pickup_adds[8]:
        return cw_14.gone(sq_pickup_adds[8], "sq_pickup_adds[8]", false, "")
    if sq == sq_pickup_adds[9]:
        return cw_15.gone(sq_pickup_adds[9], "sq_pickup_adds[9]", false, "")
    if sq == sq_pickup_adds[10]:
        return cw_16.gone(sq_pickup_adds[10], "sq_pickup_adds[10]", false, "")
    if sq == sq_pickup_adds[11]:
        return cw_17.gone(sq_pickup_adds[11], "sq_pickup_adds[11]", false, "")
    if sq == sq_deliver_adds[0]:
        return cw_18.gone(sq_deliver_adds[0], "sq_deliver_adds[0]", true, "in the last fight of this world, before its end")
    if sq == sq_deliver_adds[1]:
        return cw_19.gone(sq_deliver_adds[1], "sq_deliver_adds[1]", true, "in the last fight of this world, before its end")
    if sq == sq_deliver_adds[2]:
        return cw_20.gone(sq_deliver_adds[2], "sq_deliver_adds[2]", true, "in the last fight of this world, before its end")
    if sq == sq_deliver_adds[3]:
        return cw_21.gone(sq_deliver_adds[3], "sq_deliver_adds[3]", true, "in the last fight of this world, before its end")
    if sq == sq_deliver_adds[4]:
        return cw_22.gone(sq_deliver_adds[4], "sq_deliver_adds[4]", true, "in the last fight of this world, before its end")
    if sq == sq_deliver_adds[5]:
        return cw_23.gone(sq_deliver_adds[5], "sq_deliver_adds[5]", true, "in the last fight of this world, before its end")
    if sq == sq_deliver_adds[6]:
        return cw_24.gone(sq_deliver_adds[6], "sq_deliver_adds[6]", true, "in the last fight of this world, before its end")
    if sq == sq_deliver_adds[7]:
        return cw_25.gone(sq_deliver_adds[7], "sq_deliver_adds[7]", true, "in the last fight of this world, before its end")
    if sq == sq_deliver_adds[8]:
        return cw_26.gone(sq_deliver_adds[8], "sq_deliver_adds[8]", true, "in the last fight of this world, before its end")
    if sq == sq_deliver_adds[9]:
        return cw_27.gone(sq_deliver_adds[9], "sq_deliver_adds[9]", true, "in the last fight of this world, before its end")
    if sq == sq_deliver_adds[10]:
        return cw_28.gone(sq_deliver_adds[10], "sq_deliver_adds[10]", true, "in the last fight of this world, before its end")
    if sq == sq_deliver_adds[11]:
        return cw_29.gone(sq_deliver_adds[11], "sq_deliver_adds[11]", true, "in the last fight of this world, before its end")
    if sq == sq_third_stage_adds[0]:
        return cw_30.gone(sq_third_stage_adds[0], "sq_third_stage_adds[0]", true, "in the last fight of this world, before its end")
    if sq == sq_third_stage_adds[1]:
        return cw_31.gone(sq_third_stage_adds[1], "sq_third_stage_adds[1]", true, "in the last fight of this world, before its end")
    if sq == sq_third_stage_adds[2]:
        return cw_32.gone(sq_third_stage_adds[2], "sq_third_stage_adds[2]", true, "in the last fight of this world, before its end")
    if sq == sq_third_stage_adds[3]:
        return cw_33.gone(sq_third_stage_adds[3], "sq_third_stage_adds[3]", true, "in the last fight of this world, before its end")
    if sq == sq_third_stage_adds[4]:
        return cw_34.gone(sq_third_stage_adds[4], "sq_third_stage_adds[4]", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_initial_pickup_adds, "sq_initial_pickup_adds", false, "") or held
        held = cw_1.observe(sq_sniper0, "sq_sniper0", false, "") or held
        held = cw_4.observe(sq_initial_harpies[0], "sq_initial_harpies[0]", false, "") or held
        held = cw_5.observe(sq_initial_harpies[1], "sq_initial_harpies[1]", false, "") or held
        held = cw_6.observe(sq_pickup_adds[0], "sq_pickup_adds[0]", false, "") or held
        held = cw_7.observe(sq_pickup_adds[1], "sq_pickup_adds[1]", false, "") or held
        held = cw_8.observe(sq_pickup_adds[2], "sq_pickup_adds[2]", false, "") or held
        held = cw_9.observe(sq_pickup_adds[3], "sq_pickup_adds[3]", false, "") or held
        held = cw_10.observe(sq_pickup_adds[4], "sq_pickup_adds[4]", false, "") or held
        held = cw_11.observe(sq_pickup_adds[5], "sq_pickup_adds[5]", false, "") or held
        held = cw_12.observe(sq_pickup_adds[6], "sq_pickup_adds[6]", false, "") or held
        held = cw_13.observe(sq_pickup_adds[7], "sq_pickup_adds[7]", false, "") or held
        held = cw_14.observe(sq_pickup_adds[8], "sq_pickup_adds[8]", false, "") or held
        held = cw_15.observe(sq_pickup_adds[9], "sq_pickup_adds[9]", false, "") or held
        held = cw_16.observe(sq_pickup_adds[10], "sq_pickup_adds[10]", false, "") or held
        held = cw_17.observe(sq_pickup_adds[11], "sq_pickup_adds[11]", false, "") or held
        held = cw_18.observe(sq_deliver_adds[0], "sq_deliver_adds[0]", true, "in the last fight of this world, before its end") or held
        held = cw_19.observe(sq_deliver_adds[1], "sq_deliver_adds[1]", true, "in the last fight of this world, before its end") or held
        held = cw_20.observe(sq_deliver_adds[2], "sq_deliver_adds[2]", true, "in the last fight of this world, before its end") or held
        held = cw_21.observe(sq_deliver_adds[3], "sq_deliver_adds[3]", true, "in the last fight of this world, before its end") or held
        held = cw_22.observe(sq_deliver_adds[4], "sq_deliver_adds[4]", true, "in the last fight of this world, before its end") or held
        held = cw_23.observe(sq_deliver_adds[5], "sq_deliver_adds[5]", true, "in the last fight of this world, before its end") or held
        held = cw_24.observe(sq_deliver_adds[6], "sq_deliver_adds[6]", true, "in the last fight of this world, before its end") or held
        held = cw_25.observe(sq_deliver_adds[7], "sq_deliver_adds[7]", true, "in the last fight of this world, before its end") or held
        held = cw_26.observe(sq_deliver_adds[8], "sq_deliver_adds[8]", true, "in the last fight of this world, before its end") or held
        held = cw_27.observe(sq_deliver_adds[9], "sq_deliver_adds[9]", true, "in the last fight of this world, before its end") or held
        held = cw_28.observe(sq_deliver_adds[10], "sq_deliver_adds[10]", true, "in the last fight of this world, before its end") or held
        held = cw_29.observe(sq_deliver_adds[11], "sq_deliver_adds[11]", true, "in the last fight of this world, before its end") or held
        held = cw_30.observe(sq_third_stage_adds[0], "sq_third_stage_adds[0]", true, "in the last fight of this world, before its end") or held
        held = cw_31.observe(sq_third_stage_adds[1], "sq_third_stage_adds[1]", true, "in the last fight of this world, before its end") or held
        held = cw_32.observe(sq_third_stage_adds[2], "sq_third_stage_adds[2]", true, "in the last fight of this world, before its end") or held
        held = cw_33.observe(sq_third_stage_adds[3], "sq_third_stage_adds[3]", true, "in the last fight of this world, before its end") or held
        held = cw_34.observe(sq_third_stage_adds[4], "sq_third_stage_adds[4]", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_tracker: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_32.pending() or cw_33.pending() or cw_34.pending():
            if idle_after([sq_initial_pickup_adds, sq_sniper0, sq_initial_harpies[0], sq_initial_harpies[1], sq_pickup_adds[0], sq_pickup_adds[1], sq_pickup_adds[2], sq_pickup_adds[3], sq_pickup_adds[4], sq_pickup_adds[5], sq_pickup_adds[6], sq_pickup_adds[7], sq_pickup_adds[8], sq_pickup_adds[9], sq_pickup_adds[10], sq_pickup_adds[11], sq_deliver_adds[0], sq_deliver_adds[1], sq_deliver_adds[2], sq_deliver_adds[3], sq_deliver_adds[4], sq_deliver_adds[5], sq_deliver_adds[6], sq_deliver_adds[7], sq_deliver_adds[8], sq_deliver_adds[9], sq_deliver_adds[10], sq_deliver_adds[11], sq_third_stage_adds[0], sq_third_stage_adds[1], sq_third_stage_adds[2], sq_third_stage_adds[3], sq_third_stage_adds[4]], []) > 0:
                cw_0.give_up("sq_initial_pickup_adds", sq_initial_pickup_adds, true)
                cw_1.give_up("sq_sniper0", sq_sniper0, false)
                cw_4.give_up("sq_initial_harpies[0]", sq_initial_harpies[0], false)
                cw_5.give_up("sq_initial_harpies[1]", sq_initial_harpies[1], false)
                cw_6.give_up("sq_pickup_adds[0]", sq_pickup_adds[0], true)
                cw_7.give_up("sq_pickup_adds[1]", sq_pickup_adds[1], true)
                cw_8.give_up("sq_pickup_adds[2]", sq_pickup_adds[2], true)
                cw_9.give_up("sq_pickup_adds[3]", sq_pickup_adds[3], true)
                cw_10.give_up("sq_pickup_adds[4]", sq_pickup_adds[4], true)
                cw_11.give_up("sq_pickup_adds[5]", sq_pickup_adds[5], true)
                cw_12.give_up("sq_pickup_adds[6]", sq_pickup_adds[6], true)
                cw_13.give_up("sq_pickup_adds[7]", sq_pickup_adds[7], true)
                cw_14.give_up("sq_pickup_adds[8]", sq_pickup_adds[8], true)
                cw_15.give_up("sq_pickup_adds[9]", sq_pickup_adds[9], true)
                cw_16.give_up("sq_pickup_adds[10]", sq_pickup_adds[10], true)
                cw_17.give_up("sq_pickup_adds[11]", sq_pickup_adds[11], true)
                cw_18.give_up("sq_deliver_adds[0]", sq_deliver_adds[0], true)
                cw_19.give_up("sq_deliver_adds[1]", sq_deliver_adds[1], true)
                cw_20.give_up("sq_deliver_adds[2]", sq_deliver_adds[2], true)
                cw_21.give_up("sq_deliver_adds[3]", sq_deliver_adds[3], true)
                cw_22.give_up("sq_deliver_adds[4]", sq_deliver_adds[4], false)
                cw_23.give_up("sq_deliver_adds[5]", sq_deliver_adds[5], false)
                cw_24.give_up("sq_deliver_adds[6]", sq_deliver_adds[6], false)
                cw_25.give_up("sq_deliver_adds[7]", sq_deliver_adds[7], false)
                cw_26.give_up("sq_deliver_adds[8]", sq_deliver_adds[8], false)
                cw_27.give_up("sq_deliver_adds[9]", sq_deliver_adds[9], false)
                cw_28.give_up("sq_deliver_adds[10]", sq_deliver_adds[10], false)
                cw_29.give_up("sq_deliver_adds[11]", sq_deliver_adds[11], false)
                cw_30.give_up("sq_third_stage_adds[0]", sq_third_stage_adds[0], false)
                cw_31.give_up("sq_third_stage_adds[1]", sq_third_stage_adds[1], false)
                cw_32.give_up("sq_third_stage_adds[2]", sq_third_stage_adds[2], false)
                cw_33.give_up("sq_third_stage_adds[3]", sq_third_stage_adds[3], false)
                cw_34.give_up("sq_third_stage_adds[4]", sq_third_stage_adds[4], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_initial_pickup_adds:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_pickup_adds[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_pickup_adds[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_pickup_adds[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_pickup_adds[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_pickup_adds[4]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_pickup_adds[5]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_pickup_adds[6]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_pickup_adds[7]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_pickup_adds[8]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_pickup_adds[9]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_pickup_adds[10]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_pickup_adds[11]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_deliver_adds[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_deliver_adds[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_deliver_adds[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_deliver_adds[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_third_stage_adds[4]:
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
    if sq == sq_initial_pickup_adds:
        return cw_0.still_for()
    if sq == sq_sniper0:
        return cw_1.still_for()
    if sq == sq_initial_harpies[0]:
        return cw_4.still_for()
    if sq == sq_initial_harpies[1]:
        return cw_5.still_for()
    if sq == sq_pickup_adds[0]:
        return cw_6.still_for()
    if sq == sq_pickup_adds[1]:
        return cw_7.still_for()
    if sq == sq_pickup_adds[2]:
        return cw_8.still_for()
    if sq == sq_pickup_adds[3]:
        return cw_9.still_for()
    if sq == sq_pickup_adds[4]:
        return cw_10.still_for()
    if sq == sq_pickup_adds[5]:
        return cw_11.still_for()
    if sq == sq_pickup_adds[6]:
        return cw_12.still_for()
    if sq == sq_pickup_adds[7]:
        return cw_13.still_for()
    if sq == sq_pickup_adds[8]:
        return cw_14.still_for()
    if sq == sq_pickup_adds[9]:
        return cw_15.still_for()
    if sq == sq_pickup_adds[10]:
        return cw_16.still_for()
    if sq == sq_pickup_adds[11]:
        return cw_17.still_for()
    if sq == sq_deliver_adds[0]:
        return cw_18.still_for()
    if sq == sq_deliver_adds[1]:
        return cw_19.still_for()
    if sq == sq_deliver_adds[2]:
        return cw_20.still_for()
    if sq == sq_deliver_adds[3]:
        return cw_21.still_for()
    if sq == sq_deliver_adds[4]:
        return cw_22.still_for()
    if sq == sq_deliver_adds[5]:
        return cw_23.still_for()
    if sq == sq_deliver_adds[6]:
        return cw_24.still_for()
    if sq == sq_deliver_adds[7]:
        return cw_25.still_for()
    if sq == sq_deliver_adds[8]:
        return cw_26.still_for()
    if sq == sq_deliver_adds[9]:
        return cw_27.still_for()
    if sq == sq_deliver_adds[10]:
        return cw_28.still_for()
    if sq == sq_deliver_adds[11]:
        return cw_29.still_for()
    if sq == sq_third_stage_adds[0]:
        return cw_30.still_for()
    if sq == sq_third_stage_adds[1]:
        return cw_31.still_for()
    if sq == sq_third_stage_adds[2]:
        return cw_32.still_for()
    if sq == sq_third_stage_adds[3]:
        return cw_33.still_for()
    if sq == sq_third_stage_adds[4]:
        return cw_34.still_for()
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

# The beam and the pit floor are at position 1 when one run of the live capture creates them (capture). The beam's on and off
# with each relay is not written (our relays are all open at once); the floor's drop at the end is not written, so that nobody
# is dropped.
def show_arena():
    d_beam.set_device_position(1)
    d_pit_floor.set_device_position(1)

def arm_reveal():
    # Armed before anything waits on it: nothing else resets this trigger, and a trigger nobody armed is never reported (ours).
    pt_reveal_boss.reset()

def revealed():
    return pt_reveal_boss.is_triggered()

def begin_pickup():
    sc_pickup.wake()

script sc_pickup():
    fight([sq_initial_pickup_adds, sq_sniper0], [sq_initial_harpies])
    fight([], [sq_pickup_adds])
    pickup_done = true

def pickup_cleared():
    return pickup_done

def arm_relays():
    for c in [pf_carry_90_270, pf_carry_90_180, pf_carry_180_90, pf_carry_180_270, pf_carry_270_90, pf_carry_270_180]:
        c.arm()

def relays_used():
    for c in [pf_carry_90_270, pf_carry_90_180, pf_carry_180_90, pf_carry_180_270, pf_carry_270_90, pf_carry_270_180]:
        if not c.used():
            return false
    return true

def begin_deliver():
    sc_deliver.wake()

script sc_deliver():
    fight([], [sq_deliver_adds])
    fight([], [sq_third_stage_adds])
    deliver_done = true

def deliver_cleared():
    return deliver_done

def begin_boss():
    sc_boss.wake()

script sc_boss():
    place_squads([sq_boss], [])
    wait_fall(sq_boss__ultra_harpy)
    boss_done = true

def boss_cleared():
    return boss_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_initial_pickup_adds.area_entered()

# volume switches as a recording of the original does them
def zones_arena():
    t_kv_10.deactivate()
    t_kv_20.deactivate()
    t_kv_30.deactivate()
    t_kv_40.deactivate()
    t_kv_50.deactivate()
    t_kv_60.deactivate()
    t_kv_70.deactivate()
    t_kv_80.deactivate()
    t_kv_90.deactivate()
    t_kv_100.deactivate()
    t_kv_110.deactivate()
    t_kv_120.deactivate()
    t_kv_130.deactivate()
    t_kv_140.deactivate()
    t_kv_150.deactivate()
    t_kv_160.deactivate()
    t_kv_170.deactivate()
    t_kv_180.deactivate()
    t_kv_190.deactivate()
    t_kv_200.deactivate()
    t_kv_210.deactivate()
    t_kv_220.deactivate()
    t_kv_230.deactivate()
    t_kv_240.deactivate()
    t_kv_250.deactivate()
    t_kv_260.deactivate()
    t_kv_270.deactivate()

# volume switches as a recording of the original does them
def zones_pickup():
    t_kv_center.deactivate()

# volume switches as a recording of the original does them
def zones_end():
    t_kv_stairs.deactivate()
