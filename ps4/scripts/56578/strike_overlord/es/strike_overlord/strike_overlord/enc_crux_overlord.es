# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_overlord\strike_overlord\enc_crux_overlord.es
#
# The crux: the encounter of crux_boss, in the bundle whose group id is 0xfe74a4d7 (slice set
# 80, region crux; its name was not found, so the file name is ours). Three rounds of Cabal at
# the arena's start volume (pt_crux_start), then the two bosses (sq_boss_mortar and
# sq_boss_melee, each with its actor), and the six device controls the party uses to disable the
# turrets (o_device_control_1 to 6, each an object with an interactable bound to it). That the
# controls are the turrets' (the phase's objective is pf_disable_turrets) is our reading of the
# names. Authored from the row names; the order of the squads is ours. Not written: the central
# pillar and the generator, the ammo squads and crates, the boss machines and safeguards, the
# slippery and ultra-health hop-ons, the scan ghost.

@activity_bundle(0xFE74A4D7)
bool bosses_done = false
object o_device_control_1
object o_device_control_2
object o_device_control_3
object o_device_control_4
object o_device_control_5
object o_device_control_6
squad sq_boss_mortar
squad_member sq_boss_mortar__boss_mortar
squad sq_boss_melee
squad_member sq_boss_melee__boss_melee
squad sq_psions01
squad sq_psions02
squad sq_phalanx01
squad sq_enforcers_lite01
squad sq_enforcers_lite02
squad sq_legionary01
squad sq_legionary02
squad sq_centurion01
squad sq_enforcers_heavy01
squad sq_enforcers_heavy02
squad sq_mixed01
squad sq_mixed02
squad sq_mixed03
squad sq_enforcers_anchor01
squad sq_enforcers_anchor02
trigger_volume tv_crux_start
player_trigger pt_crux_start bind(tv_crux_start)
interactable _control1
interactable _control2
interactable _control3
interactable _control4
interactable _control5
interactable _control6
strike_overlord_squadwait cw_0
strike_overlord_squadwait cw_1
strike_overlord_squadwait cw_2
strike_overlord_squadwait cw_3
strike_overlord_squadwait cw_4
strike_overlord_squadwait cw_5
strike_overlord_squadwait cw_6
strike_overlord_squadwait cw_7
strike_overlord_squadwait cw_8
strike_overlord_squadwait cw_9
strike_overlord_squadwait cw_10
strike_overlord_squadwait cw_11
strike_overlord_squadwait cw_12
strike_overlord_squadwait cw_13
strike_overlord_squadwait cw_14

# The wait on a squad (ours, see strike_overlord_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
object o_generator
def carry_mark(sq):
    if sq == sq_psions01:
        cw_0.mark()
    if sq == sq_psions02:
        cw_1.mark()
    if sq == sq_phalanx01:
        cw_2.mark()
    if sq == sq_enforcers_lite01:
        cw_3.mark()
    if sq == sq_enforcers_lite02:
        cw_4.mark()
    if sq == sq_legionary01:
        cw_5.mark()
    if sq == sq_legionary02:
        cw_6.mark()
    if sq == sq_centurion01:
        cw_7.mark()
    if sq == sq_enforcers_heavy01:
        cw_8.mark()
    if sq == sq_enforcers_heavy02:
        cw_9.mark()
    if sq == sq_mixed01:
        cw_10.mark()
    if sq == sq_mixed02:
        cw_11.mark()
    if sq == sq_mixed03:
        cw_12.mark()
    if sq == sq_enforcers_anchor01:
        cw_13.mark()
    if sq == sq_enforcers_anchor02:
        cw_14.mark()
    pass

def squad_gone(sq):
    if sq == sq_psions01:
        return cw_0.gone(sq_psions01, "sq_psions01", true, "in the last fight of this world, before its end")
    if sq == sq_psions02:
        return cw_1.gone(sq_psions02, "sq_psions02", true, "in the last fight of this world, before its end")
    if sq == sq_phalanx01:
        return cw_2.gone(sq_phalanx01, "sq_phalanx01", true, "in the last fight of this world, before its end")
    if sq == sq_enforcers_lite01:
        return cw_3.gone(sq_enforcers_lite01, "sq_enforcers_lite01", true, "in the last fight of this world, before its end")
    if sq == sq_enforcers_lite02:
        return cw_4.gone(sq_enforcers_lite02, "sq_enforcers_lite02", true, "in the last fight of this world, before its end")
    if sq == sq_legionary01:
        return cw_5.gone(sq_legionary01, "sq_legionary01", true, "in the last fight of this world, before its end")
    if sq == sq_legionary02:
        return cw_6.gone(sq_legionary02, "sq_legionary02", true, "in the last fight of this world, before its end")
    if sq == sq_centurion01:
        return cw_7.gone(sq_centurion01, "sq_centurion01", true, "in the last fight of this world, before its end")
    if sq == sq_enforcers_heavy01:
        return cw_8.gone(sq_enforcers_heavy01, "sq_enforcers_heavy01", true, "in the last fight of this world, before its end")
    if sq == sq_enforcers_heavy02:
        return cw_9.gone(sq_enforcers_heavy02, "sq_enforcers_heavy02", true, "in the last fight of this world, before its end")
    if sq == sq_mixed01:
        return cw_10.gone(sq_mixed01, "sq_mixed01", true, "in the last fight of this world, before its end")
    if sq == sq_mixed02:
        return cw_11.gone(sq_mixed02, "sq_mixed02", true, "in the last fight of this world, before its end")
    if sq == sq_mixed03:
        return cw_12.gone(sq_mixed03, "sq_mixed03", true, "in the last fight of this world, before its end")
    if sq == sq_enforcers_anchor01:
        return cw_13.gone(sq_enforcers_anchor01, "sq_enforcers_anchor01", true, "in the last fight of this world, before its end")
    if sq == sq_enforcers_anchor02:
        return cw_14.gone(sq_enforcers_anchor02, "sq_enforcers_anchor02", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_psions01, "sq_psions01", true, "in the last fight of this world, before its end") or held
        held = cw_1.observe(sq_psions02, "sq_psions02", true, "in the last fight of this world, before its end") or held
        held = cw_2.observe(sq_phalanx01, "sq_phalanx01", true, "in the last fight of this world, before its end") or held
        held = cw_3.observe(sq_enforcers_lite01, "sq_enforcers_lite01", true, "in the last fight of this world, before its end") or held
        held = cw_4.observe(sq_enforcers_lite02, "sq_enforcers_lite02", true, "in the last fight of this world, before its end") or held
        held = cw_5.observe(sq_legionary01, "sq_legionary01", true, "in the last fight of this world, before its end") or held
        held = cw_6.observe(sq_legionary02, "sq_legionary02", true, "in the last fight of this world, before its end") or held
        held = cw_7.observe(sq_centurion01, "sq_centurion01", true, "in the last fight of this world, before its end") or held
        held = cw_8.observe(sq_enforcers_heavy01, "sq_enforcers_heavy01", true, "in the last fight of this world, before its end") or held
        held = cw_9.observe(sq_enforcers_heavy02, "sq_enforcers_heavy02", true, "in the last fight of this world, before its end") or held
        held = cw_10.observe(sq_mixed01, "sq_mixed01", true, "in the last fight of this world, before its end") or held
        held = cw_11.observe(sq_mixed02, "sq_mixed02", true, "in the last fight of this world, before its end") or held
        held = cw_12.observe(sq_mixed03, "sq_mixed03", true, "in the last fight of this world, before its end") or held
        held = cw_13.observe(sq_enforcers_anchor01, "sq_enforcers_anchor01", true, "in the last fight of this world, before its end") or held
        held = cw_14.observe(sq_enforcers_anchor02, "sq_enforcers_anchor02", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_overlord: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending():
            if idle_after([sq_psions01, sq_psions02, sq_phalanx01, sq_enforcers_lite01, sq_enforcers_lite02, sq_legionary01, sq_legionary02, sq_centurion01, sq_enforcers_heavy01, sq_enforcers_heavy02, sq_mixed01, sq_mixed02, sq_mixed03, sq_enforcers_anchor01, sq_enforcers_anchor02], []) > 0:
                cw_0.give_up("sq_psions01", sq_psions01, true)
                cw_1.give_up("sq_psions02", sq_psions02, true)
                cw_2.give_up("sq_phalanx01", sq_phalanx01, true)
                cw_3.give_up("sq_enforcers_lite01", sq_enforcers_lite01, false)
                cw_4.give_up("sq_enforcers_lite02", sq_enforcers_lite02, false)
                cw_5.give_up("sq_legionary01", sq_legionary01, true)
                cw_6.give_up("sq_legionary02", sq_legionary02, true)
                cw_7.give_up("sq_centurion01", sq_centurion01, false)
                cw_8.give_up("sq_enforcers_heavy01", sq_enforcers_heavy01, false)
                cw_9.give_up("sq_enforcers_heavy02", sq_enforcers_heavy02, false)
                cw_10.give_up("sq_mixed01", sq_mixed01, false)
                cw_11.give_up("sq_mixed02", sq_mixed02, false)
                cw_12.give_up("sq_mixed03", sq_mixed03, false)
                cw_13.give_up("sq_enforcers_anchor01", sq_enforcers_anchor01, false)
                cw_14.give_up("sq_enforcers_anchor02", sq_enforcers_anchor02, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_psions01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_psions02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_phalanx01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_legionary01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_legionary02:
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
    if sq == sq_psions01:
        return cw_0.still_for()
    if sq == sq_psions02:
        return cw_1.still_for()
    if sq == sq_phalanx01:
        return cw_2.still_for()
    if sq == sq_enforcers_lite01:
        return cw_3.still_for()
    if sq == sq_enforcers_lite02:
        return cw_4.still_for()
    if sq == sq_legionary01:
        return cw_5.still_for()
    if sq == sq_legionary02:
        return cw_6.still_for()
    if sq == sq_centurion01:
        return cw_7.still_for()
    if sq == sq_enforcers_heavy01:
        return cw_8.still_for()
    if sq == sq_enforcers_heavy02:
        return cw_9.still_for()
    if sq == sq_mixed01:
        return cw_10.still_for()
    if sq == sq_mixed02:
        return cw_11.still_for()
    if sq == sq_mixed03:
        return cw_12.still_for()
    if sq == sq_enforcers_anchor01:
        return cw_13.still_for()
    if sq == sq_enforcers_anchor02:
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

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall.
def wait_fall(boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive())

def user_import():
    _control1.import_only_bind(o_device_control_1)
    _control2.import_only_bind(o_device_control_2)
    _control3.import_only_bind(o_device_control_3)
    _control4.import_only_bind(o_device_control_4)
    _control5.import_only_bind(o_device_control_5)
    _control6.import_only_bind(o_device_control_6)

def begin_bosses():
    sc_bosses.wake()

script sc_bosses():
    pt_crux_start.reset()
    sleep_until(pt_crux_start.is_triggered())
    fight([sq_psions01, sq_psions02, sq_phalanx01, sq_enforcers_lite01, sq_enforcers_lite02])
    fight([sq_legionary01, sq_legionary02, sq_centurion01, sq_enforcers_heavy01, sq_enforcers_heavy02])
    fight([sq_mixed01, sq_mixed02, sq_mixed03, sq_enforcers_anchor01, sq_enforcers_anchor02])
    place_group([sq_boss_mortar, sq_boss_melee])
    wait_fall(sq_boss_mortar__boss_mortar)
    wait_fall(sq_boss_melee__boss_melee)
    bosses_done = true

def bosses_dead():
    return bosses_done

def arm_controls():
    o_device_control_1.snap_device_position(1)
    o_device_control_1.create()
    _control1.enable_all_players()
    o_device_control_2.snap_device_position(1)
    o_device_control_2.create()
    _control2.enable_all_players()
    o_device_control_3.snap_device_position(1)
    o_device_control_3.create()
    _control3.enable_all_players()
    o_device_control_4.snap_device_position(1)
    o_device_control_4.create()
    _control4.enable_all_players()
    o_device_control_5.snap_device_position(1)
    o_device_control_5.create()
    _control5.enable_all_players()
    o_device_control_6.snap_device_position(1)
    o_device_control_6.create()
    _control6.enable_all_players()

def controls_used():
    if not _control1.is_active():
        return false
    if not _control2.is_active():
        return false
    if not _control3.is_active():
        return false
    if not _control4.is_active():
        return false
    if not _control5.is_active():
        return false
    if not _control6.is_active():
        return false
    return true

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_boss_mortar.area_passed()

# recorded opening orders: made as the phase starts, opened at the step below
def make_recorded_6():
    o_generator.create()

# recorded opening orders: the rows and that the original opens them are recorded; the moment (this step) is ours
def open_recorded_6():
    o_generator.set_device_position(1)
