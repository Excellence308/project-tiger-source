# SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
# SPDX-License-Identifier: GPL-2.0-or-later
#
# es\moon_raid_1\moon_raid_1\raid1_lens_bridge.es
#
# The Bridge: the encounter of raid1_lens_bridge_phase, in the bundle of this name. A
# chasm, and on either side of it a plate with a totem to its left and right.
#
# While a Guardian stands on a plate the bridge grows, and both totems of that side
# wake: each has to have a Guardian by it (moon_raid_1_sentinel.esu). It stands as long
# as the plate is held. Then a Swordbearer comes from the top of the near side's stairs.
# He leaves his sword (his character does that, no row here is it), and only who carries
# it gets over: everybody else takes harm from the bridge (o_bridge_volume, the Bane of
# the Swordless; its effect asks for "has_sword" by itself). Over there a Gatekeeper
# meets him, whom nothing but the sword hurts. When he is dead the bridge falls, and it
# begins again for the next one. Once three are over they can hold the far plate and its
# totems for those who are left. When nobody is left behind, two Ogres come, and with
# them dead the way on is open.
#
# That takes six. A smaller party needs fewer hands (near_hands, far_hands): a totem
# nobody is left for sleeps, the far plate answers to fewer, and for one Guardian alone
# the bridge stands until it has been crossed. Ours: the raid itself asks for six.
#
# From the rows: the plates, the totems, the pieces, the squads with their places, the
# objectives and their tasks, the volumes. The flow is the community's (Destinypedia,
# unverified). The counts, the seconds, that the far plate answers to three and no
# fewer, and that the thrall of the cliff come as the bridge grows are ours: open
# values. The swords that lie on the far side (finale_sword) are only brought out for a
# Gatekeeper that outlived his sword. Not written: the last stand with all six of them,
# which the community has for the raid's last version (sq_final_*, obj_finale), the wall
# across the chasm (o_nutblocker), to_far_side_hop_on beyond keeping it off, sq_far_random, the
# statues, of_sword_crossed and pm_sword_crossed.

@activity_bundle("raid1_lens_bridge")
objective obj_nearside
objective obj_farside
squad sq_red_knight
static_array<squad, 4> sq_blue_knight
@member_counts({0x19C57E65: 1, 0x19C57E66: 1, 0x19C57E67: 1, 0x19C57E60: 1})
squad sq_cliff_thrall
@member_counts({0x19C57E65: 1, 0x19C57E66: 1, 0x19C57E67: 1})
squad sq_cliff_thrall_upper
@member_counts({0x19C57E65: 1, 0x19C57E66: 1, 0x19C57E67: 1})
squad sq_cliff_thrall_lower
@member_counts([{0x19C57E65: 3}, {0x19C57E65: 3}])
static_array<squad, 2> sq_near_lower_aco
@member_counts([{0x19C57E65: 5}, {0x19C57E65: 5}])
static_array<squad, 2> sq_near_lower_thrall
@member_counts({0x19C57E65: 2})
squad sq_near_lower_exploder
static_array<squad, 1> sq_near_lower_knight
@member_counts([{0x19C57E65: 3}, {0x19C57E65: 3}])
static_array<squad, 2> sq_near_upper_aco
@member_counts([{0x19C57E65: 5}, {0x19C57E65: 5}])
static_array<squad, 2> sq_near_upper_thrall
@member_counts({0x19C57E65: 2})
squad sq_near_upper_exploder
static_array<squad, 1> sq_near_upper_knight
@member_counts([{0x19C57E65: 5}, {0x19C57E65: 5}])
static_array<squad, 2> sq_near_mid_thrall
@member_counts([{0x19C57E65: 3}])
static_array<squad, 1> sq_near_mid_aco
@member_counts({0x19C57E65: 2})
squad sq_near_mid_exploder
@member_counts([{0x19C57E65: 3}, {0x19C57E65: 3}])
static_array<squad, 2> sq_far_left_aco
@member_counts([{0x19C57E65: 5}, {0x19C57E65: 5}])
static_array<squad, 2> sq_far_left_thrall
static_array<squad, 1> sq_far_left_knight
squad sq_far_left_wizard
@member_counts([{0x19C57E65: 3}, {0x19C57E65: 3}])
static_array<squad, 2> sq_far_right_aco
@member_counts([{0x19C57E65: 5}, {0x19C57E65: 5}])
static_array<squad, 2> sq_far_right_thrall
static_array<squad, 1> sq_far_right_knight
squad sq_far_right_wizard
@member_counts([{0x19C57E65: 3}])
static_array<squad, 1> sq_far_mid_aco
@member_counts([{0x19C57E65: 5}, {0x19C57E65: 5}])
static_array<squad, 2> sq_far_mid_thrall
static_array<squad, 1> sq_far_mid_knight
squad sq_boss_left
squad sq_boss_right
static_array<object, 8> finale_sword
moon_raid_1_lens_sigil specops_lens_sigil
moon_raid_1_lens_sigil_far specops_lens_sigil_far
moon_raid_1_lens_bridge_segments specops_lens_bridge
moon_raid_1_sentinel specops_bridge_sentinel_1
moon_raid_1_sentinel specops_bridge_sentinel_2
moon_raid_1_sentinel specops_bridge_sentinel_3
moon_raid_1_sentinel specops_bridge_sentinel_4
object no_crystal1_hill
object no_crystal2_hill
object no_crystal3_hill
object no_crystal4_hill
object o_bridge_poison
object o_bridge_volume
trigger_volume tv_near_side
player_monitor pm_near_side bind(tv_near_side)
trigger_volume tv_bridge_crossed
player_monitor pm_bridge_crossed bind(tv_bridge_crossed)
trigger_volume tv_bridge_gravity
trigger_group to_bridge_gravity bind(tv_bridge_gravity)
trigger_volume tv_far_side_hop_on
trigger_group to_far_side_hop_on bind(tv_far_side_hop_on)
int piece_seconds = 3      # what each of the bridge's seven pieces takes
int step_off_seconds = 2   # who leaves a plate for less has not left it
int off_it_seconds = 5     # from the Gatekeeper's death until the bridge falls: he may die at its end
int fallen_seconds = 6     # from the bridge's fall until a plate builds again
int sword_seconds = 40     # after so long without anybody over there with it the next one comes
int on_it_seconds = 6      # from one side's ground to the other's over the bridge's end: no longer
int gone_seconds = 30      # who isn't on either side for so long (dead, or left) no longer counts as a hand
int near_wave_seconds = 22
int far_wave_seconds = 20
int crowded = 9            # no new wave while more than this many are left on a side
bool stands = false        # the bridge does
bool spent = false         # it has to fall
bool across = false        # nobody is left on the near side
bool cleared_out = false
int crossings = 0
int arrivals = 0           # so many have come over the bridge
int climbed = 0
int party = 0              # so many Guardians there are

def furnish():
    to_far_side_hop_on.deactivate()
    to_bridge_gravity.activate()
    specops_lens_sigil.raise()
    specops_lens_sigil_far.raise()
    specops_lens_bridge.raise()
    specops_bridge_sentinel_1.raise()
    specops_bridge_sentinel_2.raise()
    specops_bridge_sentinel_3.raise()
    specops_bridge_sentinel_4.raise()

# Whoever leaves the far side without a sword dies of it (to_far_side_hop_on), unless this
# is off; it is on by itself. The parts behind the bridge say so again: a run that begins
# at one of them has not been here.
def behind():
    to_far_side_hop_on.deactivate()
    # who is left here goes, so that nobody adds to the next fights' crowd (raid1_lens_council.leave)
    for sc in [sc_near_waves, sc_far_waves, sc_swords, sc_arrivals, sc_gatekeepers]:
        sc.kill()
    for sq in [sq_red_knight, sq_cliff_thrall, sq_cliff_thrall_upper, sq_cliff_thrall_lower, sq_near_lower_exploder, sq_near_upper_exploder, sq_near_mid_exploder, sq_far_left_wizard, sq_far_right_wizard, sq_boss_left, sq_boss_right]:
        sq.remove()
    for row in [sq_blue_knight, sq_near_lower_aco, sq_near_lower_thrall, sq_near_lower_knight, sq_near_upper_aco, sq_near_upper_thrall, sq_near_upper_knight, sq_near_mid_thrall, sq_near_mid_aco, sq_far_left_aco, sq_far_left_thrall, sq_far_left_knight, sq_far_right_aco, sq_far_right_thrall, sq_far_right_knight, sq_far_mid_aco, sq_far_mid_thrall, sq_far_mid_knight]:
        for sq in row:
            sq.remove()

def begin():
    sc_party.wake()
    sc_bridge.wake()
    sc_totems.wake()
    sc_swords.wake()
    sc_arrivals.wake()
    sc_gatekeepers.wake()
    sc_near_waves.wake()
    sc_far_waves.wake()
    sc_last.wake()

def cleared():
    return cleared_out

def near():
    return pm_near_side.get_count()

def far():
    return pm_bridge_crossed.get_count()

def near_held():
    return specops_lens_sigil.occupied()

def far_held():
    return far() >= far_hands() and specops_lens_sigil_far.occupied()

# So many hold a side: the plate and its totems, three with six in the party. With five or
# fewer there is always somebody left to cross.
def near_hands():
    if party >= 5:
        return 3
    if party >= 3:
        return 2
    return 1

def far_hands():
    if party >= 6:
        return 3
    if party >= 4:
        return 2
    return 1

# Who is on the bridge is on neither side for a moment. A bridge that stands keeps the rule
# it was built under: somebody who gets up again does not bring it down.
script sc_party():
    fewer = 0
    most = 0
    while not across:
        now = near() + far()
        if now > most:
            most = now
        fewer = fewer + 1
        if now >= party:
            if not stands:
                party = now
            fewer = 0
            most = 0
        if fewer > gone_seconds:
            party = most
            fewer = 0
            most = 0
        sleep(1)

def put(sq, row, task):
    sq.set_objective(row)
    sq.set_task(task)
    sq.respawn()

# The totems of a side are awake while its plate is held.
script sc_totems():
    marked_near = false
    marked_far = false
    while not across:
        if near_held() and not marked_near:
            marked_near = true
            no_crystal1_hill.create()
            no_crystal2_hill.create()
        if near_held() and near_hands() >= 2:
            specops_bridge_sentinel_1.wake_up()
        else:
            specops_bridge_sentinel_1.rest()
        if near_held() and near_hands() >= 3:
            specops_bridge_sentinel_2.wake_up()
        else:
            specops_bridge_sentinel_2.rest()
        if far_held() and not marked_far:
            marked_far = true
            no_crystal3_hill.create()
            no_crystal4_hill.create()
        if far_held() and far_hands() >= 2:
            specops_bridge_sentinel_3.wake_up()
        else:
            specops_bridge_sentinel_3.rest()
        if far_held() and far_hands() >= 3:
            specops_bridge_sentinel_4.wake_up()
        else:
            specops_bridge_sentinel_4.rest()
        sleep(0.5)
    specops_bridge_sentinel_1.rest()
    specops_bridge_sentinel_2.rest()
    specops_bridge_sentinel_3.rest()
    specops_bridge_sentinel_4.rest()

script sc_bridge():
    while not across:
        sleep_until(near_held() or far_held() or across, 0.25)
        if across:
            break
        from_near = near_held()
        if from_near:
            specops_lens_sigil.fill(7 * piece_seconds + 3)
        else:
            specops_lens_sigil_far.fill(7 * piece_seconds + 3)
        climb()
        if grow(from_near):
            stand()
            hold()
        fall()
        spent = false
        sleep(fallen_seconds)

# Somebody holds a plate, or was on it a moment ago.
def held():
    for i in range(0, step_off_seconds * 4):
        if near_held() or far_held():
            return true
        sleep(0.25)
    return false

# From the side whose plate it is. False when that was left.
def grow(from_near):
    for i in range(0, 7):
        for s in range(0, piece_seconds * 2):
            sleep(0.5)
            if not held():
                return false
        if from_near:
            specops_lens_bridge.add(i)
        else:
            specops_lens_bridge.add(6 - i)
    return true

def stand():
    # That run raises the pieces one piece's time after the last is there.
    sleep(piece_seconds)
    specops_lens_bridge.solid()
    stands = true
    to_bridge_gravity.deactivate()
    o_bridge_poison.create()
    o_bridge_volume.create()

def hold():
    while (party <= 1 or held()) and not spent and not across:
        sleep(0.25)

def fall():
    stands = false
    specops_lens_sigil.dim()
    specops_lens_sigil_far.dim()
    o_bridge_volume.delete_object()
    o_bridge_poison.delete_object()
    to_bridge_gravity.activate()
    specops_lens_bridge.fall()

# As the bridge grows thrall climb out of the chasm, at the plate and at both totems:
# once for each time it is built for somebody new, not again for a bridge that was let go.
def climb():
    if near() > 0 and climbed <= crossings:
        climbed = crossings + 1
        put(sq_cliff_thrall, obj_nearside, 5)
        put(sq_cliff_thrall_upper, obj_nearside, 6)
        put(sq_cliff_thrall_lower, obj_nearside, 7)

# The Swordbearers, one after the other while the bridge stands and somebody is left on this side. The next one comes when somebody has brought his sword
# over and the Gatekeeper there is dead, or when nobody has for a while.
script sc_swords():
    while not across:
        sleep_until(stands and near() > 0, 0.5)
        put(sq_red_knight, obj_nearside, 1)
        sleep_until(sq_red_knight.alive_count() == 0 or across, 0.5)
        came = arrivals
        sleep_until_timeout(arrivals > came or across, sword_seconds)
        if arrivals > came and not across:
            sleep(1)
            sleep_until_timeout(gatekeepers() == 0, sword_seconds)
            if gatekeepers() == 0:
                sleep(off_it_seconds + fallen_seconds)

# Who comes over: this side has one fewer, and a moment later that side has one more. (Who falls over there and gets up again is counted there anew, but
# has left nobody here.)
script sc_arrivals():
    here = near()
    there = far()
    leaving = 0
    since = 0
    while not across:
        sleep(0.25)
        n = near()
        f = far()
        since = since + 0.25
        if n < here:
            leaving = leaving + here - n
            since = 0
        if since > on_it_seconds:
            leaving = 0
        if f > there and leaving > 0:
            arrivals = arrivals + 1
            leaving = leaving - 1
        here = n
        there = f

# A Gatekeeper meets everybody who brings a sword, whenever that is; one that outlived the sword of the last who came waits for the next. When he is
# dead the bridge falls.
script sc_gatekeepers():
    met = 0
    while not across:
        sleep_until(arrivals > met or across, 0.25)
        if across:
            break
        met = arrivals
        if gatekeepers() == 0:
            put(sq_blue_knight[crossings % 4], obj_farside, 0)
        crossings = crossings + 1
        sleep_until_timeout(gatekeepers() == 0 and far() > 0, sword_seconds)
        if gatekeepers() == 0:
            sleep(off_it_seconds)
            spent = true
            sleep(fallen_seconds)

def gatekeepers():
    n = 0
    for i in range(0, 4):
        n = n + sq_blue_knight[i].alive_count()
    return n

# The fewer are left on a side the fewer come: a new wave only when what is there is no more than this.
def few_near():
    n = sq_near_lower_exploder.alive_count() + sq_near_upper_exploder.alive_count() + sq_near_mid_exploder.alive_count()
    for i in range(0, 2):
        n = n + sq_near_lower_aco[i].alive_count() + sq_near_lower_thrall[i].alive_count()
        n = n + sq_near_upper_aco[i].alive_count() + sq_near_upper_thrall[i].alive_count() + sq_near_mid_thrall[i].alive_count()
    return n <= 1 + 2 * near() and n <= crowded

def few_far():
    n = 0
    for i in range(0, 2):
        n = n + sq_far_left_aco[i].alive_count() + sq_far_left_thrall[i].alive_count()
        n = n + sq_far_right_aco[i].alive_count() + sq_far_right_thrall[i].alive_count() + sq_far_mid_thrall[i].alive_count()
    n = n + sq_far_left_knight[0].alive_count() + sq_far_right_knight[0].alive_count() + sq_far_mid_knight[0].alive_count()
    n = n + sq_far_left_wizard.alive_count() + sq_far_right_wizard.alive_count()
    return n <= 1 + 2 * far() and n <= crowded

# From the stairs on the left, on the right and in the middle, by turns.
script sc_near_waves():
    turn = 0
    while not across:
        if turn == 0:
            put(sq_near_lower_aco[0], obj_nearside, 0)
            put(sq_near_upper_thrall[0], obj_nearside, 11)
        if turn == 1:
            put(sq_near_upper_aco[0], obj_nearside, 10)
            put(sq_near_lower_thrall[0], obj_nearside, 8)
            put(sq_near_lower_exploder, obj_nearside, 8)
        if turn == 2:
            put(sq_near_mid_aco[0], obj_nearside, 14)
            put(sq_near_mid_thrall[0], obj_nearside, 13)
            put(sq_near_upper_knight[0], obj_nearside, 12)
        if turn == 3:
            put(sq_near_lower_aco[1], obj_nearside, 0)
            put(sq_near_upper_aco[1], obj_nearside, 10)
            put(sq_near_mid_exploder, obj_nearside, 13)
        if turn == 4:
            put(sq_near_lower_knight[0], obj_nearside, 9)
            put(sq_near_upper_thrall[1], obj_nearside, 11)
            put(sq_near_upper_exploder, obj_nearside, 11)
        if turn == 5:
            put(sq_near_lower_thrall[1], obj_nearside, 8)
            put(sq_near_mid_thrall[1], obj_nearside, 13)
        turn = (turn + 1) % 6
        sleep(near_wave_seconds)
        sleep_until(across or few_near(), 1)

# Over there from the first one's arrival on; a Wizard with every fourth wave.
script sc_far_waves():
    turn = 0
    while not across:
        sleep_until(far() > 0 or across, 0.5)
        if turn == 0:
            put(sq_far_left_aco[0], obj_farside, 7)
            put(sq_far_right_thrall[0], obj_farside, 5)
        if turn == 1:
            put(sq_far_right_aco[0], obj_farside, 3)
            put(sq_far_left_thrall[0], obj_farside, 10)
        if turn == 2:
            put(sq_far_mid_aco[0], obj_farside, 11)
            put(sq_far_mid_thrall[0], obj_farside, 12)
            put(sq_far_mid_knight[0], obj_farside, 13)
        if turn == 3:
            put(sq_far_left_wizard, obj_farside, 9)
            put(sq_far_right_thrall[1], obj_farside, 5)
        if turn == 4:
            put(sq_far_right_knight[0], obj_farside, 4)
            put(sq_far_left_aco[1], obj_farside, 7)
        if turn == 5:
            put(sq_far_left_knight[0], obj_farside, 8)
            put(sq_far_right_aco[1], obj_farside, 3)
            put(sq_far_mid_thrall[1], obj_farside, 12)
        if turn == 6:
            put(sq_far_right_wizard, obj_farside, 6)
            put(sq_far_left_thrall[1], obj_farside, 10)
        turn = (turn + 1) % 7
        sleep(far_wave_seconds)
        sleep_until(across or few_far(), 1)

# Everybody who stands is over there.
script sc_last():
    seconds = 0
    while seconds < 3:
        sleep(0.5)
        if far() > 0 and near() == 0:
            seconds = seconds + 0.5
        else:
            seconds = 0
    across = true
    # a Gatekeeper that is still there needs a sword, and no Swordbearer comes any more
    for i in range(0, 4):
        if sq_blue_knight[i].alive_count() > 0:
            finale_sword[i].make_carryable()
            finale_sword[i].create()
    sleep(4)
    put(sq_boss_left, obj_farside, 1)
    put(sq_boss_right, obj_farside, 2)
    put(sq_far_left_thrall[0], obj_farside, 10)
    put(sq_far_right_thrall[0], obj_farside, 5)
    sleep(2)
    sleep_until(sq_boss_left.alive_count() == 0 and sq_boss_right.alive_count() == 0)
    sleep(3)
    cleared_out = true

# The host makes a bundle active only for a slice set the client is in: this one answers that the party is here.
def entered():
    return sq_red_knight.area_entered()
