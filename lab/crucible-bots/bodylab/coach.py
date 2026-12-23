# SPDX-License-Identifier: GPL-2.0-or-later
"""The coach: the strike teacher's way, for raids, arenas and anything with no route of yours. Every number here is lab
tuning, not a value of the game.

The brain's rules are the instincts (follow you, hold what the script needs held, fight near you). The coach watches
every bot twice a second, gives stars for good habits and marks for bad ones, and turns each into a small change of
that bot's HABITS, which the brain reads every step. Habits are kept per world in brain-memory.json ('_habits'), so a
bot that learnt to slow down before the right plate's ledge does it from the start of the next run; a new bot starts
from the team's average.

  hold     (the bot has a plate / circle to hold)
           star  'held'       30 s inside its box             -> slow_m eases back toward 3 m (it may come in faster)
           mark  'overshot'   was inside, now 2 m+ outside     -> slow_m +1 m (slows down earlier next time)
           mark  'fell off'   4 m+ below its box               -> slow_m +1.5 m and no sprinting toward holds
           mark  'late'       not inside after (path / 4.5 m/s) + 15 s -> slow_m -0.5 m and sprinting allowed again
           mark  'off plate'  off its plate for TRUANT_S (5 s) after it was on it, again every 5 s it stays away
                              -> chase_m -5 m, sprinting back allowed, and DETENTION: until it
                              is back and 15 s more (10 s longer each time, up to 45) it ignores enemies beyond 15 m.
                              Excused: dead, or reviving someone.
  follow   (no hold)
           mark  'wandered'   the catch-up had to put it beside you -> chase_m -5 m (it hunts closer to you)
           star  'with you'   60 s with no catch-up and damage dealt -> chase_m +2 m (up to the leash)
  combat   mark  'idle'       no damage for 20 s with an enemy within 35 m -> chase_m +3 m (engages more)
  stuck    mark  'stuck'      put on its hold spot by the brain after 20 s with no way there -> slow_m +0.5 m
  raid     (raid.py tells it how each part's job went)
           star  'stopped him' / mark 'lost the plate'      the Praetorian who came for its plate -> boss_m -1 / +5 m (it starts
                                                                                          on him, with all it has, from further off)
           star  'won it back'                              a plate the Vex had
           star  'kept it clean' / mark 'let one through'   the bot's Conflux            -> guard_r +0.5 / -1 m (it stands closer)
           star  'Oracle down'   / mark 'Oracle missed'     the Oracle it was given      -> near_m +1 / -4 m (it goes nearer first)
           star  'kept him here' / mark 'let him go'        the Templar's ring           -> slow_m -0.5 m, sprinting allowed
           mark  'seen'          a Gorgon saw it before it saw you                       -> trail_m +3 m (it stays further back)
           mark  'lost the pillar'  a Praetorian shut the way to the past                -> guard_r -1 m
  death    noted per bot (deaths, time alive) for the class report.

Log: bodylab/teacher/coach-<date-time>.csv (t, world, phase, bot, event, why, x, y, z, habit, value) and a COACH line in
the brain log every minute. It is made from your game: keep it on your machine.
"""
import math
import os
import time

HABITS = {'slow_m': 3.0, 'chase_m': 40.0, 'sprint_hold': 1.0, 'guard_r': 8.0, 'near_m': 26.0, 'trail_m': 5.0, 'boss_m': 45.0}
LIMITS = {'slow_m': (2.0, 8.0), 'chase_m': (15.0, 60.0), 'sprint_hold': (0.0, 1.0), 'guard_r': (4.0, 12.0), 'near_m': (12.0, 34.0),
          'trail_m': (4.0, 20.0), 'boss_m': (30.0, 70.0)}
HELD_STAR_S = 30.0
LEFT_M = 2.0
FELL_M = 4.0
LATE_SPEED = 4.5
TRUANT_S = 5.0
LATE_PAD_S = 15.0
WITH_YOU_S = 60.0
IDLE_S = 20.0
ENEMY_NEAR_M = 35.0
REPORT_S = 60.0


class Coach:
    def __init__(self, brain_mod, say, memory, world, leash=None):
        self.B, self.say, self.world = brain_mod, say, world or 'default'
        self.memory = memory if isinstance(memory, dict) else {}
        book = self.memory.setdefault('_habits', {}).setdefault(self.world, {})
        self.book = book
        self.leash = leash
        # a bot new to this world starts from the team's average as it was saved (not from marks given this run)
        team = [v for v in book.values() if isinstance(v, dict)]
        self.start = {k: (sum(t.get(k, d) for t in team) / len(team) if team else d) for k, d in HABITS.items()}
        if leash:
            self.start['chase_m'] = min(self.start['chase_m'], leash)
        self.bots = {}
        self.cls = {}
        self.t0 = time.time()
        self.last_tick = 0.0
        self.last_report = time.time()
        self.f = None
        self.path = None
        try:
            d_ = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'teacher')
            os.makedirs(d_, exist_ok=True)
            self.path = os.path.join(d_, time.strftime('coach-%Y%m%d-%H%M%S.csv'))
            self.f = open(self.path, 'w', encoding='utf-8')
            self.f.write('t,world,phase,bot,event,why,x,y,z,habit,value\n')
            self.f.flush()
        except OSError:
            self.f = None

    # ---- habits -------------------------------------------------------------------------------------------------
    def habits(self, i):
        h = self.book.get(str(i))
        if h is None:
            h = dict(self.start)
            self.book[str(i)] = h
        return h

    def habit(self, i, key, default=None):
        return self.habits(i).get(key, HABITS.get(key, default))

    def adjust(self, i, key, delta, now, me, event, why):
        lo, hi = LIMITS[key]
        if key == 'chase_m' and self.leash:
            hi = min(hi, self.leash)
        h = self.habits(i)
        old = h.get(key, HABITS[key])
        h[key] = max(lo, min(hi, old + delta))
        self.log(now, i, event, why, me, key, h[key])
        if abs(h[key] - old) > 1e-6:
            self.say(f'COACH: bot {i} {event} ({why}): {key} {old:.1f} -> {h[key]:.1f}')

    def tally(self, i):
        return self.cls.setdefault(i, {'stars': 0, 'marks': 0, 'held_s': 0.0, 'overshot': 0, 'fell': 0, 'late': 0,
                                       'wandered': 0, 'idle': 0, 'stuck': 0, 'truant': 0, 'off_s': 0.0, 'deaths': 0, 'kills': 0, 'dmg': 0.0})

    def log(self, now, i, event, why, me, key='', value=''):
        if self.f is None:
            return
        try:
            x_, y_, z_ = (round(v, 1) for v in me[:3]) if me else ('', '', '')
            ph_ = self.B.current_phase()
            self.f.write(f'{now - self.t0:.1f},{self.world},{"" if ph_ is None else ph_},{i},{event},'
                         f'{str(why).replace(",", ";")},{x_},{y_},{z_},{key},'
                         f'{value if value == "" else round(value, 2)}\n')
            self.f.flush()
        except (OSError, ValueError, TypeError):
            pass

    def state(self, i):
        return self.bots.setdefault(i, {'spot': None, 'since': None, 'inside': False, 'was_inside': False,
                                        'inside_s': 0.0, 'held_star_t': None, 'late_marked': False, 'dmg': [],
                                        'catchup_t': -99.0, 'with_you_t': None, 'idle_t': None, 'alive': True})

    # ---- hooks from run_team --------------------------------------------------------------------------------------
    def on_damage(self, i, dmg, now):
        if i is None or not dmg or dmg <= 0:
            return
        st_ = self.state(i)
        st_['dmg'].append((now, float(dmg)))
        del st_['dmg'][:-200]
        self.tally(i)['dmg'] += float(dmg)

    def on_kill(self, i, now):
        if i is not None:
            self.tally(i)['kills'] += 1

    def on_catchup(self, i, now, me):
        st_ = self.state(i)
        st_['catchup_t'], st_['with_you_t'] = now, None
        self.tally(i)['wandered'] += 1
        self.tally(i)['marks'] += 1
        self.adjust(i, 'chase_m', -5.0, now, me, 'mark wandered', 'the catch-up put it beside you')

    def on_stuck(self, i, now, me):
        # put on its hold spot after 20 s with no way there: it will not sprint at a ledge next time and slows sooner
        self.tally(i)['stuck'] += 1
        self.tally(i)['marks'] += 1
        self.adjust(i, 'slow_m', 0.5, now, me, 'mark stuck', 'no way to its hold for 20 s')

    def raid(self, i, good, key, delta, now, me, event, why):
        # how the bot's job in a part of the raid went (raid.py)
        self.tally(i)['stars' if good else 'marks'] += 1
        jobs_ = self.tally(i).setdefault('jobs', {})
        jobs_[event] = jobs_.get(event, 0) + 1
        self.adjust(i, key, delta, now, me, f"{'star' if good else 'mark'} {event}", why)

    def on_death(self, i, now, me):
        self.tally(i)['deaths'] += 1
        self.log(now, i, 'death', '', me)

    def detained(self, i, now):
        d_ = self.state(i).get('detained')
        return d_ == 'away' or (isinstance(d_, float) and now < d_)

    # ---- twice a second ---------------------------------------------------------------------------------------------
    def tick(self, brains, poses, now):
        if now - self.last_tick < 0.5:
            return
        dt = 0.5 if self.last_tick == 0.0 else min(2.0, now - self.last_tick)
        self.last_tick = now
        B = self.B
        you = poses.get(0)
        holds = B.HOLD_JOB.get('spots', {})
        boxes = getattr(B, 'HOLD_BOXES', {})
        for b in brains:
            st_ = self.state(b.i)
            me = poses.get(b.i)
            if me is None:                      # dead: when it is back it is on its way again, not a truant
                if st_.setdefault('gone_t', now) + 3.0 < now:
                    st_['spot'] = None
                continue
            st_.pop('gone_t', None)
            spot = holds.get(b.i)
            if spot is not None:
                self.hold_tick(b, st_, me, spot, boxes.get(spot), now, dt)
            else:
                st_['spot'] = None
                self.follow_tick(b, st_, me, you, now)
            self.combat_tick(b, st_, me, now)
        if now - self.last_report >= REPORT_S:
            self.last_report = now
            self.say('COACH: ' + '; '.join(
                f'bot {i}: {c["stars"]}* {c["marks"]}x held {c["held_s"]:.0f}s chase {self.habit(i, "chase_m"):.0f}m '
                f'slow {self.habit(i, "slow_m"):.1f}m' for i, c in sorted(self.cls.items())))

    def hold_tick(self, b, st_, me, spot, box, now, dt):
        if st_['spot'] != spot:
            st_.update(spot=spot, since=now, inside=False, was_inside=False, ever_inside=False, inside_s=0.0,
                       held_star_t=None, late_marked=False, fell_marked=False, off_t=None)
            st_['need_s'] = LATE_PAD_S + math.dist(me[:2], spot[:2]) / LATE_SPEED
        inside = math.dist(me[:2], spot[:2]) <= 1.8 if box is None else B_in_box(me, box)
        if inside:
            st_['inside_s'] += dt
            self.tally(b.i)['held_s'] += dt
            if st_['held_star_t'] is None:
                st_['held_star_t'] = now
            elif now - st_['held_star_t'] >= HELD_STAR_S:
                st_['held_star_t'] = now
                self.tally(b.i)['stars'] += 1
                self.adjust(b.i, 'slow_m', -0.2 if self.habit(b.i, 'slow_m') > 3.0 else 0.0, now, me, 'star held',
                            f'{HELD_STAR_S:.0f} s inside its box')
            st_['was_inside'] = st_['ever_inside'] = True
            st_['off_t'] = None
            if st_.get('detained') == 'away':
                st_['detained'] = now + min(45.0, 15.0 + 10.0 * (self.tally(b.i)['truant'] - 1))
        else:
            st_['held_star_t'] = None
            low = (box[0][2] if box else spot[2]) - FELL_M
            # excused: reviving you or a teammate (it left on purpose)
            excused = bool(getattr(b, 'reviving', False)) or bool(getattr(b, 'revive_job', lambda: None)())
            if excused:
                st_['off_t'] = None
            elif st_['ever_inside']:
                self.tally(b.i)['off_s'] += dt
                if st_.get('off_t') is None:
                    st_['off_t'] = now
                elif now - st_['off_t'] >= TRUANT_S:
                    st_['off_t'] = now
                    st_['detained'] = 'away'
                    self.tally(b.i)['truant'] += 1
                    self.tally(b.i)['marks'] += 1
                    self.adjust(b.i, 'chase_m', -5.0, now, me, 'mark off plate', f'{TRUANT_S:.0f} s away from its plate')
                    self.adjust(b.i, 'sprint_hold', 1.0, now, me, 'mark off plate', 'sprint back')
            if excused:
                st_['was_inside'] = False
            elif st_['ever_inside'] and me[2] < low:
                st_['was_inside'] = False           # one mark per incident (not 'overshot' too when it climbs back)
                if not st_.get('fell_marked'):
                    st_['fell_marked'] = True
                    self.tally(b.i)['fell'] += 1
                    self.tally(b.i)['marks'] += 1
                    self.adjust(b.i, 'slow_m', 1.5, now, me, 'mark fell off', f'{me[2]:.1f} below its box')
                    self.adjust(b.i, 'sprint_hold', -1.0, now, me, 'mark fell off', 'no sprinting toward holds')
            elif st_['was_inside'] and math.dist(me[:2], spot[:2]) > LEFT_M + 1.8:
                st_['was_inside'] = False
                self.tally(b.i)['overshot'] += 1
                self.tally(b.i)['marks'] += 1
                self.adjust(b.i, 'slow_m', 1.0, now, me, 'mark overshot', 'left its box while holding')
            if not st_['late_marked'] and not st_['ever_inside'] and now - st_['since'] > st_.get('need_s', 30.0):
                st_['late_marked'] = True
                self.tally(b.i)['late'] += 1
                self.tally(b.i)['marks'] += 1
                self.adjust(b.i, 'slow_m', -0.5, now, me, 'mark late', f'not in its box after {now - st_["since"]:.0f} s')
                self.adjust(b.i, 'sprint_hold', 1.0, now, me, 'mark late', 'sprinting toward holds allowed')
        if me[2] >= (box[0][2] if box else spot[2]) - 1.0:
            st_['fell_marked'] = False

    def follow_tick(self, b, st_, me, you, now):
        if you is None:
            return
        if st_['with_you_t'] is None:
            st_['with_you_t'] = now
        elif now - st_['with_you_t'] >= WITH_YOU_S:
            st_['with_you_t'] = now
            dealt = sum(d for t, d in st_['dmg'] if now - t < WITH_YOU_S)
            if dealt > 0 and now - st_['catchup_t'] > WITH_YOU_S:
                self.tally(b.i)['stars'] += 1
                self.adjust(b.i, 'chase_m', 2.0, now, me, 'star with you', f'{WITH_YOU_S:.0f} s with you, {dealt:.0f} damage')

    def combat_tick(self, b, st_, me, now):
        B = self.B
        r_ = getattr(B, 'RAID', None)
        if r_ is not None and (r_.quiet(b.i) or r_.still(b.i, me)):
            st_['idle_t'] = None                # told to sneak or to stand: not idle
            return
        near = any(e.get('pos') and now - e.get('seen', 0.0) < 3.0 and math.dist(e['pos'][:2], me[:2]) < ENEMY_NEAR_M
                   for e in list(B.ENEMIES.values()))
        dealt = any(now - t < IDLE_S for t, _ in st_['dmg'])
        if near and not dealt:
            if st_['idle_t'] is None:
                st_['idle_t'] = now
            elif now - st_['idle_t'] >= IDLE_S:
                st_['idle_t'] = now
                self.tally(b.i)['idle'] += 1
                self.tally(b.i)['marks'] += 1
                self.adjust(b.i, 'chase_m', 3.0, now, me, 'mark idle', f'no damage for {IDLE_S:.0f} s with an enemy near')
        else:
            st_['idle_t'] = None

    def report(self):
        lines = ['COACH class report (' + self.world + '):']
        for i, c in sorted(self.cls.items()):
            h = self.habits(i)
            lines.append(f'  bot {i}: {c["stars"]} stars, {c["marks"]} marks (overshot {c["overshot"]}, fell {c["fell"]}, '
                         f'late {c["late"]}, stuck {c["stuck"]}, off plate {c["truant"]}x {c["off_s"]:.0f} s, wandered {c["wandered"]}, idle {c["idle"]}), held {c["held_s"]:.0f} s, '
                         f'kills {c["kills"]}, damage {c["dmg"]:.0f}, deaths {c["deaths"]}; habits slow {h["slow_m"]:.1f} m, '
                         f'chase {h["chase_m"]:.0f} m, sprint to holds {"yes" if h["sprint_hold"] >= 0.5 else "no"}'
                         + (', raid: ' + ', '.join(f'{k} {n}x' for k, n in sorted(c['jobs'].items())) if c.get('jobs') else ''))
        return lines


def B_in_box(q, box):
    mn_, mx_ = box
    return all(mn_[k] <= q[k] <= mx_[k] for k in range(2)) and mn_[2] - 1.5 <= q[2] <= mx_[2] + 1.5
