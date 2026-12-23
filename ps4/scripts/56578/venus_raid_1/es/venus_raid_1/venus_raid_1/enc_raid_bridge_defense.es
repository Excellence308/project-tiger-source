# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_raid_1\venus_raid_1\enc_raid_bridge_defense.es
#
# The Confluxes: the encounter of bridge_phase01, in the bundle
# enc_raid_bridge_defense. Three stages: the centre Conflux, then the left and
# the right, then all three. In each, six lanes of Vex march on the Conflux of
# their side (squads sq_bridge_lvl<level>_<f, n or c>_<side>, far, near and
# centre by where they spawn, with a second set suffixed _1); a lane sends its
# level 0 squad twice, then level 1, then level 2, each once the last is all but
# dead. A Vex that reaches the block and stands there gives itself up to it, and
# a Conflux that takes too many is lost, and the party with it. Meanwhile
# Fanatics come one squad at a time (their deaths leave the mark: the hop-ons
# ho_death_stain and _alt, on the right and the left ones), a death squad comes
# for a party at either stair, and the Templar visits to cast his Ritual on who
# is marked (venus_raid_1_expulsion); the well in the middle cleanses
# (venus_raid_1_pit). After each stage he summons his legions: four rushes of
# Fanatics, left and right in turn, with Harpies and their cloud, and a Ritual
# at the end.
#
# From the rows: the squads, their counts (the packages' own, but for the Fanatics:
# two a squad and three a death squad are ours), the objectives and their tasks
# (0x82410C8E and 0x1FFD6593 of obj_raid_bridge_defense are the two stairs,
# 0x4CEFA751 the Harpies' and 0xBA938F06 the Fanatics'), the hop-ons and the
# filters named for them. The order and the names of the stages are the
# community's (Destinypedia, unverified). Which lane marches on which Conflux, the
# seconds, the limits and the temperaments' use are ours: open values.

@activity_bundle("enc_raid_bridge_defense")
objective obj_raid_bridge_defense
venus_raid_1_conflux venus_raid_defense_left
venus_raid_1_conflux venus_raid_defense_right
venus_raid_1_conflux_center venus_raid_defense_center
venus_raid_1_expulsion venus_raid_expulsion
venus_raid_1_pit venus_raid_pit_p1
encounter_handle enc_raid_music
squad sq_bridge_lvl0_f_left
squad sq_bridge_lvl0_f_right
squad sq_bridge_lvl0_n_left
squad sq_bridge_lvl0_n_right
squad sq_bridge_lvl0_c_left
squad sq_bridge_lvl0_c_right
squad sq_bridge_lvl1_f_left
squad sq_bridge_lvl1_f_right
squad sq_bridge_lvl1_n_left
squad sq_bridge_lvl1_n_right
squad sq_bridge_lvl1_c_left
squad sq_bridge_lvl1_c_right
squad sq_bridge_lvl2_f_left
squad sq_bridge_lvl2_f_right
squad sq_bridge_lvl2_n_left
squad sq_bridge_lvl2_n_right
squad sq_bridge_lvl2_c_left
squad sq_bridge_lvl2_c_right
squad sq_bridge_lvl0_f_left_1
squad sq_bridge_lvl0_f_right_1
squad sq_bridge_lvl0_n_left_1
squad sq_bridge_lvl0_n_right_1
squad sq_bridge_lvl0_c_left_1
squad sq_bridge_lvl0_c_right_1
squad sq_bridge_lvl1_f_left_1
squad sq_bridge_lvl1_f_right_1
squad sq_bridge_lvl1_n_left_1
squad sq_bridge_lvl1_n_right_1
squad sq_bridge_lvl1_c_left_1
squad sq_bridge_lvl1_c_right_1
squad sq_bridge_lvl2_f_left_1
squad sq_bridge_lvl2_f_right_1
squad sq_bridge_lvl2_n_left_1
squad sq_bridge_lvl2_n_right_1
squad sq_bridge_lvl2_c_left_1
squad sq_bridge_lvl2_c_right_1
@member_counts([{0xDFAD9F51: 2}, {0xDFAD9F51: 2}, {0x19C57E65: 2}, {0xDFAD9F51: 2}, {0xDFAD9F51: 2}])
static_array<squad, 5> sq_panic_left
@member_counts([{0xDFAD9F51: 2}, {0xDFAD9F51: 2}, {0xDFAD9F51: 2}, {0xDFAD9F51: 2}, {0xDFAD9F51: 2}])
static_array<squad, 5> sq_panic_right
squad sq_panic_harpy_left
squad sq_panic_harpy_right
@member_counts({0xDFAD9F51: 3})
squad sq_deathsquad_left
@member_counts({0xDFAD9F51: 3})
squad sq_deathsquad_right
squad sq_cloud
squad_member sq_cloud__storm
hop_on ho_death_stain
hop_on ho_death_stain_alt
hop_on ho_blast
object_filter self_destruct_filter
object_filter self_destruct_filter_alt
timer p_timer
trigger_volume tv_defense_deathsquad_left
player_monitor pm_defense_deathsquad_left bind(tv_defense_deathsquad_left)
trigger_volume tv_defense_deathsquad_right
player_monitor pm_defense_deathsquad_right bind(tv_defense_deathsquad_right)
int stages_done = 0
bool fighting = false        # a stage is on (the Fanatics, the death squads and the visits follow it)
bool conflux_lost = false
# Open values.
int most_marching = 20       # a lane waits while more would march at once
int wave_gap = 14            # seconds between two waves of a lane
int approach_seconds = 15    # a wave holds the ground before the Conflux, then goes for it
int stragglers = 3           # a stage is won with this many left of its last waves
int fanatic_gap = 17
int deathsquad_gap = 32
int visit_gap = 70
int no_wipe_after = 30       # a hard wipe has come by then: the last death starts it, and it takes about ten seconds

def begin():
    self_destruct_filter.clear()
    self_destruct_filter_alt.clear()
    for sq in sq_panic_right:
        self_destruct_filter.add(sq)
    for sq in sq_panic_left:
        self_destruct_filter_alt.add(sq)
    ho_death_stain.set_filter(self_destruct_filter)
    ho_death_stain_alt.set_filter(self_destruct_filter_alt)
    venus_raid_expulsion.arm()
    venus_raid_pit_p1.raise()
    venus_raid_defense_center.make()
    sc_defense.wake()
    sc_fanatics_left.wake()
    sc_fanatics_right.wake()
    sc_deathsquad_left.wake()
    sc_deathsquad_right.wake()
    sc_visits.wake()

def stage_done(n):
    return stages_done >= n

def lost():
    return conflux_lost

# The way every marching Vex goes: walking, straight at the Conflux. Four of the
# six temperaments have no known name; where they are from is in the README
# ("Values read from the run's own rows").
def march_orders(sq):
    sq.activate_temperament("0xE41EE95C")
    sq.activate_temperament("0x8ED36756")
    sq.activate_temperament("temper_always_walk")
    sq.activate_temperament("0x8FBE64B1")
    sq.activate_temperament("temper_combat_no_teleport_path")
    sq.activate_temperament("0x61902440")

def group_alive(squads):
    alive = 0
    for sq in squads:
        alive = alive + sq.alive_count()
    return alive

def group_remove(squads):
    for sq in squads:
        if sq.alive_count() > 0:
            sq.remove()

# One stage: the Confluxes to hold and the lanes that march on them, each a list
# of [Conflux, level 0 squad, level 1, level 2]; a lane sends the first twice.
# Returns once the last waves are down to a few, or a Conflux was lost.
def fight(confluxes, lanes):
    count = len(lanes)
    squads = []     # every squad of the stage, three to a lane
    marks = []      # the Conflux each marches on
    since = []      # seconds since its last wave (-1: none yet)
    sent = []       # waves each lane has sent
    waited = []     # seconds since each lane's last wave
    for n in range(0, count):
        sent[n] = 0
        waited[n] = wave_gap
        for k in range(0, 3):
            at = n * 3 + k
            squads[at] = lanes[n][k + 1]
            marks[at] = lanes[n][0]
            since[at] = -1
            march_orders(squads[at])
            marks[at].approach(squads[at])
    fighting = true
    while true:
        alive = group_alive(squads)
        for i in range(0, count * 3):
            if since[i] >= 0:
                since[i] = since[i] + 1
                if since[i] == approach_seconds:
                    marks[i].storm(squads[i])
                if since[i] > approach_seconds and squads[i].alive_count() > 0 and squads[i].count_at_firing_area() > 0:
                    marks[i].occupied = true
        for conflux in confluxes:
            if conflux.hold():
                fighting = false
                conflux_lost = true
                lose(squads)
                return
        to_come = 0
        for n in range(0, count):
            waited[n] = waited[n] + 1
            if sent[n] < 4:
                to_come = to_come + 1
                next = sent[n]
                last = next - 1
                if next < 1:
                    next = 1
                if last < 1:
                    last = 1
                quiet = sent[n] == 0 or lanes[n][last].alive_count() <= 1
                if quiet and waited[n] >= wave_gap and alive < most_marching - 2:
                    at = n * 3 + next - 1
                    marks[at].approach(squads[at])
                    squads[at].respawn()
                    since[at] = 0
                    sent[n] = sent[n] + 1
                    waited[n] = 0
                    alive = group_alive(squads)
        if to_come == 0 and alive <= stragglers:
            fighting = false
            group_remove(squads)
            return
        sleep(1)

# A Conflux is lost: its blast takes the whole party. The hard wipe that follows sets the phase up again before the wait here is
# over. Where none comes (D1_AH_HARD_WIPE is off, or somebody outlived the blast) the stage's Vex go.
def lose(squads):
    ho_blast.set_all_players()
    sleep(5)
    ho_blast.clear_filter()
    sleep(no_wipe_after)
    group_remove(squads)
    sleep(2)

# A stage, from its beginning again for as long as a Conflux of it is lost.
def stage(confluxes, lanes):
    conflux_lost = true
    while conflux_lost:
        conflux_lost = false
        for conflux in confluxes:
            conflux.defend()
        fight(confluxes, lanes)

# The Templar summons his legions: the Fanatics' rushes, left and right in turn.
# The storm lets a whole side out at once; they stand about seven seconds later.
def rush(squads, harpies):
    for sq in squads:
        sq.set_objective(obj_raid_bridge_defense)
        sq.set_task("0xBA938F06")
        sq_cloud__storm.drop_squad(sq)
    harpies.set_objective(obj_raid_bridge_defense)
    harpies.set_task("0x4CEFA751")
    harpies.activate_temperament("temper_always_move")
    harpies.respawn()

def left_rush():
    rush([sq_panic_left[0], sq_panic_left[1], sq_panic_left[2], sq_panic_left[3], sq_panic_left[4]], sq_panic_harpy_left)

def right_rush():
    rush([sq_panic_right[0], sq_panic_right[1], sq_panic_right[2], sq_panic_right[3], sq_panic_right[4]], sq_panic_harpy_right)

def legions():
    if stages_done == 0:
        enc_raid_music.legions()
    p_timer.reset(30)
    p_timer.start()
    sq_cloud.set_objective(obj_raid_bridge_defense)
    sq_cloud.set_task("0xBA938F06")
    sq_cloud.place()
    left_rush()
    sleep(9)
    right_rush()
    sleep(15)
    left_rush()
    sleep(15)
    right_rush()
    sleep(15)       # it goes when the last of them are out
    sq_cloud.remove()
    venus_raid_expulsion.arrive()
    venus_raid_expulsion.ritual()
    venus_raid_expulsion.depart()

script sc_defense():
    # The centre Conflux.
    sleep(2)
    stage([venus_raid_defense_center], [
        [venus_raid_defense_center, sq_bridge_lvl0_c_left, sq_bridge_lvl1_c_left, sq_bridge_lvl2_c_left],
        [venus_raid_defense_center, sq_bridge_lvl0_c_right, sq_bridge_lvl1_c_right, sq_bridge_lvl2_c_right],
        [venus_raid_defense_center, sq_bridge_lvl0_f_left_1, sq_bridge_lvl1_f_left_1, sq_bridge_lvl2_f_left_1],
        [venus_raid_defense_center, sq_bridge_lvl0_n_left_1, sq_bridge_lvl1_n_left_1, sq_bridge_lvl2_n_left_1],
        [venus_raid_defense_center, sq_bridge_lvl0_f_right_1, sq_bridge_lvl1_f_right_1, sq_bridge_lvl2_f_right_1],
        [venus_raid_defense_center, sq_bridge_lvl0_n_right_1, sq_bridge_lvl1_n_right_1, sq_bridge_lvl2_n_right_1]])
    venus_raid_defense_center.saved()
    sleep(1)
    venus_raid_defense_center.drop()
    legions()
    stages_done = 1
    # The left and the right.
    stage([venus_raid_defense_left, venus_raid_defense_right], [
        [venus_raid_defense_left, sq_bridge_lvl0_f_left, sq_bridge_lvl1_f_left, sq_bridge_lvl2_f_left],
        [venus_raid_defense_right, sq_bridge_lvl0_f_right, sq_bridge_lvl1_f_right, sq_bridge_lvl2_f_right],
        [venus_raid_defense_left, sq_bridge_lvl0_n_left, sq_bridge_lvl1_n_left, sq_bridge_lvl2_n_left],
        [venus_raid_defense_right, sq_bridge_lvl0_n_right, sq_bridge_lvl1_n_right, sq_bridge_lvl2_n_right],
        [venus_raid_defense_left, sq_bridge_lvl0_c_left_1, sq_bridge_lvl1_c_left_1, sq_bridge_lvl2_c_left_1],
        [venus_raid_defense_right, sq_bridge_lvl0_c_right_1, sq_bridge_lvl1_c_right_1, sq_bridge_lvl2_c_right_1]])
    venus_raid_defense_left.saved()
    venus_raid_defense_right.saved()
    sleep(1)
    venus_raid_defense_left.drop()
    venus_raid_defense_right.drop()
    legions()
    stages_done = 2
    # All three.
    stage([venus_raid_defense_left, venus_raid_defense_right, venus_raid_defense_center], [
        [venus_raid_defense_left, sq_bridge_lvl0_n_left, sq_bridge_lvl1_n_left, sq_bridge_lvl2_n_left],
        [venus_raid_defense_right, sq_bridge_lvl0_f_right, sq_bridge_lvl1_f_right, sq_bridge_lvl2_f_right],
        [venus_raid_defense_center, sq_bridge_lvl0_c_left, sq_bridge_lvl1_c_left, sq_bridge_lvl2_c_left],
        [venus_raid_defense_center, sq_bridge_lvl0_c_right, sq_bridge_lvl1_c_right, sq_bridge_lvl2_c_right],
        [venus_raid_defense_left, sq_bridge_lvl0_f_left, sq_bridge_lvl1_f_left, sq_bridge_lvl2_f_left],
        [venus_raid_defense_right, sq_bridge_lvl0_n_right, sq_bridge_lvl1_n_right, sq_bridge_lvl2_n_right]])
    venus_raid_defense_left.saved()
    venus_raid_defense_right.saved()
    venus_raid_defense_center.saved()
    sleep(1)
    venus_raid_defense_left.drop()
    venus_raid_defense_right.drop()
    venus_raid_defense_center.drop()
    legions()
    venus_raid_pit_p1.drop()
    stages_done = 3

# While a stage is on: a squad of Fanatics from either side, one of its first
# three at a time.
def fanatics(squads, first):
    while true:
        sleep_until(fighting, 1)
        sleep(first)
        while fighting:
            sq = squads[mathlib.random_int_never_highest_value(0, 3)]
            if sq.alive_count() == 0:
                sq.set_objective(obj_raid_bridge_defense)
                sq.set_task("0xBA938F06")
                sq.respawn()
            sleep(fanatic_gap)

script sc_fanatics_right():
    fanatics(sq_panic_right, 44)

script sc_fanatics_left():
    fanatics(sq_panic_left, 60)

# A death squad for a party that stands at a stair.
def deathsquad(sq, monitor, task):
    while true:
        sleep_until(fighting and monitor.test_any_inside(), 1)
        if sq.alive_count() == 0:
            sq.set_objective(obj_raid_bridge_defense)
            sq.set_task(task)
            sq.respawn()
        sleep(deathsquad_gap)

script sc_deathsquad_left():
    deathsquad(sq_deathsquad_left, pm_defense_deathsquad_left, "0x1FFD6593")

script sc_deathsquad_right():
    deathsquad(sq_deathsquad_right, pm_defense_deathsquad_right, "0x82410C8E")

# The Templar's visits during a stage. The first is his own: the raid's party sees
# him as the Confluxes wake.
script sc_visits():
    sleep_until(fighting, 1)
    venus_raid_expulsion.visit()
    while true:
        sleep(visit_gap - 40)
        if fighting:
            venus_raid_expulsion.visit()
