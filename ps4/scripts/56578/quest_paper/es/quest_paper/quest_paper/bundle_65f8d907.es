# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_paper\quest_paper\bundle_65f8d907.es
#
# The lobby: the bundle 0x65f8d907 (slice set 96; no name found for it). Written: the 21 squads of
# the front and the main fight (the two dropship squads among them). The groups and their order
# are ours (inferred from the names). Not written: the vex gate object and the 12 arc effect
# objects, the two AI objectives, the five monitors' triggers and volumes (the cabal spawn, the
# goblin assault start, the stairs and main punish and the front minotaur punish), the squad
# groups, the disciple cloud groups and the pilots, the firing areas and influencer sets.

@activity_bundle(0x65f8d907)
bool front_done = false
bool main_done = false
squad _sq_front_back_fodder
squad _sq_front_central_fodder
squad _sq_front_pit_fodder
squad _sq_front_side_heavy_fodder
squad _sq_front_punish_minotaur
squad _sq_dropship_squad_1
squad _sq_dropship_squad_2
squad _sq_main_early_hobgoblin_snipers
squad _sq_main_hobgoblin_sniper_left
squad _sq_main_early_stair_base_phalanx
squad _sq_main_front_pit_phalanx
squad _sq_main_goblin_assault_left
squad _sq_main_goblin_assault_right
squad _sq_main_goblin_core
squad _sq_main_minotaur_core
squad _sq_main_center_centurion
squad _sq_main_side_psions
static_array<squad, 2> _sq_main_disciple
squad _sq_main_disciple_fodder_left
squad _sq_main_disciple_fodder_right
squad _sq_main_punish_goblins
squad _sq_main_punish_upstairs_hobgoblins
quest_paper_squadwait cw_0
quest_paper_squadwait cw_1
quest_paper_squadwait cw_2
quest_paper_squadwait cw_3
quest_paper_squadwait cw_4
quest_paper_squadwait cw_5
quest_paper_squadwait cw_6
quest_paper_squadwait cw_7
quest_paper_squadwait cw_8
quest_paper_squadwait cw_9
quest_paper_squadwait cw_10
quest_paper_squadwait cw_11
quest_paper_squadwait cw_12
quest_paper_squadwait cw_13
quest_paper_squadwait cw_14
quest_paper_squadwait cw_15
quest_paper_squadwait cw_16
quest_paper_squadwait cw_17
quest_paper_squadwait cw_18
quest_paper_squadwait cw_19
quest_paper_squadwait cw_20

def arm_squad(sq):
    pass

# The wait on a squad (ours, see quest_paper_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == _sq_front_back_fodder:
        cw_0.mark()
    if sq == _sq_front_central_fodder:
        cw_1.mark()
    if sq == _sq_front_pit_fodder:
        cw_2.mark()
    if sq == _sq_front_side_heavy_fodder:
        cw_3.mark()
    if sq == _sq_front_punish_minotaur:
        cw_4.mark()
    if sq == _sq_main_early_hobgoblin_snipers:
        cw_5.mark()
    if sq == _sq_main_hobgoblin_sniper_left:
        cw_6.mark()
    if sq == _sq_main_early_stair_base_phalanx:
        cw_7.mark()
    if sq == _sq_main_front_pit_phalanx:
        cw_8.mark()
    if sq == _sq_main_goblin_assault_left:
        cw_9.mark()
    if sq == _sq_main_goblin_assault_right:
        cw_10.mark()
    if sq == _sq_main_goblin_core:
        cw_11.mark()
    if sq == _sq_main_minotaur_core:
        cw_12.mark()
    if sq == _sq_main_center_centurion:
        cw_13.mark()
    if sq == _sq_main_side_psions:
        cw_14.mark()
    if sq == _sq_main_disciple_fodder_left:
        cw_15.mark()
    if sq == _sq_main_disciple_fodder_right:
        cw_16.mark()
    if sq == _sq_main_disciple[0]:
        cw_17.mark()
    if sq == _sq_main_disciple[1]:
        cw_18.mark()
    if sq == _sq_main_punish_goblins:
        cw_19.mark()
    if sq == _sq_main_punish_upstairs_hobgoblins:
        cw_20.mark()
    pass

def squad_gone(sq):
    if sq == _sq_front_back_fodder:
        return cw_0.gone(_sq_front_back_fodder, "_sq_front_back_fodder", false, "")
    if sq == _sq_front_central_fodder:
        return cw_1.gone(_sq_front_central_fodder, "_sq_front_central_fodder", false, "")
    if sq == _sq_front_pit_fodder:
        return cw_2.gone(_sq_front_pit_fodder, "_sq_front_pit_fodder", false, "")
    if sq == _sq_front_side_heavy_fodder:
        return cw_3.gone(_sq_front_side_heavy_fodder, "_sq_front_side_heavy_fodder", false, "")
    if sq == _sq_front_punish_minotaur:
        return cw_4.gone(_sq_front_punish_minotaur, "_sq_front_punish_minotaur", false, "")
    if sq == _sq_main_early_hobgoblin_snipers:
        return cw_5.gone(_sq_main_early_hobgoblin_snipers, "_sq_main_early_hobgoblin_snipers", false, "")
    if sq == _sq_main_hobgoblin_sniper_left:
        return cw_6.gone(_sq_main_hobgoblin_sniper_left, "_sq_main_hobgoblin_sniper_left", false, "")
    if sq == _sq_main_early_stair_base_phalanx:
        return cw_7.gone(_sq_main_early_stair_base_phalanx, "_sq_main_early_stair_base_phalanx", false, "")
    if sq == _sq_main_front_pit_phalanx:
        return cw_8.gone(_sq_main_front_pit_phalanx, "_sq_main_front_pit_phalanx", false, "")
    if sq == _sq_main_goblin_assault_left:
        return cw_9.gone(_sq_main_goblin_assault_left, "_sq_main_goblin_assault_left", false, "")
    if sq == _sq_main_goblin_assault_right:
        return cw_10.gone(_sq_main_goblin_assault_right, "_sq_main_goblin_assault_right", false, "")
    if sq == _sq_main_goblin_core:
        return cw_11.gone(_sq_main_goblin_core, "_sq_main_goblin_core", false, "")
    if sq == _sq_main_minotaur_core:
        return cw_12.gone(_sq_main_minotaur_core, "_sq_main_minotaur_core", false, "")
    if sq == _sq_main_center_centurion:
        return cw_13.gone(_sq_main_center_centurion, "_sq_main_center_centurion", false, "")
    if sq == _sq_main_side_psions:
        return cw_14.gone(_sq_main_side_psions, "_sq_main_side_psions", false, "")
    if sq == _sq_main_disciple_fodder_left:
        return cw_15.gone(_sq_main_disciple_fodder_left, "_sq_main_disciple_fodder_left", false, "")
    if sq == _sq_main_disciple_fodder_right:
        return cw_16.gone(_sq_main_disciple_fodder_right, "_sq_main_disciple_fodder_right", false, "")
    if sq == _sq_main_disciple[0]:
        return cw_17.gone(_sq_main_disciple[0], "_sq_main_disciple[0]", false, "")
    if sq == _sq_main_disciple[1]:
        return cw_18.gone(_sq_main_disciple[1], "_sq_main_disciple[1]", false, "")
    if sq == _sq_main_punish_goblins:
        return cw_19.gone(_sq_main_punish_goblins, "_sq_main_punish_goblins", false, "")
    if sq == _sq_main_punish_upstairs_hobgoblins:
        return cw_20.gone(_sq_main_punish_upstairs_hobgoblins, "_sq_main_punish_upstairs_hobgoblins", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(_sq_front_back_fodder, "_sq_front_back_fodder", false, "") or held
        held = cw_1.observe(_sq_front_central_fodder, "_sq_front_central_fodder", false, "") or held
        held = cw_2.observe(_sq_front_pit_fodder, "_sq_front_pit_fodder", false, "") or held
        held = cw_3.observe(_sq_front_side_heavy_fodder, "_sq_front_side_heavy_fodder", false, "") or held
        held = cw_4.observe(_sq_front_punish_minotaur, "_sq_front_punish_minotaur", false, "") or held
        held = cw_5.observe(_sq_main_early_hobgoblin_snipers, "_sq_main_early_hobgoblin_snipers", false, "") or held
        held = cw_6.observe(_sq_main_hobgoblin_sniper_left, "_sq_main_hobgoblin_sniper_left", false, "") or held
        held = cw_7.observe(_sq_main_early_stair_base_phalanx, "_sq_main_early_stair_base_phalanx", false, "") or held
        held = cw_8.observe(_sq_main_front_pit_phalanx, "_sq_main_front_pit_phalanx", false, "") or held
        held = cw_9.observe(_sq_main_goblin_assault_left, "_sq_main_goblin_assault_left", false, "") or held
        held = cw_10.observe(_sq_main_goblin_assault_right, "_sq_main_goblin_assault_right", false, "") or held
        held = cw_11.observe(_sq_main_goblin_core, "_sq_main_goblin_core", false, "") or held
        held = cw_12.observe(_sq_main_minotaur_core, "_sq_main_minotaur_core", false, "") or held
        held = cw_13.observe(_sq_main_center_centurion, "_sq_main_center_centurion", false, "") or held
        held = cw_14.observe(_sq_main_side_psions, "_sq_main_side_psions", false, "") or held
        held = cw_15.observe(_sq_main_disciple_fodder_left, "_sq_main_disciple_fodder_left", false, "") or held
        held = cw_16.observe(_sq_main_disciple_fodder_right, "_sq_main_disciple_fodder_right", false, "") or held
        held = cw_17.observe(_sq_main_disciple[0], "_sq_main_disciple[0]", false, "") or held
        held = cw_18.observe(_sq_main_disciple[1], "_sq_main_disciple[1]", false, "") or held
        held = cw_19.observe(_sq_main_punish_goblins, "_sq_main_punish_goblins", false, "") or held
        held = cw_20.observe(_sq_main_punish_upstairs_hobgoblins, "_sq_main_punish_upstairs_hobgoblins", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("quest_paper: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending():
            if idle_after([_sq_front_back_fodder, _sq_front_central_fodder, _sq_front_pit_fodder, _sq_front_side_heavy_fodder, _sq_front_punish_minotaur, _sq_main_early_hobgoblin_snipers, _sq_main_hobgoblin_sniper_left, _sq_main_early_stair_base_phalanx, _sq_main_front_pit_phalanx, _sq_main_goblin_assault_left, _sq_main_goblin_assault_right, _sq_main_goblin_core, _sq_main_minotaur_core, _sq_main_center_centurion, _sq_main_side_psions, _sq_main_disciple_fodder_left, _sq_main_disciple_fodder_right, _sq_main_disciple[0], _sq_main_disciple[1], _sq_main_punish_goblins, _sq_main_punish_upstairs_hobgoblins], []) > 0:
                cw_0.give_up("_sq_front_back_fodder", _sq_front_back_fodder, true)
                cw_1.give_up("_sq_front_central_fodder", _sq_front_central_fodder, true)
                cw_2.give_up("_sq_front_pit_fodder", _sq_front_pit_fodder, true)
                cw_3.give_up("_sq_front_side_heavy_fodder", _sq_front_side_heavy_fodder, true)
                cw_4.give_up("_sq_front_punish_minotaur", _sq_front_punish_minotaur, true)
                cw_5.give_up("_sq_main_early_hobgoblin_snipers", _sq_main_early_hobgoblin_snipers, false)
                cw_6.give_up("_sq_main_hobgoblin_sniper_left", _sq_main_hobgoblin_sniper_left, false)
                cw_7.give_up("_sq_main_early_stair_base_phalanx", _sq_main_early_stair_base_phalanx, true)
                cw_8.give_up("_sq_main_front_pit_phalanx", _sq_main_front_pit_phalanx, true)
                cw_9.give_up("_sq_main_goblin_assault_left", _sq_main_goblin_assault_left, true)
                cw_10.give_up("_sq_main_goblin_assault_right", _sq_main_goblin_assault_right, true)
                cw_11.give_up("_sq_main_goblin_core", _sq_main_goblin_core, true)
                cw_12.give_up("_sq_main_minotaur_core", _sq_main_minotaur_core, true)
                cw_13.give_up("_sq_main_center_centurion", _sq_main_center_centurion, false)
                cw_14.give_up("_sq_main_side_psions", _sq_main_side_psions, true)
                cw_15.give_up("_sq_main_disciple_fodder_left", _sq_main_disciple_fodder_left, true)
                cw_16.give_up("_sq_main_disciple_fodder_right", _sq_main_disciple_fodder_right, true)
                cw_17.give_up("_sq_main_disciple[0]", _sq_main_disciple[0], true)
                cw_18.give_up("_sq_main_disciple[1]", _sq_main_disciple[1], true)
                cw_19.give_up("_sq_main_punish_goblins", _sq_main_punish_goblins, true)
                cw_20.give_up("_sq_main_punish_upstairs_hobgoblins", _sq_main_punish_upstairs_hobgoblins, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == _sq_front_back_fodder:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_front_central_fodder:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_front_pit_fodder:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_front_side_heavy_fodder:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_front_punish_minotaur:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_main_early_stair_base_phalanx:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_main_front_pit_phalanx:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_main_goblin_assault_left:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_main_goblin_assault_right:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_main_goblin_core:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_main_minotaur_core:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_main_side_psions:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_main_disciple_fodder_left:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_main_disciple_fodder_right:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_main_disciple[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_main_disciple[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_main_punish_goblins:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == _sq_main_punish_upstairs_hobgoblins:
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
    if sq == _sq_front_back_fodder:
        return cw_0.still_for()
    if sq == _sq_front_central_fodder:
        return cw_1.still_for()
    if sq == _sq_front_pit_fodder:
        return cw_2.still_for()
    if sq == _sq_front_side_heavy_fodder:
        return cw_3.still_for()
    if sq == _sq_front_punish_minotaur:
        return cw_4.still_for()
    if sq == _sq_main_early_hobgoblin_snipers:
        return cw_5.still_for()
    if sq == _sq_main_hobgoblin_sniper_left:
        return cw_6.still_for()
    if sq == _sq_main_early_stair_base_phalanx:
        return cw_7.still_for()
    if sq == _sq_main_front_pit_phalanx:
        return cw_8.still_for()
    if sq == _sq_main_goblin_assault_left:
        return cw_9.still_for()
    if sq == _sq_main_goblin_assault_right:
        return cw_10.still_for()
    if sq == _sq_main_goblin_core:
        return cw_11.still_for()
    if sq == _sq_main_minotaur_core:
        return cw_12.still_for()
    if sq == _sq_main_center_centurion:
        return cw_13.still_for()
    if sq == _sq_main_side_psions:
        return cw_14.still_for()
    if sq == _sq_main_disciple_fodder_left:
        return cw_15.still_for()
    if sq == _sq_main_disciple_fodder_right:
        return cw_16.still_for()
    if sq == _sq_main_disciple[0]:
        return cw_17.still_for()
    if sq == _sq_main_disciple[1]:
        return cw_18.still_for()
    if sq == _sq_main_punish_goblins:
        return cw_19.still_for()
    if sq == _sq_main_punish_upstairs_hobgoblins:
        return cw_20.still_for()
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

def begin_front():
    sc_front.wake()

script sc_front():
    place_squads([_sq_front_back_fodder, _sq_front_central_fodder, _sq_front_pit_fodder, _sq_front_side_heavy_fodder], [])
    sleep_until(squads_dead([_sq_front_back_fodder, _sq_front_central_fodder, _sq_front_pit_fodder, _sq_front_side_heavy_fodder], []))
    place_squads([_sq_front_punish_minotaur], [])
    sleep_until(squads_dead([_sq_front_punish_minotaur], []))
    front_done = true

def front_cleared():
    return front_done

def begin_main():
    sc_main.wake()

script sc_main():
    place_squads([_sq_dropship_squad_1, _sq_dropship_squad_2], [])
    place_squads([_sq_main_early_hobgoblin_snipers, _sq_main_hobgoblin_sniper_left, _sq_main_early_stair_base_phalanx, _sq_main_front_pit_phalanx], [])
    place_group([_sq_main_goblin_core, _sq_main_minotaur_core])
    sleep_until(squads_dead([_sq_main_early_hobgoblin_snipers, _sq_main_hobgoblin_sniper_left, _sq_main_early_stair_base_phalanx, _sq_main_front_pit_phalanx], []))
    place_group([_sq_main_goblin_assault_left, _sq_main_goblin_assault_right, _sq_main_center_centurion, _sq_main_side_psions])
    sleep_until(squads_dead([_sq_main_goblin_assault_left, _sq_main_goblin_assault_right, _sq_main_goblin_core, _sq_main_minotaur_core, _sq_main_center_centurion, _sq_main_side_psions], []))
    place_squads([_sq_main_disciple_fodder_left, _sq_main_disciple_fodder_right], [_sq_main_disciple])
    sleep_until(squads_dead([_sq_main_disciple_fodder_left, _sq_main_disciple_fodder_right], [_sq_main_disciple]))
    place_squads([_sq_main_punish_goblins, _sq_main_punish_upstairs_hobgoblins], [])
    sleep_until(squads_dead([_sq_main_punish_goblins, _sq_main_punish_upstairs_hobgoblins], []))
    main_done = true

def main_cleared():
    return main_done
