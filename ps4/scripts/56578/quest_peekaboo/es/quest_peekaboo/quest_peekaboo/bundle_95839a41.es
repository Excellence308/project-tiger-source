# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_peekaboo\quest_peekaboo\bundle_95839a41.es
#
# Blighted Coven (261). Phase and wave order are ours, inferred from 56578 names and slice
# membership. The exterior blights use their defenders as a stand-in. Destruction is not reported
# here. Inside, clear the numbered groups and reach quarantine before the wizards.

@activity_bundle(0x95839a41)
bool attack_done = false
static_array<squad, 3> blackout_shadow_squads
static_array<squad, 3> blackout_wizard_squads
objective blackout_objective
quest_peekaboo_squadwait cw_0
quest_peekaboo_squadwait cw_1
quest_peekaboo_squadwait cw_2
quest_peekaboo_squadwait cw_3
quest_peekaboo_squadwait cw_4
quest_peekaboo_squadwait cw_5

def arm_squad(sq):
    sq.set_objective(blackout_objective)

# The wait on a squad (ours, see quest_peekaboo_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == blackout_shadow_squads[0]:
        cw_0.mark()
    if sq == blackout_shadow_squads[1]:
        cw_1.mark()
    if sq == blackout_shadow_squads[2]:
        cw_2.mark()
    if sq == blackout_wizard_squads[0]:
        cw_3.mark()
    if sq == blackout_wizard_squads[1]:
        cw_4.mark()
    if sq == blackout_wizard_squads[2]:
        cw_5.mark()
    pass

def squad_gone(sq):
    if sq == blackout_shadow_squads[0]:
        return cw_0.gone(blackout_shadow_squads[0], "blackout_shadow_squads[0]", true, "in the last fight of this world, before its end")
    if sq == blackout_shadow_squads[1]:
        return cw_1.gone(blackout_shadow_squads[1], "blackout_shadow_squads[1]", true, "in the last fight of this world, before its end")
    if sq == blackout_shadow_squads[2]:
        return cw_2.gone(blackout_shadow_squads[2], "blackout_shadow_squads[2]", true, "in the last fight of this world, before its end")
    if sq == blackout_wizard_squads[0]:
        return cw_3.gone(blackout_wizard_squads[0], "blackout_wizard_squads[0]", true, "in the last fight of this world, before its end")
    if sq == blackout_wizard_squads[1]:
        return cw_4.gone(blackout_wizard_squads[1], "blackout_wizard_squads[1]", true, "in the last fight of this world, before its end")
    if sq == blackout_wizard_squads[2]:
        return cw_5.gone(blackout_wizard_squads[2], "blackout_wizard_squads[2]", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(blackout_shadow_squads[0], "blackout_shadow_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_1.observe(blackout_shadow_squads[1], "blackout_shadow_squads[1]", true, "in the last fight of this world, before its end") or held
        held = cw_2.observe(blackout_shadow_squads[2], "blackout_shadow_squads[2]", true, "in the last fight of this world, before its end") or held
        held = cw_3.observe(blackout_wizard_squads[0], "blackout_wizard_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_4.observe(blackout_wizard_squads[1], "blackout_wizard_squads[1]", true, "in the last fight of this world, before its end") or held
        held = cw_5.observe(blackout_wizard_squads[2], "blackout_wizard_squads[2]", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("quest_peekaboo: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending():
            if idle_after([blackout_shadow_squads[0], blackout_shadow_squads[1], blackout_shadow_squads[2], blackout_wizard_squads[0], blackout_wizard_squads[1], blackout_wizard_squads[2]], []) > 0:
                cw_0.give_up("blackout_shadow_squads[0]", blackout_shadow_squads[0], true)
                cw_1.give_up("blackout_shadow_squads[1]", blackout_shadow_squads[1], true)
                cw_2.give_up("blackout_shadow_squads[2]", blackout_shadow_squads[2], true)
                cw_3.give_up("blackout_wizard_squads[0]", blackout_wizard_squads[0], true)
                cw_4.give_up("blackout_wizard_squads[1]", blackout_wizard_squads[1], true)
                cw_5.give_up("blackout_wizard_squads[2]", blackout_wizard_squads[2], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == blackout_shadow_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == blackout_shadow_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == blackout_shadow_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == blackout_wizard_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == blackout_wizard_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == blackout_wizard_squads[2]:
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
    if sq == blackout_shadow_squads[0]:
        return cw_0.still_for()
    if sq == blackout_shadow_squads[1]:
        return cw_1.still_for()
    if sq == blackout_shadow_squads[2]:
        return cw_2.still_for()
    if sq == blackout_wizard_squads[0]:
        return cw_3.still_for()
    if sq == blackout_wizard_squads[1]:
        return cw_4.still_for()
    if sq == blackout_wizard_squads[2]:
        return cw_5.still_for()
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

def begin_attack():
    sc_attack.wake()

script sc_attack():
    place_squads([], [blackout_shadow_squads, blackout_wizard_squads])
    sleep_until(squads_dead([], [blackout_shadow_squads, blackout_wizard_squads]))
    attack_done = true

def attack_cleared():
    return attack_done
