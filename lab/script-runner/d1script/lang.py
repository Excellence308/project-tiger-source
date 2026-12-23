# SPDX-License-Identifier: GPL-2.0-or-later
"""The script language of the 56578 mission scripts (.es / .esp / .esu), as the project's own scripts write it:
a small indentation-based language with typed declarations, `def` functions, `script` threads, `command_script` orders,
decorators, if/elif/else, while, for-in, return, and/or/not, comparisons, arithmetic, list and dictionary literals, calls
and attributes.

Our own implementation (no BullShcript code): the grammar is read from the project's GPL scripts
(ps4/scripts/56578). parse(text, path) -> Module."""
import re
from dataclasses import dataclass, field

TOKEN = re.compile(r'''
    (?P<ws>[ \t]+)
  | (?P<comment>\#.*)
  | (?P<number>0[xX][0-9a-fA-F]+|\d+\.\d*|\.\d+|\d+)
  | (?P<string>"(?:[^"\\]|\\.)*"|'(?:[^'\\]|\\.)*')
  | (?P<name>[A-Za-z_][A-Za-z0-9_]*)
  | (?P<op>==|!=|<=|>=|\+=|-=|\*=|/=|//|[-+*/%<>=()\[\],.:@{}])
''', re.X)
KEYWORDS = {'and', 'or', 'not', 'if', 'elif', 'else', 'while', 'for', 'in', 'return', 'pass', 'def', 'script',
            'true', 'false', 'none', 'True', 'False', 'None', 'break', 'continue'}


class ParseError(Exception):
    pass


@dataclass
class Tok:
    kind: str
    value: object
    line: int


def tokenize_line(text, lineno):
    out, pos = [], 0
    while pos < len(text):
        m = TOKEN.match(text, pos)
        if not m:
            raise ParseError(f'line {lineno}: cannot read {text[pos:pos + 20]!r}')
        pos = m.end()
        k = m.lastgroup
        if k in ('ws', 'comment'):
            continue
        v = m.group(k)
        if k == 'number':
            v = int(v, 16) if v.lower().startswith('0x') else (float(v) if '.' in v else int(v))
        elif k == 'string':
            v = bytes(v[1:-1], 'utf-8').decode('unicode_escape')
        elif k == 'name' and v in KEYWORDS:
            k = 'kw'
        out.append(Tok(k, v, lineno))
    return out


@dataclass
class Line:
    indent: int
    toks: list
    no: int


def logical_lines(text):
    """Physical lines joined while brackets are open; comments and blank lines dropped."""
    lines, buf, depth, start, indent = [], [], 0, 0, 0
    for no, raw in enumerate(text.replace('\r\n', '\n').split('\n'), 1):
        toks = tokenize_line(raw, no)
        if not buf:
            if not toks:
                continue
            start, indent = no, len(raw) - len(raw.lstrip(' \t').replace('\t', '    '))
            indent = len(raw.expandtabs(4)) - len(raw.expandtabs(4).lstrip(' '))
        buf += toks
        for t in toks:
            if t.kind == 'op' and t.value in '([{':
                depth += 1
            elif t.kind == 'op' and t.value in ')]}':
                depth -= 1
        if depth <= 0 and buf:
            lines.append(Line(indent, buf, start))
            buf, depth = [], 0
    if buf:
        lines.append(Line(indent, buf, start))
    return lines


# ---- the tree ----
@dataclass
class Node:
    line: int = 0


@dataclass
class Name(Node):
    id: str = ''


@dataclass
class Const(Node):
    value: object = None


@dataclass
class ListLit(Node):
    items: list = field(default_factory=list)


@dataclass
class DictLit(Node):
    items: list = field(default_factory=list)   # [(key, value)]


@dataclass
class Attr(Node):
    obj: Node = None
    name: str = ''


@dataclass
class Index(Node):
    obj: Node = None
    index: Node = None


@dataclass
class Call(Node):
    func: Node = None
    args: list = field(default_factory=list)


@dataclass
class BinOp(Node):
    op: str = ''
    left: Node = None
    right: Node = None


@dataclass
class UnOp(Node):
    op: str = ''
    operand: Node = None


@dataclass
class ExprStmt(Node):
    expr: Node = None


@dataclass
class Assign(Node):
    target: Node = None
    op: str = '='
    value: Node = None


@dataclass
class If(Node):
    tests: list = field(default_factory=list)   # [(cond, body)]
    orelse: list = field(default_factory=list)


@dataclass
class While(Node):
    cond: Node = None
    body: list = field(default_factory=list)


@dataclass
class For(Node):
    var: str = ''
    iter: Node = None
    body: list = field(default_factory=list)


@dataclass
class Return(Node):
    value: Node = None


@dataclass
class Pass(Node):
    pass


@dataclass
class Break(Node):
    pass


@dataclass
class Continue(Node):
    pass


@dataclass
class Decl(Node):
    type: str = ''
    name: str = ''
    value: Node = None
    count: Node = None          # `type name[N]` / `static_array<type, N> name`
    bind: Node = None           # `player_trigger pt bind(tv)`


@dataclass
class Func(Node):
    kind: str = 'def'           # def | script | command_script (a member's orders)
    name: str = ''
    params: list = field(default_factory=list)
    body: list = field(default_factory=list)
    decorators: list = field(default_factory=list)   # [(name, [const args])]


@dataclass
class Module:
    path: str
    decorators: list = field(default_factory=list)   # file-level: [(name, args)]
    decls: list = field(default_factory=list)
    funcs: dict = field(default_factory=dict)


# ---- the parser ----
class P:
    def __init__(self, toks, line):
        self.t, self.i, self.line = toks, 0, line

    def peek(self, k=0):
        return self.t[self.i + k] if self.i + k < len(self.t) else Tok('end', None, self.line)

    def next(self):
        t = self.peek()
        self.i += 1
        return t

    def is_(self, kind, value=None, k=0):
        t = self.peek(k)
        return t.kind == kind and (value is None or t.value == value)

    def expect(self, kind, value=None):
        t = self.next()
        if t.kind != kind or (value is not None and t.value != value):
            raise ParseError(f'line {self.line}: expected {value or kind}, got {t.value!r}')
        return t

    def done(self):
        return self.i >= len(self.t)

    # expressions, lowest precedence first
    def expr(self):
        return self.or_()

    def or_(self):
        n = self.and_()
        while self.is_('kw', 'or'):
            self.next()
            n = BinOp(self.line, 'or', n, self.and_())
        return n

    def and_(self):
        n = self.not_()
        while self.is_('kw', 'and'):
            self.next()
            n = BinOp(self.line, 'and', n, self.not_())
        return n

    def not_(self):
        if self.is_('kw', 'not'):
            self.next()
            return UnOp(self.line, 'not', self.not_())
        return self.cmp()

    def cmp(self):
        n = self.add()
        while self.is_('op') and self.peek().value in ('==', '!=', '<', '>', '<=', '>=') or self.is_('kw', 'in'):
            op = self.next().value
            n = BinOp(self.line, op, n, self.add())
        return n

    def add(self):
        n = self.mul()
        while self.is_('op') and self.peek().value in ('+', '-'):
            op = self.next().value
            n = BinOp(self.line, op, n, self.mul())
        return n

    def mul(self):
        n = self.unary()
        while self.is_('op') and self.peek().value in ('*', '/', '%', '//'):
            op = self.next().value
            n = BinOp(self.line, op, n, self.unary())
        return n

    def unary(self):
        if self.is_('op', '-'):
            self.next()
            return UnOp(self.line, '-', self.unary())
        if self.is_('op', '+'):
            self.next()
            return self.unary()
        return self.postfix()

    def postfix(self):
        n = self.atom()
        while True:
            if self.is_('op', '('):
                self.next()
                args = []
                while not self.is_('op', ')'):
                    args.append(self.expr())
                    if self.is_('op', ','):
                        self.next()
                self.expect('op', ')')
                n = Call(self.line, n, args)
            elif self.is_('op', '.'):
                self.next()
                t = self.next()
                if t.kind not in ('name', 'kw'):
                    raise ParseError(f'line {self.line}: bad attribute {t.value!r}')
                n = Attr(self.line, n, t.value)
            elif self.is_('op', '['):
                self.next()
                ix = self.expr()
                self.expect('op', ']')
                n = Index(self.line, n, ix)
            else:
                return n

    def atom(self):
        t = self.next()
        if t.kind == 'number' or t.kind == 'string':
            return Const(self.line, t.value)
        if t.kind == 'kw' and t.value in ('true', 'True'):
            return Const(self.line, True)
        if t.kind == 'kw' and t.value in ('false', 'False'):
            return Const(self.line, False)
        if t.kind == 'kw' and t.value in ('none', 'None'):
            return Const(self.line, None)
        if t.kind == 'name':
            return Name(self.line, t.value)
        if t.kind == 'op' and t.value == '(':
            e = self.expr()
            self.expect('op', ')')
            return e
        if t.kind == 'op' and t.value == '[':
            items = []
            while not self.is_('op', ']'):
                items.append(self.expr())
                if self.is_('op', ','):
                    self.next()
            self.expect('op', ']')
            return ListLit(self.line, items)
        if t.kind == 'op' and t.value == '{':
            items = []
            while not self.is_('op', '}'):
                k = self.expr()
                self.expect('op', ':')
                items.append((k, self.expr()))
                if self.is_('op', ','):
                    self.next()
            self.expect('op', '}')
            return DictLit(self.line, items)
        raise ParseError(f'line {self.line}: unexpected {t.value!r}')


def parse(text, path='<script>'):
    lines = logical_lines(text)
    mod = Module(path)
    pending = []
    i = 0

    def block(i, indent):
        """Statements of the block starting at lines[i] that are indented deeper than `indent`."""
        body = []
        if i >= len(lines) or lines[i].indent <= indent:
            raise ParseError(f'{path} line {lines[i - 1].no if i else 0}: expected an indented block')
        own = lines[i].indent
        while i < len(lines) and lines[i].indent >= own:
            if lines[i].indent > own:
                raise ParseError(f'{path} line {lines[i].no}: unexpected indent')
            st, i = statement(i, own)
            body.append(st)
        return body, i

    def head_and_inline(p, ln, i, indent):
        """After a ':' either an inline simple statement or an indented block follows."""
        if not p.done():
            rest = P(p.t[p.i:], ln.no)
            return [simple(rest, ln.no)], i + 1
        return block(i + 1, indent)

    def statement(i, indent):
        ln = lines[i]
        p = P(ln.toks, ln.no)
        t = p.peek()
        if t.kind == 'kw' and t.value == 'if':
            p.next()
            tests, orelse = [], []
            c = p.expr()
            p.expect('op', ':')
            body, i = head_and_inline(p, ln, i, indent)
            tests.append((c, body))
            while i < len(lines) and lines[i].indent == indent and lines[i].toks[0].kind == 'kw' and lines[i].toks[0].value in ('elif', 'else'):
                ln2 = lines[i]
                p2 = P(ln2.toks, ln2.no)
                kw = p2.next().value
                if kw == 'elif':
                    c = p2.expr()
                    p2.expect('op', ':')
                    body, i = head_and_inline(p2, ln2, i, indent)
                    tests.append((c, body))
                else:
                    p2.expect('op', ':')
                    orelse, i = head_and_inline(p2, ln2, i, indent)
                    break
            return If(ln.no, tests, orelse), i
        if t.kind == 'kw' and t.value == 'while':
            p.next()
            c = p.expr()
            p.expect('op', ':')
            body, i = head_and_inline(p, ln, i, indent)
            return While(ln.no, c, body), i
        if t.kind == 'kw' and t.value == 'for':
            p.next()
            var = p.expect('name').value
            p.expect('kw', 'in')
            it = p.expr()
            p.expect('op', ':')
            body, i = head_and_inline(p, ln, i, indent)
            return For(ln.no, var, it, body), i
        return simple(p, ln.no), i + 1

    def simple(p, no):
        t = p.peek()
        if t.kind == 'kw' and t.value == 'pass':
            return Pass(no)
        if t.kind == 'kw' and t.value == 'break':
            return Break(no)
        if t.kind == 'kw' and t.value == 'continue':
            return Continue(no)
        if t.kind == 'kw' and t.value == 'return':
            p.next()
            return Return(no, None if p.done() else p.expr())
        # a local declaration inside a body: `type name [= expr]`
        if t.kind == 'name' and p.is_('name', None, 1) and (p.i + 2 >= len(p.t) or p.is_('op', '=', 2)):
            ty, nm = p.next().value, p.next().value
            val = None
            if p.is_('op', '='):
                p.next()
                val = p.expr()
            return Decl(no, ty, nm, val)
        e = p.expr()
        if p.is_('op') and p.peek().value in ('=', '+=', '-=', '*=', '/='):
            op = p.next().value
            return Assign(no, e, op, p.expr())
        if not p.done():
            raise ParseError(f'{path} line {no}: unexpected {p.peek().value!r}')
        return ExprStmt(no, e)

    def decorator(p):
        p.expect('op', '@')
        name = p.expect('name').value
        args = []
        if p.is_('op', '('):
            p.next()
            while not p.is_('op', ')'):
                args.append(p.expr())
                if p.is_('op', ','):
                    p.next()
            p.expect('op', ')')
        return name, [a.value if isinstance(a, Const) else (a.id if isinstance(a, Name) else a) for a in args]

    while i < len(lines):
        ln = lines[i]
        p = P(ln.toks, ln.no)
        t = p.peek()
        if ln.indent != 0:
            raise ParseError(f'{path} line {ln.no}: unexpected indent at top level')
        if t.kind == 'op' and t.value == '@':
            pending.append(decorator(p))
            i += 1
            continue
        if t.kind == 'kw' and t.value in ('def', 'script') or \
                t.kind == 'name' and t.value == 'command_script' and p.is_('name', None, 1) and p.is_('op', '(', 2):
            kind = p.next().value
            name = p.expect('name').value
            params = []
            p.expect('op', '(')
            while not p.is_('op', ')'):
                params.append(p.expect('name').value)
                if p.is_('op', ','):
                    p.next()
            p.expect('op', ')')
            p.expect('op', ':')
            body, i = head_and_inline(p, ln, i, 0)
            mod.funcs[name] = Func(ln.no, kind, name, params, body, pending)
            pending = []
            continue
        # file-level decorators not followed by a function belong to the file
        mod.decorators += pending
        pending = []
        # `static_array<type, N> name`
        if t.kind == 'name' and t.value == 'static_array' and p.is_('op', '<', 1):
            p.next(); p.next()
            ty = p.expect('name').value
            p.expect('op', ',')
            n = p.expr() if not p.is_('number') else Const(ln.no, p.next().value)
            p.expect('op', '>')
            nm = p.expect('name').value
            mod.decls.append(Decl(ln.no, ty, nm, None, n))
            i += 1
            continue
        # a declaration: `type name [= expr]` / `type name[N]` / `type name bind(x)`
        if t.kind == 'name' and p.is_('name', None, 1):
            ty, nm = p.next().value, p.next().value
            d = Decl(ln.no, ty, nm)
            if p.is_('name', 'bind'):
                p.next(); p.expect('op', '(')
                d.bind = p.expr()
                p.expect('op', ')')
            if p.is_('op', '['):
                p.next()
                d.count = p.expr()
                p.expect('op', ']')
            if p.is_('op', '='):
                p.next()
                d.value = p.expr()
            if not p.done():
                raise ParseError(f'{path} line {ln.no}: unexpected {p.peek().value!r} after a declaration')
            mod.decls.append(d)
            i += 1
            continue
        raise ParseError(f'{path} line {ln.no}: cannot read a top-level {t.value!r}')
    mod.decorators += pending
    return mod
