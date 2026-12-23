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
        sq.place()

# Each guard and boss here is alone in its squad, so the squad's end counts too: a lost
# member report cannot hold the strike. A named member can keep alive_count() up, so the
# client's own count of 0, after it reported the squad alive, counts as well.
def squad_gone(sq):
    return sq.alive_count() == 0 or (sq.was_reported_alive() and sq.count_at_firing_area() == 0)

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall, with no limit.
def wait_fall(sq, boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive() or squad_gone(sq))

# The first guard's squad has no member row.
def wait_squad(sq):
    sleep_until_timeout(sq.alive_count() > 0, 30)  # open value: ours
    sleep_until(squad_gone(sq))

def begin_garage():
    place_group([sq_garage_anchor, sq_garage_support1])

def begin_outpost():
    sc_outpost.wake()

script sc_outpost():
    place_group([sq_outpost_platform_anchor, sq_outpost_outer_support1, sq_outpost_outer_support2, sq_outpost_outer_support3, sq_outpost_center_anchor, sq_outpost_center_support1, sq_outpost_platform_support1])
    wait_squad(sq_outpost_platform_anchor)
    guards = 1
    place_group([sq_outpost_drop_ship, sq_outpost_drop_anchor1, sq_outpost_drop_anchor2, sq_outpost_drop_support1, sq_outpost_drop_support2])
    wait_fall(sq_outpost_drop_anchor1, sq_outpost_drop_anchor1__major_phalanx)
    guards = 2
    place_group([sq_outpost_push_anchor1, sq_outpost_push_support1, sq_outpost_push_anchor2, sq_outpost_push_support2])
    wait_fall(sq_outpost_push_anchor2, sq_outpost_push_anchor2__major_phalanx)
    guards = 3

def guards_down():
    return guards

def begin_arena():
    sc_arena.wake()

script sc_arena():
    place_group([sq_arena_major, sq_arena_dropship, sq_arena_anchor, sq_arena_support1, sq_arena_support2, sq_arena_support3])
    wait_fall(sq_arena_major, sq_arena_major__goliath)
    arena_done = true

def arena_cleared():
    return arena_done
