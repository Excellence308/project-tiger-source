# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\cosmo_portal_1\cosmo_portal_1\enc_blast_portal1.es
#
# The blast yard: the encounter of phase04 (slice set 16). The Devil Walker (sq_tank) with the
# Fallen of the left, right, middle, rear and door squads and the two shank squads. STAND-INS
# (ours): the tank is placed directly (the dropship that carries it, sq_dropship_tank, and its
# flight paths are not written); all the Fallen are placed with it, and only the tank's death ends
# the fight. Not written: the anti-cheese squad, monitor and volume, the squad groups, the AI
# objectives and the firing areas.

@activity_bundle("enc_blast_portal1")
bool tank_done = false
squad sq_tank
squad sq_fallen_left01
squad sq_fallen_left02
squad sq_fallen_right01
squad sq_fallen_right02
squad sq_fallen_mid01
squad sq_fallen_mid02
squad sq_fallen_mid03
squad sq_fallen_mid04
squad sq_fallen_mid05
squad sq_fallen_rear01
squad sq_fallen_door01
squad sq_fallen_shanks01
squad sq_fallen_shanks02
cosmo_portal_1_squadwait cw_0

def arm_squad(sq):
    pass

# The wait on a squad (ours, see cosmo_portal_1_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_tank:
        cw_0.mark()
    pass

def squad_gone(sq):
    if sq == sq_tank:
        return cw_0.gone(sq_tank, "sq_tank", true, "a named boss with a kill step of its own")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_tank, "sq_tank", true, "a named boss with a kill step of its own") or held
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

def begin_tank():
    sc_tank.wake()

script sc_tank():
    place_squads([sq_tank, sq_fallen_left01, sq_fallen_left02, sq_fallen_right01, sq_fallen_right02, sq_fallen_mid01, sq_fallen_mid02, sq_fallen_mid03, sq_fallen_mid04, sq_fallen_mid05, sq_fallen_rear01, sq_fallen_door01, sq_fallen_shanks01, sq_fallen_shanks02], [])
    sleep_until(squads_dead([sq_tank], []))
    tank_done = true

def tank_cleared():
    return tank_done
