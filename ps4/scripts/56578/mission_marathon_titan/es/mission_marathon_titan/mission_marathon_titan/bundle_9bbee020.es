# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_marathon_titan\mission_marathon_titan\bundle_9bbee020.es
#
# The solar forge: the bundle 0x9bbee020 (slice set 0; no name found for it). Written: the forge
# object, its spark and the ghost scan sphere, the six laser beam objects, the three beam squads
# (one focus, two emitters), the eight ambush squads with their eight cloud squads, and the two
# laser placements (pf_placement_activate_laser and pf_placement_focus_laser, each an object with
# an interactable). The first emitter with the first laser, the second emitter and the focus squad
# with the second, and the ambush squads in two groups of four are ours (inferred from the names).
# Not written: the two enemy objectives (obj_pre_forge and obj_ambush), the squad members (the
# goblins and clouds), the three devices (d_*), the two laser activation sequences, the laser
# origins, the squad group, the firing areas and influencer sets: nothing says what places them.

@activity_bundle(0x9bbee020)
bool lasers1_done = false
bool lasers2_done = false
bool ambush_done = false
object o_solar_forge
object o_ghost_scan_sphere
object o_solar_forge_spark
squad sq_beam_emitter01
object o_laser1a
object o_laser1b
object o_laser1c
object o_laser1d
squad sq_beam_emitter02
squad sq_beam_focus01
object o_laser2a
object o_laser2b
squad sq_ambush01
squad sq_ambush02
squad sq_ambush03
squad sq_ambush04
squad sq_ambush_cloud01
squad sq_ambush_cloud02
squad sq_ambush_cloud03
squad sq_ambush_cloud04
squad sq_ambush05
squad sq_ambush06
squad sq_ambush07
squad sq_ambush08
squad sq_ambush_cloud05
squad sq_ambush_cloud06
squad sq_ambush_cloud07
squad sq_ambush_cloud08
mission_marathon_titan_interact pf_placement_activate_laser
mission_marathon_titan_interact pf_placement_focus_laser
mission_marathon_titan_squadwait cw_0
mission_marathon_titan_squadwait cw_1
mission_marathon_titan_squadwait cw_2
mission_marathon_titan_squadwait cw_3
mission_marathon_titan_squadwait cw_4
mission_marathon_titan_squadwait cw_5
mission_marathon_titan_squadwait cw_6
mission_marathon_titan_squadwait cw_7
mission_marathon_titan_squadwait cw_8
mission_marathon_titan_squadwait cw_9
mission_marathon_titan_squadwait cw_10
mission_marathon_titan_squadwait cw_11
mission_marathon_titan_squadwait cw_12
mission_marathon_titan_squadwait cw_13
mission_marathon_titan_squadwait cw_14
mission_marathon_titan_squadwait cw_15
mission_marathon_titan_squadwait cw_16
mission_marathon_titan_squadwait cw_17
mission_marathon_titan_squadwait cw_18

def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_marathon_titan_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_beam_emitter01:
        cw_0.mark()
    if sq == sq_beam_emitter02:
        cw_1.mark()
    if sq == sq_beam_focus01:
        cw_2.mark()
    if sq == sq_ambush01:
        cw_3.mark()
    if sq == sq_ambush02:
        cw_4.mark()
    if sq == sq_ambush03:
        cw_5.mark()
    if sq == sq_ambush04:
        cw_6.mark()
    if sq == sq_ambush_cloud01:
        cw_7.mark()
    if sq == sq_ambush_cloud02:
        cw_8.mark()
    if sq == sq_ambush_cloud03:
        cw_9.mark()
    if sq == sq_ambush_cloud04:
        cw_10.mark()
    if sq == sq_ambush05:
        cw_11.mark()
    if sq == sq_ambush06:
        cw_12.mark()
    if sq == sq_ambush07:
        cw_13.mark()
    if sq == sq_ambush08:
        cw_14.mark()
    if sq == sq_ambush_cloud05:
        cw_15.mark()
    if sq == sq_ambush_cloud06:
        cw_16.mark()
    if sq == sq_ambush_cloud07:
        cw_17.mark()
    if sq == sq_ambush_cloud08:
        cw_18.mark()
    pass

def squad_gone(sq):
    if sq == sq_beam_emitter01:
        return cw_0.gone(sq_beam_emitter01, "sq_beam_emitter01", false, "")
    if sq == sq_beam_emitter02:
        return cw_1.gone(sq_beam_emitter02, "sq_beam_emitter02", false, "")
    if sq == sq_beam_focus01:
        return cw_2.gone(sq_beam_focus01, "sq_beam_focus01", false, "")
    if sq == sq_ambush01:
        return cw_3.gone(sq_ambush01, "sq_ambush01", true, "in the last fight of this world, before its end")
    if sq == sq_ambush02:
        return cw_4.gone(sq_ambush02, "sq_ambush02", true, "in the last fight of this world, before its end")
    if sq == sq_ambush03:
        return cw_5.gone(sq_ambush03, "sq_ambush03", true, "in the last fight of this world, before its end")
    if sq == sq_ambush04:
        return cw_6.gone(sq_ambush04, "sq_ambush04", true, "in the last fight of this world, before its end")
    if sq == sq_ambush_cloud01:
        return cw_7.skip("sq_ambush_cloud01")
    if sq == sq_ambush_cloud02:
        return cw_8.skip("sq_ambush_cloud02")
    if sq == sq_ambush_cloud03:
        return cw_9.skip("sq_ambush_cloud03")
    if sq == sq_ambush_cloud04:
        return cw_10.skip("sq_ambush_cloud04")
    if sq == sq_ambush05:
        return cw_11.gone(sq_ambush05, "sq_ambush05", true, "in the last fight of this world, before its end")
    if sq == sq_ambush06:
        return cw_12.gone(sq_ambush06, "sq_ambush06", true, "in the last fight of this world, before its end")
    if sq == sq_ambush07:
        return cw_13.gone(sq_ambush07, "sq_ambush07", true, "in the last fight of this world, before its end")
    if sq == sq_ambush08:
        return cw_14.gone(sq_ambush08, "sq_ambush08", true, "in the last fight of this world, before its end")
    if sq == sq_ambush_cloud05:
        return cw_15.skip("sq_ambush_cloud05")
    if sq == sq_ambush_cloud06:
        return cw_16.skip("sq_ambush_cloud06")
    if sq == sq_ambush_cloud07:
        return cw_17.skip("sq_ambush_cloud07")
    if sq == sq_ambush_cloud08:
        return cw_18.skip("sq_ambush_cloud08")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_beam_emitter01, "sq_beam_emitter01", false, "") or held
        held = cw_1.observe(sq_beam_emitter02, "sq_beam_emitter02", false, "") or held
        held = cw_2.observe(sq_beam_focus01, "sq_beam_focus01", false, "") or held
        held = cw_3.observe(sq_ambush01, "sq_ambush01", true, "in the last fight of this world, before its end") or held
        held = cw_4.observe(sq_ambush02, "sq_ambush02", true, "in the last fight of this world, before its end") or held
        held = cw_5.observe(sq_ambush03, "sq_ambush03", true, "in the last fight of this world, before its end") or held
        held = cw_6.observe(sq_ambush04, "sq_ambush04", true, "in the last fight of this world, before its end") or held
        held = cw_11.observe(sq_ambush05, "sq_ambush05", true, "in the last fight of this world, before its end") or held
        held = cw_12.observe(sq_ambush06, "sq_ambush06", true, "in the last fight of this world, before its end") or held
        held = cw_13.observe(sq_ambush07, "sq_ambush07", true, "in the last fight of this world, before its end") or held
        held = cw_14.observe(sq_ambush08, "sq_ambush08", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_marathon_titan: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending():
            if idle_after([sq_beam_emitter01, sq_beam_emitter02, sq_beam_focus01, sq_ambush01, sq_ambush02, sq_ambush03, sq_ambush04, sq_ambush05, sq_ambush06, sq_ambush07, sq_ambush08], []) > 0:
                cw_0.give_up("sq_beam_emitter01", sq_beam_emitter01, false)
                cw_1.give_up("sq_beam_emitter02", sq_beam_emitter02, false)
                cw_2.give_up("sq_beam_focus01", sq_beam_focus01, false)
                cw_3.give_up("sq_ambush01", sq_ambush01, false)
                cw_4.give_up("sq_ambush02", sq_ambush02, false)
                cw_5.give_up("sq_ambush03", sq_ambush03, false)
                cw_6.give_up("sq_ambush04", sq_ambush04, false)
                cw_11.give_up("sq_ambush05", sq_ambush05, false)
                cw_12.give_up("sq_ambush06", sq_ambush06, false)
                cw_13.give_up("sq_ambush07", sq_ambush07, false)
                cw_14.give_up("sq_ambush08", sq_ambush08, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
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
    if sq == sq_beam_emitter01:
        return cw_0.still_for()
    if sq == sq_beam_emitter02:
        return cw_1.still_for()
    if sq == sq_beam_focus01:
        return cw_2.still_for()
    if sq == sq_ambush01:
        return cw_3.still_for()
    if sq == sq_ambush02:
        return cw_4.still_for()
    if sq == sq_ambush03:
        return cw_5.still_for()
    if sq == sq_ambush04:
        return cw_6.still_for()
    if sq == sq_ambush05:
        return cw_11.still_for()
    if sq == sq_ambush06:
        return cw_12.still_for()
    if sq == sq_ambush07:
        return cw_13.still_for()
    if sq == sq_ambush08:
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

def raise_forge():
    o_solar_forge.create()
    o_ghost_scan_sphere.create()

def light_forge():
    o_solar_forge_spark.create()

def begin_activate():
    pf_placement_activate_laser.arm()
    begin_lasers1()

def activate_used():
    return pf_placement_activate_laser.used()

def activate_disarm():
    pf_placement_activate_laser.disarm()

def begin_focus():
    pf_placement_focus_laser.arm()
    begin_lasers2()

def focus_used():
    return pf_placement_focus_laser.used()

def focus_disarm():
    pf_placement_focus_laser.disarm()

def begin_lasers1():
    sc_lasers1.wake()

script sc_lasers1():
    place_squads([sq_beam_emitter01], [])
    sleep_until(squads_dead([sq_beam_emitter01], []))
    o_laser1a.create()
    o_laser1b.create()
    o_laser1c.create()
    o_laser1d.create()
    lasers1_done = true

def lasers1_cleared():
    return lasers1_done

def begin_lasers2():
    sc_lasers2.wake()

script sc_lasers2():
    place_squads([sq_beam_emitter02, sq_beam_focus01], [])
    sleep_until(squads_dead([sq_beam_emitter02, sq_beam_focus01], []))
    o_laser2a.create()
    o_laser2b.create()
    lasers2_done = true

def lasers2_cleared():
    return lasers2_done

def begin_ambush():
    sc_ambush.wake()

script sc_ambush():
    place_squads([sq_ambush01, sq_ambush02, sq_ambush03, sq_ambush04, sq_ambush_cloud01, sq_ambush_cloud02, sq_ambush_cloud03, sq_ambush_cloud04], [])
    sleep_until(squads_dead([sq_ambush01, sq_ambush02, sq_ambush03, sq_ambush04, sq_ambush_cloud01, sq_ambush_cloud02, sq_ambush_cloud03, sq_ambush_cloud04], []))
    place_squads([sq_ambush05, sq_ambush06, sq_ambush07, sq_ambush08, sq_ambush_cloud05, sq_ambush_cloud06, sq_ambush_cloud07, sq_ambush_cloud08], [])
    sleep_until(squads_dead([sq_ambush05, sq_ambush06, sq_ambush07, sq_ambush08, sq_ambush_cloud05, sq_ambush_cloud06, sq_ambush_cloud07, sq_ambush_cloud08], []))
    ambush_done = true

def ambush_cleared():
    return ambush_done
