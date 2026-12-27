# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_pandora\strike_pandora\enc_block_pandora.es
#
# The block: the encounter of block_goto, in the bundle whose group id is 0x62f33e56 (slice set
# 0, region block; its name was not found, so the file name is ours and the bundle is written as
# its hash). The Hive thrall and trooper squads of the start, the door, the spawn, second-spawn
# and reinforce volumes. The squads whose names end in _taken (the Taken variants of the same
# ground) are not placed; the Hive ones are, which of the two the strike plays is open. Authored
# from the row names; the order of the squads and which squad answers which volume are ours. Not
# written: the thrall machines, the Taken mines, the blight polyp, the ammo crates and the fx
# object.

@activity_bundle(0x62F33E56)
bool block_done = false
squad sq_initial_lower
squad sq_initial_thrall01
squad sq_initial_thrall02
squad sq_rabbit
squad sq_main_trooper
squad sq_troopers1
squad sq_troopers2
squad sq_wizard1
squad sq_wizard2
squad sq_reinf_left
squad sq_reinf_right
squad sq_anchor_wizard
squad sq_named_wizard
squad sq_named_knight
squad sq_thrall_from_soup
squad sq_shadow_thrall1
squad sq_shadow_thrall2
squad sq_lurkturret_left
squad sq_lurkturret_right
trigger_volume tv_open_door
player_trigger pt_open_door bind(tv_open_door)
trigger_volume tv_spawn_thrall
player_trigger pt_spawn_thrall bind(tv_spawn_thrall)
trigger_volume tv_second_spawn
player_trigger pt_second_spawn bind(tv_second_spawn)
trigger_volume tv_reinforce
player_trigger pt_reinforce bind(tv_reinforce)
strike_pandora_squadwait cw_0
strike_pandora_squadwait cw_1
strike_pandora_squadwait cw_2
strike_pandora_squadwait cw_3
strike_pandora_squadwait cw_4
strike_pandora_squadwait cw_5
strike_pandora_squadwait cw_6
strike_pandora_squadwait cw_7
strike_pandora_squadwait cw_8
strike_pandora_squadwait cw_10
strike_pandora_squadwait cw_12
strike_pandora_squadwait cw_13
strike_pandora_squadwait cw_14
strike_pandora_squadwait cw_15
strike_pandora_squadwait cw_16
strike_pandora_squadwait cw_17
strike_pandora_squadwait cw_18

# The wait on a squad (ours, see strike_pandora_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_initial_lower:
        cw_0.mark()
    if sq == sq_initial_thrall01:
        cw_1.mark()
    if sq == sq_initial_thrall02:
        cw_2.mark()
    if sq == sq_rabbit:
        cw_3.mark()
    if sq == sq_main_trooper:
        cw_4.mark()
    if sq == sq_thrall_from_soup:
        cw_5.mark()
    if sq == sq_shadow_thrall1:
        cw_6.mark()
    if sq == sq_shadow_thrall2:
        cw_7.mark()
    if sq == sq_troopers1:
        cw_8.mark()
    if sq == sq_wizard1:
        cw_10.mark()
    if sq == sq_reinf_left:
        cw_12.mark()
    if sq == sq_reinf_right:
        cw_13.mark()
    if sq == sq_anchor_wizard:
        cw_14.mark()
    if sq == sq_named_wizard:
        cw_15.mark()
    if sq == sq_named_knight:
        cw_16.mark()
    if sq == sq_lurkturret_left:
        cw_17.mark()
    if sq == sq_lurkturret_right:
        cw_18.mark()
    pass

def squad_gone(sq):
    if sq == sq_initial_lower:
        return cw_0.gone(sq_initial_lower, "sq_initial_lower", false, "")
    if sq == sq_initial_thrall01:
        return cw_1.gone(sq_initial_thrall01, "sq_initial_thrall01", false, "")
    if sq == sq_initial_thrall02:
        return cw_2.gone(sq_initial_thrall02, "sq_initial_thrall02", false, "")
    if sq == sq_rabbit:
        return cw_3.gone(sq_rabbit, "sq_rabbit", false, "")
    if sq == sq_main_trooper:
        return cw_4.gone(sq_main_trooper, "sq_main_trooper", false, "")
    if sq == sq_thrall_from_soup:
        return cw_5.gone(sq_thrall_from_soup, "sq_thrall_from_soup", false, "")
    if sq == sq_shadow_thrall1:
        return cw_6.gone(sq_shadow_thrall1, "sq_shadow_thrall1", false, "")
    if sq == sq_shadow_thrall2:
        return cw_7.gone(sq_shadow_thrall2, "sq_shadow_thrall2", false, "")
    if sq == sq_troopers1:
        return cw_8.gone(sq_troopers1, "sq_troopers1", false, "")
    if sq == sq_wizard1:
        return cw_10.gone(sq_wizard1, "sq_wizard1", false, "")
    if sq == sq_reinf_left:
        return cw_12.gone(sq_reinf_left, "sq_reinf_left", false, "")
    if sq == sq_reinf_right:
        return cw_13.gone(sq_reinf_right, "sq_reinf_right", false, "")
    if sq == sq_anchor_wizard:
        return cw_14.gone(sq_anchor_wizard, "sq_anchor_wizard", false, "")
    if sq == sq_named_wizard:
        return cw_15.gone(sq_named_wizard, "sq_named_wizard", false, "")
    if sq == sq_named_knight:
        return cw_16.gone(sq_named_knight, "sq_named_knight", false, "")
    if sq == sq_lurkturret_left:
        return cw_17.gone(sq_lurkturret_left, "sq_lurkturret_left", false, "")
    if sq == sq_lurkturret_right:
        return cw_18.gone(sq_lurkturret_right, "sq_lurkturret_right", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_initial_lower, "sq_initial_lower", false, "") or held
        held = cw_1.observe(sq_initial_thrall01, "sq_initial_thrall01", false, "") or held
        held = cw_2.observe(sq_initial_thrall02, "sq_initial_thrall02", false, "") or held
        held = cw_3.observe(sq_rabbit, "sq_rabbit", false, "") or held
        held = cw_4.observe(sq_main_trooper, "sq_main_trooper", false, "") or held
        held = cw_5.observe(sq_thrall_from_soup, "sq_thrall_from_soup", false, "") or held
        held = cw_6.observe(sq_shadow_thrall1, "sq_shadow_thrall1", false, "") or held
        held = cw_7.observe(sq_shadow_thrall2, "sq_shadow_thrall2", false, "") or held
        held = cw_8.observe(sq_troopers1, "sq_troopers1", false, "") or held
        held = cw_10.observe(sq_wizard1, "sq_wizard1", false, "") or held
        held = cw_12.observe(sq_reinf_left, "sq_reinf_left", false, "") or held
        held = cw_13.observe(sq_reinf_right, "sq_reinf_right", false, "") or held
        held = cw_14.observe(sq_anchor_wizard, "sq_anchor_wizard", false, "") or held
        held = cw_15.observe(sq_named_wizard, "sq_named_wizard", false, "") or held
        held = cw_16.observe(sq_named_knight, "sq_named_knight", false, "") or held
        held = cw_17.observe(sq_lurkturret_left, "sq_lurkturret_left", false, "") or held
        held = cw_18.observe(sq_lurkturret_right, "sq_lurkturret_right", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_pandora: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_10.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending():
            if idle_after([sq_initial_lower, sq_initial_thrall01, sq_initial_thrall02, sq_rabbit, sq_main_trooper, sq_thrall_from_soup, sq_shadow_thrall1, sq_shadow_thrall2, sq_troopers1, sq_wizard1, sq_reinf_left, sq_reinf_right, sq_anchor_wizard, sq_named_wizard, sq_named_knight, sq_lurkturret_left, sq_lurkturret_right], []) > 0:
                cw_0.give_up("sq_initial_lower", sq_initial_lower, true)
                cw_1.give_up("sq_initial_thrall01", sq_initial_thrall01, true)
                cw_2.give_up("sq_initial_thrall02", sq_initial_thrall02, true)
                cw_3.give_up("sq_rabbit", sq_rabbit, true)
                cw_4.give_up("sq_main_trooper", sq_main_trooper, true)
                cw_5.give_up("sq_thrall_from_soup", sq_thrall_from_soup, true)
                cw_6.give_up("sq_shadow_thrall1", sq_shadow_thrall1, true)
                cw_7.give_up("sq_shadow_thrall2", sq_shadow_thrall2, true)
                cw_8.give_up("sq_troopers1", sq_troopers1, true)
                cw_10.give_up("sq_wizard1", sq_wizard1, false)
                cw_12.give_up("sq_reinf_left", sq_reinf_left, true)
                cw_13.give_up("sq_reinf_right", sq_reinf_right, true)
                cw_14.give_up("sq_anchor_wizard", sq_anchor_wizard, true)
                cw_15.give_up("sq_named_wizard", sq_named_wizard, true)
                cw_16.give_up("sq_named_knight", sq_named_knight, true)
                cw_17.give_up("sq_lurkturret_left", sq_lurkturret_left, true)
                cw_18.give_up("sq_lurkturret_right", sq_lurkturret_right, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_initial_lower:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_initial_thrall01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_initial_thrall02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_rabbit:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_main_trooper:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_thrall_from_soup:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shadow_thrall1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_shadow_thrall2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_troopers1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_reinf_left:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_reinf_right:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_anchor_wizard:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_named_wizard:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_named_knight:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_lurkturret_left:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_lurkturret_right:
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
    if sq == sq_initial_lower:
        return cw_0.still_for()
    if sq == sq_initial_thrall01:
        return cw_1.still_for()
    if sq == sq_initial_thrall02:
        return cw_2.still_for()
    if sq == sq_rabbit:
        return cw_3.still_for()
    if sq == sq_main_trooper:
        return cw_4.still_for()
    if sq == sq_thrall_from_soup:
        return cw_5.still_for()
    if sq == sq_shadow_thrall1:
        return cw_6.still_for()
    if sq == sq_shadow_thrall2:
        return cw_7.still_for()
    if sq == sq_troopers1:
        return cw_8.still_for()
    if sq == sq_wizard1:
        return cw_10.still_for()
    if sq == sq_reinf_left:
        return cw_12.still_for()
    if sq == sq_reinf_right:
        return cw_13.still_for()
    if sq == sq_anchor_wizard:
        return cw_14.still_for()
    if sq == sq_named_wizard:
        return cw_15.still_for()
    if sq == sq_named_knight:
        return cw_16.still_for()
    if sq == sq_lurkturret_left:
        return cw_17.still_for()
    if sq == sq_lurkturret_right:
        return cw_18.still_for()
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

def begin_block():
    sc_block.wake()

script sc_block():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from tester runs
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_open_door.reset()
    pt_spawn_thrall.reset()
    pt_second_spawn.reset()
    pt_reinforce.reset()
    fight([sq_initial_lower, sq_initial_thrall01, sq_initial_thrall02])
    sleep_until(pt_open_door.is_triggered())
    fight([sq_rabbit, sq_main_trooper])
    sleep_until(pt_spawn_thrall.is_triggered())
    fight([sq_thrall_from_soup, sq_shadow_thrall1, sq_shadow_thrall2])
    sleep_until(pt_second_spawn.is_triggered())
    fight([sq_troopers1, sq_wizard1])
    sleep_until(pt_reinforce.is_triggered())
    fight([sq_reinf_left, sq_reinf_right, sq_anchor_wizard, sq_named_wizard, sq_named_knight, sq_lurkturret_left, sq_lurkturret_right])
    block_done = true

def block_cleared():
    return block_done
