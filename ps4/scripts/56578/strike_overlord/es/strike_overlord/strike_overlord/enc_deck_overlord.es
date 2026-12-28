# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_overlord\strike_overlord\enc_deck_overlord.es
#
# The deck: the encounter of deck_goto, in the bundle whose group id is 0xce021118 (slice set
# 88, region deck; its name was not found, so the file name is ours). The performance squads,
# the guards, the fodder and the rush at the lockdown volume (pt_lockdown). The Taken variants
# (names ending in _taken) and the Taken turrets are not placed. Authored from the row names
# (the bundle's objectives are obj_deck_performance and obj_deck_battle, in this order); the
# order of the squads is ours. Not written: the retreat and hull volumes (pt_retreat01,
# pt_retreat02, pt_enter_hull, pt_enter_crux), the mines, the dynamic objects, the racial loot
# and the ammo crates.

@activity_bundle(0xCE021118)
bool deck_done = false
squad sq_performance01
squad sq_performance02
squad sq_performance03
squad sq_anchor
squad sq_named_centurion
squad sq_guard01
squad sq_guard02
squad sq_fodder01
squad sq_fodder02
squad sq_rabbit
squad sq_rush
squad sq_named_wizard
trigger_volume tv_lockdown
player_trigger pt_lockdown bind(tv_lockdown)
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

# The wait on a squad (ours, see strike_overlord_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
static_array<object, 20> cs_dynamic_objects
encounter_handle bundle_d1edbe7a  # recorded sequences
def carry_mark(sq):
    if sq == sq_performance01:
        cw_0.mark()
    if sq == sq_performance02:
        cw_1.mark()
    if sq == sq_performance03:
        cw_2.mark()
    if sq == sq_anchor:
        cw_3.mark()
    if sq == sq_named_centurion:
        cw_4.mark()
    if sq == sq_guard01:
        cw_5.mark()
    if sq == sq_guard02:
        cw_6.mark()
    if sq == sq_fodder01:
        cw_7.mark()
    if sq == sq_fodder02:
        cw_8.mark()
    if sq == sq_rabbit:
        cw_9.mark()
    if sq == sq_named_wizard:
        cw_10.mark()
    if sq == sq_rush:
        cw_11.mark()
    pass

def squad_gone(sq):
    if sq == sq_performance01:
        return cw_0.gone(sq_performance01, "sq_performance01", false, "")
    if sq == sq_performance02:
        return cw_1.gone(sq_performance02, "sq_performance02", false, "")
    if sq == sq_performance03:
        return cw_2.gone(sq_performance03, "sq_performance03", false, "")
    if sq == sq_anchor:
        return cw_3.gone(sq_anchor, "sq_anchor", false, "")
    if sq == sq_named_centurion:
        return cw_4.gone(sq_named_centurion, "sq_named_centurion", false, "")
    if sq == sq_guard01:
        return cw_5.gone(sq_guard01, "sq_guard01", false, "")
    if sq == sq_guard02:
        return cw_6.gone(sq_guard02, "sq_guard02", false, "")
    if sq == sq_fodder01:
        return cw_7.gone(sq_fodder01, "sq_fodder01", false, "")
    if sq == sq_fodder02:
        return cw_8.gone(sq_fodder02, "sq_fodder02", false, "")
    if sq == sq_rabbit:
        return cw_9.gone(sq_rabbit, "sq_rabbit", false, "")
    if sq == sq_named_wizard:
        return cw_10.gone(sq_named_wizard, "sq_named_wizard", false, "")
    if sq == sq_rush:
        return cw_11.gone(sq_rush, "sq_rush", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_performance01, "sq_performance01", false, "") or held
        held = cw_1.observe(sq_performance02, "sq_performance02", false, "") or held
        held = cw_2.observe(sq_performance03, "sq_performance03", false, "") or held
        held = cw_3.observe(sq_anchor, "sq_anchor", false, "") or held
        held = cw_4.observe(sq_named_centurion, "sq_named_centurion", false, "") or held
        held = cw_5.observe(sq_guard01, "sq_guard01", false, "") or held
        held = cw_6.observe(sq_guard02, "sq_guard02", false, "") or held
        held = cw_7.observe(sq_fodder01, "sq_fodder01", false, "") or held
        held = cw_8.observe(sq_fodder02, "sq_fodder02", false, "") or held
        held = cw_9.observe(sq_rabbit, "sq_rabbit", false, "") or held
        held = cw_10.observe(sq_named_wizard, "sq_named_wizard", false, "") or held
        held = cw_11.observe(sq_rush, "sq_rush", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_overlord: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending():
            if idle_after([sq_performance01, sq_performance02, sq_performance03, sq_anchor, sq_named_centurion, sq_guard01, sq_guard02, sq_fodder01, sq_fodder02, sq_rabbit, sq_named_wizard, sq_rush], []) > 0:
                cw_0.give_up("sq_performance01", sq_performance01, false)
                cw_1.give_up("sq_performance02", sq_performance02, false)
                cw_2.give_up("sq_performance03", sq_performance03, false)
                cw_3.give_up("sq_anchor", sq_anchor, true)
                cw_4.give_up("sq_named_centurion", sq_named_centurion, true)
                cw_5.give_up("sq_guard01", sq_guard01, true)
                cw_6.give_up("sq_guard02", sq_guard02, true)
                cw_7.give_up("sq_fodder01", sq_fodder01, true)
                cw_8.give_up("sq_fodder02", sq_fodder02, true)
                cw_9.give_up("sq_rabbit", sq_rabbit, true)
                cw_10.give_up("sq_named_wizard", sq_named_wizard, true)
                cw_11.give_up("sq_rush", sq_rush, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_named_centurion:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_guard01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_guard02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fodder01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fodder02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_rabbit:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_named_wizard:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_rush:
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
    if sq == sq_performance01:
        return cw_0.still_for()
    if sq == sq_performance02:
        return cw_1.still_for()
    if sq == sq_performance03:
        return cw_2.still_for()
    if sq == sq_anchor:
        return cw_3.still_for()
    if sq == sq_named_centurion:
        return cw_4.still_for()
    if sq == sq_guard01:
        return cw_5.still_for()
    if sq == sq_guard02:
        return cw_6.still_for()
    if sq == sq_fodder01:
        return cw_7.still_for()
    if sq == sq_fodder02:
        return cw_8.still_for()
    if sq == sq_rabbit:
        return cw_9.still_for()
    if sq == sq_named_wizard:
        return cw_10.still_for()
    if sq == sq_rush:
        return cw_11.still_for()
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

def begin_deck():
    sc_deck.wake()

script sc_deck():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from tester runs
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_lockdown.reset()
    place_group([sq_performance01, sq_performance02, sq_performance03])
    sleep_until_timeout(group_dead([sq_performance01, sq_performance02, sq_performance03]), 4)  # read from recordings of the original: the spacing of one recording
    place_group([sq_anchor, sq_guard01, sq_guard02])
    sleep_until(group_dead([sq_performance01, sq_performance02, sq_performance03]))
    place_group([sq_named_centurion])
    sleep_until(group_dead([sq_anchor, sq_named_centurion, sq_guard01, sq_guard02]))
    fight([sq_fodder01, sq_fodder02, sq_rabbit, sq_named_wizard])
    sleep_until(pt_lockdown.is_triggered())
    fight([sq_rush])
    deck_done = true

def deck_cleared():
    return deck_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_performance01.area_entered()

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_performance01.area_passed()

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    cs_dynamic_objects[0].create()
    cs_dynamic_objects[10].create()
    cs_dynamic_objects[11].create()
    cs_dynamic_objects[12].create()
    cs_dynamic_objects[13].create()
    cs_dynamic_objects[14].create()
    cs_dynamic_objects[15].create()
    cs_dynamic_objects[16].create()
    cs_dynamic_objects[17].create()
    cs_dynamic_objects[18].create()
    cs_dynamic_objects[19].create()
    cs_dynamic_objects[1].create()
    cs_dynamic_objects[2].create()
    cs_dynamic_objects[3].create()
    cs_dynamic_objects[4].create()
    cs_dynamic_objects[5].create()
    cs_dynamic_objects[6].create()
    cs_dynamic_objects[7].create()
    cs_dynamic_objects[8].create()
    cs_dynamic_objects[9].create()

@startup()
script sc_area():
    make_area()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(sq_anchor.was_reported_alive())
    bundle_d1edbe7a.seq_hss_ovr_020_65.cue_start()
# end of recorded sequences
