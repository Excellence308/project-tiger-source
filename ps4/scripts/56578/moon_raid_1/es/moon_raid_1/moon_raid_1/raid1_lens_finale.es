# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\moon_raid_1\moon_raid_1\raid1_lens_finale.es
#
# Crota, Son of Oryx: the encounter of raid1_lens_finale_phase, in the bundle of this
# name. The whole party stands at the crystal (the glyph around it), the crystal wakes,
# the room is shut for a moment and he gets up from his throne.
#
# While he lives nobody's health comes back by itself (ho_no_regen, the Presence of
# Crota) but at the chalice in the middle. He stands in the middle, comes to the right,
# goes back, comes to the left, and so on. Nothing but a sword kills him, and only while
# he is on his knees with his shield broken. The knee is in his character, but only a
# temperament switches it on (temper_shield_stun, see the README), so he has that from the
# start. What makes him immune when he gets up is his character's own doing. The swords
# are the Swordbearer's, who comes from the middle door again and again. In both towers a
# Boomer; Acolytes and Knights in the halls and chambers; Thrall and Cursed Thrall run for the crystal room from both
# sides. After every second sword two Ogres. The rooms are all held from the start, as
# one run of the original places them; each squad comes back on its own turn once it is
# gone, and none waits for another's (the turns and their seconds are ours).
#
# When a Guardian falls the Oversoul is called (his "meteor_strike", and the thing in
# the sky over him, which is a row of the root): shot down in time it does nothing, else
# everybody dies of it (ho_meteor_impact). When his patience ends he comes for the
# party and calls it again and again.
#
# From one run of the original: the seconds until he is placed, that the room stays shut
# after that, and how long he stays at a place.
#
# From the rows: the squads with their places, his three places and the enraged one
# (the objective's tasks), the timers by their names, the effects, the glyph, the
# chalice, the monitor over the whole room. The flow is the community's (Destinypedia,
# unverified). The counts and the other seconds, and that a fall is seen by the count of the
# monitor over the room, are ours: open values. Not written: perf_ultra_knight (its
# performances have no names in the rows), ho_no_radar, pm_meteor_test, the balcony's
# thrall (sq_thrall_upper) and the Gatekeepers (sq_knights_blue_*), which the community
# has for the hard raid.

@activity_bundle("raid1_lens_finale")
objective obj_ultra_knight
objective obj_knights_boomer
objective obj_initial_assault
objective obj_thrall_waves
objective obj_ogres_and_thrall
objective obj_enraged
squad sq_ultra_knight
squad_member sq_ultra_knight__boss
squad sq_knights_red_center
@member_counts({0x19C57E65: 2})
squad sq_knights_left_chamber
@member_counts({0x19C57E65: 2})
squad sq_knights_right_chamber
@member_counts({0x19C57E65: 3})
squad sq_acolytes_left_hall
@member_counts({0x19C57E65: 3})
squad sq_acolytes_left_hall_initial
@member_counts({0x19C57E65: 3})
squad sq_acolytes_right_hall
@member_counts({0x19C57E65: 3})
squad sq_acolytes_right_hall_initial
@member_counts({0x19C57E65: 3})
squad sq_acolytes_center
squad sq_knights_boomer_left
squad sq_knights_boomer_right
squad sq_knights_cleaver_left
squad sq_knights_cleaver_right
@member_counts([{0x4527C498: 5, 0x72C51822: 1}, {0x4527C498: 5, 0x72C51822: 1}, {0x4527C498: 5, 0x72C51822: 1}, {0x4527C498: 5, 0x72C51822: 1}, {0x4527C498: 5, 0x72C51822: 1}])
static_array<squad, 5> sq_thrall
squad sq_ogre_left
squad_member sq_ogre_left__cell_1
squad sq_ogre_right
squad_member sq_ogre_right__cell_1
hop_on ho_no_regen
hop_on ho_meteor_impact
object o_start_encounter_glyph
object o_health_chalice
trigger_volume tv_start_encounter_glyph
player_monitor pm_start_encounter_glyph bind(tv_start_encounter_glyph)
trigger_volume tv_wipe_monitor
player_monitor pm_wipe_monitor bind(tv_wipe_monitor)
timer start_encounter_timer
timer ultra_knight_enrage_timer
timer ultra_knight_position_timer
timer wave_duration
timer boomer_respawn_timer_left
timer boomer_respawn_timer_right
sequence au_wave_announce
encounter_handle moon_raid_1_audio
encounter_handle raid1_lens_hall
encounter_handle raid1_lens_council
int gather_seconds = 4     # everybody at the crystal for this long
int wait_seconds = 45      # a party that leaves somebody behind begins after this
int rise_seconds = 15      # from the start until he is placed: the throne first, in that run
int appear_seconds = 15    # ours: the longest the room waits for him to be reported once it may open
int shut_seconds = 9       # the room stays shut after that
int place_seconds = 60     # how long he stays at one place (the recorded position timer)
int first_sword = 25       # from the opening of the room to the first Swordbearer
int sword_seconds = 38     # how long a sword lasts from its bearer's death
int sword_cue_seconds = 3  # from his death to the cue's part for the sword (2.5 s in that run)
int between_swords = 14    # and from its end to the next Swordbearer
int boomer_seconds = 60
int wave_seconds = 26
int enrage_seconds = 540
int presence_seconds = 10  # ours: how often his presence is put on anew
int patience = 6           # swords he bears before he loses it
int oversoul_seconds = 12  # to shoot the Oversoul down
bool here = false          # the room is furnished
bool sealed = false        # the crystal room is shut (the root does it)
bool lit = false           # the crystal is awake (the root does it)
bool risen = false         # he has got up (the root breaks the throne)
int oversoul = 0           # 0 nothing, 1 called, 2 shot down, 3 it came down (root)
bool enraged = false
bool crota_dead = false
int swords = 0

# His entrance, as one run of the original orders it in both its tries.
command_script cs_entrance():
    scripted_sequence("0xEDC289E1")

command_script cs_oversoul():
    ability("spell_casting", "meteor_strike")

def furnish():
    here = true
    o_start_encounter_glyph.create()

def begin():
    sc_crota.wake()

def cleared():
    return crota_dead

def alive():
    return sq_ultra_knight__boss.is_alive()

def put(sq, row, task):
    sq.set_objective(row)
    sq.set_task(task)
    sq.respawn()

# A squad's turn has come: only a squad that is gone comes back.
def again(sq, row, task):
    if sq.alive_count() == 0:
        put(sq, row, task)

# Everybody stands at the crystal; it is awake while somebody does.
def gathered():
    seconds = 0
    waited = 0
    while seconds < gather_seconds and waited < wait_seconds:
        sleep(0.5)
        lit = pm_start_encounter_glyph.test_any_inside()
        if lit:
            waited = waited + 0.5
        if lit and pm_start_encounter_glyph.test_all_inside():
            seconds = seconds + 0.5
        else:
            seconds = 0

script sc_crota():
    gathered()
    lit = true
    sealed = true
    o_start_encounter_glyph.delete_object()
    raid1_lens_hall.leave()
    raid1_lens_council.leave()
    moon_raid_1_audio.crota()
    au_wave_announce.start()
    risen = true
    put(sq_knights_boomer_left, obj_knights_boomer, 0)
    put(sq_knights_boomer_right, obj_knights_boomer, 1)
    put(sq_acolytes_left_hall_initial, obj_initial_assault, 13)
    put(sq_acolytes_right_hall_initial, obj_initial_assault, 10)
    put(sq_acolytes_center, obj_initial_assault, 14)
    put(sq_knights_left_chamber, obj_initial_assault, 7)
    put(sq_knights_right_chamber, obj_initial_assault, 4)
    put(sq_acolytes_left_hall, obj_initial_assault, 11)
    put(sq_acolytes_right_hall, obj_initial_assault, 8)
    sleep(rise_seconds)
    sq_ultra_knight.activate_temperament("temper_shield_stun")    # without it he never kneels when his shield breaks
    put(sq_ultra_knight, obj_ultra_knight, 4)
    sleep(0.5)    # the original orders it 0.5 to 0.6 s after placing him
    sq_ultra_knight__boss.execute(cs_entrance())
    start_encounter_timer.reset(shut_seconds)
    start_encounter_timer.start()
    sleep_until(start_encounter_timer.is_expired(), 0.25)
    # slow to appear is not dead: the chalice and the swords wait for the client to report him (his squad's count, or his
    # own report). The wait ends by itself (ours), so a party is never left in the shut room.
    sleep_until_timeout(sq_ultra_knight.was_reported_alive(), appear_seconds)
    sc_presence.wake()
    o_health_chalice.create()
    o_health_chalice.set_device_position(1)
    sealed = false
    ultra_knight_enrage_timer.reset(enrage_seconds)
    ultra_knight_enrage_timer.start()
    sc_places.wake()
    sc_swords.wake()
    sc_waves.wake()
    sc_boomer_left.wake()
    sc_boomer_right.wake()
    sc_falls.wake()
    sc_rage.wake()
    sleep_until(not alive(), 0.25)
    crota_dead = true
    over()

def over():
    sc_presence.kill()
    sc_places.kill()
    sc_swords.kill()
    sc_waves.kill()
    sc_boomer_left.kill()
    sc_boomer_right.kill()
    sc_falls.kill()
    sc_rage.kill()
    oversoul = 0
    ultra_knight_enrage_timer.stop()
    ho_no_regen.clear_filter()
    moon_raid_1_audio.crota_dead()
    sleep(2)
    for sq in [sq_knights_red_center, sq_knights_left_chamber, sq_knights_right_chamber, sq_acolytes_left_hall, sq_acolytes_left_hall_initial, sq_acolytes_right_hall, sq_acolytes_right_hall_initial, sq_acolytes_center, sq_knights_boomer_left, sq_knights_boomer_right, sq_knights_cleaver_left, sq_knights_cleaver_right, sq_ogre_left, sq_ogre_right, sq_thrall[0], sq_thrall[1], sq_thrall[2], sq_thrall[3], sq_thrall[4]]:
        sq.kill()

# The middle, the right, the middle, the left.
# On once, not kept on: the chalice takes it off its bearer every 1.4 s (hosted runs, 27 and 28 December 2026), and kept
# on it came straight back, so nobody healed. Put on anew every so often for whoever was raised or gave the chalice on (ours).
script sc_presence():
    while true:
        ho_no_regen.set_all_players()
        sleep(presence_seconds)
        ho_no_regen.clear_filter()
        sleep(0.5)

script sc_places():
    places = [4, 3, 4, 2]
    at = 0
    while not enraged:
        ultra_knight_position_timer.reset(place_seconds)
        ultra_knight_position_timer.start()
        sleep_until(ultra_knight_position_timer.is_expired() or enraged, 0.5)
        if not enraged:
            at = (at + 1) % 4
            sq_ultra_knight.set_task(places[at])

script sc_swords():
    sleep(first_sword)
    while true:
        put(sq_knights_red_center, obj_initial_assault, 1)
        sleep(1)
        sleep_until(sq_knights_red_center.alive_count() == 0, 0.5)
        swords = swords + 1
        sleep(sword_cue_seconds)
        moon_raid_1_audio.sword_out()
        sleep(sword_seconds - sword_cue_seconds)
        moon_raid_1_audio.sword_gone()
        if swords % 2 == 0:
            sc_ogres.restart()
        sleep(between_swords)

script sc_ogres():
    au_wave_announce.start()
    put(sq_ogre_left, obj_ogres_and_thrall, 0)
    put(sq_ogre_right, obj_ogres_and_thrall, 0)

script sc_waves():
    turn = 0
    while true:
        wave_duration.reset(wave_seconds)
        wave_duration.start()
        sleep_until(wave_duration.is_expired(), 0.5)
        if turn == 0:
            again(sq_thrall[0], obj_thrall_waves, 0)
            again(sq_acolytes_right_hall, obj_initial_assault, 8)
        if turn == 1:
            again(sq_thrall[1], obj_thrall_waves, 1)
            again(sq_knights_left_chamber, obj_initial_assault, 7)
        if turn == 2:
            again(sq_thrall[2], obj_thrall_waves, 2)
            again(sq_acolytes_left_hall, obj_initial_assault, 11)
        if turn == 3:
            again(sq_thrall[3], obj_thrall_waves, 0)
            again(sq_thrall[4], obj_thrall_waves, 1)
        if turn == 4:
            again(sq_knights_right_chamber, obj_initial_assault, 4)
            again(sq_acolytes_center, obj_initial_assault, 14)
        turn = (turn + 1) % 5

script sc_boomer_left():
    while true:
        sleep(1)
        sleep_until(sq_knights_boomer_left.alive_count() == 0, 1)
        put(sq_knights_cleaver_left, obj_knights_boomer, 0)
        boomer_respawn_timer_left.reset(boomer_seconds)
        boomer_respawn_timer_left.start()
        sleep_until(boomer_respawn_timer_left.is_expired(), 1)
        put(sq_knights_boomer_left, obj_knights_boomer, 0)

script sc_boomer_right():
    while true:
        sleep(1)
        sleep_until(sq_knights_boomer_right.alive_count() == 0, 1)
        put(sq_knights_cleaver_right, obj_knights_boomer, 1)
        boomer_respawn_timer_right.reset(boomer_seconds)
        boomer_respawn_timer_right.start()
        sleep_until(boomer_respawn_timer_right.is_expired(), 1)
        put(sq_knights_boomer_right, obj_knights_boomer, 1)

# One Guardian less in the room than a moment ago.
script sc_falls():
    were = pm_wipe_monitor.get_count()
    while true:
        sleep(0.5)
        n = pm_wipe_monitor.get_count()
        if n < were and n > 0 and oversoul == 0:
            call_oversoul()
        were = n

def call_oversoul():
    sq_ultra_knight__boss.execute(cs_oversoul())
    oversoul = 1
    sleep_until(oversoul != 1, 0.25)
    if oversoul == 3:
        ho_meteor_impact.set_all_players()
        sleep(3)
        ho_meteor_impact.clear_filter()
    oversoul = 0

script sc_rage():
    sleep_until(ultra_knight_enrage_timer.is_expired() or swords > patience, 0.5)
    enraged = true
    sq_ultra_knight.set_task(0)
    while true:
        sleep(8)
        if oversoul == 0:
            call_oversoul()
        sleep(10)
