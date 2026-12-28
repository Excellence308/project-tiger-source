# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mission_memory\mission_memory\bundle_d04b35d2.es
#
# The breach: the bundle 0xd04b35d2 (slice set 16; no name found for it). Written: the fake boss
# and the servitors, and the ambush in four waves (snipers and fodder; bouncers, pipe hoppers and
# the two dropships; more fodder, the pipe shanks and the two bombers; the catwalk and final
# servitors) and the captain: 25 squads. The groups and their order are ours (inferred from the
# names). Not written: the two test squads, the two trickle respawn squads, the highway barrier
# and the eleven Siva areas of denial (objects), the three enemy objectives (fake boss, ambush and
# boss ambush), the pilots' actor rows, the nanite swarm hop-on and its filter, the dropship path
# points, the firing areas and influencer sets: nothing says what places them.

@activity_bundle(0xd04b35d2)
bool fake_done = false
bool ambush_done = false
squad sq_captain_boss_fake
squad sq_servitors
squad sq_sniper_near1
squad sq_sniper_near2
squad sq_sniper_far1
squad sq_sniper_far2
squad sq_fodder_near1
squad sq_fodder_near2
squad sq_fodder_far1
squad sq_fodder_far2
squad sq_bouncer_near
squad sq_bouncer_far
squad sq_pipe_hoppers
squad sq_dropship_near
squad sq_dropship_far
squad sq_fodder_near3
squad sq_fodder_far3
squad sq_fodder_far4
squad sq_fodder_far5
squad sq_pipe_shanks
squad sq_dropship_bomber
squad sq_dropship_bomber_reverse
squad sq_servitor_catwalk
squad sq_servitor_final
squad sq_captain_boss
mission_memory_squadwait cw_0
mission_memory_squadwait cw_1
mission_memory_squadwait cw_2
mission_memory_squadwait cw_3
mission_memory_squadwait cw_4
mission_memory_squadwait cw_5
mission_memory_squadwait cw_6
mission_memory_squadwait cw_7
mission_memory_squadwait cw_8
mission_memory_squadwait cw_9
mission_memory_squadwait cw_10
mission_memory_squadwait cw_11
mission_memory_squadwait cw_12
mission_memory_squadwait cw_13
mission_memory_squadwait cw_14
mission_memory_squadwait cw_15
mission_memory_squadwait cw_16
mission_memory_squadwait cw_17
mission_memory_squadwait cw_18
mission_memory_squadwait cw_19
mission_memory_squadwait cw_20
mission_memory_squadwait cw_21
mission_memory_squadwait cw_22
mission_memory_squadwait cw_23
mission_memory_squadwait cw_24

def arm_squad(sq):
    pass

# The wait on a squad (ours, see mission_memory_squadwait.esu): a squad named in a squads_dead() list has a wait instance; any other squad keeps the plain count.
def carry_mark(sq):
    if sq == sq_captain_boss_fake:
        cw_0.mark()
    if sq == sq_servitors:
        cw_1.mark()
    if sq == sq_sniper_near1:
        cw_2.mark()
    if sq == sq_sniper_near2:
        cw_3.mark()
    if sq == sq_sniper_far1:
        cw_4.mark()
    if sq == sq_sniper_far2:
        cw_5.mark()
    if sq == sq_fodder_near1:
        cw_6.mark()
    if sq == sq_fodder_near2:
        cw_7.mark()
    if sq == sq_fodder_far1:
        cw_8.mark()
    if sq == sq_fodder_far2:
        cw_9.mark()
    if sq == sq_bouncer_near:
        cw_10.mark()
    if sq == sq_bouncer_far:
        cw_11.mark()
    if sq == sq_pipe_hoppers:
        cw_12.mark()
    if sq == sq_dropship_near:
        cw_13.mark()
    if sq == sq_dropship_far:
        cw_14.mark()
    if sq == sq_fodder_near3:
        cw_15.mark()
    if sq == sq_fodder_far3:
        cw_16.mark()
    if sq == sq_fodder_far4:
        cw_17.mark()
    if sq == sq_fodder_far5:
        cw_18.mark()
    if sq == sq_pipe_shanks:
        cw_19.mark()
    if sq == sq_dropship_bomber:
        cw_20.mark()
    if sq == sq_dropship_bomber_reverse:
        cw_21.mark()
    if sq == sq_servitor_catwalk:
        cw_22.mark()
    if sq == sq_servitor_final:
        cw_23.mark()
    if sq == sq_captain_boss:
        cw_24.mark()
    pass

def squad_gone(sq):
    if sq == sq_captain_boss_fake:
        return cw_0.gone(sq_captain_boss_fake, "sq_captain_boss_fake", false, "")
    if sq == sq_servitors:
        return cw_1.gone(sq_servitors, "sq_servitors", false, "")
    if sq == sq_sniper_near1:
        return cw_2.gone(sq_sniper_near1, "sq_sniper_near1", false, "")
    if sq == sq_sniper_near2:
        return cw_3.gone(sq_sniper_near2, "sq_sniper_near2", false, "")
    if sq == sq_sniper_far1:
        return cw_4.gone(sq_sniper_far1, "sq_sniper_far1", false, "")
    if sq == sq_sniper_far2:
        return cw_5.gone(sq_sniper_far2, "sq_sniper_far2", false, "")
    if sq == sq_fodder_near1:
        return cw_6.gone(sq_fodder_near1, "sq_fodder_near1", false, "")
    if sq == sq_fodder_near2:
        return cw_7.gone(sq_fodder_near2, "sq_fodder_near2", false, "")
    if sq == sq_fodder_far1:
        return cw_8.gone(sq_fodder_far1, "sq_fodder_far1", false, "")
    if sq == sq_fodder_far2:
        return cw_9.gone(sq_fodder_far2, "sq_fodder_far2", false, "")
    if sq == sq_bouncer_near:
        return cw_10.gone(sq_bouncer_near, "sq_bouncer_near", false, "")
    if sq == sq_bouncer_far:
        return cw_11.gone(sq_bouncer_far, "sq_bouncer_far", false, "")
    if sq == sq_pipe_hoppers:
        return cw_12.gone(sq_pipe_hoppers, "sq_pipe_hoppers", false, "")
    if sq == sq_dropship_near:
        return cw_13.skip("sq_dropship_near")
    if sq == sq_dropship_far:
        return cw_14.skip("sq_dropship_far")
    if sq == sq_fodder_near3:
        return cw_15.gone(sq_fodder_near3, "sq_fodder_near3", false, "")
    if sq == sq_fodder_far3:
        return cw_16.gone(sq_fodder_far3, "sq_fodder_far3", false, "")
    if sq == sq_fodder_far4:
        return cw_17.gone(sq_fodder_far4, "sq_fodder_far4", false, "")
    if sq == sq_fodder_far5:
        return cw_18.gone(sq_fodder_far5, "sq_fodder_far5", false, "")
    if sq == sq_pipe_shanks:
        return cw_19.gone(sq_pipe_shanks, "sq_pipe_shanks", false, "")
    if sq == sq_dropship_bomber:
        return cw_20.skip("sq_dropship_bomber")
    if sq == sq_dropship_bomber_reverse:
        return cw_21.skip("sq_dropship_bomber_reverse")
    if sq == sq_servitor_catwalk:
        return cw_22.gone(sq_servitor_catwalk, "sq_servitor_catwalk", false, "")
    if sq == sq_servitor_final:
        return cw_23.gone(sq_servitor_final, "sq_servitor_final", false, "")
    if sq == sq_captain_boss:
        return cw_24.gone(sq_captain_boss, "sq_captain_boss", true, "a boss")
    return sq.alive_count() == 0

@startup()
script carry_clock():
    n = 0
    while true:
        sleep(1)
        held = false
        held = cw_0.observe(sq_captain_boss_fake, "sq_captain_boss_fake", false, "") or held
        held = cw_1.observe(sq_servitors, "sq_servitors", false, "") or held
        held = cw_2.observe(sq_sniper_near1, "sq_sniper_near1", false, "") or held
        held = cw_3.observe(sq_sniper_near2, "sq_sniper_near2", false, "") or held
        held = cw_4.observe(sq_sniper_far1, "sq_sniper_far1", false, "") or held
        held = cw_5.observe(sq_sniper_far2, "sq_sniper_far2", false, "") or held
        held = cw_6.observe(sq_fodder_near1, "sq_fodder_near1", false, "") or held
        held = cw_7.observe(sq_fodder_near2, "sq_fodder_near2", false, "") or held
        held = cw_8.observe(sq_fodder_far1, "sq_fodder_far1", false, "") or held
        held = cw_9.observe(sq_fodder_far2, "sq_fodder_far2", false, "") or held
        held = cw_10.observe(sq_bouncer_near, "sq_bouncer_near", false, "") or held
        held = cw_11.observe(sq_bouncer_far, "sq_bouncer_far", false, "") or held
        held = cw_12.observe(sq_pipe_hoppers, "sq_pipe_hoppers", false, "") or held
        held = cw_15.observe(sq_fodder_near3, "sq_fodder_near3", false, "") or held
        held = cw_16.observe(sq_fodder_far3, "sq_fodder_far3", false, "") or held
        held = cw_17.observe(sq_fodder_far4, "sq_fodder_far4", false, "") or held
        held = cw_18.observe(sq_fodder_far5, "sq_fodder_far5", false, "") or held
        held = cw_19.observe(sq_pipe_shanks, "sq_pipe_shanks", false, "") or held
        held = cw_22.observe(sq_servitor_catwalk, "sq_servitor_catwalk", false, "") or held
        held = cw_23.observe(sq_servitor_final, "sq_servitor_final", false, "") or held
        held = cw_24.observe(sq_captain_boss, "sq_captain_boss", true, "a boss") or held
        if held:
            n = n + 1
            if n >= 60:
                n = 0
                print("mission_memory: no squad report from the game yet in this world: waits hold")
        if cw_0.pending() or cw_1.pending() or cw_2.pending() or cw_3.pending() or cw_4.pending() or cw_5.pending() or cw_6.pending() or cw_7.pending() or cw_8.pending() or cw_9.pending() or cw_10.pending() or cw_11.pending() or cw_12.pending() or cw_15.pending() or cw_16.pending() or cw_17.pending() or cw_18.pending() or cw_19.pending() or cw_22.pending() or cw_23.pending():
            if idle_after([sq_captain_boss_fake, sq_servitors, sq_sniper_near1, sq_sniper_near2, sq_sniper_far1, sq_sniper_far2, sq_fodder_near1, sq_fodder_near2, sq_fodder_far1, sq_fodder_far2, sq_bouncer_near, sq_bouncer_far, sq_pipe_hoppers, sq_fodder_near3, sq_fodder_far3, sq_fodder_far4, sq_fodder_far5, sq_pipe_shanks, sq_servitor_catwalk, sq_servitor_final, sq_captain_boss], []) > 0:
                cw_0.give_up("sq_captain_boss_fake", sq_captain_boss_fake, true)
                cw_1.give_up("sq_servitors", sq_servitors, true)
                cw_2.give_up("sq_sniper_near1", sq_sniper_near1, false)
                cw_3.give_up("sq_sniper_near2", sq_sniper_near2, false)
                cw_4.give_up("sq_sniper_far1", sq_sniper_far1, false)
                cw_5.give_up("sq_sniper_far2", sq_sniper_far2, false)
                cw_6.give_up("sq_fodder_near1", sq_fodder_near1, true)
                cw_7.give_up("sq_fodder_near2", sq_fodder_near2, true)
                cw_8.give_up("sq_fodder_far1", sq_fodder_far1, true)
                cw_9.give_up("sq_fodder_far2", sq_fodder_far2, true)
                cw_10.give_up("sq_bouncer_near", sq_bouncer_near, true)
                cw_11.give_up("sq_bouncer_far", sq_bouncer_far, true)
                cw_12.give_up("sq_pipe_hoppers", sq_pipe_hoppers, true)
                cw_15.give_up("sq_fodder_near3", sq_fodder_near3, true)
                cw_16.give_up("sq_fodder_far3", sq_fodder_far3, true)
                cw_17.give_up("sq_fodder_far4", sq_fodder_far4, true)
                cw_18.give_up("sq_fodder_far5", sq_fodder_far5, true)
                cw_19.give_up("sq_pipe_shanks", sq_pipe_shanks, false)
                cw_22.give_up("sq_servitor_catwalk", sq_servitor_catwalk, true)
                cw_23.give_up("sq_servitor_final", sq_servitor_final, true)

# Ours: a squad of one member, reported alive and still up, is never released by idle time
def lone(sq):
    if sq == sq_captain_boss_fake:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_servitors:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fodder_near1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fodder_near2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fodder_far1:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fodder_far2:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bouncer_near:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_bouncer_far:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_pipe_hoppers:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fodder_near3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fodder_far3:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fodder_far4:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_fodder_far5:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_servitor_catwalk:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_servitor_final:
        return sq.was_reported_alive() and sq.alive_count() > 0
    if sq == sq_captain_boss:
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
    if sq == sq_captain_boss_fake:
        return cw_0.still_for()
    if sq == sq_servitors:
        return cw_1.still_for()
    if sq == sq_sniper_near1:
        return cw_2.still_for()
    if sq == sq_sniper_near2:
        return cw_3.still_for()
    if sq == sq_sniper_far1:
        return cw_4.still_for()
    if sq == sq_sniper_far2:
        return cw_5.still_for()
    if sq == sq_fodder_near1:
        return cw_6.still_for()
    if sq == sq_fodder_near2:
        return cw_7.still_for()
    if sq == sq_fodder_far1:
        return cw_8.still_for()
    if sq == sq_fodder_far2:
        return cw_9.still_for()
    if sq == sq_bouncer_near:
        return cw_10.still_for()
    if sq == sq_bouncer_far:
        return cw_11.still_for()
    if sq == sq_pipe_hoppers:
        return cw_12.still_for()
    if sq == sq_fodder_near3:
        return cw_15.still_for()
    if sq == sq_fodder_far3:
        return cw_16.still_for()
    if sq == sq_fodder_far4:
        return cw_17.still_for()
    if sq == sq_fodder_far5:
        return cw_18.still_for()
    if sq == sq_pipe_shanks:
        return cw_19.still_for()
    if sq == sq_servitor_catwalk:
        return cw_22.still_for()
    if sq == sq_servitor_final:
        return cw_23.still_for()
    if sq == sq_captain_boss:
        return cw_24.still_for()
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

def begin_fake():
    sc_fake.wake()

script sc_fake():
    place_squads([sq_captain_boss_fake, sq_servitors], [])
    sleep_until(squads_dead([sq_captain_boss_fake, sq_servitors], []))
    fake_done = true

def fake_cleared():
    return fake_done

def begin_ambush():
    sc_ambush.wake()

script sc_ambush():
    place_squads([sq_sniper_near1, sq_sniper_near2, sq_sniper_far1, sq_sniper_far2, sq_fodder_near1, sq_fodder_near2, sq_fodder_far1, sq_fodder_far2], [])
    sleep_until(squads_dead([sq_sniper_near1, sq_sniper_near2, sq_sniper_far1, sq_sniper_far2, sq_fodder_near1, sq_fodder_near2, sq_fodder_far1, sq_fodder_far2], []))
    place_squads([sq_bouncer_near, sq_bouncer_far, sq_pipe_hoppers, sq_dropship_near, sq_dropship_far], [])
    sleep_until(squads_dead([sq_bouncer_near, sq_bouncer_far, sq_pipe_hoppers, sq_dropship_near, sq_dropship_far], []))
    place_squads([sq_fodder_near3, sq_fodder_far3, sq_fodder_far4, sq_fodder_far5, sq_pipe_shanks, sq_dropship_bomber, sq_dropship_bomber_reverse], [])
    sleep_until(squads_dead([sq_fodder_near3, sq_fodder_far3, sq_fodder_far4, sq_fodder_far5, sq_pipe_shanks, sq_dropship_bomber, sq_dropship_bomber_reverse], []))
    place_squads([sq_servitor_catwalk, sq_servitor_final], [])
    sleep_until(squads_dead([sq_servitor_catwalk, sq_servitor_final], []))
    place_squads([sq_captain_boss], [])
    sleep_until(squads_dead([sq_captain_boss], []))
    ambush_done = true

def ambush_cleared():
    return ambush_done

# Every player of the party has been here (with one player: it has been here).
def passed():
    return sq_captain_boss_fake.area_passed()
