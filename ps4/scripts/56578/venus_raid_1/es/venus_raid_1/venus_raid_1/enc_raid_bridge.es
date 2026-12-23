# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_raid_1\venus_raid_1\enc_raid_bridge.es
#
# The bridge itself: the encounter of bridge_phase00, in the bundle
# enc_raid_bridge. Eighteen pieces of scenery, the door on the far side of the
# Templar's Well, which opens on the way down when the Templar is dead, and the Vex
# chest behind it, which is taken away a moment after somebody has opened it (the
# client says so with an incident of the chest's own). Not written: the hard-mode
# blocks, the nine to_bridge triggers and the bridge's kill volumes.
#
# It also counts the tries of the fights that begin of themselves the first time,
# with the party there already, and after a wipe only as the party comes back: a
# hard wipe sets the phase and the encounters it has used up again from nothing,
# and this one is in none of those phases.

@activity_bundle("enc_raid_bridge")
object o_raid_bridge_door
object treasure_chest_vex_1
incident_listener il_chest
static_array<object, 18> dynamic_object_candy
int tries_confluxes = 0
int tries_oracles = 0
int tries_atheon = 0
bool built = false           # the scenery and the door stand
bool party_is_here = false   # somebody stands in the Well (the root keeps it: ss_party_in_well)

# The corridor's phase builds it. A run that starts at a later one (a checkpoint) has not been
# there: then the root does as somebody stands in the Well, and the way down before it opens.
def begin():
    if built:
        return
    built = true
    for i in range(0, 18):
        dynamic_object_candy[i].create()
    o_raid_bridge_door.create()
    o_raid_bridge_door.set_device_position(0)

def open_door():
    begin()
    o_raid_bridge_door.set_device_position(1)
    treasure_chest_vex_1.create()
    sc_chest.wake()

script sc_chest():
    il_chest.bind_incident_name_hash("0x9C385120")
    sleep_until(il_chest.get_count() > 0, 0.5)
    sleep(1)
    treasure_chest_vex_1.delete_object()
