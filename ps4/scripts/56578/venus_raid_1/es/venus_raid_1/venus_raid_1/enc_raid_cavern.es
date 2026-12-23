# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_raid_1\venus_raid_1\enc_raid_cavern.es
#
# The Gorgons' Labyrinth: the encounter of pit_phase01 and pit_phase00, in the
# bundle enc_raid_cavern. Eight Gorgons fly their paths, two chests stand in side
# rooms with open doors, and there is scenery. No Gorgon has to be killed: the
# party has to pass unseen. When one sees somebody the alarm sounds, the side
# rooms shut and whoever is still in one dies with them, and the gaze kills who
# it holds (the zone's effect, the root's ho_gaze_pit). A Gorgon that is killed in
# time comes back later, and every kill gives the others a shield. A chest that was
# opened is taken away a moment later, as the raid's other ones are.
#
# From the rows: the paths and how many points each has (the action point sets of
# build 56578's content), the shields, the doors, the kill volumes and the cue
# named for the detection. That eight patrol and four do not, and the seconds, are
# ours: open values. Not written: the third chest (reward_hidden), the monitors in
# the side rooms (their volumes are empty in the content), the trigger on the
# floor, the hard-mode block.

@activity_bundle("enc_raid_cavern")
static_array<venus_raid_1_harpy_patrol, 12> venus_raid_cavern_harpy_patrol
object reward_vault
object reward_obvious
object o_vault_door
object o_obvious_door
static_array<object, 20> dynamic_object_candy
sequence au_detection_cue
incident_listener il_obvious
incident_listener il_vault
trigger_volume kill_obvious
trigger_volume kill_vault
trigger_group t_kill_obvious bind(kill_obvious)
trigger_group t_kill_vault bind(kill_vault)
int gorgons = 8
int alarm_after = 1        # open value: seconds from being seen to the alarm
int shut_after = 2         # open value: from the alarm to the side rooms' end
bool party_is_down = false # the whole party stands before the door (the root says so)
bool furnished = false
bool alarm = false

# The points of each path, in the order of the array.
def path_points():
    return [6, 7, 5, 8, 7, 6, 6, 7, 9, 1, 1, 1]

def furnish():
    if furnished:
        return
    furnished = true
    for o in dynamic_object_candy:
        o.create()
    reward_obvious.create()
    reward_vault.create()
    o_obvious_door.create()
    o_obvious_door.set_device_position(1)
    o_vault_door.create()
    o_vault_door.set_device_position(1)
    t_kill_obvious.deactivate()
    t_kill_vault.deactivate()
    count = path_points()
    for i in range(0, gorgons):
        venus_raid_cavern_harpy_patrol[i].start(count[i])
    sc_watch.wake()
    sc_obvious.wake()
    sc_vault.wake()

script sc_obvious():
    il_obvious.bind_incident_name_hash("0xB24EF04A")
    sleep_until(il_obvious.get_count() > 0, 0.5)
    sleep(1)
    reward_obvious.delete_object()

script sc_vault():
    il_vault.bind_incident_name_hash("0xB24EF04B")
    sleep_until(il_vault.get_count() > 0, 0.5)
    sleep(1)
    reward_vault.delete_object()

# What one Gorgon sees or suffers, the others learn.
script sc_watch():
    while true:
        for i in range(0, gorgons):
            if not alarm and venus_raid_cavern_harpy_patrol[i].sees_somebody():
                alarm = true
                sc_alarm.wake()
            if venus_raid_cavern_harpy_patrol[i].killed:
                venus_raid_cavern_harpy_patrol[i].killed = false
                for k in range(0, gorgons):
                    if k != i and venus_raid_cavern_harpy_patrol[k].alive():
                        venus_raid_cavern_harpy_patrol[k].harden()
        sleep(0.5)

script sc_alarm():
    sleep(alarm_after)
    o_obvious_door.set_device_position(0)
    o_vault_door.set_device_position(0)
    au_detection_cue.start()
    sleep(shut_after)
    t_kill_obvious.activate()
    t_kill_vault.activate()
