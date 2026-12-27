# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_pact\mission_pact\bundle_66c01eb9.es
#
# The command centre: the bundle 0x66c01eb9 (slice set 32; no name found for it). Written: the
# squads one run of the live capture shows change, in that order (the locker room, the lunch
# rooms, the two-level rooms and the servitor, then the adds and the three bosses), and the six
# triggers it crosses (pt_lunchroom_spawn, pt_lunchroom_ambush_spawn, pt_tightroom_spawn,
# pt_2levels_lower_spawn, pt_2levels_upper_spawn, captains_flee_player_trigger), declared (what
# each gates is not observed). Not written: the second-tier squads (sq_t2_*), the sword vandals,
# the ammo adds, the wave announce sequences and action points, the monitors, the flee
# performances, the kill volumes and the two objective rows: one run of the live capture does not
# show them change and what places them is not in the rows.

@activity_bundle(0x66c01eb9)
bool rooms_done = false
bool bosses_done = false
trigger_volume tv_lunchroom_spawn
player_trigger pt_lunchroom_spawn bind(tv_lunchroom_spawn)
trigger_volume tv_lunchroom_ambush_spawn
player_trigger pt_lunchroom_ambush_spawn bind(tv_lunchroom_ambush_spawn)
trigger_volume tv_tightroom_spawn
player_trigger pt_tightroom_spawn bind(tv_tightroom_spawn)
trigger_volume tv_2levels_lower_spawn
player_trigger pt_2levels_lower_spawn bind(tv_2levels_lower_spawn)
trigger_volume tv_2levels_upper_spawn
player_trigger pt_2levels_upper_spawn bind(tv_2levels_upper_spawn)
trigger_volume captains_flee_trigger_volume
player_trigger captains_flee_player_trigger bind(captains_flee_trigger_volume)
squad sq_fallen_lockerroom01
squad sq_fallen_lunchroom01
squad sq_fallen_lunchroom02
squad sq_fallen_lunchroom03
squad sq_fallen_2levels_lower01
squad sq_fallen_2levels_upper01
squad sq_fallen_2levels_lower02
squad sq_fallen_2levels_upper02
squad sq_fallen_2levels_upper03
squad sq_fallen_servitor
squad sq_adds_devils01
squad sq_adds_kings_left01
squad sq_adds_kings_right01
squad sq_adds_wolves_center01
squad sq_boss_devils
squad sq_adds_wolves_left01
squad sq_adds_wolves_right01
squad sq_boss_wolves
squad sq_boss_kings
squad sq_adds_kings_left02
squad sq_adds_kings_right02
mission_pact_squadwait cw_0
mission_pact_squadwait cw_1
mission_pact_squadwait cw_2
mission_pact_squadwait cw_3
mission_pact_squadwait cw_4
mission_pact_squadwait cw_5
mission_pact_squadwait cw_6
mission_pact_squadwait cw_7
mission_pact_squadwait cw_8
mission_pact_squadwait cw_9
mission_pact_squadwait cw_10
mission_pact_squadwait cw_11
mission_pact_squadwait cw_12

def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_pact_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_fallen_lockerroom01:
        cw_0.mark()
    if sq == sq_fallen_lunchroom01:
        cw_1.mark()
    if sq == sq_fallen_lunchroom02:
        cw_2.mark()
    if sq == sq_fallen_lunchroom03:
        cw_3.mark()
    if sq == sq_fallen_2levels_lower01:
        cw_4.mark()
    if sq == sq_fallen_2levels_upper01:
        cw_5.mark()
    if sq == sq_fallen_2levels_lower02:
        cw_6.mark()
    if sq == sq_fallen_2levels_upper02:
        cw_7.mark()
    if sq == sq_fallen_2levels_upper03:
        cw_8.mark()
    if sq == sq_fallen_servitor:
        cw_9.mark()
    if sq == sq_boss_devils:
        cw_10.mark()
    if sq == sq_boss_wolves:
        cw_11.mark()
    if sq == sq_boss_kings:
        cw_12.mark()
    pass

def squad_gone(sq):
    if sq == sq_fallen_lockerroom01:
        return cw_0.gone(sq_fallen_lockerroom01, "sq_fallen_lockerroom01", false, "")
    if sq == sq_fallen_lunchroom01:
        return cw_1.gone(sq_fallen_lunchroom01, "sq_fallen_lunchroom01", false, "")
    if sq == sq_fallen_lunchroom02:
        return cw_2.gone(sq_fallen_lunchroom02, "sq_fallen_lunchroom02", false, "")
    if sq == sq_fallen_lunchroom03:
        return cw_3.gone(sq_fallen_lunchroom03, "sq_fallen_lunchroom03", false, "")
    if sq == sq_fallen_2levels_lower01:
        return cw_4.gone(sq_fallen_2levels_lower01, "sq_fallen_2levels_lower01", false, "")
    if sq == sq_fallen_2levels_upper01:
        return cw_5.gone(sq_fallen_2levels_upper01, "sq_fallen_2levels_upper01", false, "")
    if sq == sq_fallen_2levels_lower02:
        return cw_6.gone(sq_fallen_2levels_lower02, "sq_fallen_2levels_lower02", false, "")
    if sq == sq_fallen_2levels_upper02:
        return cw_7.gone(sq_fallen_2levels_upper02, "sq_fallen_2levels_upper02", false, "")
    if sq == sq_fallen_2levels_upper03:
        return cw_8.gone(sq_fallen_2levels_upper03, "sq_fallen_2levels_upper03", false, "")
    if sq == sq_fallen_servitor:
        return cw_9.gone(sq_fallen_servitor, "sq_fallen_servitor", false, "")
    if sq == sq_boss_devils:
        return cw_10.gone(sq_boss_devils, "sq_boss_devils", true, "in the last fight of this world, before its end")
    if sq == sq_boss_wolves:
        return cw_11.gone(sq_boss_wolves, "sq_boss_wolves", true, "in the last fight of this world, before its end")
    if sq == sq_boss_kings:
        return cw_12.gone(sq_boss_kings, "sq_boss_kings", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_fallen_lockerroom01, "sq_fallen_lockerroom01", false, "") or held
        held = cw_1.observe(sq_fallen_lunchroom01, "sq_fallen_lunchroom01", false, "") or held
        held = cw_2.observe(sq_fallen_lunchroom02, "sq_fallen_lunchroom02", false, "") or held
        held = cw_3.observe(sq_fallen_lunchroom03, "sq_fallen_lunchroom03", false, "") or held
        held = cw_4.observe(sq_fallen_2levels_lower01, "sq_fallen_2levels_lower01", false, "") or held
        held = cw_5.observe(sq_fallen_2levels_upper01, "sq_fallen_2levels_upper01", false, "") or held
        held = cw_6.observe(sq_fallen_2levels_lower02, "sq_fallen_2levels_lower02", false, "") or held
        held = cw_7.observe(sq_fallen_2levels_upper02, "sq_fallen_2levels_upper02", false, "") or held
        held = cw_8.observe(sq_fallen_2levels_upper03, "sq_fallen_2levels_upper03", false, "") or held
        held = cw_9.observe(sq_fallen_servitor, "sq_fallen_servitor", false, "") or held
        held = cw_10.observe(sq_boss_devils, "sq_boss_devils", true, "in the last fight of this world, before its end") or held
        held = cw_11.observe(sq_boss_wolves, "sq_boss_wolves", true, "in the last fight of this world, before its end") or held
        held = cw_12.observe(sq_boss_kings, "sq_boss_kings", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_pact: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending():
            if idle_after([sq_fallen_lockerroom01, sq_fallen_lunchroom01, sq_fallen_lunchroom02, sq_fallen_lunchroom03, sq_fallen_2levels_lower01, sq_fallen_2levels_upper01, sq_fallen_2levels_lower02, sq_fallen_2levels_upper02, sq_fallen_2levels_upper03, sq_fallen_servitor, sq_boss_devils, sq_boss_wolves, sq_boss_kings], []) > 0:
                cw_0.give_up("sq_fallen_lockerroom01", sq_fallen_lockerroom01, false)
                cw_1.give_up("sq_fallen_lunchroom01", sq_fallen_lunchroom01, true)
                cw_2.give_up("sq_fallen_lunchroom02", sq_fallen_lunchroom02, false)
                cw_3.give_up("sq_fallen_lunchroom03", sq_fallen_lunchroom03, true)
                cw_4.give_up("sq_fallen_2levels_lower01", sq_fallen_2levels_lower01, true)
                cw_5.give_up("sq_fallen_2levels_upper01", sq_fallen_2levels_upper01, false)
                cw_6.give_up("sq_fallen_2levels_lower02", sq_fallen_2levels_lower02, false)
                cw_7.give_up("sq_fallen_2levels_upper02", sq_fallen_2levels_upper02, true)
                cw_8.give_up("sq_fallen_2levels_upper03", sq_fallen_2levels_upper03, true)
                cw_9.give_up("sq_fallen_servitor", sq_fallen_servitor, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_fallen_lunchroom01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_lunchroom03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_2levels_lower01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_2levels_upper02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_2levels_upper03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fallen_servitor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_devils:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_wolves:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss_kings:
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
    if sq == sq_fallen_lockerroom01:
        return cw_0.still_for()
    if sq == sq_fallen_lunchroom01:
        return cw_1.still_for()
    if sq == sq_fallen_lunchroom02:
        return cw_2.still_for()
    if sq == sq_fallen_lunchroom03:
        return cw_3.still_for()
    if sq == sq_fallen_2levels_lower01:
        return cw_4.still_for()
    if sq == sq_fallen_2levels_upper01:
        return cw_5.still_for()
    if sq == sq_fallen_2levels_lower02:
        return cw_6.still_for()
    if sq == sq_fallen_2levels_upper02:
        return cw_7.still_for()
    if sq == sq_fallen_2levels_upper03:
        return cw_8.still_for()
    if sq == sq_fallen_servitor:
        return cw_9.still_for()
    if sq == sq_boss_devils:
        return cw_10.still_for()
    if sq == sq_boss_wolves:
        return cw_11.still_for()
    if sq == sq_boss_kings:
        return cw_12.still_for()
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

def begin_rooms():
    sc_rooms.wake()

# The squads in the order one run of the live capture shows them change; the placement is ours, the order is capture.
script sc_rooms():
    place_squads([sq_fallen_lockerroom01], [])
    place_squads([sq_fallen_lunchroom01], [])
    place_squads([sq_fallen_lunchroom02], [])
    place_squads([sq_fallen_lunchroom03], [])
    place_squads([sq_fallen_2levels_lower01], [])
    place_squads([sq_fallen_2levels_upper01], [])
    place_squads([sq_fallen_2levels_lower02], [])
    place_squads([sq_fallen_2levels_upper02], [])
    place_squads([sq_fallen_2levels_upper03], [])
    place_squads([sq_fallen_servitor], [])
    sleep_until(squads_dead([sq_fallen_lockerroom01, sq_fallen_lunchroom01, sq_fallen_lunchroom02, sq_fallen_lunchroom03, sq_fallen_2levels_lower01, sq_fallen_2levels_upper01, sq_fallen_2levels_lower02, sq_fallen_2levels_upper02, sq_fallen_2levels_upper03, sq_fallen_servitor], []))
    rooms_done = true

def rooms_cleared():
    return rooms_done

def begin_bosses():
    sc_bosses.wake()

script sc_bosses():
    place_squads([sq_adds_devils01], [])
    place_squads([sq_adds_kings_left01], [])
    place_squads([sq_adds_kings_right01], [])
    place_squads([sq_adds_wolves_center01], [])
    place_squads([sq_boss_devils], [])
    place_squads([sq_adds_wolves_left01], [])
    place_squads([sq_adds_wolves_right01], [])
    place_squads([sq_boss_wolves], [])
    place_squads([sq_boss_kings], [])
    place_squads([sq_adds_kings_left02], [])
    place_squads([sq_adds_kings_right02], [])
    sleep_until(squads_dead([sq_boss_devils, sq_boss_wolves, sq_boss_kings], []))
    bosses_done = true

def bosses_dead():
    return bosses_done

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_fallen_lockerroom01.area_passed()
