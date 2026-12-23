# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_pitbull\mission_pitbull\bundle_e45dbdc3.es
#
# The atrium: the bundle 0xe45dbdc3 (slice set 0; no name found for it). Written: its 16 squads
# (the surprise squad, the top, centre platform and door defence squads and the engineering
# squads, in the order of the names) and the two placements (pitbull_atrium_open_door_placement
# and pitbull_atrium_get_data_placement). The split into the phases' steps is inferred from the
# names (ours). Not written: the elevator door devices, the three screens, the alert trigger and
# the fallback and quarantine volumes, the two objectives.

@activity_bundle(0xe45dbdc3)
bool clear_done = false
bool waves_done = false
squad surprise_squad
squad top_inf01_squad
squad center_platform_inf01_squad
squad door_defence_inf01_squad
squad door_defence_anchor01_squad
squad engineering_front_ffc1_squad
squad engineering_front_heavy1_squad
squad engineering_lower_inf1_squad
squad engineering_lower_inf2_squad
squad engineering_anchor_squad
squad engineering_wave1_inf1_squad
squad engineering_wave1_inf2_squad
squad engineering_wave1_inf3_squad
squad engineering_wave2_inf1_squad
squad engineering_wave3_inf1_squad
squad engineering_wave3_inf2_squad
mission_pitbull_interact pitbull_atrium_open_door_placement
mission_pitbull_placement pitbull_atrium_get_data_placement
mission_pitbull_squadwait cw_0
mission_pitbull_squadwait cw_1
mission_pitbull_squadwait cw_2
mission_pitbull_squadwait cw_3
mission_pitbull_squadwait cw_4
mission_pitbull_squadwait cw_5
mission_pitbull_squadwait cw_6
mission_pitbull_squadwait cw_7
mission_pitbull_squadwait cw_8
mission_pitbull_squadwait cw_9
mission_pitbull_squadwait cw_10

def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_pitbull_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == engineering_front_ffc1_squad:
        cw_0.mark()
    if sq == engineering_front_heavy1_squad:
        cw_1.mark()
    if sq == engineering_lower_inf1_squad:
        cw_2.mark()
    if sq == engineering_lower_inf2_squad:
        cw_3.mark()
    if sq == engineering_anchor_squad:
        cw_4.mark()
    if sq == engineering_wave1_inf1_squad:
        cw_5.mark()
    if sq == engineering_wave1_inf2_squad:
        cw_6.mark()
    if sq == engineering_wave1_inf3_squad:
        cw_7.mark()
    if sq == engineering_wave2_inf1_squad:
        cw_8.mark()
    if sq == engineering_wave3_inf1_squad:
        cw_9.mark()
    if sq == engineering_wave3_inf2_squad:
        cw_10.mark()
    pass

def squad_gone(sq):
    if sq == engineering_front_ffc1_squad:
        return cw_0.gone(engineering_front_ffc1_squad, "engineering_front_ffc1_squad", false, "")
    if sq == engineering_front_heavy1_squad:
        return cw_1.gone(engineering_front_heavy1_squad, "engineering_front_heavy1_squad", false, "")
    if sq == engineering_lower_inf1_squad:
        return cw_2.gone(engineering_lower_inf1_squad, "engineering_lower_inf1_squad", false, "")
    if sq == engineering_lower_inf2_squad:
        return cw_3.gone(engineering_lower_inf2_squad, "engineering_lower_inf2_squad", false, "")
    if sq == engineering_anchor_squad:
        return cw_4.gone(engineering_anchor_squad, "engineering_anchor_squad", false, "")
    if sq == engineering_wave1_inf1_squad:
        return cw_5.gone(engineering_wave1_inf1_squad, "engineering_wave1_inf1_squad", false, "")
    if sq == engineering_wave1_inf2_squad:
        return cw_6.gone(engineering_wave1_inf2_squad, "engineering_wave1_inf2_squad", false, "")
    if sq == engineering_wave1_inf3_squad:
        return cw_7.gone(engineering_wave1_inf3_squad, "engineering_wave1_inf3_squad", false, "")
    if sq == engineering_wave2_inf1_squad:
        return cw_8.gone(engineering_wave2_inf1_squad, "engineering_wave2_inf1_squad", true, "in the last fight of this world, before its end")
    if sq == engineering_wave3_inf1_squad:
        return cw_9.gone(engineering_wave3_inf1_squad, "engineering_wave3_inf1_squad", true, "in the last fight of this world, before its end")
    if sq == engineering_wave3_inf2_squad:
        return cw_10.gone(engineering_wave3_inf2_squad, "engineering_wave3_inf2_squad", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(engineering_front_ffc1_squad, "engineering_front_ffc1_squad", false, "") or held
        held = cw_1.observe(engineering_front_heavy1_squad, "engineering_front_heavy1_squad", false, "") or held
        held = cw_2.observe(engineering_lower_inf1_squad, "engineering_lower_inf1_squad", false, "") or held
        held = cw_3.observe(engineering_lower_inf2_squad, "engineering_lower_inf2_squad", false, "") or held
        held = cw_4.observe(engineering_anchor_squad, "engineering_anchor_squad", false, "") or held
        held = cw_5.observe(engineering_wave1_inf1_squad, "engineering_wave1_inf1_squad", false, "") or held
        held = cw_6.observe(engineering_wave1_inf2_squad, "engineering_wave1_inf2_squad", false, "") or held
        held = cw_7.observe(engineering_wave1_inf3_squad, "engineering_wave1_inf3_squad", false, "") or held
        held = cw_8.observe(engineering_wave2_inf1_squad, "engineering_wave2_inf1_squad", true, "in the last fight of this world, before its end") or held
        held = cw_9.observe(engineering_wave3_inf1_squad, "engineering_wave3_inf1_squad", true, "in the last fight of this world, before its end") or held
        held = cw_10.observe(engineering_wave3_inf2_squad, "engineering_wave3_inf2_squad", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_pitbull: no squad report from the game yet in this world: waits hold")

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

def arm_console():
    pitbull_atrium_open_door_placement.arm()

def console_used():
    return pitbull_atrium_open_door_placement.used()

def disarm_console():
    pitbull_atrium_open_door_placement.disarm()

def begin_door():
    sc_door.wake()

script sc_door():
    place_squads([surprise_squad, top_inf01_squad], [])

def begin_platform():
    sc_platform.wake()

script sc_platform():
    place_squads([center_platform_inf01_squad, door_defence_inf01_squad, door_defence_anchor01_squad], [])

def arm_data():
    pitbull_atrium_get_data_placement.place()

def begin_clear():
    sc_clear.wake()

script sc_clear():
    place_squads([engineering_front_ffc1_squad, engineering_front_heavy1_squad], [])
    sleep_until(squads_dead([engineering_front_ffc1_squad, engineering_front_heavy1_squad], []))
    place_squads([engineering_lower_inf1_squad, engineering_lower_inf2_squad], [])
    sleep_until(squads_dead([engineering_lower_inf1_squad, engineering_lower_inf2_squad], []))
    place_squads([engineering_anchor_squad], [])
    sleep_until(squads_dead([engineering_anchor_squad], []))
    clear_done = true

def clear_cleared():
    return clear_done

def begin_waves():
    sc_waves.wake()

script sc_waves():
    place_squads([engineering_wave1_inf1_squad, engineering_wave1_inf2_squad, engineering_wave1_inf3_squad], [])
    sleep_until(squads_dead([engineering_wave1_inf1_squad, engineering_wave1_inf2_squad, engineering_wave1_inf3_squad], []))
    place_squads([engineering_wave2_inf1_squad], [])
    sleep_until(squads_dead([engineering_wave2_inf1_squad], []))
    place_squads([engineering_wave3_inf1_squad, engineering_wave3_inf2_squad], [])
    sleep_until(squads_dead([engineering_wave3_inf1_squad, engineering_wave3_inf2_squad], []))
    waves_done = true

def waves_cleared():
    return waves_done
