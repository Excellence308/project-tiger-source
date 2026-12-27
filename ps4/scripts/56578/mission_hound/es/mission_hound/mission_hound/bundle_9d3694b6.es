# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_hound\mission_hound\bundle_9d3694b6.es
#
# The foundry: the bundle 0x9d3694b6 (slice set 168; no name found for it). Written: its 16 squads
# (a skiff squad, 14 interior squads and the explosive shank squad). The split into outside and
# interior is inferred from the names (ours). Not written: the six progress, encounter and shank
# triggers (their volumes carry other names), the interior enemy objective: nothing says what
# places them.

@activity_bundle(0x9d3694b6)
bool outside_done = false
bool interior_done = false
squad hound_foundry_skiff_1_squad
squad hound_foundry_int_dreg_2_vandal_1_squad
squad hound_foundry_int_vandal_1_squad
squad hound_foundry_int_dreg_2_squad
squad hound_foundry_int_vandal_sniper_squad
squad hound_foundry_int_vandal_1_squad_1
squad hound_foundry_int_vandal_2_squad
squad hound_foundry_int_dreg_2_squad_1
squad hound_foundry_int_dreg_2_squad_2
squad hound_foundry_int_dreg_2_squad_3
squad hound_foundry_int_shank_2_squad
squad hound_foundry_int_shank_3_squad
squad hound_foundry_int_vandal_1_dreg_2_squad
squad hound_foundry_int_vandal_1_squad_2
squad hound_foundry_int_vandal_1_squad_3
squad hound_foundry_int_expl_shank_3_squad
objective hound_foundry_int_enemy_obj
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

def arm_squad(sq):
    sq.set_objective(hound_foundry_int_enemy_obj)

# The wait on a squad (ours, see mission_hound_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == hound_foundry_int_dreg_2_vandal_1_squad:
        cw_0.mark()
    if sq == hound_foundry_int_vandal_1_squad:
        cw_1.mark()
    if sq == hound_foundry_int_dreg_2_squad:
        cw_2.mark()
    if sq == hound_foundry_int_vandal_sniper_squad:
        cw_3.mark()
    if sq == hound_foundry_int_vandal_1_squad_1:
        cw_4.mark()
    if sq == hound_foundry_int_vandal_2_squad:
        cw_5.mark()
    if sq == hound_foundry_int_dreg_2_squad_1:
        cw_6.mark()
    if sq == hound_foundry_int_dreg_2_squad_2:
        cw_7.mark()
    if sq == hound_foundry_int_dreg_2_squad_3:
        cw_8.mark()
    if sq == hound_foundry_int_shank_2_squad:
        cw_9.mark()
    if sq == hound_foundry_int_shank_3_squad:
        cw_10.mark()
    if sq == hound_foundry_int_vandal_1_dreg_2_squad:
        cw_11.mark()
    if sq == hound_foundry_int_vandal_1_squad_2:
        cw_12.mark()
    if sq == hound_foundry_int_vandal_1_squad_3:
        cw_13.mark()
    if sq == hound_foundry_int_expl_shank_3_squad:
        cw_14.mark()
    pass

def squad_gone(sq):
    if sq == hound_foundry_int_dreg_2_vandal_1_squad:
        return cw_0.gone(hound_foundry_int_dreg_2_vandal_1_squad, "hound_foundry_int_dreg_2_vandal_1_squad", false, "")
    if sq == hound_foundry_int_vandal_1_squad:
        return cw_1.gone(hound_foundry_int_vandal_1_squad, "hound_foundry_int_vandal_1_squad", false, "")
    if sq == hound_foundry_int_dreg_2_squad:
        return cw_2.gone(hound_foundry_int_dreg_2_squad, "hound_foundry_int_dreg_2_squad", false, "")
    if sq == hound_foundry_int_vandal_sniper_squad:
        return cw_3.gone(hound_foundry_int_vandal_sniper_squad, "hound_foundry_int_vandal_sniper_squad", false, "")
    if sq == hound_foundry_int_vandal_1_squad_1:
        return cw_4.gone(hound_foundry_int_vandal_1_squad_1, "hound_foundry_int_vandal_1_squad_1", false, "")
    if sq == hound_foundry_int_vandal_2_squad:
        return cw_5.gone(hound_foundry_int_vandal_2_squad, "hound_foundry_int_vandal_2_squad", false, "")
    if sq == hound_foundry_int_dreg_2_squad_1:
        return cw_6.gone(hound_foundry_int_dreg_2_squad_1, "hound_foundry_int_dreg_2_squad_1", false, "")
    if sq == hound_foundry_int_dreg_2_squad_2:
        return cw_7.gone(hound_foundry_int_dreg_2_squad_2, "hound_foundry_int_dreg_2_squad_2", false, "")
    if sq == hound_foundry_int_dreg_2_squad_3:
        return cw_8.gone(hound_foundry_int_dreg_2_squad_3, "hound_foundry_int_dreg_2_squad_3", false, "")
    if sq == hound_foundry_int_shank_2_squad:
        return cw_9.gone(hound_foundry_int_shank_2_squad, "hound_foundry_int_shank_2_squad", false, "")
    if sq == hound_foundry_int_shank_3_squad:
        return cw_10.gone(hound_foundry_int_shank_3_squad, "hound_foundry_int_shank_3_squad", false, "")
    if sq == hound_foundry_int_vandal_1_dreg_2_squad:
        return cw_11.gone(hound_foundry_int_vandal_1_dreg_2_squad, "hound_foundry_int_vandal_1_dreg_2_squad", false, "")
    if sq == hound_foundry_int_vandal_1_squad_2:
        return cw_12.gone(hound_foundry_int_vandal_1_squad_2, "hound_foundry_int_vandal_1_squad_2", false, "")
    if sq == hound_foundry_int_vandal_1_squad_3:
        return cw_13.gone(hound_foundry_int_vandal_1_squad_3, "hound_foundry_int_vandal_1_squad_3", false, "")
    if sq == hound_foundry_int_expl_shank_3_squad:
        return cw_14.gone(hound_foundry_int_expl_shank_3_squad, "hound_foundry_int_expl_shank_3_squad", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(hound_foundry_int_dreg_2_vandal_1_squad, "hound_foundry_int_dreg_2_vandal_1_squad", false, "") or held
        held = cw_1.observe(hound_foundry_int_vandal_1_squad, "hound_foundry_int_vandal_1_squad", false, "") or held
        held = cw_2.observe(hound_foundry_int_dreg_2_squad, "hound_foundry_int_dreg_2_squad", false, "") or held
        held = cw_3.observe(hound_foundry_int_vandal_sniper_squad, "hound_foundry_int_vandal_sniper_squad", false, "") or held
        held = cw_4.observe(hound_foundry_int_vandal_1_squad_1, "hound_foundry_int_vandal_1_squad_1", false, "") or held
        held = cw_5.observe(hound_foundry_int_vandal_2_squad, "hound_foundry_int_vandal_2_squad", false, "") or held
        held = cw_6.observe(hound_foundry_int_dreg_2_squad_1, "hound_foundry_int_dreg_2_squad_1", false, "") or held
        held = cw_7.observe(hound_foundry_int_dreg_2_squad_2, "hound_foundry_int_dreg_2_squad_2", false, "") or held
        held = cw_8.observe(hound_foundry_int_dreg_2_squad_3, "hound_foundry_int_dreg_2_squad_3", false, "") or held
        held = cw_9.observe(hound_foundry_int_shank_2_squad, "hound_foundry_int_shank_2_squad", false, "") or held
        held = cw_10.observe(hound_foundry_int_shank_3_squad, "hound_foundry_int_shank_3_squad", false, "") or held
        held = cw_11.observe(hound_foundry_int_vandal_1_dreg_2_squad, "hound_foundry_int_vandal_1_dreg_2_squad", false, "") or held
        held = cw_12.observe(hound_foundry_int_vandal_1_squad_2, "hound_foundry_int_vandal_1_squad_2", false, "") or held
        held = cw_13.observe(hound_foundry_int_vandal_1_squad_3, "hound_foundry_int_vandal_1_squad_3", false, "") or held
        held = cw_14.observe(hound_foundry_int_expl_shank_3_squad, "hound_foundry_int_expl_shank_3_squad", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_hound: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending():
            if idle_after([hound_foundry_int_dreg_2_vandal_1_squad, hound_foundry_int_vandal_1_squad, hound_foundry_int_dreg_2_squad, hound_foundry_int_vandal_sniper_squad, hound_foundry_int_vandal_1_squad_1, hound_foundry_int_vandal_2_squad, hound_foundry_int_dreg_2_squad_1, hound_foundry_int_dreg_2_squad_2, hound_foundry_int_dreg_2_squad_3, hound_foundry_int_shank_2_squad, hound_foundry_int_shank_3_squad, hound_foundry_int_vandal_1_dreg_2_squad, hound_foundry_int_vandal_1_squad_2, hound_foundry_int_vandal_1_squad_3, hound_foundry_int_expl_shank_3_squad], []) > 0:
                cw_0.give_up("hound_foundry_int_dreg_2_vandal_1_squad", hound_foundry_int_dreg_2_vandal_1_squad, false)
                cw_1.give_up("hound_foundry_int_vandal_1_squad", hound_foundry_int_vandal_1_squad, true)
                cw_2.give_up("hound_foundry_int_dreg_2_squad", hound_foundry_int_dreg_2_squad, true)
                cw_3.give_up("hound_foundry_int_vandal_sniper_squad", hound_foundry_int_vandal_sniper_squad, false)
                cw_4.give_up("hound_foundry_int_vandal_1_squad_1", hound_foundry_int_vandal_1_squad_1, true)
                cw_5.give_up("hound_foundry_int_vandal_2_squad", hound_foundry_int_vandal_2_squad, true)
                cw_6.give_up("hound_foundry_int_dreg_2_squad_1", hound_foundry_int_dreg_2_squad_1, true)
                cw_7.give_up("hound_foundry_int_dreg_2_squad_2", hound_foundry_int_dreg_2_squad_2, true)
                cw_8.give_up("hound_foundry_int_dreg_2_squad_3", hound_foundry_int_dreg_2_squad_3, true)
                cw_9.give_up("hound_foundry_int_shank_2_squad", hound_foundry_int_shank_2_squad, true)
                cw_10.give_up("hound_foundry_int_shank_3_squad", hound_foundry_int_shank_3_squad, false)
                cw_11.give_up("hound_foundry_int_vandal_1_dreg_2_squad", hound_foundry_int_vandal_1_dreg_2_squad, false)
                cw_12.give_up("hound_foundry_int_vandal_1_squad_2", hound_foundry_int_vandal_1_squad_2, true)
                cw_13.give_up("hound_foundry_int_vandal_1_squad_3", hound_foundry_int_vandal_1_squad_3, true)
                cw_14.give_up("hound_foundry_int_expl_shank_3_squad", hound_foundry_int_expl_shank_3_squad, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == hound_foundry_int_vandal_1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hound_foundry_int_dreg_2_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hound_foundry_int_vandal_1_squad_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hound_foundry_int_vandal_2_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hound_foundry_int_dreg_2_squad_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hound_foundry_int_dreg_2_squad_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hound_foundry_int_dreg_2_squad_3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hound_foundry_int_shank_2_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hound_foundry_int_vandal_1_squad_2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hound_foundry_int_vandal_1_squad_3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == hound_foundry_int_expl_shank_3_squad:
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
    if sq == hound_foundry_int_dreg_2_vandal_1_squad:
        return cw_0.still_for()
    if sq == hound_foundry_int_vandal_1_squad:
        return cw_1.still_for()
    if sq == hound_foundry_int_dreg_2_squad:
        return cw_2.still_for()
    if sq == hound_foundry_int_vandal_sniper_squad:
        return cw_3.still_for()
    if sq == hound_foundry_int_vandal_1_squad_1:
        return cw_4.still_for()
    if sq == hound_foundry_int_vandal_2_squad:
        return cw_5.still_for()
    if sq == hound_foundry_int_dreg_2_squad_1:
        return cw_6.still_for()
    if sq == hound_foundry_int_dreg_2_squad_2:
        return cw_7.still_for()
    if sq == hound_foundry_int_dreg_2_squad_3:
        return cw_8.still_for()
    if sq == hound_foundry_int_shank_2_squad:
        return cw_9.still_for()
    if sq == hound_foundry_int_shank_3_squad:
        return cw_10.still_for()
    if sq == hound_foundry_int_vandal_1_dreg_2_squad:
        return cw_11.still_for()
    if sq == hound_foundry_int_vandal_1_squad_2:
        return cw_12.still_for()
    if sq == hound_foundry_int_vandal_1_squad_3:
        return cw_13.still_for()
    if sq == hound_foundry_int_expl_shank_3_squad:
        return cw_14.still_for()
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

def begin_outside():
    sc_outside.wake()

script sc_outside():
    place_squads([hound_foundry_skiff_1_squad], [])
    outside_done = true

def outside_cleared():
    return outside_done

def begin_interior():
    sc_interior.wake()

script sc_interior():
    place_squads([hound_foundry_int_dreg_2_vandal_1_squad, hound_foundry_int_vandal_1_squad, hound_foundry_int_dreg_2_squad, hound_foundry_int_vandal_sniper_squad, hound_foundry_int_vandal_1_squad_1, hound_foundry_int_vandal_2_squad, hound_foundry_int_dreg_2_squad_1, hound_foundry_int_dreg_2_squad_2, hound_foundry_int_dreg_2_squad_3, hound_foundry_int_shank_2_squad, hound_foundry_int_shank_3_squad, hound_foundry_int_vandal_1_dreg_2_squad, hound_foundry_int_vandal_1_squad_2, hound_foundry_int_vandal_1_squad_3, hound_foundry_int_expl_shank_3_squad, hound_foundry_int_expl_shank_3_squad], [])
    sleep_until(squads_dead([hound_foundry_int_dreg_2_vandal_1_squad, hound_foundry_int_vandal_1_squad, hound_foundry_int_dreg_2_squad, hound_foundry_int_vandal_sniper_squad, hound_foundry_int_vandal_1_squad_1, hound_foundry_int_vandal_2_squad, hound_foundry_int_dreg_2_squad_1, hound_foundry_int_dreg_2_squad_2, hound_foundry_int_dreg_2_squad_3, hound_foundry_int_shank_2_squad, hound_foundry_int_shank_3_squad, hound_foundry_int_vandal_1_dreg_2_squad, hound_foundry_int_vandal_1_squad_2, hound_foundry_int_vandal_1_squad_3, hound_foundry_int_expl_shank_3_squad, hound_foundry_int_expl_shank_3_squad], []))
    interior_done = true

def interior_cleared():
    return interior_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return hound_foundry_skiff_1_squad.area_entered()
