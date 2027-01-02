# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_nightcrawler\quest_nightcrawler\bundle_651ac41f.es
#
# The halls and the arena: the bundle 0x651ac41f (slice set 40; no name found for it). Written:
# the 16 squads (the wormway squad, the wisdom and strength halls with their transition, wave and
# dropship squads and the arena's three squads) and the five player triggers with volumes that
# share a name with a squad (pt_wisdom_hall, pt_wisdom_wave, pt_strength_hall, pt_dropship_wisdom
# and pt_dropship_strength; that each gates the squads of its name is inferred). Not written: the
# strike front and bouncers triggers and the strength bouncers trigger, the ten dynamic objects,
# the loot monitor and filter, the lower citadel monitor and location, the ambush objective, the
# squad groups, the firing areas and influencer sets, the kill volumes, the bubble volume and the
# dropship paths and the globals: nothing says what places them.

@activity_bundle(0x651ac41f)
bool wisdom_done = false
bool strength_done = false
bool arena_done = false
trigger_volume tv_wisdom_hall
player_trigger pt_wisdom_hall bind(tv_wisdom_hall)
trigger_volume tv_wisdom_wave
player_trigger pt_wisdom_wave bind(tv_wisdom_wave)
trigger_volume tv_strength_hall
player_trigger pt_strength_hall bind(tv_strength_hall)
trigger_volume tv_dropship_wisdom
player_trigger pt_dropship_wisdom bind(tv_dropship_wisdom)
trigger_volume tv_dropship_strength
player_trigger pt_dropship_strength bind(tv_dropship_strength)
squad sq_hall_wisdom
objective obj_lowercitadel_amb1
squad sq_wisdom_trans
squad sq_wisdom_wave1
squad sq_wisdom_wave2
squad sq_drop_wisdom
squad sq_drop_wisdom_cutter
squad sq_wormway
squad sq_hall_strength
squad sq_strength_trans
squad sq_strength_wave1
squad sq_strength_wave2
squad sq_drop_strength
squad sq_drop_strength_cutter
squad sq_arena
squad sq_arena_minions
squad sq_arena_minions_2
squad_member sq_drop_wisdom_cutter__pilot
control_point_set cps_drop_wisdom_entry_path
control_point_set cps_drop_wisdom_exit_path
squad_member sq_drop_strength_cutter__pilot
control_point_set cps_drop_strength_entry_path
control_point_set cps_drop_strength_exit_path
c_command_script __cs
quest_nightcrawler_squadwait cw_0
quest_nightcrawler_squadwait cw_1
quest_nightcrawler_squadwait cw_2
quest_nightcrawler_squadwait cw_3
quest_nightcrawler_squadwait cw_4
quest_nightcrawler_squadwait cw_5
quest_nightcrawler_squadwait cw_6
quest_nightcrawler_squadwait cw_7
quest_nightcrawler_squadwait cw_8
quest_nightcrawler_squadwait cw_9
quest_nightcrawler_squadwait cw_10
quest_nightcrawler_squadwait cw_11
quest_nightcrawler_squadwait cw_12
quest_nightcrawler_squadwait cw_13
quest_nightcrawler_squadwait cw_14
quest_nightcrawler_squadwait cw_15

def arm_squad(sq):
    sq.set_objective(obj_lowercitadel_amb1)

# The wait on a squad (ours, see quest_nightcrawler_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_hall_wisdom:
        cw_0.mark()
    if sq == sq_wisdom_trans:
        cw_1.mark()
    if sq == sq_wisdom_wave1:
        cw_2.mark()
    if sq == sq_wisdom_wave2:
        cw_3.mark()
    if sq == sq_drop_wisdom:
        cw_4.mark()
    if sq == sq_drop_wisdom_cutter:
        cw_5.mark()
    if sq == sq_wormway:
        cw_6.mark()
    if sq == sq_hall_strength:
        cw_7.mark()
    if sq == sq_strength_trans:
        cw_8.mark()
    if sq == sq_strength_wave1:
        cw_9.mark()
    if sq == sq_strength_wave2:
        cw_10.mark()
    if sq == sq_drop_strength:
        cw_11.mark()
    if sq == sq_drop_strength_cutter:
        cw_12.mark()
    if sq == sq_arena:
        cw_13.mark()
    if sq == sq_arena_minions:
        cw_14.mark()
    if sq == sq_arena_minions_2:
        cw_15.mark()
    pass

def squad_gone(sq):
    if sq == sq_hall_wisdom:
        return cw_0.gone(sq_hall_wisdom, "sq_hall_wisdom", false, "")
    if sq == sq_wisdom_trans:
        return cw_1.gone(sq_wisdom_trans, "sq_wisdom_trans", false, "")
    if sq == sq_wisdom_wave1:
        return cw_2.gone(sq_wisdom_wave1, "sq_wisdom_wave1", false, "")
    if sq == sq_wisdom_wave2:
        return cw_3.gone(sq_wisdom_wave2, "sq_wisdom_wave2", false, "")
    if sq == sq_drop_wisdom:
        return cw_4.gone(sq_drop_wisdom, "sq_drop_wisdom", false, "")
    if sq == sq_drop_wisdom_cutter:
        return cw_5.skip("sq_drop_wisdom_cutter")
    if sq == sq_wormway:
        return cw_6.gone(sq_wormway, "sq_wormway", false, "")
    if sq == sq_hall_strength:
        return cw_7.gone(sq_hall_strength, "sq_hall_strength", false, "")
    if sq == sq_strength_trans:
        return cw_8.gone(sq_strength_trans, "sq_strength_trans", false, "")
    if sq == sq_strength_wave1:
        return cw_9.gone(sq_strength_wave1, "sq_strength_wave1", false, "")
    if sq == sq_strength_wave2:
        return cw_10.gone(sq_strength_wave2, "sq_strength_wave2", false, "")
    if sq == sq_drop_strength:
        return cw_11.gone(sq_drop_strength, "sq_drop_strength", false, "")
    if sq == sq_drop_strength_cutter:
        return cw_12.skip("sq_drop_strength_cutter")
    if sq == sq_arena:
        return cw_13.gone(sq_arena, "sq_arena", false, "")
    if sq == sq_arena_minions:
        return cw_14.gone(sq_arena_minions, "sq_arena_minions", false, "")
    if sq == sq_arena_minions_2:
        return cw_15.gone(sq_arena_minions_2, "sq_arena_minions_2", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_hall_wisdom, "sq_hall_wisdom", false, "") or held
        held = cw_1.observe(sq_wisdom_trans, "sq_wisdom_trans", false, "") or held
        held = cw_2.observe(sq_wisdom_wave1, "sq_wisdom_wave1", false, "") or held
        held = cw_3.observe(sq_wisdom_wave2, "sq_wisdom_wave2", false, "") or held
        held = cw_4.observe(sq_drop_wisdom, "sq_drop_wisdom", false, "") or held
        held = cw_6.observe(sq_wormway, "sq_wormway", false, "") or held
        held = cw_7.observe(sq_hall_strength, "sq_hall_strength", false, "") or held
        held = cw_8.observe(sq_strength_trans, "sq_strength_trans", false, "") or held
        held = cw_9.observe(sq_strength_wave1, "sq_strength_wave1", false, "") or held
        held = cw_10.observe(sq_strength_wave2, "sq_strength_wave2", false, "") or held
        held = cw_11.observe(sq_drop_strength, "sq_drop_strength", false, "") or held
        held = cw_13.observe(sq_arena, "sq_arena", false, "") or held
        held = cw_14.observe(sq_arena_minions, "sq_arena_minions", false, "") or held
        held = cw_15.observe(sq_arena_minions_2, "sq_arena_minions_2", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("quest_nightcrawler: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending():
            if idle_after([sq_hall_wisdom, sq_wisdom_trans, sq_wisdom_wave1, sq_wisdom_wave2, sq_drop_wisdom, sq_wormway, sq_hall_strength, sq_strength_trans, sq_strength_wave1, sq_strength_wave2, sq_drop_strength, sq_arena, sq_arena_minions, sq_arena_minions_2], []) > 0:
                cw_0.give_up("sq_hall_wisdom", sq_hall_wisdom, true)
                cw_1.give_up("sq_wisdom_trans", sq_wisdom_trans, true)
                cw_2.give_up("sq_wisdom_wave1", sq_wisdom_wave1, false)
                cw_3.give_up("sq_wisdom_wave2", sq_wisdom_wave2, false)
                cw_4.give_up("sq_drop_wisdom", sq_drop_wisdom, false)
                cw_6.give_up("sq_wormway", sq_wormway, false)
                cw_7.give_up("sq_hall_strength", sq_hall_strength, true)
                cw_8.give_up("sq_strength_trans", sq_strength_trans, true)
                cw_9.give_up("sq_strength_wave1", sq_strength_wave1, false)
                cw_10.give_up("sq_strength_wave2", sq_strength_wave2, true)
                cw_11.give_up("sq_drop_strength", sq_drop_strength, false)
                cw_13.give_up("sq_arena", sq_arena, true)
                cw_14.give_up("sq_arena_minions", sq_arena_minions, false)
                cw_15.give_up("sq_arena_minions_2", sq_arena_minions_2, false)
            elif (cw_0.met(sq_hall_wisdom) or cw_1.met(sq_wisdom_trans) or cw_2.met(sq_wisdom_wave1) or cw_3.met(sq_wisdom_wave2) or cw_4.met(sq_drop_wisdom) or cw_6.met(sq_wormway) or cw_7.met(sq_hall_strength) or cw_8.met(sq_strength_trans) or cw_9.met(sq_strength_wave1) or cw_10.met(sq_strength_wave2) or cw_11.met(sq_drop_strength) or cw_13.met(sq_arena) or cw_14.met(sq_arena_minions) or cw_15.met(sq_arena_minions_2)) and fight_quiet([sq_hall_wisdom, sq_wisdom_trans, sq_wisdom_wave1, sq_wisdom_wave2, sq_drop_wisdom, sq_wormway, sq_hall_strength, sq_strength_trans, sq_strength_wave1, sq_strength_wave2, sq_drop_strength, sq_arena, sq_arena_minions, sq_arena_minions_2]):
                cw_0.leave_out("sq_hall_wisdom", sq_hall_wisdom)
                cw_1.leave_out("sq_wisdom_trans", sq_wisdom_trans)
                cw_2.leave_out("sq_wisdom_wave1", sq_wisdom_wave1)
                cw_3.leave_out("sq_wisdom_wave2", sq_wisdom_wave2)
                cw_4.leave_out("sq_drop_wisdom", sq_drop_wisdom)
                cw_6.leave_out("sq_wormway", sq_wormway)
                cw_7.leave_out("sq_hall_strength", sq_hall_strength)
                cw_8.leave_out("sq_strength_trans", sq_strength_trans)
                cw_9.leave_out("sq_strength_wave1", sq_strength_wave1)
                cw_10.leave_out("sq_strength_wave2", sq_strength_wave2)
                cw_11.leave_out("sq_drop_strength", sq_drop_strength)
                cw_13.leave_out("sq_arena", sq_arena)
                cw_14.leave_out("sq_arena_minions", sq_arena_minions)
                cw_15.leave_out("sq_arena_minions_2", sq_arena_minions_2)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_hall_wisdom:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wisdom_trans:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_hall_strength:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_strength_trans:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_strength_wave2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_arena:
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
    if sq == sq_hall_wisdom:
        return cw_0.still_for()
    if sq == sq_wisdom_trans:
        return cw_1.still_for()
    if sq == sq_wisdom_wave1:
        return cw_2.still_for()
    if sq == sq_wisdom_wave2:
        return cw_3.still_for()
    if sq == sq_drop_wisdom:
        return cw_4.still_for()
    if sq == sq_wormway:
        return cw_6.still_for()
    if sq == sq_hall_strength:
        return cw_7.still_for()
    if sq == sq_strength_trans:
        return cw_8.still_for()
    if sq == sq_strength_wave1:
        return cw_9.still_for()
    if sq == sq_strength_wave2:
        return cw_10.still_for()
    if sq == sq_drop_strength:
        return cw_11.still_for()
    if sq == sq_arena:
        return cw_13.still_for()
    if sq == sq_arena_minions:
        return cw_14.still_for()
    if sq == sq_arena_minions_2:
        return cw_15.still_for()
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

# the same with the shorter time a squad the client never reported gets
def fight_quiet(squads):
    for sq in squads:
        v = squad_still(sq)
        if v >= 0 and v < 60:
            return false
    return true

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

def begin_halls():
    sc_wisdom.wake()
    sc_strength.wake()

script sc_wisdom():
    pt_wisdom_hall.reset()
    pt_wisdom_wave.reset()
    pt_dropship_wisdom.reset()
    sleep_until(pt_wisdom_hall.is_triggered())
    place_squads([sq_hall_wisdom], [])
    sleep(2)  # read from recordings of the original: the spacing of one recording
    arm_squad(sq_wisdom_trans)
    sq_wisdom_trans.set_task("0xDE76F79F")  # ours (name match)
    carry_mark(sq_wisdom_trans)
    sq_wisdom_trans.place()
    sleep_until(squads_dead([sq_hall_wisdom], []))
    sleep_until(squads_dead([sq_wisdom_trans], []))
    sleep_until(pt_wisdom_wave.is_triggered())
    place_squads([sq_wisdom_wave1], [])
    sleep_until_timeout(group_dead([sq_wisdom_wave1]), 30)  # read from recordings of the original, one observation
    place_group([sq_wisdom_wave2])
    sleep_until(squads_dead([sq_wisdom_wave1], []))
    sleep_until(squads_dead([sq_wisdom_wave2], []))
    sleep_until(pt_dropship_wisdom.is_triggered())
    sc_fly_sq_drop_wisdom_cutter.wake()
    sleep_until(squads_dead([sq_drop_wisdom, sq_drop_wisdom_cutter], []))
    wisdom_done = true

script sc_strength():
    arm_squad(sq_wormway)
    sq_wormway.set_task("0xF25CEA8D")  # ours (name match)
    carry_mark(sq_wormway)
    sq_wormway.place()
    sleep_until(squads_dead([sq_wormway], []))
    pt_strength_hall.reset()
    pt_dropship_strength.reset()
    sleep_until(pt_strength_hall.is_triggered())
    place_squads([sq_hall_strength], [])
    sleep_until(squads_dead([sq_hall_strength], []))
    arm_squad(sq_strength_trans)
    sq_strength_trans.set_task("0xE60B0F71")  # ours (name match)
    carry_mark(sq_strength_trans)
    sq_strength_trans.place()
    place_group([sq_strength_wave1])
    sleep_until(squads_dead([sq_strength_trans], []))
    sleep_until(squads_dead([sq_strength_wave1], []))
    place_squads([sq_strength_wave2], [])
    sleep_until(squads_dead([sq_strength_wave2], []))
    sleep_until(pt_dropship_strength.is_triggered())
    sc_fly_sq_drop_strength_cutter.wake()
    sleep_until(squads_dead([sq_drop_strength, sq_drop_strength_cutter], []))
    strength_done = true

def halls_cleared():
    return wisdom_done and strength_done

def begin_arena():
    sc_arena.wake()

script sc_arena():
    arm_squad(sq_arena)
    sq_arena.set_task("0x288BE48A")  # ours (name match)
    carry_mark(sq_arena)
    sq_arena.place()
    arm_squad(sq_arena_minions)
    sq_arena_minions.set_task("0x91D0E73E")  # ours (name match)
    carry_mark(sq_arena_minions)
    sq_arena_minions.place()
    sleep_until(squads_dead([sq_arena], []))
    sleep_until(squads_dead([sq_arena_minions], []))
    place_squads([sq_arena_minions_2], [])
    sleep_until(squads_dead([sq_arena_minions_2], []))
    arena_done = true

def arena_cleared():
    return arena_done

# The ships (ours: ships.mjs): in, their squads out, off again.
script sc_fly_sq_drop_wisdom_cutter():
    carry_mark(sq_drop_wisdom_cutter)
    sq_drop_wisdom_cutter__pilot.place()
    __cs.clear()
    __cs.snap_to(cps_drop_wisdom_entry_path, 0)
    __cs.ability("dropship", "enter_1")
    sq_drop_wisdom_cutter__pilot.execute(__cs)
    sleep(2)
    sleep_until_timeout(sq_drop_wisdom_cutter__pilot.get_command_script_state() != e_command_script_state.executing, 40)
    arm_squad(sq_drop_wisdom)
    carry_mark(sq_drop_wisdom)
    sq_drop_wisdom_cutter__pilot.drop_squad(sq_drop_wisdom)
    sleep(2)
    sleep_until_timeout(not sq_drop_wisdom_cutter__pilot.is_dropping(), 12)
    __cs.clear()
    __cs.move_to(cps_drop_wisdom_exit_path, 0, false)
    __cs.ability("dropship", "exit_1")
    sq_drop_wisdom_cutter__pilot.execute(__cs)
    sleep(2)
    sleep_until_timeout(sq_drop_wisdom_cutter__pilot.get_command_script_state() != e_command_script_state.executing, 40)
    sq_drop_wisdom_cutter__pilot.remove()

script sc_fly_sq_drop_strength_cutter():
    carry_mark(sq_drop_strength_cutter)
    sq_drop_strength_cutter__pilot.place()
    __cs.clear()
    __cs.snap_to(cps_drop_strength_entry_path, 0)
    __cs.ability("dropship", "enter_1")
    sq_drop_strength_cutter__pilot.execute(__cs)
    sleep(2)
    sleep_until_timeout(sq_drop_strength_cutter__pilot.get_command_script_state() != e_command_script_state.executing, 40)
    arm_squad(sq_drop_strength)
    carry_mark(sq_drop_strength)
    sq_drop_strength_cutter__pilot.drop_squad(sq_drop_strength)
    sleep(2)
    sleep_until_timeout(not sq_drop_strength_cutter__pilot.is_dropping(), 12)
    __cs.clear()
    __cs.move_to(cps_drop_strength_exit_path, 0, false)
    __cs.ability("dropship", "exit_1")
    sq_drop_strength_cutter__pilot.execute(__cs)
    sleep(2)
    sleep_until_timeout(sq_drop_strength_cutter__pilot.get_command_script_state() != e_command_script_state.executing, 40)
    sq_drop_strength_cutter__pilot.remove()

