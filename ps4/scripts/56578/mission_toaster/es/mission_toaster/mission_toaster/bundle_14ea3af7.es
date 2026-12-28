# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_toaster\mission_toaster\bundle_14ea3af7.es
#
# The deck: the bundle 0x14ea3af7 (slice set 88; no name found for it). Written: the squads one
# run of the live capture shows change after the party enters slice 88, in eleven steps in that
# order (the guards and intruders in four steps, the Taken ultra, the first Fallen wave in two
# steps, the second wave's Cabal in two steps with the first Hive wave and its summon, then the
# second and third Hive waves). Not written: the blight objects and spawn points, the Taken effect
# object, the immune hop-on and filter, the defend objective and the kickoff, fallback and deck
# triggers, the summon squads of the second and third Hive waves: one run of the live capture does
# not show them change and what places them is not in the rows.

@activity_bundle(0x14ea3af7)
bool defence_done = false
squad guard1_squad
squad intruder1_squad
objective defend_objective
squad guard2_squad
squad guard7_squad
squad intruder2_squad
squad guard3_squad
squad guard4_squad
squad guard5_squad
squad guard6_squad
squad taken_ultra_squad
squad wave1_fallen1_squad
squad wave1_fallen2_squad
squad wave1_fallen3_squad
squad wave1_fallen4_squad
squad wave1_fallen5_squad
squad wave1_fallen6_squad
squad wave2_cabal1_squad
squad wave2_cabal3_squad
squad wave2_cabal4_squad
squad wave2_cabal2_squad
squad wave2_cabal5_squad
squad wave2_cabal6_squad
squad wave3_hive1_squad
squad wave3_hive1_summon_squad
squad wave3_hive2_squad
squad wave3_hive3_squad
mission_toaster_squadwait cw_0
mission_toaster_squadwait cw_1
mission_toaster_squadwait cw_2
mission_toaster_squadwait cw_3
mission_toaster_squadwait cw_4
mission_toaster_squadwait cw_5
mission_toaster_squadwait cw_6
mission_toaster_squadwait cw_7
mission_toaster_squadwait cw_8
mission_toaster_squadwait cw_9
mission_toaster_squadwait cw_10
mission_toaster_squadwait cw_11
mission_toaster_squadwait cw_12
mission_toaster_squadwait cw_13
mission_toaster_squadwait cw_14
mission_toaster_squadwait cw_15
mission_toaster_squadwait cw_16
mission_toaster_squadwait cw_17
mission_toaster_squadwait cw_18
mission_toaster_squadwait cw_19
mission_toaster_squadwait cw_20
mission_toaster_squadwait cw_21
mission_toaster_squadwait cw_22
mission_toaster_squadwait cw_23
mission_toaster_squadwait cw_24
mission_toaster_squadwait cw_25
encounter_handle bundle_24360d4c  # recorded sequences

def arm_squad(sq):
    sq.set_objective(defend_objective)

# The wait on a squad (ours, see mission_toaster_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == guard1_squad:
        cw_0.mark()
    if sq == intruder1_squad:
        cw_1.mark()
    if sq == guard2_squad:
        cw_2.mark()
    if sq == guard7_squad:
        cw_3.mark()
    if sq == intruder2_squad:
        cw_4.mark()
    if sq == guard3_squad:
        cw_5.mark()
    if sq == guard4_squad:
        cw_6.mark()
    if sq == guard5_squad:
        cw_7.mark()
    if sq == guard6_squad:
        cw_8.mark()
    if sq == taken_ultra_squad:
        cw_9.mark()
    if sq == wave1_fallen1_squad:
        cw_10.mark()
    if sq == wave1_fallen2_squad:
        cw_11.mark()
    if sq == wave1_fallen3_squad:
        cw_12.mark()
    if sq == wave1_fallen4_squad:
        cw_13.mark()
    if sq == wave1_fallen5_squad:
        cw_14.mark()
    if sq == wave1_fallen6_squad:
        cw_15.mark()
    if sq == wave2_cabal1_squad:
        cw_16.mark()
    if sq == wave2_cabal3_squad:
        cw_17.mark()
    if sq == wave2_cabal4_squad:
        cw_18.mark()
    if sq == wave2_cabal2_squad:
        cw_19.mark()
    if sq == wave2_cabal5_squad:
        cw_20.mark()
    if sq == wave2_cabal6_squad:
        cw_21.mark()
    if sq == wave3_hive1_squad:
        cw_22.mark()
    if sq == wave3_hive1_summon_squad:
        cw_23.mark()
    if sq == wave3_hive2_squad:
        cw_24.mark()
    if sq == wave3_hive3_squad:
        cw_25.mark()
    pass

def squad_gone(sq):
    if sq == guard1_squad:
        return cw_0.gone(guard1_squad, "guard1_squad", false, "")
    if sq == intruder1_squad:
        return cw_1.gone(intruder1_squad, "intruder1_squad", false, "")
    if sq == guard2_squad:
        return cw_2.gone(guard2_squad, "guard2_squad", false, "")
    if sq == guard7_squad:
        return cw_3.gone(guard7_squad, "guard7_squad", false, "")
    if sq == intruder2_squad:
        return cw_4.gone(intruder2_squad, "intruder2_squad", false, "")
    if sq == guard3_squad:
        return cw_5.gone(guard3_squad, "guard3_squad", false, "")
    if sq == guard4_squad:
        return cw_6.gone(guard4_squad, "guard4_squad", false, "")
    if sq == guard5_squad:
        return cw_7.gone(guard5_squad, "guard5_squad", false, "")
    if sq == guard6_squad:
        return cw_8.gone(guard6_squad, "guard6_squad", false, "")
    if sq == taken_ultra_squad:
        return cw_9.gone(taken_ultra_squad, "taken_ultra_squad", true, "a boss")
    if sq == wave1_fallen1_squad:
        return cw_10.gone(wave1_fallen1_squad, "wave1_fallen1_squad", false, "")
    if sq == wave1_fallen2_squad:
        return cw_11.gone(wave1_fallen2_squad, "wave1_fallen2_squad", false, "")
    if sq == wave1_fallen3_squad:
        return cw_12.gone(wave1_fallen3_squad, "wave1_fallen3_squad", false, "")
    if sq == wave1_fallen4_squad:
        return cw_13.gone(wave1_fallen4_squad, "wave1_fallen4_squad", false, "")
    if sq == wave1_fallen5_squad:
        return cw_14.gone(wave1_fallen5_squad, "wave1_fallen5_squad", false, "")
    if sq == wave1_fallen6_squad:
        return cw_15.gone(wave1_fallen6_squad, "wave1_fallen6_squad", false, "")
    if sq == wave2_cabal1_squad:
        return cw_16.gone(wave2_cabal1_squad, "wave2_cabal1_squad", false, "")
    if sq == wave2_cabal3_squad:
        return cw_17.gone(wave2_cabal3_squad, "wave2_cabal3_squad", false, "")
    if sq == wave2_cabal4_squad:
        return cw_18.gone(wave2_cabal4_squad, "wave2_cabal4_squad", false, "")
    if sq == wave2_cabal2_squad:
        return cw_19.gone(wave2_cabal2_squad, "wave2_cabal2_squad", false, "")
    if sq == wave2_cabal5_squad:
        return cw_20.gone(wave2_cabal5_squad, "wave2_cabal5_squad", false, "")
    if sq == wave2_cabal6_squad:
        return cw_21.gone(wave2_cabal6_squad, "wave2_cabal6_squad", false, "")
    if sq == wave3_hive1_squad:
        return cw_22.gone(wave3_hive1_squad, "wave3_hive1_squad", false, "")
    if sq == wave3_hive1_summon_squad:
        return cw_23.gone(wave3_hive1_summon_squad, "wave3_hive1_summon_squad", false, "")
    if sq == wave3_hive2_squad:
        return cw_24.gone(wave3_hive2_squad, "wave3_hive2_squad", true, "in the last fight of this world, before its end")
    if sq == wave3_hive3_squad:
        return cw_25.gone(wave3_hive3_squad, "wave3_hive3_squad", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(guard1_squad, "guard1_squad", false, "") or held
        held = cw_1.observe(intruder1_squad, "intruder1_squad", false, "") or held
        held = cw_2.observe(guard2_squad, "guard2_squad", false, "") or held
        held = cw_3.observe(guard7_squad, "guard7_squad", false, "") or held
        held = cw_4.observe(intruder2_squad, "intruder2_squad", false, "") or held
        held = cw_5.observe(guard3_squad, "guard3_squad", false, "") or held
        held = cw_6.observe(guard4_squad, "guard4_squad", false, "") or held
        held = cw_7.observe(guard5_squad, "guard5_squad", false, "") or held
        held = cw_8.observe(guard6_squad, "guard6_squad", false, "") or held
        held = cw_9.observe(taken_ultra_squad, "taken_ultra_squad", true, "a boss") or held
        held = cw_10.observe(wave1_fallen1_squad, "wave1_fallen1_squad", false, "") or held
        held = cw_11.observe(wave1_fallen2_squad, "wave1_fallen2_squad", false, "") or held
        held = cw_12.observe(wave1_fallen3_squad, "wave1_fallen3_squad", false, "") or held
        held = cw_13.observe(wave1_fallen4_squad, "wave1_fallen4_squad", false, "") or held
        held = cw_14.observe(wave1_fallen5_squad, "wave1_fallen5_squad", false, "") or held
        held = cw_15.observe(wave1_fallen6_squad, "wave1_fallen6_squad", false, "") or held
        held = cw_16.observe(wave2_cabal1_squad, "wave2_cabal1_squad", false, "") or held
        held = cw_17.observe(wave2_cabal3_squad, "wave2_cabal3_squad", false, "") or held
        held = cw_18.observe(wave2_cabal4_squad, "wave2_cabal4_squad", false, "") or held
        held = cw_19.observe(wave2_cabal2_squad, "wave2_cabal2_squad", false, "") or held
        held = cw_20.observe(wave2_cabal5_squad, "wave2_cabal5_squad", false, "") or held
        held = cw_21.observe(wave2_cabal6_squad, "wave2_cabal6_squad", false, "") or held
        held = cw_22.observe(wave3_hive1_squad, "wave3_hive1_squad", false, "") or held
        held = cw_23.observe(wave3_hive1_summon_squad, "wave3_hive1_summon_squad", false, "") or held
        held = cw_24.observe(wave3_hive2_squad, "wave3_hive2_squad", true, "in the last fight of this world, before its end") or held
        held = cw_25.observe(wave3_hive3_squad, "wave3_hive3_squad", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_toaster: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_23.pending() or cw_24.pending() or cw_25.pending():
            if idle_after([guard1_squad, intruder1_squad, guard2_squad, guard7_squad, intruder2_squad, guard3_squad, guard4_squad, guard5_squad, guard6_squad, taken_ultra_squad, wave1_fallen1_squad, wave1_fallen2_squad, wave1_fallen3_squad, wave1_fallen4_squad, wave1_fallen5_squad, wave1_fallen6_squad, wave2_cabal1_squad, wave2_cabal3_squad, wave2_cabal4_squad, wave2_cabal2_squad, wave2_cabal5_squad, wave2_cabal6_squad, wave3_hive1_squad, wave3_hive1_summon_squad, wave3_hive2_squad, wave3_hive3_squad], []) > 0:
                cw_0.give_up("guard1_squad", guard1_squad, false)
                cw_1.give_up("intruder1_squad", intruder1_squad, true)
                cw_2.give_up("guard2_squad", guard2_squad, true)
                cw_3.give_up("guard7_squad", guard7_squad, true)
                cw_4.give_up("intruder2_squad", intruder2_squad, true)
                cw_5.give_up("guard3_squad", guard3_squad, true)
                cw_6.give_up("guard4_squad", guard4_squad, false)
                cw_7.give_up("guard5_squad", guard5_squad, false)
                cw_8.give_up("guard6_squad", guard6_squad, false)
                cw_10.give_up("wave1_fallen1_squad", wave1_fallen1_squad, true)
                cw_11.give_up("wave1_fallen2_squad", wave1_fallen2_squad, true)
                cw_12.give_up("wave1_fallen3_squad", wave1_fallen3_squad, true)
                cw_13.give_up("wave1_fallen4_squad", wave1_fallen4_squad, true)
                cw_14.give_up("wave1_fallen5_squad", wave1_fallen5_squad, true)
                cw_15.give_up("wave1_fallen6_squad", wave1_fallen6_squad, true)
                cw_16.give_up("wave2_cabal1_squad", wave2_cabal1_squad, true)
                cw_17.give_up("wave2_cabal3_squad", wave2_cabal3_squad, true)
                cw_18.give_up("wave2_cabal4_squad", wave2_cabal4_squad, true)
                cw_19.give_up("wave2_cabal2_squad", wave2_cabal2_squad, true)
                cw_20.give_up("wave2_cabal5_squad", wave2_cabal5_squad, true)
                cw_21.give_up("wave2_cabal6_squad", wave2_cabal6_squad, true)
                cw_22.give_up("wave3_hive1_squad", wave3_hive1_squad, true)
                cw_23.give_up("wave3_hive1_summon_squad", wave3_hive1_summon_squad, true)
                cw_24.give_up("wave3_hive2_squad", wave3_hive2_squad, true)
                cw_25.give_up("wave3_hive3_squad", wave3_hive3_squad, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == intruder1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == guard2_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == guard7_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == intruder2_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == guard3_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == taken_ultra_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave1_fallen1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave1_fallen2_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave1_fallen3_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave1_fallen4_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave1_fallen5_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave1_fallen6_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave2_cabal1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave2_cabal3_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave2_cabal4_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave2_cabal2_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave2_cabal5_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave2_cabal6_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave3_hive1_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave3_hive1_summon_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave3_hive2_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave3_hive3_squad:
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
    if sq == guard1_squad:
        return cw_0.still_for()
    if sq == intruder1_squad:
        return cw_1.still_for()
    if sq == guard2_squad:
        return cw_2.still_for()
    if sq == guard7_squad:
        return cw_3.still_for()
    if sq == intruder2_squad:
        return cw_4.still_for()
    if sq == guard3_squad:
        return cw_5.still_for()
    if sq == guard4_squad:
        return cw_6.still_for()
    if sq == guard5_squad:
        return cw_7.still_for()
    if sq == guard6_squad:
        return cw_8.still_for()
    if sq == taken_ultra_squad:
        return cw_9.still_for()
    if sq == wave1_fallen1_squad:
        return cw_10.still_for()
    if sq == wave1_fallen2_squad:
        return cw_11.still_for()
    if sq == wave1_fallen3_squad:
        return cw_12.still_for()
    if sq == wave1_fallen4_squad:
        return cw_13.still_for()
    if sq == wave1_fallen5_squad:
        return cw_14.still_for()
    if sq == wave1_fallen6_squad:
        return cw_15.still_for()
    if sq == wave2_cabal1_squad:
        return cw_16.still_for()
    if sq == wave2_cabal3_squad:
        return cw_17.still_for()
    if sq == wave2_cabal4_squad:
        return cw_18.still_for()
    if sq == wave2_cabal2_squad:
        return cw_19.still_for()
    if sq == wave2_cabal5_squad:
        return cw_20.still_for()
    if sq == wave2_cabal6_squad:
        return cw_21.still_for()
    if sq == wave3_hive1_squad:
        return cw_22.still_for()
    if sq == wave3_hive1_summon_squad:
        return cw_23.still_for()
    if sq == wave3_hive2_squad:
        return cw_24.still_for()
    if sq == wave3_hive3_squad:
        return cw_25.still_for()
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

def begin_defence():
    sc_defence.wake()

# The squads in the eleven steps one run of the live capture shows them change; the placement and the wait between steps are ours, the order is capture.
script sc_defence():
    place_squads([guard1_squad, intruder1_squad], [])
    place_group([guard7_squad])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([guard2_squad, intruder2_squad])
    sleep_until(squads_dead([guard1_squad, intruder1_squad], []))
    sleep_until(squads_dead([guard2_squad, guard7_squad, intruder2_squad], []))
    place_squads([guard3_squad, guard4_squad], [])
    sleep_until_timeout(group_dead([guard3_squad, guard4_squad]), 30)  # read from recordings of the original, one observation
    place_group([guard5_squad, guard6_squad])
    sleep_until(squads_dead([guard3_squad, guard4_squad], []))
    sleep_until(squads_dead([guard5_squad, guard6_squad], []))
    place_squads([taken_ultra_squad], [])
    place_group([wave1_fallen1_squad])
    sleep(1)  # read from recordings of the original: the spacing of one recording
    place_group([wave1_fallen2_squad, wave1_fallen3_squad])
    sleep_until(squads_dead([taken_ultra_squad], []))
    sleep_until(squads_dead([wave1_fallen1_squad, wave1_fallen2_squad, wave1_fallen3_squad], []))
    place_squads([wave1_fallen4_squad, wave1_fallen5_squad, wave1_fallen6_squad], [])
    sleep_until(squads_dead([wave1_fallen4_squad, wave1_fallen5_squad, wave1_fallen6_squad], []))
    place_squads([wave2_cabal1_squad, wave2_cabal3_squad, wave2_cabal4_squad], [])
    sleep_until(squads_dead([wave2_cabal1_squad, wave2_cabal3_squad, wave2_cabal4_squad], []))
    place_squads([wave2_cabal2_squad, wave2_cabal5_squad, wave2_cabal6_squad, wave3_hive1_squad, wave3_hive1_summon_squad], [])
    sleep_until(squads_dead([wave2_cabal2_squad, wave2_cabal5_squad, wave2_cabal6_squad, wave3_hive1_squad, wave3_hive1_summon_squad], []))
    place_squads([wave3_hive2_squad], [])
    sleep_until(squads_dead([wave3_hive2_squad], []))
    place_squads([wave3_hive3_squad], [])
    sleep_until(squads_dead([wave3_hive3_squad], []))
    defence_done = true

def defence_cleared():
    return defence_done

# Every player of the party has been here (with one player: it has been here).
def passed():
    return guard1_squad.area_passed()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(taken_ultra_squad.was_reported_alive())
    sleep(2)
    bundle_24360d4c.tos0100_dialogue.cue_start()
# end of recorded sequences
