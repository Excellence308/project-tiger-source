# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_sightline\quest_sightline\bundle_41a7d88d.es
#
# Kings of Decay (266, 267, 544). The way is destinypedia's (Kings of Decay): Tsugoth in the
# Rocketyard, then the King's Watch command centre and the Echo of Oryx. Which rows belong to
# which step and the order of the waves are ours, inferred from the names and the slice
# membership. The command centre (slice set 32). The waves come one after the other, the Echo with
# the last (ours). Not written: its performance, shield and spawner, the reinforcement helpers,
# the effect object.

@activity_bundle(0x41a7d88d)
bool echo_done = false
static_array<squad, 4> wave_1_squads
static_array<squad, 9> wave_2_squads
squad wave_2_spawn_owner_squad
squad wave_2_turret_squad
static_array<squad, 8> wave_3_squads
squad wave_3_spawn_owner_squad
squad boss_squad
static_array<squad, 4> wave_4_squads
quest_sightline_squadwait cw_0
quest_sightline_squadwait cw_1
quest_sightline_squadwait cw_2
quest_sightline_squadwait cw_3
quest_sightline_squadwait cw_4
quest_sightline_squadwait cw_5
quest_sightline_squadwait cw_6
quest_sightline_squadwait cw_7
quest_sightline_squadwait cw_8
quest_sightline_squadwait cw_9
quest_sightline_squadwait cw_10
quest_sightline_squadwait cw_11
quest_sightline_squadwait cw_12
quest_sightline_squadwait cw_13
quest_sightline_squadwait cw_14
quest_sightline_squadwait cw_15
quest_sightline_squadwait cw_16
quest_sightline_squadwait cw_17
quest_sightline_squadwait cw_18
quest_sightline_squadwait cw_19
quest_sightline_squadwait cw_20
quest_sightline_squadwait cw_21
quest_sightline_squadwait cw_22

def arm_squad(sq):
    pass

# The wait on a squad (ours, see quest_sightline_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == wave_1_squads[0]:
        cw_0.mark()
    if sq == wave_1_squads[1]:
        cw_1.mark()
    if sq == wave_1_squads[2]:
        cw_2.mark()
    if sq == wave_1_squads[3]:
        cw_3.mark()
    if sq == wave_2_turret_squad:
        cw_4.mark()
    if sq == wave_2_squads[0]:
        cw_5.mark()
    if sq == wave_2_squads[1]:
        cw_6.mark()
    if sq == wave_2_squads[2]:
        cw_7.mark()
    if sq == wave_2_squads[3]:
        cw_8.mark()
    if sq == wave_2_squads[4]:
        cw_9.mark()
    if sq == wave_2_squads[5]:
        cw_10.mark()
    if sq == wave_2_squads[6]:
        cw_11.mark()
    if sq == wave_2_squads[7]:
        cw_12.mark()
    if sq == wave_2_squads[8]:
        cw_13.mark()
    if sq == wave_3_squads[0]:
        cw_14.mark()
    if sq == wave_3_squads[1]:
        cw_15.mark()
    if sq == wave_3_squads[2]:
        cw_16.mark()
    if sq == wave_3_squads[3]:
        cw_17.mark()
    if sq == wave_3_squads[4]:
        cw_18.mark()
    if sq == wave_3_squads[5]:
        cw_19.mark()
    if sq == wave_3_squads[6]:
        cw_20.mark()
    if sq == wave_3_squads[7]:
        cw_21.mark()
    if sq == boss_squad:
        cw_22.mark()
    pass

def squad_gone(sq):
    if sq == wave_1_squads[0]:
        return cw_0.gone(wave_1_squads[0], "wave_1_squads[0]", false, "")
    if sq == wave_1_squads[1]:
        return cw_1.gone(wave_1_squads[1], "wave_1_squads[1]", false, "")
    if sq == wave_1_squads[2]:
        return cw_2.gone(wave_1_squads[2], "wave_1_squads[2]", false, "")
    if sq == wave_1_squads[3]:
        return cw_3.gone(wave_1_squads[3], "wave_1_squads[3]", false, "")
    if sq == wave_2_turret_squad:
        return cw_4.gone(wave_2_turret_squad, "wave_2_turret_squad", false, "")
    if sq == wave_2_squads[0]:
        return cw_5.gone(wave_2_squads[0], "wave_2_squads[0]", false, "")
    if sq == wave_2_squads[1]:
        return cw_6.gone(wave_2_squads[1], "wave_2_squads[1]", false, "")
    if sq == wave_2_squads[2]:
        return cw_7.gone(wave_2_squads[2], "wave_2_squads[2]", false, "")
    if sq == wave_2_squads[3]:
        return cw_8.gone(wave_2_squads[3], "wave_2_squads[3]", false, "")
    if sq == wave_2_squads[4]:
        return cw_9.gone(wave_2_squads[4], "wave_2_squads[4]", false, "")
    if sq == wave_2_squads[5]:
        return cw_10.gone(wave_2_squads[5], "wave_2_squads[5]", false, "")
    if sq == wave_2_squads[6]:
        return cw_11.gone(wave_2_squads[6], "wave_2_squads[6]", false, "")
    if sq == wave_2_squads[7]:
        return cw_12.gone(wave_2_squads[7], "wave_2_squads[7]", false, "")
    if sq == wave_2_squads[8]:
        return cw_13.gone(wave_2_squads[8], "wave_2_squads[8]", false, "")
    if sq == wave_3_squads[0]:
        return cw_14.gone(wave_3_squads[0], "wave_3_squads[0]", true, "in the last fight of this world, before its end")
    if sq == wave_3_squads[1]:
        return cw_15.gone(wave_3_squads[1], "wave_3_squads[1]", true, "in the last fight of this world, before its end")
    if sq == wave_3_squads[2]:
        return cw_16.gone(wave_3_squads[2], "wave_3_squads[2]", true, "in the last fight of this world, before its end")
    if sq == wave_3_squads[3]:
        return cw_17.gone(wave_3_squads[3], "wave_3_squads[3]", true, "in the last fight of this world, before its end")
    if sq == wave_3_squads[4]:
        return cw_18.gone(wave_3_squads[4], "wave_3_squads[4]", true, "in the last fight of this world, before its end")
    if sq == wave_3_squads[5]:
        return cw_19.gone(wave_3_squads[5], "wave_3_squads[5]", true, "in the last fight of this world, before its end")
    if sq == wave_3_squads[6]:
        return cw_20.gone(wave_3_squads[6], "wave_3_squads[6]", true, "in the last fight of this world, before its end")
    if sq == wave_3_squads[7]:
        return cw_21.gone(wave_3_squads[7], "wave_3_squads[7]", true, "in the last fight of this world, before its end")
    if sq == boss_squad:
        return cw_22.gone(boss_squad, "boss_squad", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(wave_1_squads[0], "wave_1_squads[0]", false, "") or held
        held = cw_1.observe(wave_1_squads[1], "wave_1_squads[1]", false, "") or held
        held = cw_2.observe(wave_1_squads[2], "wave_1_squads[2]", false, "") or held
        held = cw_3.observe(wave_1_squads[3], "wave_1_squads[3]", false, "") or held
        held = cw_4.observe(wave_2_turret_squad, "wave_2_turret_squad", false, "") or held
        held = cw_5.observe(wave_2_squads[0], "wave_2_squads[0]", false, "") or held
        held = cw_6.observe(wave_2_squads[1], "wave_2_squads[1]", false, "") or held
        held = cw_7.observe(wave_2_squads[2], "wave_2_squads[2]", false, "") or held
        held = cw_8.observe(wave_2_squads[3], "wave_2_squads[3]", false, "") or held
        held = cw_9.observe(wave_2_squads[4], "wave_2_squads[4]", false, "") or held
        held = cw_10.observe(wave_2_squads[5], "wave_2_squads[5]", false, "") or held
        held = cw_11.observe(wave_2_squads[6], "wave_2_squads[6]", false, "") or held
        held = cw_12.observe(wave_2_squads[7], "wave_2_squads[7]", false, "") or held
        held = cw_13.observe(wave_2_squads[8], "wave_2_squads[8]", false, "") or held
        held = cw_14.observe(wave_3_squads[0], "wave_3_squads[0]", true, "in the last fight of this world, before its end") or held
        held = cw_15.observe(wave_3_squads[1], "wave_3_squads[1]", true, "in the last fight of this world, before its end") or held
        held = cw_16.observe(wave_3_squads[2], "wave_3_squads[2]", true, "in the last fight of this world, before its end") or held
        held = cw_17.observe(wave_3_squads[3], "wave_3_squads[3]", true, "in the last fight of this world, before its end") or held
        held = cw_18.observe(wave_3_squads[4], "wave_3_squads[4]", true, "in the last fight of this world, before its end") or held
        held = cw_19.observe(wave_3_squads[5], "wave_3_squads[5]", true, "in the last fight of this world, before its end") or held
        held = cw_20.observe(wave_3_squads[6], "wave_3_squads[6]", true, "in the last fight of this world, before its end") or held
        held = cw_21.observe(wave_3_squads[7], "wave_3_squads[7]", true, "in the last fight of this world, before its end") or held
        held = cw_22.observe(boss_squad, "boss_squad", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("quest_sightline: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending() or cw_21.pending():
            if idle_after([wave_1_squads[0], wave_1_squads[1], wave_1_squads[2], wave_1_squads[3], wave_2_turret_squad, wave_2_squads[0], wave_2_squads[1], wave_2_squads[2], wave_2_squads[3], wave_2_squads[4], wave_2_squads[5], wave_2_squads[6], wave_2_squads[7], wave_2_squads[8], wave_3_squads[0], wave_3_squads[1], wave_3_squads[2], wave_3_squads[3], wave_3_squads[4], wave_3_squads[5], wave_3_squads[6], wave_3_squads[7], boss_squad], []) > 0:
                cw_0.give_up("wave_1_squads[0]", wave_1_squads[0], false)
                cw_1.give_up("wave_1_squads[1]", wave_1_squads[1], false)
                cw_2.give_up("wave_1_squads[2]", wave_1_squads[2], false)
                cw_3.give_up("wave_1_squads[3]", wave_1_squads[3], false)
                cw_4.give_up("wave_2_turret_squad", wave_2_turret_squad, true)
                cw_5.give_up("wave_2_squads[0]", wave_2_squads[0], false)
                cw_6.give_up("wave_2_squads[1]", wave_2_squads[1], false)
                cw_7.give_up("wave_2_squads[2]", wave_2_squads[2], false)
                cw_8.give_up("wave_2_squads[3]", wave_2_squads[3], false)
                cw_9.give_up("wave_2_squads[4]", wave_2_squads[4], false)
                cw_10.give_up("wave_2_squads[5]", wave_2_squads[5], false)
                cw_11.give_up("wave_2_squads[6]", wave_2_squads[6], false)
                cw_12.give_up("wave_2_squads[7]", wave_2_squads[7], false)
                cw_13.give_up("wave_2_squads[8]", wave_2_squads[8], false)
                cw_14.give_up("wave_3_squads[0]", wave_3_squads[0], true)
                cw_15.give_up("wave_3_squads[1]", wave_3_squads[1], true)
                cw_16.give_up("wave_3_squads[2]", wave_3_squads[2], true)
                cw_17.give_up("wave_3_squads[3]", wave_3_squads[3], true)
                cw_18.give_up("wave_3_squads[4]", wave_3_squads[4], true)
                cw_19.give_up("wave_3_squads[5]", wave_3_squads[5], true)
                cw_20.give_up("wave_3_squads[6]", wave_3_squads[6], true)
                cw_21.give_up("wave_3_squads[7]", wave_3_squads[7], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == wave_2_turret_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_squads[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_squads[4]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_squads[5]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_squads[6]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_squads[7]:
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
    if sq == wave_1_squads[0]:
        return cw_0.still_for()
    if sq == wave_1_squads[1]:
        return cw_1.still_for()
    if sq == wave_1_squads[2]:
        return cw_2.still_for()
    if sq == wave_1_squads[3]:
        return cw_3.still_for()
    if sq == wave_2_turret_squad:
        return cw_4.still_for()
    if sq == wave_2_squads[0]:
        return cw_5.still_for()
    if sq == wave_2_squads[1]:
        return cw_6.still_for()
    if sq == wave_2_squads[2]:
        return cw_7.still_for()
    if sq == wave_2_squads[3]:
        return cw_8.still_for()
    if sq == wave_2_squads[4]:
        return cw_9.still_for()
    if sq == wave_2_squads[5]:
        return cw_10.still_for()
    if sq == wave_2_squads[6]:
        return cw_11.still_for()
    if sq == wave_2_squads[7]:
        return cw_12.still_for()
    if sq == wave_2_squads[8]:
        return cw_13.still_for()
    if sq == wave_3_squads[0]:
        return cw_14.still_for()
    if sq == wave_3_squads[1]:
        return cw_15.still_for()
    if sq == wave_3_squads[2]:
        return cw_16.still_for()
    if sq == wave_3_squads[3]:
        return cw_17.still_for()
    if sq == wave_3_squads[4]:
        return cw_18.still_for()
    if sq == wave_3_squads[5]:
        return cw_19.still_for()
    if sq == wave_3_squads[6]:
        return cw_20.still_for()
    if sq == wave_3_squads[7]:
        return cw_21.still_for()
    if sq == boss_squad:
        return cw_22.still_for()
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

def begin_echo():
    sc_echo.wake()

script sc_echo():
    place_squads([], [wave_1_squads])
    sleep_until(squads_dead([], [wave_1_squads]))
    place_squads([wave_2_spawn_owner_squad, wave_2_turret_squad], [wave_2_squads])
    sleep_until(squads_dead([wave_2_spawn_owner_squad, wave_2_turret_squad], [wave_2_squads]))
    place_squads([wave_3_spawn_owner_squad], [wave_3_squads])
    sleep_until(squads_dead([wave_3_spawn_owner_squad], [wave_3_squads]))
    place_squads([boss_squad], [wave_4_squads])
    sleep_until(squads_dead([boss_squad], []))
    echo_done = true

def echo_cleared():
    return echo_done
