# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_raid_1\venus_raid_1\enc_raid_bridge_boss.es
#
# The Templar: the encounter of bridge_phase03, in the bundle
# enc_raid_bridge_boss. It starts as somebody takes up the relic. He stands at
# one of five places behind a shield (a hop-on on his squad, put on once) that
# only the relic breaks; meanwhile an Oracle sings and he casts his Ritual on who
# is marked, over and over, and his Goblins come. Without the shield he holds a
# Guardian fast (Detain) and wants away: a circle shows at another place, and ten
# seconds later he is there, shield and all, unless somebody stands in it. Kept
# from it, he calls Minotaurs and tries the next one, and all that time he can be
# hurt.
#
# From the rows: the places (obj_ultra_hydra[n], one firing area each, and the
# points of ps_ultra_hydra_teleport), the adds' tasks (five for the Goblins and
# five for the Minotaurs, one per place), the timers, the filters. The fight is
# the community's description (Destinypedia, unverified). The seconds, the
# counts of two and which adds come when are ours: open values, the enrage too.
# Not written: the snipers, the Oracles' second set (oracle_h) and the tiers.

@activity_bundle("enc_raid_bridge_boss")
objective obj_hydra_adds
static_array<objective, 5> obj_ultra_hydra
squad sq_ultra_hydra
squad_member sq_ultra_hydra__boss
@member_counts([{0x19C57E66: 2}, {0x19C57E66: 2}, {0x19C57E66: 2}, {0x19C57E66: 2}, {0x19C57E66: 2}])
static_array<squad, 5> sq_boss_adds
static_array<squad, 5> sq_minotaur_adds
static_array<venus_raid_1_teleport, 5> venus_raid_ultra_hydra_teleport
static_array<venus_raid_1_oracle, 6> oracle
hop_on ho_ultra_hydra_shield
object_filter of_ultra_hydra
object_filter of_cleared
object_filter of_target_filter
timer ultra_hydra_enrage_timer
timer teleport_timer
timer expulsion_timer
action_point ps_ultra_hydra_teleport
object o_raid_pit_secret
int enrage_seconds = 480
int expulsion_seconds = 20
int teleport_seconds = 10
int spot = 0                 # where he stands
bool shielded = false
bool fighting = false
bool enraged = false
bool templar_dead = false
int minotaurs_called = 0

command_script cs_teleport(place):
    point_targeted_ability("teleport", "command_script", ps_ultra_hydra_teleport, place)

command_script cs_ritual():
    ability("spell_casting", "expulsion")

command_script cs_detain():
    ability("spell_casting", "detain")

def begin():
    sc_templar.wake()

def cleared():
    return templar_dead

def alive():
    return sq_ultra_hydra__boss.is_alive()

def raise_shield():
    ho_ultra_hydra_shield.set_filter(of_ultra_hydra)
    sleep_until_timeout(ho_ultra_hydra_shield.is_active(), 5)
    # From now on it stays off once it is broken.
    ho_ultra_hydra_shield.set_filter_once(of_ultra_hydra)
    shielded = true

def stand_at(place):
    spot = place
    sq_ultra_hydra.set_objective(obj_ultra_hydra[place])
    sq_ultra_hydra.set_task(0)
    for sq in sq_boss_adds:
        sq.set_objective(obj_hydra_adds)
        sq.set_task(place)
    for sq in sq_minotaur_adds:
        sq.set_objective(obj_hydra_adds)
        sq.set_task(5 + place)

def calls_minotaurs():
    count = 2
    if minotaurs_called == 0:
        count = 1
    for i in range(0, count):
        sq_minotaur_adds[minotaurs_called].respawn()
        minotaurs_called = minotaurs_called + 1
        if minotaurs_called > 4:
            minotaurs_called = 0

# Without his shield: he tries for one place after another until nobody stands in
# his way.
def exposed():
    sq_ultra_hydra__boss.execute(cs_detain())
    ho_ultra_hydra_shield.set_filter(of_cleared)
    last = spot
    while alive():
        place = mathlib.random_int_never_highest_value(0, 5)
        while place == spot or place == last:
            place = mathlib.random_int_never_highest_value(0, 5)
        last = place
        here = venus_raid_ultra_hydra_teleport[place]
        of_target_filter.clear()
        of_target_filter.add_all_players()
        of_target_filter.remove(here.tv_teleport_area)
        teleport_timer.reset(teleport_seconds)
        teleport_timer.start()
        here.show()
        angry = false
        while alive() and not teleport_timer.is_expired():
            here.watch()
            if here.shown and not angry:
                angry = true
                sq_ultra_hydra.activate_temperament("temper_alternate_fire")
            sleep(0.5)
        if angry:
            sq_ultra_hydra.deactivate_temperament("temper_alternate_fire")
        blocked = here.stood_in()
        if not alive() or blocked:
            here.hide()
            if alive():
                calls_minotaurs()
                sleep(4)
        else:
            sq_ultra_hydra__boss.execute(cs_teleport(place))
            sleep(2)
            here.hide()
            stand_at(place)
            raise_shield()
            return

script sc_templar():
    of_ultra_hydra.clear()
    of_ultra_hydra.add(sq_ultra_hydra)
    of_cleared.clear()
    stand_at(0)
    sq_ultra_hydra.place()
    sleep(1)
    sq_ultra_hydra__boss.execute(cs_teleport(0))
    raise_shield()
    sleep(2)
    sq_ultra_hydra.activate_temperament("temper_freeze")
    sleep_until(alive(), 0.5)  # slow to appear is not dead: nothing goes on before he was seen standing
    fighting = true
    ultra_hydra_enrage_timer.reset(enrage_seconds)
    ultra_hydra_enrage_timer.start()
    sc_adds.wake()
    sc_rituals.wake()
    while alive():
        if shielded and not ho_ultra_hydra_shield.is_active():
            shielded = false
            exposed()
        sleep(0.5)
    fighting = false
    shielded = false
    teleport_timer.stop()
    expulsion_timer.stop()
    ultra_hydra_enrage_timer.stop()
    for o in oracle:
        o.vanish()
        o.unmark()
    for place in venus_raid_ultra_hydra_teleport:
        place.au_expulsion_cue.stop()
    sleep(5)
    for sq in sq_boss_adds:
        sq.remove()
    for sq in sq_minotaur_adds:
        sq.remove()
    o_raid_pit_secret.create()
    templar_dead = true

# His Goblins: three squads at once, the others after them; then the next in turn
# every few seconds.
script sc_adds():
    sq_boss_adds[0].respawn()
    sq_boss_adds[1].respawn()
    sq_boss_adds[3].respawn()
    turn = 2
    while true:
        sleep(8)
        if not fighting:
            return
        sq_boss_adds[turn].respawn()
        turn = turn + 1
        if turn > 4:
            turn = 0

# While he is shielded: an Oracle, and at the end of the timer his Ritual. When he
# is enraged every Oracle sings at once.
script sc_rituals():
    last = -1
    while true:
        sleep_until(shielded or not fighting, 0.5)
        if not fighting:
            return
        if not enraged and ultra_hydra_enrage_timer.is_expired():
            enraged = true
        for o in oracle:
            o.unmark()
        if enraged:
            for o in oracle:
                if not o.standing:
                    o.appear()
        else:
            k = mathlib.random_int_never_highest_value(0, 6)
            while k == last:
                k = mathlib.random_int_never_highest_value(0, 6)
            last = k
            if not oracle[k].standing:
                oracle[k].appear()
        expulsion_timer.reset(expulsion_seconds)
        expulsion_timer.start()
        sleep_until(expulsion_timer.is_expired() or not shielded, 0.5)
        if shielded and fighting:
            here = venus_raid_ultra_hydra_teleport[spot]
            sq_ultra_hydra__boss.execute(cs_ritual())
            here.au_expulsion_cue.start()
            sleep_until_timeout(not shielded, 6)
            here.au_expulsion_cue.stop()
            sleep_until_timeout(not shielded, 2)
        else:
            expulsion_timer.stop()
