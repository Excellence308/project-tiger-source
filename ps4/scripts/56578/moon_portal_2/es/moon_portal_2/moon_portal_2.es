# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\moon_portal_2\moon_portal_2.es
#
# The Summoning Pits (world moon_portal_2; activity 307 and the strike activities that name the
# same world). The root starts nothing of its own: it declares the six phase rows of its bundle in
# the order of the number in their names. Written from the rows of the content export; the order
# inside a phase, the tasks and every delay are stand-ins.
#
#   moon_portal_2_mission1.esp  phase00  the upper citadel: to the hall and its door
#   moon_portal_2_mission2.esp  phase01  the hall: hold while the Ghost works
#   moon_portal_2_mission3.esp  phase02  down through the lower hall
#   moon_portal_2_mission4.esp  phase03  across the lower citadel
#   moon_portal_2_mission5.esp  phase04  Phogoth
#   moon_portal_2_mission6.esp  phase05  the end of the strike
#
# The encounters are the strike's own bundles, each in the file named for its bundle (the FNV-1 of
# the file name is the bundle's group id; the export's bundle names were recovered that way).

@activity_bundle("moon_portal_2")
# The regions are the slice sets' own (FNV-1 of the names equals the region hashes: hellmouth is
# slice set 16, lowercitadel 40; no name was found for slice sets 96 and 112). The start is slice
# set 16, as the activity table says.
@activity("moon_portal_2")
@start_slice("hellmouth")
@phase("phase00", 0x447E4EB5)
@phase("phase01", 0x447E4EB5)
@phase("phase02", 0x447E4EB5)
@phase("phase03", "lowercitadel")
@phase("phase04", 0xF25CEA8D)
@phase("phase05", 0xF25CEA8D)

moon_portal_2_mission1 phase00
moon_portal_2_mission2 phase01
moon_portal_2_mission3 phase02
moon_portal_2_mission4 phase03
moon_portal_2_mission5 phase04
moon_portal_2_mission6 phase05
encounter_handle bundle_62b032e4  # recorded sequences

@startup()
script ss_moon_portal_2():
    print("script startup")
    c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.pregame)

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(c_lifetime_script_utilities.get_lifetime_sensor().is_over())
    sleep(0.6)
    bundle_62b032e4.mns01_040_030_trigger._dialog_sequence.cue_start()

@startup()
script seq_cue_2():
    sleep_until(c_lifetime_script_utilities.get_lifetime_sensor().is_over())
    bundle_62b032e4.seq_music_ascent.cue_start()
# end of recorded sequences
