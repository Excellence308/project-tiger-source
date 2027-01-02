# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_rook\mission_rook\bundle_bdff5892.es
#
# Pretender to the Throne (339). The way is destinypedia's (Pretender to the Throne): from the
# Mausoleum to the Founts, the Taken there, then Malok, who gets away. That Malok comes once the
# first group is dead, and the other groups during his fight, is what footage of the original
# shows (one run). Which rows those groups are and what calls the second and the third are ours,
# inferred from the names. All eight of the dialogue bundle's lines play now: four at their
# recorded cues (tools/strike-gen/sequences.tsv), four as helpers the block's phase calls (the two
# nudges of the fight and two on Malok's music). The Founts (slice set 0). The first group comes
# as a player crosses its volume, and Malok once it is dead. The next group comes with him; the
# second and the third as a player crosses their volume, once the group before is dead, or as his
# health falls to 0.7 and 0.3 (ours: about where the two marks on his bar are). Nothing waits on
# these groups: he may be beaten before they come or with them standing. Written: the effect
# object (o_block_taken_effect), created and ordered as the fight begins (ours: no recording of
# the original shows it change), the cue the Ghost's first nudge hangs on. The boss safeguard
# (ho_boss_safeguard with its filter of_boss_safeguard) takes every kind of damage times 0, so it
# goes on him only as he gets away at the end of his health (the threshold is ours), and off as he
# is gone (safeguard.mjs). That the filter names him is ours (the rows pair them). Not written:
# the turret, the ten polyps with their blights, the triggers pt_final, pt_herewego and pt_nosign.

@activity_bundle(0xbdff5892)
bool block_done = false
bool malok_done = false
bool waves_done = false
trigger_volume tv_initial
player_trigger pt_initial bind(tv_initial)
trigger_volume tv_first
player_trigger pt_first bind(tv_first)
trigger_volume tv_second
player_trigger pt_second bind(tv_second)
trigger_volume tv_third
player_trigger pt_third bind(tv_third)
static_array<squad, 5> sq_snipers
static_array<squad, 2> sq_third
object o_block_taken_effect
static_array<squad, 2> sq_first
static_array<squad, 2> sq_second
squad sq_initial1
squad sq_initial2
squad sq_boss
squad_member sq_boss__knight
hop_on ho_boss_safeguard
object_filter of_boss_safeguard
mission_rook_squadwait cw_0
mission_rook_squadwait cw_1
mission_rook_squadwait cw_2
mission_rook_squadwait cw_3
mission_rook_squadwait cw_4
mission_rook_squadwait cw_5
mission_rook_squadwait cw_6
encounter_handle bundle_e4fea749  # recorded sequences

# The wait on a squad (ours, see mission_rook_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_initial1:
        cw_0.mark()
    if sq == sq_initial2:
        cw_1.mark()
    if sq == sq_boss:
        cw_2.mark()
    if sq == sq_first[0]:
        cw_3.mark()
    if sq == sq_first[1]:
        cw_4.mark()
    if sq == sq_second[0]:
        cw_5.mark()
    if sq == sq_second[1]:
        cw_6.mark()
    pass

def squad_gone(sq):
    if sq == sq_initial1:
        return cw_0.gone(sq_initial1, "sq_initial1", false, "")
    if sq == sq_initial2:
        return cw_1.gone(sq_initial2, "sq_initial2", false, "")
    if sq == sq_boss:
        return cw_2.gone(sq_boss, "sq_boss", true, "in the last fight of this world, before its end")
    if sq == sq_first[0]:
        return cw_3.gone(sq_first[0], "sq_first[0]", false, "")
    if sq == sq_first[1]:
        return cw_4.gone(sq_first[1], "sq_first[1]", false, "")
    if sq == sq_second[0]:
        return cw_5.gone(sq_second[0], "sq_second[0]", false, "")
    if sq == sq_second[1]:
        return cw_6.gone(sq_second[1], "sq_second[1]", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_initial1, "sq_initial1", false, "") or held
        held = cw_1.observe(sq_initial2, "sq_initial2", false, "") or held
        held = cw_2.observe(sq_boss, "sq_boss", true, "in the last fight of this world, before its end") or held
        held = cw_3.observe(sq_first[0], "sq_first[0]", false, "") or held
        held = cw_4.observe(sq_first[1], "sq_first[1]", false, "") or held
        held = cw_5.observe(sq_second[0], "sq_second[0]", false, "") or held
        held = cw_6.observe(sq_second[1], "sq_second[1]", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_rook: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending():
            if idle_after([sq_initial1, sq_initial2, sq_boss, sq_first[0], sq_first[1], sq_second[0], sq_second[1]], []) > 0:
                cw_0.give_up("sq_initial1", sq_initial1, true)
                cw_1.give_up("sq_initial2", sq_initial2, true)
                cw_3.give_up("sq_first[0]", sq_first[0], true)
                cw_4.give_up("sq_first[1]", sq_first[1], true)
                cw_5.give_up("sq_second[0]", sq_second[0], true)
                cw_6.give_up("sq_second[1]", sq_second[1], true)
            elif (cw_0.met(sq_initial1) or cw_1.met(sq_initial2) or cw_3.met(sq_first[0]) or cw_4.met(sq_first[1]) or cw_5.met(sq_second[0]) or cw_6.met(sq_second[1])) and fight_quiet([sq_initial1, sq_initial2, sq_boss, sq_first[0], sq_first[1], sq_second[0], sq_second[1]]):
                cw_0.leave_out("sq_initial1", sq_initial1)
                cw_1.leave_out("sq_initial2", sq_initial2)
                cw_3.leave_out("sq_first[0]", sq_first[0])
                cw_4.leave_out("sq_first[1]", sq_first[1])
                cw_5.leave_out("sq_second[0]", sq_second[0])
                cw_6.leave_out("sq_second[1]", sq_second[1])

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_initial1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_initial2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_first[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_first[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_second[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_second[1]:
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
    if sq == sq_initial1:
        return cw_0.still_for()
    if sq == sq_initial2:
        return cw_1.still_for()
    if sq == sq_boss:
        return cw_2.still_for()
    if sq == sq_first[0]:
        return cw_3.still_for()
    if sq == sq_first[1]:
        return cw_4.still_for()
    if sq == sq_second[0]:
        return cw_5.still_for()
    if sq == sq_second[1]:
        return cw_6.still_for()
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

def begin_block():
    sc_block.wake()

script sc_block():
    o_block_taken_effect.create()
    o_block_taken_effect.set_device_position(1)  # the Taken take the block: its effect stands (ours, no recording of the original shows it change)
    pt_initial.reset()
    pt_first.reset()
    sleep_until(pt_initial.is_triggered() or pt_first.is_triggered())
    place_squads([sq_initial1, sq_initial2], [])
    sleep_until(squads_dead([sq_initial1, sq_initial2], []))
    block_done = true

def block_cleared():
    return block_done

def begin_malok():
    sc_malok.wake()

script sc_malok():
    place_squads([sq_boss], [])
    sleep_until_timeout(sq_boss__knight.is_alive(), 30)
    sleep_until(sq_boss__knight.get_health_fraction() < 0.05 or squads_dead([sq_boss], []))  # he gets away: he cannot be killed
    # He gets away: nobody can hurt him meanwhile (the content's safeguard); the clock alone ends it (safeguard.mjs)
    of_boss_safeguard.clear()
    of_boss_safeguard.add(sq_boss)
    ho_boss_safeguard.set_filter(of_boss_safeguard)
    sq_boss.activate_temperament("temper_combat_flee")
    sleep(8)
    sq_boss.remove()
    ho_boss_safeguard.clear_filter()
    malok_done = true

def malok_cleared():
    return malok_done

def begin_waves():
    sc_waves.wake()

script sc_waves():
    sleep_until_timeout(sq_boss__knight.is_alive(), 30)
    if not malok_done:
        place_squads([], [sq_first])
    pt_second.reset()
    sleep_until(malok_done or pt_second.is_triggered() or sq_boss__knight.get_health_fraction() <= 0.7 or squads_dead([], [sq_first]))
    if not malok_done:
        place_squads([], [sq_second, sq_snipers])
    pt_third.reset()
    sleep_until(malok_done or pt_third.is_triggered() or sq_boss__knight.get_health_fraction() <= 0.3 or squads_dead([], [sq_second]))
    if not malok_done:
        place_squads([], [sq_third])
    waves_done = true

def waves_cleared():
    return waves_done

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(sq_initial1.area_entered())
    sleep(0.5)
    bundle_e4fea749.seq_hsm_rok_010_30.cue_start()

@startup()
script seq_cue_2():
    sleep_until(sq_initial1.was_reported_alive())
    sleep_until(sq_initial1.alive_count() == 0)
    sleep(0.8)
    bundle_e4fea749.seq_hsm_rok_010_60.cue_start()
# end of recorded sequences
