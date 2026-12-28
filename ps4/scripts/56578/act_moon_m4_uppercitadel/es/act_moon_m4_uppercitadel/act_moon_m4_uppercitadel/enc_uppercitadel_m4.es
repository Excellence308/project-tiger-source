# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_moon_m4_uppercitadel\act_moon_m4_uppercitadel\enc_uppercitadel_m4.es
#
# The Upper Citadel: the encounter of phase_m4_uppercitadel and phase_m4_uppercitadel_darkness, in
# the bundle enc_uppercitadel_m4 (slice set 96). The overlook's anchor (with a knight) and
# supports, the chain room's anchor (with a wizard), melee and support squads and its four waves,
# and the sword prefab (sp_shared_uppercitadel_simple and the encounter's AI objectives are not
# written). The overlook's and the chain room's own squads, their tasks and when they are placed
# are from one run of the live capture (Xbox 360, build 51539); sq_overlook_support4, which that
# run never places, is not placed. The waves are authored from the row names, and their order is
# ours (the rows say none). Not written: the doors and gate locks (objects), the relic container
# (om_relic_container and its volume), the wizard's spawn performance, the kill volumes, the squad
# groups (the rows list no children), the overlook exit volume and the sword's shatter hop-on.

@activity_bundle("enc_uppercitadel_m4")
bool overlook_done = false
bool chainroom_done = false
bool clear_announced = false
trigger_volume tv_chainroom_pool_approach
player_trigger pt_chainroom_pool_approach bind(tv_chainroom_pool_approach)
squad sq_overlook_support1
objective obj_uppercitadel_m4
squad sq_overlook_support3
squad sq_chainroom_melee1
squad sq_chainroom_melee2
squad sq_chainroom_support1
squad sq_chainroom_support2
squad sq_chainroom_support3
squad sq_chainroom_support4
squad sq_overlook_anchor1
squad sq_chainroom_anchor1
objective obj_uppercitadel_m4_w0
squad sq_chainroom_wave0_melee1
squad sq_chainroom_wave0_melee2
squad sq_chainroom_wave0_melee3
squad sq_chainroom_wave0_melee4
squad sq_chainroom_wave0_melee5
squad sq_chainroom_wave0_support1
squad sq_chainroom_wave0_support2
squad sq_chainroom_wave0_support3
squad sq_chainroom_wave0_support4
objective obj_uppercitadel_m4_w1
squad sq_chainroom_wave1_major1
squad sq_chainroom_wave1_melee1
squad sq_chainroom_wave1_melee2
squad sq_chainroom_wave1_melee3
objective obj_uppercitadel_m4_w2
squad sq_chainroom_wave2_major1
squad sq_chainroom_wave2_support1
squad sq_chainroom_wave2_support2
squad sq_chainroom_wave2_support3
objective obj_uppercitadel_m4_w3
squad sq_chainroom_wave3_major1
squad sq_chainroom_wave3_melee1
squad sq_chainroom_wave3_melee2
squad sq_chainroom_wave3_melee3
squad sq_chainroom_wave3_support1
squad sq_chainroom_wave3_support2
squad sq_chainroom_wave3_support3
object o_gate_lock01
object o_gate_lock02
object o_gate_lock03
act_moon_m4_uppercitadel_relic pf_sword_relic
act_moon_m4_uppercitadel_squadwait cw_0
act_moon_m4_uppercitadel_squadwait cw_1
act_moon_m4_uppercitadel_squadwait cw_2
act_moon_m4_uppercitadel_squadwait cw_3
act_moon_m4_uppercitadel_squadwait cw_4
act_moon_m4_uppercitadel_squadwait cw_5
act_moon_m4_uppercitadel_squadwait cw_6
act_moon_m4_uppercitadel_squadwait cw_7
act_moon_m4_uppercitadel_squadwait cw_8
act_moon_m4_uppercitadel_squadwait cw_9
act_moon_m4_uppercitadel_squadwait cw_10
act_moon_m4_uppercitadel_squadwait cw_11
act_moon_m4_uppercitadel_squadwait cw_12
act_moon_m4_uppercitadel_squadwait cw_13
act_moon_m4_uppercitadel_squadwait cw_14
act_moon_m4_uppercitadel_squadwait cw_15
act_moon_m4_uppercitadel_squadwait cw_16
act_moon_m4_uppercitadel_squadwait cw_17
act_moon_m4_uppercitadel_squadwait cw_18
act_moon_m4_uppercitadel_squadwait cw_19
act_moon_m4_uppercitadel_squadwait cw_20
act_moon_m4_uppercitadel_squadwait cw_21
act_moon_m4_uppercitadel_squadwait cw_22
act_moon_m4_uppercitadel_squadwait cw_23
act_moon_m4_uppercitadel_squadwait cw_24
act_moon_m4_uppercitadel_squadwait cw_25
act_moon_m4_uppercitadel_squadwait cw_26
act_moon_m4_uppercitadel_squadwait cw_27
act_moon_m4_uppercitadel_squadwait cw_28
act_moon_m4_uppercitadel_squadwait cw_29
act_moon_m4_uppercitadel_squadwait cw_30
act_moon_m4_uppercitadel_squadwait cw_31
act_moon_m4_uppercitadel_squadwait cw_32
act_moon_m4_uppercitadel_squadwait cw_33
encounter_handle bundle_861cc3e2  # recorded sequences

def arm_squad(sq):
    pass

# The wait on a squad (ours, see act_moon_m4_uppercitadel_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_overlook_support1:
        cw_0.mark()
    if sq == sq_overlook_support3:
        cw_1.mark()
    if sq == sq_chainroom_melee1:
        cw_2.mark()
    if sq == sq_chainroom_melee2:
        cw_3.mark()
    if sq == sq_chainroom_support1:
        cw_4.mark()
    if sq == sq_chainroom_support2:
        cw_5.mark()
    if sq == sq_chainroom_support3:
        cw_6.mark()
    if sq == sq_chainroom_support4:
        cw_7.mark()
    if sq == sq_overlook_anchor1:
        cw_8.mark()
    if sq == sq_chainroom_anchor1:
        cw_9.mark()
    if sq == sq_chainroom_wave0_melee1:
        cw_10.mark()
    if sq == sq_chainroom_wave0_melee2:
        cw_11.mark()
    if sq == sq_chainroom_wave0_melee3:
        cw_12.mark()
    if sq == sq_chainroom_wave0_melee4:
        cw_13.mark()
    if sq == sq_chainroom_wave0_melee5:
        cw_14.mark()
    if sq == sq_chainroom_wave0_support1:
        cw_15.mark()
    if sq == sq_chainroom_wave0_support2:
        cw_16.mark()
    if sq == sq_chainroom_wave0_support3:
        cw_17.mark()
    if sq == sq_chainroom_wave0_support4:
        cw_18.mark()
    if sq == sq_chainroom_wave1_major1:
        cw_19.mark()
    if sq == sq_chainroom_wave1_melee1:
        cw_20.mark()
    if sq == sq_chainroom_wave1_melee2:
        cw_21.mark()
    if sq == sq_chainroom_wave1_melee3:
        cw_22.mark()
    if sq == sq_chainroom_wave2_major1:
        cw_23.mark()
    if sq == sq_chainroom_wave2_support1:
        cw_24.mark()
    if sq == sq_chainroom_wave2_support2:
        cw_25.mark()
    if sq == sq_chainroom_wave2_support3:
        cw_26.mark()
    if sq == sq_chainroom_wave3_major1:
        cw_27.mark()
    if sq == sq_chainroom_wave3_melee1:
        cw_28.mark()
    if sq == sq_chainroom_wave3_melee2:
        cw_29.mark()
    if sq == sq_chainroom_wave3_melee3:
        cw_30.mark()
    if sq == sq_chainroom_wave3_support1:
        cw_31.mark()
    if sq == sq_chainroom_wave3_support2:
        cw_32.mark()
    if sq == sq_chainroom_wave3_support3:
        cw_33.mark()
    pass

def squad_gone(sq):
    if sq == sq_overlook_support1:
        return cw_0.gone(sq_overlook_support1, "sq_overlook_support1", false, "")
    if sq == sq_overlook_support3:
        return cw_1.gone(sq_overlook_support3, "sq_overlook_support3", false, "")
    if sq == sq_chainroom_melee1:
        return cw_2.gone(sq_chainroom_melee1, "sq_chainroom_melee1", false, "")
    if sq == sq_chainroom_melee2:
        return cw_3.gone(sq_chainroom_melee2, "sq_chainroom_melee2", false, "")
    if sq == sq_chainroom_support1:
        return cw_4.gone(sq_chainroom_support1, "sq_chainroom_support1", false, "")
    if sq == sq_chainroom_support2:
        return cw_5.gone(sq_chainroom_support2, "sq_chainroom_support2", false, "")
    if sq == sq_chainroom_support3:
        return cw_6.gone(sq_chainroom_support3, "sq_chainroom_support3", false, "")
    if sq == sq_chainroom_support4:
        return cw_7.gone(sq_chainroom_support4, "sq_chainroom_support4", false, "")
    if sq == sq_overlook_anchor1:
        return cw_8.gone(sq_overlook_anchor1, "sq_overlook_anchor1", false, "")
    if sq == sq_chainroom_anchor1:
        return cw_9.gone(sq_chainroom_anchor1, "sq_chainroom_anchor1", false, "")
    if sq == sq_chainroom_wave0_melee1:
        return cw_10.gone(sq_chainroom_wave0_melee1, "sq_chainroom_wave0_melee1", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave0_melee2:
        return cw_11.gone(sq_chainroom_wave0_melee2, "sq_chainroom_wave0_melee2", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave0_melee3:
        return cw_12.gone(sq_chainroom_wave0_melee3, "sq_chainroom_wave0_melee3", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave0_melee4:
        return cw_13.gone(sq_chainroom_wave0_melee4, "sq_chainroom_wave0_melee4", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave0_melee5:
        return cw_14.gone(sq_chainroom_wave0_melee5, "sq_chainroom_wave0_melee5", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave0_support1:
        return cw_15.gone(sq_chainroom_wave0_support1, "sq_chainroom_wave0_support1", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave0_support2:
        return cw_16.gone(sq_chainroom_wave0_support2, "sq_chainroom_wave0_support2", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave0_support3:
        return cw_17.gone(sq_chainroom_wave0_support3, "sq_chainroom_wave0_support3", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave0_support4:
        return cw_18.gone(sq_chainroom_wave0_support4, "sq_chainroom_wave0_support4", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave1_major1:
        return cw_19.gone(sq_chainroom_wave1_major1, "sq_chainroom_wave1_major1", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave1_melee1:
        return cw_20.gone(sq_chainroom_wave1_melee1, "sq_chainroom_wave1_melee1", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave1_melee2:
        return cw_21.gone(sq_chainroom_wave1_melee2, "sq_chainroom_wave1_melee2", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave1_melee3:
        return cw_22.gone(sq_chainroom_wave1_melee3, "sq_chainroom_wave1_melee3", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave2_major1:
        return cw_23.gone(sq_chainroom_wave2_major1, "sq_chainroom_wave2_major1", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave2_support1:
        return cw_24.gone(sq_chainroom_wave2_support1, "sq_chainroom_wave2_support1", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave2_support2:
        return cw_25.gone(sq_chainroom_wave2_support2, "sq_chainroom_wave2_support2", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave2_support3:
        return cw_26.gone(sq_chainroom_wave2_support3, "sq_chainroom_wave2_support3", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave3_major1:
        return cw_27.gone(sq_chainroom_wave3_major1, "sq_chainroom_wave3_major1", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave3_melee1:
        return cw_28.gone(sq_chainroom_wave3_melee1, "sq_chainroom_wave3_melee1", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave3_melee2:
        return cw_29.gone(sq_chainroom_wave3_melee2, "sq_chainroom_wave3_melee2", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave3_melee3:
        return cw_30.gone(sq_chainroom_wave3_melee3, "sq_chainroom_wave3_melee3", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave3_support1:
        return cw_31.gone(sq_chainroom_wave3_support1, "sq_chainroom_wave3_support1", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave3_support2:
        return cw_32.gone(sq_chainroom_wave3_support2, "sq_chainroom_wave3_support2", true, "in the last fight of this world, before its end")
    if sq == sq_chainroom_wave3_support3:
        return cw_33.gone(sq_chainroom_wave3_support3, "sq_chainroom_wave3_support3", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_overlook_support1, "sq_overlook_support1", false, "") or held
        held = cw_1.observe(sq_overlook_support3, "sq_overlook_support3", false, "") or held
        if clear_announced:
            held = cw_2.observe(sq_chainroom_melee1, "sq_chainroom_melee1", false, "") or held
        if clear_announced:
            held = cw_3.observe(sq_chainroom_melee2, "sq_chainroom_melee2", false, "") or held
        if clear_announced:
            held = cw_4.observe(sq_chainroom_support1, "sq_chainroom_support1", false, "") or held
        if clear_announced:
            held = cw_5.observe(sq_chainroom_support2, "sq_chainroom_support2", false, "") or held
        if clear_announced:
            held = cw_6.observe(sq_chainroom_support3, "sq_chainroom_support3", false, "") or held
        if clear_announced:
            held = cw_7.observe(sq_chainroom_support4, "sq_chainroom_support4", false, "") or held
        held = cw_8.observe(sq_overlook_anchor1, "sq_overlook_anchor1", false, "") or held
        if clear_announced:
            held = cw_9.observe(sq_chainroom_anchor1, "sq_chainroom_anchor1", false, "") or held
        held = cw_10.observe(sq_chainroom_wave0_melee1, "sq_chainroom_wave0_melee1", true, "in the last fight of this world, before its end") or held
        held = cw_11.observe(sq_chainroom_wave0_melee2, "sq_chainroom_wave0_melee2", true, "in the last fight of this world, before its end") or held
        held = cw_12.observe(sq_chainroom_wave0_melee3, "sq_chainroom_wave0_melee3", true, "in the last fight of this world, before its end") or held
        held = cw_13.observe(sq_chainroom_wave0_melee4, "sq_chainroom_wave0_melee4", true, "in the last fight of this world, before its end") or held
        held = cw_14.observe(sq_chainroom_wave0_melee5, "sq_chainroom_wave0_melee5", true, "in the last fight of this world, before its end") or held
        held = cw_15.observe(sq_chainroom_wave0_support1, "sq_chainroom_wave0_support1", true, "in the last fight of this world, before its end") or held
        held = cw_16.observe(sq_chainroom_wave0_support2, "sq_chainroom_wave0_support2", true, "in the last fight of this world, before its end") or held
        held = cw_17.observe(sq_chainroom_wave0_support3, "sq_chainroom_wave0_support3", true, "in the last fight of this world, before its end") or held
        held = cw_18.observe(sq_chainroom_wave0_support4, "sq_chainroom_wave0_support4", true, "in the last fight of this world, before its end") or held
        held = cw_19.observe(sq_chainroom_wave1_major1, "sq_chainroom_wave1_major1", true, "in the last fight of this world, before its end") or held
        held = cw_20.observe(sq_chainroom_wave1_melee1, "sq_chainroom_wave1_melee1", true, "in the last fight of this world, before its end") or held
        held = cw_21.observe(sq_chainroom_wave1_melee2, "sq_chainroom_wave1_melee2", true, "in the last fight of this world, before its end") or held
        held = cw_22.observe(sq_chainroom_wave1_melee3, "sq_chainroom_wave1_melee3", true, "in the last fight of this world, before its end") or held
        held = cw_23.observe(sq_chainroom_wave2_major1, "sq_chainroom_wave2_major1", true, "in the last fight of this world, before its end") or held
        held = cw_24.observe(sq_chainroom_wave2_support1, "sq_chainroom_wave2_support1", true, "in the last fight of this world, before its end") or held
        held = cw_25.observe(sq_chainroom_wave2_support2, "sq_chainroom_wave2_support2", true, "in the last fight of this world, before its end") or held
        held = cw_26.observe(sq_chainroom_wave2_support3, "sq_chainroom_wave2_support3", true, "in the last fight of this world, before its end") or held
        held = cw_27.observe(sq_chainroom_wave3_major1, "sq_chainroom_wave3_major1", true, "in the last fight of this world, before its end") or held
        held = cw_28.observe(sq_chainroom_wave3_melee1, "sq_chainroom_wave3_melee1", true, "in the last fight of this world, before its end") or held
        held = cw_29.observe(sq_chainroom_wave3_melee2, "sq_chainroom_wave3_melee2", true, "in the last fight of this world, before its end") or held
        held = cw_30.observe(sq_chainroom_wave3_melee3, "sq_chainroom_wave3_melee3", true, "in the last fight of this world, before its end") or held
        held = cw_31.observe(sq_chainroom_wave3_support1, "sq_chainroom_wave3_support1", true, "in the last fight of this world, before its end") or held
        held = cw_32.observe(sq_chainroom_wave3_support2, "sq_chainroom_wave3_support2", true, "in the last fight of this world, before its end") or held
        held = cw_33.observe(sq_chainroom_wave3_support3, "sq_chainroom_wave3_support3", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_moon_m4_uppercitadel: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending() or cw_30.pending() or cw_31.pending() or cw_32.pending() or cw_33.pending():
            if idle_after([sq_overlook_support1, sq_overlook_support3, sq_chainroom_melee1, sq_chainroom_melee2, sq_chainroom_support1, sq_chainroom_support2, sq_chainroom_support3, sq_chainroom_support4, sq_overlook_anchor1, sq_chainroom_anchor1, sq_chainroom_wave0_melee1, sq_chainroom_wave0_melee2, sq_chainroom_wave0_melee3, sq_chainroom_wave0_melee4, sq_chainroom_wave0_melee5, sq_chainroom_wave0_support1, sq_chainroom_wave0_support2, sq_chainroom_wave0_support3, sq_chainroom_wave0_support4, sq_chainroom_wave1_major1, sq_chainroom_wave1_melee1, sq_chainroom_wave1_melee2, sq_chainroom_wave1_melee3, sq_chainroom_wave2_major1, sq_chainroom_wave2_support1, sq_chainroom_wave2_support2, sq_chainroom_wave2_support3, sq_chainroom_wave3_major1, sq_chainroom_wave3_melee1, sq_chainroom_wave3_melee2, sq_chainroom_wave3_melee3, sq_chainroom_wave3_support1, sq_chainroom_wave3_support2, sq_chainroom_wave3_support3], []) > 0:
                cw_0.give_up("sq_overlook_support1", sq_overlook_support1, true)
                cw_1.give_up("sq_overlook_support3", sq_overlook_support3, true)
                cw_2.give_up("sq_chainroom_melee1", sq_chainroom_melee1, false)
                cw_3.give_up("sq_chainroom_melee2", sq_chainroom_melee2, false)
                cw_4.give_up("sq_chainroom_support1", sq_chainroom_support1, true)
                cw_5.give_up("sq_chainroom_support2", sq_chainroom_support2, true)
                cw_6.give_up("sq_chainroom_support3", sq_chainroom_support3, true)
                cw_7.give_up("sq_chainroom_support4", sq_chainroom_support4, true)
                cw_8.give_up("sq_overlook_anchor1", sq_overlook_anchor1, true)
                cw_9.give_up("sq_chainroom_anchor1", sq_chainroom_anchor1, true)
                cw_10.give_up("sq_chainroom_wave0_melee1", sq_chainroom_wave0_melee1, true)
                cw_11.give_up("sq_chainroom_wave0_melee2", sq_chainroom_wave0_melee2, true)
                cw_12.give_up("sq_chainroom_wave0_melee3", sq_chainroom_wave0_melee3, false)
                cw_13.give_up("sq_chainroom_wave0_melee4", sq_chainroom_wave0_melee4, true)
                cw_14.give_up("sq_chainroom_wave0_melee5", sq_chainroom_wave0_melee5, true)
                cw_15.give_up("sq_chainroom_wave0_support1", sq_chainroom_wave0_support1, true)
                cw_16.give_up("sq_chainroom_wave0_support2", sq_chainroom_wave0_support2, false)
                cw_17.give_up("sq_chainroom_wave0_support3", sq_chainroom_wave0_support3, true)
                cw_18.give_up("sq_chainroom_wave0_support4", sq_chainroom_wave0_support4, true)
                cw_19.give_up("sq_chainroom_wave1_major1", sq_chainroom_wave1_major1, true)
                cw_20.give_up("sq_chainroom_wave1_melee1", sq_chainroom_wave1_melee1, false)
                cw_21.give_up("sq_chainroom_wave1_melee2", sq_chainroom_wave1_melee2, true)
                cw_22.give_up("sq_chainroom_wave1_melee3", sq_chainroom_wave1_melee3, true)
                cw_23.give_up("sq_chainroom_wave2_major1", sq_chainroom_wave2_major1, true)
                cw_24.give_up("sq_chainroom_wave2_support1", sq_chainroom_wave2_support1, true)
                cw_25.give_up("sq_chainroom_wave2_support2", sq_chainroom_wave2_support2, true)
                cw_26.give_up("sq_chainroom_wave2_support3", sq_chainroom_wave2_support3, false)
                cw_27.give_up("sq_chainroom_wave3_major1", sq_chainroom_wave3_major1, true)
                cw_28.give_up("sq_chainroom_wave3_melee1", sq_chainroom_wave3_melee1, true)
                cw_29.give_up("sq_chainroom_wave3_melee2", sq_chainroom_wave3_melee2, true)
                cw_30.give_up("sq_chainroom_wave3_melee3", sq_chainroom_wave3_melee3, false)
                cw_31.give_up("sq_chainroom_wave3_support1", sq_chainroom_wave3_support1, true)
                cw_32.give_up("sq_chainroom_wave3_support2", sq_chainroom_wave3_support2, true)
                cw_33.give_up("sq_chainroom_wave3_support3", sq_chainroom_wave3_support3, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_overlook_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_overlook_support3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_support2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_support3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_support4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_overlook_anchor1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_anchor1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_wave0_melee1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_wave0_melee2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_wave0_melee4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_wave0_melee5:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_wave0_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_wave0_support3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_wave0_support4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_wave1_major1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_wave1_melee2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_wave1_melee3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_wave2_major1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_wave2_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_wave2_support2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_wave3_major1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_wave3_melee1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_wave3_melee2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_wave3_support1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_wave3_support2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_chainroom_wave3_support3:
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
    if sq == sq_overlook_support1:
        return cw_0.still_for()
    if sq == sq_overlook_support3:
        return cw_1.still_for()
    if sq == sq_chainroom_melee1:
        return cw_2.still_for()
    if sq == sq_chainroom_melee2:
        return cw_3.still_for()
    if sq == sq_chainroom_support1:
        return cw_4.still_for()
    if sq == sq_chainroom_support2:
        return cw_5.still_for()
    if sq == sq_chainroom_support3:
        return cw_6.still_for()
    if sq == sq_chainroom_support4:
        return cw_7.still_for()
    if sq == sq_overlook_anchor1:
        return cw_8.still_for()
    if sq == sq_chainroom_anchor1:
        return cw_9.still_for()
    if sq == sq_chainroom_wave0_melee1:
        return cw_10.still_for()
    if sq == sq_chainroom_wave0_melee2:
        return cw_11.still_for()
    if sq == sq_chainroom_wave0_melee3:
        return cw_12.still_for()
    if sq == sq_chainroom_wave0_melee4:
        return cw_13.still_for()
    if sq == sq_chainroom_wave0_melee5:
        return cw_14.still_for()
    if sq == sq_chainroom_wave0_support1:
        return cw_15.still_for()
    if sq == sq_chainroom_wave0_support2:
        return cw_16.still_for()
    if sq == sq_chainroom_wave0_support3:
        return cw_17.still_for()
    if sq == sq_chainroom_wave0_support4:
        return cw_18.still_for()
    if sq == sq_chainroom_wave1_major1:
        return cw_19.still_for()
    if sq == sq_chainroom_wave1_melee1:
        return cw_20.still_for()
    if sq == sq_chainroom_wave1_melee2:
        return cw_21.still_for()
    if sq == sq_chainroom_wave1_melee3:
        return cw_22.still_for()
    if sq == sq_chainroom_wave2_major1:
        return cw_23.still_for()
    if sq == sq_chainroom_wave2_support1:
        return cw_24.still_for()
    if sq == sq_chainroom_wave2_support2:
        return cw_25.still_for()
    if sq == sq_chainroom_wave2_support3:
        return cw_26.still_for()
    if sq == sq_chainroom_wave3_major1:
        return cw_27.still_for()
    if sq == sq_chainroom_wave3_melee1:
        return cw_28.still_for()
    if sq == sq_chainroom_wave3_melee2:
        return cw_29.still_for()
    if sq == sq_chainroom_wave3_melee3:
        return cw_30.still_for()
    if sq == sq_chainroom_wave3_support1:
        return cw_31.still_for()
    if sq == sq_chainroom_wave3_support2:
        return cw_32.still_for()
    if sq == sq_chainroom_wave3_support3:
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

# stand-in (ours): opened when the area's objective starts; the trigger is not in the rows
def open_doors():
    o_gate_lock01.create()
    o_gate_lock01.set_device_position(1)
    o_gate_lock02.create()
    o_gate_lock02.set_device_position(1)
    o_gate_lock03.create()
    o_gate_lock03.set_device_position(1)

def begin_overlook():
    sc_overlook.wake()

# Squads, tasks, the 5 s and the pool approach: one run of the live capture. Ours: the anchor also comes once the others are down,
# and the step ends when all have fallen.
script sc_overlook():
    pt_chainroom_pool_approach.reset()
    sq_overlook_support1.set_objective(obj_uppercitadel_m4)
    sq_overlook_support1.set_task("0xA5A04008")
    carry_mark(sq_overlook_support1)
    sq_overlook_support1.place()
    sq_overlook_support3.set_objective(obj_uppercitadel_m4)
    sq_overlook_support3.set_task("0xA5A0400A")
    carry_mark(sq_overlook_support3)
    sq_overlook_support3.place()
    sq_chainroom_melee1.set_objective(obj_uppercitadel_m4)
    sq_chainroom_melee1.set_task("0x25436735")
    carry_mark(sq_chainroom_melee1)
    sq_chainroom_melee1.place()
    sq_chainroom_melee2.set_objective(obj_uppercitadel_m4)
    sq_chainroom_melee2.set_task("0x25436735")
    carry_mark(sq_chainroom_melee2)
    sq_chainroom_melee2.place()
    sq_chainroom_support1.set_objective(obj_uppercitadel_m4)
    sq_chainroom_support1.set_task("0xCC745A08")
    carry_mark(sq_chainroom_support1)
    sq_chainroom_support1.place()
    sq_chainroom_support2.set_objective(obj_uppercitadel_m4)
    sq_chainroom_support2.set_task("0x7D237AE7")
    carry_mark(sq_chainroom_support2)
    sq_chainroom_support2.place()
    sq_chainroom_support3.set_objective(obj_uppercitadel_m4)
    sq_chainroom_support3.set_task("0xFA914CCB")
    carry_mark(sq_chainroom_support3)
    sq_chainroom_support3.place()
    sq_chainroom_support4.set_objective(obj_uppercitadel_m4)
    sq_chainroom_support4.set_task("0x4AA815B4")
    carry_mark(sq_chainroom_support4)
    sq_chainroom_support4.place()
    sleep(5)
    sq_overlook_anchor1.set_objective(obj_uppercitadel_m4)
    sq_overlook_anchor1.set_task("0xA6DEBB1A")
    carry_mark(sq_overlook_anchor1)
    sq_overlook_anchor1.place()
    sleep_until(pt_chainroom_pool_approach.is_triggered() or squads_dead([sq_overlook_support1, sq_overlook_support3, sq_chainroom_melee1, sq_chainroom_melee2, sq_chainroom_support1, sq_chainroom_support2, sq_chainroom_support3, sq_chainroom_support4, sq_overlook_anchor1], []))
    sq_chainroom_anchor1.set_objective(obj_uppercitadel_m4)
    sq_chainroom_anchor1.set_task("0x0832341E")
    carry_mark(sq_chainroom_anchor1)
    sq_chainroom_anchor1.place()
    sleep_until(squads_dead([sq_overlook_support1, sq_overlook_support3, sq_chainroom_melee1, sq_chainroom_melee2, sq_chainroom_support1, sq_chainroom_support2, sq_chainroom_support3, sq_chainroom_support4, sq_overlook_anchor1, sq_chainroom_anchor1], []))
    overlook_done = true

# the chain room's squads count towards "never reported" from here (act_moon_m4_uppercitadel_squadwait.esu)
def count_chainroom():
    clear_announced = true

def overlook_cleared():
    return overlook_done

def arm_relic():
    pf_sword_relic.arm()

def relic_held():
    return pf_sword_relic.held()

def begin_chainroom():
    sc_chainroom.wake()

# The four waves, one after the other, each on its own objective (the capture).
script sc_chainroom():
    sq_chainroom_wave0_melee1.set_objective(obj_uppercitadel_m4_w0)
    sq_chainroom_wave0_melee2.set_objective(obj_uppercitadel_m4_w0)
    sq_chainroom_wave0_melee3.set_objective(obj_uppercitadel_m4_w0)
    sq_chainroom_wave0_melee4.set_objective(obj_uppercitadel_m4_w0)
    sq_chainroom_wave0_melee5.set_objective(obj_uppercitadel_m4_w0)
    sq_chainroom_wave0_support1.set_objective(obj_uppercitadel_m4_w0)
    sq_chainroom_wave0_support2.set_objective(obj_uppercitadel_m4_w0)
    sq_chainroom_wave0_support3.set_objective(obj_uppercitadel_m4_w0)
    sq_chainroom_wave0_support4.set_objective(obj_uppercitadel_m4_w0)
    fight([sq_chainroom_wave0_melee1, sq_chainroom_wave0_melee2, sq_chainroom_wave0_melee3, sq_chainroom_wave0_melee4, sq_chainroom_wave0_melee5, sq_chainroom_wave0_support1, sq_chainroom_wave0_support2, sq_chainroom_wave0_support3, sq_chainroom_wave0_support4], [])
    sq_chainroom_wave1_major1.set_objective(obj_uppercitadel_m4_w1)
    sq_chainroom_wave1_melee1.set_objective(obj_uppercitadel_m4_w1)
    sq_chainroom_wave1_melee2.set_objective(obj_uppercitadel_m4_w1)
    sq_chainroom_wave1_melee3.set_objective(obj_uppercitadel_m4_w1)
    fight([sq_chainroom_wave1_major1, sq_chainroom_wave1_melee1, sq_chainroom_wave1_melee2, sq_chainroom_wave1_melee3], [])
    sq_chainroom_wave2_major1.set_objective(obj_uppercitadel_m4_w2)
    sq_chainroom_wave2_support1.set_objective(obj_uppercitadel_m4_w2)
    sq_chainroom_wave2_support2.set_objective(obj_uppercitadel_m4_w2)
    sq_chainroom_wave2_support3.set_objective(obj_uppercitadel_m4_w2)
    fight([sq_chainroom_wave2_major1, sq_chainroom_wave2_support1, sq_chainroom_wave2_support2, sq_chainroom_wave2_support3], [])
    sq_chainroom_wave3_major1.set_objective(obj_uppercitadel_m4_w3)
    sq_chainroom_wave3_melee1.set_objective(obj_uppercitadel_m4_w3)
    sq_chainroom_wave3_melee2.set_objective(obj_uppercitadel_m4_w3)
    sq_chainroom_wave3_melee3.set_objective(obj_uppercitadel_m4_w3)
    sq_chainroom_wave3_support1.set_objective(obj_uppercitadel_m4_w3)
    sq_chainroom_wave3_support2.set_objective(obj_uppercitadel_m4_w3)
    sq_chainroom_wave3_support3.set_objective(obj_uppercitadel_m4_w3)
    fight([sq_chainroom_wave3_major1, sq_chainroom_wave3_melee1, sq_chainroom_wave3_melee2, sq_chainroom_wave3_melee3, sq_chainroom_wave3_support1, sq_chainroom_wave3_support2, sq_chainroom_wave3_support3], [])
    chainroom_done = true

def chainroom_cleared():
    return chainroom_done

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_overlook_support1.area_passed()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(sq_chainroom_wave1_melee2.was_reported_alive())
    sleep(2.9)
    bundle_861cc3e2.seq_d_upperc_prince_arrive_s01.cue_start()

@startup()
script seq_cue_2():
    sleep_until(sq_chainroom_support1.was_reported_alive())
    sleep_until(sq_chainroom_support1.alive_count() == 0)
    sleep(1.4)
    bundle_861cc3e2.seq_m_climax_s01.cue_mask(1)
    bundle_861cc3e2.seq_m_climax_s01.cue_start()

@startup()
script seq_cue_3():
    sleep_until(sq_chainroom_wave0_support3.was_reported_alive())
    sleep_until(sq_chainroom_wave0_support3.alive_count() == 0)
    sleep(1.7)
    bundle_861cc3e2.seq_m_climax_s01.cue_mask(15)

@startup()
script seq_cue_4():
    sleep_until(sq_chainroom_wave3_support1.was_reported_alive())
    bundle_861cc3e2.seq_m_climax_s01.cue_mask(31)

@startup()
script seq_cue_5():
    sleep_until(sq_chainroom_wave0_melee1.was_reported_alive())
    sleep(1)
    bundle_861cc3e2.seq_m_climax_s01.cue_mask(7)
# end of recorded sequences
