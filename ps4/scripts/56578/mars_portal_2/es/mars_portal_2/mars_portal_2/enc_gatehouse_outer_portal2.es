# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mars_portal_2\mars_portal_2\enc_gatehouse_outer_portal2.es
#
# The outer gatehouse: the encounter of phase01 to phase03, in the bundle
# enc_gatehouse_outer_portal2 (slice set 80). The garage squads, the outpost's squads
# (outer, centre, platform, the drop and the push) with its three guards, and the arena (a major goliath,
# a drop ship carrying a harvester, an anchor and three supports). Authored from
# the row names. The three guards are the three major_phalanx squads: platform_anchor
# first, then drop_anchor1, then push_anchor2. Which of the last two is the second and
# which the third is our reading; so is which other squads come with each guard.
# Only the guards are waited on, with no limit: a guard ends when the client reports
# him or his squad down.
# Not written: the three vehicles, the two interceptor squads, the drop ship's flight
# (the harvester passenger and the enter and exit paths), the squad groups (the rows
# list no children) and the shared strike prefab.

@activity_bundle("enc_gatehouse_outer_portal2")
int guards = 0
bool arena_done = false
objective obj_gatehouse_outer
squad sq_garage_anchor
squad sq_garage_support1
squad sq_outpost_outer_support1
squad sq_outpost_outer_support2
squad sq_outpost_outer_support3
squad sq_outpost_center_anchor
squad sq_outpost_center_support1
squad sq_outpost_platform_anchor
squad sq_outpost_platform_support1
squad sq_outpost_drop_ship
squad sq_outpost_drop_anchor1
squad_member sq_outpost_drop_anchor1__major_phalanx
squad sq_outpost_drop_anchor2
squad sq_outpost_drop_support1
squad sq_outpost_drop_support2
squad sq_outpost_push_anchor1
squad sq_outpost_push_support1
squad_member sq_outpost_push_anchor2__major_phalanx
squad sq_outpost_push_anchor2
squad sq_outpost_push_support2
squad sq_arena_dropship
squad sq_arena_anchor
squad sq_arena_support1
squad sq_arena_support2
squad sq_arena_support3
squad sq_arena_major
squad_member sq_arena_major__goliath
mars_portal_2_squadwait cw_0
mars_portal_2_squadwait cw_1
mars_portal_2_squadwait cw_2
encounter_handle bundle_83f52850  # recorded sequences

# The wait on a squad (ours, see mars_portal_2_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_outpost_platform_anchor:
        cw_0.mark()
    if sq == sq_outpost_drop_anchor1:
        cw_1.mark()
    if sq == sq_outpost_push_anchor2:
        cw_2.mark()
    pass

def squad_gone(sq):
    if sq == sq_outpost_platform_anchor:
        return cw_0.gone(sq_outpost_platform_anchor, "sq_outpost_platform_anchor", false, "")
    if sq == sq_outpost_drop_anchor1:
        return cw_1.gone(sq_outpost_drop_anchor1, "sq_outpost_drop_anchor1", false, "")
    if sq == sq_outpost_push_anchor2:
        return cw_2.gone(sq_outpost_push_anchor2, "sq_outpost_push_anchor2", false, "")
    return sq.alive_count() == 0

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_outpost_platform_anchor:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_outpost_drop_anchor1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_outpost_push_anchor2:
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
    if sq == sq_outpost_platform_anchor:
        return cw_0.still_for()
    if sq == sq_outpost_drop_anchor1:
        return cw_1.still_for()
    if sq == sq_outpost_push_anchor2:
        return cw_2.still_for()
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
        held = cw_0.observe(sq_outpost_platform_anchor, "sq_outpost_platform_anchor", false, "") or held
        held = cw_1.observe(sq_outpost_drop_anchor1, "sq_outpost_drop_anchor1", false, "") or held
        held = cw_2.observe(sq_outpost_push_anchor2, "sq_outpost_push_anchor2", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mars_portal_2: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending():
            if idle_after([sq_outpost_platform_anchor, sq_outpost_drop_anchor1, sq_outpost_push_anchor2], []) > 0:
                cw_0.give_up("sq_outpost_platform_anchor", sq_outpost_platform_anchor, true)
                cw_1.give_up("sq_outpost_drop_anchor1", sq_outpost_drop_anchor1, true)
                cw_2.give_up("sq_outpost_push_anchor2", sq_outpost_push_anchor2, true)

# The orders, given as a squad is placed (ours: the task's area is this squad's spawn or room).
def order(sq):
    if sq == sq_garage_anchor:
        sq.set_objective(obj_gatehouse_outer)
        sq.set_task("0xD80DD57F")  # ours: the task's area is this squad's spawn or room
    if sq == sq_outpost_platform_anchor:
        sq.set_objective(obj_gatehouse_outer)
        sq.set_task("0x6EC4D222")  # ours: the task's area is this squad's spawn or room
    if sq == sq_outpost_platform_support1:
        sq.set_objective(obj_gatehouse_outer)
        sq.set_task("0xFE26C89E")  # ours: the task's area is this squad's spawn or room
    if sq == sq_outpost_center_anchor:
        sq.set_objective(obj_gatehouse_outer)
        sq.set_task("0x3132DE14")  # ours: the task's area is this squad's spawn or room
    if sq == sq_outpost_drop_anchor1:
        sq.set_objective(obj_gatehouse_outer)
        sq.set_task("0x8AF57936")  # ours: the task's area is this squad's spawn or room
    if sq == sq_outpost_drop_anchor2:
        sq.set_objective(obj_gatehouse_outer)
        sq.set_task("0x0AC6E692")  # ours: the task's area is this squad's spawn or room
    if sq == sq_arena_major:
        sq.set_objective(obj_gatehouse_outer)
        sq.set_task("0x39BBF701")  # ours: the task's area is this squad's spawn or room

def place_group(squads):
    for sq in squads:
        order(sq)
        carry_mark(sq)
        sq.place()

# The boss here is alone in its squad, so the squad's end counts too: a lost
# member report cannot hold the strike. A named member can keep alive_count() up, so the
# client's own count of 0, after it reported the squad alive, counts as well.
def boss_gone(sq):
    return sq.alive_count() == 0 or (sq.was_reported_alive() and sq.count_at_firing_area() == 0)

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall, with no limit.
def wait_fall(sq, boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive() or boss_gone(sq))

# A guard is no boss: its squad's end is the shared wait's.
def wait_guard(sq, guard):
    sleep_until_timeout(guard.is_alive(), 30)  # open value: ours
    sleep_until(not guard.is_alive() or squad_gone(sq))

# The first guard's squad has no member row.
def wait_squad(sq):
    sleep_until_timeout(sq.alive_count() > 0, 30)  # open value: ours
    sleep_until(squad_gone(sq))

def begin_garage():
    place_group([sq_garage_anchor, sq_garage_support1])

# The outpost's first groups, as the phase begins: they stand when the party comes in.
def place_outpost():
    place_group([sq_outpost_platform_anchor, sq_outpost_outer_support1, sq_outpost_outer_support2, sq_outpost_outer_support3, sq_outpost_center_anchor, sq_outpost_center_support1, sq_outpost_platform_support1])

def begin_outpost():
    sc_outpost.wake()

script sc_outpost():
    # The first guard's clock starts here, not as he was placed: the way to the outpost may take longer than the 60 s after which a
    # squad the game never reported is carried on, and he would count as fallen.
    if not (sq_outpost_platform_anchor.was_reported_alive() and sq_outpost_platform_anchor.held_down(3)):  # already fallen: he counts at once
        carry_mark(sq_outpost_platform_anchor)
        wait_squad(sq_outpost_platform_anchor)
    guards = 1
    place_group([sq_outpost_drop_ship, sq_outpost_drop_anchor1, sq_outpost_drop_anchor2, sq_outpost_drop_support1, sq_outpost_drop_support2])
    wait_guard(sq_outpost_drop_anchor1, sq_outpost_drop_anchor1__major_phalanx)
    guards = 2
    place_group([sq_outpost_push_anchor1, sq_outpost_push_support1, sq_outpost_push_anchor2, sq_outpost_push_support2])
    wait_guard(sq_outpost_push_anchor2, sq_outpost_push_anchor2__major_phalanx)
    guards = 3

def guards_down():
    return guards

def begin_arena():
    sc_arena.wake()

script sc_arena():
    place_group([sq_arena_major, sq_arena_dropship, sq_arena_anchor, sq_arena_support1, sq_arena_support2])
    wait_fall(sq_arena_major, sq_arena_major__goliath)
    arena_done = true

def arena_cleared():
    return arena_done

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_garage_anchor.area_passed()

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(sq_arena_support1.was_reported_alive())
    sleep_until(sq_arena_support1.alive_count() == 0)
    sleep(2.5)
    bundle_83f52850.mss02_020_040_trigger._dialog_sequence.cue_start()
# end of recorded sequences
