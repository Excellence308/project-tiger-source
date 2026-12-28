# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_lobster\strike_lobster\enc_ruins_lobster.es
#
# The ruins: the encounter of ruins_phase, in the bundle enc_ruins_lobster (slice set 216, the
# region vex_ruins). The four ledge squads, the three warp storms (members __storm), the nine
# strike squads (sq_strike01_4, _6, _8 and the same for 02 and 03) and the boss (squad sq_boss,
# member __ultra_hydra) with its six guards. Every squad also has a _taken copy (the plain set is
# placed, ours). Authored from the row names; the order, and which squad belongs to which
# objective, are ours. Not written: the four Blight prefabs, the relics (four objects with their
# filters and shatter and well hop-ons), the three wells of light with their monitors and volumes,
# the four Vex block doors and their objects, the ring, aperture, step and Taken area-effect
# objects, the mines, the turret prefab, the ammo drops, the candy objects, the quarantine and
# numbered monitors and volumes, the boss's invincibility, shield and void-mark hop-ons, the safe
# volume and the AI objectives.

@activity_bundle("enc_ruins_lobster")
bool ledge_done = false
bool waves_done = false
bool boss_done = false
trigger_volume tv_ledge
player_trigger pt_ledge bind(tv_ledge)
trigger_volume tv_kickoff
player_trigger pt_kickoff bind(tv_kickoff)
squad_member sq_boss__ultra_hydra
squad_member warpstorm01__storm
squad_member warpstorm02__storm
squad_member warpstorm03__storm
squad sq_ruins_ledge01
squad sq_ruins_ledge02
squad sq_ruins_ledge03
squad sq_ruins_ledge04
squad warpstorm01
squad warpstorm02
squad warpstorm03
squad sq_strike01_4
squad sq_strike01_6
squad sq_strike01_8
squad sq_strike02_4
squad sq_strike02_6
squad sq_strike02_8
squad sq_strike03_4
squad sq_strike03_6
squad sq_strike03_8
squad sq_boss
squad sq_boss_guard01
squad sq_boss_guard02
squad sq_boss_guard03
squad sq_boss_guard04
squad sq_boss_guard05
squad sq_boss_guard06
strike_lobster_squadwait cw_0
strike_lobster_squadwait cw_1
strike_lobster_squadwait cw_2
strike_lobster_squadwait cw_3
strike_lobster_squadwait cw_4
strike_lobster_squadwait cw_5
strike_lobster_squadwait cw_6
strike_lobster_squadwait cw_7
strike_lobster_squadwait cw_8
strike_lobster_squadwait cw_9
strike_lobster_squadwait cw_10
strike_lobster_squadwait cw_11
strike_lobster_squadwait cw_12
strike_lobster_squadwait cw_13
strike_lobster_squadwait cw_14
strike_lobster_squadwait cw_15
strike_lobster_squadwait cw_16
strike_lobster_squadwait cw_17
strike_lobster_squadwait cw_18
strike_lobster_squadwait cw_19
strike_lobster_squadwait cw_20
strike_lobster_squadwait cw_21
strike_lobster_squadwait cw_22

def arm_squad(sq):
    pass

# The wait on a squad (ours, see strike_lobster_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_ruins_ledge01:
        cw_0.mark()
    if sq == sq_ruins_ledge02:
        cw_1.mark()
    if sq == sq_ruins_ledge03:
        cw_2.mark()
    if sq == sq_ruins_ledge04:
        cw_3.mark()
    if sq == warpstorm01:
        cw_4.mark()
    if sq == warpstorm02:
        cw_5.mark()
    if sq == warpstorm03:
        cw_6.mark()
    if sq == sq_strike01_4:
        cw_7.mark()
    if sq == sq_strike01_6:
        cw_8.mark()
    if sq == sq_strike01_8:
        cw_9.mark()
    if sq == sq_strike02_4:
        cw_10.mark()
    if sq == sq_strike02_6:
        cw_11.mark()
    if sq == sq_strike02_8:
        cw_12.mark()
    if sq == sq_strike03_4:
        cw_13.mark()
    if sq == sq_strike03_6:
        cw_14.mark()
    if sq == sq_strike03_8:
        cw_15.mark()
    if sq == sq_boss:
        cw_16.mark()
    if sq == sq_boss_guard01:
        cw_17.mark()
    if sq == sq_boss_guard02:
        cw_18.mark()
    if sq == sq_boss_guard03:
        cw_19.mark()
    if sq == sq_boss_guard04:
        cw_20.mark()
    if sq == sq_boss_guard05:
        cw_21.mark()
    if sq == sq_boss_guard06:
        cw_22.mark()
    pass

def squad_gone(sq):
    if sq == sq_ruins_ledge01:
        return cw_0.gone(sq_ruins_ledge01, "sq_ruins_ledge01", false, "")
    if sq == sq_ruins_ledge02:
        return cw_1.gone(sq_ruins_ledge02, "sq_ruins_ledge02", false, "")
    if sq == sq_ruins_ledge03:
        return cw_2.gone(sq_ruins_ledge03, "sq_ruins_ledge03", false, "")
    if sq == sq_ruins_ledge04:
        return cw_3.gone(sq_ruins_ledge04, "sq_ruins_ledge04", false, "")
    if sq == warpstorm01:
        return cw_4.gone(warpstorm01, "warpstorm01", false, "")
    if sq == warpstorm02:
        return cw_5.gone(warpstorm02, "warpstorm02", false, "")
    if sq == warpstorm03:
        return cw_6.gone(warpstorm03, "warpstorm03", false, "")
    if sq == sq_strike01_4:
        return cw_7.gone(sq_strike01_4, "sq_strike01_4", false, "")
    if sq == sq_strike01_6:
        return cw_8.gone(sq_strike01_6, "sq_strike01_6", false, "")
    if sq == sq_strike01_8:
        return cw_9.gone(sq_strike01_8, "sq_strike01_8", false, "")
    if sq == sq_strike02_4:
        return cw_10.gone(sq_strike02_4, "sq_strike02_4", false, "")
    if sq == sq_strike02_6:
        return cw_11.gone(sq_strike02_6, "sq_strike02_6", false, "")
    if sq == sq_strike02_8:
        return cw_12.gone(sq_strike02_8, "sq_strike02_8", false, "")
    if sq == sq_strike03_4:
        return cw_13.gone(sq_strike03_4, "sq_strike03_4", false, "")
    if sq == sq_strike03_6:
        return cw_14.gone(sq_strike03_6, "sq_strike03_6", false, "")
    if sq == sq_strike03_8:
        return cw_15.gone(sq_strike03_8, "sq_strike03_8", false, "")
    if sq == sq_boss:
        return cw_16.gone(sq_boss, "sq_boss", true, "in the last fight of this world, before its end")
    if sq == sq_boss_guard01:
        return cw_17.gone(sq_boss_guard01, "sq_boss_guard01", true, "in the last fight of this world, before its end")
    if sq == sq_boss_guard02:
        return cw_18.gone(sq_boss_guard02, "sq_boss_guard02", true, "in the last fight of this world, before its end")
    if sq == sq_boss_guard03:
        return cw_19.gone(sq_boss_guard03, "sq_boss_guard03", true, "in the last fight of this world, before its end")
    if sq == sq_boss_guard04:
        return cw_20.gone(sq_boss_guard04, "sq_boss_guard04", true, "in the last fight of this world, before its end")
    if sq == sq_boss_guard05:
        return cw_21.gone(sq_boss_guard05, "sq_boss_guard05", true, "in the last fight of this world, before its end")
    if sq == sq_boss_guard06:
        return cw_22.gone(sq_boss_guard06, "sq_boss_guard06", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_ruins_ledge01, "sq_ruins_ledge01", false, "") or held
        held = cw_1.observe(sq_ruins_ledge02, "sq_ruins_ledge02", false, "") or held
        held = cw_2.observe(sq_ruins_ledge03, "sq_ruins_ledge03", false, "") or held
        held = cw_3.observe(sq_ruins_ledge04, "sq_ruins_ledge04", false, "") or held
        held = cw_4.observe(warpstorm01, "warpstorm01", false, "") or held
        held = cw_5.observe(warpstorm02, "warpstorm02", false, "") or held
        held = cw_6.observe(warpstorm03, "warpstorm03", false, "") or held
        held = cw_7.observe(sq_strike01_4, "sq_strike01_4", false, "") or held
        held = cw_8.observe(sq_strike01_6, "sq_strike01_6", false, "") or held
        held = cw_9.observe(sq_strike01_8, "sq_strike01_8", false, "") or held
        held = cw_10.observe(sq_strike02_4, "sq_strike02_4", false, "") or held
        held = cw_11.observe(sq_strike02_6, "sq_strike02_6", false, "") or held
        held = cw_12.observe(sq_strike02_8, "sq_strike02_8", false, "") or held
        held = cw_13.observe(sq_strike03_4, "sq_strike03_4", false, "") or held
        held = cw_14.observe(sq_strike03_6, "sq_strike03_6", false, "") or held
        held = cw_15.observe(sq_strike03_8, "sq_strike03_8", false, "") or held
        held = cw_16.observe(sq_boss, "sq_boss", true, "in the last fight of this world, before its end") or held
        held = cw_17.observe(sq_boss_guard01, "sq_boss_guard01", true, "in the last fight of this world, before its end") or held
        held = cw_18.observe(sq_boss_guard02, "sq_boss_guard02", true, "in the last fight of this world, before its end") or held
        held = cw_19.observe(sq_boss_guard03, "sq_boss_guard03", true, "in the last fight of this world, before its end") or held
        held = cw_20.observe(sq_boss_guard04, "sq_boss_guard04", true, "in the last fight of this world, before its end") or held
        held = cw_21.observe(sq_boss_guard05, "sq_boss_guard05", true, "in the last fight of this world, before its end") or held
        held = cw_22.observe(sq_boss_guard06, "sq_boss_guard06", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_lobster: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending():
            if idle_after([sq_ruins_ledge01, sq_ruins_ledge02, sq_ruins_ledge03, sq_ruins_ledge04, warpstorm01, warpstorm02, warpstorm03, sq_strike01_4, sq_strike01_6, sq_strike01_8, sq_strike02_4, sq_strike02_6, sq_strike02_8, sq_strike03_4, sq_strike03_6, sq_strike03_8, sq_boss, sq_boss_guard01, sq_boss_guard02, sq_boss_guard03, sq_boss_guard04, sq_boss_guard05, sq_boss_guard06], []) > 0:
                cw_0.give_up("sq_ruins_ledge01", sq_ruins_ledge01, true)
                cw_1.give_up("sq_ruins_ledge02", sq_ruins_ledge02, true)
                cw_2.give_up("sq_ruins_ledge03", sq_ruins_ledge03, true)
                cw_3.give_up("sq_ruins_ledge04", sq_ruins_ledge04, true)
                cw_4.give_up("warpstorm01", warpstorm01, true)
                cw_5.give_up("warpstorm02", warpstorm02, true)
                cw_6.give_up("warpstorm03", warpstorm03, true)
                cw_7.give_up("sq_strike01_4", sq_strike01_4, false)
                cw_8.give_up("sq_strike01_6", sq_strike01_6, false)
                cw_9.give_up("sq_strike01_8", sq_strike01_8, false)
                cw_10.give_up("sq_strike02_4", sq_strike02_4, false)
                cw_11.give_up("sq_strike02_6", sq_strike02_6, false)
                cw_12.give_up("sq_strike02_8", sq_strike02_8, false)
                cw_13.give_up("sq_strike03_4", sq_strike03_4, false)
                cw_14.give_up("sq_strike03_6", sq_strike03_6, false)
                cw_15.give_up("sq_strike03_8", sq_strike03_8, false)
                cw_17.give_up("sq_boss_guard01", sq_boss_guard01, true)
                cw_18.give_up("sq_boss_guard02", sq_boss_guard02, true)
                cw_19.give_up("sq_boss_guard03", sq_boss_guard03, true)
                cw_20.give_up("sq_boss_guard04", sq_boss_guard04, true)
                cw_21.give_up("sq_boss_guard05", sq_boss_guard05, true)
                cw_22.give_up("sq_boss_guard06", sq_boss_guard06, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_ruins_ledge01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ruins_ledge02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ruins_ledge03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_ruins_ledge04:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == warpstorm01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == warpstorm02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == warpstorm03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_guard01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_guard02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_guard03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_guard04:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_guard05:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_guard06:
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
    if sq == sq_ruins_ledge01:
        return cw_0.still_for()
    if sq == sq_ruins_ledge02:
        return cw_1.still_for()
    if sq == sq_ruins_ledge03:
        return cw_2.still_for()
    if sq == sq_ruins_ledge04:
        return cw_3.still_for()
    if sq == warpstorm01:
        return cw_4.still_for()
    if sq == warpstorm02:
        return cw_5.still_for()
    if sq == warpstorm03:
        return cw_6.still_for()
    if sq == sq_strike01_4:
        return cw_7.still_for()
    if sq == sq_strike01_6:
        return cw_8.still_for()
    if sq == sq_strike01_8:
        return cw_9.still_for()
    if sq == sq_strike02_4:
        return cw_10.still_for()
    if sq == sq_strike02_6:
        return cw_11.still_for()
    if sq == sq_strike02_8:
        return cw_12.still_for()
    if sq == sq_strike03_4:
        return cw_13.still_for()
    if sq == sq_strike03_6:
        return cw_14.still_for()
    if sq == sq_strike03_8:
        return cw_15.still_for()
    if sq == sq_boss:
        return cw_16.still_for()
    if sq == sq_boss_guard01:
        return cw_17.still_for()
    if sq == sq_boss_guard02:
        return cw_18.still_for()
    if sq == sq_boss_guard03:
        return cw_19.still_for()
    if sq == sq_boss_guard04:
        return cw_20.still_for()
    if sq == sq_boss_guard05:
        return cw_21.still_for()
    if sq == sq_boss_guard06:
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

# The party is in the ruins.
def entered():
    return pt_ledge.is_triggered()

def begin_ledge():
    sc_ledge.wake()

script sc_ledge():
    pt_ledge.reset()
    sleep_until(pt_ledge.is_triggered())
    fight([sq_ruins_ledge01, sq_ruins_ledge02, sq_ruins_ledge03, sq_ruins_ledge04], [])
    ledge_done = true

def ledge_cleared():
    return ledge_done

def begin_waves():
    sc_waves.wake()

# The kick-off volume releases the warp storms and the three strike waves, one after the other.
script sc_waves():
    pt_kickoff.reset()
    sleep_until(pt_kickoff.is_triggered())
    fight([warpstorm01, warpstorm02, warpstorm03], [])
    fight([sq_strike01_4, sq_strike01_6, sq_strike01_8], [])
    fight([sq_strike02_4, sq_strike02_6, sq_strike02_8], [])
    fight([sq_strike03_4, sq_strike03_6, sq_strike03_8], [])
    waves_done = true

def waves_cleared():
    return waves_done

def begin_boss():
    sc_boss.wake()

script sc_boss():
    place_squads([sq_boss, sq_boss_guard01, sq_boss_guard02, sq_boss_guard03, sq_boss_guard04, sq_boss_guard05, sq_boss_guard06], [])
    wait_fall(sq_boss__ultra_hydra)
    sleep_until(squads_dead([sq_boss, sq_boss_guard01, sq_boss_guard02, sq_boss_guard03, sq_boss_guard04, sq_boss_guard05, sq_boss_guard06], []))
    boss_done = true

def boss_cleared():
    return boss_done

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_ruins_ledge01.area_passed()
