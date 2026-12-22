# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mars_portal_3\mars_portal_3\enc_hypogeum_portal3.es
#
# The Hypogeum: the encounter of phase_hypogeum and phase_boss. The entry's Vex, then the boss's
# two intro squads and the boss with its four add prefabs. The warp gate, the confluxes and the
# containment wall are not written. Order and limits are stand-ins.

@activity_bundle("enc_hypogeum_portal3")
bool entry_done = false
bool boss_done = false
trigger_volume tv_start_boss
player_trigger pt_start_boss bind(tv_start_boss)
squad_member sq_boss__ultra_hydra
squad sq_entry_probe
squad sq_entry_anchor
squad sq_entry_upper
objective obj_hypogeum_portal3
squad sq_bouncer360
squad sq_initial_sac
squad sq_sac_1
squad sq_sac_2
squad sq_ammo
squad sq_ammo_1
squad sq_vex_warped
squad sq_vex_warped_1
squad sq_vex_warped_2
squad sq_vex_warped_3
squad sq_vex_warped_4
squad sq_vex_warped_5
squad sq_back_bouncer
squad sq_boss_intro01
squad sq_boss_intro02
squad sq_boss
mars_portal_3_wave vexcloud_adds1
mars_portal_3_wave vexcloud_adds2
mars_portal_3_wave vexcloud_adds1_1
mars_portal_3_wave vexcloud_adds2_1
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

def arm_squad(sq):
    sq.set_objective(obj_hypogeum_portal3)

# The wait on a squad (ours, see mars_portal_3_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_entry_probe:
        cw_0.mark()
    if sq == sq_entry_anchor:
        cw_1.mark()
    if sq == sq_entry_upper:
        cw_2.mark()
    if sq == sq_bouncer360:
        cw_3.mark()
    if sq == sq_initial_sac:
        cw_4.mark()
    if sq == sq_sac_1:
        cw_5.mark()
    if sq == sq_sac_2:
        cw_6.mark()
    if sq == sq_ammo:
        cw_7.mark()
    if sq == sq_ammo_1:
        cw_8.mark()
    if sq == sq_vex_warped:
        cw_9.mark()
    if sq == sq_vex_warped_1:
        cw_10.mark()
    if sq == sq_vex_warped_2:
        cw_11.mark()
    if sq == sq_vex_warped_3:
        cw_12.mark()
    if sq == sq_vex_warped_4:
        cw_13.mark()
    if sq == sq_vex_warped_5:
        cw_14.mark()
    if sq == sq_back_bouncer:
        cw_15.mark()
    if sq == sq_boss_intro01:
        cw_16.mark()
    if sq == sq_boss_intro02:
        cw_17.mark()
    pass

def squad_gone(sq):
    if sq == sq_entry_probe:
        return cw_0.gone(sq_entry_probe, "sq_entry_probe", true, "in the last fight of this world, before its end")
    if sq == sq_entry_anchor:
        return cw_1.gone(sq_entry_anchor, "sq_entry_anchor", true, "in the last fight of this world, before its end")
    if sq == sq_entry_upper:
        return cw_2.gone(sq_entry_upper, "sq_entry_upper", true, "in the last fight of this world, before its end")
    if sq == sq_bouncer360:
        return cw_3.gone(sq_bouncer360, "sq_bouncer360", true, "in the last fight of this world, before its end")
    if sq == sq_initial_sac:
        return cw_4.gone(sq_initial_sac, "sq_initial_sac", true, "in the last fight of this world, before its end")
    if sq == sq_sac_1:
        return cw_5.gone(sq_sac_1, "sq_sac_1", true, "in the last fight of this world, before its end")
    if sq == sq_sac_2:
        return cw_6.gone(sq_sac_2, "sq_sac_2", true, "in the last fight of this world, before its end")
    if sq == sq_ammo:
        return cw_7.gone(sq_ammo, "sq_ammo", true, "in the last fight of this world, before its end")
    if sq == sq_ammo_1:
        return cw_8.gone(sq_ammo_1, "sq_ammo_1", true, "in the last fight of this world, before its end")
    if sq == sq_vex_warped:
        return cw_9.gone(sq_vex_warped, "sq_vex_warped", true, "in the last fight of this world, before its end")
    if sq == sq_vex_warped_1:
        return cw_10.gone(sq_vex_warped_1, "sq_vex_warped_1", true, "in the last fight of this world, before its end")
    if sq == sq_vex_warped_2:
        return cw_11.gone(sq_vex_warped_2, "sq_vex_warped_2", true, "in the last fight of this world, before its end")
    if sq == sq_vex_warped_3:
        return cw_12.gone(sq_vex_warped_3, "sq_vex_warped_3", true, "in the last fight of this world, before its end")
    if sq == sq_vex_warped_4:
        return cw_13.gone(sq_vex_warped_4, "sq_vex_warped_4", true, "in the last fight of this world, before its end")
    if sq == sq_vex_warped_5:
        return cw_14.gone(sq_vex_warped_5, "sq_vex_warped_5", true, "in the last fight of this world, before its end")
    if sq == sq_back_bouncer:
        return cw_15.gone(sq_back_bouncer, "sq_back_bouncer", true, "in the last fight of this world, before its end")
    if sq == sq_boss_intro01:
        return cw_16.gone(sq_boss_intro01, "sq_boss_intro01", false, "")
    if sq == sq_boss_intro02:
        return cw_17.gone(sq_boss_intro02, "sq_boss_intro02", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_entry_probe, "sq_entry_probe", true, "in the last fight of this world, before its end") or held
        held = cw_1.observe(sq_entry_anchor, "sq_entry_anchor", true, "in the last fight of this world, before its end") or held
        held = cw_2.observe(sq_entry_upper, "sq_entry_upper", true, "in the last fight of this world, before its end") or held
        held = cw_3.observe(sq_bouncer360, "sq_bouncer360", true, "in the last fight of this world, before its end") or held
        held = cw_4.observe(sq_initial_sac, "sq_initial_sac", true, "in the last fight of this world, before its end") or held
        held = cw_5.observe(sq_sac_1, "sq_sac_1", true, "in the last fight of this world, before its end") or held
        held = cw_6.observe(sq_sac_2, "sq_sac_2", true, "in the last fight of this world, before its end") or held
        held = cw_7.observe(sq_ammo, "sq_ammo", true, "in the last fight of this world, before its end") or held
        held = cw_8.observe(sq_ammo_1, "sq_ammo_1", true, "in the last fight of this world, before its end") or held
        held = cw_9.observe(sq_vex_warped, "sq_vex_warped", true, "in the last fight of this world, before its end") or held
        held = cw_10.observe(sq_vex_warped_1, "sq_vex_warped_1", true, "in the last fight of this world, before its end") or held
        held = cw_11.observe(sq_vex_warped_2, "sq_vex_warped_2", true, "in the last fight of this world, before its end") or held
        held = cw_12.observe(sq_vex_warped_3, "sq_vex_warped_3", true, "in the last fight of this world, before its end") or held
        held = cw_13.observe(sq_vex_warped_4, "sq_vex_warped_4", true, "in the last fight of this world, before its end") or held
        held = cw_14.observe(sq_vex_warped_5, "sq_vex_warped_5", true, "in the last fight of this world, before its end") or held
        held = cw_15.observe(sq_back_bouncer, "sq_back_bouncer", true, "in the last fight of this world, before its end") or held
        held = cw_16.observe(sq_boss_intro01, "sq_boss_intro01", false, "") or held
        held = cw_17.observe(sq_boss_intro02, "sq_boss_intro02", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mars_portal_3: no squad report from the game yet in this world: waits hold")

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

def begin_entry():
    sc_entry.wake()

script sc_entry():
    fight([sq_entry_probe, sq_entry_anchor, sq_entry_upper], [])
    fight([sq_bouncer360, sq_initial_sac, sq_sac_1, sq_sac_2, sq_ammo, sq_ammo_1], [])
    fight([sq_vex_warped, sq_vex_warped_1, sq_vex_warped_2, sq_vex_warped_3, sq_vex_warped_4, sq_vex_warped_5, sq_back_bouncer], [])
    entry_done = true

def entry_cleared():
    return entry_done

def begin_boss():
    sc_boss.wake()

script sc_boss():
    fight([sq_boss_intro01, sq_boss_intro02], [])
    pt_start_boss.reset()
    sleep_until_timeout(pt_start_boss.is_triggered(), 60)  # open value: ours
    arm_squad(sq_boss)
    sq_boss.set_task("0x5CFE4C22")  # ours (name match)
    sq_boss.place()
    sc_adds.wake()
    wait_fall(sq_boss__ultra_hydra)
    sc_adds.kill()
    boss_done = true

script sc_adds():
    sleep(30)  # open value: ours
    vexcloud_adds1.arm()
    vexcloud_adds1._squad[0].place()
    sleep(30)  # open value: ours
    vexcloud_adds2.arm()
    vexcloud_adds2._squad[0].place()
    sleep(30)  # open value: ours
    vexcloud_adds1_1.arm()
    vexcloud_adds1_1._squad[0].place()
    sleep(30)  # open value: ours
    vexcloud_adds2_1.arm()
    vexcloud_adds2_1._squad[0].place()

def boss_dead():
    return boss_done
