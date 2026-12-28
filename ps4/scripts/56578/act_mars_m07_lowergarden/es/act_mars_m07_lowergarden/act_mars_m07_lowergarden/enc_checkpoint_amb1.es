# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_mars_m07_lowergarden\act_mars_m07_lowergarden\enc_checkpoint_amb1.es
#
# The Cabal checkpoint's ambush: the bundle enc_checkpoint_amb1 (slice set 24). Written: the two
# psion squads one run of the live capture shows activate on the entry to 24, and the bunker
# trigger (pt_bunker, behind tv_bunker; declared and not waited on). The road and bunker
# legionaries and the phalanx never changed in that run and are not placed; the dynamic objects,
# the monitor, the location and the globals are not written.

@activity_bundle("enc_checkpoint_amb1")
bool bunker_done = false
trigger_volume tv_bunker
player_trigger pt_bunker bind(tv_bunker)
squad sq_bunker_psion_a
squad sq_bunker_psion_b
act_mars_m07_lowergarden_squadwait cw_0
act_mars_m07_lowergarden_squadwait cw_1

# The wait on a squad (ours, see act_mars_m07_lowergarden_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
static_array<object, 10> can_objects_dynamic
def carry_mark(sq):
    if sq == sq_bunker_psion_a:
        cw_0.mark()
    if sq == sq_bunker_psion_b:
        cw_1.mark()
    pass

def squad_gone(sq):
    if sq == sq_bunker_psion_a:
        return cw_0.gone(sq_bunker_psion_a, "sq_bunker_psion_a", false, "")
    if sq == sq_bunker_psion_b:
        return cw_1.gone(sq_bunker_psion_b, "sq_bunker_psion_b", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_bunker_psion_a, "sq_bunker_psion_a", false, "") or held
        held = cw_1.observe(sq_bunker_psion_b, "sq_bunker_psion_b", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_mars_m07_lowergarden: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending():
            if idle_after([sq_bunker_psion_a, sq_bunker_psion_b], []) > 0:
                cw_0.give_up("sq_bunker_psion_a", sq_bunker_psion_a, true)
                cw_1.give_up("sq_bunker_psion_b", sq_bunker_psion_b, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_bunker_psion_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bunker_psion_b:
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
    if sq == sq_bunker_psion_a:
        return cw_0.still_for()
    if sq == sq_bunker_psion_b:
        return cw_1.still_for()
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

def begin_bunker():
    sc_bunker_psions.wake()

script sc_bunker_psions():
    place_squads([sq_bunker_psion_a, sq_bunker_psion_b], [])
    sleep_until(squads_dead([sq_bunker_psion_a, sq_bunker_psion_b], []))
    bunker_done = true

def bunker_cleared():
    return bunker_done

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    can_objects_dynamic[0].create()
    can_objects_dynamic[1].create()
    can_objects_dynamic[2].create()
    can_objects_dynamic[3].create()
    can_objects_dynamic[4].create()
    can_objects_dynamic[5].create()
    can_objects_dynamic[6].create()
    can_objects_dynamic[7].create()
    can_objects_dynamic[8].create()
    can_objects_dynamic[9].create()

@startup()
script sc_area():
    make_area()
