# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_paradox\mission_paradox\bundle_f9440ab9.es
#
# The pit: the bundle 0xf9440ab9 (slice set 136; no name found for it). Written: the squads one
# run of the live capture shows change, in that order: the sniper and boss squads with the first
# wave's forward and rear squads; the second wave's assault and sniper squads, then its rear
# squads; the third wave's forward squads, then its rear squads; the fourth wave's hobgoblin and
# minotaur squads; the chase trigger it crosses (wave_4_chase_trigger), declared; and the pit's
# door (door_a_device). Not written: the boss squads and spawn squads of waves 2 to 4
# (wave_N_boss_squad_spawn), the shield generators, the detain applicator, the Taken fx object,
# the hop-ons and filter of the shield, the blight spawners, the boss performance, look trigger
# and teleport and chase points, the AI objective and its advance row: one run of the live capture
# does not show them change and what places them is not in the rows.

@activity_bundle(0xf9440ab9)
bool waves_done = false
trigger_volume wave_4_chase_volume
player_trigger wave_4_chase_trigger bind(wave_4_chase_volume)
squad sniper_squad
squad boss_squad
static_array<squad, 2> wave_1_forward_squads
static_array<squad, 2> wave_1_rear_squads
squad wave_2_forward_assault_squad
squad wave_2_forward_sniper_squad
static_array<squad, 2> wave_2_rear_squads
static_array<squad, 2> wave_3_forward_squads
static_array<squad, 2> wave_3_rear_squads
static_array<squad, 2> wave_4_hobgoblin_squads
static_array<squad, 2> wave_4_minotaur_squads
device door_a_device
objective ai_objective
mission_paradox_squadwait cw_0
mission_paradox_squadwait cw_1
mission_paradox_squadwait cw_2
mission_paradox_squadwait cw_3
mission_paradox_squadwait cw_4
mission_paradox_squadwait cw_5
mission_paradox_squadwait cw_6
mission_paradox_squadwait cw_7
mission_paradox_squadwait cw_8
mission_paradox_squadwait cw_9
mission_paradox_squadwait cw_10
mission_paradox_squadwait cw_11
mission_paradox_squadwait cw_12
mission_paradox_squadwait cw_13
mission_paradox_squadwait cw_14
mission_paradox_squadwait cw_15
mission_paradox_squadwait cw_16
mission_paradox_squadwait cw_17

def arm_squad(sq):
    sq.set_objective(ai_objective)

# The wait on a squad (ours, see mission_paradox_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sniper_squad:
        cw_0.mark()
    if sq == wave_1_forward_squads[0]:
        cw_1.mark()
    if sq == wave_1_forward_squads[1]:
        cw_2.mark()
    if sq == wave_1_rear_squads[0]:
        cw_3.mark()
    if sq == wave_1_rear_squads[1]:
        cw_4.mark()
    if sq == wave_2_forward_assault_squad:
        cw_5.mark()
    if sq == wave_2_forward_sniper_squad:
        cw_6.mark()
    if sq == wave_2_rear_squads[0]:
        cw_7.mark()
    if sq == wave_2_rear_squads[1]:
        cw_8.mark()
    if sq == wave_3_forward_squads[0]:
        cw_9.mark()
    if sq == wave_3_forward_squads[1]:
        cw_10.mark()
    if sq == wave_3_rear_squads[0]:
        cw_11.mark()
    if sq == wave_3_rear_squads[1]:
        cw_12.mark()
    if sq == wave_4_hobgoblin_squads[0]:
        cw_13.mark()
    if sq == wave_4_hobgoblin_squads[1]:
        cw_14.mark()
    if sq == wave_4_minotaur_squads[0]:
        cw_15.mark()
    if sq == wave_4_minotaur_squads[1]:
        cw_16.mark()
    if sq == boss_squad:
        cw_17.mark()
    pass

def squad_gone(sq):
    if sq == sniper_squad:
        return cw_0.gone(sniper_squad, "sniper_squad", false, "")
    if sq == wave_1_forward_squads[0]:
        return cw_1.gone(wave_1_forward_squads[0], "wave_1_forward_squads[0]", false, "")
    if sq == wave_1_forward_squads[1]:
        return cw_2.gone(wave_1_forward_squads[1], "wave_1_forward_squads[1]", false, "")
    if sq == wave_1_rear_squads[0]:
        return cw_3.gone(wave_1_rear_squads[0], "wave_1_rear_squads[0]", false, "")
    if sq == wave_1_rear_squads[1]:
        return cw_4.gone(wave_1_rear_squads[1], "wave_1_rear_squads[1]", false, "")
    if sq == wave_2_forward_assault_squad:
        return cw_5.gone(wave_2_forward_assault_squad, "wave_2_forward_assault_squad", false, "")
    if sq == wave_2_forward_sniper_squad:
        return cw_6.gone(wave_2_forward_sniper_squad, "wave_2_forward_sniper_squad", false, "")
    if sq == wave_2_rear_squads[0]:
        return cw_7.gone(wave_2_rear_squads[0], "wave_2_rear_squads[0]", false, "")
    if sq == wave_2_rear_squads[1]:
        return cw_8.gone(wave_2_rear_squads[1], "wave_2_rear_squads[1]", false, "")
    if sq == wave_3_forward_squads[0]:
        return cw_9.gone(wave_3_forward_squads[0], "wave_3_forward_squads[0]", false, "")
    if sq == wave_3_forward_squads[1]:
        return cw_10.gone(wave_3_forward_squads[1], "wave_3_forward_squads[1]", false, "")
    if sq == wave_3_rear_squads[0]:
        return cw_11.gone(wave_3_rear_squads[0], "wave_3_rear_squads[0]", false, "")
    if sq == wave_3_rear_squads[1]:
        return cw_12.gone(wave_3_rear_squads[1], "wave_3_rear_squads[1]", false, "")
    if sq == wave_4_hobgoblin_squads[0]:
        return cw_13.gone(wave_4_hobgoblin_squads[0], "wave_4_hobgoblin_squads[0]", false, "")
    if sq == wave_4_hobgoblin_squads[1]:
        return cw_14.gone(wave_4_hobgoblin_squads[1], "wave_4_hobgoblin_squads[1]", false, "")
    if sq == wave_4_minotaur_squads[0]:
        return cw_15.gone(wave_4_minotaur_squads[0], "wave_4_minotaur_squads[0]", false, "")
    if sq == wave_4_minotaur_squads[1]:
        return cw_16.gone(wave_4_minotaur_squads[1], "wave_4_minotaur_squads[1]", false, "")
    if sq == boss_squad:
        return cw_17.gone(boss_squad, "boss_squad", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sniper_squad, "sniper_squad", false, "") or held
        held = cw_1.observe(wave_1_forward_squads[0], "wave_1_forward_squads[0]", false, "") or held
        held = cw_2.observe(wave_1_forward_squads[1], "wave_1_forward_squads[1]", false, "") or held
        held = cw_3.observe(wave_1_rear_squads[0], "wave_1_rear_squads[0]", false, "") or held
        held = cw_4.observe(wave_1_rear_squads[1], "wave_1_rear_squads[1]", false, "") or held
        held = cw_5.observe(wave_2_forward_assault_squad, "wave_2_forward_assault_squad", false, "") or held
        held = cw_6.observe(wave_2_forward_sniper_squad, "wave_2_forward_sniper_squad", false, "") or held
        held = cw_7.observe(wave_2_rear_squads[0], "wave_2_rear_squads[0]", false, "") or held
        held = cw_8.observe(wave_2_rear_squads[1], "wave_2_rear_squads[1]", false, "") or held
        held = cw_9.observe(wave_3_forward_squads[0], "wave_3_forward_squads[0]", false, "") or held
        held = cw_10.observe(wave_3_forward_squads[1], "wave_3_forward_squads[1]", false, "") or held
        held = cw_11.observe(wave_3_rear_squads[0], "wave_3_rear_squads[0]", false, "") or held
        held = cw_12.observe(wave_3_rear_squads[1], "wave_3_rear_squads[1]", false, "") or held
        held = cw_13.observe(wave_4_hobgoblin_squads[0], "wave_4_hobgoblin_squads[0]", false, "") or held
        held = cw_14.observe(wave_4_hobgoblin_squads[1], "wave_4_hobgoblin_squads[1]", false, "") or held
        held = cw_15.observe(wave_4_minotaur_squads[0], "wave_4_minotaur_squads[0]", false, "") or held
        held = cw_16.observe(wave_4_minotaur_squads[1], "wave_4_minotaur_squads[1]", false, "") or held
        held = cw_17.observe(boss_squad, "boss_squad", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_paradox: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending():
            if idle_after([sniper_squad, wave_1_forward_squads[0], wave_1_forward_squads[1], wave_1_rear_squads[0], wave_1_rear_squads[1], wave_2_forward_assault_squad, wave_2_forward_sniper_squad, wave_2_rear_squads[0], wave_2_rear_squads[1], wave_3_forward_squads[0], wave_3_forward_squads[1], wave_3_rear_squads[0], wave_3_rear_squads[1], wave_4_hobgoblin_squads[0], wave_4_hobgoblin_squads[1], wave_4_minotaur_squads[0], wave_4_minotaur_squads[1], boss_squad], []) > 0:
                cw_0.give_up("sniper_squad", sniper_squad, false)
                cw_1.give_up("wave_1_forward_squads[0]", wave_1_forward_squads[0], true)
                cw_2.give_up("wave_1_forward_squads[1]", wave_1_forward_squads[1], true)
                cw_3.give_up("wave_1_rear_squads[0]", wave_1_rear_squads[0], true)
                cw_4.give_up("wave_1_rear_squads[1]", wave_1_rear_squads[1], true)
                cw_5.give_up("wave_2_forward_assault_squad", wave_2_forward_assault_squad, false)
                cw_6.give_up("wave_2_forward_sniper_squad", wave_2_forward_sniper_squad, false)
                cw_7.give_up("wave_2_rear_squads[0]", wave_2_rear_squads[0], true)
                cw_8.give_up("wave_2_rear_squads[1]", wave_2_rear_squads[1], true)
                cw_9.give_up("wave_3_forward_squads[0]", wave_3_forward_squads[0], false)
                cw_10.give_up("wave_3_forward_squads[1]", wave_3_forward_squads[1], true)
                cw_11.give_up("wave_3_rear_squads[0]", wave_3_rear_squads[0], true)
                cw_12.give_up("wave_3_rear_squads[1]", wave_3_rear_squads[1], true)
                cw_13.give_up("wave_4_hobgoblin_squads[0]", wave_4_hobgoblin_squads[0], true)
                cw_14.give_up("wave_4_hobgoblin_squads[1]", wave_4_hobgoblin_squads[1], true)
                cw_15.give_up("wave_4_minotaur_squads[0]", wave_4_minotaur_squads[0], false)
                cw_16.give_up("wave_4_minotaur_squads[1]", wave_4_minotaur_squads[1], false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == wave_1_forward_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_1_forward_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_1_rear_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_1_rear_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_2_rear_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_2_rear_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_forward_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_rear_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_rear_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_4_hobgoblin_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_4_hobgoblin_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == boss_squad:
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
    if sq == sniper_squad:
        return cw_0.still_for()
    if sq == wave_1_forward_squads[0]:
        return cw_1.still_for()
    if sq == wave_1_forward_squads[1]:
        return cw_2.still_for()
    if sq == wave_1_rear_squads[0]:
        return cw_3.still_for()
    if sq == wave_1_rear_squads[1]:
        return cw_4.still_for()
    if sq == wave_2_forward_assault_squad:
        return cw_5.still_for()
    if sq == wave_2_forward_sniper_squad:
        return cw_6.still_for()
    if sq == wave_2_rear_squads[0]:
        return cw_7.still_for()
    if sq == wave_2_rear_squads[1]:
        return cw_8.still_for()
    if sq == wave_3_forward_squads[0]:
        return cw_9.still_for()
    if sq == wave_3_forward_squads[1]:
        return cw_10.still_for()
    if sq == wave_3_rear_squads[0]:
        return cw_11.still_for()
    if sq == wave_3_rear_squads[1]:
        return cw_12.still_for()
    if sq == wave_4_hobgoblin_squads[0]:
        return cw_13.still_for()
    if sq == wave_4_hobgoblin_squads[1]:
        return cw_14.still_for()
    if sq == wave_4_minotaur_squads[0]:
        return cw_15.still_for()
    if sq == wave_4_minotaur_squads[1]:
        return cw_16.still_for()
    if sq == boss_squad:
        return cw_17.still_for()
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

def close_door():
    door_a_device.set_device_position(0)

def open_door():
    door_a_device.set_device_position(1)

def begin_waves():
    sc_waves.wake()

# The squads in the order one run of the live capture shows them change; the placement and the wait between waves are ours, the order is capture.
script sc_waves():
    carry_mark(sniper_squad)
    sniper_squad.place()
    carry_mark(boss_squad)
    boss_squad.place()
    carry_mark(wave_1_forward_squads[0])
    wave_1_forward_squads[0].place()
    carry_mark(wave_1_forward_squads[1])
    wave_1_forward_squads[1].place()
    carry_mark(wave_1_rear_squads[0])
    wave_1_rear_squads[0].place()
    carry_mark(wave_1_rear_squads[1])
    wave_1_rear_squads[1].place()
    sleep_until(squads_dead([sniper_squad, wave_1_forward_squads[0], wave_1_forward_squads[1], wave_1_rear_squads[0], wave_1_rear_squads[1]], []))
    carry_mark(wave_2_forward_assault_squad)
    wave_2_forward_assault_squad.place()
    carry_mark(wave_2_forward_sniper_squad)
    wave_2_forward_sniper_squad.place()
    sleep_until_timeout(group_dead([wave_2_forward_assault_squad, wave_2_forward_sniper_squad]), 60)  # read from recordings of the original, one observation
    carry_mark(wave_2_rear_squads[0])
    wave_2_rear_squads[0].place()
    sleep_until(squads_dead([wave_2_forward_assault_squad, wave_2_forward_sniper_squad], []))
    carry_mark(wave_2_rear_squads[1])
    wave_2_rear_squads[1].place()
    sleep_until_timeout(squads_dead([], [wave_2_rear_squads]), 15)  # read from recordings of the original, one observation
    carry_mark(wave_3_forward_squads[0])
    wave_3_forward_squads[0].place()
    carry_mark(wave_3_forward_squads[1])
    wave_3_forward_squads[1].place()
    sleep_until(squads_dead([wave_2_rear_squads[0], wave_2_rear_squads[1]], []))
    sleep_until(squads_dead([wave_3_forward_squads[0], wave_3_forward_squads[1]], []))
    carry_mark(wave_3_rear_squads[0])
    wave_3_rear_squads[0].place()
    carry_mark(wave_3_rear_squads[1])
    wave_3_rear_squads[1].place()
    sleep_until(squads_dead([wave_3_rear_squads[0], wave_3_rear_squads[1]], []))
    wave_4_chase_trigger.reset()
    sleep_until(wave_4_chase_trigger.is_triggered())
    carry_mark(wave_4_hobgoblin_squads[0])
    wave_4_hobgoblin_squads[0].place()
    carry_mark(wave_4_hobgoblin_squads[1])
    wave_4_hobgoblin_squads[1].place()
    carry_mark(wave_4_minotaur_squads[0])
    wave_4_minotaur_squads[0].place()
    carry_mark(wave_4_minotaur_squads[1])
    wave_4_minotaur_squads[1].place()
    sleep_until(squads_dead([wave_4_hobgoblin_squads[0], wave_4_hobgoblin_squads[1], wave_4_minotaur_squads[0], wave_4_minotaur_squads[1]], []))
    waves_done = true

def waves_cleared():
    return waves_done

def boss_dead():
    return squads_dead([boss_squad], [])

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sniper_squad.area_entered()

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sniper_squad.area_passed()
