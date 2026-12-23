# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_overlord\strike_overlord\enc_hold_overlord.es
#
# The hold: the encounter of hold_goto, hold_door and hold_tank, in the bundle whose group id is
# 0xeff1b0c8 (slice set 96, region hold; its name was not found, so the file name is ours and
# the bundle is written as its hash). The engine bay squads, the hall squads and the firing
# line, then the tank with its guards, its three rounds of adds and the two named squads. The
# Taken variants (names ending in _taken) and the Taken turrets and goto-deck squads are not
# placed. Authored from the row names (the bundle's objectives are objective_overlord_hold,
# _door_to_tank and _goto_deck, in this order); the order of the squads is ours. Not written:
# the vents, the mines, the ammo crates, the fx objects and the volumes pt_deck and tv_deck (the
# walk to the deck is the deck phase's own).

@activity_bundle(0xEFF1B0C8)
bool bay_done = false
bool hall_done = false
bool tank_done = false
objective objective_overlord_door_to_tank
squad engine_bay_squad1
squad engine_bay_squad2
squad engine_bay_squad3
squad hall_high_squad1
squad hall_low_squad1
squad hall_low_squad2
squad sq_tank
squad_member sq_tank__tank
squad sq_tank_adds1a
squad sq_tank_adds1b
squad sq_tank_adds1c
squad sq_tank_adds2a
squad sq_tank_adds2b
squad sq_tank_adds2c
squad sq_tank_adds3a
squad sq_tank_adds3b
squad sq_tank_adds3c
squad sq_firing_line1
squad sq_firing_line2
squad sq_firing_line3
squad sq_firing_line4
squad sq_tank_sentries
squad sq_tank_backguard
squad sq_tank_frontguard
squad sq_named_gladiator
squad sq_named_centurion
trigger_volume tv_anchor_back
player_trigger pt_anchor_back bind(tv_anchor_back)
strike_overlord_squadwait cw_0
strike_overlord_squadwait cw_1
strike_overlord_squadwait cw_2
strike_overlord_squadwait cw_3
strike_overlord_squadwait cw_4
strike_overlord_squadwait cw_5
strike_overlord_squadwait cw_6
strike_overlord_squadwait cw_7
strike_overlord_squadwait cw_8
strike_overlord_squadwait cw_9
strike_overlord_squadwait cw_10
strike_overlord_squadwait cw_11
strike_overlord_squadwait cw_12
strike_overlord_squadwait cw_13
strike_overlord_squadwait cw_14
strike_overlord_squadwait cw_15
strike_overlord_squadwait cw_16
strike_overlord_squadwait cw_17
strike_overlord_squadwait cw_18
strike_overlord_squadwait cw_19
strike_overlord_squadwait cw_20
strike_overlord_squadwait cw_21
strike_overlord_squadwait cw_22
strike_overlord_squadwait cw_23

# The wait on a squad (ours, see strike_overlord_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == engine_bay_squad1:
        cw_0.mark()
    if sq == engine_bay_squad2:
        cw_1.mark()
    if sq == engine_bay_squad3:
        cw_2.mark()
    if sq == hall_high_squad1:
        cw_3.mark()
    if sq == hall_low_squad1:
        cw_4.mark()
    if sq == hall_low_squad2:
        cw_5.mark()
    if sq == sq_firing_line1:
        cw_6.mark()
    if sq == sq_firing_line2:
        cw_7.mark()
    if sq == sq_firing_line3:
        cw_8.mark()
    if sq == sq_firing_line4:
        cw_9.mark()
    if sq == sq_tank_sentries:
        cw_10.mark()
    if sq == sq_tank_frontguard:
        cw_11.mark()
    if sq == sq_tank_backguard:
        cw_12.mark()
    if sq == sq_named_gladiator:
        cw_13.mark()
    if sq == sq_named_centurion:
        cw_14.mark()
    if sq == sq_tank_adds1a:
        cw_15.mark()
    if sq == sq_tank_adds1b:
        cw_16.mark()
    if sq == sq_tank_adds1c:
        cw_17.mark()
    if sq == sq_tank_adds2a:
        cw_18.mark()
    if sq == sq_tank_adds2b:
        cw_19.mark()
    if sq == sq_tank_adds2c:
        cw_20.mark()
    if sq == sq_tank_adds3a:
        cw_21.mark()
    if sq == sq_tank_adds3b:
        cw_22.mark()
    if sq == sq_tank_adds3c:
        cw_23.mark()
    pass

def squad_gone(sq):
    if sq == engine_bay_squad1:
        return cw_0.gone(engine_bay_squad1, "engine_bay_squad1", false, "")
    if sq == engine_bay_squad2:
        return cw_1.gone(engine_bay_squad2, "engine_bay_squad2", false, "")
    if sq == engine_bay_squad3:
        return cw_2.gone(engine_bay_squad3, "engine_bay_squad3", false, "")
    if sq == hall_high_squad1:
        return cw_3.gone(hall_high_squad1, "hall_high_squad1", false, "")
    if sq == hall_low_squad1:
        return cw_4.gone(hall_low_squad1, "hall_low_squad1", false, "")
    if sq == hall_low_squad2:
        return cw_5.gone(hall_low_squad2, "hall_low_squad2", false, "")
    if sq == sq_firing_line1:
        return cw_6.gone(sq_firing_line1, "sq_firing_line1", false, "")
    if sq == sq_firing_line2:
        return cw_7.gone(sq_firing_line2, "sq_firing_line2", false, "")
    if sq == sq_firing_line3:
        return cw_8.gone(sq_firing_line3, "sq_firing_line3", false, "")
    if sq == sq_firing_line4:
        return cw_9.gone(sq_firing_line4, "sq_firing_line4", false, "")
    if sq == sq_tank_sentries:
        return cw_10.gone(sq_tank_sentries, "sq_tank_sentries", false, "")
    if sq == sq_tank_frontguard:
        return cw_11.gone(sq_tank_frontguard, "sq_tank_frontguard", false, "")
    if sq == sq_tank_backguard:
        return cw_12.gone(sq_tank_backguard, "sq_tank_backguard", false, "")
    if sq == sq_named_gladiator:
        return cw_13.gone(sq_named_gladiator, "sq_named_gladiator", false, "")
    if sq == sq_named_centurion:
        return cw_14.gone(sq_named_centurion, "sq_named_centurion", false, "")
    if sq == sq_tank_adds1a:
        return cw_15.gone(sq_tank_adds1a, "sq_tank_adds1a", false, "")
    if sq == sq_tank_adds1b:
        return cw_16.gone(sq_tank_adds1b, "sq_tank_adds1b", false, "")
    if sq == sq_tank_adds1c:
        return cw_17.gone(sq_tank_adds1c, "sq_tank_adds1c", false, "")
    if sq == sq_tank_adds2a:
        return cw_18.gone(sq_tank_adds2a, "sq_tank_adds2a", false, "")
    if sq == sq_tank_adds2b:
        return cw_19.gone(sq_tank_adds2b, "sq_tank_adds2b", false, "")
    if sq == sq_tank_adds2c:
        return cw_20.gone(sq_tank_adds2c, "sq_tank_adds2c", false, "")
    if sq == sq_tank_adds3a:
        return cw_21.gone(sq_tank_adds3a, "sq_tank_adds3a", false, "")
    if sq == sq_tank_adds3b:
        return cw_22.gone(sq_tank_adds3b, "sq_tank_adds3b", false, "")
    if sq == sq_tank_adds3c:
        return cw_23.gone(sq_tank_adds3c, "sq_tank_adds3c", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(engine_bay_squad1, "engine_bay_squad1", false, "") or held
        held = cw_1.observe(engine_bay_squad2, "engine_bay_squad2", false, "") or held
        held = cw_2.observe(engine_bay_squad3, "engine_bay_squad3", false, "") or held
        held = cw_3.observe(hall_high_squad1, "hall_high_squad1", false, "") or held
        held = cw_4.observe(hall_low_squad1, "hall_low_squad1", false, "") or held
        held = cw_5.observe(hall_low_squad2, "hall_low_squad2", false, "") or held
        held = cw_6.observe(sq_firing_line1, "sq_firing_line1", false, "") or held
        held = cw_7.observe(sq_firing_line2, "sq_firing_line2", false, "") or held
        held = cw_8.observe(sq_firing_line3, "sq_firing_line3", false, "") or held
        held = cw_9.observe(sq_firing_line4, "sq_firing_line4", false, "") or held
        held = cw_10.observe(sq_tank_sentries, "sq_tank_sentries", false, "") or held
        held = cw_11.observe(sq_tank_frontguard, "sq_tank_frontguard", false, "") or held
        held = cw_12.observe(sq_tank_backguard, "sq_tank_backguard", false, "") or held
        held = cw_13.observe(sq_named_gladiator, "sq_named_gladiator", false, "") or held
        held = cw_14.observe(sq_named_centurion, "sq_named_centurion", false, "") or held
        held = cw_15.observe(sq_tank_adds1a, "sq_tank_adds1a", false, "") or held
        held = cw_16.observe(sq_tank_adds1b, "sq_tank_adds1b", false, "") or held
        held = cw_17.observe(sq_tank_adds1c, "sq_tank_adds1c", false, "") or held
        held = cw_18.observe(sq_tank_adds2a, "sq_tank_adds2a", false, "") or held
        held = cw_19.observe(sq_tank_adds2b, "sq_tank_adds2b", false, "") or held
        held = cw_20.observe(sq_tank_adds2c, "sq_tank_adds2c", false, "") or held
        held = cw_21.observe(sq_tank_adds3a, "sq_tank_adds3a", false, "") or held
        held = cw_22.observe(sq_tank_adds3b, "sq_tank_adds3b", false, "") or held
        held = cw_23.observe(sq_tank_adds3c, "sq_tank_adds3c", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_overlord: no squad report from the game yet in this world: waits hold")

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

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall.
def wait_fall(boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive())

def begin_bay():
    sc_bay.wake()

script sc_bay():
    engine_bay_squad1.set_objective(objective_overlord_door_to_tank)
    engine_bay_squad1.set_task("0xFC32A23E")  # ours (the task has the squad's name)
    engine_bay_squad2.set_objective(objective_overlord_door_to_tank)
    engine_bay_squad2.set_task("0xFC32A23D")  # ours (the task has the squad's name)
    engine_bay_squad3.set_objective(objective_overlord_door_to_tank)
    engine_bay_squad3.set_task("0xFC32A23C")  # ours (the task has the squad's name)
    fight([engine_bay_squad1, engine_bay_squad2, engine_bay_squad3])
    bay_done = true

def bay_cleared():
    return bay_done

def begin_hall():
    sc_hall.wake()

script sc_hall():
    hall_high_squad1.set_objective(objective_overlord_door_to_tank)
    hall_high_squad1.set_task("0xE3762D0D")  # ours (the task has the squad's name)
    hall_low_squad1.set_objective(objective_overlord_door_to_tank)
    hall_low_squad1.set_task("0x9F997041")  # ours (the task has the squad's name)
    hall_low_squad2.set_objective(objective_overlord_door_to_tank)
    hall_low_squad2.set_task("0x9F997042")  # ours (the task has the squad's name)
    fight([hall_high_squad1, hall_low_squad1, hall_low_squad2])
    fight([sq_firing_line1, sq_firing_line2, sq_firing_line3, sq_firing_line4])
    hall_done = true

def hall_cleared():
    return hall_done

def begin_tank():
    sc_tank.wake()

# The tank's guards first; the rear guard and the named squads when the party is at the back
# (pt_anchor_back); the tank comes with its adds in three rounds.
script sc_tank():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from tester runs
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_anchor_back.reset()
    fight([sq_tank_sentries, sq_tank_frontguard])
    sleep_until(pt_anchor_back.is_triggered())
    fight([sq_tank_backguard, sq_named_gladiator, sq_named_centurion])
    place_group([sq_tank])
    fight([sq_tank_adds1a, sq_tank_adds1b, sq_tank_adds1c])
    fight([sq_tank_adds2a, sq_tank_adds2b, sq_tank_adds2c])
    fight([sq_tank_adds3a, sq_tank_adds3b, sq_tank_adds3c])
    wait_fall(sq_tank__tank)
    tank_done = true

def tank_dead():
    return tank_done
