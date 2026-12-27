# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_cosmo_m6_rasputin\act_cosmo_m6_rasputin\enc_rasputin_m6.es
#
# The boss: the bundle enc_rasputin_m6 (slice set 136). Written, in the order one recording of the
# original has it: Omnigul (sq_omnigul) with the first thrall; she leaves; she comes back higher
# up (sq_omnigul_watch) in the filter of_omnigul_invulnerable with the hop-on ho_invulnerable on;
# two waves of minions; the Ultra Ogre (sq_boss) with sq_ogre_minions_r0 to r6; his death ends the
# fight, and she and what is left go. Ours: she leaves at half health (0.5) or 12 s after her
# placement, the pauses between the steps (rounded from that one recording), the filter being set
# before she is placed (the recording has it about 5 s after), the next wave coming after 180 s at
# most if one cannot be finished, the tasks (name match) and what is killed at the end. No clock
# ends the fight. Not written: the squads the recording does not place (sq_minions_init_thrall_3
# and _5, the waves' wizard0, 1 and 5 and their a0, a1, a5 sets, sq_ogre_minions_l0 to l6, the
# enforcers sq_rasputin_enforcer01 and 02), the spawn objects, the laugh and announce sequences
# and the vestige prefab.

@activity_bundle("enc_rasputin_m6")
bool boss_done = false
squad_member sq_omnigul__wizard
object_filter of_omnigul_invulnerable
hop_on ho_invulnerable
squad sq_omnigul
objective obj_rasputin_m6
squad sq_minions_init_thrall
squad sq_minions_init_thrall_1
squad sq_minions_init_thrall_2
squad sq_minions_init_thrall_4
squad sq_omnigul_watch
squad sq_minions_wizard3
squad sq_minions_a3
squad sq_minions_b3
squad sq_minions_c3
squad sq_minions_d3
squad sq_minions_a3_1
squad sq_minions_c3_1
squad sq_minions_wizard2
squad sq_minions_wizard4
squad sq_minions_a2
squad sq_minions_a4
squad sq_minions_b2
squad sq_minions_b4
squad sq_minions_c2
squad sq_minions_c4
squad sq_minions_d2
squad sq_minions_d4
squad sq_minions_a2_1
squad sq_minions_a4_1
squad sq_minions_c2_1
squad sq_minions_c4_1
squad sq_boss
objective obj_rasputin_ogre
squad sq_ogre_minions_r0
squad sq_ogre_minions_r1
squad sq_ogre_minions_r2
squad sq_ogre_minions_r3
squad sq_ogre_minions_r4
squad sq_ogre_minions_r5
squad sq_ogre_minions_r6
object o_door_minions02
object o_door_minions01
act_cosmo_m6_rasputin_squadwait cw_0
act_cosmo_m6_rasputin_squadwait cw_1
act_cosmo_m6_rasputin_squadwait cw_2
act_cosmo_m6_rasputin_squadwait cw_3
act_cosmo_m6_rasputin_squadwait cw_4
act_cosmo_m6_rasputin_squadwait cw_5
act_cosmo_m6_rasputin_squadwait cw_6
act_cosmo_m6_rasputin_squadwait cw_7
act_cosmo_m6_rasputin_squadwait cw_8
act_cosmo_m6_rasputin_squadwait cw_9
act_cosmo_m6_rasputin_squadwait cw_10
act_cosmo_m6_rasputin_squadwait cw_11
act_cosmo_m6_rasputin_squadwait cw_12
act_cosmo_m6_rasputin_squadwait cw_13
act_cosmo_m6_rasputin_squadwait cw_14
act_cosmo_m6_rasputin_squadwait cw_15
act_cosmo_m6_rasputin_squadwait cw_16
act_cosmo_m6_rasputin_squadwait cw_17
act_cosmo_m6_rasputin_squadwait cw_18
act_cosmo_m6_rasputin_squadwait cw_19
act_cosmo_m6_rasputin_squadwait cw_20
act_cosmo_m6_rasputin_squadwait cw_21
object o_core_lights

def arm_squad(sq):
    pass

# The wait on a squad (ours, see act_cosmo_m6_rasputin_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_minions_wizard3:
        cw_0.mark()
    if sq == sq_minions_a3:
        cw_1.mark()
    if sq == sq_minions_b3:
        cw_2.mark()
    if sq == sq_minions_c3:
        cw_3.mark()
    if sq == sq_minions_d3:
        cw_4.mark()
    if sq == sq_minions_a3_1:
        cw_5.mark()
    if sq == sq_minions_c3_1:
        cw_6.mark()
    if sq == sq_minions_wizard2:
        cw_7.mark()
    if sq == sq_minions_wizard4:
        cw_8.mark()
    if sq == sq_minions_a2:
        cw_9.mark()
    if sq == sq_minions_a4:
        cw_10.mark()
    if sq == sq_minions_b2:
        cw_11.mark()
    if sq == sq_minions_b4:
        cw_12.mark()
    if sq == sq_minions_c2:
        cw_13.mark()
    if sq == sq_minions_c4:
        cw_14.mark()
    if sq == sq_minions_d2:
        cw_15.mark()
    if sq == sq_minions_d4:
        cw_16.mark()
    if sq == sq_minions_a2_1:
        cw_17.mark()
    if sq == sq_minions_a4_1:
        cw_18.mark()
    if sq == sq_minions_c2_1:
        cw_19.mark()
    if sq == sq_minions_c4_1:
        cw_20.mark()
    if sq == sq_boss:
        cw_21.mark()
    pass

def squad_gone(sq):
    if sq == sq_minions_wizard3:
        return cw_0.gone(sq_minions_wizard3, "sq_minions_wizard3", false, "")
    if sq == sq_minions_a3:
        return cw_1.gone(sq_minions_a3, "sq_minions_a3", false, "")
    if sq == sq_minions_b3:
        return cw_2.gone(sq_minions_b3, "sq_minions_b3", false, "")
    if sq == sq_minions_c3:
        return cw_3.gone(sq_minions_c3, "sq_minions_c3", false, "")
    if sq == sq_minions_d3:
        return cw_4.gone(sq_minions_d3, "sq_minions_d3", false, "")
    if sq == sq_minions_a3_1:
        return cw_5.gone(sq_minions_a3_1, "sq_minions_a3_1", false, "")
    if sq == sq_minions_c3_1:
        return cw_6.gone(sq_minions_c3_1, "sq_minions_c3_1", false, "")
    if sq == sq_minions_wizard2:
        return cw_7.gone(sq_minions_wizard2, "sq_minions_wizard2", false, "")
    if sq == sq_minions_wizard4:
        return cw_8.gone(sq_minions_wizard4, "sq_minions_wizard4", false, "")
    if sq == sq_minions_a2:
        return cw_9.gone(sq_minions_a2, "sq_minions_a2", false, "")
    if sq == sq_minions_a4:
        return cw_10.gone(sq_minions_a4, "sq_minions_a4", false, "")
    if sq == sq_minions_b2:
        return cw_11.gone(sq_minions_b2, "sq_minions_b2", false, "")
    if sq == sq_minions_b4:
        return cw_12.gone(sq_minions_b4, "sq_minions_b4", false, "")
    if sq == sq_minions_c2:
        return cw_13.gone(sq_minions_c2, "sq_minions_c2", false, "")
    if sq == sq_minions_c4:
        return cw_14.gone(sq_minions_c4, "sq_minions_c4", false, "")
    if sq == sq_minions_d2:
        return cw_15.gone(sq_minions_d2, "sq_minions_d2", false, "")
    if sq == sq_minions_d4:
        return cw_16.gone(sq_minions_d4, "sq_minions_d4", false, "")
    if sq == sq_minions_a2_1:
        return cw_17.gone(sq_minions_a2_1, "sq_minions_a2_1", false, "")
    if sq == sq_minions_a4_1:
        return cw_18.gone(sq_minions_a4_1, "sq_minions_a4_1", false, "")
    if sq == sq_minions_c2_1:
        return cw_19.gone(sq_minions_c2_1, "sq_minions_c2_1", false, "")
    if sq == sq_minions_c4_1:
        return cw_20.gone(sq_minions_c4_1, "sq_minions_c4_1", false, "")
    if sq == sq_boss:
        return cw_21.gone(sq_boss, "sq_boss", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_minions_wizard3, "sq_minions_wizard3", false, "") or held
        held = cw_1.observe(sq_minions_a3, "sq_minions_a3", false, "") or held
        held = cw_2.observe(sq_minions_b3, "sq_minions_b3", false, "") or held
        held = cw_3.observe(sq_minions_c3, "sq_minions_c3", false, "") or held
        held = cw_4.observe(sq_minions_d3, "sq_minions_d3", false, "") or held
        held = cw_5.observe(sq_minions_a3_1, "sq_minions_a3_1", false, "") or held
        held = cw_6.observe(sq_minions_c3_1, "sq_minions_c3_1", false, "") or held
        held = cw_7.observe(sq_minions_wizard2, "sq_minions_wizard2", false, "") or held
        held = cw_8.observe(sq_minions_wizard4, "sq_minions_wizard4", false, "") or held
        held = cw_9.observe(sq_minions_a2, "sq_minions_a2", false, "") or held
        held = cw_10.observe(sq_minions_a4, "sq_minions_a4", false, "") or held
        held = cw_11.observe(sq_minions_b2, "sq_minions_b2", false, "") or held
        held = cw_12.observe(sq_minions_b4, "sq_minions_b4", false, "") or held
        held = cw_13.observe(sq_minions_c2, "sq_minions_c2", false, "") or held
        held = cw_14.observe(sq_minions_c4, "sq_minions_c4", false, "") or held
        held = cw_15.observe(sq_minions_d2, "sq_minions_d2", false, "") or held
        held = cw_16.observe(sq_minions_d4, "sq_minions_d4", false, "") or held
        held = cw_17.observe(sq_minions_a2_1, "sq_minions_a2_1", false, "") or held
        held = cw_18.observe(sq_minions_a4_1, "sq_minions_a4_1", false, "") or held
        held = cw_19.observe(sq_minions_c2_1, "sq_minions_c2_1", false, "") or held
        held = cw_20.observe(sq_minions_c4_1, "sq_minions_c4_1", false, "") or held
        held = cw_21.observe(sq_boss, "sq_boss", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("act_cosmo_m6_rasputin: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_20.pending():
            if idle_after([sq_minions_wizard3, sq_minions_a3, sq_minions_b3, sq_minions_c3, sq_minions_d3, sq_minions_a3_1, sq_minions_c3_1, sq_minions_wizard2, sq_minions_wizard4, sq_minions_a2, sq_minions_a4, sq_minions_b2, sq_minions_b4, sq_minions_c2, sq_minions_c4, sq_minions_d2, sq_minions_d4, sq_minions_a2_1, sq_minions_a4_1, sq_minions_c2_1, sq_minions_c4_1, sq_boss], []) > 0:
                cw_0.give_up("sq_minions_wizard3", sq_minions_wizard3, true)
                cw_1.give_up("sq_minions_a3", sq_minions_a3, false)
                cw_2.give_up("sq_minions_b3", sq_minions_b3, true)
                cw_3.give_up("sq_minions_c3", sq_minions_c3, false)
                cw_4.give_up("sq_minions_d3", sq_minions_d3, true)
                cw_5.give_up("sq_minions_a3_1", sq_minions_a3_1, false)
                cw_6.give_up("sq_minions_c3_1", sq_minions_c3_1, false)
                cw_7.give_up("sq_minions_wizard2", sq_minions_wizard2, true)
                cw_8.give_up("sq_minions_wizard4", sq_minions_wizard4, true)
                cw_9.give_up("sq_minions_a2", sq_minions_a2, false)
                cw_10.give_up("sq_minions_a4", sq_minions_a4, false)
                cw_11.give_up("sq_minions_b2", sq_minions_b2, true)
                cw_12.give_up("sq_minions_b4", sq_minions_b4, true)
                cw_13.give_up("sq_minions_c2", sq_minions_c2, false)
                cw_14.give_up("sq_minions_c4", sq_minions_c4, false)
                cw_15.give_up("sq_minions_d2", sq_minions_d2, true)
                cw_16.give_up("sq_minions_d4", sq_minions_d4, true)
                cw_17.give_up("sq_minions_a2_1", sq_minions_a2_1, false)
                cw_18.give_up("sq_minions_a4_1", sq_minions_a4_1, false)
                cw_19.give_up("sq_minions_c2_1", sq_minions_c2_1, false)
                cw_20.give_up("sq_minions_c4_1", sq_minions_c4_1, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_minions_wizard3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_b3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_d3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_wizard2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_wizard4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_b2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_b4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_d2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_minions_d4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_boss:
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
    if sq == sq_minions_wizard3:
        return cw_0.still_for()
    if sq == sq_minions_a3:
        return cw_1.still_for()
    if sq == sq_minions_b3:
        return cw_2.still_for()
    if sq == sq_minions_c3:
        return cw_3.still_for()
    if sq == sq_minions_d3:
        return cw_4.still_for()
    if sq == sq_minions_a3_1:
        return cw_5.still_for()
    if sq == sq_minions_c3_1:
        return cw_6.still_for()
    if sq == sq_minions_wizard2:
        return cw_7.still_for()
    if sq == sq_minions_wizard4:
        return cw_8.still_for()
    if sq == sq_minions_a2:
        return cw_9.still_for()
    if sq == sq_minions_a4:
        return cw_10.still_for()
    if sq == sq_minions_b2:
        return cw_11.still_for()
    if sq == sq_minions_b4:
        return cw_12.still_for()
    if sq == sq_minions_c2:
        return cw_13.still_for()
    if sq == sq_minions_c4:
        return cw_14.still_for()
    if sq == sq_minions_d2:
        return cw_15.still_for()
    if sq == sq_minions_d4:
        return cw_16.still_for()
    if sq == sq_minions_a2_1:
        return cw_17.still_for()
    if sq == sq_minions_a4_1:
        return cw_18.still_for()
    if sq == sq_minions_c2_1:
        return cw_19.still_for()
    if sq == sq_minions_c4_1:
        return cw_20.still_for()
    if sq == sq_boss:
        return cw_21.still_for()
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
        print("act_cosmo_m6_rasputin: nothing changed in this fight for 180 s, going on")
    if after == 240:
        print("act_cosmo_m6_rasputin: nothing changed in this fight for 240 s with one body left, going on")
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

# stand-in (ours): opened when the area's objective starts; the trigger is not in the rows
def open_doors():
    o_door_minions02.set_device_position(1)
    o_door_minions01.set_device_position(1)

def begin_boss():
    sc_boss.wake()

script sc_boss():
    sq_omnigul.set_objective(obj_rasputin_m6)
    sq_omnigul.set_task("0x12D2AD5E")
    sq_omnigul.place()
    # she leaves at half health or 12 s after her placement, whichever comes first (ours); killed first, the fight goes on the same
    sleep_until_timeout(sq_omnigul__wizard.get_health_fraction() <= 0.5, 7)
    sq_minions_init_thrall.set_objective(obj_rasputin_m6)
    sq_minions_init_thrall.set_task("0xDC2B158A")
    sq_minions_init_thrall.place()
    sq_minions_init_thrall_1.set_objective(obj_rasputin_m6)
    sq_minions_init_thrall_1.set_task("0xDC2B158A")
    sq_minions_init_thrall_1.place()
    sq_minions_init_thrall_2.set_objective(obj_rasputin_m6)
    sq_minions_init_thrall_2.set_task("0xDC2B158A")
    sq_minions_init_thrall_2.place()
    sq_minions_init_thrall_4.set_objective(obj_rasputin_m6)
    sq_minions_init_thrall_4.set_task("0xDC2B158A")
    sq_minions_init_thrall_4.place()
    sleep_until_timeout(sq_omnigul__wizard.get_health_fraction() <= 0.5, 5)
    sq_omnigul.remove()
    sleep(6)  # ours
    of_omnigul_invulnerable.clear()
    of_omnigul_invulnerable.add(sq_omnigul_watch)
    ho_invulnerable.set_filter(of_omnigul_invulnerable)
    sq_omnigul_watch.set_objective(obj_rasputin_m6)
    sq_omnigul_watch.set_task("0x43AB5FF2")
    sq_omnigul_watch.place()
    sleep(13)  # ours
    sq_minions_wizard3.set_objective(obj_rasputin_m6)
    sq_minions_wizard3.set_task("0xDC2B158A")
    carry_mark(sq_minions_wizard3)
    sq_minions_wizard3.place()
    sq_minions_a3.set_objective(obj_rasputin_m6)
    sq_minions_a3.set_task("0xDC2B158A")
    carry_mark(sq_minions_a3)
    sq_minions_a3.place()
    sq_minions_b3.set_objective(obj_rasputin_m6)
    sq_minions_b3.set_task("0xDC2B158A")
    carry_mark(sq_minions_b3)
    sq_minions_b3.place()
    sq_minions_c3.set_objective(obj_rasputin_m6)
    sq_minions_c3.set_task("0xDC2B158A")
    carry_mark(sq_minions_c3)
    sq_minions_c3.place()
    sq_minions_d3.set_objective(obj_rasputin_m6)
    sq_minions_d3.set_task("0xDC2B158A")
    carry_mark(sq_minions_d3)
    sq_minions_d3.place()
    sq_minions_a3_1.set_objective(obj_rasputin_m6)
    sq_minions_a3_1.set_task("0xDC2B158A")
    carry_mark(sq_minions_a3_1)
    sq_minions_a3_1.place()
    sq_minions_c3_1.set_objective(obj_rasputin_m6)
    sq_minions_c3_1.set_task("0xDC2B158A")
    carry_mark(sq_minions_c3_1)
    sq_minions_c3_1.place()
    sleep_until(squads_spent([sq_minions_wizard3, sq_minions_a3, sq_minions_b3, sq_minions_c3, sq_minions_d3, sq_minions_a3_1, sq_minions_c3_1], []))  # ours: the next wave comes once this one is down, or idle
    sq_minions_wizard2.set_objective(obj_rasputin_m6)
    sq_minions_wizard2.set_task("0xDC2B158A")
    carry_mark(sq_minions_wizard2)
    sq_minions_wizard2.place()
    sq_minions_wizard4.set_objective(obj_rasputin_m6)
    sq_minions_wizard4.set_task("0xDC2B158A")
    carry_mark(sq_minions_wizard4)
    sq_minions_wizard4.place()
    sq_minions_a2.set_objective(obj_rasputin_m6)
    sq_minions_a2.set_task("0xDC2B158A")
    carry_mark(sq_minions_a2)
    sq_minions_a2.place()
    sq_minions_a4.set_objective(obj_rasputin_m6)
    sq_minions_a4.set_task("0xDC2B158A")
    carry_mark(sq_minions_a4)
    sq_minions_a4.place()
    sq_minions_b2.set_objective(obj_rasputin_m6)
    sq_minions_b2.set_task("0xDC2B158A")
    carry_mark(sq_minions_b2)
    sq_minions_b2.place()
    sq_minions_b4.set_objective(obj_rasputin_m6)
    sq_minions_b4.set_task("0xDC2B158A")
    carry_mark(sq_minions_b4)
    sq_minions_b4.place()
    sq_minions_c2.set_objective(obj_rasputin_m6)
    sq_minions_c2.set_task("0xDC2B158A")
    carry_mark(sq_minions_c2)
    sq_minions_c2.place()
    sq_minions_c4.set_objective(obj_rasputin_m6)
    sq_minions_c4.set_task("0xDC2B158A")
    carry_mark(sq_minions_c4)
    sq_minions_c4.place()
    sq_minions_d2.set_objective(obj_rasputin_m6)
    sq_minions_d2.set_task("0xDC2B158A")
    carry_mark(sq_minions_d2)
    sq_minions_d2.place()
    sq_minions_d4.set_objective(obj_rasputin_m6)
    sq_minions_d4.set_task("0xDC2B158A")
    carry_mark(sq_minions_d4)
    sq_minions_d4.place()
    sq_minions_a2_1.set_objective(obj_rasputin_m6)
    sq_minions_a2_1.set_task("0xDC2B158A")
    carry_mark(sq_minions_a2_1)
    sq_minions_a2_1.place()
    sq_minions_a4_1.set_objective(obj_rasputin_m6)
    sq_minions_a4_1.set_task("0xDC2B158A")
    carry_mark(sq_minions_a4_1)
    sq_minions_a4_1.place()
    sq_minions_c2_1.set_objective(obj_rasputin_m6)
    sq_minions_c2_1.set_task("0xDC2B158A")
    carry_mark(sq_minions_c2_1)
    sq_minions_c2_1.place()
    sq_minions_c4_1.set_objective(obj_rasputin_m6)
    sq_minions_c4_1.set_task("0xDC2B158A")
    carry_mark(sq_minions_c4_1)
    sq_minions_c4_1.place()
    sleep_until(squads_spent([sq_minions_wizard2, sq_minions_wizard4, sq_minions_a2, sq_minions_a4, sq_minions_b2, sq_minions_b4, sq_minions_c2, sq_minions_c4, sq_minions_d2, sq_minions_d4, sq_minions_a2_1, sq_minions_a4_1, sq_minions_c2_1, sq_minions_c4_1], []))  # ours: the same
    sq_boss.set_objective(obj_rasputin_ogre)
    sq_boss.set_task("0xCE573CC0")
    carry_mark(sq_boss)
    sq_boss.place()
    sleep(9)  # ours
    sq_ogre_minions_r0.set_objective(obj_rasputin_ogre)
    sq_ogre_minions_r0.set_task("0xE816F049")
    sq_ogre_minions_r0.place()
    sleep(3)  # ours
    sq_ogre_minions_r1.set_objective(obj_rasputin_ogre)
    sq_ogre_minions_r1.set_task("0xE816F049")
    sq_ogre_minions_r1.place()
    sleep(3)  # ours
    sq_ogre_minions_r2.set_objective(obj_rasputin_ogre)
    sq_ogre_minions_r2.set_task("0xE816F049")
    sq_ogre_minions_r2.place()
    sleep(3)  # ours
    sq_ogre_minions_r3.set_objective(obj_rasputin_ogre)
    sq_ogre_minions_r3.set_task("0xE816F049")
    sq_ogre_minions_r3.place()
    sleep(3)  # ours
    sq_ogre_minions_r4.set_objective(obj_rasputin_ogre)
    sq_ogre_minions_r4.set_task("0xE816F049")
    sq_ogre_minions_r4.place()
    sleep(3)  # ours
    sq_ogre_minions_r5.set_objective(obj_rasputin_ogre)
    sq_ogre_minions_r5.set_task("0xE816F049")
    sq_ogre_minions_r5.place()
    sleep(3)  # ours
    sq_ogre_minions_r6.set_objective(obj_rasputin_ogre)
    sq_ogre_minions_r6.set_task("0xE816F049")
    sq_ogre_minions_r6.place()
    sleep_until(squads_dead([sq_boss], []))
    ho_invulnerable.clear_filter()
    sq_omnigul_watch.remove()
    for sq in [sq_minions_init_thrall, sq_minions_init_thrall_1, sq_minions_init_thrall_2, sq_minions_init_thrall_4, sq_minions_wizard3, sq_minions_a3, sq_minions_b3, sq_minions_c3, sq_minions_d3, sq_minions_a3_1, sq_minions_c3_1, sq_minions_wizard2, sq_minions_wizard4, sq_minions_a2, sq_minions_a4, sq_minions_b2, sq_minions_b4, sq_minions_c2, sq_minions_c4, sq_minions_d2, sq_minions_d4, sq_minions_a2_1, sq_minions_a4_1, sq_minions_c2_1, sq_minions_c4_1, sq_ogre_minions_r0, sq_ogre_minions_r1, sq_ogre_minions_r2, sq_ogre_minions_r3, sq_ogre_minions_r4, sq_ogre_minions_r5, sq_ogre_minions_r6]:
        sq.kill()
    boss_done = true

def boss_cleared():
    return boss_done

# recorded opening orders: made as the phase starts, opened at the step below
def make_recorded_3():
    o_core_lights.create()

# recorded opening orders: the rows and that the original opens them are recorded; the moment (this step) is ours
def open_recorded_3():
    o_core_lights.set_device_position(1)

# objects a recording of the original has from the moment the area loads: made when it first does
def make_area():
    o_door_minions01.create()
    o_door_minions01.set_device_position(1)
    o_door_minions02.create()
    o_door_minions02.set_device_position(1)

@startup()
script sc_area():
    make_area()
