# SPDX-License-Identifier: GPL-2.0-or-later
"""The session: loads a world's scripts and content export, binds every declaration to its row, runs the threads
on the host's clock and turns host events into script facts. Speaks tools/script-host/PROTOCOL.md v1 (handle())."""
import json
import os
import sys
from pathlib import Path

from . import lang as L
from .interp import (Interp, Instance, ScriptHandle, Thread, Wait, Enum, ScriptError, PRIMITIVES, bundle_hash, Native,
                     fnv1, fmt)
from . import natives as N

ACTIVITY_COMPLETE = {'type': 'activity_complete', 'id': 965, 'name': 'activity_complete', 'name_hash': 0x42660690}
SCRIPT_EXT = ('.es', '.esp', '.esu')
ORDER_TABLES = Path(__file__).resolve().parents[3] / 'ps4' / 'fixtures' / '56578' / 'scripts'


def deco(mod, name):
    return [args for n, args in mod.decorators if n == name]


class Utilities(Native):
    """`c_lifetime_script_utilities`, `c_player_script_utilities`, ...: the engine's script utilities."""

    def __init__(self, rt, name):
        self.rt, self.name = rt, name

    def call(self, method, args):
        rt = self.rt
        if method == 'get_lifetime_sensor':
            return rt.lifetime_sensor
        if method == 'all_players_are_ready':
            return rt.players_ready()
        if method in ('enable_all_players', 'disable_all_players', 'set_all_players_input'):
            return None
        if method == 'get_player_count':
            return max(1, len(rt.players))
        return rt.missing(f'{self.name}.{method}')


class Runtime:
    def __init__(self, out=None, log=None):
        self.out = out or (lambda m: None)
        self.log = log or (lambda t: None)
        self.interp = Interp(self)
        self.tick, self.now, self.tick_hz = 0, 0, 10
        self.threads, self.pending, self.changes = [], [], []
        self.natives = {}                 # (bundle, typeId, typeIndex) -> Row
        self.event_due = None             # the public event the host wants to begin (public_event), until its script hears of it
        self.by_name = {}                 # (bundle, name) -> Row
        self.players, self.spawned = {}, False
        self.squad_reports, self.lifetime = 0, None
        self.kills = 0                   # the fireteam's on patrol (`kill`)
        self.user_class = -1             # of whoever last used something (`interaction`)
        self.deeds = {}                  # what else they did there, how often (`deed`)
        self.dropped = 0                 # missions its members dropped on patrol (`mission_dropped`)
        self.unresolved, self.missing_seen, self.notes = [], set(), []
        self.end_at, self.ended, self.completed = None, False, False
        self.root = None
        self.phases, self.phase_now = [], None
        self.carriers = set()            # members whose drop is not done (natives.Actor.m_drop_squad)
        self.active, self.tables = None, None   # the host's active bundles; the order tables, read at first use
        self.activity, self.loot_ids, self.nav_places = '', {}, {}

    # ---- loading ----
    def load(self, scripts_dirs, activity, bundles_path):
        self.activity = activity
        mods = []
        seen = set()
        for d in scripts_dirs:
            # A folder that holds es/ is one world's folder; any other is a folder of world folders. A file is known by
            # its path below the world folders, and the first folder that has it wins: a world folder listed before the
            # project's script folder replaces only the files it holds (an overlay).
            world = Path(d).name + '/' if (Path(d) / 'es').is_dir() else ''
            for p in sorted(Path(d).rglob('*')):
                if p.suffix in SCRIPT_EXT and p.is_file():
                    key = (world + p.relative_to(d).as_posix()).lower()
                    if key in seen:
                        continue
                    seen.add(key)
                    try:
                        mods.append(L.parse(p.read_text(encoding='utf-8', errors='replace'), str(p)))
                    except L.ParseError as e:
                        self.notes.append(f'parse error: {e}')
        roots = [m for m in mods if any(a and a[0] == activity for a in deco(m, 'activity'))]
        #  (LAB, D1S_LAB_LIVE=1): the modules and their file times, for lab_live()'s reload
        self.all_mods = mods
        self.mod_mtime = {}
        for m in mods:
            try:
                self.mod_mtime[m.path] = os.path.getmtime(m.path)
            except OSError:
                pass
        doc = json.loads(Path(bundles_path).read_text(encoding='utf-8')) if bundles_path and Path(bundles_path).is_file() else None
        self.rows = {}
        # squad cell counts from content (tools/squadcells.py: WORLD.squads.json beside the export)
        sp = Path(bundles_path).with_suffix('.squads.json') if bundles_path else None
        self.squad_cells = json.loads(sp.read_text(encoding='utf-8')) if sp and sp.is_file() else {}
        # which object rows a used identifier names, and which identifier a loot row has (tools/objectids.py: WORLD.ids.json
        # beside the export)
        sp = Path(bundles_path).with_suffix('.ids.json') if bundles_path else None
        ids = json.loads(sp.read_text(encoding='utf-8')) if sp and sp.is_file() else {}
        self.object_ids = {int(h, 16): [tuple(r) for r in rows if len(r) == 2] for h, rows in ids.items()}
        self.loot_ids = {tuple(r[:2]): int(h, 16) for h, rows in ids.items() for r in rows if len(r) == 3}
        # where its nav points stand (tools/navpoints.py: WORLD.navs.json beside the export)
        sp = Path(bundles_path).with_suffix('.navs.json') if bundles_path else None
        navs = json.loads(sp.read_text(encoding='utf-8')) if sp and sp.is_file() else {}
        self.nav_places = {(int(b), int(ix)): at for b, rows in navs.items() for ix, at in rows.items()}
        #  (update all enemies at once so they don't sit in their invincible spawn rooms): every AI
        # objective's tasks from content (tools/squadorders.py: WORLD.orders.json beside the export), for the squads the
        # script gives no orders (natives.Squad default orders, D1S_DEFAULT_ORDERS=1)
        op = Path(bundles_path).with_suffix('.orders.json') if bundles_path else None
        try:
            self.orders = json.loads(op.read_text(encoding='utf-8')) if op and op.is_file() else {}
        except ValueError:
            self.orders = {}
        #  (decode which squad took which orders): each squad's task as its own content names it, with
        # the evidence (tools/squadmap.py: WORLD.squadmap.json beside the export; the task names, the firing areas and
        # the spawns). When it is there, the default orders use only its high/medium answers (natives.Squad.default_orders).
        mp = Path(bundles_path).with_suffix('.squadmap.json') if bundles_path else None
        try:
            sm = json.loads(mp.read_text(encoding='utf-8')) if mp and mp.is_file() else None
            self.squadmap = None if sm is None else {
                int(b): {sq['typeIndex']: sq['verdict'] for sq in v.get('squads', [])} for b, v in sm.items()}
        except (ValueError, KeyError, TypeError):
            self.squadmap = None
        # the world's control paths (tools/pathmap.py: WORLD.paths.json beside the export): each path row's
        # marker times and points, for command scripts that follow a path (natives.CommandScript.follow_path).
        pp = Path(bundles_path).with_suffix('.paths.json') if bundles_path else None
        try:
            pj = json.loads(pp.read_text(encoding='utf-8')) if pp and pp.is_file() else None
            self.paths = {} if pj is None else {
                int(b): {int(ix): v for ix, v in rows.items()} for b, rows in pj.get('bundles', {}).items()}
        except (ValueError, KeyError, TypeError, AttributeError):
            self.paths = {}
        # each sequence row's length from content (tools/seqdurations.py: WORLD.sequences.json beside the
        # export, {"bundle:typeIndex": {name, seconds, content}}); read by Sequence only with D1S_SEQUENCE_CONTENT=1
        qp = Path(bundles_path).with_suffix('.sequences.json') if bundles_path else None
        try:
            self.seq_seconds = {k: float(v.get('seconds') or 0) for k, v in json.loads(qp.read_text(encoding='utf-8')).items()} \
                if qp and qp.is_file() else {}
        except (ValueError, AttributeError):
            self.seq_seconds = {}
        if doc:
            for b in (doc['bundles'] if isinstance(doc, dict) else doc):
                self.rows[b['bundle']] = {r['name']: (r['typeId'], r['typeIndex']) for r in b['rows'] if r.get('name')}
            self.slices = doc.get('slices', []) if isinstance(doc, dict) else []
        else:
            self.slices = []
        if not roots:
            self.root = None
            return
        root = roots[0]
        # the world's folder: the one above `es/` (ps4/scripts/56578/<world>/es/...), else the root's own folder
        rp = Path(root.path)
        es = next((p for p in rp.parents if p.name == 'es'), None)
        self.world_dir = es.parent if es is not None else rp.parent
        here = [m for m in mods if Path(m.path).is_relative_to(self.world_dir)]
        self.classes = {}
        for m in mods:                     # other worlds' classes, then this world's (which win)
            self.classes.setdefault(Path(m.path).stem, m)
        for m in here:
            self.classes[Path(m.path).stem] = m
        self.root_mod = root
        # bundles.map (d1script.port): a ported folder's bundle names -> the target world's bundle hashes
        self.bundle_map = {}
        for mp in [self.world_dir / 'bundles.map', self.world_dir.parent / 'bundles.map']:
            if mp.is_file():
                for ln in mp.read_text(encoding='utf-8').splitlines():
                    if ln.strip() and not ln.startswith('#'):
                        k, v = ln.split()[:2]
                        self.bundle_map[k] = int(v, 16)
                break
        self.bundle_mods = [m for m in here if deco(m, 'activity_bundle') and m is not root]

    def bh(self, name):
        return self.bundle_map.get(str(name), bundle_hash(name)) if hasattr(self, 'bundle_map') else bundle_hash(name)

    def bundle_of(self, mod):
        a = deco(mod, 'activity_bundle')
        return self.bh(a[0][0]) if a and a[0] else None

    # ---- binding ----
    def instantiate(self, mod, prefix, bundle, name):
        inst = Instance(self, mod, prefix, bundle, name)
        for d in mod.decls:
            inst.fields[d.name] = self.member(inst, d)
        for f in mod.funcs.values():
            if f.kind == 'script':
                inst.scripts[f.name] = ScriptHandle(inst, f)
        return inst

    def member(self, inst, d):
        if d.type in PRIMITIVES:
            return self.run_sync(self.interp.ev(d.value, _Env(inst))) if d.value is not None else PRIMITIVES[d.type]
        if d.count is not None:
            n = int(self.run_sync(self.interp.ev(d.count, _Env(inst))))
            return [self.member(inst, L.Decl(d.line, d.type, f'{d.name}[{i}]')) for i in range(n)]
        if d.type == 'encounter_handle':
            h = self.bh(d.name)
            if (self.patrol or self.ambient) and h not in self.bundle_insts:      # a bundle no name was found for goes by its file: bundle_8bd80dbe.es
                h = next((self.bundle_of(m) for m in self.bundle_mods if Path(m.path).stem == d.name), h)
            b = self.bundle_insts.get(h)
            if b is None:
                self.unresolved.append({'name': d.name, 'type': d.type, 'why': 'no script for that encounter bundle'})
                return N.RefOnly(self, h, d.name, None)
            return b
        cls = self.classes.get(d.type)
        if cls is not None and not deco(cls, 'activity_bundle'):
            return self.instantiate(cls, inst.prefix + d.name + '.', inst.bundle, inst.prefix + d.name)
        ntype = N.TYPES.get(d.type)
        full = inst.prefix + d.name
        row = self.rows.get(inst.bundle, {}).get(full)
        if row is None and ntype is None:
            # an archetype we have no class for: bind its children by name (`<name>._player_objective`, ...)
            kids = {n[len(full) + 1:]: r for n, r in self.rows.get(inst.bundle, {}).items() if n.startswith(full + '.')}
            self.notes.append(f'no class {d.type!r} for {full} ({len(kids)} child rows)')
            ntype = N.RefOnly
        if ntype is None:
            ntype = {1: N.Squad, 2: N.Actor, 4: N.Object, 5: N.Sequence, 6: N.Cinematic, 28: N.PlayerMonitor,
                     29: N.PlayerTrigger, 32: N.PlayerObjective, 35: N.Loot, 37: N.Passenger, 56: N.ControlPath}.get(row[0], N.RefOnly)
            self.notes.append(f'type {d.type!r} taken as {ntype.__name__} from row type {row[0]} ({full})')
        nat = ntype(self, inst.bundle, full, row)
        if row is None and ntype not in (N.RefOnly, N.Interactable, N.Capturable):     # these are their objects': no rows of their own
            self.unresolved.append({'name': full, 'type': d.type, 'bundle': f'{inst.bundle:#010x}'})
        if row is not None:
            self.natives[(inst.bundle, row[0], row[1])] = nat
        self.by_name[(inst.bundle, full)] = nat
        return nat

    def find_native(self, bundle, name, cls=None):
        n = self.by_name.get((bundle, name))
        return n if (n is not None and (cls is None or isinstance(n, cls))) else None

    def table_task(self, bundle, squad, objective, dropped=False):
        """(task, influencer) for a squad its script gave an objective but no task, from the project's committed tables of
        row indices, as tools/script-host/src/default_task.mjs reads them: known-orders.tsv (D1_SCRIPTS_KNOWN_ORDERS=1,
        recorded from the original), then nearest-orders.tsv (D1_SCRIPTS_NEAREST_ORDERS=1, ours). Both leave out two ambient
        bundles, 0x8CC31436, whose rows differ between worlds (on Venus, the Ishtar Commons), and 0x8A6309EE (Mars region
        128): with the second table on, a squad of a public area or a patrol in neither takes its objective's first task (never in a mission). OURS, a stand-in: the recorded orders of the ambient squads
        are the first task 178 times in 289, and the nearest one no more often. None: no table has it, or the world's
        content (WORLD.orders.json) does not give the task's influencer.
        dropped: a squad a ship or a cloud let out takes the first task as well, or it stands where it came down (OURS: 13 of
        the 16 such squads with a recorded order have that one)."""
        if self.tables is None:
            self.tables = []
            for on, name in (('D1_SCRIPTS_KNOWN_ORDERS', 'known-orders.tsv'), ('D1_SCRIPTS_NEAREST_ORDERS', 'nearest-orders.tsv')):
                table = {}
                if os.environ.get(on, '').strip() == '1':
                    for line in (ORDER_TABLES / name).read_text(encoding='utf-8').splitlines():
                        if line.startswith('0x'):
                            b, s, o, t = line.split()[:4]
                            table.setdefault((int(b, 16), int(s), int(o)), int(t))
                self.tables.append((name, table))
            self.tabled = {key[0] for _, table in self.tables for key in table}
        tasks = next((o['tasks'] for o in self.orders.get(str(bundle)) or [] if o['typeIndex'] == objective), [])
        for name, table in self.tables:
            task = table.get((bundle, squad, objective))
            if task is not None:
                return (task, tasks[task]['influencer'], name) if 0 <= task < len(tasks) else None
        if dropped and tasks:
            return 0, tasks[0]['influencer'], "the objective's first: it was dropped"
        if self.tables[1][1] and (not self.phases or self.patrol) and bundle not in self.tabled and tasks:
            return 0, tasks[0]['influencer'], "the objective's first: its area is in no table"
        return None

    def start(self):
        # A world whose root has no phases (a public area's ambient world) runs only the bundles the host named active
        # before the start: one instance is one area, and the other areas' squads are other instances'.
        if self.active is not None and not deco(self.root_mod, 'phase'):
            self.bundle_mods = [m for m in self.bundle_mods if self.bundle_of(m) in self.active]
        self.bundle_insts = {}
        for m in self.bundle_mods:
            h = self.bundle_of(m)
            self.bundle_insts[h] = None
        rb = self.bundle_of(self.root_mod) or self.bh(self.activity)
        # the binder (lifetime row): the bundle whose rows hold `lifetime` (type 16)
        lt = next(((b, r) for b, rows in self.rows.items() for n, r in rows.items() if r[0] == 16 and n == 'lifetime'), None)
        self.lifetime_sensor = N.LifetimeSensor(self, lt[0] if lt else 0, 'lifetime', lt[1] if lt else None)
        # bundles first (they hold the squads), then the activity root, whose phases point at them; one that names another after it
        for m in sorted(self.bundle_mods, key=lambda m: any(d.type == 'encounter_handle' for d in m.decls)):
            h = self.bundle_of(m)
            self.bundle_insts[h] = self.instantiate(m, '', h, '')
        self.root = self.instantiate(self.root_mod, '', rb, '')
        self.root_bundle = rb
        self.phases = []
        for args in deco(self.root_mod, 'phase'):
            name, region = args[0], (args[1] if len(args) > 1 else None)
            self.phases.append((name, region))
        # patrols and public areas only, so far: in a mission it would arm interactables no run has had yet
        for inst in ([self.root] + list(self.bundle_insts.values())) if self.patrol or self.ambient else []:
            self.bind_imports(inst)
        for inst in [self.root] + list(self.bundle_insts.values()):
            self.start_threads(inst)
        self.spawn_gen(self.phase_driver(0), 'phases')

    @property
    def patrol(self):
        return self.activity.startswith('patrol_')

    @property
    def ambient(self):
        return self.activity.startswith('ambient_')

    def bind_imports(self, inst):
        """`def user_import()`: what a script binds before it starts (an interactable to its object), its members' first."""
        for v in inst.fields.values():
            for m in v if isinstance(v, list) else [v]:
                if isinstance(m, Instance) and m.prefix:
                    self.bind_imports(m)
        f = inst.module.funcs.get('user_import')
        if f is not None and f.kind != 'script':
            try:
                self.run_sync(self.interp.run_func(inst, f, []))
            except ScriptError as e:
                self.error(f'{inst!r}.user_import: {e}')

    def start_threads(self, inst):
        for f in inst.module.funcs.values():
            if f.kind == 'script' and any(n == 'startup' for n, _ in f.decorators):
                inst.scripts[f.name].thread = self.spawn(inst, f, [])
        for v in inst.fields.values():
            if isinstance(v, Instance) and v.prefix:
                self.start_threads(v)

    def phase_driver(self, first):
        for i in range(first, len(self.phases)):
            name, region = self.phases[i]
            inst = self.root.fields.get(name)
            self.phase_now = i
            sh = None
            if region is not None:
                r = str(region)
                sh = int(r, 16) if r.lower().startswith('0x') else fnv1(r)
            self.emit({'type': 'phase', 'index': i, 'name': name, 'name_hash': fnv1(name),
                       **({'slice_hash': sh} if sh is not None else {})})
            if not isinstance(inst, Instance):
                self.log(f'phase {name}: no mission instance (declare `<mission_file> {name}` in the root)')
                continue
            for part in ('init', 'main', 'complete'):
                f = inst.module.funcs.get(part)
                if f is not None:
                    yield from self.interp.run_func(inst, f, [])
        self.log('all phases done')

    # ---- threads ----
    def spawn(self, inst, func, args):
        return self.spawn_gen(self.interp.run_func(inst, func, args), f'{inst!r}.{func.name}')

    def spawn_gen(self, gen, name):
        t = Thread(gen, name)
        self.threads.append(t)
        self.step(t)
        return t

    def step(self, t):
        try:
            w = t.gen.send(None)
            while not isinstance(w, Wait):
                w = t.gen.send(None)
            t.wait = w
        except StopIteration as s:
            t.finished, t.result = True, s.value
        except ScriptError as e:
            t.finished = True
            self.error(f'{t.name}: {e}')
        except Exception as e:   # noqa: BLE001 - a script fault must not end the session
            t.finished = True
            self.error(f'{t.name}: {type(e).__name__}: {e}')

    def ready_to_run(self, t):
        w = t.wait
        if w is None:
            return True
        if w.until is not None and self.tick >= w.until:
            return True
        if w.pred is not None:
            try:
                return w.pred()
            except Exception as e:   # noqa: BLE001
                self.error(f'{t.name}: condition: {e}')
                return True
        return False

    def lab_place(self):
        """LAB ONLY (bot tests): place strike squads on demand. With D1S_LAB_PLACE_FILE set (this mod's
        sidecar.mjs; VOG's entry does not set it), a file at that path holding squad names - one per line, a full row
        name, its last part, or 'all:<text>' for every squad whose name contains it - places those squads now (as the
        script would: their objective and task if the script gave them one) and the file is removed."""
        path = os.environ.get('D1S_LAB_PLACE_FILE')
        if not path or not os.path.exists(path):
            return
        try:
            want = [l.strip() for l in open(path, encoding='utf-8') if l.strip() and not l.startswith('#')]
            os.remove(path)
        except OSError:
            return
        squads = [n for n in self.natives.values() if isinstance(n, N.Squad)]
        for w in want:
            if w.startswith('fall:'):
                # LAB ONLY, bot runs: 'fall:<name>' counts a squad as fallen now. The
                # client can keep a squad 'alive' with no member the squad reader can find, and
                # the Ghost deploy then waits on it. Logged; for unattended lab runs, never set by VOG.
                hit = [n for n in squads if n.name == w[5:] or n.name.split('.')[-1] == w[5:]]
                for n in hit:
                    n.lab_fallen = True
                    n.sense(0)
                    n.reported, n.zero_since = True, self.tick - 10 * self.tick_hz
                self.log(f'LAB fall {w[5:]!r}: {len(hit)} squad(s) counted as fallen')
                continue
            if w.startswith('all:'):
                hit = [n for n in squads if w[4:] in n.name]
            else:
                hit = [n for n in squads if n.name == w or n.name.split('.')[-1] == w]
            for n in hit:
                n.m_place()
            self.log(f'LAB place {w!r}: {len(hit)} squad(s) {[n.name for n in hit][:12]}')

    def all_instances(self):
        out, todo, seen = [], [self.root] + list(getattr(self, 'bundle_insts', {}).values()), set()
        while todo:
            x = todo.pop()
            if isinstance(x, list):
                todo.extend(x); continue
            if not isinstance(x, Instance) or id(x) in seen:
                continue
            seen.add(id(x)); out.append(x)
            todo.extend(v for v in x.fields.values() if isinstance(v, (Instance, list)))
        return out

    def lab_live(self):
        """Apply fixes while the game runs. LAB ONLY: D1S_LAB_LIVE=1 (this mod's sidecar.mjs; VOG's
        entry does not set it). (1) Every 2 s, a script file changed on disk is read again and its functions replace the
        old ones for every LATER call or wake: a running thread keeps the code it started with, and a file whose
        declarations changed is not taken (that needs a new run; logged). (2) Commands from D1S_LAB_LIVE_FILE, one per
        line, the file removed once read:  call <row name or its last part> <method> [args...]  |  wake <file stem>
        <script>  |  interact <row name> [by ...] (a bot's completed use of an ARMED object). Logged with 'LIVE'."""
        if os.environ.get('D1S_LAB_LIVE', '0') != '1':
            return
        if self.tick % max(1, 2 * self.tick_hz) == 0:
            for m in list(getattr(self, 'all_mods', [])):
                try:
                    mt = os.path.getmtime(m.path)
                except OSError:
                    continue
                if mt == self.mod_mtime.get(m.path):
                    continue
                self.mod_mtime[m.path] = mt
                try:
                    new = L.parse(Path(m.path).read_text(encoding='utf-8', errors='replace'), m.path)
                except Exception as e:  # noqa: BLE001
                    self.log(f'LIVE reload {Path(m.path).name}: NOT taken, parse error: {e}')
                    continue
                if [(d.type, d.name) for d in new.decls] != [(d.type, d.name) for d in m.decls]:
                    self.log(f'LIVE reload {Path(m.path).name}: NOT taken, its declarations changed (needs a new run)')
                    continue
                m.funcs = new.funcs
                n_inst = 0
                for inst in self.all_instances():
                    if inst.module is not m:
                        continue
                    n_inst += 1
                    for f in new.funcs.values():
                        if f.kind == 'script':
                            h = inst.scripts.get(f.name)
                            if h is None:
                                inst.scripts[f.name] = ScriptHandle(inst, f)
                            else:
                                h.func = f
                self.log(f'LIVE reload {Path(m.path).name}: {len(new.funcs)} functions taken by {n_inst} instance(s); '
                         f'running threads keep their code')
        path = os.environ.get('D1S_LAB_LIVE_FILE')
        if not path or not os.path.exists(path):
            return
        try:
            lines = [l.strip() for l in open(path, encoding='utf-8') if l.strip() and not l.startswith('#')]
            os.remove(path)
        except OSError:
            return
        def val(x):
            try:
                return int(x)
            except ValueError:
                try:
                    return float(x)
                except ValueError:
                    return x
        for ln in lines:
            w = ln.split()
            try:
                if w[0] == 'call' and len(w) >= 3:
                    hit = [n for (b, full), n in self.by_name.items() if full == w[1] or full.split('.')[-1] == w[1]]
                    for n in hit:
                        n.call(w[2], [val(x) for x in w[3:]])
                    self.log(f'LIVE call {w[1]}.{w[2]}{tuple(val(x) for x in w[3:])}: {len(hit)} row(s) {[n.name for n in hit][:6]}')
                elif w[0] == 'interact' and len(w) >= 2:
                    #  (can the bots deploy the Ghost?): a bot's completed interaction, reported by the
                    # bots' brain when that bot has held the use at the interactable's spot for the use's time. Taken
                    # only for an ARMED object (the script put the use up), as a client's interaction is.
                    armed = [n for n in self.natives.values() if isinstance(n, N.Object) and getattr(n, 'armed', False)
                             and not n.used and (n.name == w[1] or n.name.split('.')[-1] == w[1] or w[1] in n.name)]
                    if w[1] == '*':
                        # 'interact * by bot N' (the bots' brain knows where the use is, not its row): the
                        # client's own fallback rule (see 'interaction' below) - exactly one armed interactable, that one
                        sole = [n for n in self.natives.values() if isinstance(n, N.Object) and getattr(n, 'armed', False)
                                and not n.used and getattr(n, 'interactable', None)]
                        armed = sole if len(sole) == 1 else []
                    for n in armed:
                        n.used = True
                        who = ' '.join(w[3:] if w[2:3] == ['by'] else w[2:]) or 'a bot'
                        self.log(f'{n.name}: used (interaction by {who})')
                    self.log(f'LIVE interact {w[1]}: {len(armed)} armed object(s)')
                elif w[0] == 'wake' and len(w) == 3:
                    hit = [i for i in self.all_instances() if Path(i.module.path).stem == w[1] and w[2] in i.scripts]
                    for i in hit:
                        i.scripts[w[2]].call(self, 'wake', [])
                    self.log(f'LIVE wake {w[1]}.{w[2]}: {len(hit)} instance(s)')
                else:
                    self.log(f'LIVE: not understood: {ln!r}')
            except Exception as e:  # noqa: BLE001
                self.log(f'LIVE {ln!r} failed: {e}')

    def run_tick(self):
        self.lab_place()
        self.lab_live()
        for n in list(self.carriers):
            n.drop_overdue()
        for t in list(self.threads):
            if not t.finished and self.ready_to_run(t):
                self.step(t)
        self.threads = [t for t in self.threads if not t.finished]
        if self.end_at is not None and self.tick >= self.end_at and not self.ended:
            self.lifetime_sensor.m_set_state(6)
            self.ended = True
            self.pending.append({'type': 'ended'})

    def run_sync(self, gen):
        try:
            w = next(gen)
        except StopIteration as s:
            return s.value
        raise ScriptError('a condition or initializer tried to wait')

    # ---- facts the scripts read ----
    def players_ready(self):
        if self.players:
            return all(p.get('ready') for p in self.players.values())
        return self.spawned

    def note_place(self, squad):
        pass

    def end_after(self, seconds):
        self.end_at = self.tick + max(1, int(seconds * self.tick_hz))

    def global_value(self, name, env):
        if name.startswith('c_') and name.endswith('_utilities'):
            return Utilities(self, name)
        if name == 'e_activity_lifetime_state':
            return Enum(name, N.LIFETIME)
        if name == 'e_command_script_state':
            return Enum(name, {'executing': 'executing'})
        if name in ('true', 'false'):
            return name == 'true'
        f = getattr(self, 'g_' + name, None)
        return f

    def g_range(self, *args):
        """End-exclusive integer loops. The interpreter snapshots each iterable."""
        values = range(*args)
        if len(values) > 100_000:
            raise ScriptError('range exceeds the loop limit')
        return values

    def g_print(self, *a):
        self.log('script: ' + ' '.join(fmt(x) for x in a))

    # A patrol's missions (ps4/scripts/56578/patrol_*).
    def g_enemy_kills(self):
        return self.kills

    def g_emotes(self):
        return self.deeds.get('emote', 0)

    def g_things_gathered(self):
        """Chests and material nodes opened."""
        return self.deeds.get('gather', 0)

    def g_orbs_made(self):
        return self.deeds.get('orb', 0)

    def g_missions_dropped(self):
        return self.dropped

    def g_announce_incident(self, name_hash):
        """The host says an incident of the game's own, by its name's hash."""
        self.emit({'type': 'announce', 'name_hash': int(name_hash) & 0xFFFFFFFF})

    def g_user_class(self):
        """The class of whoever last used something: 0 Titan, 1 Hunter, 2 Warlock, -1 when the host does not know."""
        return self.user_class

    def g_pay_patrol_mission(self, reputation, glimmer, xp=0, incident=None):
        """`incident`: the name's hash of the one said beside `bounty_complete` (completion.rs PATROL_DONE_CHAINS)."""
        m = {'type': 'patrol_mission', 'reputation': int(reputation), 'glimmer': int(glimmer), 'xp': int(xp)}
        if incident is not None:
            m['incident'] = int(incident) & 0xFFFFFFFF
        self.emit(m)

    def g_set_activity_complete(self, *_):
        if not self.completed:
            self.completed = True
            self.pending.append(dict(ACTIVITY_COMPLETE))

    def g_command_script(self, *_):
        """a new command script (natives.CommandScript; a member runs it with execute())."""
        return N.CommandScript(self)

    def g_random_range(self, lo, hi):
        import random
        return random.Random(self.tick).randint(int(lo), int(hi))

    def g_import_only_bind(self, *a):
        return None

    g_bind = g_import_only_bind
    g_user_import = g_import_only_bind
    g_bind_area = g_import_only_bind

    # ---- output ----
    def change(self, nat, kind, state, wire=None):
        if nat.row is None:
            return
        c = {'item': {'bundle': nat.bundle, 'typeId': nat.row[0], 'typeIndex': nat.row[1]}, 'kind': kind, 'state': state}
        if wire is not None:
            c['wire'] = wire
        self.changes.append(c)

    def emit(self, msg):
        self.pending.append(msg)

    def flush(self):
        if self.changes:
            self.out({'type': 'rows', 'changes': self.changes})
            self.changes = []
        order = {'phase': 0, 'activity_complete': 1, 'hard_wipe_armed': 2, 'all_dead': 3, 'ended': 4}
        for m in sorted(self.pending, key=lambda m: order.get(m['type'], 5)):
            self.out(m)
        self.pending = []

    def missing(self, what, obj=None):
        if what not in self.missing_seen:
            self.missing_seen.add(what)
            self.out({'type': 'log', 'text': f'no native {what} yet (returns nothing)', 'missing': what})
        return None

    def error(self, text):
        self.out({'type': 'error', 'text': text, 'fatal': False})

    # ---- the protocol (tools/script-host/PROTOCOL.md v1) ----
    def handle(self, msg, scripts_dirs):
        t = msg.get('type')
        if t == 'hello':
            self.tick_hz = int(msg.get('tick_hz') or 10)
            act = msg['activity']
            path = msg.get('bundles_path') or (os.path.join(os.environ['D1_BUNDLES_DIR'], act + '.json')
                                               if os.environ.get('D1_BUNDLES_DIR') else None)
            self.load(scripts_dirs, act, path)
            stub = self.root is None and not hasattr(self, 'root_mod')
            if not hasattr(self, 'root_mod'):
                self.out({'type': 'loaded', 'activity': act, 'proto': 1, 'stand_in': False, 'stub': True,
                          'drives_lifetime': False, 'compile_errors': [], 'phases': [], 'start': {},
                          'notes': [f'no script starts activity {act}: a start-only stub'] + self.notes, 'tick_hz': self.tick_hz})
                self.stub = True
                return
            self.stub = False
            phases = [{'index': i, 'name': a[0], 'name_hash': fnv1(a[0])} for i, a in enumerate(deco(self.root_mod, 'phase'))]
            st = deco(self.root_mod, 'start_slice')
            self.out({'type': 'loaded', 'activity': act, 'proto': 1, 'stand_in': False, 'stub': False,
                      'drives_lifetime': True, 'compile_errors': [n for n in self.notes if n.startswith('parse error')],
                      'phases': phases, 'start': {'start_slice': st[0][0] if st else None, 'start_phase': st[0][1] if st and len(st[0]) > 1 else None},
                      'notes': ['d1script: a script runner without BullShcript (lab/script-runner)'] + self.notes[:50],
                      'tick_hz': self.tick_hz})
        elif t == 'start':
            if getattr(self, 'stub', True):
                self.out({'type': 'ready', 'unresolved': [], 'drives_lifetime': False, 'script_tags': []})
                return
            self.start()
            self.out({'type': 'ready', 'unresolved': self.unresolved[:200], 'drives_lifetime': True,
                      'script_tags': [f'{h:#010x}' for h in self.bundle_insts] + ([f'{self.root_bundle:#010x}'] if self.phases else [])})
            self.flush()
        elif t == 'tick':
            self.now = int(msg.get('now', self.now + 1))
            self.tick += 1
            if not getattr(self, 'stub', True):
                self.run_tick()
            self.flush()
            self.out({'type': 'tick_done', 'now': self.now, 'ticks': self.tick, 'time': self.tick / self.tick_hz})
        elif t == 'players':
            self.players = {p['key']: p for p in msg.get('players', [])}
        elif t == 'player_spawned':
            self.spawned = True
            k = msg.get('key')
            if k in self.players:
                self.players[k]['ready'] = True
        elif t == 'interaction':
            # The client used interactable
            # objects, by identifier hash (D1_AH_SCRIPTS_INTERACTABLE). An armed object counts as used when a hash is its
            # name's FNV-1, or (LAB STAND-IN, D1S_INTERACTION_ANY=1 in lab.json beside sidecar.mjs) on any
            # interaction while it is armed.
            names = {int(h) & 0xFFFFFFFF for h in (msg.get('names') or [])}
            self.user_class = int(msg.get('class', -1))
            anyok = os.environ.get('D1S_INTERACTION_ANY', '0') == '1'   # off by default: VOG shares this runner
            self.log(f'interaction: {[hex(h) for h in names]}')
            armed = [n for n in self.natives.values() if isinstance(n, N.Object) and getattr(n, 'armed', False) and not n.used]
            named = {row for h in names for row in getattr(self, 'object_ids', {}).get(h, [])}
            hit = [n for n in armed if fnv1(n.name) in names or fnv1(n.name.split('.')[-1]) in names
                   or n.row and (n.bundle, n.row[1]) in named]
            # 05:30: no name match, but exactly one armed interactable placement: the interaction can only be that one. Unless
            # the export knows its identifier: then it was something else (a chest, while a patrol's scan runs).
            sole = [n for n in armed if getattr(n, 'interactable', None)]
            known = {row for rows in getattr(self, 'object_ids', {}).values() for row in rows}
            for n in hit or (sole if len(sole) == 1 and not (sole[0].row and (sole[0].bundle, sole[0].row[1]) in known) else []) or (armed if anyok else []):
                n.used = True
                self.log(f'{n.name}: used (interaction)')
        elif t == 'kill':
            # A patrol only: enemies a member of the fireteam killed, in whichever public area.
            self.kills += int(msg.get('count', 1))
        elif t == 'deed':
            # A patrol only, like `kill`.
            self.deeds[msg.get('what')] = self.deeds.get(msg.get('what'), 0) + int(msg.get('count', 1))
        elif t == 'loot':
            for n in self.natives.values():
                if isinstance(n, N.Loot):
                    n.gathered({int(m) & 0xFFFFFFFF for m in msg.get('materials') or []})
        elif t == 'mission_dropped':
            self.dropped += 1
        elif t == 'active_bundles':
            # When the player leaves an area the game unloads its bundle and the
            # squads still in it go with it: a
            # placed squad the game reported alive in a bundle that is no longer active counts as gone, or the strike
            # waited on it forever.
            act = self.active = set(msg.get('bundles') or [])
            for (b, ty, ix), n in list(self.natives.items()):
                if ty == 1 and isinstance(n, N.Squad) and b not in act and n.reported and n.count > 0:
                    self.log(f'{n.name}: its area unloaded with {n.count} left; counts as gone')
                    n.sense(0)
                    n.zero_since = self.tick - 10 * self.tick_hz
        elif t == 'squad_alive':
            self.squad_reports += 1
            n = self.natives.get((msg['bundle'], 1, msg.get('type_index', msg.get('typeIndex'))))
            if isinstance(n, N.Squad):
                n.had_count = True        # a squad with a live count is decided by its counts (squad_state below)
                n.sense(int(msg.get('count', 0)))
        elif t == 'squad_lost':
            n = self.natives.get((msg['bundle'], 1, msg['type_index']))
            if isinstance(n, N.Squad):
                n.lost = int(msg['count'])
        elif t == 'public_event':
            self.event_due = str(msg['name'])
        elif t == 'event_incident':
            n = self.natives.get((msg['bundle'], 32, msg['type_index']))
            if isinstance(n, N.PlayerObjective):
                n.said[msg['name_hash']] = int(msg['count'])
        elif t == 'squad_state':
            # Some squads never get a live count from the client, only their record's state
            # (udt 6, B image +0x19), going 2 -> 3 -> 1 with no squad_alive at all; waits then took them as never
            # spawned. Read as the project's script host reads it (tools/script-host/src/session.mjs, PROTOCOL.md): for a squad with NO count
            # from the client, a state 2 or 3 stands it up (alive, count unknown: 1) and a later state 1 is "reported
            # alive, then at 0", which held_down() measures as usual. A squad with counts keeps its counts.
            # Only with D1S_SQUAD_STATE=1 (this mod's sidecar.mjs; VOG's entry does not set it, so its runs are unchanged).
            n = self.natives.get((msg['bundle'], 1, msg.get('type_index', msg.get('typeIndex'))))
            if os.environ.get('D1S_SQUAD_STATE', '0') == '1' and isinstance(n, N.Squad) and n.placed and not getattr(n, 'had_count', False):
                st = int(msg.get('state', 0))
                if st in (2, 3):
                    if getattr(n, 'state_down', False):
                        self.log(f'{n.name}: state {st} again after state 1 (no count from the client): standing')
                    if not getattr(n, 'state_up', False) or getattr(n, 'state_down', False):
                        self.squad_reports += 1
                        n.state_up, n.state_down = True, False
                        n.sense(1)
                elif st == 1 and getattr(n, 'state_up', False) and not getattr(n, 'state_down', False):
                    n.state_down = True
                    n.sense(0)
                    self.log(f'{n.name}: no live count from the client; its state went to 1 after 2 or 3: taken as down (squad_state)')
        elif t == 'trigger':
            n = self.natives.get((msg['bundle'], 29, msg.get('type_index', msg.get('typeIndex'))))
            if isinstance(n, N.PlayerTrigger):
                n.fire()
            else:
                self.log(f'trigger for no known player trigger: {msg}')
        elif t == 'actor_state':
            #  (#1152, D1_AH_SCRIPTS_MEMBER_STATES=1): a named member's state as the client reports it (udt 6 kind 2):
            # the incarnation it applied, the command script cookie it took, its current order.
            n = self.natives.get((msg['bundle'], 2, msg.get('type_index', msg.get('typeIndex'))))
            if isinstance(n, N.Actor):
                n.report(int(msg.get('generation', -1)), int(msg.get('cookie', -1)), int(msg.get('pc', -1)),
                         bool(msg.get('failed', False)))
        elif t == 'capturable':
            # A zone is full. A report of before the scripts' last reset is not of this capture.
            n, sense = self.natives.get((msg['bundle'], 4, msg.get('type_index', msg.get('typeIndex')))), msg.get('sense') or {}
            if isinstance(n, N.Object) and int(sense.get('resetStamp', 0)) >= n.resets:
                n.captured = int(sense.get('owner', -1)) not in (-1, 255) or int(sense.get('progressTenths', 0)) >= 10
        elif t == 'actor_health':
            n = self.natives.get((msg['bundle'], 2, msg.get('type_index', msg.get('typeIndex'))))
            if isinstance(n, N.Actor):
                n.health = float(msg.get('fraction', 1))
        elif t == 'actor_drop_ack':
            # What a named member's unit was told to put down (udt 6 kind 2, B +0x30 and +0x34): it took that drop, or is done.
            n = self.natives.get((msg['bundle'], 2, msg.get('type_index', msg.get('typeIndex'))))
            if isinstance(n, N.Actor):
                n.drop_ack(int(msg.get('drop_id', 0)), bool(msg.get('in_progress')))
        elif t == 'passenger_state':
            # a passenger seat's state as the client committed it (udt 6 kind 0x25): the generation, who rides.
            n = self.natives.get((msg['bundle'], 37, msg.get('type_index', msg.get('typeIndex'))))
            if isinstance(n, N.Passenger):
                n.report(int(msg.get('generation', -1)), msg.get('passenger'))
        elif t == 'player_monitor':
            n = self.natives.get((msg['bundle'], 28, msg.get('type_index', msg.get('typeIndex'))))
            if isinstance(n, N.PlayerMonitor):
                n.sense(int(msg.get('count', 0)))
        elif t == 'cinematic_finished':
            n = self.natives.get((msg['bundle'], 6, msg.get('type_index', msg.get('typeIndex'))))
            if isinstance(n, N.Cinematic):
                n.finish()
        elif t == 'end':
            self.out({'type': 'bye'})
            raise SystemExit(0)
        elif t == 'snapshot':
            self.out({'type': 'snapshot', 'snapshot': {'tick': self.tick, 'phase': self.phase_now,
                                                       'threads': [x.name for x in self.threads]}})
        elif t == 'hard_wipe':
            self.log('hard wipe: not handled yet (the phase keeps running)')
        else:
            pass   # events we do not use yet are ignored, as the protocol allows
        if t not in ('hello', 'tick', 'start'):
            self.flush()


class _Env:
    """An environment for evaluating a declaration's initializer inside an instance."""

    def __init__(self, inst):
        self.inst, self.locals, self.func = inst, {}, '<init>'

    def where(self):
        return f'{self.inst!r}'
