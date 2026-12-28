# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_lobster\strike_lobster\enc_dig_site_lobster.es
#
# The dig site: the encounter of dig_site_phase, in the bundle enc_dig_site_lobster (slice set
# 40). Ten strike squads (sq_strike01 to 10, with the three parts of the fifth), the three pad
# counter squads and the carry prefab (pf_vex_carry_digsite). Every squad also has a _taken copy
# (the Taken set; the rows hold both and no rule picking one); the plain set is placed, ours.
# Authored from the row names; the order, and which squad belongs to which volume, are ours. Not
# written: the three Vex clouds (cloud squads with their cloud members), the Taken polyps and
# Blight prefabs, the pad prefab (altar, volume, monitor, AI objective), the turret prefab, the
# mines, the ammo drops, the Vex shield, the door device, the candy objects, the bubble monitor,
# the shenanigans volume and monitor, the kill volumes and the AI objectives.

@activity_bundle("enc_dig_site_lobster")
bool approach_done = false
bool pad_done = false
trigger_volume tv_dig_site_suicide
player_trigger pt_dig_site_suicide bind(tv_dig_site_suicide)
trigger_volume tv_dig_site_hydra
player_trigger pt_dig_site_hydra bind(tv_dig_site_hydra)
trigger_volume tv_dig_site_music
player_trigger pt_dig_site_music bind(tv_dig_site_music)
squad sq_strike01
squad sq_strike02
squad sq_strike03
squad sq_strike04
squad sq_strike05a
squad sq_strike05b
squad sq_strike05c
squad sq_strike06
squad sq_strike07
squad sq_strike08
squad sq_strike09
squad sq_strike10
squad sq_pad_counter1
squad sq_pad_counter2
squad sq_pad_counter3
strike_lobster_carry pf_vex_carry_digsite
strike_lobster_squadwait cw_0
strike_lobster_squadwait cw_1
strike_lobster_squadwait cw_2
strike_lobster_squadwait cw_3
strike_lobster_squadwait cw_4
strike_lobster_squadwait cw_5
strike_lobster_squadwait cw_6
strike_lobster_squadwait cw_7
strike_lobster_squadwait cw_8
strike_lobster_squadwait cw_9
strike_lobster_squadwait cw_10
strike_lobster_squadwait cw_11
strike_lobster_squadwait cw_12
strike_lobster_squadwait cw_13
strike_lobster_squadwait cw_14

def arm_squad(sq):
    pass

# The wait on a squad (ours, see strike_lobster_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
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
    if sq == sq_pad_counter1:
        cw_12.mark()
    if sq == sq_pad_counter2:
        cw_13.mark()
    if sq == sq_pad_counter3:
        cw_14.mark()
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
        return cw_8.gone(sq_strike07, "sq_strike07", false, "")
    if sq == sq_strike08:
        return cw_9.gone(sq_strike08, "sq_strike08", false, "")
    if sq == sq_strike09:
        return cw_10.gone(sq_strike09, "sq_strike09", false, "")
    if sq == sq_strike10:
        return cw_11.gone(sq_strike10, "sq_strike10", false, "")
    if sq == sq_pad_counter1:
        return cw_12.gone(sq_pad_counter1, "sq_pad_counter1", false, "")
    if sq == sq_pad_counter2:
        return cw_13.gone(sq_pad_counter2, "sq_pad_counter2", false, "")
    if sq == sq_pad_counter3:
        return cw_14.gone(sq_pad_counter3, "sq_pad_counter3", false, "")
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
        held = cw_8.observe(sq_strike07, "sq_strike07", false, "") or held
        held = cw_9.observe(sq_strike08, "sq_strike08", false, "") or held
        held = cw_10.observe(sq_strike09, "sq_strike09", false, "") or held
        held = cw_11.observe(sq_strike10, "sq_strike10", false, "") or held
        held = cw_12.observe(sq_pad_counter1, "sq_pad_counter1", false, "") or held
        held = cw_13.observe(sq_pad_counter2, "sq_pad_counter2", false, "") or held
        held = cw_14.observe(sq_pad_counter3, "sq_pad_counter3", false, "") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("strike_lobster: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_13.pending() or cw_14.pending():
            if idle_after([sq_strike01, sq_strike02, sq_strike03, sq_strike04, sq_strike05a, sq_strike05b, sq_strike05c, sq_strike06, sq_strike07, sq_strike08, sq_strike09, sq_strike10, sq_pad_counter1, sq_pad_counter2, sq_pad_counter3], []) > 0:
                cw_0.give_up("sq_strike01", sq_strike01, true)
                cw_1.give_up("sq_strike02", sq_strike02, true)
                cw_2.give_up("sq_strike03", sq_strike03, true)
                cw_3.give_up("sq_strike04", sq_strike04, true)
                cw_4.give_up("sq_strike05a", sq_strike05a, true)
                cw_5.give_up("sq_strike05b", sq_strike05b, true)
                cw_6.give_up("sq_strike05c", sq_strike05c, true)
                cw_7.give_up("sq_strike06", sq_strike06, true)
                cw_8.give_up("sq_strike07", sq_strike07, true)
                cw_9.give_up("sq_strike08", sq_strike08, true)
                cw_10.give_up("sq_strike09", sq_strike09, false)
                cw_11.give_up("sq_strike10", sq_strike10, false)
                cw_12.give_up("sq_pad_counter1", sq_pad_counter1, false)
                cw_13.give_up("sq_pad_counter2", sq_pad_counter2, false)
                cw_14.give_up("sq_pad_counter3", sq_pad_counter3, false)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_strike01:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_strike02:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_strike03:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_strike04:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_strike05a:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_strike05b:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_strike05c:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_strike06:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_strike07:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_strike08:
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
    if sq == sq_strike01:
        return cw_0.still_for()
    if sq == sq_strike02:
        return cw_1.still_for()
    if sq == sq_strike03:
        return cw_2.still_for()
    if sq == sq_strike04:
        return cw_3.still_for()
    if sq == sq_strike05a:
        return cw_4.still_for()
    if sq == sq_strike05b:
        return cw_5.still_for()
    if sq == sq_strike05c:
        return cw_6.still_for()
    if sq == sq_strike06:
        return cw_7.still_for()
    if sq == sq_strike07:
        return cw_8.still_for()
    if sq == sq_strike08:
        return cw_9.still_for()
    if sq == sq_strike09:
        return cw_10.still_for()
    if sq == sq_strike10:
        return cw_11.still_for()
    if sq == sq_pad_counter1:
        return cw_12.still_for()
    if sq == sq_pad_counter2:
        return cw_13.still_for()
    if sq == sq_pad_counter3:
        return cw_14.still_for()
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

def begin_approach():
    sc_approach.wake()

# The party is at the dig site: a tester's session (23 December 2026) reported this volume first, and not the suicide one.
def entered():
    return pt_dig_site_music.is_triggered()

# The first waves, the suicide volume's, then the hydra volume's and the last ones. No group waits for another's deaths.
script sc_approach():
    # Armed when the scene starts, not after the fights before it: a trigger the party passed during an
    # earlier fight stays fired, so a group that waits on it is placed. Ours, inferred from tester runs
    # (a phase that never ended behind a fight); the trigger rows say nothing about the order.
    pt_dig_site_suicide.reset()
    pt_dig_site_hydra.reset()
    place_squads([sq_strike01, sq_strike02, sq_strike03, sq_strike04], [])
    sleep_until(pt_dig_site_suicide.is_triggered() or pt_dig_site_hydra.is_triggered())
    place_squads([sq_strike05a, sq_strike05b, sq_strike05c, sq_strike06, sq_strike07], [])
    sleep_until(pt_dig_site_hydra.is_triggered())
    place_squads([sq_strike08, sq_strike09, sq_strike10], [])
    sleep_until(squads_dead([sq_strike01, sq_strike02, sq_strike03, sq_strike04, sq_strike05a, sq_strike05b, sq_strike05c, sq_strike06, sq_strike07, sq_strike08, sq_strike09, sq_strike10], []))
    approach_done = true

def approach_cleared():
    return approach_done

def arm_carry():
    pf_vex_carry_digsite.arm()

def carry_used():
    return pf_vex_carry_digsite.used()

def begin_pad():
    sc_pad.wake()

script sc_pad():
    fight([sq_pad_counter1, sq_pad_counter2, sq_pad_counter3], [])
    pad_done = true

def pad_cleared():
    return pad_done

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_strike01.area_passed()
