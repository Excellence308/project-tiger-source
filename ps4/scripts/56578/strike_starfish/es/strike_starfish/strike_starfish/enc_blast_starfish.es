# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_starfish\strike_starfish\enc_blast_starfish.es
#
# The blast furnace: the encounter of phase04, in the bundle enc_blast_starfish (slice set 0). The
# ground Fallen (left, right, middle, rear and door squads), two shank squads, the anti-cheese
# squad, the tank (squad sq_tank, member __tank) with its dropship and the turret dropship. Every
# squad also exists as an _althive variant (with three ogres, sq_ogre01 to 03): which a run gets
# is not in the rows, and the variants are not written. Authored from the row names; the order is
# ours, and so is which squad takes which task of the bundle's AI objectives (lair_orders.mjs).
# Not written: the eighty Hive objects, the bone traps, the tendril clouds, the turret prefabs
# (interact turret and seraph turret), the cheese-test monitor and volumes, the ammo drops and the
# squad groups (the rows list no children).

@activity_bundle("enc_blast_starfish")
bool blast_done = false
squad_member sq_tank__tank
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
objective obj_ground
squad sq_fallen_shanks01
squad sq_fallen_shanks02
squad sq_fallen_anticheese01
squad sq_dropship_turret
squad sq_dropship_tank
squad sq_tank
objective obj_tank
strike_starfish_squadwait cw_0
strike_starfish_squadwait cw_1
strike_starfish_squadwait cw_2
strike_starfish_squadwait cw_3
strike_starfish_squadwait cw_4
strike_starfish_squadwait cw_5
strike_starfish_squadwait cw_6
strike_starfish_squadwait cw_7
strike_starfish_squadwait cw_8
strike_starfish_squadwait cw_9
strike_starfish_squadwait cw_10
strike_starfish_squadwait cw_11
strike_starfish_squadwait cw_12
strike_starfish_squadwait cw_13
strike_starfish_squadwait cw_14
strike_starfish_squadwait cw_15
strike_starfish_squadwait cw_16

def arm_squad(sq):
    pass

# The wait on a squad (ours, see strike_starfish_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_fallen_left01:
        cw_0.mark()
    if sq == sq_fallen_left02:
        cw_1.mark()
    if sq == sq_fallen_right01:
        cw_2.mark()
    if sq == sq_fallen_right02:
        cw_3.mark()
    if sq == sq_fallen_mid01:
        cw_4.mark()
    if sq == sq_fallen_mid02:
        cw_5.mark()
    if sq == sq_fallen_mid03:
        cw_6.mark()
    if sq == sq_fallen_mid04:
        cw_7.mark()
    if sq == sq_fallen_mid05:
        cw_8.mark()
    if sq == sq_fallen_rear01:
        cw_9.mark()
    if sq == sq_fallen_door01:
        cw_10.mark()
    if sq == sq_fallen_shanks01:
        cw_11.mark()
    if sq == sq_fallen_shanks02:
        cw_12.mark()
    if sq == sq_fallen_anticheese01:
        cw_13.mark()
    if sq == sq_dropship_turret:
        cw_14.mark()
    if sq == sq_dropship_tank:
        cw_15.mark()
    if sq == sq_tank:
        cw_16.mark()
    pass

def squad_gone(sq):
    if sq == sq_fallen_left01:
        return cw_0.gone(sq_fallen_left01, "sq_fallen_left01", false, "")
    if sq == sq_fallen_left02:
        return cw_1.gone(sq_fallen_left02, "sq_fallen_left02", false, "")
    if sq == sq_fallen_right01:
        return cw_2.gone(sq_fallen_right01, "sq_fallen_right01", false, "")
    if sq == sq_fallen_right02:
        return cw_3.gone(sq_fallen_right02, "sq_fallen_right02", false, "")
    if sq == sq_fallen_mid01:
        return cw_4.gone(sq_fallen_mid01, "sq_fallen_mid01", false, "")
    if sq == sq_fallen_mid02:
        return cw_5.gone(sq_fallen_mid02, "sq_fallen_mid02", false, "")
    if sq == sq_fallen_mid03:
        return cw_6.gone(sq_fallen_mid03, "sq_fallen_mid03", false, "")
    if sq == sq_fallen_mid04:
        return cw_7.gone(sq_fallen_mid04, "sq_fallen_mid04", false, "")
    if sq == sq_fallen_mid05:
        return cw_8.gone(sq_fallen_mid05, "sq_fallen_mid05", false, "")
    if sq == sq_fallen_rear01:
        return cw_9.gone(sq_fallen_rear01, "sq_fallen_rear01", false, "")
    if sq == sq_fallen_door01:
        return cw_10.gone(sq_fallen_door01, "sq_fallen_door01", false, "")
    if sq == sq_fallen_shanks01:
        return cw_11.gone(sq_fallen_shanks01, "sq_fallen_shanks01", false, "")
    if sq == sq_fallen_shanks02:
        return cw_12.gone(sq_fallen_shanks02, "sq_fallen_shanks02", false, "")
    if sq == sq_fallen_anticheese01:
        return cw_13.gone(sq_fallen_anticheese01, "sq_fallen_anticheese01", false, "")
    if sq == sq_dropship_turret:
        return cw_14.skip("sq_dropship_turret")
    if sq == sq_dropship_tank:
        return cw_15.gone(sq_dropship_tank, "sq_dropship_tank", false, "")
    if sq == sq_tank:
        return cw_16.gone(sq_tank, "sq_tank", false, "")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_fallen_left01, "sq_fallen_left01", false, "") or held
        held = cw_1.observe(sq_fallen_left02, "sq_fallen_left02", false, "") or held
        held = cw_2.observe(sq_fallen_right01, "sq_fallen_right01", false, "") or held
        held = cw_3.observe(sq_fallen_right02, "sq_fallen_right02", false, "") or held
        held = cw_4.observe(sq_fallen_mid01, "sq_fallen_mid01", false, "") or held
        held = cw_5.observe(sq_fallen_mid02, "sq_fallen_mid02", false, "") or held
        held = cw_6.observe(sq_fallen_mid03, "sq_fallen_mid03", false, "") or held
        held = cw_7.observe(sq_fallen_mid04, "sq_fallen_mid04", false, "") or held
        held = cw_8.observe(sq_fallen_mid05, "sq_fallen_mid05", false, "") or held
        held = cw_9.observe(sq_fallen_rear01, "sq_fallen_rear01", false, "") or held
        held = cw_10.observe(sq_fallen_door01, "sq_fallen_door01", false, "") or held
        held = cw_11.observe(sq_fallen_shanks01, "sq_fallen_shanks01", false, "") or held
        held = cw_12.observe(sq_fallen_shanks02, "sq_fallen_shanks02", false, "") or held
        held = cw_13.observe(sq_fallen_anticheese01, "sq_fallen_anticheese01", false, "") or held
        held = cw_15.observe(sq_dropship_tank, "sq_dropship_tank", false, "") or held
        held = cw_16.observe(sq_tank, "sq_tank", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_starfish: no squad report from the game yet in this world: waits hold")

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

def begin_blast():
    sc_blast.wake()

script sc_blast():
    sq_fallen_left01.set_objective(obj_ground)
    sq_fallen_left01.set_task("left01")
    carry_mark(sq_fallen_left01)
    sq_fallen_left01.place()
    sq_fallen_left02.set_objective(obj_ground)
    sq_fallen_left02.set_task("left02")
    carry_mark(sq_fallen_left02)
    sq_fallen_left02.place()
    sq_fallen_right01.set_objective(obj_ground)
    sq_fallen_right01.set_task("right01")
    carry_mark(sq_fallen_right01)
    sq_fallen_right01.place()
    sq_fallen_right02.set_objective(obj_ground)
    sq_fallen_right02.set_task("right02")
    carry_mark(sq_fallen_right02)
    sq_fallen_right02.place()
    sq_fallen_mid01.set_objective(obj_ground)
    sq_fallen_mid01.set_task("0x87A968D3")
    carry_mark(sq_fallen_mid01)
    sq_fallen_mid01.place()
    sq_fallen_mid02.set_objective(obj_ground)
    sq_fallen_mid02.set_task("0xD140B329")
    carry_mark(sq_fallen_mid02)
    sq_fallen_mid02.place()
    sq_fallen_mid03.set_objective(obj_ground)
    sq_fallen_mid03.set_task("0x87A968D0")
    carry_mark(sq_fallen_mid03)
    sq_fallen_mid03.place()
    sq_fallen_mid04.set_objective(obj_ground)
    sq_fallen_mid04.set_task("0x344DBB10")
    carry_mark(sq_fallen_mid04)
    sq_fallen_mid04.place()
    sq_fallen_mid05.set_objective(obj_ground)
    sq_fallen_mid05.set_task("mid03")
    carry_mark(sq_fallen_mid05)
    sq_fallen_mid05.place()
    sq_fallen_rear01.set_objective(obj_ground)
    sq_fallen_rear01.set_task("0x87A968D5")
    carry_mark(sq_fallen_rear01)
    sq_fallen_rear01.place()
    sq_fallen_door01.set_objective(obj_ground)
    sq_fallen_door01.set_task("0xA422EB12")
    carry_mark(sq_fallen_door01)
    sq_fallen_door01.place()
    sleep_until(squads_dead([sq_fallen_left01, sq_fallen_left02, sq_fallen_right01, sq_fallen_right02, sq_fallen_mid01, sq_fallen_mid02, sq_fallen_mid03, sq_fallen_mid04, sq_fallen_mid05, sq_fallen_rear01, sq_fallen_door01], []))
    place_squads([sq_dropship_turret], [])
    sq_fallen_shanks01.set_objective(obj_ground)
    sq_fallen_shanks01.set_task("shanks01")
    carry_mark(sq_fallen_shanks01)
    sq_fallen_shanks01.place()
    sq_fallen_shanks02.set_objective(obj_ground)
    sq_fallen_shanks02.set_task("shanks02")
    carry_mark(sq_fallen_shanks02)
    sq_fallen_shanks02.place()
    sq_fallen_anticheese01.set_objective(obj_ground)
    sq_fallen_anticheese01.set_task("right02")
    carry_mark(sq_fallen_anticheese01)
    sq_fallen_anticheese01.place()
    sleep_until(squads_dead([sq_fallen_shanks01, sq_fallen_shanks02, sq_fallen_anticheese01, sq_dropship_turret], []))
    place_squads([sq_dropship_tank], [])
    sq_tank.set_objective(obj_tank)
    sq_tank.set_task("tank")
    carry_mark(sq_tank)
    sq_tank.place()
    wait_fall(sq_tank__tank)
    sleep_until(squads_dead([sq_dropship_tank, sq_tank], []))
    blast_done = true

def blast_cleared():
    return blast_done
