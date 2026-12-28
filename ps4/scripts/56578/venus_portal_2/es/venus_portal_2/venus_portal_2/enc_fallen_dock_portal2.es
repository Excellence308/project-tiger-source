# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_portal_2\venus_portal_2\enc_fallen_dock_portal2.es
#
# The dock: the encounter of phase_dock_objective01 and phase_dock_defend, in the
# bundle enc_fallen_dock_portal2 (slice set 48). Two Fallen squads, five Vex squads,
# three waves (a minotaur and goblins; goblins, hobgoblins and snipers; a hydra and
# harpies), a second tier (hobgoblins and a hydra), four cloud squads (each with a
# cloud member), the door terminal (pf_door_terminal) and the engagement monitor.
# Authored from the row names; the order is ours. Not written: the AI objective,
# the squad groups (the rows list no children), the engagement volume's use beyond
# starting the waves, the two kill volumes and the twenty props.

@activity_bundle("enc_fallen_dock_portal2")
venus_portal_2_door pf_door_terminal
bool clear_done = false
bool defend_done = false
squad sq_fallen01
squad sq_fallen02
squad sq_vex01
squad sq_vex02
squad sq_vex_top
squad sq_vex_snipers
trigger_volume tv_engagement
player_monitor pm_engagement bind(tv_engagement)
squad sq_wave01_minotaur
squad sq_wave01_goblins01
squad sq_wave01_goblins02
squad sq_cloud01
squad sq_cloud02
squad sq_wave02_goblins01
squad sq_wave02_goblins02
squad sq_wave02_hobgoblins
squad sq_wave02_snipers
squad sq_cloud03
squad sq_wave03_hydra
squad sq_wave03_harpies01
squad sq_wave03_harpies02
squad sq_cloud04
squad sq_tier2_hobgoblins
squad sq_tier2_hydra
venus_portal_2_squadwait cw_0
venus_portal_2_squadwait cw_1
venus_portal_2_squadwait cw_2
venus_portal_2_squadwait cw_3
venus_portal_2_squadwait cw_4
venus_portal_2_squadwait cw_5
venus_portal_2_squadwait cw_6
venus_portal_2_squadwait cw_7
venus_portal_2_squadwait cw_8
venus_portal_2_squadwait cw_9
venus_portal_2_squadwait cw_10
venus_portal_2_squadwait cw_11
venus_portal_2_squadwait cw_12
venus_portal_2_squadwait cw_13
venus_portal_2_squadwait cw_14
venus_portal_2_squadwait cw_15
venus_portal_2_squadwait cw_16
venus_portal_2_squadwait cw_17

# The wait on a squad (ours, see venus_portal_2_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
static_array<object, 15> candy_dynamic_objects
def carry_mark(sq):
    if sq == sq_fallen01:
        cw_0.mark()
    if sq == sq_fallen02:
        cw_1.mark()
    if sq == sq_vex01:
        cw_2.mark()
    if sq == sq_vex02:
        cw_3.mark()
    if sq == sq_vex_top:
        cw_4.mark()
    if sq == sq_vex_snipers:
        cw_5.mark()
    if sq == sq_wave01_minotaur:
        cw_6.mark()
    if sq == sq_wave01_goblins01:
        cw_7.mark()
    if sq == sq_wave01_goblins02:
        cw_8.mark()
    if sq == sq_wave02_goblins01:
        cw_9.mark()
    if sq == sq_wave02_goblins02:
        cw_10.mark()
    if sq == sq_wave02_hobgoblins:
        cw_11.mark()
    if sq == sq_wave02_snipers:
        cw_12.mark()
    if sq == sq_wave03_hydra:
        cw_13.mark()
    if sq == sq_wave03_harpies01:
        cw_14.mark()
    if sq == sq_wave03_harpies02:
        cw_15.mark()
    if sq == sq_tier2_hobgoblins:
        cw_16.mark()
    if sq == sq_tier2_hydra:
        cw_17.mark()
    pass

def squad_gone(sq):
    if sq == sq_fallen01:
        return cw_0.gone(sq_fallen01, "sq_fallen01", false, "")
    if sq == sq_fallen02:
        return cw_1.gone(sq_fallen02, "sq_fallen02", false, "")
    if sq == sq_vex01:
        return cw_2.gone(sq_vex01, "sq_vex01", false, "")
    if sq == sq_vex02:
        return cw_3.gone(sq_vex02, "sq_vex02", false, "")
    if sq == sq_vex_top:
        return cw_4.gone(sq_vex_top, "sq_vex_top", false, "")
    if sq == sq_vex_snipers:
        return cw_5.gone(sq_vex_snipers, "sq_vex_snipers", false, "")
    if sq == sq_wave01_minotaur:
        return cw_6.gone(sq_wave01_minotaur, "sq_wave01_minotaur", false, "")
    if sq == sq_wave01_goblins01:
        return cw_7.gone(sq_wave01_goblins01, "sq_wave01_goblins01", false, "")
    if sq == sq_wave01_goblins02:
        return cw_8.gone(sq_wave01_goblins02, "sq_wave01_goblins02", false, "")
    if sq == sq_wave02_goblins01:
        return cw_9.gone(sq_wave02_goblins01, "sq_wave02_goblins01", false, "")
    if sq == sq_wave02_goblins02:
        return cw_10.gone(sq_wave02_goblins02, "sq_wave02_goblins02", false, "")
    if sq == sq_wave02_hobgoblins:
        return cw_11.gone(sq_wave02_hobgoblins, "sq_wave02_hobgoblins", false, "")
    if sq == sq_wave02_snipers:
        return cw_12.gone(sq_wave02_snipers, "sq_wave02_snipers", false, "")
    if sq == sq_wave03_hydra:
        return cw_13.gone(sq_wave03_hydra, "sq_wave03_hydra", false, "")
    if sq == sq_wave03_harpies01:
        return cw_14.gone(sq_wave03_harpies01, "sq_wave03_harpies01", false, "")
    if sq == sq_wave03_harpies02:
        return cw_15.gone(sq_wave03_harpies02, "sq_wave03_harpies02", false, "")
    if sq == sq_tier2_hobgoblins:
        return cw_16.gone(sq_tier2_hobgoblins, "sq_tier2_hobgoblins", false, "")
    if sq == sq_tier2_hydra:
        return cw_17.gone(sq_tier2_hydra, "sq_tier2_hydra", false, "")
    return sq.alive_count() == 0

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_vex_top:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave01_minotaur:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave01_goblins01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave01_goblins02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave02_goblins01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave02_goblins02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave02_hobgoblins:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave03_hydra:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave03_harpies01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_wave03_harpies02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_tier2_hobgoblins:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_tier2_hydra:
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
    if sq == sq_fallen01:
        return cw_0.still_for()
    if sq == sq_fallen02:
        return cw_1.still_for()
    if sq == sq_vex01:
        return cw_2.still_for()
    if sq == sq_vex02:
        return cw_3.still_for()
    if sq == sq_vex_top:
        return cw_4.still_for()
    if sq == sq_vex_snipers:
        return cw_5.still_for()
    if sq == sq_wave01_minotaur:
        return cw_6.still_for()
    if sq == sq_wave01_goblins01:
        return cw_7.still_for()
    if sq == sq_wave01_goblins02:
        return cw_8.still_for()
    if sq == sq_wave02_goblins01:
        return cw_9.still_for()
    if sq == sq_wave02_goblins02:
        return cw_10.still_for()
    if sq == sq_wave02_hobgoblins:
        return cw_11.still_for()
    if sq == sq_wave02_snipers:
        return cw_12.still_for()
    if sq == sq_wave03_hydra:
        return cw_13.still_for()
    if sq == sq_wave03_harpies01:
        return cw_14.still_for()
    if sq == sq_wave03_harpies02:
        return cw_15.still_for()
    if sq == sq_tier2_hobgoblins:
        return cw_16.still_for()
    if sq == sq_tier2_hydra:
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

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_fallen01, "sq_fallen01", false, "") or held
        held = cw_1.observe(sq_fallen02, "sq_fallen02", false, "") or held
        held = cw_2.observe(sq_vex01, "sq_vex01", false, "") or held
        held = cw_3.observe(sq_vex02, "sq_vex02", false, "") or held
        held = cw_4.observe(sq_vex_top, "sq_vex_top", false, "") or held
        held = cw_5.observe(sq_vex_snipers, "sq_vex_snipers", false, "") or held
        held = cw_6.observe(sq_wave01_minotaur, "sq_wave01_minotaur", false, "") or held
        held = cw_7.observe(sq_wave01_goblins01, "sq_wave01_goblins01", false, "") or held
        held = cw_8.observe(sq_wave01_goblins02, "sq_wave01_goblins02", false, "") or held
        held = cw_9.observe(sq_wave02_goblins01, "sq_wave02_goblins01", false, "") or held
        held = cw_10.observe(sq_wave02_goblins02, "sq_wave02_goblins02", false, "") or held
        held = cw_11.observe(sq_wave02_hobgoblins, "sq_wave02_hobgoblins", false, "") or held
        held = cw_12.observe(sq_wave02_snipers, "sq_wave02_snipers", false, "") or held
        held = cw_13.observe(sq_wave03_hydra, "sq_wave03_hydra", false, "") or held
        held = cw_14.observe(sq_wave03_harpies01, "sq_wave03_harpies01", false, "") or held
        held = cw_15.observe(sq_wave03_harpies02, "sq_wave03_harpies02", false, "") or held
        held = cw_16.observe(sq_tier2_hobgoblins, "sq_tier2_hobgoblins", false, "") or held
        held = cw_17.observe(sq_tier2_hydra, "sq_tier2_hydra", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("venus_portal_2: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending():
            if idle_after([sq_fallen01, sq_fallen02, sq_vex01, sq_vex02, sq_vex_top, sq_vex_snipers, sq_wave01_minotaur, sq_wave01_goblins01, sq_wave01_goblins02, sq_wave02_goblins01, sq_wave02_goblins02, sq_wave02_hobgoblins, sq_wave02_snipers, sq_wave03_hydra, sq_wave03_harpies01, sq_wave03_harpies02, sq_tier2_hobgoblins, sq_tier2_hydra], []) > 0:
                cw_0.give_up("sq_fallen01", sq_fallen01, false)
                cw_1.give_up("sq_fallen02", sq_fallen02, false)
                cw_2.give_up("sq_vex01", sq_vex01, false)
                cw_3.give_up("sq_vex02", sq_vex02, false)
                cw_4.give_up("sq_vex_top", sq_vex_top, true)
                cw_5.give_up("sq_vex_snipers", sq_vex_snipers, false)
                cw_6.give_up("sq_wave01_minotaur", sq_wave01_minotaur, true)
                cw_7.give_up("sq_wave01_goblins01", sq_wave01_goblins01, true)
                cw_8.give_up("sq_wave01_goblins02", sq_wave01_goblins02, true)
                cw_9.give_up("sq_wave02_goblins01", sq_wave02_goblins01, true)
                cw_10.give_up("sq_wave02_goblins02", sq_wave02_goblins02, true)
                cw_11.give_up("sq_wave02_hobgoblins", sq_wave02_hobgoblins, true)
                cw_12.give_up("sq_wave02_snipers", sq_wave02_snipers, false)
                cw_13.give_up("sq_wave03_hydra", sq_wave03_hydra, true)
                cw_14.give_up("sq_wave03_harpies01", sq_wave03_harpies01, true)
                cw_15.give_up("sq_wave03_harpies02", sq_wave03_harpies02, true)
                cw_16.give_up("sq_tier2_hobgoblins", sq_tier2_hobgoblins, true)
                cw_17.give_up("sq_tier2_hydra", sq_tier2_hydra, true)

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

def begin_clear():
    sc_clear.wake()

script sc_clear():
    place_group([sq_fallen01, sq_fallen02])
    place_group([sq_vex01, sq_vex02])
    place_group([sq_vex_top, sq_vex_snipers])
    sleep_until(group_dead([sq_fallen01, sq_fallen02]))
    sleep_until(group_dead([sq_vex01, sq_vex02]))
    sleep_until(group_dead([sq_vex_top, sq_vex_snipers]))
    clear_done = true

def clear_cleared():
    return clear_done

def arm_terminal():
    pf_door_terminal.arm()

def terminal_used():
    return pf_door_terminal.used()

# the terminal's scan lasts the defence: one run of the live capture has it at 0.4 from the use and at 1 when the defence is over
def terminal_scan():
    pf_door_terminal._object.set_device_position(0.4)

def terminal_scanned():
    pf_door_terminal._object.set_device_position(1)

def begin_defend():
    sc_defend.wake()

# The party engages (the monitor), then the three waves and the second tier, each
# with a cloud squad between them.
script sc_defend():
    sleep_until(pm_engagement.test_any_inside())
    place_group([sq_wave01_minotaur, sq_wave01_goblins01, sq_wave01_goblins02])
    place_group([sq_cloud01, sq_cloud02])
    sleep_until(group_dead([sq_wave01_minotaur, sq_wave01_goblins01, sq_wave01_goblins02]))
    fight([sq_wave02_goblins01, sq_wave02_goblins02, sq_wave02_hobgoblins, sq_wave02_snipers])
    place_group([sq_cloud03])  # ours: a transport squad is placed, not waited on (it may never die or be reported; same rule as carry.mjs transportTest)
    fight([sq_wave03_hydra, sq_wave03_harpies01, sq_wave03_harpies02])
    fight([sq_tier2_hobgoblins, sq_tier2_hydra])
    defend_done = true

def defend_cleared():
    return defend_done

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_fallen01.area_entered()

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    candy_dynamic_objects[0].create()
    candy_dynamic_objects[10].create()
    candy_dynamic_objects[11].create()
    candy_dynamic_objects[12].create()
    candy_dynamic_objects[13].create()
    candy_dynamic_objects[14].create()
    candy_dynamic_objects[1].create()
    candy_dynamic_objects[2].create()
    candy_dynamic_objects[3].create()
    candy_dynamic_objects[4].create()
    candy_dynamic_objects[5].create()
    candy_dynamic_objects[6].create()
    candy_dynamic_objects[7].create()
    candy_dynamic_objects[8].create()
    candy_dynamic_objects[9].create()

@startup()
script sc_area():
    make_area()
