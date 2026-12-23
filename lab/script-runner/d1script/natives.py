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
                29: 'playerTrigger', 32: 'playerObjective', 33: 'objectFilter', 37: 'passenger'}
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

    def __repr__(self):
        return f'<{type(self).__name__} {self.name}>'


class RefOnly(Row):
    """Rows the scripts only point at (nav points, locations, filters, volumes, action points)."""

    def call(self, method, args):
        return self.rt.missing(f'{type(self).__name__}.{method}', self)


class TriggerVolume(RefOnly):
    def m_test_any_inside(self):
        return False


class NavPoint(RefOnly):
    pass


class Squad(Row):
    def __init__(self, *a):
        super().__init__(*a)
        self.wave, self.placed_at, self.count, self.reported, self.zero_since, self.placed = 0, None, 0, False, None, False
        self.place_tick = 0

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
        # a placement with no cell counts spawns no one (row_encoders.rs F46). The squad's CELLS come from content (tools/squadcells.py);
        # bodies per cell are not in content, so a STAND-IN: D1_SCRIPTHOST_BODIES (default 3) shared over the cells, at
        # least 1 each ([1, 1] for 2 cells, [3] for 1).
        n = int(os.environ.get('D1_SCRIPTHOST_BODIES', '3'))
        if knob('D1S_LAB_NO_SPAWN') == '1':
            n = 0          # LAB ONLY (lab.json): placed with no one, to walk a strike's phases without enemies
        if self.placed_at is not None and n > 0:
            cells = int(getattr(self.rt, 'squad_cells', {}).get(self.name, 0) or 0)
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
        self.emit(st)

    def m_place(self, *_):
        if self.placed:
            self.wave += 1
        self.placed, self.placed_at, self.reported, self.zero_since, self.count = True, self.rt.now, False, None, 0
        self.lab_fallen = False
        self.state_up = self.state_down = False   # squad_state for squads with no count (runtime.py)
        self.place_tick = self.rt.tick
        self.rt.note_place(self)
        self._send()

    m_spawn = m_place
    m_create = m_place

    def m_members_from_actors(self, *_):
        """this squad's named members come from their own rows (Actor.activate): its placement asks for no
        bodies (see _send)."""
        self.members_by_actor = True
        return None

    def m_clear(self, *_):
        self.placed, self.placed_at = False, None
        self.emit({'wave': 0, 'placedAt': None})

    m_erase = m_clear
    m_delete = m_clear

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

    def m_was_reported_alive(self):
        return self.reported or self.absent() or self.assumed_dead()

    def m_held_down(self, seconds=0):
        if self.absent() or self.assumed_dead():
            return True
        return self.zero_since is not None and self.rt.tick - self.zero_since >= float(seconds) * self.rt.tick_hz

    def m_reports_flowing(self):
        return self.rt.squad_reports > 0

    def m_is_placed(self):
        return self.placed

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
        # the task record's +0x0C (objective definition, class-0x8080050B list). A hash string (the restored scripts'
        # set_task("0x...")) is not mapped to an index yet and is ignored.
        if isinstance(task, (int, float)) and not isinstance(task, bool):
            self.task = int(task)
            self.task_influencer = int(influencer) if isinstance(influencer, (int, float)) else -1
            if self.placed_at is not None:
                self._send()
        return None

    def m_activate_temperament(self, *_):
        return None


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
    - enabled: off, the client removes the unit (0x1bcd60 -> 0x1bcae0): how a dropship leaves after its flight."""

    def __init__(self, *a):
        super().__init__(*a)
        self.squad = None
        self.incarnation = 0
        self.enabled = False
        self.placement = None
        self.script = None
        self.cookie = 0
        self.state = None          # the client's last report: (incarnation, cookie, pc, failed)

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
        self.emit({'placed': True, 'incarnation': 1})

    def _send(self):
        st = {'placed': True, 'incarnation': self.incarnation, 'enabled': self.enabled}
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
    `cs.scripted_sequence(name)`, `cs.set_channel_scalar(channel, value...)`, `cs.face(target, marker)`.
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


class PlayerObjective(Row):
    def __init__(self, *a):
        super().__init__(*a)
        self.stage, self.nav, self.progress = 0, [], None

    def _send(self):
        st = {'state': self.stage, 'navPoints': self.nav}
        # the objective's progress counter (current of total). Sent only with D1S_OBJECTIVE_PROGRESS=1 (this
        # sidecar.mjs beside this package; the host needs #1151).
        if self.progress is not None and knob('D1S_OBJECTIVE_PROGRESS', '0') == '1':
            st['progress'] = {'current': self.progress[0], 'total': self.progress[1]}
            #  (still no counter on screen; the sidecar log cuts row lines at 400 chars, so whether the
            # counter went out could not be read): one short line per counter sent
            self.rt.log(f'{self.name}: objective counter {self.progress[0]}/{self.progress[1]} sent (state {st.get("state")})')
        self.emit(st)

    def m_progress_activate(self, start=0, total=0, *_):
        self.progress = [int(start), int(total)]
        self._send()

    def m_progress_update(self, n=0, *_):
        if self.progress is None:
            self.progress = [0, 0]
        self.progress[0] = int(n)
        self._send()

    def m_progress_is_complete(self):
        return self.progress is not None and self.progress[1] > 0 and self.progress[0] >= self.progress[1]

    def _set(self, s):
        self.stage = s
        self._send()

    def m_set_incoming(self):
        self._set(1)

    def m_set_active(self):
        self._set(2)

    def m_set_complete(self):
        self._set(3)

    def m_set_failed(self):
        self._set(4)

    def m_clear(self):
        self.nav = []
        self._set(0)

    def m_nav_point_activate(self, np=None, *_):
        r = np.ref() if hasattr(np, 'ref') else None
        self.nav = [{'ref': r}] if r else []
        self._send()

    def m_nav_point_clear(self, *_):
        self.nav = []
        self._send()

    def m_is_active(self):
        return self.stage == 2

    def m_is_complete(self):
        return self.stage == 3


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
        self.id, self.done_at = 0, None

    def m_start(self, *_):
        self.id += 1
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
        self.emit({'playing': {'id': self.id, 'startedAt': self.rt.now}})

    m_play = m_start

    def m_is_done(self):
        return self.done_at is None or self.rt.tick >= self.done_at

    def m_is_playing(self):
        return not self.m_is_done()

    def m_skip(self):
        self.done_at = self.rt.tick

    m_stop = m_skip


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

    def _send(self):
        st = {'present': self.present, 'incarnation': self.incarnation}
        if getattr(self, 'interactable', None):
            st['interactable'] = self.interactable
        if self.revision:
            st['device'] = {'position': self.position, 'revision': self.revision}
        self.emit(st)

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
        if self.present and knob('D1S_DELETE_NEW_INCARNATION', '0') == '1':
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
        self.target = None

    def m_import_only_bind(self, x=None, *_):
        if isinstance(x, Object):
            self.target = x

    def _obj(self):
        return self.target

    def m_set_enabled_player_filter(self, filt=None, *_):
        o = self._obj()
        if o is not None:
            o.m_set_interactable_for(filt)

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

TYPES = {
    'squad': Squad, 'squad_member': Actor, 'actor': Actor, 'player_objective': PlayerObjective,
    'player_trigger': PlayerTrigger, 'trigger_volume': TriggerVolume, 'sequence': Sequence,
    'dialog_sequence': Sequence, 'cinematic': Cinematic, 'object': Object, 'interactable': Interactable,
    'device': Object, 'player_monitor': PlayerMonitor, 'nav_point': NavPoint, 'location': NavPoint,
    'object_filter': ObjectFilter, 'action_point': RefOnly, 'firing_area': RefOnly, 'squad_group': RefOnly,
    'trigger_group': RefOnly, 'activity_flag': ActivityFlag, 'encounter': RefOnly, 'scoreboard': RefOnly,
    'passenger': Passenger, 'control_path': ControlPath,
}
