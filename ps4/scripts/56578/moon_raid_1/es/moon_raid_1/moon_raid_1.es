# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\moon_raid_1\moon_raid_1.es
#
# Crota's End (world moon_raid_1; activities 15, 16, 620 and 624). The root declares
# the six phase rows of its bundle (4172849269 is the FNV-1 of "moon_raid_1") in the
# order the raid is played, and each phase is the mission file beside it. Authored for
# this project from the row names of the content export, what the content says of the
# objects and characters behind them, the order of the encounters in the reference
# notes and the community's description of the raid; it is not Bungie's script (see the
# README beside the scripts). The bundle lists the phases alphabetically; the order is
# ours, and the order of the triggers in the reference notes agrees with it.
#
#   moon_raid_1_mission1.esp  raid1_hellmouth_descent_phase  the Hellmouth
#   moon_raid_1_mission2.esp  raid1_abyss_maze_phase         the Abyss
#   moon_raid_1_mission3.esp  raid1_lens_bridge_phase        the bridge
#   moon_raid_1_mission4.esp  raid1_lens_hall_phase          the hall behind it
#   moon_raid_1_mission5.esp  raid1_lens_council_phase       Ir Yut, the Deathsinger
#   moon_raid_1_mission6.esp  raid1_lens_finale_phase        Crota
#
# The encounters are raid1_<name>.es, each in the bundle of the same name (the
# bundle hashes are the FNV-1 of those names).

@activity_bundle("moon_raid_1")
# The regions are the slice sets' own (FNV-1 of the names matched the export's
# region hashes: abyss is slice set 0, hellmouth_raid 16, lens 32).
@activity("moon_raid_1")
@start_slice("hellmouth_raid", "raid1_hellmouth_descent_phase")
@phase("raid1_hellmouth_descent_phase", "hellmouth_raid")
@phase("raid1_abyss_maze_phase", "abyss")
@phase("raid1_lens_bridge_phase", "lens")
@phase("raid1_lens_hall_phase", "lens")
@phase("raid1_lens_council_phase", "lens")
@phase("raid1_lens_finale_phase", "lens")

moon_raid_1_mission1 raid1_hellmouth_descent_phase
moon_raid_1_mission2 raid1_abyss_maze_phase
moon_raid_1_mission3 raid1_lens_bridge_phase
moon_raid_1_mission4 raid1_lens_hall_phase
moon_raid_1_mission5 raid1_lens_council_phase
moon_raid_1_mission6 raid1_lens_finale_phase
moon_raid_1_barriers barriers
moon_raid_1_crystal crystal
moon_raid_1_dark_lens dark_lens
encounter_handle raid1_lens_council
encounter_handle raid1_lens_finale

@startup()
script ss_moon_raid_1():
    print("script startup")
    c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.pregame)

# The two bosses' room is one, and what stands in it is the root's: the crystal, the
# throne, what shuts the crystal room and the Oversoul. The two encounters cannot reach
# it; they say what they need, and the root does it.
@startup()
script ss_crystal_room():
    sleep_until(raid1_lens_council.here or raid1_lens_finale.here, 0.5)
    crystal.raise()
    dark_lens.raise()
    barriers.raise()
    shut = false
    glass = false
    while true:
        want = raid1_lens_finale.sealed
        pane = raid1_lens_finale.sealed or raid1_lens_finale.risen
        if raid1_lens_council.here and not raid1_lens_finale.here:
            want = raid1_lens_council.sealed
            pane = not raid1_lens_council.silenced
        if want != shut:
            shut = want
            barriers.shut(shut)
        if pane != glass:
            glass = pane
            barriers.glass(glass)
        sleep(0.25)

@startup()
script ss_crota():
    risen = false
    lit = false
    ready = false
    while true:
        if raid1_lens_finale.risen != risen:
            risen = raid1_lens_finale.risen
            if risen:
                dark_lens.throne_builds()
            else:
                dark_lens.throne_lies()
        if raid1_lens_finale.lit != lit or raid1_lens_finale.here != ready:
            lit = raid1_lens_finale.lit
            ready = raid1_lens_finale.here
            if lit:
                crystal.wake_up()
            elif ready:
                crystal.ready()
            else:
                crystal.rest()
        sleep(0.25)

@startup()
script ss_crota_ends():
    while true:
        sleep_until(raid1_lens_finale.enraged or raid1_lens_finale.crota_dead, 0.25)
        if raid1_lens_finale.crota_dead:
            dark_lens.falls_silent()
        else:
            dark_lens.rages()
        sleep_until(not raid1_lens_finale.enraged and not raid1_lens_finale.crota_dead, 0.25)

# The Oversoul (raid1_lens_finale.oversoul: 0 nothing, 1 called, 2 shot down, 3 it came
# down). The finale asks for it and is told how it ended.
@startup()
script ss_oversoul():
    while true:
        sleep_until(raid1_lens_finale.oversoul == 1, 0.25)
        dark_lens.summon()
        seconds = 0
        while seconds < raid1_lens_finale.oversoul_seconds and dark_lens.standing() and raid1_lens_finale.oversoul == 1:
            sleep(0.25)
            seconds = seconds + 0.25
        if raid1_lens_finale.oversoul == 1:
            if dark_lens.standing():
                raid1_lens_finale.oversoul = 3
            else:
                raid1_lens_finale.oversoul = 2
        dark_lens.dismiss()
