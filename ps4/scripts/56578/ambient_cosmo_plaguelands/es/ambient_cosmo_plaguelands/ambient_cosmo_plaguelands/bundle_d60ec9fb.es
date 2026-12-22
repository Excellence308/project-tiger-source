# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\ambient_cosmo_plaguelands\ambient_cosmo_plaguelands\bundle_d60ec9fb.es
#
# The Plaguelands, slice set 112: ambient bundle 0xd60ec9fb, 15 groups, 15 squads. Generated
# (tools/script-host/tools/story-gen/ambient.mjs). Row: the names, groups and squad counts.
# Inferred from the row names: a group's squads take its objective and its monitor opens it. Ours:
# place on a player or after 20 s, and again once the whole group has been dead 120 s (a group
# with a monitor row: and no player is in its volume). Open: both numbers. Not Bungie's script.

@activity_bundle(0xd60ec9fb)
ambient_cosmo_plaguelands_group_1 amb_simple_banners
ambient_cosmo_plaguelands_group_1 amb_simple_bridge
ambient_cosmo_plaguelands_group_1 amb_simple_containers
ambient_cosmo_plaguelands_group_1 amb_simple_foundry_inside
ambient_cosmo_plaguelands_group_1 amb_simple_foundry_outside
ambient_cosmo_plaguelands_group_1 amb_simple_foundry_sniper
ambient_cosmo_plaguelands_group_1 amb_simple_kings
ambient_cosmo_plaguelands_group_1 amb_simple_kings_out
ambient_cosmo_plaguelands_group_1 amb_simple_passthrough
ambient_cosmo_plaguelands_group_1 amb_simple_roof
ambient_cosmo_plaguelands_group_1 amb_simple_shack_back
ambient_cosmo_plaguelands_group_1 amb_simple_shack_side
ambient_cosmo_plaguelands_group_1 amb_simple_shack_sniper
ambient_cosmo_plaguelands_group_1 amb_simple_silo
ambient_cosmo_plaguelands_group_1 amb_simple_silo_low

@startup()
script sc_ambient():
    amb_simple_banners.arm()
    amb_simple_bridge.arm()
    amb_simple_containers.arm()
    amb_simple_foundry_inside.arm()
    amb_simple_foundry_outside.arm()
    amb_simple_foundry_sniper.arm()
    amb_simple_kings.arm()
    amb_simple_kings_out.arm()
    amb_simple_passthrough.arm()
    amb_simple_roof.arm()
    amb_simple_shack_back.arm()
    amb_simple_shack_side.arm()
    amb_simple_shack_sniper.arm()
    amb_simple_silo.arm()
    amb_simple_silo_low.arm()
    sc_amb_simple_banners.wake()
    sc_amb_simple_bridge.wake()
    sc_amb_simple_containers.wake()
    sc_amb_simple_foundry_inside.wake()
    sc_amb_simple_foundry_outside.wake()
    sc_amb_simple_foundry_sniper.wake()
    sc_amb_simple_kings.wake()
    sc_amb_simple_kings_out.wake()
    sc_amb_simple_passthrough.wake()
    sc_amb_simple_roof.wake()
    sc_amb_simple_shack_back.wake()
    sc_amb_simple_shack_side.wake()
    sc_amb_simple_shack_sniper.wake()
    sc_amb_simple_silo.wake()
    sc_amb_simple_silo_low.wake()

script sc_amb_simple_banners():
    sleep_until_timeout(amb_simple_banners.reached(), 20)  # open value, ours
    amb_simple_banners.start()
    while true:
        sleep_until(amb_simple_banners.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_banners.start()

script sc_amb_simple_bridge():
    sleep_until_timeout(amb_simple_bridge.reached(), 20)  # open value, ours
    amb_simple_bridge.start()
    while true:
        sleep_until(amb_simple_bridge.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_bridge.start()

script sc_amb_simple_containers():
    sleep_until_timeout(amb_simple_containers.reached(), 20)  # open value, ours
    amb_simple_containers.start()
    while true:
        sleep_until(amb_simple_containers.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_containers.start()

script sc_amb_simple_foundry_inside():
    sleep_until_timeout(amb_simple_foundry_inside.reached(), 20)  # open value, ours
    amb_simple_foundry_inside.start()
    while true:
        sleep_until(amb_simple_foundry_inside.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_foundry_inside.start()

script sc_amb_simple_foundry_outside():
    sleep_until_timeout(amb_simple_foundry_outside.reached(), 20)  # open value, ours
    amb_simple_foundry_outside.start()
    while true:
        sleep_until(amb_simple_foundry_outside.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_foundry_outside.start()

script sc_amb_simple_foundry_sniper():
    sleep_until_timeout(amb_simple_foundry_sniper.reached(), 20)  # open value, ours
    amb_simple_foundry_sniper.start()
    while true:
        sleep_until(amb_simple_foundry_sniper.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_foundry_sniper.start()

script sc_amb_simple_kings():
    sleep_until_timeout(amb_simple_kings.reached(), 20)  # open value, ours
    amb_simple_kings.start()
    while true:
        sleep_until(amb_simple_kings.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_kings.start()

script sc_amb_simple_kings_out():
    sleep_until_timeout(amb_simple_kings_out.reached(), 20)  # open value, ours
    amb_simple_kings_out.start()
    while true:
        sleep_until(amb_simple_kings_out.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_kings_out.start()

script sc_amb_simple_passthrough():
    sleep_until_timeout(amb_simple_passthrough.reached(), 20)  # open value, ours
    amb_simple_passthrough.start()
    while true:
        sleep_until(amb_simple_passthrough.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_passthrough.start()

script sc_amb_simple_roof():
    sleep_until_timeout(amb_simple_roof.reached(), 20)  # open value, ours
    amb_simple_roof.start()
    while true:
        sleep_until(amb_simple_roof.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_roof.start()

script sc_amb_simple_shack_back():
    sleep_until_timeout(amb_simple_shack_back.reached(), 20)  # open value, ours
    amb_simple_shack_back.start()
    while true:
        sleep_until(amb_simple_shack_back.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_shack_back.start()

script sc_amb_simple_shack_side():
    sleep_until_timeout(amb_simple_shack_side.reached(), 20)  # open value, ours
    amb_simple_shack_side.start()
    while true:
        sleep_until(amb_simple_shack_side.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_shack_side.start()

script sc_amb_simple_shack_sniper():
    sleep_until_timeout(amb_simple_shack_sniper.reached(), 20)  # open value, ours
    amb_simple_shack_sniper.start()
    while true:
        sleep_until(amb_simple_shack_sniper.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_shack_sniper.start()

script sc_amb_simple_silo():
    sleep_until_timeout(amb_simple_silo.reached(), 20)  # open value, ours
    amb_simple_silo.start()
    while true:
        sleep_until(amb_simple_silo.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_silo.start()

script sc_amb_simple_silo_low():
    sleep_until_timeout(amb_simple_silo_low.reached(), 20)  # open value, ours
    amb_simple_silo_low.start()
    while true:
        sleep_until(amb_simple_silo_low.back())  # dead 120 s (open value, ours); monitored: no player in its volume
        amb_simple_silo_low.start()
