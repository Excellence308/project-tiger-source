# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_hound\mission_hound\bundle_7aae6008.es
#
# The bunker: the bundle 0x7aae6008 (slice set 32; no name found for it). Written: its 27 squads,
# in three groups by the names (nine exterior squads, 13 interior squads, four top squads and the
# second interior's left-front squad). The groups are ours. Not written: the shield barriers, the
# four enemy objectives and the four triggers (their volumes carry other names).

@activity_bundle(0x7aae6008)
bool exterior_done = false
bool interior_done = false
bool top_done = false
squad hound_bunker_ext_vandal_1_squad
squad hound_bunker_ext_serv_1_vandal_2_squad
squad hound_bunker_ext_vandal_1_shank_3_squad
squad hound_bunker_ext_capt_2_squad
squad hound_bunker_ext_skiff_squad
squad hound_bunker_ext_dreg_2_squad
squad hound_bunker_ext_dreg_2_squad_2
squad hound_bunker_ext_vand_1_squad_2
squad hound_bunker_ext_dreg_1_vand_1_squad
squad hound_bunker_int_dreg_2_squad
squad hound_bunker_int_vandal_1_dreg_2_squad
squad hound_bunker_int_capt_1_squad
squad hound_bunker_int_vandal_1_squad
squad hound_bunker_int_shank_1_dreg_1_squad
squad hound_bunker_int_vandal_2_squad_2
squad hound_bunker_int_vandal_2_squad
squad hound_bunker_int_shank_5_squad
squad hound_bunker_int_shank_3_squad
squad hound_bunker_int_dreg_2_shank_1_squad
squad hound_bunker_int_dreg_3_squad
squad hound_bunker_int_vandal_1_squad_2
squad hound_bunker_int_dreg_2_squad_2
squad hound_bunker_int2_leftfront_squad
squad hound_bunker_top_serv_1_squad
squad hound_bunker_top_shank_3_squad
squad hound_bunker_top_vandal_2_squad
squad hound_bunker_top_vandal_3_squad
mission_hound_squadwait cw_0
mission_hound_squadwait cw_1
mission_hound_squadwait cw_2
mission_hound_squadwait cw_3
mission_hound_squadwait cw_4
mission_hound_squadwait cw_5
mission_hound_squadwait cw_6
mission_hound_squadwait cw_7
mission_hound_squadwait cw_8
mission_hound_squadwait cw_9
mission_hound_squadwait cw_10
mission_hound_squadwait cw_11
mission_hound_squadwait cw_12
mission_hound_squadwait cw_13
mission_hound_squadwait cw_14
mission_hound_squadwait cw_15
mission_hound_squadwait cw_16

def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_hound_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == hound_bunker_int_dreg_2_squad:
        cw_0.mark()
    if sq == hound_bunker_int_vandal_1_dreg_2_squad:
        cw_1.mark()
    if sq == hound_bunker_int_capt_1_squad:
        cw_2.mark()
    if sq == hound_bunker_int_vandal_1_squad:
        cw_3.mark()
    if sq == hound_bunker_int_shank_1_dreg_1_squad:
        cw_4.mark()
    if sq == hound_bunker_int_vandal_2_squad_2:
        cw_5.mark()
    if sq == hound_bunker_int_vandal_2_squad:
        cw_6.mark()
    if sq == hound_bunker_int_shank_5_squad:
        cw_7.mark()
    if sq == hound_bunker_int_shank_3_squad:
        cw_8.mark()
    if sq == hound_bunker_int_dreg_2_shank_1_squad:
        cw_9.mark()
    if sq == hound_bunker_int_dreg_3_squad:
        cw_10.mark()
    if sq == hound_bunker_int_vandal_1_squad_2:
        cw_11.mark()
    if sq == hound_bunker_int_dreg_2_squad_2:
        cw_12.mark()
    if sq == hound_bunker_top_serv_1_squad:
        cw_13.mark()
    if sq == hound_bunker_top_shank_3_squad:
        cw_14.mark()
    if sq == hound_bunker_top_vandal_2_squad:
        cw_15.mark()
    if sq == hound_bunker_top_vandal_3_squad:
        cw_16.mark()
    pass

def squad_gone(sq):
    if sq == hound_bunker_int_dreg_2_squad:
        return cw_0.gone(hound_bunker_int_dreg_2_squad, "hound_bunker_int_dreg_2_squad", false, "")
    if sq == hound_bunker_int_vandal_1_dreg_2_squad:
        return cw_1.gone(hound_bunker_int_vandal_1_dreg_2_squad, "hound_bunker_int_vandal_1_dreg_2_squad", false, "")
    if sq == hound_bunker_int_capt_1_squad:
        return cw_2.gone(hound_bunker_int_capt_1_squad, "hound_bunker_int_capt_1_squad", false, "")
    if sq == hound_bunker_int_vandal_1_squad:
        return cw_3.gone(hound_bunker_int_vandal_1_squad, "hound_bunker_int_vandal_1_squad", false, "")
    if sq == hound_bunker_int_shank_1_dreg_1_squad:
        return cw_4.gone(hound_bunker_int_shank_1_dreg_1_squad, "hound_bunker_int_shank_1_dreg_1_squad", false, "")
    if sq == hound_bunker_int_vandal_2_squad_2:
        return cw_5.gone(hound_bunker_int_vandal_2_squad_2, "hound_bunker_int_vandal_2_squad_2", false, "")
    if sq == hound_bunker_int_vandal_2_squad:
        return cw_6.gone(hound_bunker_int_vandal_2_squad, "hound_bunker_int_vandal_2_squad", false, "")
    if sq == hound_bunker_int_shank_5_squad:
        return cw_7.gone(hound_bunker_int_shank_5_squad, "hound_bunker_int_shank_5_squad", false, "")
    if sq == hound_bunker_int_shank_3_squad:
        return cw_8.gone(hound_bunker_int_shank_3_squad, "hound_bunker_int_shank_3_squad", false, "")
    if sq == hound_bunker_int_dreg_2_shank_1_squad:
        return cw_9.gone(hound_bunker_int_dreg_2_shank_1_squad, "hound_bunker_int_dreg_2_shank_1_squad", false, "")
    if sq == hound_bunker_int_dreg_3_squad:
        return cw_10.gone(hound_bunker_int_dreg_3_squad, "hound_bunker_int_dreg_3_squad", false, "")
    if sq == hound_bunker_int_vandal_1_squad_2:
        return cw_11.gone(hound_bunker_int_vandal_1_squad_2, "hound_bunker_int_vandal_1_squad_2", false, "")
    if sq == hound_bunker_int_dreg_2_squad_2:
        return cw_12.gone(hound_bunker_int_dreg_2_squad_2, "hound_bunker_int_dreg_2_squad_2", false, "")
    if sq == hound_bunker_top_serv_1_squad:
        return cw_13.gone(hound_bunker_top_serv_1_squad, "hound_bunker_top_serv_1_squad", false, "")
    if sq == hound_bunker_top_shank_3_squad:
        return cw_14.gone(hound_bunker_top_shank_3_squad, "hound_bunker_top_shank_3_squad", false, "")
    if sq == hound_bunker_top_vandal_2_squad:
        return cw_15.gone(hound_bunker_top_vandal_2_squad, "hound_bunker_top_vandal_2_squad", false, "")
    if sq == hound_bunker_top_vandal_3_squad:
        return cw_16.gone(hound_bunker_top_vandal_3_squad, "hound_bunker_top_vandal_3_squad", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(hound_bunker_int_dreg_2_squad, "hound_bunker_int_dreg_2_squad", false, "") or held
        held = cw_1.observe(hound_bunker_int_vandal_1_dreg_2_squad, "hound_bunker_int_vandal_1_dreg_2_squad", false, "") or held
        held = cw_2.observe(hound_bunker_int_capt_1_squad, "hound_bunker_int_capt_1_squad", false, "") or held
        held = cw_3.observe(hound_bunker_int_vandal_1_squad, "hound_bunker_int_vandal_1_squad", false, "") or held
        held = cw_4.observe(hound_bunker_int_shank_1_dreg_1_squad, "hound_bunker_int_shank_1_dreg_1_squad", false, "") or held
        held = cw_5.observe(hound_bunker_int_vandal_2_squad_2, "hound_bunker_int_vandal_2_squad_2", false, "") or held
        held = cw_6.observe(hound_bunker_int_vandal_2_squad, "hound_bunker_int_vandal_2_squad", false, "") or held
        held = cw_7.observe(hound_bunker_int_shank_5_squad, "hound_bunker_int_shank_5_squad", false, "") or held
        held = cw_8.observe(hound_bunker_int_shank_3_squad, "hound_bunker_int_shank_3_squad", false, "") or held
        held = cw_9.observe(hound_bunker_int_dreg_2_shank_1_squad, "hound_bunker_int_dreg_2_shank_1_squad", false, "") or held
        held = cw_10.observe(hound_bunker_int_dreg_3_squad, "hound_bunker_int_dreg_3_squad", false, "") or held
        held = cw_11.observe(hound_bunker_int_vandal_1_squad_2, "hound_bunker_int_vandal_1_squad_2", false, "") or held
        held = cw_12.observe(hound_bunker_int_dreg_2_squad_2, "hound_bunker_int_dreg_2_squad_2", false, "") or held
        held = cw_13.observe(hound_bunker_top_serv_1_squad, "hound_bunker_top_serv_1_squad", false, "") or held
        held = cw_14.observe(hound_bunker_top_shank_3_squad, "hound_bunker_top_shank_3_squad", false, "") or held
        held = cw_15.observe(hound_bunker_top_vandal_2_squad, "hound_bunker_top_vandal_2_squad", false, "") or held
        held = cw_16.observe(hound_bunker_top_vandal_3_squad, "hound_bunker_top_vandal_3_squad", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_hound: no squad report from the game yet in this world: waits hold")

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

def begin_exterior():
    sc_exterior.wake()

script sc_exterior():
    place_squads([hound_bunker_ext_vandal_1_squad, hound_bunker_ext_serv_1_vandal_2_squad, hound_bunker_ext_vandal_1_shank_3_squad, hound_bunker_ext_capt_2_squad, hound_bunker_ext_skiff_squad, hound_bunker_ext_dreg_2_squad, hound_bunker_ext_dreg_2_squad_2, hound_bunker_ext_vand_1_squad_2, hound_bunker_ext_dreg_1_vand_1_squad], [])
    exterior_done = true

def exterior_cleared():
    return exterior_done

def begin_interior():
    sc_interior.wake()

script sc_interior():
    place_squads([hound_bunker_int_dreg_2_squad, hound_bunker_int_vandal_1_dreg_2_squad, hound_bunker_int_capt_1_squad, hound_bunker_int_vandal_1_squad, hound_bunker_int_shank_1_dreg_1_squad, hound_bunker_int_vandal_2_squad_2, hound_bunker_int_vandal_2_squad, hound_bunker_int_shank_5_squad, hound_bunker_int_shank_3_squad, hound_bunker_int_dreg_2_shank_1_squad, hound_bunker_int_dreg_3_squad, hound_bunker_int_vandal_1_squad_2, hound_bunker_int_dreg_2_squad_2], [])
    sleep_until(squads_dead([hound_bunker_int_dreg_2_squad, hound_bunker_int_vandal_1_dreg_2_squad, hound_bunker_int_capt_1_squad, hound_bunker_int_vandal_1_squad, hound_bunker_int_shank_1_dreg_1_squad, hound_bunker_int_vandal_2_squad_2, hound_bunker_int_vandal_2_squad, hound_bunker_int_shank_5_squad, hound_bunker_int_shank_3_squad, hound_bunker_int_dreg_2_shank_1_squad, hound_bunker_int_dreg_3_squad, hound_bunker_int_vandal_1_squad_2, hound_bunker_int_dreg_2_squad_2], []))
    interior_done = true

def interior_cleared():
    return interior_done

def begin_top():
    sc_top.wake()

script sc_top():
    place_squads([hound_bunker_int2_leftfront_squad], [])
    place_squads([hound_bunker_top_serv_1_squad, hound_bunker_top_shank_3_squad, hound_bunker_top_vandal_2_squad, hound_bunker_top_vandal_3_squad], [])
    sleep_until(squads_dead([hound_bunker_top_serv_1_squad, hound_bunker_top_shank_3_squad, hound_bunker_top_vandal_2_squad, hound_bunker_top_vandal_3_squad], []))
    top_done = true

def top_cleared():
    return top_done
