# SPDX-License-Identifier: GPL-2.0-or-later
"""Who the bots are: a cast of made-up players who come back from session to session.

One brain (brain.py) drives every bot. A person is what differs: a kind, a character of their own, and a mood that moves while they play.

  grinder   plays to play with you: stays close, helps, average aim
  sherpa    plays to get everybody through: good, calm, first at whoever is down
  sweat     plays to win: fast and accurate, goes for the head, goes their own way, takes a lost fight personally
  casual    plays for fun: slow to react, loose aim, wanders, runs when it hurts

  cast(...)       who is on now, and who of them sits where
  Player          one of them in this match: how fast, how exact, how brave right now (brain.py asks at each decision)
  Roster          everybody, and what they remember; kept in one file on this PC

A character is made from the name, so a person is the same on every PC and needs no file; the file only holds what happened to them.
What they remember is what you did together: whoever has played with you often turns up more, sits on your side more, and stays closer.

The numbers are ours, not measurements of players. Nothing here reads or writes the game."""
import itertools
import json
import math
import os
import random
import time

from names import NAMES          # {kind: names}: a thousand

# kind: (mean of each trait, 0 to 1). skill: reaction and aim. nerve: how long they stand in a fight that goes badly. care: for whoever is
# down. near: how close to you. cool: how little a good or a bad run changes them.
TRAITS = ('skill', 'nerve', 'care', 'near', 'cool')
KINDS = {
    'grinder': (0.55, 0.55, 0.65, 0.85, 0.60),
    'sherpa': (0.75, 0.65, 0.95, 0.65, 0.90),
    'sweat': (0.92, 0.85, 0.30, 0.15, 0.35),
    'casual': (0.30, 0.35, 0.45, 0.40, 0.45),
}
SPREAD = 0.06                    # how much people of one kind differ (standard deviation)
# how often each kind turns up
OLD_FACES = 0.5                  # of the seats go to somebody you have met, once you know enough people: with a thousand there would be no regulars
ENOUGH = 16                      # that many
MIX = {'pvp': {'grinder': 3, 'sherpa': 1, 'sweat': 3, 'casual': 3}, 'pve': {'grinder': 5, 'sherpa': 3, 'sweat': 1, 'casual': 2}}

# What each kind likes to carry: [(primary, special, heavy), ...] by item hash, as the game knows them (ps4/fixtures/56578/items). A sweat has what
# won in the Crucible, a sherpa what works in a raid, a grinder what dropped, a casual whatever looked nice.
GUNS = {
    'sweat': (
        (0xE8B9726B, 0xD7F06893, 0xA7643C92),   # Thorn, Matador 64, Truth
        (0x91E0B931, 0xD7F06893, 0xA7643C92),   # The Last Word, Matador 64, Truth
        (0xBD1769DF, 0x1CFC07AF, 0xA7643C92),   # The Palindrome, Conspiracy Theory-D, Truth
        (0x43850CE1, 0x658D9391, 0xD471D331),   # Eyasluna, 1000-Yard Stare, Gjallarhorn
        (0xF2819087, 0x4CBB4F35, 0xA7643C92),   # Grasp of Malok, Party Crasher +1, Truth
        (0x45F641BE, 0x4CBB4F35, 0xA7643C92),   # Doctrine of Passing, Party Crasher +1, Truth
    ),
    'sherpa': (
        (0x56CD9BF8, 0xFCDB4B9E, 0xD471D331),   # Fatebringer, Ice Breaker, Gjallarhorn
        (0x56CD9BF8, 0x658D9391, 0xD471D331),   # Fatebringer, 1000-Yard Stare, Gjallarhorn
        (0x13156AF2, 0xFCDB4B9E, 0xD471D331),   # Blind Perdition, Ice Breaker, Gjallarhorn
    ),
    'grinder': (
        (0x479A89F2, 0x3EE168D6, 0xD471D331),   # Hawksaw, Party Crasher +1, Gjallarhorn
        (0x50474A09, 0x4CBB4F35, 0xA7643C92),   # MIDA Multi-Tool, Party Crasher +1, Truth
        (0x7A85FBA6, 0x1CFC07AF, 0xA7643C92),   # Monte Carlo, Conspiracy Theory-D, Truth
        (0x7A85FBA5, 0x3EE168D4, 0xD471D331),   # SUROS Regime, Matador 64, Gjallarhorn
    ),
    'casual': (
        (0x68D66979, 0xB77F2BE7, 0xD471D331),   # Khvostov 7G-0X, Plan C, Gjallarhorn
        (0x462FFE27, 0xB1C1FC65, 0xA7643C92),   # Red Death, The Wormwood, Truth
        (0x462FFE26, 0xB77F2BE7, 0xA7643C92),   # Bad Juju, Plan C, Truth
        (0x91E0B930, 0xB9E3450C, 0xD471D331),   # Hawkmoon, Ice Breaker, Gjallarhorn
    ),
}

HEAD_UP = 0.23                   # m from the chest the bots aim at (brain.GOD_AIM_Z, 1.15) to where precision hits were counted (1.38, README)
WOBBLE_S = 0.35                  # s a hand keeps drifting the same way
MOOD_HALF_S = 60.0


def lerp(a, b, t):
    return a + (b - a) * max(0.0, min(1.0, t))


def character(name, kind):
    """{trait: 0..1}, and the hours somebody is usually on (first, how many): always the same for a name."""
    rng = random.Random(f'{kind}:{name}')
    out = {t: max(0.02, min(0.98, rng.gauss(mean, SPREAD))) for t, mean in zip(TRAITS, KINDS[kind])}
    out['hours'] = (rng.randrange(24), rng.randint(6, 12))
    out['guns'] = rng.choice(GUNS[kind])
    return out


class Person:
    def __init__(self, name, kind, memory=None):
        self.name, self.kind = name, kind
        self.__dict__.update(character(name, kind))
        self.m = {'matches': 0, 'with_you': 0, 'against_you': 0, 'kills': 0, 'deaths': 0, 'last': 0, **(memory or {})}

    @property
    def bond(self):
        """How well you two know each other, 0 to 1, from the matches on one side: half way after five."""
        return 1.0 - 0.5 ** (self.m['with_you'] / 5.0)

    def on_at(self, hour):
        first, many = self.hours
        return (hour - first) % 24 < many


class Player:
    """A person in this match. Times are the caller's clock, in seconds."""

    def __init__(self, person, rng=None):
        self.p, self.rng = person, rng or random.Random()
        self.mood, self.mood_t = 0.0, None        # -1 nothing works, 1 everything does
        self.kills = self.deaths = 0
        self.hand, self.hand_t = [0.0, 0.0], None  # the aim's error, radians: to the side, up
        self.target_t, self.head = -99.0, False

    # -- how it goes for them --
    def _mood(self, now, change=0.0):
        if self.mood_t is not None:
            self.mood *= 0.5 ** (max(0.0, now - self.mood_t) / MOOD_HALF_S)
        self.mood, self.mood_t = max(-1.0, min(1.0, self.mood + change)), now
        return self.mood

    def kill(self, now):
        self.kills += 1
        self._mood(now, 0.25)

    def death(self, now):
        self.deaths += 1
        self._mood(now, -0.30)

    def skill(self, now):
        return max(0.0, min(1.0, self.p.skill + 0.15 * (1.0 - self.p.cool) * self._mood(now)))

    def nerve(self, now):
        m = self._mood(now)
        # a bad run makes most people careful, and a sweat stubborn
        return max(0.0, min(1.0, self.p.nerve + 0.35 * (1.0 - self.p.cool) * (abs(m) if self.p.kind == 'sweat' else m)))

    # -- seeing and shooting --
    def reaction(self, now, expected=False):
        """Seconds from the sight of an enemy to the first aimed move and the first shot. Never the same twice: most are near the middle, a
        few are much slower, and none is faster than a person can be. Whoever knew where to look is quicker; a surprise takes longer."""
        middle = lerp(0.50, 0.19, self.skill(now)) * (0.8 if expected else 1.2)
        return max(0.14, self.rng.lognormvariate(math.log(middle), lerp(0.30, 0.15, self.skill(now))))

    def new_target(self, now):
        """The first flick at somebody is off by more than the aim that follows; whether it goes for the head is settled here, too."""
        self.target_t = now
        self.hand = [self.rng.gauss(0.0, 5.0 * self.error(now)) for _ in range(2)]
        self.hand_t = now
        self.head = self.rng.random() < 2.0 * (self.skill(now) - 0.5)

    def error(self, now):
        """The aim's error once it has settled: radians, standard deviation."""
        return 0.0025 + 0.030 * (1.0 - self.skill(now)) ** 1.5

    def off_target(self, now, dist):
        """(m to the side, m up) the aim is off at this distance: a hand that drifts, and settles on a target."""
        dt = min(0.2, max(0.0, now - self.hand_t)) if self.hand_t is not None else 0.0
        self.hand_t = now
        tau = lerp(0.9, 0.25, self.skill(now)) if now - self.target_t < 1.5 else WOBBLE_S
        keep = math.exp(-dt / tau)
        push = self.error(now) * math.sqrt(1.0 - keep * keep)
        self.hand = [keep * h + self.rng.gauss(0.0, push) for h in self.hand]
        return self.hand[0] * dist, self.hand[1] * dist + (HEAD_UP if self.head else 0.0)

    def tolerance(self, now):
        """How much further than on the body the crosshair may be when they pull the trigger (1: not at all)."""
        return 1.0 + 2.5 * (1.0 - self.skill(now))

    # -- what they do --
    def shield_break(self, usual, now):
        """The damage after which they break off a fight they are losing."""
        return usual * lerp(0.6, 1.6, self.nerve(now))

    def knobs(self, k, now):
        """The brain's own knobs with this person's hand on them."""
        return {**k, 'RUSH_M': lerp(1.0, 7.0, self.nerve(now)), 'RELOAD_AFTER': lerp(1.5, 3.5, self.nerve(now))}

    @property
    def near(self):
        return min(1.0, self.p.near + 0.25 * self.p.bond)

    def follow_m(self):
        """In an activity: how far from you before they come after you, metres."""
        return lerp(15.0, 5.0, self.near)

    def side_m(self):
        """In the Crucible, on your side and with nobody in sight: the same. None: they go their own way."""
        return None if self.near < 0.5 else lerp(45.0, 14.0, 2.0 * (self.near - 0.5))

    def way_to_help(self, dist):
        """How far somebody who is down seems to them: the nearest by this goes."""
        return dist * lerp(1.7, 0.5, self.p.care)

    def __str__(self):
        return f'{self.p.name} ({self.p.kind}, skill {self.p.skill:.2f}, nerve {self.p.nerve:.2f}, care {self.p.care:.2f}, near {self.near:.2f})'


class Roster:
    def __init__(self, path=None):
        self.path = path
        kept = {}
        try:
            with open(path, encoding='utf-8') as f:
                kept = {n: {k: v for k, v in m.items() if isinstance(v, int) and v >= 0} for n, m in json.load(f)['people'].items()}
        except (OSError, TypeError, ValueError, AttributeError, KeyError):
            pass                 # none yet, or not readable: they have forgotten
        self.people = [Person(n, kind, kept.get(n)) for kind, names in NAMES.items() for n in names]

    def cast(self, bots, team_of, mode='pvp', now=None, rng=None):
        """{bot: Player}: people who are on at this hour, about half of them old faces once you know some; then the
        sides, as even as they come, with your friends on yours."""
        rng = rng or random.Random()
        hour = time.localtime(now).tm_hour
        now_on = lambda p: 1.0 if p.on_at(hour) else 0.1
        # those you have met by how well you know them, the others by how often their kind turns up
        met = {p: MIX[mode][p.kind] * (0.1 + p.bond) * now_on(p) for p in self.people if p.m['matches']}
        new = {p: MIX[mode][p.kind] / len(NAMES[p.kind]) * now_on(p) for p in self.people if p not in met}
        old_faces = OLD_FACES * min(1.0, len(met) / ENOUGH)
        came = []
        for _ in range(min(len(bots), len(self.people))):
            left = met if met and (not new or rng.random() < old_faces) else new
            p = rng.choices(list(left), list(left.values()))[0]
            came.append(p)
            del left[p]
        yours = [i for i in bots if team_of(i) == team_of(0)]
        theirs = [i for i in bots if team_of(i) != team_of(0)]
        side = came[:len(yours)]
        if yours and theirs and len(came) == len(bots):
            mean = lambda ps: sum(p.skill for p in ps) / len(ps)

            def cost(mine):
                rest = [p for p in came if p not in mine]
                return abs(mean(mine) - mean(rest)) - 0.12 * sum(p.bond for p in mine) / len(mine)
            side = list(min(itertools.combinations(came, len(yours)), key=cost))
        return {i: Player(p, rng) for i, p in zip(yours + theirs, side + [p for p in came if p not in side])}

    def seat(self, names, rng=None):
        """{bot: Player} for {bot: name}; a name nobody here has is left out."""
        known = {p.name: p for p in self.people}
        return {i: Player(known[n], rng) for i, n in names.items() if n in known}

    def remember(self, who, team_of, now=None):
        """After a match: what each of them takes home."""
        for i, player in who.items():
            m = player.p.m
            m['matches'] += 1
            m['with_you' if team_of(i) == team_of(0) else 'against_you'] += 1
            m['kills'] += player.kills
            m['deaths'] += player.deaths
            m['last'] = int(now or time.time())
        if self.path:
            os.makedirs(os.path.dirname(self.path) or '.', exist_ok=True)
            with open(self.path + '.new', 'w', encoding='utf-8') as f:
                json.dump({'version': 1, 'people': {p.name: p.m for p in self.people if p.m['matches']}}, f, indent=1)
            os.replace(self.path + '.new', self.path)


def loadout(name):
    """The guns somebody carries (item hashes: primary, special, heavy); None for a name nobody here has."""
    return next((character(name, kind)['guns'] for kind, names in NAMES.items() if name in names), None)


def seated():
    """{bot: name} of who was asked to this match (CB_PEOPLE, from matchbots.py: the names of bots 1, 2, ...), so that whoever adds the bots and
    whoever plays them mean the same people. Empty: nobody was."""
    return {i: n for i, n in enumerate(os.environ.get('CB_PEOPLE', '').split(','), 1) if n}


def home():
    """Where the bots keep what is theirs on this PC (brain.py's walking maps are there too)."""
    base = os.environ.get('LOCALAPPDATA') or os.environ.get('XDG_DATA_HOME') or os.path.expanduser('~/.local/share')
    return os.path.join(base, 'matchmaking-bots', 'people.json')
