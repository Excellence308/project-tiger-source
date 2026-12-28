# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mars_portal_1\mars_portal_1\enc_atrium_portal1.es
#
# The atrium: the encounter of phase00 to phase03, in the bundle enc_atrium_portal1.
# Four office squads, two gates each with Cabal squads and a mini-boss (a psion
# major with two helper squads), the lower and upper atrium squads, two doors the party
# hacks (pf_io_door1 and pf_io_door2) and the atrium's trigger. Authored from the
# row names; which squads belong to which kill objective, and the order inside it,
# are ours. Not written: the scenery doors (o_dummy_*, nine), the Cabal drop path (cps),
# the AI objectives, the squad groups (the rows list no children), the firing areas
# and the kill volume.

@activity_bundle("enc_atrium_portal1")
mars_portal_1_interact pf_io_door1
mars_portal_1_interact pf_io_door2
bool first_done = false
bool second_done = false
squad sq_office_cabal01
squad sq_office_cabal02
squad sq_office_cabal03
squad sq_office_cabal04
squad sq_gate01_cabal01a
squad sq_gate01_cabal01b
squad sq_gate01_cabal02
squad sq_gate01_cabal03a
squad sq_gate01_cabal03b
squad sq_gate01_miniboss
squad sq_gate01_miniboss_helper01
squad sq_gate01_miniboss_helper02
squad sq_atriumlower_cabal01a
squad sq_atriumlower_cabal01b
squad sq_atriumlower_cabal02a
squad sq_atriumlower_cabal02b
squad sq_atriumupper_cabal01
squad sq_atriumupper_cabal02
squad sq_gate02_cabal01
squad sq_gate02_cabal02a
squad sq_gate02_cabal02b
squad sq_gate02_cabal03
squad sq_gate02_cabal04
squad sq_gate02_miniboss
squad sq_gate02_miniboss_helper01
squad sq_gate02_miniboss_helper02
mars_portal_1_squadwait cw_0
mars_portal_1_squadwait cw_1
mars_portal_1_squadwait cw_2
mars_portal_1_squadwait cw_3
mars_portal_1_squadwait cw_5
mars_portal_1_squadwait cw_6
mars_portal_1_squadwait cw_7
mars_portal_1_squadwait cw_9
mars_portal_1_squadwait cw_10
mars_portal_1_squadwait cw_11
mars_portal_1_squadwait cw_14
mars_portal_1_squadwait cw_15
mars_portal_1_squadwait cw_16
mars_portal_1_squadwait cw_17
mars_portal_1_squadwait cw_18
mars_portal_1_squadwait cw_19
mars_portal_1_squadwait cw_20
mars_portal_1_squadwait cw_21
mars_portal_1_squadwait cw_22
mars_portal_1_squadwait cw_23
mars_portal_1_squadwait cw_24
mars_portal_1_squadwait cw_25

# The wait on a squad (ours, see mars_portal_1_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
object o_dummy_dn_ele_door_nw
object o_dummy_dn_ele_door_se
object o_dummy_door_atrium_to_dt_portal
object o_dummy_up_ele_door_sw
object o_dummy_door1
object o_dummy_door2
encounter_handle bundle_edfb1e57  # recorded sequences
def carry_mark(sq):
    if sq == sq_office_cabal01:
        cw_0.mark()
    if sq == sq_office_cabal02:
        cw_1.mark()
    if sq == sq_office_cabal03:
        cw_2.mark()
    if sq == sq_office_cabal04:
        cw_3.mark()
    if sq == sq_gate01_cabal01b:
        cw_5.mark()
    if sq == sq_gate01_cabal02:
        cw_6.mark()
    if sq == sq_gate01_cabal03a:
        cw_7.mark()
    if sq == sq_gate01_miniboss:
        cw_9.mark()
    if sq == sq_gate01_miniboss_helper01:
        cw_10.mark()
    if sq == sq_gate01_miniboss_helper02:
        cw_11.mark()
    if sq == sq_atriumlower_cabal02a:
        cw_14.mark()
    if sq == sq_atriumlower_cabal02b:
        cw_15.mark()
    if sq == sq_atriumupper_cabal01:
        cw_16.mark()
    if sq == sq_atriumupper_cabal02:
        cw_17.mark()
    if sq == sq_gate02_cabal01:
        cw_18.mark()
    if sq == sq_gate02_cabal02a:
        cw_19.mark()
    if sq == sq_gate02_cabal02b:
        cw_20.mark()
    if sq == sq_gate02_cabal03:
        cw_21.mark()
    if sq == sq_gate02_cabal04:
        cw_22.mark()
    if sq == sq_gate02_miniboss:
        cw_23.mark()
    if sq == sq_gate02_miniboss_helper01:
        cw_24.mark()
    if sq == sq_gate02_miniboss_helper02:
        cw_25.mark()
    pass

def squad_gone(sq):
    if sq == sq_office_cabal01:
        return cw_0.gone(sq_office_cabal01, "sq_office_cabal01", false, "")
    if sq == sq_office_cabal02:
        return cw_1.gone(sq_office_cabal02, "sq_office_cabal02", false, "")
    if sq == sq_office_cabal03:
        return cw_2.gone(sq_office_cabal03, "sq_office_cabal03", false, "")
    if sq == sq_office_cabal04:
        return cw_3.gone(sq_office_cabal04, "sq_office_cabal04", false, "")
    if sq == sq_gate01_cabal01b:
        return cw_5.gone(sq_gate01_cabal01b, "sq_gate01_cabal01b", false, "")
    if sq == sq_gate01_cabal02:
        return cw_6.gone(sq_gate01_cabal02, "sq_gate01_cabal02", false, "")
    if sq == sq_gate01_cabal03a:
        return cw_7.gone(sq_gate01_cabal03a, "sq_gate01_cabal03a", false, "")
    if sq == sq_gate01_miniboss:
        return cw_9.gone(sq_gate01_miniboss, "sq_gate01_miniboss", true, "a boss")
    if sq == sq_gate01_miniboss_helper01:
        return cw_10.gone(sq_gate01_miniboss_helper01, "sq_gate01_miniboss_helper01", false, "")
    if sq == sq_gate01_miniboss_helper02:
        return cw_11.gone(sq_gate01_miniboss_helper02, "sq_gate01_miniboss_helper02", false, "")
    if sq == sq_atriumlower_cabal02a:
        return cw_14.gone(sq_atriumlower_cabal02a, "sq_atriumlower_cabal02a", false, "")
    if sq == sq_atriumlower_cabal02b:
        return cw_15.gone(sq_atriumlower_cabal02b, "sq_atriumlower_cabal02b", false, "")
    if sq == sq_atriumupper_cabal01:
        return cw_16.gone(sq_atriumupper_cabal01, "sq_atriumupper_cabal01", false, "")
    if sq == sq_atriumupper_cabal02:
        return cw_17.gone(sq_atriumupper_cabal02, "sq_atriumupper_cabal02", false, "")
    if sq == sq_gate02_cabal01:
        return cw_18.gone(sq_gate02_cabal01, "sq_gate02_cabal01", false, "")
    if sq == sq_gate02_cabal02a:
        return cw_19.gone(sq_gate02_cabal02a, "sq_gate02_cabal02a", false, "")
    if sq == sq_gate02_cabal02b:
        return cw_20.gone(sq_gate02_cabal02b, "sq_gate02_cabal02b", false, "")
    if sq == sq_gate02_cabal03:
        return cw_21.gone(sq_gate02_cabal03, "sq_gate02_cabal03", false, "")
    if sq == sq_gate02_cabal04:
        return cw_22.gone(sq_gate02_cabal04, "sq_gate02_cabal04", false, "")
    if sq == sq_gate02_miniboss:
        return cw_23.gone(sq_gate02_miniboss, "sq_gate02_miniboss", true, "a boss")
    if sq == sq_gate02_miniboss_helper01:
        return cw_24.gone(sq_gate02_miniboss_helper01, "sq_gate02_miniboss_helper01", false, "")
    if sq == sq_gate02_miniboss_helper02:
        return cw_25.gone(sq_gate02_miniboss_helper02, "sq_gate02_miniboss_helper02", false, "")
    return sq.alive_count() == 0

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_gate01_cabal01b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_gate01_miniboss:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_gate01_miniboss_helper01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_gate01_miniboss_helper02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_atriumlower_cabal02b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_gate02_miniboss:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_gate02_miniboss_helper01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_gate02_miniboss_helper02:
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
    if sq == sq_office_cabal01:
        return cw_0.still_for()
    if sq == sq_office_cabal02:
        return cw_1.still_for()
    if sq == sq_office_cabal03:
        return cw_2.still_for()
    if sq == sq_office_cabal04:
        return cw_3.still_for()
    if sq == sq_gate01_cabal01b:
        return cw_5.still_for()
    if sq == sq_gate01_cabal02:
        return cw_6.still_for()
    if sq == sq_gate01_cabal03a:
        return cw_7.still_for()
    if sq == sq_gate01_miniboss:
        return cw_9.still_for()
    if sq == sq_gate01_miniboss_helper01:
        return cw_10.still_for()
    if sq == sq_gate01_miniboss_helper02:
        return cw_11.still_for()
    if sq == sq_atriumlower_cabal02a:
        return cw_14.still_for()
    if sq == sq_atriumlower_cabal02b:
        return cw_15.still_for()
    if sq == sq_atriumupper_cabal01:
        return cw_16.still_for()
    if sq == sq_atriumupper_cabal02:
        return cw_17.still_for()
    if sq == sq_gate02_cabal01:
        return cw_18.still_for()
    if sq == sq_gate02_cabal02a:
        return cw_19.still_for()
    if sq == sq_gate02_cabal02b:
        return cw_20.still_for()
    if sq == sq_gate02_cabal03:
        return cw_21.still_for()
    if sq == sq_gate02_cabal04:
        return cw_22.still_for()
    if sq == sq_gate02_miniboss:
        return cw_23.still_for()
    if sq == sq_gate02_miniboss_helper01:
        return cw_24.still_for()
    if sq == sq_gate02_miniboss_helper02:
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

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_office_cabal01, "sq_office_cabal01", false, "") or held
        held = cw_1.observe(sq_office_cabal02, "sq_office_cabal02", false, "") or held
        held = cw_2.observe(sq_office_cabal03, "sq_office_cabal03", false, "") or held
        held = cw_3.observe(sq_office_cabal04, "sq_office_cabal04", false, "") or held
        held = cw_5.observe(sq_gate01_cabal01b, "sq_gate01_cabal01b", false, "") or held
        held = cw_6.observe(sq_gate01_cabal02, "sq_gate01_cabal02", false, "") or held
        held = cw_7.observe(sq_gate01_cabal03a, "sq_gate01_cabal03a", false, "") or held
        held = cw_9.observe(sq_gate01_miniboss, "sq_gate01_miniboss", true, "a boss") or held
        held = cw_10.observe(sq_gate01_miniboss_helper01, "sq_gate01_miniboss_helper01", false, "") or held
        held = cw_11.observe(sq_gate01_miniboss_helper02, "sq_gate01_miniboss_helper02", false, "") or held
        held = cw_14.observe(sq_atriumlower_cabal02a, "sq_atriumlower_cabal02a", false, "") or held
        held = cw_15.observe(sq_atriumlower_cabal02b, "sq_atriumlower_cabal02b", false, "") or held
        held = cw_16.observe(sq_atriumupper_cabal01, "sq_atriumupper_cabal01", false, "") or held
        held = cw_17.observe(sq_atriumupper_cabal02, "sq_atriumupper_cabal02", false, "") or held
        held = cw_18.observe(sq_gate02_cabal01, "sq_gate02_cabal01", false, "") or held
        held = cw_19.observe(sq_gate02_cabal02a, "sq_gate02_cabal02a", false, "") or held
        held = cw_20.observe(sq_gate02_cabal02b, "sq_gate02_cabal02b", false, "") or held
        held = cw_21.observe(sq_gate02_cabal03, "sq_gate02_cabal03", false, "") or held
        held = cw_22.observe(sq_gate02_cabal04, "sq_gate02_cabal04", false, "") or held
        held = cw_23.observe(sq_gate02_miniboss, "sq_gate02_miniboss", true, "a boss") or held
        held = cw_24.observe(sq_gate02_miniboss_helper01, "sq_gate02_miniboss_helper01", false, "") or held
        held = cw_25.observe(sq_gate02_miniboss_helper02, "sq_gate02_miniboss_helper02", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mars_portal_1: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_10.pending() or cw_11.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending() or cw_22.pending() or cw_24.pending() or cw_25.pending():
            if idle_after([sq_office_cabal01, sq_office_cabal02, sq_office_cabal03, sq_office_cabal04, sq_gate01_cabal01b, sq_gate01_cabal02, sq_gate01_cabal03a, sq_gate01_miniboss, sq_gate01_miniboss_helper01, sq_gate01_miniboss_helper02, sq_atriumlower_cabal02a, sq_atriumlower_cabal02b, sq_atriumupper_cabal01, sq_atriumupper_cabal02, sq_gate02_cabal01, sq_gate02_cabal02a, sq_gate02_cabal02b, sq_gate02_cabal03, sq_gate02_cabal04, sq_gate02_miniboss, sq_gate02_miniboss_helper01, sq_gate02_miniboss_helper02], []) > 0:
                cw_0.give_up("sq_office_cabal01", sq_office_cabal01, false)
                cw_1.give_up("sq_office_cabal02", sq_office_cabal02, false)
                cw_2.give_up("sq_office_cabal03", sq_office_cabal03, false)
                cw_3.give_up("sq_office_cabal04", sq_office_cabal04, false)
                cw_5.give_up("sq_gate01_cabal01b", sq_gate01_cabal01b, true)
                cw_6.give_up("sq_gate01_cabal02", sq_gate01_cabal02, false)
                cw_7.give_up("sq_gate01_cabal03a", sq_gate01_cabal03a, false)
                cw_10.give_up("sq_gate01_miniboss_helper01", sq_gate01_miniboss_helper01, true)
                cw_11.give_up("sq_gate01_miniboss_helper02", sq_gate01_miniboss_helper02, true)
                cw_14.give_up("sq_atriumlower_cabal02a", sq_atriumlower_cabal02a, false)
                cw_15.give_up("sq_atriumlower_cabal02b", sq_atriumlower_cabal02b, true)
                cw_16.give_up("sq_atriumupper_cabal01", sq_atriumupper_cabal01, false)
                cw_17.give_up("sq_atriumupper_cabal02", sq_atriumupper_cabal02, false)
                cw_18.give_up("sq_gate02_cabal01", sq_gate02_cabal01, false)
                cw_19.give_up("sq_gate02_cabal02a", sq_gate02_cabal02a, false)
                cw_20.give_up("sq_gate02_cabal02b", sq_gate02_cabal02b, false)
                cw_21.give_up("sq_gate02_cabal03", sq_gate02_cabal03, false)
                cw_22.give_up("sq_gate02_cabal04", sq_gate02_cabal04, false)
                cw_24.give_up("sq_gate02_miniboss_helper01", sq_gate02_miniboss_helper01, true)
                cw_25.give_up("sq_gate02_miniboss_helper02", sq_gate02_miniboss_helper02, true)

def place_group(squads):
    for sq in squads:
        carry_mark(sq)
        sq.place()

def group_dead(squads):
    ok = true
    for sq in squads:
        if not squad_gone(sq):
            ok = false
    return ok

# Place a group and wait for it to be dead.
def fight(squads):
    place_group(squads)
    sleep_until(group_dead(squads))

def begin_first():
    sc_first.wake()

# The office, then the first gate and its mini-boss, then the first lower squads.
script sc_first():
    fight([sq_office_cabal01, sq_office_cabal02])
    fight([sq_office_cabal03, sq_office_cabal04])
    place_group([sq_gate01_cabal01b, sq_gate01_cabal02])
    place_group([sq_gate01_cabal03a])
    sleep_until(group_dead([sq_gate01_cabal01b, sq_gate01_cabal02]))
    place_group([sq_gate01_miniboss, sq_gate01_miniboss_helper01, sq_gate01_miniboss_helper02])
    sleep_until(group_dead([sq_gate01_cabal03a, sq_gate01_miniboss, sq_gate01_miniboss_helper01, sq_gate01_miniboss_helper02]))
    first_done = true

def first_cleared():
    return first_done

def arm_door1():
    pf_io_door1.arm()

def door1_used():
    return pf_io_door1.used()

def disarm_door1():
    pf_io_door1.disarm()

# the Ghost's scan: a part position at the use and 1 when it is done (recordings of the original)
def scan_door1():
    if pf_io_door1.used():
        pf_io_door1._object.set_device_position(0.2)

def end_scan_door1():
    pf_io_door1._object.set_device_position(1)

def open_door1():
    pf_io_door1._object.delete_object()
    o_dummy_door1.set_device_position(1)
    o_dummy_door2.set_device_position(1)

def begin_second():
    sc_second.wake()

# The second lower pair, the upper atrium, then the second gate and its mini-boss.
script sc_second():
    place_group([sq_atriumlower_cabal02a, sq_atriumlower_cabal02b])
    place_group([sq_atriumupper_cabal01, sq_atriumupper_cabal02])
    sleep_until(group_dead([sq_atriumlower_cabal02a, sq_atriumlower_cabal02b]))
    sleep_until(group_dead([sq_atriumupper_cabal01, sq_atriumupper_cabal02]))
    place_group([sq_gate02_cabal01, sq_gate02_cabal02a, sq_gate02_cabal02b])
    sleep_until_timeout(group_dead([sq_gate02_cabal01, sq_gate02_cabal02a, sq_gate02_cabal02b]), 10)  # read from recordings of the original, one observation
    place_group([sq_gate02_cabal03, sq_gate02_cabal04])
    sleep_until(group_dead([sq_gate02_cabal01, sq_gate02_cabal02a, sq_gate02_cabal02b]))
    place_group([sq_gate02_miniboss, sq_gate02_miniboss_helper01, sq_gate02_miniboss_helper02])
    sleep_until(group_dead([sq_gate02_cabal03, sq_gate02_cabal04, sq_gate02_miniboss, sq_gate02_miniboss_helper01, sq_gate02_miniboss_helper02]))
    second_done = true

def second_cleared():
    return second_done

def arm_door2():
    pf_io_door2.arm()

def door2_used():
    return pf_io_door2.used()

def disarm_door2():
    pf_io_door2.disarm()

# the Ghost's scan: a part position at the use and 1 when it is done (recordings of the original)
def scan_door2():
    if pf_io_door2.used():
        pf_io_door2._object.set_device_position(0.2)

def end_scan_door2():
    pf_io_door2._object.set_device_position(1)

def open_door2():
    pf_io_door2._object.delete_object()
    o_dummy_door2.set_device_position(0)  # recorded: back to 0 right after this console, as the party goes on

# recorded opening orders: the rows and that the original opens them are recorded; the moment (this start) is ours
def open_recorded_1():
    o_dummy_dn_ele_door_nw.create()
    o_dummy_dn_ele_door_nw.set_device_position(1)
    o_dummy_dn_ele_door_se.create()
    o_dummy_dn_ele_door_se.set_device_position(1)
    o_dummy_door_atrium_to_dt_portal.create()
    o_dummy_door_atrium_to_dt_portal.set_device_position(1)
    o_dummy_up_ele_door_sw.create()
    o_dummy_up_ele_door_sw.set_device_position(1)

# recorded: both stand at 0 until the first console and its fight are done (open_door1), then go to 1
def open_recorded_2():
    o_dummy_door1.create()
    o_dummy_door1.set_device_position(0)
    o_dummy_door2.create()
    o_dummy_door2.set_device_position(0)

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(sq_gate01_cabal01b.was_reported_alive())
    sleep(1)
    bundle_edfb1e57.mss01_020_020_trigger._dialog_sequence.cue_start()

@startup()
script seq_cue_2():
    sleep_until(pf_io_door1.used())
    sleep(0.4)
    bundle_edfb1e57.mss01_020_030_trigger._dialog_sequence.cue_start()

@startup()
script seq_cue_3():
    sleep_until(pf_io_door2.used())
    sleep(0.3)
    bundle_edfb1e57.mss01_020_050_trigger._dialog_sequence.cue_start()

@startup()
script seq_cue_4():
    sleep_until(bundle_edfb1e57.mss01_020_050_trigger._dialog_sequence.is_done())
    bundle_edfb1e57.mss01_020_060_trigger._dialog_sequence.cue_start()

@startup()
script seq_cue_5():
    sleep_until(bundle_edfb1e57.mss01_020_060_trigger._dialog_sequence.is_done())
    bundle_edfb1e57.mss01_020_040_trigger._dialog_sequence.cue_start()
# end of recorded sequences
