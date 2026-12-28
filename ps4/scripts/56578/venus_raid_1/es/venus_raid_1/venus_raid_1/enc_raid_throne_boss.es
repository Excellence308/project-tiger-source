# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_raid_1\venus_raid_1\enc_raid_throne_boss.es
#
# Atheon: the encounter of throne_phase02, in the bundle enc_raid_throne_boss,
# played in the Glass Throne's room (enc_raid_throne). He fights in the present,
# and every so often sends some of the party through time ("teleport_past" or
# "teleport_future", abilities his character has in this build). There a few Vex
# guard a relic, and Oracles sing, one and then pairs. Outside, Harpies come with
# their cloud, and somebody has to stand on the pillar of that time to open the
# way back. An Oracle heard to the end is the Prophecy of Doom: the party's death.
# With the last one gone everybody has Time's Vengeance for a while (ho_paradox on
# every player, and its other half on him): now he can be hurt. Then it begins
# again, until he falls or his patience runs out and the last Harpies come.
#
# From the rows: the squads, the members' names for the counts, the objectives and
# their tasks, the filters and effects by their names, the state machine, the
# Oracles (six a side). The flow is the community's (Destinypedia, unverified).
# The seconds, the counts, that the two times are drawn by lot and the length of
# his patience are ours: open values. Not written: the praetorians, the guards'
# objective, ho_lost_in_time, the effects on who is in the past or the future, the
# tiers, the action point.

@activity_bundle("enc_raid_throne_boss")
objective obj_ultra_minotaur
objective obj_harpy_missiles
objective obj_future_adds
objective obj_past_adds
squad sq_ultra_minotaur
squad_member sq_ultra_minotaur__boss
@member_counts({0x19C57E65: 2, 0x19C57E66: 1})
squad sq_future_adds
@member_counts({0x19C57E66: 3})
squad sq_past_adds
squad sq_harpy_cloud
squad_member sq_harpy_cloud__cloud
@member_counts([{0x017E9299: 3}, {0x017E9299: 3}, {0x017E9299: 3}, {0x017E9299: 3}])
static_array<squad, 4> sq_harpy_adds
@member_counts([{0x017E9299: 3}, {0x017E9299: 3}, {0x017E9299: 3}, {0x017E9299: 3}])
static_array<squad, 4> sq_harpy_enrage_adds
static_array<venus_raid_1_oracle, 6> ultra_minotaur_oracle_past
static_array<venus_raid_1_oracle, 6> ultra_minotaur_oracle_future
venus_raid_1_beam_relic relic_instance_past
venus_raid_1_beam_relic relic_instance_future
object minotaur_stimulus_cube
object o_dying_light_past
object o_dying_light_future
performance ultra_minotaur_state_machine
hop_on ho_paradox
hop_on ho_paradox_boss
hop_on ho_prophecy_of_doom
hop_on ho_player_in_present
object_filter of_all_players
object_filter of_paradox
object_filter of_boss
object_filter of_cleared
object_filter of_present
trigger_volume tv_present
trigger_volume tv_past
player_monitor pm_past bind(tv_past)
trigger_volume tv_future
player_monitor pm_future bind(tv_future)
timer ultra_minotaur_enrage_timer
encounter_handle enc_raid_throne
encounter_handle enc_raid_music
int enrage_seconds = 480   # his patience
int first_sending = 24     # from the start of the fight to the first sending
int oracle_seconds = 12    # what each Oracle is given
int vengeance_seconds = 30 # how long Time's Vengeance lasts
int stragglers_seconds = 15 # the gates stay open this long for who is late
int side_now = 0           # where the last ones were sent: 0 the past, 1 the future
bool heard = false         # an Oracle was, to the end
bool silenced = false      # all of them are gone
bool stormy = false
int vengeances = 0          # how often he has been Vengeance's
bool past_dark = false
bool future_dark = false
bool atheon_dead = false

command_script cs_send_past():
    ability("spell_casting", "teleport_past")

command_script cs_send_future():
    ability("spell_casting", "teleport_future")

def begin():
    sc_atheon.wake()

def cleared():
    return atheon_dead

def alive():
    return sq_ultra_minotaur__boss.is_alive()

script sc_atheon():
    of_cleared.clear()
    of_all_players.clear()
    of_all_players.add_all_players()
    of_paradox.clear()
    of_paradox.add_all_players()
    of_present.clear()
    of_present.add_all_players()
    of_present.keep_in(tv_present)
    of_boss.clear()
    of_boss.add(sq_ultra_minotaur__boss)
    ho_player_in_present.set_filter(of_present)
    sq_ultra_minotaur.set_objective(obj_ultra_minotaur)
    sq_ultra_minotaur.set_task(0)
    sq_ultra_minotaur.activate_temperament("temper_intro_act")
    sq_ultra_minotaur.place()
    sleep(9)
    minotaur_stimulus_cube.create()
    sleep(2)
    sq_ultra_minotaur.deactivate_temperament("temper_intro_act")
    sleep_until(alive(), 0.5)  # slow to appear is not dead: nothing goes on before he was seen standing
    ultra_minotaur_enrage_timer.reset(enrage_seconds)
    ultra_minotaur_enrage_timer.start()
    sc_sendings.wake()
    sc_enrage.wake()
    sleep_until(not alive(), 0.5)
    ultra_minotaur_enrage_timer.stop()
    sc_sendings.kill()
    sc_enrage.kill()
    sc_oracles.kill()
    sc_harpies.kill()
    for o in ultra_minotaur_oracle_past:
        o.vanish()
    for o in ultra_minotaur_oracle_future:
        o.vanish()
    ho_paradox_boss.clear_filter()
    sleep(1)
    for sq in sq_harpy_adds:
        sq.remove()
    for sq in sq_harpy_enrage_adds:
        sq.remove()
    sq_past_adds.remove()
    sq_future_adds.remove()
    atheon_dead = true
    calm()
    ho_paradox.clear_filter()
    relic_instance_past.drop()
    relic_instance_future.drop()

# side: 0 the past, 1 the future.
def oracles(side):
    if side == 0:
        return ultra_minotaur_oracle_past
    return ultra_minotaur_oracle_future

def away(side):
    if side == 0:
        return pm_past.test_any_inside()
    return pm_future.test_any_inside()

def relic(side):
    if side == 0:
        return relic_instance_past
    return relic_instance_future

def darken(side):
    if side == 0 and not past_dark:
        past_dark = true
        o_dying_light_past.create()
    if side == 1 and not future_dark:
        future_dark = true
        o_dying_light_future.create()

script sc_sendings():
    sleep(first_sending)
    while true:
        side_now = mathlib.random_int_inclusive(0, 1)
        enc_raid_throne.seal(0)
        enc_raid_throne.seal(1)
        relic_instance_past.drop()
        relic_instance_future.drop()
        sleep(1)
        if side_now == 0:
            send(sq_past_adds, obj_past_adds)
        else:
            send(sq_future_adds, obj_future_adds)
        relic(side_now).raise(side_now)
        if side_now == 0:
            sq_ultra_minotaur__boss.execute(cs_send_past())
        else:
            sq_ultra_minotaur__boss.execute(cs_send_future())
        sleep(1)
        enc_raid_throne.arm(side_now, false)
        storm()
        sleep(1)
        darken(side_now)
        sleep(5.5)
        # Nobody was sent (ours: nothing says what happens then): no Oracle sings to
        # an empty room, and nobody is doomed for it.
        if away(side_now):
            sc_oracles.restart()
            sleep(1)
            sleep_until(silenced or heard, 0.5)
            if heard:
                doom()
            else:
                vengeance()
        else:
            calm()
            sleep(9)
        sleep_until_timeout(not away(side_now), stragglers_seconds)

def send(sq, row):
    sq.set_objective(row)
    sq.set_task(0)
    sq.respawn()

# The storm over the throne, with its Harpies, for as long as some are away.
def storm():
    stormy = true
    ultra_minotaur_state_machine.start_performance("0xFB33A641", "0x3FE0B552")
    sq_harpy_cloud.place()
    ho_paradox.set_filter_once(of_cleared)
    ho_paradox_boss.set_filter_once(of_cleared)
    ho_prophecy_of_doom.set_filter_once(of_cleared)
    sc_harpies.restart()

def calm():
    if not stormy:
        return
    stormy = false
    sc_harpies.kill()
    sc_cloud_goes.wake()
    sleep(5)
    ultra_minotaur_state_machine.stop_performance()

# The last Harpies need their cloud until they are out of it.
script sc_cloud_goes():
    sleep(7)
    sq_harpy_cloud.remove()

script sc_harpies():
    obj_harpy_missiles.reset()     # their ways can be taken again
    turn = 0
    while true:
        sq = sq_harpy_adds[turn]
        sq.set_objective(obj_harpy_missiles)
        sq.set_task(turn)
        sq_harpy_cloud__cloud.drop_squad(sq)        # they are out about six seconds later
        turn = turn + 1
        if turn > 3:
            turn = 0
        sleep(12)

# One Oracle, then pairs.
script sc_oracles():
    heard = false
    silenced = false
    all = oracles(side_now)
    for o in all:
        o.unmark()
        o.seconds = oracle_seconds
    for i in range(0, 6):
        all[i].appear()
        if i == 1 or i == 3:
            sleep(2.5)
        else:
            sleep(5.5)
        if missed(all):
            heard = true
            return
    sleep_until(standing(all) == 0 or missed(all), 0.5)
    if missed(all):
        heard = true
    else:
        silenced = true

def standing(all):
    n = 0
    for o in all:
        if o.standing:
            n = n + 1
    return n

def missed(all):
    for o in all:
        if o.missed:
            return true
    return false

def vengeance():
    vengeances = vengeances + 1
    if vengeances > 1:
        enc_raid_music.atheon_weakens()
    ho_paradox.set_filter_once(of_paradox)
    ho_paradox_boss.set_filter_once(of_boss)
    sleep(11)
    calm()
    sleep(vengeance_seconds - 13)

def doom():
    for o in oracles(side_now):
        o.vanish()
    ho_prophecy_of_doom.set_filter_once(of_all_players)
    sleep(6)
    calm()

# His patience has run out: Harpies from everywhere, and no end of them.
script sc_enrage():
    sleep_until(ultra_minotaur_enrage_timer.is_expired())
    while true:
        for i in range(0, 4):
            sq = sq_harpy_enrage_adds[i]
            sq.set_objective(obj_harpy_missiles)
            sq.set_task(i)
            sq.respawn()
        sleep(10)
