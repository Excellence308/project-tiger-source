# SPDX-License-Identifier: GPL-2.0-or-later
"""The row objects a script's declarations make, and what each method sends to the host.

Every state change goes out as an ItemChange `{item:{bundle,typeId,typeIndex}, kind, state}` whose state fields are
the ones d1-activity-host's row_encoders.rs reads for that kind (squad: wave/placedAt; playerObjective: state/
navPoints; playerTrigger: enabled/armedAt; sequence: playing{id,startedAt}; object: present/incarnation/device;
actor: placed/incarnation; lifetime: state/joinFlag + wire.phase). An object whose name has no content row still
works for the scripts' logic and sends nothing (it is listed in `ready.unresolved`).
Lab-only stand-ins are behind env knobs and say so in the log."""
import os
import re

from .interp import Native, Wait, fnv1

KIND_OF_TYPE = {1: 'squad', 2: 'actor', 4: 'object', 5: 'sequence', 6: 'cinematic', 16: 'lifetime',
                29: 'playerTrigger', 32: 'playerObjective', 33: 'objectFilter', 35: 'loot', 37: 'passenger'}
LIFETIME = {'pregame': 0, 'countdown': 1, 'active': 2, 'cinematic': 3, 'cinematic_hold': 3, 'results': 5, 'ended': 6}
LIFETIME_WIRE = {0: 1, 1: 2, 2: 3, 3: 4, 5: 6, 6: 8}


def knob(name, default=None):
    v = os.environ.get(name, '').strip()
    return v if v else default


class Row(Native):
    type_id = None

    def __init__(self, rt, bundle, name, row):
        self.rt, self.bundle, self.name, self.row = rt, bundle, name, row   # row = (typeId, typeIndex) or None

    def ref(self):
        if self.row is None:
            return None
        return {'bundle': self.bundle, 'typeId': self.row[0], 'typeIndex': self.row[1]}

    def emit(self, state, kind=None):
        if self.row is None:
            return
        self.rt.change(self, kind or KIND_OF_TYPE.get(self.row[0], 'unknown'), state)

    def call(self, method, args):
        f = getattr(self, 'm_' + method, None)
        if f is None:
            return self.rt.missing(f'{type(self).__name__}.{method}', self)
        return f(*args)

    def m_calendar_week(self, *_):
        """The week the content's calendar has for this activity, as the host's hello says (tools/script-host/PROTOCOL.md), or -1."""
        return self.rt.week

    def __repr__(self):
        return f'<{type(self).__name__} {self.name}>'


class RefOnly(Row):
    """Rows the scripts only point at (nav points, locations, filters, volumes, action points)."""

    def call(self, method, args):
        return self.rt.missing(f'{type(self).__name__}.{method}', self)


class TriggerVolume(RefOnly):
    def m_test_any_inside(self):
        return False


TEMPERAMENTS = 6        # so many at a time: the client's own list (tools/script-host/src/row_reports.mjs)


class NavPoint(RefOnly):
    pass


class EventRow(Row):
    """A row a public event is asked for on: its objective, or its squad where it has none."""

    def m_is_due(self, *_):
        """The host wants this event to begin (public_event): true once for each time it says so."""
        due = self.rt.event_due is not None and self.name.startswith(self.rt.event_due + '.')
        if due:
            self.rt.event_due = None
        return due

    def m_announce(self, name=None, *_):
        """The host says an incident of the game's own to everybody who is here, by its name or that one's hash: one of the game's lines."""
        self.rt.g_announce_incident(int(name, 16) if str(name).lower().startswith('0x') else fnv1(str(name)))


class Squad(EventRow):
    def __init__(self, *a):
        super().__init__(*a)
        self.wave, self.placed_at, self.count, self.reported, self.zero_since, self.placed = 0, None, 0, False, None, False
        self.place_tick = 0
        self.bodies = 0     # what the script asked for, 0: the stand-in's
        self.spawn_mode = 0     # how it comes: 0 placed by itself, CARRIED, LET_GO (Actor.m_drop_squad)
        self.taken_at = None    # its last placement, once remove() took it away
        self.cells = 0      # how many cells that one counted
        self.temperaments = []  # names (hashes) its members are told (_temperament)
        self.stands_by_members = False  # a named member of it was placed by itself (Actor.m_place)
        self.lost = 0       # a public event's: how many are gone since it was placed (squad_lost)
        self.firing_areas = None    # where it fights without an objective (m_set_firing_areas)
        self.point = None   # the name (hash) of the spawn point it comes in at (m_place_at); None: any, and none was ever asked for

    def _send(self):
        st = {'wave': self.wave, 'placedAt': self.placed_at}
        if self.placed_at is not None and not getattr(self, 'objective', None) and getattr(self, 'task', None) is None \
                and knob('D1S_DEFAULT_ORDERS') == '1':
            self.default_orders()
        obj_ = getattr(self, 'objective', None) or getattr(self, 'd_objective', None)
        if obj_:
            st['objective'] = obj_
        if getattr(self, 'task', None) is not None:
            st['task'], st['taskInfluencer'] = self.task, self.task_influencer
        elif getattr(self, 'd_task', None) is not None and not getattr(self, 'objective', None):
            st['task'], st['taskInfluencer'] = self.d_task
        elif self.row is not None and self.placed_at is not None and getattr(self, 'objective', None):
            # an objective without a task leaves the squad standing where it was placed
            known = self.rt.table_task(self.bundle, self.row[1], self.objective['typeIndex'], bool(self.spawn_mode)) if self.objective['bundle'] == self.bundle else None
            if known:
                st['task'], st['taskInfluencer'] = known[:2]
            if not getattr(self, 't_logged', False):
                self.t_logged = True
                self.rt.log(f"{self.name}: " + (f"task {known[0]} ({known[2]})" if known else "no task in the order tables: stands where it is placed"))
        # a placement with no cell counts spawns no one (row_encoders.rs F46). The squad's CELLS come from content (tools/squadcells.py);
        # bodies per cell are not in content, so a STAND-IN: D1_SCRIPTHOST_BODIES (default 3) shared over the cells, at
        # least 1 each ([1, 1] for 2 cells, [3] for 1).
        n = self.bodies or int(os.environ.get('D1_SCRIPTHOST_BODIES', '3'))
        if self.spawn_mode and self.placed_at is not None:
            st['spawnMode'] = self.spawn_mode
        if knob('D1S_LAB_NO_SPAWN') == '1':
            n = 0          # LAB ONLY (lab.json): placed with no one, to walk a strike's phases without enemies
        if self.stands_by_members and self.placed_at is not None:
            # its members come from their own rows (Actor.m_place): no bodies of its own, and the host counts it as placed
            st['roster'], st['named'] = [0], True
        elif self.placed_at is not None and n > 0:
            sc = getattr(self.rt, 'squad_cells', {})
            cells = int(sc.get(f'{self.bundle:#010x}:{self.name}', sc.get(self.name, 0)) or 0)
            # A squad with as many
            # NAMED members (its `<squad>__<member>` actor rows: sq_tank__tank, sq_dropship_tank__dropship) as cells is
            # placed with ONE body per cell, its named members; the stand-in's 3 per cell made 2-3 Walkers. With
            # D1S_ROSTER_NAMED=1 (this mod's sidecar.mjs; VOG's entry does not set it).
            named = sum(1 for nm, r in getattr(self.rt, 'rows', {}).get(self.bundle, {}).items()
                        if r[0] == 2 and nm.startswith(self.name + '__')) if knob('D1S_ROSTER_NAMED') == '1' else 0
            # No transport exception.
            # The skiff squad's one cell is its named member (sq_dropship_tank__dropship), so it is ONE skiff, as Sepiks
            # and the Walker are one each. (An earlier exception kept 3 skiffs; the Walker's
            # failure to come was not the skiff count.)
            if 0 < cells <= 8 and getattr(self, 'members_by_actor', False):
                # a squad whose named members are created from their own rows (Actor.activate, as the 56578
                # client does for an enabled member, 0x1be140): placed for its orders, with no bodies of its own, or the
                # client also makes unnamed ones (the skiffs and Walkers of the earlier runs).
                st['roster'] = [0] * cells
            elif 0 < cells <= 8 and named == cells:
                st['roster'] = [1] * cells
            elif 0 < cells <= 8:
                st['roster'] = [max(1, n // cells)] * cells
            else:
                st['bodies'] = n
        if self.temperaments:
            st['temperaments'] = self.temperaments
        if self.point is not None:
            st['spawnPoint'] = self.point
        if self.firing_areas is not None:
            st['firingAreas'] = self.firing_areas
        if self.placed_at is None and self.taken_at is not None:
            # Taken away: still the placement it was, of no one, as tools/script-host says it. As a row that was never placed it
            # would be the client's own default, and once a squad has been out that makes the content's own bodies (seen in the
            # game: a beaten event's waves filled up again). Every cell it had is counted with no one: the client keeps what it was
            # last asked for in the others and fills them again (row_encoders.rs does it for the public areas alone).
            st['placedAt'], st['bodies'] = self.taken_at, 0
            if self.cells > 1:
                st['roster'] = [0] * self.cells
        elif self.placed_at is not None:
            self.cells = len(st.get('roster', ()))
        self.emit(st)

    def m_place(self, bodies=0, *_):
        # Ours: a script may say how many bodies its squad has (over its cells, at least one each); content does not (see _send).
        self.bodies, self.spawn_mode = int(bodies), 0
        self.point = None if self.point is None else NO_NAME    # any of its points again
        self._place()

    def m_place_at(self, point=None, bodies=0, *_):
        """place(), at the one of its own spawn points that has this name (or its hash). Without it the game picks one."""
        self.bodies, self.spawn_mode = int(bodies), 0
        self.point = int(point, 16) if str(point).lower().startswith('0x') else fnv1(str(point))
        self._place()

    def m_set_firing_areas(self, beside=None, *_):
        """Where it fights from its next placement on: in the _firing_area_set of the prefab that `beside` (a squad, itself too) is a part
        of. For a squad whose bundle has no objective: with neither it stands still where it came in."""
        name = beside.name.rpartition('.')[0] + '._firing_area_set'
        row = self.rt.rows.get(beside.bundle, {}).get(name)
        if row is None:
            return self.rt.missing(f'row {name}')
        self.firing_areas = {'bundle': beside.bundle, 'typeId': row[0], 'typeIndex': row[1]}

    def _place(self):
        if self.placed:
            self.wave += 1
        self.placed, self.placed_at, self.reported, self.zero_since, self.count = True, self.rt.now, False, None, 0
        self.taken_at = None
        self.lost = 0
        self.lab_fallen = False
        self.state_up = self.state_down = False   # squad_state for squads with no count (runtime.py)
        self.place_tick = self.rt.tick
        self.rt.note_place(self)
        self._send()

    def m_respawn(self, *_):
        """place(), and its enemies come in through a door or a cave instead of standing there."""
        self.spawn_mode = LET_GO
        self._place()

    m_spawn = m_place
    m_create = m_place

    def m_members_from_actors(self, *_):
        """this squad's named members come from their own rows (Actor.activate): its placement asks for no
        bodies (see _send)."""
        self.members_by_actor = True
        return None

    def m_clear(self, *_):
        self.placed, self.placed_at, self.taken_at = False, None, None
        self.emit({'wave': 0, 'placedAt': None})

    m_erase = m_clear
    m_delete = m_clear

    def m_remove(self, *_):
        """Its enemies are gone at once, and none come until it is placed again. One that is not out has nothing to take away."""
        if self.placed_at is None:
            return
        self.placed, self.placed_at, self.taken_at = False, None, self.placed_at
        self.reported, self.zero_since, self.count = False, None, 0
        self._send()

    def sense(self, count):
        """The host's live count (udt 6)."""
        if getattr(self, 'lab_fallen', False):
            count = 0                     # lab 'fall:' (runtime.lab_place): stays fallen
        self.count = count
        if count > 0 and self.placed:
            self.reported, self.zero_since = True, None
        elif count == 0 and self.reported and self.zero_since is None:
            self.zero_since = self.rt.tick

    def absent(self):
        """No content row (a ported script's squad this world does not have): nothing to fight, so it counts as gone."""
        return self.row is None

    def assumed_dead(self):
        """Lab stand-in (D1S_LAB_SQUAD_SECONDS=N): a placed squad the game never reported counts as dead N s after its
        placement. Off by default: the real rule is the game's own report. D1S_LAB_SQUAD_ALL=1 (lab walks of later
        phases): reported squads too, as if the player had killed them."""
        s = knob('D1S_LAB_SQUAD_SECONDS')
        return bool(s) and self.placed and (not self.reported or knob('D1S_LAB_SQUAD_ALL') == '1') and self.placed_at is not None and \
            self.rt.tick - self.place_tick >= float(s) * self.rt.tick_hz

    def m_alive_count(self):
        return 0 if (self.absent() or self.assumed_dead()) else self.count

    def m_is_alive(self):
        return self.m_alive_count() > 0

    def m_count_at_firing_area(self, *_):
        return self.m_alive_count()

    def m_count_lost(self):
        return self.lost

    def m_was_reported_alive(self):
        return self.reported or self.absent() or self.assumed_dead()

    def m_held_down(self, seconds=0):
        # One the script itself took away is down at once (tools/script-host, comeAndGo): no count of it comes any more.
        if self.absent() or self.assumed_dead() or self.taken_at is not None:
            return True
        return self.zero_since is not None and self.rt.tick - self.zero_since >= float(seconds) * self.rt.tick_hz

    def m_reports_flowing(self):
        return self.rt.squad_reports > 0

    def m_is_placed(self):
        return self.placed

    def m_is_away(self):
        """It was reported alive and its area is no longer loaded: what it reads as then says nothing about a death."""
        return self.reported and self.rt.active is not None and self.bundle not in self.rt.active

    def default_orders(self):
        """Default orders, so enemies do not sit in their invincible spawn rooms. A placed squad
        the script gave no objective and no task gets the one task of its own bundle's AI objectives whose name is its own
        (FNV-1 of the squad's name without sq_, then without each leading word in turn, each also with its trailing number
        or _<letter> taken off: sq_fallen_left01 -> fallen_left01, left01, left; content: WORLD.orders.json, task names and
        influencers). Only an answer that is ONE objective is used. A transport (a dropship: its name, or every named member
        a pilot or dropship) is left alone, and a squad no name settles keeps what its script gave it (logged once). The
        blast's hand-written orders are exactly what this rule gives. OURS: the content holds no squad -> task link."""
        if getattr(self, 'd_tried', False):
            return
        self.d_tried = True
        if self.row is None:
            return
        sm = getattr(self.rt, 'squadmap', None)
        if sm is not None:
            # the squad map (tools/squadmap.py) decides: a task named after the squad (left01 for
            # sq_fallen_left01) or its default (default_fallen01 for sq_bossbattle_fallen01), the most specific form of
            # the name first; transports and names that point at several tasks get none; where squads of different
            # names reach one task, the one spawned nearest it keeps it. Place alone never gives a task (spawn-nearest is
            # not what the game's own tasks follow).
            vd = (sm.get(self.bundle) or {}).get(self.row[1] if self.row else None)
            if vd and vd.get('confidence') in ('high', 'medium') and 'task' in vd:
                self.d_objective = {'bundle': self.bundle, 'typeId': 3, 'typeIndex': vd['objective']}
                self.d_task = (vd['task'], vd['influencer'])
                self.rt.log(f"default orders: {self.name} -> {vd.get('objective_name')} task {vd['task']} \"{vd.get('task_name')}\" "
                            f"(influencer {vd['influencer']}; {vd['confidence']}: {vd.get('why')})")
            else:
                self.rt.log(f"default orders: {self.name}: left as placed ({(vd or {}).get('why', 'not in the squad map')})")
            return
        objs = getattr(self.rt, 'orders', {}).get(str(self.bundle)) or []
        last = self.name.split('.')[-1]
        named = [nm.split('__', 1)[1] for nm, r in getattr(self.rt, 'rows', {}).get(self.bundle, {}).items()
                 if r[0] == 2 and nm.startswith(self.name + '__')]
        if 'dropship' in last or (named and all(n in ('pilot', 'dropship') for n in named)):
            return
        stem = re.sub(r'^_?sq_', '', re.sub(r'\[\d+\]$', '', last))
        parts, cands = stem.split('_'), []
        for i in range(len(parts)):
            s = '_'.join(parts[i:])
            while s and s not in cands:
                cands.append(s)
                if re.search(r'\d$', s):
                    s = re.sub(r'\d+$', '', s)
                elif re.search(r'_[A-Za-z]$', s):
                    s = s[:-2]
                else:
                    break
        for c in cands:
            h = fnv1(c)
            hits = [(o, k, t) for o in objs for k, t in enumerate(o.get('tasks') or []) if t.get('name') == h]
            if not hits:
                continue
            if len({o['typeIndex'] for o, _, _ in hits}) != 1:
                self.rt.log(f'default orders: {self.name}: "{c}" names a task in several objectives: left as placed')
                return
            o, k, t = hits[0]
            self.d_objective = {'bundle': self.bundle, 'typeId': 3, 'typeIndex': o['typeIndex']}
            self.d_task = (k, t['influencer'])
            self.rt.log(f'default orders: {self.name} -> {o["name"]} task {k} "{c}" (influencer {t["influencer"]})')
            return
        if objs:
            self.rt.log(f'default orders: {self.name}: no task of {[o["name"] for o in objs]} has its name: left as placed')

    def m_set_objective(self, obj=None, *_):
        # Without it squads sat in their spawn rooms: the squad's AI objective (+0 ref in the squad
        # row, row_encoders.rs), the orders that move it out to its firing areas. Sent with every placement.
        self.objective = obj.ref() if hasattr(obj, 'ref') else None
        if self.placed_at is not None:
            self._send()
        return None

    def m_set_task(self, task=None, influencer=None, *_):
        # the client moves a squad to its firing areas only with the objective AND a top-level task index with
        # that task's influencer (tools/script-host/src/default_task.mjs). An int here is the task index; its influencer is
        # the task record's +0x0C (objective definition, class-0x8080050B list). A name (or its hash, "0x...") is looked up
        # among the objective's tasks on an ambient world, and so is an int's influencer; a mission's (a script's
        # set_task("0x...")) is not mapped to an index yet and is ignored.
        if self.rt.ambient and influencer is None:
            own = self.objective or {}      # it may be another bundle's
            tasks = next((o.get('tasks') or [] for o in self.rt.orders.get(str(own.get('bundle'))) or []
                          if o['typeIndex'] == own.get('typeIndex')), [])
            if isinstance(task, str):
                name = int(task, 16) if task.startswith('0x') else fnv1(task)
                task = next((k for k, t in enumerate(tasks) if t.get('name') == name), None)
            if task is not None and 0 <= task < len(tasks):
                influencer = tasks[int(task)]['influencer']
        if isinstance(task, (int, float)) and not isinstance(task, bool):
            self.task = int(task)
            self.task_influencer = int(influencer) if isinstance(influencer, (int, float)) else -1
            if self.placed_at is not None:
                self._send()
        return None

    # What its members are told of how to behave, by name: "temper_despawn" has them fade away (56578: it is in every enemy's own
    # list). The client reads the names from the squad's row while it is out. A mission's are not sent yet, as its tasks above.
    def _temperament(self, name, on):
        if not self.rt.ambient or not isinstance(name, str):
            return None
        name = int(name, 16) if name.startswith('0x') else fnv1(name)
        if on == (name in self.temperaments):
            return None
        if on and len(self.temperaments) >= TEMPERAMENTS:
            self.rt.log(f'{self.name}: more than {TEMPERAMENTS} temperaments: {name:#x} is left out')
            return None
        self.temperaments = self.temperaments + [name] if on else [n for n in self.temperaments if n != name]
        if self.placed_at is not None:
            self.rt.log(f'{self.name}: temperament {name:#x} ' + ('on' if on else 'off'))
            self._send()
        return None

    def m_activate_temperament(self, name=None, *_):
        return self._temperament(name, True)

    def m_deactivate_temperament(self, name=None, *_):
        return self._temperament(name, False)


CARRIED, LET_GO = 3, 2
NO_NAME = 0x811C9DC5    # the hash of no name at all
DROP_PATIENCE = 12      # s: a drop the client never finishes lets its squads go, and it makes the bodies itself


class Actor(Row):
    """A squad's named member (`sq_x__captain`, a dropship's `sq_x__pilot`). Alive while its squad is: the client reports
    members through their squad's live count, and its own state as `actor_state`.

    The activity host's dropships (#1152; the 56578 client, read statically): a named member is CREATED from its own
    row: placed and enabled, the client makes its unit (0x1be140; JOIN109 in the project's ghost-light note made one
    Ghost that way with no squad count). Its row also carries:
    - a placement: a control path and a marker the new unit is put at once it exists (0x1bcf40 -> 0x1bdc50);
    - a command script (orders: snap_to / move_to a path marker, sleep, set_channel, ...), which the client loads when its
      cookie is new and runs order by order, reporting the current order back (actor_state `pc`, the order count once the
      script ended);
    - enabled: off, the client removes the unit (0x1bcd60 -> 0x1bcae0): how a dropship leaves after its flight.

    What it brings (drop_squad) goes as in tools/script-host/src/carriers.mjs, D1_AH_SCRIPTS_CARRIERS: the squad is placed as
    a carried one, which the client makes no body of by itself, and the member's row names it with the drop's number. The client
    says when the drop is done; the squad is then on its own."""

    def __init__(self, *a):
        super().__init__(*a)
        self.squad = None
        self.incarnation = 0
        self.enabled = False
        self.placement = None
        self.script = None
        self.cookie = 0
        self.state = None          # the client's last report: (incarnation, cookie, pc, failed)
        self.health = 1.0
        self.drop, self.drop_tick = None, 0     # what it was told to put down: {'id', 'squads': [Squad]}, open until the client is done
        self.dropping = False

    def _squad(self):
        if self.squad is None:
            base = self.name.split('__')[0]
            self.squad = self.rt.find_native(self.bundle, base, Squad)
        return self.squad

    def m_is_alive(self):
        s = self._squad()
        return s.m_is_alive() if s else False

    def m_is_dead(self):
        return not self.m_is_alive()

    def m_was_reported_alive(self):
        s = self._squad()
        return s.m_was_reported_alive() if s else False

    def m_place(self, *_):
        """Its unit: a new one each time. On an ambient world the squad goes out placed with it, without bodies of its own, if the
        script gave it orders: they are the member's too (tools/script-host/src/named_members.mjs does the same)."""
        self.health = 1.0
        self.incarnation += 1
        self.enabled, self.state, self.script, self.drop, self.dropping = True, None, None, None, False
        self._send()
        squad = self._squad()
        if self.rt.ambient and squad and getattr(squad, 'objective', None):
            squad.stands_by_members = True
            squad._place()

    def m_get_health_fraction(self, *_):
        """How much health its unit has left, 0 to 1, by the client's last report (`actor_health`); 1 before any."""
        return self.health

    def m_remove(self, *_):
        """Take its unit away."""
        if self.enabled:
            self.let_go()
            self.enabled = False
            self.emit({'placed': False, 'incarnation': self.incarnation})

    def m_get_command_script_state(self, *_):
        st, n = self.state, len((self.script or {}).get('atoms', []))
        # A ship that flies off is taken away by the client before its last order is over: "failed", as for a unit that died.
        done = not self.script or (st is not None and st[1] == self.cookie and (st[2] >= n or st[3]))
        return 'done' if done or not self.enabled else 'executing'

    def m_drop_squad(self, squad=None, bodies=0, *_):
        """Put `squad` down where the unit is, as many as place(bodies) would. Several in one tick are one drop: the client takes
        a drop by its number."""
        if not isinstance(squad, Squad) or squad.row is None:
            self.rt.log(f'{self.name}: drop_squad({squad!r}): not a squad with a row')
            return
        if self.drop is None or self.drop_tick != self.rt.tick:
            self.let_go()
            self.drop = {'id': (self.drop or {'id': 0})['id'] + 1, 'squads': []}
        self.drop['squads'].append(squad)
        self.drop_tick, self.dropping = self.rt.tick, True
        squad.bodies, squad.spawn_mode = int(bodies), CARRIED
        squad._place()
        self.rt.log(f'{self.name}: drop {self.drop["id"]}: {squad.name}')
        # only the whole list goes out
        part = lambda c: c['item'] == self.ref() and (c['state'].get('drop') or {}).get('id') == self.drop['id']
        self.rt.changes = [c for c in self.rt.changes if not part(c)]
        self._send()
        self.rt.carriers.add(self)

    def m_is_dropping(self, *_):
        return self.dropping

    def drop_ack(self, number, in_progress):
        if self.dropping and self.drop['id'] == number and not in_progress:
            self.rt.log(f'{self.name}: drop {number} is done')
            self.let_go()

    def drop_overdue(self):
        if self.dropping and self.rt.tick - self.drop_tick > DROP_PATIENCE * self.rt.tick_hz:
            self.rt.log(f'{self.name}: drop {self.drop["id"]} not finished in {DROP_PATIENCE} s: its squads come by themselves')
            self.let_go()

    def let_go(self):
        if not self.dropping:
            return
        self.dropping = False
        self.rt.carriers.discard(self)
        for s in self.drop['squads']:
            if s.spawn_mode == CARRIED:
                s.spawn_mode = LET_GO
                s._send()

    def _send(self):
        st = {'placed': True, 'incarnation': self.incarnation, 'enabled': self.enabled}
        if self.drop is not None:
            st['drop'] = {'id': self.drop['id'], 'squads': [s.ref() for s in self.drop['squads']]}
        if self.placement is not None:
            st['placement'] = self.placement
        if self.script is not None:
            st['commandScript'] = self.script
        self.emit(st)

    def m_activate(self, path=None, marker=0, *_):
        """Create the member's unit (a new incarnation), at `marker` of control path `path` when given."""
        self.incarnation += 1
        self.enabled = True
        self.placement = {'path': path.ref(), 'marker': int(marker)} if isinstance(path, Row) and path.ref() else None
        self.state = None
        self.rt.log(f'{self.name}: activated (incarnation {self.incarnation})' +
                    (f' at {path.name} marker {int(marker)}' if self.placement else ''))
        self._send()

    def m_execute(self, cs=None, *_):
        """Give the member a command script; the client runs it once the unit exists."""
        if not isinstance(cs, CommandScript) or not cs.atoms:
            self.rt.log(f'{self.name}: execute() without orders: ignored')
            return None
        if not self.enabled:
            self.m_activate()
        self.cookie += 1
        cs.cookie, cs.member = self.cookie, self
        self.script = {'cookie': self.cookie, 'atoms': list(cs.atoms)}
        self.rt.log(f'{self.name}: command script {self.cookie}: ' + ', '.join(cs.describe()))
        self._send()
        return None

    def m_retire(self, *_):
        """Disable the member: the client removes its unit (a dropship's end of flight)."""
        if self.incarnation and self.enabled:
            self.enabled = False
            self.rt.log(f'{self.name}: retired (disabled: the client removes the unit)')
            self._send()

    m_erase = m_retire

    def m_script_done(self, cs=None, *_):
        """The client reported the command script (this one, or the last given) at its end."""
        cookie = cs.cookie if isinstance(cs, CommandScript) else self.cookie
        n = len(cs.atoms) if isinstance(cs, CommandScript) else len((self.script or {}).get('atoms', []))
        st = self.state
        return bool(cookie) and st is not None and st[1] == cookie and st[2] >= n

    def m_script_atom(self, *_):
        """The order the client reports the current command script at (-1 before any report of this script)."""
        st = self.state
        return st[2] if st is not None and st[1] == self.cookie else -1

    def m_creation_failed(self, *_):
        return bool(self.state and self.state[3])

    def report(self, generation, cookie, pc, failed):
        old, self.state = self.state, (generation, cookie, pc, failed)
        if old != self.state:
            self.rt.log(f'{self.name}: the client reports incarnation {generation}, script {cookie} at order {pc}' +
                        (', CREATION FAILED' if failed else ''))


class Passenger(Row):
    """A vehicle's passenger seat (row type 37, e.g. the blast's `skiff_passenger`). Its definition names the vehicle
    member (a dropship's pilot) and the socket; its state names who rides.  (56578 0x408830 / 0x408b80): the
    client hands the named member that vehicle on arrival (its unit is then made only once the vehicle has one), seats
    it at the socket once both exist, and takes it out when the state names someone else or no one: the drop. The
    client reports what it holds (`passenger_state`) once it has done it."""

    def __init__(self, *a):
        super().__init__(*a)
        self.generation = 0
        self.rider = None
        self.state = None          # (generation, ref or None) as the client committed it

    def m_load(self, who=None, *_):
        self.generation += 1
        self.rider = who if isinstance(who, Row) else None
        self.rt.log(f'{self.name}: {self.rider.name if self.rider else "no one"} rides (generation {self.generation})')
        self.emit({'generation': self.generation, 'passenger': self.rider.ref() if self.rider else None})

    def m_unload(self, *_):
        self.m_load(None)

    m_seat, m_release = m_load, m_unload    # the names tools/script-host has for them

    def m_holds(self, who=None, *_):
        who = who if isinstance(who, Row) else self.rider
        st = self.state
        return st is not None and st[0] == self.generation and who is not None and st[1] == who.ref()

    def m_is_empty(self, *_):
        st = self.state
        return st is not None and st[0] == self.generation and st[1] is None

    def report(self, generation, ref):
        old, self.state = self.state, (generation, ref)
        if old != self.state:
            self.rt.log(f'{self.name}: the client reports generation {generation}, holding {ref if ref else "no one"}')


class ControlPath(RefOnly):
    """A control path (row type 56): its markers (times, s) and points come from content (tools/pathmap.py ->
    WORLD.paths.json beside the bundle export; runtime.py loads it). Orders name a path and a marker index."""

    def info(self):
        return (getattr(self.rt, 'paths', None) or {}).get(self.bundle, {}).get(self.row[1]) if self.row else None

    def markers(self):
        i = self.info()
        return list(i['markers']) if i else None

    def call(self, method, args):
        if method == 'marker_count':
            m = self.markers()
            return len(m) if m else 0
        return super().call(method, args)


class CommandScript(Native):
    """A command script under construction (`cs = command_script()`, or a call of a declared `command_script`), BullShcript's command_script orders as the 56578
    atoms (#1152): `cs.snap_to(path, marker)`, `cs.move_to(path, marker)`,
    `cs.follow_path(path)` (move_to every marker after the first, from content), `cs.sleep(seconds)`,
    `cs.scripted_sequence(name)`, `cs.set_channel_scalar(channel, value...)`, `cs.face(target, marker)`,
    `cs.ability(name, argument)`.
    A member runs it with `member.execute(cs)`; `member.script_done(cs)` is the client's report of its end."""

    def __init__(self, rt):
        self.rt, self.atoms, self.cookie, self.member = rt, [], 0, None

    def call(self, method, args):
        f = getattr(self, 'm_' + method, None)
        if f is None:
            return self.rt.missing(f'command_script.{method}', self)
        return f(*args)

    def takes(self, name, known):
        """Inside a declared `command_script` a plain call is an order: one of these, or one nothing else answers to (reported missing)."""
        return hasattr(self, 'm_' + name) or not known

    def _path(self, path, what):
        if not isinstance(path, Row) or not path.ref():
            self.rt.log(f'command_script.{what}: no content row for {path!r}: order left out')
            return None
        return path.ref()

    def m_snap_to(self, path=None, marker=0, *_):
        r = self._path(path, 'snap_to')
        if r:
            self.atoms.append({'atom': 'snap_to', 'path': r, 'marker': int(marker), '_name': path.name})

    def m_move_to(self, path=None, marker=0, flag=False, *_):
        r = self._path(path, 'move_to')
        if r:
            self.atoms.append({'atom': 'move_to', 'path': r, 'marker': int(marker), 'flag': bool(flag), '_name': path.name})

    def m_follow_path(self, path=None, *_):
        ms = path.markers() if isinstance(path, ControlPath) else None
        if not ms:
            self.rt.log(f'command_script.follow_path: no markers for {getattr(path, "name", path)!r} in the paths table: '
                        'order left out')
            return
        for k in range(1, len(ms)):
            self.m_move_to(path, k)

    def m_face(self, target=None, marker=0, *_):
        r = self._path(target, 'face')
        if r:
            self.atoms.append({'atom': 'face', 'target': r, 'marker': int(marker), '_name': target.name})

    def m_sleep(self, seconds=0, *_):
        self.atoms.append({'atom': 'sleep', 'seconds': float(seconds)})

    def m_terminate_delay(self, seconds=0, *_):
        """The order before it ends after that long, done or not."""
        if self.atoms:
            self.atoms[-1]['end'] = {'kind': 2, 'seconds': float(seconds)}

    def m_ability(self, name=None, argument=None, *_):
        number = lambda v: v if isinstance(v, int) else int(v, 16) if str(v).lower().startswith('0x') else fnv1(str(v))
        self.atoms.append({'atom': 'ability', 'name': number(name), 'argument': number(argument), 'slot': -1, '_name': f'{name}, {argument}'})

    def m_scripted_sequence(self, name=None, *_):
        h = name if isinstance(name, int) else fnv1(str(name))
        self.atoms.append({'atom': 'scripted_sequence', 'name': h & 0xFFFFFFFF, '_name': str(name)})

    def m_set_channel_scalar(self, channel=None, *values):
        h = channel if isinstance(channel, int) else fnv1(str(channel))
        self.atoms.append({'atom': 'set_channel', 'channel': h & 0xFFFFFFFF, 'values': [float(v) for v in values][:4],
                           '_name': str(channel)})

    def m_count(self, *_):
        return len(self.atoms)

    def describe(self):
        out = []
        for a in self.atoms:
            if a['atom'] in ('snap_to', 'move_to', 'face'):
                out.append(f"{a['atom']}({a.get('_name')}, {a['marker']})")
            elif a['atom'] == 'sleep':
                out.append(f"sleep({a['seconds']})")
            else:
                out.append(f"{a['atom']}({a.get('_name')})")
        return out


class PlayerObjective(EventRow):
    def __init__(self, *a):
        super().__init__(*a)
        self.stage, self.nav, self.progress, self.banner = 0, [], None, False
        self.counts = None                          # a public event's: the object whose own count it shows
        self.said = {}      # a public event's: how often the game said an incident of its, by the hash of its name (event_incident)
        self.tier, self.countdown = None, None      # a public event's; {'at', 'duration', 'remaining', 'running'}, seconds from tick `at`

    def _send(self):
        st = {'state': self.stage, 'navPoints': self.nav}
        if self.banner:
            st['banner'] = True
        # the objective's progress counter (current of total). Sent only with D1S_OBJECTIVE_PROGRESS=1 (this
        # sidecar.mjs beside this package; the host needs #1151).
        if self.progress is not None and (self.rt.ambient or knob('D1S_OBJECTIVE_PROGRESS', '0') == '1'):
            st['progress'] = {'current': self.progress[0], 'total': self.progress[1]}
            #  (still no counter on screen; the sidecar log cuts row lines at 400 chars, so whether the
            # counter went out could not be read): one short line per counter sent
            self.rt.log(f'{self.name}: objective counter {self.progress[0]}/{self.progress[1]} sent (state {st.get("state")})')
        if getattr(self, 'patrol', None) is not None:
            st['patrol'] = self.patrol
        if getattr(self, 'directive', None) is not None:
            st['directive'] = self.directive
        if self.tier is not None:
            st['tier'] = self.tier
        if self.countdown is not None:
            st['countdown'] = dict(self.countdown)
        if self.counts is not None:
            st['progressItem'] = self.counts.ref()
        self.emit(st)

    # A public event's own (PROTOCOL.md): the host sends them in a public area's run only.
    def m_set_public_event_tier(self, tier=0, *_):
        """0 none, 1 bronze, 2 silver, 3 gold: what it paid, in the notice of its end."""
        self.tier = int(tier)
        self._send()

    def left(self):
        """Seconds left on its countdown (None: it has none)."""
        c = self.countdown
        if c is None:
            return None
        return max(0.0, c['remaining'] - ((self.rt.now - c['at']) / self.rt.tick_hz if c['running'] else 0))

    def _clock(self, seconds, running):
        if self.countdown is not None:
            self.countdown.update(at=self.rt.now, remaining=seconds, running=running)
            self._send()

    def m_timer_activate(self, seconds=0, *_):
        """A countdown, standing until timer_start()."""
        self.countdown = {'at': self.rt.now, 'duration': float(seconds), 'remaining': float(seconds), 'running': False}
        self._send()

    def m_timer_start(self, *_):
        self._clock(self.left(), True)

    def m_timer_pause(self, *_):
        self._clock(self.left(), False)

    def m_timer_clear(self, *_):
        self.countdown = None
        self._send()

    def m_timer_get_current(self, *_):
        return self.left() or 0

    def m_timer_is_complete(self, *_):
        return self.left() == 0

    def m_count_incident(self, name=None, *_):
        """How often the game has said that incident while an event of the area was on, in all."""
        return self.said.get(fnv1(str(name)), 0)

    def m_set_patrol(self, kind=0, *_):
        """The kind of patrol mission it is, for its picture (a number of the game's; row_encoders.rs TAG_MARKER_COMMAND). It goes
        out with what the objective is told next."""
        self.patrol = int(kind)

    def m_set_directive(self, number=0, *_):
        """Which of its texts it shows, by their order in its content (0 the first). It goes out with what the objective is told next."""
        self.directive = int(number)

    def m_progress_activate(self, start=0, total=0, *_):
        self.progress = [int(start), int(total)]
        self._send()

    def m_progress_bind(self, target=None, *_):
        """What it shows is an object's own count (a public event's only: PROTOCOL.md)."""
        if self.rt.ambient and isinstance(target, Object):
            self.counts = target
            self._send()

    def m_progress_update(self, n=0, *_):
        if self.progress is None:
            self.progress = [0, 0]
        self.progress[0] = int(n)
        self._send()

    def m_progress_is_complete(self):
        return self.progress is not None and self.progress[1] > 0 and self.progress[0] >= self.progress[1]

    def _set(self, s, banner=False):
        self.stage, self.banner = s, banner
        self._send()

    def m_set_incoming(self):
        self._set(1)

    def m_set_active(self):
        self._set(2)

    def m_set_complete(self):
        self._set(3)

    def m_show_complete(self):
        """Complete, and shown as such until it is cleared; `set_complete` takes it off the screen."""
        self._set(3, True)

    def m_set_failed(self):
        self._set(4)

    def m_clear(self):
        self.nav, self.tier, self.countdown = [], None, None
        if self.rt.ambient:
            self.progress = self.counts = None
        self._set(0)

    def m_nav_point_activate(self, np=None, *_):
        r = np.ref() if hasattr(np, 'ref') else None
        # Its place goes with it: the client has it from the reference only while the nav point's area is loaded. A public event's
        # hangs on an object or on an enemy (56578 0x109880 finds where any of a dozen kinds stands), which only the client knows
        # the place of.
        an_events = self.rt.ambient and r and KIND_OF_TYPE.get(r['typeId']) in ('object', 'actor')
        at = self.rt.nav_places.get((r['bundle'], r['typeIndex'])) if r and not an_events else None
        self.nav = [{'ref': r, **dict(zip('xyz', at or ()))}] if r else []
        self._send()

    def m_nav_point_clear(self, *_):
        self.nav = []
        self._send()

    def m_is_active(self):
        return self.stage == 2

    def m_is_complete(self):
        return self.stage == 3


class Loot(Row):
    """What enemies of a kind drop for one task: while it is enabled the client itself lets some of those its player kills drop
    one (which enemies, how often: the row's content), and says so when he takes one up, by the row's identifier
    (tools/objectids.py). Needs D1_AH_SCRIPTS_LOOT_ROWS=1 on the host."""

    def __init__(self, *a):
        super().__init__(*a)
        self.enabled, self.epoch, self.count = False, 0, 0

    def material(self):
        return self.rt.loot_ids.get((self.bundle, self.row[1])) if self.row else None

    def _send(self):
        m = self.material()
        self.rt.change(self, 'loot', {'enabled': self.enabled, 'epoch': self.epoch}, None if m is None else {'material': m})

    def m_enable(self, *_):
        self.enabled, self.count = True, 0
        if self.material() is None:
            self.rt.log(f'{self.name}: no identifier in the content export: a pickup of it cannot be told')
        self._send()

    def m_disable(self, *_):
        # with a higher epoch the client takes away the ones that still lie about (56578 0x406320)
        self.enabled, self.epoch = False, self.epoch + 1
        self._send()

    def m_get_count(self):
        return self.count

    def gathered(self, materials):
        if self.enabled and self.material() in materials:
            self.count += 1
            self.rt.log(f'{self.name}: picked up, {self.count}')


class PlayerTrigger(Row):
    def __init__(self, *a):
        super().__init__(*a)
        self.enabled, self.fired, self.armed_at = False, False, 0
        self.early = False

    def m_reset(self):
        # A player who reached a volume BEFORE the script armed it (no door
        # held them back: the port's doors are Rise of Iron rows absent from 2014) keeps that entry; only a fire that
        # came while armed is cleared by a reset (a deliberate re-arm). Otherwise the strike waited for a re-entry.
        keep = self.fired and self.early
        self.enabled, self.fired, self.armed_at = True, keep, self.rt.now
        self.early = False
        if keep:
            self.rt.log(f'{self.name}: entered before it was armed; counts as triggered')
        self.emit({'enabled': True, 'armedAt': self.armed_at})

    m_arm = m_reset
    m_enable = m_reset

    def m_forget(self):
        """Whoever went through before counts no more, not even for the next `reset()`."""
        self.fired = self.early = False

    def m_disable(self):
        self.enabled = False
        self.emit({'enabled': False, 'armedAt': self.armed_at})

    def m_is_triggered(self):
        # A trigger this world has no row for (a ported script's) cannot fire: it is no gate here.
        return self.fired or self.row is None

    def m_is_enabled(self):
        return self.enabled

    def fire(self):
        if not self.enabled:
            self.early = True
        self.fired = True


class Sequence(Row):
    def __init__(self, *a):
        super().__init__(*a)
        self.id, self.done_at, self.target = 0, None, None

    def m_start(self, target=None, *_):
        self.id += 1
        # Where it plays: at a nav point, an object. Kept until another is given, as in tools/script-host.
        self.target = target.ref() if hasattr(target, 'ref') else self.target
        # A sequence counts as done after D1S_SEQUENCE_SECONDS (default 4 s, an open value of ours), or, with
        # D1S_SEQUENCE_CONTENT=1 (this mod's sidecar.mjs only), after its own length from content
        # (WORLD.sequences.json, tools/seqdurations.py: the definition's f32 beside its content tag; the Devils' Lair's
        # dialogue rows read 1.2 to 22.1 s and match their lines' spoken lengths). A row with no length keeps the default.
        secs = float(knob('D1S_SEQUENCE_SECONDS', 4))
        if knob('D1S_SEQUENCE_CONTENT') == '1' and self.row is not None:
            own = getattr(self.rt, 'seq_seconds', {}).get(f'{self.bundle}:{self.row[1]}', 0.0)
            if own > 0:
                secs = own
        self.done_at = self.rt.tick + int(secs * self.rt.tick_hz)
        self.emit({'playing': {'id': self.id, 'startedAt': self.rt.now}, **({'target': self.target} if self.target else {})})

    m_play = m_start

    def m_is_done(self):
        return self.done_at is None or self.rt.tick >= self.done_at

    def m_is_playing(self):
        return not self.m_is_done()

    def m_skip(self):
        self.done_at = self.rt.tick

    def m_stop(self, *_):
        self.m_skip()
        if self.rt.ambient and self.id:     # a public area's only: a mission's runs as before
            self.emit({})


class Cinematic(Row):
    def __init__(self, *a):
        super().__init__(*a)
        self.playing, self.finished = False, False

    def m_play(self, *_):
        self.playing, self.finished = True, False
        self.emit({'playing': {'startedAt': self.rt.now}})

    m_start = m_play

    def m_is_done(self):
        return self.finished

    def finish(self):
        self.playing, self.finished = False, True
        self.emit({'playing': None})


class Object(Row):
    def __init__(self, *a):
        super().__init__(*a)
        self.present, self.incarnation, self.revision, self.position, self.used = False, 1, 0, 0.0, False
        self.resets, self.captured, self.locks, self.locked = 0, False, 0, False       # as a zone to capture (Capturable)

    def _send(self):
        st = {'present': self.present, 'incarnation': self.incarnation}
        if getattr(self, 'interactable', None):
            st['interactable'] = self.interactable
        if self.revision:
            st['device'] = {'position': self.position, 'revision': self.revision}
        if self.resets or self.locks:
            st['capturable'] = {'icon': 0, 'locked': self.locked, 'lockStamp': self.locks, 'resetStamp': self.resets}
        if getattr(self, 'icon', None) is not None:
            st['icon'] = self.icon
        if getattr(self, 'marker', None) is not None:
            st['marker'] = self.marker
        for k in ('markerFaction', 'markerNumber'):
            if getattr(self, k, None) is not None:
                st[k] = getattr(self, k)
        self.emit(st)

    def m_set_icon(self, kind=0, number=None, faction=None, *_):
        """The kind of the marker over it, a number of the game's (0 to 31): its icon. With it the marker's own number, and the
        faction (its name's hash) whose emblem kind 18 has. The host sends them with an interactable placement only."""
        self.icon = int(kind)
        self.markerNumber = None if number is None else int(number)
        self.markerFaction = None if faction is None else int(faction) & 0xFFFFFFFF
        if self.present:
            self._send()

    def m_show_marker(self, shown=True, *_):
        """Whether the marker over it is on the screen, for everybody. With an interactable placement only. It goes out with what
        the script tells the interactable next."""
        self.marker = bool(shown)

    def m_create(self, *_):
        if self.present or getattr(self, 'destroyed', False):
            self.incarnation += 1
        self.present, self.destroyed = True, False
        self._send()

    m_place = m_create
    m_show = m_create

    def m_delete_object(self, *_):
        # The original host is read to destroy an object as a NEW incarnation with present 0 (1 -> 2). With the same incarnation the client
        # kept the object (Devil's Lair webs). D1S_DELETE_NEW_INCARNATION=1 (set by this mod's sidecar.mjs;
        # off by default so VOG's runner is unchanged) does it the live way.
        if self.present and (self.rt.ambient or knob('D1S_DELETE_NEW_INCARNATION', '0') == '1'):
            self.incarnation += 1
            self.destroyed = True
        self.present = False
        self._send()

    m_destroy = m_delete_object
    m_hide = m_delete_object
    m_delete = m_delete_object

    def m_set_device_position(self, p=1.0, *_):
        self.revision += 1
        self.position = float(p)
        self._send()

    def m_open(self, *_):
        self.m_set_device_position(1.0)

    def m_close(self, *_):
        self.m_set_device_position(0.0)

    def m_is_present(self):
        return self.present

    def m_used(self):
        return self.used

    def m_arm(self, *_):
        self.used, self.armed = False, True
        if not self.present:
            self.m_create()

    def m_disarm(self, *_):
        self.armed = False
        if getattr(self, 'interactable', None):
            self.interactable = None
            self._send()

    def m_import_identifier(self):
        return self.name

    def m_set_interactable_for(self, filt=None, *_):
        # Without it there was no use prompt: make this placement usable by the filter's players, the
        # row field the host's encoder reads with D1_AH_SCRIPTS_INTERACTABLE ({filter, enabled: false} = mode 1, enabled
        # for the filter's players). The restored scripts' _use.set_enabled_player_filter does the same; this separate
        # name keeps scripts that call that (VOG) unchanged until it is checked there.
        ref = filt.ref() if hasattr(filt, 'ref') else None
        self.interactable = {'filter': ref, 'enabled': False} if ref else None
        self.armed, self.used = True, False
        if not self.present:
            self.present = True
        self._send()

    def m_is_alive(self):
        return self.present


class PlayerMonitor(Row):
    def __init__(self, *a):
        super().__init__(*a)
        self.count = 0
        self.seen_player = False

    def sense(self, count):
        self.count = count
        # Remember even a brief enter/leave pair between ticks. Only scripts
        # asking for history see it. test_any_inside still means occupied now.
        if count > 0:
            self.seen_player = True

    def m_has_seen_player(self):
        return self.seen_player

    def m_get_count(self):
        return self.count

    def m_test_any_inside(self):
        return self.count > 0


class LifetimeSensor(Row):
    def m_set_state(self, s):
        s = LIFETIME.get(s, s) if isinstance(s, str) else s
        self.rt.lifetime = s
        self.rt.change(self, 'lifetime', {'state': s, 'joinFlag': True}, wire={'phase': LIFETIME_WIRE.get(s)})

    def m_end_game(self, seconds=30, *_):
        self.m_set_state(5)
        self.rt.end_after(float(seconds))

    def m_get_state(self):
        return self.rt.lifetime



# ---- interactables, the restored prefab's way (act_*_interact.esu: the object, a filter of the players
# with an activity flag, the interactable enabled for that filter, the flag activated). The host already encodes each
# piece (row_encoders.rs "objectFilter" and the object's "interactable"; SidecarMsg::ActivityFlag sets the flag in
# the player rows; an interaction incident comes back as `interaction` with the object's identifier hash).
class ObjectFilter(Row):
    def __init__(self, *a):
        super().__init__(*a)
        self.flags = []

    def m_add_players_with_activity_flag(self, flag=None, *_):
        h = getattr(flag, 'hash', None)
        if h is not None and h not in self.flags:
            self.flags.append(h)
            self.emit({'predicates': [{'kind': 'playersWithActivityFlag', 'flagNameHash': f} for f in self.flags]})

    def m_clear(self, *_):
        self.flags = []
        self.emit({'predicates': []})


class ActivityFlag(Row):
    """A flag the host writes into the player rows (players with it are in the filters that name it). Its hash is the
    FNV-1 of the first name it is bound to (import_only_bind("...")), else of its own row name."""
    def __init__(self, *a):
        super().__init__(*a)
        self.hash, self.active = None, False

    def _h(self):
        if self.hash is None:
            self.hash = fnv1(self.name)
        return self.hash

    def m_import_only_bind(self, x=None, *_):
        if isinstance(x, str) and self.hash is None:
            self.hash = fnv1(x)

    def m_activate(self, *_):
        self.active = True
        self.rt.out({'type': 'activity_flag', 'hash': self._h(), 'active': True})

    def m_clear(self, *_):
        if self.active:
            self.active = False
            self.rt.out({'type': 'activity_flag', 'hash': self._h(), 'active': False})

    def m_is_active(self):
        return self.active

    def m_import_identifier(self):
        return self.name


class Interactable(Row):
    """`interactable _use` bound to its object (_use.import_only_bind(_object)): the use goes to that object."""
    def __init__(self, *a):
        super().__init__(*a)
        self.target, self.stamp = None, -1

    def m_import_only_bind(self, x=None, *_):
        if isinstance(x, Object):
            self.target = x

    def _obj(self):
        return self.target

    def m_set_enabled_player_filter(self, filt=None, *_):
        o = self._obj()
        if o is not None:
            o.m_set_interactable_for(filt)

    def m_enable_all_players(self, *_):
        # Usable by everyone: the host's row for `enabled` with no filter (mode 2). `stamp` counts the armings.
        o = (self.rt.patrol or self.rt.ambient) and self._obj()      # patrols and public areas only: a mission's runs as before them
        if o:
            self.stamp += 1
            o.interactable = {'enabled': True, 'filter': None, 'used': {'stamp': self.stamp, 'value': False}}
            o.armed, o.used = True, False
            o.present = True
            o._send()

    def m_disable_all_players(self, *_):
        # Usable by nobody: the placement stays, switched off (mode 1 with no filter), under the next stamp, as recorded.
        o = (self.rt.patrol or self.rt.ambient) and self._obj()
        if o:
            self.stamp += 1
            o.interactable = {'enabled': False, 'filter': None, 'used': {'stamp': self.stamp, 'value': False}}
            o.armed = False
            o._send()

    def m_set_disabled_player_filter(self, filt=None, *_):
        # The host's exclude form (row_encoders.rs "object"): enabled true with a filter = mode 2, disabled for the
        # filter's players. The command stays on the object, switched off, instead of being dropped.
        o = self._obj()
        if o is not None and filt is not None and hasattr(filt, 'ref'):
            o.interactable = {'filter': filt.ref(), 'enabled': True}
            o._send()
        elif o is not None:
            o.m_disarm()

    def m_is_active(self):
        o = self._obj()
        return bool(o and o.used)

class Capturable(Row):
    """`capturable _zone` bound to its object (_zone.import_only_bind(object)): a zone players fill by standing in it. It runs by
    itself in the game, which says when it is captured (PROTOCOL.md `capturable`)."""
    def __init__(self, *a):
        super().__init__(*a)
        self.target = None

    def m_import_only_bind(self, x=None, *_):
        if isinstance(x, Object):
            self.target = x

    def m_reset(self, *_):
        if self.target:
            self.target.resets += 1
            self.target.captured = False
            self.target._send()

    def _lock(self, locked):
        if self.target:
            self.target.locked = locked
            self.target.locks += 1
            self.target._send()

    def m_lock(self, *_):
        """Nobody can fill it, and the game shows nothing of it."""
        self._lock(True)

    def m_unlock(self, *_):
        self._lock(False)

    def m_is_captured(self):
        return bool(self.target and self.target.captured)

TYPES = {
    'squad': Squad, 'squad_member': Actor, 'actor': Actor, 'player_objective': PlayerObjective,
    'player_trigger': PlayerTrigger, 'trigger_volume': TriggerVolume, 'sequence': Sequence,
    'dialog_sequence': Sequence, 'cinematic': Cinematic, 'object': Object, 'interactable': Interactable, 'capturable': Capturable,
    'device': Object, 'player_monitor': PlayerMonitor, 'nav_point': NavPoint, 'location': NavPoint,
    'object_filter': ObjectFilter, 'action_point': RefOnly, 'firing_area': RefOnly, 'squad_group': RefOnly,
    'trigger_group': RefOnly, 'activity_flag': ActivityFlag, 'encounter': RefOnly, 'scoreboard': RefOnly,
    'passenger': Passenger, 'control_path': ControlPath, 'control_point_set': ControlPath, 'loot': Loot,
}
