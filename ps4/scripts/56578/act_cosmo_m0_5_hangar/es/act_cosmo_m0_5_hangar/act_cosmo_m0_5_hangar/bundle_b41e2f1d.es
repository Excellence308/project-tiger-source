# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\act_cosmo_m0_5_hangar\act_cosmo_m0_5_hangar\bundle_b41e2f1d.es
#
# The Ultra and the first three Vandal squads are the reinforcements seen in the live capture. The
# 56578 reference supplies the stagger and the task selections. The task hashes belong to this
# bundle's AI objective in the export.

@activity_bundle(0xb41e2f1d)
bool ultra_placed = false
bool sq_amb_fallen_ultra_cleared = false
bool never_sq_amb_fallen_ultra = false
bool placed_sq_amb_fallen_ultra = false
bool sq_amb_fallen_vandal_1_cleared = false
bool never_sq_amb_fallen_vandal_1 = false
bool placed_sq_amb_fallen_vandal_1 = false
bool sq_amb_fallen_vandal_2_cleared = false
bool never_sq_amb_fallen_vandal_2 = false
bool placed_sq_amb_fallen_vandal_2 = false
bool sq_amb_fallen_vandal_3_cleared = false
bool never_sq_amb_fallen_vandal_3 = false
bool placed_sq_amb_fallen_vandal_3 = false
objective obj_hangar_m0_5_fallen
object o_ultra_audio
squad sq_amb_fallen_ultra
squad sq_amb_fallen_vandal_1
squad sq_amb_fallen_vandal_2
squad sq_amb_fallen_vandal_3
int gen_sq_amb_fallen_ultra = 0
int gen_sq_amb_fallen_vandal_1 = 0
int gen_sq_amb_fallen_vandal_2 = 0
int gen_sq_amb_fallen_vandal_3 = 0

def place_group(squads):
    for sq in squads:
        sq.place()

def place_arrays(groups):
    for group in groups:
        for sq in group:
            sq.place()

def place_squads(squads, groups):
    place_group(squads)
    place_arrays(groups)

def group_dead(squads):
    for sq in squads:
        if sq.alive_count() > 0:
            return false
    return true

def arrays_dead(groups):
    for group in groups:
        for sq in group:
            if sq.alive_count() > 0:
                return false
    return true

def squads_dead(squads, groups):
    return group_dead(squads) and arrays_dead(groups)

# Place a group (single squads and arrays of squads) and wait for it to be dead.
def fight(squads, groups):
    place_squads(squads, groups)
    sleep_until(squads_dead(squads, groups))

# A boss killed before it is seen standing must not hang the phase: wait
# briefly for it to stand, then for it to fall.
def wait_fall(boss):
    sleep_until_timeout(boss.is_alive(), 30)  # open value: ours
    sleep_until(not boss.is_alive())

def begin_reinforcements():
    ultra_placed = false
    sq_amb_fallen_ultra_cleared = false
    sq_amb_fallen_vandal_1_cleared = false
    sq_amb_fallen_vandal_2_cleared = false
    sq_amb_fallen_vandal_3_cleared = false
    sc_reinforcements.wake()

def reset_vandal_waits():
    never_sq_amb_fallen_ultra = false
    gen_sq_amb_fallen_ultra = gen_sq_amb_fallen_ultra + 1
    placed_sq_amb_fallen_ultra = false
    never_sq_amb_fallen_vandal_1 = false
    gen_sq_amb_fallen_vandal_1 = gen_sq_amb_fallen_vandal_1 + 1
    placed_sq_amb_fallen_vandal_1 = false
    never_sq_amb_fallen_vandal_2 = false
    gen_sq_amb_fallen_vandal_2 = gen_sq_amb_fallen_vandal_2 + 1
    placed_sq_amb_fallen_vandal_2 = false
    never_sq_amb_fallen_vandal_3 = false
    gen_sq_amb_fallen_vandal_3 = gen_sq_amb_fallen_vandal_3 + 1
    placed_sq_amb_fallen_vandal_3 = false

def ultra_seen():
    return ultra_placed and sq_amb_fallen_ultra.was_reported_alive()

def ultra_dead():
    return sq_amb_fallen_ultra_cleared

def vandals_cleared():
    return sq_amb_fallen_vandal_1_cleared and sq_amb_fallen_vandal_2_cleared and sq_amb_fallen_vandal_3_cleared

script sc_reinforcements():
    o_ultra_audio.create()
    sleep(2.2)
    sq_amb_fallen_ultra_cleared = false
    never_sq_amb_fallen_ultra = false
    gen_sq_amb_fallen_ultra = gen_sq_amb_fallen_ultra + 1
    placed_sq_amb_fallen_ultra = true
    sq_amb_fallen_ultra.set_objective(obj_hangar_m0_5_fallen)
    sq_amb_fallen_ultra.set_task("0x56A597B9")
    sq_amb_fallen_ultra.place()
    watch_sq_amb_fallen_ultra.wake()
    ultra_placed = true
    o_ultra_audio.delete_object()
    sleep(5)
    sq_amb_fallen_vandal_1_cleared = false
    never_sq_amb_fallen_vandal_1 = false
    gen_sq_amb_fallen_vandal_1 = gen_sq_amb_fallen_vandal_1 + 1
    placed_sq_amb_fallen_vandal_1 = true
    sq_amb_fallen_vandal_1.set_objective(obj_hangar_m0_5_fallen)
    sq_amb_fallen_vandal_1.set_task("0x1CFA66C9")
    sq_amb_fallen_vandal_1.place()
    watch_never_sq_amb_fallen_vandal_1.wake()
    watch_sq_amb_fallen_vandal_1.wake()
    sleep(0.5)
    sq_amb_fallen_vandal_2_cleared = false
    never_sq_amb_fallen_vandal_2 = false
    gen_sq_amb_fallen_vandal_2 = gen_sq_amb_fallen_vandal_2 + 1
    placed_sq_amb_fallen_vandal_2 = true
    sq_amb_fallen_vandal_2.set_objective(obj_hangar_m0_5_fallen)
    sq_amb_fallen_vandal_2.set_task("0x1CFA66C9")
    sq_amb_fallen_vandal_2.place()
    watch_never_sq_amb_fallen_vandal_2.wake()
    watch_sq_amb_fallen_vandal_2.wake()
    sleep(1.3)
    sq_amb_fallen_vandal_3_cleared = false
    never_sq_amb_fallen_vandal_3 = false
    gen_sq_amb_fallen_vandal_3 = gen_sq_amb_fallen_vandal_3 + 1
    placed_sq_amb_fallen_vandal_3 = true
    sq_amb_fallen_vandal_3.set_objective(obj_hangar_m0_5_fallen)
    sq_amb_fallen_vandal_3.set_task("0x1CFA66C9")
    sq_amb_fallen_vandal_3.place()
    watch_never_sq_amb_fallen_vandal_3.wake()
    watch_sq_amb_fallen_vandal_3.wake()
    sleep(1.8)
    sq_amb_fallen_ultra.set_task("0x56A597B8")
    sleep(0.1)
    sq_amb_fallen_ultra.set_task("0x357DB49D")

# Stand-ins (ours; which actor/what completes this is not in our data). A squad is gone only after the client reported it alive
# (was_reported_alive(): a count above 0 for this placement; the placed roster does not count, and a 0 reported before the squad spawned is not a kill).
# Then it is gone when credited kills took alive_count() to 0, or when the client's own raw count reads 0, and either has held for 3 s (a squad that
# spawns in stages dips to 0 on the way: a count above 0 in that time starts the hold again; the host's alive_count() also follows the client's report,
# so a 0 alone cannot be told from a kill and both wait out the hold). A squad the client reported alive has no cap, for good.
# A squad the client has not reported alive 60 s after ITS placement is carried on: the wait ends with a script line naming it and returns 1;
# a squad reported 0 only (never above 0) counts as not reported alive. The 60 s are counted by a watcher thread per squad that is tied to the
# placement (see below), so a hard wipe and a new placement start them again. A boss is never carried on: it holds the mission and the
# log script names what it waits on every 60 s. sleep_until_gone_<squad>() returns 0 when the squad fell, 1 when it was carried on.
def squad_fell(sq):
    return sq.was_reported_alive() and (sq.alive_count() == 0 or sq.count_at_firing_area() == 0)

script watch_sq_amb_fallen_ultra():
    log_sq_amb_fallen_ultra.wake()
    while true:
        while not placed_sq_amb_fallen_ultra:
            sleep_until(placed_sq_amb_fallen_ultra)
        rc = sleep_until_gone_sq_amb_fallen_ultra()
        sq_amb_fallen_ultra_cleared = true
        done = gen_sq_amb_fallen_ultra
        while gen_sq_amb_fallen_ultra == done:
            sleep_until(gen_sq_amb_fallen_ultra != done)

def sleep_until_gone_sq_amb_fallen_ultra():
    while true:
        mine = gen_sq_amb_fallen_ultra
        while not sq_amb_fallen_ultra.was_reported_alive() and gen_sq_amb_fallen_ultra == mine:
            sleep_until(sq_amb_fallen_ultra.was_reported_alive() or gen_sq_amb_fallen_ultra != mine)
        if gen_sq_amb_fallen_ultra == mine:
            print("restoration: sq_amb_fallen_ultra was reported alive, waiting for it to fall")
            while gen_sq_amb_fallen_ultra == mine:
                sleep_until(squad_fell(sq_amb_fallen_ultra) or gen_sq_amb_fallen_ultra != mine)
                if gen_sq_amb_fallen_ultra == mine:
                    sleep_until_timeout(not squad_fell(sq_amb_fallen_ultra) or gen_sq_amb_fallen_ultra != mine, 3)
                    if gen_sq_amb_fallen_ultra == mine and squad_fell(sq_amb_fallen_ultra):
                        if sq_amb_fallen_ultra.count_at_firing_area() > 0:
                            print("restoration: sq_amb_fallen_ultra fell (credited kills held its alive count at 0 for 3 s)")
                        else:
                            print("restoration: sq_amb_fallen_ultra fell (its count held at 0 for 3 s)")
                        return 0

script log_sq_amb_fallen_ultra():
    while true:
        sleep(60)
        if placed_sq_amb_fallen_ultra and not sq_amb_fallen_ultra_cleared:
            if sq_amb_fallen_ultra.was_reported_alive():
                print("restoration: sq_amb_fallen_ultra was reported alive and has not fallen yet (no credited kills, no raw client count of 0 held for 3 s)")
            else:
                print("restoration: sq_amb_fallen_ultra has not been reported alive yet (a boss: no carry-on, the wait has no cap)")

script watch_sq_amb_fallen_vandal_1():
    log_sq_amb_fallen_vandal_1.wake()
    while true:
        while not placed_sq_amb_fallen_vandal_1:
            sleep_until(placed_sq_amb_fallen_vandal_1)
        rc = sleep_until_gone_sq_amb_fallen_vandal_1()
        sq_amb_fallen_vandal_1_cleared = true
        done = gen_sq_amb_fallen_vandal_1
        while gen_sq_amb_fallen_vandal_1 == done:
            sleep_until(gen_sq_amb_fallen_vandal_1 != done)

def sleep_until_gone_sq_amb_fallen_vandal_1():
    while true:
        mine = gen_sq_amb_fallen_vandal_1
        while not (sq_amb_fallen_vandal_1.was_reported_alive() or never_sq_amb_fallen_vandal_1) and gen_sq_amb_fallen_vandal_1 == mine:
            sleep_until(sq_amb_fallen_vandal_1.was_reported_alive() or never_sq_amb_fallen_vandal_1 or gen_sq_amb_fallen_vandal_1 != mine)
        if gen_sq_amb_fallen_vandal_1 == mine:
            if not sq_amb_fallen_vandal_1.was_reported_alive():
                print("restoration: the client never reported sq_amb_fallen_vandal_1 alive within 60 s of placing it, carrying on")
                return 1
            print("restoration: sq_amb_fallen_vandal_1 was reported alive, waiting for it to fall")
            while gen_sq_amb_fallen_vandal_1 == mine:
                sleep_until(squad_fell(sq_amb_fallen_vandal_1) or gen_sq_amb_fallen_vandal_1 != mine)
                if gen_sq_amb_fallen_vandal_1 == mine:
                    sleep_until_timeout(not squad_fell(sq_amb_fallen_vandal_1) or gen_sq_amb_fallen_vandal_1 != mine, 3)
                    if gen_sq_amb_fallen_vandal_1 == mine and squad_fell(sq_amb_fallen_vandal_1):
                        if sq_amb_fallen_vandal_1.count_at_firing_area() > 0:
                            print("restoration: sq_amb_fallen_vandal_1 fell (credited kills held its alive count at 0 for 3 s)")
                        else:
                            print("restoration: sq_amb_fallen_vandal_1 fell (its count held at 0 for 3 s)")
                        return 0

script watch_never_sq_amb_fallen_vandal_1():
    while true:
        sleep_until(placed_sq_amb_fallen_vandal_1)
        mine = gen_sq_amb_fallen_vandal_1
        waited = 0
        while placed_sq_amb_fallen_vandal_1 and gen_sq_amb_fallen_vandal_1 == mine and waited < 60 and not sq_amb_fallen_vandal_1.was_reported_alive():
            sleep(5)  # open value (ours): the step the 60 s are counted in (a placement wakes the thread, so a step never delays a restart)
            waited = waited + 5
        if placed_sq_amb_fallen_vandal_1 and gen_sq_amb_fallen_vandal_1 == mine and waited >= 60 and not sq_amb_fallen_vandal_1.was_reported_alive():
            never_sq_amb_fallen_vandal_1 = true
        sleep_until(gen_sq_amb_fallen_vandal_1 != mine)

script log_sq_amb_fallen_vandal_1():
    while true:
        sleep(60)
        if placed_sq_amb_fallen_vandal_1 and not sq_amb_fallen_vandal_1_cleared:
            if sq_amb_fallen_vandal_1.was_reported_alive():
                print("restoration: sq_amb_fallen_vandal_1 was reported alive and has not fallen yet (no credited kills, no raw client count of 0 held for 3 s)")
            else:
                print("restoration: sq_amb_fallen_vandal_1 has not been reported alive yet")

script watch_sq_amb_fallen_vandal_2():
    log_sq_amb_fallen_vandal_2.wake()
    while true:
        while not placed_sq_amb_fallen_vandal_2:
            sleep_until(placed_sq_amb_fallen_vandal_2)
        rc = sleep_until_gone_sq_amb_fallen_vandal_2()
        sq_amb_fallen_vandal_2_cleared = true
        done = gen_sq_amb_fallen_vandal_2
        while gen_sq_amb_fallen_vandal_2 == done:
            sleep_until(gen_sq_amb_fallen_vandal_2 != done)

def sleep_until_gone_sq_amb_fallen_vandal_2():
    while true:
        mine = gen_sq_amb_fallen_vandal_2
        while not (sq_amb_fallen_vandal_2.was_reported_alive() or never_sq_amb_fallen_vandal_2) and gen_sq_amb_fallen_vandal_2 == mine:
            sleep_until(sq_amb_fallen_vandal_2.was_reported_alive() or never_sq_amb_fallen_vandal_2 or gen_sq_amb_fallen_vandal_2 != mine)
        if gen_sq_amb_fallen_vandal_2 == mine:
            if not sq_amb_fallen_vandal_2.was_reported_alive():
                print("restoration: the client never reported sq_amb_fallen_vandal_2 alive within 60 s of placing it, carrying on")
                return 1
            print("restoration: sq_amb_fallen_vandal_2 was reported alive, waiting for it to fall")
            while gen_sq_amb_fallen_vandal_2 == mine:
                sleep_until(squad_fell(sq_amb_fallen_vandal_2) or gen_sq_amb_fallen_vandal_2 != mine)
                if gen_sq_amb_fallen_vandal_2 == mine:
                    sleep_until_timeout(not squad_fell(sq_amb_fallen_vandal_2) or gen_sq_amb_fallen_vandal_2 != mine, 3)
                    if gen_sq_amb_fallen_vandal_2 == mine and squad_fell(sq_amb_fallen_vandal_2):
                        if sq_amb_fallen_vandal_2.count_at_firing_area() > 0:
                            print("restoration: sq_amb_fallen_vandal_2 fell (credited kills held its alive count at 0 for 3 s)")
                        else:
                            print("restoration: sq_amb_fallen_vandal_2 fell (its count held at 0 for 3 s)")
                        return 0

script watch_never_sq_amb_fallen_vandal_2():
    while true:
        sleep_until(placed_sq_amb_fallen_vandal_2)
        mine = gen_sq_amb_fallen_vandal_2
        waited = 0
        while placed_sq_amb_fallen_vandal_2 and gen_sq_amb_fallen_vandal_2 == mine and waited < 60 and not sq_amb_fallen_vandal_2.was_reported_alive():
            sleep(5)  # open value (ours): the step the 60 s are counted in (a placement wakes the thread, so a step never delays a restart)
            waited = waited + 5
        if placed_sq_amb_fallen_vandal_2 and gen_sq_amb_fallen_vandal_2 == mine and waited >= 60 and not sq_amb_fallen_vandal_2.was_reported_alive():
            never_sq_amb_fallen_vandal_2 = true
        sleep_until(gen_sq_amb_fallen_vandal_2 != mine)

script log_sq_amb_fallen_vandal_2():
    while true:
        sleep(60)
        if placed_sq_amb_fallen_vandal_2 and not sq_amb_fallen_vandal_2_cleared:
            if sq_amb_fallen_vandal_2.was_reported_alive():
                print("restoration: sq_amb_fallen_vandal_2 was reported alive and has not fallen yet (no credited kills, no raw client count of 0 held for 3 s)")
            else:
                print("restoration: sq_amb_fallen_vandal_2 has not been reported alive yet")

script watch_sq_amb_fallen_vandal_3():
    log_sq_amb_fallen_vandal_3.wake()
    while true:
        while not placed_sq_amb_fallen_vandal_3:
            sleep_until(placed_sq_amb_fallen_vandal_3)
        rc = sleep_until_gone_sq_amb_fallen_vandal_3()
        sq_amb_fallen_vandal_3_cleared = true
        done = gen_sq_amb_fallen_vandal_3
        while gen_sq_amb_fallen_vandal_3 == done:
            sleep_until(gen_sq_amb_fallen_vandal_3 != done)

def sleep_until_gone_sq_amb_fallen_vandal_3():
    while true:
        mine = gen_sq_amb_fallen_vandal_3
        while not (sq_amb_fallen_vandal_3.was_reported_alive() or never_sq_amb_fallen_vandal_3) and gen_sq_amb_fallen_vandal_3 == mine:
            sleep_until(sq_amb_fallen_vandal_3.was_reported_alive() or never_sq_amb_fallen_vandal_3 or gen_sq_amb_fallen_vandal_3 != mine)
        if gen_sq_amb_fallen_vandal_3 == mine:
            if not sq_amb_fallen_vandal_3.was_reported_alive():
                print("restoration: the client never reported sq_amb_fallen_vandal_3 alive within 60 s of placing it, carrying on")
                return 1
            print("restoration: sq_amb_fallen_vandal_3 was reported alive, waiting for it to fall")
            while gen_sq_amb_fallen_vandal_3 == mine:
                sleep_until(squad_fell(sq_amb_fallen_vandal_3) or gen_sq_amb_fallen_vandal_3 != mine)
                if gen_sq_amb_fallen_vandal_3 == mine:
                    sleep_until_timeout(not squad_fell(sq_amb_fallen_vandal_3) or gen_sq_amb_fallen_vandal_3 != mine, 3)
                    if gen_sq_amb_fallen_vandal_3 == mine and squad_fell(sq_amb_fallen_vandal_3):
                        if sq_amb_fallen_vandal_3.count_at_firing_area() > 0:
                            print("restoration: sq_amb_fallen_vandal_3 fell (credited kills held its alive count at 0 for 3 s)")
                        else:
                            print("restoration: sq_amb_fallen_vandal_3 fell (its count held at 0 for 3 s)")
                        return 0

script watch_never_sq_amb_fallen_vandal_3():
    while true:
        sleep_until(placed_sq_amb_fallen_vandal_3)
        mine = gen_sq_amb_fallen_vandal_3
        waited = 0
        while placed_sq_amb_fallen_vandal_3 and gen_sq_amb_fallen_vandal_3 == mine and waited < 60 and not sq_amb_fallen_vandal_3.was_reported_alive():
            sleep(5)  # open value (ours): the step the 60 s are counted in (a placement wakes the thread, so a step never delays a restart)
            waited = waited + 5
        if placed_sq_amb_fallen_vandal_3 and gen_sq_amb_fallen_vandal_3 == mine and waited >= 60 and not sq_amb_fallen_vandal_3.was_reported_alive():
            never_sq_amb_fallen_vandal_3 = true
        sleep_until(gen_sq_amb_fallen_vandal_3 != mine)

script log_sq_amb_fallen_vandal_3():
    while true:
        sleep(60)
        if placed_sq_amb_fallen_vandal_3 and not sq_amb_fallen_vandal_3_cleared:
            if sq_amb_fallen_vandal_3.was_reported_alive():
                print("restoration: sq_amb_fallen_vandal_3 was reported alive and has not fallen yet (no credited kills, no raw client count of 0 held for 3 s)")
            else:
                print("restoration: sq_amb_fallen_vandal_3 has not been reported alive yet")
