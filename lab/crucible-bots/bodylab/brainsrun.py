# SPDX-License-Identifier: GPL-2.0-or-later
# ADDRESS PROVENANCE: every eboot address, offset and code site in this file is for build 56578 (the 01.33 eboot).
# Source: unverified. Read from the client's code in live lab sessions (emulator a5784ec); no Ghidra export or
# capture backs them yet. Re-derive before trusting them (see README.md).
"""py job: on the open game: localize bots 1-5 and run the brains for N s (default 300). Log -> auto-run.txt style lines."""
import os, sys, time
HERE = os.path.dirname(os.path.abspath(__file__)); MOD = os.path.dirname(HERE)
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(MOD, 'lab')); sys.path.insert(0, os.path.join(MOD, 'director'))
import lab, brain, firetest, phantom
if 'pve' in sys.argv[2:] or 'pveonly' in sys.argv[2:]:
    brain.PVE = True
if 'pveonly' in sys.argv[2:]:
    brain.PVE_ONLY = True
for a_ in sys.argv[2:]:
    if a_.startswith('map='):
        brain.MAP_KEY = a_[4:]
    if a_.startswith('route='):     # strike objective mode: route=RUN[:T0:T1][+RUN2[:T0:T1]...]
        # (training/runs/RUN/track.csv, one point per 3 m). Several recordings joined in order; a gap of more
        # than 15 m between two recordings (or inside one: a respawn) is filled from the nav mesh (GameNav.path)
        import csv as _csv, math as _m
        segs_ = []
        for part_ in a_[6:].split('+'):
            parts_ = part_.split(':')
            t0_ = float(parts_[1]) if len(parts_) > 1 else 0.0
            t1_ = float(parts_[2]) if len(parts_) > 2 else 1e9
            rows_ = list(_csv.DictReader(open(os.path.join(MOD, 'training', 'runs', parts_[0], 'track.csv'), encoding='utf-8')))
            world_ = brain.MAP_KEY if brain.MAP_KEY != 'default' else (rows_[0]['world'] if rows_ else None)
            seg_ = []
            segt_ = []                          # the run time of each kept point (jumps and triggers map to it)
            for r_ in rows_:
                if r_['world'] != world_ or not (t0_ <= float(r_['t']) <= t1_):
                    continue
                q_ = (float(r_['x']), float(r_['y']), float(r_['z']))
                if abs(q_[0]) + abs(q_[1]) < 1.0:     # (0, 0, 0) rows (no body: dead / loading) killed your Guardian
                    continue
                if not seg_ or _m.dist(q_, seg_[-1]) >= 3.0:
                    seg_.append(q_); segt_.append(float(r_['t']))
            # your jump presses (inputs.csv pad.cross going to 1) and the script triggers the client reported
            # (events.csv 'trigger 0x... reported') in this recording, as times
            run_dir_ = os.path.join(MOD, 'training', 'runs', parts_[0])
            jt_, tt_ = [], []
            try:
                for r_ in _csv.DictReader(open(os.path.join(run_dir_, 'inputs.csv'), encoding='utf-8')):
                    if r_['control'] == 'pad.cross' and float(r_['value'] or 0) > 0.5 and t0_ <= float(r_['t']) <= t1_:
                        jt_.append(float(r_['t']))
            except (OSError, KeyError, ValueError):
                pass
            try:
                for r_ in _csv.DictReader(open(os.path.join(run_dir_, 'events.csv'), encoding='utf-8')):
                    if r_['kind'] == 'trigger' and r_['detail'].startswith('trigger 0x') and r_['detail'].endswith('reported') \
                            and t0_ <= float(r_['t']) <= t1_:
                        tt_.append(float(r_['t']))
            except (OSError, KeyError, ValueError):
                pass
            segs_.append((seg_, segt_, jt_, tt_))
        pts_, fills_ = [], []
        jumps_, secs_ = set(), []
        nav_ = None
        for seg_, segt_, jt_, tt_ in segs_:
            base_ = None
            for q_ in seg_:
                if pts_ and _m.dist(q_, pts_[-1]) > 15.0:
                    try:
                        if nav_ is None:
                            nav_ = brain.GameNav(os.path.join(HERE, f'navmesh-{brain.MAP_KEY}.json'))
                        # avoid=X:Y:R[,X:Y:R] keeps the fill away from places (the fill can run through
                        # enemies off the recorded path)
                        av_ = [tuple(float(v) for v in t.split(':')) for a2_ in sys.argv[2:] if a2_.startswith('avoid=')
                               for t in a2_[6:].split(',')]
                        try:
                            p_ = [list(w) for w in nav_.nm.route(tuple(pts_[-1][:3]), tuple(q_[:3]), avoid=av_).points] if av_ else nav_.path(pts_[-1], q_)
                        except Exception:  # noqa: BLE001
                            p_ = None
                    except Exception:  # noqa: BLE001
                        p_ = None
                    if p_:
                        for w_ in p_[1:-1]:
                            while _m.dist(w_, pts_[-1]) > 3.0:
                                d_ = _m.dist(w_, pts_[-1])
                                pts_.append(tuple(pts_[-1][k] + (w_[k] - pts_[-1][k]) * 3.0 / d_ for k in range(3)))
                        fills_.append((len(pts_), round(_m.dist(pts_[-1], q_), 1)))
                if base_ is None:
                    base_ = len(pts_)
                pts_.append(q_)
            if seg_ and base_ is not None:
                nearest_ = lambda t_: base_ + min(range(len(segt_)), key=lambda q2_: abs(segt_[q2_] - t_))
                jumps_.update(nearest_(t_) for t_ in jt_)
                secs_ += [nearest_(t_) for t_ in tt_]
        brain.STRIKE_ROUTE[:] = pts_
        brain.ROUTE_JUMPS.clear(); brain.ROUTE_JUMPS.update(jumps_)
        brain.ROUTE_SECTIONS[:] = sorted(set(secs_))
        print(f'route: {len(jumps_)} jump points, sections end at {brain.ROUTE_SECTIONS}')
        print(f'route: {len(pts_)} points from {len(segs_)} recording(s); nav-mesh fills {fills_}')
        brain.FOLLOW = True               # strike rules (one team, respawn on the nav mesh), goal = the route
    if a_.startswith('aimz='):      # PvE aim height above the enemy's part (A/B for the self-hits)
        brain.PVE_AIM_Z = float(a_[5:])
    if a_.startswith('leash='):     # enemies further than this from you are not targets (arenas)
        brain.LEASH_M = float(a_[6:])
    if a_ == 'labaids':            # lab 'fall:' of stuck squads + rescue teleports (off by default)
        brain.LAB_AIDS = True
    if a_ == 'withyou':            # you play alongside: your Guardian is never moved, no uses done for you
        brain.WITH_YOU[0] = True
    if a_ == 'nolock':             # PvE without the in-game lock-on (Python aim), A/B for self-hits
        brain.PVE_LOCK = False
    if a_.startswith('fwd='):       # eye point this far ahead of the head (A/B for bots hitting themselves)
        brain.GOD_FWD = float(a_[4:])
if 'mixed' in sys.argv[2:]:       # 01:15 team A pro, team B normal
    brain.MIXED_SKILL = True
if 'mixedb' in sys.argv[2:]:      # 02:00 team B pro (the idle player 0 is on team A and feeds team B kills)
    brain.MIXED_SKILL = 'b'
if 'normal' in sys.argv[2:]:      # 01:00 A/B against the pro preset (brain.PRO, CB_SKILL)
    brain.PRO = False
if 'follow' in sys.argv[2:]:
    brain.FOLLOW = True
if 'los' in sys.argv[2:]:
    brain.USE_LOS = True
if 'focus0' in sys.argv[2:]:      # 13 Dec: every bot against you hunts YOU first (the 'can I get a kill' test)
    brain.FOCUS = 0
if 'nogod' in sys.argv[2:]:
    brain.GOD_ON = False
if 'nolos' in sys.argv[2:]:
    brain.USE_LOS = False
if 'norespawn' in sys.argv[2:]:
    brain.MAX_RESPAWNS = 0
if 'nospread' in sys.argv[2:]:
    brain.SPREAD_AT_START = False
if 'follow' in sys.argv[2:] and 'pveonly' in sys.argv[2:] and 'refill' not in sys.argv[2:]:
    brain.REAL_AMMO = True        # strike mode plays on the game's own ammo (no refills, no empty heavy)
if 'hitlog' in sys.argv[2:]:       # every HUD hit pair -> bodylab/hitlog.csv (ground truth, bots v enemies)
    brain.HITLOG = open(os.path.join(HERE, 'hitlog.csv'), 'a')
    brain.HITLOG.write('t,attacker,victim_player,victim_handle,x,y,z,health_before,shield_before,health_dmg,shield_dmg,crit\n')
if 'topped' in sys.argv[2:]:       # ammo always topped off for the bot tests (heavy still only when loaded)
    brain.REAL_AMMO = False
if 'unlimited' in sys.argv[2:]:    # every gun topped up, heavy too
    brain.REAL_AMMO = False
    brain.UNLIMITED = True
if 'nosynth' in sys.argv[2:]:   # bots' shots and melee never write enemy health; any enemy that
    brain.SYNTH_PVE = False       # dies was killed by the game's own damage (a real shot or your weapon)
g = lab.Game()
log = open(os.path.join(HERE, 'brainsrun.txt'), 'a')
def say(m):
    line = time.strftime('%H:%M:%S ') + m
    print(line); log.write(line + '\n'); log.flush()
r0 = phantom.player0(g); me = g.p.read(r0 + 0x620, 8)
BOTS = [i for i in range(1, 12) if g.p.u(r0 + i * phantom.STRIDE + 0x1660, 'I') != 0xFFFFFFFF]   # every added bot | 56578, unverified
# 01:35: only players the game really added: the salt (u16 at the record's +0, the handle's high half, as
# phantom.build_body forms it) is set. Stale records of slots 6-11 passed the definition test and got bodies
# rebuilt every 10 s ('handle 0x6', biped FAILED) until the game crashed (00:49:30, 01:00:17)
def _live(i):
    try:
        salt = g.p.u(r0 + i * phantom.STRIDE, 'H')
    except OSError:
        return False
    return salt not in (0, 0xFFFF)
BOTS = [i for i in BOTS if _live(i)]
# 04:45: stale records 6-11 can carry a salt too (run 04:31: bots [1..11] again): keep only the game's active players
try:
    _bits = int(phantom.players(g)['bits'], 16)
    BOTS = [i for i in BOTS if _bits >> i & 1]
except Exception as _e:  # noqa: BLE001
    print('active-player bits unreadable:', _e)
if brain.FOLLOW:   # 06:00 strike mode: only the bots that have a body now (old records from other sessions stay out)
    import actions as _ac
    def _has_body(i):
        try:
            return bool(_ac.pose(g, i))
        except OSError:
            return False
    # on a strike route the bots of THIS session that
    # are dead now are kept; the brain respawns them at the front (its normal rebuild after a death)
    if brain.STRIKE_ROUTE and 'alldead' not in sys.argv[2:]:
        _live_now = [i for i in BOTS if _has_body(i)]
        if not _live_now:
            print('route mode: no bot has a body; keeping all', BOTS, 'for respawn')
        else:
            BOTS = _live_now
    else:
        BOTS = [i for i in BOTS if _has_body(i)]
# brains started again mid-raid: the bots named here are the team, one that is dead at that moment too
for a_ in sys.argv[2:]:
    if a_.startswith('bots='):
        BOTS = [int(v) for v in a_[5:].split(',')]
# a bot with YOUR identity shooting you is the local player
# shooting himself, which the game likely ignores; and your identity is why their medals/supers are yours.
#   nolocal     no bot gets your identity
#   localallies only your teammates do (bot-vs-bot damage was thought to need a local attacker or victim)
LOCAL_MODE = 'none' if 'nolocal' in sys.argv[2:] else 'allies' if 'localallies' in sys.argv[2:] else 'all'
for i in BOTS:
    if LOCAL_MODE == 'none' or (LOCAL_MODE == 'allies' and brain.team_of(i) != brain.team_of(0)):
        continue
    own = bytearray(me); own[6] = i; own[7] = 0x40
    firetest.LOCALIZED[i] = bytes(own)
    firetest.localize(g, i, say)
say(f'bots {BOTS}, your identity given to: {LOCAL_MODE}')
say(f'bots {BOTS}')
# CB_AIMLOG=1, with enemies of the game's own: what every bot's aim did with them is written down (_private/tmp/aimlog-*.csv.gz)
if os.environ.get('CB_AIMLOG') == '1' and ('pveonly' in sys.argv[2:] or brain.PVE):
    try:
        import gzip
        _al = os.path.join(os.path.dirname(HERE), '_private', 'tmp', time.strftime('aimlog-%m%d-%H%M%S.csv.gz'))
        os.makedirs(os.path.dirname(_al), exist_ok=True)
        brain.AIMLOG[0] = gzip.open(_al, 'wt', compresslevel=1, encoding='ascii', errors='replace', newline='')
        brain.AIMLOG[0].write('t,bot,enemy,squad,m,off_side,off_up,held,mag,gun,state,x,y,z,shots\n')
        say(f'aim trace: {os.path.basename(_al)}')
    except OSError as _e:
        say(f'no aim trace: {_e}')
ROSTER = None
if 'people' in sys.argv[2:]:       # each bot is somebody (people.py): a character, a mood, and what they remember of you
    import people
    ROSTER = people.Roster(people.home())
    names = {i: n for i, n in people.seated().items() if i in BOTS}         # who they were added as; by hand nobody was asked yet
    brain.WHO.update(ROSTER.seat(names) if names else ROSTER.cast(BOTS, brain.team_of, 'pve' if brain.PVE_ONLY else 'pvp'))
    for i, who in sorted(brain.WHO.items()):
        say(f'people: bot {i} is {who}, on {"your" if brain.team_of(i) == brain.team_of(0) else "the other"} side')
try:
    brain.run_team(g, BOTS, say, float(sys.argv[1]) if len(sys.argv) > 1 else 300)
finally:
    if ROSTER is not None:
        ROSTER.remember(brain.WHO, brain.team_of)
