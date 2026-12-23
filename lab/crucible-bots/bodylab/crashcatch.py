# SPDX-License-Identifier: GPL-2.0-or-later
"""Who called whom when the game ended: the game's stack at that moment, kept for reading afterwards.

A crash leaves one line in the run's console log (which instruction, the registers) and the game's own report, whose call stack says
<unknown>. The game writes that report for half a second before it goes, so there is time to read its memory: once the simulation has
stood still for a quarter of a second, the stack of its main thread and what the registers point at are read (nothing is written), and
when the game is gone they are put into _private/crashes/, with the return addresses as eboot offsets. A stall that passes leaves nothing.
The folder holds the game's memory: it stays on this machine.

    crashcatch.py FILE.json      prints one"""
import json, os, re, struct, sys, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(os.path.dirname(HERE), '_private', 'crashes')
FAULT = re.compile(rb'D1 guest fault: rip=(0x[0-9a-f]+) access=(\S+) addr=(0x[0-9a-f]+)((?: r\w+=0x[0-9a-f]+)+)')
BELOW, ABOVE = 0x6000, 0x2000


def _read(p, a, n):
    try:
        return p.read(a, n)
    except (OSError, OverflowError):
        return None


def walk(stack, low, rbp, base, top=40):
    """Return addresses (eboot offsets) from the frames: every function of the game keeps rbp."""
    out = []
    while len(out) < top and low <= rbp <= low + len(stack) - 16 and rbp % 8 == 0:
        up, ret = struct.unpack_from('<2Q', stack, rbp - low)
        out.append(ret - base)
        if up <= rbp:
            break
        rbp = up
    return out


def fault(console, at):
    """The last fault in the console log after byte `at`: {rip, access, addr, registers}, or None."""
    try:
        with open(console, 'rb') as f:
            f.seek(0, 2)
            f.seek(max(at, f.tell() - 0x40000))              # (its last quarter megabyte: the log grows to many)
            found = FAULT.findall(f.read())
    except OSError:
        return None
    if not found:
        return None
    rip, access, addr, regs = found[-1]
    return {'rip': int(rip, 16), 'access': access.decode(), 'addr': int(addr, 16),
            'regs': {k: int(v, 16) for k, v in re.findall(r'(r\w+)=(0x[0-9a-f]+)', regs.decode())}}


class Watch(threading.Thread):
    def __init__(self, game, act, say, console=None):
        super().__init__(daemon=True, name='crashcatch')
        self.g, self.act, self.say, self.stop = game, act, say, False
        self.console = console
        self.at = os.path.getsize(console) if console and os.path.exists(console) else 0

    def frame(self):
        """Where the main thread's stack is: bodyops.c leaves it in its page every time it runs."""
        ops = getattr(self.act, 'ops', None)
        raw = ops and _read(self.g.p, ops.data + 0x30, 8)
        return struct.unpack('<Q', raw)[0] if raw else 0

    def take(self):
        """The stack and what it can say, now."""
        p, sp = self.g.p, self.frame()
        got = {'t': time.strftime('%Y-%m-%d %H:%M:%S'), 'base': self.g.base, 'stacks': [], 'memory': {}}
        f = self.console and fault(self.console, self.at)
        spots = [sp] + ([f['regs'].get('rsp', 0)] if f else [])
        for s in spots:
            if s and not any(a <= s < a + len(m) // 2 for a, m in got['stacks']):
                low = (s - BELOW) & ~0xF
                raw = _read(p, low, BELOW + ABOVE)
                if raw:
                    got['stacks'].append([low, raw.hex()])
        for r, v in (f or {}).get('regs', {}).items():
            raw = 0x10000 < v < 0x800000000000 and _read(p, v, 0x200)
            if raw:
                got['memory'][r] = [v, raw.hex()]
        got['fault'] = f
        return got

    def write(self, got):
        f = (self.console and fault(self.console, self.at)) or got.get('fault')
        got['fault'] = f
        base = got['base']
        if f:
            f['at'] = f['rip'] - base
            for low, raw in got['stacks']:
                chain = walk(bytes.fromhex(raw), low, f['regs'].get('rbp', 0), base)
                if chain:
                    got['frames'] = chain
        os.makedirs(OUT, exist_ok=True)
        name = os.path.join(OUT, time.strftime('crash-%Y%m%d-%H%M%S.json'))
        json.dump(got, open(name, 'w'))
        if f:
            self.say(f'crash: the game ended at {f["at"]:#x} ({f["access"]} {f["addr"]:#x}); called by '
                     f'{" < ".join(hex(x) for x in got.get("frames", [])[:12]) or "(not read in time)"}; kept in {os.path.basename(name)}')
        else:
            self.say(f'crash: the game went while it stood still, with no fault in its log; kept in {os.path.basename(name)}')

    def run(self):
        p, last, since, got, armed = self.g.p, None, time.time(), None, 0.0
        while not self.stop:
            time.sleep(0.05)
            now = time.time()
            raw = _read(p, self.act.data + 8, 8)
            if raw is None:                                  # the game is gone
                if got:
                    try:
                        time.sleep(1.0)                      # (its last lines reach the log)
                        self.write(got)
                    except Exception as exc:  # noqa: BLE001
                        self.say(f'crash: not kept ({exc!r})')
                return
            if raw != last:
                last, since, got = raw, now, None
                if now - armed > 2.0 and getattr(self.act, 'ops', None) and self.act.ops.live:
                    armed = now
                    try:
                        self.act.ops._arm()                  # (so that the frame in its page is there and of today)
                    except OSError:
                        pass
                continue
            if now - since > 0.25 and (got is None or (not got['fault'] and now - since < 6.0)):
                try:
                    new = self.take()
                    if new['stacks'] and (got is None or new['fault']):
                        got = new
                except Exception:  # noqa: BLE001
                    pass


def start(game, act, say):
    console = None
    try:
        import session
        folder = session.run_folder()[0]
        console = os.path.join(folder, 'boot.console') if folder else None
    except Exception:  # noqa: BLE001
        pass
    w = Watch(game, act, say, console)
    w.start()
    return w


if __name__ == '__main__':
    d = json.load(open(sys.argv[1]))
    f = d.get('fault') or {}
    print(d['t'], 'base', hex(d['base']), 'at', hex(f.get('at', 0)), f.get('access'), hex(f.get('addr', 0)))
    print('called by', ' < '.join(hex(x) for x in d.get('frames', [])))
    print({k: hex(v) for k, v in f.get('regs', {}).items()})
    for r, (a, raw) in d.get('memory', {}).items():
        print(f'{r} {a:#x}: {raw[:128]}')
