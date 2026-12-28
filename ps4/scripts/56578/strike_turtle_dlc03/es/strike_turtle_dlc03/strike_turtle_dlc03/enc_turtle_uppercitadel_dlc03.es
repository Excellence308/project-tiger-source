# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_turtle_dlc03\strike_turtle_dlc03\enc_turtle_uppercitadel_dlc03.es
#
# The upper citadel: the encounter of phase01, in the bundle enc_turtle_uppercitadel_dlc03 (slice
# set 96). The Hive set (the overlook, the lower hall, three rounds of left, right and rear waves
# with sustain squads, and the wave boss: a wave-boss squad and two ogre squads with members
# __ogre) and, not written, the Fallen set (the _fallen squads and the two hive_fallen mixes).
# Authored from the row names; the order, and the number in a name as the round, are ours. Not
# written: the three seraph turrets, the bone traps, the ogre-roar, room-b spawn and fly-by
# volumes, the kill volume, the AI objectives and the squad groups (the rows list no children).
# The tendril clouds are made by objects.mjs.

@activity_bundle("enc_turtle_uppercitadel_dlc03")
bool hall_done = false
bool round1_done = false
bool round2_done = false
bool round3_done = false
bool boss_done = false
trigger_volume tv_spawn_overlook_skirmish
player_trigger pt_spawn_overlook_skirmish bind(tv_spawn_overlook_skirmish)
trigger_volume tv_spawn_skirmish
player_trigger pt_spawn_skirmish bind(tv_spawn_skirmish)
squad_member sq_wave_boss_ogre__ogre
squad_member sq_wave_boss_ogre_1__ogre
squad sq_overlook_hive01a
squad sq_overlook_hive01b
squad sq_overlook_hive02
squad sq_lowerhall_bouncer01
squad sq_lowerhall_hive01
squad sq_lowerhall_hive03
squad sq_wave_left01
squad sq_wave_right01
squad sq_wave_rear01
squad sq_wave_rear02
squad sq_wave_left02
squad sq_wave_right02
squad sq_wave_left_sustain01
squad sq_wave_right_sustain01
squad sq_wave_rear03
squad sq_wave_left03
squad sq_wave_right03
squad sq_wave_left_sustain02
squad sq_wave_right_sustain02
squad sq_wave_rear04
squad sq_wave_boss
squad sq_wave_boss_ogre
squad sq_wave_boss_ogre_1
object o_gate_lock01
object o_gate_lock02
object o_gate_lock03
strike_turtle_dlc03_interact pf_i_door_placement
strike_turtle_dlc03_squadwait cw_0
strike_turtle_dlc03_squadwait cw_1
strike_turtle_dlc03_squadwait cw_2
strike_turtle_dlc03_squadwait cw_3
strike_turtle_dlc03_squadwait cw_4
strike_turtle_dlc03_squadwait cw_5
strike_turtle_dlc03_squadwait cw_6
strike_turtle_dlc03_squadwait cw_7
strike_turtle_dlc03_squadwait cw_8
strike_turtle_dlc03_squadwait cw_9
strike_turtle_dlc03_squadwait cw_10
strike_turtle_dlc03_squadwait cw_11
strike_turtle_dlc03_squadwait cw_12
strike_turtle_dlc03_squadwait cw_13
strike_turtle_dlc03_squadwait cw_14
strike_turtle_dlc03_squadwait cw_15
strike_turtle_dlc03_squadwait cw_16
strike_turtle_dlc03_squadwait cw_17
strike_turtle_dlc03_squadwait cw_18
strike_turtle_dlc03_squadwait cw_19
strike_turtle_dlc03_squadwait cw_20
strike_turtle_dlc03_squadwait cw_21
strike_turtle_dlc03_squadwait cw_22
static_array<strike_turtle_dlc03_area_o_siva_tendril_cloud, 9> pf_siva_tendril_cloud

def arm_squad(sq):
    pass

# The wait on a squad (ours, see strike_turtle_dlc03_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_overlook_hive01a:
        cw_0.mark()
    if sq == sq_overlook_hive01b:
        cw_1.mark()
    if sq == sq_overlook_hive02:
        cw_2.mark()
    if sq == sq_lowerhall_bouncer01:
        cw_3.mark()
    if sq == sq_lowerhall_hive01:
        cw_4.mark()
    if sq == sq_lowerhall_hive03:
        cw_5.mark()
    if sq == sq_wave_left01:
        cw_6.mark()
    if sq == sq_wave_right01:
        cw_7.mark()
    if sq == sq_wave_rear01:
        cw_8.mark()
    if sq == sq_wave_rear02:
        cw_9.mark()
    if sq == sq_wave_left02:
        cw_10.mark()
    if sq == sq_wave_right02:
        cw_11.mark()
    if sq == sq_wave_left_sustain01:
        cw_12.mark()
    if sq == sq_wave_right_sustain01:
        cw_13.mark()
    if sq == sq_wave_rear03:
        cw_14.mark()
    if sq == sq_wave_left03:
        cw_15.mark()
    if sq == sq_wave_right03:
        cw_16.mark()
    if sq == sq_wave_left_sustain02:
        cw_17.mark()
    if sq == sq_wave_right_sustain02:
        cw_18.mark()
    if sq == sq_wave_rear04:
        cw_19.mark()
    if sq == sq_wave_boss:
        cw_20.mark()
    if sq == sq_wave_boss_ogre:
        cw_21.mark()
    if sq == sq_wave_boss_ogre_1:
        cw_22.mark()
    pass

def squad_gone(sq):
    if sq == sq_overlook_hive01a:
        return cw_0.gone(sq_overlook_hive01a, "sq_overlook_hive01a", false, "")
    if sq == sq_overlook_hive01b:
        return cw_1.gone(sq_overlook_hive01b, "sq_overlook_hive01b", false, "")
    if sq == sq_overlook_hive02:
        return cw_2.gone(sq_overlook_hive02, "sq_overlook_hive02", false, "")
    if sq == sq_lowerhall_bouncer01:
        return cw_3.gone(sq_lowerhall_bouncer01, "sq_lowerhall_bouncer01", false, "")
    if sq == sq_lowerhall_hive01:
        return cw_4.gone(sq_lowerhall_hive01, "sq_lowerhall_hive01", false, "")
    if sq == sq_lowerhall_hive03:
        return cw_5.gone(sq_lowerhall_hive03, "sq_lowerhall_hive03", false, "")
    if sq == sq_wave_left01:
        return cw_6.gone(sq_wave_left01, "sq_wave_left01", false, "")
    if sq == sq_wave_right01:
        return cw_7.gone(sq_wave_right01, "sq_wave_right01", false, "")
    if sq == sq_wave_rear01:
        return cw_8.gone(sq_wave_rear01, "sq_wave_rear01", false, "")
    if sq == sq_wave_rear02:
        return cw_9.gone(sq_wave_rear02, "sq_wave_rear02", false, "")
    if sq == sq_wave_left02:
        return cw_10.gone(sq_wave_left02, "sq_wave_left02", false, "")
    if sq == sq_wave_right02:
        return cw_11.gone(sq_wave_right02, "sq_wave_right02", false, "")
    if sq == sq_wave_left_sustain01:
        return cw_12.gone(sq_wave_left_sustain01, "sq_wave_left_sustain01", false, "")
    if sq == sq_wave_right_sustain01:
        return cw_13.gone(sq_wave_right_sustain01, "sq_wave_right_sustain01", false, "")
    if sq == sq_wave_rear03:
        return cw_14.gone(sq_wave_rear03, "sq_wave_rear03", false, "")
    if sq == sq_wave_left03:
        return cw_15.gone(sq_wave_left03, "sq_wave_left03", false, "")
    if sq == sq_wave_right03:
        return cw_16.gone(sq_wave_right03, "sq_wave_right03", false, "")
    if sq == sq_wave_left_sustain02:
        return cw_17.gone(sq_wave_left_sustain02, "sq_wave_left_sustain02", false, "")
    if sq == sq_wave_right_sustain02:
        return cw_18.gone(sq_wave_right_sustain02, "sq_wave_right_sustain02", false, "")
    if sq == sq_wave_rear04:
        return cw_19.gone(sq_wave_rear04, "sq_wave_rear04", false, "")
    if sq == sq_wave_boss:
        return cw_20.gone(sq_wave_boss, "sq_wave_boss", false, "")
    if sq == sq_wave_boss_ogre:
        return cw_21.gone(sq_wave_boss_ogre, "sq_wave_boss_ogre", false, "")
    if sq == sq_wave_boss_ogre_1:
        return cw_22.gone(sq_wave_boss_ogre_1, "sq_wave_boss_ogre_1", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_overlook_hive01a, "sq_overlook_hive01a", false, "") or held
        held = cw_1.observe(sq_overlook_hive01b, "sq_overlook_hive01b", false, "") or held
        held = cw_2.observe(sq_overlook_hive02, "sq_overlook_hive02", false, "") or held
        held = cw_3.observe(sq_lowerhall_bouncer01, "sq_lowerhall_bouncer01", false, "") or held
        held = cw_4.observe(sq_lowerhall_hive01, "sq_lowerhall_hive01", false, "") or held
        held = cw_5.observe(sq_lowerhall_hive03, "sq_lowerhall_hive03", false, "") or held
        held = cw_6.observe(sq_wave_left01, "sq_wave_left01", false, "") or held
        held = cw_7.observe(sq_wave_right01, "sq_wave_right01", false, "") or held
        held = cw_8.observe(sq_wave_rear01, "sq_wave_rear01", false, "") or held
        held = cw_9.observe(sq_wave_rear02, "sq_wave_rear02", false, "") or held
        held = cw_10.observe(sq_wave_left02, "sq_wave_left02", false, "") or held
        held = cw_11.observe(sq_wave_right02, "sq_wave_right02", false, "") or held
        held = cw_12.observe(sq_wave_left_sustain01, "sq_wave_left_sustain01", false, "") or held
        held = cw_13.observe(sq_wave_right_sustain01, "sq_wave_right_sustain01", false, "") or held
        held = cw_14.observe(sq_wave_rear03, "sq_wave_rear03", false, "") or held
        held = cw_15.observe(sq_wave_left03, "sq_wave_left03", false, "") or held
        held = cw_16.observe(sq_wave_right03, "sq_wave_right03", false, "") or held
        held = cw_17.observe(sq_wave_left_sustain02, "sq_wave_left_sustain02", false, "") or held
        held = cw_18.observe(sq_wave_right_sustain02, "sq_wave_right_sustain02", false, "") or held
        held = cw_19.observe(sq_wave_rear04, "sq_wave_rear04", false, "") or held
        held = cw_20.observe(sq_wave_boss, "sq_wave_boss", false, "") or held
        held = cw_21.observe(sq_wave_boss_ogre, "sq_wave_boss_ogre", false, "") or held
        held = cw_22.observe(sq_wave_boss_ogre_1, "sq_wave_boss_ogre_1", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_turtle_dlc03: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_21.pending() or cw_22.pending():
            if idle_after([sq_overlook_hive01a, sq_overlook_hive01b, sq_overlook_hive02, sq_lowerhall_bouncer01, sq_lowerhall_hive01, sq_lowerhall_hive03, sq_wave_left01, sq_wave_right01, sq_wave_rear01, sq_wave_rear02, sq_wave_left02, sq_wave_right02, sq_wave_left_sustain01, sq_wave_right_sustain01, sq_wave_rear03, sq_wave_left03, sq_wave_right03, sq_wave_left_sustain02, sq_wave_right_sustain02, sq_wave_rear04, sq_wave_boss, sq_wave_boss_ogre, sq_wave_boss_ogre_1], []) > 0:
                cw_0.give_up("sq_overlook_hive01a", sq_overlook_hive01a, true)
                cw_1.give_up("sq_overlook_hive01b", sq_overlook_hive01b, true)
                cw_2.give_up("sq_overlook_hive02", sq_overlook_hive02, false)
                cw_3.give_up("sq_lowerhall_bouncer01", sq_lowerhall_bouncer01, true)
                cw_4.give_up("sq_lowerhall_hive01", sq_lowerhall_hive01, true)
                cw_5.give_up("sq_lowerhall_hive03", sq_lowerhall_hive03, true)
                cw_6.give_up("sq_wave_left01", sq_wave_left01, true)
                cw_7.give_up("sq_wave_right01", sq_wave_right01, false)
                cw_8.give_up("sq_wave_rear01", sq_wave_rear01, true)
                cw_9.give_up("sq_wave_rear02", sq_wave_rear02, true)
                cw_10.give_up("sq_wave_left02", sq_wave_left02, false)
                cw_11.give_up("sq_wave_right02", sq_wave_right02, false)
                cw_12.give_up("sq_wave_left_sustain01", sq_wave_left_sustain01, true)
                cw_13.give_up("sq_wave_right_sustain01", sq_wave_right_sustain01, false)
                cw_14.give_up("sq_wave_rear03", sq_wave_rear03, true)
                cw_15.give_up("sq_wave_left03", sq_wave_left03, false)
                cw_16.give_up("sq_wave_right03", sq_wave_right03, false)
                cw_17.give_up("sq_wave_left_sustain02", sq_wave_left_sustain02, true)
                cw_18.give_up("sq_wave_right_sustain02", sq_wave_right_sustain02, false)
                cw_19.give_up("sq_wave_rear04", sq_wave_rear04, true)
                cw_21.give_up("sq_wave_boss_ogre", sq_wave_boss_ogre, true)
                cw_22.give_up("sq_wave_boss_ogre_1", sq_wave_boss_ogre_1, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_overlook_hive01a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_overlook_hive01b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_lowerhall_bouncer01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_lowerhall_hive01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_lowerhall_hive03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave_left01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave_rear01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave_rear02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave_left_sustain01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave_rear03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave_left_sustain02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave_rear04:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave_boss:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave_boss_ogre:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave_boss_ogre_1:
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
    if sq == sq_overlook_hive01a:
        return cw_0.still_for()
    if sq == sq_overlook_hive01b:
        return cw_1.still_for()
    if sq == sq_overlook_hive02:
        return cw_2.still_for()
    if sq == sq_lowerhall_bouncer01:
        return cw_3.still_for()
    if sq == sq_lowerhall_hive01:
        return cw_4.still_for()
    if sq == sq_lowerhall_hive03:
        return cw_5.still_for()
    if sq == sq_wave_left01:
        return cw_6.still_for()
    if sq == sq_wave_right01:
        return cw_7.still_for()
    if sq == sq_wave_rear01:
        return cw_8.still_for()
    if sq == sq_wave_rear02:
        return cw_9.still_for()
    if sq == sq_wave_left02:
        return cw_10.still_for()
    if sq == sq_wave_right02:
        return cw_11.still_for()
    if sq == sq_wave_left_sustain01:
        return cw_12.still_for()
    if sq == sq_wave_right_sustain01:
        return cw_13.still_for()
    if sq == sq_wave_rear03:
        return cw_14.still_for()
    if sq == sq_wave_left03:
        return cw_15.still_for()
    if sq == sq_wave_right03:
        return cw_16.still_for()
    if sq == sq_wave_left_sustain02:
        return cw_17.still_for()
    if sq == sq_wave_right_sustain02:
        return cw_18.still_for()
    if sq == sq_wave_rear04:
        return cw_19.still_for()
    if sq == sq_wave_boss:
        return cw_20.still_for()
    if sq == sq_wave_boss_ogre:
        return cw_21.still_for()
    if sq == sq_wave_boss_ogre_1:
        return cw_22.still_for()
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

def arm_console():
    pf_i_door_placement.arm()

def console_used():
    return pf_i_door_placement.used()

def disarm_console():
    pf_i_door_placement.disarm()

def begin_hall():
    sc_hall.wake()

# The overlook at its skirmish volume, then the lower hall at its own.
script sc_hall():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from tester runs
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_spawn_overlook_skirmish.reset()
    pt_spawn_skirmish.reset()
    sleep_until(pt_spawn_overlook_skirmish.is_triggered())
    fight([sq_overlook_hive01a, sq_overlook_hive01b, sq_overlook_hive02], [])
    sleep_until(pt_spawn_skirmish.is_triggered())
    fight([sq_lowerhall_bouncer01, sq_lowerhall_hive01, sq_lowerhall_hive03], [])
    hall_done = true

def hall_cleared():
    return hall_done

def begin_round1():
    sc_round1.wake()

script sc_round1():
    fight([sq_wave_left01, sq_wave_right01, sq_wave_rear01, sq_wave_rear02], [])
    round1_done = true

def round1_cleared():
    return round1_done

def begin_round2():
    sc_round2.wake()

script sc_round2():
    fight([sq_wave_left02, sq_wave_right02, sq_wave_left_sustain01, sq_wave_right_sustain01, sq_wave_rear03], [])
    round2_done = true

def round2_cleared():
    return round2_done

def begin_round3():
    sc_round3.wake()

script sc_round3():
    fight([sq_wave_left03, sq_wave_right03, sq_wave_left_sustain02, sq_wave_right_sustain02, sq_wave_rear04], [])
    round3_done = true

def round3_cleared():
    return round3_done

def begin_boss():
    sc_boss.wake()

script sc_boss():
    place_squads([sq_wave_boss, sq_wave_boss_ogre, sq_wave_boss_ogre_1], [])
    wait_fall(sq_wave_boss_ogre__ogre)
    wait_fall(sq_wave_boss_ogre_1__ogre)
    sleep_until(squads_dead([sq_wave_boss, sq_wave_boss_ogre, sq_wave_boss_ogre_1], []))
    boss_done = true

def boss_cleared():
    return boss_done

# objects of the area: the rows are the content's, the step they are placed in is ours
def place_area_2():
    pf_siva_tendril_cloud[0].o_siva_tendril_cloud.create()
    pf_siva_tendril_cloud[1].o_siva_tendril_cloud.create()
    pf_siva_tendril_cloud[2].o_siva_tendril_cloud.create()
    pf_siva_tendril_cloud[3].o_siva_tendril_cloud.create()
    pf_siva_tendril_cloud[4].o_siva_tendril_cloud.create()
    pf_siva_tendril_cloud[5].o_siva_tendril_cloud.create()
    pf_siva_tendril_cloud[6].o_siva_tendril_cloud.create()
    pf_siva_tendril_cloud[7].o_siva_tendril_cloud.create()
    pf_siva_tendril_cloud[8].o_siva_tendril_cloud.create()
