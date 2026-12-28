# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\moon_raid_1\moon_raid_1\raid1_lens_council.es
#
# Ir Yut, the Deathsinger: the encounter of raid1_lens_council_phase, in the bundle of
# this name. She stands in the crystal room, above the pit the party comes out of, and
# the room is shut (sealed; the barriers are rows of the root, which follows it).
#
# Two Knights kneel before the throne, Boomers and Knights hold the two towers. When the
# fight begins she begins her song, and when it is over so is everybody
# (song_seconds). Nothing hurts her at first: a Shrieker hangs in either hall from the
# start, a Wizard comes out on one side and later on the other (the moments are those of
# one run of the original), and with those four dead the room is open and she can
# be killed. All the while Acolytes and Knights come on both sides, and Thrall once the
# room is open. Who gets up to one of the halls has its own guards to deal with.
#
# From the rows: the squads with their places, the objectives and their tasks (sides,
# halls and the room have each their own), the triggers, the timer, the effect and its
# filter. Her two abilities are her character's ("root" and the one that kills). The flow
# is the community's (Destinypedia, unverified). The two Wizards' seconds are that run's;
# the counts, the other seconds, and that the timer is the song's, are ours: open values.
# Not written: sq_ogres, sq_ogre_acolytes, sq_red_knight, sq_intro_knight_left and _right (what the community has for the raid's
# last version).

@activity_bundle("raid1_lens_council")
objective obj_intro
objective obj_top_cleavers
objective obj_left_side
objective obj_right_side
objective obj_left_hall
objective obj_right_hall
objective obj_boss_room
squad sq_kneeling_knight_1
squad_member sq_kneeling_knight_1__cell_1
squad sq_kneeling_knight_2
squad_member sq_kneeling_knight_2__cell_1
@member_counts([{0x19C57E65: 3}, {0x19C57E65: 2}, {0x19C57E65: 3}])
static_array<squad, 3> sq_intro_acolytes
squad sq_intro_knight_1
squad sq_intro_knight_2
@member_counts({0x19C57E65: 1, 0x19C57E66: 0})
squad sq_intro_boomer_1
@member_counts({0x19C57E65: 1, 0x19C57E66: 0})
squad sq_intro_boomer_2
squad sq_top_cleaver_left
squad sq_top_cleaver_right
squad sq_left_wizard
squad_member sq_left_wizard__cell_1
squad sq_right_wizard
squad_member sq_right_wizard__cell_1
squad sq_turret_left
squad_member sq_turret_left__cell_1
squad sq_turret_right
squad_member sq_turret_right__cell_1
@member_counts({0x19C57E65: 3})
squad sq_left_acolytes_1
@member_counts({0x19C57E65: 3})
squad sq_left_acolytes_2
squad sq_left_cleaver_1
squad sq_left_cleaver_2
@member_counts({0x19C57E65: 3})
squad sq_right_acolytes_1
@member_counts({0x19C57E65: 3})
squad sq_right_acolytes_2
squad sq_right_cleaver_1
squad sq_right_cleaver_2
@member_counts({0x19C57E65: 2})
squad sq_left_hall_acolytes_1
@member_counts({0x19C57E65: 2})
squad sq_left_hall_acolytes_2
squad sq_left_hall_knight
squad sq_left_hall_cleaver_1
@member_counts({0x19C57E65: 2})
squad sq_right_hall_acolytes_1
@member_counts({0x19C57E65: 2})
squad sq_right_hall_acolytes_2
squad sq_right_hall_knight
squad sq_right_hall_cleaver_1
squad sq_boss
squad_member sq_boss__cell_1
squad sq_boss_knight_1
squad sq_boss_knight_2
@member_counts({0x19C57E65: 4})
squad sq_thrall_left_1
@member_counts({0x19C57E65: 4})
squad sq_thrall_left_2
@member_counts({0x19C57E65: 4})
squad sq_thrall_right_1
@member_counts({0x19C57E65: 4})
squad sq_thrall_right_2
hop_on ho_invulnerable
object_filter of_invulnerable
timer at_record_time
trigger_volume tv_start_encounter
player_trigger pt_start_encounter bind(tv_start_encounter)
trigger_volume tv_left_hall
player_trigger pt_left_hall bind(tv_left_hall)
trigger_volume tv_right_hall
player_trigger pt_right_hall bind(tv_right_hall)
encounter_handle moon_raid_1_audio
int song_seconds = 150     # from the first shot to the end of her song
int left_wizard_seconds = 31    # from the first shot, in one run of the original
int right_wizard_seconds = 43   # after the left one
int wave_seconds = 24
int thrall_seconds = 14
int crowded = 8            # no new Thrall while more than this many are left
bool here = false          # the room is furnished: the root puts the barriers up
bool sealed = true         # it is shut
bool started = false
bool silenced = false      # she is dead

command_script cs_root():
    ability("spell_casting", "root")

command_script cs_wipe():
    ability("spell_casting", "0x0E4F575F")

def furnish():
    here = true
    pt_start_encounter.reset()
    pt_left_hall.reset()
    pt_right_hall.reset()
    of_invulnerable.clear()
    of_invulnerable.add(sq_boss__cell_1)
    ho_invulnerable.set_filter(of_invulnerable)
    put(sq_boss, obj_boss_room, 0)
    put(sq_turret_left, obj_left_hall, 2)
    put(sq_turret_right, obj_right_hall, 2)
    sq_kneeling_knight_1.activate_temperament("temper_raid_idle")
    sq_kneeling_knight_2.activate_temperament("temper_raid_idle")
    put(sq_kneeling_knight_1, obj_intro, 0)
    put(sq_kneeling_knight_2, obj_intro, 0)
    put(sq_intro_knight_1, obj_intro, 9)
    put(sq_intro_knight_2, obj_intro, 10)
    put(sq_intro_boomer_1, obj_intro, 8)
    put(sq_intro_boomer_2, obj_intro, 7)
    for i in range(0, 3):
        put(sq_intro_acolytes[i], obj_intro, 11 + i)

def begin():
    sc_fight.wake()
    sc_left_hall.wake()
    sc_right_hall.wake()

def cleared():
    return silenced

# Crota's fight begins: who of hers still stands goes. In runs that kept many of these,
# hardly any of Crota's own squads came alive and his entrance never played: he was placed and never seen.
def leave():
    sc_left_hall.kill()
    sc_right_hall.kill()
    for sq in [sq_intro_acolytes[0], sq_intro_acolytes[1], sq_intro_acolytes[2], sq_kneeling_knight_1, sq_kneeling_knight_2, sq_intro_knight_1, sq_intro_knight_2, sq_intro_boomer_1, sq_intro_boomer_2, sq_top_cleaver_left, sq_top_cleaver_right, sq_left_wizard, sq_right_wizard, sq_turret_left, sq_turret_right, sq_left_acolytes_1, sq_left_acolytes_2, sq_left_cleaver_1, sq_left_cleaver_2, sq_right_acolytes_1, sq_right_acolytes_2, sq_right_cleaver_1, sq_right_cleaver_2, sq_left_hall_acolytes_1, sq_left_hall_acolytes_2, sq_left_hall_knight, sq_left_hall_cleaver_1, sq_right_hall_acolytes_1, sq_right_hall_acolytes_2, sq_right_hall_knight, sq_right_hall_cleaver_1, sq_boss_knight_1, sq_boss_knight_2, sq_thrall_left_1, sq_thrall_left_2, sq_thrall_right_1, sq_thrall_right_2]:
        sq.kill()

def put(sq, row, task):
    sq.set_objective(row)
    sq.set_task(task)
    sq.respawn()

# A squad's turn has come: only a squad that is gone comes back.
def again(sq, row, task):
    if sq.alive_count() == 0:
        put(sq, row, task)

# Somebody is out of the pit, and one of the two has noticed or is dead.
def roused():
    return sq_kneeling_knight_1.is_engaged() or sq_kneeling_knight_2.is_engaged() or sq_kneeling_knight_1.alive_count() == 0 or sq_kneeling_knight_2.alive_count() == 0

script sc_fight():
    sleep_until(pt_start_encounter.is_triggered() or pt_left_hall.is_triggered() or pt_right_hall.is_triggered(), 0.5)
    sleep_until(roused() or pt_left_hall.is_triggered() or pt_right_hall.is_triggered(), 0.5)
    started = true
    sq_kneeling_knight_1.deactivate_temperament("temper_raid_idle")
    sq_kneeling_knight_2.deactivate_temperament("temper_raid_idle")
    sc_song.wake()
    sc_sides.wake()
    sleep(left_wizard_seconds)
    put(sq_left_wizard, obj_left_side, 2)
    sleep(right_wizard_seconds)
    put(sq_right_wizard, obj_right_side, 4)
    sleep(2)
    sleep_until(guards() == 0, 0.5)
    sealed = false
    ho_invulnerable.clear_filter()
    put(sq_boss_knight_1, obj_boss_room, 1)
    put(sq_boss_knight_2, obj_boss_room, 1)
    sc_thrall.wake()
    sleep_until(sq_boss.alive_count() == 0, 0.25)
    silenced = true
    sc_song.kill()
    sc_sides.kill()
    sc_thrall.kill()
    at_record_time.stop()
    moon_raid_1_audio.song_ends()

# What keeps her safe.
def guards():
    return sq_turret_left.alive_count() + sq_turret_right.alive_count() + sq_left_wizard.alive_count() + sq_right_wizard.alive_count()

script sc_song():
    at_record_time.reset(song_seconds)
    at_record_time.start()
    sq_boss__cell_1.execute(cs_root())
    moon_raid_1_audio.song()
    sleep_until(at_record_time.is_expired(), 0.5)
    moon_raid_1_audio.song_ends()
    while true:
        sq_boss__cell_1.execute(cs_wipe())
        sleep(45)

# The two sides, by turns: no squad waits for another (one run of the original places left and right within seconds).
script sc_sides():
    turn = 0
    while true:
        if turn == 0:
            again(sq_left_acolytes_1, obj_left_side, 3)
            again(sq_right_acolytes_1, obj_right_side, 1)
        if turn == 1:
            again(sq_left_cleaver_1, obj_left_side, 1)
            again(sq_right_cleaver_1, obj_right_side, 2)
            again(sq_top_cleaver_left, obj_top_cleavers, 0)
            again(sq_top_cleaver_right, obj_top_cleavers, 1)
        if turn == 2:
            again(sq_left_acolytes_2, obj_left_side, 4)
            again(sq_right_acolytes_2, obj_right_side, 3)
        if turn == 3:
            again(sq_left_cleaver_2, obj_left_side, 1)
            again(sq_right_cleaver_2, obj_right_side, 2)
        turn = (turn + 1) % 4
        sleep(wave_seconds)

script sc_left_hall():
    sleep_until(started and pt_left_hall.is_triggered(), 0.5)
    put(sq_left_hall_acolytes_1, obj_left_hall, 0)
    put(sq_left_hall_knight, obj_left_hall, 1)
    sleep(6)
    put(sq_left_hall_acolytes_2, obj_left_hall, 3)
    put(sq_left_hall_cleaver_1, obj_left_hall, 2)

script sc_right_hall():
    sleep_until(started and pt_right_hall.is_triggered(), 0.5)
    put(sq_right_hall_acolytes_1, obj_right_hall, 0)
    put(sq_right_hall_knight, obj_right_hall, 1)
    sleep(6)
    put(sq_right_hall_acolytes_2, obj_right_hall, 3)
    put(sq_right_hall_cleaver_1, obj_right_hall, 2)

script sc_thrall():
    turn = 0
    while true:
        if turn == 0:
            put(sq_thrall_left_1, obj_boss_room, 2)
            put(sq_thrall_right_1, obj_boss_room, 2)
        else:
            put(sq_thrall_left_2, obj_boss_room, 2)
            put(sq_thrall_right_2, obj_boss_room, 2)
        turn = 1 - turn
        sleep(thrall_seconds)
        sleep_until(sq_thrall_left_1.alive_count() + sq_thrall_left_2.alive_count() + sq_thrall_right_1.alive_count() + sq_thrall_right_2.alive_count() <= crowded, 1)
