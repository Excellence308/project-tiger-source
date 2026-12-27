# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_word\mission_word\bundle_6387377f.es
#
# The clues: the bundle 0x6387377f (slice set 136; no name found for it). Written: the nine hive
# squads of the containers (the array sq_dock_hive), placed together (ours). Not written: the nine
# container doors and their action points, the explosion sequence, the ghost scan, axe and lock
# objects, the two clue loot rows, the clues objective, the squad group, the firing areas and
# influencer sets: nothing says what places them.

@activity_bundle(0x6387377f)
bool clues_done = false
static_array<squad, 9> sq_dock_hive
objective obj_containers_clues
mission_word_squadwait cw_0
mission_word_squadwait cw_1
mission_word_squadwait cw_2
mission_word_squadwait cw_3
mission_word_squadwait cw_4
mission_word_squadwait cw_5
mission_word_squadwait cw_6
mission_word_squadwait cw_7
mission_word_squadwait cw_8

def arm_squad(sq):
    sq.set_objective(obj_containers_clues)

# The wait on a squad (ours, see mission_word_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_dock_hive[0]:
        cw_0.mark()
    if sq == sq_dock_hive[1]:
        cw_1.mark()
    if sq == sq_dock_hive[2]:
        cw_2.mark()
    if sq == sq_dock_hive[3]:
        cw_3.mark()
    if sq == sq_dock_hive[4]:
        cw_4.mark()
    if sq == sq_dock_hive[5]:
        cw_5.mark()
    if sq == sq_dock_hive[6]:
        cw_6.mark()
    if sq == sq_dock_hive[7]:
        cw_7.mark()
    if sq == sq_dock_hive[8]:
        cw_8.mark()
    pass

def squad_gone(sq):
    if sq == sq_dock_hive[0]:
        return cw_0.gone(sq_dock_hive[0], "sq_dock_hive[0]", false, "")
    if sq == sq_dock_hive[1]:
        return cw_1.gone(sq_dock_hive[1], "sq_dock_hive[1]", false, "")
    if sq == sq_dock_hive[2]:
        return cw_2.gone(sq_dock_hive[2], "sq_dock_hive[2]", false, "")
    if sq == sq_dock_hive[3]:
        return cw_3.gone(sq_dock_hive[3], "sq_dock_hive[3]", false, "")
    if sq == sq_dock_hive[4]:
        return cw_4.gone(sq_dock_hive[4], "sq_dock_hive[4]", false, "")
    if sq == sq_dock_hive[5]:
        return cw_5.gone(sq_dock_hive[5], "sq_dock_hive[5]", false, "")
    if sq == sq_dock_hive[6]:
        return cw_6.gone(sq_dock_hive[6], "sq_dock_hive[6]", false, "")
    if sq == sq_dock_hive[7]:
        return cw_7.gone(sq_dock_hive[7], "sq_dock_hive[7]", false, "")
    if sq == sq_dock_hive[8]:
        return cw_8.gone(sq_dock_hive[8], "sq_dock_hive[8]", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_dock_hive[0], "sq_dock_hive[0]", false, "") or held
        held = cw_1.observe(sq_dock_hive[1], "sq_dock_hive[1]", false, "") or held
        held = cw_2.observe(sq_dock_hive[2], "sq_dock_hive[2]", false, "") or held
        held = cw_3.observe(sq_dock_hive[3], "sq_dock_hive[3]", false, "") or held
        held = cw_4.observe(sq_dock_hive[4], "sq_dock_hive[4]", false, "") or held
        held = cw_5.observe(sq_dock_hive[5], "sq_dock_hive[5]", false, "") or held
        held = cw_6.observe(sq_dock_hive[6], "sq_dock_hive[6]", false, "") or held
        held = cw_7.observe(sq_dock_hive[7], "sq_dock_hive[7]", false, "") or held
        held = cw_8.observe(sq_dock_hive[8], "sq_dock_hive[8]", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_word: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending():
            if idle_after([sq_dock_hive[0], sq_dock_hive[1], sq_dock_hive[2], sq_dock_hive[3], sq_dock_hive[4], sq_dock_hive[5], sq_dock_hive[6], sq_dock_hive[7], sq_dock_hive[8]], []) > 0:
                cw_0.give_up("sq_dock_hive[0]", sq_dock_hive[0], false)
                cw_1.give_up("sq_dock_hive[1]", sq_dock_hive[1], false)
                cw_2.give_up("sq_dock_hive[2]", sq_dock_hive[2], false)
                cw_3.give_up("sq_dock_hive[3]", sq_dock_hive[3], false)
                cw_4.give_up("sq_dock_hive[4]", sq_dock_hive[4], false)
                cw_5.give_up("sq_dock_hive[5]", sq_dock_hive[5], false)
                cw_6.give_up("sq_dock_hive[6]", sq_dock_hive[6], false)
                cw_7.give_up("sq_dock_hive[7]", sq_dock_hive[7], false)
                cw_8.give_up("sq_dock_hive[8]", sq_dock_hive[8], false)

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
    if sq == sq_dock_hive[0]:
        return cw_0.still_for()
    if sq == sq_dock_hive[1]:
        return cw_1.still_for()
    if sq == sq_dock_hive[2]:
        return cw_2.still_for()
    if sq == sq_dock_hive[3]:
        return cw_3.still_for()
    if sq == sq_dock_hive[4]:
        return cw_4.still_for()
    if sq == sq_dock_hive[5]:
        return cw_5.still_for()
    if sq == sq_dock_hive[6]:
        return cw_6.still_for()
    if sq == sq_dock_hive[7]:
        return cw_7.still_for()
    if sq == sq_dock_hive[8]:
        return cw_8.still_for()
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

def begin_clues():
    sc_clues.wake()

script sc_clues():
    place_squads([], [sq_dock_hive])
    sleep_until(squads_dead([], [sq_dock_hive]))
    clues_done = true

def clues_cleared():
    return clues_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_dock_hive[0].area_entered()
