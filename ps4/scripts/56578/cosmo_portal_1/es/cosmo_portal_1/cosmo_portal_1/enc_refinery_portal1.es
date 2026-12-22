# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\cosmo_portal_1\cosmo_portal_1\enc_refinery_portal1.es
#
# The refinery: the encounter of phase01 to phase03 (slice set 152). The trash squads, the Fallen
# and Hive playfight, the laser grid and the waves of the hack: the five fallen01 squads, then the
# five fallen02, then the four Hive squads, then the three fallen03 with the five suppressor
# squads. STAND-INS (ours): which squads make which wave and their order (read from their names);
# the grid is o_laserweb01 to 03 and the Ghost's scan cage, raised in phase01 and deleted when the
# waves are dead. Not written: the laser web's pushers, nut blocks and behaviour objects, the
# placement array, the squad groups, the AI objectives and the firing areas.

@activity_bundle("enc_refinery_portal1")
bool hack_done = false
object o_laserweb01
object o_laserweb02
object o_laserweb03
object o_ghost_scan_cage_orb
object o_ghost_scan_cage_cyln
squad sq_trash01_hive01
squad sq_trash01_hive02
squad sq_trash01_hive03
squad sq_trash01_fallen01
squad sq_playfight_fallen01
squad sq_playfight_fallen02
squad sq_playfight_hive01
squad sq_playfight_hive02
squad sq_trash02_fallen01
squad sq_trash02_fallen02
squad sq_trash02_fallen03
squad sq_objective_fallen01a
squad sq_objective_fallen01b
squad sq_objective_fallen01c
squad sq_objective_fallen01d
squad sq_objective_fallen01e
squad sq_objective_fallen02a
squad sq_objective_fallen02b
squad sq_objective_fallen02c
squad sq_objective_fallen02d
squad sq_objective_fallen02e
squad sq_objective_hive01
squad sq_objective_hive02
squad sq_objective_hive03
squad sq_objective_hive04
squad sq_objective_fallen03a
squad sq_objective_fallen03b
squad sq_objective_fallen03c
squad sq_objective_suppressors01
squad sq_objective_suppressors02
squad sq_objective_suppressors03
squad sq_objective_suppressors04
squad sq_objective_suppressors05
cosmo_portal_1_squadwait cw_0
cosmo_portal_1_squadwait cw_1
cosmo_portal_1_squadwait cw_2
cosmo_portal_1_squadwait cw_3
cosmo_portal_1_squadwait cw_4
cosmo_portal_1_squadwait cw_5
cosmo_portal_1_squadwait cw_6
cosmo_portal_1_squadwait cw_7
cosmo_portal_1_squadwait cw_8
cosmo_portal_1_squadwait cw_9
cosmo_portal_1_squadwait cw_10
cosmo_portal_1_squadwait cw_11
cosmo_portal_1_squadwait cw_12
cosmo_portal_1_squadwait cw_13
cosmo_portal_1_squadwait cw_14
cosmo_portal_1_squadwait cw_15
cosmo_portal_1_squadwait cw_16
cosmo_portal_1_squadwait cw_17
cosmo_portal_1_squadwait cw_18
cosmo_portal_1_squadwait cw_19
cosmo_portal_1_squadwait cw_20
cosmo_portal_1_squadwait cw_21

def arm_squad(sq):
    pass

# The wait on a squad (ours, see cosmo_portal_1_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_objective_fallen01a:
        cw_0.mark()
    if sq == sq_objective_fallen01b:
        cw_1.mark()
    if sq == sq_objective_fallen01c:
        cw_2.mark()
    if sq == sq_objective_fallen01d:
        cw_3.mark()
    if sq == sq_objective_fallen01e:
        cw_4.mark()
    if sq == sq_objective_fallen02a:
        cw_5.mark()
    if sq == sq_objective_fallen02b:
        cw_6.mark()
    if sq == sq_objective_fallen02c:
        cw_7.mark()
    if sq == sq_objective_fallen02d:
        cw_8.mark()
    if sq == sq_objective_fallen02e:
        cw_9.mark()
    if sq == sq_objective_hive01:
        cw_10.mark()
    if sq == sq_objective_hive02:
        cw_11.mark()
    if sq == sq_objective_hive03:
        cw_12.mark()
    if sq == sq_objective_hive04:
        cw_13.mark()
    if sq == sq_objective_fallen03a:
        cw_14.mark()
    if sq == sq_objective_fallen03b:
        cw_15.mark()
    if sq == sq_objective_fallen03c:
        cw_16.mark()
    if sq == sq_objective_suppressors01:
        cw_17.mark()
    if sq == sq_objective_suppressors02:
        cw_18.mark()
    if sq == sq_objective_suppressors03:
        cw_19.mark()
    if sq == sq_objective_suppressors04:
        cw_20.mark()
    if sq == sq_objective_suppressors05:
        cw_21.mark()
    pass

def squad_gone(sq):
    if sq == sq_objective_fallen01a:
        return cw_0.gone(sq_objective_fallen01a, "sq_objective_fallen01a", false, "")
    if sq == sq_objective_fallen01b:
        return cw_1.gone(sq_objective_fallen01b, "sq_objective_fallen01b", false, "")
    if sq == sq_objective_fallen01c:
        return cw_2.gone(sq_objective_fallen01c, "sq_objective_fallen01c", false, "")
    if sq == sq_objective_fallen01d:
        return cw_3.gone(sq_objective_fallen01d, "sq_objective_fallen01d", false, "")
    if sq == sq_objective_fallen01e:
        return cw_4.gone(sq_objective_fallen01e, "sq_objective_fallen01e", false, "")
    if sq == sq_objective_fallen02a:
        return cw_5.gone(sq_objective_fallen02a, "sq_objective_fallen02a", false, "")
    if sq == sq_objective_fallen02b:
        return cw_6.gone(sq_objective_fallen02b, "sq_objective_fallen02b", false, "")
    if sq == sq_objective_fallen02c:
        return cw_7.gone(sq_objective_fallen02c, "sq_objective_fallen02c", false, "")
    if sq == sq_objective_fallen02d:
        return cw_8.gone(sq_objective_fallen02d, "sq_objective_fallen02d", false, "")
    if sq == sq_objective_fallen02e:
        return cw_9.gone(sq_objective_fallen02e, "sq_objective_fallen02e", false, "")
    if sq == sq_objective_hive01:
        return cw_10.gone(sq_objective_hive01, "sq_objective_hive01", false, "")
    if sq == sq_objective_hive02:
        return cw_11.gone(sq_objective_hive02, "sq_objective_hive02", false, "")
    if sq == sq_objective_hive03:
        return cw_12.gone(sq_objective_hive03, "sq_objective_hive03", false, "")
    if sq == sq_objective_hive04:
        return cw_13.gone(sq_objective_hive04, "sq_objective_hive04", false, "")
    if sq == sq_objective_fallen03a:
        return cw_14.gone(sq_objective_fallen03a, "sq_objective_fallen03a", false, "")
    if sq == sq_objective_fallen03b:
        return cw_15.gone(sq_objective_fallen03b, "sq_objective_fallen03b", false, "")
    if sq == sq_objective_fallen03c:
        return cw_16.gone(sq_objective_fallen03c, "sq_objective_fallen03c", false, "")
    if sq == sq_objective_suppressors01:
        return cw_17.gone(sq_objective_suppressors01, "sq_objective_suppressors01", false, "")
    if sq == sq_objective_suppressors02:
        return cw_18.gone(sq_objective_suppressors02, "sq_objective_suppressors02", false, "")
    if sq == sq_objective_suppressors03:
        return cw_19.gone(sq_objective_suppressors03, "sq_objective_suppressors03", false, "")
    if sq == sq_objective_suppressors04:
        return cw_20.gone(sq_objective_suppressors04, "sq_objective_suppressors04", false, "")
    if sq == sq_objective_suppressors05:
        return cw_21.gone(sq_objective_suppressors05, "sq_objective_suppressors05", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_objective_fallen01a, "sq_objective_fallen01a", false, "") or held
        held = cw_1.observe(sq_objective_fallen01b, "sq_objective_fallen01b", false, "") or held
        held = cw_2.observe(sq_objective_fallen01c, "sq_objective_fallen01c", false, "") or held
        held = cw_3.observe(sq_objective_fallen01d, "sq_objective_fallen01d", false, "") or held
        held = cw_4.observe(sq_objective_fallen01e, "sq_objective_fallen01e", false, "") or held
        held = cw_5.observe(sq_objective_fallen02a, "sq_objective_fallen02a", false, "") or held
        held = cw_6.observe(sq_objective_fallen02b, "sq_objective_fallen02b", false, "") or held
        held = cw_7.observe(sq_objective_fallen02c, "sq_objective_fallen02c", false, "") or held
        held = cw_8.observe(sq_objective_fallen02d, "sq_objective_fallen02d", false, "") or held
        held = cw_9.observe(sq_objective_fallen02e, "sq_objective_fallen02e", false, "") or held
        held = cw_10.observe(sq_objective_hive01, "sq_objective_hive01", false, "") or held
        held = cw_11.observe(sq_objective_hive02, "sq_objective_hive02", false, "") or held
        held = cw_12.observe(sq_objective_hive03, "sq_objective_hive03", false, "") or held
        held = cw_13.observe(sq_objective_hive04, "sq_objective_hive04", false, "") or held
        held = cw_14.observe(sq_objective_fallen03a, "sq_objective_fallen03a", false, "") or held
        held = cw_15.observe(sq_objective_fallen03b, "sq_objective_fallen03b", false, "") or held
        held = cw_16.observe(sq_objective_fallen03c, "sq_objective_fallen03c", false, "") or held
        held = cw_17.observe(sq_objective_suppressors01, "sq_objective_suppressors01", false, "") or held
        held = cw_18.observe(sq_objective_suppressors02, "sq_objective_suppressors02", false, "") or held
        held = cw_19.observe(sq_objective_suppressors03, "sq_objective_suppressors03", false, "") or held
        held = cw_20.observe(sq_objective_suppressors04, "sq_objective_suppressors04", false, "") or held
        held = cw_21.observe(sq_objective_suppressors05, "sq_objective_suppressors05", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("cosmo_portal_1: no squad report from the game yet in this world: waits hold")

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

int waves = 0

def raise_grid():
    o_laserweb01.create()
    o_laserweb02.create()
    o_laserweb03.create()

def place_trash():
    place_squads([sq_trash01_hive01, sq_trash01_hive02, sq_trash01_hive03, sq_trash01_fallen01], [])

def place_playfight():
    place_squads([sq_playfight_fallen01, sq_playfight_fallen02, sq_playfight_hive01, sq_playfight_hive02], [])

def place_exit_trash():
    place_squads([sq_trash02_fallen01, sq_trash02_fallen02, sq_trash02_fallen03], [])

def begin_waves():
    o_ghost_scan_cage_orb.create()
    o_ghost_scan_cage_cyln.create()
    sc_waves.wake()

script sc_waves():
    fight([sq_objective_fallen01a, sq_objective_fallen01b, sq_objective_fallen01c, sq_objective_fallen01d, sq_objective_fallen01e], [])
    waves = 1
    fight([sq_objective_fallen02a, sq_objective_fallen02b, sq_objective_fallen02c, sq_objective_fallen02d, sq_objective_fallen02e], [])
    waves = 2
    fight([sq_objective_hive01, sq_objective_hive02, sq_objective_hive03, sq_objective_hive04], [])
    waves = 3
    fight([sq_objective_fallen03a, sq_objective_fallen03b, sq_objective_fallen03c, sq_objective_suppressors01, sq_objective_suppressors02, sq_objective_suppressors03, sq_objective_suppressors04, sq_objective_suppressors05], [])
    hack_done = true

def wave_count():
    return waves

def waves_cleared():
    return hack_done

def drop_grid():
    o_laserweb01.delete_object()
    o_laserweb02.delete_object()
    o_laserweb03.delete_object()
    o_ghost_scan_cage_orb.delete_object()
    o_ghost_scan_cage_cyln.delete_object()
