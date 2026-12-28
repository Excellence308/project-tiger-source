# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\quest_catalyst\quest_catalyst\bundle_588daa41.es
#
# Entropy's Pinnacle (227, 228, 535). The way is destinypedia's (Entropy's Pinnacle): the juncture
# with its lift, the spire, the Echo of Oryx. Which rows belong to which step and the order of the
# waves are ours, inferred from the names and the slice membership. The juncture (slice set 96).
# The first three waves come as a player crosses their volumes, or once the wave before is dead
# (ours). Not written: the Taken effect object and the objective row.

@activity_bundle(0x588daa41)
bool waves_done = false
trigger_volume wave_1_trigger_volume
player_trigger wave_1_trigger bind(wave_1_trigger_volume)
trigger_volume wave_2_trigger_volume
player_trigger wave_2_trigger bind(wave_2_trigger_volume)
trigger_volume wave_3_trigger_volume
player_trigger wave_3_trigger bind(wave_3_trigger_volume)
squad wave_1_sniper_squad
squad wave_1_primary_squad
squad wave_2_primary_squad
static_array<squad, 1> wave_2_sniper_squads
static_array<squad, 4> wave_3_primary_squads
static_array<squad, 3> wave_3_secondary_squads
static_array<squad, 4> wave_4_primary_squads
squad wave_4_anchor_squad
device lift_device
quest_catalyst_squadwait cw_0
quest_catalyst_squadwait cw_1
quest_catalyst_squadwait cw_2
quest_catalyst_squadwait cw_3
quest_catalyst_squadwait cw_4
quest_catalyst_squadwait cw_5
quest_catalyst_squadwait cw_6
quest_catalyst_squadwait cw_7
quest_catalyst_squadwait cw_8
quest_catalyst_squadwait cw_9
quest_catalyst_squadwait cw_10
quest_catalyst_squadwait cw_11
quest_catalyst_squadwait cw_12
quest_catalyst_squadwait cw_13
quest_catalyst_squadwait cw_14
quest_catalyst_squadwait cw_15

# The wait on a squad (ours, see quest_catalyst_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == wave_1_sniper_squad:
        cw_0.mark()
    if sq == wave_1_primary_squad:
        cw_1.mark()
    if sq == wave_2_primary_squad:
        cw_2.mark()
    if sq == wave_2_sniper_squads[0]:
        cw_3.mark()
    if sq == wave_3_primary_squads[0]:
        cw_4.mark()
    if sq == wave_3_primary_squads[1]:
        cw_5.mark()
    if sq == wave_3_primary_squads[2]:
        cw_6.mark()
    if sq == wave_3_primary_squads[3]:
        cw_7.mark()
    if sq == wave_3_secondary_squads[0]:
        cw_8.mark()
    if sq == wave_3_secondary_squads[1]:
        cw_9.mark()
    if sq == wave_3_secondary_squads[2]:
        cw_10.mark()
    if sq == wave_4_anchor_squad:
        cw_11.mark()
    if sq == wave_4_primary_squads[0]:
        cw_12.mark()
    if sq == wave_4_primary_squads[1]:
        cw_13.mark()
    if sq == wave_4_primary_squads[2]:
        cw_14.mark()
    if sq == wave_4_primary_squads[3]:
        cw_15.mark()
    pass

def squad_gone(sq):
    if sq == wave_1_sniper_squad:
        return cw_0.gone(wave_1_sniper_squad, "wave_1_sniper_squad", false, "")
    if sq == wave_1_primary_squad:
        return cw_1.gone(wave_1_primary_squad, "wave_1_primary_squad", false, "")
    if sq == wave_2_primary_squad:
        return cw_2.gone(wave_2_primary_squad, "wave_2_primary_squad", false, "")
    if sq == wave_2_sniper_squads[0]:
        return cw_3.gone(wave_2_sniper_squads[0], "wave_2_sniper_squads[0]", false, "")
    if sq == wave_3_primary_squads[0]:
        return cw_4.gone(wave_3_primary_squads[0], "wave_3_primary_squads[0]", false, "")
    if sq == wave_3_primary_squads[1]:
        return cw_5.gone(wave_3_primary_squads[1], "wave_3_primary_squads[1]", false, "")
    if sq == wave_3_primary_squads[2]:
        return cw_6.gone(wave_3_primary_squads[2], "wave_3_primary_squads[2]", false, "")
    if sq == wave_3_primary_squads[3]:
        return cw_7.gone(wave_3_primary_squads[3], "wave_3_primary_squads[3]", false, "")
    if sq == wave_3_secondary_squads[0]:
        return cw_8.gone(wave_3_secondary_squads[0], "wave_3_secondary_squads[0]", false, "")
    if sq == wave_3_secondary_squads[1]:
        return cw_9.gone(wave_3_secondary_squads[1], "wave_3_secondary_squads[1]", false, "")
    if sq == wave_3_secondary_squads[2]:
        return cw_10.gone(wave_3_secondary_squads[2], "wave_3_secondary_squads[2]", false, "")
    if sq == wave_4_anchor_squad:
        return cw_11.gone(wave_4_anchor_squad, "wave_4_anchor_squad", false, "")
    if sq == wave_4_primary_squads[0]:
        return cw_12.gone(wave_4_primary_squads[0], "wave_4_primary_squads[0]", false, "")
    if sq == wave_4_primary_squads[1]:
        return cw_13.gone(wave_4_primary_squads[1], "wave_4_primary_squads[1]", false, "")
    if sq == wave_4_primary_squads[2]:
        return cw_14.gone(wave_4_primary_squads[2], "wave_4_primary_squads[2]", false, "")
    if sq == wave_4_primary_squads[3]:
        return cw_15.gone(wave_4_primary_squads[3], "wave_4_primary_squads[3]", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(wave_1_sniper_squad, "wave_1_sniper_squad", false, "") or held
        held = cw_1.observe(wave_1_primary_squad, "wave_1_primary_squad", false, "") or held
        held = cw_2.observe(wave_2_primary_squad, "wave_2_primary_squad", false, "") or held
        held = cw_3.observe(wave_2_sniper_squads[0], "wave_2_sniper_squads[0]", false, "") or held
        held = cw_4.observe(wave_3_primary_squads[0], "wave_3_primary_squads[0]", false, "") or held
        held = cw_5.observe(wave_3_primary_squads[1], "wave_3_primary_squads[1]", false, "") or held
        held = cw_6.observe(wave_3_primary_squads[2], "wave_3_primary_squads[2]", false, "") or held
        held = cw_7.observe(wave_3_primary_squads[3], "wave_3_primary_squads[3]", false, "") or held
        held = cw_8.observe(wave_3_secondary_squads[0], "wave_3_secondary_squads[0]", false, "") or held
        held = cw_9.observe(wave_3_secondary_squads[1], "wave_3_secondary_squads[1]", false, "") or held
        held = cw_10.observe(wave_3_secondary_squads[2], "wave_3_secondary_squads[2]", false, "") or held
        held = cw_11.observe(wave_4_anchor_squad, "wave_4_anchor_squad", false, "") or held
        held = cw_12.observe(wave_4_primary_squads[0], "wave_4_primary_squads[0]", false, "") or held
        held = cw_13.observe(wave_4_primary_squads[1], "wave_4_primary_squads[1]", false, "") or held
        held = cw_14.observe(wave_4_primary_squads[2], "wave_4_primary_squads[2]", false, "") or held
        held = cw_15.observe(wave_4_primary_squads[3], "wave_4_primary_squads[3]", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("quest_catalyst: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending():
            if idle_after([wave_1_sniper_squad, wave_1_primary_squad, wave_2_primary_squad, wave_2_sniper_squads[0], wave_3_primary_squads[0], wave_3_primary_squads[1], wave_3_primary_squads[2], wave_3_primary_squads[3], wave_3_secondary_squads[0], wave_3_secondary_squads[1], wave_3_secondary_squads[2], wave_4_anchor_squad, wave_4_primary_squads[0], wave_4_primary_squads[1], wave_4_primary_squads[2], wave_4_primary_squads[3]], []) > 0:
                cw_0.give_up("wave_1_sniper_squad", wave_1_sniper_squad, false)
                cw_1.give_up("wave_1_primary_squad", wave_1_primary_squad, false)
                cw_2.give_up("wave_2_primary_squad", wave_2_primary_squad, false)
                cw_3.give_up("wave_2_sniper_squads[0]", wave_2_sniper_squads[0], false)
                cw_4.give_up("wave_3_primary_squads[0]", wave_3_primary_squads[0], true)
                cw_5.give_up("wave_3_primary_squads[1]", wave_3_primary_squads[1], true)
                cw_6.give_up("wave_3_primary_squads[2]", wave_3_primary_squads[2], true)
                cw_7.give_up("wave_3_primary_squads[3]", wave_3_primary_squads[3], true)
                cw_8.give_up("wave_3_secondary_squads[0]", wave_3_secondary_squads[0], true)
                cw_9.give_up("wave_3_secondary_squads[1]", wave_3_secondary_squads[1], true)
                cw_10.give_up("wave_3_secondary_squads[2]", wave_3_secondary_squads[2], true)
                cw_11.give_up("wave_4_anchor_squad", wave_4_anchor_squad, true)
                cw_12.give_up("wave_4_primary_squads[0]", wave_4_primary_squads[0], true)
                cw_13.give_up("wave_4_primary_squads[1]", wave_4_primary_squads[1], true)
                cw_14.give_up("wave_4_primary_squads[2]", wave_4_primary_squads[2], true)
                cw_15.give_up("wave_4_primary_squads[3]", wave_4_primary_squads[3], true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == wave_3_primary_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_primary_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_primary_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_primary_squads[3]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_secondary_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_secondary_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_3_secondary_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_4_anchor_squad:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_4_primary_squads[0]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_4_primary_squads[1]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_4_primary_squads[2]:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == wave_4_primary_squads[3]:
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
    if sq == wave_1_sniper_squad:
        return cw_0.still_for()
    if sq == wave_1_primary_squad:
        return cw_1.still_for()
    if sq == wave_2_primary_squad:
        return cw_2.still_for()
    if sq == wave_2_sniper_squads[0]:
        return cw_3.still_for()
    if sq == wave_3_primary_squads[0]:
        return cw_4.still_for()
    if sq == wave_3_primary_squads[1]:
        return cw_5.still_for()
    if sq == wave_3_primary_squads[2]:
        return cw_6.still_for()
    if sq == wave_3_primary_squads[3]:
        return cw_7.still_for()
    if sq == wave_3_secondary_squads[0]:
        return cw_8.still_for()
    if sq == wave_3_secondary_squads[1]:
        return cw_9.still_for()
    if sq == wave_3_secondary_squads[2]:
        return cw_10.still_for()
    if sq == wave_4_anchor_squad:
        return cw_11.still_for()
    if sq == wave_4_primary_squads[0]:
        return cw_12.still_for()
    if sq == wave_4_primary_squads[1]:
        return cw_13.still_for()
    if sq == wave_4_primary_squads[2]:
        return cw_14.still_for()
    if sq == wave_4_primary_squads[3]:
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

def entered():
    return wave_1_trigger.is_triggered() or wave_2_trigger.is_triggered()

def begin_waves():
    sc_waves.wake()

script sc_waves():
    lift_device.set_device_position(0)
    wave_1_trigger.reset()
    wave_2_trigger.reset()
    sleep_until(wave_1_trigger.is_triggered() or wave_2_trigger.is_triggered())
    place_squads([wave_1_sniper_squad, wave_1_primary_squad], [])
    wave_3_trigger.reset()
    sleep_until(wave_2_trigger.is_triggered() or wave_3_trigger.is_triggered() or squads_dead([wave_1_sniper_squad, wave_1_primary_squad], []))
    place_squads([wave_2_primary_squad], [wave_2_sniper_squads])
    sleep_until(wave_3_trigger.is_triggered() or squads_dead([wave_2_primary_squad], []))
    place_squads([], [wave_3_primary_squads, wave_3_secondary_squads])
    sleep_until(squads_dead([wave_1_sniper_squad, wave_1_primary_squad, wave_2_primary_squad], [wave_2_sniper_squads, wave_3_primary_squads, wave_3_secondary_squads]))
    place_squads([wave_4_anchor_squad], [wave_4_primary_squads])
    sleep_until(squads_dead([wave_4_anchor_squad], [wave_4_primary_squads]))
    lift_device.set_device_position(1)
    waves_done = true

def waves_cleared():
    return waves_done
