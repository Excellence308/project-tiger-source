# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_marathon_warlock\mission_marathon_warlock\bundle_5520742a.es
#
# The encounters: the bundle 0x5520742a (slice set 0; no name found for it). Written: the ambient
# squads (the rear and the interior), encounters 0, 1 and 2 (their fodder squads and dropship
# squads), the infinite-cycle squads of the left and the right (with their dropships), the seekers
# (with their dropships) and the spawn trigger with its volume. Encounters 0, 1 and 2 in that
# order (1 after the spawn trigger), the dropships placed before the squads and not waited on, and
# the cycle and the seekers placed and left running are ours (inferred from the names). The
# infinite super hop-on is on for everyone in the last phase (ours, from its name). Not written:
# the pilots, the cycle monitors, the firing areas and influencer sets, the dropship squad groups,
# the encounter volumes and the objectives: nothing says what places them.

@activity_bundle(0x5520742a)
bool ambient_done = false
bool e0_done = false
bool e1_done = false
bool e2_done = false
bool cycle_done = false
bool seekers_done = false
trigger_volume _tr_spawn_encounter
player_trigger pt_spawn_encounters_1_2 bind(_tr_spawn_encounter)
squad _sq_ambient_rear
squad _sq_ambient_interior_fodder_goblins
squad _sq_ambient_interior_fodder_harpies
squad _sq_dropship_encounter_0_fodder
squad _sq_encounter_0_fodder_a
squad _sq_encounter_0_fodder_b
squad _sq_dropship_encounter_1_fodder_a
squad _sq_dropship_encounter_1_fodder_b
squad _sq_dropship_encounter_1_fodder_c
squad _sq_encounter_1_fodder_a
squad _sq_encounter_1_fodder_b
squad _sq_encounter_1_fodder_c
squad _sq_dropship_encounter_2_fodder_ab
squad _sq_dropship_encounter_2_fodder_c
squad _sq_encounter_2_fodder_a
squad _sq_encounter_2_fodder_b
squad _sq_encounter_2_fodder_c
squad _sq_encounter_infinite_cycle_left_minotaur
squad _sq_encounter_infinite_cycle_left_rear_goblins
squad _sq_encounter_infinite_cycle_left_front_harpies
squad _sq_encounter_infinite_cycle_right_rear_goblins
squad _sq_encounter_infinite_cycle_right_bottom_goblins
squad _sq_encounter_infinite_cycle_right_hobgoblins
squad _sq_dropship_encounter_infinite_cycle_left_minotaur
squad _sq_dropship_encounter_infinite_cycle_left_rear_goblins
squad _sq_dropship_encounter_infinite_cycle_left_front_harpies
squad _sq_dropship_encounter_infinite_cycle_right_rear_goblins
squad _sq_dropship_encounter_infinite_cycle_right_bottom_goblins
squad _sq_dropship_encounter_infinite_cycle_right_hogoblins
static_array<squad, 2> _sq_seekers
squad _sq_dropship_seekers_1
squad _sq_dropship_seekers_2
hop_on _ho_infinite_super
mission_marathon_warlock_squadwait cw_0
mission_marathon_warlock_squadwait cw_1
mission_marathon_warlock_squadwait cw_2
mission_marathon_warlock_squadwait cw_3
mission_marathon_warlock_squadwait cw_4
mission_marathon_warlock_squadwait cw_5
mission_marathon_warlock_squadwait cw_6
mission_marathon_warlock_squadwait cw_7

def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_marathon_warlock_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == _sq_encounter_0_fodder_a:
        cw_0.mark()
    if sq == _sq_encounter_0_fodder_b:
        cw_1.mark()
    if sq == _sq_encounter_1_fodder_a:
        cw_2.mark()
    if sq == _sq_encounter_1_fodder_b:
        cw_3.mark()
    if sq == _sq_encounter_1_fodder_c:
        cw_4.mark()
    if sq == _sq_encounter_2_fodder_a:
        cw_5.mark()
    if sq == _sq_encounter_2_fodder_b:
        cw_6.mark()
    if sq == _sq_encounter_2_fodder_c:
        cw_7.mark()
    pass

def squad_gone(sq):
    if sq == _sq_encounter_0_fodder_a:
        return cw_0.gone(_sq_encounter_0_fodder_a, "_sq_encounter_0_fodder_a", false, "")
    if sq == _sq_encounter_0_fodder_b:
        return cw_1.gone(_sq_encounter_0_fodder_b, "_sq_encounter_0_fodder_b", false, "")
    if sq == _sq_encounter_1_fodder_a:
        return cw_2.gone(_sq_encounter_1_fodder_a, "_sq_encounter_1_fodder_a", false, "")
    if sq == _sq_encounter_1_fodder_b:
        return cw_3.gone(_sq_encounter_1_fodder_b, "_sq_encounter_1_fodder_b", false, "")
    if sq == _sq_encounter_1_fodder_c:
        return cw_4.gone(_sq_encounter_1_fodder_c, "_sq_encounter_1_fodder_c", false, "")
    if sq == _sq_encounter_2_fodder_a:
        return cw_5.gone(_sq_encounter_2_fodder_a, "_sq_encounter_2_fodder_a", true, "in the last fight of this world, before its end")
    if sq == _sq_encounter_2_fodder_b:
        return cw_6.gone(_sq_encounter_2_fodder_b, "_sq_encounter_2_fodder_b", true, "in the last fight of this world, before its end")
    if sq == _sq_encounter_2_fodder_c:
        return cw_7.gone(_sq_encounter_2_fodder_c, "_sq_encounter_2_fodder_c", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(_sq_encounter_0_fodder_a, "_sq_encounter_0_fodder_a", false, "") or held
        held = cw_1.observe(_sq_encounter_0_fodder_b, "_sq_encounter_0_fodder_b", false, "") or held
        held = cw_2.observe(_sq_encounter_1_fodder_a, "_sq_encounter_1_fodder_a", false, "") or held
        held = cw_3.observe(_sq_encounter_1_fodder_b, "_sq_encounter_1_fodder_b", false, "") or held
        held = cw_4.observe(_sq_encounter_1_fodder_c, "_sq_encounter_1_fodder_c", false, "") or held
        held = cw_5.observe(_sq_encounter_2_fodder_a, "_sq_encounter_2_fodder_a", true, "in the last fight of this world, before its end") or held
        held = cw_6.observe(_sq_encounter_2_fodder_b, "_sq_encounter_2_fodder_b", true, "in the last fight of this world, before its end") or held
        held = cw_7.observe(_sq_encounter_2_fodder_c, "_sq_encounter_2_fodder_c", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_marathon_warlock: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending():
            if idle_after([_sq_encounter_0_fodder_a, _sq_encounter_0_fodder_b, _sq_encounter_1_fodder_a, _sq_encounter_1_fodder_b, _sq_encounter_1_fodder_c, _sq_encounter_2_fodder_a, _sq_encounter_2_fodder_b, _sq_encounter_2_fodder_c], []) > 0:
                cw_0.give_up("_sq_encounter_0_fodder_a", _sq_encounter_0_fodder_a, true)
                cw_1.give_up("_sq_encounter_0_fodder_b", _sq_encounter_0_fodder_b, true)
                cw_2.give_up("_sq_encounter_1_fodder_a", _sq_encounter_1_fodder_a, true)
                cw_3.give_up("_sq_encounter_1_fodder_b", _sq_encounter_1_fodder_b, true)
                cw_4.give_up("_sq_encounter_1_fodder_c", _sq_encounter_1_fodder_c, false)
                cw_5.give_up("_sq_encounter_2_fodder_a", _sq_encounter_2_fodder_a, true)
                cw_6.give_up("_sq_encounter_2_fodder_b", _sq_encounter_2_fodder_b, true)
                cw_7.give_up("_sq_encounter_2_fodder_c", _sq_encounter_2_fodder_c, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == _sq_encounter_0_fodder_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_encounter_0_fodder_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_encounter_1_fodder_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_encounter_1_fodder_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_encounter_2_fodder_a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_encounter_2_fodder_b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_encounter_2_fodder_c:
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
    if sq == _sq_encounter_0_fodder_a:
        return cw_0.still_for()
    if sq == _sq_encounter_0_fodder_b:
        return cw_1.still_for()
    if sq == _sq_encounter_1_fodder_a:
        return cw_2.still_for()
    if sq == _sq_encounter_1_fodder_b:
        return cw_3.still_for()
    if sq == _sq_encounter_1_fodder_c:
        return cw_4.still_for()
    if sq == _sq_encounter_2_fodder_a:
        return cw_5.still_for()
    if sq == _sq_encounter_2_fodder_b:
        return cw_6.still_for()
    if sq == _sq_encounter_2_fodder_c:
        return cw_7.still_for()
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

def begin_ambient():
    sc_ambient.wake()

script sc_ambient():
    place_squads([_sq_ambient_rear, _sq_ambient_interior_fodder_goblins, _sq_ambient_interior_fodder_harpies], [])
    ambient_done = true

def ambient_cleared():
    return ambient_done

def begin_e0():
    sc_e0.wake()

script sc_e0():
    place_squads([_sq_dropship_encounter_0_fodder], [])
    place_squads([_sq_encounter_0_fodder_a, _sq_encounter_0_fodder_b], [])
    sleep_until(squads_dead([_sq_encounter_0_fodder_a, _sq_encounter_0_fodder_b], []))
    e0_done = true

def e0_cleared():
    return e0_done

def begin_e1():
    sc_e1.wake()

script sc_e1():
    pt_spawn_encounters_1_2.reset()
    sleep_until(pt_spawn_encounters_1_2.is_triggered())
    place_squads([_sq_dropship_encounter_1_fodder_a, _sq_dropship_encounter_1_fodder_b, _sq_dropship_encounter_1_fodder_c], [])
    place_squads([_sq_encounter_1_fodder_a, _sq_encounter_1_fodder_b, _sq_encounter_1_fodder_c], [])
    sleep_until(squads_dead([_sq_encounter_1_fodder_a, _sq_encounter_1_fodder_b, _sq_encounter_1_fodder_c], []))
    e1_done = true

def e1_cleared():
    return e1_done

def begin_e2():
    sc_e2.wake()

script sc_e2():
    place_squads([_sq_dropship_encounter_2_fodder_ab, _sq_dropship_encounter_2_fodder_c], [])
    place_squads([_sq_encounter_2_fodder_a, _sq_encounter_2_fodder_b, _sq_encounter_2_fodder_c], [])
    sleep_until(squads_dead([_sq_encounter_2_fodder_a, _sq_encounter_2_fodder_b, _sq_encounter_2_fodder_c], []))
    e2_done = true

def e2_cleared():
    return e2_done

def begin_cycle():
    sc_cycle.wake()

script sc_cycle():
    place_squads([_sq_encounter_infinite_cycle_left_minotaur, _sq_encounter_infinite_cycle_left_rear_goblins, _sq_encounter_infinite_cycle_left_front_harpies, _sq_encounter_infinite_cycle_right_rear_goblins, _sq_encounter_infinite_cycle_right_bottom_goblins, _sq_encounter_infinite_cycle_right_hobgoblins, _sq_dropship_encounter_infinite_cycle_left_minotaur, _sq_dropship_encounter_infinite_cycle_left_rear_goblins, _sq_dropship_encounter_infinite_cycle_left_front_harpies, _sq_dropship_encounter_infinite_cycle_right_rear_goblins, _sq_dropship_encounter_infinite_cycle_right_bottom_goblins, _sq_dropship_encounter_infinite_cycle_right_hogoblins], [])
    cycle_done = true

def cycle_cleared():
    return cycle_done

def begin_seekers():
    sc_seekers.wake()

script sc_seekers():
    place_squads([_sq_dropship_seekers_1, _sq_dropship_seekers_2], [_sq_seekers])
    seekers_done = true

def seekers_cleared():
    return seekers_done

def super_on():
    _ho_infinite_super.keep_all_players()

def super_off():
    _ho_infinite_super.clear_filter()
