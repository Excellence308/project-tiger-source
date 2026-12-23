# SPDX-License-Identifier: GPL-2.0-or-later
"""The interpreter: modules -> instances bound to content rows, script threads on a tick clock.

Model (read from the project's scripts):
  * every file is a class named by its file stem; a bundle file (`@activity_bundle`) is instantiated once as that
    bundle's root; the activity file (`@activity`) is the activity bundle's root;
  * a declaration `T name` makes a member: a primitive (bool/int/float/string), a native row object bound to the
    content row `<prefix>name` of the instance's bundle, or a nested instance of class T with prefix `<prefix>name.`
    (so the root's `mission_file phase00` binds `phase00.obj_x._player_objective`);
  * `def` is a function, `script` a thread: `@startup()` starts at session start, others sleep until `.wake()`; a call of a
    `command_script` runs nothing, it gives the orders its body names (natives.CommandScript), for a member's execute();
  * a phase's instance runs `init`, then `main`; when `main` returns, `complete` runs and the next phase starts.
Every call can suspend: evaluation is a generator; `sleep*` yield a Wait the scheduler resumes on a later tick."""
from . import lang as L


class ScriptError(Exception):
    pass


class _Return(Exception):
    def __init__(self, value):
        self.value = value


class _Break(Exception):
    pass


class _Continue(Exception):
    pass


class Wait:
    """A suspended thread's condition: `pred` (None = only the deadline), `until` (tick or None)."""
    __slots__ = ('pred', 'until')

    def __init__(self, pred=None, until=None):
        self.pred, self.until = pred, until


PRIMITIVES = {'bool': False, 'int': 0, 'float': 0.0, 'string': '', 'real': 0.0, 'long': 0, 'uint': 0, 'hash': 0}


def fnv1(s):
    h = 0x811C9DC5
    for b in s.encode():
        h = (h * 0x01000193) & 0xFFFFFFFF
        h ^= b
    return h


def bundle_hash(v):
    if isinstance(v, int):
        return v & 0xFFFFFFFF
    s = str(v)
    if s.lower().startswith('0x'):
        return int(s, 16)
    return fnv1(s)


class Instance:
    """An instance of a script class (a file): its fields, its module, its row prefix and bundle."""

    def __init__(self, runtime, module, prefix, bundle, name):
        self.rt, self.module, self.prefix, self.bundle, self.name = runtime, module, prefix, bundle, name
        self.fields = {}
        self.scripts = {}

    def __repr__(self):
        return f'<{self.module.path.rsplit("/", 1)[-1]} {self.name or "(root)"}>'


class ScriptHandle:
    """A `script` block used as a value: `sc_x.wake()`, `sc_x.is_running()`."""

    def __init__(self, inst, func):
        self.inst, self.func, self.thread = inst, func, None

    def call(self, rt, method, args):
        if method in ('wake', 'start', 'run'):
            if self.thread is None or self.thread.finished:
                self.thread = rt.spawn(self.inst, self.func, [])
            return None
        if method in ('is_running', 'running'):
            return self.thread is not None and not self.thread.finished
        if method in ('is_done', 'done', 'finished'):
            return self.thread is not None and self.thread.finished
        if method in ('stop', 'kill', 'sleep_forever'):
            if self.thread:
                self.thread.finished = True
            return None
        rt.missing(f'script.{method}')
        return None


class Thread:
    __slots__ = ('gen', 'wait', 'finished', 'name', 'on_done', 'result')

    def __init__(self, gen, name, on_done=None):
        self.gen, self.name, self.on_done = gen, name, on_done
        self.wait, self.finished, self.result = None, False, None


class Interp:
    """Evaluation of the tree. `rt` is the Runtime (natives, clock, rows)."""

    def __init__(self, rt):
        self.rt = rt

    # ---- statements ----
    def block(self, stmts, env):
        for s in stmts:
            yield from self.stmt(s, env)

    def stmt(self, s, env):
        t = type(s)
        if t is L.ExprStmt:
            yield from self.ev(s.expr, env)
        elif t is L.Assign:
            v = yield from self.ev(s.value, env)
            if s.op != '=':
                old = yield from self.ev(s.target, env)
                v = self.binop(s.op[0], old, v)
            self.assign(s.target, v, env)
        elif t is L.If:
            for cond, body in s.tests:
                c = yield from self.ev(cond, env)
                if truthy(c):
                    yield from self.block(body, env)
                    return
            yield from self.block(s.orelse, env)
        elif t is L.While:
            guard = 0
            while True:
                c = yield from self.ev(s.cond, env)
                if not truthy(c):
                    break
                start_tick = self.rt.tick
                try:
                    yield from self.block(s.body, env)
                except _Break:
                    break
                except _Continue:
                    pass
                # a loop that never suspends would hang the host: one tick per 100 000 turns
                if self.rt.tick == start_tick:
                    guard += 1
                    if guard >= 100000:
                        guard = 0
                        yield Wait(until=self.rt.tick + 1)
                else:
                    guard = 0
        elif t is L.For:
            seq = yield from self.ev(s.iter, env)
            for item in list(seq or []):
                env.locals[s.var] = item
                try:
                    yield from self.block(s.body, env)
                except _Break:
                    break
                except _Continue:
                    continue
        elif t is L.Return:
            v = None if s.value is None else (yield from self.ev(s.value, env))
            raise _Return(v)
        elif t is L.Pass:
            pass
        elif t is L.Break:
            raise _Break()
        elif t is L.Continue:
            raise _Continue()
        elif t is L.Decl:
            v = PRIMITIVES.get(s.type) if s.value is None else (yield from self.ev(s.value, env))
            env.locals[s.name] = v
        else:
            raise ScriptError(f'line {s.line}: cannot run {t.__name__}')

    def assign(self, target, v, env):
        if isinstance(target, L.Name):
            n = target.id
            if n in env.locals:
                env.locals[n] = v
            elif env.inst is not None and n in env.inst.fields:
                env.inst.fields[n] = v
            elif env.inst is not None and env.inst.module is not None and any(d.name == n for d in env.inst.module.decls):
                env.inst.fields[n] = v
            else:
                env.locals[n] = v
        elif isinstance(target, L.Attr):
            obj = self.rt.run_sync(self.ev(target.obj, env))
            if isinstance(obj, Instance):
                obj.fields[target.name] = v
            else:
                raise ScriptError(f'line {target.line}: cannot set .{target.name} on {obj!r}')
        elif isinstance(target, L.Index):
            obj = self.rt.run_sync(self.ev(target.obj, env))
            ix = self.rt.run_sync(self.ev(target.index, env))
            obj[int(ix)] = v
        else:
            raise ScriptError(f'line {target.line}: cannot assign to that')

    # ---- expressions ----
    def ev(self, n, env):
        t = type(n)
        if t is L.Const:
            return n.value
        if t is L.Name:
            return self.lookup(n.id, env, n.line)
        if t is L.ListLit:
            out = []
            for it in n.items:
                out.append((yield from self.ev(it, env)))
            return out
        if t is L.DictLit:
            out = {}
            for k, v in n.items:
                key = yield from self.ev(k, env)
                out[key] = yield from self.ev(v, env)
            return out
        if t is L.BinOp:
            if n.op == 'and':
                a = yield from self.ev(n.left, env)
                if not truthy(a):
                    return a
                return (yield from self.ev(n.right, env))
            if n.op == 'or':
                a = yield from self.ev(n.left, env)
                if truthy(a):
                    return a
                return (yield from self.ev(n.right, env))
            a = yield from self.ev(n.left, env)
            b = yield from self.ev(n.right, env)
            return self.binop(n.op, a, b)
        if t is L.UnOp:
            v = yield from self.ev(n.operand, env)
            return (not truthy(v)) if n.op == 'not' else -v
        if t is L.Attr:
            obj = yield from self.ev(n.obj, env)
            return self.getattr(obj, n.name, n.line)
        if t is L.Index:
            obj = yield from self.ev(n.obj, env)
            ix = yield from self.ev(n.index, env)
            return obj[int(ix)]
        if t is L.Call:
            return (yield from self.call(n, env))
        raise ScriptError(f'line {n.line}: cannot evaluate {t.__name__}')

    def binop(self, op, a, b):
        if op == '+':
            if isinstance(a, str) or isinstance(b, str):
                return fmt(a) + fmt(b)
            return a + b
        if op == '-':
            return a - b
        if op == '*':
            return a * b
        if op == '/':
            return a / b if b else 0
        if op == '//':
            return a // b if b else 0
        if op == '%':
            return a % b if b else 0
        if op == '==':
            return a is b if isinstance(a, (Instance, Native)) or isinstance(b, (Instance, Native)) else a == b
        if op == '!=':
            return not self.binop('==', a, b)
        if op == '<':
            return a < b
        if op == '>':
            return a > b
        if op == '<=':
            return a <= b
        if op == '>=':
            return a >= b
        if op == 'in':
            return a in b
        raise ScriptError(f'operator {op}')

    def lookup(self, name, env, line):
        if name in env.locals:
            return env.locals[name]
        inst = env.inst
        while inst is not None:
            if name in inst.fields:
                return inst.fields[name]
            if name in inst.scripts:
                return inst.scripts[name]
            if name in inst.module.funcs:
                return BoundFunc(inst, inst.module.funcs[name])
            inst = None
        g = self.rt.global_value(name, env)
        if g is not None:
            return g
        raise ScriptError(f'{env.where()} line {line}: unknown name {name!r}')

    def getattr(self, obj, name, line):
        if isinstance(obj, Instance):
            if name in obj.fields:
                return obj.fields[name]
            if name in obj.scripts:
                return obj.scripts[name]
            if name in obj.module.funcs:
                return BoundFunc(obj, obj.module.funcs[name])
            raise ScriptError(f'line {line}: {obj!r} has no member {name!r}')
        if isinstance(obj, Enum):
            return obj.get(name)
        return BoundMethod(obj, name)

    def call(self, n, env):
        f = n.func
        if env.orders is not None and isinstance(f, L.Name) and env.orders.takes(f.id, self.known(f.id, env)):
            args = []
            for a in n.args:
                args.append((yield from self.ev(a, env)))
            env.orders.call(f.id, args)
            return None
        # the waits read their condition again every tick: they take the expression, not its value
        if isinstance(f, L.Name) and f.id in ('sleep_until', 'sleep_until_timeout', 'sleep_until_true'):
            cond = n.args[0]
            limit = None
            if f.id == 'sleep_until_timeout' and len(n.args) > 1:
                limit = yield from self.ev(n.args[1], env)
            elif f.id == 'sleep_until' and len(n.args) > 1:
                pass   # a check period: we check every tick
            pred = lambda: truthy(self.rt.run_sync(self.ev(cond, env)))
            if pred():
                return True
            until = None if limit is None else self.rt.tick + max(1, int(round(float(limit) * self.rt.tick_hz)))
            yield Wait(pred, until)
            return pred()
        if isinstance(f, L.Name) and f.id in ('sleep', 'sleep_seconds'):
            s = yield from self.ev(n.args[0], env) if n.args else 0
            yield Wait(None, self.rt.tick + max(1, int(round(float(s) * self.rt.tick_hz))))
            return None
        if isinstance(f, L.Name) and f.id == 'sleep_forever':
            yield Wait(lambda: False, None)
            return None
        callee = yield from self.ev(f, env)
        args = []
        for a in n.args:
            args.append((yield from self.ev(a, env)))
        if isinstance(callee, BoundFunc):
            return (yield from self.run_func(callee.inst, callee.func, args))
        if isinstance(callee, BoundMethod):
            obj, m = callee.obj, callee.name
            if isinstance(obj, ScriptHandle):
                return obj.call(self.rt, m, args)
            if isinstance(obj, Native):
                r = obj.call(m, args)
                if isinstance(r, Wait):          # a native that blocks (rare)
                    yield r
                    return None
                return r
            if isinstance(obj, list) and m in ('size', 'count', 'length'):
                return len(obj)
            if obj is None:
                self.rt.missing(f'(none).{m}')
                return None
            raise ScriptError(f'{env.where()} line {n.line}: cannot call .{m} on {obj!r}')
        if callable(callee):
            r = callee(*args)
            if isinstance(r, Wait):
                yield r
                return None
            return r
        raise ScriptError(f'{env.where()} line {n.line}: {callee!r} is not callable')

    def known(self, name, env):
        """Is there anything of this name to call?"""
        try:
            return self.lookup(name, env, 0) is not None
        except ScriptError:
            return False

    def run_func(self, inst, func, args):
        orders = self.rt.g_command_script() if func.kind == 'command_script' else None
        env = Env(inst, dict(zip(func.params, args)), func.name, orders)
        try:
            yield from self.block(func.body, env)
        except _Return as r:
            return r.value if orders is None else orders
        return orders


class Env:
    __slots__ = ('inst', 'locals', 'func', 'orders')

    def __init__(self, inst, locals_, func, orders=None):
        self.inst, self.locals, self.func, self.orders = inst, locals_, func, orders

    def where(self):
        return f'{self.inst!r}.{self.func}'


class BoundFunc:
    __slots__ = ('inst', 'func')

    def __init__(self, inst, func):
        self.inst, self.func = inst, func


class BoundMethod:
    __slots__ = ('obj', 'name')

    def __init__(self, obj, name):
        self.obj, self.name = obj, name


class Enum:
    def __init__(self, name, values):
        self.name, self.values = name, values

    def get(self, v):
        return self.values.get(v, v)


class Native:
    """Base of the row objects (natives.py). `call(method, args)` -> value or a Wait."""
    kind = None

    def call(self, method, args):
        raise NotImplementedError


def truthy(v):
    if isinstance(v, (Instance, Native, ScriptHandle)):
        return True
    return bool(v)


def fmt(v):
    if v is True:
        return 'true'
    if v is False:
        return 'false'
    if isinstance(v, float) and v.is_integer():
        return str(int(v))
    return str(v)
