# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo\ambient_cosmo\bundle_96268dc5.es
#
# The Cosmodrome, slice set 88: ambient bundle 0x96268dc5, 11 groups, 13 squads, 2 patrol beacons.
# Generated (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad
# counts. Inferred from the row names: a group's squads take its objective and its monitor opens
# it. Ours: place on a player or after 20 s, and again once the whole group has been dead 120 s (a
# group with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's
# script. The beacons are there from the start, as the original's were in recorded missions of
# these areas (act_mars_m01_valley). They are the posts alone: what a player uses at one is the
# patrol's own (patrol_*).

@activity_bundle(0x96268dc5)
ambient_cosmo_group_1 amb_smpl_bigcave01
ambient_cosmo_group_1 amb_smpl_caveopening01
ambient_cosmo_group_1 amb_smpl_domecshed01
ambient_cosmo_group_1 amb_smpl_fallen_deltan01
ambient_cosmo_group_1 amb_smpl_hiveshore01
ambient_cosmo_group_2 amb_smpl_mainship01
ambient_cosmo_group_1 amb_smpl_pikes01
ambient_cosmo_group_2 amb_smpl_raspisland01
ambient_cosmo_group_1 amb_smpl_rockplateau01
ambient_cosmo_group_1 amb_smpl_shipnose01
ambient_cosmo_group_1 amb_smpl_southshore
static_array<object, 2> patrol_beacons

@startup()
script sc_patrol_beacons():
    patrol_beacons[0].create()
    patrol_beacons[1].create()
bool held = false  # a public event is on: nobody comes back before it is over
bool making_room = false

# A public event is about to start here (its bundle's script). The game has 40 enemies out at a time in an area (seen in the game), and
# the groups ask for more than that between them: the event's would wait until one of the others falls. So the groups with a
# player near them stay, and of the rest as many as make 5 squads; the others go, and come back after it.
def make_room():
    held = true
    groups = [amb_smpl_bigcave01, amb_smpl_caveopening01, amb_smpl_domecshed01, amb_smpl_fallen_deltan01, amb_smpl_hiveshore01, amb_smpl_mainship01, amb_smpl_pikes01, amb_smpl_raspisland01, amb_smpl_rockplateau01, amb_smpl_shipnose01, amb_smpl_southshore]
    staying = 0
    for group in groups:
        if group.reached():
            staying = staying + group.size()
    for group in groups:
        if not group.reached():
            staying = staying + group.size()
            if staying > 5:
                group.leaves()
    making_room = true

# They fade away; whoever is still there then is taken away.
script sc_makes_room():
    while true:
        sleep_until(making_room)
        making_room = false
        sleep(6)
        for group in [amb_smpl_bigcave01, amb_smpl_caveopening01, amb_smpl_domecshed01, amb_smpl_fallen_deltan01, amb_smpl_hiveshore01, amb_smpl_mainship01, amb_smpl_pikes01, amb_smpl_raspisland01, amb_smpl_rockplateau01, amb_smpl_shipnose01, amb_smpl_southshore]:
            group.is_gone()

def event_is_over():
    held = false

@startup()
script sc_ambient():
    amb_smpl_bigcave01.arm()
    amb_smpl_caveopening01.arm()
    amb_smpl_domecshed01.arm()
    amb_smpl_fallen_deltan01.arm()
    amb_smpl_hiveshore01.arm()
    amb_smpl_mainship01.arm()
    amb_smpl_pikes01.arm()
    amb_smpl_raspisland01.arm()
    amb_smpl_rockplateau01.arm()
    amb_smpl_shipnose01.arm()
    amb_smpl_southshore.arm()
    sc_amb_smpl_bigcave01.wake()
    sc_amb_smpl_caveopening01.wake()
    sc_amb_smpl_domecshed01.wake()
    sc_amb_smpl_fallen_deltan01.wake()
    sc_amb_smpl_hiveshore01.wake()
    sc_amb_smpl_mainship01.wake()
    sc_amb_smpl_pikes01.wake()
    sc_amb_smpl_raspisland01.wake()
    sc_amb_smpl_rockplateau01.wake()
    sc_amb_smpl_shipnose01.wake()
    sc_amb_smpl_southshore.wake()
    sc_makes_room.wake()

script sc_amb_smpl_bigcave01():
    sleep_until_timeout(amb_smpl_bigcave01.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    amb_smpl_bigcave01.start()
    while true:
        sleep_until(not held and amb_smpl_bigcave01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_bigcave01.start()

script sc_amb_smpl_caveopening01():
    sleep_until_timeout(amb_smpl_caveopening01.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    amb_smpl_caveopening01.start()
    while true:
        sleep_until(not held and amb_smpl_caveopening01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_caveopening01.start()

script sc_amb_smpl_domecshed01():
    sleep_until_timeout(amb_smpl_domecshed01.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    amb_smpl_domecshed01.start()
    while true:
        sleep_until(not held and amb_smpl_domecshed01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_domecshed01.start()

script sc_amb_smpl_fallen_deltan01():
    sleep_until_timeout(amb_smpl_fallen_deltan01.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    amb_smpl_fallen_deltan01.start()
    while true:
        sleep_until(not held and amb_smpl_fallen_deltan01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_fallen_deltan01.start()

script sc_amb_smpl_hiveshore01():
    sleep_until_timeout(amb_smpl_hiveshore01.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    amb_smpl_hiveshore01.start()
    while true:
        sleep_until(not held and amb_smpl_hiveshore01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_hiveshore01.start()

script sc_amb_smpl_mainship01():
    sleep_until_timeout(amb_smpl_mainship01.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    amb_smpl_mainship01.start()
    while true:
        sleep_until(not held and amb_smpl_mainship01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_mainship01.start()

script sc_amb_smpl_pikes01():
    sleep_until_timeout(amb_smpl_pikes01.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    amb_smpl_pikes01.start()
    while true:
        sleep_until(not held and amb_smpl_pikes01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_pikes01.start()

script sc_amb_smpl_raspisland01():
    sleep_until_timeout(amb_smpl_raspisland01.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    amb_smpl_raspisland01.start()
    while true:
        sleep_until(not held and amb_smpl_raspisland01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_raspisland01.start()

script sc_amb_smpl_rockplateau01():
    sleep_until_timeout(amb_smpl_rockplateau01.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    amb_smpl_rockplateau01.start()
    while true:
        sleep_until(not held and amb_smpl_rockplateau01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_rockplateau01.start()

script sc_amb_smpl_shipnose01():
    sleep_until_timeout(amb_smpl_shipnose01.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    amb_smpl_shipnose01.start()
    while true:
        sleep_until(not held and amb_smpl_shipnose01.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_shipnose01.start()

script sc_amb_smpl_southshore():
    sleep_until_timeout(amb_smpl_southshore.reached(), 20)  # open value, ours
    if held:
        sleep_until(not held)
    amb_smpl_southshore.start()
    while true:
        sleep_until(not held and amb_smpl_southshore.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_smpl_southshore.start()
