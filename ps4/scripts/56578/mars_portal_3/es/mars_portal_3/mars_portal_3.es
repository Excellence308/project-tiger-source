# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\mars_portal_3\mars_portal_3.es
#
# The Undying Mind (world mars_portal_3; activity 306 and the strike activities that name the same
# world). The root starts nothing of its own: it declares the six phase rows of its bundle in the
# order they are played. The order of the regions is that of the live capture of this strike (Xbox
# 360, build 51539); the order inside a phase and every delay are stand-ins.
#
#   mars_portal_3_mission1.esp  phase_lowergarden        the lower garden: its waves, the gate and the way up
#   mars_portal_3_mission2.esp  phase_uppergarden        the upper garden: the climb to its gate
#   mars_portal_3_mission3.esp  phase_upper_uppergarden  the top of the garden: the waves and the cyclops
#   mars_portal_3_mission4.esp  phase_hypogeum           into the Hypogeum
#   mars_portal_3_mission5.esp  phase_boss               the Undying Mind
#   mars_portal_3_mission6.esp  phase_end                the end of the strike
#
# The encounters are the strike's own bundles, each in the file named for its bundle (the FNV-1 of
# the file name is the bundle's group id; the export's bundle names were recovered that way).

@activity_bundle("mars_portal3_activity")
# The regions are the slice sets' own (FNV-1 of the names equals the region hashes: lowergarden is
# slice set 104, uppergarden 200, hypogeum 88). The capture starts in slice set 104.
@activity("mars_portal_3")
@start_slice("lowergarden", "phase_lowergarden")
@phase("phase_lowergarden", "lowergarden")
@phase("phase_uppergarden", "uppergarden")
@phase("phase_upper_uppergarden", "uppergarden")
@phase("phase_hypogeum", "hypogeum")
@phase("phase_boss", "hypogeum")
@phase("phase_end", "hypogeum")

mars_portal_3_mission1 phase_lowergarden
mars_portal_3_mission2 phase_uppergarden
mars_portal_3_mission3 phase_upper_uppergarden
mars_portal_3_mission4 phase_hypogeum
mars_portal_3_mission5 phase_boss
mars_portal_3_mission6 phase_end

# doors of the activity's own bundle that no phase holds (stand-in: opened at the start, never shut)
object o_lowergarden_door
encounter_handle bundle_26b38439  # recorded sequences

@startup()
script ss_mars_portal_3():
    print("script startup")
    o_lowergarden_door.create()
    o_lowergarden_door.set_device_position(1)
    c_lifetime_script_utilities.get_lifetime_sensor().set_state(e_activity_lifetime_state.pregame)

# recorded sequences (tools/strike-gen/sequences.tsv)
@startup()
script seq_cue_1():
    sleep_until(c_lifetime_script_utilities.get_lifetime_sensor().is_over())
    bundle_26b38439.mss03_030_070_trigger._dialog_sequence.cue_start()
# end of recorded sequences
