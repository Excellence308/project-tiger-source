# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\strike_vampire\strike_vampire.es
#
# The Shadow Thief (world strike_vampire; activity 308 and the strike activities that name the
# same world). The root starts nothing of its own: it declares the eight phase rows of its bundle
# in the order they are played. Written from the rows of the content export, in the order of the
# later version of the strike (strike_oyster); the order inside a phase and every delay are
# stand-ins.
#
#   strike_vampire_mission1.esp  phase_launchtubes_main   the launch tubes: the gateway, the court and the bowl
#   strike_vampire_mission2.esp  phase_moonthrone_main    the throne: to the ketch, the boss and his guard
#   strike_vampire_mission3.esp  phase_moonbay_eye        the moon bay: to the eye, its guard and its boss
#   strike_vampire_mission4.esp  phase_moonbay_pretank    the moon bay: to the bay, the hall and the overlook
#   strike_vampire_mission5.esp  phase_moonbay_tank       the moon bay: kill the tank
#   strike_vampire_mission6.esp  phase_moonbay_chase      the moon bay: the chase to the depot
#   strike_vampire_mission7.esp  phase_moonbay_boss       the moon bay: kill the bay's boss
#   strike_vampire_mission8.esp  phase_moonbay_end        the end of the strike
#
# The encounters are the strike's own bundles, each in the file named for its bundle (the FNV-1 of
# the file name is the bundle's group id; the export's bundle names were recovered that way).

@activity_bundle("strike_vampire")
# The regions are the slice sets' own (FNV-1 of the names equals the region hashes: launchtubes is
# slice set 24, moonthrone 64, moonbay 56). A phase that holds no location row takes the moon
# bay's region (inferred from its name).
@activity("strike_vampire")
@start_slice("launchtubes", "phase_launchtubes_main")
@phase("phase_launchtubes_main", "launchtubes")
@phase("phase_moonthrone_main", "moonthrone")
@phase("phase_moonbay_eye", "moonbay")
@phase("phase_moonbay_pretank", "moonbay")
@phase("phase_moonbay_tank", "moonbay")
@phase("phase_moonbay_chase", "moonbay")
@phase("phase_moonbay_boss", "moonbay")
@phase("phase_moonbay_end", "moonbay")

strike_vampire_mission1 phase_launchtubes_main
strike_vampire_mission2 phase_moonthrone_main
strike_vampire_mission3 phase_moonbay_eye
strike_vampire_mission4 phase_moonbay_pretank
strike_vampire_mission5 phase_moonbay_tank
strike_vampire_mission6 phase_moonbay_chase
strike_vampire_mission7 phase_moonbay_boss
strike_vampire_mission8 phase_moonbay_end

@startup()
script ss_strike_vampire():
    print("script startup")
    c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.pregame)
