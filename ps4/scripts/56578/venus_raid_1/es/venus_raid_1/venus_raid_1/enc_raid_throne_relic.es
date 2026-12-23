# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_raid_1\venus_raid_1\enc_raid_throne_relic.es
#
# The Gatekeepers: the encounter of throne_phase01, in the bundle
# enc_raid_throne_relic, played in the Glass Throne's room (enc_raid_throne). A
# Hydra and four squads hold the present; he casts for Goblins as his run out.
# With him dead both pillars light. Whoever stands on one long enough opens the
# way to its time, where another Hydra and his guards hold a relic, and it has to
# come home. Outside, the past's and the future's Vex come at their pillar, wave
# after wave. As soon as a relic has been taken up a Conflux stands in the middle,
# and Praetorians march on it one after another. With both relics home the last
# three waves come out of both times and the present at once.
#
# From the rows: the squads, their counts per member (the packages' names for the
# members), the objectives and their tasks, the relics with the zone that counts
# them, the final pillar with its three tasks. The order of the fight is the
# community's (Destinypedia, unverified); which squad stands on which task when,
# how many come, and the seconds are ours: open values. Not written: the squads of
# the hard mode (the a03 to b05 sets, the reinforcements left over, the goblins of
# the future), the present's relic, the shared effects (ho_invincible,
# ho_dying_light and the like), the defence timer, the action points.

@activity_bundle("enc_raid_throne_relic")
objective obj_throne_future
objective obj_throne_past
objective obj_throne_present
static_array<squad, 4> sq_present_init
squad sq_present_hydra
squad_member sq_present_hydra__hydra
@member_counts({0x19C57E65: 2})
squad sq_present_goblin
@member_counts({0x19C57E65: 3})
squad sq_present_goblin_1
squad sq_present_cloud
squad_member sq_present_cloud__storm
@member_counts([{0x19C57E65: 2}, {0x19C57E65: 2}, {0x19C57E65: 2}, {0x19C57E65: 2}, {}, {}])
static_array<squad, 6> sq_future_present
@member_counts([{0x19C57E65: 1}, {0x19C57E65: 2}, {0x19C57E65: 2}, {0x19C57E65: 2}, {}, {}])
static_array<squad, 6> sq_past_present
squad sq_future_hydra
squad_member sq_future_hydra__hydra
@member_counts({0x19C57E65: 5})
squad sq_future_guards
static_array<squad, 6> sq_future_reinf
squad sq_past_hydra
squad_member sq_past_hydra__hydra
@member_counts({0x19C57E65: 2})
squad sq_past_guards
static_array<squad, 2> sq_past_minotaur
@member_counts([{0x19C57E65: 2}, {0x19C57E65: 2}, {}, {}, {}, {}])
static_array<squad, 6> sq_past_reinf
squad sq_past_cloud
squad_member sq_past_cloud__storm
squad past_warpgate
squad_member past_warpgate__gate
squad future_warpgate
squad_member future_warpgate__gate
squad sq_final_init_a00
squad sq_final_init_a01
squad sq_final_init_a02
squad sq_final_init_a03
squad sq_final_init_a04
squad sq_final_future_a00
squad sq_final_future_a01
squad sq_final_future_a02
squad sq_final_past_a00
squad sq_final_past_a01
squad sq_final_past_a02
squad sq_final_present_a00
squad sq_final_present_a01
squad sq_final_present_a02
venus_raid_1_beam_relic past_relic
venus_raid_1_beam_relic future_relic
venus_raid_1_conflux final_pillar
object o_dying_light_past
object o_dying_light_future
sequence defense_intro
hop_on ho_blast
trigger_volume tv_past
player_monitor pm_past bind(tv_past)
trigger_volume tv_future
player_monitor pm_future bind(tv_future)
encounter_handle enc_raid_throne
int summon_again = 38      # open value: seconds between two of the first Hydra's calls at least
int wave_after = 11        # open value: a pillar's next wave, after the last one's death
int relic_after = 4        # open value: a relic, after its keepers' death
int home_after = 3         # open value: its way shuts this long after a relic came home
int marchers = 2           # open value: Praetorians marching on the middle at once
int no_wipe_after = 30     # open value: a hard wipe has come by then
bool past_done = false
bool future_done = false
bool dark = false
bool defending = false
bool last_stand = false
int pillar_losses = 0
bool pillar_lost = false   # from the blast until the pillar stands again
bool gatekeepers_done = false

command_script cs_move():
    ability("teleport", "command_script")

command_script cs_call():
    ability("spell_casting", "0xEB7EFDD5")
    sleep(2)

def begin():
    sc_gatekeepers.wake()

def cleared():
    return gatekeepers_done

def send(sq, row, task):
    sq.set_objective(row)
    sq.set_task(task)
    sq.respawn()

# Out of a storm or a gate: they stand about six seconds later, out of a gate two.
def let_out(carrier, sq, row, task):
    sq.set_objective(row)
    sq.set_task(task)
    carrier.drop_squad(sq)

# A storm is one named member, and nothing refills it.
def storm(sq, row):
    sq.set_objective(row)
    sq.set_task(9)
    sq.place()

def standing(squads):
    n = 0
    for sq in squads:
        n = n + sq.alive_count()
    return n

script sc_gatekeepers():
    enc_raid_throne.door(true)
    sleep(2)
    posts = [6, 5, 2, 1]
    for i in range(0, 4):
        send(sq_present_init[i], obj_throne_present, posts[i])
    sc_present_hydra.wake()
    sc_fall_back.wake()
    sleep(1)
    storm(sq_present_cloud, obj_throne_present)
    sleep_until(sq_present_hydra__hydra.is_alive(), 0.5)  # slow to appear is not dead
    sleep_until(not sq_present_hydra__hydra.is_alive(), 0.5)
    # Both ways can be opened now.
    enc_raid_throne.arm(0, true)
    enc_raid_throne.arm(1, true)
    sc_past_pillar.wake()
    sc_future_pillar.wake()
    sleep(1)
    sc_past.wake()
    sc_future.wake()
    sc_middle.wake()
    sleep(8)
    sq_present_cloud.remove()
    sleep_until(past_done and future_done, 0.5)
    sleep(5)
    last_stand = true
    sc_last_stand.wake()

# The first Gatekeeper: he calls for Goblins, fights, and falls back to call again
# once they are all but gone.
script sc_present_hydra():
    sq_present_hydra.set_objective(obj_throne_present)
    sq_present_hydra.set_task(4)
    sq_present_hydra.place()
    sleep(1)
    sleep_until(sq_present_hydra__hydra.is_alive(), 0.5)
    while sq_present_hydra__hydra.is_alive():
        sq_present_hydra.activate_temperament("temper_freeze")
        sq_present_hydra.activate_temperament("temper_combat_no_fire")
        sq_present_hydra__hydra.execute(cs_call())
        sleep(1)
        let_out(sq_present_cloud__storm, sq_present_goblin, obj_throne_present, 0)
        sleep(6)
        sq_present_hydra.deactivate_temperament("temper_freeze")
        sq_present_hydra.deactivate_temperament("temper_combat_no_fire")
        sleep(1)
        sq_present_hydra__hydra.execute(cs_move())
        sleep(2)
        let_out(sq_present_cloud__storm, sq_present_goblin_1, obj_throne_present, 0)
        sleep(1)
        sq_present_hydra.set_task(3)
        sleep(summon_again - 11)
        sleep_until(standing([sq_present_goblin, sq_present_goblin_1]) < 2 or not sq_present_hydra__hydra.is_alive())
        if sq_present_hydra__hydra.is_alive():
            sq_present_hydra.set_task(4)
            sq_present_hydra__hydra.execute(cs_move())
            sleep(2)

# Two of the first squads give ground once half of each is dead.
script sc_fall_back():
    sleep_until_timeout(sq_present_init[0].alive_count() > 0 and sq_present_init[2].alive_count() > 0, 30)
    left = false
    right = false
    while not left or not right:
        if not left and sq_present_init[0].alive_count() < 3:
            left = true
            sq_present_init[0].set_task(7)
        if not right and sq_present_init[2].alive_count() < 3:
            right = true
            sq_present_init[2].set_task(3)
        sleep(1)

# What comes at the two pillars, outside: the next wave once the last is dead.
script sc_past_pillar():
    attack(0, [sq_past_present[0], sq_past_present[1], sq_past_present[2], sq_past_present[3]], obj_throne_present, 4)

script sc_future_pillar():
    attack(1, [sq_future_present[0], sq_future_present[1], sq_future_present[2], sq_future_present[3]], obj_throne_present, 8)

# The first wave is two squads, every other brings one more, up to all four.
def attack(side, squads, row, task):
    size = 2
    while not last_stand:
        for i in range(0, size):
            send(squads[i], row, task)
        sleep(5)
        sleep_until(standing(squads) == 0 or last_stand)
        if size < 4:
            size = size + 1
        sleep(wave_after)

script sc_past():
    sq_past_hydra.set_objective(obj_throne_past)
    sq_past_hydra.set_task(3)
    sq_past_hydra.place()
    sleep_until(sq_past_hydra__hydra.is_alive(), 0.5)  # nobody can reach him yet; slow to appear is not dead
    sleep_until(enc_raid_throne.opened(0), 0.5)
    clear_present()
    storm(sq_past_cloud, obj_throne_past)
    let_out(sq_past_cloud__storm, sq_past_minotaur[0], obj_throne_past, 6)
    send(sq_past_guards, obj_throne_past, 6)
    sleep(1)
    send(sq_past_reinf[0], obj_throne_past, 9)
    send(sq_past_reinf[1], obj_throne_past, 8)
    sleep(5)
    let_out(sq_past_cloud__storm, sq_past_minotaur[1], obj_throne_past, 6)
    sleep(6)
    sc_past_hydra.wake()
    sleep_until(not sq_past_hydra__hydra.is_alive() and standing([sq_past_guards, sq_past_minotaur[0], sq_past_minotaur[1]]) == 0)
    darken()
    sleep(relic_after)
    past_relic.raise(0)
    sleep_until(past_relic.taken and past_relic.home(), 0.5)
    past_relic.settle()
    sleep(home_after)
    enc_raid_throne.finish(0)
    sleep(3)
    for sq in sq_past_reinf:
        sq.remove()
    sq_past_cloud.remove()
    past_done = true

script sc_future():
    sq_future_hydra.set_objective(obj_throne_future)
    sq_future_hydra.set_task(4)
    sq_future_hydra.place()
    sleep_until(sq_future_hydra__hydra.is_alive(), 0.5)
    sleep_until(enc_raid_throne.opened(1), 0.5)
    clear_present()
    send(sq_future_guards, obj_throne_future, 5)
    sc_future_hydra.wake()
    sleep_until(not sq_future_hydra__hydra.is_alive() and sq_future_guards.alive_count() == 0)
    darken()
    sleep(relic_after)
    future_relic.raise(1)
    sleep(1)
    send(sq_future_reinf[2], obj_throne_future, 8)
    send(sq_future_reinf[3], obj_throne_future, 8)
    sleep_until(future_relic.taken and future_relic.home(), 0.5)
    future_relic.settle()
    sleep(home_after)
    enc_raid_throne.finish(1)
    sleep(3)
    for sq in sq_future_reinf:
        sq.remove()
    future_done = true

# The keepers inside move up as they are found.
script sc_past_hydra():
    sleep_until(sq_past_hydra.is_engaged() or not sq_past_hydra__hydra.is_alive())
    for task in [2, 1, 0]:
        sleep(6)
        if not sq_past_hydra__hydra.is_alive():
            return
        sq_past_hydra.set_task(task)

script sc_future_hydra():
    sleep_until(sq_future_hydra.is_engaged() or not sq_future_hydra__hydra.is_alive())
    sleep(1)
    sq_future_hydra.set_task(3)

# The first way that opens takes what is left of the present's first squads.
def clear_present():
    for sq in sq_present_init:
        if sq.alive_count() > 0:
            sq.kill()

def darken():
    if dark:
        return
    dark = true
    o_dying_light_past.create()
    o_dying_light_future.create()

# The Conflux in the middle, from the moment a relic is taken up.
script sc_middle():
    sleep_until(past_relic.taken or future_relic.taken, 0.5)
    defending = true
    storm(sq_present_cloud, obj_throne_present)
    final_pillar.defend()
    sleep(3)
    defense_intro.start()
    sc_guard.wake()
    sleep(10)
    squads = [sq_final_init_a00, sq_final_init_a01, sq_final_init_a02, sq_final_init_a03, sq_final_init_a04]
    turn = 0
    while not last_stand:
        if not pillar_lost and standing(squads) < marchers:
            march(squads[turn], sq_present_cloud__storm)
            turn = turn + 1
            if turn > 4:
                turn = 0
            sleep(8)
        else:
            sleep(1)

def march(sq, carrier):
    carrier.drop_squad(sq)
    sleep(1)
    final_pillar.march(sq)
    for name in ["0xE41EE95C", "0x8ED36756", "temper_always_walk", "0x8FBE64B1", "temper_combat_no_teleport_path", "0x61902440"]:
        sq.activate_temperament(name)

def all_marchers():
    return [sq_final_init_a00, sq_final_init_a01, sq_final_init_a02, sq_final_init_a03, sq_final_init_a04, sq_final_future_a00, sq_final_future_a01, sq_final_future_a02, sq_final_past_a00, sq_final_past_a01, sq_final_past_a02, sq_final_present_a00, sq_final_present_a01, sq_final_present_a02]

# Second by second: does one of them stand at the block. A Conflux that took too
# many is the party's death, and the hard wipe that follows sets the phase up again.
# Where none comes (D1_AH_HARD_WIPE is off, or somebody outlived the blast) who
# marches goes and the Conflux stands again.
script sc_guard():
    squads = all_marchers()
    while defending:
        for sq in squads:
            if sq.alive_count() > 0 and sq.count_at_firing_area() > 0:
                final_pillar.occupied = true
        if final_pillar.hold():
            pillar_losses = pillar_losses + 1
            pillar_lost = true
            ho_blast.set_all_players()
            sleep(5)
            ho_blast.clear_filter()
            sleep(no_wipe_after)
            for sq in squads:
                if sq.alive_count() > 0:
                    sq.remove()
            sleep(2)
            final_pillar.defend()
            pillar_lost = false
        sleep(1)

# Both relics are home: three waves, each out of both times and the present. All
# three again if the Conflux is lost under them.
script sc_last_stand():
    for sq in sq_past_present:
        sq.remove()
    for sq in sq_future_present:
        sq.remove()
    sleep(1)
    enc_raid_throne.show_gate(0)
    enc_raid_throne.show_gate(1)
    past_warpgate.place()
    future_warpgate.place()
    past = [sq_final_past_a00, sq_final_past_a01, sq_final_past_a02]
    future = [sq_final_future_a00, sq_final_future_a01, sq_final_future_a02]
    present = [sq_final_present_a00, sq_final_present_a01, sq_final_present_a02]
    held = false
    while not held:
        sleep_until(not pillar_lost, 1)
        losses = pillar_losses
        for i in range(0, 3):
            if pillar_losses == losses:
                sleep(2)
                march(past[i], past_warpgate__gate)
                march(future[i], future_warpgate__gate)
                march(present[i], sq_present_cloud__storm)
                sleep(5)
        sleep(2)
        sleep_until(standing(all_marchers()) == 0 or pillar_losses > losses)
        sleep(1.5)      # the guard counts once a second
        held = pillar_losses == losses
    defending = false
    final_pillar.drop()
    past_relic.drop()
    future_relic.drop()
    sleep(3)
    sq_present_cloud.remove()
    past_warpgate.remove()
    future_warpgate.remove()
    gatekeepers_done = true
