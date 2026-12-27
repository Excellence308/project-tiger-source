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
object vex_warp_gate_portal_a_1
encounter_handle bundle_26b38439  # recorded sequences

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
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending():
            if idle_after([sq_entry_probe, sq_entry_anchor, sq_entry_upper, sq_bouncer360, sq_initial_sac, sq_sac_1, sq_sac_2, sq_ammo, sq_ammo_1, sq_vex_warped, sq_vex_warped_1, sq_vex_warped_2, sq_vex_warped_3, sq_vex_warped_4, sq_vex_warped_5, sq_back_bouncer, sq_boss_intro01, sq_boss_intro02], []) > 0:
                cw_0.give_up("sq_entry_probe", sq_entry_probe, false)
                cw_1.give_up("sq_entry_anchor", sq_entry_anchor, false)
                cw_2.give_up("sq_entry_upper", sq_entry_upper, true)
                cw_3.give_up("sq_bouncer360", sq_bouncer360, true)
                cw_4.give_up("sq_initial_sac", sq_initial_sac, true)
                cw_5.give_up("sq_sac_1", sq_sac_1, false)
                cw_6.give_up("sq_sac_2", sq_sac_2, false)
                cw_7.give_up("sq_ammo", sq_ammo, true)
                cw_8.give_up("sq_ammo_1", sq_ammo_1, true)
                cw_9.give_up("sq_vex_warped", sq_vex_warped, false)
                cw_10.give_up("sq_vex_warped_1", sq_vex_warped_1, false)
                cw_11.give_up("sq_vex_warped_2", sq_vex_warped_2, false)
                cw_12.give_up("sq_vex_warped_3", sq_vex_warped_3, false)
                cw_13.give_up("sq_vex_warped_4", sq_vex_warped_4, false)
                cw_14.give_up("sq_vex_warped_5", sq_vex_warped_5, false)
                cw_15.give_up("sq_back_bouncer", sq_back_bouncer, true)
                cw_16.give_up("sq_boss_intro01", sq_boss_intro01, true)
                cw_17.give_up("sq_boss_intro02", sq_boss_intro02, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_entry_upper:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bouncer360:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_initial_sac:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ammo:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ammo_1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_back_bouncer:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_intro01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_intro02:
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
    if sq == sq_entry_probe:
        return cw_0.still_for()
    if sq == sq_entry_anchor:
        return cw_1.still_for()
    if sq == sq_entry_upper:
        return cw_2.still_for()
    if sq == sq_bouncer360:
        return cw_3.still_for()
    if sq == sq_initial_sac:
        return cw_4.still_for()
    if sq == sq_sac_1:
        return cw_5.still_for()
    if sq == sq_sac_2:
        return cw_6.still_for()
    if sq == sq_ammo:
        return cw_7.still_for()
    if sq == sq_ammo_1:
        return cw_8.still_for()
    if sq == sq_vex_warped:
        return cw_9.still_for()
    if sq == sq_vex_warped_1:
        return cw_10.still_for()
    if sq == sq_vex_warped_2:
        return cw_11.still_for()
    if sq == sq_vex_warped_3:
        return cw_12.still_for()
    if sq == sq_vex_warped_4:
        return cw_13.still_for()
    if sq == sq_vex_warped_5:
        return cw_14.still_for()
    if sq == sq_back_bouncer:
        return cw_15.still_for()
    if sq == sq_boss_intro01:
        return cw_16.still_for()
    if sq == sq_boss_intro02:
        return cw_17.still_for()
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

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_entry_probe.area_passed()

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    vex_warp_gate_portal_a_1.create()

@startup()
script sc_area():
    make_area()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(sq_boss_intro02.was_reported_alive())
    sleep_until(sq_boss_intro02.alive_count() == 0)
    sleep(0.7)
    bundle_26b38439.seq_mars_portal3_cue2.cue_start()

@startup()
script seq_cue_2():
    sleep_until(sq_boss__ultra_hydra.was_reported_alive())
    bundle_26b38439.seq_mars_portal3_cue2.cue_mask(2)
# end of recorded sequences
