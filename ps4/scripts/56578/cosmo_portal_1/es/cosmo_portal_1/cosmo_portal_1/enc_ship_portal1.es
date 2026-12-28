# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\cosmo_portal_1\cosmo_portal_1\enc_ship_portal1.es
#
# The Lair: the encounter of phase05 and phase06 (slice set 168). The guards (the four
# sq_bossbattle_fallen squads), Sepiks Prime (sq_bossbattle_boss01, member __servitor) and the
# Fallen that join the fight in three waves while it stands: reinforcements 1, reinforcements 2,
# then the drop squads and the sweeper, each with shanks. STAND-INS (ours): the waves come as the
# one before dies (no health thresholds), the drop squads are placed directly
# (sq_dropship_fallen01 and its paths are not written), and only the boss's death ends the fight;
# which squad takes which task of the bundle's AI objectives (tools/strike-gen/lair_orders.mjs).
# Not written: the boss's teleports, shields, invulnerability and soul effects, o_sepix_stim, the
# anti-cheese squads, the kill volumes, the squad groups and the firing areas.

@activity_bundle("enc_ship_portal1")
bool guards_done = false
bool boss_done = false
trigger_volume tv_arenaentry01
player_trigger pt_arenaentry01 bind(tv_arenaentry01)
squad_member sq_bossbattle_boss01__servitor
squad sq_bossbattle_fallen01
squad sq_bossbattle_fallen02
squad sq_bossbattle_fallen03
squad sq_bossbattle_fallen04
objective obj_ship_trash
squad sq_bossbattle_boss01
objective obj_bossbattle_fallen
squad sq_bossbattle_reinf01
squad sq_bossbattle_shanks01
squad sq_bossbattle_reinf02
squad sq_bossbattle_shanks02
squad sq_bossbattle_dropsquad01
squad sq_bossbattle_dropsquad02
squad sq_bossbattle_sweeper01
squad sq_bossbattle_shanks03
squad sq_bossbattle_shanks04
cosmo_portal_1_squadwait cw_0
cosmo_portal_1_squadwait cw_1
cosmo_portal_1_squadwait cw_2
cosmo_portal_1_squadwait cw_3
cosmo_portal_1_squadwait cw_4
cosmo_portal_1_squadwait cw_5
cosmo_portal_1_squadwait cw_6
cosmo_portal_1_squadwait cw_7
cosmo_portal_1_squadwait cw_8

def arm_squad(sq):
    pass

# The wait on a squad (ours, see cosmo_portal_1_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_bossbattle_fallen01:
        cw_0.mark()
    if sq == sq_bossbattle_fallen02:
        cw_1.mark()
    if sq == sq_bossbattle_fallen03:
        cw_2.mark()
    if sq == sq_bossbattle_fallen04:
        cw_3.mark()
    if sq == sq_bossbattle_boss01:
        cw_4.mark()
    if sq == sq_bossbattle_reinf01:
        cw_5.mark()
    if sq == sq_bossbattle_shanks01:
        cw_6.mark()
    if sq == sq_bossbattle_reinf02:
        cw_7.mark()
    if sq == sq_bossbattle_shanks02:
        cw_8.mark()
    pass

def squad_gone(sq):
    if sq == sq_bossbattle_fallen01:
        return cw_0.gone(sq_bossbattle_fallen01, "sq_bossbattle_fallen01", false, "")
    if sq == sq_bossbattle_fallen02:
        return cw_1.gone(sq_bossbattle_fallen02, "sq_bossbattle_fallen02", false, "")
    if sq == sq_bossbattle_fallen03:
        return cw_2.gone(sq_bossbattle_fallen03, "sq_bossbattle_fallen03", false, "")
    if sq == sq_bossbattle_fallen04:
        return cw_3.gone(sq_bossbattle_fallen04, "sq_bossbattle_fallen04", false, "")
    if sq == sq_bossbattle_boss01:
        return cw_4.gone(sq_bossbattle_boss01, "sq_bossbattle_boss01", true, "in the last fight of this world, before its end")
    if sq == sq_bossbattle_reinf01:
        return cw_5.gone(sq_bossbattle_reinf01, "sq_bossbattle_reinf01", false, "")
    if sq == sq_bossbattle_shanks01:
        return cw_6.gone(sq_bossbattle_shanks01, "sq_bossbattle_shanks01", false, "")
    if sq == sq_bossbattle_reinf02:
        return cw_7.gone(sq_bossbattle_reinf02, "sq_bossbattle_reinf02", false, "")
    if sq == sq_bossbattle_shanks02:
        return cw_8.gone(sq_bossbattle_shanks02, "sq_bossbattle_shanks02", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_bossbattle_fallen01, "sq_bossbattle_fallen01", false, "") or held
        held = cw_1.observe(sq_bossbattle_fallen02, "sq_bossbattle_fallen02", false, "") or held
        held = cw_2.observe(sq_bossbattle_fallen03, "sq_bossbattle_fallen03", false, "") or held
        held = cw_3.observe(sq_bossbattle_fallen04, "sq_bossbattle_fallen04", false, "") or held
        held = cw_4.observe(sq_bossbattle_boss01, "sq_bossbattle_boss01", true, "in the last fight of this world, before its end") or held
        held = cw_5.observe(sq_bossbattle_reinf01, "sq_bossbattle_reinf01", false, "") or held
        held = cw_6.observe(sq_bossbattle_shanks01, "sq_bossbattle_shanks01", false, "") or held
        held = cw_7.observe(sq_bossbattle_reinf02, "sq_bossbattle_reinf02", false, "") or held
        held = cw_8.observe(sq_bossbattle_shanks02, "sq_bossbattle_shanks02", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("cosmo_portal_1: no squad report from the game yet in this world: waits hold")
        if cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending():
            if idle_after([sq_bossbattle_fallen01, sq_bossbattle_fallen02, sq_bossbattle_fallen03, sq_bossbattle_fallen04, sq_bossbattle_boss01, sq_bossbattle_reinf01, sq_bossbattle_shanks01, sq_bossbattle_reinf02, sq_bossbattle_shanks02], []) > 0:
                cw_5.give_up("sq_bossbattle_reinf01", sq_bossbattle_reinf01, false)
                cw_6.give_up("sq_bossbattle_shanks01", sq_bossbattle_shanks01, true)
                cw_7.give_up("sq_bossbattle_reinf02", sq_bossbattle_reinf02, false)
                cw_8.give_up("sq_bossbattle_shanks02", sq_bossbattle_shanks02, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_bossbattle_boss01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_shanks01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bossbattle_shanks02:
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
    if sq == sq_bossbattle_fallen01:
        return cw_0.still_for()
    if sq == sq_bossbattle_fallen02:
        return cw_1.still_for()
    if sq == sq_bossbattle_fallen03:
        return cw_2.still_for()
    if sq == sq_bossbattle_fallen04:
        return cw_3.still_for()
    if sq == sq_bossbattle_boss01:
        return cw_4.still_for()
    if sq == sq_bossbattle_reinf01:
        return cw_5.still_for()
    if sq == sq_bossbattle_shanks01:
        return cw_6.still_for()
    if sq == sq_bossbattle_reinf02:
        return cw_7.still_for()
    if sq == sq_bossbattle_shanks02:
        return cw_8.still_for()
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

def fight_idle(squads, groups):
    if lone_up(squads, groups):
        return false
    after = idle_after(squads, groups)
    if after == 180:
        print("cosmo_portal_1: nothing changed in this fight for 180 s, going on")
    if after == 240:
        print("cosmo_portal_1: nothing changed in this fight for 240 s with one body left, going on")
    return after > 0

def squads_spent(squads, groups):
    if squads_dead(squads, groups):
        return true
    return fight_idle(squads, groups)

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

# armed at the phase's start, before the lines: a fast party may pass the volume during them
def arm_entry():
    pt_arenaentry01.reset()

def begin_guards():
    sc_guards.wake()

script sc_guards():
    sleep_until(pt_arenaentry01.is_triggered())
    sq_bossbattle_fallen01.set_objective(obj_ship_trash)
    sq_bossbattle_fallen01.set_task("0x160337B3")
    carry_mark(sq_bossbattle_fallen01)
    sq_bossbattle_fallen01.place()
    sq_bossbattle_fallen02.set_objective(obj_ship_trash)
    sq_bossbattle_fallen02.set_task("0x08B00B68")
    carry_mark(sq_bossbattle_fallen02)
    sq_bossbattle_fallen02.place()
    sq_bossbattle_fallen03.set_objective(obj_ship_trash)
    sq_bossbattle_fallen03.set_task("0x08B00B6B")
    carry_mark(sq_bossbattle_fallen03)
    sq_bossbattle_fallen03.place()
    sq_bossbattle_fallen04.set_objective(obj_ship_trash)
    sq_bossbattle_fallen04.set_task("0xEB1A8062")
    carry_mark(sq_bossbattle_fallen04)
    sq_bossbattle_fallen04.place()
    # the boss comes after these: no time limit of any kind (a tester's report, and the lab's run of 26 Dec: Sepiks placed with nobody there)
    sleep_until(squads_dead([sq_bossbattle_fallen01, sq_bossbattle_fallen02, sq_bossbattle_fallen03, sq_bossbattle_fallen04], []))
    guards_done = true

def guards_cleared():
    return guards_done

def begin_boss():
    sc_boss.wake()

script sc_boss():
    sq_bossbattle_boss01.set_objective(obj_bossbattle_fallen)
    sq_bossbattle_boss01.set_task("0x0898CE74")
    carry_mark(sq_bossbattle_boss01)
    sq_bossbattle_boss01.place()
    sc_adds.wake()
    wait_fall(sq_bossbattle_boss01__servitor)
    sleep_until(squads_dead([sq_bossbattle_boss01], []))
    # those who joined the fight fall with Sepiks (testers' accounts of the original)
    for sq in [sq_bossbattle_reinf01, sq_bossbattle_shanks01, sq_bossbattle_reinf02, sq_bossbattle_shanks02, sq_bossbattle_dropsquad01, sq_bossbattle_dropsquad02, sq_bossbattle_sweeper01, sq_bossbattle_shanks03, sq_bossbattle_shanks04]:
        sq.kill()
    boss_done = true

# no wave is placed once Sepiks is dead
script sc_adds():
    sq_bossbattle_reinf01.set_objective(obj_bossbattle_fallen)
    sq_bossbattle_reinf01.set_task("0x0898CE72")
    carry_mark(sq_bossbattle_reinf01)
    sq_bossbattle_reinf01.place()
    sq_bossbattle_shanks01.set_objective(obj_bossbattle_fallen)
    sq_bossbattle_shanks01.set_task("0x05CFCE11")
    carry_mark(sq_bossbattle_shanks01)
    sq_bossbattle_shanks01.place()
    sleep_until(boss_done or squads_spent([sq_bossbattle_reinf01, sq_bossbattle_shanks01], []))
    if not boss_done:
        sq_bossbattle_reinf02.set_objective(obj_bossbattle_fallen)
        sq_bossbattle_reinf02.set_task("0x0898CE73")
        carry_mark(sq_bossbattle_reinf02)
        sq_bossbattle_reinf02.place()
        sq_bossbattle_shanks02.set_objective(obj_bossbattle_fallen)
        sq_bossbattle_shanks02.set_task("0x05CFCE12")
        carry_mark(sq_bossbattle_shanks02)
        sq_bossbattle_shanks02.place()
        sleep_until(boss_done or squads_spent([sq_bossbattle_reinf02, sq_bossbattle_shanks02], []))
    if not boss_done:
        sq_bossbattle_dropsquad01.set_objective(obj_bossbattle_fallen)
        sq_bossbattle_dropsquad01.set_task("dropsquad01")
        sq_bossbattle_dropsquad01.place()
        sq_bossbattle_dropsquad02.set_objective(obj_bossbattle_fallen)
        sq_bossbattle_dropsquad02.set_task("dropsquad02")
        sq_bossbattle_dropsquad02.place()
        sq_bossbattle_sweeper01.set_objective(obj_bossbattle_fallen)
        sq_bossbattle_sweeper01.set_task("shanks02")
        sq_bossbattle_sweeper01.place()
        sq_bossbattle_shanks03.set_objective(obj_bossbattle_fallen)
        sq_bossbattle_shanks03.set_task("0xC2BCD7F6")
        sq_bossbattle_shanks03.place()
        sq_bossbattle_shanks04.set_objective(obj_bossbattle_fallen)
        sq_bossbattle_shanks04.set_task("0x6D774F02")
        sq_bossbattle_shanks04.place()

def boss_cleared():
    return boss_done
