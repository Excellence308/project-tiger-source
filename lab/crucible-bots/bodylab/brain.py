# SPDX-License-Identifier: GPL-2.0-or-later
# ADDRESS PROVENANCE: every eboot address, offset and code site in this file is for build 56578 (the 01.33 eboot).
# Source: unverified. Read from the client's code in live lab sessions (emulator a5784ec); no Ghidra export or
# capture backs them yet. Re-derive before trusting them (see README.md).
"""Guardian brain (crucible-bots): drives bot players' bodies through the game's own player actions.

Each bot is a player record the game simulates like any other (phantom.add_bot). Every sim tick the game applies
each valid player's ACTION (actions.py). The brains write each bot's action fields at ~15 Hz:
  +0x08 yaw, +0x0C pitch (radians; the facing the body turns to)
  +0x20 forward/back, +0x24 strafe left/right (both [-1, 1]), +0x70 stick magnitude [0, 1] (must be > 0)
  (measured 00:30: +0x20 = 1 moved him along his yaw; +0x24 = 1 moved him ~90 deg to the left of it)
Teams: player 0 (you) and even bots = team A, odd bots = team B. Each bot hunts the nearest player of the other team.
Human-like: reaction delay on a new target, aim error that settles, a turn-rate limit, strafes on a random clock,
always moving (no target: wander headings), short look-arounds.
Learning: every bot keeps per-situation stats (distance band x strafe style -> how fast the gap closed / how long it
kept the target in front) and prefers what worked (epsilon-greedy), saved to bodylab/brain-memory.json.
"""
import json, math, os, random, re, struct, time
import actions
import gamelog
import guest

HERE = os.path.dirname(os.path.abspath(__file__))
MEM = os.path.join(HERE, 'brain-memory.json')
STYLES = ['wide-strafe', 'tight-strafe', 'push', 'circle']
JUMP = 0x10
# 15:50 (your inputs recorded at 60 Hz, p0actions.py): reload = +4 bit 0x20000000 (after a 0.1 s 0x800000),
# grenade = 0x80000000, crouch = 0x1, jump = 0x10 (+0x20 with it), melee = +0x78 pulse 3 -> 1 -> 0,
# weapon switch = +0x80 1 -> 0.
RELOAD, GRENADE, CROUCH, JUMP2 = 0x20000000, 0x80000000, 0x1, 0x20  # 56578 eboot address, unverified
INTERACT = 0x8        # read in the executable (56578): action +4 bit 3 = "use this" (see USE_CONTROL)
MELEE_FIELD = 0x78
FIRE = 0x00800000    # action +4 flag: fire (12:47 UTC: R2 pad replay on you -> your action carries +4 bit 0x800000 | 56578, unverified
                     # and +0x70 = 1.0 exactly while control 1 (fire) is held). +0x70 stays 1.0 in every bot action.
FOCUS = None          # a player index every enemy of it hunts (tests: 0 = you)
WEAPON_SLOT = 0       # action +0x80: 0 primary, 1 special, 2 heavy
FIRE_FILE = os.path.join(HERE, 'fire.json')      # optional {"off": true} to disable firing


def fire_flag():
    try:
        return 0 if json.load(open(FIRE_FILE)).get('off') else FIRE
    except (OSError, ValueError, TypeError, AttributeError):
        return FIRE


# per weapon slot (0 primary, 1 special, 2 heavy) and range band, learned in play and kept in
# brain-memory.json '_wrange': 'slot:band' -> [real shots, hits, damage dealt, trigger seconds]. The choice is the
# slot with the highest DAMAGE PER SECOND of trigger at this band (so a shotgun's chip damage at 20 m loses to the
# primary), skipping a slot last seen with an empty magazine and reserve. Bands: <5, 5-10, 10-20, 20-30, 30+ m.
WRANGE = {}
BANDS = (5.0, 10.0, 20.0, 30.0)
# prior damage per second of trigger (in the game's damage units, roughly: your hand cannon ~73 a body shot at
# ~2 shots/s, a shotgun close ~200+ a shot at ~1/s) until a gun has 3+ s of its own record at that band
PRIOR_DPS = {0: (120.0, 120.0, 110.0, 90.0, 60.0), 1: (260.0, 120.0, 20.0, 0.0, 0.0)}


def _med(xs):
    xs = sorted(xs)
    return xs[len(xs) // 2] if xs else None


def scorecard(say, brains):
    """15:10: the bar (STATUS 13 Dec 'The bar'): what this run measured against a streamer, and the level reached."""
    r_ = _med(SC['react'])
    sy, hy = sum(SC['shots_you']), sum(SC['hits_you'])
    near_acc = (sum(SC['hits_you'][:3]) / sum(SC['shots_you'][:3])) if sum(SC['shots_you'][:3]) else None
    far_acc = (sum(SC['hits_you'][3:]) / sum(SC['shots_you'][3:])) if sum(SC['shots_you'][3:]) else None
    prec = SC['crits_pl'] / SC['hits_pl'] if SC['hits_pl'] else None
    idle = 1.0 - SC['fire_steps'] / SC['seen_steps'] if SC['seen_steps'] else None
    melee = SC['melee_steps'] / SC['lunge_steps'] if SC['lunge_steps'] else None
    fl = _med(SC['flinch_rec'])
    dis = SC['dis_ok'] / SC['dis_n'] if SC['dis_n'] else None
    kd_you = SC['you_kills'] / max(1, SC['you_deaths'])
    f = lambda v, p=2: None if v is None else round(v, p)
    rows = [('reaction median s (<=0.25)', f(r_, 3)), ('accuracy on you <20 m (>=0.65)', f(near_acc)),
            ('accuracy on you 20 m+ (>=0.45)', f(far_acc)), ('precision on players (>=0.45)', f(prec)),
            ('TTK median s', f(_med(SC['ttk']))), ('in sight but not firing (<=0.10)', f(idle)),
            ('bad reloads (0)', SC['bad_reloads']), ('melee in lunge range (>=0.95)', f(melee)),
            ('flinch recovery median s (<=0.15)', f(fl, 3)), ('disengage survived (>=0.6)', f(dis)),
            ('super casts', sum(getattr(b_, 'supers', 0) for b_ in brains)),
            ('your K/D vs them (streamer <=0.5, god 0)', f'{SC["you_kills"]}/{SC["you_deaths"]}')]
    lvl = 0
    if r_ is not None and r_ <= 0.4 and (near_acc or 0) >= 0.5 and (idle if idle is not None else 1) <= 0.25 \
            and SC['bad_reloads'] == 0 and (melee or 0) >= 0.9 and kd_you < 2:
        lvl = 1
        if r_ <= 0.25 and (near_acc or 0) >= 0.65 and (far_acc or 0) >= 0.45 and (prec or 0) >= 0.45 and idle <= 0.10 \
                and (fl is None or fl <= 0.15) and (dis is None or dis >= 0.6) and kd_you <= 0.5:
            lvl = 2
            if r_ <= 0.1 and (near_acc or 0) >= 0.85 and (prec or 0) >= 0.6 and SC['you_kills'] == 0 and SC['you_deaths'] > 0:
                lvl = 3
    say('brains: SCORECARD ' + ' | '.join(f'{k_} {v_}' for k_, v_ in rows) +
        f" | samples: reactions {len(SC['react'])}, shots at you {sy}, hits on you {hy}"
        f" | LEVEL {lvl} ({['not yet good', 'good player', 'streamer', 'god'][lvl]})")


def eye_h():
    """15:10 audit: the eye height the bots' shots really start from (written into action +0xA8), for every angle the
    brain computes. It was 1.5 in the aim and the gate while the shots left from ~1.6: a constant pitch error that the
    aim integral then learned."""
    return GOD_EYE[0] if EYE_TICK else EYE_Z


def band_of(d):
    return sum(1 for b_ in BANDS if d >= b_)


def wr_row(slot, d, wkey=None):
    """the record is per WEAPON - wkey = slot/magazine size
    (Brain.wkey) until the item's own id is found - falling back to the old per-slot rows for a new weapon."""
    k_ = f'{wkey if wkey else slot}:{band_of(d)}'
    r_ = WRANGE.get(k_)
    if r_ is None:
        r_ = WRANGE.setdefault(k_, [0, 0, 0.0, 0.0])
    while len(r_) < 4:
        r_.append(0.0)
    return r_


def slot_dps(slot, d, wkey=None):
    b_ = band_of(d)
    real, hits, dmg, secs = wr_row(slot, d, wkey)
    prior = PRIOR_DPS.get(slot, PRIOR_DPS[0])[b_]
    return (dmg + prior * 3.0) / (secs + 3.0)


SPECIAL_MAX_M = float(os.environ.get('CB_SPECIAL_MAX_M', '9'))


def pick_slot(d, ammo_seen=None, wkeys=None):
    # the learned damage table is built from hits, and hits are
    # misattributed (localized bots' hits are credited to you) and rare, so it picked the special at any range. Fixed
    # range bands: the primary beyond SPECIAL_MAX_M, the special (shotgun / fusion in most loadouts) only inside it.
    if d > SPECIAL_MAX_M:
        return 0
    if ammo_seen and ammo_seen.get(1) == (0, 0):
        return 0
    return 1
    best, score = 0, -1.0
    for s_ in (0, 1):
        if ammo_seen and ammo_seen.get(s_) == (0, 0):
            continue
        dps = slot_dps(s_, d, (wkeys or {}).get(s_))
        if dps > score:
            best, score = s_, dps
    return best


def wrap(a):
    return (a + math.pi) % (2 * math.pi) - math.pi


TEAM_MODE = os.environ.get('CB_TEAM_MODE', 'two')   # 14 Dec: 'two' (two teams) or 'ffa' (Rumble: everyone alone)


def team_of(i):
    if FOLLOW:
        return 0          # 06:00 strike mode: every bot is on your side
    if TEAM_MODE == 'ffa':
        return i          # free-for-all: each player is a side of its own
    return i % 2          # 0: team A (player 0 and even bots), 1: team B


WHO = {}                  # bot -> people.Player: who plays it (brainsrun.py ... people). Empty: every bot is the same


class Brain:
    def __init__(self, game, index, act, memory):
        self.g, self.i, self.act, self.mem = game, index, act, memory
        self.team = team_of(index)
        # 01:15 per-bot skill: MIXED_SKILL (brainsrun.py ... mixed) makes team A pro and team B normal, for a fair A/B
        self.pro = PRO if not MIXED_SKILL else (self.team == (1 if MIXED_SKILL == 'b' else 0))
        self.yaw = random.uniform(-math.pi, math.pi)
        self.pitch = 0.0
        self.strafe, self.strafe_until = 0.0, 0.0
        self.react_at, self.target = 0.0, None
        self.aim_err = 0.0
        self.wander_yaw = self.yaw
        self.style, self.style_until, self.style_start = 'circle', 0.0, None
        self.errors = {}
        self.fire = fire_flag()
        self.trail = []                 # (time, xy) for stuck detection
        self.unstick_until, self.unstick_yaw = 0.0, 0.0
        self.jump_until = 0.0
        self.burst_until, self.burst_pause = 0.0, 0.0
        self.shots = 0
        self.k = dict(KNOBS)
        self.who = WHO.get(index)           # a person of people.py, or None: as good as it gets, and like every other bot
        self.sights = {}                    # who: {target: (when it was last in sight, when this person is ready for it)}
        self.aim_off, self.last_shot = 0.0, None
        self.lab_corr, self.lab_settled = (0.0, 0.0), 0
        self.ammo_seen = {}
        self.dmg_taken = []                 # (t, damage) the game reported against this bot
        self.dmg_dealt = []                 # (t, damage) this bot did to players
        self.dmg_pve = []                   # ...and to the game's own enemies (the "fight:" line showed 0 hits for them)
        self.mag_caps = {}                  # weapon slot -> largest magazine seen (the weapon's fingerprint)
        self.aim_z_now, self.aim_z_until = LAB_CHEST, 0.0
        self.state, self.state_since, self.flee_until = 'roam', 0.0, 0.0
        self.last_seen = None               # (t, target xyz) the last time the target was in sight
        self.mag_cap = 0
        self.state_time = {}
        self.pulls = 0
        self.dry = {}                  # target -> trigger pulls since the last hit on it
        self.blocked = {}              # target -> time until which it is treated as behind cover
        self.super_log = []            # super casts: when, at what, how far; hits before/after
        self.hits_total = 0
        self.real_shots = 0
        self.enemy_shots = []
        self.enemy_melee = []
        self.los_seen = {}             # target -> (1 visible / 0 not, time): the game's own line-of-sight test
        self.los_wait = 0.0
        self.strafe_sign, self._sv = 1.0, []
        self.trig_mode, self.trig_dry = {}, {}
        self.real_by_slot = {}
        self.aim_err_log = []          # (dist, yaw error, pitch error) of the REAL look direction at each trigger pull
        self.fired_at = {}
        self.slot, self.slot_trigger = 0, 0.0
        self.known_guns, self.slot_since = set(), 0.0
        self.heavy_at, self.heavy_until = time.time() + random.uniform(20, 40), 0.0               # player -> last time this bot fired at him (kill credit)            # aim / fight knobs; the learner sets them per life
        self.trigger_time = 0.0          # seconds of trigger since the last reload
        self.reload_until = 0.0
        self.melee_at, self.melee_step = 0.0, 0
        self.grenade_at, self.grenade_until = 0.0, 0.0
        self.crouch_until = 0.0
        self.last_step = 0.0
        self.tgt_hist = []               # (t, xyz) of the current target, for lead

    def band(self, d):
        return 'far' if d > 20 else 'mid' if d > 8 else 'near'

    def choose_style(self, d, now):
        key = self.band(d)
        stats = self.mem.setdefault(key, {s: [0.0, 0] for s in STYLES})
        if random.random() < 0.2 or not any(n for _, n in stats.values()):
            self.style = random.choice(STYLES)
        else:
            self.style = max(STYLES, key=lambda s: stats[s][0] / stats[s][1] if stats[s][1] else -1)
        self.style_until = now + random.uniform(3, 6)
        self.style_start = (key, d, now)

    def score_style(self, d, facing_err):
        if not self.style_start:
            return
        key, d0, _ = self.style_start
        good = (d0 - d) * (1 if key == 'far' else 0.3) + (1.0 - min(abs(facing_err), 1.0))
        s = self.mem.setdefault(key, {x: [0.0, 0] for x in STYLES})[self.style]
        s[0] += good
        s[1] += 1

    def on_hit(self, victim):
        self.hits_total += 1
        AIRSTAT[1 if getattr(self, 'air_now', False) else 3] += 1
        k_ = getattr(self, 'cur_slot', 0)
        if self.target is not None and getattr(self, '_tgt_dist', None) is not None:
            wr_ = wr_row(k_, self._tgt_dist, self.wkey(k_)); wr_[1] += 1
        self.hits_by_slot = getattr(self, 'hits_by_slot', {}); self.hits_by_slot[k_] = self.hits_by_slot.get(k_, 0) + 1
        self.dry[victim] = 0
        self.blocked.pop(victim, None)

    def measure_aim(self, tgt, me, aim_pt, dist):
        """19:40: where the bot really looks (unit +0x150 = look direction, measured 18:46) against the exact direction
        from its eye to the target's crit spot, at the moment it pulls the trigger."""
        try:
            _, uh = actions.unit_record(self.g, self.i)
            import goto as _goto
            uo = _goto._object(self.g.p, self.g.base, uh)
            lx, ly, lz = struct.unpack('<3f', self.g.p.read(uo + 0x150, 12))
        except (OSError, struct.error):
            return
        ex, ey, ez = me[0], me[1], me[2] + eye_h()
        tx, ty, tz = tgt[1][0], tgt[1][1], tgt[1][2] + self.head_z(tgt)
        want_yaw = math.atan2(ty - ey, tx - ex)
        want_pitch = math.atan2(tz - ez, math.hypot(tx - ex, ty - ey))
        got_yaw = math.atan2(ly, lx)
        got_pitch = math.atan2(lz, math.hypot(lx, ly))
        # 21:35: also the real look against what we COMMANDED (yaw, -pitch), the deliberate aim_err still in the
        # command, the bot's own yaw rate (turning) and the target's bearing rate, to tell lag from offset from intent
        rate = getattr(self, '_yaw_rate', 0.0)
        brate = getattr(self, '_bearing_rate', 0.0)
        self.aim_err_log.append((round(dist, 1), round(wrap(got_yaw - want_yaw), 4), round(got_pitch - want_pitch, 4),
                                 round(wrap(got_yaw - self.yaw), 4), round(got_pitch + self.pitch, 4),
                                 round(self.aim_err, 4), round(rate, 4), round(brate, 4)))
        del self.aim_err_log[:-400]
        self.last_err = (wrap(got_yaw - want_yaw), got_pitch - want_pitch, dist, time.time())

    def route_goal(self, me):
        """Strike objective mode (STRIKE_ROUTE). Enemies within ROUTE_ENGAGE_M of the front come first
        (the encounter there gates the script); otherwise a point ahead on your path.
        BOT-DESIGN.md layer 1. Bots walked into the left wall before the blast area instead of following the path's
        U-turn around it. Now each bot keeps its own place on your path (route_track: it moves only along the path, never
        across a wall to a point of a later leg - the old 'any point within 4 m, 25 ahead' did: one run moved
        the front from point 311 to 334 in one step, and a bot's first look over the WHOLE route moved it 25 -> 348 in
        another), the squad's front is the furthest place a bot really reached, and a bot on the path aims a short
        way ahead along it - never past a bend of your path (route_cut_ok) or a point the game's rays saw behind a wall -
        and walks straight there. The AI nav-mesh planner only takes a bot back to the path: the AI mesh does not cover
        your whole path (single 3 m steps of it at the refinery exit and the blast entry have no mesh under
        them) and a goal off the mesh is snapped to a polygon up to 8 m away, across walls."""
        n_ = len(STRIKE_ROUTE)
        self.route_direct = False
        my_k_ = self.route_track(me)
        route_front_update(self, my_k_, me)
        front_ = STRIKE_ROUTE[ROUTE_PROG[0]]
        # while the script waits for squads to fall, the front
        # holds where it was when the wait began, and every bot hunts the nearest enemy wherever it is
        waiting_ = script_waiting() or script_use_waiting()     # an armed use holds the front too
        if waiting_ and WAIT_FRONT[0] is None:
            WAIT_FRONT[0] = ROUTE_PROG[0]
        elif not waiting_:
            WAIT_FRONT[0] = None
        if WAIT_FRONT[0] is not None:
            ROUTE_PROG[0] = min(ROUTE_PROG[0], WAIT_FRONT[0])
            front_ = STRIKE_ROUTE[ROUTE_PROG[0]]
            # the fight is the one the script waits on, where the squad stands - enemies within ROUTE_FIGHT_M of the
            # front, the nearest of those to the front first, so the bots converge on one group instead of each
            # walking off to whatever enemy is nearest to it somewhere else on the map
            pool_ = [e_['pos'] for e_ in ENEMIES.values() if e_.get('pos') and math.dist(front_[:2], e_['pos'][:2]) < ROUTE_FIGHT_M]
            if not pool_:
                pool_ = [e_['pos'] for e_ in ENEMIES.values() if e_.get('pos')]
                # when no enemy is within reach of the front, the front - and you with it - moves on
                # along your path to the point nearest the enemy the fight is with, up to 60 points (180 m)
                # the Blast and later
                # only (phase 4+), where the phase trigger is behind the fight, not inside it
                far_ = min(pool_, key=lambda q_: math.dist(front_[:2], q_[:2]), default=None) if (current_phase() or 0) >= 4 else None
                if far_ is not None:
                    k1_ = min(range(WAIT_FRONT[0], min(len(STRIKE_ROUTE), WAIT_FRONT[0] + 60)),
                              key=lambda q_: math.dist(STRIKE_ROUTE[q_][:2], far_[:2]))
                    if math.dist(STRIKE_ROUTE[k1_][:2], far_[:2]) < math.dist(front_[:2], far_[:2]) - 10.0:
                        WAIT_FRONT[0] = ROUTE_PROG[0] = k1_
                        front_ = STRIKE_ROUTE[k1_]
                        SC['wait_front_moves'] = SC.get('wait_front_moves', 0) + 1
            near_ = min(pool_, key=lambda q_: math.dist(front_[:2], q_[:2]) + 0.5 * math.dist(me[:2], q_[:2]), default=None)
            SC['route_wait'] = SC.get('route_wait', 0) + 1
            stuck_wait_(self)
            if near_ is not None:
                return near_
        best_, bd_ = None, 1e9
        for e_ in ENEMIES.values():
            if not e_.get('pos'):
                continue
            df_ = math.dist(front_[:2], e_['pos'][:2])
            if df_ < ROUTE_ENGAGE_M:
                d_ = math.dist(me[:2], e_['pos'][:2])
                if d_ < bd_:
                    best_, bd_ = e_['pos'], d_
        if best_ is not None:
            SC['route_engage'] = SC.get('route_engage', 0) + 1
            return best_
        role_ = getattr(self, 'route_role', None)
        if role_ is None:
            role_ = self.route_role = (BOT_ORDER.index(self.i) if self.i in BOT_ORDER else self.i)
            self.route_look = ROUTE_LOOK.get(role_, 4 + role_ % 4)
        self.route_path = STRIKE_ROUTE[my_k_ + 1:my_k_ + 4]      # climb() looks at these heights (route jumps)
        self.route_k = my_k_
        # Sections: free to work around and clear rooms, but too far off the path for a section, navigate back. A bot more than ROUTE_OFFPATH_M from its place on your path (it chased a fight, was pushed,
        # respawned beside it) rejoins the path at the nearest point between its place and the front, by the nav
        # planner; one more than ROUTE_LEASH_M from every point of the front's section goes back to that section first
        pm_ = STRIKE_ROUTE[my_k_]
        if math.dist(me[:2], pm_[:2]) > ROUTE_OFFPATH_M or abs(me[2] - pm_[2]) > 3.0:
            lo_, hi_ = section_bounds(ROUTE_PROG[0])
            near_k_ = min(range(lo_, hi_ + 1), key=lambda q_: math.dist(me[:2], STRIKE_ROUTE[q_][:2]))
            if math.dist(me[:2], STRIKE_ROUTE[near_k_][:2]) > ROUTE_LEASH_M:
                SC['route_leash'] = SC.get('route_leash', 0) + 1
                return STRIKE_ROUTE[near_k_]
            top_ = min(n_ - 1, max(ROUTE_PROG[0], my_k_) + 5)
            rj_ = min(range(my_k_, top_ + 1), key=lambda q_: math.dist(me[:3], STRIKE_ROUTE[q_][:3]))
            SC['route_rejoin'] = SC.get('route_rejoin', 0) + 1
            return STRIKE_ROUTE[rj_]
        # while a no-go circle is in force, your
        # path is closed from its first point inside one (padded) - a bot stops short of it instead of walking round
        # the circle's edge, and goes on when the phase ends and the mesh drops
        hz_k_ = hazard_route_cap(my_k_)
        if hz_k_ is not None and my_k_ >= hz_k_ - 1:
            SC['route_hazard_holds'] = SC.get('route_hazard_holds', 0) + 1
            self.hazard_hold_t = time.time()
            return None
        hz_cap_ = None if hz_k_ is None else hz_k_ - 1
        # Priority: in a confined space the first in priority goes ahead and the next follows far enough behind not to
        # clog it. Where each bot is on the route, and whether it is in a crowd
        crowd_ = sum(1 for j_, q_ in POSES.items() if j_ != 0 and j_ != self.i and q_ is not None
                     and math.dist(q_[:3], me[:3]) < ROUTE_CROWD_M)
        if crowd_ >= 2:
            # the nearest bot of higher priority within the crowd radius that is not behind me on the route
            # only a lead that is getting somewhere - one whose place on
            # your path moved on in the last 5 s - is followed; a lead stuck at a wall is not followed into it
            lead_ = None
            for j_ in BOT_ORDER[:BOT_ORDER.index(self.i)] if self.i in BOT_ORDER else []:
                q_ = POSES.get(j_)
                if q_ is None or math.dist(q_[:3], me[:3]) > ROUTE_CROWD_M * 2:
                    continue
                jb_ = next((b_ for b_ in BRAINS if b_.i == j_), None)
                if jb_ is not None and time.time() - getattr(jb_, 'rk_adv_t', 0.0) > 5.0:
                    continue
                jk_ = self.route_index(q_, j_)
                if jk_ >= my_k_ - 1 and (lead_ is None or jk_ < lead_[0]):
                    lead_ = (jk_, j_)
            if lead_ is not None:
                SC['route_yield'] = SC.get('route_yield', 0) + 1
                self.yield_t = time.time()
                hk_ = max(lead_[0] - ROUTE_GAP, 0)
                # (routesim: followers walked BACK to the gap point, then on again with no crowd - back and forth):
                # a follower already within the gap (or ahead) stands; one further back follows, at most to the gap
                if my_k_ >= hk_:
                    return None
                k_ = self.route_pursuit(me, my_k_, cap=hk_ if hz_cap_ is None else min(hk_, hz_cap_))
                if math.dist(me[:2], STRIKE_ROUTE[k_][:2]) < 1.8:
                    return None
                self.route_direct = True
                return STRIKE_ROUTE[k_]
        k_ = self.route_pursuit(me, my_k_, cap=hz_cap_)
        while k_ + 1 < n_ and math.dist(me[:2], STRIKE_ROUTE[k_][:2]) < 1.8 and (hz_cap_ is None or k_ + 1 <= hz_cap_):
            k_ += 1                     # (a waypoint this close is dropped at once: aim at the next point)
        SC['route_advance'] = SC.get('route_advance', 0) + 1
        if math.dist(me[:2], STRIKE_ROUTE[k_][:2]) < 1.8:
            return None                 # the end of your path
        self.route_direct = True
        return STRIKE_ROUTE[k_]

    def route_track(self, me):
        """This bot's place on your path (a route point index), kept from call to call. It moves on only to a
        point the bot stands within ROUTE_AT_M of (and 2 m of its height), at most ROUTE_TRACK_AHEAD points on, and past
        the next 3 points only where the game's rays saw the straight way there clear (a loop of your path is skipped
        only with no wall between); it moves back when the bot fell or was pushed back; after a respawn or a jump of
        15 m+ it is found again around its last place and around the front - never anywhere on the route."""
        n_ = len(STRIKE_ROUTE)
        if not n_:
            return 0
        k_ = getattr(self, 'rk', None)
        last_ = getattr(self, 'rk_pos', None)
        now_ = time.time()
        if k_ is None or k_ >= n_ or last_ is None or math.dist(last_[:3], me[:3]) > 15.0:
            cand_ = set(range(max(0, ROUTE_PROG[0] - ROUTE_RELOC), min(n_, ROUTE_PROG[0] + ROUTE_RELOC + 1)))
            if k_ is not None and k_ < n_:
                cand_.update(range(max(0, k_ - ROUTE_RELOC), min(n_, k_ + ROUTE_RELOC + 1)))
            k_ = min(cand_, key=lambda q_: math.dist(me[:3], STRIKE_ROUTE[q_][:3]))
            SC['route_relocs'] = SC.get('route_relocs', 0) + 1
            self.rk_adv_t = now_
        else:
            # forward: the furthest point within reach, up to ROUTE_LOOP_SPAN points on (where your path came back
            # near itself: you walked a loop, e.g. back and forth in the refinery fight). Past the next 3 points only
            # where the game's rays saw the straight way clear; an unasked loop point is asked about (look_want2)
            fw_ = None
            self.look_want2 = None
            for q_ in range(min(n_ - 1, k_ + ROUTE_LOOP_SPAN), k_, -1):
                p_ = STRIKE_ROUTE[q_]
                # At a stair switchback (Devil's Lair) bots went up a little and back down the stairs: the next flight runs right above/beside the one below, within 3.5 m and 2 m of
                # height, so a bot still on the lower flight took a point of the upper one as its place, skipped the
                # landing, and its target was then behind it - back down. Height within 1.2 m, and a skip past points
                # only where your path between is straight and level (route_cut_ok: no turn, no climb in between).
                if math.dist(me[:2], p_[:2]) >= ROUTE_AT_M or abs(me[2] - p_[2]) >= 2.0:
                    continue
                # on a climb (your path rises or falls 1 m+ between its place and this point) the height must match closer
                if abs(STRIKE_ROUTE[q_][2] - STRIKE_ROUTE[k_][2]) >= 1.0 and abs(me[2] - p_[2]) >= 1.8:
                    continue
                if q_ <= k_ + 3:
                    if q_ > k_ + 1 and max(abs(STRIKE_ROUTE[j_][2] - STRIKE_ROUTE[k_][2]) for j_ in range(k_ + 1, q_ + 1)) >= 1.0 \
                            and not route_cut_ok(me, k_, q_):
                        SC['route_skip_refused'] = SC.get('route_skip_refused', 0) + 1
                        continue
                    fw_ = q_
                    break
                seen_ = self.look_known(q_, me)
                if seen_ is True:
                    fw_ = q_
                    SC['route_loops_cut'] = SC.get('route_loops_cut', 0) + (1 if q_ > k_ + ROUTE_TRACK_AHEAD else 0)
                    break
                if seen_ is None and self.look_want2 is None:
                    self.look_want2 = q_          # ask, and keep to the path meanwhile
            if fw_ is not None:
                k_ = fw_
                self.rk_adv_t = now_
            elif k_ > 0 and math.dist(me[:3], STRIKE_ROUTE[k_][:3]) > 6.0:
                j_ = min(range(max(0, k_ - 8), k_), key=lambda q_: math.dist(me[:3], STRIKE_ROUTE[q_][:3]))
                if math.dist(me[:3], STRIKE_ROUTE[j_][:3]) < 3.0:
                    k_ = j_
        self.rk, self.rk_pos = k_, tuple(me[:3])
        self.route_k = k_
        return k_

    def route_pursuit(self, me, my_k, cap=None):
        """The point of your path to walk straight to: from this bot's place, up to ROUTE_PURSUIT_MAX points on
        (and no further than its role's place ahead of the front), but never past a bend of your path (route_cut_ok),
        a point the game's rays saw behind a wall, or one of your jump points (climb() jumps there)."""
        n_ = len(STRIKE_ROUTE)
        cap_ = min(n_ - 1, my_k + ROUTE_PURSUIT_MAX, max(my_k + 1, ROUTE_PROG[0] + getattr(self, 'route_look', 4)))
        if cap is not None:
            cap_ = max(my_k + 1, min(cap_, cap))         # a follower: no further than the gap behind its lead
        best_ = min(my_k + 1, n_ - 1)
        why_ = None
        for q_ in range(my_k + 2, cap_ + 1):
            if not route_cut_ok(me, my_k, q_):
                why_ = 'bend'
                break
            if self.look_known(q_, me) is False:
                why_ = 'wall'
                break
            best_ = q_
            if q_ in ROUTE_JUMPS:
                break
        if why_:
            SC['route_' + why_ + 's'] = SC.get('route_' + why_ + 's', 0) + 1
        # ask the game's rays (ray_tick 'look') about the point chosen, else about the next one beyond it
        if self.look_known(best_, me) is None:
            self.look_want = best_
        elif why_ is None and best_ + 1 <= cap_ and self.look_known(best_ + 1, me) is None:
            self.look_want = best_ + 1
        else:
            self.look_want = None
        return best_

    def look_known(self, q, me):
        """What the game's rays said (ray_tick 'look') about the straight line from here to route point q at
        chest height: True clear, False blocked, None not asked in the last 2 s or the bot moved 2.5 m+ since."""
        c_ = getattr(self, 'look_cache', None)
        c_ = c_.get(q) if c_ else None
        if not c_ or time.time() - c_[0] > 2.0 or math.dist(c_[1], me[:2]) > 2.5:
            return None
        return c_[2]

    def route_index(self, pos, j=None):
        """The route point of `pos`. for another bot (j), its own tracked place when that is fresh (no
        guessing across a wall); else the nearest point around the front (15 back, 15 ahead)."""
        if j is not None:
            for b_ in BRAINS:
                if b_.i == j and getattr(b_, 'rk', None) is not None and getattr(b_, 'rk_pos', None) is not None \
                        and math.dist(b_.rk_pos[:2], pos[:2]) < 6.0:
                    return b_.rk
        f_ = ROUTE_PROG[0]
        lo_, hi_ = max(0, f_ - 15), min(len(STRIKE_ROUTE), f_ + 16)
        return min(range(lo_, hi_), key=lambda k_: math.dist(pos[:3], STRIKE_ROUTE[k_][:3]))

    def pit_guard(self, me, over, flags, now):
        """In a raid nobody walks off the floor the walking map knows, sideways or backwards in a fight either (the ray ahead only stops who runs
        forward). The move turns along the edge, or stops; a way that leads down
        or across, and a jump, are left alone."""
        nm_ = getattr(NAV, 'nm', None)
        if nm_ is None or not PIT_GUARD or RAID is None or not RAID.on or flags & JUMP or getattr(self, 'air_now', False) or getattr(self, 'jump_plan', None):
            return
        if (RAID.orders.get(self.i) or {}).get('job') in ('line', 'steps', 'sword'):
            return
        mv_ = dict(over)
        sg_ = getattr(self, 'strafe_sign', 1.0)
        f_, s_ = mv_.get(0x20, 0.0), mv_.get(0x24, 0.0) * sg_
        mag_ = math.hypot(f_, s_)
        if mag_ < 0.05:
            return
        yaw_ = mv_.get(0x08, self.yaw)
        way_ = wrap(yaw_ + math.atan2(s_, f_))
        ok_ = getattr(self, '_pit_ok', None)
        if ok_ and now - ok_[0] < 0.07 and abs(wrap(ok_[1] - way_)) < 0.15:
            return                                           # (asked a moment ago: the map takes its time to answer)

        def beside_(x_, y_):
            got_ = nm_.locate_all(x_, y_, me[2], 1.6, 1)
            return math.dist(got_[0][1][:2], (x_, y_)) if got_ else 9.0
        d0_ = beside_(me[0], me[1])
        if d0_ > 1.5:
            return                                           # (on ground the map does not know)
        v_ = 0.0
        if len(self.trail) > 3:
            t0_, p0_ = self.trail[max(0, len(self.trail) - 10)]
            v_ = math.dist(p0_, me[:2]) / max(0.05, now - t0_)
        reach_ = min(2.4, max(0.8, 0.5 + 0.28 * v_))
        pu_ = getattr(self, 'path_used', None)
        pth_ = getattr(self, 'nav_path' if pu_ and pu_[0] == 'nav' else 'navt_path', None) if pu_ and now - pu_[1] < 0.3 else None
        to_ = None
        if pth_:
            if any(math.dist(p_[:2], me[:2]) < 6.0 and p_[2] < me[2] - 1.5 for p_ in pth_[:3]):
                return                                       # (its way goes down there)
            d_ = math.dist(pth_[0][:2], me[:2])
            if abs(wrap(math.atan2(pth_[0][1] - me[1], pth_[0][0] - me[0]) - way_)) < 0.5:
                to_, reach_ = pth_[0], min(reach_, max(0.5, d_))      # (as far as the next point of its way; there it turns)
        n_ = max(1, int(math.ceil(reach_ / 0.5)))

        def floor_(a_):
            # (the map ends half a metre before an edge: from out there only a step back towards it counts)
            c_, z_, was_ = math.cos(a_), math.sin(a_), d0_
            for k_ in range(1, n_ + 1):
                b_ = beside_(me[0] + c_ * reach_ * k_ / n_, me[1] + z_ * reach_ * k_ / n_)
                if b_ > 0.3 and b_ > was_ - 0.12:
                    return False
                was_ = b_
            return True

        def crack_():
            # (its way may cross a crack between two pieces of the map, a stride wide: the planner knows)
            gap_, d_ = 0.0, math.dist(to_[:2], me[:2])
            for k_ in range(1, int(min(d_, 6.0) / 0.4) + 2):
                q_ = min(1.0, k_ * 0.4 / max(d_, 0.01))
                gap_ = 0.0 if beside_(me[0] + (to_[0] - me[0]) * q_, me[1] + (to_[1] - me[1]) * q_) < 0.3 else gap_ + 0.4
                if gap_ > 2.4:
                    return False
            return True
        if floor_(way_) or to_ is not None and crack_():
            self._pit_ok = (now, way_)
            return
        SC['pit_guard'] = SC.get('pit_guard', 0) + 1
        side_ = getattr(self, '_pit_side', 1.0)
        for t_ in (0.35, -0.35, 0.7, -0.7, 1.1, -1.1, 1.5, -1.5):
            if floor_(way_ + side_ * t_):
                a_ = way_ + side_ * t_ - yaw_
                self._pit_side = side_ if t_ > 0 else -side_         # (the same way round the next time, not to and fro)
                over += [(0x20, math.cos(a_) * mag_), (0x24, math.sin(a_) * mag_ * sg_)]
                break
        else:
            SC['pit_stops'] = SC.get('pit_stops', 0) + 1
            over += [(0x20, 0.0), (0x24, 0.0)]
        over.append((0x38, int(mv_.get(0x38, 0)) & ~1))

    def hazard_guard(self, me, over):
        """The clamp only moved ROUTE goals, so fights, hunts, the nav planner's path and strafes still walked into the
        laser mesh. This is the last word on every move while a no-go circle is in force.
        Within 2.5 m of a padded circle the part of the move toward it is taken out (the bot slides round it at the
        same speed); inside the padded circle it walks straight out."""
        hz_ = hazard_active()
        if not hz_:
            return
        f_, s_ = None, 0.0
        for o_, v_ in over:
            if o_ == 0x20:
                f_ = v_
            elif o_ == 0x24:
                s_ = v_
        if f_ is None:
            return
        sg_ = getattr(self, 'strafe_sign', 1.0) or 1.0
        c_, sn_ = math.cos(self.yaw), math.sin(self.yaw)
        mx_, my_ = c_ * f_ - sn_ * s_ * sg_, sn_ * f_ + c_ * s_ * sg_
        mag_ = math.hypot(mx_, my_)
        if mag_ < 0.05:
            return
        changed_ = False
        for hx_, hy_, r_ in hz_:
            R_ = r_ + HAZARD_PAD
            dx_, dy_ = me[0] - hx_, me[1] - hy_
            d_ = math.hypot(dx_, dy_) or 1e-6
            if d_ > R_ + 2.5:
                continue
            ux_, uy_ = dx_ / d_, dy_ / d_                    # outward
            if d_ < R_:
                mx_, my_ = ux_ * mag_, uy_ * mag_
                changed_ = True
                continue
            in_ = -(mx_ * ux_ + my_ * uy_)
            if in_ > 0:
                mx_, my_ = mx_ + in_ * ux_, my_ + in_ * uy_
                m2_ = math.hypot(mx_, my_)
                if m2_ < 0.15 * mag_:                        # straight at it: go round, one side or the other
                    tx_, ty_ = (-uy_, ux_) if self.i % 2 else (uy_, -ux_)
                    mx_, my_ = tx_ * mag_, ty_ * mag_
                else:
                    mx_, my_ = mx_ / m2_ * mag_, my_ / m2_ * mag_
                changed_ = True
        if not changed_:
            return
        nf_ = c_ * mx_ + sn_ * my_
        ns_ = (-sn_ * mx_ + c_ * my_) / sg_
        over.append((0x20, max(-1.0, min(1.0, nf_))))
        over.append((0x24, max(-1.0, min(1.0, ns_))))
        SC['hazard_guard'] = SC.get('hazard_guard', 0) + 1

    def nav_goal(self, me):
        """The nearest opponent, blocked ones included (that is where a route helps most). Strike mode: you."""
        # after repeated stuck events in one
        # spot the bot gets another goal 15-40 m away for 10 s (see the stuck handler)
        self.route_direct = False
        # the teacher's help (teacher.py: 'the path is right here') comes first
        tg_ = getattr(self, 'teacher_goal', None) if STRIKE_ROUTE else None
        if tg_:
            if time.time() < tg_[1] and math.dist(me[:2], tg_[0][:2]) > 1.8:
                self.route_direct = bool(tg_[2])
                return hazard_clamp(tg_[0], me)
            self.teacher_goal = None
        ov_ = getattr(self, 'goal_override', None)
        if ov_ and time.time() < ov_[1]:
            return ov_[0]
        # 04:50 explore mode (CB_EXPLORE=1, maptour.py): outside a fight, head for the edge of what is known - a walked
        # cell with few walked steps out of it, 10-60 m away - so the floor learning covers the whole map
        if EXPLORE and isinstance(NAV, FloorNav) and NAV.c and self.state not in ('fight', 'disengage', 'ambush'):
            fr_ = getattr(self, 'frontier', None)
            if fr_ and time.time() < fr_[1] and math.dist(me[:2], fr_[0][:2]) > 3.0:
                return fr_[0]
            keys_ = list(NAV.c.keys())
            best_ = None
            traps_ = NAV.traps()
            for k_ in random.sample(keys_, min(80, len(keys_))):
                if k_ in traps_:
                    continue                     # 15 Dec: no frontier goals in a cell with no way back out
                c_ = NAV.c[k_]; d_ = math.dist(me[:2], c_[:2])
                if not 10.0 <= d_ <= 60.0:
                    continue
                deg_ = len(NAV.links.get(k_, ())) + 3 * min(NAV.bad.get(k_, 0), 3)
                if best_ is None or deg_ < best_[0]:
                    best_ = (deg_, c_)
            if best_:
                self.frontier = (best_[1], time.time() + 20.0)
                SC['frontiers'] = SC.get('frontiers', 0) + 1
                return best_[1]
        if self.gets_you_up():
            return revive_spot(me)                    # a step from your Ghost, so that it is in front of its eyes
        job_ = self.revive_job()
        if job_:
            return job_[1] if math.dist(me[:2], job_[1][:2]) > 0.8 else None
        if HOLD_JOB.get('spots', {}).get(self.i):
            sp_ = HOLD_JOB['spots'][self.i]
            return sp_ if math.dist(me[:2], sp_[:2]) > 1.2 else None      # on the spot: stand (and shoot)
        if RAID is not None and RAID.on:
            rg_ = RAID.goal(self.i, me)               # its job in this part of the raid (False: none)
            if rg_ is not False:
                return rg_
        if STRIKE_ROUTE and USE_JOB.get('bot') == self.i and USE_JOB.get('spot'):
            sp_ = USE_JOB['spot']
            return sp_ if math.dist(me[:2], sp_[:2]) > 1.0 else None      # at the spot: stand and hold
        if STRIKE_ROUTE:
            return hazard_clamp(self.route_goal(me), me)
        if FOLLOW:
            try:
                you = actions.pose(self.g, 0)
            except OSError:
                you = None
            if you and math.dist(me[:2], you[0][:2]) > (self.who.follow_m() if self.who else 7.0):
                return you[0]
            return None
        best, bd = None, 1e9
        # with a leash (arenas, raids) a bot hunts only enemies within the leash of you, and with none it comes back
        # to you - the fight is where you are, as in a strike
        you_ = None
        if LEASH_M is not None:
            try:
                you_ = actions.pose(self.g, 0)
            except OSError:
                you_ = None
        for e in (list(ENEMIES.values()) if PVE else []):
            if you_ and math.dist(you_[0][:2], e['pos'][:2]) > LEASH_M:
                continue
            d = math.dist(me[:2], e['pos'][:2])
            if d < bd:
                best, bd = e['pos'], d
        if you_ and best is None:
            return you_[0] if math.dist(me[:2], you_[0][:2]) > 6.0 else None
        if not PVE_ONLY:
            for j in range(12):
                if j == self.i or team_of(j) == self.team:
                    continue
                try:
                    pz = actions.pose(self.g, j)
                except OSError:
                    continue
                if pz and math.dist(me[:2], pz[0][:2]) < bd:
                    best, bd = pz[0], math.dist(me[:2], pz[0][:2])
        return best

    def nav_waypoint_to(self, me, goal, now):
        """Next nav-mesh waypoint toward `goal` (re-planned each second); None when the straight way is fine."""
        dt_ = getattr(self, 'detour', None)
        if dt_ is not None:
            if now < getattr(self, 'detour_until', 0) and math.dist(dt_[:2], me[:2]) > 1.0:
                return dt_
            self.detour = None
        # 22:15 (hold: 6% in the zone): the cached route belonged to whatever goal asked first - a hunt route to the
        # enemy - and 'back to the zone' in the same step got that route's waypoint. Re-plan when the goal changes.
        g_ = getattr(self, 'navt_goal', None)
        if now >= getattr(self, 'navt_at', 0) or g_ is None or math.dist(g_[:2], goal[:2]) > 3.0:
            self.navt_goal = tuple(goal)
            self.navt_at = now + 1.5 + 0.07 * (self.i % 5)      # 21:45: staggered, a little less often
            pth = on_ground(NAV.path(me, goal), me)
            # a detour of more than 30 % means there is something in the way
            if pth and len(pth) > 1:
                L = sum(math.dist(pth[i][:2], pth[i + 1][:2]) for i in range(len(pth) - 1))
                # a goal on another floor always takes the
                # route (the straight line runs into the wall under the stairs), and so does a bot that just got stuck
                self.navt_path = pth if (L > 1.3 * math.dist(me[:2], goal[:2]) + 1.0 or getattr(self, '_force_route', False)
                                         or abs(goal[2] - me[2]) > 1.5 or now < getattr(self, 'route_forced_until', 0)
                                         or (RAID is not None and RAID.on and not straight_walk(me, goal))) else None
            else:
                self.navt_path = None
            if self.navt_path:
                self.nav_routes = getattr(self, 'nav_routes', 0) + 1
        pth = getattr(self, 'navt_path', None)
        # a waypoint counts as reached only once the bot is up
        # at its height too - standing UNDER a ledge point used to drop it, and climb() then never saw the ledge
        # (a bot on its way down to you turned round at the edge for ten seconds: in a raid the landing of a drop counts as reached only
        # down there)
        raid_ = RAID is not None and RAID.on
        while pth and math.dist(pth[0][:2], me[:2]) < 1.6 and pth[0][2] - me[2] < 0.8 and not (raid_ and me[2] - pth[0][2] > 2.5) and corner_done(me, pth):
            pth.pop(0)
        self.path_used = ('navt', now)        # 16 Dec 10:00: which route climb() should look at
        return pth[0] if pth else None

    def learn_strafe(self, me, fwd, strafe, now):
        """Which way +strafe moves the bot (left or right of its yaw), from its own motion half a second later."""
        if not hasattr(self, 'strafe_sign'):
            self.strafe_sign, self._sv = 1.0, []
        self._sv = [x for x in self._sv if now - x[0] < 0.6] + [(now, me[:2], self.yaw, fwd, strafe)]
        t0, p0, y0, f0, s0 = self._sv[0]
        if now - t0 > 0.45 and abs(s0) > 0.6 and abs(f0) < 0.3:
            dx, dy = me[0] - p0[0], me[1] - p0[1]
            if math.hypot(dx, dy) > 0.5:
                side = math.sin(math.atan2(dy, dx) - y0)       # +1: moved to the left of where it faced
                vote = 1 if side * s0 > 0 else -1
                self.strafe_votes = getattr(self, 'strafe_votes', 0) + vote
                # (offline: a bot sent to the well circled away from it): the sign was one bot's own running
                # vote, and a few noisy ones at the start of a run turned it round (281 runs in brainsrun.txt: +1 nearly
                # everywhere, up to 162 votes to none, but -1 for up to four bots of a run while the count was small); such a bot
                # walks to the wrong side of every goal. Measured once: + is to the left. All bots vote together, and
                # only a clear majority against it (20 votes) turns it.
                STRAFE_VOTES[0] += vote
                self.strafe_sign = -1.0 if STRAFE_VOTES[0] <= -20 else 1.0
            self._sv = []

    def nav_waypoint(self, me, now):
        if NAV is None:
            return None
        pth = getattr(self, 'nav_path', None)
        if now >= getattr(self, 'nav_at', 0) or (STRIKE_ROUTE and getattr(self, '_nav_direct', False) and not pth):
            self.nav_at = now + 1.0
            goal = self.nav_goal(me)
            self._nav_direct = False
            # on a strike route no goal means hold here (a yield, the end of your path): step() stands still
            # instead of walking a random heading (the old fallback, which looked like jittering in a pocket)
            self.route_hold = bool(STRIKE_ROUTE) and goal is None
            if STRIKE_ROUTE and goal is not None and getattr(self, 'route_direct', False):
                # on your path: straight to the point of it (route_pursuit), refreshed 3 times a second
                self.nav_path = [list(goal[:3])]
                self.nav_at = now + 0.3
                self._nav_direct = True
            else:
                self.nav_path = on_ground(NAV.path(me, goal), me) if goal else None
                if goal is not None and not self.nav_path and (STRIKE_ROUTE or HOLD_JOB.get('spots', {}).get(self.i) or (RAID is not None and RAID.on)):
                    # no route over the AI mesh (the bot or the goal is off it): head for the goal itself
                    # instead of a random heading
                    self.nav_path = [list(goal[:3])]
                    SC['nav_noroute'] = SC.get('nav_noroute', 0) + 1
            if self.nav_path:
                self.nav_routes = getattr(self, 'nav_routes', 0) + 1
        pth = getattr(self, 'nav_path', None)
        # a waypoint counts as reached only once the bot is up
        # at its height too - standing UNDER a ledge point used to drop it, and climb() then never saw the ledge
        raid_ = RAID is not None and RAID.on                 # (the landing of a drop: only down there)
        while pth and math.dist(pth[0][:2], me[:2]) < 1.6 and pth[0][2] - me[2] < 0.8 and not (raid_ and me[2] - pth[0][2] > 2.5) and corner_done(me, pth):
            pth.pop(0)
        self.path_used = ('nav', now)
        return pth[0] if pth else None

    def aim_note(self, now, tgt, dist, me, why):
        """(raid: 4 to 18 shots a bot in 20 s, with an enemy in sight 60 % of the time and the crosshair on it a
        quarter of it): counts what held the trigger this step, and writes it down for afterwards (AIMLOG: time, bot, enemy,
        metres, the real look's error to the aim point in metres sideways and up, what held it, magazine, gun, state)."""
        w_ = self.__dict__.setdefault('why', {})
        w_[why] = w_.get(why, 0) + 1
        if getattr(self, '_noted', None) != tgt[0]:
            self._noted = tgt[0]
            self.tgt_n = getattr(self, 'tgt_n', 0) + 1
        if AIMLOG[0] is not None:
            e_, self.look_err = getattr(self, 'look_err', None), None
            try:
                AIMLOG[0].write(f"{now:.2f},{self.i},{tgt[0][1] if isinstance(tgt[0], tuple) else tgt[0]},{(ENEMIES.get(tgt[0]) or {}).get('type')},{dist:.1f},"
                                + (f"{e_[0] * e_[2]:.2f},{e_[1] * e_[2]:.2f}," if e_ else ',,')
                                + f"{why},{getattr(self, '_mag_prev', None)},{getattr(self, 'cur_slot', 0)},{getattr(self, 'state', '')},"
                                  f"{me[0]:.1f},{me[1]:.1f},{me[2]:.1f},{self.real_shots}\n")
                AIMLOG[1] += 1
                if AIMLOG[1] % 600 == 0:
                    AIMLOG[0].flush()
                if AIMLOG[1] > 3000000:
                    AIMLOG[0].close(); AIMLOG[0] = None
            except (OSError, ValueError):
                AIMLOG[0] = None

    def enemy_aim_addr(self, tgt):
        """(address, m above it) of the point the lock-on follows on an AI target, or None. The in-game cave and the
        check of the real look must both read THIS point. They did not: a body part that once read as no place near its
        enemy went on a list for good, and from then on the cave aimed at the feet (+0.25 m) of every enemy whose body used
        that memory again, while the check asked for the chest - 'real look off the torso', and no shot. In a raid, with
        hundreds of Vex, most of that memory was on the list after a few minutes. Now: a part is left out for 2 s, for that
        one enemy; without it the point is 1.1 m over the feet."""
        e_ = ENEMIES.get(tgt[0]) or {}
        pa_, now_ = e_.get('pa'), time.time()
        self.aim_side = (0.0, 0.0)              # m aside of that point, x and y of the world
        if pa_ and now_ - BAD_PA.get((pa_, tgt[0]), -99.0) > 2.0:
            # (in the Prison of Elders: bots aimed at (0, 0, nan), 0 hits in 409 shots): a body part that does not
            # read as a real point within 6 m of the listed enemy is not aimed at; its transform is
            try:
                p_ = struct.unpack('<3f', self.g.p.read(pa_, 12))
                if all(math.isfinite(v) and abs(v) > 1e-3 for v in p_) and math.dist(p_, tgt[1][:3]) < (6.0 if not e_.get('object') else 3.0):
                    if e_.get('object'):
                        return pa_, 0.0
                    # at its weak spot, where that is known (WeakSpot); else one height after another until it shows
                    body_ = e_.get('body')
                    if body_ is not None:
                        got_ = WEAK.at(body_, enemy_frame(self.g, e_)[1])
                        if got_ is not None:
                            self.aim_up, self.aim_side = (tgt[0], None, got_[0]), got_[1:]
                            return pa_, got_[0]
                        up_ = getattr(self, 'aim_try', None)
                        if up_ is None or up_[0] != tgt[0] or now_ - up_[3] > 1.0:
                            up_ = self.aim_try = (tgt[0], body_, WEAK.next_up(body_, part_low(self.g, e_, p_), name_of(e_)), now_)
                        if up_[2] is not None:
                            self.aim_up = (tgt[0], None, up_[2])
                            return pa_, up_[2]
                    up_ = getattr(self, 'aim_up', None)
                    if up_ is not None and up_[1] is None:
                        up_ = None
                    if up_ is None or up_[0] != tgt[0]:
                        k_ = e_.get('kind') or e_.get('type')
                        up_ = self.aim_up = (tgt[0], k_, AIMZ.pick(k_))
                    return pa_, up_[2]
            except (OSError, struct.error):
                pass
            BAD_PA[(pa_, tgt[0])] = now_
            SC['pve_bad_part'] = SC.get('pve_bad_part', 0) + 1
            if len(BAD_PA) > 4000:
                BAD_PA.clear()
        if e_.get('th') is None or e_.get('object'):
            return None
        try:
            import goto as _gt
            return (self.g.p.u(self.g.base + _gt.TRANSFORM_BASE, 'Q') + (e_['th'] & 0x1FFF)
                    * self.g.p.u(self.g.base + _gt.TRANSFORM_STRIDE, 'I') + 0xE0), PVE_FEET_Z
        except (OSError, struct.error):
            return None

    def enemy_aim_point(self, tgt):
        """where the lock-on aims at an AI target (enemy_aim_addr, read now), or None."""
        e_ = ENEMIES.get(tgt[0]) or {}
        if e_.get('object'):
            return tuple(e_['pos'][:3])
        a_ = self.enemy_aim_addr(tgt)
        if a_ is None:
            return None
        try:
            x_, y_, z_ = struct.unpack('<3f', self.g.p.read(a_[0], 12))
        except (OSError, struct.error):
            return None
        if math.dist((x_, y_), tgt[1][:2]) > 3.0:         # not this enemy's transform (stale handle): no shot
            SC['pve_aim_far'] = SC.get('pve_aim_far', 0) + 1
            return None
        return x_ + self.aim_side[0], y_ + self.aim_side[1], z_ + a_[1]

    def god_look_ok(self, tgt, me):
        """12:30: the body turns to the in-game aim at the game's own rate: no shot until its REAL look (unit +0x150)
        is within ~0.3 m sideways / 0.5 m vertically of the target's torso."""
        try:
            _, uh = actions.unit_record(self.g, self.i)
            import goto as _goto
            lx, ly, lz = struct.unpack('<3f', self.g.p.read(_goto._object(self.g.p, self.g.base, uh) + 0x150, 12))
        except (OSError, struct.error):
            return False
        tx, ty, tz = tgt[1][0], tgt[1][1], tgt[1][2] + GOD_AIM_Z
        if isinstance(tgt[0], tuple):
            # for an AI target the lock-on aims at its
            # transform + PVE_AIM_Z, so the look is checked against that same point (the squad reader's body-part
            # position is another point of the body)
            ap_ = self.enemy_aim_point(tgt)
            if ap_ is None:
                return False
            # (with the same lead the lock-on takes, or a Vex that walks across is never "on it")
            v_ = (ENEMIES.get(tgt[0]) or {}).get('vel') or (0.0, 0.0, 0.0)
            tx, ty, tz = (ap_[k_] + v_[k_] * PVE_LEAD for k_ in range(3))
        ez = me[2] + GOD_EYE[0]
        d_ = max(math.hypot(tx - me[0], ty - me[1]), 0.5)
        e_y = wrap(math.atan2(ty - me[1], tx - me[0]) - math.atan2(ly, lx))
        e_p = math.atan2(tz - ez, d_) - math.atan2(lz, math.hypot(lx, ly))
        self.look_err = (e_y, e_p, d_)
        # 17:40 (lock-on): fire once the real look is on the torso (0.45 m sideways, 0.6 m up/down), not a 0.3 m spot
        # 16 Dec 00:45: 'look off the torso' is now the main held-fire reason (875 of 953 steps): tolerance A/B via
        # CB_LOOK_W / CB_LOOK_H (default 0.45 / 0.6 m)
        w_, h_ = LOOK_W, LOOK_H
        if isinstance(tgt[0], tuple) and not (ENEMIES.get(tgt[0]) or {}).get('object'):
            # a weak spot is a hand wide, and 0.45 m beside it is a hit in the arm at best. How steady the look has to be is a
            # habit of each bot (coach.py look_w: tighter while its shots go wide, looser while they are good); held up for half a
            # second with the enemy in sight, it takes the shot it has
            t_ = time.time()
            if getattr(self, '_look_on', (None, 0.0, 0.0))[0] != tgt[0] or t_ - self._look_on[2] > 0.4:
                self._look_on = (tgt[0], t_, t_)
            t0_ = self._look_on[1]
            self._look_on = (tgt[0], t0_, t_)
            w_ = COACH.habit(self.i, 'look_w', LOOK_PVE) if COACH is not None and hasattr(COACH, 'on_shot') else LOOK_PVE
            w_ = min(LOOK_W, w_ + 0.6 * max(0.0, t_ - t0_ - 0.5))
            h_ = min(LOOK_H, 1.2 * w_)
        ok_ = abs(e_y) < math.atan2(w_, d_) and abs(e_p) < math.atan2(h_, d_)
        if ok_ and isinstance(tgt[0], tuple):
            self._look_on = (tgt[0], time.time(), time.time())                       # (the next shot waits for its own look)
        return ok_

    def back_to_you(self, me):
        """Your place, when this bot is a person on your side who likes to be nearer to you than this; else None."""
        most, you = self.who.side_m(), POSES.get(0)
        if most is None or you is None or self.team != team_of(0) or math.dist(you[:2], me[:2]) <= most:
            return None
        return tuple(you[:3])

    def decide_state(self, tgt, me, dist, hidden_, juking, fwd, strafe, now):
        """States: aggressive in a fight, flee to cover/team/high ground to reload and regenerate, hunt,
        ambush... Picks this bot's state and returns the move (fwd, strafe) for it.
          fight      target in sight: push and finish it (no reload with rounds left, melee in lunge range)
          disengage  shields broken (>= SHIELD_BREAK damage in 3 s) and not winning, or empty with the enemy close:
                     run toward the nearest teammate (else away), sprint, reload, wait out the shield regen (5 s
                     without damage), then hunt again
          ambush     sees the target, the target is not looking at it, magazine full, 10+ m: hold still and open fire
          hunt       contact lost: sprint the nav route to where the target was last seen
          roam       nothing known: stay near the team, else wander"""
        enemies = [(j, p_) for j, p_ in POSES.items() if p_ is not None and j != self.i and team_of(j) != self.team
                   and not (j == 0 and SPARE_YOU)]
        if PVE:                       # 15:30: the game's own combatants count as enemies for every state decision
            enemies += [(eid_, e_['pos']) for eid_, e_ in ENEMIES.items() if e_.get('pos')]
        mates = [(j, p_) for j, p_ in POSES.items() if p_ is not None and j != self.i and team_of(j) == self.team]
        near_en = sum(1 for _, p_ in enemies if math.dist(p_[:2], me[:2]) < 25)
        near_tm = sum(1 for _, p_ in mates if math.dist(p_[:2], me[:2]) < 20)
        dmg3 = sum(d_ for t_, d_ in self.dmg_taken if now - t_ < 3.0)
        dealt3 = sum(d_ for t_, d_ in self.dmg_dealt if now - t_ < 3.0)
        last_hit = max((t_ for t_, _ in self.dmg_taken), default=-99.0)
        seen = bool(tgt) and not hidden_
        # 03:55 (mission run: 2000+ state changes per bot in 7 min, hunt<->fight every 0.1 s): the line-of-sight answer
        # flickers; a target seen within the last 0.4 s still counts as seen for the choice of state
        seen_state_ = seen or (bool(tgt) and now - getattr(self, 'seen_last_t', -99.0) < 0.4)
        if seen:
            if not getattr(self, 'was_seen', False):
                self.seen_at, self.react_open = now, True          # scorecard: reaction from first sight
            self.last_seen = (now, tuple(tgt[1]))
        self.was_seen = seen
        if seen:
            SC['seen_steps'] += 1
            self.seen_last_t = now
        mag = getattr(self, '_mag_prev', None)
        old = self.state
        # an enemy with its super out within 40 m
        sup_ = [(j, p_) for j, p_ in enemies if now < SUPER_ACTIVE.get(j, 0) and math.dist(p_[:2], me[:2]) < 40]
        # 2.5+ m below the target inside 15 m is a
        # losing fight - break off and climb to a spot at the target's height instead
        low_ = seen and tgt and (tgt[1][2] - me[2]) > HIGH_GROUND and dist < 15
        if RAID is not None and RAID.must(self.i):
            st = 'fight' if seen_state_ else 'hunt'          # no cover, no way back
        elif sup_:
            st = 'evade'
            self.evade_from = min(sup_, key=lambda e_: math.dist(e_[1][:2], me[:2]))[1]
        elif self.state == 'reposition' and now - self.state_since < 6.0 and getattr(self, 'repo_goal', None) \
                and math.dist(self.repo_goal[:2], me[:2]) > 2.5:
            st = 'reposition'
        elif low_ and not OBJECTIVE and self.find_high_spot(me, tgt, now):   # 22:15: not off the objective
            st = 'reposition'
        elif self.state == 'disengage' and (now < self.flee_until or now - last_hit < SHIELD_REGEN):
            st = 'disengage'
        elif seen_state_ and ((dmg3 >= (self.who.shield_break(SHIELD_BREAK, now) if self.who else SHIELD_BREAK) and (near_en > near_tm or dealt3 < dmg3))
                       or (mag == 0 and dist < 15 and dist > MELEE_LUNGE)
                       # 15:45 (good players): outnumbered by two or more and not winning -> fall back to the team and
                       # make them come through a corner one at a time, instead of taking the 1v3 in the open
                       or (near_en >= near_tm + 3 and dealt3 <= dmg3 and dmg3 > 0)):
            # shields broken and taking more than
            # it gives (or outnumbered, or empty up close) -> the nearest spot the enemy cannot shoot into, then reload
            # and regenerate there
            st = 'disengage'
            self.flee_until = now + 2.5
            # (in the raid: from the Templar, whom nothing hurts, not from the Goblin it shoots at)
            self.cover = (RAID.refuge(me) if RAID is not None and RAID.on else None) or (self.find_cover(me, tgt[1], now) if tgt else None)
            self.peek_side = random.choice((1, -1))     # 15:45: which shoulder to peek from
        elif seen_state_:
            st = 'fight'
            if old != 'fight' and dist > 10 and mag and self.mag_cap and mag >= self.mag_cap and not self.target_sees_me(tgt, me):
                st = 'ambush'
            elif old == 'ambush' and now - self.state_since < 4.0 and not self.target_sees_me(tgt, me):
                st = 'ambush'
        elif self.last_seen and now - self.last_seen[0] < 15.0:
            st = 'hunt'
        elif self.who and self.back_to_you(me):
            # nobody in sight, and you are far: whoever plays to play with you comes to you instead (as a hunt that ends where you stand)
            self.last_seen = (now - 14.5, self.back_to_you(me))
            st = 'hunt'
        elif tgt and HUNT_ALWAYS:
            # 13 Dec 21:17 (600 s run: 'roam' 210-285 s per bot, 'fight' 6-17 s, 5 kills): a bot that has a target but has
            # not seen it for 15 s went back to wandering. Pros find fights: hunt the target's position (what radar and
            # sound give a player), refreshed each step and never counted as a sighting.
            self.last_seen = (now - 14.5, tuple(tgt[1]))
            st = 'hunt'
        else:
            st = 'roam'
        if st != old:
            if st == 'disengage':
                SC['dis_n'] += 1
            elif old == 'disengage':
                SC['dis_ok'] += 1              # left disengage alive
            # 03:15 (kills fell to 12 with ~70% of the time hunting): how long a hunt takes to reach a fight
            if st == 'hunt':
                self.hunt_t0 = now
            elif st == 'fight' and old == 'hunt' and getattr(self, 'hunt_t0', None) is not None:
                SC.setdefault('contact', []).append(round(now - self.hunt_t0, 1))
                self.hunt_t0 = None
            self.state, self.state_since = st, now
            self.state_changes = getattr(self, 'state_changes', 0) + 1
        self.state_time[st] = self.state_time.get(st, 0.0) + 0.04

        def toward(goal):
            wp = self.nav_waypoint_to(me, goal, now) if (NAV is not None and hasattr(NAV, 'nm')) else None
            pt = wp if wp is not None else goal
            md = math.atan2(pt[1] - me[1], pt[0] - me[0]) - self.yaw
            return math.cos(md), math.sin(md) * self.strafe_sign

        if st == 'fight' and tgt:
            if not juking:
                # 15:10: push only while closing in raises this gun's damage per second (a shotgun pushes, a scout holds
                # its range and strafes); finish low targets regardless (it dealt more than it took lately)
                sl_ = getattr(self, 'cur_slot', 0)
                closer_ = max(1.0, dist * 0.6)
                gain_ = slot_dps(sl_, closer_, self.wkey(sl_)) > 1.15 * slot_dps(sl_, dist, self.wkey(sl_))
                winning_ = dealt3 > dmg3 + 40 or near_tm >= near_en + 1    # attack together in a 2v1
                fwd = (1.0 if dist > MELEE_LUNGE else 0.6) if (gain_ or winning_) else 0.0
                # a squad the script waits on is pushed at any distance - it holds the door; only the others are fought from the path)
                wanted_ = bool(tgt) and isinstance(tgt[0], tuple) and bool((ENEMIES.get(tgt[0]) or {}).get('wanted'))
                if STRIKE_ROUTE and fwd > 0 and dist > 12 and not wanted_:
                    # no straight push across a room on a strike route (into crates and walls): hold and shoot
                    fwd = 0.0
        elif st == 'ambush':
            fwd, strafe = 0.0, 0.0                               # hold the angle, open with a full magazine
            self.crouch_until = now + 0.2                        # 15:40: crouched (off the radar, a smaller target)
        elif st == 'disengage' and getattr(self, 'cover', None) and math.dist(self.cover[:2], me[:2]) > 1.2:
            fwd, strafe = toward(self.cover)
        elif st == 'disengage' and getattr(self, 'cover', None):
            fwd, strafe = 0.0, 0.0                  # in cover: hold, reload (not in sight), let the shields come back
            # 15:45 (good players peek): once the shields are mostly back (4 s untouched) and the magazine is full,
            # shoulder-peek - strafe out 0.35 s, back 0.5 s - so the fight restarts on its terms (the fight state takes
            # over the moment the target is in sight and firing is on)
            if now - last_hit > 0.8 * SHIELD_REGEN and (not self.mag_cap or (mag or 0) >= self.mag_cap):
                ph_ = (now - self.state_since) % 0.85
                strafe = (1.0 if ph_ < 0.35 else -0.6) * getattr(self, 'peek_side', 1)
                SC['peeks'] = SC.get('peeks', 0) + (1 if ph_ < 0.04 else 0)
        elif st == 'disengage':
            if mates:
                goal = min(mates, key=lambda m_: math.dist(m_[1][:2], me[:2]))[1]
            elif tgt:
                ax_, ay_ = me[0] - tgt[1][0], me[1] - tgt[1][1]
                n_ = math.hypot(ax_, ay_) or 1.0
                goal = (me[0] + ax_ / n_ * 12, me[1] + ay_ / n_ * 12, me[2])
            else:
                goal = me
            if math.dist(goal[:2], me[:2]) > 3:
                fwd, strafe = toward(goal)
            self.disengage_sprint = True
        elif st == 'hunt' and self.last_seen:
            # 15:45 (good players flank): far from the last sighting, take a lane 9 m to one side of the straight line
            # (the side away from the nearest teammate, so the team comes from two angles); straight in for the last 12 m
            ls_ = self.last_seen[1]
            d_ls = math.dist(ls_[:2], me[:2])
            goal = ls_
            # on a strike
            # route a hunt does not flank 9 m off the line or cut straight at the enemy across the room: it walks YOUR
            # path toward the fight (a few points past its own place) until the enemy is within 12 m
            wanted_h = bool(tgt) and isinstance(tgt[0], tuple) and bool((ENEMIES.get(tgt[0]) or {}).get('wanted'))
            if STRIKE_ROUTE and d_ls > 12 and not wanted_h:
                try:
                    goal = STRIKE_ROUTE[min(self.route_track(me) + 4, len(STRIKE_ROUTE) - 1)]
                    SC['hunt_on_path'] = SC.get('hunt_on_path', 0) + 1
                except Exception:  # noqa: BLE001
                    goal = ls_
            elif d_ls > 12:
                ux_, uy_ = (ls_[0] - me[0]) / d_ls, (ls_[1] - me[1]) / d_ls
                side_ = getattr(self, 'flank_side', None)
                if side_ is None or now - getattr(self, 'flank_t', -99) > 15:
                    side_ = 1 if random.random() < 0.5 else -1
                    if mates:
                        mm_ = min(mates, key=lambda m_: math.dist(m_[1][:2], me[:2]))[1]
                        side_ = -1 if ((mm_[0] - me[0]) * -uy_ + (mm_[1] - me[1]) * ux_) > 0 else 1
                    self.flank_side, self.flank_t = side_, now
                gx_ = me[0] + ux_ * (d_ls - 8) - uy_ * 9 * side_
                gy_ = me[1] + uy_ * (d_ls - 8) + ux_ * 9 * side_
                # 21:45: the lane check (a nav-mesh locate) ran every step for every hunting bot and the loop fell
                # from 25 to 17 Hz once bots hunt all the time: checked once a second, the answer kept
                fl_ = getattr(self, '_flank_ok', None)
                if fl_ is None or now - fl_[0] > 1.0 or math.dist(fl_[1], (gx_, gy_)) > 4.0:
                    ok_ = NAV is None or not hasattr(NAV, 'nm') or NAV.nm.locate(gx_, gy_, ls_[2]) is not None
                    self._flank_ok = fl_ = (now, (gx_, gy_), ok_)
                if fl_[2]:
                    goal = (gx_, gy_, ls_[2])
                SC['flank_steps'] = SC.get('flank_steps', 0) + 1
            fwd, strafe = toward(goal)
        elif st == 'evade':
            ax_, ay_ = me[0] - self.evade_from[0], me[1] - self.evade_from[1]
            n_ = math.hypot(ax_, ay_) or 1.0
            fwd, strafe = toward((me[0] + ax_ / n_ * 15, me[1] + ay_ / n_ * 15, me[2]))
        elif st == 'reposition':
            fwd, strafe = toward(self.repo_goal)
        elif st == 'roam' and mates and not STRIKE_ROUTE:
            # (not on a strike route - there 'roam' pulled a bot that got 8 m+ ahead of everyone back to its
            # nearest teammate, wall-huggers included: following the bad student. Your path leads instead.)
            goal = min(mates, key=lambda m_: math.dist(m_[1][:2], me[:2]))[1]
            if math.dist(goal[:2], me[:2]) > 8:
                fwd, strafe = toward(goal)
        if OBJECTIVE:
            # the objective circle wins over every state.
            # Outside it -> straight back in (sprinting); inside, any move that would take the bot out is cut, so it
            # fights, strafes and takes cover only within the circle.
            ox_, oy_, oz_, or_ = OBJECTIVE
            d_o = math.dist(me[:2], (ox_, oy_))
            inside_ = zone_inside(me, ox_, oy_, oz_, or_)       # 16 Dec 07:15 (B8): same floor too, as capture counts it
            dt_o = min(0.5, now - getattr(self, '_obj_t', now)); self._obj_t = now      # 21:35: real step time (hz varies)
            OBJ_TIME['in' if inside_ else 'out'] = OBJ_TIME.get('in' if inside_ else 'out', 0.0) + dt_o
            if not inside_:
                # 16 Dec 07:15 (B8: the return bypassed FloorNav - toward() routes only on the game's nav mesh): on walked
                # floor, follow the FloorNav route to the zone (a zone on another floor is reached by its stairs)
                pt_ = None
                if NAV is not None and not hasattr(NAV, 'nm'):
                    try:
                        pt_ = self.nav_waypoint_to(me, (ox_, oy_, oz_), now)
                    except Exception:  # noqa: BLE001
                        pt_ = None
                fwd, strafe = toward(pt_ if pt_ is not None else (ox_, oy_, oz_))
                self.obj_return = True
            else:
                self.obj_return = False
                mx_ = math.cos(self.yaw) * fwd - math.sin(self.yaw) * strafe * self.strafe_sign
                my_ = math.sin(self.yaw) * fwd + math.cos(self.yaw) * strafe * self.strafe_sign
                nx_, ny_ = me[0] + mx_ * 0.6, me[1] + my_ * 0.6          # where ~0.12 s of this move leads
                if math.dist((nx_, ny_), (ox_, oy_)) > or_ - 0.5:
                    fwd, strafe = toward((ox_, oy_, oz_))
                    fwd, strafe = fwd * 0.5, strafe * 0.5
        # a bot on a hold (a raid plate) fights from inside its box: back into it when pushed out, no pushes out
        hs_ = HOLD_JOB.get('spots', {}).get(self.i)
        if self.gets_you_up():
            at_ = revive_spot(me)
            fwd, strafe = toward(at_) if at_ is not None else (0.0, 0.0)
        elif hs_ is not None:
            # stop as soon as the bot is within 1.2 m of its spot, no strafing on the plate, and a slow approach for the last 3 m
            d_h = math.dist(me[:2], hs_[:2])
            slow_ = COACH.habit(self.i, 'slow_m', 3.0) if COACH is not None else 3.0
            if d_h > 1.2:
                fwd, strafe = toward(hs_)
                if d_h < slow_:
                    fwd, strafe = fwd * 0.4, strafe * 0.4
            else:
                fwd, strafe = 0.0, 0.0
        elif RAID is not None:
            mv_ = RAID.move(self, me, tgt, dist, hidden_, fwd, strafe, toward)      # its job in this part of the raid
            if mv_ is not None:
                fwd, strafe = mv_
        return fwd, strafe

    def aim_height(self, dist, now):
        """15:20 (streamers go for the head): the height above the target's feet to aim at, chosen per range band from
        what each height has really dealt per real shot (WAIM, kept in brain-memory.json '_waim'), trying each now and
        then (epsilon-greedy). Re-chosen at most every 2 s so the aim does not hop between heights mid-burst."""
        # once the game's own precision
        # hits have shown where the crit box is (crit_z: where precision hits landed above the pose point, 5+ hits),
        # aim there always - under fire too, no trying other heights. WAIM (below) is only the fallback before that.
        tg0_ = (getattr(self, 'target', None) or (None,))[0]
        ho_ = ((PER_VICTIM and head_offset(f'p{tg0_}', 15)) or head_offset('you' if tg0_ == 0 else 'bot')) if isinstance(tg0_, int) else None
        if HEAD_ALWAYS and ho_:
            self.aim_z_now = ho_[2]           # 04:20: the median (the mean fell between two bands)
            return self.aim_z_now
        if HEAD_ALWAYS and self.k.get('HEAD_LEARNED'):
            self.aim_z_now = self.k['HEAD_Z']
            tg_ = (getattr(self, 'target', None) or (None,))[0]
            if CRIT_CROUCH[0] >= 5 and isinstance(tg_, int) and player_crouched(self.g, tg_):
                self.aim_z_now = CRIT_CROUCH[1]
            return self.aim_z_now
        if now - max((t_ for t_, _ in self.dmg_taken), default=-99.0) < 0.6:
            self.aim_z_now = LAB_CHEST         # 15:20: under fire, the biggest target (the torso)
            return LAB_CHEST
        if now < getattr(self, 'aim_z_until', 0):
            return self.aim_z_now
        b_ = band_of(dist)
        best_, score_ = LAB_CHEST, -1.0
        for z_ in AIM_HEIGHTS:
            sh_, dm_ = WAIM.get(f'{b_}:{z_:.2f}', [0, 0.0])
            v_ = (dm_ + AIM_PRIOR.get(z_, 40.0) * 5) / (sh_ + 5)         # damage per real shot, with a prior
            if v_ > score_:
                best_, score_ = z_, v_
        if random.random() < 0.1:
            best_ = random.choice(AIM_HEIGHTS)
        self.aim_z_now, self.aim_z_until = best_, now + 2.0
        return best_

    def wkey(self, slot):
        """This bot's weapon in `slot`, as far as we can tell it apart: slot/m<magazine size> (0: not seen yet)."""
        m_ = self.mag_caps.get(slot, 0)
        return f'{slot}/m{m_}' if m_ else None

    def find_cover(self, me, enemy, now):
        """15:10: the nearest nav-mesh spot 2-14 m away whose straight line to the enemy crosses a hole in the walkable
        floor (a wall, pillar or building: clear_shot's own test), reachable without a long detour. None if none."""
        if NAV is None or not hasattr(NAV, 'nm'):
            return None
        cand = [c_ for c_ in NAV.nm.cent if 2.0 <= math.dist(c_[:2], me[:2]) <= 14.0 and abs(c_[2] - me[2]) < 3.0]
        if OBJECTIVE:      # 21:15 holding a zone: cover only inside it (a plate is held from cover ON the plate)
            cand = [c_ for c_ in cand if math.dist(c_[:2], OBJECTIVE[:2]) <= OBJECTIVE[3] - 0.5]
        cand.sort(key=lambda c_: math.dist(c_[:2], me[:2]))
        n_ = 0
        for c_ in cand:
            if n_ >= 25:
                break
            n_ += 1
            if clear_shot((enemy[0], enemy[1], enemy[2]), c_):
                continue
            r_ = NAV.path(me, c_)
            if r_ and sum(math.dist(r_[k][:2], r_[k + 1][:2]) for k in range(len(r_) - 1)) < 1.8 * math.dist(me[:2], c_[:2]) + 4:
                self.covers = getattr(self, 'covers', 0) + 1
                return (c_[0], c_[1], c_[2])
        return None

    def find_high_spot(self, me, tgt, now):
        """A nav-mesh spot 8-30 m from the target, at its height or above, that this bot can route to without a long
        detour (looked up at most every 2 s). Sets self.repo_goal; False when there is none."""
        if now < getattr(self, 'repo_look_at', 0) or NAV is None or not hasattr(NAV, 'nm'):
            return False
        self.repo_look_at = now + 2.0
        tz_ = tgt[1][2]
        cand = [c_ for c_ in NAV.nm.cent if c_[2] >= tz_ - 0.5 and 8 <= math.dist(c_[:2], tgt[1][:2]) <= 30
                and math.dist(c_[:2], me[:2]) < 35]
        cand.sort(key=lambda c_: math.dist(c_[:2], me[:2]))
        for c_ in cand[:6]:
            r_ = NAV.path(me, c_)
            if r_ and sum(math.dist(r_[k][:2], r_[k + 1][:2]) for k in range(len(r_) - 1)) < 2.0 * math.dist(me[:2], c_[:2]) + 8:
                self.repo_goal = (c_[0], c_[1], c_[2])
                self.repos = getattr(self, 'repos', 0) + 1
                return True
        return False

    def target_sees_me(self, tgt, me):
        """Is the target facing this bot (its look within ~35 degrees)? Players' looks are their unit +0x150."""
        try:
            if isinstance(tgt[0], tuple):
                return True
            _, uh = actions.unit_record(self.g, tgt[0])
            import goto as _goto
            lx, ly, _lz = struct.unpack('<3f', self.g.p.read(_goto._object(self.g.p, self.g.base, uh) + 0x150, 12))
            b_ = math.atan2(me[1] - tgt[1][1], me[0] - tgt[1][0])
            return abs(wrap(b_ - math.atan2(ly, lx))) < math.radians(35)
        except (OSError, struct.error):
            return True

    def move_ok(self, me, now, god=False):
        """The game's own moving/airborne fire penalty (aimlab 08:55, 09:45): ease off for the shot; fire at own speed
        <= LAB_MOVE_FIRE on the ground. (Goes once bot shots get their own aim assist.)"""
        tr = [(t_, xy_) for t_, xy_ in self.trail if now - t_ < 0.3]
        speed = math.dist(tr[0][1], tr[-1][1]) / max(tr[-1][0] - tr[0][0], 1e-3) if len(tr) >= 2 else 0.0
        zs = [(t_, z_) for t_, z_ in getattr(self, 'ztrail', []) if now - t_ < 0.3] + [(now, me[2])]
        self.ztrail = zs
        vz = (zs[-1][1] - zs[0][1]) / max(zs[-1][0] - zs[0][0], 1e-3) if len(zs) >= 2 else 0.0
        self.slow_until = now + 0.35
        if god:
            # 15 Dec 22:50 (lab Anomaly, 5 bots: of the steps with a target in sight and the trigger held, 1,456 of 1,771
            # were 'moving/airborne'; Well round: hits per real shot in the air 70.6% vs 76.2% on the ground): with the
            # lock-on re-aiming every tick, a jump or a fast strafe no longer holds fire; only a sprint (gun lowered) does
            return speed <= 7.0
        return speed <= LAB_MOVE_FIRE and abs(vz) <= 0.4

    def catch_sight(self, tgt, now):
        """A person needs a moment when somebody comes into sight: until react_at the lock-on and the trigger wait. Out of sight for less
        than 0.8 s is still the same sight. Kept for each target: looking from one to another and back doesn't make anybody quicker."""
        before, ready = self.sights.get(tgt[0], (-99.0, -99.0))
        if now - before > 0.8:
            wait_ = self.who.reaction(now, expected=now - before < 6.0 or self.state == 'ambush')
            ready = now + wait_
            self.who.new_target(ready)
            SC.setdefault('person_react', {}).setdefault(self.i, []).append(round(wait_, 3))
        self.sights[tgt[0]] = (now, ready)
        self.react_at = max(self.react_at, ready)

    def lab_gate(self, tgt, me, aim, dist, now):
        """13 Dec (aimlab.py): fire only when the body's REAL look (unit +0x150) is inside a fraction of the torso for 2
        steps running and the target's motion is steady; meanwhile correct the command by the real error (integral)."""
        try:
            _, uh = actions.unit_record(self.g, self.i)
            import goto as _goto
            lx, ly, lz = struct.unpack('<3f', self.g.p.read(_goto._object(self.g.p, self.g.base, uh) + 0x150, 12))
        except (OSError, struct.error):
            return False
        hz_ = (getattr(self, 'aim_z_now', LAB_CHEST) if STREAMER else LAB_CHEST) if not isinstance(tgt[0], tuple) else self.head_z(tgt)
        zs = [(t_, z_) for t_, z_ in getattr(self, 'ztrail', []) if now - t_ < 0.25] + [(now, me[2])]
        self.ztrail = zs
        vz = (zs[-1][1] - zs[0][1]) / max(zs[-1][0] - zs[0][0], 1e-3) if len(zs) >= 2 else 0.0
        self.air_now = abs(vz) > 1.5
        # in the air the body moves
        # 4-6 m/s vertically, so the eye we write (+0xA8) and the pitch are taken where the body WILL be when the game
        # uses them (one brain step + one game tick ahead), not where it was
        self.eye_lead = vz * AIR_LAG if self.air_now else 0.0
        ex, ey_, ez = me[0], me[1], me[2] + eye_h() + self.eye_lead
        d_ = max(math.hypot(aim[0] - ex, aim[1] - ey_), 0.5)
        wy = math.atan2(aim[1] - ey_, aim[0] - ex)
        wp = math.atan2(aim[2] + hz_ - ez, d_)
        e_y = wrap(wy - math.atan2(ly, lx)); e_p = wp - math.atan2(lz, math.hypot(lx, ly))
        cy, cp = self.lab_corr
        flinch_ = now - max((t_ for t_, _ in self.dmg_taken), default=-99.0) < FLINCH_S
        if flinch_:
            self.flinches = getattr(self, 'flinches', 0) + 1
            # counter-steer -
            # the command leads the real look back by 60% of its error (capped 0.1 rad) while flinched - and keep
            # shooting whenever the real crosshair is still on the target (below)
            # 13 Dec 19:45 kickscan (eboot 56578, emulator a5784ec): a bot's real look (unit +0x150) did not move at all
            # while it fired 15 shots or while it was shot until it died - the per-tick absolute yaw/pitch we write
            # leaves no room for recoil or flinch. So the counter-steer is OFF (FLINCH_FF); it would only fight the
            # turn toward the target. Kept for a build where flinch does reach the look.
            self.flinch_ff = (max(-0.1, min(0.1, 0.6 * e_y)), max(-0.1, min(0.1, 0.6 * e_p))) if FLINCH_FF else (0.0, 0.0)
        else:
            self.flinch_ff = (0.0, 0.0)
        if abs(e_y) < 0.15 and abs(e_p) < 0.15 and not flinch_:   # near the target, and never learn a flinch (15:10)
            cy, cp = wrap(cy + 0.25 * e_y), cp - 0.25 * e_p
            self.lab_corr = (max(-0.2, min(0.2, cy)), max(-0.2, min(0.2, cp)))
        elif not flinch_:
            # a correction learned in a turn was too big to be 'near the target' ever again, and stayed: the bot stood with its crosshair eleven
            # degrees off and never fired. Far off it fades.
            self.lab_corr = (0.8 * cy, 0.8 * cp)
        hist = self.tgt_hist
        steady = True
        if len(hist) >= 4:
            h_ = len(hist) // 2
            def _v(seg):
                dt_ = seg[-1][0] - seg[0][0]
                return ((seg[-1][1][0] - seg[0][1][0]) / dt_, (seg[-1][1][1] - seg[0][1][1]) / dt_) if dt_ > 0.05 else None
            v1, v2 = _v(hist[:h_ + 1]), _v(hist[h_:])
            if v1 and v2 and math.hypot(v1[0] - v2[0], v1[1] - v2[1]) > LAB_STEADY:
                steady = False
        moving = len(hist) >= 2 and math.dist(hist[0][1][:2], hist[-1][1][:2]) / max(hist[-1][0] - hist[0][0], 1e-3) > 0.5
        if STREAMER:
            # fire whenever the real crosshair is on the
            # torso. No settling, no waiting for the target to be steady, no easing off: volume of fire, as a streamer.
            # 15:10: the angle never falls under MIN_TOL rad (at 40+ m a fraction of a torso is a few mrad: the MIDA was
            # never 'on' there and the bots walked in first). Flinched or not: the REAL look decides (15:20).
            wide_ = self.who.tolerance(now) if self.who else 1.0        # a person shoots when it looks right to them
            on_ = abs(e_y) < wide_ * max(MIN_TOL, math.atan2(0.28 * STREAM_K, d_)) and abs(e_p) < wide_ * max(MIN_TOL, math.atan2(0.45 * STREAM_K, d_))
            # no shot while the bot is rising or falling. In the air the eye
            # point we write (+0xA0, refreshed per brain step) and the body part apart, and D1's own air spread is large.
            if self.air_now and not air_fire_ok():   # a jump rises/falls at 4-6 m/s; slopes and steps stay under ~1
                self.air_holds = getattr(self, 'air_holds', 0) + 1
                on_ = False
            self.lab_settled = self.lab_settled + 1 if on_ else 0
            lh_ = max((t_ for t_, _ in self.dmg_taken), default=None)
            if on_ and lh_ is not None and getattr(self, 'flinch_closed', None) != lh_:
                if now - lh_ < 2.0:
                    SC['flinch_rec'].append(round(now - lh_, 3))   # scorecard: hit -> crosshair back on target
                self.flinch_closed = lh_
            return on_
        k_ = 0.2 if moving else 0.35
        on = abs(e_y) < math.atan2(0.28 * k_, d_) and abs(e_p) < math.atan2(0.45 * (k_ + 0.02), d_)
        self.lab_settled = self.lab_settled + 1 if on else 0
        # 13 Dec 08:55 (aimlab): moving fire is inaccurate in the game itself (shooter at ~1.6 m/s: 1/12 hits with the
        # aim on target; under 1 m/s: 7/11 at 25 m). Like a player: ease off the stick to take the shot.
        tr = [(t_, xy_) for t_, xy_ in self.trail if now - t_ < 0.3]
        speed = math.dist(tr[0][1], tr[-1][1]) / max(tr[-1][0] - tr[0][0], 1e-3) if len(tr) >= 2 else 0.0
        zs = [(t_, z_) for t_, z_ in getattr(self, 'ztrail', []) if now - t_ < 0.3] + [(now, me[2])]
        self.ztrail = zs
        vz = (zs[-1][1] - zs[0][1]) / max(zs[-1][0] - zs[0][0], 1e-3) if len(zs) >= 2 else 0.0
        if abs(vz) > 0.4:                   # 09:45 aimlab: no shots from the air either
            speed = 99.0
        if self.lab_settled >= 1 and steady:
            self.slow_until = now + 0.35
        return self.lab_settled >= 2 and steady and speed <= LAB_MOVE_FIRE

    def head_z(self, tgt):
        if tgt and isinstance(tgt[0], tuple):
            e = ENEMIES.get(tgt[0])
            if e and e.get('object'):
                return 0.0
            return enemy_head(e['type']) if e else ENEMY_HEAD_DEFAULT
        return self.k['HEAD_Z']

    def read_abilities(self, now):
        """Super charge (1.0 = ready) from the body object, every 0.5 s; a drop from ready to < 0.5 is a cast."""
        if now - getattr(self, '_abil_t', 0) < 0.5:
            return
        self._abil_t = now
        try:
            o = body_object(self.g, self.i)
            c = struct.unpack('<f', self.g.p.read(o + SUPER_CHARGE, 4))[0]
            # 15:35: seconds since this bot's last melee (STATUS 21:42 abilscan: body +0x6DB0, reset by a melee)
            sm_ = struct.unpack('<f', self.g.p.read(o + SINCE_MELEE, 4))[0]
            self.since_melee = sm_ if (sm_ == sm_ and 0 <= sm_ < 1e6) else None
        except (OSError, struct.error):
            return
        for e_ in self.super_log:
            if 'hits10' not in e_ and now - e_['t'] >= 10:
                e_['hits10'] = self.hits_total - e_['hits0']
        if not (c == c) or c < -0.01 or c > 1.5:
            self.super_charge = None
            return
        prev = getattr(self, 'super_charge', None)
        self.super_charge = c
        self.charge_hist = getattr(self, 'charge_hist', []) + [(round(now, 1), round(c, 3), int(getattr(self, 'super_until', 0) > now))]
        # 15 Dec 22:30: what really happens after a press (lab: the charge blinks 1 -> 0 -> 1 on a real cast, so 'stays
        # down 2 s' missed casts): charge and held weapon for 6 s after each press
        pa_ = getattr(self, 'super_pressed_at', None)
        if pa_ is not None and now - pa_ < 6.0:
            try:
                import firetest as _ft
                hh_ = hex(_ft.held_handle(self.g, self.i))
            except OSError:
                hh_ = None
            tr_ = SUPER_TRACE.setdefault(f'{self.i}@{pa_:.1f}', [])
            if len(tr_) < 14:
                tr_.append((round(now - pa_, 1), round(c, 2), hh_, getattr(self, 'cur_slot', None)))
        del self.charge_hist[:-600]
        # 22:05: the field also blinks 1 -> 0 -> 1 on its own (melee/sprint?): a cast is a drop within 1.5 s of
        # OUR super press that stays down for 2 s
        if prev is not None and prev >= 0.99 and c < 0.5 and now - getattr(self, 'super_pressed_at', -9) < 1.5:
            self.cast_pending = now
        if getattr(self, 'cast_pending', None) and c >= 0.5:
            self.cast_pending = None
        if getattr(self, 'cast_pending', None) and now - self.cast_pending >= 2.0:
            self.cast_pending = None
            self.supers = getattr(self, 'supers', 0) + 1
            self.super_cast_at = now
            # 23:55 supertest.py: with +0x80 = 3 the press did not even cast; with the slot left as it was the cast
            # took and the gun fired 3 slow shots. So: hold the slot we had at the press for 10 s (no switching).
            self.super_hold_until = now + 10
            self.super_log.append({'t': round(now, 1), 'target': str(self.target[0]) if self.target else None,
                                   'dist': round(getattr(self, '_last_dist', 0), 1), 'hits0': self.hits_total})

    def targets(self, me):
        if FOCUS is not None and team_of(FOCUS) != self.team and FOCUS != self.i:
            try:
                pz = actions.pose(self.g, FOCUS)
                if pz:
                    return (FOCUS, pz[0]), math.dist(me[:2], pz[0][:2])
            except OSError:
                pass
        # finish what you started - the player this bot damaged in
        # the last 5 s stays its target while it lives and is within 50 m
        cm_ = getattr(self, 'commit', None)
        # a stray hit on YOU made the bot 'finish what it
        # started' on you for 5 s, with the lock-on. Only an opponent is committed to; with pveonly, no player at all.
        if STREAMER and cm_ and time.time() < cm_[1] and not isinstance(cm_[0], tuple) and not (cm_[0] == 0 and SPARE_YOU) \
                and not PVE_ONLY and team_of(cm_[0]) != self.team:
            try:
                pz = actions.pose(self.g, cm_[0])
                if pz and math.dist(me[:2], pz[0][:2]) < 50:
                    return (cm_[0], pz[0]), math.dist(me[:2], pz[0][:2])
            except OSError:
                pass
        best, bd = None, 1e9
        if FOLLOW and self.gets_you_up():                    # you lie there: it runs to you and looks at nothing else
            SC['revive_run'] = SC.get('revive_run', 0) + 1
            return None, 1e9
        if RAID is not None and RAID.rush(self.i, me):       # seconds to reach a place: it runs, no enemy looked at
            SC['raid_rush'] = SC.get('raid_rush', 0) + 1
            return None, 1e9
        route_free_ = bool(STRIKE_ROUTE) and not script_waiting()
        rank_ = []
        for eid, e in (list(ENEMIES.items()) if PVE else []):
            if time.time() < self.blocked.get(eid, 0) or time.time() < INVULN.get(eid, 0):
                continue
            # one that blows up hurts whoever shoots it beside him (and less when it gets to him by itself): first of all while it is far enough,
            # and not at all when it is upon him
            burst_ = e.get('bursts')
            if burst_ is None:
                burst_ = e['bursts'] = e.get('body') in BURSTS or 'exploder' in name_of(e)
            if burst_ and math.dist(me[:3], e['pos'][:3]) < BURST_M:
                SC['burst_near'] = SC.get('burst_near', 0) + 1
                continue
            # in a raid part raid.py knows, it says who counts and how much (the Vex nearest to a Conflux, the
            # Oracle this bot was given, no Gorgon at all); the leash is part of that
            raid_d_ = None
            if RAID is not None and RAID.on:
                raid_d_ = RAID.score(self, me, eid, e, math.dist(me[:2], e['pos'][:2]))
                if raid_d_ is None:
                    SC['raid_skip'] = SC.get('raid_skip', 0) + 1
                    continue
                if eid[0] != 'o':
                    rank_.append((raid_d_, eid))
            # a bot on a hold is leashed to its hold, not to you (it defends its plate)
            anchor_ = HOLD_JOB.get('spots', {}).get(self.i) or POSES.get(0)
            lim_ = min(LEASH_M, COACH.habit(self.i, 'chase_m', LEASH_M)) if (LEASH_M and COACH is not None) else LEASH_M
            if LEASH_M and HOLD_JOB.get('spots', {}).get(self.i):
                # a holding bot does not chase, it shoots from its plate: anything in weapon range is a target;
                # one the coach sent back to its plate looks only at what is close until it is there
                lim_ = 15.0 if COACH is not None and COACH.detained(self.i, time.time()) else max(lim_, 60.0)
            if LEASH_M and raid_d_ is None and anchor_ and math.dist(anchor_[:2], e['pos'][:2]) > lim_ \
                    and time.time() - max((t_ for t_, _ in self.dmg_taken), default=-99.0) > 5.0:
                SC['leash_skip'] = SC.get('leash_skip', 0) + 1
                continue
            d = math.dist(me[:2], e['pos'][:2]) if raid_d_ is None else raid_d_
            # on a strike route with no script wait, enemies
            # beyond ROUTE_HUNT_M are not targets (the route goes on; they are met if they are on it)
            if route_free_ and d > ROUTE_HUNT_M:
                continue
            # on the way (nothing the script waits
            # on) an enemy more than 15 m off that is hidden behind a wall is not hunted through it - your path goes on
            # and meets it in sight. Not when this bot was hit in the last 5 s, nor a squad the script waits on.
            if route_free_ and d > 15.0 and not e.get('wanted'):
                v0_ = self.los_seen.get(eid)
                if v0_ and time.time() - v0_[1] < 1.0:
                    hid_ = v0_[0] == 0
                else:
                    ck0_ = getattr(self, '_pve_vis', {}).get(eid)
                    hid_ = bool(ck0_ and time.time() - ck0_[0] < 4.0 and not ck0_[1])
                if hid_ and time.time() - max((t_ for t_, _ in self.dmg_taken), default=-99.0) > 5.0:
                    SC['route_hidden_skip'] = SC.get('route_hidden_skip', 0) + 1
                    continue
            # 13 Dec 20:53 gauntlet: 8 live enemies, all beyond 60 m -> the bots roamed 300 s and never fired. With only
            # enemies to fight (PVE_ONLY) the nearest one is the target at any range (hunted along the nav mesh)
            if OBJECTIVE:
                # 21:15 holding a zone: the threat is whoever is closest to the zone (the one about to contest it), and a
                # bot does not leave the zone to chase - anything beyond 45 m of the zone is left alone
                dz_ = math.dist(e['pos'][:2], OBJECTIVE[:2])
                if dz_ > 45:
                    continue
                d = 0.5 * d + dz_
            # 22:25 PvE gauntlet: 16 of 21 shots were at enemies behind cover. As with players: one in sight beats a
            # nearer one behind a wall (the game's line of sight when asked, else the nav-mesh test, once a second)
            v_ = self.los_seen.get(eid)
            on_it_ = self.target is not None and self.target[0] == eid
            if on_it_:
                d -= STAY_M            # the crosshair takes its time to come round: no change for a few metres
                # (they changed their targets once a second, most of them without a shot:) the one it is hitting it finishes, unless somebody
                # stands at its throat
                if v_ and v_[0] and time.time() - getattr(self, 'last_dmg', (None, 0.0))[1] < 2.5 and self.last_dmg[0] == eid:
                    d -= STAY_HIT_M
            if burst_ and math.dist(me[:2], e['pos'][:2]) < 28.0:
                d -= 14.0
            # and whoever is nearly down goes first: what is left of him, from the game's word on the last hit he took (anybody's)
            po_ = e.get('pool')
            if po_ and time.time() - po_[4] < 4.0 and eid[0] != 'o':
                full_ = ENEMY_MAXH.get(e['type'], 0.0)
                if full_ > 0.0 and max(0.0, po_[0] - po_[2]) < 0.5 * full_ and po_[1] - po_[3] <= 1.0:
                    d -= 6.0
            if v_ and time.time() - v_[1] < (1.0 if v_[0] or raid_d_ is None else 3.0):      # (in the raid: behind a wall counts for 3 s)
                if v_[0] == 0 and on_it_ and time.time() - getattr(self, 'seen_t', 0.0) < 0.5:
                    d -= 25.0          # (a leg, a post, another Vex in between: it is there again in a moment)
                elif v_[0] == 0:
                    d += 40.0
                else:
                    d -= 25.0          # one the game says is in sight beats a nearer one not asked about
            elif STREAMER and d < 45 and raid_d_ is None:      # (in the raid's rooms a hole in the floor is a drop, not a wall)
                ck_ = getattr(self, '_pve_vis', {}).get(eid)
                if ck_ is None or time.time() - ck_[0] > 3.0:      # the nav-mesh test costs ~10 ms: every 3 s
                    ck_ = (time.time(), clear_shot(me, e['pos']))
                    self.__dict__.setdefault('_pve_vis', {})[eid] = ck_
                if not ck_[1]:
                    d += 40.0
            # a squad the script is waiting on (its fall moves the strike on: the
            # boss, the Walker, the guards) is 15 m more attractive than one it is not
            if e.get('wanted'):
                d -= 15.0
            if d < bd and (d < 60 or PVE_ONLY):
                best, bd = (eid, enemy_now(e)), d
        self.raid_rank = sorted(rank_, key=lambda r_: r_[0])[:4]
        for j in (range(12) if not PVE_ONLY else ()):
            if j == self.i or team_of(j) == self.team or (j == 0 and SPARE_YOU):
                continue
            if time.time() < self.blocked.get(j, 0):
                continue
            try:
                pz = actions.pose(self.g, j)
            except OSError as exc:
                self.errors[j] = str(exc)
                continue
            if not pz:
                continue
            d = math.dist(me[:2], pz[0][:2])
            # 14 Dec 17:40 (lock-on): the brain CHOOSES, not just the nearest. Score in metres (lower is better):
            #   seen by the game's line of sight in the last 0.6 s: -25; known hidden: +40; not asked yet: +10
            #   it hit this bot in the last 2 s: -20 (shoot back); a teammate is hitting it: -8 (focus fire)
            #   the current target: -6 (no flip-flopping), unless it has been hidden for 1.5 s
            v_ = self.los_seen.get(j)
            fresh_ = bool(v_) and time.time() - v_[1] < 0.6
            if fresh_ and v_[0] != 0:
                d -= 25.0
            elif fresh_:
                d += 40.0
            else:
                d += 10.0
            hb_ = getattr(self, 'hurt_by', None)
            if hb_ and hb_[0] == j and time.time() - hb_[1] < 2.0:
                d -= 20.0
            if TEAM_FOCUS.get(self.team, {}).get(j, 0) > time.time() - 1.0:
                d -= 8.0
            # 16 Dec 10:35 (B13 trading): the enemy that killed a teammate in the last 6 s is the one to trade with
            tr_ = TRADE.get(self.team)
            if tr_ and tr_[0] == j and time.time() - tr_[1] < 6.0:
                d -= 12.0
                SC['trade'] = SC.get('trade', 0) + 1
            # 16 Dec 10:30 (B13 teamwork: cover a revive): an enemy within 20 m of a teammate who is holding a revive is
            # the first threat to it - 10 m more attractive to every teammate that can reach it
            if any(getattr(m_, 'reviving', False) and m_.team == self.team and m_.i != self.i and POSES.get(m_.i)
                   and math.dist(POSES[m_.i][:2], pz[0][:2]) < 20 for m_ in BRAINS):
                d -= 10.0
                SC['cover_revive'] = SC.get('cover_revive', 0) + 1
            # 16 Dec 00:30: finish the weakened - an enemy that took a shield's worth of damage in the last 3 s (from
            # anyone) is worth 12 m more; its shield is down and it dies to the next few hits
            if sum(x_ for t_, x_ in HURT.get(j, ()) if time.time() - t_ < 3.0) >= SHIELD_BREAK:
                d -= 12.0
                SC['finish_weak'] = SC.get('finish_weak', 0) + 1
            cur_ = getattr(self, 'target', None)
            if cur_ and not isinstance(cur_[0], tuple) and cur_[0] == j and not (fresh_ and v_[0] == 0 and time.time() - getattr(self, 'seen_t', 0) > 1.5):
                d -= 6.0
            if d < bd:
                best, bd = (j, pz[0]), d
        if best is not None and STREAMER:
            bd = math.dist(me[:2], best[1][:2])
        return best, bd

    def gets_you_up(self):
        """Is this the bot that comes to get you up? (In the Crucible it fights first: an opponent in sight within 25 m.)"""
        return YOU_DOWN.get('reviver') == self.i and (FOLLOW or not getattr(self, '_fight_now', False))

    def revive_you(self, me, now):
        """at your Ghost. Which way to look and step, and what the game itself says: its prompt needs the thing in front of
        the eyes, so without one it looks higher, lower and a little aside, then tries from another side. (yaw, pitch, fwd, strafe)"""
        y = YOU_DOWN
        gx, gy, gz = y['pos'][:3]
        t0 = y.setdefault('there', now)
        st = interaction(self.g, self.i)
        if now - y.get('look_t', -9.0) > REVIVE_LOOK_S and not (st and st['prompt']):
            y['look_t'], y['look'] = now, y.get('look', -1) + 1
        k = max(0, y.get('look', 0)) % len(REVIVE_LOOKS)
        up, side = REVIVE_LOOKS[k]
        dist = max(0.3, math.dist(me[:2], (gx, gy)))
        yaw = wrap(math.atan2(gy - me[1], gx - me[0]) + side)
        pitch = -math.atan2(gz + up - (me[2] + eye_h()), dist)
        if st:
            y['known'] = True
            if st['prompt']:
                y.setdefault('prompt_t', now)
                y['held'] = max(y.get('held', 0.0), st['held'])
            y['uses'] = st['count'] - y.setdefault('uses0', st['count'])
        if 'prompt_t' not in y and now - y.get('side_t', t0) > REVIVE_SIDE_S:
            if y.get('other'):                                                      # it may lie at the other place
                y['pos'], y['other'] = tuple(y['other'][:3]), None
                y.pop('walk', None); y.pop('from', None)
            else:
                y['side'] = y.get('side', 0) + 1                                    # (revive_spot: the next place around it)
            y['side_t'] = now
        if now - y.get('prompt_t', t0) > REVIVE_ASK_S and not y.get('help'):
            y['help'] = True
            SC['revive_asks'] = SC.get('revive_asks', 0) + 1
            SAY(f"brains: bot {self.i} held the use beside you for {now - t0:.1f} s and you are still down (the game's prompt: "
                f"{'yes, hold ' + format(y.get('held', 0.0), '.1f') + ' s' if 'prompt_t' in y else 'none' if y.get('known') else 'cannot be read'})"
                f": asks for the respawn to be opened")
        at = revive_spot(me)
        if at is None:
            return yaw, pitch, 0.0, 0.0
        d = math.atan2(at[1] - me[1], at[0] - me[0]) - yaw
        n = min(1.0, math.dist(me[:2], at[:2]) / 0.6)
        return yaw, pitch, math.cos(d) * n, math.sin(d) * n * self.strafe_sign

    def revive_job(self):
        """14 Dec 02:50 (Skirmish: kill enemy players, revive teammates): the downed teammate this bot is reviving."""
        for j_, d_ in BOT_DOWN.items():
            if d_.get('reviver') == self.i and not d_.get('done'):
                return j_, d_['pos']
        return None

    def climb(self, me, now, pushing=True, in_fight=False):
        """Jump count and height differ per class and
        perk, so navigation differs per Guardian. When the next route point is 0.6 m+ above the bot and within 4 m,
        or the bot is pressing into something without moving, it jumps - and, if this Guardian has learned that a
        second press in the air lifts it further, presses again at the top (double jump / glide / lift). What each
        pattern really gains in height is measured (highest z within 1.3 s) and kept per bot in brain-memory '_jumps'
        ({'single': [n, total m], 'double': [n, total m]}); the double press is used when it gains 0.3 m+ more than a
        single, and tried 1 time in 4 either way so a change of class or perk is noticed. Returns: hold JUMP now."""
        J = JUMPS.setdefault(str(self.i), {'single': [0, 0.0], 'double': [0, 0.0]})
        t0_ = getattr(self, 'jump_t0', None)
        if t0_ is not None:
            self.jump_max = max(self.jump_max, me[2])
            if now - t0_ > 1.3:
                k_ = 'double' if self.jump_double else 'single'
                J[k_][0] += 1; J[k_][1] += max(0.0, self.jump_max - self.jump_z0)
                self.jump_t0 = None
        plan = [p for p in getattr(self, 'jump_plan', []) if p[1] > now]
        # only when the bot is NOT getting anywhere (stairs are walked, not hopped) and is not in a gunfight with the
        # target in sight (a jump there means held fire: shots in the air are held, see lab_gate)
        # 16 Dec 10:00 (your B1 notes: hunting fills nav_path while climb read only navt_path, so a hunting bot never saw
        # the ledge on its route): look at the route the bot followed last
        pu_ = getattr(self, 'path_used', None)
        pth = getattr(self, 'nav_path', None) if pu_ and pu_[0] == 'nav' and now - pu_[1] < 1.0 else getattr(self, 'navt_path', None)
        # on a strike route the walked
        # points ahead are the heights that matter (you jumped there); the nav planner's path may lie on the floor below
        rp_ = getattr(self, 'route_path', None) if STRIKE_ROUTE else None
        if rp_ and math.dist(rp_[0][:2], me[:2]) < 4.0:
            pth = rp_
        tr_ = self.trail
        # (offline: a third of the time in the air beside you): not moving is no wall when nobody told the bot to move
        slow_ = len(tr_) > 4 and now - tr_[0][0] > 0.9 and math.dist(tr_[0][1], me[:2]) < 0.4 and now - getattr(self, 'move_cmd_since', 0.0) > 0.9
        above_ = bool(pth and math.dist(pth[0][:2], me[:2]) < 4.0 and pth[0][2] - me[2] > 0.6)
        # 21:55: a ledge more than 1 m up on the route within 3 m is jumped at once (a person does not walk into it first)
        high_ = bool(pth and math.dist(pth[0][:2], me[:2]) < 3.0 and pth[0][2] - me[2] > 1.0)
        need = (slow_ and pushing and (above_ or not in_fight)) or (pushing and high_ and not in_fight)
        # where YOU pressed jump on your path (inputs.csv), a bot on that spot jumps too
        rk_ = getattr(self, 'route_k', None)
        if STRIKE_ROUTE and rk_ is not None and pushing and not in_fight and ROUTE_JUMPS and \
                any(j_ in ROUTE_JUMPS for j_ in (rk_, rk_ + 1)) and math.dist(me[:2], STRIKE_ROUTE[rk_][:2]) < 2.5:
            # ONE jump per point per pass;
            # the same point again only after 6 s (it fell back and tries again)
            jk_ = rk_ if rk_ in ROUTE_JUMPS else rk_ + 1
            used_ = self.__dict__.setdefault('route_jumped', {})
            if now - used_.get(jk_, -99.0) > 6.0:
                used_[jk_] = now
                SC['route_jumps'] = SC.get('route_jumps', 0) + 1
                need = True
        # 16 Dec 09:20 (ray navigation, CB_RAY_NAV=1): what the game's geometry says is right ahead (rays at 0.4 / 1.2 /
        # 2.4 m up, 1.2 m along the move): a low step with clear air above -> jump now; a ledge up to ~2.4 m -> double
        # jump; a wall taller than that -> no jump into it (your 'jumping into a wall')
        force_dbl_ = False
        ra_ = getattr(self, 'ray_ahead', None)
        # 1,915 ledge jumps in one run - the low ray (0.4 m) hits rubble, pipes and the foot of a wall all the time. On
        # your path a ray ledge jump is taken only where your path itself goes up (0.3 m+ above the bot within 3 points);
        # flat ground with rubble is walked (the game steps over small things by itself)
        path_up_ = True
        if STRIKE_ROUTE and rk_ is not None:
            try:
                path_up_ = max(STRIKE_ROUTE[j_][2] for j_ in range(rk_, min(rk_ + 4, len(STRIKE_ROUTE)))) - me[2] >= 0.3
            except (IndexError, TypeError):
                path_up_ = True
            if not path_up_:
                RAY_STATS['ledge_flat_skip'] = RAY_STATS.get('ledge_flat_skip', 0) + 1
        if RAY_NAV and ra_ and now - ra_[0] < 0.5 and path_up_:
            lo_, mid_, hi_ = ra_[1][:3]
            if pushing and not in_fight and lo_ is not None and lo_ < 0.9 and mid_ is None:
                if not need:
                    RAY_STATS['ledge_jumps'] = RAY_STATS.get('ledge_jumps', 0) + 1
                need = True
            elif pushing and not in_fight and lo_ is not None and mid_ is not None and mid_ < 0.9 and hi_ is None:
                if not need:
                    RAY_STATS['ledge_double'] = RAY_STATS.get('ledge_double', 0) + 1
                need, force_dbl_ = True, True
            elif need and lo_ is not None and mid_ is not None and hi_ is not None and max(lo_, mid_, hi_) < 0.9:
                need = False
                RAY_STATS['wall_no_jump'] = RAY_STATS.get('wall_no_jump', 0) + 1
        # a bot pushing into a wall re-jumped every 1.5 s even while still in
        # the air; the game ignores the press there but NOT the faked double jump (rigid-body speed), so each retry
        # boosted it again - a ladder up the wall. Jump only from the ground: vertical speed near 0.
        if need and not plan and t0_ is None and now >= getattr(self, 'climb_at', 0):
            try:
                import firetest as _ft
                vz_ = struct.unpack('<f', self.g.p.read(_ft.body_of(self.g, self.i)[1] + 0x238, 4))[0]
            except (OSError, struct.error, TypeError):
                vz_ = 0.0
            if abs(vz_) > 0.5:
                need = False
                SC['air_jumps_blocked'] = SC.get('air_jumps_blocked', 0) + 1
        if need and not plan and t0_ is None and now >= getattr(self, 'climb_at', 0):
            avg_ = {k: (v[1] / v[0] if v[0] else None) for k, v in J.items()}
            dbl = True if avg_['double'] is None or avg_['single'] is None else avg_['double'] > avg_['single'] + 0.3
            if random.random() < 0.25:
                dbl = not dbl                        # keep measuring both
            if high_ and pth and pth[0][2] - me[2] > 1.2:
                dbl = True                           # a single jump tops out at ~1.27 m
            if force_dbl_:
                dbl = True                           # 16 Dec: the rays saw a ledge above a single jump's reach
            self.climb_at = now + 1.5
            # 14 Dec 21:55 (jumptest.py): the game ignores a bot's second press in the air (any pattern: 1.27 m), so the
            # double jump is the upward speed written into its rigid body at the top of the first: 7 m/s for 0.2 s from
            # 0.40 s gave 2.59 m every time (DJ_V / DJ_T / DJ_D)
            plan = [(now, now + 0.15)]
            self.dj_window = (now + DJ_T, now + DJ_T + DJ_D) if dbl else None
            self.jump_double, self.jump_t0, self.jump_z0, self.jump_max = dbl, now, me[2], me[2]
            SC['climbs'] = SC.get('climbs', 0) + 1
        self.jump_plan = plan
        dj_ = getattr(self, 'dj_window', None)
        if dj_ and dj_[0] <= now < dj_[1]:
            try:
                import bodyops as _bo
                import firetest as _ft
                if _bo.of(self.g) is not None:           # by the game's own thread
                    _bo.of(self.g).speed_z(self.i, DJ_V)
                else:
                    rb_ = _ft.body_of(self.g, self.i)[1]
                    v_ = list(struct.unpack('<3f', self.g.p.read(rb_ + 0x230, 12)))
                    v_[2] = DJ_V
                    self.g.p.write(rb_ + 0x230, struct.pack('<3f', *v_))
                SC['double_jumps'] = SC.get('double_jumps', 0) + (1 if not getattr(self, '_dj_counted', None) == dj_ else 0)
                self._dj_counted = dj_
            except (OSError, struct.error):
                self.dj_window = None
        elif dj_ and now >= dj_[1]:
            self.dj_window = None
        return any(a_ <= now < b_ for a_, b_ in plan)

    def ability_swap(self, now, pressing):
        """13 Dec 19:59 (abilprobe 1 short swap, eboot 56578): a bot WITHOUT your identity does nothing on grenade
        (+0x34) or melee (+0x35); with your identity (record +0x620) for the press + 0.3 s it throws / swings (melee
        timer reset, grenade + melee animations), and super works either way. So a non-local bot borrows your identity
        only while it presses grenade or melee, and gets its own back right after. Teammates that already carry it
        (localallies) are left alone. OPEN: whether a grenade / melee thrown under your identity can damage YOU (a
        local player's own damage is ignored on you) - bot-vs-bot is the tested case."""
        if not ABILITY_SWAP or self.i == 0:
            return
        try:
            import phantom as _ph
            r0_ = _ph.player0(self.g)
            rr_ = r0_ + self.i * _ph.STRIDE
            if pressing:
                if getattr(self, 'swap_own', None) is None:
                    cur_ = self.g.p.read(rr_ + 0x620, 8)
                    you_ = self.g.p.read(r0_ + 0x620, 8)
                    if cur_ == you_:
                        return              # already local (localallies teammate)
                    self.swap_own = cur_
                    self.g.p.write(rr_ + 0x620, you_)
                    SC['ability_swaps'] = SC.get('ability_swaps', 0) + 1
                self.swap_until = now + 0.3
            elif getattr(self, 'swap_own', None) is not None and now >= getattr(self, 'swap_until', 0):
                self.g.p.write(rr_ + 0x620, self.swap_own)
                self.swap_own = None
        except OSError:
            pass

    def target_velocity(self, tgt, now):
        """A player target's velocity now (m/s) from its rigid body (+0x230), the address cached 1 s; None for enemies
        or when it cannot be read (then the brain falls back to its own position history)."""
        if not RB_VEL or isinstance(tgt[0], tuple):
            return None
        c_ = getattr(self, '_rbv', None)
        try:
            if c_ is None or c_[0] != tgt[0] or now - c_[1] > 1.0:
                import firetest as _ft
                c_ = self._rbv = (tgt[0], now, _ft.body_of(self.g, tgt[0])[1] + 0x230)
            v_ = struct.unpack('<3f', self.g.p.read(c_[2], 12))
        except Exception:  # noqa: BLE001
            self._rbv = None
            return None
        if not all(abs(x) < 25.0 for x in v_):
            return None
        return v_

    def pin_kick(self):
        if not KICK_FIELDS or self.i == 0:
            return
        try:
            rg_ = kick_regions(self.g, self.i)
            for region_, off_, val_ in KICK_FIELDS:
                if rg_.get(region_):
                    self.g.p.write(rg_[region_] + off_, struct.pack('<f', val_))
            SC['kick_pins'] = SC.get('kick_pins', 0) + 1
        except (OSError, struct.error, ValueError):
            pass

    def step(self, now):
        mine = actions.pose(self.g, self.i)
        if not mine:
            return None
        me = mine[0]
        self.flinch_ff = (0.0, 0.0)          # (set again by lab_gate this step if the bot is flinched)
        self.pin_kick()
        tgt, dist = self.targets(me)
        if tgt and (self.target is None or self.target[0] != tgt[0]):
            # 22:15 pro skill (CB_SKILL=pro, the default): a good player's reaction (0.14-0.26 s) and a small first flick error
            self.react_at = now + (0.0 if ((GODAIM and GOD_ON) or ZERO_REACT) else (random.uniform(0.14, 0.26) if self.pro else random.uniform(0.2, 0.55)))
            self.aim_err = 0.0 if STREAMER else random.uniform(-0.3, 0.3) * self.k['AIM_START'] * (0.45 if self.pro else 1.0)
            if self.pro and 8 < dist < 22 and not (RAID is not None and RAID.on) and random.random() < 0.15:      # (not in the raid: no shot is fired in the air)
                self.jump_until = now + 0.3          # the odd jump into a fight, as good players do
            self.tgt_hist = []
        self.target = tgt
        dt = min(0.2, now - self.last_step) if self.last_step else 0.07
        self.last_step = now
        if tgt:
            self.tgt_hist = [(t, xyz) for t, xyz in self.tgt_hist if now - t < 0.5]
            self.tgt_hist.append((now, tgt[1]))
        if tgt and now >= self.react_at:
            # crit: the head (~1.65 m above the feet), from our eye (1.5 m), led by ~0.12 s of the target's motion
            aim = list(tgt[1])
            # 14 Dec 04:20 (hit histogram: precision hits sit 0.33-0.44 m sideways of the pose point, body hits 0.1-0.25):
            # the head is not straight above the pose point. Where precision hits really land, in the target's own
            # frame (forward / side of its facing), moves the aim point once 30+ are measured
            ho_ = ((PER_VICTIM and head_offset(f'p{tgt[0]}', 15)) or head_offset('you' if tgt[0] == 0 else 'bot')) if isinstance(tgt[0], int) else None
            if ho_:
                yv_ = player_yaw(self.g, tgt[0])
                if yv_ is not None:
                    aim[0] += ho_[0] * math.cos(yv_) - ho_[1] * math.sin(yv_)
                    aim[1] += ho_[0] * math.sin(yv_) + ho_[1] * math.cos(yv_)
                    SC['head_off_used'] = SC.get('head_off_used', 0) + 1
            # 14 Dec 00:20: the lead used the target's AVERAGE motion over 0.5 s, which is ~0 for a player strafing left-
            # right every half second (aim error at 10-25 m stayed ~0.02 rad). For players the game's own rigid-body
            # velocity (rb +0x230, what godaim reads) is the motion right now; the window average stays the fallback.
            v_now = self.target_velocity(tgt, now)
            if v_now is not None:
                for k_ in range(3):
                    aim[k_] += v_now[k_] * min(self.k['LEAD'], RB_LEAD)
                SC['lead_rb'] = SC.get('lead_rb', 0) + 1
            elif len(self.tgt_hist) >= 2 and self.tgt_hist[-1][0] - self.tgt_hist[0][0] > 0.1:
                (t0_, p0_), (t1_, p1_) = self.tgt_hist[0], self.tgt_hist[-1]
                for k_ in range(3):
                    aim[k_] += (p1_[k_] - p0_[k_]) / (t1_ - t0_) * self.k['LEAD']
            dx, dy = aim[0] - me[0], aim[1] - me[1]
            want = math.atan2(dy, dx) + self.aim_err
            self.aim_err *= self.k['AIM_SETTLE']
            # 16:47 (look test): pitch -0.6 made the bot look UP, so the game's pitch is positive = down
            # 04:50: inside 4 m aim at the chest (the head angle changes too fast; 9 of 272 pulls were >14 deg off there)
            hz_ = self.head_z(tgt) * (0.65 if math.hypot(dx, dy) < 4.0 else 1.0)
            if LAB_AIM and not isinstance(tgt[0], tuple):
                hz_ = self.aim_height(dist, now) if STREAMER else LAB_CHEST   # players: torso, or the learned height
                self.aim_off = 0.0
            self.pitch = -math.atan2((aim[2] + hz_) - (me[2] + eye_h() + getattr(self, 'eye_lead', 0.0)), max(math.hypot(dx, dy), 0.5)) \
                + (0.0 if STREAMER else random.gauss(0, self.k['AIM_JITTER'])) + self.aim_off
        else:
            if random.random() < 0.03:
                self.wander_yaw = wrap(self.yaw + random.uniform(-2.0, 2.0))
            want = self.wander_yaw
            wp = self.nav_waypoint(me, now)
            if wp is not None:
                want = math.atan2(wp[1] - me[1], wp[0] - me[0])
            elif (STRIKE_ROUTE and getattr(self, 'route_hold', False)) or (RAID is not None and RAID.still(self.i, me)):
                want = self.yaw                  # holding on your path: keep facing, no wander heading
                la_ = RAID.look_at(self.i) if RAID is not None else None
                if la_ is not None:              # at the place of its next Oracle
                    want = math.atan2(la_[1] - me[1], la_[0] - me[0])
                    self.pitch += 0.3 * (-math.atan2(la_[2] - me[2] - eye_h(), max(1.0, math.dist(la_[:2], me[:2]))) / 0.9 - self.pitch)
            self.pitch *= 0.9
        # stuck: commanded to move but went < 0.4 m in 2 s -> turn away and hop for a moment
        self.trail = [(t, xy) for t, xy in self.trail if now - t < 2.0] + [(now, me[:2])]
        # 04:35: only when the bot was really told to move (a bot holding a spot or peeking was being 'unstuck')
        lm_ = getattr(self, '_last_move', (1.0, 0.0))
        # (routesim: a bot that stood still on purpose - a yield on your path - was 'unstuck' the moment it set off,
        # turned away and walked off): the 2 s are counted from when the bot was last told to move, not from any time
        if math.hypot(lm_[0], lm_[1]) <= 0.5:
            self.move_cmd_since = now
        # (offline: a bot strafing left and right in a fight was back where it had been 2 s before, was taken for
        # stuck and then stood still for a second in front of its enemy): stuck is nowhere more than 0.4 m away in those 2 s
        if now >= self.unstick_until and len(self.trail) > 4 and now - self.trail[0][0] > 1.8 \
                and now - getattr(self, 'move_cmd_since', 0.0) > 1.8 \
                and math.dist(self.trail[0][1], me[:2]) < 0.4 and math.hypot(lm_[0], lm_[1]) > 0.5 \
                and max(math.dist(xy_, me[:2]) for _, xy_ in self.trail) < 0.4:
            self.unstick_until = now + random.uniform(0.8, 1.5)
            self.unstick_yaw = wrap(self.yaw + random.choice([-1, 1]) * random.uniform(1.6, 3.1))
            self.jump_until = now + 0.3
            if STRIKE_ROUTE:
                # the unstick
                # turned a bot 90-180 degrees at random and hopped, every 2 s it was slow - in a tight spot that is the
                # wandering. On your path: a small turn (25-45 degrees) off the way the path goes, and a hop only when the
                # path ahead is a step up (0.5 m+ higher within 3 points)
                try:
                    k_u = self.route_track(me)
                    g_u = STRIKE_ROUTE[min(k_u + 2, len(STRIKE_ROUTE) - 1)]
                    base_u = math.atan2(g_u[1] - me[1], g_u[0] - me[0])
                    self.unstick_yaw = wrap(base_u + random.choice([-1, 1]) * random.uniform(0.45, 0.8))
                    up_u = max(STRIKE_ROUTE[j_][2] for j_ in range(k_u, min(k_u + 4, len(STRIKE_ROUTE)))) - me[2]
                    if up_u < 0.5:
                        self.jump_until = 0.0
                    SC['unstick_on_path'] = SC.get('unstick_on_path', 0) + 1
                except Exception:  # noqa: BLE001
                    pass
            self.trail = []
            self.errors['stuck'] = self.errors.get('stuck', 0) + 1
            self.route_forced_until, self.navt_at = now + 6.0, 0.0      # 01:25: re-plan, and follow the route
            self.want_ring = now                       # 16 Dec 10:55: ray_tick finds the freest way to turn
            SC['stuck'] = SC.get('stuck', 0) + 1
            c_ = f'{5 * int(me[0] // 5)},{5 * int(me[1] // 5)},{int(me[2])}'      # 5 m cells: where bots get stuck
            sa_ = SC.setdefault('stuck_at', {})
            sa_[c_] = sa_.get(c_, 0) + 1
            if isinstance(NAV, FloorNav):
                NAV.stuck(me)
            # 04:50: three stuck events in the same 2 m cell within 15 s = hugging a wall: give up this way, mark the cell
            # as heavily blocked and take another goal 15-40 m away for 10 s
            sk_ = NAV.cell(me) if isinstance(NAV, FloorNav) else (int(me[0] // 2), int(me[1] // 2))
            self.stuck_log = [(t_, k_) for t_, k_ in getattr(self, 'stuck_log', []) if now - t_ < 15.0] + [(now, sk_)]
            if sum(1 for _, k_ in self.stuck_log if k_ == sk_) >= 3:
                self.stuck_log = []
                if isinstance(NAV, FloorNav):
                    NAV.bad[sk_] = NAV.bad.get(sk_, 0) + 5
                alt_ = None
                if STRIKE_ROUTE:
                    # on a strike route a random goal 15-40 m away sent wall-huggers further off your path;
                    # the teacher (teacher.py) gives the help instead: back to the path
                    alt_ = False
                    self.teacher_hint = now
                cells_ = list(NAV.c.values()) if isinstance(NAV, FloorNav) and alt_ is None else []
                for cc_ in random.sample(cells_, min(60, len(cells_))):     # (not c_: the hot-cell key below)
                    if 15.0 <= math.dist(me[:2], cc_[:2]) <= 40.0:
                        alt_ = cc_; break
                if alt_ is None:
                    a_ = random.uniform(-math.pi, math.pi)
                    alt_ = (me[0] + 20 * math.cos(a_), me[1] + 20 * math.sin(a_), me[2])
                if alt_ is not False:
                    self.goal_override = (alt_, now + 10.0)
                self.nav_at, self.frontier = 0.0, None
                SC['wall_hugs'] = SC.get('wall_hugs', 0) + 1
            # 04:35 (the same 5 m cells take most stuck events run after run): stuck again in a cell where bots keep
            # sticking -> walk to a free nav-mesh spot 4-9 m away first (out of the cell), then route on from there
            HOT_CELLS[c_] = HOT_CELLS.get(c_, 0) + 1
            if HOT_CELLS[c_] >= 15 and NAV is not None and hasattr(NAV, 'near_spot'):
                try:
                    sp_ = NAV.near_spot(me, rmin=4.0, rmax=9.0)
                except Exception:  # noqa: BLE001
                    sp_ = None
                if sp_ is not None:
                    self.detour, self.detour_until = sp_, now + 4.0
                    SC['detours'] = SC.get('detours', 0) + 1
        v0_ = self.los_seen.get(tgt[0]) if tgt else None
        in_sight_ = bool(tgt and not (v0_ and now - v0_[1] < 0.5 and v0_[0] == 0))
        # On Devil's Lair's ramp bots looked at the wall, hopped and sidestepped down instead of sprinting: with a target tracked behind a wall the bot FACED it (the aim branch) while its feet took
        # your path, so the walk became a slow sidestep, and the stuck check read the slow step as stuck and hopped. On a
        # strike route a target out of sight for 0.6 s+ and more than 12 m off is not faced: the bot looks where it walks
        # (a few points ahead on your path) and runs; it turns to the enemy again the moment it is seen.
        hid_for_ = now - getattr(self, 'seen_last_t', -99.0)
        if STRIKE_ROUTE and tgt and not in_sight_ and hid_for_ > 0.6 and (dist or 0) > 12:
            try:
                g_ = STRIKE_ROUTE[min(self.route_track(me) + 4, len(STRIKE_ROUTE) - 1)]
                wpw_ = self.nav_waypoint_to(me, g_, now) if (NAV is not None and hasattr(NAV, 'nm')) else None
                pw_ = wpw_ if wpw_ is not None else g_
                if math.dist(pw_[:2], me[:2]) > 1.0:
                    want = math.atan2(pw_[1] - me[1], pw_[0] - me[0])
                    self.pitch *= 0.9
                    SC['face_path_steps'] = SC.get('face_path_steps', 0) + 1
            except Exception:  # noqa: BLE001
                pass
        if now < self.unstick_until and not (STREAMER and in_sight_):
            want = self.unstick_yaw          # (15:10 audit: never while a target is in sight - it turned bots away mid-fight)
        err = wrap(want - self.yaw)
        y_prev = self.yaw
        # 22:15 pro: track a moving target by its bearing rate (feed-forward), not only by the error left over, and turn
        # faster; a person tracking a strafer moves the stick with the target, then corrects
        turn_ = (math.pi if (STREAMER and tgt) else 0.45) if self.pro or STREAMER else 0.3   # streamer: snap, no turn limit
        ff_ = getattr(self, '_bearing_rate', 0.0) * dt if ((self.pro or STREAMER) and tgt and now >= self.react_at) else 0.0
        self.yaw = wrap(self.yaw + max(-turn_, min(turn_, err + ff_)) + (0.0 if STREAMER else random.gauss(0, 0.003 if self.pro else 0.004)))
        self._yaw_rate = wrap(self.yaw - y_prev) / max(dt, 1e-3)
        if tgt:
            b_now = math.atan2(tgt[1][1] - me[1], tgt[1][0] - me[0])
            self._bearing_rate = wrap(b_now - getattr(self, '_bearing_prev', b_now)) / max(dt, 1e-3)
            self._bearing_prev = b_now
        self._tgt_dist = dist if tgt else None
        if tgt and now >= self.style_until:
            self.score_style(dist, err)
            self.choose_style(dist, now)
        # 13 Dec 11:10: juke. When YOUR crosshair comes within ~JUKE_DEG of this bot (an enemy of you), it breaks the
        # line at once: full-speed strafe reversal, often a jump, for 0.15-0.35 s - faster than a person reacts.
        if JUKE and team_of(self.i) != team_of(0) and P0_AIM[0] and P0_AIM[0][0] is not None and now >= getattr(self, 'juke_until', 0):
            (px_, py_, pz_), (lx_, ly_, lz_), ez_ = P0_AIM[0]
            dx_, dy_, dz_ = me[0] - px_, me[1] - py_, (me[2] + 1.2) - (pz_ + ez_)
            dd_ = math.sqrt(dx_ * dx_ + dy_ * dy_ + dz_ * dz_) or 1.0
            ln_ = math.sqrt(lx_ * lx_ + ly_ * ly_ + lz_ * lz_) or 1.0
            cos_ = (dx_ * lx_ + dy_ * ly_ + dz_ * lz_) / (dd_ * ln_)
            if cos_ > math.cos(math.radians(JUKE_DEG)) and dd_ < 60:
                self.strafe = -math.copysign(1.0, self.strafe or random.choice([-1, 1]))
                self.strafe_until = now + random.uniform(0.15, 0.35)
                self.juke_until = self.strafe_until
                self.slow_until = 0.0
                r_ = random.random()
                if r_ < 0.4:
                    self.jump_until = now + 0.2
                elif r_ < 0.7 and dd_ < 20 and not getattr(self, 'obj_return', False) and not (
                        OBJECTIVE and math.dist(me[:2], OBJECTIVE[:2]) > OBJECTIVE[3] - 3.0):
                    # 22:15: a slide goes forward whatever the objective says - none near the zone's edge or outside it
                    self.slide_until = now + 0.7          # sprint 0.25 s, then crouch into a slide
                self.jukes = getattr(self, 'jukes', 0) + 1
        juking = now < getattr(self, 'juke_until', 0)
        if now >= self.strafe_until:
            amp = {'wide-strafe': 1.0, 'tight-strafe': 0.5, 'push': 0.3, 'circle': 0.9}[self.style]
            self.strafe = random.choice([-1, 1]) * amp * random.uniform(0.7, 1.0)
            self.strafe_until = now + (random.uniform(0.4, 1.0) if self.style == 'tight-strafe' else random.uniform(0.8, 2.2))
            if self.pro and tgt and dist < 30:            # 22:15 pro: quick, uneven direction changes in a fight (hard to track)
                self.strafe = random.choice([-1, 1]) * random.uniform(0.8, 1.0)
                self.strafe_until = now + random.uniform(0.25, 0.7)
        if not tgt:
            if (STRIKE_ROUTE and getattr(self, 'route_hold', False)) or (RAID is not None and RAID.still(self.i, me)):
                fwd, strafe = 0.0, 0.0           # hold = stand (a yield behind a lead, the end of your path)
            else:
                fwd, strafe = 1.0, self.strafe * 0.3
        else:
            push = {'wide-strafe': 0.4, 'tight-strafe': 0.6, 'push': 1.0, 'circle': 0.2}[self.style]
            fwd = push if dist > self.k['ENGAGE_M'] else (0.2 if dist > self.k['ENGAGE_M'] / 2 else -0.5)
            strafe = self.strafe
            if dist < self.k['RUSH_M']:          # close enough to finish with a melee: close in, like a person
                fwd, strafe = 1.0, strafe * 0.3
        if now < self.unstick_until:
            fwd, strafe = 1.0, 0.0
        # a bot standing on its plate still had fwd 1.0 here (the hold
        # zeroes it later), so climb() saw 'pushing and not moving' and jumped over and over, 3-6 m up, all fight long
        hsp_ = HOLD_JOB.get('spots', {}).get(self.i)
        on_hold_ = hsp_ is not None and math.dist(me[:2], hsp_[:2]) <= 1.5 and me[2] >= hsp_[2] - 1.5
        if on_hold_:
            fwd, strafe = 0.0, 0.0
        # in the raid no hops for the fun of it while a bot stands, sneaks or guards (a hop is seen, and it misses)
        calm_ = RAID is not None and (RAID.quiet(self.i) or RAID.still(self.i, me))
        flags = 0
        # fwd here is a first idea (1.0 with nobody to shoot); what was really sent last says whether the bot is going anywhere.
        # Every bot that stood beside you or guarded something jumped on the spot, as the ones on the plates had
        if self.climb(me, now, pushing=fwd > 0.5 and math.hypot(lm_[0], lm_[1]) > 0.3, in_fight=bool(tgt) and not (tgt and (self.los_seen.get(tgt[0]) or (0, -9))[0] == 0
                                                                            and now - (self.los_seen.get(tgt[0]) or (0, -9))[1] < 0.5)):
            flags |= JUMP
        # 01:58: no random hop with a target in sight (shots in the air are held: 1700-3500 air-held steps per bot)
        seen_now_ = bool(tgt) and not (self.los_seen.get(tgt[0]) or (1, -9))[0] == 0
        if (now < self.jump_until and not on_hold_ and not calm_) or (not seen_now_ and not on_hold_ and not calm_ and random.random() < (0.0008 if RAID is not None and RAID.on else 0.004)):      # unstick hop, or the odd human hop (rarer in a raid)
            flags |= JUMP
            if now >= self.jump_until:
                self.jump_until = now + 0.25
        firing = False
        # fire only when the miss at the target is under ~0.35 m (head-sized), as a person waits for the crosshair
        gate = max(0.02, math.atan2(self.k['GATE_M'], max(dist, 1.0)))
        # 21:40: the gate used `err` = commanded yaw vs `want`, and `want` includes the deliberate flick error
        # (aim_err, up to ~0.4 rad), so bots fired while still off target (REAL look error 0.45 rad at 10-25 m).
        # Gate on the TRUE bearing to the (led) aim point instead.
        if tgt and now >= self.react_at:
            true_err = wrap(math.atan2(aim[1] - me[1], aim[0] - me[0]) - self.yaw)
        else:
            true_err = err
        # 05:10: no shooting at walls: the game's line-of-sight test says whether we can see the target. Blocked for
        # 1.5 s -> leave it for a few seconds (and walk the nav route meanwhile)
        vis_ = self.los_seen.get(tgt[0]) if tgt else None
        hidden_ = bool(vis_ and now - vis_[1] < 0.5 and vis_[0] == 0)
        sr_ = getattr(self, 'shot_ray', None)
        if (not hidden_ and tgt and sr_ and sr_[1] and now - sr_[0] < 0.4 and RAY_SHOT_HOLD != 'measure'
                and (RAY_SHOT_HOLD == 'all' or isinstance(tgt[0], tuple))):
            hidden_ = True                     # 11:30 P4: LOS says visible but the shot path is blocked - wait / reposition
            SC['shot_hold'] = SC.get('shot_hold', 0) + 1
        # a person
        # does not fire through a teammate. With YOU between this bot and its aim point (within 1.2 m of the line, nearer
        # than the target), the bot holds fire as for a blocked shot (and moves on after 1.5 s, the same as for a wall).
        # The super (splash) also waits while you are within 6 m of the bot or of its aim point (near_you_).
        # (raid: every hit read from the game: 210 damage between bots in 105 s, a bot killed by its own side):
        # the same for every teammate. Bots shoot with one identity, and to the game that is somebody hitting himself.
        p0_ = POSES.get(0) if tgt and not (isinstance(tgt[0], int) and tgt[0] == 0) else None
        mates_ = [(q_, 1.2 if j_ == 0 else 0.7) for j_, q_ in POSES.items() if q_ is not None and j_ != self.i and team_of(j_) == self.team
                  and not (tgt and tgt[0] == j_)] if tgt else []
        self.near_you_ = mate_hold_ = False
        if not hidden_ and mates_:
            ap_ = aim if now >= self.react_at else tgt[1]      # (aim is set only once the reaction time has passed)
            ex_, ey_, ez_ = me[0], me[1], me[2] + 1.5
            vx_, vy_, vz_ = ap_[0] - ex_, ap_[1] - ey_, ap_[2] - ez_
            L2_ = vx_ * vx_ + vy_ * vy_ + vz_ * vz_
            if L2_ > 1.0:
                for q_, r_ in mates_:
                    px_, py_, pz_ = q_[0] - ex_, q_[1] - ey_, q_[2] + 1.0 - ez_
                    t_ = (px_ * vx_ + py_ * vy_ + pz_ * vz_) / L2_
                    if 0.0 < t_ < 1.0:
                        cx_, cy_, cz_ = px_ - t_ * vx_, py_ - t_ * vy_, pz_ - t_ * vz_
                        if cx_ * cx_ + cy_ * cy_ + cz_ * cz_ < r_ * r_:
                            hidden_ = mate_hold_ = True
                            SC['friend_hold'] = SC.get('friend_hold', 0) + 1
                            break
                self.near_you_ = any(math.dist(q_[:3], ap_[:3]) < 6.0 for q_, _r in mates_) \
                    or p0_ is not None and self.team == team_of(0) and math.dist(p0_[:3], me[:3]) < 6.0
        self.hid_t = (getattr(self, 'hid_t', None) or now) if hidden_ else None
        if hidden_:
            self.los_wait += dt
            if self.los_wait > 1.5 and not (RAID is not None and RAID.must(self.i)):      # (its Oracle is walked to, not left for a Vex)
                self.blocked[tgt[0]] = now + random.uniform(2.5, 4.5)
                self.los_wait = 0.0
                self.los_blocks = getattr(self, 'los_blocks', 0) + 1
        else:
            self.los_wait = 0.0
        if self.who and tgt and not hidden_:
            self.catch_sight(tgt, now)
        lab_ok = True
        god_on = False
        self.magnet = False
        # while its hands are at work (a revive, a sword to pick up or to carry) it looks where that says: the lock-on would turn
        # its head to an enemy twenty times a second, and its steps with it
        hands_ = now - (getattr(self, '_steered', None) or (0.0, -9.0))[1] < 0.3 or getattr(self, 'reviving', False)
        if GODAIM and GOD_ON and tgt and not hands_ and not isinstance(tgt[0], tuple) and GOD_BAD.get(self.i, 0.0) < now \
                and not (self.who and now < self.react_at):
            # 13 Dec 10:55: the in-game aim (godaim.py) points this bot at the target every sim tick
            v_ = (0.0, 0.0, 0.0)
            if len(self.tgt_hist) >= 2 and self.tgt_hist[-1][0] - self.tgt_hist[0][0] > 0.1:
                (t0_, p0_), (t1_, p1_) = self.tgt_hist[0], self.tgt_hist[-1]
                v_ = tuple((p1_[k_] - p0_[k_]) / (t1_ - t0_) for k_ in range(3))
            # Magnetism: bots get no bullet magnetism (aim 0.2 m off -> 1/6 hits) - the game computes aim
            # assist only for the local player. A shot starts at the action's eye point (+0xA0), so while the game says
            # the target is in sight, the eye point goes onto the line to the target MAGNET_M short of it: the shot
            # still travels along this bot's own aim, so tracers and impacts look normal, but spread and small lead
            # errors cannot make it miss. Never without line of sight (no shots through walls). CB_MAGNET_M=0: off.
            vm_ = self.los_seen.get(tgt[0])
            self.magnet = MAGNET_M > 0 and bool(vm_) and vm_[0] != 0 and time.time() - vm_[1] < 1.0 \
                and math.dist(me[:2], tgt[1][:2]) > MAGNET_M + 0.5 and random.random() < MAGNET_P
            # 15 Dec 22:40 (own-grenade hits land 1.1-1.4 m from the thrower 0.4-1.8 s after the throw, 85 damage a tick):
            # the eye point sits exactly in the bot's head (GOD_FWD 0) and a grenade starts there - inside its own body.
            # While throwing, the eye is put NADE_FWD ahead along the aim (the press waits one step for it).
            throwing_ = now < getattr(self, 'grenade_until', 0) + 0.6
            nf_ = NADE_FWD if throwing_ else GOD_FWD
            # 15 Dec 23:55 (own-grenade hits now 2-4 m from the thrower ~2 s after: short throws into cover in front):
            # lob - aim NADE_LOB m higher per metre of distance while throwing, so the arc clears low cover
            az_ = GOD_AIM_Z + (NADE_LOB * math.dist(me[:2], tgt[1][:2]) if throwing_ else 0.0)
            if self.who:
                # the lock-on is exact, a hand is not. The cave aims at the target's place plus velocity x lead: a person's error goes in there
                off_, up_ = self.who.off_target(now, math.dist(me[:2], tgt[1][:2]))
                dx_, dy_ = tgt[1][0] - me[0], tgt[1][1] - me[1]
                n_ = max(math.hypot(dx_, dy_), 0.1) * max(GOD_LEAD, 0.02)
                v_ = (v_[0] - dy_ * off_ / n_, v_[1] + dx_ * off_ / n_, v_[2])
                az_ += up_
            god_on = GODAIM.aim(self.i, tgt[0], eye=GOD_EYE[0], aim_z=az_, lead=GOD_LEAD, vel=v_, fwd=nf_,
                                set_eye=not self.magnet, game_vel=not self.who)
            if god_on and not GODAIM.sane(self.i):
                # 17:40: a bad value from the cave: off for this bot for the rest of the run (Python aim takes over)
                GODAIM.clear(self.i); god_on = False
                GOD_BAD[self.i] = now + 5.0; SC['god_insane'] = SC.get('god_insane', 0) + 1
        elif GODAIM and GOD_ON and PVE_LOCK and tgt and not hands_ and isinstance(tgt[0], tuple) and tgt[0] in ENEMIES \
                and ENEMIES[tgt[0]].get('th') is not None and GOD_BAD.get(self.i, 0.0) < now and not (self.who and now < self.react_at):
            # the in-game lock-on was for players only, AI targets got the slower Python aim.
            # The cave aims at any transform (godaim.aim_at): the enemy's own live transform position (+0xE0, its
            # transform_handle from the squad reader), every sim tick, PVE_AIM_Z above its feet.
            import godaim as _ga, goto as _gt
            e_ = ENEMIES[tgt[0]]
            s_ = _ga.pos_addr(self.g, self.i)
            if s_ is not None:
                # the body's own physics part
                # (squad reader parts[], component +0x1A0, live), torso when there is one (enemy_aim_addr)
                t_, up_ = self.enemy_aim_addr(tgt) or (None, 0.0)
                # where does the aim point lie, relative to the bot?
                import struct as _st   # step() binds 'struct' locally further down
                try:
                    if not t_:
                        raise OSError('no point to aim at')
                    tp_ = _st.unpack('<3f', self.g.p.read(t_, 12)); sp_ = _st.unpack('<3f', self.g.p.read(s_, 12))
                    d_ = math.dist(tp_, sp_)
                    AIMSELF.append((self.i, tgt[0], [round(v, 1) for v in sp_], [round(v, 1) for v in tp_],
                                    [round(v, 1) for v in tgt[1][:3]], round(d_, 1)))
                    del AIMSELF[:-400]
                    if d_ < 3.0:
                        SC['pve_aim_self'] = SC.get('pve_aim_self', 0) + 1
                except (OSError, _st.error):
                    pass
                if t_:
                    # (aside of the part as well: the cave leads by a speed, so the metres go in as one)
                    v_ = tuple(e_.get('vel') or (0.0, 0.0, 0.0))
                    v_ = (v_[0] + self.aim_side[0] / PVE_LEAD, v_[1] + self.aim_side[1] / PVE_LEAD, v_[2])
                    god_on = GODAIM.aim_at(self.i, s_, t_, GOD_EYE[0], up_, PVE_LEAD, v_, GOD_FWD, set_eye=True)
                else:
                    GODAIM.clear(self.i)
                SC['pve_lock'] = SC.get('pve_lock', 0) + 1
                if god_on and not GODAIM.sane(self.i):
                    GODAIM.clear(self.i); god_on = False
                    GOD_BAD[self.i] = now + 5.0; SC['god_insane'] = SC.get('god_insane', 0) + 1
        elif GODAIM:
            GODAIM.eye_only(self.i, GOD_EYE[0])     # 13:10: the eye point every tick (jumps), aim stays Python's
        if god_on:
            # 18:10 (run 17:54: seen -> crosshair on only ~24%, 'in sight but not firing' 0.82): with the lock-on the cave
            # re-aims every tick, so the bot fires while strafing; only a real jump/fall (|vz| > 1.5) holds the trigger
            t_ok_ = GODAIM.ticks(self.i) > 1
            m_ok_ = self.move_ok(me, now, god=True)
            l_ok_ = self.god_look_ok(tgt, me)
            lab_ok = t_ok_ and m_ok_ and l_ok_
            gate = 9.0
            if not hidden_ and not lab_ok:
                # 15 Dec 22:50 ('in sight but not firing' 0.48-0.63): why the lock-on held the trigger, per step
                k_ = 'cave not aiming yet' if not t_ok_ else ('moving/airborne' if not m_ok_ else 'real look off the torso')
                if not m_ok_ and not l_ok_ and t_ok_:
                    k_ = 'moving/airborne + look off'
                WHYNOT[k_] = WHYNOT.get(k_, 0) + 1
        elif LAB_AIM and tgt and now >= self.react_at:
            lab_ok = self.lab_gate(tgt, me, aim, dist, now)
            gate = 9.0                      # the real-look gate below decides
        # what the raid names as a target is as big as it is far away (Crota's Oversoul: 165 m from the window, twenty across)
        # And where a part's rooms are wide its jobs say how far a shot is worth it (Crota from the window: 80 m).
        far_m_ = 260.0 if tgt and isinstance(tgt[0], tuple) and tgt[0][0] == 'o' else max(MAX_FIRE_M, RAID.far(self.i)) if RAID is not None else MAX_FIRE_M
        if tgt and PVE:
            # and why, for the 20 s line and the trace (aim_note)
            self.aim_note(now, tgt, dist, me, 'mate' if hidden_ and mate_hold_ else 'wall' if hidden_ else 'far' if dist >= far_m_
                          else ('slow aim' if not god_on else 'look' if not l_ok_ else 'air' if not m_ok_ else 'aim starts') if not lab_ok or abs(true_err) >= gate
                          else 'reload' if now < self.reload_until else 'fire')
        if tgt:      # 13:20: where the shots are lost (per bot: steps with a target, seen, crosshair on, in range, not reloading)
            fs_ = self.__dict__.setdefault('fire_stats', {'target': 0, 'seen': 0, 'on': 0, 'range': 0, 'loaded': 0})
            fs_['target'] += 1
            if not hidden_:
                fs_['seen'] += 1
                if lab_ok and abs(true_err) < gate:
                    fs_['on'] += 1
                    if dist < far_m_:
                        fs_['range'] += 1
                        if now >= self.reload_until:
                            fs_['loaded'] += 1
        if self.fire and tgt and not hidden_ and now >= self.react_at and abs(true_err) < gate and lab_ok and dist < far_m_ and now >= self.reload_until:
            if STREAMER and LAB_AIM:
                firing = True                   # held while on target; semi-autos are pulsed by the trigger logic below
                SC['fire_steps'] += 1
            elif now < self.burst_until:
                firing = True
            elif LAB_AIM and now >= self.burst_pause:
                # 13 Dec aimlab: one deliberate shot at a time on a settled aim, not long sprays (recoil)
                self.burst_until = now + 0.08
                self.burst_pause = now + random.uniform(0.35, 0.5)
                firing = True
            elif now >= self.burst_pause:      # human trigger: bursts of 0.3-0.9 s, pauses of 0.15-0.5 s
                self.burst_until = now + random.uniform(0.3, 0.9)
                self.aim_off = 0.0 if LAB_AIM else AIMCAL.pick(dist)
                self.burst_pause = self.burst_until + random.uniform(0.15, 0.5)
                firing = True
        # after the super tap the gun in hand is the
        # super's (Golden Gun: 3 shots); the normal trigger gates (magazine, settle, burst) know nothing of it. For 9 s
        # after a tap, with a target in sight and the aim on it, the trigger is pulsed every 0.6 s
        st_ = getattr(self, 'super_tap_at', None)
        if not firing and st_ is not None and 0.8 < now - st_ < 9.0 and tgt and not hidden_ and (god_on or abs(true_err) < gate):
            if (now - st_) % 0.6 < 0.12:
                firing = True
                SC['super_fire_steps'] = SC.get('super_fire_steps', 0) + 1
        # a held trigger stays held until the charge has fired
        if not firing and now < getattr(self, 'hold_until', 0) and tgt and not (STREAMER and (hidden_ or not lab_ok)):
            flags |= self.fire               # (15:10 audit: it sprayed walls and floors for 1.3 s after losing the aim)
        # when the target is not
        # reachable in a straight line, walk the nav-mesh route while still aiming at it (move vector turned into
        # the bot's own frame; the strafe sign is learned from how it actually moves)
        if tgt and now >= self.unstick_until and NAV is not None and hasattr(NAV, 'nm'):
            # 05:22: hidden by the game's line of sight -> always walk the route toward it to get a view
            vis0_ = self.los_seen.get(tgt[0])
            self._force_route = bool(vis0_ and now - vis0_[1] < 0.5 and vis0_[0] == 0)
            wp = self.nav_waypoint_to(me, tgt[1], now)
            if wp is not None and math.dist(wp[:2], tgt[1][:2]) > 3.0:
                mdir = math.atan2(wp[1] - me[1], wp[0] - me[0]) - self.yaw
                fwd, strafe = math.cos(mdir), math.sin(mdir) * self.strafe_sign
        cy_, cp_ = (self.lab_corr if LAB_AIM and tgt else (0.0, 0.0))
        if STREAMER and tgt:
            fy_, fp_ = getattr(self, 'flinch_ff', (0.0, 0.0))
            cy_, cp_ = cy_ + fy_, cp_ - fp_          # (pitch command is down-positive; e_p is up-positive)
        if LAB_AIM and tgt and now < getattr(self, 'slow_until', 0.0) and dist > 4.0 and not juking:
            fwd, strafe = fwd * 0.2, strafe * 0.2
        over = [(0x08, wrap(self.yaw + cy_)), (0x0C, self.pitch + cp_), (0x20, fwd), (0x24, strafe), (0x70, 1.0)]
        if STREAMER:
            fwd, strafe = self.decide_state(tgt, me, dist, hidden_, juking, fwd, strafe, now)
            over[2:4] = [(0x20, fwd), (0x24, strafe)]
        # Two bots pressed into the wall and the crates by Devil's Lair's first door: in a fight or a hunt the move goes TOWARD the enemy (decide_state 'fight' pushes straight at
        # it), and an enemy behind a wall pins the bot to that wall. On a strike route a bot that is told to move but has
        # moved under 0.4 m in 1.5 s takes the route instead for 3 s: 0.7 s backing off the wall, then the nav-mesh way to
        # a point a few steps ahead of its own place on your path. It keeps aiming; the fight resumes from the path.
        if STRIKE_ROUTE and getattr(self, 'state', '') in ('fight', 'hunt', 'roam'):
            wp_ = getattr(self, '_wall_ref', None)
            if abs(fwd) + abs(strafe) < 0.3 or wp_ is None or math.dist(wp_[1][:2], me[:2]) > 0.4:
                self._wall_ref = (now, tuple(me))
            elif now - wp_[0] > 1.5 and now >= getattr(self, 'wall_until', 0.0):
                self.wall_until, self.wall_t0 = now + 3.0, now
                self._wall_ref = (now, tuple(me))
                SC['wall_escapes'] = SC.get('wall_escapes', 0) + 1
            if now < getattr(self, 'wall_until', 0.0):
                if now - self.wall_t0 < 0.7:
                    fwd, strafe = -1.0, 0.0
                else:
                    try:
                        k_ = min(self.route_track(me) + 4, len(STRIKE_ROUTE) - 1)
                        g_ = STRIKE_ROUTE[k_]
                        wpt_ = self.nav_waypoint_to(me, g_, now) if (NAV is not None and hasattr(NAV, 'nm')) else None
                        pt_ = wpt_ if wpt_ is not None else g_
                        md_ = math.atan2(pt_[1] - me[1], pt_[0] - me[0]) - self.yaw
                        fwd, strafe = math.cos(md_), math.sin(md_) * self.strafe_sign
                    except Exception:  # noqa: BLE001
                        fwd, strafe = -0.5, 1.0
                over[2:4] = [(0x20, fwd), (0x24, strafe)]
        # 16 Dec 09:20 (ray navigation): the world direction this step moves in, for the rays ahead (run_team ray_tick)
        try:
            sg_ = getattr(self, 'strafe_sign', 1.0)
            mx_ = math.cos(self.yaw) * fwd - math.sin(self.yaw) * strafe * sg_
            my_ = math.sin(self.yaw) * fwd + math.cos(self.yaw) * strafe * sg_
            if math.hypot(mx_, my_) > 0.2:
                self.move_dir = (mx_ / math.hypot(mx_, my_), my_ / math.hypot(mx_, my_), now)
        except (TypeError, ValueError):
            pass
        # 16 Dec 10:10 (ray navigation): no floor within 2.5 m below, 1.5 m ahead along the move = a cliff or the map's
        # edge. Stop going forward unless the route itself goes down there (its next point 1.5 m+ lower)
        ra_ = getattr(self, 'ray_ahead', None)
        if RAY_NAV and ra_ and now - ra_[0] < 0.5 and len(ra_[1]) > 3 and fwd > 0.3:
            drop_ = ra_[1][3]
            pu_ = getattr(self, 'path_used', None)
            rp_ = getattr(self, 'nav_path' if pu_ and pu_[0] == 'nav' else 'navt_path', None)
            # a walked route through there (down a drop, or across a gap with a jump) is trusted
            on_route_ = bool(rp_) and pu_ is not None and now - pu_[1] < 1.0 and math.dist(rp_[0][:2], me[:2]) < 6.0
            if RAY_CLIFF and (drop_ is None or drop_ > 2.5) and not on_route_:
                fwd = 0.0
                over[2:4] = [(0x20, fwd), (0x24, strafe)]
                RAY_STATS['cliff_stops'] = RAY_STATS.get('cliff_stops', 0) + 1
                # 11:15 (Twilight round: 11,805 cliff-stopped steps, stuck events 780): a bot held at an edge must
                # not stand there - after 0.8 s it turns away (the ray ring picks the open side) and re-plans its route
                if getattr(self, 'cliff_since', None) is None:
                    self.cliff_since = now
                elif now - self.cliff_since > 0.8 and now >= self.unstick_until:
                    self.unstick_until = now + 1.0
                    self.unstick_yaw = wrap(self.yaw + math.pi)
                    self.want_ring = now
                    self.route_forced_until, self.navt_at, self.nav_at = now + 6.0, 0.0, 0.0
                    self.cliff_since = None
                    RAY_STATS['cliff_turns'] = RAY_STATS.get('cliff_turns', 0) + 1
            else:
                self.cliff_since = None
        # 13:35 sprint (action +0x38 = 1 with forward, measured from your shift key) while the target is hidden: get eyes
        # on it fast; slide (sprint, then crouch flag 0x1) as a dodge when you aim at it up close
        if STREAMER and ((tgt and hidden_ and not juking and dist > 6) or self.state in ('disengage', 'hunt', 'evade', 'reposition')
                         or getattr(self, 'obj_return', False)):
            sprint_ = 1                        # (the move vector from the state stays)
        else:
            sprint_ = 0
        # a sprinting Guardian's gun is
        # lowered. 'hunt'/'disengage'/'evade' held sprint even with the target in sight, so the trigger pulled and
        # nothing fired (runs today: 194 real shots for 1585 pulls). Never sprint while firing or with a target in sight.
        # sprint was only for hunting, falling back or
        # a hidden target, so following your path was always a walk. On a strike route a bot moving mostly forward
        # (forward 0.7+, sideways under 0.4) with no target in sight sprints, unless it is holding or yielding on the path
        # or within 4 m of the front's place ahead of you (it then keeps pace instead of overrunning).
        if STREAMER and STRIKE_ROUTE and not sprint_:
            fw_s = dict(over).get(0x20, 0.0); st_s = dict(over).get(0x24, 0.0)
            seen_s = tgt and not hidden_ and dist < far_m_
            if fw_s >= 0.7 and abs(st_s) < 0.4 and not seen_s and not getattr(self, 'route_hold', False):
                sprint_ = 1
                SC['travel_sprint_steps'] = SC.get('travel_sprint_steps', 0) + 1
        # with no strike route (raids, arenas, following you) a bot
        # travelling the same way (forward 0.7+, sideways under 0.4) with no target in sight sprints when it is going
        # somewhere: to its plate (4 m+ away) or back to you (10 m+ away)
        if STREAMER and not STRIKE_ROUTE and not sprint_ and FOLLOW:
            fw_s = dict(over).get(0x20, 0.0); st_s = dict(over).get(0x24, 0.0)
            seen_s = tgt and not hidden_ and dist < far_m_
            hs_ = HOLD_JOB.get('spots', {}).get(self.i)
            you_s = POSES.get(0)
            slow_s = COACH.habit(self.i, 'slow_m', 3.0) if COACH is not None else 3.0
            sprint_hold_ = (COACH.habit(self.i, 'sprint_hold', 1.0) if COACH is not None else 1.0) >= 0.5
            going_ = (hs_ is not None and sprint_hold_ and math.dist(me[:2], hs_[:2]) > slow_s + 5.0) or \
                     (hs_ is None and you_s is not None and math.dist(me[:2], you_s[:2]) > 10.0 and not (RAID is not None and RAID.on)) or \
                     (hs_ is None and RAID is not None and RAID.hurry(self.i, me)) or \
                     (self.gets_you_up() and math.dist(me[:2], YOU_DOWN['pos'][:2]) > 4.0)
            if fw_s >= 0.7 and abs(st_s) < 0.4 and not seen_s and going_:
                sprint_ = 1
                SC['travel_sprint_steps'] = SC.get('travel_sprint_steps', 0) + 1
        if firing or (tgt and not hidden_ and dist < far_m_ and now >= self.react_at):
            sprint_ = 0
        if STREAMER and now < getattr(self, 'slide_until', 0):
            over[2:4] = [(0x20, 1.0), (0x24, 0.0)]
            sprint_ = 1
            if now > self.slide_until - 0.45:
                flags |= CROUCH
                # in the slide itself let go of sprint when shooting - sprint held
                # with the trigger keeps the gun lowered; the slide keeps its momentum without it
                if firing:
                    sprint_ = 0
                    SC['slide_fire'] = SC.get('slide_fire', 0) + 1
        # 13 Dec: aim down sights in a fight beyond close range (action +0x84 = 0 while aiming; 0xFFFFFFFF otherwise)
        ads_ = LAB_AIM and tgt and now >= self.react_at and 4.0 < dist < far_m_ and not hidden_ and not sprint_ \
            and not juking and (not STREAMER or self.state in ('fight', 'ambush'))
        over.append((0x84, 0 if ads_ else 0xFFFFFFFF))
        # +0x80 is the weapon slot the player wants (yours reads 1 = your special, the scoped rifle). Bots copied
        # it and emptied their specials in ~1 min (11:01 user: special ammo is scarce, primaries are not):
        # hold the primary (slot 0).
        # weapons (+0x80 does switch to heavy): a person changes guns when one stops
        # shooting. After SWITCH_AFTER s of trigger on one gun, go to the next (primary <-> special); heavy for a
        # few seconds about once a minute when an enemy is within 30 m; slot 3 while a super gun may be out.
        if STREAMER and tgt:
            # pick the gun for the distance from what each gun has
            # landed at each range (WRANGE, kept between sessions), starting from sensible priors; switch at most every
            # 0.8 s so a gun is not dropped mid-fight for a metre of difference.
            best_ = pick_slot(dist, self.ammo_seen, {k_: self.wkey(k_) for k_ in (0, 1)})
            if best_ != self.slot and now - getattr(self, 'slot_since', 0) > 0.8:
                self.slot, self.slot_since, self.slot_trigger = best_, now, 0.0
        elif self.slot_trigger > self.k['SWITCH_AFTER']:
            self.slot = 1 if self.slot == 0 else 0
            self.slot_trigger = 0.0
            self.slot_since = now
        heavy_ok_ = UNLIMITED or sum(v_ or 0 for v_ in (self.ammo_seen.get(2) or (0, 0))) > 0   # never an empty heavy (unless unlimited)
        # a raid boss's moment (the Templar's shield down, Time's Vengeance): heavy and super at once, and none before
        burst_, save_ = (RAID.burst(self.i), RAID.save(self.i)) if RAID is not None else (False, False)
        if burst_ and not getattr(self, 'was_burst', False):
            self.heavy_at = self.super_at = 0.0
        self.was_burst = burst_
        heavy_ok_ = heavy_ok_ and not save_
        big_ = bool(tgt) and isinstance(tgt[0], tuple) and tgt[0] in ENEMIES and (ENEMIES[tgt[0]].get('vehicle') or ENEMIES[tgt[0]].get('wanted'))
        if heavy_ok_ and tgt and dist < 30 and now >= self.heavy_at and (not STREAMER or (not hidden_ and dist > 8
                                                                         and (UNLIMITED or self.ammo_seen.get(2) != (0, 0)))):
            # with unlimited ammo the heavy comes out every 15-25 s, and at once on a vehicle (Walker) or a squad the
            # script waits on (the boss)
            gap_ = (8, 15) if (UNLIMITED and big_) else ((15, 25) if UNLIMITED else (45, 75))
            self.heavy_at, self.heavy_until = now + random.uniform(*gap_), now + random.uniform(4, 7)
        slot = self.slot
        if now < self.heavy_until and heavy_ok_:
            slot = 2
        if tgt and isinstance(tgt[0], tuple) and tgt[0] in ENEMIES:
            self.weap_key = WEAP.key(ENEMIES[tgt[0]].get('kind') or ENEMIES[tgt[0]]['type'], dist)
            if now >= getattr(self, 'weap_until', 0) and (getattr(self, 'weap_for', None) != self.weap_key or now >= self.weap_until + 8.0):
                self.weap_for, self.weap_until = self.weap_key, now + random.uniform(4.0, 6.0)
                self.weap_slot = WEAP.pick(self.weap_key, self.ammo_seen)
            if slot != 2:                        # (the heavy's own turn, a boss's moment, stays)
                slot = getattr(self, 'weap_slot', 0)
        # the heavy (an explosive for most loadouts:
        # Hezen Vengeance, Gjallarhorn) is never held under HEAVY_MIN_M or at a target behind cover (the rocket hits
        # the wall in front of the bot) - whatever the heavy timer or the PvE weapon learner chose
        vetoed_ = not tgt or dist < HEAVY_MIN_M or (hidden_ and now - (getattr(self, 'hid_t', None) or now) > 0.6) \
            or PVE and getattr(self, 'near_you_', False)   # heavy unsafe now (a rocket where a teammate stands hurts him)
        if slot == 2 and vetoed_:   # 03:55: a flicker is not cover
            slot = self.slot if self.slot in (0, 1) else 0
            if (self.ammo_seen.get(slot) or (1, 1))[0] == 0 and (self.ammo_seen.get(1 - slot) or (1, 1))[0] != 0:
                slot = 1 - slot          # 05:40: the loaded one, not back to an empty gun
            SC['heavy_vetoed'] = SC.get('heavy_vetoed', 0) + 1
        if slot == 2 and not heavy_ok_:          # no picker (PvE learner included) takes an empty heavy
            slot = self.slot if self.slot in (0, 1) else 0
            SC['heavy_empty_refused'] = SC.get('heavy_empty_refused', 0) + 1
        # 03:25 (PvE run: 777 trigger pulls gave 65 real shots; all three guns used by every bot): every change of gun
        # costs the swap animation, and the pickers (range, PvE learner, heavy timer, the veto on a flickering line of
        # sight) changed it many times a second-ish. A gun is now kept SLOT_HOLD s unless its magazine is empty; the
        # heavy is only taken HEAVY_MIN_M + 4 m out (so a target walking around 14 m does not flip it); leaving the
        # heavy (the safety veto) is always allowed.
        prev_ = getattr(self, 'cur_slot', 0)
        # 04:10 (kill gauntlet: 2579 of 3871 reload steps with the target in sight): empty in a fight with the other
        # gun loaded -> swap to it (a swap is well under a second, a reload two or more), reload the empty one later
        if tgt and not hidden_ and prev_ in (0, 1) and (self.ammo_seen.get(prev_) or (1, 1))[0] == 0 \
                and (self.ammo_seen.get(1 - prev_) or (1, 1))[0] != 0 and slot != 2 \
                and (not isinstance(tgt[0], tuple) or getattr(self, 'weap_key', None) is None or (tgt[0][0] == 'o' and dist < 45.0)
                     or WEAP.dps(self.weap_key, 1 - prev_) > 0.4 * WEAP.dps(self.weap_key, prev_)):      # (no shotgun at 30 m)
            slot = 1 - prev_
            SC['swap_on_empty'] = SC.get('swap_on_empty', 0) + 1
        if slot != prev_ and prev_ != 3 and slot != 3:
            empty_ = (self.ammo_seen.get(prev_) or (1, 1))[0] == 0
            if (self.ammo_seen.get(slot) or (1, 1))[0] == 0 and tgt and not hidden_:
                slot = prev_          # (out of a fight it may go back to reload it) 05:20 (PvE: 1257 switches, mostly between EMPTY guns - never reloading): never to an empty gun
            elif slot == 2 and dist < HEAVY_MIN_M + 4.0:
                slot = prev_
            elif prev_ == 2 and not vetoed_ and not empty_ and now - getattr(self, 'cur_since', -99.0) < HEAVY_HOLD:
                slot = 2              # 06:45 (PvE: ~180 heavy swaps in 5 min): once out, the heavy stays out a while
            elif prev_ != 2 and (not empty_ or slot == 2) and now - getattr(self, 'cur_since', -99.0) < SLOT_HOLD:
                slot = prev_          # 05:40: an empty gun is not a reason to grab the heavy (0>2>0 loop, 1098 switches)
        if slot != prev_:
            self.cur_since = now
            SC['slot_switches'] = SC.get('slot_switches', 0) + 1
            why_ = 'empty' if (self.ammo_seen.get(prev_) or (1, 1))[0] == 0 else ('heavy' if 2 in (prev_, slot) else 'pick')
            sp_ = SC.setdefault('switch_why', {})
            sp_[f'{prev_}>{slot} {why_}'] = sp_.get(f'{prev_}>{slot} {why_}', 0) + 1
        self.cur_slot = slot
        # super weapons (Golden Gun): the held weapon becomes one we never saw on slots 0-2 -> keep slot 3 so our
        # weapon override does not put it away
        try:
            import firetest
            hh = firetest.held_handle(self.g, self.i)
            # 15 Dec 22:35 (super traces, Anomaly lab): after a press the held weapon goes to none (0xffffffff, the cast
            # animation) at 1.2-2.1 s and the charge to 0 - the super IS cast - then the old gun comes back and the charge
            # returns to 1.0: our weapon-slot override (+0x80 = 0/1/2 every step) put the Golden Gun (slot 3) away.
            # Now: weapon gone within 4 s of our press = the super is out -> slot 3 for 12 s, or until a known gun is back.
            pa_ = getattr(self, 'super_pressed_at', None)
            # 16 Dec 02:15: YOUR real Golden Gun showed as a NEW held weapon 0.6 s after the tap (+0x80 = 3 set by the game)
            new_gun_ = hh not in self.known_guns and hh != 0xFFFFFFFF and bool(self.known_guns)
            # 02:35: your Golden Gun came 0.6 s after the tap; a new handle at 3.4 s was the slot-0 swap, not a super
            if pa_ is not None and (0.3 <= now - pa_ <= 1.6 if SUPER_TAP else now - pa_ < 4.0) and (new_gun_ if SUPER_TAP else hh == 0xFFFFFFFF) \
                    and now >= getattr(self, 'super_slot_until', 0):
                self.super_slot_until, self.super_out_at, self.super_gun = now + 13.0, now, hh
                SC['supers_out'] = SC.get('supers_out', 0) + 1
            elif now < getattr(self, 'super_slot_until', 0) and now - getattr(self, 'super_out_at', now) < 2.0 \
                    and hh != getattr(self, 'super_gun', None):
                # 16 Dec 02:55 (tour traces: a 'new' gun that changed again within a second = weapon swaps through slots
                # 0/1/2 whose handles were not known yet): a Golden Gun stays in hand; this was not one
                self.super_slot_until = 0.0
                SC['supers_false'] = SC.get('supers_false', 0) + 1
            elif now < getattr(self, 'super_slot_until', 0) and now - getattr(self, 'super_out_at', now) > 3.0 \
                    and hh in self.known_guns and hh != 0xFFFFFFFF:
                self.super_slot_until = 0.0      # the super ended (Golden Gun spent): back to our own guns
            if now < getattr(self, 'super_slot_until', 0) and now - getattr(self, 'super_out_at', now) >= 2.0 \
                    and not getattr(self, '_super_counted', None) == self.super_out_at:
                self._super_counted = self.super_out_at        # held the same new gun 2 s: counted as a real super
                self.supers = getattr(self, 'supers', 0) + 1
                SC['supers_real'] = SC.get('supers_real', 0) + 1
                SUPER_EVENTS.append((round(now, 1), self.i, hex(getattr(self, 'super_gun', 0) or 0)))
            if SUPER_SLOT and now < getattr(self, 'super_try_until', 0) and hh not in self.known_guns and self.known_guns:
                self.super_slot_until = now + 12
                self.supers = getattr(self, 'supers', 0) + 1
            elif (now >= getattr(self, 'super_slot_until', 0) and now >= getattr(self, 'super_try_until', 0)
                  and now - getattr(self, 'slot_since', 0) > 1.5):
                self.known_guns.add(hh)
        except OSError:
            pass
        if now < getattr(self, 'super_slot_until', 0):
            slot = 3
        # 00:25 supertest/abiltest: the cast took only with the weapon slot at 0 (primary); slot 1 / 3 / template: no cast
        if not SUPER_TAP and (now < getattr(self, 'super_pressed_at', -99) + 2.5 or now < getattr(self, 'super_hold_until', 0)) \
                and now >= getattr(self, 'super_slot_until', 0):     # (Ghost-era rule; a tap keeps the gun in hand)
            slot = 0
        over.append((0x80, slot))
        # +0xA0..+0xAC is the aim origin (player 0's own action carries his camera position: 1.5 m up, ~0.5 m
        # ahead of his feet). Bots used to inherit HIS camera, so they aimed from his head; give each its own eye.
        # 15:10 audit: the same eye the in-game cave writes every tick (head height, no forward offset), so the pitch
        # computed above and the shot's real origin agree even if the cave is not installed
        if getattr(self, 'magnet', False) and tgt:
            ex_, ey_, ez_ = me[0], me[1], me[2] + GOD_EYE[0]
            tx_, ty_, tz_ = tgt[1][0], tgt[1][1], tgt[1][2] + GOD_AIM_Z
            dd_ = math.dist((ex_, ey_, ez_), (tx_, ty_, tz_)) or 1.0
            k_ = max(0.0, (dd_ - MAGNET_M) / dd_)
            over += [(0xA0, ex_ + (tx_ - ex_) * k_), (0xA4, ey_ + (ty_ - ey_) * k_), (0xA8, ez_ + (tz_ - ez_) * k_), (0xAC, 1.0)]
            SC['magnet_steps'] = SC.get('magnet_steps', 0) + 1
        elif EYE_TICK:
            over += [(0xA0, me[0]), (0xA4, me[1]), (0xA8, me[2] + GOD_EYE[0] + getattr(self, 'eye_lead', 0.0)), (0xAC, 1.0)]
        else:
            over += [(0xA0, me[0] + 0.5 * math.cos(self.yaw)), (0xA4, me[1] + 0.5 * math.sin(self.yaw)),
                     (0xA8, me[2] + 1.5), (0xAC, 1.0)]
        if firing:
            # 17:08: a held trigger fires a semi-automatic (your hand cannon) once; pull it again and again like a
            # person does (auto weapons keep firing either way)
            # each weapon learns
            # its trigger: 'pulse' (semi-autos) or 'hold' (charge/fusion, autos); switched when one gives no shots
            mode_ = self.trig_mode.get(getattr(self, '_mag_w', None), 'pulse')
            self.pull = True if mode_ == 'hold' else not getattr(self, 'pull', False)
            if mode_ == 'hold':
                self.hold_until = max(getattr(self, 'hold_until', 0), now + 1.3)
            if self.pull:
                flags |= self.fire
                AIMCAL.shot(dist, self.aim_off)
                self.pulls += 1
                self.dry[tgt[0]] = self.dry.get(tgt[0], 0) + 1
                # many pulls at one target and the game
                # reports no hit -> it is behind something; leave it for a few seconds and look for another
                if self.dry[tgt[0]] >= BLOCK_PULLS and dist > 4 and not USE_LOS:   # (the game's LOS decides now)
                    self.blocked[tgt[0]] = now + random.uniform(3, 6)
                    self.dry[tgt[0]] = 0
                self.measure_aim(tgt, me, aim if 'aim' in dir() else tgt[1], dist)
                self.last_shot = (now, tgt[0], dist, self.aim_off)
            self.shots += 1
            self.fired_at[tgt[0]] = now
            self._fire_recent = now
            self.trigger_time += dt
            self.slot_trigger += dt
            if tgt and isinstance(tgt[0], tuple) and getattr(self, 'weap_key', None):
                WEAP.fire(self.weap_key, getattr(self, 'cur_slot', 0), 0, dt)
            if tgt:
                wr_ = wr_row(getattr(self, 'cur_slot', 0), dist, self.wkey(getattr(self, 'cur_slot', 0))); wr_[3] += dt
        # 23:30: real shots = magazine decrements while (or just after) the trigger is held; pulls are only presses
        if now - getattr(self, '_fire_recent', -9) < 0.6:
            try:
                import firetest as _ft
                w_ = _ft.held_weapon(self.g, self.i)
                mag_ = self.g.p.u(w_ + _ft.MAGAZINE, 'i')
                pm_ = getattr(self, '_mag_prev', None)
                if mag_ > 0 and getattr(self, '_mag_w', None) == w_:
                    if pm_ is not None and mag_ < pm_:
                        self.trig_dry[w_] = 0
                    elif firing and not getattr(self, '_sprint_now', 0):
                        self.trig_dry[w_] = self.trig_dry.get(w_, 0) + 1
                        if self.trig_dry[w_] >= 25:          # ~1.7 s of trigger and the magazine never moved
                            self.trig_mode[w_] = 'hold' if self.trig_mode.get(w_, 'pulse') == 'pulse' else 'pulse'
                            self.trig_dry[w_] = 0
                            self.trig_switches = getattr(self, 'trig_switches', 0) + 1
                if pm_ is not None and getattr(self, '_mag_w', None) == w_ and 0 <= mag_ < pm_ <= pm_ + 0 and pm_ - mag_ <= 6:
                    self.real_shots += pm_ - mag_
                    AIRSTAT[0 if getattr(self, 'air_now', False) else 2] += pm_ - mag_
                    if getattr(self, 'react_open', False) and tgt:
                        SC['react'].append(round(now - self.seen_at, 3)); self.react_open = False
                    if tgt and tgt[0] == 0:
                        SC['shots_you'][band_of(dist)] += pm_ - mag_
                    if tgt and STREAMER and not isinstance(tgt[0], tuple):
                        az_ = WAIM.setdefault(f'{band_of(dist)}:{getattr(self, "aim_z_now", LAB_CHEST):.2f}', [0, 0.0])
                        az_[0] += pm_ - mag_
                    if tgt and isinstance(tgt[0], tuple):
                        self.enemy_shots.append((tgt[0], pm_ - mag_, getattr(self, 'cur_slot', 0), time.time()))
                        if getattr(self, 'weap_key', None):
                            WEAP.fire(self.weap_key, getattr(self, 'cur_slot', 0), pm_ - mag_, 0.0)
                        up_ = getattr(self, 'aim_up', None)
                        if up_ and up_[0] == tgt[0] and up_[1] is not None and getattr(self, 'cur_slot', 0) < 2:
                            AIMZ.shot(up_[1], up_[2], pm_ - mag_)
                        try_ = getattr(self, 'aim_try', None)
                        if try_ and try_[0] == tgt[0] and try_[2] is not None and up_ and up_[1] is None and up_[2] == try_[2]:
                            WEAK.shot(try_[1], try_[2], pm_ - mag_)
                        if COACH is not None and hasattr(COACH, 'on_shot') and getattr(self, 'cur_slot', 0) < 2:
                            COACH.on_shot(self.i, pm_ - mag_, time.time())
                    k_ = getattr(self, 'cur_slot', 0)
                    self.real_by_slot[k_] = self.real_by_slot.get(k_, 0) + (pm_ - mag_)
                    self.mag_caps[k_] = max(self.mag_caps.get(k_, 0), pm_)
                    if tgt:
                        wr_ = wr_row(k_, dist, self.wkey(k_)); wr_[0] += pm_ - mag_
                        self.ammo_seen[k_] = (mag_, self.g.p.u(w_ + _ft.RESERVE, 'i'))
                self._mag_prev, self._mag_w = mag_, w_
                if now - getattr(self, 'cur_since', -99.0) > 1.0:      # 04:10: the held gun's magazine, every step
                    k_ = getattr(self, 'cur_slot', 0)
                    self.ammo_seen[k_] = (mag_, (self.ammo_seen.get(k_) or (None, None))[1])
            except Exception:  # noqa: BLE001  (step imports struct locally further down: no struct.error here)
                self._mag_prev = None
        # 16:09 (all your input fields, one action at a time): reload = +0x78 3 -> 1 -> 0, melee = +0x34 = 1
        # (R1, ~0.2 s), grenade = +0x38 = 1 (L1), super = both (L1 + R1); a Golden Gun then shows weapon slot 3.
        # reload like a person: after ~2.5 s of trigger, or in a lull with a part-used magazine
        reload, lull_ = 0, False
        mag_ = getattr(self, '_mag_prev', None)
        if mag_ is not None:
            self.mag_cap = max(self.mag_cap, mag_)
            # a Gorgon has seen somebody and there are ten seconds: no reload in them (raid.py full; the bots' own cheat)
            if RAID is not None and getattr(self, 'cur_slot', 0) in (0, 1) and RAID.full(self.i):
                cap_ = self.mag_caps.get(getattr(self, 'cur_slot', 0), 0)
                if cap_ >= 3 and mag_ <= max(1, cap_ // 4) and now >= getattr(self, 'mag_fill_at', 0.0):
                    try:
                        import bodyops as _bo
                        import firetest as _ft
                        if _bo.of(self.g) is not None:
                            _bo.of(self.g).magazine(self.i, max(1, cap_ // 4) + 1, cap_, _ft.held_handle(self.g, self.i))
                            self.mag_fill_at = now + 0.25
                            SC['mag_fills'] = SC.get('mag_fills', 0) + 1
                    except OSError:
                        pass
        if STREAMER:
            # in a fight only an EMPTY magazine is reloaded;
            # a part-used one is topped up when the bot has broken off (disengage/hunt/roam) and nobody is in sight
            want_reload = mag_ == 0 or (self.state != 'fight' and (hidden_ or not tgt) and mag_ is not None
                                        and now >= getattr(self, 'no_topup_until', 0)
                                        and now - getattr(self, 'seen_last_t', -99.0) > 1.5
                                        and self.mag_cap and mag_ < self.mag_cap)
            # (an Oracle with 19 health left, the magazine empty): before the next ones come it is filled, whatever else is about
            if not want_reload and mag_ is not None and self.mag_cap and mag_ <= 0.6 * self.mag_cap and RAID is not None and RAID.lull(self.i) \
                    and not (tgt and not hidden_ and dist < 12.0):
                want_reload = lull_ = True
        else:
            want_reload = (self.trigger_time > self.k['RELOAD_AFTER'] or (not tgt and self.trigger_time > 0.6))
        if now >= self.reload_until and want_reload and now - getattr(self, 'cur_since', -99.0) > 0.8:
            SC['reloads'] += 1
            if tgt and not hidden_ and mag_ and self.mag_cap and mag_ > 0.3 * self.mag_cap:
                SC['bad_reloads'] += 1          # scorecard: reloaded with 30%+ left while the target was in sight
            self.mag_at_reload = mag_ or 0
            SC.setdefault('reload_why', {})
            w_ = 'empty' if mag_ == 0 else ('none' if mag_ is None else 'topup')
            SC['reload_why'][w_] = SC['reload_why'].get(w_, 0) + 1
            self._mag_prev = None          # 14:20: re-read after the reload (a stale 0 kept one bot reloading 85% of the time)
            self.reload_until = now + 2.2
            self.trigger_time = 0.0
            # (raid: every fifth reload took 4.2 s, two tries): pressed for half a second right after the last shot it is sometimes
            # over before the gun can take it
            self.reload_hold = now + 0.9
            self.reload_lull = lull_
        # 13 Dec 20:41 run: 42% of the steps with the crosshair on a target in sight were spent 'reloading' - the brain
        # held fire for a flat 2.2 s. Now the reload ends the moment the magazine shows rounds again (read each step).
        # 01:58 run: 89 of 139 reloads were top-ups started out of sight, and 31% of reload time had the target back
        # in sight. A top-up (rounds still in the magazine) is cancelled the moment the target shows: fire what's left.
        if now < self.reload_until and tgt and not hidden_ and (getattr(self, 'mag_at_reload', 0) or 0) > 0 \
                and not (getattr(self, 'reload_lull', False) and RAID is not None and RAID.lull(self.i)):
            self.reload_until = self.reload_hold = now
            self._mag_prev = None
            self.no_topup_until = now + 3.0      # 03:25: 618 of 653 top-ups were cancelled (line of sight flickers)
            SC['reload_cancel'] = SC.get('reload_cancel', 0) + 1
        if now < self.reload_until:
            SC['reload_steps'] = SC.get('reload_steps', 0) + 1
            if tgt and not hidden_:
                SC['reload_steps_seen'] = SC.get('reload_steps_seen', 0) + 1
        if getattr(self, 'reload_hold', 0) < now < self.reload_until:
            try:
                import firetest as _ft
                w_ = _ft.held_weapon(self.g, self.i)
                m_ = self.g.p.u(w_ + _ft.MAGAZINE, 'i')
                if m_ > max(0, getattr(self, 'mag_at_reload', 0) or 0):
                    self.reload_until = now
                    self._mag_prev, self._mag_w = m_, w_
                    SC['reload_early'] = SC.get('reload_early', 0) + 1
            except Exception:  # noqa: BLE001
                SC['reload_read_fail'] = SC.get('reload_read_fail', 0) + 1
        # 17:12 (reloadcheck.py): +0x78 = 1 HELD for 0.5 s reloads (mag 1 -> 9, reserve 141 -> 133); 3 -> 1 does not
        if now < getattr(self, 'reload_hold', 0):
            reload = 1
        r1 = l1 = 0
        # melee up close, at most every 1.0 s
        if tgt and dist < (max(self.k['MELEE_M'], MELEE_LUNGE) if STREAMER else self.k['MELEE_M']) and now >= self.melee_at \
                and not hidden_:
            self.melee_at, self.melee_until = now + (0.6 if STREAMER else 1.0), now + 0.4
        # a melee press at 6-20 m in sight, crosshair
        # on, when the melee has been idle for the learned cooldown (KNIFE['cd'], kept in brain-memory '_knife'); it
        # throws only if the ability is charged. Learned: a damage event on the target within 1 s with the magazine
        # unchanged = a knife (keep the cooldown, shave 5%); nothing = not charged yet (+4 s, up to 90 s).
        sm_ = getattr(self, 'since_melee', None)
        if STREAMER and tgt and not hidden_ and 6.0 < dist < 20.0 and lab_ok and sm_ is not None \
                and sm_ >= KNIFE['cd'] and now >= getattr(self, 'knife_at', 0) and now >= self.melee_at:
            self.knife_at = now + 3.0
            self.melee_until = now + 0.25
            self.knife_try = (now, tgt[0], getattr(self, '_mag_prev', None), len(self.dmg_dealt))
            KNIFE['tries'] = KNIFE.get('tries', 0) + 1
        kt_ = getattr(self, 'knife_try', None)
        if kt_ and now - kt_[0] > 1.0:
            self.knife_try = None
            landed_ = len(self.dmg_dealt) > kt_[3] and getattr(self, '_mag_prev', None) == kt_[2]
            if landed_:
                KNIFE['hits'] = KNIFE.get('hits', 0) + 1
                KNIFE['cd'] = max(10.0, KNIFE['cd'] * 0.95)
            else:
                KNIFE['cd'] = min(90.0, KNIFE['cd'] + 4.0)
        if tgt and not hidden_ and dist < MELEE_LUNGE:
            SC['lunge_steps'] += 1
            if now < self.melee_at:            # pressed within the last melee cycle (0.6 s)
                SC['melee_steps'] += 1
        if now < getattr(self, 'melee_until', 0):
            r1 = 1
            if tgt and isinstance(tgt[0], tuple) and dist < self.k['MELEE_M'] + 0.5 and abs(err) < 0.6 \
                    and now - getattr(self, '_last_melee_hit', 0) > 0.9:
                self._last_melee_hit = now
                self.enemy_melee.append((tgt[0], now))
        # grenade at mid range every 10-20 s (nothing happens while it recharges)
        # only at a target the game says is IN SIGHT (a grenade at
        # someone behind a wall hits the wall in front of the thrower), 9-22 m, from the ground, not far above the bot
        vg_ = self.los_seen.get(tgt[0]) if tgt else None
        seen_g_ = bool(vg_) and vg_[0] != 0 and now - vg_[1] < 0.6
        ground_g_ = abs(getattr(self, 'ztrail', [(0, 0)])[-1][1] - getattr(self, 'ztrail', [(0, 0)])[0][1]) < 0.3 if getattr(self, 'ztrail', None) else True
        # not while the shot path
        # is blocked (the grenade meets the obstacle near the thrower) and not with you within 6 m of either end
        sr_g_ = getattr(self, 'shot_ray', None)
        path_ok_ = not (sr_g_ and sr_g_[1] and now - sr_g_[0] < 0.8)
        if tgt and seen_g_ and ground_g_ and path_ok_ and not getattr(self, 'near_you_', False) and 9 < dist < 22 \
                and tgt[1][2] - me[2] < 3.0 and now >= self.grenade_at and abs(err) < 0.3:
            self.grenade_at, self.grenade_until = now + random.uniform(10, 20), now + 0.35
            self.grenade_from = now + 0.1        # the eye moves forward first (NADE_FWD), then the press
            SC['grenades'] = SC.get('grenades', 0) + 1
            self.nade_throw = (now, [round(v, 1) for v in me[:3]], round(dist, 1), [round(v, 1) for v in tgt[1][:3]])
        if getattr(self, 'grenade_from', 0) <= now < self.grenade_until:
            l1 = 1
        # super when an enemy is close-ish, tried every 20 s (does nothing until charged)
        self.read_abilities(now)
        self._last_dist = dist if tgt else 0
        charged = getattr(self, 'super_charge', None)
        good_moment_ = True
        if STREAMER and tgt:
            # 15:10: a super is spent where it pays: two or more enemies within 20 m, or losing this fight, or close
            n20_ = sum(1 for j_, p_ in POSES.items() if p_ is not None and j_ != self.i and team_of(j_) != self.team
                       and math.dist(p_[:2], me[:2]) < 20)
            losing_ = sum(d_ for t_, d_ in self.dmg_taken if now - t_ < 3.0) >= SHIELD_BREAK
            n20_ += sum(1 for e_ in ENEMIES.values() if e_.get('pos') and math.dist(e_['pos'][:2], me[:2]) < 20) if PVE else 0
            good_moment_ = (n20_ >= 2 or losing_ or dist < 20 or burst_) and not save_
        # the charge read full (1.0) at the end of every run - the gate was too
        # strict. Now: full charge and an enemy in sight within 30 m. A press that did not cast (still full 2 s later) is
        # tried again after 5 s, not 20.
        if now < getattr(self, 'super_at', 0) and getattr(self, 'super_pressed_at', None) and now - self.super_pressed_at < 25 \
                and charged is not None and charged >= 0.99 and now - self.super_pressed_at > 2.0:
            self.super_at = min(self.super_at, now + 5.0)
        # 15 Dec 23:30 (usersuper.py, screenshots): YOUR input control 7 - the one padpoke 17:35 tied to byte +0x3A and
        # called 'Golden Gun' from 'weapon slot 3' - opens the GHOST (nav mode), not the super. So every bot 'super' so
        # far pulled its Ghost out (gun away ~1-3 s, +0x80 = 3, SUPER_CHARGE field to 0). Off until the real super
        # input (and a real charge field) are found: CB_SUPER_BYTE=1 brings the old press back for tests.
        # with the in-game lock-on on an AI target the Python aim
        # error says nothing (the cave aims), so the lock-on counts as on target; and AI enemies count for the moment
        p0s_ = POSES.get(0)
        clear_of_you_ = True
        # no aim rule for tethers: the tether's team is fixed in run_team, super_teams
        if SUPER_TAP and tgt and 8 < dist < 30 and good_moment_ and not hidden_ and not getattr(self, 'near_you_', False) and clear_of_you_ \
                and now >= getattr(self, 'super_at', 0) and (abs(err) < 0.5 or god_on):
            # 16 Dec 02:15 (superlog.py, YOUR Golden Gun): L1 one frame (grenade byte), R1 the next frame (melee byte),
            # released; the gun becomes a new one 0.6 s later. No known charge field, so the tap is simply tried every
            # 15 s at a good moment; an uncharged super does nothing (the slot logic sees no new gun)
            self.super_at, self.super_tap_at = now + 15, now
            SC['super_presses'] = SC.get('super_presses', 0) + 1
            self.super_pressed_at = now
            self.super_try_until = now + 3.0
        elif SUPER_BYTE and tgt and dist < 30 and good_moment_ and not hidden_ and not getattr(self, 'near_you_', False) and clear_of_you_ \
                and now >= getattr(self, 'super_at', 0) and abs(err) < 0.5 and (charged is None or charged >= 0.99):
            # 22:07 (supertest.py): the super byte held 0.6 s cast 0/3, held 1.5 s cast 2/3 - hold it 1.6 s
            self.super_at, self.super_until = now + 20, now + 1.6
            SC['super_presses'] = SC.get('super_presses', 0) + 1
            self.super_pressed_at = now
            self.super_try_until = now + 2.0
        sup = 1 if now < getattr(self, 'super_until', 0) else 0
        # 17:35 (padpoke.py: your input record pressed control by control; meleetest.py: bot 5 next to you killed you
        # in 3.2 s): these are BYTES. Melee = byte +0x35, grenade = byte +0x38, super = byte +0x3A.
        # 13:50 keyprobe.py (your keys, in world): grenade (q) = byte +0x34, sprint (shift + forward) = +0x38. The
        # grenade used to sit on +0x38 and overwrote the sprint every step (no sprint, so no slides).
        # input bytes (keyprobe 13:50 + padpoke 17:35): +0x34 grenade (L1), +0x35 melee (R1), +0x38 sprint (L3),
        # +0x3A super
        # 15:30 second audit: NOT L1+R1 - STATUS 17:35 padpoke found the super on its own byte +0x3A (pressing it brought
        # your Golden Gun out), and pressing L1+R1 as well would throw a grenade and melee in the same instant
        l1_b = 1 if l1 else 0
        r1_b = 1 if r1 else 0
        st_ = getattr(self, 'super_tap_at', None)
        if st_ is not None and now - st_ < 0.16:      # the super tap: L1 first, then R1, one press each
            l1_b, r1_b = (1, 0) if now - st_ < 0.07 else (0, 1)
        # 06:35 (supers cast at targets 57-69 m away, 0 hits in the next 10 s, though the super press needs a target
        # within 25 m): grenade (L1) and melee (R1) held together IS the super on PS4. A grenade and a melee that
        # overlap by chance spent the super; now never both in one step unless the super is meant
        if l1_b and r1_b and not sup:
            l1_b = 0
            SC['l1r1_split'] = SC.get('l1r1_split', 0) + 1
        self.ability_swap(now, bool(l1_b or r1_b))
        self._sprint_now = sprint_ if STREAMER else 0
        over += [(0x34, (r1_b << 8) | (l1_b if STREAMER else 0)), (0x38, (sprint_ if STREAMER else l1) | (sup << 16))]
        # crouch now and then behind a fight, like a person peeking
        # on a strike route this peek crouch came while the bot was walking your path; there only in a fight it stands in)
        if tgt and dist > 15 and random.random() < 0.002 and not (STRIKE_ROUTE and self.state not in ('fight', 'ambush')):
            self.crouch_until = now + random.uniform(0.6, 1.5)
        if now < self.crouch_until:
            flags |= CROUCH
        over.append((MELEE_FIELD, reload))
        # 06:25 revive: next to where you fell, hold interact (and stop shooting, as a person reviving does)
        job_ = self.revive_job()
        # a bot reviving a teammate fights first if an opponent is in sight within 25 m (the revive waits)
        fight_ = bool(tgt) and not hidden_ and dist < 25
        if job_ and not fight_ and (math.dist(me[:2], job_[1][:2]) < 2.0 and abs(me[2] - job_[1][2]) < 1.5):
            d_ = BOT_DOWN[job_[0]]
            d_['held'] = d_.get('held', 0.0) + dt
            if d_['held'] >= REVIVE_HOLD_S:
                d_['done'] = now
                BOT_REVIVES['done'] += 1
        elif job_:
            BOT_DOWN[job_[0]]['held'] = 0.0        # let go: start again (as the game does)
        # at the spot and not fighting, hold the use as a revive
        # is held; the hold time is what bot_use reports after (let go: start again, as the game does)
        usp_ = USE_JOB.get('spot') if USE_JOB.get('bot') == self.i else None
        use_here_ = bool(usp_) and not fight_ and math.dist(me[:2], usp_[:2]) < 1.6 and abs(me[2] - usp_[2]) < 2.5
        if use_here_:
            USE_JOB['held'] = USE_JOB.get('held', 0.0) + dt
        elif usp_:
            USE_JOB['held'] = 0.0
        self._fight_now = fight_
        you_here_ = self.gets_you_up() and beside_you(me)
        revive_here_ = you_here_ or \
            (job_ and not fight_ and (math.dist(me[:2], job_[1][:2]) < 2.0 and abs(me[2] - job_[1][2]) < 1.5))
        if revive_here_ or use_here_:
            if revive_here_ and not getattr(self, 'reviving', False):
                REVIVES['holds'] += 1
            self.reviving = bool(revive_here_)
            flags &= ~self.fire
            uc = USE_CONTROL
            if uc and uc.get('kind') == 'flag':
                flags |= int(uc['value'])
            elif uc and uc.get('kind') == 'field':
                o_, v_ = int(uc['off']), int(uc['value'])
                hit_ = [k for k, (oo, _) in enumerate(over) if oo == o_]
                if hit_:
                    over[hit_[-1]] = (o_, over[hit_[-1]][1] | v_)     # shares a dword (e.g. +0x34 melee byte): OR in
                else:
                    over.append((o_, v_))
            if you_here_:
                # it looks at your Ghost, stands still and does nothing else (a reload takes the prompt away)
                yaw_, pitch_, fwd_, str_ = self.revive_you(me, now)
                self.yaw, self.pitch = yaw_, pitch_
                flags = (flags & ~(JUMP | JUMP2 | CROUCH | RELOAD | GRENADE)) | INTERACT
                over += [(0x08, yaw_), (0x0C, pitch_), (0x20, fwd_), (0x24, str_), (0x34, 0), (0x38, 0), (MELEE_FIELD, 0)]
        else:
            self.reviving = False
        # work for its hands (hands.py: a sword or a relic to pick up, to carry, to hit with): raid.py says the whole step
        st_ = None
        if RAID is not None and RAID.on and not you_here_:
            try:
                st_ = RAID.steer(self, me, now)
            except Exception as e_:  # noqa: BLE001
                SC['steer_err'] = SC.get('steer_err', 0) + 1
                self.errors['steer'] = repr(e_)
        if GODAIM and god_on and (st_ or self.reviving):
            GODAIM.eye_only(self.i, GOD_EYE[0])                          # (the first step of it: the lock-on lets go)
        if st_:
            turn_, was_ = 9.0 * dt, getattr(self, '_steered', None)      # (on from where it last looked for this, not from the aim above)
            y0_ = was_[0] if was_ and now - was_[1] < 0.3 else self.yaw
            self.yaw = wrap(y0_ + max(-turn_, min(turn_, wrap(st_['yaw'] - y0_))))
            self._steered = (self.yaw, now)
            self.pitch = st_.get('pitch', 0.0)
            n_ = st_.get('speed', 0.0)
            a_ = wrap(st_['dir'] - self.yaw) if n_ and 'dir' in st_ else 0.0
            flags = flags & ~(JUMP | JUMP2 | CROUCH | RELOAD | GRENADE | FIRE | self.fire | INTERACT)
            flags |= (INTERACT if st_.get('use') else 0) | (FIRE if st_.get('hit') else 0) | (JUMP if st_.get('jump') else 0)
            over += [(0x08, self.yaw), (0x0C, self.pitch), (0x20, math.cos(a_) * n_), (0x24, math.sin(a_) * n_ * self.strafe_sign),
                     (0x34, (1 if st_.get('hit2') else 0) << 16), (0x38, 1 if st_.get('sprint') and abs(a_) < 0.6 else 0),
                     # (+0x34, third byte: the right bumper with a blade in the hand. +0x70: how far the trigger is down; nobody sprints while it is)
                     (0x70, 1.0 if st_.get('hit') else 0.0),
                     (MELEE_FIELD, int(st_.get('square') or 0))]      # (+0x78 = 3: Square down, as a player's own record has it)
        # always write +4 ourselves: the slot starts as YOUR action, so without this a bot fires/jumps when you do
        import struct
        try:
            # (nor does it use something because you do)
            base_flags = struct.unpack('<I', self.act.action(0)[4:8])[0] & ~(JUMP | JUMP2 | FIRE | RELOAD | GRENADE | CROUCH | INTERACT)
        except OSError:
            base_flags = 0
        try:
            self.hazard_guard(me, over)          # the laser mesh is a no-go for every move, in every state
        except Exception:  # noqa: BLE001
            SC['hazard_guard_err'] = SC.get('hazard_guard_err', 0) + 1
        try:
            self.pit_guard(me, over, flags, now)
        except Exception as e_:  # noqa: BLE001
            SC['pit_guard_err'] = SC.get('pit_guard_err', 0) + 1
            if SC['pit_guard_err'] == 1:
                SAY(f'brains: the guard against pits failed: {e_!r}')
        over.append((0x04, base_flags | flags))
        mv_ = dict(over)
        self._last_move = (mv_.get(0x20, 0.0), mv_.get(0x24, 0.0))
        self.learn_strafe(me, self._last_move[0], self._last_move[1], now)      # (the move that is sent, not an earlier guess)
        # 14 Dec 21:15 THE AIM BUG (live test with you, shot1.py): the action cave copies YOUR action into every bot's
        # slot, so +0x90..+0x9C and +0xB0..+0xCC carried YOUR crosshair-target data (+0xB0 = the range to what you aim
        # at) and the game bent each bot's shot with it - shots into the floor a few metres in front of the bot.
        # 12 single shots at 14 m: 4/12 hit with your data, 3/3 (the player died) with it cleared. Cleared for every bot:
        mv_.pop(0x04, None)
        final_ = [(0x04, mv_.get(0x04, base_flags | flags))] + list(AIM_CLEAR) + [(o_, v_) for o_, v_ in mv_.items() if o_ not in AIM_CLEAR_OFF]
        SC['over_max'] = max(SC.get('over_max', 0), len(final_))
        self.act.set(self.i, final_)
        return {'t': round(now, 2), 'bot': self.i, 'team': self.team, 'pos': [round(v, 2) for v in me],
                'yaw': round(self.yaw, 2), 'target': tgt and tgt[0], 'dist': round(dist, 1), 'style': self.style,
                'fwd': round(fwd, 2), 'strafe': round(strafe, 2), 'fire': firing, 'flags': flags}


USE_DEAD_FLAG = False
PRO = os.environ.get('CB_SKILL', 'pro') == 'pro'
MIXED_SKILL = False     # brainsrun.py ... mixed: team A pro, team B normal   # 22:15 (user: bots like pros): reaction, flick, tracking, strafing
PVE = os.environ.get('CB_PVE') == '1'            # 21:50: bots also fight the game's own enemies (squads)
PVE_ONLY = os.environ.get('CB_PVE_ONLY') == '1'  # ...and leave each other alone
# strikes are
# played on the game's own ammo - no refills, and the heavy only with heavy ammo in it. brainsrun.py: on in strike mode
# (pveonly + follow) unless 'refill' is given.
REAL_AMMO = os.environ.get('CB_REAL_AMMO') == '1'
# brainsrun 'unlimited' - every held gun, heavy included, is topped up
# (the bots never pick up drops yet), and the heavy is taken even when it has never been seen loaded
UNLIMITED = os.environ.get('CB_UNLIMITED') == '1'
HITLOG = None   # brainsrun.py ... hitlog -> bodylab/hitlog.csv (every HUD hit pair, see run_team)
PVE_LOCK = os.environ.get('CB_PVE_LOCK', '1') != '0'    # the in-game lock-on aims at AI enemies too
DAMAGE_TEAMS = os.environ.get('CB_DAMAGE_TEAMS', '')               # firetest.set_damage_team for every new body: '1' always, '0' never, unset in the raid only
PIT_GUARD = os.environ.get('CB_PIT_GUARD', '1') != '0'   # nobody steps off the known floor in a raid (Brain.pit_guard)
PVE_LEAD = 0.05         # s an AI target is led by: the lock-on reads its place every tick, what is left is a tick or two
PVE_FEET_Z = 1.1        # m above an enemy's transform (its feet), when its body part cannot be read
PVE_AIM_Z = float(os.environ.get('CB_PVE_AIM_Z', '0.25'))  # m above the enemy's torso/body physics part (was 1.1 over its transform)
ENEMIES = {}                 # ('e', member handle) -> {'pos': [x, y, z] (body part), 'type': str, 'seen': t}
ENEMY_CRIT = {}              # enemy type -> [heights of precision hits above the body part position]
ENEMY_HEAD_DEFAULT = 0.55    # m above the body part position until crits on that type are seen (a first guess, tune in the lab)
SINCE_MELEE = 0x6DB0          # 21:42 abilscan: body object f32, seconds since the last melee
SUPER_CHARGE = 0x5C90        # 21:42 abilscan: body object f32, 1.0 = super charged, 0 right after the cast
MELEE_SINCE = 0x6DB0         # 21:42 abilscan: body object f32 seconds since the last melee (reset to 0 by one)
# 06:25 reviving (strike mode): when YOU are down, the nearest living bot walks to where you fell and holds the
# interact control there. Which control that is gets learned from your inputs (useprobe.py -> use-control.json:
# {"kind": "flag", "value": bit} for an action +4 bit, or {"kind": "field", "off": o, "value": v}).
YOU_DOWN = {}            # {'pos': (x, y, z), 'since': t, 'reviver': bot index}
REVIVES = {'tries': 0, 'holds': 0, 'done': 0, 'opened': 0, 'own': 0}      # got you up / opened by the server / your own respawn
# Read in the executable (56578): what Square does is decided before it becomes an action. While the player's
# interaction component has something usable in front of the eyes (0x747EC0 case 3 -> 0x3D1DA0) it is +4 bit 3 (0x748E70),
# counted until the component's own time is full (0x3D15F0); otherwise it is reload, +0x78 = 3. An earlier probe was made
# where nothing was in reach, so what it learned was reload: no bot ever used anything with that, and a reload even takes
# the prompt away (0x3D0D60). ("You are up again after 1.5 s", with the bot 96 m away, was your own respawn.)
USE_CONTROL = {'kind': 'flag', 'value': INTERACT}
REVIVE_NEAR = 2.2             # m: from here it looks at your Ghost and holds
REVIVE_STAND = 1.2            # m from it
REVIVE_LOOKS = ((0.6, 0.0), (1.0, 0.0), (0.2, 0.0), (0.6, 0.2), (0.6, -0.2), (1.4, 0.0))      # m above where you fell, rad aside
REVIVE_LOOK_S = 0.35          # s for each look
REVIVE_SIDE_S = 2.5           # s without a prompt before it tries from another side
REVIVE_ASK_S = 5.0            # s of holding without getting you up before it asks for help (raid/sidecar.mjs: respawn_open)
FLOOR_AGO_S, FLOOR_DROP_M = 8.0, 3.0
REVIVE_LIGHT_M = 25.0         # m it comes from when you can respawn by yourself
DOWN_AFTER_S = 0.6            # s without a body before you count as down
YOU_AT = {'last': None, 'floor': None, 'floor_t': -99.0, 'look_t': -99.0}
SAY = print


def interaction(game, i):
    """The game's own interaction component of a player (player record +0x27E0): {'prompt': something usable is in front of its
    eyes, 'held': s the use is held on it, 'count': uses}; None when it cannot be read."""
    import goto as _gt
    try:
        p, base = game.p, game.base
        rec = p.u(p.u(base + _gt.PLAYER_POOL, 'Q') + 8, 'Q') + i * 0x2AF0
        h, unit = p.u(rec + 0x27E0, 'I'), p.u(rec + 0x2708, 'I')
        if h in (0, 0xFFFFFFFF):
            return None
        table = base + _gt.OBJECT_TABLE
        entry = p.u(table + 8, 'Q') + (h & 0x1FFF) * p.u(table + 0x10, 'I')
        c = (entry - (p.u(table + 0x28, 'i') & 0xFFFFFFFFFFFFFFFF & p.u(entry + 8, 'Q'))) & 0xFFFFFFFFFFFFFFFF
        raw = p.read(c + 0x30, 0x8C)
        if struct.unpack_from('<I', raw, 0)[0] != unit:
            return None                                                 # not (yet) this body's
        held = struct.unpack_from('<f', raw, 0x84)[0]
        return {'prompt': raw[0x89] != 0 and struct.unpack_from('<I', raw, 0x1C)[0] != 0xFFFFFFFF,
                'held': held if 0.0 <= held < 60.0 else 0.0, 'count': struct.unpack_from('<I', raw, 0x74)[0]}
    except (OSError, struct.error, AttributeError, TypeError):
        return None


def carried(game, now):
    """The swords and relics that lie about or are in somebody's hands, from the game's own list (carry.py); None: it cannot be read (yet)."""
    try:
        import carry
        c = carry.of(game)
        c.step(now)
        return c if c.looked else None
    except (ImportError, OSError, AttributeError):
        return None


def clock():
    """The clock on the wall, as everybody else on this machine reads it (raid_hands.mjs: what was used since when)."""
    return time.time()


def fly(game, i, at):
    """One step of a leap: the bot's feet are there now. The game ignores a bot's second press in the air
    (1.27 m, whatever the pattern), so a leap is played along the arc a Guardian's would take, step by step and as fast (hands.arc)."""
    import bodyops
    ops = bodyops.of(game)
    if ops is None:
        raise OSError('the hook is not in')
    ops.post(bodyops.PUT, i, *[float(v) for v in at[:3]])


def take_up(game, i, s):
    """Bot i asks for the weapon that lies there (bodyops.BodyOps.take) -> (why not or 0, what the game said, what the request returned)."""
    import bodyops
    ops = bodyops.of(game)
    if ops is None:
        raise OSError('the hook is not in')
    return ops.take(i, s['thing'], s['part'])


def who_has(game, thing):
    """In whose hands that thing is, from the game itself: a player's number (0: you), -1 (it hangs on something else), None (it lies there); False: it cannot be read."""
    try:
        import carry
        return carry.of(game).on(thing)
    except (ImportError, OSError, AttributeError, struct.error):
        return False


def game_nav(path):
    """The walking map at that path, built once and kept (in the user's own folder for such things, not in the mod's): a raid's takes a minute and a half to
    build, and until then the bots stand there."""
    import hashlib, inspect, pickle, sys, tempfile
    import navmesh as nm_
    try:
        st, at = os.stat(path), os.path.join(os.environ.get('LOCALAPPDATA') or tempfile.gettempdir(), 'matchmaking-bots')
        os.makedirs(at, exist_ok=True)
        kept = os.path.join(at, os.path.basename(path) + '.built')
        with open(nm_.__file__, 'rb') as f_:
            key = [os.path.abspath(path), st.st_size, st.st_mtime_ns, sys.version, hashlib.sha1(f_.read()).hexdigest(), hashlib.sha1(inspect.getsource(GameNav).encode()).hexdigest()]
        try:
            with open(kept, 'rb') as f_:
                if pickle.load(f_) == key:
                    nav = GameNav.__new__(GameNav)
                    nav.__dict__.update(pickle.load(f_))
                    NAV_CACHE[os.path.normcase(os.path.abspath(path))] = nav
                    return nav
        except Exception:  # noqa: BLE001  (not there, cut off, of another time: it is built)
            pass
        nav, tmp = GameNav(path), f'{kept}.{os.getpid()}'
        try:
            with open(tmp, 'wb') as f_:
                pickle.dump(key, f_, protocol=5)
                pickle.dump(nav.__dict__, f_, protocol=5)
            os.replace(tmp, kept)
        except Exception as e_:  # noqa: BLE001
            SAY(f'brains: the walking map cannot be kept ({e_!r}): it is built again the next time')
        return nav
    except OSError:
        return GameNav(path)


def on_mesh(at, snap=0.4):
    """Is this a place on the game's walking map? None when there is no such map."""
    if not isinstance(NAV, GameNav):
        return None
    try:
        return bool(NAV.nm.locate_all(at[0], at[1], at[2], snap, 1))
    except Exception:  # noqa: BLE001
        return None


def ghost_place(at, fl, ago):
    """Where your Ghost waits (place, another one it may be at or None, did you fall off an edge): where you were seen last, on the
    ground under it when you were in the air; where you last stood when there is no ground under you (offline: you lay on a
    gate, 2 m from the nearest place on the walking map and no lower, and the bot looked for you on the map)."""
    if on_mesh(at) is None:
        return at, None, False                       # no walking map: what was seen
    near = fl is not None and ago < FLOOR_AGO_S and math.dist(at[:2], fl[:2]) < 40.0
    aside = fl if near and 1.0 < math.dist(at[:2], fl[:2]) < 8.0 else None
    try:
        here = [q[2] for _, q in NAV.nm.locate_all(at[0], at[1], at[2], 1.5, 4)]        # the floor you stood on, or its edge a step away
        under = [q[2] for _, q in NAV.nm.locate_all(at[0], at[1], None, 0.6, 8) if at[2] - 8.0 <= q[2] <= at[2] + 0.6]
    except Exception:  # noqa: BLE001
        here, under = [at[2]], []
    if near and fl[2] - at[2] > (FLOOR_DROP_M if here else 1.0):
        return fl, at if here else (at[0], at[1], max(under)) if under else None, True
    z = here[0] if here else max(under) if under else None
    if z is None or at[2] - z < 0.5:
        return at, aside if not here else None, False
    return (at[0], at[1], z), at if at[2] - z > 0.8 else None, False


def beside_you(me):
    """Near enough to your Ghost to try, or as near as the walking map goes (you lie on a rock, say)."""
    g, w = YOU_DOWN['pos'], YOU_DOWN.get('walk')
    return (math.dist(me[:2], g[:2]) < REVIVE_NEAR and abs(me[2] - g[2]) < 3.0) or \
        (w is not None and math.dist(me[:2], w[:2]) < 1.0 and math.dist(me[:3], g[:3]) < 6.0)


def revive_spot(me):
    """Where the bot that gets you up stands: a step from your Ghost on its own side, or the next place around it when the game gave
    it no prompt there. None: it stands there."""
    g = YOU_DOWN['pos']
    d = math.dist(me[:2], g[:2])
    k = YOU_DOWN.get('side', 0)
    w = YOU_DOWN.get('walk')
    if w is not None:                                 # you lie where the walking map has no floor: the nearest place it has
        return None if math.dist(me[:2], w[:2]) < 0.5 else tuple(w)
    if k == 0:
        return None if REVIVE_STAND - 0.6 <= d <= REVIVE_STAND + 0.5 else \
            tuple(g) if d > REVIVE_STAND else (g[0] + (me[0] - g[0]) / max(d, 0.05) * REVIVE_STAND, g[1] + (me[1] - g[1]) / max(d, 0.05) * REVIVE_STAND, g[2])
    a = YOU_DOWN.setdefault('from', math.atan2(me[1] - g[1], me[0] - g[0])) + 2.1 * k
    for r in (REVIVE_STAND, 0.7):
        at = (g[0] + r * math.cos(a), g[1] + r * math.sin(a), g[2])
        if on_mesh(at) is not False:
            break
    else:
        at = tuple(g)
    return None if math.dist(me[:2], at[:2]) < 0.35 else at


def you_down_update(now, poses, bots, say):
    """You: up, down (which bot gets you up, and where your Ghost is), up again."""
    global SAY
    SAY = say
    me = poses.get(0)
    if me is not None:
        if YOU_DOWN:
            y = YOU_DOWN
            t = now - y['since']
            by = y.get('reviver')
            if t < DOWN_AFTER_S:                            # not dead: a gate had you for a moment
                y.clear()
                YOU_AT['last'] = tuple(me[:3])
                return
            # only a bot that stood there and had the game's prompt got you up; any other time it was your own respawn
            real = by is not None and 'prompt_t' in y and not y.get('help')
            REVIVES['done' if real else 'opened' if y.get('help') else 'own'] = REVIVES.get('done' if real else 'opened' if y.get('help') else 'own', 0) + 1
            say(f"brains: you are up again after {t:.1f} s (" + (
                f"bot {by} got you up: there after {y['there'] - y['since']:.1f} s, the prompt after {y['prompt_t'] - y['since']:.1f} s" if real else
                f"the respawn was opened: bot {y.get('tried', by)} could not get you up" if y.get('help') else
                f"your own respawn; bot {by} was {'beside you' if 'there' in y else 'on its way'}" if by is not None else 'your own respawn') + ')')
            if real and COACH is not None:
                COACH.raid(by, True, 'chase_m', 1.0, now, poses.get(by), 'got you up', f'{t:.0f} s after you fell')
            YOU_DOWN.clear()
        YOU_AT['last'] = tuple(me[:3])
        if now - YOU_AT['look_t'] > 0.2:
            YOU_AT['look_t'] = now
            if on_mesh(me, 0.3):
                YOU_AT['floor'], YOU_AT['floor_t'] = tuple(me[:3]), now
        return
    if YOU_AT['last'] is None:
        return
    if not YOU_DOWN:
        at, fl = YOU_AT['last'], YOU_AT['floor']
        # you fell: your Ghost waits where you last stood, not down there (nobody walks into the abyss for it)
        # (near where you stood: a gate between two times moves you a thousand metres)
        g_, other_, fell = ghost_place(at, fl, now - YOU_AT['floor_t'])
        YOU_DOWN.update(pos=g_, other=other_, since=now, reviver=None)
        YOU_DOWN['say'] = f"brains: you are down at {[round(v, 1) for v in at]}" + (f", fell from {[round(v, 1) for v in fl]}" if fell else '')
    y = YOU_DOWN
    by = y.get('reviver')
    if now - y['since'] < DOWN_AFTER_S:
        return
    if y.get('say'):
        say(y.pop('say'))
    # (offline: you lay 2.6 m past the edge of the walking map; two bots stood there and never tried): not nearer for a
    # second within 4.5 m of you: that is as near as it gets, and it tries from there
    if by is not None and poses.get(by) is not None and 'there' not in y:
        d_ = math.dist(poses[by][:2], y['pos'][:2])
        if d_ < y.get('best', 99.0) - 0.15:
            y['best'], y['best_t'] = d_, now
        elif d_ < 4.5 and now - y['best_t'] > 1.0 and not y.get('walk') and abs(poses[by][2] - y['pos'][2]) < 3.0:
            y['walk'] = tuple(poses[by][:3])
    # as near as the walking map goes, and still too far away to pick you up: nobody can (3 s, then it asks as well)
    if by is not None and poses.get(by) is not None and y.get('walk') and math.dist(poses[by][:2], y['walk'][:2]) < 1.0 and not beside_you(poses[by]):
        y['due'] = now + 5.0
        if now - y.setdefault('off_t', now) > 3.0 and not y.get('help'):
            y['help'] = True
            SC['revive_asks'] = SC.get('revive_asks', 0) + 1
            say(f"brains: bot {by} cannot get nearer than {math.dist(poses[by][:3], y['pos']):.0f} m to you: asks for the respawn to be opened")
    # one that is not getting there makes room for another
    if by is not None and 'there' not in y and now > y.get('due', now) and len([j for j in bots if poses.get(j) is not None]) > 1:
        y.setdefault('late', {})[by] = now
        if COACH is not None:
            COACH.raid(by, False, 'chase_m', -2.0, now, poses.get(by), 'did not reach you', 'you were down and it was too slow')
        y['reviver'] = by = None
    if by is not None and poses.get(by) is not None and RAID is not None and not RAID.can_reach(poses[by], y['pos']):
        y['reviver'] = by = None                      # Atheon sent it away
    if y.get('help'):                                 # (the respawn is open: it goes back to its work)
        y['tried'], y['reviver'] = y.get('tried') or by, None
        return
    if by is None or poses.get(by) is None:
        far = (lambda j: RAID.way(poses[j], y['pos'])) if RAID is not None and RAID.on else (lambda j: math.dist(poses[j][:2], y['pos'][:2]))
        # a bot holding a plate is the last to leave it for a revive (+60 m in the choice)
        live = [((WHO[j].way_to_help(far(j)) if j in WHO else far(j)) + (60.0 if HOLD_JOB.get('spots', {}).get(j) else 0.0) + (300.0 if RAID is not None and RAID.needed(j) else 0.0) + (40.0 if now - y.get('late', {}).get(j, -99.0) < 15.0 else 0.0), j)
                for j in bots if poses.get(j) is not None and (RAID is None or RAID.can_reach(poses[j], y['pos']))]
        # where nobody respawns, whoever is nearest comes, however far; elsewhere you are back by yourself in a few seconds,
        # so only one that is close by and holds no plate
        if live and not (RAID is not None and RAID.on and RAID.st.get('dark')) and min(live)[0] > REVIVE_LIGHT_M:
            live = []
        if live:
            d, by = min(live)
            for k in ('there', 'look', 'look_t', 'side', 'side_t', 'from', 'uses0', 'uses', 'prompt_t', 'held', 'best', 'best_t'):
                y.pop(k, None)
            y['reviver'], y['due'] = by, now + 5.0 + min(d, 120.0) / 4.0
            # you lie where the walking map has no way to (on a rock, on a ledge of its own): as near as it goes
            y.pop('walk', None)
            if RAID is not None and RAID.on and isinstance(NAV, GameNav) and NAV.path(poses[by], y['pos']) is None:
                w = RAID.floor(y['pos'])
                if w is not None and math.dist(w, y['pos']) > 0.8:
                    y['walk'] = tuple(w[:3])
            REVIVES['tries'] += 1
            say(f"brains: bot {by} goes to get you up ({d:.1f} m)")
        # the bots that stand are all in another time: they need longer to come back to you (raid/sidecar.mjs waits for them)
        y['away'] = not live and any(poses.get(j) is not None for j in bots)


# 
# STRIKE_ROUTE = a walked path through the strike (training/runs/<run>/track.csv, brainsrun route=RUN[:T0:T1]), in
# order. The squad's progress is the furthest route point any bot has stood near. Each bot heads for a point ahead of
# that progress (its role sets how far: 'safe' just ahead on the walked path, 'direct' far ahead so the nav planner
# takes its own shortest way, the rest in between), clears enemies near the front first, and respawns at the front.
# Player 0 (your Guardian) is moved up behind the front so the world around the bots stays loaded.
STRIKE_ROUTE = []
ROUTE_PROG = [0]
BOT_ORDER = []                   # run_team's bot list (roles)
TAIL_T = [0.0]
TAIL_HOLD = [0.0]                # your Guardian is doing a use: no route steps until then
TAIL_K = [None]                  # the route point your Guardian stands on
ROUTE_ENGAGE_M = float(os.environ.get('CB_ROUTE_ENGAGE_M', '40'))
ROUTE_LOOK = {0: 2, 1: 10}       # bot role (index in the bot list) -> route points ahead of the FRONT (3 m each); others 4-7
                                 # (a cap only - a bot aims at most ROUTE_PURSUIT_MAX points past its own place)
ROUTE_HUNT_M = float(os.environ.get('CB_ROUTE_HUNT_M', '40'))
ROUTE_FIGHT_M = float(os.environ.get('CB_ROUTE_FIGHT_M', '60'))   # the fight the script waits on is this close to the front
ROUTE_CROWD_M = float(os.environ.get('CB_ROUTE_CROWD_M', '5'))   # this many m around a bot = a crowd
ROUTE_GAP = int(os.environ.get('CB_ROUTE_GAP', '2'))              # route points (3 m each) kept behind a higher-priority bot
WAIT_FRONT = [None]
PHASE_AT = [None, 0.0, 0, 0.0]   # (phase, since, front point when it began, last sweep)


def section_bounds(k):
    """(first, last) route point of the section holding point k: between the trigger points of your run."""
    n_ = len(STRIKE_ROUTE)
    lo_, hi_ = 0, n_ - 1
    for e_ in ROUTE_SECTIONS:
        if e_ <= k:
            lo_ = e_
        elif e_ < hi_:
            hi_ = e_
            break
    return max(0, lo_ - 3), min(n_ - 1, hi_ + 3)


# (BOT-DESIGN.md layer 1): progress is measured ALONG your path; see Brain.route_goal / route_track
ROUTE_AT_M = float(os.environ.get('CB_ROUTE_AT_M', '3.5'))           # a bot this close (xy) to a point stands at it
ROUTE_TRACK_AHEAD = 20           # points a bot's place may move on in one look along an unbroken stretch
ROUTE_LOOP_SPAN = int(os.environ.get('CB_ROUTE_LOOP_SPAN', '150'))   # ... and where your path loops back near itself
ROUTE_RELOC = 40                 # points around its last place / the front searched after a respawn or a jump
ROUTE_CUT_M = float(os.environ.get('CB_ROUTE_CUT_M', '2.0'))         # your path may leave a straight cut by this much
ROUTE_PURSUIT_MAX = int(os.environ.get('CB_ROUTE_PURSUIT', '5'))      # points ahead a bot on the path aims at, at most
ROUTE_OFFPATH_M = float(os.environ.get('CB_ROUTE_OFFPATH_M', '6.0'))  # farther than this from its place = off the path
TEACHER = None                   # teacher.Teacher while a strike route runs (run_team)
TRACK = None                     # the file raid.py writes everybody's place to, once a second (a real run only)
COACH = None                     # coach.Coach with no route of yours (raids, arenas): habits from stars and marks
RAID = None                      # raid.Raid in a raid it knows (raid.py): one job per bot for each part's mechanic
STRAFE_VOTES = [0]               # which way +strafe goes, voted by all bots together (learn_strafe)
HOLD_BOXES = {}                  # hold spot -> its box (the coach judges 'inside')
_RS = {'n': -1, 'first': None, 's': []}


def route_s():
    """Distance along your path (m) at each route point; cached, rebuilt when the route changes."""
    n_ = len(STRIKE_ROUTE)
    f_ = tuple(STRIKE_ROUTE[0][:3]) if n_ else None
    if _RS['n'] != n_ or _RS['first'] != f_:
        s_, acc_ = [], 0.0
        for k_ in range(n_):
            if k_:
                acc_ += math.dist(STRIKE_ROUTE[k_ - 1][:3], STRIKE_ROUTE[k_][:3])
            s_.append(acc_)
        _RS.update(n=n_, first=f_, s=s_)
    return _RS['s']


def route_cut_ok(me, k0, q, tol=None):
    """May a bot at `me` (its place: route point k0) walk straight to point q, past the points between? Only when
    your own path between them stays within tol m of that straight line (no bend: no U-turn around a wall, no way round
    a hole) and within 1.5 m of its height (no stairs up and down, no ledge)."""
    tol = ROUTE_CUT_M if tol is None else tol
    b_ = STRIKE_ROUTE[q]
    ax_, ay_, az_ = me[0], me[1], me[2]
    vx_, vy_, vz_ = b_[0] - ax_, b_[1] - ay_, b_[2] - az_
    L2_ = vx_ * vx_ + vy_ * vy_
    for j_ in range(k0 + 1, q):
        p_ = STRIKE_ROUTE[j_]
        t_ = 0.0 if L2_ < 1e-6 else max(0.0, min(1.0, ((p_[0] - ax_) * vx_ + (p_[1] - ay_) * vy_) / L2_))
        if math.hypot(p_[0] - (ax_ + t_ * vx_), p_[1] - (ay_ + t_ * vy_)) > tol:
            return False
        if abs(p_[2] - (az_ + t_ * vz_)) > 1.5:
            return False
    return True


def hazard_route_cap(k0, span=40):
    """The first point of your path from k0 on (within span points) inside a no-go circle in force, padded by
    HAZARD_PAD + 1 m; None when there is none (or no circle is in force)."""
    hz_ = hazard_active()
    if not hz_ or not STRIKE_ROUTE:
        return None
    for q_ in range(max(0, k0), min(len(STRIKE_ROUTE), k0 + span)):
        p_ = STRIKE_ROUTE[q_]
        if any(math.hypot(p_[0] - hx_, p_[1] - hy_) < r_ + HAZARD_PAD + 1.0 for hx_, hy_, r_ in hz_):
            return q_
    return None


def route_front_update(bot, k, me):
    """The squad's front = the furthest place on your path a bot really reached (its tracked place, standing
    within 4 m of it); while the script waits it stays where the wait began (as before)."""
    if not STRIKE_ROUTE or k is None or k <= ROUTE_PROG[0]:
        return
    if WAIT_FRONT[0] is not None:
        k = min(k, WAIT_FRONT[0])
        if k <= ROUTE_PROG[0]:
            return
    if math.dist(me[:3], STRIKE_ROUTE[k][:3]) < 4.0:
        ROUTE_PROG[0] = k
        ROUTE_LOG.append((round(time.time() - RUN_T0[0], 1), k, [round(v, 1) for v in STRIKE_ROUTE[k]], bot.i))
        del ROUTE_LOG[:-400]


RESCUE_T = {}
RESCUE_LOG = []
STRAGGLE = [None, -1]            # (since, log mark of the last fall/phase)
STRAGGLE_AT = [0.0]
# since when the script waits on squads while no enemy is tracked anywhere


def stuck_wait_(bot):
    """after STRAGGLE_S s of a script wait with no tracked enemy, the squads the
    script still names ('X was reported alive and has not fallen yet') are counted as fallen through the lab file
    (runtime.lab_place 'fall:'). LAB AID for unattended runs; every use is logged and counted in the summary."""
    # the test is now PROGRESS - no squad fell and no phase
    # changed in the script's log for STRAGGLE_S s while it waits
    if not LAB_AIDS:          # no auto progression, no bypassing: those are what the bots must learn
        return
    now_ = time.time()
    if now_ - STRAGGLE_AT[0] < 5.0:
        return
    STRAGGLE_AT[0] = now_
    try:
        mod_ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        path_ = os.path.join(mod_, 'content', 'generated', 'd1script-sidecar.log')
        size_ = os.path.getsize(path_)
        with open(path_, 'rb') as f_:
            f_.seek(max(0, size_ - 30000))
            tail_ = f_.read().decode('utf-8', 'replace')
        last_ = max(tail_.rfind(' fell ('), tail_.rfind('"type":"phase"'), tail_.rfind('carrying on'))
        mark_ = size_ - len(tail_.encode('utf-8')) + last_ if last_ >= 0 else -1
        if STRAGGLE[0] is None or mark_ != STRAGGLE[1]:
            STRAGGLE[0], STRAGGLE[1] = now_, mark_
            return
        if now_ - STRAGGLE[0] < STRAGGLE_S:
            return
        STRAGGLE[0] = now_
        tail_ = tail_[-6000:]
        import re as _re
        names_ = sorted(set(_re.findall(r'\w+: (sq_\w+) was reported alive and has not fallen yet', tail_)))
        if names_:
            with open(os.path.join(mod_, 'tools', 'scripthost', 'lab-place.txt'), 'w', encoding='utf-8') as f_:
                f_.write('\n'.join('fall:' + n_ for n_ in names_) + '\n')
            SC['lab_falls'] = SC.get('lab_falls', 0) + len(names_)
            STRAGGLE_LOG.append((round(now_ - RUN_T0[0], 1), names_))
    except OSError:
        pass


# the lab 'fall:' of stuck
# squads and the rescue teleports are OFF unless CB_LAB_AIDS=1 / brainsrun 'labaids'
LAB_AIDS = os.environ.get('CB_LAB_AIDS', '0') == '1'
STRAGGLE_S = float(os.environ.get('CB_STRAGGLE_S', '150'))
STRAGGLE_LOG = []
_SW = {'t': 0.0, 'v': False}


# a world's laser webs and their nutblocks are no-go circles while
# phase01 and phase02 run (the seal goes up with the playfight in phase01; the last layer drops at the end of phase02).
# A route or hunt goal inside one moves to that circle's edge on the bot's side. The circles come from an optional
# JSON file named by CB_HAZARDS_FILE ({"<world>": [[x, y, radius], ...]}, metres); unset or unreadable = no hazards.
_HZ = {'file': None, 'v': {}}


def hazards():
    path_ = os.environ.get('CB_HAZARDS_FILE')
    if not path_:
        return {}
    if _HZ['file'] != path_:
        _HZ['file'] = path_
        try:
            with open(path_, encoding='utf-8') as f_:
                _HZ['v'] = {k_: [tuple(float(v_) for v_ in c_[:3]) for c_ in cs_] for k_, cs_ in json.load(f_).items()}
        except (OSError, ValueError, TypeError, AttributeError):
            _HZ['v'] = {}
    return _HZ['v']


HAZARD_PHASES = (1, 2)
HAZARD_PAD = 1.0                 # m kept clear around each circle (route goals, the planner, every move)
_PH = {'t': 0.0, 'v': None}


def current_phase():
    """The script runner's phase index now (its last '"type":"phase","index":N' in the sidecar log), read once a second."""
    now_ = time.time()
    if now_ - _PH['t'] < 1.0:
        return _PH['v']
    _PH['t'] = now_
    try:
        path_ = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'content', 'generated',
                             'd1script-sidecar.log')
        with open(path_, 'rb') as f_:
            f_.seek(max(0, os.path.getsize(path_) - 400000))
            tail_ = f_.read().decode('utf-8', 'replace')
        i_ = tail_.rfind('"type":"phase","index":')
        j_ = tail_.rfind('"type":"loaded"')
        if i_ > j_ >= -1 and i_ >= 0:
            m_ = re.match(r'"type":"phase","index":(\d+)', tail_[i_:])
            _PH['v'] = int(m_.group(1)) if m_ else None
        elif j_ >= 0:
            _PH['v'] = None
    except (OSError, ValueError):
        pass
    return _PH['v']


def hazard_active():
    """The no-go circles (x, y, r) in force now: this map's hazards() while the script runs a HAZARD_PHASES phase."""
    hz_ = hazards().get(MAP_KEY or '')
    if not hz_ or current_phase() not in HAZARD_PHASES:
        return ()
    return hz_


def hazard_clamp(goal, me):
    if goal is None or me is None:
        return goal
    hz_ = hazard_active()
    if not hz_:
        return goal
    for hx_, hy_, r_ in hz_:
        r2_ = r_ + HAZARD_PAD
        if math.hypot(goal[0] - hx_, goal[1] - hy_) < r2_:
            bx_, by_ = me[0] - hx_, me[1] - hy_
            bd_ = math.hypot(bx_, by_) or 1.0
            goal = (hx_ + bx_ / bd_ * r2_, hy_ + by_ / bd_ * r2_, goal[2] if len(goal) > 2 else me[2])
            SC['hazard_clamps'] = SC.get('hazard_clamps', 0) + 1
    return goal


_VEH = {'t': 0.0}


def unread_line(snap):
    """what the squad reader could not place, for the log: bodies it does not know (by name), and the other reasons."""
    other_, why_ = {}, {}
    for t_ in snap.get('others') or ():
        n_ = (RAID.name_of({'type': f"{t_['group']:x}/{t_['squad']}"}) if RAID is not None else '') or f"{t_['group']:x}/{t_['squad']}"
        other_[n_] = other_.get(n_, 0) + 1
    for q_ in snap.get('squads') or ():
        for e_ in q_.get('errors') or ():
            r_ = e_.get('reason', '')
            if 'no supported physical component' not in r_:
                why_[r_] = why_.get(r_, 0) + 1
    return (f"; bodies it does not know: {other_}" if other_ else '') + (f"; not read: {why_}" if why_ else '')


def vehicle_members(game, snap):
    """squad members with no biped body/torso part (the Walker, Shanks, skiffs) from the squads the reader
    reported with 'no supported physical component': handle, transform, group, squad index and the live position
    address (transform entity +0x60) and value. Same tables as d1_squad_tracking (member table 0x25D79A0, entity table
    0x2692220, 240-byte entries, parent link +0x54), build 56578."""
    out_ = []
    want_ = {(r_['group'], r_['index']) for r_ in snap.get('squads', [])
             if any('no supported physical component' in e_.get('reason', '') for e_ in r_.get('errors', []))}
    if not want_:
        return out_
    R_ = game.tracker; p_ = R_.p
    idx_, content_ = R_.content()
    start_, count_ = struct.unpack('<hh', p_.read(content_ + 0x2BD1C + 4, 4))  # 56578, unverified; not derived yet
    mt_ = game.base + 0x25D79A0; et_ = game.base + 0x2692220  # 56578, unverified; the tables d1_squad_tracking reads
    mdata_, mstride_ = p_.u(mt_ + 8, 'Q'), p_.u(mt_ + 16, 'I')
    edata_, estride_ = p_.u(et_ + 8, 'Q'), p_.u(et_ + 16, 'I')
    for j_ in range(max(0, min(count_, 512))):
        dx_ = p_.u(content_ + 0x2A51C + 2 * (start_ + j_), 'H')  # 56578, unverified; not derived yet
        rec_ = content_ + 0x510 + dx_ * 0x38
        comp_ = R_.resolve(p_.u(rec_ + 16, 'I')) + p_.u(rec_ + 24, 'Q')
        sensor_ = R_.resolve(p_.u(comp_ + 0x1A8, 'I'))
        h_, kind_, index_ = struct.unpack('<IBxh', p_.read(sensor_, 8))
        if (h_, index_) not in want_:
            continue
        n_ = p_.u(comp_ + 0x278, 'i')
        if not 0 < n_ <= 32:
            continue
        pairs_ = p_.read(comp_ + 0x27C, n_ * 8)
        for i_ in range(n_):
            try:
                handle_ = R_.pair(pairs_[i_ * 8:(i_ + 1) * 8])
                raw_ = p_.read(mdata_ + (handle_ & 0x1FFF) * mstride_, 0x58)
                if struct.unpack_from('<I', raw_, 0x38)[0] != handle_ or struct.unpack_from('<I', raw_, 0x50)[0] != 0xFFFFFFFF:
                    continue
                tr_ = struct.unpack_from('<I', raw_, 0x3C)[0]
                if tr_ in (0, 0xFFFFFFFF) or estride_ != 240:
                    continue
                a_ = edata_ + (tr_ & 0x1FFF) * estride_ + 0x60
                pos_ = struct.unpack('<3f', p_.read(a_, 12))
                if not all(v_ == v_ and abs(v_) < 1e5 for v_ in pos_):
                    continue
                out_.append({'handle': handle_, 'transform': tr_, 'group': h_, 'squad': index_, 'addr': a_, 'pos': pos_})
            except Exception:  # noqa: BLE001
                continue
    return out_


def script_waiting():
    """True while our script runner waits for squads the game has REPORTED ALIVE to fall. Read from
    the waits' own lines over the last 200 KB of the sidecar log (content/generated/d1script-sidecar.log, written in the
    last 15 s): since the last phase change, a squad with a '<squad> was reported alive and has not fallen yet' line (every
    60 s while it stands) is waited on until '<squad> fell (' or '<squad>: its area unloaded'. The old test looked at the
    last 4 KB only, which the client's incident lines push out in seconds. A squad placed but not spawned yet does not
    count (nothing to hunt; holding the front for it could keep the bots away from where it spawns). Read once a second."""
    now_ = time.time()
    if now_ - _SW['t'] < 1.0:
        return _SW['v']
    _SW['t'] = now_
    try:
        path_ = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'content', 'generated',
                             'd1script-sidecar.log')
        if now_ - os.path.getmtime(path_) > 15.0:
            _SW['v'] = False
            return False
        with open(path_, 'rb') as f_:
            f_.seek(max(0, os.path.getsize(path_) - 200000))
            tail_ = f_.read().decode('utf-8', 'replace')
        pend_, want_ = set(), set()
        for l_ in tail_.splitlines():
            if '"type":"loaded"' in l_ or '"type":"phase"' in l_:
                pend_.clear(); want_.clear(); continue
            m_ = re.search(r'\w+: (\S+) was reported alive and has not fallen yet', l_)
            if m_:
                pend_.add(m_.group(1)); want_.add(m_.group(1)); continue
            m_ = re.search(r'\w+: waiting for (\S+) to be reported alive', l_)     # every squad waited on
            if m_:
                want_.add(m_.group(1)); continue
            m_ = re.search(r'\w+: (\S+) fell \(', l_) or re.search(r'^(\S+): its area unloaded', l_) or \
                re.search(r'never reported (\S+) alive within', l_)
            if m_:
                pend_.discard(m_.group(1)); want_.discard(m_.group(1))
        _SW['wanted'] = sorted(want_)
        # a waited squad the client currently counts alive (squad_alive count > 0) holds too
        alive_ = {}
        for m_ in re.finditer(r'"type":"squad_alive","bundle":(\d+),"type_index":(\d+),"count":(\d+)', tail_):
            alive_[f"{int(m_.group(1)):x}/{m_.group(2)}"] = int(m_.group(3))
        if not _ROWKEY:
            try:
                wanted_types()
            except Exception:  # noqa: BLE001
                pass
        for n_ in want_:
            if alive_.get(_ROWKEY.get(n_, ''), 0) > 0:
                pend_.add(n_)
        _SW['v'] = bool(pend_)
        _SW['pending'] = sorted(pend_)
        _SW['v'] = bool(pend_)
        _SW['pending'] = sorted(pend_)
    except OSError:
        _SW['v'] = False
    return _SW['v']


_SF = {'t': 0.0, 'v': False, 'use_at': 0.0, 'uses': 0}
INVULN = {}          # enemy id -> until when no bot targets it (it took no damage under fire: a spawn room)
_ROWKEY = {}
_ROWNAME = {}


def wanted_types():
    """the squads the script waits on, as the squad reader's types ('<bundle hex>/<row index>'), from the
    names in the sidecar log (script_waiting) and the world's content export (CB_BUNDLES_DIR, the folder
    holding <world>.json; unset = no lookup; row names are read, never written)."""
    script_waiting()
    dir_ = os.environ.get('CB_BUNDLES_DIR')
    if not _ROWKEY and MAP_KEY and dir_:
        try:
            ex_ = json.load(open(os.path.join(dir_, f'{MAP_KEY}.json'), encoding='utf-8'))
            for b_ in ex_['bundles']:
                for r_ in b_['rows']:
                    if r_.get('typeId') == 1 and r_.get('name'):
                        _ROWKEY.setdefault(r_['name'], f"{b_['bundle']:x}/{r_['typeIndex']}")
                        _ROWNAME.setdefault(f"{b_['bundle']:x}/{r_['typeIndex']}", r_['name'])
        except (OSError, ValueError, KeyError):
            _ROWKEY[''] = None
    return {_ROWKEY[n_] for n_ in _SW.get('wanted', ()) if _ROWKEY.get(n_)}


def script_use_waiting():
    """True while the script has an activity flag up
    (an interaction armed: '"type":"activity_flag" ... "active":true') and no interaction has been reported since."""
    now_ = time.time()
    if now_ - _SF['t'] < 1.0:
        return _SF['v']
    _SF['t'] = now_
    try:
        path_ = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'content', 'generated',
                             'd1script-sidecar.log')
        with open(path_, 'rb') as f_:
            f_.seek(max(0, os.path.getsize(path_) - 20000))
            tail_ = f_.read().decode('utf-8', 'replace')
        on_ = tail_.rfind('"type":"activity_flag"')
        on_ = on_ if on_ >= 0 and '"active":true' in tail_[on_:on_ + 80] else -1
        _SF['v'] = on_ > max(tail_.rfind('"type":"interaction"'), tail_.rfind('"active":false'))
    except OSError:
        _SF['v'] = False
    return _SF['v']


def use_interaction(say):
    """the local Guardian does the armed use (useat.py WORLD N: walk/turn there, hold Square until the client
    reports it), in its own process so the bots keep going. Once per 30 s. useat.py is not in this folder yet: when it
    is missing this logs that and does nothing."""
    if time.time() - _SF['use_at'] < 30.0 or not MAP_KEY:
        return False
    here_ = os.path.dirname(os.path.abspath(__file__))
    csv_ = os.path.join(os.path.dirname(here_), 'brain', f'{MAP_KEY}.interactions.csv')
    if not os.path.exists(csv_):
        return False
    helper_ = os.path.join(here_, 'useat.py')
    if not os.path.exists(helper_):
        _SF['use_at'] = time.time()
        say('brains: the script has a use armed, but useat.py is not in this folder: nothing is done for the Guardian')
        return False
    import subprocess, sys as _sys
    _SF['use_at'] = time.time(); _SF['uses'] += 1
    subprocess.Popen([_sys.executable, helper_, MAP_KEY, '0'], cwd=here_,
                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    say(f'brains: the script has a use armed (activity flag up): the Guardian goes to do it (useat.py {MAP_KEY} 0)')
    TAIL_HOLD[0] = time.time() + 15.0
    return True


# HOLD jobs: places a script needs occupied (a raid's plates). They are read from content/generated/holds.json,
# {"world": NAME, "holds": [{"name", "box": [[min x, y, z], [max x, y, z]], "want": bots}]}, which holds.py writes from
# mod.json's "holds" and the script host's call trace; without the file no bot holds anything. The nearest free
# bots stand in each box and keep shooting; the client's own player monitor counts them. The brain writes everyone's
# positions to content/generated/bot-poses.json. A holding bot is never pulled back by the catch-up.
HOLD_JOB = {'spots': {}, 'sig': None}     # bot index -> (x, y, z) inside its box
_HD = {'t': 0.0, 'pt': 0.0}
def _gen_path(name):
    return os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'content', 'generated', name)
def _in_box(q, box, pad=0.0):
    mn_, mx_ = box
    return all(mn_[k] - pad <= q[k] <= mx_[k] + pad for k in range(2)) and mn_[2] - 1.5 <= q[2] <= mx_[2] + 1.5
HOLD_FLOOR = {}         # box -> (floor z, mesh it was read from)
HOLD_WAIT = {}          # spot -> s without progress before the bot is put on it (the Templar's ring is up for 10 s only)


def raid_aims(game):
    """the lock-on aims at an address it reads every tick; an Oracle has no body to read, so its place is
    written into the lock-on's own memory (free from +0x800 on) and that address is what it aims at."""
    data_ = getattr(GODAIM, 'data', None) if GODAIM else None
    if not data_:
        return
    for eid_, e_ in list(ENEMIES.items()):
        if eid_[0] != 'o' or e_.get('pa'):
            continue
        slot_ = _RAID_SLOTS.setdefault(eid_[1], len(_RAID_SLOTS) % 64)
        a_ = data_ + 0x800 + 16 * slot_
        try:
            game.p.write(a_, struct.pack('<4f', e_['pos'][0], e_['pos'][1], e_['pos'][2] - PVE_AIM_Z, 1.0))
        except OSError:
            continue
        e_['pa'], e_['th'] = a_, 0


_RAID_SLOTS = {}


def hold_floor(box):
    """The height a bot stands at in a hold's box. A box can start metres below the plate, so its bottom is
    not the floor. The floor is the highest nav-mesh polygon inside the box; without one, 2 m above the bottom."""
    got_ = HOLD_FLOOR.get(box)
    if got_ is not None and got_[1] is NAV:
        return got_[0]
    (x0, y0, z0), (x1, y1, z1) = box
    zs_ = [c_[2] for c_ in NAV.nm.cent if x0 <= c_[0] <= x1 and y0 <= c_[1] <= y1 and z0 <= c_[2] <= z1] \
        if isinstance(NAV, GameNav) else []
    z_ = max(zs_) if zs_ else min(z0 + 2.0, (z0 + z1) / 2)
    HOLD_FLOOR[box] = (z_, NAV)
    return z_


def write_poses(now):
    if now - _HD['pt'] < 0.25:
        return
    _HD['pt'] = now
    try:
        tmp_ = _gen_path('bot-poses.json.tmp')
        os.makedirs(os.path.dirname(tmp_), exist_ok=True)
        with open(tmp_, 'w') as w_:
            json.dump({'t': time.time(), 'world': MAP_KEY,
                       'poses': {str(i_): [round(v_, 2) for v_ in q_[:3]] for i_, q_ in POSES.items() if q_ and i_ != 0},
                       'you': [round(v_, 2) for v_ in POSES[0][:3]] if POSES.get(0) else None,
                       # for how long you have been down: the raid's sidecar tells the host when the party is dead
                       'down': round(now - YOU_DOWN['since'], 1) if YOU_DOWN else 0,
                       # a bot stood there, held the use and you are still down
                       'help': bool(YOU_DOWN.get('help')), 'away': bool(YOU_DOWN.get('away')),
                       # which bot goes for which thing, and what they used: nobody's console says it for them (raid_hands.mjs)
                       **({'fetch': {str(i_): j_['name'] for i_, j_ in RAID.mem.get('fetch', {}).items()}, 'uses': RAID.keep.get('uses', []),
                             # (does the game know them by names of their own? raid.py say_names)
                             **({} if RAID.keep.get('named') is None else {'named': RAID.keep['named']})}
                          if RAID is not None and RAID.on else {})}, w_)
        os.replace(tmp_, _gen_path('bot-poses.json'))
    except OSError:
        pass
def raid_knows():
    """raid.py says who holds what: its sidecar tells it what stands where, and it has your places. Without either one the bots hold a
    raid's plates as in any other place (holds.py)."""
    return RAID is not None and RAID.on and bool(RAID.vol)


def holds_now(say, now):
    """The places that want somebody now: [{'name', 'box', 'want', ...}]."""
    if raid_knows():
        return RAID.holds()              # the plates, the ring that keeps the Templar here, the pillars
    if 'holds' not in _HD:
        import holds
        _HD['holds'] = holds.Holds(MAP_KEY, say, _gen_path('holds.json'))
    _HD['holds'].tick(now)
    try:
        path_ = _gen_path('holds.json')
        if time.time() - os.path.getmtime(path_) > 3600:
            raise OSError
        d_ = json.load(open(path_))
        return [h_ for h_ in d_.get('holds', []) if h_.get('world') in (None, MAP_KEY) and h_.get('box')]
    except (OSError, ValueError):
        return []


def damage_teams():
    """Does a new body's damage go out with its team? (CB_DAMAGE_TEAMS; unset: only where raid.py plays, the one place it was tried)"""
    return DAMAGE_TEAMS == '1' or (DAMAGE_TEAMS != '0' and RAID is not None)


def hold_update(say, brains, now):
    if now - _HD['t'] < 0.5:
        return
    _HD['t'] = now
    holds_ = holds_now(say, now)
    # a bot is kept on its plate while that plate needs
    # holding, even when its pose is missing for a moment (a respawn, a teleport); before, it lost the plate, the
    # catch-up put it back beside you and another bot was sent, over and over
    last_ = HOLD_JOB.setdefault('last_pose', {})
    for b_ in brains:
        if POSES.get(b_.i):
            last_[b_.i] = POSES[b_.i]
    pos_ = lambda b_: POSES.get(b_.i) or last_.get(b_.i)
    cand_ = [b_ for b_ in brains if pos_(b_) and YOU_DOWN.get('reviver') != b_.i]      # (not the one that gets you up)
    you_ = POSES.get(0)
    old_ = dict(HOLD_JOB['spots'])
    job_ = {}
    need_ = []
    # each hold wants HOLD_WANT bots ("want"), side by
    # side 1.5 m apart around the box centre; a plate you stand on wants one fewer
    taken_ = set()
    for h_ in holds_:
        box_ = (tuple(h_['box'][0]), tuple(h_['box'][1]))
        if h_.get('bots'):                                # raid.py says itself which bot stands where
            for i_, s_ in h_['bots'].items():
                job_[i_] = tuple(s_[:3]); taken_.add(i_)
                HOLD_BOXES[job_[i_]] = box_
                HOLD_WAIT[job_[i_]] = h_.get('wait', 20.0)
            continue
        want_ = int(h_.get('want', 1)) - (1 if you_ and _in_box(you_, box_) else 0)
        cx_, cy_ = (box_[0][0] + box_[1][0]) / 2, (box_[0][1] + box_[1][1]) / 2
        for k_ in range(max(0, want_)):
            ox_ = 0.0 if want_ == 1 else (-0.75 + 1.5 * k_ / max(1, want_ - 1))
            # raid.py knows where in the box there is floor (a pillar stands in the middle of its own box)
            need_.append(tuple(h_['spots'][k_][:3]) if k_ < len(h_.get('spots') or ()) else (cx_ + ox_, cy_, hold_floor(box_)))
            HOLD_BOXES[need_[-1]] = box_
            HOLD_WAIT[need_[-1]] = h_.get('wait', 20.0)
    for c_ in need_:                                  # first: a bot already on this plate keeps it
        for b_ in cand_:
            if b_.i not in taken_ and old_.get(b_.i) and math.dist(old_[b_.i][:2], c_[:2]) < 0.1:
                job_[b_.i] = c_; taken_.add(b_.i); break
    for c_ in need_:                                  # then the nearest free bot
        if any(math.dist(s_[:2], c_[:2]) < 0.1 for s_ in job_.values()):
            continue
        free_ = [b_ for b_ in cand_ if b_.i not in taken_ and math.dist(pos_(b_)[:2], c_[:2]) < 300.0]   # (not from another time)
        if not free_:
            continue
        # (in the raid by the way to walk there, not as the crow flies)
        b_ = min(free_, key=lambda b_: RAID.way(pos_(b_), c_) if RAID is not None and RAID.on else math.dist(pos_(b_)[:2], c_[:2]))
        job_[b_.i] = c_; taken_.add(b_.i)
    since_ = HOLD_JOB.setdefault('since', {})
    for i_ in job_:
        since_[i_] = now
    if job_ != old_:
        if job_:
            say('holds: ' + ', '.join(f'bot {i_} to {s_[0]:.0f},{s_[1]:.0f}' for i_, s_ in job_.items()) + f' ({len(holds_)} hold(s) up)')
        elif old_:
            say('holds: nothing to hold now')
    HOLD_JOB.update(spots=job_, sig=tuple(sorted(h_['name'] for h_ in holds_)))

USE_JOB = {}                     # a bot doing the armed use (the Ghost deploy) while you play alongside


def bot_use(say, brains, now):
    """with you playing alongside, the bot with a body nearest the
    recorded use spot (brain/WORLD.interactions.csv: where you used it, and how long the client took to report it) goes
    there and holds; after the recorded report time it reports its completed use to the script runner (lab-live.txt
    'interact <name> by bot N'), which takes it only while the use is armed - as the client's own report is taken. The
    script cannot tell a bot's use from yours. The bot's Ghost is not drawn at the console (not built)."""
    if not MAP_KEY:
        return
    if 'spot' not in USE_JOB:
        here_ = os.path.dirname(os.path.abspath(__file__))
        csv_ = os.path.join(os.path.dirname(here_), 'brain', f'{MAP_KEY}.interactions.csv')
        try:
            import csv as _csv
            r_ = next(_csv.DictReader(open(csv_, encoding='utf-8')))
            USE_JOB['spot'] = (float(r_['x']), float(r_['y']), float(r_['z']))
            USE_JOB['after'] = float(r_.get('report_after_s') or r_.get('hold_s') or 5.0)
        except (OSError, StopIteration, KeyError, ValueError):
            USE_JOB['spot'] = None
    spot_ = USE_JOB.get('spot')
    if not spot_ or now - USE_JOB.get('sent', 0.0) < 20.0:
        return
    live_ = [b_ for b_ in brains if POSES.get(b_.i)]
    if not live_:
        return
    cur_ = USE_JOB.get('bot')
    if cur_ not in [b_.i for b_ in live_]:
        cur_ = min(live_, key=lambda b_: math.dist(POSES[b_.i][:2], spot_[:2])).i
        USE_JOB.update(bot=cur_, held=0.0)
        say(f'brains: the script has a use armed: bot {cur_} goes to do it at {tuple(round(v_, 1) for v_ in spot_)}')
    if USE_JOB.get('held', 0.0) >= USE_JOB['after']:
        # the one armed interactable ('*': the runner takes it only if exactly one is armed, as the client's report is)
        if lab_live_write(f'interact * by bot {cur_}'):
            USE_JOB['sent'] = now
            SC['bot_uses'] = SC.get('bot_uses', 0) + 1
            say(f'brains: bot {cur_} held the use {USE_JOB["held"]:.1f} s at the spot: reported to the script runner')
        USE_JOB['held'] = 0.0


def lab_live_write(line):
    """One command for the script runner's LIVE channel (tools/scripthost/lab-live.txt, read and removed by
    runtime.lab_live). Written whole (a temporary file, then renamed) so the runner never reads it half-written; a file
    it has not taken yet keeps its lines."""
    d_ = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'tools', 'scripthost')
    path_, tmp_ = os.path.join(d_, 'lab-live.txt'), os.path.join(d_, 'lab-live.tmp')
    for _ in range(3):
        try:
            old_ = open(path_, encoding='utf-8').read() if os.path.exists(path_) else ''
        except OSError:
            old_ = ''
        try:
            with open(tmp_, 'w', encoding='utf-8') as f_:
                f_.write(old_ + line + '\n')
            os.replace(tmp_, path_)
            return True
        except OSError:
            time.sleep(0.05)
    return False


ROUTE_JUMPS = set()              # route point indices where you pressed jump (inputs.csv pad.cross)
ROUTE_SECTIONS = []              # route point indices where the script reported a trigger in your run (section ends)
ROUTE_LEASH_M = float(os.environ.get('CB_ROUTE_LEASH_M', '25'))
WITH_YOU = [False]               # you play alongside: your Guardian is never moved, no uses are done for you
ROUTE_LOG = []                   # (t, progress index, point) when the front moves on
FOLLOW = False          # 05:50 strike mode: with no enemy in sight, bots follow you (player 0) on the nav mesh
MAP_KEY = os.environ.get('CB_MAP_KEY', 'default')     # spawn map / nav mesh name: 'default' = Rusted Lands (navmesh-factory.json); else navmesh-<key>.json
USE_LOS = os.environ.get('CB_LOS', '1') != '0'   # 11:45: on again, with handles refreshed every loop and the guards in
                                                 # (was False: brainsrun.py ... los)
MAX_RESPAWNS = 50      # 04:40: 0 in PvE tests (rebuilding a bot an enemy killed crashed the game 3 times)
BOT_DOWN = {}         # 02:50: downed bot -> {'pos', 'since', 'reviver', 'held', 'done'}
BOT_REVIVES = {'downs': 0, 'assigned': 0, 'done': 0, 'expired': 0, 'placed': 0, 'fallback': 0, 'returned': 0}
# 16 Dec 07:00 (B7): teammate revives only in modes that have them (matchbots passes CB_MODE, crucible.json's mode id);
# no CB_MODE (lab rounds: Skirmish playlist) keeps them on
REVIVE_MODE = os.environ.get('CB_MODE', '') in ('', 'skirmish', 'elimination', 'trials', 'doubles')
REVIVE_HOLD_S = float(os.environ.get('CB_REVIVE_S', '2.0'))   # interact hold for a revive (not measured on 56578 yet)
REVIVE_WINDOW = 15.0  # s a downed bot waits for a teammate before the normal respawn
REVIVE_REACH = 40.0   # m: teammates further than this do not go
REBUILD_GAP = float(os.environ.get('CB_REBUILD_GAP', '0'))    # s between two new bodies; 0: rebuild_gap's
BLOCK_PULLS = 10       # trigger pulls at one target without a hit before it counts as behind cover
SPREAD_AT_START = True # who begins in somebody's way is dropped once and comes back at a spawn point (in_the_way)
ENEMY_NEAR, MATE_NEAR = 15.0, 1.5       # m: nobody begins this near to somebody of the other side, or to one of their own


def in_the_way(places, team):
    """Who has to begin somewhere else: of two that stand too near to each other the one with the higher number; you (0) stay. places: {player: (x, y, z)
    or None}. bodylab.py puts each at a spawn point of their own already where the map's are known. Dropping them all cost an eleventh bot 110 s: they come
    back one at a time."""
    stay, go = [], []
    for i in sorted(places):
        if places[i] is None:
            continue
        near = any(math.dist(places[i][:3], places[j][:3]) < (MATE_NEAR if team(i) == team(j) else ENEMY_NEAR) for j in stay)
        (go if near and i else stay).append(i)
    return go


def rebuild_gap(bots):
    """Seconds between two new bodies in a match of so many bots. 22:01: 5 s crashed the game (0x65B7F2) on the 2nd rebuild 5 s after the 1st. That place has a
    guard since (guard65b.py), and in a 6v6 (28 Dec) 64 bodies 5 s apart did not lead there once; with more than six bots 10 s keeps too many of them out."""
    return REBUILD_GAP or (5.0 if bots > 6 else 10.0)


def next_back(waiting):
    """Whose turn it is to get a body: of {bot: down since} whoever waits longest. (In the order of their numbers the last four of eleven never came back.)"""
    return min(waiting, key=lambda i: (waiting[i], i), default=None)

SUPER_SLOT = False   # 18:55: the 'new gun = super' test fired 14-34 times in 90 s (false), so slot 3 is not forced
KNOBS = {'LEAD': 0.12, 'AIM_SETTLE': 0.85, 'AIM_JITTER': 0.006, 'GATE_M': 0.35, 'RELOAD_AFTER': 2.5,
         'MELEE_M': 2.8, 'AIM_START': 1.0, 'ENGAGE_M': 10.0, 'SWITCH_AFTER': 3.0, 'HEAD_Z': 1.65, 'RUSH_M': 4.0}
KNOB_RANGE = {'LEAD': (0.0, 0.3), 'AIM_SETTLE': (0.6, 0.95), 'AIM_JITTER': (0.0, 0.02), 'GATE_M': (0.15, 0.8),
              'RELOAD_AFTER': (1.0, 5.0), 'MELEE_M': (1.5, 4.0), 'AIM_START': (0.3, 1.5), 'ENGAGE_M': (4.0, 20.0), 'SWITCH_AFTER': (1.5, 8.0),
              'HEAD_Z': (1.0, 1.95), 'RUSH_M': (0.0, 8.0)}   # aim height above the feet: the learner finds where hits kill fastest (crits)


class AimCal:
    """Self-calibrating aim (19:10). Every shot uses a pitch offset from a grid; the game's damage events say which shots
    hit; offsets that hit more get used more (per distance band), so the bots find their own aim error and fix it.
    Kept in brain-memory.json '_aim'."""
    GRID = [-0.06, -0.04, -0.02, -0.01, 0.0, 0.01, 0.02, 0.04, 0.06]   # 21:45: yaw fixed (0.45 -> 0.017 rad); the old
    # wide grid was learned while yaw was 26 deg off, and its +0.05..+0.30 offsets now aim ~1 m low: reset (_aim2)   # 19:20: +0.16 (lower) won close up: grid widened

    def __init__(self):
        self.m = {}

    def bind(self, memory):
        self.m = memory.setdefault('_aim2', {})

    def band(self, d):
        return 'near' if d < 10 else 'mid' if d < 25 else 'far'

    def stats(self, d):
        b = self.m.setdefault(self.band(d), {})
        return {o: b.setdefault(f'{o:+.3f}', [0, 0]) for o in self.GRID}

    def pick(self, d):
        st = self.stats(d)
        if random.random() < 0.25:
            return random.choice(self.GRID)
        return max(self.GRID, key=lambda o: (st[o][1] + 1) / (st[o][0] + 3) + random.uniform(0, 0.01))

    def shot(self, d, off):
        self.stats(d)[off][0] += 1

    def hit(self, d, off):
        self.stats(d)[off][1] += 1

    def best(self):
        out = {}
        for band, b in self.m.items():
            if b:
                k = max(b, key=lambda o: (b[o][1] + 1) / (b[o][0] + 3))
                out[band] = (k, b[k])
        return out


AIMCAL = AimCal()


class WeaponLearner:
    """which weapon slot does the most damage against each kind of enemy (elemental shields: the matching element
    should win). In the raid (273 changes of gun for 254 real shots): it learned per squad, and a raid has a hundred,
    so every fight began with a gun drawn by lot, the heavy among them, and another one three seconds later. Now per kind of
    body and range, by the damage a second of trigger does, the primary until another gun has shown that it does better.
    Kept in brain-memory.json '_weap2': kind:range -> slot -> [real shots, hits, damage, seconds of trigger]."""
    RANGES, PRIOR = (12.0, 28.0), {0: (45.0, 45.0, 35.0), 1: (60.0, 25.0, 12.0)}

    def __init__(self):
        self.m = {}

    def bind(self, memory):
        self.m = memory.setdefault('_weap2', {})

    def key(self, kind, dist):
        return f'{kind}:{sum(1 for r_ in self.RANGES if dist >= r_)}'

    def row(self, key, slot):
        return self.m.setdefault(key, {}).setdefault(str(slot), [0, 0, 0.0, 0.0])

    def dps(self, key, slot):
        r_, p_ = self.row(key, slot), self.PRIOR.get(slot, (0.0, 0.0, 0.0))[int(key[-1])]
        return (r_[2] + p_ * 6.0) / (r_[3] + 6.0)

    def pick(self, key, ammo=None):
        """The primary or the special; the heavy has rules of its own."""
        if (ammo or {}).get(1) == (0, 0):
            return 0
        if self.row(key, 1)[3] < 8.0 and random.random() < 0.06:
            return 1                             # (a gun nobody tried on these yet)
        return 1 if self.dps(key, 1) > 1.15 * self.dps(key, 0) else 0

    def fire(self, key, slot, shots, secs):
        r_ = self.row(key, slot); r_[0] += shots; r_[3] += secs

    def hit(self, key, slot, dmg):
        if key:
            r_ = self.row(key, slot); r_[1] += 1; r_[2] += float(dmg)

    def table(self):
        return {t: {s_: (v[0], v[1], round(v[2] / max(1.0, v[3]))) for s_, v in d.items() if v[3] >= 3.0} for t, d in self.m.items()
                if any(v[3] >= 3.0 for v in d.values())}


class AimHeight:
    """how high on each kind of enemy the bots aim, learned from the damage their shots do there (a Vex takes
    twice as much where its core is, and the body part the lock-on follows sits somewhere else on every kind). Each height
    gets a few shots, then the best one is used and the others now and then. brain-memory.json '_aimz': kind -> height -> [shots, damage]."""
    UPS = (0.25, 0.0, -0.3, -0.6, 0.55)

    def __init__(self):
        self.m = {}

    def bind(self, memory):
        self.m = memory.setdefault('_aimz', {})

    def row(self, kind, up):
        return self.m.setdefault(str(kind), {}).setdefault(str(up), [0, 0.0])

    def pick(self, kind):
        few = min(self.UPS, key=lambda u: (min(self.row(kind, u)[0], 14), self.UPS.index(u)))
        if self.row(kind, few)[0] < 14:
            return few
        if random.random() < 0.08:
            return random.choice(self.UPS)
        return max(self.UPS, key=lambda u: self.row(kind, u)[1] / self.row(kind, u)[0])

    def shot(self, kind, up, n):
        r_ = self.row(kind, up); r_[0] += n
        if r_[0] > 400:                          # (what was learned long ago counts less and less)
            r_[0] *= 0.5; r_[1] *= 0.5

    def hit(self, kind, up, dmg):
        self.row(kind, up)[1] += float(dmg)

    def table(self):
        return {k: {u: (round(v[0]), round(v[1] / max(1, v[0]), 1)) for u, v in d.items()} for k, d in self.m.items()}


def part_frame(p, pa):
    """(place, axes) of a body part: its axes are the three unit vectors before its place, or the four numbers of a turn, whichever the
    memory there really holds; axes None: neither."""
    f = struct.unpack('<15f', p.read(pa - 0x30, 0x3C))
    dot = lambda a, b: a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
    rows = (f[0:3], f[4:7], f[8:11])
    if all(abs(dot(r_, r_) - 1.0) < 0.02 for r_ in rows) and all(abs(dot(rows[a_], rows[b_])) < 0.03 for a_, b_ in ((0, 1), (0, 2), (1, 2))):
        return f[12:15], rows
    x, y, z, w = f[8:12]
    if abs(x * x + y * y + z * z + w * w - 1.0) < 0.01:
        return f[12:15], ((1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)),
                          (2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)),
                          (2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)))
    return f[12:15], None


def part_low(game, e_, place):
    """Is the body part the lock-on follows at the enemy's feet (its body's own place), and not in its trunk?"""
    if e_.get('th') is None:
        return False
    try:
        import goto as _gt
        z = struct.unpack('<f', game.p.read(game.p.u(game.base + _gt.TRANSFORM_BASE, 'Q') + (e_['th'] & 0x1FFF)
                                            * game.p.u(game.base + _gt.TRANSFORM_STRIDE, 'I') + 0xE8, 4))[0]
    except (OSError, struct.error):
        return False
    return abs(place[2] - z) < 0.45


def name_of(e_):
    """The squad an enemy belongs to, by the name it has in the game's content ('' when that is not known)."""
    if RAID is not None:
        try:
            return RAID.name_of(e_) or ''
        except Exception:  # noqa: BLE001
            return ''
    return _ROWNAME.get(e_.get('type'), '') or ''


def enemy_frame(game, e_):
    """(place of the body part the lock-on follows, axes): the part's own, else those of the enemy's transform (which way it faces), else None."""
    place, axes = part_frame(game.p, e_['pa'])
    if axes is None and e_.get('th') is not None:
        import goto as _gt
        axes = part_frame(game.p, game.p.u(game.base + _gt.TRANSFORM_BASE, 'Q') + (e_['th'] & 0x1FFF)
                          * game.p.u(game.base + _gt.TRANSFORM_STRIDE, 'I') + 0xE0)[1]
    return place, axes


class WeakSpot:
    """Where every kind of enemy has its weak spot.
    The game says of each hit where it landed and whether it was a critical one, yours as well. Kept is where the critical ones landed as seen
    from the body part the lock-on follows: in the part's own axes when it has any (then it holds however the enemy stands and leans), and how
    high above it. Until a kind has shown its spot its heights are tried one after another, a few shots each; one that shows none is shot where
    most of the shots hit. brain-memory.json '_weak2': kind -> {'c': [[along, across, up or None.., height]], 'n': direct hits, 'k': critical
    ones, 'last': the last forty as 1/0, 'tried': {height: [shots, hits]}}.
    A critical hit is one with HIT_CRIT in the word at +0x54. (The word at +0x48 is over 1.5 in every hit and was once taken for it: what was learned
    with it, '_weak', is thrown away.)"""
    # m over the part, tried in this order: over a part at the enemy's feet, over one in its trunk; NAMED: what is tried first for squads with such a
    # word in their name. Open values, only where the search begins: the critical hits of each kind move its spot to where they land.
    FEET = (1.55, 1.75, 1.3, 2.2, 1.95, 1.0, 0.7)
    TRUNK = (0.83, 0.6, 0.35, 1.05, 0.1, -0.2)
    NAMED = (('thrall', 1.5), ('exploder', 1.45), ('aco', 1.73), ('knight', 2.15), ('wizard', 2.15))

    def __init__(self):
        self.m, self.cache = {}, {}

    def bind(self, memory):
        memory.pop('_weak', None)
        self.m, self.cache = memory.setdefault('_weak2', {}), {}

    def row(self, kind):
        return self.m.setdefault(str(kind), {'c': [], 'n': 0, 'k': 0, 'last': [], 'tried': {}})

    @staticmethod
    def med(v):
        v = sorted(v)
        return v[len(v) // 2] if len(v) % 2 else (v[len(v) // 2 - 1] + v[len(v) // 2]) / 2

    def spot(self, kind):
        """('own', along, across, up) in the part's axes or ('up', height); None: not known yet (three critical hits show it)."""
        c = self.row(kind)['c']
        if len(c) < 3:
            return None
        got = self.cache.get(kind)
        if got is None or got[0] != len(c) or got[1] != c[-1]:
            out = ('up', self.med([q[3] for q in c]))
            own = [q for q in c if q[0] is not None]
            if len(own) >= 5 and len(own) >= 0.7 * len(c):
                mid = [self.med([q[k] for q in own]) for k in range(3)]
                far = lambda vals, m: self.med([abs(v - m) for v in vals])
                # (its own axes only where the hits agree in them: a frame that is none would scatter them)
                if max(far([q[k] for q in own], mid[k]) for k in range(3)) < 0.22 and math.dist(mid, (0.0, 0.0, 0.0)) < 2.6:
                    out = ('own', *mid)
            got = self.cache[kind] = (len(c), c[-1], out)
        return got[2]

    def ladder(self, low, name=''):
        ups = self.FEET if low else self.TRUNK
        first = next((up for key, up in self.NAMED if key in name), None) if low else None
        # (whose height is known is never tried higher than that: the shots went over the heads)
        return ups if first is None else (first, *[u for u in ups if abs(u - first) > 0.06 and u < first + 0.06])

    def next_up(self, kind, low=False, name=''):
        """The height to shoot at while the spot is not known: the usual ones first, then the one where most shots hit."""
        r_ = self.row(kind)
        if r_['c']:
            return round(self.med([q[3] for q in r_['c']]), 2)             # (one or two critical ones: there again)
        t = r_['tried']
        for up in self.ladder(low, name):
            shots, hits = t.get(str(up), (0, 0))
            if hits < 3 and shots < 6:
                return up
        good = [(h / max(1, n), float(u)) for u, (n, h) in t.items() if n >= 3]
        return max(good)[1] if good and random.random() < 0.7 else round(random.uniform(0.6, 2.4) if low else random.uniform(-0.6, 1.3), 2)

    def at(self, kind, axes):
        """(up, x, y) from the part's place to the weak spot, None when it is not known."""
        s_ = self.spot(kind)
        if s_ is None:
            return None
        if s_[0] == 'own':
            if axes is None:
                return self.med([q[3] for q in self.row(kind)['c']]), 0.0, 0.0
            o = [sum(s_[1 + a_] * axes[a_][k_] for a_ in range(3)) for k_ in range(3)]
            return o[2], o[0], o[1]
        return s_[1], 0.0, 0.0

    def shot(self, kind, up, n):
        t = self.row(kind)['tried']
        if str(up) in t or up in self.FEET or up in self.TRUNK or any(up == u for _, u in self.NAMED):
            t.setdefault(str(up), [0, 0])[0] += n

    def hit(self, kind, place, axes, at, crit, tried=None):
        """A bullet's hit (no splinters, no fists)."""
        r_ = self.row(kind)
        r_['n'] += 1; r_['k'] += int(crit)
        r_['last'].append(int(crit)); del r_['last'][:-40]
        if tried is not None and str(tried) in r_['tried']:
            r_['tried'][str(tried)][1] += 1
        d = [at[k_] - place[k_] for k_ in range(3)]
        if crit and math.dist(d, (0.0, 0.0, 0.0)) < 3.5:
            own = [round(sum(d[k_] * axes[a_][k_] for k_ in range(3)), 3) for a_ in range(3)] if axes else [None] * 3
            r_['c'].append([*own, round(d[2], 3)]); del r_['c'][:-40]

    def table(self):
        return {k: (self.spot(k) and tuple(v if isinstance(v, str) else round(v, 2) for v in self.spot(k)),
                    f"{r_['k']}/{r_['n']}, last {sum(r_['last'])}/{len(r_['last'])}") for k, r_ in self.m.items() if r_['n']}


class EyeCheck:
    """Where a bot's shots really come from, from its own hits: the place of a hit and the way the bullet flew give its line, and where
    that passes over the bot, which stood still, is the height it was fired from. Says when that is not the height the lock-on reckons with, and
    puts it right (GOD_EYE)."""
    def __init__(self):
        self.h, self.said = [], None

    def hit(self, me, was, at, way):
        """me, was: the shooter's feet now and a moment ago."""
        if me is None or was is None or math.dist(me[:3], was[:3]) > 0.1:
            return
        n = math.sqrt(sum(v * v for v in way))
        if not 0.9 < n < 1.1:
            return
        r = [at[k] - me[k] for k in range(3)]
        m = (r[0] * way[0] + r[1] * way[1]) / max(1e-6, way[0] * way[0] + way[1] * way[1])
        side = math.hypot(r[0] - m * way[0], r[1] - m * way[1])
        up = r[2] - m * way[2]
        if m > 2.0 and side < 0.3 and 0.8 < up < 2.2:
            self.h.append(up); del self.h[:-60]
            if len(self.h) >= 15 and len(self.h) % 5 == 0:
                mid = WeakSpot.med(self.h)
                off = WeakSpot.med([abs(v - mid) for v in self.h])
                if off < 0.08 and abs(mid - GOD_EYE[0]) > 0.04:
                    SAY(f'brains: their shots leave from {mid:.2f} m over the feet ({len(self.h)} hits), not {GOD_EYE[0]:.2f}: the lock-on reckons with that now')
                    GOD_EYE[0] = mid


HIT_CRIT, HIT_DIRECT = 0x800, 0x4000     # in the words at +0x54 and +0x6C of a hit: a critical one; the shot itself, not what flew off it
EYES = EyeCheck()
BURST_M = float(os.environ.get('CB_BURST_M', '6.5'))      # m its blast reaches (what it did to them, 125 beside it, some 50 at the edge)
BURSTS = set()           # the bodies (what an enemy was made from) that blow up when they fall: nobody shoots one that is upon him
WEAK = WeakSpot()
AIMZ = AimHeight()
WEAP = WeaponLearner()


class FloorNav:
    """21:55: routes over the floor cells everyone has walked (spawn map, 2 m cells): A* between cells that touch
    (8 neighbours) with a height step under 1.3 m. Used when there is no clear target: walk to the nearest
    opponent instead of wandering. Until the game's own nav mesh can be decoded (every Crucible map ships one).
    16 Dec 01:15 (your B16 note: one height per 2 m cell; stacked floors looked like 4.5 m steps): cells are 3D now,
    key (gx, gy, band) - band = round(z / 3) of the first point seen there, and a point joins an existing cell of its
    column if within 2 m of its height - so a balcony over a corridor is two cells. Old 2D data loads as one band."""
    BAND = 3.0

    def __init__(self, floor, key='default'):
        self.c, self.col = {}, {}
        for (gx, gy), v in floor.items():
            if v[3] >= 2:
                self._add((int(gx), int(gy), int(round(v[2] / self.BAND))), v[:3])
        # the floor grows
        # DURING the match from everyone's movement - yours included, the best teacher - and a step from one cell to the
        # next is trusted only once somebody has actually walked it (links). Cells where bots keep getting stuck cost
        # more. Kept per map in floorlinks.json, so each match on a map starts from what the last one learned.
        self.key, self.links, self.bad, self.last, self.you = key, {}, {}, {}, set()
        self.dropped_climbs = 0
        self.climbs = set()      # 16 Dec 07:35 (your B16/B1 notes): up-steps over 1.3 m somebody really climbed
        self.climb_by = {}       # 16 Dec 10:45 (B17): (a, b) -> {'you': n, 'bot': n, 'dz': highest gain seen}
        self.moving_cols, self.moving = [], set()   # 16 Dec 11:05 (B16a): raypulse.py's moving columns -> cells
        self.path_file = os.path.join(HERE, 'floorlinks.json')
        try:
            d_ = json.load(open(self.path_file)).get(key, {})
            old_ = {}
            for k_, v_ in d_.get('cells', {}).items():
                parts_ = list(map(int, k_.split(',')))
                if v_[2] < -100:
                    continue                     # 16 Dec: dropped bodies learned as floor before the 00:55 fix
                k3_ = tuple(parts_) if len(parts_) == 3 else (parts_[0], parts_[1], int(round(v_[2] / self.BAND)))
                if k3_ not in self.c:
                    self._add(k3_, v_)
                if len(parts_) == 2:
                    old_[(parts_[0], parts_[1])] = k3_
            def k3(x_):
                x_ = tuple(x_)
                return x_ if len(x_) == 3 else old_.get(x_, self._key((x_[0] * 2 + 1, x_[1] * 2 + 1)))
            for a_, b_ in d_.get('links', []):
                a3_, b3_ = k3(a_), k3(b_)
                if a3_ in self.c and b3_ in self.c:
                    self.links.setdefault(a3_, set()).add(b3_)
            self.you = {k3(k_) for k_ in d_.get('you', [])} - {None}
            self.climbs = {(k3(a_), k3(b_)) for a_, b_ in d_.get('climbs', [])}
            for a_, b_, w_ in d_.get('climb_by', []):
                self.climb_by[(k3(a_), k3(b_))] = dict(w_)
            # 16 Dec 07:35 (your notes: 'a drop teaches a climb' - a 1.8 m descent stored the reverse 1.8 m climb as walked):
            # old links up more than DJ_REACH (never routable anyway) that nobody was seen climbing are dropped. Unconfirmed
            # old climbs of 1.3 m..DJ_REACH are kept: dropping them too made Well/Tomb traps 24->68 / 75->143 (offline)
            self.dropped_climbs = 0
            for a_ in list(self.links):
                for b_ in list(self.links[a_]):
                    if self.c[b_][2] - self.c[a_][2] > DJ_REACH and (a_, b_) not in self.climbs:
                        self.links[a_].discard(b_); self.dropped_climbs += 1
            # 16 Dec 11:05 (B16a): floor that moves (raypulse.py key=...: surfaces that come and go over a column) is
            # not routed onto - a cell learned on a passing platform is often not there when a bot arrives
            self.moving_cols = d_.get('moving_cols', [])
            mc_ = {}
            for x_, y_, z0_, z1_ in self.moving_cols:
                mc_.setdefault((int(x_ // 2), int(y_ // 2)), []).append((z0_, z1_))
            for k_, v_ in self.c.items():
                for z0_, z1_ in mc_.get((k_[0], k_[1]), ()):
                    if z0_ - 0.6 <= v_[2] <= z1_ + 0.6:
                        self.moving.add(k_); break
            for k_, n_ in d_.get('bad', {}).items():
                k3_ = k3(list(map(int, k_.split(','))))
                if k3_ is not None:
                    self.bad[k3_] = self.bad.get(k3_, 0) + n_
        except (OSError, ValueError):
            pass

    def _add(self, k, v):
        self.c[k] = v
        self.col.setdefault((k[0], k[1]), set()).add(k)

    def _key(self, xyz):
        """The cell a point belongs to: an existing cell of its 2 m column within 2 m of its height, else a new key.
        A 2D point (no height) takes the lowest cell of its column."""
        gx, gy = int(xyz[0] // 2), int(xyz[1] // 2)
        cands = self.col.get((gx, gy), ())
        if len(xyz) < 3:
            return min(cands, key=lambda k: self.c[k][2]) if cands else (gx, gy, 0)
        best = min(cands, key=lambda k: abs(self.c[k][2] - xyz[2]), default=None)
        if best is not None and abs(self.c[best][2] - xyz[2]) < 2.0:
            return best
        b0 = int(round(xyz[2] / self.BAND))
        # 16 Dec 01:25: the first version stepped up or down by the taken band's height and could flip between two
        # bands forever (the 11-bot Well round hung at 01:13); search outward for a free band instead
        for d in (0, 1, -1, 2, -2, 3, -3, 4, -4):
            if (gx, gy, b0 + d) not in self.c:
                return (gx, gy, b0 + d)
        return (gx, gy, b0 + 100 + len(cands))

    def observe(self, now, poses, how=None):
        """Every player's move from one 2 m cell to a neighbouring one, on the ground, is a walkable link."""
        for j, xyz in poses.items():
            if xyz is None:
                continue
            k = self.cell(xyz)
            if j == 0 and k in self.c and abs(self.c[k][2] - xyz[2]) < 0.6:
                self.you.add(k)                  # 16 Dec 02:25: floor YOU stood on - never under the map
            prev = self.last.get(j)
            self.last[j] = (now, k, xyz)
            if not prev or now - prev[0] > 1.0:
                continue
            pk = prev[1]
            if (pk[0], pk[1]) == (k[0], k[1]) or max(abs(pk[0] - k[0]), abs(pk[1] - k[1])) > 1:
                continue                         # same column, or a jump of 2+ cells (respawn, teleport): not a step
            # 16 Dec 00:55 (City Defense cell (4,17) at z -250.9: a corpse / kill-plane drop recorded as floor): never
            # learn a step from or to a body falling under the map, or a 'step' of more than 6 m
            if xyz[2] < -100 or prev[2][2] < -100 or abs(xyz[2] - prev[2][2]) > 6.0:
                continue
            # 01:15: a NEW cell only from a point that is not rising or falling fast (mid-jump points made floor in the air)
            vz_ = (xyz[2] - prev[2][2]) / max(now - prev[0], 1e-3)
            if (k not in self.c or pk not in self.c) and abs(vz_) > 1.5:
                continue
            if k not in self.c:
                self._add(k, [round(xyz[0], 2), round(xyz[1], 2), round(xyz[2], 2)])
            if pk not in self.c:
                self._add(pk, [round(v, 2) for v in prev[2]])
            self.links.setdefault(pk, set()).add(k)
            if self.c[k][2] - self.c[pk][2] > 1.3:
                self.climbs.add((pk, k))         # 16 Dec 07:35: a real climb (jump / double jump) - kept on reload
                w_ = self.climb_by.setdefault((pk, k), {'you': 0, 'bot': 0, 'dz': 0.0})
                w_['you' if j == 0 else 'bot'] += 1
                w_['dz'] = max(w_['dz'], round(xyz[2] - prev[2][2], 2))
                if j != 0 and how:
                    h_ = 'how_' + how.get(j, 'unknown')      # B17 step 2: walk / jump / double, as the bot did it
                    w_[h_] = w_.get(h_, 0) + 1
            # 16 Dec 07:35 (your notes): the way back is inferred only for a small height change; a drop (signed dz < 1
            # accepted every descent) no longer teaches the climb back up
            if abs(xyz[2] - prev[2][2]) < 0.6:
                self.links.setdefault(k, set()).add(pk)

    def stuck(self, xy):
        k = self.cell(xy)
        self.bad[k] = self.bad.get(k, 0) + 1

    def save(self):
        try:
            allm = json.load(open(self.path_file)) if os.path.exists(self.path_file) else {}
        except (OSError, ValueError):
            allm = {}
        allm[self.key] = {'cells': {','.join(map(str, k)): v for k, v in self.c.items()},
                          'links': [[list(a), list(b)] for a, bs in self.links.items() for b in bs],
                          'bad': {','.join(map(str, k)): n for k, n in self.bad.items()}, 'cells3d': 1,
                          'you': [list(k) for k in self.you],
                          'climbs': [[list(a), list(b)] for a, b in self.climbs if a in self.c and b in self.c],
                          'climb_by': [[list(a), list(b), w] for (a, b), w in self.climb_by.items() if a in self.c and b in self.c],
                          'moving_cols': (allm.get(self.key) or {}).get('moving_cols', self.moving_cols)}
        tmp = self.path_file + '.tmp'
        with open(tmp, 'w') as f:
            json.dump(allm, f)
        os.replace(tmp, self.path_file)

    def cell(self, xyz):
        return self._key(xyz)

    def near(self, xyz, r=3):
        k = self.cell(xyz)
        if k in self.c:
            return k
        best = None
        z_ = xyz[2] if len(xyz) > 2 else None
        for dx in range(-r, r + 1):
            for dy in range(-r, r + 1):
                for kk in self.col.get((k[0] + dx, k[1] + dy), ()):
                    sc_ = abs(dx) + abs(dy) + (abs(self.c[kk][2] - z_) / 1.5 if z_ is not None else 0.0)
                    if best is None or sc_ < best[0]:
                        best = (sc_, kk)
        return best[1] if best else None

    def steps(self, cur):
        """The moves path() may take from a cell: (neighbour, dx, dy, walked). Height step under 1.3 m; up a step over
        0.6 m only where somebody has walked it (17:50)."""
        z = self.c[cur][2]
        out = []
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
              for nb in (self.col.get((cur[0] + dx, cur[1] + dy), ()) if (dx or dy) else ()):
                if nb in self.moving:
                    continue                  # 11:05 B16a: moving floor
                walked_ = nb in self.links.get(cur, ())
                dz_ = self.c[nb][2] - z
                # 15 Dec 23:15: a step somebody has really made is usable up to a (faked) double jump's reach
                # (2.59 m measured) going up and any height going down; an unwalked one only under 1.3 m as before
                if abs(dz_) > 1.3 and not (walked_ and (dz_ < 0 or dz_ <= DJ_REACH)):
                    continue
                # 16 Dec 10:45 (B17): CB_NAV_BOTCLIMBS=1 - a climb over 1.3 m that only YOU have made (maybe with a
                # glide / blink / lift bots don't use) is not offered to bots. Off by default until measured.
                if NAV_BOTCLIMBS and dz_ > 1.3 and (self.climb_by.get((cur, nb)) or {}).get('bot', 0) == 0 \
                        and (self.climb_by.get((cur, nb)) or {}).get('you', 0) > 0:
                    continue
                if not walked_ and self.links and self.c[nb][2] - z > 0.6:
                    continue
                out.append((nb, dx, dy, walked_))
        return out

    def traps(self):
        """15 Dec (your STATUS notes: 112 cells inside The Anomaly's danger area have no way out - every exit is 2.9-7.8 m
        up - and hold 529 of 2,349 stuck counts): cells outside the map's main strongly connected area, i.e. places a
        bot can route into but never route back out of. path() does not enter them. Recomputed every 30 s (the
        links grow during a match)."""
        now_ = time.time()
        if not hasattr(self, '_traps'):
            self._traps, self._traps_t, self._traps_busy = self._find_traps(), now_, False
        elif self._traps_t < now_ - 30 and not self._traps_busy:
            # recomputing takes ~0.25 s: in a thread, so the bots' loop is not held up (the GIL is shared in slices)
            import threading
            self._traps_busy, self._traps_t = True, now_
            def _bg(self=self):
                try:
                    self._traps = self._find_traps()
                finally:
                    self._traps_busy = False
            threading.Thread(target=_bg, daemon=True).start()
        return self._traps

    def _find_traps(self):
        nodes = list(self.c)
        fwd = {n: [s[0] for s in self.steps(n)] for n in nodes}
        rev = {n: [] for n in nodes}
        for n, bs in fwd.items():
            for b in bs:
                rev[b].append(n)
        order, seen = [], set()
        for s0 in nodes:                         # Kosaraju, iterative
            if s0 in seen:
                continue
            seen.add(s0); st = [(s0, iter(fwd[s0]))]
            while st:
                n, it = st[-1]
                nxt = next((b for b in it if b not in seen), None)
                if nxt is None:
                    order.append(n); st.pop()
                else:
                    seen.add(nxt); st.append((nxt, iter(fwd[nxt])))
        comp, best = {}, None
        for s0 in reversed(order):
            if s0 in comp:
                continue
            members, st = [s0], [s0]; comp[s0] = s0
            while st:
                n = st.pop()
                for b in rev[n]:
                    if b not in comp:
                        comp[b] = s0; members.append(b); st.append(b)
            if best is None or len(members) > len(best):
                best = members
        main_ = set(best or ())
        if len(main_) <= 0.3 * max(len(nodes), 1):
            return set()
        # 16 Dec 00:40 (City Defense: a bot dropped 10 s after spawning on a perch you can only jump DOWN from): a trap
        # is a cell that cannot reach the main area at all; cells that can (spawn perches, ledges to drop from) are fine
        ok_, st_ = set(main_), list(main_)
        while st_:
            n = st_.pop()
            for a_ in rev[n]:
                if a_ not in ok_:
                    ok_.add(a_); st_.append(a_)
        return set(nodes) - ok_

    def path(self, a, b, limit=4000):
        import heapq
        s0, g0 = self.near(a), self.near(b)
        if not s0 or not g0:
            return None
        openq, came, cost = [(0, s0)], {s0: None}, {s0: 0.0}
        n = 0
        while openq and n < limit:
            _, cur = heapq.heappop(openq); n += 1
            if cur == g0:
                out = []
                while cur:
                    out.append(self.c[cur]); cur = came[cur]
                return out[::-1]
            traps_ = self.traps()
            for nb, dx, dy, walked_ in self.steps(cur):
                    if nb in traps_ and nb != g0 and cur not in traps_:
                        continue                 # 15 Dec: never route INTO a cell there is no way back out of
                    nc = cost[cur] + (1.414 if dx and dy else 1.0) * (1.0 if walked_ or not self.links else 3.0) \
                        + 3.0 * min(self.bad.get(nb, 0), 20)    # 16 Dec 00:45: was 2 x min(bad, 5) - a cell with 86 stuck events cost only 10 m extra
                    if nc < cost.get(nb, 1e9):
                        cost[nb] = nc; came[nb] = cur
                        heapq.heappush(openq, (nc + math.dist(nb, g0), nb))
        return None


    def near_spot(self, at, rmin=3.0, rmax=8.0, avoid=(), avoid_r=10.0):
        """16 Dec 07:00 (B7; your 15 Dec notes: 308 of 346 'revived by bot' rebuilds said 'at None' because only GameNav
        had near_spot, so a revive fell back to a normal spawn): a walked floor cell rmin..rmax m from `at` on the same
        floor (|dz| < 1.5), valid as a spawn (SPAWN_OK: walked, not a trap, not a stuck hotspot), no enemy within
        avoid_r, with a walked route back to `at` and no long detour. None if there is none."""
        ax, ay, az = at[:3]
        ok_ = SPAWN_OK[0]
        traps_ = self.traps()
        cand = []
        for k_, c_ in self.c.items():
            d_ = math.hypot(c_[0] - ax, c_[1] - ay)
            if rmin <= d_ <= rmax and abs(c_[2] - az) < 1.5 and k_ not in traps_ and k_ not in getattr(self, 'moving', ()) and self.bad.get(k_, 0) < 20 \
                    and (ok_ is None or ok_(tuple(c_[:3]))) and all(math.dist(c_[:3], e_[:3]) > avoid_r for e_ in avoid):
                cand.append((d_, tuple(c_[:3])))
        cand.sort(key=lambda x_: x_[0])
        for d_, c_ in cand[:12]:
            if d_ < 0.5:
                return (c_[0], c_[1], c_[2] + 0.3)
            r_ = self.path(c_, at, limit=1500)
            if r_ and sum(math.dist(r_[k][:3], r_[k + 1][:3]) for k in range(len(r_) - 1)) < 2.0 * d_ + 4.0:
                return (c_[0], c_[1], c_[2] + 0.3)
        return None


NAV_CACHE = {}          # path -> GameNav already built in this process (brainsrun's route fill)


class GameNav:
    """03:00: the game's OWN nav mesh (decoded from your packages with the project's d1-oracle running the client's
    Oodle decoder; d1-navmesh decode_tag; navmesh-<map>.json). Routes with the project's planner (navmesh.py:
    A* over polygons + funnel), same interface as FloorNav."""
    def __init__(self, path):
        import navmesh as _nm
        d = json.load(open(path))
        tiles = d['tiles'] if 'tiles' in d else [d]          # one tag (a Crucible map) or several world tiles (a strike)
        self.nm = _nm.NavMesh([_nm.Tile(t_.get('tag', 'map'), [tuple(v) for v in t_['layers'][0]['verts']],
                                        [tuple(q) for q in t_['layers'][0]['polys']], self.steps_down(t_['layers'][0])) for t_ in tiles if t_.get('layers')],
                              **({'bridge': d['bridge']} if 'bridge' in d else {}))       # (the raid's: 0, its gaps are drops)
        self.NoRoute, self.CELL = _nm.NoRoute, _nm.CELL
        self.let_down_done = set()
        for a_, b_, *_ in d.get('leaps') or ():              # (where a Guardian gets up, or down, in one leap)
            self.leap_link(a_, b_)
        for line_, z0_, z1_ in d.get('closed') or ():
            self.shut(line_, z0_, z1_)
        self.areas = {}                                      # piece of floor -> square metres
        self.c = self.nm.polys
        # a map made from your packages (tools/nav_from_packages.py) has every room of the place already; no
        # scan of the running game is needed where it has no floor (the raid's jumps)
        self.complete = bool(d.get('complete'))
        NAV_CACHE[os.path.normcase(os.path.abspath(path))] = self
        # 10 m cells holding a polygon centre, with their heights - is a point on this mesh at all?
        self.cells = {}
        for c_ in self.nm.cent:
            self.cells.setdefault((int(c_[0] // 10), int(c_[1] // 10)), []).append(c_[2])

    def shut(self, line, z0, z1):
        """A doorway the map leads through may be shut in the game (the places' "closed" lines): nothing leads
        across this line any more: no floor, no step over a gap, no leap."""
        nm_, legs = self.nm, list(zip(line, line[1:]))
        side = lambda p, a, b: (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])

        def over(p, q):
            return z0 <= (p[2] + q[2]) / 2 <= z1 and any(side(p, a, b) * side(q, a, b) < 0 and side(a, p, q) * side(b, p, q) < 0 for a, b in legs)
        x0, x1 = min(p[0] for p in line) - 12.0, max(p[0] for p in line) + 12.0
        y0, y1 = min(p[1] for p in line) - 12.0, max(p[1] for p in line) + 12.0
        for i, c in enumerate(nm_.cent):
            if not (x0 < c[0] < x1 and y0 < c[1] < y1):
                continue
            keep = []
            for j, a, b in nm_.adj[i]:
                m = tuple((a[k] + b[k]) / 2 for k in range(3))
                if not over(c, m) and not over(m, nm_.cent[j]) and not over(c, nm_.cent[j]):
                    keep.append((j, a, b))
            nm_.adj[i] = keep
            nm_.jump[i] = [l for l in nm_.jump[i] if not over(l[1], l[2])]
        nm_.islands = nm_._islands()
        nm_.links_changed()

    def covered(self, at, dz=8.0):
        cx_, cy_ = int(at[0] // 10), int(at[1] // 10)
        return any(abs(z_ - at[2]) < dz for dx_ in (-1, 0, 1) for dy_ in (-1, 0, 1)
                   for z_ in self.cells.get((cx_ + dx_, cy_ + dy_), ()))

    def leap_link(self, a, b):
        nm_ = self.nm
        f_ = [next(iter(nm_.locate_all(q_[0], q_[1], q_[2], 2.5, 1)), None) for q_ in (a, b)]
        if None in f_ or f_[0][0] == f_[1][0]:
            SAY(f'brains: no floor for the leap {a} -> {b}')
            return
        nm_.jump[f_[0][0]].append((f_[1][0], tuple(a), tuple(b), 'link'))
        nm_.links_changed()
        self.leaps = getattr(self, 'leaps', []) + [(tuple(a), tuple(b))]

    @staticmethod
    def steps_down(layer):
        """The map's own links (where the game lets its enemies jump) that a bot can walk off: not up, at most 5 m across."""
        mid_ = lambda e_: [(e_[0][k_] + e_[1][k_]) / 2 for k_ in range(3)]
        return [l_ for l_ in layer.get('links') or () if math.dist(mid_(l_['a'])[:2], mid_(l_['b'])[:2]) <= 5.0
                and mid_(l_['b'])[2] <= mid_(l_['a'])[2] + 0.5]

    def let_down(self, at, reach=3.0, deepest=9.0, small=1500.0):
        """(offline: a bot put on the ledge of the Templar's fifth ring stood there for the rest of the fight, against
        its edge): the walking map has ledges that Vex only teleport to, with no way off. From such a piece of floor a bot may
        step off the edge where there is floor at most `reach` m out and `deepest` m below (ours). Worked out once per piece, when
        somebody stands on it and has no way; True if that gave a new way."""
        nm_, new_ = self.nm, False
        here_ = nm_.locate_all(at[0], at[1], at[2], 2.0, 1)
        todo_ = [nm_.islands[here_[0][0]]] if here_ else []
        if todo_ and self._area(todo_[0]) > small:          # (from a whole room: all the pieces it has steps down to cost 1.6 s at once)
            return False
        for _ in range(6):                                 # (it may take more than one step down)
            next_ = set()
            for isl_ in todo_:
                if isl_ not in self.let_down_done:
                    self.let_down_done.add(isl_)
                    new_ = self._edges_down(isl_, reach, deepest, small) or new_
                for i_, k_ in enumerate(nm_.islands):
                    if k_ == isl_:
                        next_.update(nm_.islands[j_[0]] for j_ in nm_.jump[i_])
            todo_ = [k_ for k_ in next_ if k_ not in self.let_down_done]
            if not todo_:
                break
        return new_

    def _area(self, isl):
        """Square metres of a piece of floor."""
        if isl not in self.areas:
            nm_ = self.nm
            self.areas[isl] = sum(abs(sum(p_[k_][0] * p_[(k_ + 1) % len(p_)][1] - p_[(k_ + 1) % len(p_)][0] * p_[k_][1] for k_ in range(len(p_)))) / 2
                                  for p_ in (nm_.polys[i_] for i_, k_ in enumerate(nm_.islands) if k_ == isl))
        return self.areas[isl]

    def _edges_down(self, isl, reach, deepest, small):
        nm_ = self.nm
        if self._area(isl) > small:
            return False                                   # (a whole room: it has its ways)
        def floors_(x_, y_):
            return [(nm_.poly_z(nm_.polys[i_], x_, y_), i_) for i_ in nm_._grid.get((int(x_ // self.CELL), int(y_ // self.CELL)), ())
                    if nm_._inside(nm_.polys[i_], x_, y_)]
        best_, pts_ = {}, nm_._edge_points                 # (both ends of every edge only one polygon has, in pairs)
        for e_ in range(0, len(pts_) - 1, 2):
            (i_, a_), (_, b_) = pts_[e_], pts_[e_ + 1]
            len_ = math.dist(a_[:2], b_[:2])
            if nm_.islands[i_] != isl or len_ < 0.05:
                continue
            nx_, ny_ = (b_[1] - a_[1]) / len_, (a_[0] - b_[0]) / len_          # away from the polygon
            if (nm_.cent[i_][0] - a_[0]) * nx_ + (nm_.cent[i_][1] - a_[1]) * ny_ > 0:
                nx_, ny_ = -nx_, -ny_
            n_ = max(1, int(len_))
            for k_ in range(n_):
                p_ = [a_[c_] + (b_[c_] - a_[c_]) * (k_ + 0.5) / n_ for c_ in range(3)]
                for r_ in range(2, int(reach * 5) + 1):
                    x_, y_ = p_[0] + nx_ * r_ / 5.0, p_[1] + ny_ * r_ / 5.0
                    f_ = floors_(x_, y_)
                    if any(abs(z_ - p_[2]) < 1.0 for z_, _ in f_):
                        break                              # the floor goes on: no edge
                    low_ = [(p_[2] - z_, j_, z_) for z_, j_ in f_ if 1.0 <= p_[2] - z_ <= deepest]
                    if low_:
                        dz_, j_, z_ = min(low_)
                        key_ = (nm_.islands[j_], int(p_[0] // 4), int(p_[1] // 4))
                        if key_ not in best_ or dz_ + r_ / 5.0 < best_[key_][0]:
                            best_[key_] = (dz_ + r_ / 5.0, i_, j_, (p_[0] - nx_ * 0.1, p_[1] - ny_ * 0.1, p_[2]), (x_, y_, z_))
                        break
        for _, i_, j_, from_, to_ in best_.values():
            nm_.jump[i_].append((j_, from_, to_, 'link'))
        nm_.links_changed()
        return bool(best_)

    def path(self, a, b, limit=None):
        # the no-go circles in force (the laser mesh) are blockers for the planner (navmesh BLOCKER_COST)
        av_ = [(hx_, hy_, r_ + HAZARD_PAD + 0.5) for hx_, hy_, r_ in hazard_active()]
        for _ in range(2):
            try:
                return self.straightened([list(q) for q in self.nm.route(tuple(a[:3]), tuple(b[:3]), avoid=av_).points])
            except self.NoRoute:
                try:
                    if not self.let_down(a):
                        return None
                except (TypeError, ValueError, IndexError):
                    return None
        return None

    def straightened(self, pts):
        """The way goes through the middles of
        the map's pieces, and where a large one begins its first corner may lie behind you: from there the way is straight on, and a step further it leads back to that
        corner. So a first corner close by that is a detour is left out when the way past it is all floor, an arm's length to either side as well."""
        while len(pts) > 2 and math.dist(pts[0][:2], pts[1][:2]) < 3.0 and \
                math.dist(pts[0][:2], pts[1][:2]) + math.dist(pts[1][:2], pts[2][:2]) - math.dist(pts[0][:2], pts[2][:2]) > 0.1 and self.all_floor(pts[0], pts[2]):
            pts.pop(1)
        return pts

    def all_floor(self, a, b):
        d = math.dist(a[:2], b[:2])
        n = max(2, int(d / 0.5))
        ux, uy = ((b[0] - a[0]) / d, (b[1] - a[1]) / d) if d > 0.01 else (0.0, 0.0)
        for s in (0.0, 0.4, -0.4):
            z = a[2]
            for k in range(1, n + 1):
                x, y = a[0] + (b[0] - a[0]) * k / n - uy * s, a[1] + (b[1] - a[1]) * k / n + ux * s
                got = self.nm.locate_all(x, y, z, 0.05 if not s else 0.2, 1)
                if not got or abs(got[0][1][2] - z) > 0.8:
                    return False
                z = got[0][1][2]
        return True

    def near_spot(self, at, rmin=3.0, rmax=8.0, avoid=(), avoid_r=10.0):
        """06:20 strike respawn: a real nav-mesh polygon centre rmin..rmax m from `at`, on about the same floor,
        that routes to `at` without a long detour and has no enemy within avoid_r. None if there is none
        (then do NOT respawn: a made-up point crashed the game at 0x65B7F2)."""
        ax, ay, az = at[:3]
        cand = []
        for c_ in self.nm.cent:
            d_ = math.hypot(c_[0] - ax, c_[1] - ay)
            if rmin <= d_ <= rmax and abs(c_[2] - az) < 1.5 and (RAID is None or RAID.may_be(c_)) and \
                    all(math.dist(c_, e_[:3]) > avoid_r for e_ in avoid):
                cand.append((d_, c_))
        random.shuffle(cand)
        for d_, c_ in cand[:12]:
            r_ = self.path(c_, at)
            if r_ and sum(math.dist(r_[k], r_[k + 1]) for k in range(len(r_) - 1)) < 2.0 * d_ + 2.0:
                return (c_[0], c_[1], c_[2] + 0.3)
        return None


def on_ground(pth, me):
    """A walking map may lie up to a metre over the floor. The first point of a way is the bot's own place; 0.8 m over its feet
    it was never 'reached', and the bot turned on the spot; and every step looked like one to jump up. So the way, lowered to the floor the bot stands on."""
    if not pth or math.dist(pth[0][:2], me[:2]) > 0.6:
        return pth
    up_ = pth[0][2] - me[2]
    return [[q_[0], q_[1], q_[2] - up_, *q_[3:]] for q_ in pth] if 0.15 < up_ < 1.1 else pth


def corner_done(me, pth):
    """(offline, on the raid's own floor: a bot 1.5 m short of a corner took the next point, walked into the
    corner and stood there): a point is passed at 0.5 m, or earlier when the straight way to the next one is all floor."""
    if len(pth) < 2 or math.dist(pth[0][:2], me[:2]) < 0.5 or not isinstance(NAV, GameNav):
        return True
    d_ = math.dist(me[:2], pth[1][:2])
    n_ = max(2, int(min(d_, 4.0) / 0.5))
    try:
        for k_ in range(1, n_ + 1):
            f_ = k_ * min(d_, 4.0) / n_ / max(d_, 0.01)
            if not NAV.nm.locate_all(me[0] + (pth[1][0] - me[0]) * f_, me[1] + (pth[1][1] - me[1]) * f_, me[2] + (pth[1][2] - me[2]) * f_, 0.25, 1):
                return False
    except Exception:  # noqa: BLE001
        return True
    return True


NAV = None
# A raid loads each region's nav tags only when you get there, and the
# mesh kept at the start covers where you began. Off the mesh for 10 s (checked every 5 s), the loaded world is scanned
# again (navmerge.py: navscan.py, new tiles added to navmesh-<key>.json) and the brains take the bigger mesh.
NAV_WATCH = {'proc': None, 'last': 0.0, 'far_since': None, 'scans': 0, 'polys': None, 'nogain_at': None, 'scan_at': None}


def nav_watch(now, say):
    global NAV
    if not isinstance(NAV, GameNav) or MAP_KEY == 'default' or NAV.complete:
        return
    w = NAV_WATCH
    if w['proc'] is not None:
        if w['proc'].poll() is None:
            return
        rc_, w['proc'] = w['proc'].returncode, None
        mesh_ = os.path.join(HERE, f'navmesh-{MAP_KEY}.json')
        try:
            n0_ = len(NAV.c)
            NAV_CACHE.pop(os.path.normcase(os.path.abspath(mesh_)), None)
            NAV = GameNav(mesh_)
            # a scan that found nothing new is not repeated until you are 80 m from where it ran
            w['nogain_at'] = w['scan_at'] if len(NAV.c) <= n0_ else None
            say(f'brains: nav mesh read again after the rescan ({rc_}): {len(NAV.c)} polygons ({len(NAV.c) - n0_:+d})')
        except Exception as e_:  # noqa: BLE001
            say(f'brains: nav mesh reload failed ({e_!r}); keeping the old one')
        return
    if now - w['last'] < 5.0:
        return
    w['last'] = now
    you_ = POSES.get(0)
    if not you_:
        return
    if NAV.covered(you_):
        w['far_since'] = None
        return
    if w['far_since'] is None:
        w['far_since'] = now
        return
    if now - w['far_since'] < 10.0 or w['scans'] >= 12:
        return
    if w['nogain_at'] is not None and math.dist(you_[:2], w['nogain_at'][:2]) < 80.0:
        return
    w['scan_at'] = tuple(you_[:3])
    w['scans'] += 1
    w['far_since'] = None
    import subprocess as _sp
    import sys as _sysn
    w['proc'] = _sp.Popen([_sysn.executable, os.path.join(HERE, 'navmerge.py'), MAP_KEY], stdout=_sp.DEVNULL,
                          stderr=_sp.DEVNULL, creationflags=getattr(_sp, 'CREATE_NO_WINDOW', 0))
    say(f'brains: you are off the nav mesh at {[round(v) for v in you_[:3]]} (a new region): scanning the loaded world again')


BRAINS = []
TRADE = {}             # team -> (enemy who just killed one of its players, time)
SPAWN_OK = [None]     # 16 Dec 07:00: the spawn check (run_team sets it with smap.valid_fn), for FloorNav.near_spot


# the fields that bend a body's aim, pinned to
# their resting value on BOT bodies only, every brain step. Filled from kickscan.py's candidates after review:
# bodylab/kick-fields.json = [{"region": "unitobj"|"body"|"unitrec"|"player", "off": "0x...", "value": f, "why": ""}].
# Empty (no file) = nothing written; the flinch correction in lab_gate stays as the fallback.
# NOTE: written at brain rate (25 Hz), the game ticks at 30 Hz - a kick can live one frame; a cave is the next step.
KICK_FIELDS = []
try:
    KICK_FIELDS = [(k_['region'], int(k_['off'], 16), float(k_['value']))
                   for k_ in json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'kick-fields.json')))
                   if k_.get('on', True)]
except (OSError, ValueError, KeyError):
    KICK_FIELDS = []


def kick_regions(game, i):
    import goto as _goto
    r = phantom_player_rec(game, i)
    out = {'player': r, 'body': _goto._object(game.p, game.base, game.p.u(r + 0x644, 'I'))}
    ur, uh = actions.unit_record(game, i)
    out['unitrec'] = ur
    out['unitobj'] = _goto._object(game.p, game.base, uh)
    return out


def body_object(game, i):
    import goto as _goto
    r = phantom_player_rec(game, i)
    return _goto._object(game.p, game.base, game.p.u(r + 0x644, 'I'))


def phantom_player_rec(game, i):
    import phantom as _ph
    return _ph.player0(game) + i * _ph.STRIDE


ENEMY_HP_OFF = 0x3FC0      # 04:28: enemy health as a fraction (1.0 full) at body root + 0x3FC0 (user + hpwrite.py)
ENEMY_MAXH = {}            # type -> max health (absolute) learned from hit reports at full health
SHOT_DMG = {0: 19.0, 1: 60.0, 2: 250.0}
MELEE_DMG = 120.0          # a first guess, tune in the lab (as are the per-slot SHOT_DMG values above)
SYNTH = {'shots': 0, 'hits': 0, 'crits': 0, 'kills': 0, 'blocked': 0}
SYNTH_PVE = os.environ.get('CB_SYNTH_PVE', '1') == '1'   # 16 Dec: 0 = bots' shots/melee never write enemy health (P1 retest)


def enemy_hp_addr(game, entity_handle, off=None):
    import d1_squad_tracking as _st
    t = game.base + _st.ENTITY_TABLE
    data2, stride2 = game.p.u(t + 8, 'Q'), game.p.u(t + 16, 'I')
    ent = data2 + (entity_handle & 0x1FFF) * stride2
    return game.tracker.resolve(game.p.u(ent + 0x54, 'I')) + (ENEMY_HP_OFF if off is None else off)


HP_VERIFY = {}      # 'type|0xoff' -> [zero writes, enemies that then vanished]; brain-memory '_hp_verify'


def enemy_hp_offsets(etype):
    """14 Dec 01:45: 0x3FC0 reads 0 / nan for most squads. enemyhp.py (a scan: floats that start at 1.0 and only fall)
    writes per-type candidates to enemyhp.json; offsets that 2+ members agreed on are tried after 0x3FC0, for that type.
    An offset is dropped for a type once 3 writes of 0 to it killed nothing (HP_VERIFY), so a wrong guess stops itself."""
    offs = [ENEMY_HP_OFF]
    try:
        js_ = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'enemyhp.json')))
        offs += [int(o_, 16) for o_, n_ in js_.get(etype, []) if n_ >= 2 and int(o_, 16) not in offs]
    except Exception:  # noqa: BLE001
        pass
    out = []
    for o_ in offs:
        w_, k_ = HP_VERIFY.get(f'{etype}|{o_:#x}', [0, 0])
        if w_ >= 3 and k_ == 0:
            continue
        out.append(o_)
    return out


def enemy_now(e):
    """An enemy's position now: its last squad read moved on by its measured velocity (at most 0.6 s ahead)."""
    p_, v_ = e['pos'], e.get('vel') or (0.0, 0.0, 0.0)
    k_ = min(0.6, max(0.0, time.time() - e.get('pos_t', time.time())))
    return [p_[0] + v_[0] * k_, p_[1] + v_[1] * k_, p_[2]]       # height not extrapolated (steps, jumps)


def straight_walk(a, b, longest=40.0):
    """(offline: from the right plate straight at you, into the ledge beside the ramp, though the way there is
    known): is there floor all along the straight way, no step of more than a metre? Only the raid asks: its map is whole."""
    nm = getattr(NAV, 'nm', None)
    d = math.dist(a[:2], b[:2])
    if nm is None:
        return True
    if d > longest:
        return False
    z, n = a[2], max(1, int(d / 0.7))
    for k in range(1, n + 1):
        x, y = a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n
        near = [q[1][2] for q in nm.locate_all(x, y, None, 0.4, 6) if abs(q[1][2] - z) < 1.0]
        if not near:
            return False
        z = min(near, key=lambda h: abs(h - z))
    return True


def clear_shot(a, b):
    """Line of sight by the nav mesh: every metre of the line (at floor level) lies on a walkable polygon at about the
    height between the two ends. Walls and pillars are holes in the mesh. An approximation."""
    nm = getattr(NAV, 'nm', None)
    if nm is None:
        return True
    # 04:40: the first version (a polygon at the line's own height) blocked 62 of 84 shots at Fallen on a balcony.
    # Now: blocked only where >2 m of the line has no walkable polygon under it at ANY height (buildings, pillars).
    n = max(2, int(math.dist(a[:2], b[:2])))
    gap = 0
    for k in range(1, n):
        f = k / n
        x, y = a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f
        try:
            on = bool(nm.locate_all(x, y, None, 0.5, 1))
        except Exception:  # noqa: BLE001
            return True
        gap = 0 if on else gap + 1
        if gap > 2:
            return False
    return True


def enemy_head(etype):
    hs = ENEMY_CRIT.get(etype) or []
    if len(hs) >= 3:
        hs = sorted(hs)
        return hs[len(hs) // 2]
    return ENEMY_HEAD_DEFAULT


class Learner:
    """What works, kept across sessions (brain-memory.json '_learn'): every bot life is a trial of the team's best
    knobs plus a small random change. Score of a life = 3 per kill (an enemy that lost its body while this bot was
    firing at it in the last 2 s, you included) - 2 per death + 0.02 per second alive, per minute of life.
    A trial that beats the running best average moves the best toward it (a simple evolution strategy)."""

    def __init__(self, memory, kind='_learn'):
        # a life against the game's own enemies has a list of its own ('_learn_pve'), which starts from what the lives
        # against players taught: their kills and hits are not on one scale, and the raid's lives moved the Crucible's knobs.
        if kind not in memory and '_learn' in memory:
            memory[kind] = {k_: (dict(v_) if isinstance(v_, dict) else v_) for k_, v_ in memory['_learn'].items()
                            if k_ in ('best', 'crit_z', 'crit_n')}
        self.m = memory.setdefault(kind, {})
        self.m.setdefault('best', dict(KNOBS))
        for k_, v_ in KNOBS.items():
            self.m['best'].setdefault(k_, v_)
        self.m.setdefault('best_score', 0.0)
        self.m.setdefault('lives', 0)
        self.m.setdefault('history', [])
        self.trial = {}

    def start(self, b, now):
        k = dict(self.m['best'])
        if self.m.get('crit_n', 0) >= 5:          # learned crit spot height (precision hits) replaces the guess
            k['HEAD_Z'] = self.m['crit_z']
        for name, (lo, hi) in KNOB_RANGE.items():
            if random.random() < 0.5:
                k[name] = min(hi, max(lo, k[name] + random.gauss(0, (hi - lo) * 0.12)))
        if self.m.get('crit_n', 0) >= 5:
            # the head height is measured, not tried
            k['HEAD_Z'], k['HEAD_LEARNED'] = self.m['crit_z'], True
        b.k = b.who.knobs(k, now) if b.who else k
        self.trial[b.i] = {'t0': now, 'kills': 0, 'deaths': 0, 'hits': 0, 'crits': 0, 'shots0': b.shots}

    def hit(self, i, crit):
        if i in self.trial:
            self.trial[i]['hits'] += 1
            self.trial[i]['crits'] += int(crit)

    def crit_height(self, z):
        """A precision hit (anyone's, yours included) landed z m above the victim's feet: that is where crits are."""
        n = self.m.get('crit_n', 0)
        self.m['crit_z'] = (self.m.get('crit_z', 1.65) * n + z) / (n + 1) if n < 200 else self.m['crit_z'] * 0.995 + z * 0.005
        self.m['crit_n'] = n + 1

    def kill(self, i):
        if i in self.trial:
            self.trial[i]['kills'] += 1

    def end(self, b, now, died, say):
        tr = self.trial.pop(b.i, None)
        if not tr:
            return
        life = max(now - tr['t0'], 5.0)
        shots = max(1, b.shots - tr['shots0'])
        acc = tr['hits'] / shots
        # 19:05: hits come from the game's own damage events now (dmghook): accuracy and crits count, kills most
        score = (3 * tr['kills'] + 0.4 * tr['hits'] + 0.6 * tr['crits'] - 2 * (1 if died else 0) + 0.02 * life) / (life / 60.0) \
            + 4 * acc
        if b.who:                                 # a person misses on purpose: nothing for the others to learn from
            say(f'brains: {b.who.p.name} (bot {b.i}) life {life:.0f} s, kills {tr["kills"]}, hits {tr["hits"]}, died {died}')
            return
        self.m['lives'] += 1
        n = self.m['lives']
        rate = 0.3 if score > self.m['best_score'] else 0.05
        for name in KNOBS:
            self.m['best'][name] += rate * (b.k[name] - self.m['best'][name])
        self.m['best_score'] += (score - self.m['best_score']) / min(n, 20)
        self.m['history'] = (self.m['history'] + [[round(now), b.i, tr['kills'], int(died), round(life), round(score, 2)]])[-500:]
        say(f'brains: learn: bot {b.i} life {life:.0f} s, kills {tr["kills"]}, hits {tr["hits"]}/{shots} shots, crits {tr["crits"]}, died {died} -> score {score:.2f} '
            f'(team best avg {self.m["best_score"]:.2f} over {n} lives)')
# aim knobs (the learner tunes these per bot)
EYE_Z, HEAD_Z = 1.5, 1.65
# 13 Dec: the aim lab's rule (aimlab.py) in the brain. LAB_AIM off (CB_LAB_AIM=0) restores the old gate and bursts.
LAB_AIM = os.environ.get('CB_LAB_AIM', '1') != '0'
LAB_CHEST, LAB_STEADY, LAB_MOVE_FIRE = 1.15, 1.5, 1.0
# 13 Dec 10:55: god aim (godaim.py) - the aim set inside the game every sim tick; CB_GOD=0 turns it off
GODAIM = None
GOD_ON = os.environ.get('CB_GOD', '1') != '0'
EXPLORE = os.environ.get('CB_EXPLORE', '0') == '1'   # 04:50: head for the edge of the known floor (map learning)
GOD_BAD = {}               # bots whose cave output failed GodAim.sane -> until when they aim in Python (5 s, it was the rest of the run)
GOD_OFF = [None]           # why the lock-on did not go in (said again every 20 s: without it they aim much worse)
DJ_V, DJ_T, DJ_D = float(os.environ.get('CB_DJ_V', '7.5')), 0.40, 0.2   # 21:55 double jump (see Brain.climb)
NAN_ = float('nan')
AIM_CLEAR = [(0x90, 0.0), (0x94, 0.0), (0x98, 0.0), (0x9C, 0.0), (0xB0, 0.0), (0xB4, 0.0), (0xB8, NAN_), (0xBC, NAN_),
             (0xC0, NAN_), (0xC4, NAN_)]     # 21:15: the idle values of your crosshair-target fields (see Brain.step)
AIM_CLEAR_OFF = {o for o, _ in AIM_CLEAR}
MAGNET_M = float(os.environ.get('CB_MAGNET_M', '0'))   # off - the shot origin is not the eye point (proven)   # shot origin this far short of a visible target (0: off)
MAGNET_P = float(os.environ.get('CB_MAGNET_P', '1.0'))   # share of brain steps it applies (lower = more human misses)
EYE_STAND = float(os.environ.get('CB_EYE', '1.615'))
# m over the feet a shot leaves from, to begin with (open value); EyeCheck measures it from the game's own hits as they play and corrects it. It was read
# once from the player's body when the bots started: a player who crouched just then gave 1.1 m, and every shot of theirs went half a metre over the
# place it was meant for, near or far.
GOD_EYE, GOD_AIM_Z, GOD_LEAD, GOD_FWD = [EYE_STAND], float(os.environ.get('CB_GOD_AIM_Z', '1.15')), 0.1, 0.0
GOD_FWD = float(os.environ.get('CB_GOD_FWD', GOD_FWD))   # A/B the eye point ahead of the head
SELFHIT = []   # self-hit samples (see the damage loop)
STAY_HIT_M = float(os.environ.get('CB_STAY_HIT_M', '14'))      # and so much more while its shots are hitting him
STAY_M = float(os.environ.get('CB_STAY_M', '8'))      # m another AI enemy must be better by than the one a bot is on
AIMLOG = [None, 0]      # the open trace of the aim (brainsrun.py opens it) and its lines
BAD_PA = {}     # (body part's address, enemy) -> when it read as no real point (the transform is aimed at instead)
AIMSELF = []   # (bot, target, bot pos, aim point, target pos, aim-to-bot m) per PvE lock step
SUPER_BYTE = os.environ.get('CB_SUPER_BYTE', '0') == '1'
SUPER_TAP = os.environ.get('CB_SUPER_TAP', '1') == '1'   # 16 Dec 02:15: the real super = L1 tap then R1 tap   # 15 Dec 23:30: +0x3A is the Ghost, not the super
NAV_BOTCLIMBS = os.environ.get('CB_NAV_BOTCLIMBS', '0') == '1'
DJ_REACH = float(os.environ.get('CB_DJ_REACH', '2.0'))   # 15 Dec: highest walked step routed up (double jump 2.59 m)
LOOK_W, LOOK_H = float(os.environ.get('CB_LOOK_W', '0.45')), float(os.environ.get('CB_LOOK_H', '0.6'))
LOOK_PVE = float(os.environ.get('CB_LOOK_PVE', '0.18'))    # m beside its weak spot an AI enemy is shot at from (a bot's habit begins here)
TRAP_DROP_S = float(os.environ.get('CB_TRAP_DROP_S', '8'))   # 16 Dec: seconds in a trap cell before the kill plane
NADE_LOB = float(os.environ.get('CB_NADE_LOB', '0.08'))   # 15 Dec: grenade aim lift, m per m of distance
NADE_FWD = float(os.environ.get('CB_NADE_FWD', '0.8'))   # 15 Dec: eye this far ahead while throwing a grenade   # 12:25 aimlab: eye at the head (no forward offset), lead 0.1 s
STREAMER = os.environ.get('CB_STREAMER', '1') != '0'
STREAM_K = 0.9            # fraction of the torso half-size the real crosshair must be inside to fire
HIT_YOU = {}
# The scorecard (what makes the bots streamer-level; STATUS 'The bar'). Filled during a run, printed at the end.
SC = {'react': [], 'shots_you': [0] * 5, 'hits_you': [0] * 5, 'crits_you': 0, 'hits_pl': 0, 'crits_pl': 0,
      'ttk': [], 'first_hit': {}, 'reloads': 0, 'bad_reloads': 0, 'lunge_steps': 0, 'melee_steps': 0,
      'flinch_rec': [], 'dis_n': 0, 'dis_ok': 0, 'dis_died': 0, 'you_deaths': 0, 'you_kills': 0, 'seen_steps': 0,
      'fire_steps': 0, 'super_casts': 0, 'super_kills': 0}
POSES = {}
SHIELD_BREAK, SHIELD_REGEN, MELEE_LUNGE = 140.0, 5.0, 3.5
MAX_FIRE_M = 60.0
KNIFE = {'cd': 30.0}       # throwing-knife cooldown estimate (s), learned; brain-memory '_knife'
TEAM_FOCUS = {}            # team -> {enemy: last time a bot of that team hit it} (team shooting)
LOS_TURN = [0]             # 17:40: which bot asks for line of sight first this tick
# An enemy more than LEASH_M from you (player 0) is not a target, unless it hit this bot in the last 5 s. The enemies waiting
# in the arena's closed spawn rooms were the nearest ones, so the bots walked in and stayed; with the leash they fight
# near you and, with nothing near, follow you back (FOLLOW). None = no leash (brainsrun leash=N; matchbots: arenas).
LEASH_M = None
CATCHUP_M = 35.0   # in an arena, a bot further than this from you for 8 s is put beside you
OBJECTIVE = None           # (x, y, z, radius): a zone the bots must hold (gauntlet.py hold); None = no objective
# a mission is a list of steps the team runs in
# order; mission_update() (run_team, every step) turns the current step into OBJECTIVE and moves on when it is done:
#   {'do': 'goto',  'at': [x, y, z], 'r': 4}             done when any bot stands within r
#   {'do': 'hold',  'at': [x, y, z], 'r': 6, 'secs': 60}  done after `secs` with a bot inside (a plate, a capture zone)
#   {'do': 'clear', 'at': [x, y, z], 'r': 30}            done when no tracked enemy is within r (needs PVE)
#   {'do': 'defend','at': [x, y, z], 'r': 8, 'secs': 90} hold, but enemies anywhere in 45 m of it are the targets
# MISSION_LOG records each step's start/end. Steps after the last keep the final zone.
MISSION = []
MISSION_LOG = []
ENEMY_KILLS = [0]          # enemy kills by bots this run (mission 'clear' counts them)
MISSION_STATE = {'i': 0, 'held': 0.0, 'started': None, 'last': None}


def mission_update(now, poses_, say):
    global OBJECTIVE
    i = MISSION_STATE['i']
    if i >= len(MISSION):
        return
    st = MISSION[i]
    at, r = tuple(st['at']), float(st.get('r', 6.0))
    if MISSION_STATE['started'] is None:
        # 22:20: the director respawns enemies every 12 s, so 'no enemy left' never comes: a clear step is done when
        # the bots have killed as many as stood in the area when it began (at least 2), or the area is empty
        n0_ = sum(1 for e in ENEMIES.values() if math.dist(e['pos'][:2], at[:2]) <= r)
        MISSION_STATE.update(started=now, held=0.0, last=now, kills0=ENEMY_KILLS[0], need=max(2, int(st.get('kills', n0_))))
        say(f"brains: MISSION step {i + 1}/{len(MISSION)}: {st['do']} at {[round(v, 1) for v in at]} r {r}")
    OBJECTIVE = (at[0], at[1], at[2], r if st['do'] != 'goto' else max(r, 3.0))
    inside = [j for j, p_ in poses_.items() if j != 0 and p_ is not None and math.dist(p_[:2], at[:2]) <= r]
    dt_ = now - (MISSION_STATE['last'] or now)
    MISSION_STATE['last'] = now
    if inside:
        MISSION_STATE['held'] += dt_
    done = False
    if st['do'] == 'goto':
        done = bool(inside)
    elif st['do'] in ('hold', 'defend'):
        done = MISSION_STATE['held'] >= float(st.get('secs', 60))
    elif st['do'] == 'clear':
        done = PVE and (not any(math.dist(e['pos'][:2], at[:2]) <= r for e in ENEMIES.values())
                        or ENEMY_KILLS[0] - MISSION_STATE.get('kills0', 0) >= MISSION_STATE.get('need', 2))
    if done:
        MISSION_LOG.append({'step': i, 'do': st['do'], 'secs': round(now - MISSION_STATE['started'], 1),
                            'held': round(MISSION_STATE['held'], 1)})
        say(f"brains: MISSION step {i + 1} done in {now - MISSION_STATE['started']:.0f} s")
        MISSION_STATE.update(i=i + 1, started=None)
OBJ_TIME = {}              # seconds (x bots) inside / outside the objective
WAIM = {}                  # 'band:height' -> [real shots, damage dealt] (aim height learning, brain-memory '_waim')
# 22:45: the damage tap put 568 precision hits at ~1.08 m above the pose point (learned HEAD_Z 0.92) and 1.60 dealt the
# least per shot: the pose point is not the feet, the crit box sits around 0.9-1.1 m above it. Lower heights added.
AIM_HEIGHTS = (0.95, 1.05, 1.15, 1.40, 1.60)
AIM_PRIOR = {0.95: 60.0, 1.05: 60.0, 1.15: 45.0, 1.40: 50.0, 1.60: 48.0}   # damage per shot until measured (body ~73 x hit rate, head ~91 x rate)          # 15:10: firing range cap (was 40 m: scouts like the MIDA reach further)
MIN_TOL = 0.004            # rad, the smallest crosshair tolerance (long range)
JUMPS = {}                 # per bot: measured height of a single / double jump press (Brain.climb)
# 06:15 (unattended runs): with crucible_match off your character is never respawned, so a bot that kills you ends
# every later test (restart, 5 min). CB_SPARE_YOU=1 (overnight.py sets it) leaves you out of the bots' targets.
SPARE_YOU = os.environ.get('CB_SPARE_YOU', '0') == '1'
# 06:30: per-victim crit spots OFF again. Gun-hit precision 30% / 33% with the one shared spot (05:47, 06:09 runs),
# 15% with each victim's own (06:24; the per-victim medians moved 0.3-0.5 m between runs: noise, not anatomy).
PER_VICTIM = os.environ.get('CB_PER_VICTIM', '0') == '1'
HEAD_ALWAYS = True         # 02:40: aim at the measured crit height always (no exploration, not the torso under fire)
AIR_LAG = 0.035            # s: one 45 Hz brain step + part of a game tick (the eye/pitch lead in the air)
AIRSTAT = [0, 0, 0, 0]     # real shots in the air, hits in the air, shots on the ground, hits on the ground (memory '_air')


RUN_T0 = [0.0]
HOT_CELLS = {}        # 5 m cell -> stuck events (all runs on this map; memory '_hot_cells')
HITZ = {}             # hit height bin above the pose point -> [hits, precision hits, sum of horizontal offset]
CRIT_CROUCH = [0, 0.0]      # crouched/sliding targets: [precision hits, mean height above the pose] (memory '_crit_crouch')


CRIT_OFF = {}         # 'you' / 'bot' -> precision hits in the victim's frame: (forward, side, up) m from its pose point
#                       (memory '_crit_off'; you and the bots are kept apart: your pose point may not be a bot's)


def head_offset(kind='bot', need=30):
    """The median precision-hit spot in the target's frame (forward, side, up), once `need`+ are measured."""
    c_ = CRIT_OFF.get(kind, [])
    if len(c_) < need:
        return None
    return tuple(sorted(x_[k_] for x_ in c_)[len(c_) // 2] for k_ in range(3))


def player_yaw(game, j):
    """Player j's facing (action +0x08: what we write for bots, what you aim for you)."""
    try:
        y_ = struct.unpack('<f', game.p.read(game.base + actions.UPDATE + 0x20 + j * 0xE0 + 8, 4))[0]
        return y_ if y_ == y_ and abs(y_) < 100 else None
    except (OSError, struct.error):
        return None


def player_crouched(game, j):
    """Player j's crouch flag (action +0x04 bit 0x1) this tick - bots' as we wrote them, yours as you pressed it."""
    try:
        return bool(struct.unpack('<I', game.p.read(game.base + actions.UPDATE + 0x20 + j * 0xE0 + 4, 4))[0] & CROUCH)
    except (OSError, struct.error):
        return False


def register_down(i, now, last_pose, poses, bots, say):
    """A bot went down: remember where, and send the nearest living teammate (within REVIVE_REACH) to revive it."""
    if COACH is not None and now - RUN_T0[0] >= 20.0:      # the coach counts every death (called once per death)
        COACH.on_death(i, now, last_pose.get(i))
    if not REVIVE_MODE or i in BOT_DOWN or FOLLOW or now - RUN_T0[0] < 20.0:     # not the start-of-run spread (each bot is dropped once)
        return
    p_ = last_pose.get(i)
    if p_ is None:
        return
    BOT_DOWN[i] = {'pos': tuple(p_[:3]), 'since': now, 'reviver': None, 'held': 0.0}
    BOT_REVIVES['downs'] += 1
    busy_ = {d_.get('reviver') for d_ in BOT_DOWN.values()}
    mates_ = [(math.dist(poses[j][:2], p_[:2]), j) for j in bots
              if j != i and j not in busy_ and poses.get(j) is not None and team_of(j) == team_of(i)
              and not HOLD_JOB.get('spots', {}).get(j)]      # a bot on a plate stays on it
    mates_ = [m_ for m_ in mates_ if m_[0] < REVIVE_REACH]
    if WHO:                     # the one who cares, not just the nearest
        mates_ = sorted(mates_, key=lambda m_: WHO[m_[1]].way_to_help(m_[0]) if m_[1] in WHO else m_[0])[:1]
    if mates_:
        BOT_DOWN[i]['reviver'] = min(mates_)[1]
        BOT_REVIVES['assigned'] += 1
        say(f'brains: bot {i} is down; bot {min(mates_)[1]} goes to revive it ({min(mates_)[0]:.1f} m)')


RAY_SPAWN = os.environ.get('CB_RAY_SPAWN', '1') == '1'
RAY_NAV = os.environ.get('CB_RAY_NAV', '1') == '1'     # 16 Dec 09:20: rays ahead of each bot; on by default since the 09:36 A/B (stuck events 251 vs 386)
RAYQ = {'t0': None, 'bots': [], 'at': 0.0}
RAY_CLIFF = os.environ.get('CB_RAY_CLIFF', '1') == '1'
RAY_SHOT = os.environ.get('CB_RAY_SHOT', '1') != '0'          # 11:30 P4 shot-path rays ('0' off)
RAY_SHOT_HOLD = os.environ.get('CB_RAY_SHOT', '1')             # '1': hold fire on a blocked path vs AI enemies only;
                                                               # 'all': players too; 'measure': never hold
GUN_UP = float(os.environ.get('CB_GUN_UP', '1.6'))         # (m over the feet a shot starts: the eye, see EYE_STAND)
GUN_FWD = float(os.environ.get('CB_GUN_FWD', '0.35'))
PENT = {}                                                      # bot/player index -> transform handle (run_team)
SHOT_BLOCKERS = {}                                             # result +0x4C piece id -> blocked shot rays


def ray_tick(act, brains, poses, now):
    """16 Dec 09:20: every 0.15 s, rays for each moving bot along its move direction (0.4 / 1.2 / 2.4 m above its
    feet, 1.2 m long, and floor 1.5 m ahead) through the actions ray cave; the answers arrive a tick later as
    bot.ray_ahead = (time, [lo, mid, hi distance or None, metres down to floor ahead or None]).
    10:55: a bot that just got stuck (want_ring) also gets a ring of 8 rays at 1 m, 4 m long; its unstick turn then
    goes to the freest direction instead of a random one."""
    if not getattr(act, 'ray_data', None):
        return
    if RAYQ['t0'] is not None:
        n_ = sum(it_[2] for it_ in RAYQ['bots'])
        res = act.ray_poll(n_, RAYQ['t0'])
        if res is None:
            if now - RAYQ['at'] > 1.0:
                RAYQ['t0'] = None; RAY_STATS['ray_fail'] += 1
            return
        k_ = 0
        for b_, kind_, cnt_ in RAYQ['bots']:
            rr_ = res[k_:k_ + cnt_]; k_ += cnt_
            if kind_ == 'ahead':
                ds_ = [round(r_[3] * 1.2, 2) if r_[0] else None for r_ in rr_[:3]]
                ds_.append(round(rr_[3][3] * 5.0 - 1.0, 2) if rr_[3][0] else None)    # floor 1.5 m ahead: m below feet
                b_.ray_ahead = (now, ds_)
            elif kind_ == 'shot':
                r_ = rr_[0]
                b_.shot_ray = (now, bool(r_[0]), r_[4] if r_[0] else None, round(r_[3], 2) if r_[0] else None)
                k2_ = 'shot_blocked' if r_[0] else 'shot_clear'
                RAY_STATS[k2_] = RAY_STATS.get(k2_, 0) + 1
                if r_[0]:
                    SHOT_BLOCKERS[r_[4]] = SHOT_BLOCKERS.get(r_[4], 0) + 1
                    # 10:50: where along the line: near the target (its body not ignored?), near the shooter, or between
                    sp_ = getattr(b_, 'shot_ends', None)
                    if sp_:
                        dt_, ds_ = math.dist(r_[1], sp_[1]), math.dist(r_[1], sp_[0])
                        w_ = 'near_target' if dt_ < 1.2 else ('near_shooter' if ds_ < 1.0 else 'between')
                        RAY_STATS['shot_blocked_' + w_] = RAY_STATS.get('shot_blocked_' + w_, 0) + 1
            elif kind_ == 'obj':
                b_.los_seen[b_.obj_q] = (0 if rr_[0][0] else 1, time.time())
                k3_ = 'obj_blocked' if rr_[0][0] else 'obj_clear'
                RAY_STATS[k3_] = RAY_STATS.get(k3_, 0) + 1
            elif kind_ == 'look':
                # route_pursuit asked whether the straight way to a point of your path is clear
                r_ = rr_[0]
                lq_ = getattr(b_, 'look_q', None)
                if lq_ is not None:
                    clear_ = not (r_[0] and r_[3] < 0.95)
                    b_.__dict__.setdefault('look_cache', {})[lq_[0]] = (time.time(), lq_[1], clear_)
                    k3_ = 'look_clear' if clear_ else 'look_blocked'
                    RAY_STATS[k3_] = RAY_STATS.get(k3_, 0) + 1
            elif kind_ == 'sight':
                # raid.py asked which places the Templar cannot see
                if RAID is not None:
                    RAID.sight_answers(b_, [bool(r_[0]) for r_ in rr_])
                RAY_STATS['sight'] = RAY_STATS.get('sight', 0) + cnt_
            elif kind_ == 'ring':
                free_ = [(4.0 * r_[3] if r_[0] else 4.0, j_) for j_, r_ in enumerate(rr_)]
                best_ = max(free_)
                if best_[0] > 1.0 and now < b_.unstick_until:
                    b_.unstick_yaw = wrap(2 * math.pi * best_[1] / 8)
                    RAY_STATS['ring_unstick'] = RAY_STATS.get('ring_unstick', 0) + 1
                b_.want_ring = None
        RAY_STATS['ray_batches'] = RAY_STATS.get('ray_batches', 0) + 1
        RAYQ['t0'] = None
    # a new room in the raid is asked about at once, in the ticks between the bots' own rays (raid.py: from where is each
    # Oracle in sight? some thousand rays, once)
    usual_ = now - RAYQ.get('usual', -99.0) >= 0.15
    if not usual_ and not (RAID is not None and RAID.asks_much() and now - RAYQ['at'] >= 0.02):
        return
    if usual_:
        RAYQ['usual'] = now
    rays, items_ = [], []
    for b_ in (brains if usual_ else ()):
        me_ = poses.get(b_.i)
        if me_ is None:
            continue
        wr_ = getattr(b_, 'want_ring', None)
        if wr_ and now - wr_ < 1.0 and len(rays) + 8 <= 64:
            for j_ in range(8):
                an_ = 2 * math.pi * j_ / 8
                rays.append(((me_[0], me_[1], me_[2] + 1.0), (me_[0] + 4.0 * math.cos(an_), me_[1] + 4.0 * math.sin(an_), me_[2] + 1.0)))
            items_.append((b_, 'ring', 8))
        # 11:30 (P4): the shot path - eye to the target's chest with both bodies ignored (Actions.ray_ignore); a hit
        # means something the body-to-body LOS does not see (a shield, a pillar edge) is in the way
        tg_ = b_.target
        if RAY_SHOT and tg_ and len(rays) + 1 <= 60:
            v_ = b_.los_seen.get(tg_[0])
            if v_ and v_[0] == 1 and now - v_[1] < 0.5:
                th_t = ENEMIES.get(tg_[0], {}).get('th') if isinstance(tg_[0], tuple) else PENT.get(tg_[0])
                th_me = PENT.get(b_.i)
                if th_t and th_me:
                    tp_ = tg_[1]
                    ig_ = act.ray_ignore(th_me, th_t)
                    # the hits say where a bullet came from (its place and the way it flew): the eye, for the player and for them. A ray
                    # from the gun, lower down, took every rock and rail in between for a wall
                    dx_, dy_ = tp_[0] - me_[0], tp_[1] - me_[1]
                    dd_ = math.hypot(dx_, dy_) or 1.0
                    ap_ = b_.enemy_aim_point(tg_) if isinstance(tg_[0], tuple) else None
                    b_.shot_ends = ((me_[0] + GUN_FWD * dx_ / dd_, me_[1] + GUN_FWD * dy_ / dd_, me_[2] + GUN_UP),
                                    ap_ if ap_ is not None else (tp_[0], tp_[1], tp_[2] + 1.2))
                    rays.append((b_.shot_ends[0], b_.shot_ends[1], None, ig_))
                    if (ig_ & 0xFFF) == 0xFFF or ((ig_ >> 12) & 0xFFF) == 0xFFF:
                        RAY_STATS['shot_ignore_missing'] = RAY_STATS.get('shot_ignore_missing', 0) + 1
                    items_.append((b_, 'shot', 1))
        # (raid.py: Oracles): the game's own line of sight is between two bodies; an object has none, so a ray
        # from the eye to just short of it says whether it is in sight
        if tg_ and isinstance(tg_[0], tuple) and tg_[0][0] == 'o' and len(rays) + 1 <= 60:
            e0_ = (me_[0], me_[1], me_[2] + 1.5)
            dd_ = math.dist(e0_, tg_[1][:3]) or 1.0
            k_ = max(0.0, (dd_ - 1.8) / dd_)
            rays.append((e0_, tuple(e0_[c_] + (tg_[1][c_] - e0_[c_]) * k_ for c_ in range(3))))
            items_.append((b_, 'obj', 1))
            b_.obj_q = tg_[0]
        md_ = getattr(b_, 'move_dir', None)
        if md_ is None or now - md_[2] > 0.5 or len(rays) + 4 > 64:
            continue
        for h_ in (0.4, 1.2, 2.4):
            rays.append(((me_[0], me_[1], me_[2] + h_), (me_[0] + 1.2 * md_[0], me_[1] + 1.2 * md_[1], me_[2] + h_)))
        fx_, fy_ = me_[0] + 1.5 * md_[0], me_[1] + 1.5 * md_[1]
        rays.append(((fx_, fy_, me_[2] + 1.0), (fx_, fy_, me_[2] - 4.0)))     # 10:10: is there floor 1.5 m ahead?
        items_.append((b_, 'ahead', 4))
    # (BOT-DESIGN.md layer 1): one 'look' ray per bot that asked about a point of your path (route_pursuit),
    # chest height to chest height: clear = no wall between. Lowest priority: only room left in the batch.
    for b_ in (brains if usual_ else ()):
        me_ = poses.get(b_.i)
        if me_ is None or not STRIKE_ROUTE or now - getattr(b_, 'look_at', 0.0) < 0.4:
            continue
        # the point route_pursuit aims at first, else a loop point route_track found (look_want2)
        for attr_ in ('look_want', 'look_want2'):
            lw_ = getattr(b_, attr_, None)
            if lw_ is None or lw_ >= len(STRIKE_ROUTE) or len(rays) + 1 > 64:
                continue
            p_ = STRIKE_ROUTE[lw_]
            rays.append(((me_[0], me_[1], me_[2] + 1.0), (p_[0], p_[1], p_[2] + 1.0)))
            items_.append((b_, 'look', 1))
            b_.look_at, b_.look_q = now, (lw_, (me_[0], me_[1]))
            setattr(b_, attr_, None)
            break
    if RAID is not None and RAID.on:                          # (last: only the room that is left in the batch)
        sa_ = RAID.sight_asks(64 - len(rays) if RAID.asks_much() else min(32, 64 - len(rays)))
        if sa_:
            rays += [(a_, z_) for _, a_, z_ in sa_]
            items_.append((sa_, 'sight', len(sa_)))
    if rays:
        RAYQ['t0'] = act.ray_request(rays); RAYQ['bots'] = items_; RAYQ['at'] = now


RAY_STATS = {'spawn_ok': 0, 'spawn_rejected': 0, 'spawn_unchecked': 0, 'ray_fail': 0}


def ray_spot(act, spot):
    """16 Dec 09:05: the game's own floor under `spot` (actions.py ray cave, 0x20FAE0): a down ray from 1 m above to
    3 m below and, from the hit, an up ray for 1.9 m of headroom. -> (x, y, floor + 0.3) or None (no floor from
    0.6 m over to 1.3 m under the spot's height - the walking map lies up to 0.8 m over the real floor -, or something
    solid over it: inside terrain / under the map)."""
    return safe_spots(act, [spot])


def safe_spots(act, spots):
    """The first of these places (at most 16) with the game's own floor under it and room to stand: (x, y, floor + 0.3), or None."""
    try:
        spots = [tuple(q_[:3]) for q_ in spots[:16]]
        RAYQ['t0'] = None                      # the cave has one buffer: a pending ray_tick batch is dropped
        t0 = act.ray_request([((x, y, z + 1.0), (x, y, z - 3.0)) for x, y, z in spots])
        r = act.ray_results(len(spots), t0, timeout=0.3) or ()
        ok = [(q_[0], q_[1], r_[1][2]) for q_, r_ in zip(spots, r) if r_[0] and -1.3 <= r_[1][2] - q_[2] <= 0.6]
        if not ok:
            return None
        t0 = act.ray_request([((x, y, fz + 0.05), (x, y, fz + 1.95)) for x, y, fz in ok])
        r2 = act.ray_results(len(ok), t0, timeout=0.3) or ()
        return next(((x, y, fz + 0.3) for (x, y, fz), h_ in zip(ok, r2) if not h_[0]), None)
    except Exception:  # noqa: BLE001
        RAY_STATS['ray_fail'] += 1
        return None


YOUR_STEPS = []          # where you walked lately, a point every 0.7 m: floor, also where the walking map has none
YOUR_LAST = [None]       # (when, where) of the look before


def your_steps(you, now=None):
    if you is None:
        return
    was, now = YOUR_LAST[0], time.time() if now is None else now
    if was is None or now - was[0] >= 0.1:
        YOUR_LAST[0] = (now, tuple(you[:3]), was is not None and now - was[0] < 0.6 and abs(you[2] - was[1][2]) / (now - was[0]) > 3.0)
    if YOUR_LAST[0][2]:
        return                                              # (in a shaft you were falling; the bots were put in the air behind you)
    if YOUR_STEPS and math.dist(YOUR_STEPS[-1], you[:3]) > 12.0:
        YOUR_STEPS.clear()                                  # (put somewhere else, or back to life)
    if not YOUR_STEPS or math.dist(YOUR_STEPS[-1], you[:3]) > 0.7:
        YOUR_STEPS.append(tuple(float(v_) for v_ in you[:3]))
        del YOUR_STEPS[:-250]


def steps_back(m):
    """The place m metres back along your way (where it begins when it is shorter), or None."""
    for a_, b_ in zip(reversed(YOUR_STEPS[1:]), reversed(YOUR_STEPS[:-1])):
        m -= math.dist(a_, b_)
        if m <= 0:
            return b_
    return YOUR_STEPS[0] if YOUR_STEPS else None


def beside(act, at, i, rad, you, sure=False):
    """Where a bot is put `rad` metres beside a place. On the narrow way down behind the Labyrinth: bots 4 and
    2 were put two metres beside you where the rays had found no floor, and fell to their deaths): the ring is tried all round and closer
    in, then the way you came; with no floor found anywhere the place itself, not a step beside it."""
    ring_ = [(at[0] + r_ * math.cos(i * 2.1 + a_), at[1] + r_ * math.sin(i * 2.1 + a_), at[2]) for r_, a_ in
             ((rad, 0.0), (rad, 2.1), (rad, 4.2), (rad, 1.0), (rad, 3.1), (rad, 5.2), (0.5 * rad, 0.0), (0.5 * rad, 3.1))]
    if not RAY_SPAWN:
        return ring_[0][0], ring_[0][1], ring_[0][2] + 0.5
    steps_ = [q_ for q_ in (steps_back(1.6), steps_back(3.0), steps_back(5.0)) if q_] if you is not None and math.dist(at[:3], you[:3]) < 1.5 else []
    sp_ = safe_spots(act, ring_ + steps_ + [tuple(at[:3])])
    if sp_ is None and sure:
        return None                                        # (a place on your way with no floor under it: not there)
    if sp_ is None:
        SC['put_unchecked'] = SC.get('put_unchecked', 0) + 1
        sp_ = steps_[0] if steps_ else at
        return sp_[0], sp_[1], sp_[2] + 0.5
    return sp_


def air_fire_ok():
    """14 Dec 02:20: shooting in the air is ON. 03:55: the first rule (off under half the ground hit rate) turned it
    off at 47% vs 108% - but a shot that hits half as often still beats no shot (air-held steps: 2300-3300 per bot in a
    7 min mission). Off only if air shots are close to useless: under 15% of the ground rate over 150+ shots."""
    s_, h_, gs_, gh_ = AIRSTAT
    if s_ < 150 or gs_ < 150:
        return True
    return h_ / s_ >= 0.15 * gh_ / gs_


HEAVY_HOLD = 5.0           # s the heavy is kept once taken, unless vetoed (too close / behind cover) or empty
SLOT_HOLD = 2.5            # s a gun is kept once taken (03:25), unless its magazine is empty
HEAVY_MIN_M = 14.0         # no heavy (rockets) closer than this
RB_VEL = True              # lead players by their rigid-body velocity (Brain.target_velocity)
RB_LEAD = 0.12             # s of lead with the instantaneous velocity (brain + game latency)
HUNT_ALWAYS = True         # hunt a known target's position instead of roaming (decide_state)
ABILITY_SWAP = True        # see Brain.ability_swap (grenade / melee for bots without your identity)
FLINCH_FF = False          # see lab_gate: kickscan found no recoil/flinch on bot looks
FLINCH_S = 0.4             # s after a hit: counter-steer, no aim learning (15:20: shooting goes on if the look is on)
HIGH_GROUND = 2.5          # m the target stands above this bot for 'reposition'
SUPER_EVENTS = []          # 16 Dec 03:10: (t, bot, held gun) when a super is counted, said live
HURT = {}                  # 16 Dec: victim -> [(t, damage)] from the game's damage events
WHYNOT = {}                # 15 Dec: why a bot with a target in sight held fire (lock-on)
SUPER_TRACE = {}            # 15 Dec: charge / held weapon after each super press
SELF_NADE = []              # 15 Dec: details of hits on a bot within 4 s of its own grenade
SUPER_ACTIVE = {}          # player index -> time its super (seen cast: charge from full to under half) is assumed out   # damage units (your numbers: body 73, head 91), s, m
EYE_TICK = os.environ.get('CB_EYE_TICK', '1') != '0'   # the in-game cave writes every bot's eye point each tick
ZERO_REACT = os.environ.get('CB_REACT', '0') == '0'   # 12:35: no human reaction delay (the gods test)
P0_AIM = [None]            # (your position, your look vector, eye height), refreshed every brain loop
JUKE = os.environ.get('CB_JUKE', '1') != '0'
JUKE_DEG = 6.0     # lead in seconds (aimlab learned ~0.18 s)
LEAD = 0.12
GATE_M = 0.35
AIM_SETTLE = 0.85
AIM_JITTER = 0.006
AIM_START = 1.0
RELOAD_AFTER = 2.5
MELEE_M = 2.8
GAME_TEAM = {0: 0, 1: 1}   # brain team -> game team byte (you are 0: team A), where the host names no teams
CRUCIBLE_TEAM_BASE = 16    # and where it does: Alpha 16, Bravo 17 (d1-activity-host, scoreboard_rows.rs has the same number)
YOUR_BYTE = [None]         # the team the game has you on, as last read (there is none while you are down)


def game_team(team, yours):
    """The game's number for one of the brain's teams, from the number it has for you. Your side is always yours: with 0 and 1 written over a
    match whose teams are 16 and 17, everybody was your enemy (27 Dec, seen in a Skirmish)."""
    if yours is None or yours < CRUCIBLE_TEAM_BASE:
        return GAME_TEAM.get(team, team)
    if team == team_of(0):
        return yours
    others = [CRUCIBLE_TEAM_BASE + k for k in range(16) if CRUCIBLE_TEAM_BASE + k != yours]
    return others[team - 1]


def is_local(game, i):
    """Bot i carries your identity (firetest.localize): the game treats it as a local player."""
    try:
        import phantom
        r0 = phantom.player0(game)
        return game.p.read(r0 + i * phantom.STRIDE + 0x620, 8) == game.p.read(r0 + 0x620, 8)
    except OSError:
        return False
DEAD_FLAG = 0xA30     # unit object offset: 0 alive, 0x101 dead (13:17 deathwatch)


def dead_flag(game, i):
    try:
        import goto, struct
        _, uh = actions.unit_record(game, i)
        return struct.unpack('<I', game.p.read(goto._object(game.p, game.base, uh) + DEAD_FLAG, 4))[0]
    except OSError:
        return 0


# 06:45 (13 Dec) the bots as Crucible match members (server-patch apply.py 7: control-file lines the activity host
# reads). 56578 incident indices: kill 1825, player_died 2079 (incidents-56578.tsv; what the consoles report).
INC_KILL, INC_PLAYER_DIED = 1825, 2079
BOT_ID = 0xCB0B000000000000  # 56578 eboot address, unverified
JOINED_EARLY = [False]


def _control_file():
    try:
        import lab as _lab
        return _lab.run_folder()[1]
    except BaseException:  # noqa: BLE001 (run_folder exits when there is no run)
        return None


def match_join(bots, say, raid=False):
    """Each bot joins the match. The host puts a player with no fireteam of its own on the smaller team, as it
    would a console, so the other side joins first: with you on team A that leaves team B to them."""
    if PVE_ONLY and not raid:
        # (in a mission the host gives whoever joins a player bundle of his own; that is for bots with names of their own only: raid.py say_names)
        return
    path = _control_file()
    if not path:
        return
    order = [i for i in bots if team_of(i) != team_of(0)] + [i for i in bots if team_of(i) == team_of(0)]
    text = ''
    for i in order:
        # one fireteam per side: the host keeps a fireteam together, so the first of each side picks its team
        ft = 0xCB0BE00000000000 if team_of(i) != team_of(0) else 0xCB0BA00000000000
        if TEAM_MODE == 'ffa':
            ft = 0xCB0BF00000000000 | i          # free-for-all: a fireteam of one
        text += f'crucible-bot-join {BOT_ID | i:#x} {ft:#x}\n'
    import session
    session.order(path, text)
    say(f'brains: bots {order} ' + ('are named to the host: a player bundle for each' if raid else 'join the Crucible match (other side first)'))


def match_report(i, incidents, say):
    path = _control_file()
    if not path:
        return
    import session
    try:
        session.order(path, f'crucible-bot-report {BOT_ID | i:#x} ' + ' '.join(str(t) for t in incidents) + '\n')
    except OSError as e:                     # a kill that isn't counted: the match goes on
        say(f'brains: bot {i}: the host did not get the report ({e})')


_SHAD_LOG = os.environ.get('CB_SHAD_LOG')      # else the one the running client writes (guest.py), looked for once
_USUAL_LOG = os.path.normpath(os.path.join(HERE, '..', '..', '..', 'd1reimagined', 'app', 'bin', 'shadPS4', 'user', 'log', 'shad_log.txt'))


def _game_state():
    """The client's last 'Entering state' from the emulator log (as hudtest.py reads it); None when unknown."""
    return _game_log()[0]


def _game_log():
    """(state, world, how many worlds were loaded) as the game's log has it (gamelog.py)."""
    global _SHAD_LOG
    if _SHAD_LOG is None:
        _SHAD_LOG = guest.log_path(guest.find(), _USUAL_LOG)
    if GAMELOG[0] is None or GAMELOG[0].path != _SHAD_LOG:
        GAMELOG[0] = gamelog.GameLog(_SHAD_LOG)
    return GAMELOG[0].read()


GAMELOG = [None]


CONTROL = None             # 15 Dec: ControlZones when CB_CONTROL is set (Control mode: take and hold zones)


def zone_inside(p, x, y, z, r):
    """16 Dec 07:15 (B8, your 15 Dec notes: steering counted XY only, capture used a height window): ONE occupancy test
    for steering, time and capture - within r on the ground and on the zone's own floor (0.5 m below to 2.5 m above)."""
    return math.dist(p[:2], (x, y)) <= r and -0.5 <= p[2] - z <= 2.5


class ControlZones:
    """Control: capture and hold zones. Three zones A/B/C per map, from
    bodylab/zones.json[map key] ([[name, x, y, z, radius], ...]) once the game's own zone placements are read, or
    CB_CONTROL=auto: A and C a quarter of the way in from the two farthest spawn clusters, B in the middle, each snapped
    to the nearest floor cell inside the main nav area. Ownership is SIMULATED until the game's own zone state is found
    (a zone is taken after CAP_S seconds with only one team inside, twice as long from the other team, contested
    = no progress), so lab runs can train and measure the team play. Team play, every 2 s:
      - a zone the team does not own within 40 m of a bot draws it (nearest first, at most 3 bots per zone)
      - a zone the team owns with an enemy within 15 m of it draws its nearest defenders
      - the rest fight as usual (hunting the nearest enemy)
    Per bot this becomes OBJECTIVE (x, y, z, r) for its step, which the existing zone-holding code already obeys."""
    CAP_S = 10.0

    def __init__(self, smap, nav, say):
        self.zones, self.say = [], say
        try:
            z_ = json.load(open(os.path.join(HERE, 'zones.json'))).get(MAP_KEY)
            self.zones = [list(z) for z in (z_ or [])]
        except (OSError, ValueError):
            pass
        if not self.zones and smap is not None and len(smap.spawns) >= 4:
            za, zb = smap.zones()
            ca = [sum(p[k] for p in za) / len(za) for k in range(3)]
            cb = [sum(p[k] for p in zb) / len(zb) for k in range(3)]
            pts = {'A': [ca[k] + 0.25 * (cb[k] - ca[k]) for k in range(3)], 'B': [(ca[k] + cb[k]) / 2 for k in range(3)],
                   'C': [cb[k] + 0.25 * (ca[k] - cb[k]) for k in range(3)]}
            traps_ = nav.traps() if isinstance(nav, FloorNav) else set()
            for n_, p_ in pts.items():
                if isinstance(nav, FloorNav) and nav.c:
                    # 16 Dec 08:30 (Control round 07:29: B and C landed in The Anomaly's pit at z -9.5, the run's top stuck
                    # hotspots): a zone centre only on well-walked floor - not a trap, not a stuck hotspot, 3+ walked links
                    k_ = min((k for k in nav.c if k not in traps_ and nav.bad.get(k, 0) < 20 and len(nav.links.get(k, ())) >= 3),
                             key=lambda k: math.dist(nav.c[k][:2], p_[:2]), default=None)
                    if k_ is not None:
                        p_ = nav.c[k_][:3]
                self.zones.append([n_, round(p_[0], 1), round(p_[1], 1), round(p_[2], 1), 6.0])
        self.owner = {z[0]: None for z in self.zones}
        self.prog = {z[0]: [None, 0.0] for z in self.zones}       # (team capturing, seconds)
        self.held_s = {0: 0.0, 1: 0.0}
        self.caps = {0: 0, 1: 0}
        self.assign, self._t, self._last = {}, 0.0, None
        self.time_in = {}
        say(f'brains: Control zones ({"zones.json" if self.zones and not smap else "auto"}): {self.zones}')

    def update(self, now, poses, team_of_):
        dt = min(0.5, now - self._last) if self._last else 0.0
        self._last = now
        for z in self.zones:
            n_, x_, y_, z_, r_ = z
            inside = {}
            for j, p in poses.items():
                # on the zone's
                # own floor only - 0.5 m below to 2.5 m above its height (a jump), not anything within 4 m
                if p is not None and zone_inside(p, x_, y_, z_, r_):
                    t_ = team_of_(j)
                    inside[t_] = inside.get(t_, 0) + 1
                    self.time_in[j] = self.time_in.get(j, 0.0) + dt
            if len(inside) == 1:
                t_ = next(iter(inside))
                if self.owner[n_] != t_:
                    pr = self.prog[n_]
                    if pr[0] != t_:
                        pr[0], pr[1] = t_, 0.0
                    pr[1] += dt * min(inside[t_], 3) / (2.0 if self.owner[n_] is not None else 1.0)
                    if pr[1] >= self.CAP_S:
                        self.owner[n_] = t_; pr[1] = 0.0; self.caps[t_] = self.caps.get(t_, 0) + 1
            for t_ in (0, 1):
                if self.owner[n_] == t_:
                    self.held_s[t_] = self.held_s.get(t_, 0.0) + dt
        if now - self._t < 2.0:
            return
        self._t = now
        self.assign = {}
        for team in (0, 1):
            mine = {j: p for j, p in poses.items() if p is not None and team_of_(j) == team}
            foes = [p for j, p in poses.items() if p is not None and team_of_(j) != team]
            load = {}
            for j, p in sorted(mine.items(), key=lambda jp: min((math.dist(jp[1][:2], z[1:3]) for z in self.zones), default=0)):
                best = None
                for z in self.zones:
                    n_ = z[0]; d_ = math.dist(p[:2], z[1:3])
                    if load.get(n_, 0) >= 3:
                        continue
                    if self.owner[n_] != team and d_ < 40:
                        sc_ = d_
                    elif self.owner[n_] == team and any(math.dist(f[:2], z[1:3]) < 15 for f in foes) and d_ < 30:
                        sc_ = d_ + 5
                    else:
                        continue
                    if best is None or sc_ < best[0]:
                        best = (sc_, z)
                if best:
                    self.assign[j] = best[1]; load[best[1][0]] = load.get(best[1][0], 0) + 1

    def goal(self, i):
        z = self.assign.get(i)
        return None if z is None else (z[1], z[2], z[3], z[4])

    def report(self):
        return (f'Control (simulated ownership): zones owned now {self.owner}; captures {self.caps}; zone-seconds held '
                f'{ {k: round(v) for k, v in self.held_s.items()} }; seconds inside a zone per player '
                f'{ {k: round(v) for k, v in sorted(self.time_in.items())} }')


def who_shot(brains, eid, now, window=0.6):
    """(raid, the game's own events read live): a hit on an enemy is one event that names only who was hit
    (tag 1, +0x7C is 0), and the bots shoot with your identity, so the event says "you or a bot". It is the bot's that had
    the trigger on that enemy last; with none of them on it, it was you (None). Until now a bot was credited only when an
    event about itself happened to come next: 41 of 173 shots in the Confluxes, 0 in a minute where Vex fell."""
    best = None
    for b in brains:
        t = b.fired_at.get(eid, -99.0)
        if now - t < window and (best is None or t > best[0]):
            best = (t, b)
    return best[1] if best else None


def enemy_hit(handle, at):
    """Which enemy an event is about: by its body's handle, an Oracle (no body, no handle known) by where it was hit."""
    for k, e in ENEMIES.items():
        if e.get('th') and e['th'] == handle:
            return k
    if at[0] != at[0] or abs(at[0]) + abs(at[1]) < 1.0:
        return None
    near = min(((math.dist(e['pos'], at), k) for k, e in ENEMIES.items() if e.get('type') == 'oracle'), default=None)
    return near[1] if near and near[0] < 2.5 else None


def fight_line(brains, now):
    """every 20 s with enemies about, what each bot did
    with them: how much of its time it had a target, saw it, had its gun on it, and the shots and damage that came of it."""
    out = []
    for b_ in brains:
        fs_ = dict(getattr(b_, 'fire_stats', None) or {})
        was_ = getattr(b_, '_fight_was', None) or ({}, 0)
        d_ = {k_: fs_.get(k_, 0) - was_[0].get(k_, 0) for k_ in ('target', 'seen', 'on', 'loaded')}
        n_, shots_ = max(1, d_['target']), b_.real_shots - was_[1]
        b_._fight_was = (fs_, b_.real_shots)
        why_, wh0_, tn_ = dict(getattr(b_, 'why', None) or {}), getattr(b_, '_why_was', None) or ({}, 0), getattr(b_, 'tgt_n', 0)
        b_._why_was = (why_, tn_)
        held_ = sorted(((v_ - wh0_[0].get(k_, 0), k_) for k_, v_ in why_.items()), reverse=True)
        held_ = ', '.join(f'{k_} {100 * v_ // n_}%' for v_, k_ in held_ if 100 * v_ // n_ >= 3)
        hits_ = [x_ for t_, x_ in [*getattr(b_, 'dmg_dealt', ()), *getattr(b_, 'dmg_pve', ())] if now - t_ < 20.0]
        direct_ = [c_ for t_, c_ in getattr(b_, 'shot_hits', ()) if now - t_ < 20.0]
        tg_ = getattr(b_, 'target', None)
        e_ = ENEMIES.get(tg_[0]) if tg_ and isinstance(tg_[0], tuple) else None
        at_ = ''
        if e_ and POSES.get(b_.i):
            nm_ = (RAID.name_of(e_) if RAID is not None else '') or str(tg_[0][1] if tg_[0][0] == 'o' else e_.get('type'))
            at_ = f' at {nm_} {math.dist(POSES[b_.i][:2], e_["pos"][:2]):.0f} m'
        out.append(f'bot {b_.i}{at_}: ' + (f'seen {100 * d_["seen"] // n_}%, on it {100 * d_["on"] // n_}%, {shots_} shots, {len(direct_) if direct_ or PVE else len(hits_)} hits{f", {sum(direct_)} critical" if direct_ else ""}, {sum(hits_):.0f} damage ({tn_ - wh0_[1]} targets in {n_} steps: {held_})'
                                           if d_['target'] else 'no target'))
    return 'brains: fight: ' + (f'(THE LOCK-ON IS OFF: {GOD_OFF[0]}) ' if GOD_OFF[0] else '') + '; '.join(out)


def hold_putbacks(game, act, brains, now, say):
    """a bot that makes no way to the place it has to hold is put on it."""
    # (VOG): a bot sent to hold a plate is not caught up to you, so one that cannot find its way there
    # (no nav mesh between two regions' tiles, a ledge it keeps missing) never arrives. 15 m+ from its spot with
    # no 2 m of progress in 20 s (not fighting near it, not reviving): it is put on its spot (the game's own
    # floor there when the rays answer). The coach marks it 'stuck'.
    for b_ in brains:
        try:
            sp_h = HOLD_JOB.get('spots', {}).get(b_.i)
            q_ = POSES.get(b_.i)
            if not sp_h or not q_ or getattr(b_, 'reviving', False) or \
                    (sp_h in HOLD_BOXES and q_[2] >= sp_h[2] - 2.0 and _in_box(q_, HOLD_BOXES[sp_h])):   # on its plate
                b_.hold_best = None
                continue
            d_h = math.dist(q_[:2], sp_h[:2])
            if RAID is not None and RAID.on and d_h < 4.0 and q_[2] < sp_h[2] - 2.0 and getattr(b_, 'put_on', (None, -99.0))[0] == sp_h \
                    and 1.0 < now - b_.put_on[1] < 15.0:
                RAID.fell_through(sp_h)                   # put there, and under it again: another place on that plate
                b_.put_on = (None, -99.0)
                continue
            if RAID is not None and RAID.on and d_h > 15.0:
                # the way to the right plate (212 m from the left one, 117 straight) leads away from it at first, and
                # after 8 s of that a bot that ran as it should was picked up and put there: what counts is the way still to go
                w_ = getattr(b_, 'hold_way', None)
                if w_ is None or w_[0] != sp_h or now - w_[2] > 1.0:
                    w_ = b_.hold_way = (sp_h, RAID.way(q_, sp_h), now)
                d_h = w_[1]
            # (a ring's 3 s count only while the bot does not get anywhere at all: the way round to a ledge
            # leads away from it at first)
            at_ = getattr(b_, 'hold_at', None)
            if at_ is None or math.dist(at_[:2], q_[:2]) > 2.0:
                b_.hold_at = at_ = q_
                if HOLD_WAIT.get(sp_h, 20.0) < 5.0:
                    b_.hold_best_t = now
            if getattr(b_, 'hold_spot', None) != sp_h or b_.hold_best is None or d_h < b_.hold_best - 2.0:
                b_.hold_spot, b_.hold_best, b_.hold_best_t = sp_h, d_h, now
                continue
            # or under / over it (bot 5 stood 4 m under the left plate): 2.5 m of height off counts too
            if (d_h < 15.0 and not (d_h > 4.0 or abs(q_[2] - sp_h[2]) > 5.5 or q_[2] < sp_h[2] - 2.0)) \
                    or now - b_.hold_best_t < HOLD_WAIT.get(sp_h, 20.0) or now - getattr(b_, 'catchup_at', -99.0) < min(15.0, HOLD_WAIT.get(sp_h, 20.0)):
                continue
            sp_r = ray_spot(act, sp_h) if RAY_SPAWN else None
            to_ = sp_r if sp_r is not None else (sp_h[0], sp_h[1], sp_h[2] + 0.5)
            import firetest as _fth
            _fth.teleport(game, b_.i, to_)
            b_.catchup_at, b_.hold_best, b_.hold_best_t = now, None, now
            b_.put_on = (sp_h, now)
            SC['hold_putbacks'] = SC.get('hold_putbacks', 0) + 1
            say(f'brains: bot {b_.i} made no way to its hold for {HOLD_WAIT.get(sp_h, 20.0):.0f} s ({d_h:.0f} m off, at '
                f'{[round(v_, 1) for v_ in q_[:3]]}): put on its spot {[round(v_, 1) for v_ in to_]}')
            # (no mark for a ledge nobody can walk up to, nor for a long way round: 300 m from the landing to the right plate)
            if COACH is not None and HOLD_WAIT.get(sp_h, 20.0) > 5.0 and not (RAID is not None and RAID.on and RAID.way(q_, sp_h) > 90.0):
                COACH.on_stuck(b_.i, now, q_)
        except Exception as e_:  # noqa: BLE001
            b_.catchup_at = now - min(15.0, HOLD_WAIT.get(HOLD_JOB.get('spots', {}).get(b_.i), 20.0)) + 1.0     # (again in a second)
            say(f'brains: hold put-back for bot {b_.i} failed: {e_}')


def put_all(game, puts, now, say):
    """[(bot, place, what to say)]: every one of them in the same tick, by the game's own thread (bodyops.py) while the brains' hook is in.
    One the game did not take (its body was out of the world for a moment) is asked for again a little later."""
    import bodyops as _bo
    import firetest as _ft
    ops_, why_ = _bo.of(game), {}
    if ops_ is not None:
        with ops_.together():
            for b_, to_, _ in puts:
                ops_.put(b_.i, to_)
        why_ = {i_: w_ for i_, w_ in ops_.last.items() if w_}
    else:
        for b_, to_, _ in puts:
            try:
                _ft.teleport(game, b_.i, to_)
            except OSError as e_:
                why_[b_.i] = str(e_)
    for b_, _, line_ in puts:
        if b_.i in why_:
            b_.put_wait = now + (0.1 if RAID is not None and RAID.soon(b_.i) else 1.0)
            b_.catchup_at = -99.0
            say(f'brains: bot {b_.i} not put: {_bo.WHY.get(why_[b_.i], why_[b_.i])}')
        else:
            say(line_)


def catch_ups(game, act, brains, now, say):
    """a bot too far from you for too long is put beside you; in the raid raid.py says who, when and where."""
    your_steps(POSES.get(0))
    if LEASH_M and WITH_YOU[0] and (POSES.get(0) or RAID is not None and RAID.on):
        you_, puts_ = POSES.get(0), []
        for b_ in brains:
            try:
                q_ = POSES.get(b_.i)
                if now < getattr(b_, 'put_wait', 0.0):
                    continue                       # the game did not take the last one a moment ago
                if not q_ or HOLD_JOB.get('spots', {}).get(b_.i):
                    b_.far_since = None
                    continue                       # a bot holding a plate stays on it
                # raid.py says who may be put beside you, and who must be at once (you were sent to
                # another time, you stand on the far side of the jump) - no mark for those
                put_ = RAID.catchup(b_.i, q_, now) if RAID is not None else None
                if put_ is False:
                    b_.far_since = None
                    continue
                if put_ is not None:
                    soon_ = RAID.soon(b_.i)                # (ten seconds to kill a Gorgon: none of them for waiting)
                    if now - getattr(b_, 'catchup_at', -99.0) < (0.7 if soon_ else 3.0):
                        continue
                    rad_ = put_[3] if len(put_) > 3 else 2.0           # (a fourth number: how far beside the place)
                    # (soon: raid.py asked for the floor there itself)
                    to_ = (put_[0], put_[1], put_[2] + 0.5) if soon_ else beside(act, put_, b_.i, rad_, you_, sure=rad_ == 0.0)
                    if to_ is None:
                        b_.catchup_at = now - 2.0              # (looked at again in a second)
                        continue
                    puts_.append((b_, to_, f'brains: bot {b_.i} goes with the raid: put at {[round(v_, 1) for v_ in put_[:3]]}'))
                    b_.catchup_at, b_.far_since = now, None
                    SC['raid_puts'] = SC.get('raid_puts', 0) + 1
                    continue
                if you_ is None:
                    continue
                if now - HOLD_JOB.get('since', {}).get(b_.i, -99.0) < 30.0:
                    b_.far_since = None
                    continue
                far_ = math.dist(q_[:2], you_[:2]) > CATCHUP_M or abs(q_[2] - you_[2]) > 12.0
                if not far_:
                    b_.far_since = None
                    continue
                if getattr(b_, 'far_since', None) is None:
                    b_.far_since = now
                if now - b_.far_since < 8.0 or now - getattr(b_, 'catchup_at', -99.0) < 15.0:
                    continue
                puts_.append((b_, beside(act, you_, b_.i, 2.5, you_), f'brains: bot {b_.i} was {math.dist(q_[:2], you_[:2]):.0f} m from you: put beside you'))
                b_.catchup_at, b_.far_since = now, None
                SC['catchups'] = SC.get('catchups', 0) + 1
                if COACH is not None and not (RAID is not None and RAID.on):      # (in the raid a way down or across is not wandering)
                    COACH.on_catchup(b_.i, now, q_)
            except Exception as e_:  # noqa: BLE001
                b_.put_wait = now + 1.0
                say(f'brains: catch-up for bot {b_.i} failed: {e_}')
        if puts_:
            try:
                put_all(game, puts_, now, say)
            except Exception as e_:  # noqa: BLE001
                say(f'brains: putting {[b_.i for b_, _, _ in puts_]} failed: {e_}')


def game_closed(game):
    """Has the emulator's process ended? (Closed in the middle of the raid, its last state stays "in the world" for good, and the brains
    went on for an hour: no bots in the next game.)"""
    try:
        return not game.p.alive()
    except (AttributeError, OSError):
        return False


def aim_again(memory):
    """What was learned about aiming at the game's enemies while the shots went over their heads (EYE_STAND) is thrown away, once."""
    if memory.get('_aim_rev') == 2:
        return
    for k_ in ('_weap2', '_aimz', '_weak'):
        memory.pop(k_, None)
    for w_ in memory.get('_habits', {}).values():
        for h_ in w_.values():
            if isinstance(h_, dict):
                h_.pop('look_w', None)
    memory['_aim_rev'] = 2


def run_team(game, bots, say, secs=60, hz=None, shot_every=0, shot_dir=None, shot_fn=None, watch=None):
    # 13 Dec 21:10: the aim error left at trigger pulls is the brain's own rate (25 Hz vs the game's 30) - the body
    # turns in one frame. 45 Hz by default (CB_HZ); the loop runs as fast as it can when it cannot keep up.
    hz = hz or float(os.environ.get('CB_HZ', '45'))
    try:
        memory = json.load(open(MEM))
    except (OSError, ValueError):
        memory = {}
    aim_again(memory)
    act = actions.Actions(game, bots)
    los_map, pent, pent_t, los_stat = [], {}, [0.0], [0, 0]
    brains = [Brain(game, i, act, memory.setdefault(str(i), {})) for i in bots]
    BOT_ORDER[:] = list(bots)
    if STRIKE_ROUTE:
        # the front at the start of a run = the furthest route point near any body (bots within 12 m, your
        # Guardian within 15 m), so a run started mid-strike (or with every bot dead) does not begin at point 0
        # YOUR place first - the nearest point of your path to your Guardian, within 15 m; the bots' places
        # count only with your Guardian off the path (a bot at a spawn spot near a later leg started the front far on)
        try:
            k0_ = None
            pz0_ = actions.pose(game, 0)
            if pz0_:
                k0_ = min(range(len(STRIKE_ROUTE)), key=lambda q_: math.dist(pz0_[0][:3], STRIKE_ROUTE[q_][:3]))
                if math.dist(pz0_[0][:3], STRIKE_ROUTE[k0_][:3]) >= 15.0:
                    k0_ = None
            if k0_ is not None:
                ROUTE_PROG[0] = max(ROUTE_PROG[0], k0_)
            else:
                for j_ in list(bots):
                    pz_ = actions.pose(game, j_)
                    if not pz_:
                        continue
                    k_ = min(range(len(STRIKE_ROUTE)), key=lambda q_: math.dist(pz_[0][:3], STRIKE_ROUTE[q_][:3]))
                    if math.dist(pz_[0][:3], STRIKE_ROUTE[k_][:3]) < 12.0:
                        ROUTE_PROG[0] = max(ROUTE_PROG[0], k_)
            say(f'brains: strike route: front starts at point {ROUTE_PROG[0]} of {len(STRIKE_ROUTE)}'
                f'{" (your place)" if k0_ is not None else ""}')
        except OSError:
            pass
    BRAINS[:] = brains                      # 16 Dec 10:30: teammates' state for target choice (cover a revive)
    # (BOT-DESIGN.md layer 2): the teacher watches every bot on a strike route (teacher.py)
    global TEACHER
    TEACHER = None
    if STRIKE_ROUTE:
        try:
            import sys as _sys
            import teacher as _teacher
            TEACHER = _teacher.Teacher(_sys.modules[__name__], say)

            def _putback(b_, spot_):
                # its own place on your path: real floor there (the game's rays) when they answer, else 0.5 m above
                # the point you stood on
                sp_ = ray_spot(act, spot_) if RAY_SPAWN else None
                to_ = sp_ if sp_ is not None else (spot_[0], spot_[1], spot_[2] + 0.5)
                import firetest as _ftp
                _ftp.teleport(game, b_.i, to_)
                return True
            TEACHER.putback = _putback
            say(f'brains: TEACHER on: scores every bot, helps stuck ones back to your path (put-backs '
                f'{"on" if TEACHER.putback_on else "off"}); log {TEACHER.path}')
        except Exception as e_:  # noqa: BLE001
            TEACHER = None
            say(f'brains: TEACHER did not start: {e_!r}')
    # with no route of yours the coach watches
    global COACH
    COACH = None
    if not STRIKE_ROUTE and FOLLOW:
        try:
            import sys as _sysc
            import coach as _coach
            COACH = _coach.Coach(_sysc.modules[__name__], say, memory, MAP_KEY, leash=LEASH_M)
            say(f'brains: COACH on ({MAP_KEY}): stars and marks become habits per bot; log {COACH.path}')
            global TRACK
            TRACK = str(COACH.path).replace('coach-', 'bots-') if 'coach-' in str(COACH.path) else None
        except Exception as e_:  # noqa: BLE001
            COACH = None
            say(f'brains: COACH did not start: {e_!r}')
    # the raid sense
    global RAID
    RAID = None
    if not STRIKE_ROUTE and FOLLOW:
        try:
            import sys as _sysr
            import raid as _raid
            if MAP_KEY in _raid.WORLDS:
                RAID = _raid.Raid(_sysr.modules[__name__], say, MAP_KEY)
                if RAID.obj and RAID.vol:
                    say(f'brains: RAID sense on ({MAP_KEY}): {len(RAID.obj)} places, {len(RAID.vol)} volumes, {len(RAID.names)} squads by name')
                else:                                 # (raid/raid_places.py makes them; without them it could give nobody a job)
                    RAID = None
                    say(f'brains: no places for {MAP_KEY}: the bots stay with you and hold its plates, as in any other place')
        except Exception as e_:  # noqa: BLE001
            RAID = None
            say(f'brains: RAID sense did not start: {e_!r}')
    for b in brains:
        act.set(b.i, [(0x70, 0.0)])
    act.install()
    act.p.write(act.data, b'\x01')
    global GODAIM
    GODAIM = None
    if GOD_ON or EYE_TICK:
        try:
            import godaim
            GODAIM = godaim.GodAim(game, act); GODAIM.install(); GOD_OFF[0] = None
            GOD_EYE[0] = EYE_STAND
            say(f'brains: god aim on (in-game aim every tick; eye {GOD_EYE[0]:.2f} m, yours at this moment {godaim.eye_height(game):.2f}; aim {GOD_AIM_Z} m, lead {GOD_LEAD} s)')
        except Exception as e_:  # noqa: BLE001
            GODAIM = None
            GOD_OFF[0] = str(e_)
            say(f'brains: !!! THE LOCK-ON IS OFF ({e_}): the bots aim from outside, slowly, and will miss. This needs a look')
    try:                                   # 01:45 the 0x7D6737 crash guard (guard7d.py), once per game
        import guard7d
        guard7d.install(game, say)
        import guard829                    # 05:35 the 0x8293A0 crash guard
        guard829.install(game, say)
        import guardbe10                   # 09:40 the 0x82BE57 crash guard (same corrupt update, next call)
        guardbe10.install(game, say)
        import guard65b                    # 13 Dec 21:25 the 0x65B7F2 crash guard (null object after a bot rebuild)
        guard65b.install(game, say)
        import guard5f5                    # the 0x5F50C3 crash guard: an ability of a bot, and the record only the player has
        guard5f5.install(game, say)
        import guard65c                    # 13 Dec 23:45 the 0x65BDDC crash, only on its own path (guard65a was too wide)
        guard65c.install(game, say)
        import guard7de                    # 13 Dec 23:20 the 0x7DE8EF crash (stale object/index after rebuilds)
        guard7de.install(game, say)
        import guard82b                    # 14 Dec 00:35 the 0x82BEB7 crash (garbage handle in a replicated update)
        guard82b.install(game, say)
        import guard2fa                    # 14 Dec 04:55 the 0x2FA309 crash (absent table entry, PvE mission after kills)
        guard2fa.install(game, say)
        import guard13d                    # 14 Dec 06:05 the 0x13D203 crash (vector getter on a stale entry, PvE + supers)
        guard13d.install(game, say)
        import guardcac                    # the 0xCAC832 crash (a body with no type leaves the world, raid, area change)
        guardcac.install(game, say)
    except Exception as e_:
        say(f'guard 0x7D6737: not installed ({e_})')
        guardcac = None
    if os.environ.get('CB_CRASHCATCH') == '1':           # who called whom, kept when it ends (what it keeps is the game's memory)
        try:
            import crashcatch
            crashcatch.start(game, act, say)
        except Exception as e_:  # noqa: BLE001
            say(f'brains: the crash catcher did not start: {e_!r}')
    log, t0, last_shot, k = [], time.time(), time.time(), 0
    dead_since, respawns = {}, {}
    no_spot = {}                    # bot -> when there was no place for it: the others go first then
    gap = rebuild_gap(len(brains))
    last_pose = {}
    # game teams (14:45): the disposition test 0x1D9CE0 reads a team byte per player; you are 0, bots start at
    # -1 (no team). Bots get the game team that matches team_of, so the game itself sorts friend from foe.
    game_teams = not os.path.exists(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'teams.off'))

    team_writes, damage_done, damage_try, guns_done = {}, {}, {}, {}

    def gun_team(i, body, t_):
        """The gun in its hands has its own record of whose damage it does (firetest.damage_owner): the same team as the body, once
        for every gun it takes into its hands."""
        try:
            g_ = firetest.held_entity(game, i)
        except OSError:
            return
        k_ = (i, body, g_)
        n_, t0_ = guns_done.get(k_, (0, -99.0))
        if n_ >= 3 or time.time() - t0_ < 2.0:
            return
        try:
            c_, _, ready_, was_ = firetest.damage_owner(game, g_)
        except OSError as e_:
            guns_done[k_] = (n_ + 1, time.time())
            SC['gun_no_owner'] = SC.get('gun_no_owner', 0) + 1
            if SC['gun_no_owner'] <= 2:
                say(f'brains: bot {i}: its gun has no damage record of its own ({e_})')
            return
        if not ready_:
            return
        guns_done[k_] = (n_ + 1, time.time())
        if was_ == t_:
            guns_done[k_] = (9, time.time())
            SC['gun_team_right'] = SC.get('gun_team_right', 0) + 1
            return
        try:
            if firetest.set_damage_team(game, i, t_, say, call=act.call, entity=g_, what="its gun's damage"):
                guns_done[k_] = (9, time.time())
                SC['gun_team_set'] = SC.get('gun_team_set', 0) + 1
        except Exception as e_:  # noqa: BLE001
            SC['gun_team_err'] = SC.get('gun_team_err', 0) + 1
            if SC['gun_team_err'] <= 3:
                say(f"brains: bot {i}: the team of its gun's damage was not set ({e_!r})")

    def apply_teams():
        if not game_teams:
            return
        try:
            YOUR_BYTE[0] = game.p.u(firetest.body_team_slot(game, 0), 'B')
        except Exception:  # noqa: BLE001 (you are down)
            pass
        for b_ in brains:
            try:
                t_ = game_team(team_of(b_.i), YOUR_BYTE[0])
                if FOLLOW:   # 06:00 strike: YOUR own team byte here (not 0 as in Crucible: team 0 showed as enemies)
                    t_ = game.p.u(firetest.body_team_slot(game, 0), 'B')
                if firetest.set_body_team(game, b_.i, t_):
                    team_writes[b_.i] = team_writes.get(b_.i, 0) + 1
                    if team_writes[b_.i] <= 3:
                        say(f'brains: bot {b_.i} body on game team {t_}')
                # and what its damage goes out with, once for every new body (firetest.set_damage_team: until then
                # a bot's shots and grenades are nobody's: they hurt teammates and you)
                if damage_teams():
                    h_ = game.p.u(firetest._team_obj(game, b_.i) + 0x54, 'I')
                    if h_ != 0xFFFFFFFF and damage_done.get(b_.i) != h_:
                        # (a body gets three tries, two seconds apart: every one runs a few lines in the game's own thread)
                        k_ = (b_.i, h_)
                        n_, t0_ = damage_try.get(k_, (0, -99.0))
                        if n_ >= 3 or time.time() - t0_ < 2.0:
                            continue
                        try:
                            if firetest.damage_team(game, b_.i)[2]:              # (it is awake: its record is filled)
                                damage_try[k_] = (n_ + 1, time.time())
                            if firetest.set_damage_team(game, b_.i, t_, say, call=act.call):
                                damage_done[b_.i] = h_
                        except Exception as e_:  # noqa: BLE001
                            SC['damage_team_err'] = SC.get('damage_team_err', 0) + 1
                            if SC['damage_team_err'] <= 3:
                                say(f'brains: bot {b_.i}: its damage team was not set ({e_!r})')
                    elif h_ != 0xFFFFFFFF:
                        gun_team(b_.i, h_, t_)
            except OSError:
                pass
    last_rebuild, relocal = [0.0], {}

    # The game keeps an object's team
    # in TWO places: the byte per object index (firetest TEAM_ARRAY_PTR, 0x1DA870 - what apply_teams writes) and the
    # object's team component (+0x30 beside its handle at +0x2C; 0x1DA0F0 sets both, 0x1DA0E0 reads the component). Our
    # bodies are built with no team (-1) and only the byte is set afterwards, so what a bot's ability spawns (the
    # Shadowshot anchor and its tether) can come out with no team, and "no team" (0x1D9CE0 answer 2) is not a friend.
    # For 10 s after a bot presses its super, every object whose byte turns -1 is given your team, and every change is
    # logged (the first 3 casts), so the next run shows what the tether really gets.
    st_arr = {'prev': None, 'until': 0.0, 'logged': 0, 'fixed': 0}

    def super_teams(now_):
        # not where a body's damage has its team (damage_teams). It wrote your team over every object
        # slot that had just lost its own, so a Vex made in such a slot began as yours: its damage record is filled from that
        # byte as it wakes (0x512F60), and a Vex of your side cannot be hurt by you.
        if not game_teams or damage_teams():
            return
        # a grenade throw opens the same window as a super (its
        # projectile and its area are objects the throw spawns, built with no team like the tether)
        if any(now_ - getattr(b_, 'super_pressed_at', -99.0) < 1.0 or now_ - (getattr(b_, 'grenade_until', 0.0) - 0.35) < 1.0
               for b_ in brains):
            if now_ > st_arr['until']:
                st_arr['logged'] += 1
            st_arr['until'] = now_ + 10.0
        if now_ > st_arr['until'] and st_arr['prev'] is not None and int(now_ * 10) % 10:
            return                   # outside a cast window: one snapshot a second
        try:
            base_ = game.p.u(game.base + firetest.TEAM_ARRAY_PTR, 'Q')
            cur_ = game.p.read(base_, 0x5DC)
            mine_ = game.p.u(firetest.body_team_slot(game, 0), 'b')
        except OSError:
            return
        prev_ = st_arr['prev']
        st_arr['prev'] = cur_
        if prev_ is None or now_ > st_arr['until']:
            return
        ch_ = [(i_, struct.unpack('b', prev_[i_:i_ + 1])[0], struct.unpack('b', cur_[i_:i_ + 1])[0])
               for i_ in range(0x5DC) if prev_[i_] != cur_[i_]]
        for i_, a_, b_v in ch_:
            if b_v == -1:
                game.p.write(base_ + i_, bytes([mine_ & 0xFF]))
                st_arr['fixed'] += 1
        if ch_ and st_arr['logged'] <= 3:
            say(f'brains: super team watch: object team bytes changed {[(hex(i_), a_, b_v) for i_, a_, b_v in ch_][:12]}'
                f' (you {mine_}); no-team ones set to yours, {st_arr["fixed"]} so far')
    trap_since, trap_from = {}, {}
    import spawnmap
    smap = spawnmap.SpawnMap(MAP_KEY)
    global NAV, CONTROL, OBJECTIVE
    mesh_ = os.path.join(HERE, 'navmesh-factory.json' if MAP_KEY == 'default' else f'navmesh-{MAP_KEY}.json')
    try:
        # brainsrun already built this mesh for the route's gap
        # fills (~35 s for the strike's 3.8 MB mesh) and this built it a second time (35 s more): reuse it
        NAV = (NAV_CACHE.get(os.path.normcase(os.path.abspath(mesh_))) or game_nav(mesh_)) if os.path.exists(mesh_) else None
        if NAV:
            say(f'brains: the game\'s own nav mesh: {len(NAV.c)} polygons')
    except Exception as exc:  # noqa: BLE001
        say(f'brains: nav mesh failed ({exc}); walked floor instead')
        NAV = None
    if NAV is None:
        NAV = FloorNav(smap.floor, MAP_KEY)
        say(f'brains: floor nav over {len(NAV.c)} walked cells, {sum(len(v) for v in NAV.links.values())} walked links (learning live); '
            f'{NAV.dropped_climbs} unconfirmed climbs over DJ_REACH dropped, {len(NAV.climbs)} confirmed; '
            f'moving floor cells (B16a, not routed): {len(NAV.moving)}; '
            f'by whom (B17): {sum(1 for w in NAV.climb_by.values() if w["bot"])} by bots, '
            f'{sum(1 for w in NAV.climb_by.values() if w["you"] and not w["bot"])} only by you; bot climbs by move '
            f'{ {h: sum(w.get("how_" + h, 0) for w in NAV.climb_by.values()) for h in ("walk", "jump", "double")} }'
            f'{" (not offered to bots)" if NAV_BOTCLIMBS else ""}')
    CONTROL = ControlZones(smap, NAV, say) if os.environ.get('CB_CONTROL', '').strip().lower() not in ('', '0', 'off', 'no') else None   # 16 Dec (B8): '0' was on
    if isinstance(NAV, FloorNav):
        def _spawn_ok(xyz, nav=NAV):
            k_ = nav.cell(xyz)
            return k_ in nav.c and abs(nav.c[k_][2] - xyz[2]) < 0.6 and k_ not in nav.traps() \
                and len(nav.links.get(k_, ())) >= 3 and nav.bad.get(k_, 0) < 20 \
                and (len(nav.you) < 30 or any(math.dist(nav.c[y_][:3], xyz[:3]) < 6.0 for y_ in nav.you))
            # chronic stuck cells (20+ events, e.g. City Defense (15..19,
            # -13..-11) at z 2.5-4.5 with up to 1,300) are where bodies end up inside/under geometry - never a spawn
        SPAWN_OK[0] = _spawn_ok
        smap.valid_fn = _spawn_ok               # 16 Dec 02:15: no respawns inside terrain (see spawnmap.candidates)
    learner = Learner(memory, '_learn_pve' if PVE_ONLY else '_learn')
    AIMCAL.bind(memory)
    global WRANGE, WAIM
    WRANGE = memory.setdefault('_wrange', {})
    WAIM = memory.setdefault('_waim', {})
    global KNIFE, JUMPS
    KNIFE = memory.setdefault('_knife', {'cd': 30.0})
    JUMPS = memory.setdefault('_jumps', {})
    RUN_T0[0] = time.time()
    # 05:30: with crucible_match off your character is not respawned; after a PvE test killed it, the next 10-min run
    # rebuilt nothing (60 'respawn failed'). No body for you for 10 s -> stop at once (overnight.py restarts the game)
    if not FOLLOW:
        # 14 Dec 21:15: in a Crucible match you only get a body once the match starts, and it starts only when enough
        # players joined - so the bots join FIRST, then the brains wait for you up to 3 min (21:05: they quit after 10 s
        # while you were still on the Skirmish card, the bots never joined and the match sat in its lobby)
        if _control_file():
            try:
                match_join(bots, say)
                JOINED_EARLY[0] = True
            except Exception as e_:  # noqa: BLE001
                say(f'brains: early match join not written ({e_})')
        t_w = time.time()
        while time.time() - t_w < (180.0 if _control_file() else 10.0):
            try:
                if actions.pose(game, 0):
                    break
            except OSError:
                pass
            time.sleep(0.5)
        else:
            say('brains: WORLD BROKEN: your character has no body (not respawned); stopping this run')
            try:
                act.off(); act.uninstall()
            except Exception:  # noqa: BLE001
                pass
            return
    say(f'brains: eboot base {game.base:#x} (a crash rip minus this = the eboot offset)')
    if SPARE_YOU:
        say('brains: CB_SPARE_YOU: you are left out of the bots\' targets (unattended run)')     # 04:05: crashes need it
    global HP_VERIFY, AIRSTAT
    HP_VERIFY = memory.setdefault('_hp_verify', {})
    AIRSTAT = memory.setdefault('_air', [0, 0, 0, 0])
    global CRIT_CROUCH, CRIT_OFF
    CRIT_CROUCH = memory.setdefault('_crit_crouch', [0, 0.0])
    global HOT_CELLS
    mk_ = str(len(getattr(getattr(NAV, 'nm', None), 'polys', None) or [])) if NAV is not None else 'none'
    HOT_CELLS = memory.setdefault('_hot_cells', {}).setdefault(mk_, {})     # per map (its nav-mesh polygon count)
    CRIT_OFF = memory.setdefault('_crit_off', {})
    if not isinstance(CRIT_OFF, dict):
        CRIT_OFF = memory['_crit_off'] = {}
    WEAP.bind(memory)
    AIMZ.bind(memory)
    WEAK.bind(memory)
    for et_, hs_ in memory.get('_enemy_crit', {}).items():
        ENEMY_CRIT[et_] = list(hs_)
    enemy_last_hit, enemy_kills, enemy_hits, last_enemies = {}, {}, {}, [0.0]
    unmatched, tag1_n, u_v_ = [], [0], 0
    by_index = {b_.i: b_ for b_ in brains}
    tap = None
    try:
        import dmghook
        tap = dmghook.DamageTap(game); tap.install()
        say('brains: damage tap in (the game reports every hit: attacker, victim, where, precision)')
    except Exception as exc:  # noqa: BLE001
        say(f'brains: damage tap failed: {exc}')
        tap = None
    hit_stats, pending, biped_of = {}, None, {}
    last_biped = [0.0]
    for b_ in brains:
        learner.start(b_, time.time())
    alive_prev = {}
    import firetest
    spread_drop = {}     # 07:15 (13 Dec): bots dropped to spread them at the start are placements, not deaths: not reported
    # not on a strike route
    if SPREAD_AT_START and len(smap.spawns) >= 4 and not STRIKE_ROUTE:
        at_ = {}
        for i_ in [0] + [b_.i for b_ in brains]:
            try:
                got_ = actions.pose(game, i_)
                at_[i_] = got_[0] if got_ else None
            except Exception:  # noqa: BLE001
                at_[i_] = None
        go_ = set(in_the_way(at_, team_of))
        say(f'brains: {len(go_)} of the bots begin in somebody\'s way, and come back at one of {len(smap.spawns)} spawn points')
        for b_ in brains:                  # (22:20: never every body at once: whoever is not in the way stays)
            if b_.i not in go_:
                continue
            try:
                firetest.drop(game, b_.i)
                spread_drop[b_.i] = time.time()
            except Exception:  # noqa: BLE001
                pass
    kills_by = {}
    you_fired = [0.0]
    p0_state = [None]
    act_seen = {}
    ammo_log = []
    p0_log = open(os.path.join(HERE, 'p0flags.log'), 'a')
    poses = {}
    sup_scan, sup_prev, sup_drop = [0.0], {}, {}
    flag_seen = {}
    say(f'brains: death flags at start (+{DEAD_FLAG:#x}): ' + str({i: hex(dead_flag(game, i)) for i in [0] + list(bots)}))
    ammo_cache, last_refill = {}, 0.0      # bot -> (unit handle, ammo slots); refilled every 3 s (08:59: they ran dry)
    import firetest
    ctl = os.path.join(HERE, 'brain-control.txt')     # write 'stop' into it to end a run early
    _state_check = [0.0, None, _game_log()[2]]
    _drops, _teardown = [], [0.0]
    try:
        if not JOINED_EARLY[0]:
            match_join(bots, say)
    except Exception as e_:  # noqa: BLE001
        say(f'brains: match join not written ({e_})')
    open(ctl, 'w').write('run')
    try:
        while time.time() - t0 < secs:
            now = time.time()
            SC['loops'] = SC.get('loops', 0) + 1
            try:
                # 21:50: the control file sits in a cloud-synced folder; it was opened every loop
                if now >= getattr(run_team, '_ctl_at', 0) and (setattr(run_team, '_ctl_at', now + 1.0) or True) \
                        and open(ctl).read().strip().lower() == 'stop':
                    say('brains: stop requested (brain-control.txt)')
                    open(ctl, 'w').write('run')
                    break
                if now >= getattr(run_team, '_alive_at', 0.0):
                    run_team._alive_at = now + 3.0
                    if game_closed(game):
                        say('brains: the game is closed: brains stop')
                        break
                # 03:00 (13 Dec): you left the map (orbit, results, inactivity): the bots have no world. Rebuilding
                # them then made salt-less bodies (handle 0xN), which crashed the game before. Stop the brains.
                if now >= _state_check[0]:
                    _state_check[0] = now + 2.0
                    st_, _, loads_ = _game_log()
                    if loads_ != _state_check[2]:
                        say('brains: you left the map, and are in another (or back): brains stop')
                        break
                    if st_ is not None and st_ != 'activity:in_world':
                        if _state_check[1] is None:
                            _state_check[1] = now
                        elif now - _state_check[1] > 6.0:
                            say(f'brains: you left the map ({st_}): brains stop')
                            break
                    else:
                        _state_check[1] = None
            except OSError:
                pass
            if watch is not None:
                try:
                    watch.tick(now)
                except Exception:  # noqa: BLE001
                    pass
            super_teams(now)
            if now - last_refill > 1.0:
                apply_teams()            # ammo: bots run dry (this activity only refills yours)
                last_refill = now
                if int(now - t0) % 10 == 0:
                    if guardcac is not None:
                        guardcac.news(game, say)
                    ammo_row = {}
                    for b_ in brains:
                        try:
                            w_ = firetest.held_weapon(game, b_.i)
                            ammo_row[b_.i] = (game.p.u(w_ + firetest.RESERVE, 'i'), game.p.u(w_ + firetest.MAGAZINE, 'i'))
                        except OSError:
                            ammo_row[b_.i] = None
                    ammo_log.append((round(now - t0), ammo_row))
                for b in brains:
                    # strikes run on the game's own special and heavy ammo. The primary is topped up: bots do not
                    # walk over ammo drops yet, and after three runs their primaries were empty (0 real shots from 497
                    # pulls). In D1 primary ammo is near-endless from drops; special/heavy pickups are a TODO (ISSUES N31).
                    if REAL_AMMO and getattr(b, 'cur_slot', 0) != 0:
                        continue
                    try:
                        firetest.refill(game, b.i, heavy=(now < b.heavy_until) and not UNLIMITED)
                    except Exception:  # noqa: BLE001  (dead / no body right now)
                        pass
            # dead bots: after 6 s without a body, build a new one (the hook site is shared, so the actions hook
            # comes out for the call and goes back in after)
            try:
                fl0 = game.p.u(game.base + actions.UPDATE + 0x20 + 4, 'I')
                if fl0 & FIRE:
                    you_fired[0] = now
                a0 = game.p.read(game.base + actions.UPDATE + 0x20, 0xE0)
                old0 = p0_state[0]
                p0_state[0] = a0
                if old0 is not None:         # your inputs, always recorded: every small-int field that changed
                    ch = []
                    for off_ in range(0, 0xE0, 4):
                        if off_ in (8, 0xC, 0x20, 0x24, 0x70, 0xA0, 0xA4, 0xA8, 0xAC):
                            continue
                        v0_, v1_ = struct.unpack_from('<I', old0, off_)[0], struct.unpack_from('<I', a0, off_)[0]
                        if v0_ != v1_ and (off_ == 4 or (v0_ < 0x10000 or v0_ == 0xFFFFFFFF) and (v1_ < 0x10000 or v1_ == 0xFFFFFFFF)):
                            ch.append(f'+{off_:#x}:{v0_:#x}->{v1_:#x}')
                    if ch:
                        p0_log.write(f'{time.strftime("%H:%M:%S")} {now % 1000:.2f} ' + ' '.join(ch) + '\n'); p0_log.flush()
            except OSError:
                pass
            # who is alive; deaths -> kill credit; floor and native spawns -> the spawn map
            poses = {}
            for j in range(0, max(bots) + 1):
                try:
                    pz_ = actions.pose(game, j)
                    poses[j] = pz_[0] if pz_ else None
                except OSError:
                    poses[j] = None
            POSES.clear(); POSES.update(poses)
            last_pose.update({j_: p_ for j_, p_ in poses.items() if p_ is not None})
            # 13:50: who has a super out (its charge fell from full to under half and stayed there 1 s): bots run from it
            # 15 Dec 23:58: off with SUPER_BYTE - +0x5C90 is not the super charge (it drops to 0 when the GHOST comes
            # out, usersuper.py), so 'super out -> run from it' made bots flee from Ghosts for 11 s
            if SUPER_BYTE and now - sup_scan[0] > 0.5:
                sup_scan[0] = now
                for j_, p_ in poses.items():
                    if p_ is None:
                        continue
                    try:
                        c_ = struct.unpack('<f', game.p.read(body_object(game, j_) + SUPER_CHARGE, 4))[0]
                    except (OSError, struct.error):
                        continue
                    if not (c_ == c_):
                        continue
                    pv_ = sup_prev.get(j_)
                    if pv_ is not None and pv_ >= 0.99 and c_ < 0.5:
                        sup_drop[j_] = now
                    # 14:20: the charge also blinks full -> 0 -> full without a cast (22:05 note); 1 s was not enough
                    # (evade took 25-41 s per bot in 4 min). A cast keeps it under 0.2 for 3 s.
                    if j_ in sup_drop and c_ < 0.2 and now - sup_drop[j_] >= 3.0:
                        SUPER_ACTIVE[j_] = sup_drop.pop(j_) + 11.0
                        say(f'brains: player {j_} has a super out: enemies run from it')
                    elif c_ >= 0.2:
                        sup_drop.pop(j_, None)
                    sup_prev[j_] = c_
            # 13 Dec 11:10: where YOU are aiming (your body's real look, unit +0x150), for the bots' jukes
            try:
                _, uh0_ = actions.unit_record(game, 0)
                import goto as _g0
                P0_AIM[0] = (poses.get(0), struct.unpack('<3f', game.p.read(_g0._object(game.p, game.base, uh0_) + 0x150, 12)),
                             GOD_EYE[0])
            except (OSError, struct.error):
                P0_AIM[0] = None
            try:
                yaw0_ = struct.unpack('<f', game.p.read(game.base + actions.UPDATE + 0x20 + 8, 4))[0]
            except OSError:
                yaw0_ = None
            smap.observe(now, poses, yaw0_, team_of)
            if isinstance(NAV, FloorNav):
                # 16 Dec 11:58 (B17 step 2): how each bot moved - its own jump plan (jump_t0 / jump_double, climb())
                how_ = {}
                for b_ in brains:
                    t0_ = getattr(b_, 'jump_t0', None)
                    how_[b_.i] = ('double' if getattr(b_, 'jump_double', False) else 'jump') if t0_ and now - t0_ < 1.5 else 'walk'
                NAV.observe(now, poses, how_)
            # the nearest bot also goes and holds the use, in solo runs too; whichever finishes first counts
            # with you playing,
            # the uses are yours - the bots' reported use (a server-side mark, not a client interaction) is solo runs only
            # the nearest bot
            # now does the armed use with you playing too (bot_use: it walks to the recorded spot, holds, and reports
            # its use to the script runner). Your Guardian is never sent (use_interaction) while you play.
            if STRIKE_ROUTE and script_use_waiting() and (not WITH_YOU[0] or os.environ.get('CB_BOT_USES', '1') == '1'):
                if not WITH_YOU[0]:
                    use_interaction(say)
                bot_use(say, brains, now)
            elif STRIKE_ROUTE and USE_JOB.get('bot') is not None:
                USE_JOB.update(bot=None, held=0.0)
            if RAID is not None:
                try:
                    RAID.tick(brains, POSES, now)
                    raid_aims(game)
                except Exception as e_:  # noqa: BLE001
                    say(f'raid: {type(e_).__name__}: {e_}')
            if PVE:
                try:
                    write_poses(now)
                    hold_update(say, brains, now)
                except Exception as e_:  # noqa: BLE001
                    say(f'holds: {e_}')
            if STRIKE_ROUTE and script_waiting():
                stuck_wait_(None)       # also while every bot is hunting (route_goal is only asked when roaming)
            # One bot kept up while another lagged far behind (teacher log: bot 1 at point 336, bot 2 at 164): a bot 40+ points (about
            # 120 m) behind the front that has not seen an enemy for 10 s is put back on your path 3 points behind the
            # front, once per 20 s per bot (bots may cheat; the teacher's put-back only ever returns a bot to its OWN place)
            # In an arena (LEASH_M set) a bot more than CATCHUP_M from you for 8 s is put beside you (bots may cheat). The live
            # game teleports players out of the enemy rooms (its hop-ons); ours does not yet, and the rooms' doors close
            # at the round's end. Once per 15 s per bot; never onto you (2.5 m to the side).
            catch_ups(game, act, brains, now, say)
            hold_putbacks(game, act, brains, now, say)
            if STRIKE_ROUTE and TEACHER is not None and getattr(TEACHER, 'putback', None) and TEACHER.putback_on:
                for b_ in brains:
                    try:
                        if not POSES.get(b_.i) or now - getattr(b_, 'regroup_at', -99.0) < 20.0:
                            continue
                        k_b = getattr(b_, 'rk', None)
                        if k_b is None or ROUTE_PROG[0] - k_b < 40 or now - getattr(b_, 'seen_last_t', -99.0) < 10.0:
                            continue
                        to_k = max(0, ROUTE_PROG[0] - 3)
                        if TEACHER.putback(b_, STRIKE_ROUTE[to_k]):
                            b_.regroup_at = now
                            b_.rk, b_.rk_pos = to_k, tuple(STRIKE_ROUTE[to_k][:3])
                            SC['regroups'] = SC.get('regroups', 0) + 1
                            say(f'brains: bot {b_.i} was {ROUTE_PROG[0] - k_b} points behind the front: put back at point {to_k}')
                    except Exception:  # noqa: BLE001
                        pass
            if STRIKE_ROUTE and LAB_AIDS:
                # a bot that has
                # moved under 3 m in 40 s, not in a fight, is put on the route front (LAB rescue for unattended runs;
                # every rescue is logged with where it was stuck, for the nav fixes)
                for b_ in brains:
                    q_ = poses.get(b_.i)
                    if q_ is None:
                        RESCUE_T.pop(b_.i, None); continue
                    r_ = RESCUE_T.get(b_.i)
                    if r_ is None or math.dist(r_[1][:2], q_[:2]) > 7.0:     # 3 m -> 7 m (they jitter in a pocket)
                        RESCUE_T[b_.i] = (now, tuple(q_[:3])); continue
                    if now - r_[0] > 40.0 and b_.state != 'fight':
                        fp_ = STRIKE_ROUTE[min(ROUTE_PROG[0] + 1, len(STRIKE_ROUTE) - 1)]
                        if poses.get(0) is not None and math.dist(fp_[:2], poses[0][:2]) > 60.0:
                            fp_ = poses[0]
                        try:
                            firetest.teleport(game, b_.i, (fp_[0], fp_[1], fp_[2] + 0.5))
                            SC['rescues'] = SC.get('rescues', 0) + 1
                            RESCUE_LOG.append((round(now - RUN_T0[0], 1), b_.i, [round(v, 1) for v in r_[1]]))
                            del RESCUE_LOG[:-200]
                        except OSError:
                            pass
                        RESCUE_T[b_.i] = (now, tuple(fp_[:3]))
            # when the phase has not
            # changed for 75 s with no squad waited on and no use armed, your Guardian is stepped again from where the
            # phase began up to the front (every point, 0.25 s each), through the volumes armed since. Once per 90 s.
            if STRIKE_ROUTE and not WITH_YOU[0] and TAIL_K[0] is not None:
                ph_ = current_phase()
                if ph_ != PHASE_AT[0]:
                    PHASE_AT[:3] = [ph_, now, ROUTE_PROG[0]]
                elif now - PHASE_AT[1] > 75 and now - PHASE_AT[3] > 90 and not script_waiting() and not script_use_waiting() \
                        and TAIL_K[0] - PHASE_AT[2] > 5:
                    say(f'brains: phase {ph_} unchanged {now - PHASE_AT[1]:.0f} s with nothing waited on: your Guardian walks '
                        f'the phase again from point {PHASE_AT[2]} to {TAIL_K[0]}')
                    TAIL_K[0] = max(0, PHASE_AT[2] - 2)
                    PHASE_AT[3] = now
                    SC['phase_sweeps'] = SC.get('phase_sweeps', 0) + 1
            if STRIKE_ROUTE and not WITH_YOU[0] and poses.get(0) is not None and now - TAIL_T[0] > 0.25 and time.time() > TAIL_HOLD[0]:
                # keep YOUR Guardian 1 route point behind the front. The encounters start when you enter
                # their trigger volumes (bots standing in them do not count: 10 bots stood in phase00's box for minutes,
                # still phase00), so you are stepped through EVERY route point (one per 0.25 s), never hopped past one
                TAIL_T[0] = now
                if TAIL_K[0] is None:
                    TAIL_K[0] = min(range(len(STRIKE_ROUTE)), key=lambda q_: math.dist(poses[0][:2], STRIKE_ROUTE[q_][:2]))
                    try:
                        import goto as _gt0
                        _gt0.move_player_to(game, STRIKE_ROUTE[TAIL_K[0]])
                    except Exception:  # noqa: BLE001
                        pass
                elif TAIL_K[0] < ROUTE_PROG[0] - 1:
                    TAIL_K[0] += 1
                    try:
                        import goto as _gt0          # the local player's own move (helper not in this folder yet)
                        _gt0.move_player_to(game, STRIKE_ROUTE[TAIL_K[0]])
                        SC['tail_hops'] = SC.get('tail_hops', 0) + 1
                    except Exception:  # noqa: BLE001
                        pass
            if FOLLOW or (REVIVE_MODE and os.environ.get('CB_MODE')):       # (B25): in Skirmish and the like too, your side's
                try:
                    you_down_update(now, poses, bots if FOLLOW else [j for j in bots if team_of(j) == team_of(0)], say)
                except Exception as e_:  # noqa: BLE001
                    SC['you_down_err'] = SC.get('you_down_err', 0) + 1
                    if SC['you_down_err'] == 1:
                        say(f'brains: getting you up failed: {e_!r}')
            for j, xyz in poses.items():
                was = alive_prev.get(j)
                alive_prev[j] = xyz is not None
                if was and xyz is None:
                    fh_ = SC['first_hit'].pop(j, None)
                    if fh_ is not None and now - fh_ < 10.0:
                        SC['ttk'].append(round(now - fh_, 2))
                    if j == 0:
                        SC['you_deaths'] += 1
                    elif team_of(j) != team_of(0) and not any(team_of(b_.i) == team_of(0) and now - b_.fired_at.get(j, 0) < 2.0
                                                              for b_ in brains):
                        SC['you_kills'] += 1          # an enemy bot fell and none of your teammates was shooting it
                    bj_ = by_index.get(j)
                    if bj_ is not None and getattr(bj_, 'state', '') == 'disengage':
                        SC['dis_died'] += 1
                    for b_ in brains:
                        if team_of(b_.i) != team_of(j) and now - b_.fired_at.get(j, 0) < 2.0:
                            learner.kill(b_.i)
                            if b_.who:
                                b_.who.kill(now)
                            kills_by[b_.i] = kills_by.get(b_.i, 0) + 1
                            say(f'brains: player {j} down; credit bot {b_.i}')
                            TRADE[team_of(j)] = (b_.i, now)      # 16 Dec 10:35 (B13 trading): who just killed a teammate
                    # 06:45 (13 Dec): report it to the Crucible match host as the consoles would (apply.py 7): the
                    # victim bot its player_died, the bot that hit it last its kill. Your own kills and deaths your
                    # console reports itself; the host pairs the two sides.
                    if now >= _teardown[0] and now - spread_drop.get(j, -99.0) > 15.0:
                        hit_ = [(b_.fired_at.get(j, 0), b_.i) for b_ in brains if team_of(b_.i) != team_of(j)
                                and now - b_.fired_at.get(j, 0) < 2.0]
                        if j != 0:
                            match_report(j, [INC_PLAYER_DIED], say)
                        if hit_:
                            match_report(max(hit_)[1], [INC_KILL], say)
                    for b_ in brains:
                        if b_.i == j:
                            if b_.who:
                                b_.who.death(now)
                            learner.end(b_, now, True, say)
            for b_ in brains:                 # what the game really holds in each bot's action (diagnostic)
                try:
                    a_ = game.p.read(game.base + actions.UPDATE + 0x20 + b_.i * 0xE0, 0xE0)
                    key_ = (f'{struct.unpack_from("<I", a_, 4)[0]:#x}', struct.unpack_from('<I', a_, 0x34)[0],
                            struct.unpack_from('<I', a_, 0x38)[0], struct.unpack_from('<I', a_, 0x78)[0],
                            struct.unpack_from('<I', a_, 0x80)[0])
                    act_seen.setdefault(b_.i, {}).setdefault(str(key_), 0)
                    act_seen[b_.i][str(key_)] += 1
                except OSError:
                    pass
            if MISSION:
                try:
                    mission_update(now, {b_.i: (POSES.get(b_.i)) for b_ in brains}, say)
                except Exception as e_:  # noqa: BLE001
                    say(f'brains: mission update failed: {e_}')
            if PVE and now - last_enemies[0] > 0.5:
                last_enemies[0] = now
                try:
                    snap = game.snapshot()
                except Exception:  # noqa: BLE001
                    snap = {'unavailable': 'error'}
                if now - getattr(run_team, '_pve_diag', 0) > 20:
                    run_team._pve_diag = now
                    say(f"brains: PVE squad reader: {snap.get('unavailable') or str(len(snap.get('targets', []))) + ' targets'}; "
                        f"enemies tracked {len(ENEMIES)}{unread_line(snap)}")
                    if ENEMIES and not STRIKE_ROUTE:
                        say(fight_line(brains, now))
                    if STRIKE_ROUTE:
                        # the front, the tail, the phase, the
                        # script's wait and what the bots are doing, every 20 s
                        st_ = {}
                        for b_ in brains:
                            st_[b_.state] = st_.get(b_.state, 0) + 1
                        fp_ = STRIKE_ROUTE[min(ROUTE_PROG[0], len(STRIKE_ROUTE) - 1)]
                        say(f"brains: PACE front {ROUTE_PROG[0]}/{len(STRIKE_ROUTE)} at {[round(v, 1) for v in fp_[:3]]}, tail "
                            f"{TAIL_K[0]}, phase {current_phase()}, waiting {_SW.get('pending', [])[:4]}, use armed "
                            f"{_SF.get('v')}, states {st_}, alive {sum(1 for b_ in brains if POSES.get(b_.i))}/{len(brains)}")
                if 'unavailable' not in snap:
                    seen_ = set()
                    wanted_types()
                    for t_ in snap.get('targets', []):
                        if not t_.get('parts'):
                            continue
                        if 'dropship' in _ROWNAME.get(f"{t_.get('group', 0):x}/{t_.get('squad', 0)}", ''):
                            continue                 # a transport is not a target (see the vehicles below)
                        eid = ('e', t_['member_handle'])
                        seen_.add(eid)
                        old_ = ENEMIES.get(eid, {})
                        np_ = list(t_['parts'][0]['position'])
                        # 03:55 (PvE: 4772 steps with an enemy in sight, 465 with the crosshair on it): enemy positions
                        # come from a squad read every 0.5 s, so the aim trailed a walking Fallen by 1.5-2.5 m. Keep its
                        # velocity and aim where it is NOW (enemy_now)
                        vel_ = old_.get('vel', (0.0, 0.0, 0.0))
                        if old_.get('pos') and 0.2 < now - old_.get('pos_t', 0) < 1.5:
                            dt_e = now - old_['pos_t']
                            v_ = [(np_[k_] - old_['pos'][k_]) / dt_e for k_ in range(3)]
                            vel_ = tuple(v_) if math.hypot(v_[0], v_[1]) < 12.0 else (0.0, 0.0, 0.0)
                        ENEMIES[eid] = {'pos': np_, 'pos_t': now, 'vel': vel_, 'seen': now,
                                        'type': f"{t_.get('group', 0):x}/{t_.get('squad', 0)}",
                                        'th': t_.get('transform_handle'), 'hp': old_.get('hp'), 'hp_off': old_.get('hp_off'),
                                        # the live position of its torso (else body) physics part, for the lock-on
                                        'pa': next((q_['address'] + 0x1A0 for q_ in t_['parts'] if q_.get('role') == 'torso'),
                                                   t_['parts'][0]['address'] + 0x1A0),
                                        'zeroed': old_.get('zeroed'), 'kind': old_.get('kind')}
                        if ENEMIES[eid]['kind'] is None:      # which body it is (the component's definition), for the gun and the aim
                            try:
                                ENEMIES[eid]['kind'] = f"{game.p.u(ENEMIES[eid]['pa'] - 0x1A0, 'I'):x}"
                            except OSError:
                                pass
                        ENEMIES[eid]['body'] = old_.get('body')
                        if ENEMIES[eid]['body'] is None and t_.get('parent_handle'):      # and which enemy it is (what it was made from)
                            try:
                                ENEMIES[eid]['body'] = f"{game.p.u(game.tracker.resolve(t_['parent_handle']) + 8, 'I'):x}"
                            except Exception:  # noqa: BLE001 (Unavailable, OSError: then its heights are learned per part, as before)
                                pass
                        if old_.get('pool'):
                            ENEMIES[eid]['pool'] = old_['pool']
                        if ENEMIES[eid]['hp'] is None and t_.get('transform_handle') and not old_.get('hp_bad'):
                            # 14 Dec 00:20: two mission runs crashed (a null read outside the eboot) after many synthetic
                            # hits; the health address is a guess for some squads (reads 0 / nan / 10). Only an address
                            # that reads exactly 1.0 (an untouched enemy) or a value in (0, 1] is used, and an enemy whose
                            # address ever read outside that range is never written to again.
                            try:
                                ENEMIES[eid]['hp_bad'] = True
                                for o_ in enemy_hp_offsets(ENEMIES[eid]['type']):
                                    a_ = enemy_hp_addr(game, t_['transform_handle'], o_)
                                    v_ = struct.unpack('<f', game.p.read(a_, 4))[0]
                                    if 0.0 < v_ <= 1.0:
                                        ENEMIES[eid].update(hp=a_, hp_off=o_, hp_bad=False)
                                        SYNTH.setdefault('hp_off_used', {})
                                        k_ = f"{ENEMIES[eid]['type']}|{o_:#x}"
                                        SYNTH['hp_off_used'][k_] = SYNTH['hp_off_used'].get(k_, 0) + 1
                                        break
                            except Exception:  # noqa: BLE001
                                pass
                        elif old_.get('hp_bad'):
                            ENEMIES[eid]['hp_bad'] = True
                    # members whose physical parts the
                    # squad reader does not know (the Walker, Shanks, skiffs: 'no supported physical component') are
                    # targets too, at their transform entity's +0x60 (a biped's body
                    # part sits at its entity's +0xC0 and +0x60 is ~1.8 m above; the Walker's +0x60 is 3.3 m above its
                    # +0xC0, the hull). A member more than 15 m above every bot is a transport (the skiff): left out.
                    try:
                        # the reader gives them itself now (squads_tolerant.py). This walk stopped at the first squad
                        # slot without a squad, which the raid has, and left out named members: the bots never knew where the
                        # Templar or a Gatekeeper's Hydra was, so nobody would have shot at him
                        for v_ in snap['others'] if 'others' in snap else vehicle_members(game, snap):
                            if POSES and min((abs(v_['pos'][2] - q_[2]) for q_ in POSES.values() if q_), default=0.0) > 15.0:
                                continue
                            # a transport (dropship) is never a target; what it carries is
                            wanted_types()
                            if 'dropship' in _ROWNAME.get(f"{v_['group']:x}/{v_['squad']}", ''):
                                SC['transport_skipped'] = SC.get('transport_skipped', 0) + 1
                                continue
                            eid = ('e', v_['handle'])
                            seen_.add(eid)
                            old_ = ENEMIES.get(eid, {})
                            ENEMIES[eid] = {'pos': list(v_['pos']), 'pos_t': now, 'vel': (0.0, 0.0, 0.0), 'seen': now,
                                            'type': f"{v_['group']:x}/{v_['squad']}", 'th': v_['transform'], 'hp': None,
                                            'hp_off': None, 'hp_bad': True, 'pa': v_['addr'], 'zeroed': old_.get('zeroed'),
                                            'vehicle': True}
                            SC['vehicle_targets'] = SC.get('vehicle_targets', 0) + 1
                    except Exception:  # noqa: BLE001
                        pass
                    for eid in [k_ for k_ in ENEMIES if k_ not in seen_ and k_[0] != 'o']:      # ('o', name): raid.py's objects
                        gone = ENEMIES.pop(eid)
                        if gone.get('zeroed') and now - gone['zeroed'] < 6.0 and gone.get('hp_off') is not None:
                            HP_VERIFY.setdefault(f"{gone['type']}|{gone['hp_off']:#x}", [0, 0])[1] += 1
                        lh = enemy_last_hit.get(eid)
                        if lh and now - lh[0] < 6.0:      # 06:45: a zeroed enemy can take 4-6 s to go (death animation)
                            enemy_kills.setdefault(lh[1], {}).setdefault(gone['type'], 0)
                            enemy_kills[lh[1]][gone['type']] += 1
                            say(f'brains: bot {lh[1]} killed enemy {gone["type"]} (slot {lh[2]})')
                            ENEMY_KILLS[0] += 1
                            learner.kill(lh[1])
                            if TEACHER is not None:
                                TEACHER.on_kill(lh[1], now)
                            if COACH is not None:
                                COACH.on_kill(lh[1], now)
            # which enemies the script waits on (targets() prefers them), and which take no damage under fire
            if PVE and STRIKE_ROUTE:
                try:
                    wt_ = wanted_types()
                except Exception:  # noqa: BLE001
                    wt_ = set()
                for eid_, e_ in ENEMIES.items():
                    e_['wanted'] = e_.get('type') in wt_
                for b_ in brains:
                    for eid_, n_, sl_, ts_ in b_.enemy_shots:
                        e_ = ENEMIES.get(eid_)
                        if not e_:
                            continue
                        uw_ = e_.setdefault('uw', {'shots': 0, 't0': ts_, 'hp0': None})
                        if now - uw_['t0'] > 12.0:
                            uw_.update(shots=0, t0=ts_, hp0=None)
                        uw_['shots'] += n_
                        if e_.get('hp') and uw_['hp0'] is None:
                            try:
                                uw_['hp0'] = struct.unpack('<f', game.p.read(e_['hp'], 4))[0]
                            except OSError:
                                pass
                for eid_, e_ in list(ENEMIES.items()):
                    uw_ = e_.get('uw')
                    if not uw_ or uw_['hp0'] is None or uw_['shots'] < 25 or not e_.get('hp'):
                        continue
                    try:
                        hp_ = struct.unpack('<f', game.p.read(e_['hp'], 4))[0]
                    except OSError:
                        continue
                    if 0.0 < hp_ < uw_['hp0'] - 1e-4:
                        SC['hp_moves'] = SC.get('hp_moves', 0) + 1     # the health reading follows real damage
                    # only once health readings have been seen to fall under fire (3 enemies): a wrong address reads
                    # a constant and would make every enemy look unhurtable
                    elif 0.0 < hp_ <= 1.0 and hp_ >= uw_['hp0'] - 1e-4 and SC.get('hp_moves', 0) >= 3:
                        # 25+ real shots at it within 12 s and its health never moved: it stands where it cannot be hurt
                        # (a spawn room) - leave it 20 s; the next fight there finds out again
                        INVULN[eid_] = now + 20.0
                        SC['invuln'] = SC.get('invuln', 0) + 1
                        say(f"brains: enemy {e_.get('type')} took {uw_['shots']} shots with no damage: left alone 20 s")
                    uw_.update(shots=0, t0=now, hp0=None)
            # 04:35: the game ignores bot damage on enemies; apply it ourselves from each REAL shot and the bot's REAL aim
            if PVE:
                for b_ in brains:
                    if not SYNTH_PVE:          # 16 Dec 09:35 (P1 retest, your notes): no synthetic enemy damage at all
                        b_.enemy_melee.clear(); b_.enemy_shots.clear()
                        continue
                    while b_.enemy_melee:
                        eid_, ts_ = b_.enemy_melee.pop(0)
                        e_ = ENEMIES.get(eid_)
                        if not e_ or not e_.get('hp'):
                            continue
                        try:
                            hp_ = struct.unpack('<f', game.p.read(e_['hp'], 4))[0]
                            if 0.0 < hp_ <= 1.0:
                                new_ = max(0.0, hp_ - MELEE_DMG / ENEMY_MAXH.get(e_['type'], 125.0))
                                game.p.write(e_['hp'], struct.pack('<f', new_))
                                SYNTH['melee'] = SYNTH.get('melee', 0) + 1
                                SYNTH['kills'] += int(new_ <= 0.0)
                                enemy_last_hit[eid_] = (now, b_.i, 'melee')
                        except OSError:
                            pass
                    while b_.enemy_shots:
                        eid_, n_, sl_, ts_ = b_.enemy_shots.pop(0)
                        e_ = ENEMIES.get(eid_)
                        le_ = getattr(b_, 'last_err', None)
                        if not e_ or not e_.get('hp') or not le_ or abs(ts_ - le_[3]) > 1.0:
                            continue
                        ye_, pe_, d_ = le_[0], le_[1], max(le_[2], 1.0)
                        for _k in range(n_):
                            SYNTH['shots'] += 1
                            side_, up_ = abs(ye_) * d_, abs(pe_) * d_
                            if side_ > 0.45 or up_ > 0.9:
                                SYNTH['aim_miss'] = SYNTH.get('aim_miss', 0) + 1
                                continue
                            try:
                                mep_ = actions.pose(game, b_.i)[0]
                            except Exception:  # noqa: BLE001
                                continue
                            vis_ = b_.los_seen.get(eid_)
                            if vis_ and now - vis_[1] < 1.0:
                                blocked_ = vis_[0] == 0
                            else:
                                blocked_ = not clear_shot((mep_[0], mep_[1], mep_[2]), e_['pos'])
                            if blocked_:
                                SYNTH['blocked'] += 1
                                continue
                            crit_ = side_ <= 0.15 and up_ <= 0.15
                            maxh_ = ENEMY_MAXH.get(e_['type'], 125.0)
                            dmg_ = SHOT_DMG.get(sl_, 19.0) * (2.0 if crit_ else 1.0)
                            try:
                                hp_ = struct.unpack('<f', game.p.read(e_['hp'], 4))[0]
                                if not (0.0 < hp_ <= 1.0):
                                    SYNTH['bad_hp'] = SYNTH.get('bad_hp', 0) + 1
                                    e_['hp_bad'] = True
                                    smp_ = SYNTH.setdefault('bad_hp_seen', [])
                                    if len(smp_) < 12:
                                        smp_.append((e_['type'], round(hp_, 4), hex(e_['hp'])))
                                    e_['hp'] = None           # resolved again at the next squad read
                                    continue
                                new_ = max(0.0, hp_ - dmg_ / maxh_)
                                game.p.write(e_['hp'], struct.pack('<f', new_))
                            except OSError:
                                continue
                            SYNTH['hits'] += 1; SYNTH['crits'] += int(crit_)
                            WEAP.hit(getattr(b_, 'weap_key', None), sl_, dmg_)
                            enemy_last_hit[eid_] = (now, b_.i, sl_)
                            b_.on_hit(eid_)
                            if new_ <= 0.0:
                                SYNTH['kills'] += 1
                                if not e_.get('zeroed') and e_.get('hp_off') is not None:
                                    e_['zeroed'] = now
                                    HP_VERIFY.setdefault(f"{e_['type']}|{e_['hp_off']:#x}", [0, 0])[0] += 1
            if tap is not None:
                if now - last_biped[0] > 0.25:      # 15:10 audit: bodies change on respawn; 1 s misattributed hits
                    last_biped[0] = now
                    biped_of.clear()
                    for j in range(0, max(bots) + 1):
                        try:
                            biped_of[game.p.u(firetest._team_obj(game, j) + 0x54, 'I')] = j
                        except OSError:
                            pass
                try:
                    events = tap.poll()
                except OSError:
                    events = []
                dmg_ = 0.0
                for tag, idx, e in events:
                    u_ = struct.unpack('<64I', e); f_ = struct.unpack('<64f', e)
                    if tag == 1:
                        pending = (biped_of.get(u_[0x78 // 4]), f_[4:7], f_[0x48 // 4] > 1.5)
                        u_v_ = u_[0x78 // 4]
                        tag1_n[0] += 1
                        # 06:00: YOUR hits on enemies teach each type's max health (largest 'health before' seen)
                        for e_ in ENEMIES.values():
                            if e_.get('th') == u_v_ and f_[12] == f_[12] and 0 < f_[12] < 1e6:
                                ENEMY_MAXH[e_['type']] = max(ENEMY_MAXH.get(e_['type'], 0.0), float(f_[12]))
                                break
                        # 16 Dec 00:35 (your STATUS P1 notes: HUD +0x30/+0x34 are PRE-hit pools, +0x38/+0x3C health /
                        # shield damage; the max took the pre-hit pool, e.g. the '85' on every grenade self-hit):
                        # damage = health + shield damage of this hit
                        dmg_ = sum(v for v in f_[14:16] if v == v and 0 < v < 1e5)
                        hit_raw_ = (u_v_, list(f_[4:7]), f_[12], f_[13], f_[14], f_[15], f_[0x48 // 4])
                        eid_ = enemy_hit(u_v_, f_[4:7]) if PVE and pending[0] is None else None
                        if eid_ is not None:
                            pending = None
                            e_, bb = ENEMIES[eid_], who_shot(brains, eid_, now)
                            if all(v == v and 0.0 <= v < 1e7 for v in f_[12:16]):      # its health and shield before this hit, and what it took
                                e_['pool'] = (f_[12], f_[13], f_[14], f_[15], now)
                            if dmg_ <= 0:
                                # a Hobgoblin in its stasis (0 damage for ~3 s after it was hit): somebody else meanwhile
                                e_['no_dmg'] = [t_ for t_ in e_.get('no_dmg', []) if now - t_ < 1.0] + [now]
                                if len(e_['no_dmg']) >= 2 and e_['type'] != 'oracle' and len(ENEMIES) > 1:
                                    SC['no_dmg'] = SC.get('no_dmg', 0) + 1
                                    for b_ in brains:
                                        b_.blocked[eid_] = now + 1.5
                                continue
                            e_.pop('no_dmg', None)
                            # where it hit, and whether that was its weak spot (yours teach as well)
                            crit_ = bool(u_[0x54 // 4] & HIT_CRIT)
                            shot_ = bool(u_[0x6C // 4] & HIT_DIRECT) and u_[0x50 // 4] & 3 in (1, 2)      # (a bullet, not its splinters, a grenade or a fist)
                            if bb is not None and shot_:
                                bb.shot_hits = [q_ for q_ in getattr(bb, 'shot_hits', ()) if now - q_[0] < 30.0] + [(now, crit_)]
                            if bb is not None and shot_ and len(bb.trail) > 2 and not getattr(bb, 'air_now', False):
                                me_, t0_ = POSES.get(bb.i), bb.trail[max(0, len(bb.trail) - 12)][1]
                                EYES.hit(me_, me_ and (t0_[0], t0_[1], me_[2]), f_[4:7], f_[8:11])
                            if shot_ and e_.get('body') is not None and e_.get('pa') and not e_.get('object') and all(math.isfinite(v) for v in f_[4:7]):
                                try:
                                    pl_, ax_ = enemy_frame(game, e_)
                                    if math.dist(pl_, f_[4:7]) < 5.0:
                                        ty_ = getattr(bb, 'aim_try', None) if bb is not None else None
                                        WEAK.hit(e_['body'], pl_, ax_, f_[4:7], crit_, ty_[2] if ty_ and ty_[0] == eid_ and ty_[2] is not None else None)
                                        if 140.0 <= f_[12] <= 160.0 and f_[13] == 0.0 and any(x_ in name_of(e_) for x_ in ('thrall', 'exploder')):
                                            BURSTS.add(e_['body'])           # (twice the life of a Thrall: the kind that blows up)
                                except (OSError, struct.error):
                                    pass
                            if shot_:
                                SC['pve_hits'] = SC.get('pve_hits', 0) + 1; SC['pve_crits'] = SC.get('pve_crits', 0) + int(crit_)
                            if bb is None:
                                SC['your_hits'] = SC.get('your_hits', 0) + 1
                                if RAID is not None and RAID.on:            # (the student-teacher part: where you shoot from is a good place)
                                    try:
                                        RAID.taught(tuple(e_['pos']), RAID.name_of(e_))
                                    except Exception:  # noqa: BLE001
                                        SC['taught_err'] = SC.get('taught_err', 0) + 1
                                continue
                            sl_ = getattr(bb, 'cur_slot', 0)
                            WEAP.hit(getattr(bb, 'weap_key', None), sl_, dmg_)
                            up_ = getattr(bb, 'aim_up', None)
                            if up_ and up_[0] == eid_ and up_[1] is not None and sl_ < 2 and dmg_ < 400:
                                AIMZ.hit(up_[1], up_[2], dmg_)
                            enemy_last_hit[eid_] = (now, bb.i, sl_)
                            st_ = enemy_hits.setdefault(e_['type'], [0, 0, 0.0]); st_[0] += 1; st_[1] += int(crit_); st_[2] += dmg_
                            bb.crits_pve = getattr(bb, 'crits_pve', 0) + int(crit_)
                            bb.on_hit(eid_)
                            bb.last_dmg = (eid_, time.time())
                            bb.dmg_pve.append((now, dmg_)); del bb.dmg_pve[:-200]
                            learner.hit(bb.i, crit_)
                            if COACH is not None and hasattr(COACH, 'on_hit') and sl_ < 2 and shot_:
                                COACH.on_hit(bb.i, crit_, now)
                            if TEACHER is not None:
                                TEACHER.on_damage(bb.i, dmg_, now)
                            if COACH is not None:
                                COACH.on_damage(bb.i, dmg_, now)
                            continue
                    elif tag == 2 and pending:
                        victim, hpos, crit = pending
                        attacker = biped_of.get(u_[0x7C // 4])
                        pending = None
                        if HITLOG is not None:
                            # every hit pair as the HUD got it - attacker (player
                            # index or None = not a player: an enemy), victim handle, the victim's pools BEFORE the hit
                            # (+0x30 health, +0x34 shield) and this hit's damage (+0x38, +0x3C). A victim whose 'before'
                            # falls hit after hit is really losing health.
                            try:
                                vh_, hp_, h0_, s0_, dh_, ds_, cr_ = hit_raw_
                                HITLOG.write(f"{now:.2f},{attacker},{victim},{vh_:#x},{hp_[0]:.1f},{hp_[1]:.1f},{hp_[2]:.1f},"
                                             f"{h0_:.2f},{s0_:.2f},{dh_:.2f},{ds_:.2f},{cr_:.2f}\n"); HITLOG.flush()
                            except Exception:  # noqa: BLE001
                                pass
                        if victim is None:
                            near_ = min((math.dist(v_['pos'], hpos) for v_ in ENEMIES.values()), default=None)
                            unmatched.append((round(now, 1), attacker, hex(u_v_), [round(x, 1) for x in hpos],
                                              None if near_ is None else round(near_, 1)))
                            del unmatched[:-300]
                        if victim is None and PVE and attacker is not None and ENEMIES:
                            # an enemy: the hit point lies on (near) its body
                            eid_, ed_ = min(((k_, math.dist(v_['pos'], hpos)) for k_, v_ in ENEMIES.items()), key=lambda kv: kv[1])
                            if ed_ < 3.0:
                                e_ = ENEMIES[eid_]
                                bb = by_index.get(attacker)
                                sl_ = getattr(bb, 'cur_slot', 0) if bb else 0
                                WEAP.hit(getattr(b_, 'weap_key', None), sl_, dmg_)
                                enemy_last_hit[eid_] = (now, attacker, sl_)
                                st_ = enemy_hits.setdefault(e_['type'], [0, 0, 0.0]); st_[0] += 1; st_[1] += int(crit); st_[2] += dmg_
                                if crit:
                                    ENEMY_CRIT.setdefault(e_['type'], []).append(round(hpos[2] - e_['pos'][2], 3))
                                    del ENEMY_CRIT[e_['type']][:-200]
                                if bb:
                                    bb.on_hit(eid_)
                                    bb.dmg_pve.append((now, dmg_)); del bb.dmg_pve[:-200]
                                learner.hit(attacker, crit)
                                if TEACHER is not None:
                                    TEACHER.on_damage(attacker, dmg_, now)
                                if COACH is not None and bb:  # your own hits are not a bot's
                                    COACH.on_damage(attacker, dmg_, now)
                                continue
                        if attacker is not None and attacker == victim:
                            # 21:58: self-damage (own grenade / splash) per bot, and how long after its last grenade
                            sb_ = by_index.get(attacker)
                            SC['self_hits'] = SC.get('self_hits', 0) + 1
                            # where is the hit point relative to the shooter and its target?
                            try:
                                bp_ = actions.pose(game, attacker)
                                tg_ = getattr(sb_, 'target', None) if sb_ is not None else None
                                SELFHIT.append({'bot': attacker, 'hit': [round(v, 2) for v in hpos],
                                                'bot_at': [round(v, 2) for v in bp_[0]] if bp_ else None,
                                                'target_at': [round(v, 1) for v in tg_[1][:3]] if tg_ else None,
                                                'dmg': round(dmg_, 2)})
                                del SELFHIT[:-60]
                            except Exception:  # noqa: BLE001
                                pass
                            if sb_ is not None and now - getattr(sb_, 'grenade_until', 0) < 4.0:
                                SC['self_hits_nade'] = SC.get('self_hits_nade', 0) + 1
                                nt_ = getattr(sb_, 'nade_throw', None)
                                if nt_:
                                    SELF_NADE.append({'bot': attacker, 'after_s': round(now - nt_[0], 2), 'from': nt_[1],
                                                      'target_m': nt_[2], 'hit_from_thrower_m': round(math.dist(hpos, nt_[1]), 1),
                                                      'hit_from_target_m': round(math.dist(hpos, nt_[3]), 1), 'dmg': round(dmg_, 1)})
                                    del SELF_NADE[:-40]
                        if attacker is None or victim is None or attacker == victim:
                            continue
                        st_ = hit_stats.setdefault(attacker, [0, 0]); st_[0] += 1; st_[1] += int(crit)
                        HURT.setdefault(victim, []).append((now, dmg_)); del HURT[victim][:-30]
                        vb_ = by_index.get(victim)
                        if vb_ is not None:
                            vb_.hurt_by = (attacker, time.time())   # 14 Dec 17:40 lock-on: shoot back at who hit you
                        if vb_ is not None and dmg_ > 0:
                            vb_.dmg_taken.append((now, dmg_))
                            del vb_.dmg_taken[:-50]
                        if victim == 0:
                            HIT_YOU[attacker] = HIT_YOU.get(attacker, 0) + 1
                            ab_ = by_index.get(attacker)
                            if ab_ is not None and getattr(ab_, '_tgt_dist', None) is not None:
                                SC['hits_you'][band_of(ab_._tgt_dist)] += 1
                            SC['crits_you'] += int(crit)
                        if by_index.get(attacker) is not None:
                            SC['hits_pl'] += 1; SC['crits_pl'] += int(crit)
                            SC['first_hit'].setdefault(victim, now)
                        learner.hit(attacker, crit)
                        bb = by_index.get(attacker)
                        if bb:
                            bb.on_hit(victim)
                            if not PVE_ONLY and team_of(victim) != bb.team:     # never a teammate (you)
                                bb.commit = (victim, time.time() + 5.0)
                                TEAM_FOCUS.setdefault(bb.team, {})[victim] = time.time()
                            elif victim == 0:
                                SC['friendly_hits'] = SC.get('friendly_hits', 0) + 1
                            if dmg_ > 0:
                                bb.dmg_dealt.append((now, dmg_)); del bb.dmg_dealt[:-50]
                                if TEACHER is not None:
                                    TEACHER.on_damage(bb.i, dmg_, now)
                                if COACH is not None:
                                    COACH.on_damage(bb.i, dmg_, now)
                                if getattr(bb, '_tgt_dist', None) is not None:
                                    WAIM.setdefault(f'{band_of(bb._tgt_dist)}:{getattr(bb, "aim_z_now", LAB_CHEST):.2f}', [0, 0.0])[1] += dmg_
                            if bb.target is not None and getattr(bb, '_tgt_dist', None) is not None and dmg_ > 0:
                                wr_row(getattr(bb, 'cur_slot', 0), bb._tgt_dist, bb.wkey(getattr(bb, 'cur_slot', 0)))[2] += dmg_
                        if bb and bb.last_shot and now - bb.last_shot[0] < 0.6 and bb.last_shot[1] == victim:
                            AIMCAL.hit(bb.last_shot[2], bb.last_shot[3])
                        vp = poses.get(victim)
                        if vp is not None and hpos is not None:
                            # 04:00 (precision 0.08 one run, 0.45 the next, same aim height): where every hit landed
                            # (height above the pose point, 5 cm bins) and which bins were precision hits
                            zb_ = round(round((hpos[2] - vp[2]) / 0.05) * 0.05, 2)
                            hz_ = HITZ.setdefault(zb_, [0, 0, 0.0]); hz_[0] += 1; hz_[1] += int(bool(crit))
                            hz_[2] += math.hypot(hpos[0] - vp[0], hpos[1] - vp[1])
                        if crit and vp is not None and hpos[2] - vp[2] > 0.1:      # (0.0: splash / melee report the origin)
                            yv_ = player_yaw(game, victim)
                            if yv_ is not None:
                                dx_, dy_ = hpos[0] - vp[0], hpos[1] - vp[1]
                                off_ = (round(dx_ * math.cos(yv_) + dy_ * math.sin(yv_), 3),
                                        round(-dx_ * math.sin(yv_) + dy_ * math.cos(yv_), 3), round(hpos[2] - vp[2], 3))
                                # 05:10: also per victim (each body / class may carry its head differently)
                                for kk_ in ('you' if victim == 0 else 'bot', f'p{victim}'):
                                    CRIT_OFF.setdefault(kk_, []).append(off_)
                                    del CRIT_OFF[kk_][:-400]
                        if crit and vp is not None and hpos[2] - vp[2] > 0.1:
                            # 02:55: crouched / sliding targets carry their head lower: learned apart
                            if player_crouched(game, victim):
                                CRIT_CROUCH[0] += 1
                                CRIT_CROUCH[1] += (hpos[2] - vp[2] - CRIT_CROUCH[1]) / min(CRIT_CROUCH[0], 200)
                            else:
                                learner.crit_height(hpos[2] - vp[2])
            for i, t in list(relocal.items()):
                if now >= t:
                    relocal.pop(i)
                    try:
                        firetest.localize(game, i, say)
                    except OSError as exc:
                        say(f'brains: relocalize {i} failed: {exc}')
            for b in brains:
                try:
                    alive = actions.pose(game, b.i)
                except OSError:
                    alive = None
                # killed in a fight, the body stays as a corpse with a valid handle; the unit's +0xA30 flag goes
                # 0 -> 0x101 (13:17 run: you went down to team B at 392 s). Drop the corpse under the map so the
                # rebuild below brings the bot back.
                fv = dead_flag(game, b.i) if alive else None
                if fv is not None:
                    flag_seen.setdefault(b.i, {}).setdefault(hex(fv), 0)
                    flag_seen[b.i][hex(fv)] += 1
                if alive and fv == 0x101 and USE_DEAD_FLAG:   # 13:35: 0x101 also seen on living bots -> off
                    if b.i not in dead_since:
                        b.ability_swap(float('inf'), False)
                        say(f'brains: bot {b.i} died (flag {dead_flag(game, b.i):#x}); clearing the corpse')
                        try:
                            firetest.drop(game, b.i)
                        except Exception:  # noqa: BLE001
                            pass
                    if b.i not in dead_since:
                        register_down(b.i, now, last_pose, poses, bots, say)
                    dead_since.setdefault(b.i, now)
                    continue
                if alive:
                    if b.i in dead_since:
                        say(f'brains: bot {b.i} has a body again after {now - dead_since[b.i]:.1f} s')
                    if b.i in BOT_DOWN and not BOT_DOWN[b.i].get('done'):
                        BOT_DOWN.pop(b.i, None); BOT_REVIVES['returned'] += 1     # 16 Dec (B7): back without a revive: drop the job
                    dead_since.pop(b.i, None)
                    # 16 Dec 00:25 (Anomaly stuck hotspots at z -12 around (-15, 50): the danger pit of your B16 notes):
                    # a bot that fell into a trap cell (no way back out) for TRAP_DROP_S outside a fight is sent through
                    # the kill plane like a real player in a kill volume (dropped under the map; the rebuild respawns it)
                    try:
                        in_trap_ = isinstance(NAV, FloorNav) and NAV.cell(alive[0][:3]) in NAV.traps()
                    except Exception:  # noqa: BLE001
                        in_trap_ = False
                    if in_trap_ and getattr(b, 'state', '') != 'fight':
                        trap_since.setdefault(b.i, now)
                        trap_from.setdefault(b.i, list(alive[0][:3]))
                        # 00:40: and it has not got anywhere (under 4 m from where it entered) - a spawn perch the
                        # floor graph has no exit for yet is walked off within seconds
                        if now - trap_since[b.i] > TRAP_DROP_S and now - last_rebuild[0] > gap \
                                and math.dist(alive[0][:2], trap_from[b.i][:2]) < 4.0:
                            trap_from.pop(b.i, None)
                            say(f'brains: bot {b.i} stuck in a trap cell {NAV.cell(alive[0][:3])} for {now - trap_since[b.i]:.0f} s: kill plane')
                            SC['trap_drops'] = SC.get('trap_drops', 0) + 1
                            trap_since.pop(b.i, None)
                            try:
                                b.ability_swap(float('inf'), False)
                                firetest.drop(game, b.i)
                            except Exception:  # noqa: BLE001
                                pass
                    else:
                        trap_since.pop(b.i, None); trap_from.pop(b.i, None)
                    continue
                if b.i not in dead_since:
                    register_down(b.i, now, last_pose, poses, bots, say)
                    # 13 Dec 20:18 crash 0x65B7F2: bots 3 and 5 died mid ability swap (carrying YOUR identity), were taken
                    # for local bots and rebuilt the local way -> the known local-rebuild crash. Own identity back first.
                    b.ability_swap(float('inf'), False)
                    ago = f'; you last fired {now - you_fired[0]:.1f} s ago' if you_fired[0] else '; you have not fired'
                    say(f'brains: bot {b.i} lost its body' + (' (local)' if is_local(game, b.i) else '') + ago)
                    # 03:30 (13 Dec): three or more bodies gone within a second is the world being torn down (you left
                    # the map, inactivity, the match's end): runs 01:00:17 and 03:21:57 crashed at 0x8293A0 / 0x7D6737
                    # right after. Stop driving the bots' actions at once and rebuild nothing for 20 s.
                    _drops.append(now)
                    _drops[:] = [t_ for t_ in _drops if now - t_ < 1.0]
                    # (04:00: not in the run's first 10 s, when bodies are still being built, and only when no bot
                    # has a body left: two false alarms came from those)
                    if len(_drops) >= min(3, len(brains)) and now >= _teardown[0] and now - t0 > 10 \
                            and not any(j_ not in dead_since and j_ != b.i for j_ in [x_.i for x_ in brains]):
                        _teardown[0] = now + 20.0
                        try:
                            act.off()
                        except Exception:  # noqa: BLE001
                            pass
                        say(f'brains: {len(_drops)} bodies gone within 1 s: world teardown? actions off, no rebuilds for 20 s')
                dead_since.setdefault(b.i, now)
                if now < _teardown[0]:
                    continue
                # 14:11: rebuilding a local bot crashed the game (0x65B7F2), twice right after another rebuild;
                # 14:22: the game never revives local bots itself. So: one rebuild at a time, 10 s apart, with
                # the bot's own identity back for the rebuild; it gets yours again 3 s later.
                if now - last_rebuild[0] < gap:
                    continue
                if next_back({i_: max(t_, no_spot.get(i_, 0.0)) for i_, t_ in dead_since.items() if i_ == b.i or
                              now - t_ > 6 and respawns.get(i_, 0) < MAX_RESPAWNS and i_ not in BOT_DOWN}) != b.i:
                    continue                       # somebody has waited longer
                dn_ = BOT_DOWN.get(b.i)
                if dn_ and dn_.get('reviver') is not None and poses.get(dn_['reviver']) is None:
                    dn_['reviver'] = None                    # the reviver died too
                if dn_ and dn_.get('reviver') is None and not dn_.get('done'):
                    BOT_DOWN.pop(b.i, None); dn_ = None       # nobody coming: the normal respawn
                if dn_ and not dn_.get('done') and now - dn_['since'] < REVIVE_WINDOW:
                    continue                       # a teammate is on the way: no respawn yet
                if dn_ and not dn_.get('done'):
                    BOT_REVIVES['expired'] += 1
                    BOT_DOWN.pop(b.i, None)
                    dn_ = None
                # 03:40: the 03:28 crash (rip 0x6003093C0008, read 0x8) came 3 s after a revive rebuilt bot 5 only 4 s
                # after it died: a revived bot also waits the normal 6 s (the old body's teardown) before its rebuild
                if now - dead_since[b.i] > 6 and respawns.get(b.i, 0) < MAX_RESPAWNS:
                    # 06:20 strike mode: respawn only on a real nav-mesh spot next to YOU, only while you are alive,
                    # never at a made-up offset (the 0x65B7F2 crashes were rebuilds at made-up/off-floor points)
                    fspot = None
                    if FOLLOW:
                        p0_ = STRIKE_ROUTE[ROUTE_PROG[0]] if STRIKE_ROUTE else poses.get(0)   # at the front
                        # the front point only if it is within 60 m of
                        # your Guardian (whose surroundings are loaded), else next to your Guardian
                        # 60 m with you too
                        if STRIKE_ROUTE and poses.get(0) is not None and math.dist(p0_[:2], poses[0][:2]) > 60.0:
                            p0_ = poses.get(0)
                            SC['respawn_at_you'] = SC.get('respawn_at_you', 0) + 1
                        if RAID is not None and p0_ is not None:
                            p0_ = RAID.comes_back(b.i, p0_)            # out there, when it has to open the way home
                        if p0_ is None or NAV is None or not hasattr(NAV, 'near_spot'):
                            no_spot[b.i] = now
                            continue
                        fspot = NAV.near_spot(p0_, avoid=[e_['pos'] for e_ in ENEMIES.values() if e_.get('pos')])
                        if fspot is None and poses.get(0) is not None and math.dist(p0_[:3], poses[0][:3]) < 1.5:
                            # (the way down behind the Labyrinth: no walking map there, and two bots stayed dead for the
                            # rest of the run): a few steps back on your own way
                            fspot = safe_spots(act, [q_ for q_ in (steps_back(4.0), steps_back(6.0), steps_back(2.5), steps_back(9.0)) if q_])
                        if fspot is None:
                            last_rebuild[0] = now - gap + 2      # look again in 2 s
                            no_spot[b.i] = now
                            continue
                    elif OBJECTIVE and NAV is not None and hasattr(NAV, 'near_spot'):
                        # 21:35 hold run (35% held): bots respawned at map spawns and spent their lives walking back.
                        # With an objective the respawn is on a real nav-mesh spot near the zone's edge (a spawn
                        # wave in a mission comes in close), away from the tracked enemies
                        try:
                            fspot = NAV.near_spot(OBJECTIVE[:3], avoid=[e_['pos'] for e_ in ENEMIES.values() if e_.get('pos')])
                        except Exception:  # noqa: BLE001
                            fspot = None
                    if dn_:
                        # revived: back where it fell, on a real nav-mesh spot only (off-floor rebuilds crashed);
                        # with no spot near, the normal spawn
                        fspot = None
                        try:
                            if NAV is not None and hasattr(NAV, 'near_spot'):
                                fspot = NAV.near_spot(dn_['pos'], rmin=0.0, rmax=2.5) or NAV.near_spot(dn_['pos'], rmin=0.0, rmax=8.0)
                        except Exception:  # noqa: BLE001
                            fspot = None
                        BOT_DOWN.pop(b.i, None)
                        if fspot is None:       # 16 Dec (B7): say it - this is a normal spawn, not a revive
                            BOT_REVIVES['fallback'] += 1
                            say(f'brains: bot {b.i}: revive by bot {dn_.get("reviver")} had no floor spot near {tuple(round(v_, 1) for v_ in dn_["pos"])}: normal spawn')
                        else:
                            BOT_REVIVES['placed'] += 1
                            say(f'brains: bot {b.i} revived by bot {dn_.get("reviver")} at {tuple(round(v_, 1) for v_ in fspot)}')
                    last_rebuild[0] = now
                    try:
                        import phantom
                        if firetest.unlocalize(game, b.i):
                            relocal[b.i] = now + 3
                        off = random.choice(phantom.RESPAWN_OFFSETS)
                        living = {j: xyz for j, xyz in poses.items() if xyz is not None}
                        spot = fspot if fspot is not None else smap.choose(team_of(b.i), living, team_of)
                        # 16 Dec 09:05 (B22, ray navigation): check the spot against the game's own geometry while the
                        # hook (and its ray cave) is still in: real floor within 0.6 m of the spot and 1.9 m headroom,
                        # else pick another (up to 5); the body goes 0.3 m above the floor the ray found
                        if spot is not None and RAY_SPAWN:
                            sp_ = ray_spot(act, spot)
                            tries_ = 0
                            while sp_ is None and tries_ < 5 and fspot is None:
                                tries_ += 1; RAY_STATS['spawn_rejected'] += 1
                                spot = smap.choose(team_of(b.i), living, team_of)
                                sp_ = ray_spot(act, spot) if spot is not None else None
                            if sp_ is None and isinstance(NAV, FloorNav):
                                # 16 Dec 09:25: every pick failed the rays - fall back to walked floor near a living
                                # teammate (or near the last pick), ray-checked too, instead of the last bad pick
                                mates_ = [xyz for j_, xyz in living.items() if j_ != b.i and team_of(j_) == team_of(b.i)]
                                for ctr_ in (mates_[:2] + ([spot] if spot is not None else [])):
                                    try:
                                        c_ = NAV.near_spot(ctr_, rmin=3.0, rmax=15.0)
                                    except Exception:  # noqa: BLE001
                                        c_ = None
                                    sp_ = ray_spot(act, c_) if c_ is not None else None
                                    if sp_ is not None:
                                        RAY_STATS['spawn_fallback'] = RAY_STATS.get('spawn_fallback', 0) + 1
                                        break
                            if sp_ is not None:
                                spot = sp_; RAY_STATS['spawn_ok'] += 1
                            else:
                                RAY_STATS['spawn_unchecked'] += 1
                        act.off(); act.uninstall()
                        phantom.spawn_body(game, b.i, say, offset=off, at=spot)
                        respawns[b.i] = respawns.get(b.i, 0) + 1
                        learner.start(b, time.time())
                        say(f'brains: bot {b.i} respawned (#{respawns[b.i]}) ' +
                            (f'at spawn spot {spot} (team {team_of(b.i)})' if spot else f'at {off} from player 0'))

                    except Exception as exc:  # noqa: BLE001
                        say(f'brains: bot {b.i} respawn failed: {exc}')
                        respawns[b.i] = respawns.get(b.i, 0) + 1
                    finally:
                        dead_since[b.i] = time.time()
                        act.install(); act.p.write(act.data, b'\x01')
            # 05:10: line of sight for every bot and its target, answered by the game each tick (actions.LOS_CAVE)
            # 05:32: OFF by default (USE_LOS): a 10-min run with it crashed the game at eboot 0x7D6737 when all bots
            # lost their bodies at once; likely a request naming a body destroyed that tick. Needs a handle check.
            try:
                if not USE_LOS:
                    raise OSError('line of sight off')
                res_ = act.los_results(len(los_map))
                for (bb_, tid_), r_ in zip(los_map, res_):
                    bb_.los_seen[tid_] = (r_, now)
                    if r_ and bb_.target and bb_.target[0] == tid_:
                        bb_.seen_t = now                # 17:40: when this bot last saw its target
                    los_stat[r_ and 1 or 0] += 1
                if True:              # 11:45: fresh handles every loop (a stale handle in a request crashed 0x7D6737)
                    pent_t[0] = now
                    pent.clear()
                    for j_ in range(12):
                        try:
                            h_ = game.p.u(firetest._team_obj(game, j_) + 0x54, 'I')
                            if h_ not in (0, 0xFFFFFFFF) and actions.pose(game, j_):
                                pent[j_] = h_
                        except OSError:
                            pass
                    PENT.clear(); PENT.update(pent)
                req_, los_map = [], []
                lpos_ = {}
                for j_ in pent:                      # one pose read per player per tick
                    try:
                        pz_ = actions.pose(game, j_)
                        if pz_:
                            lpos_[j_] = pz_[0]
                    except OSError:
                        pass
                LOS_TURN[0] = (LOS_TURN[0] + 1) % max(1, len(brains))
                for b_ in brains[LOS_TURN[0]:] + brains[:LOS_TURN[0]]:   # 17:40: 32 pairs a tick - bots take turns first
                    if b_.i not in pent:
                        continue
                    # 15:10 audit: every enemy player, not only the current target (max 32 pairs per tick), so a bot can
                    # pick the enemy it can SEE over the nearest one behind a wall
                    want_ = [j_ for j_ in pent if j_ != b_.i and team_of(j_) != b_.team]
                    # 14 Dec 17:40: 11 bots x 6 enemies is over the 32 pairs a tick, so the last bots never learned what
                    # they could see. Each bot asks for its target and its 2 nearest enemies (about 33 pairs for 11 bots)
                    mp_ = lpos_.get(b_.i)
                    if mp_ is not None:
                        want_.sort(key=lambda j_: math.dist(mp_[:2], lpos_.get(j_, (1e9, 1e9, 0))[:2]))
                    tgt_ = b_.target[0] if b_.target else None
                    want_ = ([tgt_] if tgt_ is not None and tgt_ in want_ else []) + [j_ for j_ in want_ if j_ != tgt_][:2]
                    if b_.target and isinstance(b_.target[0], tuple):
                        want_.append(b_.target[0])
                    # in PvE a bot only
                    # ever learned the line of sight to its current target, so it could not pick one it can see. Ask
                    # for its 2 nearest AI enemies too (targets() then prefers the seen ones)
                    if PVE and mp_ is not None and ENEMIES:
                        tid0_ = b_.target[0] if b_.target else None
                        near_ = sorted((k_ for k_, e_ in ENEMIES.items() if e_.get('pos') and e_.get('th') and k_ != tid0_),
                                       key=lambda k_: math.dist(mp_[:2], ENEMIES[k_]['pos'][:2]))[:2]
                        # in the raid the ones its job ranks first, not the nearest (a Hobgoblin on a ledge 50 m off
                        # was its target, found hidden, dropped, forgotten a second later and its target again), and the Templar
                        # while he only shoots
                        rk_ = [k_ for _, k_ in getattr(b_, 'raid_rank', ()) if k_ != tid0_ and k_ in ENEMIES and ENEMIES[k_].get('th')] if RAID is not None and RAID.on else ()
                        want_ += [*rk_[:3]] if rk_ else near_
                        if RAID is not None and RAID.on and RAID.watch is not None and RAID.watch not in want_:
                            want_.append(RAID.watch)
                    for tid_ in want_:
                        th_ = ENEMIES.get(tid_, {}).get('th') if isinstance(tid_, tuple) else pent.get(tid_)
                        if th_ and len(req_) < 32:
                            req_.append((pent[b_.i], th_)); los_map.append((b_, tid_))
                act.los_request(req_)
            except OSError:
                pass
            while SUPER_EVENTS:
                t_, i_, g_ = SUPER_EVENTS.pop(0)
                try:
                    p_ = actions.pose(game, i_)[0]
                    p0_ = actions.pose(game, 0)[0]
                    w_ = f'{math.dist(p_[:2], p0_[:2]):.0f} m from you'
                except Exception:  # noqa: BLE001
                    w_ = ''
                say(f'brains: SUPER: bot {i_} has a new gun {g_} in hand 2 s after its tap ({w_})')
            if CONTROL is not None:
                CONTROL.update(now, dict(POSES), team_of)
            if RAY_NAV:
                try:
                    ray_tick(act, brains, dict(POSES), now)
                except Exception:  # noqa: BLE001
                    RAY_STATS['ray_fail'] += 1
            try:
                nav_watch(now, say)
            except Exception as e_:  # noqa: BLE001
                SC['nav_watch_errors'] = SC.get('nav_watch_errors', 0) + 1
                if SC['nav_watch_errors'] <= 3:
                    say(f'brains: nav watch error: {e_!r}')
            if COACH is not None:
                try:
                    COACH.tick(brains, dict(POSES), now)
                except Exception as e_:  # noqa: BLE001
                    SC['coach_errors'] = SC.get('coach_errors', 0) + 1
                    if SC['coach_errors'] <= 3:
                        say(f'brains: COACH error: {e_!r}')
            if TEACHER is not None:
                try:
                    TEACHER.tick(brains, dict(POSES), now)
                except Exception as e_:  # noqa: BLE001
                    TEACHER.errors += 1
                    if TEACHER.errors <= 3:
                        say(f'brains: TEACHER error: {e_!r}')
            for b in brains:
                if CONTROL is not None:
                    OBJECTIVE = CONTROL.goal(b.i)        # each bot's own zone for its step (None: fight as usual)
                try:
                    st = b.step(now)
                except OSError as exc:
                    st = {'bot': b.i, 'error': str(exc)}
                if st and int((now - t0) * 2) != int((now - t0 - 1.0 / hz) * 2):
                    log.append(st)
            if shot_every and shot_fn and now - last_shot > shot_every:
                k += 1
                last_shot = now
                try:
                    shot_fn(os.path.join(shot_dir, f'shot-brains-{(k - 1) % 12 + 1}.bmp'))   # 12 kept, cycled
                except OSError:
                    pass
            if int(now - t0) // 60 != int(now - t0 - 1.0 / hz) // 60:     # learning saved every minute
                try:
                    json.dump(memory, open(MEM, 'w'), indent=1)
                    smap.save()
                    if isinstance(NAV, FloorNav):
                        NAV.save()
                except OSError:
                    pass
            time.sleep(max(0.0, 1.0 / hz - (time.time() - now)))
    finally:
        def last_(fn_):                     # (the game may be closed: nothing to take back then, and what was learned is still kept)
            try:
                fn_()
            except OSError as e_:
                SC['end_err'] = repr(e_)[:120]
        last_(act.off)
        for b_ in brains:                   # a bot that borrowed your identity for an ability gets its own back
            try:
                b_.ability_swap(float('inf'), False)
            except Exception:  # noqa: BLE001
                pass
        if GODAIM:
            last_(GODAIM.uninstall)
        last_(act.uninstall)
        if tap is not None:
            last_(tap.uninstall)
        json.dump(memory, open(MEM, 'w'), indent=1)
    moved = {}
    for b in bots:
        ps = [s['pos'] for s in log if s.get('bot') == b and 'pos' in s]
        if len(ps) > 1:
            moved[b] = round(sum(math.dist(ps[n][:2], ps[n + 1][:2]) for n in range(len(ps) - 1)), 1)
    say(f'brains: game-team writes per bot {team_writes}')
    for b_ in brains:
        learner.end(b_, time.time(), False, say)
    try:
        json.dump(memory, open(MEM, 'w'), indent=1)
        smap.save()
        if isinstance(NAV, FloorNav):
            NAV.save()
            say(f'brains: floor nav learned: {len(NAV.c)} cells, {sum(len(v) for v in NAV.links.values())} walked links, {len(NAV.bad)} stuck cells')
    except OSError:
        pass
    gh_ = sum(v_[0] for z_, v_ in HITZ.items() if z_ > 0.12); gc_ = sum(v_[1] for z_, v_ in HITZ.items() if z_ > 0.12)
    say(f'brains: precision of gun hits (hits reported above 0.12 m; the ones at the pose point are melee / splash / '
        f'abilities): {gc_}/{gh_} = {100.0 * gc_ / max(1, gh_):.0f}%; per victim crit spot: ' +
        str({k_: (head_offset(k_, 15), len(v_)) for k_, v_ in CRIT_OFF.items() if k_.startswith('p')}))
    say('brains: hits by height above the pose point (m: hits, precision %, mean horizontal offset m): ' +
        str({z_: (v_[0], round(100.0 * v_[1] / v_[0]), round(v_[2] / v_[0], 2)) for z_, v_ in sorted(HITZ.items()) if v_[0] >= 3}))
    say(f'brains: precision-hit spot in the target frame (forward, side, up; median): bots {head_offset("bot")} '
        f'({len(CRIT_OFF.get("bot", []))}), you {head_offset("you")} ({len(CRIT_OFF.get("you", []))}); '
        f'aim moved by it {SC.get("head_off_used", 0)} steps')
    say(f'brains: crit height for crouched/sliding targets: {CRIT_CROUCH[1]:.2f} m over {CRIT_CROUCH[0]} precision hits')
    say(f'brains: hits (all, precision) per player from the game: {hit_stats}; crit height learned '
        f'{learner.m.get("crit_z", 0):.2f} m over {learner.m.get("crit_n", 0)} precision hits')
    errs = [e for b_ in brains for e in b_.aim_err_log]
    if errs:
        import statistics as _st
        for lo, hi in ((0, 10), (10, 25), (25, 200)):
            sel = [e for e in errs if lo <= e[0] < hi]
            if sel:
                ye = [e[1] for e in sel]; pe = [e[2] for e in sel]
                say(f'brains: REAL look error at trigger pulls, {lo}-{hi} m ({len(sel)} pulls): yaw mean {_st.mean(ye):+.3f} '
                    f'abs {_st.mean(abs(x) for x in ye):.3f} rad; pitch mean {_st.mean(pe):+.3f} abs {_st.mean(abs(x) for x in pe):.3f} rad '
                    f'(miss at range ~ {_st.mean(abs(x) for x in ye) * (lo + hi) / 2 if hi < 200 else 0:.2f} m sideways)')
        bad_ = [e for e in errs if len(e) >= 8 and abs(e[2]) > 0.25]
        say(f'brains: pulls with the REAL pitch > 0.25 rad off ({len(bad_)} of {len(errs)}): look-vs-command pitch '
            f'{[round(e[4], 2) for e in bad_[:12]]}; pitch error {[round(e[2], 2) for e in bad_[:12]]}; dist {[e[0] for e in bad_[:12]]}')
        ext = [e for e in errs if len(e) >= 8]
        if ext:
            for lo, hi in ((0, 10), (10, 25), (25, 200)):
                sel = [e for e in ext if lo <= e[0] < hi]
                if sel:
                    say(f'brains: look vs COMMAND {lo}-{hi} m ({len(sel)}): yaw mean {_st.mean(e[3] for e in sel):+.3f} abs '
                        f'{_st.mean(abs(e[3]) for e in sel):.3f}; pitch mean {_st.mean(e[4] for e in sel):+.3f}; flick err left in '
                        f'command abs {_st.mean(abs(e[5]) for e in sel):.3f}; own turn rate abs {_st.mean(abs(e[6]) for e in sel):.2f} rad/s; '
                        f'target bearing rate abs {_st.mean(abs(e[7]) for e in sel):.2f} rad/s')
        json.dump(errs, open(os.path.join(HERE, 'aim-errors.json'), 'w'))
    say(f'brains: trigger pulls per bot {dict((b_.i, b_.pulls) for b_ in brains)}')
    say(f'brains: aim calibration (best pitch offset per range: offset, [shots, hits]): {AIMCAL.best()}')
    say(f'brains: kills credited {kills_by}; spawn map: {len(smap.spawns)} native spawns, {len(smap.floor)} floor cells; '
        f'learned knobs {dict((k_, round(v_, 3)) for k_, v_ in learner.m["best"].items())}')
    say(f'brains: path length per bot {moved}; respawns {respawns}; game ticks (action updates) {act.ticks()}; '
        f'brain loops {SC.get("loops", 0)} ({SC.get("loops", 0) / max(1.0, secs):.1f}/s)')
    say(f'brains: held weapon (reserve, magazine) every 10 s: {ammo_log[-12:]}')
    say(f'brains: bot actions as the game held them (flags, +0x34, +0x38, +0x78, +0x80): {act_seen}')
    memory['_enemy_crit'] = {k_: v_[-200:] for k_, v_ in ENEMY_CRIT.items()}
    if PVE:
        say(f'brains: ENEMY hits per type (hits, crits, damage): {enemy_hits}')
        say(f'brains: SYNTHETIC bot damage on enemies: {SYNTH}')
        say(f'brains: enemy health offsets checked (type|offset: [zero writes, enemies that then vanished]) {HP_VERIFY}')
        say(f'brains: enemy max health learned from your hits: {ENEMY_MAXH}')
        say(f'brains: revives (strike mode): {REVIVES}, interact control: {USE_CONTROL}')
        say(f'brains: bot revives (teammates): {BOT_REVIVES}')
        say(f'brains: ENEMY kills per bot per type: {enemy_kills}')
        say(f'brains: ENEMY crit height per type (median, n): ' + str({k_: (round(enemy_head(k_), 2), len(v_)) for k_, v_ in ENEMY_CRIT.items()}))
        say(f'brains: WEAPON per kind of enemy and range (slot: shots, hits, damage per s of trigger): {WEAP.table()}'); say(f'brains: AIM HEIGHT per kind (m over the part: shots, damage a shot): {AIMZ.table()}')
        say(f'brains: WEAK SPOT per enemy (where from its body part; critical hits of all): {WEAK.table()}')
        say(f"brains: hits on enemies {SC.get('pve_hits', 0)}, critical {SC.get('pve_crits', 0)} = {100 * SC.get('pve_crits', 0) / max(1, SC.get('pve_hits', 0)):.0f} %")
    for b_ in brains:
        if b_.who:
            r_ = sorted(SC.get('person_react', {}).get(b_.i, []))
            h_ = sum(getattr(b_, 'hits_by_slot', {}).values())
            say(f'people: bot {b_.i} team {b_.team} {b_.who}: {b_.who.kills} kills, {b_.who.deaths} deaths, hit with {h_} of {b_.real_shots} real shots, '
                f'reaction {_med(r_)} s over {len(r_)} sights ({r_[:1]} to {r_[-1:]}), mood {b_.who.mood:+.2f}')
    rs_ = sum(b_.real_shots for b_ in brains); hs_ = sum(v_[0] for v_ in hit_stats.values())
    say(f'brains: hits on YOU (player 0) per bot: {HIT_YOU}')
    say(f'brains: explore {EXPLORE}: frontier goals {SC.get("frontiers", 0)}; wall-hug re-goals {SC.get("wall_hugs", 0)}')
    if isinstance(NAV, FloorNav):
        say(f'brains: floor nav trap cells (no way back out, never routed into): {len(NAV.traps())} of {len(NAV.c)}')
    say(f'brains: double jumps {SC.get("double_jumps", 0)}; climbs {SC.get("climbs", 0)}; jumps refused in the air {SC.get("air_jumps_blocked", 0)}')
    say(f'brains: own-grenade self-damage details (last 15): {SELF_NADE[-15:]}')
    say(f'brains: super press traces (t after press, charge, held weapon, slot), last 8: {dict(list(SUPER_TRACE.items())[-8:])}')
    say(f'brains: super taps {SC.get("super_presses", 0)}: new gun 0.3-1.6 s after {SC.get("supers_out", 0)}, '
        f'of which held 2 s+ (counted as supers) {SC.get("supers_real", 0)}, swaps not supers {SC.get("supers_false", 0)}')
    say(f'brains: target in sight, lock-on held fire because (steps): {WHYNOT}')
    if CONTROL is not None:
        say('brains: ' + CONTROL.report())
    say(f'brains: bots sent through the kill plane out of trap cells: {SC.get("trap_drops", 0)}')
    for h_ in SELFHIT[-12:]:
        say(f'brains:   self-hit bot {h_["bot"]} hit at {h_["hit"]} bot at {h_["bot_at"]} target at {h_["target_at"]} dmg {h_["dmg"]}')
    if STRIKE_ROUTE:
        say(f'brains: STRIKE ROUTE: front at point {ROUTE_PROG[0]} of {len(STRIKE_ROUTE)} ({ROUTE_PROG[0] * 3} m of the walked path); '
            f'engage steps {SC.get("route_engage", 0)}, advance steps {SC.get("route_advance", 0)}, yield steps (priority) {SC.get("route_yield", 0)}, leash steps (back to the section) {SC.get("route_leash", 0)}, your jumps copied {SC.get("route_jumps", 0)}, super trigger pulses {SC.get("super_fire_steps", 0)}, steps held for the script (squads alive) {SC.get("route_wait", 0)}, your Guardian stepped {SC.get("tail_hops", 0)} route points (now at {TAIL_K[0]}), uses tried {_SF["uses"]}')
        if RESCUE_LOG:
            from collections import Counter as _C
            cells_ = _C(f'{round(r_[2][0] / 5) * 5},{round(r_[2][1] / 5) * 5}' for r_ in RESCUE_LOG)
            say(f'brains:   LAB rescues (bot stuck 40 s, put on the front): {SC.get("rescues", 0)}; where (5 m cells): {cells_.most_common(10)}')
        for r_ in STRAGGLE_LOG:
            say(f'brains:   LAB: squads the script still waited on with no enemy tracked for {STRAGGLE_S:.0f} s, counted as fallen: t {r_[0]} s {r_[1]}')
        for r_ in ROUTE_LOG[-15:]:
            say(f'brains:   front moved: t {r_[0]} s point {r_[1]} at {r_[2]} by bot {r_[3]}')
        say(f'brains: PATH: steps aimed past a bend held back {SC.get("route_bends", 0)}, at a wall the rays saw '
            f'{SC.get("route_walls", 0)}, rays clear/blocked {RAY_STATS.get("look_clear", 0)}/{RAY_STATS.get("look_blocked", 0)}, '
            f'rejoins {SC.get("route_rejoin", 0)}, places found again {SC.get("route_relocs", 0)}, no AI-mesh route '
            f'{SC.get("nav_noroute", 0)}, hidden enemies not hunted {SC.get("route_hidden_skip", 0)}, laser-mesh guard '
            f'{SC.get("hazard_guard", 0)} steps')
        if TEACHER is not None:
            for l_ in TEACHER.report():
                say(l_)
            TEACHER.close()
    for l_ in (COACH.report() if COACH is not None else []):          # (in a raid as well, not on a strike's route only)
        say(l_)
    say(f'brains: PvE aim points: {SC.get("pve_aim_self", 0)} lock steps aimed within 3 m of the bot itself; '
        f'GOD_FWD {GOD_FWD}; aim-to-bot m quartiles {sorted(a_[5] for a_ in AIMSELF)[len(AIMSELF)//4::max(1, len(AIMSELF)//4)] if AIMSELF else None}')
    for a_ in [a_ for a_ in AIMSELF if a_[5] < 3.0][-8:] + AIMSELF[-4:]:
        say(f'brains:   aim sample bot {a_[0]} target {a_[1]} bot at {a_[2]} aim point {a_[3]} target listed at {a_[4]} ({a_[5]} m)')
    say(f'brains: grenades thrown {SC.get("grenades", 0)}; self-damage events {SC.get("self_hits", 0)} ({SC.get("self_hits_nade", 0)} within 4 s of its own grenade); super presses {SC.get("super_presses", 0)}')
    say(f'brains: aim-data clear on (your crosshair fields +0x90/+0xB0 never reach the bots); longest override list {SC.get("over_max", 0)} of 30')
    say(f'brains: magnetism: {MAGNET_M} m short of the target, p {MAGNET_P}; steps with it {SC.get("magnet_steps", 0)}')
    say(f'brains: lock-on (in-game aim cave): {"on" if (GODAIM and GOD_ON) else "off"}; bots switched to Python aim after a bad cave value: {sorted(GOD_BAD)} ({SC.get("god_insane", 0)} times)')
    say(f'brains: PvE: lock-on steps on AI targets {SC.get("pve_lock", 0)}, aim point far from the enemy {SC.get("pve_aim_far", 0)}, '
        f'empty heavy refused {SC.get("heavy_empty_refused", 0)}, real ammo {REAL_AMMO}')
    try:
        scorecard(say, brains)
    except Exception as e_:  # noqa: BLE001
        say(f'brains: scorecard failed: {e_}')
    say('brains: seconds per state per bot: ' + str({b_.i: {k_: round(v_) for k_, v_ in b_.state_time.items()} for b_ in brains})
        + ' | state changes ' + str({b_.i: getattr(b_, 'state_changes', 0) for b_ in brains})
        + ' | high-ground repositions ' + str({b_.i: getattr(b_, 'repos', 0) for b_ in brains}))
    say('brains: fire funnel per bot (steps with a target -> seen -> crosshair on -> in range -> not reloading): ' +
        str({b_.i: getattr(b_, 'fire_stats', None) for b_ in brains}) + ' | air holds ' + str({b_.i: getattr(b_, 'air_holds', 0) for b_ in brains}))
    a_ = AIRSTAT
    say(f'brains: shooting in the air: {a_[0]} real shots, {a_[1]} hits ({100.0 * a_[1] / max(1, a_[0]):.1f}%) vs on the ground '
        f'{a_[2]} shots, {a_[3]} hits ({100.0 * a_[3] / max(1, a_[2]):.1f}%); air fire {"on" if air_fire_ok() else "off (data)"}')
    ct_ = sorted(SC.get('contact', []))
    say(f'brains: hunt -> fight: {len(ct_)} contacts, median {_med(ct_)} s, slowest {ct_[-5:]}; stuck hotspots (5 m cell x,y,z: '
        f'count) {sorted(SC.get("stuck_at", {}).items(), key=lambda kv: -kv[1])[:8]}')
    say('brains: reloads ' + str({k_: SC.get(k_) for k_ in ('reloads', 'reload_early', 'reload_cancel', 'reload_steps', 'reload_steps_seen',
                                                          'reload_read_fail', 'reload_why', 'slide_fire', 'slot_switches', 'switch_why', 'swap_on_empty', 'l1r1_split', 'detours', 'climbs', 'stuck', 'heavy_vetoed')}))
    say(f'brains: REAL shots (magazine drops) {rs_} for {sum(b_.pulls for b_ in brains)} pulls; hits {hs_} -> '
        f'{100.0 * hs_ / max(1, rs_):.1f}% of real shots hit; by slot ' + str({b_.i: b_.real_by_slot for b_ in brains}))
    hsl_, rsl_ = {}, {}
    for b_ in brains:
        for k_, v_ in getattr(b_, 'hits_by_slot', {}).items():
            hsl_[k_] = hsl_.get(k_, 0) + v_
        for k_, v_ in b_.real_by_slot.items():
            rsl_[k_] = rsl_.get(k_, 0) + v_
    say('brains: hits / real shots by weapon slot (0 primary, 1 special, 2 heavy): ' +
        ', '.join(f'{k_}: {hsl_.get(k_, 0)}/{rsl_[k_]}' for k_ in sorted(rsl_)))
    say(f'brains: spawn sides {getattr(smap, "home", {})}, respawns that flipped side {getattr(smap, "flips", 0)}')
    say('brains: trigger modes learned (weapon: pulse/hold) ' + str({b_.i: {hex(k_): v_ for k_, v_ in b_.trig_mode.items()} for b_ in brains}))
    say('brains: strafe sign learned per bot ' + str({b_.i: (getattr(b_, 'strafe_sign', None), getattr(b_, 'strafe_votes', 0)) for b_ in brains}))
    say(f'brains: game line-of-sight answers: visible {los_stat[1]}, hidden {los_stat[0]}; targets left as hidden per bot '
        + str({b_.i: getattr(b_, 'los_blocks', 0) for b_ in brains}))
    say('brains: nav routes per bot ' + str({b_.i: getattr(b_, 'nav_routes', 0) for b_ in brains}))
    say(f'brains: damage events {tag1_n[0]}; unmatched victims (t, attacker, victim handle, hit, nearest enemy m), last 25: {unmatched[-25:]}')
    json.dump({'unmatched': unmatched, 'charge': {b_.i: getattr(b_, 'charge_hist', []) for b_ in brains},
               'enemies': {str(k_): v_ for k_, v_ in ENEMIES.items()}}, open(os.path.join(HERE, 'pve-debug.json'), 'w'))
    say('brains: super casts ' + str({b_.i: b_.super_log for b_ in brains if b_.super_log}))
    say('brains: super charge now ' + str({b_.i: getattr(b_, 'super_charge', None) for b_ in brains}))
    say('brains: supers used per bot ' + str({b_.i: getattr(b_, 'supers', 0) for b_ in brains}))
    say(f'brains: rays (respawn checks / ray navigation): {RAY_STATS}; stuck events {SC.get("stuck", 0)}, climbs {SC.get("climbs", 0)}, wall-hug re-goals {SC.get("wall_hugs", 0)}; shot-path holds {SC.get("shot_hold", 0)}, top blockers (+0x44) {[(hex(k), v) for k, v in sorted(SHOT_BLOCKERS.items(), key=lambda kv: -kv[1])[:6]]}')
    say('brains: firing share per bot ' + str({b_.i: f'{100.0 * sum(1 for s_ in log if s_.get("bot") == b_.i and s_.get("fire")) / max(1, sum(1 for s_ in log if s_.get("bot") == b_.i and s_.get("target") is not None)):.0f}% of samples with a target, shots {b_.shots}' for b_ in brains}))
    say(f'brains: +{DEAD_FLAG:#x} values seen per bot (loop counts): {flag_seen}')
    if watch is not None:
        watch.report(say)
    return log


class Single:
    """The old single-bot API (bodylab 'brain'): one bot, wandering / chasing anyone."""
    def __init__(self, game, index, say):
        self.g, self.i, self.say = game, index, say

    def run(self, secs=60, hz=15):
        return run_team(self.g, [self.i], self.say, secs, hz)


Brain_ = Brain
