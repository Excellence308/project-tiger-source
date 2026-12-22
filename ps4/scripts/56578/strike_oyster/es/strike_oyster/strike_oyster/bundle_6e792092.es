# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_oyster\strike_oyster\bundle_6e792092.es
#
# The launch tubes: the encounter of phase_launchtubes_main, in the bundle 0x6e792092 (slice set
# 24; no name found for it). The gateway (a Hive drop with its pilot, a turret, ranged and melee
# squads, thralls), the court, the tube (Fallen and Hive) and the tube objective squads, and the
# pods (boomers and acolytes, knights, wizard). Every squad also has an _alt copy (the other
# variant: the rows hold both and no rule picking one); the plain set is placed, ours. Authored
# from the row names; the order, and which squad belongs to which volume, are ours. Not written:
# the three siva turrets with their power nodes, generators and destruction hop-ons, the six
# tendril clouds, the eighteen bone traps, the ammo drops, the two control-point sets, the kill
# volumes and the AI objectives (obj_launchtubes_hive and its _alt).

@activity_bundle(0x6e792092)
bool gateway_done = false
bool bowl_done = false
trigger_volume tv_launchtubes_start01
player_trigger pt_launchtubes_start01 bind(tv_launchtubes_start01)
trigger_volume tv_court
player_trigger pt_court bind(tv_court)
trigger_volume tv_descent
player_trigger pt_descent bind(tv_descent)
trigger_volume tv_tube
player_trigger pt_tube bind(tv_tube)
trigger_volume tv_objective
player_trigger pt_objective bind(tv_objective)
trigger_volume tv_arena_end
player_trigger pt_arena_end bind(tv_arena_end)
trigger_volume tv_exit_launchtubes
player_trigger pt_exit_launchtubes bind(tv_exit_launchtubes)
squad_member sq_gateway_hive_drop__pilot
squad sq_gateway_hive_drop
squad sq_gateway_turret
squad sq_gateway_ranged01
squad sq_gateway_thrall01
squad sq_gateway_thrall02
squad sq_gateway_hive_melee
squad sq_court_hive01
squad sq_pod_boomer_acolytes
squad sq_pod_knights
squad sq_pod_wizard
squad sq_tube_fallen01
squad sq_tube_hive01
squad sq_tube_obj_hive01
squad sq_tube_obj_hive02
squad sq_tube_obj_hive03
squad sq_tube_obj_fallen01
squad sq_tube_obj_fallen02
strike_oyster_squadwait cw_0
strike_oyster_squadwait cw_1
strike_oyster_squadwait cw_2
strike_oyster_squadwait cw_3
strike_oyster_squadwait cw_4
strike_oyster_squadwait cw_5
strike_oyster_squadwait cw_6
strike_oyster_squadwait cw_7
strike_oyster_squadwait cw_8
strike_oyster_squadwait cw_9
strike_oyster_squadwait cw_10
strike_oyster_squadwait cw_11
strike_oyster_squadwait cw_12
strike_oyster_squadwait cw_13
strike_oyster_squadwait cw_14
strike_oyster_squadwait cw_15
strike_oyster_squadwait cw_16

# The wait on a squad (ours, see strike_oyster_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_gateway_hive_drop:
        cw_0.mark()
    if sq == sq_gateway_turret:
        cw_1.mark()
    if sq == sq_gateway_ranged01:
        cw_2.mark()
    if sq == sq_gateway_thrall01:
        cw_3.mark()
    if sq == sq_gateway_thrall02:
        cw_4.mark()
    if sq == sq_gateway_hive_melee:
        cw_5.mark()
    if sq == sq_court_hive01:
        cw_6.mark()
    if sq == sq_pod_boomer_acolytes:
        cw_7.mark()
    if sq == sq_pod_knights:
        cw_8.mark()
    if sq == sq_pod_wizard:
        cw_9.mark()
    if sq == sq_tube_fallen01:
        cw_10.mark()
    if sq == sq_tube_hive01:
        cw_11.mark()
    if sq == sq_tube_obj_hive01:
        cw_12.mark()
    if sq == sq_tube_obj_hive02:
        cw_13.mark()
    if sq == sq_tube_obj_hive03:
        cw_14.mark()
    if sq == sq_tube_obj_fallen01:
        cw_15.mark()
    if sq == sq_tube_obj_fallen02:
        cw_16.mark()
    pass

def squad_gone(sq):
    if sq == sq_gateway_hive_drop:
        return cw_0.skip("sq_gateway_hive_drop")
    if sq == sq_gateway_turret:
        return cw_1.gone(sq_gateway_turret, "sq_gateway_turret", false, "")
    if sq == sq_gateway_ranged01:
        return cw_2.gone(sq_gateway_ranged01, "sq_gateway_ranged01", false, "")
    if sq == sq_gateway_thrall01:
        return cw_3.gone(sq_gateway_thrall01, "sq_gateway_thrall01", false, "")
    if sq == sq_gateway_thrall02:
        return cw_4.gone(sq_gateway_thrall02, "sq_gateway_thrall02", false, "")
    if sq == sq_gateway_hive_melee:
        return cw_5.gone(sq_gateway_hive_melee, "sq_gateway_hive_melee", false, "")
    if sq == sq_court_hive01:
        return cw_6.gone(sq_court_hive01, "sq_court_hive01", false, "")
    if sq == sq_pod_boomer_acolytes:
        return cw_7.gone(sq_pod_boomer_acolytes, "sq_pod_boomer_acolytes", false, "")
    if sq == sq_pod_knights:
        return cw_8.gone(sq_pod_knights, "sq_pod_knights", false, "")
    if sq == sq_pod_wizard:
        return cw_9.gone(sq_pod_wizard, "sq_pod_wizard", false, "")
    if sq == sq_tube_fallen01:
        return cw_10.gone(sq_tube_fallen01, "sq_tube_fallen01", false, "")
    if sq == sq_tube_hive01:
        return cw_11.gone(sq_tube_hive01, "sq_tube_hive01", false, "")
    if sq == sq_tube_obj_hive01:
        return cw_12.gone(sq_tube_obj_hive01, "sq_tube_obj_hive01", false, "")
    if sq == sq_tube_obj_hive02:
        return cw_13.gone(sq_tube_obj_hive02, "sq_tube_obj_hive02", false, "")
    if sq == sq_tube_obj_hive03:
        return cw_14.gone(sq_tube_obj_hive03, "sq_tube_obj_hive03", false, "")
    if sq == sq_tube_obj_fallen01:
        return cw_15.gone(sq_tube_obj_fallen01, "sq_tube_obj_fallen01", false, "")
    if sq == sq_tube_obj_fallen02:
        return cw_16.gone(sq_tube_obj_fallen02, "sq_tube_obj_fallen02", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_1.observe(sq_gateway_turret, "sq_gateway_turret", false, "") or held
        held = cw_2.observe(sq_gateway_ranged01, "sq_gateway_ranged01", false, "") or held
        held = cw_3.observe(sq_gateway_thrall01, "sq_gateway_thrall01", false, "") or held
        held = cw_4.observe(sq_gateway_thrall02, "sq_gateway_thrall02", false, "") or held
        held = cw_5.observe(sq_gateway_hive_melee, "sq_gateway_hive_melee", false, "") or held
        held = cw_6.observe(sq_court_hive01, "sq_court_hive01", false, "") or held
        held = cw_7.observe(sq_pod_boomer_acolytes, "sq_pod_boomer_acolytes", false, "") or held
        held = cw_8.observe(sq_pod_knights, "sq_pod_knights", false, "") or held
        held = cw_9.observe(sq_pod_wizard, "sq_pod_wizard", false, "") or held
        held = cw_10.observe(sq_tube_fallen01, "sq_tube_fallen01", false, "") or held
        held = cw_11.observe(sq_tube_hive01, "sq_tube_hive01", false, "") or held
        held = cw_12.observe(sq_tube_obj_hive01, "sq_tube_obj_hive01", false, "") or held
        held = cw_13.observe(sq_tube_obj_hive02, "sq_tube_obj_hive02", false, "") or held
        held = cw_14.observe(sq_tube_obj_hive03, "sq_tube_obj_hive03", false, "") or held
        held = cw_15.observe(sq_tube_obj_fallen01, "sq_tube_obj_fallen01", false, "") or held
        held = cw_16.observe(sq_tube_obj_fallen02, "sq_tube_obj_fallen02", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_oyster: no squad report from the game yet in this world: waits hold")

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

def begin_gateway():
    # Armed before anything waits on it: nothing else resets this trigger, and a trigger nobody armed is never reported (ours).
    pt_exit_launchtubes.reset()
    sc_gateway.wake()

# The gateway at the start volume, then the court at its own.
script sc_gateway():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from tester runs
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_launchtubes_start01.reset()
    pt_court.reset()
    sleep_until(pt_launchtubes_start01.is_triggered())
    fight([sq_gateway_hive_drop, sq_gateway_turret, sq_gateway_ranged01, sq_gateway_thrall01, sq_gateway_thrall02, sq_gateway_hive_melee], [])
    sleep_until(pt_court.is_triggered())
    fight([sq_court_hive01], [])
    gateway_done = true

def gateway_cleared():
    return gateway_done

def begin_bowl():
    sc_bowl.wake()

# The pods on the descent, the tube at its volume, the tube objective squads at the objective's.
script sc_bowl():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from tester runs
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_descent.reset()
    pt_tube.reset()
    pt_objective.reset()
    pt_arena_end.reset()
    sleep_until(pt_descent.is_triggered())
    fight([sq_pod_boomer_acolytes, sq_pod_knights, sq_pod_wizard], [])
    sleep_until(pt_tube.is_triggered())
    fight([sq_tube_fallen01, sq_tube_hive01], [])
    sleep_until(pt_objective.is_triggered())
    fight([sq_tube_obj_hive01, sq_tube_obj_hive02, sq_tube_obj_hive03, sq_tube_obj_fallen01, sq_tube_obj_fallen02], [])
    sleep_until(pt_arena_end.is_triggered())
    bowl_done = true

def bowl_cleared():
    return bowl_done

def exit_reached():
    return pt_exit_launchtubes.is_triggered()
