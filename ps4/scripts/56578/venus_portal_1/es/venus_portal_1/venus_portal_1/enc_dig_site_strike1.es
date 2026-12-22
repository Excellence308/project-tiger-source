# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_portal_1\venus_portal_1\enc_dig_site_strike1.es
#
# The dig site: the encounter of dig_site_phase. The first four squads at once, the next four at
# the suicide volume, the last four at the hydra volume (each volume or after 60 s, ours). Which
# squad belongs to which volume is ours.

@activity_bundle("enc_dig_site_strike1")
bool open = false
trigger_volume tv_dig_site_suicide
player_trigger pt_dig_site_suicide bind(tv_dig_site_suicide)
trigger_volume tv_dig_site_hydra
player_trigger pt_dig_site_hydra bind(tv_dig_site_hydra)
object strike_door_device
squad sq_strike01
squad sq_strike02
squad sq_strike03
squad sq_strike04
objective obj_dig_site
squad sq_strike05a
squad sq_strike05b
squad sq_strike05c
squad sq_strike06
squad sq_strike07
squad sq_strike08
squad sq_strike09
squad sq_strike10
venus_portal_1_squadwait cw_0
venus_portal_1_squadwait cw_1
venus_portal_1_squadwait cw_2
venus_portal_1_squadwait cw_3
venus_portal_1_squadwait cw_4
venus_portal_1_squadwait cw_5
venus_portal_1_squadwait cw_6
venus_portal_1_squadwait cw_7
venus_portal_1_squadwait cw_8
venus_portal_1_squadwait cw_9
venus_portal_1_squadwait cw_10
venus_portal_1_squadwait cw_11

def arm_squad(sq):
    sq.set_objective(obj_dig_site)

# The wait on a squad (ours, see venus_portal_1_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_strike01:
        cw_0.mark()
    if sq == sq_strike02:
        cw_1.mark()
    if sq == sq_strike03:
        cw_2.mark()
    if sq == sq_strike04:
        cw_3.mark()
    if sq == sq_strike05a:
        cw_4.mark()
    if sq == sq_strike05b:
        cw_5.mark()
    if sq == sq_strike05c:
        cw_6.mark()
    if sq == sq_strike06:
        cw_7.mark()
    if sq == sq_strike07:
        cw_8.mark()
    if sq == sq_strike08:
        cw_9.mark()
    if sq == sq_strike09:
        cw_10.mark()
    if sq == sq_strike10:
        cw_11.mark()
    pass

def squad_gone(sq):
    if sq == sq_strike01:
        return cw_0.gone(sq_strike01, "sq_strike01", false, "")
    if sq == sq_strike02:
        return cw_1.gone(sq_strike02, "sq_strike02", false, "")
    if sq == sq_strike03:
        return cw_2.gone(sq_strike03, "sq_strike03", false, "")
    if sq == sq_strike04:
        return cw_3.gone(sq_strike04, "sq_strike04", false, "")
    if sq == sq_strike05a:
        return cw_4.gone(sq_strike05a, "sq_strike05a", false, "")
    if sq == sq_strike05b:
        return cw_5.gone(sq_strike05b, "sq_strike05b", false, "")
    if sq == sq_strike05c:
        return cw_6.gone(sq_strike05c, "sq_strike05c", false, "")
    if sq == sq_strike06:
        return cw_7.gone(sq_strike06, "sq_strike06", false, "")
    if sq == sq_strike07:
        return cw_8.gone(sq_strike07, "sq_strike07", true, "in the last fight of this world, before its end")
    if sq == sq_strike08:
        return cw_9.gone(sq_strike08, "sq_strike08", true, "in the last fight of this world, before its end")
    if sq == sq_strike09:
        return cw_10.gone(sq_strike09, "sq_strike09", true, "in the last fight of this world, before its end")
    if sq == sq_strike10:
        return cw_11.gone(sq_strike10, "sq_strike10", true, "in the last fight of this world, before its end")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_strike01, "sq_strike01", false, "") or held
        held = cw_1.observe(sq_strike02, "sq_strike02", false, "") or held
        held = cw_2.observe(sq_strike03, "sq_strike03", false, "") or held
        held = cw_3.observe(sq_strike04, "sq_strike04", false, "") or held
        held = cw_4.observe(sq_strike05a, "sq_strike05a", false, "") or held
        held = cw_5.observe(sq_strike05b, "sq_strike05b", false, "") or held
        held = cw_6.observe(sq_strike05c, "sq_strike05c", false, "") or held
        held = cw_7.observe(sq_strike06, "sq_strike06", false, "") or held
        held = cw_8.observe(sq_strike07, "sq_strike07", true, "in the last fight of this world, before its end") or held
        held = cw_9.observe(sq_strike08, "sq_strike08", true, "in the last fight of this world, before its end") or held
        held = cw_10.observe(sq_strike09, "sq_strike09", true, "in the last fight of this world, before its end") or held
        held = cw_11.observe(sq_strike10, "sq_strike10", true, "in the last fight of this world, before its end") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("venus_portal_1: no squad report from the game yet in this world: waits hold")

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

def begin():
    sc_dig.wake()

script sc_dig():
    fight([sq_strike01, sq_strike02, sq_strike03, sq_strike04], [])
    pt_dig_site_suicide.reset()
    sleep_until_timeout(pt_dig_site_suicide.is_triggered(), 60)  # open value: ours
    fight([sq_strike05a, sq_strike05b, sq_strike05c, sq_strike06], [])
    pt_dig_site_hydra.reset()
    sleep_until_timeout(pt_dig_site_hydra.is_triggered(), 60)  # open value: ours
    place_squads([sq_strike07, sq_strike08, sq_strike09, sq_strike10], [])
    sleep_until_timeout(squads_dead([sq_strike07, sq_strike08, sq_strike09, sq_strike10], []), 120)  # open value: ours
    strike_door_device.create()
    strike_door_device.set_device_position(1)
    open = true

def door_open():
    return open
