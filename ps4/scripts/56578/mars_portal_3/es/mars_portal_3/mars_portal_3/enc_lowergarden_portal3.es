# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mars_portal_3\mars_portal_3\enc_lowergarden_portal3.es
#
# The lower garden: the encounter of phase_lowergarden. The harpies and snipers, then the wave
# prefabs in the order of their names, the last wave_boss. Order, grouping and limits are
# stand-ins.

@activity_bundle("enc_lowergarden_portal3")
bool lower_done = false
trigger_volume tv_gate
player_trigger pt_gate bind(tv_gate)
squad sq_harpy_right
squad sq_harpy_left
squad sq_sniper_right
squad sq_sniper_left
objective obj_lowergarden_portal3
object o_lowergarden_door
mars_portal_3_wave smp_lower1
mars_portal_3_wave smp_lower2
mars_portal_3_wave smp_lower3
mars_portal_3_wave smp_lower4
mars_portal_3_wave smp_lower5
mars_portal_3_wave cloud_sniper1
mars_portal_3_wave cloud_sniper2
mars_portal_3_wave cloud_sniper3
mars_portal_3_wave cloud_sniper4
mars_portal_3_wave cloud_sniper5
mars_portal_3_wave vexcloud_lowgarden
mars_portal_3_wave wave_1_back
mars_portal_3_wave wave_1_front
mars_portal_3_wave wave_1_front_1
mars_portal_3_wave wave_2_front
mars_portal_3_wave wave_2_top
mars_portal_3_wave wave_2_top_1
mars_portal_3_wave wave_2_harpy1
mars_portal_3_wave wave_2_harpy2
mars_portal_3_wave wave_3_back
mars_portal_3_wave wave_3_harpy1
mars_portal_3_wave wave_3_harpy2
mars_portal_3_wave cloud_hydra_top
mars_portal_3_wave cloud_hydra_left
mars_portal_3_wave cloud_hydra_right
mars_portal_3_wave cloud_hydra_front
mars_portal_3_wave wave_boss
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
mars_portal_3_squadwait cw_29
mars_portal_3_squadwait cw_30

def arm_squad(sq):
    sq.set_objective(obj_lowergarden_portal3)

# The wait on a squad (ours, see mars_portal_3_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_harpy_right:
        cw_0.mark()
    if sq == sq_harpy_left:
        cw_1.mark()
    if sq == sq_sniper_right:
        cw_2.mark()
    if sq == sq_sniper_left:
        cw_3.mark()
    if sq == smp_lower1._squad[0]:
        cw_4.mark()
    if sq == smp_lower2._squad[0]:
        cw_5.mark()
    if sq == smp_lower3._squad[0]:
        cw_6.mark()
    if sq == smp_lower4._squad[0]:
        cw_7.mark()
    if sq == smp_lower5._squad[0]:
        cw_8.mark()
    if sq == cloud_sniper1._squad[0]:
        cw_9.mark()
    if sq == cloud_sniper2._squad[0]:
        cw_10.mark()
    if sq == cloud_sniper3._squad[0]:
        cw_11.mark()
    if sq == cloud_sniper4._squad[0]:
        cw_12.mark()
    if sq == cloud_sniper5._squad[0]:
        cw_13.mark()
    if sq == vexcloud_lowgarden._squad[0]:
        cw_14.mark()
    if sq == wave_1_back._squad[0]:
        cw_15.mark()
    if sq == wave_1_front._squad[0]:
        cw_16.mark()
    if sq == wave_1_front_1._squad[0]:
        cw_17.mark()
    if sq == wave_2_front._squad[0]:
        cw_18.mark()
    if sq == wave_2_top._squad[0]:
        cw_19.mark()
    if sq == wave_2_top_1._squad[0]:
        cw_20.mark()
    if sq == wave_2_harpy1._squad[0]:
        cw_21.mark()
    if sq == wave_2_harpy2._squad[0]:
        cw_22.mark()
    if sq == wave_3_back._squad[0]:
        cw_23.mark()
    if sq == wave_3_harpy1._squad[0]:
        cw_24.mark()
    if sq == wave_3_harpy2._squad[0]:
        cw_25.mark()
    if sq == cloud_hydra_top._squad[0]:
        cw_26.mark()
    if sq == cloud_hydra_left._squad[0]:
        cw_27.mark()
    if sq == cloud_hydra_right._squad[0]:
        cw_28.mark()
    if sq == cloud_hydra_front._squad[0]:
        cw_29.mark()
    if sq == wave_boss._squad[0]:
        cw_30.mark()
    pass

def squad_gone(sq):
    if sq == sq_harpy_right:
        return cw_0.gone(sq_harpy_right, "sq_harpy_right", false, "")
    if sq == sq_harpy_left:
        return cw_1.gone(sq_harpy_left, "sq_harpy_left", false, "")
    if sq == sq_sniper_right:
        return cw_2.gone(sq_sniper_right, "sq_sniper_right", false, "")
    if sq == sq_sniper_left:
        return cw_3.gone(sq_sniper_left, "sq_sniper_left", false, "")
    if sq == smp_lower1._squad[0]:
        return cw_4.gone(smp_lower1._squad[0], "smp_lower1._squad[0]", false, "")
    if sq == smp_lower2._squad[0]:
        return cw_5.gone(smp_lower2._squad[0], "smp_lower2._squad[0]", false, "")
    if sq == smp_lower3._squad[0]:
        return cw_6.gone(smp_lower3._squad[0], "smp_lower3._squad[0]", false, "")
    if sq == smp_lower4._squad[0]:
        return cw_7.gone(smp_lower4._squad[0], "smp_lower4._squad[0]", false, "")
    if sq == smp_lower5._squad[0]:
        return cw_8.gone(smp_lower5._squad[0], "smp_lower5._squad[0]", false, "")
    if sq == cloud_sniper1._squad[0]:
        return cw_9.gone(cloud_sniper1._squad[0], "cloud_sniper1._squad[0]", false, "")
    if sq == cloud_sniper2._squad[0]:
        return cw_10.gone(cloud_sniper2._squad[0], "cloud_sniper2._squad[0]", false, "")
    if sq == cloud_sniper3._squad[0]:
        return cw_11.gone(cloud_sniper3._squad[0], "cloud_sniper3._squad[0]", false, "")
    if sq == cloud_sniper4._squad[0]:
        return cw_12.gone(cloud_sniper4._squad[0], "cloud_sniper4._squad[0]", false, "")
    if sq == cloud_sniper5._squad[0]:
        return cw_13.gone(cloud_sniper5._squad[0], "cloud_sniper5._squad[0]", false, "")
    if sq == vexcloud_lowgarden._squad[0]:
        return cw_14.gone(vexcloud_lowgarden._squad[0], "vexcloud_lowgarden._squad[0]", false, "")
    if sq == wave_1_back._squad[0]:
        return cw_15.gone(wave_1_back._squad[0], "wave_1_back._squad[0]", false, "")
    if sq == wave_1_front._squad[0]:
        return cw_16.gone(wave_1_front._squad[0], "wave_1_front._squad[0]", false, "")
    if sq == wave_1_front_1._squad[0]:
        return cw_17.gone(wave_1_front_1._squad[0], "wave_1_front_1._squad[0]", false, "")
    if sq == wave_2_front._squad[0]:
        return cw_18.gone(wave_2_front._squad[0], "wave_2_front._squad[0]", false, "")
    if sq == wave_2_top._squad[0]:
        return cw_19.gone(wave_2_top._squad[0], "wave_2_top._squad[0]", false, "")
    if sq == wave_2_top_1._squad[0]:
        return cw_20.gone(wave_2_top_1._squad[0], "wave_2_top_1._squad[0]", false, "")
    if sq == wave_2_harpy1._squad[0]:
        return cw_21.gone(wave_2_harpy1._squad[0], "wave_2_harpy1._squad[0]", false, "")
    if sq == wave_2_harpy2._squad[0]:
        return cw_22.gone(wave_2_harpy2._squad[0], "wave_2_harpy2._squad[0]", false, "")
    if sq == wave_3_back._squad[0]:
        return cw_23.gone(wave_3_back._squad[0], "wave_3_back._squad[0]", false, "")
    if sq == wave_3_harpy1._squad[0]:
        return cw_24.gone(wave_3_harpy1._squad[0], "wave_3_harpy1._squad[0]", false, "")
    if sq == wave_3_harpy2._squad[0]:
        return cw_25.gone(wave_3_harpy2._squad[0], "wave_3_harpy2._squad[0]", false, "")
    if sq == cloud_hydra_top._squad[0]:
        return cw_26.gone(cloud_hydra_top._squad[0], "cloud_hydra_top._squad[0]", false, "")
    if sq == cloud_hydra_left._squad[0]:
        return cw_27.gone(cloud_hydra_left._squad[0], "cloud_hydra_left._squad[0]", false, "")
    if sq == cloud_hydra_right._squad[0]:
        return cw_28.gone(cloud_hydra_right._squad[0], "cloud_hydra_right._squad[0]", false, "")
    if sq == cloud_hydra_front._squad[0]:
        return cw_29.gone(cloud_hydra_front._squad[0], "cloud_hydra_front._squad[0]", false, "")
    if sq == wave_boss._squad[0]:
        return cw_30.gone(wave_boss._squad[0], "wave_boss._squad[0]", true, "a named boss with a kill step of its own")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_harpy_right, "sq_harpy_right", false, "") or held
        held = cw_1.observe(sq_harpy_left, "sq_harpy_left", false, "") or held
        held = cw_2.observe(sq_sniper_right, "sq_sniper_right", false, "") or held
        held = cw_3.observe(sq_sniper_left, "sq_sniper_left", false, "") or held
        held = cw_4.observe(smp_lower1._squad[0], "smp_lower1._squad[0]", false, "") or held
        held = cw_5.observe(smp_lower2._squad[0], "smp_lower2._squad[0]", false, "") or held
        held = cw_6.observe(smp_lower3._squad[0], "smp_lower3._squad[0]", false, "") or held
        held = cw_7.observe(smp_lower4._squad[0], "smp_lower4._squad[0]", false, "") or held
        held = cw_8.observe(smp_lower5._squad[0], "smp_lower5._squad[0]", false, "") or held
        held = cw_9.observe(cloud_sniper1._squad[0], "cloud_sniper1._squad[0]", false, "") or held
        held = cw_10.observe(cloud_sniper2._squad[0], "cloud_sniper2._squad[0]", false, "") or held
        held = cw_11.observe(cloud_sniper3._squad[0], "cloud_sniper3._squad[0]", false, "") or held
        held = cw_12.observe(cloud_sniper4._squad[0], "cloud_sniper4._squad[0]", false, "") or held
        held = cw_13.observe(cloud_sniper5._squad[0], "cloud_sniper5._squad[0]", false, "") or held
        held = cw_14.observe(vexcloud_lowgarden._squad[0], "vexcloud_lowgarden._squad[0]", false, "") or held
        held = cw_15.observe(wave_1_back._squad[0], "wave_1_back._squad[0]", false, "") or held
        held = cw_16.observe(wave_1_front._squad[0], "wave_1_front._squad[0]", false, "") or held
        held = cw_17.observe(wave_1_front_1._squad[0], "wave_1_front_1._squad[0]", false, "") or held
        held = cw_18.observe(wave_2_front._squad[0], "wave_2_front._squad[0]", false, "") or held
        held = cw_19.observe(wave_2_top._squad[0], "wave_2_top._squad[0]", false, "") or held
        held = cw_20.observe(wave_2_top_1._squad[0], "wave_2_top_1._squad[0]", false, "") or held
        held = cw_21.observe(wave_2_harpy1._squad[0], "wave_2_harpy1._squad[0]", false, "") or held
        held = cw_22.observe(wave_2_harpy2._squad[0], "wave_2_harpy2._squad[0]", false, "") or held
        held = cw_23.observe(wave_3_back._squad[0], "wave_3_back._squad[0]", false, "") or held
        held = cw_24.observe(wave_3_harpy1._squad[0], "wave_3_harpy1._squad[0]", false, "") or held
        held = cw_25.observe(wave_3_harpy2._squad[0], "wave_3_harpy2._squad[0]", false, "") or held
        held = cw_26.observe(cloud_hydra_top._squad[0], "cloud_hydra_top._squad[0]", false, "") or held
        held = cw_27.observe(cloud_hydra_left._squad[0], "cloud_hydra_left._squad[0]", false, "") or held
        held = cw_28.observe(cloud_hydra_right._squad[0], "cloud_hydra_right._squad[0]", false, "") or held
        held = cw_29.observe(cloud_hydra_front._squad[0], "cloud_hydra_front._squad[0]", false, "") or held
        held = cw_30.observe(wave_boss._squad[0], "wave_boss._squad[0]", true, "a named boss with a kill step of its own") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mars_portal_3: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending() or cw_26.pending() or cw_27.pending() or cw_28.pending() or cw_29.pending():
            if idle_after([sq_harpy_right, sq_harpy_left, sq_sniper_right, sq_sniper_left, smp_lower1._squad[0], smp_lower2._squad[0], smp_lower3._squad[0], smp_lower4._squad[0], smp_lower5._squad[0], cloud_sniper1._squad[0], cloud_sniper2._squad[0], cloud_sniper3._squad[0], cloud_sniper4._squad[0], cloud_sniper5._squad[0], vexcloud_lowgarden._squad[0], wave_1_back._squad[0], wave_1_front._squad[0], wave_1_front_1._squad[0], wave_2_front._squad[0], wave_2_top._squad[0], wave_2_top_1._squad[0], wave_2_harpy1._squad[0], wave_2_harpy2._squad[0], wave_3_back._squad[0], wave_3_harpy1._squad[0], wave_3_harpy2._squad[0], cloud_hydra_top._squad[0], cloud_hydra_left._squad[0], cloud_hydra_right._squad[0], cloud_hydra_front._squad[0], wave_boss._squad[0]], []) > 0:
                cw_0.give_up("sq_harpy_right", sq_harpy_right, true)
                cw_1.give_up("sq_harpy_left", sq_harpy_left, true)
                cw_2.give_up("sq_sniper_right", sq_sniper_right, true)
                cw_3.give_up("sq_sniper_left", sq_sniper_left, true)
                cw_4.give_up("smp_lower1._squad[0]", smp_lower1._squad[0], false)
                cw_5.give_up("smp_lower2._squad[0]", smp_lower2._squad[0], false)
                cw_6.give_up("smp_lower3._squad[0]", smp_lower3._squad[0], true)
                cw_7.give_up("smp_lower4._squad[0]", smp_lower4._squad[0], true)
                cw_8.give_up("smp_lower5._squad[0]", smp_lower5._squad[0], false)
                cw_9.give_up("cloud_sniper1._squad[0]", cloud_sniper1._squad[0], true)
                cw_10.give_up("cloud_sniper2._squad[0]", cloud_sniper2._squad[0], true)
                cw_11.give_up("cloud_sniper3._squad[0]", cloud_sniper3._squad[0], true)
                cw_12.give_up("cloud_sniper4._squad[0]", cloud_sniper4._squad[0], true)
                cw_13.give_up("cloud_sniper5._squad[0]", cloud_sniper5._squad[0], true)
                cw_14.give_up("vexcloud_lowgarden._squad[0]", vexcloud_lowgarden._squad[0], true)
                cw_15.give_up("wave_1_back._squad[0]", wave_1_back._squad[0], false)
                cw_16.give_up("wave_1_front._squad[0]", wave_1_front._squad[0], false)
                cw_17.give_up("wave_1_front_1._squad[0]", wave_1_front_1._squad[0], false)
                cw_18.give_up("wave_2_front._squad[0]", wave_2_front._squad[0], false)
                cw_19.give_up("wave_2_top._squad[0]", wave_2_top._squad[0], true)
                cw_20.give_up("wave_2_top_1._squad[0]", wave_2_top_1._squad[0], true)
                cw_21.give_up("wave_2_harpy1._squad[0]", wave_2_harpy1._squad[0], true)
                cw_22.give_up("wave_2_harpy2._squad[0]", wave_2_harpy2._squad[0], true)
                cw_23.give_up("wave_3_back._squad[0]", wave_3_back._squad[0], false)
                cw_24.give_up("wave_3_harpy1._squad[0]", wave_3_harpy1._squad[0], true)
                cw_25.give_up("wave_3_harpy2._squad[0]", wave_3_harpy2._squad[0], true)
                cw_26.give_up("cloud_hydra_top._squad[0]", cloud_hydra_top._squad[0], true)
                cw_27.give_up("cloud_hydra_left._squad[0]", cloud_hydra_left._squad[0], true)
                cw_28.give_up("cloud_hydra_right._squad[0]", cloud_hydra_right._squad[0], true)
                cw_29.give_up("cloud_hydra_front._squad[0]", cloud_hydra_front._squad[0], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_harpy_right:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_harpy_left:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_sniper_right:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_sniper_left:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == smp_lower3._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == smp_lower4._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == cloud_sniper1._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == cloud_sniper2._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == cloud_sniper3._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == cloud_sniper4._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == cloud_sniper5._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == vexcloud_lowgarden._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_2_top._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_2_top_1._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_2_harpy1._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_2_harpy2._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_harpy1._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_harpy2._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == cloud_hydra_top._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == cloud_hydra_left._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == cloud_hydra_right._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == cloud_hydra_front._squad[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_boss._squad[0]:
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
# 180 s (no loss, no new body, no new squad; 600 s with one body left) while the party was in the area with nobody down
def squad_still(sq):
    if sq == sq_harpy_right:
        return cw_0.still_for()
    if sq == sq_harpy_left:
        return cw_1.still_for()
    if sq == sq_sniper_right:
        return cw_2.still_for()
    if sq == sq_sniper_left:
        return cw_3.still_for()
    if sq == smp_lower1._squad[0]:
        return cw_4.still_for()
    if sq == smp_lower2._squad[0]:
        return cw_5.still_for()
    if sq == smp_lower3._squad[0]:
        return cw_6.still_for()
    if sq == smp_lower4._squad[0]:
        return cw_7.still_for()
    if sq == smp_lower5._squad[0]:
        return cw_8.still_for()
    if sq == cloud_sniper1._squad[0]:
        return cw_9.still_for()
    if sq == cloud_sniper2._squad[0]:
        return cw_10.still_for()
    if sq == cloud_sniper3._squad[0]:
        return cw_11.still_for()
    if sq == cloud_sniper4._squad[0]:
        return cw_12.still_for()
    if sq == cloud_sniper5._squad[0]:
        return cw_13.still_for()
    if sq == vexcloud_lowgarden._squad[0]:
        return cw_14.still_for()
    if sq == wave_1_back._squad[0]:
        return cw_15.still_for()
    if sq == wave_1_front._squad[0]:
        return cw_16.still_for()
    if sq == wave_1_front_1._squad[0]:
        return cw_17.still_for()
    if sq == wave_2_front._squad[0]:
        return cw_18.still_for()
    if sq == wave_2_top._squad[0]:
        return cw_19.still_for()
    if sq == wave_2_top_1._squad[0]:
        return cw_20.still_for()
    if sq == wave_2_harpy1._squad[0]:
        return cw_21.still_for()
    if sq == wave_2_harpy2._squad[0]:
        return cw_22.still_for()
    if sq == wave_3_back._squad[0]:
        return cw_23.still_for()
    if sq == wave_3_harpy1._squad[0]:
        return cw_24.still_for()
    if sq == wave_3_harpy2._squad[0]:
        return cw_25.still_for()
    if sq == cloud_hydra_top._squad[0]:
        return cw_26.still_for()
    if sq == cloud_hydra_left._squad[0]:
        return cw_27.still_for()
    if sq == cloud_hydra_right._squad[0]:
        return cw_28.still_for()
    if sq == cloud_hydra_front._squad[0]:
        return cw_29.still_for()
    if sq == wave_boss._squad[0]:
        return cw_30.still_for()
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
    if least >= 600:
        return 600
    return 0

def fight_idle(squads, groups):
    if lone_up(squads, groups):
        return false
    after = idle_after(squads, groups)
    if after == 180:
        print("mars_portal_3: nothing changed in this fight for 180 s, going on")
    if after == 600:
        print("mars_portal_3: nothing changed in this fight for 600 s with one body left, going on")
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
    o_lowergarden_door.create()

def wave(squads):
    for sq in squads:
        carry_mark(sq)
        sq.place()
    sleep(8)
    sleep_until_timeout(group_dead(squads), 90)  # pacing, ours: it only brings the next wave

def begin_lower():
    sc_lower.wake()

script sc_lower():
    fight([sq_harpy_right, sq_harpy_left, sq_sniper_right, sq_sniper_left], [])
    smp_lower1.arm()
    smp_lower2.arm()
    smp_lower3.arm()
    smp_lower4.arm()
    smp_lower5.arm()
    wave([smp_lower1._squad[0], smp_lower2._squad[0], smp_lower3._squad[0], smp_lower4._squad[0], smp_lower5._squad[0]])
    cloud_sniper1.arm()
    cloud_sniper2.arm()
    cloud_sniper3.arm()
    cloud_sniper4.arm()
    cloud_sniper5.arm()
    vexcloud_lowgarden.arm()
    wave([cloud_sniper1._squad[0], cloud_sniper2._squad[0], cloud_sniper3._squad[0], cloud_sniper4._squad[0], cloud_sniper5._squad[0], vexcloud_lowgarden._squad[0]])
    wave_1_back.arm()
    wave_1_front.arm()
    wave_1_front_1.arm()
    wave([wave_1_back._squad[0], wave_1_front._squad[0], wave_1_front_1._squad[0]])
    wave_2_front.arm()
    wave_2_top.arm()
    wave_2_top_1.arm()
    wave_2_harpy1.arm()
    wave_2_harpy2.arm()
    wave([wave_2_front._squad[0], wave_2_top._squad[0], wave_2_top_1._squad[0], wave_2_harpy1._squad[0], wave_2_harpy2._squad[0]])
    wave_3_back.arm()
    wave_3_harpy1.arm()
    wave_3_harpy2.arm()
    wave([wave_3_back._squad[0], wave_3_harpy1._squad[0], wave_3_harpy2._squad[0]])
    cloud_hydra_top.arm()
    cloud_hydra_left.arm()
    cloud_hydra_right.arm()
    cloud_hydra_front.arm()
    wave([cloud_hydra_top._squad[0], cloud_hydra_left._squad[0], cloud_hydra_right._squad[0], cloud_hydra_front._squad[0]])
    wave_boss.arm()
    wave([wave_boss._squad[0]])
    sleep_until(squads_spent([smp_lower1._squad[0], smp_lower2._squad[0], smp_lower3._squad[0], smp_lower4._squad[0], smp_lower5._squad[0], cloud_sniper1._squad[0], cloud_sniper2._squad[0], cloud_sniper3._squad[0], cloud_sniper4._squad[0], cloud_sniper5._squad[0], vexcloud_lowgarden._squad[0], wave_1_back._squad[0], wave_1_front._squad[0], wave_1_front_1._squad[0], wave_2_front._squad[0], wave_2_top._squad[0], wave_2_top_1._squad[0], wave_2_harpy1._squad[0], wave_2_harpy2._squad[0], wave_3_back._squad[0], wave_3_harpy1._squad[0], wave_3_harpy2._squad[0], cloud_hydra_top._squad[0], cloud_hydra_left._squad[0], cloud_hydra_right._squad[0], cloud_hydra_front._squad[0]], []))
    # the boss: no time limit
    sleep_until(squads_dead([wave_boss._squad[0]], []))
    lower_done = true

def lower_cleared():
    return lower_done

def at_gate():
    return pt_gate.is_triggered()
