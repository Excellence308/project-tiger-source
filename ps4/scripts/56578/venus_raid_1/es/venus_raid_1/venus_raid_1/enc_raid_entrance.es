# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\venus_raid_1\venus_raid_1\enc_raid_entrance.es
#
# The corridor behind the Vault's door: twenty pieces of scenery and the chest that
# waits there (reward_entrance). A chest somebody has opened is taken away a moment
# later; that it was, the client says with an incident of the chest's own. The
# bundle's own name is not known, so it is named by its group id; the file's name is
# ours. Not written: the hard mode's door and block, the kill volumes.

@activity_bundle(0x2E7A352E)
object reward_entrance
incident_listener il_chest
static_array<object, 20> dynamic_object_candy

def furnish():
    for i in range(0, 20):
        dynamic_object_candy[i].create()
    reward_entrance.create()
    sc_chest.wake()

script sc_chest():
    il_chest.bind_incident_name_hash("0xB24EF048")
    sleep_until(il_chest.get_count() > 0, 0.5)
    sleep(1)
    reward_entrance.delete_object()
